#include "test.h"
#include "../src/disk_health/health.c"

static uint8_t nvme_log[SMART_LOG_SIZE];
static int32_t nvme_status;
static uint8_t ata_values[SMART_LOG_SIZE], ata_thresholds[SMART_LOG_SIZE];
static bool ata_failing;

static bool health_hook(int32_t fd, unsigned long request, void *arg, int32_t *result) {
    (void)fd;
    if (request == NVME_IOCTL_ADMIN_CMD) {
        const struct nvme_admin_cmd *cmd = arg;
        memcpy((void *)(uintptr_t)cmd->addr, nvme_log, sizeof(nvme_log));
        *result = nvme_status;
        return true;
    }
    if (request == HDIO_DRIVE_CMD) {
        uint8_t *buffer = arg;
        memcpy(buffer + HDIO_HEADER_SIZE, buffer[2] == ATA_SMART_READ_VALUES ? ata_values : ata_thresholds, SMART_LOG_SIZE);
        *result = 0;
        return true;
    }
    if (request == HDIO_DRIVE_TASK) {
        uint8_t *task = arg;
        task[4] = ata_failing ? ATA_SMART_LBAM_FAIL : ATA_SMART_LBAM_PASS;
        task[5] = ata_failing ? ATA_SMART_LBAH_FAIL : ATA_SMART_LBAH_PASS;
        *result = 0;
        return true;
    }
    return false;
}

