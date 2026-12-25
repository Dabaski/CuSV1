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

// Test-side transcription of rc_process.c:641-664 svt_av1_calculate_boost_bits
// (manual-audit [C] fix): independent of the ported calculateBoostBits that
// crfAssignMaxRate calls internally - the expected side must not re-call it.
static int oracleCalculateBoostBits(int frameCount, int boost, std::int64_t totalGroupBits) {
    if (!boost || (totalGroupBits <= 0)) {
        return 0;
    }
    if (frameCount <= 0) {
        return (int)std::min(totalGroupBits, (std::int64_t)INT_MAX);
    }
    int allocationChunks = (frameCount * 100) + boost;
    if (boost > 1023) {
        const int divisor = boost >> 10;
        boost /= divisor;
        allocationChunks /= divisor;
    }
    return std::max((int)(((std::int64_t)boost * totalGroupBits) / allocationChunks), 0);
}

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
    const int maxFrame = (int)std::min<std::int64_t>(oracleCalculateBoostBits(8, 400, 2133), (1LL << 31) - 1);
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
        const std::int64_t bumped = (std::int64_t)oracleCalculateBoostBits(8, 3000, 2133) * 14 / 10;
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
// ---- A9E S15: rc_crf_cqp.c crf_qindex_calc (:193-370) ----
// KB (rc_crf_cqp.c:20) = 400; CONST_SQRT2 (utility.h:166) = 1.4142135...
// The r0 walls thread (r0Qps, tplGroupSize, usedTplFrameNum,
// inputResolution, ladMg, refIntraPercentage, the two list-[0] base qs,
// qpScaleCompressStrength); is_highest_layer rides the carrier.

TEST_CASE("crf_qindex_calc's r0 scaling arms") {
    namespace rc = l15_rc;
    // The KEY frame: r0 /= adj / islice-div; kf_boost from r0 with the
    // -1 frames_to_key band and the used_tpl_frame_num * 400 clamp.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rc::PcsCarrier pcs{};
        pcs.frameType = 0;  // KEY
        pcs.temporalLayerIndex = 0;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.isHighestLayer = true;
        pcs.tplCtrls.r0AdjustFactor = 2.0;
        const int q = rc::crfQindexCalc(rcCtl, pcs, 100, 8, true /* r0Qps */, 10, 20, 2, false, 0, 90, 0, 0, 0, 0);
        // r0 -> 100/2/2 = 25 (islice div 2 at hl 2); kf_boost =
        // getCqpKfBoostFromR0(25, -1, 2): the -1 band -> factor 7 ->
        // 4 * (75 + 17 * 7) / 25 = rint(19.12) = 19; max_boost = 20 * 400
        // = 8000 -> no clamp. r0Qps -> the qstep arm: weight r0_weight[0]
        // (intra) 0.75 (r0_weight_idx = !intra + !!tl = 0); qstep_ratio =
        // sqrt(25) * 0.75 * 1.0 = 3.75; qindex_from_qstep = walk from
        // 100 while q/q(100) > 3.75; the intra arm skips the arf write.
        CHECK(std::fabs(pcs.r0 - 25.0) < 1e-9);
        // getCqpKfBoostFromR0(25, -1, 2): the -1 band -> factor 7 -> the
        // 720p band's 3 * (75 + 17 * 7) / 25 = 23.
        CHECK(rcCtl.kfBoost == 23);
        CHECK(pcs.bottomIndex >= 10);
        CHECK(pcs.bottomIndex <= 100);
        CHECK(q == pcs.bottomIndex);
    }
    // The INTER qstep arm: the r0 weight for a base-layer frame, the
    // arf_q write and the lad_mg weight bump.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 0;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.isHighestLayer = true;
        const int q = rc::crfQindexCalc(rcCtl, pcs, 100, 8, true, 2, 20, 2, false, 0, 90, 0, 0, 0, 0);
        // The gfu arm: r0 unchanged (no adj factor); num_stats = 2 + 4 =
        // 6; min_boost_factor = 1 << 1 = 2; gfu_boost =
        // getGfuBoostFromR0Lap(2, 10, 100, 6): sqrt(6) = 2.449 -> in
        // [2,10] -> (200 + 24.49)/100 -> rint(2.2449) = 2.
        CHECK(rcCtl.gfuBoost == 2);
        // qstep: weight r0_weight[1] (0.9) -> ratio sqrt(100)*0.9 = 9.0;
        // the qstep qindex from 100: >= 100 -> abq clamps to 100; the
        // arf_q = qstep (NOT the ref 90).
        CHECK(rcCtl.arfQ >= 100);
        CHECK(pcs.bottomIndex == 100);
        CHECK(q == 100);
    }
}

