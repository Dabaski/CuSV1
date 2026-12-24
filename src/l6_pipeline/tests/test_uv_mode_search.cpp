// P4-uv-mode slice 1: the search_best_mds3_uv_mode span
// (product_coding_loop.c:7248-:7430), 1:1-ported by searchBestMds3UvMode in
// md_core.{h,cpp}. The test pins the ORCHESTRATION (candidate injection,
// dedup, full-loop walk, best-mode selection) against a hand-transcribed
// oracle of the reference flow. The full-loop / prediction / residual /
// rate leaves are the landed, already-ported surfaces (the fixture shims
// stand in for the transform/quantize/recon leaves, identical to
// test_p3_4_full_loop.cpp). The intra-uv fast rate is a deterministic
// test-local stub.
#include <doctest.h>

#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "md_cfl.h"
#include "src_ops.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using namespace l16_rdo;
namespace mdc = pipeline::mdc;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;
using pipeline::mdc::MdLosslessSeg;

constexpr int kMaxCand = 80;

// ---------------------------------------------------------------------------
// Fixture buffers (shared across injected candidates - the P3-4 pattern; the
// span captures each candidate's coeff_rate/distortion immediately after its
// full loop, before the next candidate overwrites the buffers).
// ---------------------------------------------------------------------------
static std::uint8_t gSrcU[16 * 32];
static std::uint8_t gSrcV[16 * 32];
static std::uint8_t gPredU[16 * 16];
static std::uint8_t gPredV[16 * 16];
static std::int16_t gResU[16 * 16];
static std::int16_t gResV[16 * 16];
static std::uint8_t gReconU[16 * 16];
static std::uint8_t gReconV[16 * 16];
static std::int32_t gQuantU[16 * 16];
static std::int32_t gQuantV[16 * 16];
static std::int32_t gRecCoeffU[16 * 16];
static std::int32_t gRecCoeffV[16 * 16];
static std::int32_t gTxCoeffU[16 * 16];
static std::int32_t gTxCoeffV[16 * 16];

// Fixture shims: identical formulas to test_p3_4_full_loop.cpp.
static void fixtureEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride,
                           std::int32_t* coeff, int txSize, int bitDepth, int txType, int planeType,
                           int pfShape, std::uint64_t* threeQuadEnergy) {
    (void)user; (void)bitDepth; (void)txType; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            coeff[r * w + c] = static_cast<std::int32_t>(residual[r * residualStride + c]) * 8;
    *threeQuadEnergy = 0;
}
static std::uint8_t fixtureQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant,
                                    std::int32_t* recon, std::uint32_t qindex, std::int32_t segQp,
                                    int txSize, std::uint16_t* eob, int componentType, int bitDepth,
                                    int txType, std::int16_t txbSkip, std::int16_t dcSign,
                                    int predMode, std::uint32_t lambda, bool isEncodePass) {
    (void)user; (void)qindex; (void)segQp; (void)componentType; (void)bitDepth; (void)txbSkip;
    (void)dcSign; (void)predMode; (void)lambda; (void)isEncodePass;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    const int n = w * h;
    const std::int16_t* scan = getScanOrder(txSize, txType).scan;
    for (int i = 0; i < n; ++i) {
        const int q = (i == 0) ? 93 : 112;
        const std::int32_t qc = coeff[i] / q;
        quant[i] = qc;
        recon[i] = qc * q;
    }
    std::uint16_t e = 0;
    for (int i = 0; i < n; ++i) {
        if (quant[scan[i]] != 0) e = static_cast<std::uint16_t>(i + 1);
    }
    *eob = e;
    return 0;
}
static void fixtureInvRecon(void* user, const std::int32_t* recCoeff, std::uint32_t coeffOffset,
                           std::uint8_t* pred, std::uint32_t predOffset, std::uint32_t predStride,
                           std::uint8_t* rec, std::uint32_t recOffset, std::uint32_t recStride,
                           bool hbd, int txSize, int txType, int planeType, std::uint32_t eob) {
    (void)user; (void)hbd; (void)txType; (void)planeType; (void)eob;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r) {
        for (int c = 0; c < w; ++c) {
            const std::int32_t d = recCoeff[coeffOffset + r * w + c] / 8;
            const int v = static_cast<int>(pred[predOffset + r * predStride + c]) + d;
            rec[recOffset + r * recStride + c] = static_cast<std::uint8_t>(std::clamp(v, 0, 255));
        }
    }
}

// Deterministic intra-uv fast-rate stub (the landed rate tables' role).
static std::uint64_t fixtureFastRate(mdc::FlCtx&, mdc::MdCandBf&, bool) { return 1234ULL; }

// Deterministic intra-prediction fixture (fills the u/v pred planes). The
// pattern is salted by the candidate's uv_mode so each candidate produces a
// distinct prediction (and distinct fast/full-loop costs).
static void fixturePredIntra(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx;
    const int salt = bf.cand ? static_cast<int>(bf.cand->uv_mode) * 7 : 0;
    for (int r = 0; r < 16; ++r) {
        for (int c = 0; c < 16; ++c) {
            bf.pred.u_buf[r * bf.pred.u_stride + c] =
                static_cast<std::uint8_t>(120 + ((r * 5 + c * 11 + salt) % 17));
            bf.pred.v_buf[r * bf.pred.v_stride + c] =
                static_cast<std::uint8_t>(130 + ((r * 11 + c * 3 + salt) % 13));
        }
    }
}
static void fixturePredInter(mdc::FlCtx& ctx, mdc::MdCandBf& bf) { fixturePredIntra(ctx, bf); }

// RDCOST transcription (rd_cost.h:36-38 + definitions.h:457).
static std::int64_t roundPowerOfTwo64Oracle(std::int64_t value, int n) {
    return (value + (((std::int64_t)1 << n) >> 1)) >> n;
}
static std::int64_t rdCostOracle(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist) {
    const std::int64_t rm = static_cast<std::int64_t>(rate) * static_cast<std::int64_t>(lambda);
    return roundPowerOfTwo64Oracle(rm, 9 /* AV1_PROB_COST_SHIFT */) +
           static_cast<std::int64_t>(dist) * (1 << 7 /* kRddivBits */);
}

