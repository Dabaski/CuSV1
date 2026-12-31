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
// (third_party/fastfeat/fast_9.c, unported); it returns 0 via
// gmComputeCorrespondence. The MV-based paths (MV_64x64/32x32/16x16/8x8)
// are all ported; the !enable_me_8x8 / !enable_me_16x16 n_idx conversion
// is applied (meIdx85To16x16Conversion / meIdx16x16ToParent32x32Conversion).
#pragma once

#include <cstdint>

#include "amvp.h"
#include "motion_search.h"
#include <ransac.h>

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
    int corners;         // 1:1/4, 2:2/4, 3:3/4, 4:all (global_me.c:55)
    int chessRfn;
    int matchSz;         // must be odd (global_me.c:57)
    int injPsqGlb;       // reference bool inj_psq_glb (global_me.c:58); the
                         // port stores it as int 0/1 like the rest of the struct
    int rfnEarlyExit;
    int correspondenceMethod;
    int allowHighPrecisionMv;
};

// The reference gm_level 4 control set (enc_mode_config.c:2578-2604, the
// 480p-or-below MV_8x8 arm).
void setGmControlsLevel4(GmControls* c, int allowHighPrecisionMv);

// P4-12j: the reference gm_level 2 control set (enc_mode_config.c:2555-2572,
// the ENC_MR low-delay P level): CORNERS correspondence (image-only, no ME
// view needed), search TRANSLATION..ROTZOOM, identity exit, corners 2/4,
// match_sz 7, params refinement 5 steps, GM_FULL, pp enabled.
void setGmControlsLevel2(GmControls* c, int allowHighPrecisionMv);

// The reference span is global_me.c:73-135 (the detection half, this slice)
// and :41-60 (the fill, the landed slice 1). The fill writes ONLY the fields
// the reference writes; skip_identity and allow_high_precision_mv (and any
// other field the reference does not touch) keep their caller values.
void gmPreProcessor(GmControls* c);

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
    // pcs->enable_me_8x8 / enable_me_16x16 (me_context.h / me_sb_results.h):
    // the !enable_me_8x8 arm applies meIdx85To16x16Conversion to n_idx >= 21
    // before the 16x16-window lookup; the !enable_me_16x16 arm applies
    // meIdx16x16ToParent32x32Conversion to n_idx >= 5. Default true (the
    // P2-5 single-b64 MV_8x8 path).
    std::uint8_t enableMe8x8 = 1;
    std::uint8_t enableMe16x16 = 1;
};

// gmPreProcessorDetection (global_me.c:62-135): the detection half of
// gm_pre_processor. Returns the gm_pp_detected flag (true when a ref yields
// a non-identity WarpedMotionParams, setting pcs->gm_pp_detected in the
// reference and breaking out of the loop).
//
// Steps (GM_FULL only):
//   (a) Detection-image selection at the requested downsample_level
//       (global_me.c:73-82): GM_DOWN16 -> sixteenth, GM_DOWN -> quarter,
//       else -> input. The GM_DOWN / GM_DOWN16 arms are PARKED: the
//       quarter/sixteenth downsampled sample buffers are not threaded
//       through the port, so the function returns false without doing the
//       detection work for those levels.
//   (b) frm_corners = svt_av1_fast_corner_detect(input_detection)
//       (global_me.c:84-90), now landed via fast9_detect. The caller passes
//       a 2*MAX_CORNERS (2*4096) int buffer; *outNumFrmCorners is the
//       returned count (clamped to 4096, matching corner_detect.c:23).
//   (c) Per-ref loop over ref_idx 0,1 (global_me.c:92-134): skip NULL
//       ref_pcs_list[i] and self (ref == pcs, as the current ref might have
//       TF underway); for each surviving ref, drive the estimation
//       (gmComputeCorrespondence + determineGmParams + the warp-error
//       refinement, the same helpers estimateGlobalMotion uses) and set
//       gm_pp_detected = true on the first non-identity model, then break.
struct GmPreProcessorDetectionInput {
    // The input detection image (the input_padded_pic; global_me.c:69-82).
    const std::uint8_t* inputY;
    int inputWidth;
    int inputHeight;
    int inputStride;
    // The two per-ref detection images (ref_pcs_list[0] / [1]); either may
    // be null (skipped) or self (ref == pcs, skipped). global_me.c:96-99
    // and :101-113. detect_refn_scale_factor == 1 for all levels.
    const std::uint8_t* refY[2];
    int refWidth[2];
    int refHeight[2];
    int refStride[2];
    bool refIsSelf[2];
    GmControls controls;
    // The landed P2-5 ME results window (the MV_* methods read it; the
    // CORNERS method is the named gap). Copy, not a reference, so the input
    // is an aggregate.
    GmMeView me;
};
bool gmPreProcessorDetection(const GmPreProcessorDetectionInput& in, int* outFrmCorners,
                             int* outNumFrmCorners);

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

