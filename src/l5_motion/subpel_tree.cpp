// P2-2/P2-3/P2-4: the mcomp.c subpel search helpers/trees and the av1me.c OBMC
// subpel tree. Verbatim ports of third_party/SVT-AV1/Source/Lib/Codec/
// mcomp.c:112-770 and av1me.c:708-1054 (pinned fd116158); every body keeps
// the reference control flow, strict updates and 64-bit products. The
// MacroBlockD xd / AV1Common cm parameters are dropped (the only consumer was
// the injected upsampled predictor, now SubpelVarParams::upsampledPredFn).

#include "subpel_tree.h"

#include <cassert>
#include <climits>
#include <cstdint>
#include <cstring>

namespace motion {

namespace {

// definitions.h:338-340: MAX_SB_SQUARE = 128 * 128; the reference's stack pred
// buffers are sized by it (mcomp.c:131, av1me.c:817).
constexpr int kMaxSbSquare = 128 * 128;

// mcomp.h:129-132 svt_av1_is_subpelmv_in_range (static INLINE).
inline bool isSubpelMvInRange(const SubpelMvLimits* mvLimits, const Mv& mv) {
    return (mv.x >= mvLimits->col_min) && (mv.x <= mvLimits->col_max) && (mv.y >= mvLimits->row_min) &&
        (mv.y <= mvLimits->row_max);
}

inline Mv mvOf(int x, int y) {
    Mv m;
    m.x = (std::int16_t)x;
    m.y = (std::int16_t)y;
    return m;
}

// mv.h:22 CHECK_MV_EQUAL (macro in the reference).
inline bool checkMvEqual(const Mv& a, const Mv& b) { return (a.y == b.y) && (a.x == b.x); }

// common_utils.c:39 (verbatim): eb_num_pels_log2_lookup.
constexpr std::uint8_t kEbNumPelsLog2[22] = {4,  5,  5,  6,  7,  7, 8, 9, 9, 10, 11,
                                             11, 12, 13, 13, 14, 6, 6, 8, 8, 10, 10};

// pic_analysis_process.c:936-947 (verbatim): svt_aom_eb_av1_var_offs (the
// constant-128 reference-activity vector the pred_variance_th check scores
// the fullpel prediction against).
constexpr std::uint8_t kVarOffs[128] = {
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128};

// definitions.h:835-848: EIGHTH_PEL 0, QUARTER_PEL 1, HALF_PEL 2, FULL_PEL 3.
constexpr int kFullPel = 3;
constexpr int kQuarterPel = 1;

// utility.h:103 ABS (int form; the tree's hp_mv_th comparison operands).
inline int absInt(int x) { return x >= 0 ? x : -x; }

// definitions.h:457 ROUND_POWER_OF_TWO on the unsigned error values.
inline std::uint32_t roundPow2U(std::uint32_t value, int n) {
    return (value + ((((std::uint32_t)1 << n) >> 1))) >> n;
}

// common_utils.c:286-291 (verbatim): block_size_wide / block_size_high.
constexpr int kBlockWide[22] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
constexpr int kBlockHigh[22] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};

// av1me.c:708-721 (verbatim): search_step_table.
const Mv kSearchStepTable[12] = {
    {{-4, 0}},
    {{4, 0}},
    {{0, -4}},
    {{0, 4}},
    {{-2, 0}},
    {{2, 0}},
    {{0, -2}},
    {{0, 2}},
    {{-1, 0}},
    {{1, 0}},
    {{0, -1}},
    {{0, 1}}};

// av1me.c:869-876 (verbatim): the OBMC subpel helpers.
inline int sp(int x) { return x & 7; }

inline const std::uint8_t* pre(const std::uint8_t* buf, int stride, int r, int c) {
    const int offset = (r >> 3) * stride + (c >> 3);
    return buf + offset;
}

}  // namespace

// mcomp.c:112-152 svt_upsampled_pref_error, verbatim (the upsampled predictor
// is the injected callable; id xd/cm/mi_row/mi_col are routing context only).
int upsampledPrefError(const Mv* thisMv, const SubpelVarParams& varParams, std::uint32_t* sse) {
    const std::uint8_t* src = varParams.srcBuf;
    const std::uint8_t* ref = subpelBufFromMv(varParams.refBuf, varParams.refStride, *thisMv);
    const int srcStride = varParams.srcStride;
    const int refStride = varParams.refStride;
    const int w = varParams.w;
    const int h = varParams.h;
    const int subpelXQ3 = subpelPart(thisMv->x);
    const int subpelYQ3 = subpelPart(thisMv->y);

    std::uint8_t pred[kMaxSbSquare];

    varParams.upsampledPredFn(ref, refStride, pred, w, h, subpelXQ3, subpelYQ3, varParams.subpelSearchType);
    return (int)varParams.vf(pred, w, src, srcStride, sse);
}

