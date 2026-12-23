#include "emission_atomic.h"

// A5 emission-driver atomic spans: the two big atomic emission-driver spans
// from entropy_coding.c. See emission_atomic.h for the design + deviations.

namespace entropy {

namespace {

// is_intra_mode / is_inter_mode / is_inter_compound_mode / is_inter_singleref_mode
// (definitions.h:1595-1612, verbatim semantics). l7 cannot link l16/l6, so the
// small mode predicates are carried as local copies (the l7 duplication
// precedent - miSizeWide etc.).
inline bool isIntraModeLocal(PredictionMode mode) {
    return mode < INTRA_MODE_END;
}
inline bool isInterCompoundModeLocal(PredictionMode mode) {
    return mode >= NEAREST_NEARESTMV && mode <= NEW_NEWMV;
}
inline bool isInterSingleRefModeLocal(PredictionMode mode) {
    return mode >= SINGLE_INTER_MODE_START && mode < SINGLE_INTER_MODE_END;
}
// has_second_ref (coding_loop_driver.h:145 / l16_rdo::hasSecondRef): the second
// ref slot is a real frame.
inline bool hasSecondRefLocal(const InterMbMi* mi) {
    return mi->ref_frame[1] > INTRA_FRAME;
}

// mi_size_wide/high + is_chroma_reference: module-local duplicates (the l7
// duplication precedent - leaf_symbols / emission_drivers / atomic_spans).
const std::uint8_t miSizeWide[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const std::uint8_t miSizeHigh[22] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};

bool isChromaReferenceLocal(std::int32_t mi_row, std::int32_t mi_col, BlockSize bsize,
                           std::int32_t ss_x, std::int32_t ss_y) {
    const int bw = miSizeWide[bsize];
    const int bh = miSizeHigh[bsize];
    return ((mi_row & 0x01) || !(bh & 0x01) || !ss_y) &&
           ((mi_col & 0x01) || !(bw & 0x01) || !ss_x);
}

// Construct the TxfmCtx the tx-size writer consumes from the walls' txfm
// context pointers + the edge fields (the atomic setMiRowCol mirrors the
// reference's MacroBlockD edge derivation).
TxfmCtx makeTxfmCtx(const WriteModesBWalls& walls) {
    TxfmCtx ctx{walls.above_txfm_context, walls.left_txfm_context,
                walls.mb_to_right_edge, walls.mb_to_bottom_edge};
    return ctx;
}

}  // namespace

// svt_aom_write_modes_sb (entropy_coding.c:5423-5551, 119-125 nb).
void writeModesSb(const WriteModesSbWalls& walls, const SbSubTree& tree,
                  int mi_row, int mi_col) {
    // Guard (entropy_coding.c:5426-5428): return early when the block is fully
    // outside the frame.
    if (mi_row >= walls.mi_rows || mi_col >= walls.mi_cols) { return; }

    const BlockSize bsize = tree.bsize;
    const int hbs = AtomicMiSizeWide[bsize] >> 1;
    const int quarter_step = AtomicMiSizeWide[bsize] >> 2;
    const PartitionType partition = tree.partition;

    if (bsize >= BLOCK_8X8) {
        // Restoration block (entropy_coding.c:5440-5463): per-plane, the
        // corners computation is the l6-owned wall; the iteration + fan-out
        // lands through the landed writeLoopRestorationSbUnits.
        for (int plane = 0; plane < 3; ++plane) { const RestorationPlan* plan = walls.restoration[plane]; if (plan == nullptr) { continue; } writeLoopRestorationSbUnits(plan->frame_rtype, walls.frame_context,
                                        walls.restoration_refs[plane], plan->unit_info,
                                        plan->rstride, plan->tile_tl_idx,
                                        plan->rcol0, plan->rcol1, plan->rrow0, plan->rrow1,
                                        walls.ec_writer, plane);
        }

        // encode_partition_av1 (entropy_coding.c:932-981): bsize >= BLOCK_8X8;
        // the has_rows/has_cols derivation is the px rule.
        const int blk_org_x = mi_col << 2;  // MI_SIZE_LOG2 = 2
        const int blk_org_y = mi_row << 2;
        const int has_rows = (blk_org_y + hbs) < walls.aligned_height;
        const int has_cols = (blk_org_x + hbs) < walls.aligned_width;
        const std::uint8_t above_byte = walls.partition_context_above[mi_col];
        const std::uint8_t left_byte  = walls.partition_context_left[mi_row];
        writePartition(walls.ec_writer, walls.frame_context, bsize, has_rows, has_cols,
                       above_byte, left_byte, partition);
    }

    // The partition dispatch (entropy_coding.c:5475-5550).
    switch (partition) {
    case PARTITION_NONE:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        break;
    case PARTITION_HORZ:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        if (mi_row + hbs < walls.mi_rows) {
            walls.write_modes_b(walls.block_user, 1, bsize, mi_row + hbs, mi_col);
        }
        break;
    case PARTITION_VERT:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        if (mi_col + hbs < walls.mi_cols) {
            walls.write_modes_b(walls.block_user, 1, bsize, mi_row, mi_col + hbs);
        }
        break;
    case PARTITION_SPLIT:
        for (int i = 0; i < SUB_PARTITIONS_SPLIT; ++i) {
            const int x_idx = (i & 1) * hbs;
            const int y_idx = (i >> 1) * hbs;
            if (mi_row + y_idx >= walls.mi_rows || mi_col + x_idx >= walls.mi_cols) {
                continue;
            }
            writeModesSb(walls, *tree.sub_tree[i], mi_row + y_idx, mi_col + x_idx);
        }
        break;
    case PARTITION_HORZ_A:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        walls.write_modes_b(walls.block_user, 1, bsize, mi_row, mi_col + hbs);
        walls.write_modes_b(walls.block_user, 2, bsize, mi_row + hbs, mi_col);
        break;
    case PARTITION_HORZ_B:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        walls.write_modes_b(walls.block_user, 1, bsize, mi_row + hbs, mi_col);
        walls.write_modes_b(walls.block_user, 2, bsize, mi_row + hbs, mi_col + hbs);
        break;
    case PARTITION_VERT_A:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        walls.write_modes_b(walls.block_user, 1, bsize, mi_row + hbs, mi_col);
        walls.write_modes_b(walls.block_user, 2, bsize, mi_row, mi_col + hbs);
        break;
    case PARTITION_VERT_B:
        walls.write_modes_b(walls.block_user, 0, bsize, mi_row, mi_col);
        walls.write_modes_b(walls.block_user, 1, bsize, mi_row, mi_col + hbs);
        walls.write_modes_b(walls.block_user, 2, bsize, mi_row + hbs, mi_col + hbs);
        break;
    case PARTITION_HORZ_4:
        for (int i = 0; i < SUB_PARTITIONS_PART4; ++i) {
            const int this_mi_row = mi_row + i * quarter_step;
            if (i > 0 && this_mi_row >= walls.mi_rows) {
                break;
            }
            walls.write_modes_b(walls.block_user, i, bsize, this_mi_row, mi_col);
        }
        break;
    case PARTITION_VERT_4:
        for (int i = 0; i < SUB_PARTITIONS_PART4; ++i) {
            const int this_mi_col = mi_col + i * quarter_step;
            if (i > 0 && this_mi_col >= walls.mi_cols) {
                break;
            }
            walls.write_modes_b(walls.block_user, i, bsize, mi_row, this_mi_col);
        }
        break;
    default:
        break;
    }
}

// write_modes_b (entropy_coding.c:4932-5418, 449 nb) - the atomic block emission
// driver. Composes the landed l7 writers; the non-ported facts are threaded via
// the walls. The composed l6 walk stays the live path.
void writeModesB(void* user, int leaf_index, BlockSize bsize, int mi_row, int mi_col) {
    WriteModesBWalls* walls = static_cast<WriteModesBWalls*>(user);
    const int blk_org_x = mi_col << 2;   // MI_SIZE_LOG2 = 2
    const int blk_org_y = mi_row << 2;
    const BlockSize luma_bsize = (bsize == BLOCK_INVALID) ? walls->bsize : bsize;
    const int skip_coeff = walls->skip_coeff;
    const int skip_mode = walls->skip_mode;
    const int has_uv = isChromaReferenceLocal(blk_org_y >> 2, blk_org_x >> 2, luma_bsize, 1, 1)
                      ? 1 : 0;
    (void)leaf_index;

    // set_mi_row_col (entropy_coding.c:4677-4721): the setup span (the
    // frame-edge/availability/sec_rect derivation) - the landed atomic span.
    MiRowColState miRowColState{};
    setMiRowCol(miRowColState, nullptr, mi_row, AtomicMiSizeHigh[luma_bsize], mi_col,
                AtomicMiSizeWide[luma_bsize], walls->mi_stride, walls->mi_rows,
                walls->mi_cols, walls->mi_row_start, walls->mi_col_start);
    // thread the edge fields into the walls for the tx-size writer's TxfmCtx
    walls->mb_to_right_edge = miRowColState.mb_to_right_edge;
    walls->mb_to_bottom_edge = miRowColState.mb_to_bottom_edge;

    const bool is_i_slice = (walls->is_inter == 0);

    if (is_i_slice) {
        // The keyframe arm (entropy_coding.c:4977-5113).
        // const int32_t skip = write_skip(...) -- the commented-out lines
        // :4978/:5123 are superseded by the aom semantic calls.
        const int segment_id = walls->segment_id;
        if (walls->segmentation_enabled && walls->seg_id_pre_skip) {
            writeSegmentId(walls->w, walls->fc, luma_bsize, walls->partition_context_above,
                           walls->mi_cols, walls->mi_rows, mi_row, mi_col,
                           walls->above_available, walls->left_available,
                           segment_id, walls->last_active_seg_id, skip_coeff);
        }
        // encode_skip_coeff_av1 (entropy_coding.c:995-1000)
        writeSkip(walls->w, walls->fc, 0 /*ctx*/, skip_coeff);
        if (walls->segmentation_enabled && !walls->seg_id_pre_skip) {
            writeSegmentId(walls->w, walls->fc, luma_bsize, walls->partition_context_above,
                           walls->mi_cols, walls->mi_rows, mi_row, mi_col,
                           walls->above_available, walls->left_available,
                           segment_id, walls->last_active_seg_id, skip_coeff);
        }
        // write_cdef (entropy_coding.c:4992) - the non-ported wall.
        if (walls->write_cdef != nullptr) {
            walls->write_cdef(walls->cdef_user, walls->w, mi_col, mi_row, skip_coeff);
        }
        // delta_q block (entropy_coding.c:4994-5013).
        if (walls->delta_q_present) {
            const int current_q_index = walls->qindex;
            const int super_block_upper_left =
                (((blk_org_y >> 2) & (walls->sb_mi_size - 1)) == 0) &&
                (((blk_org_x >> 2) & (walls->sb_mi_size - 1)) == 0);
            if ((luma_bsize != walls->sb_size || skip_coeff == 0) && super_block_upper_left) {
                const int reduced_delta_qindex =
                    (current_q_index - walls->prev_qindex) / walls->delta_q_res;
                writeDeltaQIndex(walls->w, walls->fc, reduced_delta_qindex);
            }
        }
        // intra modes (entropy_coding.c:5015-5112).
        const PredictionMode intra_luma_mode = (PredictionMode)walls->mode;
        const UvPredictionMode intra_chroma_mode = (UvPredictionMode)walls->uv_mode;
        if (walls->use_intrabc == 0) {
            // encode_intra_luma_mode_kf_av1 (entropy_coding.c:1026-1040)
            writeKfLumaMode(walls->w, walls->fc, luma_bsize, intra_luma_mode,
                            walls->above_ctx, walls->left_ctx, walls->angle_delta_kf);
            if (has_uv) {
                // encode_intra_chroma_mode_av1 (entropy_coding.c:1080-1092)
                writeUvMode(walls->w, walls->fc, 0 /*cfl_allowed*/, intra_luma_mode, intra_chroma_mode);
                writeUvAngleDelta(walls->w, walls->fc, luma_bsize, intra_chroma_mode,
                                  walls->angle_delta_chroma);
            }
            if (walls->allow_screen_content_tools && walls->palette_size_y > 0) {
                // write_palette_mode_info (entropy_coding.c:4351-4377)
                writePaletteModeInfo(walls->w, walls->fc, luma_bsize, 8 /*bit_depth*/,
                                     intra_luma_mode, intra_chroma_mode, has_uv,
                                     walls->palette_size_y, walls->palette_colors_y,
                                     walls->cache_y, walls->n_cache_y,
                                     walls->above_available, walls->above_palette_size,
                                     walls->left_available, walls->left_palette_size);
            }
            if (walls->filter_intra_level && walls->filter_intra_mode != FILTER_INTRA_MODES) {
                // filter-intra pair (entropy_coding.c:5050-5058)
                writeFilterIntra(walls->w, walls->fc, luma_bsize,
                                 (FilterIntraMode)walls->filter_intra_mode);
            }
            // color map tokens (entropy_coding.c:5061-5086)
            if (walls->color_map != nullptr) {
                walls->color_map(walls->color_map_user, walls->w, 0 /*plane*/, walls->palette_size_y);
            }
        }
        // tx-size (entropy_coding.c:5087-5096)
        if (walls->tx_mode_select && luma_bsize > BLOCK_4X4) {
            codeTxSize(walls->w, walls->inter_fc, makeTxfmCtx(*walls),
                       luma_bsize, walls->tx_depth, skip_coeff,
                       AtomicMiSizeWide[luma_bsize], AtomicMiSizeHigh[luma_bsize],
                       0 /*is_inter*/, walls->tx_mode_select, 0 /*tx_size_ctx*/);
        }
        // coefficient chain (entropy_coding.c:5098-5112)
        if (!skip_coeff) {
            encodeCoeff1d(walls->w, walls->fc, luma_bsize, walls->tx_depth, false /*is_inter*/,
                          blk_org_x, blk_org_y, (std::uint32_t)intra_luma_mode,
                          walls->coeff_y, walls->coeff_u, walls->coeff_v,
                          walls->scan_y, walls->scan_uv, walls->eob_y,
                          walls->eob_u, walls->eob_v,
                          walls->luma_tx_type, walls->uv_tx_type, walls->tx_org,
                          walls->txb_count, walls->luma_na, walls->cb_na, walls->cr_na,
                          walls->reduced_tx_set, walls->base_q_idx,
                          walls->coded_area_sb, walls->coded_area_sb_uv);
        }
    } else {
        // Inter arm (entropy_coding.c:5114-5178 + the compound block).
        if (walls->write_inter_segment_id != nullptr) {
            walls->write_inter_segment_id(walls->inter_segment_user, walls->w,
                                          luma_bsize, 0 /*skip_coeff*/, 1 /*inter_segment*/);
        }
        // encode_skip_mode_av1 (entropy_coding.c:5116-5118)
        if (walls->tx_mode_select && skip_mode && walls->mbmi_storage.skip_mode) {
            writeSkipMode(walls->w, walls->inter_fc, &walls->xd_storage, skip_mode);
        }
        if (!skip_mode) {
            // encode_skip_coeff_av1 (entropy_coding.c:5122-5125)
            writeSkip(walls->w, walls->fc, 0, skip_coeff);
        }
        if (walls->write_inter_segment_id != nullptr) {
            walls->write_inter_segment_id(walls->inter_segment_user, walls->w,
                                          luma_bsize, skip_coeff, 0 /*inter_segment*/);
        }
        // write_cdef (entropy_coding.c:5128-5134) with skip_mode ? 1 : skip_coeff
        if (walls->write_cdef != nullptr) {
            walls->write_cdef(walls->cdef_user, walls->w, mi_col, mi_row,
                              skip_mode ? 1 : skip_coeff);
        }
        // delta_q block (entropy_coding.c:5135-5146)
        if (walls->delta_q_present) {
            const int current_q_index = walls->qindex;
            const int super_block_upper_left =
                (((blk_org_y >> 2) & (walls->sb_mi_size - 1)) == 0) &&
                (((blk_org_x >> 2) & (walls->sb_mi_size - 1)) == 0);
            if ((luma_bsize != walls->sb_size || skip_coeff == 0) && super_block_upper_left) {
                const int reduced_delta_qindex =
                    (current_q_index - walls->prev_qindex) / walls->delta_q_res;
                writeDeltaQIndex(walls->w, walls->fc, reduced_delta_qindex);
            }
        }
        // tx_mode (entropy_coding.c:5147-5152): skip_mode -> code_tx_size
        if (walls->tx_mode_select && skip_mode) {
            codeTxSize(walls->w, walls->inter_fc, makeTxfmCtx(*walls),
                       luma_bsize, walls->tx_depth, skip_mode,
                       AtomicMiSizeWide[luma_bsize], AtomicMiSizeHigh[luma_bsize],
                       1 /*is_inter*/, walls->tx_mode_select, 0 /*tx_size_ctx*/);
        }
        if (!skip_mode) {
            // write_is_inter (entropy_coding.c:5154)
            writeIsInter(walls->w, walls->inter_fc, &walls->xd_storage, 1);
            // intra/inter split (entropy_coding.c:5155-5178)
            if (isIntraModeLocal(walls->mode)) {
                // inter+intra: nonkey luma + chroma + palette + filter intra
                writeIntraLumaModeNonkey(walls->w, walls->fc, luma_bsize,
                                         (PredictionMode)walls->mode,
                                         walls->angle_delta_kf,
                                         (PredictionMode)walls->mode);
                if (has_uv) {
                    writeUvMode(walls->w, walls->fc, 0, walls->mode, walls->uv_mode);
                    writeUvAngleDelta(walls->w, walls->fc, luma_bsize, walls->uv_mode,
                                      walls->angle_delta_chroma);
                }
                if (walls->allow_screen_content_tools && walls->palette_size_y > 0) {
                    writePaletteModeInfo(walls->w, walls->fc, luma_bsize, 8,
                                         walls->mode, walls->uv_mode, has_uv,
                                         walls->palette_size_y,
                                         walls->palette_colors_y, walls->cache_y,
                                         walls->n_cache_y,
                                         walls->above_available, walls->above_palette_size,
                                         walls->left_available, walls->left_palette_size);
                }
                if (walls->filter_intra_level && walls->filter_intra_mode != FILTER_INTRA_MODES) {
                    writeFilterIntra(walls->w, walls->fc, luma_bsize,
                                     (FilterIntraMode)walls->filter_intra_mode);
                }
            } else {
                // inter: ref counts + ref frames + compound + motion mode
                collectNeighborsRefCounts(&walls->xd_storage);
                writeRefFrames(walls->w, walls->inter_fc, &walls->xd_storage, &walls->mbmi_storage,
                               luma_bsize, walls->reference_mode /* reference_mode wall */);
                // write_inter_compound_mode or write_inter_mode (:5205-5209)
                if (isInterCompoundModeLocal(walls->mode)) {
                    writeInterCompoundMode(walls->w, walls->inter_fc, walls->mode, 0 /*mode_ctx*/);
                } else if (isInterSingleRefModeLocal(walls->mode)) {
                    writeInterMode(walls->w, walls->inter_fc, walls->mode, 0 /*mode_ctx*/);
                }
                // drl idx + mv (:5211-5233): the AMVP-stack contexts are wall
                // (empty contexts) - the l7 writers are called with {-1,-1}.
                std::int8_t drlCtx[2] = {-1, -1};
                std::int8_t drlCtxNear[2] = {-1, -1};
                writeDrlIdx(walls->w, walls->inter_fc, walls->mode, drlCtx, drlCtxNear, 0);
                // inter-intra block (:5241-5269)
                writeInterIntraBlock(walls->w, walls->inter_fc, &walls->mbmi_storage, luma_bsize,
                                     walls->mbmi_storage.is_interintra_used);
                // motion mode (:5270-5272)
                writeMotionMode(walls->w, walls->inter_fc, luma_bsize, walls->mode,
                                walls->mbmi_storage.num_proj_ref, 0 /* overlappable */,
                                walls->mbmi_storage.ref_frame[0], walls->mbmi_storage.ref_frame[1],
                                walls->mbmi_storage.motion_mode,
                                0 /* is_motion_mode_switchable */, 0 /* force_integer_mv */,
                                0 /* allow_warped_motion */, 0 /* gm_type_rf0 */);
                // compound block (:5275-5338) when has_second_ref
                if (hasSecondRefLocal(&walls->mbmi_storage)) {
                    writeCompoundMode(walls->w, walls->inter_fc, &walls->xd_storage,
                                      &walls->mbmi_storage, luma_bsize,
                                      walls->mbmi_storage.is_interintra_used /* enable_masked_compound wall */,
                                      0 /* enable_jnt_comp */,
                                      0 /* cur_frame_index */, 0 /* bck_frame_index */,
                                      0 /* fwd_frame_index */, 0 /* enable_order_hint */,
                                      0 /* order_hint_bits */);
                }
                // write_mb_interp_filter (:5339)
                writeMbInterpFilter(walls->w, walls->inter_fc, luma_bsize,
                                    walls->mbmi_storage.ref_frame[0], walls->mbmi_storage.ref_frame[1],
                                    walls->mbmi_storage.motion_mode /* interpolation_filter wall */,
                                    0 /* enable_dual_filter wall */,
                                    &walls->mbmi_storage, &walls->xd_storage, nullptr /* gmWmtype */);
            }
            // color map tokens (:5352-5365)
            if (walls->color_map != nullptr) {
                walls->color_map(walls->color_map_user, walls->w, 0 /*plane*/, walls->palette_size_y);
            }
            // code_tx_size (:5368-5379): the inter arm's tx_size
            if (walls->tx_mode_select) {
                codeTxSize(walls->w, walls->inter_fc, makeTxfmCtx(*walls),
                           luma_bsize, walls->tx_depth, skip_coeff,
                           AtomicMiSizeWide[luma_bsize], AtomicMiSizeHigh[luma_bsize],
                           1 /*is_inter*/, walls->tx_mode_select, 0 /*tx_size_ctx*/);
            }
            // coefficient chain (:5381-5397)
            if (!skip_coeff) {
                const int intra_luma_mode =
                    isIntraModeLocal(walls->mode) ? (int)walls->mode : (int)DC_PRED;
                encodeCoeff1d(walls->w, walls->fc, luma_bsize, walls->tx_depth, true /*is_inter*/,
                              blk_org_x, blk_org_y, (std::uint32_t)intra_luma_mode,
                              walls->coeff_y, walls->coeff_u, walls->coeff_v,
                              walls->scan_y, walls->scan_uv, walls->eob_y,
                              walls->eob_u, walls->eob_v,
                              walls->luma_tx_type, walls->uv_tx_type, walls->tx_org,
                              walls->txb_count, walls->luma_na, walls->cb_na, walls->cr_na,
                              walls->reduced_tx_set, walls->base_q_idx,
                              walls->coded_area_sb, walls->coded_area_sb_uv);
            }
        }
    }

    // ec_update_neighbors (entropy_coding.c:5407-5410)
    if (walls->luma_na != nullptr) {
        ecUpdateNeighbors<64>(walls->partition_context_above, walls->partition_context_left,
                              mi_col, mi_row, luma_bsize,
                              walls->luma_na, walls->cb_na, walls->cr_na, skip_coeff,
                              (std::uint32_t)blk_org_x, (std::uint32_t)blk_org_y,
                              walls->coded_area_sb, walls->coded_area_sb_uv);
    }
}

}  // namespace entropy
