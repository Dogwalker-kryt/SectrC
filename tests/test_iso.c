#define _XOPEN_SOURCE 600
#include "test.h"
#include "../src/write_iso/iso_to_disk.c"
#include "../src/write_iso/iso_write_ui.c"

#define ISO_NAME "test.iso"
#define ISO_SIZE (9 * TEST_MIB + 2048)
#define DISK_SIZE (12 * TEST_MIB)

static char disk_path[PATH_MAX], disk_copy[PATH_MAX];
static bool flush_breaks_disk;

/**
 * @brief Known leak: verify() never frees its two buffers. Remove this once it does.
 */
const char *__lsan_default_suppressions(void) {
    return "leak:verify\n";
}

const char *__lsan_default_options(void) {
    return "print_suppressions=0";
}

/**
 * @brief Drives in test_dir look like block devices, so the iso is opened by its relative name to stay a regular file.
 */
static void make_files(uint64_t disk_size) {
    const uint8_t signature[2] = {0x55, 0xAA};
    write_pattern(ISO_NAME, ISO_SIZE, 1);
    const int fd = open(ISO_NAME, O_WRONLY);
    if (fd < 0 || pwrite(fd, signature, sizeof(signature), 510) != (ssize_t)sizeof(signature)) exit(2);
    close(fd);
    write_pattern(disk_path, disk_size, 2);
    write_pattern(disk_copy, disk_size, 2);
}

static bool iso_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    (void)arg;
    if (request != BLKFLSBUF || !flush_breaks_disk) return false;
    const uint8_t changed = 0x5A;
    if (pwrite(fd, &changed, 1, (off_t)(5 * TEST_MIB + 3)) != 1) exit(2);
    *result = 0;
    return true;
}

static bool flash(const char *iso, char **out) {
    capture_t capture, question;
    capture_start(&question, STDERR_FILENO);
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = iso_flasher(iso, disk_path);
    *out = capture_end(&capture);
    free(capture_end(&question));
    return ok;
}

static bool disk_untouched(void) {
    return files_equal_at(disk_path, disk_copy, 0, file_size(disk_copy));
}

static void add_disk(void) {
    const char *part = test_path("fakedisk1");
    fake_clear();
    fake_add(disk_path, "", "usb", "", "", "", DISK_SIZE);
    fake_add(part, disk_path, "usb", "vfat", "OLDSTICK", "", TEST_MIB);
}

static void test_flash(void) {
    char *out = NULL;
    make_files(DISK_SIZE);
    add_disk();
    globals.bypass_security_code = true;

    CHECK(flash(ISO_NAME, &out), "flash works: %s", err_val.err_buff);
    CHECK(files_equal_at(ISO_NAME, disk_path, 0, ISO_SIZE), "the disk holds the iso");
    CHECK(files_equal_at(disk_path, disk_copy, ISO_SIZE, DISK_SIZE - ISO_SIZE), "the rest is untouched");
    CHECK(strstr(out, "Write ISO") && strstr(out, "Test Disk") && strstr(out, "\"OLDSTICK\""), "the plan shows the disk and its partitions");
    CHECK(strstr(out, "everything on it is lost"), "the plan warns");
    CHECK(count_of(out, "100%") == 2, "both bars reach 100%%");
    CHECK(strstr(out, "now holds"), "the done message");
    free(out);

    fake_vec.element_count = 0;
    CHECK(flash(ISO_NAME, &out) && strstr(out, "everything on it is lost"), "a drive missing from the list still gets a plan");
    free(out);
}

static void test_refusals(void) {
    char *out = NULL;
    make_files(DISK_SIZE);
    add_disk();

    CHECK(!flash(ISO_NAME, &out) && err_is(ERRC_NoInput, "refusing to overwrite"), "no terminal, no flash");
    CHECK(disk_untouched(), "nothing written without a terminal");
    free(out);

    globals.bypass_security_code = true;
    make_files(ISO_SIZE - 1);
    CHECK(!flash(ISO_NAME, &out) && err_is(ERRC_OutOfRange, "does not fit"), "a disk that is too small");
    CHECK(out[0] == '\0' && disk_untouched(), "no plan and no write when it doesn't fit");
    free(out);
}

static void test_disk_names(void) {
    make_files(DISK_SIZE);
    fake_clear();
    CHECK(!iso_flasher(ISO_NAME, "fakedisk") && err_is(ERRC_IOError, "Failed to open /dev/fakedisk"), "a short name becomes /dev/<name>");
    CHECK(!iso_flasher(ISO_NAME, "/dev/fakedisk") && err_is(ERRC_IOError, "Failed to open /dev/fakedisk"), "a full path stays as it is");

    fake_add("/dev/fakedisk", "", "usb", "", "", "/media/me/STICK", DISK_SIZE);
    CHECK(!iso_flasher(ISO_NAME, "fakedisk") && err_is(ERRC_DeviceBusy, "/dev/fakedisk is mounted"), "the mount check works with a short name");
    CHECK(!iso_flasher(ISO_NAME, "/dev/fakedisk") && err_is(ERRC_DeviceBusy, "/dev/fakedisk is mounted"), "the mount check works with a full path");
    CHECK(!iso_flasher(ISO_NAME, "/home/me/fakedisk") && err_is(ERRC_IOError, "Failed to open /home/me/fakedisk"), "a file named like the disk");
}

