#include "test.h"
#include "../src/clone/clone.c"

#define SRC_SIZE (10 * TEST_MIB + 12345)
#define DEST_SIZE (12 * TEST_MIB)

static char src_disk[PATH_MAX], dest_disk[PATH_MAX], src_copy[PATH_MAX], dest_copy[PATH_MAX];
static int dest_sector_size = 512;
static bool flush_fails;

static bool clone_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    if (request == BLKSSZGET && fd_path_is(fd, dest_disk)) {
        *(int *)arg = dest_sector_size;
        *result = 0;
        return true;
    }
    if (request == BLKFLSBUF && flush_fails) {
        errno = EIO;
        *result = -1;
        return true;
    }
    return false;
}

static void make_disks(uint64_t dest_size) {
    write_pattern(src_disk, SRC_SIZE, 1);
    write_pattern(src_copy, SRC_SIZE, 1);
    write_pattern(dest_disk, dest_size, 2);
    write_pattern(dest_copy, dest_size, 2);
}

static bool src_untouched(void) {
    return files_equal_at(src_disk, src_copy, 0, SRC_SIZE);
}

static bool dest_untouched(void) {
    return files_equal_at(dest_disk, dest_copy, 0, file_size(dest_copy));
}

static void test_sizes(void) {
    CHECK(check_sizes("/dev/sda", 100, "/dev/sdb", 100), "same size");
    CHECK(check_sizes("/dev/sda", 100, "/dev/sdb", 200), "bigger target");
    CHECK(!check_sizes("/dev/sda", 32 * TEST_GIB, "/dev/sdb", 32 * TEST_GIB - 512), "smaller target");
    CHECK(err_is(ERRC_OutOfRange, "/dev/sda has 34359738368 bytes (32.0 GiB), /dev/sdb only 34359737856 bytes (32.0 GiB)"), "exact sizes in the message");

    CHECK(strcmp(copy_error(ENODATA), "the source ended early") == 0, "ENODATA");
    CHECK(strcmp(copy_error(ENOSPC), "the target is full") == 0, "ENOSPC");
    CHECK(strcmp(copy_error(EIO), strerror(EIO)) == 0, "other errors use strerror");
}

static void test_find_pair(void) {
    fake_add("/dev/sda", "", "usb", "", "", "", 32 * TEST_GIB);
    fake_add("/dev/sda1", "/dev/sda", "usb", "vfat", "EFI", "", 512 * TEST_MIB);
    fake_add("/dev/sda2", "/dev/sda", "usb", "ext4", "root", "", 31 * TEST_GIB);
    fake_add("/dev/sdb", "", "usb", "", "", "", 64 * TEST_GIB);
    fake_add("/dev/sdc", "", "ata", "", "", "", 500 * TEST_GIB);
    fake_add("/dev/sdd", "", "ata", "", "", "", TEST_GIB);
    fake_add("/dev/sdd1", "/dev/sdd", "ata", "ext4", "", "/mnt/data", TEST_GIB);
    const drive_mt *src = NULL, *dest = NULL;

    CHECK(find_pair(&fake_vec, "sda", "sdb", &src, &dest) && strcmp(src->name, "/dev/sda") == 0 && strcmp(dest->name, "/dev/sdb") == 0, "disk to disk");
    CHECK(find_pair(&fake_vec, "/dev/sda", "/dev/sdc/", &src, &dest), "path forms");
    CHECK(find_pair(&fake_vec, "sda1", "sda2", &src, &dest), "sibling partitions");
    CHECK(!find_pair(&fake_vec, "sda", "/dev/sda", &src, &dest) && err_is(ERRC_InvalidInput, "same device"), "same device");
    CHECK(!find_pair(&fake_vec, "sda", "sda1", &src, &dest) && err_is(ERRC_InvalidInput, "/dev/sda1 is a partition of /dev/sda"), "target inside the source");
    CHECK(!find_pair(&fake_vec, "sda2", "sda", &src, &dest) && err_is(ERRC_InvalidInput, "/dev/sda2 is a partition of /dev/sda"), "source inside the target");
    CHECK(!find_pair(&fake_vec, "sda", "sdd", &src, &dest) && err_is(ERRC_DeviceBusy, "/dev/sdd1 is mounted at /mnt/data"), "mounted target");
    CHECK(!find_pair(&fake_vec, "sdd", "sdc", &src, &dest) && err_is(ERRC_DeviceBusy, "can't change while it's copied"), "mounted source");
    CHECK(!find_pair(&fake_vec, "sdx", "sdb", &src, &dest) && err_is(ERRC_DeviceNotFound, "'sdx' (source)"), "unknown source");
    CHECK(!find_pair(&fake_vec, "sda", "sdx", &src, &dest) && err_is(ERRC_DeviceNotFound, "'sdx' (target)"), "unknown target");
    CHECK(!find_pair(&fake_vec, "", "sdb", &src, &dest) && err_is(ERRC_InvalidInput, "not a valid disk name (source)"), "empty source");
    fake_clear();
}

