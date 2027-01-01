// P3-6c/P3-6d: the tx_type_search gate settlement and the multi-type TXT
// search (md_core.cpp txTypeSearch, product_coding_loop.c:4534-:5037).
//
// Oracle: the pinned build's own conditions (inter_decision.cpp:2199-:2229):
// acBias = 0.0 (:2199), tuneSsimLevel = 0 (:2202; tune = 0, TUNE_VQ),
// updateSkipCtxDcSignCtx = 0 (:2210), txtEnabled = 3 (:2229).
// The settled contract:
//   - the multi-type TXT arm (the reference's non-DCT_DCT candidates,
//     product_coding_loop.c:4648-:4907) is implemented for the reachable
//     candidates: the tx-type group walk, the ext-tx-used filter, the
//     txt_rate_cost_th skip (:4663-:4672), the per-tx-type scratch buffers,
//     the satd early exit (:4695-:4709) and copy_txt_data (:4214-:4246).
//     Under reduced_tx_set = 1 the inter ext-tx set is DCT_IDTX, so the
//     reachable candidates are DCT_DCT (group 0) and IDTX (group 4).
//     The ssim full-cost pass (:4911-:4958) stays a documented no-op: the
//     pinned build forces tuneSsimLevel == 0.
//   - the three dead-in-pinned-build arms (ac_bias/psy full distortion,
//     tune_ssim full distortion, update_skip_ctx_dc_sign_ctx) carry documented
//     no-op comments, not asserts.
// The behavioral test drives performTxPartitioning under the pinned-build
// conditions and pins the landed DCT-only results (transform_type, eob,
// quant_dc, y_coeff_bits). The source pins the code shape (the settled
// gates); the behavioral test pins the landed results.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using namespace l16_rdo;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

// Distinctive DC the quantize fixture returns (the reference returns 0 in the
// pinned build: full_loop.c:1747-:1749 - the port's propagation is what the
// wiring pin checks).
constexpr std::uint8_t kFixtureDc = 77;

