#include "iso_to_disk.h"
#include "iso_write_ui.h"
#include "../globals.h"
#include "../disk_data/disk_data.h"
#include "../Debug/sectr_err.h"
#include "../sectr_helper/sectr_helper.h"
#include "../disk_data/disk_data.h"
#include "../security/permission.h"
#include <sys/stat.h>
#include <sys/param.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <linux/fs.h>


fd_t open_iso(const char *path) {
    if (unlikely(!path)) return -1;

    fd_t iso = (fd_t)open_drive(path, DISK_READONLY);
    if (iso == -1) return -1;

    struct stat st;
    if (fstat(iso, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
        close(iso);
        return -1;
    }    

    uint8_t signature[2];
    ssize_t n = pread(iso, &signature, sizeof(signature), 510);
    if (n != sizeof(signature)) {
        close(iso);
        return -1;
    }

    if (signature[0] != 0x55 || signature[1] != 0xAA) {
        close(iso);
        return -1;
    }

    return iso;
}

static bool get_file_size(int fd, uint64_t *out) {
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return false;

    *out = (uint64_t)st.st_size;
    return true;
}

/**
 * @brief Writes %size bytes from %iso to %disk
 * 
 * @param iso 
 * @param disk 
 * @param size perferably the size of the iso
 * @return uint64_t 
 */
static uint64_t flash_iso(fd_t iso, fd_t disk, uint64_t size) {
    if (unlikely(iso < 0 || disk < 0 || size == 0)) return 0;

    uint8_t *buffer = (uint8_t*)calloc(ISO_BUFFER_SIZE, sizeof(uint8_t)); if (unlikely(!buffer)) return 0;
    uint64_t copyed = 0;
    uint64_t result = 0;

    while (copyed < size) {
        const uint64_t to_read = (uint64_t)MIN((uint64_t)ISO_BUFFER_SIZE, size - copyed);
        const ssize_t n_bytes_read = (const ssize_t)pread(iso, buffer, (size_t)to_read, (off_t)copyed);

        if (n_bytes_read < 0 && errno == EINTR) continue;
        if (n_bytes_read <= 0) goto out;

        uint64_t done = 0;
        while (done < (uint64_t)n_bytes_read) {
            const ssize_t written = pwrite(disk, buffer + done, n_bytes_read - done, (off_t)(copyed + done));
        
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) goto out;

            done += written;
        }
        copyed += done;
    }    

    if (fsync(disk) == 0) result = copyed;


out:
    free(buffer);
    return result;
}

/**
 * @brief checks if the iso fits in the disk/usb
 * 
 * @param iso_size 
 * @param disk_size 
 * @return bool 
 */
static bool iso_fits(uint64_t iso_size, uint64_t disk_size) {
    return iso_size <= disk_size;
}

/**
 * @brief verifys the bytes of the iso with the target disk
 * 
 * @param iso the fd of the iso
 * @param disk the fd of the disk/usb
 * @param size perferably the size of the iso
 * @param bad_at no explenation needed
 * @return bool 
 */
static bool verify(fd_t iso, fd_t disk, uint64_t size, uint64_t *bad_at) {
    uint8_t *a = calloc(ISO_BUFFER_SIZE, sizeof(uint8_t));
    uint8_t *b = calloc(ISO_BUFFER_SIZE, sizeof(uint8_t));
    if (unlikely(!a || !b)) return false;

    for (uint64_t pos = 0; pos < size;) {
        const size_t n = (size_t)MIN((uint64_t)ISO_BUFFER_SIZE, size - pos);
        
        if (pread(iso, a, n, (off_t)pos) != (ssize_t)n || pread(disk, b, n, (off_t)pos) != (ssize_t)n) {
            *bad_at = pos;
            return false;
        }
        
        if (memcmp(a, b, n) != 0) {
            *bad_at = pos;
            return false;
        }
        
        pos += n;
    }

    return true;
}


