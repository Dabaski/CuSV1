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

// P4-12b-1: the keyframe pick entry. buildKeyframeRcCarriers (P4-12a) wires
// the config-derived carrier fields; the pick entry completes the reference
// rc_init AOM_CBR state (rc_process.c:503-535) + the first-keyframe state and
// runs rcPickQAndBoundsNoStatsCbr with null refs (no reference pictures).
// First assertion: the picked qindex is a legal qindex (the search range the
// pick honours is [bestQuality, worstQuality] = the quantizer-mapped qp
// bounds).
TEST_CASE("pick keyframe qindex cbr returns a legal qindex for the first keyframe") {
    namespace rc = l15_rc;
    const int q = rc::pickKeyframeQindexCbr(1000000, /*width*/ 128, /*height*/ 128,
                                            /*bitDepth*/ 8, /*frameRate*/ 30.0,
                                            /*frameNumber*/ 0);
    CHECK(q >= 0);
    CHECK(q <= 255);
}

// The pick must respond to the bitrate target: at a binding geometry (1080p,
// where the rate model binds rather than the q floor at low targets), a higher
// target gives a no-worse (lower-or-equal) qindex. Measured on the landed
// wiring (F1-3 CBR floor qindex 16): 1080p q = 199 (1 Mbps), 138 (3), 55 (10),
// 16 (30), 16 (100); 720p: 154 (1), 48 (5), 16 (20). 128x128 sits at the q
// floor (16) at every target because the rate never binds at that size - the
// monotonicity pin therefore uses 1080p, not 128x128.
TEST_CASE("pick keyframe qindex cbr is monotonic in the target bitrate") {
    namespace rc = l15_rc;
    const int q1 = rc::pickKeyframeQindexCbr(1000000, 1920, 1080, 8, 30.0, 0);
    const int q10 = rc::pickKeyframeQindexCbr(10000000, 1920, 1080, 8, 30.0, 0);
    const int q100 = rc::pickKeyframeQindexCbr(100000000, 1920, 1080, 8, 30.0, 0);
    CHECK(q1 >= q10);
    CHECK(q10 >= q100);
    CHECK(q1 > q100);
}

// P4-12c F1-3: the reference's CBR rate control floors the pick at min QP 4 ->
// qindex 16, never q0. enc_handle.c:4532-4534 resolves the default MIN_QP_AUTO
// to min_qp_allowed = 4 whenever rate control is active (CBR is
// SVT_AV1_RC_MODE_CBR = 2, EbSvtAv1Enc.h:178); pass2_strategy.c:929 then maps
// best_allowed_q = quantizer_to_qindex[4] = 16 (md_process.c:20-23). At a size
// where the rate never binds the pick is exactly this floor. (Reaching lossy
// q0 via CBR would emit the keyframe walk's q0 stream, which libdav1d/libaom
// reject - the F1 --bitrate decode-gate failure this slice fixes.)
TEST_CASE("pick keyframe qindex cbr never goes below the reference CBR min qindex") {
    namespace rc = l15_rc;
    // 64x64 @ 1 Mbps: the rate never binds at this size, so the pick is the
    // floor. The reference's CBR floor is qindex 16 (min QP 4), not 0.
    const int q = rc::pickKeyframeQindexCbr(1000000, /*width*/ 64, /*height*/ 64,
                                            /*bitDepth*/ 8, /*frameRate*/ 30.0,
                                            /*frameNumber*/ 0);
    CHECK(q >= 16);
}

