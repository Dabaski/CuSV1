// P3-5: svt_aom_product_full_mode_decision (mode_decision.c:3882-4132).
// The candidate selector + block-signal commit is verbatim through the landed
// twins: l16_rdo::isInterSinglerefMode / isInterCompoundMode /
// haveNearmvInInterMode / av1DrlCtx, pipeline::cl::isInterBlock /
// hasSecondRef, l16_rdo::WARPED_CAUSAL / GLOBALMV / GLOBAL_GLOBALMV /
// INTRA_MODES, RDCOST (rate_est.h:964), mdc::uniPsyBias (md_process.c:29).
#include <cassert>
#include <cstring>

#include <amvp.h>
#include <entropy.h>
#include <transform.h>

#include "full_mode_decision.h"

#include <md_slices.h>
#include <md_slices2.h>
#include <rate_est.h>

// definitions.h:484 (the reference's IMPLIES; debug-assert-only in the port).
#define IMPLIES(a, b) (!(a) || (b))

namespace pipeline {
namespace {

// mode_decision.c:3384-3393 svt_av1_allow_palette (the CONFIG_ENABLE_PALETTE 1
// arm; the oracle rows run md_palette_level = 0 so the palette copy stays
// gated).
bool svtAv1AllowPalette(std::int32_t allowPalette, entropy::BlockSize bsize) {
    return allowPalette && entropy::blockSizeWide[bsize] <= 64 && entropy::blockSizeHigh[bsize] <= 64 &&
           bsize >= entropy::BLOCK_8X8;
}

// The reference copies cand->block_mi wholesale (BlockModeInfo); the port
// candidate carries the split MdCand fields, projected onto the cl::BlockModeInfo
// carrier here (coding_loop_driver.h:101-135; the P2 emitter field set).
void fillBlockModeInfo(cl::BlockModeInfo& dst, const mdc::MdCand& cand) {
    dst = cl::BlockModeInfo{};
    dst.mode = cand.mode;
    dst.uv_mode = static_cast<entropy::UvPredictionMode>(cand.uv_mode);
    for (int i = 0; i < 2; ++i) {
        dst.mv[i][0] = static_cast<std::int16_t>(cand.mv_as_int[i] >> 16);
        dst.mv[i][1] = static_cast<std::int16_t>(cand.mv_as_int[i] & 0xFFFFu);
        dst.ref_frame[i] = cand.ref_frame[i];
    }
    dst.interp_filters = cand.interp_filters;
    dst.motion_mode = cand.motion_mode;
    dst.interintra_mode = cand.interintra_mode;
    dst.interintra_wedge_index = static_cast<std::int8_t>(cand.interintra_wedge_index);
    dst.angle_delta[0] = cand.angle_delta_y;
    dst.angle_delta[1] = cand.angle_delta_uv;
    dst.filter_intra_mode = cand.filter_intra_mode;
    dst.tx_depth = cand.tx_depth;
    dst.is_interintra_used = cand.is_interintra_used;
    dst.use_wedge_interintra = cand.use_wedge_interintra;
    dst.comp_group_idx = cand.comp_group_idx;
    dst.compound_idx = cand.compound_idx;
    dst.use_intrabc = cand.use_intrabc;
    dst.skip_mode = cand.skip_mode;
    dst.interinter_type = cand.interinter_type;
    dst.wedge_index = cand.wedge_index;
    dst.wedge_sign = cand.wedge_sign;
    dst.mask_type = cand.mask_type;
}

void copyWm(motion::amvp::WarpedMotionParams& dst, const mdc::MdcWmParams& src) {
    dst.wmtype = static_cast<motion::amvp::TransformationType>(src.wmtype);
    for (int i = 0; i < 6; ++i) dst.wmmat[i] = src.wmmat[i];
    dst.alpha = src.alpha;
    dst.beta = src.beta;
    dst.gamma = src.gamma;
    dst.delta = src.delta;
}

}  // namespace

std::uint32_t productFullModeDecision(mdc::FlCtx* ctx, mdc::MdCandBf** bufferPtrArray,
                                      std::uint32_t candidateTotalCount,
                                      const std::uint32_t* bestCandidateIndexArray, const FullMdEnv& env,
                                      FullMdBlk* out) {
    // The reference's tune_ssim_level > SSIM_LVL_0 two-pass selector is gated
    // (SSIM is P3-7/P3-8).
    const bool useSsimFullCost = ctx->tuneSsimLevel > 0;
    assert(!useSsimFullCost && "P3-5 named gate: tune_ssim full cost selector is not ported");
    (void)useSsimFullCost;

    std::uint32_t lowestCostIndex = bestCandidateIndexArray[0];

    // Find the candidate with the lowest cost (only sort when multiple).
    if (env.stage3TotalCount > 1) {
        std::uint64_t lowestCost = 0xFFFFFFFFFFFFFFFFull;
        for (std::uint32_t i = 0; i < candidateTotalCount; ++i) {
            const std::uint32_t candIndex = bestCandidateIndexArray[i];
            std::uint64_t cost = *(bufferPtrArray[candIndex]->full_cost);
            if (env.sharpnessUnipredBias && env.isNoiseLevel &&
                l16_rdo::isInterSinglerefMode(bufferPtrArray[candIndex]->cand->mode)) {
                cost = (cost * mdc::uniPsyBias[env.pictureQp]) / 100;
            }
            if (cost < lowestCost) {
                lowestCostIndex = candIndex;
                lowestCost = cost;
            }
        }
    }

    mdc::MdCandBf* candBf = bufferPtrArray[lowestCostIndex];
    mdc::MdCand* cand = candBf->cand;
    out->blk.total_rate = candBf->total_rate;
    if (!(ctx->pd_pass == 1 && ctx->fixed_partition)) {
        // hbd_md is pinned 0 in the 8-bit fold (SVT_EFFECTIVE_HBD_MD).
        const std::uint32_t fullLambda = static_cast<std::uint32_t>(env.fullSbLambdaMd[0]);
        out->cost = static_cast<std::uint64_t>(RDCOST(fullLambda, candBf->total_rate, candBf->full_dist));
        out->full_dist = candBf->full_dist;
    }

    // Set common signals (INTER/INTRA): the reference memcpy's cand->block_mi.
    fillBlockModeInfo(out->blk.block_mi, *cand);

    // Set INTER mode signals first (INTER shuts Palette; INTRA overwrites if
    // Palette + intrabc is used).
    if (cl::isInterBlock(&out->blk.block_mi)) {
        out->blk.drl_index = cand->drl_index;
        assert(IMPLIES(l16_rdo::isInterCompoundMode(cand->mode) &&
                           cand->interinter_type == 0 /* COMPOUND_AVERAGE */,
                       (cand->comp_group_idx == 0 && cand->compound_idx == 1)));

        out->blk.palette_size[0] = out->blk.palette_size[1] = 0;
        // Set MVs
        out->blk.predmv[0].as_int = static_cast<std::int32_t>(cand->pred_mv_as_int[0]);
        if (cl::hasSecondRef(&out->blk.block_mi)) {
            out->blk.predmv[1].as_int = static_cast<std::int32_t>(cand->pred_mv_as_int[1]);
        }
        if (cand->motion_mode == l16_rdo::WARPED_CAUSAL || cand->mode == l16_rdo::GLOBALMV ||
            cand->mode == l16_rdo::GLOBAL_GLOBALMV) {
            copyWm(out->blk.wm[0], cand->wm_params[0]);
            copyWm(out->blk.wm[1], cand->wm_params[1]);
        }

        if (ctx->pd_pass == 1) {
            // av1_ref_frame_type: single-ref arm (ref_frame[1] <= INTRA_FRAME ->
            // ref_frame[0]); a compound winner at pd_pass 1 is gated (P4) because
            // get_uni_comp_ref_idx is not extracted.
            assert(cand->ref_frame[1] <= 0 /* INTRA_FRAME */ &&
                   "P3-5 named gate: av1_ref_frame_type compound arm not ported");
            const std::int8_t refFrameType = static_cast<std::int8_t>(cand->ref_frame[0]);
            // Store winning inter_mode_ctx in blk to avoid storing for all ref
            // frames for EC.
            out->blk.inter_mode_ctx = env.interModeCtx[refFrameType];
            // Store drl_ctx in blk to avoid storing final_ref_mv_stack for EC.
            if (cand->mode == l16_rdo::NEWMV || cand->mode == l16_rdo::NEW_NEWMV) {
                for (std::uint8_t idx = 0; idx < 2; ++idx) {
                    if (env.refMvCount[refFrameType] > idx + 1) {
                        out->blk.drl_ctx[idx] = static_cast<std::int8_t>(
                            l16_rdo::av1DrlCtx(env.refMvStack[refFrameType], idx));
                    } else {
                        out->blk.drl_ctx[idx] = -1;
                    }
                }
            }
            if (l16_rdo::haveNearmvInInterMode(cand->mode)) {
                // Temporary solution to compensate the NEARESTMV offset: near
                // DRL contexts index the stack from 1.
                for (std::uint8_t idx = 1; idx < 3; ++idx) {
                    if (env.refMvCount[refFrameType] > idx + 1) {
                        out->blk.drl_ctx_near[idx - 1] = static_cast<std::int8_t>(
                            l16_rdo::av1DrlCtx(env.refMvStack[refFrameType], idx));
                    } else {
                        out->blk.drl_ctx_near[idx - 1] = -1;
                    }
                }
            }
        }
    }

    // Set INTRA mode signals.
    if (static_cast<std::int32_t>(cand->mode) < l16_rdo::INTRA_MODES) {
        if (cand->palette_colors == nullptr) {
            out->blk.palette_size[0] = out->blk.palette_size[1] = 0;
        } else if (svtAv1AllowPalette(env.mdPaletteLevel, static_cast<entropy::BlockSize>(ctx->geom.bsize))) {
            assert(0 && "P3-5 named gate: palette pmi/color_idx_map copy is P4");
        }

        if (cand->use_intrabc == 0) {
            // The reference mutates cand->skip_mode_allowed = false.
            cand->skip_mode_allowed = 0;
        }
    }

    // Set TX and coeff-related data.
    out->blk.block_has_coeff = (candBf->block_has_coeff > 0) ? 1 : 0;
    out->blk.cnt_nz_coeff = candBf->cnt_nz_coeff;

    // If skip_mode is allowed, and block has no coeffs, use skip_mode.
    if (cand->skip_mode_allowed) {
        out->blk.block_mi.skip_mode = static_cast<unsigned>(out->blk.block_mi.skip_mode | !out->blk.block_has_coeff);
    }

    assert(IMPLIES(env.interpolationFilter == 4 /* SWITCHABLE */ && out->blk.block_mi.skip_mode,
                   cand->interp_filters == 0));
    if (out->blk.block_mi.skip_mode) {
        out->blk.block_has_coeff = 0;
        candBf->y_has_coeff = 0;
        candBf->u_has_coeff = 0;
        candBf->v_has_coeff = 0;
    }

    out->blk.block_mi.skip = !out->blk.block_has_coeff;
    out->blk.y_has_coeff = candBf->y_has_coeff;
    out->blk.u_has_coeff = candBf->u_has_coeff;
    out->blk.v_has_coeff = candBf->v_has_coeff;
    // P3-4 carries the candidate's transform types on the candidate buffer
    // (the reference reads cand->transform_type / transform_type_uv).
    for (std::uint32_t i = 0; i < 16; ++i) {
        out->blk.tx_type[i] = static_cast<entropy::TxType>(candBf->transform_type[i]);
    }
    out->blk.tx_type_uv = static_cast<entropy::TxType>(candBf->transform_type_uv);
    for (std::uint32_t i = 0; i < 16; ++i) out->blk.quant_dc.y[i] = candBf->quant_dc_y[i];
    for (std::uint32_t i = 0; i < 4; ++i) {
        out->blk.quant_dc.u[i] = candBf->quant_dc_u[i];
        out->blk.quant_dc.v[i] = candBf->quant_dc_v[i];
    }
    for (std::uint32_t i = 0; i < 16; ++i) out->blk.eob.y[i] = candBf->eob_y[i];
    for (std::uint32_t i = 0; i < 4; ++i) {
        out->blk.eob.u[i] = candBf->eob_u[i];
        out->blk.eob.v[i] = candBf->eob_v[i];
    }

    // If bypassing EncDec, save recon/coeff (coding_unit.h coeff_tmp copies);
    // P4 (bypass_encdec off in the full_md rows).
    if (ctx->bypass_encdec && ctx->pd_pass == 1) {
        assert(0 && "P3-5 named gate: bypass_encdec coeff_tmp copy is P4");
    }

    return lowestCostIndex;
}

}  // namespace pipeline
