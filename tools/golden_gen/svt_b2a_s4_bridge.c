// Test-only compiled-vendor S=4 luma full-walk bridge (Slice B2a).
// Pinned reference: third_party/SVT-AV1 commit
// fd116158a00986d923db8a1fdddd0dbd5fd0e240.
// This file includes pinned vendor prediction and entropy sources directly
// and links pinned vendor transform/quant/rate objects.
// No production CuSV1 code is used to produce expected values.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c"
#include "../../third_party/SVT-AV1/Source/Lib/Codec/enc_intra_prediction.c"

#include "full_loop.h"
#include "md_config_process.h"
#include "rd_cost.h"
#include "svt_threads.h"

// RTCD bindings for the vendor intra predictor helpers (the remaining RTCD
// bindings live in intra_stage_rtcd.c).
void (*svt_av1_filter_intra_predictor)(uint8_t* dst, ptrdiff_t stride, TxSize tx_size,
                                        const uint8_t* above, const uint8_t* left,
                                        int32_t mode) = svt_av1_filter_intra_predictor_c;
void (*svt_av1_filter_intra_edge)(uint8_t* p, int32_t sz, int32_t strength) =
    svt_av1_filter_intra_edge_c;
void (*svt_av1_upsample_intra_edge)(uint8_t* p, int32_t sz) = svt_av1_upsample_intra_edge_c;
void (*svt_av1_dr_prediction_z1)(uint8_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                   const uint8_t* above, const uint8_t* left,
                                   int32_t upsample_above, int32_t dx, int32_t dy) =
    svt_av1_dr_prediction_z1_c;
void (*svt_av1_dr_prediction_z2)(uint8_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                   const uint8_t* above, const uint8_t* left,
                                   int32_t upsample_above, int32_t upsample_left, int32_t dx,
                                   int32_t dy) = svt_av1_dr_prediction_z2_c;
void (*svt_av1_dr_prediction_z3)(uint8_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                   const uint8_t* above, const uint8_t* left,
                                   int32_t upsample_left, int32_t dx, int32_t dy) =
    svt_av1_dr_prediction_z3_c;
void (*svt_av1_highbd_dr_prediction_z1)(uint16_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                           const uint16_t* above, const uint16_t* left,
                                           int32_t upsample_above, int32_t dx, int32_t dy,
                                           int32_t bd) = svt_av1_highbd_dr_prediction_z1_c;
void (*svt_av1_highbd_dr_prediction_z2)(uint16_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                           const uint16_t* above, const uint16_t* left,
                                           int32_t upsample_above, int32_t upsample_left,
                                           int32_t dx, int32_t dy, int32_t bd) =
    svt_av1_highbd_dr_prediction_z2_c;
void (*svt_av1_highbd_dr_prediction_z3)(uint16_t* dst, ptrdiff_t stride, int32_t bw, int32_t bh,
                                           const uint16_t* above, const uint16_t* left,
                                           int32_t upsample_left, int32_t dx, int32_t dy,
                                           int32_t bd) = svt_av1_highbd_dr_prediction_z3_c;
void (*svt_av1_filter_intra_edge_high)(uint16_t* p, int32_t sz, int32_t strength) =
    svt_av1_filter_intra_edge_high_c;

void svt_aom_init_intra_predictors_internal(void);

void svt_run_once(OnceType* once_control, OnceFn init_routine) {
    InitOnceExecuteOnce(once_control, init_routine, NULL, NULL);
}

// Verbatim vendor table/helpers from mode_decision.c and inter_prediction.c
// that are small enough not to pull the whole mode-decision object:
//   mode_decision.c:71-84 svt_av1_is_lossless_segment
//   mode_decision.c:108-120 svt_aom_filter_intra_allowed_bsize/allowed
//   inter_prediction.c:32-34 div_mult
const int div_mult[32] = {0,    16384, 8192, 5461, 4096, 3276, 2730, 2340, 2048, 1820, 1638,
                            1489, 1365,  1260, 1170, 1092, 1024, 963,  910,  862,  819,  780,
                            744,  712,   682,  655,  630,  606,  585,  564,  546,  528};

bool svt_av1_is_lossless_segment(PictureControlSet* pcs, int8_t segment_id) {
    FrameHeader* frm_hdr = &pcs->ppcs->frm_hdr;
    if (frm_hdr->segmentation_params.segmentation_enabled) {
        return pcs->lossless[segment_id];
    }
    return pcs->lossless[0];
}

int svt_aom_filter_intra_allowed_bsize(BlockSize bs) {
    if (!CONFIG_ENABLE_FILTER_INTRA) {
        return 0;
    }
    return block_size_wide[bs] <= 32 && block_size_high[bs] <= 32;
}

int svt_aom_filter_intra_allowed(uint8_t enable_filter_intra, BlockSize bsize,
                                  uint8_t palette_size, uint32_t mode) {
    if (!CONFIG_ENABLE_FILTER_INTRA) {
        return 0;
    }
    return enable_filter_intra && mode == DC_PRED && palette_size == 0 &&
        svt_aom_filter_intra_allowed_bsize(bsize);
}

