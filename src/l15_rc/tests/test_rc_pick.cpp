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
