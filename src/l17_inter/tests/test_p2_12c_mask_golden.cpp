// P2-12c2: the compiled-SVT DIFFWTD mask_type selection oracle
// (pick_interinter_seg, the DIFFWTD arm of pick_interinter_mask).
//
// Reference: enc_inter_prediction.c:540-584 (pick_interinter_seg) over the
// reference mask builders (inter_prediction.c:71-169), svt_av1_wedge_sse_
// from_residuals (:2468-2477) and model_rd_with_curvfit (:316-361). The rows
// `pi_seg` (tools/golden_gen/expected_rdo.txt Section 18) are emitted by
// tools/golden_gen/main_rdo.c against the verbatim extracts compiled into
// golden_rdo; this file reconstructs the same closed-form fixture and replays
// through the port's l17 dispatcher `pickInterinterMask` with a DIFFWTD
// compound (the port routes DIFFWTD to pickInterinterSeg).
//
// Scope: use_rate 0/1 at 64x64 (DIFFWTD is the only masked compound type at
// 64x64), 32x32, 16x16, 32x8 and 8x8, with both the normal (DIFFWTD_38) and
// inverse (DIFFWTD_38_INV) target fixtures; every row pins the chosen
// mask_type against the compiled-SVT output and checks the echoed fixture
// checksums. The WEDGE arm (pick_interinter_wedge -> pick_wedge, whose
// precomputed wedge-mask family is ~700 lines of tables) is NOT extracted;
// wedge selection remains covered by the l17 fixed-sign transcription test
// and the l7 writer / G2 cmp rows at 32x32/8x8 (named deviation).
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "inter_prediction.h"

namespace {

struct Golden {
    std::vector<std::string> lines;
    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f.good()) return false;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::istringstream is(text);
        std::string line;
        while (std::getline(is, line)) {
            if (!line.empty()) lines.push_back(line);
        }
        return true;
    }
};

std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return (std::int64_t)std::strtoll(t[i].c_str(), nullptr, 10);
}

// Identical to piSegFixture in tools/golden_gen/main_rdo.c Section 18.
void piSegFixture(int c, int bsize, int inv, std::uint8_t* p0, std::uint8_t* p1, std::int16_t* res1,
                  std::int16_t* diff10, std::int64_t* sumP0, std::int64_t* sumP1,
                  std::int64_t* sumRes1, std::int64_t* sumDiff10) {
    const int bw = inter::kBlockSizeWide[bsize];
    const int bh = inter::kBlockSizeHigh[bsize];
    const int n = bw * bh;
    std::int64_t s0 = 0, s1 = 0, sr = 0, sd = 0;
    for (int i = 0; i < n; ++i) {
        const int p0v = (i * 7 + c * 13 + 3) & 255;
        const int dd = ((i * 5 + c * 11) % 241) - 120;
        int p1v = p0v + dd;
        if (p1v < 0) p1v = 0;
        if (p1v > 255) p1v = 255;
        p0[i] = (std::uint8_t)p0v;
        p1[i] = (std::uint8_t)p1v;
        int diff = p0v - p1v;
        if (diff < 0) diff = -diff;
        int m = 38 + diff / inter::kDiffFactor;
        if (m > inter::kAomBlendA64MaxAlpha) m = inter::kAomBlendA64MaxAlpha;
        const int target = inv
                               ? (((inter::kAomBlendA64MaxAlpha - m) * p0v + m * p1v + 32) >> 6)
                               : ((m * p0v + (inter::kAomBlendA64MaxAlpha - m) * p1v + 32) >> 6);
        const int noise = ((i * 3 + c * 5) % 5) - 2;
        res1[i] = (std::int16_t)(target - p1v + noise);
        diff10[i] = (std::int16_t)(p1v - p0v);
        s0 += p0[i];
        s1 += p1[i];
        sr += res1[i];
        sd += diff10[i];
    }
    *sumP0 = s0;
    *sumP1 = s1;
    *sumRes1 = sr;
    *sumDiff10 = sd;
}

}  // namespace

TEST_CASE("golden pi_seg: DIFFWTD mask_type selection matches compiled SVT C") {
    Golden g;
    REQUIRE(g.load(REPO_ROOT "/tools/golden_gen/expected_rdo.txt"));
    int rows = 0;
    for (const std::string& line : g.lines) {
        std::istringstream is(line);
        std::vector<std::string> t;
        std::string s;
        while (is >> s) t.push_back(s);
        if (t.empty() || t[0] != "pi_seg") continue;
        REQUIRE(t.size() == 14);
        const int c = (int)tokI(t, 1);
        const int bsize = (int)tokI(t, 2);
        const int bw = (int)tokI(t, 3);
        const int bh = (int)tokI(t, 4);
        const int useRate = (int)tokI(t, 5);
        const int quantizer = (int)tokI(t, 6);
        const int fullLambda = (int)tokI(t, 7);
        const int inv = (int)tokI(t, 8);
        const std::int64_t sumP0 = tokI(t, 9);
        const std::int64_t sumP1 = tokI(t, 10);
        const std::int64_t sumRes1 = tokI(t, 11);
        const std::int64_t sumDiff10 = tokI(t, 12);
        const int wantMaskType = (int)tokI(t, 13);
        CHECK_EQ(c, rows);
        CHECK(bsize >= 0);
        CHECK(bsize < 22);
        CHECK((int)inter::kBlockSizeWide[bsize] == bw);
        CHECK((int)inter::kBlockSizeHigh[bsize] == bh);
        CHECK(inv >= 0);
        CHECK(inv <= 1);
        CHECK(useRate >= 0);
        CHECK(useRate <= 1);

        std::uint8_t p0[4096], p1[4096];
        std::int16_t res1[4096], diff10[4096];
        std::int64_t gotS0 = 0, gotS1 = 0, gotSr = 0, gotSd = 0;
        piSegFixture(c, bsize, inv, p0, p1, res1, diff10, &gotS0, &gotS1, &gotSr, &gotSd);
        // The echoed checksums guard the fixture transcription: a wrong copy
        // fails here before the output compare.
        CHECK_EQ(gotS0, sumP0);
        CHECK_EQ(gotS1, sumP1);
        CHECK_EQ(gotSr, sumRes1);
        CHECK_EQ(gotSd, sumDiff10);

        inter::WedgePickCtx ctx{};
        ctx.hbdMd = 0;
        ctx.fullLambdaMd[0] = (std::uint32_t)fullLambda;
        ctx.fullLambdaMd[1] = 0;
        ctx.useRate = (std::uint8_t)useRate;
        ctx.useRdModel = 0;
        ctx.quantizer = (std::int16_t)quantizer;
        ctx.blkOrgX = 0;
        ctx.blkOrgY = 0;
        inter::InterInterCompoundData comp{};
        comp.type = inter::CompoundDiffwtd;
        // Replay through the l17 dispatcher: DIFFWTD routes to
        // pickInterinterSeg (the reference pick_interinter_mask DIFFWTD arm).
        inter::pickInterinterMask(ctx, &comp, bsize, p0, p1, res1, diff10, p0, bw);
        CHECK_EQ((int)comp.maskType, wantMaskType);
        ++rows;
    }
    REQUIRE(rows == 10);
}
