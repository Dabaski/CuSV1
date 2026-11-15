// av1_common.h SEGMENT_* geometry helpers (AC1). Independent oracles.
#include <doctest.h>
#include <av1common.h>

// SEGMENT_ROW_COMPLETION_TEST: the mask row [row_index*width, +width) is
// fully set. Oracle: extract the row band by hand and compare to the
// all-ones band.
TEST_CASE("segmentRowCompletionTest tests the row band against all-ones") {
    CHECK(l14_utility::segmentRowCompletionTest(0xF0ull, 1, 4));   // band 1111
    CHECK(!l14_utility::segmentRowCompletionTest(0x70ull, 1, 4));  // band 0111
    CHECK(l14_utility::segmentRowCompletionTest(0x3ull, 0, 2));    // band 11
    CHECK(!l14_utility::segmentRowCompletionTest(0x1ull, 0, 2));   // band 01
    CHECK(l14_utility::segmentRowCompletionTest(~0ull, 5, 8));
}

TEST_CASE("segmentConvertIdxToXY is the raster decode") {
    std::uint32_t x = 0, y = 0;
    l14_utility::segmentConvertIdxToXY(13, x, y, 4);
    CHECK(x == 1);
    CHECK(y == 3);
    l14_utility::segmentConvertIdxToXY(0, x, y, 7);
    CHECK(x == 0);
    CHECK(y == 0);
    l14_utility::segmentConvertIdxToXY(6, x, y, 7);
    CHECK(x == 6);
    CHECK(y == 0);
}

TEST_CASE("segmentStartIdx/EndIdx are the proportional band splits") {
    // 10 segments over 16 sb: idx 0 -> [0,2), idx 5 -> [8,10).
    CHECK(l14_utility::segmentStartIdx(0, 16, 10) == 0);
    CHECK(l14_utility::segmentEndIdx(0, 16, 10) == 1);
    CHECK(l14_utility::segmentStartIdx(5, 16, 10) == 8);
    CHECK(l14_utility::segmentEndIdx(5, 16, 10) == 9);
    CHECK(l14_utility::segmentStartIdx(9, 16, 10) == 14);
    CHECK(l14_utility::segmentEndIdx(9, 16, 10) == 16);
}

// The control-struct shapes (av1_common.h:32-:56).
TEST_CASE("WnFilterCtrls/SgFilterCtrls carry the control surface") {
    l14_utility::WnFilterCtrls wn{};
    wn.enabled = true;
    wn.filter_tap_lvl = 3;
    wn.use_refinement = true;
    wn.max_one_refinement_step = false;
    wn.use_prev_frame_coeffs = false;
    wn.use_chroma = true;
    CHECK(wn.enabled);
    CHECK(wn.filter_tap_lvl == 3);
    CHECK(wn.use_chroma);
    CHECK(!wn.max_one_refinement_step);

    l14_utility::SgFilterCtrls sg{};
    sg.start_ep[0] = 0;
    sg.end_ep[0] = 15;
    sg.ep_inc[1] = 1;
    sg.refine[1] = 1;
    CHECK(sg.end_ep[0] == 15);
    CHECK(sg.ep_inc[1] == 1);
    CHECK(sg.refine[1] == 1);
}
