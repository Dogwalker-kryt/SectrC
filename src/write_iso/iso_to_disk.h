#pragma once

#include "../defs.h"

#define ISO_BUFFER_SIZE (4 * 1024 * 1024)

int32_t open_iso(const char *path);