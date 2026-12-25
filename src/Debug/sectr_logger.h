#pragma once

#include "../defs.h"
#include "../globals.h"
#include <time.h>

enum LOG_TYPE {
    logt_err,
    logt_warn,
    logt_info,
};

bool open_log_file(void);
void close_log_file(void);

void sectr_log(enum LOG_TYPE log_type, const char *msg);

void sectr_log_fmt(enum LOG_TYPE log_type, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#define LOG_FMT(type, ...) if (!globals.no_log) sectr_log_fmt(type, __VA_ARGS__)

#define LOG_ERR(msg) if (!globals.no_log) sectr_log(logt_err, msg)

#define LOG_WARN(msg) if (!globals.no_log) sectr_log(logt_warn, msg)
#define LOG_INFO(msg) if (!globals.no_log) sectr_log(logt_info, msg)

#define LOG_WARN_FMT(...) if (!globals.no_log) sectr_log_fmt(logt_warn, __VA_ARGS__)
#define LOG_INFO_FMT(...) if (!globals.no_log) sectr_log_fmt(logt_info, __VA_ARGS__)


bool clear_logs(const char *value, void *context);
bool view_logs(size_t lines_to_count);