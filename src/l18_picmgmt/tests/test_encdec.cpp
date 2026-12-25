#include <doctest.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

#include "encdec.h"
#include "cdfavg.h"

using namespace l18_picmgmt;

// 1:1 target: svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-123), the
// count derivation head. The clamps: segColCount = min(segColCount,
// pic_width_sb); segRowCount = min(segRowCount, pic_height_sb) then
// min(segRowCount, segments_ptr->segment_max_row_count); then
// sb_row_count = pic_height_sb, sb_band_count =
// BAND_TOTAL_COUNT(pic_height_sb, pic_width_sb) = h + w - 1,
// segment_row_count = clamped segRowCount, segment_band_count =
// BAND_TOTAL_COUNT(clamped rows, clamped cols) - 1, segment_ttl_count =
// rows * bands.
TEST_CASE("encdec segmentsInit derives the segment counts") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 60, 37) == l18_picmgmt::EB_ErrorNone);

    l18_picmgmt::segmentsInit(&seg, 4, 4, 64, 64);
    CHECK(seg.sb_row_count == 64);
    CHECK(seg.sb_band_count == 64 + 64 - 1);
    CHECK(seg.segment_row_count == 4);
    CHECK(seg.segment_band_count == 4 + 4 - 1);
    CHECK(seg.segment_ttl_count == 4u * 7u);
    // The ctor-derived maxima (enc_dec_segments.c:42-44).
    CHECK(seg.segment_max_row_count == 37);
    CHECK(seg.segment_max_band_count == 97);
    CHECK(seg.segment_max_total_count == 37u * 97u);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the per-segment dependency map init (enc_dec_segments.c:125-145).
// The map is zeroed, then for every row, for every valid segment in
// [starting, ending]: right neighbor (segment+1 while < ending) is
// incremented; bottom neighbor (segment + segment_band_count) is incremented
// when row is not the last AND segment+band >= next row's starting index.
TEST_CASE("encdec segmentsInit builds the dependency map") {
    const std::uint32_t pic_w = 5, pic_h = 7, seg_col = 3, seg_row = 3;
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, seg_col, seg_row) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, seg_col, seg_row, pic_w, pic_h);

    // Independent oracle: recompute from the landed arrays (valid counts +
    // row controls) with a second transcription of the increment rules.
    const std::uint32_t bands = seg.segment_band_count;
    std::vector<std::uint8_t> exp(seg.segment_ttl_count, 0);
    for (std::uint32_t row = 0; row < seg.segment_row_count; ++row) {
        for (std::uint32_t s = seg.row_array[row].starting_seg_index; s <= seg.row_array[row].ending_seg_index;
             ++s) {
            if (seg.valid_sb_count_array[s] == 0) {
                continue;
            }
            if (s < seg.row_array[row].ending_seg_index) {
                ++exp[s + 1];
            }
            if (row < seg.segment_row_count - 1 && s + bands >= seg.row_array[row + 1].starting_seg_index) {
                ++exp[s + bands];
            }
        }
    }
    for (std::uint32_t i = 0; i < exp.size(); ++i) {
        CHECK(seg.dep_map.dependency_map[i] == exp[i]);
    }
    // Spot facts: segment 0 is always the top-left SB and has a right
    // neighbor; the last valid segment of the last row has neither.
    CHECK(seg.dep_map.dependency_map[1] >= 1);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: assign_enc_dec_segments (enc_dec_process.c:248-346), the
// MDC_INPUT branch (:261-:275): every row's current_seg_index resets to its
// starting_seg_index; *segmentInOutIndex = row 0's current; the task flips to
// ENCDEC_TASKS_CONTINUE; row 0's current advances; returns true. The
// feedback fifo hook must NOT be touched.
TEST_CASE("encdec assignEncDecSegments MDC_INPUT resets rows and starts segment 0") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 3, 3) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 3, 3, 4, 4);

    l18_picmgmt::EncDecTasks task;
    task.pcs_wrapper = nullptr;
    task.input_type = l18_picmgmt::ENCDEC_TASKS_MDC_INPUT;
    task.enc_dec_segment_row = -7;
    task.tile_group_index = 2;

    // Advance row 1's current off its start so the reset is observable.
    seg.row_array[1].current_seg_index = static_cast<std::uint16_t>(seg.row_array[1].starting_seg_index + 5);

    std::uint16_t segIdx = 0xABCD;
    int feedbackCalls = 0;
    l18_picmgmt::EncDecFeedbackSink sink;
    sink.userData = &feedbackCalls;
    sink.post = [](void* ud, const l18_picmgmt::EncDecTasks&) { ++*static_cast<int*>(ud); };

    CHECK(l18_picmgmt::assignEncDecSegments(&seg, &segIdx, &task, sink));
    CHECK(segIdx == seg.row_array[0].starting_seg_index);
    CHECK(task.input_type == l18_picmgmt::ENCDEC_TASKS_CONTINUE);
    CHECK(seg.row_array[0].current_seg_index == seg.row_array[0].starting_seg_index + 1);
    // Every other row was reset to its starting index.
    CHECK(seg.row_array[1].current_seg_index == seg.row_array[1].starting_seg_index);
    CHECK(seg.row_array[2].current_seg_index == seg.row_array[2].starting_seg_index);
    CHECK(feedbackCalls == 0);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the ENCDEC_INPUT branch (enc_dec_process.c:277-:283): start on
// the assigned row's current index, flip to CONTINUE, advance that row only.
TEST_CASE("encdec assignEncDecSegments ENCDEC_INPUT starts the assigned row") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 3, 3) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 3, 3, 4, 4);

    l18_picmgmt::EncDecTasks task;
    task.pcs_wrapper = reinterpret_cast<void*>(0x5A5A);
    task.input_type = l18_picmgmt::ENCDEC_TASKS_ENCDEC_INPUT;
    task.enc_dec_segment_row = 2;
    task.tile_group_index = 0;

    std::uint16_t segIdx = 0;
    int feedbackCalls = 0;
    l18_picmgmt::EncDecFeedbackSink sink;
    sink.userData = &feedbackCalls;
    sink.post = [](void* ud, const l18_picmgmt::EncDecTasks&) { ++*static_cast<int*>(ud); };

    CHECK(l18_picmgmt::assignEncDecSegments(&seg, &segIdx, &task, sink));
    CHECK(segIdx == seg.row_array[2].starting_seg_index);
    CHECK(task.input_type == l18_picmgmt::ENCDEC_TASKS_CONTINUE);
    CHECK(seg.row_array[2].current_seg_index == seg.row_array[2].starting_seg_index + 1);
    CHECK(seg.row_array[0].current_seg_index == seg.row_array[0].starting_seg_index);
    CHECK(feedbackCalls == 0);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the CONTINUE branch (enc_dec_process.c:285-:339). Setup: a
// single segment row (segment_row_count 1) so no bottom-left neighbor exists;
// dependency_map[right] = 1. The branch decrements it to 0, self-assigns
// (segmentInOutIndex = the row's current index, current++), returns true, no
// feedback task.
TEST_CASE("encdec assignEncDecSegments CONTINUE clears the right-neighbor dependency") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 2, 1) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 2, 1, 4, 4);

    l18_picmgmt::EncDecTasks task;
    task.pcs_wrapper = reinterpret_cast<void*>(0x77);
    task.input_type = l18_picmgmt::ENCDEC_TASKS_CONTINUE;
    task.enc_dec_segment_row = 0;
    task.tile_group_index = 0;

    // Simulate a prior handout of segment 0: segIdx = 0, the row's current
    // was advanced to starting+1 by that handout, dep[1] = 1 (from init).
    std::uint16_t segIdx = 0;
    seg.row_array[0].current_seg_index = static_cast<std::uint16_t>(seg.row_array[0].starting_seg_index + 1);
    int feedbackCalls = 0;
    l18_picmgmt::EncDecFeedbackSink sink;
    sink.userData = &feedbackCalls;
    sink.post = [](void* ud, const l18_picmgmt::EncDecTasks&) { ++*static_cast<int*>(ud); };

    CHECK(l18_picmgmt::assignEncDecSegments(&seg, &segIdx, &task, sink));
    // Segment 0 was consumed; the right neighbor dep cleared and segment 1
    // self-assigned: segIdx = row0's current, which is starting+1.
    CHECK(segIdx == seg.row_array[0].starting_seg_index + 1);
    CHECK(seg.row_array[0].current_seg_index == seg.row_array[0].starting_seg_index + 2);
    CHECK(seg.dep_map.dependency_map[seg.row_array[0].starting_seg_index + 1] == 0);
    CHECK(feedbackCalls == 0);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the CONTINUE bottom-left branch (enc_dec_process.c:309-:326),
// the not-self-assigned path: the right neighbor does not exist (segment =
// the row's ending), the bottom-left dep hits 0 -> assign the NEXT row's
// current index and advance it; returns true; no feedback task.
TEST_CASE("encdec assignEncDecSegments CONTINUE assigns the bottom-left row") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 2, 2) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 2, 2, 4, 4);

    l18_picmgmt::EncDecTasks task;
    task.pcs_wrapper = reinterpret_cast<void*>(0x77);
    task.input_type = l18_picmgmt::ENCDEC_TASKS_CONTINUE;
    task.enc_dec_segment_row = 0;
    task.tile_group_index = 0;

    // Simulate the prior handout of row 0's ENDING segment: current advanced
    // past it; its bottom-left neighbor's dependency is 1.
    const std::uint16_t ending = seg.row_array[0].ending_seg_index;
    std::uint16_t segIdx = ending;
    seg.row_array[0].current_seg_index = static_cast<std::uint16_t>(ending + 1);
    const std::uint16_t bottomLeft = static_cast<std::uint16_t>(ending + seg.segment_band_count);
    seg.dep_map.dependency_map[bottomLeft] = 1;

    int feedbackCalls = 0;
    l18_picmgmt::EncDecFeedbackSink sink;
    sink.userData = &feedbackCalls;
    sink.post = [](void* ud, const l18_picmgmt::EncDecTasks&) { ++*static_cast<int*>(ud); };

    CHECK(l18_picmgmt::assignEncDecSegments(&seg, &segIdx, &task, sink));
    CHECK(segIdx == seg.row_array[1].starting_seg_index);
    CHECK(seg.row_array[1].current_seg_index == seg.row_array[1].starting_seg_index + 1);
    CHECK(seg.dep_map.dependency_map[bottomLeft] == 0);
    CHECK(feedbackCalls == 0);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the CONTINUE both-neighbors path (enc_dec_process.c:294-:337):
// the right neighbor AND the bottom-left neighbor both hit 0 -> the right
// self-assigns and the bottom-left becomes a FEEDBACK task posted through
// the hook with row = current row + 1 and the ENCDEC_TASKS_ENCDEC_INPUT
// type, carrying the task's pcs_wrapper and tile_group_index.
TEST_CASE("encdec assignEncDecSegments CONTINUE posts a feedback task for the second row") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 2, 2) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 2, 2, 4, 4);

    l18_picmgmt::EncDecTasks task;
    task.pcs_wrapper = reinterpret_cast<void*>(0x99);
    task.input_type = l18_picmgmt::ENCDEC_TASKS_CONTINUE;
    task.enc_dec_segment_row = 0;
    task.tile_group_index = 3;

    const std::uint16_t ending = seg.row_array[0].ending_seg_index - 1; // not the row's last
    std::uint16_t segIdx = ending;
    seg.row_array[0].current_seg_index = static_cast<std::uint16_t>(ending + 1);
    const std::uint16_t bottomLeft = static_cast<std::uint16_t>(ending + seg.segment_band_count);
    seg.dep_map.dependency_map[bottomLeft] = 1;

    static l18_picmgmt::EncDecTasks lastFeedback; // the sink's capture box
    lastFeedback.input_type = 0xFFFF;
    l18_picmgmt::EncDecFeedbackSink sink;
    sink.userData = &lastFeedback;
    sink.post = [](void* ud, const l18_picmgmt::EncDecTasks& t) {
        *static_cast<l18_picmgmt::EncDecTasks*>(ud) = t;
    };

    CHECK(l18_picmgmt::assignEncDecSegments(&seg, &segIdx, &task, sink));
    // The right neighbor self-assigned.
    CHECK(segIdx == seg.row_array[0].current_seg_index - 1);
    CHECK(seg.dep_map.dependency_map[bottomLeft] == 0);
    // The bottom-left went to the feedback sink as ENCDEC_INPUT for row+1.
    CHECK(lastFeedback.input_type == l18_picmgmt::ENCDEC_TASKS_ENCDEC_INPUT);
    CHECK(lastFeedback.enc_dec_segment_row == 1);
    CHECK(lastFeedback.pcs_wrapper == task.pcs_wrapper);
    CHECK(lastFeedback.tile_group_index == 3);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the kernel_iter segment-walk head (enc_dec_process.c:2812-:2821).
// Per assigned segment index:
//   x/y_sb_start_index = x/y_start_array[segment]
//   sb_start_index     = y_start * tile_group_width_in_sb + x_start
//   sb_segment_count   = valid_sb_count_array[segment]
//   segment_row_index  = segment / segment_band_count
//   segment_band_index = segment - row_index * segment_band_count
//   segment_band_size  = (sb_band_count * (band_index + 1) + band_count - 1)
//                        / band_count
TEST_CASE("encdec segmentWalkRange derives the SB walk bounds") {
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, 2, 2) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, 2, 2, 4, 4); // 4x4 SBs, 2x2 segments

    const std::uint32_t tgWidth = 4; // a single tile group spanning the frame
    for (std::uint32_t s = 0; s < seg.segment_ttl_count; ++s) {
        l18_picmgmt::SegWalkRange r;
        r.xSbStart = 0xDEAD;
        r.ySbStart = 0xBEEF;
        r.sbStartIndex = 0xDEAD;
        r.sbSegmentCount = 0xDEAD;
        r.segmentBandSize = 0xDEAD;
        l18_picmgmt::segmentWalkRange(&seg, s, tgWidth, &r);

        const std::uint32_t expRow = s / seg.segment_band_count;
        const std::uint32_t expBand = s - expRow * seg.segment_band_count;
        CHECK(r.xSbStart == seg.x_start_array[s]);
        CHECK(r.ySbStart == seg.y_start_array[s]);
        CHECK(r.sbStartIndex == seg.y_start_array[s] * tgWidth + seg.x_start_array[s]);
        CHECK(r.sbSegmentCount == seg.valid_sb_count_array[s]);
        CHECK(r.segmentBandSize ==
              (seg.sb_band_count * (expBand + 1) + seg.segment_band_count - 1) / seg.segment_band_count);
    }
    // Hand fact for segment 0: the walk starts at SB (0,0). The SBs mapping
    // to segment 0 (row 0, band 0 = x+y <= 2 within the top half) are
    // (0,0),(1,0),(2,0),(0,1),(1,1) -> 5.
    l18_picmgmt::SegWalkRange r0;
    l18_picmgmt::segmentWalkRange(&seg, 0, tgWidth, &r0);
    CHECK(r0.xSbStart == 0);
    CHECK(r0.ySbStart == 0);
    CHECK(r0.sbStartIndex == 0);
    CHECK(r0.sbSegmentCount == 5);
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: copy_mv_rate (enc_dec_process.c:36-56). The NMV joint costs
// always copy; the per-component costs copy HP or LP per
// frm_hdr->allow_high_precision_mv; nmvcoststack points at the
// &dst->nmv_costs{,_hp}[i][MV_MAX]; the DV pair copies iff
// frm_hdr->allow_intrabc.
TEST_CASE("encdec copyMvRate copies the mv rate tables per the frame header") {
    // The carrier holds 2x(MV_VALS x 3) int tables - heap-allocate (stack
    // overflow at 2 instances).
    auto src = std::make_unique<l18_picmgmt::MdRateEstCtxCarrier>();
    auto dst = std::make_unique<l18_picmgmt::MdRateEstCtxCarrier>();
    for (std::uint32_t i = 0; i < MV_JOINTS; ++i) {
        src->nmv_vec_cost[i] = static_cast<std::int32_t>(1000 + i);
    }
    for (std::uint32_t c = 0; c < 2; ++c) {
        for (std::uint32_t k = 0; k < MV_VALS; ++k) {
            src->nmv_costs[c][k] = static_cast<std::int32_t>(2000 + c * 10000 + k);
            src->nmv_costs_hp[c][k] = static_cast<std::int32_t>(3000 + c * 10000 + k);
            src->dv_cost[c][k] = static_cast<std::int32_t>(4000 + c * 10000 + k);
        }
    }
    for (std::uint32_t j = 0; j < MV_JOINTS; ++j) {
        src->dv_joint_cost[j] = static_cast<std::int32_t>(5000 + j);
    }

    // Poison the destination.
    std::memset(dst.get(), 0x77, sizeof(*dst));

    l18_picmgmt::FhdrCarrier hdr;
    hdr.allow_high_precision_mv = 1;
    hdr.allow_intrabc = 1;
    l18_picmgmt::copyMvRate(src.get(), &hdr, dst.get());

    for (std::uint32_t i = 0; i < MV_JOINTS; ++i) {
        CHECK(dst->nmv_vec_cost[i] == 1000 + static_cast<int>(i));
    }
    for (std::uint32_t c = 0; c < 2; ++c) {
        for (std::uint32_t k = 0; k < MV_VALS; ++k) {
            CHECK(dst->nmv_costs_hp[c][k] == 3000 + static_cast<int>(c * 10000 + k));
        }
    }
    // nmvcoststack points INTO the destination arrays at [i][MV_MAX].
    CHECK(dst->nmvcoststack[0] == &dst->nmv_costs_hp[0][MV_MAX]);
    CHECK(dst->nmvcoststack[1] == &dst->nmv_costs_hp[1][MV_MAX]);
    for (std::uint32_t c = 0; c < 2; ++c) {
        for (std::uint32_t k = 0; k < MV_VALS; ++k) {
            CHECK(dst->dv_cost[c][k] == 4000 + static_cast<int>(c * 10000 + k));
        }
    }
    for (std::uint32_t j = 0; j < MV_JOINTS; ++j) {
        CHECK(dst->dv_joint_cost[j] == 5000 + static_cast<int>(j));
    }

    // Low-precision fork: the LP tables copy and the stack points at them.
    std::memset(dst.get(), 0x77, sizeof(*dst));
    hdr.allow_high_precision_mv = 0;
    l18_picmgmt::copyMvRate(src.get(), &hdr, dst.get());
    for (std::uint32_t c = 0; c < 2; ++c) {
        for (std::uint32_t k = 0; k < MV_VALS; ++k) {
            CHECK(dst->nmv_costs[c][k] == 2000 + static_cast<int>(c * 10000 + k));
        }
    }
    CHECK(dst->nmvcoststack[0] == &dst->nmv_costs[0][MV_MAX]);
    CHECK(dst->nmvcoststack[1] == &dst->nmv_costs[1][MV_MAX]);

    // Intrabc off: the DV tables are NOT copied.
    std::memset(dst.get(), 0x77, sizeof(*dst));
    hdr.allow_high_precision_mv = 1;
    hdr.allow_intrabc = 0;
    l18_picmgmt::copyMvRate(src.get(), &hdr, dst.get());
    CHECK(dst->dv_cost[0][0] == 0x77777777); // poisoned, never written
    CHECK(dst->dv_joint_cost[0] == 0x77777777);
}

// 1:1 target: reset_segmentation_map (enc_dec_process.c:132-136): memset
// ~0 over map_size bytes; the null-data guard skips (the destructor-raced
// state the reference defends).
TEST_CASE("encdec resetSegmentationMap fills 0xFF and skips null") {
    l18_picmgmt::SegmentationNeighborMap m;
    std::uint8_t backing[8];
    std::memset(backing, 0x12, sizeof(backing));
    m.data = backing;
    m.mapSize = 8;
    l18_picmgmt::resetSegmentationMap(&m);
    for (int i = 0; i < 8; ++i) {
        CHECK(backing[i] == 0xFF);
    }

    // Null data: the guard is a no-op.
    l18_picmgmt::SegmentationNeighborMap nullMap;
    nullMap.data = nullptr;
    nullMap.mapSize = 100;
    l18_picmgmt::resetSegmentationMap(&nullMap); // must not crash
    // The null reset must not touch the real map, and the null carrier keeps
    // its null pointer (the guard is a genuine no-op, not a write elsewhere).
    CHECK(backing[0] == 0xFF);
    CHECK(backing[7] == 0xFF);
    CHECK(nullMap.data == nullptr);
}

