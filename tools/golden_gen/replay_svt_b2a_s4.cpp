// Test-only B2a replay and gate comparison for the compiled-vendor S=4 luma walk.
// Standalone executable, deliberately not registered with CTest.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <pipeline.h>
#include <intra.h>
#include <entropy.h>
#include <transform.h>
#include <rate_est.h>

#include "svt_tx_quant_patterns.h"

using namespace svt_txq;

namespace {

struct Leaf {
    int bidx = 0, bx = 0, by = 0;
    int topCtx = 0, leftCtx = 0, aboveMode = 0, leftMode = 0;
    int nTop = 0, nTr = 0, nLeft = 0, nBl = 0;
    int mode = 0, delta = 0, txType = 0;
    std::uint32_t rate = 0;
    std::uint64_t dist = 0, cost = 0;
    std::uint32_t eob = 0, cdfHash = 0, naHash = 0;
};

struct VendorData {
    std::vector<Leaf> leaf;
    std::vector<std::vector<std::int32_t>> qcoeff;
    std::vector<std::vector<int>> reconBlk;
    std::vector<int> reconY;
    std::size_t bitstreamLen = 0;
    std::uint32_t bitstreamHash = 0, finalCdfHash = 0, finalNaHash = 0;
};

struct Result {
    std::size_t assertions = 0;
    std::size_t passed = 0;
    std::size_t failed = 0;
    std::size_t gateAssertions = 0;
    std::size_t gateFailed = 0;
    bool printed = false;
    void check(bool ok, const std::string& msg) {
        ++assertions;
        if (ok) {
            ++passed;
        } else {
            ++failed;
            if (!printed || failed <= 20) {
                std::printf("MISMATCH %s\n", msg.c_str());
            }
            printed = true;
        }
    }
    void checkGate(bool ok, const std::string& msg) {
        ++gateAssertions;
        check(ok, msg);
        if (!ok) ++gateFailed;
    }
};

bool readVendor(const std::string& path, VendorData& v) {
    std::ifstream f(path);
    if (!f.good()) return false;
    v.leaf.assign(64, Leaf{});
    v.qcoeff.assign(64, std::vector<std::int32_t>(64, 0));
    v.reconBlk.assign(64, std::vector<int>(64, 0));
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string cat;
        ss >> cat;
        if (cat == "svt_b2a_s4_vendor_v1") continue;
        if (cat == "leaf") {
            int b = 0, bx = 0, by = 0;
            int topCtx = 0, leftCtx = 0, aboveMode = 0, leftMode = 0;
            int nTop = 0, nTr = 0, nLeft = 0, nBl = 0;
            int mode = 0, delta = 0, txType = 0;
            std::uint32_t rate = 0, eob = 0, cdfHash = 0, naHash = 0;
            std::uint64_t dist = 0, cost = 0;
            ss >> b >> bx >> by >> topCtx >> leftCtx >> aboveMode >> leftMode >> nTop >> nTr >>
                nLeft >> nBl >> mode >> delta >> txType >> rate >> dist >> cost >> eob >> cdfHash >>
                naHash;
            Leaf& l = v.leaf[b];
            l.bidx = b; l.bx = bx; l.by = by;
            l.topCtx = topCtx; l.leftCtx = leftCtx;
            l.aboveMode = aboveMode; l.leftMode = leftMode;
            l.nTop = nTop; l.nTr = nTr; l.nLeft = nLeft; l.nBl = nBl;
            l.mode = mode; l.delta = delta; l.txType = txType;
            l.rate = rate;
            l.dist = dist;
            l.cost = cost;
            l.eob = eob;
            l.cdfHash = cdfHash;
            l.naHash = naHash;
        } else if (cat == "qcoeff") {
            int b = 0;
            ss >> b;
            for (int i = 0; i < 64; ++i) ss >> v.qcoeff[b][i];
        } else if (cat == "recon") {
            int b = 0;
            ss >> b;
            for (int i = 0; i < 64; ++i) ss >> v.reconBlk[b][i];
        } else if (cat == "recon_y") {
            v.reconY.resize(4096);
            for (int i = 0; i < 4096; ++i) ss >> v.reconY[i];
        } else if (cat == "final") {
            std::size_t len = 0;
            ss >> len >> v.bitstreamHash >> v.finalCdfHash >> v.finalNaHash;
            v.bitstreamLen = len;
        }
    }
    return v.reconY.size() == 4096 && v.leaf.size() == 64;
}

