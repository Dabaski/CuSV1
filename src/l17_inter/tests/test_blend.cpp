#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "blend.h"

// A3G1 - the Codec blend_a64_mask.c family (all six kernels). Every
// expectation derives from the vendored reference
// (third_party/SVT-AV1/Source/Lib/Codec/blend_a64_mask.c, "bl") with the line
// quoted. The oracles are independent test-side transcriptions of
// AOM_BLEND_A64 / AOM_BLEND_AVG (definitions.h:1247-:1254) and of the d16
// round-offset algebra (bl:39-:43/:109-:112), not re-reads of the port.

namespace {

constexpr int kAlpha = 64; // AOM_BLEND_A64_MAX_ALPHA, definitions.h:1248

// AOM_BLEND_A64, definitions.h:1250-:1251.
int blendA64(int a, int v0, int v1) {
    return (a * v0 + (kAlpha - a) * v1 + (1 << 5)) >> 6;
}

// AOM_BLEND_AVG, definitions.h:1254.
int blendAvg(int v0, int v1) {
    return (v0 + v1 + 1) >> 1;
}

// The per-pixel mask value the four sub/sub arms of the d16 kernels derive
// (bl:55/:67-:70/:82/:94 and bl:143/:158-:159/:174/:189).
int d16Mask(const std::uint8_t* mask, int maskStride, int i, int j, int subw, int subh) {
    if (subw == 0 && subh == 0)
        return mask[i * maskStride + j];
    if (subw == 1 && subh == 1)
        return (mask[(2 * i) * maskStride + (2 * j)] + mask[(2 * i + 1) * maskStride + (2 * j)] +
                mask[(2 * i) * maskStride + (2 * j + 1)] + mask[(2 * i + 1) * maskStride + (2 * j + 1)] + 2) >>
            2;
    if (subw == 1 && subh == 0)
        return blendAvg(mask[i * maskStride + (2 * j)], mask[i * maskStride + (2 * j + 1)]);
    return blendAvg(mask[(2 * i) * maskStride + j], mask[(2 * i + 1) * maskStride + j]);
}

struct Plane16 {
    std::vector<std::uint16_t> buf;
    int stride;
    int w;
    int h;
    Plane16(int w_, int h_, int stride_) : buf((size_t)stride_ * h_, 0), stride(stride_), w(w_), h(h_) {}
    void fill(std::uint16_t v) { std::fill(buf.begin(), buf.end(), v); }
    std::uint16_t& at(int r, int c) { return buf[(size_t)r * stride + c]; }
    std::uint16_t at(int r, int c) const { return buf[(size_t)r * stride + c]; }
};

struct Plane8 {
    std::vector<std::uint8_t> buf;
    int stride;
    int w;
    int h;
    Plane8(int w_, int h_, int stride_) : buf((size_t)stride_ * h_, 0), stride(stride_), w(w_), h(h_) {}
    void fill(std::uint8_t v) { std::fill(buf.begin(), buf.end(), v); }
    std::uint8_t& at(int r, int c) { return buf[(size_t)r * stride + c]; }
    std::uint8_t at(int r, int c) const { return buf[(size_t)r * stride + c]; }
};

// Deterministic pseudo-plane: value depends on position. lo/span select the
// staging band so the d16 output lands INSIDE the clip range - out-of-band
// values clip almost everywhere and make mask derivations unobservable (the
// M1 mutation-survived finding).
Plane16 patternPlane16(int w, int h, int stride, int seed, int lo, int span) {
    Plane16 p(w, h, stride);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            int v = lo + (r * 31 + c * 17 + seed * 7) % span;
            p.at(r, c) = (std::uint16_t)v;
        }
    return p;
}

Plane8 patternPlane8(int w, int h, int stride, int seed) {
    Plane8 p(w, h, stride);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) p.at(r, c) = (std::uint8_t)((r * 23 + c * 41 + seed * 11) % 256);
    return p;
}

Plane8 patternMask(int w, int h, int stride, int seed) {
    Plane8 p(w, h, stride);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) p.at(r, c) = (std::uint8_t)((r * 13 + c * 29 + seed * 5) % 65);
    return p;
}

