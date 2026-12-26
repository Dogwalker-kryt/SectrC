#include "test.h"
#include "../src/list_drives/list_drives.h"

static char *list(const char *name, bool *found) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    *found = print_disk_infos(fake_vec.data, fake_vec.element_count, name);
    return capture_end(&capture);
}

static void add_drives(void) {
    fake_add("/dev/sda", "", "ata", "", "", "", 1024 * TEST_GIB);
    fake_add("/dev/sda1", "/dev/sda", "ata", "ext4", "system", test_dir, 1000 * TEST_GIB);
    fake_add("/dev/sda2", "/dev/sda", "ata", "swap", "", "", 16 * TEST_GIB);
    fake_add("/dev/sdb", "", "usb", "", "", "", 32 * TEST_GIB);
    fake_add("/dev/sdc", "", "usb", "exfat", "BIG", "", 64 * TEST_GIB);
}

static void test_overview(void) {
    bool found = false;
    add_drives();

    char *out = list(NULL, &found);
    CHECK(found, "found drives");
    CHECK(strstr(out, "sda") && strstr(out, "sda1") && strstr(out, "Test Disk") && strstr(out, "SATA"), "disk header: '%s'", out);
    CHECK(strstr(out, "[swap]"), "swap partition");
    CHECK(strstr(out, "no partitions"), "disk without partitions");
    CHECK(strstr(out, "exfat"), "disk with a filesystem and no partition table");
    CHECK(strstr(out, "%"), "usage bar for the mounted partition");
    CHECK(strstr(out, "3 disks") && strstr(out, "2 partitions"), "summary line");
    free(out);

    out = list("", &found);
    CHECK(found && strstr(out, "3 disks"), "an empty name lists everything");
    free(out);
    fake_clear();
}

static void test_details(void) {
    bool found = false;
    add_drives();

    char *out = list("sda1", &found);
    CHECK(found && strstr(out, "partition of sda") && strstr(out, "ext4") && strstr(out, test_dir) && strstr(out, "used of"), "partition card: '%s'", out);
    free(out);

    out = list("/dev/sda", &found);
    CHECK(found && count_of(out, "Filesystem") == 3, "a disk shows itself and its partitions");
    free(out);

    out = list("/home/me/sda", &found);
    CHECK(!found && out[0] == '\0', "a file named like the disk: '%s'", out);
    free(out);

    out = list("sdz", &found);
    CHECK(!found, "unknown name");
    free(out);
    fake_clear();

    out = list(NULL, &found);
    CHECK(!found && strstr(out, "0 disks"), "no drives at all");
    free(out);
}

int main(void) {
    test_init();
    test_overview();
    test_details();
    return test_done("list");
}
