// P4-10a: 10-bit 4:2:0 keyframe walk (pipeline::encodeFrameKeyframeGridHbd10Q).
// The committed 128x128 artifact's source pattern is re-encoded here and the
// 16-bit recon must be byte-identical to the committed recon raw
// (keyframe_10bit_128_recon.raw, 49,152 B = Y 32,768 + U 8,192 + V 8,192).
// The decode gate in tools/conformance_matrix.ps1 (ffmpeg libdav1d + libaom
// -pix_fmt yuv420p10le) is the independent arbiter that decoded == recon.
#include <doctest.h>

#include <cmath>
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

// P3-7b: HBD keyframe intra TXT test runs. A single 16x16 leaf (4:2:0) or a
// single 8x8 leaf (mono) keeps the read-back oracle compact while exercising
// the full partition chain and the luma tx-type symbol.
struct TxtRun {
    int W = 0, H = 0, cw = 0, ch = 0;
    bool mono = false;
    std::vector<std::uint16_t> recY, recU, recV;
    std::vector<std::uint8_t> tile;
    entropy::EcFrameContext fc{};
};

TxtRun runTxt(int W, int H, bool mono, const std::vector<std::uint16_t>& y,
              const std::vector<std::uint16_t>& u, const std::vector<std::uint16_t>& v,
              int qindex) {
    TxtRun r;
    r.W = W;
    r.H = H;
    r.mono = mono;
    r.cw = mono ? 0 : W / 2;
    r.ch = mono ? 0 : H / 2;
    r.recY.assign((std::size_t)W * H, 0);
    if (!mono) {
        r.recU.assign((std::size_t)r.cw * r.ch, 0);
        r.recV.assign((std::size_t)r.cw * r.ch, 0);
    }
    r.tile.assign((std::size_t)W * H * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = r.tile.data();
    pipeline::encodeFrameKeyframeGridHbd10Q(
        y.data(), r.recY.data(), mono ? nullptr : u.data(), mono ? nullptr : v.data(),
        mono ? nullptr : r.recU.data(), mono ? nullptr : r.recV.data(), W, H, qindex, &w, &fc,
        &naY, &naU, &naV, mono ? 1 : 0, nullptr, 0, 0, 10);
    r.tile.resize((std::size_t)w.pos);
    r.fc = fc;
    return r;
}

entropy::TxType readTxtTile16x16(const TxtRun& r) {
    entropy::AomReader rd{};
    entropy::EcFrameContext fcR{};
    entropy::initDefaultEcFrameContext(&fcR, 100);
    REQUIRE(entropy::odEcReaderInit(&rd, r.tile.data(), (int)r.tile.size()) == 0);
    rd.allow_update_cdf = 1;
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    std::int16_t scan16[256], scan8[64];
    transforms::defaultScan16x16(scan16);
    transforms::defaultScan8x8(scan8);
    std::uint8_t pAbove[1024], pLeft[1024];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    // Forced tree 64 -> 32 -> 16 at the origin: two symbol-less SPLITs, then a
    // full NONE at BLOCK_16X16.
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_64X64, 0, 0, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_SPLIT);
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_32X32, 0, 0, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_SPLIT);
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_16X16, 1, 1, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_NONE);
    CHECK(entropy::readSkip(&rd, &fcR, 0) == 0);
    int topCtx = 0, leftCtx = 0, angle = 0;
    entropy::getKfYModeCtx(0, static_cast<int>(entropy::DC_PRED), 0,
                           static_cast<int>(entropy::DC_PRED), &topCtx, &leftCtx);
    CHECK(entropy::readKfLumaMode(&rd, &fcR, entropy::BLOCK_16X16, topCtx, leftCtx, &angle) ==
          entropy::DC_PRED);
    CHECK(angle == 0);
    CHECK(entropy::readUvMode(&rd, &fcR, 1, entropy::DC_PRED) == entropy::UV_DC_PRED);
    CHECK(entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                      static_cast<std::uint32_t>(entropy::DC_PRED)) == 1);
    CHECK(entropy::odEcReadSymbol(&rd, fcR.filter_intra_cdfs[entropy::BLOCK_16X16], 2) == 0);
    entropy::TxType tt = entropy::DCT_DCT;
    std::int32_t rl[1024] = {0};
    (void)entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan16, entropy::TX_16X16,
                                   entropy::BLOCK_16X16, 0, 0, 1, entropy::DC_PRED,
                                   entropy::COMPONENT_LUMA, 100, &tt, 0, r.W / 4, r.H / 4);
    // 4:2:0 chroma at a 16x16 leaf: TX_8X8 BLOCK_8X8 U then V at (0,0).
    for (int comp = 0; comp < 2; ++comp) {
        std::int32_t rc[1024] = {0};
        (void)entropy::readBlockCoeffs(&rd, &fcR, comp ? &naV : &naU, rc, scan8,
                                       entropy::TX_8X8, entropy::BLOCK_8X8, 0, 0, 1,
                                       entropy::DC_PRED, entropy::COMPONENT_CHROMA, 100,
                                       nullptr, 0, r.cw / 4, r.ch / 4);
    }
    CHECK(entropy::ecFrameCdfsEqual(&r.fc, &fcR) == 1);
    const int tell = entropy::odEcDecTell(&rd.ec);
    CHECK(tell <= (int)r.tile.size() * 8);
    CHECK(tell >= (int)r.tile.size() * 8 - 64);
    return tt;
}

