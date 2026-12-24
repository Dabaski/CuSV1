// product_coding_loop.c:6071-:6260 chroma_complexity_check (the LPD1
// chroma detector: SAD + variance arms, returns COMPONENT_TYPE).
// The port under test is mdc::chromaComplexityCheckLightPd1.
//
// Fixture: a 32x32 leaf (bwidth_uv == bheight_uv == 16, 8-bit, blk_org at the
// origin, non-inter DC_PRED by default, lpd1_pd1_level = 3). Real leaf helpers
// (mefnVf / nxmSadKernelHelper / sad16b).
//
// The inter arm needs a ref_pic in ctx->refPicArr[list][ref] - the fixture
// provides one for the inter-mode tests.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <entropy.h>
#include <rc_arith.h>
#include <motion.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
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
static std::uint8_t gSrcY[32 * 32];
static std::uint8_t gSrcU[16 * 16];
static std::uint8_t gSrcV[16 * 16];
static std::uint8_t gRefY[32 * 32];
static std::uint8_t gRefU[16 * 16];
static std::uint8_t gRefV[16 * 16];

// Static input/ref PicBuf fixtures (the ctx->refPicArr points at the static ref).
static PicBuf gInput = [] {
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
}();

static PicBuf gRefPic = [] {
    PicBuf in = PicBuf{};
    in.buf = gRefY;
    in.stride = 32;
    in.u_buf = gRefU;
    in.v_buf = gRefV;
    in.u_stride = 16;
    in.v_stride = 16;
    in.width = 32;
    in.height = 32;
    in.max_width = 32;
    in.max_height = 32;
    in.border = 0;
    return in;
}();

static void fillPlane(std::uint8_t* p, int n, std::uint8_t v) {
    for (int i = 0; i < n; ++i) p[i] = v;
}

// Alternating-column pattern (block_var > th): even columns 0, odd 255.
static void fillAlternating(std::uint8_t* p) {
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            p[r * 16 + c] = static_cast<std::uint8_t>(c % 2 == 0 ? 0 : 255);
}

static FlCtx makeCtx(std::uint8_t chromaDetectorLevel) {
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
    ctx.lpd1_pd1_level = 3;
    ctx.lpd1_chroma_detector_level = chromaDetectorLevel;
    ctx.lpd1_use_uv_shortcuts_on_y_coeffs = 0;
    ctx.chromaComplexity = kFlComponentLuma;
    ctx.cflComplexity = kFlComponentLuma;
    ctx.mds_do_chroma = 1;
    return ctx;
}

static MdCand makeIntraCand() {
    MdCand cand = MdCand{};
    cand.mode = DC_PRED;   // intra (mode < INTRA_MODES)
    cand.use_intrabc = 0;
    cand.ref_frame[0] = 0;
    cand.ref_frame[1] = 0;
    cand.mv_as_int[0] = 0;
    cand.mv_as_int[1] = 0;
    cand.tx_depth = 0;
    cand.skip_mode = 0;
    return cand;
}

static MdCand makeInterCand() {
    MdCand cand = MdCand{};
    cand.mode = NEARESTMV;   // inter (mode >= NEARESTMV)
    cand.use_intrabc = 0;
    cand.ref_frame[0] = 0;   // last frame (kLastFrame)
    cand.ref_frame[1] = 0;
    cand.mv_as_int[0] = 0;   // mv (0, 0) >> 3 = (0, 0)
    cand.mv_as_int[1] = 0;
    cand.tx_depth = 0;
    cand.skip_mode = 0;
    return cand;
}

// =====================================================================
// Intra arm (variance-driven) - lpd1_pd1_level = 3 -> th = 150.
// =====================================================================

TEST_CASE("light-PD1 chroma detector (intra): cb+cr complex -> COMPONENT_CHROMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);
    fillAlternating(gSrcV);

    auto ctx = makeCtx(3);
    MdCand cand = makeIntraCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0 /*input_cb_origin_in_index*/);

    CHECK(rc == kFlComponentChroma);
}

TEST_CASE("light-PD1 chroma detector (intra): nothing complex -> COMPONENT_LUMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 128);
    fillPlane(gSrcV, 16 * 16, 128);

    auto ctx = makeCtx(3);
    MdCand cand = makeIntraCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentLuma);
}

// =====================================================================
// Intra arm: variance thresholds (th = 75 for level <= 1, th = 150 for
// level >= 2). A block_var in (75, 150] fires at level 1 but not at level 3.
// =====================================================================

TEST_CASE("light-PD1 chroma detector (intra): th = 75 at level 1 (cb-only complex)") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);
    fillPlane(gSrcV, 16 * 16, 128);   // flat -> var == 0

    auto ctx = makeCtx(1);
    MdCand cand = makeIntraCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);
    CHECK(rc == kFlComponentChromaCb);
}

TEST_CASE("light-PD1 chroma detector (intra): th = 150 at level 3 (same block_var -> cb-only still complex)") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);
    fillPlane(gSrcV, 16 * 16, 128);   // flat -> var == 0

    auto ctx = makeCtx(3);
    MdCand cand = makeIntraCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);
    CHECK(rc == kFlComponentChromaCb);
}

// =====================================================================
// Early return: entry chromaComplexity == COMPONENT_CHROMA -> unchanged.
// =====================================================================

TEST_CASE("light-PD1 chroma detector: entry COMPONENT_CHROMA -> early return (unchanged)") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillAlternating(gSrcU);
    fillAlternating(gSrcV);

    auto ctx = makeCtx(3);
    ctx.chromaComplexity = kFlComponentChroma;   // already identified complex
    MdCand cand = makeIntraCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentChroma);
}

