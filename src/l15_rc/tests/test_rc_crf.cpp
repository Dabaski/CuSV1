#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "rc_arith.h"

// A9E S13: rc_crf_cqp.c svt_aom_crf_assign_max_rate (:44-156) - the
// capped-CRF sliding-window max-rate assignment. The
// rc->coded_frames_stat_queue wall threads as the frameTotalBitActual
// slot array (CODED_FRAMES_STAT_QUEUE_MAX_DEPTH = 2000,
// rc_process.h:48; the entry's picture_number / end_of_sequence_flag
// are not consumed here). The scs walls thread as scalars (maxBitRate,
// frameRate, mbrOverShootPct, intraPeriodLength, qp, passes,
// totalStatsCount).
//
// FLOAT DISCIPLINE: integer outputs pinned exactly.

namespace {

constexpr int kSliceI = 1;  // I_SLICE
constexpr int kSliceB = 0;  // B_SLICE

}  // namespace

TEST_CASE("crf_assign_max_rate sizes the I-frame from the window bits") {
    namespace rc = l15_rc;
    // The window: period 8, max_bit_rate 8000, frame_rate 30 -> 8 frames
    // * 8000 / 30 = 2133 bits; mbr_over_shoot 0. All 8 slots spent 0 ->
    // available = max_bits. kf_boost 400 (< kf_low_thr 1933): the base
    // boost bits.
    std::vector<std::int64_t> slots(rc::kCodedFramesStatQueueMaxDepth, 0);
    rc::CodedFramesQueueCarrier queue{};
    queue.frameTotalBitActual = slots.data();

    rc::RcControl rcCtl{};
    rcCtl.rateAveragePeriod = 8;
    rcCtl.kfBoost = 400;
    rcCtl.gfuBoost = 400;
    rcCtl.activeWorstQuality = 120;
    rc::PcsCarrier pcs{};
    pcs.sliceType = kSliceI;
    pcs.temporalLayerIndex = 0;
    pcs.pictureNumber = 0;
    pcs.hierarchicalLevels = 2;

    const int adjustment =
        rc::crfAssignMaxRate(rcCtl, pcs, queue, 8000, 30.0, 0, 51, 30, 63, 1, 100.0);

    // kf_interval = min(8, 52) = 8; max_frame_size = calculate_boost_bits
    // (8, 400, 2133); the kf_low_thr (400 + (5000-400)/3 = 1933) gate
    // fails -> no 14/10. target = 8/10 of the max.
    const int maxFrame = (int)std::min<std::int64_t>(rc::calculateBoostBits(8, 400, 2133), (1LL << 31) - 1);
    CHECK(pcs.maxFrameSize == maxFrame);
    CHECK(pcs.thisFrameTarget == maxFrame * 8 / 10);
    // The adjustment: available ratio 100 <= 70? NO (100 > 70) -> 0.
    CHECK(adjustment == 0);
    CHECK(rcCtl.activeWorstQuality == 120);
    // The kf_low_thr bump: kf_boost 3000 > 1933 -> the 14/10 factor.
    {
        rc::RcControl rcCtl2{};
        rcCtl2.rateAveragePeriod = 8;
        rcCtl2.kfBoost = 3000;
        rcCtl2.activeWorstQuality = 120;
        rc::PcsCarrier pcs2 = pcs;
        rc::CodedFramesQueueCarrier q2{};
        q2.frameTotalBitActual = slots.data();
        rc::crfAssignMaxRate(rcCtl2, pcs2, q2, 8000, 30.0, 0, 51, 30, 63, 1, 100.0);
        const std::int64_t bumped = (std::int64_t)rc::calculateBoostBits(8, 3000, 2133) * 14 / 10;
        const int expect = (int)std::max<std::int64_t>(std::min<std::int64_t>(bumped, (std::int64_t)(0xFFFFFFFFull >> 1)), 1);
        CHECK(pcs2.maxFrameSize == expect);
    }
}

TEST_CASE("crf_assign_max_rate drains the spent window and sizes the tl0 frame") {
    namespace rc = l15_rc;
    std::vector<std::int64_t> slots(rc::kCodedFramesStatQueueMaxDepth, 0);
    // The window [0..8): 5 entries spent 1000 each, 2 spent 0 (the
    // > 0 gate drops them), 1 spent -5 (negative drops too).
    for (int i = 0; i < 5; ++i) slots[i] = 1000;
    slots[5] = 0;
    slots[6] = -5;
    rc::CodedFramesQueueCarrier queue{};
    queue.frameTotalBitActual = slots.data();

    rc::RcControl rcCtl{};
    rcCtl.rateAveragePeriod = 8;
    rcCtl.gfuBoost = 1000;
    rcCtl.activeWorstQuality = 120;
    rc::PcsCarrier pcs{};
    pcs.sliceType = kSliceB;
    pcs.temporalLayerIndex = 0;
    pcs.pictureNumber = 0;
    pcs.hierarchicalLevels = 2;

    const int adjustment =
        rc::crfAssignMaxRate(rcCtl, pcs, queue, 8000, 30.0, 0, 51, 30, 63, 1, 100.0);

    // spent = 5000, coded = 5; available = 2133 - 5000 -> 0; the tl0
    // gf-group bits: 0 * 4 / (8 - 5) = 0 -> max_frame_size 0 -> clip to
    // 1; target = 0.
    CHECK(pcs.maxFrameSize == 1);
    CHECK(pcs.thisFrameTarget == 0);
    // The adjustment: available ratio 0 <= 70 and <= 15 (critical) ->
    // adjustment = active_worst (120); tl0 -> active_worst += 60.
    CHECK(adjustment == 120);
    CHECK(rcCtl.activeWorstQuality == 180);
}

