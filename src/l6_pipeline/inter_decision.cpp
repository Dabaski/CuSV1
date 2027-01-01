// l6_pipeline P2-10 - the searched single-ref inter decision driver (see
// inter_decision.h).
// Include order: the l17 predictor headers (which pull convolve.h's
// InterpFilter enum) MUST parse before the l16 headers, whose rate_est.h
// SWITCHABLE_FILTERS macro (= 3, definitions.h:824) rewrites convolve.h's
// enum member of the same name; inter_decision.h pulls coding_loop_driver.h
// -> md_core -> l16 headers, so it follows them. Same convention as
// inter_rate_bridge.cpp.
#include <algorithm>
#include <cassert>
#include <cstring>
#include <memory>

#include <amvp.h>
#include <enc_prediction.h>
#include <entropy.h>
#include <intra.h>
#include <me_drivers.h>
#include <motion.h>
#include <motion_search.h>
#include <packunpack.h>
#include <subpel.h>
#include <subpel_tree.h>
#include <transform.h>
#include <transform_hbd.h>

#include "inter_decision.h"

#include <inter_cost.h>
#include <inter_ctx.h>
#include <inter_search.h>
#include <md_core.h>
#include <md_inject.h>
#include <md_slices.h>
#include <md_slices2.h>
#include <rc_arith.h>
#include <rate_est.h>
#include <rd_cost.h>

#include <full_loop.h>
#include <full_mode_decision.h>
#include <mode_config.h>
#include <coding_loop_helpers.h>

#include "inter_grid_ctx.h"
#include "gm_warp_window.h"
#include "inter_rate_bridge.h"
#include "global_me.h"

namespace pipeline {
namespace {

namespace mdc = pipeline::mdc;
namespace amvp = motion::amvp;
namespace gridctx = pipeline::gridctx;
thread_local mdc::MdSubPelCtrls g_lastRefineSubpelCtrls{};
using l16_rdo::CandidateMv;
using l16_rdo::InterCostCand;
using l16_rdo::InterCostCandBuf;
using l16_rdo::InterCostCtx;
using l16_rdo::InterCostPcs;
using l16_rdo::InterInjectedCandidate;

// The P2 cell constants (docs/p2_m2_searched_me_design_2026-12-17.md sec 2 /
// artifact cells): a 64x64 4:2:0 8-bit frame, qindex 100, single reference
// LAST, EIGHTAP_REGULAR, reduced_tx_set 1. P2-10 = one 64x64 leaf; P2-11 =
// the 2x2 grid of 32x32 leaves inside the same 64x64 frame.
constexpr std::uint32_t kFrameW = 64;
constexpr std::uint32_t kFrameH = 64;
constexpr std::uint32_t kFrameUvW = 32;
constexpr std::uint32_t kFrameUvH = 32;
constexpr std::int32_t kCellQindex = 100;
constexpr int kMaxCands = (int)kInterDecisionMaxCands;
constexpr int kMaxBufSlots = kMaxCands + 2;
// MODE_CTX_REF_FRAMES_MV = 29 (TOTAL_REFS_PER_FRAME 8 + TOTAL_COMP_REFS 21):
// compound ref types index the mode_ctx / ref-MV tables across the full
// 8..28 type space (artifact C uses LAST+BWDREF = 8), so the context arrays
// cover the full ref-type space.
constexpr int kMaxRefTypeIdx = 29;
// The artifact-C inter2 ref list: single LAST (slot 1 = inter1), single
// BWDREF (slot 0 = key) and the bidirectional compound LAST+BWDREF
// (av1_ref_frame_type = TOTAL_REFS_PER_FRAME 8 + (LAST-LAST) 0 +
// (BWDREF-BWDREF)*FWD_REFS 0 = 8). BIDIR keeps the compound ref-rate path on
// the correctly-shaped comp_ref/comp_bwdref tables; the unidirectional
// compound pairs are not exercised here (see the P2-12a report note on the
// pre-existing UNIDIR_COMP_REFS=2 shim shape).
constexpr int kCompLastBwdref = 8;

// The per-leaf geometry (block origin / size + l16 bsize enum + ME offsets).
struct LeafGeom {
    std::uint32_t px{0};
    std::uint32_t py{0};
    std::uint32_t bw{64};
    std::uint32_t bh{64};
    std::uint32_t buv{32};
    std::uint32_t buvH{32};
    entropy::BlockSize bsize{entropy::BLOCK_64X64};
    int bsizeL16{12};     // l16_rdo::BLOCK_64X64
    int bsizeUvL16{9};    // l16_rdo::BLOCK_32X32
    int miRow{0};
    int miCol{0};
    int leafMi{16};
    int meBlockOffset{0};
    int meCandOffset{0};
};

// The single 64x64 leaf (artifact A, lumaB 64).
LeafGeom makeLeaf64() {
    return LeafGeom{};
}

// A 32x32 leaf at Z-order leafIndex (0 TL, 1 TR, 2 BL, 3 BR) of the 2x2 grid.
// The b64 ME candidate array indexes the 32x32 PUs at me_idx_85 offsets
// 1..4 (svt_aom_get_me_block_offset, mode_decision.c:132-183): TL 1, TR 2,
// BL 3, BR 4; me_cand_offset = me_block_offset * max_cand (4).
LeafGeom makeLeaf32(int leafIndex) {
    LeafGeom g{};
    const int by = leafIndex / 2, bx = leafIndex % 2;
    g.px = (std::uint32_t)(bx * 32);
    g.py = (std::uint32_t)(by * 32);
    g.bw = 32;
    g.bh = 32;
    g.buv = 16;
    g.buvH = 16;
    g.bsize = entropy::BLOCK_32X32;
    g.bsizeL16 = 9;   // l16_rdo::BLOCK_32X32
    g.bsizeUvL16 = 6; // l16_rdo::BLOCK_16X16
    g.miRow = by * 8;
    g.miCol = bx * 8;
    g.leafMi = 8;
    g.meBlockOffset = 1 + by * 2 + bx;
    g.meCandOffset = g.meBlockOffset * 4;
    return g;
}

// ---------------------------------------------------------------------------
// The subpel-tree binding: MdSubpelParams -> l5 SubpelTreeParams over the
// real pruned tree and the real production variance functions.
// ---------------------------------------------------------------------------
motion::SubpixVarianceFn realSvfn(int bsize) {
    switch (bsize) {
        case entropy::BLOCK_4X4: return analysis::subpel::subPixelVariance4x4;
        case entropy::BLOCK_4X8: return analysis::subpel::subPixelVariance4x8;
        case entropy::BLOCK_8X4: return analysis::subpel::subPixelVariance8x4;
        case entropy::BLOCK_8X8: return analysis::subpel::subPixelVariance8x8;
        case entropy::BLOCK_8X16: return analysis::subpel::subPixelVariance8x16;
        case entropy::BLOCK_16X8: return analysis::subpel::subPixelVariance16x8;
        case entropy::BLOCK_16X16: return analysis::subpel::subPixelVariance16x16;
        case entropy::BLOCK_16X32: return analysis::subpel::subPixelVariance16x32;
        case entropy::BLOCK_32X16: return analysis::subpel::subPixelVariance32x16;
        case entropy::BLOCK_32X32: return analysis::subpel::subPixelVariance32x32;
        case entropy::BLOCK_32X64: return analysis::subpel::subPixelVariance32x64;
        case entropy::BLOCK_64X32: return analysis::subpel::subPixelVariance64x32;
        case entropy::BLOCK_64X64: return analysis::subpel::subPixelVariance64x64;
        case entropy::BLOCK_64X128: return analysis::subpel::subPixelVariance64x128;
        case entropy::BLOCK_128X64: return analysis::subpel::subPixelVariance128x64;
        case entropy::BLOCK_128X128: return analysis::subpel::subPixelVariance128x128;
        case entropy::BLOCK_4X16: return analysis::subpel::subPixelVariance4x16;
        case entropy::BLOCK_16X4: return analysis::subpel::subPixelVariance16x4;
        case entropy::BLOCK_8X32: return analysis::subpel::subPixelVariance8x32;
        case entropy::BLOCK_32X8: return analysis::subpel::subPixelVariance32x8;
        case entropy::BLOCK_16X64: return analysis::subpel::subPixelVariance16x64;
        case entropy::BLOCK_64X16: return analysis::subpel::subPixelVariance64x16;
        default: return nullptr;
    }
}

int subpelTreeBinding(mdc::FlCtx& ctx, const mdc::MdSubpelParams& p, pipeline::Mv2 start, pipeline::Mv2* best) {
    (void)ctx;
    motion::SubpelTreeParams tp{};
    tp.allowHp = p.allow_hp;
    tp.forcedStop = p.forced_stop;
    tp.itersPerStep = p.iters_per_step;
    tp.predVarianceTh = p.pred_variance_th;
    tp.absThMult = p.abs_th_mult;
    tp.roundDevTh = p.round_dev_th;
    tp.skipDiagRefinement = p.skip_diag_refinement;
    tp.searchStage = p.search_stage;
    tp.listIdx = p.list_idx;
    tp.refIdx = p.ref_idx;
    tp.mvLimits.col_min = p.col_min;
    tp.mvLimits.col_max = p.col_max;
    tp.mvLimits.row_min = p.row_min;
    tp.mvLimits.row_max = p.row_max;
    tp.mvCostParams.refMv = p.mv_cost_params.ref_mv;
    tp.mvCostParams.mvCostType = (motion::MvCostType)p.mv_cost_params.mv_cost_type;
    tp.mvCostParams.mvjcost = p.mv_cost_params.mvjcost;
    tp.mvCostParams.mvcost[0] = p.mv_cost_params.mvcost[0];
    tp.mvCostParams.mvcost[1] = p.mv_cost_params.mvcost[1];
    tp.mvCostParams.errorPerBit = p.mv_cost_params.error_per_bit;
    tp.mvCostParams.earlyExitTh = (int)p.mv_cost_params.early_exit_th;
    tp.varParams.vf = mdc::mefnVf((entropy::BlockSize)p.bsize);
    tp.varParams.svf = realSvfn(p.bsize);
    tp.varParams.srcBuf = p.src_buf.buf;
    tp.varParams.srcStride = p.src_buf.stride;
    tp.varParams.refBuf = p.ref_buf.buf;
    tp.varParams.refStride = p.ref_buf.stride;
    tp.varParams.subpelSearchType = p.subpel_search_type;
    tp.varParams.w = p.var_w;
    tp.varParams.h = p.var_h;
    tp.varParams.biasFp = p.bias_fp;
    tp.varParams.upsampledPredFn = nullptr;  // unscaled: the pruned tree uses svf/vf only

    motion::Mv startMv = start;
    motion::Mv bestMv = start;
    int dist = 0;
    std::uint32_t sse = 0;
    const int ret = motion::findBestSubPixelTreePruned(nullptr, &tp, startMv, &bestMv, &dist, &sse,
                                                       (motion::amvp::BlockSize)p.bsize);
    best->x = bestMv.x;
    best->y = bestMv.y;
    return ret;
}

// P2-13: the production OBMC variance dispatch (reference mefn_ptr[bsize].
// osdf / .ovf / .osvf, md_process/coding_loop); the landed instances are
// motion::obmcSad* (l5 motion.h), analysis::subpel::obmcVariance* (l9) and
// analysis::subpel::obmcSubPixelVariance* (l9). All 22 sizes the reference
// instance list covers are mapped (range enumerated, not spot-checked).
motion::ObmcSadFn realOsdf(entropy::BlockSize bsize) {
    switch (bsize) {
        case entropy::BLOCK_4X4: return &motion::obmcSad4x4;
        case entropy::BLOCK_4X8: return &motion::obmcSad4x8;
        case entropy::BLOCK_8X4: return &motion::obmcSad8x4;
        case entropy::BLOCK_8X8: return &motion::obmcSad8x8;
        case entropy::BLOCK_8X16: return &motion::obmcSad8x16;
        case entropy::BLOCK_16X8: return &motion::obmcSad16x8;
        case entropy::BLOCK_16X16: return &motion::obmcSad16x16;
        case entropy::BLOCK_16X32: return &motion::obmcSad16x32;
        case entropy::BLOCK_32X16: return &motion::obmcSad32x16;
        case entropy::BLOCK_32X32: return &motion::obmcSad32x32;
        case entropy::BLOCK_32X64: return &motion::obmcSad32x64;
        case entropy::BLOCK_64X32: return &motion::obmcSad64x32;
        case entropy::BLOCK_64X64: return &motion::obmcSad64x64;
        case entropy::BLOCK_64X128: return &motion::obmcSad64x128;
        case entropy::BLOCK_128X64: return &motion::obmcSad128x64;
        case entropy::BLOCK_128X128: return &motion::obmcSad128x128;
        case entropy::BLOCK_4X16: return &motion::obmcSad4x16;
        case entropy::BLOCK_16X4: return &motion::obmcSad16x4;
        case entropy::BLOCK_8X32: return &motion::obmcSad8x32;
        case entropy::BLOCK_32X8: return &motion::obmcSad32x8;
        case entropy::BLOCK_16X64: return &motion::obmcSad16x64;
        case entropy::BLOCK_64X16: return &motion::obmcSad64x16;
        default: return nullptr;
    }
}

motion::OvfFn realOvf(entropy::BlockSize bsize) {
    switch (bsize) {
        case entropy::BLOCK_4X4: return &analysis::subpel::obmcVariance4x4;
        case entropy::BLOCK_4X8: return &analysis::subpel::obmcVariance4x8;
        case entropy::BLOCK_8X4: return &analysis::subpel::obmcVariance8x4;
        case entropy::BLOCK_8X8: return &analysis::subpel::obmcVariance8x8;
        case entropy::BLOCK_8X16: return &analysis::subpel::obmcVariance8x16;
        case entropy::BLOCK_16X8: return &analysis::subpel::obmcVariance16x8;
        case entropy::BLOCK_16X16: return &analysis::subpel::obmcVariance16x16;
        case entropy::BLOCK_16X32: return &analysis::subpel::obmcVariance16x32;
        case entropy::BLOCK_32X16: return &analysis::subpel::obmcVariance32x16;
        case entropy::BLOCK_32X32: return &analysis::subpel::obmcVariance32x32;
        case entropy::BLOCK_32X64: return &analysis::subpel::obmcVariance32x64;
        case entropy::BLOCK_64X32: return &analysis::subpel::obmcVariance64x32;
        case entropy::BLOCK_64X64: return &analysis::subpel::obmcVariance64x64;
        case entropy::BLOCK_64X128: return &analysis::subpel::obmcVariance64x128;
        case entropy::BLOCK_128X64: return &analysis::subpel::obmcVariance128x64;
        case entropy::BLOCK_128X128: return &analysis::subpel::obmcVariance128x128;
        case entropy::BLOCK_4X16: return &analysis::subpel::obmcVariance4x16;
        case entropy::BLOCK_16X4: return &analysis::subpel::obmcVariance16x4;
        case entropy::BLOCK_8X32: return &analysis::subpel::obmcVariance8x32;
        case entropy::BLOCK_32X8: return &analysis::subpel::obmcVariance32x8;
        case entropy::BLOCK_16X64: return &analysis::subpel::obmcVariance16x64;
        case entropy::BLOCK_64X16: return &analysis::subpel::obmcVariance64x16;
        default: return nullptr;
    }
}

motion::ObmcSubpixVarianceFn realOsvf(entropy::BlockSize bsize) {
    switch (bsize) {
        case entropy::BLOCK_4X4: return &analysis::subpel::obmcSubPixelVariance4x4;
        case entropy::BLOCK_4X8: return &analysis::subpel::obmcSubPixelVariance4x8;
        case entropy::BLOCK_8X4: return &analysis::subpel::obmcSubPixelVariance8x4;
        case entropy::BLOCK_8X8: return &analysis::subpel::obmcSubPixelVariance8x8;
        case entropy::BLOCK_8X16: return &analysis::subpel::obmcSubPixelVariance8x16;
        case entropy::BLOCK_16X8: return &analysis::subpel::obmcSubPixelVariance16x8;
        case entropy::BLOCK_16X16: return &analysis::subpel::obmcSubPixelVariance16x16;
        case entropy::BLOCK_16X32: return &analysis::subpel::obmcSubPixelVariance16x32;
        case entropy::BLOCK_32X16: return &analysis::subpel::obmcSubPixelVariance32x16;
        case entropy::BLOCK_32X32: return &analysis::subpel::obmcSubPixelVariance32x32;
        case entropy::BLOCK_32X64: return &analysis::subpel::obmcSubPixelVariance32x64;
        case entropy::BLOCK_64X32: return &analysis::subpel::obmcSubPixelVariance64x32;
        case entropy::BLOCK_64X64: return &analysis::subpel::obmcSubPixelVariance64x64;
        case entropy::BLOCK_64X128: return &analysis::subpel::obmcSubPixelVariance64x128;
        case entropy::BLOCK_128X64: return &analysis::subpel::obmcSubPixelVariance128x64;
        case entropy::BLOCK_128X128: return &analysis::subpel::obmcSubPixelVariance128x128;
        case entropy::BLOCK_4X16: return &analysis::subpel::obmcSubPixelVariance4x16;
        case entropy::BLOCK_16X4: return &analysis::subpel::obmcSubPixelVariance16x4;
        case entropy::BLOCK_8X32: return &analysis::subpel::obmcSubPixelVariance8x32;
        case entropy::BLOCK_32X8: return &analysis::subpel::obmcSubPixelVariance32x8;
        case entropy::BLOCK_16X64: return &analysis::subpel::obmcSubPixelVariance16x64;
        case entropy::BLOCK_64X16: return &analysis::subpel::obmcSubPixelVariance64x16;
        default: return nullptr;
    }
}

// P2-13: the l5 UpsampledPredFn callable over the real l12
// svt_aom_upsampled_pred_c (convolve::upsampledPred; the reference's OBMC
// subpel tree uses the upsampled path at USE_8_TAPS, single_motion_search's
// fixed use_accurate_subpel_search = 2). xd/cm/mi_row/mi_col/mv are voided by
// the reference body itself.
void upsampledPredAdapter(const std::uint8_t* ref, int refStride, std::uint8_t* pred, int w, int h,
                          int subpelXQ3, int subpelYQ3, int subpelSearchType) {
    convolve::upsampledPred(nullptr, nullptr, 0, 0, nullptr, pred, w, h, subpelXQ3, subpelYQ3, ref, refStride,
                            subpelSearchType);
}

// ---------------------------------------------------------------------------
// The decision state (carriers + scratch).
// ---------------------------------------------------------------------------
struct DecisionState {
    // --- frame rate tables (default l7 frame context, primary_ref NONE) ---
    InterRateTables rate;
    l16_rdo::InterCostFrmHdr frmHdr{};
    l16_rdo::InterSeqHeader seqHdr{};
    InterCostPcs icPcs{};
    std::int32_t gmWmtype[8]{};
    std::uint8_t ifsLevel{};  // P2-15: IFS_MDS0 (1) when enableIfs is set
    mdc::MdSubPelCtrls subpelCtrls{};
    std::int32_t qindex{100};

    // --- the fast-cost context surface for the 64x64 leaf ---
    InterCostCtx icCtx{};
    l16_rdo::InterCtxXd icXd{};
    l16_rdo::InterBlockMi icMbmi{};
    std::int16_t interModeCtx[kMaxRefTypeIdx]{};
    CandidateMv refMvStack[kMaxRefTypeIdx][8]{};
    std::uint8_t refMvCount[kMaxRefTypeIdx]{};
    std::uint64_t estimateRefBits[kMaxRefTypeIdx]{};

    // --- trace capture (indexed by fastCand index) ---
    bool capture{false};
    std::uint64_t candLumaDist[kMaxCands]{};
    std::uint64_t candCost[kMaxCands]{};
    std::uint64_t candLumaRate[kMaxCands]{};
    std::uint64_t candChromaRate[kMaxCands]{};

    // --- prediction wall carriers (l17 dispatcher) ---
    inter::PictureControlSetGetPicCarrier pcs{};
    inter::PictureParentControlSetGetPicCarrier ppcs{};
    inter::EbReferenceObjectCarrier ref0Obj{};
    inter::EbObjectWrapperCarrier ref0Wrap{&ref0Obj};
    inter::EbReferenceObjectCarrier ref1Obj{};
    inter::EbObjectWrapperCarrier ref1Wrap{&ref1Obj};
    inter::EncDecContextCarrier encDec{};
    inter::PictureBufferDesc ref0Desc{};
    inter::PictureBufferDesc ref1Desc{};
    inter::PictureBufferDesc inputDesc{};
    inter::PictureBufferDesc predDesc{};
    inter::ObmcXd obmcXd{};
    inter::ObmcNbMi obmcGrid[256]{};
    inter::InterPredictionCarrier predC{};
    inter::InterPdCtxCarrier predCtx{};
    std::uint16_t tmpConvBuf[128 * 128 + 64 * 64]{};
    std::uint8_t segMaskBuf[128 * 128]{};
    std::uint8_t predUvScratch[2][32 * 32]{};
    std::int16_t deqScratch[2][4][8]{};
    // P2-15: the 8-bit y_dequant_qtx table rows the IFS model-rd path reads
    // (y_dequant_qtx[baseQIdx][1] = acQuantQtx(qindex, 0, 8)).
    std::int16_t yDequantQtx[256][8]{};
    // P2-15b: the inter-intra precomputed luma intra predictors for the
    // top-left 32x32 block (the reference's ctx->intrapred_buf[4]). At the
    // picture origin every neighbour is unavailable, so the AV1 intra
    // predictor defaults apply: DC 128 everywhere, V 127 everywhere, H 129
    // everywhere, SMOOTH from the 127 above row / 129 left column / 128
    // corner. Filled by fillIiIntraBuffers; the pointer row is what the l17
    // interPrediction reads when a candidate is inter-intra.
    std::uint8_t iiIntraBuf[4][32 * 32]{};
    const std::uint8_t* iiIntraPtrs[4]{};
    l16_rdo::InterIntraSearchCtx iiCtx{};
    std::uint8_t enableInterintra{};
    // P2-13: OBMC / warped scratch (the l17 precompute + refinement buffers;
    // sizes: obmc_buff 3 * 64 * 64 bytes, mask/wsrc 64 * 64 int32, conv tmp
    // 128 * 128 + 64 * 64 uint16).
    std::uint8_t obmcBuff0[3 * 64 * 64]{};
    std::uint8_t obmcBuff1[3 * 64 * 64]{};
    std::uint16_t obmcConvBuf[128 * 128 + 64 * 64]{};
    std::int32_t maskBuf[64 * 64]{};
    std::int32_t wsrcBuf[64 * 64]{};
    std::uint8_t obmcWeightedPredReady{0};
    std::uint32_t overlappableNeighbors{0};
    l16_rdo::InjNsDriverCtxt nsDriverCtxt{};
    l16_rdo::ObmcRefineCtx obmcRefineCtx{};
    // P2-13b: warped-motion sample cache (ctx->wm_sample_info[8] of
    // adaptive_mv_pred.c:1752), the wm refinement context, the refinement
    // predictor scratch, and the per-reference sample counts the injectors
    // read as wm_sample_info_num.
    motion::amvp::WmSampleInfo wmSamples[8]{};
    l16_rdo::WmRefineCtx wmRefineCtx{};
    std::uint8_t wmScratch[64 * 64]{};
    // P2-14a: the frame-level GM outcome (applied marker + the
    // set_global_motion_field model: wmtype + wmmat[6] + the shear quad).
    std::uint8_t gmApplied{0};
    motion::amvp::WarpedMotionParams gmGlobal{};

    // --- ME fixture (the P2-5 MeEntryFixture shape) ---
    static constexpr std::uint32_t kMeStride = 128;
    static constexpr int kMeBorder = 16;
    static constexpr int kMeRows = 64 + 2 * kMeBorder;
    std::uint8_t refPad[kMeStride * kMeRows]{};
    std::uint8_t refPad1[kMeStride * kMeRows]{};
    std::uint8_t src64[64 * 64]{};
    motion::MeDsRef dsRef[2][4]{};
    motion::MeCandidate meCand[85 * 4]{};
    motion::Mv meMvPool[85 * 8]{};
    std::uint8_t totalIdx[85]{};
    std::uint8_t allowGm[4]{};
    std::uint32_t me8x8Var[4]{};
    std::uint32_t rcMeDist[4]{};
    std::uint32_t me64Dist[4]{};
    std::uint32_t me32Dist[4]{};
    std::uint32_t me16Dist[4]{};
    std::uint32_t me8Dist[4]{};
    motion::B64Geom b64Geom[4]{};
    motion::MeSbResults meSb{};
    motion::MeCtx me{};
    motion::PcsCtx mePcs{};
    motion::MeEntryCtx meFrame{};
    mdc::MdMeSbResults mdMe{};

    // --- the leaf geometry (64x64 for P2-10, 32x32 grid leaf for P2-11) ---
    LeafGeom leaf{};

    // --- AMVP (l5) + the l16 views the injectors read ---
    amvp::Av1Common cm{};
    amvp::MacroBlockD ampXd{};
    // The extent-filled owner-pointer grids: P2-11's 2x2 grid of 32x32 leaves
    // (l5 MbModeInfo for generate_av1_mvp_table / mode ctx; l16 InterBlockMi
    // for collect_neighbors_ref_counts / the fast-cost xd). Unwritten cells
    // point at the intra defaults; a decided leaf fills its 8x8 mi extent.
    amvp::MbModeInfo gridCells[4]{};
    amvp::MbModeInfo gridIntra{};
    amvp::MbModeInfo* miGrid[16 * 16]{};
    l16_rdo::InterBlockMi l16Cells[4]{};
    l16_rdo::InterBlockMi l16Intra{};
    const l16_rdo::InterBlockMi* l16Grid[16 * 16]{};
    amvp::WarpedMotionParams gmParams[8]{};
    amvp::CandidateMv amvpStack[amvp::kModeCtxRefFrames][8]{};
    std::uint8_t amvpRefCount[amvp::kModeCtxRefFrames]{};
    std::int16_t amvpModeCtx[amvp::kModeCtxRefFrames]{};
    gridctx::GridAmvpOutput mvp{};

    // --- the injector carriers ---
    InterInjectedCandidate injCand[kMaxCands]{};
    std::uint32_t candTotal{};
    l16_rdo::CmpStore cmpStore{};
    l16_rdo::InjCompCtrls compCtrls{};
    l16_rdo::Bipred3x3Ctrls bipCtrls{};
    l16_rdo::InjNsCtrls nsCtrls{};
    l16_rdo::InjNsWalls nsWalls{};
    l16_rdo::RefPruningCtrls pruning{};
    l16_rdo::RefResults filtering[11][2][4]{};
    l16_rdo::InjectedMvCarrier injected{};
    l16_rdo::ChooseBestMvCtx chooseBest{};
    l16_rdo::InjInterDriver drv{};
    l16_rdo::ObmcCtrlsCarrier obmcCtrls{};
    l16_rdo::WmParamsMd gmMd[8]{};
    std::uint8_t wmSampleInfoNum[64]{};
    l16_rdo::MeSbResults meView{};
    std::uint32_t mdStage0Count[l16_rdo::kCandClassTotalInj]{};
    l16_rdo::MvReferenceFrame refTypeArr[kMaxRefTypeIdx]{};
    std::uint32_t totRefFrameTypes{1};
    // 0 = the legacy single-list {LAST}; 1 = the artifact-C list
    // {LAST, BWDREF, LAST+BWDREF} with reference_mode SELECT.
    int refListMode{0};
    std::uint8_t enableMaskedCompound{0};

    // --- md stage-0 (FlCtx + candidate buffers) ---
    mdc::FlCtx fl{};
    mdc::MdCand fastCand[kMaxCands]{};
    mdc::MdCandBf bf[kMaxBufSlots]{};
    std::uint64_t fastCostArr[kMaxBufSlots]{};
    std::uint64_t fullCostArr[kMaxBufSlots]{};
    mdc::MdCandBf* bfPtrs[kMaxBufSlots]{};
    std::uint8_t predStore[kMaxBufSlots][64 * 64]{};
    std::int16_t residScratch[64 * 64]{};
    std::int32_t coeffScratch[64 * 64]{};
    std::uint32_t candSlotOf[kMaxCands]{};

    // --- P3-10: full-RD state (MDS1..MDS3 + productFullModeDecision) ---
    // The landed real-leaf carrier (l3 estimateTransformN2 + l16
    // quantizeInvQuantize + l3 invTransformReconWrapper) and its qindex-100
    // quantizer rows (the P3-4 real-leaf fixture layout: 8-bit rows built from
    // dcQuantQtx/acQuantQtx + the reference invert_quant formula).
    struct QuantBacking {
        l16_rdo::QuantTableBases bases;
        std::int16_t rows[3][7][256 * 8];
        const l16_rdo::QmVal* gq[16][3][l16_rdo::kTxSizesAll];
        const l16_rdo::QmVal* giq[16][3][l16_rdo::kTxSizesAll];
        l16_rdo::QuantInvQuantCarrier carrier;
    };
    QuantBacking quantBacking{};
    // Per-slot full-loop planes (indexed by candidate buffer slot; only the
    // candidate's own slot is ever written so the candidates cannot alias).
    std::uint8_t predUStore[kMaxBufSlots][32 * 32]{};
    std::uint8_t predVStore[kMaxBufSlots][32 * 32]{};
    std::int16_t residualYStore[kMaxBufSlots][64 * 64]{};
    std::int16_t residualUStore[kMaxBufSlots][32 * 32]{};
    std::int16_t residualVStore[kMaxBufSlots][32 * 32]{};
    std::uint8_t reconYStore[kMaxBufSlots][64 * 64]{};
    std::uint8_t reconUStore[kMaxBufSlots][32 * 32]{};
    std::uint8_t reconVStore[kMaxBufSlots][32 * 32]{};
    std::uint8_t quantYStore[kMaxBufSlots][64 * 64 * 4]{};
    std::uint8_t quantUStore[kMaxBufSlots][32 * 32 * 4]{};
    std::uint8_t quantVStore[kMaxBufSlots][32 * 32 * 4]{};
    std::uint8_t recCoeffYStore[kMaxBufSlots][64 * 64 * 4]{};
    std::uint8_t recCoeffUStore[kMaxBufSlots][32 * 32 * 4]{};
    std::uint8_t recCoeffVStore[kMaxBufSlots][32 * 32 * 4]{};
    std::int32_t txCoeffY[64 * 64]{};
    std::int32_t txCoeffU[32 * 32]{};
    std::int32_t txCoeffV[32 * 32]{};
    std::uint8_t cflTempLuma[64 * 64]{};
    // TX_PAD_2D = (MAX_TX_SIZE 64 + TX_PAD_HOR 4) * (64 + TX_PAD_VER 4) +
    // TX_PAD_END 16 = 4,640 bytes; md_coeff_contexts = kMaxTxSquare 4,096.
    std::uint8_t levelsBuf[(64 + 4) * (64 + 4) + 16]{};
    std::int8_t coeffContexts[l16_rdo::kMaxTxSquare]{};
    // TXS depth-1/2 candidate buffer scratch (performTxPartitioning owns the
    // init/update copy); luma-only Y planes at the 64x64 leaf stride.
    mdc::MdCand txCand[2]{};
    mdc::MdCandBf txBf[2]{};
    std::uint8_t txPredY[2][64 * 64]{};
    std::int16_t txResidualY[2][64 * 64]{};
    std::uint8_t txReconY[2][64 * 64]{};
    std::uint8_t txQuantY[2][64 * 64 * 4]{};
    std::uint8_t txRecCoeffY[2][64 * 64 * 4]{};
    // P3-6d: TXT per-tx-type scratch planes (the reference's
    // quant_coeff_ptr[tx_type] / recon_coeff_ptr[tx_type] / recon_ptr[tx_type]
    // for tx_type != DCT_DCT; index 0 - DCT_DCT - uses the candidate's own
    // planes). Bound onto FlCtx in configureFullRd.
    std::uint8_t txtQuantStore[16][64 * 64 * 4]{};
    std::uint8_t txtRecCoeffStore[16][64 * 64 * 4]{};
    std::uint8_t txtReconStore[16][64 * 64 * 2]{};
    mdc::PicBuf txtQuantViews[16];
    mdc::PicBuf txtRecCoeffViews[16];
    mdc::PicBuf txtReconViews[16];
    // txfm-context neighbour array (PU granularity 4: 16 entries for 64 px);
    // reset 0xFF per the reference md_txfm_context_array reset, updated per
    // decided leaf with the chosen tx size (mode_decision_update_neighbor_arrays).
    NeighborArrayUnit txfmNa{};
    std::uint8_t txfmTop[16]{};
    std::uint8_t txfmLeft[16]{};
    std::uint8_t aboveTxfmCtx[64]{};
    std::uint8_t leftTxfmCtx[64]{};
    // productFullModeDecision results.
    FullMdBlk fullMd{};
    std::uint32_t fullMdChosen{0};
    std::uint8_t fullMdValid{0};

