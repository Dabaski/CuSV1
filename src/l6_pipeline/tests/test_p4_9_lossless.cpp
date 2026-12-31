// P4-9: lossless WHT / keyframe walk tests.
//   1. expected_p4lossless.txt WHT rows: pipeline::losslessTx4x4 /
//      losslessRecon4x4 against the independent reference walk in
//      tools/golden_gen/composition.c (svtd_p4lossless_drive): zero residual
//      (eob 0), eob==1 iwht4x4_1 arm, negative/full-range blocks.
//   2. Lossless keyframe walk (64x64 / 128x128 4:2:0, 64x64 mono): the
//      encoder recon equals the source exactly on every Y/U/V sample, and
//      the geometry gate accepts full-SB multiples of 64 only.
// The real decoder proof is the artifact decode gate (ffmpeg libdav1d +
// libaom-av1, 0 differing vs source) in tools/conformance_matrix.ps1.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "pipeline.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::uint8_t srcY(int x, int y) { return (std::uint8_t)((x * 3 + y * 5 + 11) & 0xff); }
std::uint8_t srcU(int x, int y) { return (std::uint8_t)((x * 7 + y * 3 + 29) & 0xff); }
std::uint8_t srcV(int x, int y) { return (std::uint8_t)(255 - srcU(x, y)); }

struct LosslessOut {
    int W = 0, H = 0;
    std::vector<std::uint8_t> reconY, reconU, reconV;
    std::vector<std::uint8_t> srcY, srcU, srcV;
    std::vector<std::uint8_t> tile;
};

LosslessOut runLossless(int W, int H, bool monochrome) {
    LosslessOut o;
    o.W = W;
    o.H = H;
    const int cw = W / 2, ch = H / 2;
    pixels::Plane sY(W, H, 8), rY(W, H, 8);
    pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    o.srcY.resize((std::size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            sY.at(x, y) = srcY(x, y);
            o.srcY[(std::size_t)y * W + x] = srcY(x, y);
        }
    if (!monochrome) {
        o.srcU.resize((std::size_t)cw * ch);
        o.srcV.resize((std::size_t)cw * ch);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                sU.at(x, y) = srcU(x, y);
                sV.at(x, y) = srcV(x, y);
                o.srcU[(std::size_t)y * cw + x] = srcU(x, y);
                o.srcV[(std::size_t)y * cw + x] = srcV(x, y);
            }
    }
    std::vector<std::uint8_t> tile((std::size_t)W * H * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameKeyframeGridQ(sY, sU, sV, rY, rU, rV, nullptr, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, 0, &w, &fc, &naY, &naU, &naV,
                                       monochrome ? 1 : 0, 1);
    REQUIRE(w.pos > 0);
    tile.resize((std::size_t)w.pos);
    o.tile = std::move(tile);
    o.reconY.resize((std::size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) o.reconY[(std::size_t)y * W + x] = rY.at(x, y);
    if (!monochrome) {
        o.reconU.resize((std::size_t)cw * ch);
        o.reconV.resize((std::size_t)cw * ch);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                o.reconU[(std::size_t)y * cw + x] = rU.at(x, y);
                o.reconV[(std::size_t)y * cw + x] = rV.at(x, y);
            }
    }
    return o;
}

int diffBytes(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    if (a.size() != b.size()) return -1;
    int d = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i] != b[i]) ++d;
    return d;
}

}  // namespace

TEST_CASE("P4-9: WHT/quant/recon rows replay expected_p4lossless.txt") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4lossless.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4lossless.txt missing: " << path);
    int rows = 0;
    int eob1Rows = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string id;
        ss >> id;
        if (id.rfind("wht4x4_", 0) != 0) continue;
        CAPTURE(id);
        std::int16_t src[16], pred[16], residual[16];
        std::int32_t wantLevels[16], gotLevels[16];
        std::uint8_t wantRecon[16], gotRecon[16], pred8[16];
        int wantEob = 0;
        for (int i = 0; i < 16; ++i) {
            int v = 0;
            ss >> v;
            src[i] = (std::int16_t)v;
        }
        for (int i = 0; i < 16; ++i) {
            int v = 0;
            ss >> v;
            pred[i] = (std::int16_t)v;
            pred8[i] = (std::uint8_t)v;
        }
        for (int i = 0; i < 16; ++i) ss >> wantLevels[i];
        ss >> wantEob;
        for (int i = 0; i < 16; ++i) {
            int v = 0;
            ss >> v;
            wantRecon[i] = (std::uint8_t)v;
        }
        REQUIRE(!ss.fail());
        for (int i = 0; i < 16; ++i) residual[i] = (std::int16_t)(src[i] - pred[i]);
        const int eob = pipeline::losslessTx4x4(residual, gotLevels);
        CHECK(eob == wantEob);
        for (int i = 0; i < 16; ++i) {
            CHECK(gotLevels[i] == wantLevels[i]);
            if (gotLevels[i] != wantLevels[i]) break;
        }
        pipeline::losslessRecon4x4(gotLevels, eob, pred8, gotRecon);
        for (int i = 0; i < 16; ++i) {
            CHECK((int)gotRecon[i] == (int)wantRecon[i]);
            if (gotRecon[i] != wantRecon[i]) break;
        }
        // Reconstruction must equal the source block exactly (lossless).
        for (int i = 0; i < 16; ++i) CHECK((int)gotRecon[i] == (int)src[i]);
        if (wantEob == 1) ++eob1Rows;
        ++rows;
    }
    CHECK(rows == 8);
    CHECK(eob1Rows == 1);
}

