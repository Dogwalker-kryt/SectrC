#include "arg_pars.h"
#include "sys/param.h"

static const args_t *find_arg(const char *token, size_t name_length, const args_t *arg_arr, size_t arg_count) {
    for (size_t i = 0; i < arg_count; ++i) {
        const char *names[] = {arg_arr[i].long_arg, arg_arr[i].short_arg};

        for (size_t name_index = 0; name_index < ARRAY_COUNT(names); ++name_index) {

            const char *name = names[name_index];
            if (name && strlen(name) == name_length && strncmp(token, name, name_length) == 0) {
                return &arg_arr[i];
            }

        }
    }
    return NULL;
}

static bool looks_like_option(const char *token) {
    return token && token[0] == '-' && token[1] != '\0';
}

static uint8_t set_parse_error(const char *message, const char *token) {
    ERR(ERRC_InvalidInput, NULL, message, token);
    return UINT8_MAX;
}

static bool is_known_option(const char *token, const args_t *const arg_arr, size_t arg_count) {
    if (!token) {
        return false;
    }

    const char *equals = strchr(token, '=');
    size_t name_length = equals ? (size_t)(equals - token) : strlen(token);

    return find_arg(token, name_length, arg_arr, arg_count) != NULL;
}

uint8_t parse_args(int argc, char *const argv[], const args_t *arg_arr, size_t arg_count) {

    for (int i = 1; i < argc; ++i) {

        const char *token = argv[i];
        if (!token) {
            return set_parse_error("Null option token: '%s'", "<null>");
        }

        const char *equals = strchr(token, '='); 
        size_t name_length = equals ? (size_t)(equals - token) : strlen(token);
        const args_t *arg = find_arg(token, name_length, arg_arr, arg_count);
        if (unlikely(!arg)) {
            return set_parse_error("Unknown option: '%s'", token);
        }


        const char *value = equals ? equals + 1 : NULL;
        const char *values[CURRENT_MAX_ARG_VALUES_PER_OP] = {value, NULL};
        if (equals && arg->value_mode == ARG_REQ_NO_VALUE) {
            return set_parse_error("Option does not take a value: '%s'", token);
        }
        
        if (equals && value[0] == '\0') {
            return set_parse_error("Option value cannot be empty: '%s'", token);
        }

        if (arg->value_mode == ARG_REQ_REQUIRED_VALUE && !value) {
            if (i + 1 >= argc || is_known_option(argv[i + 1], arg_arr, arg_count)) {
                return set_parse_error("Missing value for option: '%s'", token);
            }

            if (arg->value_count == CURRENT_MAX_ARG_VALUES_PER_OP && !argv[i + CURRENT_MAX_ARG_VALUES_PER_OP]) {
                return set_parse_error("Missing 2nd value for option: '%s'", token);
            }

            for (int j = 0; j < (int)MIN(arg->value_count, CURRENT_MAX_ARG_VALUES_PER_OP); ++j) {
                values[j] = argv[++i];
            }

        } else if (arg->value_mode == ARG_REQ_OPTIONAL_VALUE && !value && i + 1 < argc && !looks_like_option(argv[i + 1])) {

            if (arg->value_count == CURRENT_MAX_ARG_VALUES_PER_OP && !argv[i + CURRENT_MAX_ARG_VALUES_PER_OP]) {
                return set_parse_error("Missing 2nd value for option: '%s'", token);
            }

            for (int j = 0; j < (int)MIN(arg->value_count, CURRENT_MAX_ARG_VALUES_PER_OP); ++j) {
                values[j] = argv[++i + j];
            }
            
        } else if (arg->value_mode == ARG_REQ_2nd_OPTIONAL_VALUE) {

            for (int j = 0; j < (int)MIN(arg->value_count, CURRENT_MAX_ARG_VALUES_PER_OP); ++j) {
                if (i + 1 >= argc || looks_like_option(argv[i + 1])) break;
                values[j] = argv[++i];
            }

            if (!values[0]) return set_parse_error("Missing value for option: '%s'", token);
        }

        if (arg->value_mode == ARG_REQ_REQUIRED_VALUE && !values[arg->value_count - 1]) return set_parse_error("Missing value for option: '%s'", token);

        if (arg->operation && !arg->operation(values, arg->context)) {
            return UINT8_MAX;
        }
        if (arg->exit_after) {
            return 0;
        }
    }

    return 1;
}
