// l16_rdo A4 enc_mode_config set_cdef_search_controls port.
// Independent oracle: the reference tables transcribed in the test
// (a second transcription of enc_mode_config.c:899-1206), never shared with
// the port. isBoosted/isLeaf walls thread as parameters (the RE8A precedent).
#include <doctest.h>
#include <cstdint>
#include <vector>

#include "md_config.h"

namespace {

l16_rdo::CdefSearchCtrlsMd poisonCtrls() {
    l16_rdo::CdefSearchCtrlsMd ctrls{};
    ctrls.enabled = 0xAA;
    ctrls.firstPassFsNum = 0xBB;
    ctrls.defaultSecondPassFsNum = 0xCC;
    ctrls.subsamplingFactor = 0xDD;
    ctrls.searchBestRefFs = 0xEE;
    ctrls.skipTh = 0xFF;
    ctrls.uvFromY = true;
    ctrls.useQpStrength = true;
    ctrls.useReferenceCdefFs = 0x77;
    ctrls.predYF = -0x55;
    ctrls.predUvF = -0x55;
    for (int i = 0; i < l16_rdo::kCdefTotalStrengths; ++i) {
        ctrls.defaultFirstPassFs[i] = 0xAA;
        ctrls.defaultSecondPassFs[i] = 0xAA;
        ctrls.defaultFirstPassFsUv[i] = -0x55;
        ctrls.defaultSecondPassFsUv[i] = -0x55;
    }
    return ctrls;
}

}  // namespace

TEST_CASE("l16_rdo setCdefSearchControls: level 0 OFF arm zeroes the four OFF fields only") {
    auto ctrls = poisonCtrls();
    l16_rdo::setCdefSearchControls(ctrls, 0, /*isBoosted=*/true, /*isLeaf=*/false);
    CHECK(ctrls.enabled == 0);
    CHECK(ctrls.useReferenceCdefFs == 0);
    CHECK(ctrls.skipTh == 0);
    CHECK(ctrls.uvFromY == false);
    // the OFF arm leaves every other field untouched (reference: only the 4 fields).
    CHECK(ctrls.useQpStrength == true);
    CHECK(ctrls.firstPassFsNum == 0xBB);
    CHECK(ctrls.defaultSecondPassFsNum == 0xCC);
    CHECK(ctrls.subsamplingFactor == 0xDD);
    CHECK(ctrls.searchBestRefFs == 0xEE);
    CHECK(ctrls.predYF == -0x55);
    CHECK(ctrls.predUvF == -0x55);
    CHECK(ctrls.defaultFirstPassFs[0] == 0xAA);
    CHECK(ctrls.defaultFirstPassFsUv[0] == -0x55);
    CHECK(ctrls.defaultSecondPassFs[0] == 0xAA);
    CHECK(ctrls.defaultSecondPassFsUv[0] == -0x55);
}

TEST_CASE("l16_rdo setCdefSearchControls: level 1 (16 primary, sf 0..3)") {
    auto ctrls = poisonCtrls();
    l16_rdo::setCdefSearchControls(ctrls, 1, /*isBoosted=*/false, /*isLeaf=*/false);
    const std::vector<int> expPf = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60};
    CHECK(ctrls.enabled == 1);
    CHECK(ctrls.firstPassFsNum == 16);
    CHECK(ctrls.defaultSecondPassFsNum == 48);
    for (int i = 0; i < 16; ++i) {
        CHECK(ctrls.defaultFirstPassFs[i] == (std::uint8_t)expPf[i]);
        CHECK(ctrls.defaultFirstPassFsUv[i] == (std::int8_t)expPf[i]);
    }
    for (int i = 0; i < 48; ++i) {
        const int pf = expPf[i / 3];
        const int off = (i % 3) + 1;
        CHECK(ctrls.defaultSecondPassFs[i] == (std::uint8_t)(pf + off));
        CHECK(ctrls.defaultSecondPassFsUv[i] == (std::int8_t)(pf + off));
    }
    // past the declared num: untouched (poison).
    CHECK(ctrls.defaultFirstPassFs[16] == 0xAA);
    CHECK(ctrls.defaultFirstPassFsUv[16] == -0x55);
    CHECK(ctrls.defaultSecondPassFs[48] == 0xAA);
    CHECK(ctrls.useReferenceCdefFs == 0);
    CHECK(ctrls.searchBestRefFs == 0);
    CHECK(ctrls.subsamplingFactor == 1);
    CHECK(ctrls.skipTh == 0);
    CHECK(ctrls.uvFromY == false);
    CHECK(ctrls.useQpStrength == false);
}

