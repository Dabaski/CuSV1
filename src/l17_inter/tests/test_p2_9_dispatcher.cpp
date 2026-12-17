// P2-9b: interpolation_filter_search (enc_inter_prediction.c:2064-2205) and
// svt_aom_inter_pu_prediction_av1 (enc:3816-3880).
//
// Oracles:
// 1. IFS: a test-side transcription of the reference's filter loop (the
//    filter_sets table, the is_fp rate-only arm, the prediction-dependent
//    RD arm, the ifs_smooth_bias scaling and the strict-< first-min rule).
//    The prediction and RD primitives it calls are the separately tested
//    landed functions (interPrediction, modelRdForSb, getSwitchableRate,
//    rdCost); the loop/order/gates are the code under test.
// 2. Dispatcher: the reference's IFS gate, component-mask/chroma-skip rule
//    and use_intrabc ref selection, plus a six-stage routing walk
//    (PD0, LPD1, MDS0, MDS1, MDS2, MDS3).
//
// The parked upsampled-pred bridge (`SubpelVarParams::upsampledPredFn` in
// src/l5_motion/subpel_tree.h, realizing the reference's rtcd
// svt_aom_upsampled_pred) belongs to the l5 subpel search path and is NOT
// used by this dispatcher: the l17 predictor routes unscaled/scaled
// interpolation through convolve2d / convolve2dScale
// (src/l17_inter/inter_prediction.cpp), and av1_inter does not link
// av1_motion (src/l17_inter/CMakeLists.txt), so the subpel-tree callback is
// not even reachable from this library.
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <vector>

#include "convolve.h"
#include "enc_prediction.h"

using inter::Mv;

namespace {

constexpr int kDim = 64;
constexpr int kChromStride = 32;

void fillPattern(std::vector<std::uint8_t>& buf, int stride, int rows, int seed) {
    buf.assign((std::size_t)stride * rows, 0);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < stride; ++c)
            buf[(std::size_t)r * stride + c] =
                (std::uint8_t)((r * 13 + c * 7 + seed * 29 + ((r * c) >> 3) + 5) & 255);
}

void fillConst(std::vector<std::uint8_t>& buf, std::uint8_t v) {
    for (auto& x : buf) x = v;
}

void wireDesc(inter::PictureBufferDesc& d, std::vector<std::uint8_t>& y, std::vector<std::uint8_t>& u,
              std::vector<std::uint8_t>& v) {
    d = inter::PictureBufferDesc{};
    d.width = kDim;
    d.height = kDim;
    d.bitDepth = 8;
    d.yStride = kDim;
    d.uStride = kChromStride;
    d.vStride = kChromStride;
    d.yBuffer = y.data();
    d.uBuffer = u.data();
    d.vBuffer = v.data();
}

struct Fixture {
    inter::PictureControlSetGetPicCarrier pcs{};
    inter::PictureParentControlSetGetPicCarrier ppcs{};
    inter::EbReferenceObjectCarrier ref0Obj{};
    inter::EbReferenceObjectCarrier ref1Obj{};
    inter::EbObjectWrapperCarrier ref0Wrap{&ref0Obj};
    inter::EbObjectWrapperCarrier ref1Wrap{&ref1Obj};
    inter::EncDecContextCarrier encDec{};
    inter::PictureBufferDesc ref0{}, ref1{}, recon{}, input{}, pred{}, scratch{};
    std::vector<std::uint8_t> ref0Y, ref0U, ref0V, ref1Y, ref1U, ref1V;
    std::vector<std::uint8_t> reconY, reconU, reconV;
    std::vector<std::uint8_t> inputY, inputU, inputV;
    std::vector<std::uint8_t> predY, predU, predV;
    std::vector<std::uint8_t> scratchY, scratchU, scratchV;
    std::vector<std::uint16_t> convBuf;
    std::vector<std::uint8_t> segMask;
    std::vector<inter::ObmcNbMi> grid;
    inter::ObmcXd xd{};
    std::int32_t swRate[16][3];
    std::int16_t deq[2][8];
    inter::InterPredictionCarrier c{};
    inter::InterPdCtxCarrier ctx{};
    inter::ScaleFactors sfIdentity{};