// =====================================================================
// Inter arm (SAD-driven) - lpd1_pd1_level = 3.
// =====================================================================

TEST_CASE("light-PD1 chroma detector (inter): cb complex only -> COMPONENT_CHROMA_CB") {
    // Y: input == ref (y_dist = 0). U: input differs from ref (cb_dist > 0).
    // V: input == ref (cr_dist = 0).
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gRefY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 200);
    fillPlane(gRefU, 16 * 16, 32);
    fillPlane(gSrcV, 16 * 16, 128);
    fillPlane(gRefV, 16 * 16, 128);

    auto ctx = makeCtx(3);
    ctx.refPicArr[0][0] = &gRefPic;
    ctx.refPicArr[0][1] = &gRefPic;
    MdCand cand = makeInterCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentChromaCb);
}

TEST_CASE("light-PD1 chroma detector (inter): cb+cr complex -> COMPONENT_CHROMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gRefY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 200);
    fillPlane(gRefU, 16 * 16, 32);
    fillPlane(gSrcV, 16 * 16, 200);
    fillPlane(gRefV, 16 * 16, 32);

    auto ctx = makeCtx(3);
    ctx.refPicArr[0][0] = &gRefPic;
    ctx.refPicArr[0][1] = &gRefPic;
    MdCand cand = makeInterCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentChroma);
}

TEST_CASE("light-PD1 chroma detector (inter): nothing complex -> COMPONENT_LUMA") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gRefY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 128);
    fillPlane(gRefU, 16 * 16, 128);
    fillPlane(gSrcV, 16 * 16, 128);
    fillPlane(gRefV, 16 * 16, 128);

    auto ctx = makeCtx(3);
    ctx.refPicArr[0][0] = &gRefPic;
    ctx.refPicArr[0][1] = &gRefPic;
    MdCand cand = makeInterCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentLuma);
}

TEST_CASE("light-PD1 chroma detector (inter): cr complex only -> COMPONENT_CHROMA_CR") {
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gRefY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 128);
    fillPlane(gRefU, 16 * 16, 128);
    fillPlane(gSrcV, 16 * 16, 200);
    fillPlane(gRefV, 16 * 16, 32);

    auto ctx = makeCtx(3);
    ctx.refPicArr[0][0] = &gRefPic;
    ctx.refPicArr[0][1] = &gRefPic;
    MdCand cand = makeInterCand();
    const int rc = mdc::chromaComplexityCheckLightPd1(&ctx, &cand, gInput, 0);

    CHECK(rc == kFlComponentChromaCr);
}

// =====================================================================
// Wiring: fullLoopCoreLightPd1 runs the real detector (no assert(false)).
// =====================================================================

TEST_CASE("wiring: fullLoopCoreLightPd1 runs the detect chroma gate (no assert)") {
    // Intra DC_PRED block, zero residual -> no luma coeffs -> perform_chroma
    // is forced false so the detector gate fires. Flat chroma -> LUMA.
    fillPlane(gSrcY, 32 * 32, 140);
    fillPlane(gSrcU, 16 * 16, 128);
    fillPlane(gSrcV, 16 * 16, 128);

    auto ctx = makeCtx(3);
    ctx.lpd1_zero_y_coeff_exit = 1;   // force perform_chroma = false
    ctx.lpd1_skip_tx_score_th = 0;     // lpd1ShouldPerformTx -> true
    ctx.lpd1_blk_skip_luma_rd_pct = 0;
    ctx.lpd1_chroma_skip_energy_th = 0;
    ctx.lpd1_use_uv_shortcuts_on_y_coeffs = 0;
    ctx.useTxShortcutsMds3 = 0;
    ctx.chromaComplexity = kFlComponentLuma;
    ctx.cflComplexity = kFlComponentLuma;
    ctx.do_md_recon = 0;
    // TX seam (the TX path is exercised by the l6 TX test; we want this test
    // to verify the gate only). No coeffs -> block_has_coeff == 0 -> gate fires.
    ctx.fullLoopLightPd1TxFn = [](void* user, FlCtx* c, MdCandBf* bf, std::uint32_t input_origin_index,
                                  std::uint64_t* y_coeff_bits, std::uint64_t* y_dist) {
        (void)user; (void)c; (void)input_origin_index;
        bf->y_has_coeff = 0;
        bf->eob_y[0] = 0;
        bf->transform_type[0] = 0;
        *y_coeff_bits = 6000;
        y_dist[0] = 0;
        y_dist[1] = 0;
    };
    ctx.fullLoopLightPd1TxFnUser = nullptr;

    MdCand cand = makeIntraCand();
    cand.skip_mode_allowed = 0;
    cand.skip_mode = 0;
    MdCandBf bf = MdCandBf{};
    bf.cand = &cand;
    bf.pred = PicBuf{};
    bf.pred.u_buf = gSrcU;
    bf.pred.v_buf = gSrcV;
    bf.pred.u_stride = 16;
    bf.pred.v_stride = 16;
    bf.u_has_coeff = 1;
    bf.v_has_coeff = 1;
    bf.eob_u[0] = 1;
    bf.eob_v[0] = 1;
    bf.quant_dc_u[0] = 1;
    bf.quant_dc_v[0] = 1;
    bf.eob_y[0] = 0;
    bf.quant_dc_y[0] = 0;
    bf.y_has_coeff = 0;

    mdc::fullLoopCoreLightPd1(&ctx, &bf, gInput, 0);

    // The detector fired (no assert) and produced COMPONENT_LUMA for flat chroma.
    CHECK(ctx.lpd1_chroma_comp == kFlComponentLuma);
}

}  // namespace
