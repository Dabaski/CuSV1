// product_coding_loop.c:5941-6260 chroma_complexity_check_pred (the chroma
// detector: sets ctx->chroma_complexity / cfl_complexity from SAD+variance)
// plus the P3-4 named gate it replaces at md_core.cpp:5886 (the
// pre-CFL CHROMA position of full_loop_core).
//
// Fixture: a salted 32x32 leaf (bwidth_uv == bwidth_uv == 16, 8-bit, blk_org
// at the origin). The SAD arm is driven with pred luma == input luma (y_dist
// = 0) so any chroma SAD strictly exceeds y_dist; CB and CR content are
// salted independently so the COMPONENT_CHROMA_CB / COMPONENT_CHROMA_CR /
// COMPONENT_CHROMA arms are all distinguishable. The variance arm is driven
// with pred == input (SAD fully silent) and an alternating-column chroma
// pattern (block_var >> th = 150) against a flat control plane (var == 0).
//
// The direct unit tests call pipeline::mdc::chromaComplexityCheckPred
// directly; the wiring test drives the same detector through full_loop_core
// with the gate enabled (the new test exercises the named gate).
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

constexpr int kFlComponentLuma = 0;   // COMPONENT_LUMA
constexpr int kFlComponentChroma = 1;  // COMPONENT_CHROMA
constexpr int kFlComponentChromaCb = 2;  // COMPONENT_CHROMA_CB
constexpr int kFlComponentChromaCr = 3;  // COMPONENT_CHROMA_CR

// 32x32 leaf buffers (luma 32x32, chroma 16x16).
std::uint8_t gSrcY[32 * 32];
std::uint8_t gSrcU[16 * 16];
std::uint8_t gSrcV[16 * 16];
std::uint8_t gPredY[32 * 32];
std::uint8_t gPredU[16 * 16];
std::uint8_t gPredV[16 * 16];

void fillPlane(std::uint8_t* p, int n, std::uint8_t v) {
    for (int i = 0; i < n; ++i) p[i] = v;
}

// Alternating-column pattern (block_var >> th = 150): even columns 0, odd
// columns 255. Distinguished from flat planes (var == 0).
void fillAlternating(std::uint8_t* p) {
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            p[r * 16 + c] = static_cast<std::uint8_t>(c % 2 == 0 ? 0 : 255);
}

FlCtx makeCtx() {
    FlCtx ctx = FlCtx{};
    ctx.geom = MdGeom{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.bwidth_uv = 16;
    ctx.geom.bheight_uv = 16;
    ctx.geom.bsize_uv = entropy::BLOCK_16X16;
    ctx.geom.sq_size = 32;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.hbd_md = 0;
    ctx.has_uv = 1;
    ctx.mdStage = 3;
    ctx.cflEnabled = 1;
    ctx.cflCplxTh = 40;  // the gate (cflEnabled && cflCplxTh) + the cfl threshold
    ctx.chromaComplexity = kFlComponentLuma;
    ctx.cflComplexity = kFlComponentLuma;
    ctx.mds_do_chroma = 1;
    return ctx;
}

MdCandBf makeBf() {
    MdCandBf bf = MdCandBf{};
    bf.pred = PicBuf{};
    bf.pred.buf = gPredY;
    bf.pred.stride = 32;
    bf.pred.u_buf = gPredU;
    bf.pred.v_buf = gPredV;
    bf.pred.u_stride = 16;
    bf.pred.v_stride = 16;
    return bf;
}

PicBuf makeInput() {
    PicBuf in = PicBuf{};
    in.buf = gSrcY;
    in.stride = 32;
    in.u_buf = gSrcU;
    in.v_buf = gSrcV;
    in.u_stride = 16;
    in.v_stride = 16;
    in.width = 32;
    in.height = 32;
    in.max_width = 32;
    in.max_height = 32;
    in.border = 0;
    return in;
}

// Copy the luma/chroma planes so pred == input luma (y_dist = 0), leaving
// chroma at the given pred values.
void copyLumaAndChromaInput() {
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) gPredY[r * 32 + c] = gSrcY[r * 32 + c];
}

