// W20/A13 S6 - the convolve.c highbd twin coverage carrier. Reference:
// third_party/SVT-AV1/Source/Lib/Codec/convolve.c (:38-44, :46-52, :54-57,
// :59-61, :155-176, :178-198, :200-243). Self-contained in l14: l14 cannot
// link l10/l12/l16 (the SYM1/AMVP1 duplication precedent), so the convolve
// deps are carried here with citations. The reference's CONVERT_TO_SHORTPTR
// staging is folded to a named reinterpret (see convertToShortPtr below).
// Coverage-only (W20/A13): nothing here wires into the emission path.
#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace l14_utility {

// ---------------------------------------------------------------------------
// Carried deps (definitions.h / convolve.h / convolve.c), cited per symbol.
// ---------------------------------------------------------------------------

// definitions.h:435-439 - the subpel filter constants.
constexpr int kFilterBits = 7;                  // FILTER_BITS, definitions.h:435
constexpr int kSubpelBits = 4;                  // SUBPEL_BITS, definitions.h:436
constexpr int kSubpelMask = (1 << kSubpelBits) - 1; // SUBPEL_MASK, definitions.h:437
constexpr int kSubpelTaps = 8;                  // SUBPEL_TAPS, definitions.h:439

// definitions.h:338-339 - MAX_SB_SIZE_LOG2 / MAX_SB_SIZE.
constexpr int kMaxSbSizeLog2 = 7;
constexpr int kMaxSbSize = 1 << kMaxSbSizeLog2;

// convolve.c:26-28 - the horizontal pass needs extra rows for the 8-tap
// filter tail. The comment's formula ((128 - 1) * 32 + 15) >> 4 + 8
// evaluates to 262; the macro is the conservative 263 (comment quirk,
// pinned as the reference carries it).
constexpr int kWienerMaxExtSize = 263;

// definitions.h:451 - the per-phase 8-tap filter row.
using InterpKernel = std::int16_t[kSubpelTaps];

// definitions.h:457 - ROUND_POWER_OF_TWO.
constexpr int32_t roundPowerOfTwo(int32_t value, int n) {
    return (value + (((1 << (n)) >> 1))) >> (n);
}

// convolve.h:26 - WIENER_CLAMP_LIMIT.
constexpr int32_t wienerClampLimit(int32_t r0, int32_t bd) {
    return 1 << ((bd) + 1 + kFilterBits - r0);
}

// definitions.h:687-689 - clamp.
constexpr int32_t clamp(int32_t value, int32_t low, int32_t high) {
    return value < low ? low : (value > high ? high : value);
}

// definitions.h:704-712 - clip_pixel_highbd. The switch's default arm covers
// bd = 8 (and any bd that is not 10/12).
constexpr uint16_t clipPixelHighbd(int32_t val, int32_t bd) {
    switch (bd) {
    case 8:
    default:
        return static_cast<uint16_t>(clamp(val, 0, 255));
    case 10:
        return static_cast<uint16_t>(clamp(val, 0, 1023));
    case 12:
        return static_cast<uint16_t>(clamp(val, 0, 4095));
    }
}

// definitions.h:658-671 - ConvBufType (uint16_t) + ConvolveParams. The
// driver reads round_0/round_1 only; the full field set is carried for
// surface fidelity.
struct ConvolveParams {
    int32_t do_average;
    uint16_t* dst; // ConvBufType* (definitions.h:658)
    int32_t dst_stride;
    int32_t round_0;
    int32_t round_1;
    int32_t is_compound;
    int32_t use_jnt_comp_avg;
    int32_t fwd_offset;
    int32_t bck_offset;
    int32_t use_dist_wtd_comp_avg;
};

