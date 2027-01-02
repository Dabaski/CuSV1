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
    entropy::EcFrameContext fc{};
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
    r.fc = fc;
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
              int qindex, int bd = 10, int chroma444 = 0, int chroma422 = 0) {
    TxtRun r;
    r.W = W;
    r.H = H;
    r.mono = mono;
    r.cw = mono ? 0 : (chroma444 ? W : W / 2);
    r.ch = mono ? 0 : ((chroma444 || chroma422) ? H : H / 2);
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
        &naY, &naU, &naV, mono ? 1 : 0, nullptr, chroma444, chroma422, bd);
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

// ---- P3-8m: HBD 4:2:0 chroma read-back and target builder ----
// Independent l7 read-back of a 4:2:0 HBD keyframe tile. Reads every leaf's
// partition/skip, luma mode and angle, UV mode (+ CFL alphas when the CFL
// symbol appears), UV angle delta, filter-intra, and the luma and chroma
// coefficient blocks; checks the full CDF state at the end of the tile. The
// chroma TU is TX_8X8 for a 16x16 leaf, TX_32X32 for a 64x64 leaf and TX_4X4
// for an 8x8 leaf (4:2:0 chroma block sizes 8x8, 32x32 and 4x4).
struct HbdChromaRead {
    std::vector<int> yModes, yAngles, yFi;
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    std::vector<int> eobsY, eobsU, eobsV;
    std::vector<entropy::TxType> yTypes;
};

HbdChromaRead readHbdChromaTile(const std::vector<std::uint8_t>& tile,
                                const entropy::EcFrameContext& fc, int W, int H,
                                int expectedLeaves, bool chroma444 = false,
                                bool chroma422 = false) {
    HbdChromaRead out;
    entropy::AomReader rd{};
    entropy::EcFrameContext fcR{};
    entropy::initDefaultEcFrameContext(&fcR, 100);
    REQUIRE(entropy::odEcReaderInit(&rd, tile.data(), (int)tile.size()) == 0);
    rd.allow_update_cdf = 1;
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    std::int16_t scan32[1024], scan16[256], scan8[64], scan4[16], scan8x16[128],
        scan4x8[32];
    transforms::defaultScan32x32(scan32);
    transforms::defaultScan16x16(scan16);
    transforms::defaultScan8x8(scan8);
    transforms::defaultScan4x4(scan4);
    transforms::defaultScan8x16(scan8x16);
    transforms::defaultScan4x8(scan4x8);
    std::uint8_t pAbove[1024], pLeft[1024];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    std::uint8_t modeAbove[1024], modeLeft[1024];
    std::memset(modeAbove, static_cast<int>(entropy::DC_PRED), sizeof(modeAbove));
    std::memset(modeLeft, static_cast<int>(entropy::DC_PRED), sizeof(modeLeft));
    const int lumaMiCols = W / 4, lumaMiRows = H / 4;
    const int cw = chroma444 ? W : W / 2, ch = (chroma444 || chroma422) ? H : H / 2;
    const int chromaMiCols = cw / 4;
    const int chromaMiRows = ch / 4;
    int leafIdx = 0;
    auto node = [&](auto&& self, int px, int py, int size) -> void {
        if (px >= W || py >= H) return;
        const int half = size / 2;
        const int hasRows = (py + half) < H ? 1 : 0;
        const int hasCols = (px + half) < W ? 1 : 0;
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
                if (cx >= W || cy >= H) continue;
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
        out.yModes.push_back(mode);
        out.yAngles.push_back(angle);
        const int bwMi = size / 4, bhMi = size / 4;
        for (int rr = 0; rr < bhMi; ++rr)
            for (int cc = 0; cc < bwMi; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(mode);
            }
        int uvMode = static_cast<int>(entropy::UV_DC_PRED);
        int uvAngle = 0;
        int cflSigns = -1;
        int cflIdx = -1;
        {
            const int uvCflAllowed = (size == 64) ? 0 : 1;
            uvMode = static_cast<int>(entropy::readUvMode(
                &rd, &fcR, uvCflAllowed, static_cast<entropy::PredictionMode>(mode)));
            if (uvMode == static_cast<int>(entropy::UV_CFL_PRED)) {
                std::uint8_t ci = 0, cs = 0;
                entropy::readCflAlphas(&rd, &fcR, &ci, &cs);
                cflIdx = static_cast<int>(ci);
                cflSigns = static_cast<int>(cs);
            }
            const int raw = entropy::readUvAngleDelta(
                &rd, &fcR, bs, static_cast<entropy::UvPredictionMode>(uvMode));
            uvAngle = raw < 0 ? 0 : raw - MAX_ANGLE_DELTA;
        }
        out.uvModes.push_back(uvMode);
        out.uvAngles.push_back(uvAngle);
        out.cflSigns.push_back(cflSigns);
        out.cflIdx.push_back(cflIdx);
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
        out.yFi.push_back(fiMode);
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
                                               lumaMiCols, lumaMiRows);
        } else if (size == 16) {
            eobRead = entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan16, entropy::TX_16X16,
                                               entropy::BLOCK_16X16, miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, 100, &ttRead, 0,
                                               lumaMiCols, lumaMiRows);
        } else {
            eobRead = entropy::readBlockCoeffs(&rd, &fcR, &naY, rl, scan8, entropy::TX_8X8,
                                               entropy::BLOCK_8X8, miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, 100, &ttRead, 0,
                                               lumaMiCols, lumaMiRows);
        }
        out.eobsY.push_back(eobRead);
        out.yTypes.push_back(ttRead);
        // P3-8r: 4:4:4 chroma sits at luma coordinates; 16x16/8x8 leaves
        // code one TX_16X16 / TX_8X8 TU per plane and a 64x64 leaf codes four
        // TX_32X32 TUs per plane in raster order (the emitter's order).
        const int uvX = chroma444 ? px : px / 2;
        const int uvY = (chroma444 || chroma422) ? py : py / 2;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        if (chroma444) {
            const int uvw = (size == 64)
                                ? ((cw - uvX) < 64 ? (cw - uvX) : 64)
                                : ((size == 16) ? 16 : 8);
            const int uvh = (size == 64)
                                ? ((ch - uvY) < 64 ? (ch - uvY) : 64)
                                : ((size == 16) ? 16 : 8);
            const entropy::TxSize utxs = (size == 64)   ? entropy::TX_32X32
                                         : (size == 16) ? entropy::TX_16X16
                                                        : entropy::TX_8X8;
            const entropy::BlockSize ubs = (size == 64)   ? entropy::BLOCK_64X64
                                           : (size == 16) ? entropy::BLOCK_16X16
                                                          : entropy::BLOCK_8X8;
            const std::int16_t* uscan = (size == 64) ? scan32 : (size == 16) ? scan16 : scan8;
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)));
            for (int comp = 0; comp < 2; ++comp) {
                int ceob = 0;
                if (size == 64) {
                    for (int ty = 0; ty < uvh; ty += 32)
                        for (int tx = 0; tx < uvw; tx += 32) {
                            std::int32_t rc[1024] = {0};
                            ceob = entropy::readBlockCoeffs(
                                &rd, &fcR, comp ? &naV : &naU, rc, scan32, entropy::TX_32X32,
                                entropy::BLOCK_64X64, uvmiRow + ty / 4, uvmiCol + tx / 4, 1,
                                entropy::DC_PRED, entropy::COMPONENT_CHROMA, 100, nullptr, 0,
                                chromaMiCols, chromaMiRows);
                        }
                } else {
                    std::int32_t rc[1024] = {0};
                    ceob = entropy::readBlockCoeffs(
                        &rd, &fcR, comp ? &naV : &naU, rc, uscan, utxs, ubs, uvmiRow,
                        uvmiCol, 1, uvDir, entropy::COMPONENT_CHROMA, 100, nullptr, 0,
                        chromaMiCols, chromaMiRows);
                }
                (comp ? out.eobsV : out.eobsU).push_back(ceob);
            }
        } else if (chroma422) {
            // P3-8z: 4:2:2 chroma read-back. The chroma block sits at
            // half-width / full-height coordinates: a 64x64 leaf -> two
            // TX_32X32 TUs per plane stacked vertically (BLOCK_32X64);
            // a 16x16 leaf -> one TX_8X16 TU per plane (BLOCK_8X16);
            // an 8x8 leaf -> one TX_4X8 TU per plane (BLOCK_4X8).
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)));
            if (size == 64) {
                for (int comp = 0; comp < 2; ++comp) {
                    int ceob = 0;
                    for (int ty = 0; ty < 64; ty += 32) {
                        std::int32_t rc[1024] = {0};
                        ceob = entropy::readBlockCoeffs(
                            &rd, &fcR, comp ? &naV : &naU, rc, scan32, entropy::TX_32X32,
                            entropy::BLOCK_32X64, uvmiRow + ty / 4, uvmiCol, 1,
                            entropy::DC_PRED, entropy::COMPONENT_CHROMA, 100, nullptr, 0,
                            chromaMiCols, chromaMiRows);
                    }
                    (comp ? out.eobsV : out.eobsU).push_back(ceob);
                }
            } else if (size == 16) {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const int ceob = entropy::readBlockCoeffs(
                        &rd, &fcR, comp ? &naV : &naU, rc, scan8x16, entropy::TX_8X16,
                        entropy::BLOCK_8X16, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA, 100, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    (comp ? out.eobsV : out.eobsU).push_back(ceob);
                }
            } else {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const int ceob = entropy::readBlockCoeffs(
                        &rd, &fcR, comp ? &naV : &naU, rc, scan4x8, entropy::TX_4X8,
                        entropy::BLOCK_4X8, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA, 100, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    (comp ? out.eobsV : out.eobsU).push_back(ceob);
                }
            }
        } else {
            const entropy::TxSize utxs = (size == 64)   ? entropy::TX_32X32
                                         : (size == 16) ? entropy::TX_8X8
                                                        : entropy::TX_4X4;
            const entropy::BlockSize ubs = (size == 64)   ? entropy::BLOCK_32X32
                                           : (size == 16) ? entropy::BLOCK_8X8
                                                          : entropy::BLOCK_4X4;
            const std::int16_t* uscan = (size == 64) ? scan32 : (size == 16) ? scan8 : scan4;
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)));
            for (int comp = 0; comp < 2; ++comp) {
                std::int32_t rc[1024] = {0};
                const int ceob = entropy::readBlockCoeffs(
                    &rd, &fcR, comp ? &naV : &naU, rc, uscan, utxs, ubs, uvmiRow, uvmiCol, 1,
                    uvDir, entropy::COMPONENT_CHROMA, 100, nullptr, 0, chromaMiCols,
                    chromaMiRows);
                (comp ? out.eobsV : out.eobsU).push_back(ceob);
            }
        }
        ++leafIdx;
    };
    const int sbCols = (W + 63) / 64, sbRows = (H + 63) / 64;
    for (int sr = 0; sr < sbRows; ++sr)
        for (int sc = 0; sc < sbCols; ++sc) node(node, sc * 64, sr * 64, 64);
    CHECK(leafIdx == expectedLeaves);
    CHECK(entropy::ecFrameCdfsEqual(&fc, &fcR) == 1);
    const int tell = entropy::odEcDecTell(&rd.ec);
    CHECK(tell <= (int)tile.size() * 8);
    CHECK(tell >= (int)tile.size() * 8 - 64);
    return out;
}

