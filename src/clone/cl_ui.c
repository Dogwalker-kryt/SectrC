#include "cl_ui.h"
#include "../ui/ui.h"
#include "../ui/ui_drive.h"
#include "../security/prompt.h"

#define NOTE_SIZE 128
#define LABEL_WIDTH 5

void cl_print_plan(const Vec *vec, const drive_mt *src, const drive_mt *dest, uint64_t src_size, uint64_t dest_size) {
    char src_name[DEVICE_NAME_SIZE], dest_name[DEVICE_NAME_SIZE], dest_note[NOTE_SIZE];
    device_basename(src->name, src_name, sizeof(src_name));
    device_basename(dest->name, dest_name, sizeof(dest_name));
    snprintf(dest_note, sizeof(dest_note), "becomes a copy of %s, its old data is replaced", src_name);

    ui_title("Clone");
    printf("%s%s → %s%s\n\n", GRAY, src_name, dest_name, RST);
    ui_drive_side("from", GRAY, "only read, nothing on it changes", vec, src, src_size);
    putchar('\n');
    ui_drive_side("to", YELLOW, dest_note, vec, dest, dest_size);

    if (dest_size > src_size) {
        putchar('\n');
        ui_detail(GRAY, "%s is bigger, its last %s stay as they are", dest_name, ui_size(dest_size - src_size).text);
    }
}

void cl_print_plan_file(const Vec *vec, const drive_mt *src, const char *path, uint64_t src_size, uint64_t free_space) {
    char src_name[DEVICE_NAME_SIZE], short_path[PATH_MAX];
    device_basename(src->name, src_name, sizeof(src_name));
    ui_tilde_path(path, short_path, sizeof(short_path));

    ui_title("Clone");
    printf("%s%s → %s%s\n\n", GRAY, src_name, short_path, RST);
    ui_drive_side("from", GRAY, "only read, nothing on it changes", vec, src, src_size);
    putchar('\n');
    ui_key("to", LABEL_WIDTH);
    ui_disk(short_path);
    ui_info("new file");
    ui_info("%s", ui_size(src_size).text);
    printf("\n          %snothing gets overwritten, %s are free there%s\n", GRAY, ui_size(free_space).text, RST);
}

bool cl_confirm_clone(const char *src_path, const char *dest_path, uint64_t dest_size) {
    return prompt_confirm("copy %s%s%s to %s%s%s %s(%s)%s?", BOLD, src_path, RST, BOLD, dest_path, RST, GRAY, ui_size(dest_size).text, RST);
}

static void print_done_line(const char *src_path, const char *dest_path, uint64_t size, double seconds) {
    putchar('\n');
    ui_ok("%s%s%s is now a copy of %s%s%s  %s%s in %s · %s%s", BOLD, dest_path, RST, BOLD, src_path, RST, GRAY, ui_size(size).text, ui_duration(seconds).text, ui_rate(size, seconds).text, RST);
}

void cl_print_done(const char *src_path, const char *dest_path, uint64_t size, uint64_t dest_size, double seconds, bool replug_hint) {
    print_done_line(src_path, dest_path, size, seconds);
    ui_detail(GRAY, "both have the same UUIDs now, so fstab and boot may pick either one");
    if (dest_size > size) ui_detail(GRAY, "the last %s of the target were left untouched", ui_size(dest_size - size).text);
    if (replug_hint) ui_detail(GRAY, "replug the target or run partprobe to see its new partitions");
    putchar('\n');
}

void cl_print_done_file(const char *src_path, const char *path, uint64_t size, double seconds) {
    print_done_line(src_path, path, size, seconds);
    ui_detail(GRAY, "only root can read it, because everything from %s is in it", src_path);
    putchar('\n');
}