// 1:1 target: svt_aom_neighbor_array_unit_reset (neighbor_arrays.c:54-68):
// each non-null array is memset to NEIGHBOR_ARRAY_INVALID (= ~0 -> 0xFF)
// over unit_size * size bytes. Duplicated from l6 (the SYM1 precedent);
// l6's own landed twin is tested there.
TEST_CASE("encdec neighborArrayUnitReset fills each non-null array with 0xFF") {
    // The arrays hold unit_size * size bytes each (the ctor's sizing rule);
    // with unit_size 2 the backing is 32/16/8 bytes.
    std::uint8_t left[32], top[16], topLeft[8];
    std::memset(left, 0, sizeof(left));
    std::memset(top, 0, sizeof(top));
    std::memset(topLeft, 0, sizeof(topLeft));
    l18_picmgmt::NeighborArrayUnit na;
    na.left_array = left;
    na.top_array = top;
    na.top_left_array = topLeft;
    na.left_array_size = 16;
    na.top_array_size = 8;
    na.top_left_array_size = 4;
    na.unit_size = 2;
    na.granularity_log2 = 2;

    l18_picmgmt::neighborArrayUnitReset(&na);
    for (int i = 0; i < 32; ++i) {
        CHECK(left[i] == 0xFF);
    }
    for (int i = 0; i < 16; ++i) {
        CHECK(top[i] == 0xFF);
    }
    for (int i = 0; i < 8; ++i) {
        CHECK(topLeft[i] == 0xFF);
    }

    // Null arrays are skipped without touching anything else.
    std::memset(left, 0x33, sizeof(left));
    na.top_array = nullptr;
    l18_picmgmt::neighborArrayUnitReset(&na);
    for (int i = 0; i < 32; ++i) {
        CHECK(left[i] == 0xFF);
    }
}

// 1:1 target: reset_encode_pass_neighbor_arrays (enc_dec_process.c:141-166).
// Six NAs reset only when !bypass_encdec; five unconditional; the three
// 16-bit NAs when is16bitPipeline && !bypass_encdec. Each tile_idx slot
// holds its own NA.
TEST_CASE("encdec resetEncodePassNeighborArrays honors the bypass and 16-bit gates") {
    // Two tiles, one NA per slot per tile; every array is one byte (unit 1).
    static std::uint8_t bytes[28]; // 14 NAs x 2 tiles x 1 byte
    l18_picmgmt::NeighborArrayUnit units[28];
    for (int i = 0; i < 28; ++i) {
        bytes[i] = 0;
        units[i].left_array = &bytes[i];
        units[i].left_array_size = 1;
        units[i].top_array = nullptr;
        units[i].top_left_array = nullptr;
        units[i].top_array_size = 0;
        units[i].top_left_array_size = 0;
        units[i].unit_size = 1;
        units[i].granularity_log2 = 2;
    }
    // Slot layout: 14 NA kinds, 2 tiles each. ptrs[k*2 + tile].
    l18_picmgmt::NeighborArrayUnit* ptrs[28];
    for (int i = 0; i < 28; ++i) {
        ptrs[i] = &units[i];
    }
    l18_picmgmt::EpNaCarrier pcs;
    pcs.ep_luma_recon_na = &ptrs[0];
    pcs.ep_cb_recon_na = &ptrs[2];
    pcs.ep_cr_recon_na = &ptrs[4];
    pcs.ep_luma_dc_sign_level_coeff_na = &ptrs[6];
    pcs.ep_cb_dc_sign_level_coeff_na = &ptrs[8];
    pcs.ep_cr_dc_sign_level_coeff_na = &ptrs[10];
    pcs.ep_luma_dc_sign_level_coeff_na_update = &ptrs[12];
    pcs.ep_cb_dc_sign_level_coeff_na_update = &ptrs[14];
    pcs.ep_cr_dc_sign_level_coeff_na_update = &ptrs[16];
    pcs.ep_partition_context_na = &ptrs[18];
    pcs.ep_txfm_context_na = &ptrs[20];
    pcs.ep_luma_recon_na_16bit = &ptrs[22];
    pcs.ep_cb_recon_na_16bit = &ptrs[24];
    pcs.ep_cr_recon_na_16bit = &ptrs[26];
    pcs.pic_bypass_encdec = false;
    pcs.is16bitPipeline = false;

    // Poison all 28 bytes, then reset tile 1 only.
    for (int i = 0; i < 28; ++i) {
        bytes[i] = 0x22;
    }
    l18_picmgmt::resetEncodePassNeighborArrays(pcs, 1);

    // The six bypass-gated NAs reset for tile 1.
    for (int k = 0; k < 6; ++k) {
        CHECK(bytes[k * 2 + 1] == 0xFF);
        CHECK(bytes[k * 2 + 0] == 0x22); // tile 0 untouched
    }
    // The five unconditional NAs reset for tile 1.
    for (int k = 6; k < 11; ++k) {
        CHECK(bytes[k * 2 + 1] == 0xFF);
        CHECK(bytes[k * 2 + 0] == 0x22);
    }
    // The three 16-bit NAs: gate off, not reset.
    for (int k = 11; k < 14; ++k) {
        CHECK(bytes[k * 2 + 1] == 0x22);
    }

    // 16-bit pipeline on: the 16-bit NAs reset too.
    for (int i = 0; i < 28; ++i) {
        bytes[i] = 0x22;
    }
    pcs.is16bitPipeline = true;
    l18_picmgmt::resetEncodePassNeighborArrays(pcs, 1);
    for (int k = 11; k < 14; ++k) {
        CHECK(bytes[k * 2 + 1] == 0xFF);
    }

    // bypass_encdec = 1: the six recon/dc-sign NAs are dead resets and stay
    // poisoned; the five unconditional still reset; the 16-bit trio gated
    // by the bypass too.
    for (int i = 0; i < 28; ++i) {
        bytes[i] = 0x22;
    }
    pcs.pic_bypass_encdec = true;
    pcs.is16bitPipeline = true;
    l18_picmgmt::resetEncodePassNeighborArrays(pcs, 1);
    for (int k = 0; k < 6; ++k) {
        CHECK(bytes[k * 2 + 1] == 0x22);
    }
    for (int k = 6; k < 11; ++k) {
        CHECK(bytes[k * 2 + 1] == 0xFF);
    }
    for (int k = 11; k < 14; ++k) {
        CHECK(bytes[k * 2 + 1] == 0x22);
    }
}

// 1:1 target: reset_enc_dec (enc_dec_process.c:171-207). The ed_ctx field
// writes; the two lambda-hook calls (EB_8_BIT_MD=0 idx with EB_EIGHT_BIT,
// EB_10_BIT_MD=1 idx with EB_TEN_BIT); the segment_index==0 branch: the
// segmentation map reset only at tile group 0, and the ep-NA reset over the
// tile group's tile rectangle (tile_idx = c + r * tile_cols).
TEST_CASE("encdec resetEncDec threads the lambda hook and walks the tile group") {
    std::uint8_t segData[16];
    l18_picmgmt::SegmentationNeighborMap segMap;
    segMap.data = segData;
    segMap.mapSize = 16;
    std::memset(segData, 0, sizeof(segData));

    std::uint8_t naBytes[28];
    l18_picmgmt::NeighborArrayUnit naUnits[28];
    for (int i = 0; i < 28; ++i) {
        naBytes[i] = 0x11;
        naUnits[i].left_array = &naBytes[i];
        naUnits[i].left_array_size = 1;
        naUnits[i].top_array = nullptr;
        naUnits[i].top_left_array = nullptr;
        naUnits[i].top_array_size = 0;
        naUnits[i].top_left_array_size = 0;
        naUnits[i].unit_size = 1;
        naUnits[i].granularity_log2 = 2;
    }
    l18_picmgmt::NeighborArrayUnit* naPtrs[28];
    for (int i = 0; i < 28; ++i) {
        naPtrs[i] = &naUnits[i];
    }
    // A 2x1 tile strip: tile_idx in {0, 1}; NA kind k occupies the two-slot
    // slice [2k, 2k+1] -> 14 kinds fill all 28 slots.
    l18_picmgmt::EpNaCarrier ep;
    ep.ep_luma_recon_na = &naPtrs[0];
    ep.ep_cb_recon_na = &naPtrs[2];
    ep.ep_cr_recon_na = &naPtrs[4];
    ep.ep_luma_dc_sign_level_coeff_na = &naPtrs[6];
    ep.ep_cb_dc_sign_level_coeff_na = &naPtrs[8];
    ep.ep_cr_dc_sign_level_coeff_na = &naPtrs[10];
    ep.ep_luma_dc_sign_level_coeff_na_update = &naPtrs[12];
    ep.ep_cb_dc_sign_level_coeff_na_update = &naPtrs[14];
    ep.ep_cr_dc_sign_level_coeff_na_update = &naPtrs[16];
    ep.ep_partition_context_na = &naPtrs[18];
    ep.ep_txfm_context_na = &naPtrs[20];
    ep.ep_luma_recon_na_16bit = &naPtrs[22];
    ep.ep_cb_recon_na_16bit = &naPtrs[24];
    ep.ep_cr_recon_na_16bit = &naPtrs[26];
    ep.pic_bypass_encdec = false;
    ep.is16bitPipeline = false;

    bool is16 = true;
    std::uint32_t bitDepth = 0xEE;
    std::uint32_t fastLambda[2] = {0xAAAA, 0xAAAA};
    std::uint32_t fullLambda[2] = {0xBBBB, 0xBBBB};
    struct LambdaLog {
        int bitDepth;
        std::uint32_t baseQ;
        int calls;
    } lambdaLog = {0, 0, 0};
    l18_picmgmt::EncDecLambdaHook lambda;
    lambda.userData = &lambdaLog;
    lambda.assign = [](void* ud, std::uint32_t* fast, std::uint32_t* full, int bit_depth, std::uint32_t base_q_idx) {
        auto* log = static_cast<LambdaLog*>(ud);
        log->bitDepth = bit_depth;
        log->baseQ = base_q_idx;
        ++log->calls;
        *fast = 77;
        *full = 88;
    };

    l18_picmgmt::TileGroupInfo tgs[1];
    tgs[0].tile_group_tile_start_x = 0;
    tgs[0].tile_group_tile_start_y = 0;
    tgs[0].tile_group_tile_end_x = 2;
    tgs[0].tile_group_tile_end_y = 1; // a 2x1 tile strip

    l18_picmgmt::ResetEncDecCarrier c;
    c.ed_is16bit = &is16;
    c.ed_bit_depth = &bitDepth;
    c.ed_tile_group_index = 0;
    c.ed_pic_fast_lambda = fastLambda;
    c.ed_pic_full_lambda = fullLambda;
    c.lambda = lambda;
    c.scs_is16bitPipeline = false;
    c.scs_encoder_bit_depth = 8;
    c.base_q_idx = 123;
    c.tile_group_info = tgs;
    c.tile_cols = 2;
    c.segmentation_neighbor_map = &segMap;
    c.ep_na = &ep;

    // segment_index != 0: no resets, only the field writes + lambda pair.
    l18_picmgmt::resetEncDec(&c, 5);
    CHECK(is16 == false);
    CHECK(bitDepth == 8);
    CHECK(lambdaLog.calls == 2);
    CHECK(lambdaLog.bitDepth == 10);
    CHECK(lambdaLog.baseQ == 123);
    CHECK(fastLambda[0] == 77);
    CHECK(fastLambda[1] == 77);
    CHECK(fullLambda[1] == 88);
    // No segmentation reset (segment != 0).
    CHECK(segData[0] == 0);
    // No NA reset.
    CHECK(naBytes[2] == 0x11);

    // segment_index == 0 at tile group 0: the seg map + both tiles' NAs.
    l18_picmgmt::resetEncDec(&c, 0);
    CHECK(segData[0] == 0xFF);
    // The 2x1 strip covers tile_idx {0, 1}: every 8-bit kind's two slots
    // reset (kinds 0-10 = slots 0..21); the 16-bit trio (slots 22..27)
    // stays poisoned (is16bitPipeline = false).
    for (int i = 0; i < 22; ++i) {
        CHECK(naBytes[i] == 0xFF);
    }
    for (int i = 22; i < 28; ++i) {
        CHECK(naBytes[i] == 0x11);
    }
}

// 1:1 target: svt_aom_ssim_parms_8x8_c (enc_dec_process.c:607-619): the five
// 8x8-window sums (sum_s, sum_r, sum_sq_s, sum_sq_r, sum_sxr) accumulated
// into caller-owned counters over the strided uint8 planes.
TEST_CASE("encdec ssimParms8x8 accumulates the five window sums") {
    std::uint8_t s[64], r[64];
    for (int i = 0; i < 64; ++i) {
        s[i] = static_cast<std::uint8_t>(i * 3 + 1);
        r[i] = static_cast<std::uint8_t>(i * 2 + 7);
    }
    // Independent oracle: direct elementwise sums over the same fixture.
    std::uint32_t os = 0, orr = 0, oss = 0, osr = 0, osxr = 0;
    for (int i = 0; i < 64; ++i) {
        os += s[i];
        orr += r[i];
        oss += s[i] * s[i];
        osr += r[i] * r[i];
        osxr += s[i] * r[i];
    }

    std::uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
    l18_picmgmt::ssimParms8x8(s, 8, r, 8, &sum_s, &sum_r, &sum_sq_s, &sum_sq_r, &sum_sxr);
    CHECK(sum_s == os);
    CHECK(sum_r == orr);
    CHECK(sum_sq_s == oss);
    CHECK(sum_sq_r == osr);
    CHECK(sum_sxr == osxr);

    // The stride path: two side-by-side 8x8 windows sharing a row stride of
    // 16 -> only the first half of each row participates.
    std::uint8_t s2[128], r2[128];
    for (int i = 0; i < 128; ++i) {
        s2[i] = static_cast<std::uint8_t>(i);
        r2[i] = static_cast<std::uint8_t>(255 - i);
    }
    std::uint32_t os2 = 0, or2 = 0, oss2 = 0, osr2 = 0, osxr2 = 0;
    for (int row = 0; row < 8; ++row) {
        for (int col = 0; col < 8; ++col) {
            const std::uint8_t sv = s2[row * 16 + col];
            const std::uint8_t rv = r2[row * 16 + col];
            os2 += sv;
            or2 += rv;
            oss2 += sv * sv;
            osr2 += rv * rv;
            osxr2 += sv * rv;
        }
    }
    std::uint32_t s2_s = 0, s2_r = 0, s2_ss = 0, s2_sr = 0, s2_sxr = 0;
    l18_picmgmt::ssimParms8x8(s2, 16, r2, 16, &s2_s, &s2_r, &s2_ss, &s2_sr, &s2_sxr);
    CHECK(s2_s == os2);
    CHECK(s2_r == or2);
    CHECK(s2_ss == oss2);
    CHECK(s2_sr == osr2);
    CHECK(s2_sxr == osxr2);

    // Pre-seeded counters accumulate on top (the reference passes nonzero
    // sums across windows in svt_aom_ssim_calculations' reuse? no - fresh
    // per window; the accumulate-on-top behavior is still the code's).
    std::uint32_t pre_s = 100;
    l18_picmgmt::ssimParms8x8(s, 8, r, 8, &pre_s, &sum_r, &sum_sq_s, &sum_sq_r, &sum_sxr);
    CHECK(pre_s == 100 + os);
}

// 1:1 target: svt_aom_highbd_ssim_parms_8x8_c (enc_dec_process.c:621-:636).
// The hbd SOURCE plane is split across two 8-bit planes: the MSBs in s and
// the packed 2-bit LSBs in sinc; ss = (s[j] << 2) + ((sinc[j] >> 6) & 3)
// reconstructs the 10-bit sample. The REFERENCE plane r is uint16 (in the
// uint8-typed signature per the l17 sseHighbd aliasing deviation).
TEST_CASE("encdec ssimParms8x8Highbd reconstructs the split 10-bit source") {
    std::uint8_t s_ms[64], s_ls[64];
    std::uint16_t r10[64];
    std::uint32_t os = 0, orr = 0, oss = 0, osr = 0, osxr = 0;
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t v10 = static_cast<std::uint32_t>(i * 13 + 5) & 0x3FF;
        s_ms[i] = static_cast<std::uint8_t>(v10 >> 2);
        s_ls[i] = static_cast<std::uint8_t>((v10 & 3) << 6); // LSBs in bits 7-6
        r10[i] = static_cast<std::uint16_t>((i * 7 + 3) & 0x3FF);
        const std::uint32_t ss = (s_ms[i] << 2) + ((s_ls[i] >> 6) & 3);
        os += ss;
        orr += r10[i];
        oss += ss * ss;
        osr += r10[i] * r10[i];
        osxr += ss * r10[i];
    }
    std::uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
    l18_picmgmt::ssimParms8x8Highbd(s_ms, 8, s_ls, 8, r10, 8, &sum_s, &sum_r, &sum_sq_s, &sum_sq_r, &sum_sxr);
    CHECK(sum_s == os);
    CHECK(sum_r == orr);
    CHECK(sum_sq_s == oss);
    CHECK(sum_sq_r == osr);
    CHECK(sum_sxr == osxr);
}

// 1:1 target: svt_aom_similarity (enc_dec_process.c:645-671). The cc
// constants (638-643) are the bd ladder: cc1/cc2 at 8, cc1_10/cc2_10 at 10,
// cc1_12/cc2_12 at 12, scaled by count*count >> 12; then
//   n = (2*s*r + c1) * (2*count*sxr - 2*s*r + c2)
//   d = (s^2 + r^2 + c1) * (count*ss - s^2 + count*sr - r^2 + c2)
// Hand-derived fact: two identical flat planes at bd 8 give SSIM 1.0
// exactly (numerator == denominator).
TEST_CASE("encdec similarity is 1.0 for identical flat windows and matches the cc ladder") {
    // Flat 255 vs flat 255, count 64: sums s = r = 64*255, sq = 64*255^2,
    // sxr = 64*255^2.
    const std::uint32_t s = 64u * 255u, r = 64u * 255u;
    const std::uint32_t ss = 64u * 255u * 255u, rr = 64u * 255u * 255u;
    const std::uint32_t sxr = 64u * 255u * 255u;
    const double v8 = l18_picmgmt::similarity(s, r, ss, rr, sxr, 64, 8);
    CHECK(v8 == 1.0);

    // Hand-derived for a nontrivial window (bd 8, count 64):
    // s = 128, r = 64, sq_s = 512, sq_r = 128, sxr = 256.
    const std::uint32_t hs = 128, hr = 64, hss = 512, hrr = 128, hsxr = 256;
    // c1 = (26634 * 64 * 64) >> 12 = 26634
    // c2 = (239708 * 64 * 64) >> 12 = 239708
    // n = (2*128*64 + 26634) * (2*64*256 - 2*128*64 + 239708)
    //   = (16384 + 26634) * (32768 - 16384 + 239708) = 43018 * 256092
    // d = (128^2 + 64^2 + 26634) * (64*512 - 128^2 + 64*128 - 64^2 + 239708)
    //   = (16384 + 4096 + 26634) * (20480 + 239708) = 47114 * 260188
    const double expect = (43018.0 * 256092.0) / (47114.0 * 260188.0);
    const double v = l18_picmgmt::similarity(hs, hr, hss, hrr, hsxr, 64, 8);
    CHECK(v == expect);

    // The bd 10 and bd 12 constants are distinct: a flat window scores 1.0
    // at every bd, but the intermediate differs - pin bd 10 with a hand
    // value too:
    // c1_10 = (428658 * 64^2) >> 12 = 428658, c2_10 = 3857925.
    const double v10 = l18_picmgmt::similarity(hs, hr, hss, hrr, hsxr, 64, 10);
    const double expect10 = (2.0 * hs * hr + 428658.0) *
        (2.0 * 64 * hsxr - 2.0 * hs * hr + 3857925.0);
    const double den10 = (1.0 * hs * hs + 1.0 * hr * hr + 428658.0) *
        (1.0 * 64 * hss - 1.0 * hs * hs + 1.0 * 64 * hrr - 1.0 * hr * hr + 3857925.0);
    CHECK(v10 == expect10 / den10);
}

