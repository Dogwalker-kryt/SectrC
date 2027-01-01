#define _GNU_SOURCE
#include "overwriter.h"
#include "ow_ui.h"
#include "../defs.h"
#include "../globals.h"
#include "../Debug/sectr_err.h"
#include "../disk/disk.h"
#include "../security/prompt.h"
#include "../security/permission.h"
#include "../spinner/spinner.h"
#include "../ui/ui.h"
#include "../ui/ui_progress.h"
#include "../bytes/bytes.h"
#include "../ptreader/ptreader.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linux/fs.h>
#include <sys/param.h>

#define WRITE_BUFFER_SIZE (1024 * 1024)
#define SYNC_CHUNK_SIZE (64 * 1024 * 1024)

typedef enum {
    OM_DONE,
    OM_UNSUPPORTED,
    OM_FAILED,
    OM_NOT_ZERO,
} om_result_t;

static void close_drive(int32_t disk) {
    close(disk);
}


typedef struct {
    bool blkdiscard;
    bool blksecurediscard;
} support_t;

static const support_t *check_support(const char *queue_disk_name, support_t *support) {
    char path_buffer[PATH_MAX];

    snprintf(path_buffer, sizeof(path_buffer), "/sys/block/%s/queue/discard_max_bytes", queue_disk_name);
    const uint64_t discard_max = read_sysfs_u64(path_buffer);

    snprintf(path_buffer, sizeof(path_buffer), "/sys/block/%s/queue/discard_granularity", queue_disk_name);
    const uint64_t discard_granularity = read_sysfs_u64(path_buffer);

    support->blkdiscard = discard_granularity > 0 && discard_max > 0;
    support->blksecurediscard = support->blkdiscard;
    return support;
}

#define ZERO_CHECK_READ_BUFF_SIZE (uint64_t)(1024 * 1024)
/**
 * @brief checks the disk/file aka %fd if its from 0 to %size is all zero's
 * 
 * @param fd 
 * @param size 
 * @return om_result_t (sets ERR)
 */
static om_result_t check_zero(fd_t fd, uint64_t size) {
    if (ioctl(fd, BLKFLSBUF) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to clear the disk cache before checking; %s", strerror(errno));
        return OM_FAILED;
    }

    om_result_t result = OM_FAILED;
    uint64_t checked = 0;
    uint8_t *buffer = (uint8_t*)calloc(ZERO_CHECK_READ_BUFF_SIZE, sizeof(uint8_t));
    if (!buffer) {
        ERR(ERRC_AllocationFault, NULL, "Failed to allocate the zero check buffer");
        return result;
    }

    ui_note(GRAY, "checking that everything is zero");
    ui_progress_t bar;
    ui_progress_start(&bar, size);
    while (checked < size) {
        const uint64_t to_read = (uint64_t)MIN(ZERO_CHECK_READ_BUFF_SIZE, size - checked);
        const ssize_t read = pread(fd, buffer, (size_t)to_read, (off_t)checked);

        if (read < 0 && errno == EINTR) continue;
        if (read <= 0) {
            ERR(ERRC_IOError, NULL, "Failed to read the disk at byte %" PRIu64 " while checking: %s", checked, read < 0 ? strerror(errno) : "it ends too early");
            goto out;
        }

        if (!is_zero(buffer, read)) {
            result = OM_NOT_ZERO;
            goto out;
        }
        checked += read;
        ui_progress_set(&bar, checked);
    }
    result = OM_DONE;

out:
    putchar('\n');
    if (result == OM_NOT_ZERO) ui_note(YELLOW, "there is still data on it");
    free(buffer);
    return result;
}

/**
 * @brief 
 * 
 * @param fd 
 * @param size 
 * @return om_result_t (sets ERR)
 */
static om_result_t om_perform_secure_discard(int32_t fd, uint64_t size) {
    uint64_t range[2] = {0, size};

    spinner_start_pt("Secure discard");
    const int32_t result = ioctl(fd, BLKSECDISCARD, &range);
    const int32_t error = errno;
    spinner_kill_pt();

    if (result == 0) return OM_DONE;
    if (error == EOPNOTSUPP) return OM_UNSUPPORTED;

    ERR(ERRC_IOError, NULL, "Secure discard failed; %s", strerror(error));
    return OM_FAILED;
}

/**
 * @brief 
 * 
 * @param fd 
 * @param size 
 * @return om_result_t (sets ERR)
 */
