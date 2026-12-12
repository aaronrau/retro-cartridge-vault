/*
 * ESP32-S3 PIE (128-bit SIMD, coprocessor 3 "cop_ai") memory kernels for the renderer.
 * FreeRTOS saves PIE state lazily per task (like the FPU), so these are safe from any task.
 * dst/src must be 16-byte aligned: EE.VLD/VST.128 ignore the low 4 address bits.
 *
 *   void pie_fill128(void *dst, const uint32_t *pattern, uint32_t blocks);
 *       blocks x 16 bytes of the 32-bit *pattern
 *   void pie_copy128(void *dst, const void *src, uint32_t blocks);
 *       blocks x 16 bytes, two vector registers in flight to hide load-use latency
 */
    .text
    .align  4
    .global pie_fill128
    .type   pie_fill128, @function
pie_fill128:
    entry           a1, 32
    ee.vldbc.32     q0, a3              /* q0 = pattern broadcast to all 4 lanes */
    loopnez         a4, .Lfill_end      /* zero-overhead hardware loop */
    ee.vst.128.ip   q0, a2, 16          /* *(q*)a2 = q0; a2 += 16 */
.Lfill_end:
    retw.n
    .size   pie_fill128, . - pie_fill128

    .align  4
    .global pie_copy128
    .type   pie_copy128, @function
pie_copy128:
    entry           a1, 32
    srli            a5, a4, 1           /* pairs of blocks */
    loopnez         a5, .Lcopy_pairs
    ee.vld.128.ip   q0, a3, 16
    ee.vld.128.ip   q1, a3, 16
    ee.vst.128.ip   q0, a2, 16
    ee.vst.128.ip   q1, a2, 16
.Lcopy_pairs:
    bbci            a4, 0, .Lcopy_end   /* odd block left? */
    ee.vld.128.ip   q0, a3, 16
    ee.vst.128.ip   q0, a2, 16
.Lcopy_end:
    retw.n
    .size   pie_copy128, . - pie_copy128

