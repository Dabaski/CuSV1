// P3-11: the light-PD1 TX execution span
// (product_coding_loop.c:5376-5517 perform_dct_dct_tx_light_pd1).
//
// The port (performDctDctTxLightPd1) is the light-PD1 variant of the DCT_DCT
// full-loop TX: residual -> estimate_transform -> quantize_inv_quantize ->
// eob/quant_dc/recon-coeff -> full-distortion -> coefficient-bits ->
// transform-type/has-coeff write-back. The reference calls the residual
// kernel with ctx->blk_geom->bwidth/bheight (the FULL block), the transform
// at tx_depth_to_tx_size[0][bsize] (single TU, no depth/TU loop), and the
// distortion/coeff-bits arms at the tx-size table.
//
// Fixture: 32x32 DC_PRED (non-inter) block, mdStage=3, lpd1_pd1_level=3,
// real leaves (bindRealFullLoopLeaves + a real QuantInvQuantCarrier).
//
// Test 1 (direct port) drives performDctDctTxLightPd1 itself: non-zero
// residual -> eob > 0, recon_coeff filled, coeff bits produced, distortion
// produced, transform_type[0] = DCT_DCT, y_has_coeff == 1.
// Test 2 (integration) drives fullLoopCoreLightPd1 end-to-end with the
// real port (seam unset): zero residual -> eob == 0 -> the decision flow
// completes (no named-gate abort) and leaves eob/y_has_coeff/transform_type
// written.
//
// Named deviation: the port takes (ctx, cand_bf, input_pic, input_origin_index,
// y_coeff_bits, y_full_distortion) - the reference's loc->input_origin_index
// and pcs->ppcs->enhanced_pic. The reference takes no tx_search_skip_flag;
// the P3-11 brief's prescribed signature (uint8_t tx_search_skip_flag)
// does not match the vendored reference's signature, so the port follows
// the reference (citation rule: port 1:1).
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

static std::uint8_t gSrcY[kBw * kBh];
static std::uint8_t gSrcU[kBuv * kBhv];
static std::uint8_t gSrcV[kBuv * kBhv];
static std::uint8_t gPredY[kBw * kBh];
static std::uint8_t gPredU[kBuv * kBhv];
static std::uint8_t gPredV[kBuv * kBhv];
static std::uint8_t gResY[kBw * kBh * 2];
static std::uint8_t gResU[kBuv * kBhv * 2];
static std::uint8_t gResV[kBuv * kBhv * 2];
static std::uint8_t gReconY[kBw * kBh];
static std::uint8_t gReconU[kBuv * kBhv];
static std::uint8_t gReconV[kBuv * kBhv];
static std::uint8_t gQuantY[kBw * kBh * 4];
static std::uint8_t gQuantU[kBuv * kBhv * 4];
static std::uint8_t gQuantV[kBuv * kBhv * 4];
static std::uint8_t gRecCoeffY[kBw * kBh * 4];
static std::uint8_t gRecCoeffU[kBuv * kBhv * 4];
static std::uint8_t gRecCoeffV[kBuv * kBhv * 4];
static std::uint8_t gTxCoeffY[kBw * kBh * 4];
static std::uint8_t gTxCoeffU[kBuv * kBhv * 4];
static std::uint8_t gTxCoeffV[kBuv * kBhv * 4];
static std::uint8_t gScratchU[kBuv * kBhv];
static std::uint8_t gScratchV[kBuv * kBhv];
static std::uint8_t gLevelsBuf[TX_PAD_2D];
static std::int8_t gCoeffContexts[kMaxTxSquare];

struct Fixture {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    PicBuf src, pred, residual, recon, quant, rec_coeff, tx_coeffs, scratch;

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
        std::memset(gReconY, 0, sizeof(gReconY));
        std::memset(gReconU, 0, sizeof(gReconU));
        std::memset(gReconV, 0, sizeof(gReconV));
        std::memset(gQuantY, 0, sizeof(gQuantY));
        std::memset(gQuantU, 0, sizeof(gQuantU));
        std::memset(gQuantV, 0, sizeof(gQuantV));
        std::memset(gRecCoeffY, 0, sizeof(gRecCoeffY));
        std::memset(gRecCoeffU, 0, sizeof(gRecCoeffU));
        std::memset(gRecCoeffV, 0, sizeof(gRecCoeffV));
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
        recon.buf = gReconY; recon.u_buf = gReconU; recon.v_buf = gReconV;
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
        ctx.lpd1_zero_y_coeff_exit = 1;   // keep perform_chroma false (skip chroma wall)
        ctx.lpd1_chroma_detector_level = 0;
        ctx.lpd1_blk_skip_luma_rd_pct = 0;
        ctx.lpd1_chroma_skip_energy_th = 0;
        ctx.lpd1_skip_tx_score_th = 0;
        ctx.lpd1_dist_energy_th = 0;
        ctx.lpd1_rd_skip_th = 0;
        ctx.chromaComplexity = 0;   // COMPONENT_LUMA
        ctx.cflComplexity = 0;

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
    }
};

