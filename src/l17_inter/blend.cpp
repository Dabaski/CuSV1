#include "blend.h"

#include <cassert>

namespace inter {

namespace {

// round helpers, definitions.h:457-:468 (ROUND_POWER_OF_TWO). File-local (the
// SYM1 duplication precedent: l17 carries its own copy rather than reaching
// across layers).
inline std::int32_t roundPowerOfTwo(std::int64_t value, int n) {
    return (std::int32_t)((value + (((std::int64_t)1 << n) >> 1)) >> n);
}

// AOM_BLEND_AVG, definitions.h:1254.
inline int blendAvg(int v0, int v1) {
    return roundPowerOfTwo(v0 + v1, 1);
}

// AOM_BLEND_A64_MAX_ALPHA, definitions.h:1248 (already kAomBlendA64MaxAlpha in
// inter_prediction.h).
constexpr int kMaxAlpha = kAomBlendA64MaxAlpha;

// negative_to_zero, definitions.h:716-:718.
inline unsigned int negativeToZero(int value) {
    return (value < 0) ? 0u : (unsigned int)value;
}

} // namespace

// svt_aom_lowbd_blend_a64_d16_mask_c, blend_a64_mask.c:34-:103.
void blendA64D16MaskLowbd(std::uint8_t* dst, std::uint32_t dstStride, const ConvBufType* src0,
                          std::uint32_t src0Stride, const ConvBufType* src1, std::uint32_t src1Stride,
                          const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh,
                          const ConvolveParams* convParams) {
    int i, j;
    const int bd = 8;
    const int offsetBits = bd + 2 * convolve::filterBits - convParams->round0;
    const int roundOffset = (1 << (offsetBits - convParams->round1)) + (1 << (offsetBits - convParams->round1 - 1));
    const int roundBits = 2 * convolve::filterBits - convParams->round0 - convParams->round1;

    // src0/src1 are ConvBufType* (uint16_t) while dst is uint8_t* in this
    // lowbd entry; C++ rejects the comparison. The reference compares
    // addresses across its typed buffer aliases; compare as void* (Debug
    // build only: these asserts were compiled out in Release).
    assert(!(static_cast<const void*>(src0) == static_cast<void*>(dst) && src0Stride != dstStride));
    assert(!(static_cast<const void*>(src1) == static_cast<void*>(dst) && src1Stride != dstStride));

    assert(h >= 4);
    assert(w >= 4);

    if (subw == 0 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = mask[i * maskStride + j];
                res = (m * (std::int32_t)src0[i * src0Stride + j] + (kMaxAlpha - m) * (std::int32_t)src1[i * src1Stride + j]) >>
                    kAomBlendA64RoundBits;
                res -= roundOffset;
                int v = roundPowerOfTwo(res, roundBits);
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                dst[i * dstStride + j] = (std::uint8_t)v;
            }
        }
    } else if (subw == 1 && subh == 1) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = roundPowerOfTwo(mask[(2 * i) * maskStride + (2 * j)] + mask[(2 * i + 1) * maskStride + (2 * j)] +
                                                  mask[(2 * i) * maskStride + (2 * j + 1)] +
                                                  mask[(2 * i + 1) * maskStride + (2 * j + 1)],
                                              2);
                res = (m * (std::int32_t)src0[i * src0Stride + j] + (kMaxAlpha - m) * (std::int32_t)src1[i * src1Stride + j]) >>
                    kAomBlendA64RoundBits;
                res -= roundOffset;
                int v = roundPowerOfTwo(res, roundBits);
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                dst[i * dstStride + j] = (std::uint8_t)v;
            }
        }
    } else if (subw == 1 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = blendAvg(mask[i * maskStride + (2 * j)], mask[i * maskStride + (2 * j + 1)]);
                res = (m * (std::int32_t)src0[i * src0Stride + j] + (kMaxAlpha - m) * (std::int32_t)src1[i * src1Stride + j]) >>
                    kAomBlendA64RoundBits;
                res -= roundOffset;
                int v = roundPowerOfTwo(res, roundBits);
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                dst[i * dstStride + j] = (std::uint8_t)v;
            }
        }
    } else {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = blendAvg(mask[(2 * i) * maskStride + j], mask[(2 * i + 1) * maskStride + j]);
                res = (std::int32_t)(m * (std::int32_t)src0[i * src0Stride + j] +
                                     (kMaxAlpha - m) * (std::int32_t)src1[i * src1Stride + j]) >>
                    kAomBlendA64RoundBits;
                res -= roundOffset;
                int v = roundPowerOfTwo(res, roundBits);
                v = v < 0 ? 0 : (v > 255 ? 255 : v);
                dst[i * dstStride + j] = (std::uint8_t)v;
            }
        }
    }
}

