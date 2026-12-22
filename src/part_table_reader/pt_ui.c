#include "pt_ui.h"
#include "../ui/ui.h"
#include <inttypes.h>

#define PT_SECTOR_SIZE 512ULL
#define PT_TYPE_GPT 0xEE
#define SIZE_STR_SIZE 16

#define COL_TYPE 14
#define COL_ID 4
#define COL_NUM 11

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

static void print_part_row(const pd_t *part, bool last) {
    const uint64_t start = part->first_sector * PT_SECTOR_SIZE;
    const uint64_t size = part->sector_count * PT_SECTOR_SIZE;
    char start_str[SIZE_STR_SIZE], end_str[SIZE_STR_SIZE], size_str[SIZE_STR_SIZE];
    ui_format_size(start, start_str, sizeof(start_str));
    ui_format_size(start + size, end_str, sizeof(end_str));
    ui_format_size(size, size_str, sizeof(size_str));

    printf("    %s%s%s %s", GRAY, last ? "└─" : "├─", RST, BOLD);
    ui_pad(pt_type_name(part->type), COL_TYPE);
    printf("%s %s%02x%s%*s", RST, CYAN, part->type, RST, COL_ID - 2, "");
    printf("%*s%*s%s%*s%s", COL_NUM, start_str, COL_NUM, end_str, BOLD, COL_NUM, size_str, RST);
    printf("  %s%*" PRIu32 "%s\n", GRAY, COL_NUM, part->first_sector, RST);
}

void pt_print_table(const char *disk, const pd_t *parts, size_t count) {
    bool gpt = false;
    for (size_t i = 0; i < count; ++i) gpt = gpt || parts[i].type == PT_TYPE_GPT;

    printf("\n  %s%s●%s %s%s%s  %s%s · %zu %s%s\n", BOLD, CYAN, RST, BOLD, disk, RST, GRAY, gpt ? "GPT" : "MBR", count, count == 1 ? "entry" : "entries", RST);

    if (count == 0) {
        printf("    %s└─ no partitions%s\n\n", GRAY, RST);
        return;
    }

    printf("%s       %-*s %-*s%*s%*s%*s  %*s%s\n", GRAY, COL_TYPE, "TYPE", COL_ID, "ID", COL_NUM, "START", COL_NUM, "END", COL_NUM, "SIZE", COL_NUM, "SECTOR", RST);
    for (size_t i = 0; i < count; ++i) print_part_row(&parts[i], i + 1 == count);

    if (gpt) printf("\n    %sthis is only the placeholder of a GPT disk, its real partitions are not read yet%s\n", GRAY, RST);
    putchar('\n');
}
