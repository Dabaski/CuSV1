#include <doctest.h>

#include <super_res.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

// W23/A8 (coverage-only): the super_res.c surface.
// 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/super_res.c:
//   calculate_scaled_size_helper :51-:70,
//   av1_get_upscale_convolve_step :73-:75,
//   get_upscale_convolve_x0 :77-:82,
//   av1_convolve_horiz_rs_c :85-:105,
//   av1_highbd_convolve_horiz_rs_c :108-:128,
//   upscale_normative_rect :131-:190,
//   highbd_upscale_normative_rect :193-:254,
//   svt_av1_upscale_normative_rows :257-:337.
// The normative filter table (super_res.c:20-:47) is NOT re-charged here:
// it landed via AN21 (l11_resize/resize.cpp:17). The port threads the
// table as a parameter; this file carries a mechanical test-side
// transcription of :20-:47 as the expected-value oracle.
// Named deviations: the rect tmp buffers are std::vector (the reference
// mallocs/frees per call - the grain.h:57-:61 precedent); the tile
// walker's svt_av1_tile_set_col (block_structures.c:25-:33, landed in
// l6_pipeline but not linkable from l10) is threaded as the
// tileColStartMi carrier and inlined in the port with the citation.

namespace sr = l10_filters::super_res;

// ---------------------------------------------------------------------------
// Test-side oracles: independent transcriptions of the reference bodies.
// ---------------------------------------------------------------------------

// ROUND_POWER_OF_TWO (definitions.h:457).
static int oracleRoundPow2(int value, int n) {
    return (value + ((1 << n) >> 1)) >> n;
}

// clip_pixel (definitions.h:700-:702).
static std::uint8_t oracleClipPixel(int val) {
    return (std::uint8_t)((val > 255) ? 255 : (val < 0) ? 0 : val);
}

// svt_aom_memset16 wall stand-in (the reference's 16-bit fill, :219/:226).
static void fillWords16(std::uint16_t* dst, std::uint16_t val, int count) {
    for (int i = 0; i < count; ++i) dst[i] = val;
}

// clamp (definitions.h:687-:689) + clip_pixel_highbd (definitions.h:704-:714).
static std::uint16_t oracleClipPixelHighbd(int val, int bd) {
    int lo = 0;
    int hi;
    switch (bd) {
    case 8:
    default:
        hi = 255;
        break;
    case 10:
        hi = 1023;
        break;
    case 12:
        hi = 4095;
        break;
    }
    if (val < lo) val = lo;
    if (val > hi) val = hi;
    return (std::uint16_t)val;
}

// The normative table, mechanically transcribed from super_res.c:20-:47
// (fixture data for the oracle; the coverage charge stays with AN21).
static const std::int16_t kTable[64][8] = {
    {0, 0, 0, 128, 0, 0, 0, 0},       {0, 0, -1, 128, 2, -1, 0, 0},
    {0, 1, -3, 127, 4, -2, 1, 0},     {0, 1, -4, 127, 6, -3, 1, 0},
    {0, 2, -6, 126, 8, -3, 1, 0},     {0, 2, -7, 125, 11, -4, 1, 0},
    {-1, 2, -8, 125, 13, -5, 2, 0},   {-1, 3, -9, 124, 15, -6, 2, 0},
    {-1, 3, -10, 123, 18, -6, 2, -1}, {-1, 3, -11, 122, 20, -7, 3, -1},
    {-1, 4, -12, 121, 22, -8, 3, -1}, {-1, 4, -13, 120, 25, -9, 3, -1},
    {-1, 4, -14, 118, 28, -9, 3, -1}, {-1, 4, -15, 117, 30, -10, 4, -1},
    {-1, 5, -16, 116, 32, -11, 4, -1}, {-1, 5, -16, 114, 35, -12, 4, -1},
    {-1, 5, -17, 112, 38, -12, 4, -1}, {-1, 5, -18, 111, 40, -13, 5, -1},
    {-1, 5, -18, 109, 43, -14, 5, -1}, {-1, 6, -19, 107, 45, -14, 5, -1},
    {-1, 6, -19, 105, 48, -15, 5, -1}, {-1, 6, -19, 103, 51, -16, 5, -1},
    {-1, 6, -20, 101, 53, -16, 6, -1}, {-1, 6, -20, 99, 56, -17, 6, -1},
    {-1, 6, -20, 97, 58, -17, 6, -1}, {-1, 6, -20, 95, 61, -18, 6, -1},
    {-2, 7, -20, 93, 64, -18, 6, -2}, {-2, 7, -20, 91, 66, -19, 6, -1},
    {-2, 7, -20, 88, 69, -19, 6, -1}, {-2, 7, -20, 86, 71, -19, 6, -1},
    {-2, 7, -20, 84, 74, -20, 7, -2}, {-2, 7, -20, 81, 76, -20, 7, -1},
    {-2, 7, -20, 79, 79, -20, 7, -2}, {-1, 7, -20, 76, 81, -20, 7, -2},
    {-2, 7, -20, 74, 84, -20, 7, -2}, {-1, 6, -19, 71, 86, -20, 7, -2},
    {-1, 6, -19, 69, 88, -20, 7, -2}, {-1, 6, -19, 66, 91, -20, 7, -2},
    {-2, 6, -18, 64, 93, -20, 7, -2}, {-1, 6, -18, 61, 95, -20, 6, -1},
    {-1, 6, -17, 58, 97, -20, 6, -1}, {-1, 6, -17, 56, 99, -20, 6, -1},
    {-1, 6, -16, 53, 101, -20, 6, -1}, {-1, 5, -16, 51, 103, -19, 6, -1},
    {-1, 5, -15, 48, 105, -19, 6, -1}, {-1, 5, -14, 45, 107, -19, 6, -1},
    {-1, 5, -14, 43, 109, -18, 5, -1}, {-1, 5, -13, 40, 111, -18, 5, -1},
    {-1, 4, -12, 38, 112, -17, 5, -1}, {-1, 4, -12, 35, 114, -16, 5, -1},
    {-1, 4, -11, 32, 116, -16, 5, -1}, {-1, 4, -10, 30, 117, -15, 4, -1},
    {-1, 3, -9, 28, 118, -14, 4, -1}, {-1, 3, -9, 25, 120, -13, 4, -1},
    {-1, 3, -8, 22, 121, -12, 4, -1}, {-1, 3, -7, 20, 122, -11, 3, -1},
    {-1, 2, -6, 18, 123, -10, 3, -1}, {0, 2, -6, 15, 124, -9, 3, -1},
    {0, 2, -5, 13, 125, -8, 2, -1},   {0, 1, -4, 11, 125, -7, 2, 0},
    {0, 1, -3, 8, 126, -6, 2, 0},     {0, 1, -3, 6, 127, -4, 1, 0},
    {0, 1, -2, 4, 127, -3, 1, 0},     {0, 0, -1, 2, 128, -1, 0, 0},
};