// =====================================================================
// Direct unit tests: the SAD arm sets chromaComplexity/cflComplexity.
// =====================================================================

TEST_CASE("chroma detector (SAD): cb complex only -> COMPONENT_CHROMA_CB") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gPredY, 32 * 32, 32);  // luma pred (overwritten by copyLumaAndChromaInput)
    fillPlane(gSrcU, 16 * 16, 200);  // u differs from pred
    fillPlane(gSrcV, 16 * 16, 128);  // v identical to pred
    fillPlane(gPredU, 16 * 16, 32);
    fillPlane(gPredV, 16 * 16, 128);
    copyLumaAndChromaInput();  // pred Y == src Y
    // (luma pred set to input; chroma preds remain as above)

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 0 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChromaCb);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (SAD): cr complex only -> COMPONENT_CHROMA_CR") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 200);  // u identical to pred
    fillPlane(gSrcV, 16 * 16, 200);  // v differs from pred
    fillPlane(gPredU, 16 * 16, 200);
    fillPlane(gPredV, 16 * 16, 32);
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 0 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChromaCr);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (SAD): cb and cr complex -> COMPONENT_CHROMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 200);
    fillPlane(gSrcV, 16 * 16, 200);
    fillPlane(gPredU, 16 * 16, 32);
    fillPlane(gPredV, 16 * 16, 32);
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 0 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChroma);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (SAD): nothing complex -> COMPONENT_LUMA, cfl LUMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 128);
    fillPlane(gSrcV, 16 * 16, 128);
    fillPlane(gPredU, 16 * 16, 128);
    fillPlane(gPredV, 16 * 16, 128);
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 0 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentLuma);
    CHECK(ctx.cflComplexity == kFlComponentLuma);
}

TEST_CASE("chroma detector (SAD): entry COMPONENT_CHROMA -> early return") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 200);
    fillPlane(gSrcV, 16 * 16, 128);
    fillPlane(gPredU, 16 * 16, 32);
    fillPlane(gPredV, 16 * 16, 128);
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    ctx.chromaComplexity = kFlComponentChroma;  // already identified complex
    ctx.cflComplexity = kFlComponentChroma;
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 0 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChroma);   // unchanged
    CHECK(ctx.cflComplexity == kFlComponentChroma);  // unchanged
}

// =====================================================================
// Variance arm: SAD fully silent (pred == input), block_var drives the
// outcome.
// =====================================================================

TEST_CASE("chroma detector (variance): cb var high, cr flat -> COMPONENT_CHROMA_CB") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);                  // high cb variance
    std::memset(gSrcV, 128, sizeof(gSrcV));  // flat cr (var == 0)
    std::memcpy(gPredU, gSrcU, sizeof(gSrcU));
    std::memcpy(gPredV, gSrcV, sizeof(gSrcV));
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 1 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChromaCb);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (variance): both var high -> COMPONENT_CHROMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);
    fillAlternating(gSrcV);
    std::memcpy(gPredU, gSrcU, sizeof(gSrcU));
    std::memcpy(gPredV, gSrcV, sizeof(gSrcV));
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 1 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChroma);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (variance): cr var high only -> COMPONENT_CHROMA_CR") {
    fillPlane(gSrcY, 32 * 32, 140);
    std::memset(gSrcU, 128, sizeof(gSrcU));  // flat u (var == 0)
    fillAlternating(gSrcV);                  // high cr variance
    std::memcpy(gPredU, gSrcU, sizeof(gSrcU));
    std::memcpy(gPredV, gSrcV, sizeof(gSrcV));
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 1 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentChromaCr);
    CHECK(ctx.cflComplexity == kFlComponentChroma);
}

