#include "sectr_logger.h"
#include "sectr_err.h"
#include "../ui/ui.h"
#include "../security/permission.h"
#include <inttypes.h>

bool open_log_file(void) {
    if (globals.log_path.path == NULL) return false;

    FILE *log_file = fopen(globals.log_path.path, "a+");
    if (log_file == NULL) return false;

    globals_set_ptr_fd(&globals.log_path.fd, log_file);
    return true;
}

void close_log_file(void) {
    if (globals.log_path.fd == NULL) return;
    fclose(globals.log_path.fd);
    globals_set_ptr_fd(&globals.log_path.fd, NULL);
}

static const char *log_message(enum LOG_TYPE log_type) {
    switch (log_type) {
        case logt_err:
            return " [ERROR] ";
        case logt_warn:
            return " [WARNING] ";
        case logt_info:
            return " [INFO] ";
        default:
            return " [VOID] "; 
    }
}

static char *get_time(void) {
    time_t time_now = time(NULL);
    struct tm local;

    if (time_now == (time_t)-1 || localtime_r(&time_now, &local) == NULL) {
        fprintf(stderr, "Failed to get current time\n");
        return NULL;
    }
    static char time_str[26];
    strftime(time_str, sizeof(time_str), "%d-%m-%Y %H:%M:%S", &local);
    return time_str;
}

void sectr_log(enum LOG_TYPE log_type, const char *msg) {
    char *time_str = get_time();
    const char *log_type_str = log_message(log_type);

    if (time_str == NULL || log_type_str == NULL || globals.log_path.fd == NULL) {
        return;
    }

    fprintf(globals.log_path.fd, "%s%s%s\n", time_str, log_type_str, msg);
    fflush(globals.log_path.fd);
}


void sectr_log_fmt(enum LOG_TYPE log_type, const char *fmt, ...) {
    char *time_str = get_time();
    const char *log_type_str = log_message(log_type);

    if (unlikely(time_str == NULL || log_type_str == NULL) || globals.log_path.fd == NULL) return;

    va_list args;
    va_start(args, fmt);    
    fprintf(globals.log_path.fd, "%s%s", time_str, log_type_str);
    vfprintf(globals.log_path.fd, fmt, args);
    va_end(args);

    fputc('\n', globals.log_path.fd);
    fflush(globals.log_path.fd);
}



bool clear_logs(const char *value, void *context) {
    (void)value;
    (void)context;
    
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