// P4-4: multi-tile keyframe walk tests (l6).
//   1. keyframeUniformTiles: reference uniform spacing (setTileInfo /
//      calculateTileCols / calculateTileRows, entropy_coding.c:2450-2535)
//      on the full-SB tile surface (W/H multiples of 64, power-of-two
//      tile counts), including the non-power-of-two 192x128 two-column
//      layout (128 + 64 px wide) and the invalid-layout refusals.
//   2. encodeFrameKeyframeTilesQ: tile-local independence oracle. Every
//      tile of a multi-tile frame must encode to the EXACT bytes and recon
//      of the same pixels encoded as a standalone single-tile keyframe of
//      the tile's dimensions: fresh default CDFs per tile, tile-local
//      partition/coefficient NA reset, and prediction availability at tile
//      boundaries (up_available = mi_row > tile.mi_row_start,
//      left_available = mi_col > tile.mi_col_start,
//      adaptive_mv_pred.c:1058-1059 / entropy_coding.c:4687-4688) are what
//      make those two encodings identical.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "pipeline.h"

namespace {

struct Level420 {
    int w = 0, h = 0;
    std::vector<std::uint8_t> y, u, v;
};

Level420 synth420(int w, int h) {
    Level420 p;
    p.w = w;
    p.h = h;
    const int cw = w / 2, ch = h / 2;
    p.y.resize((std::size_t)w * h);
    p.u.resize((std::size_t)cw * ch);
    p.v.resize((std::size_t)cw * ch);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) p.y[(std::size_t)r * w + c] = (std::uint8_t)((r * 5 + c * 3 + 17) & 0xFF);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const std::uint8_t u = (std::uint8_t)((r * 7 + c * 11 + 40) & 0xFF);
            p.u[(std::size_t)r * cw + c] = u;
            p.v[(std::size_t)r * cw + c] = (std::uint8_t)(255 - u);
        }
    return p;
}

struct TileEncode {
    std::vector<std::uint8_t> bytes;
    std::vector<std::uint8_t> reconY, reconU, reconV;
};

// Standalone single-tile keyframe walk of a w x h region cropped from src.
TileEncode encodeStandalone(const Level420& src, int x0, int y0, int w, int h, int q,
                            int monochrome) {
    const int cw = w / 2, ch = h / 2;
    pixels::Plane sY(w, h, 8), rY(w, h, 8);
    pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            sY.at(c, r) = src.y[(std::size_t)(y0 + r) * src.w + (x0 + c)];
    if (!monochrome) {
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                sU.at(c, r) = src.u[(std::size_t)(y0 / 2 + r) * (src.w / 2) + (x0 / 2 + c)];
                sV.at(c, r) = src.v[(std::size_t)(y0 / 2 + r) * (src.w / 2) + (x0 / 2 + c)];
            }
    }
    const int leafCount = pipeline::keyframeGridLeafCount(w, h);
    REQUIRE(leafCount > 0);
    // P3-9b: luma coefficient storage is 4096 int32 per leaf.
    std::vector<std::int32_t> cY((std::size_t)leafCount * 4096, 0);
    std::vector<std::int32_t> cU((std::size_t)leafCount * 1024, 0);
    std::vector<std::int32_t> cV((std::size_t)leafCount * 1024, 0);
    std::vector<std::uint16_t> eY(leafCount, 0), eU(leafCount, 0), eV(leafCount, 0);
    std::vector<std::uint8_t> buf((std::size_t)w * h * 8 + 65536, 0);
    entropy::AomWriter wtr{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    wtr.ec.buf = buf.data();
    pipeline::encodeFrameKeyframeGridQ(sY, sU, sV, rY, rU, rV, cY.data(), cU.data(), cV.data(),
                                       eY.data(), eU.data(), eV.data(), q, &wtr, &fc, &naY,
                                       &naU, &naV, monochrome);
    REQUIRE(wtr.pos > 0);
    REQUIRE(wtr.pos <= buf.size());
    TileEncode out;
    out.bytes.assign(buf.begin(), buf.begin() + wtr.pos);
    out.reconY.resize((std::size_t)w * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) out.reconY[(std::size_t)r * w + c] = rY.at(c, r);
    if (!monochrome) {
        out.reconU.resize((std::size_t)cw * ch);
        out.reconV.resize((std::size_t)cw * ch);
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                out.reconU[(std::size_t)r * cw + c] = rU.at(c, r);
                out.reconV[(std::size_t)r * cw + c] = rV.at(c, r);
            }
    }
    return out;
}

}  // namespace

