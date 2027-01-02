// P4-3 / P4-3 tail: the generic keyframe SB-grid walk (forced recursive
// partition tree, DC_PRED luma + UV, skip=0, real qindex residual) on
// multi-SB geometries, including partial edge SBs and 16x16 split leaves.
//
// Forced tree (P4-3 tail; reference svt_aom_write_modes_sb + encode_partition_av1):
//   BLOCK_64X64: PARTITION_NONE when has_rows && has_cols, else PARTITION_SPLIT
//                (one false flag -> the gathered 2-symbol alias; both false ->
//                the symbol-less forced split);
//   BLOCK_32X32: PARTITION_SPLIT always (only reached in a partial SB);
//   BLOCK_16X16: PARTITION_NONE (full 10-symbol CDF; geometry guarantees
//                has_rows && has_cols).
// Leaves are coded in the recursive DFS order of write_modes_sb; the partition
// context arrays are the reference full-frame per-mi top/left arrays (direct
// mi indexing, NOT an SB-masked ring), which is what lets a 64x64 SPLIT below
// a split row read a left context written by the preceding 16x16 leaf.
//
// Oracle: an independent read-back of the emitted tile through the landed l7
// read twins (readPartition / readSkip / readKfLumaMode / readUvMode /
// readFilterIntra / readBlockCoeffs) in the same recursive tree order,
// compared against the encoder's decisions (mode, angle, filter-intra mode,
// eob, quantized coefficients) plus the CDF-state equality check
// (ecFrameCdfsEqual: the reader adapted exactly the same CDFs as the writer).
// The real
// cross-decoder proof (ffmpeg libdav1d + libaom) is the per-artifact decode
// gate in tools/conformance_matrix.ps1.
#include <doctest.h>

#include <cmath>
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
    int leafCount = 0;
    std::vector<std::uint8_t> tile;
    std::uint32_t tileSize = 0;
    std::vector<std::int32_t> coeffsY, coeffsU, coeffsV;
    std::vector<std::uint16_t> eobsY, eobsU, eobsV;
    // P3-9b: optional per-TU luma eobs (16 slots per leaf; leafCount * 16).
    std::vector<std::uint16_t> tuEobsY;
    std::vector<std::uint8_t> reconY, reconU, reconV;
    entropy::EcFrameContext fc{};
};

