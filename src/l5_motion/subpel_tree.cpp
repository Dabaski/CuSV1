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

}  // namespace motion