// 1:1 target: aom_ssim2 (enc_dec_process.c:692-:717): the 8x8 moving window
// with start locations on the 4x4 grid; regions too small (<= 8 in either
// dimension) return NaN; the windows average.
//
// Independent oracle: the per-window SSIM recomputed from the fixture with
// the landed ssimParms8x8 + similarity (both independently pinned above) and
// the same 4x4-grid walk written in the test.
TEST_CASE("encdec aomSsim2 walks the 4x4 window grid and averages") {
    // 16x16 planes -> 3x3 = 9 windows (starts 0,4,8).
    const int W = 16, H = 16;
    std::uint8_t img1[16 * 16], img2[16 * 16];
    for (int i = 0; i < W * H; ++i) {
        img1[i] = static_cast<std::uint8_t>((i * 11 + 3) & 0xFF);
        img2[i] = static_cast<std::uint8_t>((i * 5 + 30) & 0xFF);
    }
    double total = 0;
    int samples = 0;
    for (int i = 0; i <= H - 8; i += 4) {
        for (int j = 0; j <= W - 8; j += 4) {
            std::uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    const std::uint8_t sv = img1[(i + y) * W + (j + x)];
                    const std::uint8_t rv = img2[(i + y) * W + (j + x)];
                    sum_s += sv;
                    sum_r += rv;
                    sum_sq_s += sv * sv;
                    sum_sq_r += rv * rv;
                    sum_sxr += sv * rv;
                }
            }
            total += l18_picmgmt::similarity(sum_s, sum_r, sum_sq_s, sum_sq_r, sum_sxr, 64, 8);
            ++samples;
        }
    }
    const double expect = total / samples;

    const double v = l18_picmgmt::aomSsim2(img1, W, img2, W, W, H);
    CHECK(v == expect);

    // Too-small regions return NaN.
    std::uint8_t small[9 * 9];
    std::memset(small, 7, sizeof(small));
    const double nan8 = l18_picmgmt::aomSsim2(small, 9, small, 9, 9, 8);
    CHECK(nan8 != nan8); // NaN
    const double nan8b = l18_picmgmt::aomSsim2(small, 9, small, 9, 8, 9);
    CHECK(nan8b != nan8b);

    // The guard is inclusive at 8: an exact 8x8 region is "too small".
    std::uint8_t f8[64];
    std::memset(f8, 200, sizeof(f8));
    CHECK(l18_picmgmt::aomSsim2(f8, 8, f8, 8, 8, 8) != l18_picmgmt::aomSsim2(f8, 8, f8, 8, 8, 8)); // NaN
    // The smallest allowed region is 9x9: one window, flat planes -> 1.0.
    std::uint8_t f9[81];
    std::memset(f9, 200, sizeof(f9));
    CHECK(l18_picmgmt::aomSsim2(f9, 9, f9, 9, 9, 9) == 1.0);
}

// 1:1 target: aom_highbd_ssim2 (enc_dec_process.c:719-:744): the hbd twin -
// the split source (MSB plane + packed-LSB plane) vs the uint16 reference;
// the per-window sums shift by bd before similarity.
TEST_CASE("encdec aomHighbdSsim2 walks the hbd window grid") {
    const int W = 16, H = 16;
    std::uint8_t img1_ms[16 * 16], img1_ls[16 * 16];
    std::uint16_t img2[16 * 16];
    for (int i = 0; i < W * H; ++i) {
        const std::uint32_t v10 = (i * 37 + 11) & 0x3FF;
        img1_ms[i] = static_cast<std::uint8_t>(v10 >> 2);
        img1_ls[i] = static_cast<std::uint8_t>((v10 & 3) << 6);
        img2[i] = static_cast<std::uint16_t>((i * 53 + 400) & 0x3FF);
    }
    double total = 0;
    int samples = 0;
    for (int i = 0; i <= H - 8; i += 4) {
        for (int j = 0; j <= W - 8; j += 4) {
            std::uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    const std::uint32_t ss = (img1_ms[(i + y) * W + (j + x)] << 2) +
                        ((img1_ls[(i + y) * W + (j + x)] >> 6) & 3);
                    const std::uint32_t rv = img2[(i + y) * W + (j + x)];
                    sum_s += ss;
                    sum_r += rv;
                    sum_sq_s += ss * ss;
                    sum_sq_r += rv * rv;
                    sum_sxr += ss * rv;
                }
            }
            // highbd_ssim_8x8 shifts the sums by shift (0 here) before
            // similarity(bd = 10).
            total += l18_picmgmt::similarity(sum_s, sum_r, sum_sq_s, sum_sq_r, sum_sxr, 64, 10);
            ++samples;
        }
    }
    const double expect = total / samples;

    const double v = l18_picmgmt::aomHighbdSsim2(img1_ms, W, img1_ls, W, img2, W, W, H, 10, 0);
    CHECK(v == expect);

    // shift = 2: the sums shift right by 2 (and sq by 4) before similarity.
    total = 0;
    samples = 0;
    for (int i = 0; i <= H - 8; i += 4) {
        for (int j = 0; j <= W - 8; j += 4) {
            std::uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    const std::uint32_t ss = (img1_ms[(i + y) * W + (j + x)] << 2) +
                        ((img1_ls[(i + y) * W + (j + x)] >> 6) & 3);
                    const std::uint32_t rv = img2[(i + y) * W + (j + x)];
                    sum_s += ss;
                    sum_r += rv;
                    sum_sq_s += ss * ss;
                    sum_sq_r += rv * rv;
                    sum_sxr += ss * rv;
                }
            }
            total += l18_picmgmt::similarity(sum_s >> 2, sum_r >> 2, sum_sq_s >> 4, sum_sq_r >> 4, sum_sxr >> 4, 64, 10);
            ++samples;
        }
    }
    const double vShift = l18_picmgmt::aomHighbdSsim2(img1_ms, W, img1_ls, W, img2, W, W, H, 10, 2);
    CHECK(vShift == total / samples);

    // Too-small region: NaN.
    std::uint8_t ms9[9 * 9], ls9[9 * 9];
    std::memset(ms9, 1, sizeof(ms9));
    std::memset(ls9, 0, sizeof(ls9));
    std::uint16_t r9[9 * 9];
    std::memset(r9, 0, sizeof(r9));
    const double n = l18_picmgmt::aomHighbdSsim2(ms9, 9, ls9, 9, r9, 9, 8, 9, 10, 0);
    CHECK(n != n);
}

// 1:1 target: get_sse_10bit (enc_dec_process.c:909-:924): the SSE between a
// packed 10-bit source split across two 8-bit planes ((hi << 2) | (lo >> 6))
// and a uint16 reference plane, over width x height with strides.
TEST_CASE("encdec getSse10bit accumulates the split-plane SSE") {
    const int W = 13, H = 7;
    std::uint8_t hi[W * H], lo[W * H];
    std::uint16_t b[W * H];
    std::int64_t expect = 0;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int idx = y * W + x;
            const std::uint32_t v10 = (idx * 97 + 12) & 0x3FF;
            hi[idx] = static_cast<std::uint8_t>(v10 >> 2);
            lo[idx] = static_cast<std::uint8_t>((v10 & 3) << 6);
            b[idx] = static_cast<std::uint16_t>((idx * 31) & 0x3FF);
            const std::int32_t recon = (hi[idx] << 2) | (lo[idx] >> 6);
            const std::int32_t diff = recon - b[idx];
            expect += static_cast<std::int64_t>(diff) * diff;
        }
    }
    CHECK(l18_picmgmt::getSse10bit(hi, W, lo, W, b, W, W, H) == expect);

    // The stride path: a wider row, only the first W columns sampled.
    std::uint8_t hi2[20 * 7], lo2[20 * 7];
    std::uint16_t b2[20 * 7];
    for (int i = 0; i < 20 * 7; ++i) {
        hi2[i] = static_cast<std::uint8_t>(i);
        lo2[i] = static_cast<std::uint8_t>(0);
        b2[i] = static_cast<std::uint16_t>(1000 + i);
    }
    std::int64_t expect2 = 0;
    for (int y = 0; y < 7; ++y) {
        for (int x = 0; x < 10; ++x) {
            const int idx = y * 20 + x;
            const std::int32_t recon = (hi2[idx] << 2) | (lo2[idx] >> 6);
            const std::int32_t diff = recon - b2[idx];
            expect2 += static_cast<std::int64_t>(diff) * diff;
        }
    }
    CHECK(l18_picmgmt::getSse10bit(hi2, 20, lo2, 20, b2, 20, 10, 7) == expect2);
}

// 1:1 target: set_blocks_to_test (enc_dec_process.c:1394-:1438). The shape
// ladder: the early exit when the block has no valid partitions; the
// max_part ladder (PART_N / PART_V / PART_S - 1); the inj_hv_incomp filter;
// the PART_H4/PART_V4 128 exclusion; the HVA/HB/VA/VB and H4/V4 NSQ gates.
TEST_CASE("encdec setBlocksToTest enumerates the shape ladder") {
    // A complete 64x64 block at the picture's interior: every shape up to
    // the nsq cap.
    l18_picmgmt::MdScanCarrier mds;
    mds.bsize = l18_picmgmt::BLOCK_64X64;
    l18_picmgmt::MdScanPcsCarrier pcs;
    pcs.mi_rows = 32;
    pcs.mi_cols = 32;
    l18_picmgmt::MdScanCtxCarrier ctx;
    ctx.pd_pass = l18_picmgmt::PD_PASS_1;
    ctx.pd1_level = l18_picmgmt::REGULAR_PD1;
    ctx.nsq_geom_ctrls.enabled = 1;
    ctx.nsq_geom_ctrls.min_nsq_block_size = 8;
    ctx.nsq_geom_ctrls.allow_HVA_HVB = 1;
    ctx.nsq_geom_ctrls.allow_HV4 = 1;
    ctx.md_disallow_nsq_search = false;

    l18_picmgmt::Part shapes[9];
    std::uint8_t tot = 0xEE;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    // sq_size 64 > min_nsq 8, not 4/8, inj_hv_incomp false,
    // md_disallow_nsq_search false -> max_part = PART_S - 1 = PART_VB.
    CHECK(tot == 9);
    for (int i = 0; i < 9; ++i) {
        CHECK(shapes[i] == static_cast<l18_picmgmt::Part>(i));
    }

    // HVA/HVB disallowed -> 7 shapes (H4, V4, HA, HB, VA, VB dropped = PART_N
    // through PART_V plus... enumerate: N,H,V,H4,V4 allowed; HA/HB/VA/VB
    // skipped).
    ctx.nsq_geom_ctrls.allow_HVA_HVB = 0;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    CHECK(tot == 5);
    CHECK(shapes[0] == l18_picmgmt::PART_N);
    CHECK(shapes[1] == l18_picmgmt::PART_H);
    CHECK(shapes[2] == l18_picmgmt::PART_V);
    CHECK(shapes[3] == l18_picmgmt::PART_H4);
    CHECK(shapes[4] == l18_picmgmt::PART_V4);

    // HV4 disallowed too -> 3 shapes (N, H, V).
    ctx.nsq_geom_ctrls.allow_HV4 = 0;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    CHECK(tot == 3);

    // Restore; a 128x128 block never allows H4/V4.
    ctx.nsq_geom_ctrls.allow_HVA_HVB = 1;
    ctx.nsq_geom_ctrls.allow_HV4 = 1;
    mds.bsize = l18_picmgmt::BLOCK_128X128;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    CHECK(tot == 7); // N,H,V,HA,HB,VA,VB (H4/V4 skipped by the 128 gate)

    // An incomplete block at the right edge (has_cols false, has_rows true,
    // nsq enabled, sq_size 64 > min_nsq): only the V4/VB... the inj filter
    // keeps ONLY part == PART_V (has_rows && part != PART_V -> skip).
    mds.bsize = l18_picmgmt::BLOCK_64X64;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 31, shapes, &tot);
    CHECK(tot == 1);
    CHECK(shapes[0] == l18_picmgmt::PART_V);

    // Both edges short: tot_shapes 0.
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 31, 31, shapes, &tot);
    CHECK(tot == 0);

    // One edge short with NSQ disabled (or sq_size <= max(min_nsq, nsq_min)):
    // tot_shapes 0.
    ctx.nsq_geom_ctrls.enabled = 0;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 31, shapes, &tot);
    CHECK(tot == 0);
    ctx.nsq_geom_ctrls.enabled = 1;

    // 8x8 at one edge short with NSQ disabled and nsq_min 8: sq_size 8 <=
    // MAX(min_nsq 4, nsq_min 8) -> the early exit fires, tot 0.
    ctx.nsq_geom_ctrls.enabled = 0;
    mds.bsize = l18_picmgmt::BLOCK_8X8;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 31, shapes, &tot);
    CHECK(tot == 0);
    ctx.nsq_geom_ctrls.enabled = 1;

    // Same shape with nsq_min 4: 8 > 4 -> PART_V only (sq_size == 8).
    ctx.nsq_geom_ctrls.min_nsq_block_size = 4;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 31, shapes, &tot);
    CHECK(tot == 1);
    CHECK(shapes[0] == l18_picmgmt::PART_V);
    ctx.nsq_geom_ctrls.min_nsq_block_size = 8;

    // 4x4 blocks: the sq_size == 4 term caps max_part at PART_N -> tot 1.
    mds.bsize = l18_picmgmt::BLOCK_4X4;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    CHECK(tot == 1);
    CHECK(shapes[0] == l18_picmgmt::PART_N);

    // PD1 (not REGULAR) lifts min_nsq to 8: the min_nsq bump only moves the
    // early-exit bound; a complete 4x4 still caps at PART_N.
    ctx.pd1_level = 2; // a light-PD1 level
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 4, shapes, &tot);
    CHECK(tot == 1);
    CHECK(shapes[0] == l18_picmgmt::PART_N);

    // An incomplete block with md_disallow_nsq_search: the disallow term is
    // gated on !inj_hv_incomp, so the disallow does NOT cap at PART_N here;
    // inj_hv_incomp caps at PART_V.
    mds.bsize = l18_picmgmt::BLOCK_64X64;
    ctx.md_disallow_nsq_search = true;
    l18_picmgmt::setBlocksToTest(&pcs, &ctx, &mds, 4, 31, shapes, &tot);
    CHECK(tot == 1);
    CHECK(shapes[0] == l18_picmgmt::PART_V);
    ctx.md_disallow_nsq_search = false;
}

// 1:1 target: init_md_scan (enc_dec_process.c:1441-:1480): the
// out-of-picture early exit; the sq-size filter (test_depth); the
// !use_predetermined_depths split_flag rule; the recursion over the four
// split children at (mi_row + y_idx, mi_col + x_idx).
namespace {
// The mds tree is pre-built in the reference (setup_mds); the test mirrors
// that for a 64x64 -> 32x32 -> 16x16 -> 8x8 -> 4x4 chain (341 nodes).
std::vector<l18_picmgmt::MdScanCarrier> g_nodes;
l18_picmgmt::BlockSize sizeAtDepth(int depth) {
    static const l18_picmgmt::BlockSize sizes[5] = {l18_picmgmt::BLOCK_64X64, l18_picmgmt::BLOCK_32X32,
                                                   l18_picmgmt::BLOCK_16X16, l18_picmgmt::BLOCK_8X8,
                                                   l18_picmgmt::BLOCK_4X4};
    return sizes[depth];
}
void makeTree(l18_picmgmt::MdScanCarrier* node, int depth) {
    node->bsize = sizeAtDepth(depth);
    node->split_flag = false;
    node->tot_shapes = 0xEE;
    node->index = depth;
    for (int i = 0; i < 4; ++i) {
        if (depth < 4) {
            g_nodes.emplace_back();
            node->split[i] = &g_nodes.back();
            makeTree(node->split[i], depth + 1);
        } else {
            node->split[i] = nullptr;
        }
    }
}
} // namespace

TEST_CASE("encdec initMdScan filters by sq size and recurses the split tree") {
    l18_picmgmt::MdScanCarrier root;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root, 0);

    l18_picmgmt::MdScanPcsCarrier pcs;
    pcs.mi_rows = 16; // 64 SB px = 16 mi
    pcs.mi_cols = 16;
    pcs.slice_type = l18_picmgmt::I_SLICE;
    pcs.mimic_only_tx_4x4 = false;

    l18_picmgmt::MdScanCtxCarrier ctx;
    ctx.pd_pass = l18_picmgmt::PD_PASS_1;
    ctx.pd1_level = l18_picmgmt::REGULAR_PD1;
    ctx.nsq_geom_ctrls = {1, 4, 1, 1};
    ctx.md_disallow_nsq_search = false;

    // min 8 max 64 (px): the 64x64 root is within range and splits; every
    // level down to 8x8 tests shapes.
    l18_picmgmt::initMdScan(&pcs, &ctx, &root, 0, 0, 8, 64, false);
    CHECK(root.split_flag == true);
    CHECK(root.tot_shapes == 9);
    // The 32x32 children: complete blocks, tot 9, split (32 > 8).
    CHECK(root.split[0]->tot_shapes == 9);
    CHECK(root.split[0]->split_flag == true);
    // The 16x16 grandchildren: split (16 > 8).
    CHECK(root.split[0]->split[0]->split_flag == true);
    // The 8x8 leaves: no split (8 > 8 false); shapes = [N, H, V] (sq 8).
    l18_picmgmt::MdScanCarrier* leaf = root.split[0]->split[0]->split[0];
    CHECK(leaf->split_flag == false);
    CHECK(leaf->tot_shapes == 3);
    CHECK(leaf->shapes[0] == l18_picmgmt::PART_N);
    CHECK(leaf->shapes[1] == l18_picmgmt::PART_H);
    CHECK(leaf->shapes[2] == l18_picmgmt::PART_V);

    // Out of picture: tot_shapes 0, no split.
    l18_picmgmt::initMdScan(&pcs, &ctx, &root, 16, 0, 8, 64, false);
    CHECK(root.tot_shapes == 0);
    CHECK(root.split_flag == false);

    // Below the min size: test_depth 0 -> tot_shapes 0; split_flag = (sq >
    // min) for the !predetermined path.
    l18_picmgmt::MdScanCarrier leafOne;
    leafOne.bsize = l18_picmgmt::BLOCK_8X8;
    leafOne.split_flag = false;
    leafOne.tot_shapes = 0xEE;
    l18_picmgmt::initMdScan(&pcs, &ctx, &leafOne, 0, 0, 16, 64, false);
    CHECK(leafOne.tot_shapes == 0);
    CHECK(leafOne.split_flag == false); // 8 > 16 false

    // use_predetermined_depths = true: split_flag untouched; the shapes
    // recomputed (test_depth = mds->tot_shapes, nonzero here). The split
    // recursion still runs (the tree is pre-built in the reference), so the
    // fixture carries four 16x16 children with no deeper splits.
    l18_picmgmt::MdScanCarrier leaf2;
    l18_picmgmt::MdScanCarrier leaf2Kids[4];
    leaf2.bsize = l18_picmgmt::BLOCK_32X32;
    leaf2.split_flag = true;
    leaf2.tot_shapes = 5;
    for (int i = 0; i < 4; ++i) {
        leaf2Kids[i].bsize = l18_picmgmt::BLOCK_16X16;
        leaf2Kids[i].split_flag = false;
        leaf2Kids[i].tot_shapes = 0xEE;
        leaf2.split[i] = &leaf2Kids[i];
    }
    l18_picmgmt::initMdScan(&pcs, &ctx, &leaf2, 0, 0, 8, 64, true);
    CHECK(leaf2.tot_shapes == 9); // set_blocks_to_test recomputed
    CHECK(leaf2.split_flag == true); // untouched by the predetermined path
    CHECK(leaf2Kids[0].tot_shapes == 9);

    // use_predetermined_depths = true with tot_shapes pre-zeroed:
    // test_depth 0 -> tot_shapes 0 (the children still walk).
    l18_picmgmt::MdScanCarrier leaf3;
    l18_picmgmt::MdScanCarrier leaf3Kids[4];
    leaf3.bsize = l18_picmgmt::BLOCK_32X32;
    leaf3.split_flag = true;
    leaf3.tot_shapes = 0;
    for (int i = 0; i < 4; ++i) {
        leaf3Kids[i].bsize = l18_picmgmt::BLOCK_16X16;
        leaf3Kids[i].split_flag = false;
        leaf3Kids[i].tot_shapes = 0xEE;
        leaf3.split[i] = &leaf3Kids[i];
    }
    l18_picmgmt::initMdScan(&pcs, &ctx, &leaf3, 0, 0, 8, 64, true);
    CHECK(leaf3.tot_shapes == 0);
    CHECK(leaf3.split_flag == true);
    CHECK(leaf3Kids[0].tot_shapes == 9);
}