static om_result_t om_perform_discard(int32_t fd, uint64_t size) {
    uint64_t range[2] = {0, size};

    spinner_start_pt("Discard");
    const int32_t result = ioctl(fd, BLKDISCARD, &range);
    const int32_t error = errno;
    spinner_kill_pt();

    if (result == 0) return OM_DONE;
    if (error == EOPNOTSUPP) return OM_UNSUPPORTED;

    ERR(ERRC_IOError, NULL, "Discard failed; %s", strerror(error));
    return OM_FAILED;
}

static bool use_direct_io(fd_t fd) {
    const int32_t flags = fcntl(fd, F_GETFL);
    if (flags >= 0 && fcntl(fd, F_SETFL, flags | O_DIRECT) == 0) return true;

    ERR(ERRC_IOError, NULL, "Failed to turn on direct access to the drive; %s", strerror(errno));
    return false;
}

/**
 * @brief Writes zeros to the whole drive and reads every 64 MiB back to check them, before it goes on.
 *
 * O_DIRECT skips the page cache, so the check sees the disk and not the zeros in the RAM.
 * 
 * @returns bool (sets ERR)
 */
static bool om_perform_zeroout(int32_t fd, uint64_t size) {
    bool result = false;
    uint64_t written = 0, checked = 0;

    uint8_t *write_buffer = aligned_alloc(_4096_aligned, WRITE_BUFFER_SIZE);
    uint8_t *read_buffer = aligned_alloc(_4096_aligned, WRITE_BUFFER_SIZE);
    if (!write_buffer || !read_buffer) {
        ERR(ERRC_AllocationFault, NULL, "Failed to allocate the zero-fill buffers");
        goto out;
    }
    memset(write_buffer, 0, WRITE_BUFFER_SIZE);

    if (!use_direct_io(fd)) goto out;

    ui_progress_t bar;
    ui_progress_start(&bar, size);
    while (written < size) {
        const size_t to_write = (size_t)MIN((uint64_t)WRITE_BUFFER_SIZE, size - written);
        const ssize_t put = write(fd, write_buffer, to_write);

        if (put < 0 && errno == EINTR) continue;
        if (put <= 0) {
            ERR(ERRC_IOError, NULL, "Failed to write zeros to drive at byte %" PRIu64 ": %s", written, put < 0 ? strerror(errno) : "no space left");
            goto out;
        }

        written += (uint64_t)put;
        ui_progress_set(&bar, (written + checked) / 2);
        if (written - checked < SYNC_CHUNK_SIZE && written < size) continue;

        if (fdatasync(fd) != 0) {
            ERR(ERRC_IOError, NULL, "Failed to flush zeros to drive before byte %" PRIu64 ": %s", written, strerror(errno));
            goto out;
        }

        while (checked < written) {
            const size_t to_read = (size_t)MIN((uint64_t)WRITE_BUFFER_SIZE, written - checked);
            const ssize_t got = pread(fd, read_buffer, to_read, (off_t)checked);

            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) {
                ERR(ERRC_IOError, NULL, "Failed to read the disk at byte %" PRIu64 " while checking: %s", checked, got < 0 ? strerror(errno) : "it ends too early");
                goto out;
            }
            if (!is_zero(read_buffer, (size_t)got)) {
                ERR(ERRC_CorruptedData, NULL, "Zero verification failed, there is still data after byte %" PRIu64 " although zeros were written", checked);
                goto out;
            }

            checked += (uint64_t)got;
            ui_progress_set(&bar, (written + checked) / 2);
        }
    }
    result = true;

out:
    putchar('\n');
    free(write_buffer);
    free(read_buffer);
    return result;
}

static bool erase(int32_t fd, uint64_t size, const char *queue_disk_name, const char **method) {
    support_t support;
    check_support(queue_disk_name, &support);

    if (support.blksecurediscard) {
        ui_note(GRAY, "secure discard…");
        om_result_t result = om_perform_secure_discard(fd, size);
        if (result == OM_DONE) result = check_zero(fd, size);
        if (result == OM_FAILED) return false;
        if (result == OM_DONE) { *method = "secure discard"; return true; }
    }

    if (support.blkdiscard) {
        ui_note(GRAY, "discarding…");
        om_result_t result = om_perform_discard(fd, size);
        if (result == OM_DONE) result = check_zero(fd, size);
        if (result == OM_FAILED) return false;
        if (result == OM_DONE) { *method = "discard"; return true; }
    }

    ui_note(GRAY, "writing zeros and checking them, this can take long");
    if (!om_perform_zeroout(fd, size)) return false;
    *method = "zero fill";
    return true;
}

typedef struct {
    uint64_t start;
    uint64_t size;
} disk_range_t;

/**
 * @brief Reads where the partitions are (in bytes) from the table on the disk. Without a readable table there are none.
 * 
 * @returns size_t (sets ERR)
 */
