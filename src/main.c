#include "Debug/sectr_logger.h"
#include "disk/disk.h"
#include "Debug/sectr_err.h"
#include "Debug/sectr_warn.h"
#include "arg_parser/arg_pars.h"
#include "list_drives/list_drives.h"
#include "spinner/spinner.h"
#include "fingerprint/fingerprint.h"
#include "overwriter/overwriter.h"
#include "clone/clone.h"
#include "config/sectr_config.h"
#include "ui/ui.h"
#include <errno.h>
#include "io_stats/io_stats.h"
#include "disk_health/health.h"
#include "mount/mount.h"
#include "write_iso/iso_to_disk.h"
#include "ptreader/ptreader.h"
#include "security/permission.h"
#include "speed/disk_speed.h"
#include "hex/hex.h"

#ifndef SECTRC_VERSION
#define SECTRC_VERSION "development"
#endif

bool has_root_perm(void) {
    if (is_root()) return true;
    ERR(ERRC_PermissionDenied, NULL, "This function requires root privileges. Please run with 'sudo'");
    return false;
}

typedef struct help_context_t {
    const args_t *options;
    size_t option_count;
    const char *program_name;
    bool examples;
} help_context_t;

static help_context_t help_context;

static void print_example(const char *args, const char *description) {
    printf("    %s%s%s %s", CYAN, ui_program_name, RST, args);
    printf("%*s%s%s%s\n", (int32_t)(22 - strlen(args)), "", GRAY, description, RST);
}

static void print_examples(void) {
    ui_section("EXAMPLES");
    print_example("--list", "all disks and partitions");
    print_example("-l nvme0n1", "details for one disk and its partitions");
    print_example("-pt /dev/sdb", "partition table of a disk (needs sudo)");
    print_example("-i nvme0n1", "I/O stats of a disk since boot");
    print_example("-hl nvme0n1", "SMART health of a disk (needs sudo)");
    print_example("-fp /dev/sda", "fingerprint a drive");
    print_example("-mnt sdb1:/mnt/usb", "mount a partition (needs sudo)");
    print_example("-umnt /mnt/usb", "unmount it again (needs sudo)");
    print_example("-ow sdb", "erase a disk (asks first, needs sudo)");
    print_example("-ow sdb --quick", "only clear its partition table and filesystems");
    print_example("-cp sda:sdb", "clone sda onto sdb (asks first, needs sudo)");
    print_example("-iso linux.iso:sdb", "write an ISO to a USB stick (asks first, needs sudo)");
    print_example("-vl 20", "last 20 log lines (needs sudo)");
}

static bool handle_help(const char *value, void *context) {
    (void)value;
    const help_context_t *help = (const help_context_t *)context;

    ui_banner();
    printf("\n  Linux disk inspection tool  %s·  %s%s\n", GRAY, SECTRC_VERSION, RST);

    ui_section("USAGE");
    printf("    %s%s%s %s[options]%s\n", CYAN, help->program_name, RST, GRAY, RST);

    ui_section("OPTIONS");
    for (size_t i = 0; i < help->option_count; ++i) {
        const args_t *arg = &help->options[i];

        char short_name[16], value_name[32] = "";
        snprintf(short_name, sizeof(short_name), "%s,", arg->short_arg);
        if (arg->value_mode == ARG_REQ_REQUIRED_VALUE) snprintf(value_name, sizeof(value_name), "<%s>", arg->value_name ? arg->value_name : "value");
        else if (arg->value_mode == ARG_REQ_OPTIONAL_VALUE) snprintf(value_name, sizeof(value_name), "[%s]", arg->value_name ? arg->value_name : "value");

        printf("    %s%-6s %-17s%s %s%-11s%s  %s\n", CYAN, short_name, arg->long_arg, RST, GRAY, value_name, RST, arg->description ? arg->description : "");
    }

    if (help->examples) print_examples();

    printf("\n  %sColor: %s\n  Stand-alone: %s", GRAY, globals.no_color ? "false" : "true", globals.stand_alone ? "true" : "false");

    char log_path[PATH_MAX];
    char config_path[PATH_MAX];
    ui_tilde_path(globals.log_path.path ? globals.log_path.path : "-", log_path, sizeof(log_path));
    ui_tilde_path(globals.config_path.path ? globals.config_path.path : "-", config_path, sizeof(config_path));
    printf("\n  Logs: %s\n  Config: %s%s\n\n", log_path, config_path, RST);
    return true;
}

