#include "test.h"
#include "../src/ui/ui.h"
#include "../src/ui/ui_drive.h"
#include "../src/ui/ui_progress.h"

static void check_size(uint64_t bytes, const char *expected) {
    const ui_text_t size = ui_size(bytes);
    CHECK(strcmp(size.text, expected) == 0, "%" PRIu64 " bytes gave '%s', expected '%s'", bytes, size.text, expected);
}

static void check_duration(double seconds, const char *expected) {
    const ui_text_t duration = ui_duration(seconds);
    CHECK(strcmp(duration.text, expected) == 0, "%.1f s gave '%s', expected '%s'", seconds, duration.text, expected);
}

static void test_texts(void) {
    check_size(0, "0 B");
    check_size(1023, "1023 B");
    check_size(1024, "1.00 KiB");
    check_size(1536, "1.50 KiB");
    check_size(10 * 1024, "10.0 KiB");
    check_size(100 * 1024, "100 KiB");
    check_size(512 * TEST_MIB, "512 MiB");
    check_size(2000398934016ULL, "1.82 TiB");
    check_size(UINT64_MAX, "16384 PiB");

    check_duration(0.4, "0s");
    check_duration(59.4, "59s");
    check_duration(125, "2m 05s");
    check_duration(4200, "1h 10m");

    CHECK(strcmp(ui_rate(300 * TEST_MIB, 2.0).text, "150 MiB/s") == 0, "rate");
    CHECK(strcmp(ui_rate(300 * TEST_MIB, 0.0).text, "300 MiB/s") == 0, "a rate without time doesn't divide by zero");
    CHECK(strcmp(ui_rate(UINT64_MAX, 0.0).text, "16384 PiB/s") == 0, "the longest rate fits");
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

}

/**
 * @brief Draws one step of a bar that has been running for @p seconds.
 */
static char *progress_at(uint64_t done, uint64_t total, double seconds) {
    capture_t capture;
    ui_progress_t bar;
    capture_start(&capture, STDOUT_FILENO);
    ui_progress_start(&bar, total);
    free(capture_end(&capture));

    bar.start -= seconds;
    bar.last -= seconds;
    capture_start(&capture, STDOUT_FILENO);
    ui_progress_set(&bar, done);
    return drop_bold(capture_end(&capture));
}

static void test_progress(void) {
    char *out = progress_at(426 * TEST_MIB, 1000 * TEST_MIB, 2.0);
    CHECK(count_of(out, "━") == 10 && count_of(out, "─") == 14 && strstr(out, " 42%"), "progress line: '%s'", out);
    CHECK(strstr(out, "426 MiB / 1000 MiB · 213 MiB/s · 3s left"), "speed and time left: '%s'", out);
    free(out);

    out = progress_at(3000, 1000, 2.0);
    CHECK(count_of(out, "━") == 24 && strstr(out, "100%") && strstr(out, "1000 B / 1000 B") && !strstr(out, "left"), "more than everything is 100%%: '%s'", out);
    free(out);

    out = progress_at(500, 1000, 0.5);
    CHECK(strstr(out, "50%") && !strstr(out, "/s"), "no speed in the first second: '%s'", out);
    free(out);

    capture_t capture;
    ui_progress_t bar;
    capture_start(&capture, STDOUT_FILENO);
    ui_progress_start(&bar, 1000);
    for (uint64_t i = 1; i < 1000; ++i) ui_progress_set(&bar, i);
    ui_progress_stop(&bar, false);
    out = capture_end(&capture);
    CHECK(count_of(out, "\r") < 5 && !strstr(out, "100%") && out[strlen(out) - 1] == '\n', "999 fast steps don't draw 999 times, a failed run stays below 100%%");
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_progress_start(&bar, 1000);
    ui_progress_stop(&bar, true);
    out = capture_end(&capture);
    CHECK(count_of(out, "\r") == 2 && strstr(out, "100%"), "a good run ends at 100%%: '%s'", out);
    free(out);
    CHECK(ui_progress_seconds(&bar) >= 0.0 && ui_progress_seconds(&bar) < 5.0, "the clock runs from the start");
}

static void test_drive(void) {
    fake_add("/dev/sda", "", "usb", "", "", "", 32 * TEST_GIB);
    fake_add("/dev/sda1", "/dev/sda", "usb", "vfat", "EFI", "", 512 * TEST_MIB);
    fake_add("/dev/sda10", "/dev/sda", "usb", "", "", "", 31 * TEST_GIB);
    fake_add("/dev/sdb", "", "", "", "", "", TEST_GIB);
    const drive_mt *d = fake_vec.data;
    capture_t capture;

    capture_start(&capture, STDOUT_FILENO);
    const size_t parts = ui_drive(&fake_vec, &d[0], d[0].size);
    ui_drive(&fake_vec, &d[1], d[1].size);
    const size_t none = ui_drive(&fake_vec, &d[3], d[3].size);
    char *out = drop_bold(capture_end(&capture));
    CHECK(parts == 2 && none == 0, "counts the partitions");
    CHECK(strcmp(out, "/dev/sda · Test Disk · USB · 32.0 GiB · 2 partitions\n/dev/sda1 · vfat \"EFI\" · USB · 512 MiB · partition of sda\n/dev/sdb · Test Disk · 1.00 GiB · no partitions\n") == 0, "disk, partition, empty disk: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_drive_parts(&fake_vec, &d[0], 2);
    ui_drive_parts(&fake_vec, &d[3], 2);
    out = drop_bold(capture_end(&capture));
    CHECK(strcmp(out, "  sda1    512 MiB  vfat  \"EFI\"\n  sda10  31.0 GiB\n") == 0, "names of different length line up: '%s'", out);
    free(out);

    capture_start(&capture, STDOUT_FILENO);
    ui_drive_side("to", "", "gets overwritten", &fake_vec, &d[0], d[0].size);
    out = drop_bold(capture_end(&capture));
    CHECK(strncmp(out, "    to    /dev/sda", 18) == 0 && strstr(out, "\n          gets overwritten\n            sda1 "), "one side of a plan: '%s'", out);
    free(out);
    fake_clear();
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
    ui_warn("x");
    ui_fail("x");
    ui_note(YELLOW, "x");
    ui_title("x");
    ui_section("x");
    ui_disk("sda");
    ui_info("%s", "USB");
    ui_bar(0.95, 10);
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
    ui_warn("w%d", 1);
    ui_fail("f%d", 2);
    ui_note("", "n%d", 3);
    ui_detail("", "d%d", 4);
    ui_key("key", 5);
    ui_field("k", 3, "v%d", 5);
    ui_branch(false);
    ui_branch(true);
    out = drop_bold(capture_end(&capture));
    CHECK(strcmp(out, "  ! w1\n  ✘ f2\n  n3\n    d4\n    key       k   v5\n    ├─     └─ ") == 0, "lines and their indents: '%s'", out);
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
    test_texts();
    test_tilde_path();
    test_bus_label();
    test_pad();
    test_bars();
    test_progress();
    test_drive();
    test_colors();
    test_text();
    return test_done("ui");
}