// Fixture leaves (independent transcription of the fixture arithmetic):
// residual -> coeff (x8) -> quant (/q) -> recon (x q); eob = last scan position
// with a non-zero quantized coefficient.
void fixtureEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride,
                            std::int32_t* coeff, int txSize, int bitDepth, int txType, int planeType,
                            int pfShape, std::uint64_t* threeQuadEnergy) {
    (void)user; (void)bitDepth; (void)txType; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) coeff[r * w + c] = static_cast<std::int32_t>(residual[r * residualStride + c]) * 8;
    *threeQuadEnergy = 0;
}
std::uint8_t fixtureQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant, std::int32_t* recon,
                             std::uint32_t qindex, std::int32_t segQp, int txSize, std::uint16_t* eob,
                             int componentType, int bitDepth, int txType, std::int16_t txbSkip,
                             std::int16_t dcSign, int predMode, std::uint32_t lambda, bool isEncodePass) {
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
    return kFixtureDc;
}
void fixtureInvRecon(void* user, const std::int32_t* recCoeff, std::uint32_t coeffOffset, std::uint8_t* pred,
                     std::uint32_t predOffset, std::uint32_t predStride, std::uint8_t* rec,
                     std::uint32_t recOffset, std::uint32_t recStride, bool hbd, int txSize, int txType,
                     int planeType, std::uint32_t eob) {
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

struct GateFixture {
    // 32x32 block, NEARESTMV (inter), tx_depth 0. The residual is int16
    // (the port reads it as int16 through the byte-pointer convention).
    std::int16_t residual[32 * 32];
    std::uint8_t pred[32 * 32];
    std::uint8_t recon[32 * 32];
    std::uint8_t quant[32 * 32 * 4];
    std::uint8_t recCoeff[32 * 32 * 4];
    std::uint8_t txCoeffs[32 * 32 * 4];
    std::uint8_t input[32 * 32];
    PicBuf src, predBuf, residualBuf, reconBuf, quantBuf, recCoeffBuf, txCoeffsBuf;

    void init() {
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                residual[r * 32 + c] = 0;
                pred[r * 32 + c] = static_cast<std::uint8_t>(100 + ((r * 7 + c * 3) % 23));
                input[r * 32 + c] = static_cast<std::uint8_t>(120 + ((r * 5 + c * 11) % 19));
            }
        // Sparse deterministic residual (the fixture arithmetic pins eob).
        residual[0] = 50;
        residual[1] = 30;
        std::memset(quant, 0, sizeof(quant));
        std::memset(recCoeff, 0, sizeof(recCoeff));
        std::memset(txCoeffs, 0, sizeof(txCoeffs));
        std::memset(recon, 0, sizeof(recon));

        src = PicBuf{};
        src.buf = input; src.stride = 32; src.width = 32; src.height = 32; src.max_width = 32; src.max_height = 32;
        predBuf = PicBuf{};
        predBuf.buf = pred; predBuf.stride = 32; predBuf.width = 32; predBuf.height = 32;
        predBuf.max_width = 32; predBuf.max_height = 32;
        residualBuf = PicBuf{};
        residualBuf.buf = reinterpret_cast<std::uint8_t*>(residual); residualBuf.stride = 32;
        residualBuf.width = 32; residualBuf.height = 32; residualBuf.max_width = 32; residualBuf.max_height = 32;
        reconBuf = PicBuf{};
        reconBuf.buf = recon; reconBuf.stride = 32; reconBuf.width = 32; reconBuf.height = 32;
        reconBuf.max_width = 32; reconBuf.max_height = 32;
        quantBuf = PicBuf{};
        quantBuf.buf = quant; quantBuf.stride = 32 * 4;
        recCoeffBuf = PicBuf{};
        recCoeffBuf.buf = recCoeff; recCoeffBuf.stride = 32 * 4;
        txCoeffsBuf = PicBuf{};
        txCoeffsBuf.buf = txCoeffs; txCoeffsBuf.stride = 32 * 4;
    }

    // The fixture's expected eob (independent transcription of the fixture
    // arithmetic over the same scan order).
    std::uint16_t expectedEob() const {
        const int txSize = entropy::TX_32X32;
        const int w = txSizeWideL16[txSize];
        const int h = txSizeHighL16[txSize];
        const int n = w * h;
        std::vector<std::int32_t> coeff(n, 0);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) {
                const int idx = r * 32 + c;
                coeff[r * w + c] = static_cast<std::int32_t>(residual[idx]) * 8;
            }
        std::vector<std::int32_t> quantArr(n, 0);
        for (int i = 0; i < n; ++i) {
            const int q = (i == 0) ? 93 : 112;
            quantArr[i] = coeff[i] / q;
        }
        const std::int16_t* scan = getScanOrder(txSize, 0 /* DCT_DCT */).scan;
        std::uint16_t e = 0;
        for (int i = 0; i < n; ++i) {
            if (quantArr[scan[i]] != 0) e = static_cast<std::uint16_t>(i + 1);
        }
        return e;
    }
};

GateFixture gFx;

// The txTypeSearch span (product_coding_loop.c:4534-:5037) from the
// function signature to the next function's comment block. Scoping the pin to
// this span keeps the source-text checks from matching the identical assert
// text in the performDctDctTx / performTxPartitioning surfaces (P3-4/P3-6b).
std::string readTxTypeSearchSpan() {
    std::ifstream f(std::string(REPO_ROOT) + "/src/l6_pipeline/md_core.cpp");
    REQUIRE(f.good());
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string src = ss.str();
    const std::string startMarker = "void txTypeSearch(";
    const std::string endMarker = "// product_coding_loop.c:5222-:5371 perform_tx_partitioning";
    const std::size_t start = src.find(startMarker);
    REQUIRE(start != std::string::npos);
    const std::size_t end = src.find(endMarker, start);
    REQUIRE(end != std::string::npos);
    return src.substr(start, end - start);
}

