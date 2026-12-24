// P3-8b: the CFL driver spans (cfl_prediction / check_best_indepedant_cfl).
//
// The two span bodies live in md_cfl.{h,cpp} and 1:1-port the reference
// product_coding_loop.c:3678-3848 (cfl_prediction) and :3850-3960
// (check_best_indepedant_cfl). The AC-component + alpha-search + cost kernels
// are the landed P3-8a functions (md_cfl.h); the tests above pin the
// ORCHESTRATION (branch selection, revert state, prediction redo) against a
// hand-transcribed oracle of the reference flow. The fixture is a self-contained
// copy of the P3-8a Section 16 fixture so the tests stay independent of
// test_p3_4_full_loop.cpp.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>
#include <rc_arith.h>
#include <transform.h>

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

namespace mdc = pipeline::mdc;
using namespace l16_rdo;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

constexpr int kSentinel = 0x5A;

// Mirrors main_p3rd.c / test_p3_4_full_loop.cpp: default rate tables at qindex
// 100 + the deterministic CFL / intra-uv / palette rate families (the
// fill_cfl_rate_families precedent).
struct FlRates {
    MdRateEstimationContext me;
};
FlRates gRates;
bool gRatesInit = [] {
    std::memset(&gRates, 0, sizeof(gRates));
    for (int im = 0; im < INTRA_MODES; ++im)
        for (int uv = 0; uv < UV_INTRA_MODES; ++uv) {
            gRates.me.intraUvModeFacBits[0][im][uv] = 1000 + im * 17 + uv * 5;
            gRates.me.intraUvModeFacBits[1][im][uv] = 1000 + 113 + im * 17 + uv * 5;
        }
    for (int js = 0; js < CFL_JOINT_SIGNS; ++js)
        for (int pl = 0; pl < CFL_PRED_PLANES; ++pl)
            for (int k = 0; k < CFL_ALPHABET_SIZE; ++k)
                gRates.me.cflAlphaFacBits[js][pl][k] = 500 + js * 31 + pl * 23 + k * 7;
    for (int y = 0; y < PALETTE_UV_MODE_CONTEXTS; ++y)
        for (int u = 0; u < 2; ++u) gRates.me.paletteUvModeFacBits[y][u] = 700 + y * 29 + u * 17;
    return true;
}();

std::uint8_t gSrcY[64 * 64], gSrcU[32 * 32], gSrcV[32 * 32];
std::uint8_t gPredYB[64 * 64], gPredUB[32 * 32], gPredVB[32 * 32];
std::uint8_t gResYB[64 * 64 * 2], gResUB[32 * 32 * 2], gResVB[32 * 32 * 2];
std::uint8_t gReconYB[64 * 64], gReconUB[32 * 32], gReconVB[32 * 32];
std::uint8_t gQuantYB[64 * 64 * 4], gQuantUB[32 * 32 * 4], gQuantVB[32 * 32 * 4];
std::uint8_t gRecCoeffYB[64 * 64 * 4], gRecCoeffUB[32 * 32 * 4], gRecCoeffVB[32 * 32 * 4];
std::uint8_t gTxCoeffYB[64 * 64 * 4], gTxCoeffUB[32 * 32 * 4], gTxCoeffVB[32 * 32 * 4];
std::uint8_t gCflTemp[64 * 64];
std::uint8_t gScratchU[32 * 32], gScratchV[32 * 32];
std::int16_t gCflQ3[1024];
std::uint8_t gLevelsBuf[TX_PAD_2D];
std::int8_t gCoeffContexts[kMaxTxSquare];

struct FlBuffers {
    PicBuf src, pred, residual, recon, quant, rec_coeff, tx_coeffs, scratch;
};
FlBuffers gBuf;