WalkOut runWalk(int W, int H, bool monochrome,
                const std::vector<std::uint8_t>* yOverride = nullptr,
                const std::vector<std::uint8_t>* uOverride = nullptr,
                const std::vector<std::uint8_t>* vOverride = nullptr,
                bool chroma444 = false, bool chroma422 = false,
                bool txModeSelect = false, bool txDepthSearch = false) {
    WalkOut o;
    o.W = W;
    o.H = H;
    o.sbCols = (W + 63) / 64;
    o.sbRows = (H + 63) / 64;
    REQUIRE(pipeline::keyframeGridGeometryValid(W, H, nullptr));
    o.leafCount = pipeline::keyframeGridLeafCount(W, H);
    const int leafCount = o.leafCount;
    const int cw = chroma444 ? W : W / 2, ch = (chroma444 || chroma422) ? H : H / 2;
    pixels::Plane sY(W, H, 8), rY(W, H, 8);
    pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            sY.at(x, y) = yOverride ? (*yOverride)[(std::size_t)y * W + x] : srcY(x, y);
    if (!monochrome) {
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const std::size_t i = (std::size_t)y * cw + x;
                sU.at(x, y) = uOverride ? (*uOverride)[i] : srcU(x, y);
                sV.at(x, y) = vOverride ? (*vOverride)[i] : srcV(x, y);
            }
    }
    // P3-9b: luma coefficient storage is 4096 int32 per leaf (one compacted
    // 1024-slot TX_64X64, or 4 x 1024 TX_32X32, or 16 x 256 TX_16X16 TUs in
    // raster order at tu * (TU size squared)).
    o.coeffsY.assign((std::size_t)leafCount * 4096, 0);
    o.tuEobsY.assign((std::size_t)leafCount * 16, 0);
    const std::size_t chromaSlots = chroma444 ? 4u : (chroma422 ? 2u : 1u);
    o.coeffsU.assign((std::size_t)leafCount * 1024 * chromaSlots, 0);
    o.coeffsV.assign((std::size_t)leafCount * 1024 * chromaSlots, 0);
    o.eobsY.assign(leafCount, 0);
    o.eobsU.assign(leafCount, 0);
    o.eobsV.assign(leafCount, 0);
    o.tile.assign((std::size_t)W * H * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = o.tile.data();
    pipeline::encodeFrameKeyframeGridQ(sY, sU, sV, rY, rU, rV, o.coeffsY.data(),
                                       o.coeffsU.data(), o.coeffsV.data(), o.eobsY.data(),
                                       o.eobsU.data(), o.eobsV.data(), kQ, &w, &fc, &naY, &naU,
                                       &naV, monochrome ? 1 : 0, 0, nullptr,
                                       chroma444 ? 1 : 0, chroma422 ? 1 : 0,
                                       txModeSelect ? 1 : 0, txDepthSearch ? 1 : 0,
                                       o.tuEobsY.data());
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

// Independent l7 read-back of the emitted tile for one geometry: the same
// forced recursive tree, leaf symbols read in DFS order.
struct ReadCtx {
    const WalkOut& o;
    bool monochrome;
    bool chroma444;
    bool chroma422;
    bool txModeSelect;
    int lumaMiCols, lumaMiRows, chromaMiCols, chromaMiRows;
    entropy::EcFrameContext fcR{};
    entropy::AomReader r{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::int16_t lscan32[1024]{}, lscan16[256]{}, lscan8[64]{}, lscan4[16]{},
        uscan32[1024]{}, uscan8[64]{}, uscan8x16[128]{}, uscan4x8[32]{};
    std::uint8_t pAbove[1024]{}, pLeft[1024]{};
    std::uint8_t txfmAbove[1024]{}, txfmLeft[1024]{};
    std::uint8_t modeAbove[1024]{}, modeLeft[1024]{};
    int leafIdx = 0;
    int anyLumaEob = 0;
    std::uint64_t chromaEnergy = 0;
    std::vector<entropy::TxType>* yTypes;
    std::vector<int>* yModes;
    std::vector<int>* yAngles;
    std::vector<int>* yFi;
    std::vector<int>* yUvModes;
    std::vector<int>* yUvAngles;
    std::vector<int>* yCflSigns;
    std::vector<int>* yCflIdx;
    std::vector<int>* yTxDepths;

    ReadCtx(const WalkOut& out, bool mono, std::vector<entropy::TxType>* types,
            std::vector<int>* modes, std::vector<int>* angles, std::vector<int>* fi,
            std::vector<int>* uvModes, std::vector<int>* uvAngles,
            std::vector<int>* cflSigns = nullptr, std::vector<int>* cflIdx = nullptr,
            bool c444 = false, bool c422 = false, bool txSel = false,
            std::vector<int>* txDepths = nullptr)
        : o(out), monochrome(mono), chroma444(c444), chroma422(c422),
          txModeSelect(txSel), yTypes(types),
          yModes(modes), yAngles(angles),
          yFi(fi), yUvModes(uvModes), yUvAngles(uvAngles), yCflSigns(cflSigns),
          yCflIdx(cflIdx), yTxDepths(txDepths) {
        std::memset(modeAbove, static_cast<int>(entropy::DC_PRED), sizeof(modeAbove));
        std::memset(modeLeft, static_cast<int>(entropy::DC_PRED), sizeof(modeLeft));
        std::memset(txfmAbove, INVALID_NEIGHBOR_DATA, sizeof(txfmAbove));
        std::memset(txfmLeft, INVALID_NEIGHBOR_DATA, sizeof(txfmLeft));
    }

    void leaf(int px, int py, int b) {
        const int W = o.W, H = o.H;
        const int miRow = py / 4, miCol = px / 4;
        const int idx = leafIdx++;
        const entropy::BlockSize bs = (b == 64)   ? entropy::BLOCK_64X64
                                      : (b == 16) ? entropy::BLOCK_16X16
                                                  : entropy::BLOCK_8X8;
        CAPTURE(W);
        CAPTURE(H);
        CAPTURE(px);
        CAPTURE(py);
        CAPTURE(b);
        CAPTURE(idx);
        entropy::updatePartitionContextFull(pAbove, pLeft, miRow, miCol, bs);
        CHECK(entropy::readSkip(&r, &fcR, 0) == 0);
        int topCtx = 0, leftCtx = 0, angle = 0;
        const bool hasTop = py > 0;
        const bool hasLeft = px > 0;
        const int aboveMode = hasTop ? modeAbove[miCol] : static_cast<int>(entropy::DC_PRED);
        const int leftMode = hasLeft ? modeLeft[miRow] : static_cast<int>(entropy::DC_PRED);
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode,
                               hasTop ? 1 : 0, aboveMode, &topCtx,
                               &leftCtx);
        const int mode = static_cast<int>(
            entropy::readKfLumaMode(&r, &fcR, bs, topCtx, leftCtx, &angle));
        // P3-8f: 64x64 leaves search the 13 luma modes and the 7 angle deltas
        // for directional modes; the read-back records the decoded mode/angle
        // and every per-mi context follows it.
        if (yModes) yModes->push_back(mode);
        if (yAngles) yAngles->push_back(angle);
        const int bwMi = b / 4, bhMi = b / 4;
        for (int rr = 0; rr < bhMi; ++rr)
            for (int cc = 0; cc < bwMi; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(mode);
            }
        int fiMode = static_cast<int>(entropy::FILTER_INTRA_MODES);
        // P3-8i/P3-8j/P3-8k: the 8-bit 4:2:0 keyframe 8x8, 16x16 and 64x64
        // lossy leaves emit the searched chroma UV mode and its UV angle
        // delta. cfl_allowed is 1 for 8x8/16x16 (bwidth/bheight <= 32) and 0
        // for 64x64 (rd_cost.c:483).
        int uvMode = static_cast<int>(entropy::UV_DC_PRED);
        int uvAngle = 0;
        int cflSigns = -1;
        int cflIdx = -1;
        const int uvCflAllowed = (b == 64) ? 0 : 1;
        if (!monochrome) {
            uvMode = static_cast<int>(entropy::readUvMode(
                &r, &fcR, uvCflAllowed, static_cast<entropy::PredictionMode>(mode)));
            // P3-8l: write_cfl_alphas/read_cfl_alphas follow the UV mode
            // symbol when the decoded mode is UV_CFL_PRED (entropy_coding.c:
            // 1083-1085; aom decodemv.c:826-828).
            if (uvMode == static_cast<int>(entropy::UV_CFL_PRED)) {
                std::uint8_t ci = 0, cs = 0;
                entropy::readCflAlphas(&r, &fcR, &ci, &cs);
                cflIdx = static_cast<int>(ci);
                cflSigns = static_cast<int>(cs);
            }
            const int raw = entropy::readUvAngleDelta(
                &r, &fcR, bs, static_cast<entropy::UvPredictionMode>(uvMode));
            uvAngle = raw < 0 ? 0 : raw - MAX_ANGLE_DELTA;
        }
        if (b == 16 || b == 8) {
            const entropy::BlockSize fbs = (b == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
            // filter_intra pair (entropy_coding.c:5047-5059): allowed only for
            // DC_PRED at bsize <= 32x32. A set flag is followed by one of the
            // five filter modes; the tx-type CDF row uses the mapped intra
            // direction (common_utils.c:33), not the DC luma symbol.
            if (entropy::filterIntraAllowed(1, fbs, 0, static_cast<std::uint32_t>(mode))) {
                entropy::FilterIntraMode fi = entropy::FILTER_INTRA_MODES;
                const int fiFlag = entropy::readFilterIntra(&r, &fcR, fbs, &fi);
                CHECK(fiFlag == (fi != entropy::FILTER_INTRA_MODES ? 1 : 0));
                fiMode = static_cast<int>(fi);
                if (fiMode != static_cast<int>(entropy::FILTER_INTRA_MODES)) {
                    CHECK(mode == static_cast<int>(entropy::DC_PRED));
                    CHECK(angle == 0);
                }
            }
        }
        if (yFi) yFi->push_back(fiMode);
        if (yUvModes) yUvModes->push_back(uvMode);
        if (yUvAngles) yUvAngles->push_back(uvAngle);
        if (yCflSigns) yCflSigns->push_back(cflSigns);
        if (yCflIdx) yCflIdx->push_back(cflIdx);
        // P3-9a: TX_MODE_SELECT luma tx_size depth symbol, after the mode info
        // and before the luma coefficients. The transform context arrays store
        // the TU dimensions in pixels and start at 0xFF (unavailable).
        int lumaTxDepth = 0;
        if (txModeSelect) {
            const int txCtx = entropy::kfTxSizeContext(
                txfmAbove + miCol, txfmLeft + miRow, hasTop ? 1 : 0, hasLeft ? 1 : 0, bs);
            int depth = 0;
            const entropy::TxSize ts =
                entropy::readKfTxSize(&r, &fcR, bs, txCtx, &depth);
            lumaTxDepth = depth;
            if (yTxDepths) yTxDepths->push_back(depth);
            const int n8 = b / 4;
            entropy::setKfTxfmCtxs(ts, n8, n8, txfmAbove + miCol, txfmLeft + miRow);
        }
        const int intraDir =
            (fiMode != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? static_cast<int>(l16_rdo::fimodeToIntradir[fiMode])
                : mode;
        // ---- luma chain ----
        if (lumaTxDepth > 0 && (b == 64 || b == 16 || b == 8)) {
            // P3-9b/P3-9c: TX_MODE_SELECT depth 1/2 multi-TU luma, raster
            // order: 64x64 -> 4x TX_32X32 (depth 1) / 16x TX_16X16 (depth 2);
            // 16x16 -> 4x TX_8X8 (depth 1) / 16x TX_4X4 (depth 2);
            // 8x8 -> 4x TX_4X4 (depth 1). Per-TU eobs are in tuEobsY; the
            // leaf's eobsY entry is the last TU's eob.
            const int T = (b == 64) ? ((lumaTxDepth == 1) ? 32 : 16)
                          : (b == 16) ? ((lumaTxDepth == 1) ? 8 : 4)
                                      : 4;
            const int nT = b / T;
            const int per = T * T;
            const entropy::TxSize txs = (T == 32)   ? entropy::TX_32X32
                                        : (T == 16) ? entropy::TX_16X16
                                        : (T == 8)  ? entropy::TX_8X8
                                                    : entropy::TX_4X4;
            const entropy::BlockSize rbs = (b == 64)   ? entropy::BLOCK_64X64
                                           : (b == 16) ? entropy::BLOCK_16X16
                                                       : entropy::BLOCK_8X8;
            const std::int16_t* scan = (T == 32)   ? lscan32
                                       : (T == 16) ? lscan16
                                       : (T == 8)  ? uscan8
                                                   : lscan4;
            int lastEob = 0;
            int tu = 0;
            for (int ty = 0; ty < b; ty += T)
                for (int tx = 0; tx < b; tx += T, ++tu) {
                    std::int32_t rl[1024] = {0};
                    entropy::TxType txRead = entropy::DCT_DCT;
                    const int leob = entropy::readBlockCoeffs(
                        &r, &fcR, &naY, rl, scan, txs, rbs, miRow + ty / 4,
                        miCol + tx / 4, 1,
                        static_cast<entropy::PredictionMode>(intraDir),
                        entropy::COMPONENT_LUMA, kQ, &txRead, 0, lumaMiCols,
                        lumaMiRows);
                    const int wantEob = (int)o.tuEobsY[(std::size_t)idx * 16 + tu];
                    CAPTURE(ty);
                    CAPTURE(tx);
                    CAPTURE(tu);
                    CHECK(leob == wantEob);
                    if (txs == entropy::TX_32X32) CHECK(txRead == entropy::DCT_DCT);
                    if (txs == entropy::TX_4X4 || txs == entropy::TX_8X8 ||
                        txs == entropy::TX_16X16) {
                        CHECK((txRead == entropy::DCT_DCT ||
                               txRead == entropy::ADST_DCT ||
                               txRead == entropy::DCT_ADST ||
                               txRead == entropy::ADST_ADST ||
                               txRead == entropy::IDTX));
                    }
                    int bad = 0;
                    for (int i = 0; i < per; ++i)
                        bad += (rl[i] != o.coeffsY[(std::size_t)idx * 4096 +
                                                   (std::size_t)tu * per + i])
                                   ? 1
                                   : 0;
                    CHECK(bad == 0);
                    if (leob > 0) ++anyLumaEob;
                    lastEob = leob;
                }
            CHECK(tu == nT * nT);
            CHECK(lastEob == (int)o.eobsY[idx]);
        } else {
            std::int32_t rl[1024] = {0};
            entropy::TxType txRead = entropy::DCT_DCT;
            const int leob =
                (b == 64)
                    ? entropy::readBlockCoeffs(&r, &fcR, &naY, rl, lscan32,
                                               entropy::TX_64X64, entropy::BLOCK_64X64,
                                               miRow, miCol, 1,
                                               static_cast<entropy::PredictionMode>(intraDir),
                                               entropy::COMPONENT_LUMA, kQ,
                                               &txRead, 0, lumaMiCols, lumaMiRows)
                    : (b == 16)
                          ? entropy::readBlockCoeffs(&r, &fcR, &naY, rl, lscan16,
                                                     entropy::TX_16X16, entropy::BLOCK_16X16,
                                                     miRow, miCol, 1,
                                                     static_cast<entropy::PredictionMode>(intraDir),
                                                     entropy::COMPONENT_LUMA, kQ,
                                                     &txRead, 0, lumaMiCols, lumaMiRows)
                          : entropy::readBlockCoeffs(&r, &fcR, &naY, rl, lscan8,
                                                     entropy::TX_8X8, entropy::BLOCK_8X8,
                                                     miRow, miCol, 1,
                                                     static_cast<entropy::PredictionMode>(intraDir),
                                                     entropy::COMPONENT_LUMA, kQ,
                                                     &txRead, 0, lumaMiCols, lumaMiRows);
            CHECK(leob == (int)o.eobsY[idx]);
            if (yTypes) yTypes->push_back(txRead);
            if (leob > 0) ++anyLumaEob;
            int bad = 0;
            for (int i = 0; i < 1024; ++i)
                bad += (rl[i] != o.coeffsY[(std::size_t)idx * 4096 + i]) ? 1 : 0;
            CHECK(bad == 0);
        }
        if (monochrome) return;
        const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(uvMode)));
        // P3-8q: 4:4:4 chroma read-back. The chroma block sits at luma
        // coordinates (uvX = px, uvY = py) and is coded as: a 64x64 leaf -> four
        // TX_32X32 TUs per plane in raster order (U then V); a 16x16 leaf -> one
        // TX_16X16 TU per plane; an 8x8 leaf -> one TX_8X8 TU per plane. The 8x8
        // leaf (P3-8q) and the 16x16 leaf (P3-8s) emit the searched UV
        // direction uv2y(uvMode); the DC-only leaf64 branch emits DC_PRED.
        if (chroma444) {
            const int uvX4 = px, uvY4 = py;
            const int uvmiCol4 = uvX4 / 4, uvmiRow4 = uvY4 / 4;
            if (b == 64) {
                for (int comp = 0; comp < 2; ++comp) {
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    int tuIdx = 0, lastEob = 0;
                    for (int ty = 0; ty < 64; ty += 32)
                        for (int tx = 0; tx < 64; tx += 32, ++tuIdx) {
                            std::int32_t rc[1024] = {0};
                            lastEob = entropy::readBlockCoeffs(
                                &r, &fcR, comp ? &naV : &naU, rc, uscan32,
                                entropy::TX_32X32, entropy::BLOCK_64X64,
                                uvmiRow4 + ty / 4, uvmiCol4 + tx / 4, 1,
                                entropy::DC_PRED, entropy::COMPONENT_CHROMA, kQ, nullptr, 0,
                                chromaMiCols, chromaMiRows);
                            chromaEnergy += (std::uint64_t)(lastEob > 0 ? lastEob : 0);
                            int bad = 0;
                            for (int i = 0; i < 1024; ++i)
                                bad += (rc[i] != want[((std::size_t)idx * 4 + tuIdx) * 1024 + i])
                                           ? 1
                                           : 0;
                            CHECK(bad == 0);
                        }
                    // The encoder stores the last TU's eob in eobsU/eobsV[idx].
                    CHECK(lastEob == (int)wantEob[idx]);
                }
            } else if (b == 16) {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    const int ceob = entropy::readBlockCoeffs(
                        &r, &fcR, comp ? &naV : &naU, rc, lscan16, entropy::TX_16X16,
                        entropy::BLOCK_16X16, uvmiRow4, uvmiCol4, 1, uvDir,
                        entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    CHECK(ceob == (int)wantEob[idx]);
                    chromaEnergy += (std::uint64_t)(ceob > 0 ? ceob : 0);
                    int bad = 0;
                    for (int i = 0; i < 256; ++i)
                        bad += (rc[i] != want[(std::size_t)idx * 4096 + i]) ? 1 : 0;
                    CHECK(bad == 0);
                }
            } else {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    const int ceob = entropy::readBlockCoeffs(
                        &r, &fcR, comp ? &naV : &naU, rc, uscan8, entropy::TX_8X8,
                        entropy::BLOCK_8X8, uvmiRow4, uvmiCol4, 1, uvDir,
                        entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    CHECK(ceob == (int)wantEob[idx]);
                    chromaEnergy += (std::uint64_t)(ceob > 0 ? ceob : 0);
                    int bad = 0;
                    for (int i = 0; i < 64; ++i)
                        bad += (rc[i] != want[(std::size_t)idx * 4096 + i]) ? 1 : 0;
                    CHECK(bad == 0);
                }
            }
            return;
        }
        // P3-8x: 4:2:2 chroma read-back. The chroma block sits at half-width /
        // full-height coordinates (uvX = px / 2, uvY = py): a 64x64 leaf ->
        // two TX_32X32 TUs per plane stacked vertically (BLOCK_32X64, DC_PRED,
        // unchanged); a 16x16 leaf -> one TX_8X16 TU per plane (BLOCK_8X16);
        // an 8x8 leaf -> one TX_4X8 TU per plane (BLOCK_4X8). Both searched
        // leaves emit the searched UV direction uv2y(uvMode).
        if (chroma422) {
            const int uvX4 = px / 2, uvY4 = py;
            const int uvmiCol4 = uvX4 / 4, uvmiRow4 = uvY4 / 4;
            if (b == 64) {
                for (int comp = 0; comp < 2; ++comp) {
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    int tuIdx = 0, lastEob = 0;
                    for (int ty = 0; ty < 64; ty += 32, ++tuIdx) {
                        std::int32_t rc[1024] = {0};
                        lastEob = entropy::readBlockCoeffs(
                            &r, &fcR, comp ? &naV : &naU, rc, uscan32,
                            entropy::TX_32X32, entropy::BLOCK_32X64,
                            uvmiRow4 + ty / 4, uvmiCol4, 1,
                            entropy::DC_PRED, entropy::COMPONENT_CHROMA, kQ, nullptr, 0,
                            chromaMiCols, chromaMiRows);
                        chromaEnergy += (std::uint64_t)(lastEob > 0 ? lastEob : 0);
                        int bad = 0;
                        for (int i = 0; i < 1024; ++i)
                            bad += (rc[i] != want[((std::size_t)idx * 2 + tuIdx) * 1024 + i])
                                       ? 1
                                       : 0;
                        CHECK(bad == 0);
                    }
                    // The encoder stores the last TU's eob in eobsU/eobsV[idx].
                    CHECK(lastEob == (int)wantEob[idx]);
                }
            } else if (b == 16) {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    const int ceob = entropy::readBlockCoeffs(
                        &r, &fcR, comp ? &naV : &naU, rc, uscan8x16, entropy::TX_8X16,
                        entropy::BLOCK_8X16, uvmiRow4, uvmiCol4, 1, uvDir,
                        entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    CHECK(ceob == (int)wantEob[idx]);
                    chromaEnergy += (std::uint64_t)(ceob > 0 ? ceob : 0);
                    int bad = 0;
                    for (int i = 0; i < 128; ++i)
                        bad += (rc[i] != want[(std::size_t)idx * 2048 + i]) ? 1 : 0;
                    CHECK(bad == 0);
                }
            } else {
                for (int comp = 0; comp < 2; ++comp) {
                    std::int32_t rc[1024] = {0};
                    const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
                    const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
                    const int ceob = entropy::readBlockCoeffs(
                        &r, &fcR, comp ? &naV : &naU, rc, uscan4x8, entropy::TX_4X8,
                        entropy::BLOCK_4X8, uvmiRow4, uvmiCol4, 1, uvDir,
                        entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols,
                        chromaMiRows);
                    CHECK(ceob == (int)wantEob[idx]);
                    chromaEnergy += (std::uint64_t)(ceob > 0 ? ceob : 0);
                    int bad = 0;
                    for (int i = 0; i < 32; ++i)
                        bad += (rc[i] != want[(std::size_t)idx * 2048 + i]) ? 1 : 0;
                    CHECK(bad == 0);
                }
            }
            return;
        }
        // ---- chroma chains (U then V; 32x32 for a 64x64 leaf, 8x8 for a
        // 16x16 leaf, 4x4 for an 8x8 leaf) ----
        const int uvX = px / 2, uvY = py / 2;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const entropy::TxSize utxs = (b == 64)   ? entropy::TX_32X32
                                     : (b == 16) ? entropy::TX_8X8
                                                 : entropy::TX_4X4;
        const entropy::BlockSize ubs = (b == 64)   ? entropy::BLOCK_32X32
                                       : (b == 16) ? entropy::BLOCK_8X8
                                                   : entropy::BLOCK_4X4;
        const std::int16_t* uscan = (b == 64) ? uscan32 : (b == 16) ? uscan8 : lscan4;
        for (int comp = 0; comp < 2; ++comp) {
            std::int32_t rc[1024] = {0};
            const std::int32_t* want = comp ? o.coeffsV.data() : o.coeffsU.data();
            const std::uint16_t* wantEob = comp ? o.eobsV.data() : o.eobsU.data();
            const int ceob = entropy::readBlockCoeffs(
                &r, &fcR, comp ? &naV : &naU, rc, uscan, utxs, ubs, uvmiRow, uvmiCol, 1,
                uvDir, entropy::COMPONENT_CHROMA, kQ, nullptr, 0, chromaMiCols,
                chromaMiRows);
            CHECK(ceob == (int)wantEob[idx]);
            chromaEnergy += (std::uint64_t)(ceob > 0 ? ceob : 0);
            int bad = 0;
            for (int i = 0; i < 1024; ++i)
                bad += (rc[i] != want[(std::size_t)idx * 1024 + i]) ? 1 : 0;
            CHECK(bad == 0);
        }
    }

    void node(int px, int py, int size) {
        const int W = o.W, H = o.H;
        if (px >= W || py >= H) return;
        const int half = size / 2;
        const int hasRows = (py + half) < H ? 1 : 0;
        const int hasCols = (px + half) < W ? 1 : 0;
        const int miRow = py / 4, miCol = px / 4;
        const entropy::BlockSize bs = (size == 64)   ? entropy::BLOCK_64X64
                                      : (size == 32) ? entropy::BLOCK_32X32
                                      : (size == 16) ? entropy::BLOCK_16X16
                                                     : entropy::BLOCK_8X8;
        // The forced tree: 64/16 -> NONE iff both flags; 32 -> SPLIT; 8 -> NONE.
        const bool leafHere = (size == 64 && hasRows && hasCols) ||
                              (size == 16 && hasRows && hasCols) || size == 8;
        const entropy::PartitionType want =
            leafHere ? entropy::PARTITION_NONE : entropy::PARTITION_SPLIT;
        CAPTURE(W);
        CAPTURE(H);
        CAPTURE(px);
        CAPTURE(py);
        CAPTURE(size);
        CHECK(entropy::readPartition(&r, &fcR, bs, hasRows, hasCols, pAbove[miCol],
                                     pLeft[miRow]) == want);
        if (leafHere) {
            leaf(px, py, size);
        } else {
            // reference write_modes_sb SPLIT child order: TL, TR, BL, BR.
            for (int i = 0; i < 4; ++i) {
                const int cx = px + (i & 1) * half;
                const int cy = py + (i >> 1) * half;
                if (cx >= W || cy >= H) continue;
                node(cx, cy, half);
            }
        }
    }
};

// Independent l7 read-back of the emitted tile for one geometry.
void readBack(const WalkOut& o, bool monochrome,
              std::vector<entropy::TxType>* yTypes = nullptr,
              std::vector<int>* yModes = nullptr, std::vector<int>* yAngles = nullptr,
              std::vector<int>* yFi = nullptr,
              std::vector<int>* yUvModes = nullptr,
              std::vector<int>* yUvAngles = nullptr, bool requireChromaEnergy = true,
              std::vector<int>* yCflSigns = nullptr,
              std::vector<int>* yCflIdx = nullptr, bool chroma444 = false,
              bool chroma422 = false, bool txModeSelect = false,
              std::vector<int>* yTxDepths = nullptr, bool requireLumaEnergy = true) {
    const int W = o.W, H = o.H;
    ReadCtx c(o, monochrome, yTypes, yModes, yAngles, yFi, yUvModes, yUvAngles,
              yCflSigns, yCflIdx, chroma444, chroma422, txModeSelect, yTxDepths);
    c.lumaMiCols = W / 4;
    c.lumaMiRows = H / 4;
    c.chromaMiCols = (chroma444 ? W : W / 2) / 4;
    c.chromaMiRows = ((chroma444 || chroma422) ? H : H / 2) / 4;
    entropy::initDefaultEcFrameContext(&c.fcR, kQ);
    REQUIRE(entropy::odEcReaderInit(&c.r, o.tile.data(), o.tileSize) == 0);
    c.r.allow_update_cdf = 1;
    std::memset(&c.naY, 0xFF, sizeof(c.naY));
    std::memset(&c.naU, 0xFF, sizeof(c.naU));
    std::memset(&c.naV, 0xFF, sizeof(c.naV));
    transforms::defaultScan32x32(c.lscan32);
    transforms::defaultScan16x16(c.lscan16);
    transforms::defaultScan8x8(c.lscan8);
    transforms::defaultScan4x4(c.lscan4);
    transforms::defaultScan32x32(c.uscan32);
    transforms::defaultScan8x8(c.uscan8);
    transforms::defaultScan8x16(c.uscan8x16);
    transforms::defaultScan4x8(c.uscan4x8);
    std::memset(c.pAbove, INVALID_NEIGHBOR_DATA, sizeof(c.pAbove));
    std::memset(c.pLeft, INVALID_NEIGHBOR_DATA, sizeof(c.pLeft));
    for (int rr = 0; rr < o.sbRows; ++rr)
        for (int cc = 0; cc < o.sbCols; ++cc) c.node(cc * 64, rr * 64, 64);
    CHECK(c.leafIdx == o.leafCount);
    // The read side adapted exactly the same CDF state as the write side: no
    // symbol-order or context mismatch anywhere in the tile.
    CHECK(entropy::ecFrameCdfsEqual(&o.fc, &c.fcR) == 1);
    // A real residual was coded (not an all-skip/zero stream).
    if (requireLumaEnergy) CHECK(c.anyLumaEob > 0);
    if (!monochrome && requireChromaEnergy) CHECK(c.chromaEnergy > 0);
    // The read consumed the whole tile (only the arithmetic coder's flush
    // padding may remain: odEcEncDone flushes up to ~40 tail bits).
    const int tell = entropy::odEcDecTell(&c.r.ec);
    CHECK(tell <= (int)o.tileSize * 8);
    CHECK(tell >= (int)o.tileSize * 8 - 64);
}

std::vector<std::uint8_t> constantLuma(int W, int H, std::uint8_t value) {
    return std::vector<std::uint8_t>((std::size_t)W * H, value);
}

// A smooth 2D DCT-II (1,1) basis bump inside one leaf. The DC predictor on
// that leaf is 128 (the surrounding source and reconstructed edges are 128),
// so the residual is the cosine bump itself and DCT_DCT is the natural type.
void fillCosineBump(std::vector<std::uint8_t>& y, int W, int px, int py, int B) {
    const double kPi = 3.14159265358979323846;
    for (int r = 0; r < B; ++r) {
        for (int c = 0; c < B; ++c) {
            const double v =
                128.0 + 60.0 * std::cos(kPi * (c + 0.5) / B) * std::cos(kPi * (r + 0.5) / B);
            y[(std::size_t)(py + r) * W + px + c] = static_cast<std::uint8_t>(std::lround(v));
        }
    }
}

// P3-8f: 128x128 8-bit monochrome mode-search source with four 64x64 leaves:
// leaf 0 (0,0), leaf 1 (64,0), leaf 2 (0,64) and the worked example at leaf 3
// (64,64). Leaf 0 is 180 throughout. V: leaf 1 (above the target) is 180 and
// leaf 2 (left of the target) is 60; H swaps them; the target leaf 3 is 180.
// The above-left pixel (63,63) stays 180 from leaf 0, so DC/PAETH are pulled to
// the wrong edge while V_PRED/H_PRED copies the true edge.
std::vector<std::uint8_t> modeTile128(bool vertical) {
    std::vector<std::uint8_t> y((std::size_t)128 * 128, 128);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = 180;
    const std::uint8_t top = vertical ? 180 : 60;
    const std::uint8_t left = vertical ? 60 : 180;
    for (int r = 0; r < 64; ++r)
        for (int c = 64; c < 128; ++c) y[(std::size_t)r * 128 + c] = top;
    for (int r = 64; r < 128; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = left;
    for (int r = 64; r < 128; ++r)
        for (int c = 64; c < 128; ++c) y[(std::size_t)r * 128 + c] = 180;
    return y;
}

// P3-8g: build a luma image whose target leaf is exactly the filter-intra
// predictor of its reconstructed above/left neighbours. A first ordinary walk
// establishes the neighbour reconstruction; the target leaf is coded after
// those neighbours, so replacing only its source leaves the edges fixed. The
// second walk then sees a zero-residual filter-intra candidate. cornerDelta
// optionally perturbs the leaf's top-left sample to force coded coefficients
// through the mapped tx-type context.
std::vector<std::uint8_t> fiTargetLuma(int W, int H, int px, int py, int B, int fiMode,
                                        bool monochrome, int cornerDelta = 0) {
    std::vector<std::uint8_t> y0((std::size_t)W * H);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) y0[(std::size_t)r * W + c] = srcY(c, r);
    WalkOut o0 = runWalk(W, H, monochrome, &y0);
    std::uint8_t above[33] = {0}, left[33] = {0};
    const int nTop = (py > 0) ? B : 0;
    const int nLeft = (px > 0) ? B : 0;
    for (int i = 0; i < nTop; ++i)
        above[i] = o0.reconY[(std::size_t)(py - 1) * W + px + i];
    for (int i = 0; i < nLeft; ++i)
        left[i] = o0.reconY[(std::size_t)(py + i) * W + px - 1];
    const std::uint8_t aboveLeft =
        (py > 0 && px > 0) ? o0.reconY[(std::size_t)(py - 1) * W + px - 1] : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    std::uint8_t pred[256] = {0};
    intra::buildIntraPredictors(pred, B, intra::DC_PRED, 0, B, B, aboveLeft, above, nTop, 0,
                                left, nLeft, 0, nctx, fiMode);
    std::vector<std::uint8_t> y = y0;
    for (int r = 0; r < B; ++r)
        for (int c = 0; c < B; ++c)
            y[(std::size_t)(py + r) * W + px + c] = pred[r * B + c];
    if (cornerDelta != 0) {
        const int v = static_cast<int>(pred[0]) + cornerDelta;
        y[(std::size_t)py * W + px] = static_cast<std::uint8_t>(v > 255 ? 255 : v);
    }
    return y;
}

// P3-8j/P3-8k: build 4:2:0 U/V images whose target leaf's chroma block is
// exactly the independent chroma predictor (uvMode, angle) of its
// reconstructed above/left neighbours. Works for an 8x8 luma leaf (4x4 chroma
// block, TX_4X4), a 16x16 luma leaf (8x8 chroma block, TX_8X8) and a complete
// 64x64 luma leaf (32x32 chroma block, TX_32X32). A first ordinary
// walk establishes the chroma edges and the neighbour UV modes; the target
// leaf is coded last, so replacing only its chroma source leaves the
// neighbour reconstruction fixed. The neighbour filt-type context is taken
// from the decoded UV modes of the leaves covering the above and left chroma
// pixels, and the chroma top-right/bottom-left availability mirrors the
// reference rules for a 4x4-tx (8x8 leaf), an 8x8-tx (16x16 leaf) and a
// 32x32-tx (64x64 leaf) chroma block: for the 64x64 leaf the scaled bsize is
// BLOCK_32X32, the leaf is 64-aligned so blk_row_in_sb == 0, giving
// haveTR = hasTop && (right frame edge beyond the block) and haveBL = false
// (intra_prediction.c:705-761, :967-1035). cornerDelta optionally perturbs the
// top-left chroma sample so a coded residual exercises the UV-derived tx type
// and the coefficient path.
struct ChromaTarget420 {
    std::vector<std::uint8_t> u, v;
};

void findLeafWalk420(int px, int py, int size, int W, int H, int x, int y, int& counter,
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
        findLeafWalk420(cx, cy, half, W, H, x, y, counter, outIdx, outSize);
    }
}

