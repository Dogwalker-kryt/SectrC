#include "test.h"
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

static int32_t read_errno;
static int64_t bad_byte = -1;
static bool read_was_direct;

/* Reads the real file, but can fail or show a 1 at one position. */
static ssize_t fake_pread(int32_t fd, void *buffer, size_t size, off_t position) {
    if (read_errno) {
        errno = read_errno;
        return -1;
    }
    read_was_direct = fcntl(fd, F_GETFL) & O_DIRECT;
    const ssize_t got = pread(fd, buffer, size, position);
    if (bad_byte >= position && bad_byte < position + got) ((uint8_t *)buffer)[bad_byte - position] = 1;
    return got;
}

#define pread fake_pread
#include "../src/overwriter/overwriter.c"
#undef pread
#include <dirent.h>

#define DISK_SIZE (3 * TEST_MIB + 4096)
#define BIG_DISK_SIZE (2 * SYNC_CHUNK_SIZE + TEST_MIB + 512)

static char disk[PATH_MAX], part[PATH_MAX], disk_copy[PATH_MAX];
static int32_t secure_discard_errno, discard_errno;
static bool discard_leaves_data;

/* A fake discard really clears the fake disk, unless discard_leaves_data is set. */
static bool discard_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    if (request != BLKSECDISCARD && request != BLKDISCARD) return false;
    const int32_t error = request == BLKSECDISCARD ? secure_discard_errno : discard_errno;
    errno = error;
    *result = error ? -1 : 0;

    const uint64_t *range = arg;
    for (uint64_t i = 0; !error && !discard_leaves_data && i < range[1]; ++i) {
        if (pwrite(fd, "", 1, (off_t)(range[0] + i)) != 1) exit(2);
    }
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
    write_pattern(part, TEST_MIB + 512, 4);
    fake_add(part, disk, "usb", "ext4", "data", "", TEST_MIB + 512);
    globals.bypass_security_code = true;
    CHECK(overwrite("fakedisk1", &out), "overwrite a partition by name");
    free(out);
    CHECK(file_is_zero(part), "the partition is zero");
    CHECK(disk_untouched(), "the disk around it is untouched");

    const int64_t bad[] = {0, 1500000, DISK_SIZE - 1};
    for (size_t i = 0; i < ARRAY_COUNT(bad); ++i) {
        make_disk(DISK_SIZE);
        globals.bypass_security_code = true;
        bad_byte = bad[i];
        CHECK(!overwrite(disk, &out) && err_is(ERRC_CorruptedData, "still data"), "a 1 at byte %lld after writing zeros", (long long)bad[i]);
        CHECK(!strstr(out, "erased"), "a failed check doesn't say erased: '%s'", out);
        free(out);
    }
    bad_byte = -1;

    make_disk(DISK_SIZE);
    globals.bypass_security_code = true;
    read_errno = EIO;
    CHECK(!overwrite(disk, &out) && err_is(ERRC_IOError, "Failed to read the disk"), "a read error is not the same as data");
    free(out);
    read_errno = 0;
}

static uint8_t byte_at(const char *path, off_t position) {
    uint8_t byte = 0;
    const int32_t fd = open(path, O_RDONLY);
    if (pread(fd, &byte, 1, position) != 1) exit(2);
    close(fd);
    return byte;
}

/* Bigger than two 64 MiB rounds, so the write and check loop runs three times and the last round is a small one. */
static void test_zero_fill_rounds(void) {
    char *out = NULL;

    fake_clear();
    write_pattern(disk, BIG_DISK_SIZE, 7);
    fake_add(disk, "", "usb", "", "", "", BIG_DISK_SIZE);
    globals.bypass_security_code = true;
    read_was_direct = false;
    CHECK(overwrite(disk, &out) && strstr(out, "100%"), "three rounds: '%s'", out);
    CHECK(!strstr(out, "checking that everything is zero"), "there is no second bar: '%s'", out);
    free(out);
    CHECK(read_was_direct, "the check reads the disk and not the page cache");
    CHECK(file_is_zero(disk) && file_size(disk) == BIG_DISK_SIZE, "every byte is zero after three rounds");

    const int64_t bad[] = {SYNC_CHUNK_SIZE - 1, SYNC_CHUNK_SIZE, 2 * (int64_t)SYNC_CHUNK_SIZE, BIG_DISK_SIZE - 1};
    for (size_t i = 0; i < ARRAY_COUNT(bad); ++i) {
        globals.bypass_security_code = true;
        bad_byte = bad[i];
        CHECK(!overwrite(disk, &out) && err_is(ERRC_CorruptedData, "still data"), "a 1 at byte %lld", (long long)bad[i]);
        free(out);
    }

    const off_t later = SYNC_CHUNK_SIZE + 5;
    const int32_t fd = open(disk, O_WRONLY);
    CHECK(pwrite(fd, "x", 1, later) == 1, "put a byte into the second round");
    close(fd);
    globals.bypass_security_code = true;
    bad_byte = 5;
    CHECK(!overwrite(disk, &out) && byte_at(disk, later) == 'x', "it stops after the first bad round");
    free(out);
    bad_byte = -1;
}

