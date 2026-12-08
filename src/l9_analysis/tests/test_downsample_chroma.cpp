// W22/A11 PA2 - tests for svt_aom_down_sample_chroma
// (third_party/SVT-AV1/Source/Lib/Codec/pic_analysis_process.c:77-124).
//
// DRAFTED RED STATE (W22 standby protocol, 2026-12-08): the port API does
// not exist yet; this file is registered in the l9 CMakeLists at the PA2
// cycle start, whose first build fails to compile - the recorded RED
// (AGENTS.md: a compile error is a valid RED). NOT registered yet so the
// PA1 RED stays single-file.
//
// ORACLE - a test-side transcription of the reference (the A3M/A11
// precedent), cited line by line:
//  - input_subsampling_x = (input_color_format == EB_YUV444 ? 0 : 1) (:79)
//  - input_subsampling_y = (input_color_format >= EB_YUV422 ? 0 : 1) (:80)
//  - the same pair for the output picture (:82-84)
//  - EbColorFormat: EB_YUV400=0, EB_YUV420=1, EB_YUV422=2, EB_YUV444=3
//    (Source/API/EbSvtAv1Formats.h:110; the analysis::ColorFormat enum,
//    analysis.h:12, carries the same values)
//  - Cb block (:94-107): for jj in [0, out->height >> outSubY),
//    for ii in [0, out->width >> outSubX):
//      out->u_buffer[ii + jj*u_stride] =
//          in->u_buffer[(ii << (1-inSubX)) + (jj << (1-inSubY)) * u_stride_in]
//  - Cr block (:109-123): the identical loop over the v buffers/strides.
//  - The reference admits EVERY (in, out) color-format combination (no
//    guard): the enumerated range is the 4x4 = 16 format pairs (rule 6,
//    enumerated not spot-checked). The input width/height are NOT consumed
//    (:77-124 read only the output dims for the loop bounds), so the sizes
//    below are fixture choices, and the input planes are sized 2x the
//    output so every <<1 read stays in bounds.
//
// TOLERANCE: none needed - pure byte movement, EXACT comparison.

#include <doctest.h>

#include <analysis.h>

#include <cstdint>
#include <vector>

namespace {

// Deterministic position-dependent fill: distinct per (row, col, plane).
void fillPlane(std::uint8_t* buf, std::uint32_t stride, std::uint32_t rows,
               std::uint32_t cols, int planeOffset) {
    for (std::uint32_t r = 0; r < rows; ++r)
        for (std::uint32_t c = 0; c < cols; ++c)
            buf[r * stride + c] =
                static_cast<std::uint8_t>((r * 37 + c * 11 + planeOffset) & 0xFF);
}

// Test-side transcription of svt_aom_down_sample_chroma
// (pic_analysis_process.c:77-124) - written from the reference, cited
// above; NOT derived from the port.
void downSampleChromaOracle(std::uint32_t inFmt, const std::uint8_t* uIn,
                            std::uint32_t uInStride, const std::uint8_t* vIn,
                            std::uint32_t vInStride, std::uint32_t outFmt,
                            std::uint8_t* uOut, std::uint32_t uOutStride,
                            std::uint8_t* vOut, std::uint32_t vOutStride,
                            std::uint32_t outWidth, std::uint32_t outHeight) {
    const std::uint16_t inSubX  = (inFmt == 3) ? 0 : 1;   // == EB_YUV444 (:79)
    const std::uint16_t inSubY  = (inFmt >= 2) ? 0 : 1;   // >= EB_YUV422 (:80)
    const std::uint16_t outSubX = (outFmt == 3) ? 0 : 1;  // (:83)
    const std::uint16_t outSubY = (outFmt >= 2) ? 0 : 1;  // (:84)

    // Cb block (:94-107)
    for (std::uint32_t jj = 0; jj < (outHeight >> outSubY); ++jj) {
        for (std::uint32_t ii = 0; ii < (outWidth >> outSubX); ++ii) {
            uOut[ii + jj * uOutStride] =
                uIn[(ii << (1 - inSubX)) + (jj << (1 - inSubY)) * uInStride];
        }
    }
    // Cr block (:109-123)
    for (std::uint32_t jj = 0; jj < (outHeight >> outSubY); ++jj) {
        for (std::uint32_t ii = 0; ii < (outWidth >> outSubX); ++ii) {
            vOut[ii + jj * vOutStride] =
                vIn[(ii << (1 - inSubX)) + (jj << (1 - inSubY)) * vInStride];
        }
    }
}

// One (in, out) format-pair fixture: fill 2x-sized input planes with the
// deterministic pattern, run the port and the oracle, compare EXACT.
void checkFormatPair(std::uint32_t inFmt, std::uint32_t outFmt,
                     std::uint32_t outW, std::uint32_t outH) {
    const std::uint32_t inW = outW * 2;
    const std::uint32_t inH = outH * 2;
    // Distinct U/V input strides prove the two blocks keep their own
    // strides (the reference uses u_stride and v_stride separately).
    const std::uint32_t uInStride = inW + 3;
    const std::uint32_t vInStride = inW + 7;
    const std::uint32_t uOutStride = outW + 2;
    const std::uint32_t vOutStride = outW + 5;

    std::vector<std::uint8_t> uIn((std::size_t)uInStride * inH, 0xA5);
    std::vector<std::uint8_t> vIn((std::size_t)vInStride * inH, 0x5A);
    fillPlane(uIn.data(), uInStride, inH, inW, 0);
    fillPlane(vIn.data(), vInStride, inH, inW, 64);

    std::vector<std::uint8_t> uPort((std::size_t)uOutStride * outH, 0xAA);
    std::vector<std::uint8_t> vPort((std::size_t)vOutStride * outH, 0xAA);
    std::vector<std::uint8_t> uOrc((std::size_t)uOutStride * outH, 0xAA);
    std::vector<std::uint8_t> vOrc((std::size_t)vOutStride * outH, 0xAA);

    analysis::downSampleChroma(static_cast<analysis::ColorFormat>(inFmt),
                               uIn.data(), uInStride, vIn.data(), vInStride,
                               static_cast<analysis::ColorFormat>(outFmt),
                               uPort.data(), uOutStride, vPort.data(),
                               vOutStride, outW, outH);
    downSampleChromaOracle(inFmt, uIn.data(), uInStride, vIn.data(), vInStride,
                           outFmt, uOrc.data(), uOutStride, vOrc.data(),
                           vOutStride, outW, outH);

    CAPTURE(inFmt);
    CAPTURE(outFmt);
    CAPTURE(outW);
    CAPTURE(outH);
    REQUIRE(uPort == uOrc);
    REQUIRE(vPort == vOrc);
}

}  // namespace

TEST_CASE("PA2 downSampleChroma matches the transcription over all 16 format pairs") {
    // The enumerated range (rule 6): every admitted (in, out) color-format
    // pair - the reference has no guard, all 16 are live.
    const std::uint32_t fmts[] = {0, 1, 2, 3};  // 400/420/422/444
    for (std::uint32_t inFmt : fmts)
        for (std::uint32_t outFmt : fmts)
            checkFormatPair(inFmt, outFmt, 8, 8);
}

TEST_CASE("PA2 downSampleChroma is generic over the output geometry") {
    // The loop bounds are the output dims (:101-102, :117-118); a second
    // geometry proves they are not hardcoded to the fixture above. The
    // 420->420 and 444->420 pairs carry the extreme shifts.
    checkFormatPair(1, 1, 16, 8);
    checkFormatPair(3, 1, 12, 20);
    checkFormatPair(2, 3, 16, 16);
    checkFormatPair(0, 1, 4, 4);
}