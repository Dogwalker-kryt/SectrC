#include "test.h"
#include "../src/overwriter/overwriter.c"
#include <dirent.h>

#define DISK_SIZE (3 * TEST_MIB + 4097)

static char disk[PATH_MAX], part[PATH_MAX], disk_copy[PATH_MAX];
static int32_t secure_discard_errno, discard_errno;

static bool discard_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    (void)fd;
    (void)arg;
    if (request != BLKSECDISCARD && request != BLKDISCARD) return false;
    const int32_t error = request == BLKSECDISCARD ? secure_discard_errno : discard_errno;
    errno = error;
    *result = error ? -1 : 0;
    return true;
}

static bool overwrite(const char *name, char **out) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = disk_overwrite(name);
    *out = capture_end(&capture);
    return ok;
}

static void make_disk(uint64_t size) {
    fake_clear();
    write_pattern(disk, size, 3);
    write_pattern(disk_copy, size, 3);
    fake_add(disk, "", "usb", "", "", "", size);
}

static bool disk_untouched(void) {
    return files_equal_at(disk, disk_copy, 0, file_size(disk_copy));
}

static void test_zero_fill(void) {
    char *out = NULL;
    support_t support;
    check_support("fakedisk", &support);
    CHECK(!support.blkdiscard && !support.blksecurediscard, "a disk without sysfs entry has no discard");

    make_disk(DISK_SIZE);
    globals.bypass_security_code = true;
    CHECK(overwrite(disk, &out), "overwrite with -y");
    CHECK(strstr(out, "erased") && strstr(out, "zero fill") && strstr(out, "100%"), "done screen: '%s'", out);
    free(out);
    CHECK(file_is_zero(disk) && file_size(disk) == DISK_SIZE, "every byte is zero, the size is unchanged");

    make_disk(DISK_SIZE);
    write_pattern(part, TEST_MIB + 1, 4);
    fake_add(part, disk, "usb", "ext4", "data", "", TEST_MIB + 1);
    globals.bypass_security_code = true;
    CHECK(overwrite("fakedisk1", &out), "overwrite a partition by name");
    free(out);
    CHECK(file_is_zero(part), "the partition is zero");
    CHECK(disk_untouched(), "the disk around it is untouched");
}

static void test_refusals(void) {
    char *out = NULL;

    make_disk(DISK_SIZE);
    CHECK(!overwrite(disk, &out) && err_is(ERRC_NoInput, "stdin is not a terminal"), "no terminal to ask on");
    free(out);
    CHECK(disk_untouched(), "nothing written without confirmation");

    make_disk(DISK_SIZE);
    globals.bypass_security_code = true;
    fake_add(part, disk, "usb", "ext4", "", "/mnt/usb", TEST_MIB);
    CHECK(!overwrite(disk, &out) && err_is(ERRC_DeviceBusy, "is mounted at /mnt/usb"), "a mounted partition protects the disk");
    free(out);
    CHECK(disk_untouched(), "a mounted disk is not written");

    make_disk(DISK_SIZE);
    globals.bypass_security_code = true;
    fake_open_errno = EBUSY;
    CHECK(!overwrite(disk, &out) && err_val.errc != ERRC_ZERO, "a busy device is refused");
    err_reset();
    free(out);
    fake_open_errno = 0;

    make_disk(0);
    globals.bypass_security_code = true;
    CHECK(!overwrite(disk, &out) && err_is(ERRC_IOError, "size is 0"), "an empty drive is refused");
    free(out);

    CHECK(!overwrite("sectrc-test-nonexistent", &out) && err_is(ERRC_DeviceNotFound, "sectrc-test-nonexistent"), "unknown name");
    free(out);
    make_disk(DISK_SIZE);
    globals.bypass_security_code = true;
    CHECK(!overwrite("/home/me/fakedisk", &out) && err_is(ERRC_DeviceNotFound, "/home/me/fakedisk"), "a file named like the disk");
    free(out);
    CHECK(disk_untouched(), "the disk with the same name is not written");
    CHECK(!overwrite("", &out) && err_is(ERRC_InvalidInput, "not a valid disk name"), "empty name");
    free(out);

    make_disk(DISK_SIZE);
    fake_root = false;
    CHECK(!overwrite(disk, &out) && err_is(ERRC_PermissionDenied, "root"), "needs root");
    free(out);
    CHECK(disk_untouched(), "nothing written by any refused overwrite");
    fake_clear();
}

static bool find_discard_disk(char *name, size_t name_size) {
    DIR *dir = opendir("/sys/block");
    const struct dirent *entry;
    bool found = false;
    while (dir && !found && (entry = readdir(dir))) {
        if (entry->d_name[0] == '.' || strncmp(entry->d_name, "loop", 4) == 0) continue;
        support_t support;
        check_support(entry->d_name, &support);
        if (support.blkdiscard) found = snprintf(name, name_size, "%.63s", entry->d_name) > 0;
    }
    if (dir) closedir(dir);
    return found;
}

static void test_discard(void) {
    char name[DEVICE_NAME_SIZE], *out = NULL;
    if (!find_discard_disk(name, sizeof(name))) {
        printf("  (no disk with discard support, discard checks skipped)\n");
        return;
    }

    char fake[PATH_MAX];
    snprintf(fake, sizeof(fake), "%s", test_path(name));
    fake_clear();
    write_pattern(fake, DISK_SIZE, 5);
    fake_add(fake, "", "nvme", "", "", "", DISK_SIZE);
    fake_ioctl_hook = discard_hook;
    globals.bypass_security_code = true;

    secure_discard_errno = 0;
    CHECK(overwrite(fake, &out) && strstr(out, "secure discard"), "secure discard is tried first");
    free(out);

    fake_ioctl_hook = discard_hook;
    globals.bypass_security_code = true;
    secure_discard_errno = EOPNOTSUPP;
    discard_errno = 0;
    CHECK(overwrite(fake, &out) && strstr(out, ", discard"), "falls back to discard: '%s'", out);
    free(out);

    fake_ioctl_hook = discard_hook;
    globals.bypass_security_code = true;
    discard_errno = EIO;
    CHECK(!overwrite(fake, &out) && err_is(ERRC_IOError, strerror(EIO)), "a failing discard is an error");
    free(out);
    fake_clear();
}

int main(void) {
    test_init();
    snprintf(disk, sizeof(disk), "%s", test_path("fakedisk"));
    snprintf(part, sizeof(part), "%s", test_path("fakedisk1"));
    snprintf(disk_copy, sizeof(disk_copy), "%s", test_path("fakedisk.orig"));

    test_zero_fill();
    test_refusals();
    test_discard();
    return test_done("overwrite");
}
