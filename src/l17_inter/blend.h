// l17_inter - the Codec blend_a64_mask.c family. Ported 1:1 from
// third_party/SVT-AV1/Source/Lib/Codec/blend_a64_mask.c. Every ported function
// cites its reference span; parks and deviations are named at their
// declaration.
//
// The family is the blend surface the masked-compound and inter-intra chains
// consume: the two d16 kernels (lowbd/highdb) for the compound no-round path,
// the plain 8-bit and highbd blends for inter-intra, and the one-axis
// hmask/vmask kernels for the OBMC overlap blend.
#pragma once

#include <cstdint>

#include "inter_prediction.h"

namespace inter {

// svt_aom_lowbd_blend_a64_d16_mask_c, blend_a64_mask.c:34-:103. The four
// sub/sub arms are the reference's own if-chain; the d16 output is the
// higher-precision CONV_BUF staging rounded down to pixels in-kernel.
void blendA64D16MaskLowbd(std::uint8_t* dst, std::uint32_t dstStride, const ConvBufType* src0,
                          std::uint32_t src0Stride, const ConvBufType* src1, std::uint32_t src1Stride,
                          const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh,
                          const ConvolveParams* convParams);

// svt_aom_highbd_blend_a64_d16_mask_c, blend_a64_mask.c:105-:201. NAMED
// DEVIATION: dst/src are uint16 planes directly (the reference's uint8 alias +
// CONVERT_TO_SHORTPTR cast; the highbdConvolveXsr precedent).
void blendA64D16MaskHighbd(std::uint16_t* dst, std::uint32_t dstStride, const ConvBufType* src0,
                           std::uint32_t src0Stride, const ConvBufType* src1, std::uint32_t src1Stride,
                           const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh,
                           const ConvolveParams* convParams, int bd);

// svt_aom_blend_a64_mask_c, blend_a64_mask.c:207-:252.
void blendA64Mask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                  const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask,
                  std::uint32_t maskStride, int w, int h, int subw, int subh);

// svt_aom_highbd_blend_a64_mask_c, blend_a64_mask.c:254-:305. NAMED DEVIATION:
// uint16 planes directly (as blendA64D16MaskHighbd); bd is consumed only by
// the reference's assert.
void highbdBlendA64Mask(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                        std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                        const std::uint8_t* mask, std::uint32_t maskStride, int w, int h, int subw, int subh, int bd);

// svt_aom_blend_a64_vmask_c, blend_a64_mask.c:308-:326. The mask is PER ROW.
void blendA64Vmask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                   const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask, int w, int h);

// svt_aom_blend_a64_hmask_c, blend_a64_mask.c:329-:346. The mask is PER
// COLUMN.
void blendA64Hmask(std::uint8_t* dst, std::uint32_t dstStride, const std::uint8_t* src0, std::uint32_t src0Stride,
                   const std::uint8_t* src1, std::uint32_t src1Stride, const std::uint8_t* mask, int w, int h);

} // namespace inter
