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
              int qindex, int bd = 10) {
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
        &naY, &naU, &naV, mono ? 1 : 0, nullptr, 0, 0, bd);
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
    entropy::FilterIntraMode fi = entropy::FILTER_INTRA_MODES;
    const int fiFlag = entropy::readFilterIntra(&rd, &fcR, entropy::BLOCK_16X16, &fi);
    CHECK(fiFlag == (fi != entropy::FILTER_INTRA_MODES ? 1 : 0));
    const int intraDir = (fi != entropy::FILTER_INTRA_MODES)
                             ? static_cast<int>(l16_rdo::fimodeToIntradir[(int)fi])
                             : static_cast<int>(entropy::DC_PRED);
    entropy::TxType tt = entropy::DCT_DCT;
    std::int32_t rl[1024] = {0};
    (void)entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan16, entropy::TX_16X16,
                                   entropy::BLOCK_16X16, 0, 0, 1,
                                   static_cast<entropy::PredictionMode>(intraDir),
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

// P3-8c/P3-8d: independent l7 read-back of a monochrome HBD keyframe tile
// (forced tree derived from r.W x r.H: e.g. 72x72 has leaf 0 the 64x64 at
// (0,0), leaves 1..8 the x=64 8x8 column, leaves 9..16 the y=64 8x8 row and
// leaf 17 the (64,64) 8x8 leaf; 80x80 has leaf 0 the 64x64 at (0,0), leaves
// 1..4 the x=64 16x16 column, leaves 5..8 the y=64 16x16 row and leaf 9 the
// (64,64) 16x16 leaf). Reads every luma mode/angle, maintains the above/left
// mode contexts and checks the full CDF state; chroma is absent in monochrome
// mode.
struct ModeTileRead {
    std::vector<int> modes, angles;
    std::vector<int> fis, eobs;
    std::vector<entropy::TxType> types;
};

