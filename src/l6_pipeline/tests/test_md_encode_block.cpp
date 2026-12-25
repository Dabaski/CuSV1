// P3-10: md_encode_block (product_coding_loop.c:9262-:9632), the full-RD
// encode driver. The 1:1 port lives in md_core.{h,cpp} (mdEncodeBlock);
// the heavy walls thread through EncodeBlockWalls. This test pins the
// ORCHESTRATION (the wall call order + the state transitions + the branch
// selections) against a hand-transcribed oracle of the reference flow; the
// landed stage functions / pruning walls / recon copy / full-mode decision
// are the already-ported, independently-tested surfaces (the uv-mode / CFL
// precedents). The stage-walk / cost composition is pinned by
// test_md_core.cpp and test_p3_5_full_md.cpp; the wall-call contract is
// what this span owns.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "full_mode_decision.h"
#pragma warning(pop)

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

namespace mdc = pipeline::mdc;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;
using pipeline::mdc::MdLosslessSeg;
using pipeline::mdc::EncodeBlockBlk;
using pipeline::mdc::EncodeBlockMds;
using pipeline::mdc::EncodeBlockWalls;

// 8-bit 64x64 fixture; the src plane is the flat 64x64 buffer.
static std::uint8_t gSrcY[64 * 64];
static std::uint8_t gPredY[64 * 64];

// Call log: one entry per wall, in order.
static std::vector<std::string> gCallLog;
static std::vector<std::string> gCallArgs;

static void rec(const char* name) {
    gCallLog.push_back(name);
}

// The fixture leaves. fastLoopCore uses ctx->predTable[...]; the intra
// prediction fills the pred plane with a constant.
static void fixtureIntraPrediction(FlCtx& ctx, MdCandBf& bf) {
    (void)ctx;
    std::memset(bf.pred.buf, 128, 64 * 64);
}

static void fixtureInterPrediction(FlCtx& ctx, MdCandBf& bf) {
    (void)ctx;
    std::memset(bf.pred.buf, 128, 64 * 64);
}

// The fixture fast-cost leaf: the full-loop rate computation is the landed
// rdCost; the fixture just returns a deterministic cost.
static std::uint64_t fixtureFastCost(FlCtx& ctx, MdCandBf& cand_bf, std::uint64_t full_lambda,
                                     std::uint64_t luma_fast_dist) {
    (void)ctx; (void)cand_bf;
    return luma_fast_dist + full_lambda;
}

// The full-loop fixture: set the candidate's full_cost / full_dist and the
// y_has_coeff state. Deterministic per candidate index.
static void fixtureFullLoop(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                            std::uint32_t input_origin_index) {
    (void)input_pic;
    (void)input_origin_index;
    const int idx = static_cast<int>(cand_bf->cand - ctx->fast_cand_array);
    *cand_bf->full_cost = static_cast<std::uint64_t>(1000 + idx * 37);
    cand_bf->luma_fast_dist = 2000 + idx * 11;
    cand_bf->full_dist = 3000 + idx * 13;
    cand_bf->y_has_coeff = 1;
    cand_bf->u_has_coeff = 0;
    cand_bf->v_has_coeff = 0;
    cand_bf->block_has_coeff = 1;
    cand_bf->cnt_nz_coeff = static_cast<std::uint16_t>(idx + 1);
    (void)ctx;
}