// mcomp.c:176-215 svt_check_better_fast, verbatim.
std::uint32_t checkBetterFast(const Mv* thisMv, Mv* bestMv, const SubpelMvLimits* mvLimits,
                              const SubpelVarParams& varParams, const MvCostParam* mvCostParams,
                              std::uint32_t* besterr, std::uint32_t* sse1, int* distortion, int* hasBetterMv,
                              int isScaled) {
    std::uint32_t cost;
    if (isSubpelMvInRange(mvLimits, *thisMv)) {
        std::uint32_t sse;
        int thismse;
        cost = (std::uint32_t)mvErrCostFromParams(thisMv, mvCostParams);
        if (mvCostParams->mvCostType == MV_COST_OPT) {
            const std::int64_t bestcost = (std::int64_t)(*distortion + cost);
            if (bestcost > (((std::int64_t)*besterr * (std::int64_t)mvCostParams->earlyExitTh) / 1000)) {
                return (std::uint32_t)bestcost;
            }
        }
        // mcomp.c:194-198: the scaled path uses the upsampled prediction; the
        // fast path uses the bilinear estimated error (svf).
        if (isScaled) {
            thismse = upsampledPrefError(thisMv, varParams, &sse);
        } else {
            thismse = estimatedPrefError(thisMv, varParams, &sse);
        }
        cost += (std::uint32_t)thismse;
        int weight = 100;
        if (varParams.biasFp && (*bestMv).x % 8 == 0 && (*bestMv).y % 8 == 0) {
            weight = varParams.biasFp;
        }
        if ((((std::uint64_t)cost * (std::uint64_t)weight) / 100u) < *besterr) {
            *besterr = cost;
            *bestMv = *thisMv;
            *distortion = thismse;
            *sse1 = sse;
            *hasBetterMv |= 1;
        }
    } else {
        cost = (std::uint32_t)INT_MAX;
    }
    return cost;
}

// mcomp.c:219-246 svt_check_better, verbatim.
std::uint32_t checkBetter(const Mv* thisMv, Mv* bestMv, const SubpelMvLimits* mvLimits,
                          const SubpelVarParams& varParams, const MvCostParam* mvCostParams,
                          std::uint32_t* besterr, std::uint32_t* sse1, int* distortion, int* isBetter) {
    std::uint32_t cost;
    if (isSubpelMvInRange(mvLimits, *thisMv)) {
        std::uint32_t sse;
        int thismse;
        thismse = upsampledPrefError(thisMv, varParams, &sse);
        cost = (std::uint32_t)mvErrCostFromParams(thisMv, mvCostParams);
        cost += (std::uint32_t)thismse;
        int weight = 100;
        if (varParams.biasFp && (*bestMv).x % 8 == 0 && (*bestMv).y % 8 == 0) {
            weight = varParams.biasFp;
        }
        if ((((std::uint64_t)cost * (std::uint64_t)weight) / 100u) < *besterr) {
            *besterr = cost;
            *bestMv = *thisMv;
            *distortion = thismse;
            *sse1 = sse;
            *isBetter |= 1;
        }
    } else {
        cost = (std::uint32_t)INT_MAX;
    }
    return cost;
}

// mcomp.c:256-284 svt_first_level_check, verbatim.
Mv firstLevelCheck(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                   const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                   std::uint32_t* sse1, int* distortion) {
    int      dummy = 0;
    const Mv leftMv = mvOf(thisMv.x - hstep, thisMv.y);
    const Mv rightMv = mvOf(thisMv.x + hstep, thisMv.y);
    const Mv topMv = mvOf(thisMv.x, thisMv.y - hstep);
    const Mv bottomMv = mvOf(thisMv.x, thisMv.y + hstep);

    const std::uint32_t left =
        checkBetter(&leftMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy);
    const std::uint32_t right =
        checkBetter(&rightMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy);
    const std::uint32_t up =
        checkBetter(&topMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy);
    const std::uint32_t down =
        checkBetter(&bottomMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy);

    const Mv diagStep = getBestDiagStep(hstep, left, right, up, down);
    const Mv diagMv = mvOf(thisMv.x + diagStep.x, thisMv.y + diagStep.y);

    // Check the diagonal direction with the best mv
    checkBetter(&diagMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy);

    return diagStep;
}