// definitions.h:998 - CONVERT_TO_SHORTPTR. The vendored macro's literal form
// doubles the address because the reference stages uint16 planes as halved
// byte pointers (CONVERT_TO_BYTEPTR, definitions.h:999; stored at
// pic_buffer_desc.c:607-609), so +k in byte-pointer space is k uint16
// elements. The port layers carry the real uint16 address and fold the
// staging to a reinterpret (named deviation; the l3 transform_hbd.h:13,
// l9 packunpack.h:99, l10 restoration.cpp:300 and l17 blend.h:28 precedents
// do the same). All pointer arithmetic below is in uint16 element units,
// which is the geometry the reference computes.
inline uint16_t* convertToShortPtr(void* p) {
    return reinterpret_cast<uint16_t*>(p);
}
inline const uint16_t* convertToShortPtr(const void* p) {
    return reinterpret_cast<const uint16_t*>(p);
}

// ---------------------------------------------------------------------------
// The convolve.c surface. The reference's svt_aom_/svt_av1_ prefixes are
// dropped and the names camelCased (the l14 naming convention, named
// deviation).
// ---------------------------------------------------------------------------

// convolve.c:38-44 - svt_aom_highbd_horz_scalar_product.
inline int32_t highbdHorzScalarProduct(const uint16_t* a, const int16_t* b) {
    int32_t sum = 0;
    for (int32_t k = 0; k < kSubpelTaps; ++k) {
        sum += a[k] * b[k];
    }
    return sum;
}

// convolve.c:46-52 - svt_aom_highbd_vert_scalar_product.
inline int32_t highbdVertScalarProduct(const uint16_t* a, ptrdiff_t aStride, const int16_t* b) {
    int32_t sum = 0;
    for (int32_t k = 0; k < kSubpelTaps; ++k) {
        sum += a[k * aStride] * b[k];
    }
    return sum;
}

// convolve.c:54-57 - svt_aom_get_filter_base. Assumes that the filter table
// is 256-byte aligned.
inline const InterpKernel* getFilterBase(const int16_t* filter) {
    return reinterpret_cast<const InterpKernel*>(
        reinterpret_cast<std::intptr_t>(filter) & ~static_cast<std::intptr_t>(0xFF));
}

// convolve.c:59-61 - svt_aom_get_filter_offset. The offset in InterpKernel
// units (each row is 16 bytes, so the row index equals the subpel phase).
inline int32_t getFilterOffset(const int16_t* f, const InterpKernel* base) {
    return static_cast<int32_t>(reinterpret_cast<const InterpKernel*>(f) - base);
}

// convolve.c:155-176 - svt_aom_highbd_convolve_add_src_horiz_hip. The uint8
// staging parameter aliases the uint16 plane (the fold above); the
// `src -= SUBPEL_TAPS/2 - 1` pre-shift is 3 uint16 elements.
inline void highbdConvolveAddSrcHorizHip(const uint8_t* src8, ptrdiff_t srcStride, uint16_t* dst,
                                         ptrdiff_t dstStride, const InterpKernel* xFilters,
                                         int32_t x0Q4, int32_t xStepQ4, int32_t w, int32_t h,
                                         int32_t round0Bits, int32_t bd) {
    const int32_t extraprecClampLimit = wienerClampLimit(round0Bits, bd);
    const uint16_t* src = convertToShortPtr(src8);
    src -= kSubpelTaps / 2 - 1;
    for (int32_t y = 0; y < h; ++y) {
        int32_t xQ4 = x0Q4;
        for (int32_t x = 0; x < w; ++x) {
            const uint16_t* const srcX = &src[xQ4 >> kSubpelBits];
            const int16_t* const xFilter = xFilters[xQ4 & kSubpelMask];
            const int32_t rounding =
                (static_cast<int32_t>(srcX[kSubpelTaps / 2 - 1]) << kFilterBits) +
                (1 << (bd + kFilterBits - 1));
            const int32_t sum = highbdHorzScalarProduct(srcX, xFilter) + rounding;
            dst[x] = static_cast<uint16_t>(
                clamp(roundPowerOfTwo(sum, round0Bits), 0, extraprecClampLimit - 1));
            xQ4 += xStepQ4;
        }
        src += srcStride;
        dst += dstStride;
    }
}

