#pragma once

#include "../defs.h"
#include "../disk_data/disk_data.h"

/**
 * @brief Writes e.g. "45s", "2m 05s" or "1h 10m" into @p buf.
 */
void cl_format_duration(double seconds, char *buf, size_t buf_size);

/**
 * @brief Prints one side of a plan ("from" / "to"): the drive, @p note below it, then its partitions.
 */
void cl_print_side(const char *label, const char *note, const char *note_color, const Vec *vec, const drive_mt *drive, uint64_t size);

void cl_print_plan(const Vec *vec, const drive_mt *src, const drive_mt *dest, uint64_t src_size, uint64_t dest_size);

bool cl_confirm_clone(const char *src_path, const char *dest_path, uint64_t dest_size);

void cl_print_progress(uint64_t done, uint64_t total, double seconds);

void cl_print_cancelled(void);

void cl_print_done(const char *src_path, const char *dest_path, uint64_t size, uint64_t dest_size, double seconds, bool replug_hint);
