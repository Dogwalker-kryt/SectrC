#pragma once

#include "../defs.h"

/* "sda · model · USB · 7.50 GiB", or just the name if the disk isn't in the list. */
void speed_print_header(const char *disk_name);

/* Asks before the write test, true right away with --no-confirm.
   Without a terminal it can't ask, so it says so and returns false. */
bool speed_confirm_write(const char *disk_name);

/* Gray line while a test runs, name is "read" or "write". */
void speed_print_running(const char *name);

/* write < 0 means the write test was skipped. Both in MiB/s. */
void speed_print_result(double read, double write);
