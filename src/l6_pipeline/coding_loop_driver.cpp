// l6_pipeline::cl - the coding-loop drivers implementation (A6, A6R).
// Provenance: third_party/SVT-AV1/Source/Lib/Codec/{coding_loop.c,
// block_structures.c, block_structures.h, pred_structure.c} per span.
#include "coding_loop_driver.h"

#include <algorithm>
#include <cassert>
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

// ---------------------------------------------------------------------------
// pred_structure.h / pred_structure.c
// ---------------------------------------------------------------------------

// pred_structure.c:21 PRED_STRUCT_INDEX (the macro body).
std::uint32_t predStructIndex(std::uint32_t hierarchical_levels, std::uint32_t pred_type) {
    return hierarchical_levels * kPredTotalCount + pred_type;
}

// pred_structure.c:77-:80 flat.
static const PredictionStructureEntry kFlatPredStruct[1] = {{0, 0}};
// :95-:104 two-level hierarchical.
static const PredictionStructureEntry kTwoLevelHierarchicalPredStruct[2] = {{0, 0}, {1, 1}};
// :123-:140 three-level hierarchical.
static const PredictionStructureEntry kThreeLevelHierarchicalPredStruct[4] = {
    {0, 0}, {2, 2}, {1, 1}, {2, 3}};
// :165-:198 four-level hierarchical.
static const PredictionStructureEntry kFourLevelHierarchicalPredStruct[8] = {
    {0, 0}, {3, 3}, {2, 2}, {3, 4}, {1, 1}, {3, 6}, {2, 5}, {3, 7}};
// :224-:290 five-level hierarchical.
static const PredictionStructureEntry kFiveLevelHierarchicalPredStruct[16] = {
    {0, 0}, {4, 4}, {3, 3}, {4, 5}, {2, 2}, {4, 7}, {3, 6}, {4, 8},
    {1, 1}, {4, 11}, {3, 10}, {4, 12}, {2, 9}, {4, 14}, {3, 13}, {4, 15}};
// :319-:448 six-level hierarchical.
static const PredictionStructureEntry kSixLevelHierarchicalPredStruct[32] = {
    {0, 0}, {5, 5}, {4, 4}, {5, 6}, {3, 3}, {5, 8}, {4, 7}, {5, 9},
    {2, 2}, {5, 12}, {4, 11}, {5, 13}, {3, 10}, {5, 15}, {4, 14}, {5, 16},
    {1, 1}, {5, 20}, {4, 19}, {5, 21}, {3, 18}, {5, 23}, {4, 22}, {5, 24},
    {2, 17}, {5, 27}, {4, 26}, {5, 28}, {3, 25}, {5, 30}, {4, 29}, {5, 31}};

// pred_structure.c:464-:472 (six rows + the terminating zero/null row).
static const PredictionStructureConfig kPredictionStructureConfigArray[7] = {
    {1, kFlatPredStruct},
    {2, kTwoLevelHierarchicalPredStruct},
    {4, kThreeLevelHierarchicalPredStruct},
    {8, kFourLevelHierarchicalPredStruct},
    {16, kFiveLevelHierarchicalPredStruct},
    {32, kSixLevelHierarchicalPredStruct},
    {0, nullptr}  // Terminating Code, must always come last!
};

const PredictionStructureConfig& predictionStructureConfig(std::uint32_t levels_of_hierarchy) {
    assert(levels_of_hierarchy <= 6);
    return kPredictionStructureConfigArray[levels_of_hierarchy];
}

void predictionStructureCtor(PredictionStructure* pred_struct, const PredictionStructureConfig* pred_struct_cfg,
                             std::uint32_t pred_type, PredictionStructureEntry* entry_storage) {
    // the EB_CALLOC_2D'd 2D pointer array travels as the caller's flat
    // storage (the named allocation-wall deviation); the ported body is
    // the two per-entry writes.
    pred_struct->pred_struct_entry_count = pred_struct_cfg->entry_count;
    pred_struct->pred_struct_entry_ptr_array = entry_storage;
    pred_struct->init_pic_index = 0;
    pred_struct->pred_type = pred_type;

    for (unsigned int entry_idx = 0; entry_idx < pred_struct->pred_struct_entry_count; ++entry_idx) {
        const PredictionStructureEntry* cfg_entry = &pred_struct_cfg->entry_array[entry_idx];
        PredictionStructureEntry* pred_entry = &pred_struct->pred_struct_entry_ptr_array[entry_idx];

        // Set the Temporal Layer Index
        pred_entry->temporal_layer_index = cfg_entry->temporal_layer_index;

        // Set the Decode Order
        pred_entry->decode_order = (pred_type == kPredRandomAccess) ? cfg_entry->decode_order : entry_idx;
    }
}

PredictionStructure* getPredictionStructure(PredictionStructure** pred_struct_group_array,
                                            std::uint32_t pred_struct, std::uint32_t levels_of_hierarchy) {
    // Determine the Index value
    const std::uint32_t pred_struct_index = predStructIndex(levels_of_hierarchy, pred_struct);

    return pred_struct_group_array[pred_struct_index];
}

// ---------------------------------------------------------------------------
// svt_aom_move_blk_data (product_coding_loop.c:7131-:7172)
// ---------------------------------------------------------------------------

void moveBlkData(std::int32_t palette_level, entropy::BlockSize bsize, const ClBlk& src, EcBlk& dst) {
    dst.palette_size[0] = src.palette_size[0];
    dst.palette_size[1] = src.palette_size[1];
    if (entropy::allowPalette(palette_level, bsize)) {
        dst.palette_info->pmi = src.palette_info->pmi;
        assert(dst.palette_info->color_idx_map != nullptr && "palette: Not-Enough-Memory");
        if (dst.palette_info->color_idx_map != nullptr) {
            std::memcpy(dst.palette_info->color_idx_map, src.palette_info->color_idx_map, kMaxPaletteSquare);
        } else {
            // SVT_ERROR("palette: Not-Enough-Memory\n") - the silent no-op
            // deviation (the port has no error channel).
        }
    }

    dst.eob = src.eob;
    std::memcpy(dst.tx_type, src.tx_type, sizeof(src.tx_type[0]) * kMaxTxbCount);
    dst.tx_type_uv = src.tx_type_uv;

    dst.overlappable_neighbors = src.overlappable_neighbors;

    dst.qindex = src.qindex;

    // Don't copy if dest. is NULL
    if (dst.av1xd != nullptr) {
        std::memcpy(dst.av1xd, src.av1xd, sizeof(*dst.av1xd));
    }

    dst.inter_mode_ctx = src.inter_mode_ctx;
    dst.drl_index = src.drl_index;

    std::memcpy(dst.predmv, src.predmv, 2 * sizeof(dst.predmv[0]));

    dst.mds_idx = src.mds_idx;
    dst.drl_ctx[0] = src.drl_ctx[0];
    dst.drl_ctx[1] = src.drl_ctx[1];
    dst.drl_ctx_near[0] = src.drl_ctx_near[0];
    dst.drl_ctx_near[1] = src.drl_ctx_near[1];
}

// ---------------------------------------------------------------------------
// update_b (coding_loop.c:1597-:1765), grown in slices
// ---------------------------------------------------------------------------

