// Slice B1 transform/quant/dequant/inverse/coefficient-cost vendor oracle.
// Reconstructs the CS4 walk-time state and emits one row per CS4 block.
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
#include <transform.h>

extern "C" {
void cusv1_b1_stage_init(int qindex);
int cusv1_b1_vendor_forward(const int16_t* residual, int residual_stride, int32_t* coeff,
                             int qindex, int tx_size, int tx_type, uint64_t* energy);
int cusv1_b1_vendor_quant_inv(const int32_t* coeff, int32_t* qcoeff, int32_t* dqcoeff,
                               int qindex, int tx_size, int tx_type, uint16_t* eob,
                               uint32_t lambda);
void cusv1_b1_vendor_inv(const uint8_t* pred, uint8_t* rec, int stride,
                           const int32_t* dqcoeff, uint32_t eob, int tx_size, int tx_type);
uint64_t cusv1_b1_vendor_coeff_bits(const int32_t* qcoeff, uint16_t eob, int tx_size,
                                     int tx_type, int mode, int txb_skip_ctx,
                                     int dc_sign_ctx);
}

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
    if (!f.good()) std::exit(2);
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

int txSizeEnum(int B) {
    return B == 8 ? 1 : B == 16 ? 2 : B == 32 ? 3 : 4;
}
}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    GateState gate = readGate();
    const int qindex = 100;
    const std::uint32_t lambda = pipeline::rdliteLambda(qindex);
    cusv1_b1_stage_init(qindex);
    std::printf("intra_stage_vendor_v1 %d %u\n", qindex, lambda);
    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);

    int emitted = 0;
    for (int S : {4, 8, 16, 32}) {
        const int B = 2 * S;
        const int grid = 64 / B;
        const int nb = grid * grid;
        const std::vector<int>& modes = gate.modes[S];
        const std::vector<int>& reconY = gate.reconY[S];
        if ((int)modes.size() != nb * 3 || (int)reconY.size() != 4096) return 3;
        int zord[64] = {0};
        int zn = 0;
        zorder(grid, 0, 0, grid, zord, &zn);
        int zpos[64] = {0};
        for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
        std::uint8_t walkRecon[64 * 64] = {0};
        pipeline::RdliteFrameCtx rctx;
        pipeline::initRdliteFrameCtx(&rctx, qindex);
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
            if ((int)d.mode != modes[bidx * 3]) {
                std::fprintf(stderr, "port mode %d != gate mode %d at S=%d bidx=%d\n", (int)d.mode,
                             modes[bidx * 3], S, bidx);
                return 4;
            }
            std::uint8_t pred[64 * 64];
            std::memset(pred, 0, sizeof(pred));
            intra::buildIntraPredictors(pred, B, d.mode, d.angleDelta, B, B, aboveLeft, above,
                                         nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[64 * 64];
            for (int i = 0; i < B * B; ++i)
                residual[i] = static_cast<std::int16_t>(static_cast<int>(srcBlk[i]) -
                                                         static_cast<int>(pred[i]));
            const int ts = txSizeEnum(B);
            const int tt = static_cast<int>(d.txType);
            std::int32_t vcoeff[64 * 64] = {0};
            std::int32_t vquantIn[1024] = {0};
            std::int32_t vq[64 * 64] = {0};
            std::int32_t vdq[64 * 64] = {0};
            std::uint64_t energy = 0;
            std::uint16_t eob = 0;
            const int fwdRc = cusv1_b1_vendor_forward(residual, B, vcoeff, qindex, ts, tt, &energy);
            const int32_t* quantIn = vcoeff;
            if (B == 64) {
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) vquantIn[r * 32 + c] = vcoeff[r * 64 + c];
                quantIn = vquantIn;
            }
            const int quantRc = cusv1_b1_vendor_quant_inv(quantIn, vq, vdq, qindex, ts, tt, &eob,
                                                          lambda);
            if (fwdRc != 0 || quantRc != 0) {
                std::fprintf(stderr, "vendor stage rc fwd=%d quant=%d at S=%d bidx=%d\n", fwdRc,
                             quantRc, S, bidx);
                return 5;
            }
            std::uint8_t vrec[64 * 64];
            std::memset(vrec, 0, sizeof(vrec));
            cusv1_b1_vendor_inv(pred, vrec, B, vdq, eob, ts, tt);
            const int nCoeff = (B == 64) ? 1024 : B * B;
            const uint64_t coeffBits = cusv1_b1_vendor_coeff_bits(vq, eob, ts, tt, (int)d.mode, 0, 0);
            std::printf("stage %d %d %d %d %d %d %d %d %u %u %u %u %u %u %llu\n", S, bidx, bx, by,
                        (int)d.mode, d.angleDelta, ts, tt, (unsigned)eob,
                        fnv32(vcoeff, (std::size_t)B * B * sizeof(std::int32_t)),
                        fnv32(vq, (std::size_t)nCoeff * sizeof(std::int32_t)),
                        fnv32(vdq, (std::size_t)nCoeff * sizeof(std::int32_t)),
                        fnv32(pred, (std::size_t)B * B),
                        fnv32(vrec, (std::size_t)B * B),
                        (unsigned long long)coeffBits);
            ++emitted;
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    walkRecon[(py + y) * 64 + px + x] = static_cast<std::uint8_t>(reconY[(py + y) * 64 + px + x]);
        }
    }
    std::fprintf(stderr, "stage_rows=%d\n", emitted);
    return 0;
}
