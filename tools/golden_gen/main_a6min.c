// main_a6min.c - the independent-oracle golden driver for the l6 A6
// block-structure surface (A6's minimal slice). Includes svt_a6min_gen.c
// (single TU) so the EXPECTED VALUES come from the COMPILED SVT C, never
// from the port.
//
// Same discipline as main_a8.c / main_a11.c: deterministic drive - fixed
// interesting-value arrays, no randomness. Every case prints ONE line: a
// function token, its inputs, and the values the compiled SVT C wrote or
// returned. The committed expected_a6min.txt is the verbatim stdout of this
// program (UTF-8, LF); the port test
// src/l6_pipeline/tests/test_coding_loop_golden.cpp replays the same inputs
// against the port and compares line by line.
#include <stdio.h>

#include "svt_a6min_gen.c"

int main(void) {
    // ------------------------------------------------------------------
    // tile_log2 over the powers of two the tile geometry admits, crossed
    // with the target set (MAX_TILE_AREA = 4096*2304 included).
    // ------------------------------------------------------------------
    static const int32_t blk_sizes[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512,
                                        1024, 2048, 4096};
    static const int32_t targets[] = {1, 2, 3, 4, 8, 16, 32, 64, 128, 256,
                                      512, 1024, 2048, 2304, 4096, 8192, 16384,
                                      4096 * 2304};
    const int n_blk = (int)(sizeof(blk_sizes) / sizeof(blk_sizes[0]));
    const int n_tgt = (int)(sizeof(targets) / sizeof(targets[0]));
    for (int i = 0; i < n_blk; i++) {
        for (int j = 0; j < n_tgt; j++) {
            const int32_t k = tile_log2(blk_sizes[i], targets[j]);
            printf("a6min tile_log2 blk=%d target=%d k=%d\n", blk_sizes[i],
                   targets[j], k);
        }
    }

    // ------------------------------------------------------------------
    // svt_av1_tile_set_row: four row-start layouts crossed with the
    // mi_rows values that exercise the AOMMIN clamp at the last tile.
    // ------------------------------------------------------------------
    static const uint16_t rows3[] = {0, 8, 20, 40};
    static const uint16_t rows4[] = {0, 4, 12, 24, 48};
    static const uint16_t rows2[] = {0, 16, 32};
    static const uint16_t rows1[] = {0, 32};
    struct RowCase {
        const uint16_t* starts;
        uint8_t tile_rows;
        const char* name;
    } row_cases[] = {
        {rows1, 1, "r1"}, {rows2, 2, "r2"}, {rows3, 3, "r3"}, {rows4, 4, "r4"},
    };
    static const int32_t mi_rows_set[] = {48, 40, 36, 32, 30, 20};
    for (int c = 0; c < 4; c++) {
        for (int m = 0; m < 6; m++) {
            for (int row = 0; row < row_cases[c].tile_rows; row++) {
                TilesInfo ti;
                ti.tile_rows = row_cases[c].tile_rows;
                ti.tile_cols = 1;
                ti.tile_row_start_mi = row_cases[c].starts;
                ti.tile_col_start_mi = rows1;
                TileInfo tile;
                tile.mi_row_start = -1;
                tile.mi_row_end = -1;
                tile.tg_horz_boundary = -1;
                tile.tile_row = -1;
                svt_av1_tile_set_row(&tile, &ti, mi_rows_set[m], row);
                printf("a6min tile_set_row case=%s mi_rows=%d row=%d "
                       "start=%d end=%d tg=%d tr=%d\n",
                       row_cases[c].name, mi_rows_set[m], row,
                       tile.mi_row_start, tile.mi_row_end, tile.tg_horz_boundary,
                       tile.tile_row);
            }
        }
    }

    // ------------------------------------------------------------------
    // svt_av1_tile_set_col: the mirrored column drive.
    // ------------------------------------------------------------------
    static const uint16_t cols3[] = {0, 8, 20, 40};
    static const uint16_t cols4[] = {0, 4, 12, 24, 48};
    static const uint16_t cols2[] = {0, 16, 32};
    static const uint16_t cols1[] = {0, 32};
    struct ColCase {
        const uint16_t* starts;
        uint8_t tile_cols;
        const char* name;
    } col_cases[] = {
        {cols1, 1, "c1"}, {cols2, 2, "c2"}, {cols3, 3, "c3"}, {cols4, 4, "c4"},
    };
    static const int32_t mi_cols_set[] = {48, 40, 36, 32, 30, 20};
    for (int c = 0; c < 4; c++) {
        for (int m = 0; m < 6; m++) {
            for (int col = 0; col < col_cases[c].tile_cols; col++) {
                TilesInfo ti;
                ti.tile_cols = col_cases[c].tile_cols;
                ti.tile_rows = 1;
                ti.tile_col_start_mi = col_cases[c].starts;
                ti.tile_row_start_mi = cols1;
                TileInfo tile;
                tile.mi_col_start = -1;
                tile.mi_col_end = -1;
                tile.tile_col = -1;
                svt_av1_tile_set_col(&tile, &ti, mi_cols_set[m], col);
                printf("a6min tile_set_col case=%s mi_cols=%d col=%d "
                       "start=%d end=%d tc=%d\n",
                       col_cases[c].name, mi_cols_set[m], col,
                       tile.mi_col_start, tile.mi_col_end, tile.tile_col);
            }
        }
    }

    // ------------------------------------------------------------------
    // The four block-mode predicates over the full MvReferenceFrame
    // ordinal range (NONE_FRAME included for ref_frame[1]) crossed with
    // use_intrabc.
    // ------------------------------------------------------------------
    for (int r0 = INTRA_FRAME; r0 <= ALTREF_FRAME; r0++) {
        for (int r1 = NONE_FRAME; r1 <= ALTREF_FRAME; r1++) {
            for (int ibc = 0; ibc <= 1; ibc++) {
                BlockModeInfo mi;
                mi.ref_frame[0] = r0;
                mi.ref_frame[1] = r1;
                mi.use_intrabc = (unsigned)ibc;
                const int second = has_second_ref(&mi);
                const int uni = has_uni_comp_refs(&mi);
                const int ibcblk = is_intrabc_block(&mi);
                const int inter = is_inter_block(&mi);
                printf("a6min predicate r0=%d r1=%d ibc=%d second=%d uni=%d "
                       "ibcblk=%d inter=%d\n",
                       r0, r1, ibc, second, uni, ibcblk, inter);
            }
        }
    }

    return 0;
}