    Fixture() {
        fillPattern(ref0Y, kDim, kDim, 1);
        fillPattern(ref0U, kChromStride, kChromStride, 2);
        fillPattern(ref0V, kChromStride, kChromStride, 3);
        fillPattern(ref1Y, kDim, kDim, 4);
        fillPattern(ref1U, kChromStride, kChromStride, 5);
        fillPattern(ref1V, kChromStride, kChromStride, 6);
        fillPattern(reconY, kDim, kDim, 7);
        fillPattern(reconU, kChromStride, kChromStride, 8);
        fillPattern(reconV, kChromStride, kChromStride, 9);
        fillPattern(inputY, kDim, kDim, 10);
        fillPattern(inputU, kChromStride, kChromStride, 11);
        fillPattern(inputV, kChromStride, kChromStride, 12);
        predY.assign((std::size_t)kDim * kDim, 0xAA);
        predU.assign((std::size_t)kChromStride * kChromStride, 0xAA);
        predV.assign((std::size_t)kChromStride * kChromStride, 0xAA);
        scratchY.assign((std::size_t)kDim * kDim, 0x55);
        scratchU.assign((std::size_t)kChromStride * kChromStride, 0x55);
        scratchV.assign((std::size_t)kChromStride * kChromStride, 0x55);
        convBuf.assign((std::size_t)128 * 128 + 64 * 64, 0xBEEF);
        segMask.assign((std::size_t)128 * 128, 0x5C);

        wireDesc(ref0, ref0Y, ref0U, ref0V);
        wireDesc(ref1, ref1Y, ref1U, ref1V);
        wireDesc(recon, reconY, reconU, reconV);
        wireDesc(input, inputY, inputU, inputV);
        wireDesc(pred, predY, predU, predV);
        wireDesc(scratch, scratchY, scratchU, scratchV);

        ref0Obj.referencePicture = &ref0;
        ref1Obj.referencePicture = &ref1;
        pcs.ppcs = &ppcs;
        pcs.refPicPtrArray[0][0] = &ref0Wrap;
        pcs.refPicPtrArray[1][0] = &ref1Wrap;
        ppcs.enhancedPic = &input;
        ppcs.isNotScaled = 1;
        ppcs.renderWidth = kDim;
        ppcs.renderHeight = kDim;
        ppcs.isRef = 0;
        ppcs.encDecPtr = &encDec;
        encDec.reconPic = &recon;
        encDec.reconPic16bit = nullptr;

        sfIdentity = inter::ScaleFactors{};
        sfIdentity.xScaleFp = inter::kRefNoScale;
        sfIdentity.yScaleFp = inter::kRefNoScale;

        for (int p = 0; p < 16; ++p)
            for (int f = 0; f < 3; ++f) swRate[p][f] = 100 * p + 7 * f;
        std::memset(deq, 0, sizeof(deq));
        deq[0][1] = 40;

        grid.assign(16, inter::ObmcNbMi{});
        xd.mi = &grid[5];
        xd.miStride = 4;
        xd.n4W = 2;
        xd.n4H = 2;
        xd.upAvailable = 1;
        xd.leftAvailable = 1;
        xd.bsize = 3;  // BLOCK_8X8
        xd.mbToLeftEdge = -32;
        xd.mbToRightEdge = 32;
        xd.mbToTopEdge = -32;
        xd.mbToBottomEdge = 32;
        // Neighbors: same ref (LAST) with the regular filter, so the
        // switchable-interp context resolves to 0 for the single-ref cases.
        grid[4].refFrame0 = 1;
        grid[4].interpFilters = 0;
        grid[1].refFrame0 = 1;
        grid[1].interpFilters = 0;

        baseC();
        baseCtx();
    }

    void baseC() {
        c = inter::InterPredictionCarrier{};
        c.pcs = &pcs;
        c.superBlockSize = 64;
        c.sfIdentity = sfIdentity;
        c.enableOrderHint = false;
        c.orderHintBits = 7;
        c.isNotScaled = 1;
        c.enhancedPic = &input;
        c.miCols = 16;
        c.miRows = 16;
        c.ssX = 1;
        c.ssY = 1;
        c.tmpConvBuf = convBuf.data();
        c.segMaskBuf = segMask.data();
        c.hasUv = 1;
        c.intrapredBuf = nullptr;
        c.blkGeomBwidth = 8;
        c.blkGeomBheight = 8;
        c.acBias = 0.0;
        c.isISlice = 0;
        c.temporalLayerIndex = 0;
        c.yDequantQtx = deq;
        c.baseQIdx = 0;
        c.bitDepth = 8;
        c.encoderBitDepth = 8;
        c.fullLambdaMd[0] = 1000000;
        c.fullLambdaMd[1] = 1000000;
        c.mdStage = 0;
        c.mdsDoIfs = 0;
        c.mdsDoChroma = 0;
        c.needHbdCompMds3 = 0;
        c.shape = 0;
        c.blkOrgX = 8;
        c.blkOrgY = 8;
        c.scratchPredictionPtr = &scratch;
        c.reconNeighY = nullptr;
        c.reconNeighCb = nullptr;
        c.reconNeighCr = nullptr;
        for (int i = 0; i < 8; ++i) c.gmWmtype[i] = 0;
        c.enableDualFilter = 1;
        c.interpolationFilter = (std::int32_t)convolve::InterpFilter::SWITCHABLE;
        c.isNoiseLevel = 0;
        c.pictureQp = 0;
        c.vqIfs = 0;
        c.predictIntra = nullptr;
        c.pack2d = nullptr;
        c.inputFrame16bit = nullptr;
    }

    void baseCtx() {
        ctx = inter::InterPdCtxCarrier{};
        ctx.bwidth = 8;
        ctx.bheight = 8;
        ctx.bwidthUv = 4;
        ctx.bheightUv = 4;
        ctx.bsize = 3;   // BLOCK_8X8
        ctx.bsizeUv = 0; // BLOCK_4X4
        ctx.blkOrgX = 8;
        ctx.blkOrgY = 8;
        ctx.tmpConvBuf = convBuf.data();
        ctx.xd = &xd;
        ctx.interpolationFilter = (std::int32_t)convolve::InterpFilter::SWITCHABLE;
        ctx.switchableInterpFacBits = swRate;
        ctx.shape = 0;
    }

    void resetPred() {
        fillConst(predY, 0xAA);
        fillConst(predU, 0xAA);
        fillConst(predV, 0xAA);
    }

    void resetScratch() {
        fillConst(scratchY, 0x55);
        fillConst(scratchU, 0x55);
        fillConst(scratchV, 0x55);
    }

    inter::InterpCand makeCand(int rf0, int rf1, Mv mv, std::uint32_t interpFilters) const {
        inter::InterpCand cand{};
        cand.blockMi = inter::BlockMiCarrier{};
        cand.blockMi.refFrame[0] = (std::uint8_t)rf0;
        cand.blockMi.refFrame[1] = (std::uint8_t)rf1;
        cand.blockMi.mv[0] = mv;
        cand.blockMi.mv[1] = Mv{0, 0};
        cand.blockMi.interpFilters = interpFilters;
        cand.blockMi.mode = 13;       // NEARESTMV
        cand.blockMi.motionMode = 0;  // SIMPLE_TRANSLATION
        cand.blockMi.useIntrabc = 0;
        cand.blockMi.interpFilters = interpFilters;
        cand.blockMi.interinterComp.type = inter::CompoundAverage;
        cand.pred = const_cast<inter::PictureBufferDesc*>(&pred);
        cand.validLumaPred = 0;
        cand.skipModeAllowed = 0;
        cand.fastLumaRate = 0;
        cand.wmParams0 = l17_inter::WarpedMotionParams{};
        cand.wmParams0.wmtype = l17_inter::Identity;
        cand.wmParams1 = l17_inter::WarpedMotionParams{};
        cand.wmParams1.wmtype = l17_inter::Identity;
        return cand;
    }

