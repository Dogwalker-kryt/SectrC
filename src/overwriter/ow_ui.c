#include "ow_ui.h"
#include "../defs.h"
#include "../disk/disk.h"
#include "../ui/ui.h"
#include "../security/prompt.h"
#include <sys/param.h>
#include <time.h>

#define PROGRESS_BAR_WIDTH 30
#define ERASE_COL_SIZE 9
#define REDRAW_SECONDS 0.2

static bool redraw_is_due(void) {
    static struct timespec last;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);

    if ((double)(now.tv_sec - last.tv_sec) + (double)(now.tv_nsec - last.tv_nsec) / 1e9 < REDRAW_SECONDS) return false;
    last = now;
    return true;
}

void print_progress(uint64_t done, uint64_t total) {
    if (done > 0 && done < total && !redraw_is_due()) return;

    char done_str[16], total_str[16];
    ui_format_size(done, done_str, sizeof(done_str));
    ui_format_size(total, total_str, sizeof(total_str));

    printf("\r  ");
    ui_progress((double)done / (double)total, PROGRESS_BAR_WIDTH);
    printf("  %s / %s   ", done_str, total_str);
    fflush(stdout);
}

static void print_erase_header(const drive_mt *target, size_t children) {
    char size[16];
    ui_format_size(target->size, size, sizeof(size));

    fputs("\n  ", stdout);
    ui_disk(target->name);

    if (target->parent[0]) {
        if (target->fstype[0]) ui_info("%s", target->fstype);
        if (target->label[0]) printf(" %s\"%s\"%s", GRAY, target->label, RST);
    } else if (target->model[0]) {
        ui_info("%s", target->model);
    }

    if (target->bus[0]) ui_info("%s", ui_bus_label(target->bus));
    ui_info("%s", size);

    if (target->parent[0]) {
        char parent[DEVICE_NAME_SIZE];
        if (device_basename(target->parent, parent, sizeof(parent))) ui_info("partition of %s", parent);
    } else if (children == 0) {
        ui_info("no partitions");
    } else {
        ui_info("%zu partition%s", children, children == 1 ? "" : "s");
    }
    putchar('\n');
}

static void print_erase_line(size_t name_width, const drive_mt *drive) {
    char name[DEVICE_NAME_SIZE], size[16];
    device_basename(drive->name, name, sizeof(name));
    ui_format_size(drive->size, size, sizeof(size));

    fputs("    ", stdout);
    ui_pad(name, name_width);
    printf(" %*s", ERASE_COL_SIZE, size);

    if (drive->fstype[0]) printf("  %s%s%s", GRAY, drive->fstype, RST);
    if (drive->label[0]) printf("  %s\"%s\"%s", GRAY, drive->label, RST);
    putchar('\n');
}

void print_erase_list(const Vec *vec, const drive_mt *target) {
    const drive_mt *drives = vec->data;
    char name[DEVICE_NAME_SIZE];

    size_t children = 0, name_width = 0;
    for (uint32_t i = 0; i < vec->element_count; ++i) {
        if (strcmp(drives[i].parent, target->name) != 0) continue;
        ++children;
        if (device_basename(drives[i].name, name, sizeof(name))) name_width = MAX(name_width, strlen(name));
    }

    print_erase_header(target, children);
    if (children == 0) return;

    putchar('\n');
    for (uint32_t i = 0; i < vec->element_count; ++i) {
        if (strcmp(drives[i].parent, target->name) == 0) print_erase_line(name_width, &drives[i]);
    }
}

bool ow_confirm_erase(const char *device_path, const char *size_str, bool quick) {
    if (quick) printf("\n  %sonly clears the partition table and the filesystems, old files can still be recovered%s\n", YELLOW, RST);
    if (quick) return prompt_confirm("%s%s!%s quick erase %s%s%s %s(%s)%s?", BOLD, YELLOW, RST, BOLD, device_path, RST, GRAY, size_str, RST);
    return prompt_confirm("%s%s!%s erase %s%sall data%s on %s%s%s %s(%s)%s?", BOLD, YELLOW, RST, BOLD, RED, RST, BOLD, device_path, RST, GRAY, size_str, RST);
}

void ow_print_cancelled(void) {
    printf("  %scancelled, nothing was changed%s\n\n", GRAY, RST);
}

void ow_print_done(const char *device_path, const char *size_str, const char *method) {
    putchar('\n');
    ui_ok("%s%s%s erased  %s%s, %s%s", BOLD, device_path, RST, GRAY, size_str, method, RST);
    putchar('\n');
}
