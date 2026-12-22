#include "ptreader.h"
#include "pt_ui.h"
#include "../Debug/sectr_err.h"
#include "../disk_data/disk_data.h"
#include "../sectr_helper/sectr_helper.h"
#include "../security/permission.h"
#include <errno.h>

static uint32_t read_le32u(const uint8_t *bytes, size_t count) {
    uint32_t value = 0;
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

    static uint8_t pt_entry[PT_SIZE];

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

    pd_t parts[4];
    size_t count = 0;
    for (size_t i = 0; i < 4; ++i) {
        const uint8_t *entry = pt_entry + 446 + i * 16;
        if (entry[4] != 0) part_table(&parts[count++], entry);
    }

    close(disk_fd);
    pt_print_table(disk, parts, count);
    return true;
}