#include "ui_progress.h"
#include "ui.h"
#include <time.h>

#define REDRAW_SECONDS 0.2
#define BAR_WIDTH 24
#define TAIL_WIDTH 47
#define TAIL_SIZE 128

static double now_seconds(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void draw(const ui_progress_t *bar, uint64_t done) {
    const double fraction = (double)done / (double)bar->total;
    const double seconds = bar->last - bar->start;
    const size_t filled = (size_t)(fraction * BAR_WIDTH);

    fputs("\r  ", stdout);
    for (size_t i = 0; i < filled; ++i) fputs("━", stdout);
    fputs(GRAY, stdout);
    for (size_t i = filled; i < BAR_WIDTH; ++i) fputs("─", stdout);
    printf("%s %3d%%  ", RST, (int32_t)(fraction * 100.0));

    char tail[TAIL_SIZE];
    const bool has_speed = done > 0 && done < bar->total && seconds >= 1.0;
    if (has_speed) snprintf(tail, sizeof(tail), "%s / %s · %s · %s left", ui_size(done).text, ui_size(bar->total).text, ui_rate(done, seconds).text, ui_duration((double)(bar->total - done) * seconds / (double)done).text);
    else snprintf(tail, sizeof(tail), "%s / %s", ui_size(done).text, ui_size(bar->total).text);

    ui_pad(tail, TAIL_WIDTH);
    fflush(stdout);
}

void ui_progress_start(ui_progress_t *bar, uint64_t total) {
    bar->total = total;
    bar->start = bar->last = now_seconds();
    draw(bar, 0);
}

void ui_progress_set(ui_progress_t *bar, uint64_t done) {
    const double now = now_seconds();
    if (done >= bar->total) done = bar->total;
    else if (now - bar->last < REDRAW_SECONDS) return;

    bar->last = now;
    draw(bar, done);
}

void ui_progress_stop(ui_progress_t *bar, bool ok) {
    if (ok) ui_progress_set(bar, bar->total);
    putchar('\n');
    fflush(stdout);
}

double ui_progress_seconds(const ui_progress_t *bar) {
    return now_seconds() - bar->start;
}
