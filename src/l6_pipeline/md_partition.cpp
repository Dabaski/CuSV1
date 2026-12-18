// l6_pipeline::mdp - P3-9a partition-search foundations: update_part_neighs
// (product_coding_loop.c:10638-10650) and test_depth (:10788-10933). The
// bodies are verbatim transcriptions over the carriers in md_partition.h;
// the calls the reference makes into the MD driver (md_encode_block, the
// sig_deriv config trio, init_block_data, the NSQ skip family, update_redundant,
// the neighbour-array updates) travel through PartCallbacks.
#include "md_partition.h"

#include <cassert>

#include "coding_loop_driver.h"

namespace pipeline {
namespace mdp {

namespace {

// definitions.h:1875-1877 SliceType: B_SLICE = 0, I_SLICE = 1 (the reference
// ordinal, as emitted by the Section 17 rows; the older l6 carriers used
// different folds).
constexpr std::uint8_t kSliceISlice = 1;

// definitions.h:457 ROUND_POWER_OF_TWO (the local-helper precedent).
std::int64_t roundPowerOfTwo64(std::int64_t value, int n) {
    return (value + (((std::int64_t)1 << n) >> 1)) >> n;
}

// rd_cost.h:36-38 RDCOST (the same formula as md_core.cpp's file-local copy).
std::int64_t rdCost(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist) {
    const std::int64_t rm = static_cast<std::int64_t>(rate) * static_cast<std::int64_t>(lambda);
    return roundPowerOfTwo64(rm, kAv1ProbCostShift) + static_cast<std::int64_t>(dist) * (1 << kRddivBits);
}

}  // namespace

// product_coding_loop.c:10638-10650 update_part_neighs. The neighbours are
// the ctx-owned leaf_partition_na ring entries at the square block origin;
// svt_aom_na_left_ptr_pu / svt_aom_na_top_ptr_pu (neighbor_arrays.h:194-200,
// the landed cl:: helpers) bake the 4-px PU granularity.
void updatePartNeighs(const NeighborArrayUnit& leaf_partition_na, int mi_row, int mi_col,
                      std::uint8_t* left_part_ctx, std::uint8_t* above_part_ctx) {
    const std::uint32_t blk_org_x = static_cast<std::uint32_t>(mi_col << kMiSizeLog2);
    const std::uint32_t blk_org_y = static_cast<std::uint32_t>(mi_row << kMiSizeLog2);

    const std::uint8_t* left_ptr  = cl::naLeftPtrPu(&leaf_partition_na, blk_org_y);
    const std::uint8_t* top_ptr   = cl::naTopPtrPu(&leaf_partition_na, blk_org_x);
    const std::uint8_t  left_byte  = *left_ptr;
    const std::uint8_t  above_byte = *top_ptr;

    // Generate Partition context.
    *above_part_ctx = (above_byte == kInvalidNeighborData) ? 0 : above_byte;
    *left_part_ctx  = (left_byte == kInvalidNeighborData) ? 0 : left_byte;
}

// product_coding_loop.c:10788-10933 test_depth.
bool testDepth(PartCtx* ctx, const PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col) {
    const bool allintra = ctx->allintra != 0;
    const bool rtc_tune = ctx->rtc != 0;
    const std::uint32_t base_blk_idx_mds = mds->mds_idx;

    // Reset settings, in case they were over-written by previous block.
    // Only reset settings when features that change settings are used.
    if (ctx->params_status == 1) {
        const int arm = allintra ? 1 : (rtc_tune ? 2 : 0);
        if (ctx->cb.resetParams) ctx->cb.resetParams(ctx->cb.user, ctx, arm);
        ctx->params_status = 0;
    }

    // Copy neighbour arrays to temp buffer for later reuse if testing more
    // than 1 NSQ shape or will be splitting (SQ doesn't need to update
    // neighbour arrays).
    const bool copy_neigh_arrays =
        (mds->tot_shapes > 2) || (mds->split_flag != 0) || (mds->tot_shapes > 1 && mds->shapes[0] != PART_N);

    const int mi_rows      = ctx->mi_rows;
    const int mi_cols      = ctx->mi_cols;
    const int hbs          = l16_rdo::miSizeWide[mds->bsize] >> 1;
    const int quarter_step = l16_rdo::miSizeWide[mds->bsize] >> 2;

    // If hbd_md is 0, we may still use 10-bit lambda to generate final costs
    // if we are bypassing encdec for 10-bit content. SVT_EFFECTIVE_HBD_MD is
    // the pinned 0 fold (the hbd fold is P4-10).
    const bool used_10bit_at_mds3 =
        (ctx->encoder_bit_depth > 8) && (ctx->bypass_encdec != 0) && (ctx->pd_pass == 1) && (ctx->do_md_recon != 0);
    const std::uint32_t full_lambda =
        /* SVT_EFFECTIVE_HBD_MD(ctx->hbd_md) */ false || used_10bit_at_mds3 ? ctx->full_sb_lambda_md[1]
                                                                            : ctx->full_sb_lambda_md[0];

    // Loop over all shapes set to be tested at the current depth.
    for (std::uint32_t shape_idx = 0; shape_idx < mds->tot_shapes; ++shape_idx) {
        const pipeline::Part shape = mds->shapes[shape_idx];
        std::uint8_t shape_block_cnt = numNsPerShape[shape];
        std::uint32_t blk_idx_mds = base_blk_idx_mds + (pc_tree->bsize == entropy::BLOCK_128X128
                                                            ? nsBlkOffset128Md[shape]
                                                            : nsBlkOffsetMd[shape]);

        // Check that shape is valid, and adjust tested blocks so only valid
        // blocks are tested.
        const bool has_rows = mi_row + hbs < mi_rows;
        const bool has_cols = mi_col + hbs < mi_cols;
        if ((!has_rows && !has_cols) || (!has_cols && shape != PART_V) || (!has_rows && shape != PART_H)) {
            continue;
        } else if (!has_rows || !has_cols || (shape == PART_H4 && mi_row + 3 * quarter_step >= mi_rows) ||
                   (shape == PART_V4 && mi_col + 3 * quarter_step >= mi_cols)) {
            shape_block_cnt--;
        }

        const std::int64_t part_rate = mdc::partitionRateCost(
            *ctx->md_rate_est_ctx, pc_tree->bsize, mi_row, mi_col, ctx->mi_rows, ctx->mi_cols, pc_tree->left_part_ctx,
            pc_tree->above_part_ctx, static_cast<l16_rdo::PartitionType>(pipeline::fromShapeToPart[shape]));
        std::int64_t part_cost = rdCost(full_lambda, static_cast<std::uint64_t>(part_rate), 0);
        bool valid_part = true;

        for (std::uint32_t nsi = 0; nsi < shape_block_cnt; nsi++, blk_idx_mds++) {
            // Get the blk_geom and blk_ptr for the current block within the
            // shape being tested.
            ctx->blk_geom = &ctx->geom;
            pc_tree->block_data[shape][nsi] = ctx->blk_ptr = &ctx->md_blk_arr_nsq[blk_idx_mds];

            // Get the origin of the current block (within the NSQ shape).
            int temp_mi_row = mi_row;
            int temp_mi_col = mi_col;
            partitionMiOffset(pc_tree->bsize, shape, nsi, &temp_mi_row, &temp_mi_col);
            if (ctx->cb.initBlock) {
                ctx->cb.initBlock(ctx->cb.user, ctx, pc_tree, temp_mi_row, temp_mi_col, shape, blk_idx_mds);
            }

            // If performing NSQ search, take shortcuts to reduce NSQ overhead.
            if (shape != PART_N && nsi == 0) {
                // Update settings for the NSQ(s) for certain speed features.
                if (ctx->slice_type != kSliceISlice) {
                    if (ctx->cb.fasterMdSettingsNsq) {
                        ctx->cb.fasterMdSettingsNsq(ctx->cb.user, ctx, pc_tree, mds->is_child != 0);
                    }
                }

                // Call the nsq-reduction function if NSQ is on.
                if (ctx->cb.skipProcessingNsq && ctx->cb.skipProcessingNsq(ctx->cb.user, ctx, pc_tree, shape, nsi)) {
                    valid_part = false;
                    break;
                }
            }

            if (ctx->copied_neigh_arrays && nsi == 0) {
                // Copy info of SQ block (restore [1] in [0] after done last
                // ns block).
                if (ctx->cb.copyNeighbourArrays) {
                    ctx->cb.copyNeighbourArrays(ctx->cb.user, ctx, pc_tree, kNsqNeighborArrayIndex,
                                                kMdNeighborArrayIndex, pc_tree->bsize, mi_row, mi_col);
                }
            }

            // Encode the current block (unless it's redundant, then copy the
            // data from the redundant blk).
            const bool redundant =
                (ctx->redundant_blk != 0) &&
                ctx->cb.updateRedundant && (ctx->cb.updateRedundant(ctx->cb.user, ctx, pc_tree, static_cast<int>(nsi)) != 0);
            if (!redundant) {
                if (ctx->cb.encodeBlock) {
                    ctx->cb.encodeBlock(ctx->cb.user, ctx, pc_tree, mds, temp_mi_row, temp_mi_col, shape, nsi,
                                        blk_idx_mds);
                }
            }
            pc_tree->tested_blk[shape][nsi] = 1;

            part_cost += static_cast<std::int64_t>(pc_tree->block_data[shape][nsi]->cost);

            if (pc_tree->rdc_valid && part_cost >= pc_tree->rdc_rd_cost) {
                valid_part = false;
                break;
            }

            // Copy neighbour arrays to temp buffer for later reuse if testing
            // more than 1 NSQ shape or will be splitting (SQ doesn't need to
            // update neighbour arrays).
            if (nsi + 1 < shape_block_cnt) {
                if (ctx->copied_neigh_arrays == 0 && copy_neigh_arrays) {
                    // Save info for whole SQ block.
                    if (ctx->cb.copyNeighbourArrays) {
                        ctx->cb.copyNeighbourArrays(ctx->cb.user, ctx, pc_tree, kMdNeighborArrayIndex,
                                                    kNsqNeighborArrayIndex, pc_tree->bsize, mi_row, mi_col);
                    }
                    ctx->copied_neigh_arrays = 1;
                }
                if (ctx->cb.updateAllNeighbourArrays) {
                    ctx->cb.updateAllNeighbourArrays(ctx->cb.user, ctx, pc_tree, shape, nsi);
                }
            }
        }

        if (valid_part) {
            if (!pc_tree->rdc_valid || part_cost < pc_tree->rdc_rd_cost) {
                pc_tree->partition = static_cast<l16_rdo::PartitionType>(pipeline::fromShapeToPart[shape]);
                pc_tree->rdc_rd_cost = part_cost;
                pc_tree->rdc_valid = 1;
            }
        }
    }

    return pc_tree->rdc_valid != 0;
}

}  // namespace mdp
}  // namespace pipeline