TEST_CASE("chroma detector (variance): both planes flat -> COMPONENT_LUMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    std::memset(gSrcU, 128, sizeof(gSrcU));
    std::memset(gSrcV, 128, sizeof(gSrcV));
    std::memcpy(gPredU, gSrcU, sizeof(gSrcU));
    std::memcpy(gPredV, gSrcV, sizeof(gSrcV));
    copyLumaAndChromaInput();

    auto ctx = makeCtx();
    MdCandBf bf = makeBf();
    PicBuf input = makeInput();
    mdc::chromaComplexityCheckPred(&ctx, &bf, input, 0, 1 /*use_var*/);

    CHECK(ctx.chromaComplexity == kFlComponentLuma);
    CHECK(ctx.cflComplexity == kFlComponentLuma);
}

// ========================================================================
// Wiring test: full_loop_core with the named gate enabled (the new test
// exercises the gate). Fixture: a 32x32 leaf, cb complex only. The gate is
// enabled via the first guard arm (cflEnabled && cflCplxTh) with the
// txShortcut fields left at the default (0) so only the gate changes.
// ========================================================================
constexpr int kWiringSentinel = 0x5A;
constexpr int kWiringStub = 4242;

// Rate tables: the CFL/intra-uv families the Section 16 rows need.
struct WiringRates {
    l16_rdo::MdRateEstimationContext me;
};
WiringRates gWiringRates;
bool gWiringRatesInit = [] {
    std::memset(&gWiringRates, 0, sizeof(gWiringRates));
    for (int im = 0; im < INTRA_MODES; ++im)
        for (int uv = 0; uv < UV_INTRA_MODES; ++uv) {
            gWiringRates.me.intraUvModeFacBits[0][im][uv] = 1000 + im * 17 + uv * 5;
            gWiringRates.me.intraUvModeFacBits[1][im][uv] = 1000 + 113 + im * 17 + uv * 5;
        }
    for (int js = 0; js < CFL_JOINT_SIGNS; ++js)
        for (int pl = 0; pl < CFL_PRED_PLANES; ++pl)
            for (int k = 0; k < CFL_ALPHABET_SIZE; ++k)
                gWiringRates.me.cflAlphaFacBits[js][pl][k] = 500 + js * 31 + pl * 23 + k * 7;
    for (int y = 0; y < PALETTE_UV_MODE_CONTEXTS; ++y)
        for (int u = 0; u < 2; ++u) gWiringRates.me.paletteUvModeFacBits[y][u] = 700 + y * 29 + u * 17;
    return true;
}();

std::uint8_t gWiringSrcY[64 * 64];
std::uint8_t gWiringSrcU[32 * 32];
std::uint8_t gWiringSrcV[32 * 32];
std::uint8_t gWiringPredY[64 * 64];
std::uint8_t gWiringPredU[32 * 32];
std::uint8_t gWiringPredV[32 * 32];
std::uint8_t gWiringResY[64 * 64 * 2];
std::uint8_t gWiringResU[32 * 32 * 2];
std::uint8_t gWiringResV[32 * 32 * 2];
std::uint8_t gWiringReconY[64 * 64];
std::uint8_t gWiringReconU[32 * 32];
std::uint8_t gWiringReconV[32 * 32];
std::uint8_t gWiringQuantY[64 * 64 * 4];
std::uint8_t gWiringQuantU[32 * 32 * 4];
std::uint8_t gWiringQuantV[32 * 32 * 4];
std::uint8_t gWiringRecCoeffY[64 * 64 * 4];
std::uint8_t gWiringRecCoeffU[32 * 32 * 4];
std::uint8_t gWiringRecCoeffV[32 * 32 * 4];
std::uint8_t gWiringTxCoeffY[64 * 64 * 4];
std::uint8_t gWiringTxCoeffU[32 * 32 * 4];
std::uint8_t gWiringTxCoeffV[32 * 32 * 4];
std::uint8_t gWiringCflTemp[64 * 64];
std::uint8_t gWiringScratchU[32 * 32];
std::uint8_t gWiringScratchV[32 * 32];
std::int16_t gWiringQ3[1024];
std::uint8_t gWiringLevelsBuf[TX_PAD_2D];
std::int8_t gWiringCoeffContexts[kMaxTxSquare];

