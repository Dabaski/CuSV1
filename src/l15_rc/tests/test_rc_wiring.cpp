#include <doctest.h>
#include <cstdint>

#include "rc_arith.h"
#include "rc_wiring.h"

// P4-12a: CuSV1 glue buildKeyframeRcCarriers (rc_wiring.h) wires the encoder
// params (bitrate target, geometry, bit depth, frame number) into the one-pass
// CBR RC carriers (RcControl / RcConfig / PcsCarrier). This is the foundation
// slice of the rate-control wiring; the pick (P4-12b) consumes these carriers.
//
// The test pins the unambiguous construction: the config-derived carrier
// fields + the buffer model wired from the bitrate via setRcBufferSizes. The
// target/pick arithmetic itself is already pinned in test_rc_arith /
// test_rc_pick, so this slice does not re-derive it.
TEST_CASE("build keyframe rc carriers wires the encoder params into the RC carriers") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rc::RcConfig cfg{};
    rc::PcsCarrier pcs{};
    const std::int64_t bw = 1000000;  // 1 Mbps target
    rc::buildKeyframeRcCarriers(rcCtl, cfg, pcs, bw, /*width*/ 128, /*height*/ 128,
                                /*bitDepth*/ 8, /*frameNumber*/ 3, /*frameRate*/ 30.0);

    // config-derived PcsCarrier fields (a keyframe)
    CHECK(pcs.frameType == 0);  // KEY_FRAME
    CHECK(pcs.pictureNumber == 3);
    CHECK(pcs.frameWidth == 128);
    CHECK(pcs.frameHeight == 128);
    CHECK(pcs.encoderBitDepth == 8);

    // the RC config is one-pass CBR
    CHECK(cfg.mode == rc::kRcCbr);

    // the buffer model is wired from the bitrate (setRcBufferSizes): the
    // relationship, not the specific ms defaults, so the test is robust to
    // the buffer-level constants buildKeyframeRcCarriers seeds.
    CHECK(rcCtl.startingBufferLevel == cfg.startingBufferLevelMs * bw / 1000);
    CHECK(rcCtl.startingBufferLevel > 0);
    CHECK(rcCtl.optimalBufferLevel > 0);
    CHECK(rcCtl.maximumBufferSize > 0);
}