// l18_picmgmt - the enc_dec_segments.c + enc_dec_tasks.c/.h +
// enc_dec_results.c/.h families (A10Q).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_dec_segments.c,
// enc_dec_segments.h, enc_dec_tasks.c, enc_dec_results.c. Struct-free carrier
// pattern (the A10P picmgmt.h precedent): the reference pokes EncDecSegments /
// EncDecTasks / EncDecResults directly; the carriers below hold the verbatim
// field sets. No reference headers.
#pragma once

#include <cstddef>
#include <cstdint>

#include "picmgmt.h"

namespace l18_picmgmt {

// ---------------------------------------------------------------------------
// enc_dec_segments.h defines + index macros (verbatim).
// ---------------------------------------------------------------------------

// ENCDEC_SEGMENTS_MAX_COL_COUNT / _MAX_ROW_COUNT (enc_dec_segments.h:24-25).
constexpr std::uint32_t encdecSegmentsMaxColCount = 60;
constexpr std::uint32_t encdecSegmentsMaxRowCount = 37;
// _MAX_BAND_COUNT (:26) = 60 + 37 (unparenthesized macro; kept verbatim
// semantics - addition binds left of the surrounding arithmetic the same way
// the reference's users spell it).
constexpr std::uint32_t encdecSegmentsMaxBandCount = 60 + 37;

// BAND_TOTAL_COUNT (enc_dec_segments.h:31) = rows + cols - 1.
constexpr std::uint32_t bandTotalCount(std::uint32_t sb_row_total_count, std::uint32_t sb_col_total_count) {
    return (sb_row_total_count) + (sb_col_total_count) - 1;
}
// ROW_INDEX (enc_dec_segments.h:32-33).
constexpr std::uint32_t rowIndex(std::uint32_t y_sb_index, std::uint32_t segment_row_count,
                                 std::uint32_t sb_row_total_count) {
    return (((y_sb_index) * (segment_row_count)) / (sb_row_total_count));
}
// BAND_INDEX (enc_dec_segments.h:34-35).
constexpr std::uint32_t bandIndex(std::uint32_t x_sb_index, std::uint32_t y_sb_index,
                                  std::uint32_t segment_band_count, std::uint32_t sb_band_total_count) {
    return ((((x_sb_index) + (y_sb_index)) * (segment_band_count)) / (sb_band_total_count));
}
// SEGMENT_INDEX (enc_dec_segments.h:36).
constexpr std::uint32_t segmentIndex(std::uint32_t row_index, std::uint32_t band_index,
                                     std::uint32_t segment_band_count) {
    return (((row_index) * (segment_band_count)) + (band_index));
}

// EncDecSegDependencyMap (enc_dec_segments.h:41-44), verbatim fields.
struct EncDecSegDependencyMap {
    std::uint8_t* dependency_map;
    EbHandle update_mutex;
};

// EncDecSegSegmentRow (enc_dec_segments.h:46-51), verbatim fields.
struct EncDecSegSegmentRow {
    std::uint16_t starting_seg_index;
    std::uint16_t ending_seg_index;
    std::uint16_t current_seg_index;
    EbHandle assignment_mutex;
};

// EncDecSegments (enc_dec_segments.h:56-74), verbatim fields. The dctor
// pointer is not carried (the object-lifecycle shell is parked, the A10P
// precedent).
struct EncDecSegments {
    EncDecSegDependencyMap dep_map;
    EncDecSegSegmentRow* row_array;

    std::uint16_t* x_start_array;
    std::uint16_t* y_start_array;
    std::uint16_t* valid_sb_count_array;

    std::uint32_t segment_band_count;
    std::uint32_t segment_row_count;
    std::uint32_t segment_ttl_count;
    std::uint32_t sb_band_count;
    std::uint32_t sb_row_count;

    std::uint32_t segment_max_band_count;
    std::uint32_t segment_max_row_count;
    std::uint32_t segment_max_total_count;
};

// ---------------------------------------------------------------------------
// enc_dec_tasks.h defines + carriers.
// ---------------------------------------------------------------------------

// ENCDEC_TASKS_MDC_INPUT / _ENCDEC_INPUT / _CONTINUE / _SUPERRES_INPUT
// (enc_dec_tasks.h:21-24, verbatim values).
constexpr std::uint32_t ENCDEC_TASKS_MDC_INPUT = 0;
constexpr std::uint32_t ENCDEC_TASKS_ENCDEC_INPUT = 1;
constexpr std::uint32_t ENCDEC_TASKS_CONTINUE = 2;
constexpr std::uint32_t ENCDEC_TASKS_SUPERRES_INPUT = 3;

// EncDecTasks (enc_dec_tasks.h:29-35), verbatim fields. The dctor pointer is
// not carried (the object-lifecycle shell is parked).
struct EncDecTasks {
    void* pcs_wrapper;
    std::uint32_t input_type;
    std::int16_t enc_dec_segment_row;
    std::uint16_t tile_group_index;
};

// svt_aom_enc_dec_segments_ctor (enc_dec_segments.c:36-69). The reference's
// EB_MALLOC_ARRAY is the standard heap here (named deviation, the A10P
// segmentationMapCtor precedent); the mutexes are the real svt_threads
// createMutex (the landed :405-:470 quartet).
EbErrorType segmentsCtor(EncDecSegments* segments_ptr, std::uint32_t segment_col_count,
                         std::uint32_t segment_row_count);
void segmentsDctor(EncDecSegments* segments_ptr);

// svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-148).
void segmentsInit(EncDecSegments* segments_ptr, std::uint32_t segColCount, std::uint32_t segRowCount,
                  std::uint32_t pic_width_sb, std::uint32_t pic_height_sb);

// assign_enc_dec_segments (enc_dec_process.c:248-346): the segment-assignment
// state machine. The mutexes are the real svt_threads blockOnMutex/
// releaseMutex; the feedback fifo (svt_get_empty_object + EncDecTasks fill +
// svt_post_full_object, :329-:337) is threaded as the EncDecFeedbackSink
// hook (named deviation: the EbObjectWrapper pool wall) - the port fills a
// local EncDecTasks and hands it to the sink exactly as the reference fills
// the pooled object.
struct EncDecFeedbackSink {
    void* userData;
    void (*post)(void* userData, const EncDecTasks& feedbackTask);
};
bool assignEncDecSegments(EncDecSegments* segmentPtr, std::uint16_t* segmentInOutIndex, EncDecTasks* taskPtr,
                          const EncDecFeedbackSink& srmFifo);

// The kernel_iter segment-walk head (enc_dec_process.c:2812-:2821), as a
// named out-struct.
struct SegWalkRange {
    std::uint32_t xSbStart;
    std::uint32_t ySbStart;
    std::uint32_t sbStartIndex;
    std::uint32_t sbSegmentCount;
    std::uint32_t segmentBandSize;
};
void segmentWalkRange(const EncDecSegments* segments_ptr, std::uint32_t segment_index,
                      std::uint32_t tile_group_width_in_sb, SegWalkRange* out);



} // namespace l18_picmgmt
