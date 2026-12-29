// Compiled-SVT intra prediction oracle over the CS4 64x64 color-walk blocks.
// The vendor predictor is compiled in intra_prediction_bridge.c; this driver
// supplies the exact CS4 source/neighbour state and chosen mode/delta.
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

extern "C" void svtd_oracle_predict(uint8_t* dst, int B, int mode, int delta, int nTop, int nTr,
                                     int nLeft, int nBl, uint8_t al, const uint8_t* above,
                                     const uint8_t* left, int filt_type);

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

std::uint32_t fnv(const std::uint8_t* p, int n) {
    std::uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int decideModeDelta(int B, const std::uint8_t* src, const std::uint8_t* above, int nTop,
                     int nTopRight, const std::uint8_t* left, int nLeft, int nBottomLeft,
                     std::uint8_t aboveLeft, int aboveMode, int leftMode, int* deltaOut) {
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
    nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
    pipeline::RdliteFrameCtx rctx;
    pipeline::initRdliteFrameCtx(&rctx, 100);
    pipeline::ModeDecision d{};
    switch (B) {
    case 8:
        d = pipeline::decideBlockMode8x8(src, above, nTop, nTopRight, left, nLeft, nBottomLeft,
                                           aboveLeft, nctx, rctx);
        break;
    case 16:
        d = pipeline::decideBlockMode16x16(src, above, nTop, nTopRight, left, nLeft,
                                             nBottomLeft, aboveLeft, nctx, rctx);
        break;
    case 32:
        d = pipeline::decideBlockMode32x32(src, above, nTop, nTopRight, left, nLeft,
                                             nBottomLeft, aboveLeft, nctx, rctx);
        break;
    case 64:
        d = pipeline::decideBlockMode64x64(src, above, nTop, nTopRight, left, nLeft,
                                             nBottomLeft, aboveLeft, nctx, rctx);
        break;
    default:
        d.angleDelta = 0;
        break;
    }
    *deltaOut = d.angleDelta;
    return d.mode;
}
}  // namespace

int main() {
    GateState gate = readGate();
    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);

    std::printf("intra_prediction_vendor_v1 100\n");
    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        const int grid = 64 / B;
        const int nb = grid * grid;
        const std::vector<int>& modes = gate.modes[S];
        const std::vector<int>& reconY = gate.reconY[S];
        if ((int)modes.size() != nb * 3 || (int)reconY.size() != 4096) {
            std::fprintf(stderr, "unexpected gate state for S=%d\n", S);
            return 3;
        }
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
            std::uint8_t srcBlk[64 * 64];
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    srcBlk[y * B + x] = srcY[(py + y) * 64 + px + x];
            const int gateMode = modes[bidx * 3];
            int deltaOut = 0;
            const int portMode =
                decideModeDelta(B, srcBlk, above, nTopPx, nTopRightPx, left, nLeftPx,
                                 nBottomLeftPx, aboveLeft, aboveMode, leftMode, &deltaOut);
            if (portMode != gateMode) {
                std::fprintf(stderr, "port mode %d != gate mode %d at S=%d bidx=%d\n", portMode,
                             gateMode, S, bidx);
                return 4;
            }
            std::uint8_t pred[64 * 64];
            std::memset(pred, 0, sizeof(pred));
            const int filtType =
                ((aboveMode >= intra::SMOOTH_PRED && aboveMode <= intra::SMOOTH_H_PRED) ||
                 (leftMode >= intra::SMOOTH_PRED && leftMode <= intra::SMOOTH_H_PRED))
                    ? 1
                    : 0;
            svtd_oracle_predict(pred, B, gateMode, deltaOut, nTopPx, nTopRightPx, nLeftPx,
                                 nBottomLeftPx, aboveLeft, above, left, filtType);
            std::printf("pred %d 0 %d %d %d %d %d %d %d %d %d %u %u", S, bidx, bx, by,
                        gateMode, deltaOut, nTopPx, nTopRightPx, nLeftPx, nBottomLeftPx,
                        (unsigned)aboveLeft, fnv(pred, B * B));
            for (int i = 0; i < B * B; ++i) std::printf(" %02x", pred[i]);
            std::printf("\n");
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    walkRecon[(py + y) * 64 + px + x] = static_cast<std::uint8_t>(reconY[(py + y) * 64 + px + x]);
        }
        // Zero-residual flat fixture with all edges available.
        {
            std::uint8_t flat[64 * 64];
            std::memset(flat, 128, sizeof(flat));
            std::uint8_t flatEdge[128];
            std::memset(flatEdge, 128, sizeof(flatEdge));
            std::uint8_t pred[64 * 64];
            std::memset(pred, 0, sizeof(pred));
            const int nTr = (B < 64) ? B : 0;
            const int nBl = (B < 64) ? B : 0;
            svtd_oracle_predict(pred, B, intra::DC_PRED, 0, B, nTr, B, nBl, 128, flatEdge,
                                 flatEdge, 0);
            std::printf("pred %d 1 0 0 0 %d 0 %d %d %d %d 128 %u", S, intra::DC_PRED, B, nTr,
                        B, nBl, fnv(pred, B * B));
            for (int i = 0; i < B * B; ++i) std::printf(" %02x", pred[i]);
            std::printf("\n");
        }
    }
    return 0;
}