TEST_CASE("crf_qindex_calc's ref-based arm and the pyramid weights") {
    namespace rc = l15_rc;
    // The non-qstep arm (r0Qps false) on a NON-leaf base: the
    // GF_ARF_LOW weight walk.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 2;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.isHighestLayer = false;
        pcs.refList1CountTry = 1;  // the B-slice list-1 max arm
        const int q = rc::crfQindexCalc(rcCtl, pcs, 120, 8, false, 2, 20, 2, false, 0, 90, 95, 0, 0, 0);
        // The r0 arms: not intra, not qstep -> only the gfu boost.
        // The ref-based arm: is_intrl_arf_boost (tl 2 > 0 && !leaf);
        // arf_q = max(90, 95) = 95; ref_tmp = max(0, 0) = 0 (both tmp
        // layers threaded 0); delta = 2 -> GF_ARF_LOW w1 100, w2 100
        // (hl 2): abq = (100*95 + 100*120 + 100) / 200 = 107 (twice:
        // 107 -> (100*107 + 12000 + 100)/200 = 113); the tl floor
        // MAX(113, 95) = 113; the adjust (INTER_NORMAL 1.0, INTER) ...
        CHECK(rcCtl.arfQ == 95);
        CHECK(q >= 113);
        CHECK(pcs.bottomIndex == q);
        CHECK(pcs.topIndex >= q);
    }
    // The tl floor: temporal_layer > 0 pulls abq to arf_q when lower.
    {
        rc::RcControl rcCtl{};
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 1;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.isHighestLayer = true;  // leaf -> rf INTER_NORMAL; no ref arm
        const int q = rc::crfQindexCalc(rcCtl, pcs, 20, 8, false, 2, 20, 2, false, 0, 90, 0, 0, 0, 0);
        // abq = cq_level 20; tl 1 -> MAX(20, arf_q 90) = 90; the adjust:
        // INTER_NORMAL factor 1.0 -> small qdelta; the clamps.
        CHECK(rcCtl.arfQ == 90);
        CHECK(q >= 90);
        CHECK(pcs.bottomIndex == q);
    }
}
// ---- A9E S16: rc_crf_cqp.c non_base_boost (:371-391) +
// cqp_qindex_calc (:392-462) ----
// FIXED_QP_OFFSET_COUNT (md_process.h:1320) = 6; TUNE_CQP_CHROMA_SSIM
// (EbDebugMacros.h) = 0 -> the #else branch is live; PredStructure
// (EbSvtAv1Enc.h:134): ALL_INTRA = 0, LOW_DELAY = 1, RANDOM_ACCESS = 2.

TEST_CASE("non_base_boost averages the ref sb_intra map") {
    namespace rc = l15_rc;
    // A 4-SB ref with 2 intra blocks: 50% -> 50 >> 2 = 12.
    const std::uint8_t sbIntra[4] = {1, 0, 1, 0};
    CHECK(rc::nonBaseBoost(rc::kBslice, sbIntra, 4) == 12);
    // All intra: 100% -> 25.
    const std::uint8_t allIntra[2] = {1, 1};
    CHECK(rc::nonBaseBoost(rc::kBslice, allIntra, 2) == 25);
    // No intra: 0.
    const std::uint8_t none[2] = {0, 0};
    CHECK(rc::nonBaseBoost(rc::kBslice, none, 2) == 0);
    // An intra ref: the walk is skipped -> 0 (even with a dirty map).
    CHECK(rc::nonBaseBoost(rc::kIslice, allIntra, 2) == 0);
    // Truncation: 3 of 8 -> 37% -> 9.
    const std::uint8_t three[8] = {1, 1, 1, 0, 0, 0, 0, 0};
    CHECK(rc::nonBaseBoost(rc::kBslice, three, 8) == 9);
}