    // --- ME MV bookkeeping for the trace ---
    std::int32_t meMv{};
    std::int32_t meFpMv{};
    std::uint32_t meSad{};
};

// Reset the 2x2 grid state: every mi cell points at an intra default (the
// reference's mi pointer grid always has a valid owner; a decided leaf fills
// its extent). Row-major 16x16 mi grid over the 64x64 frame.
void resetGrid(DecisionState& s) {
    s.gridIntra = amvp::MbModeInfo{};
    s.gridIntra.block_mi.mode = amvp::NEARESTMV;
    s.gridIntra.block_mi.ref_frame[0] = amvp::kIntraFrame;
    s.gridIntra.block_mi.ref_frame[1] = amvp::kNoneFrame;
    s.gridIntra.block_mi.use_intrabc = 0;
    s.gridIntra.bsize = (int)amvp::BLOCK_32X32;
    s.gridIntra.partition = (int)amvp::PARTITION_NONE;
    for (int i = 0; i < 16 * 16; ++i) s.miGrid[i] = &s.gridIntra;
    for (int i = 0; i < 4; ++i) {
        s.gridCells[i] = amvp::MbModeInfo{};
        s.l16Cells[i] = l16_rdo::InterBlockMi{};
    }
    s.l16Intra = l16_rdo::InterBlockMi{};
    s.l16Intra.mode = l16_rdo::NEARESTMV;
    s.l16Intra.refFrame[0] = l16_rdo::INTRA_FRAME_MV;
    s.l16Intra.refFrame[1] = l16_rdo::INTRA_FRAME_MV;
    for (int i = 0; i < 16 * 16; ++i) s.l16Grid[i] = &s.l16Intra;
    // P2-13: the OBMC neighbour grid starts all-intra (non-overlappable:
    // is_neighbor_overlappable reads ref_frame[0] > INTRA_FRAME) with a valid
    // 4x4 bsize so the walker's mi_step never sees a zero row.
    for (int i = 0; i < 256; ++i) {
        s.obmcGrid[i] = inter::ObmcNbMi{};
        s.obmcGrid[i].refFrame0 = 0;
        s.obmcGrid[i].refFrame1 = 0;
        s.obmcGrid[i].bsize = (std::uint8_t)entropy::BLOCK_4X4;
    }
    s.obmcWeightedPredReady = 0;
    s.overlappableNeighbors = 0;
}

// P2-15b: the reference's svt_aom_precompute_intra_pred_for_inter_intra
// (enc_intra_prediction.c:718-730 over intra_luma_prediction_for_interintra
// :658-716) for the top-left 32x32 leaf. At the picture origin every
// neighbour is unavailable, so build_intra_predictors resolves the defaults:
// DC 128, V 127, H 129, SMOOTH from above=127 / left=129 / corner=128 (the
// AV1 spec 7.11.2.2 unavailable-edge values, enc_intra_prediction.c:51-54,
// :86-98, :124-130, :154-160, :163-174). The luma predictors are the four
// INTERINTRA_MODES mapped through interintra_to_intra_mode.
void fillIiIntraBuffers(DecisionState& s) {
    std::uint8_t dummy[32] = {0};
    for (int j = 0; j < 4; ++j) {
        const int intraMode = inter::kInterintraToIntraMode[j];
        intra::buildIntraPredictors(s.iiIntraBuf[j], 32, intraMode, 0, 32, 32, 128, dummy, 0, 0, dummy,
                                    0, 0, intra::NeighborContext(), -1, false);
        s.iiIntraPtrs[j] = s.iiIntraBuf[j];
    }
}

// The predictIntra wall for the chroma planes of an inter-intra block
// (inter_intra_prediction calls it for planes 1/2 at the top-left origin,
// where the 16x16 chroma block's neighbours are unavailable too).
void iiPredictIntraAdapter(void* xd, int bsize, int txSize, int mode, int angleDelta, int usePalette,
                           void* paletteInfo, int filterIntraMode, const std::uint8_t* topNeighArray,
                           const std::uint8_t* leftNeighArray, inter::PictureBufferDesc* reconBuffer,
                           int colOff, int rowOff, int plane, int shape, std::uint32_t dstOffsetX,
                           std::uint32_t dstOffsetY, int bitDepth) {
    (void)xd; (void)txSize; (void)angleDelta; (void)usePalette; (void)paletteInfo;
    (void)filterIntraMode; (void)topNeighArray; (void)leftNeighArray; (void)colOff; (void)rowOff;
    (void)shape; (void)dstOffsetX; (void)dstOffsetY; (void)bitDepth; (void)bsize;
    assert(plane != 0 && bsize == (int)entropy::BLOCK_32X32);
    std::uint8_t* const dst = plane == 1 ? reconBuffer->uBuffer : reconBuffer->vBuffer;
    const int stride = plane == 1 ? reconBuffer->uStride : reconBuffer->vStride;
    std::uint8_t dummy[32] = {0};
    intra::buildIntraPredictors(dst, stride, mode, 0, 16, 16, 128, dummy, 0, 0, dummy, 0, 0,
                                intra::NeighborContext(), -1, false);
}

void predictInjected(DecisionState& s, InterInjectedCandidate& inj, std::uint8_t* dst, int dstStride,
                     std::uint8_t* uOut = nullptr, std::uint8_t* vOut = nullptr);

// inter_intra_search's luma prediction wall (mode_decision.c:380): regular
// inter prediction of the simple-translation candidate into predBuf (the
// reference's svt_aom_inter_prediction with is_interintra_used = 0, which
// interIntraSearch sets before calling).
void iiPredictAdapter(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* predBuf, int predStride) {
    predictInjected(*static_cast<DecisionState*>(ctxt), *cand, predBuf, predStride);
}

// Record a decided 32x32 leaf into both carrier grids (extent-filled over its
// 8x8 mi block), so the next leaf's AMVP scan / mode ctx / ref counts see
// exactly the neighbour the decoder will have decoded.
void putGridLeaf(DecisionState& s, int leafIndex, const InterInjectedCandidate& inj) {
    const int by = leafIndex / 2, bx = leafIndex % 2;
    const int miRow = by * 8, miCol = bx * 8;
    amvp::MbModeInfo& c = s.gridCells[leafIndex];
    c = amvp::MbModeInfo{};
    c.block_mi.mode = inj.mode;
    c.block_mi.mv[0].as_int = (std::uint32_t)inj.mv[0];
    c.block_mi.mv[1].as_int = (std::uint32_t)inj.mv[1];
    c.block_mi.ref_frame[0] = inj.refFrame[0];
    c.block_mi.ref_frame[1] = inj.refFrame[1];
    c.block_mi.use_intrabc = 0;
    c.bsize = (int)amvp::BLOCK_32X32;
    c.partition = (int)amvp::PARTITION_NONE;
    for (int r = 0; r < 8; ++r)
        for (int cc = 0; cc < 8; ++cc) s.miGrid[(miRow + r) * 16 + (miCol + cc)] = &c;

    l16_rdo::InterBlockMi& l = s.l16Cells[leafIndex];
    l = l16_rdo::InterBlockMi{};
    l.mode = (l16_rdo::PredictionMode)inj.mode;
    l.mv[0].as_int = (std::uint32_t)inj.mv[0];
    l.mv[1].as_int = (std::uint32_t)inj.mv[1];
    l.refFrame[0] = (l16_rdo::MvReferenceFrame)inj.refFrame[0];
    l.refFrame[1] = (l16_rdo::MvReferenceFrame)(inj.refFrame[1] < 0 ? 0 : inj.refFrame[1]);
    l.interpFilters = inj.interpFilters;
    l.motion_mode = l16_rdo::SIMPLE_TRANSLATION;
    l.useIntrabc = 0;
    // P2-15b: the decided leaf's inter-intra fields (the neighbour mbmi the
    // decoder would hold; no context getter reads them today, carried for
    // parity and the next-leaf diagnostics).
    l.isInterintraUsed = (std::uint8_t)inj.isInterintraUsed;
    l.interintraMode = inj.interintraMode;
    l.useWedgeInterintra = (std::uint8_t)inj.useWedgeInterintra;
    l.interintraWedgeIndex = (std::int8_t)inj.interintraWedgeIndex;
    for (int r = 0; r < 8; ++r)
        for (int cc = 0; cc < 8; ++cc) s.l16Grid[(miRow + r) * 16 + (miCol + cc)] = &l;

    // P2-13: mirror the decided leaf into the OBMC neighbour grid (the l17
    // walker reads ObmcNbMi: ref frames, bsize, mv[0], interp_filters).
    for (int r = 0; r < 8; ++r) {
        for (int cc = 0; cc < 8; ++cc) {
            inter::ObmcNbMi& o = s.obmcGrid[(miRow + r) * 16 + (miCol + cc)];
            o.refFrame0 = inj.refFrame[0];
            o.refFrame1 = inj.refFrame[1];
            o.bsize = (std::uint8_t)amvp::BLOCK_32X32;
            o.mv0.x = (std::int16_t)(inj.mv[0] & 0xFFFF);
            o.mv0.y = (std::int16_t)((inj.mv[0] >> 16) & 0xFFFF);
            o.interpFilters = (std::uint32_t)inj.interpFilters;
        }
    }
    s.obmcWeightedPredReady = 0;
}

// The prediction wall's ref / input descriptors for the cell / leaf.
void wirePrediction(DecisionState& s, const InterDecisionInput& in) {
    const LeafGeom& g = s.leaf;
    s.pcs = inter::PictureControlSetGetPicCarrier{};
    s.ppcs = inter::PictureParentControlSetGetPicCarrier{};
    s.ref0Obj = inter::EbReferenceObjectCarrier{};
    s.ref0Wrap = inter::EbObjectWrapperCarrier{&s.ref0Obj};
    s.encDec = inter::EncDecContextCarrier{};
    s.ref0Desc = inter::PictureBufferDesc{};
    s.ref0Desc.width = (int)kFrameW;
    s.ref0Desc.height = (int)kFrameH;
    s.ref0Desc.bitDepth = 8;
    s.ref0Desc.yStride = (int)in.refStrideY;
    s.ref0Desc.uStride = (int)in.refStrideU;
    s.ref0Desc.vStride = (int)in.refStrideV;
    s.ref0Desc.yBuffer = const_cast<std::uint8_t*>(in.refY);
    s.ref0Desc.uBuffer = const_cast<std::uint8_t*>(in.refU);
    s.ref0Desc.vBuffer = const_cast<std::uint8_t*>(in.refV);

    s.inputDesc = inter::PictureBufferDesc{};
    s.inputDesc.width = (int)kFrameW;
    s.inputDesc.height = (int)kFrameH;
    s.inputDesc.bitDepth = 8;
    s.inputDesc.yStride = (int)in.srcStrideY;
    s.inputDesc.uStride = 32;
    s.inputDesc.vStride = 32;
    s.inputDesc.yBuffer = const_cast<std::uint8_t*>(in.srcY);
    s.inputDesc.uBuffer = s.predUvScratch[0];
    s.inputDesc.vBuffer = s.predUvScratch[1];

    s.ref0Obj.referencePicture = &s.ref0Desc;
    s.pcs.ppcs = &s.ppcs;
    s.pcs.refPicPtrArray[0][0] = &s.ref0Wrap;
    // P2-12b: the list1 ref0 (BWDREF) reference for the compound cell.
    s.ref1Obj = inter::EbReferenceObjectCarrier{};
    s.ref1Wrap = inter::EbObjectWrapperCarrier{&s.ref1Obj};
    s.ref1Desc = inter::PictureBufferDesc{};
    s.ref1Desc.width = (int)kFrameW;
    s.ref1Desc.height = (int)kFrameH;
    s.ref1Desc.bitDepth = 8;
    s.ref1Desc.yStride = (int)in.ref1StrideY;
    s.ref1Desc.uStride = (int)in.ref1StrideU;
    s.ref1Desc.vStride = (int)in.ref1StrideV;
    s.ref1Desc.yBuffer = const_cast<std::uint8_t*>(in.ref1Y);
    s.ref1Desc.uBuffer = const_cast<std::uint8_t*>(in.ref1U);
    s.ref1Desc.vBuffer = const_cast<std::uint8_t*>(in.ref1V);
    s.ref1Obj.referencePicture = &s.ref1Desc;
    if (in.ref1Y != nullptr) {
        s.pcs.refPicPtrArray[1][0] = &s.ref1Wrap;
        s.pcs.refPicPtrArray[1][3] = &s.ref1Wrap;
    }
    s.ppcs.enhancedPic = &s.inputDesc;
    s.ppcs.isNotScaled = 1;
    s.ppcs.renderWidth = kFrameW;
    s.ppcs.renderHeight = kFrameH;
    s.ppcs.isRef = 0;
    s.ppcs.encDecPtr = &s.encDec;
    s.encDec.reconPic = &s.inputDesc;
    s.encDec.reconPic16bit = nullptr;

    s.obmcXd = inter::ObmcXd{};
    s.obmcXd.mi = &s.obmcGrid[g.miRow * 16 + g.miCol];
    s.obmcXd.miStride = 16;
    s.obmcXd.n4W = g.leafMi;
    s.obmcXd.n4H = g.leafMi;
    s.obmcXd.upAvailable = (g.miRow > 0) ? 1 : 0;
    s.obmcXd.leftAvailable = (g.miCol > 0) ? 1 : 0;
    s.obmcXd.bsize = (int)g.bsize;
    s.obmcXd.mbToLeftEdge = -(std::int32_t)g.px * 8;
    s.obmcXd.mbToRightEdge = (std::int32_t)(64 - g.px - g.bw) * 8;
    s.obmcXd.mbToTopEdge = -(std::int32_t)g.py * 8;
    s.obmcXd.mbToBottomEdge = (std::int32_t)(64 - g.py - g.bh) * 8;

    s.predC = inter::InterPredictionCarrier{};
    s.predC.pcs = &s.pcs;
    s.predC.superBlockSize = 64;
    s.predC.sfIdentity = inter::ScaleFactors{};
    s.predC.sfIdentity.xScaleFp = inter::kRefNoScale;
    s.predC.sfIdentity.yScaleFp = inter::kRefNoScale;
    s.predC.enableOrderHint = false;
    s.predC.orderHintBits = 7;
    s.predC.isNotScaled = 1;
    s.predC.enhancedPic = &s.inputDesc;
    s.predC.miCols = 16;
    s.predC.miRows = 16;
    s.predC.ssX = 1;
    s.predC.ssY = 1;
    s.predC.tmpConvBuf = s.tmpConvBuf;
    s.predC.segMaskBuf = s.segMaskBuf;
    s.predC.hasUv = 1;
    s.predC.intrapredBuf = nullptr;
    s.predC.blkGeomBwidth = g.bw;
    s.predC.blkGeomBheight = g.bh;
    s.predC.acBias = 0.0;
    s.predC.isISlice = 0;
    s.predC.temporalLayerIndex = 0;
    s.predC.yDequantQtx = s.yDequantQtx;
    s.predC.baseQIdx = (std::uint8_t)s.qindex;
    s.predC.bitDepth = 8;
    s.predC.encoderBitDepth = 8;
    s.predC.fullLambdaMd[0] = in.fullLambda;
    s.predC.fullLambdaMd[1] = 0;
    s.predC.mdStage = 0;
    s.predC.mdsDoIfs = (in.enableIfs != 0) ? 1 : 0;
    s.predC.mdsDoChroma = 0;
    s.predC.needHbdCompMds3 = 0;
    s.predC.shape = 0;
    s.predC.blkOrgX = (std::int32_t)g.px;
    s.predC.blkOrgY = (std::int32_t)g.py;
    s.predC.scratchPredictionPtr = &s.predDesc;
    s.predC.reconNeighY = nullptr;
    s.predC.reconNeighCb = nullptr;
    s.predC.reconNeighCr = nullptr;
    // P2-15: the IFS gate's isInterpNeededMd reads the frame-level GM wmtype
    // (identity for the IFS cell, the recovered model for a GM cell).
    std::memcpy(s.predC.gmWmtype, s.gmWmtype, sizeof(s.predC.gmWmtype));
    s.predC.enableDualFilter = 0;
    s.predC.interpolationFilter = (in.enableIfs != 0)
        ? (std::int32_t)convolve::InterpFilter::SWITCHABLE
        : (std::int32_t)convolve::InterpFilter::EIGHTTAP_REGULAR;
    s.predC.isNoiseLevel = 0;
    s.predC.pictureQp = 0;
    s.predC.vqIfs = 0;
    s.predC.predictIntra = nullptr;
    // P2-15b: the inter-intra prediction wall for the top-left leaf: the four
    // precomputed luma intra predictors + the chroma predictIntra callback.
    if (s.enableInterintra) {
        fillIiIntraBuffers(s);
        s.predC.intrapredBuf = s.iiIntraPtrs;
        s.predC.predictIntra = &iiPredictIntraAdapter;
    }
    s.predC.pack2d = nullptr;
    // P2-13: the OBMC prediction / precompute buffers on the dispatcher
    // carrier (inter_precompute_obmc_data reads obmc_buff_0/1 + obmc_conv_buf;
    // the ready flags start clear so the precompute runs for each leaf).
    s.predC.obmcBuff0 = s.obmcBuff0;
    s.predC.obmcBuff1 = s.obmcBuff1;
    s.predC.obmcConvBuf = s.obmcConvBuf;
    s.predC.obmcIsLumaNeigh10bit = 0;
    s.predC.obmcNeighborLumaPredReady = 0;
    s.predC.obmcNeighborChromaPredReady = 0;

    s.predCtx = inter::InterPdCtxCarrier{};
    s.predCtx.bwidth = g.bw;
    s.predCtx.bheight = g.bh;
    s.predCtx.bwidthUv = g.buv;
    s.predCtx.bheightUv = g.buvH;
    s.predCtx.bsize = (int)g.bsize;
    s.predCtx.bsizeUv = (int)(g.buv == 16 ? entropy::BLOCK_16X16 : entropy::BLOCK_32X32);
    s.predCtx.blkOrgX = (std::int32_t)g.px;
    s.predCtx.blkOrgY = (std::int32_t)g.py;
    s.predCtx.tmpConvBuf = s.tmpConvBuf;
    s.predCtx.xd = &s.obmcXd;
    s.predCtx.interpolationFilter = s.predC.interpolationFilter;
    // P2-15: the IFS search's getSwitchableRate reads the same
    // switchable_interp_fac_bits table as the fast cost.
    s.predCtx.switchableInterpFacBits =
        (in.enableIfs != 0) ? s.rate.me.switchableInterpFacBits : nullptr;
    s.predCtx.shape = 0;
}

// Fill the fast-cost pcs window (frame-1 header constants).
void wireRateContext(DecisionState& s) {
    s.frmHdr = l16_rdo::InterCostFrmHdr{};
    s.frmHdr.reference_mode = l16_rdo::SINGLE_REFERENCE;
    s.frmHdr.interpolation_filter = (std::int32_t)l16_rdo::EIGHTTAP_REGULAR_L16;
    s.frmHdr.is_motion_mode_switchable = 0;
    s.frmHdr.force_integer_mv = 0;
    s.frmHdr.allow_warped_motion = 0;
    s.frmHdr.allow_screen_content_tools = 0;
    s.frmHdr.skip_mode_flag = 0;

    s.seqHdr = l16_rdo::InterSeqHeader{};
    s.seqHdr.orderHintInfo.enableOrderHint = 0;
    s.seqHdr.orderHintInfo.enableJntComp = 0;
    s.seqHdr.orderHintInfo.enableRefFrameMvs = 0;
    s.seqHdr.orderHintInfo.orderHintBits = 0;
    s.seqHdr.enableInterintraCompound = 0;
    s.seqHdr.enableMaskedCompound = 0;
    s.seqHdr.enableDualFilter = 0;

    std::memset(s.gmWmtype, 0, sizeof(s.gmWmtype));
    s.icPcs = InterCostPcs{};
    s.icPcs.frm_hdr = &s.frmHdr;
    s.icPcs.seq_header = &s.seqHdr;
    std::memcpy(s.icPcs.gm_wmtype, s.gmWmtype, sizeof(s.icPcs.gm_wmtype));
    s.icPcs.cur_order_hint = 0;
    std::memset(s.icPcs.ref_order_hint, 0, sizeof(s.icPcs.ref_order_hint));
}

// P2-13: the motion-mode frame-header flags on the fast-cost window. The
// header writer (l8 V6) emits the same bits in the emitted stream.
void applyMotionModeHeader(DecisionState& s, const InterDecisionInput& in) {
    if (in.enableObmc != 0 || in.enableWarped != 0) s.frmHdr.is_motion_mode_switchable = 1;
    if (in.enableWarped != 0) s.frmHdr.allow_warped_motion = 1;
    // P2-15: the switchable interpolation_filter frame-header field + MDS0 IFS.
    if (in.enableIfs != 0) {
        s.frmHdr.interpolation_filter = l16_rdo::kSwitchableFilterL16;
        s.ifsLevel = 1;  // IFS_MDS0 (definitions.h:858-864)
    }
    // P2-15b: the SPS enable_interintra_compound bit: the fast cost charges
    // the interintra_cdf session-flag rate for every allowed 32x32 candidate
    // and the emission writer gates the II symbol block on it.
    if (in.enableInterintra != 0) {
        s.enableInterintra = 1;
        s.seqHdr.enableInterintraCompound = 1;
    }
}

// Build the fast-cost context for the cell's no-neighbour, single-ref-array
// surface.
void fillInterCostCtx(DecisionState& s) {
    InterCostCtx& c = s.icCtx;
    c = InterCostCtx{};
    c.md_rate_est_ctx = &s.rate.me;
    c.nmvVecCost = s.rate.mvRate.nmvVecCost;
    c.nmvCostStack = s.rate.mvRate.nmvCostStack;
    c.mbmi = &s.icMbmi;
    c.xd = &s.icXd;
    c.bsize = (l16_rdo::BlockSize)s.leaf.bsizeL16;
    c.blkWidth = s.leaf.bw;
    c.blkHeight = s.leaf.bh;
    c.skip_mode_ctx = 0;
    std::memcpy(c.inter_mode_ctx, s.interModeCtx, sizeof(c.inter_mode_ctx));
    c.approx_inter_rate = 0;
    c.ifs_level = (std::int32_t)s.ifsLevel;
    c.is_inter_ctx = 0;
    c.overlappable_neighbors = s.overlappableNeighbors;
    c.tot_ref_frame_types = (std::uint8_t)s.totRefFrameTypes;
    for (int i = 0; i < kMaxRefTypeIdx; ++i) c.ref_frame_type_arr[i] = s.refTypeArr[i];
    std::memcpy(c.estimate_ref_frames_num_bits, s.estimateRefBits, sizeof(c.estimate_ref_frames_num_bits));
    for (int i = 0; i < kMaxRefTypeIdx; ++i) {
        for (int j = 0; j < 8; ++j) {
            c.ref_mv_stack[i][j].this_mv = s.refMvStack[i][j].this_mv;
            c.ref_mv_stack[i][j].comp_mv = s.refMvStack[i][j].comp_mv;
            c.ref_mv_stack[i][j].weight = s.refMvStack[i][j].weight;
        }
    }
}

// The decision state prologue: rate tables + the fast-cost window + the
// ref-frames-number-bits derivation.
// Build the production subpel controls from the same ENC_MR mode-config
// derivation used by configureFullRd. Must be installed before refineLeafMe
// (decideInterBlock64/decideInterGrid2x2 call refineLeafMe before runStage0).
mdc::MdSubPelCtrls deriveProductionSubpelCtrls() {
    using namespace l16_rdo::mode_config;
    MdCfgPcs pcs{};
    pcs.encMode = ENC_MR;
    MdCfgOut out{};
    deriveMdCfgDefault(pcs, &out);
    return deriveInterDecisionSubpelCtrls(out.meSubpelLevel);
}

void prepareDecisionState(DecisionState& s, std::int32_t qindex, std::uint32_t fullLambda,
                          std::uint8_t allowHighPrecisionMv) {
    s.qindex = qindex;
    // G2: controls must be live before refineLeafMe, which runs before
    // runStage0/configureFullRd in both production decision drivers.
    s.subpelCtrls = deriveProductionSubpelCtrls();
    (void)fullLambda;
    buildDefaultInterRateTables(&s.rate, qindex, allowHighPrecisionMv);
    wireRateContext(s);

    // P2-15: the 8-bit y_dequant_qtx rows (md_config_process.c:126-135): [0]
    // = dcQuantQtx, [1..7] = acQuantQtx for the 8-bit deq table. The IFS
    // search's model_rd_for_sb reads [baseQIdx][1].
    for (int q = 0; q < 256; ++q) {
        s.yDequantQtx[q][0] = l15_rc::dcQuantQtx(q, 0, 8);
        const std::int16_t ac = l15_rc::acQuantQtx(q, 0, 8);
        for (int i = 1; i < 8; ++i) s.yDequantQtx[q][i] = ac;
    }

    s.icMbmi = l16_rdo::InterBlockMi{};
    s.icMbmi.mode = (l16_rdo::PredictionMode)13;  // NEARESTMV
    s.icMbmi.refFrame[0] = (l16_rdo::MvReferenceFrame)1;
    s.icMbmi.refFrame[1] = (l16_rdo::MvReferenceFrame)0;
    s.icXd = l16_rdo::InterCtxXd{};
    s.icXd.mi = nullptr;
    s.icXd.miStride = 16;
    s.icXd.above_mbmi = nullptr;
    s.icXd.left_mbmi = nullptr;
    s.icXd.upAvailable = 0;
    s.icXd.leftAvailable = 0;
    std::memset(s.icXd.neighborsRefCounts, 0, sizeof(s.icXd.neighborsRefCounts));
    std::memset(s.icXd.refMvCount, 0, sizeof(s.icXd.refMvCount));
    std::memset(s.interModeCtx, 0, sizeof(s.interModeCtx));
    std::memset(s.refMvCount, 0, sizeof(s.refMvCount));
    std::memset(s.refMvStack, 0, sizeof(s.refMvStack));
    std::memset(s.estimateRefBits, 0, sizeof(s.estimateRefBits));
    std::memset(s.refTypeArr, 0, sizeof(s.refTypeArr));
    s.refTypeArr[0] = (l16_rdo::MvReferenceFrame)1;  // LAST_FRAME
    s.totRefFrameTypes = 1;
    s.refListMode = 0;

    fillInterCostCtx(s);
    l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
    std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));
}

// ---------------------------------------------------------------------------
// The prediction callable (fastLoopCore predTable[1]).
// ---------------------------------------------------------------------------
void interPredictCb(mdc::FlCtx& f, mdc::MdCandBf& cand_bf);

// P2-13b: the l16 carrier's wm params -> the l17 prediction shape. The
// WARPED_CAUSAL path needs the derived shear quad (alpha/beta/gamma/delta),
// which the reference's find_projection sets through svt_get_shear_params;
// the l16 carrier keeps only wmtype + wmmat, so the quad is re-derived from
// wmmat with the landed getShearParams (idempotent over the same wmmat).
l17_inter::WarpedMotionParams toL17Wm(const l16_rdo::WmParamsMd& w, bool applyShear) {
    l17_inter::WarpedMotionParams out{};
    out.wmtype = (l17_inter::TransformationType)w.wmtype;
    for (int i = 0; i < 6; ++i) out.wmmat[i] = w.wmmat[i];
    out.alpha = 0;
    out.beta = 0;
    out.gamma = 0;
    out.delta = 0;
    out.invalid = 0;
    if (applyShear && out.wmtype > l17_inter::Translation) {
        (void)l17_inter::getShearParams(&out);
    }
    return out;
}

// P2-13b: predict one l16 injected candidate into dst (block-sized, stride
// dstStride) through the l17 dispatcher with its motion mode and recovered
// warp parameters. Shared by the mdStage0 prediction callable and the wm
// motion refinement's inner prediction call (mode_decision.c:1992-2011).
void predictInjected(DecisionState& s, InterInjectedCandidate& inj, std::uint8_t* dst, int dstStride,
                     std::uint8_t* uOut, std::uint8_t* vOut) {
    s.predDesc = inter::PictureBufferDesc{};
    s.predDesc.width = (int)s.leaf.bw;
    s.predDesc.height = (int)s.leaf.bh;
    s.predDesc.bitDepth = 8;
    s.predDesc.yStride = dstStride;
    // P3-10: block-local chroma stride (leaf chroma width: 32 for a 64x64
    // leaf, 16 for a 32x32 grid leaf). The injection/search callers write
    // into the shared 32x32 scratch with the same block-local footprint.
    s.predDesc.uStride = (std::int32_t)s.leaf.buv;
    s.predDesc.vStride = (std::int32_t)s.leaf.buvH;
    s.predDesc.yBuffer = dst;
    // P3-10: the full-loop MDS3 chroma pass predicts into the candidate
    // buffer's own U/V planes (uOut/vOut); the injection/search callers keep
    // the shared scratch planes.
    s.predDesc.uBuffer = (uOut != nullptr) ? uOut : s.predUvScratch[0];
    s.predDesc.vBuffer = (vOut != nullptr) ? vOut : s.predUvScratch[1];
    s.predC.scratchPredictionPtr = &s.predDesc;

    inter::InterpCand ic{};
    ic.blockMi.mv[0].x = (std::int16_t)(inj.mv[0] & 0xFFFF);
    ic.blockMi.mv[0].y = (std::int16_t)((inj.mv[0] >> 16) & 0xFFFF);
    ic.blockMi.mv[1].x = (std::int16_t)(inj.mv[1] & 0xFFFF);
    ic.blockMi.mv[1].y = (std::int16_t)((inj.mv[1] >> 16) & 0xFFFF);
    ic.blockMi.interpFilters = (std::uint32_t)inj.interpFilters;
    ic.blockMi.refFrame[0] = (std::uint8_t)inj.refFrame[0];
    ic.blockMi.refFrame[1] = (std::uint8_t)(inj.refFrame[1] < 0 ? 0 : inj.refFrame[1]);
    ic.blockMi.useIntrabc = (std::uint8_t)inj.useIntrabc;
    ic.blockMi.mode = inj.mode;
    ic.blockMi.motionMode = inj.motionMode;
    ic.blockMi.interinterComp.type = (inter::CompoundType)inj.compoundType;
    ic.blockMi.interinterComp.wedgeIndex = (std::uint8_t)inj.wedgeIndex;
    ic.blockMi.interinterComp.wedgeSign = (std::uint8_t)inj.wedgeSign;
    ic.blockMi.interinterComp.maskType = (inter::DiffwtdMaskType)inj.maskType;
    ic.blockMi.compoundIdx = (std::uint8_t)inj.compoundIdx;
    // P2-15b: the inter-intra fields: the l17 interPrediction's II arm reads
    // isInterintraUsed + the mode and combines the precomputed intra
    // predictors (luma) / predictIntra output (chroma) with the inter
    // prediction.
    ic.blockMi.isInterintraUsed = (std::uint8_t)inj.isInterintraUsed;
    ic.blockMi.interintraMode = inj.interintraMode;
    ic.blockMi.useWedgeInterintra = (std::uint8_t)inj.useWedgeInterintra;
    ic.blockMi.interintraWedgeIndex = inj.interintraWedgeIndex;
    ic.pred = &s.predDesc;
    ic.validLumaPred = 0;
    ic.skipModeAllowed = 0;
    ic.fastLumaRate = 0;
    // WARPED_CAUSAL and nontranslational GLOBALMV (is_global_mv_block) both run
    // the l17 warp predictor and need the shear quad; plain translation (and
    // SIMPLE) does not.
    ic.wmParams0 = toL17Wm(inj.wmParamsL0,
                           inj.motionMode == 2 ||
                               inj.wmParamsL0.wmtype > l16_rdo::TRANSLATION_TT);
    ic.wmParams1 = toL17Wm(inj.wmParamsL1, false);

    inter::interPuPredictionAv1(0, s.predC, s.predCtx, ic);
    // P2-15: interpolation_filter_search writes the selected filter pack into
    // the candidate's blockMi; carry it back so the fast cost, the trace and
    // the emitter all read the decided filter.
    inj.interpFilters = (std::int32_t)ic.blockMi.interpFilters;
}

void interPredictCb(mdc::FlCtx& f, mdc::MdCandBf& cand_bf) {
    DecisionState* s = static_cast<DecisionState*>(f.driverCtx);
    const mdc::MdCand& c = *cand_bf.cand;
    // P2-13b: fastCand is indexed 1:1 with injCand (runStage0 copies every
    // injected candidate in injection order), so the predicted candidate's
    // recovered warp parameters are read from the matching injector entry.
    const int ci = (int)(cand_bf.cand - s->fastCand);
    if (ci >= 0 && ci < kMaxCands && ci < (int)s->candTotal) {
        // P3-10: mirror the full-loop stage controls onto the prediction
        // carrier (MDS1 luma-only, MDS3 chroma full mask, IFS only at its
        // configured stage).
        s->predC.mdStage = f.mdStage;
        s->predC.mdsDoChroma = f.mds_do_chroma ? 1 : 0;
        s->predC.mdsDoIfs = f.mds_do_ifs ? 1 : 0;
        predictInjected(*s, s->injCand[ci], cand_bf.pred.buf, (int)cand_bf.pred.stride,
                        cand_bf.pred.u_buf, cand_bf.pred.v_buf);
        // The MdCand the fast cost reads is the same fastCand[ci]: publish the
        // IFS-selected filter pack (mdStage0 reset it to the default before
        // prediction).
        s->fastCand[ci].interp_filters = (std::uint32_t)s->injCand[ci].interpFilters;
        return;
    }
    // Defensive fallback: the MdCand projection without wm params (non-warped
    // cells keep IDENTITY either way).
    s->predDesc = inter::PictureBufferDesc{};
    s->predDesc.width = (int)s->leaf.bw;
    s->predDesc.height = (int)s->leaf.bh;
    s->predDesc.bitDepth = 8;
    s->predDesc.yStride = (int)cand_bf.pred.stride;
    s->predDesc.uStride = 32;
    s->predDesc.vStride = 32;
    s->predDesc.yBuffer = cand_bf.pred.buf;
    s->predDesc.uBuffer = s->predUvScratch[0];
    s->predDesc.vBuffer = s->predUvScratch[1];
    s->predC.scratchPredictionPtr = &s->predDesc;

    inter::InterpCand ic{};
    ic.blockMi.mv[0].x = (std::int16_t)(c.mv_as_int[0] & 0xFFFF);
    ic.blockMi.mv[0].y = (std::int16_t)((c.mv_as_int[0] >> 16) & 0xFFFF);
    ic.blockMi.mv[1].x = (std::int16_t)(c.mv_as_int[1] & 0xFFFF);
    ic.blockMi.mv[1].y = (std::int16_t)((c.mv_as_int[1] >> 16) & 0xFFFF);
    ic.blockMi.interpFilters = c.interp_filters;
    ic.blockMi.refFrame[0] = (std::uint8_t)c.ref_frame[0];
    ic.blockMi.refFrame[1] = (std::uint8_t)(c.ref_frame[1] < 0 ? 0 : c.ref_frame[1]);
    ic.blockMi.useIntrabc = c.use_intrabc;
    ic.blockMi.mode = (int)c.mode;
    ic.blockMi.motionMode = (int)c.motion_mode;
    ic.blockMi.interinterComp.type = (inter::CompoundType)c.interinter_type;
    ic.blockMi.interinterComp.wedgeIndex = c.wedge_index;
    ic.blockMi.interinterComp.wedgeSign = c.wedge_sign;
    ic.blockMi.interinterComp.maskType = (inter::DiffwtdMaskType)c.mask_type;
    ic.blockMi.compoundIdx = c.compound_idx;
    ic.blockMi.isInterintraUsed = c.is_interintra_used;
    ic.blockMi.interintraMode = c.interintra_mode;
    ic.blockMi.useWedgeInterintra = c.use_wedge_interintra;
    ic.blockMi.interintraWedgeIndex = c.interintra_wedge_index;
    ic.pred = &s->predDesc;
    ic.validLumaPred = 0;
    ic.skipModeAllowed = 0;
    ic.fastLumaRate = 0;
    ic.wmParams0 = l17_inter::WarpedMotionParams{};
    ic.wmParams0.wmtype = l17_inter::Identity;
    ic.wmParams1 = l17_inter::WarpedMotionParams{};
    ic.wmParams1.wmtype = l17_inter::Identity;

    inter::interPuPredictionAv1(0, s->predC, s->predCtx, ic);
}

// P2-13b: the wm motion refinement's inner prediction callable
// (mode_decision.c:1992-2011: svt_aom_inter_prediction over the candidate
// with its recovered wm_params_l0 into the scratch predictor).
void wmPredictAdapter(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* predBuf, int predStride) {
    predictInjected(*static_cast<DecisionState*>(ctxt), *cand, predBuf, predStride);
}

