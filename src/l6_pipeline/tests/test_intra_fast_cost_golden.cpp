// Slice B0 replay: compiled-SVT svt_aom_intra_fast_cost rows over CS4 block
// state (tools/golden_gen/main_intra_fast_cost.cpp + vendor bridge).
#include <doctest.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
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
#include <rate_est.h>
#include <rdlite.h>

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

int bsizeEnum(int B) {
    switch (B) {
    case 8: return entropy::BLOCK_8X8;
    case 16: return entropy::BLOCK_16X16;
    case 32: return entropy::BLOCK_32X32;
    case 64: return entropy::BLOCK_64X64;
    default: return entropy::BLOCK_4X4;
    }
}

struct Row {
    int S, caseKind, bidx, bx, by, topCtx, leftCtx, aboveMode, leftMode, mode, delta;
    uint32_t rate;
    uint64_t dist, cost;
    int winner;
};

uint64_t computeDistortion(const std::uint8_t* src, int B, const std::uint8_t* above,
                            int nTopPx, int nTopRightPx, const std::uint8_t* left,
                            int nLeftPx, int nBottomLeftPx, std::uint8_t aboveLeft,
                            intra::NeighborContext nctx, int mode, int delta) {
    std::uint8_t pred[64 * 64];
    std::memset(pred, 0, sizeof(pred));
    intra::buildIntraPredictors(pred, B, mode, delta, B, B, aboveLeft, above, nTopPx,
                                 nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
    std::uint32_t sse = 0;
    int sum = 0;
    for (int i = 0; i < B * B; ++i) {
        const int d = static_cast<int>(src[i]) - static_cast<int>(pred[i]);
        sse += static_cast<std::uint32_t>(d * d);
        sum += d;
    }
    const std::uint64_t variance =
        sse - static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (B * B));
    return variance << 4;
}

std::vector<std::vector<std::string>> readRows() {
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_intra_fast_cost.txt");
    REQUIRE_MESSAGE(f.good(), "expected_intra_fast_cost.txt missing");
    std::vector<std::vector<std::string>> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        rows.push_back(tok);
    }
    return rows;
}
}  // namespace

