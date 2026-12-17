#pragma once

// A3F (A3 campaign): the ME/HME DRIVER arithmetic of
// third_party/SVT-AV1/Source/Lib/Codec/motion_estimation.c (the open-loop
// search-point walkers, the HME level kernels, the b64 drivers) and
// me_sad_calculation.c. Struct-free port over the A3M carriers: every wall
// the driver spans consume (MeContext / PictureControlSet /
// EbPictureBufferDesc) is mirrored as the landed MeCtx / PcsCtx / RefPic
// carrier structs (motion_search.h); the function bodies are verbatim.
//
// Landed siblings NOT re-ported here (A3M): the SAD aggregation quintet,
// check_00_center, get_zz_sad, check_prehme_early_exit, me_prune_ref,
// get_worst_quadrant, get_hme_l0_search_area,
// hme_prune_ref_and_adjust_sr, the construct_me_candidate_array trio,
// me_static_b64_bypass, init_me_hme_data, compute_distortion,
// get_scaled_picture_distance, apply_me_sa_boost.

#include <cstdint>

#include "motion_search.h"

namespace motion {

// definitions.h:1804-1806 ME_FILTER_TAP / SUB_SAD_SEARCH / FULL_SAD_SEARCH.
constexpr int kMeFilterTap = 4;
constexpr std::uint8_t kSubSadSearch = 0;
constexpr std::uint8_t kFullSadSearch = 1;

// me_sad_calculation.c:14-19 svt_initialize_buffer_32bits_c.
void initializeBuffer32bits(std::uint32_t* pointer, std::uint32_t count128, std::uint32_t count32,
                            std::uint32_t value);

// motion_estimation.c:408-451 open_loop_me_get_eight_search_point_results_
// block (static in the reference; exported - the cdefSign testability
// precedent). One GROUP of eight horizontal x-shift positions through the
// ext_all/ext_eight landed twins.
void openLoopMeGetEightSearchPointResultsBlock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                               std::int32_t searchRegionIndex, std::int32_t xSearchIndex,
                                               std::int32_t ySearchIndex);

// motion_estimation.c:456-750 open_loop_me_get_search_point_results_block
// (static in the reference; exported - the cdefSign testability precedent).
// ONE search position through the landed 16x16 z-order walk + the 32/64
// fold.
void openLoopMeGetSearchPointResultsBlock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                          std::int32_t searchRegionIndex, std::int32_t xSearchIndex,
                                          std::int32_t ySearchIndex);

// motion_estimation.c:755-784 open_loop_me_fullpel_search_sblock (static in
// the reference; exported - the cdefSign testability precedent): the
// per-row raster of the region, groups of 8 through the eight-point walker,
// the width%8 tail through the single-point walker.
void openLoopMeFullpelSearchSblock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                   std::int16_t xSearchAreaOrigin, std::int16_t ySearchAreaOrigin,
                                   std::uint32_t searchAreaWidth, std::uint32_t searchAreaHeight);

// motion_estimation.c:787-875 hme_level_0 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-0 kernel:
// the edge-corrected search area over the SIXTEENTH-resolution plane, the
// svt_sad_loop_kernel sweep, the *2 sub-sad rescale and the *4
// quarter-resolution MV rescale. The EbPictureBufferDesc wall travels as
// the RefPic carrier (sixteenth_ref_pic_ptr).
void hmeLevel0(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, std::int16_t saWidth, std::int16_t saHeight,
               const RefPic& sixteenthRefPic, std::uint32_t srW, std::uint32_t srH, std::uint64_t* bestSad,
               std::int16_t* hmeL0ScX, std::int16_t* hmeL0ScY);

// motion_estimation.c:878-968 hme_level_1 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-1 kernel
// over the QUARTER-resolution plane, centred on the Level-0 MV, *2 MV
// rescale. hme_l1_sa (me_context.h:408) supplies the caller's sa.
void hmeLevel1(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, const RefPic& quarterRefPic, std::int16_t saWidth, std::int16_t saHeight,
               std::int16_t hmeL0ScX, std::int16_t hmeL0ScY, std::uint64_t* bestSad, std::int16_t* hmeL1ScX,
               std::int16_t* hmeL1ScY);