bool updateB(const ClPcs& pcs, ClEdCtx& ctx, ClBlk& blk, ClSb& sb, EcBlk** output) {
    const std::uint32_t blk_area = ctx.bwidth * ctx.bheight;
    const std::uint32_t sb_index = ctx.sb_index;

    if (!pcs.allintra) {
        if (isIntraMode(blk.block_mi.mode)) {
            ctx.tot.tot_intra_coded_area += blk_area;
            pcs.sb_intra[sb_index] = 1;
        } else {
            if (pcs.allow_high_precision_mv) {
                bool hp = (blk.block_mi.mv[0][0] % 2 != 0 || blk.block_mi.mv[0][1] % 2 != 0);
                if (!hp && hasSecondRef(&blk.block_mi)) {
                    hp = (blk.block_mi.mv[1][0] % 2 != 0 || blk.block_mi.mv[1][1] % 2 != 0);
                }
                if (hp) {
                    ctx.tot.tot_hp_coded_area += blk_area;
                }
            }
            bool is_zero_mv = 0;
            if (std::abs(blk.block_mi.mv[0][0]) < 8 && std::abs(blk.block_mi.mv[0][1]) < 8) {
                is_zero_mv = 1;
            }
            if (hasSecondRef(&blk.block_mi)) {
                if (std::abs(blk.block_mi.mv[1][0]) < 8 && std::abs(blk.block_mi.mv[1][1]) < 8) {
                    is_zero_mv = 1;
                }
            }
            if (is_zero_mv) {
                ctx.tot.tot_cnt_zero_mv += blk_area;
            }
            if (ctx.sq_size == pcs.sb_size && blk.block_mi.mode != l16_rdo::NEWMV &&
                blk.block_mi.mode != l16_rdo::NEW_NEWMV) {
                pcs.sb_64x64_mvp[sb_index] = 1;
            }
        }

        if (blk.block_has_coeff == 0) {
            ctx.tot.tot_skip_coded_area += blk_area;
        } else {
            pcs.sb_skip[sb_index] = 0;
        }
        pcs.sb_min_sq_size[sb_index] = std::min(ctx.sq_size, pcs.sb_min_sq_size[sb_index]);
        pcs.sb_max_sq_size[sb_index] = std::max(ctx.sq_size, pcs.sb_max_sq_size[sb_index]);
    }
    ctx.tot.tot_total_rate += blk.total_rate;

    // If needed, copy recon and qcoeffs from MD buffers to EC buffers and
    // update coeff-related CDFs
    if (pcs.update_coef || (ctx.bypass_encdec && !ctx.fixed_partition)) {
        // Copy recon to EncDec buffers if EncDec was bypassed; if pred
        // depth only was used and NSQ is OFF data was copied directly to
        // EncDec buffers in MD
        if (ctx.bypass_encdec && !ctx.fixed_partition) {
            pd::CopyReconCarrier rc{};
            rc.ep_y = pcs.recon_y;
            rc.ep_y_stride = pcs.recon_y_stride;
            rc.md_y = blk.recon_tmp_y;
            rc.md_y_stride = blk.recon_tmp_y_stride;
            rc.ep_u = pcs.recon_u;
            rc.ep_u_stride = pcs.recon_u_stride;
            rc.md_u = blk.recon_tmp_u;
            rc.md_u_stride = blk.recon_tmp_u_stride;
            rc.ep_v = pcs.recon_v;
            rc.ep_v_stride = pcs.recon_v_stride;
            rc.md_v = blk.recon_tmp_v;
            rc.md_v_stride = blk.recon_tmp_v_stride;
            rc.blk_org_x = ctx.blk_org_x;
            rc.blk_org_y = ctx.blk_org_y;
            rc.bwidth = ctx.bwidth;
            rc.bheight = ctx.bheight;
            rc.bwidth_uv = ctx.bwidth_uv;
            rc.bheight_uv = ctx.bheight_uv;
            rc.has_uv = ctx.has_uv;
            rc.hbd = pcs.encoder_bit_depth > 8 ? 1 : 0;  // EB_EIGHT_BIT
                        pd::copyRecon(rc);
        }

        // Initialize the Transform Loop
        const std::uint8_t tx_depth = blk.block_mi.tx_depth;
        const std::uint16_t txb_count = entropy::txBlocksPerDepth[static_cast<int>(ctx.bsize)][tx_depth];
        const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][static_cast<int>(ctx.bsize)];
        const int tx_width = entropy::txSizeWide[tx_size];
        const int tx_height = entropy::txSizeHigh[tx_size];
        const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(ctx.bsize, 1, 1);
        const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
        const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];
        std::uint32_t blk_coded_area = 0;
        std::uint32_t blk_coded_area_uv = 0;
        for (ctx.txb_itr = 0; ctx.txb_itr < txb_count; ++ctx.txb_itr) {
            const std::uint8_t uv_pass = tx_depth && ctx.txb_itr ? 0 : 1;  //NM: 128x128 exeption

            // Copy quantized coeffs to EncDec buffers if EncDec was
            // bypassed; if pred depth only was used and NSQ is OFF data
            // was copied directly to EncDec buffers in MD
            if (ctx.bypass_encdec && !ctx.fixed_partition) {
                CopyQcoeffsCtx qc{};
                qc.txb_itr = ctx.txb_itr;
                qc.has_uv = ctx.has_uv;
                copyQcoeffs(qc, ctx.bsize, tx_depth, pcs.coeff_sb_y + ctx.coded_area_sb_update,
                            blk.coeff_tmp_y + blk_coded_area, pcs.coeff_sb_u + ctx.coded_area_sb_uv_update,
                            blk.coeff_tmp_u + blk_coded_area_uv, pcs.coeff_sb_v + ctx.coded_area_sb_uv_update,
                            blk.coeff_tmp_v + blk_coded_area_uv, blk.y_has_coeff, blk.u_has_coeff,
                            blk.v_has_coeff);
            }

            // Perform CDF update (MD feature) if enabled: the landed
            // updateCoeffCdf with the carrier assembled from the walk
            // (the pcs/ctx/blk derivation the reference's own
            // update_coeff_cdf preamble resolves).
            if (pcs.update_coef) {
                UpdateCoeffCdfCarrier c{};
                c.tx_depth = tx_depth;
                c.txb_itr = ctx.txb_itr;
                c.has_uv = ctx.has_uv;
                c.is_inter = static_cast<std::uint8_t>(isInterBlock(&blk.block_mi));
                c.bsize = ctx.bsize;
                c.tx_size = tx_size;
                c.tx_size_uv = tx_size_uv;
                c.tx_type = blk.tx_type[ctx.txb_itr];
                c.tx_type_uv = blk.tx_type_uv;
                c.y_has_coeff = blk.y_has_coeff;
                c.u_has_coeff = blk.u_has_coeff;
                c.v_has_coeff = blk.v_has_coeff;
                c.eob_y = blk.eob.y[ctx.txb_itr];
                // clamp chroma index: eob.u/v are [MAX_TXB_COUNT_UV], only
                // used when in range
                c.eob_u = blk.eob.u[ctx.txb_itr < kMaxTxbCountUv ? ctx.txb_itr : 0];
                c.eob_v = blk.eob.v[ctx.txb_itr < kMaxTxbCountUv ? ctx.txb_itr : 0];
                c.quant_dc_y = blk.quant_dc.y[ctx.txb_itr];
                c.quant_dc_u = blk.quant_dc.u[ctx.txb_itr];
                c.quant_dc_v = blk.quant_dc.v[ctx.txb_itr];
                c.blk_org_x = ctx.blk_org_x;
                c.blk_org_y = ctx.blk_org_y;
                c.coded_area_sb_update = ctx.coded_area_sb_update;
                c.coded_area_sb_uv_update = ctx.coded_area_sb_uv_update;
                c.coeff_y = pcs.coeff_sb_y + ctx.coded_area_sb_update;
                c.coeff_u = pcs.coeff_sb_u + ctx.coded_area_sb_uv_update;
                c.coeff_v = pcs.coeff_sb_v + ctx.coded_area_sb_uv_update;
                c.reduced_tx_set = pcs.reduced_tx_set;
                c.md_rate_est_ctx = pcs.md_rate_est_ctx;
                c.ec_ctx = pcs.ec_ctx;
                c.ec_syntax_ctx = pcs.ec_syntax_ctx;
                c.levels_buf = pcs.levels_buf;
                c.coeff_contexts = pcs.coeff_contexts;
                c.fast_coeff_est_level = pcs.fast_coeff_est_level;
                c.subres_step = pcs.subres_step;
                c.lumaMode = blk.block_mi.mode;
                c.filterIntraMode = static_cast<std::int32_t>(blk.block_mi.filter_intra_mode);
                // the NA ring hoists (entropy_coding.c:252-:254 na_top/left_
                // ptr_pu) + the unit widths (eb_tx_size_*_unit; the :258-:261
                // frame-edge clamp is the A6C named carrier-convention park)
                const NeighborArrayUnit* luma_na = pcs.ep_luma_dc_sign_na_update;
                const NeighborArrayUnit* cb_na = pcs.ep_cb_dc_sign_na_update;
                const NeighborArrayUnit* cr_na = pcs.ep_cr_dc_sign_na_update;
                const std::uint32_t txb_origin_x =
                    ctx.blk_org_x + txOrg[ctx.bsize][c.is_inter][tx_depth][ctx.txb_itr].x;
                const std::uint32_t txb_origin_y =
                    ctx.blk_org_y + txOrg[ctx.bsize][c.is_inter][tx_depth][ctx.txb_itr].y;
                c.ep_luma_na_above = luma_na->top_array + (txb_origin_x >> luma_na->granularity_log2);
                c.ep_luma_na_left = luma_na->left_array + (txb_origin_y >> luma_na->granularity_log2);
                c.luma_txb_w_unit = entropy::ebTxSizeWideUnit[tx_size];
                c.luma_txb_h_unit = entropy::ebTxSizeHighUnit[tx_size];
                c.ep_luma_dc_sign_na_write = pcs.ep_luma_dc_sign_na_update;
                const std::uint32_t uv_origin_x = (txb_origin_x & ~(kRoundUvX - 1)) >> 1;
                const std::uint32_t uv_origin_y = (txb_origin_y & ~(kRoundUvX - 1)) >> 1;
                c.ep_cb_na_above = cb_na->top_array + (uv_origin_x >> cb_na->granularity_log2);
                c.ep_cb_na_left = cb_na->left_array + (uv_origin_y >> cb_na->granularity_log2);
                c.ep_cr_na_above = cr_na->top_array + (uv_origin_x >> cr_na->granularity_log2);
                c.ep_cr_na_left = cr_na->left_array + (uv_origin_y >> cr_na->granularity_log2);
                c.ep_cb_dc_sign_na_write = pcs.ep_cb_dc_sign_na_update;
                c.ep_cr_dc_sign_na_write = pcs.ep_cr_dc_sign_na_update;
                std::uint64_t y_bits = 0;
                std::uint64_t cb_bits = 0;
                std::uint64_t cr_bits = 0;
                updateCoeffCdf(c, &y_bits, &cb_bits, &cr_bits);
            }

            blk_coded_area += tx_width * tx_height;
            ctx.coded_area_sb_update += tx_width * tx_height;


            if (ctx.has_uv && uv_pass) {
                blk_coded_area_uv += tx_width_uv * tx_height_uv;
                ctx.coded_area_sb_uv_update += tx_width_uv * tx_height_uv;
            }
        }
    }

    // If not bypassed, the parked svt_aom_update_mi_map_enc_dec call
    // (coding_loop.c:1694; the AMVP1 mi-map quartet wall) consumes the
    // md_ctx blk_org/geom writes the reference makes first:
    if (!ctx.bypass_encdec) {
        ctx.md_blk_org_x = ctx.blk_org_x;
        ctx.md_blk_org_y = ctx.blk_org_y;
        ctx.md_bsize = ctx.bsize;
        // svt_aom_update_mi_map_enc_dec(blk_ptr, md_ctx, pcs) - NAMED-PARKED
    }

    // CONFIG_ENABLE_MD_CDF_UPDATE = 1 (the pinned build)
    if (pcs.update_se) {
        // Update the partition Neighbor Array
        neighborArrayUnitModeWritePu(pcs.ep_partition_context_na,
                                     const_cast<std::uint8_t*>(&partitionContextLookupAbove[ctx.bsize]),
                                     ctx.blk_org_x, ctx.blk_org_y, ctx.bwidth, ctx.bheight, kNaTopMask);
        neighborArrayUnitModeWritePu(pcs.ep_partition_context_na,
                                     const_cast<std::uint8_t*>(&partitionContextLookupLeft[ctx.bsize]),
                                     ctx.blk_org_x, ctx.blk_org_y, ctx.bwidth, ctx.bheight, kNaLeftMask);

        // Update the CDFs based on the current block
        blk.tile_ctx = pcs.ec_ctx_array_slice;
        blk.above_txfm_context = naTopPtrPu(pcs.ep_txfm_context_na, ctx.blk_org_x);
        blk.left_txfm_context = naLeftPtrPu(pcs.ep_txfm_context_na, ctx.blk_org_y);
        pcs.txSizeBitsFn(pcs, blk.segment_id, pcs.md_rate_est_ctx, blk.av1xd, blk.mi0,
                         entropy::txDepthToTxSize[blk.block_mi.tx_depth][ctx.bsize], pcs.tx_mode, ctx.bsize,
                         static_cast<std::uint8_t>(!blk.block_has_coeff), pcs.ec_ctx_array_slice,
                         1 /*allow_update_cdf*/);
        pcs.updateStatsFn(pcs, &blk, ctx.blk_org_y >> kMiSizeLog2, ctx.blk_org_x >> kMiSizeLog2);
    }


    // Copy final symbols and mode info from MD array to SB ptr
    // Data will be overwritten each iteration, so copying is useful. Data
    // is updated at EntropyCoding.
    EcBlk* const final_blk = &sb.final_blk_arr[sb.final_blk_cnt];
    final_blk->av1xd = nullptr;
    // ENCDEC palette info buffer
    {
        if (entropy::allowPalette(pcs.palette_level, ctx.bsize)) {
            ecRtimeAllocPaletteInfo(final_blk, pcs.palette_storage, pcs.palette_map_storage);
        } else {
            final_blk->palette_info = nullptr;
        }
    }
    const ClBlk* src_cu = &blk;
    EcBlk* dst_cu = final_blk;
    if (output) {
        *output = final_blk;
    }
    moveBlkData(pcs.palette_level, ctx.bsize, *src_cu, *dst_cu);
    final_blk->av1xd = sb.av1xd;
    ++sb.final_blk_cnt;
    // MFMV Update
    if (pcs.mfmv_enabled && pcs.slice_type != pd::kISlice && pcs.is_ref) {
        const std::int32_t mi_stride = pcs.mi_stride;
        const std::int32_t mi_row = ctx.blk_org_y >> kMiSizeLog2;
        const std::int32_t mi_col = ctx.blk_org_x >> kMiSizeLog2;
        const std::int32_t offset = mi_row * mi_stride + mi_col;
        const MbModeInfo* mbmi = pcs.mi_grid_entry;
        (void)offset;
        const int x_mis = std::min<int>(ctx.bwidth >> kMiSizeLog2, pcs.cm_mi_cols - mi_col);
        const int y_mis = std::min<int>(ctx.bheight >> kMiSizeLog2, pcs.cm_mi_rows - mi_row);

        CopyFrameMvsMi mi{};
        mi.ref_frame[0] = mbmi->block_mi.ref_frame[0];
        mi.ref_frame[1] = mbmi->block_mi.ref_frame[1];
        mi.mv[0][0] = mbmi->block_mi.mv[0][0];
        mi.mv[0][1] = mbmi->block_mi.mv[0][1];
        mi.mv[1][0] = mbmi->block_mi.mv[1][0];
        mi.mv[1][1] = mbmi->block_mi.mv[1][1];
        av1CopyFrameMvs(mi, mi_row, mi_col, x_mis, y_mis, pcs.frame_mvs_ref_frame, pcs.frame_mvs_mv,
                        pcs.frame_mvs_stride, pcs.ref_frame_side);
    }
    return !ctx.bypass_encdec;
}

