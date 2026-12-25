// gm_pre_processor: the pre-processor GM control-field fill
// (global_me.c:48-60). The reference fills the pre-processor gm_ctrls before
// the detection pass; the fill must not touch the fields the reference leaves
// alone (skip_identity, allow_high_precision_mv) - those keep their caller
// values.
#include <doctest.h>

#include "global_me.h"

TEST_CASE("gm_pre_processor: fills the pre-processor control fields") {
    pipeline::GmControls c{};
    c.skipIdentity = 7;          // caller value, must survive the fill
    c.allowHighPrecisionMv = 9;  // caller value, must survive the fill
    pipeline::gmPreProcessor(&c);
    CHECK(c.enabled == 1);
    CHECK(c.identityExit == 1);
    CHECK(c.searchStartModel == 1);       // TRANSLATION
    CHECK(c.searchEndModel == 2);         // ROTZOOM
    CHECK(c.bypassBasedOnMe == 1);
    CHECK(c.paramsRefinementSteps == 2);
    CHECK(c.downsampleLevel == 0);        // GM_FULL
    CHECK(c.corners == 2);
    CHECK(c.chessRfn == 1);
    CHECK(c.matchSz == 7);
    CHECK(c.injPsqGlb == 1);
    CHECK(c.rfnEarlyExit == 1);
    CHECK(c.correspondenceMethod == 4);   // CORNERS
    CHECK(c.skipIdentity == 7);
    CHECK(c.allowHighPrecisionMv == 9);
}
