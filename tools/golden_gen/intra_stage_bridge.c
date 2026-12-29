// Test-only C bridge for the B1 transform/quant/dequant/inverse vendor oracle.
// Compiles pinned vendor rd_cost.c, transforms.c, inv_transforms.c,
// full_loop.c and md_config_process.c without svt_p3rd_gen.
#include <stdint.h>
#include <string.h>

#include "../../third_party/SVT-AV1/Source/Lib/Codec/rd_cost.c"
#define svt_aom_default_kf_y_mode_cdf svtd_stage_unused_kf_y_cdf
#define svt_aom_get_syntax_rate_from_cdf svtd_stage_unused_get_syntax_rate
#include "svt_intra_fast_cost_gen.c"
#undef svt_aom_default_kf_y_mode_cdf
#undef svt_aom_get_syntax_rate_from_cdf
#include "svt_intra_stage_tables.c"

#include "full_loop.h"
#include "md_config_process.h"

static PictureControlSet g_pcs;
static PictureParentControlSet g_ppcs;
static SequenceControlSet g_scs;
static EncodeContext g_enc;
static BlkStruct g_blk;
static ModeDecisionContext g_ctx;
static int g_qindex = -1;
static int g_scanInit = 0;
static FRAME_CONTEXT g_fc;
static MdRateEstimationContext g_rate_ctx;

// svt_av1_is_lossless_segment (mode_decision.c:71-83): the pinned build has
// CONFIG_ENABLE_LOSSLESS and the zero-initialized PCS marks no segment lossless.
bool svt_av1_is_lossless_segment(PictureControlSet* pcs, int8_t segment_id) {
    (void)segment_id;
    return pcs->lossless[0] != 0;
}
void* __imp_svt_av1_is_lossless_segment = (void*)&svt_av1_is_lossless_segment;

static void ensureInit(int qindex) {
    if (g_qindex == qindex) return;
    if (!g_scanInit) {
        svt_aom_init_iscan();
        g_scanInit = 1;
    }
    memset(&g_pcs, 0, sizeof(g_pcs));
    memset(&g_ppcs, 0, sizeof(g_ppcs));
    memset(&g_scs, 0, sizeof(g_scs));
    memset(&g_enc, 0, sizeof(g_enc));
    memset(&g_blk, 0, sizeof(g_blk));
    memset(&g_ctx, 0, sizeof(g_ctx));
    memset(&g_fc, 0, sizeof(g_fc));
    memset(&g_rate_ctx, 0, sizeof(g_rate_ctx));
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.slice_type = I_SLICE;
    g_ppcs.scs = &g_scs;
    g_ppcs.slice_type = I_SLICE;
    g_ppcs.frm_hdr.allow_screen_content_tools = 0;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    g_ppcs.frm_hdr.quantization_params.base_q_idx = (uint8_t)qindex;
    g_ppcs.frm_hdr.quantization_params.using_qmatrix = 0;
    g_ppcs.frm_hdr.reduced_tx_set = 0;
    g_scs.enc_ctx = &g_enc;
    g_scs.static_config.sharpness = 0;
    g_scs.encoder_bit_depth = 8;
    g_blk.qindex = (uint8_t)qindex;
    g_blk.segment_id = 0;
    g_ctx.blk_ptr = &g_blk;
    g_ctx.md_rate_est_ctx = &g_rate_ctx;
    g_ctx.hbd_md = 0;
    g_ctx.rdoq_ctrls.enabled = 0;
    g_ctx.coeff_shaving_ctrls.enabled = 0;
    g_ctx.rate_est_ctrls.update_skip_ctx_dc_sign_ctx = false;
    svt_av1_build_quantizer(&g_ppcs, EB_EIGHT_BIT, 0, 0, 0, 0, 0,
                             &g_enc.quants_8bit, &g_enc.deq_8bit);
    svt_aom_init_mode_probs(&g_fc);
    svt_av1_default_coef_probs(&g_fc, qindex);
    svt_aom_estimate_coefficients_rate(&g_rate_ctx, &g_fc);
    svt_aom_estimate_syntax_rate(&g_rate_ctx, true, 0, 0, 0, 0, &g_fc);
    g_qindex = qindex;
}

void cusv1_b1_stage_init(int qindex) {
    ensureInit(qindex);
}