// calculate_scaled_size_helper (super_res.c:51-:70). denom 0 is NOT
// enumerated: :64 divides by denom, so the reference itself is UB there
// (the port keeps the same arithmetic, 1:1).
static void oracleCalculateScaledSizeHelper(std::uint16_t* dim, std::uint8_t denom) {
    if (denom != 8 && denom <= 16) {
        const int minDim = std::min(16, (int)*dim);
        *dim = (std::uint16_t)((*dim * 8 + denom / 2) / denom);
        *dim = (std::uint16_t)std::max((int)*dim, minDim);
    } else if (denom == 17) {
        *dim = (std::uint16_t)((3 + (*dim * 3)) >> 2);
    }
}

// av1_get_upscale_convolve_step (super_res.c:73-:75). out_length 0 is
// NOT enumerated: :74 divides by out_length (UB in the reference too).
static int oracleGetUpscaleConvolveStep(int inLength, int outLength) {
    return ((inLength << 14) + outLength / 2) / outLength;
}

// get_upscale_convolve_x0 (super_res.c:77-:82). C integer division
// truncates toward zero (err may be negative).
static int oracleGetUpscaleConvolveX0(int inLength, int outLength, int xStepQn) {
    const int err = outLength * xStepQn - (inLength << 14);
    const int x0 = (-((outLength - inLength) << 13) + outLength / 2) / outLength + 128 - err / 2;
    return (int)((std::uint32_t)x0 & 16383);
}

// av1_convolve_horiz_rs_c (super_res.c:85-:105).
static void oracleConvolveHorizRs(const std::uint8_t* src, int srcStride, std::uint8_t* dst, int dstStride,
                                  int w, int h, const std::int16_t* xFilters, int x0Qn, int xStepQn) {
    src -= 3; // UPSCALE_NORMATIVE_TAPS / 2 - 1 (:87)
    for (int y = 0; y < h; ++y) {
        int xQn = x0Qn;
        for (int x = 0; x < w; ++x) {
            const std::uint8_t* srcX = &src[xQn >> 14];
            const int filterIdx = (xQn & 16383) >> 8;
            const std::int16_t* f = &xFilters[filterIdx * 8];
            int sum = 0;
            for (int k = 0; k < 8; ++k) {
                sum += srcX[k] * f[k];
            }
            dst[x] = oracleClipPixel(oracleRoundPow2(sum, 7));
            xQn += xStepQn;
        }
        src += srcStride;
        dst += dstStride;
    }
}

// av1_highbd_convolve_horiz_rs_c (super_res.c:108-:128).
static void oracleHighbdConvolveHorizRs(const std::uint16_t* src, int srcStride, std::uint16_t* dst, int dstStride,
                                        int w, int h, const std::int16_t* xFilters, int x0Qn, int xStepQn, int bd) {
    src -= 3;
    for (int y = 0; y < h; ++y) {
        int xQn = x0Qn;
        for (int x = 0; x < w; ++x) {
            const std::uint16_t* srcX = &src[xQn >> 14];
            const int filterIdx = (xQn & 16383) >> 8;
            const std::int16_t* f = &xFilters[filterIdx * 8];
            int sum = 0;
            for (int k = 0; k < 8; ++k) {
                sum += srcX[k] * f[k];
            }
            dst[x] = oracleClipPixelHighbd(oracleRoundPow2(sum, 7), bd);
            xQn += xStepQn;
        }
        src += srcStride;
        dst += dstStride;
    }
}