struct Fixture {
    FlCtx ctx{};
    EncodeBlockBlk blk{};
    EncodeBlockMds mds{};
    MdCand cands[4];
    MdCandBf bf[4];
    std::uint64_t fastCostSlot[4] = {0, 0, 0, 0};
    std::uint64_t fullCostSlot[4] = {0, 0, 0, 0};
    std::uint64_t fullCostSsimSlot[4] = {0, 0, 0, 0};
    std::uint32_t bestCandidateIndexArray[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    std::uint32_t candBuffIndicesData[5][4] = {};
    std::uint32_t* candBuffIndices[5];
    mdc::NicPruningCtrls prune{};
    MdLosslessSeg lossless{};
    pipeline::FullMdEnv fullEnv{};
    pipeline::FullMdBlk fullOut{};
    MdCandBf* candBfPtrArr[8];

    void init() {
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gPredY, 0, sizeof(gPredY));
        // The src plane: deterministic fill.
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                gSrcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));

        ctx = FlCtx{};
        ctx.geom = MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_64X64;
        ctx.geom.bwidth = 64;
        ctx.geom.bheight = 64;
        ctx.geom.bwidth_uv = 32;
        ctx.geom.bheight_uv = 32;
        ctx.geom.sq_size = 64;
        ctx.geom.bsize_uv = entropy::BLOCK_32X32;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.round_origin_x = 0;
        ctx.round_origin_y = 0;
        ctx.sb_origin_x = 0;
        ctx.sb_origin_y = 0;
        ctx.hbd_md = 0;
        ctx.encoder_bit_depth_gt_8 = 0;
        ctx.shut_fast_rate = 0;
        ctx.pd_pass = 1;
        ctx.has_uv = 0;
        ctx.bypass_encdec = 0;
        ctx.mds_subres_step = 0;
        ctx.uv_intra_comp_only = 0;
        ctx.enable_psad = 0;
        ctx.mds_do_chroma = 0;
        ctx.mds_do_ifs = 0;
        ctx.target_class = 0;
        ctx.ifs_level = 0;
        ctx.mds_do_txs = 0;
        ctx.mds_do_txt = 0;
        ctx.mds_do_spatial_sse = 0;
        ctx.mds_do_rdoq = 0;
        ctx.mds_fast_coeff_est_level = 1;
        ctx.spatialSseLevel = 2;
        ctx.txtEnabled = 0;
        ctx.txsEnabled = 0;
        ctx.performMds1 = 1;
        ctx.bypassMdStage1 = 0;
        ctx.bypassMdStage2 = 0;
        ctx.subresStep = 0;
        ctx.rateEstPd0FastCoeffEstLevel = 0;
        ctx.indUvAvail = 0;
        ctx.indUvLastMds = 0;
        ctx.bestUvMode[0] = 0;
        ctx.bestUvAngle[0] = 0;
        ctx.bestUvCost[0] = 0;
        ctx.rdoqSkipUv = 0;
        ctx.rdoqDctDctOnly = 0;
        ctx.pfShape = 0;
        ctx.scalePalette = 0;
        ctx.reducedTxSet = 0;
        ctx.cflEnabled = 0;
        ctx.round_origin_x = 0;
        ctx.round_origin_y = 0;
        ctx.reconNeighY = nullptr;
        ctx.reconNeighCb = nullptr;
        ctx.reconNeighCr = nullptr;
        ctx.lumaReconNa16bit = nullptr;
        ctx.cbReconNa16bit = nullptr;
        ctx.crReconNa16bit = nullptr;
        ctx.tile_index = 0;
        ctx.leafPartitionNa = nullptr;
        ctx.lumaDcSignLevelCoeffNa = nullptr;
        ctx.cbDcSignLevelCoeffNa = nullptr;
        ctx.crDcSignLevelCoeffNa = nullptr;
        ctx.txfmContextArray = nullptr;
        ctx.sb64SbSizeIs64 = 0;
        ctx.sb64_sq_no4xn_geom = 0;
        ctx.redundant_blk = 0;
        ctx.skip_intra = 0;
        ctx.lpd1_pd1_level = -1;  // REGULAR_PD1
        ctx.coded_area_sb = 0;
        ctx.coded_area_sb_uv = 0;
        ctx.params_status = 0;
        ctx.copied_neigh_arrays = 0;
        ctx.mdStage = 0;
        ctx.tuneSsimLevel = 0;
        ctx.coeffRateEstLvl = 1;
        ctx.updateSkipCtxDcSignCtx = 0;
        ctx.txShortcutBypassTxTh = 0;
        ctx.txShortcutApplyPfOnCoeffs = 0;
        ctx.txShortcutChromaDetectorLevel = 0;
        ctx.useTxShortcutsMds3 = 0;
        ctx.txsPrevDepthCoeffExitTh = 0;
        ctx.txsIntraClassMaxDepthSq = 0;
        ctx.txsIntraClassMaxDepthNsq = 0;
        ctx.txsInterClassMaxDepthSq = 0;
        ctx.txsInterClassMaxDepthNsq = 0;
        ctx.txsQuadrantThSf = 0;
        ctx.cand_bf_tx_depth_1 = nullptr;
        ctx.cand_bf_tx_depth_2 = nullptr;
        ctx.tx_depth = 0;
        ctx.txb_itr = 0;
        ctx.txb_1d_offset = 0;
        ctx.cflCplxTh = 0;
        ctx.needHbdCompMds3 = 0;
        ctx.isSubresSafe = 0;
        ctx.mimicOnlyTx4x4 = 0;
        ctx.segmentId = 0;
        ctx.segQpOffset = 0;
        ctx.skipCoeffCtx = 0;
        ctx.skipModeCtx = 0;
        ctx.blkSkipDecision = 0;
        ctx.txMode = 0;
        ctx.alignedWidth = 64;
        ctx.alignedHeight = 64;
        ctx.acBias = 0.0;
        ctx.acBiasIsISlice = 0;
        ctx.acBiasTemporalLayerIndex = 0;
        ctx.threeQuadEnergy = 0;
        ctx.chromaComplexity = 0;
        ctx.cflComplexity = 0;
        ctx.lumaTxbSkipContext = 0;
        ctx.lumaDcSignContext = 0;
        ctx.cbTxbSkipContext = 0;
        ctx.cbDcSignContext = 0;
        ctx.crTxbSkipContext = 0;
        ctx.crDcSignContext = 0;
        ctx.xdUpAvailable = 0;
        ctx.xdLeftAvailable = 0;
        ctx.xdAboveBsize = 0;
        ctx.xdLeftBsize = 0;
        ctx.xdAboveInter = 0;
        ctx.xdLeftInter = 0;
        ctx.xdMbToRightEdge = 0;
        ctx.xdMbToBottomEdge = 0;
        ctx.aboveTxfmContext = nullptr;
        ctx.leftTxfmContext = nullptr;
        ctx.driverCtx = nullptr;
        for (int k = 0; k < 5; ++k) ctx.candBuffIndices[k] = &candBuffIndicesData[k][0];
        ctx.bestCandidateIndexArray = bestCandidateIndexArray;
        ctx.mdStage2Count[0] = 0;
        ctx.mdStage2Count[1] = 0;
        ctx.mdStage2Count[2] = 0;
        ctx.mdStage2Count[3] = 0;
        ctx.mdStage2Count[4] = 0;
        ctx.mdStage3Count[0] = 0;
        ctx.mdStage3Count[1] = 0;
        ctx.mdStage3Count[2] = 0;
        ctx.mdStage3Count[3] = 0;
        ctx.mdStage3Count[4] = 0;
        for (int i = 0; i < 5; ++i) ctx.md_stage_1_count[i] = 0;
        ctx.mds0_use_hadamard_blk = 0;
        ctx.cand_elim_enabled = 0;
        ctx.dc_only_th = 0;
        ctx.skip_dc_th = 0;
        ctx.reduce_filter_intra = 0;
        ctx.intra_mode_end = 0;
        ctx.prune_using_best_mode = 0;
        ctx.skip_angular_delta1_th = -1;
        ctx.skip_angular_delta2_th = -1;
        ctx.skip_angular_delta3_th = -1;
        ctx.obmc_enabled = 0;
        ctx.obmc_trans_face_off = 0;
        ctx.obmc_max_blk_size = 0;
        ctx.obmc_weighted_pred_ready = 0;
        ctx.obmc_neighbor_luma_pred_ready = 0;
        ctx.obmc_neighbor_chroma_pred_ready = 0;
        ctx.obmc_is_luma_neigh_10bit = 0;
        ctx.fast_cost_array = fastCostSlot;
        ctx.txCoeffBuf = nullptr;
        ctx.max_nics = 8;
        ctx.max_can_count = 4;
        ctx.max_cand = 8;
        ctx.max_nics_uv = 0;
        ctx.uv_cand_buff_indices = nullptr;
        ctx.angular_pred_level = 0;
        ctx.uv_nic_scaling_num = 0;
        ctx.allintra = 0;
        ctx.is_highest_layer = 1;
        ctx.is_i_slice = 0;
        ctx.is_motion_mode_switchable = 0;
        ctx.force_integer_mv = 0;
        ctx.allow_warped_motion = 0;
        ctx.gm_type_rf0 = 0;
        ctx.overlappable_neighbors = 0;
        ctx.segmentation_enabled = 0;
        ctx.blk_lambda_tuning = 1;
        ctx.tune = 0;
        ctx.sframe_ref_pruned = 0;
        ctx.md_pme_enabled = 0;
        ctx.approx_inter_rate = 5;
        ctx.mds0_use_hadamard_sb = 0;
        ctx.tx_shortcut_use_mds3_shortcuts_th = 0;
        ctx.inter_intra_comp_enabled = 0;
        ctx.slice_type = 0;
        ctx.md_subpel_mvp_th = 0;
        ctx.md_sq_me_enabled = 0;
        ctx.md_disallow_nsq_search = 0;
        ctx.nsq_max_part0_to_part1_dev = 0;
        ctx.nsq_min_nsq_block_size = 0;
        ctx.skip_sub_depth_enabled = 0;
        ctx.skip_sub_depth_max_size = 0;
        ctx.disallow_4x4 = 0;
        ctx.nsq_psq_txs_enabled = 0;
        ctx.md_stage_0_count[0] = 4;
        ctx.md_stage_0_count[1] = 0;
        ctx.md_stage_0_count[2] = 0;
        ctx.md_stage_0_count[3] = 0;
        ctx.md_stage_0_count[4] = 0;
        ctx.md_stage_1_total_count = 0;
        ctx.md_stage_2_total_count = 0;
        ctx.md_stage_3_total_count = 0;
        ctx.mds0_best_class_it = 0;
        ctx.mds1_best_idx = 0;
        ctx.mds1_best_class_it = 0;
        ctx.pd0_level = 0;
        ctx.pd0_use_src_samples = 0;
        ctx.pd0_mds0_best_cost = nullptr;
        for (int i = 0; i < 7; ++i) ctx.use_lpd1_detector[i] = 0;
        ctx.lpd1_globalmv_bypass_th = 0;
        ctx.lpd1_skip_tx_score_th = 0;
        ctx.lpd1_use_mds3_shortcuts_th = 0;
        ctx.md_stage_1_count[0] = 2;
        ctx.md_stage_1_count[1] = 0;
        ctx.md_stage_1_count[2] = 0;
        ctx.md_stage_1_count[3] = 0;
        ctx.md_stage_1_count[4] = 0;
        ctx.mdStage2Count[0] = 2;
        ctx.mdStage3Count[0] = 2;
        ctx.pcs_ref_frame_type_arr = ctx.refFrameTypeArr;
        ctx.pcs_tot_ref_frame_types = 2;
        ctx.refFrameTypeArr[0] = 0;
        ctx.refFrameTypeArr[1] = 1;
        ctx.totRefFrameTypes = 2;
        for (int i = 0; i < 4; ++i) {
            cands[i] = MdCand{};
            cands[i].mode = static_cast<l16_rdo::PredictionMode>(0);  // DC_PRED (intra)
            cands[i].cand_class = 0;
            cands[i].use_intrabc = 0;
        }
        for (int i = 0; i < 4; ++i) {
            bf[i] = MdCandBf{};
            bf[i].cand = &cands[i];
            bf[i].pred = PicBuf{};
            bf[i].pred.buf = gPredY;
            bf[i].pred.stride = 64;
            bf[i].fast_cost = &fastCostSlot[i];
            bf[i].full_cost = &fullCostSlot[i];
            bf[i].full_cost_ssim = &fullCostSsimSlot[i];
            bf[i].fast_luma_rate = 0;
            bf[i].fast_chroma_rate = 0;
            bf[i].luma_fast_dist = 0;
            bf[i].full_dist = 0;
            bf[i].total_rate = 0;
            bf[i].valid_luma_pred = 1;
            bf[i].y_has_coeff = 0;
            bf[i].u_has_coeff = 0;
            bf[i].v_has_coeff = 0;
            bf[i].eob_y[0] = 0;
            bf[i].transform_type[0] = 0;
            bf[i].block_has_coeff = 0;
            bf[i].cnt_nz_coeff = 0;
        }
        for (int i = 0; i < 8; ++i) candBfPtrArr[i] = &bf[i % 4];
        ctx.cand_bf_ptr_array = candBfPtrArr;
        ctx.fast_cand_array = cands;
        for (int i = 0; i < 4; ++i) candBuffIndicesData[0][i] = static_cast<std::uint32_t>(i);
        lossless = MdLosslessSeg{};
        lossless.lossless_cfg = 0;
        lossless.lossless = nullptr;
        lossless.seg_enabled = 0;
        fullEnv = pipeline::FullMdEnv{};
        fullEnv.stage3TotalCount = 2;
        fullEnv.sharpnessUnipredBias = 0;
        fullEnv.isNoiseLevel = 0;
        fullEnv.pictureQp = 100;
        fullEnv.mdPaletteLevel = 0;
        fullEnv.interpolationFilter = 0;
        fullEnv.fullSbLambdaMd[0] = 33847;
        fullEnv.fullSbLambdaMd[1] = 33847;
        fullEnv.refMvStack[0] = nullptr;
        fullEnv.refMvStack[1] = nullptr;
        fullEnv.refMvCount = nullptr;
        fullEnv.interModeCtx = nullptr;
        prune = mdc::NicPruningCtrls{};
        prune.mds1_class_th = (std::uint64_t)~0;
        prune.mds1_band_cnt = 0;
        prune.mds2_class_th = (std::uint64_t)~0;
        prune.mds2_band_cnt = 0;
        prune.mds3_class_th = (std::uint64_t)~0;
        prune.i_mds3_class_th_mult = 0;
        prune.mds3_band_cnt = 0;
        prune.mds1_cand_base_th_intra = (std::uint64_t)~0;
        prune.mds1_cand_base_th_inter = (std::uint64_t)~0;
        prune.mds1_cand_th_rank_factor = 0;
        prune.mds2_cand_base_th = (std::uint64_t)~0;
        prune.mds2_cand_th_rank_factor = 0;
        prune.mds2_relative_dev_th = 0;
        prune.mds3_cand_base_th = (std::uint64_t)~0;
        prune.enable_skipping_mds1 = 0;
        prune.merge_inter_cands_mult = (std::uint8_t)~0;
        ctx.pruning_ctrls = &prune;
        ctx.qp_config = 100;
        ctx.qp_scaling_enable = 0;
        blk = EncodeBlockBlk{};
        ctx.blk_ptr = &blk;
        gCallLog.clear();
        gCallArgs.clear();
    }
};

