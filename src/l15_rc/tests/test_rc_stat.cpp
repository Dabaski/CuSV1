#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "rc_arith.h"

// A9E S1: the pass2_strategy.c tails
//   av1_gop_bit_allocation_same_pred (pass2_strategy.c:226-237) - the
//     equal-prediction distribution (the ENC_SECOND_PASS routing arm).
//   gf_group_rate_assingment (pass2_strategy.c:475-510) - the composition
//     over the landed calculate_gf_stats + calculate_total_gf_group_bits +
//     calculate_active_worst_quality, the kf_group_error_left decrement,
//     the reset_fpf_position rewind (folded as the walk position) and the
//     same_pred / av1_gop_bit_allocation routing.
//   svt_aom_process_rc_stat (pass2_strategy.c:847-879) - the pass2 driver:
//     the landed process_first_pass_stats, the intra+idr kf path
//     (lap_rc_init + kf_group_rate_assingment), is_new_gf_group and the
//     gated kf_group_error_left rewrite + gf_group_rate_assingment.
//   reset_fpf_position (:33-36) is FOLDED: the landed walk-position model
//     (TwoPassCarrier.statsInPos) already rewinds at every call site, and
//     the body is one assignment - covered by the composition tests.
//
// FLOAT DISCIPLINE: doubles at 1e-9 ABSOLUTE (the module convention);
// integer outputs pinned exactly. SliceType (definitions.h:1873-1878):
// B_SLICE = 0, I_SLICE = 1. EncPass (sequence_control_set.h:26-30):
// ENC_SINGLE_PASS = 0, ENC_FIRST_PASS = 1, ENC_SECOND_PASS = 2.

namespace {

constexpr int kSliceB = 0;  // B_SLICE
constexpr int kSliceI = 1;  // I_SLICE

l15_rc::PcsCarrier makePcs() {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = 1;  // INTER_FRAME
    pcs.sliceType = kSliceB;
    pcs.pictureNumber = 0;
    pcs.gfInterval = 4;
    pcs.idrFlag = false;
    pcs.updateType = 0;
    return pcs;
}

l15_rc::RcControl makeRc() {
    l15_rc::RcControl rc{};
    rc.framesToKey = 10;
    rc.avgFrameBandwidth = 10000;
    rc.maxFrameBandwidth = 50000;
    rc.baselineGfInterval = 4;
    rc.bestQuality = 0;
    rc.worstQuality = 255;
    rc.activeWorstQuality = 128;
    rc.gfuBoost = 300;
    rc.kfBoost = 400;
    rc.framesSinceKey = 1;
    rc.vbrBitsOffTarget = 0;
    return rc;
}

l15_rc::TwoPassCarrier makeTwopass(const std::vector<l15_rc::FirstpassStatsCarrier>& stats) {
    l15_rc::TwoPassCarrier twopass{};
    twopass.statsIn = stats.data();
    twopass.statsInCount = (int)stats.size();
    twopass.statsInPos = 0;
    twopass.hasTotalStats = true;
    twopass.kfGroupBits = 800;
    twopass.kfGroupErrorLeft = 400;
    twopass.modifiedErrorMin = 0.0;
    twopass.modifiedErrorMax = 0.0;
    twopass.modifiedErrorLeft = 0.0;
    twopass.extendMinq = 0;
    twopass.extendMaxq = 0;
    twopass.extendMinqFast = 0;
    return twopass;
}

std::vector<l15_rc::FirstpassStatsCarrier> makeStats(int n) {
    std::vector<l15_rc::FirstpassStatsCarrier> stats;
    for (int k = 0; k < n; ++k) {
        l15_rc::FirstpassStatsCarrier s{};
        s.frame = (double)k;
        s.codedError = 1000.0 + 100.0 * k;
        s.duration = 1.0;
        s.count = 1.0;
        s.statStruct.poc = (std::uint64_t)k;
        s.statStruct.totalNumBits = (std::uint64_t)(1000 + 100 * k);
        s.statStruct.qindex = 128;
        stats.push_back(s);
    }
    return stats;
}

void fillGfGroup(l15_rc::GfGroupMemberView* gfGroup, int n, std::uint64_t baseNumBits, int sentinel) {
    for (int i = 0; i < n; ++i) {
        gfGroup[i] = l15_rc::GfGroupMemberView{};
        gfGroup[i].totalNumBits = baseNumBits * (std::uint64_t)(i + 1);
        gfGroup[i].baseFrameTarget = sentinel;
    }
}

l15_rc::RcConfig makeRcCfg() {
    l15_rc::RcConfig rcCfg{};
    rcCfg.underShootPct = 25;
    rcCfg.overShootPct = 25;
    rcCfg.bestAllowedQ = 0;
    rcCfg.worstAllowedQ = 255;
    return rcCfg;
}

}  // namespace