bool readGate(const std::string& path, std::vector<int>& modes, std::vector<int>& eobs,
               std::vector<int>& coeffs, std::vector<int>& reconY) {
    std::ifstream f(path);
    if (!f.good()) return false;
    std::string line;
    while (std::getline(f, line)) {
        auto grab = [&](const char* key, std::vector<int>& out) {
            const std::string p = std::string(key) + " ";
            if (line.rfind(p, 0) == 0) {
                std::istringstream ss(line.substr(p.size()));
                int x;
                while (ss >> x) out.push_back(x);
            }
        };
        grab("ecs44_modes", modes);
        grab("ecs44_eobs", eobs);
        grab("ecs44_coeffs", coeffs);
        grab("ecs44_recon_y", reconY);
    }
    return modes.size() == 192 && eobs.size() == 192 && coeffs.size() == 6144 &&
        reconY.size() == 4096;
}

std::uint32_t hashBytesUpdate(std::uint32_t h, const void* data, std::size_t n) {
    const std::uint8_t* p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

std::uint32_t hashPortCdfs(const entropy::EcFrameContext& fc) {
    std::uint32_t h = 2166136261u;
    h = hashBytesUpdate(h, fc.kf_y_cdf, sizeof(fc.kf_y_cdf));
    h = hashBytesUpdate(h, fc.angle_delta_cdf, sizeof(fc.angle_delta_cdf));
    h = hashBytesUpdate(h, fc.filter_intra_cdfs, sizeof(fc.filter_intra_cdfs));
    h = hashBytesUpdate(h, fc.partition_cdf, sizeof(fc.partition_cdf));
    h = hashBytesUpdate(h, fc.skip_cdfs, sizeof(fc.skip_cdfs));
    h = hashBytesUpdate(h, fc.txb_skip_cdf, sizeof(fc.txb_skip_cdf));
    h = hashBytesUpdate(h, fc.dc_sign_cdf, sizeof(fc.dc_sign_cdf));
    h = hashBytesUpdate(h, fc.coeff_base_eob_cdf, sizeof(fc.coeff_base_eob_cdf));
    h = hashBytesUpdate(h, fc.coeff_base_cdf, sizeof(fc.coeff_base_cdf));
    h = hashBytesUpdate(h, fc.coeff_br_cdf, sizeof(fc.coeff_br_cdf));
    h = hashBytesUpdate(h, fc.eob_extra_cdf, sizeof(fc.eob_extra_cdf));
    h = hashBytesUpdate(h, fc.eob_flag_cdf16, sizeof(fc.eob_flag_cdf16));
    h = hashBytesUpdate(h, fc.eob_flag_cdf32, sizeof(fc.eob_flag_cdf32));
    h = hashBytesUpdate(h, fc.eob_flag_cdf64, sizeof(fc.eob_flag_cdf64));
    h = hashBytesUpdate(h, fc.eob_flag_cdf128, sizeof(fc.eob_flag_cdf128));
    h = hashBytesUpdate(h, fc.eob_flag_cdf256, sizeof(fc.eob_flag_cdf256));
    h = hashBytesUpdate(h, fc.eob_flag_cdf512, sizeof(fc.eob_flag_cdf512));
    h = hashBytesUpdate(h, fc.eob_flag_cdf1024, sizeof(fc.eob_flag_cdf1024));
    h = hashBytesUpdate(h, fc.intra_ext_tx_cdf, sizeof(fc.intra_ext_tx_cdf));
    return h;
}

std::uint32_t hashPortNa(const entropy::DcSignLevelCoeffNa& na, const std::uint8_t* partAbove,
                          const std::uint8_t* partLeft16) {
    std::uint32_t h = 2166136261u;
    h = hashBytesUpdate(h, na.above, sizeof(na.above));
    h = hashBytesUpdate(h, na.left, sizeof(na.left));
    h = hashBytesUpdate(h, partAbove, 64);
    std::uint8_t left64[64];
    std::memset(left64, (int)INVALID_NEIGHBOR_DATA, sizeof(left64));
    std::memcpy(left64, partLeft16, 16);
    h = hashBytesUpdate(h, left64, sizeof(left64));
    return h;
}

void zorder(int size, int x0, int y0, int grid, int* out, int* n) {
    if (size == 1) {
        out[(*n)++] = y0 * grid + x0;
        return;
    }
    const int h = size / 2;
    zorder(h, x0, y0, grid, out, n);
    zorder(h, x0 + h, y0, grid, out, n);
    zorder(h, x0, y0 + h, grid, out, n);
    zorder(h, x0 + h, y0 + h, grid, out, n);
}

}  // namespace

