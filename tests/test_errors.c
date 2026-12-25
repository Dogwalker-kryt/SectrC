#include "test.h"
#include "../src/disk/disk.h"

static void test_error_slot(void) {
    err_reset();
    ERR(ERRC_DeviceBusy, NULL, "%s is busy (%d)", "sdb", 3); const int32_t line = __LINE__;

    CHECK(err_val.errc == ERRC_DeviceBusy, "code is stored");
    CHECK(strcmp(err_val.std_err_buff, "Device busy") == 0, "a NULL title uses the message of the code");
    CHECK(strcmp(err_val.err_buff, "sdb is busy (3)") == 0, "message is formatted");
    CHECK(err_val.line == line && strcmp(err_val.func, "test_error_slot") == 0 && strstr(err_val.file, "test_errors.c"), "location is stored");

    ERR(ERRC_IOError, "Custom title", "x");
    CHECK(strcmp(err_val.std_err_buff, "Custom title") == 0, "a title replaces the message of the code");

    char long_text[2 * ERR_BUFF_SIZE];
    memset(long_text, 'a', sizeof(long_text) - 1);
    long_text[sizeof(long_text) - 1] = '\0';
    ERR(ERRC_IOError, NULL, "%s", long_text);
    CHECK(strlen(err_val.err_buff) == ERR_BUFF_SIZE - 1, "long messages are cut to the buffer");
    err_reset();
}

static void test_error_messages(void) {
    static const enum ErrorCode codes[] = {
        ERRC_PermissionDenied, ERRC_DeviceNotFound, ERRC_IOError, ERRC_InvalidDevice, ERRC_DeviceBusy, ERRC_InvalidInput, ERRC_OutOfRange,
        ERRC_ProcessFailure, ERRC_FileNotFound, ERRC_CorruptedData, ERRC_DataUnavailable, ERRC_NoInput, ERRC_FailedInput, ERRC_AllocationFault, ERRC_MissingData,
    };
    bool all_named = true;
    for (size_t i = 0; i < ARRAY_COUNT(codes); ++i) all_named = all_named && errorMessage(codes[i]) && strcmp(errorMessage(codes[i]), "Unknown Error") != 0;
    CHECK(all_named, "every common code has its own message");
    CHECK(errorMessage(ERRC_ZERO) == NULL, "no error has no message");
    CHECK(strcmp(errorMessage(999), "Unknown Error") == 0, "unknown code");
}

static void test_print_error(void) {
    capture_t capture;

    ERR(ERRC_DeviceNotFound, NULL, "No disk named '%s'", "sdz");
    capture_start(&capture, STDERR_FILENO);
    CHECK(PERR() == 1, "PERR returns 1");
    char *out = capture_end(&capture);
    CHECK(strstr(out, "Error") && strstr(out, "Device not found") && strstr(out, "No disk named 'sdz'") && strstr(out, "test_errors.c:"), "error box: '%s'", out);
    CHECK(!strstr(out, "--help"), "no help hint for this code");
    CHECK(err_val.errc == ERRC_ZERO && err_val.err_buff[0] == '\0', "the slot is reset after printing");
    free(out);

    ERR(ERRC_InvalidInput, NULL, "Unknown option: '%s'", "-q");
    capture_start(&capture, STDERR_FILENO);
    PERR();
    out = capture_end(&capture);
    CHECK(strstr(out, "--help"), "invalid input points to --help");
    free(out);

    capture_start(&capture, STDERR_FILENO);
    PERR();
    out = capture_end(&capture);
    CHECK(out[0] == '\0', "nothing is printed without an error");
    free(out);
}

static char *view(size_t lines) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    const bool ok = view_logs(lines);
    char *out = capture_end(&capture);
    CHECK(ok, "view_logs(%zu) succeeds", lines);
    return out;
}

static void test_log(void) {
    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s", test_path("log.txt"));
    globals.log_path.path = log_path;
    globals.no_log = false;

    CHECK(open_log_file(), "log file opens");
    LOG_INFO("first entry");
    LOG_ERR("second entry");
    close_log_file();
    CHECK(globals.log_path.fd == NULL, "close resets the file pointer");

    char *text = read_text(log_path);
    CHECK(text && strstr(text, " [INFO] first entry\n") && strstr(text, " [ERROR] second entry\n"), "entries are written: '%s'", text ? text : "");
    CHECK(text && text[2] == '-' && text[5] == '-' && text[10] == ' ' && text[13] == ':', "lines start with a dd-mm-yyyy hh:mm:ss time");
    free(text);

    CHECK(open_log_file(), "log file opens again");
    char *out = view(0);
    CHECK(strstr(out, "2 of 2 lines") && strstr(out, "first entry") && strstr(out, "second entry"), "all lines: '%s'", out);
    free(out);

    out = view(1);
    CHECK(strstr(out, "1 of 2 lines") && !strstr(out, "first entry") && strstr(out, "second entry"), "only the last line: '%s'", out);
    free(out);

    capture_t capture;
    ERR(ERRC_IOError, NULL, "disk exploded");
    capture_start(&capture, STDERR_FILENO);
    PERR();
    free(capture_end(&capture));

    capture_start(&capture, STDOUT_FILENO);
    CHECK(clear_logs(NULL, NULL), "clear_logs succeeds");
    free(capture_end(&capture));
    CHECK(file_size(log_path) == 0, "the log file is empty after clearing");

    out = view(0);
    CHECK(strstr(out, "The log is empty"), "empty log: '%s'", out);
    free(out);

    ERR(ERRC_IOError, NULL, "logged after clearing");
    capture_start(&capture, STDERR_FILENO);
    PERR();
    free(capture_end(&capture));
    close_log_file();

    text = read_text(log_path);
    CHECK(text && strstr(text, "[ERROR] I/O Error") && strstr(text, "logged after clearing"), "PERR writes the error to the log: '%s'", text ? text : "");
    free(text);

    CHECK(!view_logs(0) && err_is(ERRC_DataUnavailable, "logging is turned off"), "view without an open log");
    CHECK(!clear_logs(NULL, NULL) && err_is(ERRC_DataUnavailable, "logging is turned off"), "clear without an open log");

    fake_root = false;
    CHECK(!view_logs(0) && err_is(ERRC_PermissionDenied, "requires root"), "viewing the log needs root");
    CHECK(!clear_logs(NULL, NULL) && err_is(ERRC_PermissionDenied, "requires root"), "clearing the log needs root");
    fake_root = true;

    globals.stand_alone = true;
    CHECK(open_log_file() && !view_logs(0) && err_is(ERRC_DataUnavailable, "logging is turned off"), "--stand-alone turns off the open log too");
    close_log_file();
    globals.stand_alone = false;

    char *built = build_log_path("log.txt");
    CHECK(built && strcmp(built, LOG_DIR "/log.txt") == 0, "log path: '%s'", built);
    free(built);

    capture_start(&capture, STDERR_FILENO);
    globals.log_path.path = NULL;
    const bool no_path = open_log_file();
    globals.log_path.path = (char *)"/nonexistent-sectrc-dir/log.txt";
    const bool bad_path = open_log_file();
    free(capture_end(&capture));
    CHECK(!no_path && !bad_path, "open fails without a path or with a missing folder");

    globals.log_path.path = NULL;
    globals.no_log = true;
}

int main(void) {
    test_init();
    test_error_slot();
    test_error_messages();
    test_print_error();
    test_log();
    return test_done("errors+log");
}