TEST_CASE("av1_gop_bit_allocation_same_pred distributes gf_group_bits by total_num_bits") {
    // The reference: frame_index = (slice_type == I_SLICE) ? 1 : 0; then
    // base_frame_target = (int)(gf_group_bits * total_num_bits / gf_group_err)
    // for idx in [frame_index, gf_interval).
    const std::uint64_t numBits[4] = {460, 920, 1380, 1840};

    l15_rc::PcsCarrier pcs = makePcs();
    l15_rc::GfGroupMemberView gfGroup[4];
    for (int i = 0; i < 4; ++i) {
        gfGroup[i] = l15_rc::GfGroupMemberView{};
        gfGroup[i].totalNumBits = numBits[i];
        gfGroup[i].baseFrameTarget = -777;
    }
    // B_SLICE -> frame_index 0: every member is written.
    l15_rc::av1GopBitAllocationSamePred(pcs, gfGroup, 9200, 4600.0);
    for (int i = 0; i < 4; ++i) {
        const int expect = (int)(9200 * numBits[i] / 4600.0);
        CHECK(gfGroup[i].baseFrameTarget == expect);
    }
    CHECK(gfGroup[0].baseFrameTarget == 920);
    CHECK(gfGroup[1].baseFrameTarget == 1840);
    CHECK(gfGroup[2].baseFrameTarget == 2760);
    CHECK(gfGroup[3].baseFrameTarget == 3680);

    // I_SLICE -> frame_index 1: member 0 is left untouched.
    l15_rc::PcsCarrier pcsI = makePcs();
    pcsI.sliceType = kSliceI;
    l15_rc::GfGroupMemberView gfGroupI[4];
    for (int i = 0; i < 4; ++i) {
        gfGroupI[i] = l15_rc::GfGroupMemberView{};
        gfGroupI[i].totalNumBits = numBits[i];
        gfGroupI[i].baseFrameTarget = -777;
    }
    l15_rc::av1GopBitAllocationSamePred(pcsI, gfGroupI, 9200, 4600.0);
    CHECK(gfGroupI[0].baseFrameTarget == -777);
    for (int i = 1; i < 4; ++i) {
        const int expect = (int)(9200 * numBits[i] / 4600.0);
        CHECK(gfGroupI[i].baseFrameTarget == expect);
    }

    // Truncation is the reference's own (int) cast - not a rounding call:
    // 9200 * 100 / 3000.0 = 306.66.. -> 306.
    l15_rc::GfGroupMemberView g2[2];
    g2[0] = l15_rc::GfGroupMemberView{};
    g2[0].totalNumBits = 100;
    g2[1] = l15_rc::GfGroupMemberView{};
    l15_rc::PcsCarrier pcs2 = makePcs();
    pcs2.gfInterval = 2;
    l15_rc::av1GopBitAllocationSamePred(pcs2, g2, 9200, 3000.0);
    CHECK(g2[0].baseFrameTarget == 306);
}

TEST_CASE("gf_group_rate_assignment composes the walk + total bits + the two-pass routing") {
    // The ENC_SECOND_PASS arm routes to same_pred; the total is the landed
    // calculate_total_gf_group_bits over the stats walk. WALK CONVENTION:
    // thisFrame is the ALREADY-CONSUMED frame, so the walk position starts
    // PAST it (statsInPos = 1 - the same state a caller's input_stats left).
    const std::vector<l15_rc::FirstpassStatsCarrier> stats = makeStats(8);
    l15_rc::TwoPassCarrier twopass = makeTwopass(stats);
    twopass.statsInPos = 1;
    twopass.kfGroupBits = 9200;
    twopass.kfGroupErrorLeft = 4600;
    l15_rc::RcControl rc = makeRc();
    l15_rc::PcsCarrier pcs = makePcs();
    l15_rc::GfGroupMemberView gfGroup[4];
    fillGfGroup(gfGroup, 4, 460, -777);
    const l15_rc::FirstpassStatsCarrier thisFrame = stats[0];
    l15_rc::GfGroupStatsCarrier gfStats{};
    int useAltRef = -1;

    l15_rc::gfGroupRateAssignment(pcs, rc, twopass, thisFrame, gfGroup, gfStats,
                                  useAltRef, 2 /* passes = 2 */, true /* encSecondPass */, false /* lapRc */,
                                  190 /* vbrmaxSection */, 4 /* hierarchicalLevels */, 51 /* intraPeriodLength */,
                                  16 /* framesInSw */, 0 /* ladMg */, 500000 /* targetBitRate */, 68 /* mbRows */,
                                  8 /* encoderBitDepth */, false /* firstPassDownsample */, 1920, 1080, 25, 25,
                                  false /* gopConstraintRc */);

    // rc->gf_group_bits = calculate_total_gf_group_bits(...): kf 9200>0, err
    // left 4600>0, non-lap -> 9200 * (4600/4600) = 9200; the kf-group clamp
    // is not reached (9200 == kf_group_bits) and the max-bits clip is not
    // reached (19000 * 4 > 9200).
    CHECK(rc.gfGroupBits == 9200);
    // twopass->kf_group_bits consumed by the group allocation.
    CHECK(twopass.kfGroupBits == 0);
    // twopass->kf_group_error_left -= (int64_t)gf_group_err.
    CHECK(twopass.kfGroupErrorLeft == 0);
    // The walk rewound to the entry position (reset_fpf_position).
    CHECK(twopass.statsInPos == 1);
    // The group stats walk: this_frame + gf_interval(4) more frames'
    // modified errors - stats[0..3] = 1000+1100+1200+1300.
    CHECK(std::fabs(gfStats.gfGroupErr - 4600.0) < 1e-9);
    CHECK(useAltRef == 1);
    // The same_pred arm: base_frame_target = (int)(9200 * n_i / 4600.0).
    CHECK(gfGroup[0].baseFrameTarget == 920);
    CHECK(gfGroup[1].baseFrameTarget == 1840);
    CHECK(gfGroup[2].baseFrameTarget == 2760);
    CHECK(gfGroup[3].baseFrameTarget == 3680);
}

