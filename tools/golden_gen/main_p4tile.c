// tools/golden_gen/main_p4tile.c
// G-P4TILE: the P4-4 multi-tile header + tile-group layout oracle. #includes
// composition.c (svtd_p4tile_* are the independent spec-order header and
// tile-group walk); stdout = expected_p4tile.txt, replayed against
// bitstream::assembleFrameTilesTu by src/l8_bitstream/tests/test_p4_4_tiles.cpp.
//
// Rows: <cellId> <nbytes> <hex bytes...> - the complete TD + SPS OBU +
// OBU_FRAME stream for 8 synthetic-tile cells: 1-byte vs 2-byte tile size
// prefixes across the 255/256 boundary (max non-last tile size), the last
// tile excluded from the prefix-size computation, tile_cols_log2 /
// tile_rows_log2 unary coding for 1x2, 2x1 and 2x2 tile grids, and the
// 192x128 non-power-of-two SB grid (128 + 64 px columns).
//
// Deliberately separate from the main GATE (expected_primitives.txt stays
// untouched): this oracle pins the P4-4 multi-tile writer only and does not
// move any committed artifact or existing gate line.
#include "composition.c"

int main(void) {
    return svtd_p4tile_drive();
}
