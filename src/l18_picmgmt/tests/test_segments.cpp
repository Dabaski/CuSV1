// SEG1: the enc_dec_segments.c slot-assignment port.
// 1:1 target: svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-148).
// The dependency-map / start-array / row-control arithmetic over a
// poison-filled carrier; the ctor's EB_MALLOC/EB_CREATE_MUTEX shells and the
// dctor's EB_DESTROY_MUTEX bodies are parked (named in segments.h).
#include <doctest.h>

#include <vector>

#include "segments.h"

namespace {

// The reference macros, transcribed test-side (enc_dec_segments.h:31-36) as
// the INDEPENDENT oracle: plain functions, differently factored from the
// port's constexpr forms.
unsigned oBandTotal(unsigned sbRows, unsigned sbCols) {
    return sbRows + sbCols - 1;
}
unsigned oRowIndex(unsigned y, unsigned segRows, unsigned sbRows) {
    return y * segRows / sbRows;
}
unsigned oBandIndex(unsigned x, unsigned y, unsigned segBands, unsigned sbBands) {
    return (x + y) * segBands / sbBands;
}
unsigned oSegmentIndex(unsigned row, unsigned band, unsigned segBands) {
    return row * segBands + band;
}

// An independent second transcription of enc_dec_segments.c:71-148: the
// oracle walks the same algorithm with its own array bookkeeping and returns
// the flat expected state for the (w,h,colCount,rowCount,maxRowCount) config.
struct SegExpect {
    unsigned sbRowCount;
    unsigned sbBandCount;
    unsigned segRowCount;
    unsigned segBandCount;
    unsigned segTtlCount;
    std::vector<unsigned short> xStart, yStart, validSb, depMap;
    std::vector<unsigned short> rowStart, rowEnd, rowCur;
};

SegExpect oSegInit(unsigned colCount, unsigned rowCount, unsigned maxRowCount, unsigned w, unsigned h) {
    SegExpect e;
    unsigned segCol = colCount < w ? colCount : w;
    unsigned segRow = rowCount < h ? rowCount : h;
    segRow = segRow < maxRowCount ? segRow : maxRowCount;

    e.sbRowCount = h;
    e.sbBandCount = oBandTotal(h, w);
    e.segRowCount = segRow;
    e.segBandCount = oBandTotal(segRow, segCol);
    e.segTtlCount = e.segRowCount * e.segBandCount;

    e.xStart.assign(e.segTtlCount, 0xFFFF);
    e.yStart.assign(e.segTtlCount, 0xFFFF);
    e.validSb.assign(e.segTtlCount, 0);
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            unsigned band = oBandIndex(x, y, e.segBandCount, e.sbBandCount);
            unsigned row = oRowIndex(y, e.segRowCount, e.sbRowCount);
            unsigned seg = oSegmentIndex(row, band, e.segBandCount);
            ++e.validSb[seg];
            if (e.xStart[seg] == 0xFFFF) {
                e.xStart[seg] = (unsigned short)x;
            }
            if (e.yStart[seg] == 0xFFFF) {
                e.yStart[seg] = (unsigned short)y;
            }
        }
    }

    e.rowStart.assign(maxRowCount, 0);
    e.rowEnd.assign(maxRowCount, 0);
    e.rowCur.assign(maxRowCount, 0);
    for (unsigned r = 0; r < segRow; ++r) {
        unsigned y = (r * e.sbRowCount + (e.segRowCount - 1)) / e.segRowCount;
        unsigned yLast = ((r + 1) * e.sbRowCount + (e.segRowCount - 1)) / e.segRowCount - 1;
        unsigned band = oBandIndex(0, y, e.segBandCount, e.sbBandCount);
        e.rowStart[r] = (unsigned short)oSegmentIndex(r, band, e.segBandCount);
        band = oBandIndex(w - 1, yLast, e.segBandCount, e.sbBandCount);
        e.rowEnd[r] = (unsigned short)oSegmentIndex(r, band, e.segBandCount);
        e.rowCur[r] = e.rowStart[r];
    }

    e.depMap.assign(e.segTtlCount, 0);
    for (unsigned r = 0; r < segRow; ++r) {
        for (unsigned s = e.rowStart[r]; s <= e.rowEnd[r]; ++s) {
            if (e.validSb[s]) {
                if (s < e.rowEnd[r]) {
                    ++e.depMap[s + 1];
                }
                if (r < e.segRowCount - 1 &&
                    s + e.segBandCount >= e.rowStart[r + 1]) {
                    ++e.depMap[s + e.segBandCount];
                }
            }
        }
    }
    return e;
}