static void test_copy_and_verify(void) {
    make_disks(DEST_SIZE);
    fd_t *disks = open_disks(src_disk, dest_disk);
    CHECK(disks != NULL, "open both");
    if (!disks) return;

    capture_t capture;
    uint64_t copied = 0;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = clone_copy(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE, &copied);
    char *out = capture_end(&capture);
    CHECK(ok && copied == SRC_SIZE, "copies everything");
    CHECK(strstr(out, "100%"), "progress reaches 100%%");
    free(out);
    CHECK(files_equal_at(src_disk, dest_disk, 0, SRC_SIZE), "target matches the source");
    CHECK(files_equal_at(dest_disk, dest_copy, SRC_SIZE, DEST_SIZE - SRC_SIZE), "the rest of the target is untouched");
    CHECK(src_untouched(), "the source is untouched");

    uint64_t bad_at = 1;
    fake_ioctl_hook = clone_hook;
    CHECK(verify_disks(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE, &bad_at) == 0, "verify passes");
    CHECK(verify_disks(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE + 4096, &bad_at) == 3 && bad_at == 8 * TEST_MIB, "short source, at %" PRIu64, bad_at);

    const uint8_t changed = 0x5A;
    CHECK(pwrite(disks[CLONE_DEST_IDX], &changed, 1, (off_t)(5 * TEST_MIB + 3)) == 1, "change one byte");
    CHECK(verify_disks(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE, &bad_at) == 1 && bad_at == CLONE_BUFFER_SIZE, "verify finds it, at %" PRIu64, bad_at);
    flush_fails = true;
    CHECK(verify_disks(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE, &bad_at) == 2, "cache flush fails");
    flush_fails = false;

    capture_start(&capture, STDOUT_FILENO);
    errno = 0;
    const bool past_end = clone_copy(disks[CLONE_SRC_IDX], disks[CLONE_DEST_IDX], SRC_SIZE + 4096, &copied);
    const int32_t past_end_errno = errno;
    free(capture_end(&capture));
    CHECK(!past_end && past_end_errno == ENODATA && copied == SRC_SIZE, "a source shorter than its size gives ENODATA");

    close_disks(disks);
    free(disks);

    const int read_only = open(dest_disk, O_RDONLY);
    const int src = open(src_disk, O_RDONLY);
    capture_start(&capture, STDOUT_FILENO);
    errno = 0;
    const bool write_error = clone_copy(src, read_only, SRC_SIZE, &copied);
    const int32_t write_errno = errno;
    free(capture_end(&capture));
    CHECK(!write_error && write_errno == EBADF && copied == 0, "a write error stops the copy");
    close(read_only);
    close(src);
}

static bool clone(const char *dest, const char *src, char **out) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = disk_clone(dest, src);
    *out = capture_end(&capture);
    return ok;
}

static void add_disks(uint64_t dest_size) {
    fake_clear();
    fake_ioctl_hook = clone_hook;
    fake_add(src_disk, "", "usb", "", "", "", SRC_SIZE);
    fake_add(dest_disk, "", "usb", "", "", "", dest_size);
}

