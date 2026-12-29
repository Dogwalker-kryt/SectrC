#pragma once

#include "../defs.h"
#include "../ui/ui.h"
#include "../disk/disk.h"

/* Bar with speed and time left. done == 0 starts the clock, redraws at most 5x per second. */
void print_progress(uint64_t done, uint64_t total);

void print_erase_list(const Vec *vec, const drive_mt *target);
/* "! erase all data on /dev/sdX (size)? [y/N]", true only on an explicit yes. */
bool ow_confirm_erase(const char *device_path, const char *size_str, bool quick);

void ow_print_cancelled(void);

void ow_print_done(const char *device_path, const char *size_str, const char *method);