static bool print_version(const char *value, void *context) {
    (void)value;
    (void)context;
    printf("%sSectrC%s%s %s%s\n", BOLD, RST, GRAY, SECTRC_VERSION, RST);
    return true;
}

static bool abstract_view_logs(const char *value, void *context) {
    (void)context;
    size_t line_count = 0;

    if (value) {
        for (const char *digit = value; *digit; ++digit) {
            if (*digit < '0' || *digit > '9') {
                ERR(ERRC_InvalidInput, NULL, "Expected a non-negative line count, got '%s'", value);
                return false;
            }
        }

        char *end = NULL;
        errno = 0;
        unsigned long long parsed = strtoull(value, &end, 10);
        
        if (unlikely(errno == ERANGE || end == value || *end != '\0')) {
            ERR(ERRC_InvalidInput, NULL, "Expected a non-negative line count, got '%s'", value);
            return false;
        }
        
        line_count = (size_t)parsed;
    }

    return view_logs(line_count);
}

static bool clean_logs(const char *value, void *context) {
    return clear_logs(value, context);
}

static bool list_drives(const char *value, void *context) {
    (void)context;

    Vec vec;
    if (unlikely(!vec_init(&vec, 1, sizeof(drive_mt)))) return false;

    if (unlikely(!get_physical_disk_info(&vec))) {
        vec_free(&vec);
        return false;
    }

    bool found = print_disk_infos((const drive_mt*)vec.data, vec.element_count, value);

    vec_free(&vec);
    if (!found && value) {
        ERR(ERRC_DeviceNotFound, NULL, "No disk or partition matched '%s'", value);
        return false;
    }

    return true;
}

static bool fingerprint(const char *value, void *context) {
    (void)context;

    char hash[FINGERPRINT_SHA256_HEX_SIZE + 1];
    if (unlikely(!fingerprint_disk(value, hash))) return false;

    ui_title("Fingerprint");
    ui_disk(value);
    printf("\n    %sSHA-256%s  %s\n\n", GRAY, RST, hash);
    return true;
}

static bool overwrite(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;
    
    return disk_overwrite(value);
}

static bool clone_drive(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    const char *colon = strchr(value, ':');
    if (!colon || colon == value || colon[1] == '\0' || strchr(colon + 1, ':')) {
        ERR(ERRC_InvalidInput, NULL, "Expected <source>:<target> like sda:sdb, got '%s'", value);
        return false;
    }

    char src[PATH_MAX];
    snprintf(src, sizeof(src), "%.*s", (int32_t)(colon - value), value);
    return disk_clone(colon + 1, src);
}

static bool io_info(const char *value, void *context) {
    (void)context;
    return io_statistics(value);
}

static bool health_info(const char *value, void *context) {
    (void)context;
    
    if (!has_root_perm()) return false;
    
    return disk_health(value);
}

static bool mount(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    const char *colon = strchr(value, ':');
    if (!colon || colon == value || colon[1] == '\0' || strchr(colon + 1, ':')) {
        ERR(ERRC_InvalidInput, NULL, "Expected <source>:<target> like sda:/mnt/sda, got '%s'", value);
        return false;
    }

    char src[PATH_MAX];
    snprintf(src, sizeof(src), "%.*s", (int32_t)(colon - value), value);
    return disk_mount(src, colon + 1);
}

static bool unmount(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;
    
    return disk_unmount(value);
}

