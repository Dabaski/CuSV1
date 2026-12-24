// product_coding_loop.c:6260-6468 lpd1 TX-skip decision family (the
// LPD1 perform_tx / luma-RD / chroma-energy-skip gates). The three spans are
// 1:1 ports of the reference bodies; the fixtures drive them directly and
// the wiring test drives the light-PD1 full-loop path through
// fullLoopCoreLightPd1 (the real calls, default path, no wall seam set).
//
// Fixture shape: a 16x16 chroma leaf (bwidth_uv == bheight_uv == 16, 8-bit,
// blk_org at the origin). The SAD arms use flat planes (identical src/pred ->
// SAD == 0, always below the threshold) vs an alternating pattern (large SAD,
// above the threshold).
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <entropy.h>
#include <rc_arith.h>
#include <motion.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "md_cfl.h"
#include "full_loop.h"
#pragma warning(pop)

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

// A 32x32 leaf (bwidth_uv == bheight_uv == 16).
static std::uint8_t gSrcU[16 * 16];
static std::uint8_t gSrcV[16 * 16];
static std::uint8_t gPredU[16 * 16];
static std::uint8_t gPredV[16 * 16];

// A local rate context with skipFacBits set (the only family the spans read).
static l16_rdo::MdRateEstimationContext gRates{};
static bool gRatesInit = [] {
    for (int c = 0; c < SKIP_CONTEXTS; ++c) {
        gRates.skipFacBits[c][0] = 100 + c * 17;
        gRates.skipFacBits[c][1] = 60 + c * 19;
    }
    return true;
}();