l18_picmgmt::SegCarrier makeCarrier(unsigned maxRow, unsigned maxBand, const std::vector<unsigned short>& x,
                                     const std::vector<unsigned short>& y, const std::vector<unsigned short>& v,
                                     const std::vector<unsigned char>& dep) {
    l18_picmgmt::SegCarrier c;
    c.segmentMaxRowCount = maxRow;
    c.segmentMaxBandCount = maxBand;
    c.segmentMaxTotalCount = maxRow * maxBand;
    c.xStartArray = x;
    c.yStartArray = y;
    c.validSbCountArray = v;
    c.depMap = dep;
    c.rowArray.assign(maxRow, {});
    return c;
}

} // namespace

// The scalar counts and the clamping ladder (enc_dec_segments.c:73-82).
TEST_CASE("segInit clamps and derives the band/row/ttl counts") {
    // Ctor shell parked: the caller sizes the arrays to max_row * max_band.
    l18_picmgmt::SegCarrier c = makeCarrier(8, 16, std::vector<unsigned short>(128, 0xABCD),
                                            std::vector<unsigned short>(128, 0xABCD),
                                            std::vector<unsigned short>(128, 0xABCD),
                                            std::vector<unsigned char>(128, 0xAB));
    l18_picmgmt::segInit(&c, 4, 6, 8, 8);
    CHECK(c.sbRowCount == 8);
    CHECK(c.sbBandCount == 15);   // 8 + 8 - 1
    CHECK(c.segmentRowCount == 6);
    CHECK(c.segmentBandCount == 9); // 6 + 4 - 1
    CHECK(c.segmentTtlCount == 54); // 6 * 9
}

// Exhaustive enumeration over the config grid against the independent
// transcription: every (w,h,col,row) combination, arrays poison-filled
// before the call so a non-written slot cannot hide.
TEST_CASE("segInit matches the independent oracle over the enumerated grid") {
    const std::vector<unsigned> kCols = {1, 2, 3, 4, 7, 8};
    const std::vector<unsigned> kRows = {1, 2, 3, 4, 7, 8};
    for (unsigned w = 1; w <= 8; ++w) {
        for (unsigned h = 1; h <= 8; ++h) {
            for (unsigned col : kCols) {
                for (unsigned row : kRows) {
                    // The ctor sizes (maxRow = row, maxBand = row + col).
                    SegExpect e = oSegInit(col, row, row, w, h);

                    std::vector<unsigned short> x(row * (row + col), 0xABCD);
                    std::vector<unsigned short> y(x.size(), 0xABCD);
                    std::vector<unsigned short> v(x.size(), 0xABCD);
                    std::vector<unsigned char> d(x.size(), 0xAB);
                    l18_picmgmt::SegCarrier c = makeCarrier(row, row + col, x, y, v, d);
                    l18_picmgmt::segInit(&c, col, row, w, h);

                    CHECK(c.sbRowCount == e.sbRowCount);
                    CHECK(c.sbBandCount == e.sbBandCount);
                    CHECK(c.segmentRowCount == e.segRowCount);
                    CHECK(c.segmentBandCount == e.segBandCount);
                    CHECK(c.segmentTtlCount == e.segTtlCount);
                    REQUIRE(c.xStartArray.size() >= e.segTtlCount);
                    for (unsigned i = 0; i < e.segTtlCount; ++i) {
                        CHECK(c.xStartArray[i] == e.xStart[i]);
                        CHECK(c.yStartArray[i] == e.yStart[i]);
                        CHECK(c.validSbCountArray[i] == e.validSb[i]);
                        CHECK(c.depMap[i] == e.depMap[i]);
                    }
                    for (unsigned r = 0; r < e.segRowCount; ++r) {
                        CHECK(c.rowArray[r].startingSegIndex == e.rowStart[r]);
                        CHECK(c.rowArray[r].endingSegIndex == e.rowEnd[r]);
                        CHECK(c.rowArray[r].currentSegIndex == e.rowCur[r]);
                    }
                }
            }
        }
    }
}

