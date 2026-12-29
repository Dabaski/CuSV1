// Slice B0 compiled-SVT oracle driver for svt_aom_intra_fast_cost over the
// CS4 64x64 color-walk blocks. The vendor cost function is compiled in
// intra_fast_cost_bridge.c; distortion is computed from the port's pinned
// intra predictor feeding the same CS4 source/neighbour state.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <pipeline.h>
#include <intra.h>
#include <entropy.h>

extern "C" void cusv1_b0_vendor_init(void);
extern "C" uint64_t cusv1_b0_vendor_cost(int bsize, int mode, int angle_delta, int top_ctx,
                                           int left_ctx, uint64_t luma_distortion,
                                           uint64_t lambda, uint32_t* rate_out);

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {
struct GateState {
    std::map<int, std::vector<int>> modes;
    std::map<int, std::vector<int>> reconY;
};

GateState readGate() {
    GateState g;
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_primitives.txt");
    if (!f.good()) {
        std::fprintf(stderr, "cannot open expected_primitives.txt\n");
        std::exit(2);
    }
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
    bool winner;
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

void emitBlock(std::vector<Row>& rows, int S, int caseKind, int bidx, int bx, int by,
                const std::uint8_t* src, const std::uint8_t* above, int nTopPx, int nTopRightPx,
                const std::uint8_t* left, int nLeftPx, int nBottomLeftPx, std::uint8_t aboveLeft,
                int aboveMode, int leftMode, std::uint64_t lambda) {
    const int B = 2 * S;
    const int bs = bsizeEnum(B);
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
    nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
    int topCtx = 0, leftCtx = 0;
    entropy::getKfYModeCtx(nLeftPx > 0 ? 1 : 0, leftMode, nTopPx > 0 ? 1 : 0, aboveMode,
                            &topCtx, &leftCtx);
    size_t start = rows.size();
    for (int m = intra::DC_PRED; m <= intra::PAETH_PRED; ++m) {
        const bool directional = m >= intra::V_PRED && m <= intra::D67_PRED;
        const int deltaCount = (directional && B >= 8) ? 7 : 1;
        for (int dc = 0; dc < deltaCount; ++dc) {
            const int delta = deltaCount == 1 ? 0 : dc - MAX_ANGLE_DELTA;
            const uint64_t dist = computeDistortion(src, B, above, nTopPx, nTopRightPx, left,
                                                     nLeftPx, nBottomLeftPx, aboveLeft, nctx, m,
                                                     delta);
            uint32_t rate = 0;
            const uint64_t cost = cusv1_b0_vendor_cost(bs, m, delta, topCtx, leftCtx, dist,
                                                         lambda, &rate);
            rows.push_back(Row{S, caseKind, bidx, bx, by, topCtx, leftCtx, aboveMode, leftMode,
                                 m, delta, rate, dist, cost, false});
        }
    }
    size_t best = start;
    for (size_t i = start + 1; i < rows.size(); ++i) {
        if (rows[i].cost < rows[best].cost) best = i;
    }
    rows[best].winner = true;
}

}  // namespace

int main() {
    cusv1_b0_vendor_init();
    const int qindex = 100;
    const uint64_t lambda = pipeline::rdliteLambda(qindex);
    GateState gate = readGate();

    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);
        }
    }

    std::vector<Row> rows;
    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        const int grid = 64 / B;
        const int nb = grid * grid;
        const std::vector<int>& modeTriplets = gate.modes[S];
        const std::vector<int>& reconY = gate.reconY[S];
        if ((int)modeTriplets.size() != nb * 3 || (int)reconY.size() != 4096) {
            std::fprintf(stderr, "unexpected gate state for S=%d\n", S);
            return 3;
        }
        int zord[64] = {0};
        int zn = 0;
        zorder(grid, 0, 0, grid, zord, &zn);
        int zpos[64] = {0};
        for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
        for (int bidx = 0; bidx < nb; ++bidx) {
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
            if (hasTop) {
                for (int i = 0; i < B + nTopRightPx; ++i) {
                    above[i] = static_cast<std::uint8_t>(reconY[(py - 1) * 64 + px + i]);
                }
            }
            if (hasLeft) {
                for (int i = 0; i < B + nBottomLeftPx; ++i) {
                    left[i] = static_cast<std::uint8_t>(reconY[(py + i) * 64 + px - 1]);
                }
            }
            const int aboveMode = hasTop ? modeTriplets[((by - 1) * grid + bx) * 3] : intra::DC_PRED;
            const int leftMode = hasLeft ? modeTriplets[(by * grid + bx - 1) * 3] : intra::DC_PRED;
            const std::uint8_t aboveLeft =
                (hasTop && hasLeft) ? static_cast<std::uint8_t>(reconY[(py - 1) * 64 + px - 1]) : 0;
            std::uint8_t srcBlk[64 * 64];
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    srcBlk[y * B + x] = srcY[(py + y) * 64 + px + x];
            emitBlock(rows, S, 0, bidx, bx, by, srcBlk, above, nTopPx, nTopRightPx, left,
                       nLeftPx, nBottomLeftPx, aboveLeft, aboveMode, leftMode, lambda);
        }
        // Zero-residual flat fixture: all neighbours/source 128 with both edges available.
        std::uint8_t flat[64 * 64];
        std::memset(flat, 128, sizeof(flat));
        std::uint8_t flatEdge[128];
        std::memset(flatEdge, 128, sizeof(flatEdge));
        emitBlock(rows, S, 1, 0, 0, 0, flat, flatEdge, B, (B < 64 ? B : 0), flatEdge, B,
                   (B < 64 ? B : 0), 128, intra::DC_PRED, intra::DC_PRED, lambda);
    }

    std::printf("intra_fast_cost_vendor_v1 %d %llu\n", qindex, (unsigned long long)lambda);
    for (const Row& r : rows) {
        std::printf("row %d %d %d %d %d %d %d %d %d %d %d %u %llu %llu %d\n", r.S, r.caseKind,
                    r.bidx, r.bx, r.by, r.topCtx, r.leftCtx, r.aboveMode, r.leftMode, r.mode,
                    r.delta, r.rate, (unsigned long long)r.dist, (unsigned long long)r.cost,
                    r.winner ? 1 : 0);
    }
    std::fprintf(stderr, "rows=%zu\n", rows.size());
    return 0;
}