TEST_CASE("l16_rdo setCdefSearchControls: level 2 (12 primary, sf 0..3)") {
    auto ctrls = poisonCtrls();
    l16_rdo::setCdefSearchControls(ctrls, 2, /*isBoosted=*/false, /*isLeaf=*/false);
    const std::vector<int> expPf = {0, 4, 8, 16, 20, 24, 32, 36, 40, 48, 52, 56};
    CHECK(ctrls.enabled == 1);
    CHECK(ctrls.firstPassFsNum == 12);
    CHECK(ctrls.defaultSecondPassFsNum == 36);
    for (int i = 0; i < 12; ++i) {
        CHECK(ctrls.defaultFirstPassFs[i] == (std::uint8_t)expPf[i]);
        CHECK(ctrls.defaultFirstPassFsUv[i] == (std::int8_t)expPf[i]);
    }
    for (int i = 0; i < 36; ++i) {
        const int pf = expPf[i / 3];
        const int off = (i % 3) + 1;
        CHECK(ctrls.defaultSecondPassFs[i] == (std::uint8_t)(pf + off));
        CHECK(ctrls.defaultSecondPassFsUv[i] == -1);
    }
    // past the declared num: untouched (poison).
    CHECK(ctrls.defaultFirstPassFs[12] == 0xAA);
    CHECK(ctrls.defaultFirstPassFsUv[12] == -0x55);
    CHECK(ctrls.defaultSecondPassFs[36] == 0xAA);
    CHECK(ctrls.defaultSecondPassFsUv[36] == -0x55);
    CHECK(ctrls.useReferenceCdefFs == 0);
    CHECK(ctrls.searchBestRefFs == 0);
    CHECK(ctrls.subsamplingFactor == 1);
    CHECK(ctrls.skipTh == 0);
    CHECK(ctrls.uvFromY == false);
    CHECK(ctrls.useQpStrength == false);
}

TEST_CASE("l16_rdo setCdefSearchControls: level 3 (5 primary, sf 0..3)") {
    auto ctrls = poisonCtrls();
    l16_rdo::setCdefSearchControls(ctrls, 3, /*isBoosted=*/false, /*isLeaf=*/false);
    const std::vector<int> expPf = {0, 16, 32, 48, 60};
    CHECK(ctrls.enabled == 1);
    CHECK(ctrls.firstPassFsNum == 5);
    CHECK(ctrls.defaultSecondPassFsNum == 15);
    for (int i = 0; i < 5; ++i) {
        CHECK(ctrls.defaultFirstPassFs[i] == (std::uint8_t)expPf[i]);
        CHECK(ctrls.defaultFirstPassFsUv[i] == (std::int8_t)expPf[i]);
    }
    for (int i = 0; i < 15; ++i) {
        const int pf = expPf[i / 3];
        const int off = (i % 3) + 1;
        CHECK(ctrls.defaultSecondPassFs[i] == (std::uint8_t)(pf + off));
        CHECK(ctrls.defaultSecondPassFsUv[i] == -1);
    }
    CHECK(ctrls.defaultFirstPassFs[5] == 0xAA);
    CHECK(ctrls.defaultFirstPassFsUv[5] == -0x55);
    CHECK(ctrls.defaultSecondPassFs[15] == 0xAA);
    CHECK(ctrls.useReferenceCdefFs == 0);
    CHECK(ctrls.searchBestRefFs == 0);
    CHECK(ctrls.subsamplingFactor == 1);
    CHECK(ctrls.skipTh == 0);
    CHECK(ctrls.uvFromY == false);
    CHECK(ctrls.useQpStrength == false);
}

TEST_CASE("l16_rdo setCdefSearchControls: level 4 (3 primary, sf 0..3)") {
    auto ctrls = poisonCtrls();
    l16_rdo::setCdefSearchControls(ctrls, 4, /*isBoosted=*/false, /*isLeaf=*/false);
    const std::vector<int> expPf = {0, 28, 60};
    CHECK(ctrls.enabled == 1);
    CHECK(ctrls.firstPassFsNum == 3);
    CHECK(ctrls.defaultSecondPassFsNum == 9);
    for (int i = 0; i < 3; ++i) {
        CHECK(ctrls.defaultFirstPassFs[i] == (std::uint8_t)expPf[i]);
        CHECK(ctrls.defaultFirstPassFsUv[i] == (std::int8_t)expPf[i]);
    }
    for (int i = 0; i < 9; ++i) {
        const int pf = expPf[i / 3];
        const int off = (i % 3) + 1;
        CHECK(ctrls.defaultSecondPassFs[i] == (std::uint8_t)(pf + off));
        CHECK(ctrls.defaultSecondPassFsUv[i] == -1);
    }
    CHECK(ctrls.defaultFirstPassFs[3] == 0xAA);
    CHECK(ctrls.defaultFirstPassFsUv[3] == -0x55);
    CHECK(ctrls.defaultSecondPassFs[9] == 0xAA);
    CHECK(ctrls.useReferenceCdefFs == 0);
    CHECK(ctrls.searchBestRefFs == 0);
    CHECK(ctrls.subsamplingFactor == 1);
    CHECK(ctrls.skipTh == 0);
    CHECK(ctrls.uvFromY == false);
    CHECK(ctrls.useQpStrength == false);
}