    // Build the model_rd_for_sb carrier the IFS call uses (PLANE_Y only).
    inter::ModelRdSbCtx makeModelRd(const inter::PictureBufferDesc* predPic, std::uint8_t bitDepth) const {
        inter::ModelRdSbCtx m{};
        const inter::PictureBufferDesc* in = (bitDepth > 8 && c.inputFrame16bit) ? c.inputFrame16bit
                                                                                  : &input;
        m.inputBuf[0] = in->yBuffer;
        m.inputBuf[1] = in->uBuffer;
        m.inputBuf[2] = in->vBuffer;
        m.inputStride[0] = (std::uint32_t)in->yStride;
        m.inputStride[1] = (std::uint32_t)in->uStride;
        m.inputStride[2] = (std::uint32_t)in->vStride;
        m.predBuf[0] = predPic->yBuffer;
        m.predBuf[1] = predPic->uBuffer;
        m.predBuf[2] = predPic->vBuffer;
        m.predStride[0] = (std::uint32_t)predPic->yStride;
        m.predStride[1] = (std::uint32_t)predPic->uStride;
        m.predStride[2] = (std::uint32_t)predPic->vStride;
        m.blkOrgX = ctx.blkOrgX;
        m.blkOrgY = ctx.blkOrgY;
        m.bwidth = ctx.bwidth;
        m.bheight = ctx.bheight;
        m.bwidthUv = ctx.bwidthUv;
        m.bheightUv = ctx.bheightUv;
        m.bsize = ctx.bsize;
        m.bsizeUv = ctx.bsizeUv;
        m.ssX = c.ssX;
        m.ssY = c.ssY;
        m.acBias = c.acBias;
        m.isISlice = c.isISlice;
        m.temporalLayerIndex = c.temporalLayerIndex;
        m.yDequantQtx = c.yDequantQtx;
        m.baseQIdx = c.baseQIdx;
        m.bitDepth = bitDepth;
        return m;
    }
};

struct IfsState {
    std::uint32_t interpFilters;
    std::uint8_t validLumaPred;
    std::uint8_t skipModeAllowed;
    std::uint64_t fastLumaRate;
};

const std::uint32_t kIfsSmoothBias[64] = {
    130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130,
    120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120,
    110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110,
    100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100};

const int kFilterSets[9][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}};

bool isFpOracle(const Fixture& f, const inter::InterpCand& cand) {
    const bool second = cand.blockMi.refFrame[1] > 0;
    const bool secondFp =
        !second || ((cand.blockMi.mv[1].x % 8 == 0) && (cand.blockMi.mv[1].y % 8 == 0));
    return (cand.blockMi.mv[0].x % 8 == 0) && (cand.blockMi.mv[0].y % 8 == 0) && secondFp &&
        (f.c.isNotScaled != 0);
}

// Reference-loop transcription (enc_inter_prediction.c:2064-2205).
IfsState oracleIfs(Fixture& f, inter::InterpCand& cand, std::uint8_t hbdMd, std::uint8_t bitDepth,
                   bool enableDualFilter) {
    const std::uint32_t orgFilters = cand.blockMi.interpFilters;
    const bool isFp = isFpOracle(f, cand);
    const std::uint32_t fullLambda =
        hbdMd ? (f.c.fullLambdaMd[1] >> (2 * ((int)bitDepth - 8))) : f.c.fullLambdaMd[0];
    std::uint32_t switchableRate = 0;
    std::uint64_t rd = ~(std::uint64_t)0;
    std::uint32_t bestFilters = 0;

    for (int i = 0; i < 9; ++i) {
        if (!enableDualFilter && kFilterSets[i][0] != kFilterSets[i][1]) continue;
        cand.blockMi.interpFilters = convolve::makeInterpFilters((convolve::InterpFilter)kFilterSets[i][0],
                                                                 (convolve::InterpFilter)kFilterSets[i][1]);
        const std::int32_t tmpRs = inter::getSwitchableRate(cand.blockMi, f.ctx, enableDualFilter);
        std::uint64_t tmpRd;
        if (isFp) {
            tmpRd = (std::uint64_t)inter::rdCost(fullLambda, tmpRs, 0);
        } else {
            const bool ready = (cand.validLumaPred != 0) && (cand.blockMi.interpFilters == orgFilters) &&
                (f.c.mdStage > 0) && (bitDepth == 8);
            if (!ready) {
                inter::interPrediction(f.c, cand.blockMi, &cand.wmParams0, &cand.wmParams1, f.xd, f.ctx.bsize,
                                       f.c.shape, true, !f.c.needHbdCompMds3, f.c.reconNeighY, f.c.reconNeighCb,
                                       f.c.reconNeighCr, &f.ref0, &f.ref1, (std::uint16_t)f.ctx.blkOrgX,
                                       (std::uint16_t)f.ctx.blkOrgY, f.c.scratchPredictionPtr, 0, 0,
                                       inter::kPicBufDescLumaMask, (std::uint8_t)(hbdMd ? 10 : 8), 0,
                                       f.c.predictIntra, f.c.pack2d);
            }
            std::int32_t tmpRate = 0;
            std::int64_t tmpDist = 0;
            inter::ModelRdSbCtx m = f.makeModelRd(ready ? cand.pred : f.c.scratchPredictionPtr, bitDepth);
            inter::modelRdForSb(m, 0, 0, &tmpRate, &tmpDist);
            tmpRd = (std::uint64_t)inter::rdCost(fullLambda, tmpRs + tmpRate, tmpDist);
        }
        if (f.c.vqIfs && f.c.isNoiseLevel) {
            if (kFilterSets[i][0] == 1 || kFilterSets[i][1] == 1) {
                tmpRd = (tmpRd * kIfsSmoothBias[f.c.pictureQp]) / 100;
            }
        }
        if (tmpRd < rd) {
            rd = tmpRd;
            switchableRate = (std::uint32_t)tmpRs;
            bestFilters = cand.blockMi.interpFilters;
        }
    }

    cand.blockMi.interpFilters = bestFilters;
    if (!isFp && orgFilters != bestFilters) cand.validLumaPred = 0;
    if (cand.skipModeAllowed && cand.blockMi.interpFilters != 0) cand.skipModeAllowed = 0;
    cand.fastLumaRate += switchableRate;
    return IfsState{cand.blockMi.interpFilters, cand.validLumaPred, cand.skipModeAllowed, cand.fastLumaRate};
}