// ---------------------------------------------------------------------------
// The fixture state.
// ---------------------------------------------------------------------------
struct UvFixture {
    mdc::FlCtx ctx;
    PicBuf src;
    mdc::MdGeom geom;
    MdCand fastCands[kMaxCand];
    MdCandBf fullBfs[kMaxCand];
    std::uint32_t bestCandIdx[kMaxCand];
    std::uint8_t losslessArr[2] = {1, 0};
    MdLosslessSeg lossless{};
};

// Seed the existing (full) candidates: intra V_PRED (uv=UV_V_PRED), intra
// H_PRED (uv=UV_H_PRED), inter GLOBALMV, duplicate of V_PRED (uv=UV_V_PRED).
static void seedFullCandidates(UvFixture& f) {
    f.fastCands[0].mode = static_cast<l16_rdo::PredictionMode>(V_PRED);
    f.fastCands[0].uv_mode = static_cast<std::uint8_t>(UV_V_PRED);
    f.fastCands[0].angle_delta_uv = 0;
    f.fastCands[0].use_intrabc = 0;
    f.fastCands[0].tx_depth = 0;
    f.fastCands[0].palette_colors = nullptr;
    f.fastCands[0].palette_size[0] = 0;
    f.fastCands[0].palette_size[1] = 0;
    f.fastCands[1].mode = static_cast<l16_rdo::PredictionMode>(H_PRED);
    f.fastCands[1].uv_mode = static_cast<std::uint8_t>(UV_H_PRED);
    f.fastCands[1].angle_delta_uv = 0;
    f.fastCands[1].use_intrabc = 0;
    f.fastCands[1].tx_depth = 0;
    f.fastCands[1].palette_colors = nullptr;
    f.fastCands[1].palette_size[0] = 0;
    f.fastCands[1].palette_size[1] = 0;
    f.fastCands[2].mode = static_cast<l16_rdo::PredictionMode>(GLOBALMV);
    f.fastCands[2].uv_mode = static_cast<std::uint8_t>(UV_V_PRED);
    f.fastCands[2].angle_delta_uv = 0;
    f.fastCands[2].use_intrabc = 0;
    f.fastCands[2].tx_depth = 0;
    f.fastCands[2].palette_colors = nullptr;
    f.fastCands[2].palette_size[0] = 0;
    f.fastCands[2].palette_size[1] = 0;
    f.fastCands[3].mode = static_cast<l16_rdo::PredictionMode>(D45_PRED);
    f.fastCands[3].uv_mode = static_cast<std::uint8_t>(UV_V_PRED);
    f.fastCands[3].angle_delta_uv = 0;
    f.fastCands[3].use_intrabc = 0;
    f.fastCands[3].tx_depth = 0;
    f.fastCands[3].palette_colors = nullptr;
    f.fastCands[3].palette_size[0] = 0;
    f.fastCands[3].palette_size[1] = 0;
}

static void sentinelInjectedSlots(UvFixture& f) {
    for (int i = f.ctx.max_can_count; i < kMaxCand; ++i) {
        f.fastCands[i].mode = static_cast<l16_rdo::PredictionMode>(0xFF);
        f.fastCands[i].uv_mode = 0xFF;
        f.fastCands[i].angle_delta_uv = 0x7F;
        f.fastCands[i].use_intrabc = 0xFF;
        f.fastCands[i].tx_depth = 0xFF;
        f.fastCands[i].filter_intra_mode = 0xFF;
        f.fastCands[i].ref_frame[0] = 0xFF;
        f.fastCands[i].ref_frame[1] = 0xFF;
        f.fastCands[i].motion_mode = 0xFF;
        f.fastCands[i].transform_type_uv = 0xFF;
        f.fastCands[i].palette_colors = nullptr;
        f.fastCands[i].palette_size[0] = 0;
        f.fastCands[i].palette_size[1] = 0;
    }
}

