#include <doctest.h>
#include <resize.h>
#include <superres.h>

// A11F: the resize.c superres/resize decision surface not in AN21/RS2.
// Integer outputs are pinned EXACTLY; the SCALE_NUMERATOR constant is 8
// (definitions.h:1430).

// ---------------------------------------------------------------------------
// T1 (A11F R1): svt_aom_get_denom_idx (resize.c:1444-:1447) and
// coded_to_superres_mi (resize.h:71-73). Hand-derived: denom 8 -> idx 0,
// denom 16 -> idx 8; coded_to_superres_mi(mi, denom) =
// (mi * denom + 4) / 8 - the rounding bias is SCALE_NUMERATOR/2.
// ---------------------------------------------------------------------------
TEST_CASE("getDenomIdx subtracts the numerator and codedToSuperresMi rounds") {
    CHECK(resize::getDenomIdx(8) == 0);
    CHECK(resize::getDenomIdx(9) == 1);
    CHECK(resize::getDenomIdx(16) == 8);
    CHECK(resize::codedToSuperresMi(0, 16) == 0);   // (0 + 4) / 8 = 0
    CHECK(resize::codedToSuperresMi(1, 16) == 2);   // (16 + 4) / 8 = 2
    CHECK(resize::codedToSuperresMi(7, 8) == 7);    // (56 + 4) / 8 = 7
    CHECK(resize::codedToSuperresMi(9, 8) == 9);    // (72 + 4) / 8 = 9
}