// Fill f.pred with the luma prediction for interpFilters (the ready-pred
// state an MDS1+ candidate carries into IFS).
void fillPredFromFilter(Fixture& f, const inter::InterpCand& srcCand, std::uint32_t interpFilters) {
    inter::InterpCand c2 = srcCand;
    c2.blockMi.interpFilters = interpFilters;
    f.resetPred();
    inter::interPrediction(f.c, c2.blockMi, &c2.wmParams0, &c2.wmParams1, f.xd, f.ctx.bsize, f.c.shape, true,
                           !f.c.needHbdCompMds3, f.c.reconNeighY, f.c.reconNeighCb, f.c.reconNeighCr, &f.ref0,
                           &f.ref1, (std::uint16_t)f.ctx.blkOrgX, (std::uint16_t)f.ctx.blkOrgY, &f.pred, 0, 0,
                           inter::kPicBufDescLumaMask, 8, 0, f.c.predictIntra, f.c.pack2d);
}

// Rebuild the luma block of the input picture from a prediction with the
// given interpFilters (used to make the IFS choice prediction-dependent).
void makeInputFromFilter(Fixture& f, const inter::InterpCand& srcCand, std::uint32_t interpFilters,
                         int bw, int bh) {
    fillPredFromFilter(f, srcCand, interpFilters);
    for (int r = 0; r < bh; ++r)
        for (int col = 0; col < bw; ++col)
            f.inputY[(std::size_t)(f.ctx.blkOrgY + r) * kDim + f.ctx.blkOrgX + col] =
                f.predY[(std::size_t)r * kDim + col];
    f.resetPred();
}

}  // namespace

// ---------------------------------------------------------------------------
// IFS: fullpel -> rate-only filter selection (prediction untouched).
// ---------------------------------------------------------------------------
TEST_CASE("IFS fullpel picks the lowest-rate filter and leaves the prediction untouched") {
    // Rate table: filter 1 (EIGHTTAP_SMOOTH) is cheapest in both directions.
    // Context 0 (neighbors carry LAST + regular), so dir0/dir1 pair (1,1) = 200.
    Fixture f;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 300;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 200;
    }
    for (int dual = 0; dual <= 1; ++dual) {
        f.baseC();
        f.baseCtx();
        f.c.enableDualFilter = (std::uint8_t)dual;
        f.c.mdStage = 0;
        f.c.mdsDoIfs = 1;
        f.resetPred();
        f.resetScratch();
        inter::InterpCand cand = f.makeCand(1, 0, Mv{0, 0}, 0);
        cand.validLumaPred = 1;  // fullpel: one may choose for rate only
        cand.skipModeAllowed = 1;
        const inter::InterpCand init = cand;
        inter::InterpCand oracle = init;
        const IfsState want = oracleIfs(f, oracle, 0, 8, dual != 0);
        CHECK(want.interpFilters == convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                                 convolve::InterpFilter::EIGHTTAP_SMOOTH));
        CHECK(want.validLumaPred == 1);
        CHECK(want.skipModeAllowed == 0);  // nonzero filter disables skip_mode

        inter::interpolationFilterSearch(f.c, f.ctx, cand, &f.ref0, &f.ref1, 0, 8);
        CHECK(cand.blockMi.interpFilters == want.interpFilters);
        CHECK(cand.validLumaPred == want.validLumaPred);
        CHECK(cand.skipModeAllowed == want.skipModeAllowed);
        CHECK(cand.fastLumaRate == want.fastLumaRate);
        // No prediction was written: pred and scratch keep their sentinels.
        for (int i = 0; i < 64; ++i) {
            CHECK_EQ((int)f.predY[(std::size_t)i * kDim + i], 0xAA);
            CHECK_EQ((int)f.scratchY[(std::size_t)i * kDim + i], 0x55);
        }
    }
}

// ---------------------------------------------------------------------------
// IFS: fractional MV -> prediction-dependent choice. The input luma block is
// the prediction of ref0 with the EIGHTTAP_REGULAR filter, so the regular
// filter wins on distortion even though the rate table makes it more
// expensive than the smooth/sharp filters.
// ---------------------------------------------------------------------------
TEST_CASE("IFS fractional chooses the prediction-matching filter and invalidates a changed luma pred") {
    Fixture f;
    // Regular is the most expensive filter in both directions; a rate-only
    // chooser would pick smooth (1,1). The prediction error must override it.
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 500;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 100;
    }
    inter::InterpCand seed = f.makeCand(1, 0, Mv{1, 0}, 0);
    seed.validLumaPred = 0;
    // src := prediction of ref0 with regular (0,0), mv (1,0)
    makeInputFromFilter(f, seed, convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                             convolve::InterpFilter::EIGHTTAP_REGULAR),
                        8, 8);

    f.c.mdStage = 0;
    f.c.mdsDoIfs = 1;
    f.c.enableDualFilter = 1;
    f.c.fullLambdaMd[0] = 1000000;
    f.resetScratch();
    inter::InterpCand cand = f.makeCand(1, 0, Mv{1, 0},
                                        convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                                    convolve::InterpFilter::MULTITAP_SHARP));
    cand.validLumaPred = 1;  // must flip to false: org != best on a non-fullpel MV
    cand.skipModeAllowed = 1;
    const inter::InterpCand init = cand;
    inter::InterpCand oracle = init;
    const IfsState want = oracleIfs(f, oracle, 0, 8, true);
    // mv=(1,0) leaves the vertical subpel at 0, so the y filter is
    // prediction-free: the cheapest rate pair that keeps the x filter regular
    // is (y=1, x=0) = makeInterpFilters(EIGHTTAP_SMOOTH, EIGHTTAP_REGULAR).
    CHECK(want.interpFilters == convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                             convolve::InterpFilter::EIGHTTAP_REGULAR));
    CHECK(want.validLumaPred == 0);
    CHECK(want.skipModeAllowed == 0);  // nonzero filter disables skip_mode

    f.resetScratch();
    inter::interpolationFilterSearch(f.c, f.ctx, cand, &f.ref0, &f.ref1, 0, 8);
    CHECK(cand.blockMi.interpFilters == want.interpFilters);
    CHECK(cand.validLumaPred == want.validLumaPred);
    CHECK(cand.skipModeAllowed == want.skipModeAllowed);
    CHECK(cand.fastLumaRate == want.fastLumaRate);
}