// ---------------------------------------------------------------------------
// S4c helpers: the na ring pointers + the palette alloc form
// ---------------------------------------------------------------------------

// neighbor_arrays.h:194-:200.
std::uint8_t* naTopPtrPu(const NeighborArrayUnit* na, std::uint32_t loc_x) {
    return na->top_array + (loc_x >> 2);
}

std::uint8_t* naLeftPtrPu(const NeighborArrayUnit* na, std::uint32_t loc_y) {
    return na->left_array + (loc_y >> 2);
}

// ec_rtime_alloc_palette_info (coding_loop.c:34-:39) minus EB_MALLOC.
void ecRtimeAllocPaletteInfo(EcBlk* blk, PaletteInfo* palette_storage, std::uint8_t* map_storage) {
    blk->palette_info = palette_storage;
    blk->palette_info->color_idx_map = map_storage;
}

// ---------------------------------------------------------------------------
// av1_encode_generate_recon (coding_loop.c:596-:679)
// ---------------------------------------------------------------------------

void encodeGenerateRecon(const EncodeReconCarrier& c, std::uint32_t org_x, std::uint32_t org_y) {
    const ClBlk* blk_ptr = c.blk;

    //**********************************
    // Luma
    //**********************************
    if (c.component_mask & kPictureBufferDescLumaMask) {
        if ((blk_ptr->y_has_coeff & (1 << c.txb_itr)) && blk_ptr->block_mi.skip_mode == false) {
            const entropy::TxSize tx_size =
                entropy::txDepthToTxSize[blk_ptr->block_mi.tx_depth][c.bsize];
            const std::uint32_t pred_luma_offset = (org_y * c.pred_y_stride) + org_x;
            mdc::invTransformReconWrapper(c.res_y, c.coded_area_sb, c.pred_y, pred_luma_offset, c.pred_y_stride,
                                          c.pred_y, pred_luma_offset, c.pred_y_stride, c.hbd != 0, tx_size,
                                          blk_ptr->tx_type[c.txb_itr], c.eob[0], c.lossless != 0);
        }
    }

    //**********************************
    // Cr
    //**********************************
    if (c.component_mask & kPictureBufferDescChromaMask) {
        const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(c.bsize, 1, 1);
        const std::uint32_t round_origin_x = (org_x >> 3) << 3;  // ROUND_UV
        const std::uint32_t round_origin_y = (org_y >> 3) << 3;

        //**********************************
        // Cb
        //**********************************
        if ((blk_ptr->u_has_coeff & (1 << c.txb_itr)) && blk_ptr->block_mi.skip_mode == false) {

            const std::uint32_t pred_offset_cb = ((round_origin_y >> 1) * c.pred_u_stride) + (round_origin_x >> 1);
            mdc::invTransformReconWrapper(c.res_u, c.coded_area_sb_uv, c.pred_u, pred_offset_cb, c.pred_u_stride,
                                          c.pred_u, pred_offset_cb, c.pred_u_stride, c.hbd != 0, tx_size_uv,
                                          blk_ptr->tx_type_uv, c.eob[1], c.lossless != 0);
        }

        //**********************************
        // Cr
        //**********************************
        if ((blk_ptr->v_has_coeff & (1 << c.txb_itr)) && blk_ptr->block_mi.skip_mode == false) {
            const std::uint32_t pred_offset_cr = ((round_origin_y >> 1) * c.pred_v_stride) + (round_origin_x >> 1);
            mdc::invTransformReconWrapper(c.res_v, c.coded_area_sb_uv, c.pred_v, pred_offset_cr, c.pred_v_stride,
                                          c.pred_v, pred_offset_cr, c.pred_v_stride, c.hbd != 0, tx_size_uv,
                                          blk_ptr->tx_type_uv, c.eob[2], c.lossless != 0);
        }
    }
}


// ---------------------------------------------------------------------------
// av1_encode_loop (coding_loop.c:307-:575)
// ---------------------------------------------------------------------------

// definitions.h:327 ROUND_UV.
namespace {
inline std::uint32_t roundUv(std::uint32_t x) {
    return (x >> 3) << 3;
}
}  // namespace