// motion_estimation.c:971-1058 hme_level_2 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-2 kernel
// over the FULL-resolution plane, centred on the Level-1 MV, pad fixed at
// BLOCK_SIZE_64 - 1, NO MV rescale multiplier.
void hmeLevel2(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, const RefPic& refPic, std::int16_t saWidth, std::int16_t saHeight,
               std::int16_t hmeL1ScX, std::int16_t hmeL1ScY, std::uint64_t* bestSad, std::int16_t* hmeL2ScX,
               std::int16_t* hmeL2ScY);

// motion_estimation.c:1128-1149 get_me_reference (static in the reference;
// exported - the cdefSign testability precedent). level 0 = sixteenth,
// 1 = quarter, 2 = original picture; *dist = |pcs->picture_number -
// me_ds_ref_array[list][ref].picture_number| (pcs->picture_number travels
// as the pictureNumber parameter). Named deviation: the reference's
// SVT_WARN resolution-mismatch log wall produces no data effect and is
// not carried.
const RefPic& getMeReference(const MeDsRef& dsRef, std::uint8_t level, std::uint64_t pictureNumber,
                             std::uint16_t* dist);

// motion_estimation.c:1457-1538 prehme_core (static in the reference;
// exported - the cdefSign testability precedent). The
// pre-HME kernel: edge-corrected search area over the sixteenth plane
// with the prehme_ctrl.skip_search_line flag threaded into the sweep,
// *2 sub-sad rescale and *4 MV rescale, written into the prehme_data
// SearchInfo (sad / best_mv / valid = 1).
void prehmeCore(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t sbWidth, std::uint32_t sbHeight,
                const RefPic& sixteenthRefPic, SearchInfo* prehmeData);

// motion_estimation.c:1594-1669 prehme_b64 (static in the reference;
// exported - the cdefSign testability precedent). The pre-HME driver for
// one 64x64 block: per (list, ref) the sixteenth reference via
// getMeReference, the scaled-search-region factor, the two search regions
// with the early-exit / do_ref fills, the base-layer list-1 mirror, and
// the phme_sad pruning tail (frame_is_boosted threaded as the
// frameBoosted parameter; the pcs wall threaded as scalars - the A3M
// precedent). Named deviation: the input-picture w/h parameters exist in
// the reference only to feed get_me_reference's dropped SVT_WARN.
void prehmeB64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber,
               bool frameBoosted);

// motion_estimation.c:1768-1889 hme_level0_b64 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-0 b64
// driver: the me_early_exit_th / prev_me_stage_based_exit_th / do_ref
// fills, the per-quadrant hmeLevel0 sweep over the landed
// getHmeL0SearchArea sizes, the base search-area reset and the
// prehmectl-enable worst-quadrant replacement.
void hmeLevel0B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber);

// motion_estimation.c:1894-1966 hme_level1_b64 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-1 b64
// driver: the me_early_exit_th / do_ref fills and the per-quadrant
// prev-me-stage copy (L0 sad < th >> 5) over the landed hmeLevel1 kernel
// with the L0 centre >> 1 as its input MV.
void hmeLevel1B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber);

// motion_estimation.c:1971-2019 hme_level2_b64 (static in the reference;
// exported - the cdefSign testability precedent). The HME Level-2 b64
// driver: the per-quadrant prev-me-stage copy (L1 sad < th >> 2) over the
// landed hmeLevel2 kernel with the L1 centre as its input MV. No
// early-exit / do-ref fills exist at this level.
void hmeLevel2B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber);

// motion_estimation.c:2025-2189 set_final_search_centre_sb (the reference
// exports it). Picks the enabled HME level's best quadrant (the nested
// width/height scan from [1][0], strict <) into the per-(list, ref)
// search_results hme_sc/hme_sad, zeroing for the base-layer list 1 and
// for HME-off, and tracks best_list_idx/best_ref_idx over the hme_sad.
void setFinalSearchCentreSb(MeCtx& meCtx);

// motion_estimation.c:1184-1408 integer_search_b64 (static in the
// reference; exported - the cdefSign testability precedent). The full-pel
// integer ME for one 64x64 block: the per-(list, ref) search-area
// derivation (scaled distance, mv-based adjustment, the SA boost gate on
// ahd_error/enhanced dims/input resolution, the reduce divisor, the
// early-exit / check-00-centre / sr-adjustment-2 bands), the tree pointer
// setup via initializeBuffer32bits, the 8x8-variance probe band and the
// edge-corrected open-loop region sweep. The pcs->aligned_width/height
// and the ahd-gate inputs travel as parameters (the A3M scalars
// precedent). INPUT_SIZE_COUNT = 7 (definitions.h:1816).
void integerSearchB64(MeCtx& meCtx, std::uint32_t b64OriginX, std::uint32_t b64OriginY,
                      std::uint16_t pictureWidth, std::uint16_t pictureHeight, std::uint64_t pictureNumber,
                      std::uint32_t ahdError, std::uint32_t enhancedPicW, std::uint32_t enhancedPicH,
                      std::uint8_t inputResolution);