// ---------------------------------------------------------------------------
// IFS: is_not_scaled=0 forces the prediction arm even for a fullpel MV.
// ---------------------------------------------------------------------------
TEST_CASE("IFS is_not_scaled=0 runs the prediction arm on a fullpel MV") {
    Fixture f;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 300;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 200;
    }
    inter::InterpCand seed = f.makeCand(1, 0, Mv{0, 0}, 0);
    makeInputFromFilter(f, seed,
                        convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                    convolve::InterpFilter::EIGHTTAP_REGULAR),
                        8, 8);
    f.c.isNotScaled = 0;
    f.ppcs.isNotScaled = 0;
    f.c.mdStage = 0;
    f.resetScratch();
    inter::InterpCand cand = f.makeCand(1, 0, Mv{0, 0}, 0);
    cand.validLumaPred = 1;
    const inter::InterpCand init = cand;
    inter::InterpCand oracle = init;
    const IfsState want = oracleIfs(f, oracle, 0, 8, true);
    // A rate-only is_fp path would keep (0,0) and valid=1; the prediction
    // arm picks smooth (rate) and invalidates the changed luma pred.
    CHECK(want.interpFilters == convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                             convolve::InterpFilter::EIGHTTAP_SMOOTH));
    CHECK(want.validLumaPred == 0);
    f.resetScratch();
    inter::interpolationFilterSearch(f.c, f.ctx, cand, &f.ref0, &f.ref1, 0, 8);
    CHECK(cand.blockMi.interpFilters == want.interpFilters);
    CHECK(cand.validLumaPred == want.validLumaPred);
    CHECK(cand.skipModeAllowed == want.skipModeAllowed);
    CHECK(cand.fastLumaRate == want.fastLumaRate);
}

// ---------------------------------------------------------------------------
// IFS: mds>0 with a ready luma prediction reuses cand.pred for the original
// filter instead of recomputing it; a different filter recomputes scratch.
// ---------------------------------------------------------------------------
TEST_CASE("IFS mds>0 reuses the ready prediction for the original filter") {
    Fixture f;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 500;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 100;
    }
    const std::uint32_t org = convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                          convolve::InterpFilter::EIGHTTAP_REGULAR);
    inter::InterpCand seed = f.makeCand(1, 0, Mv{1, 0}, org);
    makeInputFromFilter(f, seed, org, 8, 8);
    // The ready cand.pred holds the prediction for the original filter (the
    // MDS0 -> MDS1 handoff); IFS must reuse it for that pair.
    fillPredFromFilter(f, seed, org);
    f.c.mdStage = 1;  // MD_STAGE_1: the ready prediction is reused
    f.c.enableDualFilter = 1;
    f.resetScratch();
    inter::InterpCand cand = f.makeCand(1, 0, Mv{1, 0}, org);
    cand.validLumaPred = 1;
    cand.skipModeAllowed = 1;
    const inter::InterpCand init = cand;
    inter::InterpCand oracle = init;
    const IfsState want = oracleIfs(f, oracle, 0, 8, true);
    CHECK(want.interpFilters == org);  // org is the prediction-matched + cheapest pair
    CHECK(want.validLumaPred == 1);    // org == best
    CHECK(want.skipModeAllowed == 0);  // nonzero filter disables skip_mode
    // The original filter was tested first using cand.pred (ready) and the
    // others through scratch; the final state matches the oracle.
    inter::InterpCand got = init;
    inter::interpolationFilterSearch(f.c, f.ctx, got, &f.ref0, &f.ref1, 0, 8);
    CHECK(got.blockMi.interpFilters == want.interpFilters);
    CHECK(got.validLumaPred == want.validLumaPred);
    CHECK(got.skipModeAllowed == want.skipModeAllowed);
    CHECK(got.fastLumaRate == want.fastLumaRate);
}

// ---------------------------------------------------------------------------
// IFS: ifs_smooth_bias scales filter-1 RDs when vq_ctrls.sharpness_ctrls.ifs
// and ppcs->is_noise_level are both set.
// ---------------------------------------------------------------------------
TEST_CASE("IFS ifs_smooth_bias reranks the filter with index 1") {
    Fixture f;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 120;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 200;
    }
    f.c.mdStage = 0;
    f.c.enableDualFilter = 1;
    // Without bias: (1,1) has the lowest rate 200. With bias at qp 0 (130%):
    // (1,1) = 260, (1,0)/(0,1) = 286, so the unbiased (0,0) = 240 wins.
    for (int bias = 0; bias <= 1; ++bias) {
        f.baseC();
        f.baseCtx();
        f.c.mdStage = 0;
        f.c.enableDualFilter = 1;
        f.c.vqIfs = (std::uint8_t)bias;
        f.c.isNoiseLevel = (std::uint8_t)bias;
        f.c.pictureQp = 0;
        f.c.isNotScaled = 1;
        for (int p = 0; p < 16; ++p) {
            f.swRate[p][0] = 120;
            f.swRate[p][1] = 100;
            f.swRate[p][2] = 200;
        }
        inter::InterpCand cand = f.makeCand(1, 0, Mv{0, 0}, 0);
        cand.validLumaPred = 1;
        const inter::InterpCand init = cand;
        inter::InterpCand oracle = init;
        const IfsState want = oracleIfs(f, oracle, 0, 8, true);
        if (bias == 0) {
            CHECK(want.interpFilters == convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                                     convolve::InterpFilter::EIGHTTAP_SMOOTH));
        } else {
            CHECK(want.interpFilters == 0);  // (0,0) wins after the bias
        }
        inter::InterpCand got = init;
        inter::interpolationFilterSearch(f.c, f.ctx, got, &f.ref0, &f.ref1, 0, 8);
        CHECK(got.blockMi.interpFilters == want.interpFilters);
        CHECK(got.fastLumaRate == want.fastLumaRate);
    }
}

