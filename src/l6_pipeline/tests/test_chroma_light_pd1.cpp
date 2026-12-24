// P3-11: the light-PD1 chroma full-loop span
// (full_loop.c:1825-:2028 svt_aom_full_loop_chroma_light_pd1).
//
// The port (svtAomFullLoopChromaLightPd1) is the light-PD1 variant of the
// chroma full-loop: for the Cb and/or Cr arms (selected by component_type),
// residual -> estimate_transform -> quantize_inv_quantize -> full-distortion
// -> distortion shift -> has-coeff write-back, then the chroma-only
// rate-est gate (skip_chroma_rate_est) or the coefficient-bits estimate.
//
// Fixture: 32x32 leaf (bwidth_uv == bheight_uv == 16, 8-bit, blk_org at the
// origin, non-inter DC_PRED, lpd1_pd1_level = 3). Real leaves
// (bindRealFullLoopLeaves + a real QuantInvQuantCarrier), real luma and
// chroma residual (nonzero src vs pred).
//
// Test 1 (direct port) drives svtAomFullLoopChromaLightPd1 itself: non-zero
// chroma residual -> eob_u/v > 0, recon_coeff filled, u/v distortion produced,
// coeff bits produced, u/v_has_coeff written.
// Test 2 (wiring) drives fullLoopCoreLightPd1 end-to-end with the real port
// (the TX seam unset, the chroma call un-gated): the chroma path executes and
// the flow completes without the named-gate abort.
//
// Named deviation: the brief's prescribed signature carries blk_chroma_origin_index
// (full_loop.c:1825-:2028) which the reference passes as the residual/transform
// origin; the port follows the reference (citation rule: port 1:1).
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include <entropy.h>
#include <rc_arith.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

namespace {

using namespace l16_rdo;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

constexpr int kBw = 32;
constexpr int kBh = 32;
constexpr int kBuv = 16;
constexpr int kBhv = 16;

constexpr int kFlComponentLuma = 0;   // COMPONENT_LUMA
constexpr int kFlComponentChroma = 1;  // COMPONENT_CHROMA
constexpr int kFlComponentChromaCb = 2;  // COMPONENT_CHROMA_CB
constexpr int kFlComponentChromaCr = 3;  // COMPONENT_CHROMA_CR

static std::uint8_t gSrcY[kBw * kBh];
static std::uint8_t gSrcU[kBuv * kBhv];
static std::uint8_t gSrcV[kBuv * kBhv];
static std::uint8_t gPredY[kBw * kBh];
static std::uint8_t gPredU[kBuv * kBhv];
static std::uint8_t gPredV[kBuv * kBhv];
static std::uint8_t gResY[kBw * kBh * 2];
static std::uint8_t gResU[kBuv * kBhv * 2];
static std::uint8_t gResV[kBuv * kBhv * 2];
static std::uint8_t gRecCoeffY[kBw * kBh * 4];
static std::uint8_t gRecCoeffU[kBuv * kBhv * 4];
static std::uint8_t gRecCoeffV[kBuv * kBhv * 4];
static std::uint8_t gQuantY[kBw * kBh * 4];
static std::uint8_t gQuantU[kBuv * kBhv * 4];
static std::uint8_t gQuantV[kBuv * kBhv * 4];
static std::uint8_t gTxCoeffY[kBw * kBh * 4];
static std::uint8_t gTxCoeffU[kBuv * kBhv * 4];
static std::uint8_t gTxCoeffV[kBuv * kBhv * 4];
static std::uint8_t gLevelsBuf[TX_PAD_2D];
static std::int8_t gCoeffContexts[kMaxTxSquare];

// Minimal pred table (no-op): the chroma path reads the already-filled pred
// planes; this just keeps the dispatch non-null so fullLoopCoreLightPd1 can
// call it. The fixture fills pred planes directly.
static void fixturePredIntra(FlCtx& ctx, MdCandBf& bf) { (void)ctx; (void)bf; }

struct Fixture {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    PicBuf src, pred, residual, quant, rec_coeff, tx_coeffs, recon;

