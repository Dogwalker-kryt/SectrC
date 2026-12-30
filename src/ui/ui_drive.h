#pragma once

#include "../disk/disk.h"

/**
 * @brief Prints " · Example Stick · USB · 32.0 GiB". A partition shows its filesystem and label instead of the model.
 */
void ui_drive_info(const drive_mt *drive, uint64_t size);

/**
 * @brief Prints a whole line: name, ui_drive_info() and how many partitions are on it, or which disk it belongs to.
 * @return the number of partitions
 */
size_t ui_drive(const Vec *vec, const drive_mt *drive, uint64_t size);

/**
 * @brief Prints one line per partition of @p drive: name, size, filesystem and label. Nothing if it has none.
 */
void ui_drive_parts(const Vec *vec, const drive_mt *drive, size_t indent);

/**
 * @brief Prints one side of a plan ("from" / "to"): the drive, @p note in @p color below it, then its partitions.
 */
void ui_drive_side(const char *label, const char *color, const char *note, const Vec *vec, const drive_mt *drive, uint64_t size);