TEST_CASE("gf_group_rate_assignment routes the one-pass arm to gop_bit_allocation") {
    // passes != 2 or static_config.pass != ENC_SECOND_PASS -> the landed
    // av1_gop_bit_allocation runs (the boost-bits allocation), NOT
    // same_pred. The routing discriminator: the member targets differ from
    // the same_pred values above.
    const std::vector<l15_rc::FirstpassStatsCarrier> stats = makeStats(8);
    l15_rc::TwoPassCarrier twopass = makeTwopass(stats);
    twopass.statsInPos = 1;
    twopass.kfGroupBits = 9200;
    twopass.kfGroupErrorLeft = 4600;
    l15_rc::RcControl rc = makeRc();
    l15_rc::PcsCarrier pcs = makePcs();
    l15_rc::GfGroupMemberView gfGroup[4];
    fillGfGroup(gfGroup, 4, 460, -777);
    const l15_rc::FirstpassStatsCarrier thisFrame = stats[0];
    l15_rc::GfGroupStatsCarrier gfStats{};
    int useAltRef = -1;

    l15_rc::gfGroupRateAssignment(pcs, rc, twopass, thisFrame, gfGroup, gfStats,
                                  useAltRef, 1 /* passes = 1: one-pass */, false /* encSecondPass */, false,
                                  190, 2 /* hierarchicalLevels: the (1 << h) group interval fits 4 members */,
                                  51, 16, 0, 500000, 68, 8, false, 1920, 1080, 25, 25, false);

    // The total still came out of calculate_total_gf_group_bits.
    CHECK(rc.gfGroupBits == 9200);
    CHECK(twopass.statsInPos == 1);
    // The gop_bit_allocation arm wrote SOMETHING - and not the same_pred
    // values (the routing discriminator; the allocation itself is the
    // landed callee's own test surface).
    const bool samePredValues = gfGroup[0].baseFrameTarget == 920 && gfGroup[1].baseFrameTarget == 1840 &&
        gfGroup[2].baseFrameTarget == 2760 && gfGroup[3].baseFrameTarget == 3680;
    CHECK_FALSE(samePredValues);
    // The allocator consumes gf_group_bits: the first member always gets
    // the base frame bits, so the sentinel cannot survive.
    CHECK(gfGroup[0].baseFrameTarget != -777);
}

TEST_CASE("process_rc_stat composes the non-kf path with exact pins") {
    // INTER frame: the kf path is skipped entirely; is_new_gf_group opens
    // (gf_update_due) and gf_group_rate_assingment runs over the pristine
    // walk (position 0, this_frame = stats[0]) - the exact same numbers as
    // the direct composition test, proving the driver wires the same
    // pieces in the reference's order.
    const std::vector<l15_rc::FirstpassStatsCarrier> stats = makeStats(8);
    l15_rc::TwoPassCarrier twopass = makeTwopass(stats);
    twopass.kfGroupBits = 9200;
    twopass.kfGroupErrorLeft = 4600;
    l15_rc::RcControl rc = makeRc();
    l15_rc::PcsCarrier pcs = makePcs();
    pcs.gfUpdateDue = true;
    l15_rc::GfGroupMemberView gfGroup[4];
    fillGfGroup(gfGroup, 4, 460, -777);
    l15_rc::GfGroupPocView poc[4];
    for (int i = 0; i < 4; ++i) {
        poc[i] = l15_rc::GfGroupPocView{};
        poc[i].hasPcs = true;
        poc[i].pictureNumber = (std::uint64_t)(i + 1);
        poc[i].gfUpdateDue = true;
        poc[i].incompMgFrame = false;
    }
    l15_rc::FirstpassStatsCarrier totalStats{};
    totalStats.count = 8.0;
    totalStats.codedError = 8000.0;
    totalStats.duration = 8.0;
    l15_rc::FirstpassStatsCarrier totalLeftStats = totalStats;
    l15_rc::RcIntervalParamCarrier rcParam{};
    const l15_rc::RcConfig rcCfg = makeRcCfg();

    l15_rc::processRcStat(pcs, rc, rcCfg, twopass, &totalStats, &totalLeftStats, stats.data(), gfGroup, poc,
                          false /* headIncompMgFrame */, false /* lapRc: the kf path is gated off anyway */,
                          2 /* passes */, 8 /* bitDepth */, 25, 25, false /* firstPassDownsample */, 1920, 1080,
                          51 /* intraPeriodLength */, rcParam, 500000 /* targetBitRate */, 30.0 /* newFramerate */,
                          190 /* vbrmaxSection */, 40 /* vbrminSection */, 68 /* mbRows */, 0 /* ladMg */,
                          16 /* framesInSw */, true /* encSecondPass */, false /* gopConstraintRc */);

    // The is_new_gf_group gate opened (gf_update_due).
    CHECK(pcs.isNewGfGroup == 1);
    // The composition pins: process_first_pass_stats consumed stats[0]
    // (the walk position is 1), this_frame = stats[0]; the group walk
    // accumulated stats[0..3] = 4600 and rewound to its entry position 1.
    CHECK(rc.gfGroupBits == 9200);
    CHECK(twopass.kfGroupBits == 0);
    CHECK(twopass.kfGroupErrorLeft == 0);
    CHECK(twopass.statsInPos == 1);
    CHECK(gfGroup[0].baseFrameTarget == 920);
    CHECK(gfGroup[3].baseFrameTarget == 3680);
}

