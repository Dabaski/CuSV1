// l16_rdo - the full_loop.c remainder (A4F). RE2 landed the optimize_b
// trellis (full_loop.c:596-1252, rate_est.*) and A4C landed the
// inv-transform recon wrapper (full_loop.c:1755-1789, l6 md_core); this
// file carries the remaining carrier-able spans: the tx-size fold, the
// cul-level accumulator, the coefficient shaving family, the chroma
// rate-est approximation, the md-recon decision and the quantize
// inv-quantize drivers.
#pragma once

#include <cstdint>

#include "rate_est.h"  // getGolombCost / getCoeffDist / getScanOrder / av1GetTxScaleTab / av1_cost_literal

namespace l16_rdo {

// The 19-shape TxSize order of definitions.h:955-974 (the module
// convention: the trellis APIs index by int, matching get_scan_order's
// own signature).
constexpr int kTx4x4 = 0;
constexpr int kTx8x8 = 1;
constexpr int kTx16x16 = 2;
constexpr int kTx32x32 = 3;
constexpr int kTx64x64 = 4;
constexpr int kTx4x8 = 5;
constexpr int kTx8x4 = 6;
constexpr int kTx8x16 = 7;
constexpr int kTx16x8 = 8;
constexpr int kTx16x32 = 9;
constexpr int kTx32x16 = 10;
constexpr int kTx32x64 = 11;
constexpr int kTx64x32 = 12;
constexpr int kTx4x16 = 13;
constexpr int kTx16x4 = 14;
constexpr int kTx8x32 = 15;
constexpr int kTx32x8 = 16;
constexpr int kTx16x64 = 17;
constexpr int kTx64x16 = 18;
constexpr int kTxSizesAll = 19;

// aom_av1_get_adjusted_tx_size (full_loop.c:1238-1251): the qm-matrix
// lookup size fold - the 64-participating shapes read their <= 32x32
// equivalent qm row (svt_av1_qm_init reuses the qm_tx_size row, md_config_
// process.c:229-231), every other shape is the identity. Static INLINE in
// the reference; exported for testability (the DF1 signedCharClamp
// precedent).
int aomGetAdjustedTxSize(int txSize);

// svt_av1_compute_cul_level_c (full_loop.c:1355-1373): the sum of abs
// levels over the first *eob scan positions with the
// >= COEFF_CONTEXT_MASK (63) early exit, the AOMMIN clamp, and set_dc_sign
// (entropy_coding.h:86-92, the landed l7 twin - carried: l16_rdo cannot
// link l7_entropy, the l7-l13 duplication precedent). "See
// av1_get_txb_entropy_context in libaom" (the reference's own comment).
std::uint8_t computeCulLevel(const std::int16_t* scan, const std::int32_t* quantCoeff, std::uint16_t* eob);

// ec_shave_est_zero_rate_save (full_loop.c:1377-1383): the EOB retraction
// rate save - ((ref_level > 3) + (ref_level > 6) + (ref_level > 9) +
// (ref_level > 12)) * bit_cost, plus get_golomb_cost(ref_level) when
// ref_level > 14. Static INLINE in the reference; exported for
// testability (the DF1 signedCharClamp precedent).
std::int32_t ecShaveEstZeroRateSave(std::int32_t refLevel, std::int32_t bitCost);

// CoeffShavingCtrls (md_process.h:443-448): the fields shave_coeff and the
// quantize_inv_quantize caller consume.
struct CoeffShavingCtrls {
    std::uint8_t enabled;           // uint8 (the caller gate, md_process.h:444)
    std::int32_t levelThreshold;    // level_threshold (:445)
    std::int32_t zeroGapThreshold;  // zero_gap_threshold (:446)
    std::int32_t rdZeroStrength;    // rd_zero_strength in [0..10] (:447)
};

// shave_coeff (full_loop.c:1385-1517): the two-phase trailing coefficient
// retraction - phase 1 zeroes the trailing coeffs past the zero-gap
// criterion (gap >= zero_gap_threshold, level <= level_threshold), then
// the RD-gated phase 2 zeroes the trailing coeffs whose distortion gain
// ((dist_new - dist_cur) << RDDIV_BITS) beats the rate save at the given
// lambda (the |level| == 1 fast path and the generic path with the
// ec_shave_est_zero_rate_save contribution). Static INLINE in the
// reference; exported for testability (the DF1 precedent).
std::uint16_t shaveCoeff(std::int32_t* quantBuf, std::int32_t* reconBuf, const std::int32_t* tcoeff,
                         std::uint16_t eob, int txSize, int txType, std::uint32_t lambda,
                         const CoeffShavingCtrls& ctrls);

// COMPONENT_TYPE (definitions.h:674-681).
constexpr int kComponentLuma = 0;
constexpr int kComponentChroma = 1;
constexpr int kComponentChromaCb = 2;
constexpr int kComponentChromaCr = 3;
constexpr int kComponentAll = 4;
constexpr int kComponentNone = 15;

// The cand_bf->eob.u[0]/v[0] view (the first TU's chroma eobs).
struct SkipChromaEobView {
    std::uint16_t u;
    std::uint16_t v;
};

// skip_chroma_rate_est (full_loop.c:1793-1820): the EOB-based chroma
// coefficient-rate approximation gate. coeff_rate_est_lvl >= 2 or == 0
// approximate (lvl 1 always needs the full estimation -> false); the th =
// (w*h) >> 6 boundary separates the 3000+eob*500 (under th) and the lvl-0
// 1500+eob*50 (at/over th) forms; eob 0 zeroes the plane's estimate.
// Static in the reference; exported for testability (the DF1 precedent).
bool skipChromaRateEst(int coeffRateEstLvl, const SkipChromaEobView& eob, int componentType,
                       std::uint32_t txWidthUv, std::uint32_t txHeightUv, std::uint64_t* cbCoeffBits,
                       std::uint64_t* crCoeffBits);

// svt_aom_do_md_recon (full_loop.c:2544-2567): the md-recon decision - the
// six OR'd needs, each flag threaded as a scalar. pdPass is the PdPass
// enum (definitions.h:735-739, 0 = PD_PASS_0, 1 = PD_PASS_1).
std::uint8_t doMdRecon(bool skipIntra, bool isRef, bool dlfEnabled, unsigned pdPass, bool bypassEncdec,
                       bool interIntraEnabled, bool cdefEnabled, bool useQpStrength, bool useReferenceCdefFs,
                       bool restorationEnabled, bool computePsnr, bool computeSsim, bool reconEnabled);

// ---------------------------------------------------------------------------
// The quantize facade family (full_loop.c:31-83, :85-136, :222-284,
// :139-221, :462-595). The landed l3 twins are the qm/iqm NULL folds
// (transform.h:464-531, transform_hbd.h:190-211); the rtcd names all bind
// to the same C functions (aom_dsp_rtcd.c:265-281: svt_aom_quantize_b ->
// svt_aom_quantize_b_c, svt_av1_quantize_b_qm -> svt_aom_quantize_b_c,
// svt_av1_highbd_quantize_b_qm -> svt_aom_highbd_quantize_b_c), so the
// facades call the qm-parameterized helpers directly (the
// svt_av1_quantize_fp_qm_c delegate and the log_scale 0/1/2 arms of the
// NULL branch fold into one helper body).
// ---------------------------------------------------------------------------

// QmVal (definitions.h:987).
using QmVal = std::uint8_t;

// AOM_QM_BITS (inv_transforms.h:27); NUM_QM_LEVELS (definitions.h:1649-1650).
constexpr int kAomQmBitsL16 = 5;
constexpr int kNumQmLevelsL16 = 16;

// QuantParam (transforms.h:85-90).
struct QuantParam {
    std::int32_t logScale;  // log_scale
    int txSize;             // tx_size (the 19-shape order)
    const QmVal* qmatrix;   // qmatrix
    const QmVal* iqmatrix;  // iqmatrix
};

// MacroblockPlane (pcs.h:62-71): the quantizer row pointers.
struct MacroblockPlane {
    const std::int16_t* quantFpQtx;      // quant_fp_qtx
    const std::int16_t* roundFpQtx;      // round_fp_qtx
    const std::int16_t* quantQtx;        // quant_qtx
    const std::int16_t* quantShiftQtx;   // quant_shift_qtx
    const std::int16_t* zbinQtx;         // zbin_qtx
    const std::int16_t* roundQtx;        // round_qtx
    const std::int16_t* dequantQtx;      // dequant_qtx
};

// svt_aom_quantize_b_c (full_loop.c:31-83): verbatim, qm/iqm-parameterized
// (the landed l3 quantizeBN is the qm/iqm NULL fold of this same span - the
// carry is 0-charge, the A1 coverage already counts it).
void quantizeBFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                       const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                       const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr,
                       const std::int16_t* dequantPtr, std::uint16_t* eobPtr, const std::int16_t* scan,
                       const QmVal* qmPtr, const QmVal* iqmPtr, int logScale);

