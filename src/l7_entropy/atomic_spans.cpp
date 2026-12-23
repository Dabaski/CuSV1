#include "atomic_spans.h"

// A5 emission-driver tx-size cluster: the four atomic spans (see atomic_spans.h).

namespace entropy {

namespace {

// mi_size_wide/high (common_utils.c:292-293, verbatim). Needed by the
// is_chroma_reference gate inside ec_update_neighbors.
const std::uint8_t miSizeWide[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const std::uint8_t miSizeHigh[22] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};

// is_chroma_reference (common_utils.h:315-320, verbatim).
bool isChromaReference(std::int32_t mi_row, std::int32_t mi_col, BlockSize bsize,
                        std::int32_t ss_x, std::int32_t ss_y) {
    const int bw = miSizeWide[bsize];
    const int bh = miSizeHigh[bsize];
    return ((mi_row & 0x01) || !(bh & 0x01) || !ss_y) &&
           ((mi_col & 0x01) || !(bw & 0x01) || !ss_x);
}

// svt_aom_ss_size_lookup (common_utils.c:239-263, verbatim): the
// (subsampling_x, subsampling_y) plane-bsize lookup.
const BlockSize ssSizeLookup[22][2][2] = {
    /* BLOCK_4X4 */    {{BLOCK_4X4, BLOCK_4X4}, {BLOCK_4X4, BLOCK_4X4}},
    /* BLOCK_4X8 */    {{BLOCK_4X8, BLOCK_4X4}, {BLOCK_INVALID, BLOCK_4X4}},
    /* BLOCK_8X4 */    {{BLOCK_8X4, BLOCK_INVALID}, {BLOCK_4X4, BLOCK_4X4}},
    /* BLOCK_8X8 */    {{BLOCK_8X8, BLOCK_8X4}, {BLOCK_4X8, BLOCK_4X4}},
    /* BLOCK_8X16 */   {{BLOCK_8X16, BLOCK_8X8}, {BLOCK_INVALID, BLOCK_4X8}},
    /* BLOCK_16X8 */   {{BLOCK_16X8, BLOCK_INVALID}, {BLOCK_8X8, BLOCK_8X4}},
    /* BLOCK_16X16 */  {{BLOCK_16X16, BLOCK_16X8}, {BLOCK_8X16, BLOCK_8X8}},
    /* BLOCK_16X32 */  {{BLOCK_16X32, BLOCK_16X16}, {BLOCK_INVALID, BLOCK_8X16}},
    /* BLOCK_32X16 */  {{BLOCK_32X16, BLOCK_INVALID}, {BLOCK_16X16, BLOCK_16X8}},
    /* BLOCK_32X32 */  {{BLOCK_32X32, BLOCK_32X16}, {BLOCK_16X32, BLOCK_16X16}},
    /* BLOCK_32X64 */  {{BLOCK_32X64, BLOCK_32X32}, {BLOCK_INVALID, BLOCK_16X32}},
    /* BLOCK_64X32 */  {{BLOCK_64X32, BLOCK_INVALID}, {BLOCK_32X32, BLOCK_32X16}},
    /* BLOCK_64X64 */  {{BLOCK_64X64, BLOCK_64X32}, {BLOCK_32X64, BLOCK_32X32}},
    /* BLOCK_64X128 */ {{BLOCK_64X128, BLOCK_64X64}, {BLOCK_INVALID, BLOCK_32X64}},
    /* BLOCK_128X64 */ {{BLOCK_128X64, BLOCK_INVALID}, {BLOCK_64X64, BLOCK_64X32}},
    /* BLOCK_128X128 */{{BLOCK_128X128, BLOCK_128X64}, {BLOCK_64X128, BLOCK_64X64}},
    /* BLOCK_4X16 */   {{BLOCK_4X16, BLOCK_4X8}, {BLOCK_INVALID, BLOCK_4X8}},
    /* BLOCK_16X4 */   {{BLOCK_16X4, BLOCK_INVALID}, {BLOCK_8X4, BLOCK_8X4}},
    /* BLOCK_8X32 */   {{BLOCK_8X32, BLOCK_8X16}, {BLOCK_INVALID, BLOCK_4X16}},
    /* BLOCK_32X8 */   {{BLOCK_32X8, BLOCK_INVALID}, {BLOCK_16X8, BLOCK_16X4}},
    /* BLOCK_16X64 */  {{BLOCK_16X64, BLOCK_16X32}, {BLOCK_INVALID, BLOCK_8X32}},
    /* BLOCK_64X16 */  {{BLOCK_64X16, BLOCK_INVALID}, {BLOCK_32X16, BLOCK_32X8}},
};

// get_plane_block_size (common_utils.h:135-140, verbatim).
BlockSize getPlaneBlockSize(BlockSize bsize, std::int32_t subsampling_x,
                            std::int32_t subsampling_y) {
    if (bsize == BLOCK_INVALID) {
        return BLOCK_INVALID;
    }
    return ssSizeLookup[bsize][subsampling_x][subsampling_y];
}

}  // namespace

// set_mi_row_col (entropy_coding.c:4677-4721, 34-39 nb). MI_SIZE = 1 << 2 = 4
// (definitions.h:353-354). The l6 port inlines the mb-to-edge formula; the
// atomic span is the named function. Tile availability gates
// (mi_row > tile->mi_row_start / mi_col > tile->mi_col_start) threaded as the
// wall. No lossless/segmentation check here - the reference's only use of
// the tile is the two availability reads.
void setMiRowCol(MiRowColState& out, const InterMbMi* mi_grid_base,
                 int mi_row, int bh, int mi_col, int bw,
                 int mi_stride, int mi_rows, int mi_cols,
                 int mi_row_start, int mi_col_start) {
    const int mi_size = 4;  // MI_SIZE (definitions.h:354)
    out.mb_to_top_edge    = -((mi_row * mi_size) * 8);
    out.mb_to_bottom_edge = ((mi_rows - bh - mi_row) * mi_size) * 8;
    out.mb_to_left_edge   = -((mi_col * mi_size) * 8);
    out.mb_to_right_edge  = ((mi_cols - bw - mi_col) * mi_size) * 8;
    out.mi_stride = mi_stride;
    out.up_available   = (mi_row > mi_row_start) ? 1 : 0;
    out.left_available = (mi_col > mi_col_start) ? 1 : 0;
    const std::int32_t offset = mi_row * mi_stride + mi_col;
    out.mi = mi_grid_base + offset;
    out.above_mbmi = out.up_available ? (out.mi - out.mi_stride) : nullptr;
    out.left_mbmi  = out.left_available ? (out.mi - 1) : nullptr;
    out.n8_h = bh;
    out.n8_w = bw;
    out.is_sec_rect = 0;
    if (out.n8_w < out.n8_h) {
        // Only mark is_sec_rect = 1 for the last block (the reference
        // comment :4708-4711; for other partitions (0, 1)).
        if (!((mi_col + out.n8_w) & (out.n8_h - 1))) {
            out.is_sec_rect = 1;
        }
    }
    if (out.n8_w > out.n8_h) {
        if (mi_row & (out.n8_w - 1)) {
            out.is_sec_rect = 1;
        }
    }
}

// ec_update_neighbors (entropy_coding.c:4156-4216, 56-58 nb). The partition
// context write (entropy_coding.c:4169-4182) is the landed
// updatePartitionContextFull (P4-3 tail); the skip_coeff / dc_sign NA write /
// has_uv / cursor parts (entropy_coding.c:4183-4215) are the new atomic span.
// The dc_sign_level_coeff value written is 0 (entropy_coding.c:4184) - the
// reference packs cul_level 0 + no dc_sign.
template <std::size_t N>
void ecUpdateNeighbors(std::uint8_t* partition_above, std::uint8_t* partition_left,
                       int mi_col, int mi_row, BlockSize bsize,
                       DcSignLevelCoeffNaT<N>* luma_na,
                       DcSignLevelCoeffNaT<N>* cb_na,
                       DcSignLevelCoeffNaT<N>* cr_na,
                       bool skip_coeff,
                       std::uint32_t blk_org_x, std::uint32_t blk_org_y,
                       int* coded_area_sb, int* coded_area_sb_uv) {
    // Update the Leaf Depth Neighbor Array (entropy_coding.c:4169-4182):
    // above/left written over the block's full mi extent.
    updatePartitionContextFull(partition_above, partition_left, mi_row, mi_col, bsize);

    if (!skip_coeff) {
        return;
    }

    const int bwidth  = blockSizeWide[bsize];
    const int bheight = blockSizeHigh[bsize];
    const int mi_w = bwidth >> 2;
    const int mi_h = bheight >> 2;

    // luma dc_sign_level_coeff NA write (entropy_coding.c:4186-4192): value 0.
    for (int k = 0; k < mi_w; ++k) luma_na->above[mi_col + k] = 0;
    for (int k = 0; k < mi_h; ++k) luma_na->left[mi_row + k] = 0;

    // has_uv (entropy_coding.c:4166).
    const bool has_uv = isChromaReference(blk_org_y >> 2, blk_org_x >> 2, bsize, 1, 1);

    if (has_uv && cb_na && cr_na) {
        const BlockSize bsize_uv   = getPlaneBlockSize(bsize, 1, 1);
        const int       bwidth_uv  = blockSizeWide[bsize_uv];
        const int       bheight_uv = blockSizeHigh[bsize_uv];
        // cb/cr NA write at ((blk_org >> 3) << 3) >> 1 (entropy_coding.c:4200-4211).
        const int org_x = ((blk_org_x >> 3) << 3) >> 1;
        const int org_y = ((blk_org_y >> 3) << 3) >> 1;
        for (int k = 0; k < (bwidth_uv >> 2); ++k) {
            cb_na->above[(org_x >> 2) + k] = 0;
            cr_na->above[(org_x >> 2) + k] = 0;
        }
        for (int k = 0; k < (bheight_uv >> 2); ++k) {
            cb_na->left[(org_y >> 2) + k] = 0;
            cr_na->left[(org_y >> 2) + k] = 0;
        }
        *coded_area_sb_uv += bwidth_uv * bheight_uv;
    }

    *coded_area_sb += bwidth * bheight;
}

// explicit instantiation (64-mi surface, like entropy.cpp)
template void ecUpdateNeighbors<64>(std::uint8_t*, std::uint8_t*, int, int, BlockSize,
                                    DcSignLevelCoeffNaT<64>*, DcSignLevelCoeffNaT<64>*,
                                    DcSignLevelCoeffNaT<64>*, bool, std::uint32_t,
                                    std::uint32_t, int*, int*);

}  // namespace entropy