static void put_le(uint8_t *bytes, uint64_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

static void make_nvme_log(void) {
    memset(nvme_log, 0, sizeof(nvme_log));
    put_le(nvme_log + NVME_OFF_TEMPERATURE, 311, 2);
    nvme_log[NVME_OFF_SPARE] = 100;
    nvme_log[NVME_OFF_SPARE_THRESHOLD] = 10;
    nvme_log[NVME_OFF_PERCENTAGE_USED] = 3;
    put_le(nvme_log + NVME_OFF_DATA_READ, 25000000, 8);
    put_le(nvme_log + NVME_OFF_DATA_WRITTEN, 17000000, 8);
    put_le(nvme_log + NVME_OFF_READ_COMMANDS, 987654321, 8);
    put_le(nvme_log + NVME_OFF_WRITE_COMMANDS, 123456789, 8);
    put_le(nvme_log + NVME_OFF_POWER_CYCLES, 512, 8);
    put_le(nvme_log + NVME_OFF_POWER_ON_HOURS, 1234, 8);
    put_le(nvme_log + NVME_OFF_UNSAFE_SHUTDOWNS, 12, 8);
    put_le(nvme_log + NVME_OFF_ERROR_LOG_ENTRIES, 7, 8);
    nvme_status = 0;
}

static void ata_attr(size_t slot, uint8_t id, uint8_t value, uint8_t worst, uint64_t raw) {
    uint8_t *entry = ata_values + ATA_ATTR_TABLE_OFFSET + slot * ATA_ATTR_ENTRY_SIZE;
    entry[0] = id;
    entry[1] = 0x33;
    entry[3] = value;
    entry[4] = worst;
    put_le(entry + 5, raw, 6);
}

static void ata_threshold_of(size_t slot, uint8_t id, uint8_t threshold) {
    uint8_t *entry = ata_thresholds + ATA_ATTR_TABLE_OFFSET + slot * ATA_ATTR_ENTRY_SIZE;
    entry[0] = id;
    entry[1] = threshold;
}

static void fix_checksum(void) {
    uint8_t sum = 0;
    for (size_t i = 0; i < SMART_LOG_SIZE - 1; ++i) sum = (uint8_t)(sum + ata_values[i]);
    ata_values[SMART_LOG_SIZE - 1] = (uint8_t)(0 - sum);
}

static void make_ata_tables(void) {
    memset(ata_values, 0, sizeof(ata_values));
    memset(ata_thresholds, 0, sizeof(ata_thresholds));
    ata_attr(0, 1, 200, 200, 0);
    ata_attr(1, ATA_ATTR_REALLOCATED, 100, 100, 0);
    ata_attr(2, ATA_ATTR_POWER_ON_HOURS, 98, 98, 0x0A0B00001234ULL);
    ata_attr(3, ATA_ATTR_POWER_CYCLES, 99, 99, 845);
    ata_attr(4, ATA_ATTR_TEMPERATURE, 112, 95, 0x0037001A001FULL);
    ata_attr(5, ATA_ATTR_PENDING, 200, 200, 0);
    ata_attr(6, ATA_ATTR_OFFLINE_UNCORRECTABLE, 100, 100, 0);
    ata_attr(7, ATA_ATTR_CRC_ERRORS, 200, 200, 2);
    ata_attr(8, 241, 100, 100, 9876543210ULL);
    ata_threshold_of(0, 1, 6);
    ata_threshold_of(1, ATA_ATTR_REALLOCATED, 10);
    fix_checksum();
    ata_failing = false;
}

static void test_helpers(void) {
    CHECK(check_BUS("ata") == BUS_ATA && check_BUS("nvme") == BUS_NVME, "SATA and NVMe are supported");
    CHECK(check_BUS("usb") == BUS_UNKNOWN && check_BUS("") == BUS_UNKNOWN && check_BUS("ATA") == BUS_UNKNOWN, "anything else is not");

    const uint8_t bytes[] = {0x34, 0x12, 0, 0, 0, 0, 0, 0x80};
    CHECK(readle_u64(bytes, 2) == 0x1234 && readle_u64(bytes, 8) == 0x8000000000001234ULL, "little endian");

    fake_add("/dev/sda", "", "ata", "", "", "", 100);
    fake_add("/dev/sda1", "/dev/sda", "ata", "ext4", "", "", 50);
    const drive_mt *disk = find_whole_disk(&fake_vec, "sda1");
    CHECK(disk && strcmp(disk->name, "/dev/sda") == 0, "a partition resolves to its disk");
    disk = find_whole_disk(&fake_vec, "sda");
    CHECK(disk && strcmp(disk->name, "/dev/sda") == 0, "a disk resolves to itself");
    CHECK(!find_whole_disk(&fake_vec, "sdz") && err_is(ERRC_DeviceNotFound, "sdz"), "unknown name");
    fake_clear();
}

static void test_nvme(void) {
    nvme_health_t health;

    make_nvme_log();
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.temperature == 38, "311 K is 38 °C");
    CHECK(health.available_spare == 100 && health.spare_threshold == 10 && health.percentage_used == 3, "spare and wear");
    CHECK(health.data_read == 25000000ULL * 512000 && health.data_written == 17000000ULL * 512000, "data units are 512000 bytes");
    CHECK(health.read_commands == 987654321 && health.write_commands == 123456789, "command counters");
    CHECK(health.power_cycles == 512 && health.power_on_hours == 1234 && health.unsafe_shutdowns == 12 && health.error_log_entries == 7, "counters");
    CHECK(health.level == HEALTH_OK && strcmp(health.reason, "no problems reported") == 0, "healthy drive");

    nvme_log[NVME_OFF_CRITICAL_WARNING] = 1 << 2;
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_FAILING && strstr(health.reason, "reliability"), "critical bit 2 fails");

    nvme_log[NVME_OFF_CRITICAL_WARNING] = 1 << 1;
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_WARNING && strstr(health.reason, "temperature"), "the temperature bit only warns");

    nvme_log[NVME_OFF_CRITICAL_WARNING] = (1 << 1) | (1 << 0);
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_FAILING && strstr(health.reason, "spare"), "a failing bit wins over the temperature bit");

    nvme_log[NVME_OFF_CRITICAL_WARNING] = 0;
    put_le(nvme_log + NVME_OFF_MEDIA_ERRORS, 3, 8);
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_WARNING && strcmp(health.reason, "3 media errors") == 0, "media errors warn");

    put_le(nvme_log + NVME_OFF_MEDIA_ERRORS, 0, 8);
    nvme_log[NVME_OFF_PERCENTAGE_USED] = 95;
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_WARNING && strstr(health.reason, "95%"), "high wear warns");

    nvme_log[NVME_OFF_PERCENTAGE_USED] = 89;
    nvme_parse(nvme_log, &health);
    nvme_verdict(&health);
    CHECK(health.level == HEALTH_OK, "89%% wear is still fine");
}