TEST_CASE("process_rc_stat routes the kf path for the intra+idr frame") {
    // KEY + idr + lap_rc: lap_rc_init runs (the modified_error_min write -
    // the kf-lap-arm discriminator; kf_group_rate_assingment then consumes
    // the same walk so modified_error_left lands at its :741 decrement
    // exactly - the fixture's own arithmetic); the kf_group_error_left
    // REWRITE arm of the gf-group gate stays OFF (the reference's own
    // !(intra && idr) && lap condition) and gf_group_rate_assingment still
    // runs (the routing wrote the group targets from member 1 - the
    // I_SLICE start index).
    const std::vector<l15_rc::FirstpassStatsCarrier> stats = makeStats(8);
    l15_rc::TwoPassCarrier twopass = makeTwopass(stats);
    l15_rc::RcControl rc = makeRc();
    l15_rc::PcsCarrier pcs = makePcs();
    pcs.frameType = 0;  // KEY_FRAME
    pcs.idrFlag = true;
    pcs.gfUpdateDue = true;
    pcs.sliceType = kSliceI;
    l15_rc::GfGroupMemberView gfGroup[4];
    fillGfGroup(gfGroup, 4, 460, -777);
    l15_rc::GfGroupPocView poc[4];
    for (int i = 0; i < 4; ++i) {
        poc[i] = l15_rc::GfGroupPocView{};
        poc[i].hasPcs = true;
        poc[i].pictureNumber = (std::uint64_t)(i + 1);
        poc[i].gfUpdateDue = true;
        poc[i].incompMgFrame = false;
    }
    l15_rc::FirstpassStatsCarrier totalStats{};
    totalStats.count = 8.0;
    totalStats.codedError = 8000.0;
    totalStats.duration = 8.0;
    l15_rc::FirstpassStatsCarrier totalLeftStats = totalStats;
    l15_rc::RcIntervalParamCarrier rcParam{};
    const l15_rc::RcConfig rcCfg = makeRcCfg();

    l15_rc::processRcStat(pcs, rc, rcCfg, twopass, &totalStats, &totalLeftStats, stats.data(), gfGroup, poc,
                          false, true /* lapRc: the kf lap arm */, 2, 8, 25, 25, false, 1920, 1080, 51, rcParam,
                          500000, 30.0, 190, 40, 68, 0, 16, true, false);

    // The lap arm ran: lap_rc_init's modified_error_min = avg_err *
    // vbrmin_section / 100 (nonzero - nothing downstream rewrites it).
    CHECK(twopass.modifiedErrorMin != 0.0);
    // The kf arm consumed the walk (the :741 decrement emptied
    // modified_error_left in this fixture).
    CHECK(std::fabs(twopass.modifiedErrorLeft) < 1e-9);
    // The gf-group gate opened and the routing wrote the group targets
    // (member 0 stays untouched - the I_SLICE frame_index).
    CHECK(pcs.isNewGfGroup == 1);
    CHECK(gfGroup[0].baseFrameTarget == -777);
    CHECK(gfGroup[1].baseFrameTarget != -777);
}

// ---- A9E S3: rc_process.c get_ref_intra/skip/hp_percentage (:65-142) ----
// The three ref-stat walks rc_init_frame_stats calls at :616-:618 (the
// A9D named park - this slice resolves it). The EbReferenceObject fields
// thread as RefStatsView (slice_type + the three area fields).

TEST_CASE("get_ref_intra_percentage averages the nearest non-intra refs") {
    namespace rc = l15_rc;
    // I_SLICE: 100, no ref reads.
    std::uint8_t out = 7;
    rc::getRefIntraPercentage(kSliceI, true, rc::RefStatsView{}, rc::RefStatsView{}, out);
    CHECK(out == 100);

    // B_SLICE with both refs non-intra: (a0 + a1) / 2.
    rc::RefStatsView l0{}, l1{};
    l0.sliceType = kSliceB;
    l0.intraCodedArea = 30;
    l1.sliceType = kSliceB;
    l1.intraCodedArea = 10;
    out = 7;
    rc::getRefIntraPercentage(kSliceB, true, l0, l1, out);
    CHECK(out == 20);

    // B_SLICE with no list1 (the P-frame shape - SliceType has no P):
    out = 7;
    rc::getRefIntraPercentage(kSliceB, false, l0, l1, out);
    CHECK(out == 30);

    // The uint8 += truncation quirk: iperc = 200; += 100 -> 300 & 0xFF =
    // 44; / 2 -> 22 (the reference's own uint8 storage).
    rc::RefStatsView big0{}, big1{};
    big0.sliceType = kSliceB;
    big0.intraCodedArea = 200;
    big1.sliceType = kSliceB;
    big1.intraCodedArea = 100;
    out = 7;
    rc::getRefIntraPercentage(kSliceB, true, big0, big1, out);
    CHECK(out == 22);

    // Both refs intra: ref_cnt 0 -> 0.
    rc::RefStatsView in0{}, in1{};
    in0.sliceType = kSliceI;
    in1.sliceType = kSliceI;
    in0.intraCodedArea = 255;
    in1.intraCodedArea = 255;
    out = 7;
    rc::getRefIntraPercentage(kSliceB, true, in0, in1, out);
    CHECK(out == 0);
}

TEST_CASE("get_ref_skip_percentage sums and halves for the two-list case") {
    namespace rc = l15_rc;
    // I_SLICE: 0.
    std::uint8_t out = 7;
    rc::getRefSkipPercentage(kSliceI, true, rc::RefStatsView{}, rc::RefStatsView{}, out);
    CHECK(out == 0);

    // B with both refs non-intra: (s0 + s1) >> 1.
    rc::RefStatsView l0{}, l1{};
    l0.sliceType = kSliceB;
    l0.skipCodedArea = 9;
    l1.sliceType = kSliceB;
    l1.skipCodedArea = 4;
    out = 7;
    rc::getRefSkipPercentage(kSliceB, true, l0, l1, out);
    CHECK(out == 6);  // (9 + 4) >> 1 = 6 (truncated)

    // B with no list1 (the P-frame shape): s0 alone, no shift.
    out = 7;
    rc::getRefSkipPercentage(kSliceB, false, l0, l1, out);
    CHECK(out == 9);

    // B with an intra l1: the intra ref contributes 0, then the halving
    // still runs -> (9 + 0) >> 1 = 4.
    rc::RefStatsView in1{};
    in1.sliceType = kSliceI;
    out = 7;
    rc::getRefSkipPercentage(kSliceB, true, l0, in1, out);
    CHECK(out == 4);
}