TEST_CASE("crf_assign_max_rate's two-pass window and the spent-bit wrap") {
    namespace rc = l15_rc;
    std::vector<std::int64_t> slots(rc::kCodedFramesStatQueueMaxDepth, 0);
    // picture 2000 / period 8 -> start = (250 * 8) % 2000 = 0; end 8.
    // The wrap case: picture 1997 -> start = (249 * 8) % 2000 = 1992;
    // end 2000 -> entries [1992..1999].
    for (int i = 1992; i < 2000; ++i) slots[i] = 10;
    rc::CodedFramesQueueCarrier queue{};
    queue.frameTotalBitActual = slots.data();

    rc::RcControl rcCtl{};
    rcCtl.rateAveragePeriod = 8;
    rcCtl.gfuBoost = 100;
    rcCtl.activeWorstQuality = 120;
    rc::PcsCarrier pcs{};
    pcs.sliceType = kSliceB;
    pcs.temporalLayerIndex = 1;  // no size derivation, no worst adjustment
    pcs.pictureNumber = 1997;
    pcs.hierarchicalLevels = 2;

    const int adjustment =
        rc::crfAssignMaxRate(rcCtl, pcs, queue, 8000, 30.0, 0, 51, 30, 63, 1, 800.0);

    // spent 80, coded 8 -> available 2053; tl != 0 -> max_frame_size 0
    // -> the unconditional CLIP3(1, .., 0) floor writes 1 (the
    // reference's own unconditional write); the adjustment arm: ratio
    // 100 > 70 -> 0.
    CHECK(pcs.maxFrameSize == 1);
    CHECK(adjustment == 0);
    CHECK(rcCtl.activeWorstQuality == 120);
}

// ---- A9E S14: rc_crf_cqp.c svt_av1_frame_type_qdelta (:157-167) +
// adjust_active_best_and_worst_quality (:168-192) ----
// FINDING (pinned): the crf twin's GF_ARF_LOW arm hardcodes the
// reference's own (0 - 2) * 0.1 -> +0.2 (factor 1.7), NOT the org's
// (layer_depth - 2) form.

TEST_CASE("crf_frame_type_qdelta hardcodes the +0.2 gf_arf_low factor") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    // GF_ARF_LOW (3): 1.5 - (0 - 2) * 0.1 = 1.7.
    const int qdelta = rc::crfFrameTypeQdelta(rcCtl, 3, 120, 8, 0);
    const int expect = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 120, 1.7, 8, 0);
    CHECK(qdelta == expect);
    // KF_STD (5): the KEY frame type, factor 2.0, no adjustment.
    const int qdeltaKf = rc::crfFrameTypeQdelta(rcCtl, 5, 120, 8, 0);
    const int expectKf = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 0, 120, 2.0, 8, 0);
    CHECK(qdeltaKf == expectKf);
    // INTER_NORMAL (0): factor 1.0, INTER.
    const int qdeltaIn = rc::crfFrameTypeQdelta(rcCtl, 0, 120, 8, 0);
    const int expectIn = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 120, 1.0, 8, 0);
    CHECK(qdeltaIn == expectIn);
}

TEST_CASE("crf_adjust_active_best_and_worst gates the qdelta on !intra") {
    namespace rc = l15_rc;
    rc::RcControl rcCtl{};
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    // The INTER frame: the qdelta applies (GF_UPDATE -> GF_ARF_STD 2.0).
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.scClass1 = false;
        int awq = 150;
        int abq = 60;
        rc::crfAdjustActiveBestAndWorstQuality(pcs, rcCtl, 4, &awq, &abq, 8);
        const int qdelta = rc::computeQdeltaByRate(rcCtl.bestQuality, rcCtl.worstQuality, 1, 150, 2.0, 8, 0);
        CHECK(abq == 60);
        CHECK(awq == std::max(std::min(std::max(std::max(150 + qdelta, 60), 60), 200), 60));
    }
    // The KEY frame: NO qdelta (the gate), only the clamps.
    {
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;
        int awq = 150;
        int abq = 60;
        rc::crfAdjustActiveBestAndWorstQuality(pcs, rcCtl, 5, &awq, &abq, 8);
        CHECK(abq == 60);
        CHECK(awq == 150);
    }
}