// The single-ref sr conv params shape: round_0 = round_1 = FILTER_BITS = 7
// (convolve.h:49's non-compound arm). The compound shape (3/7) is the second
// conv shape the d16 kernels see from get_conv_params_no_round.
inter::ConvolveParams convParams(int round0, int round1) {
    inter::ConvolveParams p;
    std::memset(&p, 0, sizeof(p));
    p.round0 = round0;
    p.round1 = round1;
    return p;
}

} // namespace

// bl:34-:103 svt_aom_lowbd_blend_a64_d16_mask_c - all four sub/sub arms,
// poisoned dst so every pixel must be written. The (7,7) conv shape: staging
// band [384, 640) keeps the output inside the clip (res in [384, 639]).
TEST_CASE("lowbd d16 blend matches the round-offset oracle over all sub arms") {
    const int w = 8, h = 8;
    for (int subw = 0; subw <= 1; ++subw)
        for (int subh = 0; subh <= 1; ++subh) {
            Plane16 src0 = patternPlane16(w, h, 12, 1, 390, 240);
            Plane16 src1 = patternPlane16(w, h, 12, 2, 390, 240);
            Plane8 mask = patternMask(2 * w, 2 * h, 20, 3);
            Plane8 dst(w, h, 12);
            dst.fill(0xAA);
            inter::ConvolveParams cp = convParams(7, 7);
            inter::blendA64D16MaskLowbd(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                        src1.stride, mask.buf.data(), mask.stride, w, h, subw, subh, &cp);
            // bl:39-:43: offset_bits/round_offset/round_bits.
            const int bd = 8;
            const int offset_bits = bd + 2 * 7 - cp.round0;
            const int round_offset = (1 << (offset_bits - cp.round1)) + (1 << (offset_bits - cp.round1 - 1));
            const int round_bits = 2 * 7 - cp.round0 - cp.round1;
            for (int i = 0; i < h; ++i)
                for (int j = 0; j < w; ++j) {
                    const int m = d16Mask(mask.buf.data(), mask.stride, i, j, subw, subh);
                    int res = (m * (int)src0.at(i, j) + (kAlpha - m) * (int)src1.at(i, j)) >> 6;
                    res -= round_offset;
                    int v = (res + ((1 << round_bits) >> 1)) >> round_bits;
                    v = v < 0 ? 0 : (v > 255 ? 255 : v);
                    CHECK_EQ((int)dst.at(i, j), v);
                }
        }
}

// The compound conv shape (round_0 = 3, round_1 = 7, convolve.h:22-:23,:48-:49)
// exercises the negative branch of the clip: round_offset grows and res goes
// below zero at m = 0. Staging band [6144, 10224) for the (3,7) bd-8 algebra.
TEST_CASE("lowbd d16 blend compound conv shape clips at both ends") {
    const int w = 8, h = 8;
    for (int subw = 0; subw <= 1; ++subw)
        for (int subh = 0; subh <= 1; ++subh) {
            Plane16 src0 = patternPlane16(w, h, 12, 4, 6200, 3900);
            Plane16 src1 = patternPlane16(w, h, 12, 5, 6200, 3900);
            Plane8 mask = patternMask(2 * w, 2 * h, 20, 6);
            Plane8 dst(w, h, 12);
            dst.fill(0x55);
            inter::ConvolveParams cp = convParams(3, 7);
            inter::blendA64D16MaskLowbd(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                        src1.stride, mask.buf.data(), mask.stride, w, h, subw, subh, &cp);
            const int bd = 8;
            const int offset_bits = bd + 2 * 7 - cp.round0;
            const int round_offset = (1 << (offset_bits - cp.round1)) + (1 << (offset_bits - cp.round1 - 1));
            const int round_bits = 2 * 7 - cp.round0 - cp.round1;
            for (int i = 0; i < h; ++i)
                for (int j = 0; j < w; ++j) {
                    const int m = d16Mask(mask.buf.data(), mask.stride, i, j, subw, subh);
                    int res = (m * (int)src0.at(i, j) + (kAlpha - m) * (int)src1.at(i, j)) >> 6;
                    res -= round_offset;
                    int v = (res + ((1 << round_bits) >> 1)) >> round_bits;
                    v = v < 0 ? 0 : (v > 255 ? 255 : v);
                    CHECK_EQ((int)dst.at(i, j), v);
                }
            // The m=0 extreme: dst == src1 shifted down by round_offset,
            // clipped at 0 - a real clamp, not a formula restatement.
            Plane8 dst2(w, h, 12);
            dst2.fill(0x55);
            Plane16 s0(w, h, 12), s1(w, h, 12);
            s1.fill(700);
            s0.fill(6200);
            Plane8 m0(2 * w, 2 * h, 20);
            m0.fill(0);
            inter::blendA64D16MaskLowbd(dst2.buf.data(), dst2.stride, s0.buf.data(), s0.stride, s1.buf.data(),
                                        s1.stride, m0.buf.data(), m0.stride, w, h, subw, subh, &cp);
            for (int i = 0; i < h; ++i)
                for (int j = 0; j < w; ++j)
                    CHECK_EQ((int)dst2.at(i, j), 0); // res = 700 - round_offset < 0 -> clip 0
        }
}

