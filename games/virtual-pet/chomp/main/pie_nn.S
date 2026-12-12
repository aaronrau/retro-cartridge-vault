/*
 * ESP32-S3 PIE (128-bit SIMD) kernels for the speech-to-intent model (s2i.c). The renderer's
 * memory kernels (pie_fill128, pie_copy128) live in games/common/components/pix8/pie.S.
 */
    .text

/* void pie_dot_rows(const int8_t *x, const int8_t *w, int n16, int rows, int32_t *out)
 * out[r] = sum_k x[k] * w[r * 16 * n16 + k] for k < 16 * n16. x and w 16-byte aligned.
 * The speech-to-intent model's 1x1 convolutions and first layer (im2col, 15 taps padded to 16):
 * one EE.VMULAS.S8.ACCX = 16 multiply-accumulates into the 40-bit ACCX register. */
    .global pie_dot_rows
    .type   pie_dot_rows, @function
    .align  4
pie_dot_rows:
    entry   a1, 32
    movi    a8, 0
.Ldot_row:
    ee.zero.accx
    mov     a7, a2
    loopnez a4, .Ldot_k
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a3, 16
    ee.vmulas.s8.accx q0, q1
.Ldot_k:
    ee.srs.accx a9, a8, 0
    s32i    a9, a6, 0
    addi    a6, a6, 4
    addi    a5, a5, -1
    bnez    a5, .Ldot_row
    retw.n
    .size   pie_dot_rows, . - pie_dot_rows

/* void pie_requant(const int32_t *acc, int n, const int32_t *qp, int8_t *out, int lo)
 * Per channel qp = {bias, mult, round, rsh}:
 *   out[i] = clamp((((acc[i] + bias) * mult) >> 32) + round) >> rsh, lo, 127)
 * MULSH gives the high word of the 64-bit product. Same arithmetic as QuantModel.requant. */
    .global pie_requant
    .type   pie_requant, @function
    .align  4
pie_requant:
    entry   a1, 32
    movi    a12, 127
    loopnez a3, .Lrq_end
    l32i    a8, a2, 0
    l32i    a9, a4, 0
    l32i    a10, a4, 4
    add     a8, a8, a9
    mulsh   a8, a8, a10
    l32i    a9, a4, 8
    l32i    a10, a4, 12
    add     a8, a8, a9
    ssr     a10
    sra     a8, a8
    max     a8, a8, a6
    min     a8, a8, a12
    s8i     a8, a5, 0
    addi    a2, a2, 4
    addi    a4, a4, 16
    addi    a5, a5, 1
.Lrq_end:
    retw.n
    .size   pie_requant, . - pie_requant

/* void pie_dw_taps(const int8_t *const *xs, const int8_t *const *ws, int nt, int off, uint8_t *q)
 * Depthwise conv for 16 channels: QACC[c] = sum_t xs[t][off + c] * ws[t][off + c] in 16 x 20-bit
 * lanes (EE.VMULAS.S8.QACC), then QACC is stored raw to q (16-byte aligned, 64 bytes):
 * lanes 0-7 packed at q[0..19], lanes 8-15 at q[32..51], 20 bits each, little endian. */
    .global pie_dw_taps
    .type   pie_dw_taps, @function
    .align  4
pie_dw_taps:
    entry   a1, 32
    ee.zero.qacc
    loopnez a4, .Ldw_end
    l32i    a8, a2, 0
    l32i    a9, a3, 0
    add     a8, a8, a5
    add     a9, a9, a5
    ee.vld.128.ip q0, a8, 0
    ee.vld.128.ip q1, a9, 0
    ee.vmulas.s8.qacc q0, q1
    addi    a2, a2, 4
    addi    a3, a3, 4
.Ldw_end:
    mov     a8, a6
    ee.st.qacc_l.l.128.ip a8, 16
    ee.st.qacc_l.h.32.ip a8, 16
    ee.st.qacc_h.l.128.ip a8, 16
    ee.st.qacc_h.h.32.ip a8, 0
    retw.n
    .size   pie_dw_taps, . - pie_dw_taps

/* void pie_bcast_taps(const int8_t *col, const int8_t *wt, int nt, int stride, uint8_t *q)
 * 16 output channels of a 1-input-channel conv: QACC[c] = sum_t col[t] * wt[t * stride + c]
 * (EE.VLDBC.8 broadcasts the tap to all lanes). QACC is dumped to q as in pie_dw_taps. */
    .global pie_bcast_taps
    .type   pie_bcast_taps, @function
    .align  4
pie_bcast_taps:
    entry   a1, 32
    ee.zero.qacc
    loopnez a4, .Lbc_end
    ee.vldbc.8.ip q0, a2, 1
    ee.vld.128.xp q1, a3, a5
    ee.vmulas.s8.qacc q0, q1
.Lbc_end:
    mov     a8, a6
    ee.st.qacc_l.l.128.ip a8, 16
    ee.st.qacc_l.h.32.ip a8, 16
    ee.st.qacc_h.l.128.ip a8, 16
    ee.st.qacc_h.h.32.ip a8, 0
    retw.n
    .size   pie_bcast_taps, . - pie_bcast_taps

/* void pie_requant_l(const int32_t *acc, int n, const int32_t *bm, int8_t *out, int lo, int rsh)
 * pie_requant with one shift for the layer: bm = {bias, mult} per channel. */
    .global pie_requant_l
    .type   pie_requant_l, @function
    .align  4
pie_requant_l:
    entry   a1, 32
    movi    a12, 127
    ssr     a7
    addi    a13, a7, -1
    movi    a14, 1
    ssl     a13
    sll     a13, a14          /* round = 1 << (rsh - 1) */
    ssr     a7
    loopnez a3, .Lrl_end
    l32i    a8, a2, 0
    l32i    a9, a4, 0
    l32i    a10, a4, 4
    add     a8, a8, a9
    mulsh   a8, a8, a10
    addi    a2, a2, 4
    addi    a4, a4, 8
    add     a8, a8, a13
    sra     a8, a8
    max     a8, a8, a6
    min     a8, a8, a12
    s8i     a8, a5, 0
    addi    a5, a5, 1
.Lrl_end:
    retw.n
    .size   pie_requant_l, . - pie_requant_l