TEST_CASE("tx_type_search gates: the three dead-in-pinned-build arms are documented no-ops") {
    const std::string src = readTxTypeSearchSpan();
    // The three dead-in-pinned-build arms carry no assert:
    CHECK(src.find("assert(effective_ac_bias") == std::string::npos);
    CHECK(src.find("assert(ctx->tuneSsimLevel") == std::string::npos);
    CHECK(src.find("assert(ctx->updateSkipCtxDcSignCtx") == std::string::npos);
    // Each carries a documented no-op comment naming the reference lines:
    CHECK(src.find("effective_ac_bias") != std::string::npos);
    CHECK(src.find("product_coding_loop.c:4777") != std::string::npos);
    CHECK(src.find("tuneSsimLevel") != std::string::npos);
    CHECK(src.find("product_coding_loop.c:4911") != std::string::npos);
    CHECK(src.find("update_skip_ctx_dc_sign_ctx") != std::string::npos);
    CHECK(src.find("product_coding_loop.c:4620") != std::string::npos);
    // The settled shape: the three arms are documented no-ops, not ports. Each
    // dead arm's comment carries the distinctive no-op contract phrase, and
    // the reference-line citations pin that the comment documents the arm.
    std::size_t noOpCount = 0;
    for (std::size_t pos = 0; (pos = src.find("no-op", pos)) != std::string::npos; pos += 1) {
        ++noOpCount;
    }
    CHECK(noOpCount >= 3);
}

TEST_CASE("tx_type_search gates: the multi-type TXT arm is implemented (P3-6d)") {
    const std::string src = readTxTypeSearchSpan();
    // P3-6d: the multi-type arm is ported; the old gate assert is gone and the
    // reference loop pieces are present in the span.
    CHECK(src.find("assert(only_dct_dct") == std::string::npos);
    CHECK(src.find("getTxTypeGroup") != std::string::npos);
    CHECK(src.find("av1ExtTxUsed") != std::string::npos);
    CHECK(src.find("copyTxtData") != std::string::npos);
    CHECK(src.find("txtRateCostTh") != std::string::npos);
    CHECK(src.find("satd_early_exit_th") != std::string::npos);
}

TEST_CASE("tx_type_search gates: pinned-build call produces the landed DCT-only results") {
    pipeline::buildTxOrg();
    gFx.init();
    FlCtx ctx{};
    MdCand cand{};
    MdCandBf bf{};
    MdGeom geom{};

    geom.bsize = entropy::BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    geom.bwidth_uv = 16;
    geom.bheight_uv = 16;
    geom.sq_size = 32;
    ctx.geom = geom;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.hbd_md = 0;
    ctx.mds_subres_step = 0;
    ctx.mds_do_spatial_sse = 1;
    ctx.pfShape = 0;
    ctx.mdStage = 3;
    ctx.useTxShortcutsMds3 = 0;
    ctx.txShortcutApplyPfOnCoeffs = 0;
    ctx.performMds1 = 1;
    ctx.txsPrevDepthCoeffExitTh = 0;
    ctx.txsQuadrantThSf = 0;
    ctx.txMode = 0;
    ctx.alignedWidth = 64;
    ctx.alignedHeight = 64;
    ctx.updateSkipCtxDcSignCtx = 0;
    ctx.acBias = 0.0;
    ctx.acBiasIsISlice = 0;
    ctx.acBiasTemporalLayerIndex = 0;
    ctx.tuneSsimLevel = 0;
    ctx.coeffRateEstLvl = 2;
    ctx.segQpOffset = 0;
    ctx.full_lambda_md[0] = 33847;
    ctx.full_lambda_md[1] = 33847;
    ctx.txCoeffs = gFx.txCoeffsBuf;
    ctx.fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
    ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
    ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
    ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    ctx.fullLoopLeafUser = nullptr;

    cand.mode = NEARESTMV;
    cand.use_intrabc = 0;
    cand.tx_depth = 0;

    bf.cand = &cand;
    bf.pred = gFx.predBuf;
    bf.residual = gFx.residualBuf;
    bf.recon = gFx.reconBuf;
    bf.quant = gFx.quantBuf;
    bf.rec_coeff = gFx.recCoeffBuf;
    bf.y_has_coeff = 0;
    bf.cnt_nz_coeff = 0;
    bf.block_has_coeff = 0;
    bf.luma_fast_dist = 0;
    bf.eob_y[0] = 0;
    bf.quant_dc_y[0] = 0;
    bf.transform_type[0] = 0;
    bf.transform_type_uv = 0;

    std::uint64_t y_coeff_bits = 0;
    std::uint64_t y_full_distortion[2][2] = {};
    pipeline::mdc::performTxPartitioning(&ctx, &bf, gFx.src, 0, 0, 100, &y_coeff_bits, y_full_distortion);

    const std::uint16_t expected_eob = gFx.expectedEob();
    REQUIRE(expected_eob > 0);
    CHECK(bf.transform_type[0] == 0);              // DCT_DCT (the settled narrowing)
    CHECK(bf.quant_dc_y[0] == kFixtureDc);         // the fixture's dc propagates
    CHECK(bf.eob_y[0] == expected_eob);            // the fixture's eob propagates
    CHECK(y_coeff_bits == 6000 + static_cast<std::uint64_t>(expected_eob) * 1000);
    // The dead arms stay no-ops: the SSIM slots stay untouched (the port only
    // writes [0][*]; [1][*] is the SSIM row, never written under tuneSsimLevel == 0).
    CHECK(y_full_distortion[1][0] == 0);
    CHECK(y_full_distortion[1][1] == 0);
}


