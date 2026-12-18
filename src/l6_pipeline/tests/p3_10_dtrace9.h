// P3-10: the full-RD decision pins (expected_rdo.txt Section 19 "dtrace9").
//
// The switched inter decision runs MDS1..MDS3 (fullLoopCore with the real
// l3/l16 leaves + TXS) and productFullModeDecision over the P2 candidate set.
// The compiled-SVT G2 generator cannot run that chain (svt_rdo_gen has no
// full_loop_core / product_full_mode_decision), so the dtrace9 rows are
// measured pins: the chosen candidate, its full_cost / total_rate / full_dist,
// the skip / TX depth / TX type / carry state, the per-TU EOB / quant-DC
// arrays, the FNV-1a recon digests and the per-candidate full + fast costs are
// measured on the port driver and emitted by tools/golden_gen/main_rdo.c.
// These helpers let the driver tests replay the rows against the live driver
// (and dump a fresh row under P3_DTRACE9_DUMP=1 for regeneration).
//
// Row layout (space separated, all decimal unless noted):
//   dtrace9 case tag leaf nc lambda chosen fastChosen fullCost totalRate
//           fullDist skip txDepth txTypeY txTypeUv hasCoeff cntNz
//           reconY reconU reconV                       (16-hex-digit digests)
//           eobY[16] eobU[4] eobV[4]
//           qdcY[16] qdcU[4] qdcV[4]
//           fullCost[0..nc-1] fastCost[0..nc-1]
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "inter_decision.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace p310 {

struct Dtrace9Row {
    int caseIdx = -1;
    std::string tag;
    int leaf = 0;
    std::uint32_t nc = 0;
    std::uint32_t lambda = 0;
    std::uint32_t chosen = 0;
    std::uint32_t fastChosen = 0;
    std::uint64_t fullCost = 0;
    std::uint64_t totalRate = 0;
    std::uint64_t fullDist = 0;
    int skip = 0, txDepth = 0, txTypeY = 0, txTypeUv = 0, hasCoeff = 0, cntNz = 0;
    std::uint64_t reconY = 0, reconU = 0, reconV = 0;
    std::int32_t eobY[16]{}, eobU[4]{}, eobV[4]{};
    std::int32_t qdcY[16]{}, qdcU[4]{}, qdcV[4]{};
    std::vector<std::uint64_t> fullCosts, fastCosts;
};

inline std::uint64_t fnvPlane9(const std::uint8_t* p, int w, int h, int stride) {
    std::uint64_t hsh = 1469598103934665603ULL;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            hsh ^= (std::uint64_t)p[y * stride + x];
            hsh *= 1099511628211ULL;
        }
    }
    return hsh & 0x3FFFFFFFFFFFFFFFULL;
}

inline std::uint32_t firstMinFull(const pipeline::InterDecisionTrace& t) {
    std::uint32_t best = 0;
    for (std::uint32_t i = 1; i < t.numCands; ++i) {
        if (t.cands[i].fullCost < t.cands[best].fullCost) best = i;
    }
    return best;
}

inline std::uint32_t firstMinFast(const pipeline::InterDecisionTrace& t) {
    std::uint32_t best = 0;
    for (std::uint32_t i = 1; i < t.numCands; ++i) {
        if (t.cands[i].fastCost < t.cands[best].fastCost) best = i;
    }
    return best;
}