static size_t find_partitions(fd_t fd, disk_range_t ranges[GPT_MAX_PARTS]) {
    uint8_t pt_entry[PT_SIZE];
    if (!read_pt(fd, pt_entry, 0) || pt_entry[510] != 0x55 || pt_entry[511] != 0xAA) return 0;

    size_t count = 0;
    if (check_gpt(pt_entry)) {
        gpt_partition_t gpt_parts[GPT_MAX_PARTS];
        if (!read_gpt(fd, gpt_parts, &count)) {
            ui_note(YELLOW, "can't read the GPT, clearing only the start and end of the disk");
            return 0;
        }
        for (size_t i = 0; i < count; ++i) ranges[i] = (disk_range_t){gpt_parts[i].first_sector * PT_SECTOR_SIZE, gpt_parts[i].sector_count * PT_SECTOR_SIZE};
        return count;
    }

    for (size_t i = 0; i < MBR_MAX_PARTS; ++i) {
        const uint8_t *entry = pt_entry + 446 + i * 16;
        pt_t part;
        if (entry[4] == 0 || !part_table(&part, entry)) continue;
        ranges[count++] = (disk_range_t){part.first_sector * PT_SECTOR_SIZE, part.sector_count * PT_SECTOR_SIZE};
    }
    return count;
}

/**
 * @brief Overwrites a byte range with zeros, flushes it, and reads it back to verify it.
 *
 * Short reads and writes are continued, and calls interrupted by a signal (EINTR) are retried.
 * On failure, the range may already be partially overwritten.
 *
 * @param fd Open file descriptor of the drive, readable and writable
 * @param zeros Zero-filled buffer of at least @p len bytes
 * @param read_buffer Scratch buffer of at least @p len bytes, its contents are overwritten
 * @param start Absolute offset of the first byte to clear
 * @param len Number of bytes to clear
 * @return true if the whole range was written, flushed and verified as zero, false otherwise (sets ERR)
 *
 * @note The read only verifies the physical medium if @p fd bypasses the page cache (e.g. O_DIRECT).
 *       With O_DIRECT, both buffers, @p start and @p len must be suitably aligned.
 */
static bool clear_range(fd_t fd, const uint8_t *zeros, uint8_t *read_buffer, uint64_t start, size_t len) {
    for (size_t done = 0; done < len;) {
        const ssize_t put = pwrite(fd, zeros, len - done, (off_t)(start + done));
        if (put < 0 && errno == EINTR) continue;
        if (put <= 0) {
            ERR(ERRC_IOError, NULL, "Failed to write zeros to drive at byte %" PRIu64 ": %s", start + done, put < 0 ? strerror(errno) : "no space left");
            return false;
        }
        done += (size_t)put;
    }

    if (fdatasync(fd) != 0) {
        ERR(ERRC_IOError, NULL, "Failed to flush zeros to drive at byte %" PRIu64 ": %s", start, strerror(errno));
        return false;
    }

    for (size_t done = 0; done < len;) {
        const ssize_t got = pread(fd, read_buffer, len - done, (off_t)(start + done));
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) {
            ERR(ERRC_IOError, NULL, "Failed to read the disk at byte %" PRIu64 " while checking: %s", start + done, got < 0 ? strerror(errno) : "it ends too early");
            return false;
        }
        if (!is_zero(read_buffer, (size_t)got)) {
            ERR(ERRC_CorruptedData, NULL, "Zero verification failed, there is still data after byte %" PRIu64 " although zeros were written", start + done);
            return false;
        }
        done += (size_t)got;
    }
    return true;
}

/**
 * @brief Clears the first and last 1 MiB, that is where partition tables and filesystems have their signatures.
 * 
 * @note sets ERR throw clear_range() calls
 */
static bool clear_ends(fd_t fd, const uint8_t *zeros, uint8_t *read_buffer, uint64_t start, uint64_t size) {
    const size_t len = (size_t)MIN((uint64_t)_1MiB, size);
    return clear_range(fd, zeros, read_buffer, start, len) && clear_range(fd, zeros, read_buffer, start + size - len, len);
}

/**
 * @brief Clears only the ends of the disk and of every partition on it. The files in between can still be recovered.
 *
 * The table is read before it gets cleared, and before O_DIRECT, because the PT reader uses unaligned buffers.
 * 
 * @note sets ERR throw clear_end() calls 
 */