#define B2A_MI_STRIDE 32
#define B2A_MI_ROWS 32
#define B2A_VENDOR_BITS 32768

static PictureControlSet g_pcs;
static PictureParentControlSet g_ppcs;
static SequenceControlSet g_scs;
static EncodeContext g_enc;
static FRAME_CONTEXT g_fc;
static FRAME_CONTEXT g_fc_init;
static MdRateEstimationContext g_rate_ctx;
static ModeDecisionCandidate g_cand;
static ModeDecisionCandidateBuffer g_cand_bf;

static MbModeInfo g_leaf_mi[64];
static MbModeInfo* g_mi_grid[B2A_MI_STRIDE * B2A_MI_ROWS];
static MacroBlockD g_leaf_xd[64];
static BlkStruct g_leaf_blk[64];
static EcBlkStruct g_leaf_ec_blk[64];
static ModeDecisionContext g_leaf_ctx[64];
static BlockGeom g_leaf_geom[64];

static uint8_t g_na_part_above[64];
static uint8_t g_na_part_left[64];
static NeighborArrayUnit g_na_part;
static uint8_t g_na_luma_above[64];
static uint8_t g_na_luma_left[64];
static NeighborArrayUnit g_na_luma;

static EntropyCodingContext g_ec_ctx;
static AomWriter g_writer;
static uint8_t g_bitstream[B2A_VENDOR_BITS];

static uint8_t g_src_y[64 * 64];
static uint8_t g_recon_y[64 * 64];
static int g_modes[64];
static int g_deltas[64];
static int g_tx_types[64];
static int g_top_ctx[64];
static int g_left_ctx[64];
static int g_above_mode[64];
static int g_left_mode[64];
static int g_n_top[64];
static int g_n_tr[64];
static int g_n_left[64];
static int g_n_bl[64];
static uint32_t g_rates[64];
static uint64_t g_dists[64];
static uint64_t g_costs[64];
static uint16_t g_eobs[64];
static int32_t g_qcoeff[64][4096];
static uint8_t g_recon_blk[64][4096];
static uint32_t g_cdf_hash[64];
static uint32_t g_na_hash[64];
static uint32_t g_final_cdf_hash = 0;
static uint32_t g_final_na_hash = 0;
static uint32_t g_bitstream_hash = 0;
static int g_bitstream_len = 0;
static int g_run_ok = -1;

