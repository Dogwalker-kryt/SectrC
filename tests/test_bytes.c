#include "test.h"
#include "../src/bytes/bytes.h"

/* The tests are built without AVX2, so build that version here under other names. */
#if defined(__x86_64__)
#pragma GCC push_options
#pragma GCC target("avx2")
#define readle_u64 avx2_readle_u64
#define is_zero avx2_is_zero
#define crc32 avx2_crc32
#include "../src/bytes/bytes.c"
#undef readle_u64
#undef is_zero
#undef crc32
#pragma GCC pop_options
#endif

#define MAX_SIZE 400

typedef bool (*is_zero_fn)(const uint8_t *buffer, size_t len);

/* The buffers have exactly the tested size, so ASan stops the test if anything reads past the end. */
static void test_is_zero(const char *name, is_zero_fn check) {
    size_t zeros_wrong = 0, ones_missed = 0;

    for (size_t size = 0; size <= MAX_SIZE; ++size) {
        uint8_t *buffer = calloc(size ? size : 1, 1);
        if (!buffer) exit(2);

        zeros_wrong += !check(buffer, size);
        for (size_t i = 0; i < size; ++i) {
            buffer[i] = 1;
            ones_missed += check(buffer, size);
            buffer[i] = 0;
        }
        free(buffer);
    }

    CHECK(zeros_wrong == 0, "%s: %zu of %d zero buffers count as not zero", name, zeros_wrong, MAX_SIZE + 1);
    CHECK(ones_missed == 0, "%s: missed a 1 %zu times", name, ones_missed);

    uint8_t shifted[MAX_SIZE + 32] = {0};
    size_t shifted_wrong = 0;
    for (size_t shift = 0; shift < 32; ++shift) {
        shifted_wrong += !check(shifted + shift, MAX_SIZE);
        shifted[shift + MAX_SIZE - 1] = 0x80;
        shifted_wrong += check(shifted + shift, MAX_SIZE);
        shifted[shift + MAX_SIZE - 1] = 0;
    }
    CHECK(shifted_wrong == 0, "%s: %zu wrong answers with unaligned buffers", name, shifted_wrong);
}

/* The expected values come from zlib. */
static void test_crc32(void) {
    static uint8_t data[16384];
    CHECK(crc32((const uint8_t *)"123456789", 9) == 0xCBF43926, "crc32 of the standard check text");
    CHECK(crc32(data, 0) == 0x00000000, "crc32 of nothing");
    CHECK(crc32(data, 4) == 0x2144DF1C, "crc32 of 4 zero bytes");
    CHECK(crc32(data, sizeof(data)) == 0xAB54D286, "crc32 of an empty GPT entry list");

    for (size_t i = 0; i < 92; ++i) data[i] = (uint8_t)(i * 7 + 3);
    CHECK(crc32(data, 92) == 0xD0108A5C, "crc32 of 92 bytes, like a GPT header");
    data[50] ^= 1;
    CHECK(crc32(data, 92) != 0xD0108A5C, "one flipped bit changes the crc32");
}

int main(void) {
    test_init();
    test_crc32();
    test_is_zero("is_zero", is_zero);
#if defined(__x86_64__)
    if (__builtin_cpu_supports("avx2")) test_is_zero("is_zero with AVX2", avx2_is_zero);
#endif
    return test_done("bytes");
}