// 1:1 target: set_blocks_to_be_tested (enc_dec_process.c:1482-:1511): the
// min/max sq-size derivation ladder + the safety clamp + the
// init_md_scan call at (sb_origin_y >> 2, sb_origin_x >> 2) with the
// tested_blk memset through the ctx carrier.
TEST_CASE("encdec setBlocksToBeTested derives the depth bounds") {
    l18_picmgmt::MdScanCarrier root;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root, 0);

    l18_picmgmt::MdScanPcsCarrier pcs;
    pcs.mi_rows = 16;
    pcs.mi_cols = 16;
    pcs.slice_type = l18_picmgmt::I_SLICE;
    pcs.mimic_only_tx_4x4 = false;

    l18_picmgmt::MdScanCtxCarrier ctx;
    ctx.pd_pass = l18_picmgmt::PD_PASS_1;
    ctx.pd1_level = l18_picmgmt::REGULAR_PD1;
    ctx.nsq_geom_ctrls = {1, 4, 1, 1};
    ctx.md_disallow_nsq_search = false;
    ctx.max_block_size = 64;
    ctx.max_tx_size = 64;
    ctx.depth_removal_ctrls = {0, 0, 0, 0};
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    ctx.disallow_4x4 = false;
    ctx.disallow_8x8 = false;

    bool tested[64];
    ctx.testedBlk = tested;
    ctx.blocks_to_alloc = 64;

    // max_tx_size 64 (not 32), I_SLICE: the 64 cap is a no-op; min 4.
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root, false);
    CHECK(root.tot_shapes == 9);
    CHECK(root.split_flag == true);
    // tested_blk zeroed by the memset (poison first).
    // (the memset happened before the walk; the poison was overwritten)

    // mimic_only_tx_4x4 caps max at 8: the root 64x64 is above max -> its
    // test_depth 0 -> tot 0; the children down to 8x8 still walk (they are
    // inside the recursion).
    pcs.mimic_only_tx_4x4 = true;
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root, false);
    CHECK(root.tot_shapes == 0);
    CHECK(root.split_flag == true);
    pcs.mimic_only_tx_4x4 = false;

    // max_tx_size 32 caps max at 32.
    l18_picmgmt::MdScanCtxCarrier ctx32 = ctx;
    ctx32.max_tx_size = 32;
    l18_picmgmt::MdScanCarrier root2;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root2, 0);
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx32, &root2, false);
    CHECK(root2.tot_shapes == 0); // 64 > 32 -> filtered
    CHECK(root2.split[0]->tot_shapes == 9);

    // disallow_below_64x64 lifts min to 64: the 64x64 root no longer splits
    // (64 > 64 false) so its children are never visited (0xEE).
    l18_picmgmt::MdScanCarrier root3;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root3, 0);
    ctx.depth_removal_ctrls = {1, 1, 0, 0};
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root3, false);
    CHECK(root3.tot_shapes == 9); // 64 >= 64: tested
    CHECK(root3.split[0]->tot_shapes == 0xEE); // never visited
    ctx.depth_removal_ctrls = {0, 0, 0, 0};

    // disallow_4x4 lifts min to 8.
    l18_picmgmt::MdScanCarrier root4;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root4, 0);
    ctx.disallow_4x4 = true;
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root4, false);
    CHECK(root4.split[0]->split[0]->tot_shapes == 9); // 16 >= 8
    // the 8x8 leaves: 8 >= 8 -> tested, shapes [N,H,V].
    CHECK(root4.split[0]->split[0]->split[0]->tot_shapes == 3);
    ctx.disallow_4x4 = false;

    // disallow_below_32x32 lifts min to 32: the 32x32 children stop the
    // walk (32 > 32 false).
    l18_picmgmt::MdScanCarrier root6;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root6, 0);
    ctx.depth_removal_ctrls = {1, 0, 1, 0};
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root6, false);
    CHECK(root6.tot_shapes == 9);
    CHECK(root6.split[0]->tot_shapes == 9);
    CHECK(root6.split[0]->split[0]->tot_shapes == 0xEE); // 16 < 32, unvisited
    ctx.depth_removal_ctrls = {0, 0, 0, 0};

    // disallow_8x8 lifts min to 16 (the disallow_8x8 term of the ladder).
    l18_picmgmt::MdScanCarrier root7;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root7, 0);
    ctx.disallow_8x8 = true;
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root7, false);
    CHECK(root7.split[0]->split[0]->tot_shapes == 9);  // 16 >= 16
    CHECK(root7.split[0]->split[0]->split_flag == false); // 16 > 16 false
    ctx.disallow_8x8 = false;

    // The origin offset: sb_origin (64, 64) -> mi (16, 16) = out of picture.
    l18_picmgmt::MdScanCarrier root5;
    g_nodes.clear();
    g_nodes.reserve(340);
    makeTree(&root5, 0);
    ctx.sb_origin_x = 64;
    ctx.sb_origin_y = 64;
    l18_picmgmt::setBlocksToBeTested(nullptr, &pcs, &ctx, &root5, false);
    CHECK(root5.tot_shapes == 0);
}

// 1:1 target: set_child_to_be_tested (enc_dec_process.c:1513-:1534): the
// 4x4/disallow guards, the split_flag/is_child/tot_shapes writes, the
// e_depth recursion.
TEST_CASE("encdec setChildToBeTested marks the split children") {
    // The reference's mds tree is built to 4x4; mirror a 16x16 -> 8x8 ->
    // 4x4 subtree (21 nodes) so the e_depth-2 recursion lands on real
    // children.
    l18_picmgmt::MdScanCarrier node;
    std::vector<l18_picmgmt::MdScanCarrier> nodes(20);
    node.bsize = l18_picmgmt::BLOCK_16X16;
    node.split_flag = false;
    int next = 0;
    for (int i = 0; i < 4; ++i) {
        l18_picmgmt::MdScanCarrier* kid = &nodes[next++];
        kid->bsize = l18_picmgmt::BLOCK_8X8;
        kid->split_flag = true; // the function must clear this
        kid->is_child = false;
        kid->tot_shapes = 0xEE;
        for (int k = 0; k < 4; ++k) {
            l18_picmgmt::MdScanCarrier* leaf = &nodes[next++];
            leaf->bsize = l18_picmgmt::BLOCK_4X4;
            leaf->split_flag = true;
            leaf->is_child = false;
            leaf->tot_shapes = 0xEE;
            leaf->split[0] = leaf->split[1] = leaf->split[2] = leaf->split[3] = nullptr;
            kid->split[k] = leaf;
        }
        node.split[i] = kid;
    }
    l18_picmgmt::MdScanPcsCarrier pcs;
    pcs.mi_rows = 16;
    pcs.mi_cols = 16;
    l18_picmgmt::MdScanCtxCarrier ctx;
    ctx.disallow_4x4 = false;
    ctx.disallow_8x8 = false;

    l18_picmgmt::setChildToBeTested(&pcs, &ctx, &node, 2, 0, 0);
    for (int i = 0; i < 4; ++i) {
        l18_picmgmt::MdScanCarrier* kid = node.split[i];
        // Every VISITED level sets split_flag = true (the 8x8's own frame
        // ran); the 4x4 leaves were flagged by the 8x8's loop.
        CHECK(kid->split_flag == true);
        CHECK(kid->is_child == true);
        CHECK(kid->tot_shapes == 1);
        // The e_depth-2 recursion marked the 4x4 leaves too.
        CHECK(kid->split[0]->is_child == true);
        CHECK(kid->split[0]->split_flag == false);
        CHECK(kid->split[0]->tot_shapes == 1);
        CHECK(kid->split[3]->is_child == true);
    }

    // The 4x4 guard: children of 4x4 have no children.
    l18_picmgmt::MdScanCarrier node4;
    l18_picmgmt::MdScanCarrier kids4[4];
    node4.bsize = l18_picmgmt::BLOCK_4X4;
    for (int i = 0; i < 4; ++i) {
        kids4[i].split_flag = true;
        kids4[i].is_child = false;
        kids4[i].tot_shapes = 0xEE;
        node4.split[i] = &kids4[i];
    }
    l18_picmgmt::setChildToBeTested(&pcs, &ctx, &node4, 3, 0, 0);
    CHECK(kids4[0].split_flag == true); // untouched: the guard returned early
    CHECK(kids4[0].is_child == false);
    CHECK(kids4[0].tot_shapes == 0xEE);

    // The disallow_4x4 guard at 8x8.
    l18_picmgmt::MdScanCarrier node8;
    l18_picmgmt::MdScanCarrier kids8[4];
    node8.bsize = l18_picmgmt::BLOCK_8X8;
    for (int i = 0; i < 4; ++i) {
        kids8[i].split_flag = true;
        kids8[i].tot_shapes = 0xEE;
        node8.split[i] = &kids8[i];
    }
    ctx.disallow_4x4 = true;
    l18_picmgmt::setChildToBeTested(&pcs, &ctx, &node8, 3, 0, 0);
    CHECK(kids8[0].split_flag == true);
    ctx.disallow_4x4 = false;

    // e_depth 1 stops the recursion (the children keep their flags but the
    // recursion into grandchildren does not happen; observable via a
    // tracking counter in the grandchild's is_child).
    l18_picmgmt::MdScanCarrier nodeT;
    l18_picmgmt::MdScanCarrier kidsT[4];
    l18_picmgmt::MdScanCarrier grand[4];
    nodeT.bsize = l18_picmgmt::BLOCK_16X16;
    for (int i = 0; i < 4; ++i) {
        kidsT[i].bsize = l18_picmgmt::BLOCK_8X8;
        kidsT[i].split_flag = false;
        kidsT[i].is_child = false;
        kidsT[i].tot_shapes = 0xEE;
        grand[i].is_child = false;
        kidsT[i].split[0] = &grand[i];
        kidsT[i].split[1] = nullptr;
        kidsT[i].split[2] = nullptr;
        kidsT[i].split[3] = nullptr;
        nodeT.split[i] = &kidsT[i];
    }
    l18_picmgmt::setChildToBeTested(&pcs, &ctx, &nodeT, 1, 0, 0);
    CHECK(kidsT[0].is_child == true);
    CHECK(grand[0].is_child == false); // e_depth 1: no recursion
}

// 1:1 target: svt_aom_partition_rate_cost (rd_cost.c:1822-:1866). The
// table-indexed split rate: the context index ((left*2 + above) + bsl*4)
// over the square table; the vert/horz alike branches outside the picture;
// 0 below 8x8 and when both edges are out.
TEST_CASE("encdec partitionRateCost reads the partition tables") {
    l18_picmgmt::PartRateEstCtx est;
    for (int c = 0; c < l18_picmgmt::PARTITION_CONTEXTS; ++c) {
        for (int p = 0; p < l18_picmgmt::EXT_PARTITION_TYPES; ++p) {
            est.partition_fac_bits[c][p] = 100 * c + p;
        }
        for (int k = 0; k < 2; ++k) {
            est.partition_vert_alike_fac_bits[c][k] = 2000 + 10 * c + k;
            est.partition_horz_alike_fac_bits[c][k] = 4000 + 10 * c + k;
            est.partition_vert_alike_128x128_fac_bits[c][k] = 6000 + 10 * c + k;
            est.partition_horz_alike_128x128_fac_bits[c][k] = 8000 + 10 * c + k;
        }
    }
    const int mi_rows = 16, mi_cols = 16;

    // A complete 64x64 at (0,0): bsl = mi_size_wide_log2[64x64] -
    // mi_size_wide_log2[8x8] = 4 - 1 = 3; ctx 0 (left 0, above 0):
    // idx = 0*2+0 + 3*4 = 12; PARTITION_SPLIT (3) -> 100*12 + 3.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 0, 0, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 1203);

    // above = 1: the split bit sits at bsl (bit 3 for 64x64), ctx 8.
    // idx 13 -> 100*13+3.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 0, 0, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 8) == 1303);
    // left = 1 -> idx (1*2+0)+12 = 14 -> 100*14+3.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 0, 0, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 8, 0) == 1403);

    // Vert-alike (has_cols, !has_rows) at 64x64 (mi_row 8 with 16 rows):
    // idx 12 -> vert table[12][1]; the [1] slot is (p == PARTITION_SPLIT).
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 8, 0, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 2000 + 10 * 12 + 1);
    // Horz-alike.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 0, 8, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 4000 + 10 * 12 + 1);

    // Both out -> 0; below 8x8 -> 0.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_64X64, 16, 16, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 0);
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_4X4, 0, 0, mi_rows, mi_cols,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 0);

    // 128x128: bsl = 5 - 1 = 4; idx = 0 + 4*4 = 16.
    // Vert-alike (mi_row 16 of 32): 128 table[16][1].
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_128X128, 16, 0, 32, 32,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 6000 + 10 * 16 + 1);
    // The 128 square branch reads the square table at idx 16.
    CHECK(l18_picmgmt::partitionRateCost(&est, l18_picmgmt::BLOCK_128X128, 0, 0, 32, 32,
                                         l18_picmgmt::PARTITION_SPLIT, 0, 0) == 100 * 16 + 3);
}

// 1:1 target: svt_aom_get_qp_based_th_scaling_factors (enc_mode_config.c:
// 26-:54): disabled -> 1/1; enabled qp < 46 -> max(10, qp)/63; qp >= 46 ->
// (1.05 - exp(-(max(40,qp) - 35)/10)) * 10000 / 10000.
TEST_CASE("encdec qpBasedThScalingFactors ladders on the qp") {
    std::uint32_t w = 0xEE, d = 0xEE;
    l18_picmgmt::qpBasedThScalingFactors(false, &w, &d, 50);
    CHECK(w == 1);
    CHECK(d == 1);

    // qp 0 clamps to 10.
    l18_picmgmt::qpBasedThScalingFactors(true, &w, &d, 0);
    CHECK(w == 10);
    CHECK(d == 63);
    // qp 45: 45/63.
    l18_picmgmt::qpBasedThScalingFactors(true, &w, &d, 45);
    CHECK(w == 45);
    CHECK(d == 63);
    // qp 63: exp(-(63-35)/10) = exp(-2.8); (1.05 - e^-2.8) * 10000 -> cast.
    l18_picmgmt::qpBasedThScalingFactors(true, &w, &d, 63);
    const double exp63 = (1.05 - std::exp(-2.8)) * 10000;
    CHECK(w == (std::uint32_t)exp63);
    CHECK(d == 10000);
    // qp 46: ex = -(46-35)/10 = -1.1 (the max(40,qp) keeps 46).
    l18_picmgmt::qpBasedThScalingFactors(true, &w, &d, 46);
    const double exp46 = (1.05 - std::exp(-1.1)) * 10000;
    CHECK(w == (std::uint32_t)exp46);
}

// 1:1 target: svt_aom_is_ref_same_size (enc_mode_config.c:2925-:2941): the
// B_SLICE gate, the count/presence gates, the frame-dims comparison.
TEST_CASE("encdec isRefSameSize gates on slice, count and dims") {
    l18_picmgmt::RefSameSizePcs pcs;
    pcs.isBSlice = true;
    pcs.refListCountTry[0] = 1;
    pcs.refListCountTry[1] = 0;
    pcs.refPresent[0][0] = true;
    pcs.refPicWidth[0][0] = 1920;
    pcs.refPicHeight[0][0] = 1080;
    pcs.frameWidth = 1920;
    pcs.frameHeight = 1080;

    CHECK(l18_picmgmt::isRefSameSize(pcs, 0, 0) == true);
    // Not B_SLICE -> false.
    pcs.isBSlice = false;
    CHECK(l18_picmgmt::isRefSameSize(pcs, 0, 0) == false);
    pcs.isBSlice = true;
    // Zero count -> false.
    pcs.refListCountTry[0] = 0;
    CHECK(l18_picmgmt::isRefSameSize(pcs, 0, 0) == false);
    pcs.refListCountTry[0] = 1;
    // Missing ref -> false.
    pcs.refPresent[0][0] = false;
    CHECK(l18_picmgmt::isRefSameSize(pcs, 0, 0) == false);
    pcs.refPresent[0][0] = true;
    // Dims mismatch -> false.
    pcs.refPicWidth[0][0] = 1280;
    CHECK(l18_picmgmt::isRefSameSize(pcs, 0, 0) == false);
    pcs.refPicWidth[0][0] = 1920;
    // List 1 with zero count -> false.
    CHECK(l18_picmgmt::isRefSameSize(pcs, 1, 0) == false);
}

namespace {
// A shared depth-refinement fixture: a 64x64 tree with a parent, four
// 32x32 children, and block data at PART_N.
struct DfFixture {
    l18_picmgmt::PartRateEstCtx est;
    l18_picmgmt::BlkDataCarrier parentData;
    l18_picmgmt::BlkDataCarrier curData;
    l18_picmgmt::BlkDataCarrier childData[4];
    l18_picmgmt::PcTreeCarrier parent;
    l18_picmgmt::PcTreeCarrier cur;
    l18_picmgmt::PcTreeCarrier kids[4];
    bool parentTested[9][4];
    bool curTested[9][4];
    bool kidTested[4][9][4];
    l18_picmgmt::DfRefObject refL0;
    l18_picmgmt::DfRefObject refL1;

    DfFixture() {
        for (int c = 0; c < l18_picmgmt::PARTITION_CONTEXTS; ++c) {
            for (int p = 0; p < l18_picmgmt::EXT_PARTITION_TYPES; ++p) {
                est.partition_fac_bits[c][p] = 100 * c + p;
            }
            for (int k = 0; k < 2; ++k) {
                est.partition_vert_alike_fac_bits[c][k] = 2000 + 10 * c + k;
                est.partition_horz_alike_fac_bits[c][k] = 4000 + 10 * c + k;
                est.partition_vert_alike_128x128_fac_bits[c][k] = 6000 + 10 * c + k;
                est.partition_horz_alike_128x128_fac_bits[c][k] = 8000 + 10 * c + k;
            }
        }
        std::memset(parentTested, 0, sizeof(parentTested));
        std::memset(curTested, 0, sizeof(curTested));
        for (int k = 0; k < 4; ++k) {
            std::memset(kidTested[k], 0, sizeof(kidTested[k]));
        }
        parentData.cost = 100000;
        curData.cost = 40000;
        for (int k = 0; k < 4; ++k) {
            childData[k].cost = 8000 + k;
        }
        parent.bsize = l18_picmgmt::BLOCK_64X64;
        parent.partition = l18_picmgmt::PARTITION_SPLIT;
        parent.tested_blk = parentTested;
        parent.block_data[l18_picmgmt::PART_N][0] = &parentData;
        parent.split[0] = &cur;
        parent.split[1] = nullptr;
        parent.split[2] = nullptr;
        parent.split[3] = nullptr;
        parent.parent = nullptr;
        parent.mi_row = 0;
        parent.mi_col = 0;
        cur.bsize = l18_picmgmt::BLOCK_64X64;
        cur.partition = l18_picmgmt::PARTITION_NONE;
        cur.tested_blk = curTested;
        cur.block_data[l18_picmgmt::PART_N][0] = &curData;
        for (int k = 0; k < 4; ++k) {
            kids[k].bsize = l18_picmgmt::BLOCK_32X32;
            kids[k].tested_blk = kidTested[k];
            kids[k].block_data[l18_picmgmt::PART_N][0] = &childData[k];
            kids[k].parent = &cur;
            kids[k].mi_row = (k >> 1) * 8;
            kids[k].mi_col = (k & 1) * 8;
            cur.split[k] = &kids[k];
        }
        cur.parent = &parent;
        cur.mi_row = 0;
        cur.mi_col = 0;
    }
};

l18_picmgmt::DepthRefinePcs makeDfPcs() {
    l18_picmgmt::DepthRefinePcs p{};
    p.slice_type = l18_picmgmt::B_SLICE;
    p.ref_same_size.isBSlice = true;
    p.ref_same_size.refListCountTry[0] = 1;
    p.ref_same_size.refListCountTry[1] = 0;
    p.ref_same_size.refPresent[0][0] = true;
    p.ref_same_size.refPresent[1][0] = false;
    p.ref_same_size.refPicWidth[0][0] = 1920;
    p.ref_same_size.refPicHeight[0][0] = 1080;
    p.ref_same_size.frameWidth = 1920;
    p.ref_same_size.frameHeight = 1080;
    p.super_block_size = 64;
    p.block128SeqHeader = 0;
    p.mi_rows = 16;
    p.mi_cols = 16;
    p.ref_list1_count_try = 0;
    p.depths_qp_based_th_scaling = 1;
    p.qp = 50;
    p.coeff_lvl = 0;
    p.LOW_LVL = 1;
    p.VLOW_LVL = 2;
    return p;
}
} // namespace

