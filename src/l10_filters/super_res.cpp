#include "super_res.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

// W23/A8 (coverage-only): 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/super_res.c.
// Every body carries its reference line citations. The normative filter
// table (super_res.c:20-:47) is NOT re-charged here: it landed via AN21
// (l11_resize/resize.cpp:17); the port threads the table as the xFilters
// parameter (named deviation).

namespace l10_filters {
namespace super_res {
namespace {

// ROUND_POWER_OF_TWO (definitions.h:457).
int roundPowerOfTwo(int value, int n) {
    return (value + (((1 << n) >> 1))) >> n;
}

// clamp (definitions.h:687-:689).
int clampI(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

// clip_pixel (definitions.h:700-:702).
std::uint8_t clipPixel(int val) {
    return (std::uint8_t)((val > 255) ? 255 : (val < 0) ? 0 : val);
}

// clip_pixel_highbd (definitions.h:704-:714).
std::uint16_t clipPixelHighbd(int val, int bd) {
    switch (bd) {
    case 8:
    default:
        return (std::uint16_t)clampI(val, 0, 255);
    case 10:
        return (std::uint16_t)clampI(val, 0, 1023);
    case 12:
        return (std::uint16_t)clampI(val, 0, 4095);
    }
}

// The svt_aom_memset16 wall stand-in (super_res.c:219/:226): a 16-bit
// fill of `count` words.
void fillWords16(std::uint16_t* dst, std::uint16_t val, int count) {
    for (int i = 0; i < count; ++i) {
        dst[i] = val;
    }
}

} // namespace

// calculate_scaled_size_helper (super_res.c:51-:70).
void calculateScaledSizeHelper(std::uint16_t* dim, std::uint8_t denom) {
    if (denom != scaleNumerator && denom <= scaleDenominatorMax) {
        // Spec Appendix A constraint (:53-:59): FrameWidth/FrameHeight >=
        // 16; the downscaled dimension clamps to at least 16, except when
        // the original dimension itself was < 16.
        const int minDim = std::min(16, (int)*dim); // AOMMIN(16, *dim) (:60)
        // Even-preserving form (:61-:63):
        // *width = (*width * SCALE_NUMERATOR + denom) / (2 * denom);
        // *width <<= 1;
        *dim = (std::uint16_t)((*dim * scaleNumerator + denom / 2) / denom); // :64
        *dim = (std::uint16_t)std::max((int)*dim, minDim);                   // :65 AOMMAX
    } else if (denom == scaleThreeQuater) {
        // The reference scaling resize defines denom 17 as 3/4 (:66-:68).
        *dim = (std::uint16_t)((3 + (*dim * 3)) >> 2);
    }
}

// av1_get_upscale_convolve_step (super_res.c:73-:75).
int getUpscaleConvolveStep(int inLength, int outLength) {
    return ((inLength << rsScaleSubpelBits) + outLength / 2) / outLength;
}

// get_upscale_convolve_x0 (super_res.c:77-:82). C integer division
// truncates toward zero (err may be negative); the port keeps the same
// arithmetic.
int getUpscaleConvolveX0(int inLength, int outLength, int xStepQn) {
    const int err = outLength * xStepQn - (inLength << rsScaleSubpelBits); // :78
    const int x0 = (-((outLength - inLength) << (rsScaleSubpelBits - 1)) + outLength / 2) / outLength +
                   rsScaleExtraOff - err / 2; // :79-:80
    return (int)((std::uint32_t)x0 & rsScaleSubpelMask);                   // :81
}

// av1_convolve_horiz_rs_c (super_res.c:85-:105).
void convolveHorizRs(const std::uint8_t* src, int srcStride, std::uint8_t* dst, int dstStride, int w, int h,
                     const std::int16_t* xFilters, int x0Qn, int xStepQn) {
    src -= upscaleNormativeTaps / 2 - 1; // :87
    for (int y = 0; y < h; ++y) {
        int xQn = x0Qn; // :89
        for (int x = 0; x < w; ++x) {
            const std::uint8_t* const srcX = &src[xQn >> rsScaleSubpelBits]; // :91
            const int filterIdx = (xQn & rsScaleSubpelMask) >> rsScaleExtraBits; // :92
            assert(filterIdx <= rsSubpelMask);                                // :93
            const std::int16_t* const xFilter = &xFilters[filterIdx * upscaleNormativeTaps]; // :94
            int sum = 0;                                                        // :95
            for (int k = 0; k < upscaleNormativeTaps; ++k) {
                sum += srcX[k] * xFilter[k]; // :97
            }
            dst[x] = clipPixel(roundPowerOfTwo(sum, filterBits)); // :99
            xQn += xStepQn;                                       // :100
        }
        src += srcStride; // :102
        dst += dstStride; // :103
    }
}

// av1_highbd_convolve_horiz_rs_c (super_res.c:108-:128).
void highbdConvolveHorizRs(const std::uint16_t* src, int srcStride, std::uint16_t* dst, int dstStride, int w, int h,
                           const std::int16_t* xFilters, int x0Qn, int xStepQn, int bd) {
    src -= upscaleNormativeTaps / 2 - 1; // :110
    for (int y = 0; y < h; ++y) {
        int xQn = x0Qn; // :112
        for (int x = 0; x < w; ++x) {
            const std::uint16_t* const srcX = &src[xQn >> rsScaleSubpelBits]; // :114
            const int filterIdx = (xQn & rsScaleSubpelMask) >> rsScaleExtraBits; // :115
            assert(filterIdx <= rsSubpelMask);                                // :116
            const std::int16_t* const xFilter = &xFilters[filterIdx * upscaleNormativeTaps]; // :117
            int sum = 0;                                                        // :118
            for (int k = 0; k < upscaleNormativeTaps; ++k) {
                sum += srcX[k] * xFilter[k]; // :120
            }
            dst[x] = clipPixelHighbd(roundPowerOfTwo(sum, filterBits), bd); // :122
            xQn += xStepQn;                                                 // :123
        }
        src += srcStride; // :125
        dst += dstStride; // :126
    }
}

// upscale_normative_rect (super_res.c:131-:190).
void upscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output,
                          int height2, int width2, int outStride, int xStepQn, int x0Qn, int padLeft, int padRight,
                          const std::int16_t* xFilters) {
    assert(width > 0);           // :134
    assert(height > 0);          // :135
    assert(width2 > 0);          // :136
    assert(height2 > 0);         // :137
    assert(height2 == height);   // :138

    // Extend the left/right pixels of the tile column if needed; save the
    // overwritten pixels into tmp_left/tmp_right (:140-:145). One extra
    // border column because input-1 is passed to the convolve.
    const int borderCols = upscaleNormativeTaps / 2 + 1; // :146
    // The reference mallocs tmp_left/tmp_right per call and frees them
    // (:153/:160/:182/:188); std::vector owns them (the grain.h:57-:61
    // RAII precedent - named deviation).
    std::vector<std::uint8_t> tmpLeft;
    std::vector<std::uint8_t> tmpRight;
    // The reference's input is `const uint8_t* const` and the border writes
    // cast it away (:149-:150); the port keeps the same cast.
    std::uint8_t* const inTl = const_cast<std::uint8_t*>(input) - borderCols; // :149
    std::uint8_t* const inTr = const_cast<std::uint8_t*>(input) + width;      // :150

    if (padLeft) { // :152
        tmpLeft.assign((std::size_t)borderCols * height, 0);                  // :153
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpLeft[(std::size_t)i * borderCols],
                        inTl + (std::size_t)i * inStride, borderCols);        // :155
            std::memset(inTl + (std::size_t)i * inStride,
                        input[(std::size_t)i * inStride], borderCols);        // :156
        }
    }
    if (padRight) { // :159
        tmpRight.assign((std::size_t)borderCols * height, 0);                 // :160
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpRight[(std::size_t)i * borderCols],
                        inTr + (std::size_t)i * inStride, borderCols);        // :162
            std::memset(inTr + (std::size_t)i * inStride,
                        input[(std::size_t)i * inStride + width - 1], borderCols); // :163
        }
    }

    convolveHorizRs(input - 1, inStride, output, outStride, width2, height2,
                    xFilters, x0Qn, xStepQn);                                 // :167-:175

    // Restore the left/right border pixels (:177).
    if (padLeft) { // :178
        for (int i = 0; i < height; i++) {
            std::memcpy(inTl + (std::size_t)i * inStride,
                        &tmpLeft[(std::size_t)i * borderCols], borderCols);  // :180
        }
    }
    if (padRight) { // :184
        for (int i = 0; i < height; i++) {
            std::memcpy(inTr + (std::size_t)i * inStride,
                        &tmpRight[(std::size_t)i * borderCols], borderCols); // :186
        }
    }
}

