#include "iso_write_ui.h"
#include "../disk/disk.h"
#include "../io_stats/io_stats.h"
#include "../security/prompt.h"
#include "../ui/ui.h"
#include "../ui/ui_drive.h"
#include "../ui/ui_progress.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

#define LABEL_WIDTH 5
#define STAT_SECTOR_SIZE 512
#define POLL_INTERVAL_NS 200000000L

typedef struct {
    pthread_t thread;
    bool running;
    atomic_bool stop;
    char stat_path[PATH_MAX];
    size_t stat_field;
    uint64_t base;
    ui_progress_t bar;
} iso_progress_t;

static iso_progress_t progress;

static const char *file_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void resolve_path(const char *path, char *buf, size_t buf_size) {
    char *real = realpath(path, NULL);
    snprintf(buf, buf_size, "%s", real ? real : path);
    free(real);
}

static bool read_disk_bytes(const char *stat_path, size_t field, uint64_t *bytes) {
    FILE *file = fopen(stat_path, "r");
    if (!file) return false;

    uint64_t value = 0;
    bool ok = true;
    for (size_t i = 0; ok && i <= field; ++i) ok = fscanf(file, "%" SCNu64, &value) == 1;
    fclose(file);

    if (ok) *bytes = value * STAT_SECTOR_SIZE;
    return ok;
}

static void *progress_loop(void *context) {
    (void)context;
    const struct timespec interval = {0, POLL_INTERVAL_NS};

    while (!atomic_load(&progress.stop)) {
        uint64_t bytes = 0;
        if (read_disk_bytes(progress.stat_path, progress.stat_field, &bytes) && bytes >= progress.base) ui_progress_set(&progress.bar, bytes - progress.base);
        nanosleep(&interval, NULL);
    }
    return NULL;
}

void iso_print_plan(const char *iso_path, const char *disk_path, uint64_t iso_size, uint64_t disk_size) {
    char real_disk[PATH_MAX], disk_name[DEVICE_NAME_SIZE];
    resolve_path(disk_path, real_disk, sizeof(real_disk));
    device_basename(real_disk, disk_name, sizeof(disk_name));

    ui_title("Write ISO");
    printf("%s%s → %s%s\n\n", GRAY, file_name(iso_path), disk_name, RST);
    ui_key("from", LABEL_WIDTH);
    printf("%s%s%s", BOLD, file_name(iso_path), RST);
    ui_info("%s\n\n", ui_size(iso_size).text);

    Vec vec;
    const bool has_vec = vec_init(&vec, 8, sizeof(drive_mt));
    const drive_mt *disk = has_vec && get_physical_disk_info(&vec) ? find_drive(&vec, real_disk) : NULL;

    if (disk) {
        ui_drive_side("to", YELLOW, "gets overwritten, everything on it is lost", &vec, disk, disk_size);
        if (disk->parent[0]) {
            putchar('\n');
            ui_detail(YELLOW, "%s is only a partition, most ISOs boot only from a whole disk", disk_name);
        }
    } else {
        ui_key("to", LABEL_WIDTH);
        ui_disk(disk_path);
        ui_info("%s\n", ui_size(disk_size).text);
        printf("          %sgets overwritten, everything on it is lost%s\n", YELLOW, RST);
    }
    if (has_vec) vec_free(&vec);
}

bool iso_confirm_write(const char *iso_path, const char *disk_path, uint64_t disk_size) {
    return prompt_confirm("write %s%s%s to %s%s%s %s(%s)%s?", BOLD, file_name(iso_path), RST, BOLD, disk_path, RST, GRAY, ui_size(disk_size).text, RST);
}

void iso_progress_start(iso_phase_t phase, const char *disk_path, uint64_t total) {
    char real_disk[PATH_MAX], disk_name[DEVICE_NAME_SIZE];
    resolve_path(disk_path, real_disk, sizeof(real_disk));
    device_basename(real_disk, disk_name, sizeof(disk_name));

    snprintf(progress.stat_path, sizeof(progress.stat_path), "/sys/class/block/%s/stat", disk_name);
    progress.stat_field = phase == ISO_PHASE_WRITE ? sectors_written : sectors_read;
    atomic_store(&progress.stop, false);

    putchar('\n');
    ui_note(GRAY, "%s", phase == ISO_PHASE_WRITE ? "writing…" : "checking what was written…");
    ui_progress_start(&progress.bar, total);

    progress.running = read_disk_bytes(progress.stat_path, progress.stat_field, &progress.base) && pthread_create(&progress.thread, NULL, progress_loop, NULL) == 0;
}

double iso_progress_stop(bool ok) {
    const double seconds = ui_progress_seconds(&progress.bar);

    if (progress.running) {
        atomic_store(&progress.stop, true);
        pthread_join(progress.thread, NULL);
        progress.running = false;
    }

    ui_progress_stop(&progress.bar, ok);
    return seconds;
}

void iso_print_done(const char *iso_path, const char *disk_path, uint64_t iso_size, double seconds) {
    putchar('\n');
    ui_ok("%s%s%s now holds %s%s%s  %s%s in %s · %s%s", BOLD, disk_path, RST, BOLD, file_name(iso_path), RST, GRAY, ui_size(iso_size).text, ui_duration(seconds).text, ui_rate(iso_size, seconds).text, RST);
    putchar('\n');
}