TEST_CASE("golden intra_fast_cost: CS4 blocks match compiled SVT C") {
    GateState gate = readGate();
    const auto rows = readRows();
    REQUIRE(rows.size() == 5430);
    REQUIRE(rows[0].size() == 3);
    CHECK(rows[0][0] == "intra_fast_cost_vendor_v1");
    CHECK(std::atoi(rows[0][1].c_str()) == 100);
    CHECK(std::strtoull(rows[0][2].c_str(), nullptr, 10) == 34860ULL);

    pipeline::RdliteFrameCtx rctx;
    pipeline::initRdliteFrameCtx(&rctx, 100);
    CHECK(rctx.lambda == pipeline::rdliteLambda(100));

    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);
    std::uint8_t flat[64 * 64];
    std::memset(flat, 128, sizeof(flat));

    int checkedRows = 0;
    int checkedBlocks = 0;
    std::map<std::tuple<int, int, int>, std::pair<int, int>> winners;
    for (const auto& t : rows) {
        if (t[0] != "row") continue;
        REQUIRE(t.size() == 16);
        Row r{};
        r.S = std::atoi(t[1].c_str());
        r.caseKind = std::atoi(t[2].c_str());
        r.bidx = std::atoi(t[3].c_str());
        r.bx = std::atoi(t[4].c_str());
        r.by = std::atoi(t[5].c_str());
        r.topCtx = std::atoi(t[6].c_str());
        r.leftCtx = std::atoi(t[7].c_str());
        r.aboveMode = std::atoi(t[8].c_str());
        r.leftMode = std::atoi(t[9].c_str());
        r.mode = std::atoi(t[10].c_str());
        r.delta = std::atoi(t[11].c_str());
        r.rate = (std::uint32_t)std::strtoul(t[12].c_str(), nullptr, 10);
        r.dist = std::strtoull(t[13].c_str(), nullptr, 10);
        r.cost = std::strtoull(t[14].c_str(), nullptr, 10);
        r.winner = std::atoi(t[15].c_str());
        CAPTURE(r.S); CAPTURE(r.caseKind); CAPTURE(r.bidx); CAPTURE(r.mode); CAPTURE(r.delta);
        CHECK(r.mode >= intra::DC_PRED);
        CHECK(r.mode <= intra::PAETH_PRED);

        const int B = 2 * r.S;
        const int grid = 64 / B;
        std::uint8_t above[128] = {0};
        std::uint8_t left[128] = {0};
        std::uint8_t aboveLeft = 0;
        int nTopPx = 0, nTopRightPx = 0, nLeftPx = 0, nBottomLeftPx = 0;
        std::uint8_t srcBlk[64 * 64];
        if (r.caseKind == 1) {
            std::memcpy(srcBlk, flat, static_cast<size_t>(B) * B);
            std::memset(above, 128, sizeof(above));
            std::memset(left, 128, sizeof(left));
            aboveLeft = 128;
            nTopPx = B;
            nTopRightPx = (B < 64) ? B : 0;
            nLeftPx = B;
            nBottomLeftPx = (B < 64) ? B : 0;
            CHECK(r.bx == 0);
            CHECK(r.by == 0);
            CHECK(r.aboveMode == intra::DC_PRED);
            CHECK(r.leftMode == intra::DC_PRED);
        } else {
            const int px = r.bx * B;
            const int py = r.by * B;
            const std::vector<int>& modes = gate.modes[r.S];
            const std::vector<int>& reconY = gate.reconY[r.S];
            int zord[64] = {0};
            int zn = 0;
            zorder(grid, 0, 0, grid, zord, &zn);
            int zpos[64] = {0};
            for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
            const bool hasTop = r.by > 0;
            const bool hasLeft = r.bx > 0;
            nTopPx = hasTop ? B : 0;
            nLeftPx = hasLeft ? B : 0;
            nTopRightPx = (hasTop && r.bx + 1 < grid) ? B : 0;
            const int blBidx = (r.by + 1) * grid + (r.bx - 1);
            nBottomLeftPx =
                (hasLeft && r.by + 1 < grid && zpos[blBidx] < zpos[r.bidx]) ? B : 0;
            if (hasTop)
                for (int i = 0; i < B + nTopRightPx; ++i)
                    above[i] = static_cast<std::uint8_t>(reconY[(py - 1) * 64 + px + i]);
            if (hasLeft)
                for (int i = 0; i < B + nBottomLeftPx; ++i)
                    left[i] = static_cast<std::uint8_t>(reconY[(py + i) * 64 + px - 1]);
            const int aboveMode =
                hasTop ? modes[((r.by - 1) * grid + r.bx) * 3] : intra::DC_PRED;
            const int leftMode =
                hasLeft ? modes[(r.by * grid + r.bx - 1) * 3] : intra::DC_PRED;
            CHECK(r.aboveMode == aboveMode);
            CHECK(r.leftMode == leftMode);
            aboveLeft =
                (hasTop && hasLeft) ? static_cast<std::uint8_t>(reconY[(py - 1) * 64 + px - 1]) : 0;
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    srcBlk[y * B + x] = srcY[(py + y) * 64 + px + x];
        }

        intra::NeighborContext nctx;
        nctx.aboveMode = static_cast<intra::PredictionMode>(r.aboveMode);
        nctx.leftMode = static_cast<intra::PredictionMode>(r.leftMode);
        int topCtx = 0, leftCtx = 0;
        entropy::getKfYModeCtx(nLeftPx > 0 ? 1 : 0, r.leftMode, nTopPx > 0 ? 1 : 0,
                                r.aboveMode, &topCtx, &leftCtx);
        CHECK(topCtx == r.topCtx);
        CHECK(leftCtx == r.leftCtx);

        const uint64_t dist =
            computeDistortion(srcBlk, B, above, nTopPx, nTopRightPx, left, nLeftPx,
                               nBottomLeftPx, aboveLeft, nctx, r.mode, r.delta);
        CHECK(dist == r.dist);

        l16_rdo::IntraFastCandidate cand{};
        cand.mode = r.mode;
        cand.uvMode = intra::DC_PRED;
        cand.angleDelta[0] = r.delta;
        cand.angleDelta[1] = 0;
        cand.filterIntraMode = l6_rdlite::kFilterIntraModes;
        cand.paletteSize[0] = -1;
        cand.paletteSize[1] = -1;
        l16_rdo::IntraFastCostArgs args{};
        args.me = &rctx.me;
        args.cand = &cand;
        args.bsize = bsizeEnum(B);
        args.bwidth = B;
        args.bheight = B;
        args.lambda = rctx.lambda;
        args.lumaDistortion = dist;
        std::uint32_t portRate = 0, portChroma = 0;
        args.fastLumaRate = &portRate;
        args.fastChromaRate = &portChroma;
        args.skipModeCtx = 0;
        args.intraLumaTopCtx = topCtx;
        args.intraLumaLeftCtx = leftCtx;
        args.isInterCtx = 0;
        args.hasUv = false;
        args.paletteModeCtx = 0;
        args.isISlice = true;
        args.skipModeFlag = false;
        args.filterIntraLevel = 0;
        args.allowScreenContentTools = 0;
        args.frameAllowIntrabc = false;
        args.enablePalette = 0;
        args.dvJointCost = nullptr;
        args.dvCostRow[0] = nullptr;
        args.dvCostRow[1] = nullptr;
        args.blkOrgX = 0;
        args.blkOrgY = 0;
        const std::int64_t portCost = l16_rdo::intraFastCost(args);
        CHECK(portRate == r.rate);
        CHECK((std::uint64_t)portCost == r.cost);
        if (r.winner) {
            winners[std::make_tuple(r.S, r.caseKind, r.bidx)] = std::make_pair(r.mode, r.delta);
        }
        ++checkedRows;
        if (r.mode == intra::PAETH_PRED || r.mode == intra::DC_PRED) ++checkedBlocks;
    }
    CHECK(checkedRows == 5429);
    CHECK(checkedBlocks > 0);

    // Production rdliteDecide must produce the same winner as the vendor rows
    // for representative top-left and flat blocks of every size.
    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        intra::NeighborContext nctx;
        nctx.aboveMode = intra::DC_PRED;
        nctx.leftMode = intra::DC_PRED;
        std::uint8_t above[128] = {0};
        std::uint8_t left[128] = {0};
        std::uint8_t srcBlk[64 * 64];
        for (int y = 0; y < B; ++y)
            for (int x = 0; x < B; ++x) srcBlk[y * B + x] = srcY[y * 64 + x];
        auto decide = [&](const std::uint8_t* src, const std::uint8_t* ab, int nt, int ntr,
                           const std::uint8_t* lf, int nl, int nbl, std::uint8_t al) {
            if (B == 8)
                return pipeline::decideBlockMode8x8(src, ab, nt, ntr, lf, nl, nbl, al, nctx, rctx);
            if (B == 16)
                return pipeline::decideBlockMode16x16(src, ab, nt, ntr, lf, nl, nbl, al, nctx,
                                                       rctx);
            if (B == 32)
                return pipeline::decideBlockMode32x32(src, ab, nt, ntr, lf, nl, nbl, al, nctx,
                                                       rctx);
            return pipeline::decideBlockMode64x64(src, ab, nt, ntr, lf, nl, nbl, al, nctx, rctx);
        };
        // The top-left CS4 block always has zero edges.
        const pipeline::ModeDecision d = decide(srcBlk, above, 0, 0, left, 0, 0, 0);
        const auto w0 = winners[std::make_tuple(S, 0, 0)];
        CHECK(d.mode == w0.first);
        CHECK(d.angleDelta == w0.second);
        std::uint8_t flatBlk[64 * 64];
        std::memset(flatBlk, 128, sizeof(flatBlk));
        std::memset(above, 128, sizeof(above));
        std::memset(left, 128, sizeof(left));
        const pipeline::ModeDecision df =
            decide(flatBlk, above, B, (B < 64 ? B : 0), left, B, (B < 64 ? B : 0), 128);
        const auto wf = winners[std::make_tuple(S, 1, 0)];
        CHECK(df.mode == wf.first);
        CHECK(df.angleDelta == wf.second);
    }
}