int leafIndexAt420(int W, int H, int x, int y, int* sizeOut = nullptr) {
    int counter = 0, idx = -1, sz = 0;
    const int sbCols = (W + 63) / 64, sbRows = (H + 63) / 64;
    for (int rr = 0; rr < sbRows; ++rr)
        for (int cc = 0; cc < sbCols; ++cc)
            findLeafWalk420(cc * 64, rr * 64, 64, W, H, x, y, counter, idx, sz);
    if (sizeOut) *sizeOut = sz;
    return idx;
}

ChromaTarget420 chromaTarget420(int W, int H, int px, int py, int uvMode, int angle,
                                int cornerDelta = 0,
                                const std::vector<std::uint8_t>* yOverride = nullptr,
                                const std::vector<std::uint8_t>* uBase = nullptr,
                                const std::vector<std::uint8_t>* vBase = nullptr,
                                int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H / 2;
    const int uvX = px / 2, uvY = py / 2;
    int lumaB = 0;
    const int targetIdx = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB / 2;
    WalkOut o0 = runWalk(W, H, false, yOverride, uBase, vBase);
    std::vector<int> baseUvModes;
    readBack(o0, false, nullptr, nullptr, nullptr, nullptr, &baseUvModes, nullptr);
    REQUIRE(static_cast<int>(baseUvModes.size()) == o0.leafCount);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    const int miRow = py / 4, miCol = px / 4;
    // P3-8j: svt_aom_scale_chroma_bsize leaves BLOCK_8X8 and BLOCK_16X16
    // unchanged, so chroma availability uses the luma 8x8/16x16 tables and
    // luma mi coordinates (same as keyframeGridTopRightPx/BottomLeftPx).
    // P3-8k: a 64x64 leaf scales to BLOCK_32X32; with a 64-aligned origin the
    // reference top-right table row is 1 (blk_row_in_sb == 0) and bottom-left
    // is always 0 for TX_32X32.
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
    // P3-8o fix-forward: the reference clamps the top-right and bottom-left
    // chroma reference counts to the frame edge (n_topright_px = clamp(xr, 0,
    // txwpx), n_bottomleft_px = clamp(yd, 0, txhpx), reconintra.c:1739-1754,
    // :1804-1820), so a partial right/bottom superblock column yields fewer
    // than db reference pixels.
    const int nTR = haveTR ? ((cw - (uvX + db)) < db ? (cw - (uvX + db)) : db) : 0;
    const int nLeft = hasLeft ? db : 0;
    const int nBL = haveBL ? ((ch - (uvY + db)) < db ? (ch - (uvY + db)) : db) : 0;
    std::uint8_t above[2][64] = {}, left[2][64] = {}, al[2] = {}, pred[2][1024] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint8_t>& rc = comp ? o0.reconV : o0.reconU;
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
        const int idx = leafIndexAt420(W, H, uvX * 2, (uvY - 1) * 2);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    if (hasLeft) {
        const int idx = leafIndexAt420(W, H, (uvX - 1) * 2, uvY * 2);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsUv(pred[comp], db,
                                      static_cast<intra::UvPredictionMode>(uvMode), angle, db,
                                      db, al[comp], above[comp], nTop, nTR, left[comp],
                                      nLeft, nBL, nctx);
    }
    ChromaTarget420 t;
    t.u.assign((std::size_t)cw * ch, 0);
    t.v.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            t.u[(std::size_t)y * cw + x] = uBase ? (*uBase)[(std::size_t)y * cw + x] : srcU(x, y);
            t.v[(std::size_t)y * cw + x] = vBase ? (*vBase)[(std::size_t)y * cw + x] : srcV(x, y);
        }
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * db + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * db + c];
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * db + c]) + cornerDelta;
                const int v0 = static_cast<int>(pred[1][r * db + c]) + cornerDelta;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8q: build 8-bit 4:4:4 U/V images whose target 8x8 leaf's chroma block
// (8x8 at luma coordinates, TX_8X8) is exactly the independent chroma
// predictor (uvMode, angle) of its reconstructed above/left neighbours. A
// first ordinary 4:4:4 walk establishes the chroma edges and the neighbour UV
// modes; the target leaves used here are coded after their above/left
// neighbours, so replacing only the target chroma source leaves those
// neighbours fixed. For a 4:4:4 block of size db = lumaB (8x8 in P3-8q,
// 16x16 in P3-8s) the reference availability is the matching luma 8x8/16x16
// table with ss_x = ss_y = 0 (top-right/bottom-left counts clamped to the
// frame edge; intra_prediction.c:705-761, :967-1035). cornerDelta
// optionally perturbs the top-left chroma sample so a coded residual
// exercises the UV-derived tx type and the coefficient path.
struct ChromaTarget444 {
    std::vector<std::uint8_t> u, v;
};

ChromaTarget444 chromaTarget444(int W, int H, int px, int py, int uvMode, int angle,
                                int cornerDelta = 0,
                                const std::vector<std::uint8_t>* uBase = nullptr,
                                const std::vector<std::uint8_t>* vBase = nullptr,
                                int patchW = 1, int patchH = 1) {
    const int cw = W, ch = H;
    const int uvX = px, uvY = py;
    int lumaB = 0;
    const int targetIdx = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16));
    const int db = lumaB;
    WalkOut o0 = runWalk(W, H, false, nullptr, uBase, vBase, true);
    std::vector<int> baseUvModes;
    readBack(o0, false, nullptr, nullptr, nullptr, nullptr, &baseUvModes, nullptr, true,
             nullptr, nullptr, true);
    REQUIRE(static_cast<int>(baseUvModes.size()) == o0.leafCount);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    const int miRow = py / 4, miCol = px / 4;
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
    std::uint8_t above[2][32] = {}, left[2][32] = {}, al[2] = {}, pred[2][256] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint8_t>& rc = comp ? o0.reconV : o0.reconU;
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
        const int idx = leafIndexAt420(W, H, uvX, uvY - 1);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    if (hasLeft) {
        const int idx = leafIndexAt420(W, H, uvX - 1, uvY);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsUv(pred[comp], db,
                                      static_cast<intra::UvPredictionMode>(uvMode), angle, db,
                                      db, al[comp], above[comp], nTop, nTR, left[comp],
                                      nLeft, nBL, nctx);
    }
    ChromaTarget444 t;
    t.u.assign((std::size_t)cw * ch, 0);
    t.v.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            t.u[(std::size_t)y * cw + x] = uBase ? (*uBase)[(std::size_t)y * cw + x] : srcU(x, y);
            t.v[(std::size_t)y * cw + x] = vBase ? (*vBase)[(std::size_t)y * cw + x] : srcV(x, y);
        }
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * db + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * db + c];
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * db + c]) + cornerDelta;
                const int v0 = static_cast<int>(pred[1][r * db + c]) + cornerDelta;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8x: build 8-bit 4:2:2 U/V images whose target leaf's chroma block is
// exactly the independent chroma predictor (uvMode, angle) of its
// reconstructed above/left neighbours. For a 16x16 luma leaf the chroma block
// is 8x16 at half-width / full-height coordinates (uvX = px / 2, uvY = py),
// TX_8X16; for an 8x8 luma leaf it is 4x8, TX_4X8. A first ordinary 4:2:2
// walk establishes the chroma edges and the neighbour UV modes; the target
// leaves used here are coded after their above/left neighbours, so replacing
// only the target chroma source leaves those neighbours fixed. The mapped
// 4:2:2 chroma availability is the luma 8x8/16x16 table with ss_x = 1,
// ss_y = 0: the reference helpers' plane_bw_unit / top_right_count_unit and
// plane_bh_unit / bottom_left_count_unit ratios coincide with the 4:2:0 case
// (the tx unit counts at ss_y = 0 equal the 4:2:0 ones), so the table
// decisions are the luma leaf's have_tr / have_bl and the counts are the
// chroma pixels to the frame edge clamped to the chroma tx size
// (intra_prediction.c:705-761, :967-1035). cornerDelta optionally perturbs
// the top-left chroma sample so a coded residual exercises the UV-derived tx
// type and the coefficient path.
struct ChromaTarget422 {
    std::vector<std::uint8_t> u, v;
};

ChromaTarget422 chromaTarget422(int W, int H, int px, int py, int uvMode, int angle,
                                int cornerDelta = 0,
                                const std::vector<std::uint8_t>* uBase = nullptr,
                                const std::vector<std::uint8_t>* vBase = nullptr,
                                int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H;
    const int uvX = px / 2, uvY = py;
    int lumaB = 0;
    const int targetIdx = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(targetIdx >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16));
    const int dbw = lumaB / 2, dbh = lumaB;
    WalkOut o0 = runWalk(W, H, false, nullptr, uBase, vBase, false, true);
    std::vector<int> baseUvModes;
    readBack(o0, false, nullptr, nullptr, nullptr, nullptr, &baseUvModes, nullptr, true,
             nullptr, nullptr, false, true);
    REQUIRE(static_cast<int>(baseUvModes.size()) == o0.leafCount);
    const bool hasTop = py > 0;
    const bool hasLeft = px > 0;
    const int miRow = py / 4, miCol = px / 4;
    const int log2 = (lumaB == 16) ? 2 : 1;
    const int blkRow = (miRow & 15) >> log2;
    const int blkCol = (miCol & 15) >> log2;
    bool haveTR = false;
    if (hasTop && (uvX + dbw) < cw) {
        if (blkRow == 0) {
            haveTR = true;
        } else if (((blkCol + 1) << log2) < 16) {
            static const std::uint8_t kTr8[32] = {
                255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
                255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
            static const std::uint8_t kTr16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (lumaB == 16) ? kTr16 : kTr8;
            haveTR = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    bool haveBL = false;
    if (hasLeft && (uvY + dbh) < ch) {
        if (blkCol == 0) {
            const int startRow = (blkRow << log2);
            haveBL = (startRow + (lumaB / 4)) < 16;
        } else if (((blkRow + 1) << log2) < 16) {
            static const std::uint8_t kBl8[32] = {
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
                84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};
            static const std::uint8_t kBl16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
            const int idx = (blkRow << (5 - log2)) + blkCol;
            const std::uint8_t* table = (lumaB == 16) ? kBl16 : kBl8;
            haveBL = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    const int nTop = hasTop ? dbw : 0;
    const int nTR = haveTR ? ((cw - (uvX + dbw)) < dbw ? (cw - (uvX + dbw)) : dbw) : 0;
    const int nLeft = hasLeft ? dbh : 0;
    const int nBL = haveBL ? ((ch - (uvY + dbh)) < dbh ? (ch - (uvY + dbh)) : dbh) : 0;
    std::uint8_t above[2][32] = {}, left[2][64] = {}, al[2] = {}, pred[2][1024] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::vector<std::uint8_t>& rc = comp ? o0.reconV : o0.reconU;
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
        const int idx = leafIndexAt420(W, H, px, py - 1);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.aboveMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    if (hasLeft) {
        const int idx = leafIndexAt420(W, H, px - 2, py);
        REQUIRE((idx >= 0 && idx < static_cast<int>(baseUvModes.size())));
        nctx.leftMode = static_cast<intra::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(baseUvModes[idx])));
    }
    for (int comp = 0; comp < 2; ++comp) {
        intra::buildIntraPredictorsUv(pred[comp], dbw,
                                      static_cast<intra::UvPredictionMode>(uvMode), angle, dbw,
                                      dbh, al[comp], above[comp], nTop, nTR, left[comp],
                                      nLeft, nBL, nctx);
    }
    ChromaTarget422 t;
    t.u.assign((std::size_t)cw * ch, 0);
    t.v.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            t.u[(std::size_t)y * cw + x] = uBase ? (*uBase)[(std::size_t)y * cw + x] : srcU(x, y);
            t.v[(std::size_t)y * cw + x] = vBase ? (*vBase)[(std::size_t)y * cw + x] : srcV(x, y);
        }
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] = pred[0][r * dbw + c];
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] = pred[1][r * dbw + c];
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const int u0 = static_cast<int>(pred[0][r * dbw + c]) + cornerDelta;
                const int v0 = static_cast<int>(pred[1][r * dbw + c]) + cornerDelta;
                t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                    static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8k: fill 4:2:0 chroma base planes (V = 255 - U) with a per-pixel