ModeTileRead readHbdModeTileMono(const TxtRun& r, int expectedLeaves) {
    ModeTileRead out;
    entropy::AomReader rd{};
    entropy::EcFrameContext fcR{};
    entropy::initDefaultEcFrameContext(&fcR, 100);
    REQUIRE(entropy::odEcReaderInit(&rd, r.tile.data(), (int)r.tile.size()) == 0);
    rd.allow_update_cdf = 1;
    entropy::DcSignLevelCoeffNaWide naY;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::int16_t scan32[1024], scan16[256], scan8[64];
    transforms::defaultScan32x32(scan32);
    transforms::defaultScan16x16(scan16);
    transforms::defaultScan8x8(scan8);
    std::uint8_t pAbove[1024], pLeft[1024];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    std::uint8_t modeAbove[1024], modeLeft[1024];
    std::memset(modeAbove, static_cast<int>(entropy::DC_PRED), sizeof(modeAbove));
    std::memset(modeLeft, static_cast<int>(entropy::DC_PRED), sizeof(modeLeft));
    int leafIdx = 0;
    auto node = [&](auto&& self, int px, int py, int size) -> void {
        if (px >= r.W || py >= r.H) return;
        const int half = size / 2;
        const int hasRows = (py + half) < r.H ? 1 : 0;
        const int hasCols = (px + half) < r.W ? 1 : 0;
        const int miRow = py / 4, miCol = px / 4;
        const entropy::BlockSize bs = (size == 64)   ? entropy::BLOCK_64X64
                                      : (size == 32) ? entropy::BLOCK_32X32
                                      : (size == 16) ? entropy::BLOCK_16X16
                                                     : entropy::BLOCK_8X8;
        const bool leafHere = (size == 64 && hasRows && hasCols) ||
                              (size == 16 && hasRows && hasCols) || size == 8;
        const entropy::PartitionType want =
            leafHere ? entropy::PARTITION_NONE : entropy::PARTITION_SPLIT;
        CAPTURE(px);
        CAPTURE(py);
        CAPTURE(size);
        CHECK(entropy::readPartition(&rd, &fcR, bs, hasRows, hasCols, pAbove[miCol],
                                     pLeft[miRow]) == want);
        if (!leafHere) {
            for (int i = 0; i < 4; ++i) {
                const int cx = px + (i & 1) * half;
                const int cy = py + (i >> 1) * half;
                if (cx >= r.W || cy >= r.H) continue;
                self(self, cx, cy, half);
            }
            return;
        }
        entropy::updatePartitionContextFull(pAbove, pLeft, miRow, miCol, bs);
        CHECK(entropy::readSkip(&rd, &fcR, 0) == 0);
        const bool hasTop = py > 0;
        const bool hasLeft = px > 0;
        const int aboveMode = hasTop ? modeAbove[miCol] : static_cast<int>(entropy::DC_PRED);
        const int leftMode = hasLeft ? modeLeft[miRow] : static_cast<int>(entropy::DC_PRED);
        int topCtx = 0, leftCtx = 0, angle = 0;
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                               &leftCtx);
        const int mode = static_cast<int>(
            entropy::readKfLumaMode(&rd, &fcR, bs, topCtx, leftCtx, &angle));
        out.modes.push_back(mode);
        out.angles.push_back(angle);
        const int bwMi = size / 4, bhMi = size / 4;
        for (int rr = 0; rr < bhMi; ++rr)
            for (int cc = 0; cc < bwMi; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(mode);
            }
        int fiMode = static_cast<int>(entropy::FILTER_INTRA_MODES);
        if (size == 16 || size == 8) {
            const entropy::BlockSize fbs = (size == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
            if (entropy::filterIntraAllowed(1, fbs, 0, static_cast<std::uint32_t>(mode))) {
                entropy::FilterIntraMode fi = entropy::FILTER_INTRA_MODES;
                const int fiFlag = entropy::readFilterIntra(&rd, &fcR, fbs, &fi);
                CHECK(fiFlag == (fi != entropy::FILTER_INTRA_MODES ? 1 : 0));
                fiMode = static_cast<int>(fi);
                if (fiMode != static_cast<int>(entropy::FILTER_INTRA_MODES)) {
                    CHECK(mode == static_cast<int>(entropy::DC_PRED));
                    CHECK(angle == 0);
                }
            }
        }
        out.fis.push_back(fiMode);
        const int intraDir =
            (fiMode != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? static_cast<int>(l16_rdo::fimodeToIntradir[fiMode])
                : mode;
        std::int32_t rl[1024] = {0};
        entropy::TxType ttRead = entropy::DCT_DCT;
        int eobRead = 0;
        if (size == 64) {
            eobRead = entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan32, entropy::TX_64X64,
                                               entropy::BLOCK_64X64, miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, 100, &ttRead, 0,
                                               r.W / 4, r.H / 4);
        } else if (size == 16) {
            eobRead = entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan16, entropy::TX_16X16,
                                               entropy::BLOCK_16X16, miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, 100, &ttRead, 0,
                                               r.W / 4, r.H / 4);
        } else {
            eobRead = entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan8, entropy::TX_8X8,
                                               entropy::BLOCK_8X8, miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, 100, &ttRead, 0,
                                               r.W / 4, r.H / 4);
        }
        out.eobs.push_back(eobRead);
        out.types.push_back(ttRead);
        ++leafIdx;
    };
    for (int sr = 0; sr < 2; ++sr)
        for (int sc = 0; sc < 2; ++sc) node(node, sc * 64, sr * 64, 64);
    CHECK(leafIdx == expectedLeaves);
    CHECK(entropy::ecFrameCdfsEqual(&r.fc, &fcR) == 1);
    const int tell = entropy::odEcDecTell(&rd.ec);
    CHECK(tell <= (int)r.tile.size() * 8);
    CHECK(tell >= (int)r.tile.size() * 8 - 64);
    return out;
}

