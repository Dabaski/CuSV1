// A3: the global-motion correspondence/RANSAC surface in global_me.cpp.
//
// Ports the two atomic functions from global_motion.c (the reference's
// gm_compute_correspondence gate and determine_gm_params) and the
// correspondence_from_mvs generalization (MV_64x64/32x32/16x16/8x8 +
// the !enable_me_8x8 / !enable_me_16x16 n_idx conversion).
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include "global_me.h"

namespace {

// A stub single-b64 ME window: PU slots 21..84 (8x8-PU indexing) each hold
// one candidate.
struct StubMeView {
    std::uint8_t totalMeCnt[85] = {0};
    motion::MeCandidate cand[85] = {};
    motion::Mv mv[85] = {};

    pipeline::GmMeView view() const {
        pipeline::GmMeView v{};
        v.totalMeCandidateIndex = totalMeCnt;
        v.meCandidateArray = cand;
        v.meMvArray = mv;
        v.rcMeAllowGm = nullptr;
        v.maxCand = 1;
        v.maxRefs = 1;
        v.maxL0 = 1;
        v.b64Size = 64;
        v.alignedWidth = 64;
        v.alignedHeight = 64;
        v.b64TotalCount = 1;
        return v;
    }
};

// Fill the stub with an 8x8-PU ME result set: candidate direction 0,
// ref0List 0, refIdxL0 0, MV (1, 1).
void fillStub(StubMeView& s) {
    for (int n = 0; n < 85; ++n) {
        s.totalMeCnt[n] = 1;
        s.cand[n].direction = 0;
        s.cand[n].ref0List = 0;
        s.cand[n].refIdxL0 = 0;
        s.mv[n].x = 1;
        s.mv[n].y = 1;
    }
}

}  // namespace

TEST_CASE("gm_compute_correspondence: MV_8x8 produces one correspondence per in-bounds PU") {
    StubMeView s;
    fillStub(s);
    const auto view = s.view();
    l17_inter::Correspondence out[64];
    const int n = pipeline::gmComputeCorrespondence(/* correspondenceMethod */ 3 /* MV_8x8 */, view, out);
    CHECK(n == 64);
    CHECK(out[0].x == 0);
    CHECK(out[0].y == 0);
    CHECK(out[0].rx == 1);
    CHECK(out[0].ry == 1);
    CHECK(out[63].x == 56);
    CHECK(out[63].y == 56);
    CHECK(out[63].rx == 57);
    CHECK(out[63].ry == 57);
}

TEST_CASE("gm_compute_correspondence: MV_16x16 produces one correspondence per in-bounds 16x16 block") {
    // 16x16: starting_n_idx = 5, block_size = 16, blocks_per_line = 4,
    // num_blocks_per_sb = 16. 4x4 blocks cover a 64x64 frame (1 b64).
    StubMeView s;
    fillStub(s);
    const auto view = s.view();
    l17_inter::Correspondence out[16];
    const int n = pipeline::gmComputeCorrespondence(/* correspondenceMethod */ 2 /* MV_16x16 */, view, out);
    CHECK(n == 16);
    CHECK(out[0].x == 0);
    CHECK(out[0].y == 0);
    CHECK(out[0].rx == 1);
    CHECK(out[0].ry == 1);
    CHECK(out[15].x == 48);
    CHECK(out[15].y == 48);
    CHECK(out[15].rx == 49);
    CHECK(out[15].ry == 49);
}

TEST_CASE("gm_compute_correspondence: MV_8x8 with 8x8 disabled maps n_idx 21..84 via meIdx85To16x16Conversion") {
    // The reference converts n_idx >= 21 through me_idx_85_8x8_to_16x16_
    // conversion when 8x8 is disabled. Fill only the converted slots
    // (5..20); the 8x8 window reads n_idx 21..84, which all map into 5..20.
    StubMeView s;
    for (int n = 0; n < 85; ++n) {
        s.mv[n].x = 1;
        s.mv[n].y = 1;
    }
    for (int n = 5; n <= 20; ++n) {
        s.totalMeCnt[n] = 1;
        s.cand[n].direction = 0;
        s.cand[n].ref0List = 0;
        s.cand[n].refIdxL0 = 0;
    }
    auto view = s.view();
    view.enableMe8x8 = false;  // force the 85->16 conversion arm
    l17_inter::Correspondence out[64];
    const int n = pipeline::gmComputeCorrespondence(/* MV_8x8 */ 3, view, out);
    // All 64 8x8 blocks map into slots 5..20, which all hold a candidate.
    CHECK(n == 64);
}

TEST_CASE("gm_compute_correspondence: CORNERS method is the named limitation (0 correspondences)") {
    StubMeView s;
    fillStub(s);
    const auto view = s.view();
    l17_inter::Correspondence out[64];
    const int n = pipeline::gmComputeCorrespondence(/* correspondenceMethod */ 4 /* CORNERS */, view, out);
    CHECK(n == 0);
}

TEST_CASE("determine_gm_params: a translation correspondence set yields an inlier model") {
    // TRANSLATION minpts = 1, MINPTS_MULTIPLIER = 5 -> at least 5 points.
    l17_inter::Correspondence pts[6] = {
        {0, 0, 1, 1},
        {8, 0, 9, 1},
        {0, 8, 1, 9},
        {8, 8, 9, 9},
        {4, 4, 5, 5},
        {12, 12, 13, 13},
    };
    l17_inter::MotionModel models[1] = {};
    models[0].inliers = new int[2 * 6];
    const bool ok = pipeline::determineGmParams(
        l17_inter::TransformationType::Translation, models, 1, pts, 6, nullptr);
    CHECK(ok == true);
    CHECK(models[0].num_inliers > 0);
    CHECK(std::abs((int)models[0].params[0] - 1.0) < 0.01);
    CHECK(std::abs((int)models[0].params[1] - 1.0) < 0.01);
    delete[] models[0].inliers;
}