// svt_aom_highbd_quantize_b_c (full_loop.c:85-136): verbatim, qm/iqm-
// parameterized (the landed l3 quantizeBHb is the NULL fold; the idx_arr
// qm body rides this carry).
void highbdQuantizeBFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                             const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                             const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                             std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr, std::uint16_t* eobPtr,
                             const std::int16_t* scan, const QmVal* qmPtr, const QmVal* iqmPtr, int logScale);

// quantize_fp_helper_c (full_loop.c:222-284): verbatim, qm/iqm-
// parameterized. The NULL branch is the landed l3 quantizeFpN fold
// (0 charge); the qm branch (:257-282) is the new surface.
void quantizeFpHelperFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                              const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                              const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                              std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr, std::uint16_t* eobPtr,
                              const std::int16_t* scan, const QmVal* qmPtr, const QmVal* iqmPtr, int logScale);

// highbd_quantize_fp_helper_c (full_loop.c:329-397): verbatim, qm/iqm-
// parameterized (the landed l3 quantizeFpHb is the NULL fold).
void highbdQuantizeFpHelperFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                                    const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                                    const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                                    std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr,
                                    std::uint16_t* eobPtr, const std::int16_t* scan, const QmVal* qmPtr,
                                    const QmVal* iqmPtr, int logScale);