void fillPredPlanes(FlCtx& ctx, MdCandBf& bf, int isInter, int extra) {
    const int bw = static_cast<int>(ctx.geom.bwidth), bh = static_cast<int>(ctx.geom.bheight);
    const int buv = static_cast<int>(ctx.geom.bwidth_uv), bhv = static_cast<int>(ctx.geom.bheight_uv);
    const int leaf = (ctx.blk_org_x >> 5) + ((ctx.blk_org_y >> 5) << 1);
    for (int r = 0; r < bh; ++r) {
        for (int c = 0; c < bw; ++c) {
            bf.pred.buf[r * bf.pred.stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 7 + c * 11 + leaf * 37 + (isInter ? 0 : 60)) % 41) - 20) + extra);
        }
    }
    for (int r = 0; r < bhv; ++r) {
        for (int c = 0; c < buv; ++c) {
            bf.pred.u_buf[r * bf.pred.u_stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 5 + c * 13 + leaf * 23 + (isInter ? 0 : 40)) % 31) - 15) + extra);
            bf.pred.v_buf[r * bf.pred.v_stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 11 + c * 3 + leaf * 29 + (isInter ? 0 : 40)) % 27) - 13) + extra);
        }
    }
}
void testPredIntra(FlCtx& ctx, MdCandBf& bf) { fillPredPlanes(ctx, bf, 0, 0); }
void testPredInter(FlCtx& ctx, MdCandBf& bf) { fillPredPlanes(ctx, bf, 1, 0); }

// Fixture leaves: identical to main_p3rd.c's svt_aom_estimate_transform /
// svt_aom_quantize_inv_quantize / svt_aom_inv_transform_recon_wrapper.
void fixtureEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride, std::int32_t* coeff,
                     int txSize, int bitDepth, int txType, int planeType, int pfShape,
                     std::uint64_t* threeQuadEnergy) {
    (void)user; (void)bitDepth; (void)txType; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) coeff[r * w + c] = static_cast<std::int32_t>(residual[r * residualStride + c]) * 8;
    *threeQuadEnergy = 0;
}
std::uint8_t fixtureQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant, std::int32_t* recon,
                             std::uint32_t qindex, std::int32_t segQp, int txSize, std::uint16_t* eob,
                             int componentType, int bitDepth, int txType, std::int16_t txbSkip, std::int16_t dcSign,
                             int predMode, std::uint32_t lambda, bool isEncodePass) {
    (void)user; (void)qindex; (void)segQp; (void)componentType; (void)bitDepth; (void)txbSkip; (void)dcSign;
    (void)predMode; (void)lambda; (void)isEncodePass;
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
void fixtureInvRecon(void* user, const std::int32_t* recCoeff, std::uint32_t coeffOffset, std::uint8_t* pred,
                     std::uint32_t predOffset, std::uint32_t predStride, std::uint8_t* rec, std::uint32_t recOffset,
                     std::uint32_t recStride, bool hbd, int txSize, int txType, int planeType,
                     std::uint32_t eob) {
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

std::uint64_t fnvBytes(std::uint64_t h, const std::uint8_t* p, int n) {
    for (int i = 0; i < n; ++i) {
        h ^= static_cast<std::uint64_t>(p[i]);
        h *= 1099511628211ULL;
    }
    return h;
}
std::uint64_t digestPlane(const std::uint8_t* buf, int w, int h, int stride) {
    std::uint64_t hsh = 14695981039346656037ULL;
    for (int r = 0; r < h; ++r) hsh = fnvBytes(hsh, buf + r * stride, w);
    return hsh;
}

void fillSrcNormal() {
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            gSrcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            gSrcU[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 3 + c * 17 + 5) % 33) - 16));
            gSrcV[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 19 + c * 5 + 7) % 35) - 17));
        }
}

// Reset all fixture state for one row.
struct RowState {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    MdGeom geom;
    std::uint64_t fullCost = 0;
    std::uint64_t fullCostSsim = 0;