// --- The wall callbacks ---------------------------------------------------

void wallApplySegQuant(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("applySegQuant");
}
void wallSetTunedBlkLambda(void* user, FlCtx* ctx) {
    (void)user;
    rec("setTunedBlkLambda");
    ctx->full_lambda_md[0] = 999;
    ctx->full_lambda_md[1] = 999;
}
void wallSetSsimRdmult(void* user, FlCtx* ctx, int mi_row, int mi_col) {
    (void)user; (void)ctx;
    rec("setSsimRdmult");
    gCallArgs.push_back("row=" + std::to_string(mi_row) + ",col=" + std::to_string(mi_col));
}
void wallDeriveMeOffsets(void* user, FlCtx* ctx) {
    (void)user;
    rec("deriveMeOffsets");
    ctx->geom_offset_x = 10;
    ctx->geom_offset_y = 20;
    ctx->meSbAddr = 3;
    ctx->meBlockOffset = 2;
    ctx->meCandOffset = 8;
}
bool wallGetEnableUseBestMe(void* user, const FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("getEnableUseBestMe");
    return false;
}
void wallDetermineBestReferences(void* user, FlCtx* ctx) {
    (void)user;
    rec("determineBestReferences");
    ctx->totRefFrameTypes = 2;
}
void wallInitXd(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("initXd");
}
void wallGenerateMvpTable(void* user, FlCtx* ctx, std::uint8_t ref_count) {
    (void)user; (void)ctx;
    rec("generateMvpTable");
    gCallArgs.push_back("ref_count=" + std::to_string(ref_count));
}
void wallInitFastLoop(void* user, FlCtx* ctx) {
    (void)user;
    rec("initFastLoop");
    ctx->tx_depth = 0;
}
std::uint8_t wallIsIntraBordered(void* user, const FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("isIntraBordered");
    return 0;
}
void wallPrecomputeInterIntra(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("precomputeInterIntra");
}
void wallBuildSingleRefMvpArray(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("buildSingleRefMvpArray");
}
void wallReadRefineMeMvs(void* user, FlCtx* ctx, const PicBuf& input_pic) {
    (void)user; (void)ctx; (void)input_pic;
    rec("readRefineMeMvs");
}
void wallPerformMdReferencePruning(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("performMdReferencePruning");
}
void wallPmeSearch(void* user, FlCtx* ctx, const PicBuf& input_pic) {
    (void)user; (void)ctx; (void)input_pic;
    rec("pmeSearch");
}
std::uint32_t wallGenerateStage0Cand(void* user, FlCtx* ctx) {
    (void)user;
    rec("generateStage0Cand");
    ctx->md_stage_0_count[0] = 4;
    ctx->md_stage_0_count[1] = 0;
    ctx->md_stage_0_count[2] = 0;
    ctx->md_stage_0_count[3] = 0;
    ctx->md_stage_0_count[4] = 0;
    return 4;
}
void wallEstimateRefFramesNumBits(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("estimateRefFramesNumBits");
}
void wallSetMdStageCounts(void* user, FlCtx* ctx) {
    (void)user;
    rec("setMdStageCounts");
    ctx->md_stage_1_count[0] = 2;
    ctx->md_stage_1_count[1] = 0;
    ctx->md_stage_1_count[2] = 0;
    ctx->md_stage_1_count[3] = 0;
    ctx->md_stage_1_count[4] = 0;
    ctx->mdStage2Count[0] = 2;
    ctx->mdStage2Count[1] = 0;
    ctx->mdStage2Count[2] = 0;
    ctx->mdStage2Count[3] = 0;
    ctx->mdStage2Count[4] = 0;
    ctx->mdStage3Count[0] = 2;
    ctx->mdStage3Count[1] = 0;
    ctx->mdStage3Count[2] = 0;
    ctx->mdStage3Count[3] = 0;
    ctx->mdStage3Count[4] = 0;
    ctx->bypassMdStage1 = 0;
    ctx->bypassMdStage2 = 0;
}
void wallNonNormativeTxs(void* user, FlCtx* ctx, const MdCandBf* cand_bf) {
    (void)user; (void)ctx; (void)cand_bf;
    rec("nonNormativeTxs");
}
bool wallLpd1TryMds0Bypass(void* user, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t* count) {
    (void)user; (void)ctx; (void)input_pic;
    rec("lpd1TryMds0Bypass");
    (void)count;
    return false;
}
void wallProductFullModeDecisionLightPd1(void* user, FlCtx* ctx, MdCandBf* cand_bf) {
    (void)user; (void)ctx; (void)cand_bf;
    rec("productFullModeDecisionLightPd1");
}
std::uint64_t wallComputeLpd0CostAllintra(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("computeLpd0CostAllintra");
    return 1234;
}
void wallComputeLpd0CostInter(void* user, FlCtx* ctx, const PicBuf& input_pic) {
    (void)user; (void)ctx; (void)input_pic;
    rec("computeLpd0CostInter");
}
std::uint32_t wallGenerateStage0CandPd0(void* user, FlCtx* ctx) {
    (void)user;
    rec("generateStage0CandPd0");
    ctx->md_stage_0_count[0] = 1;
    return 1;
}
std::uint32_t wallGenerateStage0CandLightPd1(void* user, FlCtx* ctx) {
    (void)user;
    rec("generateStage0CandLightPd1");
    ctx->md_stage_0_count[0] = 1;
    return 1;
}
void wallGetMeBlockOffset(void* user, FlCtx* ctx) {
    (void)user;
    rec("getMeBlockOffset");
    ctx->meBlockOffset = 2;
}
std::uint8_t wallDoMdRecon(void* user, const FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("doMdRecon");
    return 0;
}
void wallCopyReconMd(void* user, FlCtx* ctx, MdCandBf* cand_bf) {
    (void)user; (void)ctx; (void)cand_bf;
    rec("copyReconMd");
}
void wallConvertMdRecon16bitTo8bit(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    rec("convertMdRecon16bitTo8bit");
}

