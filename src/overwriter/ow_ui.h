#pragma once

#include "../defs.h"
#include "../disk/disk.h"

/**
 * @brief Shows the drive and every partition on it that gets erased too.
 */
void print_erase_list(const Vec *vec, const drive_mt *target);

/**
 * @brief "! erase all data on /dev/sdX (size)? [y/N]", true only on an explicit yes.
 */
bool ow_confirm_erase(const char *device_path, uint64_t size, bool quick);

void ow_print_done(const char *device_path, uint64_t size, const char *method);