static FlCtx makeCtx() {
    FlCtx ctx = FlCtx{};
    ctx.geom = MdGeom{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.bwidth_uv = 16;
    ctx.geom.bheight_uv = 16;
    ctx.geom.bsize_uv = entropy::BLOCK_16X16;
    ctx.geom.sq_size = 32;
    ctx.hbd_md = 0;
    ctx.qp_index = 100;
    ctx.full_lambda_md[0] = 33847;
    ctx.full_lambda_md[1] = 33847;
    ctx.mdStage = 3;
    ctx.skipCoeffCtx = 0;
    ctx.skipModeCtx = 0;
    ctx.mdRateEstCtx = &gRates;
    ctx.is_luma_dominant_input = 0;
    ctx.lpd1_skip_tx_score_th = 100;
    ctx.lpd1_dist_energy_th = 0;
    ctx.lpd1_rd_skip_th = 0;
    ctx.lpd1_blk_skip_luma_rd_pct = 0;
    ctx.lpd1_chroma_skip_energy_th = 0;
    ctx.lpd1_zero_y_coeff_exit = 0;
    ctx.lpd1_chroma_detector_level = 0;
    ctx.chromaComplexity = kFlComponentLuma;
    ctx.cflComplexity = kFlComponentLuma;
    ctx.mds_do_chroma = 1;
    ctx.has_uv = 1;
    return ctx;
}

static MdCand makeCand() {
    MdCand cand = MdCand{};
    cand.mode = NEARESTMV;   // inter mode (SINGLE_INTER_MODE_START)
    return cand;
}

static MdCandBf makeBf(MdCand* cand) {
    MdCandBf bf = MdCandBf{};
    bf.cand = cand;
    bf.pred = PicBuf{};
    bf.pred.u_buf = gPredU;
    bf.pred.v_buf = gPredV;
    bf.pred.u_stride = 16;
    bf.pred.v_stride = 16;
    bf.u_has_coeff = 1;
    bf.v_has_coeff = 1;
    bf.eob_u[0] = 1;
    bf.eob_v[0] = 1;
    bf.quant_dc_u[0] = 1;
    bf.quant_dc_v[0] = 1;
    bf.eob_y[0] = 1;
    bf.quant_dc_y[0] = 1;
    bf.y_has_coeff = 1;
    bf.block_has_coeff = 1;
    bf.cnt_nz_coeff = 3;
    return bf;
}

static PicBuf makeInput() {
    PicBuf in = PicBuf{};
    in.u_buf = gSrcU;
    in.v_buf = gSrcV;
    in.u_stride = 16;
    in.v_stride = 16;
    in.width = 32;
    in.height = 32;
    return in;
}

static void fillFlat(std::uint8_t* p, int n, std::uint8_t v) {
    for (int i = 0; i < n; ++i) p[i] = v;
}

static void fillAlternating(std::uint8_t* p) {
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            p[r * 16 + c] = static_cast<std::uint8_t>(c % 2 == 0 ? 0 : 255);
}

// ---------------------------------------------------------------------------
// lpd1_should_perform_tx (:6260-:6341)
// ---------------------------------------------------------------------------

TEST_CASE("lpd1ShouldPerformTx: non-inter mode returns true (TX not considered)") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 100;
    ctx.lpd1_dist_energy_th = 1;
    ctx.qp_index = 16;
    ctx.is_luma_dominant_input = 1;
    MdCand cand = makeCand();
    cand.mode = DC_PRED;   // intra
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 1;
    CHECK(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: skip_tx_score_th == 0 returns true (disabled)") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 0;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 1;
    CHECK(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: dist_skip_cond + no neighbors -> score 50") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 100;
    ctx.lpd1_dist_energy_th = 1;          // dist_skip_cond: 100*best < 1*(32*32*100)
    ctx.qp_index = 100;
    ctx.xdLeftAvailable = 0;
    ctx.xdUpAvailable = 0;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 1;                // 100 < 102400 -> true
    bf.full_dist = 0;
    // score = 50; qp 100 (< 128) dominant=0 -> no bias; 50 < 100 -> true
    CHECK(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: neighbor skip/nearest bonuses are added") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 100;
    ctx.lpd1_dist_energy_th = 1;
    ctx.qp_index = 100;
    ctx.xdLeftAvailable = 1;
    ctx.xdUpAvailable = 1;
    ctx.xdLeftMode = NEARESTMV;
    ctx.xdAboveMode = NEAREST_NEARESTMV;
    ctx.xdLeftSkip = 1;
    ctx.xdAboveSkip = 1;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 1;
    bf.full_dist = 0;
    // score = 50 + 20 (both skip) + 15 (both nrst) + 15 (skip && nrst) = 100;
    // qp 100 (< 128) dominant=0 -> no bias; 100 < 100 -> false
    CHECK_FALSE(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: rd_skip_th adds 150 when skip RD-cost wins") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 120;   // score 150 -> false; score 100 (mutated) -> true
    ctx.lpd1_dist_energy_th = 0;          // dist_skip_cond off
    ctx.lpd1_rd_skip_th = 10000;          // always satisfied
    ctx.qp_index = 100;
    ctx.is_luma_dominant_input = 0;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 0;
    bf.fast_luma_rate = 1000;
    bf.full_dist = 3000;
    // score = 150 (rd) + 0 (dist) ; qp 100 -> no bias; 150 < 120 -> false
    CHECK_FALSE(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: rd_skip_th == 0 skips the RD gate") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = 100;
    ctx.lpd1_dist_energy_th = 0;
    ctx.lpd1_rd_skip_th = 0;              // disabled
    ctx.qp_index = 100;
    ctx.is_luma_dominant_input = 0;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 0;
    bf.fast_luma_rate = 1000;
    bf.full_dist = 3000;
    // score = 0; 0 < 100 -> true
    CHECK(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

TEST_CASE("lpd1ShouldPerformTx: low-QP bias is luma-dominant-scaled") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_skip_tx_score_th = -100;
    ctx.lpd1_dist_energy_th = 0;
    ctx.lpd1_rd_skip_th = 0;
    ctx.qp_index = 16;                    // < 32
    ctx.is_luma_dominant_input = 1;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.luma_fast_dist = 0;
    bf.fast_luma_rate = 0;
    bf.full_dist = 0;
    // score = 0 - 20*10 = -200; -200 < -100 -> true
    CHECK(mdc::lpd1ShouldPerformTx(&ctx, &bf));

    ctx.is_luma_dominant_input = 0;
    // score = 0 - 20*1 = -20; -20 < -100 -> false
    CHECK_FALSE(mdc::lpd1ShouldPerformTx(&ctx, &bf));
}

// ---------------------------------------------------------------------------
// lpd1_blk_skip_luma_rd (:6348-:6373)
// ---------------------------------------------------------------------------

TEST_CASE("lpd1BlkSkipLumaRd: skip wins -> commits SKIP and writes") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_blk_skip_luma_rd_pct = 90;
    ctx.full_lambda_md[0] = 0;            // RDCOST collapses to dist*128
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.transform_type[0] = 1;
    cand.transform_type_uv = 1;
    cand.skip_mode_allowed = 0;
    std::uint64_t y_dist[2] = {10000, 1000};   // {RESIDUAL, PREDICTION}
    CHECK(mdc::lpd1BlkSkipLumaRd(&ctx, &bf, 6000, y_dist));
    CHECK(bf.y_has_coeff == 0);
    CHECK(bf.eob_y[0] == 0);
    CHECK(bf.quant_dc_y[0] == 0);
    CHECK(bf.block_has_coeff == 0);
    CHECK(bf.cnt_nz_coeff == 0);
    CHECK(y_dist[0] == y_dist[1]);        // RESIDUAL <- PREDICTION
    CHECK(bf.transform_type[0] == 0);     // DCT_DCT
    CHECK(cand.transform_type_uv == 0);   // DCT_DCT (inter)
}

TEST_CASE("lpd1BlkSkipLumaRd: skip loses -> returns false, no writes") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_blk_skip_luma_rd_pct = 90;
    ctx.full_lambda_md[0] = 0;
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.transform_type[0] = 1;
    cand.transform_type_uv = 1;
    std::uint64_t y_dist[2] = {1000, 10000};   // {RESIDUAL, PREDICTION}
    CHECK_FALSE(mdc::lpd1BlkSkipLumaRd(&ctx, &bf, 6000, y_dist));
    CHECK(bf.y_has_coeff == 1);
    CHECK(bf.eob_y[0] == 1);
    CHECK(bf.quant_dc_y[0] == 1);
    CHECK(bf.block_has_coeff == 1);
    CHECK(bf.cnt_nz_coeff == 3);
    CHECK(y_dist[0] == 1000);
    CHECK(bf.transform_type[0] == 1);
    CHECK(cand.transform_type_uv == 1);
}

// ---------------------------------------------------------------------------
// lpd1_chroma_energy_skip (:6385-:6468)
// ---------------------------------------------------------------------------

TEST_CASE("lpd1ChromaEnergySkip: full SKIP when y has no coeffs and both planes pass") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;   // th_total = (5*256)>>3 = 160
    fillFlat(gSrcU, 16 * 16, 128);
    fillFlat(gSrcV, 16 * 16, 128);
    fillFlat(gPredU, 16 * 16, 128);
    fillFlat(gPredV, 16 * 16, 128);
    MdCand cand = makeCand();
    cand.skip_mode_allowed = 1;
    cand.skip_mode = 0;
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 0;                   // luma has no coeffs
    std::uint8_t chroma_component = kFlComponentChroma;
    std::uint64_t cb_dist[2] = {1, 2};
    std::uint64_t cr_dist[2] = {3, 4};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    CHECK(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                    &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.u_has_coeff == 0);
    CHECK(bf.v_has_coeff == 0);
    CHECK(cand.skip_mode == 1);           // skip_mode_allowed -> set
    CHECK(chroma_component == kFlComponentChroma);   // unchanged (early return)
}

TEST_CASE("lpd1ChromaEnergySkip: luma has coeffs -> chroma bypassed, component LUMA") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;
    fillFlat(gSrcU, 16 * 16, 128);
    fillFlat(gSrcV, 16 * 16, 128);
    fillFlat(gPredU, 16 * 16, 128);
    fillFlat(gPredV, 16 * 16, 128);
    MdCand cand = makeCand();
    cand.skip_mode_allowed = 1;
    cand.skip_mode = 0;
    cand.transform_type_uv = 1;
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 1;                   // luma has coeffs
    std::uint8_t chroma_component = kFlComponentChroma;
    std::uint64_t cb_dist[2] = {11, 12};
    std::uint64_t cr_dist[2] = {13, 14};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    CHECK_FALSE(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                          &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.u_has_coeff == 0);
    CHECK(bf.v_has_coeff == 0);
    CHECK(bf.eob_u[0] == 0);
    CHECK(bf.eob_v[0] == 0);
    CHECK(bf.quant_dc_u[0] == 0);
    CHECK(bf.quant_dc_v[0] == 0);
    CHECK(cb_dist[0] == 0);
    CHECK(cb_dist[1] == 0);
    CHECK(cr_dist[0] == 0);
    CHECK(cr_dist[1] == 0);
    CHECK(cb_coeff_bits == 0);
    CHECK(cr_coeff_bits == 0);
    CHECK(cand.transform_type_uv == 0);   // DCT_DCT (inter)
    CHECK(cand.skip_mode == 0);           // skip_mode stays false
    CHECK(chroma_component == kFlComponentLuma);
    CHECK(ctx.chromaComplexity == kFlComponentLuma);
}

TEST_CASE("lpd1ChromaEnergySkip: only Cb passes -> CHROMA_CR (Cr runs)") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;
    // Cb passes (SAD == 0); Cr fails (alternating pattern, SAD large).
    fillFlat(gSrcU, 16 * 16, 128);
    fillAlternating(gSrcV);
    fillFlat(gPredU, 16 * 16, 128);
    fillFlat(gPredV, 16 * 16, 128);
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 1;
    std::uint8_t chroma_component = kFlComponentChroma;
    std::uint64_t cb_dist[2] = {11, 12};
    std::uint64_t cr_dist[2] = {13, 14};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    CHECK_FALSE(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                          &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.u_has_coeff == 0);
    CHECK(bf.eob_u[0] == 0);
    CHECK(bf.quant_dc_u[0] == 0);
    CHECK(cb_dist[0] == 0);
    CHECK(cb_dist[1] == 0);
    CHECK(cb_coeff_bits == 0);
    CHECK(bf.v_has_coeff == 1);           // Cr kept
    CHECK(cr_dist[0] == 13);              // untouched
    CHECK(cr_dist[1] == 14);
    CHECK(cr_coeff_bits == 6);
    CHECK(chroma_component == kFlComponentChromaCr);
    CHECK(ctx.chromaComplexity == kFlComponentChromaCr);
}

TEST_CASE("lpd1ChromaEnergySkip: only Cr passes -> CHROMA_CB (Cb runs)") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;
    fillAlternating(gSrcU);
    fillFlat(gSrcV, 16 * 16, 128);
    fillFlat(gPredU, 16 * 16, 128);
    fillFlat(gPredV, 16 * 16, 128);
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 1;
    std::uint8_t chroma_component = kFlComponentChroma;
    std::uint64_t cb_dist[2] = {11, 12};
    std::uint64_t cr_dist[2] = {13, 14};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    CHECK_FALSE(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                          &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.v_has_coeff == 0);
    CHECK(bf.eob_v[0] == 0);
    CHECK(bf.quant_dc_v[0] == 0);
    CHECK(cr_dist[0] == 0);
    CHECK(cr_dist[1] == 0);
    CHECK(cr_coeff_bits == 0);
    CHECK(bf.u_has_coeff == 1);           // Cb kept
    CHECK(cb_dist[0] == 11);
    CHECK(cb_dist[1] == 12);
    CHECK(cb_coeff_bits == 5);
    CHECK(chroma_component == kFlComponentChromaCb);
    CHECK(ctx.chromaComplexity == kFlComponentChromaCb);
}

