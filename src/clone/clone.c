#define _GNU_SOURCE
#include "clone.h"
#include "cl_ui.h"
#include "../defs.h"
#include "../globals.h"
#include "../Debug/sectr_err.h"
#include "../disk/disk.h"
#include "../security/prompt.h"
#include "../security/permission.h"
#include "../spinner/spinner.h"
#include "../ui/ui.h"
#include "../ui/ui_progress.h"
#include <errno.h>
#include <inttypes.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <linux/fs.h>
#include <sys/param.h>

#define CLONE_BUFFER_SIZE (uint64_t)(4 * 1024 * 1024)


#define CLONE_SRC_IDX 0
#define CLONE_DEST_IDX 1
#define CLONE_DISK_COUNT 2

#define CLONE_VD_DISK 0
#define CLONE_VD_FILE 1
#define CLONE_VD_ERR -1

static uint8_t validate_dest(const char *dest_str) {
    const char *dev_prefix = "/dev/";
    char *a0;

    uint8_t res = CLONE_VD_ERR;
    
    const char *dot = strrchr(dest_str, '.');
    if (dot && dot != dest_str && (strcmp(dot, ".img") == 0 || strcmp(dot, ".bin") == 0)) goto _Lvd_file;
    else goto _Lvd_disk;

_Lvd_disk:
    res = CLONE_VD_DISK;
    goto _Lvd_out;

_Lvd_file:
    a0 = strstr(dest_str, dev_prefix);
    if (!a0) goto _Lvd_file2;
    if (a0 == dest_str) {
        res = CLONE_VD_DISK;
        goto _Lvd_out;
    }

    _Lvd_file2:
    res = CLONE_VD_FILE;

_Lvd_out:
    return res;
}

/**
 * @brief opens the cloning destination, file or disk 
 * 
 * @param dest_str 
 * @return fd_t (-1 on error, Sets ERR)
 */