// ---------------------------------------------------------------------------
// The fast-cost callable (fastLoopCore fastCostTable[1]).
// ---------------------------------------------------------------------------
std::uint64_t interFastCostCb(mdc::FlCtx& f, mdc::MdCandBf& cand_bf, std::uint64_t full_lambda,
                              std::uint64_t luma_fast_dist) {
    DecisionState* s = static_cast<DecisionState*>(f.driverCtx);
    const mdc::MdCand& c = *cand_bf.cand;
    const int candIdx = (int)(cand_bf.cand - s->fastCand);

    InterCostCand costCand{};
    costCand.block_mi.mode = (l16_rdo::PredictionMode)c.mode;
    costCand.block_mi.mv[0].as_int = (std::uint32_t)c.mv_as_int[0];
    costCand.block_mi.mv[1].as_int = (std::uint32_t)c.mv_as_int[1];
    costCand.block_mi.refFrame[0] = (l16_rdo::MvReferenceFrame)c.ref_frame[0];
    // P2-13: keep NONE_FRAME (-1) as the reference candidate carries it. The
    // motion-mode rate gate reads rf[1] != INTRA_FRAME (entropy_coding.c:1160
    // is_motion_variation_allowed_compound) and the reference single-ref
    // candidates carry NONE_FRAME, not INTRA_FRAME; mapping -1 -> 0 here
    // silently zeroed the OBMC/warped rate (found in the P2-13a OBMC trace:
    // simple and OBMC candidates had identical fast cost).
    costCand.block_mi.refFrame[1] = (l16_rdo::MvReferenceFrame)c.ref_frame[1];
    costCand.block_mi.interpFilters = c.interp_filters;
    costCand.block_mi.interinter_comp.type = (std::int32_t)c.interinter_type;
    costCand.block_mi.interinter_comp.wedge_index = (std::int32_t)c.wedge_index;
    costCand.block_mi.interinter_comp.mask_type = (std::int32_t)c.mask_type;
    costCand.block_mi.motion_mode = (l16_rdo::MotionMode)c.motion_mode;
    costCand.block_mi.numProjRef = (std::uint8_t)c.num_proj_ref;
    // P2-15b: the candidate's real inter-intra fields (the fast cost charges
    // interintra_cdf[group][is_interintra_used], interintra_mode_cdf and the
    // wedge flag/index when the SPS bit is on).
    costCand.block_mi.interintraMode = c.interintra_mode;
    costCand.block_mi.interintraWedgeIndex = c.interintra_wedge_index;
    costCand.block_mi.isInterintraUsed = c.is_interintra_used;
    costCand.block_mi.useWedgeInterintra = c.use_wedge_interintra;
    costCand.block_mi.compGroupIdx = c.comp_group_idx;
    costCand.block_mi.compoundIdx = c.compound_idx;
    costCand.block_mi.skip = 0;
    costCand.block_mi.skipMode = 0;
    costCand.block_mi.useIntrabc = c.use_intrabc;
    costCand.pred_mv[0].as_int = (std::uint32_t)c.pred_mv_as_int[0];
    costCand.pred_mv[1].as_int = (std::uint32_t)c.pred_mv_as_int[1];
    costCand.skip_mode_allowed = false;
    // The MdCand projection has no drl_index field: read the injected
    // candidate's drlIndex (P2-11 BR leaf drl 1; P2-10 cells all drl 0).
    costCand.drl_index = (candIdx >= 0 && candIdx < kMaxCands) ? s->injCand[candIdx].drlIndex : 0;

    fillInterCostCtx(*s);

    InterCostCandBuf buf{};
    buf.cand = &costCand;
    buf.fast_luma_rate = 0;
    buf.fast_chroma_rate = 0;
    const std::uint64_t cost =
        l16_rdo::svtAomInterFastCost(&s->icCtx, &s->icPcs, &buf, full_lambda, luma_fast_dist);
    cand_bf.fast_luma_rate = buf.fast_luma_rate;
    cand_bf.fast_chroma_rate = buf.fast_chroma_rate;

    if (s->capture) {
        const int ci = (int)(cand_bf.cand - s->fastCand);
        if (ci >= 0 && ci < kMaxCands) {
            s->candLumaDist[ci] = luma_fast_dist;
            s->candCost[ci] = cost;
            s->candLumaRate[ci] = buf.fast_luma_rate;
            s->candChromaRate[ci] = buf.fast_chroma_rate;
        }
    }
    return cost;
}

// ---------------------------------------------------------------------------
// The AMVP step: generate_av1_mvp_table over the extent-filled neighbour grid
// (P2-10: single 64x64 leaf with no neighbours; P2-11: a 32x32 grid leaf whose
// above/left mbmi were decoded by the earlier Z-order leaves). Also fills the
// l16 fast-cost xd neighbour surface (above/left InterBlockMi + ref counts).
// ---------------------------------------------------------------------------
void buildAmvp(DecisionState& s, const InterDecisionInput& in) {
    const LeafGeom& g = s.leaf;
    gridctx::GridAmvpInput gi{};
    gi.grid = s.miGrid;
    gi.miRows = 16;
    gi.miCols = 16;
    gi.miStride = 16;
    gi.miRow = g.miRow;
    gi.miCol = g.miCol;
    gi.leafMi = g.leafMi;
    gi.bsize = (int)g.bsize;
    gi.blkOrgX = (std::int32_t)g.px;
    gi.blkOrgY = (std::int32_t)g.py;
    gi.sbSize = (int)amvp::BLOCK_64X64;
    gi.allowHighPrecisionMv = in.allowHighPrecisionMv;
    // P4-12m: seed the ref-MV stack's LAST global-motion model so the empty
    // stack slots take the global MV (the decoder's rule). Only the explicit
    // frame-level preset does this: the 2x2 artifact grid driver's estimated-GM
    // path keeps its pre-P4-12m stack behaviour, which the committed dtrace5
    // rows measure (P2-14a leaves 0/1/2/3 refMvCount 0; leaf 0 NEARESTMV mv 0).
    if (in.gmPresetWmtype != 0) {
        gi.gmWmtype = in.gmPresetWmtype;
        for (int k = 0; k < 6; ++k) gi.gmWmmat[k] = in.gmPresetWmmat[k];
    }
    gridctx::GridAmvpOutput out{};
    gridctx::gridAmvp(gi, &out);
    s.mvp = out;

    s.cm = amvp::Av1Common{};
    s.cm.mi_rows = 16;
    s.cm.mi_cols = 16;
    s.cm.mi_stride = 16;
    for (int i = 0; i < amvp::kRefFrames; ++i) s.cm.ref_frame_sign_bias[i] = 0;
    s.ampXd = amvp::MacroBlockD{};
    s.ampXd.mi = &s.miGrid[g.miRow * 16 + g.miCol];
    s.ampXd.mi_stride = 16;
    s.ampXd.mi_row = g.miRow;
    s.ampXd.mi_col = g.miCol;
    s.ampXd.n4_w = g.leafMi;
    s.ampXd.n4_h = g.leafMi;
    s.ampXd.n8_w = g.leafMi;
    s.ampXd.n8_h = g.leafMi;
    s.ampXd.up_available = (g.miRow > 0) ? 1 : 0;
    s.ampXd.left_available = (g.miCol > 0) ? 1 : 0;
    s.ampXd.above_mbmi = (g.miRow > 0) ? s.miGrid[(g.miRow - 1) * 16 + g.miCol] : nullptr;
    s.ampXd.left_mbmi = (g.miCol > 0) ? s.miGrid[g.miRow * 16 + g.miCol - 1] : nullptr;

    // P2-13: svt_av1_count_overlappable_neighbors (adaptive_mv_pred.c:1893-
    // 1906) over the decoded-neighbour owner grid - the same count the
    // decoder derives. Drives obmcMotionModeAllowed / warpedMotionModeAllowed
    // and the fast-cost motion-mode rate.
    s.overlappableNeighbors =
        amvp::countOverlappableNeighbors(s.cm, s.ampXd, (int)g.bsize, g.miRow, g.miCol);

    // The l16 view the injectors / choose-best / fast cost read (same layouts).
    static_assert(sizeof(amvp::Mv) == sizeof(l16_rdo::Mv), "Mv layout");
    static_assert(sizeof(amvp::CandidateMv) == sizeof(l16_rdo::CandidateMv), "CandidateMv layout");
    for (int i = 0; i < kMaxRefTypeIdx; ++i) {
        s.amvpRefCount[i] = out.count[i];
        s.amvpModeCtx[i] = out.modeCtx[i];
        std::memcpy(s.amvpStack[i], out.stack[i], sizeof(s.amvpStack[i]));
        s.refMvCount[i] = out.count[i];
        s.interModeCtx[i] = out.modeCtx[i];
        for (int j = 0; j < 8; ++j) {
            std::memcpy(&s.refMvStack[i][j], &out.stack[i][j], sizeof(s.refMvStack[i][j]));
        }
    }

    // The l16 fast-cost neighbor surface: above/left InterBlockMi from the
    // decoded leaves, neighbor ref counts from the l7-mirroring rule.
    // P2-15: InterCtxXd.mi is the CURRENT cell's slot in the owner pointer
    // array (inter_ctx.h:128-129: mi[-1] = left, mi[-miStride] = above,
    // mi[0] = current); the IFS switchable-interp context indexes it.
    s.icXd = l16_rdo::InterCtxXd{};
    s.icXd.mi = &s.l16Grid[g.miRow * 16 + g.miCol];
    s.icXd.miStride = 16;
    s.icXd.upAvailable = (g.miRow > 0) ? 1 : 0;
    s.icXd.leftAvailable = (g.miCol > 0) ? 1 : 0;
    s.icXd.above_mbmi = (g.miRow > 0) ? s.l16Grid[(g.miRow - 1) * 16 + g.miCol] : nullptr;
    s.icXd.left_mbmi = (g.miCol > 0) ? s.l16Grid[g.miRow * 16 + g.miCol - 1] : nullptr;
    for (int i = 0; i < kMaxRefTypeIdx && i < (int)sizeof(s.icXd.refMvCount); ++i) {
        s.icXd.refMvCount[i] = s.refMvCount[i];
    }
    l16_rdo::collectNeighborsRefCounts(&s.icXd);
}

// The choose-best-av1-mv-pred callback readRefineMeMvs uses.
void chooseBestCb(mdc::FlCtx& f, std::int32_t refPair, pipeline::Mv2 meMv, pipeline::Mv2* bestPredMv) {
    DecisionState* s = static_cast<DecisionState*>(f.driverCtx);
    l16_rdo::Mv mv0;
    mv0.as_int = meMv.as_int;
    l16_rdo::Mv zero;
    zero.as_int = 0;
    l16_rdo::Mv best[2];
    best[0].as_int = 0;
    best[1].as_int = 0;
    std::uint8_t drl = 0;
    l16_rdo::chooseBestAv1MvPred(s->refMvStack, s->refMvCount, false, 0, s->rate.mvRate.nmvVecCost,
                                 s->rate.mvRate.nmvCostStack, s->rate.me.drlModeFacBits,
                                 (l16_rdo::MvReferenceFrame)refPair, l16_rdo::NEWMV_PM, mv0, zero, &drl,
                                 best);
    bestPredMv[0].as_int = best[0].as_int;
    bestPredMv[1].as_int = best[1].as_int;
    f.ref_mv = bestPredMv[0];
}

// ---------------------------------------------------------------------------
// The ME steps: the P2-5 motionEstimationB64 entry for b64 0 (64x64 frame,
// once; the b64 ME fills per-PU MVs for all 85 PUs) + readRefineMeMvs with the
// real pruned subpel tree for the current leaf geometry (P2-10: the single
// 64x64 leaf; P2-11: each 32x32 grid leaf reads its own PU slot 1..4).
// ---------------------------------------------------------------------------
void runMeB64(DecisionState& s, const InterDecisionInput& in) {
    const int border = DecisionState::kMeBorder;
    const std::uint32_t st = DecisionState::kMeStride;
    std::memset(s.refPad, 0, sizeof(s.refPad));
    for (int r = 0; r < DecisionState::kMeRows; ++r) {
        for (std::uint32_t c = 0; c < st; ++c) {
            const int ry = std::max(0, std::min(63, r - border));
            const int rx = std::max(0, std::min(63, (int)c - border));
            s.refPad[(std::size_t)r * st + c] = in.refY[(std::size_t)ry * in.refStrideY + rx];
        }
    }
    std::memset(s.src64, 0, sizeof(s.src64));
    for (std::uint32_t r = 0; r < 64; ++r) {
        std::memcpy(s.src64 + r * 64, in.srcY + (std::size_t)r * in.srcStrideY, 64);
    }
    // P2-12b: the second ME reference (list1 ref0 = BWDREF plane).
    if (in.ref1Y != nullptr) {
        std::memset(s.refPad1, 0, sizeof(s.refPad1));
        for (int r = 0; r < DecisionState::kMeRows; ++r) {
            for (std::uint32_t c = 0; c < st; ++c) {
                const int ry = std::max(0, std::min(63, r - border));
                const int rx = std::max(0, std::min(63, (int)c - border));
                s.refPad1[(std::size_t)r * st + c] = in.ref1Y[(std::size_t)ry * in.ref1StrideY + rx];
            }
        }
    }

    s.me = motion::MeCtx{};
    s.me.numOfListToSearch = (in.ref1Y != nullptr) ? 2 : 1;
    s.me.numOfRefPicToSearch[0] = 1;
    s.me.numOfRefPicToSearch[1] = (in.ref1Y != nullptr) ? 1 : 0;
    s.me.temporalLayerIndex = 1;
    s.me.meSearchMethod = motion::kFullSadSearch;
    s.me.hmeSearchMethod = motion::kFullSadSearch;
    s.me.b64SrcPtr = s.src64;
    s.me.b64SrcStride = 64;
    s.me.b64Width = 64;
    s.me.b64Height = 64;
    s.me.meStaticB64Th = 0;  // force the real search
    s.me.meSa.saMin.width = 8;
    s.me.meSa.saMin.height = 8;
    s.me.meSa.saMax.width = 8;
    s.me.meSa.saMax.height = 8;

    std::memset(s.dsRef, 0, sizeof(s.dsRef));
    motion::RefPic p{};
    p.yBuffer = s.refPad + border * st + border;
    p.yStride = st;
    p.width = 64;
    p.height = 64;
    p.border = border;
    motion::RefPic p1 = p;
    p1.yBuffer = s.refPad1 + border * st + border;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            s.dsRef[l][r] = motion::MeDsRef{};
            if (l == 0 && r == 0) {
                s.dsRef[l][r].picture = p;
                s.dsRef[l][r].quarterPicture = p;
                s.dsRef[l][r].sixteenthPicture = p;
            }
            if (l == 1 && r == 0 && in.ref1Y != nullptr) {
                s.dsRef[l][r].picture = p1;
                s.dsRef[l][r].quarterPicture = p1;
                s.dsRef[l][r].sixteenthPicture = p1;
            }
            s.me.meDsRefArray[l][r] = s.dsRef[l][r];
            s.me.reduceMeSrDivisor[l][r] = 1;
        }
    }
    s.me.dsRef00 = s.dsRef[0][0].picture;

    std::memset(&s.meSb, 0, sizeof(s.meSb));
    s.meSb.totalMeCandidateIndex = s.totalIdx;
    s.meSb.meCandidateArray = s.meCand;
    s.meSb.meMvArray = s.meMvPool;
    std::memset(s.totalIdx, 0xEE, sizeof(s.totalIdx));
    std::memset(s.meCand, 0xEE, sizeof(s.meCand));
    std::memset(s.meMvPool, 0xEE, sizeof(s.meMvPool));
    std::memset(s.allowGm, 0xEE, sizeof(s.allowGm));
    for (int i = 0; i < 4; ++i) {
        s.me8x8Var[i] = 0xAAu;
        s.rcMeDist[i] = 0xAAu;
        s.me64Dist[i] = 0xAAu;
        s.me32Dist[i] = 0xAAu;
        s.me16Dist[i] = 0xAAu;
        s.me8Dist[i] = 0xAAu;
        s.b64Geom[i] = motion::B64Geom{0, 0, 64, 64, 1};
    }
    s.mePcs = motion::PcsCtx{};
    s.mePcs.enableMe8x8 = 1;
    s.mePcs.enableMe16x16 = 1;
    s.mePcs.maxNumberOfPusPerSb = 85;
    s.mePcs.maxCand = 4;
    s.mePcs.maxRefs = 8;
    s.mePcs.maxL0 = 4;
    s.mePcs.sbResults = &s.meSb;
    s.mePcs.onlyLBwd = false;
    s.mePcs.b64Geom = s.b64Geom;
    s.mePcs.me8x8CostVariance = s.me8x8Var;
    s.mePcs.rcMeDistortion = s.rcMeDist;
    s.mePcs.me64x64Distortion = s.me64Dist;
    s.mePcs.me32x32Distortion = s.me32Dist;
    s.mePcs.me16x16Distortion = s.me16Dist;
    s.mePcs.me8x8Distortion = s.me8Dist;
    s.mePcs.inputResolution480pOrBelow = true;
    s.mePcs.rcMeAllowGm = s.allowGm;
    // P2-14a: gmEnabled runs performGmDetection (l5 me_drivers:1550-1560) over
    // the ME MV histogram; the resulting rc_me_allow_gm and the ME distortion
    // feed the frame-level GM estimation.
    s.mePcs.gmEnabled = in.enableGm ? 1 : 0;

    s.meFrame = motion::MeEntryCtx{};
    s.meFrame.pictureNumber = 900;
    s.meFrame.inputWidth = 64;
    s.meFrame.inputHeight = 64;
    s.meFrame.alignedWidth = 64;
    s.meFrame.alignedHeight = 64;
    s.meFrame.ahdError = 0;
    s.meFrame.enhancedPicW = 64;
    s.meFrame.enhancedPicH = 64;
    s.meFrame.inputResolution = 2;
    s.meFrame.frameBoosted = false;
    s.meFrame.frameLeaf = false;
    s.meFrame.hierarchicalLevels = 0;
    s.meFrame.similarBrightnessRefs = false;

    motion::motionEstimationB64(s.mePcs, 0, 0, 0, s.me, s.meFrame);

    // The l6 view of the same pools (identical layouts; pinned by the P2-5
    // fixtures).
    s.mdMe.total_me_candidate_index = s.meSb.totalMeCandidateIndex;
    s.mdMe.me_mv_array = s.meSb.meMvArray;
    s.mdMe.me_candidate_array = reinterpret_cast<l16_rdo::MeCandidate*>(s.meSb.meCandidateArray);
}

// The per-leaf subpel refinement: readRefineMeMvs over the current leaf
// geometry with the b64 ME PU MV for this leaf (its own PU slot) and the
// leaf's AMVP stack (chooseBestCb).
void refineLeafMe(DecisionState& s, const InterDecisionInput& in) {
    const int border = DecisionState::kMeBorder;
    const std::uint32_t st = DecisionState::kMeStride;
    const LeafGeom& g = s.leaf;
    const mdc::MdSubPelCtrls& ctrls = s.subpelCtrls;
    g_lastRefineSubpelCtrls = ctrls;
    mdc::PicBuf inputPic{};
    inputPic.buf = const_cast<std::uint8_t*>(in.srcY);
    inputPic.stride = in.srcStrideY;
    inputPic.width = 64;
    inputPic.height = 64;
    mdc::PicBuf refPic{};
    refPic.buf = s.refPad + border * st + border;
    refPic.stride = st;
    refPic.width = 64;
    refPic.height = 64;
    refPic.max_width = 64;
    refPic.max_height = 64;
    refPic.border = border;
    mdc::PicBuf* refArr[2][4] = {};
    refArr[0][0] = &refPic;

    mdc::FlCtx& mc = s.fl;
    mc = mdc::FlCtx{};
    mc.geom.bsize = g.bsize;
    mc.geom.bwidth = g.bw;
    mc.geom.bheight = g.bh;
    mc.geom.bwidth_uv = g.buv;
    mc.geom.bheight_uv = g.buvH;
    mc.geom.sq_size = g.bw;
    mc.blk_org_x = (std::int32_t)g.px;
    mc.blk_org_y = (std::int32_t)g.py;
    mc.sb_origin_x = 0;
    mc.sb_origin_y = 0;
    mc.nmv_vec_cost = s.rate.mvRate.nmvVecCost;
    mc.nmvcoststack0 = s.rate.mvRate.nmvCostStack[0];
    mc.nmvcoststack1 = s.rate.mvRate.nmvCostStack[1];
    mc.full_lambda_md[0] = in.fullLambda;
    mc.full_lambda_md[1] = 0;
    mc.fast_lambda_md[0] = in.fullLambda;
    mc.fast_lambda_md[1] = 0;
    mc.full_sb_lambda_md[0] = in.fullLambda;
    mc.full_sb_lambda_md[1] = 0;
    mc.qp_index = (std::uint8_t)in.qindex;
    mc.me_q_index = (std::uint8_t)in.qindex;
    mc.md_subpel_skip_diag_refinement = ctrls.skip_diag_refinement;
    mc.meSbAddr = 0;
    mc.meBlockOffset = (std::uint32_t)g.meBlockOffset;
    mc.meCandOffset = (std::uint32_t)g.meCandOffset;
    mc.totRefFrameTypes = 1;
    mc.refFrameTypeArr[0] = 1;  // LAST_FRAME
    mc.shape = 0;
    mc.mdSubpelEnabled = ctrls.enabled;
    mc.mdSubpelMinBlkSz = ctrls.min_blk_sz;
    mc.mdSubpelSearchMethod = (std::uint8_t)ctrls.subpel_search_method;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) mc.refPicArr[l][r] = refArr[l][r];
    }
    mc.driverCtx = &s;

    mdc::readRefineMeMvs(&mc, inputPic, &s.mdMe, 4 /* max_l0 */, 8 /* max_refs */, 4 /* max_cand */,
                         (std::uint8_t)in.qindex, chooseBestCb, subpelTreeBinding, ctrls, mdc::MdNsqCtrls{},
                         mdc::MdSqCtrls{}, g.miRow, g.miCol, 16, 16, false, false);

    s.meMv = mc.sbMeMv[0][0].as_int;
    s.meFpMv = mc.fpMeMv[0][0].as_int;
    s.meSad = mc.md_me_dist;
}

// ---------------------------------------------------------------------------
// The injector step: svt_aom_inject_inter_candidates (l16_rdo master).
// ---------------------------------------------------------------------------
void runInjection(DecisionState& s, const InterDecisionInput& in) {
    // The l16 views of the ME pools and MV bookkeeping.
    static_assert(sizeof(pipeline::Mv2) == sizeof(l16_rdo::Mv), "Mv2/l16 Mv layout");
    s.meView.totalMeCandidateIndex = s.meSb.totalMeCandidateIndex;
    s.meView.meCandidateArray = reinterpret_cast<l16_rdo::MeCandidate*>(s.meSb.meCandidateArray);

    const l16_rdo::Mv* sbMvRow[2] = {
        reinterpret_cast<const l16_rdo::Mv*>(&s.fl.sbMeMv[0][0]),
        reinterpret_cast<const l16_rdo::Mv*>(&s.fl.sbMeMv[1][0]),
    };
    const std::uint32_t* postRow[2] = {
        reinterpret_cast<const std::uint32_t*>(&s.fl.postSubpelMeMvCost[0][0]),
        reinterpret_cast<const std::uint32_t*>(&s.fl.postSubpelMeMvCost[1][0]),
    };

    for (int i = 0; i < kMaxRefTypeIdx; ++i) s.refTypeArr[i] = (l16_rdo::MvReferenceFrame)0;
    s.refTypeArr[0] = (l16_rdo::MvReferenceFrame)1;  // LAST_FRAME
    s.totRefFrameTypes = 1;
    if (s.refListMode == 1) {
        s.refTypeArr[1] = (l16_rdo::MvReferenceFrame)5;  // BWDREF_FRAME
        s.refTypeArr[2] = (l16_rdo::MvReferenceFrame)kCompLastBwdref;  // LAST+BWDREF
        s.totRefFrameTypes = 3;
    }

    s.cmpStore = l16_rdo::CmpStore{};
    s.compCtrls = l16_rdo::InjCompCtrls{};
    // P2-12b: masked compound enabled on the compound cell (jnt comp off,
    // reference_mode SELECT): the injectors append the DIFFWTD/WEDGE group-1
    // candidates through injCompModes; noSymDist skips DISTWTD (jnt-only).
    const bool maskedComp = (s.refListMode == 1) && (s.enableMaskedCompound != 0);
    s.compCtrls.totCompTypes = maskedComp ? (std::int32_t)l16_rdo::MD_COMP_TYPES : 0;
    s.compCtrls.maxMvLength = 0;
    s.compCtrls.noSymDist = maskedComp ? 1 : 0;
    s.compCtrls.skipOnRefInfo = false;
    s.compCtrls.maskedCompoundError = false;
    s.bipCtrls = l16_rdo::Bipred3x3Ctrls{};
    s.bipCtrls.enabled = 0;
    s.bipCtrls.searchDiag = 0;
    s.bipCtrls.useBestList = 0;
    s.bipCtrls.useL0L1Dev = 0xFF;

    s.nsCtrls = l16_rdo::InjNsCtrls{};
    s.nsCtrls.bsize = (l16_rdo::BlockSize)s.leaf.bsizeL16;
    s.nsCtrls.shape = (l16_rdo::Part)0;
    s.nsCtrls.iiEnabled = 0;
    s.nsCtrls.interIntraCfg = 0;
    s.nsCtrls.wedgeModeSq = 0;
    s.nsCtrls.wedgeModeNsq = 0;
    s.nsCtrls.wmUseForMvp = 0;
    s.nsCtrls.wmRefineLevel = 0;
    s.nsCtrls.wmRefineIters = 0;
    s.nsCtrls.obmcEnabled = 0;
    s.nsCtrls.obmcMaxBlkSize = 0;
    s.nsCtrls.obmcTransFaceOff = 0;
    s.nsCtrls.obmcRefineLevel = 0;
    s.nsCtrls.isMotionModeSwitchable = false;
    s.nsCtrls.forceIntegerMv = 0;
    s.nsCtrls.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    s.nsCtrls.overlappableNeighbors = 0;
    s.nsCtrls.allowWarpedMotion = false;
    s.nsCtrls.wmEnabled = 0;
    s.nsWalls = l16_rdo::InjNsWalls{};

    // P2-15b: inter-intra on the top-left 32x32 leaf. The reference's
    // inter_intra_comp_ctrls (enabled=1, inter_intra_cfg=1, wedge_mode_sq/nsq
    // 0: non-wedge candidate only) runs the real l16_rdo::interIntraSearch
    // driver inside inj_non_simple_modes, which needs the four precomputed
    // luma intra predictors (fillIiIntraBuffers, wired into the prediction
    // carrier) and the luma inter-prediction callback. The injNonSimpleModes
    // driver set is built below when iiOn || (obmcOn && ov != 0) || warpedOn;
    // the top-left leaf has overlappableNeighbors == 0, so the old
    // (obmcOn && ov != 0) gate would never bind the II callback.
    // DEVIATION (named): only the top-left leaf runs II (s.leaf origin 0,0);
    // TR/BL/BR inter-intra needs current-frame reconstructed neighbour arrays
    // the l6 decision state does not carry. The emission still writes the
    // session flag 0 for those leaves when the SPS bit is on.
    const bool iiOn = (s.enableInterintra != 0) && (s.leaf.px == 0) && (s.leaf.py == 0);
    s.nsDriverCtxt = l16_rdo::InjNsDriverCtxt{};
    if (iiOn) {
        s.nsCtrls.iiEnabled = 1;
        s.nsCtrls.interIntraCfg = 1;
        s.nsCtrls.wedgeModeSq = 0;
        s.nsCtrls.wedgeModeNsq = 0;
        inter::initIiMasks();
        l16_rdo::InterIntraSearchCtx& ic = s.iiCtx;
        ic = l16_rdo::InterIntraSearchCtx{};
        ic.bsize = s.leaf.bsizeL16;
        ic.bwidth = (int)s.leaf.bw;
        ic.bheight = (int)s.leaf.bh;
        ic.shape = 0;
        ic.srcBuf = in.srcY + (std::size_t)s.leaf.py * in.srcStrideY + (std::size_t)s.leaf.px;
        ic.srcStride = (int)in.srcStrideY;
        ic.intrapredBuf = s.iiIntraPtrs;
        ic.interIntraModeFacBits = s.rate.me.interIntraModeFacBits;
        ic.wedgeIdxFacBits = s.rate.me.wedgeIdxFacBits[s.leaf.bsizeL16];
        ic.useRdModel = 0;  // 8-bit SSE arm (the P2-8 interIntraSearch SSE path)
        ic.wedgeModeSq = 0;
        ic.wedgeModeNsq = 0;
        ic.hbdMd = 0;
        ic.fullLambdaMd[0] = in.fullLambda;
        ic.fullLambdaMd[1] = 0;
        ic.quantizer = (std::uint16_t)s.yDequantQtx[s.qindex][1];
        ic.predict = &iiPredictAdapter;
        ic.predictCtxt = &s;
        s.nsDriverCtxt.ii = &s.iiCtx;
    }

    // P2-13a: the reference obmc_mode 1 controls (enc_mode_config.c:2949-2958:
    // enabled, max_blk_size 128, refine_level 0, trans_face_off 0,
    // fpel_search_range 16, fpel_search_diag 1). trans_face_off 0 is NAMED:
    // mdStage0's obmc_trans_face_off heuristic does not run; OBMC is chosen
    // only as an injected candidate (OBMC_CAUSAL at inj_non_simple_modes).
    const bool obmcOn = (in.enableObmc != 0) || (in.enableWarped != 0);
    if (obmcOn) {
        s.nsCtrls.obmcEnabled = 1;
        s.nsCtrls.obmcMaxBlkSize = 128;
        s.nsCtrls.obmcTransFaceOff = 0;
        s.nsCtrls.obmcRefineLevel = 0;
        s.nsCtrls.isMotionModeSwitchable = true;
        s.nsCtrls.overlappableNeighbors = s.overlappableNeighbors;
        s.obmcCtrls.enabled = 1;
        s.obmcCtrls.maxBlkSize = 128;
        s.obmcCtrls.transFaceOff = 0;
        s.obmcCtrls.refineLevel = 0;
    }
    // P2-13b: the reference wm_level 1 control set (enc_mode_config.c:4467-
    // 4486): enabled, use_wm_for_mvp 1, refinement_iterations 16,
    // refine_diag 1, refine_level 0, lower_band_th 0, upper_band_th 0xFFFF.
    // With allow_warped_motion = 1 the injectors add WARPED_CAUSAL twins of
    // the simple candidates and refine NEWMV through the P2-8 wm driver.
    const bool warpedOn = in.enableWarped != 0;
    if (warpedOn) {
        s.nsCtrls.wmEnabled = 1;
        s.nsCtrls.wmUseForMvp = 1;
        s.nsCtrls.wmRefineIters = 16;
        s.nsCtrls.wmRefineLevel = 0;
        s.nsCtrls.allowWarpedMotion = true;
        s.nsCtrls.isMotionModeSwitchable = true;
        s.nsCtrls.overlappableNeighbors = s.overlappableNeighbors;
    }

    s.pruning = l16_rdo::RefPruningCtrls{};
    s.pruning.enabled = 0;
    for (int i = 0; i < TOT_INTER_GROUP; ++i) {
        s.pruning.maxDevToBest[i] = 0;
        s.pruning.closestRefs[i] = 0;
    }
    std::memset(s.filtering, 0, sizeof(s.filtering));
    for (int g = 0; g < TOT_INTER_GROUP; ++g)
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) s.filtering[g][l][r].doRef = 1;

    s.injected = l16_rdo::InjectedMvCarrier{};
    s.injected.injectedMvCount = 0;
    s.injected.corruptedMvCheck = 0;
    s.injected.redundCtrl.scoreTh = 0;
    s.injected.redundCtrl.magTh = 0;

    s.chooseBest = l16_rdo::ChooseBestMvCtx{};
    s.chooseBest.shutFastRate = false;
    s.chooseBest.approxInterRate = 0;
    s.chooseBest.nmvVecCost = s.rate.mvRate.nmvVecCost;
    s.chooseBest.nmvCostStack = s.rate.mvRate.nmvCostStack;
    s.chooseBest.drlModeFacBits = s.rate.me.drlModeFacBits;

    s.obmcCtrls = l16_rdo::ObmcCtrlsCarrier{};
    s.obmcCtrls.enabled = 0;
    s.obmcCtrls.maxBlkSize = 0;
    s.obmcCtrls.transFaceOff = 0;
    s.obmcCtrls.refineLevel = 0;

    for (int i = 0; i < 8; ++i) {
        s.gmMd[i] = l16_rdo::WmParamsMd{};
        s.gmMd[i].wmtype = l16_rdo::IDENTITY_TT;
        for (int k = 0; k < 6; ++k) s.gmMd[i].wmmat[k] = 0;
    }
    // P2-14a: the frame's recovered global motion for LAST (frame slot 1) is
    // the ppcs->global_motion the injectors and the fast-cost gm_wmtype read.
    if (s.gmApplied) {
        s.gmMd[1].wmtype = (l16_rdo::TransformationType)s.gmGlobal.wmtype;
        for (int k = 0; k < 6; ++k) s.gmMd[1].wmmat[k] = s.gmGlobal.wmmat[k];
        s.gmWmtype[1] = (std::int32_t)s.gmGlobal.wmtype;
        s.icPcs.gm_wmtype[1] = (std::int32_t)s.gmGlobal.wmtype;
        s.nsCtrls.gmTypeRf0 = (l16_rdo::TransformationType)s.gmGlobal.wmtype;
    }
    std::memset(s.wmSampleInfoNum, 0, sizeof(s.wmSampleInfoNum));

    // P2-13b: svt_aom_init_wm_samples (adaptive_mv_pred.c:1752-1774) over the
    // decoded-neighbour mi grid, then the per-ref sample counts the injectors
    // copy into num_proj_ref (:1558/:2568). Same function the decoder's
    // sample derivation mirrors from its decoded grid.
    if (warpedOn) {
        motion::amvp::WmInitCtx wi{};
        wi.allow_warped_motion = 1;
        wi.bsize = s.leaf.bsizeL16;
        wi.overlappable_neighbors = s.overlappableNeighbors;
        wi.tot_ref_frame_types = s.totRefFrameTypes;
        wi.ref_frame_type_arr = (const std::int8_t*)s.refTypeArr;
        wi.sb_size = (int)motion::amvp::BLOCK_64X64;
        s.ampXd.tile = motion::amvp::TileInfo{0, 16, 0, 16};
        std::memset(s.wmSamples, 0, sizeof(s.wmSamples));
        motion::amvp::initWmSamples(wi, s.cm, s.ampXd, s.wmSamples);
        for (std::uint32_t ri = 0; ri < s.totRefFrameTypes; ++ri) {
            const int rf = (int)s.refTypeArr[ri];
            if (rf >= 0 && rf < 8) s.wmSampleInfoNum[rf] = (std::uint8_t)s.wmSamples[rf].num;
        }
        // The P2-8 wm refinement context (mode_decision.c:1911-2049).
        l16_rdo::WmRefineCtx& wc = s.wmRefineCtx;
        wc = l16_rdo::WmRefineCtx{};
        wc.nmvVecCost = s.rate.mvRate.nmvVecCost;
        wc.nmvCostStack = s.rate.mvRate.nmvCostStack;
        wc.fullLambdaMd8 = in.fullLambda;
        wc.inputYBuf = in.srcY;
        wc.inputYStride = (int)in.srcStrideY;
        wc.blkOrgX = (int)s.leaf.px;
        wc.blkOrgY = (int)s.leaf.py;
        wc.vf = mdc::mefnVf(s.leaf.bsize);
        wc.allowHighPrecisionMv = (int)in.allowHighPrecisionMv;
        wc.approxInterRate = 0;
        wc.refineIterations = 16;
        wc.refineDiag = 1;
        wc.lowerBandTh = 0;
        wc.upperBandTh = 0xFFFF;
        wc.shutApprox = false;
        wc.bsize = s.leaf.bsizeL16;
        wc.bwidth = (int)s.leaf.bw;
        wc.bheight = (int)s.leaf.bh;
        wc.wmSampleInfo = s.wmSamples;
        wc.xd = &s.ampXd;
        wc.wmParamsFn = nullptr;
        wc.wmParamsCtxt = nullptr;
        wc.refMvStack = (const CandidateMv(*)[MAX_REF_MV_STACK_SIZE_MD])s.refMvStack;
        wc.refMvCount = s.refMvCount;
        wc.shutFastRate = false;
        wc.drlModeFacBits = s.rate.me.drlModeFacBits;
        wc.corruptedMvCheck = 0;
        wc.predict = &wmPredictAdapter;
        wc.predictCtxt = &s;
        wc.scratchPred = s.wmScratch;
        wc.scratchPredStride = 64;
    }

    l16_rdo::InjInterDriver& d = s.drv;
    d = l16_rdo::InjInterDriver{};
    d.maxCanCount = kMaxCands;
    d.refFrameTypeArr = s.refTypeArr;
    d.totRefFrameTypes = s.totRefFrameTypes;
    d.refMvStack = s.refMvStack;
    d.refMvCount = s.refMvCount;
    d.sbMeMv = sbMvRow;
    d.meResults = &s.meView;
    d.meBlockOffset = (std::uint32_t)s.leaf.meBlockOffset;
    d.meCandOffset = (std::uint32_t)s.leaf.meCandOffset;
    d.chooseBest = &s.chooseBest;
    d.wmSampleInfoNum = s.wmSampleInfoNum;
    d.validPmeMv = nullptr;
    d.bestPmeMv = nullptr;
    d.postSubpelMeMvCost = postRow;
    d.referenceMode = (s.refListMode == 1) ? l16_rdo::REFERENCE_MODE_SELECT
                                           : l16_rdo::SINGLE_REFERENCE;
    d.isIntraBordered = false;
    d.useNeighbouringEnabled = false;
    d.nearCountCtrlEnabled = false;
    d.nearCount = 0;
    d.nearNearCount = 0;
    d.skipModeFlag = 0;
    d.skipRefIdx0 = -1;
    d.skipRefIdx1 = -1;
    d.losslessSegment = false;
    d.lpd1MvpBestMeList = 0;
    d.reduceUnipredCandidates = 0;
    d.newNearestNearCombInjection = true;
    d.doNearestNearest = true;
    d.doNearNear = true;
    d.doNearestNearNew = true;
    d.doMe = true;
    d.doGlobal = true;
    d.do3x3Bi = false;
    d.doPme = false;
    d.unipred3x3Injection = 0;
    d.bipred3x3 = &s.bipCtrls;
    d.globalMotion = s.gmMd;
    d.gmSkipIdentity = true;
    d.allowHighPrecisionMv = in.allowHighPrecisionMv;
    d.miRow = (std::uint32_t)s.leaf.miRow;
    d.miCol = (std::uint32_t)s.leaf.miCol;
    d.cmpStore = &s.cmpStore;
    d.compCtrls = &s.compCtrls;
    d.bsize = (l16_rdo::BlockSize)s.leaf.bsizeL16;
    d.nsCtrls = &s.nsCtrls;
    d.nsWalls = &s.nsWalls;
    d.pruning = &s.pruning;
    d.filtering = s.filtering;
    d.injected = &s.injected;
    d.wallCalls = nullptr;

    // P2-13a: the real InjNs refinement driver set (P2-8 makeInjNsDrivers)
    // over the OBMC refinement context, and the pre-injection OBMC luma
    // precompute (mode_decision.c:2918-2923; the reference runs it when
    // obmc enabled + refine_level 0 + OBMC_CAUSAL allowed). The precomputed
    // neighbour predictions in obmcBuff0/1 feed the refinement driver and the
    // main OBMC prediction (av1InterPredictionObmc use_precomputed path).
    if (obmcOn && s.overlappableNeighbors != 0) {
        l16_rdo::ObmcRefineCtx& oc = s.obmcRefineCtx;
        oc = l16_rdo::ObmcRefineCtx{};
        oc.bsize = s.leaf.bsizeL16;
        oc.bwidth = (int)s.leaf.bw;
        oc.bheight = (int)s.leaf.bh;
        oc.maxBlkSizeToRefine = 128;
        oc.blkOrgX = (int)s.leaf.px;
        oc.blkOrgY = (int)s.leaf.py;
        oc.enhancedPicYBuf = in.srcY;
        oc.enhancedPicYStride = (int)in.srcStrideY;
        oc.maskBuf = s.maskBuf;
        oc.wsrcBuf = s.wsrcBuf;
        oc.obmcBuff0 = s.obmcBuff0;
        oc.obmcBuff1 = s.obmcBuff1;
        oc.obmcIsLumaNeigh10bit = 0;
        oc.obmcWeightedPredReady = &s.obmcWeightedPredReady;
        oc.unpack2d = nullptr;
        oc.miRows = 16;
        oc.miCols = 16;
        oc.xd = &s.obmcXd;
        oc.refYBuf = in.refY;
        oc.refYStride = (int)in.refStrideY;
        oc.srcBuf = nullptr;
        oc.srcStride = 0;
        oc.nmvVecCost = s.rate.mvRate.nmvVecCost;
        oc.nmvCostStack = s.rate.mvRate.nmvCostStack;
        oc.fullLambdaMd8 = in.fullLambda;
        oc.approxInterRate = 0;
        oc.sadPerBit = getSadPerBit(in.qindex, 0);
        oc.allowHighPrecisionMv = in.allowHighPrecisionMv;
        oc.osdf = realOsdf(s.leaf.bsize);
        oc.ovf = realOvf(s.leaf.bsize);
        oc.varParams = motion::SubpelVarParams{};
        oc.varParams.refBuf = in.refY;
        oc.varParams.refStride = (int)in.refStrideY;
        oc.varParams.ovf = oc.ovf;
        oc.varParams.osvf = realOsvf(s.leaf.bsize);
        oc.varParams.subpelSearchType = mdc::kUse8Taps;  // USE_8_TAPS
        oc.varParams.upsampledPredFn = &upsampledPredAdapter;
        oc.varParams.w = (int)s.leaf.bw;
        oc.varParams.h = (int)s.leaf.bh;
        oc.fpelSearchRange = 16;
        oc.fpelSearchDiag = 1;
        oc.corruptedMvCheck = 0;  // 64x64 frame < 1 << (MV_IN_USE_BITS - 3)
        oc.refMvStack = s.refMvStack;
        oc.refMvCount = s.refMvCount;
        oc.shutFastRate = false;
        oc.drlModeFacBits = s.rate.me.drlModeFacBits;
        s.nsDriverCtxt.obmc = &oc;
        if (warpedOn) {
            s.nsDriverCtxt.wm = &s.wmRefineCtx;
            s.nsDriverCtxt.wmSampleInfo = s.wmSamples;
            s.nsDriverCtxt.wmXd = &s.ampXd;
            s.nsDriverCtxt.wmBsize = s.leaf.bsizeL16;
            s.nsDriverCtxt.wmBwidth = (int)s.leaf.bw;
            s.nsDriverCtxt.wmBheight = (int)s.leaf.bh;
            s.nsDriverCtxt.wmLowerBandTh = 0;
            s.nsDriverCtxt.wmUpperBandTh = 0xFFFF;
        }
        inter::PrecomputeObmcCtx p{};
        p.obmcBuff0 = s.obmcBuff0;
        p.obmcBuff1 = s.obmcBuff1;
        p.bwidth = s.leaf.bw;
        p.bheight = s.leaf.bh;
        p.bsize = (int)s.leaf.bsize;
        p.hbdMd = 0;
        p.blkOrgX = (int)s.leaf.px;
        p.blkOrgY = (int)s.leaf.py;
        p.obmcIsLumaNeigh10bit = 0;
        p.obmcNeighborLumaPredReady = 0;
        p.obmcNeighborChromaPredReady = 0;
        p.pcs = &s.pcs;
        p.superBlockSize = 64;
        p.xd = &s.obmcXd;
        p.obmcConvBuf = s.obmcConvBuf;
        p.miCols = 16;
        p.miRows = 16;
        p.ssX = 1;
        p.ssY = 1;
        inter::precomputeObmcData(p, inter::kPicBufDescLumaMask);
        s.obmcWeightedPredReady = 0;
    }

    // P2-13a/P2-15b: bind the real InjNs driver set when any wall the
    // injection can call has a carrier (II on the top-left leaf, OBMC with
    // overlappable neighbours, or warped motion). The builders only bind
    // non-null carriers, so the pre-P2-15b cells keep the exact driver set
    // they had (none when OBMC is on and ov == 0).
    if (iiOn || (obmcOn && s.overlappableNeighbors != 0) || warpedOn) {
        s.nsWalls.drivers = l16_rdo::makeInjNsDrivers(&s.nsDriverCtxt);
    }

    s.candTotal = 0;
    bool precomputeObmcCalled = false;
    bool initWmSamplesCalled = false;
    l16_rdo::injectInterCandidates(s.injCand, &s.candTotal, d, true /* newNearestInjection */,
                                   true /* newNearestNearCombInjection */, true /* injectNewMe */,
                                   true /* globalMvInjection */, false /* injectNewPme */,
                                   false /* updatedEnablePme */, precomputeObmcCalled, initWmSamplesCalled,
                                   s.obmcCtrls, obmcOn /* isMotionModeSwitchable */, 0 /* forceIntegerMv */,
                                   l16_rdo::IDENTITY_TT /* gmTypeRf0 */, s.nsCtrls);
}

