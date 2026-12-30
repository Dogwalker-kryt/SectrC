#pragma once

#include "../defs.h"

/**
 * @file bytes.h
 * @brief Helpers for raw byte buffers. They know nothing about disks and print nothing.
 */

/**
 * @brief Reads @p count bytes (up to 8) as one number, smallest byte first (little endian).
 */
uint64_t readle_u64(const uint8_t *bytes, size_t count);

bool is_zero(const uint8_t *buffer, size_t len);

/**
 * @brief Same as is_zero(), but checks 4 blocks (128 bytes) per step.
 */
// __attribute__((target("avx2")))
// bool is_zero_x4(const uint8_t *buffer, size_t len);

uint32_t crc32(const uint8_t *a, size_t size);