static fd_t open_dest(const char *dest_str, int dest_type) {
    fd_t dest_fd = 0;

    if (dest_type == CLONE_VD_FILE) goto _Lod_file;
    else if (dest_type == CLONE_VD_DISK) goto _Lod_disk;

_Lod_disk:
    dest_fd = open_disk(dest_str, DISK_WRITE);
    if (dest_fd == -1) return -1;
    goto _Lod_out;

_Lod_file:
    dest_fd = open(dest_str, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (dest_fd == -1) {
        if (errno == EBUSY) ERR(ERRC_DeviceBusy, NULL, "%s is in use (mounted, swap, LVM or RAID)", dest_str);
        else ERR(ERRC_IOError, NULL, "Failed to create file; %s: %s", dest_str, strerror(errno));
        return -1;
    }

_Lod_out:
    return dest_fd;
}

/**
 * @brief Opens the source and destination drives for cloning. uses malloc
 * @return the fds at CLONE_SRC_IDX and CLONE_DEST_IDX (close_disks + free it), or NULL on failure (ERR is set)
 */
static fd_t *open_disks(const char *__src, const char *__dest, int dest_type) {
    fd_t *disks_arr = (fd_t*)malloc(sizeof(fd_t) * CLONE_DISK_COUNT);
    if (!disks_arr) {
        ERR(ERRC_AllocationFault, NULL, "Failed to allocate the disk array for cloning");
        return NULL;
    }

    const fd_t src = open_disk(__src, DISK_READONLY);
    if (src < 0) {
        free(disks_arr);
        return NULL;
    }

    disks_arr[CLONE_SRC_IDX] = src;

    const fd_t dest = open_dest(__dest, dest_type);
    if (dest < 0) {
        close(src);
        free(disks_arr);
        return NULL;
    }

    disks_arr[CLONE_DEST_IDX] = dest;

    return disks_arr;
}

static void close_disks(const fd_t *__arr) {
    if (!__arr) return;

    for (uint8_t i = 0; i < CLONE_DISK_COUNT; i++) {
        close(__arr[i]);
    }
}

static bool check_sizes(const char *src_path, uint64_t src_size, const char *dest_path, uint64_t dest_size) {
    if (dest_size >= src_size) return true;

    ERR(ERRC_OutOfRange, NULL, "Target is to small; %s has %" PRIu64 " bytes (%s), %s only %" PRIu64 " bytes (%s)", src_path, src_size, ui_size(src_size).text, dest_path, dest_size, ui_size(dest_size).text);
    return false;
}

static bool get_sizes(const fd_t *disks, const char *src_path, const char *dest_path, uint64_t *src_size, uint64_t *dest_size, int dest_type) {
    if (get_disk_size(disks[CLONE_SRC_IDX], src_size) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to get drive size for cloning; %s: %s", src_path, strerror(errno));
        return false;
    }
    if (dest_type == CLONE_VD_FILE) {
        struct statvfs fs;
        if (fstatvfs(disks[CLONE_DEST_IDX], &fs) != 0) {
            ERR(ERRC_IOError, NULL, "Failed to get the free space for cloning; %s: %s", dest_path, strerror(errno));
            return false;
        }
        *dest_size = (uint64_t)fs.f_bavail * fs.f_frsize;
    } else if (get_disk_size(disks[CLONE_DEST_IDX], dest_size) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to get drive size for cloning; %s: %s", dest_path, strerror(errno));
        return false;
    }
    if (*src_size == 0) {
        ERR(ERRC_InvalidDevice, NULL, "%s has a size of 0 (no medium inserted?)", src_path);
        return false;
    }
    return check_sizes(src_path, *src_size, dest_path, *dest_size);
}

static bool check_sector_sizes(const fd_t *disks, const char *src_path, const char *dest_path) {
    uint32_t src_sector = 0, dest_sector = 0;
    if (get_sector_size(disks[CLONE_SRC_IDX], &src_sector) != 0 || get_sector_size(disks[CLONE_DEST_IDX], &dest_sector) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to get sector size for cloning; %s", strerror(errno));
        return false;
    }
    if (src_sector == dest_sector) return true;

    ERR(ERRC_InvalidDevice, NULL, "Sector sizes don't match; %s uses %" PRIu32 " byte sectors, %s uses %" PRIu32 ", the copied partition table would be broken", src_path, src_sector, dest_path, dest_sector);
    return false;
}


static const drive_mt *find_named(const Vec *vec, const char *disk_name, const char *role) {
    char wanted[DEVICE_NAME_SIZE];
    if (!device_basename(disk_name, wanted, sizeof(wanted))) {
        ERR(ERRC_InvalidInput, NULL, "'%s' is not a valid disk name (%s)", disk_name, role);
        return NULL;
    }

    const drive_mt *drive = find_drive(vec, disk_name);
    if (!drive) ERR(ERRC_DeviceNotFound, NULL, "No disk or partition named '%s' (%s)", disk_name, role);
    return drive;
}

/**
 * @brief Finds both drives in @p vec and checks that they can be cloned: not the same, not overlapping, not mounted.
 * @return true with @p src and @p dest set, false on failure (ERR is set)
 */
static bool find_pair(const Vec *vec, const char *disk_src, const char *disk_dest, const drive_mt **src, const drive_mt **dest, int dest_type) {
    const drive_mt *source = find_named(vec, disk_src, "source");
    if (!source) return false;

    const drive_mt *mounted = find_mounted(vec, source);
    if (mounted) {
        ERR(ERRC_DeviceBusy, NULL, "Refusing to clone a mounted device; %s is mounted at %s, unmount it first so it can't change while it's copied", mounted->name, mounted->mountpoint);
        return false;
    }

    if (dest_type == CLONE_VD_DISK) {
        
        const drive_mt *target = find_named(vec, disk_dest, "target");
        if (!target) return false;

        mounted = find_mounted(vec, target);
        if (mounted) {
            ERR(ERRC_DeviceBusy, NULL, "Refusing to overwrite a mounted device; %s is mounted at %s, unmount it first", mounted->name, mounted->mountpoint);
            return false;
        }
    
        if (source == target) {
            ERR(ERRC_InvalidInput, NULL, "Source and target are the same device (%s)", source->name);
            return false;
        }
    
        const bool target_in_source = strcmp(target->parent, source->name) == 0;
        if (target_in_source || strcmp(source->parent, target->name) == 0) {
            ERR(ERRC_InvalidInput, NULL, "Source and target overlap; %s is a partition of %s", target_in_source ? target->name : source->name, target_in_source ? source->name : target->name);
            return false;
        }
        
        *dest = target;
    }

    *src = source;
    return true;
}


static uint8_t verify_disks(fd_t src, fd_t dest, uint64_t size, uint64_t *bad_at, int dest_type) {
    if (ioctl(src, BLKFLSBUF) != 0) return 2;

    if (dest_type == CLONE_VD_DISK) {
        if (ioctl(dest, BLKFLSBUF) != 0) return 2;        
    } else {
        if (posix_fadvise(dest, 0, 0, POSIX_FADV_DONTNEED) != 0) return 2;
    }

    static char a[CLONE_BUFFER_SIZE], b[CLONE_BUFFER_SIZE];

    for (uint64_t pos = 0; pos < size;) {
        const size_t n = (size_t)MIN((uint64_t)sizeof(a), size - pos);
        if (pread(src, a, n, (off_t)pos) != (ssize_t)n || pread(dest, b, n, (off_t)pos) != (ssize_t)n) { *bad_at = pos; return 3; }
        if (memcmp(a, b, n) != 0) { *bad_at = pos; return 1; }
        pos += n;
    }

    return 0;
}




#define CLONE_SYNC_CHUNK (uint64_t)(64 * 1024 * 1024)

/**
 * @brief Copies the first @p size bytes of @p src to @p dst and flushes them to the target, with a progress line.
 * @param src    source drive, opened with CLONE_READONLY
 * @param dst    target drive, opened with CLONE_WRITE, at least @p size bytes big
 * @param size   number of bytes to copy (the size of the source drive)
 * @param copied set to the number of bytes copied; on failure, where the copy stopped
 * @param bar    progress bar, already started
 * @return true on success, false on failure with errno set (ENODATA: source ended early, ENOSPC: target full)
 */
static bool clone_copy(fd_t src, fd_t dst, uint64_t size, uint64_t *copied, ui_progress_t *bar) {
    static char buffer[CLONE_BUFFER_SIZE];
    uint64_t started = 0, flushed = 0;

    *copied = 0;
    while (*copied < size) {
        const size_t to_read = (size_t)MIN((uint64_t)sizeof(buffer), size - *copied);
        const ssize_t got = pread(src, buffer, to_read, (off_t)*copied);

        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) { if (got == 0) errno = ENODATA; return false; }

        size_t done = 0;
        while (done < (size_t)got) {
            const ssize_t put = pwrite(dst, buffer + done, (size_t)got - done, (off_t)(*copied + done));

            if (put < 0 && errno == EINTR) continue;
            if (put <= 0) { if (put == 0) errno = ENOSPC; return false; }
            done += (size_t)put;
        }
        *copied += (uint64_t)got;

        if (*copied - started < CLONE_SYNC_CHUNK && *copied < size) continue;
        if (started > flushed && sync_file_range(dst, (off_t)flushed, (off_t)(started - flushed), SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER) != 0) return false;
        flushed = started;
        if (sync_file_range(dst, (off_t)started, (off_t)(*copied - started), SYNC_FILE_RANGE_WRITE) != 0) return false;
        started = *copied;
        ui_progress_set(bar, flushed);
    }

    return fsync(dst) == 0;
}