void encodeLoop(EncodeLoopCarrier& c, std::uint32_t org_x, std::uint32_t org_y, std::uint16_t* eob) {
    const ClBlk* blk_ptr = c.blk;
    const std::uint32_t qindex = c.qindex;
    const bool is_16bit = c.is_16bit != 0;
    const std::uint32_t bit_depth = c.bit_depth;

    const bool is_inter = isInterBlock(&blk_ptr->block_mi) != 0;
    const std::uint32_t round_origin_x = roundUv(org_x);  // for Chroma blocks with size of 4
    const std::uint32_t round_origin_y = roundUv(org_y);
    const std::uint8_t tx_depth = blk_ptr->block_mi.tx_depth;
    // Get the tx origin coordinates within the SB (not frame)
    const std::uint16_t tx_org_x = static_cast<std::uint16_t>(org_x - c.sb_origin_x);
    const std::uint16_t tx_org_y = static_cast<std::uint16_t>(org_y - c.sb_origin_y);

    std::uint32_t input_luma_offset, input_cb_offset, input_cr_offset;
    std::uint32_t pred_luma_offset, pred_cb_offset, pred_cr_offset;
    std::uint32_t scratch_luma_offset, scratch_cb_offset, scratch_cr_offset;
    if (is_16bit) {
        input_luma_offset = tx_org_x + tx_org_y * c.input_y_stride;
        input_cb_offset = roundUv(tx_org_x) / 2 + roundUv(tx_org_y) / 2 * c.input_u_stride;
        input_cr_offset = roundUv(tx_org_x) / 2 + roundUv(tx_org_y) / 2 * c.input_v_stride;
        pred_luma_offset = (org_y * c.pred_y_stride) + org_x;
        pred_cb_offset = (round_origin_x >> 1) + ((round_origin_y >> 1) * c.pred_u_stride);
        pred_cr_offset = (round_origin_x >> 1) + ((round_origin_y >> 1) * c.pred_v_stride);
    } else {
        input_luma_offset = (org_y * c.input_y_stride) + org_x;
        input_cb_offset = ((round_origin_y >> 1) * c.input_u_stride) + (round_origin_x >> 1);
        input_cr_offset = ((round_origin_y >> 1) * c.input_v_stride) + (round_origin_x >> 1);

        pred_luma_offset = org_x + (org_y * c.pred_y_stride);
        pred_cb_offset = (round_origin_x >> 1) + ((round_origin_y >> 1) * c.pred_u_stride);
        pred_cr_offset = (round_origin_x >> 1) + ((round_origin_y >> 1) * c.pred_v_stride);
    }

    if (c.bit_depth != 0 /* EB_EIGHT_BIT */) {
        // Get the block origin coordinates within the SB (not frame)
        const std::uint16_t blk_org_x_in_sb = static_cast<std::uint16_t>(c.md_blk_org_x - c.sb_origin_x);
        const std::uint16_t blk_org_y_in_sb = static_cast<std::uint16_t>(c.md_blk_org_y - c.sb_origin_y);
        scratch_luma_offset = blk_org_x_in_sb + blk_org_y_in_sb * c.residual_y_stride;
        scratch_cb_offset = roundUv(blk_org_x_in_sb) / 2 + roundUv(blk_org_y_in_sb) / 2 * c.residual_u_stride;
        scratch_cr_offset = roundUv(blk_org_x_in_sb) / 2 + roundUv(blk_org_y_in_sb) / 2 * c.residual_v_stride;
    } else {
        scratch_luma_offset = tx_org_x + tx_org_y * c.residual_y_stride;
        scratch_cb_offset = roundUv(tx_org_x) / 2 + roundUv(tx_org_y) / 2 * c.residual_u_stride;
        scratch_cr_offset = roundUv(tx_org_x) / 2 + roundUv(tx_org_y) / 2 * c.residual_v_stride;
    }
    c.three_quad_energy = 0;

    if (c.blk_lambda_tuning) {
        c.tuneLambdaFn(*c.ed);
    } else if (c.tune == kTuneSsim || c.tune == kTuneIq || c.tune == kTuneMsSsim) {
        c.ssimRdmultFn(*c.ed, c.md_blk_org_y / 4, c.md_blk_org_x / 4);
    }

    //**********************************
    // Luma
    //**********************************
    if (c.component_mask == kPictureBufferDescFullMask || c.component_mask == kPictureBufferDescLumaMask) {
        if (c.md_skip_blk) {
        eob[0] = 0;
        c.blk->quant_dc.y[c.txb_itr] = 0;
    } else {
        const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][c.bsize];
        const int tx_width = entropy::txSizeWide[tx_size];
        const int tx_height = entropy::txSizeHigh[tx_size];
        residualKernel(c.input_y, input_luma_offset, c.input_y_stride, c.pred_y, pred_luma_offset, c.pred_y_stride,
                       c.residual_y, scratch_luma_offset, c.residual_y_stride, is_16bit, tx_width, tx_height);
        EstimateTransformArgs ea{};
        ea.residual = c.residual_y + scratch_luma_offset;
        ea.residual_stride = c.residual_y_stride;
        ea.coeff_buffer = c.transform_y + c.coded_area_sb;
        ea.tx_size = tx_size;
        ea.three_quad_energy = &c.three_quad_energy;
        ea.bit_depth = bit_depth;
        ea.tx_type = blk_ptr->tx_type[c.txb_itr];
        ea.component_type = 0;  // PLANE_TYPE_Y
        c.estimateTransformFn(*c.pcs, *c.ed, ea);

        QuantizeInvQuantizeArgs qa{};
        qa.coeff = c.transform_y + c.coded_area_sb;
        qa.quant_coeff = c.coeff_sb_y + c.coded_area_sb;
        qa.recon_coeff = c.inverse_quant_y + c.coded_area_sb;
        qa.qindex = qindex;
        qa.segmentation_qp_offset = c.seg_qp;
        qa.txsize = tx_size;
        qa.eob = &eob[0];
        qa.component_type = 0;  // COMPONENT_LUMA
        qa.bit_depth = bit_depth;
        qa.tx_type = blk_ptr->tx_type[c.txb_itr];
        qa.txb_skip_context = c.luma_txb_skip_context;
        qa.dc_sign_context = c.luma_dc_sign_context;
        qa.pred_mode = blk_ptr->block_mi.mode;
        qa.lambda = c.full_lambda_md[(bit_depth == 1 /* EB_TEN_BIT */) ? kEb10BitMd : kEb8BitMd];
        c.blk->quant_dc.y[c.txb_itr] = c.quantizeInvQuantizeFn(*c.pcs, *c.ed, qa);
        }
    }

    c.blk->y_has_coeff |= (eob[0] > 0) << c.txb_itr;
    c.blk->eob.y[c.txb_itr] = eob[0];

    if (eob[0] == 0) {
        c.blk->tx_type[c.txb_itr] = entropy::DCT_DCT;
        // INTER. Chroma follows Luma in transform type
        if (c.txb_itr == 0 && is_inter) {
            c.blk->tx_type_uv = entropy::DCT_DCT;
        }
    }

    if (c.component_mask == kPictureBufferDescFullMask || c.component_mask == kPictureBufferDescChromaMask) {
        // If chroma uses CfL prediction, generate predicted samples based on
        // previously computed recon luma samples. The recon luma samples must
        // be from a previous call to av1_encode_loop/av1_encode_generate_recon
        // because this function does not generate reconstructed samples.
        if (isIntraMode(blk_ptr->block_mi.mode) && blk_ptr->block_mi.uv_mode == entropy::UV_CFL_PRED) {
            c.cflPredFn(*c.ed);
        }

        //**********************************
        // Chroma
        //**********************************
        if (c.md_skip_blk) {
            eob[1] = 0;
            c.blk->quant_dc.u[c.txb_itr] = 0;
            eob[2] = 0;
            c.blk->quant_dc.v[c.txb_itr] = 0;
        } else {
            const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(c.bsize, 1, 1);
            const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
            const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];
            //**********************************
            // Cb
            //**********************************
            residualKernel(c.input_u, input_cb_offset, c.input_u_stride, c.pred_u, pred_cb_offset, c.pred_u_stride,
                           c.residual_u, scratch_cb_offset, c.residual_u_stride, is_16bit, tx_width_uv,
                           tx_height_uv);
            EstimateTransformArgs ea{};
            ea.residual = c.residual_u + scratch_cb_offset;
            ea.residual_stride = c.residual_u_stride;
            ea.coeff_buffer = c.transform_u + c.coded_area_sb_uv;
            ea.tx_size = tx_size_uv;
            ea.three_quad_energy = &c.three_quad_energy;
            ea.bit_depth = bit_depth;
            ea.tx_type = blk_ptr->tx_type_uv;
            ea.component_type = 1;  // PLANE_TYPE_UV
            c.estimateTransformFn(*c.pcs, *c.ed, ea);

            QuantizeInvQuantizeArgs qa{};
            qa.coeff = c.transform_u + c.coded_area_sb_uv;
            qa.quant_coeff = c.coeff_sb_u + c.coded_area_sb_uv;
            qa.recon_coeff = c.inverse_quant_u + c.coded_area_sb_uv;
            qa.qindex = qindex;
            qa.segmentation_qp_offset = c.seg_qp;
            qa.txsize = tx_size_uv;
            qa.eob = &eob[1];
            qa.component_type = 1;  // COMPONENT_CHROMA_CB
            qa.bit_depth = bit_depth;
            qa.tx_type = blk_ptr->tx_type_uv;
            qa.txb_skip_context = c.cb_txb_skip_context;
            qa.dc_sign_context = c.cb_dc_sign_context;
            qa.pred_mode = blk_ptr->block_mi.mode;
            qa.lambda = c.full_lambda_md[(bit_depth == 1) ? kEb10BitMd : kEb8BitMd];
            c.blk->quant_dc.u[c.txb_itr] = c.quantizeInvQuantizeFn(*c.pcs, *c.ed, qa);

            //**********************************
            // Cr
            //**********************************
            residualKernel(c.input_v, input_cr_offset, c.input_v_stride, c.pred_v, pred_cr_offset, c.pred_v_stride,
                           c.residual_v, scratch_cr_offset, c.residual_v_stride, is_16bit, tx_width_uv,
                           tx_height_uv);
            EstimateTransformArgs ea2{};
            // the reference's own :537 scratch_cb_offset read for the V row
            ea2.residual = c.residual_v + scratch_cb_offset;
            ea2.residual_stride = c.residual_v_stride;
            ea2.coeff_buffer = c.transform_v + c.coded_area_sb_uv;
            ea2.tx_size = tx_size_uv;
            ea2.three_quad_energy = &c.three_quad_energy;
            ea2.bit_depth = bit_depth;
            ea2.tx_type = blk_ptr->tx_type_uv;
            ea2.component_type = 1;  // PLANE_TYPE_UV
            c.estimateTransformFn(*c.pcs, *c.ed, ea2);

            QuantizeInvQuantizeArgs qa2{};
            qa2.coeff = c.transform_v + c.coded_area_sb_uv;
            qa2.quant_coeff = c.coeff_sb_v + c.coded_area_sb_uv;
            qa2.recon_coeff = c.inverse_quant_v + c.coded_area_sb_uv;
            qa2.qindex = qindex;
            qa2.segmentation_qp_offset = c.seg_qp;
            qa2.txsize = tx_size_uv;
            qa2.eob = &eob[2];
            qa2.component_type = 2;  // COMPONENT_CHROMA_CR
            qa2.bit_depth = bit_depth;
            qa2.tx_type = blk_ptr->tx_type_uv;
            qa2.txb_skip_context = c.cr_txb_skip_context;
            qa2.dc_sign_context = c.cr_dc_sign_context;
            qa2.pred_mode = blk_ptr->block_mi.mode;
            qa2.lambda = c.full_lambda_md[(bit_depth == 1) ? kEb10BitMd : kEb8BitMd];
            c.blk->quant_dc.v[c.txb_itr] = c.quantizeInvQuantizeFn(*c.pcs, *c.ed, qa2);
        }

        c.blk->u_has_coeff |= (eob[1] > 0) << c.txb_itr;
        c.blk->v_has_coeff |= (eob[2] > 0) << c.txb_itr;
        c.blk->eob.u[c.txb_itr] = eob[1];
        c.blk->eob.v[c.txb_itr] = eob[2];
    }
}

// ---------------------------------------------------------------------------
// perform_intra_coding_loop (coding_loop.c:722-:1034)
// ---------------------------------------------------------------------------

// enc_intra_prediction.h:24-:41 svt_aom_intra_unit (the 13 intra modes).
const IntraSize intraUnit[13] = {{1, 1}, {1, 1}, {1, 1}, {2, 1}, {1, 1}, {1, 1}, {1, 1},
                                 {1, 2}, {2, 1}, {1, 1}, {1, 1}, {1, 1}, {2, 2}};

namespace {
// the :258-:261 txb-unit width clamps (entropy_coding.c's pcs wrapper;
// the A6C carrier convention passes the unclamped units - named).
inline std::int32_t txbUnitW(entropy::TxSize tx_size, std::int32_t plane_shift, const ClPcs& pcs,
                             std::uint32_t origin_x) {
    const std::int32_t unit = entropy::ebTxSizeWideUnit[tx_size];
    const std::int32_t avail = (std::int32_t)((pcs.aligned_width >> plane_shift) - origin_x) >> 2;
    return unit < avail ? unit : avail;
}
inline std::int32_t txbUnitH(entropy::TxSize tx_size, std::int32_t plane_shift, const ClPcs& pcs,
                             std::uint32_t origin_y) {
    const std::int32_t unit = entropy::ebTxSizeHighUnit[tx_size];
    const std::int32_t avail = (std::int32_t)((pcs.aligned_height >> plane_shift) - origin_y) >> 2;
    return unit < avail ? unit : avail;
}
}  // namespace