TEST_CASE("cqp_qindex_calc offsets and the low-delay boost") {
    namespace rc = l15_rc;
    // allintra: the qindex passthrough.
    {
        rc::PcsCarrier pcs{};
        const int q = rc::cqpQindexCalc(pcs, 100, 8, true, 1 /* LOW_DELAY */);
        CHECK(q == 100);
    }
    // hl == 0 && !I: the passthrough.
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 0;
        pcs.sliceType = rc::kBslice;
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 1);
        CHECK(q == 100);
    }
    // The non-ref arm: offset_idx -1 -> no offset -> q == qindex.
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 2;
        pcs.isRef = false;
        pcs.sliceType = rc::kBslice;
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 1);
        CHECK(q == 100);
    }
    // The idr ref: offset_idx 0 -> the percents[hl<=4][0] cut.
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 2;
        pcs.isRef = true;
        pcs.idrFlag = true;
        pcs.sliceType = rc::kBslice;
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 1);
        const double qVal = rc::convertQindexToQ(100, 8);
        const int pct = rc::kPercents[1][0];
        const double target = std::max(qVal - (qVal * pct / 100.0), 0.0);
        const int expect = 100 + rc::computeQdelta(qVal, target, 8);
        CHECK(q == expect);
        CHECK(q != 100);
    }
    // The non-idr ref at tl 1: offset_idx min(2, 5) = 2.
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 2;
        pcs.isRef = true;
        pcs.temporalLayerIndex = 1;
        pcs.sliceType = rc::kBslice;
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 2 /* RANDOM_ACCESS: no boost arm */);
        const double qVal = rc::convertQindexToQ(100, 8);
        const int pct = rc::kPercents[1][2];
        const double target = std::max(qVal - (qVal * pct / 100.0), 0.0);
        const int expect = 100 + rc::computeQdelta(qVal, target, 8);
        CHECK(q == expect);
    }
    // The high-tl ref: offset min(5, 5) = 5 (the cap pin).
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 2;
        pcs.isRef = true;
        pcs.temporalLayerIndex = 4;
        pcs.sliceType = rc::kBslice;
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 2);
        const double qVal = rc::convertQindexToQ(100, 8);
        const int pct = rc::kPercents[1][5];
        const double target = std::max(qVal - (qVal * pct / 100.0), 0.0);
        const int expect = 100 + rc::computeQdelta(qVal, target, 8);
        CHECK(q == expect);
    }
    // The LOW_DELAY boost: tl 1 non-idr ref + the ref sb map 50% ->
    // the percent target cut further by 12%.
    {
        rc::PcsCarrier pcs{};
        pcs.hierarchicalLevels = 2;
        pcs.isRef = true;
        pcs.temporalLayerIndex = 1;
        pcs.sliceType = rc::kBslice;
        const std::uint8_t sbIntra[4] = {1, 0, 1, 0};
        const int q = rc::cqpQindexCalc(pcs, 100, 8, false, 1, sbIntra, 4);
        const double qVal = rc::convertQindexToQ(100, 8);
        const int pct = rc::kPercents[1][2];
        double target = std::max(qVal - (qVal * pct / 100.0), 0.0);
        const int boost = 12;
        target = std::max(0.0, target - (boost * target) / 100);
        const int expect = 100 + rc::computeQdelta(qVal, target, 8);
        CHECK(q == expect);
    }
}
// ---- A9E S17: rc_crf_cqp.c svt_av1_rc_calc_qindex_crf_cqp
// (:463-581) - the CRF/CQP driver. Tune (definitions.h:1862-1869):
// TUNE_IQ = 3, TUNE_VMAF = 5. MAX_QP_VALUE (definitions.h:1646) = 63;
// MAXQ = 255. The scs static_config walls thread as the cfg carrier.