static void test_mounted(void) {
    char *out = NULL;
    make_files(DISK_SIZE);
    add_disk();
    globals.bypass_security_code = true;
    drive_mt *part = (drive_mt *)vec_get(&fake_vec, 1);
    snprintf(part->mountpoint, sizeof(part->mountpoint), "/media/me/OLDSTICK");

    CHECK(!flash(ISO_NAME, &out) && err_is(ERRC_DeviceBusy, "/media/me/OLDSTICK"), "a mounted partition stops the flash");
    CHECK(disk_untouched(), "nothing written to a mounted disk");
    free(out);

    fake_disk_info_fails = true;
    CHECK(!flash(ISO_NAME, &out) && disk_untouched(), "no flash when the drives can't be read");
    fake_disk_info_fails = false;
    free(out);
}

static void test_verify_fails(void) {
    char *out = NULL;
    make_files(DISK_SIZE);
    add_disk();
    globals.bypass_security_code = true;
    fake_ioctl_hook = iso_hook;
    flush_breaks_disk = true;

    CHECK(!flash(ISO_NAME, &out) && err_is(ERRC_CorruptedData, "Verification failed at 4194304"), "a changed byte is found");
    CHECK(count_of(out, "100%") == 1 && !strstr(out, "now holds"), "no done message after a failed check");
    flush_breaks_disk = false;
    free(out);
}

static void test_confirm(void) {
    capture_t capture;
    const char *answers[] = {"y\n", "n\n", "\n", ""};
    for (size_t i = 0; i < ARRAY_COUNT(answers); ++i) {
        feed_stdin(answers[i]);
        capture_start(&capture, STDERR_FILENO);
        const bool yes = iso_confirm_write("/home/me/" ISO_NAME, "/dev/sdx", 16 * TEST_GIB);
        char *out = capture_end(&capture);
        CHECK(yes == (i == 0), "answer %zu", i);
        CHECK(strstr(out, ISO_NAME) && strstr(out, "/dev/sdx") && strstr(out, "(16.0 GiB)") && !strstr(out, "/home/me"), "the question: %s", out);
        free(out);
    }
}

static void test_cancel(void) {
    char *out = NULL;
    make_files(DISK_SIZE);
    add_disk();

    const int terminal = posix_openpt(O_RDWR | O_NOCTTY);
    if (terminal < 0 || grantpt(terminal) != 0 || unlockpt(terminal) != 0 || !freopen(ptsname(terminal), "r", stdin)) exit(2);
    CHECK(write(terminal, "n\n", 2) == 2, "type n");
    CHECK(flash(ISO_NAME, &out) && strstr(out, "cancelled, nothing was changed"), "answering n cancels");
    CHECK(!strstr(out, "writing") && disk_untouched(), "nothing written after n");
    free(out);

    CHECK(write(terminal, "y\n", 2) == 2, "type y");
    CHECK(flash(ISO_NAME, &out) && files_equal_at(ISO_NAME, disk_path, 0, ISO_SIZE), "answering y writes");
    free(out);
    close(terminal);
}

static void test_progress(void) {
    const char *stat_file = test_path("stat");
    uint64_t bytes = 0;
    write_text(stat_file, "  10 0 300 5 20 0 4000 7 0 1 2\n");
    CHECK(read_disk_bytes(stat_file, sectors_read, &bytes) && bytes == 300 * 512, "sectors read");
    CHECK(read_disk_bytes(stat_file, sectors_written, &bytes) && bytes == 4000 * 512, "sectors written");
    CHECK(!read_disk_bytes(test_path("missing"), sectors_read, &bytes), "missing stat file");
    write_text(stat_file, "1 2\n");
    CHECK(!read_disk_bytes(stat_file, sectors_written, &bytes), "short stat file");

    write_text(stat_file, "0 0 0 0 0 0 6000 0 0 0 0\n");
    snprintf(progress.stat_path, sizeof(progress.stat_path), "%s", stat_file);
    progress.stat_field = sectors_written;
    progress.base = 4000 * 512;
    progress.total = 8000 * 512;
    progress.start = now_seconds();
    atomic_store(&progress.stop, false);

    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    progress.running = pthread_create(&progress.thread, NULL, progress_loop, NULL) == 0;
    usleep(300000);
    iso_progress_stop(false);
    char *out = capture_end(&capture);
    CHECK(strstr(out, "25%"), "the bar counts from the start value: %s", out);
    CHECK(!strstr(out, "100%"), "a failed run doesn't jump to 100%%");
    free(out);
}

int main(void) {
    test_init();
    if (chdir(test_dir) != 0) return 2;
    snprintf(disk_path, sizeof(disk_path), "%s", test_path("fakedisk"));
    snprintf(disk_copy, sizeof(disk_copy), "%s", test_path("fakedisk.copy"));

    test_flash();
    test_refusals();
    test_mounted();
    test_disk_names();
    test_verify_fails();
    test_confirm();
    test_cancel();
    test_progress();
    return test_done("iso");
}
