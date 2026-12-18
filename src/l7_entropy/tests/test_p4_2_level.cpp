// P4-2: level derivation (entropy_coding.c:101-234).
//
// Replays the compiled-SVT oracle rows in tools/golden_gen/expected_p4lvl.txt
// against the l7_entropy port (doesLevelMatch + setBitstreamLevelTier). Row
// shape: <id> <maxW> <maxH> <fps> <explicitLevel> <major> <minor> <tier> <op>
// where explicitLevel is the reference static_config.level encoding (0 =
// derive, else major*10+minor) and op is the count of the 32 operating points
// that received the identical {level, tier} (must be 32).
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "header_symbols.h"

namespace {

struct LvlRow {
    std::string id;
    int w = 0;
    int h = 0;
    double fps = 0.0;
    int explicitLevel = 0;
    int major = 0;
    int minor = 0;
    int tier = 0;
    int op = 0;
};

std::vector<LvlRow> loadLvlRows() {
    std::ifstream in(REPO_ROOT "/tools/golden_gen/expected_p4lvl.txt");
    REQUIRE(in.good());
    std::vector<LvlRow> rows;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        LvlRow r;
        ss >> r.id >> r.w >> r.h >> r.fps >> r.explicitLevel >> r.major >> r.minor >> r.tier >> r.op;
        REQUIRE(!ss.fail());
        rows.push_back(r);
    }
    return rows;
}

}  // namespace

TEST_CASE("P4-2: level derivation matches the compiled-SVT oracle rows") {
    const std::vector<LvlRow> rows = loadLvlRows();
    REQUIRE(rows.size() == 52);
    for (const LvlRow& r : rows) {
        CAPTURE(r.id);
        CAPTURE(r.w);
        CAPTURE(r.h);
        CAPTURE(r.fps);
        CAPTURE(r.explicitLevel);
        entropy::HdrLevelScs scs{};
        scs.static_config.level = r.explicitLevel;
        scs.seq_header.max_frame_width = r.w;
        scs.seq_header.max_frame_height = r.h;
        scs.frame_rate = r.fps;
        entropy::setBitstreamLevelTier(&scs);
        CHECK(scs.level[0].major == r.major);
        CHECK(scs.level[0].minor == r.minor);
        CHECK(scs.seq_header.operating_point[0].seq_tier == r.tier);
        // Every one of the 32 operating points got the identical level + tier
        // (the reference loop over MAX_NUM_OPERATING_POINTS).
        int homogeneous = 0;
        for (int i = 0; i < HD_MAX_NUM_OPERATING_POINTS; ++i) {
            if (scs.level[i].major == scs.level[0].major && scs.level[i].minor == scs.level[0].minor &&
                scs.seq_header.operating_point[i].seq_tier == scs.seq_header.operating_point[0].seq_tier)
                ++homogeneous;
        }
        CHECK(homogeneous == r.op);
        CHECK(r.op == HD_MAX_NUM_OPERATING_POINTS);
        // The derived pair is a real AV1 seq_level_idx: 0..19 for levels
        // 2.0..6.3, and the default {9,3} fallback maps to 31.
        const int idx = entropy::hdMajorMinorToSeqLevelIdx(scs.level[0].major, scs.level[0].minor);
        if (scs.level[0].major == 9) {
            CHECK(idx == 31);
        } else {
            CHECK(scs.level[0].major >= 2);
            CHECK(scs.level[0].major <= 6);
            CHECK(idx >= 0);
            CHECK(idx <= 19);
        }
    }
}

TEST_CASE("P4-2: doesLevelMatch bounds (luma pels, display rate, dim multiplier)") {
    // 2.0 entry: 512x288 @30, dim_mult 4.
    CHECK(entropy::doesLevelMatch(512, 288, 30.0, 512, 288, 30.0, 4) == 1);
    CHECK(entropy::doesLevelMatch(513, 288, 30.0, 512, 288, 30.0, 4) == 0);
    CHECK(entropy::doesLevelMatch(512, 289, 30.0, 512, 288, 30.0, 4) == 0);
    CHECK(entropy::doesLevelMatch(512, 288, 30.001, 512, 288, 30.0, 4) == 0);
    // The dim-mult term alone: width 2048 = 512*4 passes luma (2049 pels) and
    // rate (61,470 <= 4,423,680); width 2049 fails only the dim-mult bound.
    CHECK(entropy::doesLevelMatch(2048, 1, 30.0, 512, 288, 30.0, 4) == 1);
    CHECK(entropy::doesLevelMatch(2049, 1, 30.0, 512, 288, 30.0, 4) == 0);
    // Height dim-mult term: 1 x 1152 = 288*4 passes; 1 x 1153 fails only the
    // dim-mult bound.
    CHECK(entropy::doesLevelMatch(1, 1152, 30.0, 512, 288, 30.0, 4) == 1);
    CHECK(entropy::doesLevelMatch(1, 1153, 30.0, 512, 288, 30.0, 4) == 0);
    // 6.2 entry: 8192x4352 @120, dim_mult 2.
    CHECK(entropy::doesLevelMatch(8192, 4352, 120.0, 8192, 4352, 120.0, 2) == 1);
    CHECK(entropy::doesLevelMatch(8192, 4352, 120.001, 8192, 4352, 120.0, 2) == 0);
    CHECK(entropy::doesLevelMatch(16384, 1, 30.0, 8192, 4352, 120.0, 2) == 1);
    CHECK(entropy::doesLevelMatch(16385, 1, 30.0, 8192, 4352, 120.0, 2) == 0);
}

TEST_CASE("P4-2: explicit static_config.level wins over dims/fps") {
    // The reference's `if (scs->static_config.level)` branch: explicit 4.0 on
    // a 64x64 frame, explicit 2.0 on 1280x720, and 6.3 (major > 3 -> tier 0).
    auto derive = [](int level, int w, int h, double fps, int* major, int* minor, int* tier) {
        entropy::HdrLevelScs scs{};
        scs.static_config.level = level;
        scs.seq_header.max_frame_width = w;
        scs.seq_header.max_frame_height = h;
        scs.frame_rate = fps;
        entropy::setBitstreamLevelTier(&scs);
        *major = scs.level[0].major;
        *minor = scs.level[0].minor;
        *tier = scs.seq_header.operating_point[0].seq_tier;
    };
    int ma = 0, mi = 0, ti = -1;
    derive(40, 64, 64, 30.0, &ma, &mi, &ti);
    CHECK(ma == 4);
    CHECK(mi == 0);
    CHECK(ti == 0);
    derive(20, 1280, 720, 60.0, &ma, &mi, &ti);
    CHECK(ma == 2);
    CHECK(mi == 0);
    derive(63, 64, 64, 30.0, &ma, &mi, &ti);
    CHECK(ma == 6);
    CHECK(mi == 3);
    CHECK(ti == 0);
}
