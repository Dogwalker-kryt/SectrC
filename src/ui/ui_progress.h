#pragma once

#include "../defs.h"

typedef struct {
    uint64_t total;
    double start;
    double last;
} ui_progress_t;

/**
 * @brief Starts the clock and draws the bar at 0%.
 */
void ui_progress_start(ui_progress_t *bar, uint64_t total);

/**
 * @brief Redraws the bar with speed and time left. Call it as often as you like, it draws at most 5x per second and always at 100%.
 */
void ui_progress_set(ui_progress_t *bar, uint64_t done);

/**
 * @brief Ends the line of the bar, at 100% when @p ok is true, else where it stopped.
 */
void ui_progress_stop(ui_progress_t *bar, bool ok);

/**
 * @brief Seconds since ui_progress_start().
 */
double ui_progress_seconds(const ui_progress_t *bar);
