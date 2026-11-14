// A6R tests: the coding-loop drivers (coding_loop.c walk helpers),
// the block-structure predicates (block_structures.h/.c) and the
// prediction-structure arithmetic (pred_structure.c). Independent oracles
// throughout: the tile setters against a hand transcription of the
// assignment rules, tile_log2 against an independent bit-length oracle,
// the predicates against a full (ref0, ref1) enumeration oracle, and the
// pred-structure tables against a runtime parse of the reference file
// (the RC1 paired-metric convention: tables are transcription, the
// parse is the authority).
#include <doctest.h>
#include <cstdint>
#include <vector>

#include <coding_loop_driver.h>

namespace cl = pipeline::cl;

// ---------------------------------------------------------------------------
// S1: block_structures.h/.c - the tile setters, tile_log2 and the
// block-mode predicates.
// ---------------------------------------------------------------------------

// tile_log2 (block_structures.h:131-135): the smallest k with
// (blk_size << k) >= target, 0 when already satisfied. The oracle is the
// independent count of doublings, hand-rolled without the reference loop.
namespace {
std::int32_t tileLog2Oracle(std::int32_t blk_size, std::int32_t target) {
    std::int32_t k = 0;
    std::int64_t v = blk_size;
    while (v < target) {
        v *= 2;
        ++k;
    }
    return k;
}
}  // namespace

TEST_CASE("l6 cl tileLog2 matches the doubling oracle over a sweep") {
    for (std::int32_t blk : {1, 2, 4, 8, 16, 32, 64}) {
        for (std::int32_t target : {1, 2, 3, 7, 16, 64, 65, 128, 4096, 4096 * 2304}) {
            CHECK(cl::tileLog2(blk, target) == tileLog2Oracle(blk, target));
        }
    }
    // the identity point and the exact-power boundary (the loop exits
    // when (blk_size << k) >= target, so an exact hit returns k)
    CHECK(cl::tileLog2(64, 64) == 0);
    CHECK(cl::tileLog2(64, 65) == 1);
    CHECK(cl::tileLog2(4096, 4096 * 2304) == 12);
}

// svt_av1_tile_set_row / svt_av1_tile_set_col (block_structures.c:14-:32):
// the four writes, the AOMMIN clamps at the frame edge and the
// tg_horz_boundary = 0.
TEST_CASE("l6 cl tileSetRow/Col assign starts and clamp at the frame mi edge") {
    std::uint16_t row_starts[7] = {0, 4, 8, 12, 16, 20, 24};
    std::uint16_t col_starts[5] = {0, 3, 6, 9, 12};
    cl::TilesInfo tiles;
    tiles.tile_rows = 6;
    tiles.tile_cols = 4;
    tiles.tile_row_start_mi = row_starts;
    tiles.tile_col_start_mi = col_starts;

    for (int row = 0; row < 6; ++row) {
        cl::TileInfo t{};
        cl::tileSetRow(&t, &tiles, 22, row);
        CHECK(t.tile_row == row);
        CHECK(t.mi_row_start == row_starts[row]);
        // the AOMMIN(mi_row_end, mi_rows) clamp
        CHECK(t.mi_row_end == (row_starts[row + 1] < 22 ? row_starts[row + 1] : 22));
        CHECK(t.tg_horz_boundary == 0);
    }

    for (int col = 0; col < 4; ++col) {
        cl::TileInfo t{};
        cl::tileSetCol(&t, &tiles, 10, col);
        CHECK(t.tile_col == col);
        CHECK(t.mi_col_start == col_starts[col]);
        CHECK(t.mi_col_end == (col_starts[col + 1] < 10 ? col_starts[col + 1] : 10));
    }
}

// the predicates (block_structures.h:106-:126), enumerated over the full
// MvReferenceFrame domain including NONE_FRAME (-1) and INTRA_FRAME (0).
// The oracles re-derive the rules from the reference text with the pinned
// build's CONFIG_ENABLE_INTER_COMPOUND = 1 / CONFIG_ENABLE_INTRA_BC = 1.
TEST_CASE("l6 cl predicates match the enumeration oracle over all ref pairs") {
    const std::int32_t kNone = -1;
    for (std::int32_t rf0 = kNone; rf0 <= 8; ++rf0) {
        for (std::int32_t rf1 = kNone; rf1 <= 8; ++rf1) {
            cl::BlockModeInfo mi{};
            mi.ref_frame[0] = rf0;
            mi.ref_frame[1] = rf1;
            mi.use_intrabc = 0;
            // has_second_ref: ref_frame[1] > INTRA_FRAME
            const int oracle_second = (rf1 > 0) ? 1 : 0;
            // has_uni_comp_refs: second && the two-list backward-band match
            const int oracle_uni = oracle_second &&
                (!((rf0 >= 5) ^ (rf1 >= 5))) ? 1 : 0;
            // is_inter_block: intrabc || ref_frame[0] > INTRA_FRAME
            const int oracle_inter = (rf0 > 0) ? 1 : 0;
            CHECK(cl::hasSecondRef(&mi) == oracle_second);
            CHECK(cl::hasUniCompRefs(&mi) == oracle_uni);
            CHECK(cl::isInterBlock(&mi) == oracle_inter);
        }
    }
    // the intrabc arm (CONFIG_ENABLE_INTRA_BC = 1 folds the gate live)
    cl::BlockModeInfo mi{};
    mi.ref_frame[0] = 0;  // INTRA_FRAME
    mi.ref_frame[1] = 0;
    CHECK(cl::isInterBlock(&mi) == 0);
    mi.use_intrabc = 1;
    CHECK(cl::isIntrabcBlock(&mi) == 1);
    CHECK(cl::isInterBlock(&mi) == 1);
}
