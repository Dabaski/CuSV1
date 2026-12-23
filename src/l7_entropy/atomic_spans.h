#pragma once

// A5 emission-driver tx-size cluster: the four atomic spans from
// third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c, ported into the
// l7 surface. The inter arm of av1_code_tx_size is already ported
// (codeTxSizeInter), the intra arm is covered by writeSelectedTxSize +
// getTxSizeContext; the atomic av1_code_tx_size that dispatches between
// them is not. code_tx_size (the NA-pointer-resolution + tx_size + call
// wrapper), set_mi_row_col (the MacroBlockD edge/availability/sec_rect
// setup) and ec_update_neighbors (the full-extent NA write) are likewise
// not ported.

#include <cstddef>
#include <cstdint>

#include "entropy.h"
#include "inter_symbols.h"

namespace entropy {

// MacroBlockD surface (coding_unit.h:81-:111) for the setMiRowCol atomic
// span: the edge / availability / sec_rect fields + the neighbor mi
// pointers. Mirrors the reference's xd->* fields.
struct MiRowColState {
    std::int32_t mb_to_top_edge;
    std::int32_t mb_to_bottom_edge;
    std::int32_t mb_to_left_edge;
    std::int32_t mb_to_right_edge;
    std::int32_t mi_stride;
    std::int32_t up_available;
    std::int32_t left_available;
    std::int32_t is_sec_rect;
    std::int32_t n8_w;
    std::int32_t n8_h;
    const InterMbMi* mi;          // mi_grid_base + (mi_row * mi_stride + mi_col)
    const InterMbMi* above_mbmi;  // mi[-mi_stride] or NULL
    const InterMbMi* left_mbmi;   // mi[-1] or NULL
};

// set_mi_row_col (entropy_coding.c:4677-4721). The l6 port inlines the
// mb-to-edge formula; the atomic span is the named function. mi_row_start /
// mi_col_start are the tile's availability gate (tile->mi_row_start /
// mi_col_start, threaded as the wall).
void setMiRowCol(MiRowColState& out, const InterMbMi* mi_grid_base,
                 int mi_row, int bh, int mi_col, int bw,
                 int mi_stride, int mi_rows, int mi_cols,
                 int mi_row_start, int mi_col_start);

// ec_update_neighbors (entropy_coding.c:4156-4216, 56-58 nb): the full-extent
// NA write (the partition context + the dc_sign_level_coeff NA over the block's
// mi extent, the has_uv gate and the coded_area_sb / coded_area_sb_uv cursor
// advances). The partition-context write is the landed updatePartitionContextFull
// (P4-3 tail); the skip_coeff / dc_sign / has_uv / cursor parts are the new
// atomic span. skip_coeff is the block's mbmi->block_mi.skip; the luma/cb/cr
// NAs are the caller's (the NA write is the wall's extent - the same N-extent
// DcSignLevelCoeffNaT<N> the coefficient writers populate). has_uv is computed
// inside from blk_org_x/blk_org_y and the bsize (is_chroma_reference, the
// emission_drivers.cpp duplication precedent).
template <std::size_t N>
void ecUpdateNeighbors(std::uint8_t* partition_above, std::uint8_t* partition_left,
                       int mi_col, int mi_row, BlockSize bsize,
                       DcSignLevelCoeffNaT<N>* luma_na,
                       DcSignLevelCoeffNaT<N>* cb_na,
                       DcSignLevelCoeffNaT<N>* cr_na,
                       bool skip_coeff,
                       std::uint32_t blk_org_x, std::uint32_t blk_org_y,
                       int* coded_area_sb, int* coded_area_sb_uv);

}  // namespace entropy
