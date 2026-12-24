#pragma once

#include "../defs.h"
#include "../globals.h"
#include "../disk_data/disk_data.h"

/* Same size as the name fields in drive_mt (disk_data.h). */
#define DEVICE_NAME_SIZE 64

/* "/dev/nvme0n1", "/dev/nvme0n1/" and "nvme0n1" → "nvme0n1" in buf.
   Returns buf, or NULL (buf = "") if there is no name or it doesn't fit. */
char *device_basename(const char *device_name, char *buf, size_t buf_size);

/**
 * @brief Checks if @p wanted (from the user) means the device @p device ("/dev/sda").
 * Without a '/' only the name counts ("sda"), with one it has to be the exact path, so "/home/me/sda" is not the disk sda.
 */
bool device_matches(const char *device, const char *wanted);

const drive_mt *find_drive(const Vec *vec, const char *wanted);

/**
 * @brief Finds the first mounted entry in @p vec that is @p target itself or one of its partitions.
 * @return the mounted drive, or NULL if none is mounted
 */
const drive_mt *find_mounted(const Vec *vec, const drive_mt *target);

bool clear_logs(void);
bool view_logs(size_t lines_to_count);
char *construct_disk_path(char *disk_name);