void performIntraCodingLoop(IntraCodingLoopCarrier& c) {
    ClBlk* blk_ptr = c.blk;
    const std::uint8_t is_inter = 0;  // set to 0 b/c this is the intra path

    blk_ptr->y_has_coeff = 0;
    blk_ptr->u_has_coeff = 0;
    blk_ptr->v_has_coeff = 0;
    std::uint16_t eobs[kMaxTxbCount][3];
    const std::uint8_t tx_depth = blk_ptr->block_mi.tx_depth;
    const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][c.bsize];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(c.bsize, 1, 1);
    const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
    const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];
    const std::uint32_t tot_tu = entropy::txBlocksPerDepth[c.bsize][tx_depth];
    const std::uint32_t sb_size_luma = c.sb_size;
    const std::uint32_t sb_size_chroma = c.sb_size >> 1;

    // Luma path
    for (c.txb_itr = 0; c.txb_itr < tot_tu; c.txb_itr++) {
        const std::uint16_t txb_origin_x = static_cast<std::uint16_t>(
            c.blk_org_x + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].x);
        const std::uint16_t txb_origin_y = static_cast<std::uint16_t>(
            c.blk_org_y + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].y);
        c.luma_txb_skip_context = 0;
        c.luma_dc_sign_context = 0;
        int luma_skip = 0;
        int luma_dc = 0;
        {
            const NeighborArrayUnit* na = c.ep_luma_dc_sign_na;
            entropy::getTxbCtx(na->top_array + (txb_origin_x >> na->granularity_log2),
                               na->left_array + (txb_origin_y >> na->granularity_log2),
                               txbUnitW(tx_size, 0, *c.pcs, txb_origin_x), txbUnitH(tx_size, 0, *c.pcs, txb_origin_y),
                               0, c.bsize, tx_size, &luma_skip, &luma_dc);
        }
        c.luma_txb_skip_context = static_cast<std::int16_t>(luma_skip);
        c.luma_dc_sign_context = static_cast<std::int16_t>(luma_dc);

        // Copy neighbour arrays for intra prediction
        const l16_rdo::PredictionMode mode = blk_ptr->block_mi.mode;
        const int ang = blk_ptr->block_mi.angle_delta[0];  // PLANE_TYPE_Y
        const IntraSize intra_size = ang == 0 ? intraUnit[mode] : IntraSize{2, 2};
        std::uint8_t top_neigh_array[(64 * 2 + 1) << 1];
        std::uint8_t left_neigh_array[(64 * 2 + 1) << 1];
        std::memset(top_neigh_array, 0, sizeof(top_neigh_array));
        std::memset(left_neigh_array, 0, sizeof(left_neigh_array));
        const NeighborArrayUnit* ep_luma_recon_na = c.ep_luma_recon_na;
        if (txb_origin_y != 0) {
            std::memcpy(top_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit),
                        ep_luma_recon_na->top_array + (txb_origin_x << c.is_16bit),
                        static_cast<std::size_t>((tx_width * intra_size.top) << c.is_16bit));
        }

        if (txb_origin_x != 0) {
            const std::uint16_t multipler =
                (txb_origin_y % sb_size_luma + tx_height * intra_size.left) > sb_size_luma ? 1 : intra_size.left;
            std::memcpy(left_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit),
                        ep_luma_recon_na->left_array + (txb_origin_y << c.is_16bit),
                        static_cast<std::size_t>((tx_height * multipler) << c.is_16bit));
        }

        if (txb_origin_y != 0 && txb_origin_x != 0) {
            const std::uint32_t tl_offset =
                getNeighborArrayUnitTopLeftIndex(ep_luma_recon_na, txb_origin_x, txb_origin_y);
            if (c.is_16bit) {
                std::uint16_t* top_hbd = reinterpret_cast<std::uint16_t*>(top_neigh_array);
                std::uint16_t* left_hbd = reinterpret_cast<std::uint16_t*>(left_neigh_array);
                top_hbd[0] = left_hbd[0] =
                    reinterpret_cast<const std::uint16_t*>(ep_luma_recon_na->top_left_array)[tl_offset];

            } else {
                top_neigh_array[0] = left_neigh_array[0] = ep_luma_recon_na->top_left_array[tl_offset];
            }
        }

        PredictIntraBlockArgs pa{};
        pa.bsize = c.bsize;
        pa.tx_size = tx_size;
        pa.mode = mode;
        pa.angle_delta = blk_ptr->block_mi.angle_delta[0];
        pa.use_palette = blk_ptr->palette_size[0] > 0 ? 1 : 0;
        pa.filter_intra_mode = blk_ptr->block_mi.filter_intra_mode;
        pa.top_neigh = top_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit);
        pa.left_neigh = left_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit);
    pa.plane = 0;  // PLANE_Y
    pa.shape = c.shape;
    pa.dst_offset_x = txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].x >> 2;
        pa.dst_offset_y = txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].y >> 2;
        pa.txb_origin_x = txb_origin_x;
        pa.txb_origin_y = txb_origin_y;
        pa.bit_depth = c.bit_depth;
        c.predictIntraBlockFn(*c.ed, pa, c.recon_y, c.recon_y_stride, c.recon_u, c.recon_u_stride, c.recon_v,
                              c.recon_v_stride);

        // Encode Transform Unit -INTRA-
        {
            EncodeLoopCarrier el{};
            el.pcs = c.pcs;
            el.ed = c.ed;
            el.blk = blk_ptr;
            el.bsize = c.bsize;
            el.bwidth = 0;
            el.bheight = 0;
            el.bwidth_uv = 0;
            el.bheight_uv = 0;
            el.txb_itr = c.txb_itr;
            el.coded_area_sb = c.coded_area_sb;
            el.coded_area_sb_uv = c.coded_area_sb_uv;
            el.is_16bit = c.is_16bit;
            el.bit_depth = c.bit_depth;
            el.md_skip_blk = 0;
            el.component_mask = kPictureBufferDescLumaMask;
            el.three_quad_energy = 0;
            el.sb_origin_x = c.sb_origin_x;
            el.sb_origin_y = c.sb_origin_y;
            el.md_blk_org_x = c.blk_org_x;
            el.md_blk_org_y = c.blk_org_y;
            el.input_y = c.input_y;
            el.input_y_stride = c.input_y_stride;
            el.input_u = c.input_u;
            el.input_u_stride = c.input_u_stride;
            el.input_v = c.input_v;
            el.input_v_stride = c.input_v_stride;
            el.pred_y = c.recon_y;
            el.pred_y_stride = c.recon_y_stride;
            el.pred_u = c.recon_u;
            el.pred_u_stride = c.recon_u_stride;
            el.pred_v = c.recon_v;
            el.pred_v_stride = c.recon_v_stride;
            el.coeff_sb_y = c.coeff_sb_y;
            el.coeff_sb_u = c.coeff_sb_u;
            el.coeff_sb_v = c.coeff_sb_v;
            el.residual_y = c.residual_y;
            el.residual_y_stride = c.residual_y_stride;
            el.residual_u = c.residual_u;
            el.residual_u_stride = c.residual_u_stride;
            el.residual_v = c.residual_v;
            el.residual_v_stride = c.residual_v_stride;
            el.transform_y = c.transform_y;
            el.transform_u = c.transform_u;
            el.transform_v = c.transform_v;
            el.inverse_quant_y = c.inverse_quant_y;
            el.inverse_quant_u = c.inverse_quant_u;
            el.inverse_quant_v = c.inverse_quant_v;
            el.qindex = blk_ptr->qindex;
            el.seg_qp = 0;
            el.full_lambda_md[0] = c.full_lambda_md[0];
            el.full_lambda_md[1] = c.full_lambda_md[1];
            el.luma_txb_skip_context = c.luma_txb_skip_context;
            el.luma_dc_sign_context = c.luma_dc_sign_context;
            el.cb_txb_skip_context = c.cb_txb_skip_context;
            el.cb_dc_sign_context = c.cb_dc_sign_context;
            el.cr_txb_skip_context = c.cr_txb_skip_context;
            el.cr_dc_sign_context = c.cr_dc_sign_context;
            el.estimateTransformFn = c.estimateTransformFn;
            el.quantizeInvQuantizeFn = c.quantizeInvQuantizeFn;
            std::uint16_t* eob = eobs[c.txb_itr];
            encodeLoop(el, txb_origin_x, txb_origin_y, eob);
        }
        {
            EncodeReconCarrier er{};
            er.blk = blk_ptr;
            er.bsize = c.bsize;
            er.txb_itr = c.txb_itr;
            er.coded_area_sb = c.coded_area_sb;
            er.coded_area_sb_uv = c.coded_area_sb_uv;
            er.hbd = 0;
            er.lossless = 0;
            er.pred_y = c.recon_y;
            er.pred_y_stride = c.recon_y_stride;
            er.pred_u = c.recon_u;
            er.pred_u_stride = c.recon_u_stride;
            er.pred_v = c.recon_v;
            er.pred_v_stride = c.recon_v_stride;
            er.res_y = c.inverse_quant_y;
            er.res_u = c.inverse_quant_u;
            er.res_v = c.inverse_quant_v;
            er.component_mask = kPictureBufferDescLumaMask;
            er.eob = eobs[c.txb_itr];
            encodeGenerateRecon(er, txb_origin_x, txb_origin_y);
        }

        // Update Recon Samples-INTRA-
        encodePassUpdateReconSampleNeighbourArrays(c.ep_luma_recon_na, c.ep_cb_recon_na, c.ep_cr_recon_na,
                                                   c.recon_y, c.recon_y_stride, c.recon_u, c.recon_u_stride,
                                                   c.recon_v, c.recon_v_stride, txb_origin_x, txb_origin_y,
                                                   tx_width, tx_height, tx_width_uv, tx_height_uv,
                                                   kPictureBufferDescLumaMask, c.is_16bit != 0);

        c.coded_area_sb += tx_width * tx_height;

        // Update the luma Dc Sign Level Coeff Neighbor Array
        {
            std::uint8_t dc_sign_level_coeff = blk_ptr->quant_dc.y[c.txb_itr];
            neighborArrayUnitModeWritePu(c.ep_luma_dc_sign_na, &dc_sign_level_coeff, txb_origin_x, txb_origin_y,
                                         tx_width, tx_height, kNaTopAndLeftOnlyMask);
        }
    }  // Transform Loop

    // Chroma path

    if (c.has_uv) {
        int cb_skip = 0;
        int cb_dc = 0;
        int cr_skip = 0;
        int cr_dc = 0;
        c.txb_itr = 0;
        const std::uint16_t txb_origin_x = static_cast<std::uint16_t>(
            c.blk_org_x + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].x);
        const std::uint16_t txb_origin_y = static_cast<std::uint16_t>(
            c.blk_org_y + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].y);
        const std::uint32_t blk_originx_uv = (c.blk_org_x >> 3 << 3) >> 1;
        const std::uint32_t blk_originy_uv = (c.blk_org_y >> 3 << 3) >> 1;

        c.cb_txb_skip_context = 0;
        c.cb_dc_sign_context = 0;
        {
            const NeighborArrayUnit* na = c.ep_cb_dc_sign_na;
            entropy::getTxbCtx(na->top_array + (blk_originx_uv >> na->granularity_log2),
                               na->left_array + (blk_originy_uv >> na->granularity_log2),
                               txbUnitW(tx_size_uv, 1, *c.pcs, blk_originx_uv),
                               txbUnitH(tx_size_uv, 1, *c.pcs, blk_originy_uv), 1, getPlaneBlockSize(c.bsize, 1, 1),
                               tx_size_uv, &cb_skip, &cb_dc);
        }

        c.cr_txb_skip_context = 0;
        c.cr_dc_sign_context = 0;
        {
            const NeighborArrayUnit* na = c.ep_cr_dc_sign_na;
            entropy::getTxbCtx(na->top_array + (blk_originx_uv >> na->granularity_log2),
                               na->left_array + (blk_originy_uv >> na->granularity_log2),
                               txbUnitW(tx_size_uv, 1, *c.pcs, blk_originx_uv),
                               txbUnitH(tx_size_uv, 1, *c.pcs, blk_originy_uv), 1, getPlaneBlockSize(c.bsize, 1, 1),
                               tx_size_uv, &cr_skip, &cr_dc);
        }

        c.cb_txb_skip_context = static_cast<std::int16_t>(cb_skip);
        c.cb_dc_sign_context = static_cast<std::int16_t>(cb_dc);
        c.cr_txb_skip_context = static_cast<std::int16_t>(cr_skip);
        c.cr_dc_sign_context = static_cast<std::int16_t>(cr_dc);

        // Generate prediction for both chroma planes
        for (int plane = 1; plane <= 2; ++plane) {
            std::uint8_t top_neigh_array[(64 * 2 + 1) << 1];
            std::uint8_t left_neigh_array[(64 * 2 + 1) << 1];
            std::memset(top_neigh_array, 0, sizeof(top_neigh_array));
            std::memset(left_neigh_array, 0, sizeof(left_neigh_array));

            // Copy neighbour arrays for intra prediction
            const l16_rdo::PredictionMode mode =
                (blk_ptr->block_mi.uv_mode == entropy::UV_CFL_PRED) ? l16_rdo::DC_PRED
                                                                    : (l16_rdo::PredictionMode)blk_ptr->block_mi.uv_mode;
            const int ang = blk_ptr->block_mi.angle_delta[1];  // PLANE_TYPE_UV
            const IntraSize intra_size = ang == 0 ? intraUnit[mode] : IntraSize{2, 2};
            NeighborArrayUnit* eb_uv_neigh_array = plane == 1 ? c.ep_cb_recon_na : c.ep_cr_recon_na;
            if (blk_originy_uv != 0) {
                std::memcpy(top_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit),
                            eb_uv_neigh_array->top_array + (blk_originx_uv << c.is_16bit),
                            static_cast<std::size_t>((c.bwidth_uv * intra_size.top) << c.is_16bit));
            }

            if (blk_originx_uv != 0) {
                const std::uint16_t multipler = (blk_originy_uv % sb_size_chroma + c.bheight_uv * intra_size.left) >
                                                        sb_size_chroma
                                                    ? 1
                                                    : intra_size.left;
                std::memcpy(left_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit),
                            eb_uv_neigh_array->left_array + (blk_originy_uv << c.is_16bit),
                            static_cast<std::size_t>((c.bheight_uv * multipler) << c.is_16bit));
            }

            if (blk_originy_uv != 0 && blk_originx_uv != 0) {
                const std::uint32_t tl_offset =
                    getNeighborArrayUnitTopLeftIndex(eb_uv_neigh_array, blk_originx_uv, blk_originy_uv);
                if (c.is_16bit) {
                    std::uint16_t* top_hbd = reinterpret_cast<std::uint16_t*>(top_neigh_array);
                    std::uint16_t* left_hbd = reinterpret_cast<std::uint16_t*>(left_neigh_array);
                    top_hbd[0] = left_hbd[0] =
                        reinterpret_cast<const std::uint16_t*>(eb_uv_neigh_array->top_left_array)[tl_offset];
                } else {
                    top_neigh_array[0] = left_neigh_array[0] = eb_uv_neigh_array->top_left_array[tl_offset];
                }
            }

            PredictIntraBlockArgs pa{};
            pa.bsize = c.bsize;
            pa.tx_size = tx_size_uv;
            pa.mode = mode;
            pa.angle_delta = blk_ptr->block_mi.angle_delta[1];
            pa.use_palette = 0;  // chroma
            pa.filter_intra_mode = 5;  // FILTER_INTRA_MODES (the sentinel)
            pa.top_neigh = top_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit);
            pa.left_neigh = left_neigh_array + (static_cast<std::size_t>(1) << c.is_16bit);
            pa.plane = plane;
            pa.shape = c.shape;
            pa.dst_offset_x = 0;
            pa.dst_offset_y = 0;
            pa.txb_origin_x = roundUv(c.blk_org_x) >> 1;
            pa.txb_origin_y = roundUv(c.blk_org_y) >> 1;
            pa.bit_depth = c.bit_depth;
            c.predictIntraBlockFn(*c.ed, pa, c.recon_y, c.recon_y_stride, c.recon_u, c.recon_u_stride, c.recon_v,
                                  c.recon_v_stride);
        }

        // Encode Transform Unit -INTRA-
        {
            EncodeLoopCarrier el{};
            // (the chroma mask assembly)
            el.pcs = c.pcs;
            el.ed = c.ed;
            el.blk = blk_ptr;
            el.bsize = c.bsize;
            el.txb_itr = c.txb_itr;
            el.coded_area_sb = c.coded_area_sb;
            el.coded_area_sb_uv = c.coded_area_sb_uv;
            el.is_16bit = c.is_16bit;
            el.bit_depth = c.bit_depth;
            el.md_skip_blk = 0;
            el.component_mask = kPictureBufferDescChromaMask;
            el.three_quad_energy = 0;
            el.sb_origin_x = c.sb_origin_x;
            el.sb_origin_y = c.sb_origin_y;
            el.md_blk_org_x = c.blk_org_x;
            el.md_blk_org_y = c.blk_org_y;
            el.input_y = c.input_y;
            el.input_y_stride = c.input_y_stride;
            el.input_u = c.input_u;
            el.input_u_stride = c.input_u_stride;
            el.input_v = c.input_v;
            el.input_v_stride = c.input_v_stride;
            el.pred_y = c.recon_y;
            el.pred_y_stride = c.recon_y_stride;
            el.pred_u = c.recon_u;
            el.pred_u_stride = c.recon_u_stride;
            el.pred_v = c.recon_v;
            el.pred_v_stride = c.recon_v_stride;
            el.coeff_sb_y = c.coeff_sb_y;
            el.coeff_sb_u = c.coeff_sb_u;
            el.coeff_sb_v = c.coeff_sb_v;
            el.residual_y = c.residual_y;
            el.residual_y_stride = c.residual_y_stride;
            el.residual_u = c.residual_u;
            el.residual_u_stride = c.residual_u_stride;
            el.residual_v = c.residual_v;
            el.residual_v_stride = c.residual_v_stride;
            el.transform_y = c.transform_y;
            el.transform_u = c.transform_u;
            el.transform_v = c.transform_v;
            el.inverse_quant_y = c.inverse_quant_y;
            el.inverse_quant_u = c.inverse_quant_u;
            el.inverse_quant_v = c.inverse_quant_v;
            el.qindex = blk_ptr->qindex;
            el.seg_qp = 0;
            el.full_lambda_md[0] = c.full_lambda_md[0];
            el.full_lambda_md[1] = c.full_lambda_md[1];
            el.luma_txb_skip_context = c.luma_txb_skip_context;
            el.luma_dc_sign_context = c.luma_dc_sign_context;
            el.cb_txb_skip_context = c.cb_txb_skip_context;
            el.cb_dc_sign_context = c.cb_dc_sign_context;
            el.cr_txb_skip_context = c.cr_txb_skip_context;
            el.cr_dc_sign_context = c.cr_dc_sign_context;
            el.estimateTransformFn = c.estimateTransformFn;
            el.quantizeInvQuantizeFn = c.quantizeInvQuantizeFn;
            std::uint16_t* eob = eobs[c.txb_itr];
            encodeLoop(el, txb_origin_x, txb_origin_y, eob);
        }
        {
            EncodeReconCarrier er{};
            er.blk = blk_ptr;
            er.bsize = c.bsize;
            er.txb_itr = c.txb_itr;
            er.coded_area_sb = c.coded_area_sb;
            er.coded_area_sb_uv = c.coded_area_sb_uv;
            er.hbd = 0;
            er.lossless = 0;
            er.pred_y = c.recon_y;
            er.pred_y_stride = c.recon_y_stride;
            er.pred_u = c.recon_u;
            er.pred_u_stride = c.recon_u_stride;
            er.pred_v = c.recon_v;
            er.pred_v_stride = c.recon_v_stride;
            er.res_y = c.inverse_quant_y;
            er.res_u = c.inverse_quant_u;
            er.res_v = c.inverse_quant_v;
            er.component_mask = kPictureBufferDescChromaMask;
            er.eob = eobs[c.txb_itr];
            encodeGenerateRecon(er, txb_origin_x, txb_origin_y);
        }

        // Update Recon Samples-INTRA-
        encodePassUpdateReconSampleNeighbourArrays(c.ep_luma_recon_na, c.ep_cb_recon_na, c.ep_cr_recon_na,
                                                   c.recon_y, c.recon_y_stride, c.recon_u, c.recon_u_stride,
                                                   c.recon_v, c.recon_v_stride, txb_origin_x, txb_origin_y,
                                                   tx_width, tx_height, tx_width_uv, tx_height_uv,
                                                   kPictureBufferDescChromaMask, c.is_16bit != 0);

        c.coded_area_sb_uv += tx_width_uv * tx_height_uv;

        // Update the cb Dc Sign Level Coeff Neighbor Array
        {
            std::uint8_t dc_sign_level_coeff = blk_ptr->quant_dc.u[c.txb_itr];
            neighborArrayUnitModeWritePu(c.ep_cb_dc_sign_na, &dc_sign_level_coeff, roundUv(txb_origin_x) >> 1,
                                         roundUv(txb_origin_y) >> 1, tx_width_uv, tx_height_uv,
                                         kNaTopAndLeftOnlyMask);
        }

        // Update the cr DC Sign Level Coeff Neighbor Array
        {
            std::uint8_t dc_sign_level_coeff = blk_ptr->quant_dc.v[c.txb_itr];
            neighborArrayUnitModeWritePu(c.ep_cr_dc_sign_na, &dc_sign_level_coeff, roundUv(txb_origin_x) >> 1,
                                         roundUv(txb_origin_y) >> 1, tx_width_uv, tx_height_uv,
                                         kNaTopAndLeftOnlyMask);
        }
    }  // Transform Loop
    assert(c.has_uv || (blk_ptr->u_has_coeff == 0 && blk_ptr->v_has_coeff == 0));  // IMPLIES(!has_uv, ...)
    blk_ptr->block_has_coeff = (blk_ptr->y_has_coeff || blk_ptr->u_has_coeff || blk_ptr->v_has_coeff) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// perform_inter_coding_loop (coding_loop.c:1129-:1342)
