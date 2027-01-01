#pragma once

#include "defs.h"
#include "path/sectr_path.h"

/* Only root can write here, so nobody else can swap the log for a link. The tests use their own folder. */
#ifndef LOG_DIR
#define LOG_DIR "/var/log/sectrc"
#endif

typedef struct globals_t {
    bool bypass_security_code;
    bool quick_erase;
    bool no_log;
    bool no_color;
    bool stand_alone;

    path_t log_path;
    path_t config_path;
} globals_t;

extern globals_t globals;

void globals_set_ptr_fd(FILE **dest, FILE *src);

bool make_log_dir(void);

char *build_log_path(const char *file);

char *build_config_path(const char *file);

__always_inline void set_globals(void) {
    globals.bypass_security_code = false;
    globals.quick_erase = false;
    globals.no_log = false;
    globals.no_color = false;
    globals.stand_alone = false;

    char *log = build_log_path("log.txt");
    char *cfg = build_config_path("config.conf");

    globals.log_path.path = log;
    globals.config_path.path = cfg;
} 

void free_globals(void);

bool set_nolog_true(const char **values, void *context);

bool set_no_color_true(const char **values, void *context);

bool set_standalone_true(const char **values, void *context);

bool set_no_config_true(const char **values, void *context);

bool set_bypass_security_code_true(const char **values, void *context);