#define QUICK_SIZE (24 * TEST_MIB)

static void put_bytes(const char *path, off_t position, const void *bytes, size_t size) {
    const int32_t fd = open(path, O_WRONLY);
    if (pwrite(fd, bytes, size, position) != (ssize_t)size) exit(2);
    close(fd);
}

static void put_le(uint8_t *to, uint64_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) to[i] = (uint8_t)(value >> (8 * i));
}

static void put_mbr_entry(uint8_t *sector, size_t slot, uint8_t type, uint32_t first, uint32_t sectors) {
    uint8_t *entry = sector + 446 + slot * 16;
    entry[4] = type;
    put_le(entry + 8, first, 4);
    put_le(entry + 12, sectors, 4);
    sector[510] = 0x55;
    sector[511] = 0xAA;
}

static void put_gpt(const char *path, uint64_t first, uint64_t last) {
    uint8_t mbr[PT_SIZE] = {0}, header[PT_SIZE] = {0}, entry[GPT_ENTRY_SIZE] = {1};
    static const uint8_t no_entries[GPT_LIST_SIZE];
    put_mbr_entry(mbr, 0, PT_TYPE_GPT, 1, UINT32_MAX);
    memcpy(header, GPT_SIGNATURE, GPT_SIGNATURE_SIZE);
    put_le(header + GPT_OFF_LIST_SECTOR, 2, 8);
    put_le(header + GPT_OFF_ENTRY_COUNT, GPT_MAX_PARTS, 4);
    put_le(header + GPT_OFF_ENTRY_SIZE, GPT_ENTRY_SIZE, 4);
    put_le(entry + GPT_ENTRY_OFF_FIRST_SECTOR, first, 8);
    put_le(entry + GPT_ENTRY_OFF_LAST_SECTOR, last, 8);
    put_bytes(path, 0, mbr, sizeof(mbr));
    put_bytes(path, PT_SIZE, header, sizeof(header));
    put_bytes(path, 2 * PT_SIZE, no_entries, sizeof(no_entries));
    put_bytes(path, 2 * PT_SIZE + 5 * GPT_ENTRY_SIZE, entry, sizeof(entry));
}

/* Every MiB of the disk has to be zero ('0') or like before ('.'), e.g. "0..0". */
static bool mib_map_is(const char *path, const char *map) {
    static uint8_t now[TEST_MIB], before[TEST_MIB];
    const int32_t fd = open(path, O_RDONLY), copy = open(disk_copy, O_RDONLY);
    bool same = true;
    for (size_t i = 0; same && map[i]; ++i) {
        const off_t position = (off_t)(i * TEST_MIB);
        if (pread(fd, now, TEST_MIB, position) != TEST_MIB || pread(copy, before, TEST_MIB, position) != TEST_MIB) exit(2);
        same = map[i] == '0' ? is_zero(now, TEST_MIB) : memcmp(now, before, TEST_MIB) == 0;
    }
    close(fd);
    close(copy);
    return same;
}

static size_t reread_count;

static bool reread_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    (void)fd;
    (void)arg;
    if (request != BLKRRPART) return false;
    ++reread_count;
    *result = 0;
    return true;
}

static bool quick(const char *name, char **out) {
    globals.bypass_security_code = true;
    globals.quick_erase = true;
    fake_ioctl_hook = reread_hook;
    reread_count = 0;
    return overwrite(name, out);
}