// ---------------------------------------------------------------------------

// a3c1: the single source of the inter-prediction wall geometry/chroma contract
// (mode 1.2 of docs/m1_a3c_design_2026-12-17.md). mb edges in 1/8-pel units from
// set_mi_row_col (entropy_coding.c:4677-4681): left = -org_x*8, right =
// (frame_w - org_x - bwidth)*8, top = -org_y*8, bottom = (frame_h - org_y -
// bheight)*8. Frame dims from pcs->aligned_width/height; sb from carrier
// sb_size; ss fixed 1,1 until the 4:4:4 carrier gains a source. Intrabc uses
// the recon picture as the reference (coding_loop.c:1159-1164), including
// its U/V planes.
void buildInterPredictionArgs(const InterCodingLoopCarrier& c, InterPredictionArgs& ia) {
    const ClBlk* blk_ptr = c.blk;
    ia.blk = blk_ptr;
    ia.bsize = c.bsize;
    ia.shape = c.shape;
    ia.blk_org_x = c.blk_org_x;
    ia.blk_org_y = c.blk_org_y;
    ia.dst_origin_x = c.dst_origin_x;
    ia.dst_origin_y = c.dst_origin_y;
    ia.dst_origin_set = c.dst_origin_set;
    ia.component_mask = c.has_uv ? kPictureBufferDescFullMask : kPictureBufferDescLumaMask;
    ia.encoder_bit_depth = c.encoder_bit_depth;
    ia.is_16bit = c.is_16bit;
    if (blk_ptr->block_mi.use_intrabc) {
        ia.ref_pic_l0 = c.recon_y;  // the intrabc arm: the recon picture
        ia.ref_l0_stride = c.recon_y_stride;
        ia.ref_pic_l1 = nullptr;
        ia.ref_l1_stride = 0;
        ia.ref_pic_u = c.recon_u;
        ia.ref_u_stride = c.recon_u_stride;
        ia.ref_pic_v = c.recon_v;
        ia.ref_v_stride = c.recon_v_stride;
    } else {
        ia.ref_pic_l0 = c.ref_pic_l0;
        ia.ref_l0_stride = c.ref_l0_stride;
        ia.ref_pic_l1 = c.ref_pic_l1;
        ia.ref_l1_stride = c.ref_l1_stride;
        ia.ref_pic_u = c.ref_pic_u;
        ia.ref_u_stride = c.ref_u_stride;
        ia.ref_pic_v = c.ref_pic_v;
        ia.ref_v_stride = c.ref_v_stride;
        ia.ref_pic_u1 = c.ref_pic_u1;
        ia.ref_u1_stride = c.ref_u1_stride;
        ia.ref_pic_v1 = c.ref_pic_v1;
        ia.ref_v1_stride = c.ref_v1_stride;
    }
    ia.frame_width = static_cast<std::uint16_t>(c.pcs->aligned_width);
    ia.frame_height = static_cast<std::uint16_t>(c.pcs->aligned_height);
    ia.super_block_size = c.sb_size;
    ia.mb_to_left_edge = -(std::int32_t)c.blk_org_x * 8;
    ia.mb_to_right_edge =
        ((std::int32_t)c.pcs->aligned_width - (std::int32_t)c.blk_org_x - (std::int32_t)c.bwidth) * 8;
    ia.mb_to_top_edge = -(std::int32_t)c.blk_org_y * 8;
    ia.mb_to_bottom_edge =
        ((std::int32_t)c.pcs->aligned_height - (std::int32_t)c.blk_org_y - (std::int32_t)c.bheight) * 8;
    ia.subsampling_x = 1;
    ia.subsampling_y = 1;
}

