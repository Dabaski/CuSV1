#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "rc_arith.h"

// A9E S7: rc_vbr_cbr.c calc_active_best_quality_no_stats_cbr (:807-894)
// + find_min_ref_base_q_idx (:1263-1281) - the CBR one-pass best-quality
// walk and the reference-q index bound.
//
// The minq tables come from the landed registry (minqTable); rtc_minq
// (rc_tables.h:144) is the ASSIGN_MINQ_TABLE name-derivation target of
// the same name. The EbReferenceObject fields thread as CbrRefView
// (slice_type + tmp_layer_idx + ref_poc, reference_object.h:28/:35).
//
// FLOAT DISCIPLINE: integer outputs pinned exactly.

namespace {

constexpr int kSliceB = 0;  // B_SLICE (definitions.h:1874)
constexpr int kSliceI = 1;  // I_SLICE

l15_rc::PcsCarrier makePcs7() {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = 1;  // INTER
    pcs.sliceType = kSliceB;
    pcs.pictureNumber = 10;
    pcs.temporalLayerIndex = 1;
    pcs.refList0CountTry = 1;
    pcs.refList1CountTry = 0;
    return pcs;
}

}  // namespace

TEST_CASE("find_min_ref_base_q_idx takes the min over used non-intra refs") {
    // Fixture list: three refs, mixed slice types and tmp layers.
    l15_rc::CbrRefView refs[3];
    refs[0] = l15_rc::CbrRefView{kSliceB, 1, 10};
    refs[1] = l15_rc::CbrRefView{kSliceB, 3, 11};  // not used (tmp >= current 2)
    refs[2] = l15_rc::CbrRefView{kSliceI, 1, 12};  // intra: skipped
    const std::uint8_t baseQ[3] = {80, 60, 70};
    const int sliceType[3] = {kSliceB, kSliceB, kSliceI};
    l15_rc::PcsCarrier pcs = makePcs7();
    pcs.temporalLayerIndex = 2;

    // The used non-intra set is {0}: min = 80.
    CHECK(l15_rc::findMinRefBaseQIdx(pcs, refs, sliceType, baseQ, 3) == 80);

    // Another used ref at a lower index value.
    refs[1].tmpLayerIdx = 0;  // now used
    CHECK(l15_rc::findMinRefBaseQIdx(pcs, refs, sliceType, baseQ, 3) == 60);

    // Nothing usable (all intra): -1.
    const int intraTypes[3] = {kSliceI, kSliceI, kSliceI};
    CHECK(l15_rc::findMinRefBaseQIdx(pcs, refs, intraTypes, baseQ, 3) == -1);

    // Count 0: -1 (the empty list).
    CHECK(l15_rc::findMinRefBaseQIdx(pcs, refs, sliceType, baseQ, 0) == -1);
}

TEST_CASE("calc_active_best_quality_no_stats_cbr KEY path") {
    namespace rc = l15_rc;
    // frame_offset == 0: best_quality unchanged (the first-frame gate).
    {
        rc::PcsCarrier pcs = makePcs7();
        pcs.frameType = 0;  // KEY
        pcs.frameOffset = 0;
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 90;
        rcCtl.avgFrameQindex[0] = 120;
        rcCtl.kfBoost = 400;
        const int q = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, 150, 1920, 1080, nullptr, nullptr,
                                                          nullptr, nullptr, 8);
        CHECK(q == 90);
        CHECK(rcCtl.arfQ == 0);  // the INTER arm never ran; zero-init
    }
    // frame_offset > 0: the kf_active_quality_tpl path. The 352x288
    // small-format adjustment: q_adj_factor 0.75 - 320x240 (76800 <=
    // 101376) triggers it, 640x360 (230400 > 101376) does not.
    {
        rc::PcsCarrier pcs = makePcs7();
        pcs.frameType = 0;
        pcs.frameOffset = 3;
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 0;
        rcCtl.avgFrameQindex[0] = 120;  // the kf table input
        rcCtl.kfBoost = 400;
        const int q = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, 150, 320, 240, nullptr, nullptr,
                                                          nullptr, nullptr, 8);
        // Hand-derived: get_kf_active_quality_tpl(q=120, kf_boost=400) -
        // boost 400 == kBoostKfLow sits ON the < low gate (400 < 400 is
        // FALSE), so the interpolation path: gap 4600, offset 4600,
        // qdiff = kf_high[120] - kf_low[120], adjustment = (4600 * qdiff +
        // 2300) / 4600 = qdiff -> best = kf_low[120] + qdiff =
        // kf_high[120]; then the size adjustment via the q-domain delta.
        const int kfHigh = rc::minqTable("kf_high_motion_minq", 8)[120];
        const double qVal = rc::convertQindexToQ(kfHigh, 8);
        const int expect = kfHigh + rc::computeQdelta(qVal, qVal * 0.75, 8);
        CHECK(q == expect);
    }
    // 640x360 stays above the 352x288 threshold: the factor stays 1.0.
    {
        rc::PcsCarrier pcs = makePcs7();
        pcs.frameType = 0;
        pcs.frameOffset = 3;
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 0;
        rcCtl.avgFrameQindex[0] = 120;
        rcCtl.kfBoost = 400;
        const int q = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, 150, 640, 360, nullptr, nullptr,
                                                          nullptr, nullptr, 8);
        const int kfHigh = rc::minqTable("kf_high_motion_minq", 8)[120];
        CHECK(q == kfHigh);
    }
    // A large format keeps the factor at 1.0 (no size adjustment).
    {
        rc::PcsCarrier pcs = makePcs7();
        pcs.frameType = 0;
        pcs.frameOffset = 3;
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 0;
        rcCtl.avgFrameQindex[0] = 120;
        rcCtl.kfBoost = 400;
        const int q = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, 150, 1920, 1080, nullptr, nullptr,
                                                          nullptr, nullptr, 8);
        const int kfHigh = rc::minqTable("kf_high_motion_minq", 8)[120];
        const double qVal = rc::convertQindexToQ(kfHigh, 8);
        const int expect = kfHigh + rc::computeQdelta(qVal, qVal * 1.0, 8);
        CHECK(q == expect);
    }
}

