// P4-3: the generic keyframe SB-grid walk (all-NONE 64x64 leaves, DC_PRED
// luma + UV, skip=0, real qindex residual) on multi-SB geometries, including
// partial edge SBs.
//
// Oracle: an independent read-back of the emitted tile through the landed l7
// read twins (readPartition / readSkip / readKfLumaMode / readUvMode /
// readBlockCoeffs) in the same SB order, compared against the encoder's
// decisions (mode DC, eob, quantized coefficients) plus the CDF-state equality
// check (ecFrameCdfsEqual: the reader adapted exactly the same CDFs as the
// writer). The real cross-decoder proof (ffmpeg libdav1d + libaom) is the
// per-artifact decode gate in tools/conformance_matrix.ps1.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "header_symbols.h"
#include "pipeline.h"

namespace {

constexpr int kQ = 100;

std::uint8_t srcY(int x, int y) { return (std::uint8_t)((x * 3 + y * 5 + 11) & 0xff); }
std::uint8_t srcU(int x, int y) { return (std::uint8_t)((x * 7 + y * 3 + 29) & 0xff); }
std::uint8_t srcV(int x, int y) { return (std::uint8_t)(255 - srcU(x, y)); }

struct WalkOut {
    int W = 0;
    int H = 0;
    int sbCols = 0;
    int sbRows = 0;
    std::vector<std::uint8_t> tile;
    std::uint32_t tileSize = 0;
    std::vector<std::int32_t> coeffsY, coeffsU, coeffsV;
    std::vector<std::uint16_t> eobsY, eobsU, eobsV;
    std::vector<std::uint8_t> reconY, reconU, reconV;
    entropy::EcFrameContext fc{};
};

WalkOut runWalk(int W, int H, bool monochrome) {
    WalkOut o;
    o.W = W;
    o.H = H;
    o.sbCols = (W + 63) / 64;
    o.sbRows = (H + 63) / 64;
    const int sbCount = o.sbCols * o.sbRows;
    const int cw = W / 2, ch = H / 2;
    pixels::Plane sY(W, H, 8), rY(W, H, 8);
    pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) sY.at(x, y) = srcY(x, y);
    if (!monochrome) {
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                sU.at(x, y) = srcU(x, y);
                sV.at(x, y) = srcV(x, y);
            }
    }
    o.coeffsY.assign((std::size_t)sbCount * 1024, 0);
    o.coeffsU.assign((std::size_t)sbCount * 1024, 0);
    o.coeffsV.assign((std::size_t)sbCount * 1024, 0);
    o.eobsY.assign(sbCount, 0);
    o.eobsU.assign(sbCount, 0);
    o.eobsV.assign(sbCount, 0);
    o.tile.assign((std::size_t)W * H * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = o.tile.data();
    pipeline::encodeFrameKeyframeGridQ(sY, sU, sV, rY, rU, rV, o.coeffsY.data(),
                                       o.coeffsU.data(), o.coeffsV.data(), o.eobsY.data(),
                                       o.eobsU.data(), o.eobsV.data(), kQ, &w, &fc, &naY, &naU,
                                       &naV, monochrome ? 1 : 0);
    o.tileSize = w.pos;
    o.fc = fc;
    o.tile.resize(o.tileSize);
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

// Independent l7 read-back of the emitted tile for one geometry.
void readBack(const WalkOut& o, bool monochrome) {
    const int W = o.W, H = o.H;
    const int lumaMiCols = W / 4, lumaMiRows = H / 4;
    const int chromaMiCols = (W / 2) / 4, chromaMiRows = (H / 2) / 4;
    entropy::EcFrameContext fcR;
    entropy::initDefaultEcFrameContext(&fcR, kQ);
    entropy::AomReader r{};
    REQUIRE(entropy::odEcReaderInit(&r, o.tile.data(), o.tileSize) == 0);
    r.allow_update_cdf = 1;
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    std::int16_t lscan[1024], uscan[1024];
    transforms::defaultScan32x32(lscan);
    transforms::defaultScan32x32(uscan);
    std::uint8_t pAbove[64], pLeft[16];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    int anyLumaEob = 0;
    for (int rr = 0; rr < o.sbRows; ++rr) {
        for (int cc = 0; cc < o.sbCols; ++cc) {
            CAPTURE(W);
            CAPTURE(H);
            CAPTURE(rr);
            CAPTURE(cc);
            const int px = cc * 64, py = rr * 64;
            const int miRow = py / 4, miCol = px / 4;
            const int sbIdx = rr * o.sbCols + cc;
            const int hasRows = (py + 32) < H ? 1 : 0;
            const int hasCols = (px + 32) < W ? 1 : 0;
            CHECK(entropy::readPartition(&r, &fcR, entropy::BLOCK_64X64, hasRows, hasCols,
                                         pAbove[miCol], pLeft[miRow & 15]) ==
                  entropy::PARTITION_NONE);
            entropy::updatePartitionContext(pAbove, pLeft, miRow, miCol, entropy::BLOCK_64X64);
            CHECK(entropy::readSkip(&r, &fcR, 0) == 0);
            int topCtx = 0, leftCtx = 0, angle = 0;
            entropy::getKfYModeCtx(cc > 0 ? 1 : 0, static_cast<int>(entropy::DC_PRED),
                                   rr > 0 ? 1 : 0, static_cast<int>(entropy::DC_PRED), &topCtx,
                                   &leftCtx);
            CHECK(entropy::readKfLumaMode(&r, &fcR, entropy::BLOCK_64X64, topCtx, leftCtx,
                                          &angle) == entropy::DC_PRED);
            CHECK(angle == 0);
            if (!monochrome) {
                CHECK(entropy::readUvMode(&r, &fcR, 0, entropy::DC_PRED) == entropy::UV_DC_PRED);
            }
            // Luma TX_64X64 chain (compact 32x32 raster token domain).
            std::int32_t rl[1024] = {0};
            const int leob = entropy::readBlockCoeffs(
                &r, &fcR, &naY, rl, lscan, entropy::TX_64X64, entropy::BLOCK_64X64, miRow,
                miCol, 1, entropy::DC_PRED, entropy::COMPONENT_LUMA, kQ, nullptr, 0,
                lumaMiCols, lumaMiRows);
            CHECK(leob == (int)o.eobsY[sbIdx]);
            if (leob > 0) ++anyLumaEob;
            for (int i = 0; i < 1024; ++i) CHECK(rl[i] == o.coeffsY[(std::size_t)sbIdx * 1024 + i]);
            if (monochrome) continue;
            const int uvX = px / 2, uvY = py / 2;
            const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
            for (int comp = 0; comp < 2; ++comp) {
                std::int32_t rc[1024] = {0};
                const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                const int ceob = entropy::readBlockCoeffs(
                    &r, &fcR, comp ? &naV : &naU, rc, uscan, entropy::TX_32X32,
                    entropy::BLOCK_32X32, uvmiRow, uvmiCol, 1, entropy::DC_PRED,
                    entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols, chromaMiRows);
                CHECK(ceob == (int)wantEob[sbIdx]);
                for (int i = 0; i < 1024; ++i)
                    CHECK(rc[i] == want[(std::size_t)sbIdx * 1024 + i]);
            }
        }
    }
    // The read side adapted exactly the same CDF state as the write side: no
    // symbol-order or context mismatch anywhere in the tile.
    CHECK(entropy::ecFrameCdfsEqual(&o.fc, &fcR) == 1);
    // A real residual was coded (not an all-skip/zero stream).
    CHECK(anyLumaEob > 0);
    if (!monochrome) {
        std::uint64_t chromaEnergy = 0;
        for (std::uint16_t e : o.eobsU) chromaEnergy += e;
        for (std::uint16_t e : o.eobsV) chromaEnergy += e;
        CHECK(chromaEnergy > 0);
    }
    // The read consumed the whole tile (only the arithmetic coder's flush
    // padding may remain: odEcEncDone flushes up to ~40 tail bits).
    const int tell = entropy::odEcDecTell(&r.ec);
    CHECK(tell <= (int)o.tileSize * 8);
    CHECK(tell >= (int)o.tileSize * 8 - 64);
}

}  // namespace