void performInterCodingLoop(InterCodingLoopCarrier& c) {
    ClBlk* blk_ptr = c.blk;
    const int is_inter = isInterBlock(&blk_ptr->block_mi);
    assert(is_inter);

    // Inter Prediction
    InterPredictionArgs ia{};
    buildInterPredictionArgs(c, ia);
    c.interPredictionFn(*c.ed, ia, c.ep_luma_recon_na, c.ep_cb_recon_na, c.ep_cr_recon_na, c.recon_y,
                        c.recon_y_stride, c.recon_u, c.recon_u_stride, c.recon_v, c.recon_v_stride);

    // Transform Loop
    blk_ptr->y_has_coeff = 0;
    blk_ptr->u_has_coeff = 0;
    blk_ptr->v_has_coeff = 0;

    // Initialize the Transform Loop
    std::uint16_t eobs[kMaxTxbCount][3];
    const std::uint8_t tx_depth = blk_ptr->block_mi.tx_depth;
    const std::uint16_t tot_tu = entropy::txBlocksPerDepth[c.bsize][tx_depth];
    const entropy::TxSize tx_size = entropy::txDepthToTxSize[tx_depth][c.bsize];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const entropy::TxSize tx_size_uv = av1GetMaxUvTxsize(c.bsize, 1, 1);
    const int tx_width_uv = entropy::txSizeWide[tx_size_uv];
    const int tx_height_uv = entropy::txSizeHigh[tx_size_uv];

    for (c.txb_itr = 0; c.txb_itr < tot_tu; c.txb_itr++) {
        const std::uint8_t uv_pass = tx_depth && c.txb_itr ? 0 : 1;  //NM: 128x128 exeption
        const std::uint16_t txb_origin_x =
            static_cast<std::uint16_t>(c.blk_org_x + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].x);
        const std::uint16_t txb_origin_y =
            static_cast<std::uint16_t>(c.blk_org_y + txOrg[c.bsize][is_inter][tx_depth][c.txb_itr].y);
        c.luma_txb_skip_context = 0;
        c.luma_dc_sign_context = 0;
        {
            const NeighborArrayUnit* na = c.ep_luma_dc_sign_na;
            int luma_skip = 0;
            int luma_dc = 0;
            entropy::getTxbCtx(na->top_array + (txb_origin_x >> na->granularity_log2),
                               na->left_array + (txb_origin_y >> na->granularity_log2),
                               txbUnitW(tx_size, 0, *c.pcs, txb_origin_x), txbUnitH(tx_size, 0, *c.pcs, txb_origin_y),
                               0, c.bsize, tx_size, &luma_skip, &luma_dc);
            c.luma_txb_skip_context = static_cast<std::int16_t>(luma_skip);
            c.luma_dc_sign_context = static_cast<std::int16_t>(luma_dc);
        }

        if (c.has_uv && uv_pass) {
            int cb_skip = 0;
            int cb_dc = 0;
            int cr_skip = 0;
            int cr_dc = 0;
            const std::uint32_t uv_origin_x = roundUv(txb_origin_x) >> 1;
            const std::uint32_t uv_origin_y = roundUv(txb_origin_y) >> 1;
            {
                const NeighborArrayUnit* na = c.ep_cb_dc_sign_na;
                entropy::getTxbCtx(na->top_array + (uv_origin_x >> na->granularity_log2),
                                   na->left_array + (uv_origin_y >> na->granularity_log2),
                                   txbUnitW(tx_size_uv, 1, *c.pcs, uv_origin_x),
                                   txbUnitH(tx_size_uv, 1, *c.pcs, uv_origin_y), 1, getPlaneBlockSize(c.bsize, 1, 1),
                                   tx_size_uv, &cb_skip, &cb_dc);
            }
            {
                const NeighborArrayUnit* na = c.ep_cr_dc_sign_na;
                entropy::getTxbCtx(na->top_array + (uv_origin_x >> na->granularity_log2),
                                   na->left_array + (uv_origin_y >> na->granularity_log2),
                                   txbUnitW(tx_size_uv, 1, *c.pcs, uv_origin_x),
                                   txbUnitH(tx_size_uv, 1, *c.pcs, uv_origin_y), 1, getPlaneBlockSize(c.bsize, 1, 1),
                                   tx_size_uv, &cr_skip, &cr_dc);
            }
            c.cb_txb_skip_context = static_cast<std::int16_t>(cb_skip);
            c.cb_dc_sign_context = static_cast<std::int16_t>(cb_dc);
            c.cr_txb_skip_context = static_cast<std::int16_t>(cr_skip);
            c.cr_dc_sign_context = static_cast<std::int16_t>(cr_dc);
        }
        if (blk_ptr->block_mi.skip_mode == true) {
            blk_ptr->y_has_coeff = 0;
            blk_ptr->u_has_coeff = 0;
            blk_ptr->v_has_coeff = 0;

            blk_ptr->quant_dc.y[c.txb_itr] = 0;
            blk_ptr->quant_dc.u[c.txb_itr] = 0;
            blk_ptr->quant_dc.v[c.txb_itr] = 0;
        } else {
            //inter mode  2
            EncodeLoopCarrier el{};
            el.pcs = c.pcs;
            el.ed = c.ed;
            el.blk = blk_ptr;
            el.bsize = c.bsize;
            el.bwidth = c.bwidth;
            el.bheight = c.bheight;
            el.bwidth_uv = c.bwidth_uv;
            el.bheight_uv = c.bheight_uv;
            el.txb_itr = c.txb_itr;
            el.coded_area_sb = c.coded_area_sb;
            el.coded_area_sb_uv = c.coded_area_sb_uv;
            el.is_16bit = c.is_16bit;
            el.bit_depth = c.bit_depth;
            el.md_skip_blk = 0;
            el.component_mask = (c.has_uv && uv_pass) ? kPictureBufferDescFullMask : kPictureBufferDescLumaMask;
            el.three_quad_energy = 0;
            el.sb_origin_x = c.sb_origin_x;
            el.sb_origin_y = c.sb_origin_y;
            el.md_blk_org_x = c.blk_org_x;
            el.md_blk_org_y = c.blk_org_y;
            el.input_y = c.input_y;
            el.input_y_stride = c.input_y_stride;
            el.input_u = c.input_u;
            el.input_u_stride = c.input_u_stride;
            el.input_v = c.input_v;
            el.input_v_stride = c.input_v_stride;
            el.pred_y = c.recon_y;
            el.pred_y_stride = c.recon_y_stride;
            el.pred_u = c.recon_u;
            el.pred_u_stride = c.recon_u_stride;
            el.pred_v = c.recon_v;
            el.pred_v_stride = c.recon_v_stride;
            el.coeff_sb_y = c.coeff_sb_y;
            el.coeff_sb_u = c.coeff_sb_u;
            el.coeff_sb_v = c.coeff_sb_v;
            el.residual_y = c.residual_y;
            el.residual_y_stride = c.residual_y_stride;
            el.residual_u = c.residual_u;
            el.residual_u_stride = c.residual_u_stride;
            el.residual_v = c.residual_v;
            el.residual_v_stride = c.residual_v_stride;
            el.transform_y = c.transform_y;
            el.transform_u = c.transform_u;
            el.transform_v = c.transform_v;
            el.inverse_quant_y = c.inverse_quant_y;
            el.inverse_quant_u = c.inverse_quant_u;
            el.inverse_quant_v = c.inverse_quant_v;
            el.qindex = blk_ptr->qindex;
            el.seg_qp = 0;
            el.full_lambda_md[0] = c.full_lambda_md[0];
            el.full_lambda_md[1] = c.full_lambda_md[1];
            el.luma_txb_skip_context = c.luma_txb_skip_context;
            el.luma_dc_sign_context = c.luma_dc_sign_context;
            el.cb_txb_skip_context = c.cb_txb_skip_context;
            el.cb_dc_sign_context = c.cb_dc_sign_context;
            el.cr_txb_skip_context = c.cr_txb_skip_context;
            el.cr_dc_sign_context = c.cr_dc_sign_context;
            el.estimateTransformFn = c.estimateTransformFn;
            el.quantizeInvQuantizeFn = c.quantizeInvQuantizeFn;
            std::uint16_t* eob = eobs[c.txb_itr];
            encodeLoop(el, txb_origin_x, txb_origin_y, eob);
        }

        //inter mode
        {
            EncodeReconCarrier er{};
            er.blk = blk_ptr;
            er.bsize = c.bsize;
            er.txb_itr = c.txb_itr;
            er.coded_area_sb = c.coded_area_sb;
            er.coded_area_sb_uv = c.coded_area_sb_uv;
            er.hbd = 0;
            er.lossless = 0;
            er.pred_y = c.recon_y;
            er.pred_y_stride = c.recon_y_stride;
            er.pred_u = c.recon_u;
            er.pred_u_stride = c.recon_u_stride;
            er.pred_v = c.recon_v;
            er.pred_v_stride = c.recon_v_stride;
            er.res_y = c.inverse_quant_y;
            er.res_u = c.inverse_quant_u;
            er.res_v = c.inverse_quant_v;
            er.component_mask = (c.has_uv && uv_pass) ? kPictureBufferDescFullMask : kPictureBufferDescLumaMask;
            er.eob = eobs[c.txb_itr];
            encodeGenerateRecon(er, txb_origin_x, txb_origin_y);
        }

        c.coded_area_sb += tx_width * tx_height;

        if (c.has_uv && uv_pass) {
            c.coded_area_sb_uv += tx_width_uv * tx_height_uv;
        }

        // Update the luma Dc Sign Level Coeff Neighbor Array
        std::uint8_t dc_sign_level_coeff = blk_ptr->quant_dc.y[c.txb_itr];

        neighborArrayUnitModeWritePu(c.ep_luma_dc_sign_na, &dc_sign_level_coeff, txb_origin_x, txb_origin_y, tx_width,
                                     tx_height, kNaTopAndLeftOnlyMask);

        // Update the cb Dc Sign Level Coeff Neighbor Array
        if (c.has_uv && uv_pass) {
            dc_sign_level_coeff = blk_ptr->quant_dc.u[c.txb_itr];

            neighborArrayUnitModeWritePu(c.ep_cb_dc_sign_na, &dc_sign_level_coeff, roundUv(txb_origin_x) >> 1,
                                         roundUv(txb_origin_y) >> 1, tx_width_uv, tx_height_uv,
                                         kNaTopAndLeftOnlyMask);
            // Update the cr DC Sign Level Coeff Neighbor Array
            dc_sign_level_coeff = blk_ptr->quant_dc.v[c.txb_itr];

            neighborArrayUnitModeWritePu(c.ep_cr_dc_sign_na, &dc_sign_level_coeff, roundUv(txb_origin_x) >> 1,
                                         roundUv(txb_origin_y) >> 1, tx_width_uv, tx_height_uv,
                                         kNaTopAndLeftOnlyMask);
        }

    }  // Transform Loop

    assert(!c.has_uv || (blk_ptr->u_has_coeff != 0 || blk_ptr->v_has_coeff != 0) ||
           (blk_ptr->u_has_coeff == 0 && blk_ptr->v_has_coeff == 0));
    blk_ptr->block_has_coeff = (blk_ptr->y_has_coeff || blk_ptr->u_has_coeff || blk_ptr->v_has_coeff) ? 1 : 0;

    // Update Recon Samples Neighbor Arrays -INTER-
    encodePassUpdateReconSampleNeighbourArrays(
        c.ep_luma_recon_na, c.ep_cb_recon_na, c.ep_cr_recon_na, c.recon_y, c.recon_y_stride, c.recon_u,
        c.recon_u_stride, c.recon_v, c.recon_v_stride, c.blk_org_x, c.blk_org_y, c.bwidth, c.bheight, c.bwidth_uv,
        c.bheight_uv, c.has_uv ? kPictureBufferDescFullMask : kPictureBufferDescLumaMask, c.is_16bit != 0);
}