TEST_CASE("get_ref_hp_percentage picks the live hp or averages the pair") {
    namespace rc = l15_rc;
    // I_SLICE: -1.
    std::int16_t out = 7;
    rc::getRefHpPercentage(kSliceI, true, rc::RefStatsView{}, rc::RefStatsView{}, out);
    CHECK(out == -1);

    // Both refs non-intra: (l0 + l1) >> 1.
    rc::RefStatsView l0{}, l1{};
    l0.sliceType = kSliceB;
    l0.hpCodedArea = 13;
    l1.sliceType = kSliceB;
    l1.hpCodedArea = 6;
    out = 7;
    rc::getRefHpPercentage(kSliceB, true, l0, l1, out);
    CHECK(out == 9);  // (13 + 6) >> 1 = 9

    // l1 intra (its hp reads -1): l0 wins.
    rc::RefStatsView in1{};
    in1.sliceType = kSliceI;
    out = 7;
    rc::getRefHpPercentage(kSliceB, true, l0, in1, out);
    CHECK(out == 13);

    // l0 intra: l1 wins.
    rc::RefStatsView in0{};
    in0.sliceType = kSliceI;
    in0.hpCodedArea = 0;
    out = 7;
    rc::getRefHpPercentage(kSliceB, true, in0, l1, out);
    CHECK(out == 6);

    // B without list1: l0 alone.
    out = 7;
    rc::getRefHpPercentage(kSliceB, false, l0, l1, out);
    CHECK(out == 13);

    // Both intra: -1.
    out = 7;
    rc::getRefHpPercentage(kSliceB, true, in0, in1, out);
    CHECK(out == -1);
}

// ---- A9E S4: rc_vbr_cbr.c process_tpl_stats_frame_kf_gfu_boost
// (:611-648) + the rc_process.c weight tables (:39-47) ----
// MIN_BOOST_COMBINE_FACTOR (rc_vbr_cbr.c:605) = 4.0.

namespace {

std::string refTextStat(const char* rel) {
    std::ifstream f(std::string(REPO_ROOT) + rel, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), rel);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// test-side transcription of process_tpl_stats_frame_kf_gfu_boost
// (rc_vbr_cbr.c:611-648); the boost callees are the landed (separately
// tested) getGfuBoostFromR0Lap / getCqpKfBoostFromR0.
void oracleTplBoost(l15_rc::PcsCarrier& pcs, l15_rc::RcControl& rc, int inputResolution) {
    const double isliceDiv[6] = {1, 2, 2, 1, 1, 0.7};
    const double baseDiv[6] = {1, 3, 3, 2, 1, 1};
    if (!l15_rc::frameIsIntraOnly(pcs.frameType)) {
        if (pcs.tplCtrls.r0AdjustFactor) {
            pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
            pcs.r0 /= baseDiv[pcs.hierarchicalLevels];
        }
        rc.gfuBoost = l15_rc::getGfuBoostFromR0Lap(4.0, 10.0, pcs.r0, rc.framesToKey);
    }
    if (pcs.frameType == 0 /* KEY_FRAME */) {
        if (pcs.tplCtrls.r0AdjustFactor) {
            pcs.r0 /= pcs.tplCtrls.r0AdjustFactor;
        }
        pcs.r0 /= isliceDiv[pcs.hierarchicalLevels];
        rc.kfBoost = l15_rc::getCqpKfBoostFromR0(pcs.r0, rc.framesToKey, inputResolution);
        const int maxBoost = 10000;
        rc.kfBoost = rc.kfBoost < maxBoost ? rc.kfBoost : maxBoost;
        rc.gfuBoost = l15_rc::getGfuBoostFromR0Lap(4.0, 10.0, pcs.r0, rc.framesToKey);
    }
}

}  // namespace

TEST_CASE("the rc_process.c weight tables match the reference entry-for-entry") {
    const std::string text = refTextStat("/third_party/SVT-AV1/Source/Lib/Codec/rc_process.c");
    REQUIRE(text.find("const double svt_av1_tpl_hl_islice_div_factor[EB_MAX_TEMPORAL_LAYERS]     = {1, 2, 2, 1, 1, 0.7};") != std::string::npos);
    REQUIRE(text.find("const double svt_av1_tpl_hl_base_frame_div_factor[EB_MAX_TEMPORAL_LAYERS] = {1, 3, 3, 2, 1, 1};") != std::string::npos);
    REQUIRE(text.find("const double svt_av1_r0_weight[3]                = {0.75 /* I_SLICE */, 0.9 /* BASE */, 1 /* NON-BASE */};") != std::string::npos);
    REQUIRE(text.find("const double svt_av1_qp_scale_compress_weight[4] = {1, 1.125, 1.25, 1.375};") != std::string::npos);
    REQUIRE(text.find("const int svt_av1_non_base_qindex_weight_ref[EB_MAX_TEMPORAL_LAYERS] = {100, 100, 100, 100, 100, 100};") != std::string::npos);
    REQUIRE(text.find("const int svt_av1_non_base_qindex_weight_wq[EB_MAX_TEMPORAL_LAYERS] = {100, 100, 300, 100, 100, 100};") != std::string::npos);
    const std::string vbr = refTextStat("/third_party/SVT-AV1/Source/Lib/Codec/rc_vbr_cbr.c");
    REQUIRE(vbr.find("#define MIN_BOOST_COMBINE_FACTOR 4.0") != std::string::npos);
    for (int i = 0; i < 6; ++i) {
        CHECK(l15_rc::kTplHlIsliceDivFactor[i] == (i == 5 ? 0.7 : (i >= 1 && i <= 2 ? 2.0 : 1.0)));
        CHECK(l15_rc::kTplHlBaseFrameDivFactor[i] == (i == 1 || i == 2 ? 3.0 : (i == 3 ? 2.0 : 1.0)));
        CHECK(l15_rc::kNonBaseQindexWeightRef[i] == 100);
        CHECK(l15_rc::kNonBaseQindexWeightWq[i] == (i == 2 ? 300 : 100));
    }
    CHECK(l15_rc::kR0Weight[0] == 0.75);
    CHECK(l15_rc::kR0Weight[1] == 0.9);
    CHECK(l15_rc::kR0Weight[2] == 1.0);
    CHECK(l15_rc::kQpScaleCompressWeight[0] == 1.0);
    CHECK(std::fabs(l15_rc::kQpScaleCompressWeight[1] - 1.125) < 1e-9);
    CHECK(std::fabs(l15_rc::kQpScaleCompressWeight[2] - 1.25) < 1e-9);
    CHECK(std::fabs(l15_rc::kQpScaleCompressWeight[3] - 1.375) < 1e-9);
    CHECK(l15_rc::kMinBoostCombineFactor == 4.0);
}

