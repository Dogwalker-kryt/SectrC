#include "test.h"
#include "../src/part_table_reader/ptreader.c"
#include "../src/part_table_reader/pt_ui.c"

#define SECTOR_FILE "disk.img"

static void put_entry(uint8_t *sector, size_t slot, uint8_t type, uint32_t first, uint32_t count) {
    uint8_t *entry = sector + 446 + slot * 16;
    entry[4] = type;
    for (size_t i = 0; i < 4; ++i) {
        entry[8 + i] = (uint8_t)(first >> (8 * i));
        entry[12 + i] = (uint8_t)(count >> (8 * i));
    }
}

static bool read_disk(const uint8_t *sector, size_t size, char **out) {
    const char *path = test_path(SECTOR_FILE);
    FILE *file = fopen(path, "wb");
    if (!file || fwrite(sector, 1, size, file) != size) exit(2);
    fclose(file);

    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = partition_table_info(path);
    *out = drop_bold(capture_end(&capture));
    return ok;
}

static void test_readle_u64(void) {
    const uint8_t bytes[] = {0x00, 0x90, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(readle_u64(bytes, 4) == 102400, "smallest byte first");
    CHECK(readle_u64(bytes + 4, 4) == UINT32_MAX, "the biggest value");
}

static void test_tables(void) {
    uint8_t sector[PT_SIZE] = {0};
    char *out = NULL;

    CHECK(!read_disk(sector, sizeof(sector), &out) && err_is(ERRC_CorruptedData, "No partition table"), "no 55 AA");
    free(out);

    sector[510] = 0x55;
    sector[511] = 0xAA;
    CHECK(!read_disk(sector, sizeof(sector) - 1, &out) && err_is(ERRC_IOError, "Failed to read"), "a disk that is too short");
    free(out);
    CHECK(read_disk(sector, sizeof(sector), &out) && strstr(out, "no partitions"), "an empty table");
    free(out);

    put_entry(sector, 0, 0x83, 2048, 102400);
    put_entry(sector, 2, 0x0C, 104448, 40960);
    CHECK(read_disk(sector, sizeof(sector), &out), "two partitions with an empty slot between them");
    CHECK(strstr(out, "MBR · 2 partitions") && strstr(out, "Linux") && strstr(out, "FAT32"), "both types: %s", out);
    CHECK(strstr(out, "1.00 MiB") && strstr(out, "51.0 MiB") && strstr(out, "50.0 MiB") && strstr(out, "104448"), "start, end and size: %s", out);
    CHECK(count_of(out, "├─") == 1 && count_of(out, "└─") == 1, "one row each");
    free(out);

    put_entry(sector, 3, 0x07, UINT32_MAX, UINT32_MAX);
    CHECK(read_disk(sector, sizeof(sector), &out) && strstr(out, "4.00 TiB"), "the biggest partition doesn't overflow: %s", out);
    free(out);

}

static void put_number(uint8_t *bytes, uint64_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

static void put_gpt_entry(uint8_t *disk, size_t slot, const uint8_t *type, const char *name, uint64_t first, uint64_t last) {
    uint8_t *entry = disk + 2 * PT_SIZE + slot * GPT_ENTRY_SIZE;
    memcpy(entry, type, GPT_TYPE_SIZE);
    put_number(entry + GPT_ENTRY_OFF_FIRST_SECTOR, first, 8);
    put_number(entry + GPT_ENTRY_OFF_LAST_SECTOR, last, 8);
    for (size_t i = 0; name[i]; ++i) entry[GPT_ENTRY_OFF_NAME + i * 2] = (uint8_t)name[i];
}

static void put_list_crc(uint8_t *disk) {
    put_number(disk + PT_SIZE + 88, crc32(disk + 2 * PT_SIZE, GPT_LIST_SIZE), 4);
}

static void test_gpt(void) {
    static const uint8_t linux_type[GPT_TYPE_SIZE] = {0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47, 0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4};
    static const uint8_t other_type[GPT_TYPE_SIZE] = {1, 2, 3};
    static uint8_t disk[2 * PT_SIZE + GPT_LIST_SIZE];
    uint8_t *header = disk + PT_SIZE;
    char *out = NULL;

    put_entry(disk, 0, PT_TYPE_GPT, 1, 204799);
    disk[510] = 0x55;
    disk[511] = 0xAA;
    memcpy(header, GPT_SIGNATURE, GPT_SIGNATURE_SIZE);
    put_number(header + GPT_OFF_LIST_SECTOR, 2, 8);
    put_number(header + GPT_OFF_ENTRY_COUNT, GPT_MAX_PARTS, 4);
    put_number(header + GPT_OFF_ENTRY_SIZE, GPT_ENTRY_SIZE, 4);

    put_list_crc(disk);
    CHECK(read_disk(disk, sizeof(disk), &out) && strstr(out, "GPT · 0 partitions"), "an empty GPT: %s", out);
    free(out);

    put_gpt_entry(disk, 0, linux_type, "root", 2048, 104447);
    put_gpt_entry(disk, 5, other_type, "a\033[8mb", 104448, 145407);
    put_list_crc(disk);
    CHECK(read_disk(disk, sizeof(disk), &out) && strstr(out, "GPT · 2 partitions"), "two GPT partitions: %s", out);
    CHECK(strstr(out, "Linux ") && strstr(out, "root") && strstr(out, "50.0 MiB") && strstr(out, "Unknown") && strstr(out, "20.0 MiB"), "types, names and sizes: %s", out);
    CHECK(strstr(out, "a?[8mb"), "escape codes in a name are not printed");
    free(out);

    for (size_t i = 0; i < GPT_MAX_PARTS; ++i) put_gpt_entry(disk, i, linux_type, "012345678901234567890123456789012345", 2048, 4095);
    put_list_crc(disk);
    CHECK(read_disk(disk, sizeof(disk), &out) && strstr(out, "GPT · 128 partitions"), "a full list");
    free(out);

    disk[2 * PT_SIZE + 60] ^= 1;
    CHECK(!read_disk(disk, sizeof(disk), &out) && err_is(ERRC_CorruptedData, "Failed to read the GPT"), "one flipped bit in the list is found");
    free(out);
    disk[2 * PT_SIZE + 60] ^= 1;

    CHECK(!read_disk(disk, sizeof(disk) - 1, &out) && err_is(ERRC_CorruptedData, "Failed to read the GPT"), "a list that is cut off");
    free(out);
    put_number(header + GPT_OFF_ENTRY_COUNT, 4096, 4);
    CHECK(!read_disk(disk, sizeof(disk), &out) && err_is(ERRC_CorruptedData, "Failed to read the GPT"), "too many entries are refused");
    free(out);
    put_number(header + GPT_OFF_ENTRY_COUNT, GPT_MAX_PARTS, 4);
    header[0] = 'X';
    CHECK(!read_disk(disk, sizeof(disk), &out) && err_is(ERRC_CorruptedData, "Failed to read the GPT"), "a header without EFI PART");
    free(out);
}

int main(void) {
    test_init();
    test_readle_u64();
    test_tables();
    test_gpt();
    CHECK(!partition_table_info(test_path("missing")) && err_is(ERRC_IOError, "Failed to open"), "a missing disk");
    CHECK(strcmp(pt_type_name(0x82), "Linux swap") == 0 && strcmp(pt_type_name(0x99), "Unknown") == 0, "type names");
    return test_done("part_table");
}