// P4-12c F1-1: the P-frame (INTER) carrier builder. Mirrors P4-12a's
// buildKeyframeRcCarriers for an inter frame: the config-derived carrier
// fields + the buffer model wired from the bitrate, with the P-frame one-pass
// CBR target (calcPframeTargetSizeOnePassCbr, the verbatim twin of
// rc_vbr_cbr.c:71-95). The pick that consumes these carriers is F1-2; this
// slice changes no committed byte.
TEST_CASE("build pframe rc carriers wires the encoder params into the RC carriers") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rc::RcConfig cfg{};
    rc::PcsCarrier pcs{};
    const std::int64_t bw = 1000000;  // 1 Mbps target
    rc::buildPframeRcCarriers(rcCtl, cfg, pcs, bw, /*width*/ 64, /*height*/ 64,
                              /*bitDepth*/ 8, /*frameNumber*/ 1, /*frameRate*/ 30.0);

    // config-derived PcsCarrier fields (an INTER frame)
    CHECK(pcs.frameType == 1);  // INTER_FRAME (definitions.h:1587)
    CHECK(pcs.pictureNumber == 1);
    CHECK(pcs.frameWidth == 64);
    CHECK(pcs.frameHeight == 64);
    CHECK(pcs.encoderBitDepth == 8);

    // the RC config is one-pass CBR
    CHECK(cfg.mode == rc::kRcCbr);

    // the buffer model is wired from the bitrate (setRcBufferSizes): the
    // relationship, not the specific ms defaults, so the test is robust to
    // the buffer-level constants buildPframeRcCarriers seeds.
    CHECK(rcCtl.startingBufferLevel == cfg.startingBufferLevelMs * bw / 1000);
    CHECK(rcCtl.startingBufferLevel > 0);
    CHECK(rcCtl.optimalBufferLevel > 0);
    CHECK(rcCtl.maximumBufferSize > 0);

    // the P-frame target is a positive bit budget and responds to the target
    // bitrate (a higher target gives a no-smaller P-frame budget).
    CHECK(pcs.thisFrameTarget > 0);
    rc::RcControl rc2{};
    rc::RcConfig cfg2{};
    rc::PcsCarrier pcs2{};
    rc::buildPframeRcCarriers(rc2, cfg2, pcs2, /*10 Mbps*/ 10000000, 64, 64, 8, 1, 30.0);
    CHECK(pcs2.thisFrameTarget >= pcs.thisFrameTarget);
}

// P4-12c F1-1: the P-frame (INTER) pick entry. Mirrors pickKeyframeQindexCbr
// for an inter frame: buildPframeRcCarriers wires the carriers, the reference
// rc_init completes the state, and rcPickQAndBoundsNoStatsCbr runs over a
// single-LAST reference view (the LD-CQP chain). The SliceType enum has no
// P_SLICE (definitions.h:1874-1878: B=0/I=1/INVALID=0xFF), so the inter frame
// uses kBslice (the landed INTER pick tests, test_rc_pick.cpp:225/241, do the
// same). At temporal layer 0 the reference's ref-base-q limit is a no-op
// (find_min_ref_base_q_idx returns -1 when tmp_layer_idx < temporal_layer_index
// never holds, rc_vbr_cbr.c:1263-1274), so the pick is the regulate_q result;
// the per-GOP buffer update + the ref-base-q limit are F1-2 (the session).
TEST_CASE("pick pframe qindex cbr returns a legal qindex and is monotonic in the target") {
    namespace rc = l15_rc;
    const int q = rc::pickPframeQindexCbr(1000000, /*width*/ 64, /*height*/ 64, /*bitDepth*/ 8,
                                          /*frameRate*/ 30.0, /*frameNumber*/ 1, /*refBaseQIdx*/ 100);
    CHECK(q >= 0);
    CHECK(q <= 255);
    // Monotonic in the target bitrate at a binding geometry (1080p, where the
    // rate model binds rather than the q floor): a higher target gives a
    // no-worse (lower-or-equal) qindex, strictly better across the span.
    const int q1 = rc::pickPframeQindexCbr(1000000, 1920, 1080, 8, 30.0, 1, 100);
    const int q10 = rc::pickPframeQindexCbr(10000000, 1920, 1080, 8, 30.0, 1, 100);
    const int q100 = rc::pickPframeQindexCbr(100000000, 1920, 1080, 8, 30.0, 1, 100);
    CHECK(q1 >= q10);
    CHECK(q10 >= q100);
    CHECK(q1 > q100);
}