HbdChromaRead readHbdChromaTile(const TxtRun& r, int expectedLeaves, bool chroma444 = false,
                                bool chroma422 = false) {
    return readHbdChromaTile(r.tile, r.fc, r.W, r.H, expectedLeaves, chroma444, chroma422);
}

void findHbdLeaf420(int px, int py, int size, int W, int H, int x, int y, int& counter,
                    int& outIdx, int& outSize) {
    if (px >= W || py >= H) return;
    const int half = size / 2;
    const bool hasRows = (py + half) < H;
    const bool hasCols = (px + half) < W;
    const bool leaf = (size == 64 && hasRows && hasCols) ||
                      (size == 16 && hasRows && hasCols) || size == 8;
    if (leaf) {
        if (x >= px && x < px + size && y >= py && y < py + size) {
            outIdx = counter;
            outSize = size;
        }
        ++counter;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const int cx = px + (i & 1) * half;
        const int cy = py + (i >> 1) * half;
        if (cx >= W || cy >= H) continue;
        findHbdLeaf420(cx, cy, half, W, H, x, y, counter, outIdx, outSize);
    }
}

int hbdLeafIndexAt420(int W, int H, int x, int y, int* sizeOut = nullptr) {
    int counter = 0, idx = -1, sz = 0;
    const int sbCols = (W + 63) / 64, sbRows = (H + 63) / 64;
    for (int rr = 0; rr < sbRows; ++rr)
        for (int cc = 0; cc < sbCols; ++cc)
            findHbdLeaf420(cc * 64, rr * 64, 64, W, H, x, y, counter, idx, sz);
    if (sizeOut) *sizeOut = sz;
    return idx;
}

std::vector<std::uint16_t> hbdDefaultY(int W, int H, int bd) {
    std::vector<std::uint16_t> y((std::size_t)W * H);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c)
            y[(std::size_t)r * W + c] =
                static_cast<std::uint16_t>(((c * 7 + r * 11 + 64) & 1023) << (bd - 10));
    return y;
}

std::vector<std::uint16_t> hbdDefaultChromaU(int cw, int ch, int bd) {
    std::vector<std::uint16_t> u((std::size_t)cw * ch);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c)
            u[(std::size_t)r * cw + c] =
                static_cast<std::uint16_t>(((c * 13 + r * 5 + 200) & 1023) << (bd - 10));
    return u;
}

struct HbdChromaTarget {
    std::vector<std::uint16_t> u, v;
};