TEST_CASE("P4-9: lossless keyframe walk recon equals source exactly") {
    struct Cell {
        int W, H;
        bool mono;
    };
    static const Cell cells[] = {{64, 64, false}, {128, 128, false}, {64, 64, true}};
    for (const Cell& c : cells) {
        CAPTURE(c.W);
        CAPTURE(c.H);
        CAPTURE(c.mono);
        REQUIRE(pipeline::keyframeLosslessGeometryValid(c.W, c.H));
        const LosslessOut o = runLossless(c.W, c.H, c.mono);
        CHECK(o.tile.size() > 0);
        CHECK(diffBytes(o.reconY, o.srcY) == 0);
        if (!c.mono) {
            CHECK(diffBytes(o.reconU, o.srcU) == 0);
            CHECK(diffBytes(o.reconV, o.srcV) == 0);
        }
    }
}

TEST_CASE("P4-9: lossless geometry gate is the generic keyframe grid surface") {
    CHECK(pipeline::keyframeLosslessGeometryValid(64, 64));
    CHECK(pipeline::keyframeLosslessGeometryValid(128, 128));
    CHECK(pipeline::keyframeLosslessGeometryValid(128, 64));
    CHECK(pipeline::keyframeLosslessGeometryValid(192, 128));
    CHECK(pipeline::keyframeLosslessGeometryValid(256, 128));
    CHECK(pipeline::keyframeLosslessGeometryValid(16, 16));
    CHECK(pipeline::keyframeLosslessGeometryValid(48, 48));
CHECK(pipeline::keyframeLosslessGeometryValid(176, 144));
CHECK(pipeline::keyframeLosslessGeometryValid(64, 96));
CHECK(pipeline::keyframeLosslessGeometryValid(72, 64));
CHECK(pipeline::keyframeLosslessGeometryValid(88, 64));
CHECK(pipeline::keyframeLosslessGeometryValid(64, 72));
CHECK(pipeline::keyframeLosslessGeometryValid(24, 24));
CHECK(pipeline::keyframeLosslessGeometryValid(152, 88));
// Lossy grids still require full 16x16 leaves.
CHECK_FALSE(pipeline::keyframeGridGeometryValid(72, 64, nullptr));
CHECK_FALSE(pipeline::keyframeGridGeometryValid(24, 24, nullptr));
CHECK_FALSE(pipeline::keyframeLosslessGeometryValid(0, 64));
    CHECK_FALSE(pipeline::keyframeLosslessGeometryValid(4096 + 64, 64));
}

TEST_CASE("P4-9: partial-edge lossless keyframe walk reconstructs exactly") {
    struct Cell {
        int W, H;
        bool mono;
    };
    static const Cell cells[] = {
        {16, 16, false}, {16, 16, true}, {40, 48, false}, {48, 48, false},
        {80, 64, true},  {176, 144, false}, {176, 144, true},
    };
    for (const Cell& c : cells) {
        CAPTURE(c.W);
        CAPTURE(c.H);
        CAPTURE(c.mono);
        REQUIRE(pipeline::keyframeLosslessGeometryValid(c.W, c.H));
        const LosslessOut o = runLossless(c.W, c.H, c.mono);
        CHECK(o.tile.size() > 0);
        CHECK(diffBytes(o.reconY, o.srcY) == 0);
        if (!c.mono) {
            CHECK(diffBytes(o.reconU, o.srcU) == 0);
            CHECK(diffBytes(o.reconV, o.srcV) == 0);
        }
    }
}