TEST_CASE("process_tpl_stats matches the oracle over the frame-type grid") {
    namespace rc = l15_rc;
    int bad = 0;
    // The grid: frame type (INTER/KEY), r0_adjust_factor (0/2), the
    // hierarchical level (0..5), frames_to_key (1..9), and two r0 scales.
    // hierarchical level (0..5), frames_to_key (1..9), and two r0 scales.
    for (int ft = 0; ft <= 1; ++ft) {
        for (int adj = 0; adj <= 2; adj += 2) {
            for (int hl = 0; hl <= 5; ++hl) {
                for (int ftk = 1; ftk <= 9; ftk += 4) {
                    for (int r0case = 0; r0case < 2; ++r0case) {
                        l15_rc::PcsCarrier portPcs{};
                        portPcs.frameType = ft;
                        portPcs.hierarchicalLevels = hl;
                        portPcs.r0 = r0case == 0 ? 100.0 : 4.2;
                        portPcs.tplCtrls.r0AdjustFactor = (double)adj;
                        l15_rc::RcControl portRc{};
                        portRc.framesToKey = ftk;
                        portRc.kfBoost = -1;
                        portRc.gfuBoost = -1;
                        l15_rc::PcsCarrier orPcs = portPcs;
                        l15_rc::RcControl orRc = portRc;
                        l15_rc::processTplStatsFrameKfGfuBoost(portPcs, portRc, 2 /* 480p-range input */);
                        oracleTplBoost(orPcs, orRc, 2);
                        if (portPcs.r0 != orPcs.r0 || portRc.kfBoost != orRc.kfBoost ||
                            portRc.gfuBoost != orRc.gfuBoost) {
                            ++bad;
                        }
                    }
                }
            }
        }
    }
    CHECK(bad == 0);
    // A few pinned absolutes (hl 2, adj 2, ftk 4, r0 100, INTER):
    // r0 -> 100/2/3 = 16.66..; gfu = rint((200 + 10*4)/16.66..) = 14.
    {
        l15_rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.tplCtrls.r0AdjustFactor = 2.0;
        l15_rc::RcControl rc{};
        rc.framesToKey = 4;
        l15_rc::processTplStatsFrameKfGfuBoost(pcs, rc, 2);
        CHECK(std::fabs(pcs.r0 - 100.0 / 2.0 / 3.0) < 1e-9);
        CHECK(rc.gfuBoost == 14);
        CHECK(rc.kfBoost == 0);  // the kf arm never ran (INTER); zero-init
    }
    // The KEY-frame arm: the two arms are EXCLUSIVE (the non-intra arm is
    // skipped for a KEY frame), so the adjust factor applies ONCE -
    // r0 = 100/2/2 = 25 (islice div 2 at hl 2), and the kf/gfu boosts
    // both recompute.
    {
        l15_rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.tplCtrls.r0AdjustFactor = 2.0;
        l15_rc::RcControl rc{};
        rc.framesToKey = 4;
        l15_rc::processTplStatsFrameKfGfuBoost(pcs, rc, 2);
        CHECK(std::fabs(pcs.r0 - 100.0 / 2.0 / 2.0) < 1e-9);
        CHECK(rc.kfBoost > 0);
        CHECK(rc.gfuBoost > 0);
    }
    // The max_boost clamp: a tiny r0 drives the raw kf boost past 10000
    // (r0 5e-4 -> ~1.14e6) and the pin is the clamp.
    {
        l15_rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 1e-3;
        l15_rc::RcControl rc{};
        rc.framesToKey = 4;
        l15_rc::processTplStatsFrameKfGfuBoost(pcs, rc, 2);
        CHECK(rc.kfBoost == 10000);
    }
}

// ---- A9E S5: rc_vbr_cbr.c vbr_rate_correction (:649-677) +
// av1_set_target_rate (:678-688) ----
// VBR_PCT_ADJUSTMENT_LIMIT (rc_vbr_cbr.c:606) = 50.

TEST_CASE("vbr_rate_correction applies the sliding-window percent delta") {
    namespace rc = l15_rc;
    // stats 100, picture 0 -> frame_window = min(16, 100) = 16;
    // off-target 1000 -> |1000/16| = 62; pct cap 1000*50/100 = 500;
    // max_delta = 62 -> target 1000 + 62 = 1062.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTarget = 1000;
        rcCtl.avgFrameBandwidth = 5000;
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 0;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1062);
        CHECK(rcCtl.vbrBitsOffTargetFast == 0);  // the fast arm never ran (kf-gf-arf KEY gate off)
    }
    // The negative branch: -1000 -> target 1000 - 62 = 938.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTarget = -1000;
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 0;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 938);
    }
    // The percent cap: off-target huge -> max_delta = target * 50 / 100.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTarget = 100000000;
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 0;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1000 + 500);
    }
    // The window gate: stats_count - picture_number <= 0 -> no change.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTarget = 100000000;
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 100;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1000);
        CHECK(rcCtl.vbrBitsOffTargetFast == 0);
    }
}