// svt_aom_highbd_blend_a64_d16_mask_c, blend_a64_mask.c:105-:201.
void blendA64D16MaskHighbd(std::uint16_t* dst, std::uint32_t dstStride, const ConvBufType* src0,
                           std::uint32_t src0Stride, const ConvBufType* src1, std::uint32_t src1Stride,
                           const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh,
                           const ConvolveParams* convParams, int bd) {
    const int offsetBits = bd + 2 * convolve::filterBits - convParams->round0;
    const int roundOffset = (1 << (offsetBits - convParams->round1)) + (1 << (offsetBits - convParams->round1 - 1));
    const int roundBits = 2 * convolve::filterBits - convParams->round0 - convParams->round1;

    assert(!(src0 == dst && src0Stride != dstStride));
    assert(!(src1 == dst && src1Stride != dstStride));

    assert(h >= 1);
    assert(w >= 1);

    // excerpt from clip_pixel_highbd()
    // set saturation_value to (1 << bd) - 1
    unsigned int saturationValue;
    switch (bd) {
    case 8:
    default:
        saturationValue = 255;
        break;
    case 10:
        saturationValue = 1023;
        break;
    case 12:
        saturationValue = 4095;
        break;
    }

    if (subw == 0 && subh == 0) {
        for (int i = 0; i < h; ++i) {
            for (int j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = mask[j];
                res = (m * src0[j] + (kMaxAlpha - m) * src1[j]) >> kAomBlendA64RoundBits;
                res -= roundOffset;
                unsigned int v = negativeToZero(roundPowerOfTwo(res, roundBits));
                dst[j] = (std::uint16_t)(v < saturationValue ? v : saturationValue);
            }
            mask += maskStride;
            src0 += src0Stride;
            src1 += src1Stride;
            dst += dstStride;
        }
    } else if (subw == 1 && subh == 1) {
        for (int i = 0; i < h; ++i) {
            for (int j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = roundPowerOfTwo(mask[2 * j] + mask[maskStride + 2 * j] + mask[2 * j + 1] +
                                                  mask[maskStride + 2 * j + 1],
                                              2);
                res = (m * src0[j] + (kMaxAlpha - m) * src1[j]) >> kAomBlendA64RoundBits;
                res -= roundOffset;
                unsigned int v = negativeToZero(roundPowerOfTwo(res, roundBits));
                dst[j] = (std::uint16_t)(v < saturationValue ? v : saturationValue);
            }
            mask += 2 * maskStride;
            src0 += src0Stride;
            src1 += src1Stride;
            dst += dstStride;
        }
    } else if (subw == 1 && subh == 0) {
        for (int i = 0; i < h; ++i) {
            for (int j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = blendAvg(mask[2 * j], mask[2 * j + 1]);
                res = (m * src0[j] + (kMaxAlpha - m) * src1[j]) >> kAomBlendA64RoundBits;
                res -= roundOffset;
                unsigned int v = negativeToZero(roundPowerOfTwo(res, roundBits));
                dst[j] = (std::uint16_t)(v < saturationValue ? v : saturationValue);
            }
            mask += maskStride;
            src0 += src0Stride;
            src1 += src1Stride;
            dst += dstStride;
        }
    } else {
        for (int i = 0; i < h; ++i) {
            for (int j = 0; j < w; ++j) {
                std::int32_t res;
                const int m = blendAvg(mask[j], mask[maskStride + j]);
                res = (m * src0[j] + (kMaxAlpha - m) * src1[j]) >> kAomBlendA64RoundBits;
                res -= roundOffset;
                unsigned int v = negativeToZero(roundPowerOfTwo(res, roundBits));
                dst[j] = (std::uint16_t)(v < saturationValue ? v : saturationValue);
            }
            mask += 2 * maskStride;
            src0 += src0Stride;
            src1 += src1Stride;
            dst += dstStride;
        }
    }
}

