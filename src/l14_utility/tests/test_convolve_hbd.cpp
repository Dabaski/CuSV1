// W20/A13 S6 - the convolve.c highbd twin coverage carrier tests. Reference:
// third_party/SVT-AV1/Source/Lib/Codec/convolve.c (:38-44, :46-52, :54-57,
// :59-61, :155-176, :178-198, :200-243) plus the carried deps cited per
// symbol. The carrier is self-contained in l14 (l14 cannot link l10/l12/l16
// - the SYM1/AMVP1 duplication precedent). Coverage-only (W20/A13).
#include <convolve_hbd.h>

#include <cstddef>
#include <cstdint>
#include <doctest.h>
#include <string>
#include <vector>

using namespace l14_utility;

// ---------------------------------------------------------------------------
// Independent oracle: a second transcription of convolve.c:155-243 with the
// reference macros expanded to literals (8/4/15/7/128/16/263). The carrier
// is the first transcription; this is the test-side oracle.
// ---------------------------------------------------------------------------
namespace conv_oracle {

static const int16_t* oracleGetFilterBase(const int16_t* filter) {
    return reinterpret_cast<const int16_t*>(
        reinterpret_cast<std::intptr_t>(filter) & ~static_cast<std::intptr_t>(0xFF));
}

static int oracleGetFilterOffset(const int16_t* f, const int16_t* base) {
    return static_cast<int>((reinterpret_cast<std::intptr_t>(f) -
                             reinterpret_cast<std::intptr_t>(base)) / 16);
}

// convolve.c:38-44 twin.
static int32_t oracleHorzScalar(const uint16_t* a, const int16_t* b) {
    int32_t sum = 0;
    for (int32_t k = 0; k < 8; ++k) {
        sum += a[k] * b[k];
    }
    return sum;
}

// convolve.c:46-52 twin.
static int32_t oracleVertScalar(const uint16_t* a, std::ptrdiff_t aStride, const int16_t* b) {
    int32_t sum = 0;
    for (int32_t k = 0; k < 8; ++k) {
        sum += a[k * aStride] * b[k];
    }
    return sum;
}

// convolve.c:155-176 twin (takes the folded uint16 plane directly).
static void oracleHoriz(const uint16_t* src, std::ptrdiff_t srcStride, uint16_t* dst,
                        std::ptrdiff_t dstStride, const int16_t* xFiltersBase, int x0, int xStep,
                        int w, int h, int r0, int bd) {
    const int limit = 1 << (bd + 1 + 7 - r0);
    const uint16_t* s = src - 3;
    for (int y = 0; y < h; ++y) {
        int xq = x0;
        for (int x = 0; x < w; ++x) {
            const uint16_t* sx = &s[xq >> 4];
            const int16_t* f = xFiltersBase + (xq & 15) * 8;
            int32_t rounding = (static_cast<int32_t>(sx[3]) << 7) + (1 << (bd + 7 - 1));
            int32_t sum = oracleHorzScalar(sx, f);
            sum += rounding;
            int32_t v = (sum + ((1 << r0) >> 1)) >> r0;
            dst[x] = static_cast<uint16_t>(v < 0 ? 0 : (v > limit - 1 ? limit - 1 : v));
            xq += xStep;
        }
        s += srcStride;
        dst += dstStride;
    }
}

// convolve.c:178-198 twin.
static void oracleVert(const uint16_t* src, std::ptrdiff_t srcStride, uint16_t* dst,
                       std::ptrdiff_t dstStride, const int16_t* yFiltersBase, int y0, int yStep,
                       int w, int h, int r1, int bd) {
    const int maxv = (bd == 10) ? 1023 : ((bd == 12) ? 4095 : 255);
    const uint16_t* s = src - srcStride * 3;
    for (int x = 0; x < w; ++x) {
        int yq = y0;
        for (int y = 0; y < h; ++y) {
            const uint16_t* sy = &s[(yq >> 4) * srcStride];
            const int16_t* f = yFiltersBase + (yq & 15) * 8;
            int32_t rounding = (static_cast<int32_t>(sy[3 * srcStride]) << 7) - (1 << (bd + r1 - 1));
            int32_t sum = oracleVertScalar(sy, srcStride, f);
            sum += rounding;
            int32_t v = (sum + ((1 << r1) >> 1)) >> r1;
            dst[y * dstStride] = static_cast<uint16_t>(v < 0 ? 0 : (v > maxv ? maxv : v));
            yq += yStep;
        }
        ++s;
        ++dst;
    }
}

// convolve.c:200-243 twin.
static void oracleDriver(const uint16_t* src, std::ptrdiff_t srcStride, uint16_t* dst,
                         std::ptrdiff_t dstStride, const int16_t* filterX, const int16_t* filterY,
                         int w, int h, int r0, int r1, int bd) {
    const int xStep = 16;
    const int yStep = 16;
    const int16_t* baseX = oracleGetFilterBase(filterX);
    int x0 = oracleGetFilterOffset(filterX, baseX);
    const int16_t* baseY = oracleGetFilterBase(filterY);
    int y0 = oracleGetFilterOffset(filterY, baseY);

    uint16_t temp[263 * 128];
    int intermediateHeight = (((h - 1) * 16 + y0) >> 4) + 8;

    oracleHoriz(src - srcStride * 3, srcStride, temp, 128, baseX, x0, xStep, w, intermediateHeight, r0, bd);
    oracleVert(temp + 128 * 3, 128, dst, dstStride, baseY, y0, yStep, w, h, r1, bd);
}

} // namespace conv_oracle