// 72x72 10-bit monochrome mode-search source: flat 512 with the worked
// example at leaf 17 (64,64). Top-left 64x64 and leaf 17 at 720. V: the top
// neighbour strip (rows 56..64, cols 64..72) is 720 and the left strip
// (rows 64..72, cols 56..64) is 240; H swaps the two strips. The above-left
// pixel (63,63) stays 720 from the top-left block, so PAETH is pulled to the
// wrong edge while V_PRED/H_PRED copies the true edge.
std::vector<std::uint16_t> modeTile72(bool vertical) {
    std::vector<std::uint16_t> y((std::size_t)72 * 72, 512);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 72 + c] = 720;
    const std::uint16_t top = vertical ? 720 : 240;
    const std::uint16_t left = vertical ? 240 : 720;
    for (int r = 56; r < 64; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = top;
    for (int r = 64; r < 72; ++r)
        for (int c = 56; c < 64; ++c) y[(std::size_t)r * 72 + c] = left;
    for (int r = 64; r < 72; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = 720;
    return y;
}

// P3-8d: 80x80 10-bit monochrome mode-search source: flat 512 with the worked
// example at leaf 9, the 16x16 leaf at (64,64). Top-left 64x64 and leaf 9 at
// 720. The 16x16 block above the target (rows 48..64, cols 64..80) and the
// 16x16 block to its left (rows 64..80, cols 48..64) are the top/left
// neighbour strips: V sets the above strip to 720 and the left strip to 240;
// H swaps the two. The above-left pixel (63,63) stays 720 from the top-left
// block, so PAETH is pulled to the wrong edge while V_PRED/H_PRED copies the
// true edge.
std::vector<std::uint16_t> modeTile80(bool vertical) {
    std::vector<std::uint16_t> y((std::size_t)80 * 80, 512);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 80 + c] = 720;
    const std::uint16_t top = vertical ? 720 : 240;
    const std::uint16_t left = vertical ? 240 : 720;
    for (int r = 48; r < 64; ++r)
        for (int c = 64; c < 80; ++c) y[(std::size_t)r * 80 + c] = top;
    for (int r = 64; r < 80; ++r)
        for (int c = 48; c < 64; ++c) y[(std::size_t)r * 80 + c] = left;
    for (int r = 64; r < 80; ++r)
        for (int c = 64; c < 80; ++c) y[(std::size_t)r * 80 + c] = 720;
    return y;
}

