#include "ptreader.h"
#include "pt_ui.h"
#include "../Debug/sectr_err.h"
#include "../disk_data/disk_data.h"
#include "../sectr_helper/sectr_helper.h"
#include "../security/permission.h"
#include <errno.h>

/**
 * @brief read %count from %bytes; %bytes is in little endian format
 * 
 * @param bytes 
 * @param count 
 * @return uint32_t 
 */
static uint32_t read_le32u(const uint8_t *bytes, size_t count) {
    uint32_t value = 0;
    for (size_t i = count; i > 0; --i) value = value << 8 | bytes[i - 1];
    return value;
}

/**
 * @brief read %count from %bytes; %bytes is in little endian format
 * 
 * @param bytes 
 * @param count 
 * @return uint64_t 
 */
static uint64_t read_le64u(const uint8_t *bytes, size_t count) {
    uint64_t value = 0;
    for (size_t i = count; i > 0; --i) value = value << 8 | bytes[i - 1];
    return value;
}


static pd_t *part_table(pd_t *partition_table, const uint8_t *entry) {
    if (unlikely(!partition_table || !entry)) return NULL;
    
    partition_table->type = entry[4];
    partition_table->first_sector = read_le32u(entry + 8, 4);
    partition_table->sector_count = read_le32u(entry + 12, 4);

    return partition_table;
}

static uint8_t *read_pt(fd_t fd, uint8_t *dest) {
    if (unlikely(fd < 0 || !dest)) return NULL;

    const ssize_t n = pread(fd, dest, PT_SIZE, (off_t)0);
    if (n != PT_SIZE) return NULL;

    return dest;
}


static bool check_gpt(const uint8_t *entry) {
    for (uint16_t i = 0; i < 4; ++i) {
        if (entry[446 + i * 16 + 4] == PT_TYPE_GPT) return true;
    }
    return false;
}

static gpt_part_t *read_gpt(fd_t fd, gpt_part_t *parts, size_t *count) {
    if (unlikely(!parts || !count)) return NULL;

    uint8_t header[PT_SIZE];
    if (pread(fd, header, PT_SIZE, GPT_HEADER_SECTOR * PT_SECTOR_SIZE) != PT_SIZE) return NULL;
    if (memcmp(header, GPT_SIGNATURE, GPT_SIGNATURE_SIZE) != 0) return NULL;

    const uint64_t list_sector = read_le64u(header + GPT_OFF_LIST_SECTOR, 8);
    const uint32_t entry_count = read_le32u(header + GPT_OFF_ENTRY_COUNT, 4);
    const uint32_t entry_size = read_le32u(header + GPT_OFF_ENTRY_SIZE, 4);
    if (entry_count != GPT_MAX_PARTS || entry_size != GPT_ENTRY_SIZE) return NULL;

    uint8_t *list = (uint8_t*)calloc(GPT_LIST_SIZE, sizeof(uint8_t));
    if (!list) return NULL;

    if (pread(fd, list, GPT_LIST_SIZE, (off_t)(list_sector * PT_SECTOR_SIZE)) != GPT_LIST_SIZE) {
        free(list);
        return NULL;
    }

    static const uint8_t empty[GPT_TYPE_SIZE] = {0};
    *count = 0;
    for (size_t i = 0; i < GPT_MAX_PARTS; ++i) {
        const uint8_t *entry = list + i * GPT_ENTRY_SIZE;
        if (memcmp(entry, empty, GPT_TYPE_SIZE) == 0) continue;

        gpt_part_t *part = &parts[(*count)++];
        memcpy(part->type, entry, GPT_TYPE_SIZE);
        memcpy(part->name, entry + GPT_ENTRY_OFF_NAME, GPT_NAME_SIZE);
        part->first_sector = read_le64u(entry + GPT_ENTRY_OFF_FIRST_SECTOR, 8);
        part->sector_count = read_le64u(entry + GPT_ENTRY_OFF_LAST_SECTOR, 8) - part->first_sector + 1;
    }

    free(list);
    return parts;
}


bool partition_table_info(const char *disk) {
    if (unlikely(!disk)) {
        ERR(ERRC_InvalidInput, NULL, "Empty disk name");
        return false;
    }

    if (!is_root()) {
        ERR(ERRC_PermissionDenied, NULL, "This function requires root privileges. Please run with 'sudo'");
        return false;
    }

    const fd_t disk_fd = (fd_t)open(disk, O_RDONLY | O_CLOEXEC);
    if (disk_fd < 0) {
        ERR(ERRC_IOError, NULL, "Failed to open drive; %s", disk);
        return false;
    }

    uint8_t pt_entry[PT_SIZE];

    if (!read_pt(disk_fd, pt_entry)) {
        ERR(ERRC_IOError, NULL, "Failed to read Partition table");
        close(disk_fd);
        return false;
    }

    if (pt_entry[510] != 0x55 || pt_entry[511] != 0xAA) {
        ERR(ERRC_CorruptedData, NULL, "No partition table found on %s", disk);
        close(disk_fd);
        return false;
    }


    pd_t mbr_parts[MBR_MAX_PARTS];
    gpt_part_t gpt_parts[GPT_MAX_PARTS];
    const void *parts = NULL;
    size_t count = 0;

    bool gpt = false;
    if (check_gpt(pt_entry)) {
        gpt = true;

        if (!read_gpt(disk_fd, gpt_parts, &count)) {
            ERR(ERRC_CorruptedData, NULL, "Failed to read the GPT of %s", disk);
            close(disk_fd);
            return false; 
        }

        parts = gpt_parts;
    } else {
        for (size_t i = 0; i < MBR_MAX_PARTS; ++i) {
            const uint8_t *entry = pt_entry + 446 + i * 16;
            if (entry[4] != 0) part_table(&mbr_parts[count++], entry);
        }
        parts = mbr_parts;
    }


    close(disk_fd);
    pt_print_table(disk, parts, count, gpt);
    return true;
}