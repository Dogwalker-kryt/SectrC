#include "test.h"
#include "../src/mount/mount.c"

static void test_check_mountable(void) {
    fake_add("/dev/sdb", "", "usb", "", "", "", TEST_GIB);
    fake_add("/dev/sdb1", "/dev/sdb", "usb", "vfat", "STICK", "", TEST_GIB);
    fake_add("/dev/sdc", "", "usb", "exfat", "BIG", "", TEST_GIB);
    fake_add("/dev/sdd", "", "usb", "", "", "", TEST_GIB);
    fake_add("/dev/sde1", "", "usb", "crypto_LUKS", "", "", TEST_GIB);
    fake_add("/dev/sde2", "", "usb", "swap", "", "", TEST_GIB);
    fake_add("/dev/sde3", "", "usb", "ext4", "", "/data", TEST_GIB);
    fake_add("/dev/sde4", "", "usb", "LVM2_member", "", "", TEST_GIB);
    fake_add("/dev/sde5", "", "usb", "linux_raid_member", "", "", TEST_GIB);
    const drive_mt *d = fake_vec.data;

    CHECK(check_mountable(&fake_vec, &d[1]), "partition with a filesystem");
    CHECK(check_mountable(&fake_vec, &d[2]), "disk with a filesystem and no partition table");
    CHECK(!check_mountable(&fake_vec, &d[0]) && err_is(ERRC_InvalidDevice, "mount one of its partitions"), "disk with partitions");
    CHECK(!check_mountable(&fake_vec, &d[3]) && err_is(ERRC_InvalidDevice, "No filesystem found"), "empty disk");
    CHECK(!check_mountable(&fake_vec, &d[4]) && err_is(ERRC_InvalidDevice, "encrypted (LUKS)"), "LUKS");
    CHECK(!check_mountable(&fake_vec, &d[5]) && err_is(ERRC_InvalidDevice, "swap space"), "swap");
    CHECK(!check_mountable(&fake_vec, &d[6]) && err_is(ERRC_DeviceBusy, "already mounted at /data"), "already mounted");
    CHECK(!check_mountable(&fake_vec, &d[7]) && err_is(ERRC_InvalidDevice, "LVM volume"), "LVM");
    CHECK(!check_mountable(&fake_vec, &d[8]) && err_is(ERRC_InvalidDevice, "RAID"), "RAID");
    fake_clear();
}

static void test_mountpoint(void) {
    bool created = true;
    char empty[PATH_MAX], fresh[PATH_MAX], full[PATH_MAX], file[PATH_MAX];
    snprintf(empty, sizeof(empty), "%s", test_path("empty"));
    snprintf(fresh, sizeof(fresh), "%s", test_path("fresh"));
    snprintf(full, sizeof(full), "%s", test_path("full"));
    snprintf(file, sizeof(file), "%s", test_path("afile"));
    mkdir(empty, 0755);
    mkdir(full, 0755);
    write_text(test_path("full/x"), "x");
    write_text(file, "x");

    CHECK(prepare_mountpoint(empty, &created) && !created, "an empty folder is used as it is");
    CHECK(prepare_mountpoint(fresh, &created) && created, "a missing folder is created");

    struct stat st;
    CHECK(stat(fresh, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0755, "  ...with mode 0755");
    CHECK(!prepare_mountpoint("mnt/usb", &created) && err_is(ERRC_InvalidInput, "absolute path"), "relative path");
    CHECK(!prepare_mountpoint(file, &created) && err_is(ERRC_InvalidInput, "is not a folder"), "a file");
    CHECK(!prepare_mountpoint(full, &created) && err_is(ERRC_InvalidInput, "is not empty"), "a folder with files");
    CHECK(!prepare_mountpoint(test_path("no/such/parent"), &created) && !created && err_is(ERRC_IOError, "Failed to create"), "missing parent folder");
}

static void test_owner_options(void) {
    char data[MOUNT_DATA_SIZE];

    setenv("SUDO_UID", "1000", 1);
    setenv("SUDO_GID", "1001", 1);
    owner_options("vfat", data, sizeof(data));
    CHECK(strcmp(data, "uid=1000,gid=1001") == 0, "vfat under sudo: '%s'", data);
    owner_options("exfat", data, sizeof(data));
    CHECK(data[0] != '\0', "exfat gets an owner");
    owner_options("ntfs", data, sizeof(data));
    CHECK(data[0] != '\0', "ntfs gets an owner");
    owner_options("ext4", data, sizeof(data));
    CHECK(data[0] == '\0', "ext4 has real owners");

    setenv("SUDO_UID", "1000,umask=000", 1);
    owner_options("vfat", data, sizeof(data));
    CHECK(data[0] == '\0', "extra options in SUDO_UID are not passed on");

    unsetenv("SUDO_UID");
    unsetenv("SUDO_GID");
    owner_options("vfat", data, sizeof(data));
    CHECK(data[0] == '\0', "no options without sudo");
}

static void test_do_mount(void) {
    drive_mt stick;
    memset(&stick, 0, sizeof(stick));
    snprintf(stick.name, sizeof(stick.name), "/dev/sdx1");
    snprintf(stick.fstype, sizeof(stick.fstype), "vfat");
    bool read_only = true;

    fake_clear();
    CHECK(do_mount(&stick, "/mnt/usb", &read_only) && !read_only && fake_mount.calls == 1, "mounted read-write");
    CHECK(strcmp(fake_mount.source, "/dev/sdx1") == 0 && strcmp(fake_mount.target, "/mnt/usb") == 0 && strcmp(fake_mount.type, "vfat") == 0, "source, target and type");
    CHECK(fake_mount.flags == (MS_NOSUID | MS_NODEV), "nosuid and nodev");

    fake_clear();
    fake_mount.fail_errno[0] = EROFS;
    CHECK(do_mount(&stick, "/mnt/usb", &read_only) && read_only && fake_mount.calls == 2 && (fake_mount.flags & MS_RDONLY), "write-protected drives are mounted read-only");

    fake_clear();
    fake_mount.fail_errno[0] = EACCES;
    fake_mount.fail_errno[1] = EACCES;
    CHECK(!do_mount(&stick, "/mnt/usb", &read_only) && fake_mount.calls == 2 && err_is(ERRC_IOError, "Permission denied"), "read-only retry fails too");

    fake_clear();
    fake_mount.fail_errno[0] = EBUSY;
    CHECK(!do_mount(&stick, "/mnt/usb", &read_only) && fake_mount.calls == 1 && err_is(ERRC_DeviceBusy, "in use"), "busy, no retry");

    fake_clear();
    fake_mount.fail_errno[0] = ENODEV;
    CHECK(!do_mount(&stick, "/mnt/usb", &read_only) && err_is(ERRC_InvalidDevice, "no driver for vfat"), "no driver");

    fake_clear();
    fake_mount.fail_errno[0] = EINVAL;
    CHECK(!do_mount(&stick, "/mnt/usb", &read_only) && err_is(ERRC_CorruptedData, "looks damaged"), "damaged filesystem");

    fake_clear();
    snprintf(stick.fstype, sizeof(stick.fstype), "ntfs");
    CHECK(do_mount(&stick, "/mnt/win", &read_only) && strcmp(fake_mount.type, "ntfs3") == 0, "ntfs uses the ntfs3 driver");
    fake_clear();
}

static bool run_mount(const char *name, const char *mountpoint, char **out) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = disk_mount(name, mountpoint);
    *out = capture_end(&capture);
    return ok;
}

