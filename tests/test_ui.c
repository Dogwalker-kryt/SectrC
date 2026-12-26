#include "test.h"
#include "../src/ui/ui.h"

static void check_size(uint64_t bytes, const char *expected) {
    char text[16];
    ui_format_size(bytes, text, sizeof(text));
    CHECK(strcmp(text, expected) == 0, "%" PRIu64 " bytes gave '%s', expected '%s'", bytes, text, expected);
}

static void test_format_size(void) {
    check_size(0, "0 B");
    check_size(1023, "1023 B");
    check_size(1024, "1.00 KiB");
    check_size(1536, "1.50 KiB");
    check_size(10 * 1024, "10.0 KiB");
    check_size(100 * 1024, "100 KiB");
    check_size(512 * TEST_MIB, "512 MiB");
    check_size(2000398934016ULL, "1.82 TiB");
    check_size(UINT64_MAX, "16384 PiB");
}

static void check_tilde(const char *home, const char *path, const char *expected) {
    char text[64];
    setenv("HOME", home, 1);
    ui_tilde_path(path, text, sizeof(text));
    CHECK(strcmp(text, expected) == 0, "HOME=%s, '%s' gave '%s', expected '%s'", home, path, text, expected);
}

static void test_tilde_path(void) {
    char saved[PATH_MAX];
    snprintf(saved, sizeof(saved), "%s", getenv("HOME") ? getenv("HOME") : "/");

    check_tilde("/home/test", "/home/test/.local/log.txt", "~/.local/log.txt");
    check_tilde("/home/test", "/home/test", "~");
    check_tilde("/home/test", "/home/tester/log.txt", "/home/tester/log.txt");
    check_tilde("/home/test", "/etc/fstab", "/etc/fstab");
    check_tilde("/", "/etc/fstab", "/etc/fstab");

    setenv("HOME", saved, 1);
}

static void test_bus_label(void) {
    CHECK(strcmp(ui_bus_label("nvme"), "NVMe") == 0, "nvme");
    CHECK(strcmp(ui_bus_label("ata"), "SATA") == 0, "ata");
    CHECK(strcmp(ui_bus_label("usb"), "USB") == 0, "usb");
    CHECK(strcmp(ui_bus_label("scsi"), "SCSI") == 0, "scsi");
    CHECK(strcmp(ui_bus_label("virtio"), "virtio") == 0, "unknown bus is passed through");
}

static void check_pad(const char *text, size_t width, const char *expected) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    ui_pad(text, width);
    char *out = capture_end(&capture);
    CHECK(strcmp(out, expected) == 0, "ui_pad('%s', %zu) gave '%s', expected '%s'", text, width, out, expected);
    free(out);
}

static void test_pad(void) {
    check_pad("abc", 6, "abc   ");
    check_pad("abcde", 5, "abcde");
    check_pad("abcdefgh", 5, "abcd…");
    check_pad("äöü", 4, "äöü ");
    check_pad("x", 0, "");
}

static void test_bars(void) {
    capture_t capture;

    capture_start(&capture, STDOUT_FILENO);
    ui_bar(0.5, 10);
    char *out = capture_end(&capture);
    CHECK(count_of(out, "█") == 5 && count_of(out, "░") == 5 && strstr(out, " 50%"), "half full bar: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_bar(1.7, 4);
    out = capture_end(&capture);
    CHECK(count_of(out, "█") == 4 && strstr(out, "100%"), "bar is clamped to 100%%: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_bar(-0.3, 4);
    out = capture_end(&capture);
    CHECK(count_of(out, "█") == 0 && count_of(out, "░") == 4 && strstr(out, "  0%"), "bar is clamped to 0%%: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_progress(0.426, 24);
    out = capture_end(&capture);
    CHECK(count_of(out, "━") == 10 && count_of(out, "─") == 14 && strstr(out, " 42%"), "progress line: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_progress(2.0, 8);
    out = capture_end(&capture);
    CHECK(count_of(out, "━") == 8 && strstr(out, "100%"), "progress is clamped to 100%%: '%s'", out);
    free(out);
}

static void check_bar_color(double fraction, bool yellow, bool red) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    ui_bar(fraction, 10);
    char *out = capture_end(&capture);
    CHECK((strstr(out, "\033[33m") != NULL) == yellow && (strstr(out, "\033[31m") != NULL) == red, "bar color at %.0f%%: '%s'", fraction * 100.0, out);
    free(out);
}

static void test_colors(void) {
    const bool no_color = globals.no_color;

    globals.no_color = false;
    check_bar_color(0.79, false, false);
    check_bar_color(0.80, true, false);
    check_bar_color(0.89, true, false);
    check_bar_color(0.90, false, true);

    globals.no_color = true;
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    ui_banner();
    ui_ok("x");
    ui_section("x");
    ui_disk("sda");
    ui_info("%s", "USB");
    ui_bar(0.95, 10);
    ui_progress(0.5, 10);
    char *out = drop_bold(capture_end(&capture));
    CHECK(strchr(out, '\033') == NULL && strstr(out, "sda · USB"), "only bold and reset without color: '%s'", out);
    free(out);

    globals.no_color = no_color;
}

static void test_text(void) {
    capture_t capture;

    capture_start(&capture, STDOUT_FILENO);
    ui_ok("copied %d disks", 2);
    char *out = capture_end(&capture);
    CHECK(strstr(out, "✔") && strstr(out, "copied 2 disks\n"), "ui_ok: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_section("OPTIONS");
    out = capture_end(&capture);
    CHECK(out[0] == '\n' && strstr(out, "OPTIONS") && out[strlen(out) - 1] == '\n', "ui_section: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_banner();
    out = capture_end(&capture);
    CHECK(count_of(out, "\n") == 4, "banner has 3 lines after a blank one");
    free(out);
}

int main(void) {
    test_init();
    test_format_size();
    test_tilde_path();
    test_bus_label();
    test_pad();
    test_bars();
    test_colors();
    test_text();
    return test_done("ui");
}
