// l6_pipeline::cl - the coding-loop drivers implementation (A6, A6R).
// Provenance: third_party/SVT-AV1/Source/Lib/Codec/{coding_loop.c,
// block_structures.c, block_structures.h, pred_structure.c} per span.
#include "coding_loop_driver.h"

#include <algorithm>
#include <cassert>

namespace pipeline {
namespace cl {

// ---------------------------------------------------------------------------
// block_structures.h / block_structures.c
// ---------------------------------------------------------------------------

int hasSecondRef(const BlockModeInfo* block_mi) {
    if (!kEnableInterCompound) {
        return 0;  // compound off -> const-folds, cascades DCE
    }
    return block_mi->ref_frame[1] > kIntraFrame;
}

int hasUniCompRefs(const BlockModeInfo* block_mi) {
    return hasSecondRef(block_mi) &&
        (!((block_mi->ref_frame[0] >= kBwdrefFrame) ^ (block_mi->ref_frame[1] >= kBwdrefFrame)));
}

int isIntrabcBlock(const BlockModeInfo* block_mi) {
    // IBC is off in camera RTC (CONFIG_ENABLE_INTRA_BC=0) -> const-folds to 0, cascading DCE of the
    // intrabc hash search and intrabc convolve/entropy paths.
    return kEnableIntraBc && block_mi->use_intrabc;
}

int isInterBlock(const BlockModeInfo* block_mi) {
    return isIntrabcBlock(block_mi) || block_mi->ref_frame[0] > kIntraFrame;
}

std::int32_t tileLog2(std::int32_t blk_size, std::int32_t target) {
    std::int32_t k;
    for (k = 0; (blk_size << k) < target; k++) {
    }
    return k;
}

void tileSetRow(TileInfo* tile, TilesInfo* tiles_info, std::int32_t mi_rows, int row) {
    assert(row < tiles_info->tile_rows);
    const std::int32_t mi_row_start = tiles_info->tile_row_start_mi[row];
    const std::int32_t mi_row_end = tiles_info->tile_row_start_mi[row + 1];
    tile->tile_row = row;
    tile->mi_row_start = mi_row_start;
    tile->mi_row_end = std::min(mi_row_end, mi_rows);
    tile->tg_horz_boundary = 0;
    assert(tile->mi_row_end > tile->mi_row_start);
}

void tileSetCol(TileInfo* tile, const TilesInfo* tiles_info, std::int32_t mi_cols, int col) {
    assert(col < tiles_info->tile_cols);
    const std::int32_t mi_col_start = tiles_info->tile_col_start_mi[col];
    const std::int32_t mi_col_end = tiles_info->tile_col_start_mi[col + 1];
    tile->tile_col = col;
    tile->mi_col_start = mi_col_start;
    tile->mi_col_end = std::min(mi_col_end, mi_cols);
    assert(tile->mi_col_end > tile->mi_col_start);
}

}  // namespace cl
}  // namespace pipeline
