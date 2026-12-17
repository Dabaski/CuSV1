// P2-12c: the default uni-directional comp-ref CDF / rate rows of the
// expected_rdo Section 16 oracle replayed through the REAL port default path:
// l7_entropy::initDefaultInterFrameContext (the default table) ->
// pipeline::buildDefaultInterRateTables (the l6 bridge that copies the inter
// families into the l16 FcSyntaxCdfs and runs initFrameRateTables).
//
// Reference: cabac_context_model.c:453-457 default_uni_comp_ref_cdf is
// [UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1][CDF_SIZE(2)] = [3][3][3];
// definitions.h:1409 UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4.
// Before P2-12c rate_est.h:226 / rdo_shims.h:334 carried UNIDIR_COMP_REFS = 2,
// so the l16 uni_comp_ref_cdf/uniCompRefFacBits tables had ONE column while
// the l7 default table has THREE - the bridge's copyFamily memcpy only copied
// the first 9 of 27 elements and estimateRefFrameTypeBits's [1]/[2] reads
// aliased into compRefFacBits. Every row here fails on that state.
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4005)
#include <inter_symbols.h>
#include "inter_rate_bridge.h"
#pragma warning(pop)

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

std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return (std::int64_t)std::strtoll(t[i].c_str(), nullptr, 10);
}

std::vector<std::vector<std::string>> loadSection16(const char* tag) {
    std::ifstream in(std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt");
    REQUIRE(in.good());
    std::vector<std::vector<std::string>> rows;
    std::string line;
    const std::string prefix = tag;
    while (std::getline(in, line)) {
        if (line.rfind(prefix, 0) == 0) rows.push_back(tokens(line));
    }
    return rows;
}

}  // namespace

TEST_CASE("P2-12c bridge: default uni-dir comp-ref CDF and derived rate tables match compiled SVT C") {
    using namespace l16_rdo;
    const auto cdfRows = loadSection16("uni_dflt_cdf ");
    const auto crtCdfRows = loadSection16("uni_crt_dflt ");
    const auto rateRows = loadSection16("uni_dflt_rate ");
    const auto crtRateRows = loadSection16("uni_crt_rate ");
    REQUIRE(cdfRows.size() == 3);
    REQUIRE(crtCdfRows.size() == 5);
    REQUIRE(rateRows.size() == 3);
    REQUIRE(crtRateRows.size() == 5);

    // 1. The l7 default table (the A5E extract) vs the compiled-SVT extract.
    entropy::InterFc ifc;
    std::memset(&ifc, 0xAA, sizeof(ifc));
    entropy::initDefaultInterFrameContext(&ifc);
    REQUIRE(UNIDIR_COMP_REFS == 4);
    REQUIRE(UNI_COMP_REF_CONTEXTS == 3);
    for (int i = 0; i < UNI_COMP_REF_CONTEXTS; ++i) {
        const auto& t = cdfRows[(std::size_t)i];
        REQUIRE(t.size() == 11);
        CHECK_EQ((int)tokI(t, 1), i);
        for (int j = 0; j < UNIDIR_COMP_REFS - 1; ++j)
            for (int k = 0; k < CDF_SIZE(2); ++k)
                CHECK_EQ((std::int64_t)ifc.uni_comp_ref_cdf[i][j][k], tokI(t, (std::size_t)(2 + j * 3 + k)));
    }
    for (int i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i) {
        const auto& t = crtCdfRows[(std::size_t)i];
        REQUIRE(t.size() == 5);
        CHECK_EQ((int)tokI(t, 1), i);
        for (int k = 0; k < CDF_SIZE(2); ++k)
            CHECK_EQ((std::int64_t)ifc.comp_ref_type_cdf[i][k], tokI(t, (std::size_t)(2 + k)));
    }

    // 2. The bridge's derived rate tables vs the compiled-SVT rate rows.
    // InterRateTables carries the full MdRateEstimationContext; the test
    // thread stack is the 1 MB default, so it lives on the heap (the bridge
    // itself already heap-allocates its three CDF aggregates).
    std::unique_ptr<pipeline::InterRateTables> sp(new pipeline::InterRateTables());
    pipeline::InterRateTables& tables = *sp;
    std::memset(&tables, 0xAA, sizeof(tables));
    pipeline::buildDefaultInterRateTables(&tables, 100, 0);
    for (int i = 0; i < UNI_COMP_REF_CONTEXTS; ++i) {
        const auto& t = rateRows[(std::size_t)i];
        REQUIRE(t.size() == 8);
        CHECK_EQ((int)tokI(t, 1), i);
        for (int j = 0; j < UNIDIR_COMP_REFS - 1; ++j)
            for (int k = 0; k < 2; ++k)
                CHECK_EQ((std::int64_t)tables.me.uniCompRefFacBits[i][j][k],
                         tokI(t, (std::size_t)(2 + j * 2 + k)));
    }
    for (int i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i) {
        const auto& t = crtRateRows[(std::size_t)i];
        REQUIRE(t.size() == 4);
        CHECK_EQ((int)tokI(t, 1), i);
        for (int k = 0; k < 2; ++k)
            CHECK_EQ((std::int64_t)tables.me.compRefTypeFacBits[i][k], tokI(t, (std::size_t)(2 + k)));
    }
}