// generator; the target leaf region is overwritten by chromaTarget420.
template <typename F>
void fillChroma420(int W, int H, std::vector<std::uint8_t>& bu,
                   std::vector<std::uint8_t>& bv, F fn) {
    const int cw = W / 2, ch = H / 2;
    bu.assign((std::size_t)cw * ch, 0);
    bv.assign((std::size_t)cw * ch, 0);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = fn(x, y);
            if (val < 0) val = 0;
            if (val > 255) val = 255;
            bu[(std::size_t)y * cw + x] = static_cast<std::uint8_t>(val);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint8_t>(255 - val);
    }
}

// P3-8l: CFL target builder for the 4:2:0 keyframe 8x8/16x16 lossy leaves.
// The chroma base planes are flat 128, so the target leaf's DC prediction is
// 128. A first walk with the luma override establishes the target leaf's luma
// reconstruction (luma decisions do not depend on chroma). The CFL AC input
// is then derived independently: 4:2:0 subsampling (2x2 sum << 1) followed by
// the average subtraction (intra_prediction.c:421-477). The target chroma is
// the exact CFL prediction at (alphaU, alphaV) (cfl_c.c:16-41):
// clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6)). The expected joint sign
// and alpha index follow cfl_idx_to_alpha / CFL_SIGN_U/V (definitions.h:
// 1112-1135): magnitude c = |alpha| - 1, index (u << 4) | v, signs 0/1/2 =
// zero/neg/pos, joint sign = U_sign * 3 + V_sign - 1. cornerDelta optionally
// perturbs a top-left patch so the CFL winner codes a nonzero residual.
struct CflTarget420 {
    std::vector<std::uint8_t> u, v;
    int signs = 0;
    int idx = 0;
};

int roundPow2Signed(int value, int n) {
    return value < 0 ? -(((-value) + ((1 << n) >> 1)) >> n)
                     : ((value + ((1 << n) >> 1)) >> n);
}

CflTarget420 cflTarget420(int W, int H, int px, int py, int alphaU, int alphaV,
                          const std::vector<std::uint8_t>* yOverride = nullptr,
                          int cornerDelta = 0, int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H / 2;
    const int uvX = px / 2, uvY = py / 2;
    int lumaB = 0;
    REQUIRE(leafIndexAt420(W, H, px, py, &lumaB) >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB / 2;
    std::vector<std::uint8_t> baseU((std::size_t)cw * ch, 128);
    std::vector<std::uint8_t> baseV((std::size_t)cw * ch, 128);
    WalkOut o0 = runWalk(W, H, false, yOverride, &baseU, &baseV);
    std::uint8_t luma[4096] = {0};
    for (int r = 0; r < lumaB; ++r)
        for (int c = 0; c < lumaB; ++c)
            luma[r * lumaB + c] = o0.reconY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[1024] = {0};
    int sum = 0;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = (luma[(2 * r) * lumaB + 2 * c] +
                           luma[(2 * r) * lumaB + 2 * c + 1] +
                           luma[(2 * r + 1) * lumaB + 2 * c] +
                           luma[(2 * r + 1) * lumaB + 2 * c + 1])
                          << 1;
            ac[r * db + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int log2db = (db == 4) ? 2 : (db == 8) ? 3 : 5;
    const int avg = (sum + ((db * db) >> 1)) >> (2 * log2db);
    for (int i = 0; i < db * db; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget420 t;
    t.u.assign((std::size_t)cw * ch, 128);
    t.v.assign((std::size_t)cw * ch, 128);
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = ac[r * db + c];
            const int pu = 128 + roundPow2Signed(alphaU * q, 6);
            const int pv = 128 + roundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pu < 0 ? 0 : (pu > 255 ? 255 : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pv < 0 ? 0 : (pv > 255 ? 255 : pv));
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + cornerDelta;
                const int v0 = static_cast<int>(t.v[i]) + cornerDelta;
                t.u[i] = static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8l: default srcY luma with a smooth 2D cosine bump inside the target
// leaf, so the leaf's reconstruction carries a strong AC component for CFL.
std::vector<std::uint8_t> cflLumaTile420(int W, int H, int px, int py, int B) {
    std::vector<std::uint8_t> y((std::size_t)W * H);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) y[(std::size_t)r * W + c] = srcY(c, r);
    fillCosineBump(y, W, px, py, B);
    return y;
}

// P3-8u: CFL target builder for the 8-bit 4:4:4 keyframe 8x8 and 16x16 lossy
// leaves. The chroma block sits at luma coordinates (uvX = px, uvY = py) and
// is the leaf's full luma block size (DB = lumaB = 8, 16 or 64). The reference
// CFL AC component (svt_cfl_luma_subsampling_420_lbd + svt_subtract_average_c)
// is mapped to 4:4:4 with no chroma subsampling: each luma reconstruction
// sample is taken at Q3 (luma << 3), then the block average is subtracted
// (round_offset (DB*DB)>>1, num_pel_log2 2*log2(DB)). A flat-128 chroma base
// gives the DC predictor 128, so the target chroma region is the exact CFL
// prediction clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6)).
struct CflTarget444 {
    std::vector<std::uint8_t> u, v;
    int signs = 0;
    int idx = 0;
};

CflTarget444 cflTarget444(int W, int H, int px, int py, int alphaU, int alphaV,
                          const std::vector<std::uint8_t>* yOverride = nullptr,
                          int cornerDelta = 0, int patchW = 1, int patchH = 1,
                          int expectB = 0) {
    const int cw = W, ch = H;
    const int uvX = px, uvY = py;
    int lumaB = 0;
    REQUIRE(leafIndexAt420(W, H, px, py, &lumaB) >= 0);
    if (expectB != 0) REQUIRE(lumaB == expectB);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int db = lumaB;
    const int log2db = (db == 8) ? 3 : (db == 16) ? 4 : 6;
    std::vector<std::uint8_t> baseU((std::size_t)cw * ch, 128);
    std::vector<std::uint8_t> baseV((std::size_t)cw * ch, 128);
    WalkOut o0 = runWalk(W, H, false, yOverride, &baseU, &baseV, true);
    std::uint8_t luma[4096] = {0};
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c)
            luma[r * db + c] = o0.reconY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[4096] = {0};
    int sum = 0;
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = static_cast<int>(luma[r * db + c]) << 3;
            ac[r * db + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int avg = (sum + ((db * db) >> 1)) >> (2 * log2db);
    for (int i = 0; i < db * db; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget444 t;
    t.u.assign((std::size_t)cw * ch, 128);
    t.v.assign((std::size_t)cw * ch, 128);
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < db; ++r)
        for (int c = 0; c < db; ++c) {
            const int q = ac[r * db + c];
            const int pu = 128 + roundPow2Signed(alphaU * q, 6);
            const int pv = 128 + roundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pu < 0 ? 0 : (pu > 255 ? 255 : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pv < 0 ? 0 : (pv > 255 ? 255 : pv));
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + cornerDelta;
                const int v0 = static_cast<int>(t.v[i]) + cornerDelta;
                t.u[i] = static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

// P3-8y: CFL target builder for the 8-bit 4:2:2 keyframe 8x8, 16x16 and 64x64
// lossy leaves. The chroma block sits at half-width / full-height coordinates
// (uvX = px / 2, uvY = py) and is CW x CH = (lumaB / 2) x lumaB samples. The
// pinned reference only carries 4:2:0 luma subsampling; the mapped 4:2:2 AC
// input (ss_x = 1, ss_y = 0) averages each horizontal luma pair at Q3
// ((a + b) << 2, cflLumaSubsampling422Lbd), then subtracts the block average
// (round_offset (CW*CH)>>1, num_pel_log2 log2(CW*CH)). A flat-128 chroma base
// gives the DC predictor 128, so the target chroma region is the exact CFL
// prediction clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6)).
struct CflTarget422 {
    std::vector<std::uint8_t> u, v;
    int signs = 0;
    int idx = 0;
};

CflTarget422 cflTarget422(int W, int H, int px, int py, int alphaU, int alphaV,
                          const std::vector<std::uint8_t>* yOverride = nullptr,
                          int cornerDelta = 0, int patchW = 1, int patchH = 1) {
    const int cw = W / 2, ch = H;
    const int uvX = px / 2, uvY = py;
    int lumaB = 0;
    REQUIRE(leafIndexAt420(W, H, px, py, &lumaB) >= 0);
    REQUIRE((lumaB == 8 || lumaB == 16 || lumaB == 64));
    const int dbw = lumaB / 2, dbh = lumaB;
    std::vector<std::uint8_t> baseU((std::size_t)cw * ch, 128);
    std::vector<std::uint8_t> baseV((std::size_t)cw * ch, 128);
    WalkOut o0 = runWalk(W, H, false, yOverride, &baseU, &baseV, false, true);
    std::uint8_t luma[4096] = {0};
    for (int r = 0; r < lumaB; ++r)
        for (int c = 0; c < lumaB; ++c)
            luma[r * lumaB + c] = o0.reconY[(std::size_t)(py + r) * W + px + c];
    std::int16_t ac[2048] = {0};
    int sum = 0;
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            const int q = (luma[r * lumaB + 2 * c] + luma[r * lumaB + 2 * c + 1]) << 2;
            ac[r * dbw + c] = static_cast<std::int16_t>(q);
            sum += q;
        }
    const int npel = dbw * dbh;
    int log2npel = 0;
    while ((1 << log2npel) < npel) ++log2npel;
    const int avg = (sum + (npel >> 1)) >> log2npel;
    for (int i = 0; i < npel; ++i) ac[i] = static_cast<std::int16_t>(ac[i] - avg);
    CflTarget422 t;
    t.u.assign((std::size_t)cw * ch, 128);
    t.v.assign((std::size_t)cw * ch, 128);
    auto signOf = [](int a) { return a > 0 ? 2 : (a < 0 ? 1 : 0); };
    const int magU = alphaU > 0 ? alphaU - 1 : (alphaU < 0 ? -alphaU - 1 : 0);
    const int magV = alphaV > 0 ? alphaV - 1 : (alphaV < 0 ? -alphaV - 1 : 0);
    t.signs = signOf(alphaU) * 3 + signOf(alphaV) - 1;
    t.idx = ((magU << 4) | magV);
    for (int r = 0; r < dbh; ++r)
        for (int c = 0; c < dbw; ++c) {
            const int q = ac[r * dbw + c];
            const int pu = 128 + roundPow2Signed(alphaU * q, 6);
            const int pv = 128 + roundPow2Signed(alphaV * q, 6);
            t.u[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pu < 0 ? 0 : (pu > 255 ? 255 : pu));
            t.v[(std::size_t)(uvY + r) * cw + uvX + c] =
                static_cast<std::uint8_t>(pv < 0 ? 0 : (pv > 255 ? 255 : pv));
        }
    if (cornerDelta != 0) {
        for (int r = 0; r < patchH; ++r)
            for (int c = 0; c < patchW; ++c) {
                const std::size_t i = (std::size_t)(uvY + r) * cw + uvX + c;
                const int u0 = static_cast<int>(t.u[i]) + cornerDelta;
                const int v0 = static_cast<int>(t.v[i]) + cornerDelta;
                t.u[i] = static_cast<std::uint8_t>(u0 > 255 ? 255 : (u0 < 0 ? 0 : u0));
                t.v[i] = static_cast<std::uint8_t>(v0 > 255 ? 255 : (v0 < 0 ? 0 : v0));
            }
    }
    return t;
}

}  // namespace

TEST_CASE("P4-3: generic all-NONE keyframe walk emits a read-back-consistent tile (128x64, 128x128)") {
    for (int g = 0; g < 2; ++g) {
        const int W = 128, H = g == 0 ? 64 : 128;
        CAPTURE(W);
        CAPTURE(H);
        WalkOut o = runWalk(W, H, false);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == (W / 64) * (H / 64));
        readBack(o, false);
    }
}

TEST_CASE("P4-3: generic all-NONE keyframe walk on partial edge SBs (176x168, 192x128)") {
    // 176x168: 3x3 SBs; the last SB row/col are partial (40 rows / 48 cols
    // visible) but keep has_rows/has_cols true, so the 64x64 leaves are coded
    // with edge-clamped prediction and coefficient contexts. 176x144 (16-px
    // bottom row) forces the recursive tree and is covered by the P4-3 tail
    // case below.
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

TEST_CASE("P4-3: recursive partition tree - 16x16 leaves at partial edges (176x144)") {
    // 176x144 = 3x3 SBs. Rows 0/1 are full 64x64 NONE leaves. The bottom SB
    // row is 16 px high: each 64x64 root has has_rows = 0 -> gathered 2-symbol
    // alias SPLIT; each 32x32 has has_rows = 0 -> alias SPLIT; the 16x16
    // blocks are full-has_rows/has_cols NONE leaves (11 leaves across the
    // bottom row). 6 x 64x64 + 11 x 16x16 = 17 leaves.
    WalkOut o = runWalk(176, 144, false);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 17);
    // The split bottom row really coded residual in the 16x16 leaves: the
    // leaf-6..16 eobs are the bottom-row leaves (indices 0..5 are the 64x64
    // leaves of rows 0/1 in DFS order? row 0 SBs 0..2 then row 1 SBs 0..2).
    int bottomLumaEob = 0;
    for (int i = 6; i < 17; ++i) bottomLumaEob += (o.eobsY[i] > 0) ? 1 : 0;
    CHECK(bottomLumaEob > 0);
    readBack(o, false);
    int nonzero = 0;
    for (std::uint8_t v : o.reconY) nonzero += (v != 0);
    CHECK(nonzero > (176 * 144) / 2);
}

TEST_CASE("P4-3: recursive partition tree - 1280x720 (240 SBs + 80 16x16 edge leaves)") {
    // 1280x720 = 20x12 SBs. Rows 0..10 are full 64x64 NONE leaves (220).
    // The bottom SB row is 16 px high and the full 1280 width: 20 SBs split
    // 64 -> 32 -> 16, giving 80 16x16 leaves (4 per SB). 220 + 80 = 300.
    WalkOut o = runWalk(1280, 720, false);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 300);
    readBack(o, false);
}

TEST_CASE("P4-3 tail: recursive tree mixed depths (80x64, 64x96, 32x32)") {
    // 80x64: 2 SBs; right SB is 16 px wide -> 64 alias SPLIT, 32 alias SPLIT,
    // four 16x16 leaves (one 16-wide column, 4 rows).
    {
        WalkOut o = runWalk(80, 64, false);
        CHECK(o.leafCount == 5);
        readBack(o, false);
    }
    // 64x96: 2 SBs; bottom SB is 32 px high -> 64 alias SPLIT, each 32x32 has
    // both flags true and is SPLIT with the full 10-symbol CDF, 8 16x16
    // leaves.
    {
        WalkOut o = runWalk(64, 96, false);
        CHECK(o.leafCount == 9);
        readBack(o, false);
    }
    // 32x32: one SB; 64 has both flags false (forced symbol-less SPLIT), the
    // 32x32 is SPLIT with the full CDF, four 16x16 leaves with the top-left
    // one at the frame origin (no top/left neighbours -> DC 128).
    {
        WalkOut o = runWalk(32, 32, false);
        CHECK(o.leafCount == 4);
        readBack(o, false);
    }
}

TEST_CASE("P4-3: generic keyframe walk mono (128x64 mono)") {
    WalkOut o = runWalk(128, 64, true);
    CHECK(o.tileSize > 0);
    CHECK(o.reconU.empty());
    readBack(o, true);
}

TEST_CASE("P4-3 tail: recursive tree mono (80x64 mono, 16x16 leaves; no UV symbols)") {
    WalkOut o = runWalk(80, 64, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 5);
    CHECK(o.reconU.empty());
    readBack(o, true);
}



TEST_CASE("P4-3: 8-bit keyframe geometry predicate accepts every 8-multiple grid") {
    int checked = 0;
    int valid = 0;
    for (int w = 8; w <= 4096; w += 8) {
        for (int h = 8; h <= 4096; h += 8) {
            const bool got = pipeline::keyframeGridGeometryValid(w, h, nullptr);
            CAPTURE(w);
            CAPTURE(h);
            CHECK(got);
            ++checked;
            if (got) ++valid;
        }
    }
    CHECK(checked == 262144);
    CHECK(valid == 262144);
}

TEST_CASE("P4-3: minimum and boundary keyframe grids round-trip (16x16, 40x48, 48x48, 1024x1024)") {
    struct Case {
        int W;
        int H;
        int leaves;
    };
    static const Case cases[] = {{16, 16, 1}, {40, 48, 1}, {48, 48, 1}, {1024, 1024, 256}};
    for (const Case& c : cases) {
        CAPTURE(c.W);
        CAPTURE(c.H);
        WalkOut o = runWalk(c.W, c.H, false);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == c.leaves);
        readBack(o, false);
    }
    {
        WalkOut o = runWalk(16, 16, true);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == 1);
        CHECK(o.reconU.empty());
        readBack(o, true);
    }
}

