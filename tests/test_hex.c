#include "test.h"
#include "../src/hex/hex.c"

static char *dump(const char *path, bool *ok, off_t offset) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    *ok = hex_dump(path, offset);
    return capture_end(&capture);
}

static void test_sector(void) {
    const char *disk = test_path("disk");
    uint8_t sector[PT_SIZE] = "SectrC\n~\x7f";
    sector[510] = 0x55;
    sector[511] = 0xAA;
    FILE *file = fopen(disk, "wb");
    if (!file || fwrite(sector, 1, sizeof(sector), file) != sizeof(sector)) exit(2);
    fclose(file);

    bool ok = false;
    char *out = dump(disk, &ok, 0);
    CHECK(ok && count_of(out, "\n") == 32, "one sector has 32 lines");
    CHECK(strstr(out, "00000000  53 65 63 74 72 43 0a 7e  7f 00 00 00 00 00 00 00  |SectrC.~........|\n") == out, "first line: '%.80s'", out);
    CHECK(strstr(out, "000001f0  00 00 00 00 00 00 00 00  00 00 00 00 00 00 55 aa  |..............U.|\n"), "the signature is in the last line");
    CHECK(!strchr(out, '\033'), "no color codes in a pipe");
    free(out);
}

static void test_short_line(void) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    print_hex((const uint8_t *)"0123456789", 10, 0x200);
    char *out = capture_end(&capture);
    CHECK(strcmp(out, "00000200  30 31 32 33 34 35 36 37  38 39                    |0123456789|\n") == 0, "a short last line stays aligned: '%s'", out);
    free(out);
}

static void test_errors(void) {
    bool ok = true;
    char *out = dump(test_path("missing"), &ok, 0);
    CHECK(!ok && err_is(ERRC_IOError, "Failed to open") && out[0] == '\0', "missing disk");
    free(out);

    const char *small = test_path("small");
    write_text(small, "too short");
    out = dump(small, &ok, 0);
    CHECK(!ok && err_is(ERRC_IOError, "Failed to read") && out[0] == '\0', "smaller than one sector");
    free(out);
}

int main(void) {
    test_init();
    test_sector();
    test_short_line();
    test_errors();
    return test_done("hex");
}