TEST_CASE("l16_rdo setCdefSearchControls: level 5 (3 primary, sf 0..2) - search_best_ref_fs follows is_not_highest_layer") {
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 5, /*isBoosted=*/false, /*isLeaf=*/false);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.firstPassFsNum == 3);
        CHECK(ctrls.defaultSecondPassFsNum == 3);
        CHECK(ctrls.defaultFirstPassFs[0] == 0);
        CHECK(ctrls.defaultFirstPassFs[1] == 28);
        CHECK(ctrls.defaultFirstPassFs[2] == 60);
        CHECK(ctrls.defaultSecondPassFs[0] == 2);
        CHECK(ctrls.defaultSecondPassFs[1] == 30);
        CHECK(ctrls.defaultSecondPassFs[2] == 62);
        CHECK(ctrls.defaultFirstPassFsUv[0] == 0);
        CHECK(ctrls.defaultFirstPassFsUv[1] == 28);
        CHECK(ctrls.defaultFirstPassFsUv[2] == 60);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[1] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[2] == -1);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.searchBestRefFs == 0);
        CHECK(ctrls.subsamplingFactor == 1);
        CHECK(ctrls.skipTh == 0);
        CHECK(ctrls.uvFromY == false);
        CHECK(ctrls.useQpStrength == false);
    }
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 5, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.searchBestRefFs == 1);
    }
}

TEST_CASE("l16_rdo setCdefSearchControls: level 6 (2 primary, sf 0..2) - subsampling 4, search_best_ref_fs follows is_not_highest_layer") {
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 6, /*isBoosted=*/false, /*isLeaf=*/false);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.firstPassFsNum == 2);
        CHECK(ctrls.defaultSecondPassFsNum == 2);
        CHECK(ctrls.defaultFirstPassFs[0] == 0);
        CHECK(ctrls.defaultFirstPassFs[1] == 60);
        CHECK(ctrls.defaultSecondPassFs[0] == 2);
        CHECK(ctrls.defaultSecondPassFs[1] == 62);
        CHECK(ctrls.defaultFirstPassFsUv[0] == 0);
        CHECK(ctrls.defaultFirstPassFsUv[1] == 60);
        CHECK(ctrls.defaultFirstPassFsUv[2] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[1] == -1);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.searchBestRefFs == 0);
        CHECK(ctrls.subsamplingFactor == 4);
        CHECK(ctrls.skipTh == 0);
        CHECK(ctrls.uvFromY == false);
        CHECK(ctrls.useQpStrength == false);
    }
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 6, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.searchBestRefFs == 1);
    }
}

TEST_CASE("l16_rdo setCdefSearchControls: level 7 (2 primary, sf 0..2) - use_reference_cdef_fs follows is_not_highest_layer, skip_th/search_best_ref_fs follow is_base") {
    // is_base=false, is_leaf=true: use_reference_cdef_fs=1, search_best_ref_fs=1, skip_th=80.
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 7, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.firstPassFsNum == 2);
        CHECK(ctrls.defaultSecondPassFsNum == 2);
        CHECK(ctrls.defaultFirstPassFs[0] == 0);
        CHECK(ctrls.defaultFirstPassFs[1] == 60);
        CHECK(ctrls.defaultSecondPassFs[0] == 2);
        CHECK(ctrls.defaultSecondPassFs[1] == 62);
        CHECK(ctrls.defaultFirstPassFsUv[0] == 0);
        CHECK(ctrls.defaultFirstPassFsUv[1] == 60);
        CHECK(ctrls.defaultFirstPassFsUv[2] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[1] == -1);
        CHECK(ctrls.useReferenceCdefFs == 1);
        CHECK(ctrls.searchBestRefFs == 1);
        CHECK(ctrls.subsamplingFactor == 4);
        CHECK(ctrls.skipTh == 80);
        CHECK(ctrls.uvFromY == false);
        CHECK(ctrls.useQpStrength == false);
    }
    // is_base=true, is_leaf=true: use_reference_cdef_fs=1, search_best_ref_fs=0, skip_th=0.
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 7, /*isBoosted=*/true, /*isLeaf=*/true);
        CHECK(ctrls.useReferenceCdefFs == 1);
        CHECK(ctrls.searchBestRefFs == 0);
        CHECK(ctrls.skipTh == 0);
    }
    // is_base=false, is_leaf=false: use_reference_cdef_fs=0, search_best_ref_fs=1, skip_th=80.
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 7, /*isBoosted=*/false, /*isLeaf=*/false);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.searchBestRefFs == 1);
        CHECK(ctrls.skipTh == 80);
    }
}

