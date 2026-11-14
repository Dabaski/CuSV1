// SEG1: the enc_dec_segments.c slot assignment.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_dec_segments.c,
// enc_dec_segments.h. The BAND/ROW/SEGMENT index macros (enc_dec_segments.h:
// 31-36) and the init walk (:71-148) are 1:1; the ctor's EB_MALLOC_ARRAY /
// EB_CREATE_MUTEX shells (:36-69) and the dctor's EB_DESTROY_MUTEX bodies
// (:17-34) are PARKED (the allocation/OS walls): the carrier holds
// std::vector arrays and the caller sizes them (named deviation, the A10P
// "standard heap" precedent). The A10P picmgmt.h carrier pattern applies.
#pragma once

#include <cstdint>
#include <vector>

namespace l18_picmgmt {

// EncDecSegSegmentRow (enc_dec_segments.h:46-51); the assignment_mutex is
// parked (the row assignment critical section lives in enc_dec_process.c).
struct SegSegmentRow {
    std::uint16_t startingSegIndex;
    std::uint16_t endingSegIndex;
    std::uint16_t currentSegIndex;
};

// EncDecSegments (enc_dec_segments.h:56-74), minimal carry: the fields the
// init walk writes or reads. The dep_map's update_mutex and the dctor/
// ctor pointers are parked.
struct SegCarrier {
    std::vector<std::uint16_t> xStartArray;
    std::vector<std::uint16_t> yStartArray;
    std::vector<std::uint16_t> validSbCountArray;
    std::vector<std::uint8_t> depMap;
    std::vector<SegSegmentRow> rowArray;

    std::uint32_t segmentBandCount;
    std::uint32_t segmentRowCount;
    std::uint32_t segmentTtlCount;
    std::uint32_t sbBandCount;
    std::uint32_t sbRowCount;

    std::uint32_t segmentMaxBandCount;
    std::uint32_t segmentMaxRowCount;
    std::uint32_t segmentMaxTotalCount;
};

// BAND_TOTAL_COUNT (enc_dec_segments.h:31).
constexpr std::uint32_t bandTotalCount(std::uint32_t sbRowCount, std::uint32_t sbColTotalCount) {
    return sbRowCount + sbColTotalCount - 1;
}
// ROW_INDEX (:32-:33).
constexpr std::uint32_t rowIndex(std::uint32_t ySbIndex, std::uint32_t segmentRowCount, std::uint32_t sbRowTotalCount) {
    return ySbIndex * segmentRowCount / sbRowTotalCount;
}
// BAND_INDEX (:34-:35).
constexpr std::uint32_t bandIndex(std::uint32_t xSbIndex, std::uint32_t ySbIndex, std::uint32_t segmentBandCount,
                                  std::uint32_t sbBandTotalCount) {
    return (xSbIndex + ySbIndex) * segmentBandCount / sbBandTotalCount;
}
// SEGMENT_INDEX (:36).
constexpr std::uint32_t segmentIndex(std::uint32_t rowIndex_, std::uint32_t bandIndex_, std::uint32_t segmentBandCount) {
    return rowIndex_ * segmentBandCount + bandIndex_;
}

// svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-148): the clamping
// ladder (:73-:76), the scalar counts (:78-:82), the poison-reset
// (EB_MEMSET -1 = 0xFFFF for the uint16 start arrays :86-:87), the per-SB
// slot accumulation (:90-:105), the per-row controls (:108-:123) and the
// per-segment dependency map (:126-:145). The caller must size the carrier
// arrays to segment_max_total_count (the ctor's job, parked).
void segInit(SegCarrier* segmentsPtr, std::uint32_t segColCount, std::uint32_t segRowCount, std::uint32_t picWidthSb,
             std::uint32_t picHeightSb);

} // namespace l18_picmgmt