struct WiringBuffers {
    PicBuf src, pred, residual, recon, quant, rec_coeff, tx_coeffs, scratch;
};
WiringBuffers gWiringBuf;

// Fixture leaves (identical to the P3-4 replay - the transform/quant/inv
// leaves are the already-pinned l3/l16 primitives).
void wiringEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride,
                    std::int32_t* coeff, int txSize, int bitDepth, int txType, int planeType,
                    int pfShape, std::uint64_t* threeQuadEnergy) {
    (void)user; (void)bitDepth; (void)txType; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) coeff[r * w + c] = static_cast<std::int32_t>(residual[r * residualStride + c]) * 8;
    *threeQuadEnergy = 0;
}
std::uint8_t wiringQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant,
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
void wiringInvRecon(void* user, const std::int32_t* recCoeff, std::uint32_t coeffOffset,
                    std::uint8_t* pred, std::uint32_t predOffset, std::uint32_t predStride,
                    std::uint8_t* rec, std::uint32_t recOffset, std::uint32_t recStride, bool hbd,
                    int txSize, int txType, int planeType, std::uint32_t eob) {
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

void wiringPredIntra(FlCtx& ctx, MdCandBf& bf);

// deterministic fast rate stub (the CFL else arm).
std::uint64_t stubFastRate(mdc::FlCtx&, mdc::MdCandBf&, bool) { return kWiringStub; }

struct WiringRowState {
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
        std::memset(gWiringSrcY, 0, sizeof(gWiringSrcY));
        std::memset(gWiringSrcU, 0, sizeof(gWiringSrcU));
        std::memset(gWiringSrcV, 0, sizeof(gWiringSrcV));
        std::memset(gWiringPredY, kWiringSentinel, sizeof(gWiringPredY));
        std::memset(gWiringPredU, kWiringSentinel, sizeof(gWiringPredU));
        std::memset(gWiringPredV, kWiringSentinel, sizeof(gWiringPredV));
        std::memset(gWiringResY, kWiringSentinel, sizeof(gWiringResY));
        std::memset(gWiringResU, kWiringSentinel, sizeof(gWiringResU));
        std::memset(gWiringResV, kWiringSentinel, sizeof(gWiringResV));
        std::memset(gWiringReconY, kWiringSentinel, sizeof(gWiringReconY));
        std::memset(gWiringReconU, kWiringSentinel, sizeof(gWiringReconU));
        std::memset(gWiringReconV, kWiringSentinel, sizeof(gWiringReconV));
        std::memset(gWiringQuantY, kWiringSentinel, sizeof(gWiringQuantY));
        std::memset(gWiringQuantU, kWiringSentinel, sizeof(gWiringQuantU));
        std::memset(gWiringQuantV, kWiringSentinel, sizeof(gWiringQuantV));
        std::memset(gWiringRecCoeffY, kWiringSentinel, sizeof(gWiringRecCoeffY));
        std::memset(gWiringRecCoeffU, kWiringSentinel, sizeof(gWiringRecCoeffU));
        std::memset(gWiringRecCoeffV, kWiringSentinel, sizeof(gWiringRecCoeffV));
        std::memset(gWiringTxCoeffY, kWiringSentinel, sizeof(gWiringTxCoeffY));
        std::memset(gWiringTxCoeffU, kWiringSentinel, sizeof(gWiringTxCoeffU));
        std::memset(gWiringTxCoeffV, kWiringSentinel, sizeof(gWiringTxCoeffV));
        std::memset(gWiringCflTemp, kWiringSentinel, sizeof(gWiringCflTemp));
        std::memset(gWiringQ3, kWiringSentinel, sizeof(gWiringQ3));
        std::memset(gWiringScratchU, 0xA5, sizeof(gWiringScratchU));
        std::memset(gWiringScratchV, 0xA5, sizeof(gWiringScratchV));

        gWiringBuf.src = PicBuf{};
        gWiringBuf.src.buf = gWiringSrcY; gWiringBuf.src.u_buf = gWiringSrcU; gWiringBuf.src.v_buf = gWiringSrcV;
        gWiringBuf.src.stride = 64; gWiringBuf.src.u_stride = 32; gWiringBuf.src.v_stride = 32;
        gWiringBuf.src.width = 64; gWiringBuf.src.height = 64; gWiringBuf.src.max_width = 64; gWiringBuf.src.max_height = 64;
        gWiringBuf.pred = PicBuf{};
        gWiringBuf.pred.buf = gWiringPredY; gWiringBuf.pred.u_buf = gWiringPredU; gWiringBuf.pred.v_buf = gWiringPredV;
        gWiringBuf.pred.stride = ys; gWiringBuf.pred.u_stride = uvs; gWiringBuf.pred.v_stride = uvs;
        gWiringBuf.residual = PicBuf{};
        gWiringBuf.residual.buf = gWiringResY; gWiringBuf.residual.u_buf = gWiringResU; gWiringBuf.residual.v_buf = gWiringResV;
        gWiringBuf.residual.stride = ys; gWiringBuf.residual.u_stride = uvs; gWiringBuf.residual.v_stride = uvs;
        gWiringBuf.recon = PicBuf{};
        gWiringBuf.recon.buf = gWiringReconY; gWiringBuf.recon.u_buf = gWiringReconU; gWiringBuf.recon.v_buf = gWiringReconV;
        gWiringBuf.recon.stride = ys; gWiringBuf.recon.u_stride = uvs; gWiringBuf.recon.v_stride = uvs;
        gWiringBuf.quant = PicBuf{};
        gWiringBuf.quant.buf = gWiringQuantY; gWiringBuf.quant.u_buf = gWiringQuantU; gWiringBuf.quant.v_buf = gWiringQuantV;
        gWiringBuf.quant.stride = ys; gWiringBuf.quant.u_stride = uvs; gWiringBuf.quant.v_stride = uvs;
        gWiringBuf.rec_coeff = PicBuf{};
        gWiringBuf.rec_coeff.buf = gWiringRecCoeffY; gWiringBuf.rec_coeff.u_buf = gWiringRecCoeffU; gWiringBuf.rec_coeff.v_buf = gWiringRecCoeffV;
        gWiringBuf.rec_coeff.stride = ys; gWiringBuf.rec_coeff.u_stride = uvs; gWiringBuf.rec_coeff.v_stride = uvs;
        gWiringBuf.tx_coeffs = PicBuf{};
        gWiringBuf.tx_coeffs.buf = gWiringTxCoeffY; gWiringBuf.tx_coeffs.u_buf = gWiringTxCoeffU; gWiringBuf.tx_coeffs.v_buf = gWiringTxCoeffV;
        gWiringBuf.tx_coeffs.stride = ys; gWiringBuf.tx_coeffs.u_stride = uvs; gWiringBuf.tx_coeffs.v_stride = uvs;
        gWiringBuf.scratch = PicBuf{};
        gWiringBuf.scratch.buf = gWiringScratchU; gWiringBuf.scratch.u_buf = gWiringScratchU; gWiringBuf.scratch.v_buf = gWiringScratchV;
        gWiringBuf.scratch.stride = 32; gWiringBuf.scratch.u_stride = 32; gWiringBuf.scratch.v_stride = 32;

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
        ctx.spatialSseLevel = 2;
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
        ctx.txMode = 0;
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
        ctx.mdRateEstCtx = &gWiringRates.me;
        ctx.mdLevelsBuf = gWiringLevelsBuf;
        ctx.mdCoeffContexts = gWiringCoeffContexts;
        ctx.txCoeffs = gWiringBuf.tx_coeffs;
        ctx.cfl_temp_luma_recon = gWiringCflTemp;
        ctx.predBufQ3 = gWiringQ3;
        ctx.scratchPrediction = gWiringBuf.scratch;
        ctx.cflItrTh = 0;
        ctx.allowScreenContentTools = 0;
        ctx.allowIntrabcFrame = 0;
        ctx.predTable[0] = &wiringPredIntra;
        ctx.predTable[1] = &wiringPredIntra;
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
        bf.pred = gWiringBuf.pred;
        bf.residual = gWiringBuf.residual;
        bf.recon = gWiringBuf.recon;
        bf.quant = gWiringBuf.quant;
        bf.rec_coeff = gWiringBuf.rec_coeff;
        bf.full_cost = &fullCost;
        bf.full_cost_ssim = &fullCostSsim;
        bf.fast_luma_rate = 0;
        bf.fast_chroma_rate = 0;
        bf.valid_luma_pred = 0;
    }
};