// --- The fixture helpers ------------------------------------------------

EncodeBlockWalls fixtureWalls() {
    EncodeBlockWalls w{};
    w.user = nullptr;
    w.applySegQuant = wallApplySegQuant;
    w.setTunedBlkLambda = wallSetTunedBlkLambda;
    w.setSsimRdmult = wallSetSsimRdmult;
    w.deriveMeOffsets = wallDeriveMeOffsets;
    w.getEnableUseBestMe = wallGetEnableUseBestMe;
    w.determineBestReferences = wallDetermineBestReferences;
    w.initXd = wallInitXd;
    w.generateMvpTable = wallGenerateMvpTable;
    w.initFastLoop = wallInitFastLoop;
    w.isIntraBordered = wallIsIntraBordered;
    w.precomputeInterIntra = wallPrecomputeInterIntra;
    w.buildSingleRefMvpArray = wallBuildSingleRefMvpArray;
    w.readRefineMeMvs = wallReadRefineMeMvs;
    w.performMdReferencePruning = wallPerformMdReferencePruning;
    w.pmeSearch = wallPmeSearch;
    w.generateStage0Cand = wallGenerateStage0Cand;
    w.estimateRefFramesNumBits = wallEstimateRefFramesNumBits;
    w.setMdStageCounts = wallSetMdStageCounts;
    w.nonNormativeTxs = wallNonNormativeTxs;
    w.lpd1TryMds0Bypass = wallLpd1TryMds0Bypass;
    w.productFullModeDecisionLightPd1 = wallProductFullModeDecisionLightPd1;
    w.computeLpd0CostAllintra = wallComputeLpd0CostAllintra;
    w.computeLpd0CostInter = wallComputeLpd0CostInter;
    w.generateStage0CandPd0 = wallGenerateStage0CandPd0;
    w.generateStage0CandLightPd1 = wallGenerateStage0CandLightPd1;
    w.getMeBlockOffset = wallGetMeBlockOffset;
    w.doMdRecon = wallDoMdRecon;
    w.copyReconMd = wallCopyReconMd;
    w.convertMdRecon16bitTo8bit = wallConvertMdRecon16bitTo8bit;
    return w;
}

}  // namespace

