// l16_rdo P2-7b - the inter fast-cost family (rd_cost.c :643-:1202 +
// product_coding_loop.c :7947-:7978 + the pcs-wall predicates). Bodies are
// verbatim transcriptions of the pinned SVT-AV1 reference over the
// InterCostCtx / InterCostPcs / InterCostCand carriers (see inter_cost.h).
#include "inter_cost.h"

#include <cstdlib>
#include <cstring>

namespace l16_rdo {

using mode_config::IFS_MDS0;

namespace {

// svt_av1_mv_bit_cost over the Mv-union carrier forms (rd_cost.c:70-81 calls
// the landed rate_est mvBitCost arithmetic over the packed form).
inline std::int32_t mvBitCostMv(const Mv& mv, const Mv& ref, const std::int32_t* jointCost,
                                const std::int32_t* const* compCost, std::int32_t weight) {
    return mvBitCost((std::int32_t)mv.as_int, (std::int32_t)ref.as_int, jointCost, compCost, weight);
}

// av1_ref_frame_type over the MvReferenceFrame carrier pair: the landed l16
// twin takes the int32 form (md_slices2.h:556).
inline std::int8_t refFrameTypeOf(const MvReferenceFrame rf[2]) {
    const std::int32_t rfInt[2] = {(std::int32_t)rf[0], (std::int32_t)rf[1]};
    return av1RefFrameType(rfInt);
}

// INTER_COMPOUND_OFFSET (cabac_context_model.h:232) for the compound block.
inline std::int32_t compoundOffset(PredictionMode mode) {
    return (std::int32_t)mode - (std::int32_t)NEAREST_NEARESTMV;
}

}  // namespace

// ---------------------------------------------------------------------------
// The pcs-wall predicates.
// ---------------------------------------------------------------------------

// svt_aom_is_nontrans_global_motion (entropy_coding.c:1575-1596).
bool isNontransGlobalMotion(const InterBlockMi* blockMi, BlockSize bsize, const std::int32_t* gmWmtype) {
    // First check if all modes are GLOBALMV
    if (blockMi->mode != GLOBALMV && blockMi->mode != GLOBAL_GLOBALMV) {
        return false;
    }
    // MIN(mi_size_wide, mi_size_high) < 2 <=> MIN(block_size_wide, block_size_high) < 8.
    if (blockSizeWide[bsize] < 8 || blockSizeHigh[bsize] < 8) {
        return false;
    }
    const bool isCompound = isInterCompoundMode(blockMi->mode) != 0;
    // Now check if all global motion is non translational
    for (int ref = 0; ref < 1 + (isCompound ? 1 : 0); ++ref) {
        if ((TransformationType)gmWmtype[blockMi->refFrame[ref]] == TRANSLATION_TT) {
            return false;
        }
    }
    return true;
}

// av1_is_interp_needed_md (rd_cost.h:71-83).
bool isInterpNeededMd(const InterBlockMi* blockMi, BlockSize bsize, const std::int32_t* gmWmtype) {
    /*Disable check on skip_mode_allowed (i.e. skip_mode).  If IFS is selected, skip_mode will be
     *disabled.*/
    if (blockMi->motion_mode == WARPED_CAUSAL) {
        return false;
    }
    if (isNontransGlobalMotion(blockMi, bsize, gmWmtype)) {
        return false;
    }
    return true;
}

// svt_aom_motion_mode_allowed (entropy_coding.c:1159-1195). CONFIG_ENABLE_OBMC
// and CONFIG_ENABLE_WARP are both 1 in the pinned build, so the :1162-1164
// early-out is dead and not carried.
MotionMode motionModeAllowed(const InterCostPcs* pcs, std::uint16_t numProjRef, std::uint32_t overlappableNeighbors,
                             BlockSize bsize, std::int32_t rf0, std::int32_t rf1, PredictionMode mode) {
    const InterCostFrmHdr* frmHdr = pcs->frm_hdr;
    if (!frmHdr->is_motion_mode_switchable) {
        return SIMPLE_TRANSLATION;
    }

    if (frmHdr->force_integer_mv == 0) {
        const TransformationType gmType = (TransformationType)pcs->gm_wmtype[rf0];
        if (isGlobalMvBlock(mode, bsize, gmType) != 0) {
            return SIMPLE_TRANSLATION;
        }
    }
    if (isMotionVariationAllowedBsize(bsize) && isInterSinglerefMode(mode) != 0 && rf1 != INTRA_FRAME_MV &&
        !(rf1 > INTRA_FRAME_MV)) {  // is_motion_variation_allowed_compound
        if (overlappableNeighbors == 0) {
            return SIMPLE_TRANSLATION;
        }
        if (frmHdr->allow_warped_motion && numProjRef >= 1) {
            if (frmHdr->force_integer_mv) {
                return OBMC_CAUSAL;
            }
            return WARPED_CAUSAL;
        }
        return OBMC_CAUSAL;
    } else {
        return SIMPLE_TRANSLATION;
    }
}

// ---------------------------------------------------------------------------
// svt_aom_get_switchable_rate (rd_cost.c:849-866).
// ---------------------------------------------------------------------------
std::int32_t getSwitchableRate(const InterBlockMi* blockMi, const InterCostPcs* pcs, const InterCostCtx* ctx,
                               bool enableDualFilter) {
    if (pcs->frm_hdr->interpolation_filter != kSwitchableFilterL16) {
        return 0;
    }

    std::int32_t inter_filter_cost = 0;
    const int max_dir = enableDualFilter ? 2 : 1;
    for (int dir = 0; dir < max_dir; ++dir) {
        const std::int32_t predCtx = getPredContextSwitchableInterp(blockMi->refFrame[0], blockMi->refFrame[1],
                                                                    ctx->xd, dir);
        const std::int32_t filter = av1ExtractInterpFilter(blockMi->interpFilters, dir);
        inter_filter_cost += ctx->md_rate_est_ctx->switchableInterpFacBits[predCtx][filter];
    }
    return inter_filter_cost;
}

// ---------------------------------------------------------------------------
// get_compound_mode_rate (rd_cost.c:783-847).
// ---------------------------------------------------------------------------
std::uint32_t getCompoundModeRate(const InterCostPcs* pcs, InterCostCtx* ctx, const InterCostCand* cand,
                                  BlockSize bsize) {
    InterBlockMi* const mbmi = ctx->mbmi;
    std::uint32_t compRate = 0;
    const MvReferenceFrame rf[2] = {cand->block_mi.refFrame[0], cand->block_mi.refFrame[1]};
    mbmi->refFrame[0] = rf[0];
    mbmi->refFrame[1] = rf[1];

    if (hasSecondRef(mbmi)) {
        const bool maskedCompoundUsed = isAnyMaskedCompoundUsed(bsize) && pcs->seq_header->enableMaskedCompound;

        if (maskedCompoundUsed) {
            const std::int32_t ctxCompGroupIdx = getCompGroupIdxContextEnc(ctx->xd);
            compRate = (std::uint32_t)ctx->md_rate_est_ctx->compGroupIdxFacBits[ctxCompGroupIdx][cand->block_mi.compGroupIdx];
        }
        // else: the reference asserts comp_group_idx == 0; NDEBUG-dropped.

        if (cand->block_mi.compGroupIdx == 0) {
            if (pcs->seq_header->orderHintInfo.enableJntComp) {
                const std::int32_t compIndexCtx = getCompIndexContextEnc(
                    ctx->xd, (int)pcs->cur_order_hint, (int)pcs->ref_order_hint[rf[0] - 1],
                    (int)pcs->ref_order_hint[rf[1] - 1], &pcs->seq_header->orderHintInfo);
                compRate += (std::uint32_t)ctx->md_rate_est_ctx->compIdxFacBits[compIndexCtx][cand->block_mi.compoundIdx];
            }
            // else: the reference asserts compound_idx == 1; NDEBUG-dropped.
        } else {
            // compound_diffwtd, wedge
            if (isInterinterCompoundUsed(COMPOUND_WEDGE_L16, bsize)) {
                compRate += (std::uint32_t)ctx->md_rate_est_ctx->compoundTypeFacBits[bsize]
                                                  [cand->block_mi.interinter_comp.type - COMPOUND_WEDGE_L16];
            }

            if (cand->block_mi.interinter_comp.type == COMPOUND_WEDGE_L16) {
                compRate += (std::uint32_t)ctx->md_rate_est_ctx->wedgeIdxFacBits[bsize]
                                                  [cand->block_mi.interinter_comp.wedge_index];
                compRate += (std::uint32_t)av1_cost_literal(1);
            } else {
                // assert(interinter_comp.type == COMPOUND_DIFFWTD) - NDEBUG-dropped.
                compRate += (std::uint32_t)av1_cost_literal(1);
            }
        }
    }
    return compRate;
}

// ---------------------------------------------------------------------------
// estimate_ref_frame_type_bits (rd_cost.c:643-779).
// ---------------------------------------------------------------------------
std::uint64_t estimateRefFrameTypeBits(InterCostCtx* ctx, std::uint8_t refFrameType, bool isCompound) {
    std::uint64_t ref_rate_bits = 0;
    const MdRateEstimationContext* r = ctx->md_rate_est_ctx;
    InterBlockMi* const mbmi = ctx->mbmi;
    MvReferenceFrame ref_type[2];
    av1SetRefFrame(ref_type, (std::int8_t)refFrameType);
    mbmi->refFrame[0] = ref_type[0];
    mbmi->refFrame[1] = ref_type[1];
    if (isCompound) {
        const CompReferenceTypeL16 comp_ref_type = hasUniCompRefs(mbmi) ? UNIDIR_COMP_REFERENCE_L16
                                                                        : BIDIR_COMP_REFERENCE_L16;

        ref_rate_bits += (std::uint64_t)r->compRefTypeFacBits[getCompReferenceTypeContext(ctx->xd)][comp_ref_type];

        if (comp_ref_type == UNIDIR_COMP_REFERENCE_L16) {
            const int bit = mbmi->refFrame[0] == kBwdrefFrame;

            ref_rate_bits += (std::uint64_t)r->uniCompRefFacBits[getPredContextUniCompRefP(ctx->xd)][0][bit];

            if (!bit) {
                const int bit1 = mbmi->refFrame[1] == kLast3Frame || mbmi->refFrame[1] == kGoldenFrame;
                ref_rate_bits += (std::uint64_t)r->uniCompRefFacBits[getPredContextUniCompRefP1(ctx->xd)][1][bit1];
                if (bit1) {
                    const int bit2 = mbmi->refFrame[1] == kGoldenFrame;
                    ref_rate_bits += (std::uint64_t)r->uniCompRefFacBits[getPredContextUniCompRefP2(ctx->xd)][2][bit2];
                }
            }
            return ref_rate_bits;
        }

        // assert(comp_ref_type == BIDIR_COMP_REFERENCE) - NDEBUG-dropped.
        const int bit = (mbmi->refFrame[0] == kGoldenFrame || mbmi->refFrame[0] == kLast3Frame);
        const int pred_ctx = getPredContextCompRefP(ctx->xd);
        ref_rate_bits += (std::uint64_t)r->compRefFacBits[pred_ctx][0][bit];

        if (!bit) {
            const int bit1 = mbmi->refFrame[0] == kLast2Frame;
            ref_rate_bits += (std::uint64_t)r->compRefFacBits[getPredContextCompRefP1(ctx->xd)][1][bit1];
        } else {
            const int bit2 = mbmi->refFrame[0] == kGoldenFrame;
            ref_rate_bits += (std::uint64_t)r->compRefFacBits[getPredContextCompRefP2(ctx->xd)][2][bit2];
        }

        const int bit_bwd = mbmi->refFrame[1] == kAltrefFrame;
        const int pred_ctx_2 = getPredContextCompBwdrefP(ctx->xd);
        ref_rate_bits += (std::uint64_t)r->compBwdRefFacBits[pred_ctx_2][0][bit_bwd];

        if (!bit_bwd) {
            ref_rate_bits +=
                (std::uint64_t)r->compBwdRefFacBits[getPredContextCompBwdrefP1(ctx->xd)][1][ref_type[1] == kAltref2Frame];
        }
    } else {
        const int bit0 = (mbmi->refFrame[0] <= kAltrefFrame && mbmi->refFrame[0] >= kBwdrefFrame);
        ref_rate_bits += (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP1(ctx->xd)][0][bit0];

        if (bit0) {
            const int bit1 = mbmi->refFrame[0] == kAltrefFrame;
            ref_rate_bits += (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP2(ctx->xd)][1][bit1];
            if (!bit1) {
                ref_rate_bits +=
                    (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP6(ctx->xd)][5][refFrameType == kAltref2Frame];
            }
        } else {
            const int bit2 = (mbmi->refFrame[0] == kLast3Frame || mbmi->refFrame[0] == kGoldenFrame);
            ref_rate_bits += (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP3(ctx->xd)][2][bit2];
            if (!bit2) {
                const int bit3 = mbmi->refFrame[0] != kLastFrame;
                ref_rate_bits += (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP4(ctx->xd)][3][bit3];
            } else {
                const int bit4 = mbmi->refFrame[0] != kLast3Frame;
                ref_rate_bits += (std::uint64_t)r->singleRefFacBits[getPredContextSingleRefP5(ctx->xd)][4][bit4];
            }
        }
    }
    return ref_rate_bits;
}

// ---------------------------------------------------------------------------
// estimate_ref_frames_num_bits (product_coding_loop.c:7947-7978).
// ---------------------------------------------------------------------------
void estimateRefFramesNumBits(InterCostCtx* ctx, const InterCostPcs* pcs) {
    std::uint64_t comp_inter_fac_bits_uni = 0;
    std::uint64_t comp_inter_fac_bits_bi = 0;
    const InterCostFrmHdr* frmHdr = pcs->frm_hdr;
    // does the feature use compound prediction or not
    // (if not specified at the frame/segment level)
    if (frmHdr->reference_mode == REFERENCE_MODE_SELECT) {
        if ((ctx->blkWidth < ctx->blkHeight ? ctx->blkWidth : ctx->blkHeight) >= 8) {
            const std::int32_t reference_mode_context = getReferenceModeContext(ctx->xd);
            comp_inter_fac_bits_uni = (std::uint64_t)ctx->md_rate_est_ctx->compInterFacBits[reference_mode_context][0];
            comp_inter_fac_bits_bi = (std::uint64_t)ctx->md_rate_est_ctx->compInterFacBits[reference_mode_context][1];
        }
    }
    for (std::uint32_t ref_it = 0; ref_it < ctx->tot_ref_frame_types; ++ref_it) {
        const MvReferenceFrame ref_pair = ctx->ref_frame_type_arr[ref_it];
        MvReferenceFrame rf[2];
        av1SetRefFrame(rf, (std::int8_t)ref_pair);

        // single ref/list
        if (rf[1] == NONE_FRAME_MV) {
            const MvReferenceFrame ref_frame_type = rf[0];
            ctx->estimate_ref_frames_num_bits[ref_frame_type] =
                estimateRefFrameTypeBits(ctx, (std::uint8_t)ref_frame_type, false) + comp_inter_fac_bits_uni;
        } else {
            ctx->estimate_ref_frames_num_bits[ref_pair] =
                estimateRefFrameTypeBits(ctx, (std::uint8_t)ref_pair, true) + comp_inter_fac_bits_bi;
        }
    }
}

// ---------------------------------------------------------------------------
// av1_inter_fast_cost_light (rd_cost.c:870-1003).
// ---------------------------------------------------------------------------
std::uint64_t av1InterFastCostLight(InterCostCtx* ctx, const InterCostPcs* pcs, InterCostCandBuf* candBf,
                                    std::uint64_t lambda, std::uint64_t lumaDistortion) {
    const InterCostCand* cand = candBf->cand;
    const MdRateEstimationContext* r = ctx->md_rate_est_ctx;
    std::uint32_t luma_rate = 0;
    std::uint64_t mv_rate = 0;
    const PredictionMode inter_mode = cand->block_mi.mode;
    const bool have_nearmv = haveNearmvInInterMode(inter_mode);
    std::uint64_t inter_mode_bits_num = 0;
    const std::uint8_t skip_mode_ctx = ctx->skip_mode_ctx;
    const MvReferenceFrame rf[2] = {cand->block_mi.refFrame[0], cand->block_mi.refFrame[1]};
    const std::int8_t ref_frame_type = refFrameTypeOf(rf);
    const bool is_compound = isInterCompoundMode(cand->block_mi.mode) != 0;
    const std::uint32_t mode_context = (std::uint32_t)modeContextAnalyzer(ctx->inter_mode_ctx[ref_frame_type], rf);
    std::uint64_t reference_picture_bits_num = 0;
    if (ctx->approx_inter_rate < 2) {
        reference_picture_bits_num = ctx->estimate_ref_frames_num_bits[ref_frame_type];
    }
    if (is_compound) {
        inter_mode_bits_num += (std::uint64_t)r->interCompoundModeFacBits[mode_context][compoundOffset(inter_mode)];
    } else {
        const std::int16_t newmv_ctx = (std::int16_t)(mode_context & kNewmvCtxMask);
        inter_mode_bits_num += (std::uint64_t)r->newMvModeFacBits[newmv_ctx][inter_mode != NEWMV];
        if (inter_mode != NEWMV) {
            const std::int16_t zero_mv_ctx = (std::int16_t)((mode_context >> kGlobalMvOffset) & kGlobalMvCtxMask);
            inter_mode_bits_num += (std::uint64_t)r->zeroMvModeFacBits[zero_mv_ctx][inter_mode != GLOBALMV];
            if (inter_mode != GLOBALMV) {
                const std::int16_t ref_mv_ctx = (std::int16_t)((mode_context >> kRefmvOffset) & kRefmvCtxMask);
                inter_mode_bits_num += (std::uint64_t)r->refMvModeFacBits[ref_mv_ctx][inter_mode != NEARESTMV];
            }
        }
    }
    if (inter_mode == NEWMV || inter_mode == NEW_NEWMV || have_nearmv) {
        // drLIdex cost estimation
        const std::int32_t new_mv = inter_mode == NEWMV || inter_mode == NEW_NEWMV;
        const CandidateMv* const ref_mv_stack = &ctx->ref_mv_stack[ref_frame_type][0];
        if (new_mv) {
            for (std::int32_t idx = 0; idx < 2; ++idx) {
                if (ctx->xd->refMvCount[ref_frame_type] > idx + 1) {
                    const std::uint8_t drl_1_ctx = av1DrlCtx(ref_mv_stack, idx);
                    inter_mode_bits_num += (std::uint64_t)r->drlModeFacBits[drl_1_ctx][cand->drl_index != idx];
                    if (cand->drl_index == idx) {
                        break;
                    }
                }
            }
        }
        if (have_nearmv) {
            for (std::int32_t idx = 1; idx < 3; ++idx) {
                if (ctx->xd->refMvCount[ref_frame_type] > idx + 1) {
                    const std::uint8_t drl_ctx = av1DrlCtx(ref_mv_stack, idx);
                    inter_mode_bits_num += (std::uint64_t)r->drlModeFacBits[drl_ctx][cand->drl_index != (idx - 1)];
                    if (cand->drl_index == (idx - 1)) {
                        break;
                    }
                }
            }
        }
    }
    if (haveNewmvInInterMode(inter_mode)) {
        const std::uint16_t factor = pcs->frm_hdr->allow_screen_content_tools ? 20 : 50;
        if (is_compound) {
            mv_rate = 0;
            if (inter_mode == NEW_NEWMV) {
                for (int ref_list_idx = 0; ref_list_idx < 2; ++ref_list_idx) {
                    const Mv mv = cand->block_mi.mv[ref_list_idx];
                    const Mv ref_mv = cand->pred_mv[ref_list_idx];
                    const std::uint16_t absmvdiffx = (std::uint16_t)std::abs(mv.x - ref_mv.x);
                    const std::uint16_t absmvdiffy = (std::uint16_t)std::abs(mv.y - ref_mv.y);
                    mv_rate += 1296 + (factor * (absmvdiffx + absmvdiffy));
                }
            } else if (inter_mode == NEAREST_NEWMV || inter_mode == NEAR_NEWMV) {
                // New MV is second ref
                const Mv mv = cand->block_mi.mv[1];
                const Mv ref_mv = cand->pred_mv[1];
                const std::uint16_t absmvdiffx = (std::uint16_t)std::abs(mv.x - ref_mv.x);
                const std::uint16_t absmvdiffy = (std::uint16_t)std::abs(mv.y - ref_mv.y);
                mv_rate += 1296 + (factor * (absmvdiffx + absmvdiffy));
            } else {
                // assert(inter_mode == NEW_NEARESTMV || inter_mode == NEW_NEARMV);
                // New MV is first ref
                const Mv mv = cand->block_mi.mv[0];
                const Mv ref_mv = cand->pred_mv[0];
                const std::uint16_t absmvdiffx = (std::uint16_t)std::abs(mv.x - ref_mv.x);
                const std::uint16_t absmvdiffy = (std::uint16_t)std::abs(mv.y - ref_mv.y);
                mv_rate += 1296 + (factor * (absmvdiffx + absmvdiffy));
            }
        } else {
            // unipred MV stored in idx0
            const Mv mv = cand->block_mi.mv[0];
            const Mv ref_mv = cand->pred_mv[0];
            const std::uint16_t absmvdiffx = (std::uint16_t)std::abs(mv.x - ref_mv.x);
            const std::uint16_t absmvdiffy = (std::uint16_t)std::abs(mv.y - ref_mv.y);
            mv_rate += 1296 + (factor * (absmvdiffx + absmvdiffy));
        }
    }
    // Get the interpolation filter rate if IFS is performed at MDS0.
    std::uint32_t ifs_rate = 0;
    if (ctx->ifs_level == IFS_MDS0 && isInterpNeededMd(&cand->block_mi, ctx->bsize, pcs->gm_wmtype) &&
        pcs->frm_hdr->interpolation_filter == kSwitchableFilterL16) {
        ifs_rate = (std::uint32_t)getSwitchableRate(&cand->block_mi, pcs, ctx, pcs->seq_header->enableDualFilter != 0);
    }
    const std::uint32_t is_inter_rate = (std::uint32_t)r->intraInterFacBits[ctx->is_inter_ctx][1];

    std::uint32_t skip_mode_rate = pcs->frm_hdr->skip_mode_flag && isCompRefAllowed(ctx->bsize)
        ? (std::uint32_t)r->skipModeFacBits[skip_mode_ctx][0]
        : 0;
    luma_rate = (std::uint32_t)(reference_picture_bits_num + skip_mode_rate + inter_mode_bits_num + mv_rate +
                                is_inter_rate + ifs_rate);
    // Keep the Fast Luma and Chroma rate for future use
    candBf->fast_luma_rate = luma_rate;
    candBf->fast_chroma_rate = 0;
    // Assign fast cost
    if (cand->skip_mode_allowed) {
        skip_mode_rate = (std::uint32_t)r->skipModeFacBits[skip_mode_ctx][1];
        if (skip_mode_rate < luma_rate) {
            return (std::uint64_t)RDCOST(lambda, skip_mode_rate, lumaDistortion);
        }
    }
    return (std::uint64_t)RDCOST(lambda, luma_rate, lumaDistortion);
}

// ---------------------------------------------------------------------------
// svt_aom_inter_fast_cost (rd_cost.c:1005-1202).
// ---------------------------------------------------------------------------
std::uint64_t svtAomInterFastCost(InterCostCtx* ctx, const InterCostPcs* pcs, InterCostCandBuf* candBf,
                                  std::uint64_t lambda, std::uint64_t lumaDistortion) {
    const MdRateEstimationContext* r = ctx->md_rate_est_ctx;
    const BlockSize bsize = ctx->bsize;
    const InterCostCand* cand = candBf->cand;
    const MvReferenceFrame rf[2] = {cand->block_mi.refFrame[0], cand->block_mi.refFrame[1]};
    const std::int8_t ref_frame_type = refFrameTypeOf(rf);
    const CandidateMv* const ref_mv_stack = &ctx->ref_mv_stack[ref_frame_type][0];

    if (ctx->approx_inter_rate) {
        return av1InterFastCostLight(ctx, pcs, candBf, lambda, lumaDistortion);
    }
    const InterCostFrmHdr* frmHdr = pcs->frm_hdr;

    std::uint32_t luma_rate = 0;
    std::uint64_t mv_rate = 0;
    const PredictionMode inter_mode = cand->block_mi.mode;

    std::uint64_t inter_mode_bits_num = 0;

    const std::uint8_t skip_mode_ctx = ctx->skip_mode_ctx;
    const bool is_compound = isInterCompoundMode(cand->block_mi.mode) != 0;
    const std::uint32_t mode_context = (std::uint32_t)modeContextAnalyzer(ctx->inter_mode_ctx[ref_frame_type], rf);
    std::uint64_t reference_picture_bits_num = 0;

    // Reference Type and Mode Bit estimation
    reference_picture_bits_num = ctx->estimate_ref_frames_num_bits[ref_frame_type];
    if (is_compound) {
        inter_mode_bits_num += (std::uint64_t)r->interCompoundModeFacBits[mode_context][compoundOffset(inter_mode)];
    } else {
        const std::int16_t newmv_ctx = (std::int16_t)(mode_context & kNewmvCtxMask);
        inter_mode_bits_num += (std::uint64_t)r->newMvModeFacBits[newmv_ctx][inter_mode != NEWMV];
        if (inter_mode != NEWMV) {
            const std::int16_t zero_mv_ctx = (std::int16_t)((mode_context >> kGlobalMvOffset) & kGlobalMvCtxMask);
            inter_mode_bits_num += (std::uint64_t)r->zeroMvModeFacBits[zero_mv_ctx][inter_mode != GLOBALMV];
            if (inter_mode != GLOBALMV) {
                const std::int16_t ref_mv_ctx = (std::int16_t)((mode_context >> kRefmvOffset) & kRefmvCtxMask);
                inter_mode_bits_num += (std::uint64_t)r->refMvModeFacBits[ref_mv_ctx][inter_mode != NEARESTMV];
            }
        }
    }
    if (inter_mode == NEWMV || inter_mode == NEW_NEWMV || haveNearmvInInterMode(inter_mode)) {
        // drLIdex cost estimation
        const std::int32_t new_mv = inter_mode == NEWMV || inter_mode == NEW_NEWMV;
        if (new_mv) {
            for (std::int32_t idx = 0; idx < 2; ++idx) {
                if (ctx->xd->refMvCount[ref_frame_type] > idx + 1) {
                    const std::uint8_t drl_1_ctx = av1DrlCtx(ref_mv_stack, idx);
                    inter_mode_bits_num += (std::uint64_t)r->drlModeFacBits[drl_1_ctx][cand->drl_index != idx];
                    if (cand->drl_index == idx) {
                        break;
                    }
                }
            }
        }

        if (haveNearmvInInterMode(inter_mode)) {
            for (std::int32_t idx = 1; idx < 3; ++idx) {
                if (ctx->xd->refMvCount[ref_frame_type] > idx + 1) {
                    const std::uint8_t drl_ctx = av1DrlCtx(ref_mv_stack, idx);
                    inter_mode_bits_num +=
                        (std::uint64_t)r->drlModeFacBits[drl_ctx][cand->drl_index != (idx - 1)];

                    if (cand->drl_index == (idx - 1)) {
                        break;
                    }
                }
            }
        }
    }

    if (haveNewmvInInterMode(inter_mode)) {
        if (is_compound) {
            mv_rate = 0;

            if (inter_mode == NEW_NEWMV) {
                for (int ref_list_idx = 0; ref_list_idx < 2; ++ref_list_idx) {
                    const Mv mv = cand->block_mi.mv[ref_list_idx];
                    const Mv ref_mv = cand->pred_mv[ref_list_idx];
                    mv_rate += (std::uint64_t)mvBitCostMv(mv, ref_mv, ctx->nmvVecCost, ctx->nmvCostStack,
                                                          MV_COST_WEIGHT);
                }
            } else if (inter_mode == NEAREST_NEWMV || inter_mode == NEAR_NEWMV) {
                const Mv mv = cand->block_mi.mv[1];
                const Mv ref_mv = cand->pred_mv[1];
                mv_rate += (std::uint64_t)mvBitCostMv(mv, ref_mv, ctx->nmvVecCost, ctx->nmvCostStack, MV_COST_WEIGHT);
            } else {
                // assert(inter_mode == NEW_NEARESTMV || inter_mode == NEW_NEARMV);
                const Mv mv = cand->block_mi.mv[0];
                const Mv ref_mv = cand->pred_mv[0];
                mv_rate += (std::uint64_t)mvBitCostMv(mv, ref_mv, ctx->nmvVecCost, ctx->nmvCostStack, MV_COST_WEIGHT);
            }
        } else {
            // unipred MVs stored in idx0
            const Mv mv = cand->block_mi.mv[0];
            const Mv ref_mv = cand->pred_mv[0];
            mv_rate = (std::uint64_t)mvBitCostMv(mv, ref_mv, ctx->nmvVecCost, ctx->nmvCostStack, MV_COST_WEIGHT);
        }
    }
    // inter intra mode rate
    const std::int32_t rfInt[2] = {(std::int32_t)rf[0], (std::int32_t)rf[1]};
    if (pcs->seq_header->enableInterintraCompound &&
        /* Check if inter-intra is allowed for current block size / mode (even if the feature is off
         * for the current block, we still need to signal inter-intra off).
         */
        isInterintraAllowed(1, 1, bsize, cand->block_mi.mode, rfInt)) {
        const int interintra = cand->block_mi.isInterintraUsed;
        const int bsize_group = ebSizeGroupLookup[bsize];

        inter_mode_bits_num += (std::uint64_t)r->interIntraFacBits[bsize_group][cand->block_mi.isInterintraUsed];

        if (interintra) {
            inter_mode_bits_num += (std::uint64_t)r->interIntraModeFacBits[bsize_group][cand->block_mi.interintraMode];

            if (isInterintraWedgeUsed(bsize)) {
                inter_mode_bits_num +=
                    (std::uint64_t)r->wedgeInterIntraFacBits[bsize][cand->block_mi.useWedgeInterintra];

                if (cand->block_mi.useWedgeInterintra) {
                    inter_mode_bits_num +=
                        (std::uint64_t)r->wedgeIdxFacBits[bsize][cand->block_mi.interintraWedgeIndex];
                }
            }
        }
    }
    if (isInterSinglerefMode(inter_mode) != 0 && frmHdr->is_motion_mode_switchable &&
        rf[1] != INTRA_FRAME_MV) {
        const MotionMode motion_mode_rd = cand->block_mi.motion_mode;
        const MotionMode last_motion_mode_allowed = motionModeAllowed(
            pcs, cand->block_mi.numProjRef, ctx->overlappable_neighbors, bsize, rf[0], rf[1], inter_mode);
        switch (last_motion_mode_allowed) {
        case SIMPLE_TRANSLATION:
            break;
        case OBMC_CAUSAL:
            inter_mode_bits_num += (std::uint64_t)r->motionModeFacBits1[bsize][motion_mode_rd == OBMC_CAUSAL];
            break;
        default:
            inter_mode_bits_num += (std::uint64_t)r->motionModeFacBits[bsize][motion_mode_rd];
        }
    }
    // this func return 0 if masked=0 and distance=0
    inter_mode_bits_num += getCompoundModeRate(pcs, ctx, cand, bsize);
    // Get the interpolation filter rate if IFS is performed at MDS0.
    std::uint32_t ifs_rate = 0;
    if (ctx->ifs_level == IFS_MDS0 && isInterpNeededMd(&cand->block_mi, ctx->bsize, pcs->gm_wmtype) &&
        frmHdr->interpolation_filter == kSwitchableFilterL16) {
        ifs_rate = (std::uint32_t)getSwitchableRate(&cand->block_mi, pcs, ctx, pcs->seq_header->enableDualFilter != 0);
    }
    const std::uint32_t is_inter_rate = (std::uint32_t)r->intraInterFacBits[ctx->is_inter_ctx][1];
    std::uint32_t skip_mode_rate = frmHdr->skip_mode_flag && isCompRefAllowed(bsize)
        ? (std::uint32_t)r->skipModeFacBits[skip_mode_ctx][0]
        : 0;
    luma_rate = (std::uint32_t)(reference_picture_bits_num + skip_mode_rate + inter_mode_bits_num + mv_rate +
                                is_inter_rate + ifs_rate);
    // Keep the Fast Luma and Chroma rate for future use
    candBf->fast_luma_rate = luma_rate;
    candBf->fast_chroma_rate = 0;
    // Assign fast cost
    if (cand->skip_mode_allowed) {
        skip_mode_rate = (std::uint32_t)r->skipModeFacBits[skip_mode_ctx][1];
        if (skip_mode_rate < luma_rate) {
            return (std::uint64_t)RDCOST(lambda, skip_mode_rate, lumaDistortion);
        }
    }
    return (std::uint64_t)RDCOST(lambda, luma_rate, lumaDistortion);
}

}  // namespace l16_rdo