static void test_ata(void) {
    ata_smart_t smart;

    make_ata_tables();
    ata_parse(ata_values, ata_thresholds, &smart);
    smart.status_failing = false;
    ata_verdict(&smart);
    CHECK(smart.count == 9 && smart.checksum_ok, "9 attributes, checksum ok");
    CHECK(ata_find_attr(&smart, ATA_ATTR_REALLOCATED)->threshold == 10 && ata_find_attr(&smart, 1)->threshold == 6, "thresholds are matched by id");
    CHECK(ata_find_attr(&smart, 241)->threshold == 0 && ata_find_attr(&smart, 241)->raw == 9876543210ULL, "48 bit raw value, no threshold");
    CHECK(ata_attr_raw(ata_find_attr(&smart, ATA_ATTR_TEMPERATURE)) == 31, "temperature is the low byte");
    CHECK(ata_attr_raw(ata_find_attr(&smart, ATA_ATTR_POWER_ON_HOURS)) == 0x1234, "power-on hours are the low 32 bits");
    CHECK(smart.level == HEALTH_OK, "CRC errors alone do not warn");

    ata_attr(5, ATA_ATTR_PENDING, 200, 200, 8);
    fix_checksum();
    ata_parse(ata_values, ata_thresholds, &smart);
    smart.status_failing = false;
    ata_verdict(&smart);
    CHECK(smart.level == HEALTH_WARNING && strcmp(smart.reason, "8 pending sectors") == 0, "pending sectors warn: '%s'", smart.reason);

    ata_attr(1, ATA_ATTR_REALLOCATED, 9, 9, 1500);
    fix_checksum();
    ata_parse(ata_values, ata_thresholds, &smart);
    smart.status_failing = false;
    ata_verdict(&smart);
    CHECK(smart.level == HEALTH_FAILING && strstr(smart.reason, "9 <= 10"), "attribute at its threshold fails: '%s'", smart.reason);

    make_ata_tables();
    ata_parse(ata_values, ata_thresholds, &smart);
    smart.status_failing = true;
    ata_verdict(&smart);
    CHECK(smart.level == HEALTH_FAILING && strstr(smart.reason, "reports that it is failing"), "SMART status failing");

    ata_values[100] ^= 0xFF;
    ata_parse(ata_values, ata_thresholds, &smart);
    CHECK(!smart.checksum_ok, "a changed byte breaks the checksum");
}

static char *run_health(const char *name, bool *ok) {
    capture_t capture;
    capture_start(&capture, STDOUT_FILENO);
    *ok = disk_health(name);
    return capture_end(&capture);
}

static void test_disk_health(void) {
    char nvme[PATH_MAX], part[PATH_MAX], sata[PATH_MAX], stick[PATH_MAX];
    snprintf(nvme, sizeof(nvme), "%s", test_path("nvme0n1"));
    snprintf(part, sizeof(part), "%s", test_path("nvme0n1p1"));
    snprintf(sata, sizeof(sata), "%s", test_path("sda"));
    snprintf(stick, sizeof(stick), "%s", test_path("sdb"));
    write_text(nvme, "");
    write_text(sata, "");

    fake_add(nvme, "", "nvme", "", "", "", 2000398934016ULL);
    fake_add(part, nvme, "nvme", "vfat", "", "", 512 * TEST_MIB);
    fake_add(sata, "", "ata", "", "", "", 1000 * TEST_GIB);
    fake_add(stick, "", "usb", "", "", "", 32 * TEST_GIB);
    fake_ioctl_hook = health_hook;
    bool ok = false;

    make_nvme_log();
    char *out = run_health(nvme, &ok);
    CHECK(ok && strstr(out, "Healthy") && strstr(out, "nvme0n1") && strstr(out, "38 °C") && strstr(out, "1234 h"), "healthy NVMe screen: '%s'", out);
    free(out);

    out = run_health(part, &ok);
    CHECK(ok && strstr(out, "Health") && strstr(out, "nvme0n1"), "a partition shows its disk");
    free(out);

    nvme_log[NVME_OFF_CRITICAL_WARNING] = 1 << 3;
    out = run_health(nvme, &ok);
    CHECK(ok && strstr(out, "Failing") && strstr(out, "read-only"), "failing NVMe screen");
    free(out);

    nvme_status = 2;
    out = run_health(nvme, &ok);
    CHECK(!ok && err_is(ERRC_IOError, "NVMe status 0x2"), "the drive refuses the command");
    free(out);

    make_ata_tables();
    out = run_health(sata, &ok);
    CHECK(ok && strstr(out, "Healthy") && strstr(out, "Attributes") && strstr(out, "31 °C"), "healthy SATA screen: '%s'", out);
    free(out);

    ata_failing = true;
    out = run_health(sata, &ok);
    CHECK(ok && strstr(out, "Failing"), "failing SATA screen");
    free(out);

    out = run_health(stick, &ok);
    CHECK(!ok && err_is(ERRC_InvalidDevice, "only SATA and NVMe"), "USB is not supported");
    free(out);

    out = run_health("/home/me/sda", &ok);
    CHECK(!ok && err_is(ERRC_DeviceNotFound, "/home/me/sda"), "a file named like the disk");
    free(out);

    out = run_health("sectrc-test-nonexistent", &ok);
    CHECK(!ok && err_is(ERRC_DeviceNotFound, "sectrc-test-nonexistent"), "unknown name");
    free(out);

    fake_root = false;
    out = run_health(nvme, &ok);
    CHECK(!ok && err_is(ERRC_PermissionDenied, "root"), "needs root");
    free(out);
    fake_clear();
}

int main(void) {
    test_init();
    test_helpers();
    test_nvme();
    test_ata();
    test_disk_health();
    return test_done("health");
}
