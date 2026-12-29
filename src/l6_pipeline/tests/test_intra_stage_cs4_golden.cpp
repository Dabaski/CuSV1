// Slice B1 (transform/quant/dequant/inverse/coefficient-cost) replay against
// compiled pinned SVT-AV1 vendor code.
#include <doctest.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include <pipeline.h>
#include <intra.h>
#include <entropy.h>
#include <transform.h>
#include <rate_est.h>
#include <rd_cost.h>
#include <full_loop.h>
#include "rdlite.h"

namespace {
struct GateState {
    std::map<int, std::vector<int>> modes;
    std::map<int, std::vector<int>> reconY;
};

GateState readGate() {
    GateState g;
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_primitives.txt");
    REQUIRE_MESSAGE(f.good(), "expected_primitives.txt missing");
    std::string line;
    while (std::getline(f, line)) {
        for (int S : {4, 8, 16, 32}) {
            const std::string mp = "ecs4" + std::to_string(S) + "_modes";
            const std::string rp = "ecs4" + std::to_string(S) + "_recon_y";
            if (line.rfind(mp, 0) == 0) {
                std::istringstream ss(line.substr(mp.size()));
                int v;
                while (ss >> v) g.modes[S].push_back(v);
            } else if (line.rfind(rp, 0) == 0) {
                std::istringstream ss(line.substr(rp.size()));
                int v;
                while (ss >> v) g.reconY[S].push_back(v);
            }
        }
    }
    return g;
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

std::uint32_t fnv32(const void* data, std::size_t bytes) {
    const std::uint8_t* p = static_cast<const std::uint8_t*>(data);
    std::uint32_t h = 2166136261u;
    for (std::size_t i = 0; i < bytes; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

struct StageRow {
    int S, bidx, bx, by, mode, delta, ts, tt;
    std::uint32_t eob, fwdHash, qHash, dqHash, predHash, recHash;
    std::uint64_t coeffBits;
};

std::map<std::tuple<int, int>, StageRow> readStageRows() {
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_intra_stage.txt");
    REQUIRE_MESSAGE(f.good(), "expected_intra_stage.txt missing");
    std::map<std::tuple<int, int>, StageRow> out;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (line.rfind("intra_stage_vendor_v1 ", 0) == 0) continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        REQUIRE(tag == "stage");
        StageRow r{};
        ss >> r.S >> r.bidx >> r.bx >> r.by >> r.mode >> r.delta >> r.ts >> r.tt >> r.eob >>
            r.fwdHash >> r.qHash >> r.dqHash >> r.predHash >> r.recHash;
        std::string bits;
        ss >> bits;
        r.coeffBits = std::strtoull(bits.c_str(), nullptr, 10);
        out[std::make_tuple(r.S, r.bidx)] = r;
    }
    return out;
}

l16_rdo::FcTokenCdfs defaultTokenCdfs() {
    entropy::EcFrameContext ec;
    std::memset(&ec, 0, sizeof(ec));
    entropy::initDefaultEcFrameContext(&ec, 100);
    l16_rdo::FcTokenCdfs tok{};
    std::memcpy(tok.eobFlagCdf16, ec.eob_flag_cdf16, sizeof(tok.eobFlagCdf16));
    std::memcpy(tok.eobFlagCdf32, ec.eob_flag_cdf32, sizeof(tok.eobFlagCdf32));
    std::memcpy(tok.eobFlagCdf64, ec.eob_flag_cdf64, sizeof(tok.eobFlagCdf64));
    std::memcpy(tok.eobFlagCdf128, ec.eob_flag_cdf128, sizeof(tok.eobFlagCdf128));
    std::memcpy(tok.eobFlagCdf256, ec.eob_flag_cdf256, sizeof(tok.eobFlagCdf256));
    std::memcpy(tok.eobFlagCdf512, ec.eob_flag_cdf512, sizeof(tok.eobFlagCdf512));
    std::memcpy(tok.eobFlagCdf1024, ec.eob_flag_cdf1024, sizeof(tok.eobFlagCdf1024));
    std::memcpy(tok.txbSkipCdf, ec.txb_skip_cdf, sizeof(tok.txbSkipCdf));
    std::memcpy(tok.coeffBaseEobCdf, ec.coeff_base_eob_cdf, sizeof(tok.coeffBaseEobCdf));
    std::memcpy(tok.coeffBaseCdf, ec.coeff_base_cdf, sizeof(tok.coeffBaseCdf));
    std::memcpy(tok.eobExtraCdf, ec.eob_extra_cdf, sizeof(tok.eobExtraCdf));
    std::memcpy(tok.dcSignCdf, ec.dc_sign_cdf, sizeof(tok.dcSignCdf));
    std::memcpy(tok.coeffBrCdf, ec.coeff_br_cdf, sizeof(tok.coeffBrCdf));
    return tok;
}

int txSizeEnum(int B) {
    return B == 8 ? 1 : B == 16 ? 2 : B == 32 ? 3 : 4;
}
}  // namespace

TEST_CASE("golden intra_stage: CS4 chosen blocks match compiled SVT C") {
    GateState gate = readGate();
    const auto expected = readStageRows();
    REQUIRE(expected.size() == 85);

    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);

    pipeline::RdliteFrameCtx rctx;
    pipeline::initRdliteFrameCtx(&rctx, 100);
    const l16_rdo::FcTokenCdfs tok = defaultTokenCdfs();
    transforms::QuantTables qt;
    transforms::buildQuantTables(100, qt);
    std::int16_t scan8[64], scan16[256], scan32[1024];
    transforms::defaultScan8x8(scan8);
    transforms::defaultScan16x16(scan16);
    transforms::defaultScan32x32(scan32);
    const std::uint8_t zeroBuf[4096] = {0};
    int checked = 0;

    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        const int grid = 64 / B;
        const std::vector<int>& modes = gate.modes[S];
        const std::vector<int>& reconY = gate.reconY[S];
        int zord[64] = {0};
        int zn = 0;
        zorder(grid, 0, 0, grid, zord, &zn);
        int zpos[64] = {0};
        for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
        std::uint8_t walkRecon[64 * 64] = {0};
        for (int zi = 0; zi < zn; ++zi) {
            const int bidx = zord[zi];
            const int bx = bidx % grid;
            const int by = bidx / grid;
            const int px = bx * B;
            const int py = by * B;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const int nTopPx = hasTop ? B : 0;
            const int nLeftPx = hasLeft ? B : 0;
            const int nTopRightPx = (hasTop && bx + 1 < grid) ? B : 0;
            const int blBidx = (by + 1) * grid + (bx - 1);
            const int nBottomLeftPx =
                (hasLeft && by + 1 < grid && zpos[blBidx] < zpos[bidx]) ? B : 0;
            std::uint8_t above[128] = {0};
            std::uint8_t left[128] = {0};
            if (hasTop)
                for (int i = 0; i < B + nTopRightPx; ++i)
                    above[i] = walkRecon[(py - 1) * 64 + px + i];
            if (hasLeft)
                for (int i = 0; i < B + nBottomLeftPx; ++i)
                    left[i] = walkRecon[(py + i) * 64 + px - 1];
            const int aboveMode = hasTop ? modes[((by - 1) * grid + bx) * 3] : intra::DC_PRED;
            const int leftMode = hasLeft ? modes[(by * grid + bx - 1) * 3] : intra::DC_PRED;
            const std::uint8_t aboveLeft =
                (hasTop && hasLeft) ? walkRecon[(py - 1) * 64 + px - 1] : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint8_t srcBlk[64 * 64];
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x) srcBlk[y * B + x] = srcY[(py + y) * 64 + px + x];
            pipeline::ModeDecision d{};
            if (B == 8)
                d = pipeline::decideBlockMode8x8(srcBlk, above, nTopPx, nTopRightPx, left,
                                                  nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            else if (B == 16)
                d = pipeline::decideBlockMode16x16(srcBlk, above, nTopPx, nTopRightPx, left,
                                                    nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            else if (B == 32)
                d = pipeline::decideBlockMode32x32(srcBlk, above, nTopPx, nTopRightPx, left,
                                                    nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            else
                d = pipeline::decideBlockMode64x64(srcBlk, above, nTopPx, nTopRightPx, left,
                                                    nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            CHECK((int)d.mode == modes[bidx * 3]);

            std::uint8_t pred[64 * 64];
            std::memset(pred, 0, sizeof(pred));
            intra::buildIntraPredictors(pred, B, d.mode, d.angleDelta, B, B, aboveLeft, above,
                                         nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[64 * 64];
            for (int i = 0; i < B * B; ++i)
                residual[i] = static_cast<std::int16_t>(static_cast<int>(srcBlk[i]) -
                                                         static_cast<int>(pred[i]));
            const transforms::TxSize txSize = static_cast<transforms::TxSize>(txSizeEnum(B));
            const int ts = txSizeEnum(B);
            std::int32_t pFwd[64 * 64] = {0};
            transforms::fwdTxfm2d(txSize, residual, pFwd, B, static_cast<transforms::TxType>(d.txType));
            std::int32_t pQ[64 * 64] = {0};
            std::int32_t pDq[64 * 64] = {0};
            std::uint16_t pEob = 0;
            int nCoeff = B * B;
            if (B == 8) {
                transforms::quantizeFp8x8(pFwd, qt, scan8, pQ, pDq, &pEob);
            } else if (B == 16) {
                transforms::quantizeFp16x16(pFwd, qt, scan16, pQ, pDq, &pEob);
            } else if (B == 32) {
                transforms::quantizeFp32x32(pFwd, qt, scan32, pQ, pDq, &pEob);
            } else {
                std::int32_t tokCoeff[1024];
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) tokCoeff[r * 32 + c] = pFwd[r * 64 + c];
                transforms::quantizeFp64x64Token(tokCoeff, qt, scan32, pQ, pDq, &pEob);
                nCoeff = 1024;
            }
            std::uint8_t pRec[64 * 64] = {0};
            for (int i = 0; i < B * B; ++i) pRec[i] = pred[i];
            if (B == 64) {
                std::int32_t dq64[64 * 64] = {0};
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = pDq[r * 32 + c];
                transforms::invTxfm2dAdd64x64(dq64, pRec, 64, static_cast<transforms::TxType>(d.txType));
            } else {
                transforms::invTxfm2dAdd(txSize, pDq, pRec, B, static_cast<transforms::TxType>(d.txType));
            }

            const auto it = expected.find(std::make_tuple(S, bidx));
            REQUIRE(it != expected.end());
            const StageRow& w = it->second;
            CAPTURE(S); CAPTURE(bidx); CAPTURE((int)d.mode); CAPTURE(d.angleDelta);
            CHECK(w.bx == bx);
            CHECK(w.by == by);
            CHECK(w.mode == (int)d.mode);
            CHECK(w.delta == d.angleDelta);
            CHECK(w.ts == ts);
            CHECK(w.tt == (int)d.txType);
            CHECK(w.eob == (std::uint32_t)pEob);
            CHECK(w.fwdHash == fnv32(pFwd, (std::size_t)B * B * sizeof(std::int32_t)));
            CHECK(w.qHash == fnv32(pQ, (std::size_t)nCoeff * sizeof(std::int32_t)));
            CHECK(w.dqHash == fnv32(pDq, (std::size_t)nCoeff * sizeof(std::int32_t)));
            CHECK(w.predHash == fnv32(pred, (std::size_t)B * B));
            CHECK(w.recHash == fnv32(pRec, (std::size_t)B * B));

            // Coefficient bits through the port's production estimator carrier.
            std::vector<std::int8_t> levels(TX_PAD_2D, 0);
            std::vector<std::int8_t> coeffCtx(l16_rdo::kMaxTxSquare, 0);
            l16_rdo::TxbEstimateCtx tc{};
            tc.me = &rctx.me;
            tc.mdsSubresStep = 0;
            tc.mdsFastCoeffEstLevel = 0;
            tc.levelsBuf = reinterpret_cast<std::uint8_t*>(levels.data());
            tc.coeffContexts = coeffCtx.data();
            tc.lumaMode = (int)d.mode;
            tc.filterIntraMode = l6_rdlite::kFilterIntraModes;
            tc.isInter = false;
            tc.reducedTxSet = false;
            tc.lumaTxbSkipCtx = 0;
            tc.cbTxbSkipCtx = 0;
            tc.crTxbSkipCtx = 0;
            tc.lumaDcSignCtx = 0;
            tc.cbDcSignCtx = 0;
            tc.crDcSignCtx = 0;
            tc.allowUpdateCdf = 0;
            tc.fc = const_cast<l16_rdo::FcTokenCdfs*>(&tok);
            tc.fcSyntax = nullptr;
            l16_rdo::TxbCoeffBufs bufs{
                reinterpret_cast<const std::uint8_t*>(pQ),
                zeroBuf,
                zeroBuf,
            };
            l16_rdo::TxbEstimateIn in{};
            in.ctx = &tc;
            in.bufs = &bufs;
            in.yOrigin = 0;
            in.cbOrigin = 0;
            in.yEob = pEob;
            in.cbEob = 0;
            in.crEob = 0;
            in.txSize = ts;
            in.txSizeUv = ts;
            in.txType = (int)d.txType;
            in.txTypeUv = (int)d.txType;
            in.componentType = l16_rdo::kComponentLuma;
            l16_rdo::TxbEstimateOut outBits{0xDEADBEEF, 0xDEADBEEF, 0xDEADBEEF};
            l16_rdo::txbEstimateCoeffBits(in, &outBits);
            CHECK(outBits.y == w.coeffBits);
            CHECK(outBits.cb == 0xDEADBEEF);
            CHECK(outBits.cr == 0xDEADBEEF);
            ++checked;
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    walkRecon[(py + y) * 64 + px + x] =
                        static_cast<std::uint8_t>(reconY[(py + y) * 64 + px + x]);
        }
    }
    CHECK(checked == 85);
}