inline std::vector<Dtrace9Row> loadDtrace9Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream f(path, std::ios::binary);
    std::vector<Dtrace9Row> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("dtrace9 ", 0) != 0) continue;
        std::istringstream ss(line);
        std::string tag;
        Dtrace9Row r;
        ss >> tag >> r.caseIdx >> r.tag >> r.leaf >> r.nc >> r.lambda >> r.chosen >> r.fastChosen >>
            r.fullCost >> r.totalRate >> r.fullDist >> r.skip >> r.txDepth >> r.txTypeY >> r.txTypeUv >>
            r.hasCoeff >> r.cntNz >> std::hex >> r.reconY >> r.reconU >> r.reconV >> std::dec;
        if (!ss) continue;
        for (int i = 0; i < 16; ++i) ss >> r.eobY[i];
        for (int i = 0; i < 4; ++i) ss >> r.eobU[i];
        for (int i = 0; i < 4; ++i) ss >> r.eobV[i];
        for (int i = 0; i < 16; ++i) ss >> r.qdcY[i];
        for (int i = 0; i < 4; ++i) ss >> r.qdcU[i];
        for (int i = 0; i < 4; ++i) ss >> r.qdcV[i];
        r.fullCosts.resize(r.nc);
        r.fastCosts.resize(r.nc);
        for (std::uint32_t i = 0; i < r.nc; ++i) ss >> r.fullCosts[i];
        for (std::uint32_t i = 0; i < r.nc; ++i) ss >> r.fastCosts[i];
        if (ss) rows.push_back(r);
    }
    return rows;
}

inline bool dumpRequested() {
    char* v = nullptr;
    size_t n = 0;
    _dupenv_s(&v, &n, "P3_DTRACE9_DUMP");
    const bool on = v != nullptr && n > 1;
    free(v);
    return on;
}

inline void dumpDtrace9(int caseIdx, const char* tag, int leaf, const pipeline::InterDecisionTrace& t) {
    std::printf("dtrace9 %d %s %d %u %u %u %u %llu %llu %llu %d %d %d %d %d %d %016llx %016llx %016llx",
                caseIdx, tag, leaf, t.numCands, 33847u, t.chosenIndex, firstMinFast(t),
                (unsigned long long)t.chosenCost, (unsigned long long)t.totalRate,
                (unsigned long long)t.fullDist, (int)t.skip, (int)t.txDepth, (int)t.txTypeY,
                (int)t.txTypeUv, (int)t.blockHasCoeff, (int)t.cntNzCoeff,
                (unsigned long long)t.reconHashY, (unsigned long long)t.reconHashU,
                (unsigned long long)t.reconHashV);
    for (int i = 0; i < 16; ++i) std::printf(" %d", (int)t.eobY[i]);
    for (int i = 0; i < 4; ++i) std::printf(" %d", (int)t.eobU[i]);
    for (int i = 0; i < 4; ++i) std::printf(" %d", (int)t.eobV[i]);
    for (int i = 0; i < 16; ++i) std::printf(" %d", (int)t.quantDcY[i]);
    for (int i = 0; i < 4; ++i) std::printf(" %d", (int)t.quantDcU[i]);
    for (int i = 0; i < 4; ++i) std::printf(" %d", (int)t.quantDcV[i]);
    for (std::uint32_t i = 0; i < t.numCands; ++i)
        std::printf(" %llu", (unsigned long long)t.cands[i].fullCost);
    for (std::uint32_t i = 0; i < t.numCands; ++i)
        std::printf(" %llu", (unsigned long long)t.cands[i].fastCost);
    std::printf("\n");
}

}  // namespace p310