// Build a fresh fixture: default 32x32 block, has_uv, 8-bit, spatial SSE
// on (SSSE_MDS3), and the fixture leaves + prediction walls.
static void buildUvFixture(UvFixture& f, bool losslessEnabled, int angular_pred_level = 0) {
    f = UvFixture{};
    pipeline::buildTxOrg();

    f.geom.bsize = entropy::BLOCK_32X32;
    f.geom.bwidth = 32;
    f.geom.bheight = 32;
    f.geom.bwidth_uv = 16;
    f.geom.bheight_uv = 16;
    f.geom.bsize_uv = entropy::BLOCK_16X16;
    f.geom.sq_size = 32;
    f.ctx.geom = f.geom;

    f.ctx.blk_org_x = 0;
    f.ctx.blk_org_y = 0;
    f.ctx.hbd_md = 0;
    f.ctx.has_uv = 1;
    f.ctx.uv_mode = 0;  // CHROMA_MODE_0
    f.ctx.spatialSseLevel = 2;  // SSSE_MDS3
    f.ctx.mdStage = 3;
    f.ctx.qp_index = 100;
    f.ctx.full_lambda_md[0] = 33847;
    f.ctx.full_lambda_md[1] = 33847;
    f.ctx.reducedTxSet = 0;
    f.ctx.segmentId = 0;
    f.ctx.acBias = 0.0;
    f.ctx.acBiasIsISlice = 0;
    f.ctx.acBiasTemporalLayerIndex = 0;
    f.ctx.alignedWidth = 64;
    f.ctx.alignedHeight = 64;
    f.ctx.pfShape = 0;
    f.ctx.txShortcutApplyPfOnCoeffs = 0;
    f.ctx.useTxShortcutsMds3 = 0;
    f.ctx.chromaComplexity = 0;
    f.ctx.tuneSsimLevel = 0;
    f.ctx.updateSkipCtxDcSignCtx = 0;
    f.ctx.txCoeffs.buf = nullptr;
    f.ctx.txCoeffs.u_buf = reinterpret_cast<std::uint8_t*>(gTxCoeffU);
    f.ctx.txCoeffs.v_buf = reinterpret_cast<std::uint8_t*>(gTxCoeffV);
    f.ctx.txCoeffs.stride = 16;
    f.ctx.txCoeffs.u_stride = 16;
    f.ctx.txCoeffs.v_stride = 16;
    f.ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
    f.ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
    f.ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    f.ctx.fullLoopLeafUser = nullptr;
    f.ctx.predTable[0] = &fixturePredIntra;
    f.ctx.predTable[1] = &fixturePredInter;
    f.ctx.intraUvFastRateFn = &fixtureFastRate;

    f.ctx.fast_cand_array = f.fastCands;
    f.ctx.bestCandidateIndexArray = f.bestCandIdx;
    f.ctx.max_can_count = 4;
    f.ctx.max_nics = 4;
    f.ctx.max_nics_uv = kMaxCand;
    static std::uint32_t gUvCandBuffIndices[kMaxCand] = {};
    f.ctx.uv_cand_buff_indices = gUvCandBuffIndices;
    f.ctx.angular_pred_level = static_cast<std::uint8_t>(angular_pred_level);
    f.ctx.uv_nic_scaling_num = 16;
    f.ctx.allintra = 0;
    f.ctx.is_highest_layer = 1;
    f.ctx.is_i_slice = 1;
    f.ctx.intra_mode_end = static_cast<std::uint8_t>(PAETH_PRED);
    f.ctx.indUvAvail = 0;
    for (int i = 0; i < INTRA_MODES; ++i) {
        f.ctx.bestUvMode[i] = 0;
        f.ctx.bestUvAngle[i] = 0;
        f.ctx.bestUvCost[i] = 0;
    }

    for (int i = 0; i < 4; ++i) {
        f.bestCandIdx[i] = i;
    }

    seedFullCandidates(f);
    sentinelInjectedSlots(f);

    // Full-loop candidate buffers (shared fixture planes).
    for (int i = 0; i < kMaxCand; ++i) {
        f.fullBfs[i].cand = &f.fastCands[i];
        f.fullBfs[i].pred.buf = nullptr;
        f.fullBfs[i].pred.u_buf = gPredU;
        f.fullBfs[i].pred.v_buf = gPredV;
        f.fullBfs[i].pred.stride = 16;
        f.fullBfs[i].pred.u_stride = 16;
        f.fullBfs[i].pred.v_stride = 16;
        f.fullBfs[i].residual.buf = nullptr;
        f.fullBfs[i].residual.u_buf = reinterpret_cast<std::uint8_t*>(gResU);
        f.fullBfs[i].residual.v_buf = reinterpret_cast<std::uint8_t*>(gResV);
        f.fullBfs[i].residual.stride = 16;
        f.fullBfs[i].residual.u_stride = 16;
        f.fullBfs[i].residual.v_stride = 16;
        f.fullBfs[i].recon.buf = nullptr;
        f.fullBfs[i].recon.u_buf = gReconU;
        f.fullBfs[i].recon.v_buf = gReconV;
        f.fullBfs[i].recon.stride = 16;
        f.fullBfs[i].recon.u_stride = 16;
        f.fullBfs[i].recon.v_stride = 16;
        f.fullBfs[i].quant.buf = nullptr;
        f.fullBfs[i].quant.u_buf = reinterpret_cast<std::uint8_t*>(gQuantU);
        f.fullBfs[i].quant.v_buf = reinterpret_cast<std::uint8_t*>(gQuantV);
        f.fullBfs[i].quant.stride = 16;
        f.fullBfs[i].quant.u_stride = 16;
        f.fullBfs[i].quant.v_stride = 16;
        f.fullBfs[i].rec_coeff.buf = nullptr;
        f.fullBfs[i].rec_coeff.u_buf = reinterpret_cast<std::uint8_t*>(gRecCoeffU);
        f.fullBfs[i].rec_coeff.v_buf = reinterpret_cast<std::uint8_t*>(gRecCoeffV);
        f.fullBfs[i].rec_coeff.stride = 16;
        f.fullBfs[i].rec_coeff.u_stride = 16;
        f.fullBfs[i].rec_coeff.v_stride = 16;
        f.fullBfs[i].fast_cost = new std::uint64_t{0};
        f.fullBfs[i].fast_chroma_rate = 0;
        f.fullBfs[i].valid_luma_pred = 0;
        f.fullBfs[i].u_has_coeff = 0;
        f.fullBfs[i].v_has_coeff = 0;
        f.fullBfs[i].eob_u[0] = 0;
        f.fullBfs[i].eob_v[0] = 0;
        f.fullBfs[i].block_has_coeff = 0;
        f.fullBfs[i].cnt_nz_coeff = 0;
    }

    static mdc::MdCandBf* gFullPtrArrStatic[kMaxCand];
    for (int i = 0; i < kMaxCand; ++i) gFullPtrArrStatic[i] = &f.fullBfs[i];
    f.ctx.cand_bf_ptr_array = gFullPtrArrStatic;

    // Src planes: a deterministic source.
    for (int r = 0; r < 16; ++r) {
        for (int c = 0; c < 16; ++c) {
            gSrcU[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 3 + c * 17 + 5) % 33) - 16));
            gSrcV[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 19 + c * 5 + 7) % 35) - 17));
        }
    }
    f.src.buf = nullptr;
    f.src.u_buf = gSrcU;
    f.src.v_buf = gSrcV;
    f.src.u_stride = 32;
    f.src.v_stride = 32;
    f.src.stride = 32;
    f.src.width = 16;
    f.src.height = 16;
    f.src.max_width = 16;
    f.src.max_height = 16;

    f.losslessArr[0] = losslessEnabled ? 1 : 0;
    f.losslessArr[1] = 0;
    f.lossless.lossless_cfg = losslessEnabled ? 1 : 0;
    f.lossless.lossless = f.losslessArr;
    f.lossless.seg_enabled = losslessEnabled ? 1 : 0;
}