TEST_CASE("P4-3: every accepted residue class round-trips") {
    const int residues[6] = {0, 16, 32, 40, 48, 56};
    const auto splitOk = [](int r) { return r == 0 || r == 16 || r == 32 || r == 48; };
    const auto leafOk = [](int r) { return r == 0 || r == 40 || r == 48 || r == 56; };
    int cases = 0;
    for (int rw : residues) {
        for (int rh : residues) {
            if (!((splitOk(rw) && splitOk(rh)) || (leafOk(rw) && leafOk(rh)))) continue;
            const int W = rw == 0 ? 64 : rw;
            const int H = rh == 0 ? 64 : rh;
            CAPTURE(W);
            CAPTURE(H);
            WalkOut o = runWalk(W, H, false);
            CHECK(o.tileSize > 0);
            readBack(o, false);
            ++cases;
        }
    }
    CHECK(cases == 28);
}

TEST_CASE("P3-7a: keyframe 16x16 leaf luma runs intra TXT and selects IDTX for a corner impulse") {
    std::vector<std::uint8_t> y = constantLuma(128, 96, 128);
    y[(std::size_t)64 * 128 + 0] = 248;  // +120 impulse at leaf (0,64)
    WalkOut o = runWalk(128, 96, false, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    readBack(o, false, &types);
    REQUIRE(types.size() == 18);
    CHECK(types[0] == entropy::DCT_DCT);  // 64x64 leaf: DCTONLY
    CHECK(types[2] == entropy::IDTX);     // 16x16 leaf at (0,64)
    CHECK(o.eobsY[2] > 0);
    CHECK(o.reconY[(std::size_t)64 * 128 + 0] > 200);
}

TEST_CASE("P3-7a: keyframe 16x16 leaf luma keeps DCT_DCT on a smooth cosine residual") {
    std::vector<std::uint8_t> y = constantLuma(128, 96, 128);
    fillCosineBump(y, 128, 0, 64, 16);
    WalkOut o = runWalk(128, 96, false, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    readBack(o, false, &types);
    REQUIRE(types.size() == 18);
    CHECK(types[2] == entropy::DCT_DCT);
    CHECK(o.eobsY[2] > 0);
}

TEST_CASE("P3-7a: keyframe 8x8 leaf luma runs intra TXT and selects IDTX for a corner impulse") {
    std::vector<std::uint8_t> y = constantLuma(72, 72, 128);
    y[0 * 72 + 64] = 248;  // +120 impulse at leaf (64,0)
    WalkOut o = runWalk(72, 72, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    readBack(o, true, &types);
    REQUIRE(types.size() == 18);
    CHECK(types[0] == entropy::DCT_DCT);  // 64x64 leaf: DCTONLY
    CHECK(types[1] == entropy::IDTX);     // 8x8 leaf at (64,0)
    CHECK(o.eobsY[1] > 0);
    CHECK(o.reconY[64] > 200);
}

TEST_CASE("P3-7a: keyframe 8x8 leaf luma keeps DCT_DCT on a smooth cosine residual") {
    std::vector<std::uint8_t> y = constantLuma(72, 72, 128);
    fillCosineBump(y, 72, 64, 0, 8);
    WalkOut o = runWalk(72, 72, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    readBack(o, true, &types);
    REQUIRE(types.size() == 18);
    CHECK(types[1] == entropy::DCT_DCT);
    CHECK(o.eobsY[1] > 0);
}

TEST_CASE("P3-8a: 8-bit keyframe 8x8 leaf luma mode search selects V_PRED for a vertical copy") {
    std::vector<std::uint8_t> y = constantLuma(72, 72, 128);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 72 + c] = 180;  // top-left 64x64
    for (int r = 56; r < 64; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = 180;  // top neighbour
    for (int r = 64; r < 72; ++r)
        for (int c = 56; c < 64; ++c) y[(std::size_t)r * 72 + c] = 60;  // left neighbour
    for (int r = 64; r < 72; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = 180;  // leaf (64,64)
    WalkOut o = runWalk(72, 72, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, true, &types, &modes, &angles);
    REQUIRE(modes.size() == 18);
    REQUIRE(angles.size() == 18);
    CHECK(modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(modes[17] == static_cast<int>(entropy::V_PRED));
    CHECK(angles[17] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8a: 8-bit keyframe 8x8 leaf luma mode search selects H_PRED for a horizontal copy") {
    std::vector<std::uint8_t> y = constantLuma(72, 72, 128);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 72 + c] = 180;  // top-left 64x64
    for (int r = 56; r < 64; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = 60;  // top neighbour
    for (int r = 64; r < 72; ++r)
        for (int c = 56; c < 64; ++c) y[(std::size_t)r * 72 + c] = 180;  // left neighbour
    for (int r = 64; r < 72; ++r)
        for (int c = 64; c < 72; ++c) y[(std::size_t)r * 72 + c] = 180;  // leaf (64,64)
    WalkOut o = runWalk(72, 72, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, true, &types, &modes, &angles);
    REQUIRE(modes.size() == 18);
    REQUIRE(angles.size() == 18);
    CHECK(modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(modes[17] == static_cast<int>(entropy::H_PRED));
    CHECK(angles[17] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy") {
    std::vector<std::uint8_t> y = constantLuma(128, 96, 128);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = 180;  // top-left 64x64
    for (int r = 64; r < 80; ++r)
        for (int c = 0; c < 16; ++c) y[(std::size_t)r * 128 + c] = 60;  // leaf 2: left neighbour
    for (int r = 64; r < 80; ++r)
        for (int c = 16; c < 32; ++c) y[(std::size_t)r * 128 + c] = 180;  // leaf 3: (16,64)
    WalkOut o = runWalk(128, 96, false, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, false, &types, &modes, &angles);
    REQUIRE(modes.size() == 18);
    REQUIRE(angles.size() == 18);
    CHECK(modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(modes[3] == static_cast<int>(entropy::V_PRED));
    CHECK(angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects H_PRED for a horizontal copy") {
    std::vector<std::uint8_t> y = constantLuma(128, 96, 128);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 128 + c] = 180;  // top-left 64x64
    for (int c = 16; c < 32; ++c) y[(std::size_t)63 * 128 + c] = 60;  // top neighbour stripe
    for (int r = 64; r < 80; ++r)
        for (int c = 0; c < 16; ++c) y[(std::size_t)r * 128 + c] = 180;  // leaf 2: left neighbour
    for (int r = 64; r < 80; ++r)
        for (int c = 16; c < 32; ++c) y[(std::size_t)r * 128 + c] = 180;  // leaf 3: (16,64)
    WalkOut o = runWalk(128, 96, false, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, false, &types, &modes, &angles);
    REQUIRE(modes.size() == 18);
    REQUIRE(angles.size() == 18);
    // Leaf 0 is the top-left 64x64 (now searched by P3-8f): its own bottom row
    // carries the stripe at cols 16..31, so the 64x64 search picks V_PRED with
    // angle delta +3 (decoded raw symbol 3) for it.
    CHECK(modes[0] == static_cast<int>(entropy::V_PRED));
    CHECK(angles[0] == 3);
    CHECK(modes[3] == static_cast<int>(entropy::H_PRED));
    CHECK(angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8f: 8-bit keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy") {
    const std::vector<std::uint8_t> y = modeTile128(true);
    WalkOut o = runWalk(128, 128, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, true, &types, &modes, &angles);
    REQUIRE(modes.size() == 4);
    REQUIRE(angles.size() == 4);
    CHECK(modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(modes[3] == static_cast<int>(entropy::V_PRED));
    CHECK(angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8f: 8-bit keyframe 64x64 leaf luma mode search selects H_PRED for a horizontal copy") {
    const std::vector<std::uint8_t> y = modeTile128(false);
    WalkOut o = runWalk(128, 128, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles;
    readBack(o, true, &types, &modes, &angles);
    REQUIRE(modes.size() == 4);
    REQUIRE(angles.size() == 4);
    CHECK(modes[0] == static_cast<int>(entropy::DC_PRED));
    CHECK(modes[3] == static_cast<int>(entropy::H_PRED));
    CHECK(angles[3] == 3);  // decoded raw symbol: angle_delta 0 + MAX_ANGLE_DELTA
}

TEST_CASE("P3-8g: 8-bit keyframe 8x8 leaf luma search selects every filter-intra mode") {
    const int W = 72, H = 72, B = 8, px = 64, py = 64, target = 17;
    for (int f = 0; f < 5; ++f) {
        CAPTURE(f);
        const std::vector<std::uint8_t> y = fiTargetLuma(W, H, px, py, B, f, true);
        WalkOut o = runWalk(W, H, true, &y);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == 18);
        std::vector<entropy::TxType> types;
        std::vector<int> modes, angles, fi;
        readBack(o, true, &types, &modes, &angles, &fi);
        REQUIRE(fi.size() == 18);
        REQUIRE(modes.size() == 18);
        REQUIRE(angles.size() == 18);
        CHECK(modes[target] == static_cast<int>(entropy::DC_PRED));
        CHECK(angles[target] == 0);
        CHECK(fi[target] == f);
        CHECK(o.eobsY[target] == 0);
    }
}

TEST_CASE("P3-8g: 8-bit keyframe 16x16 leaf luma search selects every filter-intra mode") {
    const int W = 128, H = 96, B = 16, px = 16, py = 64, target = 3;
    for (int f = 0; f < 5; ++f) {
        CAPTURE(f);
        const std::vector<std::uint8_t> y = fiTargetLuma(W, H, px, py, B, f, false);
        WalkOut o = runWalk(W, H, false, &y);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == 18);
        std::vector<entropy::TxType> types;
        std::vector<int> modes, angles, fi;
        readBack(o, false, &types, &modes, &angles, &fi);
        REQUIRE(fi.size() == 18);
        REQUIRE(modes.size() == 18);
        REQUIRE(angles.size() == 18);
        CHECK(modes[target] == static_cast<int>(entropy::DC_PRED));
        CHECK(angles[target] == 0);
        CHECK(fi[target] == f);
        CHECK(o.eobsY[target] == 0);
    }
}

TEST_CASE("P3-8g: coded filter-intra residual uses the mapped tx-type context") {
    const int W = 72, H = 72, B = 8, px = 64, py = 64, target = 17;
    // FILTER_PAETH_PRED (4) maps to DC_PRED for the tx-type CDF row
    // (common_utils.c:33), not PAETH_PRED. A perturbed corner forces a coded
    // coefficient block so the tx-type symbol and CDF state are exercised.
    const std::vector<std::uint8_t> y = fiTargetLuma(W, H, px, py, B, 4, true, 96);
    WalkOut o = runWalk(W, H, true, &y);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<entropy::TxType> types;
    std::vector<int> modes, angles, fi;
    readBack(o, true, &types, &modes, &angles, &fi);
    REQUIRE(fi.size() == 18);
    CHECK(modes[target] == static_cast<int>(entropy::DC_PRED));
    CHECK(angles[target] == 0);
    CHECK(fi[target] == 4);
    CHECK(o.eobsY[target] > 0);
}

// P3-8i: independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8
// lossy leaf. The target leaf at (64,64) is leaf 17 of 72x72; its chroma block
// is 4x4 at uvX=32, uvY=32 with above and left edges from the earlier leaves.
TEST_CASE("P3-8i: 8-bit 4:2:0 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    CHECK(o.reconU[(std::size_t)32 * 36 + 32] == c.u[(std::size_t)32 * 36 + 32]);
    CHECK(o.reconV[(std::size_t)32 * 36 + 32] == c.v[(std::size_t)32 * 36 + 32]);
}

TEST_CASE("P3-8i: 8-bit 4:2:0 keyframe 8x8 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8i: 8-bit 4:2:0 keyframe 8x8 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8i: 8-bit 4:2:0 keyframe 8x8 leaf chroma search selects a UV angle delta") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8i: coded chroma residual under a non-DC UV mode uses the UV-derived tx type") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    // A perturbed corner forces chroma coefficients through the UV-derived tx
    // type of the chosen non-DC UV mode; the
    // read-back must consume the same symbols and CDF state (the decoder gate
    // checks the recon). The corner spike moves the winner from UV_V_PRED to a
    // non-DC mode with coded chroma (UV_PAETH_PRED, ADST_ADST at TX_4X4), so
    // the assertion is that a non-DC UV mode with coefficients is emitted.
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 48);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

// P3-8j: independent chroma UV mode search on the 8-bit 4:2:0 keyframe 16x16
// lossy leaf (8x8 chroma block, TX_8X8). The target leaf at (112,80) is leaf
// 17 of 128x96; its chroma block is 8x8 at uvX=56, uvY=40 with above and left
// edges from leaves 15 and 16 (which are themselves searched).
TEST_CASE("P3-8j: 8-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    // A chroma base whose target above row alternates 20/200 while the left
    // column is 200 and the above-left sample is 100 makes the pure vertical
    // copy (angle 0) the unique zero-residual predictor: PAETH picks the
    // above-left sample at the 20 columns, H copies the left column, DC
    // averages, and the angled deltas pull in the left/top-right samples.
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint8_t> bu((std::size_t)cw * ch), bv((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            int val = 120;
            if (y == 39) {
                if (x >= 56) val = ((x - 56) & 1) ? 200 : 20;
                else if (x == 55) val = 100;
            } else if (x == 55 && y >= 40) {
                val = 200;
            }
            bu[(std::size_t)y * cw + x] = static_cast<std::uint8_t>(val);
            bv[(std::size_t)y * cw + x] = static_cast<std::uint8_t>(255 - val);
        }
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, nullptr, &bu,
                         &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    CHECK(o.reconU[(std::size_t)40 * 64 + 56] == c.u[(std::size_t)40 * 64 + 56]);
    CHECK(o.reconV[(std::size_t)40 * 64 + 56] == c.v[(std::size_t)40 * 64 + 56]);
}

TEST_CASE("P3-8j: 8-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8j: 8-bit 4:2:0 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8j: 8-bit 4:2:0 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8j: 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_8X8") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 48);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

// P3-8k: independent chroma UV mode search on the 8-bit 4:2:0 keyframe 64x64
// lossy leaf (32x32 chroma block, TX_32X32). Target leaf 3 at (64,64) of
// 128x128 (leaf order 0:(0,0), 1:(64,0), 2:(0,64), 3:(64,64)); its above row
// is the bottom row of leaf 1's chroma block and its left column is leaf 2's
// right column. hasTop and hasLeft are true; haveTR is false at the right
// frame edge (px + 64 == W).
TEST_CASE("P3-8k: 8-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    std::vector<std::uint8_t> bu, bv;
    // Above leaf (64,0): two horizontal values 60 (x 32..47) / 200 (x 48..63)
    // so the target above row is a strong step along x. Left leaf (0,64): two
    // vertical values 40 (y 32..47) / 220 (y 48..63) so the left column is
    // unlike the above row. Above-left leaf (0,0) is a flat 100. The pure
    // vertical copy (angle 0) then reproduces the target exactly and no other
    // mode does: H copies the left column, PAETH mixes above/left/above-left,
    // DC averages, and angled V deltas shift the above samples.
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, nullptr, &bu,
                         &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(uvAngles.size() == 4);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    CHECK(o.reconU[(std::size_t)32 * 64 + 32] == c.u[(std::size_t)32 * 64 + 32]);
    CHECK(o.reconV[(std::size_t)32 * 64 + 32] == c.v[(std::size_t)32 * 64 + 32]);
}

TEST_CASE("P3-8k: 8-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    std::vector<std::uint8_t> bu, bv;
    // Above leaf (64,0) flat 100, left leaf (0,64) two horizontal bands
    // 40/220, above-left leaf (0,0) flat 140 (so PAETH is not an exact copy of
    // the left column). The pure horizontal copy (angle 0) reproduces the
    // two-band target exactly; V predicts the flat above row, PAETH mixes the
    // above/left/above-left samples, and angled H deltas shift the left rows.
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        if (x < 32 && y < 32) return 140;
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, nullptr, &bu,
                         &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(uvAngles.size() == 4);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8k: 8-bit 4:2:0 keyframe 64x64 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    std::vector<std::uint8_t> bu, bv;
    // Above leaf (64,0) two vertical bands 60/200, left leaf (0,64) two
    // horizontal bands 40/220, above-left leaf (0,0) flat 100. The four
    // quadrants of the PAETH predictor take different choices among
    // above/left/above-left, so the target is not a copy of any single edge.
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0, 0, nullptr,
                         &bu, &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(uvAngles.size() == 4);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8k: 8-bit 4:2:0 keyframe 64x64 leaf chroma search selects a UV angle delta") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    std::vector<std::uint8_t> bu, bv;
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3, 0, nullptr, &bu,
                         &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(uvAngles.size() == 4);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8k: 64x64 leaf coded chroma residual under a non-DC UV mode uses TX_32X32") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    std::vector<std::uint8_t> bu, bv;
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return (x < 48) ? 60 : 200;
        if (x < 32 && y >= 32) return (y < 48) ? 40 : 220;
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 64, nullptr, &bu,
                         &bv, 8, 8);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 4);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8k: 8-bit 4:2:0 64x64 keyframe leaf chroma search selects the top-right count on a non-rightmost leaf") {
    const int W = 192, H = 128, px = 64, py = 64, target = 4;
    std::vector<std::uint8_t> bu, bv;
    // 192x128 = 3x2 SBs, six 64x64 leaves: 0:(0,0) 1:(64,0) 2:(128,0)
    // 3:(0,64) 4:(64,64) 5:(128,64). Target leaf 4 has above row
    // x 32..95: leaf 1 (x 32..63) a low ramp 40..102 and leaf 2 (x 64..95) a
    // high ramp 200..231, and left column from leaf 3 a vertical ramp
    // 150..243. UV_D45_PRED at angle 0 reads above[x + y + 1] up to index 63,
    // so the top-right 32 samples (above[32..63] from leaf 2, available since
    // px + 64 = 128 < W and the leaf is 64-aligned) are required for the
    // exact target; with nTR = 0 the right half of the block would not match.
    fillChroma420(W, H, bu, bv, [&](int x, int y) {
        if (x >= 32 && x < 64 && y < 32) return 40 + 2 * (x - 32);
        if (x >= 64 && x < 96 && y < 32) return 200 + (x - 64);
        if (x < 32 && y >= 32) return 150 + 3 * (y - 32);
        return 100;
    });
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0, 0, nullptr, &bu,
                         &bv);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 6);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 6);
    REQUIRE(uvAngles.size() == 6);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8k: flat 4:2:0 chroma keeps UV_DC_PRED on 64x64 keyframe leaves") {
    const int W = 128, H = 96;
    std::vector<std::uint8_t> bu((std::size_t)(W / 2) * (H / 2), 128);
    std::vector<std::uint8_t> bv((std::size_t)(W / 2) * (H / 2), 128);
    WalkOut o = runWalk(W, H, false, nullptr, &bu, &bv);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false);
    REQUIRE(uvModes.size() == 18);
    for (int i = 0; i < 2; ++i) {
        CAPTURE(i);
        CHECK(uvModes[i] == static_cast<int>(entropy::UV_DC_PRED));
        CHECK(uvAngles[i] == 0);
        CHECK(o.eobsU[i] == 0);
        CHECK(o.eobsV[i] == 0);
    }
}

// P3-8j fix-forward: a filter-intra luma winner uses the mapped UV fast-rate
// row fimode_to_intramode[fi] (definitions.h:1304; mode_decision.c:3323-3327),
// not the DC_PRED luma symbol. Fixture: 72x72, leaf 17 (64,64), luma built as
// the exact FILTER_V predictor of its neighbours (lumaFi=1, emitted luma mode
// DC_PRED), chroma target is the UV_V_PRED predictor with a +24 corner delta.
// P3-8j: the mapped row (V_PRED) selected UV_V_PRED angle 0 with coded chroma;
// the old P3-8i DC row selected UV_SMOOTH_V_PRED instead (firow_old.log vs
// firow_new.log, 10 of 55 probed FI fixtures differ).
// P3-8l: with the CFL candidate enabled on the 8x8 leaf, the same +24-corner
// fixture is now won by UV_CFL_PRED (CFL cost below the independent winner for
// both the mapped and the DC row, so this fixture no longer discriminates the
// row by mode identity). The mapped row still feeds chooseKeyframeChroma420
// (both the independent UV fast-rate row and the CFL mode/alpha rate); this
// case pins the FI luma winner, the emitted luma mode and the CFL read-back.
TEST_CASE("P3-8j/P3-8l: filter-intra luma winner feeds the mapped UV row and selects CFL on the corner-delta fixture") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const std::vector<std::uint8_t> y = fiTargetLuma(W, H, px, py, 8, 1, false);
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 24, &y);
    WalkOut o = runWalk(W, H, false, &y, &c.u, &c.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> modes, angles, fi, uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, &modes, &angles, &fi, &uvModes, &uvAngles, true, &cflSigns,
             &cflIdx);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(fi.size() == 18);
    REQUIRE(modes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(fi[target] == 1);  // FILTER_V_PRED luma winner
    CHECK(modes[target] == static_cast<int>(entropy::DC_PRED));
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] >= 0);
    CHECK(cflIdx[target] >= 0);
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

// P3-8l: CFL chroma search on the 8-bit 4:2:0 keyframe 16x16 and 8x8 lossy
// leaves (cfl_allowed = 1, cfl_level 1 -> itr_th = 2 for allintra ENC_MR;
// reference product_coding_loop.c:6879-6885, :3500-3631, :3850-3958). The
// target chroma is the exact CFL prediction built from the target leaf's own
// luma reconstruction over a flat-128 chroma base (DC predictor 128), so CFL
// is the zero-residual candidate. Selected joint signs/indices follow
// cfl_idx_to_alpha and CFL_SIGN_U/V. The read-back consumes the UV mode
// symbol followed by readCflAlphas whenever UV_CFL_PRED is decoded.
TEST_CASE("P3-8l: 8-bit 4:2:0 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const CflTarget420 t = cflTarget420(W, H, px, py, 4, -3, &y);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 6);
    CHECK(cflIdx[target] == 0x32);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    // The CFL reconstruction reproduces the exact prediction target.
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            const std::size_t i = (std::size_t)(40 + r) * 64 + 56 + c;
            CAPTURE(r);
            CAPTURE(c);
            CHECK(o.reconU[i] == t.u[i]);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8l: 16x16 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // U stays flat 128 (alpha 0); V carries alpha +4 (magnitude 3): joint
    // sign 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget420 t = cflTarget420(W, H, px, py, 0, 4, &y);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 1);
    CHECK(cflIdx[target] == 0x03);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            const std::size_t i = (std::size_t)(40 + r) * 64 + 56 + c;
            CHECK(o.reconU[i] == 128);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8l: 8-bit 4:2:0 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget420 t = cflTarget420(W, H, px, py, 3, 2, &y);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 7);
    CHECK(cflIdx[target] == 0x21);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            const std::size_t i = (std::size_t)(32 + r) * 36 + 32 + c;
            CAPTURE(r);
            CAPTURE(c);
            CHECK(o.reconU[i] == t.u[i]);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8l: 16x16 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // A +40 patch on the top-left 4x4 of the 8x8 chroma block keeps the CFL
    // winner but forces coded residual in both chroma planes. The exact
    // alpha magnitudes depend on the R-D tradeoff the patch introduces, so
    // this case asserts the CFL winner and coded eobs while the exact-target
    // cases above pin the selected signs/index. The CFL tx type is DCT_DCT
    // (product_coding_loop.c:3750) and the chroma coefficient direction is
    // uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget420 t = cflTarget420(W, H, px, py, 4, -3, &y, 40, 4, 4);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] >= 0);
    CHECK(cflIdx[target] >= 0);
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8l: flat chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const int cw = W / 2, ch = H / 2;
    std::vector<std::uint8_t> flat((std::size_t)cw * ch, 128);
    WalkOut o = runWalk(W, H, false, &y, &flat, &flat);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8l: 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 64);
    const CflTarget420 t = cflTarget420(W, H, px, py, 4, -3, &y);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(cflSigns.size() == 4);
    REQUIRE(cflIdx.size() == 4);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
}

// P3-8x: independent chroma UV mode search on the 8-bit 4:2:2 keyframe 16x16
// and 8x8 lossy leaves. The 4:2:2 chroma block is 8x16 at half-width /
// full-height coordinates for a 16x16 luma leaf (uvX = px / 2, uvY = py,
// TX_8X16, BLOCK_8X16) and 4x8 for an 8x8 leaf (TX_4X8, BLOCK_4X8). The
// pinned reference hardcodes 4:2:0 chroma subsampling (ss_x = ss_y = 1 in
// enc_intra_prediction.c:442-443 and product_coding_loop.c:7466-7734), so this
// is a mapped extension: the reference availability helpers with ss_x = 1,
// ss_y = 0 give the luma 8x8/16x16 have_tr / have_bl decisions (the tx unit
// counts at ss_y = 0 equal the 4:2:0 ones) and counts clamped to the chroma tx
// size. chromaTarget422 builds the target block from the independent
// predictor of the reconstructed edges; a first 4:2:2 walk establishes the
// chroma edges and the neighbour UV modes.
TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const int cw = W / 2, ch = H;
    // Steep horizontal base gradient, as in the P3-8q/P3-8s 4:4:4 V fixtures:
    // the exact V_PRED angle-0 copy has zero residual, and its all-zero TX_8X16
    // coefficient estimate is costlier than a small residual under an angle
    // delta, so the RD only prefers the exact copy when the alternative
    // angle's chroma SSE is clearly larger.
    std::vector<std::uint8_t> ub((std::size_t)cw * ch), vb((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            ub[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * cw + x]);
        }
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, &ub, &vb);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const int cw = W / 2, ch = H;
    // Steep vertical base gradient (mirror of the V fixture): the exact
    // H_PRED angle-0 copy of the left column has zero residual, while any
    // angle delta that mixes in the above row (25/row vertical step, 7/column
    // horizontal step) has a clearly larger chroma SSE than the all-zero
    // TX_8X16 coefficient estimate saving.
    std::vector<std::uint8_t> ub((std::size_t)cw * ch), vb((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            ub[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>((y * 25 + x * 7 + 29) & 0xff);
            vb[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * cw + x]);
        }
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0, 0, &ub, &vb);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_8X16") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const int cw = W / 2, ch = H;
    // Steep horizontal base gradient as in the V fixture, plus a 4x4 patch of
    // +160 around the target's top-left sample: the exact V_PRED angle-0 copy
    // stays the RD winner (any other UV mode has a much larger residual
    // against the gradient) while the patch forces chroma coefficients through
    // the UV-derived tx type at TX_8X16 in both planes (a single +48 corner
    // sample quantizes to zero at qindex 100 in both planes).
    std::vector<std::uint8_t> ub((std::size_t)cw * ch), vb((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            ub[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * cw + x]);
        }
    const ChromaTarget422 c = chromaTarget422(
        W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 160, &ub, &vb, 4, 4);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8x: flat 4:2:2 chroma keeps UV_DC_PRED on 16x16 keyframe leaves") {
    const int W = 80, H = 80, target = 9;
    const std::vector<std::uint8_t> flat((std::size_t)(W / 2) * H, 128);
    // The cosine-bump luma fixture makes the target leaf's luma mode DC_PRED
    // (as in P3-8s); flat chroma has zero residual under every UV mode, so the
    // independent search picks the cheapest luma-conditioned UV symbol rate,
    // which is UV_DC_PRED for the luma DC row.
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, 64, 64, 16);
    WalkOut o = runWalk(W, H, false, &y, &flat, &flat, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * (W / 2) + 32 + cc;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != 128) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 16x16 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 96x80 4:2:2: target leaf 5 at (64,32) is a 16x16 leaf with an 8x16
    // chroma block at (32,32). Its above row y = 31, x = 32..39 comes from the
    // 16x16 leaf at (64,16) and the next eight chroma pixels x = 40..47 from
    // the 16x16 leaf at (80,16): px + 16 = 80 < 96, nTR = 8. D45 at angle 0
    // reads above[x+y+1] up to index 23, so the eight top-right pixels are
    // required.
    const int W = 96, H = 80, px = 64, py = 32;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 5);
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 15);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 15);
    REQUIRE(uvAngles.size() == 15);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 16x16 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 96x80 4:2:2: target leaf 5 at (64,32) is a 16x16 leaf with an 8x16
    // chroma block at (32,32). Its left column x = 31, y = 32..47 comes from
    // the 64x64 leaf at (0,0); the next sixteen chroma pixels below the block
    // (x = 31, y = 48..63) are the bottom-left reference (py + 16 = 48 < 80,
    // nBL = 16). Only p_angle > 180 consumes the bottom-left pixels, so the
    // target is the UV_D203_PRED predictor.
    const int W = 96, H = 80, px = 64, py = 32;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 5);
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 15);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 15);
    REQUIRE(uvAngles.size() == 15);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const int cw = W / 2, ch = H;
    std::vector<std::uint8_t> ub((std::size_t)cw * ch), vb((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            ub[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * cw + x]);
        }
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, &ub, &vb);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 8x8 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 8x8 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 keyframe 8x8 leaf chroma search selects a UV angle delta") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 8x8 leaf coded chroma residual under a non-DC UV mode uses TX_4X8") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const int cw = W / 2, ch = H;
    // Steep horizontal base gradient as in the V fixture, plus a 2x2 patch of
    // +160 around the target's top-left sample: the exact V_PRED angle-0 copy
    // stays the RD winner while the patch forces chroma coefficients through
    // the UV-derived tx type at TX_4X8 in both planes.
    std::vector<std::uint8_t> ub((std::size_t)cw * ch), vb((std::size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            ub[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * cw + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * cw + x]);
        }
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 160, &ub, &vb,
                        2, 2);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8x: flat 4:2:2 chroma keeps UV_DC_PRED on 8x8 keyframe leaves") {
    const int W = 72, H = 72, target = 17;
    const std::vector<std::uint8_t> flat((std::size_t)(W / 2) * H, 128);
    WalkOut o = runWalk(W, H, false, nullptr, &flat, &flat, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * (W / 2) + 32 + cc;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != 128) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 8x8 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 88x72 4:2:2: target leaf 21 at (64,64) is an 8x8 leaf with a 4x8 chroma
    // block at (32,64). Its above row y = 63, x = 32..35 comes from the 16x16
    // leaf at (64,48); the next four chroma pixels x = 36..39 are the
    // top-right reference (px + 8 = 72 < 88, nTR = 4). D45 at angle 0 reads
    // above[x+y+1] up to index 11, so the four top-right pixels are required.
    const int W = 88, H = 72, px = 64, py = 64;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 21);
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 24);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 24);
    REQUIRE(uvAngles.size() == 24);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 8-bit 4:2:2 8x8 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 72x72 4:2:2: target leaf 3 at (64,16) is an 8x8 leaf with a 4x8 chroma
    // block at (32,16). Its left column x = 31, y = 16..23 comes from the
    // 64x64 leaf at (0,0); the next eight chroma pixels below the block
    // (x = 31, y = 24..31) are the bottom-left reference (py + 8 = 24 < 72,
    // nBL = 8). Only p_angle > 180 consumes the bottom-left pixels, so the
    // target is the UV_D203_PRED predictor.
    const int W = 72, H = 72, px = 64, py = 16;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 3);
    const int cw = W / 2;
    const ChromaTarget422 c =
        chromaTarget422(W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, false, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            const std::size_t i = (std::size_t)(16 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8x: 4:2:2 64x64 keyframe leaf keeps UV_DC_PRED") {
    // Control: the independent search is mapped onto the 8x8 and 16x16 4:2:2
    // leaves only; a 64x64 4:2:2 leaf (two TX_32X32 chroma TUs per plane) keeps
    // its DC_PRED fallback and is not searched.
    const int W = 72, H = 72, target = 0;
    WalkOut o = runWalk(W, H, false, nullptr, nullptr, nullptr, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
}

TEST_CASE("P3-8o: 8-bit 88x72 16x16 leaf chroma search clamps top-right pixels to the frame edge") {
    // 88x72 4:2:0: leaf 4 at (64,16) is a 16x16 leaf with an 8x8 chroma block
    // at (32,8). Its above-right reference row starts at chroma (40,7): only
    // four top-right chroma pixels exist before the frame's right edge
    // (cw = 44), while the luma availability table says have_tr = 1. The
    // reference clamps n_topright_px to xr = cw - (uvX + 8) = 4
    // (reconintra.c:1739-1754, :1804-1820). The target block is the D45_PRED
    // predictor (angle 0) of the reconstructed edges, which consumes the
    // top-right pixels. Before P3-8o the 8-bit search passed 8 top-right
    // pixels to the predictor, so the extra four read zero plane padding and
    // the recon disagreed with libdav1d/libaom on 8-bit 88x72.
    const int W = 88, H = 72, px = 64, py = 16;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 4);
    const int cw = W / 2;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 24);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 24);
    REQUIRE(uvAngles.size() == 24);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(8 + rr) * cw + 32 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}