TEST_CASE("rc_calc_qindex_crf_cqp's qp ladder and chroma deltas") {
    namespace rc = l15_rc;
    // The plain CQP shape: qp 40, no scaling (the enable gate off), no
    // offsets -> base = q(q 40) and the chroma offset lands in the
    // delta pair.
    {
        rc::RcControl rcCtl{};
        rcCtl.activeWorstQuality = 120;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 1;
        pcs.refList1CountTry = 0;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 40;
        cfg.chromaQindexOffsets[1] = 5;
        cfg.tune = 0;  // TUNE_VQ
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        ppcs.seqParamChanged = false;
        ppcs.qpOnTheFly = false;
        ppcs.avgLuma = 128;
        const int baseQ =
            rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63,
                                   []() {});
        // qp 40 -> quantizer_to_qindex[40]; the chroma delta =
        // CLIP3(-64, 63, (chroma 40+5) - 40) = 5.
        CHECK(baseQ == rc::kQuantizerToQindex[40]);
        CHECK(ppcs.deltaQDc[1] == 5);
        CHECK(ppcs.deltaQAc[1] == 5);
        CHECK(ppcs.deltaQDc[2] == 5);
        CHECK(ppcs.baseQIdx == baseQ);
    }
    // The TUNE_IQ chroma boost: chroma -= CLIP3(0, 16, new/2 - 14). The
    // qp 20 pin (q(20) = 52): 52/2 - 14 = 12 - below the 16 cap, where
    // the /3 mutant diverges (3).
    {
        rc::RcControl rcCtl{};
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 0;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 20;
        cfg.tune = 3;  // TUNE_IQ
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63, []() {});
        const int newQ = rc::kQuantizerToQindex[20];
        const int chroma = newQ - std::min(16, std::max(0, newQ / 2 - 14));
        const int delta = std::min(63, std::max(-64, chroma - newQ));
        CHECK(ppcs.deltaQDc[1] == delta);
    }
    // The TUNE_VMAF sharpening: the float chain over
    // vmaf_sharpening_amount.
    {
        rc::RcControl rcCtl{};
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 0;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 40;
        cfg.chromaQindexOffsets[0] = -3;
        cfg.tune = 5;  // TUNE_VMAF
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        ppcs.vmafSharpeningAmount = 16384;  // 0.5f
        rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63, []() {});
        // The oracle: base = q(40); chroma offset -3; norm 0.5; qp_scale
        // = base/128 clamp [0.5, 2]; d = -3 - (int)(70 * scale * 0.5 +
        // 0.5).
        const int newQ = rc::kQuantizerToQindex[40];
        float qpScale = (float)newQ / 128.0f;
        qpScale = qpScale < 0.5f ? 0.5f : (qpScale > 2.0f ? 2.0f : qpScale);
        const int d = -3 - (int)(70.0f * qpScale * 0.5f + 0.5f);
        const int dClamped = (int8_t)std::min(63, std::max(-64, d));
        CHECK(ppcs.deltaQDc[1] == dClamped);
        CHECK(ppcs.deltaQDc[2] == dClamped);
    }
    // The qp_on_the_fly arm: the picture_qp table read.
    {
        rc::RcControl rcCtl{};
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 40;
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        ppcs.qpOnTheFly = true;
        ppcs.pictureQp = 30;
        const int baseQ = rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63, []() {});
        CHECK(baseQ == rc::kQuantizerToQindex[30]);
    }
    // The startup-gop qp offset + the extended crf offset.
    {
        rc::RcControl rcCtl{};
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 30;
        cfg.startupQpOffset = 5;
        cfg.extendedCrfQindexOffset = 3;
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        ppcs.isStartupGop = true;
        const int baseQ = rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63, []() {});
        CHECK(baseQ == rc::kQuantizerToQindex[35] + 3);
    }
    // The fixed-offset arms: use_fixed == 1 (the scs_qindex reset), the
    // inter tl offset / the key offset.
    {
        rc::RcControl rcCtl{};
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.temporalLayerIndex = 2;
        rc::CrfCqpCfgCarrier cfg{};
        cfg.qp = 30;
        cfg.useFixedQindexOffsets = 1;
        cfg.qindexOffsets[2] = 10;
        rc::CrfCqpPcsCarrier ppcs{};
        rc::CodedFramesQueueCarrier queue{};
        const int baseQ = rc::rcCalcQindexCrfCqp(rcCtl, pcs, ppcs, cfg, queue, false, false, false, 2, false, 0, 8, 63, []() {});
        CHECK(baseQ == rc::kQuantizerToQindex[30] + 10);
        // The MAX_QP_VALUE extended-crf arm: qp == 63 + an offset.
        rc::RcControl rcCtl2{};
        rc::PcsCarrier pcs2{};
        pcs2.frameType = 1;
        rc::CrfCqpCfgCarrier cfg2{};
        cfg2.qp = 63;
        cfg2.extendedCrfQindexOffset = 56;
        rc::CrfCqpPcsCarrier ppcs2{};
        rc::CodedFramesQueueCarrier queue2{};
        const int baseQ2 =
            rc::rcCalcQindexCrfCqp(rcCtl2, pcs2, ppcs2, cfg2, queue2, false, false, false, 2, false, 0, 8, 63,
                                   []() {});
        const int q63 = rc::kQuantizerToQindex[63];
        CHECK(baseQ2 == q63 + (255 - q63) * 56 / 56);
    }
}
// ---- A9E S18: rc_crf_cqp.c capped_crf_reencode (:582-671) +
// svt_av1_coded_frames_stat_calc (:672-781) ----
// This RESOLVES the recodeLoopUpdateQ park (the capped_crf_reencode
// call site at the AOM_Q + max_bit_rate + tl==0 branch). The queue
// carrier gains the full entry view; the max/min-bit_actual_per_gop
// block is the reference's own #if DEBUG_RC_CAP_LOG (dead in the
// reference build - named park).

TEST_CASE("capped_crf_reencode's overshoot binary search") {
    namespace rc = l15_rc;
    std::vector<rc::CodedFramesStatsEntryView> slots(rc::kCodedFramesStatQueueMaxDepth);
    for (auto& s : slots) {
        s.frameTotalBitActual = -1;
        s.pictureNumber = 0;
        s.endOfSequenceFlag = false;
    }
    rc::CodedFramesQueueCarrier queue{};
    std::vector<std::int64_t> flat(rc::kCodedFramesStatQueueMaxDepth, 0);
    queue.entries = slots.data();
    queue.frameTotalBitActual = flat.data();

    rc::RcControl rcCtl{};
    rcCtl.rateAveragePeriod = 8;
    rcCtl.bestQuality = 10;
    rcCtl.worstQuality = 200;
    rcCtl.activeWorstQuality = 150;
    rc::PcsCarrier pcs{};
    pcs.temporalLayerIndex = 0;
    pcs.pictureNumber = 0;
    pcs.projectedFrameSize = 10000;
    pcs.maxFrameSize = 5000;
    const int q = 100;
    int qWork = q;

    rc::cappedCrfReencode(rcCtl, pcs, queue, &qWork, 8000, 30.0, 0, 30, 0, 63, 1, 0.0);

    // The binary search: ref_q = convertQ(150), ref_bits 10000,
    // target 5000 -> the first q whose 10000 * ref_q / q(mid) <= 5000,
    // i.e. q(mid) >= 2 * ref_q. The oracle recomputes the walk.
    const double refQ = rc::convertQindexToQ(rcCtl.activeWorstQuality, 8);
    int low = rcCtl.bestQuality;
    int high = rcCtl.worstQuality;
    while (low < high) {
        const int mid = (low + high) >> 1;
        const double qTmp1 = rc::convertQindexToQ(mid, 8);
        const int midBits = (int)((std::int64_t)(10000 * refQ / qTmp1));
        if (midBits > 5000) low = mid + 1; else high = mid;
    }
    rc::RcConfig clampCfg{};
    clampCfg.minQpAllowed = 0;
    clampCfg.maxQpAllowed = 63;
    CHECK(rcCtl.activeWorstQuality == rc::clampQindex(clampCfg, low));
    CHECK(pcs.topIndex == rcCtl.activeWorstQuality);
    CHECK(pcs.qHigh == rcCtl.activeWorstQuality);
    CHECK(qWork == q);  // q passes through (the reencode mutates the rc state)
}

