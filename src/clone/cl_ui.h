#pragma once

#include "../defs.h"
#include "../disk/disk.h"

void cl_print_plan(const Vec *vec, const drive_mt *src, const drive_mt *dest, uint64_t src_size, uint64_t dest_size);

/**
 * @brief The plan for a new image file as target. @p free_space is what's free where the file is.
 */
void cl_print_plan_file(const Vec *vec, const drive_mt *src, const char *path, uint64_t src_size, uint64_t free_space);

bool cl_confirm_clone(const char *src_path, const char *dest_path, uint64_t dest_size);

void cl_print_done(const char *src_path, const char *dest_path, uint64_t size, uint64_t dest_size, double seconds, bool replug_hint);

void cl_print_done_file(const char *src_path, const char *path, uint64_t size, double seconds);
