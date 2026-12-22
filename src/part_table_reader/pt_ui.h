#pragma once

#include "../defs.h"
#include "ptreader.h"

/**
 * @brief Name for an MBR partition type, e.g. 0x83 -> "Linux". "Unknown" if it isn't in the list.
 */
const char *pt_type_name(uint8_t type);

/**
 * @brief Prints the partitions of an MBR disk with type, start, end and size.
 */
void pt_print_table(const char *disk, const pd_t *parts, size_t count);
