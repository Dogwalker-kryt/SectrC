#include "speed_ui.h"
#include "../disk/disk.h"
#include "../globals.h"
#include "../security/prompt.h"
#include "../ui/ui.h"
#include "../ui/ui_drive.h"

#define KEY_WIDTH 6

void speed_print_header(const char *disk_name) {
    Vec vec;
    const bool has_vec = vec_init(&vec, 8, sizeof(drive_mt));
    const drive_mt *disk = has_vec && get_physical_disk_info(&vec) ? find_drive(&vec, disk_name) : NULL;

    fputs("\n  ", stdout);
    ui_disk(disk ? disk->name : disk_name);
    if (disk) ui_drive_info(disk, disk->size);
    fputs("\n\n", stdout);
    fflush(stdout);

    if (has_vec) vec_free(&vec);
}

bool speed_confirm_write(const char *disk_name) {
    if (globals.bypass_security_code) return true;

    if (!isatty(STDIN_FILENO)) {
        ui_note(GRAY, "no terminal to ask on, only the read speed is measured");
        return false;
    }

    ui_note(GRAY, "the write test reads up to 256 MiB and writes the same data back, don't unplug the disk");
    return prompt_confirm("also test writing on %s%s%s?", BOLD, disk_name, RST);
}

void speed_print_running(const char *name) {
    ui_note(GRAY, "%s test, this takes a few seconds…", name);
}

static void print_speed(const char *name, double speed) {
    if (speed < 0) ui_field(name, KEY_WIDTH, "%snot measured%s", GRAY, RST);
    else ui_field(name, KEY_WIDTH, "%s%8.2f%s MiB/s", BOLD, speed, RST);
}

void speed_print_result(double read, double write) {
    putchar('\n');
    print_speed("read", read);
    print_speed("write", write);
    putchar('\n');
}