// ---------------------------------------------------------------------------
// P3-6d: the multi-type TXT fixture. The estimate leaf is tx-type sensitive:
// DCT_DCT produces two coefficients (raster 0 and 1), IDTX a single DC
// coefficient whose magnitude the test selects (gTxtIdtxDc). The quantize leaf
// uses q = 100 for every position and derives the eob from the tx-type scan
// order; the recon leaf is the GateFixture formula (pred + recCoeff / 8).
// With coeffRateEstLvl == 0 and eob < th = (32*32)>>6 = 16, the coefficient
// bits are 6000 + eob*1000 (product_coding_loop.c:4853-:4855).
// ---------------------------------------------------------------------------
struct TxtFixture {
    std::int16_t residual[32 * 32];
    std::uint8_t pred[32 * 32];
    std::uint8_t recon[32 * 32];
    std::uint8_t quant[32 * 32 * 4];
    std::uint8_t recCoeff[32 * 32 * 4];
    std::uint8_t txCoeffs[32 * 32 * 4];
    std::uint8_t input[32 * 32];
    PicBuf src, predBuf, residualBuf, reconBuf, quantBuf, recCoeffBuf, txCoeffsBuf;
    // Non-DCT_DCT scratch planes (the reference's recon_coeff_ptr[tx_type] /
    // quant_coeff_ptr[tx_type] / recon_ptr[tx_type]; index 9 = IDTX).
    std::uint8_t txtQuant[16][32 * 32 * 4];
    std::uint8_t txtRecCoeff[16][32 * 32 * 4];
    std::uint8_t txtRecon[16][32 * 32];
    PicBuf txtQuantBufs[16], txtRecCoeffBufs[16], txtReconBufs[16];