// bl:105-:201 svt_aom_highbd_blend_a64_d16_mask_c - the bd-parameterized clip
// (saturation switch bl:126-:137) and the negative_to_zero floor
// (definitions.h:716-:718).
TEST_CASE("highbd d16 blend matches the bd clip oracle over all sub arms and bd") {
    const int w = 8, h = 8;
    for (int bd : {8, 10, 12}) {
        // staging band [2^(bd+4)+2^(bd+3), +sat*16): keeps the d16 output
        // inside [0, sat] so the bd clip boundary is exercised, not swallowed.
        const int lo = (1 << (bd + 4)) + (1 << (bd + 3));
        const unsigned int sat0 = bd == 8 ? 255u : (bd == 10 ? 1023u : 4095u);
        const int span = (int)(sat0 << 4);
        for (int subw = 0; subw <= 1; ++subw)
            for (int subh = 0; subh <= 1; ++subh) {
                Plane16 src0 = patternPlane16(w, h, 12, 7, lo, span);
                Plane16 src1 = patternPlane16(w, h, 12, 8, lo, span);
                Plane8 mask = patternMask(2 * w, 2 * h, 20, 9);
                Plane16 dst(w, h, 12);
                dst.fill(0xBEEF);
                inter::ConvolveParams cp = convParams(3, 7);
                inter::blendA64D16MaskHighbd(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride,
                                             src1.buf.data(), src1.stride, mask.buf.data(), mask.stride, w, h, subw,
                                             subh, &cp, bd);
                const int offset_bits = bd + 2 * 7 - cp.round0;
                const int round_offset = (1 << (offset_bits - cp.round1)) + (1 << (offset_bits - cp.round1 - 1));
                const int round_bits = 2 * 7 - cp.round0 - cp.round1;
                const unsigned int sat = bd == 8 ? 255 : (bd == 10 ? 1023 : 4095);
                for (int i = 0; i < h; ++i)
                    for (int j = 0; j < w; ++j) {
                        const int m = d16Mask(mask.buf.data(), mask.stride, i, j, subw, subh);
                        int res = (m * (int)src0.at(i, j) + (kAlpha - m) * (int)src1.at(i, j)) >> 6;
                        res -= round_offset;
                        int v = (res + ((1 << round_bits) >> 1)) >> round_bits;
                        unsigned int uv = v < 0 ? 0u : (unsigned int)v;
                        if (uv > sat) uv = sat;
                        CHECK_EQ((int)dst.at(i, j), (int)uv);
                    }
            }
    }
}

// bl:207-:252 svt_aom_blend_a64_mask_c - the AOM_BLEND_A64 oracle over all
// four arms.
TEST_CASE("blend a64 mask matches the blend oracle over all sub arms") {
    const int w = 8, h = 8;
    for (int subw = 0; subw <= 1; ++subw)
        for (int subh = 0; subh <= 1; ++subh) {
            Plane8 src0 = patternPlane8(w, h, 12, 10);
            Plane8 src1 = patternPlane8(w, h, 12, 11);
            Plane8 mask = patternMask(2 * w, 2 * h, 20, 12);
            Plane8 dst(w, h, 12);
            dst.fill(0xAA);
            inter::blendA64Mask(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                src1.stride, mask.buf.data(), mask.stride, w, h, subw, subh);
            for (int i = 0; i < h; ++i)
                for (int j = 0; j < w; ++j) {
                    const int m = d16Mask(mask.buf.data(), mask.stride, i, j, subw, subh);
                    CHECK_EQ((int)dst.at(i, j), blendA64(m, src0.at(i, j), src1.at(i, j)));
                }
        }
}