static void test_disk_clone(void) {
    char *out = NULL;

    add_disks(DEST_SIZE);
    make_disks(DEST_SIZE);
    globals.bypass_security_code = true;
    CHECK(clone(dest_disk, src_disk, &out), "clone with -y");
    CHECK(strstr(out, "is now a copy of") && strstr(out, "srcdisk") && strstr(out, "dstdisk"), "done screen: '%s'", out);
    free(out);
    CHECK(files_equal_at(src_disk, dest_disk, 0, SRC_SIZE), "target matches the source");
    CHECK(files_equal_at(dest_disk, dest_copy, SRC_SIZE, DEST_SIZE - SRC_SIZE), "the rest of the target is untouched");
    CHECK(src_untouched(), "the source is untouched");

    make_disks(DEST_SIZE);
    CHECK(clone("dstdisk", "srcdisk", &out), "names without a path work");
    free(out);
    CHECK(files_equal_at(src_disk, dest_disk, 0, SRC_SIZE), "target matches the source");

    make_disks(DEST_SIZE);
    CHECK(!clone("/home/me/dstdisk", src_disk, &out) && err_is(ERRC_DeviceNotFound, "'/home/me/dstdisk' (target)"), "a file named like the target disk");
    free(out);
    CHECK(!clone(dest_disk, "./srcdisk", &out) && err_is(ERRC_DeviceNotFound, "'./srcdisk' (source)"), "a file named like the source disk");
    free(out);
    CHECK(dest_untouched() && src_untouched(), "nothing written to the real disks");

    make_disks(DEST_SIZE);
    globals.bypass_security_code = false;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_NoInput, "stdin is not a terminal"), "no terminal to ask on");
    free(out);
    CHECK(dest_untouched(), "nothing written without confirmation");

    globals.bypass_security_code = true;
    fake_add(test_path("srcdisk1"), src_disk, "usb", "ext4", "", "/mnt/src", TEST_MIB);
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_DeviceBusy, "is mounted at /mnt/src"), "mounted source");
    free(out);

    add_disks(DEST_SIZE);
    globals.bypass_security_code = true;
    fake_add(test_path("dstdisk1"), dest_disk, "usb", "vfat", "", "/mnt/dest", TEST_MIB);
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_DeviceBusy, "is mounted at /mnt/dest"), "mounted target");
    free(out);
    CHECK(dest_untouched(), "a mounted target is not written");

    add_disks(SRC_SIZE - 512);
    make_disks(SRC_SIZE - 512);
    globals.bypass_security_code = true;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_OutOfRange, "only"), "target too small");
    free(out);
    CHECK(dest_untouched(), "a too small target is not written");

    add_disks(DEST_SIZE);
    make_disks(DEST_SIZE);
    globals.bypass_security_code = true;
    dest_sector_size = 4096;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_InvalidDevice, "uses 4096, the copied partition table would be broken"), "different sector sizes");
    free(out);
    dest_sector_size = 512;
    CHECK(dest_untouched(), "nothing written with different sector sizes");

    CHECK(!clone(src_disk, src_disk, &out) && err_is(ERRC_InvalidInput, "same device"), "same device");
    free(out);

    fake_open_errno = EBUSY;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_DeviceBusy, "is in use"), "busy device");
    free(out);
    fake_open_errno = 0;

    CHECK(!clone("sectrc-test-nonexistent", src_disk, &out) && err_is(ERRC_DeviceNotFound, "(target)"), "unknown target");
    free(out);

    fake_disk_info_fails = true;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_IOError, "fake failure"), "disk list fails");
    free(out);
    fake_disk_info_fails = false;

    fake_root = false;
    CHECK(!clone(dest_disk, src_disk, &out) && err_is(ERRC_PermissionDenied, "root"), "needs root");
    free(out);
    CHECK(dest_untouched(), "nothing written by any refused clone");
    fake_clear();
}

int main(void) {
    test_init();
    snprintf(src_disk, sizeof(src_disk), "%s", test_path("srcdisk"));
    snprintf(dest_disk, sizeof(dest_disk), "%s", test_path("dstdisk"));
    snprintf(src_copy, sizeof(src_copy), "%s", test_path("srcdisk.orig"));
    snprintf(dest_copy, sizeof(dest_copy), "%s", test_path("dstdisk.orig"));
    fake_ioctl_hook = clone_hook;

    test_sizes();
    test_find_pair();
    test_copy_and_verify();
    test_disk_clone();
    return test_done("clone");
}