    void init(int dcOffset) {
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                residual[r * 32 + c] = 0;
                pred[r * 32 + c] = static_cast<std::uint8_t>(100 + ((r * 7 + c * 3) % 23));
                input[r * 32 + c] = pred[r * 32 + c];
            }
        input[0] = static_cast<std::uint8_t>(pred[0] + dcOffset);
        residual[0] = static_cast<std::int16_t>(dcOffset);
        std::memset(quant, 0, sizeof(quant));
        std::memset(recCoeff, 0, sizeof(recCoeff));
        std::memset(txCoeffs, 0, sizeof(txCoeffs));
        std::memset(recon, 0, sizeof(recon));
        std::memset(txtQuant, 0, sizeof(txtQuant));
        std::memset(txtRecCoeff, 0, sizeof(txtRecCoeff));
        std::memset(txtRecon, 0, sizeof(txtRecon));
        src = PicBuf{};
        src.buf = input; src.stride = 32; src.width = 32; src.height = 32; src.max_width = 32; src.max_height = 32;
        predBuf = PicBuf{};
        predBuf.buf = pred; predBuf.stride = 32; predBuf.width = 32; predBuf.height = 32;
        predBuf.max_width = 32; predBuf.max_height = 32;
        residualBuf = PicBuf{};
        residualBuf.buf = reinterpret_cast<std::uint8_t*>(residual); residualBuf.stride = 32;
        residualBuf.width = 32; residualBuf.height = 32; residualBuf.max_width = 32; residualBuf.max_height = 32;
        reconBuf = PicBuf{};
        reconBuf.buf = recon; reconBuf.stride = 32; reconBuf.width = 32; reconBuf.height = 32;
        reconBuf.max_width = 32; reconBuf.max_height = 32;
        quantBuf = PicBuf{}; quantBuf.buf = quant; quantBuf.stride = 32 * 4;
        recCoeffBuf = PicBuf{}; recCoeffBuf.buf = recCoeff; recCoeffBuf.stride = 32 * 4;
        txCoeffsBuf = PicBuf{}; txCoeffsBuf.buf = txCoeffs; txCoeffsBuf.stride = 32 * 4;
        for (int t = 0; t < 16; ++t) {
            txtQuantBufs[t] = PicBuf{};
            txtQuantBufs[t].buf = txtQuant[t];
            txtQuantBufs[t].stride = 32 * 4;
            txtRecCoeffBufs[t] = PicBuf{};
            txtRecCoeffBufs[t].buf = txtRecCoeff[t];
            txtRecCoeffBufs[t].stride = 32 * 4;
            txtReconBufs[t] = PicBuf{};
            txtReconBufs[t].buf = txtRecon[t];
            txtReconBufs[t].stride = 32;
        }
    }
};

int gTxtIdtxDc = 400;

void txtEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride,
                 std::int32_t* coeff, int txSize, int bitDepth, int txType, int planeType,
                 int pfShape, std::uint64_t* threeQuadEnergy) {
    (void)user; (void)residual; (void)residualStride; (void)bitDepth; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int i = 0; i < w * h; ++i) coeff[i] = 0;
    if (txType == 0 /* DCT_DCT */) {
        coeff[0] = 400;
        coeff[1] = 100;
    } else {
        coeff[0] = gTxtIdtxDc;
    }
    *threeQuadEnergy = 0;
}

std::uint8_t txtQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant, std::int32_t* recon,
                         std::uint32_t qindex, std::int32_t segQp, int txSize, std::uint16_t* eob,
                         int componentType, int bitDepth, int txType, std::int16_t txbSkip,
                         std::int16_t dcSign, int predMode, std::uint32_t lambda, bool isEncodePass) {
    (void)user; (void)qindex; (void)segQp; (void)componentType; (void)bitDepth; (void)txbSkip; (void)dcSign;
    (void)predMode; (void)lambda; (void)isEncodePass;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    const int n = w * h;
    const std::int16_t* scan = getScanOrder(txSize, txType).scan;
    for (int i = 0; i < n; ++i) {
        const std::int32_t qc = coeff[i] / 100;
        quant[i] = qc;
        recon[i] = qc * 100;
    }
    std::uint16_t e = 0;
    for (int i = 0; i < n; ++i) {
        if (quant[scan[i]] != 0) e = static_cast<std::uint16_t>(i + 1);
    }
    *eob = e;
    return kFixtureDc;
}

TxtFixture gTxt;