TEST_CASE("l16_rdo setCdefSearchControls: level 8 (uv_from_y) - use_reference_cdef_fs and skip_th follow is_base") {
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 8, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.firstPassFsNum == 2);
        CHECK(ctrls.defaultSecondPassFsNum == 2);
        CHECK(ctrls.defaultFirstPassFs[0] == 0);
        CHECK(ctrls.defaultFirstPassFs[1] == 60);
        CHECK(ctrls.defaultSecondPassFs[0] == 2);
        CHECK(ctrls.defaultSecondPassFs[1] == 62);
        CHECK(ctrls.defaultFirstPassFsUv[0] == -1);
        CHECK(ctrls.defaultFirstPassFsUv[1] == -1);
        CHECK(ctrls.defaultFirstPassFsUv[2] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[1] == -1);
        CHECK(ctrls.useReferenceCdefFs == 1);
        CHECK(ctrls.searchBestRefFs == 1);
        CHECK(ctrls.subsamplingFactor == 4);
        CHECK(ctrls.skipTh == 80);
        CHECK(ctrls.uvFromY == true);
        CHECK(ctrls.useQpStrength == false);
    }
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 8, /*isBoosted=*/true, /*isLeaf=*/true);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.searchBestRefFs == 0);
        CHECK(ctrls.skipTh == 0);
        CHECK(ctrls.uvFromY == true);
        CHECK(ctrls.useQpStrength == false);
    }
}

TEST_CASE("l16_rdo setCdefSearchControls: level 9 (primary-only) - use_reference_cdef_fs and skip_th follow is_base") {
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 9, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.firstPassFsNum == 2);
        CHECK(ctrls.defaultSecondPassFsNum == 0);
        CHECK(ctrls.defaultFirstPassFs[0] == 0);
        CHECK(ctrls.defaultFirstPassFs[1] == 60);
        CHECK(ctrls.defaultFirstPassFsUv[0] == -1);
        CHECK(ctrls.defaultFirstPassFsUv[1] == -1);
        CHECK(ctrls.defaultFirstPassFsUv[2] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -1);
        CHECK(ctrls.defaultSecondPassFsUv[1] == -1);
        CHECK(ctrls.useReferenceCdefFs == 1);
        CHECK(ctrls.searchBestRefFs == 1);
        CHECK(ctrls.subsamplingFactor == 4);
        CHECK(ctrls.skipTh == 80);
        CHECK(ctrls.uvFromY == true);
        CHECK(ctrls.useQpStrength == false);
    }
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 9, /*isBoosted=*/true, /*isLeaf=*/true);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.searchBestRefFs == 0);
        CHECK(ctrls.skipTh == 0);
        CHECK(ctrls.uvFromY == true);
        CHECK(ctrls.useQpStrength == false);
    }
}

TEST_CASE("l16_rdo setCdefSearchControls: level 10 (qp-strength arm) leaves the fs tables untouched") {
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 10, /*isBoosted=*/false, /*isLeaf=*/true);
        CHECK(ctrls.enabled == 1);
        CHECK(ctrls.useReferenceCdefFs == 0);
        CHECK(ctrls.useQpStrength == true);
        CHECK(ctrls.skipTh == 80);
        // untouched by the arm (and the tail no-ops under use_qp_strength).
        CHECK(ctrls.firstPassFsNum == 0xBB);
        CHECK(ctrls.defaultSecondPassFsNum == 0xCC);
        CHECK(ctrls.subsamplingFactor == 0xDD);
        CHECK(ctrls.searchBestRefFs == 0xEE);
        CHECK(ctrls.uvFromY == true);
        CHECK(ctrls.defaultFirstPassFs[0] == 0xAA);
        CHECK(ctrls.defaultFirstPassFsUv[0] == -0x55);
        CHECK(ctrls.defaultSecondPassFs[0] == 0xAA);
        CHECK(ctrls.defaultSecondPassFsUv[0] == -0x55);
    }
    {
        auto ctrls = poisonCtrls();
        l16_rdo::setCdefSearchControls(ctrls, 10, /*isBoosted=*/true, /*isLeaf=*/true);
        CHECK(ctrls.skipTh == 0);
    }
}