TEST_CASE("calc_active_best_quality_no_stats_cbr INTER path picks the best ref") {
    namespace rc = l15_rc;
    // Refs: list0[0] = (B, tmp 2, poc 8, q 100); list0[1] = (B, tmp 1,
    // poc 11, q 70); list1[0] = (B, tmp 1, poc 9, q 40) - the EQUAL
    // distance tie (|10-9| = 1 vs |10-11| = 1): the reference requires a
    // STRICTLY closer ref, so no update (the <= mutant is killed here).
    // The walk: [0] seeds (tmp 2, dist 2); [1] tmp 1 < 2 -> wins (q 70,
    // dist 1); list1[0] tmp 1 == 1 and dist 1 == 1 (NOT closer) -> no
    // update. Best q 70, tmp layer 1.
    l15_rc::PcsCarrier pcs = makePcs7();
    pcs.pictureNumber = 10;
    pcs.temporalLayerIndex = 3;
    pcs.refList0CountTry = 2;
    pcs.refList1CountTry = 1;
    l15_rc::CbrRefView list0[2];
    list0[0] = l15_rc::CbrRefView{kSliceB, 2, 8};
    list0[1] = l15_rc::CbrRefView{kSliceB, 1, 11};
    l15_rc::CbrRefView list1[1];
    list1[0] = l15_rc::CbrRefView{kSliceB, 1, 9};  // dist 1 == the list0 winner's dist
    const std::uint8_t q0[2] = {100, 70};
    const std::uint8_t q1[1] = {40};

    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    const int awq = 150;
    const int q = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, awq, 1920, 1080, list0, q0, list1, q1, 8);

    // arf_q = max(0, 70 - 30) = 40; rtc_minq[40]; the tmp-layer delta
    // (3 - 1 = 2) halves twice: (minq[40] + awq + 1) / 2 twice.
    const int arfQ = 40;
    CHECK(rcCtl.arfQ == arfQ);
    const int base = rc::minqTable("rtc_minq", 8)[arfQ];
    int expect = base;
    for (int i = 0; i < 2; ++i) expect = (expect + awq + 1) / 2;
    CHECK(q == expect);

    // The list1 wins case: give list0[1] an INTRA slice so the list1 ref
    // (tmp 1, dist 2) is compared against the seed (tmp 2, dist 2, intra
    // -> best_is_islice TRUE forces the update): q 40 wins.
    l15_rc::CbrRefView list0i[2];
    list0i[0] = l15_rc::CbrRefView{kSliceI, 2, 8};
    list0i[1] = l15_rc::CbrRefView{kSliceI, 2, 9};
    rc::RcControl rcCtl2{};
    rcCtl2.bestQuality = 10;
    rcCtl2.worstQuality = 200;
    const int q2 = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl2, awq, 1920, 1080, list0i, q0, list1, q1, 8);
    const int arfQ2 = std::max(0, (int)q1[0] - 30);
    CHECK(rcCtl2.arfQ == arfQ2);
    const int base2 = rc::minqTable("rtc_minq", 8)[arfQ2];
    int expect2 = base2;
    for (int i = 0; i < 2; ++i) expect2 = (expect2 + awq + 1) / 2;
    CHECK(q2 == expect2);
}

// ---- A9E S8: rc_vbr_cbr.c rc_pick_q_and_bounds_no_stats_cbr
// (:1002-1065) - the one-pass CBR q picker (QFACTOR = 1.1, :1000).
// The composition walks the landed callees (calc_active_worst_quality_
// no_stats_cbr, calc_active_best_quality_no_stats_cbr, the clamps,
// av1_rc_regulate_q, the QFACTOR/refresh blend); the wiring oracle
// recomputes the same chain from the landed callees, and the routing
// arms get their own exact pins.

namespace {

l15_rc::RcControl makeRc8() {
    l15_rc::RcControl rc{};
    rc.bestQuality = 10;
    rc.worstQuality = 200;
    rc.activeWorstQuality = 100;
    rc.avgFrameQindex[0] = 120;
    rc.avgFrameQindex[1] = 120;
    rc.optimalBufferLevel = 80000;
    rc.bufferLevel = 80000;
    rc.startingBufferLevel = 80000;
    rc.avgFrameBandwidth = 50000;
    rc.maxFrameBandwidth = 100000;
    rc.framesSinceKey = 5;
    rc.kfBoost = 400;
    rc.gfuBoost = 300;
    rc.thisKeyFrameForced = 0;
    rc.lastBoostedQindex = 33;
    rc.arfQ = 0;
    return rc;
}

l15_rc::PcsCarrier makePcs8() {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = 1;  // INTER
    pcs.sliceType = l15_rc::kBslice;
    pcs.pictureNumber = 10;
    pcs.temporalLayerIndex = 1;
    pcs.refList0CountTry = 1;
    pcs.refList1CountTry = 0;
    pcs.frameWidth = 1920;
    pcs.frameHeight = 1080;
    pcs.encoderBitDepth = 8;
    pcs.frameOffset = 3;
    pcs.thisFrameTarget = 50000;
    pcs.updateType = l15_rc::kSvtAv1LfUpdate;
    pcs.scClass1 = false;
    return pcs;
}

l15_rc::CbrRefView makeRef8() {
    return l15_rc::CbrRefView{l15_rc::kBslice, 1, 8};
}

int clampI(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace

TEST_CASE("rc_pick_q_and_bounds_no_stats_cbr matches the wiring oracle on a plain INTER frame") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl = makeRc8();
    rc::PcsCarrier pcs = makePcs8();
    l15_rc::CbrRefView refs[1];
    refs[0] = makeRef8();
    const std::uint8_t refQ[1] = {100};
    rc::RcConfig rcCfg{};
    rcCfg.mode = l15_rc::kRcCbr;
    rcCfg.maxQpAllowed = 63;
    rcCfg.minQpAllowed = 0;

    const int q = rc::rcPickQAndBoundsNoStatsCbr(rcCtl, rcCfg, pcs, refs, refQ, nullptr, nullptr, 0, -1);

    // The wiring oracle (the landed callees, the reference's own order).
    const int awq0 = rc::calcActiveWorstQualityNoStatsCbr(rcCtl, pcs, 0);
    const int abq0 = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, awq0, 1920, 1080, refs, refQ, nullptr,
                                                         nullptr, 8);
    const int abq = clampI(abq0, rcCtl.bestQuality, rcCtl.worstQuality);
    const int awq = clampI(awq0, abq, rcCtl.worstQuality);
    CHECK(pcs.bottomIndex == abq);
    CHECK(pcs.topIndex == awq);
    const int qExp = rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, abq, awq, 1920, 1080);
    // ip = -1 -> the intra-refresh blend never runs.
    CHECK(q == qExp);
}

