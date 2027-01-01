#include "globals.h"
#include "Debug/sectr_err.h"
#include <errno.h>
#include <pwd.h>
#include <sys/stat.h>

globals_t globals = {
    false, false, false, false, false,
    {NULL, NULL, NULL},
    {NULL, NULL, NULL}
};

void globals_set_ptr_fd(FILE **dest, FILE *src) {
    *dest = src;
}

bool make_log_dir(void) {
    return mkdir(LOG_DIR, 0700) == 0 || errno == EEXIST;
}

char *build_log_path(const char *file) {
    char *path_buffer = (char*)malloc(PATH_MAX);
    if (path_buffer == NULL) {
        ERR(ERRC_AllocationFault, NULL, "failed to build log path; malloc() failed");
        return NULL;
    }

    snprintf(path_buffer, PATH_MAX, "%s/%s", LOG_DIR, file);
    return path_buffer;
}

static const char *config_home(void) {
    const char *sudo_user = getenv("SUDO_USER");
    if (geteuid() != 0 || !sudo_user || sudo_user[0] == '\0') return getenv("HOME");

    const struct passwd *user = getpwnam(sudo_user);
    if (!user || !user->pw_dir || user->pw_dir[0] != '/') return getenv("HOME");
    return user->pw_dir;
}

char *build_config_path(const char *file) {
    const char *home = config_home();
    if (!home || home[0] != '/') {
        ERR(ERRC_MissingData, NULL, "Failed to determine home directory; HOME environment variable is not set or invalid");
        return NULL;
    }

    char *path_buffer = (char*)malloc(PATH_MAX);
    if (!path_buffer) {
        ERR(ERRC_AllocationFault, NULL, "failed to build config path; malloc() failed");
        return NULL;
    }

    int64_t n = snprintf(path_buffer, PATH_MAX, "%s/.config/sectrc/%s", home, file);
    if (n < 0 || (uint64_t)n >= PATH_MAX) {
        free(path_buffer);
        ERR(ERRC_OutOfRange, NULL, "config path is too long; %s/.config/sectrc/%s", home, file);
        return NULL;
    }

    return path_buffer;
}

void free_globals(void) {
    free(globals.log_path.path);
    free(globals.config_path.path);
}


bool set_nolog_true(const char **values, void *context) {
    (void)values;
    (void)context;
    globals.no_log = true;
    return true; 
}

bool set_no_color_true(const char **values, void *context) {
    (void)values;
    (void)context;
    globals.no_color = true;
    return true;
}

bool set_standalone_true(const char **values, void *context) {
    (void)values;
    (void)context;
    globals.stand_alone = true;
    globals.no_log = true;

    free_globals();

    globals.log_path.path = NULL;
    globals.config_path.path = NULL;
    return true;
}

bool set_no_config_true(const char **values, void *context) {
    (void)values;
    (void)context;
    free(globals.config_path.path);
    globals.config_path.path = NULL;
    return true;
}

bool set_bypass_security_code_true(const char **values, void *context) {
    (void)values;
    (void)context;
    globals.bypass_security_code = true;
    return true;
}

const char *sectr_color(const char *code) {
    return globals.no_color ? "" : code;
}