// ---------------------------------------------------------------------------
// P3-10: the full-RD switch (MDS1..MDS3 + productFullModeDecision).
//
// The P2 candidate set (ME / AMVP / injection / IFS / II / WM / OBMC / GM) is
// unchanged; the chooser is no longer the MDS0 fast-cost argmin. runStage0
// keeps the P2 mdStage0 pass (prediction + fast cost + the fast trace), then
// runs the real full-RD chain over the same candidate buffers:
//   MDS1 (fullLoopCore, luma-only, spatial SSE per config)
//   MDS2 (inter candidates skipped unless IFS-MDS2 / first-SSSE-MDS2)
//   MDS3 (fullLoopCore, chroma + TX search: performTxPartitioning when TXS is
//         enabled, performDctDctTx / searchDctDctOnly otherwise)
//   productFullModeDecision (strict-< first-min over full_cost; the P3-5
//         selector + block-signal commit)
// The real leaves are the landed l3/l16 primitives, bound through
// bindRealFullLoopLeaves with the qindex-100 8-bit quantizer rows (P3-4).
//
// Configuration: the P3-7b default mode-decision config composition
// (svt_aom_sig_deriv_mode_decision_config_default) at the ENC_MR base inter
// cell (golden_p3rd Section 15 mode_cfg case 0: txs 2 / TX_MODE_SELECT,
// spatial_sse_full_loop_level 1 -> SSSE_MDS1, txt 3, tx_shortcut 0,
// rate_est 1, lambda_weight 0, bypass off). Two named folds keep the chain
// inside the landed P3 surfaces:
//   - TXT is forced off (txtEnabled = 0): the multi-type tx_type_search arm is
//     the P3-6b gate; mds_do_txt = 0 keeps searchDctDctOnly true (DCT_DCT only).
//   - the update_stats flags (update_skip_ctx_dc_sign_ctx /
//     update_skip_coeff_ctx) are forced off: P3-7c is not landed.
// The frame-header flags (motion-mode switchable / warped / IFS / II) stay
// cell-driven exactly as in P2 (applyMotionModeHeader); the config only feeds
// the full-loop control fields.
// ---------------------------------------------------------------------------

// Reference svt_av1_invert_quant (inv_transforms.c:3516-3525) for the q100
// 8-bit quantizer rows (the P3-4 real-leaf builder).
void invertQuantRows(std::int16_t* quant, std::int16_t* shift, std::int32_t d) {
    std::uint32_t t = (std::uint32_t)d;
    int l = 0;
    for (; t > 1; l++) t >>= 1;
    const int m = 1 + (1 << (16 + l)) / d;
    *quant = (std::int16_t)(m - (1 << 16));
    *shift = (std::int16_t)(1 << (16 - l));
}

// Build the qindex-100 8-bit QuantInvQuantCarrier rows (the P3-4 real-leaf
// fixture layout: dcQuantQtx/acQuantQtx + invert_quant, 7 row families).
void buildFullRdQuant(DecisionState& s, int qindex) {
    DecisionState::QuantBacking& rq = s.quantBacking;
    std::memset(&rq, 0, sizeof(rq));
    for (int plane = 0; plane < 3; ++plane) {
        for (int q = 0; q < 256; ++q) {
            const int qzbin = (q == 0) ? 64 : 84;
            const int qround = (q == 0) ? 64 : 48;
            for (int i = 0; i < 2; ++i) {
                const int qtx = (i == 0) ? l15_rc::dcQuantQtx(q, 0, 8) : l15_rc::acQuantQtx(q, 0, 8);
                std::int16_t quant, shift;
                invertQuantRows(&quant, &shift, qtx);
                rq.rows[plane][0][q * 8 + i] = quant;
                rq.rows[plane][1][q * 8 + i] = static_cast<std::int16_t>((1 << 16) / qtx);
                rq.rows[plane][2][q * 8 + i] = static_cast<std::int16_t>((64 * qtx) >> 7);
                rq.rows[plane][3][q * 8 + i] = shift;
                rq.rows[plane][4][q * 8 + i] = static_cast<std::int16_t>((qzbin * qtx + 64) >> 7);
                rq.rows[plane][5][q * 8 + i] = static_cast<std::int16_t>((qround * qtx) >> 7);
                rq.rows[plane][6][q * 8 + i] = static_cast<std::int16_t>(qtx);
            }
            for (int i = 2; i < 8; ++i)
                for (int a = 0; a < 7; ++a) rq.rows[plane][a][q * 8 + i] = rq.rows[plane][a][q * 8 + 1];
        }
    }
    auto wire = [&](l16_rdo::QuantPlaneRows& r, int plane) {
        r.quant = rq.rows[plane][0];
        r.quantFp = rq.rows[plane][1];
        r.roundFp = rq.rows[plane][2];
        r.quantShift = rq.rows[plane][3];
        r.zbin = rq.rows[plane][4];
        r.round = rq.rows[plane][5];
        r.dequantQtx = rq.rows[plane][6];
    };
    wire(rq.bases.y8, 0);
    wire(rq.bases.u8, 1);
    wire(rq.bases.v8, 2);
    wire(rq.bases.yBd, 0);
    wire(rq.bases.uBd, 1);
    wire(rq.bases.vBd, 2);
    l16_rdo::QuantInvQuantCarrier& c = rq.carrier;
    c.usingQmatrix = false;
    c.qmLevel[0] = c.qmLevel[1] = c.qmLevel[2] = 15;
    c.deltaQPresent = false;
    c.baseQIdx = qindex;
    c.deltaQDcU = 0;
    c.deltaQDcV = 0;
    c.segEnabled = false;
    c.segFeatureData = nullptr;
    c.pictureQp = qindex;
    c.gqmatrix = rq.gq;
    c.giqmatrix = rq.giq;
    c.tables = &rq.bases;
    c.mdsDoRdoq = false;
    c.rdoqCtrls = l16_rdo::RdoqCtrls{};
    c.coeffShavingCtrls = l16_rdo::CoeffShavingCtrls{0, 0, 0, 0};
    c.updateSkipCtxDcSignCtx = false;
    c.me = &s.rate.me;
    c.mdLevelsBuf = s.levelsBuf;
    c.sbQindex = qindex;
    c.segmentId = 0;
    c.losslessCfg = 0;
    c.lossless = nullptr;
    c.is16bitPipeline = 0;
    c.useSharpness = false;
    c.sharpnessCfg = 0;
    c.allintra = false;
    c.rtc = false;
}

// Reset the txfm-context neighbour array to the reference's invalid fill
// (md_txfm_context_array reset). The decoder's tile-start fill is 64, which is
// equivalent to 0xFF for every txfm-context comparison (both are >= every
// tx_size <= 64 and neither is < any tx_size).
void resetTxfmContext(DecisionState& s) {
    s.txfmNa = NeighborArrayUnit{};
    s.txfmNa.top_array = s.txfmTop;
    s.txfmNa.left_array = s.txfmLeft;
    s.txfmNa.unit_size = 1;
    s.txfmNa.granularity_log2 = 2;  // PU_NEIGHBOR_ARRAY_GRANULARITY = 4
    s.txfmNa.top_array_size = 16;
    s.txfmNa.left_array_size = 16;
    std::memset(s.txfmTop, 0xFF, sizeof(s.txfmTop));
    std::memset(s.txfmLeft, 0xFF, sizeof(s.txfmLeft));
}

// mode_decision_update_neighbor_arrays' txfm-context write
// (product_coding_loop.c:233-243): the chosen leaf's tx size fills the top /
// left txfm context over the leaf extent so the next Z-order leaf's
// TX_MODE_SELECT rate reads the decided neighbour.
void updateTxfmContextLeaf(DecisionState& s, std::uint8_t txDepth) {
    const entropy::TxSize txSize = entropy::txDepthToTxSize[txDepth][(int)s.leaf.bsize];
    const std::uint8_t bw = (std::uint8_t)entropy::txSizeWide[txSize];
    const std::uint8_t bh = (std::uint8_t)entropy::txSizeHigh[txSize];
    neighborArrayUnitModeWritePu(&s.txfmNa, &bw, s.leaf.px, s.leaf.py, s.leaf.bw, s.leaf.bh, kNaTopMask);
    neighborArrayUnitModeWritePu(&s.txfmNa, &bh, s.leaf.px, s.leaf.py, s.leaf.bw, s.leaf.bh, kNaLeftMask);
}

// The ENC_MR base-inter decision cell's config composition (mode_cfg case 0
// inputs; mcBase with ENC_MR). Shared by configureFullRd and the exported
// interDecisionLambdas so the HBD re-rank uses the exact same lambda chain.
void makeDecisionMdCfgOut(std::int32_t qindex, l16_rdo::mode_config::MdCfgOut* out) {
    using namespace l16_rdo::mode_config;
    MdCfgPcs pcs{};
    pcs.encMode = ENC_MR;
    pcs.isISlice = false;
    pcs.temporalLayerIndex = 2;
    pcs.inputResolution = (ResolutionRange)2;
    pcs.scsInputResolution = pcs.inputResolution;
    pcs.pictureQp = 30;
    pcs.scClass5 = 0;
    pcs.hierarchicalLevels = 3;
    pcs.transitionPresent = false;
    pcs.isHighestLayer = false;
    pcs.isRef = true;
    pcs.frameType = INTER_FRAME;
    pcs.errorResilientMode = false;
    pcs.segmentationEnabled = false;
    pcs.allowIntrabc = false;
    pcs.baseQIdx = (std::uint8_t)qindex;
    pcs.refHpPercentage = 40;
    pcs.refIntraPercentage = 60;
    pcs.refSkipPercentage = 10;
    pcs.coeffLvl = NORMAL_LVL;
    pcs.fastDecode = 0;
    pcs.qp = 30;
    pcs.encoderBitDepth = 8;
    pcs.resizeMode = 0;
    pcs.tune = 0;  // TUNE_VQ
    pcs.extendedCrfQindexOffset = 0;
    pcs.enableDlfFlag = 1;
    pcs.mfmvEnabled = true;
    pcs.rcStatGenPassMode = 0;
    pcs.seqQpMod = 0;
    pcs.superBlockSize = 64;
    pcs.tpl = false;
    pcs.enableInterintraCompound = true;
    pcs.refList0CountTry = 2;
    pcs.refList1CountTry = 1;
    pcs.r0Gen = false;
    pcs.r0 = 0.0;
    pcs.frameSuperresEnabled = false;
    pcs.frameResizeEnabled = false;
    pcs.pictureSbWidth = 1;
    pcs.pictureSbHeight = 1;
    pcs.refL0MfmvUsed = false;
    pcs.refL1MfmvUsed = false;
    *out = MdCfgOut{};
    deriveMdCfgDefault(pcs, out);
}

// The reference av1LambdaAssignMd pair for the ENC_MR base-inter decision cell
// (the lambda chain configureFullRd and the HBD re-rank share).
void assignDecisionLambdas(std::int32_t qindex, const l16_rdo::mode_config::MdCfgOut& out,
                           LambdaAssignCtx* lam) {
    using namespace l16_rdo::mode_config;
    // Lambda: av1LambdaAssignMd over the config's lambda weight and the
    // q100 8-bit inter-frame update chain. ENC_MR lambda_weight = 0 so the
    // derived full_lambda_md[0] is 33,847 (the fixture lambda).
    LambdaAssignPcs apcs{};
    apcs.rtc = 0;
    apcs.stats_based_sb_lambda_modulation = 0;
    apcs.pcs_temporal_layer_index = 2;
    apcs.ref_intra_percentage = 60;
    apcs.lambda_weight = out.lambdaWeight;
    apcs.lambda_scale_factor = 128;
    apcs.update_type = (std::uint8_t)SVT_AV1_INTNL_ARF_UPDATE;
    apcs.ppcs_frame_type = (std::uint8_t)INTER_FRAME;
    apcs.ppcs_temporal_layer_index = 2;
    apcs.ppcs_hierarchical_levels = 3;
    apcs.delta_q_present = 0;
    apcs.r0_delta_qp_md = 0;
    apcs.base_q_idx = (std::uint8_t)qindex;
    *lam = LambdaAssignCtx{};
    lam->qp_index = (std::uint8_t)qindex;
    lam->me_q_index = (std::uint8_t)qindex;
    av1LambdaAssignMd(apcs, lam);
}

// P3-10 config composition + lambda + full-loop control fields.
void configureFullRd(DecisionState& s, const InterDecisionInput& in) {
    using namespace l16_rdo::mode_config;
    MdCfgOut out{};
    makeDecisionMdCfgOut(in.qindex, &out);

    s.subpelCtrls = deriveInterDecisionSubpelCtrls(out.meSubpelLevel);

    TxsCtrls txs{};
    setTxsCtrls(txs, out.txsLevel, false);
    TxtCtrls txt{};
    setTxtCtrls(txt, out.txtLevel);
    TxShortcutCtrls tsc{};
    setTxShortcutCtrls(tsc, out.txShortcutLevel);
    SpatialSseCtrls sse{};
    setSpatialSseFullLoopLevel(sse, out.spatialSseFullLoopLevel);
    MdRateEstCtrls rec{};
    setRateEstCtrls(rec, out.rateEstLevel);

    LambdaAssignCtx lam{};
    assignDecisionLambdas(in.qindex, out, &lam);

    mdc::FlCtx& fl = s.fl;
    fl.full_lambda_md[0] = lam.full_lambda_md[0];
    fl.full_lambda_md[1] = lam.full_lambda_md[1];
    fl.fast_lambda_md[0] = lam.fast_lambda_md[0];
    fl.fast_lambda_md[1] = lam.fast_lambda_md[1];
    fl.full_sb_lambda_md[0] = lam.full_sb_lambda_md[0];
    fl.full_sb_lambda_md[1] = lam.full_sb_lambda_md[1];

    fl.shut_fast_rate = 0;
    fl.hbd_md = 0;
    fl.encoder_bit_depth_gt_8 = 0;
    fl.pd_pass = (s.refListMode == 1) ? 0 : 1;
    fl.bypass_encdec = out.picBypassEncdec ? 1 : 0;
    fl.fixed_partition = 0;
    fl.has_uv = 1;
    fl.uv_mode = 0;  // CHROMA_MODE_0
    fl.shape = 0;    // PART_N
    fl.pfShape = 0;
    fl.reducedTxSet = 1;  // cell frame header reduced_tx_set = 1
    fl.isSubresSafe = 0;
    fl.subresStep = 0;
    fl.rateEstPd0FastCoeffEstLevel = rec.pd0FastCoeffEstLevel;
    fl.mimicOnlyTx4x4 = 0;
    fl.segQpOffset = 0;
    fl.segmentId = 0;
    fl.alignedWidth = 64;
    fl.alignedHeight = 64;
    fl.acBias = 0.0;
    fl.acBiasIsISlice = 0;
    fl.acBiasTemporalLayerIndex = 0;
    fl.tuneSsimLevel = 0;
    fl.threeQuadEnergy = 0;
    fl.chromaComplexity = 0;
    fl.cflComplexity = 0;
    fl.qp_index = (std::uint8_t)in.qindex;
    fl.me_q_index = (std::uint8_t)in.qindex;
    // P3-7c what-if / CFL folds (the chain's admitted control set).
    fl.coeffRateEstLvl = rec.coeffRateEstLvl;
    fl.updateSkipCtxDcSignCtx = 0;
    fl.txShortcutBypassTxTh = tsc.bypassTxTh;
    fl.txShortcutApplyPfOnCoeffs = tsc.applyPfOnCoeffs;
    fl.txShortcutChromaDetectorLevel = tsc.chromaDetectorLevel;
    fl.useTxShortcutsMds3 = 0;
    fl.cflEnabled = 0;
    fl.cflCplxTh = 0;
    fl.needHbdCompMds3 = 0;
    // MDS1..MDS3 + TXS controls (ENC_MR: TXS level 2 -> enabled, TX_MODE_SELECT;
    // blk_skip_decision true for CHROMA_MODE_0). The P2/M1 emission layer keeps
    // its fixed skip=0 / DCT_DCT / TX_64X64-or-TX_32X32 coefficient chain
    // (P4-3 owns the full-RD coefficient/tx emission); the decision layer's
    // skip / tx_depth / eob / quant state is carried on ClBlk and the trace.
    fl.performMds1 = 1;
    fl.bypassMdStage1 = 0;
    fl.bypassMdStage2 = 0;
    fl.spatialSseLevel = sse.level;
    fl.txsEnabled = txs.enabled;
    fl.txMode = out.txMode;
    // P3-6d: multi-type TXT search is enabled per call (InterDecisionInput::
    // enableTxt: the production 8-bit 4:2:0/mono low-delay P leaf). Every other
    // caller keeps the P3-6b DCT_DCT fold, so the artifact/legacy/re-rank
    // proxy decisions stay byte-identical. ENC_MR non-base cell: txtLevel 3
    // (groups 6, satd early exit 15, qp-based scaling flag 0 per
    // enc_handle.c:3768-:3781 at ENC_MR, txt_rate_cost_th 250).
    fl.txtEnabled = (in.enableTxt != 0) ? txt.enabled : 0;
    fl.txtGroupInterLt16x16 = (in.enableTxt != 0) ? txt.txtGroupInterLt16x16 : 0;
    fl.txtGroupInterGtEq16x16 = (in.enableTxt != 0) ? txt.txtGroupInterGtEq16x16 : 0;
    fl.txtGroupIntraLt16x16 = (in.enableTxt != 0) ? txt.txtGroupIntraLt16x16 : 0;
    fl.txtGroupIntraGtEq16x16 = (in.enableTxt != 0) ? txt.txtGroupIntraGtEq16x16 : 0;
    fl.txtEarlyExitDistTh = (in.enableTxt != 0) ? txt.earlyExitDistTh : 0;
    fl.txtEarlyExitCoeffTh = (in.enableTxt != 0) ? txt.earlyExitCoeffTh : 0;
    fl.txtSatdEarlyExitThIntra = (in.enableTxt != 0) ? txt.satdEarlyExitThIntra : 0;
    fl.txtSatdEarlyExitThInter = (in.enableTxt != 0) ? txt.satdEarlyExitThInter : 0;
    fl.txtSatdThQWeight = (in.enableTxt != 0) ? txt.satdThQWeight : 0;
    fl.txtRateCostTh = (in.enableTxt != 0) ? txt.txtRateCostTh : 0;
    fl.txtQpBasedThScaling = 0;  // enc_handle.c:3778: txt_qp_based_th_scaling = 0 at ENC_MR
    fl.txtQp = 30;                // the cell's static QP (makeDecisionMdCfgOut pcs.qp)
    fl.txsDepth1TxtGroupOffset = static_cast<std::uint8_t>(txs.depth1TxtGroupOffset);
    fl.txsDepth2TxtGroupOffset = static_cast<std::uint8_t>(txs.depth2TxtGroupOffset);
    for (int t = 0; t < 16; ++t) {
        s.txtQuantViews[t] = mdc::PicBuf{};
        s.txtQuantViews[t].buf = s.txtQuantStore[t];
        s.txtQuantViews[t].stride = 64 * 4;
        s.txtRecCoeffViews[t] = mdc::PicBuf{};
        s.txtRecCoeffViews[t].buf = s.txtRecCoeffStore[t];
        s.txtRecCoeffViews[t].stride = 64 * 4;
        s.txtReconViews[t] = mdc::PicBuf{};
        s.txtReconViews[t].buf = s.txtReconStore[t];
        s.txtReconViews[t].stride = 64;
    }
    fl.txtQuant = s.txtQuantViews;
    fl.txtRecCoeff = s.txtRecCoeffViews;
    fl.txtRecon = s.txtReconViews;
    fl.txsPrevDepthCoeffExitTh = txs.prevDepthCoeffExitTh;
    fl.txsIntraClassMaxDepthSq = txs.intraClassMaxDepthSq;
    fl.txsIntraClassMaxDepthNsq = txs.intraClassMaxDepthNsq;
    fl.txsInterClassMaxDepthSq = txs.interClassMaxDepthSq;
    fl.txsInterClassMaxDepthNsq = txs.interClassMaxDepthNsq;
    fl.txsQuadrantThSf = txs.quadrantThSf;
    fl.skipCoeffCtx = 0;
    fl.skipModeCtx = 0;
    fl.blkSkipDecision = 1;  // uv_mode CHROMA_MODE_0 -> blk_skip_decision true
    fl.lumaTxbSkipContext = 0;
    fl.lumaDcSignContext = 0;
    fl.cbTxbSkipContext = 0;
    fl.cbDcSignContext = 0;
    fl.crTxbSkipContext = 0;
    fl.crDcSignContext = 0;
    fl.sb64SbSizeIs64 = 1;
    fl.indUvAvail = 0;
    fl.indUvLastMds = 0;
    fl.scalePalette = 0;
    // Full-loop carriers.
    fl.mdRateEstCtx = &s.rate.me;
    fl.mdLevelsBuf = s.levelsBuf;
    fl.mdCoeffContexts = s.coeffContexts;
    fl.txCoeffs = mdc::PicBuf{};
    fl.txCoeffs.buf = reinterpret_cast<std::uint8_t*>(s.txCoeffY);
    fl.txCoeffs.u_buf = reinterpret_cast<std::uint8_t*>(s.txCoeffU);
    fl.txCoeffs.v_buf = reinterpret_cast<std::uint8_t*>(s.txCoeffV);
    fl.txCoeffs.stride = 64;
    fl.txCoeffs.u_stride = 32;
    fl.txCoeffs.v_stride = 32;
    fl.cfl_temp_luma_recon = s.cflTempLuma;
    fl.txfmContextArray = &s.txfmNa;
    fl.aboveTxfmContext = s.aboveTxfmCtx;
    fl.leftTxfmContext = s.leftTxfmCtx;
    fl.cand_bf_tx_depth_1 = &s.txBf[0];
    fl.cand_bf_tx_depth_2 = &s.txBf[1];
    fl.fullLoopFn = nullptr;
    fl.fullLoopLeaves = mdc::FullLoopLeaves{};
    buildFullRdQuant(s, in.qindex);
    bindRealFullLoopLeaves(&fl, &s.quantBacking.carrier);
    // The per-leaf xd / txfm-context neighbour surface.
    const int miRow = s.leaf.miRow;
    const int miCol = s.leaf.miCol;
    fl.xdUpAvailable = (miRow > 0) ? 1 : 0;
    fl.xdLeftAvailable = (miCol > 0) ? 1 : 0;
    const amvp::MbModeInfo* above = fl.xdUpAvailable ? s.miGrid[(miRow - 1) * 16 + miCol] : nullptr;
    const amvp::MbModeInfo* left = fl.xdLeftAvailable ? s.miGrid[miRow * 16 + (miCol - 1)] : nullptr;
    fl.xdAboveBsize = above ? above->bsize : 0;
    fl.xdLeftBsize = left ? left->bsize : 0;
    fl.xdAboveInter = (above != nullptr && (above->block_mi.ref_frame[0] > 0 || above->block_mi.use_intrabc)) ? 1 : 0;
    fl.xdLeftInter = (left != nullptr && (left->block_mi.ref_frame[0] > 0 || left->block_mi.use_intrabc)) ? 1 : 0;
    fl.xdMbToRightEdge = (16 - (int)(s.leaf.bw >> 2) - miCol) * 4 * 8;
    fl.xdMbToBottomEdge = (16 - (int)(s.leaf.bh >> 2) - miRow) * 4 * 8;
}