TEST_CASE("P4-4: keyframeUniformTiles enumerates the uniform tile geometry") {
    int cols = 0, rows = 0;
    int cs[65], ce[65], rs[65], re[65];
    // 128x128 (2x2 SBs): 2 tile columns of 1 SB each.
    CHECK(pipeline::keyframeUniformTiles(128, 128, 1, 0, &cols, &rows, cs, ce, rs, re) == 2);
    CHECK(cols == 2);
    CHECK(rows == 1);
    CHECK(cs[0] == 0);
    CHECK(ce[0] == 64);
    CHECK(cs[1] == 64);
    CHECK(ce[1] == 128);
    CHECK(rs[0] == 0);
    CHECK(re[0] == 128);
    // 128x128: 2 tile rows of 64 px.
    CHECK(pipeline::keyframeUniformTiles(128, 128, 0, 1, &cols, &rows, cs, ce, rs, re) == 2);
    CHECK(cols == 1);
    CHECK(rows == 2);
    CHECK(rs[0] == 0);
    CHECK(re[0] == 64);
    CHECK(rs[1] == 64);
    CHECK(re[1] == 128);
    // 128x128: 2x2 tiles.
    CHECK(pipeline::keyframeUniformTiles(128, 128, 1, 1, &cols, &rows, cs, ce, rs, re) == 4);
    CHECK(cols == 2);
    CHECK(rows == 2);
    // 192x128 (3x2 SBs): 2 columns = 128 + 64 px (reference uniform spacing
    // aligns 3 SBs up to 4, size_sb 2, so the last tile is one SB wide).
    CHECK(pipeline::keyframeUniformTiles(192, 128, 1, 0, &cols, &rows, cs, ce, rs, re) == 2);
    CHECK(cols == 2);
    CHECK(cs[0] == 0);
    CHECK(ce[0] == 128);
    CHECK(cs[1] == 128);
    CHECK(ce[1] == 192);
    // 256x128 (4x2 SBs): 2x2 tiles of 128x64; 4 columns of 64; 2 cols of 128.
    CHECK(pipeline::keyframeUniformTiles(256, 128, 1, 1, &cols, &rows, cs, ce, rs, re) == 4);
    CHECK(cols == 2);
    CHECK(rows == 2);
    CHECK(cs[0] == 0);
    CHECK(ce[0] == 128);
    CHECK(cs[1] == 128);
    CHECK(ce[1] == 256);
    CHECK(rs[0] == 0);
    CHECK(re[0] == 64);
    CHECK(rs[1] == 64);
    CHECK(re[1] == 128);
    CHECK(pipeline::keyframeUniformTiles(256, 128, 2, 0, &cols, &rows, cs, ce, rs, re) == 4);
    CHECK(cols == 4);
    CHECK(rows == 1);
    CHECK(cs[3] == 192);
    CHECK(ce[3] == 256);
    CHECK(pipeline::keyframeUniformTiles(256, 128, 1, 0, &cols, &rows, cs, ce, rs, re) == 2);
    CHECK(cols == 2);
    CHECK(rows == 1);
    CHECK(ce[0] == 128);
    CHECK(ce[1] == 256);
    // 192x128 with log2 2 gives three 1-SB columns via uniform spacing.
    CHECK(pipeline::keyframeUniformTiles(192, 128, 2, 0, &cols, &rows, cs, ce, rs, re) == 3);
    CHECK(cols == 3);
    CHECK(ce[2] == 192);
// Partial-edge frames: the last tile column/row is clamped to W/H.
// 176x144 (3x3 SBs) with 2x2 tiles: 128+48 wide and 128+16 high.
CHECK(pipeline::keyframeUniformTiles(176, 144, 1, 1, &cols, &rows, cs, ce, rs, re) == 4);
CHECK(cols == 2);
CHECK(rows == 2);
CHECK(cs[0] == 0);
CHECK(ce[0] == 128);
CHECK(cs[1] == 128);
CHECK(ce[1] == 176);
CHECK(rs[0] == 0);
CHECK(re[0] == 128);
CHECK(rs[1] == 128);
CHECK(re[1] == 144);
// 1280x720 (20x12 SBs) with 2x1 tiles: 640+640 wide, one 720-high row.
CHECK(pipeline::keyframeUniformTiles(1280, 720, 1, 0, &cols, &rows, cs, ce, rs, re) == 2);
CHECK(cols == 2);
CHECK(rows == 1);
CHECK(cs[0] == 0);
CHECK(ce[0] == 640);
CHECK(cs[1] == 640);
CHECK(ce[1] == 1280);
CHECK(rs[0] == 0);
CHECK(re[0] == 720);
// 256x176 (4x3 SBs): one tile covers the whole partial-height frame.
CHECK(pipeline::keyframeUniformTiles(256, 176, 0, 0, &cols, &rows, cs, ce, rs, re) == 1);
CHECK(cols == 1);
CHECK(rows == 1);
CHECK(ce[0] == 256);
CHECK(re[0] == 176);
// Refusals: log2 above the SB grid and a single SB with a split.
CHECK(pipeline::keyframeUniformTiles(128, 128, 2, 0, &cols, &rows, cs, ce, rs, re) == 0);
CHECK(pipeline::keyframeUniformTiles(128, 128, 0, 2, &cols, &rows, cs, ce, rs, re) == 0);
CHECK(pipeline::keyframeUniformTiles(64, 64, 1, 0, &cols, &rows, cs, ce, rs, re) == 0);
CHECK(pipeline::keyframeUniformTiles(128, 64, 0, 1, &cols, &rows, cs, ce, rs, re) == 0);
CHECK(pipeline::keyframeUniformTiles(128, 128, -1, 0, &cols, &rows, cs, ce, rs, re) == 0);
}

