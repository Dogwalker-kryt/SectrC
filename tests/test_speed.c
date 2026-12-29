#define _XOPEN_SOURCE 600
#include "test.h"
#include <sys/mount.h>
#include <sys/param.h>
#include <time.h>
#include <unistd.h>

#define DISK_SIZE (12 * TEST_MIB)

static char disk_path[PATH_MAX], disk_copy[PATH_MAX];
static uint64_t readable, writable, bytes_put;
static time_t fake_seconds;
static uint32_t syncs;
static bool has_terminal, sync_fails;

/**
 * @brief Every look at the clock takes one second, so the tests are fast and the speeds are exact.
 */
static int32_t fake_clock(clockid_t id, struct timespec *now) {
    (void)id;
    now->tv_sec = ++fake_seconds;
    now->tv_nsec = 0;
    return 0;
}

static ssize_t fake_pread(int32_t fd, void *buffer, size_t size, off_t offset) {
    if ((uint64_t)offset >= readable) { errno = EIO; return -1; }
    return pread(fd, buffer, MIN(size, readable - (uint64_t)offset), offset);
}

static ssize_t fake_pwrite(int32_t fd, const void *buffer, size_t size, off_t offset) {
    if ((uint64_t)offset >= writable) { errno = EIO; return -1; }
    const ssize_t put = pwrite(fd, buffer, size, offset);
    if (put > 0) bytes_put += (uint64_t)put;
    return put;
}

static int32_t fake_fdatasync(int32_t fd) {
    (void)fd;
    ++syncs;
    if (sync_fails) errno = EIO;
    return sync_fails ? -1 : 0;
}

static int32_t fake_isatty(int32_t fd) {
    (void)fd;
    return has_terminal;
}

#define clock_gettime fake_clock
#define pread fake_pread
#define pwrite fake_pwrite
#define fdatasync fake_fdatasync
#define isatty fake_isatty
#include "../src/speed/disk_speed.c"
#include "../src/speed/speed_ui.c"
#undef pread
#undef pwrite

static void make_disk(void) {
    fake_clear();
    write_pattern(disk_path, DISK_SIZE, 3);
    write_pattern(disk_copy, DISK_SIZE, 3);
    fake_add(disk_path, "", "usb", "", "", "", DISK_SIZE);
    readable = writable = UINT64_MAX;
    bytes_put = 0;
    syncs = 0;
    has_terminal = sync_fails = false;
}

static bool disk_untouched(void) {
    return file_size(disk_path) == DISK_SIZE && files_equal_at(disk_path, disk_copy, 0, DISK_SIZE);
}

static bool speed_of(char **out) {
    capture_t capture, question;
    capture_start(&question, STDERR_FILENO);
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = disk_speed(disk_path);
    *out = drop_bold(capture_end(&capture));
    free(capture_end(&question));
    return ok;
}

static void test_both(void) {
    char *out = NULL;
    make_disk();
    globals.bypass_security_code = true;
    CHECK(speed_of(&out), "both tests work: %s", err_val.err_buff);
    CHECK(strstr(out, "Test Disk") && strstr(out, "USB") && strstr(out, "12.0 MiB"), "the header shows the disk: '%s'", out);
    CHECK(strstr(out, "1.00 MiB/s") && strstr(out, "6.00 MiB/s"), "read 10 MiB in 10 s, write 12 MiB in 2 s: '%s'", out);
    CHECK(bytes_put == DISK_SIZE && syncs == 2, "every byte is written once and synced after each step");
    CHECK(disk_untouched(), "the data is the same afterwards");
    free(out);
}

static void test_confirm(void) {
    char *out = NULL;
    make_disk();
    CHECK(speed_of(&out) && strstr(out, "no terminal") && strstr(out, "not measured"), "no terminal, only read: '%s'", out);
    CHECK(bytes_put == 0, "nothing written without a terminal");
    free(out);

    make_disk();
    has_terminal = true;
    feed_stdin("n\n");
    CHECK(speed_of(&out) && strstr(out, "1.00 MiB/s") && strstr(out, "not measured"), "no means only read: '%s'", out);
    CHECK(bytes_put == 0, "nothing written after a no");
    free(out);

    make_disk();
    has_terminal = true;
    feed_stdin("y\n");
    CHECK(speed_of(&out) && strstr(out, "6.00 MiB/s") && disk_untouched(), "yes tests writing: '%s'", out);
    free(out);
}

static double write_test(void) {
    const fd_t fd = open(disk_path, O_RDWR | O_CLOEXEC);
    if (fd < 0) exit(2);
    const double speed = measure_write(fd);
    close(fd);
    return speed;
}

static void test_write_faults(void) {
    make_disk();
    readable = 5 * TEST_MIB + 512;
    CHECK(write_test() > 0 && bytes_put == readable, "only what was read is written back");
    CHECK(disk_untouched(), "a read error in the middle destroys nothing");

    make_disk();
    readable = 0;
    CHECK(write_test() == -1 && err_is(ERRC_IOError, "Failed to read data") && bytes_put == 0, "nothing readable, nothing written");

    make_disk();
    writable = 8 * TEST_MIB;
    CHECK(write_test() == -1 && err_is(ERRC_IOError, "at byte 8388608") && disk_untouched(), "write error");

    make_disk();
    sync_fails = true;
    CHECK(write_test() == -1 && err_is(ERRC_IOError, "Failed to write data") && disk_untouched(), "sync error");
}

static void test_refusals(void) {
    char *out = NULL;
    make_disk();
    globals.bypass_security_code = true;
    fake_open_errno = EBUSY;
    CHECK(!speed_of(&out) && err_is(ERRC_DeviceBusy, "is in use") && out[0] == '\0' && bytes_put == 0, "a disk in use");
    free(out);

    make_disk();
    globals.bypass_security_code = true;
    readable = 3 * TEST_MIB;
    CHECK(!speed_of(&out) && err_is(ERRC_IOError, "Failed to measure read speed") && bytes_put == 0, "no write test after a read error");
    free(out);
}

int main(void) {
    test_init();
    snprintf(disk_path, sizeof(disk_path), "%s", test_path("fakedisk"));
    snprintf(disk_copy, sizeof(disk_copy), "%s", test_path("fakedisk.orig"));
    test_both();
    test_confirm();
    test_write_faults();
    test_refusals();
    return test_done("speed");
}