// Wire the per-slot full-loop planes onto the candidate buffers mdStage0
// produced (candidate ci -> slot s.candSlotOf[ci]).
void wireFullLoopBuffers(DecisionState& s) {
    const int ys = 64;
    const int uvs = (int)s.leaf.buv;
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        const std::uint32_t slot = s.candSlotOf[ci];
        mdc::MdCandBf& b = s.bf[slot];
        b.pred = mdc::PicBuf{};
        b.pred.buf = s.predStore[slot];
        b.pred.u_buf = s.predUStore[slot];
        b.pred.v_buf = s.predVStore[slot];
        b.pred.stride = ys;
        b.pred.u_stride = uvs;
        b.pred.v_stride = (int)s.leaf.buvH;
        b.pred.width = s.leaf.bw;
        b.pred.height = s.leaf.bh;
        b.residual = mdc::PicBuf{};
        b.residual.buf = reinterpret_cast<std::uint8_t*>(s.residualYStore[slot]);
        b.residual.u_buf = reinterpret_cast<std::uint8_t*>(s.residualUStore[slot]);
        b.residual.v_buf = reinterpret_cast<std::uint8_t*>(s.residualVStore[slot]);
        b.residual.stride = ys;
        b.residual.u_stride = uvs;
        b.residual.v_stride = uvs;
        b.residual.width = s.leaf.bw;
        b.residual.height = s.leaf.bh;
        b.recon = mdc::PicBuf{};
        b.recon.buf = s.reconYStore[slot];
        b.recon.u_buf = s.reconUStore[slot];
        b.recon.v_buf = s.reconVStore[slot];
        b.recon.stride = ys;
        b.recon.u_stride = uvs;
        b.recon.v_stride = uvs;
        b.recon.width = s.leaf.bw;
        b.recon.height = s.leaf.bh;
        b.quant = mdc::PicBuf{};
        b.quant.buf = s.quantYStore[slot];
        b.quant.u_buf = s.quantUStore[slot];
        b.quant.v_buf = s.quantVStore[slot];
        b.quant.stride = ys;
        b.quant.u_stride = uvs;
        b.quant.v_stride = uvs;
        b.rec_coeff = mdc::PicBuf{};
        b.rec_coeff.buf = s.recCoeffYStore[slot];
        b.rec_coeff.u_buf = s.recCoeffUStore[slot];
        b.rec_coeff.v_buf = s.recCoeffVStore[slot];
        b.rec_coeff.stride = ys;
        b.rec_coeff.u_stride = uvs;
        b.rec_coeff.v_stride = uvs;
        // Full-loop state reset (the P3-4 full_loop_core start state).
        b.block_has_coeff = 0;
        b.y_has_coeff = 0;
        b.u_has_coeff = 0;
        b.v_has_coeff = 0;
        b.cnt_nz_coeff = 0;
        b.full_dist = 0;
        b.total_rate = 0;
        b.transform_type_uv = 0;
        std::memset(b.eob_y, 0, sizeof(b.eob_y));
        std::memset(b.eob_u, 0, sizeof(b.eob_u));
        std::memset(b.eob_v, 0, sizeof(b.eob_v));
        std::memset(b.transform_type, 0, sizeof(b.transform_type));
        std::memset(b.quant_dc_y, 0, sizeof(b.quant_dc_y));
        std::memset(b.quant_dc_u, 0, sizeof(b.quant_dc_u));
        std::memset(b.quant_dc_v, 0, sizeof(b.quant_dc_v));
        *b.full_cost = 0;
    }
    // TXS depth-1/2 scratch buffers (luma Y planes, 64-px stride).
    for (int i = 0; i < 2; ++i) {
        s.txCand[i] = mdc::MdCand{};
        mdc::MdCandBf& t = s.txBf[i];
        t = mdc::MdCandBf{};
        t.cand = &s.txCand[i];
        t.pred = mdc::PicBuf{};
        t.pred.buf = s.txPredY[i];
        t.pred.u_buf = s.predUStore[0];
        t.pred.v_buf = s.predVStore[0];
        t.pred.stride = ys;
        t.pred.u_stride = uvs;
        t.pred.v_stride = uvs;
        t.pred.width = s.leaf.bw;
        t.pred.height = s.leaf.bh;
        t.residual = mdc::PicBuf{};
        t.residual.buf = reinterpret_cast<std::uint8_t*>(s.txResidualY[i]);
        t.residual.u_buf = reinterpret_cast<std::uint8_t*>(s.residualUStore[0]);
        t.residual.v_buf = reinterpret_cast<std::uint8_t*>(s.residualVStore[0]);
        t.residual.stride = ys;
        t.residual.u_stride = uvs;
        t.residual.v_stride = uvs;
        t.recon = mdc::PicBuf{};
        t.recon.buf = s.txReconY[i];
        t.recon.u_buf = s.reconUStore[0];
        t.recon.v_buf = s.reconVStore[0];
        t.recon.stride = ys;
        t.recon.u_stride = uvs;
        t.recon.v_stride = uvs;
        t.quant = mdc::PicBuf{};
        t.quant.buf = s.txQuantY[i];
        t.quant.u_buf = s.quantUStore[0];
        t.quant.v_buf = s.quantVStore[0];
        t.quant.stride = ys;
        t.quant.u_stride = uvs;
        t.quant.v_stride = uvs;
        t.rec_coeff = mdc::PicBuf{};
        t.rec_coeff.buf = s.txRecCoeffY[i];
        t.rec_coeff.u_buf = s.recCoeffUStore[0];
        t.rec_coeff.v_buf = s.recCoeffVStore[0];
        t.rec_coeff.stride = ys;
        t.rec_coeff.u_stride = uvs;
        t.rec_coeff.v_stride = uvs;
    }
}

// FNV-1a 64 over a block plane (row-major, height rows of width bytes at
// stride); the dtrace9 recon digests.
std::uint64_t fnvPlane(const std::uint8_t* p, int w, int h, int stride) {
    std::uint64_t hsh = 1469598103934665603ULL;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            hsh ^= (std::uint64_t)p[y * stride + x];
            hsh *= 1099511628211ULL;
        }
    }
    return hsh & 0x3FFFFFFFFFFFFFFFULL;
}

// Run MDS1 -> MDS2 -> MDS3 and productFullModeDecision over the candidate
// slots. Returns the winning candidate index (injection order).
std::uint32_t runFullRdStages(DecisionState& s, const mdc::PicBuf& inputPic, std::uint32_t inputOrigin) {
    // P3-10: the reference builds the tx-org table once at init
    // (svt_aom_build_tx_org, transforms.c:52-90). The tests that exercise the
    // production driver (l19 artifact drivers) never run the l6 test-harness
    // init, so the table must be built here on first full-RD use (depth-1/2
    // TXS origins and TX_64X64 origins read it; an all-zero table silently
    // collapses every sub-TU origin to (0,0)).
    static const bool kTxOrgBuilt = [] {
        buildTxOrg();
        return true;
    }();
    (void)kTxOrgBuilt;
    mdc::FlCtx& fl = s.fl;
    // Candidate slots split by class (class 1 MVP, class 2 NEWMV - the only
    // classes the P2 candidate set injects).
    std::uint32_t classSlots[2][kMaxCands];
    std::uint32_t classCount[2] = {0, 0};
    std::uint32_t allSlots[kMaxCands];
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        const std::uint32_t cls = s.fastCand[ci].cand_class;
        const int k = (cls == 1) ? 0 : (cls == 2) ? 1 : -1;
        assert(k >= 0 && "P3-10: only inter candidate classes 1/2 are injected");
        if (k < 0) continue;
        classSlots[k][classCount[k]] = s.candSlotOf[ci];
        ++classCount[k];
    }
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) allSlots[ci] = s.candSlotOf[ci];
    for (int c = 0; c < l16_rdo::kCandClassTotalInj; ++c) {
        fl.md_stage_1_count[c] = 0;
        fl.mdStage2Count[c] = 0;
        fl.mdStage3Count[c] = 0;
        fl.candBuffIndices[c] = nullptr;
    }
    fl.candBuffIndices[1] = classSlots[0];
    fl.candBuffIndices[2] = classSlots[1];
    fl.md_stage_1_count[1] = classCount[0];
    fl.md_stage_1_count[2] = classCount[1];
    fl.mdStage2Count[1] = classCount[0];
    fl.mdStage2Count[2] = classCount[1];
    fl.mdStage3Count[1] = classCount[0];
    fl.mdStage3Count[2] = classCount[1];
    fl.bestCandidateIndexArray = allSlots;
    const mdc::MdLosslessSeg lossless{};

    // MDS1 (all classes).
    fl.mdStage = 1;
    for (int k = 0; k < 2; ++k) {
        if (classCount[k] == 0) continue;
        fl.target_class = (std::uint8_t)(k == 0 ? 1 : 2);
        mdc::mdStage1(&fl, inputPic, inputOrigin);
    }
    // MDS2 (no-op for inter candidates at SSSE_MDS1 with IFS off; called for
    // the reference walk).
    fl.mdStage = 2;
    for (int k = 0; k < 2; ++k) {
        if (classCount[k] == 0) continue;
        fl.target_class = (std::uint8_t)(k == 0 ? 1 : 2);
        mdc::mdStage2(&fl, inputPic, inputOrigin, lossless, 0);
    }
    // MDS3 (chroma + TX search).
    fl.mdStage = 3;
    fl.target_class = 0;
    mdc::mdStage3(&fl, inputPic, inputOrigin, s.candTotal, lossless, 0);

    // productFullModeDecision over all candidate slots in injection order.
    FullMdEnv env{};
    env.stage3TotalCount = s.candTotal;
    env.sharpnessUnipredBias = 0;
    env.isNoiseLevel = 0;
    env.pictureQp = 30;
    env.mdPaletteLevel = 0;
    env.interpolationFilter = (std::uint8_t)s.frmHdr.interpolation_filter;
    env.fullSbLambdaMd[0] = fl.full_sb_lambda_md[0];
    env.fullSbLambdaMd[1] = fl.full_sb_lambda_md[1];
    for (int i = 0; i < kFullMdRefTypes; ++i) {
        env.refMvStack[i] = s.refMvStack[i];
    }
    env.refMvCount = s.refMvCount;
    env.interModeCtx = s.interModeCtx;
    s.fullMd = FullMdBlk{};
    s.fullMdValid = 0;
    const std::uint32_t chosenSlot = productFullModeDecision(&fl, s.bfPtrs, s.candTotal, allSlots, env, &s.fullMd);
    s.fullMdValid = 1;
    std::uint32_t chosenCi = 0;
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        if (s.candSlotOf[ci] == chosenSlot) chosenCi = ci;
    }
    s.fullMdChosen = chosenCi;
    return chosenCi;
}

// ---------------------------------------------------------------------------
// The md stage-0 step: classify, mdStage0 per class (the P2 fast trace), then
// the P3-10 full-RD stages + chooser.
// ---------------------------------------------------------------------------
std::uint32_t runStage0(DecisionState& s, const InterDecisionInput& in, std::uint64_t* fastCostByCand) {
    l16_rdo::classifyStage0Candidates(s.injCand, s.candTotal, s.mdStage0Count, false);

    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        const InterInjectedCandidate& inj = s.injCand[ci];
        mdc::MdCand& fc = s.fastCand[ci];
        fc = mdc::MdCand{};
        fc.mode = (l16_rdo::PredictionMode)inj.mode;
        fc.use_intrabc = (std::uint8_t)inj.useIntrabc;
        fc.cand_class = (std::uint8_t)inj.candClass;
        fc.motion_mode = (std::uint8_t)inj.motionMode;
        fc.num_proj_ref = (std::uint8_t)inj.numProjRef;
        fc.is_interintra_used = (std::uint8_t)inj.isInterintraUsed;
        fc.interintra_mode = (std::uint8_t)inj.interintraMode;
        fc.use_wedge_interintra = (std::uint8_t)inj.useWedgeInterintra;
        fc.interintra_wedge_index = (std::uint8_t)inj.interintraWedgeIndex;
        fc.num_proj_ref = (std::uint8_t)inj.numProjRef;
        fc.ref_frame[0] = inj.refFrame[0];
        fc.ref_frame[1] = inj.refFrame[1];
        fc.interp_filters = inj.interpFilters;
        fc.mv_as_int[0] = (std::uint32_t)inj.mv[0];
        fc.mv_as_int[1] = (std::uint32_t)inj.mv[1];
        fc.pred_mv_as_int[0] = (std::uint32_t)inj.predMv[0];
        fc.pred_mv_as_int[1] = (std::uint32_t)inj.predMv[1];
        fc.tx_depth = 0;
        fc.angle_delta_y = 0;
        fc.angle_delta_uv = 0;
        fc.uv_mode = 0;
        fc.filter_intra_mode = 5;
        fc.palette_size[0] = 0;
        fc.palette_size[1] = 0;
        fc.palette_colors = nullptr;
        fc.transform_type_uv = 0;
        // P2-12b: the compound fields (AVERAGE / DIFFWTD / WEDGE + payload).
        fc.interinter_type = (std::uint8_t)inj.compoundType;
        fc.wedge_index = (std::uint8_t)inj.wedgeIndex;
        fc.wedge_sign = (std::uint8_t)inj.wedgeSign;
        fc.mask_type = (std::uint8_t)inj.maskType;
        fc.comp_group_idx = (std::uint8_t)inj.compGroupIdx;
        fc.compound_idx = (std::uint8_t)inj.compoundIdx;
        // P3-10: full-loop / productFullModeDecision inputs the P2 fast trace
        // did not carry: the DRL index and the warp parameters.
        fc.drl_index = (std::uint8_t)inj.drlIndex;
        fc.wm_params[0].wmtype = inj.wmParamsL0.wmtype;
        fc.wm_params[1].wmtype = inj.wmParamsL1.wmtype;
        for (int k = 0; k < 6; ++k) {
            fc.wm_params[0].wmmat[k] = inj.wmParamsL0.wmmat[k];
            fc.wm_params[1].wmmat[k] = inj.wmParamsL1.wmmat[k];
        }
    }

    for (int slot = 0; slot < kMaxBufSlots; ++slot) {
        s.bf[slot] = mdc::MdCandBf{};
        s.bf[slot].pred.buf = s.predStore[slot];
        s.bf[slot].pred.stride = 64;
        s.bf[slot].pred.width = s.leaf.bw;
        s.bf[slot].pred.height = s.leaf.bh;
        s.bf[slot].residual.buf = reinterpret_cast<std::uint8_t*>(s.residScratch);
        s.bf[slot].residual.stride = 64;
        s.bf[slot].residual.width = s.leaf.bw;
        s.bf[slot].residual.height = s.leaf.bh;
        s.bf[slot].fast_cost = &s.fastCostArr[slot];
        s.bf[slot].full_cost = &s.fullCostArr[slot];
        s.fastCostArr[slot] = 0;
        s.fullCostArr[slot] = 0;
        s.bfPtrs[slot] = &s.bf[slot];
    }
    for (int i = 0; i < kMaxCands; ++i) s.candSlotOf[i] = 0;

    mdc::FlCtx& fl = s.fl;
    fl = mdc::FlCtx{};
    fl.geom.bsize = s.leaf.bsize;
    fl.geom.bwidth = s.leaf.bw;
    fl.geom.bheight = s.leaf.bh;
    fl.geom.bwidth_uv = s.leaf.buv;
    fl.geom.bheight_uv = s.leaf.buvH;
    fl.geom.sq_size = s.leaf.bw;
    fl.blk_org_x = (std::int32_t)s.leaf.px;
    fl.blk_org_y = (std::int32_t)s.leaf.py;
    fl.sb_origin_x = 0;
    fl.sb_origin_y = 0;
    fl.hbd_md = 0;
    fl.encoder_bit_depth_gt_8 = 0;
    fl.shut_fast_rate = 0;
    fl.pd_pass = 1;
    fl.has_uv = 1;
    fl.bypass_encdec = 0;
    fl.mds_subres_step = 1;
    fl.uv_intra_comp_only = 0;
    fl.enable_psad = 0;
    fl.mds_do_chroma = 0;
    fl.mds_do_ifs = (in.enableIfs != 0) ? 1 : 0;
    fl.target_class = 0;
    fl.ifs_level = (in.enableIfs != 0) ? 1 : 0;  // IFS_MDS0
    fl.full_lambda_md[0] = in.fullLambda;
    fl.full_lambda_md[1] = 0;
    fl.fast_lambda_md[0] = in.fullLambda;
    fl.fast_lambda_md[1] = 0;
    fl.full_sb_lambda_md[0] = in.fullLambda;
    fl.full_sb_lambda_md[1] = 0;
    fl.qp_index = (std::uint8_t)in.qindex;
    fl.me_q_index = (std::uint8_t)in.qindex;
    fl.mds0_best_cost = (std::uint64_t)~0;
    fl.mds0_best_idx = 0;
    fl.mds0_best_class = 0;
    fl.mds0_best_class0_cost = (std::uint64_t)~0;
    for (int i = 0; i < l16_rdo::kCandClassTotalInj; ++i) {
        fl.mds0_best_cost_per_class[i] = (std::uint64_t)~0;
        fl.per_class_dist_to_cost_th[i] = 0xFFFF;
    }
    fl.md_me_dist = s.meSad;
    fl.md_pme_dist = (std::uint32_t)~0;
    fl.pruning_method_th = 0;
    fl.dist_to_cost_th = in.distToCostTh;
    fl.mds0_use_hadamard_blk = 0;
    fl.cand_elim_enabled = 0;
    fl.dc_only_th = 0;
    fl.skip_dc_th = 0;
    fl.reduce_filter_intra = 0;
    fl.intra_mode_end = 0;
    fl.prune_using_best_mode = 0;
    fl.skip_angular_delta1_th = -1;
    fl.skip_angular_delta2_th = -1;
    fl.skip_angular_delta3_th = -1;
    fl.obmc_enabled = 0;
    fl.obmc_trans_face_off = 0;
    fl.obmc_max_blk_size = 0;
    fl.cand_bf_ptr_array = s.bfPtrs;
    fl.fast_cost_array = s.fastCostArr;
    fl.txCoeffBuf = s.coeffScratch;
    fl.predTable[0] = nullptr;
    fl.predTable[1] = interPredictCb;
    fl.fastCostTable[0] = nullptr;
    fl.fastCostTable[1] = interFastCostCb;
    fl.is_motion_mode_switchable = s.frmHdr.is_motion_mode_switchable;
    fl.force_integer_mv = 0;
    fl.allow_warped_motion = s.frmHdr.allow_warped_motion;
    fl.gm_type_rf0 = s.gmApplied ? (std::uint8_t)s.gmGlobal.wmtype : (std::uint8_t)0;
    fl.overlappable_neighbors = s.overlappableNeighbors;
    fl.performMds1 = 0;
    fl.bypassMdStage1 = 1;
    fl.bypassMdStage2 = 1;
    fl.reducedTxSet = 1;
    fl.driverCtx = &s;
    // P3-10: the P3-7b config composition + derived lambda + full-loop
    // controls (also sets full_lambda_md[0] = 33,847 for the q100 8-bit cell).
    configureFullRd(s, in);

    mdc::PicBuf inputPic{};
    inputPic.buf = const_cast<std::uint8_t*>(in.srcY);
    inputPic.stride = in.srcStrideY;
    inputPic.u_buf = const_cast<std::uint8_t*>(in.srcU);
    inputPic.v_buf = const_cast<std::uint8_t*>(in.srcV);
    inputPic.u_stride = in.srcStrideU;
    inputPic.v_stride = in.srcStrideV;
    inputPic.width = 64;
    inputPic.height = 64;
    const std::uint32_t inputOrigin =
        (std::uint32_t)s.leaf.py * in.srcStrideY + (std::uint32_t)s.leaf.px;

    // Every stage-0 candidate is processed: md_stage_1_count = md_stage_0_count
    // (the P2 projection chooses over all candidates; buffer_count = count + 1
    // keeps one slot per candidate). Class order 1 (MVP) then 2 (NEWMV).
    std::uint32_t bufferStart = 0;
    const std::uint32_t classOrder[2] = {1, 2};
    std::uint32_t perClassSlot[5] = {0};
    for (int pass = 0; pass < 2; ++pass) {
        const std::uint32_t cls = classOrder[pass];
        const std::uint32_t count = s.mdStage0Count[cls];
        if (count == 0) continue;
        const std::uint32_t maxBuffers = count + 1;
        s.fl.target_class = (std::uint8_t)cls;
        s.fl.md_stage_1_count[cls] = count;
        mdc::mdStage0(&s.fl, s.bfPtrs, s.fastCand, s.candTotal, inputPic, inputOrigin, bufferStart,
                      maxBuffers, 0 /* unipred_bias */, (std::uint8_t)in.qindex,
                      (std::uint32_t)l16_rdo::EIGHTTAP_REGULAR_L16);
        // Map candidates of this class to their buffer slots in injection order.
        std::uint32_t k = 0;
        for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
            if (s.fastCand[ci].cand_class != cls) continue;
            s.candSlotOf[ci] = bufferStart + k;
            ++k;
        }
        bufferStart += maxBuffers;
    }
    (void)perClassSlot;

    // P3-10: wire the per-slot full-loop planes, then run MDS1..MDS3 +
    // productFullModeDecision over the same candidate buffers.
    wireFullLoopBuffers(s);
    runFullRdStages(s, inputPic, inputOrigin);

    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        fastCostByCand[ci] = s.fastCostArr[s.candSlotOf[ci]];
    }
    return s.candTotal;
}

// Build the trace row from the state (capture arrays + candidates).
void buildTrace(const DecisionState& s, InterDecisionTrace* trace) {
    trace->numCands = s.candTotal;
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        const InterInjectedCandidate& inj = s.injCand[ci];
        InterDecisionCand& c = trace->cands[ci];
        c = InterDecisionCand{};
        c.mode = inj.mode;
        c.refFrame[0] = inj.refFrame[0];
        c.refFrame[1] = inj.refFrame[1];
        c.mv[0] = inj.mv[0];
        c.mv[1] = inj.mv[1];
        c.predMv[0] = inj.predMv[0];
        c.predMv[1] = inj.predMv[1];
        c.drlIndex = inj.drlIndex;
        c.candClass = (std::uint8_t)inj.candClass;
        c.lumaFastDist = s.candLumaDist[ci];
        c.fastCost = s.candCost[ci];
        c.fastLumaRate = s.candLumaRate[ci];
        c.fastChromaRate = s.candChromaRate[ci];
        c.compoundType = inj.compoundType;
        c.compGroupIdx = inj.compGroupIdx;
        c.compoundIdx = inj.compoundIdx;
        c.wedgeIndex = inj.wedgeIndex;
        c.wedgeSign = inj.wedgeSign;
        c.maskType = inj.maskType;
        c.motionMode = inj.motionMode;
        c.numProjRef = inj.numProjRef;
        c.interpFilters = inj.interpFilters;
        c.isInterintraUsed = inj.isInterintraUsed;
        c.interintraMode = inj.interintraMode;
        c.useWedgeInterintra = inj.useWedgeInterintra;
        c.interintraWedgeIndex = inj.interintraWedgeIndex;
    }
    std::uint64_t costs[kMaxCands];
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) costs[ci] = s.candCost[ci];
    if (s.fullMdValid) {
        // P3-10: the full driver's decision is the productFullModeDecision
        // winner over the full-RD costs (chosenIndex/chosenCost = full winner
        // and full_cost); the fast-cost candidate capture stays in cands[].
        trace->chosenIndex = s.fullMdChosen;
        trace->chosenCost = s.fullMd.cost;
        trace->fullRdValid = 1;
        for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
            const mdc::MdCandBf& cb = s.bf[s.candSlotOf[ci]];
            trace->cands[ci].fullCost = *cb.full_cost;
            trace->cands[ci].fullDist = cb.full_dist;
            trace->cands[ci].totalRate = cb.total_rate;
        }
        const FullMdBlk& fm = s.fullMd;
        trace->totalRate = fm.blk.total_rate;
        trace->fullDist = fm.full_dist;
        trace->txDepth = fm.blk.block_mi.tx_depth;
        trace->skip = fm.blk.block_mi.skip;
        trace->blockHasCoeff = fm.blk.block_has_coeff;
        trace->cntNzCoeff = fm.blk.cnt_nz_coeff;
        trace->txTypeY = (std::int32_t)fm.blk.tx_type[0];
        trace->txTypeUv = (std::int32_t)fm.blk.tx_type_uv;
        for (int i = 0; i < 16; ++i) {
            trace->eobY[i] = (std::int32_t)fm.blk.eob.y[i];
            trace->quantDcY[i] = (std::int32_t)fm.blk.quant_dc.y[i];
        }
        for (int i = 0; i < 4; ++i) {
            trace->eobU[i] = (std::int32_t)fm.blk.eob.u[i];
            trace->eobV[i] = (std::int32_t)fm.blk.eob.v[i];
            trace->quantDcU[i] = (std::int32_t)fm.blk.quant_dc.u[i];
            trace->quantDcV[i] = (std::int32_t)fm.blk.quant_dc.v[i];
        }
        const std::uint32_t slot = s.candSlotOf[s.fullMdChosen];
        const mdc::MdCandBf& cb = s.bf[slot];
        trace->reconHashY = fnvPlane(cb.recon.buf, (int)s.leaf.bw, (int)s.leaf.bh, 64);
        trace->reconHashU = fnvPlane(cb.recon.u_buf, (int)s.leaf.buv, (int)s.leaf.buvH, (int)s.leaf.buv);
        trace->reconHashV = fnvPlane(cb.recon.v_buf, (int)s.leaf.buv, (int)s.leaf.buvH, (int)s.leaf.buvH);
    } else {
        trace->chosenIndex = chooseBestInterCandidate(costs, s.candTotal);
        trace->chosenCost = s.candTotal ? costs[trace->chosenIndex] : 0;
    }
    trace->meMv = s.meMv;
    trace->meFpMv = s.meFpMv;
    trace->meSad = s.meSad;
}

// Fill the ClBlk carrier from the chosen candidate.
void fillClBlk(const DecisionState& s, std::uint32_t chosen, cl::ClBlk* blk,
               InterCarriedState* carried = nullptr) {
    *blk = cl::ClBlk{};
    if (chosen >= s.candTotal) return;
    const InterInjectedCandidate& inj = s.injCand[chosen];
    blk->block_mi.mode = (l16_rdo::PredictionMode)inj.mode;
    blk->block_mi.uv_mode = (entropy::UvPredictionMode)0;
    blk->block_mi.mv[0][0] = (std::int32_t)(std::int16_t)(inj.mv[0] & 0xFFFF);
    blk->block_mi.mv[0][1] = (std::int32_t)(std::int16_t)((inj.mv[0] >> 16) & 0xFFFF);
    blk->block_mi.mv[1][0] = (std::int32_t)(std::int16_t)(inj.mv[1] & 0xFFFF);
    blk->block_mi.mv[1][1] = (std::int32_t)(std::int16_t)((inj.mv[1] >> 16) & 0xFFFF);
    blk->block_mi.ref_frame[0] = inj.refFrame[0];
    blk->block_mi.ref_frame[1] = inj.refFrame[1];
    blk->block_mi.interp_filters = inj.interpFilters;
    blk->block_mi.motion_mode = (std::uint8_t)inj.motionMode;
    // P2-13b: carry the decided warp model + sample count to the emitter
    // (IDENTITY / 0 for every non-warped candidate).
    for (int r = 0; r < 2; ++r) {
        blk->wm[r] = motion::amvp::WarpedMotionParams{};
        blk->wm[r].wmtype = (motion::amvp::TransformationType)inj.wmParamsL0.wmtype;
        for (int k = 0; k < 6; ++k) blk->wm[r].wmmat[k] = inj.wmParamsL0.wmmat[k];
    }
    blk->wm[1].wmtype = (motion::amvp::TransformationType)inj.wmParamsL1.wmtype;
    for (int k = 0; k < 6; ++k) blk->wm[1].wmmat[k] = inj.wmParamsL1.wmmat[k];
    if (blk->wm[0].wmtype == motion::amvp::IDENTITY) {
        blk->wm[0].wmmat[2] = 1 << 16;
        blk->wm[0].wmmat[5] = 1 << 16;
    }
    blk->numProjRef = inj.numProjRef;
    blk->block_mi.interintra_mode = (std::uint8_t)inj.interintraMode;
    blk->block_mi.angle_delta[0] = 0;
    blk->block_mi.angle_delta[1] = 0;
    blk->block_mi.filter_intra_mode = 5;
    blk->block_mi.cfl_alpha_signs = 0;
    blk->block_mi.cfl_alpha_idx = 0;
    blk->block_mi.tx_depth = 0;
    blk->block_mi.is_interintra_used = (unsigned)inj.isInterintraUsed;
    blk->block_mi.use_wedge_interintra = (unsigned)(inj.useWedgeInterintra != 0);
    blk->block_mi.interintra_wedge_index = (std::int8_t)inj.interintraWedgeIndex;
    blk->block_mi.comp_group_idx = (unsigned)(inj.compGroupIdx != 0);
    blk->block_mi.compound_idx = (unsigned)(inj.compoundIdx != 0);
    blk->block_mi.interinter_type = (std::uint8_t)inj.compoundType;
    blk->block_mi.wedge_index = (std::uint8_t)inj.wedgeIndex;
    blk->block_mi.wedge_sign = (std::uint8_t)inj.wedgeSign;
    blk->block_mi.mask_type = (std::uint8_t)inj.maskType;
    blk->block_mi.skip = 0;
    blk->block_mi.skip_mode = 0;
    blk->block_mi.use_intrabc = (unsigned)inj.useIntrabc;
    blk->predmv[0].as_int = (std::uint32_t)inj.predMv[0];
    blk->predmv[1].as_int = (std::uint32_t)inj.predMv[1];
    blk->drl_index = inj.drlIndex;
    blk->inter_mode_ctx = (std::int16_t)((s.refListMode == 1) ? s.interModeCtx[kCompLastBwdref]
                                                              : s.interModeCtx[1]);
    blk->overlappable_neighbors = s.overlappableNeighbors;
    blk->qindex = (std::uint8_t)s.fl.qp_index;
    // P3-10: overlay the full-RD productFullModeDecision commit (skip / TX
    // depth / tx types / EOB / quant DC / has-coeff state / total rate, and the
    // pd_pass-1 mode/drl contexts). The mode/MV/ref/wm/base-context fields
    // above are the candidate carrier the emitter reads and match the fullMd
    // block_mi.
    if (s.fullMdValid) {
        const FullMdBlk& fm = s.fullMd;
        blk->total_rate = fm.blk.total_rate;
        blk->block_mi.tx_depth = fm.blk.block_mi.tx_depth;
        blk->block_mi.skip = fm.blk.block_mi.skip;
        blk->block_mi.skip_mode = fm.blk.block_mi.skip_mode;
        blk->block_mi.uv_mode = fm.blk.block_mi.uv_mode;
        blk->tx_type_uv = fm.blk.tx_type_uv;
        for (int i = 0; i < 16; ++i) {
            blk->tx_type[i] = fm.blk.tx_type[i];
            blk->eob.y[i] = fm.blk.eob.y[i];
            blk->quant_dc.y[i] = fm.blk.quant_dc.y[i];
        }
        for (int i = 0; i < 4; ++i) {
            blk->eob.u[i] = fm.blk.eob.u[i];
            blk->eob.v[i] = fm.blk.eob.v[i];
            blk->quant_dc.u[i] = fm.blk.quant_dc.u[i];
            blk->quant_dc.v[i] = fm.blk.quant_dc.v[i];
        }
        blk->block_has_coeff = fm.blk.block_has_coeff;
        blk->cnt_nz_coeff = fm.blk.cnt_nz_coeff;
        blk->y_has_coeff = fm.blk.y_has_coeff;
        blk->u_has_coeff = fm.blk.u_has_coeff;
        blk->v_has_coeff = fm.blk.v_has_coeff;
        if (s.fl.pd_pass == 1) {
            blk->inter_mode_ctx = fm.blk.inter_mode_ctx;
            for (int i = 0; i < 2; ++i) {
                blk->drl_ctx[i] = fm.blk.drl_ctx[i];
                blk->drl_ctx_near[i] = fm.blk.drl_ctx_near[i];
            }
        }
        // P4-3b: copy the winner's recon + quantized coefficients into the
        // caller-owned carrier so the ClBlk pointers outlive DecisionState.
        if (carried != nullptr) {
            const std::uint32_t slot = s.candSlotOf[s.fullMdChosen];
            const mdc::MdCandBf& cb = s.bf[slot];
            std::memcpy(carried->reconY, cb.recon.buf, sizeof(carried->reconY));
            std::memcpy(carried->reconU, cb.recon.u_buf, sizeof(carried->reconU));
            std::memcpy(carried->reconV, cb.recon.v_buf, sizeof(carried->reconV));
            carried->reconStrideU = (int)cb.recon.u_stride;
            carried->reconStrideV = (int)cb.recon.v_stride;
            std::memcpy(carried->quantY, cb.quant.buf, sizeof(carried->quantY));
            std::memcpy(carried->quantU, cb.quant.u_buf, sizeof(carried->quantU));
            std::memcpy(carried->quantV, cb.quant.v_buf, sizeof(carried->quantV));
            std::memcpy(carried->dqY, cb.rec_coeff.buf, sizeof(carried->dqY));
            std::memcpy(carried->dqU, cb.rec_coeff.u_buf, sizeof(carried->dqU));
            std::memcpy(carried->dqV, cb.rec_coeff.v_buf, sizeof(carried->dqV));
            blk->recon_tmp_y = carried->reconY;
            blk->recon_tmp_y_stride = 64;
            blk->recon_tmp_u = carried->reconU;
            blk->recon_tmp_u_stride = (std::uint32_t)carried->reconStrideU;
            blk->recon_tmp_v = carried->reconV;
            blk->recon_tmp_v_stride = (std::uint32_t)carried->reconStrideV;
            blk->coeff_tmp_y = carried->quantY;
            blk->coeff_tmp_u = carried->quantU;
            blk->coeff_tmp_v = carried->quantV;
            blk->dq_tmp_y = carried->dqY;
            blk->dq_tmp_u = carried->dqU;
            blk->dq_tmp_v = carried->dqV;
        }
    }
}

// Fill the P2-11 leaf metadata (contexts the fast cost / emission read).
void fillGridLeafMeta(const DecisionState& s, const InterInjectedCandidate& inj, int leafIndex,
                      InterGridLeafDecision* d) {
    d->leafIndex = (std::uint32_t)leafIndex;
    d->x = (std::int32_t)s.leaf.px;
    d->y = (std::int32_t)s.leaf.py;
    d->modeCtx = s.interModeCtx[1];
    d->refMvCount = s.refMvCount[1];
    for (int i = 0; i < 4; ++i) d->refMvWeight[i] = s.refMvStack[1][i].weight;
    for (int i = 0; i < 8; ++i) d->neighborsRefCounts[i] = s.icXd.neighborsRefCounts[i];
    d->estimateRefBits = s.estimateRefBits[1];
    gridctx::drlContexts(s.mvp, 1, inj.mode, d->drlCtx, d->drlCtxNear);
}

// The explicit trace fixture -> fast cost for one candidate. The caller has
// already set the state's context surface (inter_mode_ctx, ref stack/count,
// xd neighbor ref counts, estimate bits); fillInterCostCtx re-copies them.
std::uint64_t traceCandidateCost(DecisionState& s, const InterTraceCandInput& src, std::uint64_t fullLambda,
                                 InterDecisionCand* c) {
    c->mode = src.mode;
    c->refFrame[0] = src.refFrame[0];
    c->refFrame[1] = src.refFrame[1];
    c->mv[0] = src.mv[0];
    c->mv[1] = src.mv[1];
    c->predMv[0] = src.predMv[0];
    c->predMv[1] = src.predMv[1];
    c->drlIndex = src.drlIndex;
    c->candClass = 0;
    c->lumaFastDist = src.lumaFastDist;

    InterCostCand cand{};
    cand.block_mi.mode = (l16_rdo::PredictionMode)src.mode;
    cand.block_mi.mv[0].as_int = (std::uint32_t)src.mv[0];
    cand.block_mi.mv[1].as_int = (std::uint32_t)src.mv[1];
    cand.block_mi.refFrame[0] = (l16_rdo::MvReferenceFrame)src.refFrame[0];
    cand.block_mi.refFrame[1] = (l16_rdo::MvReferenceFrame)src.refFrame[1];
    cand.block_mi.interpFilters = 0;  // EIGHTAP_REGULAR pack
    cand.block_mi.interinter_comp.type = l16_rdo::COMPOUND_AVERAGE_L16;
    cand.block_mi.motion_mode = l16_rdo::SIMPLE_TRANSLATION;
    cand.block_mi.numProjRef = 0;
    cand.block_mi.interintraMode = 0;
    cand.block_mi.interintraWedgeIndex = 0;
    cand.block_mi.isInterintraUsed = 0;
    cand.block_mi.useWedgeInterintra = 0;
    cand.block_mi.compGroupIdx = 0;
    cand.block_mi.compoundIdx = 0;
    cand.block_mi.skip = 0;
    cand.block_mi.skipMode = 0;
    cand.block_mi.useIntrabc = 0;
    cand.pred_mv[0].as_int = (std::uint32_t)src.predMv[0];
    cand.pred_mv[1].as_int = (std::uint32_t)src.predMv[1];
    cand.skip_mode_allowed = false;
    cand.drl_index = src.drlIndex;

    fillInterCostCtx(s);
    InterCostCandBuf buf{};
    buf.cand = &cand;
    buf.fast_luma_rate = 0;
    buf.fast_chroma_rate = 0;
    const std::uint64_t cost =
        l16_rdo::svtAomInterFastCost(&s.icCtx, &s.icPcs, &buf, fullLambda, src.lumaFastDist);
    c->fastCost = cost;
    c->fastLumaRate = buf.fast_luma_rate;
    c->fastChromaRate = buf.fast_chroma_rate;
    return cost;
}

}  // namespace

