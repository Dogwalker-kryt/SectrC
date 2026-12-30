#include "ui_drive.h"
#include "ui.h"
#include <sys/param.h>

#define COL_SIZE 9
#define LABEL_WIDTH 5
#define SIDE_INDENT 12

void ui_drive_info(const drive_mt *drive, uint64_t size) {
    if (drive->parent[0]) {
        if (drive->fstype[0]) ui_info("%s", drive->fstype);
        if (drive->label[0]) printf(" %s\"%s\"%s", GRAY, drive->label, RST);
    } else if (drive->model[0]) {
        ui_info("%s", drive->model);
    }

    if (drive->bus[0]) ui_info("%s", ui_bus_label(drive->bus));
    ui_info("%s", ui_size(size).text);
}

size_t ui_drive(const Vec *vec, const drive_mt *drive, uint64_t size) {
    const drive_mt *drives = vec->data;
    char parent[DEVICE_NAME_SIZE];
    size_t parts = 0;
    for (uint32_t i = 0; i < vec->element_count; ++i) parts += strcmp(drives[i].parent, drive->name) == 0;

    ui_disk(drive->name);
    ui_drive_info(drive, size);

    if (device_basename(drive->parent, parent, sizeof(parent))) ui_info("partition of %s", parent);
    else if (parts == 0) ui_info("no partitions");
    else ui_info("%zu partition%s", parts, parts == 1 ? "" : "s");

    putchar('\n');
    return parts;
}

void ui_drive_parts(const Vec *vec, const drive_mt *drive, size_t indent) {
    const drive_mt *drives = vec->data;
    char name[DEVICE_NAME_SIZE];
    size_t name_width = 0;

    for (uint32_t i = 0; i < vec->element_count; ++i) {
        if (strcmp(drives[i].parent, drive->name) == 0 && device_basename(drives[i].name, name, sizeof(name))) name_width = MAX(name_width, strlen(name));
    }

    for (uint32_t i = 0; i < vec->element_count; ++i) {
        const drive_mt *part = &drives[i];
        if (strcmp(part->parent, drive->name) != 0) continue;

        device_basename(part->name, name, sizeof(name));
        printf("%*s", (int32_t)indent, "");
        ui_pad(name, name_width);
        printf(" %*s", COL_SIZE, ui_size(part->size).text);

        if (part->fstype[0]) printf("  %s%s%s", GRAY, part->fstype, RST);
        if (part->label[0]) printf("  %s\"%s\"%s", GRAY, part->label, RST);
        putchar('\n');
    }
}

void ui_drive_side(const char *label, const char *color, const char *note, const Vec *vec, const drive_mt *drive, uint64_t size) {
    ui_key(label, LABEL_WIDTH);
    ui_drive(vec, drive, size);
    printf("          %s%s%s\n", color, note, RST);
    ui_drive_parts(vec, drive, SIDE_INDENT);
}
