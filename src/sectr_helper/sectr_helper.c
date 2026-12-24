#include "sectr_helper.h"
#include "../Debug/sectr_err.h"
#include "../ui/ui.h"
#include "../security/permission.h"
#include <inttypes.h>

char *device_basename(const char *device_name, char *buf, size_t buf_size) {
    buf[0] = '\0';

    size_t end = strlen(device_name);
    while (end > 0 && device_name[end - 1] == '/') --end;

    size_t start = end;
    while (start > 0 && device_name[start - 1] != '/') --start;

    size_t length = end - start;
    if (length == 0 || length >= buf_size) return NULL;

    memcpy(buf, device_name + start, length);
    buf[length] = '\0';
    return buf;
}

bool device_matches(const char *device, const char *wanted) {
    size_t length = strlen(wanted);
    while (length > 0 && wanted[length - 1] == '/') --length;
    if (length == 0) return false;

    const char *slash = strrchr(device, '/');
    const bool wanted_is_path = memchr(wanted, '/', length) != NULL;
    const char *name = slash && !wanted_is_path ? slash + 1 : device;
    return strlen(name) == length && memcmp(name, wanted, length) == 0;
}

const drive_mt *find_drive(const Vec *vec, const char *wanted) {
    const drive_mt *drives = vec->data;

    for (uint32_t i = 0; i < vec->element_count; ++i) {
        if (device_matches(drives[i].name, wanted)) return &drives[i];
    }
    return NULL;
}

const drive_mt *find_mounted(const Vec *vec, const drive_mt *target) {
    const drive_mt *drives = vec->data;

    for (uint32_t i = 0; i < vec->element_count; ++i) {
        const drive_mt *drive = &drives[i];
        const bool belongs = drive == target || strcmp(drive->parent, target->name) == 0;
        if (belongs && drive->mountpoint[0] != '\0') return drive;
    }
    return NULL;
}

bool clear_logs(void) {
    if (!globals.stand_alone && !is_root()) {
        ERR(ERRC_PermissionDenied, NULL, "Clearing the log requires root privileges. Please run with 'sudo'");
        return false;
    }

    if (unlikely(globals.stand_alone || !globals.log_path.fd)) {
        ERR(ERRC_DataUnavailable, "Cannot clear logs", "logging is turned off (--stand-alone, no_log in the config or no log file)");
        return false;
    }

    if (unlikely(fflush(globals.log_path.fd) != 0)) {
        ERR(ERRC_IOError, NULL, "Failed to clear log file; %s", globals.log_path.path);
        return false;
    }

    FILE *log_file = freopen(globals.log_path.path, "w+", globals.log_path.fd);
    globals_set_ptr_fd(&globals.log_path.fd, log_file);
    if (unlikely(!log_file)) {
        ERR(ERRC_IOError, NULL, "Failed to clear log file; %s", globals.log_path.path);
        return false;
    }

    char path[PATH_MAX];
    ui_tilde_path(globals.log_path.path, path, sizeof(path));
    ui_ok("Log cleared  %s%s%s", GRAY, path, RST);
    return true;
}

static void print_log_line(const char *line) {
    const char *tag = strchr(line, '[');
    const char *close = tag ? strchr(tag, ']') : NULL;
    if (unlikely(!tag || !close)) {
        printf("  %s", line);
        return;
    }

    const char *color = strncmp(tag, "[ERROR]", 7) == 0 ? RED : strncmp(tag, "[WARNING]", 9) == 0 ? YELLOW : BLUE;
    printf("  %s%.*s%s%s%s%.*s%s%s", GRAY, (int)(tag - line), line, RST, BOLD, color, (int)(close - tag + 1), tag, RST, close + 1);
}

bool view_logs(size_t lines_to_count) {
    if (!globals.stand_alone && !is_root()) {
        ERR(ERRC_PermissionDenied, NULL, "Reading the log requires root privileges. Please run with 'sudo'");
        return false;
    }

    if (unlikely(globals.stand_alone || !globals.log_path.fd)) {
        ERR(ERRC_DataUnavailable, "Cannot view logs", "logging is turned off (--stand-alone, no_log in the config or no log file)");
        return false;
    }

    if (fflush(globals.log_path.fd) != 0 || fseek(globals.log_path.fd, 0, SEEK_SET) != 0) {
        ERR(ERRC_IOError, NULL, "Cannot read logs; failed to seek log file");
        return false;
    }

    char *line = NULL;
    size_t capacity = 0;
    uint64_t total_lines = 0;
    
    while (getline(&line, &capacity, globals.log_path.fd) != -1) {
        ++total_lines;
    }

    if (unlikely(ferror(globals.log_path.fd))) {
        free(line);
        ERR(ERRC_IOError, NULL, "Cannot read logs; failed while counting log lines");
        return false;
    }

    char path[PATH_MAX];
    ui_tilde_path(globals.log_path.path, path, sizeof(path));

    if (total_lines == 0) {
        free(line);
        ui_ok("The log is empty  %s%s%s", GRAY, path, RST);
        return true;
    }

    uint64_t lines_to_skip = (lines_to_count > 0 && lines_to_count < total_lines) ? total_lines - lines_to_count : 0;
    if (fseek(globals.log_path.fd, 0, SEEK_SET) != 0) {
        free(line);
        ERR(ERRC_IOError, NULL, "Cannot read logs; failed to rewind log file");
        return false;
    }

    printf("\n  %s%s▍ Log%s  %s%s  ·  %" PRIu64 " of %" PRIu64 " lines%s\n\n", BOLD, PURPLE, RST, GRAY, path, total_lines - lines_to_skip, total_lines, RST);

    uint64_t line_number = 0;
    while (getline(&line, &capacity, globals.log_path.fd) != -1) {
        if (line_number++ >= lines_to_skip) print_log_line(line);
    }
    free(line);
    putchar('\n');

    if (unlikely(ferror(globals.log_path.fd))) {
        ERR(ERRC_IOError, NULL, "Cannot read logs; failed while displaying log lines");
        return false;
    }
    return true;
}

char *construct_disk_path(char *disk_name) {
    static char actual_disk_name[DEVICE_NAME_SIZE];
    char dev_path[5] = { '/', 'd', 'e', 'v', '/' };     
    const size_t len = strlen(disk_name);

    if (len >= 6) {
        
        for (uint8_t i = 0; i < 5; i++) {
            if (disk_name[i] == dev_path[i]) continue;
            goto _l1;
        }
        goto _l2;
        
    } else if (len <= 5) goto _l1;

_l1:
    snprintf(actual_disk_name, sizeof(actual_disk_name), "/dev/%s", disk_name);
    return actual_disk_name;

_l2:
    return disk_name;
}