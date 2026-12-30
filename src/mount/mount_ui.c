#include "mount_ui.h"
#include "../ui/ui.h"

void print_mounted(const drive_mt *drive, const char *mountpoint, bool read_only, bool created) {
    char label[sizeof(drive->label) + 4] = "";
    if (drive->label[0]) snprintf(label, sizeof(label), " \"%s\"", drive->label);

    putchar('\n');
    ui_ok("%s%s%s mounted at %s%s%s  %s%s%s · %s%s", BOLD, drive->name, RST, BOLD, mountpoint, RST, GRAY, drive->fstype, label, ui_size(drive->size).text, RST);
    if (read_only) ui_detail("", "%s%s!%s mounted read-only, the drive is write-protected", BOLD, YELLOW, RST);
    if (created) ui_detail(GRAY, "created %s", mountpoint);
    ui_detail(GRAY, "unmount with%s %s -umnt %s", RST, ui_program_name, mountpoint);
    putchar('\n');
}
