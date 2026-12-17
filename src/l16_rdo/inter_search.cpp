// l16_rdo P2-8 - the inter refinement drivers (see inter_search.h for the
// reference span map and the named deviations). ASCII-only.
#include "inter_search.h"

#include <cassert>
#include <climits>
#include <cstring>
#include <vector>

namespace l16_rdo {

namespace {

inline motion::Mv toL5Mv(const Mv& m) {
    motion::Mv o;
    o.x = m.x;
    o.y = m.y;
    return o;
}
inline Mv fromL5Mv(const motion::Mv& m) {
    Mv o;
    o.x = m.x;
    o.y = m.y;
    return o;
}
inline motion::MvLimits toL5Limits(const MvLimits& l) {
    motion::MvLimits o;
    o.col_min = l.col_min;
    o.col_max = l.col_max;
    o.row_min = l.row_min;
    o.row_max = l.row_max;
    return o;
}

// The reference's `(Mv){{0}}` zero initializer.
inline Mv zeroMv() {
    Mv m;
    m.as_int = 0;
    return m;
}

}  // namespace

// ---------------------------------------------------------------------------
// inter_intra_search (mode_decision.c:343-511)
// ---------------------------------------------------------------------------

void interIntraSearch(const InterIntraSearchCtx& c, InterInjectedCandidate* cand) {
    // MAX_INTERINTRA_SB_SQUARE = 32 * 32 (inter_prediction.h:65); the
    // reference's 2 * MAX_INTERINTRA_SB_SQUARE staging buffers.
    alignas(16) std::uint8_t tmpBuf[2 * 32 * 32];
    alignas(16) std::uint8_t iiPredBuf[2 * 32 * 32];
    const int bwidth = c.bwidth;
    const int bheight = c.bheight;
    const std::uint8_t hbdMd = c.hbdMd;
    const std::uint32_t fullLambda = hbdMd ? c.fullLambdaMd[1] : c.fullLambdaMd[0];
    const std::uint8_t* srcBuf = c.srcBuf;

    // The reference's regular inter prediction path for ref0 (no compound):
    // cand->block_mi.interp_filters = 0; is_interintra_used = 0; then
    // svt_aom_inter_prediction(..., PICTURE_BUFFER_DESC_LUMA_MASK, 8-bit, 0).
    cand->interpFilters = 0;
    cand->isInterintraUsed = 0;
    c.predict(c.predictCtxt, cand, tmpBuf, bwidth);

    // The reference asserts svt_aom_is_interintra_wedge_used(bsize) (the
    // caller contract; the driver asserts only in the caller's debug cell).
    std::int64_t bestInterintraRd = INT64_MAX;
    std::int32_t bestInterintraMode = 4 /* INTERINTRA_MODES */;
    for (int j = 0; j < 4 /* INTERINTRA_MODES */; ++j) {
        const int bsizeGroup = ebSizeGroupLookup[c.bsize];
        const int rmode = c.interIntraModeFacBits[bsizeGroup][j];
        // The hbd arm (SVT_EFFECTIVE_HBD_MD) is the P4 cell; the 8-bit arm is
        // inter::combineInterintra.
        inter::combineInterintra(j, 0 /*use_wedge_interintra*/, 0, 0, c.bsize, c.bsize, iiPredBuf, bwidth,
                                 tmpBuf, bwidth, c.intrapredBuf[j], bwidth);
        std::int64_t rd;
        if (c.useRdModel) {
            int rateSum = 0;
            std::int64_t distSum = 0;
            inter::CurvfitSbCtx fx{};
            fx.bsize = c.bsize;
            fx.bw = bwidth;
            fx.bh = bheight;
            fx.srcBuf = srcBuf;
            fx.srcStride = (std::uint32_t)c.srcStride;
            fx.predBuf = iiPredBuf;
            fx.predStride = (std::uint32_t)bwidth;
            fx.planeFrom = 0;  // PLANE_Y
            fx.planeTo = 0;
            fx.hbdMd = hbdMd;
            fx.fullLambdaMd[0] = c.fullLambdaMd[0];
            fx.fullLambdaMd[1] = c.fullLambdaMd[1];
            fx.quantizer = c.quantizer;
            inter::modelRdForSbWithCurvfit(fx, &rateSum, &distSum, nullptr, nullptr, nullptr);
            rd = inter::rdCost(fullLambda, rateSum + rmode, distSum);
        } else {
            // The hbd arm is the P4 cell; 8-bit svt_aom_sse.
            rd = inter::sse8(srcBuf, c.srcStride, iiPredBuf, bwidth, bwidth, bheight);
        }
        if (rd < bestInterintraRd) {
            bestInterintraRd = rd;
            bestInterintraMode = j;
            cand->interintraMode = j;
        }
    }

    // To test: Enable wedge search if source variance and edge strength are
    // above the thresholds (the reference's comment, kept verbatim).
    std::int64_t bestInterintraRdWedge = INT64_MAX;
    const std::uint8_t iiWedgeMode = c.shape == PART_N_MD ? c.wedgeModeSq : c.wedgeModeNsq;
    if (iiWedgeMode) {
        inter::WedgePickCtx wp{};
        wp.hbdMd = hbdMd;
        wp.fullLambdaMd[0] = c.fullLambdaMd[0];
        wp.fullLambdaMd[1] = c.fullLambdaMd[1];
        wp.useRate = 0;
        wp.useRdModel = c.useRdModel;
        wp.quantizer = (std::int16_t)c.quantizer;
        std::int8_t wedgeIndex = 0;
        bestInterintraRdWedge = inter::pickInterintraWedge(
            wp, c.bsize, c.intrapredBuf[bestInterintraMode], tmpBuf, srcBuf, (std::uint32_t)c.srcStride,
            c.wedgeIdxFacBits, &wedgeIndex);
        cand->interintraWedgeIndex = wedgeIndex;
    }

    // For ii_wedge_mode 1, always inject wedge as a separate candidate; for
    // wedge mode 2 only inject if wedge is better than non-wedge.
    if (iiWedgeMode == 1 || bestInterintraRdWedge < bestInterintraRd) {
        cand->useWedgeInterintra = 1;
    } else {
        cand->useWedgeInterintra = 0;
    }
}

// ---------------------------------------------------------------------------
// wmParamsBridge: the landed l5 warped_motion_parameters + l17 adapters
// ---------------------------------------------------------------------------

namespace {

std::uint8_t selectSamplesAdapter(motion::Mv mv, std::int32_t* pts, std::int32_t* ptsInref, int len,
                                  motion::amvp::BlockSize bsize) {
    l17_inter::Mv m;
    m.x = mv.x;
    m.y = mv.y;
    return l17_inter::selectSamples(m, pts, ptsInref, len, (l17_inter::BlockSize)bsize);
}

bool findProjectionAdapter(int np, const std::int32_t* pts1, const std::int32_t* pts2,
                           motion::amvp::BlockSize bsize, motion::Mv mv,
                           motion::amvp::WarpedMotionParams* wm, int miRow, int miCol) {
    l17_inter::Mv m;
    m.x = mv.x;
    m.y = mv.y;
    l17_inter::WarpedMotionParams lw{};
    lw.wmtype = (l17_inter::TransformationType)wm->wmtype;
    for (int i = 0; i < 6; ++i) lw.wmmat[i] = wm->wmmat[i];
    lw.alpha = wm->alpha;
    lw.beta = wm->beta;
    lw.gamma = wm->gamma;
    lw.delta = wm->delta;
    const bool fail = l17_inter::findProjection(np, pts1, pts2, (l17_inter::BlockSize)bsize, m, &lw, miRow, miCol);
    wm->wmtype = (motion::amvp::TransformationType)lw.wmtype;
    for (int i = 0; i < 6; ++i) wm->wmmat[i] = lw.wmmat[i];
    wm->alpha = lw.alpha;
    wm->beta = lw.beta;
    wm->gamma = lw.gamma;
    wm->delta = lw.delta;
    return fail;
}

}  // namespace

std::uint8_t wmParamsBridge(const motion::amvp::WmSampleInfo* wmSampleInfo,
                            const motion::amvp::MacroBlockD* xd, Mv testMv, int bsize, int bwidth, int bheight,
                            int refFrame, WmParamsMd* wmParams, std::int32_t* numProjRef, int lowerBandTh,
                            int upperBandTh, bool shutApprox) {
    if (xd == nullptr || wmSampleInfo == nullptr) {
        *numProjRef = 0;
        return 0;
    }
    motion::amvp::WarpedMotionParams wm{};
    wm.wmtype = (motion::amvp::TransformationType)wmParams->wmtype;
    for (int i = 0; i < 6; ++i) wm.wmmat[i] = wmParams->wmmat[i];
    std::uint8_t numSamples = 0;
    const bool applyWm = motion::amvp::warpedMotionParameters(
        wmSampleInfo, *xd, toL5Mv(testMv), bsize, bwidth, bheight, refFrame, &wm, &numSamples,
        (std::uint16_t)lowerBandTh, (std::uint16_t)upperBandTh, shutApprox, &selectSamplesAdapter,
        &findProjectionAdapter);
    wmParams->wmtype = (TransformationType)wm.wmtype;
    for (int i = 0; i < 6; ++i) wmParams->wmmat[i] = wm.wmmat[i];
    *numProjRef = numSamples;
    return applyWm ? 1 : 0;
}

// ---------------------------------------------------------------------------
// svt_aom_wm_motion_refinement (mode_decision.c:1911-2049)
// ---------------------------------------------------------------------------

std::uint8_t wmMotionRefinement(const WmRefineCtx& c, InterInjectedCandidate* cand) {
    const Mv neighbors[9] = {{{0, 0}},  {{-1, 0}}, {{0, 1}},  {{1, 0}},  {{0, -1}},
                             {{1, -1}}, {{1, 1}},   {{-1, 1}}, {{-1, -1}}};

    // Set info used to get MV cost (:1918-1922).
    const std::int32_t* mvjcost = c.nmvVecCost;
    const std::int32_t* const* mvcost = c.nmvCostStack;
    const std::uint32_t fullLambda = c.fullLambdaMd8;  // 8bit only
    int errorPerBit = (int)(fullLambda >> 6 /* RD_EPB_SHIFT */);
    errorPerBit += (errorPerBit == 0);
    const std::uint8_t* srcY = c.inputYBuf + c.blkOrgX + c.blkOrgY * c.inputYStride;
    unsigned int sse;
    int mvPrecShift = c.allowHighPrecisionMv ? 0 : 1;
    int bestCost = INT_MAX;
    // local WM always uses one ref - MV for ref0 stored in idx0
    // (the reference's assert(cand->block_mi.ref_frame[1] == NONE_FRAME)).
    Mv searchCentreMv;
    searchCentreMv.as_int = (std::uint32_t)cand->mv[0];
    Mv bestMv = searchCentreMv;
    Mv prevMv = searchCentreMv;
    Mv refMv;
    refMv.as_int = (std::uint32_t)cand->predMv[0];

    int maxIterations = c.refineIterations;
    int totCheckedPos = 0;
    std::uint32_t mvRecord[256];
    for (int iter = 0; iter < maxIterations; iter++) {
        // search the (0,0) offset position only for the first search iteration
        for (int i = (iter ? 1 : 0); i < (c.refineDiag ? 9 : 5); i++) {
            Mv testMv;
            testMv.x = (std::int16_t)(searchCentreMv.x + (neighbors[i].x * (1 << mvPrecShift)));
            testMv.y = (std::int16_t)(searchCentreMv.y + (neighbors[i].y * (1 << mvPrecShift)));

            // Don't re-test previously tested positions (:1948-1961).
            if (iter) {
                if (prevMv.as_int == testMv.as_int) {
                    continue;
                }
                int matchFound = 0;
                for (int j = 0; j < totCheckedPos; j++) {
                    if (testMv.as_int == mvRecord[j]) {
                        matchFound = 1;
                    }
                }
                if (matchFound) {
                    continue;
                }
            }
            mvRecord[totCheckedPos++] = testMv.as_int;
            std::uint8_t localWarpValid;
            if (c.wmParamsFn) {
                localWarpValid = c.wmParamsFn(c.wmParamsCtxt, testMv, c.bsize, c.bwidth, c.bheight,
                                              cand->refFrame[0], &cand->wmParamsL0, &cand->numProjRef,
                                              c.lowerBandTh, c.upperBandTh, c.shutApprox);
            } else {
                localWarpValid = wmParamsBridge(c.wmSampleInfo, c.xd, testMv, c.bsize, c.bwidth, c.bheight,
                                                cand->refFrame[0], &cand->wmParamsL0, &cand->numProjRef,
                                                c.lowerBandTh, c.upperBandTh, c.shutApprox);
            }
            if (!localWarpValid) {
                continue;
            }
            // the reference's assert(cand->block_mi.ref_frame[1] == NONE_FRAME)
            // update MV to be testing MV before calling prediction function
            cand->mv[0] = (std::int32_t)testMv.as_int;
            c.predict(c.predictCtxt, cand, c.scratchPred, c.scratchPredStride);

            int var = (int)c.vf(c.scratchPred, c.scratchPredStride, srcY, c.inputYStride, &sse);
            const motion::Mv testL5 = toL5Mv(testMv);
            const motion::Mv refL5 = toL5Mv(refMv);
            if (c.approxInterRate) {
                var += motion::mvErrCostLight(&testL5, &refL5);
            } else {
                var += motion::mvErrCost(&testL5, &refL5, mvjcost, mvcost, errorPerBit);
            }

            if (var < bestCost) {
                bestMv.as_int = testMv.as_int;
                bestCost = var;
            }
        }
        prevMv.as_int = searchCentreMv.as_int;
        searchCentreMv.as_int = bestMv.as_int;
        if (prevMv.as_int == bestMv.as_int) {
            break;
        }
    }
    cand->mv[0] = (std::int32_t)bestMv.as_int;

    // Derive pred MV for best WM position (:2032-2041).
    Mv bestPredMv[2] = {{{0}}, {{0}}};
    const Mv zero = zeroMv();
    chooseBestAv1MvPred(c.refMvStack, c.refMvCount, c.shutFastRate, c.approxInterRate, c.nmvVecCost,
                        c.nmvCostStack, c.drlModeFacBits, (MvReferenceFrame)cand->refFrame[0],
                        (PredictionMode)cand->mode, bestMv, zero, &cand->drlIndex, bestPredMv);
    cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;

    // Check that final chosen MV is valid (:2043-2048).
    if (!c.corruptedMvCheck ||
        isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                      (std::int32_t)bestMv.as_int, (std::int32_t)bestMv.as_int, 0)) {
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// single_motion_search (mode_decision.c:2107-2218, OBMC arm)
// ---------------------------------------------------------------------------

void singleMotionSearch(const SingleMotionSearchCtx& c, InterInjectedCandidate* cand, Mv bestPredMv,
                        Mv* bestMv, const Mv* refMv, int* rateMv, int refineLevel) {
    bool doFullRefine = false;
    bool doFracRefine = false;
    switch (refineLevel) {
    case 0:
    case 1:
    case 3:
        doFullRefine = true;
        doFracRefine = true;
        break;
    case 2:
    case 4:
        doFullRefine = false;
        doFracRefine = true;
        break;
    default:
        break;
    }
    const std::uint32_t fullLambda = c.fullLambdaMd8;  // 8bit only
    const int miRow = -c.xd->mbToTopEdge / (8 * 4 /* MI_SIZE */);
    const int miCol = -c.xd->mbToLeftEdge / (8 * 4);
    const int miWidth = (int)miSizeWide[c.bsize];
    const int miHeight = (int)miSizeHigh[c.bsize];
    Mv mvMvpFull = bestPredMv;

    MvLimits mvLimits;
    mvLimits.row_min = -(((miRow + miHeight) * 4) + 4 /* AOM_INTERP_EXTEND */);
    mvLimits.col_min = -(((miCol + miWidth) * 4) + 4);
    mvLimits.row_max = (c.miRows - miRow) * 4 + 4;
    mvLimits.col_max = (c.miCols - miCol) * 4 + 4;

    int sadperbit16 = c.sadPerBit;
    int errorperbit = (int)(fullLambda >> 6 /* RD_EPB_SHIFT */);
    errorperbit += (errorperbit == 0);

    Mv best;
    if (doFullRefine) {
        const int sadpb = sadperbit16;
        const MvLimits tmpMvLimits = mvLimits;

        // Note: MV limits are modified here. Always restore the original
        // values after full-pixel motion search (:2154-2156).
        motion::MvLimits l5Limits = toL5Limits(mvLimits);
        const motion::Mv l5Ref = toL5Mv(*refMv);
        motion::setMvSearchRange(&l5Limits, &l5Ref);

        // TODO: should use get_fullmv_from_mv instead of shifting (:2160-2162)
        mvMvpFull.x >>= 3;
        mvMvpFull.y >>= 3;

        best.as_int = 0x7fffffff;  // INVALID_MV (mv.h)

        // The reference switches on cand->block_mi.motion_mode and asserts for
        // non-OBMC (R2); only the OBMC_CAUSAL arm is ported.
        motion::SearchCtx x{};
        x.srcBuf = c.srcBuf;
        x.srcStride = c.srcStride;
        x.refBuf = c.refBuf;
        x.refStride = c.refStride;
        x.mvLimits = l5Limits;
        motion::Mv secondBest;
        secondBest.as_int = 0x7fffffff;
        x.secondBestMv = &secondBest;
        x.approxInterRate = c.approxInterRate;
        x.nmvVecCost = c.nmvVecCost;
        x.mvCostStack = c.mvCostStack;
        x.errorperbit = errorperbit;

        motion::Mv bestL5;
        bestL5.as_int = best.as_int;
        const motion::Mv mvpFullL5 = toL5Mv(mvMvpFull);
        motion::obmcFullPixelSearch(x, c.wsrcBuf, c.maskBuf, &mvpFullL5, sadpb, c.osdf, c.ovf, &l5Ref, &bestL5,
                                    c.fpelSearchRange, c.fpelSearchDiag, c.approxInterRate, c.refBuf, c.refStride);
        best = fromL5Mv(bestL5);
        // x->mv_limits = tmp_mv_limits
        mvLimits = tmpMvLimits;
    } else {  // round-up the default
        best.x = (std::int16_t)(bestPredMv.x >> 3);
        best.y = (std::int16_t)(bestPredMv.y >> 3);
    }

    if (doFracRefine) {
        int dis = 0;
        unsigned int sse1 = 0;
        // The reference's switch asserts for non-OBMC (R2); OBMC_CAUSAL arm:
        motion::ObmcSubpelTreeParams x{};
        x.wsrcBuf = c.wsrcBuf;
        x.maskBuf = c.maskBuf;
        x.mvLimits = toL5Limits(mvLimits);
        x.refBuf = c.refBuf;
        x.refStride = c.refStride;
        x.bsize = c.bsize;
        x.approxInterRate = c.approxInterRate;
        motion::Mv bestL5 = toL5Mv(best);
        const motion::Mv l5Ref = toL5Mv(*refMv);
        motion::findBestObmcSubPixelTreeUp(x, &bestL5, &l5Ref, c.allowHighPrecisionMv, errorperbit, c.varParams,
                                           0 /* forcedStop */, 2 /* itersPerStep */,
                                           const_cast<std::int32_t*>(c.nmvVecCost), c.mvCostStack, &dis, &sse1,
                                           0 /* isSecond */,
                                           3 /* USE_8_TAPS (definitions.h:838); the
                                           reference passes the enum, not 2 (2 is
                                           USE_4_TAPS) - P2-13 correction */);
        best = fromL5Mv(bestL5);
    } else {
        best.x = (std::int16_t)(best.x * 8);
        best.y = (std::int16_t)(best.y * 8);
    }
    *bestMv = best;
    const motion::Mv bestL5 = toL5Mv(best);
    const motion::Mv refL5 = toL5Mv(*refMv);
    if (c.approxInterRate) {
        *rateMv = motion::mvErrCostLight(&bestL5, &refL5);
    } else {
        *rateMv = mvBitCost((std::int32_t)best.as_int, (std::int32_t)refMv->as_int, c.nmvVecCost,
                            c.mvCostStack, MV_COST_WEIGHT);
    }
    (void)cand;
}

// ---------------------------------------------------------------------------
// svt_aom_obmc_motion_refinement (mode_decision.c:2221-2325)
// ---------------------------------------------------------------------------

std::uint8_t obmcMotionRefinement(const ObmcRefineCtx& c, InterInjectedCandidate* cand, int refineLevel) {
    if ((int)blockSizeWide[c.bsize] > c.maxBlkSizeToRefine || (int)blockSizeHigh[c.bsize] > c.maxBlkSizeToRefine) {
        return 1;
    }

    if (c.obmcWeightedPredReady == nullptr || *c.obmcWeightedPredReady == 0) {
        const int miRow = c.blkOrgY >> 2;
        const int miCol = c.blkOrgX >> 2;

        // The reference's dst_buf1_8b[4 * MAX_PLANES * MAX_SB_SQUARE] staging
        // for the 10-bit luma neighbor unpack; 8-bit cells skip it.
        std::vector<std::uint8_t> unpackBuf;
        const std::uint8_t* above = c.obmcBuff0;
        const std::uint8_t* left = c.obmcBuff1;
        if (c.obmcIsLumaNeigh10bit) {
            const int planeSize = 3 * 128 * 128;  // MAX_SB_SQUARE = 128 * 128
            unpackBuf.assign((std::size_t)2 * planeSize * 2, 0);
            std::uint8_t* dstBuf1 = unpackBuf.data();
            std::uint8_t* dstBuf2 = dstBuf1 + 2 * planeSize * 2;
            c.unpack2d((const std::uint16_t*)c.obmcBuff0, c.bwidth, dstBuf1, c.bwidth, c.bwidth, c.bheight);
            c.unpack2d((const std::uint16_t*)c.obmcBuff1, c.bwidth, dstBuf2, c.bwidth, c.bwidth, c.bheight);
            above = dstBuf1;
            left = dstBuf2;
        }

        inter::TargetWeightedPredCtx tw{};
        tw.bsize = c.bsize;
        tw.maxBlkSizeToRefine = c.maxBlkSizeToRefine;
        tw.blkOrgX = c.blkOrgX;
        tw.blkOrgY = c.blkOrgY;
        tw.srcBuf = c.enhancedPicYBuf;
        tw.srcStride = c.enhancedPicYStride;
        tw.maskBuf = c.maskBuf;
        tw.wsrcBuf = c.wsrcBuf;
        tw.miCols = c.miCols;
        tw.miRows = c.miRows;
        inter::calcTargetWeightedPred(tw, c.xd, miRow, miCol, above, c.bwidth, left, c.bwidth);
        if (c.obmcWeightedPredReady != nullptr) {
            *c.obmcWeightedPredReady = 1;
        }
    }

    const int miRow = -c.xd->mbToTopEdge / (8 * 4 /* MI_SIZE */);
    const int miCol = -c.xd->mbToLeftEdge / (8 * 4);

    Mv bestPredMv[2] = {{{0}}, {{0}}};
    // The reference's assert(cand->block_mi.ref_frame[1] == NONE_FRAME) (OBMC
    // only allowed for unipred candidates).
    // x->xdplane[0].pre[0]: setup_pred_block luma origin (miRow*4, miCol*4).
    const std::uint8_t* refBuf = c.refYBuf + (std::size_t)(miRow * 4) * c.refYStride + miCol * 4;
    Mv xBestMv = zeroMv();
    Mv xSecondBest = zeroMv();
    (void)xSecondBest;

    Mv refMv;
    refMv.as_int = (std::uint32_t)cand->predMv[0];
    Mv bestMvArg;
    bestMvArg.as_int = (std::uint32_t)cand->mv[0];
    int tmpRateMv = 0;

    SingleMotionSearchCtx sc{};
    sc.nmvVecCost = c.nmvVecCost;
    sc.mvCostStack = c.nmvCostStack;
    sc.fullLambdaMd8 = c.fullLambdaMd8;
    sc.approxInterRate = c.approxInterRate;
    sc.sadPerBit = c.sadPerBit;
    sc.miRows = c.miRows;
    sc.miCols = c.miCols;
    sc.xd = c.xd;
    sc.bsize = c.bsize;
    sc.bwidth = c.bwidth;
    sc.bheight = c.bheight;
    sc.allowHighPrecisionMv = c.allowHighPrecisionMv;
    sc.srcBuf = nullptr;
    sc.srcStride = 0;
    sc.refBuf = refBuf;
    sc.refStride = c.refYStride;
    sc.wsrcBuf = c.wsrcBuf;
    sc.maskBuf = c.maskBuf;
    sc.fpelSearchRange = c.fpelSearchRange;
    sc.fpelSearchDiag = c.fpelSearchDiag;
    sc.osdf = c.osdf;
    sc.ovf = c.ovf;
    sc.varParams = c.varParams;

    singleMotionSearch(sc, cand, bestMvArg, &xBestMv, &refMv, &tmpRateMv, refineLevel);
    cand->mv[0] = (std::int32_t)xBestMv.as_int;
    const Mv zero = zeroMv();
    chooseBestAv1MvPred(c.refMvStack, c.refMvCount, c.shutFastRate, c.approxInterRate, c.nmvVecCost,
                        c.nmvCostStack, c.drlModeFacBits, (MvReferenceFrame)cand->refFrame[0],
                        (PredictionMode)cand->mode, xBestMv, zero, &cand->drlIndex, bestPredMv);
    cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;
    // Check that final chosen MV is valid.
    if (!c.corruptedMvCheck ||
        isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                      (std::int32_t)cand->mv[0], (std::int32_t)cand->mv[0], 0)) {
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// P2-8: the real InjNs callback set
// ---------------------------------------------------------------------------

namespace {

void iiDriverAdapter(InterInjectedCandidate* cand, void* ctxt) {
    InjNsDriverCtxt* d = (InjNsDriverCtxt*)ctxt;
    interIntraSearch(*d->ii, cand);
}

std::uint8_t wmDriverAdapter(InterInjectedCandidate* cand, void* ctxt) {
    InjNsDriverCtxt* d = (InjNsDriverCtxt*)ctxt;
    return wmMotionRefinement(*d->wm, cand);
}

std::uint8_t wmParamsAdapter(InterInjectedCandidate* cand, void* ctxt) {
    InjNsDriverCtxt* d = (InjNsDriverCtxt*)ctxt;
    Mv mv;
    mv.as_int = (std::uint32_t)cand->mv[0];
    std::int32_t numProj = cand->numProjRef;
    const std::uint8_t ok = wmParamsBridge(d->wmSampleInfo, d->wmXd, mv, d->wmBsize, d->wmBwidth, d->wmBheight,
                                           cand->refFrame[0], &cand->wmParamsL0, &numProj, d->wmLowerBandTh,
                                           d->wmUpperBandTh, false);
    cand->numProjRef = numProj;
    return ok;
}

std::uint8_t obmcDriverAdapter(InterInjectedCandidate* cand, void* ctxt) {
    InjNsDriverCtxt* d = (InjNsDriverCtxt*)ctxt;
    // The :989 gate calls the refinement only at refine_level == 0.
    return obmcMotionRefinement(*d->obmc, cand, 0);
}

}  // namespace

InjNsDrivers makeInjNsDrivers(InjNsDriverCtxt* ctxt) {
    InjNsDrivers d{};
    d.ctxt = ctxt;
    if (ctxt == nullptr) {
        return d;
    }
    d.interIntraSearch = ctxt->ii ? &iiDriverAdapter : nullptr;
    d.wmMotionRefinement = ctxt->wm ? &wmDriverAdapter : nullptr;
    d.warpedMotionParameters = (ctxt->wmSampleInfo != nullptr && ctxt->wmXd != nullptr) ? &wmParamsAdapter : nullptr;
    d.obmcMotionRefinement = ctxt->obmc ? &obmcDriverAdapter : nullptr;
    return d;
}

}  // namespace l16_rdo
