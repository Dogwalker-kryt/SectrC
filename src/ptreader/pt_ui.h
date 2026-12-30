#pragma once

#include "../defs.h"
#include "ptreader.h"

/**
 * @brief Name for an MBR partition type, e.g. 0x83 -> "Linux". "Unknown" if it isn't in the list.
 */
const char *pt_type_name(uint8_t type);

/**
 * @brief Name for a GPT partition type, e.g. "EFI". "Unknown" if it isn't in the list.
 */
const char *gpt_type_name(const uint8_t type[GPT_TYPE_SIZE]);

/**
 * @brief Prints all partitions with type, start, end and size, on a GPT disk also their names.
 *
 * @param parts array of gpt_partition_t if @p gpt is true, else of pt_t
 */
void pt_print_table(const char *disk, const void *parts, size_t count, bool gpt);