// mcomp.c:289-348 svt_second_level_check_v2, verbatim.
void secondLevelCheckV2(const Mv thisMv, Mv diagStep, Mv* bestMv, const SubpelMvLimits* mvLimits,
                        const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                        std::uint32_t* sse1, int* distortion, int isScaled) {
    assert(bestMv->y == thisMv.y + diagStep.y || bestMv->x == thisMv.x + diagStep.x);
    if (checkMvEqual(thisMv, *bestMv)) {
        return;
    } else if (thisMv.y == bestMv->y) {
        // Search away from diagonal step since diagonal search did not provide any
        // improvement
        diagStep.y = (std::int16_t)(diagStep.y * -1);
    } else if (thisMv.x == bestMv->x) {
        diagStep.x = (std::int16_t)(diagStep.x * -1);
    }

    const Mv rowBiasMv = mvOf(bestMv->x, bestMv->y + diagStep.y);
    const Mv colBiasMv = mvOf(bestMv->x + diagStep.x, bestMv->y);
    const Mv diagBiasMv = mvOf(bestMv->x + diagStep.x, bestMv->y + diagStep.y);
    int      hasBetterMv = 0;
    checkBetter(&rowBiasMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &hasBetterMv);
    checkBetter(&colBiasMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &hasBetterMv);

    // Do an additional search if the second iteration gives a better mv
    if (hasBetterMv) {
        checkBetter(&diagBiasMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &hasBetterMv);
    }
    (void)isScaled;
}

// mcomp.c:351-359 svt_upsampled_setup_center_error, verbatim (the vf sse out
// is the same pointer as the distortion out, as in the reference).
std::uint32_t upsampledSetupCenterError(const Mv* bestMv, const SubpelVarParams& varParams,
                                        const MvCostParam* mvCostParams, std::uint32_t* distortion) {
    const std::uint8_t* ref = subpelBufFromMv(varParams.refBuf, varParams.refStride, *bestMv);
    *distortion = varParams.vf(ref, varParams.refStride, varParams.srcBuf, varParams.srcStride, distortion);
    return *distortion + (std::uint32_t)mvErrCostFromParams(bestMv, mvCostParams);
}

