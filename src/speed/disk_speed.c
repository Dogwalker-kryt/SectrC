#include "disk_speed.h"
#include "speed_ui.h"
#include <errno.h>
#include <inttypes.h>
#include <sys/mount.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/param.h>
#include "../disk/disk.h"
#include "../Debug/sectr_err.h"

static double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static double measure_read(fd_t fd) {
    ioctl(fd, BLKFLSBUF);

    const double start = now_seconds();
    uint64_t bytes_read = 0;
    uint8_t buffer[_1MiB];
    uint64_t offset = 0;

    double elapsed = 0;
    while(elapsed < 10) {
        ssize_t n = pread(fd, buffer, sizeof(buffer), (off_t)offset);

        if (n < 0) return -1;
        else if (n == 0) {
            elapsed = now_seconds() - start;
            break;
        }
        
        elapsed = now_seconds() - start;
        bytes_read += n;
        offset += _1MiB;
    }   

    return (double)((double)bytes_read / (double)(_1MiB * elapsed));
}

#define MEASUREWRITE_BUFFER_SIZE ((uint64_t)(256 * _1MiB))
#define MEASUREWRITE_STEP ((uint64_t)(8 * _1MiB))
/**
 * @brief measures write speed of disk, writes back the same data it read before
 * 
 * @param fd 
 * @return double (-1 if error; Sets ERR) 
 */
static double measure_write(fd_t fd) {
    double result = -1;
    double elapsed = 0;
    uint64_t written = 0;

    ioctl(fd, BLKFLSBUF);

    uint8_t *read_buffer = (uint8_t*)malloc(MEASUREWRITE_BUFFER_SIZE);
    if (!read_buffer) {
        ERR(ERRC_AllocationFault, NULL, "malloc failed for read_buffer");
        return -1;
    }

    const ssize_t n_read = pread(fd, read_buffer, MEASUREWRITE_BUFFER_SIZE, (off_t)0);
    if (n_read <= 0) {
        ERR(ERRC_IOError, NULL, "Failed to read data for measurement: %s", n_read < 0 ? strerror(errno) : "the disk is empty");
        goto _Lout;
    }

    const double start = now_seconds();

    while (written < (uint64_t)n_read && elapsed < 10) {
        const size_t len = (size_t)MIN(MEASUREWRITE_STEP, (uint64_t)n_read - written);
        const ssize_t n = pwrite(fd, read_buffer + written, len, (off_t)written);

        if (n <= 0 || fdatasync(fd) != 0) {
            ERR(ERRC_IOError, NULL, "Failed to write data for measurement at byte %" PRIu64 ": %s", written, n == 0 ? "no space left" : strerror(errno));
            goto _Lout;
        }

        written += (uint64_t)n;
        elapsed = now_seconds() - start;
    }

    result = (double)written / (_1MiB * elapsed);

_Lout:
    free(read_buffer);
    return result;
}

bool disk_speed(const char *disk_name) {
    const fd_t ro_disk = open_disk(disk_name, DISK_READONLY);
    if (ro_disk == -1) return false;

    speed_print_header(disk_name);
    const bool test_write = speed_confirm_write(disk_name);

    speed_print_running("read");
    const double read_speed = measure_read(ro_disk);
    close(ro_disk);
    if (read_speed == -1) {
        ERR(ERRC_IOError, NULL, "Failed to measure read speed of %s", disk_name);
        return false;
    }

    double write_speed = -1;
    if (test_write) {
        const fd_t w_disk = open_disk(disk_name, DISK_WRITE);
        if (w_disk == -1) return false;

        speed_print_running("write");
        write_speed = measure_write(w_disk);
        close(w_disk);
        if (write_speed == -1) return false;
    }

    speed_print_result(read_speed, write_speed);
    return true;
}
