#pragma once

#include "../defs.h"

#define PT_SIZE 512
#define PT_SECTOR_SIZE 512ULL
#define PT_TYPE_GPT 0xEE

#define MBR_MAX_PARTS 4

#define GPT_HEADER_SECTOR 1
#define GPT_SIGNATURE "EFI PART"
#define GPT_SIGNATURE_SIZE 8
#define GPT_OFF_LIST_SECTOR 72
#define GPT_OFF_ENTRY_COUNT 80
#define GPT_OFF_ENTRY_SIZE 84

#define GPT_MAX_PARTS 128
#define GPT_ENTRY_SIZE 128
#define GPT_LIST_SIZE (GPT_MAX_PARTS * GPT_ENTRY_SIZE)

#define GPT_ENTRY_OFF_FIRST_SECTOR 32
#define GPT_ENTRY_OFF_LAST_SECTOR 40
#define GPT_ENTRY_OFF_NAME 56
#define GPT_TYPE_SIZE 16
#define GPT_NAME_SIZE 72

typedef struct partition_table {
    uint8_t type;
    uint32_t first_sector;
    uint32_t sector_count;
} pd_t;

typedef struct {
    uint8_t type[GPT_TYPE_SIZE];
    uint8_t name[GPT_NAME_SIZE];
    uint64_t first_sector;
    uint64_t sector_count;
} gpt_part_t;


/**
 * @brief read %count from %bytes; %bytes is in little endian format
 * 
 * @param bytes 
 * @param count 
 * @return uint32_t 
 */
uint32_t read_le32u(const uint8_t *bytes, size_t count);

/**
 * @brief read %count from %bytes; %bytes is in little endian format
 * 
 * @param bytes 
 * @param count 
 * @return uint64_t 
 */
uint64_t read_le64u(const uint8_t *bytes, size_t count);


pd_t *part_table(pd_t *partition_table, const uint8_t *entry);

uint8_t *read_pt(fd_t fd, uint8_t *dest);

bool check_gpt(const uint8_t *entry);

gpt_part_t *read_gpt(fd_t fd, gpt_part_t *parts, size_t *count);


/**
 * @brief this is the function for the actual -pt feature for the argument with UI
 * 
 * @param disk 
 * @return bool 
 */
bool partition_table_info(const char *disk);