// 1:1 target: update_pred_th_offset (enc_dec_process.c:1536-:1633): the
// cost-band modulation, the MAX_SIGNED_VALUE early zero, the two split-cost
// gates (10000x / 1000x with the +20 bump), and the ref-info sq-size match.
TEST_CASE("encdec updatePredThOffset modulates depths by band and split cost") {
    DfFixture fx;
    l18_picmgmt::DepthRefinePcs pcs = makeDfPcs();
    pcs.ref_obj_l0 = &fx.refL0;
    pcs.ref_obj_l1 = &fx.refL1;

    l18_picmgmt::DepthRefineCtx ctx{};
    ctx.hbd_md = 0;
    ctx.full_lambda_md[0] = 512;
    ctx.full_lambda_md[1] = 512;
    ctx.full_sb_lambda_md[0] = 512;
    ctx.full_sb_lambda_md[1] = 512;
    ctx.md_rate_est_ctx = &fx.est;
    ctx.sb_index = 0;
    ctx.disallow_8x8 = false;
    ctx.disallow_4x4 = false;
    ctx.max_block_size = 64;
    ctx.max_tx_size = 64;
    ctx.pred_depth_only = true;

    // Case A: cost-band modulation. lambda 512, rate 16, mult 1:
    // max_cost = RPOT(16*512, 9) + (1*64*64 << 7) = 16 + 524288 = 524304.
    // max_band_cnt 4 -> band_size 131076; cost 40000 <= max_cost:
    // band_idx = 0 -> decrement_per_band[0] = 7 -> offsets -7.
    ctx.depth_refinement_ctrls = {};
    ctx.depth_refinement_ctrls.cost_band_based_modulation = 1;
    ctx.depth_refinement_ctrls.max_cost_multiplier = 1;
    ctx.depth_refinement_ctrls.max_band_cnt = 4;
    ctx.depth_refinement_ctrls.decrement_per_band[0] = 7;
    fx.curTested[l18_picmgmt::PART_N][0] = true;

    int s = 3, e = 3;
    std::int64_t sOff = 123, eOff = 123;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(sOff == -7);
    CHECK(eOff == -7);
    CHECK(s == 3);
    CHECK(e == 3);

    // Case B: the band decrement at the MAX_SIGNED_VALUE sentinel zeroes both
    // depths. cost 40000 -> band 0.
    ctx.depth_refinement_ctrls.decrement_per_band[0] = l18_picmgmt::MAX_SIGNED_VALUE_CONST;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(s == 0);
    CHECK(e == 0);
    ctx.depth_refinement_ctrls.cost_band_based_modulation = 0;

    // Case D: the child gate. lambda 512, the SPLIT rate for the 64x64
    // (bsl 3) at ctx 12: 1203. split_cost = RPOT(1203*512, 9) = 1203.
    // th after the +20 bump: 1203 * 1000 > 40000 * th?
    // th 32: 1203000 > 1280000 NO -> e unchanged; th 31 (ctrl 11):
    // 1240000 > 1203000 YES -> e 0.
    ctx.depth_refinement_ctrls.split_rate_th = 12; // +20 -> 32
    e = 3;
    s = 3;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(e == 3);
    // Bump the threshold past the balance: ctrl 10 -> 30:
    // 1203 * 1000 = 1203000 > 40000 * 30 = 1200000 -> e 0.
    ctx.depth_refinement_ctrls.split_rate_th = 10;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(e == 0);
    ctx.depth_refinement_ctrls.split_rate_th = 0;

    // Case C: the parent gate. The parent 64x64 (bsl 3) at ctx 12:
    // rate = 1203; split_cost = RPOT(1203*512, 9) = 1203.
    // 1203 * 10000 < parent_cost * th: with cost 100000, th 1 ->
    // 12030000 < 100000 NO -> s unchanged.
    fx.parentTested[l18_picmgmt::PART_N][0] = true;
    ctx.depth_refinement_ctrls.lower_depth_split_cost_th = 1;
    s = 3;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(s == 3);
    // A huge parent cost fires the prune: 16030000 < 1e9 -> s_depth 0.
    fx.parentData.cost = 1000000000ULL;
    s = 3;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(s == 0);
    ctx.depth_refinement_ctrls.lower_depth_split_cost_th = 0;
    fx.parentData.cost = 100000;

    // Case E: the ref-info branch. B_SLICE, ref l0 same size, l1 absent:
    // sb_min/sb_max 64 == sq_size 64 and super_block_size 64 -> both 0.
    ctx.depth_refinement_ctrls.use_ref_info = 1;
    for (int i = 0; i < 1024; ++i) {
        fx.refL0.sb_min_sq_size[i] = 64;
        fx.refL0.sb_max_sq_size[i] = 64;
    }
    s = 3;
    e = 3;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(s == 0);
    CHECK(e == 0);
    // A mismatched ref max keeps them.
    fx.refL0.sb_max_sq_size[0] = 32;
    s = 3;
    e = 3;
    l18_picmgmt::updatePredThOffset(&pcs, &ctx, &fx.cur, &s, &e, &sOff, &eOff);
    CHECK(s == 3);
    CHECK(e == 3);
}

// 1:1 target: is_parent_to_current_deviation_small (enc_dec_process.c:
// :1635-:1693) and is_child_to_current_deviation_small (:1695-:1771): the
// deviation formula and the s1/s2/e1/e2 ladder.
TEST_CASE("encdec depth deviation helpers apply the s/e ladders") {
    DfFixture fx;
    l18_picmgmt::DepthRefinePcs pcs = makeDfPcs();
    pcs.ref_obj_l0 = &fx.refL0;
    pcs.ref_obj_l1 = &fx.refL1;

    l18_picmgmt::DepthRefineCtx ctx{};
    ctx.hbd_md = 0;
    ctx.full_lambda_md[0] = 512;
    ctx.full_sb_lambda_md[0] = 512;
    ctx.md_rate_est_ctx = &fx.est;
    ctx.depth_refinement_ctrls = {};
    fx.parentTested[l18_picmgmt::PART_N][0] = true;
    fx.curTested[l18_picmgmt::PART_N][0] = true;

    // parent cost 100000, current 40000: current*4 = 160000.
    // deviation = (100000 - 160000)*100 / 160000 = -37 (floor of -37.5).
    int s = 5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    // s1/s2 default 0: deviation (-37) >= 0? no; >= 0? no -> MAX(s, -2) = 5.
    CHECK(s == 5);
    // s1 = 200: -37 >= 200 no; s2 = 255 (the uint8 max): no -> MAX(s, -2).
    ctx.depth_refinement_ctrls.s1_parent_to_current_th = 200;
    ctx.depth_refinement_ctrls.s2_parent_to_current_th = 255;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == -2);
    // s1 = 50: -37 >= 50 no; s2 = 40: -37 >= 40 no -> MAX(s,-2).
    ctx.depth_refinement_ctrls.s1_parent_to_current_th = 50;
    ctx.depth_refinement_ctrls.s2_parent_to_current_th = 40;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == -2);
    // s2 = 37: -37 >= 37 no (strictly greater deviation needed)... -37 < 37.
    // Make the parent SMALLER than 4x current: parent 100000, current 10000
    // -> current*4 = 40000; dev = (100000-40000)*100/40000 = 150.
    fx.curData.cost = 10000;
    ctx.depth_refinement_ctrls.s1_parent_to_current_th = 100;
    ctx.depth_refinement_ctrls.s2_parent_to_current_th = 200;
    ctx.depth_refinement_ctrls.parent_max_cost_th_mult = 0;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == 0); // 150 >= 100 and parent cost >= max_cost 0
    ctx.depth_refinement_ctrls.s1_parent_to_current_th = 200;
    ctx.depth_refinement_ctrls.s2_parent_to_current_th = 100;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == -1); // 150 >= 100 (s2), < 200 (s1)

    // The th_offset adds to the s thresholds.
    ctx.depth_refinement_ctrls.s1_parent_to_current_th = 100;
    ctx.depth_refinement_ctrls.s2_parent_to_current_th = 100;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 60, &s);
    // th_offset adds to the RAW ctrl value: 100 + 60 = 160: 150 < 160 for
    // both -> MAX(s,-2) = -2.
    CHECK(s == -2);

    // The untested-parent branch: pd0_unavail_mode_depth 0 -> s 0; 1 ->
    // MAX(s,-1).
    fx.parentTested[l18_picmgmt::PART_N][0] = false;
    ctx.depth_refinement_ctrls.pd0_unavail_mode_depth = 0;
    s = 5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == 0);
    ctx.depth_refinement_ctrls.pd0_unavail_mode_depth = 1;
    s = -5;
    l18_picmgmt::isParentToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &s);
    CHECK(s == -1);
    fx.parentTested[l18_picmgmt::PART_N][0] = true;
    fx.curData.cost = 40000;

    // Child helper: children costs 8000..8003 -> sum 32006 / 4 = 8001,
    // *4 = 32004; the 32x32 SPLIT rate (bsl 2) at ctx 8: 803 ->
    // RDCOST(512, 803, 0) = 803; total 32807.
    // deviation = (32807 - 40000)*100 / 40000 = -17 (truncation).
    for (int k = 0; k < 4; ++k) {
        fx.kidTested[k][l18_picmgmt::PART_N][0] = true;
    }
    int e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    // e1/e2 default 0: -17 >= 0 no -> MIN(e, 2) = 2.
    CHECK(e == 2);
    ctx.depth_refinement_ctrls.e1_sub_to_current_th = 10;
    ctx.depth_refinement_ctrls.e2_sub_to_current_th = 5;
    e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == 2); // -17 < 10 and < 5 -> MIN(e, 2)
    // Sharpened discriminator with uint8-valid thresholds: children at
    // 100000 each -> (sum/cnt)*4 = 400000 + 803 rate vs parent 200000:
    // deviation = (400803 - 200000)*100 / 200000 = +100 -> e_depth 0 at
    // e1 = 100. The sum/(cnt*4) mis-read gives (25803 - 200000) -> negative
    // -> MIN(e, 2) = 2 instead.
    for (int k = 0; k < 4; ++k) {
        fx.childData[k].cost = 100000;
    }
    fx.curData.cost = 200000;
    ctx.depth_refinement_ctrls.e1_sub_to_current_th = 100;
    ctx.depth_refinement_ctrls.e2_sub_to_current_th = 100;
    e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == 0);
    // Restore the original fixture costs.
    for (int k = 0; k < 4; ++k) {
        fx.childData[k].cost = 8000 + k;
    }
    fx.curData.cost = 40000;
    ctx.depth_refinement_ctrls.e1_sub_to_current_th = 10;
    ctx.depth_refinement_ctrls.e2_sub_to_current_th = 5;
    e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == 2); // -17 < 10 and < 5 -> MIN(e, 2)
    // Children cheaper than the parent: 8000 avg -> 32004+1201 vs parent
    // 100000: dev = (33205-100000)*100/100000 = -67 -> same MIN path.
    fx.curData.cost = 100000;
    e = -3;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == -3);
    // The untested-children branch.
    for (int k = 0; k < 4; ++k) {
        fx.kidTested[k][l18_picmgmt::PART_N][0] = false;
    }
    ctx.depth_refinement_ctrls.pd0_unavail_mode_depth = 0;
    e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == 0);
    ctx.depth_refinement_ctrls.pd0_unavail_mode_depth = 1;
    e = 5;
    l18_picmgmt::isChildToCurrentDeviationSmall(&pcs, &ctx, &fx.cur, 0, &e);
    CHECK(e == 1);
    for (int k = 0; k < 4; ++k) {
        fx.kidTested[k][l18_picmgmt::PART_N][0] = true;
    }
    fx.curData.cost = 40000;
}

// 1:1 target: set_start_end_depth (enc_dec_process.c:1773-:1883): the
// PRED_PART_ONLY short-circuit, the disallow/depth-removal e ladders, the
// max-block-size s rule, and the PD0_DEPTH_ADAPTIVE block.
TEST_CASE("encdec setStartEndDepth ladders the depth bounds") {
    DfFixture fx;
    l18_picmgmt::DepthRefinePcs pcs = makeDfPcs();
    pcs.ref_obj_l0 = &fx.refL0;
    pcs.ref_obj_l1 = &fx.refL1;

    l18_picmgmt::DepthRefineCtx ctx{};
    ctx.hbd_md = 0;
    ctx.full_lambda_md[0] = 512;
    ctx.full_sb_lambda_md[0] = 512;
    ctx.md_rate_est_ctx = &fx.est;
    ctx.sb_index = 0;
    ctx.disallow_8x8 = false;
    ctx.disallow_4x4 = false;
    ctx.max_block_size = 64;
    ctx.max_tx_size = 64;
    ctx.depth_removal_ctrls = {0, 0, 0, 0};
    ctx.depth_refinement_ctrls = {};
    fx.curTested[l18_picmgmt::PART_N][0] = true;
    fx.parentTested[l18_picmgmt::PART_N][0] = false;

    // PRED_PART_ONLY: 0/0 immediately.
    ctx.depth_refinement_ctrls.mode = l18_picmgmt::PD0_DEPTH_PRED_PART_ONLY;
    int s = 99, e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &fx.cur, 64, 8, &s, &e);
    CHECK(s == 0);
    CHECK(e == 0);

    // No restriction (mode 0): s = -2, e = 2; the 64x64 == max_block_size
    // forces s = 0. All outputs returned (mode != ADAPTIVE).
    ctx.depth_refinement_ctrls.mode = l18_picmgmt::PD0_DEPTH_NO_RESTRICTION;
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &fx.cur, 64, 8, &s, &e);
    CHECK(s == 0);
    CHECK(e == 2);

    // disallow_8x8: sq 32 -> e = min(1, 2) = 1.
    l18_picmgmt::PcTreeCarrier mid;
    mid.bsize = l18_picmgmt::BLOCK_32X32;
    mid.partition = l18_picmgmt::PARTITION_NONE;
    mid.tested_blk = fx.curTested;
    mid.block_data[l18_picmgmt::PART_N][0] = &fx.curData;
    mid.parent = &fx.parent;
    mid.split[0] = &fx.kids[0];
    mid.split[1] = &fx.kids[1];
    mid.split[2] = &fx.kids[2];
    mid.split[3] = &fx.kids[3];
    mid.mi_row = 0;
    mid.mi_col = 0;
    // The ADAPTIVE deviation calls read the kids' tested flags.
    for (int k = 0; k < 4; ++k) {
        fx.kidTested[k][l18_picmgmt::PART_N][0] = true;
    }
    ctx.disallow_8x8 = true;
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &mid, 64, 8, &s, &e);
    CHECK(e == 1);
    // s: sq 32 != max 64; s_depth == -2 && sq<<1 == max (64) -> s = -1.
    CHECK(s == -1);
    ctx.disallow_8x8 = false;

    // depth_removal disallow_below_64x64: sq 32 -> e = 0.
    ctx.depth_removal_ctrls = {1, 1, 0, 0};
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &mid, 64, 8, &s, &e);
    CHECK(e == 0);
    ctx.depth_removal_ctrls = {0, 0, 0, 0};

    // 4x4: e forced 0; the sq==4 max_part... s: sq 4 != max; 4<<1 = 8 != 64
    // -> s = -2.
    l18_picmgmt::PcTreeCarrier leaf4;
    leaf4.bsize = l18_picmgmt::BLOCK_4X4;
    leaf4.partition = l18_picmgmt::PARTITION_NONE;
    leaf4.tested_blk = fx.curTested;
    leaf4.block_data[l18_picmgmt::PART_N][0] = &fx.curData;
    leaf4.parent = &fx.parent;
    leaf4.mi_row = 0;
    leaf4.mi_col = 0;
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &leaf4, 64, 8, &s, &e);
    CHECK(e == 0);
    CHECK(s == -2);

    // ADAPTIVE with everything off: add flags reset to 0, then the deviation
    // calls re-enable them when the depths survive. For the 64x64 with
    // tested cur and children: s_depth = 0 (sq == max) so the parent call is
    // skipped; e_depth = 2 && tested && sq > 4 -> isChild -> MIN(e,2) = 2
    // (e1/e2 = 0) -> add_sub_depth 1 -> e_ret 2; s_ret 0 (add_parent 0).
    ctx.depth_refinement_ctrls.mode = l18_picmgmt::PD0_DEPTH_ADAPTIVE;
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &fx.cur, 64, 8, &s, &e);
    CHECK(s == 0);
    CHECK(e == 2);

    // ADAPTIVE + limit_max_min_to_pd0 with a wide PD0 span: (64/16) = 4 > 1
    // -> the max/min pins fire. For the 32x32 mid with max_pd0 64, min_pd0
    // 16: s: sq != max_pd0; 32<<1 == 64 == max_pd0 -> s = -1; e: 32>>1 ==
    // 16 == min_pd0 and e == 2 -> e = 1. THEN the deviation calls: the
    // parent is UNTESTED (parentTested false) -> pd0_unavail_mode_depth 0
    // zeroes s_depth; the kids are tested -> the child deviation keeps
    // e_depth truthy (1).
    ctx.depth_refinement_ctrls.limit_max_min_to_pd0 = 1;
    s = 99;
    e = 99;
    l18_picmgmt::setStartEndDepth(&pcs, &ctx, &mid, 64, 16, &s, &e);
    CHECK(s == 0);
    CHECK(e == 1);
}