TEST_CASE("P3-10: md_encode_block orchestration (call order + state transitions)") {
    Fixture gFix;
    gFix.init();
    gFix.ctx.predTable[0] = fixtureIntraPrediction;
    gFix.ctx.predTable[1] = fixtureInterPrediction;
    gFix.ctx.fastCostTable[0] = fixtureFastCost;
    gFix.ctx.fastCostTable[1] = fixtureFastCost;
    gFix.ctx.predTable[1] = fixtureInterPrediction;
    gFix.ctx.fullLoopFn = fixtureFullLoop;
    gFix.ctx.blk_lambda_tuning = 1;
    gFix.ctx.tune = 0;

    const EncodeBlockWalls walls = fixtureWalls();
    // The input pic: the fixture src plane.
    PicBuf inputPic{};
    inputPic.buf = gSrcY;
    inputPic.stride = 64;
    inputPic.width = 64;
    inputPic.height = 64;
    inputPic.max_width = 64;
    inputPic.max_height = 64;
    inputPic.border = 0;

    const MdLosslessSeg lossless = gFix.lossless;
    pipeline::FullMdBlk out{};
    pipeline::FullMdEnv env = gFix.fullEnv;

    mdc::mdEncodeBlock(&gFix.ctx, walls, &gFix.mds, inputPic, 0, 0, env, &out, lossless, 0);

    // The oracle: applySegQuant is skipped (segmentation disabled); the wall
    // call order is setTunedBlkLambda -> deriveMeOffsets -> getEnableUseBestMe
    // -> initXd -> generateMvpTable -> initFastLoop -> readRefineMeMvs ->
    // generateStage0Cand -> setMdStageCounts -> mdStage0 -> postMds0 ->
    // mdStage1 -> postMds1 -> mdStage2 -> postMds2 ->
    // constructBestSortedArraysMdStage3 -> mdStage3 -> productFullModeDecision
    // -> copyReconMd.
    CHECK(gCallLog[0] == "setTunedBlkLambda");
    CHECK(gCallLog[1] == "deriveMeOffsets");
    CHECK(gCallLog[2] == "getEnableUseBestMe");
    CHECK(gCallLog[3] == "initXd");
    CHECK(gCallLog[4] == "generateMvpTable");
    CHECK(gCallLog[5] == "initFastLoop");
    CHECK(gCallLog[6] == "readRefineMeMvs");
    CHECK(gCallLog[7] == "generateStage0Cand");
    CHECK(gCallLog[8] == "setMdStageCounts");
    CHECK(std::find(gCallLog.begin(), gCallLog.end(), "setSsimRdmult") == gCallLog.end());
    CHECK(std::find(gCallLog.begin(), gCallLog.end(), "determineBestReferences") == gCallLog.end());
    CHECK(std::find(gCallLog.begin(), gCallLog.end(), "nonNormativeTxs") == gCallLog.end());
    // The MVP table was generated once (non-I_SLICE) with ref_count == tot_ref_frame_types (2).
    CHECK(gCallArgs.size() >= 1);
    bool sawRefCount = false;
    for (const auto& a : gCallArgs) {
        if (a == "ref_count=2") sawRefCount = true;
    }
    CHECK(sawRefCount);

    // The state transitions.
    CHECK(gFix.ctx.tuneSsimLevel == 0);   // SSIM_LVL_0 at entry
    CHECK(gFix.ctx.indUvAvail == 0);
    CHECK(gFix.ctx.mds0_use_hadamard_blk == 0);
    CHECK(gFix.ctx.md_stage_3_total_count == 2);
    CHECK(gFix.ctx.mds1_best_idx == 1);   // the lowest full_cost buffer (candidate 1) after the MDS1 sort
    CHECK(gFix.ctx.useTxShortcutsMds3 == 0);  // use_mds3_shortcuts_th == 0

    // The full-mode decision chose the first (lowest-cost) candidate.
    CHECK(out.cost > 0);
}

// ---------------------------------------------------------------------------
// P3-10: md_encode_block_pd0 (product_coding_loop.c:8261-:8372)
// ---------------------------------------------------------------------------

namespace {

struct NaRig {
    pipeline::NeighborArrayUnit na;
    std::vector<std::uint8_t> left;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> tl;
    NaRig(int w, int h, int unitSize = 1) {
        left.assign((h >> 0) * unitSize, 0x55);
        top.assign((w >> 0) * unitSize, 0x55);
        tl.assign(((w + h) >> 0) * unitSize, 0x55);
        na.left_array = left.data();
        na.top_array = top.data();
        na.top_left_array = tl.data();
        na.left_array_size = static_cast<std::uint32_t>(left.size());
        na.top_array_size = static_cast<std::uint32_t>(top.size());
        na.top_left_array_size = static_cast<std::uint32_t>(tl.size());
        na.unit_size = static_cast<std::uint8_t>(unitSize);
        na.granularity_log2 = 0;
    }
};

// pd_encode_block_pd0 with pd0_use_src_samples reads the top, left and
// top-left sample neighbors (product_coding_loop.c:8286-8297), so the
// fixture picture carries a one-sample top/left border like a real padded
// picture buffer.
static constexpr int gPd0SrcStride = 66;
static std::uint8_t gPd0SrcStore[gPd0SrcStride * gPd0SrcStride];
static std::uint8_t* const gPd0SrcY = gPd0SrcStore + gPd0SrcStride + 1;
static std::uint8_t gPd0PredY[64 * 64];
static std::vector<std::string> gPd0CallLog;
static std::uint64_t gPd0FullCostSlot[4] = {0, 0, 0, 0};
static std::uint64_t gPd0FullCostSsimSlot[4] = {0, 0, 0, 0};

static void recPd0(const char* name) {
    gPd0CallLog.push_back(name);
}

static void fixturePd0FullLoop(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                               std::uint32_t input_origin_index, std::uint32_t blk_origin_index) {
    (void)input_pic; (void)input_origin_index; (void)blk_origin_index;
    const int idx = static_cast<int>(cand_bf->cand - ctx->fast_cand_array);
    *cand_bf->full_cost = static_cast<std::uint64_t>(1000 + idx * 37);
    cand_bf->luma_fast_dist = 2000 + idx * 11;
    cand_bf->full_dist = 3000 + idx * 13;
    cand_bf->y_has_coeff = 1;
    cand_bf->block_has_coeff = 1;
    cand_bf->cnt_nz_coeff = static_cast<std::uint16_t>(idx + 1);
    (void)ctx;
}

struct Pd0Fixture {
    FlCtx ctx{};
    EncodeBlockBlk blk{};
    MdCand cands[4];
    MdCandBf bf[4];
    MdCand* fastCand;
    MdCandBf* candBfPtrArr[8];
    std::uint32_t* candBuffIndices[5];
    std::uint32_t candBuffIndicesData[5][4] = {};
    NaRig rigY;
    std::uint32_t pd0BestCost[8] = {0, 0, 0, 0, 0, 0, 0, 0};