// highbd_upscale_normative_rect (super_res.c:193-:254). in_stride indexes
// uint16 elements on this path (:212-:218).
void highbdUpscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output,
                                int height2, int width2, int outStride, int xStepQn, int x0Qn, int padLeft,
                                int padRight, int bd, const std::int16_t* xFilters) {
    assert(width > 0);           // :196
    assert(height > 0);          // :197
    assert(width2 > 0);          // :198
    assert(height2 > 0);         // :199
    assert(height2 == height);   // :200

    const int borderCols = upscaleNormativeTaps / 2 + 1;              // :208
    const int borderSize = borderCols * (int)sizeof(std::uint16_t);   // :209
    // The reference mallocs/frees the tmp buffers per call (:216/:223/
    // :246/:252); std::vector owns them (named deviation).
    std::vector<std::uint16_t> tmpLeft;
    std::vector<std::uint16_t> tmpRight;
    // :212-:214: the uint16 view of input (the reference casts the const
    // pointer away); the port keeps the same shape.
    const std::uint16_t* const input16 = reinterpret_cast<const std::uint16_t*>(input);
    std::uint16_t* const inTl = const_cast<std::uint16_t*>(input16) - borderCols;
    std::uint16_t* const inTr = const_cast<std::uint16_t*>(input16) + width;
    if (padLeft) { // :215
        tmpLeft.assign((std::size_t)borderCols * height, 0);           // :216
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpLeft[(std::size_t)i * borderCols],
                        inTl + (std::size_t)i * inStride, borderSize); // :218
            fillWords16(inTl + (std::size_t)i * inStride,
                        input16[(std::size_t)i * inStride], borderCols); // :219
        }
    }
    if (padRight) { // :222
        tmpRight.assign((std::size_t)borderCols * height, 0);          // :223
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpRight[(std::size_t)i * borderCols],
                        inTr + (std::size_t)i * inStride, borderSize); // :225
            fillWords16(inTr + (std::size_t)i * inStride,
                        input16[(std::size_t)i * inStride + width - 1], borderCols); // :226
        }
    }

    // :230-:239: the uint16 views of input-1 and output.
    highbdConvolveHorizRs(input16 - 1, inStride, reinterpret_cast<std::uint16_t*>(output), outStride, width2, height2,
                          xFilters, x0Qn, xStepQn, bd);

    // Restore the left/right border pixels (:241).
    if (padLeft) { // :242
        for (int i = 0; i < height; i++) {
            std::memcpy(inTl + (std::size_t)i * inStride,
                        &tmpLeft[(std::size_t)i * borderCols], borderSize); // :244
        }
    }
    if (padRight) { // :248
        for (int i = 0; i < height; i++) {
            std::memcpy(inTr + (std::size_t)i * inStride,
                        &tmpRight[(std::size_t)i * borderCols], borderSize); // :250
        }
    }
}