mdc::MdSubPelCtrls deriveInterDecisionSubpelCtrls(std::uint8_t meSubpelLevel) {
    l16_rdo::mode_config::MdSubPelSearchCtrls d{};
    l16_rdo::mode_config::setMdSubpelMeCtrls(d, meSubpelLevel);
    mdc::MdSubPelCtrls c{};
    c.enabled = d.enabled;
    c.subpel_search_type = static_cast<mdc::SubpelSearchType>(d.subpelSearchType);
    c.max_precision = static_cast<mdc::SubpelForceStop>(d.maxPrecision);
    c.subpel_search_method = static_cast<mdc::SubpelSearchMethods>(d.subpelSearchMethod);
    c.subpel_iters_per_step = d.subpelItersPerStep;
    c.pred_variance_th = d.predVarianceTh;
    c.abs_th_mult = d.absThMult;
    c.round_dev_th = d.roundDevTh;
    c.skip_diag_refinement = d.skipDiagRefinement;
    c.min_blk_sz = d.minBlkSz;
    c.mvp_th = d.mvpTh;
    c.hp_mv_th = d.hpMvTh;
    c.bias_fp = d.biasFp;
    return c;
}

mdc::MdSubPelCtrls lastInterDecisionSubpelCtrls() {
    return g_lastRefineSubpelCtrls;
}

std::uint32_t chooseBestInterCandidate(const std::uint64_t* fastCosts, std::uint32_t count) {
    if (count == 0 || fastCosts == nullptr) return 0;
    std::uint32_t bestIdx = 0;
    std::uint64_t bestCost = (std::uint64_t)~0;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (fastCosts[i] < bestCost) {
            bestCost = fastCosts[i];
            bestIdx = i;
        }
    }
    return bestIdx;
}

void interDecisionLambdas(std::int32_t qindex, std::uint32_t* fullLambda0,
                          std::uint32_t* fullLambda1) {
    l16_rdo::mode_config::MdCfgOut out{};
    makeDecisionMdCfgOut(qindex, &out);
    LambdaAssignCtx lam{};
    assignDecisionLambdas(qindex, out, &lam);
    if (fullLambda0 != nullptr) *fullLambda0 = lam.full_lambda_md[0];
    if (fullLambda1 != nullptr) *fullLambda1 = lam.full_lambda_md[1];
}

namespace {

// The high-bit-depth prediction + distortion of one trace candidate. The
// carrier contract mirrors encodeHbd10InterLeaf: 64x64 luma / 32x32 4:2:0
// chroma, block origin (0, 0), widened bit depth, EIGHTAP_REGULAR (pack 0).
// The destination planes are the block-local uint16 buffers at stride 64/32.
bool evaluateHbdCandidate(const InterDecisionCand& c, const InterHbdRerankInput& in,
                          std::uint16_t* predY, std::uint16_t* predU, std::uint16_t* predV,
                          std::uint64_t* sseOut) {
    const int cw = in.chroma444 ? 64 : 32;
    const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
    const bool hasUv = !in.monochrome;
    cl::ClEdCtx ed{};
    ed.bsize = entropy::BLOCK_64X64;
    ed.bwidth = 64;
    ed.bheight = 64;
    ed.bwidth_uv = static_cast<std::uint16_t>(cw);
    ed.bheight_uv = static_cast<std::uint16_t>(ch);
    ed.sq_size = 64;
    ed.blk_org_x = 0;
    ed.blk_org_y = 0;
    cl::ClBlk blk{};
    blk.block_mi.mode = (l16_rdo::PredictionMode)c.mode;
    blk.block_mi.mv[0][0] = (std::int32_t)(std::int16_t)(c.mv[0] & 0xFFFF);
    blk.block_mi.mv[0][1] = (std::int32_t)(std::int16_t)((c.mv[0] >> 16) & 0xFFFF);
    blk.block_mi.mv[1][0] = (std::int32_t)(std::int16_t)(c.mv[1] & 0xFFFF);
    blk.block_mi.mv[1][1] = (std::int32_t)(std::int16_t)((c.mv[1] >> 16) & 0xFFFF);
    blk.block_mi.ref_frame[0] = (std::uint8_t)c.refFrame[0];
    blk.block_mi.ref_frame[1] = (std::uint8_t)c.refFrame[1];
    blk.block_mi.interp_filters = (std::uint32_t)c.interpFilters;
    blk.block_mi.motion_mode = (std::uint8_t)c.motionMode;
    blk.numProjRef = c.numProjRef;
    blk.block_mi.skip = 0;
    blk.block_mi.tx_depth = 0;

    if (in.gmBorder > 0) {
        // P4-12s: ROTZOOM leaf - only the GLOBALMV single-reference candidate
        // is eligible; its prediction is the windowed warp on the real HBD
        // planes (the same warp the emitter writes).
        if (c.mode != 15 /* GLOBALMV */ || c.refFrame[0] != 1 /* LAST */ || c.refFrame[1] > 0)
            return false;
        if (!predictGmWarpWindowHbd(in.refY, in.refStrideY, in.refU, in.refStrideU, in.refV,
                                    in.refStrideV, in.gmBorder, in.gmWmtype, in.gmWmmat,
                                    in.chroma444, in.chroma422, in.bitDepth,
                                    in.monochrome ? 1 : 0, predY, 64u, predU,
                                    static_cast<std::uint32_t>(cw), predV,
                                    static_cast<std::uint32_t>(cw)))
            return false;
    } else {
    // Real-subampling prediction through the wall: 4:2:0 (1,1), 4:2:2 (1,0) and
    // 4:4:4 (0,0). The destination planes are block-local uint16 buffers with
    // element strides 64 / cw.
    cl::InterPredictionArgs ia{};
    ia.blk = &blk;
    ia.bsize = entropy::BLOCK_64X64;
    ia.shape = 0;
    ia.blk_org_x = 0;
    ia.blk_org_y = 0;
    ia.component_mask = hasUv ? cl::kPictureBufferDescFullMask : cl::kPictureBufferDescLumaMask;
    ia.encoder_bit_depth = static_cast<std::uint8_t>(in.bitDepth);
    ia.is_16bit = 1;
    ia.ref_pic_l0 = reinterpret_cast<const std::uint8_t*>(in.refY);
    ia.ref_l0_stride = in.refStrideY;
    ia.ref_pic_l1 = nullptr;
    ia.ref_l1_stride = 0;
    ia.ref_pic_u = reinterpret_cast<const std::uint8_t*>(in.refU);
    ia.ref_u_stride = in.refStrideU;
    ia.ref_pic_v = reinterpret_cast<const std::uint8_t*>(in.refV);
    ia.ref_v_stride = in.refStrideV;
    ia.ref_pic_u1 = nullptr;
    ia.ref_u1_stride = 0;
    ia.ref_pic_v1 = nullptr;
    ia.ref_v1_stride = 0;
    ia.frame_width = 64;
    ia.frame_height = 64;
    ia.super_block_size = 64;
    ia.mb_to_left_edge = 0;
    ia.mb_to_right_edge = 0;
    ia.mb_to_top_edge = 0;
    ia.mb_to_bottom_edge = 0;
    ia.subsampling_x = static_cast<std::uint8_t>(in.chroma444 ? 0 : 1);
    ia.subsampling_y = static_cast<std::uint8_t>((in.chroma444 || in.chroma422) ? 0 : 1);
    in.interPredictionFn(ed, ia, nullptr, nullptr, nullptr,
                         reinterpret_cast<std::uint8_t*>(predY), 64,
                         reinterpret_cast<std::uint8_t*>(predU), static_cast<std::uint32_t>(cw),
                         reinterpret_cast<std::uint8_t*>(predV), static_cast<std::uint32_t>(cw));
    }

    // Distortion on the real uint16 planes: luma SSE on 64x64 plus both chroma
    // planes on their real geometry (cw x ch: 32x32 4:2:0, 32x64 4:2:2,
    // 64x64 4:4:4). Element strides, the real-address convention.
    std::uint64_t sse = 0;
    for (int r = 0; r < 64; ++r) {
        for (int cc = 0; cc < 64; ++cc) {
            const int d = (int)predY[r * 64 + cc] - (int)in.srcY[(std::size_t)r * in.srcStrideY + cc];
            sse += (std::uint64_t)(d * d);
        }
    }
    if (hasUv) {
        for (int r = 0; r < ch; ++r) {
            for (int cc = 0; cc < cw; ++cc) {
                int d = (int)predU[r * cw + cc] - (int)in.srcU[(std::size_t)r * in.srcStrideU + cc];
                sse += (std::uint64_t)(d * d);
                d = (int)predV[r * cw + cc] - (int)in.srcV[(std::size_t)r * in.srcStrideV + cc];
                sse += (std::uint64_t)(d * d);
            }
        }
    }
    *sseOut = sse;
    return true;
}

// Heap scratch for the HBD re-rank: the prediction planes and 32x32 scan used
// by every candidate part, plus the lossy HBD scoring chain (a fixed-emission
// HBD leaf transform/quantize/inverse per candidate). Kept off the stack
// because the arrays total about 75 KB and the low-delay P driver already has
// a large frame (the in-process CLI test hit a 1 MB stack overflow with these
// arrays on the stack).
struct HbdRerankScratch {
    std::uint16_t predY[64 * 64];
    std::uint16_t predU[64 * 64];
    std::uint16_t predV[64 * 64];
    std::int16_t scan32[1024];
    std::int16_t res[4096];
    std::int32_t coeff[4096];
    std::int32_t tok[1024];
    std::int32_t qc[1024];
    std::int32_t dq[1024];
    std::int32_t dqFull[4096];
    std::uint16_t rec[4096];
    std::uint8_t levelsBuf[(64 + 4) * (64 + 4) + 16];
    std::int8_t coeffContexts[l16_rdo::kMaxTxSquare];
};

// Reference fullCost TX-size symbol rate for the single 64x64 decision cell
// (svt_aom_full_cost -> getTxSizeBits, rd_cost.c:1349-1470, :1782-1816; shared
// by the 8-bit and HBD re-rank): the
// 64x64 leaf sits at miRow=miCol=0 with up/left unavailable, above/left bsize
// 0, inter flags 0, mb_to_right/bottom_edge 0 and a fresh zero TX context
// (configureFullRd), and the cell codes TX_MODE_SELECT.
std::uint64_t cellTxSizeBits(const l16_rdo::MdRateEstimationContext& me, int txDepth,
                            int refFrame0, bool blockHasCoeff) {
    std::uint8_t above[16] = {0};
    std::uint8_t left[16] = {0};
    const std::uint8_t zero[16] = {0};
    l16_rdo::FullCostCtx fc{};
    fc.me = &me;
    fc.txMode = l16_rdo::kTxModeSelect;
    fc.skipCoeffCtx = 0;
    fc.skipModeCtx = 0;
    fc.tuneSsimLevel = 0;
    fc.shutFastRate = 0;
    fc.blkSkipDecision = 1;
    fc.bsize = static_cast<std::int32_t>(entropy::BLOCK_64X64);
    fc.bwidth = 64;
    fc.bheight = 64;
    fc.blkOrgX = 0;
    fc.blkOrgY = 0;
    fc.upAvailable = 0;
    fc.leftAvailable = 0;
    fc.aboveBsize = 0;
    fc.leftBsize = 0;
    fc.aboveInter = 0;
    fc.leftInter = 0;
    fc.mbToRightEdge = 0;
    fc.mbToBottomEdge = 0;
    fc.txfmAbovePtr = zero;
    fc.txfmLeftPtr = zero;
    fc.aboveTxfmCtx = above;
    fc.leftTxfmCtx = left;
    l16_rdo::FullCostCand cand{};
    cand.refFrame[0] = refFrame0;
    cand.useIntrabc = 0;
    return l16_rdo::getTxSizeBits(fc, cand, static_cast<std::uint8_t>(txDepth), blockHasCoeff);
}

// One evaluated transform type of a depth-1 luma TX_32X32 TU (8-bit and HBD
// re-rank TXT, P3-6e/P3-6f).
struct TuEval8 {
    std::uint64_t sse;
    std::uint64_t coeffBits;
    std::uint64_t txTypeBits;
    std::uint16_t eob;
    std::int32_t satd;
};

// Lossy high-bit-depth scoring on the real fixed-emission chain of the HBD
// inter leaf: forward transform (TX_64X64 luma compacted to 32x32 token
// domain, TX_32X32 chroma), quantizeFpHb with the live bit-depth quant tables,
// inverse transform on the prediction, and the txbEstimateCoeffBits
// coefficient-bit estimate over the default inter rate tables.
bool evaluateHbdLossy(const InterDecisionCand& c, const InterHbdRerankInput& in,
                      const std::uint16_t* predY, const std::uint16_t* predU,
                      const std::uint16_t* predV, const transforms::QuantTables& qt,
                      const std::int16_t* scan32,
                      const l16_rdo::MdRateEstimationContext& me,
                      HbdRerankScratch* scratch, int txDepth, std::uint64_t* reconSseOut,
                      std::uint64_t* coeffBitsOut, bool* blockHasCoeffOut,
                      std::uint64_t* txTypeBitsOut, std::uint8_t txTypesOut[4]) {
    const int bd = in.bitDepth;
    std::uint64_t txTypeBits = 0;
    for (int ti = 0; ti < 4; ++ti) txTypesOut[ti] = 0;
    l16_rdo::TxbEstimateCtx tc{};
    tc.me = &me;
    tc.mdsSubresStep = 0;
    tc.mdsFastCoeffEstLevel = 1;
    tc.levelsBuf = scratch->levelsBuf;
    tc.coeffContexts = scratch->coeffContexts;
    tc.lumaMode = c.mode;
    tc.filterIntraMode = 5;
    tc.isInter = true;
    tc.reducedTxSet = true;
    tc.lumaTxbSkipCtx = 0;
    tc.cbTxbSkipCtx = 0;
    tc.crTxbSkipCtx = 0;
    tc.lumaDcSignCtx = 0;
    tc.cbDcSignCtx = 0;
    tc.crDcSignCtx = 0;
    tc.allowUpdateCdf = 0;
    tc.fc = nullptr;
    tc.fcSyntax = nullptr;
    std::uint64_t reconSse = 0;
    std::uint64_t coeffBits = 0;
    bool hasCoeff = false;
    if (txDepth == 0) {
        // ---- luma, TX depth 0: one TX_64X64 DCT_DCT (compacted 32x32 token
        // domain, log_scale 2) ----
        for (int r = 0; r < 64; ++r) {
            for (int cc = 0; cc < 64; ++cc) {
                scratch->res[r * 64 + cc] = static_cast<std::int16_t>(
                    static_cast<int>(in.srcY[(std::size_t)r * in.srcStrideY + cc]) - static_cast<int>(predY[r * 64 + cc]));
            }
        }
        transforms::TxfmParamHb tp{};
        tp.txType = transforms::TxType::DCT_DCT;
        tp.txSize = transforms::TxSize::TX_64X64;
        tp.lossless = 0;
        tp.bd = bd;
        tp.isHbd = 1;
        tp.eob = 0;
        std::memset(scratch->coeff, 0, sizeof(scratch->coeff));
        transforms::highbdFwdTxfmHb(scratch->res, scratch->coeff, 64, tp);
        std::memset(scratch->tok, 0, sizeof(scratch->tok));
        for (int r = 0; r < 32; ++r)
            for (int cc = 0; cc < 32; ++cc) scratch->tok[r * 32 + cc] = scratch->coeff[r * 64 + cc];
        std::memset(scratch->qc, 0, sizeof(scratch->qc));
        std::memset(scratch->dq, 0, sizeof(scratch->dq));
        std::uint16_t eob = 0;
        transforms::quantizeFpHb(scratch->tok, qt, scan32, 1024, 2, scratch->qc, scratch->dq, &eob);
        if (eob > 0) hasCoeff = true;
        std::memcpy(scratch->rec, predY, 4096 * sizeof(std::uint16_t));
        if (eob > 0) {
            std::memset(scratch->dqFull, 0, sizeof(scratch->dqFull));
            for (int r = 0; r < 32; ++r)
                for (int cc = 0; cc < 32; ++cc) scratch->dqFull[r * 64 + cc] = scratch->dq[r * 32 + cc];
            transforms::invTxfm2dAddHb64x64(scratch->dqFull, scratch->rec, 64, scratch->rec, 64,
                                            transforms::TxType::DCT_DCT, bd);
        }
        for (int r = 0; r < 64; ++r) {
            for (int cc = 0; cc < 64; ++cc) {
                const int d = static_cast<int>(scratch->rec[r * 64 + cc]) -
                              static_cast<int>(in.srcY[(std::size_t)r * in.srcStrideY + cc]);
                reconSse += static_cast<std::uint64_t>(d * d);
            }
        }
        l16_rdo::TxbCoeffBufs bufs{reinterpret_cast<const std::uint8_t*>(scratch->qc), nullptr, nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = eob;
        tin.cbEob = 0;
        tin.crEob = 0;
        tin.txSize = static_cast<std::int32_t>(entropy::TX_64X64);
        tin.txSizeUv = 0;
        tin.txType = 0;
        tin.txTypeUv = 0;
        tin.componentType = l16_rdo::kComponentLuma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        coeffBits += tout.y;
    } else {
        // ---- luma, TX depth 1: four TX_32X32 TUs in txOrg raster order:
        // TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32), log_scale 1. ----
        // P3-6f: with in.txtSearch each TU evaluates DCT_DCT and IDTX under
        // the ENC_MR level-3 TXT controls (tx-type symbol rate gate 250, 15%
        // inter SATD early exit, non-DCT eob 0 rejected, strict RDCOST); the
        // distortion is the HBD reconstruction SSE and the lambda is the HBD
        // re-rank's fullLambdaHbd.
        for (int ty = 0; ty < 64; ty += 32) {
            for (int tx = 0; tx < 64; tx += 32) {
                const int ti = (ty / 32) * 2 + (tx / 32);
                for (int r = 0; r < 32; ++r)
                    for (int cc = 0; cc < 32; ++cc)
                        scratch->res[r * 32 + cc] = static_cast<std::int16_t>(
                            static_cast<int>(in.srcY[(std::size_t)(ty + r) * in.srcStrideY + tx + cc]) -
                            static_cast<int>(predY[(ty + r) * 64 + tx + cc]));
                auto evalTu = [&](transforms::TxType tt, TuEval8* ev) {
                    transforms::TxfmParamHb tp{};
                    tp.txType = tt;
                    tp.txSize = transforms::TxSize::TX_32X32;
                    tp.lossless = 0;
                    tp.bd = bd;
                    tp.isHbd = 1;
                    tp.eob = 0;
                    std::memset(scratch->coeff, 0, 1024 * sizeof(std::int32_t));
                    transforms::highbdFwdTxfmHb(scratch->res, scratch->coeff, 32, tp);
                    ev->satd = l16_rdo::satd(scratch->coeff, 1024);
                    std::memset(scratch->qc, 0, sizeof(scratch->qc));
                    std::memset(scratch->dq, 0, sizeof(scratch->dq));
                    std::uint16_t teob = 0;
                    transforms::quantizeFpHb(scratch->coeff, qt, scan32, 1024, 1, scratch->qc,
                                             scratch->dq, &teob);
                    ev->eob = teob;
                    ev->sse = 0;
                    if (teob > 0) {
                        for (int r = 0; r < 32; ++r)
                            for (int cc = 0; cc < 32; ++cc)
                                scratch->rec[r * 32 + cc] = predY[(ty + r) * 64 + tx + cc];
                        transforms::invTxfm2dAddHb32x32(scratch->dq, scratch->rec, 32,
                                                        scratch->rec, 32, tt, bd);
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(scratch->rec[r * 32 + cc]) -
                                              static_cast<int>(
                                                  in.srcY[(std::size_t)(ty + r) * in.srcStrideY +
                                                          tx + cc]);
                                ev->sse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    } else {
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(predY[(ty + r) * 64 + tx + cc]) -
                                              static_cast<int>(
                                                  in.srcY[(std::size_t)(ty + r) * in.srcStrideY +
                                                          tx + cc]);
                                ev->sse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    }
                    std::memset(scratch->levelsBuf, 0, sizeof(scratch->levelsBuf));
                    std::memset(scratch->coeffContexts, 0, sizeof(scratch->coeffContexts));
                    l16_rdo::TxbCoeffBufs bufs{
                        reinterpret_cast<const std::uint8_t*>(scratch->qc), nullptr, nullptr};
                    l16_rdo::TxbEstimateIn tin{};
                    tin.ctx = &tc;
                    tin.bufs = &bufs;
                    tin.yOrigin = 0;
                    tin.cbOrigin = 0;
                    tin.yEob = teob;
                    tin.cbEob = 0;
                    tin.crEob = 0;
                    tin.txSize = static_cast<std::int32_t>(entropy::TX_32X32);
                    tin.txSizeUv = 0;
                    tin.txType = static_cast<std::int32_t>(tt);
                    tin.txTypeUv = 0;
                    tin.componentType = l16_rdo::kComponentLuma;
                    l16_rdo::TxbEstimateOut tout{};
                    l16_rdo::txbEstimateCoeffBits(tin, &tout);
                    ev->coeffBits = tout.y;
                    ev->txTypeBits =
                        (tt == transforms::TxType::DCT_DCT)
                            ? 0
                            : static_cast<std::uint64_t>(l16_rdo::transformTypeRateEstimation(
                                  &me, 0, nullptr, true,
                                  static_cast<std::int32_t>(entropy::TX_32X32),
                                  static_cast<std::int32_t>(tt), true, c.mode, 5));
                };
                TuEval8 dct{};
                evalTu(transforms::TxType::DCT_DCT, &dct);
                TuEval8 best = dct;
                std::uint8_t bestType = 0;
                if (in.txtSearch) {
                    const std::uint64_t dctCost = static_cast<std::uint64_t>(
                        RDCOST((std::int64_t)in.fullLambdaHbd, (std::int64_t)dct.coeffBits,
                               (std::int64_t)dct.sse));
                    const std::int32_t idtxRate = l16_rdo::transformTypeRateEstimation(
                        &me, 0, nullptr, true, static_cast<std::int32_t>(entropy::TX_32X32),
                        9 /* IDTX */, true, c.mode, 5);
                    const bool tryIdtx =
                        static_cast<std::uint64_t>(RDCOST((std::int64_t)in.fullLambdaHbd,
                                                          (std::int64_t)idtxRate, 0)) *
                            1000u <=
                        dctCost * 250u;
                    if (tryIdtx) {
                        TuEval8 idtx{};
                        evalTu(transforms::TxType::IDTX, &idtx);
                        if (idtx.eob > 0) {
                            const int bestSatd = dct.satd;
                            const bool satdExit = (idtx.satd - bestSatd) * 100 > bestSatd * 15;
                            if (!satdExit) {
                                const std::uint64_t idtxCost = static_cast<std::uint64_t>(
                                    RDCOST((std::int64_t)in.fullLambdaHbd,
                                           (std::int64_t)(idtx.coeffBits + idtx.txTypeBits),
                                           (std::int64_t)idtx.sse));
                                if (idtxCost < dctCost) {
                                    best = idtx;
                                    bestType = 9;
                                }
                            }
                        }
                    }
                }
                if (best.eob > 0) hasCoeff = true;
                reconSse += best.sse;
                coeffBits += best.coeffBits;
                txTypeBits += best.txTypeBits;
                txTypesOut[ti] = bestType;
            }
        }
    }
    // ---- chroma ----
    // The HBD 4:4:4/4:2:2/4:2:0 inter leaf codes TX_32X32 chroma TUs: four per
    // 64x64 4:4:4 plane, two per 32x64 4:2:2 plane, one per 32x32 4:2:0 plane.
    // Each TU is transformed, quantized, inverse-reconstructed and
    // coefficient-rate-estimated on its real 32x32 block. P3-6f: the inter
    // chroma transform type follows the luma transform type at the chroma TU's
    // origin (av1_get_tx_type: the luma TU at (tx << ss_x, ty << ss_y)); with
    // TXT off / depth 0 every type is DCT_DCT (the 4:2:0 single TU maps to
    // luma TU0).
    if (!in.monochrome) {
        const int cw = in.chroma444 ? 64 : 32;
        const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
        const int ssx = in.chroma444 ? 0 : 1;
        const int ssy = (in.chroma444 || in.chroma422) ? 0 : 1;
        for (int plane = 0; plane < 2; ++plane) {
            const std::uint16_t* csrc = plane ? in.srcV : in.srcU;
            const std::uint32_t cstride = plane ? in.srcStrideV : in.srcStrideU;
            const std::uint16_t* cpred = plane ? predV : predU;
            for (int ty = 0; ty < ch; ty += 32) {
                for (int tx = 0; tx < cw; tx += 32) {
                    const int lx = tx << ssx;
                    const int ly = ty << ssy;
                    const int lumaTi = (ly / 32) * 2 + (lx / 32);
                    const transforms::TxType uvType =
                        static_cast<transforms::TxType>(txTypesOut[lumaTi]);
                    for (int r = 0; r < 32; ++r) {
                        for (int cc = 0; cc < 32; ++cc) {
                            scratch->res[r * 32 + cc] = static_cast<std::int16_t>(
                                static_cast<int>(csrc[(std::size_t)(ty + r) * cstride + tx + cc]) -
                                static_cast<int>(cpred[(ty + r) * cw + tx + cc]));
                        }
                    }
                    transforms::TxfmParamHb ctp{};
                    ctp.txType = uvType;
                    ctp.txSize = transforms::TxSize::TX_32X32;
                    ctp.lossless = 0;
                    ctp.bd = bd;
                    ctp.isHbd = 1;
                    ctp.eob = 0;
                    std::memset(scratch->coeff, 0, 1024 * sizeof(std::int32_t));
                    transforms::highbdFwdTxfmHb(scratch->res, scratch->coeff, 32, ctp);
                    std::memset(scratch->qc, 0, sizeof(scratch->qc));
                    std::memset(scratch->dq, 0, sizeof(scratch->dq));
                    std::uint16_t ceob = 0;
                    transforms::quantizeFpHb(scratch->coeff, qt, scan32, 1024, 1, scratch->qc,
                                             scratch->dq, &ceob);
                    if (ceob > 0) hasCoeff = true;
                    if (ceob > 0) {
                        for (int r = 0; r < 32; ++r)
                            for (int cc = 0; cc < 32; ++cc)
                                scratch->rec[r * 32 + cc] = cpred[(ty + r) * cw + tx + cc];
                        transforms::invTxfm2dAddHb32x32(scratch->dq, scratch->rec, 32, scratch->rec,
                                                        32, uvType, bd);
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(scratch->rec[r * 32 + cc]) -
                                              static_cast<int>(
                                                  csrc[(std::size_t)(ty + r) * cstride + tx + cc]);
                                reconSse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    } else {
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(cpred[(ty + r) * cw + tx + cc]) -
                                              static_cast<int>(
                                                  csrc[(std::size_t)(ty + r) * cstride + tx + cc]);
                                reconSse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    }
                    l16_rdo::TxbCoeffBufs bufs{
                        nullptr,
                        plane == 0 ? reinterpret_cast<const std::uint8_t*>(scratch->qc) : nullptr,
                        plane == 1 ? reinterpret_cast<const std::uint8_t*>(scratch->qc) : nullptr};
                    l16_rdo::TxbEstimateIn tin{};
                    tin.ctx = &tc;
                    tin.bufs = &bufs;
                    tin.yOrigin = 0;
                    tin.cbOrigin = 0;
                    tin.yEob = 0;
                    tin.cbEob = plane == 0 ? ceob : 0;
                    tin.crEob = plane == 1 ? ceob : 0;
                    tin.txSize = static_cast<std::int32_t>(entropy::TX_32X32);
                    tin.txSizeUv = static_cast<std::int32_t>(entropy::TX_32X32);
                    tin.txType = 0;
                    tin.txTypeUv = static_cast<std::int32_t>(uvType);
                    tin.componentType =
                        plane == 0 ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
                    l16_rdo::TxbEstimateOut tout{};
                    l16_rdo::txbEstimateCoeffBits(tin, &tout);
                    coeffBits += plane == 0 ? tout.cb : tout.cr;
                }
            }
        }
    }
    *blockHasCoeffOut = hasCoeff;
    *reconSseOut = reconSse;
    *coeffBitsOut = coeffBits;
    *txTypeBitsOut = txTypeBits;
    return true;
}

// Steering item 3: the 8-bit real-plane re-rank helpers. The prediction
// carrier mirrors evaluateHbdCandidate with byte samples: 64x64 luma and the
// real chroma geometry (64x64 4:4:4, 32x64 4:2:2), prediction through the
// wall with the real subsampling and block-local byte planes at strides 64/cw.
bool evaluateCandidate8(const InterDecisionCand& c, const InterRerankInput& in,
                        std::uint8_t* predY, std::uint8_t* predU, std::uint8_t* predV,
                        std::uint64_t* sseOut) {
    const int cw = in.chroma444 ? 64 : 32;
    const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
    cl::ClEdCtx ed{};
    ed.bsize = entropy::BLOCK_64X64;
    ed.bwidth = 64;
    ed.bheight = 64;
    ed.bwidth_uv = static_cast<std::uint16_t>(cw);
    ed.bheight_uv = static_cast<std::uint16_t>(ch);
    ed.sq_size = 64;
    ed.blk_org_x = 0;
    ed.blk_org_y = 0;
    cl::ClBlk blk{};
    blk.block_mi.mode = (l16_rdo::PredictionMode)c.mode;
    blk.block_mi.mv[0][0] = (std::int32_t)(std::int16_t)(c.mv[0] & 0xFFFF);
    blk.block_mi.mv[0][1] = (std::int32_t)(std::int16_t)((c.mv[0] >> 16) & 0xFFFF);
    blk.block_mi.mv[1][0] = (std::int32_t)(std::int16_t)(c.mv[1] & 0xFFFF);
    blk.block_mi.mv[1][1] = (std::int32_t)(std::int16_t)((c.mv[1] >> 16) & 0xFFFF);
    blk.block_mi.ref_frame[0] = (std::uint8_t)c.refFrame[0];
    blk.block_mi.ref_frame[1] = (std::uint8_t)c.refFrame[1];
    blk.block_mi.interp_filters = (std::uint32_t)c.interpFilters;
    blk.block_mi.motion_mode = (std::uint8_t)c.motionMode;
    blk.numProjRef = c.numProjRef;
    blk.block_mi.skip = 0;
    blk.block_mi.tx_depth = 0;

    if (in.gmBorder > 0) {
        // P4-12s: ROTZOOM leaf - only the GLOBALMV single-reference candidate
        // is eligible; its prediction is the windowed warp on the real 8-bit
        // planes at the real chroma subsampling.
        if (c.mode != 15 /* GLOBALMV */ || c.refFrame[0] != 1 /* LAST */ || c.refFrame[1] > 0)
            return false;
        if (!predictGmWarpWindowQ8Raw(in.refY, in.refStrideY, in.refU, in.refStrideU, in.refV,
                                      in.refStrideV, in.gmBorder, in.gmWmtype, in.gmWmmat,
                                      in.chroma444, in.chroma422, predY, 64u, predU,
                                      static_cast<std::uint32_t>(cw), predV,
                                      static_cast<std::uint32_t>(cw)))
            return false;
    } else {
    cl::InterPredictionArgs ia{};
    ia.blk = &blk;
    ia.bsize = entropy::BLOCK_64X64;
    ia.shape = 0;
    ia.blk_org_x = 0;
    ia.blk_org_y = 0;
    ia.component_mask = cl::kPictureBufferDescFullMask;
    ia.encoder_bit_depth = 8;
    ia.is_16bit = 0;
    ia.ref_pic_l0 = in.refY;
    ia.ref_l0_stride = in.refStrideY;
    ia.ref_pic_l1 = nullptr;
    ia.ref_l1_stride = 0;
    ia.ref_pic_u = in.refU;
    ia.ref_u_stride = in.refStrideU;
    ia.ref_pic_v = in.refV;
    ia.ref_v_stride = in.refStrideV;
    ia.ref_pic_u1 = nullptr;
    ia.ref_u1_stride = 0;
    ia.ref_pic_v1 = nullptr;
    ia.ref_v1_stride = 0;
    ia.frame_width = 64;
    ia.frame_height = 64;
    ia.super_block_size = 64;
    ia.mb_to_left_edge = 0;
    ia.mb_to_right_edge = 0;
    ia.mb_to_top_edge = 0;
    ia.mb_to_bottom_edge = 0;
    ia.subsampling_x = static_cast<std::uint8_t>(in.chroma444 ? 0 : 1);
    ia.subsampling_y = static_cast<std::uint8_t>((in.chroma444 || in.chroma422) ? 0 : 1);
    in.interPredictionFn(ed, ia, nullptr, nullptr, nullptr, predY, 64, predU,
                         static_cast<std::uint32_t>(cw), predV,
                         static_cast<std::uint32_t>(cw));
    }

    std::uint64_t sse = 0;
    for (int r = 0; r < 64; ++r) {
        for (int cc = 0; cc < 64; ++cc) {
            const int d = (int)predY[r * 64 + cc] -
                          (int)in.srcY[(std::size_t)r * in.srcStrideY + cc];
            sse += (std::uint64_t)(d * d);
        }
    }
    for (int r = 0; r < ch; ++r) {
        for (int cc = 0; cc < cw; ++cc) {
            int d = (int)predU[r * cw + cc] -
                    (int)in.srcU[(std::size_t)r * in.srcStrideU + cc];
            sse += (std::uint64_t)(d * d);
            d = (int)predV[r * cw + cc] -
                (int)in.srcV[(std::size_t)r * in.srcStrideV + cc];
            sse += (std::uint64_t)(d * d);
        }
    }
    *sseOut = sse;
    return true;
}

// Heap scratch for the 8-bit re-rank (the prediction planes plus the
// fixed-emission 8-bit lossy chain buffers); kept off the stack for the same
// reason as HbdRerankScratch.
struct RerankScratch8 {
    std::uint8_t predY[64 * 64];
    std::uint8_t predU[64 * 64];
    std::uint8_t predV[64 * 64];
    std::int16_t scan32[1024];
    std::int16_t res[4096];
    std::int32_t coeff[4096];
    std::int32_t tok[1024];
    std::int32_t qc[1024];
    std::int32_t dq[1024];
    std::int32_t dqFull[4096];
    std::uint8_t rec[4096];
    std::uint8_t levelsBuf[(64 + 4) * (64 + 4) + 16];
    std::int8_t coeffContexts[l16_rdo::kMaxTxSquare];
};

// Lossy 8-bit scoring on the real fixed-emission chain of the 4:4:4/4:2:2 inter
// leaf: TX_64X64 luma DCT_DCT at depth 0 (compacted to the 32x32 token domain)
// or four TX_32X32 luma TUs at depth 1, and TX_32X32 chroma TUs (four per
// 64x64 4:4:4 plane, two per 32x64 4:2:2 plane), quantizeFp64x64Token /
// quantizeFp32x32 with the 8-bit quant tables, inverse transform on the
// prediction, and the txbEstimateCoeffBits coefficient-bit estimate over the
// default inter rate tables. P3-6e: with in.txtSearch the depth-1 luma TUs
// also evaluate IDTX (TXT) and the chroma TUs use the type of the luma TU at
// their origin.
bool evaluateLossy8(const InterDecisionCand& c, const InterRerankInput& in,
                    const std::uint8_t* predY, const std::uint8_t* predU,
                    const std::uint8_t* predV, const transforms::QuantTables& qt,
                    const std::int16_t* scan32,
                    const l16_rdo::MdRateEstimationContext& me,
                    RerankScratch8* scratch, int txDepth, std::uint64_t* reconSseOut,
                    std::uint64_t* coeffBitsOut, bool* blockHasCoeffOut,
                    std::uint64_t* txTypeBitsOut, std::uint8_t txTypesOut[4]) {
    bool hasCoeff = false;
    std::uint64_t txTypeBits = 0;
    for (int ti = 0; ti < 4; ++ti) txTypesOut[ti] = 0;
    l16_rdo::TxbEstimateCtx tc{};
    tc.me = &me;
    tc.mdsSubresStep = 0;
    tc.mdsFastCoeffEstLevel = 1;
    tc.levelsBuf = scratch->levelsBuf;
    tc.coeffContexts = scratch->coeffContexts;
    tc.lumaMode = c.mode;
    tc.filterIntraMode = 5;
    tc.isInter = true;
    tc.reducedTxSet = true;
    tc.lumaTxbSkipCtx = 0;
    tc.cbTxbSkipCtx = 0;
    tc.crTxbSkipCtx = 0;
    tc.lumaDcSignCtx = 0;
    tc.cbDcSignCtx = 0;
    tc.crDcSignCtx = 0;
    tc.allowUpdateCdf = 0;
    tc.fc = nullptr;
    tc.fcSyntax = nullptr;
    std::uint64_t reconSse = 0;
    std::uint64_t coeffBits = 0;
    if (txDepth == 0) {
    // ---- luma, TX depth 0: one TX_64X64 DCT_DCT (compacted 32x32 token domain) ----
    for (int r = 0; r < 64; ++r) {
        for (int cc = 0; cc < 64; ++cc) {
            scratch->res[r * 64 + cc] = static_cast<std::int16_t>(
                static_cast<int>(in.srcY[(std::size_t)r * in.srcStrideY + cc]) -
                static_cast<int>(predY[r * 64 + cc]));
        }
    }
    std::int32_t cb[4096];
    std::memset(cb, 0, sizeof(cb));
    transforms::fwdTxfm2d64x64(scratch->res, cb, 64, transforms::TxType::DCT_DCT);
    std::memset(scratch->tok, 0, sizeof(scratch->tok));
    for (int r = 0; r < 32; ++r)
        for (int cc = 0; cc < 32; ++cc) scratch->tok[r * 32 + cc] = cb[r * 64 + cc];
    std::memset(scratch->qc, 0, sizeof(scratch->qc));
    std::memset(scratch->dq, 0, sizeof(scratch->dq));
    std::uint16_t eob = 0;
    transforms::quantizeFp64x64Token(scratch->tok, qt, scan32, scratch->qc, scratch->dq, &eob);
    if (eob > 0) hasCoeff = true;
    std::memcpy(scratch->rec, predY, 4096);
    if (eob > 0) {
        std::memset(scratch->dqFull, 0, sizeof(scratch->dqFull));
        for (int r = 0; r < 32; ++r)
            for (int cc = 0; cc < 32; ++cc) scratch->dqFull[r * 64 + cc] = scratch->dq[r * 32 + cc];
        transforms::invTxfm2dAdd64x64(scratch->dqFull, scratch->rec, 64,
                                      transforms::TxType::DCT_DCT);
    }
    for (int r = 0; r < 64; ++r) {
        for (int cc = 0; cc < 64; ++cc) {
            const int d = static_cast<int>(scratch->rec[r * 64 + cc]) -
                          static_cast<int>(in.srcY[(std::size_t)r * in.srcStrideY + cc]);
            reconSse += static_cast<std::uint64_t>(d * d);
        }
    }
    {
        l16_rdo::TxbCoeffBufs bufs{reinterpret_cast<const std::uint8_t*>(scratch->qc), nullptr,
                                   nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = eob;
        tin.cbEob = 0;
        tin.crEob = 0;
        tin.txSize = static_cast<std::int32_t>(entropy::TX_64X64);
        tin.txSizeUv = 0;
        tin.txType = 0;
        tin.txTypeUv = 0;
        tin.componentType = l16_rdo::kComponentLuma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        coeffBits += tout.y;
    }
    } else {
        // ---- luma, TX depth 1: four TX_32X32 TUs in txOrg raster order:
        // TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32). ----
        // P3-6e: with in.txtSearch each TU evaluates DCT_DCT and IDTX under
        // the ENC_MR level-3 TXT controls: the tx-type symbol rate gate
        // (RDCOST(lambda, tx_type_rate, 0) * 1000 must not exceed 250x the
        // DCT_DCT TU cost), the 15% inter SATD early exit
        // ((satd - best_satd) * 100 > best_satd * 15) and the RDCOST
        // comparison. A non-DCT type with eob 0 is not acceptable. The chosen
        // type and its numbers are accumulated per TU; the caller adds
        // txTypeBits to the 8-bit rate.
        for (int ty = 0; ty < 64; ty += 32) {
            for (int tx = 0; tx < 64; tx += 32) {
                const int ti = (ty / 32) * 2 + (tx / 32);
                for (int r = 0; r < 32; ++r)
                    for (int cc = 0; cc < 32; ++cc)
                        scratch->res[r * 32 + cc] = static_cast<std::int16_t>(
                            static_cast<int>(
                                in.srcY[(std::size_t)(ty + r) * in.srcStrideY + tx + cc]) -
                            static_cast<int>(predY[(ty + r) * 64 + tx + cc]));
                // Evaluate one transform type on this TU: forward transform,
                // quantize, inverse reconstruction SSE, coefficient-bit
                // estimate and (non-DCT) tx-type symbol rate.
                auto evalTu = [&](transforms::TxType tt, TuEval8* ev) {
                    std::memset(scratch->coeff, 0, 1024 * sizeof(std::int32_t));
                    transforms::fwdTxfm2d32x32(scratch->res, scratch->coeff, 32, tt);
                    ev->satd = l16_rdo::satd(scratch->coeff, 1024);
                    std::memset(scratch->qc, 0, sizeof(scratch->qc));
                    std::memset(scratch->dq, 0, sizeof(scratch->dq));
                    std::uint16_t teob = 0;
                    transforms::quantizeFp32x32(scratch->coeff, qt, scan32, scratch->qc,
                                                scratch->dq, &teob);
                    ev->eob = teob;
                    ev->sse = 0;
                    if (teob > 0) {
                        for (int r = 0; r < 32; ++r)
                            for (int cc = 0; cc < 32; ++cc)
                                scratch->rec[r * 32 + cc] = predY[(ty + r) * 64 + tx + cc];
                        transforms::invTxfm2dAdd32x32(scratch->dq, scratch->rec, 32, tt);
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(scratch->rec[r * 32 + cc]) -
                                              static_cast<int>(
                                                  in.srcY[(std::size_t)(ty + r) * in.srcStrideY +
                                                          tx + cc]);
                                ev->sse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    } else {
                        for (int r = 0; r < 32; ++r) {
                            for (int cc = 0; cc < 32; ++cc) {
                                const int d = static_cast<int>(predY[(ty + r) * 64 + tx + cc]) -
                                              static_cast<int>(
                                                  in.srcY[(std::size_t)(ty + r) * in.srcStrideY +
                                                          tx + cc]);
                                ev->sse += static_cast<std::uint64_t>(d * d);
                            }
                        }
                    }
                    std::memset(scratch->levelsBuf, 0, sizeof(scratch->levelsBuf));
                    std::memset(scratch->coeffContexts, 0, sizeof(scratch->coeffContexts));
                    l16_rdo::TxbCoeffBufs bufs{
                        reinterpret_cast<const std::uint8_t*>(scratch->qc), nullptr, nullptr};
                    l16_rdo::TxbEstimateIn tin{};
                    tin.ctx = &tc;
                    tin.bufs = &bufs;
                    tin.yOrigin = 0;
                    tin.cbOrigin = 0;
                    tin.yEob = teob;
                    tin.cbEob = 0;
                    tin.crEob = 0;
                    tin.txSize = static_cast<std::int32_t>(entropy::TX_32X32);
                    tin.txSizeUv = 0;
                    tin.txType = static_cast<std::int32_t>(tt);
                    tin.txTypeUv = 0;
                    tin.componentType = l16_rdo::kComponentLuma;
                    l16_rdo::TxbEstimateOut tout{};
                    l16_rdo::txbEstimateCoeffBits(tin, &tout);
                    ev->coeffBits = tout.y;
                    ev->txTypeBits =
                        (tt == transforms::TxType::DCT_DCT)
                            ? 0
                            : static_cast<std::uint64_t>(l16_rdo::transformTypeRateEstimation(
                                  &me, 0, nullptr, true,
                                  static_cast<std::int32_t>(entropy::TX_32X32),
                                  static_cast<std::int32_t>(tt), true, c.mode, 5));
                };
                TuEval8 dct{};
                evalTu(transforms::TxType::DCT_DCT, &dct);
                TuEval8 best = dct;
                std::uint8_t bestType = 0;
                if (in.txtSearch) {
                    const std::uint64_t dctCost = static_cast<std::uint64_t>(
                        RDCOST((std::int64_t)in.fullLambda, (std::int64_t)dct.coeffBits,
                               (std::int64_t)dct.sse));
                    const std::int32_t idtxRate = l16_rdo::transformTypeRateEstimation(
                        &me, 0, nullptr, true, static_cast<std::int32_t>(entropy::TX_32X32),
                        9 /* IDTX */, true, c.mode, 5);
                    const bool tryIdtx =
                        static_cast<std::uint64_t>(RDCOST((std::int64_t)in.fullLambda,
                                                          (std::int64_t)idtxRate, 0)) *
                            1000u <=
                        dctCost * 250u;
                    if (tryIdtx) {
                        TuEval8 idtx{};
                        evalTu(transforms::TxType::IDTX, &idtx);
                        if (idtx.eob > 0) {
                            const int bestSatd = dct.satd;
                            const bool satdExit = (idtx.satd - bestSatd) * 100 > bestSatd * 15;
                            if (!satdExit) {
                                const std::uint64_t idtxCost = static_cast<std::uint64_t>(
                                    RDCOST((std::int64_t)in.fullLambda,
                                           (std::int64_t)(idtx.coeffBits + idtx.txTypeBits),
                                           (std::int64_t)idtx.sse));
                                if (idtxCost < dctCost) {
                                    best = idtx;
                                    bestType = 9;
                                }
                            }
                        }
                    }
                }
                if (best.eob > 0) hasCoeff = true;
                reconSse += best.sse;
                coeffBits += best.coeffBits;
                txTypeBits += best.txTypeBits;
                txTypesOut[ti] = bestType;
            }
        }
    }
    // ---- chroma: TX_32X32 TUs on the real geometry. P3-6e: the inter chroma
    // transform type follows the luma transform type at the chroma TU's
    // origin (av1_get_tx_type: luma tx_type_map at the subsampled origin):
    // 4:4:4 chroma TUs (0,0),(32,0),(0,32),(32,32) map to luma TU0..TU3 1:1;
    // 4:2:2 chroma TU0 (0,0) maps to luma TU0 and chroma TU1 (0,32) maps to
    // luma TU2 (0,32). Depth 0 / TXT off leaves every type DCT_DCT. ----
    const int cw = in.chroma444 ? 64 : 32;
    const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
    const int ssx = in.chroma444 ? 0 : 1;
    const int ssy = (in.chroma444 || in.chroma422) ? 0 : 1;
    for (int plane = 0; plane < 2; ++plane) {
        const std::uint8_t* csrc = plane ? in.srcV : in.srcU;
        const std::uint32_t cstride = plane ? in.srcStrideV : in.srcStrideU;
        const std::uint8_t* cpred = plane ? predV : predU;
        for (int ty = 0; ty < ch; ty += 32) {
            for (int tx = 0; tx < cw; tx += 32) {
                const int lx = tx << ssx;
                const int ly = ty << ssy;
                const int lumaTi = (ly / 32) * 2 + (lx / 32);
                const transforms::TxType uvType =
                    static_cast<transforms::TxType>(txTypesOut[lumaTi]);
                for (int r = 0; r < 32; ++r) {
                    for (int cc = 0; cc < 32; ++cc) {
                        scratch->res[r * 32 + cc] = static_cast<std::int16_t>(
                            static_cast<int>(csrc[(std::size_t)(ty + r) * cstride + tx + cc]) -
                            static_cast<int>(cpred[(ty + r) * cw + tx + cc]));
                    }
                }
                std::int32_t cCb[1024];
                std::memset(cCb, 0, sizeof(cCb));
                transforms::fwdTxfm2d32x32(scratch->res, cCb, 32, uvType);
                std::memset(scratch->qc, 0, sizeof(scratch->qc));
                std::memset(scratch->dq, 0, sizeof(scratch->dq));
                std::uint16_t ceob = 0;
                transforms::quantizeFp32x32(cCb, qt, scan32, scratch->qc, scratch->dq, &ceob);
                if (ceob > 0) hasCoeff = true;
                if (ceob > 0) {
                    for (int r = 0; r < 32; ++r)
                        for (int cc = 0; cc < 32; ++cc)
                            scratch->rec[r * 32 + cc] = cpred[(ty + r) * cw + tx + cc];
                    transforms::invTxfm2dAdd32x32(scratch->dq, scratch->rec, 32, uvType);
                    for (int r = 0; r < 32; ++r) {
                        for (int cc = 0; cc < 32; ++cc) {
                            const int d = static_cast<int>(scratch->rec[r * 32 + cc]) -
                                          static_cast<int>(
                                              csrc[(std::size_t)(ty + r) * cstride + tx + cc]);
                            reconSse += static_cast<std::uint64_t>(d * d);
                        }
                    }
                } else {
                    for (int r = 0; r < 32; ++r) {
                        for (int cc = 0; cc < 32; ++cc) {
                            const int d = static_cast<int>(cpred[(ty + r) * cw + tx + cc]) -
                                          static_cast<int>(
                                              csrc[(std::size_t)(ty + r) * cstride + tx + cc]);
                            reconSse += static_cast<std::uint64_t>(d * d);
                        }
                    }
                }
                l16_rdo::TxbCoeffBufs bufs{
                    nullptr,
                    plane == 0 ? reinterpret_cast<const std::uint8_t*>(scratch->qc) : nullptr,
                    plane == 1 ? reinterpret_cast<const std::uint8_t*>(scratch->qc) : nullptr};
                l16_rdo::TxbEstimateIn tin{};
                tin.ctx = &tc;
                tin.bufs = &bufs;
                tin.yOrigin = 0;
                tin.cbOrigin = 0;
                tin.yEob = 0;
                tin.cbEob = plane == 0 ? ceob : 0;
                tin.crEob = plane == 1 ? ceob : 0;
                tin.txSize = static_cast<std::int32_t>(entropy::TX_32X32);
                tin.txSizeUv = static_cast<std::int32_t>(entropy::TX_32X32);
                tin.txType = 0;
                tin.txTypeUv = static_cast<std::int32_t>(uvType);
                tin.componentType =
                    plane == 0 ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
                l16_rdo::TxbEstimateOut tout{};
                l16_rdo::txbEstimateCoeffBits(tin, &tout);
                coeffBits += plane == 0 ? tout.cb : tout.cr;
            }
        }
    }
    *blockHasCoeffOut = hasCoeff;
    *reconSseOut = reconSse;
    *coeffBitsOut = coeffBits;
    *txTypeBitsOut = txTypeBits;
    return true;
}

// Steering item 3: lossless qindex == 0 candidate scoring. Lossless recon is
// exact, so the candidate distortion is 0 and the cost is purely rate-based.
// The lossless inter TU emitter codes 4x4 WHT levels (fwht4x4, reference
// transpose, /4) per TU; estimate each real-plane TU's coefficient bits with
// txbEstimateCoeffBits over the default inter rate tables at qindex 0 for
// TX_4X4 (the same estimator the lossy re-rank uses for DCT TUs).
bool losslessTuBits(const std::int16_t res[16], const std::int16_t* scan4,
                    std::int32_t levels[16], l16_rdo::TxbEstimateCtx* tc,
                    std::uint8_t* levelsBuf, int levelsBufBytes, std::int8_t* coeffContexts,
                    int plane, std::uint64_t* bitsOut, bool* blockHasCoeffOut) {
    std::int32_t fwd[16];
    transforms::fwdFwht4x4(res, fwd, 4);
    std::int32_t buf[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) buf[(j << 2) + i] = fwd[(i << 2) + j];
    for (int k = 0; k < 16; ++k) levels[k] = buf[k] / 4;
    int eob = 0;
    for (int k = 0; k < 16; ++k)
        if (levels[scan4[k]] != 0) eob = k + 1;
    if (eob > 0) *blockHasCoeffOut = true;
    std::memset(levelsBuf, 0, static_cast<std::size_t>(levelsBufBytes));
    std::memset(coeffContexts, 0, static_cast<std::size_t>(l16_rdo::kMaxTxSquare));
    l16_rdo::TxbCoeffBufs bufs{
        plane == 0 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr,
        plane == 1 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr,
        plane == 2 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr};
    l16_rdo::TxbEstimateIn tin{};
    tin.ctx = tc;
    tin.bufs = &bufs;
    tin.yOrigin = 0;
    tin.cbOrigin = 0;
    tin.yEob = plane == 0 ? static_cast<std::uint32_t>(eob) : 0;
    tin.cbEob = plane == 1 ? static_cast<std::uint32_t>(eob) : 0;
    tin.crEob = plane == 2 ? static_cast<std::uint32_t>(eob) : 0;
    tin.txSize = static_cast<std::int32_t>(entropy::TX_4X4);
    tin.txSizeUv = static_cast<std::int32_t>(entropy::TX_4X4);
    tin.txType = 0;
    tin.txTypeUv = 0;
    tin.componentType = plane == 0 ? l16_rdo::kComponentLuma
                                   : (plane == 1 ? l16_rdo::kComponentChromaCb
                                                 : l16_rdo::kComponentChromaCr);
    l16_rdo::TxbEstimateOut tout{};
    l16_rdo::txbEstimateCoeffBits(tin, &tout);
    *bitsOut = plane == 0 ? tout.y : (plane == 1 ? tout.cb : tout.cr);
    return true;
}

void initLosslessTxbCtx(l16_rdo::TxbEstimateCtx* tc, const l16_rdo::MdRateEstimationContext& me,
                        int mode, std::uint8_t* levelsBuf, std::int8_t* coeffContexts) {
    *tc = l16_rdo::TxbEstimateCtx{};
    tc->me = &me;
    tc->mdsSubresStep = 0;
    tc->mdsFastCoeffEstLevel = 1;
    tc->levelsBuf = levelsBuf;
    tc->coeffContexts = coeffContexts;
    tc->lumaMode = mode;
    tc->filterIntraMode = 5;
    tc->isInter = true;
    tc->reducedTxSet = true;
    tc->lumaTxbSkipCtx = 0;
    tc->cbTxbSkipCtx = 0;
    tc->crTxbSkipCtx = 0;
    tc->lumaDcSignCtx = 0;
    tc->cbDcSignCtx = 0;
    tc->crDcSignCtx = 0;
    tc->allowUpdateCdf = 0;
    tc->fc = nullptr;
    tc->fcSyntax = nullptr;
}

// Real-plane lossless coefficient bits for one 8-bit candidate: every 4x4 TU
// of luma and both real chroma planes, at the real chroma geometry.
bool estimateLosslessBits8(const InterDecisionCand& c, const InterRerankInput& in,
                           const std::uint8_t* predY, const std::uint8_t* predU,
                           const std::uint8_t* predV,
                           const l16_rdo::MdRateEstimationContext& me,
                           RerankScratch8* scratch, std::uint64_t* bitsOut,
                           bool* blockHasCoeffOut) {
    const int cw = in.chroma444 ? 64 : 32;
    const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
    std::int16_t scan4[16];
    transforms::defaultScan4x4(scan4);
    l16_rdo::TxbEstimateCtx tc{};
    initLosslessTxbCtx(&tc, me, c.mode, scratch->levelsBuf, scratch->coeffContexts);
    std::uint64_t bits = 0;
    bool hasCoeff = false;
    std::int16_t res[16];
    std::int32_t levels[16];
    for (int ty = 0; ty < 64; ty += 4) {
        for (int tx = 0; tx < 64; tx += 4) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    res[y * 4 + x] = static_cast<std::int16_t>(
                        static_cast<int>(in.srcY[(std::size_t)(ty + y) * in.srcStrideY + tx + x]) -
                        static_cast<int>(predY[(ty + y) * 64 + tx + x]));
            std::uint64_t b = 0;
            losslessTuBits(res, scan4, levels, &tc, scratch->levelsBuf,
                           static_cast<int>(sizeof(scratch->levelsBuf)), scratch->coeffContexts,
                           0, &b, &hasCoeff);
            bits += b;
        }
    }
    for (int plane = 0; plane < 2; ++plane) {
        const std::uint8_t* csrc = plane ? in.srcV : in.srcU;
        const std::uint32_t cstride = plane ? in.srcStrideV : in.srcStrideU;
        const std::uint8_t* cpred = plane ? predV : predU;
        for (int ty = 0; ty < ch; ty += 4) {
            for (int tx = 0; tx < cw; tx += 4) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        res[y * 4 + x] = static_cast<std::int16_t>(
                            static_cast<int>(csrc[(std::size_t)(ty + y) * cstride + tx + x]) -
                            static_cast<int>(cpred[(ty + y) * cw + tx + x]));
                std::uint64_t b = 0;
                losslessTuBits(res, scan4, levels, &tc, scratch->levelsBuf,
                               static_cast<int>(sizeof(scratch->levelsBuf)),
                               scratch->coeffContexts, plane + 1, &b, &hasCoeff);
                bits += b;
            }
        }
    }
    *bitsOut = bits;
    *blockHasCoeffOut = hasCoeff;
    return true;
}

// Real-plane lossless coefficient bits for one HBD candidate (10/12-bit).
bool estimateLosslessBitsHbd(const InterDecisionCand& c, const InterHbdRerankInput& in,
                             const std::uint16_t* predY, const std::uint16_t* predU,
                             const std::uint16_t* predV,
                             const l16_rdo::MdRateEstimationContext& me,
                             HbdRerankScratch* scratch, std::uint64_t* bitsOut,
                             bool* blockHasCoeffOut) {
    const int cw = in.chroma444 ? 64 : 32;
    const int ch = (in.chroma444 || in.chroma422) ? 64 : 32;
    const bool hasUv = !in.monochrome;
    std::int16_t scan4[16];
    transforms::defaultScan4x4(scan4);
    l16_rdo::TxbEstimateCtx tc{};
    initLosslessTxbCtx(&tc, me, c.mode, scratch->levelsBuf, scratch->coeffContexts);
    std::uint64_t bits = 0;
    bool hasCoeff = false;
    std::int16_t res[16];
    std::int32_t levels[16];
    for (int ty = 0; ty < 64; ty += 4) {
        for (int tx = 0; tx < 64; tx += 4) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    res[y * 4 + x] = static_cast<std::int16_t>(
                        static_cast<int>(in.srcY[(std::size_t)(ty + y) * in.srcStrideY + tx + x]) -
                        static_cast<int>(predY[(ty + y) * 64 + tx + x]));
            std::uint64_t b = 0;
            losslessTuBits(res, scan4, levels, &tc, scratch->levelsBuf,
                           static_cast<int>(sizeof(scratch->levelsBuf)), scratch->coeffContexts,
                           0, &b, &hasCoeff);
            bits += b;
        }
    }
    if (hasUv) {
        for (int plane = 0; plane < 2; ++plane) {
            const std::uint16_t* csrc = plane ? in.srcV : in.srcU;
            const std::uint32_t cstride = plane ? in.srcStrideV : in.srcStrideU;
            const std::uint16_t* cpred = plane ? predV : predU;
            for (int ty = 0; ty < ch; ty += 4) {
                for (int tx = 0; tx < cw; tx += 4) {
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x)
                            res[y * 4 + x] = static_cast<std::int16_t>(
                                static_cast<int>(csrc[(std::size_t)(ty + y) * cstride + tx + x]) -
                                static_cast<int>(cpred[(ty + y) * cw + tx + x]));
                    std::uint64_t b = 0;
                    losslessTuBits(res, scan4, levels, &tc, scratch->levelsBuf,
                                   static_cast<int>(sizeof(scratch->levelsBuf)),
                                   scratch->coeffContexts, plane + 1, &b, &hasCoeff);
                    bits += b;
                }
            }
        }
    }
    *bitsOut = bits;
    *blockHasCoeffOut = hasCoeff;
    return true;
}

}  // namespace

