#include "sectr_logger.h"

bool open_log_file(void) {
    if (globals.log_path.path == NULL) {
        fprintf(stderr, "Failed to determine the log file path\n");
        return false;
    }

    FILE *log_file = fopen(globals.log_path.path, "a+");

    if (log_file == NULL) {
        fprintf(stderr, "Failed to open file: %s%s%s\n", BOLD, globals.log_path.path, RST);
        return false;
    }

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