TEST_CASE("capped_crf_reencode's undershoot drain arms") {
    namespace rc = l15_rc;
    // projected < max/3 -> active_worst /= 5 (clamped at the qp floor).
    // The drain arm's gate: available_bit_ratio (99, one 10-bit entry
    // spent) > available_frames_ratio (87, 7 of 8 remaining).
    {
        rc::RcControl rcCtl{};
        rcCtl.rateAveragePeriod = 8;
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.activeWorstQuality = 150;
        rc::PcsCarrier pcs{};
        pcs.temporalLayerIndex = 0;
        pcs.pictureNumber = 0;
        pcs.loopCount = 0;
        pcs.projectedFrameSize = 1000;
        pcs.maxFrameSize = 9000;
        int qWork = 100;
        rc::CodedFramesQueueCarrier queue{};
        std::vector<std::int64_t> flat(rc::kCodedFramesStatQueueMaxDepth, 0);
        flat[0] = 10;
        queue.frameTotalBitActual = flat.data();
        rc::cappedCrfReencode(rcCtl, pcs, queue, &qWork, 8000, 30.0, 0, 30, 0, 63, 1, 0.0);
        CHECK(rcCtl.activeWorstQuality == 150 - 150 / 5);
    }
    // projected in [max/2, 2max/3) -> the /12 arm.
    {
        rc::RcControl rcCtl{};
        rcCtl.rateAveragePeriod = 8;
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.activeWorstQuality = 150;
        rc::PcsCarrier pcs{};
        pcs.temporalLayerIndex = 0;
        pcs.loopCount = 0;
        pcs.projectedFrameSize = 5500;
        pcs.maxFrameSize = 9000;
        int qWork = 100;
        rc::CodedFramesQueueCarrier queue{};
        std::vector<std::int64_t> flat(rc::kCodedFramesStatQueueMaxDepth, 0);
        flat[0] = 10;
        queue.frameTotalBitActual = flat.data();
        rc::cappedCrfReencode(rcCtl, pcs, queue, &qWork, 8000, 30.0, 0, 30, 0, 63, 1, 0.0);
        CHECK(rcCtl.activeWorstQuality == 150 - 150 / 12);
    }
    // loop_count != 0: the arm is gated off.
    {
        rc::RcControl rcCtl{};
        rcCtl.rateAveragePeriod = 8;
        rcCtl.bestQuality = 10;
        rcCtl.worstQuality = 200;
        rcCtl.activeWorstQuality = 150;
        rc::PcsCarrier pcs{};
        pcs.temporalLayerIndex = 0;
        pcs.loopCount = 1;
        pcs.projectedFrameSize = 1000;
        pcs.maxFrameSize = 9000;
        int qWork = 100;
        rc::CodedFramesQueueCarrier queue{};
        std::vector<std::int64_t> flat(rc::kCodedFramesStatQueueMaxDepth, 0);
        queue.frameTotalBitActual = flat.data();
        rc::cappedCrfReencode(rcCtl, pcs, queue, &qWork, 8000, 30.0, 0, 30, 0, 63, 1, 0.0);
        CHECK(rcCtl.activeWorstQuality == 150);
    }
}