std::uint32_t chooseInterCandidate(const InterDecisionTrace& trace,
                                   const InterRerankInput& in,
                                   InterRerankResult* out) {
    InterRerankResult local{};
    local.chosenIndex = kInterDecisionMaxCands;
    local.chosenCost = (std::uint64_t)~0;
    for (int i = 0; i < (int)kInterDecisionMaxCands; ++i) {
        local.candCost[i] = (std::uint64_t)~0;
        local.candRate[i] = (std::uint64_t)~0;
    }
    if (in.srcY == nullptr || in.refY == nullptr || in.interPredictionFn == nullptr ||
        trace.numCands == 0 || trace.numCands > kInterDecisionMaxCands) {
        if (out != nullptr) *out = local;
        return kInterDecisionMaxCands;
    }
    if (in.srcU == nullptr || in.srcV == nullptr || in.refU == nullptr || in.refV == nullptr) {
        if (out != nullptr) *out = local;
        return kInterDecisionMaxCands;
    }

    std::unique_ptr<RerankScratch8> scratch(new RerankScratch8());
    const bool lossy = in.qindex > 0;
    std::unique_ptr<InterRateTables> rateTables(new InterRateTables());
    buildDefaultInterRateTables(rateTables.get(), in.qindex, in.allowHighPrecisionMv);
    transforms::QuantTables qt{};
    if (lossy) {
        transforms::buildQuantTables(in.qindex, qt);
        transforms::defaultScan32x32(scratch->scan32);
    }
    std::uint32_t bestIdx = kInterDecisionMaxCands;
    std::uint64_t bestCost = (std::uint64_t)~0;
    for (std::uint32_t ci = 0; ci < trace.numCands; ++ci) {
        const InterDecisionCand& c = trace.cands[ci];
        // The simple single-reference candidates the low-delay P cell injects;
        // compound / inter-intra / warped / OBMC candidates cannot win here.
        if (l16_rdo::isInterCompoundMode((l16_rdo::PredictionMode)c.mode) != 0) continue;
        if (c.isInterintraUsed != 0 || c.motionMode != 0 || c.numProjRef != 0) continue;
        std::uint64_t sse = 0;
        if (!evaluateCandidate8(c, in, scratch->predY, scratch->predU, scratch->predV, &sse))
            continue;
        const std::uint64_t predSse = sse;
        std::uint64_t rate = c.totalRate;
        std::uint8_t skip = 0;
        std::uint8_t txDepth = 0;
        std::uint64_t coeffBitsOut = 0;
        std::uint8_t txTypes[4] = {0, 0, 0, 0};
        // Reference fullCost base components (rd_cost.c:1409-1417): both the
        // lossy and the lossless qindex == 0 arms charge fastLumaRate +
        // fastChromaRate plus skip_factor_bits[0][skip].
        const std::uint64_t fastRate = static_cast<std::uint64_t>(c.fastLumaRate) +
                                       static_cast<std::uint64_t>(c.fastChromaRate);
        const std::uint64_t skipFacCoded =
            static_cast<std::uint64_t>(rateTables->me.skipFacBits[0][0]);
        const std::uint64_t skipFacSkip =
            static_cast<std::uint64_t>(rateTables->me.skipFacBits[0][1]);
        if (lossy) {
            const int maxTxDepth = in.txSearch ? 1 : 0;
            std::uint64_t bestOptionCost = (std::uint64_t)~0;
            bool haveOption = false;
            for (int td = 0; td <= maxTxDepth; ++td) {
                std::uint64_t reconSse = 0, coeffBits = 0, txTypeBits = 0;
                bool blockHasCoeff = false;
                std::uint8_t optionTypes[4] = {0, 0, 0, 0};
                if (!evaluateLossy8(c, in, scratch->predY, scratch->predU, scratch->predV, qt,
                                    scratch->scan32, rateTables->me, scratch.get(), td,
                                    &reconSse, &coeffBits, &blockHasCoeff, &txTypeBits,
                                    optionTypes))
                    continue;
                std::uint64_t optSse = reconSse;
                std::uint64_t optRate = 0;
                std::uint64_t optCoeffBits = coeffBits;
                std::uint8_t optSkip = 0;
                std::uint64_t optCost = 0;
                if (!blockHasCoeff) {
                    // svt_aom_full_cost's no-coefficient arm: skipFacBits[0][1] +
                    // skipTxSizeBits (0 for an inter skip); the leaf emits skip=1.
                    optSkip = 1;
                    optSse = reconSse;
                    optRate = fastRate + skipFacSkip;
                    optCoeffBits = 0;
                    for (int k = 0; k < 4; ++k) optionTypes[k] = 0;
                    optCost = static_cast<std::uint64_t>(RDCOST(
                        (std::int64_t)in.fullLambda, (std::int64_t)optRate, (std::int64_t)optSse));
                } else {
                    const std::uint64_t txBits =
                        cellTxSizeBits(rateTables->me, td, c.refFrame[0], true);
                    const std::uint64_t nonSkipRate =
                        fastRate + coeffBits + txTypeBits + txBits + skipFacCoded;
                    const std::uint64_t nonSkipCost = static_cast<std::uint64_t>(
                        RDCOST((std::int64_t)in.fullLambda, (std::int64_t)nonSkipRate,
                               (std::int64_t)reconSse));
                    optSse = reconSse;
                    optRate = nonSkipRate;
                    optCost = nonSkipCost;
                    if (in.skipSearch) {
                        const std::uint64_t skipRate = fastRate + skipFacSkip;
                        const std::uint64_t skipCost = static_cast<std::uint64_t>(
                            RDCOST((std::int64_t)in.fullLambda, (std::int64_t)skipRate,
                                   (std::int64_t)predSse));
                        if (skipCost < nonSkipCost) {
                            optSse = predSse;
                            optRate = skipRate;
                            optCoeffBits = 0;
                            optSkip = 1;
                            for (int k = 0; k < 4; ++k) optionTypes[k] = 0;
                            optCost = skipCost;
                        }
                    }
                }
                if (optCost < bestOptionCost) {
                    bestOptionCost = optCost;
                    sse = optSse;
                    rate = optRate;
                    skip = optSkip;
                    txDepth = optSkip ? 0 : static_cast<std::uint8_t>(td);
                    coeffBitsOut = optCoeffBits;
                    for (int k = 0; k < 4; ++k) txTypes[k] = optionTypes[k];
                    haveOption = true;
                }
            }
            if (!haveOption) continue;
        } else {
            // Lossless qindex == 0: exact reconstruction (SSE 0). Reference
            // full_cost (rd_cost.c:1372, 1380-1415) still charges fastLumaRate +
            // fastChromaRate plus skip_factor_bits; svt_aom_tx_size_bits
            // (:1754-1755) returns 0 bits for a lossless segment. A coded
            // residual takes the non-skip arm (the lossless-segment gate forbids
            // skip over coded coefficients); a block whose WHT TUs all eob to
            // zero has block_has_coeff == 0 and is signalled skip=1
            // (mode_decision.c:3819, adaptive_mv_pred.c:1463) with the
            // no-coefficient rate.
            std::uint64_t coeffBits = 0;
            bool blockHasCoeff = false;
            if (!estimateLosslessBits8(c, in, scratch->predY, scratch->predU, scratch->predV,
                                       rateTables->me, scratch.get(), &coeffBits,
                                       &blockHasCoeff))
                continue;
            sse = 0;
            if (!blockHasCoeff) {
                skip = 1;
                rate = fastRate + skipFacSkip;
                coeffBitsOut = 0;
            } else {
                skip = 0;
                rate = fastRate + coeffBits + skipFacCoded;
                coeffBitsOut = coeffBits;
            }
        }
        const std::uint64_t cost = (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                                         (std::int64_t)rate,
                                                         (std::int64_t)sse);
        local.candSse[ci] = sse;
        local.candRate[ci] = rate;
        local.candCost[ci] = cost;
        local.candCoeffBits[ci] = coeffBitsOut;
        local.candSkip[ci] = skip;
        local.candTxDepth[ci] = txDepth;
        for (int k = 0; k < 4; ++k) local.candTxType[ci][k] = txTypes[k];
        ++local.evaluated;
        if (cost < bestCost) {
            bestCost = cost;
            bestIdx = ci;
        }
    }
    if (bestIdx != kInterDecisionMaxCands) {
        local.chosenIndex = bestIdx;
        local.chosenCost = bestCost;
    }
    if (out != nullptr) *out = local;
    return local.chosenIndex;
}