int cusv1_b1_vendor_forward(const int16_t* residual, int residual_stride, int32_t* coeff,
                             int qindex, int tx_size, int tx_type, uint64_t* energy) {
    ensureInit(qindex);
    int rc = (int)svt_aom_estimate_transform(
        &g_pcs, &g_ctx, (int16_t*)residual, (uint32_t)residual_stride, coeff, 0,
        (TxSize)tx_size, energy, 8, (TxType)tx_type, COMPONENT_LUMA, DEFAULT_SHAPE);
    if ((TxSize)tx_size == TX_64X64) {
        // svt_aom_estimate_transform's TX_64X64 branch calls
        // svt_av1_fwd_txfm2d_64x64 and then svt_handle_transform64x64, which
        // packs the top-left 32x32 into the first 1024 entries in place.
        // The port's fwdTxfm2d64x64 exposes the pre-compaction transform and
        // quantizeFp64x64Token performs the same top-left 32x32 packing.
        // Return the pre-compaction vendor transform for a comparable hash;
        // main_intra_stage packs the top-left 32x32 for quantization.
        int32_t full[64 * 64];
        svt_av1_fwd_txfm2d_64x64((int16_t*)residual, full, (uint32_t)residual_stride,
                                   (TxType)tx_type, 8);
        memcpy(coeff, full, sizeof(full));
    }
    return rc;
}

int cusv1_b1_vendor_quant_inv(const int32_t* coeff, int32_t* qcoeff, int32_t* dqcoeff,
                                int qindex, int tx_size, int tx_type, uint16_t* eob,
                                uint32_t lambda) {
    (void)lambda;
    ensureInit(qindex);
    MacroblockPlane plane;
    memset(&plane, 0, sizeof(plane));
    plane.quant_fp_qtx = g_enc.quants_8bit.y_quant_fp[qindex];
    plane.round_fp_qtx = g_enc.quants_8bit.y_round_fp[qindex];
    plane.quant_shift_qtx = g_enc.quants_8bit.y_quant_shift[qindex];
    plane.zbin_qtx = g_enc.quants_8bit.y_zbin[qindex];
    plane.dequant_qtx = g_enc.deq_8bit.y_dequant_qtx[qindex];
    QuantParam qparam;
    memset(&qparam, 0, sizeof(qparam));
    qparam.tx_size = (TxSize)tx_size;
    qparam.log_scale = av1_get_tx_scale_tab[(TxSize)tx_size];
    qparam.qmatrix = NULL;
    qparam.iqmatrix = NULL;
    const ScanOrder* const scan_order = get_scan_order((TxSize)tx_size, (TxType)tx_type);
    const int32_t n_coeffs = av1_get_max_eob((TxSize)tx_size);
    svt_av1_quantize_fp_facade((const TranLow*)coeff, n_coeffs, &plane, qcoeff, dqcoeff,
                                eob, scan_order, &qparam);
    return 0;
}

void cusv1_b1_vendor_inv(const uint8_t* pred, uint8_t* rec, int stride,
                           const int32_t* dqcoeff, uint32_t eob, int tx_size, int tx_type) {
    ensureInit(100);
    svt_aom_inv_transform_recon_wrapper(
        &g_pcs, &g_ctx, (uint8_t*)pred, 0, (uint32_t)stride, rec, 0, (uint32_t)stride,
        (int32_t*)dqcoeff, 0, false, (TxSize)tx_size, (TxType)tx_type, COMPONENT_LUMA, eob);
}

uint64_t cusv1_b1_vendor_coeff_bits(const int32_t* qcoeff, uint16_t eob, int tx_size,
                                     int tx_type, int mode, int txb_skip_ctx,
                                     int dc_sign_ctx) {
    ensureInit(100);
    ModeDecisionCandidate cand;
    memset(&cand, 0, sizeof(cand));
    cand.block_mi.mode = (PredictionMode)mode;
    cand.block_mi.filter_intra_mode = FILTER_INTRA_MODES;
    cand.block_mi.use_intrabc = 0;
    cand.palette_info = NULL;
    cand.palette_size[0] = 0;
    ModeDecisionCandidateBuffer bf;
    memset(&bf, 0, sizeof(bf));
    bf.cand = &cand;
    if (eob == 0) {
        return (uint64_t)av1_cost_skip_txb(&g_ctx, 0, &g_fc, (TxSize)tx_size, PLANE_TYPE_Y,
                                            (int16_t)txb_skip_ctx);
    }
    return svt_av1_cost_coeffs_txb(&g_ctx, 0, &g_fc, &bf, (const TranLow*)qcoeff, eob,
                                     PLANE_TYPE_Y, (TxSize)tx_size, (TxType)tx_type,
                                     (int16_t)txb_skip_ctx, (int16_t)dc_sign_ctx, false);
}