TEST_CASE("vbr_rate_correction redistributes the fast undershoot pool") {
    namespace rc = l15_rc;
    // INTER leaf frame (not kf/gf/arf), not overlay: the fast arm runs.
    // one_frame_bits = max(5000, 1000) = 5000; fast_extra =
    // min(10000, 5000) = 5000, then min(5000, max(5000/8, 10000/8) =
    // max(625, 1250) = 1250) -> 1250; target 1000 + 1250 = 2250; pool
    // 10000 - 1250 = 8750.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTargetFast = 10000;
        rcCtl.avgFrameBandwidth = 5000;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;   // INTER
        pcs.updateType = 0;  // KF_UPDATE: not kf/gf/arf (the twin reads frame type + update)
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 2250);
        CHECK(rcCtl.vbrBitsOffTargetFast == 8750);
    }
    // The pool drains across calls: 8750 -> one_frame 5000; fast =
    // min(8750, 5000) = 5000 -> min(5000, max(625, 8750/8=1093) = 1093)
    // -> target 2250 + 1093 = 3343; pool 7657.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTargetFast = 8750;
        rcCtl.avgFrameBandwidth = 5000;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        int target = 2250;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 3343);
        CHECK(rcCtl.vbrBitsOffTargetFast == 7657);
    }
    // An ARF frame skips the fast arm (kf/gf/arf).
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTargetFast = 10000;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.updateType = rc::kSvtAv1ArfUpdate;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1000);
        CHECK(rcCtl.vbrBitsOffTargetFast == 10000);
    }
    // An overlay skips the fast arm.
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTargetFast = 10000;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.isOverlay = true;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1000);
        CHECK(rcCtl.vbrBitsOffTargetFast == 10000);
    }
    // A KEY frame skips the fast arm (frame_is_kf_gf_arf reads the type).
    {
        rc::RcControl rcCtl{};
        rcCtl.vbrBitsOffTargetFast = 10000;
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        int target = 1000;
        rc::vbrRateCorrection(rcCtl, pcs, 100, target);
        CHECK(target == 1000);
        CHECK(rcCtl.vbrBitsOffTargetFast == 10000);
    }
}

TEST_CASE("av1_set_target_rate corrects base_frame_target into this_frame_target") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.vbrBitsOffTarget = 1000;
    rcCtl.avgFrameBandwidth = 5000;
    rc::PcsCarrier pcs{};
    pcs.frameType = 1;
    pcs.pictureNumber = 0;
    pcs.baseFrameTarget = 1000;
    rc::av1SetTargetRate(rcCtl, pcs, 100);
    CHECK(pcs.thisFrameTarget == 1062);
    // The one-pass allocation path calls it twice per picture in the
    // reference's own walk - the correction is IDEMPOTENT w.r.t. the base
    // (this_frame_target is recomputed from base_frame_target each time).
    rc::av1SetTargetRate(rcCtl, pcs, 100);
    CHECK(pcs.thisFrameTarget == 1062);
}

// ---- A9E S6: rc_vbr_cbr.c restore_two_pass_param (:689-724) +
// restore_param (:725-765) + store_param (:766-778) ----

namespace {

l15_rc::FirstpassStatsCarrier s6Stats[6];

void s6Fill() {
    for (int k = 0; k < 6; ++k) {
        s6Stats[k] = l15_rc::FirstpassStatsCarrier{};
        s6Stats[k].frame = (double)k;
        s6Stats[k].codedError = 100.0 * (k + 1);
        s6Stats[k].duration = 1.0;
        s6Stats[k].count = 1.0;
        s6Stats[k].statStruct.poc = (std::uint64_t)k;
        s6Stats[k].statStruct.totalNumBits = (std::uint64_t)(100 * (k + 1));
    }
}

}  // namespace

TEST_CASE("store_param copies the kf-group state into the interval-param carrier") {
    namespace rc = l15_rc;
    const std::vector<rc::FirstpassStatsCarrier> stats = makeStats(8);
    rc::TwoPassCarrier twopass = makeTwopass(stats);
    twopass.kfGroupBits = 800;
    twopass.kfGroupErrorLeft = 400;
    rc::RcIntervalParamCarrier rcParam{};
    rc::storeParam(twopass, rcParam);
    CHECK(rcParam.kfGroupBits == 800);
    CHECK(rcParam.kfGroupErrorLeft == 400);
}

TEST_CASE("restore_two_pass_param rewires the walk and the kf-group state") {
    namespace rc = l15_rc;
    s6Fill();
    rc::PcsCarrier pcs{};
    pcs.statsInOffset = 2;
    pcs.statsInEndOffset = 5;
    pcs.temporalLayerIndex = 1;
    rc::TwoPassCarrier twopass{};
    rc::RcIntervalParamCarrier rcParam{};
    rcParam.kfGroupBits = 700;
    rcParam.kfGroupErrorLeft = 300;
    rc::RcControl rcCtl{};
    rcCtl.vbrBitsOffTarget = 123456;  // must NOT be touched (gop gate off)
    std::int64_t lastAccum = 1;

    rc::restoreTwoPassParam(pcs, rcCtl, twopass, s6Stats, nullptr, lastAccum, rcParam, false, false, false);

    // The walk: stats_in = start + offset (2), the end offset 5.
    CHECK(twopass.statsIn == s6Stats + 2);
    CHECK(twopass.statsInCount == 3);
    // The kf-group state restored from the interval-param carrier.
    CHECK(twopass.kfGroupBits == 700);
    CHECK(twopass.kfGroupErrorLeft == 300);
    // The gop_constraint arm off: the rc counters untouched.
    CHECK(rcCtl.vbrBitsOffTarget == 123456);
    // The dec-order accumulation arm off: lastFrameAccumulated untouched.
    CHECK(lastAccum == 1);
}

TEST_CASE("restore_two_pass_param's dec-order arm accumulates the missed frames") {
    namespace rc = l15_rc;
    s6Fill();
    rc::PcsCarrier pcs{};
    pcs.statsInOffset = 2;
    pcs.statsInEndOffset = 5;
    pcs.temporalLayerIndex = 0;
    rc::TwoPassCarrier twopass{};
    rc::RcIntervalParamCarrier rcParam{};
    rc::RcControl rcCtl{};
    rc::FirstpassStatsCarrier totalStats{};
    totalStats.count = 2.0;
    totalStats.codedError = 30.0;
    std::int64_t lastAccum = 2;  // frames 0..2 already accumulated

    rc::restoreTwoPassParam(pcs, rcCtl, twopass, s6Stats, &totalStats, lastAccum, rcParam, true, true, false);

    // The accumulate walk over [offset, end): frames 2,3,4 - only 3,4 are
    // newer than last_frame_accumulated (2): count += 2, codedError +=
    // 100*4 + 100*5 = 900; last_frame_accumulated = 4.
    CHECK(std::fabs(totalStats.count - 4.0) < 1e-9);
    CHECK(std::fabs(totalStats.codedError - 930.0) < 1e-9);
    CHECK(lastAccum == 4);
    // The accumulate_stats twin also folds the four double fields.
    CHECK(std::fabs(totalStats.duration - 2.0) < 1e-9);
}

