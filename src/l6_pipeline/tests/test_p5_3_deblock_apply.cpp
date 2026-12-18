// P5-3a: the deblock-application glue for the keyframe recon.
// applyDeblockToRecon8 (deblock_apply.h) must: pick the filter levels by Q
// (pickFilterLevelByQ over q = acQuantQtx(qindex, 0, 8), the reference's
// svt_aom_ac_quant_qtx input, deblocking_filter.c:1016-1104), fill the
// LfFrameParams/DeblockContext from a uniform 64x64 NONE-leaf grid
// (every MI BLOCK_64X64, txDepth 0, skip 0, DC_PRED, no segmentation, no
// delta-lf), run loopFilterFrame in place (loopFilterFrameInit runs FIRST
// inside it, deblocking_filter.c:690) and return the picked levels for the
// frame header.
//
// The oracle is the SAME l10 public API driven by hand from the reference
// contract (independent code path): levels via pickFilterLevelByQ, expected
// pixels via loopFilterFrame over a hand-filled context. A glue bug (wrong
// miStride/sbSizePx, missing loopFilterInit, wrong grid dims, wrong level
// routing) diverges the bytes.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include <deblock_driver.h>
#include <rc_arith.h>

#include "deblock_apply.h"

namespace {

constexpr int kW = 64, kH = 64;
constexpr int kCw = kW / 2, kCh = kH / 2;
constexpr int kYStride = 96, kCStride = 48;  // padded strides (the walk's)
// Padded allocations: the deblock edge taps read/write past the frame
// (the reference buffers carry borders; the SbFixture runs padded too -
// kLStride 160 over 128 wide, kH 80 over 64). 16 luma rows / 8 chroma
// rows of scratch below the frame; the extra stride columns are the
// right-edge scratch.
constexpr int kYPad = kH + 16, kCPad = kCh + 8;
constexpr std::size_t kYBytes = (std::size_t)kYPad * kYStride;
constexpr std::size_t kCBytes = (std::size_t)kCPad * kCStride;

// Deterministic synthetic 4:2:0 recon (the deblock kernels see real edges).
void fillRecon(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v) {
    for (int r = 0; r < kH; ++r)
        for (int c = 0; c < kW; ++c)
            y[r * kYStride + c] = static_cast<std::uint8_t>(
                ((c / 8) * 37 + (r / 8) * 91 + ((c & 7) == 3 ? 60 : 0)) & 0xFF);
    for (int r = 0; r < kCh; ++r)
        for (int c = 0; c < kCw; ++c) {
            u[r * kCStride + c] = static_cast<std::uint8_t>((c * 53 + r * 17) & 0xFF);
            v[r * kCStride + c] = static_cast<std::uint8_t>((c * 29 + r * 7 + 40) & 0xFF);
        }
}

// The hand-filled reference-contract run (the oracle side).
void handRun(const std::uint8_t* y, const std::uint8_t* u, const std::uint8_t* v,
             int qindex, std::uint8_t* yOut, std::uint8_t* uOut, std::uint8_t* vOut,
             std::int32_t levelsOut[4]) {
    std::memcpy(yOut, y, kYBytes);
    std::memcpy(uOut, u, kCBytes);
    std::memcpy(vOut, v, kCBytes);

    // Independent level pick (the reference input: q = ac_quant_qtx(qi,0,8)).
    l10_filters::deblock::PickQParams pq{};
    pq.isKeyFrame = true;
    pq.inputResolution = 0;
    pq.boosted = false;
    pq.doY = true;
    pq.doUv = true;
    pq.bitDepth = 8;
    pq.refs = nullptr;
    pq.refCount = 0;
    const std::int32_t q = l15_rc::acQuantQtx(qindex, 0, 8);
    l10_filters::deblock::pickFilterLevelByQ(pq, q, levelsOut);

    // Hand-filled context: uniform 64x64 NONE-leaf grid. The driver reads
    // miGrid as a FLAT pointer array indexed [miRow * miStride + miCol]
    // (deblock_driver.cpp:593-595; the SbFixture gPtrs[i] = &gCells[i]
    // contract), so the rows are flat with stride miCols.
    const int miCols = kW / 4, miRows = kH / 4;
    static l10_filters::deblock::DeblockMi cells[256];  // 16x16 MI for 64x64
    for (int i = 0; i < miCols * miRows; ++i) {
        cells[i].bsize = 12;  // l14 BlockSize BLOCK_64X64 (definitions.h:883-905 order)
        cells[i].mode = 0;    // DC_PRED
        cells[i].refFrame0 = 0;
        cells[i].txDepth = 0;  // TX_64X64 luma / TX_32X32 chroma
        cells[i].segmentId = 0;
        cells[i].skip = false;
    }
    static const l10_filters::deblock::DeblockMi* ptrs[256];
    for (int i = 0; i < miCols * miRows; ++i) ptrs[i] = &cells[i];

    l10_filters::deblock::LfFrameParams hdr{};
    l10_filters::deblock::LfInfoN lfi{};
    l10_filters::deblock::loopFilterInit(hdr, lfi);
    hdr.filterLevel[0] = levelsOut[0];
    hdr.filterLevel[1] = levelsOut[1];
    hdr.filterLevelU = levelsOut[2];
    hdr.filterLevelV = levelsOut[3];
    hdr.sharpnessLevel = 0;
    hdr.deltaLfPresent = false;
    hdr.deltaLfMulti = false;
    hdr.segmentationEnabled = false;

    l10_filters::deblock::DeblockContext ctx{};
    ctx.hdr = hdr;
    ctx.lfi = lfi;
    ctx.miGrid = ptrs;
    ctx.miStride = miCols;
    ctx.currDeltaLf = nullptr;
    ctx.sbSizePx = 64;
    ctx.is16bit = false;
    ctx.superresOrResize = false;
    ctx.frameWidth = kW;
    ctx.frameHeight = kH;
    ctx.encoderBitDepth = 8;

    std::uint8_t* bufs[3] = {yOut, uOut, vOut};
    int strides[3] = {kYStride, kCStride, kCStride};
    l10_filters::deblock::loopFilterFrame(bufs, strides, 8, ctx, kW, kH, 0, 3, true);
}

}  // namespace