// Release the fixture's per-slot fast-cost slots.
static void teardownFixture(UvFixture& f) {
    for (int i = 0; i < kMaxCand; ++i) {
        delete f.fullBfs[i].fast_cost;
        f.fullBfs[i].fast_cost = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Oracle: an independent transcription of the reference search_best_mds3_uv_mode.
// ---------------------------------------------------------------------------
struct UvOracleOut {
    std::uint8_t ind_uv_avail = 0;
    std::uint8_t best_uv_mode[INTRA_MODES] = {};
    std::int32_t best_uv_angle[INTRA_MODES] = {};
    std::uint64_t best_uv_cost[INTRA_MODES] = {};
    int injected_count = 0;
    std::vector<std::pair<std::uint8_t, std::int8_t>> injected;  // (uv_mode, angle)
};

static UvOracleOut oracleMds3UvMode(UvFixture& f, std::uint32_t full_cand_count) {
    auto& ctx = f.ctx;
    const std::uint32_t full_lambda = ctx.full_lambda_md[0];
    const std::uint32_t tx_size_uv = pipeline::av1GetMaxUvTxsize(ctx.geom.bsize, 1, 1);

    std::uint64_t coeff_rate[UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};
    std::uint64_t distortion[UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};

    MdCand* cand_array = ctx.fast_cand_array;
    const std::uint32_t start_fast_buffer_index = ctx.max_can_count;
    const std::uint32_t start_full_buffer_index = ctx.max_nics;
    std::uint32_t uv_mode_total_count = start_fast_buffer_index;

    std::uint8_t tested_uv_modes[UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};

    for (std::uint32_t full_loop_cand_idx = 0; full_loop_cand_idx < full_cand_count + 1;
         ++full_loop_cand_idx) {
        if (full_loop_cand_idx < full_cand_count) {
            const std::uint32_t full_cand_index = ctx.bestCandidateIndexArray[full_loop_cand_idx];
            MdCandBf* full_cand_bf = ctx.cand_bf_ptr_array[full_cand_index];
            MdCand* full_cand = full_cand_bf->cand;
            if (l16_rdo::isInterMode(full_cand->mode) || full_cand->use_intrabc ||
                full_cand->uv_mode == UV_DC_PRED) {
                continue;
            }
            if (tested_uv_modes[full_cand->uv_mode][MAX_ANGLE_DELTA + full_cand->angle_delta_uv] != 0) {
                continue;
            }
            tested_uv_modes[full_cand->uv_mode][MAX_ANGLE_DELTA + full_cand->angle_delta_uv] = 1;
            cand_array[uv_mode_total_count].uv_mode = full_cand->uv_mode;
            cand_array[uv_mode_total_count].angle_delta_uv = full_cand->angle_delta_uv;
        } else {
            cand_array[uv_mode_total_count].uv_mode = UV_DC_PRED;
            cand_array[uv_mode_total_count].angle_delta_uv = 0;
        }
        cand_array[uv_mode_total_count].use_intrabc = 0;
        cand_array[uv_mode_total_count].angle_delta_y = 0;
        cand_array[uv_mode_total_count].mode = DC_PRED;
        cand_array[uv_mode_total_count].tx_depth = 0;
        cand_array[uv_mode_total_count].palette_colors = nullptr;
        cand_array[uv_mode_total_count].palette_size[0] = 0;
        cand_array[uv_mode_total_count].palette_size[1] = 0;
        cand_array[uv_mode_total_count].filter_intra_mode = 5 /* FILTER_INTRA_MODES */;
        cand_array[uv_mode_total_count].cfl_alpha_signs = 0;
        cand_array[uv_mode_total_count].cfl_alpha_idx = 0;
        cand_array[uv_mode_total_count].ref_frame[0] = INTRA_FRAME;
        cand_array[uv_mode_total_count].ref_frame[1] = -1;  // NONE_FRAME
        cand_array[uv_mode_total_count].motion_mode = 0;   // SIMPLE_TRANSLATION
        cand_array[uv_mode_total_count].transform_type_uv = static_cast<std::uint8_t>(
            l16_rdo::getIntraUvTxType(cand_array[uv_mode_total_count].uv_mode, tx_size_uv, ctx.reducedTxSet));
        if (l16_rdo::isLosslessSegment(f.lossless.lossless_cfg, f.lossless.lossless,
                                       f.lossless.seg_enabled, ctx.segmentId) &&
            cand_array[uv_mode_total_count].transform_type_uv != 0) {  // DCT_DCT
            continue;
        }
        uv_mode_total_count++;
    }
    uv_mode_total_count = uv_mode_total_count - start_fast_buffer_index;

    ctx.mds_do_rdoq = 1;
    ctx.mds_do_spatial_sse = (ctx.spatialSseLevel <= 2) ? 1 : 0;  // SSSE_MDS3 == 2
    ctx.mds_fast_coeff_est_level = 1;
    ctx.uv_intra_comp_only = 1;
    ctx.mds_do_chroma = 1;

    // Full loop.
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        MdCand* cand = cand_bf->cand = &ctx.fast_cand_array[uv_mode_count + start_fast_buffer_index];
        ctx.predTable[l16_rdo::isInterMode(cand->mode) ? 1 : 0](ctx, *cand_bf);
        std::uint16_t cb_qindex = ctx.qp_index;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        std::uint64_t cb_full_distortion[2][2] = {};
        std::uint64_t cr_full_distortion[2][2] = {};
        pipeline::residualKernel(f.src.u_buf, 0, f.src.u_stride, cand_bf->pred.u_buf, 0,
                            cand_bf->pred.u_stride,
                            reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), 0,
                            cand_bf->residual.u_stride, false, ctx.geom.bwidth_uv, ctx.geom.bheight_uv);
        pipeline::residualKernel(f.src.v_buf, 0, f.src.v_stride, cand_bf->pred.v_buf, 0,
                            cand_bf->pred.v_stride,
                            reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), 0,
                            cand_bf->residual.v_stride, false, ctx.geom.bwidth_uv, ctx.geom.bheight_uv);
        mdc::svtAomFullLoopUv(&ctx, cand_bf, f.src, 0, 1 /* COMPONENT_CHROMA */, cb_qindex,
                            cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits,
                            true);
        coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_coeff_bits + cr_coeff_bits;
        distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_full_distortion[0][0] + cr_full_distortion[0][0];  // DIST_SSD x DIST_CALC_RESIDUAL
    }

    // Final loop.
    std::memset(tested_uv_modes, 0, sizeof(tested_uv_modes));
    UvOracleOut out{};
    out.ind_uv_avail = 1;
    out.injected_count = static_cast<int>(uv_mode_total_count);
    for (std::uint32_t i = 0; i < uv_mode_total_count; ++i) {
        out.injected.emplace_back(
            ctx.fast_cand_array[start_fast_buffer_index + i].uv_mode,
            static_cast<std::int8_t>(ctx.fast_cand_array[start_fast_buffer_index + i].angle_delta_uv));
    }
    for (std::uint32_t full_loop_cand_idx = 0; full_loop_cand_idx < full_cand_count;
         ++full_loop_cand_idx) {
        const std::uint32_t full_cand_index = ctx.bestCandidateIndexArray[full_loop_cand_idx];
        MdCandBf* full_cand_bf = ctx.cand_bf_ptr_array[full_cand_index];
        MdCand* full_cand = full_cand_bf->cand;
        if (l16_rdo::isInterMode(full_cand->mode) || full_cand->use_intrabc) {
            continue;
        }
        if (tested_uv_modes[full_cand->mode][0] != 0) {
            continue;
        }
        tested_uv_modes[full_cand->mode][0] = 1;
        l16_rdo::PredictionMode intra_mode = full_cand->mode;
        ctx.bestUvCost[intra_mode] = ~0ULL;
        out.best_uv_cost[intra_mode] = ~0ULL;
        for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count;
             ++uv_mode_count) {
            MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
            MdCand* cand = cand_bf->cand =
                &ctx.fast_cand_array[uv_mode_count + start_fast_buffer_index];
            cand->mode = static_cast<l16_rdo::PredictionMode>(intra_mode);
            cand_bf->fast_chroma_rate = ctx.intraUvFastRateFn(ctx, *cand_bf, false);
            const std::uint64_t rate =
                coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] +
                cand_bf->fast_chroma_rate;
            const std::uint64_t dist = distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv];
            const std::int64_t cost = rdCostOracle(full_lambda, rate, dist);
            if (static_cast<std::uint64_t>(cost) < out.best_uv_cost[intra_mode]) {
                out.best_uv_mode[intra_mode] = cand->uv_mode;
                out.best_uv_angle[intra_mode] = cand->angle_delta_uv;
                out.best_uv_cost[intra_mode] = static_cast<std::uint64_t>(cost);
                ctx.bestUvMode[intra_mode] = cand->uv_mode;
                ctx.bestUvAngle[intra_mode] = cand->angle_delta_uv;
                ctx.bestUvCost[intra_mode] = static_cast<std::uint64_t>(cost);
            }
        }
    }
    ctx.indUvAvail = 1;
    out.ind_uv_avail = 1;
    return out;
}

