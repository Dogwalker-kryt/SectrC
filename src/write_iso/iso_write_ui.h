#pragma once

#include "../defs.h"

typedef enum {
    ISO_PHASE_WRITE,
    ISO_PHASE_VERIFY,
} iso_phase_t;

/**
 * @brief Shows the iso, the target drive with its partitions, and that the target gets overwritten.
 */
void iso_print_plan(const char *iso_path, const char *disk_path, uint64_t iso_size, uint64_t disk_size);

/**
 * @brief "! write x.iso to /dev/sdX (size)? [y/N]", true only on an explicit yes.
 */
bool iso_confirm_write(const char *iso_path, const char *disk_path, uint64_t disk_size);

void iso_print_cancelled(void);

/**
 * @brief Starts a thread that draws the progress bar. It reads how much the disk really did from /sys/class/block/<disk>/stat, so the copy code doesn't have to report anything.
 *
 * Call iso_progress_stop() before printing anything else.
 */
void iso_progress_start(iso_phase_t phase, const char *disk_path, uint64_t total);

/**
 * @brief Stops the progress bar, at 100% when @p ok is true.
 * @return the seconds since iso_progress_start()
 */
double iso_progress_stop(bool ok);

void iso_print_done(const char *iso_path, const char *disk_path, uint64_t iso_size, uint64_t disk_size, double seconds);
