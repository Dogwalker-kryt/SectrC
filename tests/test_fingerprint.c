#include "test.h"
#include "../src/fingerprint/fingerprint.h"

#define EXPECTED_HASH "c3570d425397cad90e3c6118c77fbc750b36263f55734ed77674eeaaec13da14"

static drive_mt *add_stick(void) {
    drive_mt *stick = fake_add("/dev/sdx", "", "usb", "", "", "", 32 * TEST_GIB);
    snprintf(stick->vendor, sizeof(stick->vendor), "Kingston");
    snprintf(stick->serial, sizeof(stick->serial), "SN0001");
    return stick;
}

static void test_hash(void) {
    char hash[FINGERPRINT_SHA256_HEX_SIZE + 1], again[FINGERPRINT_SHA256_HEX_SIZE + 1];
    add_stick();

    CHECK(fingerprint_disk("sdx", hash), "fingerprint");
    CHECK(strcmp(hash, EXPECTED_HASH) == 0, "the format stays the same between versions: %s", hash);
    CHECK(fingerprint_disk("/dev/sdx/", again) && strcmp(hash, again) == 0, "path forms give the same hash");

    drive_mt *stick = vec_get(&fake_vec, 0);
    snprintf(stick->serial, sizeof(stick->serial), "SN0002");
    CHECK(fingerprint_disk("sdx", again) && strcmp(hash, again) != 0, "another serial gives another hash");
    fake_clear();
}

static void test_errors(void) {
    char hash[FINGERPRINT_SHA256_HEX_SIZE + 1];
    add_stick();

    CHECK(!fingerprint_disk("sdz", hash) && err_is(ERRC_DeviceNotFound, "sdz"), "unknown name");
    CHECK(!fingerprint_disk("/home/me/sdx", hash) && err_is(ERRC_DeviceNotFound, "/home/me/sdx"), "a file named like the disk");
    CHECK(!fingerprint_disk("", hash) && err_is(ERRC_InvalidInput, "not a valid disk name"), "empty name");
    CHECK(!fingerprint_disk("/", hash) && err_is(ERRC_InvalidInput, "not a valid disk name"), "no name");

    fake_disk_info_fails = true;
    CHECK(!fingerprint_disk("sdx", hash) && err_is(ERRC_IOError, "fake failure"), "disk list fails");
    fake_clear();
}

int main(void) {
    test_init();
    test_hash();
    test_errors();
    return test_done("fingerprint");
}
