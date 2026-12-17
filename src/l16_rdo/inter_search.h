// l16_rdo P2-8 - the inter refinement drivers.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/mode_decision.c
//   :314-341  pick_interintra_wedge      (landed in l17 enc_prediction)
//   :343-511  inter_intra_search
//   :1911-2049 svt_aom_wm_motion_refinement
//   :2107-2218 single_motion_search
//   :2221-2325 svt_aom_obmc_motion_refinement
// The three validators the slice lists are ALREADY LANDED (grep-verified;
// re-exported here by include): is_valid_mv_diff -> rate_est.h isValidMvDiff
// (rate_est.cpp:2670, mode_decision.c:803-818); check_mv_validity ->
// md_slices.h checkMvValidity (md_slices.cpp:453, :86-100); mv_check_bounds
// -> md_slices2.h mvCheckBounds (md_slices2.cpp:13, :3000-3003).
//
// Module boundary: l16_rdo links av1_motion + av1_inter (CMake), so the
// OFMC full-pixel + subpel search kernels are the landed l5 primitives
// (obmcFullPixelSearch, findBestObmcSubPixelTreeUp) and the prediction
// callbacks / warped-motion bridge reach the landed l17/l5 twins.
//
// Named deviations (P2 8-bit cell):
//  - the reference's svt_aom_inter_prediction call inside the refinement
//    drivers threads as an injectable prediction callback (the full
//    InterPredictionCarrier construction is the P2-13 wiring);
//  - the reference's svt_aom_get_ref_pic_buffer / scaled-ref / setup_pred_block
//    chain resolves caller-side into the flat refYBuf/refYStride + origin
//    (unscaled P2 cell);
//  - svt_aom_get_sad_per_bit arrives as the sadPerBit scalar (the landed l6
//    getSadPerBit twin; l16 cannot link l6);
//  - svt_aom_warped_motion_parameters runs through the l5 landed
//    motion::amvp::warpedMotionParameters with the l17 select/find adapters
//    (wmParamsBridge), or an injectable stub for loop-focused tests.
#pragma once

#include <cstdint>

#include "amvp.h"
#include "enc_prediction.h"
#include "md_inject.h"
#include "md_slices2.h"
#include "motion_search.h"
#include "rate_est.h"
#include "subpel_tree.h"