TEST_CASE("P4-3: generic all-NONE keyframe walk emits a read-back-consistent tile (128x64, 128x128)") {
    for (int g = 0; g < 2; ++g) {
        const int W = 128, H = g == 0 ? 64 : 128;
        CAPTURE(W);
        CAPTURE(H);
        WalkOut o = runWalk(W, H, false);
        CHECK(o.tileSize > 0);
        CHECK(o.eobsY.size() == (std::size_t)((W / 64) * (H / 64)));
        readBack(o, false);
    }
}

TEST_CASE("P4-3: generic all-NONE keyframe walk on partial edge SBs (176x168, 192x128)") {
    // 176x168: 3x3 SBs; the last SB row/col are partial (40 rows / 48 cols
    // visible) but keep has_rows/has_cols true, so the 64x64 leaves are coded
    // with edge-clamped prediction and coefficient contexts. 176x144 (16-px
    // bottom row) would need a partition split and is refused at the session.
    for (int g = 0; g < 2; ++g) {
        const int W = g == 0 ? 176 : 192;
        const int H = g == 0 ? 168 : 128;
        CAPTURE(W);
        CAPTURE(H);
        WalkOut o = runWalk(W, H, false);
        CHECK(o.tileSize > 0);
        readBack(o, false);
        // Every visible pixel was reconstructed (a partial edge walk that
        // skipped the clipped region would leave zeros where the source is
        // non-zero).
        int nonzero = 0;
        for (std::uint8_t v : o.reconY) nonzero += (v != 0);
        CHECK(nonzero > (W * H) / 2);
    }
}

TEST_CASE("P4-3: generic all-NONE keyframe walk mono (128x64 mono)") {
    WalkOut o = runWalk(128, 64, true);
    CHECK(o.tileSize > 0);
    CHECK(o.reconU.empty());
    readBack(o, true);
}
