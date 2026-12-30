#include "bytes.h"
#if defined(__AVX2__)
    #include <immintrin.h>
#endif

uint64_t readle_u64(const uint8_t *bytes, size_t count) {
    uint64_t value = 0;
    for (size_t i = count; i > 0; --i) value = value << 8 | bytes[i - 1];
    return value;
}

bool is_zero(const uint8_t *buffer, size_t len) {
    #if defined(__AVX2__)

    size_t len_aligned = len / 128 * 128;
    size_t remaining = len % 128;

    for (uint64_t i = 0; i < len_aligned; i += 128) {
        __m256i a = _mm256_loadu_si256((const __m256i*)(buffer + i));
        __m256i b = _mm256_loadu_si256((const __m256i*)(buffer + i + 32));
        __m256i c = _mm256_loadu_si256((const __m256i*)(buffer + i + 64));
        __m256i d = _mm256_loadu_si256((const __m256i*)(buffer + i + 96));

        __m256i all = _mm256_or_si256(_mm256_or_si256(a, b), _mm256_or_si256(c, d));

        if (_mm256_testz_si256(all, all) != 1) return false;
    }    

    for (uint64_t i = 0; i < remaining; i++) {
        if ((buffer + len_aligned)[i] != 0) return false;
    }

    return true;
    
    #else

    static const uint8_t zeros[64] = {0};
    uint64_t counter = len;

_Liz_start:
    if (counter == 0) return true;
    if (counter < 64) goto _Liz_scalar;

    if (memcmp(buffer + (len - counter), zeros, sizeof(zeros)) != 0) goto _Liz_end_false;     

    counter -= 64;
    goto _Liz_start;

_Liz_scalar:
    for (uint64_t i = 0; i < counter; i++) {
        if (buffer[len - counter + i] != 0) goto _Liz_end_false;
    }

    goto _Liz_end_true;

_Liz_end_false:
    return false;

_Liz_end_true:
    return true;

    #endif
}

#define CRC32_POLYNOMIAL (uint32_t)0xEDB88320
uint32_t crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;

    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];

        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 1) crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            else crc = crc >> 1;
        }
    }

    return ~crc;
}