    void init() {
        ctx = FlCtx{};
        cand = MdCand{};
        bf = MdCandBf{};
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gSrcU, 0, sizeof(gSrcU));
        std::memset(gSrcV, 0, sizeof(gSrcV));
        std::memset(gPredY, 0, sizeof(gPredY));
        std::memset(gPredU, 0, sizeof(gPredU));
        std::memset(gPredV, 0, sizeof(gPredV));
        std::memset(gResY, 0, sizeof(gResY));
        std::memset(gResU, 0, sizeof(gResU));
        std::memset(gResV, 0, sizeof(gResV));
        std::memset(gRecCoeffY, 0, sizeof(gRecCoeffY));
        std::memset(gRecCoeffU, 0, sizeof(gRecCoeffU));
        std::memset(gRecCoeffV, 0, sizeof(gRecCoeffV));
        std::memset(gQuantY, 0, sizeof(gQuantY));
        std::memset(gQuantU, 0, sizeof(gQuantU));
        std::memset(gQuantV, 0, sizeof(gQuantV));
        std::memset(gTxCoeffY, 0, sizeof(gTxCoeffY));
        std::memset(gTxCoeffU, 0, sizeof(gTxCoeffU));
        std::memset(gTxCoeffV, 0, sizeof(gTxCoeffV));

        src = PicBuf{};
        src.buf = gSrcY; src.u_buf = gSrcU; src.v_buf = gSrcV;
        src.stride = kBw; src.u_stride = kBuv; src.v_stride = kBuv;
        src.width = kBw; src.height = kBh; src.max_width = kBw; src.max_height = kBh;

        pred = PicBuf{};
        pred.buf = gPredY; pred.u_buf = gPredU; pred.v_buf = gPredV;
        pred.stride = kBw; pred.u_stride = kBuv; pred.v_stride = kBuv;

        residual = PicBuf{};
        residual.buf = gResY; residual.u_buf = gResU; residual.v_buf = gResV;
        residual.stride = kBw; residual.u_stride = kBuv; residual.v_stride = kBuv;

        recon = PicBuf{};
        recon.buf = gRecCoeffY; recon.u_buf = gRecCoeffU; recon.v_buf = gRecCoeffV;
        recon.stride = kBw; recon.u_stride = kBuv; recon.v_stride = kBuv;

        quant = PicBuf{};
        quant.buf = gQuantY; quant.u_buf = gQuantU; quant.v_buf = gQuantV;
        quant.stride = kBw; quant.u_stride = kBuv; quant.v_stride = kBuv;

        rec_coeff = PicBuf{};
        rec_coeff.buf = gRecCoeffY; rec_coeff.u_buf = gRecCoeffU; rec_coeff.v_buf = gRecCoeffV;
        rec_coeff.stride = kBw; rec_coeff.u_stride = kBuv; rec_coeff.v_stride = kBuv;

        tx_coeffs = PicBuf{};
        tx_coeffs.buf = gTxCoeffY; tx_coeffs.u_buf = gTxCoeffU; tx_coeffs.v_buf = gTxCoeffV;
        tx_coeffs.stride = kBw; tx_coeffs.u_stride = kBuv; tx_coeffs.v_stride = kBuv;

        MdGeom geom = MdGeom{};
        geom.bsize = entropy::BLOCK_32X32;
        geom.bwidth = kBw;
        geom.bheight = kBh;
        geom.bwidth_uv = kBuv;
        geom.bheight_uv = kBhv;
        geom.bsize_uv = entropy::BLOCK_16X16;
        geom.sq_size = kBw;
        ctx.geom = geom;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.hbd_md = 0;
        ctx.has_uv = 1;
        ctx.mds_subres_step = 0;
        ctx.mds_fast_coeff_est_level = 1;
        ctx.coeffRateEstLvl = 1;
        ctx.updateSkipCtxDcSignCtx = 0;
        ctx.mds_do_spatial_sse = 0;
        ctx.mds_do_chroma = 1;
        ctx.mds_do_ifs = 0;
        ctx.mdStage = 3;
        ctx.tuneSsimLevel = 0;
        ctx.useTxShortcutsMds3 = 0;
        ctx.txShortcutBypassTxTh = 0;
        ctx.txShortcutApplyPfOnCoeffs = 0;
        ctx.txShortcutChromaDetectorLevel = 0;
        ctx.pfShape = 0;
        ctx.txsEnabled = 0;
        ctx.txtEnabled = 0;
        ctx.mds_do_txs = false;
        ctx.mds_do_txt = false;
        ctx.bypass_encdec = 0;
        ctx.pd_pass = 1;
        ctx.performMds1 = 1;
        ctx.spatialSseLevel = 0;
        ctx.needHbdCompMds3 = 0;
        ctx.qp_index = 100;
        ctx.segQpOffset = 0;
        ctx.segmentId = 0;
        ctx.full_lambda_md[0] = 33847;
        ctx.full_lambda_md[1] = 33847;
        ctx.shut_fast_rate = 0;
        ctx.skipCoeffCtx = 0;
        ctx.skipModeCtx = 0;
        ctx.blkSkipDecision = 0;
        ctx.reducedTxSet = 0;
        ctx.acBias = 0.0;
        ctx.acBiasIsISlice = 0;
        ctx.acBiasTemporalLayerIndex = 0;
        ctx.alignedWidth = kBw;
        ctx.alignedHeight = kBh;
        ctx.do_md_recon = 0;
        ctx.is_luma_dominant_input = 0;

