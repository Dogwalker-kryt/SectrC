#pragma once

#include <sys/stat.h>
#include <sys/statfs.h>
#include <dirent.h>
#include <fcntl.h>
#include "../defs.h"

typedef struct path_t {
    char *path;
    char *def;
    FILE *fd;

} path_t;