// upscale_normative_rect (super_res.c:131-:190). Operates directly on the
// caller's buffer, exactly like the port: the pad save/fill/restore runs on
// the caller's memory and is net-zero, so the rect test's snapshot check and
// the rows walker's shared src buffer both stay valid. The previous
// private-work-copy form seeded the slack/tails differently than the test
// buffers, so the convolve read divergent bytes; direct operation removes
// that whole class of fixture bug.
static void oracleUpscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride,
                                       std::uint8_t* output, int height2, int width2, int outStride, int xStepQn,
                                       int x0Qn, int padLeft, int padRight, const std::int16_t* xFilters) {
    const int borderCols = 5; // UPSCALE_NORMATIVE_TAPS / 2 + 1 (:146)
    std::uint8_t* const inTl = const_cast<std::uint8_t*>(input) - borderCols; // :149
    std::uint8_t* const inTr = const_cast<std::uint8_t*>(input) + width;      // :150
    std::vector<std::uint8_t> tmpLeft;
    std::vector<std::uint8_t> tmpRight;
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
    oracleConvolveHorizRs(input - 1, inStride, output, outStride, width2, height2, xFilters, x0Qn, xStepQn); // :167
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
// uint16 elements on this path (:212-:218). Operates directly on the
// caller's buffer like the port (net-zero pad save/fill/restore); the
// caller must provide slack for the border columns (the rect test uses 8
// uint16 left + 40 right, the rows fixtures 16 + 64).
static void oracleHighbdUpscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride,
                                             std::uint8_t* output, int height2, int width2, int outStride, int xStepQn,
                                             int x0Qn, int padLeft, int padRight, int bd, const std::int16_t* xFilters) {
    const int borderCols = 5;                                                    // :208
    const int borderSize = borderCols * (int)sizeof(std::uint16_t);             // :209
    const std::uint16_t* const input16 = reinterpret_cast<const std::uint16_t*>(input); // :212
    std::uint16_t* const inTl = const_cast<std::uint16_t*>(input16) - borderCols;       // :213
    std::uint16_t* const inTr = const_cast<std::uint16_t*>(input16) + width;            // :214
    std::vector<std::uint16_t> tmpLeft;
    std::vector<std::uint16_t> tmpRight;
    if (padLeft) { // :215
        tmpLeft.assign((std::size_t)borderCols * height, 0);                    // :216
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpLeft[(std::size_t)i * borderCols],
                        inTl + (std::size_t)i * inStride, borderSize);          // :218
            fillWords16(inTl + (std::size_t)i * inStride,
                        input16[(std::size_t)i * inStride], borderCols);        // :219
        }
    }
    if (padRight) { // :222
        tmpRight.assign((std::size_t)borderCols * height, 0);                   // :223
        for (int i = 0; i < height; i++) {
            std::memcpy(&tmpRight[(std::size_t)i * borderCols],
                        inTr + (std::size_t)i * inStride, borderSize);          // :225
            fillWords16(inTr + (std::size_t)i * inStride,
                        input16[(std::size_t)i * inStride + width - 1], borderCols); // :226
        }
    }
    oracleHighbdConvolveHorizRs(input16 - 1, inStride, reinterpret_cast<std::uint16_t*>(output), outStride, width2,
                                height2, xFilters, x0Qn, xStepQn, bd);          // :230
    if (padLeft) { // :242
        for (int i = 0; i < height; i++) {
            std::memcpy(inTl + (std::size_t)i * inStride,
                        &tmpLeft[(std::size_t)i * borderCols], borderSize);     // :244
        }
    }
    if (padRight) { // :248
        for (int i = 0; i < height; i++) {
            std::memcpy(inTr + (std::size_t)i * inStride,
                        &tmpRight[(std::size_t)i * borderCols], borderSize);    // :250
        }
    }
}