// correspondence_from_corners (global_motion.c:213-237): the CORNERS-method
// correspondence extraction. svt_av1_fast_corner_detect on the reference
// image (global_motion.c:218-224), the both corner counts scaled by
// gm_ctrls->corners / 4, then svt_av1_determine_correspondence
// (corner_match.c:167-230). The frm_corners are the caller's input (the
// detection half, global_me.c:84-90); the port passes them through.
// Returns the number of correspondences written into correspondences
// (matches the reference's *num_correspondences out-param).
int correspondenceFromCorners(GmControls* gmCtrls, std::uint8_t* frmBuffer, int frmWidth,
                              int frmHeight, int frmStride, int* frmCorners, int numFrmCorners,
                              std::uint8_t* ref, int refStride,
                              l17_inter::Correspondence* correspondences);

// gm_compute_correspondence (global_motion.c:341-361): the reference's
// correspondence-method gate. The MV_* methods (MV_64x64=0 .. MV_8x8=3)
// write correspondences via correspondence_from_mvs. CORNERS (4) calls
// correspondenceFromCorners; the CORNERS context is supplied as trailing
// params (all optional), so the MV callers keep their 3-arg shape. When the
// CORNERS context is absent (no images/corners threaded, e.g. the landed
// P2-14a detection half that has not threaded frm_corners yet) the CORNERS
// arm returns 0 - the committed P2-14a named limitation, byte-preserved.
// Returns the number of correspondences written into out.
int gmComputeCorrespondence(int correspondenceMethod, const GmMeView& me,
                            l17_inter::Correspondence* correspondences,
                            GmControls* gmCtrls = nullptr, std::uint8_t* frmBuffer = nullptr,
                            int frmWidth = 0, int frmHeight = 0, int frmStride = 0,
                            int* frmCorners = nullptr, int numFrmCorners = 0,
                            std::uint8_t* ref = nullptr, int refStride = 0);

// determine_gm_params (global_motion.c:364-368): the reference's ransac
// wrapper - takes the input correspondences and determines the params for the
// GM type. The caller (estimateGlobalMotion's model loop) supplies the
// model array; the wrapper does NOT allocate inliers.
// Returns true on success (at least one motion found). memAllocFailed is
// not used by the port (std::vector throws on failure instead of writing
// the flag, per the l17_inter ransac.cpp named deviation).
bool determineGmParams(l17_inter::TransformationType type,
                       l17_inter::MotionModel* paramsByMotion,
                       int numMotions,
                       l17_inter::Correspondence* correspondences,
                       int numCorrespondences,
                       bool* memAllocFailed);

// svt_aom_global_motion_estimation for one reference frame (same-size P2
// cell): current source frame vs reference source frame. totalMeSad is the
// frame ME's summed rc_me_distortion (average = totalMeSad / (w*h)); the
// reference GMV_ME_SAD_TH_0/1/2 gates (1/5/10) derive the estimation level and
// only level >= 1 runs the search.
//
// CORNERS context (trailing optional params): when the correspondence method
// is CORNERS (4), frmCorners/numFrmCorners carry the detection half's
// frm_corners (global_me.c:84-90); the reference image/stride are the frmY/
// refY/refStride params already. The MV_* methods ignore these and keep
// their 3-arg shape (byte-unchanged, the landed P2-14a behavior).
void estimateGlobalMotion(const std::uint8_t* frmY, int frmStride, const std::uint8_t* refY, int refStride,
                          int width, int height, std::int64_t totalMeSad, std::uint32_t b64TotalCount,
                          const GmMeView& me, const GmControls& ctrls, GmResult* out,
                          int* frmCorners = nullptr, int numFrmCorners = 0);

// md_config_process.c:35-90 set_global_motion_field for one frame slot: init
// identity, copy the estimate, upscale by the downsample factor (GM_FULL = 1),
// and for TRANSLATION convert_to_trans_prec x (1 << GM_TRANS_ONLY_PREC_DIFF)
// and swap wmmat[0]/wmmat[1] (the AV1 spec reversal).
void setGlobalMotionField(const motion::amvp::WarpedMotionParams& estimate, std::uint8_t allowHp,
                          motion::amvp::WarpedMotionParams* out);

}  // namespace pipeline