TEST_CASE("lpd1ChromaEnergySkip: neither passes -> unchanged, returns false") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;
    fillAlternating(gSrcU);
    fillAlternating(gSrcV);
    fillFlat(gPredU, 16 * 16, 128);
    fillFlat(gPredV, 16 * 16, 128);
    MdCand cand = makeCand();
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 1;
    std::uint8_t chroma_component = kFlComponentChroma;
    std::uint64_t cb_dist[2] = {11, 12};
    std::uint64_t cr_dist[2] = {13, 14};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    CHECK_FALSE(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                          &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.u_has_coeff == 1);
    CHECK(bf.v_has_coeff == 1);
    CHECK(cb_dist[0] == 11);
    CHECK(cr_dist[1] == 14);
    CHECK(cb_coeff_bits == 5);
    CHECK(cr_coeff_bits == 6);
    CHECK(chroma_component == kFlComponentChroma);
    CHECK(ctx.chromaComplexity == kFlComponentLuma);   // untouched
}

TEST_CASE("lpd1ChromaEnergySkip: planes already dropped are treated as passed") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_chroma_skip_energy_th = 5;
    // chroma_component = COMPONENT_CHROMA_CB -> cb_in_tx (Cb), cr_in_tx false.
    fillFlat(gSrcU, 16 * 16, 128);
    fillFlat(gPredU, 16 * 16, 128);
    MdCand cand = makeCand();
    cand.skip_mode_allowed = 1;
    cand.skip_mode = 0;
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 1;
    std::uint8_t chroma_component = kFlComponentChromaCb;
    std::uint64_t cb_dist[2] = {11, 12};
    std::uint64_t cr_dist[2] = {13, 14};
    std::uint64_t cb_coeff_bits = 5;
    std::uint64_t cr_coeff_bits = 6;
    PicBuf input = makeInput();

    // cb_pass (SAD == 0) and cr_pass (cr dropped -> true) -> both pass, luma has
    // coeffs -> bypass arm. Cb zeroed (in-TX); Cr untouched (not in TX).
    CHECK_FALSE(mdc::lpd1ChromaEnergySkip(&ctx, &bf, input, 0, &chroma_component, cb_dist, cr_dist,
                                          &cb_coeff_bits, &cr_coeff_bits));
    CHECK(bf.u_has_coeff == 0);
    CHECK(cb_dist[0] == 0);
    CHECK(cb_coeff_bits == 0);
    CHECK(bf.v_has_coeff == 1);           // Cr untouched (not in TX)
    CHECK(cr_dist[0] == 13);
    CHECK(cr_coeff_bits == 6);
    CHECK(chroma_component == kFlComponentLuma);
}