// svt_aom_blend_a64_mask_c, blend_a64_mask.c:207-:252.
void blendA64Mask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                  const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask,
                  std::uint32_t maskStride, int w, int h, int subw, int subh) {
    int i, j;

    assert(!(src0 == dst && src0Stride != dstStride));
    assert(!(src1 == dst && src1Stride != dstStride));

    assert(h >= 1);
    assert(w >= 1);

    if (subw == 0 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = mask[i * maskStride + j];
                dst[i * dstStride + j] =
                    (std::uint8_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                  kAomBlendA64RoundBits);
            }
        }
    } else if (subw == 1 && subh == 1) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = roundPowerOfTwo(mask[(2 * i) * maskStride + (2 * j)] + mask[(2 * i + 1) * maskStride + (2 * j)] +
                                                  mask[(2 * i) * maskStride + (2 * j + 1)] +
                                                  mask[(2 * i + 1) * maskStride + (2 * j + 1)],
                                              2);
                dst[i * dstStride + j] =
                    (std::uint8_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                  kAomBlendA64RoundBits);
            }
        }
    } else if (subw == 1 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = blendAvg(mask[i * maskStride + (2 * j)], mask[i * maskStride + (2 * j + 1)]);
                dst[i * dstStride + j] =
                    (std::uint8_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                  kAomBlendA64RoundBits);
            }
        }
    } else {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = blendAvg(mask[(2 * i) * maskStride + j], mask[(2 * i + 1) * maskStride + j]);
                dst[i * dstStride + j] =
                    (std::uint8_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                  kAomBlendA64RoundBits);
            }
        }
    }
}

// svt_aom_highbd_blend_a64_mask_c, blend_a64_mask.c:254-:305.
void highbdBlendA64Mask(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                        std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                        const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh, int bd) {
    int i, j;
    (void)bd;

    assert(!(src0 == dst && src0Stride != dstStride));
    assert(!(src1 == dst && src1Stride != dstStride));

    assert(h >= 1);
    assert(w >= 1);

    assert(bd == 8 || bd == 10 || bd == 12);

    if (subw == 0 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = mask[i * maskStride + j];
                dst[i * dstStride + j] =
                    (std::uint16_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                   kAomBlendA64RoundBits);
            }
        }
    } else if (subw == 1 && subh == 1) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = roundPowerOfTwo(mask[(2 * i) * maskStride + (2 * j)] + mask[(2 * i + 1) * maskStride + (2 * j)] +
                                                  mask[(2 * i) * maskStride + (2 * j + 1)] +
                                                  mask[(2 * i + 1) * maskStride + (2 * j + 1)],
                                              2);
                dst[i * dstStride + j] =
                    (std::uint16_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                   kAomBlendA64RoundBits);
            }
        }
    } else if (subw == 1 && subh == 0) {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = blendAvg(mask[i * maskStride + (2 * j)], mask[i * maskStride + (2 * j + 1)]);
                dst[i * dstStride + j] =
                    (std::uint16_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                   kAomBlendA64RoundBits);
            }
        }
    } else {
        for (i = 0; i < h; ++i) {
            for (j = 0; j < w; ++j) {
                const int m = blendAvg(mask[(2 * i) * maskStride + j], mask[(2 * i + 1) * maskStride + j]);
                dst[i * dstStride + j] =
                    (std::uint16_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                                   kAomBlendA64RoundBits);
            }
        }
    }
}

/*Vertical mask related blend functions*/
// svt_aom_blend_a64_vmask_c, blend_a64_mask.c:308-:326.
void blendA64Vmask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                   const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask, int w, int h) {
    int i, j;

    assert(!(src0 == dst && src0Stride != dstStride));
    assert(!(src1 == dst && src1Stride != dstStride));

    assert(h >= 1);
    assert(w >= 1);

    for (i = 0; i < h; ++i) {
        const int m = mask[i];
        for (j = 0; j < w; ++j) {
            dst[i * dstStride + j] =
                (std::uint8_t)roundPowerOfTwo(m * src0[i * src0Stride + j] + (kMaxAlpha - m) * src1[i * src1Stride + j],
                                              kAomBlendA64RoundBits);
        }
    }
}

/*Horizontal mask related blend functions*/
// svt_aom_blend_a64_hmask_c, blend_a64_mask.c:329-:346.
void blendA64Hmask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                   const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask, int w, int h) {
    int i, j;

    assert(!(src0 == dst && src0Stride != dstStride));
    assert(!(src1 == dst && src1Stride != dstStride));

    assert(h >= 1);
    assert(w >= 1);

    for (i = 0; i < h; ++i) {
        for (j = 0; j < w; ++j) {
            dst[i * dstStride + j] =
                (std::uint8_t)roundPowerOfTwo(mask[j] * src0[i * src0Stride + j] + (kMaxAlpha - mask[j]) * src1[i * src1Stride + j],
                                              kAomBlendA64RoundBits);
        }
    }
}

} // namespace inter