TEST_CASE("rc_pick_q_and_bounds_no_stats_cbr routes the forced-key and max-rate arms") {
    namespace rc = l15_rc;
    // The forced-key arm: q = last_boosted_qindex, no regulate_q.
    {
        rc::RcControl rcCtl = makeRc8();
        rcCtl.thisKeyFrameForced = 1;
        rc::PcsCarrier pcs = makePcs8();
        pcs.frameType = 0;  // KEY
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rcCfg.maxQpAllowed = 63;
        rcCfg.minQpAllowed = 0;
        const int q = rc::rcPickQAndBoundsNoStatsCbr(rcCtl, rcCfg, pcs, nullptr, nullptr, nullptr, nullptr, 0,
                                                     -1);
        CHECK(q == 33);
        // The KEY + forced gate: the top_index qdelta arm is skipped -
        // top_index is the plain clamp of the two active qualities.
        const int awq0 = rc::calcActiveWorstQualityNoStatsCbr(rcCtl, pcs, 0);
        const int abq0 = rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, awq0, 1920, 1080, nullptr, nullptr,
                                                             nullptr, nullptr, 8);
        const int abq = clampI(abq0, rcCtl.bestQuality, rcCtl.worstQuality);
        CHECK(pcs.topIndex == clampI(awq0, abq, rcCtl.worstQuality));
    }
    // The max-rate special case: regulate_q lands above top_index with
    // this_frame_target >= max_frame_bandwidth -> top_index = q. The
    // fixture: the buffer sits above optimal (active_worst ~109 = top)
    // while the q1Frame resonance clamp in adjust_q_cbr RAISES the
    // regulating result back toward q1_frame (190 - max_delta) - the
    // only way q exceeds the clamped active_worst (adjust_q_cbr clamps
    // to rc.worst_quality, not the active one).
    {
        rc::RcControl rcCtl = makeRc8();
        rcCtl.bufferLevel = 1000000;
        rcCtl.maximumBufferSize = 1200000;
        rcCtl.q1Frame = 190;
        rcCtl.prevAvgFrameBandwidth = 50000;  // no bandwidth change -> the clamp runs
        rc::PcsCarrier pcs = makePcs8();
        pcs.thisFrameTarget = 200000000;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rcCfg.maxQpAllowed = 63;
        rcCfg.minQpAllowed = 0;
        l15_rc::CbrRefView refs[1];
        refs[0] = makeRef8();
        const std::uint8_t refQ[1] = {100};
        const int q = rc::rcPickQAndBoundsNoStatsCbr(rcCtl, rcCfg, pcs, refs, refQ, nullptr, nullptr, 0, -1);
        // The top_index arm: q > top -> target >= max_frame_bandwidth ->
        // top_index = q.
        CHECK(q > 109);
        CHECK(pcs.topIndex == q);
    }
}

