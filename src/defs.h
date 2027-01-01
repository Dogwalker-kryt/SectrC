#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
#include <stdarg.h>
#include <sys/types.h>
#include <termios.h>
#include <ctype.h>
#include "color.h"

#define NEW_TERMINAL_SCREEN "\033[?1049h"
#define LEAVE_TERMINAL_SCREEN "\033[?1049l"

#define REQUIRE_ARG true
#define NOT_REQUIRE_ARG false

#define EXIT_AFTER true
#define NOT_EXIT_AFTER false

#define KiB 1024
#define _4096_aligned 4096

#define _1MiB (uint32_t)(KiB * KiB)

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

typedef int32_t fd_t;

typedef unsigned long long __llu;
typedef unsigned long __lu;

#define LOG_PATH_SLICE "/data/log.dat"
#define CONFIG_PATH_SLICE "/data/config.conf"

#define unlikely(expr) __builtin_expect(!!(expr), 0)
#define likely(expr)   __builtin_expect(!!(expr), 1)
#define __prefetch_r(addr) __builtin_prefetch(addr, 0, 3)
#define __prefetch_w(addr) __builtin_prefetch(addr, 1, 3)
#define __prefetch_r0(addr) __builtin_prefetch(addr, 0, 0)
#define __prefetch_w0(addr) __builtin_prefetch(addr, 1, 0)
#define __prefetch_r1(addr) __builtin_prefetch(addr, 0, 1)
#define __prefetch_w1(addr) __builtin_prefetch(addr, 1, 1)
#define __prefetch_r2(addr) __builtin_prefetch(addr, 0, 2)
#define __prefetch_w2(addr) __builtin_prefetch(addr, 1, 2)

#define def_unreachable() __builtin_unreachable()   

#define __packed __attribute__((packed))

#define ARRAY_COUNT(arr) (sizeof(arr) / sizeof((arr)[0]))

typedef bool (*arg_fn)(const char **values, void *context);

#define CLEAR_BUFFER(_buffer) memset(_buffer, '\0', sizeof(_buffer))