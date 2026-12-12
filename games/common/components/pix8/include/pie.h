// ESP32-S3 PIE (128-bit SIMD) memory kernels for the 8-bit renderers (pie.S). dst/src must be
// 16-byte aligned. Safe from any task: FreeRTOS saves PIE state lazily, like the FPU.
#pragma once
#include <stdint.h>

/** blocks x 16 bytes of the 32-bit *pattern. */
void pie_fill128(void *dst, const uint32_t *pattern, uint32_t blocks);
/** blocks x 16 bytes, src to dst. */
void pie_copy128(void *dst, const void *src, uint32_t blocks);
