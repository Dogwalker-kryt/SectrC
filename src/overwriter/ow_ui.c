#include "ow_ui.h"
#include "../ui/ui.h"
#include "../ui/ui_drive.h"
#include "../security/prompt.h"

#define PART_INDENT 4

void print_erase_list(const Vec *vec, const drive_mt *target) {
    fputs("\n  ", stdout);
    if (ui_drive(vec, target, target->size) == 0) return;

    putchar('\n');
    ui_drive_parts(vec, target, PART_INDENT);
}

bool ow_confirm_erase(const char *device_path, uint64_t size, bool quick) {
    if (quick) {
        putchar('\n');
        ui_note(YELLOW, "only clears the partition table and the filesystems, old files can still be recovered");
        return prompt_confirm("quick erase %s%s%s %s(%s)%s?", BOLD, device_path, RST, GRAY, ui_size(size).text, RST);
    }
    return prompt_confirm("erase %s%sall data%s on %s%s%s %s(%s)%s?", BOLD, RED, RST, BOLD, device_path, RST, GRAY, ui_size(size).text, RST);
}

void ow_print_done(const char *device_path, uint64_t size, const char *method) {
    putchar('\n');
    ui_ok("%s%s%s erased  %s%s, %s%s", BOLD, device_path, RST, GRAY, ui_size(size).text, method, RST);
    putchar('\n');
}