// convolve.c:178-198 - svt_aom_highbd_convolve_add_src_vert_hip.
inline void highbdConvolveAddSrcVertHip(const uint16_t* src, ptrdiff_t srcStride, uint8_t* dst8,
                                        ptrdiff_t dstStride, const InterpKernel* yFilters,
                                        int32_t y0Q4, int32_t yStepQ4, int32_t w, int32_t h,
                                        int32_t round1Bits, int32_t bd) {
    uint16_t* dst = convertToShortPtr(dst8);
    src -= srcStride * (kSubpelTaps / 2 - 1);
    for (int32_t x = 0; x < w; ++x) {
        int32_t yQ4 = y0Q4;
        for (int32_t y = 0; y < h; ++y) {
            const uint16_t* const srcY = &src[(yQ4 >> kSubpelBits) * srcStride];
            const int16_t* const yFilter = yFilters[yQ4 & kSubpelMask];
            const int32_t rounding =
                (static_cast<int32_t>(srcY[(kSubpelTaps / 2 - 1) * srcStride]) << kFilterBits) -
                (1 << (bd + round1Bits - 1));
            const int32_t sum = highbdVertScalarProduct(srcY, srcStride, yFilter) + rounding;
            dst[y * dstStride] = clipPixelHighbd(roundPowerOfTwo(sum, round1Bits), bd);
            yQ4 += yStepQ4;
        }
        ++src;
        ++dst;
    }
}

// convolve.c:200-243 - svt_av1_highbd_wiener_convolve_add_src_c. The
// reference stages src/dst as halved byte pointers; under the port's fold
// convention the row pre-shift `src - src_stride * (SUBPEL_TAPS/2-1)` is
// done in uint16 element space (identical geometry: +k in byte-pointer
// space is k elements, see convertToShortPtr above).
inline void highbdWienerConvolveAddSrc(const uint8_t* const src, const ptrdiff_t srcStride,
                                       uint8_t* const dst, const ptrdiff_t dstStride,
                                       const int16_t* const filterX, const int16_t* const filterY,
                                       const int32_t w, const int32_t h,
                                       const ConvolveParams* const convParams, const int32_t bd) {
    const int32_t xStepQ4 = 16;
    const int32_t yStepQ4 = 16;

    const InterpKernel* const filtersX = getFilterBase(filterX);
    const int32_t x0Q4 = getFilterOffset(filterX, filtersX);

    const InterpKernel* const filtersY = getFilterBase(filterY);
    const int32_t y0Q4 = getFilterOffset(filterY, filtersY);

    uint16_t temp[kWienerMaxExtSize * kMaxSbSize];
    const int32_t intermediateHeight = (((h - 1) * yStepQ4 + y0Q4) >> kSubpelBits) + kSubpelTaps;

    assert(w <= kMaxSbSize);
    assert(h <= kMaxSbSize);
    assert(yStepQ4 <= 32);
    assert(xStepQ4 <= 32);
    assert(bd + kFilterBits - convParams->round_0 + 2 <= 16);

    const uint16_t* const src16 = convertToShortPtr(src);
    highbdConvolveAddSrcHorizHip(
        reinterpret_cast<const uint8_t*>(src16 - srcStride * (kSubpelTaps / 2 - 1)), srcStride,
        temp, kMaxSbSize, filtersX, x0Q4, xStepQ4, w, intermediateHeight, convParams->round_0, bd);
    highbdConvolveAddSrcVertHip(temp + kMaxSbSize * (kSubpelTaps / 2 - 1), kMaxSbSize, dst,
                                dstStride, filtersY, y0Q4, yStepQ4, w, h, convParams->round_1, bd);
}

} // namespace l14_utility