TEST_CASE("rc_pick_q_and_bounds_no_stats_cbr blends the intra-refresh and the QFACTOR arms") {
    namespace rc = l15_rc;
    // The I_SLICE blend at picture 0 (ip = 100 inside [0, 256)):
    // q1 = q + 20 -> q = (q + q + 20) / 2 = q + 10.
    {
        rc::RcControl rcCtl = makeRc8();
        rc::PcsCarrier pcs = makePcs8();
        pcs.sliceType = l15_rc::kIslice;
        pcs.pictureNumber = 0;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rcCfg.maxQpAllowed = 63;
        rcCfg.minQpAllowed = 0;
        l15_rc::CbrRefView refs[1];
        refs[0] = makeRef8();
        const std::uint8_t refQ[1] = {100};
        const int q = rc::rcPickQAndBoundsNoStatsCbr(rcCtl, rcCfg, pcs, refs, refQ, nullptr, nullptr, 0, 100);
        const int qExp = rc::av1RcRegulateQ(rcCtl, rcCfg, pcs,
                                            clampI(rc::calcActiveBestQualityNoStatsCbr(
                                                       pcs, rcCtl,
                                                       clampI(rc::calcActiveWorstQualityNoStatsCbr(rcCtl, pcs, 0),
                                                              rcCtl.bestQuality, rcCtl.worstQuality),
                                                       1920, 1080, refs, refQ, nullptr, nullptr, 8),
                                                   rcCtl.bestQuality, rcCtl.worstQuality),
                                            clampI(rc::calcActiveWorstQualityNoStatsCbr(rcCtl, pcs, 0),
                                                   rcCtl.bestQuality, rcCtl.worstQuality),
                                            1920, 1080);
        CHECK(q == (qExp + qExp + 20) / 2);
    }
    // The tl-0 QFACTOR blend (non-I, tl 0): q = q + compute_qdelta_by_rate(
    // INTER, awq, 1.1).
    {
        rc::RcControl rcCtl = makeRc8();
        rc::PcsCarrier pcs = makePcs8();
        pcs.temporalLayerIndex = 0;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rcCfg.maxQpAllowed = 63;
        rcCfg.minQpAllowed = 0;
        l15_rc::CbrRefView refs[1];
        refs[0] = makeRef8();
        const std::uint8_t refQ[1] = {100};
        const int q = rc::rcPickQAndBoundsNoStatsCbr(rcCtl, rcCfg, pcs, refs, refQ, nullptr, nullptr, 0, 100);
        const int awq = clampI(rc::calcActiveWorstQualityNoStatsCbr(rcCtl, pcs, 0), rcCtl.bestQuality,
                               rcCtl.worstQuality);
        const int abq = clampI(rc::calcActiveBestQualityNoStatsCbr(pcs, rcCtl, awq, 1920, 1080, refs, refQ,
                                                                   nullptr, nullptr, 8),
                               rcCtl.bestQuality, rcCtl.worstQuality);
        const int qExp = rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, abq, awq, 1920, 1080);
        const int qdelta = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, awq, 1.1, 8, 0);
        CHECK(q == qExp + qdelta);
    }
}
// ---- A9E S9: rc_vbr_cbr.c av1_frame_type_qdelta_org (:1066-1080) +
// get_active_best_quality (:1081-1126) - the two-pass VBR qdelta and the
// GF/ARF active-best walk. The ref-list0 [0] slice type + ref_pic_r0
// thread as parameters (refSlice0 + ref0R0); inter_minq
// (rc_tables.h:130) is the ASSIGN_MINQ_TABLE name target.

TEST_CASE("av1_frame_type_qdelta_org maps the update type to the rate factor") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    // The GF_ARF_LOW arm: layer_depth adjusts the factor.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1IntnlArfUpdate;  // -> GF_ARF_LOW (3)
        pcs.layerDepth = 3;
        pcs.scClass1 = false;
        // factor = 1.5 - (3 - 2) * 0.1 = 1.4.
        const int qdelta = rc::av1FrameTypeQdeltaOrg(pcs, rcCtl, 120, 8);
        const int expect = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 120, 1.4, 8, 0);
        CHECK(qdelta == expect);
    }
    // The floor: layer_depth 8 would push the factor to 0.7 -> clamped 1.0.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1IntnlArfUpdate;
        pcs.layerDepth = 8;
        const int qdelta = rc::av1FrameTypeQdeltaOrg(pcs, rcCtl, 120, 8);
        const int expect = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 120, 1.0, 8, 0);
        CHECK(qdelta == expect);
    }
    // KF_STD: frame_type KEY, factor 2.0.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1KfUpdate;
        const int qdelta = rc::av1FrameTypeQdeltaOrg(pcs, rcCtl, 120, 8);
        const int expect = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 0, 120, 2.0, 8, 0);
        CHECK(qdelta == expect);
    }
    // GF_UPDATE -> GF_ARF_STD (4): factor 2.0, frame INTER.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1GfUpdate;
        const int qdelta = rc::av1FrameTypeQdeltaOrg(pcs, rcCtl, 120, 8);
        const int expect = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 120, 2.0, 8, 0);
        CHECK(qdelta == expect);
    }
}

TEST_CASE("get_active_best_quality walks the leaf / boost / pyramid arms") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    rcCtl.framesSinceKey = 5;
    rcCtl.avgFrameQindex[1] = 100;  // the INTER average
    rcCtl.gfuBoost = 1000;
    // The leaf arm: a LF_UPDATE frame -> inter_minq[active_worst].
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1LfUpdate;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, 150, 1.0, 0.0, 8);
        CHECK(q == rc::minqTable("inter_minq", 8)[150]);
    }
    // The overlay arm: same table read.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1OverlayUpdate;
        pcs.isOverlay = true;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, 150, 1.0, 0.0, 8);
        CHECK(q == rc::minqTable("inter_minq", 8)[150]);
    }
    // The GF/ARF arm: q starts at min(avg INTER 100, awq 150) = 100;
    // best = get_gf_active_quality_tpl_la(100); min_boost =
    // get_gf_high_motion_quality(100); arf_boost_factor 1.0 (the ref
    // slice is B) -> best = min_boost - boost.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1GfUpdate;
        pcs.ref0SliceType = rc::kBslice;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, 150, 1.0, 0.0, 8);
        const int base = rc::getGfActiveQualityTplLa(rcCtl, 100, 8);
        const int minBoost = rc::getGfHighMotionQuality(100, 8);
        const int expect = minBoost - (minBoost - base);
        CHECK(q == expect);
        CHECK(q == base);
    }
    // The 1.3 arf_boost_factor: ref slice I + ref r0 - r0 >= 0.08.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1GfUpdate;
        pcs.ref0SliceType = rc::kIslice;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, 150, 1.0, 0.0, 8);
        const int base = rc::getGfActiveQualityTplLa(rcCtl, 100, 8);
        const int minBoost = rc::getGfHighMotionQuality(100, 8);
        const int expect = minBoost - (int)((minBoost - base) * 1.3);
        CHECK(q == expect);
    }
    // The exact threshold: ref r0 - r0 = double(0.08) EXACTLY (r0 = 0,
    // ref r0 = the 0.08 literal's own double) -> the factor applies (>=).
    // (A 1.08/1.0 pair lands at 0.08000000000000007 - ABOVE the literal -
    // which is a just-above control, not the boundary, and lets a
    // > mutant survive.)
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1GfUpdate;
        pcs.ref0SliceType = rc::kIslice;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, 150, 0.08, 0.0, 8);
        const int base = rc::getGfActiveQualityTplLa(rcCtl, 100, 8);
        const int minBoost = rc::getGfHighMotionQuality(100, 8);
        const int expect = minBoost - (int)((minBoost - base) * 1.3);
        CHECK(q == expect);
    }
    // The intrl-arf pyramid: layer_depth halvings toward active_worst.
    {
        rc::PcsCarrier pcs{};
        pcs.updateType = rc::kSvtAv1IntnlArfUpdate;
        pcs.layerDepth = 3;
        pcs.ref0SliceType = rc::kBslice;
        const int awq = 150;
        const int q = rc::getActiveBestQuality(pcs, rcCtl, awq, 1.0, 0.0, 8);
        const int base = rc::getGfActiveQualityTplLa(rcCtl, 100, 8);
        const int minBoost = rc::getGfHighMotionQuality(100, 8);
        int expect = minBoost - (minBoost - base);
        for (int h = 3; h > 1; --h) expect = (expect + awq + 1) / 2;
        CHECK(q == expect);
    }
}
// ---- A9E S10: rc_vbr_cbr.c adjust_active_best_and_worst_quality_org
// (:1127-1157) + get_q (:1158-1186) ----
// STATIC_KF_GROUP_THRESH (rc_process.h:33) = 99.