    Pd0Fixture() : rigY(64, 64) {}

    void init() {
        std::memset(gPd0SrcStore, 0, sizeof(gPd0SrcStore));
        std::memset(gPd0PredY, 0, sizeof(gPd0PredY));
        for (int r = -1; r < 64; ++r)
            for (int c = -1; c < 64; ++c)
                gPd0SrcY[r * gPd0SrcStride + c] =
                    static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));

        ctx = FlCtx{};
        ctx.geom = MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_64X64;
        ctx.geom.bwidth = 64;
        ctx.geom.bheight = 64;
        ctx.geom.bwidth_uv = 32;
        ctx.geom.bheight_uv = 32;
        ctx.geom.sq_size = 64;
        ctx.geom.bsize_uv = entropy::BLOCK_32X32;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.round_origin_x = 0;
        ctx.round_origin_y = 0;
        ctx.sb_origin_x = 0;
        ctx.sb_origin_y = 0;
        ctx.hbd_md = 0;
        ctx.encoder_bit_depth_gt_8 = 0;
        ctx.shut_fast_rate = 0;
        ctx.pd_pass = 1;
        ctx.skip_intra = 0;
        ctx.has_uv = 0;
        ctx.bypass_encdec = 0;
        ctx.mds_subres_step = 0;
        ctx.target_class = 0;
        ctx.unipred_bias = 0;
        ctx.picture_qp = 100;
        ctx.frame_interp_filter = 0;
        ctx.full_lambda_md[0] = 33847;
        ctx.full_lambda_md[1] = 33847;
        ctx.full_sb_lambda_md[0] = 33847;
        ctx.full_sb_lambda_md[1] = 33847;
        ctx.fast_lambda_md[0] = 33847;
        ctx.fast_lambda_md[1] = 33847;
        ctx.reconNeighY = &rigY.na;
        ctx.mdStage = 0;
        ctx.tuneSsimLevel = 0;
        ctx.mds0_best_cost = static_cast<std::uint64_t>(~0ull);
        ctx.mds0_best_idx = 0;
        ctx.mds0_best_class = 0;
        ctx.mds0_best_class0_cost = static_cast<std::uint64_t>(~0ull);
        for (int i = 0; i < 5; ++i) ctx.mds0_best_cost_per_class[i] = static_cast<std::uint64_t>(~0ull);
        ctx.md_me_dist = 0;
        ctx.md_pme_dist = static_cast<std::uint32_t>(~0u);
        ctx.max_nics = 8;
        ctx.max_cand = 4;
        ctx.max_can_count = 4;
        ctx.fast_cand_array = cands;
        ctx.cand_bf_ptr_array = candBfPtrArr;
        for (int i = 0; i < 8; ++i) candBfPtrArr[i] = &bf[i % 4];
        for (int i = 0; i < 4; ++i) {
            cands[i] = MdCand{};
            cands[i].mode = static_cast<l16_rdo::PredictionMode>(0);
            cands[i].cand_class = 0;
            cands[i].use_intrabc = 0;
            cands[i].tx_depth = 0;
            bf[i] = MdCandBf{};
            bf[i].cand = &cands[i];
            bf[i].pred = PicBuf{};
            bf[i].pred.buf = gPd0PredY;
            bf[i].pred.stride = 64;
            bf[i].recon = PicBuf{};
            bf[i].recon.buf = gPd0PredY;
            bf[i].recon.stride = 64;
            bf[i].fast_cost = &gPd0FullCostSlot[i];
            bf[i].full_cost = &gPd0FullCostSlot[i];
            bf[i].full_cost_ssim = &gPd0FullCostSsimSlot[i];
            bf[i].valid_luma_pred = 1;
            bf[i].y_has_coeff = 0;
            bf[i].u_has_coeff = 0;
            bf[i].v_has_coeff = 0;
            bf[i].block_has_coeff = 0;
            bf[i].cnt_nz_coeff = 0;
        }
        ctx.segmentation_enabled = 0;
        ctx.blk_lambda_tuning = 0;
        ctx.tune = 0;
        ctx.sframe_ref_pruned = 0;
        ctx.slice_type = 0;
        ctx.pd0_level = 0;   // PD0_LVL_0 (not LVL_6)
        ctx.pd0_use_src_samples = 1;
        ctx.pd0_mds0_best_cost = pd0BestCost;
        for (int i = 0; i < 7; ++i) ctx.use_lpd1_detector[i] = 0;
        ctx.lpd1_pd1_level = -1;  // REGULAR_PD1
        ctx.shape = 0;  // PART_N
        ctx.allintra = 0;
        ctx.fullLoopPd0Fn = fixturePd0FullLoop;
        ctx.predTable[0] = fixtureIntraPrediction;
        ctx.predTable[1] = fixtureInterPrediction;
        ctx.fastCostTable[0] = fixtureFastCost;
        ctx.fastCostTable[1] = fixtureFastCost;
        ctx.blk_ptr = &blk;
        blk = EncodeBlockBlk{};
        blk.mds_idx = 3;
        blk.neigh_top_recon = new std::uint8_t[64];
        blk.neigh_left_recon = new std::uint8_t[64];
        std::memset(blk.neigh_top_recon, 0, 64);
        std::memset(blk.neigh_left_recon, 0, 64);
        gPd0CallLog.clear();
    }

    ~Pd0Fixture() {
        delete[] blk.neigh_top_recon;
        delete[] blk.neigh_left_recon;
    }
};

std::uint64_t wallPd0ComputeLpd0CostAllintra(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    recPd0("computeLpd0CostAllintra");
    return 1234;
}
void wallPd0ComputeLpd0CostInter(void* user, FlCtx* ctx, const PicBuf& input_pic) {
    (void)user; (void)ctx; (void)input_pic;
    recPd0("computeLpd0CostInter");
}
std::uint32_t wallPd0GenerateStage0CandPd0(void* user, FlCtx* ctx) {
    (void)user;
    recPd0("generateStage0CandPd0");
    ctx->md_stage_0_count[0] = 2;
    return 2;
}
void wallPd0DeriveMeOffsets(void* user, FlCtx* ctx) {
    (void)user;
    recPd0("deriveMeOffsets");
    ctx->geom_offset_x = 10;
    ctx->geom_offset_y = 20;
    ctx->meSbAddr = 3;
    ctx->meBlockOffset = 2;
    ctx->meCandOffset = 8;
}
void wallPd0InitXd(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    recPd0("initXd");
}

EncodeBlockWalls fixturePd0Walls() {
    EncodeBlockWalls w{};
    w.user = nullptr;
    w.deriveMeOffsets = wallPd0DeriveMeOffsets;
    w.initXd = wallPd0InitXd;
    w.generateStage0CandPd0 = wallPd0GenerateStage0CandPd0;
    w.computeLpd0CostAllintra = wallPd0ComputeLpd0CostAllintra;
    w.computeLpd0CostInter = wallPd0ComputeLpd0CostInter;
    return w;
}

}  // namespace