// ---------------------------------------------------------------------------
// Constant carrier (definitions.h / convolve.c / convolve.h).
// ---------------------------------------------------------------------------

TEST_CASE("S6 convolve constants match the reference") {
    CHECK(kSubpelTaps == 8);    // definitions.h:439 SUBPEL_TAPS
    CHECK(kSubpelBits == 4);    // definitions.h:436 SUBPEL_BITS
    CHECK(kSubpelMask == 15);   // definitions.h:437 SUBPEL_MASK
    CHECK(kFilterBits == 7);    // definitions.h:435 FILTER_BITS
    CHECK(kMaxSbSizeLog2 == 7); // definitions.h:338 MAX_SB_SIZE_LOG2
    CHECK(kMaxSbSize == 128);   // definitions.h:339 MAX_SB_SIZE
    CHECK(kWienerMaxExtSize == 263); // convolve.c:28
    // convolve.c:26-27 comment quirk, pinned as the reference carries it:
    // the stated formula ((128 - 1) * 32 + 15) >> 4 + 8 evaluates to 262,
    // one below the macro's conservative 263.
    CHECK(((((kMaxSbSize - 1) * 32 + 15) >> 4) + kSubpelTaps) == 262);
    CHECK(kWienerMaxExtSize >= ((((kMaxSbSize - 1) * 32 + 15) >> 4) + kSubpelTaps));
    CHECK(sizeof(InterpKernel) == 2 * kSubpelTaps); // definitions.h:451
}

// ---------------------------------------------------------------------------
// Scalar-product twins (convolve.c:38-44, :46-52), hand-computed sums.
// ---------------------------------------------------------------------------