std::uint32_t chooseInterHbdCandidate(const InterDecisionTrace& trace,
                                      const InterHbdRerankInput& in,
                                      InterHbdRerankResult* out) {
    InterHbdRerankResult local{};
    local.chosenIndex = kInterDecisionMaxCands;
    local.chosenCost = (std::uint64_t)~0;
    for (int i = 0; i < (int)kInterDecisionMaxCands; ++i) {
        local.candCost[i] = (std::uint64_t)~0;
        local.candHbdRate[i] = (std::uint64_t)~0;
    }
    if (in.srcY == nullptr || in.refY == nullptr || in.interPredictionFn == nullptr ||
        trace.numCands == 0 || trace.numCands > kInterDecisionMaxCands) {
        if (out != nullptr) *out = local;
        return kInterDecisionMaxCands;
    }
    if (!in.monochrome &&
        (in.srcU == nullptr || in.srcV == nullptr || in.refU == nullptr || in.refV == nullptr)) {
        if (out != nullptr) *out = local;
        return kInterDecisionMaxCands;
    }

    std::unique_ptr<HbdRerankScratch> scratch(new HbdRerankScratch());
    std::uint16_t* const predY = scratch->predY;
    std::uint16_t* const predU = scratch->predU;
    std::uint16_t* const predV = scratch->predV;
    const bool lossy = in.qindex > 0;
    std::unique_ptr<InterRateTables> rateTables(new InterRateTables());
    buildDefaultInterRateTables(rateTables.get(), in.qindex, in.allowHighPrecisionMv);
    transforms::QuantTables qt{};
    if (lossy) {
        transforms::buildQuantTablesBd(in.qindex, in.bitDepth, qt);
        transforms::defaultScan32x32(scratch->scan32);
    }
    std::uint32_t bestIdx = kInterDecisionMaxCands;
    std::uint64_t bestCost = (std::uint64_t)~0;
    for (std::uint32_t ci = 0; ci < trace.numCands; ++ci) {
        const InterDecisionCand& c = trace.cands[ci];
        // The HBD re-rank evaluates the simple single-reference candidates the
        // low-delay P cell injects. Compound / inter-intra / warped / OBMC
        // prediction is not wired into the HBD wall; such candidates keep the
        // max sentinel and cannot win.
        if (l16_rdo::isInterCompoundMode((l16_rdo::PredictionMode)c.mode) != 0) continue;
        if (c.isInterintraUsed != 0 || c.motionMode != 0 || c.numProjRef != 0) continue;
        std::uint64_t predSse = 0;
        if (!evaluateHbdCandidate(c, in, predY, predU, predV, &predSse)) continue;
        std::uint64_t sse = predSse;
        std::uint64_t rate = c.totalRate;
        std::uint8_t skip = 0;
        std::uint8_t txDepth = 0;
        std::uint64_t coeffBitsOut = 0;
        std::uint8_t txTypes[4] = {0, 0, 0, 0};
        const std::uint64_t fastRate = static_cast<std::uint64_t>(c.fastLumaRate) +
                                       static_cast<std::uint64_t>(c.fastChromaRate);
        const std::uint64_t skipFacCoded =
            static_cast<std::uint64_t>(rateTables->me.skipFacBits[0][0]);
        const std::uint64_t skipFacSkip =
            static_cast<std::uint64_t>(rateTables->me.skipFacBits[0][1]);
        if (lossy) {
            const int maxTxDepth = in.txSearch ? 1 : 0;
            std::uint64_t bestOptionCost = (std::uint64_t)~0;
            bool haveOption = false;
            for (int td = 0; td <= maxTxDepth; ++td) {
                std::uint64_t reconSse = 0, coeffBits = 0, txTypeBits = 0;
                bool blockHasCoeff = false;
                std::uint8_t optionTypes[4] = {0, 0, 0, 0};
                if (!evaluateHbdLossy(c, in, predY, predU, predV, qt, scratch->scan32,
                                      rateTables->me, scratch.get(), td, &reconSse, &coeffBits,
                                      &blockHasCoeff, &txTypeBits, optionTypes))
                    continue;
                std::uint64_t optSse = reconSse;
                std::uint64_t optRate = 0;
                std::uint64_t optCoeffBits = coeffBits;
                std::uint8_t optSkip = 0;
                std::uint64_t optCost = 0;
                if (!blockHasCoeff) {
                    // svt_aom_full_cost's no-coefficient arm: skipFacBits[0][1]
                    // + skipTxSizeBits (0 for an inter skip). The leaf emits
                    // skip=1, so reconstruction = prediction.
                    optSkip = 1;
                    optSse = reconSse;
                    optRate = fastRate + skipFacSkip;
                    optCoeffBits = 0;
                    for (int k = 0; k < 4; ++k) optionTypes[k] = 0;
                    optCost = static_cast<std::uint64_t>(RDCOST(
                        (std::int64_t)in.fullLambdaHbd, (std::int64_t)optRate, (std::int64_t)optSse));
                } else {
                    const std::uint64_t txBits =
                        cellTxSizeBits(rateTables->me, td, c.refFrame[0], true);
                    const std::uint64_t nonSkipRate =
                        fastRate + coeffBits + txTypeBits + txBits + skipFacCoded;
                    const std::uint64_t nonSkipCost = static_cast<std::uint64_t>(
                        RDCOST((std::int64_t)in.fullLambdaHbd, (std::int64_t)nonSkipRate,
                               (std::int64_t)reconSse));
                    optSse = reconSse;
                    optRate = nonSkipRate;
                    optCost = nonSkipCost;
                    if (in.skipSearch) {
                        // The skip option: recon = prediction and, for an inter
                        // block, no TX-size symbol bits; skipFacBits[0][1].
                        // The reference skips only when the skip RDCOST is
                        // strictly smaller than the coded-residual RDCOST.
                        const std::uint64_t skipRate = fastRate + skipFacSkip;
                        const std::uint64_t skipCost = static_cast<std::uint64_t>(
                            RDCOST((std::int64_t)in.fullLambdaHbd, (std::int64_t)skipRate,
                                   (std::int64_t)predSse));
                        if (skipCost < nonSkipCost) {
                            optSse = predSse;
                            optRate = skipRate;
                            optCoeffBits = 0;
                            optSkip = 1;
                            for (int k = 0; k < 4; ++k) optionTypes[k] = 0;
                            optCost = skipCost;
                        }
                    }
                }
                if (optCost < bestOptionCost) {
                    bestOptionCost = optCost;
                    sse = optSse;
                    rate = optRate;
                    skip = optSkip;
                    txDepth = optSkip ? 0 : static_cast<std::uint8_t>(td);
                    coeffBitsOut = optCoeffBits;
                    for (int k = 0; k < 4; ++k) txTypes[k] = optionTypes[k];
                    haveOption = true;
                }
            }
            if (!haveOption) continue;
        } else {
            // Lossless qindex == 0: exact reconstruction (SSE 0). Reference
            // full_cost (rd_cost.c:1372, 1380-1415) still charges fastLumaRate +
            // fastChromaRate plus skip_factor_bits; svt_aom_tx_size_bits
            // (:1754-1755) returns 0 bits for a lossless segment. A coded
            // residual takes the non-skip arm (the lossless-segment gate forbids
            // skip over coded coefficients); a block whose WHT TUs all eob to
            // zero has block_has_coeff == 0 and is signalled skip=1
            // (mode_decision.c:3819, adaptive_mv_pred.c:1463) with the
            // no-coefficient rate.
            std::uint64_t coeffBits = 0;
            bool blockHasCoeff = false;
            if (!estimateLosslessBitsHbd(c, in, predY, predU, predV, rateTables->me,
                                         scratch.get(), &coeffBits, &blockHasCoeff))
                continue;
            sse = 0;
            if (!blockHasCoeff) {
                skip = 1;
                rate = fastRate + skipFacSkip;
                coeffBitsOut = 0;
            } else {
                skip = 0;
                rate = fastRate + coeffBits + skipFacCoded;
                coeffBitsOut = coeffBits;
            }
        }
        const std::uint64_t cost = (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                                         (std::int64_t)rate,
                                                         (std::int64_t)sse);
        local.candHbdSse[ci] = sse;
        local.candHbdRate[ci] = rate;
        local.candCost[ci] = cost;
        local.candHbdCoeffBits[ci] = coeffBitsOut;
        local.candHbdSkip[ci] = skip;
        local.candHbdTxDepth[ci] = txDepth;
        for (int k = 0; k < 4; ++k) local.candHbdTxType[ci][k] = txTypes[k];
        ++local.evaluated;
        if (cost < bestCost) {
            bestCost = cost;
            bestIdx = ci;
        }
    }
    if (bestIdx != kInterDecisionMaxCands) {
        local.chosenIndex = bestIdx;
        local.chosenCost = bestCost;
    }
    if (out != nullptr) *out = local;
    return local.chosenIndex;
}

void runInterDecisionTrace(const InterTraceInput& in, InterDecisionTrace* out) {
    if (out == nullptr) return;
    *out = InterDecisionTrace{};
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    prepareDecisionState(s, kCellQindex, in.fullLambda, 1);

    const std::uint32_t n = in.numCands < kInterDecisionMaxTraceCands ? in.numCands : kInterDecisionMaxTraceCands;
    out->numCands = n;
    std::uint64_t costs[kInterDecisionMaxTraceCands];
    for (std::uint32_t ci = 0; ci < n; ++ci) {
        const InterTraceCandInput& src = in.cands[ci];
        InterDecisionCand& c = out->cands[ci];
        c = InterDecisionCand{};
        c.mode = src.mode;
        c.refFrame[0] = src.refFrame[0];
        c.refFrame[1] = src.refFrame[1];
        c.mv[0] = src.mv[0];
        c.mv[1] = src.mv[1];
        c.predMv[0] = src.predMv[0];
        c.predMv[1] = src.predMv[1];
        c.drlIndex = src.drlIndex;
        c.candClass = 0;
        c.lumaFastDist = src.lumaFastDist;

        InterCostCand cand{};
        cand.block_mi.mode = (l16_rdo::PredictionMode)src.mode;
        cand.block_mi.mv[0].as_int = (std::uint32_t)src.mv[0];
        cand.block_mi.mv[1].as_int = (std::uint32_t)src.mv[1];
        cand.block_mi.refFrame[0] = (l16_rdo::MvReferenceFrame)src.refFrame[0];
        cand.block_mi.refFrame[1] = (l16_rdo::MvReferenceFrame)src.refFrame[1];
        cand.block_mi.interpFilters = 0;  // EIGHTAP_REGULAR pack
        cand.block_mi.interinter_comp.type = l16_rdo::COMPOUND_AVERAGE_L16;
        cand.block_mi.motion_mode = l16_rdo::SIMPLE_TRANSLATION;
        cand.block_mi.numProjRef = 0;
        cand.block_mi.interintraMode = 0;
        cand.block_mi.interintraWedgeIndex = 0;
        cand.block_mi.isInterintraUsed = 0;
        cand.block_mi.useWedgeInterintra = 0;
        cand.block_mi.compGroupIdx = 0;
        cand.block_mi.compoundIdx = 0;
        cand.block_mi.skip = 0;
        cand.block_mi.skipMode = 0;
        cand.block_mi.useIntrabc = 0;
        cand.pred_mv[0].as_int = (std::uint32_t)src.predMv[0];
        cand.pred_mv[1].as_int = (std::uint32_t)src.predMv[1];
        cand.skip_mode_allowed = false;
        cand.drl_index = src.drlIndex;

        fillInterCostCtx(s);
        InterCostCandBuf buf{};
        buf.cand = &cand;
        buf.fast_luma_rate = 0;
        buf.fast_chroma_rate = 0;
        const std::uint64_t cost =
            l16_rdo::svtAomInterFastCost(&s.icCtx, &s.icPcs, &buf, in.fullLambda, src.lumaFastDist);
        c.fastCost = cost;
        c.fastLumaRate = buf.fast_luma_rate;
        c.fastChromaRate = buf.fast_chroma_rate;
        costs[ci] = cost;
    }
    out->chosenIndex = chooseBestInterCandidate(costs, n);
    out->chosenCost = n ? costs[out->chosenIndex] : 0;
    out->meMv = 0;
    out->meFpMv = 0;
    out->meSad = 0;
}

// P2-12b: the masked-compound search for the group-1 candidates
// (svt_aom_calc_pred_masked_compound + svt_aom_search_compound_diff_wedge,
// enc_inter_prediction.c:3546-3730): for each injected comp_group_idx==1
// candidate predict p0 (ref0 at mv[0]) and p1 (ref1 at mv[1]), build
// residual1 = src - p1 and diff10 = p1 - p0, run the landed l17
// pickInterinterMask (pickInterinterWedge / pickInterinterSeg through
// modelRdWithCurvfit) and write the picked wedge index/sign or diffwtd mask
// type back onto the candidate. The fast cost / prediction callables then
// see the masked compound field. Named deviation: l17 has no compiled-SVT
// golden row for pick_interinter_mask yet (P2-8a only pinned
// model_rd_with_curvfit); see the P2-12b report.
void prepareMaskedCompound(DecisionState& s, const InterDecisionInput& in) {
    static thread_local std::uint8_t p0Buf[64 * 64];
    static thread_local std::uint8_t p1Buf[64 * 64];
    static thread_local std::int16_t res1[64 * 64];
    static thread_local std::int16_t diff10[64 * 64];
    transforms::QuantTables qt;
    transforms::buildQuantTables(in.qindex, qt);
    const int bw = s.leaf.bw;
    const int bh = s.leaf.bh;
    for (std::uint32_t ci = 0; ci < s.candTotal; ++ci) {
        InterInjectedCandidate& inj = s.injCand[ci];
        if (inj.compGroupIdx != 1) continue;
        for (int ref = 0; ref < 2; ++ref) {
            inter::PictureBufferDesc pd{};
            pd.width = (int)s.leaf.bw;
            pd.height = (int)s.leaf.bh;
            pd.bitDepth = 8;
            pd.yStride = 64;
            pd.uStride = 32;
            pd.vStride = 32;
            pd.yBuffer = ref == 0 ? p0Buf : p1Buf;
            pd.uBuffer = s.predUvScratch[0];
            pd.vBuffer = s.predUvScratch[1];
            s.predC.scratchPredictionPtr = &pd;
            inter::InterpCand ic{};
            ic.blockMi.mv[0].x = (std::int16_t)(inj.mv[ref] & 0xFFFF);
            ic.blockMi.mv[0].y = (std::int16_t)((inj.mv[ref] >> 16) & 0xFFFF);
            ic.blockMi.mv[1].x = 0;
            ic.blockMi.mv[1].y = 0;
            ic.blockMi.interpFilters = 0;
            ic.blockMi.refFrame[0] = (std::uint8_t)inj.refFrame[ref];
            ic.blockMi.refFrame[1] = 0;
            ic.blockMi.useIntrabc = 0;
            ic.blockMi.mode = 16;  // NEWMV
            ic.blockMi.motionMode = 0;
            ic.blockMi.interinterComp.type = inter::CompoundAverage;
            ic.pred = &pd;
            ic.validLumaPred = 0;
            ic.skipModeAllowed = 0;
            ic.fastLumaRate = 0;
            ic.wmParams0 = l17_inter::WarpedMotionParams{};
            ic.wmParams0.wmtype = l17_inter::Identity;
            ic.wmParams1 = ic.wmParams0;
            inter::interPuPredictionAv1(0, s.predC, s.predCtx, ic);
        }
        const std::uint8_t* const srcBase = in.srcY + s.leaf.px + (std::size_t)s.leaf.py * in.srcStrideY;
        const int srcStride = (int)in.srcStrideY;
        inter::subtractBlockLocal(bh, bw, res1, bw, srcBase, srcStride, p1Buf, bw);
        inter::subtractBlockLocal(bh, bw, diff10, bw, p1Buf, bw, p0Buf, bw);
        inter::InterInterCompoundData comp{};
        comp.type = (inter::CompoundType)inj.compoundType;
        comp.wedgeIndex = (std::uint8_t)inj.wedgeIndex;
        comp.wedgeSign = (std::uint8_t)inj.wedgeSign;
        comp.maskType = (inter::DiffwtdMaskType)inj.maskType;
        inter::WedgePickCtx wctx{};
        wctx.hbdMd = 0;
        wctx.fullLambdaMd[0] = in.fullLambda;
        wctx.fullLambdaMd[1] = 0;
        wctx.useRate = 1;
        wctx.useRdModel = 0;
        wctx.quantizer = qt.dequant[1];
        wctx.blkOrgX = (std::int32_t)s.leaf.px;
        wctx.blkOrgY = (std::int32_t)s.leaf.py;
        inter::pickInterinterMask(wctx, &comp, (int)s.leaf.bsizeL16, p0Buf, p1Buf, res1, diff10,
                                  srcBase, srcStride);
        inj.compoundType = (std::int32_t)comp.type;
        inj.wedgeIndex = (std::int32_t)comp.wedgeIndex;
        inj.wedgeSign = (std::int32_t)comp.wedgeSign;
        inj.maskType = (std::int32_t)comp.maskType;
    }
}

std::uint32_t decideInterBlock64(const InterDecisionInput& in, cl::ClBlk* blk,
                                 InterDecisionTrace* trace, InterCarriedState* carried) {
    if (in.srcY == nullptr || in.refY == nullptr) return kInterDecisionMaxCands;
    if (in.multiRef && (in.ref1Y == nullptr || in.ref1U == nullptr || in.ref1V == nullptr))
        return kInterDecisionMaxCands;
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    s.leaf = makeLeaf64();
    prepareDecisionState(s, in.qindex, in.fullLambda, in.allowHighPrecisionMv);
    applyMotionModeHeader(s, in);
    // P2-12b: the multi-reference / compound cell configuration.
    if (in.multiRef) {
        s.refListMode = 1;
        s.enableMaskedCompound = in.enableMaskedCompound;
        s.frmHdr.reference_mode = l16_rdo::REFERENCE_MODE_SELECT;
        s.seqHdr.enableMaskedCompound = in.enableMaskedCompound ? 1 : 0;
        s.seqHdr.orderHintInfo.enableJntComp = 0;
        s.totRefFrameTypes = 3;
        s.refTypeArr[0] = (l16_rdo::MvReferenceFrame)1;   // LAST
        s.refTypeArr[1] = (l16_rdo::MvReferenceFrame)5;   // BWDREF
        s.refTypeArr[2] = (l16_rdo::MvReferenceFrame)kCompLastBwdref;  // LAST+BWDREF
        for (int i = 3; i < kMaxRefTypeIdx; ++i) s.refTypeArr[i] = (l16_rdo::MvReferenceFrame)0;
    }
    wirePrediction(s, in);
    resetGrid(s);
    resetTxfmContext(s);

    buildAmvp(s, in);
    fillInterCostCtx(s);
    l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
    std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));

    runMeB64(s, in);
    // P4-12j: a frame-level GM model from the caller (the production low-delay
    // P multi-tile path estimates it once per frame over the whole frame).
    // Seed the same state the in-driver estimateGlobalMotion block seeds
    // (s.gmApplied / s.gmGlobal -> runInjection's s.gmMd, gmWmtype, icPcs and
    // nsCtrls) so the GLOBALMV injection and the wm[0] carrier use it.
    if (in.gmPresetWmtype != 0) {
        s.gmApplied = 1;
        s.gmGlobal = motion::amvp::WarpedMotionParams{};
        s.gmGlobal.wmtype = (motion::amvp::TransformationType)in.gmPresetWmtype;
        for (int k = 0; k < 6; ++k) s.gmGlobal.wmmat[k] = in.gmPresetWmmat[k];
        s.gmWmtype[1] = in.gmPresetWmtype;
        s.icPcs.gm_wmtype[1] = in.gmPresetWmtype;
        s.nsCtrls.gmTypeRf0 = (l16_rdo::TransformationType)in.gmPresetWmtype;
    }
    refineLeafMe(s, in);
    runInjection(s, in);
    if (s.refListMode == 1 && s.enableMaskedCompound != 0) prepareMaskedCompound(s, in);

    s.capture = true;
    std::uint64_t costs[kMaxCands];
    for (int i = 0; i < kMaxCands; ++i) costs[i] = 0;
    runStage0(s, in, costs);

    InterDecisionTrace localTrace{};
    buildTrace(s, &localTrace);
    if (trace != nullptr) *trace = localTrace;
    const std::uint32_t chosen = localTrace.chosenIndex;
    if (blk != nullptr) fillClBlk(s, chosen, blk, carried);
    return chosen;
}

std::uint32_t decideInterCompoundBlock64(const InterDecisionInput& in, cl::ClBlk* blk,
                                         InterDecisionTrace* trace, InterCarriedState* carried) {
    InterDecisionInput copy = in;
    copy.multiRef = 1;
    return decideInterBlock64(copy, blk, trace, carried);
}

void runInterGridTrace(const InterTraceInput& in, const InterGridTraceContext& ctx,
                       InterDecisionTrace* out) {
    if (out == nullptr) return;
    *out = InterDecisionTrace{};
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    s.leaf = makeLeaf32(0);
    prepareDecisionState(s, kCellQindex, in.fullLambda, 1);

    // The echoed neighbour-derived context inputs (dtrace2 row fields).
    s.interModeCtx[1] = ctx.modeCtx;
    s.refMvCount[1] = ctx.refMvCount;
    for (int i = 0; i < 4; ++i) s.refMvStack[1][i].weight = ctx.refMvWeight[i];
    s.icXd.above_mbmi = nullptr;
    s.icXd.left_mbmi = nullptr;
    s.icXd.upAvailable = 0;
    s.icXd.leftAvailable = 0;
    s.icXd.refMvCount[1] = ctx.refMvCount;
    std::memcpy(s.icXd.neighborsRefCounts, ctx.neighborsRefCounts, sizeof(s.icXd.neighborsRefCounts));
    fillInterCostCtx(s);
    l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
    std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));

    const std::uint32_t n =
        in.numCands < kInterDecisionMaxTraceCands ? in.numCands : kInterDecisionMaxTraceCands;
    out->numCands = n;
    std::uint64_t costs[kInterDecisionMaxTraceCands];
    for (std::uint32_t ci = 0; ci < n; ++ci) {
        InterDecisionCand& c = out->cands[ci];
        c = InterDecisionCand{};
        costs[ci] = traceCandidateCost(s, in.cands[ci], in.fullLambda, &c);
    }
    out->chosenIndex = chooseBestInterCandidate(costs, n);
    out->chosenCost = n ? costs[out->chosenIndex] : 0;
    out->meMv = 0;
    out->meFpMv = 0;
    out->meSad = 0;
}

std::uint32_t decideInterGrid2x2(const InterDecisionInput& in, InterGridDecision* out,
                                 InterCarriedState* carried) {
    if (in.srcY == nullptr || in.refY == nullptr || out == nullptr) return 1;
    *out = InterGridDecision{};
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    s.leaf = makeLeaf64();
    prepareDecisionState(s, in.qindex, in.fullLambda, in.allowHighPrecisionMv);
    applyMotionModeHeader(s, in);
    wirePrediction(s, in);
    resetGrid(s);
    resetTxfmContext(s);

    // The b64 0 ME runs once on the 64x64 frame; each 32x32 leaf reads its own
    // PU slot of the candidate array for the subpel refinement.
    runMeB64(s, in);

    // P2-14a: the frame-level global motion estimation (svt_aom_global_motion_
    // estimation, gm_level 4 controls: MV_8x8 correspondence over the ME
    // results). Runs once before the leaf decisions, as in the reference;
    // out->gm* carries the header/prediction model back to the driver.
    if (in.enableGm && in.gmRefY != nullptr) {
        GmControls gmc{};
        setGmControlsLevel4(&gmc, (int)in.allowHighPrecisionMv);
        GmMeView mev{};
        mev.totalMeCandidateIndex = s.meSb.totalMeCandidateIndex;
        mev.meCandidateArray = s.meSb.meCandidateArray;
        mev.meMvArray = s.meSb.meMvArray;
        mev.rcMeAllowGm = s.allowGm;
        mev.maxCand = (std::uint32_t)s.mePcs.maxCand;
        mev.maxRefs = (std::uint32_t)s.mePcs.maxRefs;
        mev.maxL0 = (std::uint32_t)s.mePcs.maxL0;
        mev.b64Size = 64;
        mev.alignedWidth = 64;
        mev.alignedHeight = 64;
        mev.b64TotalCount = 1;
        GmResult gr{};
        estimateGlobalMotion(in.srcY, (int)in.srcStrideY, in.gmRefY, (int)in.gmRefStrideY, 64, 64,
                             (std::int64_t)s.rcMeDist[0], 1, mev, gmc, &gr);
        s.gmApplied = (std::uint8_t)gr.applied;
        s.gmGlobal = gr.field;
        out->gmApplied = (std::uint8_t)gr.applied;
        out->gmWmtype = (std::int32_t)gr.field.wmtype;
        out->gmEstWmtype = (std::int32_t)gr.estimate.wmtype;
        for (int k = 0; k < 6; ++k) {
            out->gmWmmat[k] = gr.field.wmmat[k];
            out->gmEstWmmat[k] = gr.estimate.wmmat[k];
        }
        out->gmCorrespondences = gr.numCorrespondences;
        out->gmRefSad = gr.refSad;
        if (s.gmApplied) {
            s.gmWmtype[1] = (std::int32_t)s.gmGlobal.wmtype;
            s.icPcs.gm_wmtype[1] = (std::int32_t)s.gmGlobal.wmtype;
        }
    }

    for (int li = 0; li < (int)kInterGridLeaves; ++li) {
        s.leaf = makeLeaf32(li);
        wirePrediction(s, in);

        // The leaf's neighbour-derived contexts: AMVP stack / mode ctx over
        // the decoded-neighbour mi grid + l16 neighbor ref counts; then the
        // fast-cost context surface (estimate_ref_frames_num_bits from the
        // counts) before any candidate is ranked.
        buildAmvp(s, in);
        fillInterCostCtx(s);
        l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
        std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));

        refineLeafMe(s, in);
        runInjection(s, in);

        s.capture = true;
        std::uint64_t costs[kMaxCands];
        for (int i = 0; i < kMaxCands; ++i) costs[i] = 0;
        runStage0(s, in, costs);

        InterGridLeafDecision& ld = out->leaves[li];
        ld = InterGridLeafDecision{};
        buildTrace(s, &ld.trace);
        const std::uint32_t chosen = ld.trace.chosenIndex;
        fillClBlk(s, chosen, &ld.blk, carried ? &carried[li] : nullptr);
        // The chosen leaf's tx size becomes the next Z-order leaf's txfm
        // context (mode_decision_update_neighbor_arrays).
        updateTxfmContextLeaf(s, (std::uint8_t)ld.blk.block_mi.tx_depth);
        if (chosen < s.candTotal) {
            fillGridLeafMeta(s, s.injCand[chosen], li, &ld);
            // The chosen leaf becomes the neighbour the next leaf sees.
            putGridLeaf(s, li, s.injCand[chosen]);
        }
        out->numLeaves = (std::uint32_t)(li + 1);
    }
    return 0;
}

// ---------------------------------------------------------------------------
// P2-12a: the multi-reference + compound G2 replay (expected_rdo Section 15).
// ---------------------------------------------------------------------------
namespace {

void p212FillNeighbor(l16_rdo::InterBlockMi* mi, const InterP212Neighbor& n, bool secondRef) {
    *mi = l16_rdo::InterBlockMi{};
    mi->mode = l16_rdo::NEAREST_NEARESTMV;
    mi->refFrame[0] = (l16_rdo::MvReferenceFrame)n.rf0;
    mi->refFrame[1] = (l16_rdo::MvReferenceFrame)(secondRef ? 1 : 0);  // 0 = no second ref
    mi->compGroupIdx = (std::uint8_t)n.group;
    mi->compoundIdx = (std::uint8_t)n.idx;
}

}  // namespace

void runInterRefsTrace(const InterRefsTraceInput& in, InterRefsTraceOutput* out) {
    if (out == nullptr) return;
    *out = InterRefsTraceOutput{};
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    s.leaf = makeLeaf32(0);
    prepareDecisionState(s, kCellQindex, 33847, 1);
    s.refListMode = 1;
    s.frmHdr.reference_mode = l16_rdo::REFERENCE_MODE_SELECT;
    s.seqHdr.enableMaskedCompound = 1;
    s.seqHdr.orderHintInfo.enableJntComp = 0;

    l16_rdo::InterBlockMi aboveMi{}, leftMi{};
    p212FillNeighbor(&aboveMi, in.above, in.above.second != 0);
    p212FillNeighbor(&leftMi, in.left, in.left.second != 0);
    s.icXd.above_mbmi = in.above.avail ? &aboveMi : nullptr;
    s.icXd.left_mbmi = in.left.avail ? &leftMi : nullptr;
    s.icXd.upAvailable = (std::int32_t)(in.above.avail != 0);
    s.icXd.leftAvailable = (std::int32_t)(in.left.avail != 0);
    std::memcpy(s.icXd.neighborsRefCounts, in.neighborsRefCounts,
                sizeof(s.icXd.neighborsRefCounts));

    const l16_rdo::MvReferenceFrame rts[3] = {(l16_rdo::MvReferenceFrame)1,
                                              (l16_rdo::MvReferenceFrame)5,
                                              (l16_rdo::MvReferenceFrame)kCompLastBwdref};
    s.totRefFrameTypes = 3;
    for (int i = 0; i < 3; ++i) s.refTypeArr[i] = rts[i];
    fillInterCostCtx(s);
    l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
    std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));

    out->compRefType = kCompLastBwdref;
    out->frameTypeBits[0] = l16_rdo::estimateRefFrameTypeBits(&s.icCtx, (std::uint8_t)rts[0], false);
    out->frameTypeBits[1] = l16_rdo::estimateRefFrameTypeBits(&s.icCtx, (std::uint8_t)rts[1], false);
    out->frameTypeBits[2] = l16_rdo::estimateRefFrameTypeBits(&s.icCtx, (std::uint8_t)rts[2], true);
    out->framesNumBits[0] = s.icCtx.estimate_ref_frames_num_bits[rts[0]];
    out->framesNumBits[1] = s.icCtx.estimate_ref_frames_num_bits[rts[1]];
    out->framesNumBits[2] = s.icCtx.estimate_ref_frames_num_bits[rts[2]];
}

void runInterCompoundTrace(const InterCompoundTraceInput& in, InterCompoundTraceOutput* out) {
    if (out == nullptr) return;
    *out = InterCompoundTraceOutput{};
    std::unique_ptr<DecisionState> sp(new DecisionState());
    DecisionState& s = *sp;
    // Geometry for the two bsize fixtures of the rows (32x32 and 8x8 leaves).
    s.leaf = makeLeaf32(0);
    if (in.bsize == (std::int32_t)l16_rdo::BLOCK_64X64) {
        s.leaf = makeLeaf64();
    } else if (in.bsize == (std::int32_t)l16_rdo::BLOCK_8X8) {
        s.leaf.bw = 8;
        s.leaf.bh = 8;
        s.leaf.buv = 4;
        s.leaf.buvH = 4;
        s.leaf.bsize = entropy::BLOCK_8X8;
        s.leaf.bsizeL16 = (int)l16_rdo::BLOCK_8X8;
        s.leaf.bsizeUvL16 = (int)l16_rdo::BLOCK_4X4;
        s.leaf.leafMi = 2;
    }
    prepareDecisionState(s, kCellQindex, in.fullLambda, 1);
    s.refListMode = 1;
    s.frmHdr.reference_mode = l16_rdo::REFERENCE_MODE_SELECT;
    s.seqHdr.enableMaskedCompound = (std::uint8_t)(in.enableMaskedCompound != 0);
    s.seqHdr.orderHintInfo.enableJntComp = (std::uint8_t)(in.enableJntComp != 0);

    l16_rdo::InterBlockMi aboveMi{}, leftMi{};
    p212FillNeighbor(&aboveMi, in.above, in.above.second != 0);
    p212FillNeighbor(&leftMi, in.left, in.left.second != 0);
    s.icXd.above_mbmi = in.above.avail ? &aboveMi : nullptr;
    s.icXd.left_mbmi = in.left.avail ? &leftMi : nullptr;
    s.icXd.upAvailable = (std::int32_t)(in.above.avail != 0);
    s.icXd.leftAvailable = (std::int32_t)(in.left.avail != 0);
    std::memcpy(s.icXd.neighborsRefCounts, in.neighborsRefCounts,
                sizeof(s.icXd.neighborsRefCounts));

    const l16_rdo::MvReferenceFrame rts[3] = {(l16_rdo::MvReferenceFrame)1,
                                              (l16_rdo::MvReferenceFrame)5,
                                              (l16_rdo::MvReferenceFrame)kCompLastBwdref};
    s.totRefFrameTypes = 3;
    for (int i = 0; i < 3; ++i) {
        s.refTypeArr[i] = rts[i];
        s.interModeCtx[rts[i]] = in.modeCtx[i];
        s.refMvCount[rts[i]] = in.refMvCount[i];
        s.icXd.refMvCount[rts[i]] = in.refMvCount[i];
        for (int k = 0; k < 4; ++k) s.refMvStack[rts[i]][k].weight = in.refMvWeight[i][k];
    }
    fillInterCostCtx(s);
    l16_rdo::estimateRefFramesNumBits(&s.icCtx, &s.icPcs);
    std::memcpy(s.estimateRefBits, s.icCtx.estimate_ref_frames_num_bits, sizeof(s.estimateRefBits));
    fillInterCostCtx(s);

    const std::uint32_t n =
        in.numCands < kInterCompoundMaxCands ? in.numCands : kInterCompoundMaxCands;
    out->numCands = n;
    for (std::uint32_t ci = 0; ci < n; ++ci) {
        const InterCompoundCandInput& src = in.cands[ci];
        InterCostCand cand{};
        cand.block_mi.mode = (l16_rdo::PredictionMode)src.mode;
        cand.block_mi.mv[0].as_int = (std::uint32_t)src.mv[0];
        cand.block_mi.mv[1].as_int = (std::uint32_t)src.mv[1];
        cand.block_mi.refFrame[0] = (l16_rdo::MvReferenceFrame)src.refFrame[0];
        cand.block_mi.refFrame[1] = (l16_rdo::MvReferenceFrame)src.refFrame[1];
        cand.block_mi.interpFilters = 0;  // EIGHTTAP_REGULAR pack
        cand.block_mi.interinter_comp.type = src.compoundType;
        cand.block_mi.interinter_comp.wedge_index = src.wedgeIdx;
        cand.block_mi.interinter_comp.mask_type = src.maskType;
        cand.block_mi.motion_mode = l16_rdo::SIMPLE_TRANSLATION;
        cand.block_mi.numProjRef = 0;
        cand.block_mi.interintraMode = 0;
        cand.block_mi.interintraWedgeIndex = 0;
        cand.block_mi.isInterintraUsed = 0;
        cand.block_mi.useWedgeInterintra = 0;
        cand.block_mi.compGroupIdx = (std::uint8_t)src.compGroupIdx;
        cand.block_mi.compoundIdx = (std::uint8_t)src.compoundIdx;
        cand.block_mi.skip = 0;
        cand.block_mi.skipMode = 0;
        cand.block_mi.useIntrabc = 0;
        cand.pred_mv[0].as_int = (std::uint32_t)src.predMv[0];
        cand.pred_mv[1].as_int = (std::uint32_t)src.predMv[1];
        cand.skip_mode_allowed = false;
        cand.drl_index = src.drlIndex;
        InterCostCandBuf buf{};
        buf.cand = &cand;
        InterCompoundCandOutput& oc = out->cands[ci];
        oc.compoundRate =
            l16_rdo::getCompoundModeRate(&s.icPcs, &s.icCtx, &cand, (l16_rdo::BlockSize)in.bsize);
        oc.fastCost =
            l16_rdo::svtAomInterFastCost(&s.icCtx, &s.icPcs, &buf, in.fullLambda, src.lumaFastDist);
        oc.fastLumaRate = buf.fast_luma_rate;
        oc.fastChromaRate = buf.fast_chroma_rate;
    }
}

}  // namespace pipeline