static void test_disk_mount(void) {
    char mountpoint[PATH_MAX], *out = NULL;
    snprintf(mountpoint, sizeof(mountpoint), "%s", test_path("usb"));
    struct stat st;

    fake_clear();
    fake_add("/dev/sdx", "", "usb", "", "", "", 32 * TEST_GIB);
    fake_add("/dev/sdx1", "/dev/sdx", "usb", "vfat", "STICK", "", 32 * TEST_GIB);

    CHECK(run_mount("sdx1", mountpoint, &out) && strstr(out, "mounted at"), "mount by name: '%s'", out);
    CHECK(strcmp(fake_mount.source, "/dev/sdx1") == 0 && strcmp(fake_mount.target, mountpoint) == 0, "mounts the right drive at the right place");
    free(out);
    rmdir(mountpoint);

    fake_mount.calls = 0;
    fake_mount.fail_errno[0] = EINVAL;
    CHECK(!run_mount("sdx1", mountpoint, &out) && err_is(ERRC_CorruptedData, "looks damaged"), "mount fails");
    free(out);
    CHECK(stat(mountpoint, &st) != 0, "the created folder is removed again");
    fake_mount.fail_errno[0] = 0;

    CHECK(!run_mount("sdx", mountpoint, &out) && err_is(ERRC_InvalidDevice, "whole disk"), "whole disk with partitions");
    free(out);
    CHECK(!run_mount("sectrc-test-nonexistent", mountpoint, &out) && err_is(ERRC_DeviceNotFound, "sectrc-test-nonexistent"), "unknown name");
    free(out);
    CHECK(!run_mount("/home/me/sdx1", mountpoint, &out) && err_is(ERRC_DeviceNotFound, "/home/me/sdx1"), "a file named like the partition");
    free(out);

    fake_root = false;
    CHECK(!run_mount("sdx1", mountpoint, &out) && err_is(ERRC_PermissionDenied, "root"), "needs root");
    free(out);
    CHECK(stat(mountpoint, &st) != 0, "no folder is created when it is refused");
    fake_clear();
}

static void test_disk_unmount(void) {
    fake_clear();
    CHECK(disk_unmount("/mnt/usb") && strcmp(fake_umount_target, "/mnt/usb") == 0, "unmount");

    fake_umount_errno = EBUSY;
    CHECK(!disk_unmount("/mnt/usb") && err_is(ERRC_ProcessFailure, strerror(EBUSY)), "busy mount point");

    fake_clear();
    fake_root = false;
    CHECK(!disk_unmount("/mnt/usb") && err_is(ERRC_PermissionDenied, "root"), "needs root");
    fake_clear();
}

int main(void) {
    test_init();
    test_check_mountable();
    test_mountpoint();
    test_owner_options();
    test_do_mount();
    test_disk_mount();
    test_disk_unmount();
    return test_done("mount");
}
