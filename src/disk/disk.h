#pragma once

#include "../defs.h"
#include "../vector/vector.h"

#define drive_mt_member_size 13

/* Same size as the name fields in drive_mt. */
#define DEVICE_NAME_SIZE 64

/**
 * @brief Structure representing a physical drive's metadata.
 */
typedef struct drive_mt {
    char name[64];
    char model[64];
    char type[64];
    char mountpoint[64];
    char vendor[64];
    char fstype[64];
    char status[64];
    char serial[128];
    char uuid[128];
    char label[128];
    char bus[32];
    char parent[64];
    
    uint64_t size;

} drive_mt;

/**
 * @brief Returns a human-readable name for a SCSI device type.
 * @param disk_name The name of the disk (used for NVMe detection).
 * @param type The SCSI device type code.
 * @return A string representing the device type (e.g., "disk", "tape", "cd/dvd", "nvme", or "unknown").
 */
const char *scsi_device_type_name(const char *disk_name, uint8_t type);

enum GET_X_INFO {
    FS_TYPE,
    MOUNT_POINT
};

/**
 * @brief Gets the mount point for a given disk.
 * @param disk_name The name of the disk.
 * @param buffer The buffer to store the mount point.
 * @param buffer_size The size of the buffer.
 * @return true if the mount point was found, false otherwise.
 */
bool get_mount_point(const char *disk_name, char *buffer, size_t buffer_size);

/**
 * @brief Retrieves information about physical disks.
 * @param vec A vector to store the disk information.
 * @return A pointer to the updated vector.
 */
Vec *get_physical_disk_info(Vec *vec);

int32_t get_disk_size(fd_t fd, uint64_t *size);

int32_t get_sector_size(fd_t fd, uint32_t *size);

#define DISK_READONLY 0
#define DISK_WRITE 1
/**
 * @brief Opens a disk for reading or writing.
 * @param disk_name The name of the disk to open (e.g., "/dev/sda").
 * @param type_to_open The type of access to request (DISK_READONLY or DISK_WRITE).
 * @return A file descriptor for the opened disk, or -1 on error
 */
int32_t open_drive(const char *disk_name, uint8_t type_to_open);

/* "/dev/nvme0n1", "/dev/nvme0n1/" and "nvme0n1" → "nvme0n1" in buf.
   Returns buf, or NULL (buf = "") if there is no name or it doesn't fit. */
char *device_basename(const char *device_name, char *buf, size_t buf_size);

/**
 * @brief Checks if @p wanted (from the user) means the device @p device ("/dev/sda").
 * Without a '/' only the name counts ("sda"), with one it has to be the exact path, so "/home/me/sda" is not the disk sda.
 */
bool device_matches(const char *device, const char *wanted);

/**
 * @brief Finds a drive in @p vec by its name.
 * @return the drive, or NULL if not found
 */
const drive_mt *find_drive(const Vec *vec, const char *wanted);

/**
 * @brief Finds the first mounted entry in @p vec that is @p target itself or one of its partitions.
 * @return the mounted drive, or NULL if none is mounted
 */
const drive_mt *find_mounted(const Vec *vec, const drive_mt *target);

/**
 * @brief Adds "/dev/" to @p disk_name if it isn't there yet.
 * @return @p disk_name itself or a static buffer, which the next call overwrites
 */
char *construct_disk_path(char *disk_name);

/**
 * @brief Reads one number from a /sys file.
 * @return the number, or 0 if it can't be read
 */
uint64_t read_sysfs_u64(const char *path);

/**
 * @brief Reads @p count bytes (up to 8) as one number, smallest byte first (little endian).
 */
uint64_t readle_u64(const uint8_t *bytes, size_t count);