// motion_estimation.c:2192-2243 init_zz_sad (static in the reference;
// exported - the cdefSign testability precedent). Per (list, ref): the
// zero-motion SAD at the b64 origin over the ORIGINAL picture (the landed
// getZzSad), normalized (sad * 64 * 64) / (w * h) for incomplete b64s,
// then the zz-sad prune (best below zz_sad_th and not frame-boosted) and
// the safe-limit branch (all five conjuncts; frame_is_boosted /
// frame_is_leaf / hierarchical_levels / similar_brightness_refs threaded
// as scalars - the A3M precedent).
void initZzSad(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, bool frameBoosted, bool frameLeaf,
               std::uint8_t hierarchicalLevels, bool similarBrightnessRefs);

// motion_estimation.c:2248-2287 hme_b64 (static in the reference;
// exported - the cdefSign testability precedent). The HME orchestration
// for one 64x64 block: the conditional zz init, the prehme gate, the
// three HME level drivers, set_final_search_centre_sb and the ME_MCTF
// horizontal/vertical motion counting.
void hmeB64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber, bool frameBoosted,
            bool frameLeaf, std::uint8_t hierarchicalLevels, bool similarBrightnessRefs);

// P2-5: motion_estimation.c:2636-2735 perform_gm_detection (static in the
// reference; exported - the cdefSign testability precedent). Active-
// stationary detection for global motion: over the 480p 64-PU (8x8 -> 16x16
// -> 32x32 mapped) or >480p 16-PU walk, counts direction/ref-selected
// candidate blocks whose (int16)best-MV * 4 exceeds +/-4 (480p) or +/-32,
// then sets pcs.rcMeAllowGm[b64Index] = 1 when any per-(list, ref, component,
// sign) count is > tot_cnt/2 (strict). The scs->input_resolution <=
// INPUT_SIZE_480p_RANGE gate travels as PcsCtx::inputResolution480pOrBelow
// (the computeDistortion threading).
void performGmDetection(PcsCtx& pcs, std::uint32_t b64Index, const MeCtx& meCtx);

// P2-5: the frame-level inputs svt_aom_motion_estimation_b64 reads off
// pcs/ppcs/input_ptr. The landed callees (hmeB64, integerSearchB64) take the
// same values as scalar parameters (A3F), so the entry carries the window in
// one struct.
struct MeEntryCtx {
    std::uint64_t pictureNumber;
    std::uint16_t inputWidth;    // input_ptr->width
    std::uint16_t inputHeight;   // input_ptr->height
    std::uint16_t alignedWidth;  // pcs->aligned_width (integer search extent)
    std::uint16_t alignedHeight; // pcs->aligned_height
    std::uint32_t ahdError;
    std::uint32_t enhancedPicW;
    std::uint32_t enhancedPicH;
    std::uint8_t inputResolution;
    bool frameBoosted;
    bool frameLeaf;
    std::uint8_t hierarchicalLevels;
    bool similarBrightnessRefs;
};

// P2-5: motion_estimation.c:2888-2963 svt_aom_motion_estimation_b64. The ME
// entry for one 64x64 block: b64 extent, init_me_hme_data, the static-b64
// bypass, hme_b64 -> MCTF early exit -> prune_ref gate -> hme_prune ->
// integer_search_b64 -> me_prune_ref, then the candidate-array branch
// (single-ref / mrp-off / general), compute_distortion, the
// rc_me_allow_gm clear and the gm-enabled perform_gm_detection call. The
// input picture travels as inputWidth/inputHeight (the entry derives the
// aligned extent exactly as the reference does; the integer search keeps the
// pcs->aligned_width/height extent, threaded as alignedWidth/alignedHeight).
void motionEstimationB64(PcsCtx& pcs, std::uint32_t b64Index, std::uint32_t b64OriginX,
                         std::uint32_t b64OriginY, MeCtx& meCtx, const MeEntryCtx& frame);

}  // namespace motion
