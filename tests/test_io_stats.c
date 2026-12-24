#include "test.h"
#include "../src/io_stats/io_stats.c"
#include <dirent.h>

#define STAT_17 "   86159    24878  7912014    15262   120464   137368 12145090   444173        0   159372   469571        0        0        0        0    10405    10134\n"
#define STAT_11 "86159 24878 7912014 15262 120464 137368 12145090 444173 0 159372 469571\n"

static io_stats *read_stats(const char *text) {
    const char *path = test_path("stat");
    if (text) write_text(path, text);
    return read_io_stats(path);
}

static void test_read(void) {
    io_stats *stats = read_stats(STAT_17);
    CHECK(stats && stats->count == NUM_STAT_FIELDS, "17 fields from a new kernel, the first 15 are used");
    if (stats) CHECK(stats->data[completed_reads] == 86159 && stats->data[sectors_read] == 7912014 && stats->data[time_disk_busy_ms] == 159372 && stats->data[discards_time_ms] == 0, "values land in the right fields");
    free(stats);

    stats = read_stats(STAT_11);
    CHECK(stats && stats->count == MIN_STAT_FIELDS, "11 fields from an old kernel");
    free(stats);

    CHECK(read_stats("1 2 3\n") == NULL && err_is(ERRC_CorruptedData, "Unexpected format"), "too few fields");
    CHECK(read_stats("") == NULL && err_is(ERRC_CorruptedData, "is empty"), "empty file");
    CHECK(read_io_stats(test_path("missing")) == NULL && err_is(ERRC_IOError, "Failed to open"), "missing file");
}

static void check_bytes(uint64_t bytes, const char *expected) {
    char text[FMT_BUF_SIZE];
    format_bytes(bytes, text, sizeof(text));
    CHECK(strcmp(text, expected) == 0, "%" PRIu64 " gave '%s', expected '%s'", bytes, text, expected);
}

static void test_convert(void) {
    check_bytes(999, "999 bytes");
    check_bytes(1500, "1.50 kB (1500 bytes)");
    check_bytes(2500000, "2.50 MB (2500000 bytes)");
    check_bytes(4050951168ULL, "4.05 GB (4050951168 bytes)");

    io_stats *stats = read_stats(STAT_11);
    io_stats_fmt fmt;
    CHECK(stats && convert_stats_to_unit(stats, &fmt), "convert");
    if (!stats) return;

    CHECK(stats->data[sectors_read] == 7912014ULL * 512, "sectors become bytes");
    CHECK(strcmp(fmt.data[sectors_read], "4.05 GB (4050951168 bytes)") == 0, "bytes: '%s'", fmt.data[sectors_read]);
    CHECK(strcmp(fmt.data[reading_time_ms], "15.262 s (15262 ms)") == 0, "time: '%s'", fmt.data[reading_time_ms]);
    CHECK(strncmp(fmt.data[completed_reads], "86159", 5) == 0, "count: '%s'", fmt.data[completed_reads]);
    CHECK(strcmp(fmt.data[discards_completed], "n/a") == 0, "fields an old kernel does not have: '%s'", fmt.data[discards_completed]);

    free_io_stats_fmt(&fmt);
    CHECK(fmt.data[0] == NULL, "free resets the strings");
    free(stats);
}

static void test_statistics(void) {
    CHECK(!io_statistics("sectrc-test-nonexistent") && err_is(ERRC_DeviceNotFound, "No disk or partition named 'sectrc-test-nonexistent'"), "unknown name");
    CHECK(!io_statistics("") && err_val.errc != ERRC_ZERO, "empty name");
    err_reset();

    DIR *dir = opendir("/sys/class/block");
    const struct dirent *entry = NULL;
    while (dir && (entry = readdir(dir)) && entry->d_name[0] == '.') {}

    if (!entry) {
        printf("  (no block device in /sys/class/block, real device check skipped)\n");
    } else {
        char name[DEVICE_NAME_SIZE];
        snprintf(name, sizeof(name), "%.63s", entry->d_name);
        capture_t capture;
        capture_start(&capture, STDOUT_FILENO);
        const bool ok = io_statistics(name);
        char *out = capture_end(&capture);
        CHECK(ok && strstr(out, "I/O stats") && strstr(out, name), "real device %s: '%s'", name, out);

        char path[PATH_MAX];
        snprintf(path, sizeof(path), "/home/me/%s", name);
        capture_t file_capture;
        capture_start(&file_capture, STDOUT_FILENO);
        const bool file_ok = io_statistics(path);
        free(capture_end(&file_capture));
        CHECK(!file_ok && err_is(ERRC_DeviceNotFound, path), "a file named like the device");
        free(out);
    }
    if (dir) closedir(dir);
}

int main(void) {
    test_init();
    test_read();
    test_convert();
    test_statistics();
    return test_done("io_stats");
}