/**
 * @brief checks if the disk or one of its partitions is mounted, also true if that can't be checked
 * 
 * @param disk_str 
 * @return bool 
 */
static bool disk_is_mounted(const char *disk_str) {
    char name[DEVICE_NAME_SIZE];
    if (!device_basename(disk_str, name, sizeof(name))) return false;

    Vec vec;
    if (!vec_init(&vec, 8, sizeof(drive_mt))) return true;
    if (!get_physical_disk_info(&vec)) { vec_free(&vec); return true; }

    const drive_mt *disk = find_drive(&vec, name);
    const drive_mt *mounted = disk ? find_mounted(&vec, disk) : NULL;
    if (mounted) ERR(ERRC_DeviceBusy, NULL, "%s is mounted at %s, unmount it first", mounted->name, mounted->mountpoint);

    vec_free(&vec);
    return mounted != NULL;
}


bool iso_flasher(const char *iso_path, const char *disk_name) {
    if (unlikely(!iso_path || !disk_name)) {
        ERR(ERRC_DataUnavailable, NULL, "Missing iso path or disk");
        return false;
    }

    if (!is_root()) {
        ERR(ERRC_PermissionDenied, NULL, "This function requires root privileges. Please run with 'sudo'");
        return false;
    }

    char disk_str[PATH_MAX];
    snprintf(disk_str, sizeof(disk_str), "%s%s", strchr(disk_name, '/') ? "" : "/dev/", disk_name);

    if (disk_is_mounted(disk_str)) return false;

    fd_t iso = open_iso(iso_path);
    if (unlikely(iso == -1)) {
        ERR(ERRC_IOError, NULL, "Failed to open %s", iso_path);
        return false;
    }

    fd_t disk = open_drive(disk_str, DISK_WRITE);
    if (unlikely(disk == -1)) {
        ERR(ERRC_IOError, NULL, "Failed to open %s", disk_str);
        return false;        
    }

    uint64_t iso_size;
    uint64_t disk_size;
    if (get_disk_size(disk, &disk_size) == -1 || !get_file_size(iso, &iso_size)) {
        ERR(ERRC_ProcessFailure, NULL, "Failed to get sizes of iso and or disk");
        return false;
    }    
    if (!iso_fits(iso_size, disk_size)) {
        ERR(ERRC_OutOfRange, NULL, "iso does not fit onto %s", disk_str);
        return false;
    }

    iso_print_plan(iso_path, disk_str, iso_size, disk_size);

    if (!globals.bypass_security_code) {
        if (!isatty(STDIN_FILENO)) {
            ERR(ERRC_NoInput, NULL, "Cannot ask for confirmation; stdin is not a terminal, refusing to overwrite %s", disk_str);
            close(iso);
            close(disk);
            return false;
        }

        if (!iso_confirm_write(iso_path, disk_str, disk_size)) {
            iso_print_cancelled();
            close(iso);
            close(disk);
            return true;
        }
    }

    iso_progress_start(ISO_PHASE_WRITE, disk_str, iso_size);
    const uint64_t bytes_flashed = flash_iso(iso, disk, iso_size);
    const double seconds = iso_progress_stop(bytes_flashed == iso_size);
    if (bytes_flashed != iso_size) {
        ERR(ERRC_IOError, NULL, "Failed to write iso to disk");
        return false;
    }

    if (ioctl(disk, BLKFLSBUF) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to clear the disk cache");
        return false;
    }

    uint64_t bad_at = 0;
    iso_progress_start(ISO_PHASE_VERIFY, disk_str, iso_size);
    const bool verified = verify(iso, disk, iso_size, &bad_at);
    iso_progress_stop(verified);
    if (!verified) {
        ERR(ERRC_CorruptedData, NULL, "Verification failed at %llu", (unsigned long long)bad_at);
        return false;
    }

    iso_print_done(iso_path, disk_str, iso_size, seconds);
    return true;
} 