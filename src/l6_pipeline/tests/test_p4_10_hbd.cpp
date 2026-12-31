// P4-10a: 10-bit 4:2:0 keyframe walk (pipeline::encodeFrameKeyframeGridHbd10Q).
// The committed 128x128 artifact's source pattern is re-encoded here and the
// 16-bit recon must be byte-identical to the committed recon raw
// (keyframe_10bit_128_recon.raw, 49,152 B = Y 32,768 + U 8,192 + V 8,192).
// The decode gate in tools/conformance_matrix.ps1 (ffmpeg libdav1d + libaom
// -pix_fmt yuv420p10le) is the independent arbiter that decoded == recon.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <entropy.h>
#include <pipeline.h>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

constexpr int kW = 128, kH = 128;
constexpr int kCw = kW / 2, kCh = kH / 2;

std::vector<std::uint16_t> artifactY() {
    std::vector<std::uint16_t> y((std::size_t)kW * kH);
    for (int r = 0; r < kH; ++r)
        for (int c = 0; c < kW; ++c)
            y[(std::size_t)r * kW + c] = (std::uint16_t)((c * 7 + r * 11 + 64) & 1023);
    return y;
}
std::vector<std::uint16_t> artifactU() {
    std::vector<std::uint16_t> u((std::size_t)kCw * kCh);
    for (int r = 0; r < kCh; ++r)
        for (int c = 0; c < kCw; ++c)
            u[(std::size_t)r * kCw + c] = (std::uint16_t)((c * 13 + r * 5 + 200) & 1023);
    return u;
}
std::vector<std::uint16_t> artifactV() {
    std::vector<std::uint16_t> u = artifactU();
    std::vector<std::uint16_t> v(u.size());
    for (std::size_t i = 0; i < u.size(); ++i) v[i] = (std::uint16_t)(1023 - u[i]);
    return v;
}

struct Run {
    std::vector<std::uint8_t> tile;
    std::vector<std::uint16_t> recY, recU, recV;
};

Run runTiles(const std::vector<std::uint16_t>& y, const std::vector<std::uint16_t>& u,
             const std::vector<std::uint16_t>& v, int qindex) {
    Run r;
    r.recY.assign((std::size_t)kW * kH, 0);
    r.recU.assign((std::size_t)kCw * kCh, 0);
    r.recV.assign((std::size_t)kCw * kCh, 0);
    r.tile.assign((std::size_t)kW * kH * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = r.tile.data();
    pipeline::encodeFrameKeyframeGridHbd10Q(y.data(), r.recY.data(), u.data(), v.data(),
                                            r.recU.data(), r.recV.data(), kW, kH, qindex, &w,
                                            &fc, &naY, &naU, &naV);
    r.tile.resize((std::size_t)w.pos);
    return r;
}

std::vector<std::uint8_t> leBytes(const std::vector<std::uint16_t>& y,
                                  const std::vector<std::uint16_t>& u,
                                  const std::vector<std::uint16_t>& v) {
    std::vector<std::uint8_t> b;
    b.reserve((y.size() + u.size() + v.size()) * 2);
    for (std::uint16_t s : y) {
        b.push_back((std::uint8_t)(s & 0xFF));
        b.push_back((std::uint8_t)(s >> 8));
    }
    for (std::uint16_t s : u) {
        b.push_back((std::uint8_t)(s & 0xFF));
        b.push_back((std::uint8_t)(s >> 8));
    }
    for (std::uint16_t s : v) {
        b.push_back((std::uint8_t)(s & 0xFF));
        b.push_back((std::uint8_t)(s >> 8));
    }
    return b;
}

}  // namespace

TEST_CASE("P4-10: HBD keyframe geometry gate (generic keyframe grid)") {
    CHECK(pipeline::keyframeHbdGeometryValid(64, 64));
    CHECK(pipeline::keyframeHbdGeometryValid(128, 128));
    CHECK(pipeline::keyframeHbdGeometryValid(192, 128));
    CHECK(pipeline::keyframeHbdGeometryValid(4096, 4096));
    CHECK(pipeline::keyframeHbdGeometryValid(128, 64));
    CHECK(pipeline::keyframeHbdGeometryValid(176, 144));
    CHECK(pipeline::keyframeHbdGeometryValid(128, 32));
    CHECK(pipeline::keyframeHbdGeometryValid(72, 64));
    CHECK(pipeline::keyframeHbdGeometryValid(24, 24));
    CHECK(pipeline::keyframeHbdGeometryValid(48, 48));
    CHECK_FALSE(pipeline::keyframeHbdGeometryValid(0, 0));
}

