#include "read_sys_fs.h"
#include <inttypes.h>

uint64_t read_sysfs_u64(const char *restrict path) {
    FILE *sys_file = fopen(path, "r");
    if (!sys_file) return 0;

    uint64_t value = 0;

    if (fscanf(sys_file, "%" SCNu64, &value) != 1) {
        fclose(sys_file);
        return 0;
    }

    fclose(sys_file);
    return value;
}