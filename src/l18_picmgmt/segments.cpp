// SEG1: enc_dec_segments.c port. See segments.h for the span map.
#include "segments.h"

#include <cstddef>

namespace l18_picmgmt {

void segInit(SegCarrier* segmentsPtr, std::uint32_t segColCount, std::uint32_t segRowCount, std::uint32_t picWidthSb,
             std::uint32_t picHeightSb) {
    segColCount = (segColCount < picWidthSb) ? segColCount : picWidthSb;                       // :73
    segRowCount = (segRowCount < picHeightSb) ? segRowCount : picHeightSb;                     // :74
    segRowCount = (segRowCount < segmentsPtr->segmentMaxRowCount) ? segRowCount                 // :75-:76
                                                                  : segmentsPtr->segmentMaxRowCount;

    segmentsPtr->sbRowCount = picHeightSb;                                                     // :78
    segmentsPtr->sbBandCount = bandTotalCount(picHeightSb, picWidthSb);                        // :79
    segmentsPtr->segmentRowCount = segRowCount;                                                // :80
    segmentsPtr->segmentBandCount = bandTotalCount(segRowCount, segColCount);                  // :81
    segmentsPtr->segmentTtlCount = segmentsPtr->segmentRowCount * segmentsPtr->segmentBandCount; // :82

    // EB_MEMSET x_start/y_start to -1 (0xFFFF in uint16) and valid_sb to 0
    // (:85-:87).
    for (std::size_t i = 0; i < segmentsPtr->segmentTtlCount; ++i) {
        segmentsPtr->validSbCountArray[i] = 0;
        segmentsPtr->xStartArray[i] = 0xFFFF;
        segmentsPtr->yStartArray[i] = 0xFFFF;
    }

    // Per-SB input availability & start arrays (:90-:105).
    for (unsigned y = 0; y < picHeightSb; ++y) {
        for (unsigned x = 0; x < picWidthSb; ++x) {
            unsigned bandIndex_ = bandIndex(x, y, segmentsPtr->segmentBandCount, segmentsPtr->sbBandCount);
            unsigned rowIndex_ = rowIndex(y, segmentsPtr->segmentRowCount, segmentsPtr->sbRowCount);
            unsigned segmentIndex_ = segmentIndex(rowIndex_, bandIndex_, segmentsPtr->segmentBandCount);

            ++segmentsPtr->validSbCountArray[segmentIndex_];
            segmentsPtr->xStartArray[segmentIndex_] = (segmentsPtr->xStartArray[segmentIndex_] == (std::uint16_t)-1)
                ? (std::uint16_t)x
                : segmentsPtr->xStartArray[segmentIndex_];
            segmentsPtr->yStartArray[segmentIndex_] = (segmentsPtr->yStartArray[segmentIndex_] == (std::uint16_t)-1)
                ? (std::uint16_t)y
                : segmentsPtr->yStartArray[segmentIndex_];
        }
    }

    // Row-based controls (:108-:123).
    for (unsigned rowIndex_ = 0; rowIndex_ < segmentsPtr->segmentRowCount; ++rowIndex_) {
        unsigned y = ((rowIndex_ * segmentsPtr->sbRowCount) + (segmentsPtr->segmentRowCount - 1)) /
            segmentsPtr->segmentRowCount;
        unsigned yLast = ((((rowIndex_ + 1) * segmentsPtr->sbRowCount) + (segmentsPtr->segmentRowCount - 1)) /
                             segmentsPtr->segmentRowCount) -
            1;
        unsigned bandIndex_ = bandIndex(0, y, segmentsPtr->segmentBandCount, segmentsPtr->sbBandCount);

        segmentsPtr->rowArray[rowIndex_].startingSegIndex = (std::uint16_t)segmentIndex(
            rowIndex_, bandIndex_, segmentsPtr->segmentBandCount);
        bandIndex_ = bandIndex(picWidthSb - 1, yLast, segmentsPtr->segmentBandCount, segmentsPtr->sbBandCount);
        segmentsPtr->rowArray[rowIndex_].endingSegIndex = (std::uint16_t)segmentIndex(
            rowIndex_, bandIndex_, segmentsPtr->segmentBandCount);
        segmentsPtr->rowArray[rowIndex_].currentSegIndex = segmentsPtr->rowArray[rowIndex_].startingSegIndex;
    }

    // Per-segment dependency map (:126-:145).
    for (std::size_t i = 0; i < segmentsPtr->segmentTtlCount; ++i) {
        segmentsPtr->depMap[i] = 0;
    }
    for (unsigned rowIndex_ = 0; rowIndex_ < segmentsPtr->segmentRowCount; ++rowIndex_) {
        for (unsigned segmentIndex_ = segmentsPtr->rowArray[rowIndex_].startingSegIndex;
             segmentIndex_ <= segmentsPtr->rowArray[rowIndex_].endingSegIndex;
             ++segmentIndex_) {
            if (segmentsPtr->validSbCountArray[segmentIndex_]) {
                if (segmentIndex_ < segmentsPtr->rowArray[rowIndex_].endingSegIndex) {
                    ++segmentsPtr->depMap[segmentIndex_ + 1];
                }
                if (rowIndex_ < segmentsPtr->segmentRowCount - 1 &&
                    segmentIndex_ + segmentsPtr->segmentBandCount >=
                        segmentsPtr->rowArray[rowIndex_ + 1].startingSegIndex) {
                    ++segmentsPtr->depMap[segmentIndex_ + segmentsPtr->segmentBandCount];
                }
            }
        }
    }
}

} // namespace l18_picmgmt
