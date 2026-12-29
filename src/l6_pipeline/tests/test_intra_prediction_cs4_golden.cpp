// Slice B1 (prediction part): replay compiled-SVT intra prediction over the
// CS4 walk-time block state (tools/golden_gen/main_intra_prediction.cpp).
#include <doctest.h>
#include <cstdint>
#include <cstdio>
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

std::uint32_t fnv(const std::uint8_t* p, int n) {
    std::uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

struct PredRow {
    int S, caseKind, bidx, bx, by, mode, delta;
    int nTop, nTopRight, nLeft, nBottomLeft, aboveLeft;
    std::uint32_t hash;
    std::vector<int> bytes;
};

std::vector<PredRow> readRows() {
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_intra_prediction.txt");
    REQUIRE_MESSAGE(f.good(), "expected_intra_prediction.txt missing");
    std::vector<PredRow> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (line.rfind("intra_prediction_vendor_v1 ", 0) == 0) continue;
        std::istringstream ss(line);
        std::string tok;
        ss >> tok;
        REQUIRE(tok == "pred");
        PredRow r{};
        ss >> r.S >> r.caseKind >> r.bidx >> r.bx >> r.by >> r.mode >> r.delta >> r.nTop >>
            r.nTopRight >> r.nLeft >> r.nBottomLeft >> r.aboveLeft;
        std::string hashTok;
        ss >> hashTok;
        r.hash = (std::uint32_t)std::strtoul(hashTok.c_str(), nullptr, 10);
        std::string hexTok;
        while (ss >> hexTok) {
            char* end = nullptr;
            const unsigned long v = std::strtoul(hexTok.c_str(), &end, 16);
            const bool parsed = end != hexTok.c_str() && *end == '\0';
            REQUIRE(parsed);
            r.bytes.push_back((int)v);
        }
        rows.push_back(r);
    }
    return rows;
}

const PredRow* findRow(const std::vector<PredRow>& rows, int S, int caseKind, int bidx) {
    for (const auto& r : rows) {
        if (r.S == S && r.caseKind == caseKind && r.bidx == bidx) return &r;
    }
    return nullptr;
}

void checkRow(const PredRow* want, const std::uint8_t* pred, int B, int mode, int delta,
               int nTop, int nTr, int nLeft, int nBl, int aboveLeft) {
    REQUIRE(want != nullptr);
    CAPTURE(want->S); CAPTURE(want->caseKind); CAPTURE(want->bidx);
    CHECK(want->mode == mode);
    CHECK(want->delta == delta);
    CHECK(want->nTop == nTop);
    CHECK(want->nTopRight == nTr);
    CHECK(want->nLeft == nLeft);
    CHECK(want->nBottomLeft == nBl);
    CHECK(want->aboveLeft == aboveLeft);
    CHECK(want->hash == fnv(pred, B * B));
    REQUIRE((int)want->bytes.size() == B * B);
    for (int i = 0; i < B * B; ++i) {
        CHECK_MESSAGE((int)pred[i] == want->bytes[(size_t)i],
                       "S=" << want->S << " bidx=" << want->bidx << " i=" << i
                            << " port=" << (int)pred[i] << " vendor=" << want->bytes[(size_t)i]);
    }
}

}  // namespace

TEST_CASE("golden intra_prediction: CS4 chosen luma predictions match compiled SVT C") {
    GateState gate = readGate();
    const auto rows = readRows();
    REQUIRE(rows.size() == 89);

    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);

    int checked = 0;
    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        const int grid = 64 / B;
        const int nb = grid * grid;
        const std::vector<int>& modes = gate.modes[S];
        const std::vector<int>& reconY = gate.reconY[S];
        REQUIRE((int)modes.size() == nb * 3);
        REQUIRE((int)reconY.size() == 4096);
        int zord[64] = {0};
        int zn = 0;
        zorder(grid, 0, 0, grid, zord, &zn);
        int zpos[64] = {0};
        for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
        std::uint8_t walkRecon[64 * 64] = {0};
        pipeline::RdliteFrameCtx rctx;
        pipeline::initRdliteFrameCtx(&rctx, 100);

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
            CHECK(d.mode == modes[bidx * 3]);
            std::uint8_t pred[64 * 64];
            std::memset(pred, 0, sizeof(pred));
            intra::buildIntraPredictors(pred, B, d.mode, d.angleDelta, B, B, aboveLeft, above,
                                         nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                                         nctx);
            checkRow(findRow(rows, S, 0, bidx), pred, B, d.mode, d.angleDelta, nTopPx,
                     nTopRightPx, nLeftPx, nBottomLeftPx, aboveLeft);
            ++checked;
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    walkRecon[(py + y) * 64 + px + x] =
                        static_cast<std::uint8_t>(reconY[(py + y) * 64 + px + x]);
        }

        // Flat/zero-residual fixture.
        std::uint8_t flat[64 * 64];
        std::memset(flat, 128, sizeof(flat));
        std::uint8_t flatEdge[128];
        std::memset(flatEdge, 128, sizeof(flatEdge));
        const int nTr = (B < 64) ? B : 0;
        const int nBl = (B < 64) ? B : 0;
        intra::NeighborContext nctx;
        nctx.aboveMode = intra::DC_PRED;
        nctx.leftMode = intra::DC_PRED;
        std::uint8_t pred[64 * 64];
        std::memset(pred, 0, sizeof(pred));
        intra::buildIntraPredictors(pred, B, intra::DC_PRED, 0, B, B, 128, flatEdge, B, nTr,
                                     flatEdge, B, nBl, nctx);
        checkRow(findRow(rows, S, 1, 0), pred, B, intra::DC_PRED, 0, B, nTr, B, nBl, 128);
        ++checked;
    }
    CHECK(checked == 89);
}