static const char *copy_error(int32_t error) {
    if (error == ENODATA) return "the source ended early";
    if (error == ENOSPC) return "the target is full";
    return strerror(error);
}


bool disk_clone(const char *disk_dest, const char *disk_src) {
    const fd_t *disks_array = NULL;
    const drive_mt *src = NULL, *dest = NULL;

    uint8_t dest_type = validate_dest(disk_dest);

    uint64_t copied = 0;
    uint64_t src_size = 0;
    uint64_t dest_size = 0;

    Vec disks_vec;
    if (!vec_init(&disks_vec, 8, sizeof(drive_mt))) return false;

    if (!get_physical_disk_info(&disks_vec)) {
        goto _exit_failure;
    }

    if (!find_pair(&disks_vec, disk_src, disk_dest, &src, &dest, dest_type)) {
        goto _exit_failure;
    }

    const char *dest_name = dest ? dest->name : disk_dest;

    disks_array = open_disks(src->name, dest_name, dest_type);
    if (!disks_array) {
        goto _exit_failure;
    }

    if (!get_sizes(disks_array, src->name, dest_name, &src_size, &dest_size, dest_type)) {
        goto _exit_failure;
    }

    bool dest_is_disk = false;
    if (dest_type == CLONE_VD_DISK) {
        dest_is_disk = dest->parent[0] == '\0';
        if (src->parent[0] == '\0' && dest_is_disk && !check_sector_sizes(disks_array, src->name, dest_name)) {
            goto _exit_failure;
        }
    }

    if (dest_type == CLONE_VD_DISK) cl_print_plan(&disks_vec, src, dest, src_size, dest_size);
    else cl_print_plan_file(&disks_vec, src, dest_name, src_size, dest_size);

    if (!globals.bypass_security_code) {
        if (!isatty(STDIN_FILENO)) {
            ERR(ERRC_NoInput, NULL, "Cannot ask for confirmation; stdin is not a terminal, refusing to overwrite %s", dest_name);
            goto _exit_failure;
        }

        if (!cl_confirm_clone(src->name, dest_name, dest_type == CLONE_VD_DISK ? dest_size : src_size)) {
            ui_cancelled();
            LOG_INFO_FMT("Clone of %s to %s cancelled by user", src->name, dest_name);
            if (dest_type == CLONE_VD_FILE) unlink(disk_dest);
            goto _exit_success;
        }
    }

    LOG_INFO_FMT("Clone of %s to %s (%" PRIu64 " bytes) started%s", src->name, dest_name, src_size, globals.bypass_security_code ? " without confirmation" : "");

    putchar('\n');
    ui_progress_t bar;
    ui_progress_start(&bar, src_size);
    if (!clone_copy(disks_array[CLONE_SRC_IDX], disks_array[CLONE_DEST_IDX], src_size, &copied, &bar)) {
        const int32_t error = errno;
        ui_progress_stop(&bar, false);
        ERR(ERRC_IOError, NULL, "Clone failed, the target is %s; %s → %s stopped at byte %" PRIu64 ": %s", dest_type == CLONE_VD_DISK ? "now incomplete" : "deleted again", src->name, dest_name, copied, copy_error(error));
        goto _exit_failure;
    }
    const double seconds = ui_progress_seconds(&bar);
    ui_progress_stop(&bar, true);

    bool replug_hint = false;
    if (dest_type == CLONE_VD_DISK) replug_hint = dest_is_disk && ioctl(disks_array[CLONE_DEST_IDX], BLKRRPART) != 0;
    
    LOG_INFO_FMT("Cloned %s to %s (%" PRIu64 " bytes)", src->name, dest_name, src_size);

    uint64_t bad_at = 0;
    const uint8_t verification = verify_disks(disks_array[CLONE_SRC_IDX], disks_array[CLONE_DEST_IDX], src_size, &bad_at, dest_type);

    if (verification == 2) {
        ERR(ERRC_IOError, NULL, "Failed to clear disk buffers");
        goto _exit_failure;
    } else if (verification == 1) {
        ERR(ERRC_IOError, NULL, "Verification of similarity of the cloned data failed at byte %" PRIu64, bad_at);
        goto _exit_failure;
    } else if (verification == 3) {
        ERR(ERRC_IOError, NULL, "Failed to read the disks for verification at byte %" PRIu64 ": %s", bad_at, strerror(errno));
        goto _exit_failure;
    }
    
    if (dest_type == CLONE_VD_DISK) cl_print_done(src->name, dest_name, src_size, dest_size, seconds, replug_hint);
    else cl_print_done_file(src->name, dest_name, src_size, seconds);
    goto _exit_success;

_exit_failure:
    if (dest_type == CLONE_VD_FILE && disks_array) unlink(disk_dest);
    close_disks(disks_array);
    vec_free(&disks_vec);
    free((void *)disks_array);
    return false;

_exit_success:
    close_disks(disks_array);
    vec_free(&disks_vec);
    free((void *)disks_array);
    return true;
}