// l6_pipeline::mdp - partition-search foundations and the recursive tree:
// update_part_neighs (product_coding_loop.c:10638-10650), test_depth
// (:10788-10933), md_update_all_neighbour_arrays_multiple (:676-689),
// test_split_partition (:10699-10786), svt_aom_pick_partition (:10944-10991),
// plus the P3-9b bridges to the landed mdc NSQ skip family
// (get_skip_processing_nsq_block :10279-10295, eval_sub_depth_skip_cond1
// :10297-10325). The bodies are verbatim transcriptions over the carriers in
// md_partition.h; the calls the reference makes into the MD driver
// (md_encode_block, the sig_deriv config trio, init_block_data,
// faster_md_settings_nsq, update_redundant, md_update_all_neighbour_arrays,
// svt_aom_copy_neighbour_arrays) travel through PartCallbacks. The NSQ skip
// family and the neighbour-array update are real ported code, not walls:
// testDepth's skip callback is bound to getSkipProcessingNsqBlock and
// md_update_all_neighbour_arrays_multiple calls the single-block callback.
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

// P3-9b: the PartCtx / PartTree -> mdc::NsqSkipCtx / mdc::NsqTree bridge the
// landed NSQ skip family (md_core.cpp:9632-:10024) reads. The reference reads
// the same fields off ModeDecisionContext / PC_TREE; the mapping below is the
// exact field correspondence (block_data[PART_N][0], [PART_H][0/1],
// [PART_V][0/1], [PART_HA][0], [PART_HB][1] and the tested_blk flags).
mdc::NsqSkipCtx makeNsqSkipCtx(const PartCtx& ctx) {
    mdc::NsqSkipCtx sc{};
    sc.shape = static_cast<pipeline::Part>(ctx.shape);
    sc.sq_size = ctx.geom.sq_size;
    sc.encoder_bit_depth_gt_8 = ctx.encoder_bit_depth > 8 ? 1 : 0;
    sc.bypass_encdec = ctx.bypass_encdec;
    sc.pd_pass = ctx.pd_pass;
    sc.hbd_md = ctx.hbd_md;
    sc.full_sb_lambda_md[0] = ctx.full_sb_lambda_md[0];
    sc.full_sb_lambda_md[1] = ctx.full_sb_lambda_md[1];
    sc.full_lambda_md[0] = ctx.full_lambda_md[0];
    sc.full_lambda_md[1] = ctx.full_lambda_md[1];
    for (int i = 0; i < 4; ++i) sc.rec_dist_per_quadrant[i] = ctx.rec_dist_per_quadrant[i];
    sc.min_nz_h = ctx.min_nz_h;
    sc.min_nz_v = ctx.min_nz_v;
    return sc;
}

mdc::NsqSqBlk makeNsqSqBlk(const PartBlk* p) {
    mdc::NsqSqBlk b{};
    if (p) {
        b.mode = p->mode;
        b.cost = p->cost;
        b.full_dist = p->full_dist;
        b.total_rate = p->total_rate;
        b.cnt_nz_coeff = p->cnt_nz_coeff;
        b.blockHasCoeff = p->block_has_coeff;
    }
    return b;
}

mdc::NsqTree makeNsqTree(const PartTree& tree) {
    mdc::NsqTree st{};
    st.bsize = tree.bsize;
    st.mi_row = tree.mi_row;
    st.mi_col = tree.mi_col;
    st.partition = tree.partition;
    st.left_part_ctx = tree.left_part_ctx;
    st.above_part_ctx = tree.above_part_ctx;
    st.testedN0 = tree.tested_blk[PART_N][0] != 0;
    st.testedH0 = tree.tested_blk[PART_H][0] != 0;
    st.testedH1 = tree.tested_blk[PART_H][1] != 0;
    st.testedV0 = tree.tested_blk[PART_V][0] != 0;
    st.testedV1 = tree.tested_blk[PART_V][1] != 0;
    st.testedHA0 = tree.tested_blk[PART_HA][0] != 0;
    st.testedHB1 = tree.tested_blk[PART_HB][1] != 0;
    st.n0 = makeNsqSqBlk(tree.block_data[PART_N][0]);
    st.h0 = makeNsqSqBlk(tree.block_data[PART_H][0]);
    st.h1 = makeNsqSqBlk(tree.block_data[PART_H][1]);
    st.v0 = makeNsqSqBlk(tree.block_data[PART_V][0]);
    st.v1 = makeNsqSqBlk(tree.block_data[PART_V][1]);
    st.ha0 = makeNsqSqBlk(tree.block_data[PART_HA][0]);
    st.hb1 = makeNsqSqBlk(tree.block_data[PART_HB][1]);
    return st;
}

