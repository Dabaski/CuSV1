// l6_pipeline::mdp - the P3-9 partition-search foundations
// (product_coding_loop.c:10638-10650 update_part_neighs and :10788-10933
// test_depth). The carriers hold exactly the ModeDecisionContext / PC_TREE /
// MdScan / BlkStruct fields the ported bodies read; the walls they call
// (md_encode_block, the sig_deriv config trio, init_block_data,
// get_skip_processing_nsq_block, faster_md_settings_nsq, update_redundant,
// md_update_all_neighbour_arrays, svt_aom_copy_neighbour_arrays) travel as
// the PartCallbacks function table (the same wall pattern as FlCtx's
// fullLoopFn / prediction table in P3-4). P3-9a binds the deterministic
// child-cost fixture in the oracle replay; P3-9b binds the real NSQ skip
// family; P3-10 binds the real md_encode_block / init_block_data path.
#pragma once

#include <cstdint>

#include <entropy.h>

#include "md_core.h"

namespace pipeline {
namespace mdp {

// definitions.h:334, :942; entropy.h:440; product_coding_loop.c:10952.
constexpr std::uint8_t kInvalidNeighborData = 0xFF;  // INVALID_NEIGHBOR_DATA
constexpr int kPartitionPlOffset = 4;                // PARTITION_PLOFFSET
constexpr int kSubPartitionsSplit = 4;               // SUB_PARTITIONS_SPLIT

// pcs.h:40-45: the pcs neighbour-array slot indices svt_aom_copy_neighbour_arrays
// uses for the save (MD -> NSQ) and restore (NSQ -> MD) copies.
constexpr std::uint32_t kNsqNeighborArrayIndex = 0;
constexpr std::uint32_t kMdNeighborArrayIndex = 1;

// BlockGeom consumed window (utility.h:45-62): test_depth hands it to the
// init/encode walls only.
struct PartGeom {
    entropy::BlockSize bsize;
    std::uint8_t sq_size;
    std::uint8_t bwidth;
    std::uint8_t bheight;
};

// BlkStruct consumed window (coding_unit.h:159-212): the partition search
// reads block_data[shape][nsi]->cost and the NSQ skip family reads the rest
// (block_mi.mode, total_rate, full_dist, block_has_coeff, cnt_nz_coeff).
struct PartBlk {
    l16_rdo::PredictionMode mode;  // block_mi.mode
    std::uint64_t cost;
    std::uint64_t total_rate;
    std::uint64_t full_dist;
    std::uint8_t block_has_coeff;
    std::uint16_t cnt_nz_coeff;
    std::uint16_t mds_idx;
};

// PC_TREE window (md_process.h:891-907): the partition search node. split[4]
// links the child nodes of a split; index/parent mirror the reference fields.
struct PartTree {
    entropy::BlockSize bsize;
    l16_rdo::PartitionType partition;
    int mi_row;
    int mi_col;
    std::uint8_t rdc_valid;       // rdc.valid
    std::int64_t rdc_rd_cost;     // rdc.rd_cost
    std::uint8_t left_part_ctx;   // PartitionContextType
    std::uint8_t above_part_ctx;
    std::uint8_t tested_blk[9][4];  // [PART_S][4]
    PartBlk* block_data[9][4];      // [PART_S][4], points into PartCtx::md_blk_arr_nsq
    PartTree* split[4];             // child nodes (caller-owned flat tree)
    int index;                      // sibling index (0..3)
    PartTree* parent;
};

// MdScan window (md_process.h:857-873): the shapes tested at this depth.
struct PartScan {
    std::uint32_t mds_idx;
    entropy::BlockSize bsize;
    std::uint8_t tot_shapes;
    pipeline::Part shapes[9];  // PART_S
    std::uint8_t is_child;
    std::uint8_t split_flag;
    PartScan* split[4];        // child scans (caller-owned flat tree)
    int index;                 // sibling index (0..3)
};

// The partition-search walls. Every callback receives the carrier + the
// reference call arguments; a null callback is the no-op (the oracle rows
// always bind all of them).
struct PartCallbacks {
    void* user;
    // svt_aom_sig_deriv_enc_dec_{default,allintra,rtc}: arm 0 / 1 / 2.
    void (*resetParams)(void* user, struct PartCtx* ctx, int arm);
    // init_block_data: called with the per-block origin after
    // partition_mi_offset and the blk_idx_mds. The callback performs the
    // partition-observable subset: blk_org_x/y, shape, blk_ptr->mds_idx.
    void (*initBlock)(void* user, struct PartCtx* ctx, PartTree* tree, int mi_row, int mi_col, pipeline::Part shape,
                      std::uint32_t blk_idx_mds);
    // get_skip_processing_nsq_block: return nonzero to abandon the shape.
    // P3-9b passes the depth scan too (the real family reads mds->split_flag).
    int (*skipProcessingNsq)(void* user, struct PartCtx* ctx, const PartTree* tree, const PartScan* mds,
                             pipeline::Part shape, std::uint32_t nsi);
    // faster_md_settings_nsq.
    void (*fasterMdSettingsNsq)(void* user, struct PartCtx* ctx, const PartTree* tree, bool is_child);
    // update_redundant: return nonzero when the block was copied from the
    // redundant block (md_encode_block is skipped).
    int (*updateRedundant)(void* user, struct PartCtx* ctx, PartTree* tree, std::uint32_t nsi);
    // md_encode_block: write the block's cost (and the NSQ-skip inputs) into
    // ctx->md_blk_arr_nsq[blk_idx_mds].
    void (*encodeBlock)(void* user, struct PartCtx* ctx, PartTree* tree, const PartScan* mds, int mi_row, int mi_col,
                        pipeline::Part shape, std::uint32_t nsi, std::uint32_t blk_idx_mds);
    // md_update_all_neighbour_arrays (the single-block wall; the ported
    // md_update_all_neighbour_arrays_multiple calls it once per tested block).
    void (*updateAllNeighbourArrays)(void* user, struct PartCtx* ctx, PartTree* tree, pipeline::Part shape,
                                     std::uint32_t nsi);
    // svt_aom_copy_neighbour_arrays (src_idx -> dst_idx).
    void (*copyNeighbourArrays)(void* user, struct PartCtx* ctx, PartTree* tree, std::uint32_t src_idx,
                                std::uint32_t dst_idx, entropy::BlockSize bsize, int mi_row, int mi_col);
};

// ModeDecisionContext + scs/pcs consumed window for the partition search.
struct PartCtx {
    const l16_rdo::MdRateEstimationContext* md_rate_est_ctx;
    std::uint32_t full_sb_lambda_md[2];  // [EB_8_BIT_MD, EB_10_BIT_MD]
    std::uint8_t hbd_md;                 // folded 0 by SVT_EFFECTIVE_HBD_MD
    std::uint8_t encoder_bit_depth;      // 8 / 10 / 12
    std::uint8_t bypass_encdec;
    std::uint8_t pd_pass;                // PD_PASS_0 / PD_PASS_1
    std::uint8_t do_md_recon;            // svt_aom_do_md_recon result (caller)
    std::uint8_t params_status;
    std::uint8_t copied_neigh_arrays;
    std::uint8_t redundant_blk;
    std::uint8_t slice_type;             // pcs->slice_type (B_SLICE 0 / I_SLICE 1)
    std::uint8_t allintra;               // scs->allintra
    std::uint8_t rtc;                    // scs->static_config.rtc
    // P3-9b partition-tree search inputs (pick_partition / test_split_partition
    // / the NSQ skip family).
    std::uint8_t use_accurate_part_ctx;  // ppcs->use_accurate_part_ctx
    std::uint8_t pred_depth_only;        // ctx->pred_depth_only (assert gate)
    std::uint32_t parent_cost_bias;      // ctx->parent_cost_bias
    std::uint16_t depth_split_cost_th;   // depth_early_exit_ctrls.split_cost_th
    std::uint16_t depth_early_exit_th;   // depth_early_exit_ctrls.early_exit_th
    const NeighborArrayUnit* leaf_partition_na;  // ctx->leaf_partition_na
    std::uint32_t full_lambda_md[2];     // ctx->full_lambda_md (sq_recon_dist arm)
    std::uint64_t rec_dist_per_quadrant[4];
    std::uint16_t min_nz_h;              // (uint16)~0 = sentinel off
    std::uint16_t min_nz_v;
    mdc::NsqCtrls nsq;                   // ctx->nsq_search_ctrls
    mdc::NsqPsqTxsCtrls nsq_psq_txs;     // ctx->nsq_psq_txs_ctrls
    mdc::SkipSubDepthCtrls skip_sub_depth;  // ctx->skip_sub_depth_ctrls
    int mi_rows;                         // ppcs->av1_cm->mi_rows
    int mi_cols;                         // ppcs->av1_cm->mi_cols
    PartBlk* blk_ptr;                    // ctx->blk_ptr
    PartBlk* md_blk_arr_nsq;
    std::uint32_t md_blk_arr_count;
    PartGeom geom;
    const PartGeom* blk_geom;            // get_blk_geom_mds fixture = &geom
    // init_block_data's partition-observable writes (set by the initBlock
    // callback).
    std::uint16_t blk_org_x;
    std::uint16_t blk_org_y;
    std::uint8_t shape;
    PartCallbacks cb;
};

// neighbor_arrays.h:194-200 + product_coding_loop.c:10638-10650
// update_part_neighs: the left/above partition contexts of the square block
// origin (mi_row, mi_col) from the ctx leaf_partition_na ring. The ring
// pointer arithmetic is svt_aom_na_left_ptr_pu / svt_aom_na_top_ptr_pu
// (loc >> 2, PU granularity); INVALID_NEIGHBOR_DATA maps to 0.
void updatePartNeighs(const NeighborArrayUnit& leaf_partition_na, int mi_row, int mi_col,
                      std::uint8_t* left_part_ctx, std::uint8_t* above_part_ctx);

// product_coding_loop.c:10788-10933 test_depth. Returns pc_tree->rdc.valid.
bool testDepth(PartCtx* ctx, const PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col);

// product_coding_loop.c:676-689 md_update_all_neighbour_arrays_multiple: walk
// the selected partition's blocks and call the single-block wall
// (PartCallbacks::updateAllNeighbourArrays) for each tested block.
void mdUpdateAllNeighbourArraysMultiple(PartCtx* ctx, PartTree* pc_tree);

// product_coding_loop.c:10279-10295 get_skip_processing_nsq_block over the
// landed mdc NSQ skip family (md_core.cpp:9632-:10024): bridges PartCtx /
// PartTree to mdc::NsqSkipCtx / mdc::NsqTree and runs the four arms
// (split_rate, sq_txs, sq_recon_dist, shapes). This is the replay callback
// for PartCallbacks::skipProcessingNsq.
bool getSkipProcessingNsqBlock(const PartCtx* ctx, const PartTree* tree, const PartScan* mds);

// product_coding_loop.c:10297-10325 eval_sub_depth_skip_cond1 over the landed
// mdc twin (md_core.cpp:1224): the 4-quadrant rec_dist deviation / coeff_perc
// gate pick_partition uses to clear mds->split_flag.
bool evalSubDepthSkipCond1(const PartCtx* ctx, const PartTree* tree);

// product_coding_loop.c:10699-10786 test_split_partition: the recursive split
// arm of pick_partition (split-rate cost, use_accurate_part_ctx *=2 bias,
// depth early-exit thresholds, per-quadrant recursion, parent_cost_bias
// retention, last_quad_valid boundary, and the array_update_part neighbour
// update).
bool testSplitPartition(PartCtx* ctx, PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col);

// product_coding_loop.c:10944-10991 svt_aom_pick_partition: the recursive
// partition-tree driver (update_part_neighs, test_depth, the
// eval_sub_depth_skip_cond1 split_flag clear, the copied_neigh_arrays &&
// split_flag restore copy, test_split_partition, and the neighbour-update
// arms for !valid_part and mds->index < 3).
bool pickPartition(PartCtx* ctx, PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col);

}  // namespace mdp
}  // namespace pipeline