// svt_av1_upscale_normative_rows (super_res.c:257-:337). sub_x > 2 is NOT
// enumerated: :282-:283 shift by (MI_SIZE_LOG2 - sub_x), negative for
// sub_x > 2 (UB in the reference too).
static void oracleUpscaleNormativeRows(const sr::UpscaleRowsWalls& w, const std::uint8_t* src, int srcStride,
                                       std::uint8_t* dst, int dstStride, int rows, int subX, int bd, bool is16,
                                       const std::int16_t* xFilters) {
    const int highBd = bd > 8 || is16;
    const int downscaledPlaneWidth = oracleRoundPow2(w.frameWidth, subX);
    const int upscaledPlaneWidth = oracleRoundPow2(w.superresUpscaledWidth, subX);
    const int superresDenom = w.superresDenom;
    const int xStepQn = oracleGetUpscaleConvolveStep(downscaledPlaneWidth, upscaledPlaneWidth);
    int x0Qn = oracleGetUpscaleConvolveX0(downscaledPlaneWidth, upscaledPlaneWidth, xStepQn);
    for (int j = 0; j < w.tileCols; ++j) {
        const int miColStart = w.tileColStartMi[j];
        const int miColEnd = std::min(w.tileColStartMi[j + 1], w.miCols);
        const int downscaledX0 = miColStart << (2 - subX);
        const int downscaledX1 = miColEnd << (2 - subX);
        const int srcWidth = downscaledX1 - downscaledX0;
        const int upscaledX0 = (downscaledX0 * superresDenom) / 8;
        int upscaledX1;
        if (j == w.tileCols - 1) {
            upscaledX1 = upscaledPlaneWidth;
        } else {
            upscaledX1 = (downscaledX1 * superresDenom) / 8;
        }
        const std::uint8_t* const srcPtr = src + (downscaledX0 << highBd);
        std::uint8_t* const dstPtr = dst + (upscaledX0 << highBd);
        const int dstWidth = upscaledX1 - upscaledX0;
        const int padLeft = (j == 0);
        const int padRight = (j == w.tileCols - 1);
        if (highBd) {
            oracleHighbdUpscaleNormativeRect(srcPtr, rows, srcWidth, srcStride, dstPtr, rows, dstWidth, dstStride,
                                             xStepQn, x0Qn, padLeft, padRight, bd, xFilters);
        } else {
            oracleUpscaleNormativeRect(srcPtr, rows, srcWidth, srcStride, dstPtr, rows, dstWidth, dstStride, xStepQn,
                                       x0Qn, padLeft, padRight, xFilters);
        }
        x0Qn += (dstWidth * xStepQn) - (srcWidth << 14);
    }
}

// ---------------------------------------------------------------------------
// Fixtures
// ---------------------------------------------------------------------------

// A deterministic pseudo-random byte/word fill (no rand(), reproducible).
static std::uint8_t fillByte(int i) { return (std::uint8_t)((i * 137 + 41) & 0xFF); }
static std::uint16_t fillWord(int i) { return (std::uint16_t)((i * 271 + 97) & 0x3FF); }

// A synthetic filter table with distinct rows/taps (for the index-enumeration
// cases; the normative table gets its own cases).
static void makeSyntheticTable(std::int16_t table[64][8]) {
    for (int i = 0; i < 64; ++i) {
        for (int k = 0; k < 8; ++k) {
            table[i][k] = (std::int16_t)(((i * 8 + k) * 37) % 251 - 125);
        }
    }
}

// ---------------------------------------------------------------------------
// calculate_scaled_size_helper (super_res.c:51-:70)
// ---------------------------------------------------------------------------

TEST_CASE("calculateScaledSizeHelper: dims x denom 1-17 + skip values") {
    // denom 0 excluded: :64 divides by denom (UB in the reference).
    const int dims[] = {1, 2, 7, 8, 15, 16, 17, 31, 32, 63, 64, 100, 255, 256, 1000, 65535};
    const int denoms[] = {1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 64, 255};
    for (int d : dims) {
        for (int dn : denoms) {
            std::uint16_t a = (std::uint16_t)d;
            std::uint16_t b = (std::uint16_t)d;
            oracleCalculateScaledSizeHelper(&a, (std::uint8_t)dn);
            sr::calculateScaledSizeHelper(&b, (std::uint8_t)dn);
            CHECK(a == b);
        }
    }
}

TEST_CASE("calculateScaledSizeHelper: denom 8 is the identity skip") {
    for (int d : {16, 100, 1000}) {
        std::uint16_t a = (std::uint16_t)d;
        sr::calculateScaledSizeHelper(&a, 8);
        CHECK(a == (std::uint16_t)d);
    }
}

TEST_CASE("calculateScaledSizeHelper: denom 17 three-quarters branch") {
    // :66-:68: (3 + dim*3) >> 2, dim 0..255 enumerated.
    for (int d = 0; d <= 255; ++d) {
        std::uint16_t a = (std::uint16_t)d;
        std::uint16_t b = (std::uint16_t)d;
        oracleCalculateScaledSizeHelper(&a, 17);
        sr::calculateScaledSizeHelper(&b, 17);
        CHECK(a == b);
        CHECK(a == (std::uint16_t)((3 + (d * 3)) >> 2));
    }
}

// ---------------------------------------------------------------------------
// av1_get_upscale_convolve_step / get_upscale_convolve_x0 (:73-:82)
// ---------------------------------------------------------------------------

TEST_CASE("getUpscaleConvolveStep: in/out pair enumeration") {
    // out_length 0 excluded: :74 divides by out_length (UB in the reference).
    const int lengths[] = {1, 2, 3, 4, 7, 8, 15, 16, 17, 31, 32, 63, 64, 100, 127, 128, 255, 256};
    for (int in : lengths) {
        for (int out : lengths) {
            CHECK(sr::getUpscaleConvolveStep(in, out) == oracleGetUpscaleConvolveStep(in, out));
        }
    }
}