TEST_CASE("adjust_active_best_and_worst_quality_org applies the extend arms") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;

    // The composition's tail (the qdelta + the clamps) shared by the
    // oracle below: awq = clamp(max(awq + qdelta, abq), abq, 200) with
    // the qdelta from the landed av1FrameTypeQdeltaOrg.
    auto oracleTail = [&](const rc::PcsCarrier& pcs, int awqPre, int abqPre, int* awq, int* abq) {
        const int qdelta = rc::av1FrameTypeQdeltaOrg(pcs, rcCtl, awqPre, 8);
        *abq = std::min(std::max(abqPre, rcCtl.bestQuality), rcCtl.worstQuality);
        *awq = std::min(std::max(std::max(awqPre + qdelta, *abq), *abq), rcCtl.worstQuality);
    };

    // The intra arm: extend_minq + extend_minq_fast off the best, half
    // the extend_maxq on the worst.
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;  // KEY
        pcs.transitionPresent = 0;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 20;
        twopass.extendMinqFast = 4;
        int awq = 150;
        int abq = 60;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, false);
        int awqO, abqO;
        oracleTail(pcs, 150 + 10, 60 - 10, &awqO, &abqO);
        CHECK(abq == abqO);
        CHECK(awq == awqO);
    }
    // The else arm: half the minq extension, the FULL maxq extension.
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;  // INTER
        pcs.transitionPresent = 0;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 21;
        twopass.extendMinqFast = 3;
        int awq = 150;
        int abq = 60;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, false);
        int awqO, abqO;
        oracleTail(pcs, 150 + 21, 60 - (9 / 2), &awqO, &abqO);
        CHECK(abq == abqO);
        CHECK(awq == awqO);
    }
    // transition_present == 1: NO extension at all.
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.transitionPresent = 1;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 21;
        twopass.extendMinqFast = 3;
        int awq = 150;
        int abq = 60;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, false);
        int awqO, abqO;
        oracleTail(pcs, 150, 60, &awqO, &abqO);
        CHECK(abq == abqO);
        CHECK(awq == awqO);
        CHECK(abq == 60);
    }
    // The is_ref / short-clip / gop-const variants of the intra arm.
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.transitionPresent = 0;
        pcs.isRef = true;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 20;
        twopass.extendMinqFast = 4;
        int awq = 150;
        int abq = 60;
        // gop_constraint_rc && is_ref -> the intra arm.
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, true, false);
        CHECK(abq == 50);
        int awqO, abqO;
        oracleTail(pcs, 160, 50, &awqO, &abqO);
        CHECK(awq == awqO);
    }
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.transitionPresent = 0;
        pcs.temporalLayerIndex = 1;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 20;
        twopass.extendMinqFast = 4;
        int awq = 150;
        int abq = 60;
        // tl < 2 && is_short_clip -> the intra arm.
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, true);
        CHECK(abq == 50);
        int awqO, abqO;
        oracleTail(pcs, 160, 50, &awqO, &abqO);
        CHECK(awq == awqO);
    }
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.transitionPresent = 0;
        pcs.isRef = true;
        rc::TwoPassCarrier twopass{};
        twopass.extendMinq = 6;
        twopass.extendMaxq = 20;
        twopass.extendMinqFast = 4;
        int awq = 150;
        int abq = 60;
        // is_ref && !is_short_clip -> the intra arm.
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, false);
        CHECK(abq == 50);
        int awqO, abqO;
        oracleTail(pcs, 160, 50, &awqO, &abqO);
        CHECK(awq == awqO);
    }
    // The best over the worst: the max pulls the worst to the best, then
    // the clamps hold (updateType LF -> the 1.0 factor, small delta).
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.updateType = rc::kSvtAv1LfUpdate;
        pcs.transitionPresent = 1;
        rc::TwoPassCarrier twopass{};
        int awq = 20;
        int abq = 120;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awq, &abq, 8, false, false);
        CHECK(abq == 120);
        CHECK(awq == 120);
    }
}