// ---------------------------------------------------------------------------
// IFS: all-equal RDs on a fullpel MV keep the FIRST filter pair (strict <).
// With <= the winning pair would become (2,2) (the last set), so this pins
// the tie rule directly.
// ---------------------------------------------------------------------------
TEST_CASE("IFS fullpel all-equal RD keeps the first filter pair (strict <)") {
    Fixture f;
    for (int p = 0; p < 16; ++p)
        for (int fl = 0; fl < 3; ++fl) f.swRate[p][fl] = 0;
    f.baseC();
    f.baseCtx();
    f.c.mdStage = 0;
    f.c.enableDualFilter = 1;
    f.resetPred();
    f.resetScratch();
    inter::InterpCand cand = f.makeCand(1, 0, Mv{0, 0}, 0);
    cand.validLumaPred = 1;
    cand.skipModeAllowed = 0;
    inter::interpolationFilterSearch(f.c, f.ctx, cand, &f.ref0, &f.ref1, 0, 8);
    CHECK(cand.blockMi.interpFilters == 0);
    CHECK(cand.fastLumaRate == 0);
    CHECK(cand.validLumaPred == 1);
}

// ---------------------------------------------------------------------------
// IFS: the fullpel gate requires EVERY used MV to be fullpel; a compound
// candidate whose second MV is fractional takes the prediction arm.
// ---------------------------------------------------------------------------
TEST_CASE("IFS compound is_fp requires both MVs fullpel") {
    Fixture f;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 500;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 100;
    }
    // src := compound (LAST, BWDREF) prediction for the regular x filter,
    // with mv0 = (0,0) and mv1 = (1,0).
    inter::InterpCand seed = f.makeCand(1, 5, Mv{0, 0}, 0);
    seed.blockMi.mv[1] = Mv{1, 0};
    seed.blockMi.compoundIdx = 1;
    seed.blockMi.mode = 17;  // NEAREST_NEARESTMV (compound)
    makeInputFromFilter(f, seed,
                        convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                    convolve::InterpFilter::EIGHTTAP_REGULAR),
                        8, 8);
    f.c.mdStage = 0;
    f.c.enableDualFilter = 1;

    // Case A: both MVs are fullpel (mv1 = 8/8 pel) -> rate-only arm.
    {
        f.baseC();
        f.baseCtx();
        f.c.mdStage = 0;
        f.c.enableDualFilter = 1;
        f.resetPred();
        f.resetScratch();
        inter::InterpCand cand = f.makeCand(1, 5, Mv{0, 0}, 0);
        cand.blockMi.mv[1] = Mv{8, 0};
        cand.blockMi.compoundIdx = 1;
        cand.blockMi.mode = 17;
        cand.validLumaPred = 1;
        cand.skipModeAllowed = 0;
        const inter::InterpCand init = cand;
        inter::InterpCand oracle = init;
        const IfsState want = oracleIfs(f, oracle, 0, 8, true);
        CHECK(want.validLumaPred == 1);
        inter::interpolationFilterSearch(f.c, f.ctx, cand, &f.ref0, &f.ref1, 0, 8);
        CHECK(cand.blockMi.interpFilters == want.interpFilters);
        CHECK(cand.validLumaPred == want.validLumaPred);
        CHECK(cand.fastLumaRate == want.fastLumaRate);
        for (int i = 0; i < 64; ++i) {
            CHECK_EQ((int)f.predY[(std::size_t)i * kDim + i], 0xAA);
            CHECK_EQ((int)f.scratchY[(std::size_t)i * kDim + i], 0x55);
        }
    }

    // Case B: mv1 is fractional -> prediction arm; org=(2,2) is invalidated.
    {
        f.baseC();
        f.baseCtx();
        f.c.mdStage = 0;
        f.c.enableDualFilter = 1;
        f.resetPred();
        f.resetScratch();
        inter::InterpCand cand = f.makeCand(1, 5, Mv{0, 0},
                                            convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                                        convolve::InterpFilter::MULTITAP_SHARP));
        cand.blockMi.mv[1] = Mv{1, 0};
        cand.blockMi.compoundIdx = 1;
        cand.blockMi.mode = 17;
        cand.validLumaPred = 1;
        cand.skipModeAllowed = 0;
        const inter::InterpCand init = cand;
        inter::InterpCand oracle = init;
        const IfsState want = oracleIfs(f, oracle, 0, 8, true);
        CHECK(want.validLumaPred == 0);
        inter::InterpCand got = init;
        inter::interpolationFilterSearch(f.c, f.ctx, got, &f.ref0, &f.ref1, 0, 8);
        CHECK(got.blockMi.interpFilters == want.interpFilters);
        CHECK(got.validLumaPred == want.validLumaPred);
        CHECK(got.fastLumaRate == want.fastLumaRate);
    }
}

// ---------------------------------------------------------------------------
// Dispatcher gate: IFS runs only for mds_do_ifs && SWITCHABLE && !use_intrabc
// && isInterpNeededMd.
// ---------------------------------------------------------------------------
namespace {

struct GateCase {
    const char* name;
    std::uint8_t mdsDoIfs;
    int interpolationFilter;
    std::uint8_t useIntrabc;
    int mode;
    int motionMode;
    int gmtype;
    bool expectIfs;
};

}  // namespace