    void init(int bsize, int blkOrgX, int blkOrgY, int mode) {
        ctx = FlCtx{};
        cand = MdCand{};
        bf = MdCandBf{};
        geom = MdGeom{};
        fullCost = 0;
        fullCostSsim = 0;
        const int ys = (bsize == entropy::BLOCK_64X64) ? 64 : 32;
        const int uvs = ys >> 1;
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gSrcU, 0, sizeof(gSrcU));
        std::memset(gSrcV, 0, sizeof(gSrcV));
        std::memset(gPredYB, kSentinel, sizeof(gPredYB));
        std::memset(gPredUB, kSentinel, sizeof(gPredUB));
        std::memset(gPredVB, kSentinel, sizeof(gPredVB));
        std::memset(gResYB, kSentinel, sizeof(gResYB));
        std::memset(gResUB, kSentinel, sizeof(gResUB));
        std::memset(gResVB, kSentinel, sizeof(gResVB));
        std::memset(gReconYB, kSentinel, sizeof(gReconYB));
        std::memset(gReconUB, kSentinel, sizeof(gReconUB));
        std::memset(gReconVB, kSentinel, sizeof(gReconVB));
        std::memset(gQuantYB, kSentinel, sizeof(gQuantYB));
        std::memset(gQuantUB, kSentinel, sizeof(gQuantUB));
        std::memset(gQuantVB, kSentinel, sizeof(gQuantVB));
        std::memset(gRecCoeffYB, kSentinel, sizeof(gRecCoeffYB));
        std::memset(gRecCoeffUB, kSentinel, sizeof(gRecCoeffUB));
        std::memset(gRecCoeffVB, kSentinel, sizeof(gRecCoeffVB));
        std::memset(gTxCoeffYB, kSentinel, sizeof(gTxCoeffYB));
        std::memset(gTxCoeffUB, kSentinel, sizeof(gTxCoeffUB));
        std::memset(gTxCoeffVB, kSentinel, sizeof(gTxCoeffVB));
        std::memset(gCflTemp, kSentinel, sizeof(gCflTemp));
        std::memset(gCflQ3, kSentinel, sizeof(gCflQ3));
        std::memset(gScratchU, 0xA5, sizeof(gScratchU));
        std::memset(gScratchV, 0xA5, sizeof(gScratchV));

        gBuf.src = PicBuf{};
        gBuf.src.buf = gSrcY; gBuf.src.u_buf = gSrcU; gBuf.src.v_buf = gSrcV;
        gBuf.src.stride = 64; gBuf.src.u_stride = 32; gBuf.src.v_stride = 32;
        gBuf.src.width = 64; gBuf.src.height = 64; gBuf.src.max_width = 64; gBuf.src.max_height = 64;
        gBuf.pred = PicBuf{};
        gBuf.pred.buf = gPredYB; gBuf.pred.u_buf = gPredUB; gBuf.pred.v_buf = gPredVB;
        gBuf.pred.stride = ys; gBuf.pred.u_stride = uvs; gBuf.pred.v_stride = uvs;
        gBuf.residual = PicBuf{};
        gBuf.residual.buf = gResYB; gBuf.residual.u_buf = gResUB; gBuf.residual.v_buf = gResVB;
        gBuf.residual.stride = ys; gBuf.residual.u_stride = uvs; gBuf.residual.v_stride = uvs;
        gBuf.recon = PicBuf{};
        gBuf.recon.buf = gReconYB; gBuf.recon.u_buf = gReconUB; gBuf.recon.v_buf = gReconVB;
        gBuf.recon.stride = ys; gBuf.recon.u_stride = uvs; gBuf.recon.v_stride = uvs;
        gBuf.quant = PicBuf{};
        gBuf.quant.buf = gQuantYB; gBuf.quant.u_buf = gQuantUB; gBuf.quant.v_buf = gQuantVB;
        gBuf.quant.stride = ys; gBuf.quant.u_stride = uvs; gBuf.quant.v_stride = uvs;
        gBuf.rec_coeff = PicBuf{};
        gBuf.rec_coeff.buf = gRecCoeffYB; gBuf.rec_coeff.u_buf = gRecCoeffUB; gBuf.rec_coeff.v_buf = gRecCoeffVB;
        gBuf.rec_coeff.stride = ys; gBuf.rec_coeff.u_stride = uvs; gBuf.rec_coeff.v_stride = uvs;
        gBuf.tx_coeffs = PicBuf{};
        gBuf.tx_coeffs.buf = gTxCoeffYB; gBuf.tx_coeffs.u_buf = gTxCoeffUB; gBuf.tx_coeffs.v_buf = gTxCoeffVB;
        gBuf.tx_coeffs.stride = ys; gBuf.tx_coeffs.u_stride = uvs; gBuf.tx_coeffs.v_stride = uvs;
        gBuf.scratch = PicBuf{};
        gBuf.scratch.buf = gScratchU; gBuf.scratch.u_buf = gScratchU; gBuf.scratch.v_buf = gScratchV;
        gBuf.scratch.stride = 32; gBuf.scratch.u_stride = 32; gBuf.scratch.v_stride = 32;

