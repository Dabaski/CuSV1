#include <doctest.h>

#include <cstdlib>
#include <cstring>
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