void fillZeroResidual(Fixture& f) {
    for (int r = 0; r < kBh; ++r)
        for (int c = 0; c < kBw; ++c)
            f.src.buf[r * f.src.stride + c] = f.pred.buf[r * f.pred.stride + c];
    for (int r = 0; r < kBhv; ++r)
        for (int c = 0; c < kBuv; ++c) {
            f.src.u_buf[r * f.src.u_stride + c] = f.pred.u_buf[r * f.pred.u_stride + c];
            f.src.v_buf[r * f.src.v_stride + c] = f.pred.v_buf[r * f.pred.v_stride + c];
        }
}

void fillNonZeroResidual(Fixture& f) {
    for (int r = 0; r < kBh; ++r)
        for (int c = 0; c < kBw; ++c) {
            f.pred.buf[r * f.pred.stride + c] = 128;
            f.src.buf[r * f.src.stride + c] = static_cast<std::uint8_t>(64 + (r * 7 + c * 13) % 65);
        }
    for (int r = 0; r < kBhv; ++r)
        for (int c = 0; c < kBuv; ++c) {
            f.pred.u_buf[r * f.pred.u_stride + c] = 128;
            f.pred.v_buf[r * f.pred.v_stride + c] = 128;
            f.src.u_buf[r * f.src.u_stride + c] = 128;
            f.src.v_buf[r * f.src.v_stride + c] = 128;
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

TEST_CASE("P3-11 direct port: non-zero residual -> eob>0, recon filled, coeff bits produced") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ, &gRates.me);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.ctx.mdRateEstCtx = &gRates.me;
    fillNonZeroResidual(f);

    std::uint64_t y_coeff_bits = 0;
    std::uint64_t y_full_distortion[2][2] = {};
    pipeline::mdc::performDctDctTxLightPd1(&f.ctx, &f.bf, f.src, 0, &y_coeff_bits,
                                            y_full_distortion);

    // eob/recon/transform written (the reference's write-back pair).
    CHECK(f.bf.eob_y[0] > 0);
    CHECK(f.bf.y_has_coeff == 1);
    CHECK(f.bf.transform_type[0] == 0);   // DCT_DCT
    // quant_dc returned the cul level (0 with update_skip_ctx_dc_sign_ctx off,
    // the pinned fold) and the quant buffer is filled (nonzero residual).
    CHECK(f.bf.quant_dc_y[0] == 0);
    bool quant_nonzero = false;
    for (int i = 0; i < kBw * kBh; ++i) {
        if (reinterpret_cast<const std::int32_t*>(gQuantY)[i] != 0) { quant_nonzero = true; break; }
    }
    CHECK(quant_nonzero);
    bool recon_nonzero = false;
    for (int i = 0; i < kBw * kBh; ++i) {
        if (reinterpret_cast<const std::int32_t*>(gRecCoeffY)[i] != 0) { recon_nonzero = true; break; }
    }
    CHECK(recon_nonzero);
    // coefficient bits + distortion produced (nonzero: real residual).
    CHECK(y_coeff_bits > 0);
    CHECK(y_full_distortion[0][0] > 0);   // RESIDUAL distortion
    CHECK(y_full_distortion[0][1] > 0);   // PREDICTION distortion
}

TEST_CASE("P3-11 early-return arm: eob==0 and coeff_rate_est_lvl>=2 -> 6000 bits, zero distortion") {
    Fixture f;
    f.init();
    f.ctx.coeffRateEstLvl = 2;    // the early-return gate needs >= 2 or == 0
    buildRealQuantTables(gRealQ, &gRates.me);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.ctx.mdRateEstCtx = &gRates.me;
    fillZeroResidual(f);

    std::uint64_t y_coeff_bits = 0;
    std::uint64_t y_full_distortion[2][2] = {};
    pipeline::mdc::performDctDctTxLightPd1(&f.ctx, &f.bf, f.src, 0, &y_coeff_bits,
                                            y_full_distortion);

    CHECK(f.bf.eob_y[0] == 0);
    CHECK(f.bf.y_has_coeff == 0);
    CHECK(f.bf.transform_type[0] == 0);   // DCT_DCT
    CHECK(f.bf.quant_dc_y[0] == 0);
    CHECK(y_coeff_bits == 6000);
    CHECK(y_full_distortion[0][0] == 0);
    CHECK(y_full_distortion[0][1] == 0);
}

TEST_CASE("P3-11 end-to-end: fullLoopCoreLightPd1 runs the real TX execution (zero residual)") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ, &gRates.me);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.ctx.mdRateEstCtx = &gRates.me;
    fillZeroResidual(f);

    // The seam is deliberately unset: the default path must be the real port.
    CHECK(f.ctx.fullLoopLightPd1TxFn == nullptr);

    pipeline::mdc::fullLoopCoreLightPd1(&f.ctx, &f.bf, f.src, 0);

    // The real TX execution ran and the decision flow completed: the function
    // returned without hitting the named-gate assert(false). The zero
    // residual collapses eob to 0.
    CHECK(f.bf.eob_y[0] == 0);
    CHECK(f.bf.y_has_coeff == 0);
    CHECK(f.bf.transform_type[0] == 0);   // DCT_DCT
    CHECK(f.bf.u_has_coeff == 0);
    CHECK(f.bf.v_has_coeff == 0);
    CHECK(f.ctx.lpd1_chroma_comp == 0);   // COMPONENT_LUMA (chroma skipped)
}