static bool fast_erase(fd_t fd, uint64_t size, bool whole_disk) {
    bool result = false;
    uint8_t *zeros = aligned_alloc(_4096_aligned, _1MiB);
    uint8_t *read_buffer = aligned_alloc(_4096_aligned, _1MiB);
    if (!zeros || !read_buffer) {
        ERR(ERRC_AllocationFault, NULL, "Failed to allocate zero buffer");
        goto out;
    }
    memset(zeros, 0, _1MiB);

    disk_range_t parts[GPT_MAX_PARTS];
    const size_t count = whole_disk ? find_partitions(fd, parts) : 0;

    if (!use_direct_io(fd)) goto out;
    if (!clear_ends(fd, zeros, read_buffer, 0, size)) goto out;

    for (size_t i = 0; i < count; ++i) {
        if (parts[i].start >= size || parts[i].size == 0) continue;
        if (!clear_ends(fd, zeros, read_buffer, parts[i].start, MIN(parts[i].size, size - parts[i].start))) goto out;
    }

    if (whole_disk && ioctl(fd, BLKRRPART) != 0) ui_note(GRAY, "replug the disk, Linux still remembers the old partitions");
    result = true;

out:
    free(zeros);
    free(read_buffer);
    return result;
}


bool disk_overwrite(const char *disk_name) {
    char wanted[DEVICE_NAME_SIZE];
    if (!device_basename(disk_name, wanted, sizeof(wanted))) {
        ERR(ERRC_InvalidInput, NULL, "'%s' is not a valid disk name", disk_name);
        return false;
    }

    Vec vec;
    if (!vec_init(&vec, 8, sizeof(drive_mt))) return false;
    if (!get_physical_disk_info(&vec)) {
        vec_free(&vec);
        return false;
    }

    const drive_mt *target = find_drive(&vec, disk_name);
    if (!target) {
        vec_free(&vec);
        ERR(ERRC_DeviceNotFound, NULL, "No disk or partition named '%s'", disk_name);
        return false;
    }

    const drive_mt *mounted = find_mounted(&vec, target);
    if (mounted) {
        ERR(ERRC_DeviceBusy, NULL, "Refusing to overwrite a mounted device; %s is mounted at %s, unmount it first", mounted->name, mounted->mountpoint);
        vec_free(&vec);
        return false;
    }

    char device_path[DEVICE_NAME_SIZE], queue_disk_name[DEVICE_NAME_SIZE];
    snprintf(device_path, sizeof(device_path), "%s", target->name);
    if (!device_basename(target->parent[0] ? target->parent : target->name, queue_disk_name, sizeof(queue_disk_name))) {
        ERR(ERRC_CorruptedData, NULL, "Bad device name from udev: '%s'", target->name);
        vec_free(&vec);
        return false;
    }

    const int32_t fd = open_disk(device_path, DISK_WRITE);
    if (fd < 0) {
        vec_free(&vec);
        return false;
    }

    struct stat st;
    uint64_t size = 0;
    if (fstat(fd, &st) != 0 || !S_ISBLK(st.st_mode)) {
        ERR(ERRC_InvalidDevice, NULL, "%s is not a block device", device_path);
        close_drive(fd);
        vec_free(&vec);
        return false;
    }
    if (get_disk_size(fd, &size) != 0 || size == 0) {
        ERR(ERRC_IOError, NULL, "Failed to get drive size for overwriting; %s: %s", device_path, size == 0 ? "size is 0" : strerror(errno));
        close_drive(fd);
        vec_free(&vec);
        return false;
    }

    const bool whole_disk = target->parent[0] == '\0';
    print_erase_list(&vec, target);
    vec_free(&vec);

    if (!globals.bypass_security_code) {
        if (!isatty(STDIN_FILENO)) {
            ERR(ERRC_NoInput, "Cannot ask for confirmation", "stdin is not a terminal, refusing to overwrite %s", device_path);
            close_drive(fd);
            return false;
        }

        if (!ow_confirm_erase(device_path, size, globals.quick_erase)) {
            ui_cancelled();

            LOG_INFO_FMT("Overwrite of %s cancelled by user", device_path);
            
            close_drive(fd);
            return true;
        }
    }
    
    LOG_INFO_FMT("Overwrite of %s (%" PRIu64 " bytes) started%s", device_path, size, (globals.bypass_security_code ? " without confirmation" : ""));

    putchar('\n');
    const char *method = "quick, old files can still be recovered";
    const bool ok = globals.quick_erase ? fast_erase(fd, size, whole_disk) : erase(fd, size, queue_disk_name, &method);
    close_drive(fd);

    if (!ok) return false;
    
    LOG_INFO_FMT("Overwrote %s (%" PRIu64 " bytes) using %s", device_path, size, method);
    
    ow_print_done(device_path, size, method);
    return true;
}
