// Test-only compiled-vendor bridge for the Slice B1 borrowed SVT transform and
// quantize fixture matrix.
// Pinned reference: third_party/SVT-AV1 commit
// fd116158a00986d923db8a1fdddd0dbd5fd0e240.
// Calls the C functions directly; no SIMD kernel is copied or used.
// SVT provenance: the borrowed test matrices come from
// third_party/SVT-AV1/test/, copyright Netflix, Inc. and Alliance for Open
// Media, licensed under the BSD 2-Clause Clear License and the Alliance for
// Open Media Patent License 1.0.
#include <stdint.h>
#include <string.h>

#include "definitions.h"
#include "transforms.h"
#include "inv_transforms.h"
#include "full_loop.h"
#include "md_config_process.h"
#include "aom_dsp_rtcd.h"
#include "common_dsp_rtcd.h"

static int g_txqInit = 0;
static Quants g_quants[3];
static Dequants g_dequants[3];

static int bdIndex(int bd) {
    if (bd == 8) return 0;
    if (bd == 10) return 1;
    if (bd == 12) return 2;
    return -1;
}

// The pinned 1D kernels have no public prototype header (SVT tests declare
// them through TxfmCommon.h); declare the exact C signatures here.
void svt_av1_fdct4_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fdct8_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fdct16_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fdct32_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fdct64_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fadst4_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fadst8_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fadst16_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fidentity4_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fidentity8_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fidentity16_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_fidentity32_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_idct4_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_idct8_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_idct16_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_idct32_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_idct64_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iadst4_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iadst8_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iadst16_new(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iidentity4_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iidentity8_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iidentity16_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
void svt_av1_iidentity32_c(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);

static void ensureInit(void) {
    if (g_txqInit) return;
    svt_aom_init_iscan();
    const int bds[3] = {8, 10, 12};
    for (int k = 0; k < 3; ++k) {
        PictureParentControlSet pcs;
        SequenceControlSet scs;
        memset(&pcs, 0, sizeof(pcs));
        memset(&scs, 0, sizeof(scs));
        pcs.frm_hdr.quantization_params.base_q_idx = 0;
        pcs.scs = &scs;
        scs.static_config.sharpness = 0;
        svt_av1_build_quantizer(&pcs, (EbBitDepth)bds[k], 0, 0, 0, 0, 0,
                                 &g_quants[k], &g_dequants[k]);
    }
    g_txqInit = 1;
}

void cusv1_txq_init(void) {
    ensureInit();
}

void cusv1_txq_vendor_fwd2d(int tx_size, int tx_type, const int16_t* input,
                              int stride, int32_t* output) {
    ensureInit();
    int16_t* in = (int16_t*)input;
    uint32_t s = (uint32_t)stride;
    TxType tt = (TxType)tx_type;
    switch (tx_size) {
    case 0: svt_av1_transform_two_d_4x4_c(in, output, s, tt, 8); break;
    case 1: svt_av1_transform_two_d_8x8_c(in, output, s, tt, 8); break;
    case 2: svt_av1_transform_two_d_16x16_c(in, output, s, tt, 8); break;
    case 3: svt_av1_transform_two_d_32x32_c(in, output, s, tt, 8); break;
    case 4: svt_av1_transform_two_d_64x64_c(in, output, s, tt, 8); break;
    case 5: svt_av1_fwd_txfm2d_4x8_c(in, output, s, tt, 8); break;
    case 6: svt_av1_fwd_txfm2d_8x4_c(in, output, s, tt, 8); break;
    case 7: svt_av1_fwd_txfm2d_8x16_c(in, output, s, tt, 8); break;
    case 8: svt_av1_fwd_txfm2d_16x8_c(in, output, s, tt, 8); break;
    case 9: svt_av1_fwd_txfm2d_16x32_c(in, output, s, tt, 8); break;
    case 10: svt_av1_fwd_txfm2d_32x16_c(in, output, s, tt, 8); break;
    case 11: svt_av1_fwd_txfm2d_32x64_c(in, output, s, tt, 8); break;
    case 12: svt_av1_fwd_txfm2d_64x32_c(in, output, s, tt, 8); break;
    case 13: svt_av1_fwd_txfm2d_4x16_c(in, output, s, tt, 8); break;
    case 14: svt_av1_fwd_txfm2d_16x4_c(in, output, s, tt, 8); break;
    case 15: svt_av1_fwd_txfm2d_8x32_c(in, output, s, tt, 8); break;
    case 16: svt_av1_fwd_txfm2d_32x8_c(in, output, s, tt, 8); break;
    case 17: svt_av1_fwd_txfm2d_16x64_c(in, output, s, tt, 8); break;
    case 18: svt_av1_fwd_txfm2d_64x16_c(in, output, s, tt, 8); break;
    default: break;
    }
}

void cusv1_txq_vendor_fwd2d_n2(int tx_size, int tx_type, const int16_t* input,
                                 int stride, int32_t* output) {
    ensureInit();
    int16_t* in = (int16_t*)input;
    uint32_t s = (uint32_t)stride;
    TxType tt = (TxType)tx_type;
    switch (tx_size) {
    case 0: svt_aom_transform_two_d_4x4_N2_c(in, output, s, tt, 8); break;
    case 1: svt_aom_transform_two_d_8x8_N2_c(in, output, s, tt, 8); break;
    case 2: svt_aom_transform_two_d_16x16_N2_c(in, output, s, tt, 8); break;
    case 3: svt_aom_transform_two_d_32x32_N2_c(in, output, s, tt, 8); break;
    case 4: svt_aom_transform_two_d_64x64_N2_c(in, output, s, tt, 8); break;
    case 5: svt_av1_fwd_txfm2d_4x8_N2_c(in, output, s, tt, 8); break;
    case 6: svt_av1_fwd_txfm2d_8x4_N2_c(in, output, s, tt, 8); break;
    case 7: svt_av1_fwd_txfm2d_8x16_N2_c(in, output, s, tt, 8); break;
    case 8: svt_av1_fwd_txfm2d_16x8_N2_c(in, output, s, tt, 8); break;
    case 9: svt_av1_fwd_txfm2d_16x32_N2_c(in, output, s, tt, 8); break;
    case 10: svt_av1_fwd_txfm2d_32x16_N2_c(in, output, s, tt, 8); break;
    case 11: svt_av1_fwd_txfm2d_32x64_N2_c(in, output, s, tt, 8); break;
    case 12: svt_av1_fwd_txfm2d_64x32_N2_c(in, output, s, tt, 8); break;
    case 13: svt_av1_fwd_txfm2d_4x16_N2_c(in, output, s, tt, 8); break;
    case 14: svt_av1_fwd_txfm2d_16x4_N2_c(in, output, s, tt, 8); break;
    case 15: svt_av1_fwd_txfm2d_8x32_N2_c(in, output, s, tt, 8); break;
    case 16: svt_av1_fwd_txfm2d_32x8_N2_c(in, output, s, tt, 8); break;
    case 17: svt_av1_fwd_txfm2d_16x64_N2_c(in, output, s, tt, 8); break;
    case 18: svt_av1_fwd_txfm2d_64x16_N2_c(in, output, s, tt, 8); break;
    default: break;
    }
}

void cusv1_txq_vendor_fwd2d_n4(int tx_size, int tx_type, const int16_t* input,
                                 int stride, int32_t* output) {
    ensureInit();
    int16_t* in = (int16_t*)input;
    uint32_t s = (uint32_t)stride;
    TxType tt = (TxType)tx_type;
    switch (tx_size) {
    case 0: svt_aom_transform_two_d_4x4_N4_c(in, output, s, tt, 8); break;
    case 1: svt_aom_transform_two_d_8x8_N4_c(in, output, s, tt, 8); break;
    case 2: svt_aom_transform_two_d_16x16_N4_c(in, output, s, tt, 8); break;
    case 3: svt_aom_transform_two_d_32x32_N4_c(in, output, s, tt, 8); break;
    case 4: svt_aom_transform_two_d_64x64_N4_c(in, output, s, tt, 8); break;
    case 5: svt_av1_fwd_txfm2d_4x8_N4_c(in, output, s, tt, 8); break;
    case 6: svt_av1_fwd_txfm2d_8x4_N4_c(in, output, s, tt, 8); break;
    case 7: svt_av1_fwd_txfm2d_8x16_N4_c(in, output, s, tt, 8); break;
    case 8: svt_av1_fwd_txfm2d_16x8_N4_c(in, output, s, tt, 8); break;
    case 9: svt_av1_fwd_txfm2d_16x32_N4_c(in, output, s, tt, 8); break;
    case 10: svt_av1_fwd_txfm2d_32x16_N4_c(in, output, s, tt, 8); break;
    case 11: svt_av1_fwd_txfm2d_32x64_N4_c(in, output, s, tt, 8); break;
    case 12: svt_av1_fwd_txfm2d_64x32_N4_c(in, output, s, tt, 8); break;
    case 13: svt_av1_fwd_txfm2d_4x16_N4_c(in, output, s, tt, 8); break;
    case 14: svt_av1_fwd_txfm2d_16x4_N4_c(in, output, s, tt, 8); break;
    case 15: svt_av1_fwd_txfm2d_8x32_N4_c(in, output, s, tt, 8); break;
    case 16: svt_av1_fwd_txfm2d_32x8_N4_c(in, output, s, tt, 8); break;
    case 17: svt_av1_fwd_txfm2d_16x64_N4_c(in, output, s, tt, 8); break;
    case 18: svt_av1_fwd_txfm2d_64x16_N4_c(in, output, s, tt, 8); break;
    default: break;
    }
}

void cusv1_txq_vendor_inv2d(int tx_size, int tx_type, const int32_t* coeff,
                              uint8_t* dst, int stride) {
    ensureInit();
    TxfmParam p;
    memset(&p, 0, sizeof(p));
    p.tx_size = (TxSize)tx_size;
    p.tx_type = (TxType)tx_type;
    p.bd = 8;
    p.eob = av1_get_max_eob((TxSize)tx_size);
    p.lossless = 0;
    svt_av1_inv_txfm_add_c((const TranLow*)coeff, dst, stride, dst, stride, &p);
}

void cusv1_txq_vendor_quant(int bd, int qindex, int tx_size, const int32_t* coeff,
                              int32_t* qcoeff, int32_t* dqcoeff, uint16_t* eob) {
    ensureInit();
    const int bi = bdIndex(bd);
    if (bi < 0) return;
    const TxSize ts = (TxSize)tx_size;
    const int n_coeffs = av1_get_max_eob(ts);
    const ScanOrder* const sc = get_scan_order(ts, DCT_DCT);
    const int16_t* zbin = g_quants[bi].y_zbin[qindex];
    const int16_t* round = g_quants[bi].y_round_fp[qindex];
    const int16_t* quant = g_quants[bi].y_quant_fp[qindex];
    const int16_t* quant_shift = g_quants[bi].y_quant_shift[qindex];
    const int16_t* dequant = g_dequants[bi].y_dequant_qtx[qindex];
    const int log_scale = av1_get_tx_scale_tab[ts];
    if (bd == 8) {
        if (log_scale == 0) {
            svt_av1_quantize_fp_c(coeff, n_coeffs, zbin, round, quant, quant_shift,
                                   qcoeff, dqcoeff, dequant, eob, sc->scan, sc->iscan);
        } else if (log_scale == 1) {
            svt_av1_quantize_fp_32x32_c(coeff, n_coeffs, zbin, round, quant, quant_shift,
                                         qcoeff, dqcoeff, dequant, eob, sc->scan, sc->iscan);
        } else {
            svt_av1_quantize_fp_64x64_c(coeff, n_coeffs, zbin, round, quant, quant_shift,
                                         qcoeff, dqcoeff, dequant, eob, sc->scan, sc->iscan);
        }
    } else {
        svt_av1_highbd_quantize_fp_c(coeff, n_coeffs, zbin, round, quant, quant_shift,
                                       qcoeff, dqcoeff, dequant, eob, sc->scan, sc->iscan,
                                       (int16_t)log_scale);
    }
}

void cusv1_txq_vendor_fwd1d(int type, int cos_bit, const int32_t* input, int32_t* output) {
    const int8_t sr[12] = {20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20};
    const int8_t cb = (int8_t)cos_bit;
    switch (type) {
    case 0: svt_av1_fdct4_new(input, output, cb, sr); break;
    case 1: svt_av1_fdct8_new(input, output, cb, sr); break;
    case 2: svt_av1_fdct16_new(input, output, cb, sr); break;
    case 3: svt_av1_fdct32_new(input, output, cb, sr); break;
    case 4: svt_av1_fdct64_new(input, output, cb, sr); break;
    case 5: svt_av1_fadst4_new(input, output, cb, sr); break;
    case 6: svt_av1_fadst8_new(input, output, cb, sr); break;
    case 7: svt_av1_fadst16_new(input, output, cb, sr); break;
    case 8: svt_av1_fidentity4_c(input, output, cb, sr); break;
    case 9: svt_av1_fidentity8_c(input, output, cb, sr); break;
    case 10: svt_av1_fidentity16_c(input, output, cb, sr); break;
    case 11: svt_av1_fidentity32_c(input, output, cb, sr); break;
    default: break;
    }
}

void cusv1_txq_vendor_inv1d(int type, int cos_bit, const int32_t* input, int32_t* output) {
    const int8_t sr[12] = {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
    const int8_t cb = (int8_t)cos_bit;
    switch (type) {
    case 0: svt_av1_idct4_new(input, output, cb, sr); break;
    case 1: svt_av1_idct8_new(input, output, cb, sr); break;
    case 2: svt_av1_idct16_new(input, output, cb, sr); break;
    case 3: svt_av1_idct32_new(input, output, cb, sr); break;
    case 4: svt_av1_idct64_new(input, output, cb, sr); break;
    case 5: svt_av1_iadst4_new(input, output, cb, sr); break;
    case 6: svt_av1_iadst8_new(input, output, cb, sr); break;
    case 7: svt_av1_iadst16_new(input, output, cb, sr); break;
    case 8: svt_av1_iidentity4_c(input, output, cb, sr); break;
    case 9: svt_av1_iidentity8_c(input, output, cb, sr); break;
    case 10: svt_av1_iidentity16_c(input, output, cb, sr); break;
    case 11: svt_av1_iidentity32_c(input, output, cb, sr); break;
    default: break;
    }
}

void cusv1_txq_vendor_fwht(const int16_t* input, int stride, int32_t* output) {
    svt_av1_fwht4x4_c((int16_t*)input, output, (uint32_t)stride);
}

void cusv1_txq_vendor_scan(int tx_size, int tx_type, int16_t* scan, int16_t* iscan) {
    ensureInit();
    const TxSize ts = (TxSize)tx_size;
    const ScanOrder* const sc = get_scan_order(ts, (TxType)tx_type);
    const int n = av1_get_max_eob(ts);
    memcpy(scan, sc->scan, (size_t)n * sizeof(int16_t));
    memcpy(iscan, sc->iscan, (size_t)n * sizeof(int16_t));
}

void cusv1_txq_vendor_levels(const int32_t* coeff, int width, int height, uint8_t* levels) {
    ensureInit();
    svt_av1_txb_init_levels_c((const TranLow*)coeff, width, height, levels);
}