static uint32_t fnv32_update(uint32_t h, const void* data, size_t bytes) {
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0; i < bytes; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static uint32_t hash_cdfs_vendor(void) {
    uint32_t h = 2166136261u;
    h = fnv32_update(h, g_fc.kf_y_cdf, sizeof(g_fc.kf_y_cdf));
    h = fnv32_update(h, g_fc.angle_delta_cdf, sizeof(g_fc.angle_delta_cdf));
    h = fnv32_update(h, g_fc.filter_intra_cdfs, sizeof(g_fc.filter_intra_cdfs));
    h = fnv32_update(h, g_fc.partition_cdf, sizeof(g_fc.partition_cdf));
    h = fnv32_update(h, g_fc.skip_cdfs, sizeof(g_fc.skip_cdfs));
    h = fnv32_update(h, g_fc.txb_skip_cdf, sizeof(g_fc.txb_skip_cdf));
    h = fnv32_update(h, g_fc.dc_sign_cdf, sizeof(g_fc.dc_sign_cdf));
    h = fnv32_update(h, g_fc.coeff_base_eob_cdf, sizeof(g_fc.coeff_base_eob_cdf));
    h = fnv32_update(h, g_fc.coeff_base_cdf, sizeof(g_fc.coeff_base_cdf));
    h = fnv32_update(h, g_fc.coeff_br_cdf, sizeof(g_fc.coeff_br_cdf));
    h = fnv32_update(h, g_fc.eob_extra_cdf, sizeof(g_fc.eob_extra_cdf));
    h = fnv32_update(h, g_fc.eob_flag_cdf16, sizeof(g_fc.eob_flag_cdf16));
    h = fnv32_update(h, g_fc.eob_flag_cdf32, sizeof(g_fc.eob_flag_cdf32));
    h = fnv32_update(h, g_fc.eob_flag_cdf64, sizeof(g_fc.eob_flag_cdf64));
    h = fnv32_update(h, g_fc.eob_flag_cdf128, sizeof(g_fc.eob_flag_cdf128));
    h = fnv32_update(h, g_fc.eob_flag_cdf256, sizeof(g_fc.eob_flag_cdf256));
    h = fnv32_update(h, g_fc.eob_flag_cdf512, sizeof(g_fc.eob_flag_cdf512));
    h = fnv32_update(h, g_fc.eob_flag_cdf1024, sizeof(g_fc.eob_flag_cdf1024));
    h = fnv32_update(h, g_fc.intra_ext_tx_cdf, sizeof(g_fc.intra_ext_tx_cdf));
    return h;
}

static uint32_t hash_na_vendor(void) {
    uint32_t h = 2166136261u;
    h = fnv32_update(h, g_na_luma_above, sizeof(g_na_luma_above));
    h = fnv32_update(h, g_na_luma_left, sizeof(g_na_luma_left));
    h = fnv32_update(h, g_na_part_above, sizeof(g_na_part_above));
    h = fnv32_update(h, g_na_part_left, sizeof(g_na_part_left));
    return h;
}

static int b2a_luma_tx_type(int mode, TxSize tx_size) {
    static const uint8_t lut[13] = {DCT_DCT, ADST_DCT, DCT_ADST, DCT_DCT, ADST_ADST,
                                      ADST_DCT, DCT_ADST, DCT_ADST, ADST_DCT, ADST_ADST,
                                      ADST_DCT, DCT_ADST, ADST_ADST};
    if (tx_size == TX_32X32 || tx_size == TX_64X64) return DCT_DCT;
    return (int)lut[mode];
}

static void b2a_zorder(int size, int x0, int y0, int grid, int* out, int* n) {
    if (size == 1) {
        out[(*n)++] = y0 * grid + x0;
        return;
    }
    const int h = size / 2;
    b2a_zorder(h, x0, y0, grid, out, n);
    b2a_zorder(h, x0 + h, y0, grid, out, n);
    b2a_zorder(h, x0, y0 + h, grid, out, n);
    b2a_zorder(h, x0 + h, y0 + h, grid, out, n);
}

static void b2a_predict(const MacroBlockD* xd, uint8_t* dst, int n_top, int n_tr, int n_left,
                         int n_bl, uint8_t al, const uint8_t* above, const uint8_t* left,
                         int mode, int delta, TxSize tx_size) {
    uint8_t above_data[2 * 64 + 48];
    uint8_t left_data[2 * 64 + 48];
    memset(above_data, 0x80, sizeof(above_data));
    memset(left_data, 0x80, sizeof(left_data));
    uint8_t* above_row = above_data + 32;
    uint8_t* left_col = left_data + 32;
    for (int i = 0; i < n_top + n_tr; ++i) above_row[i] = above[i];
    for (int i = 0; i < n_left + n_bl; ++i) left_col[i] = left[i];
    above_row[-1] = al;
    left_col[-1] = al;
    build_intra_predictors(xd, above_row, left_col, dst, tx_size_wide[tx_size],
                            (PredictionMode)mode, delta, FILTER_INTRA_MODES, tx_size, 0, n_top,
                            n_tr, n_left, n_bl, 0);
}

static void init_once(void) {
    static int ready = 0;
    if (ready) return;
    memset(&g_pcs, 0, sizeof(g_pcs));
    memset(&g_ppcs, 0, sizeof(g_ppcs));
    memset(&g_scs, 0, sizeof(g_scs));
    memset(&g_enc, 0, sizeof(g_enc));
    memset(&g_fc, 0, sizeof(g_fc));
    memset(&g_fc_init, 0, sizeof(g_fc_init));
    memset(&g_rate_ctx, 0, sizeof(g_rate_ctx));
    memset(&g_cand, 0, sizeof(g_cand));
    memset(&g_cand_bf, 0, sizeof(g_cand_bf));
    memset(g_leaf_mi, 0, sizeof(g_leaf_mi));
    memset(g_mi_grid, 0, sizeof(g_mi_grid));
    memset(g_leaf_xd, 0, sizeof(g_leaf_xd));
    memset(g_leaf_blk, 0, sizeof(g_leaf_blk));
    memset(g_leaf_ec_blk, 0, sizeof(g_leaf_ec_blk));
    memset(g_leaf_ctx, 0, sizeof(g_leaf_ctx));
    memset(g_leaf_geom, 0, sizeof(g_leaf_geom));
    memset(&g_ec_ctx, 0, sizeof(g_ec_ctx));
    memset(&g_writer, 0, sizeof(g_writer));
    memset(g_bitstream, 0, sizeof(g_bitstream));

    svt_aom_init_intra_predictors_internal();
    svt_aom_build_tx_org();
    svt_aom_init_iscan();

    g_scs.enc_ctx = &g_enc;
    g_scs.static_config.sharpness = 0;
    g_scs.encoder_bit_depth = 8;
    g_scs.seq_header.filter_intra_level = 0;
    g_scs.seq_header.enable_intra_edge_filter = 1;
    g_scs.sb_size = 64;

    g_ppcs.scs = &g_scs;
    g_ppcs.slice_type = I_SLICE;
    g_ppcs.aligned_width = 64;
    g_ppcs.aligned_height = 64;
    g_ppcs.frame_width = 64;
    g_ppcs.frame_height = 64;
    g_ppcs.frm_hdr.allow_screen_content_tools = 0;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    g_ppcs.frm_hdr.skip_mode_params.skip_mode_flag = 0;
    g_ppcs.frm_hdr.quantization_params.base_q_idx = 100;
    g_ppcs.frm_hdr.quantization_params.using_qmatrix = 0;
    g_ppcs.frm_hdr.reduced_tx_set = 1;

    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.slice_type = I_SLICE;
    g_pcs.mi_grid_base = g_mi_grid;
    g_pcs.mi_stride = B2A_MI_STRIDE;

    svt_av1_build_quantizer(&g_ppcs, EB_EIGHT_BIT, 0, 0, 0, 0, 0, &g_enc.quants_8bit,
                             &g_enc.deq_8bit);
    g_fc_init = (FRAME_CONTEXT){0};
    svt_aom_init_mode_probs(&g_fc_init);
    svt_av1_default_coef_probs(&g_fc_init, 100);
    svt_aom_estimate_coefficients_rate(&g_rate_ctx, &g_fc_init);
    svt_aom_estimate_syntax_rate(&g_rate_ctx, true, 0, 0, 0, 0, &g_fc_init);
    g_fc = g_fc_init;

    g_na_part.top_array = g_na_part_above;
    g_na_part.left_array = g_na_part_left;
    g_na_part.top_array_size = sizeof(g_na_part_above);
    g_na_part.left_array_size = sizeof(g_na_part_left);
    g_na_part.unit_size = 1;
    g_na_part.granularity_log2 = 0;
    memset(g_na_part_above, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_part_above));
    memset(g_na_part_left, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_part_left));

    g_na_luma.top_array = g_na_luma_above;
    g_na_luma.left_array = g_na_luma_left;
    g_na_luma.top_array_size = sizeof(g_na_luma_above);
    g_na_luma.left_array_size = sizeof(g_na_luma_left);
    g_na_luma.unit_size = 1;
    g_na_luma.granularity_log2 = 0;
    memset(g_na_luma_above, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_luma_above));
    memset(g_na_luma_left, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_luma_left));

    g_writer.ec.buf = g_bitstream;
    svt_od_ec_enc_reset(&g_writer.ec);
    g_writer.allow_update_cdf = 1;
    g_writer.pos = 0;

    ready = 1;
}

