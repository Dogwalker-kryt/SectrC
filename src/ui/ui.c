#include "ui.h"
#include <inttypes.h>

const char *ui_program_name = "sectrc";

#define BANNER_LINES 3

static const char *const banner_lines[BANNER_LINES] = {
    "┏━┓┏━╸┏━╸╺┳╸┏━┓┏━╸",
    "┗━┓┣╸ ┃   ┃ ┣┳┛┃  ",
    "┗━┛┗━╸┗━╸ ╹ ╹┗╸┗━╸",
};

/* cyan -> grayish cyan -> gray */
static const char *const banner_colors[BANNER_LINES] = {
    "\033[1;38;5;80m", "\033[1;38;5;109m", "\033[1;38;5;245m",
};

ui_text_t ui_size(uint64_t bytes) {
    static const char *const units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    double value = (double)bytes;
    size_t unit = 0;
    ui_text_t size;

    while (value >= 1024.0 && unit < ARRAY_COUNT(units) - 1) {
        value /= 1024.0;
        ++unit;
    }

    const int32_t precision = unit == 0 || value >= 100.0 ? 0 : value >= 10.0 ? 1 : 2;
    snprintf(size.text, sizeof(size.text), "%.*f %s", precision, value, units[unit]);
    return size;
}

ui_text_t ui_rate(uint64_t bytes, double seconds) {
    ui_text_t rate = ui_size(seconds > 0.0 ? (uint64_t)((double)bytes / seconds) : bytes);
    strcat(rate.text, "/s");
    return rate;
}

ui_text_t ui_duration(double seconds) {
    const uint64_t total = (uint64_t)(seconds + 0.5);
    ui_text_t duration;

    if (total < 60) snprintf(duration.text, sizeof(duration.text), "%" PRIu64 "s", total);
    else if (total < 3600) snprintf(duration.text, sizeof(duration.text), "%" PRIu64 "m %02" PRIu64 "s", total / 60, total % 60);
    else snprintf(duration.text, sizeof(duration.text), "%" PRIu64 "h %02" PRIu64 "m", total / 3600, total / 60 % 60);
    return duration;
}

void ui_tilde_path(const char *path, char *buf, size_t buf_size) {
    const char *home = getenv("HOME");
    size_t home_len = home ? strlen(home) : 0;

    if (home_len > 1 && strncmp(path, home, home_len) == 0 && (path[home_len] == '/' || path[home_len] == '\0')) snprintf(buf, buf_size, "~%s", path + home_len);
    else snprintf(buf, buf_size, "%s", path);
}

const char *ui_bus_label(const char *bus) {
    if (strcmp(bus, "nvme") == 0) return "NVMe";
    if (strcmp(bus, "ata") == 0) return "SATA";
    if (strcmp(bus, "usb") == 0) return "USB";
    if (strcmp(bus, "scsi") == 0) return "SCSI";
    return bus;
}


void ui_banner(void) {
    putchar('\n');
    for (size_t i = 0; i < BANNER_LINES; ++i) printf("  %s%s%s\n", sectr_color(banner_colors[i]), banner_lines[i], RST);
}

void ui_title(const char *title) {
    printf("\n  %s%s%s  ", BOLD, title, RST);
}

void ui_section(const char *title) {
    printf("\n  %s%s%s\n", BOLD, title, RST);
}

void ui_disk(const char *name) {
    printf("%s%s%s%s", BOLD, CYAN, name, RST);
}

void ui_info(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    printf(" %s·%s ", GRAY, RST);
    vprintf(fmt, args);
    va_end(args);
}


static void print_marked(const char *color, const char *mark, const char *fmt, va_list args) {
    printf("  %s%s%s%s ", BOLD, color, mark, RST);
    vprintf(fmt, args);
    putchar('\n');
}

void ui_ok(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    print_marked(GREEN, "✔", fmt, args);
    va_end(args);
}

void ui_warn(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    print_marked(YELLOW, "!", fmt, args);
    va_end(args);
}

void ui_fail(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    print_marked(RED, "✘", fmt, args);
    va_end(args);
}

static void print_colored(const char *indent, const char *color, const char *fmt, va_list args) {
    printf("%s%s", indent, color);
    vprintf(fmt, args);
    printf("%s\n", RST);
    fflush(stdout);
}

void ui_note(const char *color, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    print_colored("  ", color, fmt, args);
    va_end(args);
}

void ui_detail(const char *color, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    print_colored("    ", color, fmt, args);
    va_end(args);
}

void ui_cancelled(void) {
    ui_note(GRAY, "cancelled, nothing was changed");
    putchar('\n');
}


void ui_key(const char *key, size_t width) {
    printf("    %s%-*s%s ", GRAY, (int32_t)width, key, RST);
}

void ui_field(const char *key, size_t width, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ui_key(key, width);
    vprintf(fmt, args);
    putchar('\n');
    va_end(args);
}

void ui_branch(bool last) {
    printf("    %s%s%s ", GRAY, last ? "└─" : "├─", RST);
}

static bool is_utf8_start(char c) {
    return ((unsigned char)c & 0xC0) != 0x80;
}

static size_t utf8_columns(const char *text) {
    size_t columns = 0;
    for (; *text; ++text) columns += is_utf8_start(*text);
    return columns;
}

void ui_pad(const char *text, size_t width) {
    if (width == 0) return;

    size_t columns = utf8_columns(text);
    if (columns <= width) {
        printf("%s%*s", text, (int)(width - columns), "");
        return;
    }

    size_t shown = 0;
    for (const char *p = text; *p; ++p) {
        if (is_utf8_start(*p) && shown++ == width - 1) break;
        putchar(*p);
    }
    fputs("…", stdout);
}

void ui_bar(double fraction, size_t width) {
    if (fraction < 0.0) fraction = 0.0;
    if (fraction > 1.0) fraction = 1.0;

    size_t filled = (size_t)(fraction * (double)width + 0.5);
    const char *color = fraction < 0.80 ? "" : fraction < 0.90 ? YELLOW : RED;

    fputs(color, stdout);
    for (size_t i = 0; i < filled; ++i) fputs("█", stdout);
    fputs(GRAY, stdout);
    for (size_t i = filled; i < width; ++i) fputs("░", stdout);
    printf("%s %s%s%3.0f%%%s", RST, fraction < 0.90 ? "" : BOLD, color, fraction * 100.0, RST);
}