// 1:1 target: refine_depth (enc_dec_process.c:1887-:1943) +
// perform_pred_depth_refinement (:1971-:1983) + get_max_min_pd0_depths
// (:1945-:1969): the pred/split walk and the PD0 span collection.
TEST_CASE("encdec refineDepth walks the pred/split tree") {
    DfFixture fx;
    l18_picmgmt::DepthRefinePcs pcs = makeDfPcs();
    pcs.ref_obj_l0 = &fx.refL0;
    pcs.ref_obj_l1 = &fx.refL1;

    l18_picmgmt::DepthRefineCtx ctx{};
    ctx.hbd_md = 0;
    ctx.full_lambda_md[0] = 512;
    ctx.full_sb_lambda_md[0] = 512;
    ctx.md_rate_est_ctx = &fx.est;
    ctx.sb_index = 0;
    ctx.disallow_8x8 = false;
    ctx.disallow_4x4 = false;
    ctx.max_block_size = 64;
    ctx.max_tx_size = 64;
    ctx.depth_removal_ctrls = {0, 0, 0, 0};
    ctx.depth_refinement_ctrls = {};
    ctx.depth_refinement_ctrls.mode = l18_picmgmt::PD0_DEPTH_NO_RESTRICTION;
    fx.curTested[l18_picmgmt::PART_N][0] = true;
    fx.parentTested[l18_picmgmt::PART_N][0] = false;
    for (int k = 0; k < 4; ++k) {
        fx.kidTested[k][l18_picmgmt::PART_N][0] = true;
    }

    // A pred (non-split) root: tot_shapes 1, is_child false; the walk marks
    // the full mds subtree (64->32->16->8, split_flag true at every visited
    // level).
    // The first tree uses 84 nodes; the later split-root mds2 tree needs
    // 4 * (4 + 16 + 64 + 256) = 1344 nodes. The old 512-entry vector was
    // indexed out of range while wiring mds2 (Debug CRT vector subscript).
    std::vector<l18_picmgmt::MdScanCarrier> nodes(1344);
    int next = 0;
    l18_picmgmt::MdScanCarrier mdsRoot;
    mdsRoot.bsize = l18_picmgmt::BLOCK_64X64;
    mdsRoot.tot_shapes = 0xEE;
    std::function<void(l18_picmgmt::MdScanCarrier*, int)> build;
    build = [&](l18_picmgmt::MdScanCarrier* node, int depth) {
        node->bsize = sizeAtDepth(depth + 1); // the children are one level down
        node->split_flag = true;
        node->is_child = false;
        node->tot_shapes = 0xEE;
        for (int i = 0; i < 4; ++i) {
            if (depth < 3) {
                node->split[i] = &nodes[next++];
                build(node->split[i], depth + 1);
            } else {
                node->split[i] = nullptr;
            }
        }
    };
    for (int k = 0; k < 4; ++k) {
        mdsRoot.split[k] = &nodes[next++];
        build(mdsRoot.split[k], 1);
    }
    fx.cur.partition = l18_picmgmt::PARTITION_NONE;
    const int sDepth = l18_picmgmt::refineDepth(&pcs, &ctx, &fx.cur, &mdsRoot, 0, 0, 64, 8);
    CHECK(mdsRoot.tot_shapes == 1);
    CHECK(mdsRoot.is_child == false);
    CHECK(ctx.pred_depth_only == false); // s or e nonzero clears it
    // The children were marked by set_child_to_be_tested (e_depth 2).
    CHECK(mdsRoot.split[0]->is_child == true);
    CHECK(mdsRoot.split[0]->tot_shapes == 1);
    CHECK(mdsRoot.split[0]->split_flag == true);
    CHECK(mdsRoot.split[0]->split[0]->is_child == true);
    CHECK(sDepth == 0);

    // A split root: the recursion descends; the 32x32 kids are pred blocks
    // (PARTITION_NONE) with their own mds subtrees.
    fx.cur.partition = l18_picmgmt::PARTITION_SPLIT;
    for (int k = 0; k < 4; ++k) {
        fx.kids[k].partition = l18_picmgmt::PARTITION_NONE;
        fx.kids[k].parent = &fx.cur;
        fx.kids[k].tested_blk = fx.kidTested[k];
        fx.kids[k].block_data[l18_picmgmt::PART_N][0] = &fx.childData[k];
    }
    l18_picmgmt::MdScanCarrier mds2;
    mds2.bsize = l18_picmgmt::BLOCK_64X64;
    next = 0;
    l18_picmgmt::MdScanCarrier mds2Kids[4];
    for (int k = 0; k < 4; ++k) {
        mds2Kids[k].bsize = l18_picmgmt::BLOCK_32X32;
        mds2Kids[k].split_flag = false;
        mds2Kids[k].tot_shapes = 0xEE;
        for (int l = 0; l < 4; ++l) {
            mds2Kids[k].split[l] = &nodes[next++]; // 16 leaves: 32->16 only
            mds2Kids[k].split[l]->bsize = l18_picmgmt::BLOCK_16X16;
            mds2Kids[k].split[l]->split_flag = false;
            mds2Kids[k].split[l]->tot_shapes = 0xEE;
            for (int m = 0; m < 4; ++m) {
                mds2Kids[k].split[l]->split[m] = &nodes[next++]; // 64 leaves
                mds2Kids[k].split[l]->split[m]->bsize = l18_picmgmt::BLOCK_8X8;
                mds2Kids[k].split[l]->split[m]->split_flag = false;
                mds2Kids[k].split[l]->split[m]->tot_shapes = 0xEE;
                for (int n = 0; n < 4; ++n) {
                    mds2Kids[k].split[l]->split[m]->split[n] = &nodes[next++]; // 256
                    mds2Kids[k].split[l]->split[m]->split[n]->bsize = l18_picmgmt::BLOCK_4X4;
                    mds2Kids[k].split[l]->split[m]->split[n]->split_flag = false;
                    mds2Kids[k].split[l]->split[m]->split[n]->tot_shapes = 0xEE;
                    mds2Kids[k].split[l]->split[m]->split[n]->split[0] = nullptr;
                    mds2Kids[k].split[l]->split[m]->split[n]->split[1] = nullptr;
                    mds2Kids[k].split[l]->split[m]->split[n]->split[2] = nullptr;
                    mds2Kids[k].split[l]->split[m]->split[n]->split[3] = nullptr;
                }
            }
        }
        mds2.split[k] = &mds2Kids[k];
    }
    ctx.pred_depth_only = true;
    const int sDepth2 = l18_picmgmt::refineDepth(&pcs, &ctx, &fx.cur, &mds2, 0, 0, 64, 8);
    CHECK(mds2.split_flag == true);
    // The s_depth (-1) nonzero path sets tot_shapes 1 and increments to 0.
    CHECK(mds2.tot_shapes == 1);
    // The 32x32 pred kids: s_depth from set_start_end_depth: sq 32 != max 64;
    // 32<<1 == 64 -> s = -1; e = 2 -> pred_depth_only cleared + kids marked.
    CHECK(mds2Kids[0].tot_shapes == 1);
    CHECK(mds2Kids[0].split_flag == true);
    // s_depth aggregation: MIN over kids of (-1 + 1) = 0 (the +1 after
    // tot_shapes = 1 when s_depth nonzero and allowed).
    CHECK(sDepth2 == 0);

    // The I_SLICE 128 gate: a 128x128 SPLIT root with pred kids at
    // max_block_size 128: each kid returns s_depth -2; with I_SLICE the
    // sq-128 block is not allowed -> tot_shapes stays 0 and s_depth stays
    // -2. (With B_SLICE the block is allowed: tot 1, s -1.)
    ctx.max_block_size = 128;
    // Levels 128/64/32/16/8/4 have 1+4+16+64+256+1024 = 1365 nodes; the old
    // 341-entry vector was indexed up to 1364 while wiring the 4x4 leaves
    // (Debug CRT vector subscript out of range).
    std::vector<l18_picmgmt::MdScanCarrier> nodes3(1365);
    for (int i = 0; i < 1365; ++i) {
        nodes3[i].split[0] = nodes3[i].split[1] = nodes3[i].split[2] = nodes3[i].split[3] = nullptr;
        nodes3[i].bsize = l18_picmgmt::BLOCK_4X4;
        nodes3[i].split_flag = false;
        nodes3[i].is_child = false;
        nodes3[i].tot_shapes = 0xEE;
    }
    // Wire the full 128x128 tree iteratively: level sizes 128/64/32/16/8/4
    // with 4^d children per node.
    static const l18_picmgmt::BlockSize levelSizes[6] = {
        l18_picmgmt::BLOCK_128X128, l18_picmgmt::BLOCK_64X64, l18_picmgmt::BLOCK_32X32,
        l18_picmgmt::BLOCK_16X16, l18_picmgmt::BLOCK_8X8, l18_picmgmt::BLOCK_4X4};
    // Node layout: index = start of the level block; level d has 4^d nodes.
    int levelStart[7];
    levelStart[0] = 0;
    for (int d = 0; d < 6; ++d) {
        levelStart[d + 1] = levelStart[d] + (1 << (2 * d));
    }
    for (int d = 0; d < 5; ++d) {
        const int parentStart = levelStart[d];
        const int childStart = levelStart[d + 1];
        const int parentCount = 1 << (2 * d);
        for (int p = 0; p < parentCount; ++p) {
            for (int i = 0; i < 4; ++i) {
                nodes3[parentStart + p].split[i] = &nodes3[childStart + p * 4 + i];
            }
            nodes3[parentStart + p].bsize = levelSizes[d];
        }
    }
    // The 4x4 leaves keep null splits; the last level start holds the 256
    // leaves, whose bsize is set above (BLOCK_4X4); fix the 8x8 level's
    // bsize (level 4 covers 8x8: parentStart of the leaves).
    for (int d = 1; d < 5; ++d) {
        // bsize per level: level d holds the children of level d-1: its size
        // is levelSizes[d].
        const int start = levelStart[d];
        const int count = 1 << (2 * d);
        for (int p = 0; p < count; ++p) {
            nodes3[start + p].bsize = levelSizes[d];
        }
    }
    l18_picmgmt::MdScanCarrier mds3;
    mds3.bsize = l18_picmgmt::BLOCK_128X128;
    for (int i = 0; i < 4; ++i) {
        mds3.split[i] = &nodes3[i]; // the 64x64 level sits at 0..3
    }
    mds3.split_flag = false;
    mds3.tot_shapes = 0xEE;
    MESSAGE("tree wired");
    fx.cur.bsize = l18_picmgmt::BLOCK_128X128;
    fx.cur.partition = l18_picmgmt::PARTITION_SPLIT;
    for (int k = 0; k < 4; ++k) {
        // The 64x64 pred kids inside a 16x16-mi picture: kids 2/3 are out of
        // bounds (mi 8+8 = 16) -> they return 0 early.
        fx.kids[k].partition = l18_picmgmt::PARTITION_NONE;
    }
    pcs.slice_type = l18_picmgmt::I_SLICE;
    const int sDepth3 = l18_picmgmt::refineDepth(&pcs, &ctx, &fx.cur, &mds3, 0, 0, 64, 8);
    CHECK(mds3.tot_shapes == 0); // the I_SLICE sq-128 gate blocked the add
    CHECK(sDepth3 == -2); // the kids' -2 stays (the gate skips the bump)
    // The B_SLICE twin: allowed -> tot 1 and s_depth -1... the s_depth
    // increments past the gate: MIN over kids (-2) + 1 = -1? The kids are
    // 32x32 preds: s = -2 each; allowed -> tot 1, s_depth++ -> -1.
    pcs.slice_type = l18_picmgmt::B_SLICE;
    const std::vector<l18_picmgmt::MdScanCarrier> nodes3Save = nodes3;
    l18_picmgmt::MdScanCarrier mds4 = mds3;
    for (int i = 0; i < 1365; ++i) {
        nodes3[i] = nodes3Save[i]; // restore the walk-mutated flags
    }
    const int sDepth4 = l18_picmgmt::refineDepth(&pcs, &ctx, &fx.cur, &mds4, 0, 0, 64, 8);
    CHECK(mds4.tot_shapes == 1);
    CHECK(sDepth4 == -1);
    fx.cur.bsize = l18_picmgmt::BLOCK_64X64;
    ctx.max_block_size = 64;

    // getMaxMinPd0Depths: a 64x64 split over four 32x32 preds -> max 32,
    // min 32.
    int mx = 0, mn = 255;
    l18_picmgmt::getMaxMinPd0Depths(&pcs, &ctx, &fx.cur, 0, 0, &mx, &mn);
    CHECK(mx == 32);
    CHECK(mn == 32);

    // perform_pred_depth_refinement with the limit on: max/min collected
    // first, then refine_depth runs; it SETS pred_depth_only true, and the
    // walk's e/s depth clears it again (kids with depths to test).
    ctx.depth_refinement_ctrls.limit_max_min_to_pd0 = 1;
    ctx.pred_depth_only = false;
    const std::vector<l18_picmgmt::MdScanCarrier> nodesSave = nodes;
    l18_picmgmt::performPredDepthRefinement(&pcs, &ctx, &fx.cur, &mds2, 0, 0);
    CHECK(ctx.pred_depth_only == false); // the walk cleared it
    CHECK(mds2Kids[0].tot_shapes == 1);
}

// 1:1 target: pd0_detector_allintra (enc_dec_process.c:2345-:2392): the
// variance accumulation over the ME_TIER_ZERO_PU bases (64x64 = 0, 32x32 =
// 1..4, 16x16 = 5..20), the per-block and per-pixel normalization, the
// qp-scaled 7500 threshold, and the level decrement when both gaps are
// small.
TEST_CASE("encdec pd0DetectorAllintra decrements on flat variance") {
    // variance[sb] carries ME_TIER_ZERO_PU_* counts (sb layout 0..84).
    std::uint16_t variance[85];
    for (int i = 0; i < 85; ++i) {
        variance[i] = 100; // a flat SB: every gap is 0
    }
    l18_picmgmt::DetectorPcs pcs{};
    pcs.sb_var = variance;
    pcs.qp_scaling_enabled = 0;

    l18_picmgmt::DetectorCtx ctx{};
    l18_picmgmt::Pd0CtrlsCarrier pd0{};
    ctx.pd0_ctrls = &pd0;

    pd0.pd0_level = 6;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 5); // decremented from 6

    // A large 16x16 gap keeps the level.
    variance[l18_picmgmt::ME_TIER_ZERO_PU_16x16_0] = 40000;
    pd0.pd0_level = 6;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 6);

    // Below PD0_LVL_6: no-op.
    pd0.pd0_level = 3;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 3);

    // QP scaling with qp 50 (>= 46): ex = -1.5, w = (1.05 - exp(-1.5)) *
    // 10000 = 8268 (floor), d = 10000; delta_th = DIVIDE_AND_ROUND(7500 *
    // 8268, 10000) = (62010000 + 5000) / 10000 = 6201.
    pcs.qp_scaling_enabled = 1;
    pcs.qp = 50;
    for (int i = 0; i < 85; ++i) {
        variance[i] = 100;
    }
    pd0.pd0_level = 6;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 5);
    // A single 32x32 at V: the 32 gap is ~V + 200. V = 5000 -> gap 5200 <
    // 6201 (dec); V = 6200 -> gap 6400 > 6201 (no dec).
    variance[l18_picmgmt::ME_TIER_ZERO_PU_32x32_0] = 5000;
    pd0.pd0_level = 6;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 5);
    variance[l18_picmgmt::ME_TIER_ZERO_PU_32x32_0] = 6200;
    pd0.pd0_level = 6;
    l18_picmgmt::pd0DetectorAllintra(&pcs, &ctx);
    CHECK(pd0.pd0_level == 6);
}

// 1:1 target: pd0_detector (enc_dec_process.c:2395-:2508): the level walk
// from PD0_LEVELS-1 down; the I_SLICE/transition PD0_LVL_6 exclusion; the
// three use_ref_info levels; the me_8x8_cost_variance_th gate (>>5 * qp);
// the edge-SB and neighbour-SB branches.
TEST_CASE("encdec pd0Detector walks the level ladder") {
    std::uint32_t meVar[64], meDist[64];
    std::uint8_t sbIntra[64], sbSkip[64];
    for (int i = 0; i < 64; ++i) {
        meVar[i] = 100;
        meDist[i] = 100;
        sbIntra[i] = 0;
        sbSkip[i] = 1;
    }
    l18_picmgmt::DetectorRefSlice refL0{};
    refL0.tmp_layer_idx = 0;
    refL0.slice_type = l18_picmgmt::B_SLICE;
    refL0.sb_intra = 1; // the colocated SB was intra -> complex

    l18_picmgmt::DetectorPcs pcs{};
    pcs.slice_type = l18_picmgmt::B_SLICE;
    pcs.ref_same_size.isBSlice = true;
    pcs.ref_same_size.refListCountTry[0] = 1;
    pcs.ref_same_size.refListCountTry[1] = 0;
    pcs.ref_same_size.refPresent[0][0] = true;
    pcs.ref_same_size.refPicWidth[0][0] = 64;
    pcs.ref_same_size.refPicHeight[0][0] = 64;
    pcs.ref_same_size.frameWidth = 64;
    pcs.ref_same_size.frameHeight = 64;
    pcs.ref_list0_count_try = 1;
    pcs.ref_list1_count_try = 0;
    pcs.ref_obj_l0 = &refL0;
    pcs.temporal_layer_index = 3;
    pcs.me_8x8_cost_variance = meVar;
    pcs.me_64x64_distortion = meDist;
    pcs.sb_intra = sbIntra;
    pcs.sb_skip = sbSkip;
    pcs.picture_qp = 40;
    pcs.transition_present = 0;
    pcs.ref_intra_percentage = 0;

    l18_picmgmt::DetectorCtx ctx{};
    l18_picmgmt::Pd0CtrlsCarrier pd0{};
    ctx.pd0_ctrls = &pd0;
    ctx.sb_index = 5;
    ctx.sb_origin_x = 64; // a non-edge SB
    ctx.sb_origin_y = 64;

    // Level 2 (a mid level) with use_ref_info 1: the l0 ref was intra ->
    // level drops to 1.
    pd0.pd0_level = 2;
    pd0.use_pd0_detector[2] = true;
    pd0.use_ref_info[2] = 1;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 1);

    // use_ref_info level 2: both refs must have been intra; l1 absent ->
    // (!l0_refs || l0_was_intra) && (!l1_refs || l1_was_intra) with l0 intra
    // fires -> drop.
    pd0.pd0_level = 2;
    pd0.use_ref_info[2] = 2;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 1);

    // use_ref_info level 3 (most aggressive): adds the percentage gate:
    // ref_intra_percentage > MAX(1, 50 - (qp >> 1)) = 30 -> 0 > 30 false ->
    // no drop from the ref branch; then the me-var branch: var 100 <= th.
    refL0.sb_intra = 0;
    pd0.pd0_level = 2;
    pd0.use_ref_info[2] = 3;
    pd0.me_8x8_cost_variance_th[2] = 100000;
    pd0.edge_dist_th[2] = 100000;
    pd0.neigh_me_dist_shift[2] = 0xFFFF;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 2);

    // me_8x8_cost_variance gate: var 300 > (th >> 5) * qp with th = 160:
    // (160 >> 5) * 40 = 5 * 40 = 200 < 300 -> drop to 1. (Var 100 with th
    // 160: 100 > 200 false -> no drop.)
    meVar[ctx.sb_index] = 300;
    pd0.me_8x8_cost_variance_th[2] = 160;
    pd0.pd0_level = 2;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 1);
    meVar[ctx.sb_index] = 100;

    // The edge branch (sb_origin 0): meDist > edge_dist_th drops.
    pd0.me_8x8_cost_variance_th[2] = 100000;
    pd0.edge_dist_th[2] = 50;
    pd0.neigh_me_dist_shift[2] = 0xFFFF;
    ctx.sb_origin_x = 0;
    pd0.pd0_level = 2;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 1); // meDist 100 > 50

    // The neighbour branch: shift 0, meDist 100 vs (100 + 100) << 0 = 200 ->
    // no drop on the dist; the variance: 100 vs 200 -> no; the intra
    // neighbours (sb_intra l/r = 0,0) -> no. sb_index 9 = SB(1,1) matches
    // sb_origin (64, 64): left = 8, top = 1.
    ctx.sb_index = 9;
    ctx.sb_origin_x = 64;
    pd0.edge_dist_th[2] = 100000;
    pd0.neigh_me_dist_shift[2] = 0;
    pd0.pd0_level = 2;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 2);

    // Neighbour drop via the sb_intra branch: both neighbours intra -> drop.
    // The ref branch must not fire first: the ref's colocated SB is not
    // intra (l0_was_intra 0) and the percentage gate is closed, so the
    // use_ref_info-3 pass-through leaves the level for the neighbour walk.
    refL0.sb_intra = 0;
    sbIntra[8] = 1;
    sbIntra[1] = 1;
    pd0.pd0_level = 2;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 1);
    sbIntra[8] = 0;
    sbIntra[1] = 0;
    refL0.sb_intra = 1;
    ctx.sb_index = 5;

    // The I_SLICE PD0_LVL_6 exclusion: level 6 -> 5 immediately.
    pcs.slice_type = l18_picmgmt::I_SLICE;
    pd0.pd0_level = 6;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 5);
    pcs.slice_type = l18_picmgmt::B_SLICE;

    // transition_present at level 6 also drops.
    pcs.transition_present = 1;
    pd0.pd0_level = 6;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 5);
    pcs.transition_present = 0;

    // PD0_LVL_0: the loop's lower bound - no walk.
    pd0.pd0_level = 0;
    l18_picmgmt::pd0Detector(&pcs, &ctx, 8);
    CHECK(pd0.pd0_level == 0);
}
// 1:1 target: lpd1_detector_post_pd0 (enc_dec_process.c:2109-:2209): the
// LPD1 walk; the ref-intra floor (pd1_lvl - 1), the cost-threshold
// RDCOST(lambda, rate, dist << 14) with the nz_coeff gate, the MV-length
// check on the best PD0 mode, and the me_8x8 variance qp gate.
TEST_CASE("encdec lpd1DetectorPostPd0 drops levels on cost and refs") {
    DfFixture fx;
    l18_picmgmt::DetectorRefSlice refL0{};
    refL0.tmp_layer_idx = 0;
    refL0.slice_type = l18_picmgmt::B_SLICE;
    refL0.sb_intra = 1;

    l18_picmgmt::DetectorPcs pcs{};
    std::uint32_t meVar[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    pcs.me_8x8_cost_variance = meVar;
    pcs.slice_type = l18_picmgmt::B_SLICE;
    pcs.ref_same_size.isBSlice = true;
    pcs.ref_same_size.refListCountTry[0] = 1;
    pcs.ref_same_size.refListCountTry[1] = 0;
    pcs.ref_same_size.refPresent[0][0] = true;
    pcs.ref_same_size.refPicWidth[0][0] = 64;
    pcs.ref_same_size.refPicHeight[0][0] = 64;
    pcs.ref_same_size.frameWidth = 64;
    pcs.ref_same_size.frameHeight = 64;
    pcs.ref_list0_count_try = 1;
    pcs.ref_list1_count_try = 0;
    pcs.ref_obj_l0 = &refL0;
    pcs.temporal_layer_index = 3;
    pcs.picture_qp = 40;

    l18_picmgmt::DetectorCtx ctx{};
    l18_picmgmt::Lpd1CtrlsCarrier lpd1{};
    ctx.lpd1_ctrls = &lpd1;
    ctx.sb_index = 5;
    ctx.sb_origin_x = 64;
    ctx.sb_origin_y = 64;
    ctx.full_sb_lambda_md0 = 512;
    ctx.pd1_lvl_refinement = 0;

    l18_picmgmt::PcTreeCarrier tree;
    tree.bsize = l18_picmgmt::BLOCK_64X64;
    tree.partition = l18_picmgmt::PARTITION_NONE;
    tree.tested_blk = fx.curTested;
    tree.block_data[l18_picmgmt::PART_N][0] = &fx.curData;
    fx.curTested[l18_picmgmt::PART_N][0] = true;
    fx.curData.cost = 10;             // a cheap PD0 block
    fx.curData.cnt_nz_coeff = 0;      // no coeffs
    fx.curData.mode = 1;              // intra (DC_PRED)

    lpd1.pd1_level = 2; // LPD1_LVL_2
    lpd1.use_lpd1_detector[2] = true;
    lpd1.use_ref_info[2] = 1;
    lpd1.cost_th_dist[2] = 1;
    lpd1.cost_th_rate[2] = 1;
    lpd1.nz_coeff_th[2] = 2;
    lpd1.max_mv_length[2] = 100;
    lpd1.me_8x8_cost_variance_th[2] = 100000;

    // The ref branch: l0 was intra and the block cost is tiny -> the cost
    // branch (tree.rd_cost 10 > 2097153? no) doesn't fire; the ref floor
    // (l0_was_intra) drops to 1.
    tree.rd_cost = 10;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 1);

    // Restore level 2 with the ref branch closed (refs not used): the cost
    // branch: tree.rd_cost 10 <= 2097153 -> no cost drop. nz 0 < 2 also.
    tree.rd_cost = 10;
    lpd1.pd1_level = 2;
    lpd1.use_ref_info[2] = 0;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 2);

    // The cost branch fires: tree.rd_cost 3000000 > 2097153 with nz 10 >= 2
    // -> drop to 1. (The reference reads pc_tree->rdc.rd_cost here; the
    // block_data cost is a separate field.)
    tree.rd_cost = 3000000;
    fx.curData.cnt_nz_coeff = 10;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 1);

    // The MV-length branch: an inter mode with |mv| > max_mv_length.
    fx.curData.cost = 10;
    fx.curData.cnt_nz_coeff = 0;
    fx.curData.mode = 13; // NEARESTMV (inter)
    fx.curData.mv[0][0] = 200;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 1); // |mv.x| 200 > 100


    // The variance branch: meVar[sb] > (th >> 5) * (73 - qp). The fixture
    // discriminates the (73 - qp) term: with qp 40 the product is 32 * 33 =
    // 1056 (the plain-qp mis-read gives 32 * 40 = 1280); var 1100 sits
    // between them.
    meVar[5] = 1100;
    lpd1.max_mv_length[2] = 0xFFFF; // the MV check off
    lpd1.me_8x8_cost_variance_th[2] = 1024;
    fx.curData.mv[0][0] = 0;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 1); // 1100 > 1056

    // pd1_lvl_refinement caps the walk: refinement 3 -> pd1_lvl 2 <= 2
    // breaks immediately.
    lpd1.pd1_level = 2;
    ctx.pd1_lvl_refinement = 3;
    l18_picmgmt::lpd1DetectorPostPd0(&pcs, &ctx, &tree);
    CHECK(lpd1.pd1_level == 2);
}