namespace l16_rdo {

// ---------------------------------------------------------------------------
// inter_intra_search (mode_decision.c:343-511)
// ---------------------------------------------------------------------------

// The ModeDecisionContext/pcs/ref-pic walls the body consumes. fullLambdaMd
// indexes [EB_8_BIT_MD, EB_10_BIT_MD]; the reference's interintra mode-rate
// row is ctx->md_rate_est_ctx->inter_intra_mode_fac_bits[bsize_group], and
// the wedge cost row is wedge_idx_fac_bits[bsize].
struct InterIntraSearchCtx {
    int bsize;                    // ctx->blk_geom->bsize (0..21)
    int bwidth;                   // ctx->blk_geom->bwidth
    int bheight;                  // ctx->blk_geom->bheight
    int shape;                    // ctx->shape (PART_N_MD selects wedgeModeSq)
    const std::uint8_t* srcBuf;   // pcs input y origin (blk_org_x/y applied)
    int srcStride;
    const std::uint8_t* const* intrapredBuf;  // ctx->intrapred_buf[4]
    const std::int32_t (*interIntraModeFacBits)[4];  // [BlockSize_GROUPS][INTERINTRA_MODES]
    const int* wedgeIdxFacBits;   // md_rate_est_ctx->wedge_idx_fac_bits[bsize]
    std::uint8_t useRdModel;      // ctx->inter_intra_comp_ctrls.use_rd_model
    std::uint8_t wedgeModeSq;     // ctx->inter_intra_comp_ctrls.wedge_mode_sq
    std::uint8_t wedgeModeNsq;    // ctx->inter_intra_comp_ctrls.wedge_mode_nsq
    std::uint8_t hbdMd;           // ctx->hbd_md (8-bit cell: 0; hbd arm is P4)
    std::uint32_t fullLambdaMd[2];
    std::uint16_t quantizer;      // dequants->y_dequant_qtx[base_q_idx][1]
    // The reference's svt_aom_inter_prediction luma (pred_desc stride bwidth)
    // call for ref0; the callback writes bwidth x bheight bytes to predBuf
    // after the driver zeroed cand->interpFilters / isInterintraUsed.
    void (*predict)(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* predBuf, int predStride);
    void* predictCtxt;
};

// PREREQUISITE: the reference encoder-start mask tables inter::initIiMasks()
// (init_ii_masks) and inter::initWedgeMasks() (svt_av1_init_wedge_masks) must
// have run (the landed P2-8a helpers consume those tables).
//
// inter_intra_search: writes cand->interintraMode, cand->useWedgeInterintra
// and (when the wedge search runs) cand->interintraWedgeIndex; the candidate's
// interpFilters is zeroed and isInterintraUsed left 0 exactly as the reference
// body does (inj_non_simple_modes sets them after the call).
void interIntraSearch(const InterIntraSearchCtx& c, InterInjectedCandidate* cand);

// ---------------------------------------------------------------------------
// svt_aom_wm_motion_refinement (mode_decision.c:1911-2049)
// ---------------------------------------------------------------------------

// The reference's warp-params wall (svt_aom_warped_motion_parameters). The
// production path binds the l5 landed driver with l17 adapters (the bridge in
// inter_search.cpp, selected when wmParamsFn is null); loop-focused tests
// supply a deterministic stub.
using WmParamsWallFn = std::uint8_t (*)(void* ctxt, Mv testMv, int bsize, int bwidth, int bheight, int refFrame,
                                        WmParamsMd* wmParams, std::int32_t* numProjRef, int lowerBandTh,
                                        int upperBandTh, bool shutApprox);

struct WmRefineCtx {
    const std::int32_t* nmvVecCost;            // md_rate_est_ctx->nmv_vec_cost
    const std::int32_t* const* nmvCostStack;   // md_rate_est_ctx->nmvcoststack
    std::uint32_t fullLambdaMd8;               // ctx->full_lambda_md[EB_8_BIT_MD]
    const std::uint8_t* inputYBuf;             // ppcs->enhanced_pic->y_buffer
    int inputYStride;
    int blkOrgX, blkOrgY;                      // ctx->blk_org_x/y
    motion::VarianceFn vf;                     // svt_aom_mefn_ptr[bsize].vf
    int allowHighPrecisionMv;                  // ppcs->frm_hdr.allow_high_precision_mv
    std::uint8_t approxInterRate;              // ctx->approx_inter_rate
    int refineIterations;                      // ctx->wm_ctrls.refinement_iterations
    std::uint8_t refineDiag;                   // ctx->wm_ctrls.refine_diag
    int lowerBandTh, upperBandTh;              // ctx->wm_ctrls.lower/upper_band_th
    bool shutApprox;
    int bsize;                                 // ctx->blk_geom->bsize
    int bwidth, bheight;                       // ctx->blk_geom->bwidth/bheight
    // warped_motion_parameters bridge inputs (the l5 carriers):
    const motion::amvp::WmSampleInfo* wmSampleInfo;  // ctx->wm_sample_info[8]
    const motion::amvp::MacroBlockD* xd;             // ctx->blk_ptr->av1xd
    // optional wall override; null selects the production bridge.
    WmParamsWallFn wmParamsFn;
    void* wmParamsCtxt;
    // choose_best_av1_mv_pred bundle (mode_decision.c:554-645):
    const CandidateMv (*refMvStack)[MAX_REF_MV_STACK_SIZE_MD];  // [MODE_CTX_REF_FRAMES]
    const std::uint8_t* refMvCount;
    bool shutFastRate;
    const std::int32_t (*drlModeFacBits)[2];
    std::uint8_t corruptedMvCheck;
    // svt_aom_inter_prediction luma call into scratch_prediction_ptr (stride
    // scratchPredStride); the callback writes bwidth x bheight bytes.
    void (*predict)(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* predBuf, int predStride);
    void* predictCtxt;
    std::uint8_t* scratchPred;
    int scratchPredStride;
};

std::uint8_t wmMotionRefinement(const WmRefineCtx& c, InterInjectedCandidate* cand);

// The production wm-params bridge (exposed for tests): copies the candidate's
// WmParamsMd prefix into the l5 amvp::WarpedMotionParams, calls
// motion::amvp::warpedMotionParameters with the l17 select/find adapters, and
// copies the wmtype/wmmat prefix back.
std::uint8_t wmParamsBridge(const motion::amvp::WmSampleInfo* wmSampleInfo,
                            const motion::amvp::MacroBlockD* xd, Mv testMv, int bsize, int bwidth, int bheight,
                            int refFrame, WmParamsMd* wmParams, std::int32_t* numProjRef, int lowerBandTh,
                            int upperBandTh, bool shutApprox);

// ---------------------------------------------------------------------------
// single_motion_search (mode_decision.c:2107-2218, OBMC arm only)
// ---------------------------------------------------------------------------

// R2: the reference asserts for non-OBMC motion modes; ordinary NEWMV MVs
// come from ME via read_refine_me_mvs, so only the OBMC_CAUSAL arm is ported
// (upstream assertion documented, not a generic search).
struct SingleMotionSearchCtx {
    const std::int32_t* nmvVecCost;
    const std::int32_t* const* mvCostStack;
    std::uint32_t fullLambdaMd8;
    std::uint8_t approxInterRate;
    int sadPerBit;                 // svt_aom_get_sad_per_bit(base_q_idx, 0)
    int miRows, miCols;            // cm->mi_rows / mi_cols
    // ctx->blk_ptr->av1xd: the mb_to_* edges the mi origin derives from
    const inter::ObmcXd* xd;
    int bsize;                     // ctx->blk_geom->bsize
    int bwidth, bheight;
    int allowHighPrecisionMv;      // ppcs->frm_hdr.allow_high_precision_mv
    // x->plane[0].src / x->xdplane[0].pre[0]
    const std::uint8_t* srcBuf;
    int srcStride;
    const std::uint8_t* refBuf;    // already offset to (miRow*4, miCol*4)
    int refStride;
    // ctx obmc fields read by obmc_full_pixel_search / the OBMC subpel tree
    const std::int32_t* wsrcBuf;   // ctx->wsrc_buf
    const std::int32_t* maskBuf;   // ctx->mask_buf
    int fpelSearchRange;           // ctx->obmc_ctrls.fpel_search_range
    std::uint8_t fpelSearchDiag;   // ctx->obmc_ctrls.fpel_search_diag
    motion::ObmcSadFn osdf;        // svt_aom_mefn_ptr[bsize].osdf
    motion::OvfFn ovf;             // svt_aom_mefn_ptr[bsize].ovf
    motion::SubpelVarParams varParams;  // the OBMC tree's SUBPEL_SEARCH_VAR_PARAMS
};

// The reference's x->best_mv is the in/out bestMv (fullpel in, 1/8-pel out);
// *rateMv receives the MV rate. cand's motionMode must be OBMC_CAUSAL.
void singleMotionSearch(const SingleMotionSearchCtx& c, InterInjectedCandidate* cand, Mv bestPredMv,
                        Mv* bestMv, const Mv* refMv, int* rateMv, int refineLevel);

// ---------------------------------------------------------------------------
// svt_aom_obmc_motion_refinement (mode_decision.c:2221-2325)
// ---------------------------------------------------------------------------

// The reference's 10-bit luma neighbor unpack (svt_aom_un_pack2d); the 8-bit
// cell passes null and takes the direct buffers.
using Unpack2dFn = void (*)(const std::uint16_t* src, int srcStride, std::uint8_t* dst, int dstStride,
                            int width, int height);

struct ObmcRefineCtx {
    int bsize;
    int bwidth, bheight;
    int maxBlkSizeToRefine;        // ctx->obmc_ctrls.max_blk_size_to_refine
    // ctx/ppcs:
    int blkOrgX, blkOrgY;
    const std::uint8_t* enhancedPicYBuf;  // ppcs->enhanced_pic->y_buffer
    int enhancedPicYStride;
    std::int32_t* maskBuf;         // ctx->mask_buf
    std::int32_t* wsrcBuf;         // ctx->wsrc_buf
    std::uint8_t* obmcBuff0;       // ctx->obmc_buff_0
    std::uint8_t* obmcBuff1;       // ctx->obmc_buff_1
    std::uint8_t obmcIsLumaNeigh10bit;
    std::uint8_t* obmcWeightedPredReady;  // ctx->obmc_weighted_pred_ready (in/out)
    Unpack2dFn unpack2d;           // 10-bit neighbor unpack (null: 8-bit cell)
    int miRows, miCols;
    // the shared MacroBlockD window: edges + mi grid for calc_target_weighted_pred
    inter::ObmcXd* xd;
    // reference picture (already resolved, unscaled P2 cell) and its origin
    const std::uint8_t* refYBuf;   // reference_picture->y_buffer
    int refYStride;
    // x->plane[0].src (unused by the OBMC arm; carried for the SearchCtx wall)
    const std::uint8_t* srcBuf;
    int srcStride;
    // cost / search surface:
    const std::int32_t* nmvVecCost;
    const std::int32_t* const* nmvCostStack;
    std::uint32_t fullLambdaMd8;
    std::uint8_t approxInterRate;
    int sadPerBit;
    int allowHighPrecisionMv;      // ppcs->frm_hdr.allow_high_precision_mv
    motion::ObmcSadFn osdf;
    motion::OvfFn ovf;
    motion::SubpelVarParams varParams;
    int fpelSearchRange;
    std::uint8_t fpelSearchDiag;
    std::uint8_t corruptedMvCheck;
    // choose_best bundle
    const CandidateMv (*refMvStack)[MAX_REF_MV_STACK_SIZE_MD];
    const std::uint8_t* refMvCount;
    bool shutFastRate;
    const std::int32_t (*drlModeFacBits)[2];
};

std::uint8_t obmcMotionRefinement(const ObmcRefineCtx& c, InterInjectedCandidate* cand, int refineLevel);

// ---------------------------------------------------------------------------
// P2-8: the real InjNs callback set (md_inject.h InjNsDrivers)
// ---------------------------------------------------------------------------

// The per-call carriers the four wall callbacks consume. A null carrier
// leaves the corresponding callback null (md_inject falls back to the
// recorded/legacy flag for that wall).
struct InjNsDriverCtxt {
    InterIntraSearchCtx* ii;   // :916 inter_intra_search wall
    WmRefineCtx* wm;           // :952 svt_aom_wm_motion_refinement wall
    ObmcRefineCtx* obmc;       // :991 svt_aom_obmc_motion_refinement wall
    // :956 svt_aom_warped_motion_parameters wall (the candidate's
    // wm_params_l0 / num_proj_ref slots are written through cand):
    const motion::amvp::WmSampleInfo* wmSampleInfo;
    const motion::amvp::MacroBlockD* wmXd;
    int wmBsize, wmBwidth, wmBheight;
    int wmLowerBandTh, wmUpperBandTh;
};

// Builds the four callbacks bound to `ctxt` (the real refinement drivers).
InjNsDrivers makeInjNsDrivers(InjNsDriverCtxt* ctxt);

}  // namespace l16_rdo