static bool iso_to_disk(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    const char *colon = strchr(value, ':');
    if (!colon || colon == value || colon[1] == '\0' || strchr(colon + 1, ':')) {
        ERR(ERRC_InvalidInput, NULL, "Expected <iso>:<target> like /installer.iso:sdc, got '%s'", value);
        return false;
    }

    char src[PATH_MAX];
    snprintf(src, sizeof(src), "%.*s", (int32_t)(colon - value), value);
    return iso_flasher(src, colon + 1);
}

static bool pt_read(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    return partition_table_info(value);
}

static bool speed(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    return disk_speed(value);
}

static bool hex(const char *value, void *context) {
    (void)context;

    if (!has_root_perm()) return false;

    const char *colon = strchr(value, ':');
    if (!colon || colon == value || colon[1] == '\0' || strchr(colon + 1, ':')) {
        ERR(ERRC_InvalidInput, NULL, "Expected <source>:<offset> like /dev/sda:0, got '%s'", value);
        return false;
    }

    char src[PATH_MAX];
    snprintf(src, sizeof(src), "%.*s", (int32_t)(colon - value), value);

    unsigned long long offset = strtoull(colon + 1, NULL, 0); // 0 = takes 512 and 0x200
    
    return hex_dump(src, offset);
}

static const args_t arg_arr[] = {
    {"--help", "-h", "Show this help message", NO_VALUE_NAME, ARG_REQ_NO_VALUE, handle_help, &help_context, EXIT_AFTER},
    {"--version", "-v", "Show the current version", NO_VALUE_NAME, ARG_REQ_NO_VALUE, print_version, NO_CONTEXT, EXIT_AFTER},
    {"--no-color", "-nc", "Disable colored output", NO_VALUE_NAME, ARG_REQ_NO_VALUE, set_no_color_true, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--no-log", "-nl", "Disables logging", NO_VALUE_NAME, ARG_REQ_NO_VALUE, set_nolog_true, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--stand-alone", "-sa", "Disables config loading and logging", NO_VALUE_NAME, ARG_REQ_NO_VALUE, set_standalone_true, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--no-config", "-ncfg", "Disables config loading", NO_VALUE_NAME, ARG_REQ_NO_VALUE, set_no_config_true, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--no-confirm", "-y", "Bypass 'are you sure' questions", NO_VALUE_NAME, ARG_REQ_NO_VALUE, set_bypass_security_code_true, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--examples", "-e", "Show the help with examples (-h -e)", NO_VALUE_NAME, ARG_REQ_NO_VALUE, NULL, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--quick", "-qk", "Only clear partition table and filesystems (-ow sdb -qk)", NO_VALUE_NAME, ARG_REQ_NO_VALUE, NULL, NO_CONTEXT, DONT_EXIT_AFTER},
    {"--view-logs", "-vl", "View log messages (default: all)", "lines", ARG_REQ_OPTIONAL_VALUE, abstract_view_logs, NO_CONTEXT, EXIT_AFTER},
    {"--clear-logs", "-cl", "Clear the log file", NO_VALUE_NAME, ARG_REQ_NO_VALUE, clean_logs, NO_CONTEXT, EXIT_AFTER},
    {"--list", "-l", "List disks, optionally filtered by disk or partition name", "disk-name", ARG_REQ_OPTIONAL_VALUE, list_drives, NO_CONTEXT, EXIT_AFTER},
    {"--fingerprint", "-fp", "Show custom sha256 fingerprint of a drive", "disk-name", ARG_REQ_REQUIRED_VALUE, fingerprint, NO_CONTEXT, EXIT_AFTER},
    {"--overwrite", "-ow", "Erase all data on a disk or partition (asks first)", "disk-name", ARG_REQ_REQUIRED_VALUE, overwrite, NO_CONTEXT, EXIT_AFTER},
    {"--clone", "-cp", "Copy a disk or partition onto another one (asks first)", "src:dest", ARG_REQ_REQUIRED_VALUE, clone_drive, NO_CONTEXT, EXIT_AFTER},
    {"--info", "-i", "Show I/O stats of a disk or partition since boot", "disk-name", ARG_REQ_REQUIRED_VALUE, io_info, NO_CONTEXT, EXIT_AFTER},
    {"--health", "-hl", "Show SMART health of a SATA or NVMe disk", "disk-name", ARG_REQ_REQUIRED_VALUE, health_info, NO_CONTEXT, EXIT_AFTER},
    {"--mount", "-mnt", "Mount a disk", "disk:dest", ARG_REQ_REQUIRED_VALUE, mount, NO_CONTEXT, EXIT_AFTER},
    {"--umount", "-umnt", "Unmount a path", "path", ARG_REQ_REQUIRED_VALUE, unmount, NO_CONTEXT, EXIT_AFTER},
    {"--flash-iso", "-iso", "Write an iso disk/usb", "iso:disk", ARG_REQ_REQUIRED_VALUE, iso_to_disk, NO_CONTEXT, EXIT_AFTER},
    {"--part-table", "-pt", "View info about the Partition table", "disk-name", ARG_REQ_REQUIRED_VALUE, pt_read, NO_CONTEXT, EXIT_AFTER},
    {"--speed", "-s", "Measure the read and write speed of a disk", "disk-name", ARG_REQ_REQUIRED_VALUE, speed, NO_CONTEXT, EXIT_AFTER},
    {"--hex", "-hx", "Show the first 512 bytes of a disk in hex", "disk-name", ARG_REQ_REQUIRED_VALUE, hex, NO_CONTEXT, EXIT_AFTER},
};

