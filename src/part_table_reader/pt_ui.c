#include "pt_ui.h"
#include "../ui/ui.h"
#include <inttypes.h>

#define SIZE_STR_SIZE 16

#define COL_TYPE 14
#define COL_ID 4
#define COL_NUM 11
#define COL_GPT_TYPE 18
#define COL_GPT_NAME 18

#define GUID_STR_SIZE 37
#define GPT_NAME_STR_SIZE (GPT_NAME_SIZE / 2 * 3 + 1)

typedef struct {
    uint8_t type;
    const char *name;
} pt_type_t;

static const pt_type_t pt_types[] = {
    {0x01, "FAT12"},
    {0x04, "FAT16"},
    {0x05, "Extended"},
    {0x06, "FAT16"},
    {0x07, "NTFS/exFAT"},
    {0x0B, "FAT32"},
    {0x0C, "FAT32"},
    {0x0E, "FAT16"},
    {0x0F, "Extended"},
    {0x82, "Linux swap"},
    {0x83, "Linux"},
    {0x85, "Linux extended"},
    {0x8E, "Linux LVM"},
    {0xA5, "FreeBSD"},
    {0xAF, "Apple HFS"},
    {PT_TYPE_GPT, "GPT"},
    {0xEF, "EFI"},
    {0xFD, "Linux RAID"},
};

const char *pt_type_name(uint8_t type) {
    for (size_t i = 0; i < ARRAY_COUNT(pt_types); ++i) {
        if (pt_types[i].type == type) return pt_types[i].name;
    }
    return "Unknown";
}

typedef struct {
    const char *guid;
    const char *name;
} gpt_type_t;

static const gpt_type_t gpt_types[] = {
    {"C12A7328-F81F-11D2-BA4B-00A0C93EC93B", "EFI"},
    {"21686148-6449-6E6F-744E-656564454649", "BIOS boot"},
    {"0FC63DAF-8483-4772-8E79-3D69D8477DE4", "Linux"},
    {"0657FD6D-A4AB-43C4-84E5-0933C84B4F4F", "Linux swap"},
    {"4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709", "Linux root"},
    {"933AC7E1-2EB4-4F13-B844-0E14E2AEF915", "Linux home"},
    {"BC13C2FF-59E6-4262-A352-B275FD6F7172", "Linux boot"},
    {"E6D6D379-F507-44C2-A23C-238F2A3DF928", "Linux LVM"},
    {"A19D880F-05FC-4D3B-A006-743F0F84911E", "Linux RAID"},
    {"EBD0A0A2-B9E5-4433-87C0-68B6B72699C7", "Windows data"},
    {"E3C9E316-0B5C-4DB8-817D-F92DF00215AE", "Windows reserved"},
    {"DE94BBA4-06D1-4D40-A16A-BFD50179D6AC", "Windows recovery"},
};

static void format_guid(const uint8_t *g, char *buf, size_t buf_size) {
    snprintf(buf, buf_size, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", g[3], g[2], g[1], g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
}

const char *gpt_type_name(const uint8_t type[GPT_TYPE_SIZE]) {
    char guid[GUID_STR_SIZE];
    format_guid(type, guid, sizeof(guid));

    for (size_t i = 0; i < ARRAY_COUNT(gpt_types); ++i) {
        if (strcmp(gpt_types[i].guid, guid) == 0) return gpt_types[i].name;
    }
    return "Unknown";
}

/**
 * @brief Converts a GPT name (UTF-16, little endian) to UTF-8. Control characters and characters outside the BMP become '?'.
 */
static void format_gpt_name(const uint8_t *name, char *buf) {
    size_t length = 0;

    for (size_t i = 0; i < GPT_NAME_SIZE; i += 2) {
        const uint16_t c = (uint16_t)(name[i] | name[i + 1] << 8);
        if (c == 0) break;

        const bool control = c < 0x20 || (c >= 0x7F && c < 0xA0);
        const bool surrogate = c >= 0xD800 && c <= 0xDFFF;
        if (control || surrogate) {
            buf[length++] = '?';
        } else if (c < 0x80) {
            buf[length++] = (char)c;
        } else if (c < 0x800) {
            buf[length++] = (char)(0xC0 | c >> 6);
            buf[length++] = (char)(0x80 | (c & 0x3F));
        } else {
            buf[length++] = (char)(0xE0 | c >> 12);
            buf[length++] = (char)(0x80 | (c >> 6 & 0x3F));
            buf[length++] = (char)(0x80 | (c & 0x3F));
        }
    }
    buf[length] = '\0';
}

static void print_range(uint64_t first_sector, uint64_t sector_count) {
    const uint64_t start = first_sector * PT_SECTOR_SIZE;
    const uint64_t size = sector_count * PT_SECTOR_SIZE;
    char start_str[SIZE_STR_SIZE], end_str[SIZE_STR_SIZE], size_str[SIZE_STR_SIZE];
    ui_format_size(start, start_str, sizeof(start_str));
    ui_format_size(start + size, end_str, sizeof(end_str));
    ui_format_size(size, size_str, sizeof(size_str));

    printf("%*s%*s%s%*s%s", COL_NUM, start_str, COL_NUM, end_str, BOLD, COL_NUM, size_str, RST);
}

static void print_branch(bool last) {
    printf("    %s%s%s %s", GRAY, last ? "└─" : "├─", RST, BOLD);
}

static void print_mbr_table(const pd_t *parts, size_t count) {
    printf("%s       %-*s %-*s%*s%*s%*s  %*s%s\n", GRAY, COL_TYPE, "TYPE", COL_ID, "ID", COL_NUM, "START", COL_NUM, "END", COL_NUM, "SIZE", COL_NUM, "SECTOR", RST);

    for (size_t i = 0; i < count; ++i) {
        print_branch(i + 1 == count);
        ui_pad(pt_type_name(parts[i].type), COL_TYPE);
        printf("%s %s%02x%s%*s", RST, CYAN, parts[i].type, RST, COL_ID - 2, "");
        print_range(parts[i].first_sector, parts[i].sector_count);
        printf("  %s%*" PRIu32 "%s\n", GRAY, COL_NUM, parts[i].first_sector, RST);
    }
}

static void print_gpt_table(const gpt_part_t *parts, size_t count) {
    printf("%s       %-*s %-*s%*s%*s%*s%s\n", GRAY, COL_GPT_TYPE, "TYPE", COL_GPT_NAME, "NAME", COL_NUM, "START", COL_NUM, "END", COL_NUM, "SIZE", RST);

    for (size_t i = 0; i < count; ++i) {
        char name[GPT_NAME_STR_SIZE];
        format_gpt_name(parts[i].name, name);

        print_branch(i + 1 == count);
        ui_pad(gpt_type_name(parts[i].type), COL_GPT_TYPE);
        printf("%s %s", RST, CYAN);
        ui_pad(name[0] ? name : "-", COL_GPT_NAME);
        fputs(RST, stdout);
        print_range(parts[i].first_sector, parts[i].sector_count);
        putchar('\n');
    }
}

void pt_print_table(const char *disk, const void *parts, size_t count, bool gpt) {
    printf("\n  %s%s●%s %s%s%s  %s%s · %zu %s%s\n", BOLD, CYAN, RST, BOLD, disk, RST, GRAY, gpt ? "GPT" : "MBR", count, count == 1 ? "partition" : "partitions", RST);

    if (count == 0) printf("    %s└─ no partitions%s\n", GRAY, RST);
    else if (gpt) print_gpt_table(parts, count);
    else print_mbr_table(parts, count);
    putchar('\n');
}
