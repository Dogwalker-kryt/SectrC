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
    *out = capture_end(&capture);
    return ok;
}

static void test_read_le(void) {
    const uint8_t bytes[] = {0x00, 0x90, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(read_le32u(bytes, 4) == 102400, "smallest byte first");
    CHECK(read_le32u(bytes + 4, 4) == UINT32_MAX, "the biggest value");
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
    CHECK(strstr(out, "MBR · 2 entries") && strstr(out, "Linux") && strstr(out, "FAT32"), "both types: %s", out);
    CHECK(strstr(out, "1.00 MiB") && strstr(out, "51.0 MiB") && strstr(out, "50.0 MiB") && strstr(out, "104448"), "start, end and size: %s", out);
    CHECK(count_of(out, "├─") == 1 && count_of(out, "└─") == 1, "one row each");
    free(out);

    put_entry(sector, 3, 0x07, UINT32_MAX, UINT32_MAX);
    CHECK(read_disk(sector, sizeof(sector), &out) && strstr(out, "4.00 TiB"), "the biggest partition doesn't overflow: %s", out);
    free(out);

    memset(sector + 446, 0, 64);
    put_entry(sector, 0, 0xEE, 1, 204799);
    CHECK(read_disk(sector, sizeof(sector), &out) && strstr(out, "GPT · 1 entry") && strstr(out, "placeholder"), "a GPT disk is named as one");
    free(out);
}

int main(void) {
    test_init();
    test_read_le();
    test_tables();
    CHECK(!partition_table_info(test_path("missing")) && err_is(ERRC_IOError, "Failed to open"), "a missing disk");
    CHECK(strcmp(pt_type_name(0x82), "Linux swap") == 0 && strcmp(pt_type_name(0x99), "Unknown") == 0, "type names");
    return test_done("part_table");
}