TEST_CASE("S6 highbdHorzScalarProduct hand-computed sums") {
    const uint16_t a1[8] = {100, 200, 300, 400, 500, 600, 700, 800};
    const int16_t b1[8] = {1, 0, -1, 2, 0, 0, 1, -1};
    // 100 + 0 - 300 + 800 + 0 + 0 + 700 - 800 = 500.
    CHECK(highbdHorzScalarProduct(a1, b1) == 500);

    const int16_t bZero[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(highbdHorzScalarProduct(a1, bZero) == 0);

    const uint16_t aMax[8] = {4095, 4095, 4095, 4095, 4095, 4095, 4095, 4095};
    const int16_t bMax[8] = {512, 0, 0, 0, 0, 0, 0, 0};
    CHECK(highbdHorzScalarProduct(aMax, bMax) == 2096640);

    const int16_t bNeg[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    const uint16_t aSeq[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(highbdHorzScalarProduct(aSeq, bNeg) == -36);
}

TEST_CASE("S6 highbdVertScalarProduct stride enumeration") {
    // Nonzero values only at the exact stride positions: a stride bug that
    // ignores aStride reads zeros and cannot produce these sums.
    const int16_t bOnes[8] = {1, 1, 1, 1, 1, 1, 1, 1};
    const int16_t bAlt[8] = {1, -1, 1, -1, 1, -1, 1, -1};
    for (std::ptrdiff_t stride : {1, 3, 17}) {
        std::vector<uint16_t> a(7 * stride + 8, 0);
        for (int k = 0; k < 8; ++k) {
            a[static_cast<size_t>(k * stride)] = static_cast<uint16_t>(100 * (k + 1));
        }
        // 100 * (1 + 2 + ... + 8) = 3600.
        CHECK(highbdVertScalarProduct(a.data(), stride, bOnes) == 3600);

        std::vector<uint16_t> b(7 * stride + 8, 0);
        for (int k = 0; k < 8; ++k) {
            b[static_cast<size_t>(k * stride)] = static_cast<uint16_t>(10 * (k + 1));
        }
        // 10 - 20 + 30 - 40 + 50 - 60 + 70 - 80 = -40 (four pairs of -10).
        CHECK(highbdVertScalarProduct(b.data(), stride, bAlt) == -40);
    }
}

// ---------------------------------------------------------------------------
// Carried definitions.h helpers (clamp :687-689, ROUND_POWER_OF_TWO :457,
// clip_pixel_highbd :704-712, WIENER_CLAMP_LIMIT convolve.h:26).
// ---------------------------------------------------------------------------

TEST_CASE("S6 clamp enumeration") {
    CHECK(clamp(5, 0, 10) == 5);
    CHECK(clamp(-1, 0, 10) == 0);
    CHECK(clamp(11, 0, 10) == 10);
    CHECK(clamp(0, 0, 10) == 0);
    CHECK(clamp(10, 0, 10) == 10);
}

TEST_CASE("S6 roundPowerOfTwo enumeration") {
    CHECK(roundPowerOfTwo(300, 2) == 75);   // (300 + 1) >> 2
    CHECK(roundPowerOfTwo(1, 2) == 0);      // 2 >> 2
    CHECK(roundPowerOfTwo(3, 2) == 1);      // 4 >> 2
    CHECK(roundPowerOfTwo(-300, 2) == -75); // -299 >> 2 (arithmetic shift)
    CHECK(roundPowerOfTwo(5, 0) == 5);      // n = 0
    CHECK(roundPowerOfTwo(1000, 7) == 8);   // 1064 >> 7
    CHECK(roundPowerOfTwo(-1, 7) == 0);     // 63 >> 7
    CHECK(roundPowerOfTwo(0, 1) == 0);      // 1 >> 1
    CHECK(roundPowerOfTwo(-1, 1) == 0);     // 0 >> 1
}

TEST_CASE("S6 clipPixelHighbd full bd domain") {
    // definitions.h:704-712: case 8 / default -> 255, case 10 -> 1023,
    // case 12 -> 4095. bd = 9 exercises the default arm.
    struct Row { int bd; int maxv; };
    const Row rows[] = {{8, 255}, {9, 255}, {10, 1023}, {12, 4095}};
    for (const Row& r : rows) {
        CHECK(clipPixelHighbd(-1, r.bd) == 0);
        CHECK(clipPixelHighbd(0, r.bd) == 0);
        CHECK(clipPixelHighbd(r.maxv / 2, r.bd) == r.maxv / 2);
        CHECK(clipPixelHighbd(r.maxv, r.bd) == r.maxv);
        CHECK(clipPixelHighbd(r.maxv + 1, r.bd) == r.maxv);
        CHECK(clipPixelHighbd(r.maxv + 100, r.bd) == r.maxv);
    }
}

TEST_CASE("S6 wienerClampLimit formula and driver assert domain") {
    // convolve.h:26: (1 << (bd + 1 + FILTER_BITS - r0)).
    CHECK(wienerClampLimit(6, 8) == 1024);
    CHECK(wienerClampLimit(7, 8) == 512);
    CHECK(wienerClampLimit(6, 10) == 4096);
    CHECK(wienerClampLimit(7, 10) == 2048);
    CHECK(wienerClampLimit(6, 12) == 16384);
    CHECK(wienerClampLimit(7, 12) == 8192);
    // convolve.c:219 assert domain: bd + FILTER_BITS - round_0 + 2 <= 16.
    for (int bd : {8, 10, 12}) {
        for (int r0 : {5, 6, 7}) {
            CHECK(bd + kFilterBits - r0 + 2 <= 16);
        }
    }
}

// ---------------------------------------------------------------------------
// Filter-table geometry (convolve.c:54-57, :59-61). The reference assumes a
// 256-byte-aligned filter table; the 16 phase rows of 8 int16 fill one block.
// ---------------------------------------------------------------------------

TEST_CASE("S6 getFilterBase/getFilterOffset phase enumeration") {
    alignas(256) int16_t block[16 * 8];
    for (int p = 0; p < 16; ++p) {
        const int16_t* f = &block[p * 8];
        const InterpKernel* base = getFilterBase(f);
        CHECK(reinterpret_cast<const int16_t*>(base) == block);
        CHECK(getFilterOffset(f, base) == p);
    }
}

TEST_CASE("S6 ConvolveParams carrier fields") {
    ConvolveParams cp{};
    uint16_t buf[4] = {1, 2, 3, 4};
    cp.do_average = 1;
    cp.dst = buf;
    cp.dst_stride = 16;
    cp.round_0 = 6;
    cp.round_1 = 5;
    cp.is_compound = 1;
    cp.use_jnt_comp_avg = 0;
    cp.fwd_offset = 7;
    cp.bck_offset = -7;
    cp.use_dist_wtd_comp_avg = 1;
    CHECK(cp.do_average == 1);
    CHECK(cp.dst == buf);
    CHECK(cp.dst_stride == 16);
    CHECK(cp.round_0 == 6);
    CHECK(cp.round_1 == 5);
    CHECK(cp.is_compound == 1);
    CHECK(cp.use_jnt_comp_avg == 0);
    CHECK(cp.fwd_offset == 7);
    CHECK(cp.bck_offset == -7);
    CHECK(cp.use_dist_wtd_comp_avg == 1);
}

// ---------------------------------------------------------------------------
// The two _hip helpers, hand-computed fixtures.
// ---------------------------------------------------------------------------

TEST_CASE("S6 highbdConvolveAddSrcHorizHip hand-computed") {
    // bd = 8, round0 = 6: extraprec clamp limit = 1 << 10 = 1024, so the
    // output clamp is [0, 1023].
    std::vector<uint16_t> row(32, 0);
    alignas(16) int16_t filters[16][8] = {};
    // Phase 0 filter, row origin at column 8; the helper pre-shifts 3
    // elements left, so the taps read columns 5..12.
    const int16_t f0[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (int t = 0; t < 8; ++t) {
        filters[0][t] = f0[t];
    }
    const int16_t (*xFilters)[8] = filters; // pointer-to-array, as the reference's const InterpKernel*.

    // Case A: sum = 2040, rounding = (40 << 7) + (1 << 14) = 21504,
    // total = 23544, RPT(., 6) = 368, clamp -> 368.
    const uint16_t rowA[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    for (int t = 0; t < 8; ++t) {
        row[5 + t] = rowA[t];
    }
    uint16_t dstA[4] = {0, 0, 0, 0};
    highbdConvolveAddSrcHorizHip(reinterpret_cast<const uint8_t*>(row.data() + 8), 32, dstA, 4,
                                 xFilters, 0, 16, 1, 1, 6, 8);
    CHECK(dstA[0] == 368);

    // Case B: clamp at the extraprec limit. sum = 25500, rounding =
    // (255 << 7) + 16384 = 49024, total = 74524, RPT(., 6) = 1164,
    // clamp(1164, 0, 1023) = 1023.
    std::vector<uint16_t> rowB(32, 255);
    const int16_t fB[8] = {100, 0, 0, 0, 0, 0, 0, 0};
    for (int t = 0; t < 8; ++t) {
        filters[0][t] = fB[t];
    }
    uint16_t dstB[4] = {0, 0, 0, 0};
    highbdConvolveAddSrcHorizHip(reinterpret_cast<const uint8_t*>(rowB.data() + 8), 32, dstB, 4,
                                 xFilters, 0, 16, 1, 1, 6, 8);
    CHECK(dstB[0] == 1023);

    // Case C: x_step_q4 = 32 (every other pixel). x = 0 as case A; x = 1
    // reads columns 7..14 = {30, 40, 50, 60, 70, 80, 0, 0}: sum = 1330,
    // rounding = (60 << 7) + 16384 = 24064, total = 25394, RPT(., 6) = 397.
    for (int t = 0; t < 8; ++t) {
        filters[0][t] = f0[t];
    }
    std::vector<uint16_t> rowC(32, 0);
    for (int t = 0; t < 8; ++t) {
        rowC[5 + t] = rowA[t];
    }
    uint16_t dstC[4] = {0, 0, 0, 0};
    highbdConvolveAddSrcHorizHip(reinterpret_cast<const uint8_t*>(rowC.data() + 8), 32, dstC, 4,
                                 xFilters, 0, 32, 2, 1, 6, 8);
    CHECK(dstC[0] == 368);
    CHECK(dstC[1] == 397);
}

TEST_CASE("S6 highbdConvolveAddSrcVertHip hand-computed") {
    // bd = 10, round1 = 6: clip domain [0, 1023]. Single-column plane,
    // stride 4, origin row 3; the helper pre-shifts 3 rows up and the taps
    // read rows 0..7.
    std::ptrdiff_t stride = 4;
    auto run = [&](const uint16_t* rows8, const int16_t* fRow, int y0, int expected) {
        std::vector<uint16_t> plane(16 * 4, 0);
        for (int r = 0; r < 8; ++r) {
            plane[static_cast<size_t>(r * 4)] = rows8[r];
        }
        alignas(16) int16_t filters[16][8] = {};
        for (int t = 0; t < 8; ++t) {
            filters[y0][t] = fRow[t];
        }
        uint16_t dst[4] = {0, 0, 0, 0};
        highbdConvolveAddSrcVertHip(plane.data() + 3 * 4, stride, reinterpret_cast<uint8_t*>(dst), 4,
                                    filters, y0, 16, 1, 1, 6, 10);
        CHECK(dst[0] == expected);
    };

    // Case A: sum = 8000, rounding = (1000 << 7) - (1 << 15) = 95232,
    // total = 103232, RPT(., 6) = 1613, clip(1613, 0, 1023) = 1023.
    const uint16_t rowsA[8] = {1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000};
    const int16_t fOnes[8] = {1, 1, 1, 1, 1, 1, 1, 1};
    run(rowsA, fOnes, 0, 1023);

    // Case B: sum = 3200, rounding = (400 << 7) - 32768 = 18432,
    // total = 21632, RPT(., 6) = 338, clip -> 338.
    const uint16_t rowsB[8] = {400, 400, 400, 400, 400, 400, 400, 400};
    run(rowsB, fOnes, 0, 338);

    // Case C: sum = 0, rounding = -32768, total = -32768, RPT(., 6) = -512,
    // clip -> 0.
    const uint16_t rowsC[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    run(rowsC, fOnes, 0, 0);

    // Case D: phase y0 = 3 selects filter row 3; asymmetric filter with a
    // negative tap. sum = 2000 * 2 - 1000 = 3000, rounding = (300 << 7) -
    // 32768 = 5632, total = 8632, RPT(., 6) = 135, clip -> 135.
    const uint16_t rowsD[8] = {2000, 0, 0, 300, 0, 0, 0, 1000};
    const int16_t fD[8] = {2, 0, 0, 0, 0, 0, 0, -1};
    run(rowsD, fD, 3, 135);
}

// ---------------------------------------------------------------------------
// The wiener driver end-to-end against the oracle transcription. Enumerated
// domains: bd {8, 10, 12} (the clip switch), filter phase 0..15 on both
// axes (the SUBPEL_MASK domain), sizes {1x1, 2x3, 8x8, 64x8, 8x64, 64x64,
// 127x128, 128x128} spanning the assert boundary w/h <= 128.
// ---------------------------------------------------------------------------

TEST_CASE("S6 wiener driver end-to-end vs oracle") {
    alignas(256) int16_t fxBlock[16 * 8];
    alignas(256) int16_t fyBlock[16 * 8];
    for (int r = 0; r < 16; ++r) {
        for (int t = 0; t < 8; ++t) {
            fxBlock[r * 8 + t] = static_cast<int16_t>(((r * 13 + t * 29) % 61) - 30);
            fyBlock[r * 8 + t] = static_cast<int16_t>(((r * 7 + t * 11) % 53) - 26);
        }
    }

    const int sizes[][2] = {{1, 1}, {2, 3}, {8, 8}, {64, 8}, {8, 64}, {64, 64}, {127, 128}, {128, 128}};
    int runs = 0;
    int mismatches = 0;
    std::string mismatchDetail;
    for (int bd : {8, 10, 12}) {
        const int sampleMax = (bd == 10) ? 1023 : ((bd == 12) ? 4095 : 255);
        for (const auto& wh : sizes) {
            const int w = wh[0];
            const int h = wh[1];
            const std::ptrdiff_t srcStride = w + 16;
            const std::ptrdiff_t dstStride = w + 2;
            std::vector<uint16_t> srcBuf(static_cast<size_t>((h + 16) * (w + 16)), 0);
            for (int y = 0; y < h + 16; ++y) {
                for (int x = 0; x < w + 16; ++x) {
                    srcBuf[static_cast<size_t>(y * (w + 16) + x)] =
                        static_cast<uint16_t>((x * 37 + y * 91 + bd * 7 + 11) % (sampleMax + 1));
                }
            }
            const uint16_t* src16 = &srcBuf[static_cast<size_t>(3 * (w + 16) + 3)];
            for (int px = 0; px < 16; ++px) {
                for (int py = 0; py < 16; ++py) {
                    const int16_t* filterX = &fxBlock[px * 8];
                    const int16_t* filterY = &fyBlock[py * 8];
                    ConvolveParams cp{};
                    cp.round_0 = 6;
                    cp.round_1 = 6;
                    std::vector<uint16_t> dstA(static_cast<size_t>((h + 2) * (w + 2)), 0x5A5A);
                    std::vector<uint16_t> dstB(static_cast<size_t>((h + 2) * (w + 2)), 0x5A5A);
                    highbdWienerConvolveAddSrc(reinterpret_cast<const uint8_t*>(src16), srcStride,
                                               reinterpret_cast<uint8_t*>(dstA.data()), dstStride,
                                               filterX, filterY, w, h, &cp, bd);
                    conv_oracle::oracleDriver(src16, srcStride, dstB.data(), dstStride, filterX,
                                              filterY, w, h, cp.round_0, cp.round_1, bd);
                    for (int y = 0; y < h; ++y) {
                        for (int x = 0; x < w; ++x) {
                            const uint16_t ca = dstA[static_cast<size_t>(y * dstStride + x)];
                            const uint16_t cb = dstB[static_cast<size_t>(y * dstStride + x)];
                            if (ca != cb) {
                                ++mismatches;
                                if (mismatchDetail.empty()) {
                                    mismatchDetail = "bd " + std::to_string(bd) + ", " + std::to_string(w) +
                                                     "x" + std::to_string(h) + ", phase " +
                                                     std::to_string(px) + "/" + std::to_string(py) +
                                                     ", at (" + std::to_string(x) + ", " +
                                                     std::to_string(y) + "): carrier " +
                                                     std::to_string(ca) + ", oracle " + std::to_string(cb);
                                }
                            }
                        }
                    }
                    ++runs;
                }
            }
        }
    }
    CHECK(runs == 6144); // 3 bd x 8 sizes x 16 x 16 filter phases.
    if (mismatches != 0) {
        INFO("mismatch: " << mismatchDetail);
    }
    CHECK(mismatches == 0);
}

TEST_CASE("S6 wiener driver assert boundary bd=12 r0=5") {
    // convolve.c:219: bd + FILTER_BITS - round_0 + 2 <= 16; the boundary
    // value 12 + 7 - 5 + 2 = 16 is admitted.
    alignas(256) int16_t fxBlock[16 * 8];
    alignas(256) int16_t fyBlock[16 * 8];
    for (int r = 0; r < 16; ++r) {
        for (int t = 0; t < 8; ++t) {
            fxBlock[r * 8 + t] = static_cast<int16_t>(((r * 13 + t * 29) % 61) - 30);
            fyBlock[r * 8 + t] = static_cast<int16_t>(((r * 7 + t * 11) % 53) - 26);
        }
    }
    const int w = 8;
    const int h = 8;
    const std::ptrdiff_t srcStride = w + 16;
    const std::ptrdiff_t dstStride = w + 2;
    std::vector<uint16_t> srcBuf(static_cast<size_t>((h + 16) * (w + 16)), 0);
    for (int y = 0; y < h + 16; ++y) {
        for (int x = 0; x < w + 16; ++x) {
            srcBuf[static_cast<size_t>(y * (w + 16) + x)] =
                static_cast<uint16_t>((x * 37 + y * 91 + 12 * 7 + 11) % 4096);
        }
    }
    const uint16_t* src16 = &srcBuf[static_cast<size_t>(3 * (w + 16) + 3)];
    ConvolveParams cp{};
    cp.round_0 = 5;
    cp.round_1 = 5;
    std::vector<uint16_t> dstA(static_cast<size_t>((h + 2) * (w + 2)), 0x5A5A);
    std::vector<uint16_t> dstB(static_cast<size_t>((h + 2) * (w + 2)), 0x5A5A);
    highbdWienerConvolveAddSrc(reinterpret_cast<const uint8_t*>(src16), srcStride,
                               reinterpret_cast<uint8_t*>(dstA.data()), dstStride, &fxBlock[7 * 8],
                               &fyBlock[9 * 8], w, h, &cp, 12);
    conv_oracle::oracleDriver(src16, srcStride, dstB.data(), dstStride, &fxBlock[7 * 8],
                              &fyBlock[9 * 8], w, h, cp.round_0, cp.round_1, 12);
    int mismatches = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (dstA[static_cast<size_t>(y * dstStride + x)] !=
                dstB[static_cast<size_t>(y * dstStride + x)]) {
                ++mismatches;
            }
        }
    }
    CHECK(mismatches == 0);
}