entropy::TxType readTxtTile8x8Mono(const TxtRun& r) {
    entropy::AomReader rd{};
    entropy::EcFrameContext fcR{};
    entropy::initDefaultEcFrameContext(&fcR, 100);
    REQUIRE(entropy::odEcReaderInit(&rd, r.tile.data(), (int)r.tile.size()) == 0);
    rd.allow_update_cdf = 1;
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    std::int16_t scan8[64];
    transforms::defaultScan8x8(scan8);
    std::uint8_t pAbove[1024], pLeft[1024];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    // Forced tree 64 -> 32 -> 16 -> 8 at the origin: three symbol-less SPLITs,
    // then a full NONE at BLOCK_8X8.
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_64X64, 0, 0, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_SPLIT);
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_32X32, 0, 0, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_SPLIT);
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_16X16, 0, 0, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_SPLIT);
    CHECK(entropy::readPartition(&rd, &fcR, entropy::BLOCK_8X8, 1, 1, pAbove[0], pLeft[0]) ==
          entropy::PARTITION_NONE);
    CHECK(entropy::readSkip(&rd, &fcR, 0) == 0);
    int topCtx = 0, leftCtx = 0, angle = 0;
    entropy::getKfYModeCtx(0, static_cast<int>(entropy::DC_PRED), 0,
                           static_cast<int>(entropy::DC_PRED), &topCtx, &leftCtx);
    CHECK(entropy::readKfLumaMode(&rd, &fcR, entropy::BLOCK_8X8, topCtx, leftCtx, &angle) ==
          entropy::DC_PRED);
    CHECK(angle == 0);
    CHECK(entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                      static_cast<std::uint32_t>(entropy::DC_PRED)) == 1);
    CHECK(entropy::odEcReadSymbol(&rd, fcR.filter_intra_cdfs[entropy::BLOCK_8X8], 2) == 0);
    entropy::TxType tt = entropy::DCT_DCT;
    std::int32_t rl[1024] = {0};
    (void)entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan8, entropy::TX_8X8,
                                   entropy::BLOCK_8X8, 0, 0, 1, entropy::DC_PRED,
                                   entropy::COMPONENT_LUMA, 100, &tt, 0, r.W / 4, r.H / 4);
    CHECK(entropy::ecFrameCdfsEqual(&r.fc, &fcR) == 1);
    const int tell = entropy::odEcDecTell(&rd.ec);
    CHECK(tell <= (int)r.tile.size() * 8);
    CHECK(tell >= (int)r.tile.size() * 8 - 64);
    return tt;
}

void fillCosineBump10(std::vector<std::uint16_t>& y, int W, int px, int py, int B) {
    const double kPi = 3.14159265358979323846;
    for (int r = 0; r < B; ++r) {
        for (int c = 0; c < B; ++c) {
            const double v =
                512.0 + 240.0 * std::cos(kPi * (c + 0.5) / B) * std::cos(kPi * (r + 0.5) / B);
            y[(std::size_t)(py + r) * W + px + c] = static_cast<std::uint16_t>(std::lround(v));
        }
    }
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

TEST_CASE("P3-7b: HBD keyframe 16x16 leaf luma runs intra TXT and selects IDTX for a corner impulse") {
    std::vector<std::uint16_t> y(16 * 16, 512);
    y[0] = 992;  // +480 impulse at the leaf origin
    std::vector<std::uint16_t> u(8 * 8), v(8 * 8);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            u[r * 8 + c] = (std::uint16_t)((c * 13 + r * 5 + 200) & 1023);
            v[r * 8 + c] = (std::uint16_t)(1023 - u[r * 8 + c]);
        }
    TxtRun r = runTxt(16, 16, false, y, u, v, 100);
    REQUIRE(r.tile.size() > 0u);
    CHECK(readTxtTile16x16(r) == entropy::IDTX);
    CHECK(r.recY[0] > 900);
    CHECK(r.recY[0] != 512);
}

TEST_CASE("P3-7b: HBD keyframe 16x16 leaf luma keeps DCT_DCT on a smooth cosine residual") {
    std::vector<std::uint16_t> y(16 * 16, 512);
    fillCosineBump10(y, 16, 0, 0, 16);
    std::vector<std::uint16_t> u(8 * 8), v(8 * 8);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            u[r * 8 + c] = (std::uint16_t)((c * 13 + r * 5 + 200) & 1023);
            v[r * 8 + c] = (std::uint16_t)(1023 - u[r * 8 + c]);
        }
    TxtRun r = runTxt(16, 16, false, y, u, v, 100);
    REQUIRE(r.tile.size() > 0u);
    CHECK(readTxtTile16x16(r) == entropy::DCT_DCT);
    int diff = 0;
    for (std::uint16_t s : r.recY) diff += (s != 512) ? 1 : 0;
    CHECK(diff > 0);
}

TEST_CASE("P3-7b: HBD keyframe 8x8 leaf luma runs intra TXT and selects IDTX for a corner impulse") {
    std::vector<std::uint16_t> y(8 * 8, 512);
    y[0] = 992;  // +480 impulse at the leaf origin
    const std::vector<std::uint16_t> empty;
    TxtRun r = runTxt(8, 8, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    CHECK(readTxtTile8x8Mono(r) == entropy::IDTX);
    CHECK(r.recY[0] > 900);
    CHECK(r.recY[0] != 512);
}

TEST_CASE("P3-7b: HBD keyframe 8x8 leaf luma keeps DCT_DCT on a smooth cosine residual") {
    std::vector<std::uint16_t> y(8 * 8, 512);
    fillCosineBump10(y, 8, 0, 0, 8);
    const std::vector<std::uint16_t> empty;
    TxtRun r = runTxt(8, 8, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    CHECK(readTxtTile8x8Mono(r) == entropy::DCT_DCT);
    int diff = 0;
    for (std::uint16_t s : r.recY) diff += (s != 512) ? 1 : 0;
    CHECK(diff > 0);
}