// P3-9b: keep the per-node geometry in sync with the tree node's bsize. The
// reference sets ctx->blk_geom = get_blk_geom_mds(..., blk_idx_mds) per block;
// the port folds the 64-entry table to the current node's square geometry
// (sq_size is the parent square size in pixels, as utility.c:257 sets it).
// Section 17 rows carry a single bsize, so the bsize guard leaves their
// fixture geometry (and rows) untouched.
void syncGeomForNode(PartCtx* ctx, entropy::BlockSize bsize) {
    if (ctx->geom.bsize != bsize) {
        ctx->geom.bsize = bsize;
        ctx->geom.sq_size = static_cast<std::uint8_t>(entropy::blockSizeWide[bsize]);
        ctx->geom.bwidth = static_cast<std::uint8_t>(entropy::blockSizeWide[bsize]);
        ctx->geom.bheight = static_cast<std::uint8_t>(entropy::blockSizeHigh[bsize]);
    }
    ctx->blk_geom = &ctx->geom;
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
    syncGeomForNode(ctx, pc_tree->bsize);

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
                if (ctx->cb.skipProcessingNsq &&
                    ctx->cb.skipProcessingNsq(ctx->cb.user, ctx, pc_tree, mds, shape, nsi)) {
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

// product_coding_loop.c:676-689 md_update_all_neighbour_arrays_multiple.
// The single-block body (md_update_all_neighbour_arrays :661-674) is the
// PartCallbacks::updateAllNeighbourArrays wall; the shape folds from the
// partition via from_part_to_shape (:678).
void mdUpdateAllNeighbourArraysMultiple(PartCtx* ctx, PartTree* pc_tree) {
    const pipeline::Part shape = pipeline::fromPartToShape[pc_tree->partition];
    const std::uint8_t shape_block_cnt = numNsPerShape[shape];

    for (std::uint32_t blk_it = 0; blk_it < shape_block_cnt; ++blk_it) {
        // Only update neighbour arrays if the current block was tested. This
        // should always be true if we're calling this function, except for
        // blocks outside the picture boundary that are part of a valid shape.
        if (pc_tree->tested_blk[shape][blk_it]) {
            if (ctx->cb.updateAllNeighbourArrays) {
                ctx->cb.updateAllNeighbourArrays(ctx->cb.user, ctx, pc_tree, shape, blk_it);
            }
        }
    }
}

// product_coding_loop.c:10279-10295 get_skip_processing_nsq_block over the
// landed mdc NSQ skip family. The reference reads ctx->shape; the replay
// callback sets it through init_block_data before the call (as test_depth
// does), and the bridge maps the PartCtx / PartTree windows onto the mdc
// carriers.
bool getSkipProcessingNsqBlock(const PartCtx* ctx, const PartTree* tree, const PartScan* mds) {
    const mdc::NsqSkipCtx sc = makeNsqSkipCtx(*ctx);
    const mdc::NsqTree st = makeNsqTree(*tree);
    return mdc::getSkipProcessingNsqBlock(sc, st, ctx->nsq, ctx->nsq_psq_txs, mds->split_flag != 0,
                                         ctx->do_md_recon != 0, ctx->mi_rows, ctx->mi_cols,
                                         *ctx->md_rate_est_ctx);
}

// product_coding_loop.c:10297-10325 eval_sub_depth_skip_cond1 over the landed
// mdc twin.
bool evalSubDepthSkipCond1(const PartCtx* ctx, const PartTree* tree) {
    const mdc::NsqSkipCtx sc = makeNsqSkipCtx(*ctx);
    const mdc::NsqTree st = makeNsqTree(*tree);
    return mdc::evalSubDepthSkipCond1(sc, st, ctx->skip_sub_depth);
}

// product_coding_loop.c:10699-10786 test_split_partition.
bool testSplitPartition(PartCtx* ctx, PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col) {
    const int mi_rows = ctx->mi_rows;
    const int mi_cols = ctx->mi_cols;
    // For properly set MdScan, this should never be true. This check is added
    // as a safeguard, in case we try testing a block that is completely
    // outside the picture boundaries.
    if (mi_row >= mi_rows || mi_col >= mi_cols) {
        return false;
    }
    // If hbd_md is 0, we may still use 10-bit lambda to generate final costs
    // if we are bypassing encdec for 10-bit content.
    const bool used_10bit_at_mds3 = (ctx->encoder_bit_depth > 8) && (ctx->bypass_encdec != 0) &&
                                    (ctx->pd_pass == 1) && (ctx->do_md_recon != 0);
    const std::uint32_t full_lambda = /* SVT_EFFECTIVE_HBD_MD */ false || used_10bit_at_mds3
        ? ctx->full_sb_lambda_md[1]
        : ctx->full_sb_lambda_md[0];
    std::int64_t above_split_rate = mdc::partitionRateCost(
        *ctx->md_rate_est_ctx, pc_tree->bsize, mi_row, mi_col, ctx->mi_rows, ctx->mi_cols, pc_tree->left_part_ctx,
        pc_tree->above_part_ctx, l16_rdo::PARTITION_SPLIT);

    // If not using accurate partition rate, bias against splitting by
    // increasing the rate of SPLIT partition.
    if (!ctx->use_accurate_part_ctx) {
        above_split_rate *= 2;
    }
    std::int64_t split_cost = rdCost(full_lambda, static_cast<std::uint64_t>(above_split_rate), 0);

    bool last_quad_valid = true;
    const int mi_step = l16_rdo::miSizeWide[pc_tree->bsize] / 2;
    for (int i = 0; i < kSubPartitionsSplit; ++i) {
        const int x_idx = (i & 1) * mi_step;
        const int y_idx = (i >> 1) * mi_step;

        // If block fully outside pic, don't process.
        if (mi_row + y_idx >= mi_rows || mi_col + x_idx >= mi_cols) {
            // If any quadrant is out of bounds, the last quadrant will be
            // invalid.
            last_quad_valid = false;
            continue;
        }

        // Check current depth cost; if larger than parent, exit early.
        if (pc_tree->rdc_valid) {
            assert(!ctx->pred_depth_only && "In pred depth only mode, parent depth cost should be unavailable");
            const std::uint32_t th = (i == 0)
                ? (ctx->depth_split_cost_th == 0 ? 1000 : ctx->depth_split_cost_th)
                : (ctx->depth_early_exit_th == 0 ? 1000 : ctx->depth_early_exit_th);
            if ((pc_tree->rdc_rd_cost * th * ctx->parent_cost_bias) <= (split_cost * 1000 * 1000)) {
                return false;
            }
        }

        const bool valid_split_partition =
            pickPartition(ctx, mds->split[i], pc_tree->split[i], mi_row + y_idx, mi_col + x_idx);

        if (!valid_split_partition) {
            // If split is invalid, then exit (all split quadrants must be
            // valid for split to be selected).
            return false;
        }
        split_cost += pc_tree->split[i]->rdc_rd_cost;
    }

    // Only get here if all partitions are valid (and/or out of bounds).
    PartTree* array_update_part = pc_tree;
    if (pc_tree->rdc_valid && (ctx->parent_cost_bias * pc_tree->rdc_rd_cost <= split_cost * 1000)) {
        pc_tree->rdc_valid = 1;
    } else {
        pc_tree->rdc_rd_cost = split_cost;
        pc_tree->rdc_valid = 1;
        pc_tree->partition = l16_rdo::PARTITION_SPLIT;
        array_update_part = last_quad_valid ? pc_tree->split[3] : nullptr;
    }

    // When current depth is selected, this array update is for the 3rd
    // quadrant (which is not updated in pickPartition to avoid redundant
    // copies). Check that the block is available, since it may be an out of
    // bounds block (the previous, in bound, quadrants would have updated the
    // relevant neighbour arrays in pickPartition) and check that it is not
    // further subdivided, in which case the neighbour arrays would already be
    // updated.
    if (array_update_part && array_update_part->partition != l16_rdo::PARTITION_SPLIT) {
        mdUpdateAllNeighbourArraysMultiple(ctx, array_update_part);
    }

    return true;
}

// product_coding_loop.c:10944-10991 svt_aom_pick_partition.
bool pickPartition(PartCtx* ctx, PartScan* mds, PartTree* pc_tree, int mi_row, int mi_col) {
    pc_tree->mi_row = mi_row;
    pc_tree->mi_col = mi_col;
    pc_tree->rdc_valid = 0;

    // Update the left and above partition neighbours for the square block,
    // which are used to derive the partition rate.
    if (ctx->leaf_partition_na) {
        updatePartNeighs(*ctx->leaf_partition_na, mi_row, mi_col, &pc_tree->left_part_ctx, &pc_tree->above_part_ctx);
    }

    // Test current depth if shapes are set to be tested.
    if (mds->tot_shapes) {
        testDepth(ctx, mds, pc_tree, mi_row, mi_col);

        if (ctx->skip_sub_depth.enabled && ctx->geom.sq_size <= ctx->skip_sub_depth.max_size &&
            mds->split_flag &&  // could be further split
            pc_tree->tested_blk[PART_N][0] &&  // valid block
            evalSubDepthSkipCond1(ctx, pc_tree)) {
            mds->split_flag = 0;
        }

        // Now have checked all d1 blocks, so update d2 info.
        if (ctx->copied_neigh_arrays && mds->split_flag) {
            // Copy data for SQ block.
            if (ctx->cb.copyNeighbourArrays) {
                ctx->cb.copyNeighbourArrays(ctx->cb.user, ctx, pc_tree, kNsqNeighborArrayIndex, kMdNeighborArrayIndex,
                                            pc_tree->bsize, mi_row, mi_col);
            }
        }

        ctx->copied_neigh_arrays = 0;
    }

    // Test lower depths if flagged to be tested.
    if (mds->split_flag) {
        const bool valid_part = testSplitPartition(ctx, mds, pc_tree, mi_row, mi_col);
        if (!valid_part && pc_tree->rdc_valid) {
            mdUpdateAllNeighbourArraysMultiple(ctx, pc_tree);
        }
    } else if (pc_tree->rdc_valid && mds->index < 3) {
        mdUpdateAllNeighbourArraysMultiple(ctx, pc_tree);
    }

    return pc_tree->rdc_valid != 0;
}

}  // namespace mdp
}  // namespace pipeline
