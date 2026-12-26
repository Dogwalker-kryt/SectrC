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

    size_t len_aligned = len / 32 * 32;
    size_t remaining = len % 32;

    for (uint64_t i = 0; i < len_aligned; i += 32) {
        __m256i data = _mm256_loadu_si256((const __m256i*)(buffer + i));

        if (_mm256_testz_si256(data, data) != 1) return false;
    }    

    for (uint64_t i = 0; i < remaining; i++) {
        if ((buffer + len_aligned)[i] != 0) return false;
    }

    return true;
    
    #else

    uint8_t buffer_slice[8];
    const uint8_t zeros[8] = {0};
    uint64_t counter = len;
    bool div_of_8 = false;

    if (len % 8 == 0) div_of_8 = true;

_Liz_start:
    if (counter == 0) return true;
    if (!div_of_8 && counter < 8) goto _Liz_scalar;

    memcpy(buffer_slice, buffer + (len - counter), sizeof(buffer_slice));
    if (memcmp(buffer_slice, zeros, sizeof(zeros)) != 0) goto _Liz_end_false;     

    counter -= 8;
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

// bool is_zero_x4(const uint8_t *buffer, size_t len) {
//     #if defined(__x86_64__) && defined(__AVX2__)

//     size_t len_aligned = len / 128 * 128;

//     for (uint64_t i = 0; i < len_aligned; i += 128) {
//         __m256i a = _mm256_loadu_si256((const __m256i*)(buffer + i));
//         __m256i b = _mm256_loadu_si256((const __m256i*)(buffer + i + 32));
//         __m256i c = _mm256_loadu_si256((const __m256i*)(buffer + i + 64));
//         __m256i d = _mm256_loadu_si256((const __m256i*)(buffer + i + 96));
//         __m256i all = _mm256_or_si256(_mm256_or_si256(a, b), _mm256_or_si256(c, d));

//         if (_mm256_testz_si256(all, all) != 1) return false;
//     }

//     return is_zero(buffer + len_aligned, len - len_aligned);
//     #else

//     return is_zero(buffer, len);
//     #endif
// }
