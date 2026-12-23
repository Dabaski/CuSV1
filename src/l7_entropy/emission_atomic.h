#pragma once

// A5 emission-driver atomic spans (the two big atomic emission-driver spans
// from third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c:5423-5551
// (svt_aom_write_modes_sb) and :4932-5418 (write_modes_b)) ported into the l7
// surface. The composed l6 walk (src/l6_pipeline/pipeline.cpp) is the LIVE
// path and is NOT re-ported - this module is the ledger/parity closure: it
// names the two reference spans as atomic functions over the landed l7
// writers and threads the non-l7-ported facts as explicit walls.
//
// Named deviations (see each span's comment):
//  - l7 cannot link l6/l19. The tile geometry, the frame-size pixel clamps,
//    the restoration corners computation (svt_av1_loop_restoration_corners_in_sb,
//    restoration.c:1410) and the per-plane restoration running refs are l6-owned
//    and are threaded as explicit wall fields; they are NOT re-ported here.
//  - The composed equivalents (writeBlockCoeffs / writeTxbCoeffs /
//    emission_drivers / atomic_spans / the l6 walk) are NOT re-ported; the
//    atomic spans compose them and add the parity/ledger.
//  - write_modes_b is 449 nb; the intra/inter mode-emission surface is
//    composed through the landed l7 writer primitives and the non-ported
//    facts are threaded as walls. The full 1:1 reference parity for the
//    non-ported facts lives in the composed l6 walk.

#include <cstddef>
#include <cstdint>

#include "entropy.h"
#include "header_symbols.h"
#include "atomic_spans.h"
#include "emission_drivers.h"  // TxOrgEntry
#include "leaf_symbols.h"     // writeDeltaQIndex / writeIntraLumaModeNonkey