        geom.bsize = static_cast<entropy::BlockSize>(bsize);
        geom.bwidth = static_cast<std::uint32_t>(ys);
        geom.bheight = static_cast<std::uint32_t>(ys);
        geom.bwidth_uv = static_cast<std::uint32_t>(uvs);
        geom.bheight_uv = static_cast<std::uint32_t>(uvs);
        geom.sq_size = static_cast<std::uint32_t>(ys);
        ctx.geom = geom;
        ctx.blk_org_x = blkOrgX;
        ctx.blk_org_y = blkOrgY;
        ctx.hbd_md = 0;
        ctx.has_uv = 1;
        ctx.uv_mode = 0;
        ctx.mds_subres_step = 0;
        ctx.mds_fast_coeff_est_level = 1;
        ctx.coeffRateEstLvl = 1;
        ctx.updateSkipCtxDcSignCtx = 0;
        ctx.mds_do_spatial_sse = 1;
        ctx.mds_do_chroma = 1;
        ctx.mds_do_ifs = 0;
        ctx.mdStage = 3;
        ctx.tuneSsimLevel = 0;
        ctx.useTxShortcutsMds3 = 0;
        ctx.txShortcutBypassTxTh = 0;
        ctx.txShortcutApplyPfOnCoeffs = 0;
        ctx.txShortcutChromaDetectorLevel = 0;
        ctx.cflEnabled = 0;
        ctx.cflCplxTh = 0;
        ctx.cflComplexity = 0;
        ctx.chromaComplexity = 0;
        ctx.pfShape = 0;
        ctx.txsEnabled = 0;
        ctx.txtEnabled = 0;
        ctx.mds_do_txs = false;
        ctx.mds_do_txt = false;
        ctx.bypass_encdec = 0;
        ctx.fixed_partition = 0;
        ctx.pd_pass = 1;
        ctx.performMds1 = 1;
        ctx.spatialSseLevel = 2;  // SSSE_MDS3: spatial SSE on in mdStage3
        ctx.rateEstPd0FastCoeffEstLevel = 0;
        ctx.subresStep = 0;
        ctx.needHbdCompMds3 = 0;
        ctx.isSubresSafe = 0;
        ctx.qp_index = 100;
        ctx.segQpOffset = 0;
        ctx.segmentId = 0;
        ctx.full_lambda_md[0] = 33847;
        ctx.full_lambda_md[1] = 33847;
        ctx.shut_fast_rate = 0;
        ctx.pd_pass = 1;
        ctx.skipCoeffCtx = 0;
        ctx.skipModeCtx = 0;
        ctx.blkSkipDecision = 0;
        ctx.txMode = 0;  // TX_MODE_LARGEST
        ctx.reducedTxSet = 0;
        ctx.acBias = 0.0;
        ctx.acBiasIsISlice = 0;
        ctx.acBiasTemporalLayerIndex = 0;
        ctx.alignedWidth = 64;
        ctx.alignedHeight = 64;
        ctx.lumaTxbSkipContext = 0;
        ctx.lumaDcSignContext = 0;
        ctx.cbTxbSkipContext = 0;
        ctx.cbDcSignContext = 0;
        ctx.crTxbSkipContext = 0;
        ctx.crDcSignContext = 0;
        ctx.mdRateEstCtx = &gRates.me;
        ctx.mdLevelsBuf = gLevelsBuf;
        ctx.mdCoeffContexts = gCoeffContexts;
        ctx.txCoeffs = gBuf.tx_coeffs;
        ctx.cfl_temp_luma_recon = gCflTemp;
        ctx.predBufQ3 = gCflQ3;
        ctx.scratchPrediction = gBuf.scratch;
        ctx.cflItrTh = 0;
        ctx.allowScreenContentTools = 0;
        ctx.allowIntrabcFrame = 0;
        ctx.predTable[0] = &testPredIntra;
        ctx.predTable[1] = &testPredInter;
        ctx.fullLoopFn = nullptr;
        ctx.fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
        ctx.fullLoopLeafUser = nullptr;