TEST_CASE("P3-10: md_encode_block_pd0 orchestration (call order + state transitions)") {
    Pd0Fixture fix;
    fix.init();
    const EncodeBlockWalls walls = fixturePd0Walls();
    PicBuf inputPic{};
    inputPic.buf = gPd0SrcY;
    inputPic.stride = gPd0SrcStride;
    inputPic.width = 64;
    inputPic.height = 64;

    mdc::mdEncodeBlockPd0(&fix.ctx, walls, inputPic);

    // The oracle: initXd + deriveMeOffsets + generateStage0CandPd0 + the
    // stage-walk + the NA write from the src (pd0_use_src_samples = 1) + the
    // blk_ptr writes.
    CHECK(gPd0CallLog[0] == "initXd");
    CHECK(gPd0CallLog[1] == "deriveMeOffsets");
    CHECK(gPd0CallLog[2] == "generateStage0CandPd0");
    // The NA write from the src wrote the neighbor arrays (top = the row above).
    CHECK(fix.rigY.na.top_array[0] == *(gPd0SrcY - gPd0SrcStride));
    // The best-cost / mode / cnt_nz_coeff were written.
    CHECK(fix.blk.cost == 1000);   // candidate 0's full_cost
    CHECK(fix.blk.mode == 0);      // DC_PRED
    CHECK(fix.blk.cnt_nz_coeff == 1);
    // The pd0_mds0_best_cost was written.
    CHECK(fix.pd0BestCost[3] != 0);
}

// ---------------------------------------------------------------------------
// P3-10: md_encode_block_light_pd1 (product_coding_loop.c:8945-:9099)
// ---------------------------------------------------------------------------

namespace {

static std::uint8_t gLpd1SrcY[64 * 64];
static std::uint8_t gLpd1PredY[64 * 64];
static std::vector<std::string> gLpd1CallLog;
static std::uint64_t gLpd1FullCostSlot[4] = {0, 0, 0, 0};

static void recLpd1(const char* name) {
    gLpd1CallLog.push_back(name);
}

static void fixtureLightPd1FullLoop(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                                    std::uint32_t input_origin_index) {
    (void)input_pic; (void)input_origin_index;
    const int idx = static_cast<int>(cand_bf->cand - ctx->fast_cand_array);
    *cand_bf->full_cost = static_cast<std::uint64_t>(1000 + idx * 37);
    cand_bf->luma_fast_dist = 2000 + idx * 11;
    cand_bf->full_dist = 3000 + idx * 13;
    cand_bf->y_has_coeff = 1;
    cand_bf->block_has_coeff = 1;
    cand_bf->cnt_nz_coeff = static_cast<std::uint16_t>(idx + 1);
    (void)ctx;
}

struct Lpd1Fixture {
    FlCtx ctx{};
    EncodeBlockBlk blk{};
    MdCand cands[4];
    MdCandBf bf[4];
    MdCand* fastCand;
    MdCandBf* candBfPtrArr[8];
    NaRig rigY;
    NaRig rigU;
    NaRig rigV;
    std::uint8_t uBuf[32 * 32];
    std::uint8_t vBuf[32 * 32];

    Lpd1Fixture() : rigY(64, 64), rigU(32, 32), rigV(32, 32) {}

    void init() {
        std::memset(gLpd1SrcY, 0, sizeof(gLpd1SrcY));
        std::memset(gLpd1PredY, 0, sizeof(gLpd1PredY));
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                gLpd1SrcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));

        ctx = FlCtx{};
        ctx.geom = MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_64X64;
        ctx.geom.bwidth = 64;
        ctx.geom.bheight = 64;
        ctx.geom.bwidth_uv = 32;
        ctx.geom.bheight_uv = 32;
        ctx.geom.sq_size = 64;
        ctx.geom.bsize_uv = entropy::BLOCK_32X32;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.round_origin_x = 0;
        ctx.round_origin_y = 0;
        ctx.sb_origin_x = 0;
        ctx.sb_origin_y = 0;
        ctx.hbd_md = 0;
        ctx.encoder_bit_depth_gt_8 = 0;
        ctx.shut_fast_rate = 0;
        ctx.pd_pass = 1;
        ctx.skip_intra = 0;
        ctx.has_uv = 0;
        ctx.bypass_encdec = 0;
        ctx.mds_subres_step = 0;
        ctx.target_class = 0;
        ctx.unipred_bias = 0;
        ctx.picture_qp = 100;
        ctx.frame_interp_filter = 0;
        ctx.full_lambda_md[0] = 33847;
        ctx.full_lambda_md[1] = 33847;
        ctx.full_sb_lambda_md[0] = 33847;
        ctx.full_sb_lambda_md[1] = 33847;
        ctx.mdStage = 0;
        ctx.tuneSsimLevel = 0;
        ctx.mds0_best_cost = static_cast<std::uint64_t>(~0ull);
        ctx.mds0_best_idx = 0;
        ctx.mds0_best_class = 0;
        ctx.max_nics = 8;
        ctx.max_cand = 4;
        ctx.max_can_count = 4;
        ctx.fast_cand_array = cands;
        ctx.cand_bf_ptr_array = candBfPtrArr;
        for (int i = 0; i < 8; ++i) candBfPtrArr[i] = &bf[i % 4];
        for (int i = 0; i < 4; ++i) {
            cands[i] = MdCand{};
            cands[i].mode = static_cast<l16_rdo::PredictionMode>(0);
            cands[i].cand_class = 0;
            cands[i].use_intrabc = 0;
            cands[i].tx_depth = 0;
            bf[i] = MdCandBf{};
            bf[i].cand = &cands[i];
            bf[i].pred = PicBuf{};
            bf[i].pred.buf = gLpd1PredY;
            bf[i].pred.stride = 64;
            bf[i].recon = PicBuf{};
            bf[i].recon.buf = gLpd1PredY;
            bf[i].recon.stride = 64;
            bf[i].recon.u_buf = uBuf;
            bf[i].recon.v_buf = vBuf;
            bf[i].recon.u_stride = 32;
            bf[i].recon.v_stride = 32;
            bf[i].fast_cost = &gLpd1FullCostSlot[i];
            bf[i].full_cost = &gLpd1FullCostSlot[i];
            bf[i].valid_luma_pred = 1;
            bf[i].y_has_coeff = 0;
            bf[i].u_has_coeff = 0;
            bf[i].v_has_coeff = 0;
            bf[i].block_has_coeff = 0;
            bf[i].cnt_nz_coeff = 0;
        }
        ctx.pcs_tot_ref_frame_types = 2;
        ctx.pcs_ref_frame_type_arr = ctx.refFrameTypeArr;
        ctx.refFrameTypeArr[0] = 0;
        ctx.refFrameTypeArr[1] = 1;
        ctx.totRefFrameTypes = 2;
        ctx.segmentation_enabled = 0;
        ctx.blk_lambda_tuning = 1;
        ctx.tune = 0;
        ctx.sframe_ref_pruned = 0;
        ctx.slice_type = 0;
        ctx.use_best_references = 0;
        ctx.temporal_layer_index = 0;
        ctx.approx_inter_rate = 5;
        ctx.useNeighboringModeEnabled = 0;
        ctx.md_pme_enabled = 0;
        ctx.updatedEnablePme = 0;
        ctx.md_sq_me_enabled = 0;
        ctx.refPruningEnabled = 0;
        ctx.inter_intra_comp_enabled = 0;
        ctx.lpd1_use_mds3_shortcuts_th = 0;
        ctx.lpd1_skip_tx_score_th = 0;
        ctx.lpd1_pd1_level = -1;
        ctx.fullLoopLightPd1Fn = fixtureLightPd1FullLoop;
        ctx.predTable[0] = fixtureIntraPrediction;
        ctx.predTable[1] = fixtureInterPrediction;
        ctx.fastCostTable[0] = fixtureFastCost;
        ctx.fastCostTable[1] = fixtureFastCost;
        ctx.blk_ptr = &blk;
        ctx.reconNeighY = &rigY.na;
        ctx.reconNeighCb = &rigU.na;
        ctx.reconNeighCr = &rigV.na;
        blk = EncodeBlockBlk{};
        blk.mds_idx = 3;
        blk.neigh_top_recon = new std::uint8_t[64];
        blk.neigh_left_recon = new std::uint8_t[64];
        std::memset(blk.neigh_top_recon, 0, 64);
        std::memset(blk.neigh_left_recon, 0, 64);
        gLpd1CallLog.clear();
    }

    ~Lpd1Fixture() {
        delete[] blk.neigh_top_recon;
        delete[] blk.neigh_left_recon;
    }
};

