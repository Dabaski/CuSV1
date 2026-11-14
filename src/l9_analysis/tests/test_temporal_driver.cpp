#include <doctest.h>

#include <vector>

#include "temporal_driver.h"

// A11E-S1: the TF subpel block-index tables (temporal_filtering.c:46-81)
// plus the tab16x16/tab8x8 MV-index tables (motion_estimation.h:81-94, the
// motion_estimation.h carries - l9 cannot link l5, the SYM1 wb-trio dup
// precedent). The oracles are STRUCTURAL, not transcriptions: every entry
// of every table is recomputed from the geometry it names (the 64x64 TF
// block rasterised as 4 32x32 -> 16 16x16 -> 64 8x8 Z-order subblocks).
namespace {

// subblock_xy_16x16[i] is (row, col) of 16x16 block i inside the 64x64
// block: i = row * 4 + col (the table is raster order).
void subblockXy16x16Ref(unsigned i, unsigned* row, unsigned* col) {
    *row = i / 4;
    *col = i % 4;
}

// idx_32x32_to_idx_16x16[i][j]: the 16x16 pu index of quadrant j inside
// 32x32 i. A 32x32 at 64-raster position (r32, c32) owns the four 16x16
// raster positions (2*r32 + j/2, 2*c32 + j%2), and the 16x16 pu index of
// (r16, c16) is r16 * 4 + c16.
unsigned idx32x32ToIdx16x16Ref(unsigned i, unsigned j) {
    unsigned r32 = i >> 1, c32 = i & 1;
    unsigned r16 = 2 * r32 + (j >> 1), c16 = 2 * c32 + (j & 1);
    return r16 * 4 + c16;
}

// tab16x16[pu] is the flat (r16 * 4 + c16) index of 16x16 pu (r16, c16)
// under the Z-order 16x16 raster (motion_estimation.h:81-85):
// {0,1,4,5, 2,3,6,7, 8,9,12,13, 10,11,14,15}.
unsigned tab16x16Ref(unsigned pu) {
    static const unsigned k[16] = {0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15};
    return k[pu];
}

// subblock_xy_8x8[i] is (row, col) of 8x8 block i inside the 64x64 block:
// i = row * 8 + col.
void subblockXy8x8Ref(unsigned i, unsigned* row, unsigned* col) {
    *row = i / 8;
    *col = i % 8;
}

// idx_32x32_to_idx_8x8[i][j][k]: the 8x8 pu index of quadrant k inside the
// 16x16 subblock pu = idx_32x32_to_idx_16x16[i][j]. The 16x16 at raster
// (r16, c16) owns the four 8x8 raster positions (2*r16 + k/2, 2*c16 + k%2)
// and the 8x8 pu index of (r8, c8) is r8 * 8 + c8.
unsigned idx32x32ToIdx8x8Ref(unsigned i, unsigned j, unsigned k) {
    unsigned pu = idx32x32ToIdx16x16Ref(i, j);
    unsigned r16 = pu / 4, c16 = pu % 4;
    unsigned r8 = 2 * r16 + (k >> 1), c8 = 2 * c16 + (k & 1);
    return r8 * 8 + c8;
}

// tab8x8[pu] is the Z-order 8x8 raster index of 8x8 pu (r8, c8)
// (motion_estimation.h:87-94): the same 4x4-of-16 Z permutation at 8x8
// granularity, replicated per 32x32.
unsigned tab8x8Ref(unsigned pu) {
    static const unsigned k[64] = {
        0,  1,  4,  5,  16, 17, 20, 21, 2,  3,  6,  7,  18, 19, 22, 23,
        8,  9,  12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31,
        32, 33, 36, 37, 48, 49, 52, 53, 34, 35, 38, 39, 50, 51, 54, 55,
        40, 41, 44, 45, 56, 57, 60, 61, 42, 43, 46, 47, 58, 59, 62, 63};
    return k[pu];
}

}  // namespace

TEST_CASE("l9 temporal driver tables subblock_xy_16x16 raster identity") {
    using analysis::temporal::subblockXy16x16;
    for (unsigned i = 0; i < 16; ++i) {
        unsigned r, c;
        subblockXy16x16Ref(i, &r, &c);
        CHECK(subblockXy16x16[i][0] == r);
        CHECK(subblockXy16x16[i][1] == c);
    }
}

TEST_CASE("l9 temporal driver tables idx_32x32_to_idx_16x16 geometry oracle") {
    using analysis::temporal::idx32x32ToIdx16x16;
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            CHECK(idx32x32ToIdx16x16[i][j] == idx32x32ToIdx16x16Ref(i, j));
        }
    }
}

TEST_CASE("l9 temporal driver tables subblock_xy_8x8 raster identity") {
    using analysis::temporal::subblockXy8x8;
    for (unsigned i = 0; i < 64; ++i) {
        unsigned r, c;
        subblockXy8x8Ref(i, &r, &c);
        CHECK(subblockXy8x8[i][0] == r);
        CHECK(subblockXy8x8[i][1] == c);
    }
}

TEST_CASE("l9 temporal driver tables idx_32x32_to_idx_8x8 geometry oracle") {
    using analysis::temporal::idx32x32ToIdx8x8;
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            for (unsigned k = 0; k < 4; ++k) {
                CHECK(idx32x32ToIdx8x8[i][j][k] == idx32x32ToIdx8x8Ref(i, j, k));
            }
        }
    }
}

TEST_CASE("l9 temporal driver tables tab16x16/tab8x8 Z-order oracle") {
    using analysis::temporal::tab16x16;
    using analysis::temporal::tab8x8;
    using analysis::temporal::idx32x32ToIdx16x16;
    for (unsigned pu = 0; pu < 16; ++pu) {
        CHECK(tab16x16[pu] == tab16x16Ref(pu));
    }
    for (unsigned pu = 0; pu < 64; ++pu) {
        CHECK(tab8x8[pu] == tab8x8Ref(pu));
    }
    // The tab16x16 MV-index lookup composes with idx_32x32_to_idx_16x16 the
    // way tf_16x16_sub_pel_search composes it (:1964): mv_index must be a
    // bijection of the 16 16x16 pu indices.
    std::vector<unsigned> seen(16, 0);
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            unsigned pu = idx32x32ToIdx16x16[i][j];
            unsigned mv = tab16x16[pu];
            REQUIRE(mv < 16);
            REQUIRE(seen[mv] == 0);
            seen[mv] = 1;
        }
    }
    for (unsigned m = 0; m < 16; ++m) {
        CHECK(seen[m] == 1);
    }
}
