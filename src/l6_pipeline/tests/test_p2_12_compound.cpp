// P2-12a: the multi-reference + compound G2 replay (expected_rdo Section 15).
// Rows `refs` (12) and `cmp` (4) are emitted by tools/golden_gen/main_rdo.c
// emit_inter_refs_compound() against the compiled SVT reference and replayed
// here through the port's fast-cost / compound-rate path.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <pipeline.h>
#include "inter_decision.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::vector<std::string> tokens(const std::string& line) {
    std::istringstream is(line);
    std::vector<std::string> out;
    std::string t;
    while (is >> t) out.push_back(t);
    return out;
}

std::uint64_t tokU(const std::vector<std::string>& t, std::size_t i) {
    return (std::uint64_t)std::strtoull(t[i].c_str(), nullptr, 10);
}
std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return (std::int64_t)std::strtoll(t[i].c_str(), nullptr, 10);
}

// The expected_rdo Section 15 rows (the last two sections of the file).
std::vector<std::vector<std::string>> loadSection15(const char* tag) {
    std::ifstream in(std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt");
    REQUIRE(in.good());
    std::vector<std::vector<std::string>> rows;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind(tag, 0) == 0) rows.push_back(tokens(line));
    }
    return rows;
}

pipeline::InterP212Neighbor nb(const std::vector<std::string>& t, std::size_t i) {
    pipeline::InterP212Neighbor n{};
    n.avail = (int)tokI(t, i + 0);
    n.second = (int)tokI(t, i + 1);
    n.group = (int)tokI(t, i + 2);
    n.idx = (int)tokI(t, i + 3);
    n.rf0 = (int)tokI(t, i + 4);
    return n;
}

}  // namespace

TEST_CASE("P2-12a golden refs: 3-ref list estimate bits match compiled SVT C") {
    const auto rows = loadSection15("refs ");
    REQUIRE(rows.size() == 12);
    int ci = 0;
    for (const auto& t : rows) {
        REQUIRE(t.size() == 29);
        CHECK_EQ((int)tokI(t, 1), ci);
        pipeline::InterRefsTraceInput in{};
        in.above = nb(t, 4);
        in.left = nb(t, 9);
        for (int i = 0; i < 8; ++i) in.neighborsRefCounts[i] = (std::uint8_t)tokI(t, 15 + i);
        pipeline::InterRefsTraceOutput out{};
        pipeline::runInterRefsTrace(in, &out);
        CHECK_EQ(out.compRefType, (int)tokI(t, 14));
        for (int i = 0; i < 3; ++i) {
            CHECK_EQ(out.frameTypeBits[i], tokU(t, 23 + i));
            CHECK_EQ(out.framesNumBits[i], tokU(t, 26 + i));
        }
        ++ci;
    }
}

TEST_CASE("P2-12a golden cmp: compound fast cost + compound mode rate match compiled SVT C") {
    const auto rows = loadSection15("cmp ");
    REQUIRE(rows.size() == 6);
    int ci = 0;
    for (const auto& t : rows) {
        CHECK_EQ((int)tokI(t, 1), 12 + ci);
        REQUIRE(t.size() >= 45);
        pipeline::InterCompoundTraceInput in{};
        in.fullLambda = (std::uint32_t)tokU(t, 2);
        in.above = nb(t, 5);
        in.left = nb(t, 10);
        for (int i = 0; i < 8; ++i) in.neighborsRefCounts[i] = (std::uint8_t)tokI(t, 15 + i);
        in.enableMaskedCompound = (std::int32_t)tokI(t, 23);
        in.enableJntComp = (std::int32_t)tokI(t, 24);
        in.bsize = (std::int32_t)tokI(t, 25);
        for (int i = 0; i < 3; ++i) {
            in.modeCtx[i] = (std::int16_t)tokI(t, 26 + 2 * i);
            in.refMvCount[i] = (std::uint8_t)tokI(t, 27 + 2 * i);
        }
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 4; ++k) in.refMvWeight[i][k] = (std::int32_t)tokI(t, 32 + i * 4 + k);
        const std::uint32_t nc = (std::uint32_t)tokI(t, 44);
        REQUIRE(nc == (ci >= 4 ? 7u : 15u));
        REQUIRE(t.size() == 45 + nc * 15 + nc * 4);
        in.numCands = nc;
        std::size_t p = 45;
        for (std::uint32_t i = 0; i < nc; ++i, p += 15) {
            pipeline::InterCompoundCandInput& c = in.cands[i];
            c.mode = (std::int32_t)tokI(t, p + 0);
            c.refFrame[0] = (std::int32_t)tokI(t, p + 1);
            c.refFrame[1] = (std::int32_t)tokI(t, p + 2);
            c.mv[0] = (std::int32_t)tokI(t, p + 3);
            c.mv[1] = (std::int32_t)tokI(t, p + 4);
            c.predMv[0] = (std::int32_t)tokI(t, p + 5);
            c.predMv[1] = (std::int32_t)tokI(t, p + 6);
            c.drlIndex = (std::uint8_t)tokI(t, p + 7);
            c.compGroupIdx = (std::int32_t)tokI(t, p + 8);
            c.compoundIdx = (std::int32_t)tokI(t, p + 9);
            c.compoundType = (std::int32_t)tokI(t, p + 10);
            c.wedgeIdx = (std::int32_t)tokI(t, p + 11);
            c.maskType = (std::int32_t)tokI(t, p + 12);
            c.wedgeSign = (std::int32_t)tokI(t, p + 13);
            c.lumaFastDist = tokU(t, p + 14);
        }
        pipeline::InterCompoundTraceOutput out{};
        pipeline::runInterCompoundTrace(in, &out);
        REQUIRE(out.numCands == nc);
        std::size_t q = 45 + nc * 15;
        for (std::uint32_t i = 0; i < nc; ++i, q += 4) {
            CHECK_EQ(out.cands[i].fastCost, tokU(t, q + 0));
            CHECK_EQ(out.cands[i].fastLumaRate, tokU(t, q + 1));
            CHECK_EQ(out.cands[i].fastChromaRate, tokU(t, q + 2));
            CHECK_EQ(out.cands[i].compoundRate, (std::uint32_t)tokU(t, q + 3));
        }
        // Row case 16 is the P2-12b artifact-C frame-2 cell: the strict-<
        // first-min argmin over the fast costs selects candidate 2 (the
        // NEAREST_NEARESTMV compound AVERAGE candidate, cost 274676), which
        // the l19 artifact test pins together with the driver's trace.
        if (ci == 4) {
            std::uint32_t best = 0;
            for (std::uint32_t i = 1; i < nc; ++i)
                if (out.cands[i].fastCost < out.cands[best].fastCost) best = i;
            CHECK(best == 2u);
            CHECK_EQ(out.cands[2].fastCost, 274676ULL);
            CHECK_EQ(out.cands[2].compoundRate, 153u);
        }
        // Row case 17 is the P2-12d artifact-C2 frame-2 cell (masked frame-2
        // source): the group-1 DIFFWTD candidate 3 wins with lumaDist 0, and
        // its compoundRate is the compiled-SVT group-1 (comp_group_idx 1 +
        // diffwtd mask literal) rate.
        if (ci == 5) {
            std::uint32_t best = 0;
            for (std::uint32_t i = 1; i < nc; ++i)
                if (out.cands[i].fastCost < out.cands[best].fastCost) best = i;
            CHECK(best == 3u);
        }
        ++ci;
    }
}