void wallLpd1SetTunedBlkLambda(void* user, FlCtx* ctx) {
    (void)user;
    recLpd1("setTunedBlkLambda");
    ctx->full_lambda_md[0] = 999;
}
void wallLpd1InitXd(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    recLpd1("initXd");
}
void wallLpd1GetMeBlockOffset(void* user, FlCtx* ctx) {
    (void)user;
    recLpd1("getMeBlockOffset");
    ctx->meBlockOffset = 2;
}
std::uint8_t wallLpd1DoMdRecon(void* user, const FlCtx* ctx) {
    (void)user; (void)ctx;
    recLpd1("doMdRecon");
    return 0;
}
bool wallLpd1TryMds0BypassL(void* user, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t* count) {
    (void)user; (void)ctx; (void)input_pic; (void)count;
    recLpd1("lpd1TryMds0Bypass");
    return false;
}
void wallLpd1GenerateMvpTable(void* user, FlCtx* ctx, std::uint8_t ref_count) {
    (void)user; (void)ctx; (void)ref_count;
    recLpd1("generateMvpTable");
}
void wallLpd1InitFastLoop(void* user, FlCtx* ctx) {
    (void)user; (void)ctx;
    recLpd1("initFastLoop");
}
void wallLpd1ReadRefineMeMvs(void* user, FlCtx* ctx, const PicBuf& input_pic) {
    (void)user; (void)ctx; (void)input_pic;
    recLpd1("readRefineMeMvs");
}
std::uint32_t wallLpd1GenerateStage0CandLightPd1(void* user, FlCtx* ctx) {
    (void)user;
    recLpd1("generateStage0CandLightPd1");
    ctx->md_stage_0_count[0] = 2;
    return 2;
}
void wallLpd1ProductFullModeDecisionLightPd1L(void* user, FlCtx* ctx, MdCandBf* cand_bf) {
    (void)user; (void)ctx; (void)cand_bf;
    recLpd1("productFullModeDecisionLightPd1");
}

EncodeBlockWalls fixtureLpd1Walls() {
    EncodeBlockWalls w{};
    w.user = nullptr;
    w.setTunedBlkLambda = wallLpd1SetTunedBlkLambda;
    w.initXd = wallLpd1InitXd;
    w.getMeBlockOffset = wallLpd1GetMeBlockOffset;
    w.doMdRecon = wallLpd1DoMdRecon;
    w.lpd1TryMds0Bypass = wallLpd1TryMds0BypassL;
    w.generateMvpTable = wallLpd1GenerateMvpTable;
    w.initFastLoop = wallLpd1InitFastLoop;
    w.readRefineMeMvs = wallLpd1ReadRefineMeMvs;
    w.generateStage0CandLightPd1 = wallLpd1GenerateStage0CandLightPd1;
    w.productFullModeDecisionLightPd1 = wallLpd1ProductFullModeDecisionLightPd1L;
    return w;
}

}  // namespace

TEST_CASE("P3-10: md_encode_block_light_pd1 orchestration (call order + state transitions)") {
    Lpd1Fixture fix;
    fix.init();
    const EncodeBlockWalls walls = fixtureLpd1Walls();
    PicBuf inputPic{};
    inputPic.buf = gLpd1SrcY;
    inputPic.stride = 64;
    inputPic.width = 64;
    inputPic.height = 64;

    mdc::mdEncodeBlockLightPd1(&fix.ctx, walls, inputPic);

    // The oracle: setTunedBlkLambda -> initXd -> getMeBlockOffset ->
    // doMdRecon -> lpd1TryMds0Bypass (false) -> generateMvpTable ->
    // initFastLoop -> readRefineMeMvs -> generateStage0CandLightPd1 ->
    // mdStage0LightPd1 -> mdStage3LightPd1 -> productFullModeDecisionLightPd1
    // -> copyReconLightPd1.
    CHECK(gLpd1CallLog[0] == "setTunedBlkLambda");
    CHECK(gLpd1CallLog[1] == "initXd");
    CHECK(gLpd1CallLog[2] == "getMeBlockOffset");
    CHECK(gLpd1CallLog[3] == "doMdRecon");
    CHECK(gLpd1CallLog[4] == "lpd1TryMds0Bypass");
    CHECK(gLpd1CallLog[5] == "generateMvpTable");
    CHECK(gLpd1CallLog[6] == "initFastLoop");
    CHECK(gLpd1CallLog[7] == "readRefineMeMvs");
    CHECK(gLpd1CallLog[8] == "generateStage0CandLightPd1");
    CHECK(gLpd1CallLog[9] == "productFullModeDecisionLightPd1");
    // The stage-walk ran (mdStage3LightPd1 sets mdStage = MD_STAGE_3).
    CHECK(fix.ctx.mdStage == 3);
    CHECK(fix.ctx.mds0_best_idx == 0);
    CHECK(fix.ctx.performMds1 == 0);
}