        cand.mode = static_cast<l16_rdo::PredictionMode>(mode);
        cand.use_intrabc = 0;
        cand.tx_depth = 0;
        cand.ref_frame[0] = 0;
        cand.ref_frame[1] = -1;
        cand.transform_type_uv = 0;
        cand.skip_mode = 0;
        cand.skip_mode_allowed = 0;

        bf.cand = &cand;
        bf.pred = gBuf.pred;
        bf.residual = gBuf.residual;
        bf.recon = gBuf.recon;
        bf.quant = gBuf.quant;
        bf.rec_coeff = gBuf.rec_coeff;
        bf.full_cost = &fullCost;
        bf.full_cost_ssim = &fullCostSsim;
        bf.fast_luma_rate = 0;
        bf.fast_chroma_rate = 0;
        bf.valid_luma_pred = 0;
    }
};

// v5: the port's recon chain takes the bound leaves; bind the fixture leaves.
void bindFixtureLeaves(FlCtx& ctx) {
    ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
    ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
    ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    ctx.fullLoopLeafUser = nullptr;
}

// Reset all fixture state and run the luma TX (performDctDctTx) the way
// full_loop_core does before the CFL path. computeCflAcComponents is deliberately
// NOT called here - the span does it internally.
void cflDriverSetup(RowState& st, int leaf, int itrTh) {
    const int bx = (leaf & 1) * 32;
    const int by = (leaf >> 1) * 32;
    st.init(entropy::BLOCK_32X32, bx, by, l16_rdo::DC_PRED);
    bindFixtureLeaves(st.ctx);
    st.ctx.cflEnabled = 1;
    st.ctx.cflItrTh = static_cast<std::uint8_t>(itrTh);
    st.ctx.cflCplxTh = 0;
    st.ctx.mds_do_chroma = 1;
    st.ctx.mdStage = 3;
    st.ctx.mds_do_spatial_sse = 0;
    std::memset(gCflQ3, 0x5A, sizeof(gCflQ3));
    std::memset(gScratchU, 0xA5, sizeof(gScratchU));
    std::memset(gScratchV, 0xA5, sizeof(gScratchV));
    fillSrcNormal();
    fillPredPlanes(st.ctx, st.bf, 0, 0);
    std::uint64_t yb = 0;
    std::uint64_t yd[2][2] = {};
    pipeline::mdc::performDctDctTx(&st.ctx, &st.bf, gBuf.src, 0, 100, &yb, yd);
}

// A deterministic fast_rate stub that forces the non-CFL cost above any
// CFL RD, so the CFL is always kept even with ind_uv_avail = 0.
std::uint64_t fastRateHuge(mdc::FlCtx& ctx, mdc::MdCandBf& bf, bool accurate) {
    (void)ctx; (void)bf; (void)accurate;
    return 1000000000ULL;
}

int gPredCalls = 0;
void predRecord(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    gPredCalls++;
    fillPredPlanes(ctx, bf, 0, 0);
}

}  // namespace

