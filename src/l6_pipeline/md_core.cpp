// l6_pipeline::mdc - see md_core.h for the carrier conventions and the
// park list.
#include "md_core.h"
#include "md_cfl.h"

#include <algorithm>
#include <limits>
#include <cassert>
#include <cstring>

#include <md_slices.h>
#include <mode_config.h>
#include <motion.h>
#include <motion_search.h>
#include <packunpack.h>
#include <picops.h>
#include <subpel.h>
#include <transform.h>
#include <transform_hbd.h>
#include <utility.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include <rd_cost.h>
#include "rd_dist.h"
#include "full_mode_decision.h"
#pragma warning(pop)

namespace pipeline {
namespace mdc {

// me_sb_results.h:25 SQUARE_PU_COUNT + motion_estimation.h:97-:130, the
// three PU tables verbatim.
const std::uint32_t partitionWidth[kSquarePuCount] = {
    64,
    32, 32, 32, 32,
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};
const std::uint32_t partitionHeight[kSquarePuCount] = {
    64,
    32, 32, 32, 32,
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};
const std::uint32_t puSearchIndexMap[kSquarePuCount][2] = {
    {0, 0},
    {0, 0},  {32, 0}, {0, 32}, {32, 32},
    {0, 0},  {16, 0}, {32, 0}, {48, 0},
    {0, 16}, {16, 16}, {32, 16}, {48, 16},
    {0, 32}, {16, 32}, {32, 32}, {48, 32},
    {0, 48}, {16, 48}, {32, 48}, {48, 48},
    {0, 0},  {8, 0},  {16, 0}, {24, 0}, {32, 0}, {40, 0}, {48, 0}, {56, 0},
    {0, 8},  {8, 8},  {16, 8}, {24, 8}, {32, 8}, {40, 8}, {48, 8}, {56, 8},
    {0, 16}, {8, 16}, {16, 16}, {24, 16}, {32, 16}, {40, 16}, {48, 16}, {56, 16},
    {0, 24}, {8, 24}, {16, 24}, {24, 24}, {32, 24}, {40, 24}, {48, 24}, {56, 24},
    {0, 32}, {8, 32}, {16, 32}, {24, 32}, {32, 32}, {40, 32}, {48, 32}, {56, 32},
    {0, 40}, {8, 40}, {16, 40}, {24, 40}, {32, 40}, {40, 40}, {48, 40}, {56, 40},
    {0, 48}, {8, 48}, {16, 48}, {24, 48}, {32, 48}, {40, 48}, {48, 48}, {56, 48},
    {0, 56}, {8, 56}, {16, 56}, {24, 56}, {32, 56}, {40, 56}, {48, 56}, {56, 56},
};

// definitions.h:457 ROUND_POWER_OF_TWO (the local-helper precedent).
static std::int64_t roundPowerOfTwo64(std::int64_t value, int n) {
    return (value + (((std::int64_t)1 << n) >> 1)) >> n;
}

// rd_cost.h:36-38 RDCOST (forward decl; defined beside the fast-loop spans).
static std::int64_t rdCost(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist);

// rd_cost.c:1822-:1867 svt_aom_partition_rate_cost. mi_size_wide_log2 (the
// common_utils.c:211 table) folds to getMsb(miSizeWide) for the square
// bsizes the reference's assert admits.
std::int64_t partitionRateCost(const l16_rdo::MdRateEstimationContext& me, entropy::BlockSize bsize, int mi_row,
                               int mi_col, int cm_mi_rows, int cm_mi_cols, std::uint8_t left_ctx,
                               std::uint8_t above_ctx, l16_rdo::PartitionType p) {
    if (bsize < entropy::BLOCK_8X8) {
        return 0;
    }
    assert(l16_rdo::miSizeWide[bsize] == l16_rdo::miSizeHigh[bsize]);

    const int hbs = l16_rdo::miSizeWide[bsize] >> 1;
    const int has_rows = (mi_row + hbs) < cm_mi_rows;
    const int has_cols = (mi_col + hbs) < cm_mi_cols;
    // Don't consider invalid partitions or blocks outside the picture
    if (!has_rows && !has_cols) {
        return 0;
    }

    const int bsl = l14_utility::getMsb(l16_rdo::miSizeWide[bsize]) - 1;
    assert(bsl >= 0);

    const int above = (above_ctx >> bsl) & 1, left = (left_ctx >> bsl) & 1;
    const std::uint32_t context_index = static_cast<std::uint32_t>((left * 2 + above) + bsl * 4 /* PARTITION_PLOFFSET */);

    std::uint64_t split_rate = 0;

    if (has_rows && has_cols) {
        split_rate = static_cast<std::uint64_t>(me.partitionFacBits[context_index][p]);
    } else if (!has_rows && has_cols) {
        // 8x8 blocks will not use the split_or_horz or the split_or_vert partition CDFs, per
        // section 8.3.2 of the AV1 spec (Cdf selection process).  Therefore, only update partition ctx 4+,
        // which corresponds to the partition CDFs for 16x16 and larger blocks
        assert(bsize != entropy::BLOCK_8X8);
        split_rate = bsize == entropy::BLOCK_128X128
            ? static_cast<std::uint64_t>(me.partitionVertAlike128FacBits[context_index][p == l16_rdo::PARTITION_SPLIT])
            : static_cast<std::uint64_t>(me.partitionVertAlikeFacBits[context_index][p == l16_rdo::PARTITION_SPLIT]);
    } else {
        // 8x8 blocks will not use the split_or_horz or the split_or_vert partition CDFs, per
        // section 8.3.2 of the AV1 spec (Cdf selection process).  Therefore, only update partition ctx 4+,
        // which corresponds to the partition CDFs for 16x16 and larger blocks
        assert(bsize != entropy::BLOCK_8X8);
        split_rate = bsize == entropy::BLOCK_128X128
            ? static_cast<std::uint64_t>(me.partitionHorzAlike128FacBits[context_index][p == l16_rdo::PARTITION_SPLIT])
            : static_cast<std::uint64_t>(me.partitionHorzAlikeFacBits[context_index][p == l16_rdo::PARTITION_SPLIT]);
    }

    return static_cast<std::int64_t>(split_rate);
}

// product_coding_loop.c:9632-:9769 update_skip_nsq_based_on_split_rate.
bool updateSkipNsqBasedOnSplitRate(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls, bool split_flag,
                                   bool do_md_recon, int cm_mi_rows, int cm_mi_cols,
                                   const l16_rdo::MdRateEstimationContext& me) {
    const pipeline::Part shape = ctx.shape;
    const int sq_size = static_cast<int>(ctx.sq_size);

    // return immediately if SQ, or NSQ but Parent not available
    if (shape == pipeline::PART_N || !tree.testedN0) {
        return false;
    }

    // if hbd_md is 0, we may still use 10bit lambda to generate final costs if we are bypassing encdec for 10bit content.
    const bool used_10bit_at_mds3 = (ctx.encoder_bit_depth_gt_8 && ctx.bypass_encdec && ctx.pd_pass == 1 &&
                                     do_md_recon);
    const std::uint32_t full_lambda = ctx.hbd_md || used_10bit_at_mds3 ? ctx.full_sb_lambda_md[1]
                                                                       : ctx.full_sb_lambda_md[0];
    std::uint32_t nsq_split_cost_th = ctrls.nsq_split_cost_th;
    // Get the rate cost of splitting into the current NSQ shape.
    // If the cost of the split rate is significant, then the shape is unlikely to be selected.
    if (nsq_split_cost_th) {
        if (sq_size <= 16) {
            nsq_split_cost_th = nsq_split_cost_th - ctrls.rate_th_offset_lte16 > 1
                ? nsq_split_cost_th - ctrls.rate_th_offset_lte16
                : 1;
        }
        const std::uint64_t split_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx,
                              static_cast<l16_rdo::PartitionType>(pipeline::fromShapeToPart[shape])));
        const std::int64_t part_cost = rdCost(full_lambda, split_rate, 0);

        if (static_cast<std::uint64_t>(part_cost) * 1000 > tree.n0.cost * nsq_split_cost_th) {
            return true;
        }
    }
    std::uint32_t H_vs_V_split_rate_th = ctrls.H_vs_V_split_rate_th;
    // Skip H/V if the rate cost of signaling H/V is significantly bigger than the rate cost of signaling V/H
    if (H_vs_V_split_rate_th && (shape == pipeline::PART_H || shape == pipeline::PART_V)) {
        if (sq_size <= 16) {
            H_vs_V_split_rate_th += ctrls.rate_th_offset_lte16;
        }
        const std::uint64_t H_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx, l16_rdo::PARTITION_HORZ));
        const std::int64_t H_rate_cost = rdCost(full_lambda, H_rate, 0);

        const std::uint64_t V_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx, l16_rdo::PARTITION_VERT));
        const std::int64_t V_rate_cost = rdCost(full_lambda, V_rate, 0);

        if (shape == pipeline::PART_H &&
            static_cast<std::uint64_t>(H_rate_cost) * H_vs_V_split_rate_th > static_cast<std::uint64_t>(V_rate_cost) * 100) {
            return true;
        }

        if (shape == pipeline::PART_V &&
            static_cast<std::uint64_t>(V_rate_cost) * H_vs_V_split_rate_th > static_cast<std::uint64_t>(H_rate_cost) * 100) {
            return true;
        }
    }
    std::uint32_t non_HV_split_rate_th = ctrls.non_HV_split_rate_th;
    // Skip non-H/V if the rate cost of signaling the shape is significantly bigger than the rate cost of signaling the current best shape
    if (non_HV_split_rate_th && !(shape == pipeline::PART_H || shape == pipeline::PART_V)) {
        if (sq_size <= 16) {
            non_HV_split_rate_th += ctrls.rate_th_offset_lte16;
        }
        const std::uint64_t part_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx,
                              static_cast<l16_rdo::PartitionType>(pipeline::fromShapeToPart[shape])));
        const std::int64_t part_cost = rdCost(full_lambda, part_rate, 0);

        const std::uint64_t best_part_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx, tree.partition));
        const std::int64_t best_part_cost = rdCost(full_lambda, best_part_rate, 0);

        if (static_cast<std::uint64_t>(part_cost) * non_HV_split_rate_th >
            static_cast<std::uint64_t>(best_part_cost) * 100) {
            return true;
        }
    }
    std::uint32_t lower_depth_split_cost_th = ctrls.lower_depth_split_cost_th;
    // Skip testing NSQ shapes at this depth if the rate cost of splitting is very low (assuming a lower depth is available for splitting)
    if (lower_depth_split_cost_th && split_flag) {
        if (sq_size <= 16) {
            lower_depth_split_cost_th += ctrls.rate_th_offset_lte16;
        }
        const std::uint64_t split_rate = static_cast<std::uint64_t>(
            partitionRateCost(me, tree.bsize, tree.mi_row, tree.mi_col, cm_mi_rows, cm_mi_cols, tree.left_part_ctx,
                              tree.above_part_ctx, l16_rdo::PARTITION_SPLIT));
        const std::int64_t split_cost = rdCost(full_lambda, split_rate, 0);
        if (static_cast<std::uint64_t>(split_cost) * 10000 < tree.n0.cost * lower_depth_split_cost_th) {
            return true;
        }
    }
    const std::uint32_t component_multiple_th = ctrls.component_multiple_th;
    // Skip testing NSQ shapes at this depth if the rate cost of splitting is very low (assuming a lower depth is available for splitting)
    if (component_multiple_th) {
        const std::int64_t parent_rate_cost = rdCost(full_lambda, tree.n0.total_rate, 0);
        const std::int64_t parent_dist_cost = rdCost(full_lambda, 0, tree.n0.full_dist);

        const std::int64_t max_comp = parent_rate_cost > parent_dist_cost ? parent_rate_cost : parent_dist_cost;
        const std::int64_t min_comp = parent_rate_cost > parent_dist_cost ? parent_dist_cost : parent_rate_cost;

        if (static_cast<std::uint64_t>(max_comp) > static_cast<std::uint64_t>(component_multiple_th) *
                                                       static_cast<std::uint64_t>(min_comp)) {
            return true;
        }
    }
    return false;
}

// rd_cost.h:36-38 ABS (definitions.h ABS(x) = ((x) < 0 ? -(x) : (x))).
static std::int64_t abs64(std::int64_t x) {
    return x < 0 ? -x : x;
}

// The reference's IMPLIES (definitions.h).
#define IMPLIES(a, b) (!(a) || (b))

// definitions.h:319-321 ROUND_UV.
static std::uint32_t flRuv(std::uint32_t x) {
    return (x >> 3) << 3;
}

// definitions.h DIVIDE_AND_ROUND (product_coding_loop.c:47 DIVIDE_AND_ROUND
// via the local constant; the macro is (a + (b >> 1)) / b).
static std::uint64_t divideAndRound64(std::uint64_t a, std::uint64_t b) {
    return (a + (b >> 1)) / b;
}

// definitions.h:784-786 is_intra_class.
static bool isIntraClass(std::uint32_t c) {
    return c == 0 || c == 3 || c == 4;
}

// definitions.h:1595-1597 is_intra_mode (the mdStage2 txt arm; the
// forward decl - the definition sits beside the fast-loop spans).
static bool isIntraMode(l16_rdo::PredictionMode mode);

// The vf_hbd_10 slot (av1me.h:60); the definition sits beside the
// fast-loop spans - forward decl for the uv-mode search spans above.
static std::uint32_t mefnVfHbd10(const std::uint16_t* pred, std::uint32_t predStride, const std::uint16_t* src,
                                 std::uint32_t srcStride, std::uint32_t w, std::uint32_t h, std::uint32_t* sse);

// product_coding_loop.c:6964-:6983 md_stage_1.
void mdStage1(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    // Set MD Staging full_loop_core settings
    ctx->mds_do_txs = false;
    ctx->mds_do_txt = false;

    ctx->mds_do_spatial_sse = ctx->spatialSseLevel <= SSSE_MDS1;
    ctx->mds_fast_coeff_est_level = (ctx->pd_pass == 1) ? 1 : ctx->rateEstPd0FastCoeffEstLevel;
    ctx->mds_subres_step = ctx->subresStep;
    ctx->mds_do_chroma = false;
    ctx->mds_do_ifs = (ctx->ifs_level == IFS_MDS1);
    ctx->mds_do_rdoq = false;
    for (std::uint32_t cand_cnt = 0; cand_cnt < ctx->md_stage_1_count[ctx->target_class]; cand_cnt++) {
        const std::uint32_t cand_bf_index = ctx->candBuffIndices[ctx->target_class][cand_cnt];
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[cand_bf_index];
        (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)(ctx, cand_bf, input_pic, input_origin_index);
    }
}

// product_coding_loop.c:6985-:7018 md_stage_2.
void mdStage2(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, const MdLosslessSeg& lossless,
              std::int8_t segment_id) {
    // If IFS is set to MDS1, but MDS1 is bypassed, perform IFS in MDS2 instead. Note if ctx->perform_mds1 is false, MDS2 is also skipped
    ctx->mds_do_ifs = (ctx->ifs_level == IFS_MDS2 ||
                       (ctx->ifs_level == IFS_MDS1 && (!ctx->performMds1 || ctx->bypassMdStage1)));
    ctx->mds_do_txs = false;
    ctx->mds_do_rdoq = false;
    ctx->mds_do_spatial_sse = ctx->spatialSseLevel <= SSSE_MDS2;
    // If MDS2 is the first MD stage to use spatial SSE, we must test every candidate (typically
    // inter candidates are skipped in MDS2 because the features are the same as those used in MDS1.
    const bool first_ssse_mds = ctx->spatialSseLevel == SSSE_MDS2;
    ctx->mds_fast_coeff_est_level = (ctx->pd_pass == 1) ? 1 : ctx->rateEstPd0FastCoeffEstLevel;
    ctx->mds_subres_step = (ctx->pd_pass == 1) ? 0 : ctx->subresStep;
    ctx->mds_do_chroma = false;
    // Set MD Staging full_loop_core settings
    for (std::uint32_t cand_cnt = 0; cand_cnt < ctx->mdStage2Count[ctx->target_class]; cand_cnt++) {
        std::uint32_t cand_bf_idx = ctx->candBuffIndices[ctx->target_class][cand_cnt];
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[cand_bf_idx];
        MdCand* cand = cand_bf->cand;
        // There is no difference between MDS1/MDS2 for inter candidates, so no need to recompute.
        // If spatial SSE is used in MDS2 (but not MDS1) we must check all candidates, otherwise the inter vs. intra cost
        // will be inaccurate. If IFS is performed in MDS2, we much test all inter candidates.
        if (isInterMode(cand->mode) && !ctx->mds_do_ifs && !first_ssse_mds) {
            continue;
        }
        ctx->mds_do_txt = l16_rdo::isLosslessSegment(lossless.lossless_cfg, lossless.lossless, lossless.seg_enabled,
                                                     segment_id)
            ? 0
            : isIntraMode(cand->mode) ? ctx->txtEnabled : 0;

        (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)(ctx, cand_bf, input_pic, input_origin_index);
    }
}

// product_coding_loop.c:7047-:7061 md_stage_3_pd0.
void mdStage3Pd0(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index,
                 std::uint32_t blk_origin_index) {
    MdCandBf* cand_bf = ctx->cand_bf_ptr_array[ctx->mds0_best_idx];

    // For 8x8 blocks, can't use 4x subsampling b/c no 8x2 transform
    ctx->mds_subres_step = ctx->geom.sq_size >= 16 ? ctx->subresStep : (1 < ctx->subresStep ? 1 : ctx->subresStep);

    assert(IMPLIES(ctx->mds_subres_step == 2, ctx->geom.sq_size >= 16));
    assert(IMPLIES(ctx->mds_subres_step == 1, ctx->geom.sq_size >= 8));

    ctx->fullLoopPd0Fn(ctx, cand_bf, input_pic, input_origin_index, blk_origin_index);
}

// product_coding_loop.c:7066-:7082 md_stage_3_light_pd1.
void mdStage3LightPd1(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    MdCandBf* cand_bf = ctx->cand_bf_ptr_array[ctx->mds0_best_idx];

    // chroma is performed for all blocks b/c LDP1 assumes 4xN/Nx4 blocks are disabled (blk_geom->has_uv assumed true)
    ctx->mds_do_chroma = true;
    ctx->uv_intra_comp_only = true;
    // If EncDec is bypassed, disable features affecting the TX that are usually disabled in EncDec
    if (ctx->bypass_encdec) {
        ctx->rdoqSkipUv = 0;
        ctx->rdoqDctDctOnly = 0;
    }
    ctx->mds_do_rdoq = true;
    ctx->mds_fast_coeff_est_level = 1;
    ctx->mds_subres_step = 0;
    // The light-PD1 full loop: the test seam (fullLoopLightPd1Fn) is honored
    // when set; the default binds the real fullLoopCoreLightPd1 (the lpd1
    // TX-skip decision family wired in the function body).
    (ctx->fullLoopLightPd1Fn ? ctx->fullLoopLightPd1Fn : &fullLoopCoreLightPd1)(ctx, cand_bf, input_pic,
                                                                              input_origin_index);
}

// product_coding_loop.c:7020-:7045 update_intra_chroma_mode.
void updateIntraChromaMode(FlCtx* ctx, MdCandBf* cand_bf) {
    MdCand* cand = cand_bf->cand;
    const std::uint8_t is_inter = (isInterMode(cand->mode) || cand->use_intrabc);
    if (!is_inter && ctx->geom.sq_size < 128 && ctx->has_uv) {
        // If palette is used for the chroma mode (currently not supported) the intra_chroma_mode must be UV_DC_PRED
        assert(cand->palette_colors == nullptr || cand->palette_size[1] == 0);

        const std::uint8_t intra_chroma_mode = ctx->bestUvMode[cand->mode];
        const std::int32_t angle_delta = ctx->bestUvAngle[cand->mode];

        if (cand->uv_mode != intra_chroma_mode || cand->angle_delta_uv != static_cast<std::int8_t>(angle_delta)) {
            // Update intra_chroma_mode
            cand->uv_mode = intra_chroma_mode;
            cand->angle_delta_uv = static_cast<std::int8_t>(angle_delta);

            // Update transform_type_uv
            const entropy::TxSize tx_size_uv =
                pipeline::av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);
            cand->transform_type_uv = static_cast<std::uint8_t>(
                l16_rdo::getIntraUvTxType(cand->uv_mode, tx_size_uv, ctx->reducedTxSet));

            // Update fast_chroma_rate
            cand_bf->fast_chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, true);
        }
    }
}

// product_coding_loop.c:7248-:7430 search_best_mds3_uv_mode. The injected
// candidates live at ctx->fast_cand_array[ppcs->max_can_count + i]; the
// full-loop buffers at ctx->cand_bf_ptr_array[ctx->max_nics + i].
void searchBestMds3UvMode(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                          std::uint32_t input_cr_origin_in_index, std::uint32_t cu_chroma_origin_index,
                          std::uint32_t full_cand_count, const MdLosslessSeg& lossless) {
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];  // SVT_EFFECTIVE_HBD_MD == 0
    const entropy::TxSize tx_size_uv = pipeline::av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);

    std::uint64_t coeff_rate[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};
    std::uint64_t distortion[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};

    MdCand* cand_array = ctx->fast_cand_array;
    const std::uint32_t start_fast_buffer_index = ctx->max_can_count;
    const std::uint32_t start_full_buffer_index = ctx->max_nics;
    std::uint32_t uv_mode_total_count = start_fast_buffer_index;

    MdCandBf** cand_bf_ptr_array = ctx->cand_bf_ptr_array;

    std::uint8_t tested_uv_modes[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};
    // Prepare the candidates to test
    for (std::uint32_t full_loop_cand_idx = 0; full_loop_cand_idx < full_cand_count + 1; ++full_loop_cand_idx) {
        if (full_loop_cand_idx < full_cand_count) {
            const std::uint32_t full_cand_index = ctx->bestCandidateIndexArray[full_loop_cand_idx];
            MdCandBf* full_cand_bf = cand_bf_ptr_array[full_cand_index];
            MdCand* full_cand = full_cand_bf->cand;

            // Don't consider candidate if it's inter. UV_DC_PRED will always be tested and will be
            // injected automatically as the final candidate, so don't need to add it.
            if (isInterMode(full_cand->mode) || full_cand->use_intrabc ||
                full_cand->uv_mode == l16_rdo::UV_DC_PRED) {
                continue;
            }

            // CFL is tested in MDS3, so the intra_chroma_mode should not be CFL at this stage
            assert(full_cand->uv_mode != l16_rdo::UV_CFL_PRED);
            // Don't add duplicate types
            if (tested_uv_modes[full_cand->uv_mode]
                               [MAX_ANGLE_DELTA + full_cand->angle_delta_uv] != 0) {
                continue;
            }
            tested_uv_modes[full_cand->uv_mode]
                           [MAX_ANGLE_DELTA + full_cand->angle_delta_uv] = 1;

            cand_array[uv_mode_total_count].uv_mode = full_cand->uv_mode;
            cand_array[uv_mode_total_count].angle_delta_uv = full_cand->angle_delta_uv;
        } else {
            // Always test DC, which is injected during the last pass
            assert(full_loop_cand_idx == full_cand_count);
            cand_array[uv_mode_total_count].uv_mode = l16_rdo::UV_DC_PRED;
            cand_array[uv_mode_total_count].angle_delta_uv = 0;
        }

        cand_array[uv_mode_total_count].use_intrabc = 0;
        cand_array[uv_mode_total_count].angle_delta_y = 0;
        cand_array[uv_mode_total_count].mode = l16_rdo::DC_PRED;
        cand_array[uv_mode_total_count].tx_depth = 0;
        cand_array[uv_mode_total_count].palette_colors = nullptr;
        cand_array[uv_mode_total_count].palette_size[0] = 0;
        cand_array[uv_mode_total_count].palette_size[1] = 0;
        cand_array[uv_mode_total_count].filter_intra_mode = 5 /* FILTER_INTRA_MODES */;
        cand_array[uv_mode_total_count].cfl_alpha_signs = 0;
        cand_array[uv_mode_total_count].cfl_alpha_idx = 0;
        cand_array[uv_mode_total_count].ref_frame[0] = INTRA_FRAME;
        cand_array[uv_mode_total_count].ref_frame[1] = -1;  // NONE_FRAME
        cand_array[uv_mode_total_count].motion_mode = 0;   // SIMPLE_TRANSLATION
        cand_array[uv_mode_total_count].transform_type_uv = static_cast<std::uint8_t>(
            l16_rdo::getIntraUvTxType(cand_array[uv_mode_total_count].uv_mode, tx_size_uv, ctx->reducedTxSet));
        if (l16_rdo::isLosslessSegment(lossless.lossless_cfg, lossless.lossless, lossless.seg_enabled,
                                       ctx->segmentId) &&
            cand_array[uv_mode_total_count].transform_type_uv != 0) {  // DCT_DCT
            continue;
        }
        uv_mode_total_count++;
    }
    uv_mode_total_count = uv_mode_total_count - start_fast_buffer_index;

    ctx->mds_do_rdoq = 1;
    ctx->mds_do_spatial_sse = ctx->spatialSseLevel <= SSSE_MDS3 ? 1 : 0;
    ctx->mds_fast_coeff_est_level = 1;
    ctx->uv_intra_comp_only = 1;
    // This function is only for searching chroma, so it is expected that chroma is valid for this block
    assert(ctx->has_uv && ctx->uv_mode <= kChromaMode1);
    ctx->mds_do_chroma = 1;

    // Perform full-loop search for all UV modes
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        MdCand* cand = cand_bf->cand = &ctx->fast_cand_array[uv_mode_count + start_fast_buffer_index];

        ctx->predTable[isInterMode(cand->mode) ? 1 : 0](*ctx, *cand_bf);

        const std::uint16_t cb_qindex = ctx->qp_index;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        std::uint64_t cb_full_distortion[2][2] = {};
        std::uint64_t cr_full_distortion[2][2] = {};

        // Cb Residual
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                       cand_bf->pred.u_buf, cu_chroma_origin_index, cand_bf->pred.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), cu_chroma_origin_index,
                       cand_bf->residual.u_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);

        // Cr Residual
        residualKernel(input_pic.v_buf, input_cr_origin_in_index, input_pic.v_stride,
                       cand_bf->pred.v_buf, cu_chroma_origin_index, cand_bf->pred.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), cu_chroma_origin_index,
                       cand_bf->residual.v_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);

        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, 1 /* COMPONENT_CHROMA */,
                         cb_qindex, cb_full_distortion, cr_full_distortion, &cb_coeff_bits,
                         &cr_coeff_bits, true);

        coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] = cb_coeff_bits + cr_coeff_bits;
        distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_full_distortion[0][0] + cr_full_distortion[0][0];  // DIST_SSD x DIST_CALC_RESIDUAL
    }  // End full loop

    // Loop over all available luma intra modes, then loop over all uv_modes to
    // derive the best uv_mode for a given intra mode
    std::memset(tested_uv_modes, 0, (l16_rdo::UV_PAETH_PRED + 1) * ((MAX_ANGLE_DELTA << 1) + 1) * sizeof(tested_uv_modes[0][0]));
    for (std::uint32_t full_loop_cand_idx = 0; full_loop_cand_idx < full_cand_count; ++full_loop_cand_idx) {
        const std::uint32_t full_cand_index = ctx->bestCandidateIndexArray[full_loop_cand_idx];
        MdCandBf* full_cand_bf = cand_bf_ptr_array[full_cand_index];
        MdCand* full_cand = full_cand_bf->cand;

        // Don't consider candidate if it's inter. UV_DC_PRED will always be tested and will be
        // injected automatically as the final candidate, so don't need to add it.
        if (isInterMode(full_cand->mode) || full_cand->use_intrabc) {
            continue;
        }

        // Don't need to re-check modes as cost will be the same. Cost will only depend on luma
        // intra mode, not angle delta, so no need to repeat for different angle deltas
        if (tested_uv_modes[full_cand->mode][0] != 0) {
            continue;
        }
        tested_uv_modes[full_cand->mode][0] = 1;

        const l16_rdo::PredictionMode intra_mode = full_cand->mode;
        ctx->bestUvCost[intra_mode] = ~0ULL;
        for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
            MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
            MdCand* cand = cand_bf->cand =
                &ctx->fast_cand_array[uv_mode_count + start_fast_buffer_index];

            // Update the luma intra mode, as it affects the chroma mode rate
            cand->mode = intra_mode;
            cand_bf->fast_chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, false);

            const std::uint64_t rate =
                coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] +
                cand_bf->fast_chroma_rate;

            const std::uint64_t uv_cost = static_cast<std::uint64_t>(rdCost(
                full_lambda, rate, distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv]));

            if (uv_cost < ctx->bestUvCost[intra_mode]) {
                ctx->bestUvMode[intra_mode] = cand->uv_mode;
                ctx->bestUvAngle[intra_mode] = cand->angle_delta_uv;
                ctx->bestUvCost[intra_mode] = uv_cost;
            }
        }
    }

    ctx->indUvAvail = 1;
}

// product_coding_loop.c:7466-:7734 search_best_independent_uv_mode. The fast
// loop (variance) -> bubble sort -> fast-cost reset -> nfl_count -> DC
// injection -> full loop -> best-mode selection.
void searchBestIndependentUvMode(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                                 std::uint32_t input_cr_origin_in_index, std::uint32_t cu_chroma_origin_index,
                                 const MdLosslessSeg& lossless) {
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];  // SVT_EFFECTIVE_HBD_MD == 0
    const entropy::TxSize tx_size_uv = pipeline::av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);

    std::uint64_t coeff_rate[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};
    std::uint64_t distortion[l16_rdo::UV_PAETH_PRED + 1][(MAX_ANGLE_DELTA << 1) + 1] = {};

    MdCand* cand_array = ctx->fast_cand_array;
    const std::uint32_t start_fast_buffer_index = ctx->max_can_count;
    const std::uint32_t start_full_buffer_index = ctx->max_nics;
    std::uint32_t uv_mode_total_count = start_fast_buffer_index;

    const std::uint8_t uv_mode_end = ctx->intra_mode_end;
    const std::uint8_t uv_mode_start = l16_rdo::UV_DC_PRED;
    const bool use_angle_delta =
        ctx->angular_pred_level ? (l16_rdo::useAngleDelta(static_cast<l16_rdo::BlockSize>(ctx->geom.bsize)) != 0) : false;
    const std::uint8_t disable_angle_prediction = (ctx->angular_pred_level == 0) ? 1 : 0;
    const int uv_angle_delta_shift = 1;
    std::uint8_t directional_mode_skip_mask[l16_rdo::INTRA_MODES] = {};
    // For aggressive angular levels, don't test angular candidate for certain modes
    if (ctx->angular_pred_level >= 4) {
        for (std::uint8_t i = l16_rdo::D45_PRED; i < l16_rdo::INTRA_MODES; ++i) {
            directional_mode_skip_mask[i] = 1;
        }
    }

    // Prepare chroma candidates to be tested
    for (std::uint8_t uv_mode = uv_mode_start; uv_mode <= uv_mode_end; ++uv_mode) {
        // If mode is not directional, or is enabled directional mode, proceed with injection
        if (!l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(uv_mode)) ||
            (!disable_angle_prediction && directional_mode_skip_mask[uv_mode] == 0)) {
            const int uv_angle_delta_candidate_count =
                (use_angle_delta && l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(uv_mode)) &&
                 ctx->angular_pred_level <= 2)
                    ? 7
                    : 1;
            for (int uv_angle_delta_counter = 0; uv_angle_delta_counter < uv_angle_delta_candidate_count;
                 ++uv_angle_delta_counter) {
                const int32_t uv_angle_delta = std::clamp(
                    uv_angle_delta_shift *
                        (uv_angle_delta_candidate_count == 1
                             ? 0
                             : uv_angle_delta_counter - (uv_angle_delta_candidate_count >> 1)),
                    -MAX_ANGLE_DELTA, MAX_ANGLE_DELTA);
                if (ctx->angular_pred_level >= 2 &&
                    (uv_angle_delta == -1 || uv_angle_delta == 1 || uv_angle_delta == -2 ||
                     uv_angle_delta == 2)) {
                    continue;
                }
                cand_array[uv_mode_total_count].use_intrabc = 0;
                cand_array[uv_mode_total_count].angle_delta_uv = 0;
                cand_array[uv_mode_total_count].mode = l16_rdo::DC_PRED;
                cand_array[uv_mode_total_count].uv_mode = uv_mode;
                cand_array[uv_mode_total_count].angle_delta_uv = static_cast<std::int8_t>(uv_angle_delta);
                cand_array[uv_mode_total_count].tx_depth = 0;
                cand_array[uv_mode_total_count].palette_colors = nullptr;
                cand_array[uv_mode_total_count].palette_size[0] = 0;
                cand_array[uv_mode_total_count].palette_size[1] = 0;
                cand_array[uv_mode_total_count].filter_intra_mode = 5 /* FILTER_INTRA_MODES */;
                cand_array[uv_mode_total_count].cfl_alpha_signs = 0;
                cand_array[uv_mode_total_count].cfl_alpha_idx = 0;
                cand_array[uv_mode_total_count].ref_frame[0] = INTRA_FRAME;
                cand_array[uv_mode_total_count].ref_frame[1] = -1;  // NONE_FRAME
                cand_array[uv_mode_total_count].motion_mode = 0;   // SIMPLE_TRANSLATION
                cand_array[uv_mode_total_count].transform_type_uv = static_cast<std::uint8_t>(
                    l16_rdo::getIntraUvTxType(uv_mode, tx_size_uv, ctx->reducedTxSet));
                if (l16_rdo::isLosslessSegment(lossless.lossless_cfg, lossless.lossless,
                                               lossless.seg_enabled, ctx->segmentId) &&
                    cand_array[uv_mode_total_count].transform_type_uv != 0) {  // DCT_DCT
                    continue;
                }
                uv_mode_total_count++;
            }
        }
    }
    uv_mode_total_count = uv_mode_total_count - start_fast_buffer_index;

    // Prepare fast-loop search settings
    ctx->mds_do_rdoq = 1;
    ctx->mds_do_spatial_sse = ctx->spatialSseLevel <= SSSE_MDS3 ? 1 : 0;
    ctx->mds_fast_coeff_est_level = 1;
    ctx->uv_intra_comp_only = 1;
    // This function is only for searching chroma, so it is expected that chroma is valid for this block
    assert(ctx->has_uv && ctx->uv_mode <= kChromaMode1);
    ctx->mds_do_chroma = 1;

    // Perform fast-loop search for all candidates
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        MdCand* cand = cand_bf->cand = &ctx->fast_cand_array[uv_mode_count + start_fast_buffer_index];
        ctx->predTable[isInterMode(cand->mode) ? 1 : 0](*ctx, *cand_bf);
        std::uint32_t chroma_fast_distortion = 0;
        if (!ctx->hbd_md) {
            const VarianceFn vf = mefnVf(ctx->geom.bsize_uv);
            std::uint32_t sse;
            const std::uint8_t* pred_cb = cand_bf->pred.u_buf + cu_chroma_origin_index;
            const std::uint8_t* src_cb = input_pic.u_buf + input_cb_origin_in_index;
            chroma_fast_distortion = vf(pred_cb, cand_bf->pred.u_stride, src_cb, input_pic.u_stride, &sse);

            const std::uint8_t* pred_cr = cand_bf->pred.v_buf + cu_chroma_origin_index;
            const std::uint8_t* src_cr = input_pic.v_buf + input_cr_origin_in_index;
            chroma_fast_distortion += vf(pred_cr, cand_bf->pred.v_stride, src_cr, input_pic.v_stride, &sse);
        } else {
            const std::uint16_t* pred_cb = reinterpret_cast<const std::uint16_t*>(cand_bf->pred.u_buf) +
                                           cu_chroma_origin_index;
            const std::uint16_t* src_cb = reinterpret_cast<const std::uint16_t*>(input_pic.u_buf) +
                                          input_cb_origin_in_index;
            std::uint32_t sse;
            chroma_fast_distortion = mefnVfHbd10(pred_cb, cand_bf->pred.u_stride, src_cb,
                                                 input_pic.u_stride, ctx->geom.bwidth_uv,
                                                 ctx->geom.bheight_uv, &sse);

            const std::uint16_t* pred_cr = reinterpret_cast<const std::uint16_t*>(cand_bf->pred.v_buf) +
                                           cu_chroma_origin_index;
            const std::uint16_t* src_cr = reinterpret_cast<const std::uint16_t*>(input_pic.v_buf) +
                                          input_cr_origin_in_index;
            chroma_fast_distortion += mefnVfHbd10(pred_cr, cand_bf->pred.v_stride, src_cr,
                                                  input_pic.v_stride, ctx->geom.bwidth_uv,
                                                  ctx->geom.bheight_uv, &sse);
        }
        // Do not consider rate @ this stage
        *(cand_bf->fast_cost) = chroma_fast_distortion;
    }

    // Sort uv_mode candidates (in terms of distortion only)
    std::uint32_t* uv_cand_buff_indices = ctx->uv_cand_buff_indices;
    std::memset(uv_cand_buff_indices, 0xFF, ctx->max_nics_uv * sizeof(*uv_cand_buff_indices));

    const std::uint32_t input_buffer_start_idx = start_full_buffer_index;
    const std::uint32_t input_buffer_end_idx = input_buffer_start_idx + uv_mode_total_count - 1;
    std::uint32_t k = 0;
    for (std::uint32_t buffer_index = input_buffer_start_idx; buffer_index <= input_buffer_end_idx;
         buffer_index++, k++) {
        uv_cand_buff_indices[k] = buffer_index;
    }
    for (std::uint32_t i = 0; i < uv_mode_total_count - 1; ++i) {
        for (std::uint32_t j = i + 1; j < uv_mode_total_count; ++j) {
            if (*(ctx->cand_bf_ptr_array[uv_cand_buff_indices[j]]->fast_cost) <
                *(ctx->cand_bf_ptr_array[uv_cand_buff_indices[i]]->fast_cost)) {
                const std::uint32_t buffer_index = uv_cand_buff_indices[i];
                uv_cand_buff_indices[i] = uv_cand_buff_indices[j];
                uv_cand_buff_indices[j] = buffer_index;
            }
        }
    }

    // Reset *(cand_bf->fast_cost)
    for (std::uint32_t uv_mode_count = 0; uv_mode_count < uv_mode_total_count; ++uv_mode_count) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_mode_count + start_full_buffer_index];
        *(cand_bf->fast_cost) = kMaxCuCost;
    }

    // Set number of UV candidates to be tested in the full loop
    std::uint32_t uv_mode_nfl_count =
        ctx->allintra ? (ctx->is_highest_layer ? 16 : 32)
                      : (ctx->is_i_slice ? 64 : (!ctx->is_highest_layer ? 32 : 16));
    uv_mode_nfl_count = std::max(1u, (uv_mode_nfl_count * ctx->uv_nic_scaling_num + 8) / 16);
    uv_mode_nfl_count = std::min(uv_mode_nfl_count, uv_mode_total_count);
    uv_mode_nfl_count = std::max(uv_mode_nfl_count, 1u);
    // Always test UV_DC_PRED in the full loop
    std::uint32_t uv_mode_count = 0;
    for (; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count); ++uv_mode_count) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
        MdCand* cand = cand_bf->cand =
            &ctx->fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                  start_fast_buffer_index];
        if (cand->uv_mode == l16_rdo::UV_DC_PRED) {
            break;
        }
    }
    if (uv_mode_count == uv_mode_nfl_count) {
        // Add DC to be tested at fast loop
        uv_cand_buff_indices[uv_mode_nfl_count] = start_full_buffer_index;  // DC candidate
        uv_mode_nfl_count += 1;
        assert(ctx->fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                    start_fast_buffer_index].uv_mode == l16_rdo::UV_DC_PRED);
        // Re-check bounds of uv_mode_nfl_count
        uv_mode_nfl_count = std::min(uv_mode_nfl_count, uv_mode_total_count);
        uv_mode_nfl_count = std::max(uv_mode_nfl_count, 1u);
    }
    // Full-loop search uv_mode
    for (uv_mode_count = 0; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count);
         ++uv_mode_count) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
        MdCand* cand = cand_bf->cand =
            &ctx->fast_cand_array[uv_cand_buff_indices[uv_mode_count] - start_full_buffer_index +
                                  start_fast_buffer_index];
        const std::uint16_t cb_qindex = ctx->qp_index;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        std::uint64_t cb_full_distortion[2][2] = {};
        std::uint64_t cr_full_distortion[2][2] = {};

        // Cb Residual
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                       cand_bf->pred.u_buf, cu_chroma_origin_index, cand_bf->pred.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), cu_chroma_origin_index,
                       cand_bf->residual.u_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);

        // Cr Residual
        residualKernel(input_pic.v_buf, input_cr_origin_in_index, input_pic.v_stride,
                       cand_bf->pred.v_buf, cu_chroma_origin_index, cand_bf->pred.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), cu_chroma_origin_index,
                       cand_bf->residual.v_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, 1 /* COMPONENT_CHROMA */,
                         cb_qindex, cb_full_distortion, cr_full_distortion, &cb_coeff_bits,
                         &cr_coeff_bits, true);

        coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] = cb_coeff_bits + cr_coeff_bits;
        distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] =
            cb_full_distortion[0][0] + cr_full_distortion[0][0];  // DIST_SSD x DIST_CALC_RESIDUAL
    }

    // Loop over all intra modes, then loop over all uv_modes to derive the best uv_mode for a
    // given intra mode (in term of rate)
    const std::uint8_t intra_mode_end = ctx->intra_mode_end;
    // intra_mode loop (luma mode loop)
    for (std::uint8_t intra_mode = l16_rdo::DC_PRED; intra_mode <= intra_mode_end; ++intra_mode) {
        // If mode is not directional, or is enabled directional mode, proceed with injection
        if (l16_rdo::av1IsDirectionalMode(static_cast<std::int32_t>(intra_mode)) &&
            (disable_angle_prediction || directional_mode_skip_mask[intra_mode])) {
            continue;
        }

        // uv mode loop
        ctx->bestUvCost[intra_mode] = ~0ULL;
        for (uv_mode_count = 0; uv_mode_count < std::min(uv_mode_total_count, uv_mode_nfl_count);
             ++uv_mode_count) {
            MdCandBf* cand_bf = ctx->cand_bf_ptr_array[uv_cand_buff_indices[uv_mode_count]];
            MdCand* cand = &ctx->fast_cand_array[uv_cand_buff_indices[uv_mode_count] -
                                                 start_full_buffer_index + start_fast_buffer_index];
            // Update the luma intra mode, as it affects the chroma mode rate
            cand->mode = static_cast<l16_rdo::PredictionMode>(intra_mode);
            cand_bf->fast_chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, false);

            const std::uint64_t rate =
                coeff_rate[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv] +
                cand_bf->fast_chroma_rate;

            const std::uint64_t uv_cost = static_cast<std::uint64_t>(rdCost(
                full_lambda, rate, distortion[cand->uv_mode][MAX_ANGLE_DELTA + cand->angle_delta_uv]));

            if (uv_cost < ctx->bestUvCost[intra_mode]) {
                ctx->bestUvMode[intra_mode] = cand->uv_mode;
                ctx->bestUvAngle[intra_mode] = cand->angle_delta_uv;
                ctx->bestUvCost[intra_mode] = uv_cost;
            }
        }
    }
    ctx->indUvAvail = 1;
}

// product_coding_loop.c:7084-:7129 md_stage_3.
void mdStage3(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, std::uint32_t cand_total_cnt,
              const MdLosslessSeg& lossless, std::int8_t segment_id) {
    // If EncDec is bypassed, disable features affecting the TX that are usually disabled in EncDec
    if (ctx->bypass_encdec && ctx->pd_pass == 1) {
        ctx->pfShape = 0 /* DEFAULT_SHAPE */;
        ctx->rdoqSkipUv = 0;
        ctx->rdoqDctDctOnly = 0;
    }

    // If IFS is set to a previous MD stage, but that MD stage is bypassed, perform IFS in MDS3 instead
    ctx->mds_do_ifs = (ctx->ifs_level == IFS_MDS3 ||
                       (ctx->ifs_level == IFS_MDS1 &&
                        (!ctx->performMds1 || (ctx->bypassMdStage1 && ctx->bypassMdStage2))) ||
                       (ctx->ifs_level == IFS_MDS2 && (!ctx->performMds1 || ctx->bypassMdStage2)));
    ctx->mds_do_txs = ctx->txsEnabled;
    ctx->mds_do_rdoq = true;
    ctx->mds_do_spatial_sse = ctx->spatialSseLevel <= SSSE_MDS3;
    ctx->mds_fast_coeff_est_level = (ctx->pd_pass == 1) ? 1 : ctx->rateEstPd0FastCoeffEstLevel;
    ctx->mds_subres_step = (ctx->pd_pass == 1) ? 0 : ctx->subresStep;
    ctx->mds_do_chroma = (ctx->has_uv && ctx->uv_mode <= kChromaMode1) ? true : false;
    for (std::uint32_t cand_cnt = 0; cand_cnt < cand_total_cnt; cand_cnt++) {
        std::uint32_t cand_bf_index = ctx->bestCandidateIndexArray[cand_cnt];
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[cand_bf_index];
        MdCand* cand = cand_bf->cand;
        if (cand_bf->cand->mode == l16_rdo::DC_PRED) {
            if (ctx->scalePalette) {
                if (cand->palette_colors != nullptr && cand->palette_size[0] > 0) {
                    // if MD is done on 8bit( when HBD is 0 and bypass encdec is ON)
                    // Scale  palette colors to 10bit
                    for (std::uint8_t col = 0; col < cand->palette_size[0]; col++) {
                        cand->palette_colors[col] = static_cast<std::uint16_t>(cand->palette_colors[col] * 4);
                    }
                }
            }
        }
        ctx->mds_do_txt =
            l16_rdo::isLosslessSegment(lossless.lossless_cfg, lossless.lossless, lossless.seg_enabled, segment_id)
                ? 0
                : ctx->txtEnabled;

        // If independent chroma search was performed before the last MD stage, update the chroma data
        if (ctx->indUvAvail && ctx->indUvLastMds) {
            updateIntraChromaMode(ctx, cand_bf);
        }

        (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)(ctx, cand_bf, input_pic, input_origin_index);
    }
}

// product_coding_loop.c:7131-:7172 svt_aom_move_blk_data.
void moveBlkData(FlCtx* ctx, const BlkMove& src, EcBlkMove* dst, std::uint8_t palette_cfg,
                 std::uint8_t palette_level) {
    dst->palette_size[0] = src.palette_size[0];
    dst->palette_size[1] = src.palette_size[1];
    if (l16_rdo::allowPalette(palette_cfg, palette_level, static_cast<l16_rdo::BlockSize>(ctx->geom.bsize))) {
        if (dst->palette_colors) {
            for (std::uint32_t i = 0; i < kPmiColorCount; ++i) {
                dst->palette_colors[i] = src.palette_colors[i];
            }
        }
        if (dst->palette_idx_map && src.palette_idx_map) {
            for (std::uint32_t i = 0; i < kMaxPaletteSquare; ++i) {
                dst->palette_idx_map[i] = src.palette_idx_map[i];
            }
        }
    }

    for (std::uint32_t i = 0; i < kMaxTxbCount; ++i) dst->eob_y[i] = src.eob_y[i];
    for (std::uint32_t i = 0; i < kMaxTxbCountUv; ++i) {
        dst->eob_u[i] = src.eob_u[i];
        dst->eob_v[i] = src.eob_v[i];
    }
    for (std::uint32_t i = 0; i < kMaxTxbCount; ++i) dst->tx_type[i] = src.tx_type[i];
    dst->tx_type_uv = src.tx_type_uv;

    dst->overlappable_neighbors = src.overlappable_neighbors;

    dst->qindex = src.qindex;

    // Don't copy if dest. is NULL
    if (dst->av1xd != nullptr && src.av1xd_bytes) {
        for (std::uint32_t i = 0; i < src.av1xd_size; ++i) dst->av1xd[i] = src.av1xd_bytes[i];
    }

    dst->inter_mode_ctx = src.inter_mode_ctx;
    dst->drl_index = src.drl_index;

    dst->predmv_as_int[0] = src.predmv_as_int[0];
    dst->predmv_as_int[1] = src.predmv_as_int[1];

    dst->mds_idx = src.mds_idx;
    dst->drl_ctx[0] = src.drl_ctx[0];
    dst->drl_ctx[1] = src.drl_ctx[1];
    dst->drl_ctx_near[0] = src.drl_ctx_near[0];
    dst->drl_ctx_near[1] = src.drl_ctx_near[1];
}

// product_coding_loop.c:7174-:7236 move_blk_data_redund.
void moveBlkDataRedund(FlCtx* ctx, const BlkMove& src, BlkMove* dst, std::uint8_t palette_cfg,
                       std::uint8_t palette_level) {
    dst->segment_id = src.segment_id;
    if (l16_rdo::allowPalette(palette_cfg, palette_level, static_cast<l16_rdo::BlockSize>(ctx->geom.bsize))) {
        if (dst->palette_colors && src.palette_colors) {
            for (std::uint32_t i = 0; i < kPmiColorCount; ++i) {
                dst->palette_colors[i] = src.palette_colors[i];
            }
        }
        if (dst->palette_idx_map && src.palette_idx_map) {
            for (std::uint32_t i = 0; i < kMaxPaletteSquare; ++i) {
                dst->palette_idx_map[i] = src.palette_idx_map[i];
            }
        }
        dst->palette_size[0] = src.palette_size[0];
        dst->palette_size[1] = src.palette_size[1];
    }

    if (dst->block_mi_bytes && src.block_mi_bytes) {
        for (std::uint32_t i = 0; i < src.block_mi_size; ++i) dst->block_mi_bytes[i] = src.block_mi_bytes[i];
    }
    for (std::uint32_t i = 0; i < kMaxTxbCount; ++i) dst->eob_y[i] = src.eob_y[i];
    for (std::uint32_t i = 0; i < kMaxTxbCountUv; ++i) {
        dst->eob_u[i] = src.eob_u[i];
        dst->eob_v[i] = src.eob_v[i];
    }
    for (std::uint32_t i = 0; i < kMaxTxbCount; ++i) dst->tx_type[i] = src.tx_type[i];
    dst->tx_type_uv = src.tx_type_uv;
    for (std::uint32_t i = 0; i < kMaxTxbCount; ++i) dst->quant_dc_y[i] = src.quant_dc_y[i];
    for (std::uint32_t i = 0; i < kMaxTxbCountUv; ++i) {
        dst->quant_dc_u[i] = src.quant_dc_u[i];
        dst->quant_dc_v[i] = src.quant_dc_v[i];
    }
    dst->y_has_coeff = src.y_has_coeff;
    dst->u_has_coeff = src.u_has_coeff;
    dst->v_has_coeff = src.v_has_coeff;
    dst->overlappable_neighbors = src.overlappable_neighbors;
    dst->block_has_coeff = src.block_has_coeff;
    dst->qindex = src.qindex;
    if (dst->av1xd_bytes && src.av1xd_bytes) {
        for (std::uint32_t i = 0; i < src.av1xd_size; ++i) dst->av1xd_bytes[i] = src.av1xd_bytes[i];
    }

    dst->inter_mode_ctx = src.inter_mode_ctx;
    dst->drl_index = src.drl_index;

    dst->predmv_as_int[0] = src.predmv_as_int[0];
    dst->predmv_as_int[1] = src.predmv_as_int[1];
    dst->drl_ctx[0] = src.drl_ctx[0];
    dst->drl_ctx[1] = src.drl_ctx[1];
    dst->drl_ctx_near[0] = src.drl_ctx_near[0];
    dst->drl_ctx_near[1] = src.drl_ctx_near[1];
    dst->cnt_nz_coeff = src.cnt_nz_coeff;
    dst->full_dist = src.full_dist;
    dst->cost = src.cost;
    // only for MD
    std::uint16_t bwidth = static_cast<std::uint16_t>(ctx->geom.bwidth);
    std::uint16_t bheight = static_cast<std::uint16_t>(ctx->geom.bheight);
    std::uint16_t bwidth_uv = static_cast<std::uint16_t>(ctx->geom.bwidth_uv);
    std::uint16_t bheight_uv = static_cast<std::uint16_t>(ctx->geom.bheight_uv);
    // if using 8bit MD and bypassing encdec, need to save 8bit and 10bit recon
    const bool save_both_recon = ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !ctx->hbd_md &&
        ctx->pd_pass == 1;
    if (save_both_recon || !ctx->hbd_md) {
        for (std::uint32_t i = 0; i < bheight; ++i) dst->neigh_left_recon[0][i] = src.neigh_left_recon[0][i];
        for (std::uint32_t i = 0; i < bheight_uv; ++i) {
            dst->neigh_left_recon[1][i] = src.neigh_left_recon[1][i];
            dst->neigh_left_recon[2][i] = src.neigh_left_recon[2][i];
        }
        for (std::uint32_t i = 0; i < bwidth; ++i) dst->neigh_top_recon[0][i] = src.neigh_top_recon[0][i];
        for (std::uint32_t i = 0; i < bwidth_uv; ++i) {
            dst->neigh_top_recon[1][i] = src.neigh_top_recon[1][i];
            dst->neigh_top_recon[2][i] = src.neigh_top_recon[2][i];
        }
    }
    if (save_both_recon || ctx->hbd_md) {
        for (std::uint32_t i = 0; i < bheight; ++i)
            dst->neigh_left_recon_16bit[0][i] = src.neigh_left_recon_16bit[0][i];
        for (std::uint32_t i = 0; i < bheight_uv; ++i) {
            dst->neigh_left_recon_16bit[1][i] = src.neigh_left_recon_16bit[1][i];
            dst->neigh_left_recon_16bit[2][i] = src.neigh_left_recon_16bit[2][i];
        }
        for (std::uint32_t i = 0; i < bwidth; ++i) dst->neigh_top_recon_16bit[0][i] = src.neigh_top_recon_16bit[0][i];
        for (std::uint32_t i = 0; i < bwidth_uv; ++i) {
            dst->neigh_top_recon_16bit[1][i] = src.neigh_top_recon_16bit[1][i];
            dst->neigh_top_recon_16bit[2][i] = src.neigh_top_recon_16bit[2][i];
        }
    }

    // wm
    dst->wm0 = src.wm0;
    dst->wm1 = src.wm1;
}

// product_coding_loop.c:8375-:8598 copy_recon_md.
void copyReconMd(FlCtx* ctx, MdCandBf* cand_bf, BlkMove* blk) {
    const MdGeom& blk_geom = ctx->geom;
    if (!ctx->has_uv && ctx->cflEnabled) {
        // Store the luma data for 4x* and *x4 blocks to be used for CFL
        // Store recon with block origin offset b/c we may access in other blocks (for 4xN/Nx4 cases where chroma
        // is not allowed for each block).
        const std::uint32_t dst_org_x = ctx->blk_org_x - ctx->sb_origin_x;
        const std::uint32_t dst_org_y = ctx->blk_org_y - ctx->sb_origin_y;
        const std::uint32_t dst_offset = dst_org_x + dst_org_y * cand_bf->recon.stride;
        const std::uint32_t dst_stride = cand_bf->recon.stride;
        const PicBuf* recon_ptr = &cand_bf->recon;
        std::uint32_t rec_luma_offset = 0;
        if (ctx->bypass_encdec && ctx->pd_pass == 1) {
            // If using a fixed partition structure (only pred depth and no NSQ, can copy directly to final buffer
            // b/c no d1 or d2 decision
            if (ctx->fixed_partition) {
                recon_ptr = &ctx->bypass_recon_pic;
                rec_luma_offset = (ctx->blk_org_y) * recon_ptr->stride + (ctx->blk_org_x);
            } else {
                recon_ptr = &ctx->recon_tmp;
                rec_luma_offset = 0;
            }
        }
        // if using 8bit MD and bypassing encdec, need to save 8bit and 10bit recon
        if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !ctx->hbd_md && ctx->pd_pass == 1) {
            // copy 10bit
            if (ctx->fixed_partition) {
                recon_ptr = &ctx->bypass_recon_pic;
            } else {
                recon_ptr = &ctx->recon_tmp;
            }

            for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
                std::memcpy(ctx->cfl_temp_luma_recon_16bit + dst_offset + j * dst_stride,
                            reinterpret_cast<const std::uint16_t*>(recon_ptr->buf) +
                                (rec_luma_offset + j * recon_ptr->stride),
                            sizeof(std::uint16_t) * blk_geom.bwidth);
            }

            // Copy 8bit
            // 8bit recon must be stored in the pic buffers, because the blk_ptr->recon_tmp contains the 10bit recon
            recon_ptr = &ctx->bypass_recon_pic;
            rec_luma_offset = (ctx->blk_org_y) * recon_ptr->stride + (ctx->blk_org_x);

            for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
                std::memcpy(&ctx->cfl_temp_luma_recon[dst_offset + j * dst_stride],
                            recon_ptr->buf + rec_luma_offset + j * recon_ptr->stride,
                            blk_geom.bwidth);
            }
        } else if (ctx->hbd_md) {
            for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
                std::memcpy(ctx->cfl_temp_luma_recon_16bit + dst_offset + j * dst_stride,
                            reinterpret_cast<const std::uint16_t*>(recon_ptr->buf) +
                                (rec_luma_offset + j * recon_ptr->stride),
                            sizeof(std::uint16_t) * blk_geom.bwidth);
            }
        } else {
            for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
                std::memcpy(&ctx->cfl_temp_luma_recon[dst_offset + j * dst_stride],
                            recon_ptr->buf + rec_luma_offset + j * recon_ptr->stride,
                            blk_geom.bwidth);
            }
        }
    } // END CFL COPIES
    //copy neigh recon data in blk_ptr
    const PicBuf* recon_ptr = &cand_bf->recon;
    std::uint32_t rec_luma_offset = 0;
    std::uint32_t rec_cb_offset = 0;
    std::uint32_t rec_cr_offset = 0;

    // If bypassing MD, recon is stored in different buffer; need to update the buffer to copy from
    if (ctx->bypass_encdec && ctx->pd_pass == 1) {
        // If using a fixed partition structure (only pred depth and no NSQ, can copy directly to final buffer
        // b/c no d1 or d2 decision
        if (ctx->fixed_partition) {
            recon_ptr = &ctx->bypass_recon_pic;
            rec_luma_offset = (ctx->blk_org_y) * recon_ptr->stride + (ctx->blk_org_x);

            const std::uint32_t round_origin_x = flRuv(ctx->blk_org_x); // for Chroma blocks with size of 4
            const std::uint32_t round_origin_y = flRuv(ctx->blk_org_y); // for Chroma blocks with size of 4
            rec_cb_offset = rec_cr_offset = ((round_origin_x + (round_origin_y)*recon_ptr->u_stride) >> 1);
        } else {
            recon_ptr = &ctx->recon_tmp;
            rec_luma_offset = rec_cb_offset = rec_cr_offset = 0;
        }
    }
    // if using 8bit MD and bypassing encdec, need to save 8bit and 10bit recon
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !ctx->hbd_md && ctx->pd_pass == 1) {
        // copy 16bit recon
        if (ctx->fixed_partition) {
            recon_ptr = &ctx->bypass_recon_pic;
        } else {
            recon_ptr = &ctx->recon_tmp;
        }
        std::uint16_t sz = sizeof(std::uint16_t);
        // Copy bottom row (used for intra pred of the below block)
        std::memcpy(blk->neigh_top_recon_16bit[0],
                    recon_ptr->buf + sz * (rec_luma_offset + (blk_geom.bheight - 1) * recon_ptr->stride),
                    sz * blk_geom.bwidth);

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            std::memcpy(blk->neigh_top_recon_16bit[1],
                        recon_ptr->u_buf + sz * (rec_cb_offset + (blk_geom.bheight_uv - 1) * recon_ptr->u_stride),
                        sz * blk_geom.bwidth_uv);

            std::memcpy(blk->neigh_top_recon_16bit[2],
                        recon_ptr->v_buf + sz * (rec_cr_offset + (blk_geom.bheight_uv - 1) * recon_ptr->v_stride),
                        sz * blk_geom.bwidth_uv);
        }

        // Copy right column (used for intra pred of the right block)
        for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
            blk->neigh_left_recon_16bit[0][j] = reinterpret_cast<const std::uint16_t*>(
                recon_ptr->buf)[rec_luma_offset + blk_geom.bwidth - 1 + j * recon_ptr->stride];
        }

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            for (std::uint32_t j = 0; j < blk_geom.bheight_uv; ++j) {
                blk->neigh_left_recon_16bit[1][j] = reinterpret_cast<const std::uint16_t*>(
                    recon_ptr->u_buf)[rec_cb_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->u_stride];
                blk->neigh_left_recon_16bit[2][j] = reinterpret_cast<const std::uint16_t*>(
                    recon_ptr->v_buf)[rec_cr_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->v_stride];
            }
        }

        // Copy 8bit recon
        // 8bit recon must be stored in the pic buffers, because the blk_ptr->recon_tmp contains the 10bit recon
        recon_ptr = &ctx->bypass_recon_pic;
        rec_luma_offset = (ctx->blk_org_y) * recon_ptr->stride + (ctx->blk_org_x);
        const std::uint32_t round_origin_x = (ctx->blk_org_x >> 3) << 3; // for Chroma blocks with size of 4
        const std::uint32_t round_origin_y = (ctx->blk_org_y >> 3) << 3; // for Chroma blocks with size of 4
        rec_cb_offset = rec_cr_offset = ((round_origin_x + (round_origin_y)*recon_ptr->u_stride) >> 1);

        // Copy bottom row (used for intra pred of the below block)
        std::memcpy(blk->neigh_top_recon[0],
                    recon_ptr->buf + rec_luma_offset + (blk_geom.bheight - 1) * recon_ptr->stride,
                    blk_geom.bwidth);

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            std::memcpy(blk->neigh_top_recon[1],
                        recon_ptr->u_buf + rec_cb_offset + (blk_geom.bheight_uv - 1) * recon_ptr->u_stride,
                        blk_geom.bwidth_uv);
            std::memcpy(blk->neigh_top_recon[2],
                        recon_ptr->v_buf + rec_cr_offset + (blk_geom.bheight_uv - 1) * recon_ptr->v_stride,
                        blk_geom.bwidth_uv);
        }

        // Copy right column (used for intra pred of the right block)
        for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
            blk->neigh_left_recon[0][j] =
                recon_ptr->buf[rec_luma_offset + blk_geom.bwidth - 1 + j * recon_ptr->stride];
        }

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            for (std::uint32_t j = 0; j < blk_geom.bheight_uv; ++j) {
                blk->neigh_left_recon[1][j] =
                    recon_ptr->u_buf[rec_cb_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->u_stride];
                blk->neigh_left_recon[2][j] =
                    recon_ptr->v_buf[rec_cr_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->v_stride];
            }
        }
    } else if (!ctx->hbd_md) {
        // Copy 8bit recon
        // Copy bottom row (used for intra pred of the below block)
        std::memcpy(blk->neigh_top_recon[0],
                    recon_ptr->buf + rec_luma_offset + (blk_geom.bheight - 1) * recon_ptr->stride,
                    blk_geom.bwidth);

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            std::memcpy(blk->neigh_top_recon[1],
                        recon_ptr->u_buf + rec_cb_offset + (blk_geom.bheight_uv - 1) * recon_ptr->u_stride,
                        blk_geom.bwidth_uv);
            std::memcpy(blk->neigh_top_recon[2],
                        recon_ptr->v_buf + rec_cr_offset + (blk_geom.bheight_uv - 1) * recon_ptr->v_stride,
                        blk_geom.bwidth_uv);
        }

        // Copy right column (used for intra pred of the right block)
        for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
            blk->neigh_left_recon[0][j] =
                recon_ptr->buf[rec_luma_offset + blk_geom.bwidth - 1 + j * recon_ptr->stride];
        }

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            for (std::uint32_t j = 0; j < blk_geom.bheight_uv; ++j) {
                blk->neigh_left_recon[1][j] =
                    recon_ptr->u_buf[rec_cb_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->u_stride];
                blk->neigh_left_recon[2][j] =
                    recon_ptr->v_buf[rec_cr_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->v_stride];
            }
        }
    } else {
        // Copy 16bit recon
        std::uint16_t sz = sizeof(std::uint16_t);

        // Copy bottom row (used for intra pred of the below block)
        std::memcpy(blk->neigh_top_recon_16bit[0],
                    recon_ptr->buf + sz * (rec_luma_offset + (blk_geom.bheight - 1) * recon_ptr->stride),
                    sz * blk_geom.bwidth);

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            std::memcpy(blk->neigh_top_recon_16bit[1],
                        recon_ptr->u_buf + sz * (rec_cb_offset + (blk_geom.bheight_uv - 1) * recon_ptr->u_stride),
                        sz * blk_geom.bwidth_uv);
            std::memcpy(blk->neigh_top_recon_16bit[2],
                        recon_ptr->v_buf + sz * (rec_cr_offset + (blk_geom.bheight_uv - 1) * recon_ptr->v_stride),
                        sz * blk_geom.bwidth_uv);
        }

        // Copy right column (used for intra pred of the right block)
        for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
            blk->neigh_left_recon_16bit[0][j] = reinterpret_cast<const std::uint16_t*>(
                recon_ptr->buf)[rec_luma_offset + blk_geom.bwidth - 1 + j * recon_ptr->stride];
        }

        if (ctx->has_uv && ctx->uv_mode <= kChromaMode1) {
            for (std::uint32_t j = 0; j < blk_geom.bheight_uv; ++j) {
                blk->neigh_left_recon_16bit[1][j] = reinterpret_cast<const std::uint16_t*>(
                    recon_ptr->u_buf)[rec_cb_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->u_stride];
                blk->neigh_left_recon_16bit[2][j] = reinterpret_cast<const std::uint16_t*>(
                    recon_ptr->v_buf)[rec_cr_offset + blk_geom.bwidth_uv - 1 + j * recon_ptr->v_stride];
            }
        }
    } // END RECON COPIES
}

// product_coding_loop.c:8602-:8748 copy_recon_light_pd1.
void copyReconLightPd1(FlCtx* ctx, MdCandBf* cand_bf) {
    const std::uint32_t blk_org_x = ctx->blk_org_x;
    const std::uint32_t blk_org_y = ctx->blk_org_y;
    const std::uint32_t bwidth = ctx->geom.bwidth;
    const std::uint32_t bheight = ctx->geom.bheight;
    const std::uint32_t blk_origin_x_uv = ctx->round_origin_x >> 1;
    const std::uint32_t blk_origin_y_uv = ctx->round_origin_y >> 1;
    const std::uint32_t bwidth_uv = ctx->geom.bwidth_uv;
    const std::uint32_t bheight_uv = ctx->geom.bheight_uv;

    //copy neigh recon data in blk_ptr
    const PicBuf* recon_ptr;
    std::uint32_t rec_luma_offset;
    std::uint32_t rec_cb_offset;
    std::uint32_t rec_cr_offset;

    // If bypassing MD, recon is stored in different buffer; need to update the buffer to copy from
    if (ctx->bypass_encdec) {
        // If using only pred depth and no NSQ, can copy directly to final buffer b/c no d1 or d2
        // decision Assume non-16bit
        recon_ptr = &ctx->bypass_recon_pic;
        rec_luma_offset = (blk_org_y)*recon_ptr->stride + (blk_org_x);
        rec_cb_offset = rec_cr_offset = ((blk_org_x + (blk_org_y)*recon_ptr->u_stride) >> 1);
    } else {
        recon_ptr = &cand_bf->recon;
        rec_luma_offset = 0;
        rec_cb_offset = 0;
        rec_cr_offset = 0;
    }

    // Y
    // Copy top and bottom rows
    std::uint8_t* dst_ptr_top_left = pipeline::naTopPtr(ctx->reconNeighY, blk_org_x);
    std::uint8_t* dst_ptr_bot_right = pipeline::naBotleftPtr(ctx->reconNeighY, static_cast<std::int32_t>(blk_org_x),
                                                             static_cast<std::int32_t>(blk_org_y),
                                                             static_cast<std::int32_t>(bheight));
    const std::uint8_t* src_ptr = recon_ptr->buf + rec_luma_offset + (bheight - 1) * recon_ptr->stride;
    std::memcpy(dst_ptr_top_left, src_ptr, bwidth);
    std::memcpy(dst_ptr_bot_right, src_ptr, bwidth);

    // Copy right and left columns
    dst_ptr_top_left = pipeline::naLeftPtr(ctx->reconNeighY, blk_org_y);
    dst_ptr_bot_right = pipeline::naToprightPtr(ctx->reconNeighY, static_cast<std::int32_t>(blk_org_x),
                                                static_cast<std::int32_t>(blk_org_y),
                                                static_cast<std::int32_t>(bwidth));
    src_ptr = recon_ptr->buf + rec_luma_offset + bwidth - 1;
    for (std::uint32_t j = 0; j < bheight; ++j) {
        *dst_ptr_bot_right = dst_ptr_top_left[j] = src_ptr[j * recon_ptr->stride];
        dst_ptr_bot_right -= 1;
    }

    // Cb
    // Copy top and bottom rows
    dst_ptr_top_left = pipeline::naTopPtr(ctx->reconNeighCb, blk_origin_x_uv);
    dst_ptr_bot_right = pipeline::naBotleftPtr(ctx->reconNeighCb, static_cast<std::int32_t>(blk_origin_x_uv),
                                               static_cast<std::int32_t>(blk_origin_y_uv),
                                               static_cast<std::int32_t>(bheight_uv));
    src_ptr = recon_ptr->u_buf + rec_cb_offset + (bheight_uv - 1) * recon_ptr->u_stride;
    std::memcpy(dst_ptr_top_left, src_ptr, bwidth_uv);
    std::memcpy(dst_ptr_bot_right, src_ptr, bwidth_uv);

    // Copy right and left columns
    dst_ptr_top_left = pipeline::naLeftPtr(ctx->reconNeighCb, blk_origin_y_uv);
    dst_ptr_bot_right = pipeline::naToprightPtr(ctx->reconNeighCb, static_cast<std::int32_t>(blk_origin_x_uv),
                                                static_cast<std::int32_t>(blk_origin_y_uv),
                                                static_cast<std::int32_t>(bwidth_uv));
    src_ptr = recon_ptr->u_buf + rec_cb_offset + bwidth_uv - 1;
    for (std::uint32_t j = 0; j < bheight_uv; ++j) {
        *dst_ptr_bot_right = dst_ptr_top_left[j] = src_ptr[j * recon_ptr->u_stride];
        dst_ptr_bot_right -= 1;
    }

    // Cr
    // Copy top and bottom rows
    dst_ptr_top_left = pipeline::naTopPtr(ctx->reconNeighCr, blk_origin_x_uv);
    dst_ptr_bot_right = pipeline::naBotleftPtr(ctx->reconNeighCr, static_cast<std::int32_t>(blk_origin_x_uv),
                                               static_cast<std::int32_t>(blk_origin_y_uv),
                                               static_cast<std::int32_t>(bheight_uv));
    src_ptr = recon_ptr->v_buf + rec_cr_offset + (bheight_uv - 1) * recon_ptr->v_stride;
    std::memcpy(dst_ptr_top_left, src_ptr, bwidth_uv);
    std::memcpy(dst_ptr_bot_right, src_ptr, bwidth_uv);

    // Copy right and left columns
    dst_ptr_top_left = pipeline::naLeftPtr(ctx->reconNeighCr, blk_origin_y_uv);
    dst_ptr_bot_right = pipeline::naToprightPtr(ctx->reconNeighCr, static_cast<std::int32_t>(blk_origin_x_uv),
                                                static_cast<std::int32_t>(blk_origin_y_uv),
                                                static_cast<std::int32_t>(bwidth_uv));
    src_ptr = recon_ptr->v_buf + rec_cr_offset + bwidth_uv - 1;
    for (std::uint32_t j = 0; j < bheight_uv; ++j) {
        *dst_ptr_bot_right = dst_ptr_top_left[j] = src_ptr[j * recon_ptr->v_stride];
        dst_ptr_bot_right -= 1;
    }

    // If bypassing EncDec for 10bit, need to save 8bit and 10bit recon
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec) {
        recon_ptr = &ctx->bypass_recon_pic;
        // Y
        // Copy top and bottom rows
        std::uint16_t* dst_ptr_top_left_16bit = reinterpret_cast<std::uint16_t*>(
            pipeline::naTopPtr(ctx->lumaReconNa16bit, blk_org_x));
        std::uint16_t* dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naBotleftPtr(
            ctx->lumaReconNa16bit, static_cast<std::int32_t>(blk_org_x), static_cast<std::int32_t>(blk_org_y),
            static_cast<std::int32_t>(bheight)));
        const std::uint16_t* src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->buf) +
            rec_luma_offset + (bheight - 1) * recon_ptr->stride;
        std::memcpy(dst_ptr_top_left_16bit, src_ptr_16bit, bwidth * sizeof(std::uint16_t));
        std::memcpy(dst_ptr_bot_right_16bit, src_ptr_16bit, bwidth * sizeof(std::uint16_t));

        // Copy right and left columns
        dst_ptr_top_left_16bit =
            reinterpret_cast<std::uint16_t*>(pipeline::naLeftPtr(ctx->lumaReconNa16bit, blk_org_y));
        dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naToprightPtr(
            ctx->lumaReconNa16bit, static_cast<std::int32_t>(blk_org_x), static_cast<std::int32_t>(blk_org_y),
            static_cast<std::int32_t>(bwidth)));
        src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->buf) + rec_luma_offset + bwidth - 1;
        for (std::uint32_t j = 0; j < bheight; ++j) {
            *dst_ptr_bot_right_16bit = dst_ptr_top_left_16bit[j] = src_ptr_16bit[j * recon_ptr->stride];
            dst_ptr_bot_right_16bit -= 1;
        }

        // Cb
        // Copy top and bottom rows
        dst_ptr_top_left_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naTopPtr(ctx->cbReconNa16bit,
                                                                                    blk_origin_x_uv));
        dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naBotleftPtr(
            ctx->cbReconNa16bit, static_cast<std::int32_t>(blk_origin_x_uv),
            static_cast<std::int32_t>(blk_origin_y_uv), static_cast<std::int32_t>(bheight_uv)));
        src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->u_buf) + rec_cb_offset +
            (bheight_uv - 1) * recon_ptr->u_stride;
        std::memcpy(dst_ptr_top_left_16bit, src_ptr_16bit, bwidth_uv * sizeof(std::uint16_t));
        std::memcpy(dst_ptr_bot_right_16bit, src_ptr_16bit, bwidth_uv * sizeof(std::uint16_t));

        // Copy right and left columns
        dst_ptr_top_left_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naLeftPtr(ctx->cbReconNa16bit,
                                                                                      blk_origin_y_uv));
        dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naToprightPtr(
            ctx->cbReconNa16bit, static_cast<std::int32_t>(blk_origin_x_uv),
            static_cast<std::int32_t>(blk_origin_y_uv), static_cast<std::int32_t>(bwidth_uv)));
        src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->u_buf) + rec_cb_offset + bwidth_uv - 1;
        for (std::uint32_t j = 0; j < bheight_uv; ++j) {
            *dst_ptr_bot_right_16bit = dst_ptr_top_left_16bit[j] = src_ptr_16bit[j * recon_ptr->u_stride];
            dst_ptr_bot_right_16bit -= 1;
        }

        // Cr
        // Copy top and bottom rows
        dst_ptr_top_left_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naTopPtr(ctx->crReconNa16bit,
                                                                                    blk_origin_x_uv));
        dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naBotleftPtr(
            ctx->crReconNa16bit, static_cast<std::int32_t>(blk_origin_x_uv),
            static_cast<std::int32_t>(blk_origin_y_uv), static_cast<std::int32_t>(bheight_uv)));
        src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->v_buf) + rec_cr_offset +
            (bheight_uv - 1) * recon_ptr->v_stride;
        std::memcpy(dst_ptr_top_left_16bit, src_ptr_16bit, bwidth_uv * sizeof(std::uint16_t));
        std::memcpy(dst_ptr_bot_right_16bit, src_ptr_16bit, bwidth_uv * sizeof(std::uint16_t));

        // Copy right and left columns
        dst_ptr_top_left_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naLeftPtr(ctx->crReconNa16bit,
                                                                                      blk_origin_y_uv));
        dst_ptr_bot_right_16bit = reinterpret_cast<std::uint16_t*>(pipeline::naToprightPtr(
            ctx->crReconNa16bit, static_cast<std::int32_t>(blk_origin_x_uv),
            static_cast<std::int32_t>(blk_origin_y_uv), static_cast<std::int32_t>(bwidth_uv)));
        src_ptr_16bit = reinterpret_cast<const std::uint16_t*>(recon_ptr->v_buf) + rec_cr_offset + bwidth_uv - 1;
        for (std::uint32_t j = 0; j < bheight_uv; ++j) {
            *dst_ptr_bot_right_16bit = dst_ptr_top_left_16bit[j] = src_ptr_16bit[j * recon_ptr->v_stride];
            dst_ptr_bot_right_16bit -= 1;
        }
    }
}

// product_coding_loop.c:8753-:8853 convert_md_recon_16bit_to_8bit.
void convertMdRecon16bitTo8bit(FlCtx* ctx, const PicBuf& recon_8bit, const PicBuf& recon_16bit) {
    const PicBuf* recon_buffer_16bit;
    std::uint32_t pred_buf_x_offest_16bit;
    std::uint32_t pred_buf_y_offest_16bit;
    std::uint32_t pred_buf_x_offest_16bit_uv;
    std::uint32_t pred_buf_y_offest_16bit_uv;

    // 8bit recon must be stored under the pcs because the temp storage in the blk_ptr is used by the 16bit recon.
    // The 8bit recon picture is only needed temporarily to copy the pixels for intra prediction.
    const PicBuf& recon_buffer_8bit = recon_8bit;
    const std::uint32_t pred_buf_x_offest_8bit = ctx->blk_org_x;
    const std::uint32_t pred_buf_y_offest_8bit = ctx->blk_org_y;
    const std::uint32_t pred_buf_x_offest_8bit_uv = flRuv(ctx->blk_org_x) >> 1;
    const std::uint32_t pred_buf_y_offest_8bit_uv = flRuv(ctx->blk_org_y) >> 1;

    if (ctx->fixed_partition) {
        recon_buffer_16bit = &recon_16bit;
        pred_buf_x_offest_16bit = ctx->blk_org_x;
        pred_buf_y_offest_16bit = ctx->blk_org_y;
        pred_buf_x_offest_16bit_uv = flRuv(ctx->blk_org_x) >> 1;
        pred_buf_y_offest_16bit_uv = flRuv(ctx->blk_org_y) >> 1;
    } else {
        recon_buffer_16bit = &recon_16bit;
        pred_buf_x_offest_16bit = 0;
        pred_buf_y_offest_16bit = 0;
        pred_buf_x_offest_16bit_uv = 0;
        pred_buf_y_offest_16bit_uv = 0;
    }

    // Y
    std::uint16_t* dst_16bit = reinterpret_cast<std::uint16_t*>(recon_buffer_16bit->buf) + pred_buf_x_offest_16bit +
        (pred_buf_y_offest_16bit)*recon_buffer_16bit->stride;

    std::int32_t dst_stride_16bit = recon_buffer_16bit->stride;

    std::uint8_t* dst;
    std::int32_t dst_stride;

    dst = recon_buffer_8bit.buf + pred_buf_x_offest_8bit + (pred_buf_y_offest_8bit)*recon_buffer_8bit.stride;
    dst_stride = recon_buffer_8bit.stride;

    std::uint8_t* dst_nbit = recon_buffer_8bit.y_bit_inc
        ? recon_buffer_8bit.y_bit_inc + pred_buf_x_offest_8bit + (pred_buf_y_offest_8bit)*recon_buffer_8bit.stride
        : recon_buffer_8bit.y_bit_inc;
    std::int32_t dst_nbit_stride = recon_buffer_8bit.y_stride_bit_inc;

    analysis::packunpack::msbUnPack2d(dst_16bit,
                                      dst_stride_16bit,
                                      dst,
                                      dst_nbit,
                                      dst_stride,
                                      dst_nbit_stride,
                                      ctx->geom.bwidth,
                                      ctx->geom.bheight);
    // CB
    dst_16bit = reinterpret_cast<std::uint16_t*>(recon_buffer_16bit->u_buf) + pred_buf_x_offest_16bit_uv +
        (pred_buf_y_offest_16bit_uv)*recon_buffer_16bit->u_stride;
    dst_stride_16bit = recon_buffer_16bit->u_stride;

    dst = recon_buffer_8bit.u_buf + pred_buf_x_offest_8bit_uv +
        (pred_buf_y_offest_8bit_uv)*recon_buffer_8bit.u_stride;
    dst_stride = recon_buffer_8bit.u_stride;

    dst_nbit = recon_buffer_8bit.u_bit_inc
        ? recon_buffer_8bit.u_bit_inc + pred_buf_x_offest_8bit_uv +
            (pred_buf_y_offest_8bit_uv)*recon_buffer_8bit.u_stride
        : recon_buffer_8bit.u_bit_inc;
    dst_nbit_stride = recon_buffer_8bit.u_stride_bit_inc;

    analysis::packunpack::msbUnPack2d(dst_16bit,
                                      dst_stride_16bit,
                                      dst,
                                      dst_nbit,
                                      dst_stride,
                                      dst_nbit_stride,
                                      ctx->geom.bwidth_uv,
                                      ctx->geom.bheight_uv);

    // CR
    dst_16bit = reinterpret_cast<std::uint16_t*>(recon_buffer_16bit->v_buf) +
        (pred_buf_x_offest_16bit_uv + (pred_buf_y_offest_16bit_uv)*recon_buffer_16bit->v_stride);
    dst_stride_16bit = recon_buffer_16bit->v_stride;

    dst = recon_buffer_8bit.v_buf + pred_buf_x_offest_8bit_uv +
        (pred_buf_y_offest_8bit_uv)*recon_buffer_8bit.v_stride;
    dst_stride = recon_buffer_8bit.v_stride;

    dst_nbit = recon_buffer_8bit.v_bit_inc
        ? recon_buffer_8bit.v_bit_inc + pred_buf_x_offest_8bit_uv +
            (pred_buf_y_offest_8bit_uv)*recon_buffer_8bit.v_stride
        : recon_buffer_8bit.v_bit_inc;
    dst_nbit_stride = recon_buffer_8bit.v_stride_bit_inc;

    analysis::packunpack::msbUnPack2d(dst_16bit,
                                      dst_stride_16bit,
                                      dst,
                                      dst_nbit,
                                      dst_stride,
                                      dst_nbit_stride,
                                      ctx->geom.bwidth_uv,
                                      ctx->geom.bheight_uv);
}

// product_coding_loop.c:10112-:10115 update_neighbour_arrays_pd0.
void updateNeighbourArraysPd0(FlCtx* ctx, const pipeline::MdPcs& pcs) {
    ctx->reconNeighY = pcs.md_luma_recon_na[pipeline::kMdNeighborArrayIndex];
}

// product_coding_loop.c:10120-:10145 update_neighbour_arrays.
void updateNeighbourArrays(FlCtx* ctx, const pipeline::MdPcs& pcs) {
    ctx->leafPartitionNa = pcs.mdleaf_partition_na[pipeline::kMdNeighborArrayIndex];
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !ctx->hbd_md && ctx->pd_pass == 1) {
        ctx->reconNeighY = pcs.md_luma_recon_na[pipeline::kMdNeighborArrayIndex];
        ctx->reconNeighCb = pcs.md_cb_recon_na[pipeline::kMdNeighborArrayIndex];
        ctx->reconNeighCr = pcs.md_cr_recon_na[pipeline::kMdNeighborArrayIndex];

        ctx->lumaReconNa16bit = pcs.md_luma_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
        ctx->cbReconNa16bit = pcs.md_cb_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
        ctx->crReconNa16bit = pcs.md_cr_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
    } else if (!ctx->hbd_md) {
        ctx->reconNeighY = pcs.md_luma_recon_na[pipeline::kMdNeighborArrayIndex];
        ctx->reconNeighCb = pcs.md_cb_recon_na[pipeline::kMdNeighborArrayIndex];
        ctx->reconNeighCr = pcs.md_cr_recon_na[pipeline::kMdNeighborArrayIndex];
    } else {
        ctx->lumaReconNa16bit = pcs.md_luma_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
        ctx->cbReconNa16bit = pcs.md_cb_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
        ctx->crReconNa16bit = pcs.md_cr_recon_na_16bit[pipeline::kMdNeighborArrayIndex];
    }
    ctx->lumaDcSignLevelCoeffNa = pcs.md_y_dcs_na[pipeline::kMdNeighborArrayIndex];
    ctx->cbDcSignLevelCoeffNa = pcs.md_cb_dc_sign_level_coeff_na[pipeline::kMdNeighborArrayIndex];
    ctx->crDcSignLevelCoeffNa = pcs.md_cr_dc_sign_level_coeff_na[pipeline::kMdNeighborArrayIndex];
    ctx->txfmContextArray = pcs.md_txfm_context_array[pipeline::kMdNeighborArrayIndex];
}

// product_coding_loop.c:10652-:10699 svt_aom_init_sb_data. The pd_pass /
// skip_intra / lpd1_level ladder over the landed updateNeighbourArrays(Pd0)
// walls. The pad_hbd_pictures arm (:10031-:10112) is parked: the hbd input
// pic is P4-10; the 8-bit fold never pads (the live arms are all 8-bit).
void initSbData(FlCtx* ctx, const pipeline::MdPcs& pcs) {
    if (ctx->pd_pass == 0 /* PD_PASS_0 */) {
        if (!ctx->skip_intra) {
            updateNeighbourArraysPd0(ctx, pcs);
        }
    } else {
        updateNeighbourArrays(ctx, pcs);
    }
    ctx->coded_area_sb = 0;
    ctx->coded_area_sb_uv = 0;
    ctx->params_status = 0;
    ctx->copied_neigh_arrays = 0;
    if (ctx->pd_pass == 1 && ctx->lpd1_pd1_level > -1 /* REGULAR_PD1 */) {
        // LPD1: the packed-tx / unpack writes.
        ctx->tx_depth = 0;
        ctx->txb_itr = 0;
        ctx->txb_1d_offset = 0;
        ctx->lumaTxbSkipContext = 0;
        ctx->lumaDcSignContext = 0;
        ctx->cbTxbSkipContext = 0;
        ctx->cbDcSignContext = 0;
        ctx->crTxbSkipContext = 0;
        ctx->crDcSignContext = 0;
        ctx->indUvAvail = 0;
    } else if (ctx->pd_pass == 0) {
        ctx->tx_depth = 0;
        ctx->txb_1d_offset = 0;
        ctx->txb_itr = 0;
        ctx->lumaTxbSkipContext = 0;
        ctx->lumaDcSignContext = 0;
        ctx->mds_do_rdoq = 1;
        ctx->mds_do_spatial_sse = 0;
        ctx->mds_fast_coeff_est_level = ctx->rateEstPd0FastCoeffEstLevel;
        ctx->indUvAvail = 0;
    }
}

// product_coding_loop.c:10158-:10187 init_block_data.
void initBlockData(FlCtx* ctx, BlkMove* blk, int mi_row, int mi_col, pipeline::Part shape, std::uint32_t blk_idx_mds,
                   std::uint8_t palette_cfg, std::uint8_t palette_level, std::uint16_t* palette_colors_buf,
                   std::uint8_t* palette_idx_map_buf) {
    const MdGeom& blk_geom = ctx->geom;
    ctx->scalePalette = 0;
    ctx->blk_org_x = mi_col << kMiSizeLog2;
    ctx->blk_org_y = mi_row << kMiSizeLog2;
    ctx->round_origin_x = flRuv(ctx->blk_org_x);
    ctx->round_origin_y = flRuv(ctx->blk_org_y);
    ctx->has_uv = l16_rdo::isChromaReference(mi_row, mi_col, static_cast<l16_rdo::BlockSize>(blk_geom.bsize), 1, 1) ? 1 : 0;
    ctx->shape = static_cast<std::uint8_t>(shape);

    blk->mds_idx = static_cast<std::uint16_t>(blk_idx_mds);
    blk->qindex = ctx->qp_index;
    //  MD palette info buffer
    if (l16_rdo::allowPalette(palette_cfg, palette_level,
                              static_cast<l16_rdo::BlockSize>(blk_geom.bsize))) {
        if (blk->palette_mem == 0) {
            // md_rtime_alloc_palette_info (:10147-:10152): the caller-owned
            // bind (the A6C EB_MALLOC deviation).
            blk->palette_colors = palette_colors_buf;
            blk->palette_idx_map = palette_idx_map_buf;
            blk->palette_mem = 1;
        }
    }

    blk->palette_size[0] = 0;
    blk->palette_size[1] = 0;
    ctx->sb64_sq_no4xn_geom = 0;
    if (ctx->sb64SbSizeIs64 && blk_geom.bwidth == blk_geom.bheight && blk_geom.bsize > entropy::BLOCK_8X4) {
        ctx->sb64_sq_no4xn_geom = 1;
    }
}

// product_coding_loop.c:10193-:10277 update_redundant.
bool updateRedundant(FlCtx* ctx, const NsqTree& tree, const BlkMove& src, BlkMove* dst, unsigned nsi,
                     std::uint8_t palette_cfg, std::uint8_t palette_level) {
    const MdGeom& blk_geom = ctx->geom;

    // For SQ blocks, certain calculations are performed on the predicted/recon samples that
    // cannot be copied from the higher depth's redundant blocks (e.g. rec_dist_per_quadrant).
    // To avoid basing decisions on this uncomputed data (or copying erroneous data) do not
    // skip processing SQ blocks.
    if (ctx->shape == pipeline::PART_N || !ctx->redundant_blk) {
        return false;
    }

    // if PART_HB and nsi==0 --> if tested[PART_H][0] -> match
    // if PART_VB and nsi==0 --> if tested[PART_V][0] -> match
    // if PART_VA and nsi==0 --> if tested[PART_HA][0] -> match
    const BlkMove* redund_blk_ptr = nullptr;
    if (ctx->shape == pipeline::PART_HB && nsi == 0 && tree.testedH0) {
        redund_blk_ptr = &src;
    } else if (ctx->shape == pipeline::PART_VB && nsi == 0 && tree.testedV0) {
        redund_blk_ptr = &src;
    } else if (ctx->shape == pipeline::PART_VA && nsi == 0 && tree.testedHA0) {
        redund_blk_ptr = &src;
    } else if (ctx->shape == pipeline::PART_HB && nsi == 1 && tree.testedH1) {
        redund_blk_ptr = &src;
    } else if (ctx->shape == pipeline::PART_VB && nsi == 1 && tree.testedV1) {
        redund_blk_ptr = &src;
    }

    // if no redundant block identified, exit
    if (!redund_blk_ptr) {
        return false;
    }

    // Copy results
    moveBlkDataRedund(ctx, *redund_blk_ptr, dst, palette_cfg, palette_level);

    if (ctx->bypass_encdec && ctx->pd_pass == 1) {
        // If a redundant block is being tested, there must be a search over NSQ shapes and/or depth.
        // Therefore, we save the recon and coeffs under the blk_ptr, instead of writing directly to
        // a final buffer.  Once the final partition is selected, the recon/coeff will be copied to
        // the final buffer in svt_aom_encdec_update.

        // Copy recon
        const std::uint8_t bwidth = static_cast<std::uint8_t>(blk_geom.bwidth);
        const std::uint8_t bheight = static_cast<std::uint8_t>(blk_geom.bheight);
        const std::uint8_t bwidth_uv = static_cast<std::uint8_t>(blk_geom.bwidth_uv);
        const std::uint8_t bheight_uv = static_cast<std::uint8_t>(blk_geom.bheight_uv);
        const std::uint16_t sz = ctx->encoder_bit_depth_gt_8 ? sizeof(std::uint16_t) : sizeof(std::uint8_t);

        std::uint32_t dst_stride = dst->reconTmp.stride;
        std::uint32_t src_stride = redund_blk_ptr->reconTmp.stride;
        for (std::uint32_t i = 0; i < bheight; i++) {
            std::memcpy(dst->reconTmp.buf + (i * dst_stride) * sz,
                        redund_blk_ptr->reconTmp.buf + (i * src_stride) * sz,
                        bwidth * sz);
        }

        dst_stride = dst->reconTmp.u_stride;
        src_stride = redund_blk_ptr->reconTmp.u_stride;
        for (std::uint32_t i = 0; i < bheight_uv; i++) {
            std::memcpy(dst->reconTmp.u_buf + (i * dst_stride) * sz,
                        redund_blk_ptr->reconTmp.u_buf + (i * src_stride) * sz,
                        bwidth_uv * sz);
        }

        dst_stride = dst->reconTmp.v_stride;
        src_stride = redund_blk_ptr->reconTmp.v_stride;
        for (std::uint32_t i = 0; i < bheight_uv; i++) {
            std::memcpy(dst->reconTmp.v_buf + (i * dst_stride) * sz,
                        redund_blk_ptr->reconTmp.v_buf + (i * src_stride) * sz,
                        bwidth_uv * sz);
        }

        // Copy coeffs
        std::memcpy(dst->coeffY, redund_blk_ptr->coeffY, bheight * bwidth * sizeof(std::int32_t));
        std::memcpy(dst->coeffU, redund_blk_ptr->coeffU, bheight_uv * bwidth_uv * sizeof(std::int32_t));
        std::memcpy(dst->coeffV, redund_blk_ptr->coeffV, bheight_uv * bwidth_uv * sizeof(std::int32_t));
    }
    return true;
}

// product_coding_loop.c:10297-:10325 eval_sub_depth_skip_cond1.
bool evalSubDepthSkipCond1(const NsqSkipCtx& ctx, const NsqTree& tree, const SkipSubDepthCtrls& ctrls) {
    const std::uint8_t n = 4;
    float average, variance, std_deviation, sum = 0, sum1 = 0;

    // Compute the sum of all dist
    for (std::uint8_t q_idx = 0; q_idx < n; q_idx++) {
        sum = sum + static_cast<float>(ctx.rec_dist_per_quadrant[q_idx]);
    }
    average = sum / static_cast<float>(n);

    // Compute variance and standard deviation
    for (std::uint8_t q_idx = 0; q_idx < n; q_idx++) {
        sum1 = sum1 + static_cast<float>(pow(static_cast<float>(ctx.rec_dist_per_quadrant[q_idx]) - average, 2));
    }
    variance = sum1 / n;
    std_deviation = sqrtf(variance);

    const std::uint32_t count_non_zero_coeffs = tree.n0.cnt_nz_coeff;

    const std::uint32_t total_samples = (ctx.sq_size * ctx.sq_size);
    const std::uint32_t coeff_perc = (count_non_zero_coeffs * 100) / total_samples;

    if (std_deviation < static_cast<float>(ctrls.quad_deviation_th) && coeff_perc < ctrls.coeff_perc) {
        return true;
    }

    return false;
}

// product_coding_loop.c:10328-:10349 faster_md_settings_nsq.
void fasterMdSettingsNsq(FlCtx* ctx, const NsqTree& tree, NsqCtrls& ctrls, bool is_child, std::uint8_t gm_enabled,
                         std::uint8_t inj_psq_glb, std::uint8_t* params_status, std::uint8_t* gm_injection) {
    // Update GM settings based on SQ block mode
    if (gm_enabled && inj_psq_glb) {
        if (tree.testedN0) {
            const l16_rdo::PredictionMode sq_mode = tree.n0.mode;
            if (sq_mode != l16_rdo::GLOBAL_GLOBALMV && sq_mode != l16_rdo::GLOBALMV) {
                *params_status = 1;
                *gm_injection = 0;
            }
        }
    }

    // Update settings for sub_depth_block_lvl feature
    if (ctrls.sub_depth_block_lvl && ctx->pd_pass == 1 && is_child) {
        ctrls.sq_weight = 85 < ctrls.sq_weight ? 85 : ctrls.sq_weight;
        ctrls.nsq_split_cost_th = 60 < ctrls.nsq_split_cost_th ? 60 : ctrls.nsq_split_cost_th;
        ctrls.H_vs_V_split_rate_th = ctrls.H_vs_V_split_rate_th > 60 ? ctrls.H_vs_V_split_rate_th : 60;
        ctrls.non_HV_split_rate_th = ctrls.non_HV_split_rate_th > 60 ? ctrls.non_HV_split_rate_th : 60;
        *params_status = 1;
    }
}

// product_coding_loop.c:7734-:7798 post_mds0_nic_pruning. The qp fold
// threads as qp_scaling_enable/qp (the landed getQpBasedThScalingFactors).
void postMds0NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost) {
    const NicPruningCtrls& pruning_ctrls = ctrl;
    std::uint32_t q_weight, q_weight_denom;
    l16_rdo::mode_config::getQpBasedThScalingFactors(ctx->qp_scaling_enable != 0, &q_weight, &q_weight_denom, ctx->qp);
    std::uint64_t mds1_class_th = (ctx->slice_type_is_i || pruning_ctrls.mds1_class_th == (std::uint64_t)~0)
        ? (std::uint64_t)~0
        : divideAndRound64(pruning_ctrls.mds1_class_th * q_weight, q_weight_denom);
    std::uint8_t mds1_band_cnt = pruning_ctrls.mds1_band_cnt;
    std::uint16_t mds1_cand_th_rank_factor = pruning_ctrls.mds1_cand_th_rank_factor;

    std::uint64_t mds1_cand_base_th_intra = (pruning_ctrls.mds1_cand_base_th_intra == (std::uint64_t)~0)
        ? pruning_ctrls.mds1_cand_base_th_intra
        : divideAndRound64(pruning_ctrls.mds1_cand_base_th_intra * q_weight, q_weight_denom);

    std::uint64_t mds1_cand_base_th_inter = (pruning_ctrls.mds1_cand_base_th_inter == (std::uint64_t)~0)
        ? pruning_ctrls.mds1_cand_base_th_inter
        : divideAndRound64(pruning_ctrls.mds1_cand_base_th_inter * q_weight, q_weight_denom);
    MdCandBf** cand_bf_arr = ctx->cand_bf_ptr_array;
    for (std::uint32_t cidx = 0; cidx < kCandClassTotal; cidx++) {
        const std::uint64_t mds1_cand_th = isIntraClass(cidx) ? mds1_cand_base_th_intra : mds1_cand_base_th_inter;
        if ((mds1_cand_th != (std::uint64_t)~0 || mds1_class_th != (std::uint64_t)~0) &&
            ctx->md_stage_0_count[cidx] > 0 && ctx->md_stage_1_count[cidx] > 0) {
            const std::uint32_t* cand_buff = ctx->cand_buff_indices[cidx];
            const std::uint64_t best_cost = *cand_bf_arr[cand_buff[0]]->fast_cost;
            // inter class pruning
            if (best_cost && best_md_stage_cost && best_cost != best_md_stage_cost) {
                if (mds1_class_th == 0) {
                    ctx->md_stage_1_count[cidx] = 0;
                    continue;
                }
                std::uint64_t dev = ((best_cost - best_md_stage_cost) * 100) / best_md_stage_cost;
                if (dev) {
                    if (dev >= mds1_class_th) {
                        ctx->md_stage_1_count[cidx] = 0;
                        continue;
                    }
                    if (mds1_band_cnt >= 3 && ctx->md_stage_1_count[cidx] > 1) {
                        const std::uint8_t band_idx = static_cast<std::uint8_t>(dev * (mds1_band_cnt - 1) / mds1_class_th);
                        ctx->md_stage_1_count[cidx] =
                            static_cast<std::uint32_t>(divideAndRound64(ctx->md_stage_1_count[cidx], band_idx + 1));
                    }
                }
            }
            // intra class pruning
            std::uint32_t cand_count = 1;
            if (best_cost) {
                while (cand_count < ctx->md_stage_1_count[cidx] &&
                       (*cand_bf_arr[cand_buff[cand_count]]->fast_cost - best_cost) * 100 / best_cost <
                           mds1_cand_th / (mds1_cand_th_rank_factor ? mds1_cand_th_rank_factor * cand_count : 1)) {
                    cand_count++;
                }
            }
            ctx->md_stage_1_count[cidx] = cand_count;
        }
        ctx->md_stage_1_total_count += ctx->md_stage_1_count[cidx];
    }

    // If enabled, skip MDS1 when we have only one candidate
    if (pruning_ctrls.enable_skipping_mds1 && ctx->md_stage_1_total_count == 1) {
        ctx->perform_mds1 = 0;
    }
}

// product_coding_loop.c:7800-:7876 post_mds1_nic_pruning.
void postMds1NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost) {
    const NicPruningCtrls& pruning_ctrls = ctrl;

    std::uint32_t q_weight, q_weight_denom;
    l16_rdo::mode_config::getQpBasedThScalingFactors(ctx->qp_scaling_enable != 0, &q_weight, &q_weight_denom, ctx->qp);
    const std::uint64_t mds2_cand_th = (pruning_ctrls.mds2_cand_base_th == (std::uint64_t)~0)
        ? pruning_ctrls.mds2_cand_base_th
        : divideAndRound64(pruning_ctrls.mds2_cand_base_th * q_weight, q_weight_denom);

    const std::uint64_t mds2_class_th = (ctx->slice_type_is_i || pruning_ctrls.mds2_class_th == (std::uint64_t)~0)
        ? (std::uint64_t)~0
        : divideAndRound64(pruning_ctrls.mds2_class_th * q_weight, q_weight_denom);
    const std::uint8_t mds2_band_cnt = pruning_ctrls.mds2_band_cnt;
    const std::uint16_t mds2_relative_dev_th = pruning_ctrls.mds2_relative_dev_th;
    MdCandBf** cand_bf_arr = ctx->cand_bf_ptr_array;
    for (std::uint32_t cidx = 0; cidx < kCandClassTotal; cidx++) {
        if ((mds2_cand_th != (std::uint64_t)~0 || mds2_class_th != (std::uint64_t)~0) &&
            ctx->md_stage_1_count[cidx] > 0 && ctx->md_stage_2_count[cidx] > 0) {
            const std::uint32_t* cand_buff = ctx->cand_buff_indices[cidx];
            const std::uint64_t best_cost = *cand_bf_arr[cand_buff[0]]->full_cost;

            // class pruning
            if (best_cost && best_md_stage_cost && best_cost != best_md_stage_cost) {
                if (mds2_class_th == 0) {
                    ctx->md_stage_2_count[cidx] = 0;
                    continue;
                }
                std::uint64_t dev = ((best_cost - best_md_stage_cost) * 100) / best_md_stage_cost;
                if (dev) {
                    if (dev >= mds2_class_th) {
                        ctx->md_stage_2_count[cidx] = 0;
                        continue;
                    }
                    if (mds2_band_cnt >= 3 && ctx->md_stage_2_count[cidx] > 1) {
                        std::uint8_t band_idx = static_cast<std::uint8_t>(dev * (mds2_band_cnt - 1) / mds2_class_th);
                        ctx->md_stage_2_count[cidx] =
                            static_cast<std::uint32_t>(divideAndRound64(ctx->md_stage_2_count[cidx], band_idx + 1));
                    }
                }
            }
            // intra class pruning
            // candidate pruning
            if (ctx->md_stage_2_count[cidx] > 0) {
                std::uint32_t cand_count = 1;
                if (best_cost && cand_count < ctx->md_stage_2_count[cidx]) {
                    std::uint16_t mds2_cand_th_rank_factor = pruning_ctrls.mds2_cand_th_rank_factor;
                    // When enabled, modify the rank factor based on info from previous MD stages
                    if (mds2_cand_th_rank_factor) {
                        if (cidx != ctx->mds1_best_class_it) {
                            mds2_cand_th_rank_factor += 3;
                        } else if (ctx->mds0_best_idx == ctx->mds1_best_idx) {
                            mds2_cand_th_rank_factor += 2;
                        }
                    }
                    std::uint64_t dev =
                        (*cand_bf_arr[cand_buff[cand_count]]->full_cost - best_cost) * 100 / best_cost;
                    std::uint64_t prev_dev = dev;
                    while (
                        (!mds2_relative_dev_th || dev <= prev_dev + mds2_relative_dev_th) &&
                        (dev < mds2_cand_th / (mds2_cand_th_rank_factor ? mds2_cand_th_rank_factor * cand_count : 1))) {
                        cand_count++;
                        // Break out of loop if reached max cand_count to avoid accessing unallocated candidate buffer
                        if (cand_count >= ctx->md_stage_2_count[cidx]) {
                            break;
                        }
                        prev_dev = dev;
                        dev = (*cand_bf_arr[cand_buff[cand_count]]->full_cost - best_cost) * 100 / best_cost;
                    }
                }
                ctx->md_stage_2_count[cidx] = cand_count;
            }
        }
        ctx->md_stage_2_total_count += ctx->md_stage_2_count[cidx];
    }
}

// product_coding_loop.c:7878-:7938 post_mds2_nic_pruning.
void postMds2NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost) {
    const NicPruningCtrls& pruning_ctrls = ctrl;

    std::uint32_t q_weight, q_weight_denom;
    l16_rdo::mode_config::getQpBasedThScalingFactors(ctx->qp_scaling_enable != 0, &q_weight, &q_weight_denom, ctx->qp);
    const std::uint64_t mds3_cand_th = (pruning_ctrls.mds3_cand_base_th == (std::uint64_t)~0)
        ? pruning_ctrls.mds3_cand_base_th
        : divideAndRound64(pruning_ctrls.mds3_cand_base_th * q_weight, q_weight_denom);

    std::uint64_t mds3_class_th = (pruning_ctrls.mds3_class_th == (std::uint64_t)~0)
        ? pruning_ctrls.mds3_class_th
        : divideAndRound64(pruning_ctrls.mds3_class_th * q_weight, q_weight_denom);
    if (ctx->slice_type_is_i && mds3_class_th != (std::uint64_t)~0) {
        mds3_class_th = 25 > (mds3_class_th * pruning_ctrls.i_mds3_class_th_mult)
            ? 25
            : (mds3_class_th * pruning_ctrls.i_mds3_class_th_mult);
    }

    const std::uint8_t mds3_band_cnt = pruning_ctrls.mds3_band_cnt;
    MdCandBf** cand_bf_arr = ctx->cand_bf_ptr_array;
    ctx->md_stage_3_total_count = 0;
    for (std::uint32_t cidx = 0; cidx < kCandClassTotal; cidx++) {
        if ((mds3_cand_th != (std::uint64_t)~0 || mds3_class_th != (std::uint64_t)~0) &&
            ctx->md_stage_2_count[cidx] > 0 &&
            // Perform pruning with post-MDS2 THs to preserve the onion ring
            ctx->md_stage_3_count[cidx] > 0) {
            const std::uint32_t* cand_buff = ctx->cand_buff_indices[cidx];
            const std::uint64_t best_cost = *cand_bf_arr[cand_buff[0]]->full_cost;

            // inter class pruning
            if (best_cost && best_md_stage_cost && best_cost != best_md_stage_cost) {
                if (mds3_class_th == 0) {
                    ctx->md_stage_3_count[cidx] = 0;
                    continue;
                }
                std::uint64_t dev = ((best_cost - best_md_stage_cost) * 100) / best_md_stage_cost;
                if (dev) {
                    if (dev >= mds3_class_th) {
                        ctx->md_stage_3_count[cidx] = 0;
                        continue;
                    }
                    if (mds3_band_cnt >= 3 && ctx->md_stage_3_count[cidx] > 1) {
                        const std::uint8_t band_idx = static_cast<std::uint8_t>(dev * (mds3_band_cnt - 1) / mds3_class_th);
                        ctx->md_stage_3_count[cidx] =
                            static_cast<std::uint32_t>(divideAndRound64(ctx->md_stage_3_count[cidx], band_idx + 1));
                    }
                }
            }
            // intra class pruning
            std::uint32_t cand_count = 1;
            if (best_cost) {
                while (
                    cand_count < ctx->md_stage_3_count[cidx] &&
                    (((*cand_bf_arr[cand_buff[cand_count]]->full_cost - best_cost) * 100) / best_cost < mds3_cand_th)) {
                    cand_count++;
                }
            }
            ctx->md_stage_3_count[cidx] = cand_count;
        }
        ctx->md_stage_3_total_count += ctx->md_stage_3_count[cidx];
    }
}

// product_coding_loop.c:9771-:9895 update_skip_nsq_based_on_sq_recon_dist.
bool updateSkipNsqBasedOnSqReconDist(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls) {
    std::uint32_t max_part0_to_part1_dev = ctrls.max_part0_to_part1_dev;
    const pipeline::Part shape = ctx.shape;

    // return immediately if SQ, or NSQ but Parent not available, or max_part0_to_part1_dev is off
    if (shape == pipeline::PART_N || !tree.testedN0 || max_part0_to_part1_dev == 0) {
        return false;
    }

    const NsqSqBlk& sq_blk_ptr = tree.n0;

    // Derive the distortion/cost ratio
    const std::uint32_t full_lambda =
        ctx.hbd_md ? ctx.full_lambda_md[1] : ctx.full_lambda_md[0];
    const std::int64_t dist = rdCost(full_lambda, 0, sq_blk_ptr.full_dist);
    const std::uint64_t dist_cost_ratio =
        static_cast<std::uint64_t>((dist * 100) / static_cast<std::int64_t>(sq_blk_ptr.cost));
    const std::uint64_t min_ratio = 50;
    const std::uint64_t max_ratio = 100;
    const std::uint64_t modulated_th =
        (100 * (dist_cost_ratio - min_ratio)) / (max_ratio - min_ratio);

    // Modulate TH based on parent SQ pred_mode
    switch (sq_blk_ptr.mode) {
    case l16_rdo::NEWMV:
    case l16_rdo::NEW_NEWMV:
        max_part0_to_part1_dev = ((max_part0_to_part1_dev * 75) / 100);
        break;
    case l16_rdo::DC_PRED:
    case l16_rdo::H_PRED:
    case l16_rdo::V_PRED:
    case l16_rdo::NEAREST_NEARESTMV:
    case l16_rdo::NEAR_NEARMV:
        max_part0_to_part1_dev *= 2;
        break;
    case l16_rdo::D45_PRED:
    case l16_rdo::D135_PRED:
    case l16_rdo::D113_PRED:
    case l16_rdo::D157_PRED:
    case l16_rdo::D203_PRED:
    case l16_rdo::D67_PRED:
    case l16_rdo::SMOOTH_PRED:
    case l16_rdo::SMOOTH_H_PRED:
    case l16_rdo::SMOOTH_V_PRED:
    case l16_rdo::PAETH_PRED:
    case l16_rdo::GLOBALMV:
    case l16_rdo::GLOBAL_GLOBALMV:
        max_part0_to_part1_dev <<= 2;
        break;
    default:
        break;
    }

    if (shape == pipeline::PART_H || shape == pipeline::PART_HA || shape == pipeline::PART_HB ||
        shape == pipeline::PART_H4) {
        // multiply the TH by 4 when Parent is D45 or D135 (diagonal) or when Parent is D67 / V / D113 (H_path)
        if (sq_blk_ptr.mode == l16_rdo::V_PRED || sq_blk_ptr.mode == l16_rdo::D67_PRED ||
            sq_blk_ptr.mode == l16_rdo::D113_PRED || sq_blk_ptr.mode == l16_rdo::D45_PRED ||
            sq_blk_ptr.mode == l16_rdo::D135_PRED) {
            max_part0_to_part1_dev <<= 2;
        } else if (sq_blk_ptr.mode == l16_rdo::H_PRED) {
            max_part0_to_part1_dev = 0;
        }

        const std::uint64_t dist_q0 = 1 > ctx.rec_dist_per_quadrant[0] ? 1 : ctx.rec_dist_per_quadrant[0];
        const std::uint64_t dist_q1 = 1 > ctx.rec_dist_per_quadrant[1] ? 1 : ctx.rec_dist_per_quadrant[1];
        const std::uint64_t dist_q2 = 1 > ctx.rec_dist_per_quadrant[2] ? 1 : ctx.rec_dist_per_quadrant[2];
        const std::uint64_t dist_q3 = 1 > ctx.rec_dist_per_quadrant[3] ? 1 : ctx.rec_dist_per_quadrant[3];

        const std::uint64_t dist_h0 = dist_q0 + dist_q1;
        const std::uint64_t dist_h1 = dist_q2 + dist_q3;

        const std::uint32_t dev = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_h0) - static_cast<std::int64_t>(dist_h1))) * 100) /
            (dist_h0 < dist_h1 ? dist_h0 : dist_h1));
        // TH = TH + TH * Min(dev_0,dev_1); dev_0 is q0 - to - q1 deviation, and dev_1 is q2 - to - q3 deviation
        const std::uint32_t quad_dev_t = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_q0) - static_cast<std::int64_t>(dist_q1))) * 100) /
            (dist_q0 < dist_q1 ? dist_q0 : dist_q1));
        const std::uint32_t quad_dev_b = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_q2) - static_cast<std::int64_t>(dist_q3))) * 100) /
            (dist_q2 < dist_q3 ? dist_q2 : dist_q3));
        max_part0_to_part1_dev = max_part0_to_part1_dev +
            ((static_cast<std::uint64_t>(max_part0_to_part1_dev) * (quad_dev_t < quad_dev_b ? quad_dev_t : quad_dev_b)) /
             100);

        max_part0_to_part1_dev = static_cast<std::uint32_t>((dist_cost_ratio <= min_ratio)
                                                                ? 0
                                                                : (dist_cost_ratio <= max_ratio)
                                                                ? (static_cast<std::uint64_t>(max_part0_to_part1_dev) *
                                                                   modulated_th) /
                                                            100
                                                                : dist_cost_ratio);
        if (dev < max_part0_to_part1_dev) {
            return true;
        }
    }

    if (shape == pipeline::PART_V || shape == pipeline::PART_VA || shape == pipeline::PART_VB ||
        shape == pipeline::PART_V4) {
        // multiply the TH by 4 when Parent is D45 or D135 (diagonal) or when Parent is D157 / H / D203 (V_path)
        if (sq_blk_ptr.mode == l16_rdo::H_PRED || sq_blk_ptr.mode == l16_rdo::D157_PRED ||
            sq_blk_ptr.mode == l16_rdo::D203_PRED || sq_blk_ptr.mode == l16_rdo::D45_PRED ||
            sq_blk_ptr.mode == l16_rdo::D135_PRED) {
            max_part0_to_part1_dev <<= 2;
        } else if (sq_blk_ptr.mode == l16_rdo::V_PRED) {
            max_part0_to_part1_dev = 0;
        }

        const std::uint64_t dist_q0 = 1 > ctx.rec_dist_per_quadrant[0] ? 1 : ctx.rec_dist_per_quadrant[0];
        const std::uint64_t dist_q1 = 1 > ctx.rec_dist_per_quadrant[1] ? 1 : ctx.rec_dist_per_quadrant[1];
        const std::uint64_t dist_q2 = 1 > ctx.rec_dist_per_quadrant[2] ? 1 : ctx.rec_dist_per_quadrant[2];
        const std::uint64_t dist_q3 = 1 > ctx.rec_dist_per_quadrant[3] ? 1 : ctx.rec_dist_per_quadrant[3];

        const std::uint64_t dist_v0 = dist_q0 + dist_q2;
        const std::uint64_t dist_v1 = dist_q1 + dist_q3;

        const std::uint32_t dev = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_v0) - static_cast<std::int64_t>(dist_v1))) * 100) /
            (dist_v0 < dist_v1 ? dist_v0 : dist_v1));

        // TH = TH + TH * Min(dev_0,dev_1); dev_0 is q0-to-q2 deviation, and dev_1 is q1-to-q3 deviation
        const std::uint32_t quad_dev_l = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_q0) - static_cast<std::int64_t>(dist_q2))) * 100) /
            (dist_q0 < dist_q2 ? dist_q0 : dist_q2));
        const std::uint32_t quad_dev_r = static_cast<std::uint32_t>(
            ((abs64(static_cast<std::int64_t>(dist_q1) - static_cast<std::int64_t>(dist_q3))) * 100) /
            (dist_q1 < dist_q3 ? dist_q1 : dist_q3));
        max_part0_to_part1_dev = max_part0_to_part1_dev +
            ((static_cast<std::uint64_t>(max_part0_to_part1_dev) * (quad_dev_l < quad_dev_r ? quad_dev_l : quad_dev_r)) /
             100);

        max_part0_to_part1_dev = static_cast<std::uint32_t>((dist_cost_ratio <= min_ratio)
                                                                ? 0
                                                                : (dist_cost_ratio <= max_ratio)
                                                                ? (static_cast<std::uint64_t>(max_part0_to_part1_dev) *
                                                                   modulated_th) /
                                                            100
                                                                : dist_cost_ratio);
        if (dev < max_part0_to_part1_dev) {
            return true;
        }
    }
    return false;
}

// product_coding_loop.c:9909-:9986 update_skip_nsq_shapes.
bool updateSkipNsqShapes(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls) {
    const pipeline::Part shape = ctx.shape;
    std::uint8_t skip_nsq = 0;
    std::uint32_t sq_weight = ctrls.sq_weight;
    // return immediately if the skip nsq threshold is infinite
    if (sq_weight == 0xFFFFFFFFu) {
        return skip_nsq;
    }

    // use a conservative threshold for H4, V4 blocks
    if (shape == pipeline::PART_H4 || shape == pipeline::PART_V4) {
        sq_weight += static_cast<std::uint32_t>(kConservativeOffset0);
    }

    if (shape == pipeline::PART_HA || shape == pipeline::PART_HB || shape == pipeline::PART_H4) {
        if (tree.testedN0 && tree.testedH0 && tree.testedH1) {
            // Use aggressive thresholds for blocks without coeffs
            if (shape == pipeline::PART_HA) {
                if (!tree.h0.blockHasCoeff) {
                    sq_weight = static_cast<std::uint32_t>(static_cast<std::int32_t>(sq_weight) + kAggressiveOffset1);
                }
            }
            if (shape == pipeline::PART_HB) {
                if (!tree.h1.blockHasCoeff) {
                    sq_weight = static_cast<std::uint32_t>(static_cast<std::int32_t>(sq_weight) + kAggressiveOffset1);
                }
            }

            // compute the cost of the SQ block and H block
            const std::uint64_t sq_cost = tree.n0.cost;
            const std::uint64_t h_cost = tree.h0.cost + tree.h1.cost;

            // Determine if nsq shapes can be skipped based on the relative cost of SQ and H blocks
            skip_nsq = h_cost > ((sq_cost * sq_weight) / 100);
            // If not skipping, perform a check on the relative H/V costs
            if (!skip_nsq && tree.testedV0 && tree.testedV1) {
                //compute the cost of V partition
                const std::uint64_t v_cost = tree.v0.cost + tree.v1.cost;
                const std::uint32_t v_weight = ctrls.hv_weight;
                //if the cost of H partition is bigger than the V partition by a certain percentage
                skip_nsq = h_cost > ((v_cost * v_weight) / 100);
            }
        }
    }

    if (shape == pipeline::PART_VA || shape == pipeline::PART_VB || shape == pipeline::PART_V4) {
        if (tree.testedN0 && tree.testedV0 && tree.testedV1) {
            // Use aggressive thresholds for blocks without coeffs
            if (shape == pipeline::PART_VA) {
                if (!tree.v0.blockHasCoeff) {
                    sq_weight = static_cast<std::uint32_t>(static_cast<std::int32_t>(sq_weight) + kAggressiveOffset1);
                }
            }
            if (shape == pipeline::PART_VB) {
                if (!tree.v1.blockHasCoeff) {
                    sq_weight = static_cast<std::uint32_t>(static_cast<std::int32_t>(sq_weight) + kAggressiveOffset1);
                }
            }

            // compute the cost of the SQ block and V block
            const std::uint64_t sq_cost = tree.n0.cost;
            const std::uint64_t v_cost = tree.v0.cost + tree.v1.cost;

            // Determine if nsq shapes can be skipped based on the relative cost of SQ and V blocks
            skip_nsq = v_cost > ((sq_cost * sq_weight) / 100);

            // If not skipping, perform a check on the relative H/V costs
            if (!skip_nsq && tree.testedH0 && tree.testedH1) {
                const std::uint64_t h_cost = tree.h0.cost + tree.h1.cost;
                const std::uint32_t h_weight = ctrls.hv_weight;
                //if the cost of V partition is bigger than the H partition by a certain percentage
                skip_nsq = v_cost > ((h_cost * h_weight) / 100);
            }
        }
    }

    return skip_nsq;
}

// product_coding_loop.c:9988-:10024 update_skip_nsq_based_on_sq_txs.
bool updateSkipNsqBasedOnSqTxs(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqPsqTxsCtrls& txs) {
    const pipeline::Part shape = ctx.shape;

    // return immediately if SQ, or NSQ but Parent not available, or sq_txs is off
    if (shape == pipeline::PART_N || !tree.testedN0 || !txs.enabled) {
        return false;
    }

    const NsqSqBlk& sq_md_blk_arr_nsq = tree.n0;
    if ((ctx.min_nz_h != 0xFFFF) && (ctx.min_nz_v != 0xFFFF)) {
        const std::uint32_t hv_to_sq_th = txs.hv_to_sq_th;
        const std::uint32_t h_to_v_th = txs.h_to_v_th;
        const std::uint16_t cnt_h_min = ctx.min_nz_h;
        const std::uint16_t cnt_v_min = ctx.min_nz_v;
        const std::uint16_t cnt_h_best = static_cast<std::uint16_t>(cnt_h_min << 1);
        const std::uint16_t cnt_v_best = static_cast<std::uint16_t>(cnt_v_min << 1);

        if ((cnt_h_best >= ((sq_md_blk_arr_nsq.cnt_nz_coeff * hv_to_sq_th) / 100)) &&
            (cnt_v_best >= ((sq_md_blk_arr_nsq.cnt_nz_coeff * hv_to_sq_th) / 100))) {
            return true;
        }

        if (shape == pipeline::PART_H || shape == pipeline::PART_HA || shape == pipeline::PART_HB ||
            shape == pipeline::PART_H4) {
            if ((cnt_v_best <= cnt_h_best) &&
                (cnt_h_best >= ((sq_md_blk_arr_nsq.cnt_nz_coeff * h_to_v_th) / 100))) {
                return true;
            }
        }

        if (shape == pipeline::PART_V || shape == pipeline::PART_VA || shape == pipeline::PART_VB ||
            shape == pipeline::PART_V4) {
            if ((cnt_h_best <= cnt_v_best) &&
                (cnt_v_best >= ((sq_md_blk_arr_nsq.cnt_nz_coeff * h_to_v_th) / 100))) {
                return true;
            }
        }
    }

    return false;
}

// product_coding_loop.c:10279-:10295 get_skip_processing_nsq_block.
bool getSkipProcessingNsqBlock(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls,
                               const NsqPsqTxsCtrls& txs, bool split_flag, bool do_md_recon, int cm_mi_rows,
                               int cm_mi_cols, const l16_rdo::MdRateEstimationContext& me) {
    if (updateSkipNsqBasedOnSplitRate(ctx, tree, ctrls, split_flag, do_md_recon, cm_mi_rows, cm_mi_cols, me)) {
        return true;
    }
    if (updateSkipNsqBasedOnSqTxs(ctx, tree, txs)) {
        return true;
    }
    if (updateSkipNsqBasedOnSqReconDist(ctx, tree, ctrls)) {
        return true;
    }
    if (updateSkipNsqShapes(ctx, tree, ctrls)) {
        return true;
    }
    return false;
}

// AOMMIN over the uint32 distortion pair (definitions.h).
static std::uint32_t minU32(std::uint32_t a, std::uint32_t b) {
    return a < b ? a : b;
}

// The two-buffer VAR(W, H) instances at 8x8/16x16 (C_DEFAULT/variance.c
// :184-:190). The landed analysis::variance8x8/16x16 carry the AN8
// offs-folded single-buffer call shape (screen-content), so the mefn
// dispatch composes these two from the landed varianceCore - the same
// macro body, the general two-buffer shape the PU1 enumeration names.
static std::uint32_t variance8x8Vf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                   std::uint32_t* sse) {
    int sum;
    analysis::varianceCore(a, aStride, b, bStride, 8, 8, sse, &sum);
    return *sse - static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (8 * 8));
}
static std::uint32_t variance16x16Vf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                     std::uint32_t* sse) {
    int sum;
    analysis::varianceCore(a, aStride, b, bStride, 16, 16, sse, &sum);
    return *sse - static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (16 * 16));
}

// svt_aom_mefn_ptr (av1me.h:69), the C-kernel dispatch: per-bsize the
// VAR(W, H) instance whose dims name the BlockSize.
static const VarianceFn kMefnVfTable[entropy::BLOCK_SIZES_ALL] = {
    analysis::variance4x4,    // BLOCK_4X4
    analysis::variance4x8,    // BLOCK_4X8
    analysis::variance8x4,    // BLOCK_8X4
    variance8x8Vf,            // BLOCK_8X8
    analysis::variance8x16,   // BLOCK_8X16
    analysis::variance16x8,   // BLOCK_16X8
    variance16x16Vf,          // BLOCK_16X16
    analysis::variance16x32,  // BLOCK_16X32
    analysis::variance32x16,  // BLOCK_32X16
    analysis::variance32x32,  // BLOCK_32X32
    analysis::variance32x64,  // BLOCK_32X64
    analysis::variance64x32,  // BLOCK_64X32
    analysis::variance64x64,  // BLOCK_64X64
    analysis::variance64x128, // BLOCK_64X128
    analysis::variance128x64, // BLOCK_128X64
    analysis::variance128x128,// BLOCK_128X128
    analysis::variance4x16,   // BLOCK_4X16
    analysis::variance16x4,   // BLOCK_16X4
    analysis::variance8x32,   // BLOCK_8X32
    analysis::variance32x8,   // BLOCK_32X8
    analysis::variance16x64,  // BLOCK_16X64
    analysis::variance64x16,  // BLOCK_64X16
};

VarianceFn mefnVf(entropy::BlockSize bsize) {
    return kMefnVfTable[bsize];
}

// definitions.h:1599-1601 is_inter_mode via the landed l16 helper
// (rate_est.h:816-817).
static bool isInterMode(l16_rdo::PredictionMode mode) {
    return l16_rdo::isInterMode(static_cast<std::int32_t>(mode)) != 0;
}

// product_coding_loop.c:966-:979 fast_loop_core_pd0.
void fastLoopCorePd0(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index,
                     std::uint32_t cu_origin_index) {
    MdCand* cand = cand_bf->cand;
    const PicBuf& pred = cand_bf->pred;

    // intrabc not allowed in light_pd0
    ctx->predTable[isInterMode(cand->mode)](*ctx, *cand_bf);
    VarianceFn vf = mefnVf(ctx->geom.bsize);
    std::uint32_t sse;
    const std::uint8_t* pred_y = pred.buf + cu_origin_index;
    const std::uint8_t* src_y = input_pic.buf + input_origin_index;
    *cand_bf->fast_cost = vf(pred_y, pred.stride, src_y, input_pic.stride, &sse);
}

// rd_cost.h:36-38 RDCOST (RDDIV_BITS = 7, rd_cost.h:33; AV1_PROB_COST_SHIFT
// = 9) + ROUND_POWER_OF_TWO (definitions.h:457).
static std::int64_t rdCost(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist) {
    const std::int64_t rm = static_cast<std::int64_t>(rate) * static_cast<std::int64_t>(lambda);
    return roundPowerOfTwo64(rm, kAv1ProbCostShift) + static_cast<std::int64_t>(dist) * (1 << kRddivBits);
}

// definitions.h:1595-1597 is_intra_mode = mode < INTRA_MODE_END = mode <
// NEARESTMV = mode < INTRA_MODES.
static bool isIntraMode(l16_rdo::PredictionMode mode) {
    return static_cast<std::int32_t>(mode) < l16_rdo::INTRA_MODES;
}

// The vf_hbd_10 slot (av1me.h:60): the hbd variance is the landed
// analysis::packunpack::varianceHighbd at the block dims (uint16 planes
// through the CONVERT_TO_BYTEPTR casts).
static std::uint32_t mefnVfHbd10(const std::uint16_t* pred, std::uint32_t predStride, const std::uint16_t* src,
                                 std::uint32_t srcStride, std::uint32_t w, std::uint32_t h, std::uint32_t* sse) {
    return analysis::packunpack::varianceHighbd(pred, static_cast<int>(predStride), src, static_cast<int>(srcStride),
                                                static_cast<int>(w), static_cast<int>(h), sse);
}

// product_coding_loop.c:981-:1038 fast_loop_core_light_pd1; assumes luma
// only, 8bit only, and that SSD is not used.
void fastLoopCoreLightPd1(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    std::uint64_t luma_fast_dist;
    const std::uint64_t full_lambda = ctx->full_lambda_md[0];

    MdCand* cand = cand_bf->cand;
    const PicBuf& pred = cand_bf->pred;
    // If not first candidate to be tested, take advantage of known info to skip current candidate
    if (ctx->mds0_best_cost != (std::uint64_t)~0) {
        if (isIntraMode(cand->mode) && ctx->cand_elim_enabled) {
            const std::uint64_t best_dist = ctx->cand_bf_ptr_array[ctx->mds0_best_idx]->luma_fast_dist;

            // Use more aggressive dc_only_th at MDS0
            std::uint32_t th = cand->mode != l16_rdo::DC_PRED ? ctx->dc_only_th : ctx->skip_dc_th;
            th *= (ctx->geom.bheight * ctx->geom.bwidth);
            if (best_dist < th) {
                // already injected/tested; set cost to max and exit
                *cand_bf->fast_cost = kMaxModeCost;
                return;
            }
        }
    }
    // Prediction
    ctx->uv_intra_comp_only = false;
    ctx->predTable[isInterMode(cand->mode)](*ctx, *cand_bf);
    // Distortion
    VarianceFn vf = mefnVf(ctx->geom.bsize);
    std::uint32_t sse;
    const std::uint8_t* pred_y = pred.buf;
    const std::uint8_t* src_y = input_pic.buf + input_origin_index;
    cand_bf->luma_fast_dist = vf(pred_y, pred.stride, src_y, input_pic.stride, &sse);
    // Shift variance by 4 because we use full lambda in the cost (since variance is proportional to sse)
    // and full lambda is set with the expectation the variance is a squared metric shifted by 4 (the same
    // shift is applied to sse in the full loop)
    luma_fast_dist = cand_bf->luma_fast_dist << 4;
    // Set full_dist to sse because it's used by lpd1_bypass_tx_th to skip the TX
    cand_bf->full_dist = sse;
    // If distortion cost is greater than the best cost, exit early. This candidate will never be
    // selected b/c only one candidate is sent to MDS3
    if (ctx->mds0_best_cost != (std::uint64_t)~0) {
        const std::uint64_t distortion_cost = static_cast<std::uint64_t>(rdCost(full_lambda, 0, luma_fast_dist));
        if (distortion_cost > ctx->mds0_best_cost) {
            *cand_bf->fast_cost = kMaxModeCost;
            return;
        }
    }

    // Fast Cost
    if (ctx->shut_fast_rate) {
        *cand_bf->fast_cost = luma_fast_dist;
        cand_bf->fast_luma_rate = 0;
        cand_bf->fast_chroma_rate = 0;
    } else {
        *cand_bf->fast_cost = ctx->fastCostTable[isInterMode(cand->mode)](*ctx, *cand_bf, full_lambda, luma_fast_dist);
    }
}

// product_coding_loop.c:1040-:1136 obmc_trans_face_off.
void obmcTransFaceOff(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    // 10bit lambda is shifted left by 4 to account for the difference in range between 8bit/10bit SSE. The 10bit variance function
    // automatically shifts the variance so the variance of 10bit will match the range of 8bit. Therefore, the shifted lambda is not
    // needed, and as such, the shift is nullified here so the lambda/distortion are properly proportioned.
    const std::uint64_t full_lambda = ctx->hbd_md ? static_cast<std::uint64_t>(ctx->full_lambda_md[1]) >> 4
                                                  : ctx->full_lambda_md[0];
    MdCand* cand = cand_bf->cand;
    const PicBuf& pred = cand_bf->pred;

        if (l16_rdo::isInterSinglerefMode(cand->mode) != 0) {
        const std::int32_t rf[2] = {cand->ref_frame[0], cand->ref_frame[1]};

        const std::uint8_t is_obmc_allowed =
            ctx->obmcAllowedFn(*ctx, *cand) ? 1 : 0;  // == OBMC_CAUSAL

        if (isInterMode(cand->mode) && is_obmc_allowed && cand->motion_mode == kSimpleTranslation &&
            cand->is_interintra_used == 0) {
            // Derive the fast luma rate of OBMC
            const int last_motion_mode_allowed = ctx->motionModeAllowedFn(*ctx, *cand);
            std::int32_t inter_mode_bits_num_translation = 0;
            std::int32_t inter_mode_bits_num_obmc = 0;

            switch (last_motion_mode_allowed) {
            case kSimpleTranslation:
                break;
            case kObmcCausal:
                inter_mode_bits_num_translation =
                    ctx->motionModeFacBits1[static_cast<int>(ctx->geom.bsize) * 2 + 0];
                inter_mode_bits_num_obmc = ctx->motionModeFacBits1[static_cast<int>(ctx->geom.bsize) * 2 + 1];
                break;
            default:
                inter_mode_bits_num_translation = ctx->motionModeFacBits[static_cast<int>(ctx->geom.bsize) *
                                                                             static_cast<int>(kSimpleTranslation)];
                inter_mode_bits_num_obmc =
                    ctx->motionModeFacBits[static_cast<int>(ctx->geom.bsize) * static_cast<int>(kObmcCausal)];
                break;
            }
            const std::uint64_t obmc_fast_luma_rate =
                cand_bf->fast_luma_rate + inter_mode_bits_num_obmc - inter_mode_bits_num_translation;
            std::uint64_t luma_fast_dist;
            // Take a copy of the simple-translation results
            const std::uint64_t simple_translation_cost = *cand_bf->fast_cost;
            const std::uint64_t simple_translation_fast_luma_rate = cand_bf->fast_luma_rate;
            const std::uint64_t simple_translation_fast_chroma_rate = cand_bf->fast_chroma_rate;
            const std::uint64_t simple_translation_luma_fast_distortion = cand_bf->luma_fast_dist;
            // Modify the motion-mode
            cand->motion_mode = kObmcCausal;

            // Prediction
            ctx->uv_intra_comp_only = false;
            ctx->obmcPredFn(*ctx, *cand_bf);

            // Distortion
            std::uint32_t sse;
            if (!ctx->hbd_md) {
                VarianceFn vf = mefnVf(ctx->geom.bsize);
                const std::uint8_t* pred_y = pred.buf;
                const std::uint8_t* src_y = input_pic.buf + input_origin_index;
                cand_bf->luma_fast_dist = vf(pred_y, pred.stride, src_y, input_pic.stride, &sse);
            } else {
                const std::uint16_t* pred_y = reinterpret_cast<const std::uint16_t*>(pred.buf);
                const std::uint16_t* src_y = reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index;
                cand_bf->luma_fast_dist = mefnVfHbd10(pred_y, pred.stride, src_y, input_pic.stride,
                                                      ctx->geom.bwidth, ctx->geom.bheight, &sse);
            }
            // Shift variance by 4 because we use full lambda in the cost (since variance is proportional to sse)
            // and full lambda is set with the expectation the variance is a squared metric shifted by 4 (the same
            // shift is applied to sse in the full loop)
            luma_fast_dist = cand_bf->luma_fast_dist << 4;
            cand_bf->fast_luma_rate = obmc_fast_luma_rate;
            *cand_bf->fast_cost =
                static_cast<std::uint64_t>(rdCost(full_lambda, cand_bf->fast_luma_rate + cand_bf->fast_chroma_rate,
                                                  luma_fast_dist));
            if (simple_translation_cost < *cand_bf->fast_cost) {
                // Restore the simple-translation results
                cand->motion_mode = kSimpleTranslation;
                *cand_bf->fast_cost = simple_translation_cost;
                cand_bf->fast_luma_rate = simple_translation_fast_luma_rate;
                cand_bf->fast_chroma_rate = simple_translation_fast_chroma_rate;
                cand_bf->luma_fast_dist = simple_translation_luma_fast_distortion;
                cand_bf->valid_luma_pred = 0;
            } else {
                cand_bf->valid_luma_pred = 1;
            }
        }
    }
}

// product_coding_loop.c:1209-:1293 fast_loop_core.
void fastLoopCore(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    std::uint64_t luma_fast_dist;
    // 10bit lambda is shifted left by 4 to account for the difference in range between 8bit/10bit SSE. The 10bit variance function
    // automatically shifts the variance so the variance of 10bit will match the range of 8bit. Therefore, the shifted lambda is not
    // needed, and as such, the shift is nullified here so the lambda/distortion are properly proportioned.
    const std::uint64_t full_lambda = ctx->hbd_md ? static_cast<std::uint64_t>(ctx->full_lambda_md[1]) >> 4
                                                  : ctx->full_lambda_md[0];
    MdCand* cand = cand_bf->cand;
    const PicBuf& pred = cand_bf->pred;
    // Prediction
    ctx->uv_intra_comp_only = false;
    ctx->predTable[isInterMode(cand->mode) || cand->use_intrabc ? 1 : 0](*ctx, *cand_bf);
    if (ctx->mds0_use_hadamard_blk) {
        std::uint32_t satd = 0;
        pipeline::hadamardPath(input_pic.buf, input_pic.stride, input_origin_index, pred.buf, pred.stride,
                               reinterpret_cast<std::int16_t*>(cand_bf->residual.buf), cand_bf->residual.stride,
                               ctx->txCoeffBuf, ctx->geom.bsize, ctx->hbd_md != 0, &satd);
        cand_bf->luma_fast_dist = satd;

        luma_fast_dist = cand_bf->luma_fast_dist << 4;
    } else {
        // Distortion
        std::uint32_t sse;
        if (!ctx->hbd_md) {
            VarianceFn vf = mefnVf(ctx->geom.bsize);
            const std::uint8_t* pred_y = pred.buf;
            const std::uint8_t* src_y = input_pic.buf + input_origin_index;
            cand_bf->luma_fast_dist = vf(pred_y, pred.stride, src_y, input_pic.stride, &sse);
        } else {
            const std::uint16_t* pred_y = reinterpret_cast<const std::uint16_t*>(pred.buf);
            const std::uint16_t* src_y = reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index;
            cand_bf->luma_fast_dist = mefnVfHbd10(pred_y, pred.stride, src_y, input_pic.stride, ctx->geom.bwidth,
                                                  ctx->geom.bheight, &sse);
        }
        // Shift variance by 4 because we use full lambda in the cost (since variance is proportional to sse)
        // and full lambda is set with the expectation the variance is a squared metric shifted by 4 (the same
        // shift is applied to sse in the full loop)
        luma_fast_dist = cand_bf->luma_fast_dist << 4;
    }
    if (ctx->pruning_method_th && ctx->pd_pass == 1) {
        if (ctx->pruning_method_th != (std::uint8_t)~0 &&
            (minU32(ctx->md_me_dist, ctx->md_pme_dist) / (ctx->geom.bwidth * ctx->geom.bheight)) >
                ctx->pruning_method_th) {
            if (ctx->per_class_dist_to_cost_th[cand_bf->cand->cand_class] != (std::uint16_t)~0 &&
                ctx->mds0_best_cost_per_class[cand_bf->cand->cand_class] != (std::uint64_t)~0) {
                const std::uint64_t distortion_cost =
                    static_cast<std::uint64_t>(rdCost(full_lambda, 0, luma_fast_dist));
                if ((100 * static_cast<std::int64_t>(static_cast<std::int64_t>(distortion_cost) -
                                                     static_cast<std::int64_t>(
                                                         ctx->mds0_best_cost_per_class[cand_bf->cand->cand_class]))) >
                    (static_cast<std::int64_t>(ctx->mds0_best_cost_per_class[cand_bf->cand->cand_class]) *
                     ctx->per_class_dist_to_cost_th[cand_bf->cand->cand_class])) {
                    *cand_bf->fast_cost = kMaxModeCost;
                    return;
                }
            }
        } else {
            if (ctx->dist_to_cost_th != (std::uint16_t)~0 && ctx->mds0_best_cost != (std::uint64_t)~0) {
                const std::uint64_t distortion_cost = static_cast<std::uint64_t>(rdCost(full_lambda, 0, luma_fast_dist));
                if ((100 * static_cast<std::int64_t>(static_cast<std::int64_t>(distortion_cost) -
                                                     static_cast<std::int64_t>(ctx->mds0_best_cost))) >
                    (static_cast<std::int64_t>(ctx->mds0_best_cost) * ctx->dist_to_cost_th)) {
                    *cand_bf->fast_cost = kMaxModeCost;
                    return;
                }
            }
        }
    }
    // Fast Cost
    if (ctx->shut_fast_rate) {
        *cand_bf->fast_cost = luma_fast_dist;
        cand_bf->fast_luma_rate = 0;
        cand_bf->fast_chroma_rate = 0;
    } else {
        *cand_bf->fast_cost = ctx->fastCostTable[isInterMode(cand->mode)](*ctx, *cand_bf, full_lambda, luma_fast_dist);
    }
    cand_bf->valid_luma_pred = 1;

    if (ctx->obmc_enabled && ctx->obmc_trans_face_off == 1) {
        obmcTransFaceOff(cand_bf, ctx, input_pic, input_origin_index);
    }
    // Init full cost in case we bypass stage1/stage2
    *cand_bf->full_cost = *cand_bf->fast_cost;
}

// product_coding_loop.c:1500-:1580 process_cand_itr: returns true if the
// candidate should be processed during the current MDS0 iteration.
bool processCandItr(const FlCtx& ctx, const MdCand& cand, std::uint8_t itr, l16_rdo::PredictionMode best_reg_intra_mode,
                    std::uint64_t best_reg_intra_cost, const std::uint64_t* regular_intra_cost) {
    const bool any_skip_angular = ctx.skip_angular_delta1_th != -1 || ctx.skip_angular_delta2_th != -1 ||
        ctx.skip_angular_delta3_th != -1;
    if (itr == 0) {
        if (ctx.reduce_filter_intra && any_skip_angular) {
            // Eval regular only if itr=0 (i.e. skip angular and skip filter)
            if (cand.angle_delta_y != 0 || cand.filter_intra_mode != 5 /* FILTER_INTRA_MODES */) {
                return false;
            }
        } else if (any_skip_angular) {
            // Eval regular and filter intra only if itr=0 (i.e. skip angular)
            if (cand.angle_delta_y != 0) {
                return false;
            }
        } else {  // if (ctx->cand_reduction_ctrls.reduce_filter_intra)
            // Eval regular and angular only if itr=0 (i.e. skip filter)
            if (cand.filter_intra_mode != 5 /* FILTER_INTRA_MODES */) {
                return false;
            }
        }
    } else {
        if (ctx.reduce_filter_intra && any_skip_angular) {
            // Eval angular and filter intra if itr=1 (i.e. skip regular)
            if (cand.angle_delta_y == 0 && cand.filter_intra_mode == 5 /* FILTER_INTRA_MODES */) {
                return false;
            }
        } else if (any_skip_angular) {
            // Eval angular only if itr=1 (i.e. skip regular and skip filter intra)
            if (cand.angle_delta_y == 0) {
                return false;
            }
        } else {  // if (ctx->cand_reduction_ctrls.reduce_filter_intra)
            // Eval filter intra only if itr=1 (i.e. skip regular and skip angular)
            if (cand.filter_intra_mode == 5 /* FILTER_INTRA_MODES */) {
                return false;
            }
        }
        // Use regular info to reduce angular processing
        // Eval the child-angular if the parent-angular is the best out of the regular modes (i.e. itr=0 eval)
        if (cand.filter_intra_mode == 5 /* FILTER_INTRA_MODES */) {
            if (best_reg_intra_mode != cand.mode) {
                if (ctx.skip_angular_delta1_th != -1 && (cand.angle_delta_y < 0 ? -cand.angle_delta_y : cand.angle_delta_y) == 1 &&
                    (((regular_intra_cost[cand.mode] - (best_reg_intra_cost > 1 ? best_reg_intra_cost : 1)) * 100) >
                     ctx.skip_angular_delta1_th * best_reg_intra_cost)) {
                    return false;
                } else if (ctx.skip_angular_delta2_th != -1 &&
                           (cand.angle_delta_y < 0 ? -cand.angle_delta_y : cand.angle_delta_y) == 2 &&
                           (((regular_intra_cost[cand.mode] - (best_reg_intra_cost > 1 ? best_reg_intra_cost : 1)) * 100) >
                            ctx.skip_angular_delta2_th * best_reg_intra_cost)) {
                    return false;
                } else if (ctx.skip_angular_delta3_th != -1 &&
                           (cand.angle_delta_y < 0 ? -cand.angle_delta_y : cand.angle_delta_y) == 3 &&
                           (((regular_intra_cost[cand.mode] - (best_reg_intra_cost > 1 ? best_reg_intra_cost : 1)) * 100) >
                            ctx.skip_angular_delta3_th * best_reg_intra_cost)) {
                    return false;
                }
            }
        } else {
            // Eval filter candidates
            // Always test FILTER_DC candidate
            if (cand.filter_intra_mode == 0 /* FILTER_DC_PRED */) {
                return true;
            }

            // Only test other filter modes if the corresponding non-filter mode was chosen during the first pass
            if (l16_rdo::fimodeToIntradir[cand.filter_intra_mode] != best_reg_intra_mode) {
                return false;
            }
        }
    }
    return true;
}

// filter.h:64-68 av1_make_interp_filters.
std::uint32_t av1MakeInterpFilters(std::uint32_t y_filter, std::uint32_t x_filter) {
    const std::uint16_t y16 = static_cast<std::uint16_t>(y_filter & 0xffff);
    const std::uint16_t x16 = static_cast<std::uint16_t>(x_filter & 0xffff);
    return y16 | (static_cast<std::uint32_t>(x16) << 16);
}

// filter.h:70-72 av1_broadcast_interp_filter.
std::uint32_t av1BroadcastInterpFilter(std::uint32_t filter) {
    return av1MakeInterpFilters(filter, filter);
}

// product_coding_loop.c:1448-:1464 md_stage_0_pd0.
void mdStage0Pd0(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, std::uint32_t blk_origin_index,
                 MdCand* fast_cand_array, std::uint32_t fast_cand_count) {
    std::uint32_t cand_buff_idx = 0;
    for (std::uint32_t cand_idx = 0; cand_idx < fast_cand_count; cand_idx++) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[cand_buff_idx];
        cand_bf->cand = &fast_cand_array[cand_idx];

        // Initialize tx_depth
        cand_bf->cand->tx_depth = 0;
        fastLoopCorePd0(cand_bf, ctx, input_pic, input_origin_index, blk_origin_index);
        if (*cand_bf->fast_cost < ctx->mds0_best_cost) {
            ctx->mds0_best_cost = *cand_bf->fast_cost;
            ctx->mds0_best_idx = cand_buff_idx;
            cand_buff_idx = !cand_buff_idx;
        }
    }
}

// product_coding_loop.c:1466-:1498 md_stage_0_light_pd1.
void mdStage0LightPd1(FlCtx* ctx, MdCandBf** cand_bf_ptr_array_base, MdCand* fast_cand_array,
                      std::uint32_t fast_cand_count, const PicBuf& input_pic, std::uint32_t input_origin_index,
                      std::uint32_t frame_interp_filter) {
    // Set MD Staging fast_loop_core settings
    ctx->mds_do_chroma = false;
    /* If the interpolation filter type is assigned at the picture level, use that value, OW use regular.
     * NB intra_bc always uses BILINEAR, but IBC is not allowed in LPD1. */
    const std::uint32_t default_interp_filter = (frame_interp_filter == kSwitchable)
        ? 0
        : av1BroadcastInterpFilter(frame_interp_filter);

    // 2nd fast loop: src-to-recon
    std::uint32_t cand_buff_idx = 0;

    for (std::uint32_t cand_idx = 0; cand_idx < fast_cand_count; cand_idx++) {
        MdCandBf* cand_bf = cand_bf_ptr_array_base[cand_buff_idx];
        cand_bf->cand = &fast_cand_array[cand_idx];

        cand_bf->cand->tx_depth = 0;
        cand_bf->cand->interp_filters = default_interp_filter;
        // Prediction
        fastLoopCoreLightPd1(cand_bf, ctx, input_pic, input_origin_index);

        if (*cand_bf->fast_cost < ctx->mds0_best_cost) {
            ctx->mds0_best_cost = *cand_bf->fast_cost;
            ctx->mds0_best_idx = cand_buff_idx;
            cand_buff_idx = !cand_buff_idx;
        }
    }
}

// md_process.c:29-:33 uni_psy_bias.
const std::uint8_t uniPsyBias[64] = {
    85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 95, 95, 95, 95, 95, 95,
    95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95, 95,
    95, 95, 95, 95, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
};

// product_coding_loop.c:1582-:1714 md_stage_0.
void mdStage0(FlCtx* ctx, MdCandBf** cand_bf_ptr_array_base, MdCand* fast_candidate_array,
              std::uint32_t fast_cand_count, const PicBuf& input_pic, std::uint32_t input_origin_index,
              std::uint32_t cand_bf_start_index, std::uint32_t max_buffers, std::uint8_t unipred_bias,
              std::uint8_t picture_qp, std::uint32_t frame_interp_filter) {
    const std::uint8_t apply_unipred_bias = unipred_bias;
    // Set MD Staging fast_loop_core settings
    ctx->mds_do_ifs = (ctx->ifs_level == 1 /* IFS_MDS0 */);
    /* If the interpolation filter type is known, assign it, OW will be assigned in IFS search.
     * NB intra_bc always uses BILINEAR, but the IBC filters are updated automatically during prediction, so
     * no need for a special check here. */
    const std::uint32_t default_interp_filter = (frame_interp_filter == kSwitchable)
        ? 0
        : av1BroadcastInterpFilter(frame_interp_filter);
    ctx->mds_do_chroma = false;
    // 2nd fast loop: src-to-recon
    std::uint32_t highest_cost_index = cand_bf_start_index;

    // Process CLASS_0 candidates through iterations at mds0;
    // 1st iteration : evaluate the regular mode(s).
    //
    // 2nd iteration : evaluate the angular (pAngle!=0) mode(s) and filter-intra modes
    //    - skip pAngle !=0 of a given mode, if pAngle==0 of the same mode is not the best after the 1st iteration
    //      and if the cost to the best is significant
    //    - skip filter-intra mode if regular winner does not match (e.g. test filter-paeth if Paeth is best at first pass). Always test filter-DC.
    const std::uint8_t tot_itr = (ctx->target_class != 0 ||
        (!ctx->reduce_filter_intra && !(ctx->skip_angular_delta1_th != -1 || ctx->skip_angular_delta2_th != -1 ||
                                        ctx->skip_angular_delta3_th != -1)))
        ? 1
        : 2;
    std::uint64_t best_reg_intra_cost = kMaxCuCost;              // Derived at the 1st itr
    l16_rdo::PredictionMode best_reg_intra_mode = l16_rdo::MB_MODE_COUNT;  // INTRA_INVALID
    std::uint64_t regular_intra_cost[l16_rdo::PAETH_PRED + 1];
    for (unsigned i = 0; i < l16_rdo::PAETH_PRED + 1; i++) {
        regular_intra_cost[i] = kMaxCuCost;
    }

    std::uint32_t tot_processed_cand = 0;

    for (std::uint8_t itr = 0; itr < tot_itr; itr++) {
        for (std::uint32_t cand_idx = 0; cand_idx < fast_cand_count; cand_idx++) {
            if (fast_candidate_array[cand_idx].cand_class != ctx->target_class) {
                continue;
            }

            MdCandBf* cand_bf = cand_bf_ptr_array_base[highest_cost_index];
            MdCand* cand = cand_bf->cand = &fast_candidate_array[cand_idx];
            if (ctx->prune_using_best_mode && cand->cand_class == 0 && itr == 0) {
                // If (V better than DC), then skip H
                if (cand->mode == l16_rdo::H_PRED && best_reg_intra_mode == l16_rdo::V_PRED) {
                    continue;
                }
                // If DC better than H and better than V, then skip Smooth
                if ((cand->mode == l16_rdo::SMOOTH_PRED || cand->mode == l16_rdo::SMOOTH_V_PRED ||
                     cand->mode == l16_rdo::SMOOTH_H_PRED) &&
                    best_reg_intra_mode == l16_rdo::DC_PRED) {
                    continue;
                }
            }
            cand->tx_depth = 0;
            cand->interp_filters = default_interp_filter;
            // Check whether a candidate should be considered in the current iteration
            if (tot_itr > 1) {
                if (!processCandItr(*ctx, *cand, itr, best_reg_intra_mode, best_reg_intra_cost, regular_intra_cost)) {
                    continue;
                }
            }

            // Perform prediction and calculate cost
            fastLoopCore(cand_bf, ctx, input_pic, input_origin_index);

            tot_processed_cand++;

        if (apply_unipred_bias && l16_rdo::isInterSinglerefMode(cand_bf->cand->mode) != 0) {
                *cand_bf->fast_cost = (*cand_bf->fast_cost * uniPsyBias[picture_qp]) / 100;
            }
            if (*cand_bf->fast_cost < ctx->mds0_best_cost) {
                ctx->mds0_best_cost = *cand_bf->fast_cost;
                ctx->mds0_best_class = cand->cand_class;
                if (cand->cand_class == 0) {
                    ctx->mds0_best_class0_cost = *cand_bf->fast_cost;
                }
            }
            if (*cand_bf->fast_cost < ctx->mds0_best_cost_per_class[cand_bf->cand->cand_class]) {
                ctx->mds0_best_cost_per_class[cand_bf->cand->cand_class] = *cand_bf->fast_cost;
            }
            if (cand->cand_class == 0 && itr == 0 && cand->filter_intra_mode == 5 /* FILTER_INTRA_MODES */ &&
                ((ctx->prune_using_best_mode && ctx->intra_mode_end >= l16_rdo::H_PRED) || tot_itr > 1)) {
                regular_intra_cost[cand->mode] = *cand_bf->fast_cost;

                if (*cand_bf->fast_cost < best_reg_intra_cost) {
                    best_reg_intra_cost = *cand_bf->fast_cost;
                    best_reg_intra_mode = cand->mode;
                }
            }

            // Get the candidate buffer to use for processing the next candidate.
            // The buffer will be an empty buffer or the buffer of the candidate with the
            // highest cost so far.
            if (tot_processed_cand < max_buffers) {
                highest_cost_index++;
            } else {
                const std::uint64_t* fast_cost_array = ctx->fast_cost_array;
                const std::uint32_t buffer_index_start = cand_bf_start_index;
                const std::uint32_t buffer_index_end = buffer_index_start + max_buffers;
                if (max_buffers == 2) {
                    highest_cost_index = fast_cost_array[buffer_index_start] < fast_cost_array[buffer_index_start + 1]
                        ? buffer_index_start + 1
                        : buffer_index_start;
                } else {
                    highest_cost_index = buffer_index_start;
                    std::uint64_t highest_cost = fast_cost_array[buffer_index_start];
                    for (std::uint32_t buff = buffer_index_start + 1; buff < buffer_index_end; buff++) {
                        if (fast_cost_array[buff] > highest_cost) {
                            highest_cost_index = buff;
                            highest_cost = fast_cost_array[buff];
                        }
                    }
                }
            }
        }
    }

    //if pruning happened, update MDS1 count accordingly to not process invalid candidates in subsequent MD stages
    ctx->md_stage_1_count[ctx->target_class] =
        ctx->md_stage_1_count[ctx->target_class] < tot_processed_cand ? ctx->md_stage_1_count[ctx->target_class]
                                                                      : tot_processed_cand;

    // Set the cost of the scratch candidate to max to get discarded @ the sorting phase
    *(cand_bf_ptr_array_base[highest_cost_index]->fast_cost) = kMaxCuCost;
}

// product_coding_loop.c:1771-:1840 md_full_pel_search_large_lbd. We cannot
// use sparse_search_step with mpsad for search_position_start_x/
// search_position_end_x, so for x dimension we assume sparse_search_step
// is always 1.
void mdFullPelSearchLargeLbd(const pipeline::SvtMvCostParam& mv_cost_params, FlCtx* ctx, const PicBuf& input_pic,
                             const PicBuf& ref_pic, std::uint32_t input_origin_index, std::int16_t mvx,
                             std::int16_t mvy, std::int16_t search_position_start_x,
                             std::int16_t search_position_end_x, std::int16_t search_position_start_y,
                             std::int16_t search_position_end_y, std::int16_t sparse_search_step,
                             std::int16_t* best_mvx, std::int16_t* best_mvy, std::uint32_t* best_cost) {
    std::int32_t ref_origin_index = (ctx->blk_org_x + (mvx >> 3) + search_position_start_x) +
        (ctx->blk_org_y + (mvy >> 3) + search_position_start_y) * static_cast<std::int32_t>(ref_pic.stride);

    std::int16_t remain_search_area = 8 - ((search_position_end_x - search_position_start_x) % 8);
    remain_search_area = remain_search_area == 8 ? 0 : remain_search_area;
    search_position_end_x = search_position_end_x > search_position_end_x + remain_search_area
        ? search_position_end_x
        : static_cast<std::int16_t>(search_position_end_x + remain_search_area);
    const std::int32_t search_area_width_i = search_position_end_x - search_position_start_x;
    const std::uint32_t search_area_height = search_position_end_y - search_position_start_y + 1;
    assert(!(search_area_width_i & 7));
    if (search_area_width_i & ~0x7) {
        pipeline::svtPmeSadLoopKernel(&mv_cost_params,
                                      input_pic.buf + input_origin_index,
                                      input_pic.stride,
                                      ref_pic.buf + ref_origin_index,
                                      ref_pic.stride,
                                      ctx->geom.bheight,
                                      ctx->geom.bwidth,
                                      best_cost,
                                      best_mvx,
                                      best_mvy,
                                      search_position_start_x,
                                      search_position_start_y,
                                      static_cast<std::int16_t>(search_area_width_i & ~0x7),  // multiple of 8
                                      static_cast<std::int16_t>(search_area_height),
                                      sparse_search_step,
                                      mvx,
                                      mvy);
    }

    if (search_area_width_i & 7) {
        for (std::int32_t refinement_pos_y = search_position_start_y; refinement_pos_y <= search_position_end_y;
             refinement_pos_y = refinement_pos_y + sparse_search_step) {
            std::int32_t refinement_pos_x = search_position_start_x + (search_area_width_i & ~0x7);
            for (; refinement_pos_x <= search_position_end_x; refinement_pos_x++) {
                ref_origin_index = (ctx->blk_org_x + (mvx >> 3) + refinement_pos_x) +
                    (ctx->blk_org_y + (mvy >> 3) + refinement_pos_y) * static_cast<std::int32_t>(ref_pic.stride);

                const std::uint32_t cost = motion::nxmSadKernelHelper(
                    input_pic.buf + input_origin_index, input_pic.stride, ref_pic.buf + ref_origin_index,
                    ref_pic.stride, ctx->geom.bheight, ctx->geom.bwidth);

                Mv2 best_mv;
                best_mv.x = static_cast<std::int16_t>(mvx + (refinement_pos_x * 8));
                best_mv.y = static_cast<std::int16_t>(mvy + (refinement_pos_y * 8));
                const std::uint32_t cost_with_err =
                    cost + static_cast<std::uint32_t>(pipeline::fpMvErrCost(best_mv, mv_cost_params));
                if (cost_with_err < *best_cost) {
                    *best_mvx = best_mv.x;
                    *best_mvy = best_mv.y;
                    *best_cost = cost_with_err;
                }
            }
        }
    }
}

// product_coding_loop.c:1855-:1990 md_full_pel_search.
void mdFullPelSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                     DistortionType dist_type, std::int16_t mvx, std::int16_t mvy,
                     std::int16_t search_position_start_x, std::int16_t search_position_end_x,
                     std::int16_t search_position_start_y, std::int16_t search_position_end_y,
                     std::int16_t sparse_search_step, std::uint8_t is_sprs_lev0_performed, std::int16_t* best_mvx,
                     std::int16_t* best_mvy, std::uint32_t* best_cost, std::uint8_t hbd_md, std::uint8_t base_q_idx) {
    // Mvcost params
    pipeline::SvtMvCostParam mv_cost_params;
    const std::uint32_t rdmult = dist_type != DIST_SAD
        ? (hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0])
        : (hbd_md ? ctx->fast_lambda_md[1] : ctx->fast_lambda_md[0]);
    pipeline::InitMvCostParamsCtx init_ctx;
    init_ctx.sq_size = ctx->geom.sq_size;
    init_ctx.skip_diag_refinement = ctx->md_subpel_skip_diag_refinement;
    init_ctx.nmv_vec_cost = ctx->nmv_vec_cost;
    init_ctx.nmvcoststack0 = ctx->nmvcoststack0;
    init_ctx.nmvcoststack1 = ctx->nmvcoststack1;
    pipeline::svtInitMvCostParams(init_ctx, &mv_cost_params, &ctx->ref_mv, base_q_idx, rdmult, hbd_md);
    std::uint32_t cost;
    // Search area adjustment
    if ((ctx->blk_org_x + (mvx >> 3) + search_position_start_x) < (-ref_pic.border + 1)) {
        search_position_start_x =
            static_cast<std::int16_t>((-ref_pic.border + 1) - (ctx->blk_org_x + (mvx >> 3)));
    }

    if ((ctx->blk_org_x + static_cast<std::int32_t>(ctx->geom.bwidth) + (mvx >> 3) + search_position_end_x) >
        (ref_pic.border + static_cast<std::int32_t>(ref_pic.max_width) - 1)) {
        search_position_end_x = static_cast<std::int16_t>((ref_pic.border + static_cast<std::int32_t>(ref_pic.max_width) - 1) -
            (ctx->blk_org_x + static_cast<std::int32_t>(ctx->geom.bwidth) + (mvx >> 3)));
    }

    if ((ctx->blk_org_y + (mvy >> 3) + search_position_start_y) < (-ref_pic.border + 1)) {
        search_position_start_y =
            static_cast<std::int16_t>((-ref_pic.border + 1) - (ctx->blk_org_y + (mvy >> 3)));
    }

    if ((ctx->blk_org_y + static_cast<std::int32_t>(ctx->geom.bheight) + (mvy >> 3) + search_position_end_y) >
        (ref_pic.border + static_cast<std::int32_t>(ref_pic.max_height) - 1)) {
        search_position_end_y = static_cast<std::int16_t>((ref_pic.border + static_cast<std::int32_t>(ref_pic.max_height) - 1) -
            (ctx->blk_org_y + static_cast<std::int32_t>(ctx->geom.bheight) + (mvy >> 3)));
    }
    if (dist_type == DIST_SAD && ctx->enable_psad) {
        if (!hbd_md && (search_position_end_x - search_position_start_x) >= 7) {
            mdFullPelSearchLargeLbd(mv_cost_params,
                                    ctx,
                                    input_pic,
                                    ref_pic,
                                    input_origin_index,
                                    mvx,
                                    mvy,
                                    search_position_start_x,
                                    search_position_end_x,
                                    search_position_start_y,
                                    search_position_end_y,
                                    sparse_search_step,
                                    best_mvx,
                                    best_mvy,
                                    best_cost);
            return;
        }
    }
    for (std::int32_t refinement_pos_x = search_position_start_x; refinement_pos_x <= search_position_end_x;
         refinement_pos_x = refinement_pos_x + sparse_search_step) {
        for (std::int32_t refinement_pos_y = search_position_start_y; refinement_pos_y <= search_position_end_y;
             refinement_pos_y = refinement_pos_y + sparse_search_step) {
            // If sparse search level_1, and if search level_0 previously performed
            if (sparse_search_step == 2 && is_sprs_lev0_performed) {
                // If level_0 range
                if ((refinement_pos_x + (mvx >> 3)) >= ctx->sprs_lev0_start_x &&
                    (refinement_pos_x + (mvx >> 3)) <= ctx->sprs_lev0_end_x &&
                    (refinement_pos_y + (mvy >> 3)) >= ctx->sprs_lev0_start_y &&
                    (refinement_pos_y + (mvy >> 3)) <= ctx->sprs_lev0_end_y) {
                    // If level_0 position
                    if (refinement_pos_x % 4 == 0 && refinement_pos_y % 4 == 0) {
                        continue;
                    }
                }
            }
            const std::int32_t ref_origin_index = (ctx->blk_org_x + (mvx >> 3) + refinement_pos_x) +
                (ctx->blk_org_y + (mvy >> 3) + refinement_pos_y) * static_cast<std::int32_t>(ref_pic.stride);

            if (dist_type == DIST_VAR) {
                if (!hbd_md) {
                    VarianceFn vf = mefnVf(ctx->geom.bsize);
                    const std::uint8_t* pred_y = ref_pic.buf + ref_origin_index;
                    const std::uint8_t* src_y = input_pic.buf + input_origin_index;
                    std::uint32_t sse;
                    cost = vf(pred_y, static_cast<std::int32_t>(ref_pic.stride), src_y,
                              static_cast<std::int32_t>(input_pic.stride), &sse);
                } else {
                    const std::uint16_t* pred_y =
                        reinterpret_cast<const std::uint16_t*>(ref_pic.buf) + ref_origin_index;
                    const std::uint16_t* src_y =
                        reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index;
                    std::uint32_t sse;
                    cost = mefnVfHbd10(pred_y, ref_pic.stride, src_y, input_pic.stride, ctx->geom.bwidth,
                                       ctx->geom.bheight, &sse);
                }
            } else if (dist_type == DIST_SSD) {
                const std::uint64_t dist = hbd_md
                    ? picops::fullDistortionKernel16Bits(reinterpret_cast<const std::uint16_t*>(input_pic.buf),
                                                         input_origin_index, input_pic.stride,
                                                         reinterpret_cast<const std::uint16_t*>(ref_pic.buf),
                                                         ref_origin_index, ref_pic.stride, ctx->geom.bwidth,
                                                         ctx->geom.bheight)
                    : picops::spatialFullDistortion(input_pic.buf, input_origin_index, input_pic.stride, ref_pic.buf,
                                                    ref_origin_index, ref_pic.stride, ctx->geom.bwidth,
                                                    ctx->geom.bheight);
                cost = static_cast<std::uint32_t>(dist);
            } else {
                if (hbd_md) {
                    cost = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index,
                                          input_pic.stride,
                                          reinterpret_cast<const std::uint16_t*>(ref_pic.buf) + ref_origin_index,
                                          ref_pic.stride, ctx->geom.bheight, ctx->geom.bwidth);
                } else {
                    cost = motion::nxmSadKernelHelper(input_pic.buf + input_origin_index, input_pic.stride,
                                                      ref_pic.buf + ref_origin_index, ref_pic.stride,
                                                      ctx->geom.bheight, ctx->geom.bwidth);
                }
            }
            Mv2 best_mv;
            best_mv.x = static_cast<std::int16_t>(mvx + (refinement_pos_x * 8));
            best_mv.y = static_cast<std::int16_t>(mvy + (refinement_pos_y * 8));
            cost += static_cast<std::uint32_t>(pipeline::fpMvErrCost(best_mv, mv_cost_params));
            if (cost < *best_cost) {
                *best_mvx = best_mv.x;
                *best_mvy = best_mv.y;
                *best_cost = cost;
            }
        }
    }
}

// mode_decision.h:206 MAX_MD_NSQ_SARCH_MVC_CNT... no: product_coding_loop.c
// :2019 #define MAX_MD_NSQ_SARCH_MVC_CNT 6.
constexpr std::uint32_t kMaxMdNsqSearchMvcCnt = 6;

// product_coding_loop.c:2021-:2190 md_nsq_motion_search.
void mdNsqMotionSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                       std::uint8_t rf, const MdMeSbResults* me_results, std::int16_t* me_mv_x, std::int16_t* me_mv_y,
                       const MdNsqCtrls& nsq_ctrls, std::uint8_t max_refs, std::uint8_t max_l0,
                       std::uint8_t enable_me_8x8, std::uint8_t enable_me_16x16,
                       std::uint8_t max_number_of_pus_per_sb, std::uint8_t max_cand, std::uint8_t base_q_idx) {
    const std::uint8_t list_idx = motion::amvp::getListIdx(rf);
    const std::uint8_t ref_idx = motion::amvp::getRefFrameIdx(rf);
    // Step 0: derive the MVC list for the NSQ search; 1 SQ MV (default MV for NSQ) and up to 4 sub-block MV(s) (e.g. if 16x8 then 2 8x8, if 32x8 then 4 8x8)
    std::int16_t mvc_x_array[kMaxMdNsqSearchMvcCnt];
    std::int16_t mvc_y_array[kMaxMdNsqSearchMvcCnt];
    std::int8_t mvc_count = 0;
    // The l16 is_me_data_present view over the carrier's arrays.
    l16_rdo::MeSbResults me_view;
    me_view.totalMeCandidateIndex = me_results->total_me_candidate_index;
    me_view.meCandidateArray = me_results->me_candidate_array;
    ctx->enable_psad = nsq_ctrls.enable_psad;
    // SQ MV (default MVC for NSQ)
    mvc_x_array[mvc_count] = *me_mv_x;
    mvc_y_array[mvc_count] = *me_mv_y;
    mvc_count++;
    if ((ctx->geom.bwidth != 4 && ctx->geom.bheight != 4) && ctx->geom.sq_size >= 16) {
        const std::uint8_t min_size = ctx->geom.bwidth < ctx->geom.bheight ? static_cast<std::uint8_t>(ctx->geom.bwidth)
                                                                           : static_cast<std::uint8_t>(ctx->geom.bheight);
        const std::uint32_t number_of_pus = enable_me_16x16
            ? (enable_me_8x8 ? max_number_of_pus_per_sb : MAX_SB64_PU_COUNT_NO_8X8)
            : MAX_SB64_PU_COUNT_WO_16X16;
        // Origin of the current block relative to its parent 64x64 block
        Position blk_geom_offset;
        blk_geom_offset.x = static_cast<std::uint32_t>(ctx->blk_org_x) - ctx->sb_origin_x - ctx->geom_offset_x;
        blk_geom_offset.y = static_cast<std::uint32_t>(ctx->blk_org_y) - ctx->sb_origin_y - ctx->geom_offset_y;
        // Derive the sub-block(s) MVs (additional MVC for NSQ)
        for (std::uint32_t block_index = 0; block_index < number_of_pus; block_index++) {
            if ((min_size == partitionWidth[block_index] || min_size == partitionHeight[block_index]) &&
                ((puSearchIndexMap[block_index][0] >= (unsigned)blk_geom_offset.x) &&
                 (puSearchIndexMap[block_index][0] < (unsigned)blk_geom_offset.x + ctx->geom.bwidth)) &&
                ((puSearchIndexMap[block_index][1] >= (unsigned)blk_geom_offset.y) &&
                 (puSearchIndexMap[block_index][1] < (unsigned)blk_geom_offset.y + ctx->geom.bheight)) &&
                l16_rdo::isMeDataPresent(block_index, block_index * max_cand, &me_view, list_idx, ref_idx)) {
                if (list_idx == 0) {
                    mvc_x_array[mvc_count] = static_cast<std::int16_t>(
                        me_results->me_mv_array[block_index * max_refs + ref_idx].x * 8);
                    mvc_y_array[mvc_count] = static_cast<std::int16_t>(
                        me_results->me_mv_array[block_index * max_refs + ref_idx].y * 8);
                } else {
                    mvc_x_array[mvc_count] = static_cast<std::int16_t>(
                        me_results->me_mv_array[block_index * max_refs + max_l0 + ref_idx].x * 8);
                    mvc_y_array[mvc_count] = static_cast<std::int16_t>(
                        me_results->me_mv_array[block_index * max_refs + max_l0 + ref_idx].y * 8);
                }
                std::uint8_t is_present = 0;
                for (std::int16_t mvc_index = 0; mvc_index < mvc_count; mvc_index++) {
                    if (mvc_x_array[mvc_count] == mvc_x_array[mvc_index] &&
                        mvc_y_array[mvc_count] == mvc_y_array[mvc_index]) {
                        is_present = 1;
                        break;
                    }
                }
                if (!is_present) {
                    mvc_count++;
                }
            }
        }
    }
    mvc_x_array[mvc_count] = 0;
    mvc_y_array[mvc_count] = 0;

    std::uint8_t is_present = 0;
    for (std::int16_t mvc_index = 0; mvc_index < mvc_count; mvc_index++) {
        if (mvc_x_array[mvc_count] == mvc_x_array[mvc_index] && mvc_y_array[mvc_count] == mvc_y_array[mvc_index]) {
            is_present = 1;
            break;
        }
    }
    if (!is_present) {
        mvc_count++;
    }
    // Search Center
    std::int16_t search_center_mvx = mvc_x_array[0];
    std::int16_t search_center_mvy = mvc_y_array[0];
    std::uint32_t search_center_cost = (std::uint32_t)~0;
    const std::uint8_t hbd = 0;  // EB_8_BIT_MD
    // -------
    // Use scaled references if resolution of the reference is different from that of the input
    // -------
    // (the ref PicBuf travels pre-resolved as the parameter - the scaled-ref
    // park; the reference's svt_aom_use_scaled_rec_refs_if_needed is a no-op
    // at equal resolutions).

    for (std::int16_t mvc_index = 0; mvc_index < mvc_count; mvc_index++) {
        // Round-up the search center to the closest integer
        mvc_x_array[mvc_index] = (mvc_x_array[mvc_index] + 4) & ~0x07;
        mvc_y_array[mvc_index] = (mvc_y_array[mvc_index] + 4) & ~0x07;
        mdFullPelSearch(ctx,
                        input_pic,
                        ref_pic,
                        input_origin_index,
                        nsq_ctrls.dist_type,
                        mvc_x_array[mvc_index],
                        mvc_y_array[mvc_index],
                        0,
                        0,
                        0,
                        0,
                        1,
                        0,
                        &search_center_mvx,
                        &search_center_mvy,
                        &search_center_cost,
                        hbd,
                        base_q_idx);
    }

    *me_mv_x = search_center_mvx;
    *me_mv_y = search_center_mvy;
    std::int16_t best_search_mvx = (std::int16_t)~0;
    std::int16_t best_search_mvy = (std::int16_t)~0;
    std::uint32_t best_search_cost = (std::uint32_t)~0;
    mdFullPelSearch(ctx,
                    input_pic,
                    ref_pic,
                    input_origin_index,
                    nsq_ctrls.dist_type,
                    search_center_mvx,
                    search_center_mvy,
                    -(nsq_ctrls.full_pel_search_width >> 1),
                    +(nsq_ctrls.full_pel_search_width >> 1),
                    -(nsq_ctrls.full_pel_search_height >> 1),
                    +(nsq_ctrls.full_pel_search_height >> 1),
                    4,
                    0,
                    &best_search_mvx,
                    &best_search_mvy,
                    &best_search_cost,
                    hbd,
                    base_q_idx);
    mdFullPelSearch(ctx,
                    input_pic,
                    ref_pic,
                    input_origin_index,
                    nsq_ctrls.dist_type,
                    best_search_mvx,
                    best_search_mvy,
                    -2,
                    +2,
                    -2,
                    +2,
                    2,
                    0,
                    &best_search_mvx,
                    &best_search_mvy,
                    &best_search_cost,
                    hbd,
                    base_q_idx);

    mdFullPelSearch(ctx,
                    input_pic,
                    ref_pic,
                    input_origin_index,
                    nsq_ctrls.dist_type,
                    best_search_mvx,
                    best_search_mvy,
                    -1,
                    +1,
                    -1,
                    +1,
                    1,
                    0,
                    &best_search_mvx,
                    &best_search_mvy,
                    &best_search_cost,
                    hbd,
                    base_q_idx);
    if (best_search_cost < search_center_cost) {
        *me_mv_x = best_search_mvx;
        *me_mv_y = best_search_mvy;
    }
}

// product_coding_loop.c:2270-:2457 md_sq_motion_search.
void mdSqMotionSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                      std::uint8_t rf, std::int16_t* me_mv_x, std::int16_t* me_mv_y, const MdSqCtrls& sq_ctrls,
                      std::int64_t picture_number, std::int64_t ref_pic_poc, std::uint8_t ref_is_intra,
                      std::uint32_t mfmv0_as_int, std::int16_t mfmv0_x, std::int16_t mfmv0_y,
                      std::uint8_t base_q_idx) {
    const std::uint8_t hbd_md = 0;  // EB_8_BIT_MD
    const std::uint8_t list_idx = motion::amvp::getListIdx(rf);
    const std::uint8_t ref_idx = motion::amvp::getRefFrameIdx(rf);
    // -------
    // Use scaled references if resolution of the reference is different from that of the input
    // -------
    // (the ref PicBuf travels pre-resolved - the scaled-ref park).

    std::uint16_t dist;
    {
        const std::int16_t diff16 = static_cast<std::int16_t>(picture_number - ref_pic_poc);
        dist = static_cast<std::uint16_t>(diff16 < 0 ? -diff16 : diff16);
    }
    std::uint8_t search_area_multiplier = 0;
    ctx->enable_psad = sq_ctrls.enable_psad;
    // Get pa_me distortion and MVs
    std::int16_t pa_me_mvx = (std::int16_t)~0;
    std::int16_t pa_me_mvy = (std::int16_t)~0;
    std::uint32_t pa_me_cost = (std::uint32_t)~0;
    mdFullPelSearch(ctx,
                    input_pic,
                    ref_pic,
                    input_origin_index,
                    sq_ctrls.dist_type,
                    *me_mv_x,
                    *me_mv_y,
                    0,
                    0,
                    0,
                    0,
                    1,
                    0,
                    &pa_me_mvx,
                    &pa_me_mvy,
                    &pa_me_cost,
                    hbd_md,
                    base_q_idx);
    // Identify potential high active block(s) and ME failure using 2 checks : (1) high ME_MV distortion, (2) active co - located block for non - intra ref(Temporal - MV(s)) or active surrounding block(s) for intra ref(Spatial - MV(s))
    if (ctx->geom.sq_size <= 64) {
        const std::uint32_t fast_lambda = ctx->hbd_md ? ctx->fast_lambda_md[1] : ctx->fast_lambda_md[0];

        // Check if pa_me distortion is above the per-pixel threshold.  Rate is set to 16.
        if (static_cast<std::uint64_t>(rdCost(fast_lambda, 16, pa_me_cost)) >
            static_cast<std::uint64_t>(rdCost(fast_lambda, 16,
                                              static_cast<std::uint64_t>(sq_ctrls.pame_distortion_th) *
                                                  ctx->geom.bwidth * ctx->geom.bheight))) {
            search_area_multiplier = !ref_is_intra
                ? checkTemporalMvSize(mfmv0_as_int, mfmv0_x, mfmv0_y)
                : checkSpatialMvSize(ctx->mvpArr[list_idx][ref_idx], ctx->mvpCnt[list_idx][ref_idx], me_mv_x, me_mv_y);
        }
    }

    // If high motion was detected, perform an expanded ME search
    if (search_area_multiplier) {
        std::int16_t best_search_mvx = (std::int16_t)~0;
        std::int16_t best_search_mvy = (std::int16_t)~0;
        std::uint32_t best_search_cost = (std::uint32_t)~0;

        dist = motion::getScaledPictureDistance(dist);

        // Sparse-search Level_0
        if (sq_ctrls.sprs_lev0_enabled) {
            const std::uint16_t sprs_lev0_w =
                static_cast<std::uint16_t>(sq_ctrls.sprs_lev0_multiplier *
                                           (sq_ctrls.sprs_lev0_w * search_area_multiplier * dist <
                                                    sq_ctrls.max_sprs_lev0_w
                                                ? sq_ctrls.sprs_lev0_w * search_area_multiplier * dist
                                                : sq_ctrls.max_sprs_lev0_w)) /
                100;
            const std::uint16_t sprs_lev0_h =
                static_cast<std::uint16_t>(sq_ctrls.sprs_lev0_multiplier *
                                           (sq_ctrls.sprs_lev0_h * search_area_multiplier * dist <
                                                    sq_ctrls.max_sprs_lev0_h
                                                ? sq_ctrls.sprs_lev0_h * search_area_multiplier * dist
                                                : sq_ctrls.max_sprs_lev0_h)) /
                100;
            const std::uint8_t sprs_lev0_step = sq_ctrls.sprs_lev0_step;

            // Derive start/end position of sparse search (must be a multiple of the step size)
            const std::int16_t search_position_start_x =
                -static_cast<std::int16_t>(((sprs_lev0_w >> 1) / sprs_lev0_step) * sprs_lev0_step);
            const std::int16_t search_position_end_x =
                +static_cast<std::int16_t>(((sprs_lev0_w >> 1) / sprs_lev0_step) * sprs_lev0_step);
            const std::int16_t search_position_start_y =
                -static_cast<std::int16_t>(((sprs_lev0_h >> 1) / sprs_lev0_step) * sprs_lev0_step);
            const std::int16_t search_position_end_y =
                +static_cast<std::int16_t>(((sprs_lev0_h >> 1) / sprs_lev0_step) * sprs_lev0_step);

            ctx->sprs_lev0_start_x = static_cast<std::int16_t>((*me_mv_x >> 3) + search_position_start_x);
            ctx->sprs_lev0_end_x = static_cast<std::int16_t>((*me_mv_x >> 3) + search_position_end_x);
            ctx->sprs_lev0_start_y = static_cast<std::int16_t>((*me_mv_y >> 3) + search_position_start_y);
            ctx->sprs_lev0_end_y = static_cast<std::int16_t>((*me_mv_y >> 3) + search_position_end_y);
            mdFullPelSearch(ctx,
                            input_pic,
                            ref_pic,
                            input_origin_index,
                            sq_ctrls.dist_type,
                            *me_mv_x,
                            *me_mv_y,
                            search_position_start_x,
                            search_position_end_x,
                            search_position_start_y,
                            search_position_end_y,
                            sprs_lev0_step,
                            0,
                            &best_search_mvx,
                            &best_search_mvy,
                            &best_search_cost,
                            hbd_md,
                            base_q_idx);
            *me_mv_x = best_search_mvx;
            *me_mv_y = best_search_mvy;
        }

        // Sparse-search Level_1
        if (sq_ctrls.sprs_lev1_enabled) {
            const std::uint16_t sprs_lev1_w =
                static_cast<std::uint16_t>(sq_ctrls.sprs_lev1_multiplier *
                                           (sq_ctrls.sprs_lev1_w * search_area_multiplier * dist <
                                                    sq_ctrls.max_sprs_lev1_w
                                                ? sq_ctrls.sprs_lev1_w * search_area_multiplier * dist
                                                : sq_ctrls.max_sprs_lev1_w)) /
                100;
            const std::uint16_t sprs_lev1_h =
                static_cast<std::uint16_t>(sq_ctrls.sprs_lev1_multiplier *
                                           (sq_ctrls.sprs_lev1_h * search_area_multiplier * dist <
                                                    sq_ctrls.max_sprs_lev1_h
                                                ? sq_ctrls.sprs_lev1_h * search_area_multiplier * dist
                                                : sq_ctrls.max_sprs_lev1_h)) /
                100;
            const std::uint8_t sprs_lev1_step = sq_ctrls.sprs_lev1_step;

            // Derive start/end position of sparse search (must be a multiple of the step size)
            std::int16_t search_position_start_x =
                -static_cast<std::int16_t>(((sprs_lev1_w >> 1) / sprs_lev1_step) * sprs_lev1_step);
            std::int16_t search_position_end_x =
                +static_cast<std::int16_t>(((sprs_lev1_w >> 1) / sprs_lev1_step) * sprs_lev1_step);
            std::int16_t search_position_start_y =
                -static_cast<std::int16_t>(((sprs_lev1_h >> 1) / sprs_lev1_step) * sprs_lev1_step);
            std::int16_t search_position_end_y =
                +static_cast<std::int16_t>(((sprs_lev1_h >> 1) / sprs_lev1_step) * sprs_lev1_step);

            search_position_start_x = (search_position_start_x % 4 == 0) ? search_position_start_x - 2
                                                                         : search_position_start_x;
            search_position_end_x = (search_position_end_x % 4 == 0) ? search_position_end_x + 2
                                                                     : search_position_end_x;
            search_position_start_y = (search_position_start_y % 4 == 0) ? search_position_start_y - 2
                                                                         : search_position_start_y;
            search_position_end_y = (search_position_end_y % 4 == 0) ? search_position_end_y + 2
                                                                     : search_position_end_y;
            mdFullPelSearch(ctx,
                            input_pic,
                            ref_pic,
                            input_origin_index,
                            sq_ctrls.dist_type,
                            *me_mv_x,
                            *me_mv_y,
                            search_position_start_x,
                            search_position_end_x,
                            search_position_start_y,
                            search_position_end_y,
                            sprs_lev1_step,
                            (sq_ctrls.sprs_lev0_enabled && sq_ctrls.sprs_lev0_step == 4) ? 1 : 0,
                            &best_search_mvx,
                            &best_search_mvy,
                            &best_search_cost,
                            hbd_md,
                            base_q_idx);
            *me_mv_x = best_search_mvx;
            *me_mv_y = best_search_mvy;
        }

        // Sparse-search Level_2
        if (sq_ctrls.sprs_lev2_enabled) {
            mdFullPelSearch(ctx,
                            input_pic,
                            ref_pic,
                            input_origin_index,
                            sq_ctrls.dist_type,
                            *me_mv_x,
                            *me_mv_y,
                            -static_cast<std::int16_t>(((sq_ctrls.sprs_lev2_w >> 1) / sq_ctrls.sprs_lev2_step) *
                                                       sq_ctrls.sprs_lev2_step),
                            +static_cast<std::int16_t>(((sq_ctrls.sprs_lev2_w >> 1) / sq_ctrls.sprs_lev2_step) *
                                                       sq_ctrls.sprs_lev2_step),
                            -static_cast<std::int16_t>(((sq_ctrls.sprs_lev2_h >> 1) / sq_ctrls.sprs_lev2_step) *
                                                       sq_ctrls.sprs_lev2_step),
                            +static_cast<std::int16_t>(((sq_ctrls.sprs_lev2_h >> 1) / sq_ctrls.sprs_lev2_step) *
                                                       sq_ctrls.sprs_lev2_step),
                            sq_ctrls.sprs_lev2_step,
                            0,
                            &best_search_mvx,
                            &best_search_mvy,
                            &best_search_cost,
                            hbd_md,
                            base_q_idx);
            *me_mv_x = best_search_mvx;
            *me_mv_y = best_search_mvy;
        }
    }
}

// pic_analysis_process.c:936-:942 svt_aom_eb_av1_var_offs (MAX_SB_SIZE
// entries of 128).
static const std::uint8_t kVarOffs[128] = {
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128};

// The svf slot (av1me.h:61-62): the subpel variance at the block dims - the
// landed analysis::subpel SUBPIX_VAR instances.
using SubpelVarFn = std::uint32_t (*)(const std::uint8_t* a, int aStride, int xoffset, int yoffset,
                                      const std::uint8_t* b, int bStride, std::uint32_t* sse);
static const SubpelVarFn kMefnSvfTable[entropy::BLOCK_SIZES_ALL] = {
    analysis::subpel::subPixelVariance4x4,    // BLOCK_4X4
    analysis::subpel::subPixelVariance4x8,    // BLOCK_4X8
    analysis::subpel::subPixelVariance8x4,    // BLOCK_8X4
    analysis::subpel::subPixelVariance8x8,    // BLOCK_8X8
    analysis::subpel::subPixelVariance8x16,   // BLOCK_8X16
    analysis::subpel::subPixelVariance16x8,   // BLOCK_16X8
    analysis::subpel::subPixelVariance16x16,  // BLOCK_16X16
    analysis::subpel::subPixelVariance16x32,  // BLOCK_16X32
    analysis::subpel::subPixelVariance32x16,  // BLOCK_32X16
    analysis::subpel::subPixelVariance32x32,  // BLOCK_32X32
    analysis::subpel::subPixelVariance32x64,  // BLOCK_32X64
    analysis::subpel::subPixelVariance64x32,  // BLOCK_64X32
    analysis::subpel::subPixelVariance64x64,  // BLOCK_64X64
    analysis::subpel::subPixelVariance64x128, // BLOCK_64X128
    analysis::subpel::subPixelVariance128x64, // BLOCK_128X64
    analysis::subpel::subPixelVariance128x128,// BLOCK_128X128
    analysis::subpel::subPixelVariance4x16,   // BLOCK_4X16
    analysis::subpel::subPixelVariance16x4,   // BLOCK_16X4
    analysis::subpel::subPixelVariance8x32,   // BLOCK_8X32
    analysis::subpel::subPixelVariance32x8,   // BLOCK_32X8
    analysis::subpel::subPixelVariance16x64,  // BLOCK_16X64
    analysis::subpel::subPixelVariance64x16,  // BLOCK_64X16
};

// product_coding_loop.c:2582-:2681 md_subpel_search_fixed_stage.
std::uint32_t mdSubpelSearchFixedStage(FlCtx* ctx, const PicBuf& ref_pic, const std::uint8_t* src,
                                       const int src_stride, Mv2* me_mv, const MdSubPelCtrls& sub_ctrls) {
    const std::uint8_t* ref_buf = ref_pic.buf;
    const int blk_org_x = ctx->blk_org_x;
    const int blk_org_y = ctx->blk_org_y;
    const int blk_w = static_cast<int>(ctx->geom.bwidth);
    const int blk_h = static_cast<int>(ctx->geom.bheight);
    const int ref_stride = static_cast<int>(ref_pic.stride);
    const entropy::BlockSize bsize = ctx->geom.bsize;
    VarianceFn vf = mefnVf(bsize);
    SubpelVarFn svf = kMefnSvfTable[bsize];
    const int mv_x_fp = me_mv->x;
    const int mv_y_fp = me_mv->y;
    const std::uint32_t bias_fp = static_cast<std::uint32_t>(sub_ctrls.bias_fp);

    static const std::int8_t hpel_dx[4] = {4, -4, 0, 0};
    static const std::int8_t hpel_dy[4] = {0, 0, 4, -4};
    std::uint32_t best_var = 0xFFFFFFFFu;
    int best_dx = 0, best_dy = 0;

    const std::uint32_t th_normalizer = static_cast<std::uint32_t>(blk_w * blk_h) * sub_ctrls.abs_th_mult;
    // integer-pel baseline
    {
        const int fp_x = blk_org_x + (mv_x_fp >> 3);
        const int fp_y = blk_org_y + (mv_y_fp >> 3);
        std::uint32_t sse;
        best_var = vf(ref_buf + fp_x + fp_y * ref_stride, ref_stride, src, src_stride, &sse);

        if (best_var < th_normalizer) {
            return best_var;
        }

        // Exit subpel search if the variance of the full-pel predicted samples is low (i.e. where likely interpolation will not modify the integer samples)
        if (sub_ctrls.pred_variance_th) {
            const unsigned int var =
                vf(ref_buf + fp_x + fp_y * ref_stride, ref_stride, kVarOffs, 0, &sse);
            const int block_var = static_cast<int>(roundPowerOfTwo64(var, entropy::ebNumPelsLog2Lookup[bsize]));

            if (block_var < sub_ctrls.pred_variance_th) {
                return best_var;
            }
        }
    }
    // half-pel neighbors
    for (int i = 0; i < 4; ++i) {
        const int subx = (mv_x_fp + hpel_dx[i]) & 7;
        const int suby = (mv_y_fp + hpel_dy[i]) & 7;
        const int fp_x = blk_org_x + ((mv_x_fp + hpel_dx[i]) >> 3);
        const int fp_y = blk_org_y + ((mv_y_fp + hpel_dy[i]) >> 3);
        std::uint32_t sse;
        const std::uint32_t var = svf(ref_buf + fp_x + fp_y * ref_stride, ref_stride, subx, suby, src, src_stride,
                                      &sse);
        const std::uint32_t biased_var = (bias_fp && best_dx == 0 && best_dy == 0)
            ? static_cast<std::uint32_t>((static_cast<std::uint64_t>(var) * bias_fp) / 100)
            : var;
        if (biased_var < best_var) {
            best_var = var;
            best_dx = hpel_dx[i];
            best_dy = hpel_dy[i];
            if (best_var < th_normalizer) {
                me_mv->x = static_cast<std::int16_t>(mv_x_fp + best_dx);
                me_mv->y = static_cast<std::int16_t>(mv_y_fp + best_dy);
                return best_var;
            }
        }
    }

    // quarter-pel neighbors
    if (sub_ctrls.max_precision <= kQuarterPel) {
        static const std::int8_t qpel_dx[4] = {2, -2, 0, 0};
        static const std::int8_t qpel_dy[4] = {0, 0, 2, -2};

        for (int i = 0; i < 4; ++i) {
            const int tot_dx = best_dx + qpel_dx[i];
            const int tot_dy = best_dy + qpel_dy[i];
            const int subx = (mv_x_fp + tot_dx) & 7;
            const int suby = (mv_y_fp + tot_dy) & 7;
            const int fp_x = blk_org_x + ((mv_x_fp + tot_dx) >> 3);
            const int fp_y = blk_org_y + ((mv_y_fp + tot_dy) >> 3);
            std::uint32_t sse;
            const std::uint32_t var = svf(ref_buf + fp_x + fp_y * ref_stride, ref_stride, subx, suby, src,
                                          src_stride, &sse);
            const std::uint32_t biased_var = (bias_fp && best_dx == 0 && best_dy == 0)
                ? static_cast<std::uint32_t>((static_cast<std::uint64_t>(var) * bias_fp) / 100)
                : var;
            if (biased_var < best_var) {
                best_var = var;
                best_dx = tot_dx;
                best_dy = tot_dy;
                if (best_var < th_normalizer) {
                    me_mv->x = static_cast<std::int16_t>(mv_x_fp + best_dx);
                    me_mv->y = static_cast<std::int16_t>(mv_y_fp + best_dy);
                    return best_var;
                }
            }
        }
    }
    me_mv->x = static_cast<std::int16_t>(mv_x_fp + best_dx);
    me_mv->y = static_cast<std::int16_t>(mv_y_fp + best_dy);
    return best_var;
}

// product_coding_loop.c:2462-:2578 md_subpel_search.
int mdSubpelSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, SubpelStage search_stage,
                   const MdSubPelCtrls& md_subpel_ctrls, std::uint8_t rf, Mv2* me_mv, std::uint8_t allow_hp,
                   int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols, std::uint8_t base_q_idx,
                   MdSubpelSearchFn subpel_search_fn) {
    const std::int16_t me_mv_x = me_mv->x;
    const std::int16_t me_mv_y = me_mv->y;
    const std::uint8_t list_idx = motion::amvp::getListIdx(rf);
    const std::uint8_t ref_idx = motion::amvp::getRefFrameIdx(rf);

    // High level params
    MdSubpelParams ms_params_struct;
    std::memset(&ms_params_struct, 0, sizeof(ms_params_struct));
    MdSubpelParams* ms_params = &ms_params_struct;
    ms_params->search_stage = search_stage;
    ms_params->list_idx = list_idx;
    ms_params->ref_idx = ref_idx;
    ms_params->allow_hp = allow_hp;
    ms_params->forced_stop = md_subpel_ctrls.max_precision;
    // Maximum number of steps in logarithmic subpel search before giving up.
    ms_params->iters_per_step = md_subpel_ctrls.subpel_iters_per_step;
    // Derive mv_limits (TODO Hsan_Subpel should be derived under ctx @ eack block)
    // Set up limit values for MV components.
    // Mv beyond the range do not produce new/different prediction block.
    motion::MvLimits mv_limits;
    const int mi_width = l16_rdo::miSizeWide[static_cast<int>(ctx->geom.bsize)];
    const int mi_height = l16_rdo::miSizeHigh[static_cast<int>(ctx->geom.bsize)];
    mv_limits.row_min = -(((mi_row + mi_height) * 4 /* MI_SIZE */) + 4 /* AOM_INTERP_EXTEND */);
    mv_limits.col_min = -(((mi_col + mi_width) * 4 /* MI_SIZE */) + 4 /* AOM_INTERP_EXTEND */);
    mv_limits.row_max = (cm_mi_rows - mi_row) * 4 /* MI_SIZE */ + 4 /* AOM_INTERP_EXTEND */;
    mv_limits.col_max = (cm_mi_cols - mi_col) * 4 /* MI_SIZE */ + 4 /* AOM_INTERP_EXTEND */;
    motion::setMvSearchRange(&mv_limits, &ctx->ref_mv);
    motion::setSubpelMvSearchRange(&mv_limits, &ms_params->col_min, &ms_params->col_max, &ms_params->row_min,
                                   &ms_params->row_max, &ctx->ref_mv);
    // Mvcost params
    pipeline::InitMvCostParamsCtx init_ctx;
    init_ctx.sq_size = ctx->geom.sq_size;
    init_ctx.skip_diag_refinement = ctx->md_subpel_skip_diag_refinement;
    init_ctx.nmv_vec_cost = ctx->nmv_vec_cost;
    init_ctx.nmvcoststack0 = ctx->nmvcoststack0;
    init_ctx.nmvcoststack1 = ctx->nmvcoststack1;
    pipeline::svtInitMvCostParams(init_ctx, &ms_params->mv_cost_params, &ctx->ref_mv, base_q_idx,
                                  ctx->full_lambda_md[0], 0);  // 10BIT not supported
    // Subpel variance params
    ms_params->subpel_search_type = md_subpel_ctrls.subpel_search_type;
    ms_params->var_w = static_cast<int>(entropy::blockSizeWide[static_cast<int>(ctx->geom.bsize)]);
    ms_params->var_h = static_cast<int>(entropy::blockSizeHigh[static_cast<int>(ctx->geom.bsize)]);

    // Ref buffer
    const std::int32_t ref_origin_index = ctx->blk_org_x + (ctx->blk_org_y) * static_cast<std::int32_t>(ref_pic.stride);
    ms_params->ref_buf.buf = ref_pic.buf + ref_origin_index;
    ms_params->ref_buf.width = static_cast<int>(ref_pic.width);
    ms_params->ref_buf.height = static_cast<int>(ref_pic.height);
    ms_params->ref_buf.stride = static_cast<int>(ref_pic.stride);
    // Src buffer
    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);
    ms_params->src_buf.buf = input_pic.buf + input_origin_index;
    ms_params->src_buf.width = static_cast<int>(input_pic.width);
    ms_params->src_buf.height = static_cast<int>(input_pic.height);
    ms_params->src_buf.stride = static_cast<int>(input_pic.stride);
    Mv2 best_mv;
    // TODO: should use get_fullmv_from_mv instead of shifting
    best_mv.x = static_cast<std::int16_t>(me_mv_x >> 3);
    best_mv.y = static_cast<std::int16_t>(me_mv_y >> 3);
    Mv2 subpel_start_mv;
    subpel_start_mv.x = static_cast<std::int16_t>(best_mv.x * 8);  // GET_MV_SUBPEL
    subpel_start_mv.y = static_cast<std::int16_t>(best_mv.y * 8);

    // Assign which subpel search method to use: RTC (M9+) never selects
    // SUBPEL_TREE, so only the pruned search is reachable (the reference's
    // own CONFIG=0 comment) - the tree itself is the A3M park, threaded as
    // subpel_search_fn (the reference's int* not_used out drops with it).
    ms_params->pred_variance_th = md_subpel_ctrls.pred_variance_th;
    ms_params->abs_th_mult = md_subpel_ctrls.abs_th_mult;
    ms_params->round_dev_th = md_subpel_ctrls.round_dev_th;
    ms_params->skip_diag_refinement = md_subpel_ctrls.skip_diag_refinement;
    ms_params->bias_fp = md_subpel_ctrls.bias_fp;
    ms_params->bsize = static_cast<int>(ctx->geom.bsize);
    const int besterr = subpel_search_fn(*ctx, *ms_params, subpel_start_mv, &best_mv);
    me_mv->x = best_mv.x;
    me_mv->y = best_mv.y;

    return besterr;
}

// The l16 is_me_data_present view over the MdMeSbResults carrier.
static l16_rdo::MeSbResults meView(const MdMeSbResults* me_results) {
    l16_rdo::MeSbResults v;
    v.totalMeCandidateIndex = me_results->total_me_candidate_index;
    v.meCandidateArray = me_results->me_candidate_array;
    return v;
}

// product_coding_loop.c:2685-:2760 read_refine_me_mvs_light_pd1.
void readRefineMeMvsLightPd1(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results,
                             std::uint32_t me_block_offset, std::uint32_t me_cand_offset, std::uint8_t max_l0,
                             std::uint8_t max_refs, std::uint8_t base_q_idx, ChooseBestMvPredFn choose_best_mv_pred,
                             SubpelTreeFn subpel_tree, const MdSubPelCtrls& sub_ctrls, int mi_row, int mi_col,
                             int cm_mi_rows, int cm_mi_cols) {
    // init best ME cost to MAX
    ctx->md_me_dist = (std::uint32_t)~0;

    const bool subpel_enabled = sub_ctrls.enabled != 0;

    const bool no_mv_stack = ctx->shut_fast_rate != 0;

    const l16_rdo::MeSbResults me_view = meView(me_results);
    for (int ref_it = 0; ref_it < ctx->totRefFrameTypes; ++ref_it) {
        const std::int32_t ref_pair = ctx->refFrameTypeArr[ref_it];
        int rf[2];
        motion::amvp::av1SetRefFrame(rf, static_cast<std::int8_t>(ref_pair));

        if (rf[1] == motion::amvp::kNoneFrame) {
            const std::uint8_t list = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
            const std::uint8_t ref = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));

            if (l16_rdo::isMeDataPresent(me_block_offset, me_cand_offset, &me_view, list, ref) != 0) {
                const PicBuf& ref_pic = *ctx->refPicArr[list][ref];

                const Mv2* me_mv_array_base =
                    me_results->me_mv_array + (me_block_offset * max_refs + ref);
                const Mv2 mv_cand = me_mv_array_base[list ? max_l0 : 0];
                Mv2 me_mv;
                me_mv.x = static_cast<std::int16_t>(mv_cand.x * 8);
                me_mv.y = static_cast<std::int16_t>(mv_cand.y * 8);
                // can only skip if using dc only b/c otherwise need cost at candidate generation
                const bool skip_subpel = (ctx->isIntraBordered != 0 && ctx->useNeighboringModeEnabled != 0) ||
                    (ctx->geom.sq_size <= ctx->mdSubpelMinBlkSz);

                if (subpel_enabled && !skip_subpel) {
                    if (no_mv_stack) {
                        ctx->ref_mv.as_int = 0;
                    } else {
                        Mv2 best_pred_mv[2] = {};
                        std::uint8_t drl_index = 0;
                        (void)drl_index;
                        choose_best_mv_pred(*ctx, ref_pair, me_mv, best_pred_mv);
                        ctx->ref_mv.as_int = best_pred_mv[0].as_int;
                    }
                    if (ctx->mdSubpelSearchMethod == kSubpelFixedStageSearch) {
                        const std::uint8_t* src = input_pic.buf + ctx->blk_org_x +
                            (ctx->blk_org_y) * static_cast<std::int32_t>(input_pic.stride);
                        ctx->postSubpelMeMvCost[list][ref] =
                            static_cast<std::int32_t>(mdSubpelSearchFixedStage(ctx, ref_pic, src,
                                                                               static_cast<int>(input_pic.stride),
                                                                               &me_mv, sub_ctrls));
                    } else {
                        ctx->postSubpelMeMvCost[list][ref] =
                            mdSubpelSearch(ctx, input_pic, ref_pic, kSpelMe, sub_ctrls,
                                           static_cast<std::uint8_t>(rf[0]), &me_mv, 0 /* allow_hp: frm_hdr wall */,
                                           mi_row, mi_col, cm_mi_rows, cm_mi_cols, base_q_idx, subpel_tree);
                    }

                    if (static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list][ref]) < ctx->md_me_dist) {
                        ctx->md_me_dist = static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list][ref]);
                    }
                }
                ctx->sbMeMv[list][ref].as_int = me_mv.as_int;
                clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                                    static_cast<std::int32_t>(ctx->geom.bheight),
                                    static_cast<std::int32_t>(ref_pic.max_width),
                                    static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border,
                                    &ctx->sbMeMv[list][ref].x, &ctx->sbMeMv[list][ref].y);
            }
        }
    }
}

// product_coding_loop.c:2764-:2887 read_refine_me_mvs.
void readRefineMeMvs(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results, std::uint8_t max_l0,
                     std::uint8_t max_refs, std::uint8_t max_cand, std::uint8_t base_q_idx,
                     ChooseBestMvPredFn choose_best_mv_pred, SubpelTreeFn subpel_tree,
                     const MdSubPelCtrls& sub_ctrls, const MdNsqCtrls& nsq_ctrls, const MdSqCtrls& sq_ctrls,
                     int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols, bool blk_avail_sqi,
                     bool parent_tested_n0) {
    const std::uint8_t hbd_md = 0;  // EB_8_BIT_MD

    // Update input origin
    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);

    const bool b_w_ne_h = ctx->geom.bwidth != ctx->geom.bheight;
    const bool md_nsq_me_enabled = nsq_ctrls.enabled != 0;
    const bool md_sq_me_enabled = sq_ctrls.enabled != 0;
    const bool do_subpel = sub_ctrls.enabled != 0;

    ctx->md_me_dist = (std::uint32_t)~0;
    const l16_rdo::MeSbResults me_view = meView(me_results);
    for (std::uint32_t ref_it = 0; ref_it < ctx->totRefFrameTypes; ++ref_it) {
        const std::int32_t ref_pair = ctx->refFrameTypeArr[ref_it];
        int rf[2];
        motion::amvp::av1SetRefFrame(rf, static_cast<std::int8_t>(ref_pair));

        if (rf[1] == motion::amvp::kNoneFrame) {
            const std::uint8_t list = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
            const std::uint8_t ref = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));
            const PicBuf& ref_pic = *ctx->refPicArr[list][ref];

            // Get the ME MV
            if (l16_rdo::isMeDataPresent(ctx->meBlockOffset, ctx->meCandOffset, &me_view, list, ref) != 0) {
                Mv2 me_mv;
                if (blk_avail_sqi &&
                    // If NSQ then use the MV of SQ as default MV center
                    b_w_ne_h &&
                    // Not applicable for BLOCK_128X64 and BLOCK_64X128 as the 2nd part of each and BLOCK_128X128 do not share the same me_results
                    ctx->geom.bsize != entropy::BLOCK_64X128 && ctx->geom.bsize != entropy::BLOCK_128X64) {
                    me_mv.x = static_cast<std::int16_t>((ctx->sqSbMeMv[list][ref].x + 4) & ~0x07);
                    me_mv.y = static_cast<std::int16_t>((ctx->sqSbMeMv[list][ref].y + 4) & ~0x07);
                } else if (ctx->geom.bsize == entropy::BLOCK_4X4 && parent_tested_n0) {
                    me_mv.x = static_cast<std::int16_t>((ctx->sqSbMeMv[list][ref].x + 4) & ~0x07);
                    me_mv.y = static_cast<std::int16_t>((ctx->sqSbMeMv[list][ref].y + 4) & ~0x07);
                } else {
                    const Mv2* me_mv_array_base =
                        me_results->me_mv_array + (ctx->meBlockOffset * max_refs + ref);
                    const Mv2 mv_cand = me_mv_array_base[list ? max_l0 : 0];
                    me_mv.x = static_cast<std::int16_t>(mv_cand.x * 8);
                    me_mv.y = static_cast<std::int16_t>(mv_cand.y * 8);
                }
                clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                                    static_cast<std::int32_t>(ctx->geom.bheight),
                                    static_cast<std::int32_t>(ref_pic.max_width),
                                    static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border, &me_mv.x,
                                    &me_mv.y);
                // Set ref MV
                Mv2 best_pred_mv[2] = {};
                std::uint8_t drl_index = 0;
                (void)drl_index;
                choose_best_mv_pred(*ctx, ref_pair, me_mv, best_pred_mv);
                ctx->ref_mv.as_int = best_pred_mv[0].as_int;
                if (b_w_ne_h) {
                    if (md_nsq_me_enabled) {
                        mdNsqMotionSearch(ctx, input_pic, ref_pic, input_origin_index,
                                          static_cast<std::uint8_t>(rf[0]), me_results, &me_mv.x, &me_mv.y, nsq_ctrls,
                                          max_refs, max_l0, ctx->enableMe8x8, ctx->enableMe16x16, kSquarePuCount,
                                          max_cand, base_q_idx);
                    }
                } else if (md_sq_me_enabled) {
                    // The TPL mfmv0 triple and the pcs walls thread as
                    // carrier fields (the check_temporal_mv_size input).
                    mdSqMotionSearch(ctx, input_pic, ref_pic, input_origin_index,
                                     static_cast<std::uint8_t>(rf[0]), &me_mv.x, &me_mv.y, sq_ctrls,
                                     ctx->sqPictureNumber, ctx->sqRefPicPoc, ctx->sqRefIsIntra, ctx->sqMfmv0AsInt,
                                     ctx->sqMfmv0X, ctx->sqMfmv0Y, base_q_idx);
                }
                ctx->postSubpelMeMvCost[list][ref] = (std::int32_t)~0;
                ctx->fpMeMv[list][ref].as_int = me_mv.as_int;

                if (do_subpel) {
                    if (ctx->mdSubpelSearchMethod == kSubpelFixedStageSearch) {
                        const std::uint8_t* src = input_pic.buf + ctx->blk_org_x +
                            (ctx->blk_org_y) * static_cast<std::int32_t>(input_pic.stride);
                        ctx->postSubpelMeMvCost[list][ref] =
                            static_cast<std::int32_t>(mdSubpelSearchFixedStage(ctx, ref_pic, src,
                                                                               static_cast<int>(input_pic.stride),
                                                                               &me_mv, sub_ctrls));
                    } else {
                        ctx->postSubpelMeMvCost[list][ref] =
                            mdSubpelSearch(ctx, input_pic, ref_pic, kSpelMe, sub_ctrls,
                                           static_cast<std::uint8_t>(rf[0]), &me_mv, 0, mi_row, mi_col, cm_mi_rows,
                                           cm_mi_cols, base_q_idx, subpel_tree);
                    }
                    if (static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list][ref]) < ctx->md_me_dist) {
                        ctx->md_me_dist = static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list][ref]);
                    }
                } else if (ctx->updatedEnablePme != 0 || ctx->refPruningEnabled != 0) {
                    // If full-pel cost for ME MVs will be needed for other features, ensure it is computed when subpel is off
                    const std::int32_t ref_origin_index = (ctx->blk_org_x + (me_mv.x >> 3)) +
                        (ctx->blk_org_y + (me_mv.y >> 3)) * static_cast<std::int32_t>(ref_pic.stride);
                    VarianceFn vf = mefnVf(ctx->geom.bsize);
                    std::uint32_t sse;
                    const std::uint8_t* pred_y = ref_pic.buf + ref_origin_index;
                    const std::uint8_t* src_y = input_pic.buf + input_origin_index;
                    ctx->fpMeDist[list][ref] =
                        vf(pred_y, static_cast<std::int32_t>(ref_pic.stride), src_y,
                           static_cast<std::int32_t>(input_pic.stride), &sse);

                    pipeline::SvtMvCostParam mv_cost_params;
                    // Variance is computed for 8bit, so use 8bit lambda
                    const std::uint32_t rdmult = ctx->full_lambda_md[0];
                    pipeline::InitMvCostParamsCtx init_ctx;
                    init_ctx.sq_size = ctx->geom.sq_size;
                    init_ctx.skip_diag_refinement = ctx->md_subpel_skip_diag_refinement;
                    init_ctx.nmv_vec_cost = ctx->nmv_vec_cost;
                    init_ctx.nmvcoststack0 = ctx->nmvcoststack0;
                    init_ctx.nmvcoststack1 = ctx->nmvcoststack1;
                    pipeline::svtInitMvCostParams(init_ctx, &mv_cost_params, &ctx->ref_mv, base_q_idx, rdmult,
                                                  hbd_md);
                    Mv2 best_mv;
                    best_mv.as_int = me_mv.as_int;
                    ctx->fpMeDist[list][ref] +=
                        static_cast<std::uint32_t>(pipeline::fpMvErrCost(best_mv, mv_cost_params));
                }
                // Copy ME MV after subpel
                ctx->subMeMv[list][ref].as_int = me_mv.as_int;
                ctx->sbMeMv[list][ref].as_int = me_mv.as_int;
                clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                                    static_cast<std::int32_t>(ctx->geom.bheight),
                                    static_cast<std::int32_t>(ref_pic.max_width),
                                    static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border,
                                    &ctx->sbMeMv[list][ref].x, &ctx->sbMeMv[list][ref].y);
                if (ctx->shape == PART_N) {
                    ctx->sqSbMeMv[list][ref].as_int = ctx->sbMeMv[list][ref].as_int;
                }
            }
        }
    }
}

// product_coding_loop.c:9229-:9260 get_enable_use_best_me: the RA-frame
// best-me-references gate (the determine_best_references call site at :9300).
// 1:1 port; the 2-arm threads get_sb_tpl_inter_stats through the caller-provided
// seam (a null seam is the default-false, which is the non-RA call site's path).
bool getEnableUseBestMe(const FlCtx& ctx, TplInterStatsFn tpl_stats_fn) {
    bool enable_best_me = 0;
    if (ctx.use_best_references && ctx.temporal_layer_index > 0) {
        if (ctx.use_best_references == 1) {
            const std::uint32_t b64_x = static_cast<std::uint32_t>(ctx.blk_org_x) / 64;
            const std::uint32_t b64_y = static_cast<std::uint32_t>(ctx.blk_org_y) / 64;
            const std::uint32_t pic_width_in_b64 =
                (ctx.alignedWidth + ctx.b64Size - 1) / ctx.b64Size;
            const std::uint32_t b64_idx = b64_y * pic_width_in_b64 + b64_x;
            assert(b64_idx < ctx.b64TotalCount && "get_enable_use_best_me: out of range index");
            const std::uint32_t me_8x8_dist = ctx.me8x8Distortion[b64_idx];
            if (me_8x8_dist > 45000) {
                enable_best_me = 1;
            }
        } else if (ctx.use_best_references == 2) {
            if (ctx.tplEnable) {
                // The RA warp stats callbacks thread through the caller-provided
                // seam (get_sb_tpl_inter_stats). A null seam is the default-false.
                if (tpl_stats_fn != nullptr) {
                    std::uint8_t sb_inter_selection = 0;
                    std::uint8_t sb_max_list0_ref_idx = 0;
                    std::uint8_t sb_max_list1_ref_idx = 0;
                    if (tpl_stats_fn(ctx, &sb_inter_selection, &sb_max_list0_ref_idx,
                                     &sb_max_list1_ref_idx)) {
                        if (sb_max_list0_ref_idx == 0 && sb_max_list1_ref_idx == 0) {
                            enable_best_me = 1;
                        }
                    }
                }
            }
        } else {
            assert(ctx.use_best_references == 3 && "use best me err");
            enable_best_me = 1;
        }
    }
    return enable_best_me;
}

// product_coding_loop.c:2895-:2955 get_sb_tpl_inter_stats.
bool getSbTplInterStats(const TplPcsWindow& ppcs, std::uint32_t sb_origin_x, std::uint32_t sb_origin_y,
                        std::uint8_t* sb_inter_selection, std::uint8_t* sb_max_list0_ref_idx,
                        std::uint8_t* sb_max_list1_ref_idx) {
    // Check that TPL data is available and that INTRA was tested in TPL.
    // Note that not all INTRA modes may be tested in TPL.
    if (ppcs.tpl_enable && ppcs.tpl_src_data_ready &&
        (ppcs.temporal_layer_index < ppcs.hierarchical_levels || !ppcs.disable_intra_pred_nref)) {
        const int aligned16_width = (ppcs.aligned_width + 15) >> 4;
        const uint32_t mb_origin_x = sb_origin_x;
        const uint32_t mb_origin_y = sb_origin_y;
        const int tpl_blk_size = ppcs.dispenser_search_level == 0 ? 16
            : ppcs.dispenser_search_level == 1                                    ? 32
                                                                                  : 64;
        // tpl_src_stats_buffer is created for 16x16 always, so TPL dispenser is for larger block sizes
        // the step between blocks must be adjusted
        const int tpl_blk_step = ppcs.dispenser_search_level == 0 ? 1
            : ppcs.dispenser_search_level == 1                                    ? 2
                                                                                    : 4;

        // Get actual SB width (for cases of incomplete SBs)
        const int sb_cols = 1 > (ppcs.sb_width / tpl_blk_size) ? 1 : (ppcs.sb_width / tpl_blk_size);
        const int sb_rows = 1 > (ppcs.sb_height / tpl_blk_size) ? 1 : (ppcs.sb_height / tpl_blk_size);

        std::uint8_t tot_cnt = 0;
        std::uint8_t inter_cnt = 0;
        std::uint8_t max_list_ref_idx[2] = {0};

        // Loop over all blocks in the SB
        for (int i = 0; i < sb_rows; i++) {
            const TplSrcStatsWindow* tpl_src_stats_buffer =
                ppcs.tpl_src_stats + static_cast<std::size_t>(((mb_origin_y >> 4) + (i * tpl_blk_step)) *
                                                                  aligned16_width) +
                (mb_origin_x >> 4);
            for (int j = 0; j < sb_cols; j++) {
                tot_cnt++;
                if (static_cast<std::int32_t>(tpl_src_stats_buffer->best_mode) >= l16_rdo::NEARESTMV) {
                    std::uint8_t list_index = tpl_src_stats_buffer->best_rf_idx < 4 ? 0 : 1;
                    std::uint8_t ref_pic_index = tpl_src_stats_buffer->best_rf_idx >= 4
                        ? static_cast<std::uint8_t>(tpl_src_stats_buffer->best_rf_idx - 4)
                        : static_cast<std::uint8_t>(tpl_src_stats_buffer->best_rf_idx);

                    max_list_ref_idx[list_index] =
                        max_list_ref_idx[list_index] > ref_pic_index ? max_list_ref_idx[list_index] : ref_pic_index;
                    inter_cnt++;
                }

                tpl_src_stats_buffer += tpl_blk_step;
            }
        }

        *sb_inter_selection = static_cast<std::uint8_t>((inter_cnt * 100) / tot_cnt);
        *sb_max_list0_ref_idx = max_list_ref_idx[0];
        *sb_max_list1_ref_idx = max_list_ref_idx[1];
        return true;
    }
    return false;
}

// product_coding_loop.c:2957-:3045 perform_md_reference_pruning.
void performMdReferencePruning(FlCtx* ctx, const l16_rdo::RefPruningCtrls& pruning, const MdMeSbResults* me_results,
                               const TplPcsWindow* tpl_window, std::uint8_t picture_qp) {
    std::uint32_t early_inter_distortion_array[MAX_NUM_OF_REF_PIC_LIST * REF_LIST_MAX_DEPTH];
    std::memset(early_inter_distortion_array, 0xFE, sizeof(early_inter_distortion_array));
    std::uint32_t offset_tab[MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH] = {{0}};
    std::memset(ctx->refFilteringRes, 0, sizeof(ctx->refFilteringRes));
    std::uint32_t min_dist = (std::uint32_t)~0;
    int use_tpl_info = 0;
    std::uint8_t sb_max_list0_ref_idx = 0;  // written whenever use_tpl_info becomes 1
    std::uint8_t sb_max_list1_ref_idx = 0;
    std::uint8_t sb_inter_selection = 0;
    if (pruning.useTplInfoOffset && tpl_window != nullptr && tpl_window->tpl_enable) {
        if (getSbTplInterStats(*tpl_window, ctx->sb_origin_x, ctx->sb_origin_y, &sb_inter_selection,
                               &sb_max_list0_ref_idx, &sb_max_list1_ref_idx)) {
            use_tpl_info = 1;
        }
    }
    const l16_rdo::MeSbResults me_view = meView(me_results);
    for (std::uint32_t ref_it = 0; ref_it < ctx->totRefFrameTypes; ++ref_it) {
        const std::int32_t ref_pair = ctx->refFrameTypeArr[ref_it];
        int rf[2];
        motion::amvp::av1SetRefFrame(rf, static_cast<std::int8_t>(ref_pair));

        if (rf[1] == motion::amvp::kNoneFrame) {
            std::uint32_t best_mvp_distortion = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));
            const std::uint8_t list_idx = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
            const std::uint8_t ref_idx = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));
            // Only use TPL info if all references are tested
            if (use_tpl_info) {
                if ((list_idx == 0 && ref_idx > sb_max_list0_ref_idx) ||
                    (list_idx == 1 && ref_idx > sb_max_list1_ref_idx)) {
                    offset_tab[list_idx][ref_idx] += pruning.useTplInfoOffset;
                }
            }
            // Step 1: derive the best MVP in term of distortion
            best_mvp_distortion = ctx->bestFpMvpDist[list_idx][ref_idx];

            // Evaluate the PA_ME MVs (if available)
            std::uint32_t pa_me_distortion = (std::uint32_t)~0;  // any non zero value
            if (l16_rdo::isMeDataPresent(ctx->meBlockOffset, ctx->meCandOffset, &me_view, list_idx, ref_idx) != 0) {
                pa_me_distortion = ctx->fpMeDist[list_idx][ref_idx];
            }
            // early_inter_distortion_array
            early_inter_distortion_array[list_idx * REF_LIST_MAX_DEPTH + ref_idx] =
                pa_me_distortion < best_mvp_distortion ? pa_me_distortion : best_mvp_distortion;
            if (early_inter_distortion_array[list_idx * REF_LIST_MAX_DEPTH + ref_idx] < min_dist) {
                min_dist = early_inter_distortion_array[list_idx * REF_LIST_MAX_DEPTH + ref_idx];
            }
        }
    }
    const std::uint32_t th =
        (static_cast<std::uint32_t>(pruning.checkClosestMultiplier) * (ctx->geom.bheight * ctx->geom.bwidth) *
         picture_qp) /
        24;
    if (pruning.checkClosestMultiplier && early_inter_distortion_array[0] < th &&
        early_inter_distortion_array[REF_LIST_MAX_DEPTH] < th) {
        for (unsigned li = 0; li < MAX_NUM_OF_REF_PIC_LIST; li++) {
            for (unsigned ri = 0; ri < REF_LIST_MAX_DEPTH; ri++) {
                for (unsigned gi = 0; gi < TOT_INTER_GROUP; gi++) {
                    if (ri == 0 || pruning.maxDevToBest[gi] == (std::uint32_t)~0) {
                        ctx->refFilteringRes[gi][li][ri] = 1;
                    }
                }
            }
        }
    } else {
        // Sort early_inter_distortion_array
        const unsigned num_of_cand_to_sort = MAX_NUM_OF_REF_PIC_LIST * REF_LIST_MAX_DEPTH;
        std::uint32_t dev_to_the_best[MAX_NUM_OF_REF_PIC_LIST * REF_LIST_MAX_DEPTH] = {0};
        for (unsigned i = 0; i < num_of_cand_to_sort - 1; ++i) {
            const std::uint64_t hi = early_inter_distortion_array[i] > 1 ? early_inter_distortion_array[i] : 1;
            const std::uint64_t lo = min_dist > 1 ? min_dist : 1;
            dev_to_the_best[i] = static_cast<std::uint32_t>(((static_cast<std::int64_t>(hi) - static_cast<std::int64_t>(lo)) * 100) / static_cast<std::int64_t>(lo));
        }
        for (unsigned li = 0; li < MAX_NUM_OF_REF_PIC_LIST; li++) {
            for (unsigned ri = 0; ri < REF_LIST_MAX_DEPTH; ri++) {
                for (unsigned gi = 0; gi < TOT_INTER_GROUP; gi++) {
                    const std::uint32_t offset = offset_tab[li][ri];
                    const std::uint32_t pruning_th = (offset == (std::uint32_t)~0 || pruning.maxDevToBest[gi] == 0)
                        ? 0
                        : (pruning.maxDevToBest[gi] == (std::uint32_t)~0)
                        ? (std::uint32_t)~0
                        : (0 > (static_cast<std::int64_t>(pruning.maxDevToBest[gi]) - static_cast<std::int64_t>(offset))
                              ? 0
                              : static_cast<std::uint32_t>(static_cast<std::int64_t>(pruning.maxDevToBest[gi]) -
                                                           static_cast<std::int64_t>(offset)));

                    if (dev_to_the_best[li * REF_LIST_MAX_DEPTH + ri] < pruning_th) {
                        ctx->refFilteringRes[gi][li][ri] = 1;
                    }
                }
            }
        }
    }
}

// product_coding_loop.c:3050-:3141 build_single_ref_mvp_array.
void buildSingleRefMvpArray(FlCtx* ctx, const PicBuf& input_pic, std::uint8_t base_q_idx,
                            const MdRefMvStack& ref_mv_stack) {
    (void)base_q_idx;
    const bool shut_fast_rate = ctx->shut_fast_rate != 0;
    for (int ref_it = 0; ref_it < ctx->totRefFrameTypes; ++ref_it) {
        const std::int32_t ref_pair = ctx->refFrameTypeArr[ref_it];

        int rf[2];
        motion::amvp::av1SetRefFrame(rf, static_cast<std::int8_t>(ref_pair));
        // Single ref
        if (rf[1] == motion::amvp::kNoneFrame) {
            const std::int32_t frame_type = rf[0];
            const std::uint8_t list = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
            const std::uint8_t ref = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));
            const PicBuf& ref_pic = *ctx->refPicArr[list][ref];
            if (shut_fast_rate) {
                ctx->mvpArr[list][ref][0].as_int = 0;
                ctx->mvpCnt[list][ref] = 1;
                continue;
            }
            std::int8_t mvp_count = 0;

            // NEAREST
            const Mv2 as_mv = ref_mv_stack.thisMv[frame_type][0];
            ctx->mvpArr[list][ref][mvp_count].x = static_cast<std::int16_t>((as_mv.x + 4) & ~0x07);
            ctx->mvpArr[list][ref][mvp_count].y = static_cast<std::int16_t>((as_mv.y + 4) & ~0x07);
            clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                                static_cast<std::int32_t>(ctx->geom.bheight),
                                static_cast<std::int32_t>(ref_pic.max_width),
                                static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border,
                                &ctx->mvpArr[list][ref][mvp_count].x, &ctx->mvpArr[list][ref][mvp_count].y);
            mvp_count++;

            // NEAR
            const std::uint8_t max_drl_index =
                l16_rdo::getMaxDrlIndex(static_cast<std::uint8_t>(frame_type), l16_rdo::NEARMV);

            for (int drli = 0; drli < max_drl_index; drli++) {
                Mv2 nearmv = ref_mv_stack.thisMv[frame_type][1 + drli];
                // cppcheck doesn't work well when the rhs and lhs have the same union
                // store temp values before reassigning
                const std::int16_t x = static_cast<std::int16_t>((nearmv.x + 4) & ~0x07);
                const std::int16_t y = static_cast<std::int16_t>((nearmv.y + 4) & ~0x07);
                nearmv.x = x;
                nearmv.y = y;
                clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                                    static_cast<std::int32_t>(ctx->geom.bheight),
                                    static_cast<std::int32_t>(ref_pic.max_width),
                                    static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border, &nearmv.x,
                                    &nearmv.y);

                bool inj_near_mv = true;
                for (int idx = 0; idx < mvp_count; idx++) {
                    if (nearmv.as_int == ctx->mvpArr[list][ref][idx].as_int) {
                        inj_near_mv = false;
                        break;
                    }
                }
                if (inj_near_mv) {
                    ctx->mvpArr[list][ref][mvp_count].as_int = nearmv.as_int;
                    mvp_count++;
                }
            }
            ctx->mvpCnt[list][ref] = static_cast<std::uint8_t>(mvp_count);

            // Compute the best distortion and save the best MVP index (results used in subpel, PME, and ref pruning)
            std::uint32_t best_mvp_cost = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));
            const std::uint32_t input_origin_index =
                static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);

            for (std::int8_t mvp_index = 0; mvp_index < ctx->mvpCnt[list][ref]; mvp_index++) {
                const std::int32_t ref_origin_index =
                    (ctx->blk_org_x + (ctx->mvpArr[list][ref][mvp_index].x >> 3)) +
                    (ctx->blk_org_y + (ctx->mvpArr[list][ref][mvp_index].y >> 3)) * static_cast<std::int32_t>(ref_pic.stride);
                VarianceFn vf = mefnVf(ctx->geom.bsize);
                std::uint32_t sse;
                const std::uint8_t* pred_y = ref_pic.buf + ref_origin_index;
                const std::uint8_t* src_y = input_pic.buf + input_origin_index;
                const std::uint32_t mvp_cost =
                    vf(pred_y, static_cast<std::int32_t>(ref_pic.stride), src_y,
                       static_cast<std::int32_t>(input_pic.stride), &sse);

                if (mvp_cost < best_mvp_cost) {
                    ctx->bestFpMvpIdx[list][ref] = static_cast<std::uint8_t>(mvp_index);
                    ctx->bestFpMvpDist[list][ref] = mvp_cost;
                    best_mvp_cost = mvp_cost;
                }
            }
        }
    }
}

// product_coding_loop.c:3150-:3325 pme_search.
void pmeSearch(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results, const MdPmeCtrls& pme_ctrls,
               const MdSubPelCtrls& subpel_pme_ctrls, std::uint8_t base_q_idx, std::uint8_t qp,
               std::uint8_t pme_qp_th_scaling, std::uint8_t pme_ref0_only, std::uint8_t pcs_temporal_layer_index,
               const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
               SubpelTreeFn subpel_tree, const MdSubPelCtrls& subpel_me_ctrls, ChooseBestMvPredFn choose_best_mv_pred,
               int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols) {
    const std::uint8_t hbd_md = 0;  // EB_8_BIT_MD
    // Modulate the PME-full-pel search-area using QP
    // The PME-full-pel search will be skipped  if width or/and height ends-up equal to 0 (only subpel-search will take place)
    std::uint8_t full_pel_search_width = pme_ctrls.full_pel_search_width;
    std::uint8_t full_pel_search_height = pme_ctrls.full_pel_search_height;
    if (pme_ctrls.sa_q_weight) {
        std::uint32_t q_weight, q_weight_denom;
        l16_rdo::mode_config::getQpBasedThScalingFactors(pme_qp_th_scaling != 0, &q_weight, &q_weight_denom, qp);
        full_pel_search_width = static_cast<std::uint8_t>(3 > (full_pel_search_width * q_weight + (q_weight_denom >> 1)) / q_weight_denom
            ? 3
            : (full_pel_search_width * q_weight + (q_weight_denom >> 1)) / q_weight_denom);
        full_pel_search_height = static_cast<std::uint8_t>(3 > (full_pel_search_height * q_weight + (q_weight_denom >> 1)) / q_weight_denom
            ? 3
            : (full_pel_search_height * q_weight + (q_weight_denom >> 1)) / q_weight_denom);
    }


    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);

    ctx->enable_psad = 0;
    const l16_rdo::MeSbResults me_view = meView(me_results);
    for (std::uint32_t ref_it = 0; ref_it < ctx->totRefFrameTypes; ++ref_it) {
        const std::int32_t ref_pair = ctx->refFrameTypeArr[ref_it];
        int rf[2];
        motion::amvp::av1SetRefFrame(rf, static_cast<std::int8_t>(ref_pair));

        // Reset search variable(s)
        std::uint32_t best_mvp_cost = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));
        std::uint32_t pme_mv_cost = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));
        std::uint32_t me_mv_cost = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));
        std::uint32_t post_subpel_pme_mv_cost = static_cast<std::uint32_t>(static_cast<std::int32_t>(~0));

        if (rf[1] == motion::amvp::kNoneFrame) {
            const std::uint8_t list_idx = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
            const std::uint8_t ref_idx = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));
            ctx->validPmeMv[list_idx][ref_idx] = 0;

            if (pme_ref0_only != 0 && pcs_temporal_layer_index > 0) {
                if (ref_idx > 0) {
                    continue;
                }
            }

            const PicBuf& ref_pic = *ctx->refPicArr[list_idx][ref_idx];
            if (!l16_rdo::isValidUnipredRef(pruning, filtering, kPredMeGroup, list_idx, ref_idx)) {
                continue;
            }
            // Get the ME MV
            const std::uint8_t me_data_present =
                l16_rdo::isMeDataPresent(ctx->meBlockOffset, ctx->meCandOffset, &me_view, list_idx, ref_idx);

            if (me_data_present) {
                // Early MVP vs. ME_MV check; do not perform PME search for blocks that have a valid ME_MV unless the ME_MV has a different direction than all MVP(s) and the ME_MV mag is higher than MV_TH (not around(0,0))
                if (pme_ctrls.early_check_mv_th_multiplier != (-2147483647 - 1) /* MIN_SIGNED_VALUE */) {
                    std::uint8_t is_me_mv_different_than_mvp = 0;
                    for (std::int8_t mvp_index = 0; mvp_index < ctx->mvpCnt[list_idx][ref_idx]; mvp_index++) {
                        const Mv2 mvp = ctx->mvpArr[list_idx][ref_idx][mvp_index];

                        const int mv_th = (((static_cast<int>(input_pic.width) * static_cast<int>(input_pic.height)) >> 17) *
                                           pme_ctrls.early_check_mv_th_multiplier) /
                            10;

                        // Check x direction
                        if ((mvp.x < 0 ? -mvp.x : mvp.x) > mv_th) {
                            if (ctx->fpMeMv[list_idx][ref_idx].x * mvp.x < 0) {
                                is_me_mv_different_than_mvp = 1;
                                break;
                            }
                        }

                        // Check y direction
                        if ((mvp.y < 0 ? -mvp.y : mvp.y) > mv_th) {
                            if (ctx->fpMeMv[list_idx][ref_idx].y * mvp.y < 0) {
                                is_me_mv_different_than_mvp = 1;
                                break;
                            }
                        }
                    }

                    if (is_me_mv_different_than_mvp == 0) {
                        ctx->validPmeMv[list_idx][ref_idx] = 1;
                        ctx->pmeResDist[list_idx][ref_idx] =
                            static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list_idx][ref_idx]);
                        ctx->bestPmeMv[list_idx][ref_idx].as_int = ctx->subMeMv[list_idx][ref_idx].as_int;
                        continue;
                    }
                }

                me_mv_cost = ctx->fpMeDist[list_idx][ref_idx];
            }

            // Step 1: derive the best MVP in term of distortion
            const Mv2 best_mvp = ctx->mvpArr[list_idx][ref_idx][ctx->bestFpMvpIdx[list_idx][ref_idx]];
            best_mvp_cost = ctx->bestFpMvpDist[list_idx][ref_idx];
            if (me_data_present) {
                const std::int64_t pme_to_me_cost_dev =
                    (((static_cast<std::int64_t>(best_mvp_cost > 1 ? best_mvp_cost : 1)) -
                      static_cast<std::int64_t>(me_mv_cost > 1 ? me_mv_cost : 1)) *
                     100) /
                    static_cast<std::int64_t>(me_mv_cost > 1 ? me_mv_cost : 1);

                if (((ctx->fpMeMv[list_idx][ref_idx].x - best_mvp.x < 0
                          ? best_mvp.x - ctx->fpMeMv[list_idx][ref_idx].x
                          : ctx->fpMeMv[list_idx][ref_idx].x - best_mvp.x) <= pme_ctrls.pre_fp_pme_to_me_mv_th &&
                     (ctx->fpMeMv[list_idx][ref_idx].y - best_mvp.y < 0
                          ? best_mvp.y - ctx->fpMeMv[list_idx][ref_idx].y
                          : ctx->fpMeMv[list_idx][ref_idx].y - best_mvp.y) <= pme_ctrls.pre_fp_pme_to_me_mv_th) ||
                    pme_to_me_cost_dev >= pme_ctrls.pre_fp_pme_to_me_cost_th) {
                    ctx->validPmeMv[list_idx][ref_idx] = 1;
                    ctx->pmeResDist[list_idx][ref_idx] =
                        static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list_idx][ref_idx]);
                    ctx->bestPmeMv[list_idx][ref_idx].as_int = ctx->subMeMv[list_idx][ref_idx].as_int;
                    continue;
                }
            }
            Mv2 best_search_mv;
            // Set ref MV
            Mv2 best_pred_mv[2] = {};
            std::uint8_t drl_index = 0;
            (void)drl_index;
            choose_best_mv_pred(*ctx, ref_pair, best_mvp, best_pred_mv);
            ctx->ref_mv.as_int = best_pred_mv[0].as_int;
            ctx->enable_psad = pme_ctrls.enable_psad;
            mdFullPelSearch(ctx,
                            input_pic,
                            ref_pic,
                            input_origin_index,
                            pme_ctrls.dist_type,
                            best_mvp.x,
                            best_mvp.y,
                            -static_cast<std::int16_t>(full_pel_search_width >> 1),
                            static_cast<std::int16_t>(full_pel_search_width >> 1),
                            -static_cast<std::int16_t>(full_pel_search_height >> 1),
                            static_cast<std::int16_t>(full_pel_search_height >> 1),
                            1,
                            0,
                            &best_search_mv.x,
                            &best_search_mv.y,
                            &pme_mv_cost,
                            hbd_md,
                            base_q_idx);
            if (me_data_present) {
                const std::int64_t pme_to_me_cost_dev =
                    (((static_cast<std::int64_t>(pme_mv_cost > 1 ? pme_mv_cost : 1)) -
                      static_cast<std::int64_t>(me_mv_cost > 1 ? me_mv_cost : 1)) *
                     100) /
                    static_cast<std::int64_t>(me_mv_cost > 1 ? me_mv_cost : 1);

                if (((ctx->fpMeMv[list_idx][ref_idx].x - best_search_mv.x < 0
                          ? best_search_mv.x - ctx->fpMeMv[list_idx][ref_idx].x
                          : ctx->fpMeMv[list_idx][ref_idx].x - best_search_mv.x) <=
                     pme_ctrls.post_fp_pme_to_me_mv_th &&
                     (ctx->fpMeMv[list_idx][ref_idx].y - best_search_mv.y < 0
                          ? best_search_mv.y - ctx->fpMeMv[list_idx][ref_idx].y
                          : ctx->fpMeMv[list_idx][ref_idx].y - best_search_mv.y) <=
                     pme_ctrls.post_fp_pme_to_me_mv_th) ||
                    pme_to_me_cost_dev >= pme_ctrls.post_fp_pme_to_me_cost_th) {
                    ctx->validPmeMv[list_idx][ref_idx] = 1;
                    ctx->pmeResDist[list_idx][ref_idx] =
                        static_cast<std::uint32_t>(ctx->postSubpelMeMvCost[list_idx][ref_idx]);
                    ctx->bestPmeMv[list_idx][ref_idx].as_int = ctx->subMeMv[list_idx][ref_idx].as_int;
                    continue;
                }
            }
            if (subpel_pme_ctrls.enabled) {
                if (subpel_me_ctrls.subpel_search_method == kSubpelFixedStageSearch) {
                    const std::uint8_t* src = input_pic.buf + ctx->blk_org_x +
                        (ctx->blk_org_y) * static_cast<std::int32_t>(input_pic.stride);
                    post_subpel_pme_mv_cost = mdSubpelSearchFixedStage(ctx, ref_pic, src,
                                                                       static_cast<int>(input_pic.stride),
                                                                       &best_search_mv, subpel_pme_ctrls);
                } else {
                    post_subpel_pme_mv_cost = static_cast<std::uint32_t>(
                        mdSubpelSearch(ctx, input_pic, ref_pic, kSpelPme, subpel_pme_ctrls,
                                       static_cast<std::uint8_t>(rf[0]), &best_search_mv, 0, mi_row, mi_col,
                                       cm_mi_rows, cm_mi_cols, base_q_idx, subpel_tree));
                }
            }
            ctx->bestPmeMv[list_idx][ref_idx].as_int = best_search_mv.as_int;
            ctx->validPmeMv[list_idx][ref_idx] = 1;
            ctx->pmeResDist[list_idx][ref_idx] = post_subpel_pme_mv_cost;
        }
    }
    for (std::uint8_t list_idx = 0; list_idx < MAX_NUM_OF_REF_PIC_LIST; list_idx++) {
        for (std::uint8_t ref_idx = 0; ref_idx < REF_LIST_MAX_DEPTH; ref_idx++) {
            if (ctx->pmeResDist[list_idx][ref_idx] < ctx->md_pme_dist) {
                ctx->md_pme_dist = ctx->pmeResDist[list_idx][ref_idx];
            }
        }
    }
}

// coefficients.h:44-:46 tx_size_2d (the full TX_SIZES_ALL + 1 table; the
// landed coding_loop_helpers txSize2d is the 7-entry hadamard slice; the
// 20th slot is the implicit zero the reference's initializer leaves).
static const std::int32_t kTxSize2dFull[20] = {16,  64,  256, 1024, 4096, 32,   32,   128, 128, 512,
                                               512, 2048, 2048, 64,  64,  256,  256,  1024, 1024, 0};

// inv_transforms.h:129-:137 av1_get_max_eob.
int av1GetMaxEob(entropy::TxSize tx_size) {
    if (tx_size == entropy::TX_64X64 || tx_size == entropy::TX_64X32 || tx_size == entropy::TX_32X64) {
        return 1024;
    }
    if (tx_size == entropy::TX_16X64 || tx_size == entropy::TX_64X16) {
        return 512;
    }
    return kTxSize2dFull[tx_size];
}

// svt_aom_inv_transform_recon_wrapper (full_loop.c:1755-:1789).
void invTransformReconWrapper(const std::int32_t* rec_coeff_buffer, std::uint32_t coeff_offset, std::uint8_t* pred_buffer,
                              std::uint32_t pred_offset, std::uint32_t pred_stride, std::uint8_t* rec_buffer,
                              std::uint32_t rec_offset, std::uint32_t rec_stride, bool hbd, entropy::TxSize txsize,
                              entropy::TxType transform_type, std::uint32_t eob, bool lossless) {
    if (hbd) {
        transforms::invTransformReconHb(rec_coeff_buffer + coeff_offset,
                                        reinterpret_cast<std::uint16_t*>(pred_buffer) + pred_offset, pred_stride,
                                        reinterpret_cast<std::uint16_t*>(rec_buffer) + rec_offset, rec_stride,
                                        static_cast<transforms::TxSize>(txsize), 10 /* EB_TEN_BIT */,
                                        static_cast<transforms::TxType>(transform_type), eob, lossless);
    } else {
        // svt_aom_inv_transform_recon8bit (inv_transforms.c:3139-:3165).
        transforms::TxfmParamHb txfm_param;
        txfm_param.txType = static_cast<transforms::TxType>(transform_type);
        txfm_param.txSize = static_cast<transforms::TxSize>(txsize);
        txfm_param.eob = static_cast<std::int32_t>(eob);
        txfm_param.lossless = lossless ? 1 : 0;
        txfm_param.bd = 8;
        txfm_param.isHbd = 1;

        if (pred_buffer + pred_offset != rec_buffer + rec_offset) {
            /* When output pointers to read and write are differents,
             * then kernel copy also all buffer from read to write,
             * and cannot be limited by End Of Buffer calculations. */
            txfm_param.eob = av1GetMaxEob(txsize);
        }

        // P4-3c (FS5d): the landed invTxfm2dAdd64x64 facade is the 4096 form
        // (full 64x64 raster), while the full-loop quantizer writes the
        // reference's compacted 32x32 luma coefficient block (the reference's
        // svt_av1_inv_txfm2d_add_64x64_c remaps the 32x32 block into the
        // top-left of a 64x64 area). Expand here so the full-loop recon and
        // the spatial-SSE distortion match the reference for TX_64X64.
        const std::int32_t* coeff_ptr = rec_coeff_buffer + coeff_offset;
        std::int32_t dq64[64 * 64];
        if (txsize == entropy::TX_64X64) {
            std::memset(dq64, 0, sizeof(dq64));
            const std::int32_t* src = rec_coeff_buffer + coeff_offset;
            for (int r = 0; r < 32; ++r) {
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = src[r * 32 + c];
            }
            coeff_ptr = dq64;
        }
        transforms::invTxfmAddStagingHb(coeff_ptr, pred_buffer + pred_offset, pred_stride,
                                        rec_buffer + rec_offset, rec_stride, txfm_param);
    }
}

// pic_operators.h:103-:160 the picture-copy inline wrappers. The cb/cr
// twins read the u/v planes of the passed PicBuf (the reference's
// src->u_buffer / dst->u_buffer).
void pictureCopyY(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                  std::uint32_t width, std::uint32_t height, bool hbd) {
    if (hbd) {
        picops::copyWxh16bit(reinterpret_cast<std::uint16_t*>(src.buf) + src_origin_index, src.stride,
                             reinterpret_cast<std::uint16_t*>(dst.buf) + dst_origin_index, dst.stride, width, height);
    } else {
        picops::copyWxh8bit(src.buf + src_origin_index, src.stride, dst.buf + dst_origin_index, dst.stride, width,
                            height);
    }
}
void pictureCopyCb(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                   std::uint32_t width, std::uint32_t height, bool hbd) {
    if (hbd) {
        picops::copyWxh16bit(reinterpret_cast<std::uint16_t*>(src.u_buf) + src_origin_index, src.u_stride,
                             reinterpret_cast<std::uint16_t*>(dst.u_buf) + dst_origin_index, dst.u_stride, width,
                             height);
    } else {
        picops::copyWxh8bit(src.u_buf + src_origin_index, src.u_stride, dst.u_buf + dst_origin_index, dst.u_stride,
                            width, height);
    }
}
void pictureCopyCr(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                   std::uint32_t width, std::uint32_t height, bool hbd) {
    if (hbd) {
        picops::copyWxh16bit(reinterpret_cast<std::uint16_t*>(src.v_buf) + src_origin_index, src.v_stride,
                             reinterpret_cast<std::uint16_t*>(dst.v_buf) + dst_origin_index, dst.v_stride, width,
                             height);
    } else {
        picops::copyWxh8bit(src.v_buf + src_origin_index, src.v_stride, dst.v_buf + dst_origin_index, dst.v_stride,
                            width, height);
    }
}

// The inverse-transform recon seam (P3-4): the reference body is
// full_loop.c:1755-:1789 svt_aom_inv_transform_recon_wrapper. A bound
// ctx->fullLoopLeaves.invTransformReconFn (the golden_p3rd fixture) takes the
// call; otherwise the landed real wrapper runs. plane_type is the reference's
// PLANE_TYPE_Y / PLANE_TYPE_UV argument.
static void flInvTransformRecon(const FlCtx* ctx, const std::int32_t* rec_coeff, std::uint32_t coeff_offset,
                                std::uint8_t* pred_buffer, std::uint32_t pred_offset, std::uint32_t pred_stride,
                                std::uint8_t* rec_buffer, std::uint32_t rec_offset, std::uint32_t rec_stride, bool hbd,
                                entropy::TxSize txsize, entropy::TxType transform_type, std::uint32_t eob,
                                int plane_type) {
    if (ctx->fullLoopLeaves.invTransformReconFn) {
        ctx->fullLoopLeaves.invTransformReconFn(ctx->fullLoopLeafUser, rec_coeff, coeff_offset, pred_buffer,
                                                pred_offset, pred_stride, rec_buffer, rec_offset, rec_stride, hbd,
                                                static_cast<int>(txsize), static_cast<int>(transform_type),
                                                plane_type, eob);
    } else {
        invTransformReconWrapper(rec_coeff, coeff_offset, pred_buffer, pred_offset, pred_stride, rec_buffer,
                                 rec_offset, rec_stride, hbd, txsize, transform_type, eob, false);
    }
}

// product_coding_loop.c:695-:752 av1_perform_inverse_transform_recon_luma.
void av1PerformInverseTransformReconLuma(FlCtx* ctx, MdCandBf* cand_bf) {
    const std::uint8_t tx_depth = cand_bf->cand->tx_depth;
    const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx->geom.bsize)];
    const int txb_width = entropy::txSizeWide[tx_size];
    const int txb_height = entropy::txSizeHigh[tx_size];
    const std::uint16_t tu_total_count = entropy::txBlocksPerDepth[static_cast<int>(ctx->geom.bsize)][tx_depth];
    std::uint16_t txb_itr = 0;
    std::uint32_t txb_1d_offset = 0;
    const bool is_inter =
        (isInterMode(cand_bf->cand->mode) || cand_bf->cand->use_intrabc) ? true : false;
    const bool hbd = ctx->hbd_md != 0;
    do {
        const std::uint32_t txb_origin_x = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].x;
        const std::uint32_t txb_origin_y = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].y;
        const std::uint32_t txb_origin_index = txb_origin_x + txb_origin_y * cand_bf->pred.stride;
        // Store recon with block origin offset b/c we may access in other blocks (for 4xN/Nx4 cases where chroma
        // is not allowed for each block)
        const std::uint32_t blk_org_x = static_cast<std::uint32_t>(ctx->blk_org_x) - ctx->sb_origin_x;
        const std::uint32_t blk_org_y = static_cast<std::uint32_t>(ctx->blk_org_y) - ctx->sb_origin_y;
        const std::uint32_t rec_luma_offset =
            blk_org_x + txb_origin_x + (blk_org_y + txb_origin_y) * cand_bf->recon.stride;
        const std::uint16_t y_has_coeff = (cand_bf->y_has_coeff & (1 << txb_itr)) > 0;
        if (y_has_coeff) {
            flInvTransformRecon(ctx,
                                cand_bf->rec_coeff.buf ? reinterpret_cast<const std::int32_t*>(cand_bf->rec_coeff.buf)
                                                       : nullptr,
                                txb_1d_offset, cand_bf->pred.buf, txb_origin_index, cand_bf->pred.stride,
                                hbd ? reinterpret_cast<std::uint8_t*>(ctx->cfl_temp_luma_recon_16bit)
                                    : ctx->cfl_temp_luma_recon,
                                rec_luma_offset, cand_bf->recon.stride, hbd, tx_size,
                                static_cast<entropy::TxType>(cand_bf->transform_type[txb_itr]), cand_bf->eob_y[txb_itr],
                                0 /* PLANE_TYPE_Y */);
        } else {
            if (hbd) {
                picops::copyWxh16bit(reinterpret_cast<std::uint16_t*>(cand_bf->pred.buf) + txb_origin_index,
                                     cand_bf->pred.stride, ctx->cfl_temp_luma_recon_16bit + rec_luma_offset,
                                     cand_bf->recon.stride, txb_height, txb_width);
            } else {
                picops::copyWxh8bit(cand_bf->pred.buf + txb_origin_index, cand_bf->pred.stride,
                                    ctx->cfl_temp_luma_recon + rec_luma_offset, cand_bf->recon.stride, txb_height,
                                    txb_width);
            }
        }
        txb_1d_offset += static_cast<std::uint32_t>(txb_width * txb_height);
        ++txb_itr;
    } while (txb_itr < tu_total_count);
}

// product_coding_loop.c:754-:953 av1_perform_inverse_transform_recon.
void av1PerformInverseTransformRecon(FlCtx* ctx, MdCandBf* cand_bf, const MdGeom& blk_geom) {
    const std::uint8_t tx_depth = cand_bf->cand->tx_depth;
    const std::uint32_t tu_total_count = entropy::txBlocksPerDepth[static_cast<int>(ctx->geom.bsize)][tx_depth];
    std::uint32_t txb_itr = 0;
    std::uint32_t txb_1d_offset = 0, txb_1d_offset_uv = 0;
    const bool is_inter = isInterMode(cand_bf->cand->mode) || cand_bf->cand->use_intrabc;
    const bool hbd = ctx->hbd_md != 0;
    do {
        const std::uint32_t txb_origin_x = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].x;
        const std::uint32_t txb_origin_y = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].y;
        entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][static_cast<int>(blk_geom.bsize)];
        int txb_width = entropy::txSizeWide[tx_size];
        const int txb_height_full = entropy::txSizeHigh[tx_size];
        const int txb_height = txb_height_full >> ctx->mds_subres_step;
        if (ctx->mds_subres_step == 2) {
            if (tx_size == entropy::TX_64X64) {
                tx_size = entropy::TX_64X16;
            } else if (tx_size == entropy::TX_32X32) {
                tx_size = entropy::TX_32X8;
            } else if (tx_size == entropy::TX_16X16) {
                tx_size = entropy::TX_16X4;
            } else {
                assert(0);
            }
        } else if (ctx->mds_subres_step == 1) {
            if (tx_size == entropy::TX_64X64) {
                tx_size = entropy::TX_64X32;
            } else if (tx_size == entropy::TX_32X32) {
                tx_size = entropy::TX_32X16;
            } else if (tx_size == entropy::TX_16X16) {
                tx_size = entropy::TX_16X8;
            } else if (tx_size == entropy::TX_8X8) {
                tx_size = entropy::TX_8X4;
            } else {
                assert(0);
            }
        }
        std::uint32_t rec_luma_offset = txb_origin_x + txb_origin_y * cand_bf->recon.stride;
        std::uint32_t rec_cb_offset = (((txb_origin_x >> 3) << 3) + (((txb_origin_y >> 3) << 3) * cand_bf->recon.u_stride)) >> 1;
        std::uint32_t rec_cr_offset = (((txb_origin_x >> 3) << 3) + (((txb_origin_y >> 3) << 3) * cand_bf->recon.v_stride)) >> 1;
        const std::uint32_t txb_origin_index = txb_origin_x + txb_origin_y * cand_bf->pred.stride;
        PicBuf recon_buffer = cand_bf->recon;

        // If bypassing encdec, update the recon pointer to copy the recon directly
        // into the buffer used for EncDec; avoids copy after this function call.
        // cand_bf->recon is only used to update other buffers after this point.
        if (ctx->bypass_encdec && ctx->pd_pass == 1) {
            if (ctx->fixed_partition) {
                recon_buffer = ctx->bypass_recon_pic;
                const std::uint16_t org_x =
                    static_cast<std::uint16_t>(ctx->blk_org_x + txOrg[static_cast<int>(blk_geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].x);
                const std::uint16_t org_y =
                    static_cast<std::uint16_t>(ctx->blk_org_y + txOrg[static_cast<int>(blk_geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].y);
                rec_luma_offset = (org_y) * recon_buffer.stride + (org_x);

                const std::uint32_t round_origin_x = ((org_x >> 3) << 3);  // ROUND_UV
                const std::uint32_t round_origin_y = ((org_y >> 3) << 3);
                rec_cb_offset = rec_cr_offset = (((round_origin_y) >> 1) * recon_buffer.u_stride) + ((round_origin_x) >> 1);
            } else {
                recon_buffer = ctx->recon_tmp;
                rec_luma_offset = txb_origin_x + (txb_origin_y * recon_buffer.stride);
                rec_cb_offset = ((((txb_origin_x) >> 3) << 3) + (((txb_origin_y) >> 3) << 3) * recon_buffer.u_stride) >> 1;
                rec_cr_offset = ((((txb_origin_x) >> 3) << 3) + (((txb_origin_y) >> 3) << 3) * recon_buffer.v_stride) >> 1;
            }
        }
        if (ctx->blk_y_has_coeff & (1 << txb_itr)) {
            flInvTransformRecon(ctx, reinterpret_cast<const std::int32_t*>(cand_bf->rec_coeff.buf), txb_1d_offset,
                                cand_bf->pred.buf, txb_origin_index, cand_bf->pred.stride << ctx->mds_subres_step,
                                recon_buffer.buf, rec_luma_offset, recon_buffer.stride << ctx->mds_subres_step, hbd,
                                tx_size, static_cast<entropy::TxType>(cand_bf->transform_type[txb_itr]),
                                cand_bf->eob_y[txb_itr], 0 /* PLANE_TYPE_Y */);
            if (ctx->mds_subres_step == 2) {
                for (int i = 0; i < (txb_height * 4); i += 4) {
                    if (hbd) {
                        std::memcpy(reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        (i + 1) * recon_buffer.stride,
                                    reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        i * recon_buffer.stride,
                                    txb_width * sizeof(std::uint16_t));
                        std::memcpy(reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        (i + 2) * recon_buffer.stride,
                                    reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        i * recon_buffer.stride,
                                    txb_width * sizeof(std::uint16_t));
                        std::memcpy(reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        (i + 3) * recon_buffer.stride,
                                    reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        i * recon_buffer.stride,
                                    txb_width * sizeof(std::uint16_t));
                    } else {
                        std::memcpy(recon_buffer.buf + rec_luma_offset + (i + 1) * recon_buffer.stride,
                                    recon_buffer.buf + rec_luma_offset + i * recon_buffer.stride, txb_width);
                        std::memcpy(recon_buffer.buf + rec_luma_offset + (i + 2) * recon_buffer.stride,
                                    recon_buffer.buf + rec_luma_offset + i * recon_buffer.stride, txb_width);
                        std::memcpy(recon_buffer.buf + rec_luma_offset + (i + 3) * recon_buffer.stride,
                                    recon_buffer.buf + rec_luma_offset + i * recon_buffer.stride, txb_width);
                    }
                }
            } else if (ctx->mds_subres_step) {
                for (int i = 0; i < (txb_height * 2); i += 2) {
                    if (hbd) {
                        std::memcpy(reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        (i + 1) * recon_buffer.stride,
                                    reinterpret_cast<std::uint16_t*>(recon_buffer.buf) + rec_luma_offset +
                                        i * recon_buffer.stride,
                                    txb_width * sizeof(std::uint16_t));
                    } else {
                        std::memcpy(recon_buffer.buf + rec_luma_offset + (i + 1) * recon_buffer.stride,
                                    recon_buffer.buf + rec_luma_offset + i * recon_buffer.stride, txb_width);
                    }
                }
            }
        } else {
            pictureCopyY(cand_bf->pred, txb_origin_index, recon_buffer, rec_luma_offset, txb_width,
                         txb_height << ctx->mds_subres_step, hbd);
        }

        // CHROMA
        if (ctx->has_uv && (tx_depth == 0 || txb_itr == 0)) {
            if (ctx->uv_mode <= kChromaMode1) {
                const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(blk_geom.bsize, 1, 1);
                const std::uint32_t chroma_txb_width = entropy::txSizeWide[tx_size_uv];
                const std::uint32_t chroma_txb_height = entropy::txSizeHigh[tx_size_uv];
                const std::uint32_t cb_tu_chroma_origin_index =
                    ((((txb_origin_x) >> 3) << 3) + (((txb_origin_y) >> 3) << 3) * cand_bf->rec_coeff.u_stride) >> 1;
                const std::uint32_t cr_tu_chroma_origin_index =
                    ((((txb_origin_x) >> 3) << 3) + (((txb_origin_y) >> 3) << 3) * cand_bf->rec_coeff.v_stride) >> 1;
                if (ctx->blk_u_has_coeff & (1 << txb_itr)) {
                    flInvTransformRecon(ctx, reinterpret_cast<const std::int32_t*>(cand_bf->rec_coeff.u_buf),
                                        txb_1d_offset_uv, cand_bf->pred.u_buf, cb_tu_chroma_origin_index,
                                        cand_bf->pred.u_stride, recon_buffer.u_buf, rec_cb_offset,
                                        recon_buffer.u_stride, hbd, tx_size_uv,
                                        static_cast<entropy::TxType>(cand_bf->transform_type_uv),
                                        cand_bf->eob_u[txb_itr], 1 /* PLANE_TYPE_UV */);
                } else {
                    pictureCopyCb(cand_bf->pred, cb_tu_chroma_origin_index, recon_buffer, rec_cb_offset,
                                  chroma_txb_width, chroma_txb_height, hbd);
                }

                if (ctx->blk_v_has_coeff & (1 << txb_itr)) {
                    flInvTransformRecon(ctx, reinterpret_cast<const std::int32_t*>(cand_bf->rec_coeff.v_buf),
                                        txb_1d_offset_uv, cand_bf->pred.v_buf, cr_tu_chroma_origin_index,
                                        cand_bf->pred.v_stride, recon_buffer.v_buf, rec_cr_offset,
                                        recon_buffer.v_stride, hbd, tx_size_uv,
                                        static_cast<entropy::TxType>(cand_bf->transform_type_uv),
                                        cand_bf->eob_v[txb_itr], 1 /* PLANE_TYPE_UV */);
                } else {
                    pictureCopyCr(cand_bf->pred, cr_tu_chroma_origin_index, recon_buffer, rec_cr_offset,
                                  chroma_txb_width, chroma_txb_height, hbd);
                }

                txb_1d_offset_uv += chroma_txb_width * chroma_txb_height;
            }
        }
        txb_1d_offset += static_cast<std::uint32_t>(txb_width * (txb_height << ctx->mds_subres_step));
        ++txb_itr;
    } while (txb_itr < tu_total_count);
}

// ===========================================================================
// P3-4: the full_loop_core single-DCT path (product_coding_loop.c:5520-:5845
// perform_dct_dct_tx, :6772-:6962 full_loop_core, full_loop.c:2033-:2497
// svt_aom_full_loop_uv). Reached gates (named): TXS/TXT off (single DCT_DCT at
// the max tx size), no CFL (cfl_ctrls.enabled = 0), no chroma detector
// (chroma_detector_level = 0), no WM/OBMC motion-mode refinement
// (opt_non_translation_motion_mode folds out), update_skip_ctx_dc_sign_ctx =
// 0 (the full_loop_luma_dc_sign_level_coeff_na surface is not carried; the
// luma/cb/cr txb-skip and dc-sign contexts are pre-set inputs), ac_bias = 0
// (get_svt_psy_full_dist is not ported), tune_ssim_level = 0 (the SSIM
// distortion arm is not ported).
// ===========================================================================

namespace {

// definitions.h:775 MdStage.
constexpr std::uint8_t kFlMdStage1 = 1;
constexpr std::uint8_t kFlMdStage3 = 3;
constexpr std::uint8_t kFlTxModeSelect = 1;  // definitions.h TxMode TX_MODE_SELECT
// definitions.h:2045-2050 TxCoeffShape.
constexpr int kFlDefaultShape = 0;
constexpr int kN4Shape = 2;

// definitions.h:547 RIGHT_SIGNED_SHIFT: a negative shift count means a left
// shift. av1_get_tx_scale is 2 for TX_64X64, so (MAX_TX_SCALE - scale) * 2 is
// -2 there and a plain >>= would be undefined (and zero out the distortion).
inline std::uint64_t rightSignedShift(std::uint64_t value, int shift) {
    return shift < 0 ? (value << (-shift)) : (value >> shift);
}
// definitions.h:674-681 COMPONENT_TYPE.
constexpr int kFlComponentLuma = 0;
constexpr int kFlComponentChroma = 1;
constexpr int kFlComponentChromaCb = 2;
constexpr int kFlComponentChromaCr = 3;
// inv_transforms.h:28.
constexpr int kFlMaxTxScale = 1;

// ac_bias.c:197-:213 get_effective_ac_bias (static INLINE in the reference;
// exported here for the full-loop rows and the P3-4 replay).
double getEffectiveAcBias(double ac_bias, bool is_islice, std::uint8_t temporal_layer_index) {
    if (is_islice) {
        return ac_bias * 0.3;
    }
    switch (temporal_layer_index) {
    case 0: return ac_bias * 0.6;
    case 1: return ac_bias * 0.8;
    case 2: return ac_bias * 0.9;
    default: return ac_bias;
    }
}

// full_loop.c:1793-:1820 skip_chroma_rate_est.
bool skipChromaRateEst(const FlCtx* ctx, const MdCandBf* cand_bf, int component_type, std::uint32_t tx_width_uv,
                       std::uint32_t tx_height_uv, std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits) {
    if (!(ctx->coeffRateEstLvl >= 2 || ctx->coeffRateEstLvl == 0)) {
        return false;
    }
    const std::uint64_t th = ((std::uint64_t)tx_width_uv * tx_height_uv) >> 6;
    if (component_type == kFlComponentChroma || component_type == kFlComponentChromaCb) {
        if (cand_bf->eob_u[0] < th) {
            *cb_coeff_bits = cand_bf->eob_u[0] ? (3000 + (std::uint64_t)cand_bf->eob_u[0] * 500) : 0;
        } else if (ctx->coeffRateEstLvl == 0) {
            *cb_coeff_bits = cand_bf->eob_u[0] ? (1500 + (std::uint64_t)cand_bf->eob_u[0] * 50) : 0;
        } else {
            return false;
        }
    }
    if (component_type == kFlComponentChroma || component_type == kFlComponentChromaCr) {
        if (cand_bf->eob_v[0] < th) {
            *cr_coeff_bits = cand_bf->eob_v[0] ? (3000 + (std::uint64_t)cand_bf->eob_v[0] * 500) : 0;
        } else if (ctx->coeffRateEstLvl == 0) {
            *cr_coeff_bits = cand_bf->eob_v[0] ? (1500 + (std::uint64_t)cand_bf->eob_v[0] * 50) : 0;
        } else {
            return false;
        }
    }
    return true;
}

// The TxbEstimateCtx projection of the full-loop carrier (svt_aom_txb_estimate_coeff_bits
// reads ctx->md_rate_est_ctx / mds_subres_step / mds_fast_coeff_est_level /
// md_levels_buf / md_coeff_contexts / the six txb-skip + dc-sign contexts /
// frm_hdr.reduced_tx_set / the candidate mode + filter-intra mode).
l16_rdo::TxbEstimateCtx flTxbEstimateCtx(const FlCtx* ctx, const MdCandBf* cand_bf) {
    l16_rdo::TxbEstimateCtx tc{};
    tc.me = ctx->mdRateEstCtx;
    tc.mdsSubresStep = ctx->mds_subres_step;
    tc.mdsFastCoeffEstLevel = ctx->mds_fast_coeff_est_level;
    tc.levelsBuf = ctx->mdLevelsBuf;
    tc.coeffContexts = ctx->mdCoeffContexts;
    tc.lumaMode = static_cast<std::int32_t>(cand_bf->cand->mode);
    tc.filterIntraMode = cand_bf->cand->filter_intra_mode;
    tc.isInter = isInterMode(cand_bf->cand->mode) || cand_bf->cand->use_intrabc != 0;
    tc.reducedTxSet = ctx->reducedTxSet != 0;
    tc.lumaTxbSkipCtx = ctx->lumaTxbSkipContext;
    tc.cbTxbSkipCtx = ctx->cbTxbSkipContext;
    tc.crTxbSkipCtx = ctx->crTxbSkipContext;
    tc.lumaDcSignCtx = ctx->lumaDcSignContext;
    tc.cbDcSignCtx = ctx->cbDcSignContext;
    tc.crDcSignCtx = ctx->crDcSignContext;
    tc.allowUpdateCdf = 0;
    tc.fc = nullptr;
    tc.fcSyntax = nullptr;
    return tc;
}

// The FullCostCand projection of the carried candidate state.
l16_rdo::FullCostCand flFullCostCand(const MdCandBf* cand_bf) {
    const MdCand* cand = cand_bf->cand;
    l16_rdo::FullCostCand c{};
    c.mode = static_cast<std::int32_t>(cand->mode);
    c.txDepth = cand->tx_depth;
    c.refFrame[0] = cand->ref_frame[0];
    c.refFrame[1] = cand->ref_frame[1];
    c.useIntrabc = cand->use_intrabc;
    c.skipMode = cand->skip_mode;
    c.skipModeAllowed = cand->skip_mode_allowed;
    for (int i = 0; i < 16; ++i) c.transformType[i] = cand_bf->transform_type[i];
    c.transformTypeUv = cand_bf->transform_type_uv;
    c.fastLumaRate = cand_bf->fast_luma_rate;
    c.fastChromaRate = cand_bf->fast_chroma_rate;
    c.blockHasCoeff = cand_bf->block_has_coeff;
    c.yHasCoeff = cand_bf->y_has_coeff;
    c.uHasCoeff = cand_bf->u_has_coeff;
    c.vHasCoeff = cand_bf->v_has_coeff;
    c.cntNzCoeff = cand_bf->cnt_nz_coeff;
    for (int i = 0; i < 16; ++i) {
        c.quantDcY[i] = cand_bf->quant_dc_y[i];
        c.eobY[i] = cand_bf->eob_y[i];
    }
    for (int i = 0; i < 4; ++i) {
        c.quantDcU[i] = cand_bf->quant_dc_u[i];
        c.quantDcV[i] = cand_bf->quant_dc_v[i];
        c.eobU[i] = cand_bf->eob_u[i];
        c.eobV[i] = cand_bf->eob_v[i];
    }
    return c;
}

// Write the fullCost-adopted state back onto the candidate / buffer.
void flWriteBackCostCand(MdCandBf* cand_bf, const l16_rdo::FullCostCand& c) {
    MdCand* cand = cand_bf->cand;
    cand->skip_mode = c.skipMode;
    cand->tx_depth = static_cast<std::uint8_t>(c.txDepth);
    for (int i = 0; i < 16; ++i) cand_bf->transform_type[i] = static_cast<std::uint8_t>(c.transformType[i]);
    cand_bf->transform_type_uv = static_cast<std::uint8_t>(c.transformTypeUv);
    cand_bf->block_has_coeff = c.blockHasCoeff;
    cand_bf->y_has_coeff = c.yHasCoeff;
    cand_bf->u_has_coeff = c.uHasCoeff;
    cand_bf->v_has_coeff = c.vHasCoeff;
    cand_bf->cnt_nz_coeff = c.cntNzCoeff;
    for (int i = 0; i < 16; ++i) {
        cand_bf->quant_dc_y[i] = c.quantDcY[i];
        cand_bf->eob_y[i] = c.eobY[i];
    }
    for (int i = 0; i < 4; ++i) {
        cand_bf->quant_dc_u[i] = c.quantDcU[i];
        cand_bf->quant_dc_v[i] = c.quantDcV[i];
        cand_bf->eob_u[i] = c.eobU[i];
        cand_bf->eob_v[i] = c.eobV[i];
    }
}

// The real estimate-transform leaf: the landed l3 forward transform
// (transforms::estimateTransformN2, the a2a adapter's primitive). N4/ONLY_DC
// pf shapes are the P3-6/rate-control surface; the single-DCT path's
// pf_shape folds to DEFAULT_SHAPE.
void flRealEstimateTransform(void* user, const std::int16_t* residual, std::uint32_t residual_stride,
                             std::int32_t* coeff, int tx_size, int bit_depth, int tx_type, int plane_type,
                             int pf_shape, std::uint64_t* three_quad_energy) {
    (void)user;
    (void)pf_shape;
    transforms::estimateTransformN2(residual, residual_stride, coeff, 0, static_cast<transforms::TxSize>(tx_size),
                                    three_quad_energy, bit_depth, static_cast<transforms::TxType>(tx_type),
                                    plane_type);
}

// The real quantize/inverse-quantize leaf: the landed l16_rdo::quantizeInvQuantize.
// The quant rows come from the caller's QuantTableBases (P3-7 owns the ported
// build_quantizer); the no-qmatrix, no-delta-q, no-segmentation, no-rdoq,
// no-shaving fold is the full-loop path's configuration.
std::uint8_t flRealQuantizeInvQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant_coeff,
                                       std::int32_t* recon_coeff, std::uint32_t qindex, std::int32_t seg_qp,
                                       int tx_size, std::uint16_t* eob, int component_type, int bit_depth,
                                       int tx_type, std::int16_t txb_skip_context, std::int16_t dc_sign_context,
                                       int pred_mode, std::uint32_t lambda, bool is_encode_pass) {
    const l16_rdo::QuantInvQuantCarrier* c =
        reinterpret_cast<const l16_rdo::QuantInvQuantCarrier*>(user);
    assert(c != nullptr && "P3-4: the real quantize leaf needs a QuantInvQuantCarrier");
    return l16_rdo::quantizeInvQuantize(coeff, quant_coeff, recon_coeff, qindex, seg_qp, tx_size, eob,
                                        component_type, bit_depth, tx_type, txb_skip_context, dc_sign_context,
                                        pred_mode, lambda, is_encode_pass, *c);
}

// The real inverse-transform recon leaf: invTransformReconWrapper (the landed
// A4C S10 wrapper over l3's inverse transform).
void flRealInvTransformRecon(void* user, const std::int32_t* rec_coeff, std::uint32_t coeff_offset,
                             std::uint8_t* pred_buffer, std::uint32_t pred_offset, std::uint32_t pred_stride,
                             std::uint8_t* rec_buffer, std::uint32_t rec_offset, std::uint32_t rec_stride, bool hbd,
                             int tx_size, int tx_type, int plane_type, std::uint32_t eob) {
    (void)user;
    (void)plane_type;
    invTransformReconWrapper(rec_coeff, coeff_offset, pred_buffer, pred_offset, pred_stride, rec_buffer, rec_offset,
                             rec_stride, hbd, static_cast<entropy::TxSize>(tx_size),
                             static_cast<entropy::TxType>(tx_type), eob, false);
}

}  // namespace

// bindRealFullLoopLeaves: the production bindings of the three leaf seams.
void bindRealFullLoopLeaves(FlCtx* ctx, const void* quantCarrier) {
    ctx->fullLoopLeafUser = const_cast<void*>(quantCarrier);
    ctx->fullLoopLeaves.estimateTransformFn = &flRealEstimateTransform;
    ctx->fullLoopLeaves.quantizeInvQuantizeFn = &flRealQuantizeInvQuantize;
    ctx->fullLoopLeaves.invTransformReconFn = &flRealInvTransformRecon;
}

// product_coding_loop.c:4059-:4071 get_end_tx_depth.
std::uint8_t getEndTxDepth(entropy::BlockSize bsize) {
    switch (bsize) {
        case entropy::BLOCK_64X64:
        case entropy::BLOCK_32X32:
        case entropy::BLOCK_16X16:
        case entropy::BLOCK_64X32:
        case entropy::BLOCK_32X64:
        case entropy::BLOCK_16X32:
        case entropy::BLOCK_32X16:
        case entropy::BLOCK_16X8:
        case entropy::BLOCK_8X16:
        case entropy::BLOCK_64X16:
        case entropy::BLOCK_16X64:
        case entropy::BLOCK_32X8:
        case entropy::BLOCK_8X32:
        case entropy::BLOCK_16X4:
        case entropy::BLOCK_4X16:
            return 2;
        case entropy::BLOCK_8X8:
            return 1;
        default:
            // TX_4X4 blocks and the 128x* superblocks stay at depth 0.
            return 0;
    }
}

// product_coding_loop.c:4475-:4503 search_dct_dct_only.
bool searchDctDctOnly(const FlCtx& ctx, const MdCandBf& cand_bf, std::uint8_t tx_depth, std::uint8_t is_inter) {
    if (!ctx.mds_do_txt) {
        return true;
    }
    if (ctx.mdStage == kFlMdStage3 && ctx.useTxShortcutsMds3) {
        return true;
    } else if (ctx.txShortcutBypassTxTh && ctx.mdStage == kFlMdStage3 && ctx.performMds1 &&
               !cand_bf.block_has_coeff &&
               ((cand_bf.luma_fast_dist * ctx.txShortcutBypassTxTh) <
                static_cast<std::uint32_t>(ctx.geom.bheight * ctx.geom.bwidth * ctx.qp_index))) {
        return true;
    }
    const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx.geom.bsize)];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    if (tx_height > 32 || tx_width > 32 ||
        l16_rdo::getExtTxTypes(static_cast<int>(tx_size), is_inter ? 1 : 0, ctx.reducedTxSet ? 1 : 0) == 1 ||
        l16_rdo::getExtTxSet(static_cast<int>(tx_size), is_inter ? 1 : 0, ctx.reducedTxSet ? 1 : 0) == 0) {
        return true;
    }
    return false;
}

// product_coding_loop.c:6635-:6674 get_start_end_tx_depth (all arms).
void getStartEndTxDepth(FlCtx* ctx, MdCandBf* cand_bf, std::uint8_t* start_tx_depth, std::uint8_t* end_tx_depth) {
    const MdCand* cand = cand_bf->cand;
    if (ctx->txsEnabled == 0) {
        *start_tx_depth = *end_tx_depth = 0;
    } else if (!ctx->mds_do_txs) {
        *start_tx_depth = *end_tx_depth = cand->tx_depth;
    } else {
        *start_tx_depth = 0;
        // end_tx_depth is set to zero for blocks past the picture boundaries.
        if ((static_cast<std::uint32_t>(ctx->blk_org_x) + ctx->geom.bwidth <= ctx->alignedWidth &&
             static_cast<std::uint32_t>(ctx->blk_org_y) + ctx->geom.bheight <= ctx->alignedHeight)) {
            *end_tx_depth = getEndTxDepth(ctx->geom.bsize);
        } else {
            *end_tx_depth = 0;
        }
    }
    if (ctx->performMds1 && ctx->mdStage == kFlMdStage3 && ctx->txShortcutBypassTxTh && !cand_bf->block_has_coeff &&
        ((cand_bf->luma_fast_dist * ctx->txShortcutBypassTxTh) <
         static_cast<std::uint32_t>(ctx->geom.bheight * ctx->geom.bwidth * ctx->qp_index))) {
        *start_tx_depth = 0;
        *end_tx_depth = 0;
    }
    const int class_max =
        isIntraMode(cand->mode)
            ? (ctx->shape == 0 /* PART_N */ ? ctx->txsIntraClassMaxDepthSq : ctx->txsIntraClassMaxDepthNsq)
            : (ctx->shape == 0 /* PART_N */ ? ctx->txsInterClassMaxDepthSq : ctx->txsInterClassMaxDepthNsq);
    *end_tx_depth = static_cast<std::uint8_t>(std::min<int>(*end_tx_depth, class_max));
    // Force the use of TX_4X4 for 8x8 block(s).
    if (ctx->mimicOnlyTx4x4 && ctx->geom.sq_size == 8) {
        *start_tx_depth = *end_tx_depth = 1;
    }
}

// The FullCostCtx projection of the full-loop carrier: shared by
// fullLoopCore's fullCost call and perform_tx_partitioning's tx-size-bits
// calls (svt_aom_get_tx_size_bits). The txfm-context neighbour array is
// read the reference way (top_ptr = top_array + (blk_org_x >> 2),
// left_ptr likewise) when the carrier binds one.
l16_rdo::FullCostCtx flFullCostCtx(const FlCtx* ctx) {
    l16_rdo::FullCostCtx fc{};
    fc.me = ctx->mdRateEstCtx;
    fc.txMode = ctx->txMode;
    fc.skipCoeffCtx = ctx->skipCoeffCtx;
    fc.skipModeCtx = ctx->skipModeCtx;
    fc.tuneSsimLevel = ctx->tuneSsimLevel;
    fc.shutFastRate = ctx->shut_fast_rate;
    fc.blkSkipDecision = ctx->blkSkipDecision;
    fc.bsize = static_cast<std::int32_t>(ctx->geom.bsize);
    fc.bwidth = static_cast<std::int32_t>(ctx->geom.bwidth);
    fc.bheight = static_cast<std::int32_t>(ctx->geom.bheight);
    fc.blkOrgX = ctx->blk_org_x;
    fc.blkOrgY = ctx->blk_org_y;
    fc.upAvailable = ctx->xdUpAvailable;
    fc.leftAvailable = ctx->xdLeftAvailable;
    fc.aboveBsize = ctx->xdAboveBsize;
    fc.leftBsize = ctx->xdLeftBsize;
    fc.aboveInter = ctx->xdAboveInter;
    fc.leftInter = ctx->xdLeftInter;
    fc.mbToRightEdge = ctx->xdMbToRightEdge;
    fc.mbToBottomEdge = ctx->xdMbToBottomEdge;
    fc.txfmAbovePtr = ctx->txfmContextArray != nullptr
        ? naTopPtr(ctx->txfmContextArray, static_cast<std::uint32_t>(ctx->blk_org_x))
        : nullptr;
    fc.txfmLeftPtr = ctx->txfmContextArray != nullptr
        ? naLeftPtr(ctx->txfmContextArray, static_cast<std::uint32_t>(ctx->blk_org_y))
        : nullptr;
    fc.aboveTxfmCtx = ctx->aboveTxfmContext;
    fc.leftTxfmCtx = ctx->leftTxfmContext;
    return fc;
}

// product_coding_loop.c:5039-:5146 init_tx_cand_bf. The depth-1/2 candidate
// buffers are bound on the carrier; the candidate struct (+ the bf's
// transform-type mirrors) and block_has_coeff are copied, and for inter the
// pred/residual block planes. luma_fast_dist is NOT copied by the reference
// (the depth scratch keeps its own value), so it is not copied here either.
void initTxCandBf(MdCandBf* cand_bf, FlCtx* ctx, std::uint8_t tx_depth, std::uint8_t is_inter) {
    MdCandBf* dst = (tx_depth == 1) ? ctx->cand_bf_tx_depth_1 : ctx->cand_bf_tx_depth_2;
    assert(dst != nullptr && dst->cand != nullptr &&
           "P3-6 named gate: perform_tx_partitioning needs ctx->cand_bf_tx_depth_1/2 bound");
    *dst->cand = *cand_bf->cand;
    std::memcpy(dst->transform_type, cand_bf->transform_type, sizeof(dst->transform_type));
    dst->transform_type_uv = cand_bf->transform_type_uv;
    dst->block_has_coeff = cand_bf->block_has_coeff;
    if (is_inter) {
        const int bw = static_cast<int>(ctx->geom.bwidth);
        const int bh = static_cast<int>(ctx->geom.bheight);
        for (int i = 0; i < bh; ++i) {
            std::memcpy(dst->pred.buf + i * dst->pred.stride, cand_bf->pred.buf + i * cand_bf->pred.stride,
                        static_cast<std::size_t>(bw));
            // residual is an int16 plane: the stride is in elements, so the
            // byte row offset is 2 * stride (the reference advances int16_t*).
            std::memcpy(dst->residual.buf + i * (dst->residual.stride << 1),
                        cand_bf->residual.buf + i * (cand_bf->residual.stride << 1),
                        static_cast<std::size_t>(bw << 1));
        }
    }
}

// product_coding_loop.c:5148-:5220 update_tx_cand_bf. Mirrors the reference
// copies except for the reference's 64-byte quant_dc.y memcpy (an over-copy of
// the 16-byte uint8 y[] into u[]/v[]/eob.y[]); only the luma quant_dc.y[16]
// is copied here. The over-copied u/v entries are overwritten by the chroma
// loop before any read and eob.y is re-copied right after, so the two are
// observationally identical (named deviation).
void updateTxCandBf(MdCandBf* cand_bf, FlCtx* ctx, std::uint8_t best_tx_depth) {
    MdCandBf* src = (best_tx_depth == 1) ? ctx->cand_bf_tx_depth_1 : ctx->cand_bf_tx_depth_2;
    assert(src != nullptr && src->cand != nullptr &&
           "P3-6 named gate: perform_tx_partitioning needs ctx->cand_bf_tx_depth_1/2 bound");
    *cand_bf->cand = *src->cand;
    std::memcpy(cand_bf->eob_y, src->eob_y, sizeof(std::uint16_t) * 16);
    std::memcpy(cand_bf->quant_dc_y, src->quant_dc_y, sizeof(std::uint8_t) * 16);
    std::memcpy(cand_bf->transform_type, src->transform_type, sizeof(cand_bf->transform_type));
    cand_bf->transform_type_uv = src->transform_type_uv;
    cand_bf->y_has_coeff = src->y_has_coeff;
    const int bw = static_cast<int>(ctx->geom.bwidth);
    const int bh = static_cast<int>(ctx->geom.bheight);
    for (int i = 0; i < bh; ++i) {
        std::memcpy(cand_bf->pred.buf + i * cand_bf->pred.stride, src->pred.buf + i * src->pred.stride,
                    static_cast<std::size_t>(bw));
    }
    std::memcpy(cand_bf->rec_coeff.buf, src->rec_coeff.buf, static_cast<std::size_t>(bw * bh) << 2);
    std::memcpy(cand_bf->quant.buf, src->quant.buf, static_cast<std::size_t>(bw * bh) << 2);
    // P4-3c: the reference update_tx_cand_bf leaves cand_bf->recon at the
    // depth-0 trial recon (it never copies recon from the depth-1/2 scratch).
    // The port's full-RD recon contract (dtrace9 recon digests and the carried
    // InterCarriedState.recon planes) is the winner's decode-side recon, so
    // carry the chosen depth's luma recon back here.
    for (int i = 0; i < bh; ++i) {
        std::memcpy(cand_bf->recon.buf + i * cand_bf->recon.stride, src->recon.buf + i * src->recon.stride,
                    static_cast<std::size_t>(bw));
    }
}

// product_coding_loop.c:4214-:4246 copy_txt_data:
// copies the winning tx-type's rec_coeff / quant / recon scratch planes back.
void copyTxtData(FlCtx* ctx, MdCandBf* cand_bf, std::uint32_t txb_origin_index, std::uint8_t best_tx_type,
                 const PicBuf* txtScratchRecCoeff, const PicBuf* txtScratchQuant,
                 const PicBuf* txtScratchRecon) {
    const std::uint8_t tx_depth = ctx->tx_depth;
    const std::uint32_t txb_1d_offset = ctx->txb_1d_offset;
    const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx->geom.bsize)];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    // copy recon_coeff_ptr
    std::memcpy(reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf) + txb_1d_offset,
                reinterpret_cast<std::int32_t*>(txtScratchRecCoeff[best_tx_type].buf) + txb_1d_offset,
                static_cast<std::size_t>(tx_width * tx_height) * sizeof(std::uint32_t));
    // copy quant_coeff_ptr
    std::memcpy(reinterpret_cast<std::int32_t*>(cand_bf->quant.buf) + txb_1d_offset,
                reinterpret_cast<std::int32_t*>(txtScratchQuant[best_tx_type].buf) + txb_1d_offset,
                static_cast<std::size_t>(tx_width * tx_height) * sizeof(std::uint32_t));
    // copy recon_ptr. The reference reads the cand_bf recon's stride for
    // BOTH the source and the destination (verbatim).
    const std::uint8_t* scratchRecon = txtScratchRecon[best_tx_type].buf;
    const std::uint32_t reconStride = cand_bf->recon.stride;
    if (ctx->hbd_md != 0) {
        for (int j = 0; j < tx_height; ++j) {
            std::memcpy(reinterpret_cast<std::uint16_t*>(cand_bf->recon.buf) + txb_origin_index + j * reconStride,
                        reinterpret_cast<const std::uint16_t*>(scratchRecon) + txb_origin_index + j * reconStride,
                        static_cast<std::size_t>(tx_width) * sizeof(std::uint16_t));
        }
    } else {
        for (int j = 0; j < tx_height; ++j) {
            std::memcpy(cand_bf->recon.buf + txb_origin_index + j * reconStride,
                        scratchRecon + txb_origin_index + j * reconStride,
                        static_cast<std::size_t>(tx_width));
        }
    }
}

// product_coding_loop.c:4126-:4210 tx_reset_neighbor_arrays:
// the intra-TXS recon-NA reset copies + the y_dcs PU copy.
void txResetNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, bool is_inter, std::uint8_t tx_depth) {
    if (tx_depth) {
        if (!is_inter) {
            if (ctx->hbd_md != 0) {
                if (tx_depth == 2) {
                    copyNeighArr(nas.md_luma_recon_na_16bit, nas.md_tx_depth_2_luma_recon_na_16bit,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth, ctx->geom.bheight,
                                 kNaTopLeftMask);
                    const int org_y = ctx->blk_org_y - ctx->sb_origin_y;
                    copyNeighArr(nas.md_luma_recon_na_16bit, nas.md_tx_depth_2_luma_recon_na_16bit,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth * 2,
                                 std::min(static_cast<int>(ctx->geom.bheight * 2), static_cast<int>(ctx->sbSizeLuma) - org_y),
                                 kNaTopAndLeftOnlyMask);
                } else {
                    copyNeighArr(nas.md_luma_recon_na_16bit, nas.md_tx_depth_1_luma_recon_na_16bit,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth, ctx->geom.bheight,
                                 kNaTopLeftMask);
                    const int org_y = ctx->blk_org_y - ctx->sb_origin_y;
                    copyNeighArr(nas.md_luma_recon_na_16bit, nas.md_tx_depth_1_luma_recon_na_16bit,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth * 2,
                                 std::min(static_cast<int>(ctx->geom.bheight * 2), static_cast<int>(ctx->sbSizeLuma) - org_y),
                                 kNaTopAndLeftOnlyMask);
                }
            } else {
                if (tx_depth == 2) {
                    copyNeighArr(nas.md_luma_recon_na, nas.md_tx_depth_2_luma_recon_na,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth, ctx->geom.bheight,
                                 kNaTopLeftMask);
                    const int org_y = ctx->blk_org_y - ctx->sb_origin_y;
                    copyNeighArr(nas.md_luma_recon_na, nas.md_tx_depth_2_luma_recon_na,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth * 2,
                                 std::min(static_cast<int>(ctx->geom.bheight * 2), static_cast<int>(ctx->sbSizeLuma) - org_y),
                                 kNaTopAndLeftOnlyMask);
                } else {
                    copyNeighArr(nas.md_luma_recon_na, nas.md_tx_depth_1_luma_recon_na,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth, ctx->geom.bheight,
                                 kNaTopLeftMask);
                    const int org_y = ctx->blk_org_y - ctx->sb_origin_y;
                    copyNeighArr(nas.md_luma_recon_na, nas.md_tx_depth_1_luma_recon_na,
                                 ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth * 2,
                                 std::min(static_cast<int>(ctx->geom.bheight * 2), static_cast<int>(ctx->sbSizeLuma) - org_y),
                                 kNaTopAndLeftOnlyMask);
                }
            }
        }
        copyNeighArrPu(nas.md_y_dcs_na, nas.md_tx_depth_1_luma_dc_sign_level_coeff_na,
                       ctx->blk_org_x, ctx->blk_org_y, ctx->geom.bwidth, ctx->geom.bheight,
                       kNaTopAndLeftOnlyMask);
    }
}

// product_coding_loop.c:4095-:4121 tx_update_neighbor_arrays:
// the intra-TXS recon NA write + the dc-sign mode write.
void txUpdateNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, MdCandBf* cand_bf, bool is_inter) {
    if (ctx->tx_depth) {
        const entropy::TxSize tx_size =
            entropy::txDepthToTxSize[ctx->tx_depth][static_cast<int>(ctx->geom.bsize)];
        const int tx_width = entropy::txSizeWide[tx_size];
        const int tx_height = entropy::txSizeHigh[tx_size];
        const auto& tx_org = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][ctx->tx_depth]
                                [ctx->txb_itr];
        if (!is_inter) {
            txSearchUpdateReconSampleNeighborArray(
                ctx->hbd_md != 0 ? ctx->txSearchReconNa16bit : ctx->txSearchReconNa,
                cand_bf->recon.buf, cand_bf->recon.stride, tx_org.x, tx_org.y,
                ctx->blk_org_x + tx_org.x, ctx->blk_org_y + tx_org.y,
                tx_width, tx_height, ctx->hbd_md != 0);
        }
        std::int8_t dc_sign_level_coeff = static_cast<std::int8_t>(cand_bf->quant_dc_y[ctx->txb_itr]);
        neighborArrayUnitModeWritePu(
            nas.md_tx_depth_1_luma_dc_sign_level_coeff_na,
            &dc_sign_level_coeff,
            ctx->blk_org_x + tx_org.x, ctx->blk_org_y + tx_org.y,
            tx_width, tx_height, kNaTopAndLeftOnlyMask);
    }
}

// product_coding_loop.c:3960-:4027 av1_intra_luma_prediction:
// the intra sub-TU neighbor-array assembly (top/left/corner, 8-bit / 16-bit)
// + the prediction seam call.
namespace {
// enc_intra_prediction.h:24-:40: the intra-unit table (13 intra modes;
// mechanically transcribed; the reference reads it as svt_aom_intra_unit).
struct IntraUnitSize { std::uint8_t top; std::uint8_t left; };
const IntraUnitSize kIntraUnit[13] = {
    {1, 1}, {1, 1}, {1, 1}, {2, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 2}, {2, 1}, {1, 1}, {1, 1}, {1, 1}, {2, 2}
};
}  // namespace

void av1IntraLumaPrediction(FlCtx* ctx, MdCandBf* cand_bf) {
    const uint8_t is_inter = 0;  // the intra path
    const auto& tx_org = txOrg[static_cast<int>(ctx->geom.bsize)][is_inter][ctx->tx_depth][ctx->txb_itr];
    const std::uint32_t txb_origin_x = ctx->blk_org_x + tx_org.x;
    const std::uint32_t txb_origin_y = ctx->blk_org_y + tx_org.y;
    const entropy::TxSize tx_size =
        entropy::txDepthToTxSize[ctx->tx_depth][static_cast<int>(ctx->geom.bsize)];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const std::uint32_t sb_size_luma = ctx->sbSizeLuma;
    std::uint8_t top_neigh_array[(64 * 2 + 1) << 1];
    std::uint8_t left_neigh_array[(64 * 2 + 1) << 1];
    const bool is_16bit = ctx->hbd_md != 0;
    const std::uint8_t bit_depth = is_16bit ? 10 : 8;
    const l16_rdo::PredictionMode mode = cand_bf->cand->mode;
    const IntraUnitSize intra_size = cand_bf->cand->angle_delta_y == 0
        ? kIntraUnit[mode]
        : IntraUnitSize{2, 2};
    NeighborArrayUnit* recon_neigh = is_16bit ? ctx->txSearchReconNa16bit : ctx->txSearchReconNa;
    std::uint16_t multipler = 0;
    std::uint16_t cornerByte = 0;
    if (txb_origin_y != 0) {
        std::memcpy(top_neigh_array + ((1ULL << (is_16bit ? 1 : 0))),
                    recon_neigh->top_array + ((txb_origin_x << (is_16bit ? 1 : 0))),
                    (static_cast<std::size_t>(tx_width * intra_size.top) << (is_16bit ? 1 : 0)));
    }
    if (txb_origin_x != 0) {
        multipler = (txb_origin_y % sb_size_luma + tx_height * intra_size.left) > sb_size_luma
            ? 1
            : intra_size.left;
        std::memcpy(left_neigh_array + ((1ULL << (is_16bit ? 1 : 0))),
                    recon_neigh->left_array + ((txb_origin_y << (is_16bit ? 1 : 0))),
                    (static_cast<std::size_t>(tx_height * multipler) << (is_16bit ? 1 : 0)));
    }
    if (txb_origin_y != 0 && txb_origin_x != 0) {
        const std::uint32_t tl_offset = recon_neigh->left_array_size + txb_origin_x - txb_origin_y;
        if (is_16bit) {
            std::uint16_t* top_hbd = reinterpret_cast<std::uint16_t*>(top_neigh_array);
            std::uint16_t* left_hbd = reinterpret_cast<std::uint16_t*>(left_neigh_array);
            top_hbd[0] = left_hbd[0] = reinterpret_cast<const std::uint16_t*>(recon_neigh->top_left_array)[tl_offset];
            cornerByte = top_hbd[0];
        } else {
            top_neigh_array[0] = left_neigh_array[0] = recon_neigh->top_left_array[tl_offset];
            cornerByte = top_neigh_array[0];
        }
    }
    if (ctx->intraLumaPredictionFn) {
        IntraLumaPredictionArgs args{};
        args.bsize = ctx->geom.bsize;
        args.tx_size = tx_size;
        args.mode = mode;
        args.angle_delta = cand_bf->cand->angle_delta_y;
        args.use_palette = (cand_bf->cand->palette_colors != nullptr && cand_bf->cand->palette_size[0] > 0) ? 1 : 0;
        args.filter_intra_mode = cand_bf->cand->filter_intra_mode;
        args.top_neigh = top_neigh_array + ((1ULL << (is_16bit ? 1 : 0)));
        args.left_neigh = left_neigh_array + ((1ULL << (is_16bit ? 1 : 0)));
        args.top_neigh_bytes = (static_cast<std::uint32_t>(tx_width * intra_size.top) << (is_16bit ? 1 : 0));
        args.left_neigh_bytes = (static_cast<std::uint32_t>(tx_height * multipler) << (is_16bit ? 1 : 0));
        args.pred = cand_bf->pred.buf;
        args.predStride = cand_bf->pred.stride;
        args.dstOffsetX = tx_org.x >> 2;
        args.dstOffsetY = tx_org.y >> 2;
        args.shape = ctx->shape;
        args.txbOriginX = tx_org.x;
        args.txbOriginY = tx_org.y;
        args.bitDepth = bit_depth;
        args.cornerByte = cornerByte;
        ctx->intraLumaPredictionFn(*ctx, *cand_bf, args);
    }
}

// product_coding_loop.c:4073-:4090 tx_initialize_neighbor_arrays:
// sets the recon NA (8-bit / 16-bit) for the intra path from the
// tx_depth-matched pcs array (2/1/0), and the full_loop_luma_dc_sign_level_coeff_na.
void txInitializeNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, bool is_inter) {
    if (!is_inter) {
        if (ctx->hbd_md != 0) {
            ctx->txSearchReconNa16bit = ctx->tx_depth == 2
                ? nas.md_tx_depth_2_luma_recon_na_16bit
                : ctx->tx_depth == 1 ? nas.md_tx_depth_1_luma_recon_na_16bit
                                      : nas.md_luma_recon_na_16bit;
        } else {
            ctx->txSearchReconNa = ctx->tx_depth == 2
                ? nas.md_tx_depth_2_luma_recon_na
                : ctx->tx_depth == 1 ? nas.md_tx_depth_1_luma_recon_na
                                      : nas.md_luma_recon_na;
        }
    }
    ctx->fullLoopLumaDcSignNa = (ctx->tx_depth)
        ? nas.md_tx_depth_1_luma_dc_sign_level_coeff_na
        : nas.md_y_dcs_na;
}

// product_coding_loop.c:4027-:4050 tx_search_update_recon_sample_neighbor_array:
// the intra-TXS recon neighbour-array write (the sample write's hbd twin).
void txSearchUpdateReconSampleNeighborArray(NeighborArrayUnit* na, const std::uint8_t* recon,
                                            std::uint32_t reconStride, std::uint32_t txbOriginX,
                                            std::uint32_t txbOriginY, std::uint32_t inputOriginX,
                                            std::uint32_t inputOriginY, std::uint32_t width,
                                            std::uint32_t height, bool hbd) {
    if (hbd) {
        neighborArrayUnit16bitSampleWrite(na, reinterpret_cast<const std::uint16_t*>(recon), reconStride,
                                          txbOriginX, txbOriginY, inputOriginX, inputOriginY, width, height,
                                          kNaFullMask);
    } else {
        neighborArrayUnitSampleWrite(na, recon, reconStride, txbOriginX, txbOriginY, inputOriginX, inputOriginY,
                                     width, height, kNaFullMask);
    }
}

namespace {

// definitions.h:1056-1059 tx_type_group (INVALID_TX_TYPE == 16; the enum
// values are the reference's definitions.h:1031-1047 order).
const std::int32_t kTxTypeGroup[6][16] = {
    {0, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},   // DCT_DCT
    {10, 11, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},  // V_DCT, H_DCT
    {3, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},   // ADST_ADST
    {1, 2, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},    // ADST_DCT, DCT_ADST
    {6, 9, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},    // FLIPADST_FLIPADST, IDTX
    {4, 5, 7, 8, 12, 13, 14, 15, 16, 16, 16, 16, 16, 16, 16, 16},      // FLIPADST_DCT, DCT_FLIPADST,
                                                                        // ADST_FLIPADST, FLIPADST_ADST,
                                                                        // V_ADST, H_ADST, V_FLIPADST,
                                                                        // H_FLIPADST
};

// product_coding_loop.c:4246-:4266 get_tx_type_group.
std::uint8_t getTxTypeGroup(const FlCtx& ctx, const MdCandBf& cand_bf, bool only_dct_dct) {
    int tx_group = 1;
    if (!only_dct_dct) {
        const entropy::TxSize tx_size = entropy::txDepthToTxSize[ctx.tx_depth][static_cast<int>(ctx.geom.bsize)];
        const int tx_width = entropy::txSizeWide[tx_size];
        const int tx_height = entropy::txSizeHigh[tx_size];
        if (isIntraMode(cand_bf.cand->mode)) {
            tx_group = (tx_width < 16 || tx_height < 16) ? ctx.txtGroupIntraLt16x16 : ctx.txtGroupIntraGtEq16x16;
        } else {
            tx_group = (tx_width < 16 || tx_height < 16) ? ctx.txtGroupInterLt16x16 : ctx.txtGroupInterGtEq16x16;
        }
    }
    if (ctx.tx_depth == 1) {
        tx_group = std::max(tx_group - ctx.txsDepth1TxtGroupOffset, 1);
    } else if (ctx.tx_depth == 2) {
        tx_group = std::max(tx_group - ctx.txsDepth2TxtGroupOffset, 1);
    }
    return static_cast<std::uint8_t>(tx_group);
}

// product_coding_loop.c:4534-:5037 tx_type_search. P3-6d: the full tx-type
// loop is ported. The pinned ENC_MR build sets reduced_tx_set = 1 and
// tuneSsimLevel = 0 / acBias = 0.0; under reduced_tx_set = 1 the inter
// ext-tx set is DCT_IDTX (get_ext_tx_set_type), so av1_ext_tx_used admits
// exactly DCT_DCT (group 0) and IDTX (group 4) and the remaining groups are
// filtered out by the ext-tx-used check. The per-tx-type scratch planes
// (txtQuant/txtRecCoeff/txtRecon) are the reference's
// quant_coeff_ptr[tx_type] / recon_coeff_ptr[tx_type] / recon_ptr[tx_type].
// Dead in the pinned build: the ac_bias/psy joins (effective_ac_bias == 0.0),
// the tune_ssim passes (tuneSsimLevel == 0) and the update_skip_ctx_dc_sign_ctx
// arm (updateSkipCtxDcSignCtx == 0) - documented no-ops, not ports of dead
// code.
void txTypeSearch(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint8_t tx_search_skip_flag,
                  std::uint32_t qindex, std::uint64_t* y_coeff_bits, std::uint64_t y_full_distortion[2][2]) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    const entropy::TxSize tx_size_original =
        entropy::txDepthToTxSize[ctx->tx_depth][static_cast<int>(ctx->geom.bsize)];
    entropy::TxSize tx_size = tx_size_original;
    const int txbwidth = entropy::txSizeWide[tx_size_original];
    const int txbheight_original = entropy::txSizeHigh[tx_size_original];
    const int txbheight = txbheight_original >> ctx->mds_subres_step;
    // Do not turn ON TXT search beyond this point (product_coding_loop.c:4554).
    const bool only_dct_dct = searchDctDctOnly(*ctx, *cand_bf, ctx->tx_depth, is_inter ? 1 : 0) ||
                              tx_search_skip_flag != 0;
    const std::int32_t tx_set_type =
        l16_rdo::getExtTxSetType(static_cast<int>(tx_size_original), is_inter ? 1 : 0, ctx->reducedTxSet ? 1 : 0);
    // effective_ac_bias: the pinned build forces acBias == 0.0
    // (inter_decision.cpp:2199; ac_bias.c:197-:211 scales 0.0 to 0.0), so the
    // reference's psy-distortion joins (product_coding_loop.c:4777-:4789,
    // :4799-:4811) never fire. Documented no-op - not a port of dead code.
    const double effective_ac_bias =
        getEffectiveAcBias(ctx->acBias, ctx->acBiasIsISlice != 0, ctx->acBiasTemporalLayerIndex);
    (void)effective_ac_bias;
    // tuneSsimLevel: the pinned build forces tuneSsimLevel == 0 (inter_decision.cpp:2202;
    // tune = 0, TUNE_VQ), so the reference's SSIM passes (product_coding_loop.c:4641-:4645,
    // product_coding_loop.c:4911-:4958, :4964-:5011) never fire. Documented no-op - not a port of dead code.
    if (ctx->mds_subres_step == 2) {
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_64X16;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_32X8;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_16X4;
        } else {
            assert(0);
        }
    } else if (ctx->mds_subres_step == 1) {
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_64X32;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_32X16;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_16X8;
        } else if (tx_size == entropy::TX_8X8) {
            tx_size = entropy::TX_8X4;
        } else {
            assert(0);
        }
    }
    int pf_shape = ctx->pfShape;
    if (ctx->mdStage == kFlMdStage3 && ctx->useTxShortcutsMds3) {
        pf_shape = kN4Shape;
    } else if (ctx->txShortcutApplyPfOnCoeffs && ctx->mdStage == kFlMdStage3 && ctx->performMds1) {
        std::uint8_t use_pfn4_cond = 0;
        const std::uint16_t th = static_cast<std::uint16_t>((txbwidth >> 4) * (txbheight_original >> 4));
        use_pfn4_cond = (cand_bf->cnt_nz_coeff < th) || !cand_bf->block_has_coeff ? 1 : 0;
        if (use_pfn4_cond) {
            pf_shape = kN4Shape;
        }
    }
    const std::uint16_t txb_origin_x =
        static_cast<std::uint16_t>(txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][ctx->tx_depth]
                                        [ctx->txb_itr].x);
    const std::uint16_t txb_origin_y =
        static_cast<std::uint16_t>(txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][ctx->tx_depth]
                                        [ctx->txb_itr].y);
    const std::uint32_t txb_origin_index = txb_origin_x + (txb_origin_y * cand_bf->residual.stride);
    const std::uint32_t input_txb_origin_index =
        (static_cast<std::uint32_t>(ctx->blk_org_x) + txb_origin_x) +
        ((static_cast<std::uint32_t>(ctx->blk_org_y) + txb_origin_y) * input_pic.stride);
    const std::int32_t cropped_tx_width =
        std::min<std::int32_t>(txbwidth, static_cast<std::int32_t>(ctx->alignedWidth) -
                                              (ctx->blk_org_x + static_cast<std::int32_t>(txb_origin_x)));
    const std::int32_t cropped_tx_height =
        std::min<std::int32_t>(txbheight, static_cast<std::int32_t>(ctx->alignedHeight) -
                                              (ctx->blk_org_y + static_cast<std::int32_t>(txb_origin_y)));
    ctx->lumaTxbSkipContext = 0;
    ctx->lumaDcSignContext = 0;
    // update_skip_ctx_dc_sign_ctx: the pinned build forces it == 0
    // (inter_decision.cpp:2210), so the reference's NA read (product_coding_loop.c:4620-:4632)
    // never fires and the contexts stay 0. Documented no-op - not a port of
    // dead code. The surface (getTxbCtx, naTopPtrPu/naLeftPtrPu,
    // fullLoopLumaDcSignNa) is landed and ready if the pinned build ever
    // enables the flag.
    ctx->threeQuadEnergy = 0;
    std::int32_t* tx_coeff_y = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.buf);
    // Best-tx-type pass state (product_coding_loop.c:4597-:4647).
    std::uint64_t best_cost_tx_search = static_cast<std::uint64_t>(~0ULL);
    std::uint64_t dct_dct_cost = static_cast<std::uint64_t>(~0ULL);
    int best_satd_tx_search = std::numeric_limits<int>::max();
    std::uint16_t satd_early_exit_th = only_dct_dct ? 0
        : is_inter                                 ? ctx->txtSatdEarlyExitThInter
                                                   : ctx->txtSatdEarlyExitThIntra;
    if (ctx->txtSatdThQWeight) {
        std::uint32_t q_weight = 1, q_weight_denom = 1;
        l16_rdo::mode_config::getQpBasedThScalingFactors(ctx->txtQpBasedThScaling != 0, &q_weight, &q_weight_denom,
                                                        ctx->txtQp);
        satd_early_exit_th = static_cast<std::uint16_t>(
            (static_cast<std::uint32_t>(satd_early_exit_th) * q_weight + (q_weight_denom >> 1)) / q_weight_denom);
    }
    // Per-tx-type TXT state (product_coding_loop.c:4633-:4647).
    std::uint16_t eob_txt[16] = {0};
    std::uint8_t quantized_dc_txt[16] = {0};
    std::uint64_t y_txb_coeff_bits_txt[16] = {0};
    std::uint64_t txb_full_distortion_txt[2][16] = {{0}};
    std::int32_t tx_type_candidate[16] = {0};
    int candidate_num = 0;
    std::int32_t best_tx_type = 0;  // DCT_DCT
    const std::uint8_t tx_type_tot_group = getTxTypeGroup(*ctx, *cand_bf, only_dct_dct);
    for (int tx_type_group_idx = 0; tx_type_group_idx < tx_type_tot_group; ++tx_type_group_idx) {
        std::uint32_t best_tx_non_coeff = 64 * 64;
        for (int tx_type_idx = 0; tx_type_idx < 16 /* TX_TYPES */; ++tx_type_idx) {
            const std::int32_t tx_type = kTxTypeGroup[tx_type_group_idx][tx_type_idx];
            if (tx_type == 16 /* INVALID_TX_TYPE */) {
                break;
            }
            if (only_dct_dct && tx_type != 0 /* DCT_DCT */) {
                continue;
            }
            if (tx_type != 0 /* DCT_DCT */) {
                if (l16_rdo::av1ExtTxUsed[tx_set_type][tx_type] == 0) {
                    continue;
                }
                if (ctx->txtRateCostTh) {
                    // av1_txt_rate_est (product_coding_loop.c:4505-:4528).
                    const std::int32_t tx_type_rate = l16_rdo::transformTypeRateEstimation(
                        ctx->mdRateEstCtx, 0 /* allow_update_cdf */, nullptr /* FRAME_CONTEXT */, is_inter,
                        static_cast<std::int32_t>(tx_size), tx_type, ctx->reducedTxSet != 0,
                        static_cast<std::int32_t>(cand->mode), cand->filter_intra_mode);
                    // if rate cost is too high, skip testing TX type
                    if (static_cast<std::uint64_t>(RDCOST(full_lambda, tx_type_rate, 0)) * 1000 >
                        dct_dct_cost * static_cast<std::uint64_t>(ctx->txtRateCostTh)) {
                        continue;
                    }
                }
            }
            // Do not use temporary buffers when TXT is OFF (product_coding_loop.c:4675-:4679).
            std::int32_t* quant_coeff_ptr = (tx_type == 0)
                ? reinterpret_cast<std::int32_t*>(cand_bf->quant.buf)
                : reinterpret_cast<std::int32_t*>(ctx->txtQuant[tx_type].buf);
            std::int32_t* recon_coeff_ptr = (tx_type == 0)
                ? reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf)
                : reinterpret_cast<std::int32_t*>(ctx->txtRecCoeff[tx_type].buf);
            std::uint8_t* recon_ptr = (tx_type == 0) ? cand_bf->recon.buf : ctx->txtRecon[tx_type].buf;
            ctx->threeQuadEnergy = 0;
            if (!tx_search_skip_flag) {
                const std::int16_t* residual_y = reinterpret_cast<const std::int16_t*>(cand_bf->residual.buf);
                ctx->fullLoopLeaves.estimateTransformFn(
                    ctx->fullLoopLeafUser, residual_y + txb_origin_index, cand_bf->residual.stride,
                    tx_coeff_y + ctx->txb_1d_offset, static_cast<int>(tx_size), 8, tx_type, 0 /* PLANE_TYPE_Y */,
                    pf_shape, &ctx->threeQuadEnergy);
                if (satd_early_exit_th) {
                    // svt_aom_satd over the current tx-type coefficients
                    // (product_coding_loop.c:4695-:4709).
                    const int satd =
                        l16_rdo::satd(tx_coeff_y + ctx->txb_1d_offset, txbwidth * txbheight) << ctx->mds_subres_step;
                    if (satd < best_satd_tx_search) {
                        best_satd_tx_search = satd;
                    } else if ((satd - best_satd_tx_search) * 100 >
                               best_satd_tx_search * static_cast<int>(satd_early_exit_th)) {
                        continue;
                    }
                }
                quantized_dc_txt[tx_type] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
                    ctx->fullLoopLeafUser, tx_coeff_y + ctx->txb_1d_offset, quant_coeff_ptr + ctx->txb_1d_offset,
                    recon_coeff_ptr + ctx->txb_1d_offset, qindex, ctx->segQpOffset, static_cast<int>(tx_size),
                    &eob_txt[tx_type], 0 /* COMPONENT_LUMA */, 8, tx_type, ctx->lumaTxbSkipContext,
                    ctx->lumaDcSignContext, static_cast<int>(cand->mode), full_lambda, false);
            }
            const std::uint32_t eob = eob_txt[tx_type];
            const std::uint32_t y_has_coeff = eob > 0;
            // tx_type not equal to DCT_DCT and no coeff is not an acceptable option in AV1.
            if (y_has_coeff == 0 && tx_type != 0 /* DCT_DCT */) {
                continue;
            }
            // Perform inverse TX if using spatial SSE or INTRA and tx_depth > 0
            // (product_coding_loop.c:4737-:4844). Distortion is staged per
            // candidate, then the best type's slots are accumulated below.
            if (ctx->mds_do_spatial_sse || (!is_inter && ctx->tx_depth)) {
                if (y_has_coeff) {
                    ctx->fullLoopLeaves.invTransformReconFn(
                        ctx->fullLoopLeafUser, recon_coeff_ptr, ctx->txb_1d_offset, cand_bf->pred.buf,
                        txb_origin_index, cand_bf->pred.stride, recon_ptr, txb_origin_index, cand_bf->recon.stride,
                        false, static_cast<int>(tx_size_original), tx_type, 0 /* PLANE_TYPE_Y */, eob);
                } else {
                    PicBuf recon_view = cand_bf->recon;
                    recon_view.buf = recon_ptr;
                    pictureCopyY(cand_bf->pred, txb_origin_index, recon_view, txb_origin_index, txbwidth,
                                 txbheight_original, false);
                }
                const std::uint64_t spPred = picops::spatialFullDistortion(
                    input_pic.buf, input_txb_origin_index, input_pic.stride, cand_bf->pred.buf, txb_origin_index,
                    cand_bf->pred.stride, static_cast<std::uint32_t>(cropped_tx_width),
                    static_cast<std::uint32_t>(cropped_tx_height));
                const std::uint64_t spRec = picops::spatialFullDistortion(
                    input_pic.buf, input_txb_origin_index, input_pic.stride, recon_ptr, txb_origin_index,
                    cand_bf->recon.stride, static_cast<std::uint32_t>(cropped_tx_width),
                    static_cast<std::uint32_t>(cropped_tx_height));
                txb_full_distortion_txt[0][tx_type] = spRec << 4;
                txb_full_distortion_txt[1][tx_type] = spPred << 4;
            } else {
                // LUMA DISTORTION (TX domain)
                std::uint32_t bwidth;
                std::uint32_t bheight;
                if (pf_shape && !tx_search_skip_flag) {
                    bwidth = std::max<std::uint32_t>((static_cast<std::uint32_t>(txbwidth) >> pf_shape), 4);
                    bheight = static_cast<std::uint32_t>(txbheight) >> pf_shape;
                } else {
                    bwidth = txbwidth < 64 ? txbwidth : 32;
                    bheight = txbheight < 64 ? txbheight : 32;
                }
                std::uint64_t txb_dist[2] = {0, 0};
                picops::pictureFullDistortion32Single(
                    tx_coeff_y + ctx->txb_1d_offset, recon_coeff_ptr + ctx->txb_1d_offset,
                    txbwidth < 64 ? txbwidth : 32, bwidth, bheight, txb_dist, eob);
                txb_dist[0] += ctx->threeQuadEnergy;
                txb_dist[1] += ctx->threeQuadEnergy;
                const int shift = (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size)]) * 2;
                txb_full_distortion_txt[0][tx_type] = rightSignedShift(txb_dist[0], shift);
                txb_full_distortion_txt[1][tx_type] = rightSignedShift(txb_dist[1], shift);
            }
            txb_full_distortion_txt[0][tx_type] <<= ctx->mds_subres_step;
            txb_full_distortion_txt[1][tx_type] <<= ctx->mds_subres_step;
            // Do not perform rate estimation @ tx_type search if current tx_type
            // dist is higher than best_cost (product_coding_loop.c:4845-:4850).
            const std::uint64_t early_cost = static_cast<std::uint64_t>(
                RDCOST(full_lambda, 0, txb_full_distortion_txt[0][tx_type]));
            if (early_cost > best_cost_tx_search) {
                continue;
            }
            // LUMA-ONLY coefficient bits (product_coding_loop.c:4851-:4878).
            const std::uint32_t th = static_cast<std::uint32_t>((txbwidth * txbheight_original) >> 6);
            std::uint64_t y_txb_coeff_bits = 0;
            if ((ctx->coeffRateEstLvl >= 2 || ctx->coeffRateEstLvl == 0) && (eob < th)) {
                y_txb_coeff_bits = 6000 + static_cast<std::uint64_t>(eob) * 1000;
            } else if (ctx->coeffRateEstLvl == 0) {
                y_txb_coeff_bits = 3000 + static_cast<std::uint64_t>(eob) * 100;
            } else {
                const l16_rdo::TxbEstimateCtx tc = flTxbEstimateCtx(ctx, cand_bf);
                const l16_rdo::TxbCoeffBufs bufs{reinterpret_cast<const std::uint8_t*>(quant_coeff_ptr),
                                                 cand_bf->quant.u_buf, cand_bf->quant.v_buf};
                l16_rdo::TxbEstimateIn in{};
                l16_rdo::TxbEstimateOut out{};
                in.ctx = &tc;
                in.bufs = &bufs;
                in.yOrigin = ctx->txb_1d_offset;
                in.cbOrigin = 0;
                in.yEob = eob;
                in.cbEob = 0;
                in.crEob = 0;
                in.txSize = static_cast<std::int32_t>(tx_size);
                in.txSizeUv = 0;
                in.txType = tx_type;
                in.txTypeUv = 0;
                in.componentType = 0 /* COMPONENT_LUMA */;
                l16_rdo::txbEstimateCoeffBits(in, &out);
                y_txb_coeff_bits = out.y;
            }
            y_txb_coeff_bits_txt[tx_type] = y_txb_coeff_bits;
            tx_type_candidate[candidate_num] = tx_type;
            ++candidate_num;
            const std::uint64_t cost = static_cast<std::uint64_t>(
                RDCOST(full_lambda, y_txb_coeff_bits, txb_full_distortion_txt[0][tx_type]));
            if (cost < best_cost_tx_search) {
                best_cost_tx_search = cost;
                best_tx_type = tx_type;
                best_tx_non_coeff = eob_txt[tx_type];
                if (tx_type == 0 /* DCT_DCT */) {
                    dct_dct_cost = cost;
                }
            }
            // Skip remaining TX types based on absolute cost TH and absolute #
            // of coeffs TH (product_coding_loop.c:4894-:4907; ssim_level <= 1).
            if (!only_dct_dct) {
                const std::uint32_t coeff_th = ctx->txtEarlyExitCoeffTh;
                const std::uint32_t dist_err_unit = ctx->txtEarlyExitDistTh;
                const std::uint32_t dist_err =
                    static_cast<std::uint32_t>(txbwidth * txbheight_original) * dist_err_unit;
                const std::uint64_t cost_th =
                    dist_err_unit ? static_cast<std::uint64_t>(RDCOST(full_lambda, 1, dist_err)) : 0;
                if (best_tx_non_coeff < coeff_th || best_cost_tx_search < cost_th) {
                    tx_type_idx = 16;  // TX_TYPES
                    tx_type_group_idx = tx_type_tot_group;
                }
            }
        }
    }
    // Best Tx Type Pass (product_coding_loop.c:4960-:5037).
    cand_bf->transform_type[ctx->txb_itr] = static_cast<std::uint8_t>(best_tx_type);
    (*y_coeff_bits) += y_txb_coeff_bits_txt[best_tx_type];
    // tuneSsimLevel == 0 (SSIM_LVL_0): the SSIM passes at :4911-:5011 never
    // fire. Documented no-op - not a port of dead code.
    y_full_distortion[0][0] += txb_full_distortion_txt[0][best_tx_type];
    y_full_distortion[0][1] += txb_full_distortion_txt[1][best_tx_type];
    cand_bf->y_has_coeff |= static_cast<std::uint16_t>((eob_txt[best_tx_type] > 0) << ctx->txb_itr);
    cand_bf->quant_dc_y[ctx->txb_itr] = quantized_dc_txt[best_tx_type];
    cand_bf->eob_y[ctx->txb_itr] = eob_txt[best_tx_type];
    // Do not copy when the best TXT data is already in cand_bf.
    if (best_tx_type != 0 /* DCT_DCT */) {
        copyTxtData(ctx, cand_bf, txb_origin_index, static_cast<std::uint8_t>(best_tx_type), ctx->txtRecCoeff,
                    ctx->txtQuant, ctx->txtRecon);
    }
    ctx->txb_1d_offset += static_cast<std::uint32_t>(txbwidth * txbheight_original);
    // For Inter blocks, transform type of chroma follows luma transform type.
    if (is_inter && ctx->txb_itr == 0) {
        const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);
        const std::int32_t tx_set_type_uv =
            l16_rdo::getExtTxSetType(static_cast<int>(tx_size_uv), 1, ctx->reducedTxSet != 0 ? 1 : 0);
        if (l16_rdo::av1ExtTxUsed[tx_set_type_uv][best_tx_type] == 0) {
            cand_bf->transform_type_uv = 0;
            cand->transform_type_uv = 0;
        } else {
            cand_bf->transform_type_uv = cand_bf->transform_type[ctx->txb_itr];
            cand->transform_type_uv = cand_bf->transform_type[ctx->txb_itr];
        }
    }
}

}  // namespace

// product_coding_loop.c:5222-:5371 perform_tx_partitioning (DCT-only TX
// search; INTER-only rows: the intra sub-TU prediction and the dc-sign
// neighbour-array writes are gated off by assert, named P3-6b).
void performTxPartitioning(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint8_t start_tx_depth,
                           std::uint8_t end_tx_depth, std::uint32_t qindex, std::uint64_t* y_coeff_bits,
                           std::uint64_t y_full_distortion[2][2]) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    std::uint8_t best_tx_depth = 0;
    std::uint64_t best_cost_search = static_cast<std::uint64_t>(~0ULL);
    std::uint32_t best_coeff_count = static_cast<std::uint32_t>(~0U);
    for (ctx->tx_depth = start_tx_depth; ctx->tx_depth <= end_tx_depth; ++ctx->tx_depth) {
        if (best_coeff_count < ctx->txsPrevDepthCoeffExitTh) {
            continue;
        }
        if (ctx->tx_depth) {
            initTxCandBf(cand_bf, ctx, ctx->tx_depth, is_inter ? 1 : 0);
            if (!is_inter) {
                assert(ctx->txsNas != nullptr &&
                       "P3-6b: perform_tx_partitioning needs ctx->txsNas bound (intra TXS)");
                txResetNeighborArrays(*ctx->txsNas, ctx, is_inter, ctx->tx_depth);
            } else {
                assert(!ctx->updateSkipCtxDcSignCtx &&
                       "P3-6 named gate: intra TXS / tx_neighbour_array reset is P3-6b");
            }
        }
        MdCandBf* tx_cand_bf = (ctx->tx_depth == 0) ? cand_bf
            : (ctx->tx_depth == 1)                  ? ctx->cand_bf_tx_depth_1
                                                    : ctx->cand_bf_tx_depth_2;
        tx_cand_bf->cand->tx_depth = ctx->tx_depth;
        if (ctx->updateSkipCtxDcSignCtx || !is_inter) {
            assert(ctx->txsNas != nullptr &&
                   "P3-6b: perform_tx_partitioning needs ctx->txsNas bound (tx_initialize)");
            txInitializeNeighborArrays(*ctx->txsNas, ctx, is_inter);
        }
        std::uint64_t tx_y_coeff_bits = 0;
        std::uint64_t tx_y_full_distortion[2][2] = {};
        ctx->txb_1d_offset = 0;
        tx_cand_bf->y_has_coeff = 0;
        const std::uint16_t txb_count = entropy::txBlocksPerDepth[static_cast<int>(ctx->geom.bsize)][ctx->tx_depth];
        std::uint32_t block_has_coeff = 0;
        const entropy::TxSize tx_size_txs = entropy::txDepthToTxSize[ctx->tx_depth][static_cast<int>(ctx->geom.bsize)];
        const int tx_width_txs = entropy::txSizeWide[tx_size_txs];
        const int tx_height_txs = entropy::txSizeHigh[tx_size_txs];
        for (ctx->txb_itr = 0; ctx->txb_itr < txb_count; ++ctx->txb_itr) {
            if (!is_inter) {
                const auto& tx_org = txOrg[static_cast<int>(ctx->geom.bsize)][0][ctx->tx_depth][ctx->txb_itr];
                const std::uint32_t txb_origin_index =
                    tx_org.x + (tx_org.y * tx_cand_bf->residual.stride);
                const std::uint32_t input_txb_origin_index =
                    (static_cast<std::uint32_t>(ctx->blk_org_x) + tx_org.x) +
                    ((static_cast<std::uint32_t>(ctx->blk_org_y) + tx_org.y) * input_pic.stride);
                if (ctx->tx_depth) {
                    av1IntraLumaPrediction(ctx, tx_cand_bf);
                }
                // Y Residual (the reference's inline call after the intra prediction)
                residualKernel(
                    input_pic.buf, input_txb_origin_index, input_pic.stride << ctx->mds_subres_step,
                    tx_cand_bf->pred.buf, txb_origin_index, tx_cand_bf->pred.stride << ctx->mds_subres_step,
                    reinterpret_cast<std::int16_t*>(tx_cand_bf->residual.buf), txb_origin_index,
                    tx_cand_bf->residual.stride, ctx->hbd_md != 0,
                    tx_width_txs, tx_height_txs >> ctx->mds_subres_step);
            }
            std::uint8_t tx_search_skip_flag = 0;
            if (ctx->txShortcutBypassTxTh && ctx->mdStage == kFlMdStage3 && ctx->performMds1 &&
                !cand_bf->block_has_coeff &&
                ((cand_bf->luma_fast_dist * ctx->txShortcutBypassTxTh) <
                 static_cast<std::uint32_t>(ctx->geom.bheight * ctx->geom.bwidth * ctx->qp_index))) {
                tx_search_skip_flag = 1;
            }
            txTypeSearch(ctx, tx_cand_bf, input_pic, tx_search_skip_flag, qindex, &tx_y_coeff_bits,
                                tx_y_full_distortion);
            const std::uint32_t y_has_coeff = tx_cand_bf->eob_y[ctx->txb_itr] > 0;
            if (ctx->tx_depth) {
                if (!is_inter) {
                    assert(ctx->txsNas != nullptr &&
                           "P3-6b: perform_tx_partitioning needs ctx->txsNas bound (tx_update)");
                    txUpdateNeighborArrays(*ctx->txsNas, ctx, tx_cand_bf, is_inter);
                } else {
                    assert(!ctx->updateSkipCtxDcSignCtx &&
                           "P3-6 named gate: tx_update_neighbor_arrays is P3-6b");
                }
            }
            if (y_has_coeff) {
                block_has_coeff = 1;
            }
            // The RD cost reads [DIST_SSD][DIST_CALC_RESIDUAL] = [0][0] (the
            // input-vs-recon distortion; [0][1] is the prediction-only slot).
            const std::uint64_t current_tx_cost =
                RDCOST(full_lambda, tx_y_coeff_bits, tx_y_full_distortion[0][0]);
            if (current_tx_cost > best_cost_search) {
                break;
            }
            if (ctx->txsQuadrantThSf && ctx->tx_depth > 0) {
                const std::uint64_t normlized_cost =
                    (static_cast<std::uint64_t>(ctx->txb_itr + 1) * best_cost_search) / txb_count;
                const std::uint64_t tx_size_bit_tmp =
                    ctx->txMode == kFlTxModeSelect
                        ? l16_rdo::getTxSizeBits(flFullCostCtx(ctx), flFullCostCand(tx_cand_bf), ctx->tx_depth,
                                                 block_has_coeff != 0)
                        : 0;
                const std::uint64_t cost_tmp =
                    RDCOST(full_lambda, tx_y_coeff_bits + tx_size_bit_tmp, tx_y_full_distortion[0][0]);
                if (cost_tmp * 100 > normlized_cost * static_cast<std::uint64_t>(ctx->txsQuadrantThSf)) {
                    tx_y_coeff_bits = kMaxModeCost;
                    tx_y_full_distortion[0][0] = kMaxModeCost;
                    break;
                }
            }
        }
        if (end_tx_depth) {
            const std::uint64_t tx_size_bit =
                ctx->txMode == kFlTxModeSelect
                    ? l16_rdo::getTxSizeBits(flFullCostCtx(ctx), flFullCostCand(tx_cand_bf), ctx->tx_depth,
                                             block_has_coeff != 0)
                    : 0;
            const std::uint64_t cost =
                RDCOST(full_lambda, tx_y_coeff_bits + tx_size_bit, tx_y_full_distortion[0][0]);
            if (cost < best_cost_search) {
                best_cost_search = cost;
                best_tx_depth = ctx->tx_depth;
                y_full_distortion[1][1] = tx_y_full_distortion[1][1];
                y_full_distortion[1][0] = tx_y_full_distortion[1][0];
                y_full_distortion[0][1] = tx_y_full_distortion[0][1];
                y_full_distortion[0][0] = tx_y_full_distortion[0][0];
                *y_coeff_bits = tx_y_coeff_bits;
                best_coeff_count = 0;
                for (ctx->txb_itr = 0; ctx->txb_itr < txb_count; ++ctx->txb_itr) {
                    best_coeff_count += tx_cand_bf->eob_y[ctx->txb_itr];
                }
            }
        } else {
            y_full_distortion[1][1] = tx_y_full_distortion[1][1];
            y_full_distortion[1][0] = tx_y_full_distortion[1][0];
            y_full_distortion[0][1] = tx_y_full_distortion[0][1];
            y_full_distortion[0][0] = tx_y_full_distortion[0][0];
            *y_coeff_bits = tx_y_coeff_bits;
        }
    }
    if (best_tx_depth) {
        updateTxCandBf(cand_bf, ctx, best_tx_depth);
    }
}

// product_coding_loop.c:5520-:5845 perform_dct_dct_tx.
void performDctDctTx(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint8_t tx_search_skip_flag,
                     std::uint32_t qindex, std::uint64_t* y_coeff_bits, std::uint64_t y_full_distortion[2][2]) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    ctx->threeQuadEnergy = 0;
    const int tx_depth = 0;
    const int txb_itr = 0;
    const int txb_1d_offset = 0;
    const int tx_type = 0;  // DCT_DCT
    const entropy::TxSize tx_size_orig = entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx->geom.bsize)];
    entropy::TxSize tx_size = tx_size_orig;
    const int tx_width = entropy::txSizeWide[tx_size_orig];
    const int tx_height = entropy::txSizeHigh[tx_size_orig];
    const std::uint16_t tx_org_x = static_cast<std::uint16_t>(txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].x);
    const std::uint16_t tx_org_y = static_cast<std::uint16_t>(txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].y);
    const std::uint32_t txb_origin_index = tx_org_x + (tx_org_y * cand_bf->residual.stride);
    const std::uint32_t input_txb_origin_index =
        (static_cast<std::uint32_t>(ctx->blk_org_x) + tx_org_x) +
        ((static_cast<std::uint32_t>(ctx->blk_org_y) + tx_org_y) * input_pic.stride);
    // effective_ac_bias: the pinned build forces acBias == 0.0
    // (inter_decision.cpp:2199; ac_bias.c:197-:211 scales 0.0 to 0.0), so the
    // reference's psy-distortion joins (product_coding_loop.c:4777-:4789,
    // :4799-:4811) never fire. Documented no-op - not a port of dead code.
    const double effective_ac_bias =
        getEffectiveAcBias(ctx->acBias, ctx->acBiasIsISlice != 0, ctx->acBiasTemporalLayerIndex);
    (void)effective_ac_bias;
    // tuneSsimLevel: the pinned build forces tuneSsimLevel == 0 (inter_decision.cpp:2202;
    // tune = 0, TUNE_VQ), so the reference's SSIM passes (product_coding_loop.c:4641-:4645,
    // product_coding_loop.c:4911-:4958) never fire. Documented no-op - not a port of dead code.

    // Y Residual (intra: computed here at the TU origin; inter: in full_loop_core)
    if (!is_inter) {
        residualKernel(input_pic.buf, input_txb_origin_index, input_pic.stride << ctx->mds_subres_step,
                       cand_bf->pred.buf, txb_origin_index, cand_bf->pred.stride << ctx->mds_subres_step,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.buf), txb_origin_index,
                       cand_bf->residual.stride, false, tx_width, tx_height >> ctx->mds_subres_step);
    }

    if (ctx->mds_subres_step == 2) {
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_64X16;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_32X8;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_16X4;
        } else {
            assert(0);
        }
    } else if (ctx->mds_subres_step == 1) {
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_64X32;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_32X16;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_16X8;
        } else if (tx_size == entropy::TX_8X8) {
            tx_size = entropy::TX_8X4;
        } else {
            assert(0);
        }
    }
    assert(static_cast<int>(tx_size) < 19 /* TX_SIZES_ALL */);
    int pf_shape = ctx->pfShape;
    if (ctx->txShortcutApplyPfOnCoeffs && ctx->mdStage == kFlMdStage3 && ctx->performMds1) {
        std::uint8_t use_pfn4_cond = 0;
        const std::uint16_t th = static_cast<std::uint16_t>((tx_width >> 4) * (tx_height >> 4));
        use_pfn4_cond = (cand_bf->cnt_nz_coeff < th) || !cand_bf->block_has_coeff ? 1 : 0;
        if (use_pfn4_cond) {
            pf_shape = kN4Shape;
        }
    }
    ctx->lumaTxbSkipContext = 0;
    ctx->lumaDcSignContext = 0;
    assert(ctx->updateSkipCtxDcSignCtx == 0 &&
           "P3-4 named gate: update_skip_ctx_dc_sign_ctx needs the tx neighbour-array surface");

    std::int32_t* quant_coeff_ptr = reinterpret_cast<std::int32_t*>(cand_bf->quant.buf);
    std::int32_t* recon_coeff_ptr = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf);
    std::int32_t* tx_coeff_y = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.buf);

    if (!tx_search_skip_flag) {
        const std::int16_t* residual_y = reinterpret_cast<const std::int16_t*>(cand_bf->residual.buf);
        ctx->fullLoopLeaves.estimateTransformFn(ctx->fullLoopLeafUser, residual_y + txb_origin_index,
                                                cand_bf->residual.stride, tx_coeff_y + txb_1d_offset,
                                                static_cast<int>(tx_size), 8, tx_type, 0 /* PLANE_TYPE_Y */,
                                                pf_shape, &ctx->threeQuadEnergy);
        cand_bf->quant_dc_y[txb_itr] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
            ctx->fullLoopLeafUser, tx_coeff_y + txb_1d_offset, quant_coeff_ptr + txb_1d_offset,
            recon_coeff_ptr + txb_1d_offset, qindex, ctx->segQpOffset, static_cast<int>(tx_size),
            &cand_bf->eob_y[txb_itr], 0 /* COMPONENT_LUMA */, 8, tx_type, ctx->lumaTxbSkipContext,
            ctx->lumaDcSignContext, static_cast<int>(cand->mode), full_lambda, false);
    } else {
        cand_bf->quant_dc_y[txb_itr] = 0;
        cand_bf->eob_y[txb_itr] = 0;
    }

    if (ctx->mds_do_spatial_sse) {
        if (cand_bf->eob_y[txb_itr]) {
            ctx->fullLoopLeaves.invTransformReconFn(ctx->fullLoopLeafUser, recon_coeff_ptr, txb_1d_offset,
                                                    cand_bf->pred.buf, txb_origin_index, cand_bf->pred.stride,
                                                    cand_bf->recon.buf, txb_origin_index, cand_bf->recon.stride,
                                                    false, static_cast<int>(tx_size_orig), tx_type,
                                                    0 /* PLANE_TYPE_Y */, cand_bf->eob_y[txb_itr]);
        } else {
            pictureCopyY(cand_bf->pred, txb_origin_index, cand_bf->recon, txb_origin_index, tx_width, tx_height, false);
        }
        const std::int32_t cropped_tx_width =
            std::min<std::int32_t>(tx_width, static_cast<std::int32_t>(ctx->alignedWidth) -
                                                  (ctx->blk_org_x + static_cast<std::int32_t>(tx_org_x)));
        const std::int32_t cropped_tx_height =
            std::min<std::int32_t>(tx_height >> ctx->mds_subres_step,
                                   static_cast<std::int32_t>(ctx->alignedHeight) -
                                       (ctx->blk_org_y + static_cast<std::int32_t>(tx_org_y)));
        y_full_distortion[0][1] = picops::spatialFullDistortion(
            input_pic.buf, input_txb_origin_index, input_pic.stride, cand_bf->pred.buf, txb_origin_index,
            cand_bf->pred.stride, static_cast<std::uint32_t>(cropped_tx_width),
            static_cast<std::uint32_t>(cropped_tx_height));
        y_full_distortion[0][0] = picops::spatialFullDistortion(
            input_pic.buf, input_txb_origin_index, input_pic.stride, cand_bf->recon.buf, txb_origin_index,
            cand_bf->recon.stride, static_cast<std::uint32_t>(cropped_tx_width),
            static_cast<std::uint32_t>(cropped_tx_height));
        y_full_distortion[0][1] <<= 4;
        y_full_distortion[0][0] <<= 4;
    } else {
        std::uint32_t bwidth = tx_width;
        std::uint32_t bheight = (tx_height >> ctx->mds_subres_step);
        if (pf_shape && !tx_search_skip_flag) {
            bwidth = std::max<std::uint32_t>((bwidth >> pf_shape), 4);
            bheight = (bheight >> pf_shape);
        } else {
            bwidth = tx_width < 64 ? tx_width : 32;
            bheight = tx_height < 64 ? tx_height : 32;
        }
        picops::pictureFullDistortion32Single(
            tx_coeff_y + txb_1d_offset, recon_coeff_ptr + txb_1d_offset, tx_width < 64 ? tx_width : 32, bwidth,
            bheight, y_full_distortion[0], cand_bf->eob_y[txb_itr]);
        y_full_distortion[0][0] += ctx->threeQuadEnergy;
        y_full_distortion[0][1] += ctx->threeQuadEnergy;
        const int shift = (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size)]) * 2;
        y_full_distortion[0][0] = rightSignedShift(y_full_distortion[0][0], shift);
        y_full_distortion[0][1] = rightSignedShift(y_full_distortion[0][1], shift);
    }
    y_full_distortion[0][0] <<= ctx->mds_subres_step;
    y_full_distortion[0][1] <<= ctx->mds_subres_step;
    y_full_distortion[1][0] <<= ctx->mds_subres_step;
    y_full_distortion[1][1] <<= ctx->mds_subres_step;

    // LUMA-ONLY coefficient bits
    const std::uint32_t th = ((tx_width * tx_height) >> 6);
    if ((ctx->coeffRateEstLvl >= 2 || ctx->coeffRateEstLvl == 0) && (cand_bf->eob_y[txb_itr] < th)) {
        *y_coeff_bits = 6000 + cand_bf->eob_y[txb_itr] * 1000;
    } else if (ctx->coeffRateEstLvl == 0) {
        *y_coeff_bits = 6000 + cand_bf->eob_y[txb_itr] * 400;
    } else {
        const l16_rdo::TxbEstimateCtx tc = flTxbEstimateCtx(ctx, cand_bf);
        const l16_rdo::TxbCoeffBufs bufs{cand_bf->quant.buf, cand_bf->quant.u_buf, cand_bf->quant.v_buf};
        l16_rdo::TxbEstimateIn in{};
        l16_rdo::TxbEstimateOut out{};
        in.ctx = &tc;
        in.bufs = &bufs;
        in.yOrigin = static_cast<std::uint32_t>(txb_1d_offset);
        in.cbOrigin = static_cast<std::uint32_t>(txb_1d_offset);
        in.yEob = cand_bf->eob_y[txb_itr];
        in.cbEob = 0;
        in.crEob = 0;
        in.txSize = static_cast<std::int32_t>(tx_size);
        in.txSizeUv = 0;
        in.txType = tx_type;
        in.txTypeUv = tx_type;
        in.componentType = 0 /* COMPONENT_LUMA */;
        l16_rdo::txbEstimateCoeffBits(in, &out);
        *y_coeff_bits = out.y;
    }

    // Update with best_tx_type data
    cand_bf->transform_type[txb_itr] = static_cast<std::uint8_t>(tx_type);
    cand_bf->y_has_coeff = static_cast<std::uint16_t>((cand_bf->eob_y[txb_itr] > 0) << txb_itr);
    if (is_inter) {
        cand_bf->transform_type_uv = static_cast<std::uint8_t>(cand_bf->transform_type[txb_itr]);
    }
}

// full_loop.c:2033-:2497 svt_aom_full_loop_uv (COMPONENT_CHROMA arm).
void svtAomFullLoopUv(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                      int component_type, std::uint32_t chroma_qindex,
                      std::uint64_t cb_full_distortion[2][2], std::uint64_t cr_full_distortion[2][2],
                      std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits, bool is_full_loop) {
    MdCand* cand = cand_bf->cand;
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    std::uint64_t txb_full_distortion[2][3][2];
    // tune_ssim_level: the pinned build forces tuneSsimLevel == 0 (inter_decision.cpp:2202;
    // tune = 0, TUNE_VQ), so the reference's SSIM passes (full_loop.c:2042-:2045,
    // :2191-:2203, :2390-:2403) never fire. Documented no-op - not a port of dead code.
    const std::uint8_t ssim_level = ctx->tuneSsimLevel;
    assert(ctx->updateSkipCtxDcSignCtx == 0 &&
           "P3-4 named gate: update_skip_ctx_dc_sign_ctx needs the tx neighbour-array surface");
    (void)ssim_level;
    (void)input_cb_origin_in_index;
    cand_bf->u_has_coeff = 0;
    cand_bf->v_has_coeff = 0;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];
    (void)full_lambda;
    // effective_ac_bias (full_loop.c:2055-:2058): the pinned build forces
    // acBias == 0.0 (inter_decision.cpp:2199; ac_bias.c:197-:211 scales 0.0 to
    // 0.0), so the reference's psy-distortion joins (full_loop.c:2228-:2229,
    // :2251-:2252, :2427-:2428, :2450-:2451) never fire. Documented no-op - not a
    // port of dead code.
    const double effective_ac_bias =
        getEffectiveAcBias(ctx->acBias, ctx->acBiasIsISlice != 0, ctx->acBiasTemporalLayerIndex);
    (void)effective_ac_bias;
    ctx->threeQuadEnergy = 0;
    const std::uint8_t tx_depth = cand->tx_depth;
    const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);
    const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
    const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];
    const int tu_count = tx_depth ? 1 : entropy::txBlocksPerDepth[static_cast<int>(ctx->geom.bsize)][tx_depth];
    std::uint32_t txb_1d_offset = 0;
    int txb_itr = 0;
    do {
        const std::uint32_t txb_origin_x =
            txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].x;
        const std::uint32_t txb_origin_y =
            txOrg[static_cast<int>(ctx->geom.bsize)][is_inter ? 1 : 0][tx_depth][txb_itr].y;
        const std::int32_t cropped_tx_width_uv =
            std::min<std::int32_t>((std::uint32_t)tx_width_uv,
                                   (ctx->alignedWidth >> 1) - (flRuv(ctx->blk_org_x + txb_origin_x) >> 1));
        const std::int32_t cropped_tx_height_uv =
            std::min<std::int32_t>((std::uint32_t)tx_height_uv,
                                   (ctx->alignedHeight >> 1) - (flRuv(ctx->blk_org_y + txb_origin_y) >> 1));
        const std::uint32_t tu_cb_origin_index =
            (flRuv(txb_origin_x) + (flRuv(txb_origin_y) * cand_bf->residual.u_stride)) >> 1;
        const std::uint32_t tu_cr_origin_index =
            (flRuv(txb_origin_x) + (flRuv(txb_origin_y) * cand_bf->residual.v_stride)) >> 1;
        int pf_shape = ctx->pfShape;
        if (ctx->mdStage == kFlMdStage3 && ctx->useTxShortcutsMds3 && ctx->chromaComplexity == 0 /* COMPONENT_LUMA */) {
            pf_shape = kN4Shape;
        } else if (ctx->txShortcutApplyPfOnCoeffs && ctx->mdStage == kFlMdStage3 &&
                   ctx->chromaComplexity == 0 /* COMPONENT_LUMA */) {
            std::uint8_t use_pfn4_cond = 0;
            const std::uint16_t th = static_cast<std::uint16_t>((tx_width_uv >> 4) * (tx_height_uv >> 4));
            use_pfn4_cond = (cand_bf->cnt_nz_coeff < th) || !cand_bf->block_has_coeff ? 1 : 0;
            if (use_pfn4_cond) {
                pf_shape = kN4Shape;
            }
        }
        std::int32_t* tx_coeff_u = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.u_buf);
        std::int32_t* tx_coeff_v = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.v_buf);
        std::int32_t* quant_u = reinterpret_cast<std::int32_t*>(cand_bf->quant.u_buf);
        std::int32_t* quant_v = reinterpret_cast<std::int32_t*>(cand_bf->quant.v_buf);
        std::int32_t* rec_coeff_u = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.u_buf);
        std::int32_t* rec_coeff_v = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.v_buf);
        const std::int16_t* residual_u = reinterpret_cast<const std::int16_t*>(cand_bf->residual.u_buf);
        const std::int16_t* residual_v = reinterpret_cast<const std::int16_t*>(cand_bf->residual.v_buf);

        if (component_type == kFlComponentChromaCb || component_type == kFlComponentChroma ||
            component_type == 4 /* COMPONENT_ALL */) {
            ctx->cbTxbSkipContext = 0;
            ctx->cbDcSignContext = 0;
            ctx->fullLoopLeaves.estimateTransformFn(ctx->fullLoopLeafUser, residual_u + tu_cb_origin_index,
                                                    cand_bf->residual.u_stride, tx_coeff_u + txb_1d_offset,
                                                    static_cast<int>(tx_size_uv), 8, cand->transform_type_uv, 1,
                                                    pf_shape, &ctx->threeQuadEnergy);
            cand_bf->quant_dc_u[txb_itr] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
                ctx->fullLoopLeafUser, tx_coeff_u + txb_1d_offset, quant_u + txb_1d_offset,
                rec_coeff_u + txb_1d_offset, chroma_qindex, ctx->segQpOffset, static_cast<int>(tx_size_uv),
                &cand_bf->eob_u[txb_itr], kFlComponentChromaCb, 8, cand->transform_type_uv, ctx->cbTxbSkipContext,
                ctx->cbDcSignContext, static_cast<int>(cand->mode), full_lambda, false);

            if (is_full_loop && ctx->mds_do_spatial_sse) {
                const std::uint32_t cb_has_coeff = cand_bf->eob_u[txb_itr] > 0;
                if (cb_has_coeff) {
                    ctx->fullLoopLeaves.invTransformReconFn(
                        ctx->fullLoopLeafUser, rec_coeff_u, txb_1d_offset, cand_bf->pred.u_buf, tu_cb_origin_index,
                        cand_bf->pred.u_stride, cand_bf->recon.u_buf, tu_cb_origin_index, cand_bf->recon.u_stride,
                        false, static_cast<int>(tx_size_uv), cand->transform_type_uv, 1 /* PLANE_TYPE_UV */,
                        cand_bf->eob_u[txb_itr]);
                } else {
                    pictureCopyCb(cand_bf->pred, tu_cb_origin_index, cand_bf->recon, tu_cb_origin_index,
                                  static_cast<std::uint32_t>(tx_width_uv),
                                  static_cast<std::uint32_t>(tx_height_uv), false);
                }
                const std::uint32_t input_chroma_txb_origin_index =
                    (flRuv(ctx->blk_org_x + txb_origin_x) >> 1) +
                    (flRuv(ctx->blk_org_y + txb_origin_y) >> 1) * input_pic.u_stride;
                const std::int32_t txb_uv_origin_index =
                    (flRuv(txb_origin_x) + (flRuv(txb_origin_y) * cand_bf->quant.u_stride)) >> 1;
                std::memset(txb_full_distortion, 0, sizeof(txb_full_distortion));
                txb_full_distortion[0][1][1] = picops::spatialFullDistortion(
                    input_pic.u_buf, input_chroma_txb_origin_index, input_pic.u_stride, cand_bf->pred.u_buf,
                    static_cast<std::uint32_t>(txb_uv_origin_index), cand_bf->pred.u_stride,
                    static_cast<std::uint32_t>(cropped_tx_width_uv),
                    static_cast<std::uint32_t>(cropped_tx_height_uv));
                txb_full_distortion[0][1][0] = picops::spatialFullDistortion(
                    input_pic.u_buf, input_chroma_txb_origin_index, input_pic.u_stride, cand_bf->recon.u_buf,
                    static_cast<std::uint32_t>(txb_uv_origin_index), cand_bf->recon.u_stride,
                    static_cast<std::uint32_t>(cropped_tx_width_uv),
                    static_cast<std::uint32_t>(cropped_tx_height_uv));
                txb_full_distortion[0][1][0] <<= 4;
                txb_full_distortion[0][1][1] <<= 4;
            } else {
                std::uint32_t bwidth = static_cast<std::uint32_t>(tx_width_uv);
                std::uint32_t bheight = static_cast<std::uint32_t>(tx_height_uv);
                if (pf_shape) {
                    bwidth = std::max<std::uint32_t>((bwidth >> pf_shape), 4);
                    bheight = (bheight >> pf_shape);
                }
                picops::pictureFullDistortion32Single(
                    tx_coeff_u + txb_1d_offset, rec_coeff_u + txb_1d_offset, tx_width_uv, bwidth, bheight,
                    txb_full_distortion[0][1], cand_bf->eob_u[txb_itr]);
                const int chroma_shift =
                    (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size_uv)]) * 2;
                txb_full_distortion[0][1][0] = rightSignedShift(txb_full_distortion[0][1][0], chroma_shift);
                txb_full_distortion[0][1][1] = rightSignedShift(txb_full_distortion[0][1][1], chroma_shift);
            }
            cand_bf->u_has_coeff |= static_cast<std::uint8_t>((cand_bf->eob_u[txb_itr] != 0) << txb_itr);
            cb_full_distortion[1][0] += txb_full_distortion[1][1][0];
            cb_full_distortion[1][1] += txb_full_distortion[1][1][1];
            cb_full_distortion[0][0] += txb_full_distortion[0][1][0];
            cb_full_distortion[0][1] += txb_full_distortion[0][1][1];
        }

        if (component_type == kFlComponentChromaCr || component_type == kFlComponentChroma ||
            component_type == 4 /* COMPONENT_ALL */) {
            ctx->crTxbSkipContext = 0;
            ctx->crDcSignContext = 0;
            ctx->fullLoopLeaves.estimateTransformFn(ctx->fullLoopLeafUser, residual_v + tu_cr_origin_index,
                                                    cand_bf->residual.v_stride, tx_coeff_v + txb_1d_offset,
                                                    static_cast<int>(tx_size_uv), 8, cand->transform_type_uv, 1,
                                                    pf_shape, &ctx->threeQuadEnergy);
            cand_bf->quant_dc_v[txb_itr] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
                ctx->fullLoopLeafUser, tx_coeff_v + txb_1d_offset, quant_v + txb_1d_offset,
                rec_coeff_v + txb_1d_offset, chroma_qindex, ctx->segQpOffset, static_cast<int>(tx_size_uv),
                &cand_bf->eob_v[txb_itr], kFlComponentChromaCr, 8, cand->transform_type_uv, ctx->crTxbSkipContext,
                ctx->crDcSignContext, static_cast<int>(cand->mode), full_lambda, false);

            if (is_full_loop && ctx->mds_do_spatial_sse) {
                const std::uint32_t cr_has_coeff = cand_bf->eob_v[txb_itr] > 0;
                if (cr_has_coeff) {
                    ctx->fullLoopLeaves.invTransformReconFn(
                        ctx->fullLoopLeafUser, rec_coeff_v, txb_1d_offset, cand_bf->pred.v_buf, tu_cr_origin_index,
                        cand_bf->pred.v_stride, cand_bf->recon.v_buf, tu_cr_origin_index, cand_bf->recon.v_stride,
                        false, static_cast<int>(tx_size_uv), cand->transform_type_uv, 1 /* PLANE_TYPE_UV */,
                        cand_bf->eob_v[txb_itr]);
                } else {
                    pictureCopyCr(cand_bf->pred, tu_cr_origin_index, cand_bf->recon, tu_cr_origin_index,
                                  static_cast<std::uint32_t>(tx_width_uv),
                                  static_cast<std::uint32_t>(tx_height_uv), false);
                }
                const std::uint32_t input_chroma_txb_origin_index =
                    (flRuv(ctx->blk_org_x + txb_origin_x) >> 1) +
                    (flRuv(ctx->blk_org_y + txb_origin_y) >> 1) * input_pic.v_stride;
                const std::int32_t txb_uv_origin_index =
                    (flRuv(txb_origin_x) + (flRuv(txb_origin_y) * cand_bf->quant.v_stride)) >> 1;
                std::memset(txb_full_distortion, 0, sizeof(txb_full_distortion));
                txb_full_distortion[0][2][1] = picops::spatialFullDistortion(
                    input_pic.v_buf, input_chroma_txb_origin_index, input_pic.v_stride, cand_bf->pred.v_buf,
                    static_cast<std::uint32_t>(txb_uv_origin_index), cand_bf->pred.v_stride,
                    static_cast<std::uint32_t>(cropped_tx_width_uv),
                    static_cast<std::uint32_t>(cropped_tx_height_uv));
                txb_full_distortion[0][2][0] = picops::spatialFullDistortion(
                    input_pic.v_buf, input_chroma_txb_origin_index, input_pic.v_stride, cand_bf->recon.v_buf,
                    static_cast<std::uint32_t>(txb_uv_origin_index), cand_bf->recon.v_stride,
                    static_cast<std::uint32_t>(cropped_tx_width_uv),
                    static_cast<std::uint32_t>(cropped_tx_height_uv));
                txb_full_distortion[0][2][0] <<= 4;
                txb_full_distortion[0][2][1] <<= 4;
            } else {
                std::uint32_t bwidth = static_cast<std::uint32_t>(tx_width_uv);
                std::uint32_t bheight = static_cast<std::uint32_t>(tx_height_uv);
                if (pf_shape) {
                    bwidth = std::max<std::uint32_t>((bwidth >> pf_shape), 4);
                    bheight = (bheight >> pf_shape);
                }
                picops::pictureFullDistortion32Single(
                    tx_coeff_v + txb_1d_offset, rec_coeff_v + txb_1d_offset, tx_width_uv, bwidth, bheight,
                    txb_full_distortion[0][2], cand_bf->eob_v[txb_itr]);
                const int chroma_shift =
                    (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size_uv)]) * 2;
                txb_full_distortion[0][2][0] = rightSignedShift(txb_full_distortion[0][2][0], chroma_shift);
                txb_full_distortion[0][2][1] = rightSignedShift(txb_full_distortion[0][2][1], chroma_shift);
            }
            cand_bf->v_has_coeff |= static_cast<std::uint8_t>((cand_bf->eob_v[txb_itr] != 0) << txb_itr);
            cr_full_distortion[1][0] += txb_full_distortion[1][2][0];
            cr_full_distortion[1][1] += txb_full_distortion[1][2][1];
            cr_full_distortion[0][0] += txb_full_distortion[0][2][0];
            cr_full_distortion[0][1] += txb_full_distortion[0][2][1];
        }

        // Reset the bit costs (chroma-only estimation)
        std::uint64_t y_txb_coeff_bits = 0;
        std::uint64_t cb_txb_coeff_bits = 0;
        std::uint64_t cr_txb_coeff_bits = 0;
        if (!skipChromaRateEst(ctx, cand_bf, component_type, static_cast<std::uint32_t>(tx_width_uv),
                               static_cast<std::uint32_t>(tx_height_uv), cb_coeff_bits, cr_coeff_bits)) {
            const std::uint32_t txb_origin_index = txb_origin_x + txb_origin_y * cand_bf->quant.stride;
            const l16_rdo::TxbEstimateCtx tc = flTxbEstimateCtx(ctx, cand_bf);
            const l16_rdo::TxbCoeffBufs bufs{cand_bf->quant.buf, cand_bf->quant.u_buf, cand_bf->quant.v_buf};
            l16_rdo::TxbEstimateIn in{};
            l16_rdo::TxbEstimateOut out{};
            in.ctx = &tc;
            in.bufs = &bufs;
            in.yOrigin = txb_origin_index;
            in.cbOrigin = txb_1d_offset;
            in.yEob = cand_bf->eob_y[txb_itr];
            in.cbEob = cand_bf->eob_u[txb_itr];
            in.crEob = cand_bf->eob_v[txb_itr];
            in.txSize = static_cast<std::int32_t>(entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx->geom.bsize)]);
            in.txSizeUv = static_cast<std::int32_t>(tx_size_uv);
            in.txType = cand_bf->transform_type[txb_itr];
            in.txTypeUv = cand_bf->transform_type_uv;
            in.componentType = component_type;
            l16_rdo::txbEstimateCoeffBits(in, &out);
            y_txb_coeff_bits = out.y;
            cb_txb_coeff_bits = out.cb;
            cr_txb_coeff_bits = out.cr;
            *cb_coeff_bits += cb_txb_coeff_bits;
            *cr_coeff_bits += cr_txb_coeff_bits;
        }
        txb_1d_offset += static_cast<std::uint32_t>(tx_width_uv * tx_height_uv);
        ++txb_itr;
    } while (txb_itr < tu_count);
}

// full_loop.c:1825-:2028 svt_aom_full_loop_chroma_light_pd1 (the light-PD1
// chroma full-loop arm). Single TU (no depth/TU loop): the Cb and Cr residual /
// transform / quantize / distortion / has-coeff write-back arms selected by
// component_type, then the chroma-only rate-est gate. The port mirrors the
// reference 1:1: the residual_kernel / estimate_transform /
// quantize_inv_quantize / picture_full_distortion32_bits_single / distortion
// shift / has-coeff write-back, then skip_chroma_rate_est else the coefficient
// bits estimate. No recon (no inv_transform), no spatial distortion, no
// update_best_tx_type.
void svtAomFullLoopChromaLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                                  std::uint32_t input_cb_origin_in_index,
                                  std::uint32_t blk_chroma_origin_index,
                                  std::uint8_t component_type, std::uint32_t chroma_qindex,
                                  std::uint64_t cb_full_distortion[2][2],
                                  std::uint64_t cr_full_distortion[2][2],
                                  std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits) {
    MdCand* cand = cand_bf->cand;
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    (void)is_inter;
    const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
    const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);
    const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
    const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];

    int pf_shape = ctx->pfShape;
    // If Cb component not detected as complex, can use TX shortcuts.
    if (ctx->useTxShortcutsMds3 &&
        (ctx->chromaComplexity == kFlComponentLuma || ctx->chromaComplexity == kFlComponentChromaCr)) {
        pf_shape = kN4Shape;
    } else {
        std::uint8_t use_pfn4_cond = 0;
        if (ctx->lpd1_use_uv_shortcuts_on_y_coeffs &&
            (ctx->chromaComplexity == kFlComponentLuma || ctx->chromaComplexity == kFlComponentChromaCr)) {
            const std::uint16_t th = static_cast<std::uint16_t>((tx_width_uv >> 4) * (tx_height_uv >> 4));
            use_pfn4_cond = (cand_bf->cnt_nz_coeff < th) || !cand_bf->block_has_coeff ? 1 : 0;
        }
        if (use_pfn4_cond) {
            pf_shape = kN4Shape;
        }
    }
    assert(static_cast<int>(tx_size_uv) < 19 /* TX_SIZES_ALL */);
    const std::int32_t chroma_shift = (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size_uv)]) * 2;
    std::uint32_t bwidth = static_cast<std::uint32_t>(tx_width_uv);
    std::uint32_t bheight = static_cast<std::uint32_t>(tx_height_uv);
    if (pf_shape) {
        bwidth = std::max<std::uint32_t>((bwidth >> pf_shape), 4);
        bheight = (bheight >> pf_shape);
    }

    std::int32_t* tx_coeff_u = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.u_buf);
    std::int32_t* tx_coeff_v = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.v_buf);
    std::int32_t* quant_u = reinterpret_cast<std::int32_t*>(cand_bf->quant.u_buf);
    std::int32_t* quant_v = reinterpret_cast<std::int32_t*>(cand_bf->quant.v_buf);
    std::int32_t* rec_coeff_u = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.u_buf);
    std::int32_t* rec_coeff_v = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.v_buf);

    if (component_type == kFlComponentChroma || component_type == kFlComponentChromaCb) {
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                       cand_bf->pred.u_buf, blk_chroma_origin_index, cand_bf->pred.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), blk_chroma_origin_index,
                       cand_bf->residual.u_stride, ctx->hbd_md != 0,
                       ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        // Cb Transform
        ctx->fullLoopLeaves.estimateTransformFn(
            ctx->fullLoopLeafUser,
            reinterpret_cast<const std::int16_t*>(cand_bf->residual.u_buf) + blk_chroma_origin_index,
            cand_bf->residual.u_stride, tx_coeff_u, static_cast<int>(tx_size_uv),
            ctx->hbd_md ? 10 : 8, cand->transform_type_uv, 1 /* PLANE_TYPE_UV */, pf_shape,
            &ctx->threeQuadEnergy);
        cand_bf->quant_dc_u[0] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
            ctx->fullLoopLeafUser, tx_coeff_u, quant_u, rec_coeff_u, chroma_qindex, 0,
            static_cast<int>(tx_size_uv), &cand_bf->eob_u[0], kFlComponentChromaCb,
            ctx->hbd_md ? 10 : 8, cand->transform_type_uv, 0, 0,
            static_cast<int>(cand->mode), full_lambda, false);
        picops::pictureFullDistortion32Single(tx_coeff_u, rec_coeff_u, static_cast<std::uint32_t>(tx_width_uv),
                                              bwidth, bheight, cb_full_distortion[0], cand_bf->eob_u[0]);
        cb_full_distortion[0][0] = rightSignedShift(cb_full_distortion[0][0], chroma_shift);
        cb_full_distortion[0][1] = rightSignedShift(cb_full_distortion[0][1], chroma_shift);
        cand_bf->u_has_coeff = static_cast<std::uint8_t>(cand_bf->eob_u[0] > 0);
    }

    pf_shape = ctx->pfShape;
    // If Cr component not detected as complex, can use TX shortcuts.
    if (ctx->useTxShortcutsMds3 &&
        (ctx->chromaComplexity == kFlComponentLuma || ctx->chromaComplexity == kFlComponentChromaCb)) {
        pf_shape = kN4Shape;
    } else {
        std::uint8_t use_pfn4_cond = 0;
        if (ctx->lpd1_use_uv_shortcuts_on_y_coeffs &&
            (ctx->chromaComplexity == kFlComponentLuma || ctx->chromaComplexity == kFlComponentChromaCb)) {
            const std::uint16_t th = static_cast<std::uint16_t>((tx_width_uv >> 4) * (tx_height_uv >> 4));
            use_pfn4_cond = (cand_bf->cnt_nz_coeff < th) || !cand_bf->block_has_coeff ? 1 : 0;
        }
        if (use_pfn4_cond) {
            pf_shape = kN4Shape;
        }
    }
    bwidth = static_cast<std::uint32_t>(tx_width_uv);
    bheight = static_cast<std::uint32_t>(tx_height_uv);
    if (pf_shape) {
        bwidth = std::max<std::uint32_t>((bwidth >> pf_shape), 4);
        bheight = (bheight >> pf_shape);
    }

    if (component_type == kFlComponentChroma || component_type == kFlComponentChromaCr) {
        // Cr Residual
        residualKernel(input_pic.v_buf, input_cb_origin_in_index, input_pic.v_stride,
                       cand_bf->pred.v_buf, blk_chroma_origin_index, cand_bf->pred.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), blk_chroma_origin_index,
                       cand_bf->residual.v_stride, ctx->hbd_md != 0,
                       ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        // Cr Transform
        ctx->fullLoopLeaves.estimateTransformFn(
            ctx->fullLoopLeafUser,
            reinterpret_cast<const std::int16_t*>(cand_bf->residual.v_buf) + blk_chroma_origin_index,
            cand_bf->residual.v_stride, tx_coeff_v, static_cast<int>(tx_size_uv),
            ctx->hbd_md ? 10 : 8, cand->transform_type_uv, 1 /* PLANE_TYPE_UV */, pf_shape,
            &ctx->threeQuadEnergy);
        cand_bf->quant_dc_v[0] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
            ctx->fullLoopLeafUser, tx_coeff_v, quant_v, rec_coeff_v, chroma_qindex, 0,
            static_cast<int>(tx_size_uv), &cand_bf->eob_v[0], kFlComponentChromaCr,
            ctx->hbd_md ? 10 : 8, cand->transform_type_uv, 0, 0,
            static_cast<int>(cand->mode), full_lambda, false);
        picops::pictureFullDistortion32Single(tx_coeff_v, rec_coeff_v, static_cast<std::uint32_t>(tx_width_uv),
                                              bwidth, bheight, cr_full_distortion[0], cand_bf->eob_v[0]);
        cr_full_distortion[0][0] = rightSignedShift(cr_full_distortion[0][0], chroma_shift);
        cr_full_distortion[0][1] = rightSignedShift(cr_full_distortion[0][1], chroma_shift);
        cand_bf->v_has_coeff = static_cast<std::uint8_t>(cand_bf->eob_v[0] > 0);
    }

    // CHROMA-ONLY
    if (!skipChromaRateEst(ctx, cand_bf, component_type, static_cast<std::uint32_t>(tx_width_uv),
                           static_cast<std::uint32_t>(tx_height_uv), cb_coeff_bits, cr_coeff_bits)) {
        const l16_rdo::TxbEstimateCtx tc = flTxbEstimateCtx(ctx, cand_bf);
        const l16_rdo::TxbCoeffBufs bufs{cand_bf->quant.buf, cand_bf->quant.u_buf, cand_bf->quant.v_buf};
        l16_rdo::TxbEstimateIn in{};
        l16_rdo::TxbEstimateOut out{};
        in.ctx = &tc;
        in.bufs = &bufs;
        in.yOrigin = 0;
        in.cbOrigin = 0;
        in.yEob = 0;
        in.cbEob = cand_bf->eob_u[0];
        in.crEob = cand_bf->eob_v[0];
        in.txSize = 0;
        in.txSizeUv = static_cast<std::int32_t>(tx_size_uv);
        in.txType = 0;
        in.txTypeUv = cand_bf->transform_type_uv;
        in.componentType = component_type;
        l16_rdo::txbEstimateCoeffBits(in, &out);
        *cb_coeff_bits += out.cb;
        *cr_coeff_bits += out.cr;
    }
}

// product_coding_loop.c:5931-:5937 eb_av1_var_offs_hbd (512-filled uint16,
// MAX_SB_SIZE entries).
static const std::uint16_t kVarOffsHbd[128] = {
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512,
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512,
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512,
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512,
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512,
    512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512, 512};

// product_coding_loop.c:5941-:6260 chroma_complexity_check_pred (the chroma
// detector: sets ctx->chroma_complexity / cfl_complexity from SAD+variance).
void chromaComplexityCheckPred(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                               std::uint32_t input_cb_origin_in_index, std::uint8_t use_var) {
    if (ctx->chromaComplexity == kFlComponentChroma) {
        return;
    }

    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_x) + static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride;

    std::uint32_t y_dist = 0, cb_dist = 0, cr_dist = 0;
    const std::uint8_t shift = ctx->geom.bheight_uv > 8 ? 2 : ctx->geom.bheight_uv > 4 ? 1 : 0;  // no shift for 4x4

    if (!ctx->hbd_md) {
        y_dist = motion::nxmSadKernelHelper(input_pic.buf + input_origin_index,
                                            input_pic.stride << shift,
                                            cand_bf->pred.buf,
                                            cand_bf->pred.stride << shift,
                                            ctx->geom.bheight_uv >> shift,
                                            ctx->geom.bwidth_uv);
        // Only need to check Cb component if not already identified as complex
        if (ctx->chromaComplexity == 0 /* COMPONENT_LUMA */ || ctx->chromaComplexity == kFlComponentChromaCr) {
            cb_dist = motion::nxmSadKernelHelper(input_pic.u_buf + input_cb_origin_in_index,
                                                 input_pic.u_stride << shift,
                                                 cand_bf->pred.u_buf,
                                                 cand_bf->pred.u_stride << shift,
                                                 ctx->geom.bheight_uv >> shift,
                                                 ctx->geom.bwidth_uv);
        }
        // Only need to check Cr component if not already identified as complex
        if (ctx->chromaComplexity == 0 /* COMPONENT_LUMA */ || ctx->chromaComplexity == kFlComponentChromaCb) {
            cr_dist = motion::nxmSadKernelHelper(input_pic.v_buf + input_cb_origin_in_index,
                                                 input_pic.v_stride << shift,
                                                 cand_bf->pred.v_buf,
                                                 cand_bf->pred.v_stride << shift,
                                                 ctx->geom.bheight_uv >> shift,
                                                 ctx->geom.bwidth_uv);
        }
    } else {
        y_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index,
                              input_pic.stride << shift,
                              reinterpret_cast<const std::uint16_t*>(cand_bf->pred.buf),
                              cand_bf->pred.stride << shift,
                              ctx->geom.bheight_uv >> shift,
                              ctx->geom.bwidth_uv);
        if (ctx->chromaComplexity == 0 /* COMPONENT_LUMA */ || ctx->chromaComplexity == kFlComponentChromaCr) {
            cb_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.u_buf) + input_cb_origin_in_index,
                                     input_pic.u_stride << shift,
                                     reinterpret_cast<const std::uint16_t*>(cand_bf->pred.u_buf),
                                     cand_bf->pred.u_stride << shift,
                                     ctx->geom.bheight_uv >> shift,
                                     ctx->geom.bwidth_uv);
        }
        if (ctx->chromaComplexity == 0 /* COMPONENT_LUMA */ || ctx->chromaComplexity == kFlComponentChromaCb) {
            cr_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.v_buf) + input_cb_origin_in_index,
                                     input_pic.v_stride << shift,
                                     reinterpret_cast<const std::uint16_t*>(cand_bf->pred.v_buf),
                                     cand_bf->pred.v_stride << shift,
                                     ctx->geom.bheight_uv >> shift,
                                     ctx->geom.bwidth_uv);
        }
    }
    y_dist <<= 1;

    if (cb_dist > y_dist && cr_dist > y_dist) {
        ctx->chromaComplexity = kFlComponentChroma;
    } else if (cb_dist > y_dist) {
        ctx->chromaComplexity = (ctx->chromaComplexity == kFlComponentChromaCr) ? kFlComponentChroma
                                                                                : kFlComponentChromaCb;
    } else if (cr_dist > y_dist) {
        ctx->chromaComplexity = (ctx->chromaComplexity == kFlComponentChromaCb) ? kFlComponentChroma
                                                                                : kFlComponentChromaCr;
    }

    if (cb_dist > y_dist || cr_dist > y_dist) {
        ctx->cflComplexity = kFlComponentChroma;
    }

    if (use_var) {
        const VarianceFn fn_ptr = mefnVf(ctx->geom.bsize_uv);
        std::uint32_t sse;
        std::uint32_t var_cb;
        std::uint32_t var_cr;
        if (ctx->hbd_md) {
            var_cb = mefnVfHbd10(reinterpret_cast<const std::uint16_t*>(input_pic.u_buf) + input_cb_origin_in_index,
                                 input_pic.u_stride,
                                 kVarOffsHbd,
                                 0,
                                 ctx->geom.bwidth_uv,
                                 ctx->geom.bheight_uv,
                                 &sse);
            var_cr = mefnVfHbd10(reinterpret_cast<const std::uint16_t*>(input_pic.v_buf) + input_cb_origin_in_index,
                                 input_pic.v_stride,
                                 kVarOffsHbd,
                                 0,
                                 ctx->geom.bwidth_uv,
                                 ctx->geom.bheight_uv,
                                 &sse);
        } else {
            var_cb = fn_ptr(input_pic.u_buf + input_cb_origin_in_index,
                            input_pic.u_stride,
                            kVarOffs,
                            0,
                            &sse);
            var_cr = fn_ptr(input_pic.v_buf + input_cb_origin_in_index,
                            input_pic.v_stride,
                            kVarOffs,
                            0,
                            &sse);
        }

        const int block_var_cb = static_cast<int>(roundPowerOfTwo64(var_cb, entropy::ebNumPelsLog2Lookup[ctx->geom.bsize_uv]));
        const int block_var_cr = static_cast<int>(roundPowerOfTwo64(var_cr, entropy::ebNumPelsLog2Lookup[ctx->geom.bsize_uv]));

        // th controls how safe the detector is (can be changed in the future, or made a parameter)
        const std::uint16_t th = 150;
        if (block_var_cb > th && block_var_cr > th) {
            ctx->chromaComplexity = kFlComponentChroma;
        } else if (block_var_cb > th) {
            ctx->chromaComplexity = (ctx->chromaComplexity == kFlComponentChromaCr) ? kFlComponentChroma
                                                                                     : kFlComponentChromaCb;
        } else if (block_var_cr > th) {
            ctx->chromaComplexity = (ctx->chromaComplexity == kFlComponentChromaCb) ? kFlComponentChroma
                                                                                     : kFlComponentChromaCr;
        }
        if (block_var_cb > ctx->cflCplxTh || block_var_cr > ctx->cflCplxTh) {
            ctx->cflComplexity = kFlComponentChroma;
        }
    }
}

// product_coding_loop.c:6071-:6260 chroma_complexity_check (the LPD1 chroma
// detector: SAD + variance arms, returns COMPONENT_TYPE). The BlockLocation's
// input_origin_index (luma) folds to the same blk_org_x + blk_org_y * y_stride
// derivation fullLoopCoreLightPd1 uses; input_cb_origin_in_index rides as the
// parameter. The inter arm needs the ref_pic pre-resolved in
// ctx->refPicArr[list][ref] (the same scaled-refs convention as the full-loop
// spans).
int chromaComplexityCheckLightPd1(FlCtx* ctx, MdCand* cand, const PicBuf& input_pic,
                                  std::uint32_t input_cb_origin_in_index) {
    // Early return: a plane already identified as complex stays complex.
    if (ctx->chromaComplexity == kFlComponentChroma) {
        return kFlComponentChroma;
    }

    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_x) + static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride;

    const bool is_inter = isInterMode(cand->mode);
    const std::uint8_t shift = (ctx->lpd1_chroma_detector_level >= 2)
                                   ? (ctx->geom.bheight_uv > 8 ? 2 : ctx->geom.bheight_uv > 4 ? 1 : 0)
                                   : (ctx->geom.bheight_uv > 4 ? 1 : 0);  // no shift for 4x4

    int chroma_component = kFlComponentLuma;

    if (is_inter) {
        // INTER blocks: compute the luma/chroma full-pel distortions; if
        // chroma distortion is much higher, then block is complex in chroma.
        const std::int32_t rf[2] = {cand->ref_frame[0], cand->ref_frame[1]};
        const std::uint8_t ref_idx_first = motion::amvp::getRefFrameIdx(static_cast<std::uint8_t>(rf[0]));
        const std::uint8_t list_idx      = motion::amvp::getListIdx(static_cast<std::uint8_t>(rf[0]));
        const PicBuf& ref_pic = *ctx->refPicArr[list_idx][ref_idx_first];
        const std::int16_t mv_x = static_cast<std::int16_t>(cand->mv_as_int[0] & 0xFFFFu) >> 3;
        const std::int16_t mv_y = static_cast<std::int16_t>((cand->mv_as_int[0] >> 16) & 0xFFFFu) >> 3;

        const std::int32_t src_y_offset =
            ctx->blk_org_x + mv_x + (ctx->blk_org_y + mv_y) * ref_pic.stride;
        const std::int32_t src_cb_offset =
            ((ctx->blk_org_x + mv_x) >> 1) + (((ctx->blk_org_y + mv_y) >> 1)) * ref_pic.u_stride;
        const std::int32_t src_cr_offset =
            ((ctx->blk_org_x + mv_x) >> 1) + (((ctx->blk_org_y + mv_y) >> 1)) * ref_pic.v_stride;

        std::uint32_t y_dist = 0, cb_dist = 0, cr_dist = 0;
        if (!ctx->hbd_md) {
            y_dist = motion::nxmSadKernelHelper(input_pic.buf + input_origin_index,
                                                input_pic.stride << shift,
                                                ref_pic.buf + src_y_offset,
                                                ref_pic.stride << shift,
                                                ctx->geom.bheight_uv >> shift,
                                                ctx->geom.bwidth_uv);
            cb_dist = motion::nxmSadKernelHelper(input_pic.u_buf + input_cb_origin_in_index,
                                                 input_pic.u_stride << shift,
                                                 ref_pic.u_buf + src_cb_offset,
                                                 ref_pic.u_stride << shift,
                                                 ctx->geom.bheight_uv >> shift,
                                                 ctx->geom.bwidth_uv);
            cr_dist = motion::nxmSadKernelHelper(input_pic.v_buf + input_cb_origin_in_index,
                                                 input_pic.v_stride << shift,
                                                 ref_pic.v_buf + src_cr_offset,
                                                 ref_pic.v_stride << shift,
                                                 ctx->geom.bheight_uv >> shift,
                                                 ctx->geom.bwidth_uv);
        } else {
            y_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.buf) + input_origin_index,
                                    input_pic.stride << shift,
                                    reinterpret_cast<const std::uint16_t*>(ref_pic.buf) + src_y_offset,
                                    ref_pic.stride << shift,
                                    ctx->geom.bheight_uv >> shift,
                                    ctx->geom.bwidth_uv);
            cb_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.u_buf) + input_cb_origin_in_index,
                                     input_pic.u_stride << shift,
                                     reinterpret_cast<const std::uint16_t*>(ref_pic.u_buf) + src_cb_offset,
                                     ref_pic.u_stride << shift,
                                     ctx->geom.bheight_uv >> shift,
                                     ctx->geom.bwidth_uv);
            cr_dist = motion::sad16b(reinterpret_cast<const std::uint16_t*>(input_pic.v_buf) + input_cb_origin_in_index,
                                     input_pic.v_stride << shift,
                                     reinterpret_cast<const std::uint16_t*>(ref_pic.v_buf) + src_cr_offset,
                                     ref_pic.v_stride << shift,
                                     ctx->geom.bheight_uv >> shift,
                                     ctx->geom.bwidth_uv);
        }
        // shift y_dist to ensure chroma is much higher than luma
        if (ctx->lpd1_chroma_detector_level >= 2) {
            y_dist <<= 2;
        } else {
            y_dist <<= 1;
        }

        if (cb_dist > y_dist && cr_dist > y_dist) {
            chroma_component = kFlComponentChroma;
        } else if (cb_dist > y_dist) {
            chroma_component = kFlComponentChromaCb;
        } else if (cr_dist > y_dist) {
            chroma_component = kFlComponentChromaCr;
        }
    }

    // For INTRA blocks, or when the chroma detector level is <= 2, also use
    // the variance check as an additional detector.
    if (isIntraMode(cand->mode) || ctx->lpd1_chroma_detector_level <= 2) {
        const VarianceFn fn_ptr = mefnVf(ctx->geom.bsize_uv);
        std::uint32_t sse;
        std::uint32_t var_cb;
        std::uint32_t var_cr;
        if (ctx->hbd_md) {
            var_cb = mefnVfHbd10(reinterpret_cast<const std::uint16_t*>(input_pic.u_buf) + input_cb_origin_in_index,
                                 input_pic.u_stride,
                                 kVarOffsHbd,
                                 0,
                                 ctx->geom.bwidth_uv,
                                 ctx->geom.bheight_uv,
                                 &sse);
            var_cr = mefnVfHbd10(reinterpret_cast<const std::uint16_t*>(input_pic.v_buf) + input_cb_origin_in_index,
                                 input_pic.v_stride,
                                 kVarOffsHbd,
                                 0,
                                 ctx->geom.bwidth_uv,
                                 ctx->geom.bheight_uv,
                                 &sse);
        } else {
            var_cb = fn_ptr(input_pic.u_buf + input_cb_origin_in_index,
                            input_pic.u_stride,
                            kVarOffs,
                            0,
                            &sse);
            var_cr = fn_ptr(input_pic.v_buf + input_cb_origin_in_index,
                            input_pic.v_stride,
                            kVarOffs,
                            0,
                            &sse);
        }
        const int block_var_cb = static_cast<int>(roundPowerOfTwo64(var_cb, entropy::ebNumPelsLog2Lookup[ctx->geom.bsize_uv]));
        const int block_var_cr = static_cast<int>(roundPowerOfTwo64(var_cr, entropy::ebNumPelsLog2Lookup[ctx->geom.bsize_uv]));

        // th controls how safe the detector is
        const std::uint16_t th = ctx->lpd1_chroma_detector_level <= 1 ? 75 : 150;
        if (block_var_cb > th && block_var_cr > th) {
            chroma_component = kFlComponentChroma;
        } else if (block_var_cb > th) {
            chroma_component = kFlComponentChromaCb;
        } else if (block_var_cr > th) {
            chroma_component = kFlComponentChromaCr;
        }
    }

    // At end, complex chroma was not detected -> only chroma path can be skipped
    return chroma_component;
}

// -------------------------------------------------------------------------------
// product_coding_loop.c:6260-:6468 lpd1 TX-skip decision family (the LPD1
// perform_tx / luma-RD / chroma-energy-skip gates). 1:1 ports. The reference
// passes cand == cand_bf->cand (the full_loop_core_light_pd1 entry), so the
// lean ports take cand_bf only. INIT_BIT_EST = 6000 (product_coding_loop.c:46).
// -------------------------------------------------------------------------------

namespace {
constexpr std::uint64_t kInitBitEst = 6000;
}

// product_coding_loop.c:6260-:6341 lpd1_should_perform_tx: the perform_tx
// decision (skip TX vs run it). Returns true when TX should be performed.
bool lpd1ShouldPerformTx(FlCtx* ctx, MdCandBf* cand_bf) {
    MdCand* cand = cand_bf->cand;
    if (!isInterMode(cand->mode)) {
        return true;
    }
    if (!ctx->lpd1_skip_tx_score_th) {
        return true;
    }

    std::int32_t score = 0;

    const MdGeom& blk_geom  = ctx->geom;
    const std::uint64_t best_md_stage_dist = cand_bf->luma_fast_dist;
    const std::uint64_t th_normalizer      =
        static_cast<std::uint64_t>(blk_geom.bheight) * blk_geom.bwidth * ctx->qp_index;

    // Fast dist/energy-based skip signal
    const bool dist_skip_cond =
        (100 * best_md_stage_dist) <
        (static_cast<std::uint64_t>(ctx->lpd1_dist_energy_th) * th_normalizer);

    if (dist_skip_cond) {
        score += 50;

        if (ctx->xdLeftAvailable && ctx->xdUpAvailable) {
            const bool left_is_nrst = (ctx->xdLeftMode == l16_rdo::NEARESTMV ||
                                       ctx->xdLeftMode == l16_rdo::NEAREST_NEARESTMV);
            const bool above_is_nrst = (ctx->xdAboveMode == l16_rdo::NEARESTMV ||
                                        ctx->xdAboveMode == l16_rdo::NEAREST_NEARESTMV);
            const bool both_neighbors_skip = (ctx->xdLeftSkip != 0 && ctx->xdAboveSkip != 0);
            const bool both_neighbors_nrst = (left_is_nrst && above_is_nrst);

            // Increase score using neighbor skip/nearest-mode information
            if (both_neighbors_skip) {
                score += 20;
            }
            if (both_neighbors_nrst) {
                score += 15;
            }
            if (both_neighbors_skip && both_neighbors_nrst) {
                score += 15;
            }
        }
    }

    // Increase score when the estimated skip RD-cost satisfies the configured RD threshold
    if (ctx->lpd1_rd_skip_th) {
        const std::uint32_t full_lambda = ctx->full_lambda_md[0];

        const std::uint64_t est_skip_cost = rdCost(
            full_lambda,
            cand_bf->fast_luma_rate +
                static_cast<std::uint64_t>(ctx->mdRateEstCtx->skipFacBits[ctx->skipCoeffCtx][1]),
            cand_bf->full_dist << 4);

        const std::uint64_t th = rdCost(
            full_lambda,
            cand_bf->fast_luma_rate +
                static_cast<std::uint64_t>(ctx->mdRateEstCtx->skipFacBits[ctx->skipCoeffCtx][0]) +
                kInitBitEst,
            static_cast<std::uint64_t>(blk_geom.bheight) * blk_geom.bwidth << 4);

        const bool rd_skip_cond = (est_skip_cost * 100) <
                                  (static_cast<std::uint64_t>(ctx->lpd1_rd_skip_th) * th);

        if (rd_skip_cond) {
            score += 150;
        }
    }

    // At low QP, reduce the skip score more aggressively, especially for luma-dominant input.
    std::uint8_t qp_bias = 20;

    if (ctx->qp_index < 32) {
        score -= (qp_bias * (ctx->is_luma_dominant_input ? 10 : 1));
    } else if (ctx->qp_index < 64) {
        score -= (qp_bias * (ctx->is_luma_dominant_input ? 5 : 0));
    } else if (ctx->qp_index < 128) {
        score -= (qp_bias * (ctx->is_luma_dominant_input ? 3 : 0));
    }
    // Skip TX once the accumulated skip evidence reaches the configured threshold
    return score < ctx->lpd1_skip_tx_score_th;
}

// product_coding_loop.c:6348-:6373 lpd1_blk_skip_luma_rd: the luma-cost-vs-SKIP
// decision. Returns true when SKIP was committed (caller should set
// perform_chroma = false).
bool lpd1BlkSkipLumaRd(FlCtx* ctx, MdCandBf* cand_bf, std::uint64_t y_coeff_bits, std::uint64_t* y_dist) {
    const std::uint64_t lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
    const std::uint8_t  skip_ctx = ctx->skipCoeffCtx;
    const std::uint64_t non_skip_cost = rdCost(
        lambda, y_coeff_bits + static_cast<std::uint64_t>(ctx->mdRateEstCtx->skipFacBits[skip_ctx][0]),
        y_dist[0]);
    const std::uint64_t skip_cost = rdCost(
        lambda, static_cast<std::uint64_t>(ctx->mdRateEstCtx->skipFacBits[skip_ctx][1]), y_dist[1]);

    if (skip_cost * ctx->lpd1_blk_skip_luma_rd_pct < non_skip_cost * 100) {
        cand_bf->y_has_coeff     = 0;
        cand_bf->eob_y[0]        = 0;
        cand_bf->quant_dc_y[0]   = 0;
        cand_bf->block_has_coeff = 0;
        cand_bf->cnt_nz_coeff    = 0;
        // Treat residual SSD as prediction SSD so svt_aom_full_cost is consistent if reached later.
        y_dist[0]                     = y_dist[1];
        cand_bf->transform_type[0]    = 0;  // DCT_DCT
        if (isInterMode(cand_bf->cand->mode)) {
            cand_bf->transform_type_uv = 0;  // DCT_DCT
            cand_bf->cand->transform_type_uv = 0;
        }
        return true;
    }
    return false;
}

// product_coding_loop.c:6385-:6468 lpd1_chroma_energy_skip: the chroma-energy-
// skip decision. The outcome is encoded in *chroma_component; returns true
// when the caller should return immediately (full block SKIP committed).
bool lpd1ChromaEnergySkip(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t cb_origin_in_index,
                          std::uint8_t* chroma_component, std::uint64_t* cb_dist, std::uint64_t* cr_dist,
                          std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits) {
    const bool     cb_in_tx    = (*chroma_component == kFlComponentChroma ||
                                  *chroma_component == kFlComponentChromaCb);
    const bool     cr_in_tx    = (*chroma_component == kFlComponentChroma ||
                                  *chroma_component == kFlComponentChromaCr);
    const std::uint32_t blk_area_uv = static_cast<std::uint32_t>(ctx->geom.bwidth_uv * ctx->geom.bheight_uv);
    const std::uint32_t th_total    = (std::uint32_t)(ctx->lpd1_chroma_skip_energy_th * blk_area_uv) >> 3;
    std::uint32_t       cb_sad      = 0;
    std::uint32_t       cr_sad      = 0;
    if (cb_in_tx) {
        cb_sad = motion::nxmSadKernelHelper(input_pic.u_buf + cb_origin_in_index,
                                            input_pic.u_stride << 1,
                                            cand_bf->pred.u_buf,
                                            cand_bf->pred.u_stride << 1,
                                            ctx->geom.bheight_uv >> 1,
                                            ctx->geom.bwidth_uv);
    }
    if (cr_in_tx) {
        cr_sad = motion::nxmSadKernelHelper(input_pic.v_buf + cb_origin_in_index,
                                            input_pic.v_stride << 1,
                                            cand_bf->pred.v_buf,
                                            cand_bf->pred.v_stride << 1,
                                            ctx->geom.bheight_uv >> 1,
                                            ctx->geom.bwidth_uv);
    }
    // A plane "passes" (-> gets skipped) only when it was in TX and below threshold.
    // Planes already dropped by chroma_complexity_check are treated as passed so branch logic collapses cleanly.
    const bool cb_pass = cb_in_tx ? (cb_sad < th_total) : true;
    const bool cr_pass = cr_in_tx ? (cr_sad < th_total) : true;

    if (cb_pass && cr_pass) {
        if (!cand_bf->y_has_coeff) {
            cand_bf->u_has_coeff = cand_bf->v_has_coeff = 0;
            if (cand_bf->cand->skip_mode_allowed) {
                cand_bf->cand->skip_mode = 1;
            }
            return true;  // caller should return: full SKIP committed
        }
        // Luma has coeffs -> bypass chroma TX only; skip_mode stays false.
        if (cb_in_tx) {
            cand_bf->u_has_coeff          = 0;
            cand_bf->eob_u[0]             = 0;
            cand_bf->quant_dc_u[0]        = 0;
            cb_dist[0]                    = 0;
            cb_dist[1]                    = 0;
            *cb_coeff_bits                = 0;
        }
        if (cr_in_tx) {
            cand_bf->v_has_coeff          = 0;
            cand_bf->eob_v[0]             = 0;
            cand_bf->quant_dc_v[0]        = 0;
            cr_dist[0]                    = 0;
            cr_dist[1]                    = 0;
            *cr_coeff_bits                = 0;
        }
        if (isInterMode(cand_bf->cand->mode)) {
            cand_bf->transform_type_uv = 0;  // DCT_DCT
            cand_bf->cand->transform_type_uv = 0;
        }
        *chroma_component      = kFlComponentLuma;
        ctx->chromaComplexity = kFlComponentLuma;
    } else if (cb_pass && cb_in_tx) {
        // Cb clears threshold -> skip Cb TX, run Cr only.
        cand_bf->u_has_coeff          = 0;
        cand_bf->eob_u[0]             = 0;
        cand_bf->quant_dc_u[0]        = 0;
        cb_dist[0]                    = 0;
        cb_dist[1]                    = 0;
        *cb_coeff_bits                = 0;
        *chroma_component             = kFlComponentChromaCr;
        ctx->chromaComplexity         = kFlComponentChromaCr;
    } else if (cr_pass && cr_in_tx) {
        // Cr clears threshold -> skip Cr TX, run Cb only.
        cand_bf->v_has_coeff          = 0;
        cand_bf->eob_v[0]             = 0;
        cand_bf->quant_dc_v[0]        = 0;
        cr_dist[0]                    = 0;
        cr_dist[1]                    = 0;
        *cr_coeff_bits                = 0;
        *chroma_component             = kFlComponentChromaCb;
        ctx->chromaComplexity         = kFlComponentChromaCb;
    }
    return false;
}

// product_coding_loop.c:8857-:8998 lpd1_try_mds0_bypass (the light-PD1 MDS0
// synthetic GLOBALMV bypass: injects a synthetic GLOBALMV candidate when the
// block is a global-motion-only case, skips the MDS0 fast loop entirely).
// The reference signature is (pcs, ctx, input_pic, loc, cand_bf_ptr_array_base,
// fast_cand_array, fast_candidate_total_count); the port flattens loc to
// input_origin_index (the A4C fold) and takes the carrier directly. The
// neighbor-scan inter_mode_ctx computation (svt_aom_compute_inter_mode_ctx_light)
// is NOT threaded in the lpd1 full loop (no xd/cm) - the inter_mode_ctx value
// rides on the carrier (ctx->interModeCtx); is_inter_ctx is read as-is (stale
// at bypass time, same as the reference).
bool lpd1TryMds0Bypass(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t* fast_candidate_total_count) {
    if (ctx->slice_type == 1 /* I_SLICE */ || !ctx->lpd1_globalmv_bypass_th ||
        ctx->shape != 0 /* PART_N */ || ctx->use_ref_frame_mvs) {
        return false;
    }
    // GLOBALMV needs IDENTITY warp params for L0/R0. gmv_ref = LAST_FRAME = 1.
    const std::int32_t gmv_ref = 1 /* LAST_FRAME */;
    if (ctx->gmParams.wmtype != 0 /* IDENTITY */) {
        return false;
    }
    // ME must have picked (0,0).
    const Mv2 me_mv = ctx->meResults->me_mv_array[ctx->meBlockOffset * ctx->maxRefs];
    if (me_mv.as_int != 0) {
        return false;
    }
    // PD0 residual variance must be low (per-pixel). UINT32_MAX sentinel
    // (PD0 skipped) fails this check.
    const std::uint32_t blk_area = ctx->geom.bwidth * ctx->geom.bheight;
    if (ctx->pd0_mds0_best_cost[ctx->blk_ptr->mds_idx] >=
        static_cast<std::uint32_t>(ctx->lpd1_globalmv_bypass_th) * blk_area) {
        return false;
    }
    // Inject the synthetic GLOBALMV candidate.
    MdCand* cand = &ctx->fast_cand_array[0];
    cand->mode = l16_rdo::GLOBALMV;
    cand->motion_mode = 0 /* SIMPLE_TRANSLATION */;
    cand->mv_as_int[0] = 0;
    cand->ref_frame[0] = gmv_ref;
    cand->ref_frame[1] = -1 /* NONE_FRAME */;
    cand->use_intrabc = 0;
    cand->is_interintra_used = 0;
    cand->tx_depth = 0;
    cand->interp_filters = (ctx->frame_interp_filter == kSwitchable)
        ? 0
        : av1BroadcastInterpFilter(ctx->frame_interp_filter);
    cand->skip_mode_allowed = 0;
    cand->drl_index = 0;
    cand->num_proj_ref = 0;
    cand->pred_mv_as_int[0] = 0;
    cand->wm_params[0] = ctx->gmParams;
    cand->wm_params[1] = ctx->gmParams;

    // Run prediction + distortion.
    MdCandBf* gmv_bf = ctx->cand_bf_ptr_array[0];
    gmv_bf->cand = cand;
    ctx->uv_intra_comp_only = 0;
    ctx->mdStage = 0 /* MD_STAGE_0 */;
    ctx->predTable[1](*ctx, *gmv_bf);

    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_x) + static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride;
    const VarianceFn fn_ptr = mefnVf(ctx->geom.bsize);
    std::uint32_t sse;
    gmv_bf->luma_fast_dist = fn_ptr(gmv_bf->pred.buf, gmv_bf->pred.stride,
                                     input_pic.buf + input_origin_index, input_pic.stride, &sse);
    gmv_bf->full_dist = sse;

    // Compute accurate rate for GLOBALMV.
    const l16_rdo::MdRateEstimationContext* r = ctx->mdRateEstCtx;
    const l16_rdo::MvReferenceFrame rf[2] = {gmv_ref, -1 /* NONE_FRAME */};
    const std::uint32_t mode_context =
        static_cast<std::uint32_t>(l16_rdo::modeContextAnalyzer(ctx->interModeCtx, rf));
    const std::int16_t newmv_ctx = static_cast<std::int16_t>(mode_context & 7 /* NEWMV_CTX_MASK */);
    const std::int16_t zero_mv_ctx =
        static_cast<std::int16_t>((mode_context >> 3 /* GLOBALMV_OFFSET */) & 1 /* GLOBALMV_CTX_MASK */);
    std::uint32_t luma_rate = static_cast<std::uint32_t>(r->newMvModeFacBits[newmv_ctx][1]) +
        static_cast<std::uint32_t>(r->zeroMvModeFacBits[zero_mv_ctx][0]) +
        static_cast<std::uint32_t>(r->intraInterFacBits[ctx->is_inter_ctx][1]);
    gmv_bf->fast_luma_rate = luma_rate;
    gmv_bf->fast_chroma_rate = 0;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];  // EB_8_BIT_MD
    *(gmv_bf->fast_cost) =
        static_cast<std::uint64_t>(rdCost(full_lambda, luma_rate, static_cast<std::uint64_t>(gmv_bf->luma_fast_dist) << 4));

    ctx->mds0_best_idx = 0;
    ctx->mds0_best_cost = *(gmv_bf->fast_cost);
    ctx->performMds1 = 0;
    *fast_candidate_total_count = 1;
    return true;
}

// product_coding_loop.c:5376-:5517 perform_dct_dct_tx_light_pd1 (the light-PD1
// TX execution). The residual kernel runs over the FULL block (blk_geom dims),
// the transform at tx_depth_to_tx_size[0][bsize] (single TU; no depth/TU loop),
// then estimate -> quantize/inv-quantize -> eob write-back -> distortion ->
// coefficient-bits -> transform-type/has-coeff write-back.
void performDctDctTxLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                             std::uint32_t input_origin_index, std::uint64_t* y_coeff_bits,
                             std::uint64_t y_full_distortion[2][2]) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
    const bool is_inter = isInterMode(cand->mode) ? true : false;
    // effective_ac_bias: the pinned build forces acBias == 0.0 (inter_decision.cpp:
    // 2199; ac_bias.c:197-:211 scales 0.0 to 0.0), so the reference's psy-distortion
    // join never fires (product_coding_loop.c:5495-:5498). Documented no-op - not a
    // port of dead code (same fold as the landed performDctDctTx).
    const double effective_ac_bias =
        getEffectiveAcBias(ctx->acBias, ctx->acBiasIsISlice != 0, ctx->acBiasTemporalLayerIndex);
    (void)effective_ac_bias;
    ctx->threeQuadEnergy = 0;

    // Y Residual (whole block; the light-PD1 reference passes blk_geom dims, not
    // the tx size, and the raw strides with no mds_subres_step shift).
    residualKernel(input_pic.buf, input_origin_index, input_pic.stride,
                   cand_bf->pred.buf, 0, cand_bf->pred.stride,
                   reinterpret_cast<std::int16_t*>(cand_bf->residual.buf), 0,
                   cand_bf->residual.stride, ctx->hbd_md != 0,
                   ctx->geom.bwidth, ctx->geom.bheight);

    const entropy::TxSize tx_size = entropy::txDepthToTxSize[0][static_cast<int>(ctx->geom.bsize)];
    const int txbwidth = entropy::txSizeWide[tx_size];
    const int txbheight = entropy::txSizeHigh[tx_size];
    assert(static_cast<int>(tx_size) < 19 /* TX_SIZES_ALL */);
    int pf_shape = ctx->pfShape;

    std::int32_t* quant_coeff_ptr = reinterpret_cast<std::int32_t*>(cand_bf->quant.buf);
    std::int32_t* recon_coeff_ptr = reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf);
    std::int32_t* tx_coeff_y = reinterpret_cast<std::int32_t*>(ctx->txCoeffs.buf);

    // Y: T Q i_q
    ctx->fullLoopLeaves.estimateTransformFn(ctx->fullLoopLeafUser,
                                            reinterpret_cast<const std::int16_t*>(cand_bf->residual.buf),
                                            cand_bf->residual.stride, tx_coeff_y,
                                            static_cast<int>(tx_size), ctx->hbd_md ? 10 : 8,
                                            0 /* DCT_DCT */, 0 /* PLANE_TYPE_Y */, pf_shape,
                                            &ctx->threeQuadEnergy);
    cand_bf->quant_dc_y[0] = ctx->fullLoopLeaves.quantizeInvQuantizeFn(
        ctx->fullLoopLeafUser, tx_coeff_y, quant_coeff_ptr, recon_coeff_ptr,
        ctx->qp_index, 0 /* seg_qp */, static_cast<int>(tx_size), &cand_bf->eob_y[0],
        0 /* COMPONENT_LUMA */, ctx->hbd_md ? 10 : 8, 0 /* DCT_DCT */,
        0 /* lumaTxbSkipContext */, 0 /* lumaDcSignContext */,
        static_cast<int>(cand->mode), full_lambda, false);

    if (cand_bf->eob_y[0] == 0 &&
        (ctx->coeffRateEstLvl >= 2 || ctx->coeffRateEstLvl == 0)) {
        cand_bf->quant_dc_y[0] = 0;
        cand_bf->y_has_coeff = 0;
        y_full_distortion[0][0] = 0;
        y_full_distortion[0][1] = 0;
        *y_coeff_bits = 6000;
        cand_bf->transform_type[0] = 0;   // DCT_DCT
        // For Inter blocks, transform type of chroma follows luma transform type
        if (is_inter) {
            cand_bf->transform_type_uv = 0;
            cand_bf->cand->transform_type_uv = 0;
        }
        return;
    }

    // LUMA DISTORTION
    std::uint32_t bwidth, bheight;
    if (pf_shape) {
        bwidth = std::max<std::uint32_t>((txbwidth >> pf_shape), 4);
        bheight = (txbheight >> pf_shape);
    } else {
        bwidth = txbwidth < 64 ? txbwidth : 32;
        bheight = txbheight < 64 ? txbheight : 32;
    }

    picops::pictureFullDistortion32Single(tx_coeff_y, recon_coeff_ptr,
                                          txbwidth < 64 ? txbwidth : 32,
                                          bwidth, bheight, y_full_distortion[0],
                                          cand_bf->eob_y[0]);
    const int shift = (kFlMaxTxScale - l16_rdo::av1GetTxScaleTab[static_cast<int>(tx_size)]) * 2;
    y_full_distortion[0][0] = rightSignedShift(y_full_distortion[0][0] + ctx->threeQuadEnergy, shift);
    y_full_distortion[0][1] = rightSignedShift(y_full_distortion[0][1] + ctx->threeQuadEnergy, shift);

    // LUMA-ONLY coefficient bits
    const std::uint32_t th = ((txbwidth * txbheight) >> 6);
    if ((ctx->coeffRateEstLvl >= 2 || ctx->coeffRateEstLvl == 0) && cand_bf->eob_y[0] < th) {
        *y_coeff_bits = 6000 + cand_bf->eob_y[0] * 1000;
    } else if (ctx->coeffRateEstLvl == 0) {
        *y_coeff_bits = 6000 + cand_bf->eob_y[0] * 400;
    } else {
        const l16_rdo::TxbEstimateCtx tc = flTxbEstimateCtx(ctx, cand_bf);
        const l16_rdo::TxbCoeffBufs bufs{cand_bf->quant.buf, cand_bf->quant.u_buf, cand_bf->quant.v_buf};
        l16_rdo::TxbEstimateIn in{};
        l16_rdo::TxbEstimateOut out{};
        in.ctx = &tc;
        in.bufs = &bufs;
        in.yOrigin = 0;
        in.cbOrigin = 0;
        in.yEob = cand_bf->eob_y[0];
        in.cbEob = 0;
        in.crEob = 0;
        in.txSize = static_cast<std::int32_t>(tx_size);
        in.txSizeUv = 0;
        in.txType = 0;
        in.txTypeUv = 0;
        in.componentType = 0;   // COMPONENT_LUMA
        l16_rdo::txbEstimateCoeffBits(in, &out);
        *y_coeff_bits = out.y;
    }

    // Update with best_tx_type data
    cand_bf->transform_type[0] = 0;   // DCT_DCT
    cand_bf->y_has_coeff = (cand_bf->eob_y[0] > 0);
    // For Inter blocks, transform type of chroma follows luma transform type
    if (is_inter) {
        cand_bf->transform_type_uv = 0;
        cand_bf->cand->transform_type_uv = 0;
    }
}
// product_coding_loop.c:6473-:6632 full_loop_core_light_pd1 (the light-PD1 full
// loop). The three lpd1 TX-skip decision spans above are real 1:1 ports wired
// here; the TX execution (perform_dct_dct_tx_light_pd1 :5376-:5517) is a real
// port (performDctDctTxLightPd1) wired through the test seam when set
// (ctx->fullLoopLightPd1TxFn), else the real call. The
// !perform_chroma chroma_complexity_check (:6071-:6260) and the chroma execution
// (svt_aom_full_loop_chroma_light_pd1 :2033-:2497) thread through named walls
// (not landed). The hbd luma-compensation arm and the pred / fullCost / skip-arm
// pieces are real.
void fullLoopCoreLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t input_cb_origin_in_index =
        (static_cast<std::uint32_t>(ctx->blk_org_x) >> 1) +
        (static_cast<std::uint32_t>(ctx->blk_org_y) >> 1) * input_pic.u_stride;
    std::uint64_t y_full_distortion[2][2] = {};
    std::uint64_t cb_full_distortion[2][2] = {};
    std::uint64_t cr_full_distortion[2][2] = {};
    std::uint64_t y_coeff_bits = 0;
    std::uint64_t cb_coeff_bits = 0;
    std::uint64_t cr_coeff_bits = 0;
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    cand->skip_mode = 0;
    const bool perform_tx = lpd1ShouldPerformTx(ctx, cand_bf);
    const std::uint8_t recon_needed = ctx->do_md_recon;

    // If need 10bit prediction, perform luma compensation before TX
    if ((perform_tx || recon_needed) && ctx->hbd_md != 0) {
        ctx->mdStage = 0;  // MD_STAGE_0
        ctx->mds_do_chroma = false;
        ctx->uv_intra_comp_only = false;
        ctx->predTable[is_inter ? 1 : 0](*ctx, *cand_bf);
        ctx->mdStage = 3;  // MD_STAGE_3
        ctx->uv_intra_comp_only = true;
        ctx->mds_do_chroma = true;
    }

    if (perform_tx) {
        if (ctx->fullLoopLightPd1TxFn) {
            ctx->fullLoopLightPd1TxFn(ctx->fullLoopLightPd1TxFnUser, ctx, cand_bf, input_origin_index,
                                      &y_coeff_bits, y_full_distortion[0]);
        } else {
            // Real port: bind the landed leaves (P3-4 pattern) then run the port.
            if (!ctx->fullLoopLeaves.estimateTransformFn || !ctx->fullLoopLeaves.quantizeInvQuantizeFn) {
                assert(ctx->fullLoopLeafUser != nullptr &&
                       "P3-11: bindRealFullLoopLeaves(ctx, &quantCarrier) or bind fixture leaves first");
                bindRealFullLoopLeaves(ctx, ctx->fullLoopLeafUser);
            }
            performDctDctTxLightPd1(ctx, cand_bf, input_pic, input_origin_index, &y_coeff_bits,
                                    y_full_distortion);
        }
    } else {
        // TX-skip arm (the reference's else arm)
        cand_bf->eob_y[0]                     = 0;
        cand_bf->quant_dc_y[0]                = 0;
        cand_bf->y_has_coeff                  = 0;
        y_full_distortion[0][0]               = 0;
        y_full_distortion[0][1]               = 0;
        y_coeff_bits                          = 6000;
        cand_bf->transform_type[0]            = 0;  // DCT_DCT
        if (is_inter) {
            cand_bf->transform_type_uv = 0;  // DCT_DCT
            cand_bf->cand->transform_type_uv = 0;
        }
    }

    // Update coeff info based on luma TX so that chroma can take advantage of most accurate info
    cand_bf->block_has_coeff = (cand_bf->y_has_coeff) ? 1 : 0;
    cand_bf->cnt_nz_coeff    = cand_bf->eob_y[0];

    // Skip-prediction (luma-only RD). See lpd1_blk_skip_luma_rd().
    std::uint8_t perform_chroma = cand_bf->block_has_coeff || !(ctx->lpd1_zero_y_coeff_exit);
    if (ctx->lpd1_blk_skip_luma_rd_pct && perform_tx && cand_bf->block_has_coeff &&
        isInterMode(cand->mode)) {
        if (lpd1BlkSkipLumaRd(ctx, cand_bf, y_coeff_bits, y_full_distortion[0])) {
            perform_chroma = false;
        }
    }
    std::uint8_t chroma_component = kFlComponentChroma;
    ctx->chromaComplexity = kFlComponentLuma;

    // If going to skip chroma TX, detect if block is complex in chroma, and if so, force chroma to be performed.
    if (!perform_chroma) {
        if (ctx->lpd1_chroma_detector_level) {
            chroma_component = static_cast<std::uint8_t>(
                chromaComplexityCheckLightPd1(ctx, cand, input_pic, input_cb_origin_in_index));
            if (ctx->lpd1_chroma_detector_level <= 3) {
                ctx->chromaComplexity = chroma_component;
            }
        } else {
            chroma_component = kFlComponentLuma;
        }

        perform_chroma = chroma_component > kFlComponentLuma;
        if (chroma_component == kFlComponentChromaCb || chroma_component == kFlComponentLuma) {
            cr_full_distortion[0][0]   = 0;
            cr_full_distortion[0][1]   = 0;
            cr_coeff_bits              = 0;
            cand_bf->v_has_coeff       = 0;
            cand_bf->eob_v[0]          = 0;
        }
        if (chroma_component == kFlComponentChromaCr || chroma_component == kFlComponentLuma) {
            cb_full_distortion[0][0]   = 0;
            cb_full_distortion[0][1]   = 0;
            cb_coeff_bits              = 0;
            cand_bf->u_has_coeff       = 0;
            cand_bf->eob_u[0]          = 0;
        }
    }
    ctx->lpd1_chroma_comp = recon_needed ? kFlComponentChroma : chroma_component;

    // If no luma coeffs, may skip chroma TX and full cost calc (skip chroma compensation
    // if not needed for recon)
    if (perform_chroma) {
        // If using chroma pred samples in the next chroma complexity detector, need to generate pred samples for all components
        if (!recon_needed) {
            ctx->lpd1_chroma_comp = (ctx->lpd1_chroma_detector_level <= 3) ? kFlComponentChroma : chroma_component;
        }
        // Chroma Prediction
        ctx->predTable[is_inter ? 1 : 0](*ctx, *cand_bf);
        // Per-plane absolute chroma-residual SAD gate (decision encoded in chroma_component; strictly additive towards skip)
        if (ctx->lpd1_chroma_skip_energy_th && ctx->hbd_md == 0 && isInterMode(cand->mode)) {
            if (lpd1ChromaEnergySkip(ctx, cand_bf, input_pic, input_cb_origin_in_index, &chroma_component,
                                     cb_full_distortion[0], cr_full_distortion[0], &cb_coeff_bits,
                                     &cr_coeff_bits)) {
                return;
            }
        }
        if (chroma_component > kFlComponentLuma) {
            // Relative chroma complexity (BD-rate oriented). Skipped when lpd1_chroma_energy_skip() fully bypassed chroma
            if (ctx->lpd1_chroma_detector_level && ctx->lpd1_chroma_detector_level <= 3 &&
                ctx->chromaComplexity != kFlComponentChroma &&
                (ctx->useTxShortcutsMds3 || ctx->lpd1_use_uv_shortcuts_on_y_coeffs)) {
                chromaComplexityCheckPred(ctx, cand_bf, input_pic, input_cb_origin_in_index, 0 /*use_var*/);
            }
            // CHROMA (svt_aom_full_loop_chroma_light_pd1): the real port.
            if (!ctx->fullLoopLeaves.estimateTransformFn || !ctx->fullLoopLeaves.quantizeInvQuantizeFn) {
                assert(ctx->fullLoopLeafUser != nullptr &&
                       "P3-11: bindRealFullLoopLeaves(ctx, &quantCarrier) or bind fixture leaves first");
                bindRealFullLoopLeaves(ctx, ctx->fullLoopLeafUser);
            }
            svtAomFullLoopChromaLightPd1(ctx, cand_bf, input_pic, input_cb_origin_in_index,
                                         0 /* blk_chroma_origin_index */,
                                         chroma_component, ctx->qp_index,
                                         cb_full_distortion, cr_full_distortion,
                                         &cb_coeff_bits, &cr_coeff_bits);
        } // chroma_component > COMPONENT_LUMA
        cand_bf->block_has_coeff = (cand_bf->y_has_coeff || cand_bf->u_has_coeff || cand_bf->v_has_coeff) ? 1 : 0;
        const l16_rdo::FullCostCtx fc = flFullCostCtx(ctx);
        l16_rdo::FullCostCand fcc = flFullCostCand(cand_bf);
        l16_rdo::FullCostOut out{};
        l16_rdo::fullCost(fc, &fcc, ctx->full_lambda_md[0], y_full_distortion, cb_full_distortion,
                          cr_full_distortion, y_coeff_bits, cb_coeff_bits, cr_coeff_bits, &out);
        flWriteBackCostCand(cand_bf, fcc);
        if (cand_bf->full_cost) *cand_bf->full_cost = out.fullCost;
        if (cand_bf->full_cost_ssim) *cand_bf->full_cost_ssim = out.fullCostSsim;
        cand_bf->total_rate = out.totalRate;
        cand_bf->full_dist = out.fullDist;
    } else {
        // Only need chroma pred if generating recon
        if (ctx->lpd1_chroma_comp > kFlComponentLuma) {
            ctx->predTable[is_inter ? 1 : 0](*ctx, *cand_bf);
        }
        cand_bf->u_has_coeff = cand_bf->v_has_coeff = 0;
        if (cand->skip_mode_allowed) {
            cand->skip_mode = 1;
        }
    }
}

// product_coding_loop.c:6772-:6962 full_loop_core (single-DCT arm).
void fullLoopCore(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_origin_index) {
    if (!ctx->fullLoopLeaves.estimateTransformFn || !ctx->fullLoopLeaves.quantizeInvQuantizeFn ||
        !ctx->fullLoopLeaves.invTransformReconFn) {
        assert(ctx->fullLoopLeafUser != nullptr &&
               "P3-4: bindRealFullLoopLeaves(ctx, &quantCarrier) or bind fixture leaves first");
        bindRealFullLoopLeaves(ctx, ctx->fullLoopLeafUser);
    }
    MdCand* cand = cand_bf->cand;
    const std::uint32_t input_cb_origin_in_index =
        (static_cast<std::uint32_t>(ctx->blk_org_x) >> 1) +
        (static_cast<std::uint32_t>(ctx->blk_org_y) >> 1) * input_pic.u_stride;
    std::uint64_t y_full_distortion[2][2] = {};
    std::uint64_t cb_full_distortion[2][2] = {};
    std::uint64_t cr_full_distortion[2][2] = {};
    std::uint64_t y_coeff_bits = 0, cb_coeff_bits = 0, cr_coeff_bits = 0;
    const std::uint32_t full_lambda = ctx->full_lambda_md[0];
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    cand_bf->full_dist = 0;
    cand->skip_mode = 0;
    if (isInterMode(cand->mode)) {
        // opt_non_translation_motion_mode: P3-4 named gate (WM/OBMC MDS
        // refinement is not carried; the fixture candidates are SIMPLE).
        if (ctx->mds_do_chroma || ctx->mds_do_ifs || cand_bf->valid_luma_pred == 0 || ctx->needHbdCompMds3) {
            ctx->predTable[1](*ctx, *cand_bf);
            cand_bf->valid_luma_pred = 1;
        }
    } else if (ctx->mds_do_chroma || ctx->needHbdCompMds3) {
        assert(cand_bf->valid_luma_pred);
        ctx->uv_intra_comp_only = ctx->needHbdCompMds3 ? 0 : 1;
        ctx->predTable[cand->use_intrabc ? 1 : 0](*ctx, *cand_bf);
    }
    cand_bf->y_has_coeff = 0;
    cand_bf->u_has_coeff = 0;
    cand_bf->v_has_coeff = 0;
    std::uint8_t start_tx_depth = 0;
    std::uint8_t end_tx_depth = 0;
    getStartEndTxDepth(ctx, cand_bf, &start_tx_depth, &end_tx_depth);
    ctx->mds_subres_step = (ctx->isSubresSafe == 1) ? ctx->mds_subres_step : 0;
    if (is_inter) {
        residualKernel(
            input_pic.buf, input_origin_index, input_pic.stride << ctx->mds_subres_step, cand_bf->pred.buf, 0,
            cand_bf->pred.stride << ctx->mds_subres_step, reinterpret_cast<std::int16_t*>(cand_bf->residual.buf), 0,
            cand_bf->residual.stride, false, ctx->geom.bwidth, ctx->geom.bheight >> ctx->mds_subres_step);
    }
    if (ctx->geom.sq_size <= 64 && start_tx_depth == 0 && end_tx_depth == 0 &&
        searchDctDctOnly(*ctx, *cand_bf, 0, is_inter ? 1 : 0)) {
        std::uint8_t tx_search_skip_flag = 0;
        if (ctx->performMds1 && ctx->mdStage == kFlMdStage3 && ctx->txShortcutBypassTxTh && !cand_bf->block_has_coeff &&
            ((cand_bf->luma_fast_dist * ctx->txShortcutBypassTxTh) <
             (std::uint32_t)(ctx->geom.bheight * ctx->geom.bwidth * ctx->qp_index))) {
            tx_search_skip_flag = 1;
        }
        performDctDctTx(ctx, cand_bf, input_pic, tx_search_skip_flag, static_cast<std::uint32_t>(ctx->qp_index),
                        &y_coeff_bits, y_full_distortion);
    } else {
        performTxPartitioning(ctx, cand_bf, input_pic, start_tx_depth, end_tx_depth,
                              static_cast<std::uint32_t>(ctx->qp_index), &y_coeff_bits, y_full_distortion);
    }
    cand_bf->block_has_coeff = cand_bf->y_has_coeff ? 1 : 0;
    const std::uint16_t txb_count = entropy::txBlocksPerDepth[static_cast<int>(ctx->geom.bsize)][cand->tx_depth];
    cand_bf->cnt_nz_coeff = 0;
    for (std::uint8_t txb_itr = 0; txb_itr < txb_count; txb_itr++) {
        cand_bf->cnt_nz_coeff += cand_bf->eob_y[txb_itr];
    }
    // CHROMA
    if (ctx->mds_do_chroma) {
        assert(ctx->has_uv && ctx->uv_mode <= kChromaMode1);
        ctx->chromaComplexity = 0 /* COMPONENT_LUMA */;
        ctx->cflComplexity = 0 /* COMPONENT_LUMA */;
        if ((ctx->cflEnabled && ctx->cflCplxTh) ||
            (ctx->txShortcutChromaDetectorLevel && ctx->mdStage == kFlMdStage3 &&
             (ctx->txShortcutApplyPfOnCoeffs || ctx->useTxShortcutsMds3))) {
            chromaComplexityCheckPred(ctx, cand_bf, input_pic, input_cb_origin_in_index, 1 /*use_var*/);
        }
        const std::uint16_t cb_qindex = ctx->qp_index;
        bool cfl_performed = false;
        if (!ctx->cflCplxTh || ctx->chromaComplexity == kFlComponentChroma) {
            if (!is_inter && ctx->mdStage == kFlMdStage3 && ctx->cflEnabled &&
                std::max<std::uint32_t>(ctx->geom.bheight, ctx->geom.bwidth) <= 32) {
                // Test CFL: recon luma + form pred_buf_q3, loop over alphas and
                // find the best CFL params, compare CFL cost to the best non-CFL
                // chroma mode and select best.
                cflPrediction(ctx, cand_bf, input_pic, input_cb_origin_in_index, 0);
                cfl_performed = true;
                ctx->cfl_prediction_fired = 1;
            }
        }
        if (!is_inter) {
            // The intra luma residual is computed inside perform_dct_dct_tx; the
            // chroma residual is always computed here at the chroma block origin.
        }
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                                     cand_bf->pred.u_buf, 0, cand_bf->pred.u_stride,
                                     reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), 0,
                                     cand_bf->residual.u_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        residualKernel(input_pic.v_buf, input_cb_origin_in_index, input_pic.v_stride,
                                     cand_bf->pred.v_buf, 0, cand_bf->pred.v_stride,
                                     reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), 0,
                                     cand_bf->residual.v_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, kFlComponentChroma, cb_qindex,
                         cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits, true);
        if (cfl_performed) {
            // If CFL is performed, check independent chroma vs. CFL. If independent
            // chroma data is unavailable, update the chroma fast rate, since the rate
            // computed at MDS0 assumes UV_DC_PRED is used.
            if (ctx->indUvAvail) {
                checkBestIndependentCfl(ctx, cand_bf, input_pic, input_cb_origin_in_index, 0,
                                        static_cast<std::uint8_t>(cb_qindex),
                                        cb_full_distortion, cr_full_distortion,
                                        &cb_coeff_bits, &cr_coeff_bits);
            } else {
                cand_bf->fast_chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, true);
            }
        }
    }
    cand_bf->block_has_coeff = (cand_bf->y_has_coeff || cand_bf->u_has_coeff || cand_bf->v_has_coeff) ? 1 : 0;

    // svt_aom_full_cost (rd_cost.c:1349-1470).
    const l16_rdo::FullCostCtx fc = flFullCostCtx(ctx);
    l16_rdo::FullCostCand fcc = flFullCostCand(cand_bf);
    l16_rdo::FullCostOut out{};
    l16_rdo::fullCost(fc, &fcc, full_lambda, y_full_distortion, cb_full_distortion, cr_full_distortion, y_coeff_bits,
                      cb_coeff_bits, cr_coeff_bits, &out);
    flWriteBackCostCand(cand_bf, fcc);
    // P4-3c: full_cost's skip / skip_mode adoption zeroes the coefficient
    // state; the decoded reconstruction of that syntax is the prediction, so
    // reset the winner's recon planes to pred. (The reference leaves
    // cand_bf->recon at the non-skip reconstruction; the port's recon
    // contract is decode-side: dtrace9 digests + carried recon.)
    if (isInterMode(cand->mode) && cand_bf->block_has_coeff == 0) {
        const int bw = static_cast<int>(ctx->geom.bwidth);
        const int bh = static_cast<int>(ctx->geom.bheight);
        for (int i = 0; i < bh; ++i) {
            std::memcpy(cand_bf->recon.buf + i * cand_bf->recon.stride,
                        cand_bf->pred.buf + i * cand_bf->pred.stride, static_cast<std::size_t>(bw));
        }
        if (ctx->mds_do_chroma) {
            const int bwUv = static_cast<int>(ctx->geom.bwidth_uv);
            const int bhUv = static_cast<int>(ctx->geom.bheight_uv);
            for (int i = 0; i < bhUv; ++i) {
                std::memcpy(cand_bf->recon.u_buf + i * cand_bf->recon.u_stride,
                            cand_bf->pred.u_buf + i * cand_bf->pred.u_stride, static_cast<std::size_t>(bwUv));
                std::memcpy(cand_bf->recon.v_buf + i * cand_bf->recon.v_stride,
                            cand_bf->pred.v_buf + i * cand_bf->pred.v_stride, static_cast<std::size_t>(bwUv));
            }
        }
    }
    if (cand_bf->full_cost) *cand_bf->full_cost = out.fullCost;
    if (cand_bf->full_cost_ssim) *cand_bf->full_cost_ssim = out.fullCostSsim;
    cand_bf->total_rate = out.totalRate;
    cand_bf->full_dist = out.fullDist;
}

// md_process.c:767-:791 svt_aom_reset_mode_decision.
void resetModeDecision(FlCtx* ctx, const MdTileGroupInfo& tile_group, int tile_cols, std::uint8_t pcs_hbd_md,
                       std::uint8_t pic_bypass_encdec, const MdPcsNa& nas, std::uint32_t segment_index) {
    ctx->hbd_md = pcs_hbd_md;
    // Reset MD rate Estimation table to initial values by copying from md_rate_est_ctx
    // (the md_rate_est_ctx pointer wall threads as nothing - the carriers
    // hold the consumed tables directly).

    // Reset Neighbor Arrays at start of new Segment / Picture
    if (segment_index == 0) {
        for (std::uint16_t r = tile_group.tile_group_tile_start_y; r < tile_group.tile_group_tile_end_y; r++) {
            for (std::uint16_t c = tile_group.tile_group_tile_start_x; c < tile_group.tile_group_tile_end_x; c++) {
                const std::uint16_t tile_idx = static_cast<std::uint16_t>(c + r * tile_cols);
                // svt_aom_reset_mode_decision_neighbor_arrays (md_process.c
                // :692-:720) at this tile: the depth walk over the two
                // slots (the landed neighborArrayUnitReset), the 8-bit /
                // 16-bit gates verbatim.
                for (std::uint8_t depth = 0; depth < kNaTotCnt; depth++) {
                    neighborArrayUnitReset(nas.mdleaf_partition_na[depth]);
                    if (pcs_hbd_md != 1 /* EB_10_BIT_MD */) {
                        neighborArrayUnitReset(nas.md_luma_recon_na[depth]);
                        neighborArrayUnitReset(nas.md_tx_depth_1_luma_recon_na[depth]);
                        neighborArrayUnitReset(nas.md_tx_depth_2_luma_recon_na[depth]);
                        neighborArrayUnitReset(nas.md_cb_recon_na[depth]);
                        neighborArrayUnitReset(nas.md_cr_recon_na[depth]);
                    }
                    if (pcs_hbd_md > 0 /* EB_8_BIT_MD */ || pic_bypass_encdec) {
                        neighborArrayUnitReset(nas.md_luma_recon_na_16bit[depth]);
                        neighborArrayUnitReset(nas.md_tx_depth_1_luma_recon_na_16bit[depth]);
                        neighborArrayUnitReset(nas.md_tx_depth_2_luma_recon_na_16bit[depth]);
                        neighborArrayUnitReset(nas.md_cb_recon_na_16bit[depth]);
                        neighborArrayUnitReset(nas.md_cr_recon_na_16bit[depth]);
                    }

                    neighborArrayUnitReset(nas.md_y_dcs_na[depth]);
                    neighborArrayUnitReset(nas.md_tx_depth_1_luma_dc_sign_level_coeff_na[depth]);
                    neighborArrayUnitReset(nas.md_cb_dc_sign_level_coeff_na[depth]);
                    neighborArrayUnitReset(nas.md_cr_dc_sign_level_coeff_na[depth]);
                    neighborArrayUnitReset(nas.md_txfm_context_array[depth]);
                }
                (void)tile_idx;
            }
        }
    }
    // each segment inherits the bypass encdec from the picture level
    ctx->bypass_encdec = pic_bypass_encdec;
}

// md_process.c:796-:812 svt_aom_mode_decision_configure_sb.
void modeDecisionConfigureSb(FlCtx* ctx, std::uint8_t sb_qp, std::uint8_t me_sb_qp, const LambdaAssignPcs& pcs) {
    /* Note(CHKN) : when Qp modulation varies QP on a sub-SB(CU) basis,  Lamda has to change based on Cu->QP , and then this code has to move inside the CU loop in MD */

    // Lambda Assignement
    ctx->qp_index = (pcs.delta_q_present || pcs.r0_delta_qp_md) ? sb_qp : pcs.base_q_idx;

    ctx->me_q_index = me_sb_qp;

    // av1_lambda_assign_md (md_process.c:730-:765) through the landed
    // av1LambdaAssignMd; the LambdaAssignCtx window bridges the FlCtx
    // lambda arrays.
    LambdaAssignCtx lam;
    lam.qp_index = ctx->qp_index;
    lam.me_q_index = ctx->me_q_index;
    lam.full_lambda_md[0] = ctx->full_lambda_md[0];
    lam.full_lambda_md[1] = ctx->full_lambda_md[1];
    lam.fast_lambda_md[0] = ctx->fast_lambda_md[0];
    lam.fast_lambda_md[1] = ctx->fast_lambda_md[1];
    lam.full_sb_lambda_md[0] = ctx->full_sb_lambda_md[0];
    lam.full_sb_lambda_md[1] = ctx->full_sb_lambda_md[1];
    av1LambdaAssignMd(pcs, &lam);
    ctx->full_lambda_md[0] = lam.full_lambda_md[0];
    ctx->full_lambda_md[1] = lam.full_lambda_md[1];
    ctx->fast_lambda_md[0] = lam.fast_lambda_md[0];
    ctx->fast_lambda_md[1] = lam.fast_lambda_md[1];
    ctx->full_sb_lambda_md[0] = lam.full_sb_lambda_md[0];
    ctx->full_sb_lambda_md[1] = lam.full_sb_lambda_md[1];

    ctx->hbd_pack_done = 0;
}

// ---------------------------------------------------------------------------
// P3-10: the md_encode_block family (product_coding_loop.c:8261-:9632).
// 1:1 port; the heavy walls thread through EncodeBlockWalls.
// ---------------------------------------------------------------------------

// product_coding_loop.c:1356-:1377 sort_fast_cost_based_candidates.
void sortFastCostBasedCandidates(FlCtx* ctx, std::uint32_t start_idx, std::uint32_t count,
                                 std::uint32_t* cand_buff_indices) {
    MdCandBf** buffer_ptr_array = ctx->cand_bf_ptr_array;
    const std::uint32_t input_buffer_end_idx = start_idx + count - 1;
    for (std::uint32_t i = 0; i < count; ++i) cand_buff_indices[i] = start_idx + i;
    for (std::uint32_t i = 0; i < count - 1; ++i) {
        for (std::uint32_t j = i + 1; j < count; ++j) {
            if (*(buffer_ptr_array[cand_buff_indices[j]]->fast_cost) <
                *(buffer_ptr_array[cand_buff_indices[i]]->fast_cost)) {
                const std::uint32_t tmp = cand_buff_indices[i];
                cand_buff_indices[i] = cand_buff_indices[j];
                cand_buff_indices[j] = tmp;
            }
        }
    }
    (void)input_buffer_end_idx;
}

// product_coding_loop.c:1379-:1393 sort_full_cost_based_candidates.
void sortFullCostBasedCandidates(FlCtx* ctx, std::uint32_t num_of_cand_to_sort,
                                 std::uint32_t* cand_buff_indices) {
    MdCandBf** buffer_ptr_array = ctx->cand_bf_ptr_array;
    for (std::uint32_t i = 0; i < num_of_cand_to_sort - 1; ++i) {
        for (std::uint32_t j = i + 1; j < num_of_cand_to_sort; ++j) {
            if (*(buffer_ptr_array[cand_buff_indices[j]]->full_cost) <
                *(buffer_ptr_array[cand_buff_indices[i]]->full_cost)) {
                const std::uint32_t tmp = cand_buff_indices[i];
                cand_buff_indices[i] = cand_buff_indices[j];
                cand_buff_indices[j] = tmp;
            }
        }
    }
}

// product_coding_loop.c:1395-:1407 construct_best_sorted_arrays_md_stage_3.
void constructBestSortedArraysMdStage3(FlCtx* ctx, std::uint32_t* best_candidate_index_array) {
    std::uint32_t best_candi = 0;
    for (std::uint8_t class_i = 0; class_i < kCandClassTotal; ++class_i) {
        for (std::uint32_t candi = 0; candi < ctx->mdStage3Count[class_i]; ++candi) {
            best_candidate_index_array[best_candi++] = ctx->candBuffIndices[class_i][candi];
        }
    }
    assert(best_candi == ctx->md_stage_3_total_count);
}

// product_coding_loop.c:1413-:1446 perform_ind_uv_search_last_mds.
bool performIndUvSearchLastMds(FlCtx* ctx, MdCandBf** buffer_ptr_array, std::uint32_t* best_cand_idx_array) {
    const std::uint32_t mds3_cand_count = ctx->md_stage_3_total_count;
    std::uint16_t mds3_intra_count = 0;
    std::uint64_t best_intra_cost = kMaxModeCost;
    std::uint64_t best_inter_cost = kMaxModeCost;
    for (std::uint32_t i = 0; i < mds3_cand_count; ++i) {
        const std::uint32_t id = best_cand_idx_array[i];
        const bool is_inter = (isInterMode(buffer_ptr_array[id]->cand->mode) ||
                               buffer_ptr_array[id]->cand->use_intrabc);
        // If independent chroma search is to be skipped when there is only UV_DC_PRED modes, don't count UV_DC_PRED
        mds3_intra_count += (!is_inter &&
                            (!ctx->skip_ind_uv_if_only_dc ||
                             buffer_ptr_array[id]->cand->uv_mode != l16_rdo::UV_DC_PRED))
                               ? 1
                               : 0;
        if (is_inter) {
            if (*buffer_ptr_array[id]->full_cost < best_inter_cost) {
                best_inter_cost = *buffer_ptr_array[id]->full_cost;
            }
        } else {
            if (*buffer_ptr_array[id]->full_cost < best_intra_cost) {
                best_intra_cost = *buffer_ptr_array[id]->full_cost;
            }
        }
    }
    // Update md_stage_3_total_intra_count based on inter/intra cost deviation
    if (ctx->inter_vs_intra_cost_th &&
        (best_inter_cost * ctx->inter_vs_intra_cost_th) < (best_intra_cost * 100)) {
        mds3_intra_count = 0;
    }
    return (mds3_intra_count > 0);
}

// product_coding_loop.c:8107-:8158 compute_lpd0_cost_allintra.
std::uint32_t computeLpd0CostAllintra(FlCtx* ctx) {
    const std::uint32_t qp = ctx->staticConfigQp;
    std::uint32_t q_weight = 0, q_weight_denom = 0;
    l16_rdo::mode_config::getQpBasedThScalingFactors(ctx->lpd0QpBasedThScaling != 0, &q_weight,
                                                   &q_weight_denom, qp);
    const std::int32_t blk_org_x = ctx->blk_org_x - ctx->sb_origin_x;
    const std::int32_t blk_org_y = ctx->blk_org_y - ctx->sb_origin_y;
    int blk_idx = 0, sub_idx[4] = {0, 0, 0, 0};
    l16_rdo::getBlkVarMap(ctx->geom.sq_size, blk_org_x, blk_org_y, &blk_idx, sub_idx);
    const std::uint16_t* sb_var = ctx->sbVar;
    const std::uint32_t blk_var = sb_var[blk_idx];
    const std::uint32_t blk_size = ctx->geom.sq_size;
    const std::uint32_t area = blk_size * blk_size;
    std::uint32_t bias = 1000;
    if (blk_size == 64) {
        const std::uint32_t abs_th = (100 * q_weight + (q_weight_denom >> 1)) / q_weight_denom;
        bias += 50 * std::min<std::uint32_t>(blk_var / abs_th, 10);
    } else if (blk_size >= 16) {
        std::uint32_t min_var = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t max_var = 0;
        for (int i = 0; i < 4; ++i) {
            const std::uint32_t v = sb_var[sub_idx[i]];
            min_var = std::min(min_var, v);
            max_var = std::max(max_var, v);
        }
        const std::uint32_t spread_var = max_var - min_var;
        const std::uint32_t abs_th = (400 * q_weight + (q_weight_denom >> 1)) / q_weight_denom;
        bias += 25 * std::min<std::uint32_t>(blk_var / abs_th, 10);
        const std::uint32_t peak_th = (25 * q_weight + (q_weight_denom >> 1)) / q_weight_denom;
        bias += 10 * std::min<std::uint32_t>(spread_var / peak_th, 10);
    } else {
        const std::uint32_t abs_th = (25 * q_weight + (q_weight_denom >> 1)) / q_weight_denom;
        bias += 40 * std::min<std::uint32_t>(blk_var / abs_th, 10);
    }
    return (area * bias) / 1000;
}

// product_coding_loop.c:8183-:8256 compute_lpd0_cost_inter: the per-candidate
// ME-variance fold over the current SB's me_results (the zero-MV LAST fallback
// when no candidate is found). The scaling no-op (width-match arm) is the
// pinned build's behavior: ref_pic is pre-resolved via ctx->refPicArr.
void computeLpd0CostInter(FlCtx* ctx, const PicBuf& input_pic) {
    // The me_block_offset (the 32x32-grid PU index) drives the me_cand / mv
    // lookup; the me_sb_addr is the current SB (pre-resolved meResults).
    ctx->meBlockOffset = l16_rdo::getMeBlockOffset(
        ctx->blk_org_x, ctx->blk_org_y, static_cast<l16_rdo::BlockSize>(ctx->geom.bsize),
        ctx->enableMe8x8 != 0, ctx->enableMe16x16 != 0);
    ctx->meCandOffset = ctx->meBlockOffset * ctx->max_cand;

    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);
    std::uint8_t* const src_y = input_pic.buf + input_origin_index;

    const MdMeSbResults* me_results = ctx->meResults;
    const std::uint8_t total_me_cnt = me_results->total_me_candidate_index[ctx->meBlockOffset];
    const l16_rdo::MeCandidate* me_block_results = &me_results->me_candidate_array[ctx->meCandOffset];
    const std::uint8_t max_refs = ctx->maxRefs;
    const std::uint8_t max_l0 = ctx->maxL0;
    const VarianceFn fn_vf = mefnVf(ctx->geom.bsize);

    std::uint64_t best_cost = static_cast<std::uint64_t>(~0);
    std::uint8_t cand_count = 0;

    for (std::uint8_t me_idx = 0; me_idx < total_me_cnt; ++me_idx) {
        const l16_rdo::MeCandidate* me_cand = &me_block_results[me_idx];
        const std::uint8_t direction = me_cand->direction;
        if (direction == 2 /* BI_PRED */) {
            continue;
        }
        const std::uint8_t list_idx = direction;
        const std::uint8_t ref_idx = direction ? me_cand->refIdxL1 : me_cand->refIdxL0;

        const std::uint32_t mv_arr_idx = ctx->meBlockOffset * max_refs + (direction ? max_l0 : 0) + ref_idx;
        std::int16_t mv_x = me_results->me_mv_array[mv_arr_idx].x * 8;
        std::int16_t mv_y = me_results->me_mv_array[mv_arr_idx].y * 8;

        // get_ref_frame_type + get_ref_pic_buffer + the scaling no-op: the
        // port resolves the ref via the pre-resolved ctx->refPicArr[list][ref]
        // (the S4/S5 park convention). The reference's scaling no-op is the
        // pinned build's width-match arm (no down-scaling in this build).
        const PicBuf& ref_pic = *ctx->refPicArr[list_idx][ref_idx];

        clipMvOnPicBoundary(ctx->blk_org_x, ctx->blk_org_y, static_cast<std::int32_t>(ctx->geom.bwidth),
                            static_cast<std::int32_t>(ctx->geom.bheight),
                            static_cast<std::int32_t>(ref_pic.max_width),
                            static_cast<std::int32_t>(ref_pic.max_height), ref_pic.border,
                            &mv_x, &mv_y);

        const std::int32_t ref_origin_index = (ctx->blk_org_x + (mv_x >> 3)) +
                                             (ctx->blk_org_y + (mv_y >> 3)) * ref_pic.stride;

        std::uint32_t sse = 0;
        const std::uint64_t cost = fn_vf(ref_pic.buf + ref_origin_index, ref_pic.stride,
                                         src_y, input_pic.stride, &sse);

        if (cost < best_cost) {
            best_cost = cost;
        }

        // Mirror the candidate cap in inject_new_candidates_light_pd0
        if (++cand_count > 2) {
            break;
        }
    }

    // Fallback: zero-MV on LAST (mirrors inject_zz_backup_candidate) when no candidate found
    if (best_cost == static_cast<std::uint64_t>(~0)) {
        const PicBuf& ref_pic = *ctx->refPicArr[0][0];   // REF_LIST_0 / 0

        const std::int32_t ref_origin_index =
            ctx->blk_org_x + ctx->blk_org_y * ref_pic.stride;
        std::uint32_t sse = 0;
        best_cost = fn_vf(ref_pic.buf + ref_origin_index, ref_pic.stride,
                           src_y, input_pic.stride, &sse);
    }

    // Compute block cost from best variance (same formula as original VLPD0 path)
    ctx->blk_ptr->cost = computeLpd0CostFromVariance(ctx, static_cast<std::uint32_t>(best_cost));
    ctx->pd0_mds0_best_cost[ctx->blk_ptr->mds_idx] = static_cast<std::uint32_t>(best_cost);
}

// product_coding_loop.c:8163-:8175 compute_lpd0_cost_from_variance (VLPD0/allintra).
// The variance -> cost fold: lambda / area / partition_rate / noise floor.
std::uint64_t computeLpd0CostFromVariance(FlCtx* ctx, std::uint32_t variance) {
    constexpr std::uint32_t kVlpd0NoiseShift = 10;  // product_coding_loop.c:8161
    const std::uint32_t lambda = ctx->full_sb_lambda_md[0 /* EB_8_BIT_MD */];
    const std::uint32_t area = static_cast<std::uint32_t>(ctx->geom.bwidth) *
                               static_cast<std::uint32_t>(ctx->geom.bheight);
    const std::uint32_t partition_rate =
        static_cast<std::uint32_t>(ctx->mdRateEstCtx->partitionFacBits[0][l16_rdo::PARTITION_NONE]);
    const std::uint32_t noise = lambda >> kVlpd0NoiseShift;
    const std::uint32_t var_pp = variance / area;
    const std::uint64_t dist = static_cast<std::uint64_t>(var_pp < noise ? var_pp : noise) * area;
    return static_cast<std::uint64_t>(rdCost(lambda, partition_rate, dist));
}

// product_coding_loop.c:9099-:9227 non_normative_txs (the non-conformant
// 2x2 half-Tx path). The two half-Tx loops (h = tx_size_high / 2 over
// tx_size_wide, v = tx_size_wide / 2 over tx_size_high) reuse the full-loop
// leaf seams (estimateTransformFn / quantizeInvQuantizeFn). The reference
// initialises min_nz_h / min_nz_v to (uint16)~0, then takes the MIN of the
// quantized eob per half-Tx. The residual is read straight through the
// int16/int32-through-byte-pointer convention; tx_coeffs / quant / rec_coeff
// follow the same convention. The block_has_coeff == 0 gate is a no-op.
void nonNormativeTxs(FlCtx* ctx, const MdCandBf* cand_bf) {
    const MdCand* cand = cand_bf->cand;
    const bool is_inter = (isInterMode(cand->mode) || cand->use_intrabc) ? true : false;
    ctx->min_nz_h = static_cast<std::uint16_t>(~0);
    ctx->min_nz_v = static_cast<std::uint16_t>(~0);

    if (!cand_bf->block_has_coeff) {
        return;
    }

    const int bsize = static_cast<int>(ctx->geom.bsize);
    const std::uint8_t bit_depth = ctx->hbd_md ? 10 : 8;

    {
        // 2 * Tx-2NxN (h-parts): tx_size_high / 2 over tx_size_wide.
        ctx->txb_1d_offset = 0;
        entropy::TxSize tx_size = entropy::txDepthToTxSize[0][bsize];
        const int txbwidth  = entropy::txSizeWide[tx_size];
        const int txbheight = entropy::txSizeHigh[tx_size] >> 1;
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_64X32;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_32X16;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_16X8;
        } else if (tx_size == entropy::TX_8X8) {
            tx_size = entropy::TX_8X4;
        } else {
            assert(0);
        }

        const auto& tx_org = txOrg[bsize][is_inter ? 1 : 0][0][0];

        for (int h_part = 0; h_part < 2; h_part++) {
            const std::uint16_t txb_origin_x = static_cast<std::uint16_t>(tx_org.x);
            const std::uint16_t txb_origin_y = static_cast<std::uint16_t>(tx_org.y + txbheight * h_part);
            const std::uint32_t txb_origin_index = txb_origin_x + (txb_origin_y * cand_bf->residual.stride);

            ctx->threeQuadEnergy = 0;
            ctx->fullLoopLeaves.estimateTransformFn(
                ctx->fullLoopLeafUser,
                reinterpret_cast<const std::int16_t*>(cand_bf->residual.buf) + txb_origin_index,
                cand_bf->residual.stride,
                reinterpret_cast<std::int32_t*>(ctx->txCoeffs.buf) + ctx->txb_1d_offset,
                static_cast<int>(tx_size), bit_depth, 0 /* DCT_DCT */, 0 /* PLANE_TYPE_Y */,
                ctx->pfShape, &ctx->threeQuadEnergy);

            std::uint16_t eob_txt = 0;
            ctx->fullLoopLeaves.quantizeInvQuantizeFn(
                ctx->fullLoopLeafUser,
                reinterpret_cast<const std::int32_t*>(ctx->txCoeffs.buf) + ctx->txb_1d_offset,
                reinterpret_cast<std::int32_t*>(cand_bf->quant.buf) + ctx->txb_1d_offset,
                reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf) + ctx->txb_1d_offset,
                ctx->blk_ptr->qindex, 0 /* seg_qp */, static_cast<int>(tx_size), &eob_txt,
                0 /* COMPONENT_LUMA */, bit_depth, 0 /* DCT_DCT */,
                0 /* txb_skip_context */, 0 /* dc_sign_context */,
                static_cast<int>(cand->mode), 0 /* lambda */, false);

            ctx->txb_1d_offset += static_cast<std::uint32_t>(txbwidth * txbheight);
            ctx->min_nz_h = static_cast<std::uint16_t>(std::min<std::uint32_t>(eob_txt, ctx->min_nz_h));
        }
    }

    {
        // 2 * Tx-2NxN (v-parts): tx_size_wide / 2 over tx_size_high.
        ctx->txb_1d_offset = 0;
        entropy::TxSize tx_size = entropy::txDepthToTxSize[0][bsize];
        const int txbwidth  = entropy::txSizeWide[tx_size] >> 1;
        const int txbheight = entropy::txSizeHigh[tx_size];
        if (tx_size == entropy::TX_64X64) {
            tx_size = entropy::TX_32X64;
        } else if (tx_size == entropy::TX_32X32) {
            tx_size = entropy::TX_16X32;
        } else if (tx_size == entropy::TX_16X16) {
            tx_size = entropy::TX_8X16;
        } else if (tx_size == entropy::TX_8X8) {
            tx_size = entropy::TX_4X8;
        } else {
            assert(0);
        }

        const auto& tx_org = txOrg[bsize][is_inter ? 1 : 0][0][0];

        for (int v_part = 0; v_part < 2; v_part++) {
            const std::uint16_t txb_origin_x = static_cast<std::uint16_t>(tx_org.x + txbwidth * v_part);
            const std::uint16_t txb_origin_y = static_cast<std::uint16_t>(tx_org.y);
            const std::uint32_t txb_origin_index = txb_origin_x + (txb_origin_y * cand_bf->residual.stride);

            ctx->threeQuadEnergy = 0;
            ctx->fullLoopLeaves.estimateTransformFn(
                ctx->fullLoopLeafUser,
                reinterpret_cast<const std::int16_t*>(cand_bf->residual.buf) + txb_origin_index,
                cand_bf->residual.stride,
                reinterpret_cast<std::int32_t*>(ctx->txCoeffs.buf) + ctx->txb_1d_offset,
                static_cast<int>(tx_size), bit_depth, 0 /* DCT_DCT */, 0 /* PLANE_TYPE_Y */,
                ctx->pfShape, &ctx->threeQuadEnergy);

            std::uint16_t eob_txt = 0;
            ctx->fullLoopLeaves.quantizeInvQuantizeFn(
                ctx->fullLoopLeafUser,
                reinterpret_cast<const std::int32_t*>(ctx->txCoeffs.buf) + ctx->txb_1d_offset,
                reinterpret_cast<std::int32_t*>(cand_bf->quant.buf) + ctx->txb_1d_offset,
                reinterpret_cast<std::int32_t*>(cand_bf->rec_coeff.buf) + ctx->txb_1d_offset,
                ctx->blk_ptr->qindex, 0 /* seg_qp */, static_cast<int>(tx_size), &eob_txt,
                0 /* COMPONENT_LUMA */, bit_depth, 0 /* DCT_DCT */,
                0 /* txb_skip_context */, 0 /* dc_sign_context */,
                static_cast<int>(cand->mode), 0 /* lambda */, false);

            ctx->txb_1d_offset += static_cast<std::uint32_t>(txbwidth * txbheight);
            ctx->min_nz_v = static_cast<std::uint16_t>(std::min<std::uint32_t>(eob_txt, ctx->min_nz_v));
        }
    }
}

// product_coding_loop.c:8261-:8372 md_encode_block_pd0.
void mdEncodeBlockPd0(FlCtx* ctx, const EncodeBlockWalls& walls, const PicBuf& input_pic) {
    const MdGeom& blk_geom = ctx->geom;
    EncodeBlockBlk* blk_ptr = ctx->blk_ptr;
    if (ctx->allintra && ctx->pd0_level == kPd0Lvl6) {
        blk_ptr->cost = walls.computeLpd0CostAllintra
                            ? walls.computeLpd0CostAllintra(walls.user, ctx)
                            : computeLpd0CostAllintra(ctx);
        return;
    }
    if (ctx->pd0_level == kPd0Lvl6) {
        if (walls.computeLpd0CostInter) walls.computeLpd0CostInter(walls.user, ctx, input_pic);
        else computeLpd0CostInter(ctx, input_pic);
        return;
    }
    const std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic.stride + static_cast<std::uint32_t>(ctx->blk_org_x);
    const std::uint32_t blk_origin_index = 0;
    if (!ctx->skip_intra) {
        if (walls.initXd) walls.initXd(walls.user, ctx);
        ctx->mds_do_chroma = false;
        ctx->uv_intra_comp_only = false;
    }
    if (ctx->slice_type != 1 /* I_SLICE */) {
        if (walls.deriveMeOffsets) walls.deriveMeOffsets(walls.user, ctx);
    }
    const std::uint32_t fast_candidate_total_count =
        walls.generateStage0CandPd0 ? walls.generateStage0CandPd0(walls.user, ctx) : 0;

    if (ctx->pd0_use_src_samples) {
        std::uint8_t* src_y = input_pic.buf + input_origin_index;
        std::memcpy(naTopPtr(ctx->reconNeighY, ctx->blk_org_x), src_y - input_pic.stride, blk_geom.bwidth);
        std::uint8_t* left_ptr = naLeftPtr(ctx->reconNeighY, ctx->blk_org_y);
        for (std::uint32_t row_idx = 0; row_idx < blk_geom.bheight; ++row_idx) {
            left_ptr[row_idx] = *(src_y + row_idx * input_pic.stride - 1);
        }
        *naTopleftPtr(ctx->reconNeighY, ctx->blk_org_x, ctx->blk_org_y) = *(src_y - input_pic.stride - 1);
    }
    ctx->mdStage = 0 /* MD_STAGE_0 */;
    ctx->mds0_best_idx = 0;
    ctx->mds0_best_cost = static_cast<std::uint64_t>(~0ull);
    assert(fast_candidate_total_count <= ctx->max_nics && "not enough cand buffers");
    if (fast_candidate_total_count == 1 && ctx->pd0_level < kPd0Lvl6) {
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[0];
        cand_bf->cand = &ctx->fast_cand_array[0];
        cand_bf->cand->tx_depth = 0;
        ctx->predTable[isInterMode(cand_bf->cand->mode) ? 1 : 0](*ctx, *cand_bf);
    } else {
        mdStage0Pd0(ctx, input_pic, input_origin_index, blk_origin_index, ctx->fast_cand_array,
                    fast_candidate_total_count);
    }
    // Store PD0 MDS0 best cost (residual variance) for use by the LPD1 MDS0-bypass classifier.
    if (ctx->pd0_mds0_best_cost != nullptr) {
        ctx->pd0_mds0_best_cost[blk_ptr->mds_idx] = static_cast<std::uint32_t>(ctx->mds0_best_cost);
    }

    ctx->mdStage = 3 /* MD_STAGE_3 */;
    mdStage3Pd0(ctx, input_pic, input_origin_index, blk_origin_index);
    // Update the cost
    blk_ptr->cost = *(ctx->cand_bf_ptr_array[ctx->mds0_best_idx]->full_cost);
    assert(ctx->lpd1_pd1_level < kLpd1Levels && "not enough cand buffers");

    // Save info needed for depth refinement and/or LPD1
    blk_ptr->mode = ctx->cand_bf_ptr_array[ctx->mds0_best_idx]->cand->mode;

    // Save info used by depth refinement and the light-PD1 detector (detector uses 64x64 block info only)
    if (ctx->lpd1_pd1_level > kRegularPd1 && ctx->use_lpd1_detector[ctx->lpd1_pd1_level] && blk_geom.sq_size == 64) {
        MdCand* cand = ctx->cand_bf_ptr_array[ctx->mds0_best_idx]->cand;
        if (isInterMode(cand->mode)) {
            blk_ptr->ref_frame[0] = cand->ref_frame[0];
            blk_ptr->ref_frame[1] = cand->ref_frame[1];
            // Set MVs
            blk_ptr->mv_as_int[0] = cand->mv_as_int[0];
            if (blk_ptr->ref_frame[1] > 0 /* kIntraFrame (has_second_ref) */) {
                blk_ptr->mv_as_int[1] = cand->mv_as_int[1];
            }
        }
    }

    // Save info needed for depth refinement
    blk_ptr->cnt_nz_coeff = ctx->cand_bf_ptr_array[ctx->mds0_best_idx]->cnt_nz_coeff;
    // If intra is used, generate recon and copy to necessary buffers
    if (!ctx->skip_intra && !ctx->pd0_use_src_samples) {
        const std::uint32_t candidate_index = ctx->mds0_best_idx;
        MdCandBf* cand_bf = ctx->cand_bf_ptr_array[candidate_index];

        // Update the variables needed for recon
        cand_bf->transform_type[0] = static_cast<std::uint8_t>(entropy::DCT_DCT);
        blk_ptr->y_has_coeff = cand_bf->y_has_coeff;
        // generate recon
        av1PerformInverseTransformRecon(ctx, cand_bf, blk_geom);

        // copy neigh recon data in blk_ptr
        const PicBuf& recon_ptr = cand_bf->recon;
        std::memcpy(blk_ptr->neigh_top_recon,
                    recon_ptr.buf + (blk_geom.bheight - 1) * recon_ptr.stride,
                    blk_geom.bwidth);
        for (std::uint32_t j = 0; j < blk_geom.bheight; ++j) {
            blk_ptr->neigh_left_recon[j] = recon_ptr.buf[blk_geom.bwidth - 1 + j * recon_ptr.stride];
        }
    }
}

// product_coding_loop.c:8945-:9099 md_encode_block_light_pd1.
void mdEncodeBlockLightPd1(FlCtx* ctx, const EncodeBlockWalls& walls, const PicBuf& input_pic) {
    MdCandBf** cand_bf_ptr_array_base = ctx->cand_bf_ptr_array;
    MdCandBf** cand_bf_ptr_array = &(cand_bf_ptr_array_base[0]);
    const MdGeom& blk_geom = ctx->geom;
    MdCand* fast_cand_array = ctx->fast_cand_array;
    std::uint32_t fast_candidate_total_count;

    PicBuf input_pic_local = input_pic;
    std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_x) + static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic_local.stride;
    std::uint32_t input_cb_origin_in_index =
        ((ctx->blk_org_x) >> 1) + ((ctx->blk_org_y) >> 1) * input_pic_local.u_stride;

    if (ctx->segmentation_enabled) {
        if (walls.applySegQuant) walls.applySegQuant(walls.user, ctx);
    }
    if (ctx->blk_lambda_tuning) {
        if (walls.setTunedBlkLambda) walls.setTunedBlkLambda(walls.user, ctx);
    } else if (ctx->tune == 1 || ctx->tune == 2 || ctx->tune == 3 /* TUNE_SSIM / TUNE_IQ / TUNE_MS_SSIM */) {
        const int mi_row = ctx->blk_org_y / 4;
        const int mi_col = ctx->blk_org_x / 4;
        if (walls.setSsimRdmult) walls.setSsimRdmult(walls.user, ctx, mi_row, mi_col);
    }

    // need to init xd before product_coding_loop_init_fast_loop()
    if (walls.initXd) walls.initXd(walls.user, ctx);
    if (walls.getMeBlockOffset) walls.getMeBlockOffset(walls.user, ctx);

    // derive me offsets
    ctx->geom_offset_x = 0;
    ctx->geom_offset_y = 0;
    ctx->meCandOffset = ctx->meBlockOffset * ctx->max_cand;

    ctx->totRefFrameTypes = ctx->pcs_tot_ref_frame_types;
    std::memcpy(ctx->refFrameTypeArr, ctx->pcs_ref_frame_type_arr, sizeof(std::int32_t) * MODE_CTX_REF_FRAMES);

    // ref_frame_type_arr is pruned in PD for S-Frame RA mode; determine_best_references() may add
    // back some ref frame types; skip it to avoid pruned types
    if (ctx->use_best_references == 3 && ctx->temporal_layer_index > 0 && !ctx->sframe_ref_pruned) {
        if (walls.determineBestReferences) walls.determineBestReferences(walls.user, ctx);
    }

    const std::uint8_t perform_md_recon = walls.doMdRecon ? walls.doMdRecon(walls.user, ctx) : 0;
    // Thread the do_md_recon result into the full loop (the reference's
    // full_loop_core_light_pd1 computes recon_needed internally via
    // svt_aom_do_md_recon - the same value the driver already computed).
    ctx->do_md_recon = perform_md_recon;
    const bool bypass_fired = walls.lpd1TryMds0Bypass
                                  ? walls.lpd1TryMds0Bypass(walls.user, ctx, input_pic_local, &fast_candidate_total_count)
                                  : lpd1TryMds0Bypass(ctx, input_pic_local, &fast_candidate_total_count);
    if (!bypass_fired) {
        if (!ctx->shut_fast_rate && ctx->slice_type != 1 /* I_SLICE */) {
            if (walls.generateMvpTable) walls.generateMvpTable(walls.user, ctx, ctx->totRefFrameTypes);
        }
        if (walls.initFastLoop) walls.initFastLoop(walls.user, ctx);
        ctx->isIntraBordered = (ctx->useNeighboringModeEnabled && walls.isIntraBordered)
                                  ? walls.isIntraBordered(walls.user, ctx)
                                  : 0;
        // mvp array is not constructed in LPD1. reset to zero.
        std::memset(ctx->mvpCnt, 0, sizeof(ctx->mvpCnt));
        if (ctx->slice_type != 1 /* I_SLICE */) {
            if (walls.readRefineMeMvs) walls.readRefineMeMvs(walls.user, ctx, input_pic_local);
        }
        fast_candidate_total_count = walls.generateStage0CandLightPd1 ? walls.generateStage0CandLightPd1(walls.user, ctx) : 0;
        if (ctx->slice_type != 1 /* I_SLICE */ && ctx->approx_inter_rate < 2) {
            if (!ctx->shut_fast_rate) {
                if (walls.estimateRefFramesNumBits) walls.estimateRefFramesNumBits(walls.user, ctx);
            }
        }

        ctx->mdStage = 0 /* MD_STAGE_0 */;
        ctx->mds0_best_idx = 0;
        ctx->mds0_best_cost = static_cast<std::uint64_t>(~0ull);
        // If there is only a single candidate, skip compensation if transform will be skipped (unless compensation is needed for recon)
        if (fast_candidate_total_count > 1 || perform_md_recon || ctx->lpd1_skip_tx_score_th ||
            ctx->lpd1_use_mds3_shortcuts_th || isIntraMode(fast_cand_array[0].mode)) {
            mdStage0LightPd1(ctx, cand_bf_ptr_array_base, fast_cand_array, fast_candidate_total_count, input_pic_local,
                             input_origin_index, ctx->frame_interp_filter);
            ctx->performMds1 = 0;
        } else {
            MdCandBf* cand_bf = cand_bf_ptr_array_base[0];
            cand_bf->cand = &fast_cand_array[0];
            *(cand_bf->fast_cost) = 0;
            cand_bf->fast_luma_rate = 0;
            cand_bf->fast_chroma_rate = 0;
            cand_bf->cand->interp_filters = (ctx->frame_interp_filter == kSwitchable)
                                                 ? 0
                                                 : av1BroadcastInterpFilter(ctx->frame_interp_filter);
            cand_bf->cand->tx_depth = 0;
        }
    }

    ctx->useTxShortcutsMds3 = 0;
    if (ctx->lpd1_use_mds3_shortcuts_th) {
        const std::uint64_t best_md_stage_dist = cand_bf_ptr_array[ctx->mds0_best_idx]->luma_fast_dist;
        const std::uint32_t th_normalizer = blk_geom.bheight * blk_geom.bwidth * ctx->qp_index;
        ctx->useTxShortcutsMds3 = (100 * best_md_stage_dist) <
                                 (ctx->lpd1_use_mds3_shortcuts_th * th_normalizer);
    }
    // For 10bit content, when recon is not needed, hbd_md can stay =0,
    // and the 8bit prediction is used to produce the residual (with 8bit source).
    // When recon is needed, the prediction must be re-done in 10bit.
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && perform_md_recon) {
        ctx->hbd_md = 2;
        input_pic_local = ctx->input_frame16bit;
        input_origin_index = static_cast<std::uint32_t>(ctx->blk_org_x) +
                             static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic_local.stride;
        input_cb_origin_in_index = ((ctx->blk_org_x) >> 1) + ((ctx->blk_org_y) >> 1) * input_pic_local.u_stride;
    }
    ctx->mdStage = 3 /* MD_STAGE_3 */;
    mdStage3LightPd1(ctx, input_pic_local, input_origin_index);
    MdCandBf* cand_bf = cand_bf_ptr_array[ctx->mds0_best_idx];

    // Full Mode Decision (choose the best mode)
    if (walls.productFullModeDecisionLightPd1) walls.productFullModeDecisionLightPd1(walls.user, ctx, cand_bf);
    // Perform inverse transform recon when needed
    if (perform_md_recon) {
        av1PerformInverseTransformRecon(ctx, cand_bf, blk_geom);
    }

    // Convert 10bit recon (used as final EncDec recon) to 8bit recon (used for MD intra pred)
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && ctx->hbd_md) {
        if (!ctx->skip_intra) {
            if (walls.convertMdRecon16bitTo8bit) walls.convertMdRecon16bitTo8bit(walls.user, ctx);
        }
        ctx->hbd_md = 0;
    }
    if (!ctx->skip_intra) {
        copyReconLightPd1(ctx, cand_bf);
    }
}

// product_coding_loop.c:9262-:9632 md_encode_block.
void mdEncodeBlock(FlCtx* ctx, const EncodeBlockWalls& walls, const EncodeBlockMds* mds, const PicBuf& input_pic,
                   std::uint8_t blk_avail_sqi, std::uint8_t parent_tested_n0, const FullMdEnv& full_md_env,
                   FullMdBlk* full_md_out, const MdLosslessSeg& lossless, std::int8_t segment_id) {
    MdCandBf** cand_bf_ptr_array_base = ctx->cand_bf_ptr_array;
    MdCandBf** cand_bf_ptr_array = &(cand_bf_ptr_array_base[0]);
    const MdGeom& blk_geom = ctx->geom;
    PicBuf input_pic_local = input_pic;
    std::uint32_t input_origin_index =
        static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic_local.stride + static_cast<std::uint32_t>(ctx->blk_org_x);
    std::uint32_t input_cb_origin_in_index =
        ((ctx->round_origin_y >> 1)) * input_pic_local.u_stride + ((ctx->round_origin_x >> 1));
    (void)blk_avail_sqi;  // the pc_tree reads travel on the walls (generate_md_stage_0_cand / read_refine_me_mvs)
    (void)parent_tested_n0;
    ctx->blk_lambda_tuning = ctx->blk_lambda_tuning;
    ctx->tuneSsimLevel = 0 /* SSIM_LVL_0 */;
    ctx->obmc_weighted_pred_ready = false;
    ctx->obmc_neighbor_luma_pred_ready = false;
    ctx->obmc_neighbor_chroma_pred_ready = false;
    ctx->obmc_is_luma_neigh_10bit = false;
    if (ctx->segmentation_enabled) {
        if (walls.applySegQuant) walls.applySegQuant(walls.user, ctx);
    }
    // Get the new lambda for current block
    if (ctx->blk_lambda_tuning) {
        if (walls.setTunedBlkLambda) walls.setTunedBlkLambda(walls.user, ctx);
    } else if (ctx->tune == 1 || ctx->tune == 2 || ctx->tune == 3 /* TUNE_SSIM / TUNE_IQ / TUNE_MS_SSIM */) {
        const int mi_row = ctx->blk_org_y / 4;
        const int mi_col = ctx->blk_org_x / 4;
        if (walls.setSsimRdmult) walls.setSsimRdmult(walls.user, ctx, mi_row, mi_col);
    }
    ctx->totRefFrameTypes = ctx->pcs_tot_ref_frame_types;
    std::memcpy(ctx->refFrameTypeArr, ctx->pcs_ref_frame_type_arr, sizeof(std::int32_t) * MODE_CTX_REF_FRAMES);

    if (walls.deriveMeOffsets) walls.deriveMeOffsets(walls.user, ctx);

    // ref_frame_type_arr is pruned in PD for S-Frame RA mode, determine_best_references() may add back
    // some ref frame types; skip it to avoid pruned types
    // The wall (walls.getEnableUseBestMe) is the opt-in test seam; the default
    // path binds the real get_enable_use_best_me (product_coding_loop.c:9229-:9260).
    const bool use_best_me = walls.getEnableUseBestMe
                                 ? walls.getEnableUseBestMe(walls.user, ctx)
                                 : getEnableUseBestMe(*ctx, nullptr);
    if (use_best_me && !ctx->sframe_ref_pruned) {
        if (walls.determineBestReferences) walls.determineBestReferences(walls.user, ctx);
    }
    if (walls.initXd) walls.initXd(walls.user, ctx);
    if (!ctx->shut_fast_rate) {
        // Generate MVP(s)
        if (ctx->allowIntrabcFrame) {  // pcs->slice_type == I_SLICE
            if (walls.generateMvpTable) walls.generateMvpTable(walls.user, ctx, 1);
        } else if (ctx->slice_type != 1 /* I_SLICE */) {
            if (walls.generateMvpTable) walls.generateMvpTable(walls.user, ctx, ctx->totRefFrameTypes);
        }
    }
    if (walls.initFastLoop) walls.initFastLoop(walls.user, ctx);

    ctx->indUvAvail = 0;
    // Search for the best independent intra chroma mode if search is enabled to be done before MDS0
    if (ctx->uv_mode == 0 /* CHROMA_MODE_0 */ && !ctx->indUvLastMds && ctx->geom.sq_size < 128 && ctx->has_uv) {
        // Set MD stage to 0 to avoid using TX shortcuts in chroma transform path that are meant to be based on
        // luma TX data, which is not available
        ctx->mdStage = 0 /* MD_STAGE_0 */;
        searchBestIndependentUvMode(ctx, input_pic_local, input_cb_origin_in_index, input_cb_origin_in_index, 0, lossless);
    }
    if (ctx->slice_type != 1 /* I_SLICE */) {
        ctx->isIntraBordered = (ctx->useNeighboringModeEnabled && walls.isIntraBordered)
                                  ? walls.isIntraBordered(walls.user, ctx)
                                  : 0;
        ctx->updatedEnablePme = ctx->md_pme_enabled;
        ctx->updatedEnablePme = (ctx->isIntraBordered && ctx->useNeighboringModeEnabled) ? 0 : ctx->updatedEnablePme;

        // Read MVPs (rounded-up to the closest integer) for use in md_sq_motion_search() and/or
        // predictive_me_search() and/or perform_md_reference_pruning()
        if ((ctx->mdSubpelEnabled && ctx->mdSubpelSearchMethod == 1 /* SUBPEL_TREE_PRUNED */ && ctx->md_subpel_mvp_th) ||
            ctx->md_sq_me_enabled || ctx->updatedEnablePme || ctx->refPruningEnabled) {
            if (walls.buildSingleRefMvpArray) walls.buildSingleRefMvpArray(walls.user, ctx);
        }
        // Read and (if needed) perform 1/8 Pel ME MVs refinement
        if (walls.readRefineMeMvs) walls.readRefineMeMvs(walls.user, ctx, input_pic_local);

        ctx->md_pme_dist = static_cast<std::uint32_t>(~0u);
        for (std::uint8_t list_idx = 0; list_idx < 2; ++list_idx) {
            for (std::uint8_t ref_idx = 0; ref_idx < 4; ++ref_idx) {
                ctx->pmeResDist[list_idx][ref_idx] = static_cast<std::uint32_t>(~0u);
            }
        }
        // Perform md reference pruning
        if (ctx->refPruningEnabled) {
            if (walls.performMdReferencePruning) walls.performMdReferencePruning(walls.user, ctx);
        }
        // Perform ME search around the best MVP
        if (ctx->updatedEnablePme) {
            if (walls.pmeSearch) walls.pmeSearch(walls.user, ctx, input_pic_local);
        }
        if (ctx->inter_intra_comp_enabled && ctx->geom.bsize >= entropy::BLOCK_8X8 &&
            ctx->geom.bsize <= entropy::BLOCK_32X32) {
            if (walls.precomputeInterIntra) walls.precomputeInterIntra(walls.user, ctx);
        }
    }
    const std::uint32_t fast_candidate_total_count =
        walls.generateStage0Cand ? walls.generateStage0Cand(walls.user, ctx) : 0;
    if (ctx->slice_type != 1 /* I_SLICE */ && ctx->approx_inter_rate < 2) {
        if (!ctx->shut_fast_rate) {
            if (walls.estimateRefFramesNumBits) walls.estimateRefFramesNumBits(walls.user, ctx);
        }
    }
    ctx->mdStage = 0 /* MD_STAGE_0 */;
    ctx->md_stage_1_total_count = 0;
    ctx->md_stage_2_total_count = 0;
    ctx->md_stage_3_total_count = 0;
    // Derive NIC(s)
    if (walls.setMdStageCounts) walls.setMdStageCounts(walls.user, ctx);
    std::uint64_t best_md_stage_cost = static_cast<std::uint64_t>(~0ull);
    ctx->mds0_best_idx = 0;
    ctx->mds0_best_class_it = 0;
    // Enable Hadamard cost at block level only when enabled for the SB
    // and when multiple fast candidates exist (no benefit for single candidate).
    ctx->mds0_use_hadamard_blk = ctx->mds0_use_hadamard_sb && fast_candidate_total_count > 1;
    ctx->mds1_best_idx = 0;
    ctx->mds1_best_class_it = 0;
    ctx->performMds1 = 1;
    for (std::uint8_t cand_class_it = 0; cand_class_it < kCandClassTotal; ++cand_class_it) {
        ctx->mds0_best_cost_per_class[cand_class_it] = static_cast<std::uint64_t>(~0ull);
    }
    ctx->mds0_best_cost = static_cast<std::uint64_t>(~0ull);
    ctx->mds0_best_class = 0;
    ctx->mds0_best_class0_cost = static_cast<std::uint64_t>(~0ull);
    std::uint32_t buffer_start_idx = 0;
    std::uint32_t buffer_total_count = 0;
    for (std::uint8_t cand_class_it = 0; cand_class_it < kCandClassTotal; ++cand_class_it) {
        // number of next level candidates could not exceed number of curr level candidates
        ctx->md_stage_1_count[cand_class_it] = std::min(ctx->md_stage_0_count[cand_class_it],
                                                       ctx->md_stage_1_count[cand_class_it]);
        if (ctx->md_stage_0_count[cand_class_it] > 0 && ctx->md_stage_1_count[cand_class_it] > 0) {
            const std::uint32_t buffer_count_for_curr_class = ctx->md_stage_1_count[cand_class_it] + 1;
            buffer_total_count += buffer_count_for_curr_class;
            assert(buffer_total_count <= ctx->max_nics && "not enough cand buffers");
            // Input: md_stage_0_count[cand_class_it]  Output: md_stage_1_count[cand_class_it]
            ctx->target_class = cand_class_it;
            mdStage0(ctx, cand_bf_ptr_array_base, ctx->fast_cand_array, fast_candidate_total_count, input_pic_local,
                     input_origin_index, buffer_start_idx, buffer_count_for_curr_class, ctx->unipred_bias,
                     ctx->picture_qp, ctx->frame_interp_filter);
            // Sort: md_stage_1_count[cand_class_it]
            std::uint32_t* cand_buff_indices = ctx->candBuffIndices[cand_class_it];
            if (ctx->md_stage_1_count[cand_class_it] == 1) {
                cand_buff_indices[0] = *(cand_bf_ptr_array[buffer_start_idx]->fast_cost) <
                        *(cand_bf_ptr_array[buffer_start_idx + 1]->fast_cost)
                    ? buffer_start_idx
                    : buffer_start_idx + 1;
            } else {
                sortFastCostBasedCandidates(ctx, buffer_start_idx,
                                            ctx->md_stage_1_count[cand_class_it] + 1,
                                            ctx->candBuffIndices[cand_class_it]);
            }
            if (*(ctx->cand_bf_ptr_array[cand_buff_indices[0]]->fast_cost) < best_md_stage_cost) {
                best_md_stage_cost = *(ctx->cand_bf_ptr_array[cand_buff_indices[0]]->fast_cost);
                ctx->mds0_best_idx = cand_buff_indices[0];
                ctx->mds0_best_class_it = cand_class_it;
            }
            buffer_start_idx += buffer_count_for_curr_class;  // for next iteration
        }
    }
    // post_mds0_nic_pruning
    NicPruneCtx npc{};
    npc.slice_type_is_i = (ctx->slice_type == 1 /* I_SLICE */) ? 1 : 0;
    npc.qp_scaling_enable = ctx->qp_scaling_enable;
    npc.qp = ctx->qp_config;
    for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
        npc.md_stage_0_count[k] = ctx->md_stage_0_count[k];
        npc.md_stage_1_count[k] = ctx->md_stage_1_count[k];
        npc.md_stage_2_count[k] = ctx->mdStage2Count[k];
        npc.md_stage_3_count[k] = ctx->mdStage3Count[k];
        npc.cand_buff_indices[k] = ctx->candBuffIndices[k];
    }
    npc.md_stage_1_total_count = ctx->md_stage_1_total_count;
    npc.md_stage_2_total_count = ctx->md_stage_2_total_count;
    npc.md_stage_3_total_count = ctx->md_stage_3_total_count;
    npc.perform_mds1 = ctx->performMds1;
    npc.mds0_best_idx = static_cast<std::uint8_t>(ctx->mds0_best_idx);
    npc.mds1_best_idx = static_cast<std::uint8_t>(ctx->mds1_best_idx);
    npc.mds1_best_class_it = static_cast<std::uint8_t>(ctx->mds1_best_class_it);
    npc.cand_bf_ptr_array = ctx->cand_bf_ptr_array;
    if (ctx->pruning_ctrls != nullptr) {
        postMds0NicPruning(&npc, *ctx->pruning_ctrls, best_md_stage_cost);
    }
    for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
        ctx->md_stage_1_count[k] = npc.md_stage_1_count[k];
    }
    ctx->md_stage_1_total_count = npc.md_stage_1_total_count;
    ctx->performMds1 = npc.perform_mds1;

    // Use detector for applying TX shortcuts at MDS3; if MDS1 is performed, use that info to apply
    // shortcuts instead of MDS0 info
    ctx->useTxShortcutsMds3 = 0;
    if (ctx->performMds1 == 0 && ctx->tx_shortcut_use_mds3_shortcuts_th && !ctx->mds0_use_hadamard_blk) {
        const std::uint64_t best_md_stage_dist = cand_bf_ptr_array[ctx->mds0_best_idx]->luma_fast_dist;
        const std::uint32_t th_normalizer = blk_geom.bheight * blk_geom.bwidth * ctx->qp_index;
        ctx->useTxShortcutsMds3 = (100 * best_md_stage_dist) <
                                 (ctx->tx_shortcut_use_mds3_shortcuts_th * th_normalizer);
    }
    // 1st Full-Loop
    assert(IMPLIES(!ctx->performMds1, ctx->md_stage_1_total_count == 1));
    // If MDS1 is bypassed, don't update the best MD stage cost because the cost will be used in
    // the post-mds1 pruning, which relies on the cost.
    if (ctx->bypassMdStage1 == 0) {
        best_md_stage_cost = static_cast<std::uint64_t>(~0ull);
    }
    ctx->mdStage = 1 /* MD_STAGE_1 */;
    for (std::uint8_t cand_class_it = 0; cand_class_it < kCandClassTotal; ++cand_class_it) {
        // number of next level candidates could not exceed number of curr level candidates
        ctx->mdStage2Count[cand_class_it] = std::min(ctx->md_stage_1_count[cand_class_it],
                                                     ctx->mdStage2Count[cand_class_it]);
        if (ctx->performMds1) {
            if (ctx->bypassMdStage1 == 0 && ctx->md_stage_1_count[cand_class_it] > 0 &&
                ctx->mdStage2Count[cand_class_it] > 0) {
                ctx->target_class = cand_class_it;
                mdStage1(ctx, input_pic_local, input_origin_index);
                // Sort the candidates of the target class based on the 1st full loop cost
                if (ctx->md_stage_1_count[cand_class_it]) {
                    sortFullCostBasedCandidates(ctx, ctx->md_stage_1_count[cand_class_it],
                                                 ctx->candBuffIndices[cand_class_it]);
                }
                std::uint32_t* cand_buff_indices = ctx->candBuffIndices[cand_class_it];
                if (*(ctx->cand_bf_ptr_array[cand_buff_indices[0]]->full_cost) < best_md_stage_cost) {
                    best_md_stage_cost = *(ctx->cand_bf_ptr_array[cand_buff_indices[0]]->full_cost);
                    ctx->mds1_best_idx = static_cast<std::uint8_t>(cand_buff_indices[0]);
                    ctx->mds1_best_class_it = cand_class_it;
                }
            }
        } else {
            ctx->mds1_best_idx = static_cast<std::uint8_t>(ctx->mds0_best_idx);
            ctx->mds1_best_class_it = ctx->mds0_best_class_it;
        }
    }
    if (ctx->performMds1) {
        // post_mds1_nic_pruning
        npc.md_stage_1_total_count = ctx->md_stage_1_total_count;
        npc.perform_mds1 = ctx->performMds1;
        npc.mds0_best_idx = static_cast<std::uint8_t>(ctx->mds0_best_idx);
        npc.mds1_best_idx = static_cast<std::uint8_t>(ctx->mds1_best_idx);
        npc.mds1_best_class_it = static_cast<std::uint8_t>(ctx->mds1_best_class_it);
        for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
            npc.md_stage_1_count[k] = ctx->md_stage_1_count[k];
            npc.md_stage_2_count[k] = ctx->mdStage2Count[k];
            npc.md_stage_3_count[k] = ctx->mdStage3Count[k];
        }
        if (ctx->pruning_ctrls != nullptr) {
            postMds1NicPruning(&npc, *ctx->pruning_ctrls, best_md_stage_cost);
        }
        for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
            ctx->mdStage2Count[k] = npc.md_stage_2_count[k];
        }
        ctx->md_stage_2_total_count = npc.md_stage_2_total_count;
        ctx->performMds1 = npc.perform_mds1;
    }
    // 2nd Full-Loop
    if (ctx->bypassMdStage2 == 0) {
        best_md_stage_cost = static_cast<std::uint64_t>(~0ull);
    }
    ctx->mdStage = 2 /* MD_STAGE_2 */;
    for (std::uint8_t cand_class_it = 0; cand_class_it < kCandClassTotal; ++cand_class_it) {
        // number of next level candidates could not exceed number of curr level candidates
        ctx->mdStage3Count[cand_class_it] = std::min(ctx->mdStage2Count[cand_class_it],
                                                     ctx->mdStage3Count[cand_class_it]);
        // Perform mds1 may be true when there is one candidate after MDS0, in which case, we should skip directly
        // to the final MD stage.
        if (ctx->performMds1) {
            if (ctx->bypassMdStage2 == 0 && ctx->mdStage2Count[cand_class_it] > 0 &&
                ctx->mdStage3Count[cand_class_it] > 0) {
                ctx->target_class = cand_class_it;
                mdStage2(ctx, input_pic_local, input_origin_index, lossless, segment_id);
                // Sort the candidates of the target class based on the 1st full loop cost
                if (ctx->mdStage2Count[cand_class_it]) {
                    sortFullCostBasedCandidates(ctx, ctx->mdStage2Count[cand_class_it],
                                                 ctx->candBuffIndices[cand_class_it]);
                }
                std::uint32_t* cand_buff_indices = ctx->candBuffIndices[cand_class_it];
                best_md_stage_cost = std::min(*(ctx->cand_bf_ptr_array[cand_buff_indices[0]]->full_cost),
                                               best_md_stage_cost);
            }
        }
    }

    if (ctx->performMds1) {
        // post_mds2_nic_pruning
        npc.md_stage_2_total_count = ctx->md_stage_2_total_count;
        npc.md_stage_3_total_count = ctx->md_stage_3_total_count;
        npc.perform_mds1 = ctx->performMds1;
        npc.mds0_best_idx = static_cast<std::uint8_t>(ctx->mds0_best_idx);
        npc.mds1_best_idx = static_cast<std::uint8_t>(ctx->mds1_best_idx);
        npc.mds1_best_class_it = static_cast<std::uint8_t>(ctx->mds1_best_class_it);
        for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
            npc.md_stage_2_count[k] = ctx->mdStage2Count[k];
            npc.md_stage_3_count[k] = ctx->mdStage3Count[k];
        }
        if (ctx->pruning_ctrls != nullptr) {
            postMds2NicPruning(&npc, *ctx->pruning_ctrls, best_md_stage_cost);
        }
        for (std::uint8_t k = 0; k < kCandClassTotal; ++k) {
            ctx->mdStage3Count[k] = npc.md_stage_3_count[k];
        }
        ctx->md_stage_3_total_count = npc.md_stage_3_total_count;
        constructBestSortedArraysMdStage3(ctx, ctx->bestCandidateIndexArray);
    } else {
        ctx->md_stage_3_total_count = 1;
        ctx->bestCandidateIndexArray[0] = ctx->candBuffIndices[ctx->mds1_best_class_it][0];
    }
    assert(ctx->md_stage_3_total_count > 0);
    // Search the best independent intra chroma mode if search is to be performed before the last MD stage
    // and if the search is allowed (if there are intra candidates remaining or based on speed features).
    if (ctx->uv_mode == 0 /* CHROMA_MODE_0 */ && ctx->indUvLastMds && ctx->geom.sq_size < 128 && ctx->has_uv &&
        performIndUvSearchLastMds(ctx, cand_bf_ptr_array, ctx->bestCandidateIndexArray)) {
        if (ctx->indUvLastMds == 2) {
            searchBestMds3UvMode(ctx, input_pic_local, input_cb_origin_in_index, input_cb_origin_in_index, 0,
                                 ctx->md_stage_3_total_count, lossless);
        } else {
            searchBestIndependentUvMode(ctx, input_pic_local, input_cb_origin_in_index, input_cb_origin_in_index, 0, lossless);
        }
    }

    const std::uint8_t org_hbd = ctx->hbd_md;
    const std::uint8_t perform_md_recon = walls.doMdRecon ? walls.doMdRecon(walls.user, ctx) : 0;

    // For 10bit content, when recon is not needed, hbd_md can stay =0,
    // and the 8bit prediction is used to produce the residual (with 8bit source).
    // When recon is needed, the prediction must be re-done in 10bit.
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !ctx->hbd_md && ctx->pd_pass == 1 && perform_md_recon) {
        ctx->hbd_md = 2;
        ctx->needHbdCompMds3 = 1;
        ctx->scalePalette = 1;
        // Set the new input picture and offsets
        input_pic_local = ctx->input_frame16bit;
        input_cb_origin_in_index = ((ctx->round_origin_y >> 1)) * input_pic_local.u_stride +
            ((ctx->round_origin_x >> 1));
        input_origin_index = static_cast<std::uint32_t>(ctx->blk_org_y) * input_pic_local.stride +
            static_cast<std::uint32_t>(ctx->blk_org_x);
    }
    // 3rd Full-Loop
    ctx->mdStage = 3 /* MD_STAGE_3 */;
    ctx->tuneSsimLevel = ((ctx->tune == 1 || ctx->tune == 2) && ctx->slice_type != 1 /* I_SLICE */ && ctx->pd_pass == 1)
                             ? 3 /* SSIM_LVL_3 */
                             : 0 /* SSIM_LVL_0 */;
    mdStage3(ctx, input_pic_local, input_origin_index, ctx->md_stage_3_total_count, lossless, segment_id);

    // Full Mode Decision (choose the best mode)
    FullMdEnv env = full_md_env;
    env.stage3TotalCount = ctx->md_stage_3_total_count;
    const std::uint32_t candidate_index =
        productFullModeDecision(ctx, cand_bf_ptr_array, ctx->md_stage_3_total_count, ctx->bestCandidateIndexArray,
                                env, full_md_out);
    MdCandBf* cand_bf = cand_bf_ptr_array[candidate_index];
    // Perform inverse transform recon when needed
    if (perform_md_recon) {
        av1PerformInverseTransformRecon(ctx, cand_bf, blk_geom);
    }
    if (ctx->shape == pipeline::PART_N &&
        ((!ctx->md_disallow_nsq_search && ctx->nsq_max_part0_to_part1_dev &&
          ctx->geom.bsize >= entropy::BLOCK_8X8 && ctx->geom.sq_size > ctx->nsq_min_nsq_block_size) ||
         (ctx->skip_sub_depth_enabled && ctx->geom.sq_size <= ctx->skip_sub_depth_max_size &&
          mds->split_flag &&
          (ctx->geom.bsize >= entropy::BLOCK_16X16 || (!ctx->disallow_4x4 && ctx->geom.bsize == entropy::BLOCK_8X8))))) {
        pipeline::QuadDistInput quad_in{};
        quad_in.srcY = input_pic_local.buf;
        quad_in.srcU = input_pic_local.u_buf;
        quad_in.srcV = input_pic_local.v_buf;
        quad_in.srcYStride = input_pic_local.stride;
        quad_in.srcUStride = input_pic_local.u_stride;
        quad_in.srcVStride = input_pic_local.v_stride;
        quad_in.recY = cand_bf->recon.buf;
        quad_in.recU = cand_bf->recon.u_buf;
        quad_in.recV = cand_bf->recon.v_buf;
        quad_in.recYStride = cand_bf->recon.stride;
        quad_in.recUStride = cand_bf->recon.u_stride;
        quad_in.recVStride = cand_bf->recon.v_stride;
        quad_in.inputOrigin = input_origin_index;
        quad_in.inputCbOrigin = input_cb_origin_in_index;
        quad_in.blkOrigin = 0;
        quad_in.blkChromaOrigin = 0;
        quad_in.sqSize = static_cast<std::int32_t>(blk_geom.sq_size);
        quad_in.hasUv = ctx->has_uv != 0;
        quad_in.uvMode = ctx->uv_mode;
        pipeline::calcScrToReconDistPerQuadrant(quad_in, ctx->rec_dist_per_quadrant);
    }
    if (ctx->encoder_bit_depth_gt_8 && ctx->bypass_encdec && !org_hbd && ctx->pd_pass == 1 && ctx->hbd_md) {
        if (!ctx->skip_intra || ctx->inter_intra_comp_enabled) {
            if (walls.convertMdRecon16bitTo8bit) walls.convertMdRecon16bitTo8bit(walls.user, ctx);
        }
        ctx->hbd_md = 0;
        ctx->needHbdCompMds3 = 0;
    }

    if (!ctx->skip_intra || ctx->inter_intra_comp_enabled) {
        if (walls.copyReconMd) walls.copyReconMd(walls.user, ctx, cand_bf);
    }
    if (!ctx->md_disallow_nsq_search && ctx->nsq_psq_txs_enabled && ctx->shape == pipeline::PART_N &&
        ctx->geom.bsize >= entropy::BLOCK_8X8 && ctx->geom.sq_size > ctx->nsq_min_nsq_block_size) {
        if (walls.nonNormativeTxs) walls.nonNormativeTxs(walls.user, ctx, cand_bf);
        else nonNormativeTxs(ctx, cand_bf);
    }
}

}  // namespace mdc
}  // namespace pipeline
