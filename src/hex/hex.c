#include "hex.h"
#include "../ptreader/ptreader.h"
#include "../Debug/sectr_err.h"
#include "../ui/ui.h"
#include <inttypes.h>

#define BYTES_PER_LINE 16

/**
 * @brief Prints bytes like hexdump -C. The gray is only for terminals, so grep and awk get plain text.
 *
 * @param offset where the bytes are on the disk, shown on the left
 */
static void print_hex(const uint8_t *bytes, size_t size, uint64_t offset) {
    const bool terminal = isatty(STDOUT_FILENO);
    const char *gray = terminal ? GRAY : "";
    const char *reset = terminal ? RST : "";

    for (size_t line = 0; line < size; line += BYTES_PER_LINE) {
        const size_t left = size - line;
        const size_t count = left < BYTES_PER_LINE ? left : BYTES_PER_LINE;

        printf("%s%08" PRIx64 "%s ", gray, offset + line, reset);

        for (size_t i = 0; i < BYTES_PER_LINE; ++i) {
            if (i % 8 == 0) putchar(' ');
            if (i < count) printf("%02x ", bytes[line + i]);
            else fputs("   ", stdout);
        }

        printf(" %s|%s", gray, reset);
        for (size_t i = 0; i < count; ++i) putchar(isprint(bytes[line + i]) ? bytes[line + i] : '.');
        printf("%s|%s\n", gray, reset);
    }
}

bool hex_dump(const char *disk_name, uint64_t offset) {
    const fd_t disk = open(disk_name, O_RDONLY | O_CLOEXEC);
    if (disk == -1) {
        ERR(ERRC_IOError, NULL, "Failed to open %s", disk_name);
        return false;
    }

    uint8_t read_bytes[PT_SIZE];
    if (!read_pt(disk, read_bytes, offset)) {
        ERR(ERRC_IOError, NULL, "Failed to read the first %d of %s", PT_SIZE, disk_name);
        close(disk);
        return false;
    }

    close(disk);
    print_hex(read_bytes, sizeof(read_bytes), offset);
    return true;
}