// Mirrors the reference's cfl_prediction flow (product_coding_loop.c:3678-3848).
// The tests pin the ORCHESTRATION: branch selection, the revert state, the
// prediction redo and the in-place CFL prediction. The AC-component + alpha
// search + cost kernels are the landed P3-8a functions, verified separately.
TEST_CASE("P3-8b cfl_prediction: ind_uv_avail keeps CFL, no cost path, no redo (DC mode)") {
    RowState st;
    cflDriverSetup(st, 0, 0);
    st.ctx.intraUvFastRateFn = &fastRateHuge;
    st.ctx.indUvAvail = 1;
    st.cand.uv_mode = 0 /* UV_DC_PRED */;
    st.cand.angle_delta_uv = 0;
    st.cand.transform_type_uv = 0 /* DCT_DCT */;
    gPredCalls = 0;
    pipeline::mdc::cflPrediction(&st.ctx, &st.bf, gBuf.src, 0, 0);
    CHECK(st.cand.uv_mode == 13 /* UV_CFL_PRED */);
    CHECK(st.cand.angle_delta_uv == 0);
    CHECK(st.cand.transform_type_uv == 0 /* DCT_DCT */);
    CHECK(gPredCalls == 0);
}

TEST_CASE("P3-8b cfl_prediction: ind_uv_avail=0, cost path keeps CFL (huge non-CFL cost)") {
    RowState st;
    cflDriverSetup(st, 0, 0);
    st.ctx.intraUvFastRateFn = &fastRateHuge;
    st.ctx.indUvAvail = 0;
    st.cand.uv_mode = 0 /* UV_DC_PRED */;
    st.cand.angle_delta_uv = 0;
    st.cand.transform_type_uv = 0 /* DCT_DCT */;
    gPredCalls = 0;
    pipeline::mdc::cflPrediction(&st.ctx, &st.bf, gBuf.src, 0, 0);
    CHECK(st.cand.uv_mode == 13 /* UV_CFL_PRED */);
    CHECK(st.cand.angle_delta_uv == 0);
    CHECK(st.cand.transform_type_uv == 0 /* DCT_DCT */);
    CHECK(gPredCalls == 0);
}

TEST_CASE("P3-8b cfl_prediction: non-DC initial mode - prediction redone once, CFL kept") {
    RowState st;
    cflDriverSetup(st, 0, 0);
    st.ctx.intraUvFastRateFn = &fastRateHuge;
    st.ctx.indUvAvail = 1;
    st.ctx.predTable[0] = &predRecord;
    st.ctx.predTable[1] = &predRecord;
    st.cand.uv_mode = 1 /* UV_V_PRED */;
    st.cand.angle_delta_uv = 3;
    st.cand.transform_type_uv = 2 /* DCT_ADST */;
    gPredCalls = 0;
    pipeline::mdc::cflPrediction(&st.ctx, &st.bf, gBuf.src, 0, 0);
    CHECK(st.cand.uv_mode == 13 /* UV_CFL_PRED */);
    CHECK(st.cand.angle_delta_uv == 0);
    CHECK(st.cand.transform_type_uv == 0 /* DCT_DCT */);
    CHECK(gPredCalls == 1);
}


// Stub for check_best_indepedant_cfl: returns 42 for the accurate call.
std::uint64_t fastRate42(mdc::FlCtx& ctx, mdc::MdCandBf& bf, bool accurate) {
    (void)ctx; (void)bf;
    return accurate ? 42ULL : 3ULL;
}

// Mimics the caller (full_loop_core, product_coding_loop.c:6891-6935): the
// post-CFL candidate + the caller's own full_loop_uv(is_full_loop=1) capture the
// distortion + coeff bits passed into check_best.
void callerCapture(RowState& st, std::uint64_t cb_full_distortion[2][2],
                   std::uint64_t cr_full_distortion[2][2], std::uint64_t* cb_coeff_bits,
                   std::uint64_t* cr_coeff_bits) {
    *cb_coeff_bits = 0;
    *cr_coeff_bits = 0;
    for (int d = 0; d < 2; ++d) for (int c = 0; c < 2; ++c) {
        cb_full_distortion[d][c] = 0; cr_full_distortion[d][c] = 0;
    }
    pipeline::mdc::svtAomFullLoopUv(&st.ctx, &st.bf, gBuf.src, 0, 1 /* COMPONENT_CHROMA */, 100,
                                     cb_full_distortion, cr_full_distortion, cb_coeff_bits, cr_coeff_bits,
                                     true);
}