// ---------------------------------------------------------------------------
// encode_b (coding_loop.c:1785-:1830)
// ---------------------------------------------------------------------------

bool encodeB(EncodeBCarrier& c, int mi_row, int mi_col, EcBlk** output) {
    ClEdCtx& ctx = *c.ed;
    ClBlk& blk_ptr = *c.blk;
    // the geometry resolution: ctx->blk_geom = md_ctx->blk_geom =
    // get_blk_geom_mds(pcs->scs->blk_geom_mds, blk_ptr->mds_idx) - the
    // landed l14 table read
    const l14_utility::BlockGeom& geom = c.geom_table[blk_ptr.mds_idx];
    ctx.bsize = static_cast<entropy::BlockSize>(geom.bsize);
    ctx.bwidth = geom.bwidth;
    ctx.bheight = geom.bheight;
    ctx.bwidth_uv = geom.bwidth_uv;
    ctx.bheight_uv = geom.bheight_uv;
    ctx.sq_size = geom.sq_size;
    ctx.md_bsize = static_cast<entropy::BlockSize>(geom.bsize);
    ctx.blk_ptr = &blk_ptr;
    ctx.blk_org_x = static_cast<std::uint32_t>(mi_col) << kMiSizeLog2;
    ctx.blk_org_y = static_cast<std::uint32_t>(mi_row) << kMiSizeLog2;
    ctx.md_blk_org_x = ctx.blk_org_x;
    ctx.md_blk_org_y = ctx.blk_org_y;
    ctx.has_uv = motion::amvp::isChromaReference(mi_row, mi_col, static_cast<int>(geom.bsize), 1, 1) ? 1 : 0;

    // bypass_encdec is structurally 1 (8-bit, enc_mode>=M7 > M2) -> the ED encode path below is
    // dead and gets DCE'd via the RTC_BUILD compile constant.
    if (c.rtc_build || ctx.bypass_encdec) {
        return updateB(*c.pcs, ctx, blk_ptr, *c.sb, output);
    }

    /* ED should use the skip decision from MD. If MD signals 0 coeffs, the TX will
    be bypassed unless MD did not perform chroma (blk_skip_decision) or the block is an
    INTRA block (since the prediction at MD may not be conformant). */
    ctx.md_skip_blk = ctx.blk_skip_decision
        ? ((isIntraMode(blk_ptr.block_mi.mode) || blk_ptr.block_has_coeff) ? 0 : 1)
        : 0;
    blk_ptr.block_has_coeff = 0;

    if (isInterBlock(&blk_ptr.block_mi)) {
        // the inter walk carrier gets the resolved geometry + origins
        c.inter->bsize = ctx.bsize;
        c.inter->blk_org_x = ctx.blk_org_x;
        c.inter->blk_org_y = ctx.blk_org_y;
        c.inter->bwidth = ctx.bwidth;
        c.inter->bheight = ctx.bheight;
        c.inter->bwidth_uv = ctx.bwidth_uv;
        c.inter->bheight_uv = ctx.bheight_uv;
        c.inter->has_uv = ctx.has_uv;
        c.inter->bit_depth = ctx.bit_depth;
        c.inter->is_16bit = ctx.is_16bit;
        c.inter->encoder_bit_depth = c.encoder_bit_depth;
        performInterCodingLoop(*c.inter);
    } else if (isIntraMode(blk_ptr.block_mi.mode)) {
        c.intra->bsize = ctx.bsize;
        c.intra->blk_org_x = ctx.blk_org_x;
        c.intra->blk_org_y = ctx.blk_org_y;
        c.intra->bit_depth = ctx.bit_depth;
        c.intra->is_16bit = ctx.is_16bit;
        c.intra->has_uv = ctx.has_uv;
        if (c.encoder_bit_depth > 8 && c.hbd_md == 0 && blk_ptr.palette_size[0] > 0) {
            //MD was done on 8bit, scale  palette colors to 10bit
            for (std::uint8_t col = 0; col < blk_ptr.palette_size[0]; col++) {
                blk_ptr.palette_info->pmi.palette_colors[col] =
                    static_cast<std::uint16_t>(blk_ptr.palette_info->pmi.palette_colors[col] * 4);
            }
        }
        performIntraCodingLoop(*c.intra);
    } else {
        assert(0 && "EB_ENC_CL_ERROR2");  // the CHECK_REPORT_ERROR_NC wall
    }

    if (c.allow_intrabc && ctx.is_16bit && (ctx.bit_depth == 0 /* EB_EIGHT_BIT */)) {
        pd::Recon16To8Carrier rc{};
        rc.y16 = c.recon16_y;
        rc.y16_stride = c.recon16_y_stride;
        rc.u16 = c.recon16_u;
        rc.u16_stride = c.recon16_u_stride;
        rc.v16 = c.recon16_v;
        rc.v16_stride = c.recon16_v_stride;
        rc.y8 = c.recon8_y;
        rc.y8_stride = c.recon8_y_stride;
        rc.u8 = c.recon8_u;
        rc.u8_stride = c.recon8_u_stride;
        rc.v8 = c.recon8_v;
        rc.v8_stride = c.recon8_v_stride;
        rc.blk_org_x = ctx.blk_org_x;
        rc.blk_org_y = ctx.blk_org_y;
        rc.bwidth = ctx.bwidth;
        rc.bheight = ctx.bheight;
        rc.bwidth_uv = ctx.bwidth_uv;
        rc.bheight_uv = ctx.bheight_uv;
        pd::convertRecon16bitTo8bit(rc);
    }

    // Update block info and neighbour arrays needed for future blocks/pictures
    return updateB(*c.pcs, ctx, blk_ptr, *c.sb, output);
}

}  // namespace cl
}  // namespace pipeline