// P4-12c F1-3: the reference's CBR floor (min QP 4 -> qindex 16, the same
// enc_handle.c:4532-4534 / pass2_strategy.c:929 mapping as the keyframe) applies
// to the P-frame pick too. A refBaseQIdx of 0 (the pre-fix chained keyframe q
// that drove every F1 P frame to q0) must be held at the qindex-16 floor, not
// emitted as the corrupt lossy-q0 stream.
TEST_CASE("pick pframe qindex cbr never goes below the reference CBR min qindex") {
    namespace rc = l15_rc;
    std::uint32_t lam = 0;
    const int q = rc::pickPframeQindexAndLambdaCbr(1000000, /*width*/ 64, /*height*/ 64,
                                                   /*bitDepth*/ 8, /*frameRate*/ 30.0,
                                                   /*frameNumber*/ 1, /*refBaseQIdx*/ 0, lam);
    CHECK(q >= 16);
}

// P4-12d-2: user-set QP bounds thread through the pick. min_qp_allowed 20
// resolves to a qindex-80 floor (quantizer_to_qindex[20] = 80,
// md_process.c:20-23; the reference maps best_allowed_q =
// quantizer_to_qindex[min_qp_allowed], pass2_strategy.c:929). At 64x64 @
// 1 Mbps the rate never binds (the F1-3 probe measured the default pick at
// the q16 floor), so the pick is exactly the user floor. The default bounds
// (4/63) keep the F1-3 floor 16 - the byte-identical guard.
TEST_CASE("pick keyframe qindex cbr honours user QP bounds") {
    namespace rc = l15_rc;
    const int q = rc::pickKeyframeQindexCbr(1000000, /*width*/ 64, /*height*/ 64,
                                            /*bitDepth*/ 8, /*frameRate*/ 30.0,
                                            /*frameNumber*/ 0,
                                            /*minQpAllowed*/ 20, /*maxQpAllowed*/ 63);
    CHECK(q == 80);
}

// P4-12d-2: the P-frame pick honours the same user QP bounds. refBaseQIdx 0
// (the pre-fix chained value) with min_qp_allowed 20 must floor at the
// qindex-80 user floor, not the default 16.
TEST_CASE("pick pframe qindex cbr honours user QP bounds") {
    namespace rc = l15_rc;
    std::uint32_t lam = 0;
    const int q = rc::pickPframeQindexAndLambdaCbr(1000000, /*width*/ 64, /*height*/ 64,
                                                    /*bitDepth*/ 8, /*frameRate*/ 30.0,
                                                    /*frameNumber*/ 1, /*refBaseQIdx*/ 0, lam,
                                                    /*minQpAllowed*/ 20, /*maxQpAllowed*/ 63);
    CHECK(q >= 80);
}

