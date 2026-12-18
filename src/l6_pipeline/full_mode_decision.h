// l6_pipeline P3-5 - svt_aom_product_full_mode_decision (mode_decision.c
// :3882-4132): the full-RD candidate selector over the full_loop_core costs
// and the block-signal commit into the coding-loop block carrier.
//
// Inputs: the per-candidate MdCandBf array with the full_loop_core outputs
// (full_cost / full_cost_ssim pointers, total_rate, full_dist, block/eob/
// quant/tx state) and the P3-4 candidate window (MdCand). The candidate
// selection rule is the reference strict-< first-min over full_cost (or the
// SSIM two-pass rule when tune_ssim_level > 0, gated off here); the unipred
// bias applies to single-ref INTER candidates when sharpness unipred_bias and
// the noise level are on: cost = cost * uni_psy_bias[picture_qp] / 100.
//
// Outputs: FullMdBlk (the BlkStruct window written by the reference: total_rate,
// cost, full_dist, block_mi, predmv, wm params, drl_index / drl_ctx /
// drl_ctx_near / inter_mode_ctx on pd_pass 1, palette sizes, block_has_coeff /
// cnt_nz_coeff / skip / skip_mode / y/u/v_has_coeff, tx_type / eob / quant_dc).
// The drl contexts call l16_rdo::av1DrlCtx (the landed av1_drl_ctx twin) over
// the caller's ref_mv_stack; the full_md oracle rows pin them.
//
// Named gates (assert, port fold): tune_ssim_level > 0 (SSIM two-pass selector),
// palette_info != NULL with palette allowed (pmi/color_idx_map copy; P4),
// bypass_encdec && pd_pass == 1 (coeff_tmp copies; P4), compound winner at
// pd_pass == 1 (av1_ref_frame_type compound arm; the oracle rows keep compound
// winners at pd_pass 0, where av1_ref_frame_type is not read).
#pragma once

#include <cstdint>

#include "coding_loop_driver.h"
#include "md_core.h"

namespace l16_rdo {
struct CandidateMv;
}  // namespace l16_rdo

namespace pipeline {

// md_slices2.h:94 MODE_CTX_REF_FRAMES_MV = TOTAL_REFS_PER_FRAME + TOTAL_COMP_REFS
// = 8 + 21 = 29 (definitions.h:1419).
constexpr int kFullMdRefTypes = 29;

// The BlkStruct window svt_aom_product_full_mode_decision writes. cl::ClBlk
// carries block_mi / predmv / wm / drl / inter_mode_ctx / palette sizes /
// has_coeff / tx / eob / quant_dc / total_rate / cnt_nz_coeff (the P2 emitter
// carrier); cost and full_dist are the two BlkStruct fields ClBlk leaves on
// the MdCandBf costs.
struct FullMdBlk {
    cl::ClBlk     blk;
    std::uint64_t cost;
    std::uint64_t full_dist;
};

// The context / pcs / scs window the reference reads (ModeDecisionContext
// md_stage_3_total_count, full_sb_lambda_md, md_palette_level, ref_mv_stack,
// inter_mode_ctx; pcs->ppcs->is_noise_level / picture_qp; scs->vq_ctrls.
// sharpness_ctrls.unipred_bias; ppcs->frm_hdr.interpolation_filter).
struct FullMdEnv {
    std::uint32_t stage3TotalCount;  // ctx->md_stage_3_total_count
    std::uint8_t  sharpnessUnipredBias;  // scs->vq_ctrls.sharpness_ctrls.unipred_bias
    std::uint8_t  isNoiseLevel;          // pcs->ppcs->is_noise_level
    std::uint8_t  pictureQp;             // pcs->ppcs->picture_qp (uni_psy_bias index)
    std::uint8_t  mdPaletteLevel;        // ctx->md_palette_level
    std::uint8_t  interpolationFilter;   // pcs->ppcs->frm_hdr.interpolation_filter (assert gate)
    std::uint64_t fullSbLambdaMd[2];     // ctx->full_sb_lambda_md[EB_8_BIT_MD / EB_10_BIT_MD]
    // ctx->ref_mv_stack[ref_frame_type] / ctx->av1xd->ref_mv_count /
    // ctx->inter_mode_ctx; indexed by av1_ref_frame_type.
    const l16_rdo::CandidateMv* refMvStack[kFullMdRefTypes];
    const std::uint8_t*         refMvCount;   // [kFullMdRefTypes]
    const std::int16_t*         interModeCtx; // [kFullMdRefTypes]
};

// Returns lowest_cost_index (the winning candidate index in the candidate
// array), matching svt_aom_product_full_mode_decision's return value.
std::uint32_t productFullModeDecision(mdc::FlCtx* ctx, mdc::MdCandBf** bufferPtrArray,
                                      std::uint32_t candidateTotalCount,
                                      const std::uint32_t* bestCandidateIndexArray, const FullMdEnv& env,
                                      FullMdBlk* out);

}  // namespace pipeline