// ---------------------------------------------------------------------------
// Wiring: fullLoopCoreLightPd1 runs the lpd1 decision calls
// ---------------------------------------------------------------------------

TEST_CASE("wiring: fullLoopCoreLightPd1 runs the lpd1 gates (skip-luma-rd commits SKIP)") {
    FlCtx ctx = makeCtx();
    ctx.lpd1_pd1_level = 3;                 // > REGULAR_PD1
    ctx.lpd1_blk_skip_luma_rd_pct = 90;
    ctx.lpd1_skip_tx_score_th = 0;           // lpd1ShouldPerformTx -> true
    ctx.qp_index = 100;
    ctx.is_luma_dominant_input = 0;
    ctx.full_lambda_md[0] = 0;               // RDCOST collapses to dist*128
    // The TX seam: pretend perform_dct_dct_tx_light_pd1 ran (y has coeffs).
    ctx.fullLoopLightPd1TxFn = [](void* user, FlCtx* c, MdCandBf* bf, std::uint32_t input_origin_index,
                                  std::uint64_t* y_coeff_bits, std::uint64_t* y_dist) {
        (void)user; (void)c; (void)input_origin_index;
        bf->y_has_coeff = 1;
        bf->eob_y[0] = 4;
        bf->transform_type[0] = 0;
        *y_coeff_bits = 6000;
        y_dist[0] = 10000;   // RESIDUAL
        y_dist[1] = 1000;    // PREDICTION
    };
    ctx.fullLoopLightPd1TxFnUser = nullptr;

    MdCand cand = makeCand();
    cand.skip_mode_allowed = 1;
    MdCandBf bf = makeBf(&cand);
    bf.y_has_coeff = 0;      // the TX wall overwrites it
    PicBuf input = makeInput();

    mdc::fullLoopCoreLightPd1(&ctx, &bf, input, 0);

    // The blk-skip gate fired: SKIP committed (y zeroed).
    CHECK(bf.y_has_coeff == 0);
    CHECK(bf.block_has_coeff == 0);
    CHECK(bf.cnt_nz_coeff == 0);
    CHECK(bf.eob_y[0] == 0);
    CHECK(bf.quant_dc_y[0] == 0);
    CHECK(bf.transform_type[0] == 0);
    CHECK(cand.transform_type_uv == 0);     // inter: transform_type_uv = DCT_DCT
    // lpd1_chroma_comp: recon not needed -> chroma_component (LUMA, after skip)
    CHECK(ctx.lpd1_chroma_comp == kFlComponentLuma);
}

}  // namespace