// P3-8q: independent chroma UV mode search on the 8-bit 4:4:4 keyframe 8x8
// lossy leaves (8x8 chroma block at luma coordinates, TX_8X8). The 72x72 grid
// is one 64x64 leaf plus seventeen 8x8 leaves; the target leaf 17 at (64,64)
// is coded last, its chroma above row comes from leaf 15 (64,56) and its left
// column from leaf 16 (56,64), both searched 8x8 leaves. cfl_allowed is 1 for
// an 8x8 block; P3-8u searches CFL there too, and the independent winner is
// emitted from the cfl_allowed = 1 UV mode row when it stays cheaper.
TEST_CASE("P3-8q: 8-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    // A steeper horizontal base gradient than the default srcU/srcV fixture:
    // the exact V_PRED angle-0 candidate has zero residual but its all-zero
    // TX_8X8 coefficient estimate is costlier than a one-coefficient residual
    // under an angle delta, so the 8x8 RD only prefers the exact vertical copy
    // when the alternative angle's chroma SSE is clearly larger than the
    // coefficient-bit estimate saving.
    std::vector<std::uint8_t> ub((std::size_t)W * H), vb((std::size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            ub[(std::size_t)y * W + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * W + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * W + x]);
        }
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, &ub, &vb);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    CHECK(o.reconU[(std::size_t)64 * 72 + 64] == c.u[(std::size_t)64 * 72 + 64]);
    CHECK(o.reconV[(std::size_t)64 * 72 + 64] == c.v[(std::size_t)64 * 72 + 64]);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 keyframe 8x8 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 keyframe 8x8 leaf chroma search selects a UV angle delta") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 8x8 leaf coded chroma residual under a non-DC UV mode uses TX_8X8") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    // A perturbed top-left sample forces chroma coefficients through the
    // UV-derived tx type of the chosen non-DC UV mode.
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 48);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8q: flat 4:4:4 chroma keeps UV_DC_PRED on 8x8 keyframe leaves") {
    const int W = 72, H = 72, target = 17;
    const std::vector<std::uint8_t> flat((std::size_t)W * H, 128);
    WalkOut o = runWalk(W, H, false, nullptr, &flat, &flat, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != 128) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 8x8 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 88x72 4:4:4: target leaf 21 at (64,64) is an 8x8 leaf. Its above row
    // y = 63, x = 64..79 comes from the 16x16 leaf at (64,48): the first eight
    // pixels are the top edge and the next eight are the top-right reference
    // (px + 8 = 72 < 88, nTR = 8). D45 at angle 0 reads above[x+y+1] up to
    // index 15, so the full eight top-right pixels are required.
    const int W = 88, H = 72, px = 64, py = 64;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 21);
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 24);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 24);
    REQUIRE(uvAngles.size() == 24);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8q: 8-bit 4:4:4 8x8 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 72x72 4:4:4: target leaf 3 at (64,16) is an 8x8 leaf. Its left column
    // x = 63, y = 16..31 comes from the 64x64 leaf at (0,0); the next eight
    // pixels below the block (x = 63, y = 24..31) are the bottom-left
    // reference (py + 8 = 24 < 72, nBL = 8). Only p_angle > 180 consumes the
    // bottom-left pixels, so the target is the UV_D203_PRED predictor.
    const int W = 72, H = 72, px = 64, py = 16;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 8);
    REQUIRE(target == 3);
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(uvAngles.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(16 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8o: 8-bit 72x88 16x16 leaf chroma search clamps bottom-left pixels to the frame edge") {
    // 72x88 4:2:0: leaf 15 at (32,64) is a 16x16 leaf with an 8x8 chroma block
    // at (16,32). Its below-left reference column starts at chroma (15,40):
    // only four bottom-left chroma pixels exist before the frame's bottom edge
    // (ch = 44), while the luma availability table says have_bl = 1. The
    // reference clamps n_bottomleft_px to yd = ch - (uvY + 8) = 4
    // (reconintra.c:1739-1754, :1804-1820). Only p_angle > 180 consumes the
    // bottom-left pixels (intra.cpp needBottom), so the target block is the
    // UV_D203_PRED predictor (angle 0) of the reconstructed edges. Before
    // P3-8o the 8-bit search passed 8 bottom-left pixels, so the extra four
    // read zero plane padding.
    const int W = 72, H = 88, px = 32, py = 64;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 15);
    const int cw = W / 2;
    const ChromaTarget420 c =
        chromaTarget420(W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 24);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles);
    REQUIRE(uvModes.size() == 24);
    REQUIRE(uvAngles.size() == 24);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 8; ++rr)
        for (int cc = 0; cc < 8; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * cw + 16 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

// P3-8s: 8-bit 4:4:4 keyframe 16x16 lossy leaves. The 16x16 chroma block sits
// at luma coordinates and runs the shared independent chroma search with
// DB = 16 / TX_16X16 and the luma 16x16 availability tables; P3-8u adds the
// CFL candidate on the same leaf. The target fixtures mirror P3-8q on the
// 16x16 leaf: a base walk with chroma444 = true establishes the chroma edges
// and above/left UV neighbour modes, and chromaTarget444 builds the target
// block from the independent predictor (uvMode, angle) of those edges.
TEST_CASE("P3-8s: 8-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_V_PRED for a vertical chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    // Steeper horizontal base gradient than the default srcU/srcV fixture, for
    // the same reason as the P3-8q 8x8 V fixture: the exact V_PRED angle-0
    // copy has zero residual, and its all-zero TX_16X16 coefficient estimate
    // is costlier than a small residual under an angle delta, so the RD only
    // prefers the exact copy when the alternative angle's chroma SSE is
    // clearly larger.
    std::vector<std::uint8_t> ub((std::size_t)W * H), vb((std::size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            ub[(std::size_t)y * W + x] =
                static_cast<std::uint8_t>((x * 25 + y * 7 + 29) & 0xff);
            vb[(std::size_t)y * W + x] =
                static_cast<std::uint8_t>(255 - ub[(std::size_t)y * W + x]);
        }
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 0, &ub, &vb);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_H_PRED for a horizontal chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_H_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 keyframe 16x16 leaf chroma search selects UV_PAETH_PRED for a PAETH chroma copy") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_PAETH_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_PAETH_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 keyframe 16x16 leaf chroma search selects a UV angle delta") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), -3);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_V_PRED));
    CHECK(uvAngles[target] == -3);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 16x16 leaf coded chroma residual under a non-DC UV mode uses TX_16X16") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    // A 4x4 patch of +160 around the target's top-left sample forces chroma
    // coefficients through the UV-derived tx type of the chosen non-DC UV
    // mode at TX_16X16 (a single +48 corner sample quantizes to zero at
    // qindex 100 in both planes).
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_V_PRED), 0, 160, nullptr,
                        nullptr, 4, 4);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_DC_PRED));
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8s: flat 4:4:4 chroma keeps UV_DC_PRED on 16x16 keyframe leaves") {
    const int W = 80, H = 80, target = 9;
    const std::vector<std::uint8_t> flat((std::size_t)W * H, 128);
    // The luma fixture is a cosine bump in the target leaf (cflLumaTile420),
    // which makes leaf 9's luma mode DC_PRED (measured). Flat chroma has zero
    // residual under every UV mode, so the independent UV search picks the
    // cheapest luma-conditioned UV symbol rate (product_coding_loop.c:7710-
    // 7727): for luma DC_PRED that is UV_DC_PRED (845 bits vs 2,781 for
    // UV_H_PRED angle 0 at the same zero distortion). With the default srcY
    // luma the target's luma mode is H_PRED and the reference UV CDF row
    // legitimately prefers UV_H_PRED; the next test covers that case.
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, 64, 64, 16);
    WalkOut o = runWalk(W, H, false, &y, &flat, &flat, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != 128) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: flat 4:4:4 chroma under H_PRED luma picks the luma-conditioned cheapest UV mode") {
    // P3-8s control for the reference UV rate term: the default srcY luma
    // gives leaf 9 (64,64) luma mode H_PRED, and the default uv_mode_cdf row
    // for cfl_allowed = 1 / luma H_PRED makes UV_H_PRED (about 45% prior)
    // much cheaper than UV_DC_PRED (about 16% prior). With flat chroma every
    // candidate has zero residual and zero coefficients, so the independent
    // UV search's rate term selects UV_H_PRED at angle 0 with no coded chroma
    // residual at all (measured rates: DC 1,348 bits, H angle 0 1,182 bits).
    const int W = 80, H = 80, target = 9;
    const std::vector<std::uint8_t> flat((std::size_t)W * H, 128);
    WalkOut o = runWalk(W, H, false, nullptr, &flat, &flat, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(uvAngles.size() == 10);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_H_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != 128) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 16x16 leaf chroma search uses the top-right count on a non-rightmost leaf") {
    // 96x80 4:4:4: target leaf 5 at (64,32) is a 16x16 leaf. Its above row
    // y = 31, x = 64..79 comes from the 16x16 leaf at (64,16) and the next
    // sixteen pixels x = 80..95 from the 16x16 leaf at (80,16): px + 16 = 80
    // < 96, nTR = 16. D45 at angle 0 reads above[x+y+1] up to index 31, so all
    // sixteen top-right pixels are required.
    const int W = 96, H = 80, px = 64, py = 32;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 5);
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 15);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 15);
    REQUIRE(uvAngles.size() == 15);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 16x16 leaf chroma search uses the bottom-left count on a left-column leaf") {
    // 96x80 4:4:4: target leaf 5 at (64,32) is a 16x16 leaf. Its left column
    // x = 63, y = 32..47 comes from the 64x64 leaf at (0,0); the next sixteen
    // pixels below the block (x = 63, y = 48..63) are the bottom-left
    // reference (py + 16 = 48 < 80, nBL = 16). Only p_angle > 180 consumes the
    // bottom-left pixels, so the target is the UV_D203_PRED predictor.
    const int W = 96, H = 80, px = 64, py = 32;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 5);
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_D203_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 15);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 15);
    REQUIRE(uvAngles.size() == 15);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D203_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(32 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8s: 8-bit 4:4:4 16x16 leaf chroma search clamps top-right pixels to the frame edge") {
    // 88x80 4:4:4: target leaf 17 at (64,64) is a 16x16 leaf. Its above row
    // y = 63, x = 64..79 comes from the 16x16 leaf at (64,48); the top-right
    // pixels x = 80..87 come from the 8x8 leaf at (80,56). Only eight pixels
    // exist before the frame's right edge (cw = 88), so the reference clamps
    // n_topright_px to cw - (uvX + 16) = 8 (reconintra.c:1739-1754). D45 at
    // angle 0 consumes the top-right pixels; the target is the clamped
    // UV_D45_PRED predictor.
    const int W = 88, H = 80, px = 64, py = 64;
    int lumaB = 0;
    const int target = leafIndexAt420(W, H, px, py, &lumaB);
    REQUIRE(lumaB == 16);
    REQUIRE(target == 17);
    const ChromaTarget444 c =
        chromaTarget444(W, H, px, py, static_cast<int>(intra::UV_D45_PRED), 0);
    WalkOut o = runWalk(W, H, false, nullptr, &c.u, &c.v, true);
    REQUIRE(o.tileSize > 0);
    REQUIRE(o.leafCount == 20);
    std::vector<int> uvModes, uvAngles;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true, nullptr,
             nullptr, true);
    REQUIRE(uvModes.size() == 20);
    REQUIRE(uvAngles.size() == 20);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_D45_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            const std::size_t i = (std::size_t)(64 + rr) * W + 64 + cc;
            diff += (o.reconU[i] != c.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != c.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

// P3-8u: CFL chroma search on the 8-bit 4:4:4 keyframe 16x16 and 8x8 lossy
// leaves (cfl_allowed = 1: luma bwidth/bheight <= 32). The reference CFL
// path hardcodes 4:2:0 subsampling; the mapped 4:4:4 geometry takes the AC
// component at full luma resolution (luma << 3 then the block average) and
// uses the leaf's transform size (TX_16X16 / TX_8X8). The target chroma is
// the exact CFL prediction of the target leaf's own luma reconstruction over
// a flat-128 chroma base (DC predictor 128), so CFL is the zero-residual
// candidate. The read-back consumes the UV mode symbol followed by
// readCflAlphas whenever UV_CFL_PRED is decoded.
TEST_CASE("P3-8u: 8-bit 4:4:4 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const CflTarget444 t = cflTarget444(W, H, px, py, 4, -3, &y, 0, 1, 1, 16);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(cflSigns.size() == 10);
    REQUIRE(cflIdx.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 6);
    CHECK(cflIdx[target] == 0x32);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    // The CFL reconstruction reproduces the exact prediction target.
    int diff = 0;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            const std::size_t i = (std::size_t)(64 + r) * W + 64 + c;
            diff += (o.reconU[i] != t.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != t.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8u: 16x16 4:4:4 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // U stays flat 128 (alpha 0); V carries alpha +4 (magnitude 3): joint
    // sign 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget444 t = cflTarget444(W, H, px, py, 0, 4, &y, 0, 1, 1, 16);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(cflSigns.size() == 10);
    REQUIRE(cflIdx.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 1);
    CHECK(cflIdx[target] == 0x03);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            const std::size_t i = (std::size_t)(64 + r) * W + 64 + c;
            diff += (o.reconU[i] != 128) ? 1 : 0;
            diff += (o.reconV[i] != t.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8u: 8-bit 4:4:4 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget444 t = cflTarget444(W, H, px, py, 3, 2, &y, 0, 1, 1, 8);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 7);
    CHECK(cflIdx[target] == 0x21);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    int diff = 0;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            const std::size_t i = (std::size_t)(64 + r) * W + 64 + c;
            diff += (o.reconU[i] != t.u[i]) ? 1 : 0;
            diff += (o.reconV[i] != t.v[i]) ? 1 : 0;
        }
    CHECK(diff == 0);
}

TEST_CASE("P3-8u: 8-bit 4:4:4 16x16 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // A +40 patch on the top-left 8x8 of the 16x16 chroma block keeps the CFL
    // winner but forces coded residual in both chroma planes. The exact alpha
    // magnitudes depend on the R-D tradeoff the patch introduces, so this case
    // asserts the CFL winner and coded eobs while the exact-target cases above
    // pin the selected signs/index. The CFL tx type is DCT_DCT
    // (product_coding_loop.c:3750) and the chroma coefficient direction is
    // uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget444 t = cflTarget444(W, H, px, py, 4, -3, &y, 40, 8, 8, 16);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 10);
    CAPTURE(uvModes[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] >= 0);
    CHECK(cflIdx[target] >= 0);
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8u: flat 4:4:4 chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 80, H = 80, px = 64, py = 64, target = 9;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const std::vector<std::uint8_t> flat((std::size_t)W * H, 128);
    WalkOut o = runWalk(W, H, false, &y, &flat, &flat, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 10);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 10);
    REQUIRE(cflSigns.size() == 10);
    REQUIRE(cflIdx.size() == 10);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8u: 4:4:4 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 64);
    const CflTarget444 t = cflTarget444(W, H, px, py, 4, -3, &y, 0, 1, 1, 64);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx, true);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(cflSigns.size() == 4);
    REQUIRE(cflIdx.size() == 4);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
}