// ---------------------------------------------------------------------------
// Oracle: an independent transcription of the reference
// search_best_independent_uv_mode (product_coding_loop.c:7466-:7734).
// ---------------------------------------------------------------------------
static UvOracleOut oracleIndependentUvMode(UvFixture& f) {
    auto& ctx = f.ctx;
    const std::uint32_t full_lambda = ctx.full_lambda_md[0];
    const std::uint32_t tx_size_uv = pipeline::av1GetMaxUvTxsize(ctx.geom.bsize, 1, 1);

    std::uint64_t coeff_rate[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};
    std::uint64_t distortion[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};

    MdCand* cand_array = ctx.fast_cand_array;
    const std::uint32_t start_fast_buffer_index = ctx.max_can_count;
    const std::uint32_t start_full_buffer_index = ctx.max_nics;
    std::uint32_t uv_mode_total_count = start_fast_buffer_index;

    const std::uint8_t uv_mode_end = ctx.intra_mode_end;
    const std::uint8_t uv_mode_start = 0;  // UV_DC_PRED
    const bool use_angle_delta =
        ctx.angular_pred_level ? (l16_rdo::useAngleDelta(static_cast<l16_rdo::BlockSize>(ctx.geom.bsize)) != 0) : false;
    const std::uint8_t disable_angle_prediction = (ctx.angular_pred_level == 0) ? 1 : 0;
    const int uv_angle_delta_shift = 1;
    std::uint8_t directional_mode_skip_mask[INTRA_MODES] = {};
    if (ctx.angular_pred_level >= 4) {
        for (std::uint8_t i = D45_PRED; i < INTRA_MODES; ++i) {
            directional_mode_skip_mask[i] = 1;
        }
    }

    // Prepare chroma candidates.
    for (std::uint8_t uv_mode = uv_mode_start; uv_mode <= uv_mode_end; ++uv_mode) {
        if (!l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(uv_mode)) ||
            (!disable_angle_prediction && directional_mode_skip_mask[uv_mode] == 0)) {
            const int uv_angle_delta_candidate_count =
                (use_angle_delta && l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(uv_mode)) &&
                 ctx.angular_pred_level <= 2)
                    ? 7
                    : 1;
            for (int uv_angle_delta_counter = 0;
                 uv_angle_delta_counter < uv_angle_delta_candidate_count;
                 ++uv_angle_delta_counter) {
                const int32_t uv_angle_delta = std::clamp(
                    uv_angle_delta_shift *
                        (uv_angle_delta_candidate_count == 1
                             ? 0
                             : uv_angle_delta_counter - (uv_angle_delta_candidate_count >> 1)),
                    -MAX_ANGLE_DELTA, MAX_ANGLE_DELTA);
                if (ctx.angular_pred_level >= 2 &&
                    (uv_angle_delta == -1 || uv_angle_delta == 1 || uv_angle_delta == -2 ||
                     uv_angle_delta == 2)) {
                    continue;
                }
                cand_array[uv_mode_total_count].use_intrabc = 0;
                cand_array[uv_mode_total_count].angle_delta_uv = 0;
                cand_array[uv_mode_total_count].mode = DC_PRED;
                cand_array[uv_mode_total_count].uv_mode = uv_mode;
                cand_array[uv_mode_total_count].angle_delta_uv = static_cast<std::int8_t>(uv_angle_delta);
                cand_array[uv_mode_total_count].tx_depth = 0;
                cand_array[uv_mode_total_count].palette_colors = nullptr;
                cand_array[uv_mode_total_count].palette_size[0] = 0;
                cand_array[uv_mode_total_count].palette_size[1] = 0;
                cand_array[uv_mode_total_count].filter_intra_mode = 5 /* FILTER_INTRA_MODES */;
                cand_array[uv_mode_total_count].cfl_alpha_signs = 0;
                cand_array[uv_mode_total_count].cfl_alpha_idx = 0;
                cand_array[uv_mode_total_count].ref_frame[0] = INTRA_FRAME;
                cand_array[uv_mode_total_count].ref_frame[1] = -1;  // NONE_FRAME
                cand_array[uv_mode_total_count].motion_mode = 0;   // SIMPLE_TRANSLATION
                cand_array[uv_mode_total_count].transform_type_uv = static_cast<std::uint8_t>(
                    l16_rdo::getIntraUvTxType(uv_mode, tx_size_uv, ctx.reducedTxSet));
                if (l16_rdo::isLosslessSegment(f.lossless.lossless_cfg, f.lossless.lossless,
                                               f.lossless.seg_enabled, ctx.segmentId) &&
                    cand_array[uv_mode_total_count].transform_type_uv != 0) {  // DCT_DCT
                    continue;
                }
                uv_mode_total_count++;
            }
        }
    }
    uv_mode_total_count = uv_mode_total_count - start_fast_buffer_index;

    ctx.mds_do_rdoq = 1;
    ctx.mds_do_spatial_sse = (ctx.spatialSseLevel <= 2) ? 1 : 0;
    ctx.mds_fast_coeff_est_level = 1;
    ctx.uv_intra_comp_only = 1;
    ctx.mds_do_chroma = 1;

    // Fast loop.
    const mdc::VarianceFn vf = mdc::mefnVf(ctx.geom.bsize_uv);
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        MdCand* cand = cand_bf->cand =
            &ctx.fast_cand_array[uv_mode_count + start_fast_buffer_index];
        ctx.predTable[l16_rdo::isInterMode(cand->mode) ? 1 : 0](ctx, *cand_bf);
        std::uint32_t chroma_fast_distortion = 0;
        if (!ctx.hbd_md) {
            std::uint32_t sse;
            const std::uint8_t* pred_cb = cand_bf->pred.u_buf + 0;  // cu_chroma_origin_index == 0
            const std::uint8_t* src_cb = f.src.u_buf + 0;            // input_cb_origin_in_index == 0
            chroma_fast_distortion = vf(pred_cb, cand_bf->pred.u_stride, src_cb, f.src.u_stride, &sse);
            const std::uint8_t* pred_cr = cand_bf->pred.v_buf + 0;
            const std::uint8_t* src_cr = f.src.v_buf + 0;
            chroma_fast_distortion += vf(pred_cr, cand_bf->pred.v_stride, src_cr, f.src.v_stride, &sse);
        }
        *(cand_bf->fast_cost) = chroma_fast_distortion;
    }

    // Sort (bubble, 1:1 transcription of sort_fast_cost_based_candidates).
    std::uint32_t* uv_cand_buff_indices = ctx.uv_cand_buff_indices;
    std::memset(uv_cand_buff_indices, 0xFF, ctx.max_nics_uv * sizeof(*uv_cand_buff_indices));
    const std::uint32_t input_buffer_start_idx = start_full_buffer_index;
    const std::uint32_t input_buffer_end_idx = input_buffer_start_idx + uv_mode_total_count - 1;
    std::uint32_t k = 0;
    for (std::uint32_t buffer_index = input_buffer_start_idx; buffer_index <= input_buffer_end_idx;
         buffer_index++, k++) {
        uv_cand_buff_indices[k] = buffer_index;
    }
    for (std::uint32_t i = 0; i < uv_mode_total_count - 1; ++i) {
        for (std::uint32_t j = i + 1; j < uv_mode_total_count; ++j) {
            const std::uint64_t cost_j =
                *(ctx.cand_bf_ptr_array[uv_cand_buff_indices[j]]->fast_cost);
            const std::uint64_t cost_i =
                *(ctx.cand_bf_ptr_array[uv_cand_buff_indices[i]]->fast_cost);
            if (cost_j < cost_i) {
                const std::uint32_t buffer_index = uv_cand_buff_indices[i];
                uv_cand_buff_indices[i] = uv_cand_buff_indices[j];
                uv_cand_buff_indices[j] = buffer_index;
            }
        }
    }

    // Reset *(cand_bf->fast_cost).
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        *(cand_bf->fast_cost) = pipeline::kMaxCuCost;
    }

    // Set number of UV candidates to be tested in the full loop.
    std::uint32_t uv_mode_nfl_count =
        ctx.allintra ? (ctx.is_highest_layer ? 16 : 32)
                     : (ctx.is_i_slice ? 64 : (!ctx.is_highest_layer ? 32 : 16));
    uv_mode_nfl_count = std::max(1u, (uv_mode_nfl_count * ctx.uv_nic_scaling_num + 8) / 16);
    uv_mode_nfl_count = std::min(uv_mode_nfl_count, uv_mode_total_count);
    uv_mode_nfl_count = std::max(uv_mode_nfl_count, 1u);

    // Always test UV_DC_PRED in the full loop.
    std::uint32_t uv_mode_count = 0;
    for (; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count); ++uv_mode_count) {
        MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
        MdCand* cand = cand_bf->cand =
            &ctx.fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                 start_fast_buffer_index];
        if (cand->uv_mode == l16_rdo::UV_DC_PRED) {
            break;
        }
    }
    if (uv_mode_count == uv_mode_nfl_count) {
        // Add DC to be tested at fast loop
        uv_cand_buff_indices[uv_mode_nfl_count] = start_full_buffer_index;  // DC candidate
        uv_mode_nfl_count += 1;
        uv_mode_nfl_count = std::min(uv_mode_nfl_count, uv_mode_total_count);
        uv_mode_nfl_count = std::max(uv_mode_nfl_count, 1u);
    }

    // Full-loop search uv_mode.
    for (uv_mode_count = 0; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count);
         ++uv_mode_count) {
        MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
        MdCand* cand = cand_bf->cand =
            &ctx.fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                 start_fast_buffer_index];
        const std::uint16_t cb_qindex = ctx.qp_index;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        std::uint64_t cb_full_distortion[2][2] = {};
        std::uint64_t cr_full_distortion[2][2] = {};
        pipeline::residualKernel(f.src.u_buf, 0, f.src.u_stride, cand_bf->pred.u_buf, 0,
                                cand_bf->pred.u_stride,
                                reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), 0,
                                cand_bf->residual.u_stride, false, ctx.geom.bwidth_uv, ctx.geom.bheight_uv);
        pipeline::residualKernel(f.src.v_buf, 0, f.src.v_stride, cand_bf->pred.v_buf, 0,
                                cand_bf->pred.v_stride,
                                reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), 0,
                                cand_bf->residual.v_stride, false, ctx.geom.bwidth_uv, ctx.geom.bheight_uv);
        mdc::svtAomFullLoopUv(&ctx, cand_bf, f.src, 0, 1 /* COMPONENT_CHROMA */, cb_qindex,
                            cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits,
                            true);
        coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_coeff_bits + cr_coeff_bits;
        distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_full_distortion[0][0] + cr_full_distortion[0][0];
    }

    // Final loop.
    const std::uint8_t intra_mode_end = ctx.intra_mode_end;
    UvOracleOut out{};
    out.ind_uv_avail = 1;
    out.injected_count = static_cast<int>(uv_mode_total_count);
    for (std::uint32_t i = 0; i < uv_mode_total_count; ++i) {
        out.injected.emplace_back(
            ctx.fast_cand_array[start_fast_buffer_index + i].uv_mode,
            static_cast<std::int8_t>(ctx.fast_cand_array[start_fast_buffer_index + i].angle_delta_uv));
    }
    for (std::uint8_t intra_mode = 0; intra_mode <= intra_mode_end; ++intra_mode) {
        // If mode is not directional, or is enabled directional mode, proceed with injection
        if (l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(intra_mode)) &&
            (disable_angle_prediction || directional_mode_skip_mask[intra_mode])) {
            continue;
        }
        ctx.bestUvCost[intra_mode] = ~0ULL;
        out.best_uv_cost[intra_mode] = ~0ULL;
        for (uv_mode_count = 0; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count);
             ++uv_mode_count) {
            MdCandBf* cand_bf = ctx.cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
            MdCand* cand = &ctx.fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                                start_fast_buffer_index];
            cand->mode = static_cast<l16_rdo::PredictionMode>(intra_mode);
            cand_bf->fast_chroma_rate = ctx.intraUvFastRateFn(ctx, *cand_bf, false);
            const std::uint64_t rate =
                coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] +
                cand_bf->fast_chroma_rate;
            const std::uint64_t dist = distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv];
            const std::int64_t cost = rdCostOracle(full_lambda, rate, dist);
            if (static_cast<std::uint64_t>(cost) < out.best_uv_cost[intra_mode]) {
                out.best_uv_mode[intra_mode] = cand->uv_mode;
                out.best_uv_angle[intra_mode] = cand->angle_delta_uv;
                out.best_uv_cost[intra_mode] = static_cast<std::uint64_t>(cost);
                ctx.bestUvMode[intra_mode] = cand->uv_mode;
                ctx.bestUvAngle[intra_mode] = cand->angle_delta_uv;
                ctx.bestUvCost[intra_mode] = static_cast<std::uint64_t>(cost);
            }
        }
    }
    ctx.indUvAvail = 1;
    out.ind_uv_avail = 1;
    return out;
}