TEST_CASE("get_q picks the zeromotion shortcut or the regulated q") {
    namespace rc = l15_rc;
    rc::RcConfig rcCfg{};
    rcCfg.mode = l15_rc::kRcVbr;
    // The zeromotion shortcut: KEY + kf_zeromotion_pct >= 99 +
    // frames_to_key > 1 -> q = active_best.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.framesToKey = 5;
        rc::TwoPassCarrier twopass{};
        twopass.kfZeroMotionPct = 99;
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        pcs.frameWidth = 1920;
        pcs.frameHeight = 1080;
        pcs.encoderBitDepth = 8;  // a mutant taking the regulate path returns 150, not 60
        const int q = rc::getQ(pcs, rcCtl, twopass, rcCfg, 150, 60);
        CHECK(q == 60);
    }
    // The boundary: kf_zeromotion_pct 98 (< 99) -> the regulate path.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.framesToKey = 5;
        rcCtl.maxFrameBandwidth = 100000;
        for (int i = 0; i <= 6; ++i) rcCtl.rateCorrectionFactors[i] = 1.0;
        rc::TwoPassCarrier twopass{};
        twopass.kfZeroMotionPct = 98;
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        pcs.frameWidth = 1920;
        pcs.frameHeight = 1080;
        pcs.encoderBitDepth = 8;  // the bd-0 default branch inverts the q->bits walk
        pcs.thisFrameTarget = 1000;  // the per-Mb demand sits below every q's bits
        const int q = rc::getQ(pcs, rcCtl, twopass, rcCfg, 150, 60);
        // The wiring oracle: the landed regulate_q with the same inputs,
        // then the active_best floor.
        const int reg = rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, 60, 150, 1920, 1080);
        CHECK(q == std::max(reg, 60));
    }
    // The max-rate cap: q > active_worst and target < max bandwidth ->
    // q = active_worst. (Same construction as the S8 finding: the
    // regulate result is raised past active_worst by the CBR clamp arm;
    // here the plain regulate path is pinned at its own ceiling.)
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.framesToKey = 5;
        rcCtl.maxFrameBandwidth = 100;
        rc::TwoPassCarrier twopass{};
        twopass.kfZeroMotionPct = 0;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.frameWidth = 1920;
        pcs.frameHeight = 1080;
        pcs.thisFrameTarget = 50;  // < max_frame_bandwidth
        const int q = rc::getQ(pcs, rcCtl, twopass, rcCfg, 150, 60);
        // The AOMMAX floor: q never drops below active_best.
        CHECK(q >= 60);
    }
}
// ---- A9E S11: rc_vbr_cbr.c rc_pick_q_and_bounds (:1187-1262) - the
// two-pass VBR picker: the r0-qstep base-layer arm, the pyramid /
// get_active_best_quality non-base arm, the gf/arf worst pull, the
// adjust-org + get_q composition and the max-rate worst rewrite.

namespace {

l15_rc::RcControl makeRc11() {
    l15_rc::RcControl rc{};
    rc.bestQuality = 10;
    rc.worstQuality = 200;
    rc.activeWorstQuality = 150;
    rc.avgFrameQindex[0] = 120;
    rc.avgFrameQindex[1] = 120;
    rc.maxFrameBandwidth = 100000;
    rc.framesSinceKey = 5;
    rc.framesToKey = 5;
    rc.gfuBoost = 1000;
    rc.kfBoost = 400;
    rc.activeBestQuality[0] = 40;
    rc.activeBestQuality[1] = 50;
    rc.arfQ = 0;
    return rc;
}

l15_rc::PcsCarrier makePcs11() {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = 1;  // INTER
    pcs.sliceType = l15_rc::kBslice;
    pcs.pictureNumber = 10;
    pcs.temporalLayerIndex = 0;
    pcs.hierarchicalLevels = 2;
    pcs.layerDepth = 1;
    pcs.updateType = l15_rc::kSvtAv1LfUpdate;
    pcs.frameWidth = 1920;
    pcs.frameHeight = 1080;
    pcs.encoderBitDepth = 8;
    pcs.frameOffset = 3;
    pcs.thisFrameTarget = 50000;
    pcs.r0 = 0.5;  // the qstep ratio 0.636 lands the base qindex BELOW the active worst
    pcs.ref0SliceType = l15_rc::kBslice;
    pcs.scClass1 = false;
    return pcs;
}

}  // namespace

TEST_CASE("rc_pick_q_and_bounds base layer: the r0 qstep arm") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl = makeRc11();
    rc::PcsCarrier pcs = makePcs11();
    rc::RcConfig rcCfg{};
    rcCfg.mode = l15_rc::kRcVbr;
    rc::TwoPassCarrier twopass{};
    twopass.kfZeroMotionPct = 0;
    for (int i = 0; i <= 6; ++i) rcCtl.rateCorrectionFactors[i] = 1.0;

    const int q = rc::rcPickQAndBounds(rcCtl, pcs, rcCfg, twopass, 1.0, 0, 1);

    // The wiring oracle: the base-layer arm only.
    const double weight = rc::kR0Weight[1];  // !intra -> BASE
    double qstepRatio = std::sqrt(pcs.r0) * weight * rc::kQpScaleCompressWeight[0];
    // compress strength 0 -> no clamp.
    const int qstep = rc::getQIndexFromQstepRatio(150, qstepRatio, 8);
    CHECK(rcCtl.arfQ == qstep);  // !intra -> the arf_q write
    int abq = std::min(std::max(qstep, rcCtl.bestQuality), 150);
    CHECK(pcs.bottomIndex == abq);
    // The rest rides adjust-org (transition_present 0 + the qdelta) +
    // get_q + the max-rate gate (50000 < 100000 -> no rewrite).
    int awq = (abq + 3 * 150 + 2) / 4;
    int awqAdj = awq;
    int abqAdj = abq;
    rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awqAdj, &abqAdj, 8, false, false);
    const int qExp = std::max(rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, abqAdj, awqAdj, 1920, 1080), abqAdj);
    CHECK(q == qExp);
    CHECK(pcs.topIndex == awqAdj);
}

