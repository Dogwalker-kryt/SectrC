#include "ptreader.h"
#include "pt_ui.h"
#include "../Debug/sectr_err.h"
#include "../bytes/bytes.h"
#include "../disk/disk.h"
#include "../security/permission.h"
#include <sys/param.h>
#include <errno.h>

// uint8_t *read_sector(fd_t fd, uint8_t *dest, size_t size_to_read, off_t offset) {
//     uint64_t read = 0;
//     while (read < sector_size) {
//         const size_t to_read = (const size_t)MIN(sector_size - read);
//     }
// }


pt_t *part_table(pt_t *partition_table, const uint8_t *entry) {
    if (unlikely(!partition_table || !entry)) return NULL;
    
    partition_table->type = entry[4];
    partition_table->first_sector = (uint32_t)readle_u64(entry + 8, 4);
    partition_table->sector_count = (uint32_t)readle_u64(entry + 12, 4);

    return partition_table;
}

uint8_t *read_pt(fd_t fd, uint8_t *dest, off_t offset) {
    if (unlikely(fd < 0 || !dest)) return NULL;

    const ssize_t n = pread(fd, dest, PT_SIZE, offset);
    if (n != PT_SIZE) return NULL;

    return dest;
}


bool check_gpt(const uint8_t *entry) {
    for (uint16_t i = 0; i < 4; ++i) {
        if (entry[446 + i * 16 + 4] == PT_TYPE_GPT) return true;
    }
    return false;
}

bool check_gpt_crc32_integrity(const uint8_t *header, const uint8_t *raw_list) {
    const uint32_t gpt_header_crc32 = (const uint32_t)readle_u64(header + 88, 4);
    const uint32_t own_crc32_checksum = (const uint32_t)crc32(raw_list, GPT_LIST_SIZE);
    
    return (gpt_header_crc32 == own_crc32_checksum);
}

gpt_partition_t *read_gpt(fd_t fd, gpt_partition_t *parts, size_t *count) {
    uint8_t header[PT_SIZE];
    if (pread(fd, header, PT_SIZE, GPT_HEADER_SECTOR * PT_SECTOR_SIZE) != PT_SIZE) return NULL;
    if (memcmp(header, GPT_SIGNATURE, GPT_SIGNATURE_SIZE) != 0) return NULL;

    const uint64_t list_sector = readle_u64(header + GPT_OFF_LIST_SECTOR, 8);
    const uint32_t entry_count = (uint32_t)readle_u64(header + GPT_OFF_ENTRY_COUNT, 4);
    const uint32_t entry_size = (uint32_t)readle_u64(header + GPT_OFF_ENTRY_SIZE, 4);
    if (entry_count != GPT_MAX_PARTS || entry_size != GPT_ENTRY_SIZE) return NULL;

    uint8_t *raw_list = (uint8_t*)calloc(GPT_LIST_SIZE, sizeof(uint8_t));
    if (!raw_list) return NULL;

    if (pread(fd, raw_list, GPT_LIST_SIZE, (off_t)(list_sector * PT_SECTOR_SIZE)) != GPT_LIST_SIZE) {
        free(raw_list);
        return NULL;
    }

    if (!check_gpt_crc32_integrity(header, raw_list)) {
        free(raw_list);
        return NULL;
    }

    static const uint8_t empty[GPT_TYPE_SIZE] = {0};
    *count = 0;
    for (size_t i = 0; i < GPT_MAX_PARTS; ++i) {
        const uint8_t *entry = raw_list + i * GPT_ENTRY_SIZE;
        if (memcmp(entry, empty, GPT_TYPE_SIZE) == 0) continue;

        gpt_partition_t *part = &parts[(*count)++];
        memcpy(part->type, entry, GPT_TYPE_SIZE);
        memcpy(part->name, entry + GPT_ENTRY_OFF_NAME, GPT_NAME_SIZE);
        part->first_sector = readle_u64(entry + GPT_ENTRY_OFF_FIRST_SECTOR, 8);
        part->sector_count = readle_u64(entry + GPT_ENTRY_OFF_LAST_SECTOR, 8) - part->first_sector + 1;
    }

    free(raw_list);
    return parts;
}


bool partition_table_info(const char *disk) {
    const fd_t disk_fd = (fd_t)open(disk, O_RDONLY | O_CLOEXEC);
    if (disk_fd < 0) {
        ERR(ERRC_IOError, NULL, "Failed to open drive; %s", disk);
        return false;
    }

    uint8_t pt_entry[PT_SIZE];

    if (!read_pt(disk_fd, pt_entry, 0)) {
        ERR(ERRC_IOError, NULL, "Failed to read Partition table");
        close(disk_fd);
        return false;
    }

    if (pt_entry[510] != 0x55 || pt_entry[511] != 0xAA) {
        ERR(ERRC_CorruptedData, NULL, "No partition table found on %s", disk);
        close(disk_fd);
        return false;
    }


    pt_t mbr_parts[MBR_MAX_PARTS];
    gpt_partition_t gpt_parts[GPT_MAX_PARTS];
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