static void test_quick(void) {
    char *out = NULL;
    uint8_t sector[PT_SIZE] = {0};

    make_disk(QUICK_SIZE);
    CHECK(quick(disk, &out) && strstr(out, "old files can still be recovered"), "quick without a table: '%s'", out);
    CHECK(mib_map_is(disk, "0......................0"), "without a table only the ends of the disk are cleared");
    CHECK(reread_count == 1, "the kernel reads the table again");
    free(out);

    make_disk(QUICK_SIZE);
    put_mbr_entry(sector, 0, 0x83, 4 * 2048, 6 * 2048);
    put_mbr_entry(sector, 2, 0x0C, 12 * 2048, 2048);
    put_bytes(disk, 0, sector, sizeof(sector));
    CHECK(quick(disk, &out), "quick with an MBR");
    CHECK(mib_map_is(disk, "0...0....0..0..........0"), "the ends of the disk and of both MBR partitions");
    free(out);

    make_disk(QUICK_SIZE);
    put_gpt(disk, 5 * 2048, 15 * 2048 - 1);
    CHECK(quick(disk, &out), "quick with a GPT");
    CHECK(mib_map_is(disk, "0....0........0........0"), "the ends of the disk and of the GPT partition");
    free(out);

    make_disk(QUICK_SIZE);
    put_gpt(disk, 5 * 2048, 15 * 2048 - 1);
    put_bytes(disk, PT_SIZE, "BROKEN", 6);
    CHECK(quick(disk, &out) && strstr(out, "can't read the GPT"), "a broken GPT is no error: '%s'", out);
    CHECK(mib_map_is(disk, "0......................0"), "a broken GPT: only the ends of the disk");
    free(out);

    make_disk(QUICK_SIZE);
    memset(sector, 0, sizeof(sector));
    put_mbr_entry(sector, 0, 0x83, 20 * 2048, UINT32_MAX);
    put_mbr_entry(sector, 1, 0x83, UINT32_MAX, UINT32_MAX);
    put_mbr_entry(sector, 2, 0x83, 8 * 2048, 0);
    put_bytes(disk, 0, sector, sizeof(sector));
    CHECK(quick(disk, &out) && file_size(disk) == QUICK_SIZE, "partitions that don't fit on the disk");
    CHECK(mib_map_is(disk, "0...................0..0"), "only what is really on the disk gets cleared");
    free(out);

    make_disk(QUICK_SIZE);
    put_gpt(disk, 9 * 2048, 2 * 2048);
    CHECK(quick(disk, &out) && file_size(disk) == QUICK_SIZE, "a GPT partition that ends before it starts");
    free(out);

    make_disk(QUICK_SIZE);
    write_pattern(part, QUICK_SIZE, 3);
    put_bytes(part, 0, sector, sizeof(sector));
    fake_add(part, disk, "usb", "ext4", "data", "", QUICK_SIZE);
    CHECK(quick("fakedisk1", &out) && reread_count == 0, "quick on one partition");
    CHECK(mib_map_is(part, "0......................0") && disk_untouched(), "only the ends of that partition");
    free(out);

    make_disk(4096);
    CHECK(quick(disk, &out) && file_is_zero(disk) && file_size(disk) == 4096, "a disk smaller than 1 MiB");
    free(out);

    make_disk(QUICK_SIZE);
    bad_byte = QUICK_SIZE - 1;
    CHECK(!quick(disk, &out) && err_is(ERRC_CorruptedData, "still data"), "quick also checks what it wrote");
    free(out);
    bad_byte = -1;
    fake_clear();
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

    discard_leaves_data = true;
    discard_errno = 0;
    for (size_t i = 0; i < 2; ++i) {
        fake_clear();
        write_pattern(fake, DISK_SIZE, 6);
        fake_add(fake, "", "nvme", "", "", "", DISK_SIZE);
        fake_ioctl_hook = discard_hook;
        globals.bypass_security_code = true;
        secure_discard_errno = i == 0 ? 0 : EOPNOTSUPP;

        const bool ok = overwrite(fake, &out);
        CHECK(ok && file_is_zero(fake) && strstr(out, ", zero fill"), "a %s that left data behind is followed by zeros", i == 0 ? "secure discard" : "discard");
        free(out);
    }
    discard_leaves_data = false;
    fake_clear();
}

int main(void) {
    test_init();
    snprintf(disk, sizeof(disk), "%s", test_path("fakedisk"));
    snprintf(part, sizeof(part), "%s", test_path("fakedisk1"));
    snprintf(disk_copy, sizeof(disk_copy), "%s", test_path("fakedisk.orig"));

    test_zero_fill();
    test_zero_fill_rounds();
    test_quick();
    test_refusals();
    test_discard();
    return test_done("overwrite");
}
