#include "test.h"
#include "../src/overwriter/overwriter.c"
#include "../src/sectr_helper/sectr_helper.h"
#include "../src/ui/ui.h"
#include <stddef.h>

#define BUG(number, fixed, text) report(number, fixed, text)

int __sanitizer_get_ownership(const volatile void *pointer);

static uint32_t open_bugs;

static void report(int32_t number, bool fixed, const char *text) {
    if (!fixed) ++open_bugs;
    printf("  %-5s #%-2d %s\n", fixed ? "fixed" : "OPEN", number, text);
}

static void bug_packed(void) {
    const bool aligned = offsetof(globals_t, log_path.fd) % _Alignof(FILE *) == 0 && offsetof(err_val_t, std_err_buff) % _Alignof(const char *) == 0;
    BUG(1, aligned, "path_t and err_val_t are __packed, so the pointers in them are misaligned (sectr_path.h, sectr_err.h)");
}

static void bug_no_color(void) {
    globals.no_color = true;
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    ui_ok("x");
    char *out = capture_end(&capture);
    BUG(2, strchr(out, '\033') == NULL, "--no-color / NO_COLOR still print BOLD, RST and GRAY escape codes (color.h)");
    free(out);
}

static void bug_no_config_leak(void) {
    char *config = build_config_path("config.conf");
    globals.config_path.path = config;
    set_no_config_true(NULL, NULL);
    const bool freed = config && !__sanitizer_get_ownership(config);
    BUG(3, freed, "-ncfg leaks the config path, set_no_config_true() sets it to NULL without free() (globals.c)");
    if (!freed) free(config);
}

static void bug_open_drive_type(void) {
    const char *path = test_path("drive");
    write_text(path, "x");
    const fd_t fd = open_drive(path, 7);
    BUG(4, fd == -1, "open_drive() with an unknown open type returns fd 0 (stdin) instead of -1 (disk_data.c)");
    if (fd > 0) close(fd);
    err_reset();
}

static void bug_overwrite_error(void) {
    const char *path = test_path("fakedisk");
    write_text(path, "data");
    fake_add(path, "", "usb", "", "", "", 4);
    fake_open_errno = EBUSY;
    globals.bypass_security_code = true;

    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    disk_overwrite(path);
    free(capture_end(&capture));
    BUG(5, strstr(err_val.err_buff, "in use") != NULL, "disk_overwrite() replaces the precise open error (\"is in use\") with a generic one (overwriter.c)");
    fake_clear();
}

static void bug_log_flush(void) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s", test_path("log.txt"));
    globals.log_path.path = path;
    globals.no_log = false;

    open_log_file();
    sectr_log(logt_info, "flush check");
    char *text = read_text(path);
    BUG(6, text && strstr(text, "flush check"), "log lines stay in a buffer until exit, so they are lost on Ctrl+C or a crash (sectr_logger.c)");
    free(text);

    close_log_file();
    globals.log_path.path = NULL;
    globals.no_log = true;
}

int main(void) {
    test_init();
    printf("Known bugs from the code review (#numbers as in the review)\n");
    bug_packed();
    bug_no_color();
    bug_no_config_leak();
    bug_open_drive_type();
    bug_overwrite_error();
    bug_log_flush();
    test_cleanup();

    if (open_bugs) printf("  %" PRIu32 " still open\n", open_bugs);
    else printf("  all fixed\n");
    return open_bugs ? EXIT_FAILURE : EXIT_SUCCESS;
}