// svt_av1_quantize_fp_facade (full_loop.c:462-532): verbatim.
void quantizeFpFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                      std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                      const ScanOrder& sc, const QuantParam& qparam);

// svt_av1_highbd_quantize_fp_facade (full_loop.c:535-571): verbatim
// (CONFIG_ENABLE_HIGH_BIT_DEPTH = 1 in the pinned default config,
// EbConfigMacros.h:174-176).
void highbdQuantizeFpFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                            std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                            const ScanOrder& sc, const QuantParam& qparam);

// svt_av1_highbd_quantize_b_facade (full_loop.c:139-179): verbatim.
void highbdQuantizeBFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                           std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                           const ScanOrder& sc, const QuantParam& qparam);

// av1_quantize_b_facade_ii (full_loop.c:181-221): verbatim (static in the
// reference; exported for testability).
void quantizeBFacadeIi(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                       std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                       const ScanOrder& sc, const QuantParam& qparam);

// The TxType ordinals (definitions.h:1030-1047): the IS_2D_TRANSFORM gate
// is tx_type < IDTX = 9.
constexpr int kTxTypeDctDct = 0;
constexpr int kTxTypeAdstAdst = 3;
constexpr int kTxTypeIdtx = 9;

// av1_get_max_eob (inv_transforms.h:129-137): carried (the landed l6 twin
// is md_core's; l16_rdo cannot link l6_pipeline).
std::int32_t getMaxEob(int txSize);

// The enc_ctx->quants_8bit / deq_8bit / quants_bd / deq_bd walls
// (pcs.h:76-109): every row is [QINDEX_RANGE][8]; the port indexes
// base + qIndex * 8.
struct QuantPlaneRows {
    const std::int16_t* quant;      // quant_qtx
    const std::int16_t* quantFp;    // quant_fp_qtx
    const std::int16_t* roundFp;    // round_fp_qtx
    const std::int16_t* quantShift; // quant_shift_qtx
    const std::int16_t* zbin;       // zbin_qtx
    const std::int16_t* round;      // round_qtx
    const std::int16_t* dequantQtx; // dequant_qtx (Dequants, :105-109)
};

// All three planes x both depths. The light path reads v8.{zbin,round,
// quant,quantShift} + y8.dequantQtx (and the yBd/vBd twins at hbd - the
// reference's own row quirk); quantize_inv_quantize selects per plane.
struct QuantTableBases {
    QuantPlaneRows y8;   // quants_8bit.y_* / deq_8bit.y_dequant_qtx
    QuantPlaneRows u8;   // quants_8bit.u_* / deq_8bit.u_dequant_qtx
    QuantPlaneRows v8;   // quants_8bit.v_* / deq_8bit.v_dequant_qtx
    QuantPlaneRows yBd;  // quants_bd.y_* / deq_bd.y_dequant_qtx
    QuantPlaneRows uBd;  // quants_bd.u_* / deq_bd.u_dequant_qtx
    QuantPlaneRows vBd;  // quants_bd.v_* / deq_bd.v_dequant_qtx
};

// svt_aom_quantize_inv_quantize_light (full_loop.c:1253-1353): verbatim;
// the walls thread (the frm_hdr quantization_params gates as usingQmatrix
// + qmLevelY, the pcs->ppcs->gqmatrix/giqmatrix[PLANE_Y] face as the
// [level][txsize] pointer tables, the enc_ctx table bases on
// QuantTableBases). bit_depth is the EB_EIGHT_BIT/EB_TEN_BIT value (the
// EB_EIGHT_BIT = 8 branch is the CONFIG_ENABLE_HIGH_BIT_DEPTH fork's
// else arm).
void quantizeInvQuantizeLight(const std::int32_t* coeff, std::int32_t* quantCoeff, std::int32_t* reconCoeff,
                              std::uint32_t qindex, int txsize, std::uint16_t* eob, int bitDepth, int txType,
                              bool usingQmatrix, int qmLevelY,
                              const QmVal* const (&gqmatrixY)[kNumQmLevelsL16][kTxSizesAll],
                              const QmVal* const (&giqmatrixY)[kNumQmLevelsL16][kTxSizesAll],
                              const QuantTableBases& tables);