void cusv1_b2a_init(void) {
    init_once();
}

static int b2a_bsize_from_B(int B) {
    switch (B) {
    case 8: return BLOCK_8X8;
    case 16: return BLOCK_16X16;
    case 32: return BLOCK_32X32;
    case 64: return BLOCK_64X64;
    default: return BLOCK_8X8;
    }
}

static TxSize b2a_txsize_from_B(int B) {
    switch (B) {
    case 8: return TX_8X8;
    case 16: return TX_16X16;
    case 32: return TX_32X32;
    case 64: return TX_64X64;
    default: return TX_8X8;
    }
}

static uint32_t b2a_variance(int B, const uint8_t* src, const uint8_t* pred, uint32_t* sse) {
    switch (B) {
    case 8: return svt_aom_variance8x8_c(src, 8, pred, 8, sse);
    case 16: return svt_aom_variance16x16_c(src, 16, pred, 16, sse);
    case 32: return svt_aom_variance32x32_c(src, 32, pred, 32, sse);
    case 64: return svt_aom_variance64x64_c(src, 64, pred, 64, sse);
    default: return svt_aom_variance8x8_c(src, 8, pred, 8, sse);
    }
}

int cusv1_b2a_run(int S, const uint8_t* src_y) {
    init_once();
    const int B = 2 * S;
    const int grid = 64 / B;
    const int nb = grid * grid;
    const TxSize tx_size = b2a_txsize_from_B(B);
    const BlockSize leaf_bsize = (BlockSize)b2a_bsize_from_B(B);
    const int mi_size = B / 4;

    memcpy(g_src_y, src_y, sizeof(g_src_y));
    memset(g_recon_y, 0, sizeof(g_recon_y));
    memset(g_modes, 0, sizeof(g_modes));
    memset(g_deltas, 0, sizeof(g_deltas));
    memset(g_tx_types, 0, sizeof(g_tx_types));
    memset(g_top_ctx, 0, sizeof(g_top_ctx));
    memset(g_left_ctx, 0, sizeof(g_left_ctx));
    memset(g_above_mode, 0, sizeof(g_above_mode));
    memset(g_left_mode, 0, sizeof(g_left_mode));
    memset(g_n_top, 0, sizeof(g_n_top));
    memset(g_n_tr, 0, sizeof(g_n_tr));
    memset(g_n_left, 0, sizeof(g_n_left));
    memset(g_n_bl, 0, sizeof(g_n_bl));
    memset(g_rates, 0, sizeof(g_rates));
    memset(g_dists, 0, sizeof(g_dists));
    memset(g_costs, 0, sizeof(g_costs));
    memset(g_eobs, 0, sizeof(g_eobs));
    memset(g_qcoeff, 0, sizeof(g_qcoeff));
    memset(g_recon_blk, 0, sizeof(g_recon_blk));
    memset(g_cdf_hash, 0, sizeof(g_cdf_hash));
    memset(g_na_hash, 0, sizeof(g_na_hash));
    memset(g_mi_grid, 0, sizeof(g_mi_grid));
    memset(g_leaf_mi, 0, sizeof(g_leaf_mi));
    memset(g_leaf_blk, 0, sizeof(g_leaf_blk));
    memset(g_leaf_ec_blk, 0, sizeof(g_leaf_ec_blk));
    memset(g_leaf_ctx, 0, sizeof(g_leaf_ctx));
    memset(g_leaf_xd, 0, sizeof(g_leaf_xd));
    memset(g_leaf_geom, 0, sizeof(g_leaf_geom));
    memset(g_na_part_above, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_part_above));
    memset(g_na_part_left, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_part_left));
    memset(g_na_luma_above, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_luma_above));
    memset(g_na_luma_left, (int)INVALID_NEIGHBOR_DATA, sizeof(g_na_luma_left));
    memset(&g_ec_ctx, 0, sizeof(g_ec_ctx));
    g_fc = g_fc_init;
    g_writer.ec.buf = g_bitstream;
    svt_od_ec_enc_reset(&g_writer.ec);
    g_writer.allow_update_cdf = 1;
    g_writer.pos = 0;
    g_ec_ctx.coded_area_sb = 0;

    int zord[64] = {0};
    int zn = 0;
    b2a_zorder(grid, 0, 0, grid, zord, &zn);
    int zpos[64] = {0};
    for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;

    const uint64_t lambda = 34860u;
    const ScanOrder* const scan_order = get_scan_order(tx_size, DCT_DCT);
    const int16_t* const scan = scan_order->scan;
    const int16_t* const iscan = scan_order->iscan;

    const PartitionType root_part = (B < 64) ? PARTITION_SPLIT : PARTITION_NONE;
    encode_partition_av1(&g_pcs, &g_fc, &g_writer, BLOCK_64X64, root_part, 0, 0, &g_na_part);

    for (int zi = 0; zi < zn; ++zi) {
        const int bidx = zord[zi];
        const int by = bidx / grid;
        const int bx = bidx % grid;
        const int px = bx * B;
        const int py = by * B;
        const int mi_row = py / 4;
        const int mi_col = px / 4;

        const int hasTop = by > 0;
        const int hasLeft = bx > 0;
        const int nTop = hasTop ? B : 0;
        const int nTr = (hasTop && bx + 1 < grid) ? B : 0;
        const int nLeft = hasLeft ? B : 0;
        const int bl_idx = (by + 1) * grid + (bx - 1);
        const int nBl = (hasLeft && by + 1 < grid && zpos[bl_idx] < zpos[bidx]) ? B : 0;

        uint8_t above[128] = {0};
        uint8_t left[128] = {0};
        if (hasTop) {
            for (int i = 0; i < B + nTr; ++i) above[i] = g_recon_y[(py - 1) * 64 + px + i];
        }
        if (hasLeft) {
            for (int i = 0; i < B + nBl; ++i) left[i] = g_recon_y[(py + i) * 64 + px - 1];
        }
        const uint8_t aboveLeft = (hasTop && hasLeft) ? g_recon_y[(py - 1) * 64 + px - 1] : 0;
        const int aboveMode = hasTop ? g_modes[(by - 1) * grid + bx] : DC_PRED;
        const int leftMode = hasLeft ? g_modes[by * grid + bx - 1] : DC_PRED;

        MbModeInfo* above_mi = hasTop ? &g_leaf_mi[(by - 1) * grid + bx] : NULL;
        MbModeInfo* left_mi = hasLeft ? &g_leaf_mi[by * grid + bx - 1] : NULL;
        MacroBlockD* xd = &g_leaf_xd[bidx];
        xd->up_available = (int8_t)hasTop;
        xd->left_available = (int8_t)hasLeft;
        xd->mi_stride = B2A_MI_STRIDE;
        xd->mi = &g_mi_grid[mi_row * B2A_MI_STRIDE + mi_col];
        xd->above_mbmi = above_mi;
        xd->left_mbmi = left_mi;
        xd->bsize = leaf_bsize;
        xd->mi_row = mi_row;
        xd->mi_col = mi_col;
        xd->tile.mi_col_end = 16;
        xd->tile.mi_row_end = 16;

        uint8_t top_ctx = 0, left_ctx = 0;
        svt_aom_get_kf_y_mode_ctx(xd, &top_ctx, &left_ctx);
        g_top_ctx[bidx] = top_ctx;
        g_left_ctx[bidx] = left_ctx;
        g_above_mode[bidx] = aboveMode;
        g_left_mode[bidx] = leftMode;
        g_n_top[bidx] = nTop;
        g_n_tr[bidx] = nTr;
        g_n_left[bidx] = nLeft;
        g_n_bl[bidx] = nBl;

        BlockGeom* geom = &g_leaf_geom[bidx];
        geom->sq_size = (uint8_t)B;
        geom->bwidth = (uint8_t)B;
        geom->bheight = (uint8_t)B;
        geom->bwidth_uv = (uint8_t)(B / 2);
        geom->bheight_uv = (uint8_t)(B / 2);
        geom->bsize = leaf_bsize;
        geom->bsize_uv = (B == 8) ? BLOCK_4X4 : (B == 16) ? BLOCK_8X8 : (B == 32) ? BLOCK_16X16 : BLOCK_32X32;

        ModeDecisionContext* c = &g_leaf_ctx[bidx];
        c->md_rate_est_ctx = &g_rate_ctx;
        c->blk_ptr = &g_leaf_blk[bidx];
        c->blk_geom = geom;
        c->blk_org_x = px;
        c->blk_org_y = py;
        c->round_origin_x = px;
        c->round_origin_y = py;
        c->hbd_md = 0;
        c->has_uv = 0;
        c->skip_mode_ctx = 0;
        c->is_inter_ctx = 0;
        c->approx_inter_rate = 0;
        c->rdoq_ctrls.enabled = 0;
        c->coeff_shaving_ctrls.enabled = 0;
        c->rate_est_ctrls.update_skip_ctx_dc_sign_ctx = false;
        c->shape = (Part)PARTITION_NONE;
        c->intra_luma_top_ctx = top_ctx;
        c->intra_luma_left_ctx = left_ctx;

        uint8_t src_blk[4096];
        memset(src_blk, 0, sizeof(src_blk));
        for (int y = 0; y < B; ++y)
            for (int x = 0; x < B; ++x) src_blk[y * B + x] = g_src_y[(py + y) * 64 + px + x];

        uint8_t best_pred[4096];
        memset(best_pred, 0, sizeof(best_pred));
        int best_mode = 0;
        int best_delta = 0;
        uint32_t best_rate = 0;
        uint64_t best_dist = 0;
        uint64_t best_cost = 0;
        int have_best = 0;
        for (int m = 0; m <= 12; ++m) {
            const int directional = (m >= V_PRED && m <= D67_PRED);
            const int delta_count = directional ? 7 : 1;
            for (int dc = 0; dc < delta_count; ++dc) {
                const int delta = directional ? (dc - MAX_ANGLE_DELTA) : 0;
                uint8_t pred[4096];
                memset(pred, 0, sizeof(pred));
                b2a_predict(xd, pred, nTop, nTr, nLeft, nBl, aboveLeft, above, left, m, delta,
                             tx_size);
                uint32_t sse = 0;
                const uint32_t variance = b2a_variance(B, src_blk, pred, &sse);
                const uint64_t dist = (uint64_t)variance << 4;
                memset(&g_cand, 0, sizeof(g_cand));
                g_cand.block_mi.mode = (PredictionMode)m;
                g_cand.block_mi.angle_delta[PLANE_TYPE_Y] = (int8_t)delta;
                g_cand.block_mi.angle_delta[PLANE_TYPE_UV] = 0;
                g_cand.block_mi.filter_intra_mode = FILTER_INTRA_MODES;
                g_cand.block_mi.use_intrabc = 0;
                g_cand.palette_info = NULL;
                g_cand.palette_size[0] = 0;
                g_cand.palette_size[1] = 0;
                memset(&g_cand_bf, 0, sizeof(g_cand_bf));
                g_cand_bf.cand = &g_cand;
                const uint64_t cost = svt_aom_intra_fast_cost(&g_pcs, c, &g_cand_bf, lambda, dist);
                if (!have_best || (int64_t)cost < (int64_t)best_cost) {
                    have_best = 1;
                    best_mode = m;
                    best_delta = delta;
                    best_rate = (uint32_t)g_cand_bf.fast_luma_rate;
                    best_dist = dist;
                    best_cost = cost;
                    memcpy(best_pred, pred, sizeof(best_pred));
                }
            }
        }

        g_modes[bidx] = best_mode;
        g_deltas[bidx] = best_delta;
        const int tx_type = b2a_luma_tx_type(best_mode, tx_size);
        g_tx_types[bidx] = tx_type;
        g_rates[bidx] = best_rate;
        g_dists[bidx] = best_dist;
        g_costs[bidx] = best_cost;

        int16_t residual[4096];
        memset(residual, 0, sizeof(residual));
        for (int i = 0; i < B * B; ++i)
            residual[i] = (int16_t)((int)src_blk[i] - (int)best_pred[i]);
        int32_t coeff[4096];
        int32_t qc[4096];
        int32_t dq[4096];
        memset(coeff, 0, sizeof(coeff));
        memset(qc, 0, sizeof(qc));
        memset(dq, 0, sizeof(dq));
        uint16_t eob = 0;
        if (B == 8) {
            svt_av1_transform_two_d_8x8_c(residual, coeff, 8, (TxType)tx_type, 8);
            svt_av1_quantize_fp_c(coeff, 64, g_enc.quants_8bit.y_zbin[100],
                                   g_enc.quants_8bit.y_round_fp[100],
                                   g_enc.quants_8bit.y_quant_fp[100],
                                   g_enc.quants_8bit.y_quant_shift[100], qc, dq,
                                   g_enc.deq_8bit.y_dequant_qtx[100], &eob, scan, iscan);
        } else if (B == 16) {
            svt_av1_transform_two_d_16x16_c(residual, coeff, 16, (TxType)tx_type, 8);
            svt_av1_quantize_fp_c(coeff, 256, g_enc.quants_8bit.y_zbin[100],
                                   g_enc.quants_8bit.y_round_fp[100],
                                   g_enc.quants_8bit.y_quant_fp[100],
                                   g_enc.quants_8bit.y_quant_shift[100], qc, dq,
                                   g_enc.deq_8bit.y_dequant_qtx[100], &eob, scan, iscan);
        } else if (B == 32) {
            svt_av1_transform_two_d_32x32_c(residual, coeff, 32, (TxType)tx_type, 8);
            svt_av1_quantize_fp_32x32_c(coeff, 1024, g_enc.quants_8bit.y_zbin[100],
                                          g_enc.quants_8bit.y_round_fp[100],
                                          g_enc.quants_8bit.y_quant_fp[100],
                                          g_enc.quants_8bit.y_quant_shift[100], qc, dq,
                                          g_enc.deq_8bit.y_dequant_qtx[100], &eob, scan, iscan);
        } else {
            svt_av1_transform_two_d_64x64_c(residual, coeff, 64, (TxType)tx_type, 8);
            int32_t tok[1024];
            memset(tok, 0, sizeof(tok));
            for (int r = 0; r < 32; ++r)
                for (int cc = 0; cc < 32; ++cc) tok[r * 32 + cc] = coeff[r * 64 + cc];
            svt_av1_quantize_fp_64x64_c(tok, 1024, g_enc.quants_8bit.y_zbin[100],
                                          g_enc.quants_8bit.y_round_fp[100],
                                          g_enc.quants_8bit.y_quant_fp[100],
                                          g_enc.quants_8bit.y_quant_shift[100], qc, dq,
                                          g_enc.deq_8bit.y_dequant_qtx[100], &eob, scan, iscan);
        }
        g_eobs[bidx] = eob;
        memcpy(g_qcoeff[bidx], qc, (size_t)B * B * sizeof(int32_t));

        uint8_t rec[4096];
        memset(rec, 0, sizeof(rec));
        memcpy(rec, best_pred, (size_t)B * B);
        TxfmParam tp;
        memset(&tp, 0, sizeof(tp));
        tp.tx_size = tx_size;
        tp.tx_type = (TxType)tx_type;
        tp.bd = 8;
        tp.eob = eob;
        tp.lossless = 0;
        svt_av1_inv_txfm_add_c((const TranLow*)dq, rec, B, rec, B, &tp);
        memcpy(g_recon_blk[bidx], rec, (size_t)B * B);
        for (int y = 0; y < B; ++y)
            for (int x = 0; x < B; ++x) g_recon_y[(py + y) * 64 + px + x] = rec[y * B + x];

        MbModeInfo* mi = &g_leaf_mi[bidx];
        mi->bsize = leaf_bsize;
        mi->block_mi.mode = (PredictionMode)best_mode;
        mi->block_mi.angle_delta[PLANE_TYPE_Y] = (int8_t)best_delta;
        mi->block_mi.angle_delta[PLANE_TYPE_UV] = 0;
        mi->block_mi.filter_intra_mode = FILTER_INTRA_MODES;
        mi->block_mi.use_intrabc = 0;
        mi->block_mi.skip = 0;
        mi->block_mi.tx_depth = 0;
        for (int dr = 0; dr < mi_size; ++dr)
            for (int dc = 0; dc < mi_size; ++dc)
                g_mi_grid[(mi_row + dr) * B2A_MI_STRIDE + (mi_col + dc)] = mi;

        EcBlkStruct* eb = &g_leaf_ec_blk[bidx];
        eb->av1xd = xd;
        eb->eob.y[0] = eob;
        eb->tx_type[0] = (TxType)tx_type;
        eb->tx_type_uv = DCT_DCT;
        eb->qindex = 100;
        g_ec_ctx.mbmi = mi;
        g_leaf_blk[bidx].av1xd = xd;

        if (B < 32 && mi_row % 8 == 0 && mi_col % 8 == 0) {
            encode_partition_av1(&g_pcs, &g_fc, &g_writer, BLOCK_32X32, PARTITION_SPLIT, px, py,
                                  &g_na_part);
        }
        if (B < 16 && mi_row % 4 == 0 && mi_col % 4 == 0) {
            encode_partition_av1(&g_pcs, &g_fc, &g_writer, BLOCK_16X16, PARTITION_SPLIT, px, py,
                                  &g_na_part);
        }
        if (B < 64) {
            encode_partition_av1(&g_pcs, &g_fc, &g_writer, leaf_bsize, PARTITION_NONE, px, py,
                                  &g_na_part);
        }
        const uint8_t part_above = partition_context_lookup[leaf_bsize].above;
        const uint8_t part_left = partition_context_lookup[leaf_bsize].left;
        svt_aom_neighbor_array_unit_mode_write_pu(&g_na_part, (uint8_t*)&part_above, px, py, B,
                                                    B, NEIGHBOR_ARRAY_UNIT_TOP_MASK);
        svt_aom_neighbor_array_unit_mode_write_pu(&g_na_part, (uint8_t*)&part_left, px, py, B, B,
                                                    NEIGHBOR_ARRAY_UNIT_LEFT_MASK);

        encode_skip_coeff_av1(eb, &g_fc, &g_writer, false);
        encode_intra_luma_mode_kf_av1(&g_fc, &g_writer, mi, eb, leaf_bsize,
                                        (uint32_t)best_mode);
        if (svt_aom_filter_intra_allowed(1, leaf_bsize, 0, (uint32_t)best_mode)) {
            aom_write_symbol(&g_writer, 0, g_fc.filter_intra_cdfs[leaf_bsize], 2);
        }

        int16_t txb_skip_ctx = 0;
        int16_t dc_sign_ctx = 0;
        svt_aom_get_txb_ctx(&g_pcs, COMPONENT_LUMA, &g_na_luma, px, py, leaf_bsize, tx_size,
                             &txb_skip_ctx, &dc_sign_ctx);
        const int32_t cul_level = av1_write_coeffs_txb_1d(
            &g_ppcs, &g_fc, mi, &g_writer, eb, tx_size, 0, best_mode, qc, COMPONENT_LUMA,
            txb_skip_ctx, dc_sign_ctx, (int16_t)eob, &g_ec_ctx);
        uint8_t dc_sign_level_coeff = (uint8_t)cul_level;
        svt_aom_neighbor_array_unit_mode_write_pu(&g_na_luma, &dc_sign_level_coeff, px, py, B, B,
                                                    NEIGHBOR_ARRAY_UNIT_TOP_AND_LEFT_ONLY_MASK);

        g_cdf_hash[bidx] = hash_cdfs_vendor();
        g_na_hash[bidx] = hash_na_vendor();
    }

    aom_stop_encode(&g_writer);
    g_bitstream_len = (int)g_writer.pos;
    g_bitstream_hash = fnv32_update(2166136261u, g_bitstream, (size_t)g_bitstream_len);
    g_final_cdf_hash = hash_cdfs_vendor();
    g_final_na_hash = hash_na_vendor();
    g_run_ok = 0;
    return g_run_ok;
}