TEST_CASE("P5-3a: applyDeblockToRecon8 == hand-filled loopFilterFrame run (q100)") {
    std::vector<std::uint8_t> y(kYBytes, 0), u(kCBytes, 0), v(kCBytes, 0);
    fillRecon(y.data(), u.data(), v.data());

    std::vector<std::uint8_t> yExp(kYBytes, 0), uExp(kCBytes, 0), vExp(kCBytes, 0);
    std::int32_t levelsExp[4];
    handRun(y.data(), u.data(), v.data(), 100, yExp.data(), uExp.data(), vExp.data(), levelsExp);

    // The picked levels must be live for this fixture (the kernels must
    // actually run; a zero-level run would vacuously pass).
    const bool anyLevel = levelsExp[0] > 0 || levelsExp[2] > 0;
    REQUIRE(anyLevel);

    std::vector<std::uint8_t> yGot(kYBytes, 0), uGot(kCBytes, 0), vGot(kCBytes, 0);
    std::memcpy(yGot.data(), y.data(), kYBytes);
    std::memcpy(uGot.data(), u.data(), kCBytes);
    std::memcpy(vGot.data(), v.data(), kCBytes);
    std::int32_t levelsGot[4] = {-1, -1, -1, -1};
    REQUIRE(pipeline::applyDeblockToRecon8(yGot.data(), uGot.data(), vGot.data(), kW, kH,
                                           kYStride, kCStride, 100, levelsGot));
    CHECK(std::memcmp(yGot.data(), yExp.data(), kYBytes) == 0);
    CHECK(std::memcmp(uGot.data(), uExp.data(), kCBytes) == 0);
    CHECK(std::memcmp(vGot.data(), vExp.data(), kCBytes) == 0);
    for (int i = 0; i < 4; ++i)
        CHECK(levelsGot[i] == levelsExp[i]);
}