// mcomp.c:364-418 first_level_check_fast, verbatim.
Mv firstLevelCheckFast(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                       const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                       std::uint32_t orgerr, std::uint32_t* sse1, int* distortion, int isScaled) {
    // Check the four cardinal directions
    const Mv  leftMv = mvOf(thisMv.x - hstep, thisMv.y);
    int       dummy = 0;
    const std::uint32_t left =
        checkBetterFast(&leftMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

    const Mv  rightMv = mvOf(thisMv.x + hstep, thisMv.y);
    const std::uint32_t right =
        checkBetterFast(&rightMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

    const Mv  topMv = mvOf(thisMv.x, thisMv.y - hstep);
    const std::uint32_t up =
        checkBetterFast(&topMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

    const Mv  bottomMv = mvOf(thisMv.x, thisMv.y + hstep);
    const std::uint32_t down =
        checkBetterFast(&bottomMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

    const Mv diagStep = getBestDiagStep(hstep, left, right, up, down);
    const Mv diagMv = mvOf(thisMv.x + diagStep.x, thisMv.y + diagStep.y);
    if (*besterr >= orgerr) {
        return diagStep;
    }
    // Check the diagonal direction with the best mv
    checkBetterFast(&diagMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy, isScaled);

    return diagStep;
}

// mcomp.c:422-554 second_level_check_fast, verbatim.
void secondLevelCheckFast(const Mv thisMv, const Mv diagStep, Mv* bestMv, int hstep,
                          const SubpelMvLimits* mvLimits, const SubpelVarParams& varParams,
                          const MvCostParam* mvCostParams, std::uint32_t* besterr, std::uint32_t* sse1,
                          int* distortion, int isScaled) {
    assert(diagStep.y == hstep || diagStep.y == -hstep);
    assert(diagStep.x == hstep || diagStep.x == -hstep);
    const int tr = thisMv.y;
    const int tc = thisMv.x;
    const int br = bestMv->y;
    const int bc = bestMv->x;
    int       dummy = 0;
    if (tr != br && tc != bc) {
        assert(diagStep.x == bc - tc);
        assert(diagStep.y == br - tr);
        const Mv chessMv1 = mvOf(bc + diagStep.x, br);
        const Mv chessMv2 = mvOf(bc, br + diagStep.y);
        checkBetterFast(&chessMv1, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
        checkBetterFast(&chessMv2, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
    } else if (tr == br && tc != bc) {
        assert(diagStep.x == bc - tc);
        // Continue searching in the best direction
        const Mv bottomLongMv = mvOf(bc + diagStep.x, br + hstep);
        const Mv topLongMv = mvOf(bc + diagStep.x, br - hstep);
        checkBetterFast(&bottomLongMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
        checkBetterFast(&topLongMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

        // Search in the direction opposite of the best quadrant
        const Mv revMv = mvOf(bc, br - diagStep.y);
        checkBetterFast(&revMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
    } else if (tr != br && tc == bc) {
        assert(diagStep.y == br - tr);
        // Continue searching in the best direction
        const Mv rightLongMv = mvOf(bc + hstep, br + diagStep.y);
        const Mv leftLongMv = mvOf(bc - hstep, br + diagStep.y);
        checkBetterFast(&rightLongMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
        checkBetterFast(&leftLongMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);

        // Search in the direction opposite of the best quadrant
        const Mv revMv = mvOf(bc - diagStep.x, br);
        checkBetterFast(&revMv, bestMv, mvLimits, varParams, mvCostParams, besterr, sse1, distortion, &dummy,
                        isScaled);
    }
}

// mcomp.c:559-595 two_level_checks_fast, verbatim.
void twoLevelChecksFast(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                        const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                        std::uint32_t orgerr, std::uint32_t* sse1, int* distortion, int iters, int isScaled) {
    const Mv diagStep = firstLevelCheckFast(thisMv, bestMv, hstep, mvLimits, varParams, mvCostParams, besterr, orgerr,
                                            sse1, distortion, isScaled);
    if (*besterr < orgerr) {
        if (iters > 1) {
            secondLevelCheckFast(thisMv, diagStep, bestMv, hstep, mvLimits, varParams, mvCostParams, besterr, sse1,
                                 distortion, isScaled);
        }
    }
}

// mcomp.c:599-681 svt_av1_find_best_sub_pixel_tree_pruned, verbatim.
int findBestSubPixelTreePruned(SubpelTreeCtx* ictx, const SubpelTreeParams* msParams, Mv startMv, Mv* bestMv,
                               int* distortion, std::uint32_t* sse1, amvp::BlockSize bsize) {
    const int            allowHp = msParams->allowHp;
    const int            forcedStop = msParams->forcedStop;
    const int            itersPerStep = msParams->itersPerStep;
    const SubpelMvLimits* mvLimits = &msParams->mvLimits;
    const MvCostParam*   mvCostParams = &msParams->mvCostParams;
    const SubpelVarParams* varParams = &msParams->varParams;
    int                  hstep = 4;  // INIT_SUBPEL_STEP_SIZE (mcomp.c:86)
    std::uint32_t        besterr;
    std::uint32_t        orgError;
    *bestMv = startMv;

    const int isScaled = 0;
    besterr = upsampledSetupCenterError(bestMv, *varParams, mvCostParams, (std::uint32_t*)distortion);

    if (ictx != nullptr && msParams->searchStage == 0 /* SPEL_ME */) {
        ictx->fpMeDist[msParams->listIdx][msParams->refIdx] = besterr;
    }

    const std::uint32_t thNormalizer =
        (std::uint32_t)varParams->w * (std::uint32_t)varParams->h * (std::uint32_t)msParams->absThMult;
    if (besterr < thNormalizer) {
        return (int)besterr;
    }
    // How many steps to take. A round of 0 means fullpel search only, 1 means
    // half-pel, and so on.
    const int round = (kFullPel - forcedStop) < (3 - (allowHp ? 0 : 1)) ? (kFullPel - forcedStop)
                                                                        : (3 - (allowHp ? 0 : 1));

    // If forced_stop is FULL_PEL, return.
    if (!round) {
        return (int)besterr;
    }
    // Exit subpel search if the variance of the full-pel predicted samples is low (i.e. where likely interpolation will not modify the integer samples)
    if (msParams->predVarianceTh) {
        const std::uint8_t* ref = subpelBufFromMv(varParams->refBuf, varParams->refStride, *bestMv);
        std::uint32_t       sse;
        const std::uint32_t var = varParams->vf(ref, varParams->refStride, kVarOffs, 0, &sse);
        const int           blockVar = (int)roundPow2U(var, kEbNumPelsLog2[(int)bsize]);

        if (blockVar < msParams->predVarianceTh) {
            return (int)besterr;
        }
    }
    if (msParams->skipDiagRefinement >= 4) {
        orgError = 0;
    } else {
        const std::uint32_t demo = msParams->skipDiagRefinement >= 2
            ? ((varParams->w >= 64 || varParams->h >= 64) ? 2u : 1u)
            : 1u;
        orgError = msParams->skipDiagRefinement ? besterr / demo : (std::uint32_t)INT_MAX;
    }
    for (int iter = 0; iter < round; ++iter) {
        const std::uint32_t prevBesterr = besterr;
        twoLevelChecksFast(startMv, bestMv, hstep, mvLimits, *varParams, mvCostParams, &besterr, orgError, sse1,
                           distortion, itersPerStep, isScaled);
        hstep >>= 1;
        startMv = *bestMv;
        if (msParams->skipDiagRefinement && iter < kQuarterPel) {
            orgError = orgError < besterr ? orgError : besterr;
        }
        const std::int64_t cur = (std::int64_t)(besterr > 1u ? besterr : 1u);
        const std::int64_t prev = (std::int64_t)(prevBesterr > 1u ? prevBesterr : 1u);
        const std::int32_t deviation = (std::int32_t)(((cur - prev) * 100) / prev);
        if (deviation >= msParams->roundDevTh) {
            return (int)besterr;
        }
    }
    return (int)besterr;
}

// mcomp.c:683-770 svt_av1_find_best_sub_pixel_tree, verbatim.
int findBestSubPixelTree(SubpelTreeCtx* ictx, const SubpelTreeParams* msParams, Mv startMv, Mv* bestMv,
                         int* distortion, std::uint32_t* sse1, amvp::BlockSize bsize) {
    SubpelTreeCtx*        ctx = ictx;
    const int             allowHp = msParams->allowHp;
    const int             forcedStop = msParams->forcedStop;
    const int             itersPerStep = msParams->itersPerStep;
    const MvCostParam*    mvCostParams = &msParams->mvCostParams;
    const SubpelVarParams* varParams = &msParams->varParams;
    const SubpelMvLimits* mvLimits = &msParams->mvLimits;

    // How many steps to take. A round of 0 means fullpel search only, 1 means
    // half-pel, and so on.
    int round = (kFullPel - forcedStop) < (3 - (allowHp ? 0 : 1)) ? (kFullPel - forcedStop)
                                                                  : (3 - (allowHp ? 0 : 1));
    int hstep = 4;  // INIT_SUBPEL_STEP_SIZE (mcomp.c:86)

    std::uint32_t besterr;

    *bestMv = startMv;
    const int isScaled = 0;
    besterr = upsampledSetupCenterError(bestMv, *varParams, mvCostParams, (std::uint32_t*)distortion);
    if (ctx != nullptr && msParams->searchStage == 0 /* SPEL_ME */) {
        ctx->fpMeDist[msParams->listIdx][msParams->refIdx] = besterr;
        if (ctx->pdPass == 1 /* PD_PASS_1 */ && ctx->mvpTh) {
            const std::uint32_t bestMvperr = ctx->bestFpMvpDist[msParams->listIdx][msParams->refIdx];
            const int           bestMvpIdx = ctx->bestFpMvpIdx[msParams->listIdx][msParams->refIdx];
            const int           mvpErr = (int)bestMvperr + 1;
            const int           meErr = (int)besterr + 1;
            const std::int32_t  deviation = ((meErr - mvpErr) * 100) / meErr;
            if (deviation >= ctx->mvpTh) {
                round = 1;
            } else if (absInt(bestMv->x - ctx->mvpArray[msParams->listIdx][msParams->refIdx][bestMvpIdx].x) >
                           ctx->hpMvTh ||
                       absInt(bestMv->y - ctx->mvpArray[msParams->listIdx][msParams->refIdx][bestMvpIdx].y) >
                           ctx->hpMvTh) {
                round = round < 2 ? round : 2;
            }
        }
    }
    const std::uint32_t thNormalizer =
        (std::uint32_t)varParams->w * (std::uint32_t)varParams->h * (std::uint32_t)msParams->absThMult;
    if (besterr < thNormalizer) {
        return (int)besterr;
    }

    // If forced_stop is FULL_PEL, return.
    if (!round) {
        return (int)besterr;
    }
    // Exit subpel search if the variance of the full-pel predicted samples is low (i.e. where likely interpolation will not modify the integer samples)
    if (msParams->predVarianceTh) {
        const std::uint8_t* ref = subpelBufFromMv(varParams->refBuf, varParams->refStride, *bestMv);
        std::uint32_t       sse;
        const std::uint32_t var = varParams->vf(ref, varParams->refStride, kVarOffs, 0, &sse);
        const int           blockVar = (int)roundPow2U(var, kEbNumPelsLog2[(int)bsize]);

        if (blockVar < msParams->predVarianceTh) {
            return (int)besterr;
        }
    }
    for (int iter = 0; iter < round; ++iter) {
        Mv iterCenterMv = *bestMv;
        Mv diagStep;
        diagStep = firstLevelCheck(iterCenterMv, bestMv, hstep, mvLimits, *varParams, mvCostParams, &besterr, sse1,
                                   distortion);

        // Check diagonal sub-pixel position
        if (!checkMvEqual(iterCenterMv, *bestMv) && itersPerStep > 1) {
            secondLevelCheckV2(iterCenterMv, diagStep, bestMv, mvLimits, *varParams, mvCostParams, &besterr, sse1,
                               distortion, isScaled);
        }

        hstep >>= 1;
    }

    return (int)besterr;
}

// ===========================================================================
// P2-4: the av1me.c OBMC subpel surface.
// ===========================================================================

const Mv* obmcSearchStepTable() { return kSearchStepTable; }

// av1me.c:811-848 upsampled_obmc_pref_error, verbatim (the hbd arm is
// CONFIG_AV1_HIGHBITDEPTH == 0 in the pinned tree - 8-bit cell; the
// reference's svt_aom_upsampled_pred call is the injected callable).
std::uint32_t upsampledObmcPrefError(const Mv* mv, const std::int32_t* mask, const SubpelVarParams& varParams,
                                     const std::int32_t* wsrc, const std::uint8_t* y, int yStride, int subpelXQ3,
                                     int subpelYQ3, int w, int h, std::uint32_t* sse, int subpelSearch) {
    std::uint32_t besterr;
    (void)mv;

    std::uint8_t pred[kMaxSbSquare];
    varParams.upsampledPredFn(y, yStride, pred, w, h, subpelXQ3, subpelYQ3, subpelSearch);
    besterr = varParams.ovf(pred, w, wsrc, mask, sse);
    return besterr;
}

// av1me.c:850-866 upsampled_setup_obmc_center_error, verbatim.
std::uint32_t upsampledSetupObmcCenterError(const Mv* bestMv, const Mv* refMv, int errorPerBit,
                                            const std::int32_t* mask, const SubpelVarParams& varParams,
                                            const std::int32_t* wsrc, const std::uint8_t* y, int yStride, int w,
                                            int h, int offset, int* mvjcost, const int* const mvcost[2],
                                            std::uint32_t* sse1, int* distortion,
                                            std::uint8_t useLowPrecisionCostEstimation, int subpelSearch) {
    std::uint32_t besterr = upsampledObmcPrefError(bestMv, mask, varParams, wsrc, y + offset, yStride, 0, 0, w, h,
                                                   sse1, subpelSearch);
    *distortion = (int)besterr;
    if (useLowPrecisionCostEstimation) {
        besterr += (std::uint32_t)mvErrCostLight(bestMv, refMv);
    } else {
        besterr += (std::uint32_t)mvErrCost(bestMv, refMv, mvjcost, mvcost, errorPerBit);
    }
    return besterr;
}

// av1me.c:878-1054 svt_av1_find_best_obmc_sub_pixel_tree_up, verbatim. The
// xd/cm/mi_row/mi_col routing context drops (the injected predictor ignores
// it); the reference's CHECK_BETTER0/CHECK_BETTER1 + SECOND_LEVEL_CHECKS_BEST
// macro family becomes the two checkBetter lambdas + runSecondLevel.
int findBestObmcSubPixelTreeUp(const ObmcSubpelTreeParams& x, Mv* bestMv, const Mv* refMv, int allowHp,
                               int errorPerBit, const SubpelVarParams& varParams, int forcedStop, int itersPerStep,
                               int* mvjcost, const int* const mvcost[2], int* distortion, std::uint32_t* sse1,
                               int isSecond, int useAccurateSubpelSearch) {
    const int32_t* const wsrc = x.wsrcBuf;
    const int32_t* const mask = x.maskBuf;
    const int32_t* const z = wsrc;
    const int32_t* const srcAddress = z;
    (void)srcAddress;
    // The reference selects x->xdplane[0].pre[is_second] here; the port
    // resolves the active reference plane at the caller into x.refBuf (the
    // S5 ruling, as in getObmcMvpredVar).
    (void)isSecond;
    std::uint32_t besterr = (std::uint32_t)INT_MAX;
    std::uint32_t sse;
    std::uint32_t thismse;
    int           br = bestMv->y * 8;
    int           bc = bestMv->x * 8;
    int           hstep = 4;
    int           round = 3 - forcedStop;
    int           tr;
    int           tc;
    const Mv*     searchStep = kSearchStepTable;
    int           bestIdx = -1;
    std::uint32_t costArray[5];
    const int     w = kBlockWide[x.bsize];
    const int     h = kBlockHigh[x.bsize];
    const std::uint8_t lp = x.approxInterRate;
    int           minc, maxc, minr, maxr;

    setSubpelMvSearchRange(&x.mvLimits, &minc, &maxc, &minr, &maxr, refMv);

    const std::uint8_t* y = x.refBuf;
    const int           yStride = x.refStride;
    const int           offset = bestMv->y * yStride + bestMv->x;

    if (!allowHp && round == 3) {
        round = 2;
    }

    bestMv->y = (std::int16_t)(bestMv->y * 8);
    bestMv->x = (std::int16_t)(bestMv->x * 8);
    // use_accurate_subpel_search can be 0 or 1 or 2
    besterr = useAccurateSubpelSearch
        ? upsampledSetupObmcCenterError(bestMv, refMv, errorPerBit, mask, varParams, z, y, yStride, w, h, offset,
                                        mvjcost, mvcost, sse1, distortion, lp, useAccurateSubpelSearch)
        : setupObmcCenterError(mask, bestMv, refMv, errorPerBit, varParams.ovf, z, y, yStride, offset, mvjcost, mvcost,
                               sse1, lp, distortion);

    // The reference CHECK_BETTER0(v, r, c, lp) (the osvf path).
    auto checkBetter0 = [&](std::uint32_t& v, int r, int c) {
        if (c >= minc && c <= maxc && r >= minr && r <= maxr) {
            thismse = varParams.osvf(pre(y, yStride, r, c), yStride, sp(c), sp(r), z, mask, &sse);
            const Mv thisMv = mvOf(c, r);
            if (lp) {
                v = (std::uint32_t)mvErrCostLight(&thisMv, refMv);
            } else {
                v = (std::uint32_t)mvErrCost(&thisMv, refMv, mvjcost, mvcost, errorPerBit);
            }
            if ((v + thismse) < besterr) {
                besterr = v + thismse;
                br = r;
                bc = c;
                *distortion = (int)thismse;
                *sse1 = sse;
            }
        } else {
            v = (std::uint32_t)INT_MAX;
        }
    };
    // The reference CHECK_BETTER1(v, r, c, lp) (the upsampled OBMC path).
    auto checkBetter1 = [&](std::uint32_t& v, int r, int c) {
        if (c >= minc && c <= maxc && r >= minr && r <= maxr) {
            const Mv thisMv = mvOf(c, r);
            thismse = upsampledObmcPrefError(&thisMv, mask, varParams, z, pre(y, yStride, r, c), yStride, sp(c),
                                             sp(r), w, h, &sse, useAccurateSubpelSearch);
            if (lp) {
                v = (std::uint32_t)mvErrCostLight(&thisMv, refMv);
            } else {
                v = (std::uint32_t)mvErrCost(&thisMv, refMv, mvjcost, mvcost, errorPerBit);
            }
            if ((v + thismse) < besterr) {
                besterr = v + thismse;
                br = r;
                bc = c;
                *distortion = (int)thismse;
                *sse1 = sse;
            }
        } else {
            v = (std::uint32_t)INT_MAX;
        }
    };

    for (int iter = 0; iter < round; ++iter) {
        // Check vertical and horizontal sub-pixel positions.
        int idx = 0;
        for (; idx < 4; ++idx) {
            tr = br + searchStep[idx].y;
            tc = bc + searchStep[idx].x;
            if (tc >= minc && tc <= maxc && tr >= minr && tr <= maxr) {
                const Mv thisMv = mvOf(tc, tr);
                thismse = useAccurateSubpelSearch
                    ? upsampledObmcPrefError(&thisMv, mask, varParams, z, pre(y, yStride, tr, tc), yStride, sp(tc),
                                             sp(tr), w, h, &sse, useAccurateSubpelSearch)
                    : varParams.osvf(pre(y, yStride, tr, tc), yStride, sp(tc), sp(tr), z, mask, &sse);
                if (lp) {
                    costArray[idx] = thismse + (std::uint32_t)mvErrCostLight(&thisMv, refMv);
                } else {
                    costArray[idx] = thismse + (std::uint32_t)mvErrCost(&thisMv, refMv, mvjcost, mvcost, errorPerBit);
                }
                if (costArray[idx] < besterr) {
                    bestIdx = idx;
                    besterr = costArray[idx];
                    *distortion = (int)thismse;
                    *sse1 = sse;
                }
            } else {
                costArray[idx] = (std::uint32_t)INT_MAX;
            }
        }

        // Check diagonal sub-pixel position
        int kc = (costArray[0] <= costArray[1] ? -hstep : hstep);
        int kr = (costArray[2] <= costArray[3] ? -hstep : hstep);

        tc = bc + kc;
        tr = br + kr;
        if (tc >= minc && tc <= maxc && tr >= minr && tr <= maxr) {
            const Mv thisMv = mvOf(tc, tr);
            thismse = useAccurateSubpelSearch
                ? upsampledObmcPrefError(&thisMv, mask, varParams, z, pre(y, yStride, tr, tc), yStride, sp(tc),
                                         sp(tr), w, h, &sse, useAccurateSubpelSearch)
                : varParams.osvf(pre(y, yStride, tr, tc), yStride, sp(tc), sp(tr), z, mask, &sse);
            if (lp) {
                costArray[4] = thismse + (std::uint32_t)mvErrCostLight(&thisMv, refMv);
            } else {
                costArray[4] = thismse + (std::uint32_t)mvErrCost(&thisMv, refMv, mvjcost, mvcost, errorPerBit);
            }

            if (costArray[4] < besterr) {
                bestIdx = 4;
                besterr = costArray[4];
                *distortion = (int)thismse;
                *sse1 = sse;
            }
        } else {
            costArray[idx] = (std::uint32_t)INT_MAX;
        }

        if (bestIdx < 4 && bestIdx >= 0) {
            br += searchStep[bestIdx].y;
            bc += searchStep[bestIdx].x;
        } else if (bestIdx == 4) {
            br = tr;
            bc = tc;
        }

        if (itersPerStep > 1 && bestIdx != -1) {
            // SECOND_LEVEL_CHECKS_BEST(1) / (0): the reference macro family,
            // expanded for the accurate and fast check callables.
            auto secondLevel = [&](bool accurate) {
                std::uint32_t second;
                const int     br0 = br;
                const int     bc0 = bc;
                assert(tr == br || tc == bc);
                if (tr == br && tc != bc) {
                    kc = bc - tc;
                } else if (tr != br && tc == bc) {
                    kr = br - tr;
                }
                if (accurate) {
                    checkBetter1(second, br0 + kr, bc0);
                    checkBetter1(second, br0, bc0 + kc);
                    if (br0 != br || bc0 != bc) checkBetter1(second, br0 + kr, bc0 + kc);
                } else {
                    checkBetter0(second, br0 + kr, bc0);
                    checkBetter0(second, br0, bc0 + kc);
                    if (br0 != br || bc0 != bc) checkBetter0(second, br0 + kr, bc0 + kc);
                }
            };
            if (useAccurateSubpelSearch) {
                secondLevel(true);
            } else {
                secondLevel(false);
            }
        }

        searchStep += 4;
        hstep >>= 1;
        bestIdx = -1;
    }

    bestMv->y = (std::int16_t)br;
    bestMv->x = (std::int16_t)bc;

    return (int)besterr;
}

}  // namespace motion
