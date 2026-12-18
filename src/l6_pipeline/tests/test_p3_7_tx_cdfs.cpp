// P3-7: the real default tx_size_cdf / txfm_partition_cdf families.
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 14 tag tx_cdf (4 rows,
// emitted by golden_p3rd's emit_tx_cdf from the reference default tables
// mechanically extracted verbatim from cabac_context_model.c:587-592 and
// :666-671 into tools/golden_gen/tx_cdfs_ref.inc by
// tools/extract_tx_cdfs.ps1; no hand-transcribed values):
//   row 0: reference default_txfm_partition_cdf[21][CDF_SIZE(2)] bytes;
//   row 1: reference default_tx_size_cdf[4][3][CDF_SIZE(3)] bytes;
//   row 2: derived tx_size_fac_bits[4][3][3] via the reference
//          svt_aom_get_syntax_rate_from_cdf (md_rate_estimation.c:228-232);
//   row 3: derived txfm_partition_fac_bits[21][2] (:234-236).
// Each row is <case> <tableId> <count> <fnv1a64 hash masked to 62 bits>.
//
// Replay path: entropy::initDefaultInterFrameContext (l7 InterFc families ->
// the port tables) and pipeline::buildDefaultInterRateTables (the l6 bridge
// copies the l7 InterFc families into the l16_rdo FcSyntaxCdfs and runs
// initFrameRateTables, which derives txSizeFacBits / txfmPartitionFacBits).
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4005)
#include <entropy.h>
#include <inter_symbols.h>
#include "inter_rate_bridge.h"
#pragma warning(pop)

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

Rows gRows;
bool gRowsLoaded = [] {
    gRows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt");
    return true;
}();

// Same FNV-1a 64 / 62-bit mask as main_p3rd.c tx_cdf_fnv1a64.
std::uint64_t hashBytes(const void* data, std::size_t n) {
    const unsigned char* p = static_cast<const unsigned char*>(data);
    std::uint64_t h = 1469598103934665603ULL;
    for (std::size_t i = 0; i < n; ++i) {
        h ^= static_cast<std::uint64_t>(p[i]);
        h *= 1099511628211ULL;
    }
    return h & 0x3FFFFFFFFFFFFFFFULL;
}

}  // namespace

TEST_CASE("P3-7 InterFc default tx CDF tables match the reference bytes") {
    REQUIRE(gRowsLoaded);
    REQUIRE(gRows.byTag.count("tx_cdf") == 1);
    const auto& rows = gRows.byTag["tx_cdf"];
    REQUIRE(rows.size() == 4);
    entropy::InterFc fc;
    std::memset(&fc, 0, sizeof(fc));
    entropy::initDefaultInterFrameContext(&fc);

    // Row 0: txfm_partition_cdf[21][CDF_SIZE(2)] (21 rows, 63 AomCdfProb).
    CHECK(rows[0][0] == 0);
    CHECK(rows[0][1] == 0);
    CHECK(rows[0][2] == 21);
    CHECK(rows[0][2] == entropy::kTxFmPartitionContexts);
    CHECK(static_cast<long long>(hashBytes(fc.txfm_partition_cdf, sizeof(fc.txfm_partition_cdf))) == rows[0][3]);

    // Row 1: tx_size_cdf[4][3][CDF_SIZE(3)] (12 rows, 48 AomCdfProb).
    CHECK(rows[1][0] == 1);
    CHECK(rows[1][1] == 1);
    CHECK(rows[1][2] == 12);
    CHECK(rows[1][2] == entropy::kMaxTxCats * entropy::kTxSizeContexts);
    CHECK(static_cast<long long>(hashBytes(fc.tx_size_cdf, sizeof(fc.tx_size_cdf))) == rows[1][3]);

    // Readable pins straight from the reference extract
    // (cabac_context_model.c:588/667/668/670): AOM_CDF2(28581),
    // AOM_CDF2(19968), AOM_CDF3(12272, 30172), AOM_CDF3(16803, 22759).
    CHECK(fc.txfm_partition_cdf[0][0] == static_cast<entropy::AomCdfProb>(32768 - 28581));
    CHECK(fc.txfm_partition_cdf[0][1] == 0);
    CHECK(fc.txfm_partition_cdf[20][0] == static_cast<entropy::AomCdfProb>(32768 - 16088));
    CHECK(fc.tx_size_cdf[0][0][0] == static_cast<entropy::AomCdfProb>(32768 - 19968));
    CHECK(fc.tx_size_cdf[0][0][1] == 0);
    CHECK(fc.tx_size_cdf[0][0][2] == 0);  // AOM_CDF2 leaves the 4-slot row tail zero
    CHECK(fc.tx_size_cdf[0][2][0] == static_cast<entropy::AomCdfProb>(32768 - 24320));
    CHECK(fc.tx_size_cdf[1][0][0] == static_cast<entropy::AomCdfProb>(32768 - 12272));
    CHECK(fc.tx_size_cdf[1][0][1] == static_cast<entropy::AomCdfProb>(32768 - 30172));
    CHECK(fc.tx_size_cdf[1][0][2] == 0);
    CHECK(fc.tx_size_cdf[3][2][0] == static_cast<entropy::AomCdfProb>(32768 - 16803));
    CHECK(fc.tx_size_cdf[3][2][1] == static_cast<entropy::AomCdfProb>(32768 - 22759));
}