namespace entropy {

// 4:1 sub-partitions (common_utils.h:181-187, verbatim).
inline constexpr int SUB_PARTITIONS_SPLIT = 4;
inline constexpr int SUB_PARTITIONS_PART4 = 4;

// mi_size_wide / mi_size_high (common_utils.c:292-293, verbatim). l7 duplicates
// these per the cross-layer duplication precedent (leaf_symbols/emission_drivers).
const std::uint8_t AtomicMiSizeWide[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const std::uint8_t AtomicMiSizeHigh[22] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};

// A per-plane restoration plan. The corner computation is l6-owned
// (svt_av1_loop_restoration_corners_in_sb, restoration.c:1410); the caller
// fills the corners + the plane's unit_info + rstride + frame_rtype and passes
// the plan. A null plan means the plane's restoration is skipped (the
// corners fn returned 0).
struct RestorationPlan {
    int rcol0;
    int rcol1;
    int rrow0;
    int rrow1;
    int tile_tl_idx;
    int rstride;                        // horz_units_per_tile
    HdRestorationType frame_rtype;
    const RestorationUnitInfo* unit_info;
};

// The partition-tree node. The block emission driver is called per leaf; the
// recursion (PARTITION_SPLIT) re-enters writeModesSb with sub_tree[i].
struct SbSubTree {
    BlockSize bsize;
    PartitionType partition;
    const SbSubTree* sub_tree[4];  // SPLIT children only (index 0..3)
};

// The block emission driver is threaded so the atomic span can dispatch to it
// (the composed l6 walk keeps the live dispatch; the atomic span only proves
// the SB-walk's dispatch shape). leaf_index is the caller's per-leaf identity;
// mi_row/mi_col are the actual frame mi of the leaf (top-level mi + offset).
using WriteModesBFn = void (*)(void* user, int leaf_index, BlockSize bsize,
                               int mi_row, int mi_col);

// The SB-walk walls: the tile geometry / availability / restoration / partition
// context / the block emission driver.
struct WriteModesSbWalls {
    int mi_rows;
    int mi_cols;
    int aligned_width;
    int aligned_height;
    std::uint8_t* partition_context_above;  // indexed by mi_col (above byte)
    std::uint8_t* partition_context_left;   // indexed by mi_row (left byte)
    EcFrameContext* frame_context;
    AomWriter* ec_writer;
    RestorationRunningRefs* restoration_refs[3];  // per-plane running refs (null = skip)
    const RestorationPlan* restoration[3];        // per-plane plans (null = skip)
    WriteModesBFn write_modes_b;
    void* block_user;
};

// svt_aom_write_modes_sb (entropy_coding.c:5423-5551). Restores each plane's
// units, encodes the partition symbol (bsize >= BLOCK_8X8), and descends the
// partition switch. PARTITION_SPLIT recurses into the sub-trees. The guard
// (mi_row >= mi_rows || mi_col >= mi_cols) is the reference's early return.
void writeModesSb(const WriteModesSbWalls& walls, const SbSubTree& tree,
                  int mi_row, int mi_col);

// Opaque per-leaf context. The composition is the reference write_modes_b
// (:4932-5418): the setup (blk_org + set_mi_row_col), the intra/inter arms (the
// keyframe arm + the skip/intra/inter mode emission), the code_tx_size +
// av1_encode_coeff_1d coefficient chains, and the ec_update_neighbors tail.
// The landed l7 writer primitives are composed directly; the non-ported facts
// (cdef, inter segment id, color-map token chain, the mbmi/blk_ptr carriers,
// the tile-geometry pixel clamps) are threaded as explicit walls. The composed
// l6 walk keeps the live dispatch; the atomic span is the parity/ledger port.

// A callback for the non-ported cdef writer (reference write_cdef). It receives
// the mi-x/mi-y (blk_org_x >> 2, blk_org_y >> 2) and the skip flag (skip_mode
// in the inter arm, skip_coeff in the keyframe arm).
using WriteCdefFn = void (*)(void* user, AomWriter* w, int mi_x, int mi_y,
                             int skip);

// A callback for the non-ported inter segment-id writer (reference
// write_inter_segment_id). It receives the block's bsize, the skip flag and the
// inter-segment flag.
using WriteInterSegmentIdFn = void (*)(void* user, AomWriter* w, int bsize,
                                      int skip_coeff, int inter_segment);

// A callback for the non-ported color-map tokenization chain
// (svt_av1_tokenize_color_map + pack_map_tokens). The tokenize/pack helpers
// are landed in l7 (tokenizeColorMap / packMapTokens); the atomic span threads
// the facts needed to drive them. This is a wall only for the facts l7 does not
// own (the palette color map / cache / cache count + the tree-shape decides).
using ColorMapFn = void (*)(void* user, AomWriter* w, int plane, int palette_size_plane);

// The block emission driver walls (the reference's mbmi/blk_ptr/pcs facts).
struct WriteModesBWalls {
    // identity / geometry
    int mi_row = 0, mi_col = 0;
    int mi_stride = 0;
    int mi_rows = 0, mi_cols = 0;
    int mi_row_start = 0, mi_col_start = 0;   // tile availability
    int sb_mi_size = 0;                       // seq_header.sb_mi_size
    BlockSize sb_size = BLOCK_64X64;           // seq_header.sb_size
    // block facts
    BlockSize bsize = BLOCK_64X64;
    int skip_coeff = 0;
    int skip_mode = 0;
    PredictionMode mode = DC_PRED;            // block_mi.mode
    UvPredictionMode uv_mode = UV_DC_PRED;     // block_mi.uv_mode
    int tx_depth = 0;                          // block_mi.tx_depth
    int qindex = 0;                            // blk_ptr->qindex
    int use_intrabc = 0;
    int filter_intra_mode = FILTER_INTRA_MODES;
    // I-slice arm
    int segmentation_enabled = 0;
    int seg_id_pre_skip = 0;
    int segment_id = 0;
    int last_active_seg_id = 0;
    int delta_q_present = 0;
    int delta_q_res = 0;
    int prev_qindex = 0;                        // prev_qindex[tile_idx]
    int allow_screen_content_tools = 0;
    int filter_intra_level = 0;
    // inter arm: the mode/ref-frame/motion facts live in mbmi_storage; the
    // remaining frame-header facts are threaded below.
    int is_inter = 0;                           // the inter/intra discriminator
    // frame facts
    int tx_mode_select = 0;                     // frm_hdr->tx_mode == TX_MODE_SELECT
    int reference_mode = 0;                     // frm_hdr->reference_mode (SINGLE_REFERENCE / ...)
    // palette facts (the y-plane color map, used when palette_size_y > 0)
    int palette_size_y = 0;
    const std::uint16_t* palette_colors_y = nullptr;
    const std::uint16_t* cache_y = nullptr;
    int n_cache_y = 0;
    int above_palette_size = 0;
    int left_palette_size = 0;
    int above_available = 0;
    int left_available = 0;
    // kf / intra angle deltas + the kf context pair
    int above_ctx = 0;
    int left_ctx = 0;
    int angle_delta_kf = 0;
    int angle_delta_chroma = 0;
    // tx-size writer walls (the TxfmCtx above/left pointers + the edge fields)
    std::uint8_t* above_txfm_context = nullptr;
    std::uint8_t* left_txfm_context = nullptr;
    int mb_to_right_edge = 0;
    int mb_to_bottom_edge = 0;
    // coefficient-path walls
    const std::int32_t* coeff_y = nullptr;
    const std::int32_t* coeff_u = nullptr;
    const std::int32_t* coeff_v = nullptr;
    const std::int16_t* scan_y = nullptr;
    const std::int16_t* scan_uv = nullptr;
    const std::int16_t* eob_y = nullptr;
    const std::int16_t* eob_u = nullptr;
    const std::int16_t* eob_v = nullptr;
    const TxType* luma_tx_type = nullptr;
    TxType uv_tx_type = DCT_DCT;
    const TxOrgEntry* tx_org = nullptr;
    int txb_count = 0;
    std::uint8_t* partition_context_above = nullptr;   // for ecUpdateNeighbors
    std::uint8_t* partition_context_left = nullptr;    // for ecUpdateNeighbors
    DcSignLevelCoeffNa* luma_na = nullptr;
    DcSignLevelCoeffNa* cb_na = nullptr;
    DcSignLevelCoeffNa* cr_na = nullptr;
    int reduced_tx_set = 1;
    int base_q_idx = 0;
    int* coded_area_sb = nullptr;
    int* coded_area_sb_uv = nullptr;
    // the non-ported walls (callbacks) + their per-callback user pointers
    WriteCdefFn write_cdef = nullptr;
    void* cdef_user = nullptr;
    WriteInterSegmentIdFn write_inter_segment_id = nullptr;
    void* inter_segment_user = nullptr;
    ColorMapFn color_map = nullptr;
    void* color_map_user = nullptr;
    // carriers
    AomWriter* w = nullptr;
    EcFrameContext* fc = nullptr;           // the intra (EcFrameContext) surface
    InterFc* inter_fc = nullptr;            // the inter (InterFc) surface
    // The embedded mbmi/xd carriers: the atomic span reads the block's mode/
    // ref-frame/skip facts out of these. The caller fills the mbmi_storage's
    // InterMbMi fields directly. The inter arm's writers take these carriers.
    InterMbMi mbmi_storage{};
    InterMbD xd_storage{};
};

// write_modes_b (entropy_coding.c:4932-5418, 449 nb) - the atomic block
// emission driver. `user` is the WriteModesBWalls (threadable as the SB-walk's
// block dispatcher). Composes the landed l7 writers; the non-ported facts are
// threaded via the walls. Returns 0 (the reference returns the error code).
void writeModesB(void* user, int leaf_index, BlockSize bsize, int mi_row, int mi_col);

}  // namespace entropy