        // light-PD1 decision state.
        ctx.lpd1_pd1_level = 3;
        ctx.lpd1_zero_y_coeff_exit = 0;   // keep perform_chroma true
        ctx.lpd1_chroma_detector_level = 0;
        ctx.lpd1_blk_skip_luma_rd_pct = 0;
        ctx.lpd1_chroma_skip_energy_th = 0;
        ctx.lpd1_skip_tx_score_th = 0;
        ctx.lpd1_dist_energy_th = 0;
        ctx.lpd1_rd_skip_th = 0;
        ctx.lpd1_use_uv_shortcuts_on_y_coeffs = 0;
        ctx.chromaComplexity = kFlComponentLuma;   // COMPONENT_LUMA
        ctx.cflComplexity = kFlComponentLuma;

        cand = MdCand{};
        cand.mode = DC_PRED;   // intra, non-inter
        cand.filter_intra_mode = 0;
        cand.ref_frame[0] = 0;
        cand.ref_frame[1] = 0;
        cand.tx_depth = 0;
        cand.skip_mode_allowed = 0;
        cand.skip_mode = 0;
        cand.use_intrabc = 0;

        bf = MdCandBf{};
        bf.cand = &cand;
        bf.pred = pred;
        bf.residual = residual;
        bf.recon = recon;
        bf.quant = quant;
        bf.rec_coeff = rec_coeff;
        bf.fast_luma_rate = 100;
        bf.fast_chroma_rate = 40;
        bf.cnt_nz_coeff = 0;
        bf.block_has_coeff = 1;
        bf.y_has_coeff = 1;
        bf.u_has_coeff = 0;
        bf.v_has_coeff = 0;
        bf.transform_type[0] = 0;
        bf.transform_type_uv = 0;
        cand.transform_type_uv = 0;

        ctx.txCoeffs = tx_coeffs;
        std::memset(gCoeffContexts, 0, sizeof(gCoeffContexts));
        std::memset(gLevelsBuf, 0, sizeof(gLevelsBuf));
        ctx.mdLevelsBuf = gLevelsBuf;
        ctx.mdCoeffContexts = gCoeffContexts;
        ctx.fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
        ctx.fullLoopLeafUser = nullptr;
        ctx.fullLoopLightPd1TxFn = nullptr;
        ctx.fullLoopLightPd1TxFnUser = nullptr;
        ctx.predTable[0] = &fixturePredIntra;
        ctx.predTable[1] = &fixturePredIntra;
    }
};

// Fill luma and chroma with nonzero residuals (src != pred).
void fillNonZeroResidual(Fixture& f) {
    for (int r = 0; r < kBh; ++r) {
        for (int c = 0; c < kBw; ++c) {
            f.pred.buf[r * f.pred.stride + c] = 128;
            f.src.buf[r * f.src.stride + c] = static_cast<std::uint8_t>(64 + (r * 7 + c * 13) % 65);
        }
    }
    for (int r = 0; r < kBhv; ++r) {
        for (int c = 0; c < kBuv; ++c) {
            f.pred.u_buf[r * f.pred.u_stride + c] = 128;
            f.pred.v_buf[r * f.pred.v_stride + c] = 128;
            f.src.u_buf[r * f.src.u_stride + c] = static_cast<std::uint8_t>(118 + (r * 5 + c * 3) % 21);
            f.src.v_buf[r * f.src.v_stride + c] = static_cast<std::uint8_t>(130 + (r * 3 + c * 7) % 15);
        }
    }
}