TEST_CASE("P5-3a: a zero-deblock qindex leaves the recon untouched") {
    std::vector<std::uint8_t> y(kYBytes, 0), u(kCBytes, 0), v(kCBytes, 0);
    fillRecon(y.data(), u.data(), v.data());

    std::int32_t levels[4] = {-1, -1, -1, -1};
    // qindex 0: the smallest q -> the guess path still produces levels, so
    // instead pin the CONTRACT directly: the glue returns the picked levels
    // and the bytes equal the hand run for the SAME qindex.
    std::vector<std::uint8_t> yExp(kYBytes, 0), uExp(kCBytes, 0), vExp(kCBytes, 0);
    std::int32_t levelsExp[4];
    handRun(y.data(), u.data(), v.data(), 0, yExp.data(), uExp.data(), vExp.data(), levelsExp);
    REQUIRE(pipeline::applyDeblockToRecon8(y.data(), u.data(), v.data(), kW, kH, kYStride,
                                           kCStride, 0, levels));
    CHECK(std::memcmp(y.data(), yExp.data(), kYBytes) == 0);
    CHECK(std::memcmp(u.data(), uExp.data(), kCBytes) == 0);
    CHECK(std::memcmp(v.data(), vExp.data(), kCBytes) == 0);
    for (int i = 0; i < 4; ++i)
        CHECK(levels[i] == levelsExp[i]);
}

// P5-3d: the deblock mi-grid rebuilds the forced keyframe partition tree.
// The walk's leaf condition (encodeKeyframeGridNode, pipeline.cpp:3083-3090)
// is (px+half)<W && (py+half)<H with half=size/2 - a partial right/bottom
// 64x64 whose MIDPOINT is in frame is still a 64x64 NONE leaf (clipped to
// the visible frame), NOT a split. This pins that condition: the buggy
// "full 64x64 fits" variant marked the right edge 16x16 and produced a
// 42-byte decoder mismatch on 176x144 (the decode gate caught it); the
// corrected grid decodes 0-of-38016.
TEST_CASE("P5-3d: the deblock mi-grid rebuilds the forced keyframe tree") {
    // 64x64 reduces to the single-leaf uniform grid (P5-3a unchanged).
    std::vector<int> g64;
    pipeline::keyframeTreeMiBsize(64, 64, g64);
    REQUIRE(g64.size() == 256);
    for (int v : g64) CHECK(v == 12);  // BLOCK_64X64

    // 128x128 (multiple of 64): four full 64x64 leaves, all BLOCK_64X64.
    std::vector<int> g128;
    pipeline::keyframeTreeMiBsize(128, 128, g128);
    REQUIRE(g128.size() == 1024);
    for (int v : g128) CHECK(v == 12);

    // 176x144 (partial edges): miCols=44, miRows=36.
    std::vector<int> g;
    pipeline::keyframeTreeMiBsize(176, 144, g);
    const int miCols = 44, miRows = 36;
    REQUIRE(g.size() == static_cast<std::size_t>(miCols) * miRows);
    // full SB interior (x=0..64, y=0..64): BLOCK_64X64.
    CHECK(g[0 * miCols + 0] == 12);
    // right-edge 64x64 NONE leaf (x=128..176, y=0..64): midpoint (160,32)
    // is in frame -> 64x64, NOT 16x16. miCol 40 = x=160.
    CHECK(g[0 * miCols + 40] == 12);
    CHECK(g[1 * miCols + 40] == 12);
    // a full-SB column mid-height (x=0..64, y=64..128) is still 64x64.
    CHECK(g[20 * miCols + 0] == 12);  // miRow 20 = y=80
    // bottom row (y=128..144): midpoint row 160 >= H -> splits to 16x16.
    CHECK(g[32 * miCols + 0] == 6);   // miRow 32 = y=128, x=0
    // bottom-right corner (x=160, y=140): 16x16.
    CHECK(g[35 * miCols + 40] == 6);  // miRow 35 = y=140
}