TEST_CASE("P4-10: partial-edge 10-bit keyframe walk is deterministic and bounded") {
    const int W = 176, H = 144, cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> y((std::size_t)W * H), u((std::size_t)cw * ch),
        v((std::size_t)cw * ch);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c)
            y[(std::size_t)r * W + c] = (std::uint16_t)((c * 7 + r * 11 + 64) & 1023);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            u[(std::size_t)r * cw + c] = (std::uint16_t)((c * 13 + r * 5 + 200) & 1023);
            v[(std::size_t)r * cw + c] = (std::uint16_t)(1023 - u[(std::size_t)r * cw + c]);
        }
    auto run = [&](std::vector<std::uint16_t>* recY, std::vector<std::uint16_t>* recU,
                    std::vector<std::uint16_t>* recV) {
        recY->assign((std::size_t)W * H, 0);
        recU->assign((std::size_t)cw * ch, 0);
        recV->assign((std::size_t)cw * ch, 0);
        std::vector<std::uint8_t> tile((std::size_t)W * H * 8 + 65536, 0);
        entropy::AomWriter w{};
        entropy::EcFrameContext fc{};
        entropy::DcSignLevelCoeffNaWide naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        w.ec.buf = tile.data();
        pipeline::encodeFrameKeyframeGridHbd10Q(
            y.data(), recY->data(), u.data(), v.data(), recU->data(), recV->data(), W, H, 100,
            &w, &fc, &naY, &naU, &naV);
        tile.resize((std::size_t)w.pos);
        return tile;
    };
    std::vector<std::uint16_t> ry1, ru1, rv1, ry2, ru2, rv2;
    const std::vector<std::uint8_t> t1 = run(&ry1, &ru1, &rv1);
    const std::vector<std::uint8_t> t2 = run(&ry2, &ru2, &rv2);
    REQUIRE(t1.size() > 0u);
    CHECK(t1 == t2);
    for (std::uint16_t s : ry1) CHECK(s <= 1023);
    for (std::uint16_t s : ru1) CHECK(s <= 1023);
    for (std::uint16_t s : rv1) CHECK(s <= 1023);
    CHECK(ry1 != std::vector<std::uint16_t>((std::size_t)W * H, 0));
}

TEST_CASE("P4-10: 10-bit flat-512 input reconstructs exactly (DC fallback 512, eob 0)") {
    std::vector<std::uint16_t> y((std::size_t)kW * kH, 512);
    std::vector<std::uint16_t> u((std::size_t)kCw * kCh, 512);
    std::vector<std::uint16_t> v((std::size_t)kCw * kCh, 512);
    const Run r = runTiles(y, u, v, 100);
    REQUIRE(r.tile.size() > 0u);
    for (std::size_t i = 0; i < r.recY.size(); ++i) CHECK_EQ((int)r.recY[i], 512);
    for (std::size_t i = 0; i < r.recU.size(); ++i) CHECK_EQ((int)r.recU[i], 512);
    for (std::size_t i = 0; i < r.recV.size(); ++i) CHECK_EQ((int)r.recV[i], 512);
    REQUIRE(r.recY.size() == y.size());
    for (std::size_t i = 0; i < y.size(); ++i) CHECK_EQ((int)r.recY[i], (int)y[i]);
}

