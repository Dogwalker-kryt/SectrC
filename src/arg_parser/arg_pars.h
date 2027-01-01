#pragma once

#include "../defs.h"
#include "../Debug/sectr_err.h"

#define CURRENT_MAX_ARG_VALUES_PER_OP 2

typedef enum {
    ARG_REQ_NO_VALUE = 0,
    ARG_REQ_REQUIRED_VALUE = 1,
    ARG_REQ_OPTIONAL_VALUE = 2,
    ARG_REQ_2nd_OPTIONAL_VALUE = 3,
} arg_reqs_t;

#define EXIT_AFTER true
#define DONT_EXIT_AFTER false
#define NO_CONTEXT NULL
#define NO_VALUE_NAME NULL

typedef struct args_t {
    const char *long_arg;
    const char *short_arg;

    const char *description;

    const int value_count;
    arg_reqs_t value_mode;

    arg_fn operation;

    void *context;
    bool exit_after;
} args_t;

uint8_t parse_args(int argc, char *const argv[], const args_t *arg_arr, size_t arg_count);