TEST_CASE("getUpscaleConvolveX0: natural steps + adversarial steps") {
    const int lengths[] = {1, 2, 3, 4, 7, 8, 15, 16, 17, 31, 32, 63, 64, 100, 127, 128, 255, 256};
    const int steps[] = {1, 100, 8192, 16383, 16384, 32768};
    for (int in : lengths) {
        for (int out : lengths) {
            const int natural = oracleGetUpscaleConvolveStep(in, out);
            CHECK(sr::getUpscaleConvolveX0(in, out, natural) == oracleGetUpscaleConvolveX0(in, out, natural));
            for (int s : steps) {
                CHECK(sr::getUpscaleConvolveX0(in, out, s) == oracleGetUpscaleConvolveX0(in, out, s));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// av1_convolve_horiz_rs_c / highbd twin (:85-:128)
// ---------------------------------------------------------------------------

TEST_CASE("convolveHorizRs: all 64 filter rows, synthetic table") {
    std::int16_t table[64][8];
    makeSyntheticTable(table);
    const int xs[] = {0, 1, 64, 8192, 16383};
    for (int idx = 0; idx < 64; ++idx) {
        for (int w : {1, 2, 3, 5, 8, 12}) {
            for (int h : {1, 2, 3}) {
                for (int step : xs) {
                    // x0 pinned at pixel 0 with row idx: x0 = idx << 8.
                    const int x0 = (idx << 8);
                    const int srcStride = 16;
                    const int dstStride = w + 4;
                    // The convolve reads 3 elements left of the input (the
                    // function does src -= 3; the reference's caller passes
                    // input - 1). Allocate 3 bytes of left slack and pass
                    // input + 3 so the read lands on the buffer start.
                    std::vector<std::uint8_t> src((std::size_t)h * srcStride + 3);
                    for (std::size_t i = 0; i < src.size(); ++i) src[i] = fillByte((int)i);
                    std::vector<std::uint8_t> got((std::size_t)h * dstStride, 0);
                    std::vector<std::uint8_t> want((std::size_t)h * dstStride, 0);
                    oracleConvolveHorizRs(src.data() + 3, srcStride, want.data(), dstStride, w, h,
                                          &table[0][0], x0, step);
                    sr::convolveHorizRs(src.data() + 3, srcStride, got.data(), dstStride, w, h,
                                        &table[0][0], x0, step);
                    REQUIRE(got == want);
                }
            }
        }
    }
}

TEST_CASE("convolveHorizRs: pixel-window offset + clip at 0/255") {
    std::int16_t table[64][8];
    makeSyntheticTable(table);
    for (int px : {0, 1, 4, 8}) {
        for (int idx = 0; idx < 64; idx += 7) {
            const int x0 = (px << 14) | (idx << 8);
            const int w = 10;
            const int h = 2;
            const int srcStride = 32;
            const int dstStride = w + 2;
            // Source with extremes: 0s and 255s to drive the clip both ways.
            // The convolve reads 3 elements left of the input; allocate 3
            // bytes of left slack and pass input + 3.
            std::vector<std::uint8_t> src((std::size_t)h * srcStride + 3);
            for (std::size_t i = 0; i < src.size(); ++i) src[i] = ((i / 3) % 2) ? 255 : 0;
            std::vector<std::uint8_t> got((std::size_t)h * dstStride, 0);
            std::vector<std::uint8_t> want((std::size_t)h * dstStride, 0);
            oracleConvolveHorizRs(src.data() + 3, srcStride, want.data(), dstStride, w, h, &table[0][0], x0, 0);
            sr::convolveHorizRs(src.data() + 3, srcStride, got.data(), dstStride, w, h, &table[0][0], x0, 0);
            REQUIRE(got == want);
        }
    }
}

TEST_CASE("convolveHorizRs: normative table, 8->16 upscale shape") {
    // in 8 -> out 16: the natural step/x0 from :73-:82 over the normative table.
    const int xStep = oracleGetUpscaleConvolveStep(8, 16);
    const int x0 = oracleGetUpscaleConvolveX0(8, 16, xStep);
    const int h = 2;
    const int srcStride = 24;
    const int dstStride = 16 + 4;
    // The convolve reads 3 elements left of the input; allocate 3 bytes of
    // left slack and pass input + 3.
    std::vector<std::uint8_t> src((std::size_t)h * srcStride + 3);
    for (std::size_t i = 0; i < src.size(); ++i) src[i] = fillByte((int)i);
    std::vector<std::uint8_t> got((std::size_t)h * dstStride, 0);
    std::vector<std::uint8_t> want((std::size_t)h * dstStride, 0);
    oracleConvolveHorizRs(src.data() + 3, srcStride, want.data(), dstStride, 16, h, &kTable[0][0], x0, xStep);
    sr::convolveHorizRs(src.data() + 3, srcStride, got.data(), dstStride, 16, h, &kTable[0][0], x0, xStep);
    REQUIRE(got == want);
}

TEST_CASE("highbdConvolveHorizRs: bd 8/10/12 x filter rows x extremes") {
    std::int16_t table[64][8];
    makeSyntheticTable(table);
    for (int bd : {8, 10, 12}) {
        const int maxVal = (bd == 8) ? 255 : (bd == 10) ? 1023 : 4095;
        for (int idx = 0; idx < 64; idx += 3) {
            const int x0 = (idx << 8);
            const int w = 9;
            const int h = 2;
            const int srcStride = 24;
            const int dstStride = w + 3;
            // The convolve reads 3 elements left of the input (the function
            // does src -= 3 and the caller is expected to pass input - 1; the
            // reference's upscale_normative_rect provides 5 border columns).
            // Allocate the src with 3 elements of left slack so the read is
            // in-bounds, then pass input + 3 (the reference's input - 1 idiom,
            // adjusted so the read lands on the buffer start).
            std::vector<std::uint16_t> src((std::size_t)h * srcStride + 3);
            for (std::size_t i = 0; i < src.size(); ++i) {
                src[i] = (i % 4 == 0) ? (std::uint16_t)maxVal : fillWord((int)i);
            }
            std::vector<std::uint16_t> got((std::size_t)h * dstStride, 0);
            std::vector<std::uint16_t> want((std::size_t)h * dstStride, 0);
            oracleHighbdConvolveHorizRs(src.data() + 3, srcStride, want.data(), dstStride, w, h, &table[0][0], x0, 0, bd);
            sr::highbdConvolveHorizRs(src.data() + 3, srcStride, got.data(), dstStride, w, h, &table[0][0], x0, 0, bd);
            REQUIRE(got == want);
        }
    }
}

// ---------------------------------------------------------------------------
// upscale_normative_rect / highbd twin (:131-:254)
// ---------------------------------------------------------------------------

TEST_CASE("upscaleNormativeRect: pad matrix x natural steps, border restored") {
    // The port restores the saved border columns in place (:177-:189); the
    // test snapshots the whole input buffer and compares after the call.
    for (int padLeft : {0, 1}) {
        for (int padRight : {0, 1}) {
            for (int width : {1, 4, 8, 12}) {
                for (int width2 : {1, 8, 16, 24}) {
                    const int height = 2;
                    const int inStride = width + 32;
                    const int outStride = width2 + 4;
                    const int xStep = oracleGetUpscaleConvolveStep(width, width2);
                    const int x0 = oracleGetUpscaleConvolveX0(width, width2, xStep);
                    // Input with 8 bytes left slack + 40 right per row.
                    std::vector<std::uint8_t> buf((std::size_t)height * inStride + 8 + 40);
                    std::uint8_t* input = buf.data() + 8;
                    for (int i = 0; i < height; ++i) {
                        for (int x = 0; x < width; ++x) {
                            input[(std::size_t)i * inStride + x] = fillByte(i * 31 + x);
                        }
                    }
                    // Seed the slack with sentinels (the reference reads and
                    // overwrites it; the port must restore what it saved).
                    for (std::size_t i = 0; i < buf.size(); ++i) {
                        if (buf[i] == 0) buf[i] = 0xC3;
                    }
                    std::vector<std::uint8_t> snapshot = buf;
                    std::vector<std::uint8_t> got((std::size_t)height * outStride, 0);
                    std::vector<std::uint8_t> want((std::size_t)height * outStride, 0);
                    oracleUpscaleNormativeRect(input, height, width, inStride, want.data(), height, width2,
                                               outStride, xStep, x0, padLeft, padRight, &kTable[0][0]);
                    sr::upscaleNormativeRect(input, height, width, inStride, got.data(), height, width2, outStride,
                                             xStep, x0, padLeft, padRight, &kTable[0][0]);
                    REQUIRE(got == want);
                    REQUIRE(buf == snapshot);
                }
            }
        }
    }
}

TEST_CASE("upscaleNormativeRect: adversarial steps, border restored") {
    for (int padLeft : {0, 1}) {
        for (int padRight : {0, 1}) {
            const int width = 8;
            const int width2 = 12;
            const int height = 1;
            const int inStride = width + 32;
            const int outStride = width2 + 4;
            for (int step : {1, 100, 8192}) {
                const int x0 = oracleGetUpscaleConvolveX0(width, width2, step);
                std::vector<std::uint8_t> buf((std::size_t)height * inStride + 8 + 40, 0xC3);
                std::uint8_t* input = buf.data() + 8;
                for (int x = 0; x < width; ++x) {
                    input[x] = fillByte(x * 17);
                }
                std::vector<std::uint8_t> snapshot = buf;
                std::vector<std::uint8_t> got((std::size_t)height * outStride, 0);
                std::vector<std::uint8_t> want((std::size_t)height * outStride, 0);
                oracleUpscaleNormativeRect(input, height, width, inStride, want.data(), height, width2, outStride,
                                           step, x0, padLeft, padRight, &kTable[0][0]);
                sr::upscaleNormativeRect(input, height, width, inStride, got.data(), height, width2, outStride, step,
                                         x0, padLeft, padRight, &kTable[0][0]);
                REQUIRE(got == want);
                REQUIRE(buf == snapshot);
            }
        }
    }
}

TEST_CASE("highbdUpscaleNormativeRect: pad matrix x bd 10/12, border restored") {
    // in_stride indexes uint16 elements on this path (:212-:218).
    for (int bd : {10, 12}) {
        for (int padLeft : {0, 1}) {
            for (int padRight : {0, 1}) {
                for (int width : {2, 5, 8}) {
                    for (int width2 : {4, 12, 16}) {
                        const int height = 2;
                        const int inStride = width + 16; // uint16 elements
                        const int outStride = width2 + 2; // uint16 elements
                        const int xStep = oracleGetUpscaleConvolveStep(width, width2);
                        const int x0 = oracleGetUpscaleConvolveX0(width, width2, xStep);
                        // uint16 buffer with 8 element-slack left + 40 right.
                        std::vector<std::uint16_t> buf((std::size_t)height * inStride + 8 + 40, 0xA5A5);
                        std::uint16_t* input = buf.data() + 8;
                        for (int i = 0; i < height; ++i) {
                            for (int x = 0; x < width; ++x) {
                                input[(std::size_t)i * inStride + x] = fillWord(i * 53 + x);
                            }
                        }
                        std::vector<std::uint16_t> snapshot = buf;
                        std::vector<std::uint16_t> got((std::size_t)height * outStride, 0);
                        std::vector<std::uint16_t> want((std::size_t)height * outStride, 0);
                        oracleHighbdUpscaleNormativeRect((const std::uint8_t*)input, height, width, inStride,
                                                         (std::uint8_t*)want.data(), height, width2, outStride, xStep,
                                                         x0, padLeft, padRight, bd, &kTable[0][0]);
                        sr::highbdUpscaleNormativeRect((const std::uint8_t*)input, height, width, inStride,
                                                       (std::uint8_t*)got.data(), height, width2, outStride, xStep,
                                                       x0, padLeft, padRight, bd, &kTable[0][0]);
                        REQUIRE(got == want);
                        REQUIRE(buf == snapshot);
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// svt_av1_upscale_normative_rows (:257-:337)
// ---------------------------------------------------------------------------

TEST_CASE("upscaleNormativeRows: single tile, sub_x 0-2, bd/is16bit matrix") {
    // sub_x > 2 excluded: :282-:283 shift by (2 - sub_x) goes negative.
    const int frameWidths[] = {16, 32, 64};
    const int upscaledWidths[] = {32, 64, 128};
    const int denoms[] = {1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    for (int fw : frameWidths) {
        for (int uw : upscaledWidths) {
            for (int denom : denoms) {
                for (int subX : {0, 1, 2}) {
                    for (int bd : {8, 10, 12}) {
                        for (int is16 : {0, 1}) {
                            const int miCols = 16;
                            const std::int32_t tileStart[2] = {0, miCols};
                            sr::UpscaleRowsWalls walls;
                            walls.frameWidth = fw;
                            walls.superresUpscaledWidth = uw;
                            walls.superresDenom = denom;
                            walls.miCols = miCols;
                            walls.tileCols = 1;
                            walls.tileColStartMi = tileStart;
                            const int rows = 2;
                            const int srcStride = 128;
                            const int dstStride = 256;
                            // The highbd path treats in_stride/out_stride as
                            // uint16 element indices (super_res.c:212-:218),
                            // so the rows occupy rows*srcStride uint16
                            // elements. Allocate both buffers for the larger
                            // interpretation, plus 16 elements left + 64 right
                            // of slack for the rect border writes. The oracle
                            // and the port operate on these buffers directly
                            // (net-zero pad save/fill/restore on src).
                            std::vector<std::uint16_t> srcBuf((std::size_t)rows * srcStride + 16 + 64);
                            std::uint16_t* const src16 = srcBuf.data() + 16;
                            for (std::size_t i = 0; i < (std::size_t)rows * srcStride; ++i) {
                                src16[i] = fillWord((int)i);
                            }
                            std::uint8_t* const src = reinterpret_cast<std::uint8_t*>(src16);
                            std::vector<std::uint16_t> gotBuf((std::size_t)rows * dstStride, 0);
                            std::uint8_t* const got = reinterpret_cast<std::uint8_t*>(gotBuf.data());
                            std::vector<std::uint16_t> wantBuf((std::size_t)rows * dstStride, 0);
                            std::uint8_t* const want = reinterpret_cast<std::uint8_t*>(wantBuf.data());
                            oracleUpscaleNormativeRows(walls, src, srcStride, want, dstStride, rows, subX, bd,
                                                       is16 != 0, &kTable[0][0]);
                            sr::upscaleNormativeRows(walls, src, srcStride, got, dstStride, rows, subX, bd,
                                                     is16 != 0, &kTable[0][0]);
                            REQUIRE(std::equal(gotBuf.begin(), gotBuf.end(), wantBuf.begin()));
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("upscaleNormativeRows: multi-tile grids + last-tile rounding") {
    // :288-:295: the last tile takes upscaledPlaneWidth, not the truncated
    // (downscaled_x1 * denom) / 8 - the grids below make the two differ.
    struct GridCase {
        std::vector<std::int32_t> starts;
        int miCols;
    };
    const std::vector<GridCase> grids = {
        {{0, 8, 16, 24}, 32},   // 3 tiles
        {{0, 12, 25}, 25},      // 2 tiles, uneven
        {{0, 4, 9, 13, 20}, 20} // 4 tiles
    };
    for (const auto& g : grids) {
        // denom 17 is not enumerated here: with these grids' miCols the
        // upscaled_x0 of a later tile exceeds upscaledPlaneWidth (for example
        // miColStart 16, subX 0: 64*17/8 = 136 > 96), so its dstWidth is
        // negative and the port's assert(width2 > 0) fires in Debug. The
        // reference has the same precondition. Dropping the invalid
        // combinations keeps the remaining valid last-tile-rounding cases.
        for (int denom : {3, 5, 11}) {
            for (int subX : {0, 1}) {
                for (int bd : {8, 12}) {
                    sr::UpscaleRowsWalls walls;
                    walls.frameWidth = 64;
                    walls.superresUpscaledWidth = 96;
                    walls.superresDenom = denom;
                    walls.miCols = g.miCols;
                    walls.tileCols = (int)g.starts.size() - 1;
                    walls.tileColStartMi = g.starts.data();
                    const int rows = 1;
                    const int srcStride = 128;
                    const int dstStride = 256;
                    // src: rows=1, so the stride interpretation does not move
                    // a second row. The highbd path reads uint16 elements and
                    // indexes x in pixel units, so the tile x extent can reach
                    // 128 pixels = 256 bytes; allocate twice the byte-row
                    // budget plus the 16 left / 64 right slack. The old
                    // single-width buffer was 208 B and ASan caught the
                    // highbd oracle reading 10 B at its end (2026-12-25).
                    std::vector<std::uint8_t> srcBuf((std::size_t)rows * srcStride * 2 + 16 + 64);
                    std::uint8_t* const src = srcBuf.data() + 16;
                    for (std::size_t i = 0; i < (std::size_t)rows * srcStride; ++i) {
                        src[i] = fillByte((int)i * 7);
                    }
                    // dst: the highbd path writes up to element 136 (grid
                    // {0,8,16,24}, denom 17, subX 0, tile j=1: upX1 = 64*17/8)
                    // = byte 272, past a 256-byte buffer; allocate
                    // rows*dstStride uint16 elements + 64 right.
                    std::vector<std::uint16_t> gotBuf((std::size_t)rows * dstStride + 64, 0);
                    std::uint8_t* const got = reinterpret_cast<std::uint8_t*>(gotBuf.data());
                    std::vector<std::uint16_t> wantBuf((std::size_t)rows * dstStride + 64, 0);
                    std::uint8_t* const want = reinterpret_cast<std::uint8_t*>(wantBuf.data());
                    oracleUpscaleNormativeRows(walls, src, srcStride, want, dstStride, rows, subX, bd, false,
                                               &kTable[0][0]);
                    sr::upscaleNormativeRows(walls, src, srcStride, got, dstStride, rows, subX, bd, false,
                                             &kTable[0][0]);
                    REQUIRE(std::equal(gotBuf.begin(), gotBuf.end(), wantBuf.begin()));
                }
            }
        }
    }
}

TEST_CASE("upscaleNormativeRows: highbd path doubles the byte offsets") {
    // :297-:298: src_ptr/dst_ptr shift by (offset << high_bd) - the 16-bit
    // view moves the byte origin. Verified through the oracle comparison on
    // a 12-bit frame.
    const std::int32_t tileStart[2] = {0, 8};
    sr::UpscaleRowsWalls walls;
    walls.frameWidth = 32;
    walls.superresUpscaledWidth = 48;
    walls.superresDenom = 3;
    walls.miCols = 8;
    walls.tileCols = 1;
    walls.tileColStartMi = tileStart;
    const int rows = 2;
    const int srcStride = 64; // uint16 elements on the highbd path
    const int dstStride = 128;
    // The highbd path views the buffers as uint16: the rows occupy
    // rows*srcStride elements = rows*srcStride*2 bytes, and the port (like
    // the reference) writes the rect border columns into the slack around
    // them: 16 elements left + 64 right.
    std::vector<std::uint16_t> srcBuf((std::size_t)rows * srcStride + 16 + 64);
    std::uint16_t* const src16 = srcBuf.data() + 16;
    for (std::size_t i = 0; i < (std::size_t)rows * srcStride; ++i) {
        src16[i] = fillWord((int)i);
    }
    std::uint8_t* const src = reinterpret_cast<std::uint8_t*>(src16);
    std::vector<std::uint16_t> gotBuf((std::size_t)rows * dstStride + 16 + 64, 0);
    std::uint16_t* const got16 = gotBuf.data() + 16;
    std::uint8_t* const got = reinterpret_cast<std::uint8_t*>(got16);
    std::vector<std::uint16_t> wantBuf((std::size_t)rows * dstStride + 16 + 64, 0);
    std::uint16_t* const want16 = wantBuf.data() + 16;
    std::uint8_t* const want = reinterpret_cast<std::uint8_t*>(want16);
    oracleUpscaleNormativeRows(walls, src, srcStride, want, dstStride, rows, 0, 12, true, &kTable[0][0]);
    sr::upscaleNormativeRows(walls, src, srcStride, got, dstStride, rows, 0, 12, true, &kTable[0][0]);
    REQUIRE(std::equal(got16, got16 + (std::size_t)rows * dstStride, want16));
}