TEST_CASE("restore_two_pass_param's gop-constraint arm copies the rc counters") {
    namespace rc = l15_rc;
    s6Fill();
    rc::PcsCarrier pcs{};
    pcs.statsInOffset = 2;
    pcs.statsInEndOffset = 5;
    rc::TwoPassCarrier twopass{};
    rc::RcIntervalParamCarrier rcParam{};
    rcParam.kfGroupBits = 700;
    rcParam.kfGroupErrorLeft = 300;
    rcParam.extendMinq = 4;
    rcParam.extendMaxq = 6;
    rcParam.extendMinqFast = 2;
    rcParam.vbrBitsOffTarget = 111;
    rcParam.vbrBitsOffTargetFast = 222;
    rcParam.rollingTargetBits = 333;
    rcParam.rollingActualBits = 444;
    rcParam.rateErrorEstimate = 55;
    rcParam.totalActualBits = 666;
    rcParam.totalTargetBits = 777;
    rc::RcControl rcCtl{};
    std::int64_t lastAccum = 1;

    rc::restoreTwoPassParam(pcs, rcCtl, twopass, s6Stats, nullptr, lastAccum, rcParam, false, false, true);

    CHECK(twopass.extendMinq == 4);
    CHECK(twopass.extendMaxq == 6);
    CHECK(twopass.extendMinqFast == 2);
    CHECK(rcCtl.vbrBitsOffTarget == 111);
    CHECK(rcCtl.vbrBitsOffTargetFast == 222);
    CHECK(rcCtl.rollingTargetBits == 333);
    CHECK(rcCtl.rollingActualBits == 444);
    CHECK(rcCtl.rateErrorEstimate == 55);
    CHECK(rcCtl.totalActualBits == 666);
    CHECK(rcCtl.totalTargetBits == 777);
}

TEST_CASE("restore_param derives frames_since_key / frames_to_key and the rolling reset") {
    namespace rc = l15_rc;
    s6Fill();
    // The rolling reset arm: gop_constraint_rc && first_poc == picture.
    {
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 5;
        pcs.statsInOffset = 2;
        pcs.statsInEndOffset = 6;
        pcs.lastIdrPicture = 2;
        pcs.decodeOrder = 9;
        pcs.hierarchicalLevels = 2;
        rc::TwoPassCarrier twopass{};
        rc::RcIntervalParamCarrier rcParam{};
        rcParam.firstPoc = 5;
        rcParam.kfGroupBits = 700;
        rcParam.kfGroupErrorLeft = 300;
        rc::RcControl rcCtl{};
        rcCtl.avgFrameBandwidth = 9000;
        std::int64_t lastAccum = 1;
        rc::restoreParam(pcs, rcCtl, twopass, s6Stats, nullptr, lastAccum, rcParam, false, false, true, 2, 50, 0);

        CHECK(rcParam.rollingTargetBits == 9000);
        CHECK(rcParam.rollingActualBits == 9000);
        // key_max = intra_period(50) + 1 = 51; non-lap -> clamp to
        // last_frame_diff = stats_in_end[-1].frame(5) - last_idr(2) + 1 = 4
        // -> key_max = 4; frames_since_key = 9 - 2 = 7; frames_to_key = -3.
        CHECK(rcCtl.framesSinceKey == 7);
        CHECK(rcCtl.framesToKey == 4 - 7);
        // The lap rescale arm is gated off (non-lap).
        CHECK(twopass.kfGroupBits == 700);
        CHECK(rcParam.endOfSeqSeen == 0);
    }
    // The lap rescale arm: lap_rc + the hierarchical mismatch + the LAD
    // window condition + !end_of_seq_seen -> kf_group_bits rescaled.
    {
        rc::PcsCarrier pcs{};
        pcs.pictureNumber = 10;
        pcs.statsInOffset = 2;
        pcs.statsInEndOffset = 6;
        pcs.lastIdrPicture = 2;
        pcs.decodeOrder = 4;
        pcs.hierarchicalLevels = 3;  // != the scs one (2)
        pcs.endOfSequenceRegion = true;
        rc::TwoPassCarrier twopass{};
        rc::RcIntervalParamCarrier rcParam{};
        rcParam.firstPoc = 99;  // != picture -> no rolling reset
        rcParam.kfGroupBits = 700;
        rcParam.kfGroupErrorLeft = 300;
        rc::RcControl rcCtl{};
        rcCtl.avgFrameBandwidth = 9000;
        std::int64_t lastAccum = 1;
        // scsHierarchicalLevels=2, intraPeriodLength=17, ladMg=1:
        // (1+1) * (1<<2) = 8 < 17 -> the window condition holds.
        rc::restoreParam(pcs, rcCtl, twopass, s6Stats, nullptr, lastAccum, rcParam, false, true, false, 2, 17, 1);

        // key_max: lap + (hierarchical mismatch || eos region) ->
        // min(18, stats_in_end[-1].frame(5) - 2 + 1 = 4) = 4;
        // frames_since_key = 4 - 2 = 2; frames_to_key = 2.
        CHECK(rcCtl.framesSinceKey == 2);
        CHECK(rcCtl.framesToKey == 2);
        // The rescale: 2 * 700 / (18 - 2) = 87; end_of_seq_seen set.
        CHECK(twopass.kfGroupBits == (2 * 700) / (17 + 1 - 2));
        CHECK(rcParam.endOfSeqSeen == 1);
    }
}