// RdoqCtrls (md_process.h:431-441).
struct RdoqCtrls {
    std::uint8_t enabled;      // :432
    std::uint16_t cutOffNum;   // :434
    std::uint16_t cutOffDenum; // :435
    std::uint8_t skipUv;       // :437 skip_uv
    std::uint8_t dctDctOnly;   // :439 dct_dct_only
    std::uint8_t eobTh;        // :440 eob_th
    std::uint8_t eobFastTh;    // :441 eob_fast_th
};

// svt_aom_quantize_inv_quantize's walls (full_loop.c:1519-1753), threaded
// per the campaign pattern (each wall cites its reference walk).
struct QuantInvQuantCarrier {
    // pcs->ppcs->frm_hdr
    bool usingQmatrix;       // quantization_params.using_qmatrix
    int qmLevel[3];          // quantization_params.qm[PLANE_Y/U/V]
    bool deltaQPresent;      // delta_q_params.delta_q_present
    int baseQIdx;            // quantization_params.base_q_idx
    int deltaQDcU;           // delta_q_dc[1]
    int deltaQDcV;           // delta_q_dc[2]
    bool segEnabled;         // segmentation_params.segmentation_enabled
    const std::int8_t (*segFeatureData)[8];  // feature_data[segId][SEG_LVL_ALT_Q = 0]
    std::int32_t pictureQp;  // pcs->ppcs->picture_qp
    // pcs->ppcs->gqmatrix / giqmatrix: [level][plane][txsize] pointers.
    const QmVal* const (*gqmatrix)[3][kTxSizesAll];
    const QmVal* const (*giqmatrix)[3][kTxSizesAll];
    // the enc_ctx table bases (the caller owns the row storage)
    const QuantTableBases* tables;
    // ctx walls
    bool mdsDoRdoq;                    // ctx->mds_do_rdoq
    RdoqCtrls rdoqCtrls;               // ctx->rdoq_ctrls
    CoeffShavingCtrls coeffShavingCtrls;  // ctx->coeff_shaving_ctrls
    bool updateSkipCtxDcSignCtx;       // ctx->rate_est_ctrls.update_skip_ctx_dc_sign_ctx
    const MdRateEstimationContext* me; // ctx->md_rate_est_ctx
    std::uint8_t* mdLevelsBuf;         // ctx->md_levels_buf
    std::int32_t sbQindex;             // ctx->sb_ptr->qindex
    std::uint8_t segmentId;            // ctx->blk_ptr->segment_id
    // the svt_av1_is_lossless_segment walls (md_slices.h:473-491)
    std::uint8_t losslessCfg;          // CONFIG_ENABLE_LOSSLESS (0 pinned)
    const std::uint8_t* lossless;      // pcs->lossless[]
    // scs walls
    std::uint8_t is16bitPipeline;      // scs->is_16bit_pipeline
    bool useSharpness;                 // scs->vq_ctrls.sharpness_ctrls.rdoq (the 0/1 gate)
    std::int32_t sharpnessCfg;         // scs->static_config.sharpness (the 0..7 CLIP)
    bool allintra;                     // scs->allintra
    bool rtc;                          // scs->static_config.rtc
};

// tx_size_wide / tx_size_high (common_utils.c:116-122): carried (the
// landed l7 twins are extern there; l16_rdo cannot link l7_entropy).
extern const std::int32_t txSizeWideL16[kTxSizesAll];
extern const std::int32_t txSizeHighL16[kTxSizesAll];

// svt_aom_quantize_inv_quantize (full_loop.c:1519-1753): verbatim through
// the landed pieces (quantizeFpFacade / quantizeBFacadeIi /
// highbdQuantizeBFacade / highbdQuantizeFpFacade / fastOptimizeB /
// optimizeB / shaveCoeff / computeCulLevel / isLosslessSegment - all
// landed). NEARESTMV = 13 (definitions.h:1168-1181).
std::uint8_t quantizeInvQuantize(const std::int32_t* coeff, std::int32_t* quantCoeff, std::int32_t* reconCoeff,
                                 std::uint32_t qindex, std::int32_t segmentationQpOffset, int txsize,
                                 std::uint16_t* eob, int componentType, int bitDepth, int txType,
                                 std::int16_t txbSkipContext, std::int16_t dcSignContext, int predMode,
                                 std::uint32_t lambda, bool isEncodePass, const QuantInvQuantCarrier& c);

}  // namespace l16_rdo