// Real quant tables (the P3-4 pattern): quant rows for 8-bit, planes Y/U/V.
struct RealQuantTables {
    QuantTableBases bases;
    std::int16_t rows[3][7][256 * 8];
    const QmVal* const gq[16][3][kTxSizesAll] = {};
    const QmVal* const giq[16][3][kTxSizesAll] = {};
    QuantInvQuantCarrier carrier{};
};

static void invertQuant(std::int16_t* quant, std::int16_t* shift, int d) {
    std::uint32_t t = static_cast<std::uint32_t>(d);
    int l = 0;
    for (; t > 1; l++) t >>= 1;
    const int m = 1 + (1 << (16 + l)) / d;
    *quant = static_cast<std::int16_t>(m - (1 << 16));
    *shift = static_cast<std::int16_t>(1 << (16 - l));
}

static void buildRealQuantTables(RealQuantTables& rq, MdRateEstimationContext* me) {
    std::memset(&rq, 0, sizeof(rq));
    for (int plane = 0; plane < 3; ++plane) {
        for (int q = 0; q < 256; ++q) {
            const int qzbin = (q == 0) ? 64 : 84;
            const int qround = (q == 0) ? 64 : 48;
            for (int i = 0; i < 2; ++i) {
                const int qtx = (i == 0) ? l15_rc::dcQuantQtx(q, 0, 8) : l15_rc::acQuantQtx(q, 0, 8);
                std::int16_t quant, shift;
                invertQuant(&quant, &shift, qtx);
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
    auto wire = [&](QuantPlaneRows& r, int plane) {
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
    rq.carrier.usingQmatrix = false;
    rq.carrier.qmLevel[0] = rq.carrier.qmLevel[1] = rq.carrier.qmLevel[2] = 15;
    rq.carrier.deltaQPresent = false;
    rq.carrier.baseQIdx = 100;
    rq.carrier.deltaQDcU = 0;
    rq.carrier.deltaQDcV = 0;
    rq.carrier.segEnabled = false;
    rq.carrier.segFeatureData = nullptr;
    rq.carrier.pictureQp = 100;
    rq.carrier.gqmatrix = rq.gq;
    rq.carrier.giqmatrix = rq.giq;
    rq.carrier.tables = &rq.bases;
    rq.carrier.mdsDoRdoq = false;
    rq.carrier.rdoqCtrls = RdoqCtrls{};
    rq.carrier.coeffShavingCtrls = CoeffShavingCtrls{0, 0, 0, 0};
    rq.carrier.updateSkipCtxDcSignCtx = false;
    rq.carrier.me = me;
    rq.carrier.mdLevelsBuf = gLevelsBuf;
    rq.carrier.sbQindex = 100;
    rq.carrier.segmentId = 0;
    rq.carrier.losslessCfg = 0;
    rq.carrier.lossless = nullptr;
    rq.carrier.is16bitPipeline = 0;
    rq.carrier.useSharpness = false;
    rq.carrier.sharpnessCfg = 0;
    rq.carrier.allintra = false;
    rq.carrier.rtc = false;
}

// Generated rate tables (the P3-4 pattern): default ec at qindex 100.
struct RlRates {
    MdRateEstimationContext me;
    FcTokenCdfs tok;
    FcSyntaxCdfs syn;
};
RlRates gRates;
bool gRatesInit = [] {
    std::memset(&gRates, 0, sizeof(gRates));
    entropy::EcFrameContext ec;
    std::memset(&ec, 0, sizeof(ec));
    entropy::initDefaultEcFrameContext(&ec, 100);
    std::memcpy(gRates.tok.eobFlagCdf16, ec.eob_flag_cdf16, sizeof(gRates.tok.eobFlagCdf16));
    std::memcpy(gRates.tok.eobFlagCdf32, ec.eob_flag_cdf32, sizeof(gRates.tok.eobFlagCdf32));
    std::memcpy(gRates.tok.eobFlagCdf64, ec.eob_flag_cdf64, sizeof(gRates.tok.eobFlagCdf64));
    std::memcpy(gRates.tok.eobFlagCdf128, ec.eob_flag_cdf128, sizeof(gRates.tok.eobFlagCdf128));
    std::memcpy(gRates.tok.eobFlagCdf256, ec.eob_flag_cdf256, sizeof(gRates.tok.eobFlagCdf256));
    std::memcpy(gRates.tok.eobFlagCdf512, ec.eob_flag_cdf512, sizeof(gRates.tok.eobFlagCdf512));
    std::memcpy(gRates.tok.eobFlagCdf1024, ec.eob_flag_cdf1024, sizeof(gRates.tok.eobFlagCdf1024));
    std::memcpy(gRates.tok.txbSkipCdf, ec.txb_skip_cdf, sizeof(gRates.tok.txbSkipCdf));
    std::memcpy(gRates.tok.coeffBaseEobCdf, ec.coeff_base_eob_cdf, sizeof(gRates.tok.coeffBaseEobCdf));
    std::memcpy(gRates.tok.coeffBaseCdf, ec.coeff_base_cdf, sizeof(gRates.tok.coeffBaseCdf));
    std::memcpy(gRates.tok.eobExtraCdf, ec.eob_extra_cdf, sizeof(gRates.tok.eobExtraCdf));
    std::memcpy(gRates.tok.dcSignCdf, ec.dc_sign_cdf, sizeof(gRates.tok.dcSignCdf));
    std::memcpy(gRates.tok.coeffBrCdf, ec.coeff_br_cdf, sizeof(gRates.tok.coeffBrCdf));
    estimateCoefficientsRate(&gRates.me, &gRates.tok);
    std::memcpy(gRates.syn.inter_ext_tx_cdf, ec.inter_ext_tx_cdf, sizeof(gRates.syn.inter_ext_tx_cdf));
    std::memcpy(gRates.syn.intra_ext_tx_cdf, ec.intra_ext_tx_cdf, sizeof(gRates.syn.intra_ext_tx_cdf));
    return true;
}();

RealQuantTables gRealQ;

}  // namespace

TEST_CASE("P3-11 direct port: chroma residual -> eob>0, recon filled, distortion, coeff bits") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ, &gRates.me);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.ctx.mdRateEstCtx = &gRates.me;
    fillNonZeroResidual(f);

    std::uint64_t cb_dist[2][2] = {};
    std::uint64_t cr_dist[2][2] = {};
    std::uint64_t cb_coeff_bits = 0;
    std::uint64_t cr_coeff_bits = 0;
    pipeline::mdc::svtAomFullLoopChromaLightPd1(
        &f.ctx, &f.bf, f.src, 0 /* input_cb_origin_in_index */, 0 /* blk_chroma_origin_index */,
        kFlComponentChroma /* component_type */, 100 /* chroma_qindex */,
        cb_dist, cr_dist, &cb_coeff_bits, &cr_coeff_bits);

    // eob/recon/distortion/coeff bits produced.
    CHECK(f.bf.eob_u[0] > 0);
    CHECK(f.bf.eob_v[0] > 0);
    CHECK(f.bf.u_has_coeff == 1);
    CHECK(f.bf.v_has_coeff == 1);
    bool u_recon_nonzero = false;
    for (int i = 0; i < kBuv * kBhv; ++i) {
        if (reinterpret_cast<const std::int32_t*>(gRecCoeffU)[i] != 0) { u_recon_nonzero = true; break; }
    }
    CHECK(u_recon_nonzero);
    bool v_recon_nonzero = false;
    for (int i = 0; i < kBuv * kBhv; ++i) {
        if (reinterpret_cast<const std::int32_t*>(gRecCoeffV)[i] != 0) { v_recon_nonzero = true; break; }
    }
    CHECK(v_recon_nonzero);
    CHECK(cb_dist[0][0] > 0);   // RESIDUAL
    CHECK(cb_dist[0][1] > 0);   // PREDICTION
    CHECK(cr_dist[0][0] > 0);
    CHECK(cr_dist[0][1] > 0);
    CHECK(cb_coeff_bits > 0);
    CHECK(cr_coeff_bits > 0);
}

TEST_CASE("P3-11 wiring: fullLoopCoreLightPd1 runs the real chroma path (no named gate)") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ, &gRates.me);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.ctx.mdRateEstCtx = &gRates.me;
    fillNonZeroResidual(f);

    // The TX seam is deliberately unset: performDctDctTxLightPd1 must run for real.
    CHECK(f.ctx.fullLoopLightPd1TxFn == nullptr);

    pipeline::mdc::fullLoopCoreLightPd1(&f.ctx, &f.bf, f.src, 0);

    // The real chroma path executed and the flow completed (no assert(false)).
    CHECK(f.bf.eob_u[0] > 0);
    CHECK(f.bf.eob_v[0] > 0);
    CHECK(f.bf.u_has_coeff == 1);
    CHECK(f.bf.v_has_coeff == 1);
}