TEST_CASE("coded_frames_stat_calc writes the entry and slides the head") {
    namespace rc = l15_rc;
    std::vector<rc::CodedFramesStatsEntryView> slots(rc::kCodedFramesStatQueueMaxDepth);
    for (auto& s : slots) {
        s.frameTotalBitActual = -1;
        s.pictureNumber = 0;
        s.endOfSequenceFlag = false;
    }
    rc::CodedFramesQueueCarrier queue{};
    queue.entries = slots.data();

    rc::RcControl rcCtl{};
    rcCtl.rateAveragePeriod = 4;
    rc::PcsCarrier pcs{};
    pcs.pictureNumber = 10;
    pcs.totalNumBits = 777;
    std::uint32_t head = 0;

    // First call: the head entry (-1 sentinel) gets the stats; the slide
    // walk: [0..4) all filled (3 + the new one at the entry slot... the
    // entry slot = (10 - queue[head].picture_number) + head wrapped).
    rc::codedFramesStatCalc(rcCtl, pcs, queue, head, 8000.0, 30.0, false);
    CHECK(slots[10].frameTotalBitActual == 777);
    CHECK(slots[10].pictureNumber == 10);
    // The slide: the head entry (slot 0, still -1) fails the
    // frame_total_bit_actual != -1 check -> move flag false -> no
    // advance.
    CHECK(head == 0);

    // Fill slots 0..3 to open the slide: the head entry (slot 0) filled
    // -> the walk runs to the period bound -> the reset (poc += 2000,
    // bits = -1) + the head advance.
    for (int i = 0; i < 4; ++i) {
        slots[i].frameTotalBitActual = 100;
        slots[i].pictureNumber = (std::uint64_t)i;
    }
    pcs.pictureNumber = 11;
    pcs.totalNumBits = 888;
    rc::codedFramesStatCalc(rcCtl, pcs, queue, head, 8000.0, 30.0, false);
    CHECK(slots[11].frameTotalBitActual == 888);
    // The head advanced by one; the reset sentinel at the OLD head.
    CHECK(head == 1);
    CHECK(slots[0].frameTotalBitActual == -1);
    CHECK(slots[0].pictureNumber == 2000);
}
// ---- A9E S19: rc_aq.c sb_setup_lambda (:453-504) +
// svt_aom_sb_qp_derivation_tpl_la (:511-548) - the TPL wall resolves.
// The mi tables carry (miSizeWide/miSizeHigh, common_utils.c:292-293);
// coded_to_superres_mi (resize.h:71) = (mi * denom + SCALE_NUMERATOR/2)
// / SCALE_NUMERATOR (SCALE_NUMERATOR = 8, resize.h).

TEST_CASE("sb_setup_lambda scales the tpl rdmult grid") {
    namespace rc = l15_rc;
    // A 64x64 SB at (0,0) on a 128x128 luma (mi_rows 32), synth 16, no
    // superres: the grid = 8x8 base blocks of 16x16 (num_mi 4) ->
    // num_cols/rows 8/8; the SB covers bcols 4 x brows 4 = 16 blocks.
    const int N = 64;
    std::vector<double> factors(N, 2.0);
    std::vector<double> sbFactors(N, 0.0);
    rc::PcsCarrier pcs{};
    pcs.frameWidth = 128;
    pcs.frameHeight = 128;
    pcs.baseQIdx = 100;

    rc::SbLambdaView sb{};
    sb.orgX = 0;
    sb.orgY = 0;
    sb.index = 0;
    sb.qindex = 120;

    rc::sbSetupLambda(pcs, sb, 110 /* me qindex */, factors.data(), sbFactors.data(), 8 /* denom: SCALE_NUMERATOR, the no-superres default */,
                      128 /* unscaled width */, 32 /* mi_rows */, 0 /* synth blk 16 */, 12 /* BLOCK_64X64 */,
                      false /* !hbd */);

    // The oracle: orig = computeRdMult(100, 100); new = computeRdMult(
    // 120, 110); scale = new/orig; log_sum = 16 * log(2.0);
    // scale_adj = scale / exp(log(2.0)) = scale / 2; the 16 blocks
    // (indices 0..3 + 8..11 + 16..19 + 24..27) *= scale_adj.
    const double orig = (double)rc::computeRdMult(pcs, 100, 100, 8, false, false);
    const double newRd = (double)rc::computeRdMult(pcs, 120, 110, 8, false, false);
    const double scaleAdj = newRd / orig / 2.0;
    int touched = 0;
    int untouched = 0;
    for (int i = 0; i < N; ++i) {
        const int row = i / 8;
        const int col = i % 8;
        const bool inSb = row < 4 && col < 4;
        if (inSb) {
            ++touched;
            CHECK(std::fabs(sbFactors[i] - 2.0 * scaleAdj) < 1e-9);
        } else {
            ++untouched;
            CHECK(std::fabs(sbFactors[i] - 0.0) < 1e-9);
        }
    }
    CHECK(touched == 16);
    CHECK(untouched == 48);
    CHECK(pcs.blkLambdaTuning == true);
}