int main(int argc, char **argv) {
    atexit(free_globals);
    set_globals();

    if (argc > 1 && (strcmp(argv[1], arg_arr[4].long_arg) == 0 || strcmp(argv[1], arg_arr[4].short_arg) == 0)) {
        set_standalone_true(NULL, NULL);
    } else if (argc > 1 && (strcmp(argv[1], arg_arr[5].long_arg) == 0 || strcmp(argv[1], arg_arr[5].short_arg) == 0)) {
        set_no_config_true(NULL, NULL);
    } else {
        config_load();
    }

    help_context.options = arg_arr;
    help_context.option_count = ARRAY_COUNT(arg_arr);

    if (argc > 0 && argv[0][0]) {
        const char *slash = strrchr(argv[0], '/');
        ui_program_name = slash ? slash + 1 : argv[0];
    }

    help_context.program_name = ui_program_name;
    for (int i = 1; i < argc; ++i) {
        help_context.examples |= strcmp(argv[i], "-e") == 0 || strcmp(argv[i], "--examples") == 0;
        globals.quick_erase |= strcmp(argv[i], "-qk") == 0 || strcmp(argv[i], "--quick") == 0;
    }

    if (!isatty(STDOUT_FILENO) || getenv("NO_COLOR")) globals.no_color = true;

    if (!globals.no_log && !globals.stand_alone && is_root()) {
        if (likely(make_log_dir() && open_log_file())) atexit(close_log_file);
        else WARN("Couldnt open %s, this run is not logged", LOG_DIR "/log.txt");
    }

    if (unlikely(argc < 2)) {
        handle_help(NULL, &help_context);
        goto _EXIT_SUCCESS;
    }

    const uint8_t parse = parse_args(argc, argv, arg_arr, ARRAY_COUNT(arg_arr));
    if (unlikely((parse == UINT8_MAX))) {
        goto _EXIT_FAILIURE;

    } else if (parse == 0) {
        goto _EXIT_SUCCESS;
    }

    handle_help(NULL, &help_context);
    goto _EXIT_SUCCESS;

    _EXIT_FAILIURE:
        PERR();
        return EXIT_FAILURE;

    _EXIT_SUCCESS:
    return EXIT_SUCCESS;
}