TEST_CASE("rc_pick_q_and_bounds non-base: the pyramid and the gf/arf pull") {
    namespace rc = l15_rc;
    // tl 1, layer_depth 3 (a pyramid level): the active_best_quality
    // [level-1] + the non-base weights.
    {
        rc::RcControl rcCtl = makeRc11();
        rc::PcsCarrier pcs = makePcs11();
        pcs.temporalLayerIndex = 1;
        pcs.layerDepth = 3;
        pcs.updateType = l15_rc::kSvtAv1ArfUpdate;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rc::TwoPassCarrier twopass{};
        for (int i = 0; i <= 6; ++i) rcCtl.rateCorrectionFactors[i] = 1.0;

        const int q = rc::rcPickQAndBounds(rcCtl, pcs, rcCfg, twopass, 1.0, 0, 1);

        const int w1 = rc::kNonBaseQindexWeightRef[2];
        const int w2 = rc::kNonBaseQindexWeightWq[2];
        int abq = (w1 * (rcCtl.activeBestQuality[2] + 1) + (w2 * 150) + ((w1 + w2) / 2)) / (w1 + w2);
        // The gf/arf pull (ARF_UPDATE, not overlay).
        int awq = (abq + 3 * 150 + 2) / 4;
        int awqAdj = awq;
        int abqAdj = abq;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awqAdj, &abqAdj, 8, false, false);
        const int qExp = std::max(rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, abqAdj, awqAdj, 1920, 1080), abqAdj);
        CHECK(q == qExp);
        CHECK(pcs.bottomIndex == abqAdj);
        CHECK(pcs.topIndex == awqAdj);
        // The ARF arm writes rc->arf_q = q.
        CHECK(rcCtl.arfQ == q);
    }
    // The non-pyramid branch (layer_depth 1): get_active_best_quality.
    {
        rc::RcControl rcCtl = makeRc11();
        rc::PcsCarrier pcs = makePcs11();
        pcs.temporalLayerIndex = 1;
        pcs.layerDepth = 1;
        pcs.updateType = l15_rc::kSvtAv1GfUpdate;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rc::TwoPassCarrier twopass{};
        for (int i = 0; i <= 6; ++i) rcCtl.rateCorrectionFactors[i] = 1.0;

        const int q = rc::rcPickQAndBounds(rcCtl, pcs, rcCfg, twopass, 1.0, 0, 1);

        int abq = rc::getActiveBestQuality(pcs, rcCtl, 150, 1.0, pcs.r0, 8);
        int awq = (abq + 3 * 150 + 2) / 4;
        int awqAdj = awq;
        int abqAdj = abq;
        rc::adjustActiveBestAndWorstQualityOrg(pcs, rcCtl, twopass, &awqAdj, &abqAdj, 8, false, false);
        const int qExp = std::max(rc::av1RcRegulateQ(rcCtl, rcCfg, pcs, abqAdj, awqAdj, 1920, 1080), abqAdj);
        CHECK(q == qExp);
    }
    // The sc_class1 half-arm: sc_class1 && passes == 1 && KEY -> the
    // qstep qindex halves.
    {
        rc::RcControl rcCtl = makeRc11();
        rc::PcsCarrier pcs = makePcs11();
        pcs.frameType = 0;  // KEY
        pcs.scClass1 = true;
        pcs.updateType = l15_rc::kSvtAv1KfUpdate;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rc::TwoPassCarrier twopass{};
        for (int i = 0; i <= 6; ++i) rcCtl.rateCorrectionFactors[i] = 1.0;

        const int q = rc::rcPickQAndBounds(rcCtl, pcs, rcCfg, twopass, 1.0, 0, 1);

        const double weight = rc::kR0Weight[0];  // intra -> I_SLICE weight
        const double qstepRatio = std::sqrt(pcs.r0) * weight * rc::kQpScaleCompressWeight[0];
        int qstep = rc::getQIndexFromQstepRatio(150, qstepRatio, 8);
        qstep /= 2;
        int abq = std::min(std::max(qstep, rcCtl.bestQuality), 150);
        CHECK(rcCtl.arfQ == 0);  // intra -> no arf_q write
        CHECK(pcs.bottomIndex == abq);
        CHECK(q > 0);
    }
}
// ---- A9E S12: rc_vbr_cbr.c svt_av1_rc_calc_qindex_rate_control
// (:1282-1348) - the mode router + the ref-q bound arms + the CR tail.