// Drive the multi-type search on a 32x32 inter block at tx depth 0 with the
// P3-6d controls: TXT on, reduced_tx_set = 1 (inter ext-tx set DCT_IDTX),
// spatial SSE on, coeffRateEstLvl 0, the P3-6d tx-type groups/early-exit
// controls passed explicitly.
void runTxt(int dcOffset, int idtxDc, std::uint16_t satdTh, std::uint16_t rateCostTh,
            MdRateEstimationContext* me, FlCtx* ctx, MdCand* cand, MdCandBf* bf,
            std::uint64_t* yCoeffBits, std::uint64_t yDist[2][2]) {
    gTxtIdtxDc = idtxDc;
    gTxt.init(dcOffset);
    *ctx = FlCtx{};
    *cand = MdCand{};
    *bf = MdCandBf{};
    MdGeom geom{};
    geom.bsize = entropy::BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    geom.bwidth_uv = 16;
    geom.bheight_uv = 16;
    geom.sq_size = 32;
    ctx->geom = geom;
    ctx->blk_org_x = 0;
    ctx->blk_org_y = 0;
    ctx->hbd_md = 0;
    ctx->mds_subres_step = 0;
    ctx->mds_do_spatial_sse = 1;
    ctx->mds_do_txt = 1;
    ctx->txtEnabled = 1;
    ctx->mds_do_txs = 0;
    ctx->txsEnabled = 0;
    ctx->reducedTxSet = 1;
    ctx->pfShape = 0;
    ctx->mdStage = 3;
    ctx->useTxShortcutsMds3 = 0;
    ctx->txShortcutApplyPfOnCoeffs = 0;
    ctx->txShortcutBypassTxTh = 0;
    ctx->performMds1 = 1;
    ctx->txsPrevDepthCoeffExitTh = 0;
    ctx->txsQuadrantThSf = 0;
    ctx->txsDepth1TxtGroupOffset = 0;
    ctx->txsDepth2TxtGroupOffset = 0;
    ctx->txMode = 0;
    ctx->alignedWidth = 64;
    ctx->alignedHeight = 64;
    ctx->updateSkipCtxDcSignCtx = 0;
    ctx->acBias = 0.0;
    ctx->acBiasIsISlice = 0;
    ctx->acBiasTemporalLayerIndex = 0;
    ctx->tuneSsimLevel = 0;
    ctx->coeffRateEstLvl = 0;
    ctx->segQpOffset = 0;
    ctx->full_lambda_md[0] = 33847;
    ctx->full_lambda_md[1] = 33847;
    ctx->txCoeffs = gTxt.txCoeffsBuf;
    ctx->mdRateEstCtx = me;
    ctx->txtGroupInterLt16x16 = 6;
    ctx->txtGroupInterGtEq16x16 = 6;
    ctx->txtGroupIntraLt16x16 = 6;
    ctx->txtGroupIntraGtEq16x16 = 6;
    ctx->txtEarlyExitDistTh = 0;
    ctx->txtEarlyExitCoeffTh = 0;
    ctx->txtSatdEarlyExitThIntra = 0;
    ctx->txtSatdEarlyExitThInter = satdTh;
    ctx->txtSatdThQWeight = 0;
    ctx->txtRateCostTh = rateCostTh;
    ctx->txtQpBasedThScaling = 0;
    ctx->txtQp = 30;
    ctx->txtQuant = gTxt.txtQuantBufs;
    ctx->txtRecCoeff = gTxt.txtRecCoeffBufs;
    ctx->txtRecon = gTxt.txtReconBufs;
    ctx->fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
    ctx->fullLoopLeaves.estimateTransformFn = &txtEstimate;
    ctx->fullLoopLeaves.quantizeInvQuantizeFn = &txtQuantize;
    ctx->fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    ctx->fullLoopLeafUser = nullptr;

    cand->mode = NEARESTMV;
    cand->use_intrabc = 0;
    cand->tx_depth = 0;
    bf->cand = cand;
    bf->pred = gTxt.predBuf;
    bf->residual = gTxt.residualBuf;
    bf->recon = gTxt.reconBuf;
    bf->quant = gTxt.quantBuf;
    bf->rec_coeff = gTxt.recCoeffBuf;
    bf->y_has_coeff = 0;
    bf->cnt_nz_coeff = 0;
    bf->block_has_coeff = 0;
    bf->luma_fast_dist = 0;
    bf->eob_y[0] = 0;
    bf->quant_dc_y[0] = 0;
    bf->transform_type[0] = 0;
    bf->transform_type_uv = 0;
    *yCoeffBits = 0;
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) yDist[i][j] = 0;
    pipeline::buildTxOrg();
    pipeline::mdc::performTxPartitioning(ctx, bf, gTxt.src, 0, 0, 100, yCoeffBits, yDist);
}