TEST_CASE("P4-4: each multi-tile stream tile equals a standalone keyframe of the tile region") {
    struct Case {
        int w, h, colsLog2, rowsLog2;
    };
    static const Case cases[] = {
        {128, 128, 1, 0}, {128, 128, 1, 1}, {128, 128, 0, 1},
        {192, 128, 1, 0}, {256, 128, 1, 1}, {256, 128, 2, 0}, {256, 128, 1, 0},
    };
    const int q = 100;
    for (const Case& k : cases) {
        CAPTURE(k.w);
        CAPTURE(k.h);
        CAPTURE(k.colsLog2);
        CAPTURE(k.rowsLog2);
        const int mono = 0;
        Level420 src = synth420(k.w, k.h);
        int cols = 0, rows = 0;
        int cs[65], ce[65], rs[65], re[65];
        const int tileCount =
            pipeline::keyframeUniformTiles(k.w, k.h, k.colsLog2, k.rowsLog2, &cols, &rows, cs, ce,
                                           rs, re);
        REQUIRE(tileCount == (1 << k.colsLog2) * (1 << k.rowsLog2));
        // Independent per-tile standalone encodes (single-tile walk, tile
        // sized frames, fresh CDFs/NA at the tile origin).
        std::vector<TileEncode> standalone((std::size_t)tileCount);
        int t = 0;
        for (int tr = 0; tr < rows; ++tr) {
            for (int tc = 0; tc < cols; ++tc, ++t) {
                const int tw = ce[tc] - cs[tc], th = re[tr] - rs[tr];
                standalone[(std::size_t)t] = encodeStandalone(src, cs[tc], rs[tr], tw, th, q, mono);
            }
        }
        // Multi-tile walk on the same frame.
        const int cw = k.w / 2, ch = k.h / 2;
        pixels::Plane sY(k.w, k.h, 8), rY(k.w, k.h, 8);
        pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        for (int r = 0; r < k.h; ++r)
            for (int c = 0; c < k.w; ++c)
                sY.at(c, r) = src.y[(std::size_t)r * k.w + c];
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                sU.at(c, r) = src.u[(std::size_t)r * cw + c];
                sV.at(c, r) = src.v[(std::size_t)r * cw + c];
            }
        const int frameLeaves = pipeline::keyframeGridLeafCount(k.w, k.h);
        REQUIRE(frameLeaves > 0);
        // P3-9b: luma coefficient storage is 4096 int32 per leaf.
        std::vector<std::int32_t> cY((std::size_t)frameLeaves * 4096, 0);
        std::vector<std::int32_t> cU((std::size_t)frameLeaves * 1024, 0);
        std::vector<std::int32_t> cV((std::size_t)frameLeaves * 1024, 0);
        std::vector<std::uint16_t> eY(frameLeaves, 0), eU(frameLeaves, 0), eV(frameLeaves, 0);
        std::vector<std::vector<std::uint8_t>> bufs((std::size_t)tileCount);
        std::vector<entropy::AomWriter> writers((std::size_t)tileCount);
        std::vector<entropy::EcFrameContext> cdfs((std::size_t)tileCount);
        for (int i = 0; i < tileCount; ++i) {
            bufs[(std::size_t)i].assign((std::size_t)k.w * k.h * 8 + 65536, 0);
            writers[(std::size_t)i].ec.buf = bufs[(std::size_t)i].data();
        }
        entropy::DcSignLevelCoeffNaWide naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        const int leaves = pipeline::encodeFrameKeyframeTilesQ(
            sY, sU, sV, rY, rU, rV, cY.data(), cU.data(), cV.data(), eY.data(), eU.data(),
            eV.data(), q, writers.data(), cdfs.data(), &naY, &naU, &naV, mono, k.colsLog2,
            k.rowsLog2);
        REQUIRE(leaves == frameLeaves);
        int leafSum = 0;
        t = 0;
        for (int tr = 0; tr < rows; ++tr) {
            for (int tc = 0; tc < cols; ++tc, ++t) {
                const int tw = ce[tc] - cs[tc], th = re[tr] - rs[tr];
                const int tileLeaves = pipeline::keyframeGridLeafCount(tw, th);
                leafSum += tileLeaves;
                CAPTURE(t);
                REQUIRE(writers[(std::size_t)t].pos == standalone[(std::size_t)t].bytes.size());
                for (std::size_t i = 0; i < standalone[(std::size_t)t].bytes.size(); ++i)
                    CHECK((int)bufs[(std::size_t)t][i] ==
                          (int)standalone[(std::size_t)t].bytes[i]);
                // Recon subregion equality.
                for (int r = 0; r < th; ++r)
                    for (int c = 0; c < tw; ++c)
                        CHECK((int)rY.at(cs[tc] + c, rs[tr] + r) ==
                              (int)standalone[(std::size_t)t]
                                   .reconY[(std::size_t)r * tw + c]);
                const int tcw = tw / 2, tch = th / 2;
                for (int r = 0; r < tch; ++r)
                    for (int c = 0; c < tcw; ++c) {
                        CHECK((int)rU.at(cs[tc] / 2 + c, rs[tr] / 2 + r) ==
                              (int)standalone[(std::size_t)t]
                                   .reconU[(std::size_t)r * tcw + c]);
                        CHECK((int)rV.at(cs[tc] / 2 + c, rs[tr] / 2 + r) ==
                              (int)standalone[(std::size_t)t]
                                   .reconV[(std::size_t)r * tcw + c]);
                    }
            }
        }
        CHECK(leafSum == frameLeaves);
    }
}