// P3-8y: CFL chroma search on the 8-bit 4:2:2 keyframe 16x16 and 8x8 lossy
// leaves (cfl_allowed = 1; cfl_level 1 -> itr_th = 2 for allintra ENC_MR;
// reference product_coding_loop.c:3500-3631, :3850-3958). The target chroma
// is the exact CFL prediction built from the target leaf's own luma
// reconstruction over a flat-128 chroma base (DC predictor 128), using the
// mapped 4:2:2 AC input: horizontal luma pair average at Q3 followed by the
// block average subtraction. The read-back consumes the UV mode symbol
// followed by readCflAlphas whenever UV_CFL_PRED is decoded.
TEST_CASE("P3-8y: 8-bit 4:2:2 keyframe 16x16 leaf chroma search selects CFL with searched alphas") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const CflTarget422 t = cflTarget422(W, H, px, py, 4, -3, &y);
    REQUIRE(t.signs == 6);   // U POS, V NEG
    REQUIRE(t.idx == 0x32);  // U alpha +4 -> magnitude 3; V alpha -3 -> magnitude 2
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 6);
    CHECK(cflIdx[target] == 0x32);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    // The CFL reconstruction reproduces the exact prediction target on the
    // 8x16 chroma block at (56, 80) of the 64x96 chroma plane.
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 8; ++c) {
            const std::size_t i = (std::size_t)(80 + r) * 64 + 56 + c;
            CAPTURE(r);
            CAPTURE(c);
            CHECK(o.reconU[i] == t.u[i]);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8y: 16x16 4:2:2 leaf CFL with a zero-sign U plane omits the U magnitude symbol") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // U stays flat 128 (alpha 0); V carries alpha +4 (magnitude 3): joint
    // sign 1 = U zero / V positive, index 0x03 (U nibble unused).
    const CflTarget422 t = cflTarget422(W, H, px, py, 0, 4, &y);
    REQUIRE(t.signs == 1);
    REQUIRE(t.idx == 0x03);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 1);
    CHECK(cflIdx[target] == 0x03);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 8; ++c) {
            const std::size_t i = (std::size_t)(80 + r) * 64 + 56 + c;
            CHECK(o.reconU[i] == 128);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8y: 8-bit 4:2:2 keyframe 8x8 leaf chroma search selects CFL with searched alphas") {
    const int W = 72, H = 72, px = 64, py = 64, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 8);
    // Both alphas positive: U +3 (magnitude 2), V +2 (magnitude 1), joint
    // sign 7 = U pos / V pos, index 0x21.
    const CflTarget422 t = cflTarget422(W, H, px, py, 3, 2, &y);
    REQUIRE(t.signs == 7);
    REQUIRE(t.idx == 0x21);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(uvAngles[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == 7);
    CHECK(cflIdx[target] == 0x21);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
    // 4x8 chroma block at (32, 64) of the 36x72 chroma plane.
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 4; ++c) {
            const std::size_t i = (std::size_t)(64 + r) * 36 + 32 + c;
            CAPTURE(r);
            CAPTURE(c);
            CHECK(o.reconU[i] == t.u[i]);
            CHECK(o.reconV[i] == t.v[i]);
        }
}

