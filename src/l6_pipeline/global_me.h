// l6_pipeline P2-14a - the frame-level global-motion estimation driver.
//
// Reference: third_party/SVT-AV1/Source/Lib/Codec/global_me.c
//   :320-450  compute_global_motion
//   :137-303  svt_aom_global_motion_estimation
//   :305-318  svt_aom_upscale_wm_params
// and global_motion.c:239-337 correspondence_from_mvs, :363-368
// determine_gm_params, md_config_process.c:35-90 set_global_motion_field.
//
// Module note (named deviation): the reference's global_me.c lives in l5
// next to global_motion.c, but the chain calls l17 ransac (svt_aom_ransac)
// and l17 warped error/cost (svt_av1_warp_error / gm_get_params_cost). Those
// are the landed l17_inter::svtAomRansac / warpError / gmGetParamsCost, which
// l5 cannot link, so the orchestration lands here in l6 (which links both
// av1_motion and av1_rdo/av1_inter); the l5 pure math (convertToParams,
// isEnoughErroradvantage, refineIntegerizedParam) is reused unchanged.
//
// Correspondence method: the P2-14a cell uses the reference gm_level 4
// controls: correspondence_method = MV_8x8 over the landed P2-5 b64 ME
// results (me_results: total_me_candidate_index / me_candidate_array /
// me_mv_array) after performGmDetection (l5 me_drivers), search models
// TRANSLATION..ROTZOOM, params_refinement_steps 5, chess_rfn 1,
// rfn_early_exit 1, skip_identity 1, bypass_based_on_me 1.
// Named limitation: the CORNERS correspondence path (correspondence_from_
// corners) needs svt_av1_fast_corner_detect's fast9 detector
// (third_party/fastfeat/fast_9.c, unported); it is not exercised here. The
// MV-based path is a reference path in its own right (gm_level 3/4).
#pragma once

#include <cstdint>

#include "amvp.h"
#include "motion_search.h"

namespace pipeline {

// gm_ctrls fields the MV-correspondence path reads. The enum values follow
// global_motion.h / definitions.h: CorrespondenceMethod (MV_64x64 = 0,
// MV_32x32 = 1, MV_16x16 = 2, MV_8x8 = 3, CORNERS = 4) and the
// TransformationType order (IDENTITY 0, TRANSLATION 1, ROTZOOM 2, AFFINE 3).
// identityExit is the reference's post-list0-ref0 early break (the single-ref
// cell has one ref) and skipIdentity is read by the l6 inject_global_candidates
// driver (gmSkipIdentity), not by the estimator itself.
struct GmControls {
    int enabled;
    int identityExit;
    int searchStartModel;
    int searchEndModel;
    int skipIdentity;
    int bypassBasedOnMe;
    int paramsRefinementSteps;
    int downsampleLevel;  // GM_FULL 0, GM_DOWN 1, GM_DOWN16 2
    int chessRfn;
    int rfnEarlyExit;
    int correspondenceMethod;
    int allowHighPrecisionMv;
};

// The reference gm_level 4 control set (enc_mode_config.c:2578-2604, the
// 480p-or-below MV_8x8 arm).
void setGmControlsLevel4(GmControls* c, int allowHighPrecisionMv);

// The landed P2-5 ME results window correspondence_from_mvs reads
// (me_results[b64_idx]->total_me_candidate_index / me_candidate_array /
// me_mv_array + the max_cand / max_refs / max_l0 strides).
struct GmMeView {
    const std::uint8_t* totalMeCandidateIndex;
    const motion::MeCandidate* meCandidateArray;
    const motion::Mv* meMvArray;
    // pcs->rc_me_allow_gm[b64] from performGmDetection: the count of active
    // b64s feeds the bypass_based_on_me gate (total_gm_sbs < b64_total >> 1).
    const std::uint8_t* rcMeAllowGm;
    std::uint32_t maxCand;
    std::uint32_t maxRefs;
    std::uint32_t maxL0;
    std::int32_t b64Size;
    std::int32_t alignedWidth;
    std::int32_t alignedHeight;
    std::uint32_t b64TotalCount;
};

// The estimation outcome: the estimated model, the post-set_global_motion_field
// model (frame-header / prediction parameters), whether the model is
// non-identity (is_global_motion true), the correspondence count and the
// measured error-advantage / SAD diagnostics.
struct GmResult {
    motion::amvp::WarpedMotionParams estimate;  // global_motion_estimation
    motion::amvp::WarpedMotionParams field;     // set_global_motion_field
    int applied;                                // non-identity model recovered
    int numCorrespondences;
    std::int64_t refSad;
};

// svt_aom_global_motion_estimation for one reference frame (same-size P2
// cell): current source frame vs reference source frame. totalMeSad is the
// frame ME's summed rc_me_distortion (average = totalMeSad / (w*h)); the
// reference GMV_ME_SAD_TH_0/1/2 gates (1/5/10) derive the estimation level and
// only level >= 1 runs the search.
void estimateGlobalMotion(const std::uint8_t* frmY, int frmStride, const std::uint8_t* refY, int refStride,
                          int width, int height, std::int64_t totalMeSad, std::uint32_t b64TotalCount,
                          const GmMeView& me, const GmControls& ctrls, GmResult* out);

// md_config_process.c:35-90 set_global_motion_field for one frame slot: init
// identity, copy the estimate, upscale by the downsample factor (GM_FULL = 1),
// and for TRANSLATION convert_to_trans_prec x (1 << GM_TRANS_ONLY_PREC_DIFF)
// and swap wmmat[0]/wmmat[1] (the AV1 spec reversal).
void setGlobalMotionField(const motion::amvp::WarpedMotionParams& estimate, std::uint8_t allowHp,
                          motion::amvp::WarpedMotionParams* out);

}  // namespace pipeline