// P3-8e: 128x128 10-bit monochrome mode-search source with four 64x64 leaves:
// leaf 0 (0,0), leaf 1 (64,0), leaf 2 (0,64) and the worked example at leaf 3
// (64,64). Leaf 0 is 720 throughout. V: leaf 1 (above the target) is 720 and
// leaf 2 (left of the target) is 240; H swaps them; the target leaf 3 is 720.
// The above-left pixel (63,63) stays 720 from leaf 0, so PAETH/DC are pulled
// to the wrong edge while V_PRED/H_PRED copies the true edge.
std::vector<std::uint16_t> modeTile128(bool vertical) {
    std::vector<std::uint16_t> y((std::size_t)128 * 128, 512);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = 720;
    const std::uint16_t top = vertical ? 720 : 240;
    const std::uint16_t left = vertical ? 240 : 720;
    for (int r = 0; r < 64; ++r)
        for (int c = 64; c < 128; ++c) y[(std::size_t)r * 128 + c] = top;
    for (int r = 64; r < 128; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = left;
    for (int r = 64; r < 128; ++r)
        for (int c = 64; c < 128; ++c) y[(std::size_t)r * 128 + c] = 720;
    return y;
}

// P3-8h: HBD equivalents of the P3-8g exact-FI-prediction fixtures. A first
// walk establishes the target leaf's reconstructed above/left edges; the
// target leaf (coded after those neighbours) then gets source equal to the
// filter-intra predictor built from those edges, so the second walk sees a
// zero-residual FI candidate. cornerDelta optionally perturbs the leaf origin
// to force coded coefficients through the mapped tx-type context.
struct FiInput10 {
    std::vector<std::uint16_t> y, u, v;
};

FiInput10 fiInput10(int W, int H, int px, int py, int B, int fiMode, bool mono, int bd,
                    int cornerDelta = 0) {
    FiInput10 in;
    const int maxv = (1 << bd) - 1;
    in.y.resize((std::size_t)W * H);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c)
            in.y[(std::size_t)r * W + c] =
                static_cast<std::uint16_t>(((c * 7 + r * 11 + 64) & 1023) << (bd - 10));
    const int cw = W / 2, ch = H / 2;
    if (!mono) {
        in.u.resize((std::size_t)cw * ch);
        in.v.resize((std::size_t)cw * ch);
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                const int uv =
                    static_cast<int>(((c * 13 + r * 5 + 200) & 1023) << (bd - 10));
                in.u[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(uv);
                in.v[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(maxv - uv);
            }
    }
    const std::vector<std::uint16_t> empty;
    TxtRun base = runTxt(W, H, mono, in.y, mono ? empty : in.u, mono ? empty : in.v, 100, bd);
    std::uint16_t above[33] = {0}, left[33] = {0};
    const int nTop = (py > 0) ? B : 0;
    const int nLeft = (px > 0) ? B : 0;
    for (int i = 0; i < nTop; ++i)
        above[i] = base.recY[(std::size_t)(py - 1) * W + px + i];
    for (int i = 0; i < nLeft; ++i)
        left[i] = base.recY[(std::size_t)(py + i) * W + px - 1];
    const std::uint16_t aboveLeft =
        (py > 0 && px > 0) ? base.recY[(std::size_t)(py - 1) * W + px - 1] : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    std::uint16_t pred[256] = {0};
    intra::buildIntraPredictorsHigh(pred, B, intra::DC_PRED, 0, B, B, aboveLeft, above, nTop, 0,
                                    left, nLeft, 0, nctx, fiMode, false, bd);
    for (int r = 0; r < B; ++r)
        for (int c = 0; c < B; ++c)
            in.y[(std::size_t)(py + r) * W + px + c] = pred[r * B + c];
    if (cornerDelta != 0) {
        const int v = static_cast<int>(pred[0]) + cornerDelta;
        in.y[(std::size_t)py * W + px] = static_cast<std::uint16_t>(v > maxv ? maxv : v);
    }
    return in;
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
    // 72x72 monochrome tile: the 8x8 leaf at (64,0) is leaf 1; the surrounding
    // luma is flat 512 so the leaf's neighbour edges are 512.
    std::vector<std::uint16_t> y((std::size_t)72 * 72, 512);
    y[0 * 72 + 64] = 992;  // +480 impulse at the leaf origin (64,0)
    const std::vector<std::uint16_t> empty;
    TxtRun r = runTxt(72, 72, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.types.size() == 18);
    CHECK(m.types[0] == entropy::DCT_DCT);  // 64x64 leaf: DCTONLY
    CHECK(m.types[1] == entropy::IDTX);     // 8x8 leaf at (64,0)
    CHECK(r.recY[64] > 900);
    CHECK(r.recY[64] != 512);
}

TEST_CASE("P3-7b: HBD keyframe 8x8 leaf luma keeps DCT_DCT on a smooth cosine residual") {
    std::vector<std::uint16_t> y((std::size_t)72 * 72, 512);
    fillCosineBump10(y, 72, 64, 0, 8);
    const std::vector<std::uint16_t> empty;
    TxtRun r = runTxt(72, 72, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.types.size() == 18);
    CHECK(m.types[1] == entropy::DCT_DCT);
    int diff = 0;
    for (std::uint16_t s : r.recY) diff += (s != 512) ? 1 : 0;
    CHECK(diff > 0);
}

TEST_CASE("P3-8c: HBD keyframe 8x8 leaf luma mode search selects V_PRED for a vertical copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile72(true);
    TxtRun r = runTxt(72, 72, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.modes.size() == 18);
    REQUIRE(m.angles.size() == 18);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[17] == static_cast<int>(entropy::V_PRED));
    CHECK(m.angles[17] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8c: HBD keyframe 8x8 leaf luma mode search selects H_PRED for a horizontal copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile72(false);
    TxtRun r = runTxt(72, 72, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.modes.size() == 18);
    REQUIRE(m.angles.size() == 18);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[17] == static_cast<int>(entropy::H_PRED));
    CHECK(m.angles[17] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8d: HBD keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile80(true);
    TxtRun r = runTxt(80, 80, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 10);
    REQUIRE(m.modes.size() == 10);
    REQUIRE(m.angles.size() == 10);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[9] == static_cast<int>(entropy::V_PRED));
    CHECK(m.angles[9] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8d: HBD keyframe 16x16 leaf luma mode search selects H_PRED for a horizontal copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile80(false);
    TxtRun r = runTxt(80, 80, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 10);
    REQUIRE(m.modes.size() == 10);
    REQUIRE(m.angles.size() == 10);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[9] == static_cast<int>(entropy::H_PRED));
    CHECK(m.angles[9] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8e: HBD keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile128(true);
    TxtRun r = runTxt(128, 128, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 4);
    REQUIRE(m.modes.size() == 4);
    REQUIRE(m.angles.size() == 4);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[3] == static_cast<int>(entropy::V_PRED));
    CHECK(m.angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8e: HBD keyframe 64x64 leaf luma mode search selects H_PRED for a horizontal copy") {
    const std::vector<std::uint16_t> empty;
    std::vector<std::uint16_t> y = modeTile128(false);
    TxtRun r = runTxt(128, 128, true, y, empty, empty, 100);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 4);
    REQUIRE(m.modes.size() == 4);
    REQUIRE(m.angles.size() == 4);
    CHECK(m.modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.modes[3] == static_cast<int>(entropy::H_PRED));
    CHECK(m.angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8h: HBD 10-bit keyframe 8x8 leaf luma search selects every filter-intra mode") {
    const int W = 72, H = 72, B = 8, px = 64, py = 64, target = 17;
    const std::vector<std::uint16_t> empty;
    for (int f = 0; f < 5; ++f) {
        CAPTURE(f);
        const FiInput10 in = fiInput10(W, H, px, py, B, f, true, 10);
        TxtRun r = runTxt(W, H, true, in.y, empty, empty, 100, 10);
        REQUIRE(r.tile.size() > 0u);
        ModeTileRead m = readHbdModeTileMono(r, 18);
        REQUIRE(m.modes.size() == 18);
        REQUIRE(m.angles.size() == 18);
        REQUIRE(m.fis.size() == 18);
        REQUIRE(m.eobs.size() == 18);
        CHECK(m.modes[target] == static_cast<int>(entropy::DC_PRED));
        CHECK(m.angles[target] == 0);
        CHECK(m.fis[target] == f);
        CHECK(m.eobs[target] == 0);
        int diff = 0;
        for (int rr = 0; rr < B; ++rr)
            for (int cc = 0; cc < B; ++cc)
                diff += (r.recY[(std::size_t)(py + rr) * W + px + cc] !=
                         in.y[(std::size_t)(py + rr) * W + px + cc]);
        CHECK(diff == 0);
    }
}

TEST_CASE("P3-8h: HBD 10-bit keyframe 16x16 leaf luma search selects every filter-intra mode") {
    const int W = 80, H = 80, B = 16, px = 64, py = 64, target = 9;
    const std::vector<std::uint16_t> empty;
    for (int f = 0; f < 5; ++f) {
        CAPTURE(f);
        const FiInput10 in = fiInput10(W, H, px, py, B, f, true, 10);
        TxtRun r = runTxt(W, H, true, in.y, empty, empty, 100, 10);
        REQUIRE(r.tile.size() > 0u);
        ModeTileRead m = readHbdModeTileMono(r, 10);
        REQUIRE(m.modes.size() == 10);
        REQUIRE(m.angles.size() == 10);
        REQUIRE(m.fis.size() == 10);
        REQUIRE(m.eobs.size() == 10);
        CHECK(m.modes[target] == static_cast<int>(entropy::DC_PRED));
        CHECK(m.angles[target] == 0);
        CHECK(m.fis[target] == f);
        CHECK(m.eobs[target] == 0);
        int diff = 0;
        for (int rr = 0; rr < B; ++rr)
            for (int cc = 0; cc < B; ++cc)
                diff += (r.recY[(std::size_t)(py + rr) * W + px + cc] !=
                         in.y[(std::size_t)(py + rr) * W + px + cc]);
        CHECK(diff == 0);
    }
}

TEST_CASE("P3-8h: HBD 12-bit keyframe 8x8 filter-intra prediction is selected") {
    const int W = 72, H = 72, B = 8, px = 64, py = 64, target = 17;
    const std::vector<std::uint16_t> empty;
    const FiInput10 in = fiInput10(W, H, px, py, B, 4, true, 12);
    TxtRun r = runTxt(W, H, true, in.y, empty, empty, 100, 12);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.modes.size() == 18);
    REQUIRE(m.fis.size() == 18);
    CHECK(m.modes[target] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.angles[target] == 0);
    CHECK(m.fis[target] == 4);
    CHECK(m.eobs[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < B; ++rr)
        for (int cc = 0; cc < B; ++cc)
            diff += (r.recY[(std::size_t)(py + rr) * W + px + cc] !=
                     in.y[(std::size_t)(py + rr) * W + px + cc]);
    CHECK(diff == 0);
}

TEST_CASE("P3-8h: HBD coded filter-intra residual uses the mapped tx-type context") {
    const int W = 72, H = 72, B = 8, px = 64, py = 64, target = 17;
    const std::vector<std::uint16_t> empty;
    // FILTER_PAETH_PRED maps to DC_PRED for the tx-type CDF row; a +384 corner
    // delta forces a coded coefficient block so the symbol and CDF state move.
    const FiInput10 in = fiInput10(W, H, px, py, B, 4, true, 10, 384);
    TxtRun r = runTxt(W, H, true, in.y, empty, empty, 100, 10);
    REQUIRE(r.tile.size() > 0u);
    ModeTileRead m = readHbdModeTileMono(r, 18);
    REQUIRE(m.modes.size() == 18);
    REQUIRE(m.fis.size() == 18);
    REQUIRE(m.eobs.size() == 18);
    CHECK(m.modes[target] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.angles[target] == 0);
    CHECK(m.fis[target] == 4);
    CHECK(m.eobs[target] > 0);
}