int main() {
    VendorData vd;
    if (!readVendor(std::string(REPO_ROOT) + "/tools/golden_gen/svt_b2a_s4_vendor.txt", vd)) {
        std::printf("cannot read svt_b2a_s4_vendor.txt\n");
        return 2;
    }
    std::vector<int> gateModes, gateEobs, gateCoeffs, gateReconY;
    if (!readGate(std::string(REPO_ROOT) + "/tools/golden_gen/expected_primitives.txt", gateModes,
                  gateEobs, gateCoeffs, gateReconY)) {
        std::printf("cannot read expected_primitives.txt\n");
        return 2;
    }

    Result res;

    // Part A: vendor rows vs committed CS4 S=4 gate state.
    for (int b = 0; b < 64; ++b) {
        const Leaf& l = vd.leaf[b];
        const std::string pre = "gate leaf=" + std::to_string(b);
        res.checkGate(l.mode == gateModes[3 * b],
                       pre + " mode vendor=" + std::to_string(l.mode) +
                           " gate=" + std::to_string(gateModes[3 * b]));
        res.checkGate((int)l.eob == gateEobs[3 * b],
                       pre + " eob vendor=" + std::to_string(l.eob) +
                           " gate=" + std::to_string(gateEobs[3 * b]));
        for (int i = 0; i < 64; ++i) {
            if (vd.qcoeff[b][i] != gateCoeffs[b * 96 + i]) {
                res.checkGate(false, pre + " qcoeff[" + std::to_string(i) + "] vendor=" +
                                         std::to_string(vd.qcoeff[b][i]) +
                                         " gate=" + std::to_string(gateCoeffs[b * 96 + i]));
            } else {
                ++res.gateAssertions;
                ++res.assertions;
                ++res.passed;
            }
        }
        const int by = b / 8, bx = b % 8;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const int g = gateReconY[(by * 8 + y) * 64 + bx * 8 + x];
                const int v = vd.reconBlk[b][y * 8 + x];
                res.checkGate(v == g, pre + " recon[" + std::to_string(y * 8 + x) +
                                           "] vendor=" + std::to_string(v) +
                                           " gate=" + std::to_string(g));
            }
        }
    }
    for (int i = 0; i < 4096; ++i) {
        res.checkGate(vd.reconY[i] == gateReconY[i],
                       "gate recon_y[" + std::to_string(i) + "] vendor=" +
                           std::to_string(vd.reconY[i]) + " gate=" +
                           std::to_string(gateReconY[i]));
    }

    // Part B: independent production-port luma-only S=4 walk.
    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);
    uint8_t portReconY[64 * 64];
    std::memset(portReconY, 0, sizeof(portReconY));
    int portModes[64];
    std::memset(portModes, 0, sizeof(portModes));
    pipeline::RdliteFrameCtx rctx;
    pipeline::initRdliteFrameCtx(&rctx, 100);
    transforms::QuantTables qt;
    transforms::buildQuantTables(100, qt);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);

    static unsigned char bitbuf[32768];
    std::memset(bitbuf, 0, sizeof(bitbuf));
    entropy::AomWriter w{};
    w.ec.buf = bitbuf;
    entropy::EcFrameContext fc;
    std::memset(&fc, 0, sizeof(fc));
    entropy::initDefaultEcFrameContext(&fc, 100);
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    entropy::DcSignLevelCoeffNa naY;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::uint8_t pAbove[64], pLeft[16];
    std::memset(pAbove, (int)INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeft));

    const int grid = 8;
    int zord[64], zn = 0;
    zorder(grid, 0, 0, grid, zord, &zn);
    int zpos[64];
    for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;

    entropy::writePartition(&w, &fc, entropy::BLOCK_64X64, 1, 1, pAbove[0], pLeft[0],
                             entropy::PARTITION_SPLIT);

    for (int zi = 0; zi < zn; ++zi) {
        const int b = zord[zi];
        const int by = b / grid, bx = b % grid;
        const int px = bx * 8, py = by * 8;
        const int miRow = py / 4, miCol = px / 4;
        const bool hasTop = by > 0, hasLeft = bx > 0;
        const int nTop = hasTop ? 8 : 0;
        const int nTr = (hasTop && bx + 1 < grid) ? 8 : 0;
        const int nLeft = hasLeft ? 8 : 0;
        const int blIdx = (by + 1) * grid + (bx - 1);
        const int nBl = (hasLeft && by + 1 < grid && zpos[blIdx] < zpos[b]) ? 8 : 0;

        std::uint8_t above[128] = {0}, left[128] = {0};
        if (hasTop)
            for (int i = 0; i < 8 + nTr; ++i) above[i] = portReconY[(py - 1) * 64 + px + i];
        if (hasLeft)
            for (int i = 0; i < 8 + nBl; ++i) left[i] = portReconY[(py + i) * 64 + px - 1];
        const std::uint8_t aboveLeft =
            (hasTop && hasLeft) ? portReconY[(py - 1) * 64 + px - 1] : 0;
        const int aboveMode = hasTop ? portModes[(by - 1) * grid + bx] : intra::DC_PRED;
        const int leftMode = hasLeft ? portModes[by * grid + bx - 1] : intra::DC_PRED;
        intra::NeighborContext nctx;
        nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
        nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
        std::uint8_t srcBlk[64];
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) srcBlk[y * 8 + x] = srcY[(py + y) * 64 + px + x];

        const pipeline::ModeDecision d = pipeline::decideBlockMode8x8(
            srcBlk, above, nTop, nTr, left, nLeft, nBl, aboveLeft, nctx, rctx);
        portModes[b] = static_cast<int>(d.mode);

        std::uint8_t pred[64];
        std::memset(pred, 0, sizeof(pred));
        intra::buildIntraPredictors(pred, 8, d.mode, d.angleDelta, 8, 8, aboveLeft, above, nTop, nTr,
                                     left, nLeft, nBl, nctx);
        std::int16_t residual[64];
        for (int i = 0; i < 64; ++i)
            residual[i] = static_cast<std::int16_t>(static_cast<int>(srcBlk[i]) - static_cast<int>(pred[i]));
        const transforms::TxType dTx =
            (rctx.qindex > 0)
                ? static_cast<transforms::TxType>(
                      l16_rdo::lumaIntraTxType((int)d.mode, (int)entropy::TX_8X8, 1))
                : transforms::TxType::DCT_DCT;
        std::int32_t cb[64] = {0}, qc[64] = {0}, dq[64] = {0};
        std::uint16_t eob = 0;
        transforms::fwdTxfm2d8x8(residual, cb, 8, dTx);
        transforms::quantizeFp8x8(cb, qt, scan, qc, dq, &eob);
        std::uint8_t recBlk[64];
        std::memcpy(recBlk, pred, sizeof(recBlk));
        transforms::invTxfm2dAdd8x8(dq, recBlk, 8, dTx);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) portReconY[(py + y) * 64 + px + x] = recBlk[y * 8 + x];

        if (miRow % 8 == 0 && miCol % 8 == 0) {
            entropy::writePartition(&w, &fc, entropy::BLOCK_32X32, 1, 1, pAbove[miCol],
                                     pLeft[miRow & 15], entropy::PARTITION_SPLIT);
        }
        if (miRow % 4 == 0 && miCol % 4 == 0) {
            entropy::writePartition(&w, &fc, entropy::BLOCK_16X16, 1, 1, pAbove[miCol],
                                     pLeft[miRow & 15], entropy::PARTITION_SPLIT);
        }
        entropy::writePartition(&w, &fc, entropy::BLOCK_8X8, 1, 1, pAbove[miCol],
                                 pLeft[miRow & 15], entropy::PARTITION_NONE);
        entropy::updatePartitionContext(pAbove, pLeft, miRow, miCol, entropy::BLOCK_8X8);
        entropy::writeSkip(&w, &fc, 0, 0);
        int topCtx = 0, leftCtx = 0;
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                                &leftCtx);
        entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_8X8,
                                  static_cast<entropy::PredictionMode>(d.mode), topCtx, leftCtx,
                                  d.angleDelta);
        if (d.mode == intra::DC_PRED) {
            entropy::odEcWriteSymbol(&w, 0, fc.filter_intra_cdfs[entropy::BLOCK_8X8], 2);
        }
        entropy::writeBlockCoeffs(&w, &fc, &naY, qc, scan, entropy::TX_8X8, entropy::BLOCK_8X8,
                                   eob, miRow, miCol, 1,
                                   static_cast<entropy::PredictionMode>(d.mode),
                                   entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx),
                                   100);

        const Leaf& v = vd.leaf[b];
        const std::string pre = "port leaf=" + std::to_string(b);
        res.check(v.topCtx == topCtx, pre + " topCtx vendor=" + std::to_string(v.topCtx) +
                                          " port=" + std::to_string(topCtx));
        res.check(v.leftCtx == leftCtx, pre + " leftCtx vendor=" + std::to_string(v.leftCtx) +
                                            " port=" + std::to_string(leftCtx));
        res.check(v.aboveMode == aboveMode, pre + " aboveMode vendor=" + std::to_string(v.aboveMode) +
                                                  " port=" + std::to_string(aboveMode));
        res.check(v.leftMode == leftMode, pre + " leftMode vendor=" + std::to_string(v.leftMode) +
                                                " port=" + std::to_string(leftMode));
        res.check(v.nTop == nTop, pre + " nTop vendor=" + std::to_string(v.nTop) +
                                        " port=" + std::to_string(nTop));
        res.check(v.nTr == nTr, pre + " nTr vendor=" + std::to_string(v.nTr) +
                                      " port=" + std::to_string(nTr));
        res.check(v.nLeft == nLeft, pre + " nLeft vendor=" + std::to_string(v.nLeft) +
                                          " port=" + std::to_string(nLeft));
        res.check(v.nBl == nBl, pre + " nBl vendor=" + std::to_string(v.nBl) +
                                      " port=" + std::to_string(nBl));
        res.check(v.mode == (int)d.mode, pre + " mode vendor=" + std::to_string(v.mode) +
                                               " port=" + std::to_string((int)d.mode));
        res.check(v.delta == d.angleDelta, pre + " delta vendor=" + std::to_string(v.delta) +
                                                " port=" + std::to_string(d.angleDelta));
        res.check(v.txType == (int)dTx, pre + " txType vendor=" + std::to_string(v.txType) +
                                             " port=" + std::to_string((int)dTx));
        res.check(v.cost == (std::uint64_t)d.rd,
                  pre + " cost vendor=" + std::to_string(v.cost) +
                      " port=" + std::to_string((std::uint64_t)d.rd));
        res.check(v.eob == (std::uint32_t)eob, pre + " eob vendor=" + std::to_string(v.eob) +
                                                     " port=" + std::to_string((int)eob));
        for (int i = 0; i < 64; ++i) {
            res.check(vd.qcoeff[b][i] == qc[i],
                      pre + " qcoeff[" + std::to_string(i) + "] vendor=" +
                          std::to_string(vd.qcoeff[b][i]) + " port=" + std::to_string(qc[i]));
        }
        for (int i = 0; i < 64; ++i) {
            const int vr = vd.reconBlk[b][i];
            res.check(vr == (int)recBlk[i],
                      pre + " recon[" + std::to_string(i) + "] vendor=" +
                          std::to_string(vr) + " port=" + std::to_string((int)recBlk[i]));
        }
        const std::uint32_t cdfHash = hashPortCdfs(fc);
        const std::uint32_t naHash = hashPortNa(naY, pAbove, pLeft);
        res.check(v.cdfHash == cdfHash, pre + " cdfHash vendor=" + std::to_string(v.cdfHash) +
                                             " port=" + std::to_string(cdfHash));
        res.check(v.naHash == naHash, pre + " naHash vendor=" + std::to_string(v.naHash) +
                                           " port=" + std::to_string(naHash));
    }

    entropy::odEcStopEncode(&w);
    for (int i = 0; i < 4096; ++i) {
        res.check(vd.reconY[i] == portReconY[i],
                  "port recon_y[" + std::to_string(i) + "] vendor=" +
                      std::to_string(vd.reconY[i]) + " port=" +
                      std::to_string(portReconY[i]));
    }
    std::uint32_t bitHash = 2166136261u;
    bitHash = hashBytesUpdate(bitHash, bitbuf, w.pos);
    res.check(vd.bitstreamLen == w.pos,
              "bitstreamLen vendor=" + std::to_string(vd.bitstreamLen) +
                  " port=" + std::to_string(w.pos));
    res.check(vd.bitstreamHash == bitHash,
              "bitstreamHash vendor=" + std::to_string(vd.bitstreamHash) +
                  " port=" + std::to_string(bitHash));
    const std::uint32_t finalCdf = hashPortCdfs(fc);
    const std::uint32_t finalNa = hashPortNa(naY, pAbove, pLeft);
    res.check(vd.finalCdfHash == finalCdf,
              "finalCdfHash vendor=" + std::to_string(vd.finalCdfHash) +
                  " port=" + std::to_string(finalCdf));
    res.check(vd.finalNaHash == finalNa,
              "finalNaHash vendor=" + std::to_string(vd.finalNaHash) +
                  " port=" + std::to_string(finalNa));

    std::printf(
        "svt_b2a_s4 replay: rows=64 assertions=%zu passed=%zu failed=%zu gate_assertions=%zu "
        "gate_failed=%zu\n",
        res.assertions, res.passed, res.failed, res.gateAssertions, res.gateFailed);
    std::printf("port final: bitstream_len=%u bitstream_hash=%u cdf_hash=%u na_hash=%u\n",
                w.pos, bitHash, finalCdf, finalNa);
    return res.failed == 0 ? 0 : 1;
}