// bl:254-:305 svt_aom_highbd_blend_a64_mask_c - the uint16-plane twin of the
// 8-bit kernel; identical arithmetic, no clip.
TEST_CASE("highbd blend a64 mask matches the blend oracle over all sub arms") {
    const int w = 8, h = 8;
    for (int subw = 0; subw <= 1; ++subw)
        for (int subh = 0; subh <= 1; ++subh) {
            Plane16 src0 = patternPlane16(w, h, 12, 13, 100, 60000);
            Plane16 src1 = patternPlane16(w, h, 12, 14, 100, 60000);
            Plane8 mask = patternMask(2 * w, 2 * h, 20, 15);
            Plane16 dst(w, h, 12);
            dst.fill(0xBEEF);
            inter::highbdBlendA64Mask(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                      src1.stride, mask.buf.data(), mask.stride, w, h, subw, subh, 10);
            for (int i = 0; i < h; ++i)
                for (int j = 0; j < w; ++j) {
                    const int m = d16Mask(mask.buf.data(), mask.stride, i, j, subw, subh);
                    CHECK_EQ((int)dst.at(i, j), blendA64(m, src0.at(i, j), src1.at(i, j)));
                }
        }
}

// bl:308-:326 svt_aom_blend_a64_vmask_c - the per-row mask kernel; equal to
// the general kernel with the same mask replicated per column. The mask is a
// FLAT h-element array (the kernel reads mask[i]).
TEST_CASE("blend vmask equals the general kernel with column-replicated mask") {
    const int w = 8, h = 8;
    Plane8 src0 = patternPlane8(w, h, 12, 16);
    Plane8 src1 = patternPlane8(w, h, 12, 17);
    std::vector<std::uint8_t> vmask((size_t)h);
    for (int i = 0; i < h; ++i) vmask[(size_t)i] = (std::uint8_t)((i * 19) % 65);
    Plane8 mask(w, h, 12);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) mask.at(i, j) = vmask[(size_t)i];
    Plane8 dstA(w, h, 12), dstB(w, h, 12);
    dstA.fill(0xAA);
    dstB.fill(0xAA);
    inter::blendA64Vmask(dstA.buf.data(), dstA.stride, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride,
                         vmask.data(), w, h);
    inter::blendA64Mask(dstB.buf.data(), dstB.stride, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride,
                        mask.buf.data(), mask.stride, w, h, 0, 0);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            CHECK_EQ((int)dstA.at(i, j), (int)dstB.at(i, j));
            CHECK_EQ((int)dstA.at(i, j), blendA64(vmask[(size_t)i], src0.at(i, j), src1.at(i, j)));
        }
}

// bl:329-:346 svt_aom_blend_a64_hmask_c - the per-column mask kernel; same
// equivalence against the general kernel. The mask is a FLAT w-element array
// (the kernel reads mask[j]).
TEST_CASE("blend hmask equals the general kernel with row-replicated mask") {
    const int w = 8, h = 8;
    Plane8 src0 = patternPlane8(w, h, 12, 18);
    Plane8 src1 = patternPlane8(w, h, 12, 19);
    std::vector<std::uint8_t> hmask((size_t)w);
    for (int j = 0; j < w; ++j) hmask[(size_t)j] = (std::uint8_t)((j * 7 + 3) % 65);
    Plane8 mask(w, h, 12);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) mask.at(i, j) = hmask[(size_t)j];
    Plane8 dstA(w, h, 12), dstB(w, h, 12);
    dstA.fill(0xAA);
    dstB.fill(0xAA);
    inter::blendA64Hmask(dstA.buf.data(), dstA.stride, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride,
                         hmask.data(), w, h);
    inter::blendA64Mask(dstB.buf.data(), dstB.stride, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride,
                        mask.buf.data(), mask.stride, w, h, 0, 0);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            CHECK_EQ((int)dstA.at(i, j), (int)dstB.at(i, j));
            CHECK_EQ((int)dstA.at(i, j), blendA64(hmask[(size_t)j], src0.at(i, j), src1.at(i, j)));
        }
}
