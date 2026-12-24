#include "test.h"
#include "../src/sectr_helper/sectr_helper.h"
#include "../src/vector/vector.h"

static void test_device_basename(void) {
    char name[DEVICE_NAME_SIZE], tiny[4];

    CHECK(device_basename("sda", name, sizeof(name)) && strcmp(name, "sda") == 0, "plain name");
    CHECK(device_basename("/dev/nvme0n1", name, sizeof(name)) && strcmp(name, "nvme0n1") == 0, "full path");
    CHECK(device_basename("/dev/nvme0n1p2///", name, sizeof(name)) && strcmp(name, "nvme0n1p2") == 0, "trailing slashes are ignored");
    CHECK(!device_basename("", name, sizeof(name)) && name[0] == '\0', "empty name is rejected");
    CHECK(!device_basename("///", name, sizeof(name)) && name[0] == '\0', "only slashes are rejected");
    CHECK(device_basename("sdb", tiny, sizeof(tiny)) && strcmp(tiny, "sdb") == 0, "name that exactly fits");
    CHECK(!device_basename("sdb1", tiny, sizeof(tiny)) && tiny[0] == '\0', "name that does not fit is rejected");
}

static void test_find(void) {
    fake_add("/dev/sda", "", "ata", "", "", "", 100);
    fake_add("/dev/sda1", "/dev/sda", "ata", "ext4", "", "/", 50);
    fake_add("/dev/sda2", "/dev/sda", "ata", "swap", "", "", 50);
    fake_add("/dev/sdb", "", "usb", "", "", "", 100);
    fake_add("/dev/sdb1", "/dev/sdb", "usb", "vfat", "", "", 100);
    fake_add("/dev/sdc", "", "usb", "ext4", "", "/mnt/c", 100);
    const drive_mt *drives = fake_vec.data;

    CHECK(find_drive(&fake_vec, "sda1") == &drives[1], "finds a partition by name");
    CHECK(find_drive(&fake_vec, "sdb") == &drives[3], "finds a disk by name");
    CHECK(find_drive(&fake_vec, "sd") == NULL, "no prefix matching");
    CHECK(find_drive(&fake_vec, "sdz") == NULL, "unknown name");
    CHECK(find_drive(&fake_vec, "") == NULL && find_drive(&fake_vec, "/") == NULL, "no name");

    CHECK(find_drive(&fake_vec, "/dev/sda1") == &drives[1] && find_drive(&fake_vec, "/dev/sda1//") == &drives[1] && find_drive(&fake_vec, "sda1/") == &drives[1], "path and trailing slashes");
    const char *others[] = {"/home/me/sda1", "./sda1", "backup/sda1", "/sda1", "dev/sda1", "/dev/disk/by-label/sda1", "/dev/../tmp/sda1"};
    for (size_t i = 0; i < ARRAY_COUNT(others); ++i) CHECK(find_drive(&fake_vec, others[i]) == NULL, "'%s' is not /dev/sda1", others[i]);

    CHECK(find_mounted(&fake_vec, &drives[0]) == &drives[1], "disk with a mounted partition");
    CHECK(find_mounted(&fake_vec, &drives[2]) == NULL, "swap is not in the mount table");
    CHECK(find_mounted(&fake_vec, &drives[3]) == NULL, "disk without mounted partitions");
    CHECK(find_mounted(&fake_vec, &drives[4]) == NULL, "unmounted partition");
    CHECK(find_mounted(&fake_vec, &drives[5]) == &drives[5], "disk with a filesystem and no partition table");
    fake_clear();
}

static void test_vector(void) {
    Vec vec;
    CHECK(!vec_init(&vec, 0, sizeof(uint64_t)), "capacity 0 is rejected");
    CHECK(!vec_init(&vec, 4, 0), "element size 0 is rejected");
    CHECK(vec_init(&vec, 2, sizeof(uint64_t)), "init");

    bool added = true;
    for (uint64_t i = 0; i < 100; ++i) added = added && vec_add_element(&vec, &i);
    CHECK(added && vec.element_count == 100, "grows past its first capacity");

    const uint64_t *value = vec_get(&vec, 57);
    CHECK(value && *value == 57, "keeps values in order");
    CHECK(vec_get(&vec, 100) == NULL, "index past the end");
    CHECK(!vec_add_element(&vec, NULL), "NULL element is rejected");

    vec_free(&vec);
    CHECK(vec.data == NULL && vec.element_count == 0, "free resets the vector");
    vec_free(NULL);
}

static void test_real_disks(void) {
    Vec vec;
    vec_init(&vec, 8, sizeof(drive_mt));
    const bool ok = __real_get_physical_disk_info(&vec) != NULL;
    CHECK(ok, "real disk enumeration works");

    bool names_ok = true;
    for (uint32_t i = 0; i < vec.element_count; ++i) {
        const drive_mt *drive = vec_get(&vec, i);
        names_ok = names_ok && strncmp(drive->name, "/dev/", 5) == 0 && drive->size > 0;
    }
    CHECK(names_ok, "every real disk has a /dev name and a size");
    vec_free(&vec);
    err_reset();
}

int main(void) {
    test_init();
    test_device_basename();
    test_find();
    test_vector();
    test_real_disks();
    return test_done("helpers");
}