namespace {

// The min-ref fixtures shared by the three bound arms.
l15_rc::CbrRefView s12List0[2];
l15_rc::CbrRefView s12List1[1];
std::uint8_t s12Q0[2];
std::uint8_t s12Q1[1];
int s12T0[2];
int s12T1[1];
std::uint64_t s12RefDist[4];
std::uint32_t s12CurDist[4];

void s12Fill() {
    s12List0[0] = l15_rc::CbrRefView{l15_rc::kBslice, 1, 8};
    s12List0[1] = l15_rc::CbrRefView{l15_rc::kBslice, 1, 11};
    s12List1[0] = l15_rc::CbrRefView{l15_rc::kBslice, 1, 12};
    s12Q0[0] = 100;
    s12Q0[1] = 90;
    s12Q1[0] = 110;
    s12T0[0] = l15_rc::kBslice;
    s12T0[1] = l15_rc::kBslice;
    s12T1[0] = l15_rc::kBslice;
    for (int i = 0; i < 4; ++i) {
        s12RefDist[i] = 100;
        s12CurDist[i] = 100;
    }
}

l15_rc::RcControl makeRc12() {
    l15_rc::RcControl rc{};
    rc.bestQuality = 10;
    rc.worstQuality = 200;
    rc.activeWorstQuality = 150;
    rc.avgFrameQindex[0] = 120;
    rc.avgFrameQindex[1] = 120;
    rc.maxFrameBandwidth = 100000;
    rc.framesSinceKey = 5;
    rc.framesToKey = 5;
    rc.gfuBoost = 1000;
    rc.kfBoost = 400;
    rc.arfQ = 0;
    for (int i = 0; i <= 6; ++i) rc.rateCorrectionFactors[i] = 1.0;
    return rc;
}

l15_rc::PcsCarrier makePcs12() {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = 1;
    pcs.sliceType = l15_rc::kBslice;
    pcs.pictureNumber = 10;
    pcs.temporalLayerIndex = 1;
    pcs.hierarchicalLevels = 2;
    pcs.layerDepth = 1;
    pcs.updateType = l15_rc::kSvtAv1LfUpdate;
    pcs.frameWidth = 1920;
    pcs.frameHeight = 1080;
    pcs.encoderBitDepth = 8;
    pcs.frameOffset = 3;
    pcs.thisFrameTarget = 50000;
    pcs.r0 = 100.0;
    pcs.ref0SliceType = l15_rc::kBslice;
    pcs.refList0CountTry = 2;
    pcs.refList1CountTry = 1;
    pcs.transitionPresent = 1;
    pcs.scClass1 = false;
    return pcs;
}

}  // namespace

TEST_CASE("rc_calc_qindex_rate_control routes the mode and the ref-q bounds") {
    namespace rc = l15_rc;
    s12Fill();
    // The VBR path with the tl != 0 bound: limit 0 (gop off) -> the q
    // floor is min(ref lists) - 0.
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0, s12List1,
                                                      s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0, -1, 2,
                                                      256, 0, false);
        // The picker result clamped, then the bound: min(100, 90, 110)
        // over USED (tmp 1 < tl 1? NO - 1 < 1 false!) -> no usable ref ->
        // -1 -> MAX(q, -1-0) = q. The bound arm is a no-op here; pin the
        // base_q_idx = the clamped picker q.
        CHECK(pcs.baseQIdx == baseQ);
        CHECK(baseQ >= 10);
        CHECK(baseQ <= 200);
    }
    // The bound FIRING: tl 2 makes the refs used (1 < 2) -> min 90 ->
    // the floor max(q, 90 - 0).
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        pcs.temporalLayerIndex = 2;
        pcs.layerDepth = 2;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0, s12List1,
                                                      s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0, -1, 2,
                                                      256, 0, false);
        CHECK(baseQ >= 90);
        CHECK(pcs.baseQIdx == baseQ);
    }
    // The CBR path with the limit-4 bound: the min ref 90 -> the floor
    // max(q, 86).
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        pcs.temporalLayerIndex = 2;
        pcs.layerDepth = 2;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0, s12List1,
                                                      s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0, -1, 2,
                                                      256, 0, false);
        CHECK(baseQ >= 86);
        CHECK(pcs.baseQIdx == baseQ);
    }
    // The transition arm: tl 0, INTER, transition_present != 1, the
    // gop off: cur == ref -> limit 25 (the content-change gate fails)
    // -> the floor max(q, ref_base - 100).
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        pcs.temporalLayerIndex = 0;
        pcs.transitionPresent = 0;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0, s12List1,
                                                      s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0, -1, 2,
                                                      256, 0, false);
        // ref_base = 100 (list0[0] non-intra); the list1 gate needs
        // slice B + count -> 110 -> max(100, 110) = 110? NO - the list1
        // arm reads ref_base_q_idx[1][0] only when ref_slice_type[1][0]
        // != I - 110; MAX(100, 110) = 110 -> floor = 110 - 100 = 10.
        CHECK(baseQ >= 10);
        CHECK(pcs.baseQIdx == baseQ);
    }
    // The content-change gate: cur_dist > 3 * ref_dist -> limit 6 ->
    // the floor max(q, 110 - 24).
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        pcs.temporalLayerIndex = 0;
        pcs.transitionPresent = 0;
        for (int i = 0; i < 4; ++i) s12CurDist[i] = 1000;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0, s12List1,
                                                      s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0, -1, 2,
                                                      256, 0, false);
        CHECK(baseQ >= 86);
        CHECK(pcs.baseQIdx == baseQ);
        for (int i = 0; i < 4; ++i) s12CurDist[i] = 100;
    }
    // The r0 disjunct ALONE (cur == ref, so the 3x gate fails): r0 above
    // the ref r0 -> limit 6. The high list-1 base q makes the floor bind
    // above the picker q (the base arm clamps at 150): the floor is
    // 200 - 24 = 176 (the reference) vs 200 - 100 = 100 (the mutant).
    {
        rc::RcControl rcCtl = makeRc12();
        rc::PcsCarrier pcs = makePcs12();
        pcs.temporalLayerIndex = 0;
        pcs.transitionPresent = 0;
        pcs.r0 = 100.5;
        s12Q1[0] = 200;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.minQpAllowed = 0;
        rcCfg.maxQpAllowed = 63;
        rc::TwoPassCarrier twopass{};
        rc::CrRefreshCarrier cr{};
        const int baseQ = rc::rcCalcQindexRateControl(rcCtl, rcCfg, pcs, twopass, cr, s12List0, s12T0, s12Q0,
                                                      s12List1, s12T1, s12Q1, s12RefDist, s12CurDist, 4, 100.0,
                                                      -1, 2, 256, 0, false);
        CHECK(baseQ == 176);
        CHECK(pcs.baseQIdx == 176);
        s12Q1[0] = 110;
    }
}