TEST_CASE("dispatcher IFS gate: mds_do_ifs / SWITCHABLE / !intrabc / isInterpNeededMd") {
    const GateCase cases[] = {
        {"all gates open", 1, (int)convolve::InterpFilter::SWITCHABLE, 0, 13, 0, 0, true},
        {"mds_do_ifs=0", 0, (int)convolve::InterpFilter::SWITCHABLE, 0, 13, 0, 0, false},
        {"fixed frame filter", 1, (int)convolve::InterpFilter::EIGHTTAP_REGULAR, 0, 13, 0, 0, false},
        {"intrabc skips IFS", 1, (int)convolve::InterpFilter::SWITCHABLE, 1, 13, 0, 0, false},
        {"WARPED_CAUSAL skips IFS", 1, (int)convolve::InterpFilter::SWITCHABLE, 0, 13, 2, 0, false},
        {"non-translating GLOBALMV skips IFS", 1, (int)convolve::InterpFilter::SWITCHABLE, 0, 15, 0, 2, false},
        {"translating GLOBALMV keeps IFS", 1, (int)convolve::InterpFilter::SWITCHABLE, 0, 15, 0, 1, true},
    };
    for (const GateCase& gc : cases) {
        Fixture f;
        // Fractional MV so IFS's prediction arm runs and would change the
        // filter from the initial sharp (2,2) to regular (0,0).
        for (int p = 0; p < 16; ++p) {
            f.swRate[p][0] = 500;
            f.swRate[p][1] = 100;
            f.swRate[p][2] = 100;
        }
        inter::InterpCand seed = f.makeCand(1, 0, Mv{1, 0}, 0);
        makeInputFromFilter(f, seed,
                            convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                        convolve::InterpFilter::EIGHTTAP_REGULAR),
                            8, 8);
        f.baseC();
        f.baseCtx();
        f.c.mdStage = 0;
        f.c.mdsDoIfs = gc.mdsDoIfs;
        f.c.mdsDoChroma = 0;
        f.c.interpolationFilter = gc.interpolationFilter;
        f.c.enableDualFilter = 1;
        f.c.gmWmtype[1] = gc.gmtype;
        f.resetPred();
        f.resetScratch();
        inter::InterpCand cand = f.makeCand(1, 0, Mv{1, 0},
                                            convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                                        convolve::InterpFilter::MULTITAP_SHARP));
        cand.blockMi.mode = gc.mode;
        cand.blockMi.motionMode = gc.motionMode;
        cand.blockMi.useIntrabc = gc.useIntrabc;
        cand.validLumaPred = 0;
        cand.skipModeAllowed = 0;
        inter::interPuPredictionAv1(0, f.c, f.ctx, cand);
        if (gc.expectIfs) {
            // (y=1, x=0): the vertical subpel is 0, so the cheapest rate pair
            // with the prediction-matching regular x filter wins.
            CHECK_MESSAGE(cand.blockMi.interpFilters ==
                              convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_SMOOTH,
                                                          convolve::InterpFilter::EIGHTTAP_REGULAR),
                          gc.name);
        } else {
            CHECK_MESSAGE(cand.blockMi.interpFilters ==
                              convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                          convolve::InterpFilter::MULTITAP_SHARP),
                          gc.name);
        }
    }
}

// ---------------------------------------------------------------------------
// Dispatcher component mask / chroma skip:
//   md_stage >= MD_STAGE_1 && valid_luma_pred -> CHROMA, except DIFFWTD (luma
//   kept); need_hbd_comp_mds3 or mds_do_chroma=0 -> luma included.
// ---------------------------------------------------------------------------
TEST_CASE("dispatcher component mask skips luma only for a valid luma pred at mds>=1") {
    struct MaskCase {
        const char* name;
        int mdStage;
        std::uint8_t validLumaPred;
        std::uint8_t mdsDoChroma;
        std::uint8_t needHbdCompMds3;
        bool compoundDiffwtd;
        bool wantLuma;
        bool wantChroma;
    };
    const MaskCase cases[] = {
        {"mds0 full", 0, 1, 1, 0, false, true, true},
        {"mds1 single-ref skips luma", 1, 1, 1, 0, false, false, true},
        {"mds2 single-ref skips luma", 2, 1, 1, 0, false, false, true},
        {"mds3 single-ref skips luma", 3, 1, 1, 0, false, false, true},
        {"mds1 invalid luma pred -> full", 1, 0, 1, 0, false, true, true},
        {"mds1 chroma off -> luma", 1, 1, 0, 0, false, true, false},
        {"mds1 DIFFWTD keeps luma", 1, 1, 1, 0, true, true, true},
        {"mds1 need_hbd_comp_mds3 -> full", 1, 1, 1, 1, false, true, true},
    };
    for (const MaskCase& mc : cases) {
        Fixture f;
        f.baseC();
        f.baseCtx();
        f.c.mdStage = (std::uint8_t)mc.mdStage;
        f.c.mdsDoChroma = mc.mdsDoChroma;
        f.c.needHbdCompMds3 = mc.needHbdCompMds3;
        f.c.mdsDoIfs = 0;
        f.c.isNotScaled = 1;
        f.c.enableDualFilter = 1;
        f.resetPred();
        f.resetScratch();
        // Fullpel, ref LAST; compound with BWDREF (5) for DIFFWTD.
        inter::InterpCand cand = f.makeCand(1, mc.compoundDiffwtd ? 5 : 0, Mv{0, 0}, 0);
        cand.validLumaPred = mc.validLumaPred;
        cand.skipModeAllowed = 0;
        if (mc.compoundDiffwtd) {
            cand.blockMi.mode = 17;  // NEAREST_NEARESTMV
            cand.blockMi.interpFilters = 0;
            cand.blockMi.compoundIdx = 1;
            cand.blockMi.interinterComp.type = inter::CompoundDiffwtd;
            cand.blockMi.interinterComp.maskType = inter::Diffwtd38;
            // Compound DIFFWTD needs the wedge/seg machinery; the luma skip
            // rule is what is under test, so the actual blend is not asserted.
        }
        inter::interPuPredictionAv1(0, f.c, f.ctx, cand);
        const std::uint8_t lumaSentinel = f.predY[0];
        // Both sentinel cases write; the "skip luma" case leaves the pred
        // buffer at its sentinel (unless the chosen ref byte happens to equal
        // 0xAA, so use the first row of the block corner and the sentinel).
        const bool lumaChanged = (f.predY[0] != 0xAA) || (f.predY[63] != 0xAA);
        const bool chromaChanged = (f.predU[0] != 0xAA) || (f.predU[31] != 0xAA) ||
            (f.predV[0] != 0xAA) || (f.predV[31] != 0xAA);
        CHECK_MESSAGE(lumaChanged == mc.wantLuma, mc.name);
        CHECK_MESSAGE(chromaChanged == mc.wantChroma, mc.name);
        (void)lumaSentinel;
    }
}