TEST_CASE("P3-6d: multi-type TXT search evaluates IDTX and selects it on RD cost") {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    std::uint64_t bits = 0;
    std::uint64_t dist[2][2];
    // DCT_DCT: coeff {400, 100}, eob 2, 8000 bits, residual distortion 144.
    // IDTX:    coeff {400},      eob 1, 7000 bits, residual distortion 0.
    runTxt(50, 400, 0, 0, nullptr, &ctx, &cand, &bf, &bits, dist);
    CHECK(bf.transform_type[0] == 9);            // IDTX
    CHECK(cand.transform_type_uv == 9);          // chroma follows luma TU0
    CHECK(bf.transform_type_uv == 9);
    CHECK(bf.eob_y[0] == 1);
    CHECK(bf.quant_dc_y[0] == kFixtureDc);
    CHECK(bf.y_has_coeff == 1);
    CHECK(bits == 7000u);                        // 6000 + 1*1000
    CHECK(dist[0][0] == 0u);                     // IDTX recon == input
    CHECK(dist[0][1] == (2500u << 4));           // spPred = 50^2, << 4
    CHECK(dist[1][0] == 0u);
    CHECK(dist[1][1] == 0u);
    // copy_txt_data moved the IDTX scratch into the candidate buffers.
    CHECK(reinterpret_cast<const std::int32_t*>(bf.quant.buf)[0] == 4);
    CHECK(reinterpret_cast<const std::int32_t*>(bf.quant.buf)[1] == 0);
    CHECK(reinterpret_cast<const std::int32_t*>(bf.rec_coeff.buf)[0] == 400);
    CHECK(reinterpret_cast<const std::int32_t*>(bf.rec_coeff.buf)[1] == 0);
    CHECK(bf.recon.buf[0] == gTxt.input[0]);
}

TEST_CASE("P3-6d: TXT satd early exit skips a worse-SATD tx type") {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    std::uint64_t bits = 0;
    std::uint64_t dist[2][2];
    // IDTX dc = 600: SATD(|600|) = 600 vs DCT SATD(|400|+|100|) = 500.
    // th = 15: (600 - 500)*100 = 10000 > 500*15 = 7500 -> IDTX is skipped and
    // DCT_DCT (costlier on RD) wins: eob 2, 8000 bits, residual distortion
    // 25^2 + 12^2 = 769.
    runTxt(75, 600, 15, 0, nullptr, &ctx, &cand, &bf, &bits, dist);
    CHECK(bf.transform_type[0] == 0);            // DCT_DCT
    CHECK(cand.transform_type_uv == 0);
    CHECK(bf.eob_y[0] == 2);
    CHECK(bits == 8000u);
    CHECK(dist[0][0] == (769u << 4));
    CHECK(dist[0][1] == (5625u << 4));           // spPred = 75^2
    // Same fixture with the early exit disabled: IDTX is evaluated and wins.
    runTxt(75, 600, 0, 0, nullptr, &ctx, &cand, &bf, &bits, dist);
    CHECK(bf.transform_type[0] == 9);
    CHECK(cand.transform_type_uv == 9);
    CHECK(bf.eob_y[0] == 1);
    CHECK(bits == 7000u);
    CHECK(dist[0][0] == 0u);
    CHECK(dist[0][1] == (5625u << 4));
}

TEST_CASE("P3-6d: TXT rate cost threshold skips an expensive tx-type symbol") {
    auto me = std::make_unique<MdRateEstimationContext>();
    std::memset(me.get(), 0, sizeof(*me));
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    std::uint64_t bits = 0;
    std::uint64_t dist[2][2];
    // IDTX symbol rate 1,000,000: RDCOST(33847, 1000000, 0)*1000 far exceeds
    // dct_dct_cost * 250 -> IDTX is skipped, DCT_DCT wins.
    me->interTxTypeFacBits[3][3][9] = 1000000;
    runTxt(50, 400, 0, 250, me.get(), &ctx, &cand, &bf, &bits, dist);
    CHECK(bf.transform_type[0] == 0);
    CHECK(bf.eob_y[0] == 2);
    CHECK(bits == 8000u);
    // Free IDTX symbol (rate 0): the threshold check passes and IDTX wins.
    me->interTxTypeFacBits[3][3][9] = 0;
    runTxt(50, 400, 0, 250, me.get(), &ctx, &cand, &bf, &bits, dist);
    CHECK(bf.transform_type[0] == 9);
    CHECK(cand.transform_type_uv == 9);
    CHECK(bf.eob_y[0] == 1);
    CHECK(bits == 7000u);
}

}  // namespace
