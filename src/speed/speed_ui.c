#include "speed_ui.h"
#include "../disk/disk.h"
#include "../globals.h"
#include "../security/prompt.h"
#include "../ui/ui.h"

#define SIZE_STR_SIZE 16

void speed_print_header(const char *disk_name) {
    Vec vec;
    const bool has_vec = vec_init(&vec, 8, sizeof(drive_mt));
    const drive_mt *disk = has_vec && get_physical_disk_info(&vec) ? find_drive(&vec, disk_name) : NULL;

    fputs("\n  ", stdout);
    ui_disk(disk ? disk->name : disk_name);

    if (disk) {
        char size[SIZE_STR_SIZE];
        ui_format_size(disk->size, size, sizeof(size));

        if (disk->model[0]) ui_info("%s", disk->model);
        if (disk->bus[0]) ui_info("%s", ui_bus_label(disk->bus));
        ui_info("%s", size);
    }
    fputs("\n\n", stdout);
    fflush(stdout);

    if (has_vec) vec_free(&vec);
}

bool speed_confirm_write(const char *disk_name) {
    if (globals.bypass_security_code) return true;

    if (!isatty(STDIN_FILENO)) {
        printf("  %sno terminal to ask on, only the read speed is measured%s\n", GRAY, RST);
        return false;
    }

    printf("  %sthe write test reads up to 256 MiB and writes the same data back, don't unplug the disk%s\n", GRAY, RST);
    fflush(stdout);
    return prompt_confirm("%s%s!%s also test writing on %s%s%s?", BOLD, YELLOW, RST, BOLD, disk_name, RST);
}

void speed_print_running(const char *name) {
    printf("  %s%s test, this takes a few seconds…%s\n", GRAY, name, RST);
    fflush(stdout);
}

static void print_speed(const char *name, double speed) {
    printf("    %s%-5s%s  ", GRAY, name, RST);
    if (speed < 0) printf("%snot measured%s\n", GRAY, RST);
    else printf("%s%8.2f%s MiB/s\n", BOLD, speed, RST);
}

void speed_print_result(double read, double write) {
    putchar('\n');
    print_speed("read", read);
    print_speed("write", write);
    putchar('\n');
}