TEST_CASE("P3-8y: 16x16 4:2:2 leaf coded residual under CFL uses DCT_DCT chroma transforms") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    // A +40 patch on the top-left 4x4 of the 8x16 chroma block keeps the CFL
    // winner but forces coded residual in both chroma planes at TX_8X16. The
    // exact alpha magnitudes depend on the R-D tradeoff the patch introduces,
    // so this case asserts the CFL winner and coded eobs while the exact-target
    // cases pin the selected signs/index. The CFL tx type is DCT_DCT
    // (product_coding_loop.c:3750) and the chroma coefficient direction is
    // uv2y(UV_CFL_PRED) = DC_PRED.
    const CflTarget422 t = cflTarget422(W, H, px, py, 4, -3, &y, 40, 4, 4);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 18);
    CAPTURE(uvModes[target]);
    CAPTURE(cflSigns[target]);
    CAPTURE(cflIdx[target]);
    CAPTURE(o.eobsU[target]);
    CAPTURE(o.eobsV[target]);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] >= 0);
    CHECK(cflIdx[target] >= 0);
    CHECK(o.eobsU[target] > 0);
    CHECK(o.eobsV[target] > 0);
}

TEST_CASE("P3-8y: flat 4:2:2 chroma with luma AC keeps the independent UV_DC_PRED winner") {
    const int W = 128, H = 96, px = 112, py = 80, target = 17;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 16);
    const int cw = W / 2, ch = H;
    std::vector<std::uint8_t> flat((std::size_t)cw * ch, 128);
    WalkOut o = runWalk(W, H, false, &y, &flat, &flat, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 18);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, false,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 18);
    REQUIRE(cflSigns.size() == 18);
    REQUIRE(cflIdx.size() == 18);
    CHECK(uvModes[target] == static_cast<int>(entropy::UV_DC_PRED));
    CHECK(uvAngles[target] == 0);
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
    CHECK(o.eobsU[target] == 0);
    CHECK(o.eobsV[target] == 0);
}

TEST_CASE("P3-8y: 4:2:2 64x64 leaf never selects CFL even for a CFL-like chroma target") {
    const int W = 128, H = 128, px = 64, py = 64, target = 3;
    const std::vector<std::uint8_t> y = cflLumaTile420(W, H, px, py, 64);
    const CflTarget422 t = cflTarget422(W, H, px, py, 4, -3, &y);
    WalkOut o = runWalk(W, H, false, &y, &t.u, &t.v, false, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> uvModes, uvAngles, cflSigns, cflIdx;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, &uvModes, &uvAngles, true,
             &cflSigns, &cflIdx, false, true);
    REQUIRE(uvModes.size() == 4);
    REQUIRE(cflSigns.size() == 4);
    REQUIRE(cflIdx.size() == 4);
    CHECK(uvModes[target] != static_cast<int>(entropy::UV_CFL_PRED));
    CHECK(cflSigns[target] == -1);
    CHECK(cflIdx[target] == -1);
}

// P3-9a: keyframe TX_MODE_SELECT depth-0 emission. With the frame header in
// TX_MODE_SELECT every lossy 64x64 / 16x16 leaf codes a luma tx_size depth
// symbol (depth 0 = TX_64X64 / TX_16X16, the whole-block transform the
// TX_MODE_LARGEST walk already used) after its mode info and before its luma
// coefficients, and updates the per-mi transform context. The recon, coeffs
// and eobs are unchanged from the TX_MODE_LARGEST walk; only the tile syntax
// and the adapted CDF state change. The read-back uses the l7 tx_size reader
// with its own transform-context arrays, so the symbol order, context and CDF
// adaptation are checked end to end.
TEST_CASE("P3-9a: keyframe grid TX_MODE_SELECT emits depth-0 tx_size symbols (176x144 4:2:0)") {
    const int W = 176, H = 144;
    WalkOut base = runWalk(W, H, false);
    WalkOut sel = runWalk(W, H, false, nullptr, nullptr, nullptr, false, false, true);
    CHECK(base.tileSize > 0);
    CHECK(base.leafCount == 17);
    CHECK(sel.tileSize > 0);
    CHECK(sel.leafCount == 17);
    // The extra tx_size symbols change the tile bytes and length.
    CHECK(sel.tileSize != base.tileSize);
    CHECK(sel.tile != base.tile);
    // Depth 0 selects the same whole-block transforms: the decisions are
    // byte-identical in the recon and coefficient planes.
    CHECK(sel.reconY == base.reconY);
    CHECK(sel.reconU == base.reconU);
    CHECK(sel.reconV == base.reconV);
    CHECK(sel.eobsY == base.eobsY);
    CHECK(sel.eobsU == base.eobsU);
    CHECK(sel.eobsV == base.eobsV);
    CHECK(sel.coeffsY == base.coeffsY);
    CHECK(sel.coeffsU == base.coeffsU);
    CHECK(sel.coeffsV == base.coeffsV);
    std::vector<int> txDepths;
    readBack(sel, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, true,
             nullptr, nullptr, false, false, true, &txDepths);
    REQUIRE(txDepths.size() == 17);
    for (int d : txDepths) CHECK(d == 0);
    // The legacy TX_MODE_LARGEST walk still reads back with the old tree.
    readBack(base, false);
}

TEST_CASE("P3-9a: keyframe grid TX_MODE_SELECT depth-0 on mono, 4:4:4 and 4:2:2 grids") {
    struct TxSelCase {
        bool mono;
        bool c444;
        bool c422;
    };
    const TxSelCase cases[3] = {{true, false, false}, {false, true, false}, {false, false, true}};
    for (int i = 0; i < 3; ++i) {
        const bool mono = cases[i].mono, c444 = cases[i].c444, c422 = cases[i].c422;
        CAPTURE(mono);
        CAPTURE(c444);
        CAPTURE(c422);
        WalkOut base = runWalk(128, 64, mono, nullptr, nullptr, nullptr, c444, c422);
        WalkOut sel = runWalk(128, 64, mono, nullptr, nullptr, nullptr, c444, c422, true);
        CHECK(sel.tileSize > 0);
        CHECK(sel.leafCount == 2);
        // The extra symbols change the tile bytes; byte rounding can keep the
        // total tile length equal, so compare content rather than length.
        CHECK(sel.tile != base.tile);
        CHECK(sel.reconY == base.reconY);
        if (!mono) {
            CHECK(sel.reconU == base.reconU);
            CHECK(sel.reconV == base.reconV);
        }
        std::vector<int> txDepths;
        readBack(sel, mono, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, true,
                 nullptr, nullptr, c444, c422, true, &txDepths);
        REQUIRE(txDepths.size() == 2);
        CHECK(txDepths[0] == 0);
        CHECK(txDepths[1] == 0);
        readBack(base, mono, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, true,
                 nullptr, nullptr, c444, c422);
    }
}

namespace {

// P3-9b fixture: cell x cell flat luma blocks alternating between a and b.
std::vector<std::uint8_t> blockCheckerY(int W, int H, int cell, std::uint8_t a = 36,
                                        std::uint8_t b = 220) {
    std::vector<std::uint8_t> y((std::size_t)W * H);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) {
            const int bx = c / cell, by = r / cell;
            y[(std::size_t)r * W + c] = ((bx + by) & 1) ? b : a;
        }
    return y;
}

std::vector<std::uint8_t> flatPlane(int n, std::uint8_t v) {
    return std::vector<std::uint8_t>((std::size_t)n, v);
}

}  // namespace

// P3-9b: 64x64 leaf luma transform-depth search. Depth 0 is the whole-block
// TX_64X64 DCT_DCT; depth 1 splits the luma into 4 raster-order TX_32X32
// DCT_DCT TUs; depth 2 splits into 16 TX_16X16 TUs with the P3-7a intra TXT
// search (DTT4_IDTX) per TU. Per-TU intra prediction uses the reconstructed
// samples of earlier TUs, and each depth pays the tx_size symbol estimate
// (me.txSizeFacBits[3][ctx][depth]) in its RD cost. The reference's
// prev_depth_coeff_exit_th = 1 skips deeper depths when the best depth so far
// has no coefficients, and get_start_end_tx_depth keeps partial edge blocks
// at depth 0.
TEST_CASE("P3-9b: keyframe 64x64 leaf TX-depth search selects depth 1 for a 32x32 block checker") {
    const int W = 128, H = 128;
    const std::vector<std::uint8_t> y = blockCheckerY(W, H, 32);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    CHECK(o.tile != base.tile);
    CHECK(o.reconY != base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 4);
    CAPTURE(depths);
    int n0 = 0, n1 = 0, n2 = 0;
    for (int d : depths) {
        CHECK((d >= 0 && d <= 2));
        n0 += (d == 0);
        n1 += (d == 1);
        n2 += (d == 2);
    }
    CHECK(n1 > 0);
    CHECK(n2 == 0);
    CHECK(n0 == 0);
    CHECK(n1 == 4);
    // The depth-0-only walk (P3-9a emission) reads back with the legacy tree.
    readBack(base, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true);
}

TEST_CASE("P3-9b: keyframe 64x64 leaf TX-depth search selects depth 2 for a 16x16 block checker") {
    const int W = 128, H = 128;
    const std::vector<std::uint8_t> y = blockCheckerY(W, H, 16);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 4);
    CAPTURE(depths);
    int n2 = 0;
    for (int d : depths) {
        CHECK((d >= 0 && d <= 2));
        n2 += (d == 2);
    }
    CHECK(n2 > 0);
    CHECK(n2 == 4);
}

TEST_CASE("P3-9b: keyframe 64x64 leaf TX-depth search keeps depth 0 on a flat leaf and skips deeper depths") {
    const int W = 128, H = 64;
    const std::vector<std::uint8_t> y = flatPlane(W * H, 128);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize == base.tileSize);
    CHECK(o.tile == base.tile);
    CHECK(o.reconY == base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths, false);
    REQUIRE(depths.size() == 2);
    CHECK(depths[0] == 0);
    CHECK(depths[1] == 0);
    for (std::uint16_t e : o.tuEobsY) CHECK(e == 0);
}

TEST_CASE("P3-9b: partial edge 64x64 leaves keep depth 0 (get_start_end_tx_depth end=0)") {
    // 176x168: 3x3 SBs. Leaves 0,1,3,4 are full 64x64 blocks; leaves
    // 2,5,6,7,8 are partial edge blocks (48 or 40 visible pixels), so the
    // reference restricts them to tx_depth 0 even when depth search is on.
    const int W = 176, H = 168;
    WalkOut o = runWalk(W, H, false, nullptr, nullptr, nullptr, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 9);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, true,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 9);
    CAPTURE(depths);
    for (int i : {2, 5, 6, 7, 8}) CHECK(depths[(std::size_t)i] == 0);
    for (int i : {0, 1, 3, 4}) CHECK((depths[(std::size_t)i] >= 0 && depths[(std::size_t)i] <= 2));
}

TEST_CASE("P3-9b: keyframe 64x64 leaf TX-depth search on mono, 4:4:4 and 4:2:2 grids") {
    struct TxDepthCase {
        bool mono;
        bool c444;
        bool c422;
    };
    const TxDepthCase cases[3] = {{true, false, false}, {false, true, false}, {false, false, true}};
    for (int i = 0; i < 3; ++i) {
        const bool mono = cases[i].mono, c444 = cases[i].c444, c422 = cases[i].c422;
        CAPTURE(mono);
        CAPTURE(c444);
        CAPTURE(c422);
        const int W = 128, H = 64;
        const std::vector<std::uint8_t> y = blockCheckerY(W, H, 16);
        const int cw = c444 ? W : W / 2;
        const int ch = (c444 || c422) ? H : H / 2;
        const std::vector<std::uint8_t> u = flatPlane(cw * ch, 128);
        WalkOut o = runWalk(W, H, mono, &y, &u, &u, c444, c422, true, true);
        CHECK(o.tileSize > 0);
        CHECK(o.leafCount == 2);
        std::vector<int> depths;
        readBack(o, mono, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
                 nullptr, nullptr, c444, c422, true, &depths);
        REQUIRE(depths.size() == 2);
        CAPTURE(depths);
        CHECK(depths[0] == 2);
        CHECK(depths[1] == 2);
    }
}

// P3-9c: 16x16 and 8x8 keyframe leaf luma transform-depth search. A 16x16 leaf
// codes depth 0 (one TX_16X16), depth 1 (four raster-order TX_8X8 TUs with the
// P3-7a intra TXT search) or depth 2 (sixteen TX_4X4 TUs with intra TXT); an
// 8x8 leaf codes depth 0 (one TX_8X8) or depth 1 (four TX_4X4 TUs). Every
// 16x16/8x8 leaf is fully inside the frame and tile by the keyframe geometry
// rule, so the search runs on all of them; partial edge blocks exist only at
// 64x64 and stay at depth 0 (P3-9b).
TEST_CASE("P3-9c: 16x16 leaf TX-depth search selects depth 1 for an 8x8 block checker") {
    const int W = 32, H = 32;
    const std::vector<std::uint8_t> y = blockCheckerY(W, H, 8);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    CHECK(o.tile != base.tile);
    CHECK(o.reconY != base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 4);
    CAPTURE(depths);
    for (int d : depths) CHECK(d == 1);
    readBack(base, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true);
}

TEST_CASE("P3-9c: 16x16 leaf TX-depth search selects depth 2 for a 4x4 block checker") {
    const int W = 32, H = 32;
    const std::vector<std::uint8_t> y = blockCheckerY(W, H, 4);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 4);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 4);
    CAPTURE(depths);
    for (int d : depths) CHECK(d == 2);
}

TEST_CASE("P3-9c: 16x16 leaf TX-depth search keeps depth 0 on a flat grid and skips deeper depths") {
    const int W = 32, H = 32;
    const std::vector<std::uint8_t> y = flatPlane(W * H, 128);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize == base.tileSize);
    CHECK(o.tile == base.tile);
    CHECK(o.reconY == base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths, false);
    REQUIRE(depths.size() == 4);
    for (int d : depths) CHECK(d == 0);
    for (std::uint16_t e : o.tuEobsY) CHECK(e == 0);
}

TEST_CASE("P3-9c: 8x8 leaf TX-depth search selects depth 1 for a 4x4 block checker") {
    const int W = 24, H = 8;
    const std::vector<std::uint8_t> y = blockCheckerY(W, H, 4);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tileSize > 0);
    CHECK(o.leafCount == 3);
    CHECK(o.tile != base.tile);
    CHECK(o.reconY != base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths);
    REQUIRE(depths.size() == 3);
    CAPTURE(depths);
    for (int d : depths) CHECK(d == 1);
    readBack(base, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true);
}

TEST_CASE("P3-9c: 8x8 leaf TX-depth search keeps depth 0 on a flat grid") {
    const int W = 24, H = 8;
    const std::vector<std::uint8_t> y = flatPlane(W * H, 128);
    const std::vector<std::uint8_t> u = flatPlane((W / 2) * (H / 2), 128);
    WalkOut base = runWalk(W, H, false, &y, &u, &u, false, false, true, false);
    WalkOut o = runWalk(W, H, false, &y, &u, &u, false, false, true, true);
    CHECK(o.tile == base.tile);
    CHECK(o.reconY == base.reconY);
    std::vector<int> depths;
    readBack(o, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, false,
             nullptr, nullptr, false, false, true, &depths, false);
    REQUIRE(depths.size() == 3);
    for (int d : depths) CHECK(d == 0);
}