// svt_av1_upscale_normative_rows (super_res.c:257-:337).
void upscaleNormativeRows(const UpscaleRowsWalls& walls, const std::uint8_t* src, int srcStride, std::uint8_t* dst,
                          int dstStride, int rows, int subX, int bd, bool is16bitPipeline,
                          const std::int16_t* xFilters) {
    const int highBd = bd > ebEightBit || is16bitPipeline;                          // :266
    const int downscaledPlaneWidth = roundPowerOfTwo(walls.frameWidth, subX);      // :267
    const int upscaledPlaneWidth = roundPowerOfTwo(walls.superresUpscaledWidth, subX); // :268
    const int superresDenom = walls.superresDenom;                                  // :269

    const int xStepQn = getUpscaleConvolveStep(downscaledPlaneWidth, upscaledPlaneWidth); // :272
    int x0Qn = getUpscaleConvolveX0(downscaledPlaneWidth, upscaledPlaneWidth, xStepQn);   // :273
    for (int j = 0; j < walls.tileCols; j++) {
        // svt_av1_tile_set_col (block_structures.c:25-:32) inlined - l10
        // cannot link l6 (the tileSetCol landing cited there):
        // mi_col_start = tile_col_start_mi[col]; mi_col_end =
        // AOMMIN(tile_col_start_mi[col + 1], mi_cols).
        const int miColStart = walls.tileColStartMi[j];
        const int miColEnd = std::min(walls.tileColStartMi[j + 1], walls.miCols);

        // Determine the limits of this tile column in both the source and
        // destination images (:277-:281).
        const int downscaledX0 = miColStart << (miSizeLog2 - subX); // :282
        const int downscaledX1 = miColEnd << (miSizeLog2 - subX);   // :283
        const int srcWidth = downscaledX1 - downscaledX0;           // :284

        const int upscaledX0 = (downscaledX0 * superresDenom) / scaleNumerator; // :286
        int upscaledX1;
        if (j == walls.tileCols - 1) {
            // :288-:292: the last tile takes upscaledPlaneWidth - due to
            // rounding, (downscaled_x1 * denom) / 8 may be less than
            // upscaled_plane_width, so AOMMIN cannot be used here.
            upscaledX1 = upscaledPlaneWidth;
        } else {
            upscaledX1 = (downscaledX1 * superresDenom) / scaleNumerator; // :294
        }

        const std::uint8_t* const srcPtr = src + (downscaledX0 << highBd); // :297
        std::uint8_t* const dstPtr = dst + (upscaledX0 << highBd);         // :298
        const int dstWidth = upscaledX1 - upscaledX0;                      // :299

        const int padLeft = (j == 0);                                  // :301
        const int padRight = (j == walls.tileCols - 1);                // :302

        if (highBd) { // :304
            highbdUpscaleNormativeRect(srcPtr, rows, srcWidth, srcStride, dstPtr, rows, dstWidth, dstStride, xStepQn,
                                       x0Qn, padLeft, padRight, bd, xFilters); // :305-:317
        } else {
            upscaleNormativeRect(srcPtr, rows, srcWidth, srcStride, dstPtr, rows, dstWidth, dstStride, xStepQn, x0Qn,
                                 padLeft, padRight, xFilters); // :319-:330
        }

        // Update the fractional pixel offset to prepare for the next tile
        // col (:333).
        x0Qn += (dstWidth * xStepQn) - (srcWidth << rsScaleSubpelBits); // :334
    }
}

} // namespace super_res
} // namespace l10_filters