#include "test.h"
#include "../src/config/sectr_config.h"

static void check_line(const char *line, const char *key, const char *value) {
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%s", line);
    char *parsed_key = NULL, *parsed_value = NULL;
    const bool ok = config_parse_line(buffer, &parsed_key, &parsed_value);

    if (!key) {
        CHECK(!ok, "'%s' should be skipped", line);
        return;
    }
    CHECK(ok && strcmp(parsed_key, key) == 0 && strcmp(parsed_value, value) == 0, "'%s' should give %s = %s", line, key, value);
}

static void test_parse_line(void) {
    check_line("no_color=true", "no_color", "true");
    check_line("  no_log =  false  \n", "no_log", "false");
    check_line("no_color=1\r\n", "no_color", "1");
    check_line("# no_color=true", NULL, NULL);
    check_line("", NULL, NULL);
    check_line("   \n", NULL, NULL);
    check_line("no_color", NULL, NULL);
    check_line("=true", NULL, NULL);
    check_line("no_color=", NULL, NULL);
    check_line("unknown_key=true", NULL, NULL);
}

static void test_apply(void) {
    const globals_t saved = globals;

    globals.no_color = false;
    CHECK(config_apply("no_color", "true") && globals.no_color, "true");
    CHECK(config_apply("no_color", "0") && !globals.no_color, "0");
    CHECK(config_apply("no_color", "1") && globals.no_color, "1");
    CHECK(config_apply("no_color", "false") && !globals.no_color, "false");
    CHECK(!config_apply("no_color", "yes") && !globals.no_color, "an invalid value changes nothing");
    CHECK(!config_apply("unknown", "true"), "unknown key");

    globals.no_log = true;
    CHECK(config_apply("no_log", "false") && !globals.no_log, "no_log");

    globals = saved;
}

static bool load(const char *text) {
    const char *path = test_path("config.conf");
    if (text) write_text(path, text);
    globals.config_path.path = (char *)path;

    capture_t capture;
    capture_start(&capture, STDERR_FILENO);
    const bool ok = config_load();
    free(capture_end(&capture));
    return ok;
}

static void test_load(void) {
    const globals_t saved = globals;

    globals.no_color = false;
    globals.no_log = false;
    CHECK(load("no_color=true\nno_log=true\n") && globals.no_color && globals.no_log, "both keys are applied");
    CHECK(globals.config_path.fd == NULL, "the file is closed again");

    globals.no_color = false;
    CHECK(load("# my config\n\nunknown=1\n  no_color = 1  \n") && globals.no_color, "comments, blank lines and unknown keys are skipped");

    globals.no_color = false;
    CHECK(!load("# nothing set\n") && !globals.no_color, "a file without settings reports false");

    globals.config_path.path = (char *)test_path("missing.conf");
    capture_t capture;
    capture_start(&capture, STDERR_FILENO);
    const bool missing = config_load();
    free(capture_end(&capture));
    CHECK(!missing, "a missing file reports false");

    globals = saved;
}

int main(void) {
    test_init();
    test_parse_line();
    test_apply();
    test_load();
    return test_done("config");
}