// Collect the injected candidate set from a fixture after a run.
static std::vector<std::pair<std::uint8_t, std::int8_t>> collectInjected(UvFixture& f) {
    std::vector<std::pair<std::uint8_t, std::int8_t>> out;
    for (int i = f.ctx.max_can_count; i < kMaxCand; ++i) {
        if (f.fastCands[i].uv_mode == 0xFF) break;  // sentinel = not injected
        out.emplace_back(f.fastCands[i].uv_mode, static_cast<std::int8_t>(f.fastCands[i].angle_delta_uv));
    }
    return out;
}

}  // namespace

// ===========================================================================
// Slice 1 tests
// ===========================================================================
TEST_CASE("slice 1: search_best_mds3_uv_mode - injection, dedup, best-mode selection") {
    // Port run (fresh fixture).
    UvFixture f;
    buildUvFixture(f, /*losslessEnabled=*/false);
    pipeline::mdc::searchBestMds3UvMode(&f.ctx, f.src, 0, 0, 0, 4, f.lossless);
    const auto portInjected = collectInjected(f);

    // Oracle run (fresh fixture).
    UvFixture g;
    buildUvFixture(g, /*losslessEnabled=*/false);
    const UvOracleOut expected = oracleMds3UvMode(g, 4);

    teardownFixture(f);
    teardownFixture(g);

    // Known expected injection: V_PRED(UV_V_PRED), H_PRED(UV_H_PRED), DC injected at the end.
    CHECK(expected.injected_count == 3);
    CHECK(portInjected == expected.injected);
    CHECK(portInjected[0].first == static_cast<std::uint8_t>(UV_V_PRED));
    CHECK(portInjected[1].first == static_cast<std::uint8_t>(UV_H_PRED));
    CHECK(portInjected[2].first == static_cast<std::uint8_t>(UV_DC_PRED));
    CHECK(f.ctx.indUvAvail == 1);
    CHECK(expected.ind_uv_avail == 1);

    // Over-injection: the slots beyond the expected injected set stay at the sentinel.
    for (int i = f.ctx.max_can_count + expected.injected_count; i < kMaxCand; ++i) {
        CHECK(f.fastCands[i].uv_mode == 0xFF);
        CHECK(f.fastCands[i].mode == static_cast<l16_rdo::PredictionMode>(0xFF));
    }

    for (int im = 0; im < INTRA_MODES; ++im) {
        CHECK(f.ctx.bestUvMode[im] == expected.best_uv_mode[im]);
        CHECK(f.ctx.bestUvAngle[im] == expected.best_uv_angle[im]);
        CHECK(f.ctx.bestUvCost[im] == expected.best_uv_cost[im]);
    }
}