int cusv1_b2a_run_s4(const uint8_t* src_y) {
    return cusv1_b2a_run(4, src_y);
}

const int* cusv1_b2a_modes(void) { return g_modes; }
const int* cusv1_b2a_deltas(void) { return g_deltas; }
const int* cusv1_b2a_tx_types(void) { return g_tx_types; }
const int* cusv1_b2a_top_ctx(void) { return g_top_ctx; }
const int* cusv1_b2a_left_ctx(void) { return g_left_ctx; }
const int* cusv1_b2a_above_modes(void) { return g_above_mode; }
const int* cusv1_b2a_left_modes(void) { return g_left_mode; }
const int* cusv1_b2a_n_top(void) { return g_n_top; }
const int* cusv1_b2a_n_tr(void) { return g_n_tr; }
const int* cusv1_b2a_n_left(void) { return g_n_left; }
const int* cusv1_b2a_n_bl(void) { return g_n_bl; }
const uint32_t* cusv1_b2a_rates(void) { return g_rates; }
const uint64_t* cusv1_b2a_dists(void) { return g_dists; }
const uint64_t* cusv1_b2a_costs(void) { return g_costs; }
const uint16_t* cusv1_b2a_eobs(void) { return g_eobs; }
const int32_t* cusv1_b2a_qcoeff_block(int bidx) { return g_qcoeff[bidx]; }
const uint8_t* cusv1_b2a_recon_block(int bidx) { return g_recon_blk[bidx]; }
const uint8_t* cusv1_b2a_recon_y(void) { return g_recon_y; }
const uint32_t* cusv1_b2a_cdf_hashes(void) { return g_cdf_hash; }
const uint32_t* cusv1_b2a_na_hashes(void) { return g_na_hash; }
uint32_t cusv1_b2a_final_cdf_hash(void) { return g_final_cdf_hash; }
uint32_t cusv1_b2a_final_na_hash(void) { return g_final_na_hash; }
uint32_t cusv1_b2a_bitstream_hash(void) { return g_bitstream_hash; }
int cusv1_b2a_bitstream_len(void) { return g_bitstream_len; }