void wiringPredIntra(FlCtx& ctx, MdCandBf& bf) {
    (void)ctx;
    // pred luma == input luma (y_dist = 0); chroma preds at the salted
    // values (gWiringPredU/gWiringPredV), which the detector reads.
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) bf.pred.buf[r * bf.pred.stride + c] = gWiringSrcY[r * 64 + c];
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            bf.pred.u_buf[r * bf.pred.u_stride + c] = gWiringPredU[r * 32 + c];
            bf.pred.v_buf[r * bf.pred.v_stride + c] = gWiringPredV[r * 32 + c];
        }
}

void bindWiringFixtureLeaves(FlCtx& ctx) {
    ctx.fullLoopLeaves.estimateTransformFn = &wiringEstimate;
    ctx.fullLoopLeaves.quantizeInvQuantizeFn = &wiringQuantize;
    ctx.fullLoopLeaves.invTransformReconFn = &wiringInvRecon;
    ctx.fullLoopLeafUser = nullptr;
}

TEST_CASE("wiring: fullLoopCore with the detector gate sets chromaComplexity/cflComplexity") {
    WiringRowState st;
    st.init(entropy::BLOCK_32X32, 0, 0, l16_rdo::DC_PRED);
    bindWiringFixtureLeaves(st.ctx);
    st.ctx.cflEnabled = 1;         // gate arm 1
    st.ctx.cflCplxTh = 40;         // gate on
    st.ctx.cflItrTh = 0;
    st.ctx.mdStage = 3;
    st.ctx.mds_do_chroma = 1;
    st.ctx.mds_do_spatial_sse = 0;
    st.ctx.intraUvFastRateFn = &stubFastRate;
    st.ctx.cfl_prediction_fired = 0;
    st.bf.valid_luma_pred = 1;

    // Salted chroma: luma pred == input (y_dist = 0); u differs from pred
    // (cb SAD > 0); v identical (cr SAD = 0) -> COMPONENT_CHROMA_CB.
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) gWiringSrcY[r * 64 + c] = 140;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) gWiringSrcU[r * 32 + c] = 200;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) gWiringSrcV[r * 32 + c] = 128;

    std::memset(gWiringPredU, 32, 32 * 32);   // pred u differs (SAD > 0)
    std::memset(gWiringPredV, 128, 32 * 32);   // pred v == src v

    pipeline::mdc::fullLoopCore(&st.ctx, &st.bf, gWiringBuf.src, 0);

    CHECK(st.ctx.chromaComplexity == kFlComponentChromaCb);
    CHECK(st.ctx.cflComplexity == kFlComponentChroma);
}

}  // namespace
