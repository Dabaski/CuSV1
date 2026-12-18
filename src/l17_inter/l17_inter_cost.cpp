#include "l17_inter_cost.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

// Defined in warped_motion.cpp (ported to l17_inter)
// Forward declaration or local namespace helper
namespace l17_inter {
// We assume warpPlane is available in warped_motion.h/cpp
// svt_nxm_sad_kernel is assumed to be available in the l17 context or core

namespace {
// The finite-subexponential bit-count family, 1:1 with the reference
// entropy_coding.c:2841-2994 (recenter_nonneg :2842-2850,
// recenter_finite_nonneg :2854-2860, count_primitive_quniform :2891-2898,
// count_primitive_subexpfin :2947-2970, count_primitive_refsubexpfin :2992-
// 2994). P2-14b: the earlier local "simplified" helper here was not the
// reference formula (it ignored the recenter map and the subexpfin prefix
// bits) and inflated gmGetParamsCost by ~4x, which made the GM error-
// advantage gate reject a valid ROTZOOM model (global_me.c:433-438). It is
// replaced by the reference transcription; pinned by test_p2_14b_gm_cost.cpp.
constexpr int32_t kSubexpfinK = 3;  // definitions.h:1721 SUBEXPFIN_K
constexpr int32_t kGmAlphaPrecBits = 15;  // definitions.h:1729
constexpr int32_t kGmAlphaPrecDiff = 16 - kGmAlphaPrecBits;  // :1731 (16-15)
constexpr int32_t kGmAbsAlphaBits = 12;  // definitions.h:1730
constexpr int32_t kGmAlphaMax = 1 << kGmAbsAlphaBits;  // :1735 (4096)
constexpr int32_t kGmAbsTransBits = 12;  // definitions.h:1723
constexpr int32_t kGmAbsTransOnlyBits = 12 - 6 + 3;  // :1724 (9)
constexpr int32_t kGmTransPrecDiff = 16 - 6;  // :1725 (10)
constexpr int32_t kGmTransOnlyPrecDiff = 16 - 3;  // :1726 (13)
constexpr int32_t kProbCostShift = 9;  // AV1_PROB_COST_SHIFT

int32_t getMsb(uint16_t n) {
    int32_t r = -1;
    while (n) {
        n = (uint16_t)(n >> 1);
        ++r;
    }
    return r;
}

// entropy_coding.c:2842-2850 recenter_nonneg.
int32_t recenterNonneg(uint16_t r, uint16_t v) {
    if (v > (uint16_t)(r << 1)) {
        return v;
    } else if (v >= r) {
        return (int32_t)((uint16_t)(v - r) << 1);
    } else {
        return (int32_t)((uint16_t)((r - v) << 1) - 1);
    }
}

// entropy_coding.c:2854-2860 recenter_finite_nonneg.
int32_t recenterFiniteNonneg(uint16_t n, uint16_t r, uint16_t v) {
    if ((uint16_t)(r << 1) <= n) {
        return recenterNonneg(r, v);
    } else {
        return recenterNonneg((uint16_t)(n - 1 - r), (uint16_t)(n - 1 - v));
    }
}

// entropy_coding.c:2891-2898 svt_aom_count_primitive_quniform.
int32_t countPrimitiveQuniform(uint16_t n, uint16_t v) {
    if (n <= 1) return 0;
    const int32_t l = getMsb((uint16_t)(n - 1)) + 1;
    const int32_t m = (1 << l) - n;
    return v < m ? l - 1 : l;
}

// entropy_coding.c:2947-2970 svt_aom_count_primitive_subexpfin.
int32_t countPrimitiveSubexpfin(uint16_t n, uint16_t k, uint16_t v) {
    int32_t count = 0;
    int32_t i = 0;
    int32_t mk = 0;
    for (;;) {
        const int32_t b = i ? (int32_t)k + i - 1 : (int32_t)k;
        const int32_t a = 1 << b;
        if ((int32_t)n <= mk + 3 * a) {
            count += countPrimitiveQuniform((uint16_t)(n - mk), (uint16_t)(v - mk));
            break;
        }
        const int32_t t = (v >= mk + a);
        count++;
        if (t) {
            i = i + 1;
            mk += a;
        } else {
            count += b;
            break;
        }
    }
    return count;
}

// entropy_coding.c:2992-2994 svt_aom_count_primitive_refsubexpfin.
int32_t countPrimitiveRefsubexpfin(uint16_t n, uint16_t k, uint16_t ref, uint16_t v) {
    return countPrimitiveSubexpfin(n, k, (uint16_t)recenterFiniteNonneg(n, ref, v));
}
} // namespace

// Reference: global_me.c:305
void upscaleWmParams(WarpedMotionParams* wmParams, uint8_t scaleFactor) {
    if (scaleFactor > 1) {
        // 1:1 port from global_me.c:305-318. GM_TRANS_MIN = -GM_TRANS_MAX with
        // GM_TRANS_MAX = 1 << GM_ABS_TRANS_BITS = 4096 (definitions.h:1723,
        // :1734-1737) and GM_TRANS_DECODE_FACTOR = 1 << GM_TRANS_PREC_DIFF =
        // 1 << 10 (definitions.h:1725, :1727): the clamp bounds are
        // +-4096 * 1024. P2-14b: the earlier local twin used a decode factor
        // of 16 (a 64x-too-tight clamp); pinned by test_p2_14b_gm_cost.cpp.
        const int32_t gmTransMin = -(1 << 12);
        const int32_t gmTransMax = (1 << 12);
        const int32_t gmTransDecodeFactor = 1 << kGmTransPrecDiff;
        wmParams->wmmat[0] = (int32_t)std::clamp(wmParams->wmmat[0] * scaleFactor,
                                                 gmTransMin * gmTransDecodeFactor,
                                                 gmTransMax * gmTransDecodeFactor);
        wmParams->wmmat[1] = (int32_t)std::clamp(wmParams->wmmat[1] * scaleFactor,
                                                 gmTransMin * gmTransDecodeFactor,
                                                 gmTransMax * gmTransDecodeFactor);
    }
}

// Reference: global_me_cost.c:17
static int countSignedPrimitiveRefsubexpfin(uint16_t n, uint16_t k, int16_t ref, int16_t v) {
    ref += n - 1;
    v += n - 1;
    const uint16_t scaledN = (n << 1) - 1;
    return countPrimitiveRefsubexpfin(scaledN, k, (uint16_t)ref, (uint16_t)v);
}

// Reference: global_me_cost.c:24
int32_t gmGetParamsCost(const WarpedMotionParams* gm, const WarpedMotionParams* refGm, int allowHp) {
    int32_t paramsCost = 0;
    int32_t transBits, transPrecDiff;
    // 1:1 port from global_me_cost.c:24-69 (the shifts are the reference's:
    // GM_ALPHA_PREC_DIFF = 1 and GM_ALPHA_PREC_BITS = 15 for the alpha terms;
    // GM_TRANS_PREC_DIFF = 10 for the non-translation translation terms;
    // GM_TRANS_ONLY_PREC_DIFF + !allow_hp = 13/14 for TRANSLATION). The
    // earlier local version shifted alpha by 10 / 9 bits and the translation
    // terms by 13 / 9; that is corrected here and pinned by
    // test_p2_14b_gm_cost.cpp. P2-14b.
    switch (gm->wmtype) {
    case Affine:
    case Rotzoom:
        paramsCost += countSignedPrimitiveRefsubexpfin(
            (uint16_t)(kGmAlphaMax + 1), (uint16_t)kSubexpfinK,
            (int16_t)((refGm->wmmat[2] >> kGmAlphaPrecDiff) - (1 << kGmAlphaPrecBits)),
            (int16_t)((gm->wmmat[2] >> kGmAlphaPrecDiff) - (1 << kGmAlphaPrecBits)));
        paramsCost += countSignedPrimitiveRefsubexpfin(
            (uint16_t)(kGmAlphaMax + 1), (uint16_t)kSubexpfinK,
            (int16_t)(refGm->wmmat[3] >> kGmAlphaPrecDiff),
            (int16_t)(gm->wmmat[3] >> kGmAlphaPrecDiff));
        if (gm->wmtype >= Affine) {
            paramsCost += countSignedPrimitiveRefsubexpfin(
                (uint16_t)(kGmAlphaMax + 1), (uint16_t)kSubexpfinK,
                (int16_t)(refGm->wmmat[4] >> kGmAlphaPrecDiff),
                (int16_t)(gm->wmmat[4] >> kGmAlphaPrecDiff));
            paramsCost += countSignedPrimitiveRefsubexpfin(
                (uint16_t)(kGmAlphaMax + 1), (uint16_t)kSubexpfinK,
                (int16_t)((refGm->wmmat[5] >> kGmAlphaPrecDiff) - (1 << kGmAlphaPrecBits)),
                (int16_t)((gm->wmmat[5] >> kGmAlphaPrecDiff) - (1 << kGmAlphaPrecBits)));
        }
        // fallthrough
    case Translation:
        transBits = (gm->wmtype == Translation) ? kGmAbsTransOnlyBits - !allowHp : kGmAbsTransBits;
        transPrecDiff = (gm->wmtype == Translation) ? kGmTransOnlyPrecDiff + !allowHp : kGmTransPrecDiff;
        paramsCost += countSignedPrimitiveRefsubexpfin((uint16_t)((1 << transBits) + 1),
                                                       (uint16_t)kSubexpfinK,
                                                       (int16_t)(refGm->wmmat[0] >> transPrecDiff),
                                                       (int16_t)(gm->wmmat[0] >> transPrecDiff));
        paramsCost += countSignedPrimitiveRefsubexpfin((uint16_t)((1 << transBits) + 1),
                                                       (uint16_t)kSubexpfinK,
                                                       (int16_t)(refGm->wmmat[1] >> transPrecDiff),
                                                       (int16_t)(gm->wmmat[1] >> transPrecDiff));
        // fallthrough
    case Identity:
        break;
    default:
        assert(0);
    }
    return (paramsCost << kProbCostShift);
}

// Reference: enc_warped_motion.c:21
static int64_t warpErrorHelper(WarpedMotionParams* wm, const uint8_t* ref, int width, int height, int stride,
                         const uint8_t* dst, int pCol, int pRow, int pWidth, int pHeight, int pStride,
                         int subsamplingX, int subsamplingY, uint8_t chessRefn, int64_t bestError) {
    int64_t gmSumerr = 0;
    int warpW, warpH;
    int errorBsizeW = std::min<int>(pWidth, 32);
    int errorBsizeH = std::min<int>(pHeight, 32);
    uint8_t tmp[32 * 32];
    inter::ConvolveParams convParams = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
    convParams.useJntCompAvg = 0;

    int iItr = 0;
    for (int i = pRow; i < pRow + pHeight; i += 32) {
        int jstart = (iItr & 1) ? pCol : pCol + 32;
        int jstep = 2;
        if (chessRefn == 0) {
            jstart = pCol;
            jstep = 1;
        }
        for (int j = jstart; j < pCol + pWidth; j += jstep * 32) {
            warpW = (std::min)(errorBsizeW, pCol + pWidth - j);
            warpH = (std::min)(errorBsizeH, pRow + pHeight - i);
            // warpPlane is assumed to be available in warped_motion.h
            warpPlane(wm, ref, width, height, stride, tmp, j, i, warpW, warpH, 32, subsamplingX, subsamplingY,
                      &convParams);

            // svt_nxm_sad_kernel is assumed to be available or ported
            // For now we do a simple SAD 1:1 port
            for (int r = 0; r < warpH; ++r) {
                for (int c = 0; c < warpW; ++c) {
                    gmSumerr += std::abs(tmp[r * 32 + c] - dst[(i + r) * pStride + (j + c)]);
                }
            }
            if (gmSumerr > bestError) {
                return gmSumerr;
            }
        }
        iItr++;
    }
    gmSumerr = chessRefn ? gmSumerr * 2 : gmSumerr;
    return gmSumerr;
}

// Reference: enc_warped_motion.c:77
int64_t warpError(WarpedMotionParams* wm, const uint8_t* ref, int width, int height, int stride, uint8_t* dst,
                  int pCol, int pRow, int pWidth, int pHeight, int pStride, int subsamplingX, int subsamplingY,
                  uint8_t chessRefn, int64_t bestError) {
    if (wm->wmtype <= Affine) {
        // getShearParams is available in warped_motion.h
        if (!getShearParams(wm)) {
            return 1;
        }
    }
    return warpErrorHelper(wm, ref, width, height, stride, dst, pCol, pRow, pWidth, pHeight, pStride, subsamplingX,
                     subsamplingY, chessRefn, bestError);
}

} // namespace l17_inter