TEST_CASE("P4-10: 10-bit 128x128 artifact-source walk recon == committed recon raw") {
    const std::vector<std::uint16_t> y = artifactY();
    const std::vector<std::uint16_t> u = artifactU();
    const std::vector<std::uint16_t> v = artifactV();
    const Run r = runTiles(y, u, v, 100);
    REQUIRE(r.tile.size() > 0u);
    // Deterministic: a second run on the same source is byte-identical.
    const Run r2 = runTiles(y, u, v, 100);
    REQUIRE(r.tile.size() == r2.tile.size());
    for (std::size_t i = 0; i < r.tile.size(); ++i) CHECK_EQ((int)r.tile[i], (int)r2.tile[i]);
    std::vector<std::uint8_t> got;
    got.reserve((y.size() + u.size() + v.size()) * 2);
    {
        const std::vector<std::uint8_t> yuv = leBytes(r.recY, r.recU, r.recV);
        got = yuv;
    }
    REQUIRE(got.size() == 49152u);
    std::ifstream f(std::string(REPO_ROOT) +
                    "/src/l8_bitstream/tests/goldens/keyframe_10bit_128_recon.raw",
                    std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "keyframe_10bit_128_recon.raw missing");
    std::vector<std::uint8_t> want((std::istreambuf_iterator<char>(f)),
                                   std::istreambuf_iterator<char>());
    REQUIRE(want.size() == got.size());
    for (std::size_t i = 0; i < want.size(); ++i) CHECK_EQ((int)got[i], (int)want[i]);
    // Lossy q100: the recon differs from the source (not a lossless alias),
    // and every sample stays inside the 10-bit range.
    const std::vector<std::uint8_t> src = leBytes(y, u, v);
    int srcDiffs = 0;
    for (std::size_t i = 0; i < src.size(); ++i)
        if (src[i] != got[i]) ++srcDiffs;
    CHECK(srcDiffs > 0);
    for (std::uint16_t s : r.recY) CHECK(s <= 1023);
    for (std::uint16_t s : r.recU) CHECK(s <= 1023);
    for (std::uint16_t s : r.recV) CHECK(s <= 1023);
}

TEST_CASE("P4-10: 10-bit lossless keyframe walk reconstructs exactly") {
    struct Cell {
        int W;
        int H;
    };
    static const Cell cells[] = {{64, 64}, {128, 64}, {176, 144}};
    for (const Cell& c : cells) {
        CAPTURE(c.W);
        CAPTURE(c.H);
        const int cw = c.W / 2, ch = c.H / 2;
        std::vector<std::uint16_t> y((std::size_t)c.W * c.H);
        std::vector<std::uint16_t> u((std::size_t)cw * ch);
        std::vector<std::uint16_t> v((std::size_t)cw * ch);
        for (int r = 0; r < c.H; ++r)
            for (int col = 0; col < c.W; ++col)
                y[(std::size_t)r * c.W + col] =
                    (std::uint16_t)((col * 7 + r * 11 + 64) & 1023);
        for (int r = 0; r < ch; ++r)
            for (int col = 0; col < cw; ++col) {
                u[(std::size_t)r * cw + col] =
                    (std::uint16_t)((col * 13 + r * 5 + 200) & 1023);
                v[(std::size_t)r * cw + col] =
                    (std::uint16_t)(1023 - u[(std::size_t)r * cw + col]);
            }
        std::vector<std::uint16_t> ry((std::size_t)c.W * c.H, 0);
        std::vector<std::uint16_t> ru((std::size_t)cw * ch, 0);
        std::vector<std::uint16_t> rv((std::size_t)cw * ch, 0);
        std::vector<std::uint8_t> tile((std::size_t)c.W * c.H * 8 + 65536, 0);
        entropy::AomWriter w{};
        entropy::EcFrameContext fc{};
        entropy::DcSignLevelCoeffNaWide naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        w.ec.buf = tile.data();
        pipeline::encodeFrameKeyframeGridHbd10Q(
            y.data(), ry.data(), u.data(), v.data(), ru.data(), rv.data(), c.W, c.H, 0,
            &w, &fc, &naY, &naU, &naV);
        REQUIRE(w.pos > 0);
        for (std::size_t i = 0; i < y.size(); ++i) CHECK_EQ((int)ry[i], (int)y[i]);
        for (std::size_t i = 0; i < u.size(); ++i) {
            CHECK_EQ((int)ru[i], (int)u[i]);
            CHECK_EQ((int)rv[i], (int)v[i]);
        }
    }
}