// 1:1 target: lpd1_detector_skip_pd0 (enc_dec_process.c:2213-:2343): the
// complexity-score classifier (5 points per ref signal, 10 for an I ref;
// score >= 10 * refs floors the level), the edge-SB thresholds, and the
// neighbour-SB branches.
TEST_CASE("encdec lpd1DetectorSkipPd0 scores the ref complexity") {
    std::uint32_t meVar[64], meDist[64];
    std::uint8_t sbIntra[64], sbSkip[64];
    for (int i = 0; i < 64; ++i) {
        meVar[i] = 100;
        meDist[i] = 100;
        sbIntra[i] = 0;
        sbSkip[i] = 1;
    }
    l18_picmgmt::DetectorRefSlice refL0{};
    refL0.tmp_layer_idx = 0;
    refL0.slice_type = l18_picmgmt::B_SLICE; // a non-I ref: the 5-point signals
    refL0.sb_intra = 1;
    refL0.sb_skip = 0;
    refL0.sb_me_64x64_dist = 400;
    refL0.sb_me_8x8_cost_var = 400;

    l18_picmgmt::DetectorPcs pcs{};
    std::uint32_t meVarP[64] = {0};
    pcs.me_8x8_cost_variance = meVarP;
    pcs.slice_type = l18_picmgmt::B_SLICE;
    pcs.ref_same_size.isBSlice = true;
    pcs.ref_same_size.refListCountTry[0] = 1;
    pcs.ref_same_size.refListCountTry[1] = 0;
    pcs.ref_same_size.refPresent[0][0] = true;
    pcs.ref_same_size.refPicWidth[0][0] = 64;
    pcs.ref_same_size.refPicHeight[0][0] = 64;
    pcs.ref_same_size.frameWidth = 64;
    pcs.ref_same_size.frameHeight = 64;
    pcs.ref_list0_count_try = 1;
    pcs.ref_list1_count_try = 0;
    pcs.ref_obj_l0 = &refL0;
    pcs.temporal_layer_index = 3;
    pcs.me_64x64_distortion = meDist;
    pcs.sb_intra = sbIntra;
    pcs.sb_skip = sbSkip;
    pcs.picture_qp = 40;

    l18_picmgmt::DetectorCtx ctx{};
    l18_picmgmt::Lpd1CtrlsCarrier lpd1{};
    ctx.lpd1_ctrls = &lpd1;
    ctx.sb_index = 9;
    ctx.sb_origin_x = 64;
    ctx.sb_origin_y = 64;
    ctx.pd1_lvl_refinement = 0;

    // The score branch: the ref was intra (+5) and not skip (+5) -> score 10
    // >= 10 * 1 -> floor to level 1.
    lpd1.pd1_level = 2;
    lpd1.use_lpd1_detector[2] = true;
    lpd1.use_ref_info[2] = 1;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 1);

    // A clean ref (not intra, skip): score 0 < 10 -> no floor; the edge
    // branch is off (non-edge SB) -> the neighbour branch: meDist 100 vs
    // (100 + 100) << 0 = 200 -> no; the variance: 100 vs 200 -> no; the
    // intra-neighbour branch: l/r not intra -> no. Level 2 stays.
    refL0.sb_intra = 0;
    refL0.sb_skip = 1;
    lpd1.pd1_level = 2;
    lpd1.use_ref_info[2] = 1;
    lpd1.skip_pd0_edge_dist_th[2] = 100000;
    lpd1.skip_pd0_me_shift[2] = 0;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 2);

    // The edge branch (origin 0): meDist > edge_dist_th drops.
    ctx.sb_origin_x = 0;
    lpd1.skip_pd0_edge_dist_th[2] = 50;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 1); // meDist 100 > 50
    ctx.sb_origin_x = 64;
    lpd1.skip_pd0_edge_dist_th[2] = 100000;

    // The neighbour shift branch: meVar 1000000 > (100 + 100) << 0 = 200.
    meVarP[9] = 1000000;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 1);
    meVarP[9] = 100;

    // The neighbour intra branch: both neighbours intra -> drop.
    sbIntra[8] = 1;
    sbIntra[1] = 1;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 1);
    sbIntra[8] = 0;
    sbIntra[1] = 0;

    // The I_SLICE shortcut: no ME info, no ref branch -> level unchanged.
    pcs.slice_type = l18_picmgmt::I_SLICE;
    lpd1.pd1_level = 2;
    l18_picmgmt::lpd1DetectorSkipPd0(&pcs, &ctx, 8);
    CHECK(lpd1.pd1_level == 2);
}

// 1:1 target: exaustive_light_pd1_features (enc_dec_process.c:2078-:2105):
// the debug assertion that the assumed-off feature set matches
// use_light_pd1; with debug off it is a no-op.
TEST_CASE("encdec exhaustiveLightPd1Features asserts the feature set") {
    l18_picmgmt::Lpd1FeatureCarrier md{};
    l18_picmgmt::Lpd1PpcCarrier ppcs{};
    // All assumed-off features off:
    md.obmc_enabled = 0;
    md.md_allow_intrabc = 0;
    md.hbd_md = 0;
    md.ifs_level = 0; // IFS_OFF
    ppcs.allow_warped_motion = 0;
    md.inter_intra_comp_enabled = 0;
    md.rate_est_update_skip_ctx = 0;
    md.spatial_sse_level = 0; // SSSE_OFF
    md.md_sq_me_enabled = 0;
    md.md_pme_enabled = 0;
    md.txt_enabled = 0;
    md.unipred3x3_injection = 0;
    md.bipred3x3_enabled = 0;
    md.inter_comp_tot_comp_types = 1;
    md.filter_intra_enabled = 0;
    md.new_nearest_near_injection = 0;
    md.md_palette_level = 0;
    ppcs.gm_enabled = 0;
    ppcs.tx_mode_not_select = true;
    md.txs_enabled = 0;
    md.pred_depth_only = true;
    md.md_disallow_nsq_search = true;
    md.disallow_4x4 = true;
    ppcs.super_block_size = 64;
    ppcs.ref_list0_count_try = 1;
    ppcs.ref_list1_count_try = 1;
    md.cfl_enabled = 0;
    md.uv_mode = 1; // CHROMA_MODE_1

    // use_light_pd1 = 1 with the features off: the assert holds (no abort).
    l18_picmgmt::exhaustiveLightPd1Features(&md, &ppcs, 1, 1);
    // A mismatch aborts under the assert: flip one feature and set
    // use_light_pd1 to 0 - the predicate then holds again.
    md.obmc_enabled = 1;
    l18_picmgmt::exhaustiveLightPd1Features(&md, &ppcs, 0, 1);
    // Debug off: no-op for any input.
    md.obmc_enabled = 1;
    l18_picmgmt::exhaustiveLightPd1Features(&md, &ppcs, 1, 0);
    // Debug-off is a no-op: the carrier field the predicate reads is unchanged.
    CHECK(md.obmc_enabled == 1);
}

// 1:1 target: avg_cdf_symbol (enc_dec_process.c:2532-:2543): the weighted
// average (l * wt_l + r * wt_r + (wt_l + wt_r)/2) / (wt_l + wt_r) over
// num_cdfs rows of cdf_stride, symbols 0..nsymbs INCLUSIVE (the adaptation
// counter slot).
TEST_CASE("encdec avgCdfSymbol averages with rounding and the counter slot") {
    // The in-place update means the oracle re-derives from the ORIGINAL
    // fills: rebuild and compare in one pass.
    AomCdfProb l2[3 * 6], r2[3 * 6];
    for (int i = 0; i < 3 * 6; ++i) {
        l2[i] = (AomCdfProb)(1000 + i * 7);
        r2[i] = (AomCdfProb)(20000 + i * 11);
    }
    l18_picmgmt::avgCdfSymbol(l2, r2, 3, 6, 3, 3, 1);
    for (int c = 0; c < 3; ++c) {
        for (int j = 0; j <= 3; ++j) {
            const int k = c * 6 + j;
            CHECK(l2[k] == (AomCdfProb)(((1000 + k * 7) * 3 + (20000 + k * 11) * 1 + 2) / 4));
        }
        // The counter slot (j = 4) is UNTOUCHED.
        CHECK(l2[c * 6 + 4] == (AomCdfProb)(1000 + (c * 6 + 4) * 7));
        // j = 5 (beyond the row's touched span) untouched too.
        CHECK(l2[c * 6 + 5] == (AomCdfProb)(1000 + (c * 6 + 5) * 7));
    }

    // The equal-weight fork: (l + r + 1) / 2.
    AomCdfProb l3[2], r3[2] = {400, 400};
    l3[0] = 100;
    l3[1] = 101;
    l18_picmgmt::avgCdfSymbol(l3, r3, 1, 2, 1, 1, 1);
    CHECK(l3[0] == (100 + 400 + 1) / 2);
    CHECK(l3[1] == (101 + 400 + 1) / 2);
}

// 1:1 target: avg_cdf_symbols (enc_dec_process.c:2574-:2669) + avg_nmv
// (:2556-:2568). The oracle: both structs are pattern-filled per element
// (left[k] = 1000 + k*7 % 29000, right[k] = 200 + k*11 % 29000), the call
// runs, and EVERY byte is then verified: touched elements equal the
// weighted average recomputed from the snapshot, untouched elements equal
// the snapshot. The family table is a second transcription of
// :2575-:2668 (offsets via offsetof, nsymbs/strides verbatim; the special
// AVG_CDF_STRIDE rows carry their explicit stride; the untouched families
// - intra_ext_tx_cdf[0]/[3], inter_ext_tx_cdf[0] - are asserted untouched).
namespace {
struct CdfFamily {
    std::size_t offset;
    std::size_t bytes;
    int stride;   // 0 = CDF_SIZE(nsymbs)
    int nsymbs;
};

std::vector<CdfFamily> makeFamilyTable() {
    std::vector<CdfFamily> t;
#define F(member, ns) t.push_back({offsetof(l18_picmgmt::FrameCtxCdfs, member), sizeof(l18_picmgmt::FrameCtxCdfs::member), 0, ns})
#define FSTR(member, ns, stride) t.push_back({offsetof(l18_picmgmt::FrameCtxCdfs, member), sizeof(l18_picmgmt::FrameCtxCdfs::member), stride, ns})
    F(txb_skip_cdf, 2);
    F(eob_extra_cdf, 2);
    F(dc_sign_cdf, 2);
    F(eob_flag_cdf16, 5);
    F(eob_flag_cdf32, 6);
    F(eob_flag_cdf64, 7);
    F(eob_flag_cdf128, 8);
    F(eob_flag_cdf256, 9);
    F(eob_flag_cdf512, 10);
    F(eob_flag_cdf1024, 11);
    F(coeff_base_eob_cdf, 3);
    F(coeff_base_cdf, 4);
    F(coeff_br_cdf, 4);
    F(newmv_cdf, 2);
    F(zeromv_cdf, 2);
    F(refmv_cdf, 2);
    F(drl_cdf, 2);
    F(inter_compound_mode_cdf, 8);
    F(compound_type_cdf, 2);
    F(wedge_idx_cdf, 16);
    F(interintra_cdf, 2);
    F(wedge_interintra_cdf, 2);
    F(interintra_mode_cdf, 5);
    F(motion_mode_cdf, 3);
    F(obmc_cdf, 2);
    F(palette_y_size_cdf, 7);
    F(palette_uv_size_cdf, 7);
    for (int j = 0; j < 7; ++j) {
        const std::size_t off = offsetof(l18_picmgmt::FrameCtxCdfs, palette_y_color_index_cdf) +
            j * sizeof(l18_picmgmt::FrameCtxCdfs::palette_y_color_index_cdf[0]);
        t.push_back({off, sizeof(l18_picmgmt::FrameCtxCdfs::palette_y_color_index_cdf[0]), 9, j + 2});
    }
    for (int j = 0; j < 7; ++j) {
        const std::size_t off = offsetof(l18_picmgmt::FrameCtxCdfs, palette_uv_color_index_cdf) +
            j * sizeof(l18_picmgmt::FrameCtxCdfs::palette_uv_color_index_cdf[0]);
        t.push_back({off, sizeof(l18_picmgmt::FrameCtxCdfs::palette_uv_color_index_cdf[0]), 9, j + 2});
    }
    F(palette_y_mode_cdf, 2);
    F(palette_uv_mode_cdf, 2);
    F(comp_inter_cdf, 2);
    F(single_ref_cdf, 2);
    F(comp_ref_type_cdf, 2);
    F(uni_comp_ref_cdf, 2);
    F(comp_ref_cdf, 2);
    F(comp_bwdref_cdf, 2);
    F(txfm_partition_cdf, 2);
    F(compound_index_cdf, 2);
    F(comp_group_idx_cdf, 2);
    F(skip_mode_cdfs, 2);
    F(skip_cdfs, 2);
    F(intra_inter_cdf, 2);
    F(intrabc_cdf, 2);
    F(seg.tree_cdf, 8);
    F(seg.pred_cdf, 2);
    F(seg.spatial_pred_seg_cdf, 8);
    F(filter_intra_cdfs, 2);
    F(filter_intra_mode_cdf, 5);
    F(switchable_restore_cdf, 3);
    F(wiener_restore_cdf, 2);
    F(sgrproj_restore_cdf, 2);
    F(y_mode_cdf, 13);
    {
        const std::size_t uvOff = offsetof(l18_picmgmt::FrameCtxCdfs, uv_mode_cdf);
        const std::size_t rowSz = sizeof(l18_picmgmt::FrameCtxCdfs::uv_mode_cdf[0]);
        t.push_back({uvOff, rowSz, 15, 13});               // uv_mode_cdf[0]
        t.push_back({uvOff + rowSz, rowSz, 15, 14});       // uv_mode_cdf[1]
    }
    for (int i = 0; i < 20; ++i) {
        const std::size_t off = offsetof(l18_picmgmt::FrameCtxCdfs, partition_cdf) +
            i * sizeof(l18_picmgmt::FrameCtxCdfs::partition_cdf[0]);
        const int ns = i < 4 ? 4 : (i < 16 ? 10 : 8);
        t.push_back({off, sizeof(l18_picmgmt::FrameCtxCdfs::partition_cdf[0]), 11, ns});
    }
    F(switchable_interp_cdf, 3);
    F(kf_y_cdf, 13);
    F(angle_delta_cdf, 7);
    {
        const std::size_t txOff = offsetof(l18_picmgmt::FrameCtxCdfs, tx_size_cdf);
        const std::size_t rowSz = sizeof(l18_picmgmt::FrameCtxCdfs::tx_size_cdf[0]);
        t.push_back({txOff, rowSz, 4, 2});                 // tx_size_cdf[0]
        t.push_back({txOff + rowSz, rowSz, 4, 3});         // [1]
        t.push_back({txOff + 2 * rowSz, rowSz, 4, 3});     // [2]
        t.push_back({txOff + 3 * rowSz, rowSz, 4, 3});     // [3]
    }
    F(delta_q_cdf, 4);
    F(delta_lf_cdf, 4);
    for (int i = 0; i < 4; ++i) {
        const std::size_t off = offsetof(l18_picmgmt::FrameCtxCdfs, delta_lf_multi_cdf) +
            i * sizeof(l18_picmgmt::FrameCtxCdfs::delta_lf_multi_cdf[0]);
        t.push_back({off, sizeof(l18_picmgmt::FrameCtxCdfs::delta_lf_multi_cdf[0]), 5, 4});
    }
    {
        const std::size_t itxOff = offsetof(l18_picmgmt::FrameCtxCdfs, intra_ext_tx_cdf);
        const std::size_t rowSz = sizeof(l18_picmgmt::FrameCtxCdfs::intra_ext_tx_cdf[0]);
        t.push_back({itxOff + rowSz, rowSz, 17, 7});       // intra_ext_tx_cdf[1]
        t.push_back({itxOff + 2 * rowSz, rowSz, 17, 5});   // [2]
    }
    {
        const std::size_t etxOff = offsetof(l18_picmgmt::FrameCtxCdfs, inter_ext_tx_cdf);
        const std::size_t rowSz = sizeof(l18_picmgmt::FrameCtxCdfs::inter_ext_tx_cdf[0]);
        t.push_back({etxOff + rowSz, rowSz, 17, 16});      // inter_ext_tx_cdf[1]
        t.push_back({etxOff + 2 * rowSz, rowSz, 17, 12});  // [2]
        t.push_back({etxOff + 3 * rowSz, rowSz, 17, 2});   // [3]
    }
    F(cfl_sign_cdf, 8);
    F(cfl_alpha_cdf, 16);
    // The nmv sub-families (avg_nmv), left and right.
    for (int which = 0; which < 2; ++which) {
        const std::size_t base = which == 0 ? offsetof(l18_picmgmt::FrameCtxCdfs, nmvc)
                                            : offsetof(l18_picmgmt::FrameCtxCdfs, ndvc);
        t.push_back({base + offsetof(l18_picmgmt::NmvContext, joints_cdf),
                     sizeof(l18_picmgmt::NmvContext::joints_cdf), 0, 4});
        for (int c = 0; c < 2; ++c) {
            const std::size_t comp = base + offsetof(l18_picmgmt::NmvContext, comps) +
                c * sizeof(l18_picmgmt::NmvComponent);
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, classes_cdf),
                         sizeof(l18_picmgmt::NmvComponent::classes_cdf), 0, 11});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, class0_fp_cdf),
                         sizeof(l18_picmgmt::NmvComponent::class0_fp_cdf), 0, 4});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, fp_cdf),
                         sizeof(l18_picmgmt::NmvComponent::fp_cdf), 0, 4});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, sign_cdf),
                         sizeof(l18_picmgmt::NmvComponent::sign_cdf), 0, 2});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, class0_hp_cdf),
                         sizeof(l18_picmgmt::NmvComponent::class0_hp_cdf), 0, 2});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, hp_cdf),
                         sizeof(l18_picmgmt::NmvComponent::hp_cdf), 0, 2});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, class0_cdf),
                         sizeof(l18_picmgmt::NmvComponent::class0_cdf), 0, 2});
            t.push_back({comp + offsetof(l18_picmgmt::NmvComponent, bits_cdf),
                         sizeof(l18_picmgmt::NmvComponent::bits_cdf), 0, 2});
        }
    }