// Build 4:2:0 chroma planes whose target chroma block is exactly the
// independent predictor (uvMode, angle) of the reconstructed above/left edges
// and neighbour UV modes of a first walk. Supports 8x8 luma-leaf (4x4 chroma),
// 16x16 luma-leaf (8x8 chroma) and 64x64 luma-leaf (32x32 chroma) targets.
HbdChromaTarget hbdChromaTarget420(int W, int H, int px, int py, int uvMode, int angle,
                                   int cornerDelta, int bd, int expectedLeaves,
                                   const std::vector<std::uint16_t>* uBase = nullptr,
                                   const std::vector<std::uint16_t>* vBase = nullptr,
                                   int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H / 2;
    const int uvX = px / 2, uvY = py / 2;
    int lumaB = 0;
    const int targetIdx = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB / 2;
    const int maxv = (1 << bd) - 1;
    const std::vector<std::uint16_t> y0 = hbdDefaultY(W, H, bd);
    const std::vector<std::uint16_t> defU = hbdDefaultChromaU(cw, ch, bd);
    std::vector<std::uint16_t> defV(defU.size());
    for (std::size_t i = 0; i < defU.size(); ++i)
        defV[i] = static_cast<std::uint16_t>(maxv - defU[i]);
    const std::vector<std::uint16_t>& bu = uBase ? *uBase : defU;
    const std::vector<std::uint16_t>& bv = vBase ? *vBase : defV;
    TxtRun o0 = runTxt(W, H, false, y0, bu, bv, 100, bd);
    const HbdChromaRead r0 = readHbdChromaTile(o0, expectedLeaves);
    REQUIRE(static_cast<int>(r0.uvModes.size()) == expectedLeaves);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    const int miRow = py / 4, miCol = px / 4;
    // svt_aom_scale_chroma_bsize leaves BLOCK_8X8 and BLOCK_16X16 unchanged and
    // scales BLOCK_64X64 to BLOCK_32X32; the luma 8x8/16x16 availability tables
    // at luma mi coordinates apply (same as the 8-bit P3-8j/P3-8k helper).
    const int log2 = (lumaB == 64) ? 4 : (lumaB == 16) ? 2 : 1;
    const int blkRow = (miRow & 15) >> log2;
    const int blkCol = (miCol & 15) >> log2;
    bool haveTR = false;
    if (hasTop && (uvX + db) < (W / 2)) {
        if (lumaB == 64) {
            haveTR = (blkRow == 0);
        } else if (blkRow == 0) {
            haveTR = true;
        } else if (((blkCol + 1) << log2) < 16) {
            static const std::uint8_t kTr16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
            static const std::uint8_t kTr8[32] = {
                255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
                255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (lumaB == 16) ? kTr16 : kTr8;
            haveTR = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    bool haveBL = false;
    if (hasLeft && (uvY + db) < (H / 2)) {
        if (lumaB == 64) {
            haveBL = false;
        } else if (blkCol == 0) {
            const int startRow = (blkRow << log2) >> 1;
            const int count = (lumaB == 16) ? 2 : 1;
            haveBL = (startRow + count) < 8;
        } else if (((blkRow + 1) << log2) < 16) {
            static const std::uint8_t kBl16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
            static const std::uint8_t kBl8[32] = {
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (lumaB == 16) ? kBl16 : kBl8;
            haveBL = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    const int nTop = hasTop ? db : 0;
    // P3-8n fix-forward: the reference clamps the top-right/bottom-left counts
    // to the frame edge (n_topright_px = clamp(xr, 0, txwpx),
    // n_bottomleft_px = clamp(yd, 0, txhpx), reconintra.c:1739-1754,
    // :1804-1820), so a partial right/bottom superblock column yields fewer
    // than db reference pixels.
    const int nTR = haveTR ? ((cw - (uvX + db)) < db ? (cw - (uvX + db)) : db) : 0;
    const int nLeft = hasLeft ? db : 0;
    const int nBL = haveBL ? ((ch - (uvY + db)) < db ? (ch - (uvY + db)) : db) : 0;
    std::uint16_t above[2][64] = {}, left[2][64] = {}, al[2] = {}, pred[2][1024] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint16_t>& rc = comp ? o0.recV : o0.recU;
        for (int i = 0; i < nTop + nTR; ++i)
            above[comp][i] = rc[(std::size_t)(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i)
            left[comp][i] = rc[(std::size_t)(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? rc[(std::size_t)(uvY - 1) * cw + uvX - 1] : 0;
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    if (hasTop) {
        const int idx = hbdLeafIndexAt420(W, H, uvX * 2, (uvY - 1) * 2);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    if (hasLeft) {
        const int idx = hbdLeafIndexAt420(W, H, (uvX - 1) * 2, uvY * 2);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsHigh(
            pred[comp], db, intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)), angle,
            db, db, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx, -1,
            false, bd);
    }
    HbdChromaTarget t;
    t.u = bu;
    t.v = bv;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * db + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * db + c];
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * db + c]) + d;
                const int v0 = static_cast<int>(pred[1][r * db + c]) + d;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8m: 10-bit/12-bit chroma base scaled from the 8-bit P3-8j fixture. The
// target above row (y == uvY - 1, x >= uvX) alternates 80/800 (scaled), the
// left column (x == uvX - 1, y >= uvY) is 800 and the above-left sample is
// 400, so the pure vertical copy is the unique zero-residual predictor and
// PAETH/SMOOTH/DC cannot match it. P3-8n generalizes the target origin and
// block size so the same fixture serves the 4x4 chroma block of an 8x8 leaf
// (hbdChromaVBase keeps the P3-8m 8x8 block at chroma (56, 40)).
void hbdChromaVBaseAt(int cw, int ch, int uvX, int uvY, int bd,
                      std::vector<std::uint16_t>& bu, std::vector<std::uint16_t>& bv) {
    bu.assign((std::size_t)cw * ch, 0);
    bv.assign((std::size_t)cw * ch, 0);
    const int shift = bd - 10;
    const int maxv = (1 << bd) - 1;
    const int top = uvY - 1, lx = uvX - 1;
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = 120;
            if (y == top) {
                if (x >= uvX) val = ((x - uvX) & 1) ? 200 : 20;
                else if (x == lx) val = 100;
            } else if (x == lx && y >= uvY) {
                val = 200;
            }
            const int u = val << shift;
            bu[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(u);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(maxv - u);
        }
}

void hbdChromaVBase(int cw, int ch, int bd, std::vector<std::uint16_t>& bu,
                    std::vector<std::uint16_t>& bv) {
    hbdChromaVBaseAt(cw, ch, 56, 40, bd, bu, bv);
}

// P3-8p: fill 4:2:0 HBD chroma base planes (V = maxv - U) with a per-pixel
// generator at 10-bit scale; the value is shifted left by bd - 10 (same
// convention as hbdDefaultChromaU). The target leaf region is overwritten by
// hbdChromaTarget420.
template <typename F>
void fillChroma420Hbd(int W, int H, int bd, std::vector<std::uint16_t>& bu,
                      std::vector<std::uint16_t>& bv, F fn) {
    const int cw = W / 2, ch = H / 2;
    const int shift = bd - 10;
    const int maxv = (1 << bd) - 1;
    bu.assign((std::size_t)cw * ch, 0);
    bv.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = fn(x, y);
            if (val < 0) val = 0;
            if (val > 1023) val = 1023;
            const int u = val << shift;
            bu[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(u);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(maxv - u);
    }
}

// P3-8r/P3-8t: HBD 4:4:4 chroma target builder, generalized to the chroma
// block size db = lumaB (8x8 leaf in P3-8r, 16x16 leaf in P3-8t). Mirrors the
// 8-bit chromaTarget444 oracle: a base walk with chroma444 = true establishes
// the reconstructed chroma edges and the above/left UV neighbour modes; the
// target db x db chroma block (at luma coordinates) is then the independent
// predictor (uvMode, angle) of those edges with the matching luma 8x8/16x16
// availability tables (ss_x = ss_y = 0) and the frame-edge clamp on nTR/nBL.
struct HbdChromaTarget444 {
    std::vector<std::uint16_t> u, v;
};

HbdChromaTarget444 hbdChromaTarget444(int W, int H, int px, int py, int uvMode,
                                      int angle, int cornerDelta, int bd,
                                      int expectedLeaves,
                                      const std::vector<std::uint16_t>* uBase = nullptr,
                                      const std::vector<std::uint16_t>* vBase = nullptr,
                                      int patchW = 1, int patchH = 1) {
    const int cw = W, ch = H;
    const int uvX = px, uvY = py;
    int lumaB = 0;
    const int targetIdx = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16));
    const int db = lumaB;
    const int maxv = (1 << bd) - 1;
    const int shift = bd - 10;
    std::vector<std::uint16_t> defU((std::size_t)cw * ch), defV((std::size_t)cw * ch);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const int val = ((c * 28 + r * 12 + 116) & 1023) << shift;
            defU[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(val);
            defV[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(maxv - val);
        }
    const std::vector<std::uint16_t>& bu = uBase ? *uBase : defU;
    const std::vector<std::uint16_t>& bv = vBase ? *vBase : defV;
    const std::vector<std::uint16_t> y0 = hbdDefaultY(W, H, bd);
    TxtRun o0 = runTxt(W, H, false, y0, bu, bv, 100, bd, 1);
    const HbdChromaRead r0 = readHbdChromaTile(o0, expectedLeaves, true);
    REQUIRE(static_cast<int>(r0.uvModes.size()) == expectedLeaves);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    const int miRow = py / 4, miCol = px / 4;
    // Luma 8x8/16x16 availability tables (has_tr_8x8 / has_bl_8x8 for db = 8,
    // has_tr_16x16 / has_bl_16x16 for db = 16) at luma mi coordinates, the
    // same oracle rows as the 8-bit chromaTarget444.
    const int log2 = (db == 16) ? 2 : 1;
    const int blkRow = (miRow & 15) >> log2;
    const int blkCol = (miCol & 15) >> log2;
    bool haveTR = false;
    if (hasTop && (uvX + db) < cw) {
        if (blkRow == 0) {
            haveTR = true;
        } else if (((blkCol + 1) << log2) < 16) {
            static const std::uint8_t kTr8[32] = {
                255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
                255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
            static const std::uint8_t kTr16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (db == 16) ? kTr16 : kTr8;
            haveTR = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    bool haveBL = false;
    if (hasLeft && (uvY + db) < ch) {
        if (blkCol == 0) {
            const int startRow = (blkRow << log2) >> 1;
            haveBL = (startRow + 1) < 8;
        } else if (((blkRow + 1) << log2) < 16) {
            static const std::uint8_t kBl8[32] = {
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};
            static const std::uint8_t kBl16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (db == 16) ? kBl16 : kBl8;
            haveBL = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    const int nTop = hasTop ? db : 0;
    const int nTR = haveTR ? ((cw - (uvX + db)) < db ? (cw - (uvX + db)) : db) : 0;
    const int nLeft = hasLeft ? db : 0;
    const int nBL = haveBL ? ((ch - (uvY + db)) < db ? (ch - (uvY + db)) : db) : 0;
    std::uint16_t above[2][32] = {}, left[2][32] = {}, al[2] = {}, pred[2][256] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint16_t>& rc = comp ? o0.recV : o0.recU;
        for (int i = 0; i < nTop + nTR; ++i)
            above[comp][i] = rc[(std::size_t)(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i)
            left[comp][i] = rc[(std::size_t)(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? rc[(std::size_t)(uvY - 1) * cw + uvX - 1] : 0;
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    if (hasTop) {
        const int idx = hbdLeafIndexAt420(W, H, uvX, uvY - 1);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    if (hasLeft) {
        const int idx = hbdLeafIndexAt420(W, H, uvX - 1, uvY);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsHigh(
            pred[comp], db, intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)), angle,
            db, db, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx, -1,
            false, bd);
    }
    HbdChromaTarget444 t;
    t.u = bu;
    t.v = bv;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * db + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * db + c];
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * db + c]) + d;
                const int v0 = static_cast<int>(pred[1][r * db + c]) + d;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8r: 10-bit 4:4:4 base chroma generator for the target fixtures (per-pixel
// generator over full-size chroma planes; V is the bit-depth complement of U).
template <typename F>
void fillChroma444Hbd(int W, int H, int bd, std::vector<std::uint16_t>& bu,
                      std::vector<std::uint16_t>& bv, F fn) {
    const int cw = W, ch = H;
    const int shift = bd - 10;
    const int maxv = (1 << bd) - 1;
    bu.assign((std::size_t)cw * ch, 0);
    bv.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = fn(x, y);
            if (val < 0) val = 0;
            if (val > 1023) val = 1023;
            const int u = val << shift;
            bu[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(u);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(maxv - u);
        }
}

// P3-8t: HBD luma tile with a smooth 2D cosine bump inside the target leaf
// (10-bit domain 512 +/- 240, scaled to bd), the HBD analog of the 8-bit
// cflLumaTile420 fixture used to make the target leaf's luma mode DC.
std::vector<std::uint16_t> hbdLumaTileBump(int W, int H, int bd, int px, int py, int B) {
    std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    const double kPi = 3.14159265358979323846;
    const int shift = bd - 10;
    for (int r = 0; r < B; ++r)
        for (int c = 0; c < B; ++c) {
            const double v = 512.0 + 240.0 * std::cos(kPi * (c + 0.5) / B) *
                                         std::cos(kPi * (r + 0.5) / B);
            y[(std::size_t)(py + r) * W + px + c] =
                static_cast<std::uint16_t>(std::lround(v)) << shift;
        }
    return y;
}

// P3-8v: CFL target builder for the HBD (10/12-bit) 4:2:0 keyframe 8x8 and
// 16x16 lossy leaves, the HBD analog of the 8-bit P3-8l builder. The chroma
// base planes are flat mid-grey (DC predictor 1 << (bd - 1)). A first walk
// with hbdLumaTileBump establishes the target leaf's luma reconstruction (luma
// decisions do not depend on chroma). The CFL AC input follows the reference
// HBD path: 4:2:0 subsampling of the uint16 luma reconstruction (2x2 sum << 1,
// svt_cfl_luma_subsampling_420_hbd_c, intra_prediction.c:437-445), then the
// average subtraction (svt_subtract_average_c, :451-472: round_offset
// (db*db) >> 1, num_pel_log2 = 2*log2(db)). The target chroma is the exact
// CFL prediction at (alphaU, alphaV) clipped to the bit depth
// (svt_cfl_predict_hbd_c, cfl_c.c:45-58):
// clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6)). Expected joint sign and
// alpha index follow cfl_idx_to_alpha / CFL_SIGN_U/V (definitions.h:1112-1135):
// magnitude c = |alpha| - 1, index (u << 4) | v, signs 0/1/2 = zero/neg/pos,
// joint sign = U_sign * 3 + V_sign - 1. cornerDelta (10-bit units, shifted by
// bd - 10) perturbs a top-left patch so the CFL winner codes a residual.
struct CflTarget420Hbd {
    std::vector<std::uint16_t> u, v;
    int signs = 0;
    int idx = 0;
};

int cflRoundPow2Signed(int value, int n) {
    return value < 0 ? -(((-value) + ((1 << n) >> 1)) >> n)
                     : ((value + ((1 << n) >> 1)) >> n);
}

CflTarget420Hbd cflTarget420Hbd(int W, int H, int px, int py, int alphaU, int alphaV,
                                int bd, int cornerDelta = 0, int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H / 2;
    const int uvX = px / 2, uvY = py / 2;
    int lumaB = 0;
    REQUIRE(hbdLeafIndexAt420(W, H, px, py, &lumaB) >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB / 2;
    const int maxv = (1 << bd) - 1;
    const int mid = 1 << (bd - 1);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, lumaB);
    std::vector<std::uint16_t> baseU((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    std::vector<std::uint16_t> baseV((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    TxtRun o0 = runTxt(W, H, false, y, baseU, baseV, 100, bd);
    std::uint16_t luma[4096] = {0};
    for (int r = 0; r < lumaB; ++r)
        for (int c = 0; c < lumaB; ++c)
            luma[r * lumaB + c] = o0.recY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[1024] = {0};
    int sum = 0;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = (static_cast<int>(luma[(2 * r) * lumaB + 2 * c]) +
                           static_cast<int>(luma[(2 * r) * lumaB + 2 * c + 1]) +
                           static_cast<int>(luma[(2 * r + 1) * lumaB + 2 * c]) +
                           static_cast<int>(luma[(2 * r + 1) * lumaB + 2 * c + 1]))
                          << 1;
            ac[r * db + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int log2db = (db == 4) ? 2 : (db == 8) ? 3 : 5;
    const int avg = (sum + ((db * db) >> 1)) >> (2 * log2db);
    for (int i = 0; i < db * db; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget420Hbd t;
    t.u.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    t.v.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = ac[r * db + c];
            const int pu = mid + cflRoundPow2Signed(alphaU * q, 6);
            const int pv = mid + cflRoundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pu < 0 ? 0 : (pu > maxv ? maxv : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pv < 0 ? 0 : (pv > maxv ? maxv : pv));
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + d;
                const int v0 = static_cast<int>(t.v[i]) + d;
                t.u[i] = static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8w: CFL target builder for the HBD (10/12-bit) 4:4:4 keyframe 8x8 and
// 16x16 lossy leaves, the HBD analog of the 8-bit P3-8u builder and the 4:4:4
// twin of CflTarget420Hbd. The pinned SVT reference hardcodes 4:2:0 luma
// subsampling (intra_prediction.c:421-431 LBD, :437-445 HBD), so the mapped
// 4:4:4 AC input (full-resolution uint16 luma at Q3, same average subtraction)
// is the port extension P3-8u documented for 8-bit. The chroma base planes
// are flat mid-grey (DC predictor 1 << (bd - 1)). A first walk with
// hbdLumaTileBump establishes the target leaf's luma reconstruction. Every
// luma sample enters the AC buffer at Q3 (luma << 3, fits int16 for 12-bit:
// 4095 << 3 = 32760), then subtractAverage removes the block average with
// num_pel_log2 = 2 * log2(db) (db 8 -> 6, 16 -> 8, 64 -> 12). The target
// chroma is the exact CFL prediction at (alphaU, alphaV) clipped to the bit
// depth (svt_cfl_predict_hbd_c, cfl_c.c:45-58):
// clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6)). cornerDelta (10-bit
// units, shifted by bd - 10) perturbs a top-left patch so the CFL winner
// codes a residual.
struct CflTarget444Hbd {
    std::vector<std::uint16_t> u, v;
    int signs = 0;
    int idx = 0;
};

CflTarget444Hbd cflTarget444Hbd(int W, int H, int px, int py, int alphaU, int alphaV,
                                int bd, int cornerDelta = 0, int patchW = 1, int patchH = 1) {
    const int cw = W, ch = H;
    const int uvX = px, uvY = py;
    int lumaB = 0;
    REQUIRE(hbdLeafIndexAt420(W, H, px, py, &lumaB) >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB;
    const int maxv = (1 << bd) - 1;
    const int mid = 1 << (bd - 1);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, lumaB);
    std::vector<std::uint16_t> baseU((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    std::vector<std::uint16_t> baseV((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    TxtRun o0 = runTxt(W, H, false, y, baseU, baseV, 100, bd, 1);
    std::uint16_t luma[4096] = {0};
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c)
            luma[r * db + c] = o0.recY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[4096] = {0};
    int sum = 0;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = static_cast<int>(luma[r * db + c]) << 3;
            ac[r * db + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int log2db = (db == 8) ? 3 : ((db == 16) ? 4 : 6);
    const int avg = (sum + ((db * db) >> 1)) >> (2 * log2db);
    for (int i = 0; i < db * db; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget444Hbd t;
    t.u.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    t.v.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = ac[r * db + c];
            const int pu = mid + cflRoundPow2Signed(alphaU * q, 6);
            const int pv = mid + cflRoundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pu < 0 ? 0 : (pu > maxv ? maxv : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pv < 0 ? 0 : (pv > maxv ? maxv : pv));
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + d;
                const int v0 = static_cast<int>(t.v[i]) + d;
                t.u[i] = static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8z: fill HBD 4:2:2 chroma base planes (V = maxv - U) with a per-pixel
// generator at 10-bit scale; the value is shifted left by bd - 10. The target
// leaf region is overwritten by hbdChromaTarget422.
template <typename F>
void fillChroma422Hbd(int W, int H, int bd, std::vector<std::uint16_t>& bu,
                      std::vector<std::uint16_t>& bv, F fn) {
    const int cw = W / 2, ch = H;
    const int shift = bd - 10;
    const int maxv = (1 << bd) - 1;
    bu.assign((std::size_t)cw * ch, 0);
    bv.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = fn(x, y);
            if (val < 0) val = 0;
            if (val > 1023) val = 1023;
            const int u = val << shift;
            bu[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(u);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint16_t>(maxv - u);
        }
}

// P3-8z: HBD 4:2:2 chroma target builder. The target leaf's chroma block sits
// at half-width / full-height coordinates (uvX = px / 2, uvY = py) and is
// dbw x dbh = (lumaB / 2) x lumaB samples. A base 4:2:2 walk establishes the
// reconstructed chroma edges and the above/left UV neighbour modes; the target
// block is then the independent predictor (uvMode, angle) of those edges with
// the mapped luma 8x8/16x16 availability (ss_x = 1, ss_y = 0) and the frame-edge
// clamp on nTR/nBL (keyframeGridTopRightPx/keyframeGridBottomLeftPx at the luma
// leaf size, clamped to cw/ch).
struct HbdChromaTarget422 {
    std::vector<std::uint16_t> u, v;
};

HbdChromaTarget422 hbdChromaTarget422(int W, int H, int px, int py, int uvMode, int angle,
                                      int cornerDelta, int bd, int expectedLeaves,
                                      const std::vector<std::uint16_t>* uBase = nullptr,
                                      const std::vector<std::uint16_t>* vBase = nullptr,
                                      int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H;
    const int uvX = px / 2, uvY = py;
    int lumaB = 0;
    const int targetIdx = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16));
    const int dbw = lumaB / 2, dbh = lumaB;
    const int maxv = (1 << bd) - 1;
    const std::vector<std::uint16_t> y0 = hbdDefaultY(W, H, bd);
    const std::vector<std::uint16_t> defU = hbdDefaultChromaU(cw, ch, bd);
    std::vector<std::uint16_t> defV(defU.size());
    for (std::size_t i = 0; i < defU.size(); ++i)
        defV[i] = static_cast<std::uint16_t>(maxv - defU[i]);
    const std::vector<std::uint16_t>& bu = uBase ? *uBase : defU;
    const std::vector<std::uint16_t>& bv = vBase ? *vBase : defV;
    TxtRun o0 = runTxt(W, H, false, y0, bu, bv, 100, bd, 0, 1);
    const HbdChromaRead r0 = readHbdChromaTile(o0, expectedLeaves, false, true);
    REQUIRE(static_cast<int>(r0.uvModes.size()) == expectedLeaves);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    // The mapped luma 8x8/16x16 availability tables (same rows as the pipeline's
    // keyframeGridTopRightPx/keyframeGridBottomLeftPx helpers): the 4:2:2
    // plane_bw_unit/top_right_count_unit ratios equal the luma ones.
    const int wlog2 = (lumaB == 16) ? 2 : 1;
    const int br = ((py / 4) & 15) >> wlog2;
    const int bc = ((px / 4) & 15) >> wlog2;
    bool haveTR = false;
    if (hasTop && (px + lumaB) < W) {
        static const std::uint8_t kTr16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
        static const std::uint8_t kTr8[32] = {
            255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
            255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
        if (br == 0) {
            haveTR = true;
        } else if (((bc + 1) << wlog2) < 16) {
            const int idx = (br << (5 - wlog2)) + bc;
            const std::uint8_t* table = (lumaB == 16) ? kTr16 : kTr8;
            haveTR = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    bool haveBL = false;
    if (hasLeft && (py + lumaB) < H) {
        static const std::uint8_t kBl16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
        static const std::uint8_t kBl8[32] = {
            84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
            84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};
        if (bc == 0) {
            haveBL = (((br << wlog2) + (lumaB / 4)) < 16);
        } else if (((br + 1) << wlog2) < 16) {
            const int idx = (br << (5 - wlog2)) + bc;
            const std::uint8_t* table = (lumaB == 16) ? kBl16 : kBl8;
            haveBL = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    const int nTop = hasTop ? dbw : 0;
    const int nTR = haveTR ? ((cw - (uvX + dbw)) < dbw ? (cw - (uvX + dbw)) : dbw) : 0;
    const int nLeft = hasLeft ? dbh : 0;
    const int nBL = haveBL ? ((ch - (uvY + dbh)) < dbh ? (ch - (uvY + dbh)) : dbh) : 0;
    std::uint16_t above[2][32] = {}, left[2][32] = {}, al[2] = {}, pred[2][256] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint16_t>& rc = comp ? o0.recV : o0.recU;
        for (int i = 0; i < nTop + nTR; ++i)
            above[comp][i] = rc[(std::size_t)(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i)
            left[comp][i] = rc[(std::size_t)(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? rc[(std::size_t)(uvY - 1) * cw + uvX - 1] : 0;
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    if (hasTop) {
        const int idx = hbdLeafIndexAt420(W, H, px, py - 1);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    if (hasLeft) {
        const int idx = hbdLeafIndexAt420(W, H, px - 1, py);
        REQUIRE((idx >= 0 && idx < static_cast<int>(r0.uvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(r0.uvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsHigh(
            pred[comp], dbw, intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)), angle,
            dbw, dbh, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx, -1,
            false, bd);
    }
    HbdChromaTarget422 t;
    t.u = bu;
    t.v = bv;
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * dbw + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * dbw + c];
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * dbw + c]) + d;
                const int v0 = static_cast<int>(pred[1][r * dbw + c]) + d;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8aa: CFL target builder for the HBD (10/12-bit) 4:2:2 keyframe 8x8,
// 16x16 and 64x64 lossy leaves. The chroma block sits at half-width /
// full-height coordinates (uvX = px / 2, uvY = py) and is dbw x dbh =
// (lumaB / 2) x lumaB samples. A first 4:2:2 walk over flat mid-grey chroma
// (DC predictor 1 << (bd - 1)) with hbdLumaTileBump establishes the leaf's
// luma reconstruction. The mapped 4:2:2 AC input is the horizontal uint16
// pair average at Q3 ((a + b) << 2) minus the block average
// ((sum + npel / 2) >> log2(npel)). The target chroma is the exact HBD CFL
// prediction clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))
// (svt_cfl_predict_hbd_c, cfl_c.c:45-58); cornerDelta (10-bit units, shifted
// by bd - 10) perturbs a top-left patch so the CFL winner codes a residual.
struct CflTarget422Hbd {
    std::vector<std::uint16_t> u, v;
    int signs = 0;
    int idx = 0;
};

CflTarget422Hbd cflTarget422Hbd(int W, int H, int px, int py, int alphaU, int alphaV,
                                int bd, int cornerDelta = 0, int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H;
    const int uvX = px / 2, uvY = py;
    int lumaB = 0;
    REQUIRE(hbdLeafIndexAt420(W, H, px, py, &lumaB) >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int dbw = lumaB / 2, dbh = lumaB;
    const int maxv = (1 << bd) - 1;
    const int mid = 1 << (bd - 1);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, lumaB);
    std::vector<std::uint16_t> baseU((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    std::vector<std::uint16_t> baseV((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    TxtRun o0 = runTxt(W, H, false, y, baseU, baseV, 100, bd, 0, 1);
    std::uint16_t luma[4096] = {0};
    for (int r = 0; r < lumaB; ++r)
        for (int c = 0; c < lumaB; ++c)
            luma[r * lumaB + c] = o0.recY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[2048] = {0};
    int sum = 0;
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            const int q = (static_cast<int>(luma[r * lumaB + 2 * c]) +
                           static_cast<int>(luma[r * lumaB + 2 * c + 1]))
                          << 2;
            ac[r * dbw + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int npel = dbw * dbh;
    int log2npel = 0;
    while ((1 << log2npel) < npel) ++log2npel;
    const int avg = (sum + (npel >> 1)) >> log2npel;
    for (int i = 0; i < npel; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget422Hbd t;
    t.u.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    t.v.assign((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            const int q = ac[r * dbw + c];
            const int pu = mid + cflRoundPow2Signed(alphaU * q, 6);
            const int pv = mid + cflRoundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pu < 0 ? 0 : (pu > maxv ? maxv : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint16_t>(pv < 0 ? 0 : (pv > maxv ? maxv : pv));
        }
    if (cornerDelta != 0) {
        const int d = cornerDelta << (bd - 10);
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + d;
                const int v0 = static_cast<int>(t.v[i]) + d;
                t.u[i] = static_cast<std::uint16_t>(u0 > maxv ? maxv : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint16_t>(v0 > maxv ? maxv : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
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

// P3-8v: CFL chroma search on the HBD (10/12-bit) 4:2:0 keyframe 16x16 and
// 8x8 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483;
// cfl_level 1 -> itr_th = 2 for allintra ENC_MR). The reference HBD CFL path
// (svt_cfl_luma_subsampling_420_hbd, svt_cfl_predict_hbd, the HBD arm of
// av1_cost_calc_cfl, md_cfl_rd_pick_alpha and check_best_indepedant_cfl) is
// mirrored on the HBD chroma helpers. The target chroma is the exact HBD CFL
// prediction built from the target leaf's own luma reconstruction over a flat
// mid-grey chroma base (DC predictor 1 << (bd - 1)), so CFL is the
// zero-residual candidate. The read-back consumes the UV mode symbol followed
// by readCflAlphas whenever UV_CFL_PRED is decoded.
TEST_CASE("P3-8v: HBD 10-bit 4:2:0 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 4, -3, bd);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x32);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(40 + rr) * cw + 56 + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8v: HBD 16x16 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // U stays flat 512 (alpha 0); V carries alpha +4 (magnitude 3): joint sign
    // 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 0, 4, bd);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 1);
    CHECK(m.cflIdx[target] == 0x03);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(40 + rr) * cw + 56 + cc;
            CHECK(r.recU[i] == 512);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8v: HBD 10-bit 4:2:0 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 3, 2, bd);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 7);
    CHECK(m.cflIdx[target] == 0x21);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8v: HBD 16x16 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // A +160 patch on the top-left 4x4 of the 8x8 chroma block keeps the CFL
    // winner but forces coded residual in both chroma planes. The exact alpha
    // magnitudes depend on the R-D tradeoff the patch introduces, so this
    // case asserts the CFL winner and coded eobs while the exact-target cases
    // above pin the selected signs/index. The CFL tx type is DCT_DCT
    // (product_coding_loop.c:3750) and the chroma coefficient direction is
    // uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 4, -3, bd, 160, 4, 4);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] >= 0);
    CHECK(m.cflIdx[target] >= 0);
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8v: HBD flat chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const std::vector<std::uint16_t> flat((std::size_t)(W / 2) * (H / 2), 512);
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8v: HBD 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 64);
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 4, -3, bd);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.cflSigns.size() == 4);
    REQUIRE(m.cflIdx.size() == 4);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
}

TEST_CASE("P3-8v: HBD 12-bit 4:2:0 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 12;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const CflTarget420Hbd t = cflTarget420Hbd(W, H, px, py, 4, -3, bd);
    REQUIRE(t.signs == 6);
    REQUIRE(t.idx == 0x32);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x32);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(40 + rr) * cw + 56 + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

// P3-8p: independent chroma UV mode search on HBD (10/12-bit) 4:2:0 keyframe
// 64x64 lossy leaves (32x32 chroma block, TX_32X32). Target leaf 3 at (64,64)
// of 128x128 (leaf order 0:(0,0), 1:(64,0), 2:(0,64), 3:(64,64)); its above
// row is the bottom row of leaf 1's chroma block and its left column is leaf
// 2's right column. hasTop and hasLeft are true; haveTR is false at the right
// frame edge (px + 64 == W) and haveBL is always false for a 64x64 leaf.
TEST_CASE("P3-8p: HBD 10-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    const int cw = W / 2;
    std::vector<std::uint16_t> bu, bv;
    // Above leaf (64,0): two vertical bands 60 (x 32..47) / 200 (x 48..63) so
    // the target above row is a strong step along x. Left leaf (0,64): two
    // horizontal bands 40 (y 32..47) / 220 (y 48..63) so the left column is
    // unlike the above row. Above-left leaf (0,0) is a flat 100. The pure
    // vertical copy (angle 0) then reproduces the target exactly and no other
    // mode does: H copies the left column, PAETH mixes above/left/above-left,
    // DC averages, and angled V deltas shift the above samples.
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 4, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    REQUIRE(m.eobsU.size() == 4);
    REQUIRE(m.eobsV.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 32; ++rr)
        for (int cc = 0; cc < 32; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8p: HBD 10-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    const int cw = W / 2;
    std::vector<std::uint16_t> bu, bv;
    // Above leaf (64,0) flat 100, left leaf (0,64) two horizontal bands
    // 40/220, above-left leaf (0,0) flat 140 (so PAETH is not an exact copy of
    // the left column). The pure horizontal copy (angle 0) reproduces the
    // two-band target exactly; V predicts the flat above row, PAETH mixes the
    // above/left/above-left samples, and angled H deltas shift the left rows.
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        if (x < 32 && y < 32) return 140;
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 4, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 32; ++rr)
        for (int cc = 0; cc < 32; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8p: HBD 10-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    std::vector<std::uint16_t> bu, bv;
    // Above leaf two vertical bands 60/200, left leaf two horizontal bands
    // 40/220, above-left leaf flat 100. The four quadrants of the PAETH
    // predictor take different choices among above/left/above-left, so the
    // target is not a copy of any single edge.
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 4, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8p: HBD 10-bit 4:2:0 keyframe 64x64 leaf chroma search selects a UV angle delta") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    std::vector<std::uint16_t> bu, bv;
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    // P3-8m gotcha: at 10-bit the zero-distortion target angle +3 is the RD
    // winner (the angle symbol rate dominates the negative deltas).
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 3, 0, bd, 4, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8p: HBD 64x64 leaf coded chroma residual under a non-DC UV mode uses TX_32X32") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    std::vector<std::uint16_t> bu, bv;
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 64, bd, 4, &bu, &bv, 8, 8);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8p: HBD 12-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 12;
    const int cw = W / 2;
    std::vector<std::uint16_t> bu, bv;
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 4, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 32; ++rr)
        for (int cc = 0; cc < 32; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8p: HBD 10-bit 4:2:0 64x64 keyframe leaf chroma search selects the top-right count on a non-rightmost leaf") {
    const int W = 192, H = 128, px = 64, py = 64, target = 4, bd = 10;
    std::vector<std::uint16_t> bu, bv;
    // 192x128 = 3x2 SBs, six 64x64 leaves: 0:(0,0) 1:(64,0) 2:(128,0)
    // 3:(0,64) 4:(64,64) 5:(128,64). Target leaf 4 has above row x 32..95:
    // leaf 1 (x 32..63) a low ramp 40..102 and leaf 2 (x 64..95) a high ramp
    // 200..231, and left column from leaf 3 a vertical ramp 150..243.
    // UV_D45_PRED at angle 0 reads above[x + y + 1] up to index 63, so the
    // top-right 32 samples (above[32..63] from leaf 2) are required for the
    // exact target: haveTR = hasTop && px + 64 < W and nTR = min(32,
    // (W - (px + 64)) / 2) = 32. With nTR = 0 the right half of the block
    // would not match.
    fillChroma420Hbd(W, H, bd, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return 40 + 2 * (x - 32);
        if (x >= 64 && x < 96 && y < 32) return 200 + (x - 64);
        if (x < 32 && y >= 32) return 150 + 3 * (y - 32);
        return 100;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, bd, 6, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 6);
    REQUIRE(m.uvModes.size() == 6);
    REQUIRE(m.uvAngles.size() == 6);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8p: HBD flat 104x72 partial-edge 64x64 leaf keeps UV_DC_PRED and flat recon") {
    // 104x72 4:2:0: leaf 0 (0,0) is a full 64x64 leaf and leaf 1 (64,0) is a
    // partial 64x64 leaf with only 40 luma (20 chroma) columns visible; the
    // bottom row is 13 8x8 leaves (15 leaves total). The flat chroma source
    // (512 at 10-bit) keeps UV_DC_PRED on every leaf with no residual; leaf 1
    // exercises the visible-region fast cost (20x32), the masked residual/SSE
    // and the visible-only recon write.
    const int W = 104, H = 72, bd = 10;
    const int flat = 1 << (bd - 1);
    std::vector<std::uint16_t> y((std::size_t)W * H, (std::uint16_t)flat);
    std::vector<std::uint16_t> uv((std::size_t)(W / 2) * (H / 2), (std::uint16_t)flat);
    TxtRun r = runTxt(W, H, false, y, uv, uv, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 15);
    REQUIRE(m.uvModes.size() == 15);
    REQUIRE(m.uvAngles.size() == 15);
    for (int i = 0; i < 15; ++i) {
        CAPTURE(i);
        CHECK(m.uvModes[i] == static_cast<int>(entropy::UV_DC_PRED));
        CHECK(m.uvAngles[i] == 0);
        CHECK(m.eobsU[i] == 0);
        CHECK(m.eobsV[i] == 0);
    }
    int diff = 0;
    for (std::size_t i = 0; i < r.recU.size(); ++i) {
        diff += (r.recU[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
        diff += (r.recV[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
    }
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

// P3-8m: independent chroma UV mode search on the HBD (10-bit and 12-bit)
// 4:2:0 keyframe 16x16 lossy leaf (8x8 chroma block, TX_8X8). Target leaf 17
// at (112,80) of 128x96: leaf order is 0:(0,0) 64x64, 1:(64,0) 64x64, then
// rows y=64 and y=80 as 16x16 leaves; leaves 15 (112,64) above and 16 (96,80)
// left are searched too. The chroma block is at uvX=56, uvY=40.
TEST_CASE("P3-8m: HBD 10-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBase(cw, ch, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(40 + rr) * cw + 56 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8m: HBD 10-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    // P3-8v fix-forward: once the HBD 4:2:0 leaves also run the CFL candidate,
    // the default-gradient base makes the left neighbour (leaf 16) choose CFL,
    // so the target's left column becomes a real ramp. The port's chroma
    // coefficient-bit estimate uses the fixed zero txb-skip context (named
    // pre-existing limit), which can rank a one-coefficient residual (H_PRED
    // with an angle delta) below an all-zero block when the column has slope.
    // Build the target over a base whose left region is constant 200 while the
    // above region is vertical stripes 20/1000, so the horizontal copy is the
    // unique zero-residual predictor and every H angle delta ties at eob 0
    // (angle 0 then wins on the angle-delta rate).
    std::vector<std::uint16_t> bu, bv;
    fillChroma420Hbd(W, H, bd, bu, bv, [](int x, int y) {
        if (y >= 32 && y < 40 && x >= 56 && x < 64) return (x & 1) ? 1000 : 20;
        return 200;
    });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8m: HBD 10-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8m: HBD 10-bit 4:2:0 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    // P3-8p fix-forward of the fixture: the 64x64 leaves above the target now
    // run the independent chroma search, which changes the reconstructed edge
    // the target is built from. On the default gradient the shifted V
    // predictions become nearly identical (angle 0/+2 differ in one sample),
    // so the RD winner is no longer the zero-residual angle candidate. The
    // alternating above-row base makes the +3 angle delta uniquely
    // zero-residual again.
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBase(cw, ch, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 3, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8m: HBD 10-bit 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_8X8") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    // P3-8p fix-forward of the fixture: the 64x64 leaves above the target
    // now run the independent chroma search, which can push the default
    // gradient's V prediction to the 10-bit ceiling so a +192 corner delta
    // clamps to zero on V. A mid-range base keeps both planes away from the
    // clamp so the +192 residual stays exact on U and V.
    std::vector<std::uint16_t> bu, bv;
    fillChroma420Hbd(W, H, bd, bu, bv,
                     [](int x, int y) { return 300 + ((x * 7 + y * 3) & 127); });
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 192, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8m: HBD flat chroma keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    const int flat = 1 << (bd - 1);
    std::vector<std::uint16_t> y((std::size_t)W * H, (std::uint16_t)flat);
    std::vector<std::uint16_t> uv((std::size_t)cw * ch, (std::uint16_t)flat);
    TxtRun r = runTxt(W, H, false, y, uv, uv, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8p: HBD flat chroma keeps UV_DC_PRED on 64x64 keyframe leaves") {
    // 128x128 has four 64x64 leaves only; with flat chroma (512 at 10-bit) the
    // independent 64x64-leaf chroma search keeps UV_DC_PRED on every leaf with
    // no residual, and the recon equals the flat source.
    const int W = 128, H = 128, bd = 10;
    const int flat = 1 << (bd - 1);
    std::vector<std::uint16_t> y((std::size_t)W * H, (std::uint16_t)flat);
    std::vector<std::uint16_t> uv((std::size_t)(W / 2) * (H / 2), (std::uint16_t)flat);
    TxtRun r = runTxt(W, H, false, y, uv, uv, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    REQUIRE(m.eobsU.size() == 4);
    REQUIRE(m.eobsV.size() == 4);
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(m.uvModes[i] == static_cast<int>(entropy::UV_DC_PRED));
        CHECK(m.uvAngles[i] == 0);
        CHECK(m.eobsU[i] == 0);
        CHECK(m.eobsV[i] == 0);
    }
    int diff = 0;
    for (std::size_t i = 0; i < r.recU.size(); ++i) {
        diff += (r.recU[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
        diff += (r.recV[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
    }
    CHECK(diff == 0);
}

TEST_CASE("P3-8m: HBD 12-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 12;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBase(cw, ch, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8n: HBD 10-bit 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    // 72x72 4:2:0: one 64x64 leaf plus 17 8x8 leaves; leaf 17 at (64,64) has a
    // 4x4 chroma block at (32,32) with TX_4X4 and luma-based 8x8 availability
    // (no top-right or bottom-left pixels on the frame edge).
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 32, 32, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8n: HBD 10-bit 8x8 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8n: HBD 10-bit 8x8 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8n: HBD 10-bit 8x8 leaf coded chroma residual under a non-DC UV mode uses TX_4X4") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 32, 32, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    // A vertical ramp offset over the 4x4 chroma block (row r: +64*r in U,
    // -64*r in V) lets a non-DC directional/smooth chroma mode win while
    // forcing a coded residual with eob > 0; the offset stays inside the
    // 10-bit range.
    std::vector<std::uint16_t> tu = c.u, tv = c.v;
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            const int d = 64 * rr;
            tu[i] = static_cast<std::uint16_t>(c.u[i] + d);
            tv[i] = static_cast<std::uint16_t>(c.v[i] - d);
        }
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, tu, tv, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8n: HBD flat chroma keeps the independent UV_DC_PRED winner on the 8x8 leaves") {
    const int W = 72, H = 72, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    const int flat = 1 << (bd - 1);
    std::vector<std::uint16_t> y((std::size_t)W * H, (std::uint16_t)flat);
    std::vector<std::uint16_t> uv((std::size_t)cw * ch, (std::uint16_t)flat);
    TxtRun r = runTxt(W, H, false, y, uv, uv, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8n: HBD 12-bit 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 12;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 32, 32, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8n: HBD 80x72 mixed geometry searches the 8x8 leaf chroma and the 64x64 leaf chroma") {
    // 80x72 4:2:0: leaf 0 is 64x64, then four 16x16 leaves, then ten 8x8
    // leaves along the bottom row. Leaf (8,64) is an 8x8 leaf with a 4x4
    // chroma block whose top-right pixels exist (above row is inside the 64x64
    // leaf) while bottom-left does not (bottom frame edge). P3-8p: leaf 0 now
    // runs the independent 64x64-leaf chroma search too; on this fixture it
    // selects UV_H_PRED at angle 0 (it was UV_DC_PRED before P3-8p).
    const int W = 80, H = 72, bd = 10;
    int lumaB = 0;
    const int target = hbdLeafIndexAt420(W, H, 8, 64, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target >= 0);
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 4, 32, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, 8, 64, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 15, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 15);
    REQUIRE(m.uvModes.size() == 15);
    REQUIRE(m.uvAngles.size() == 15);
    CAPTURE(target);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[0] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[0] == 0);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 4 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8n: HBD 10-bit 8x8 leaf chroma search selects a UV angle delta with zero residual") {
    // 72x72 target leaf 17 with the V-base fixture: the target block is the
    // V_PRED predictor at angle +3 of the reconstructed edges, so the zero-
    // residual mode is the angle-delta candidate.
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 32, 32, bd, bu, bv);
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 3, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8n: HBD 88x72 16x16 leaf chroma search clamps top-right pixels to the frame edge") {
    // 88x72 4:2:0: leaf 4 at (64,16) is a 16x16 leaf with an 8x8 chroma block
    // at (32,8). Its above-right reference row starts at chroma (40,7): only
    // four top-right chroma pixels exist before the frame's right edge
    // (cw = 44), while the luma availability table says have_tr = 1. The
    // reference clamps n_topright_px to xr = cw - (uvX + 8) = 4
    // (reconintra.c:1739-1754, :1804-1820). Before the P3-8n fix-forward the
    // search read 8 top-right pixels past the row and its recon disagreed with
    // libdav1d/libaom. The target block is the D45_PRED predictor (angle 0) of
    // the reconstructed edges, which consumes the top-right pixels.
    const int W = 88, H = 72, px = 64, py = 16, bd = 10;
    int lumaB = 0;
    const int target = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 4);
    const int cw = W / 2;
    const HbdChromaTarget c = hbdChromaTarget420(
        W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, bd, 24);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 24);
    REQUIRE(m.uvModes.size() == 24);
    REQUIRE(m.uvAngles.size() == 24);
    REQUIRE(m.eobsU.size() == 24);
    REQUIRE(m.eobsV.size() == 24);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(8 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

// P3-8r: HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves. The 8x8 chroma
// block sits at luma coordinates and runs the shared independent chroma
// search with DB = 8 / TX_8X8 and the luma 8x8 availability tables; CFL is not
// searched on the HBD path. The target fixtures mirror P3-8q on the HBD chain.
TEST_CASE("P3-8r: HBD 10-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    // Steeper horizontal base gradient than the default fixture: the exact
    // V_PRED angle-0 copy has zero residual, and its all-zero TX_8X8
    // coefficient estimate is costlier than a one-coefficient residual under
    // an angle delta, so the RD only prefers the exact vertical copy when the
    // alternative angle's chroma SSE is clearly larger.
    std::vector<std::uint16_t> ub, vb;
    fillChroma444Hbd(W, H, bd, ub, vb, [](int x, int y) {
        return (x * 100 + y * 28 + 116) & 1023;
    });
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &ub, &vb);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 10-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 10-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 10-bit 4:4:4 keyframe 8x8 leaf chroma search selects a UV angle delta") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == -3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 10-bit 4:4:4 8x8 leaf coded chroma residual under a non-DC UV mode uses TX_8X8") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    // A +192 perturbation on the target's top-left sample forces chroma
    // coefficients through the UV-derived tx type of the chosen non-DC mode.
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 192, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8r: HBD flat 4:4:4 chroma keeps UV_DC_PRED on 8x8 keyframe leaves") {
    const int W = 72, H = 72, target = 17, bd = 10;
    const std::vector<std::uint16_t> flat((std::size_t)W * H, 512);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (r.recU[i] != 512) ? 1 : 0;
            diff += (r.recV[i] != 512) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 88x72 4:4:4 8x8 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 88x72 4:4:4: target leaf 21 at (64,64) is an 8x8 leaf. Its above row
    // y = 63, x = 64..79 comes from the 16x16 leaf at (64,48); the first eight
    // pixels are the top edge and the next eight are the top-right reference
    // (px + 8 = 72 < 88, nTR = 8). D45 at angle 0 reads above[x+y+1] up to
    // index 15, so all eight top-right pixels are required.
    const int W = 88, H = 72, px = 64, py = 64, bd = 10;
    int lumaB = 0;
    const int target = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 21);
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, bd, 24);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 24, true);
    REQUIRE(m.uvModes.size() == 24);
    REQUIRE(m.uvAngles.size() == 24);
    REQUIRE(m.eobsU.size() == 24);
    REQUIRE(m.eobsV.size() == 24);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 72x72 4:4:4 8x8 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 72x72 4:4:4: target leaf 3 at (64,16) is an 8x8 leaf. Its left column
    // x = 63, y = 16..31 comes from the 64x64 leaf at (0,0); the next eight
    // pixels below the block (x = 63, y = 24..31) are the bottom-left
    // reference (py + 8 = 24 < 72, nBL = 8). Only p_angle > 180 consumes the
    // bottom-left pixels, so the target is the UV_D203_PRED predictor.
    const int W = 72, H = 72, px = 64, py = 16, bd = 10;
    int lumaB = 0;
    const int target = hbdLeafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 3);
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8r: HBD 12-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 12;
    std::vector<std::uint16_t> ub, vb;
    fillChroma444Hbd(W, H, bd, ub, vb, [](int x, int y) {
        return (x * 100 + y * 28 + 116) & 1023;
    });
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &ub, &vb);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

// P3-8t: HBD (10/12-bit) 4:4:4 keyframe 16x16 lossy leaves. The 16x16 chroma
// block sits at luma coordinates and runs the shared independent chroma
// search with DB = 16 / TX_16X16 and the luma 16x16 availability tables; CFL
// is not searched on the HBD path. The target fixtures mirror P3-8s on the
// HBD chain.

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;

    // Steeper base gradient (the P3-8r steep base): the exact V_PRED angle-0
    // copy has zero residual and the alternative angle's chroma SSE is
    // clearly larger, so the RD prefers the exact vertical copy.
    std::vector<std::uint16_t> ub, vb;
    fillChroma444Hbd(W, H, bd, ub, vb, [](int x, int y) {
        return (x * 100 + y * 28 + 116) & 1023;
    });
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 10, &ub, &vb);

    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);

    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;

    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 10);

    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);

    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;

    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 10);

    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);

    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;

    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3, 0, bd, 10);

    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);

    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == -3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_16X16") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;

    // A 4x4 patch of +640 (10-bit) around the target's top-left sample forces
    // chroma coefficients through the UV-derived tx type of the chosen non-DC
    // mode at TX_16X16 (a single corner sample quantizes away at qindex 100).
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 640, bd, 10, nullptr,
        nullptr, 4, 4);

    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);

    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8t: HBD flat 4:4:4 chroma keeps UV_DC_PRED on 16x16 keyframe leaves") {
    const int W = 80, H = 80, target = 9, bd = 10;

    // Flat 512 chroma with a cosine-bump luma tile whose target leaf luma mode
    // is DC_PRED: with zero chroma residual the independent UV search picks
    // the cheapest luma-conditioned UV symbol rate (product_coding_loop.c:7710-
    // 7727), which for luma DC_PRED is UV_DC_PRED. Flat chroma under the
    // default (directional-luma) srcY is covered by the next test.
    const std::vector<std::uint16_t> flat((std::size_t)W * H, 512);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, 64, 64, 16);
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.yModes[target]);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.yModes[target] == static_cast<int>(entropy::DC_PRED));
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (r.recU[i] != 512) ? 1 : 0;
            diff += (r.recV[i] != 512) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 16x16 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 96x80 4:4:4: target leaf 5 at (64,32) is a 16x16 leaf. Its above row
    // y = 31, x = 64..79 comes from the 16x16 leaf at (64,16) and the next
    // sixteen pixels x = 80..95 from the 16x16 leaf at (80,16): px + 16 = 80
    // < 96, nTR = 16. D45 at angle 0 reads above[x+y+1] up to index 31, so all
    // sixteen top-right pixels must come from the frame (not zero padding).
    const int W = 96, H = 80, px = 64, py = 32, target = 5, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, bd, 15);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 15, true);
    REQUIRE(m.uvModes.size() == 15);
    REQUIRE(m.uvAngles.size() == 15);
    REQUIRE(m.eobsU.size() == 15);
    REQUIRE(m.eobsV.size() == 15);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 16x16 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 96x80 leaf 5 at (64,32): left column x = 63, y = 32..47 comes from the
    // 16x16 leaf at (32,32) and y = 48..63 from the 16x16 leaf at (32,48):
    // py + 16 = 48 < 80, nBL = 16. D203 reads the bottom-left pixels.
    const int W = 96, H = 80, px = 64, py = 32, target = 5, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0, 0, bd, 15);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 15, true);
    REQUIRE(m.uvModes.size() == 15);
    REQUIRE(m.uvAngles.size() == 15);
    REQUIRE(m.eobsU.size() == 15);
    REQUIRE(m.eobsV.size() == 15);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 10-bit 4:4:4 16x16 leaf chroma search clamps top-right pixels to the frame edge") {
    // 88x80 leaf 17 at (64,64): the right frame edge leaves only eight
    // top-right pixels: nTR = min(16, 88 - (64 + 16)) = 8. D45 at angle 0
    // uses the available eight and the reference clamps the rest.
    const int W = 88, H = 80, px = 64, py = 64, target = 17, bd = 10;
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, bd, 20);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 20, true);
    REQUIRE(m.uvModes.size() == 20);
    REQUIRE(m.uvAngles.size() == 20);
    REQUIRE(m.eobsU.size() == 20);
    REQUIRE(m.eobsV.size() == 20);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD 12-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 12;
    std::vector<std::uint16_t> ub, vb;
    fillChroma444Hbd(W, H, bd, ub, vb, [](int x, int y) {
        return (x * 100 + y * 28 + 116) & 1023;
    });
    const HbdChromaTarget444 c = hbdChromaTarget444(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 10, &ub, &vb);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);

    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8t: HBD flat 4:4:4 chroma under directional luma picks the luma-conditioned cheapest UV mode") {
    const int W = 80, H = 80, target = 9, bd = 10;
    // The default srcY luma gives leaf 9 (64,64) luma mode V_PRED (measured
    // yModes[9] = 1). Flat chroma has zero residual under every candidate, so
    // the independent UV search picks the cheapest luma-conditioned UV symbol
    // rate (product_coding_loop.c:7710-7727): the default uv_mode_cdf row for
    // cfl_allowed = 1 / luma V_PRED gives UV_V_PRED about 46% prior versus
    // about 14% for UV_DC_PRED, so measured candidate rates are UV_DC_PRED
    // 1,459 bits and UV_V_PRED angle 0 1,132 bits (both cb = cr = 3,243, sse
    // 0), and UV_V_PRED angle 0 wins. UV_V_PRED angle 0 is also cheaper than
    // the angle-delta variants (2,079+ bits) because the delta costs extra.
    const std::vector<std::uint16_t> flat((std::size_t)W * H, 512);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CAPTURE(m.yModes[target]);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.yModes[target] == static_cast<int>(entropy::V_PRED));
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (r.recU[i] != 512) ? 1 : 0;
            diff += (r.recV[i] != 512) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8w: HBD 10-bit 4:4:4 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 4, -3, bd);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.uvAngles.size() == 10);
    REQUIRE(m.cflSigns.size() == 10);
    REQUIRE(m.cflIdx.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x32);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

// P3-8z: mapped independent chroma UV mode search on the HBD (10/12-bit) 4:2:2
// keyframe 16x16 and 8x8 lossy leaves. The target chroma block sits at
// half-width / full-height coordinates (uvX = px / 2, uvY = py): 8x16 at
// TX_8X16 for a 16x16 luma leaf and 4x8 at TX_4X8 for an 8x8 leaf. The target
// chroma is the exact independent predictor (uvMode, angle) of the
// reconstructed 4:2:2 chroma edges built from a first 4:2:2 walk, so the
// searched mode/copy is the zero-residual candidate. The read-back decodes the
// emitted UV mode/angle and the TX_8X16 / TX_4X8 chroma coefficients.
TEST_CASE("P3-8z: HBD 10-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2, ch = H;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 56, 80, bd, bu, bv);
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(80 + rr) * cw + 56 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8z: HBD 10-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    // Left region constant 200 while the above neighbour's 8x16 chroma block
    // (x 56..63, y 64..79) is vertical stripes 20/1000: the horizontal copy is
    // the unique zero-residual predictor (H angle deltas tie at eob 0 when the
    // left column is constant, so angle 0 wins on the angle-delta rate).
    std::vector<std::uint16_t> bu, bv;
    fillChroma422Hbd(W, H, bd, bu, bv, [](int x, int y) {
        if (y >= 64 && y < 80 && x >= 56 && x < 64) return (x & 1) ? 1000 : 20;
        return 200;
    });
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8z: HBD 10-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, bd, 18);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8z: HBD 10-bit 4:2:2 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2, ch = H;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 56, 80, bd, bu, bv);
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 3, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 3);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8z: HBD 10-bit 4:2:2 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_8X16") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    std::vector<std::uint16_t> bu, bv;
    fillChroma422Hbd(W, H, bd, bu, bv,
                     [](int x, int y) { return 300 + ((x * 7 + y * 3) & 127); });
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 192, bd, 18, &bu, &bv, 2, 2);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CAPTURE(m.eobsU[target]);
    CAPTURE(m.eobsV[target]);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8z: HBD 10-bit 4:2:2 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2, ch = H;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 32, 64, bd, bu, bv);
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.eobsU.size() == 18);
    REQUIRE(m.eobsV.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (r.recU[i] != c.u[i]) ? 1 : 0;
            diff += (r.recV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8z: HBD 12-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 12;
    const int cw = W / 2, ch = H;
    std::vector<std::uint16_t> bu, bv;
    hbdChromaVBaseAt(cw, ch, 56, 80, bd, bu, bv);
    const HbdChromaTarget422 c = hbdChromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, bd, 18, &bu, &bv);
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    TxtRun r = runTxt(W, H, false, y, c.u, c.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8z: HBD flat 4:2:2 chroma keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, target = 17, bd = 10;
    const int cw = W / 2, ch = H;
    const int flat = 1 << (bd - 1);
    std::vector<std::uint16_t> y((std::size_t)W * H, (std::uint16_t)flat);
    std::vector<std::uint16_t> uv((std::size_t)cw * ch, (std::uint16_t)flat);
    TxtRun r = runTxt(W, H, false, y, uv, uv, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    int diff = 0;
    for (std::size_t i = 0; i < r.recU.size(); ++i) {
        diff += (r.recU[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
        diff += (r.recV[i] != static_cast<std::uint16_t>(flat)) ? 1 : 0;
    }
    CHECK(diff == 0);
}

TEST_CASE("P3-8z: HBD 4:2:2 64x64 keyframe leaf keeps UV_DC_PRED") {
    // Control: the mapped 4:2:2 independent search runs on the 8x8 and 16x16
    // lossy leaves only; a 64x64 4:2:2 leaf (two TX_32X32 chroma TUs per plane)
    // keeps its UV_DC_PRED fallback.
    const int W = 128, H = 128, bd = 10;
    const int cw = W / 2, ch = H;
    const int maxv = (1 << bd) - 1;
    const std::vector<std::uint16_t> y = hbdDefaultY(W, H, bd);
    const std::vector<std::uint16_t> defU = hbdDefaultChromaU(cw, ch, bd);
    std::vector<std::uint16_t> defV(defU.size());
    for (std::size_t i = 0; i < defU.size(); ++i)
        defV[i] = static_cast<std::uint16_t>(maxv - defU[i]);
    TxtRun r = runTxt(W, H, false, y, defU, defV, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4, false, true);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.uvAngles.size() == 4);
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(m.uvModes[i] == static_cast<int>(entropy::UV_DC_PRED));
        CHECK(m.uvAngles[i] == 0);
    }
}

TEST_CASE("P3-8w: HBD 4:4:4 16x16 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // U stays flat 512 (alpha 0); V carries alpha +4 (magnitude 3): joint sign
    // 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 0, 4, bd);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.cflSigns.size() == 10);
    REQUIRE(m.cflIdx.size() == 10);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 1);
    CHECK(m.cflIdx[target] == 0x03);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            CHECK(r.recU[i] == 512);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8w: HBD 10-bit 4:4:4 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 3, 2, bd);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 7);
    CHECK(m.cflIdx[target] == 0x21);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8w: HBD 4:4:4 16x16 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // A +160 patch on the top-left 4x4 of the 16x16 chroma block keeps the CFL
    // winner but forces coded residual in both chroma planes. The exact alpha
    // magnitudes depend on the R-D tradeoff the patch introduces, so this
    // case asserts the CFL winner and coded eobs while the exact-target cases
    // above pin the selected signs/index. The CFL tx type is DCT_DCT
    // (product_coding_loop.c:3750) and the chroma coefficient direction is
    // uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 4, -3, bd, 160, 4, 4);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.cflSigns.size() == 10);
    REQUIRE(m.cflIdx.size() == 10);
    REQUIRE(m.eobsU.size() == 10);
    REQUIRE(m.eobsV.size() == 10);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] >= 0);
    CHECK(m.cflIdx[target] >= 0);
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8w: HBD flat 4:4:4 chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const std::vector<std::uint16_t> flat((std::size_t)W * H, 512);
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.cflSigns.size() == 10);
    REQUIRE(m.cflIdx.size() == 10);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8w: HBD 4:4:4 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 64);
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 4, -3, bd);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4, true);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.cflSigns.size() == 4);
    REQUIRE(m.cflIdx.size() == 4);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
}

TEST_CASE("P3-8w: HBD 12-bit 4:4:4 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9, bd = 12;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // U +3 / V -3: magnitudes 3 and 3 (c = 2), inside the reach of the
    // md_cfl_rd_pick_alpha early exit (product_coding_loop.c:3566-3568:
    // c > itr_th (2) && progress < c). The exact alpha is therefore always
    // evaluated. A +4 U alpha (c = 3) can be skipped when progress < 3, which
    // is reference search behavior; the 10-bit 16x16 case above reaches c = 3.
    const CflTarget444Hbd t = cflTarget444Hbd(W, H, px, py, 3, -3, bd);
    REQUIRE(t.signs == 6);
    REQUIRE(t.idx == 0x22);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 10, true);
    REQUIRE(m.uvModes.size() == 10);
    REQUIRE(m.cflSigns.size() == 10);
    REQUIRE(m.cflIdx.size() == 10);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x22);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(py + rr) * W + px + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

// P3-8aa: mapped CFL chroma search on the HBD (10/12-bit) 4:2:2 keyframe 16x16
// and 8x8 lossy leaves. The target chroma block sits at half-width /
// full-height coordinates (uvX = px / 2, uvY = py): 8x16 at TX_8X16 for a
// 16x16 luma leaf and 4x8 at TX_4X8 for an 8x8 leaf. The target chroma is the
// exact HBD CFL prediction built from the target leaf's luma reconstruction
// over a flat mid-grey chroma base (DC predictor 1 << (bd - 1)), using the
// mapped 4:2:2 AC input: horizontal uint16 luma pair average at Q3 followed by
// the block average subtraction. The read-back consumes the UV mode symbol
// followed by readCflAlphas whenever UV_CFL_PRED is decoded.
TEST_CASE("P3-8aa: HBD 10-bit 4:2:2 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 4, -3, bd);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CAPTURE(m.cflSigns[target]);
    CAPTURE(m.cflIdx[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x32);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(80 + rr) * cw + 56 + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8aa: HBD 16x16 4:2:2 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2;
    const int mid = 1 << (bd - 1);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // U stays flat mid (alpha 0); V carries alpha +4 (magnitude 3): joint sign
    // 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 0, 4, bd);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.cflSigns[target]);
    CAPTURE(m.cflIdx[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 1);
    CHECK(m.cflIdx[target] == 0x03);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(80 + rr) * cw + 56 + cc;
            CHECK(r.recU[i] == static_cast<std::uint16_t>(mid));
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8aa: HBD 10-bit 4:2:2 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17, bd = 10;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 3, 2, bd);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CAPTURE(m.cflSigns[target]);
    CAPTURE(m.cflIdx[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 7);
    CHECK(m.cflIdx[target] == 0x21);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    // 4x8 chroma block at (32, 64) of the 36x72 chroma plane.
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            CAPTURE(rr);
            CAPTURE(cc);
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8aa: HBD 10-bit 4:2:2 16x16 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    // A +40 (10-bit units) patch on the top-left 4x4 of the 8x16 chroma block
    // keeps the CFL winner but forces coded residual in both chroma planes at
    // TX_8X16. The CFL tx type is DCT_DCT (product_coding_loop.c:3750) and the
    // chroma coefficient direction is uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 4, -3, bd, 40, 4, 4);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.cflSigns[target]);
    CAPTURE(m.cflIdx[target]);
    CAPTURE(m.eobsU[target]);
    CAPTURE(m.eobsV[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] >= 0);
    CHECK(m.cflIdx[target] >= 0);
    CHECK(m.eobsU[target] > 0);
    CHECK(m.eobsV[target] > 0);
}

TEST_CASE("P3-8aa: HBD flat 4:2:2 chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 10;
    const int cw = W / 2, ch = H;
    const int mid = 1 << (bd - 1);
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    std::vector<std::uint16_t> flat((std::size_t)cw * ch, static_cast<std::uint16_t>(mid));
    TxtRun r = runTxt(W, H, false, y, flat, flat, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.uvAngles.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
}

TEST_CASE("P3-8aa: HBD 12-bit 4:2:2 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17, bd = 12;
    const int cw = W / 2;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 16);
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 4, -3, bd);
    REQUIRE(t.signs == 6);
    REQUIRE(t.idx == 0x32);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 18, false, true);
    REQUIRE(m.uvModes.size() == 18);
    REQUIRE(m.cflSigns.size() == 18);
    REQUIRE(m.cflIdx.size() == 18);
    CAPTURE(m.uvModes[target]);
    CAPTURE(m.uvAngles[target]);
    CAPTURE(m.cflSigns[target]);
    CAPTURE(m.cflIdx[target]);
    CHECK(m.uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.uvAngles[target] == 0);
    CHECK(m.cflSigns[target] == 6);
    CHECK(m.cflIdx[target] == 0x32);
    CHECK(m.eobsU[target] == 0);
    CHECK(m.eobsV[target] == 0);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(80 + rr) * cw + 56 + cc;
            CHECK(r.recU[i] == t.u[i]);
            CHECK(r.recV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8aa: HBD 4:2:2 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3, bd = 10;
    const std::vector<std::uint16_t> y = hbdLumaTileBump(W, H, bd, px, py, 64);
    const CflTarget422Hbd t = cflTarget422Hbd(W, H, px, py, 4, -3, bd);
    TxtRun r = runTxt(W, H, false, y, t.u, t.v, 100, bd, 0, 1);
    REQUIRE(r.tile.size() > 0u);
    const HbdChromaRead m = readHbdChromaTile(r, 4, false, true);
    REQUIRE(m.uvModes.size() == 4);
    REQUIRE(m.cflSigns.size() == 4);
    REQUIRE(m.cflIdx.size() == 4);
    CHECK(m.uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(m.cflSigns[target] == -1);
    CHECK(m.cflIdx[target] == -1);
}