TEST_CASE("sb_qp_derivation_tpl_la gates and clamps the sb walk") {
    namespace rc = l15_rc;
    // Four SBs on a 128x128 luma (the lambda grid walk reaches 8x8 = 64
    // cells); the tpl walk applies get_deltaq_offset + the 35-clamp +
    // the [1, 255] clip + the lambda arm.
    const int N = 4;
    std::vector<double> factors(64, 2.0);
    std::vector<double> sbFactors(64, 0.0);
    std::vector<double> beta(N, 0.01);
    std::vector<std::int16_t> qindex(N, 100);
    std::vector<std::uint8_t> meQ(N, 100);
    std::vector<rc::SbLambdaView> sbs(N);
    for (int i = 0; i < N; ++i) {
        sbs[i] = rc::SbLambdaView{};
        sbs[i].orgX = (i % 2) * 64;
        sbs[i].orgY = (i / 2) * 64;
        sbs[i].index = (std::uint32_t)i;
        sbs[i].qindex = 100;
    }
    rc::PcsCarrier pcs{};
    pcs.sliceType = rc::kBslice;
    pcs.frameWidth = 128;
    pcs.frameHeight = 128;
    pcs.baseQIdx = 100;

    rc::sbQpDerivationTplLa(pcs, 8, N, N, false, false, true /* r0DeltaQpQuant */, true /* r0DeltaQpMd */,
                            true /* tplIsValid */, beta.data(), sbs.data(), meQ.data(), factors.data(),
                            sbFactors.data(), 8, 128, 32, 0, 12, false);

    // The delta per SB: get_deltaq_offset(bd 8, 100, 0.01, !intra) ->
    // clamp [-35, 35] -> qindex = CLIP3(1, 255, 100 + offset).
    for (int i = 0; i < N; ++i) {
        const int offset = rc::getDeltaqOffset(8, 100, 0.01, false);
        const int clamped = std::min(35, std::max(-35, offset));
        const int expect = std::min(255, std::max(1, 100 + clamped));
        CHECK(sbs[i].qindex == expect);
        CHECK(pcs.deltaQPresent == true);
    }
    // The gates: tpl_is_valid 0 -> the walk skipped entirely.
    {
        std::vector<std::int16_t> q2(N, 100);
        std::vector<rc::SbLambdaView> sbs2(N);
        for (int i = 0; i < N; ++i) sbs2[i] = rc::SbLambdaView{};
        rc::PcsCarrier pcs2{};
        rc::sbQpDerivationTplLa(pcs2, 8, N, N, false, false, true, true, false /* tplIsValid */, beta.data(),
                                sbs2.data(), meQ.data(), factors.data(), sbFactors.data(), 8, 128, 32, 0, 12,
                                false);
        CHECK(sbs2[0].qindex == 0);
    }
    // The 9*4-1 clamp: a large beta drives the raw offset past +-35 ->
    // the clip binds (q 100 -> 65 / 135).
    {
        std::vector<double> bigBeta(N, 1e-4);
        std::vector<std::int16_t> q2(N, 100);
        std::vector<rc::SbLambdaView> sbs2(N);
        for (int i = 0; i < N; ++i) {
            sbs2[i] = rc::SbLambdaView{};
        sbs2[i].orgX = (i % 2) * 64;
        sbs2[i].orgY = (i / 2) * 64;
        sbs2[i].index = (std::uint32_t)i;
        sbs2[i].qindex = 100;
    }
        rc::PcsCarrier pcs2{};
        pcs2.sliceType = rc::kBslice;
        pcs2.frameWidth = 128;
        pcs2.frameHeight = 128;
        pcs2.baseQIdx = 100;
        rc::sbQpDerivationTplLa(pcs2, 8, N, N, false, false, true, true, true, bigBeta.data(), sbs2.data(),
                                meQ.data(), factors.data(), sbFactors.data(), 8, 128, 32, 0, 12, false);
        const int raw = rc::getDeltaqOffset(8, 100, 1e-4, false);
        REQUIRE(std::abs(raw) > 35);  // the fixture must exceed the band
        CHECK(sbs2[0].qindex == (std::int16_t)std::min(255, std::max(1, 100 + std::min(35, std::max(-35, raw)))));
    }
}
// ---- A9E S20: rc_vbr_cbr.c svt_av1_rc_process_rate_allocation
// (:779-806) - the composition driver (the mutex pair is the named
// park). The CBR arm routes one_pass_rt_rate_alloc; the VBR arm runs
// restore_param -> process_rc_stat -> set_target_rate -> store_param.