// P4-12h: the stateful one-pass CBR session. The per-call pick entries rebuild
// the RC state every frame (a named deviation: the buffer level never sees the
// bits actually spent). cbrSession* carries the reference's RATE_CONTROL /
// rc_cfg / ppcs state across the stream: the keyframe pick seeds it, each
// P-frame target reads the carried buffer level, and cbrSessionPostEncode runs
// the reference svt_av1_rc_postencode_update + svt_aom_update_rc_counts with
// the frame's actual coded bits.
TEST_CASE("stateful CBR session carries the buffer level and q history across low-delay P frames") {
    namespace rc = l15_rc;
    rc::CbrSession s{};
    rc::cbrSessionInit(s, 1000000, /*width*/ 128, /*height*/ 128, /*bitDepth*/ 8, /*frameRate*/ 30.0,
                       /*minQpAllowed*/ 4, /*maxQpAllowed*/ 63);
    const int q0 = rc::cbrSessionPickKeyframe(s, 0);
    CHECK(q0 == rc::pickKeyframeQindexCbr(1000000, 128, 128, 8, 30.0, 0));

    // Before any frame is coded the carried state is the rc_init state, so the
    // first P-frame pick matches the stateless entry for the same reference q.
    std::uint32_t lam1 = 0, lamFresh = 0;
    const int q1 = rc::cbrSessionPickPframe(s, 1, q0, lam1);
    const int q1Fresh = rc::pickPframeQindexAndLambdaCbr(1000000, 128, 128, 8, 30.0, 1, q0, lamFresh);
    CHECK(q1 == q1Fresh);
    CHECK(lam1 == lamFresh);
    CHECK(lam1 > 0u);

    // Both frames overshoot the 33,333-bit average target heavily (70,000 bits
    // each); the post-encode update folds the actual bits into the buffer
    // level, the rate correction factors and the q history.
    rc::cbrSessionPostEncode(s, /*KEY_FRAME*/ 0, q0, 70000);
    rc::cbrSessionPostEncode(s, /*INTER_FRAME*/ 1, q1, 70000);
    std::uint32_t lam2 = 0;
    const int q2 = rc::cbrSessionPickPframe(s, 2, q1, lam2);
    // The carried deficit now regulates the next pick above the q16 floor.
    CHECK(q2 > q1);
    CHECK(q2 >= 16);
    CHECK(lam2 > 0u);

    // A fresh session that has spent nothing keeps the floor for its early
    // P frames (the stateless F1-3 floor is still the starting point).
    rc::CbrSession s2{};
    rc::cbrSessionInit(s2, 1000000, 128, 128, 8, 30.0, 4, 63);
    const int q0b = rc::cbrSessionPickKeyframe(s2, 0);
    std::uint32_t lamA = 0;
    const int q1b = rc::cbrSessionPickPframe(s2, 1, q0b, lamA);
    CHECK(q0b == q0);
    CHECK(q1b == q1);
}

// P4-12i: the reference CBR tuning knobs (undershoot-pct / overshoot-pct /
// max-intra-bitrate-pct / max-inter-bitrate-pct). The pick entries take them
// as trailing parameters after the QP bounds; the defaults are the
// reference-resolved values (25 / 25 / 300 / 0). A lower max intra bitrate
// pct caps the keyframe target (rcClampIframeTargetSize) and moves the pick
// off the q16 floor on a binding keyframe; explicitly passing the reference
// defaults is byte-identical to the pre-knob calls.
TEST_CASE("cbr tuning: max intra bitrate pct caps the keyframe target and moves the pick") {
    namespace rc = l15_rc;
    const int qDefault = rc::pickKeyframeQindexCbr(1000000, /*width*/ 128, /*height*/ 128,
                                                   /*bitDepth*/ 10, /*frameRate*/ 30.0,
                                                   /*frameNumber*/ 0);
    const int qCapped = rc::pickKeyframeQindexCbr(1000000, 128, 128, 10, 30.0, 0, /*minQp*/ 4,
                                                  /*maxQp*/ 63, /*under*/ 25, /*over*/ 25,
                                                  /*maxIntraPct*/ 100, /*maxInterPct*/ 0);
    CHECK(qDefault == 16);
    CHECK(qCapped > qDefault);
    const int qExplicit = rc::pickKeyframeQindexCbr(1000000, 128, 128, 10, 30.0, 0, 4, 63, 25, 25,
                                                    300, 0);
    CHECK(qExplicit == qDefault);

    std::uint32_t lam0 = 0, lam1 = 0;
    const int pDefault = rc::pickPframeQindexAndLambdaCbr(1000000, 128, 128, 10, 30.0,
                                                          /*frameNumber*/ 1, qDefault, lam0);
    const int pExplicit = rc::pickPframeQindexAndLambdaCbr(1000000, 128, 128, 10, 30.0, 1,
                                                           qDefault, lam1, 4, 63, 25, 25, 300, 0);
    CHECK(pExplicit == pDefault);
    CHECK(lam1 == lam0);
}
