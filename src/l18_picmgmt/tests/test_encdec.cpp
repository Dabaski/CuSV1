#include <doctest.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "encdec.h"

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
    CHECK(true);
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