TEST_CASE("rc_process_rate_allocation routes the arms and the reset gate") {
    namespace rc = l15_rc;
    // The VBR arm at picture 0: the reset gate fires (set_rc_buffer_sizes
    // + rc_init), the tpl boost arm (KF + tpl + r0), then the VBR walk.
    {
        rc::RcControl rcCtl{};
        rcCtl.avgFrameBandwidth = 10000;
        rcCtl.maxFrameBandwidth = 50000;
        rcCtl.kfBoost = 400;
        rcCtl.gfuBoost = 300;
        rcCtl.framesSinceKey = 1;
        rcCtl.rateAveragePeriod = 8;
        rcCtl.vbrBitsOffTarget = 1000;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcVbr;
        rcCfg.underShootPct = 25;
        rcCfg.overShootPct = 25;
        rcCfg.bestAllowedQ = 0;
        rcCfg.worstAllowedQ = 255;
        rc::PcsCarrier pcs{};
        // restore_two_pass_param derives statsInCount from the end/offset
        // pair (start + offset .. end), not from the twopass struct's
        // prefilled count. Without these the count became 0 and
        // restoreParam's statsIn[count - 1] read 56 bytes before stats
        // (ASan heap-buffer-overflow, 2026-12-25).
        pcs.statsInOffset = 0;
        pcs.statsInEndOffset = 8;
        pcs.frameType = 0;  // KEY
        pcs.pictureNumber = 0;
        pcs.updateType = rc::kSvtAv1KfUpdate;
        pcs.temporalLayerIndex = 0;
        pcs.hierarchicalLevels = 2;
        pcs.r0 = 100.0;
        pcs.tplCtrls.enable = 1;
        pcs.baseFrameTarget = 9000;
        rc::TwoPassCarrier twopass{};
        rc::RcIntervalParamCarrier rcParam{};
        rc::RcIntervalParamCarrier rcParamIn = rcParam;
        std::vector<rc::FirstpassStatsCarrier> stats(8);
        for (int k = 0; k < 8; ++k) {
            stats[k] = rc::FirstpassStatsCarrier{};
            stats[k].frame = (double)k;
            stats[k].codedError = 1000.0;
            stats[k].duration = 1.0;
            stats[k].count = 1.0;
            stats[k].statStruct.totalNumBits = 1000;
        }
        twopass.statsIn = stats.data();
        twopass.statsInCount = 8;
        twopass.hasTotalStats = true;
        twopass.kfGroupBits = 9200;
        twopass.kfGroupErrorLeft = 4600;

        bool reinitCalled = false;
        std::int64_t lastAccum = 0;
        rc::GfGroupMemberView gfGroup[4];
        rc::GfGroupPocView poc[4];
        for (int i = 0; i < 4; ++i) {
            gfGroup[i] = rc::GfGroupMemberView{};
            gfGroup[i].totalNumBits = 460 * (i + 1);
            gfGroup[i].baseFrameTarget = -777;
            poc[i] = rc::GfGroupPocView{};
            poc[i].hasPcs = true;
            poc[i].pictureNumber = (std::uint64_t)(i + 1);
            poc[i].gfUpdateDue = true;
        }
        rc::rcProcessRateAllocation(rcCtl, rcCfg, pcs, twopass, rcParam, nullptr, nullptr, stats.data(),
                                    true /* resetGate: picture 0 */, 8 /* bandwidth */,
                                    500000 /* targetBitRate */, 30.0 /* newFramerate */, 0, 1 /* num/den */,
                                    2 /* hierarchical */, 190 /* vbrmaxSection */, 40 /* vbrminSection */,
                                    51 /* intraPeriod */, 68 /* mbRows */, 0 /* ladMg */, 16 /* framesInSw */,
                                    false /* gopConst */, 8 /* bitDepth */, false /* downsample */, 1920, 1080,
                                    2 /* inputResolution */, gfGroup, poc, false, lastAccum, 100.0, false, false,
                                    false, false, [&reinitCalled]() { reinitCalled = true; });

        CHECK(reinitCalled == true);
        // The tpl boost arm ran: r0 mutated by the KEY arm (no adjust
        // factor -> 100 / islice-div(2) = 50).
        CHECK(std::fabs(pcs.r0 - 50.0) < 1e-9);
        // The store_param arm wrote the interval-param kf-group state.
        CHECK(rcParam.kfGroupBits == twopass.kfGroupBits);
        CHECK(rcParam.kfGroupErrorLeft == twopass.kfGroupErrorLeft);
        // The set_target_rate arm wrote this_frame_target from base.
        CHECK(pcs.thisFrameTarget == 9000 + 62);
    }
    // The CBR arm: one_pass_rt_rate_alloc routes (the buffer level walk).
    {
        rc::RcControl rcCtl{};
        rcCtl.avgFrameBandwidth = 10000;
        rcCtl.maxFrameBandwidth = 50000;
        rcCtl.optimalBufferLevel = 80000;
        rcCtl.bufferLevel = 80000;
        rcCtl.startingBufferLevel = 80000;
        rcCtl.kfBoost = 400;
        rcCtl.gfuBoost = 300;
        rcCtl.framesSinceKey = 1;
        rc::RcConfig rcCfg{};
        rcCfg.mode = l15_rc::kRcCbr;
        rc::PcsCarrier pcs{};
        pcs.frameType = 1;
        pcs.pictureNumber = 5;  // no reset gate
        pcs.updateType = rc::kSvtAv1LfUpdate;
        pcs.baseFrameTarget = 9000;
        rc::TwoPassCarrier twopass{};
        rc::RcIntervalParamCarrier rcParam{};
        bool called = false;
        std::int64_t lastAccum = 0;
        rc::rcProcessRateAllocation(rcCtl, rcCfg, pcs, twopass, rcParam, nullptr, nullptr, nullptr, false, 0,
                                    500000, 30.0, 0, 1, 2, 190, 40, 51, 68, 0, 16, false, 8, false, 1920, 1080,
                                    2, nullptr, nullptr, false, lastAccum, 0.0, false, false, false, false,
                                    [&called]() { called = true; });
        CHECK(called == false);
        // The CBR target: the one-pass walk's own arithmetic (the landed
        // calcPframeTargetSizeOnePassCbr over the diff 0) - the target
        // moves to the diff-0 base target.
        CHECK(pcs.thisFrameTarget == 10000);
    }
}
