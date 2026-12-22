#pragma once

#include "../defs.h"

#define PT_SIZE 512

typedef struct partition_table {
    uint8_t type;
    uint32_t first_sector;
    uint32_t sector_count;
} pd_t;

bool partition_table_info(const char *disk);