TEST_CASE("slice 1: search_best_mds3_uv_mode - lossless segment skips non-DCT uv modes") {
    // V_PRED -> UV_V_PRED (ADST_DCT = 1 at 32x32) and H_PRED -> UV_H_PRED
    // (DCT_ADST = 2) both produce non-DCT transform types; both are skipped in
    // a lossless segment. Only the DC injection survives.
    UvFixture f;
    buildUvFixture(f, /*losslessEnabled=*/true);
    pipeline::mdc::searchBestMds3UvMode(&f.ctx, f.src, 0, 0, 0, 4, f.lossless);
    const auto portInjected = collectInjected(f);

    UvFixture g;
    buildUvFixture(g, /*losslessEnabled=*/true);
    const UvOracleOut expected = oracleMds3UvMode(g, 4);

    teardownFixture(f);
    teardownFixture(g);

    CHECK(expected.injected_count == 1);
    CHECK(expected.injected[0].first == static_cast<std::uint8_t>(UV_DC_PRED));
    CHECK(portInjected == expected.injected);
    CHECK(f.ctx.indUvAvail == 1);
}

// ===========================================================================
// Slice 2 tests
// Diagnostics are ASCII-only (no non-ASCII characters).
// ===========================================================================
TEST_CASE("slice 2: search_best_independent_uv_mode - injection, fast loop, sort, nfl, full loop, best-mode") {
    // angular_pred_level = 0: non-directional modes only.
    UvFixture f;
    buildUvFixture(f, /*losslessEnabled=*/false, /*angular_pred_level=*/0);
    pipeline::mdc::searchBestIndependentUvMode(&f.ctx, f.src, 0, 0, 0, f.lossless);
    const auto portInjected = collectInjected(f);

    UvFixture g;
    buildUvFixture(g, /*losslessEnabled=*/false, /*angular_pred_level=*/0);
    const UvOracleOut expected = oracleIndependentUvMode(g);

    teardownFixture(f);
    teardownFixture(g);

    // Known expected injection: DC + SMOOTH + SMOOTH_V + SMOOTH_H + PAETH (angle 0).
    CHECK(expected.injected_count == 5);
    CHECK(portInjected == expected.injected);
    CHECK(portInjected[0].first == static_cast<std::uint8_t>(UV_DC_PRED));
    CHECK(portInjected[1].first == static_cast<std::uint8_t>(UV_SMOOTH_PRED));
    CHECK(portInjected[2].first == static_cast<std::uint8_t>(UV_SMOOTH_V_PRED));
    CHECK(portInjected[3].first == static_cast<std::uint8_t>(UV_SMOOTH_H_PRED));
    CHECK(portInjected[4].first == static_cast<std::uint8_t>(UV_PAETH_PRED));
    CHECK(f.ctx.indUvAvail == 1);
    CHECK(expected.ind_uv_avail == 1);
    for (int im = 0; im < INTRA_MODES; ++im) {
        CHECK(f.ctx.bestUvMode[im] == expected.best_uv_mode[im]);
        CHECK(f.ctx.bestUvAngle[im] == expected.best_uv_angle[im]);
        CHECK(f.ctx.bestUvCost[im] == expected.best_uv_cost[im]);
    }
}