#undef F
#undef FSTR
    return t;
}
} // namespace

// 1:1 target: UNIDIR_COMP_REFS (definitions.h:1409) = BWDREF_ALTREF_FRAMES + 1
// = 4. The enum also carries TOTAL_UNIDIR_COMP_REFS = 9 (definitions.h:1406),
// which is a different enumerator (all uni-directional pairs, signaled or
// implied); uni_comp_ref_cdf is [UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1]
// [CDF_SIZE(2)] = [3][3][3] (cabac_context_model.h:327).
TEST_CASE("encdec uni_comp_ref_cdf uses the reference UNIDIR_COMP_REFS dimension") {
    CHECK(l18_picmgmt::UNIDIR_COMP_REFS == 4);
    CHECK(l18_picmgmt::UNIDIR_COMP_REFS == l18_picmgmt::BWD_REFS + 1);
    CHECK(l18_picmgmt::UNI_COMP_REF_CONTEXTS == 3);
    CHECK(sizeof(l18_picmgmt::FrameCtxCdfs::uni_comp_ref_cdf) ==
          (std::size_t)3 * 3 * 3 * sizeof(l18_picmgmt::AomCdfProb));
}

TEST_CASE("encdec avgCdfSymbols averages every family and touches nothing else") {
    auto left = std::make_unique<l18_picmgmt::FrameCtxCdfs>();
    auto right = std::make_unique<l18_picmgmt::FrameCtxCdfs>();
    auto leftOrig = std::make_unique<l18_picmgmt::FrameCtxCdfs>();

    const std::size_t elems = sizeof(*left) / sizeof(AomCdfProb);
    AomCdfProb* lRaw = reinterpret_cast<AomCdfProb*>(left.get());
    AomCdfProb* rRaw = reinterpret_cast<AomCdfProb*>(right.get());
    AomCdfProb* oRaw = reinterpret_cast<AomCdfProb*>(leftOrig.get());
    for (std::size_t k = 0; k < elems; ++k) {
        lRaw[k] = (AomCdfProb)(1000 + (k * 7) % 29000);
        rRaw[k] = (AomCdfProb)(200 + (k * 11) % 29000);
        oRaw[k] = lRaw[k];
    }

    l18_picmgmt::avgCdfSymbols(left.get(), right.get(), 3, 1);

    const std::vector<CdfFamily> table = makeFamilyTable();
    std::vector<char> touched(elems, 0);
    int famIdx = -1;
    for (const CdfFamily& fam : table) {
        ++famIdx;
        const std::size_t base = fam.offset / sizeof(AomCdfProb);
        const int stride = fam.stride ? fam.stride : fam.nsymbs + 1;
        const int numCdfs = (int)(fam.bytes / sizeof(AomCdfProb)) / stride;
        for (int c = 0; c < numCdfs; ++c) {
            for (int j = 0; j <= fam.nsymbs; ++j) {
                const std::size_t k = base + (std::size_t)(c * stride + j);
                CHECK(k < elems);
                const int expect = (oRaw[k] * 3 + rRaw[k] * 1 + 2) / 4;
                if (lRaw[k] != (AomCdfProb)expect) {
                    MESSAGE("family " << famIdx << " cdf " << c << " sym " << j << " k " << k << " got " << lRaw[k]
                                      << " want " << expect);
                    // Dump the four tx_size row starts (port-written values).
                    const std::size_t txOff = offsetof(l18_picmgmt::FrameCtxCdfs, tx_size_cdf) / sizeof(AomCdfProb);
                    for (int row = 0; row < 4; ++row) {
                        const std::size_t kk = txOff + (std::size_t)row * 12;
                        MESSAGE("tx[" << row << "][0][0] k=" << kk << " port=" << lRaw[kk]
                                      << " origL=" << oRaw[kk] << " origR=" << rRaw[kk]
                                      << " want=" << (oRaw[kk] * 3 + rRaw[kk] * 1 + 2) / 4);
                    }
                    MESSAGE("elem2037 family start? seg=" << offsetof(l18_picmgmt::FrameCtxCdfs, seg)
                          << " seg/s=" << offsetof(l18_picmgmt::FrameCtxCdfs, seg) / 2
                          << " filter_intra=" << offsetof(l18_picmgmt::FrameCtxCdfs, filter_intra_cdfs) / 2
                          << " switch_restore=" << offsetof(l18_picmgmt::FrameCtxCdfs, switchable_restore_cdf) / 2
                          << " y_mode=" << offsetof(l18_picmgmt::FrameCtxCdfs, y_mode_cdf) / 2
                          << " uv_mode=" << offsetof(l18_picmgmt::FrameCtxCdfs, uv_mode_cdf) / 2
                          << " part=" << offsetof(l18_picmgmt::FrameCtxCdfs, partition_cdf) / 2
                          << " swi=" << offsetof(l18_picmgmt::FrameCtxCdfs, switchable_interp_cdf) / 2
                          << " kf=" << offsetof(l18_picmgmt::FrameCtxCdfs, kf_y_cdf) / 2
                          << " ang=" << offsetof(l18_picmgmt::FrameCtxCdfs, angle_delta_cdf) / 2
                          << " tx=" << offsetof(l18_picmgmt::FrameCtxCdfs, tx_size_cdf) / 2
                          << " dq=" << offsetof(l18_picmgmt::FrameCtxCdfs, delta_q_cdf) / 2
                          << " dlm=" << offsetof(l18_picmgmt::FrameCtxCdfs, delta_lf_multi_cdf) / 2
                          << " itx=" << offsetof(l18_picmgmt::FrameCtxCdfs, intra_ext_tx_cdf) / 2
                          << " etx=" << offsetof(l18_picmgmt::FrameCtxCdfs, inter_ext_tx_cdf) / 2);
                    REQUIRE(false);
                }
                touched[k] = 1;
            }
        }
    }
    // Untouched bytes keep the snapshot.
    for (std::size_t k = 0; k < elems; ++k) {
        if (!touched[k]) {
            CHECK(lRaw[k] == oRaw[k]);
        }
    }
    // Coverage: the touched set must cover the struct modulo the known
    // untouched regions: intra_ext_tx_cdf[0]/[3] (1768 B each) +
    // inter_ext_tx_cdf[0] (136 B) = 1836 elements, plus the AVG_CDF_STRIDE
    // counter slots (uv_mode 26, partition 32, tx_size[0] 3, palette 42,
    // delta_q/delta_lf 4). The exact floor is measured: 8084/10406 = 77.7%.
    // (The P2-12e UNIDIR_COMP_REFS 9 -> 4 fix shrinks uni_comp_ref_cdf from
    // 3*8*3 = 72 to 3*3*3 = 27 elements: touchedCount 8129 -> 8084, elems
    // 10451 -> 10406.)
    std::size_t touchedCount = 0;
    for (std::size_t k = 0; k < elems; ++k) {
        touchedCount += touched[k] ? 1 : 0;
    }
    CHECK(elems == 10406);
    CHECK(touchedCount == 8084);
}

// 1:1 target: the kernel_iter CDF-context selection (enc_dec_process.c:
// :2855-:2887): the pic-based fast path (slot 0 takes the frame context,
// the rest copy the previous); otherwise the availability cascade - the
// default frame context, the top-right copy (sb - picw + 1), the left copy
// (sb - 1), and the both-available 3:1 average.
TEST_CASE("encdec ecCtxSelect picks the four availability branches") {
    auto mdFrame = std::make_unique<l18_picmgmt::FrameCtxCdfs>();
    auto array = std::make_unique<l18_picmgmt::FrameCtxCdfs[]>(4);
    for (int i = 0; i < 4; ++i) {
        for (int k = 0; k < 64; ++k) {
            reinterpret_cast<AomCdfProb*>(&array[i])[k] = (AomCdfProb)(i * 1000 + k);
        }
    }
    // Mark the frame context with a distinct tail pattern.
    reinterpret_cast<AomCdfProb*>(mdFrame.get())[0] = 4242;

    l18_picmgmt::EcCtxSelectCarrier c{};
    c.md_frame_context = mdFrame.get();
    c.ec_ctx_array = array.get();
    c.pic_width_in_sb = 2;
    c.sb_size_log2 = 6;
    c.tile_info = {0, 0, 4};

    // Branch 1: pic-based with 1x1 segments: sb 0 takes the frame context.
    c.pic_based_rate_est = true;
    c.enc_dec_segment_row_count_array = 1;
    c.enc_dec_segment_col_count_array = 1;
    c.sb_index = 0;
    l18_picmgmt::ecCtxSelect(c);
    CHECK(reinterpret_cast<AomCdfProb&>(array[0]) == 4242);

    // sb 2 copies sb 1.
    c.sb_index = 2;
    l18_picmgmt::ecCtxSelect(c);
    CHECK(reinterpret_cast<AomCdfProb&>(array[2]) == reinterpret_cast<AomCdfProb&>(array[1]));

    // Branch 2: neither left nor top-right: the frame context.
    c.pic_based_rate_est = false;
    c.sb_index = 0;
    c.sb_origin_x = 0;
    c.sb_origin_y = 0;
    l18_picmgmt::ecCtxSelect(c);
    CHECK(reinterpret_cast<AomCdfProb&>(array[0]) == 4242);

    // Branch 3: !left_available, top-right available: copy sb - picw + 1.
    // sb_origin (128, 0): left = (128 >> 2) > 0 = TRUE... use origin (0, 64):
    // left = 0 > 0 false; top-right = (64 >> 2 > 0) && ((0 + 64) >> 2 < 4)
    // = true && false = false -> BOTH unavailable. Use origin (0, 128) with
    // mi_col_end 33: top-right = (128 >> 2 > 0) && (16 < 33) = true; left =
    // false -> the top-right branch.
    c.tile_info = {0, 0, 33};
    c.sb_origin_x = 0;
    c.sb_origin_y = 128;
    c.sb_index = 3;
    l18_picmgmt::ecCtxSelect(c);
    CHECK(reinterpret_cast<AomCdfProb&>(array[3]) ==
          reinterpret_cast<AomCdfProb&>(array[3 - 2 + 1])); // sb - picw + 1 = 2

    // Branch 4: left available, !top-right: copy sb - 1. origin (64, 0):
    // left = (64 >> 2) > 0 true; top-right = (0 >> 2 > 0) false.
    c.sb_origin_x = 64;
    c.sb_origin_y = 0;
    c.sb_index = 3;
    l18_picmgmt::ecCtxSelect(c);
    CHECK(reinterpret_cast<AomCdfProb&>(array[3]) == reinterpret_cast<AomCdfProb&>(array[2]));

    // Branch 5: both available: copy sb - 1 then the 3:1 average with
    // sb - picw + 1. picw 3 separates the sources: sb 3 -> left 2, tr 1.
    // array[2] currently equals array[1] (branch 1's copy); overwrite
    // array[2] so the 3:1 weighting is observable.
    for (int k = 0; k < 64; ++k) {
        reinterpret_cast<AomCdfProb*>(&array[2])[k] = (AomCdfProb)(9000 + k);
    }
    c.pic_width_in_sb = 3;
    c.sb_origin_x = 64;
    c.sb_origin_y = 128;
    c.sb_index = 3;
    l18_picmgmt::ecCtxSelect(c);
    for (int k = 0; k < 64; ++k) {
        const AomCdfProb left = reinterpret_cast<AomCdfProb*>(&array[2])[k];
        const AomCdfProb tr = reinterpret_cast<AomCdfProb*>(&array[1])[k];
        const AomCdfProb expect = (AomCdfProb)(((int)left * 3 + (int)tr * 1 + 2) / 4);
        CHECK(reinterpret_cast<AomCdfProb*>(&array[3])[k] == expect);
    }
}



// 1:1 target: the start-array walk (enc_dec_segments.c:84-105). For every SB
// (x, y): band = BAND_INDEX(x, y, segment_band_count, sb_band_count), row =
// ROW_INDEX(y, segment_row_count, sb_row_count), segment =
// SEGMENT_INDEX(row, band, segment_band_count); valid_sb_count[segment]++
// and x/y_start hold the FIRST (min-diagonal-order) x/y seen. The arrays are
// pre-set to (uint16_t)-1 by the memset -1 quirk (:86-:87).
//
// Independent oracle: the walk recomputed from the geometry, transcribed a
// second time from the macro definitions above (band/row/segment formulas),
// poisoning the outputs before the call.
TEST_CASE("encdec segmentsInit fills valid_sb_count and the start arrays") {
    // 4x3 SB picture, 2 segment rows x 2 segment cols -> bands 3, ttl 6.
    const std::uint32_t pic_w = 4, pic_h = 3, seg_col = 2, seg_row = 2;
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, seg_col, seg_row) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, seg_col, seg_row, pic_w, pic_h);
    const std::uint32_t bands = seg.segment_band_count;

    std::vector<std::uint16_t> exp_valid(bands * seg.segment_row_count, 0);
    std::vector<std::uint16_t> exp_x(exp_valid.size(), 0xFFFF);
    std::vector<std::uint16_t> exp_y(exp_valid.size(), 0xFFFF);
    for (std::uint32_t y = 0; y < pic_h; ++y) {
        for (std::uint32_t x = 0; x < pic_w; ++x) {
            const std::uint32_t band = bandIndex(x, y, seg.segment_band_count, seg.sb_band_count);
            const std::uint32_t row = rowIndex(y, seg.segment_row_count, seg.sb_row_count);
            const std::uint32_t idx = segmentIndex(row, band, seg.segment_band_count);
            ++exp_valid[idx];
            if (exp_x[idx] == 0xFFFF) {
                exp_x[idx] = static_cast<std::uint16_t>(x);
            }
            if (exp_y[idx] == 0xFFFF) {
                exp_y[idx] = static_cast<std::uint16_t>(y);
            }
        }
    }

    for (std::uint32_t i = 0; i < exp_valid.size(); ++i) {
        CHECK(seg.valid_sb_count_array[i] == exp_valid[i]);
        CHECK(seg.x_start_array[i] == exp_x[i]);
        CHECK(seg.y_start_array[i] == exp_y[i]);
    }
    l18_picmgmt::segmentsDctor(&seg);
}

// 1:1 target: the row-based controls (enc_dec_segments.c:107-123). Per row:
//   y = ((row * sb_row_count) + (segment_row_count - 1)) / segment_row_count
//   y_last = (((row+1) * sb_row_count) + (segment_row_count - 1)) /
//            segment_row_count - 1
//   starting = SEGMENT_INDEX(row, BAND_INDEX(0, y, ...))
//   ending   = SEGMENT_INDEX(row, BAND_INDEX(pic_width_sb - 1, y_last, ...))
//   current  = starting
TEST_CASE("encdec segmentsInit derives the per-row segment controls") {
    const std::uint32_t pic_w = 5, pic_h = 7, seg_col = 3, seg_row = 3;
    l18_picmgmt::EncDecSegments seg;
    std::memset(&seg, 0, sizeof(seg));
    CHECK(l18_picmgmt::segmentsCtor(&seg, seg_col, seg_row) == l18_picmgmt::EB_ErrorNone);
    l18_picmgmt::segmentsInit(&seg, seg_col, seg_row, pic_w, pic_h);

    // Independent oracle: recompute per row from the macro formulas.
    const std::uint32_t bands = seg.segment_band_count;
    const std::uint32_t sb_bands = seg.sb_band_count;
    for (std::uint32_t row = 0; row < seg.segment_row_count; ++row) {
        const std::uint32_t y =
            ((row * seg.sb_row_count) + (seg.segment_row_count - 1)) / seg.segment_row_count;
        const std::uint32_t y_last =
            ((((row + 1) * seg.sb_row_count) + (seg.segment_row_count - 1)) / seg.segment_row_count) - 1;
        const std::uint32_t start_band = bandIndex(0, y, bands, sb_bands);
        const std::uint32_t end_band = bandIndex(pic_w - 1, y_last, bands, sb_bands);
        CHECK(seg.row_array[row].starting_seg_index == segmentIndex(row, start_band, bands));
        CHECK(seg.row_array[row].ending_seg_index == segmentIndex(row, end_band, bands));
        CHECK(seg.row_array[row].current_seg_index == seg.row_array[row].starting_seg_index);
    }
    // Sanity against a second hand transcription for the middle row (row 1):
    // y = (7 + 2) / 3 = 3, y_last = (2*7 + 2) / 3 - 1 = 16/3 - 1 = 4,
    // sb_band_count = 11.
    CHECK(seg.row_array[1].starting_seg_index ==
          segmentIndex(1, bandIndex(0, 3, bands, sb_bands), bands));
    CHECK(seg.row_array[1].ending_seg_index ==
          segmentIndex(1, bandIndex(4, 4, bands, sb_bands), bands));
    l18_picmgmt::segmentsDctor(&seg);
}