// Driver-test check: in dump mode emit the row; otherwise find the pinned row
// by case index and verify the full-RD trace against it (plus the derived
// strict-< first-min full-cost invariant).
#define DT9_CHECK(c_, tg_, lf_, tr_)                                                                         \
    do {                                                                                                     \
        if (p310::dumpRequested()) {                                                                         \
            p310::dumpDtrace9((c_), (tg_), (lf_), (tr_));                                                    \
        } else {                                                                                             \
            const std::vector<p310::Dtrace9Row> dt9Rows = p310::loadDtrace9Rows();                          \
            const p310::Dtrace9Row* dt9Row = nullptr;                                                        \
            for (const auto& rr : dt9Rows)                                                                   \
                if (rr.caseIdx == (c_)) dt9Row = &rr;                                                        \
            REQUIRE_MESSAGE(dt9Row != nullptr, "dtrace9 case " << (c_) << " missing");                      \
            const p310::Dtrace9Row& rr = *dt9Row;                                                            \
            const pipeline::InterDecisionTrace& tt = (tr_);                                                  \
            CHECK_MESSAGE(rr.tag == (tg_), "dtrace9 tag " << rr.tag << " vs " << (tg_));                     \
            CHECK_MESSAGE(rr.leaf == (lf_), "dtrace9 leaf " << rr.leaf << " vs " << (lf_));                  \
            CHECK_MESSAGE(rr.nc == tt.numCands, "dtrace9 nc " << rr.nc << " vs " << tt.numCands);            \
            CHECK_MESSAGE(tt.fullRdValid == 1, "dtrace9 fullRdValid");                                       \
            CHECK_MESSAGE(tt.chosenIndex == rr.chosen, "dtrace9 chosen " << tt.chosenIndex << " vs "         \
                                                                    << rr.chosen);                           \
            CHECK_MESSAGE(tt.chosenCost == rr.fullCost, "dtrace9 fullCost " << tt.chosenCost << " vs "       \
                                                                      << rr.fullCost);                       \
            CHECK_MESSAGE(tt.totalRate == rr.totalRate, "dtrace9 totalRate");                                \
            CHECK_MESSAGE(tt.fullDist == rr.fullDist, "dtrace9 fullDist");                                   \
            CHECK_MESSAGE((int)tt.txDepth == rr.txDepth, "dtrace9 txDepth");                                 \
            CHECK_MESSAGE((int)tt.skip == rr.skip, "dtrace9 skip");                                          \
            CHECK_MESSAGE((int)tt.txTypeY == rr.txTypeY, "dtrace9 txTypeY");                                 \
            CHECK_MESSAGE((int)tt.txTypeUv == rr.txTypeUv, "dtrace9 txTypeUv");                              \
            CHECK_MESSAGE((int)tt.blockHasCoeff == rr.hasCoeff, "dtrace9 hasCoeff");                         \
            CHECK_MESSAGE((int)tt.cntNzCoeff == rr.cntNz, "dtrace9 cntNz");                                  \
            CHECK_MESSAGE(tt.reconHashY == rr.reconY, "dtrace9 reconY");                                     \
            CHECK_MESSAGE(tt.reconHashU == rr.reconU, "dtrace9 reconU");                                     \
            CHECK_MESSAGE(tt.reconHashV == rr.reconV, "dtrace9 reconV");                                     \
            for (int i = 0; i < 16; ++i) {                                                                    \
                CHECK_MESSAGE((int)tt.eobY[i] == rr.eobY[i], "dtrace9 eobY " << i);                          \
                CHECK_MESSAGE((int)tt.quantDcY[i] == rr.qdcY[i], "dtrace9 qdcY " << i);                      \
            }                                                                                                \
            for (int i = 0; i < 4; ++i) {                                                                     \
                CHECK_MESSAGE((int)tt.eobU[i] == rr.eobU[i], "dtrace9 eobU " << i);                          \
                CHECK_MESSAGE((int)tt.eobV[i] == rr.eobV[i], "dtrace9 eobV " << i);                          \
                CHECK_MESSAGE((int)tt.quantDcU[i] == rr.qdcU[i], "dtrace9 qdcU " << i);                      \
                CHECK_MESSAGE((int)tt.quantDcV[i] == rr.qdcV[i], "dtrace9 qdcV " << i);                      \
            }                                                                                                \
            for (std::uint32_t i = 0; i < rr.nc && i < tt.numCands; ++i) {                                   \
                CHECK_MESSAGE(tt.cands[i].fullCost == rr.fullCosts[i], "dtrace9 cand " << i << " fullCost"); \
                CHECK_MESSAGE(tt.cands[i].fastCost == rr.fastCosts[i], "dtrace9 cand " << i << " fastCost"); \
            }                                                                                                \
            CHECK_MESSAGE(p310::firstMinFast(tt) == rr.fastChosen, "dtrace9 fastChosen");                    \
            CHECK_MESSAGE(p310::firstMinFull(tt) == tt.chosenIndex, "dtrace9 full argmin");                  \
            CHECK_MESSAGE(tt.chosenCost == tt.cands[tt.chosenIndex].fullCost, "dtrace9 chosen fullCost");    \
        }                                                                                                    \
    } while (0)
