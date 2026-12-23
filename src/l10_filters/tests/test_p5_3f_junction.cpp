// P5-3f: the 1-level chroma U divergence at a coding-block junction corner.
//
// Reproduces the fuzz_configs.ps1 named gap: a 128x128 gradient at qp91
// with --deblock decodes to 1/24576 differing bytes (plane U row 32 col
// 32). The encoder's deblock left U(32,32) = 97 (the plain recon - the
// filter never reached it) while the decoder's deblock filters it to 96.
// Root cause: the combine_vert_horz_lf walk ran HORZ(left) -> HORZ(this)
// -> VERT(this) (the RE8A order-swap), while the reference runs
// VERT(this) -> HORZ(left) -> HORZ(this) (deblocking_filter.c:639-664).
// The corner pixel is filtered by both the vertical walk and the
// horizontal walk of the same superblock; the swap changed the final
// value. The fix restores the reference order.
//
// The test drives the landed loopFilterFrame over the same 128x128 /
// 64x64-superblock / uniform BLOCK_64X64 grid the emission path uses
// (applyDeblockToRecon8, deblock_apply.cpp) and pins the corner pixel to
// the decoder-consistent value (96). The fixture is a chroma plane with a
// step at the junction (col/row 32): the source gradient U(32,32) = 96
// sits at the intersection of two steps, the corner region in the plain
// recon is the actual encode output. The decoder filters the corner pixel
// from 97 to 96; the emission path must reproduce that.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include <deblock_driver.h>

namespace {

constexpr int kW = 128;
constexpr int kH = 128;
constexpr int kCw = kW / 2;  // 64
constexpr int kCh = kH / 2;  // 64
constexpr int kBorder = 16;
constexpr int kYStride = kW + 2 * kBorder;
constexpr int kCStride = kCw + 2 * kBorder;
constexpr std::size_t kYBytes = (std::size_t)(kH + 2 * kBorder) * kYStride;
constexpr std::size_t kCBytes = (std::size_t)(kCh + 2 * kBorder) * kCStride;

// A chroma plane built from the actual plain-recon corner region from
// the 128x128 qp91 gradient encode (tools/fuzz_configs.ps1, seed 12345):
// cols 30-35, rows 30-35 carry the plain values (cols 0-31 step from one
// side, cols 32+ the other; rows 0-31 the other; rows 32+). Every other
// pixel is a flat 96 so the ONLY feature is the junction edge.
void fillJunctionChroma(std::uint8_t* u) {
    // The plain (pre-deblock) recon from the 128x128 qp91 gradient encode
    // (tools/fuzz_configs.ps1, seed 12345). Outside the junction region
    // the source gradient approximates the lossy recon; the corner region
    // itself is the exact plain values (the encode output).
    for (int r = 0; r < kCh; ++r)
        for (int c = 0; c < kCw; ++c)
            u[(std::size_t)(r + kBorder) * kCStride + c + kBorder] = static_cast<std::uint8_t>((c * 2 + r) % 256);
    const std::uint8_t plainRegion[9][9] = {
        {84, 87, 89, 90, 93, 94, 96, 99, 101},
        {85, 88, 90, 91, 94, 95, 97, 100, 102},
        {86, 89, 91, 92, 95, 96, 98, 101, 103},
        {87, 89, 91, 93, 95, 97, 99, 101, 103},
        {88, 91, 93, 94, 97, 98, 100, 102, 105},
        {89, 91, 93, 95, 97, 98, 100, 103, 105},
        {89, 92, 94, 95, 98, 99, 101, 104, 106},
        {90, 93, 95, 96, 99, 100, 102, 105, 107},
        {92, 94, 96, 98, 100, 101, 103, 106, 108},
    };
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 9; ++c)
            u[(std::size_t)(28 + r + kBorder) * kCStride + 28 + c + kBorder] = plainRegion[r][c];
}

}  // namespace

TEST_CASE("P5-3f: the 64x64 chroma junction corner pixel filters to the decoder value") {
    std::vector<std::uint8_t> y(kYBytes, 0xCD), u(kCBytes, 0xCD), v(kCBytes, 0xCD);
    fillJunctionChroma(u.data());

    // The emission-path level pick (deblock_apply.cpp: pickFilterLevelByQ
    // over q = acQuantQtx(91, 0, 8) = 98; 8-bit keyframe, guess path, no
    // refs). q is passed directly to keep this test self-contained.
    l10_filters::deblock::PickQParams pq{};
    pq.isKeyFrame = true;
    pq.inputResolution = 0;
    pq.boosted = false;
    pq.doY = true;
    pq.doUv = true;
    pq.bitDepth = 8;
    pq.refs = nullptr;
    pq.refCount = 0;
    std::int32_t levels[4] = {0, 0, 0, 0};
    l10_filters::deblock::pickFilterLevelByQ(pq, 98 /* acQuantQtx(91, 0, 8) */, levels);

    // Uniform BLOCK_64X64 grid over 128x128 (all cells bsize 12, txDepth 0,
    // DC_PRED, no skip, segment 0) - the keyframeTreeMiBsize output for a
    // fully-in-frame 128x128 (the fuzz seed 12345 path).
    const int miCols = kW / 4, miRows = kH / 4;
    const std::size_t cellCount = static_cast<std::size_t>(miCols) * miRows;
    std::vector<l10_filters::deblock::DeblockMi> cells(cellCount);
    for (std::size_t i = 0; i < cellCount; ++i) {
        cells[i].bsize = 12;  // BLOCK_64X64
        cells[i].mode = 0;    // DC_PRED
        cells[i].refFrame0 = 0;
        cells[i].txDepth = 0;
        cells[i].segmentId = 0;
        cells[i].skip = false;
    }
    std::vector<const l10_filters::deblock::DeblockMi*> ptrs(cellCount);
    for (std::size_t i = 0; i < cellCount; ++i) ptrs[i] = &cells[i];

    l10_filters::deblock::LfFrameParams hdr{};
    l10_filters::deblock::LfInfoN lfi{};
    l10_filters::deblock::loopFilterInit(hdr, lfi);
    hdr.filterLevel[0] = levels[0];
    hdr.filterLevel[1] = levels[1];
    hdr.filterLevelU = levels[2];
    hdr.filterLevelV = levels[3];
    hdr.sharpnessLevel = 0;

    l10_filters::deblock::DeblockContext ctx{};
    ctx.hdr = hdr;
    ctx.lfi = lfi;
    ctx.miGrid = ptrs.data();
    ctx.miStride = miCols;
    ctx.currDeltaLf = nullptr;
    ctx.sbSizePx = 64;
    ctx.is16bit = false;
    ctx.superresOrResize = false;
    ctx.frameWidth = kW;
    ctx.frameHeight = kH;
    ctx.encoderBitDepth = 8;

    std::uint8_t* bufs[3] = {y.data() + (std::size_t)kBorder * kYStride + kBorder,
                            u.data() + (std::size_t)kBorder * kCStride + kBorder,
                            v.data() + (std::size_t)kBorder * kCStride + kBorder};
    int strides[3] = {kYStride, kCStride, kCStride};
    l10_filters::deblock::loopFilterFrame(bufs, strides, 8, ctx, kW, kH, 0, 3, true);

    // The picked chroma level must be live for this fixture (the kernels
    // must actually run).
    REQUIRE(levels[2] > 0);

    // The corner pixel the decoder filters to 96 (the fuzz gap).
    const std::uint8_t got = u[(std::size_t)(32 + kBorder) * kCStride + 32 + kBorder];
    CHECK(got == 96);
}