TEST_CASE("P3-8b check_best_indepedant_cfl: CFL kept (best independent cost above CFL)") {
    RowState st;
    cflDriverSetup(st, 0, 0);
    st.ctx.intraUvFastRateFn = &fastRate42;
    st.cand.uv_mode = 13 /* UV_CFL_PRED */;
    st.cand.angle_delta_uv = 0;
    st.cand.transform_type_uv = 0 /* DCT_DCT */;
    st.ctx.indUvAvail = 1;
    st.ctx.bestUvMode[l16_rdo::DC_PRED] = 1 /* UV_V_PRED */;
    st.ctx.bestUvAngle[l16_rdo::DC_PRED] = 3;
    st.ctx.bestUvCost[l16_rdo::DC_PRED] = 1000000000000000ULL;  // huge -> CFL wins
    st.ctx.predTable[0] = &predRecord;
    st.ctx.predTable[1] = &predRecord;
    std::uint64_t cb_full_distortion[2][2], cr_full_distortion[2][2];
    std::uint64_t cb_coeff_bits = 0, cr_coeff_bits = 0;
    callerCapture(st, cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits);
    const std::uint64_t cb_coeff_bits_in = cb_coeff_bits;
    const std::uint64_t cr_coeff_bits_in = cr_coeff_bits;
    gPredCalls = 0;
    pipeline::mdc::checkBestIndependentCfl(&st.ctx, &st.bf, gBuf.src, 0, 0, 100,
                                           cb_full_distortion, cr_full_distortion,
                                           &cb_coeff_bits, &cr_coeff_bits);
    CHECK(st.cand.uv_mode == 13 /* UV_CFL_PRED */);
    CHECK(st.cand.angle_delta_uv == 0);
    CHECK(st.cand.transform_type_uv == 0 /* DCT_DCT */);
    CHECK(st.bf.fast_chroma_rate == 42ULL);
    CHECK(gPredCalls == 0);
    CHECK(cb_coeff_bits == cb_coeff_bits_in);
    CHECK(cr_coeff_bits == cr_coeff_bits_in);
}

TEST_CASE("P3-8b check_best_indepedant_cfl: best independent wins (CFL rejected)") {
    RowState st;
    cflDriverSetup(st, 0, 0);
    st.ctx.intraUvFastRateFn = &fastRate42;
    st.cand.uv_mode = 13 /* UV_CFL_PRED */;
    st.cand.angle_delta_uv = 0;
    st.cand.transform_type_uv = 0 /* DCT_DCT */;
    st.ctx.indUvAvail = 1;
    st.ctx.bestUvMode[l16_rdo::DC_PRED] = 1 /* UV_V_PRED */;
    st.ctx.bestUvAngle[l16_rdo::DC_PRED] = 3;
    st.ctx.bestUvCost[l16_rdo::DC_PRED] = 1;  // tiny -> best independent wins
    st.ctx.predTable[0] = &predRecord;
    st.ctx.predTable[1] = &predRecord;
    std::uint64_t cb_full_distortion[2][2], cr_full_distortion[2][2];
    std::uint64_t cb_coeff_bits = 0, cr_coeff_bits = 0;
    callerCapture(st, cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits);
    gPredCalls = 0;
    pipeline::mdc::checkBestIndependentCfl(&st.ctx, &st.bf, gBuf.src, 0, 0, 100,
                                           cb_full_distortion, cr_full_distortion,
                                           &cb_coeff_bits, &cr_coeff_bits);
    CHECK(st.cand.uv_mode == 1 /* UV_V_PRED */);
    CHECK(st.cand.angle_delta_uv == 3);
    CHECK(st.cand.transform_type_uv == static_cast<std::uint8_t>(
        l16_rdo::getIntraUvTxType(1 /* UV_V_PRED */,
                                  static_cast<int>(pipeline::av1GetMaxUvTxsize(st.ctx.geom.bsize, 1, 1)),
                                  0)));
    CHECK(st.bf.fast_chroma_rate == 42ULL);
    CHECK(gPredCalls == 1);
}