// ---------------------------------------------------------------------------
// Dispatcher use_intrabc: ref0 becomes the recon picture, ref1 is null, and
// IFS is skipped (intrabc always uses BILINEAR / the fixed filter path).
// ---------------------------------------------------------------------------
TEST_CASE("dispatcher use_intrabc predicts from the recon pic and skips IFS") {
    Fixture f;
    // Make recon visibly different from ref0.
    fillPattern(f.reconY, kDim, kDim, 21);
    f.baseC();
    f.baseCtx();
    f.c.mdStage = 0;
    f.c.mdsDoIfs = 1;
    f.c.interpolationFilter = (std::int32_t)convolve::InterpFilter::SWITCHABLE;
    f.c.enableDualFilter = 1;
    f.resetPred();
    f.resetScratch();
    inter::InterpCand cand = f.makeCand(0, 0, Mv{0, 0}, 0);
    cand.blockMi.useIntrabc = 1;
    cand.blockMi.mode = 13;  // mode irrelevant for intrabc
    cand.validLumaPred = 0;
    inter::interPuPredictionAv1(0, f.c, f.ctx, cand);
    CHECK(cand.blockMi.interpFilters == 0);  // IFS skipped
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            CHECK_EQ((int)f.predY[(std::size_t)r * kDim + c],
                     (int)f.reconY[(std::size_t)(f.ctx.blkOrgY + r) * kDim + f.ctx.blkOrgX + c]);
}

// ---------------------------------------------------------------------------
// Six-stage routing: PD0, LPD1, MDS0, MDS1, MDS2, MDS3 all predict the same
// fullpel single-ref block. NAMED: the parked svt_aom_upsampled_pred bridge
// (SubpelVarParams::upsampledPredFn, src/l5_motion/subpel_tree.h) is the
// subpel-search path and is not invoked by any of these six routes; the
// prediction uses the l17 convolve path.
// ---------------------------------------------------------------------------
TEST_CASE("dispatcher six-stage routing predicts the fullpel block on all six stages") {
    Fixture f;
    f.baseC();
    f.baseCtx();
    f.c.isNotScaled = 1;
    f.c.enableDualFilter = 1;
    f.c.mdsDoChroma = 0;
    for (int p = 0; p < 16; ++p) {
        f.swRate[p][0] = 120;
        f.swRate[p][1] = 100;
        f.swRate[p][2] = 200;
    }
    const std::uint32_t maybeFilter = convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                                  convolve::InterpFilter::EIGHTTAP_REGULAR);
    // Expected fullpel block from ref0 at (blkOrgX, blkOrgY).
    std::vector<std::uint8_t> want(8 * 8);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            want[(std::size_t)r * 8 + c] =
                f.ref0Y[(std::size_t)(f.ctx.blkOrgY + r) * kDim + f.ctx.blkOrgX + c];

    // PD0
    {
        f.resetPred();
        inter::BlockMiCarrier bm = f.makeCand(1, 0, Mv{0, 0}, maybeFilter).blockMi;
        inter::interPuPredictionAv1Pd0(0, f.ctx, f.pcs, 64, f.sfIdentity, bm, &f.pred);
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                CHECK_EQ((int)f.predY[(std::size_t)r * kDim + c], (int)want[(std::size_t)r * 8 + c]);
    }
    // LPD1
    {
        f.resetPred();
        inter::BlockMiCarrier bm = f.makeCand(1, 0, Mv{0, 0}, maybeFilter).blockMi;
        inter::interPuPredictionAv1LightPd1(0, f.ctx, f.pcs, 64, f.sfIdentity, bm, &f.pred, 0,
                                            1 /*COMPONENT_LUMA*/);
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                CHECK_EQ((int)f.predY[(std::size_t)r * kDim + c], (int)want[(std::size_t)r * 8 + c]);
    }
    // MDS0..MDS3 through the full dispatcher (IFS enabled; fullpel picks the
    // lowest-rate filter, and the fullpel prediction is filter-invariant).
    for (int stage = 0; stage < 4; ++stage) {
        f.baseC();
        f.baseCtx();
        f.c.isNotScaled = 1;
        f.c.enableDualFilter = 1;
        f.c.mdsDoChroma = 0;
        f.c.mdsDoIfs = 1;
        f.c.mdStage = (std::uint8_t)stage;
        f.resetPred();
        inter::InterpCand cand = f.makeCand(1, 0, Mv{0, 0}, maybeFilter);
        cand.validLumaPred = 0;
        inter::interPuPredictionAv1(0, f.c, f.ctx, cand);
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                CHECK_EQ((int)f.predY[(std::size_t)r * kDim + c], (int)want[(std::size_t)r * 8 + c]);
        CHECK(cand.blockMi.interpFilters != 0);  // IFS routed on all four MDS stages
    }
}
