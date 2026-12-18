// P3-3: compiled-SVT replay for the coding-loop context generation
// (svt_aom_coding_loop_context_generation, rd_cost.c:1475-1494, run through
// product_coding_loop_init_fast_loop, product_coding_loop.c:958-964) and the
// four mode-context getters (entropy_coding.c:983-1137) + neighbour ref
// counts (:1883-1908) + intra_mode_context (common_utils.c:134-148) +
// block_structures.h predicates.
//
// Oracle: tools/golden_gen/expected_p3rd.txt tag `ctxgen` (golden_p3rd,
// svt_p3rd_gen.c verbatim extracts; see extract_p3rd.ps1 / p3rd_shims.h).
// The replay builds the InterCtxXd neighbours (above/left InterBlockMi,
// mi[-miStride] = above, mi[-1] = left, neighborsRefCounts prior 0x50+i),
// runs the port wrapper with the same priors (tx_depth 2/2, contexts
// 0x51..0x55), and compares every written output + the mutated ref counts.
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "coding_loop_helpers.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

using namespace l16_rdo;

void fillBlock(InterBlockMi* mi, long long mode, long long ref0, long long ref1, long long skip, long long skipMode,
               long long intrabc) {
    mi->mode = static_cast<PredictionMode>(mode);
    mi->refFrame[0] = static_cast<MvReferenceFrame>(ref0);
    mi->refFrame[1] = static_cast<MvReferenceFrame>(ref1);
    mi->skip = static_cast<std::uint8_t>(skip & 1);
    mi->skipMode = static_cast<std::uint8_t>(skipMode & 1);
    mi->useIntrabc = static_cast<std::uint8_t>(intrabc & 1);
}

}  // namespace

TEST_CASE("P3-3 ctxgen rows replay product_coding_loop_init_fast_loop") {
    Rows rows;
    REQUIRE(rows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt"));
    auto it = rows.byTag.find("ctxgen");
    REQUIRE(it != rows.byTag.end());
    const auto& rs = it->second;
    REQUIRE(rs.size() == 24u);

    for (const auto& r : rs) {
        REQUIRE(r.size() == 41u);
        INFO("ctxgen case " << r[0]);

        InterBlockMi above, left, cur;
        std::memset(&above, 0, sizeof(above));
        std::memset(&left, 0, sizeof(left));
        std::memset(&cur, 0, sizeof(cur));
        fillBlock(&above, r[8], r[9], r[10], r[11], r[12], r[13]);
        fillBlock(&left, r[14], r[15], r[16], r[17], r[18], r[19]);
        fillBlock(&cur, r[20], r[21], r[22], r[23], r[24], r[25]);

        // xd.mi[-1] = left, xd.mi[-miStride] = above, xd.mi[0] = current.
        const InterBlockMi* miPtrs[9];
        for (int i = 0; i < 9; ++i) miPtrs[i] = &cur;
        miPtrs[1] = &above;
        miPtrs[3] = &left;
        miPtrs[4] = &cur;

        InterCtxXd xd;
        std::memset(&xd, 0, sizeof(xd));
        xd.mi = &miPtrs[4];
        xd.miStride = 3;
        xd.above_mbmi = &above;
        xd.left_mbmi = &left;
        xd.upAvailable = static_cast<std::int32_t>(r[6]);
        xd.leftAvailable = static_cast<std::int32_t>(r[7]);
        for (int i = 0; i < 8; ++i) xd.neighborsRefCounts[i] = static_cast<std::uint8_t>(0x50 + i);

        CodingLoopContextIn in;
        in.xd = &xd;
        in.sliceType = static_cast<std::int32_t>(r[1]);
        in.allowIntrabc = static_cast<std::uint8_t>(r[3]);
        in.shutFastRate = static_cast<std::uint8_t>(r[2]);
        in.approxInterRate = static_cast<std::uint8_t>(r[4]);
        in.updateSkipCoeffCtx = static_cast<std::uint8_t>(r[5]);

        pipeline::FastLoopInitState st;
        std::memset(&st, 0, sizeof(st));
        st.txDepth = 2;
        st.blkTxDepth = 2;
        st.context.intraLumaTopCtx = 0x51;
        st.context.intraLumaLeftCtx = 0x52;
        st.context.isInterCtx = 0x53;
        st.context.skipModeCtx = 0x54;
        st.context.skipCoeffCtx = 0x55;

        pipeline::productCodingLoopInitFastLoop(in, &st);

        CHECK(st.txDepth == static_cast<std::uint8_t>(r[26]));
        CHECK(st.blkTxDepth == static_cast<std::uint8_t>(r[27]));
        CHECK(st.context.intraLumaTopCtx == static_cast<std::uint8_t>(r[28]));
        CHECK(st.context.intraLumaLeftCtx == static_cast<std::uint8_t>(r[29]));
        CHECK(st.context.isInterCtx == static_cast<std::uint8_t>(r[30]));
        CHECK(st.context.skipModeCtx == static_cast<std::uint8_t>(r[31]));
        CHECK(st.context.skipCoeffCtx == static_cast<std::uint8_t>(r[32]));
        for (int i = 0; i < 8; ++i) {
            CHECK(xd.neighborsRefCounts[i] == static_cast<std::uint8_t>(r[33 + i]));
        }
    }
}

TEST_CASE("P3-3 ctxgen covers the gate matrix") {
    Rows rows;
    REQUIRE(rows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt"));
    const auto& rs = rows.byTag.at("ctxgen");
    REQUIRE(rs.size() == 24u);
    bool sawI = false, sawB = false, sawShut = false, sawIntrabc = false;
    bool sawApprox0 = false, sawApprox2 = false, sawUpdateOff = false;
    bool sawRefCounted = false, sawRefPreserved = false, sawSkip2 = false, sawSkipMode2 = false, sawIsInter3 = false;
    for (const auto& r : rs) {
        sawI = sawI || r[1] == 1;
        sawB = sawB || r[1] == 0;
        sawShut = sawShut || r[2] == 1;
        sawIntrabc = sawIntrabc || r[3] == 1;
        sawApprox0 = sawApprox0 || r[4] == 0;
        sawApprox2 = sawApprox2 || r[4] == 2;
        sawUpdateOff = sawUpdateOff || r[5] == 0;
        sawRefCounted = sawRefCounted || r[33] == 1 || r[34] == 1 || r[35] == 1 || r[36] == 1 || r[37] == 1 ||
                         r[38] == 1 || r[39] == 1 || r[40] == 1;
        sawRefPreserved = sawRefPreserved || r[33] == 0x50;
        sawSkip2 = sawSkip2 || r[32] == 2;
        sawSkipMode2 = sawSkipMode2 || r[31] == 2;
        sawIsInter3 = sawIsInter3 || r[30] == 3;
    }
    CHECK(sawI);
    CHECK(sawB);
    CHECK(sawShut);
    CHECK(sawIntrabc);
    CHECK(sawApprox0);
    CHECK(sawApprox2);
    CHECK(sawUpdateOff);
    CHECK(sawRefCounted);
    CHECK(sawRefPreserved);
    CHECK(sawSkip2);
    CHECK(sawSkipMode2);
    CHECK(sawIsInter3);
}