TEST_CASE("slice 2: search_best_independent_uv_mode - lossless segment skips non-DCT uv modes") {
    // UV_SMOOTH* / UV_PAETH at 32x32 produce ADST_ADST (type 3), skipped in a
    // lossless segment; only UV_DC_PRED (DCT_DCT) survives.
    UvFixture f;
    buildUvFixture(f, /*losslessEnabled=*/true, /*angular_pred_level=*/0);
    pipeline::mdc::searchBestIndependentUvMode(&f.ctx, f.src, 0, 0, 0, f.lossless);

    UvFixture g;
    buildUvFixture(g, /*losslessEnabled=*/true, /*angular_pred_level=*/0);
    const UvOracleOut expected = oracleIndependentUvMode(g);

    teardownFixture(f);
    teardownFixture(g);

    CHECK(expected.injected_count == 1);
    CHECK(expected.injected[0].first == static_cast<std::uint8_t>(UV_DC_PRED));
    // The slots the port actually injected (the first expected.injected_count
    // slots) match the oracle's expected set. Skipped candidates retain their
    // fields in the slot (the reference's 1:1 behavior), so the injection check
    // compares only the injected slots.
    for (int i = 0; i < expected.injected_count; ++i) {
        const MdCand& c = f.fastCands[f.ctx.max_can_count + i];
        CHECK(c.uv_mode == expected.injected[i].first);
        CHECK(static_cast<std::int8_t>(c.angle_delta_uv) == expected.injected[i].second);
    }
    CHECK(f.ctx.indUvAvail == 1);
    // The decision state (the port's best-mode selection over the single
    // injected DC candidate) matches the oracle.
    for (int im = 0; im < INTRA_MODES; ++im) {
        CHECK(f.ctx.bestUvMode[im] == expected.best_uv_mode[im]);
        CHECK(f.ctx.bestUvAngle[im] == expected.best_uv_angle[im]);
        CHECK(f.ctx.bestUvCost[im] == expected.best_uv_cost[im]);
    }
}

TEST_CASE("slice 2: search_best_independent_uv_mode - angular_pred_level 2 (directional + 7-angle candidates)") {
    // angular_pred_level = 2: use_angle_delta (32x32 >= 8x8), 7 angle deltas per
    // directional mode, minus the {-1,1,-2,2} skip -> {-3,0,3} = 3 per directional
    // mode; non-directional modes keep one candidate (angle 0).
    UvFixture f;
    buildUvFixture(f, /*losslessEnabled=*/false, /*angular_pred_level=*/2);
    pipeline::mdc::searchBestIndependentUvMode(&f.ctx, f.src, 0, 0, 0, f.lossless);
    const auto portInjected = collectInjected(f);

    UvFixture g;
    buildUvFixture(g, /*losslessEnabled=*/false, /*angular_pred_level=*/2);
    const UvOracleOut expected = oracleIndependentUvMode(g);

    teardownFixture(f);
    teardownFixture(g);

    // 8 directional modes x 3 angles + 5 non-directional modes x 1 angle = 29.
    CHECK(expected.injected_count == 29);
    CHECK(portInjected == expected.injected);
    CHECK(f.ctx.indUvAvail == 1);
    CHECK(expected.ind_uv_avail == 1);
    for (int im = 0; im < INTRA_MODES; ++im) {
        CHECK(f.ctx.bestUvMode[im] == expected.best_uv_mode[im]);
        CHECK(f.ctx.bestUvAngle[im] == expected.best_uv_angle[im]);
        CHECK(f.ctx.bestUvCost[im] == expected.best_uv_cost[im]);
    }
}
