#include "iso_write_ui.h"
#include "../clone/cl_ui.h"
#include "../disk_data/disk_data.h"
#include "../io_stats/io_stats.h"
#include "../sectr_helper/sectr_helper.h"
#include "../security/prompt.h"
#include "../ui/ui.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/param.h>
#include <time.h>

#define SIZE_STR_SIZE 16
#define TIME_STR_SIZE 32
#define STAT_SECTOR_SIZE 512
#define POLL_INTERVAL_NS 200000000L

typedef struct {
    pthread_t thread;
    bool running;
    atomic_bool stop;
    char stat_path[PATH_MAX];
    size_t stat_field;
    uint64_t base;
    uint64_t total;
    double start;
} iso_progress_t;

static iso_progress_t progress;

static double now_seconds(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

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
        if (read_disk_bytes(progress.stat_path, progress.stat_field, &bytes) && bytes >= progress.base) cl_print_progress(MIN(bytes - progress.base, progress.total), progress.total, now_seconds() - progress.start);
        nanosleep(&interval, NULL);
    }
    return NULL;
}

void iso_print_plan(const char *iso_path, const char *disk_path, uint64_t iso_size, uint64_t disk_size) {
    char real_disk[PATH_MAX], disk_name[DEVICE_NAME_SIZE], iso_size_str[SIZE_STR_SIZE], disk_size_str[SIZE_STR_SIZE];
    resolve_path(disk_path, real_disk, sizeof(real_disk));
    device_basename(real_disk, disk_name, sizeof(disk_name));
    ui_format_size(iso_size, iso_size_str, sizeof(iso_size_str));
    ui_format_size(disk_size, disk_size_str, sizeof(disk_size_str));

    printf("\n  %s%s▍ Write ISO%s  %s%s → %s%s\n\n", BOLD, PURPLE, RST, GRAY, file_name(iso_path), disk_name, RST);
    printf("    %s%-4s%s  %s%s%s%s%s · %s%s\n", GRAY, "from", RST, BOLD, PURPLE, file_name(iso_path), RST, GRAY, iso_size_str, RST);
    putc('\n', stdout);

    Vec vec;
    const bool has_vec = vec_init(&vec, 8, sizeof(drive_mt));
    const drive_mt *disk = has_vec && get_physical_disk_info(&vec) ? find_drive(&vec, disk_name) : NULL;

    if (disk) {
        cl_print_side("to", "gets overwritten, everything on it is lost", YELLOW, &vec, disk, disk_size);
        if (disk->parent[0]) printf("\n    %s%s is only a partition, most ISOs boot only from a whole disk%s\n", YELLOW, disk_name, RST);
    } else {
        printf("    %s%-4s%s  %s%s%s%s%s · %s%s\n", GRAY, "to", RST, BOLD, PURPLE, disk_path, RST, GRAY, disk_size_str, RST);
        printf("          %sgets overwritten, everything on it is lost%s\n", YELLOW, RST);
    }
    if (has_vec) vec_free(&vec);
}

bool iso_confirm_write(const char *iso_path, const char *disk_path, uint64_t disk_size) {
    char size[SIZE_STR_SIZE];
    ui_format_size(disk_size, size, sizeof(size));

    return prompt_confirm("%s%s!%s write %s%s%s to %s%s%s%s %s(%s)%s?", BOLD, YELLOW, RST, BOLD, file_name(iso_path), RST, BOLD, PURPLE, disk_path, RST, GRAY, size, RST);
}

void iso_print_cancelled(void) {
    cl_print_cancelled();
}

void iso_progress_start(iso_phase_t phase, const char *disk_path, uint64_t total) {
    char real_disk[PATH_MAX], disk_name[DEVICE_NAME_SIZE];
    resolve_path(disk_path, real_disk, sizeof(real_disk));
    device_basename(real_disk, disk_name, sizeof(disk_name));

    snprintf(progress.stat_path, sizeof(progress.stat_path), "/sys/class/block/%s/stat", disk_name);
    progress.stat_field = phase == ISO_PHASE_WRITE ? sectors_written : sectors_read;
    progress.total = total;
    progress.start = now_seconds();
    atomic_store(&progress.stop, false);

    printf("\n  %s%s%s\n", GRAY, phase == ISO_PHASE_WRITE ? "writing…" : "checking what was written…", RST);
    fflush(stdout);

    progress.running = read_disk_bytes(progress.stat_path, progress.stat_field, &progress.base) && pthread_create(&progress.thread, NULL, progress_loop, NULL) == 0;
}

double iso_progress_stop(bool ok) {
    const double seconds = now_seconds() - progress.start;

    if (progress.running) {
        atomic_store(&progress.stop, true);
        pthread_join(progress.thread, NULL);
        progress.running = false;
    }

    if (ok) cl_print_progress(progress.total, progress.total, seconds);
    putchar('\n');
    fflush(stdout);
    return seconds;
}

void iso_print_done(const char *iso_path, const char *disk_path, uint64_t iso_size, uint64_t disk_size, double seconds) {
    char size_str[SIZE_STR_SIZE], time_str[TIME_STR_SIZE], speed_str[SIZE_STR_SIZE];
    ui_format_size(iso_size, size_str, sizeof(size_str));
    cl_format_duration(seconds, time_str, sizeof(time_str));
    ui_format_size(seconds > 0.0 ? (uint64_t)((double)iso_size / seconds) : iso_size, speed_str, sizeof(speed_str));

    putchar('\n');
    ui_ok("%s%s%s now holds %s%s%s  %s%s in %s · %s/s%s", BOLD, disk_path, RST, BOLD, file_name(iso_path), RST, GRAY, size_str, time_str, speed_str, RST);
    putchar('\n');
}