TEST_CASE("P3-7 bridge derives txSizeFacBits / txfmPartitionFacBits from the real defaults") {
    REQUIRE(gRowsLoaded);
    REQUIRE(gRows.byTag.count("tx_cdf") == 1);
    const auto& rows = gRows.byTag["tx_cdf"];
    REQUIRE(rows.size() == 4);
    // MdRateEstimationContext is large (~MBs); keep the carrier off the stack.
    std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
    std::memset(tables.get(), 0, sizeof(*tables));
    pipeline::buildDefaultInterRateTables(tables.get(), 100, 0);

    // Row 2: tx_size_fac_bits[4][3][3] = 36 int32 values (the CDF row has
    // CDF_SIZE(3)=4 slots, but the rate table has one cost per coded depth).
    CHECK(rows[2][0] == 2);
    CHECK(rows[2][1] == 2);
    CHECK(rows[2][2] == 36);
    CHECK(static_cast<long long>(hashBytes(tables->me.txSizeFacBits, sizeof(tables->me.txSizeFacBits))) ==
          rows[2][3]);
    // Row 3: txfm_partition_fac_bits[21][2] = 42 int32 values.
    CHECK(rows[3][0] == 3);
    CHECK(rows[3][1] == 3);
    CHECK(rows[3][2] == 42);
    CHECK(static_cast<long long>(
              hashBytes(tables->me.txfmPartitionFacBits, sizeof(tables->me.txfmPartitionFacBits))) ==
          rows[3][3]);

    // A derived-rate sanity pin: the CDF symbol costs are positive. Cat 0
    // (8x8) has only the AOM_CDF2 two-symbol rows, so its depth-2 cost stays 0
    // (never signalled); cats 1..3 use AOM_CDF3 and fill all three depths.
    // txfm_partition rows are all AOM_CDF2 (two positive costs).
    for (int cat = 0; cat < 4; ++cat) {
        for (int c = 0; c < 3; ++c) {
            CHECK(tables->me.txSizeFacBits[cat][c][0] > 0);
            CHECK(tables->me.txSizeFacBits[cat][c][1] > 0);
            if (cat == 0) {
                CHECK(tables->me.txSizeFacBits[cat][c][2] == 0);
            } else {
                CHECK(tables->me.txSizeFacBits[cat][c][2] > 0);
            }
        }
    }
    for (int c = 0; c < 21; ++c) {
        CHECK(tables->me.txfmPartitionFacBits[c][0] > 0);
        CHECK(tables->me.txfmPartitionFacBits[c][1] > 0);
    }
}
