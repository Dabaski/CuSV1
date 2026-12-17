// l16_rdo A4E - the mode_decision.c INJECTION REMAINDER surface (the spans
// A4M-10..13 did not land: inj_non_simple_modes / inj_comp_modes / the 3x3
// injectors / inject_mvp_ii / the comb family / inject_new / inject_global /
// the light-pd1 + master inter injectors / the palette + sframe-reject tail /
// the generate_md_stage_0 drivers) plus the md_config_process.c pure config
// derivations. Reference: third_party/SVT-AV1/Source/Lib/Codec/
// mode_decision.c (4,490 physical lines) + md_config_process.c (1,096).
// Each span carries the ModeDecisionContext/pcs walls as carrier structs with
// the reference field names (the RE8A DeblockContext precedent); bodies
// verbatim. Struct-free, /W4 /WX clean, ASCII-only.
//
// Span map (grow per commit):
//   A4E-1  inj_comp_modes                  mode_decision.c:1056-1119
//   A4E-2  warped_motion_mode_allowed      mode_decision.c:222-226
//   A4E-2  inj_non_simple_modes            mode_decision.c:892-1004
//   A4E-3  unipred_3x3_candidates_injection mode_decision.c:1121-1200
//          (+ the :843-845 refinement tables)
//   A4E-4  bipred_3x3_candidates_injection  mode_decision.c:1202-1355
//   A4E-5  inject_mvp_candidates_ii         mode_decision.c:1520-1693
//   A4E-6  inject_new_nearest_new_comb_candidates mode_decision.c:1695-1908
//   A4E-7  inject_new_candidates            mode_decision.c:2517-2639
//   A4E-8  inject_global_candidates         mode_decision.c:2641-2759
//          (+ the gm_get_motion_vector_enc carry)
//   A4E-9  inject_inter_candidates_light_pd1 + svt_aom_inject_inter_
//          candidates                       mode_decision.c:2873-2957
//   A4E-10 inject_palette_candidates + eliminate_candidate + reject_
//          candidate_sframe                 mode_decision.c:3404-3487,
//                                           :3544-3562
//   A4E-11 generate_md_stage_0_cand_pd0 + _light_pd1
//                                           mode_decision.c:3564-3632
//   A4E-12 generate_md_stage_0_cand + the classification walk
//                                           mode_decision.c:3634-3745
//   A4E-13 the md_config_process.c derivations + the MV-rate fill
//                                           md_config_process.c:183-213,
//                                           :383-398, :623-681 +
//                                           md_rate_estimation.c:449-479
#pragma once

#include <cstdint>

#include "md_slices2.h"  // the A4M carriers (Mv, InterInjectedCandidate, ...)
#include "md_slices.h"   // the MD1 carriers (RefPruningCtrls, RefFilteringRes, ...)

namespace l16_rdo {

// INTER_COMP_GROUP (md_process.h:65-80): the 11th enumerator; spelled here
// because the landed md_slices.h define owns TOT_INTER_GROUP only.
constexpr std::uint8_t kInterCompGroupInj = 10;
// The A4E-2 injector groups (md_process.h:65-80 order): WARP=7, OBMC=8,
// INTER_INTRA=9.
constexpr std::uint8_t kWarpGroupInj = 7;
constexpr std::uint8_t kObmcGroupInj = 8;
constexpr std::uint8_t kInterIntraGroupInj = 9;
// The A4E-3 group: UNI_3x3_GROUP = 1 (md_process.h:65-80 order). The
// reference's `MIN(TOT_INTER_GROUP - 1, UNI_3x3_GROUP)` (:1142) folds to 1.
constexpr std::uint8_t kUni3x3GroupInj = 1;
// The A4E-4 group: BI_3x3_GROUP = 2 (md_process.h:65-80 order).
constexpr std::uint8_t kBi3x3GroupInj = 2;
// The A4E-5 group: NRST_NEAR_GROUP = 4 (md_process.h:65-80 order); the
// :1540/:1616 MIN(TOT_INTER_GROUP - 1, NRST_NEAR_GROUP) folds to 4.
constexpr std::uint8_t kNrstNearGroupInj = 4;
// The A4E-6 group: NRST_NEW_NEAR_GROUP = 3 (md_process.h:65-80 order); the
// :1712 MIN(TOT_INTER_GROUP - 1, NRST_NEW_NEAR_GROUP) folds to 3.
constexpr std::uint8_t kNrstNewNearGroupInj = 3;
// The A4E-7 group: PA_ME_GROUP = 0 (md_process.h:65-80 order); the
// :2546/:2587 MIN(TOT_INTER_GROUP - 1, PA_ME_GROUP) folds to 0.
constexpr std::uint8_t kPaMeGroupInj = 0;
// The A4E-8 group: GLOBAL_GROUP = 6 (md_process.h:65-80 order).
constexpr std::uint8_t kGlobalGroupInj = 6;
// BI_PRED (definitions.h:1891) - the PredDirection enum's third value; the
// _MD suffix keeps the landed macro space clean.
constexpr std::uint8_t BI_PRED_MD = 2;

// ---------------------------------------------------------------------------
// A4E-1 carriers.
// ---------------------------------------------------------------------------

// ctx->cmp_store (md_process.h:169-171, the consumed fields): the
// pred0/pred1 counters the compound-mode searches share. Written by the
// injector callers (:1290-1291, :1612-1613, ...); inj_comp_modes itself only
// reads them through determine_compound_mode's wall.
struct CmpStore {
    std::uint32_t pred0Cnt;  // :169 cmp_store.pred0_cnt
    std::uint32_t pred1Cnt;  // :170 cmp_store.pred1_cnt
};

// inj_comp_modes (mode_decision.c:1056-1119). Walls threaded per the
// campaign pattern: the avg candidate IS the previously injected candidate
// (the caller's contract, :1064-1067), so the array + count travel as the
// injector pair; ctx->inter_comp_ctrls.{tot_comp_types, max_mv_length,
// no_sym_dist} thread as the ctrl carrier; the skip_compound_on_ref_types
// wall pair (ctx->inter_comp_ctrls.skip_on_ref_info + the xd neighbours) as
// the landed A4M-5 twin's parameters; svt_aom_calc_pred_masked_compound
// (enc_inter_prediction.c wall) as the failed flag - the reference returns
// from inj_comp_modes when the wall errors (:1100-1102); the blk_geom->bsize
// wall as the bsize parameter. The #if !CONFIG_ENABLE_INTER_COMPOUND arm
// (:1057-1062) is DEAD under the pinned build (CONFIG=1, EbConfigMacros.h
// non-RTC block) and is not ported.
struct InjCompCtrls {
    std::int32_t totCompTypes;   // :1070 ctx->inter_comp_ctrls.tot_comp_types
    std::uint16_t maxMvLength;   // :1090 ctx->inter_comp_ctrls.max_mv_length
    std::uint8_t noSymDist;      // :1108 ctx->inter_comp_ctrls.no_sym_dist
    bool skipOnRefInfo;          // :1085 ctx->inter_comp_ctrls.skip_on_ref_info
    SkipCompXdCarrier xd;        // :1085 the xd wall (the landed A4M-5 carrier)
    bool maskedCompoundError;    // :1100 the svt_aom_calc_pred_masked_compound
                                 // wall - its EbErrorType return threads as the
                                 // error flag (nonzero -> the :1101 return).
};

void injCompModes(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                  const InjCompCtrls& ctrls, BlockSize bsize, const RefPruningCtrls& pruning,
                  const RefFilteringRes filtering);

// ---------------------------------------------------------------------------
// A4E-2: warped_motion_mode_allowed (:222-226) + inj_non_simple_modes
// (:892-1004).
// ---------------------------------------------------------------------------

// warped_motion_mode_allowed (mode_decision.c:222-226): has_overlappable_
// candidates (adaptive_mv_pred.h:47-49) threads as the neighbour count
// (nonzero = true); the blk_geom->bwidth/bheight pair threads as the bsize
// enum; the frm_hdr->allow_warped_motion and ctx->wm_ctrls.enabled walls as
// the two flags.
bool warpedMotionModeAllowed(bool allowWarpedMotion, std::uint32_t overlappableNeighbors, BlockSize bsize,
                             std::uint8_t wmEnabled);

// The ctx ctrl walls of inj_non_simple_modes. Every field cites its read.
struct InjNsCtrls {
    BlockSize bsize;                // ctx->blk_geom->bsize (:909/:956/:976)
    Part shape;                     // ctx->shape (:923)
    std::uint8_t iiEnabled;         // inter_intra_comp_ctrls.enabled (:908)
    std::uint8_t interIntraCfg;     // the is_interintra_allowed_bsize CONFIG
                                    // gate (the landed MD1 twin's parameter)
    std::uint8_t wedgeModeSq;       // inter_intra_comp_ctrls.wedge_mode_sq (:923)
    std::uint8_t wedgeModeNsq;      // inter_intra_comp_ctrls.wedge_mode_nsq (:924)
    std::uint8_t wmUseForMvp;       // wm_ctrls.use_wm_for_mvp (:1563 caller)
    std::uint8_t wmRefineLevel;     // wm_ctrls.refine_level (:950)
    std::uint32_t wmRefineIters;    // wm_ctrls.refinement_iterations (:950)
    std::uint8_t obmcEnabled;       // obmc_ctrls.enabled (A4M-4 carrier)
    std::uint8_t obmcMaxBlkSize;    // obmc_ctrls.max_blk_size
    std::uint8_t obmcTransFaceOff;  // obmc_ctrls.trans_face_off
    std::uint8_t obmcRefineLevel;   // obmc_ctrls.refine_level (:989)
    bool isMotionModeSwitchable;    // frm_hdr (:975 via the A4M-4 twin)
    std::int32_t forceIntegerMv;    // frm_hdr (:975)
    TransformationType gmTypeRf0;   // ppcs->global_motion[rf0].wmtype (:975)
    std::uint32_t overlappableNeighbors;  // blk_ptr (:224/:975)
    bool allowWarpedMotion;         // frm_hdr->allow_warped_motion (:224)
    std::uint8_t wmEnabled;         // wm_ctrls.enabled (:225)
};

// P2-8: the real driver/callback set replacing the pre-P2-8 wall flags. Each
// callable is invoked at the reference's call site with the candidate (the
// reference mutates the candidate in place) and the caller's driver context;
// its return is the reference wall's return (void for inter_intra_search). A
// null callable falls back to the recorded/legacy scalar below so the A4E-2
// injection-mechanics fixtures (which drive the walls as stub flags) stay
// valid. inter_search.h makeInjNsDrivers binds the real refinement drivers.
struct InjNsDrivers {
    void (*interIntraSearch)(InterInjectedCandidate* cand, void* ctxt);           // :916
    std::uint8_t (*wmMotionRefinement)(InterInjectedCandidate* cand, void* ctxt); // :952
    std::uint8_t (*warpedMotionParameters)(InterInjectedCandidate* cand, void* ctxt);  // :956
    std::uint8_t (*obmcMotionRefinement)(InterInjectedCandidate* cand, void* ctxt);    // :991
    void* ctxt;
};

// The wall records: iiSearchCalled is the :916 called flag; the three Valid
// fields are the wall returns (written by the driver when bound, else read as
// the legacy stub input). The INCs gate on the return ONLY under the
// reference's own call condition (:950/:989), so a poisoned value exposes a
// wrong read.
struct InjNsWalls {
    InjNsDrivers drivers;         // P2-8: the real driver/callback set
    bool iiSearchCalled;          // :916 recorded call
    std::uint8_t wmRefineValid;   // :952 svt_aom_wm_motion_refinement return
    std::uint8_t wmParamsValid;   // :956 svt_aom_warped_motion_parameters return
    std::uint8_t obmcRefineValid; // :991 svt_aom_obmc_motion_refinement return
};

// inj_non_simple_modes (mode_decision.c:892-1004, verbatim over the
// carriers). The simple-translation candidate IS the previously injected
// candidate (:894-897, the caller contract); pruning/filtering thread for
// the three svt_aom_is_valid_unipred_ref gates (INTER_INTRA_GROUP=9 /
// WARP_GROUP=7 / OBMC_GROUP=8).
void injNonSimpleModes(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                       bool enableIi, bool enableWm, bool enableObmc, const InjNsCtrls& ctrls,
                       const RefPruningCtrls& pruning, const RefFilteringRes filtering, InjNsWalls& walls);

// ---------------------------------------------------------------------------
// A4E-3: the 3x3 refinement tables (:843-845) + unipred_3x3_candidates_
// injection (:1121-1200).
// ---------------------------------------------------------------------------

// BIPRED_3x3_REFINMENT_POSITIONS (mode_decision.c:841) + the three static
// tables (:843-845, verbatim).
#define BIPRED_3X3_REFINMENT_POSITIONS 8
extern const std::int8_t allowRefinementFlag[BIPRED_3X3_REFINMENT_POSITIONS];
extern const std::int8_t bipred3x3XPos[BIPRED_3X3_REFINMENT_POSITIONS];
extern const std::int8_t bipred3x3YPos[BIPRED_3X3_REFINMENT_POSITIONS];

// unipred_3x3_candidates_injection (mode_decision.c:1121-1200). Walls
// threaded per the campaign pattern: me_results + the two offsets (the
// landed MD1 MeSbResults), frm_hdr->allow_high_precision_mv as the flag,
// ctx->sb_me_mv as the two list rows, ctx->unipred3x3_injection as the
// level, the injected-mv bookkeeping through the landed InjectedMvCarrier
// (mv_is_already_injected + injected_mvs/injected_ref_types/injected_mv_
// count), the A4M-8 choose-best bundle (ChooseBestMvCtx + the stack/count
// pair), ctx->wm_sample_info[].num as the wmSampleInfoNum column, the
// pruning pair for the UNI_3x3_GROUP gate, and the nested
// inj_non_simple_modes call (:1186) through the landed A4E-2 twin with the
// reference's own arguments (enable_ii=true, enable_warp=enable_obmc=
// false). BI_PRED = 2 (definitions.h:1891); REF_LIST_0 = 0 (definitions.h
// RefList) - the :1141 ref_idx pick.
void unipred3x3CandidatesInjection(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                                   std::uint32_t maxCanCount, const MeSbResults* meResults,
                                   std::uint32_t meBlockOffset, std::uint32_t meCandOffset,
                                   std::uint8_t allowHighPrecisionMv, const Mv* const sbMeMv[2],
                                   std::uint8_t unipred3x3Injection,
                                   const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                   const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                   const std::uint8_t* wmSampleInfoNum, const InjNsCtrls& nsCtrls,
                                   InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                                   const RefFilteringRes filtering, InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-4: bipred_3x3_candidates_injection (mode_decision.c:1202-1355).
// ---------------------------------------------------------------------------

// Bipred3x3Controls (md_process.h:190-200), the consumed fields.
struct Bipred3x3Ctrls {
    std::uint8_t enabled;       // :192 (the master's :2945 gate)
    std::uint8_t searchDiag;    // :194
    std::uint8_t useBestList;   // :196
    std::uint8_t useL0L1Dev;    // :198 ((uint8_t)~0 = off, :1237)
};

// bipred_3x3_candidates_injection (mode_decision.c:1202-1355). Walls
// threaded per the campaign pattern: me_results + the two offsets,
// frm_hdr->allow_high_precision_mv, ctx->sb_me_mv as the two list rows,
// ctx->post_subpel_me_mv_cost as the two list rows (md_process.h:1057,
// [MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH]), the Bipred3x3Controls
// carrier, inter_comp_ctrls.do_3x3_bi as the flag with the ctx->cmp_store
// reset through the CmpStore carrier, the nested inj_comp_modes call
// (:1292/:1339) through the landed A4E-1 twin over the InjCompCtrls
// carrier, the pruning pair for the BI_3x3_GROUP gate, the choose-best
// bundle and the injected-mv bookkeeping through the landed carriers.
// BI_3x3_GROUP = 2 (md_process.h:65-80 order). NOTE the :1238-1241
// use_l0_l1_dev early exit is a RETURN, not a continue - one oversized
// deviation ends the whole injection.
void bipred3x3CandidatesInjection(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                                  std::uint32_t maxCanCount, const MeSbResults* meResults,
                                  std::uint32_t meBlockOffset, std::uint32_t meCandOffset,
                                  std::uint8_t allowHighPrecisionMv, const Mv* const sbMeMv[2],
                                  const Bipred3x3Ctrls& ctrls, const std::uint32_t* const postSubpelMeMvCost[2],
                                  bool do3x3Bi, CmpStore& cmpStore, const InjCompCtrls& compCtrls,
                                  BlockSize bsize,
                                  const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                  const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                  const RefPruningCtrls& pruning, const RefFilteringRes filtering,
                                  InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-5: inject_mvp_candidates_ii (mode_decision.c:1520-1693).
// ---------------------------------------------------------------------------

// inject_mvp_candidates_ii (:1520-1693). Walls threaded per the campaign
// pattern: ctx->ref_frame_type_arr + tot_ref_frame_types, the
// ref_mv_stack/ref_mv_count pair, the near_count_ctrls trio
// (enabled/near_count/near_near_count, the landed A4M-10 flat form), the
// skip-mode fold (the landed A4M-10 flat form: the lossless-segment flag +
// frm_hdr->skip_mode_params.{skip_mode_flag, ref_frame_idx_0/1}),
// inter_comp_ctrls.{do_nearest_nearest, do_near_near}, the cmp_store (NOT
// reset here - the :1643 comment "Don't reset ctx->cmp_store.pred0_cnt for
// MVP"), the nested inj_comp_modes (:1644/:1681) and inj_non_simple_modes
// (:1564/:1599) through the landed A4E-1/A4E-2 twins, the wm_sample_info
// num column, and the injected-mv bookkeeping through the landed carrier.
// NRST_NEAR_GROUP = 4 (md_process.h:65-80 order); the :1540
// MIN(TOT_INTER_GROUP - 1, NRST_NEAR_GROUP) folds to 4.
void injectMvpCandidatesIi(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                           const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                           const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                           const std::uint8_t* refMvCount, bool allowBipred, bool nearCountCtrlEnabled,
                           std::uint8_t nearCount, std::uint8_t nearNearCount, std::uint8_t skipModeFlag,
                           std::int32_t skipRefIdx0, std::int32_t skipRefIdx1, bool losslessSegment,
                           bool doNearestNearest, bool doNearNear, CmpStore& cmpStore,
                           const InjCompCtrls& compCtrls, BlockSize bsize, const std::uint8_t* wmSampleInfoNum,
                           const InjNsCtrls& nsCtrls, InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                           const RefFilteringRes filtering, InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-6: inject_new_nearest_new_comb_candidates (mode_decision.c:1695-1908).
// ---------------------------------------------------------------------------

// inject_new_nearest_new_comb_candidates (:1695-1908). Walls threaded per
// the campaign pattern: the ref-type walk + the ref_mv_stack/ref_mv_count
// pair, ctx->sb_me_mv as the two list rows, me_results + the two offsets
// (the is_me_data_present gates are real through the landed MD1 twin), the
// new_nearest_near_comb_injection level, inter_comp_ctrls.
// do_nearest_near_new with the cmp_store reset (:1755-1756/:1801-1802/
// :1848-1849/:1893-1894), the nested inj_comp_modes through the landed
// A4E-1 twin, the NRST_NEW_NEAR_GROUP (= 3, md_process.h:65-80 order;
// the :1712 MIN folds to 3) pruning gates, and the injected-mv bookkeeping
// through the landed carrier.
void injectNewNearestNewCombCandidates(
    InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
    const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
    const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
    const std::uint8_t* refMvCount, const Mv* const sbMeMv[2], const MeSbResults* meResults,
    std::uint32_t meBlockOffset, std::uint32_t meCandOffset, std::uint8_t newNearestNearCombInjection,
    bool doNearestNearNew, CmpStore& cmpStore, const InjCompCtrls& compCtrls, BlockSize bsize,
    const RefPruningCtrls& pruning, const RefFilteringRes filtering, InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-7: inject_new_candidates (mode_decision.c:2517-2639).
// ---------------------------------------------------------------------------

// inject_new_candidates (:2517-2639). Walls threaded per the campaign
// pattern: me_results + the two offsets, ctx->cand_reduction_ctrls.
// reduce_unipred_candidates as the flag, allow_bipred, the
// is_intra_bordered x use_neighbouring_mode_ctrls.enabled conjunction as
// one flag (the landed A4M-11 flat form), the choose-best bundle (the call
// is real through the landed chooseBestAv1MvPred twin), the PA_ME_GROUP
// (= 0) pruning gates, inter_comp_ctrls.do_me with the cmp_store reset and
// the nested inj_comp_modes (:2627) through the landed A4E-1 twin, the
// nested inj_non_simple_modes (:2574) with the reference's own enable
// flags (ii=true, obmc=true, warp=true), the wm_sample_info num column,
// and the injected-mv bookkeeping through the landed carrier.
void injectNewCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                         std::uint32_t maxCanCount, const MeSbResults* meResults, std::uint32_t meBlockOffset,
                         std::uint32_t meCandOffset, bool reduceUnipredCandidates, bool allowBipred,
                         bool intraBorderedNeighbouring, const Mv* const sbMeMv[2],
                         const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                         const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                         const std::uint8_t* wmSampleInfoNum, bool doMe, CmpStore& cmpStore,
                         const InjCompCtrls& compCtrls, BlockSize bsize, const InjNsCtrls& nsCtrls,
                         InjNsWalls& nsWalls, const RefPruningCtrls& pruning, const RefFilteringRes filtering,
                         InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-8: the GM carries + inject_global_candidates (mode_decision.c
// :2641-2759).
// ---------------------------------------------------------------------------

// svt_aom_gm_get_motion_vector_enc (adaptive_mv_pred.c:983-1036).
// Module-boundary carry: the landed twin is l5 amvp.cpp:967 (l16_rdo cannot
// link l5_motion; the l7-l13 duplication precedent), with its helper chain
// (convert_to_trans_prec utility.h:217-223, block_center_x/y
// adaptive_mv_pred.c:973-981, integer_mv_precision inter_prediction.h
// :201-205, ROUND_POWER_OF_TWO_SIGNED). GM_TRANS_ONLY_PREC_DIFF = 13; the
// wmmat[0]/[1] swap under TRANSLATION is the documented AV1 spec bug the
// reference preserves (https://crbug.com/aomedia/3328).
Mv gmGetMotionVectorEncMd(const WmParamsMd& gm, std::int32_t allowHp, BlockSize bsize, std::int32_t miCol,
                          std::int32_t miRow, std::int32_t isInteger);

// inject_global_candidates (:2641-2759). Walls threaded per the campaign
// pattern: the ref-type walk, the pruning pair for the GLOBAL_GROUP (= 6)
// gates, ppcs->global_motion as the contiguous per-frame-type WmParamsMd
// array (indexed INTRA_FRAME..ALTREF_FRAME = 0..7), ppcs->gm_ctrls.
// skip_identity as the flag, frm_hdr->allow_high_precision_mv as the flag,
// the blk_org>>MI_SIZE_LOG2 pair as mi_row/mi_col, inter_comp_ctrls.
// do_global with the cmp_store reset and the nested inj_comp_modes (:2749)
// through the landed A4E-1 twin, the nested inj_non_simple_modes (:2693)
// with the reference's own enable flags (ii=true, obmc=false, warp=false),
// the wm_sample_info num column, and the injected-mv bookkeeping through
// the landed carrier. NOTE the :2704 bipred pruning exit is a RETURN, not
// a continue.
void injectGlobalCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                            std::uint32_t maxCanCount, const MvReferenceFrame* refFrameTypeArr,
                            std::uint32_t totRefFrameTypes, bool allowBipred, const WmParamsMd* globalMotion,
                            bool gmSkipIdentity, std::uint8_t allowHighPrecisionMv, BlockSize bsize,
                            std::uint32_t miRow, std::uint32_t miCol, bool doGlobal, CmpStore& cmpStore,
                            const InjCompCtrls& compCtrls, const std::uint8_t* wmSampleInfoNum,
                            const InjNsCtrls& nsCtrls, InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                            const RefFilteringRes filtering, InjectedMvCarrier& injected);

// ---------------------------------------------------------------------------
// A4E-9: the inter-injection DISPATCH drivers (mode_decision.c:2873-2957).
// ---------------------------------------------------------------------------

// The shared injector-call bundle: every landed injector the two drivers
// dispatch takes its walls flat; the drivers thread them once (the walls
// are the ctx/pcs fields the reference passes through). Each field cites
// the injector that consumes it.
struct InjInterDriver {
    std::uint32_t maxCanCount;                    // pcs->ppcs->max_can_count
    const MvReferenceFrame* refFrameTypeArr;      // ctx->ref_frame_type_arr
    std::uint32_t totRefFrameTypes;               // ctx->tot_ref_frame_types
    const CandidateMv (*refMvStack)[MAX_REF_MV_STACK_SIZE_MD];  // ctx->ref_mv_stack (mvp/comb)
    const std::uint8_t* refMvCount;               // blk_ptr->av1xd->ref_mv_count
    const Mv* const* sbMeMv;                      // ctx->sb_me_mv rows (new/comb/3x3)
    const MeSbResults* meResults;                 // ppcs->pa_me_data->me_results[sb]
    std::uint32_t meBlockOffset;                  // ctx->me_block_offset
    std::uint32_t meCandOffset;                   // ctx->me_cand_offset
    const ChooseBestMvCtx* chooseBest;            // the A4M-8 bundle (mvp/new)
    const std::uint8_t* wmSampleInfoNum;          // ctx->wm_sample_info[].num
    const std::uint8_t (*validPmeMv)[REFS_PER_FRAME_MV];   // ctx->valid_pme_mv
    const Mv (*bestPmeMv)[REFS_PER_FRAME_MV];     // ctx->best_pme_mv
    const std::uint32_t* const* postSubpelMeMvCost;  // ctx->post_subpel_me_mv_cost rows (bipred3x3)
    // control walls
    std::int32_t referenceMode;                   // frm_hdr->reference_mode (the allow_bipred fold)
    bool isIntraBordered;                         // ctx->is_intra_bordered (mvp/new gates)
    bool useNeighbouringEnabled;                  // use_neighbouring_mode_ctrls.enabled
    bool nearCountCtrlEnabled;                    // cand_reduction_ctrls (mvp)
    std::uint8_t nearCount, nearNearCount;
    std::uint8_t skipModeFlag;                    // frm_hdr->skip_mode_params (mvp)
    std::int32_t skipRefIdx0, skipRefIdx1;
    bool losslessSegment;                         // the lossless-segment fold (mvp)
    std::uint8_t lpd1MvpBestMeList;               // light-pd1 mvp gate
    std::uint8_t reduceUnipredCandidates;         // cand_reduction_ctrls (new)
    std::uint8_t newNearestNearCombInjection;     // ctx level (comb)
    bool doNearestNearest, doNearNear;            // inter_comp_ctrls (mvp)
    bool doNearestNearNew;                        // inter_comp_ctrls (comb)
    bool doMe, doGlobal, do3x3Bi, doPme;          // inter_comp_ctrls (new/global/3x3/pme)
    std::uint8_t unipred3x3Injection;             // ctx level (3x3)
    const Bipred3x3Ctrls* bipred3x3;              // bipred3x3_ctrls
    // the global-MV injector walls (A4E-8)
    const WmParamsMd* globalMotion;               // ppcs->global_motion
    bool gmSkipIdentity;                          // gm_ctrls.skip_identity
    std::uint8_t allowHighPrecisionMv;            // frm_hdr->allow_high_precision_mv
    std::uint32_t miRow, miCol;                   // blk_org >> MI_SIZE_LOG2
    // the injector ctx
    CmpStore* cmpStore;                           // ctx->cmp_store
    const InjCompCtrls* compCtrls;                // the inj_comp_modes wall set
    BlockSize bsize;                              // ctx->blk_geom->bsize
    const InjNsCtrls* nsCtrls;                    // the inj_non_simple_modes ctx
    InjNsWalls* nsWalls;                          // the refinement/search wall records
    const RefPruningCtrls* pruning;               // ctx->ref_pruning_ctrls
    const RefResults (*filtering)[2][4];          // ctx->ref_filtering_res
    InjectedMvCarrier* injected;                  // the injected-mv bookkeeping
    InjectorWallCalls* wallCalls;                 // the pme injector's wall counters
};

// inject_inter_candidates_light_pd1 (mode_decision.c:2873-2901). Walls
// threaded per the campaign pattern: frm_hdr->reference_mode +
// is_motion_mode_switchable as the flags, the bwidth/bheight pair as the
// bsize enum, svt_av1_count_overlappable_neighbors (md_process wall) as the
// called flag - its blk_ptr write stays parked, and the else branch's
// overlappable_neighbors = 0 is a REAL write to the nsCtrls carrier field
// (:2888); svt_aom_init_wm_samples (md_process wall) as the called flag.
// The dispatch calls are REAL through the landed A4M-10/A4M-11 twins, gated
// on new_nearest_injection (minus the intra-bordered conjunction) and
// inject_new_me.
void injectInterCandidatesLightPd1(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt,
                                   const InjInterDriver& d, bool newNearestInjection, bool injectNewMe,
                                   bool isMotionModeSwitchable, bool& countOverlappableCalled,
                                   bool& initWmSamplesCalled, InjNsCtrls& nsCtrls);

// svt_aom_inject_inter_candidates (mode_decision.c:2903-2957): the master
// dispatch over all seven landed injectors, with the OBMC precompute wall
// (svt_aom_precompute_obmc_data) as the called flag under the landed A4M-4
// gate (obmc enabled + refine_level 0 + obmc_motion_mode_allowed at
// situation 1).
void injectInterCandidates(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, const InjInterDriver& d,
                           bool newNearestInjection, bool newNearestNearCombInjection, bool injectNewMe,
                           bool globalMvInjection, bool injectNewPme, bool updatedEnablePme,
                           bool& precomputeObmcCalled, bool& initWmSamplesCalled,
                           const ObmcCtrlsCarrier& obmcCtrls, bool isMotionModeSwitchable,
                           std::int32_t forceIntegerMv, TransformationType gmTypeRf0, InjNsCtrls& nsCtrls);

// ---------------------------------------------------------------------------
// A4E-10: the palette injector + the elimination + the sframe reject
// (mode_decision.c:3404-3487, :3544-3562).
// ---------------------------------------------------------------------------

// RTC_INTER_PALETTE_RES_FLOOR (mode_decision.c:3401, FTR_RTC_INTER_PALETTE
// = 1, EbDebugMacros.h:37 - the guard is LIVE).
#define RTC_INTER_PALETTE_RES_FLOOR 4

// inject_palette_candidates (:3404-3476). Walls threaded per the campaign
// pattern: the search_palette_luma wall (mode_decision.c:3395 declaration;
// the search itself is the l13 palette wall) threads as its OUTPUTS - the
// palette-size array (ctx->palette_size_array_0) and the produced count;
// the palette_cand_array base pointer travels for the palette_info write
// (:3443); the lossless-segment fold, ind_uv_avail + the best_uv arrays,
// and frm_hdr->reduced_tx_set as the flat carriers (the landed RE4
// intra-injector form). The FTR_RTC_INTER_PALETTE guard is LIVE (= 1), so
// the :3405-3426 inter-frame residual floor is ported (md_me_dist /
// md_pme_dist, ~0 = absent).
void injectPaletteCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                             std::uint32_t maxCanCount, bool isInterSlice, std::uint32_t mdMeDist,
                             std::uint32_t mdPmeDist, BlockSize bsize, const std::uint8_t* paletteSizeArray0,
                             std::uint32_t totPaletteCands, const void* paletteCandArray, std::size_t paletteInfoStride,
                             bool indUvAvail,
                             const std::int32_t* bestUvMode, const std::int32_t* bestUvAngle,
                             bool isLosslessSegment, std::int32_t reducedTxSet);

// eliminate_candidate_based_on_pme_me_results (:3478-3487): the
// cand_elimination_ctrls.dc_only_th wall + the blk_geom dims + the two
// md dist walls (~0 = absent) thread as the flat carriers.
void eliminateCandidateBasedOnPmeMeResults(std::uint32_t mdMeDist, std::uint32_t mdPmeDist,
                                           std::uint32_t dcOnlyTh, BlockSize bsize, bool& dcCandOnlyFlag);

// reject_candidate_sframe (:3544-3562): the shift loop and the zero-count
// backup (the landed A4M-12 injectSframeBackupCandidate twin, a real call).
// NOTE the reference's shift reads cand[j+1] for j = count-1 - one PAST the
// last valid slot (within the real fast_cand_array); the port copies the
// same slot (the test array carries one extra poisoned slot).
std::uint32_t rejectCandidateSframe(InterInjectedCandidate* candArray, std::uint32_t candTotalCnt,
                                    const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                                    std::uint32_t maxCanCount,
                                    const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                    const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                    const std::uint8_t* wmSampleInfoNum);

// ---------------------------------------------------------------------------
// A4E-11: the stage-0 candidate generation drivers (mode_decision.c
// :3564-3632).
// ---------------------------------------------------------------------------

// generate_md_stage_0_cand_pd0 (:3564-3591). The inter injectors are REAL
// calls (the landed A4M-13 injectInterCandidatesPd0 twin + the A4E-10
// rejectCandidateSframe twin); the INTRA-family calls
// (inject_intra_candidates_pd0 :3571, inject_zz_backup_candidate :3581)
// thread as WALL CALLS with their candidate-count production - the landed
// RE4 twins write the InjectedCandidate carrier, whose layout differs from
// the InterInjectedCandidate this driver runs on (the carrier mismatch is
// named; the call sites are pinned and the production counts are the
// walls' observable outputs: the pd0 intra injector produces exactly 1 on
// its empty array; the zz backup produces 1 iff the corrupted-mv gate
// passes). sframe_ref_pruned threads as the flag.
std::int32_t generateMdStage0CandPd0(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCount,
                                     std::uint32_t maxCanCount, bool isInterSlice, bool enableIntra,
                                     std::uint32_t sqSize, const MeSbResultsPd0* meResults,
                                     std::uint32_t meBlockOffset, std::uint32_t meCandOffset,
                                     std::uint8_t maxRefs, std::uint8_t maxL0, Pd0Level pd0Level, BlockSize pd0Bsize,
                                     std::int32_t referenceMode, bool zzBackupWallInjects,
                                     bool sframeRefPruned, const MvReferenceFrame* refFrameTypeArr,
                                     std::uint32_t totRefFrameTypes,
                                     const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                     const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                     const std::uint8_t* wmSampleInfoNum);

// generate_md_stage_0_cand_light_pd1 (:3596-3632). The light-pd1 inter
// driver (A4E-9) is a REAL call; is_dc_only_safe (the landed A4M-7 twin)
// and the dc-elimination fold are REAL; the intra injector
// (inject_intra_candidates :3618) and the zz backup (:3624) thread as wall
// calls with their production counts (the same carrier-mismatch note);
// the injected_mv_count reset (:3601) and inject_new_me = 1 (:3602) write
// the carrier fields.
void generateMdStage0CandLightPd1(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCount,
                                  std::uint32_t maxCanCount, bool isInterSlice, bool enableIntra,
                                  std::uint32_t sqSize, InjectedMvCarrier& injected, const InjInterDriver& d,
                                  bool newNearestInjection, bool isMotionModeSwitchable,
                                  bool& countOverlappableCalled, bool& initWmSamplesCalled, InjNsCtrls& nsCtrls,
                                  bool intraModeEndIsDc, const DcOnlyCarrier& dcCarrier, bool candElimEnabled,
                                  std::uint32_t mdMeDist, std::uint32_t dcOnlyTh, std::uint32_t intraWallCount,
                                  bool zzBackupWallInjects, bool sframeRefPruned, bool& intraWallDcOnly);

// ---------------------------------------------------------------------------
// A4E-12: generate_md_stage_0_cand + the classification walk (mode_decision
// .c:3634-3745).
// ---------------------------------------------------------------------------

// kCandClassTotal (mode_config.h:1719, definitions.h:772).
constexpr int kCandClassTotalInj = 5;

// the classification walk (:3707-3743), pure over the carrier: the intra
// candidates split CAND_CLASS_0 (plain) / 3 (palette) / 4 (intrabc) by
// palette_info/palette_size[0]/use_intrabc; the inter candidates split
// CAND_CLASS_2 (NEWMV/NEW_NEWMV or the merge fold) / 1; md_stage_0_count
// accumulates per class (the memset is the walk's prologue).
void classifyStage0Candidates(InterInjectedCandidate* candArray, std::uint32_t candTotalCnt,
                              std::uint32_t mdStage0Count[kCandClassTotalInj], bool mergeInterCands);

// generate_md_stage_0_cand (:3634-3745). The inter dispatch (A4E-9), the
// dc-elimination fold (A4E-10), the palette injector (A4E-10), the sframe
// reject (A4E-10) and the classification walk are REAL calls; the intra /
// filter-intra / intrabc injector calls (:3651/:3654/:3687) and the zz
// backup (:3698) thread as wall calls with their production counts (the
// carrier-mismatch note from A4E-11); the PC_TREE gating wall
// (:3671-3684) threads as the pcTreeGatePass flag; the :3659-3664
// eval_intrabc fold (candidate count grew across the palette call) is
// REAL and threads as the evalIntrabcOut flag; the merge_inter_cands
// derivation (:3709-3714) is REAL. The :3640-3642 resets land on the
// carrier fields.
std::int32_t generateMdStage0Cand(
    InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCount, std::uint32_t maxCanCount,
    InjectedMvCarrier& injected, const InjInterDriver& d, bool newNearestInjection,
    bool newNearestNearCombInjection, bool injectNewMe, bool globalMvInjection, bool injectNewPme,
    bool updatedEnablePme, bool& precomputeObmcCalled, bool& initWmSamplesCalled,
    const ObmcCtrlsCarrier& obmcCtrls, bool isMotionModeSwitchable, std::int32_t forceIntegerMv,
    TransformationType gmTypeRf0, InjNsCtrls& nsCtrls, bool isInterSlice, bool enableIntra,
    bool intraModeEndIsDc, const DcOnlyCarrier& dcCarrier, bool candElimEnabled, std::uint32_t mdMeDist,
    std::uint32_t mdPmeDist, std::uint32_t dcOnlyTh, std::uint32_t intraWallCount, bool& intraWallDcOnly,
    bool filterIntraEnabled, bool filterIntraAllowed, std::uint32_t filterIntraWallCount, bool allowPalette,
    std::uint32_t paletteWallCount, bool& evalIntrabcOut, bool mdAllowIntrabc, bool paletteHint,
    bool pcTreeGatePass, std::uint32_t intrabcWallCount, bool zzBackupWallInjects, bool sframeRefPruned,
    std::uint32_t mdStage0Count[kCandClassTotalInj], std::uint8_t mergeInterCandsMult, std::int32_t qp,
    std::uint32_t sqSize, bool paletteIndUvAvail, const std::int32_t* paletteBestUvMode,
    const std::int32_t* paletteBestUvAngle, const std::uint8_t* paletteSizeArray0,
    const void* paletteCandArray, std::size_t paletteStride, std::int32_t reducedTxSet);

// ---------------------------------------------------------------------------
// A4E-13: the md_config_process.c pure config derivations + the MV-rate
// fill (md_config_process.c:183-213, :383-398, :623-681 +
// md_rate_estimation.c:449-479).
// ---------------------------------------------------------------------------

// QINDEX_RANGE (definitions.h; the landed quantizer surface uses 256).
constexpr int kQindexRangeMd = 256;

// aom_get_qmlevel (md_config_process.c:183-186, verbatim).
std::int32_t aomGetQmlevel(std::int32_t qindex, std::int32_t first, std::int32_t last);

// svt_av1_still_get_qmlevel (:189-213, verbatim): the degree-7 polynomial
// over the still-image coefficients, round-half-away at (int), CLIP3.
std::int32_t stillGetQmlevel(std::int32_t qindex, std::int32_t min, std::int32_t max);

// InputCoeffLvl (definitions.h:262-268, verbatim order).
enum InputCoeffLvlMd {
    VLOW_LVL_MD = 0,
    LOW_LVL_MD,
    NORMAL_LVL_MD,
    HIGH_LVL_MD,
    INVALID_LVL_MD = ~0,
};

// derive_intra_coeff_level (:623-652): the complexity fold
// pic_avg_variance / MAX(1, qp) against the COEFF_LVL_INTRA_TH_* ladder
// (definitions.h:254-256) with the resolution-scaled arms (:630-642).
InputCoeffLvlMd deriveIntraCoeffLevel(std::uint64_t picAvgVariance, std::int32_t qp,
                                      ResolutionRange inputResolution);

// derive_inter_coeff_level (:654-681): the same fold over norm_me_dist
// against the COEFF_LVL_INTER_TH_* ladder (definitions.h:258-260).
InputCoeffLvlMd deriveInterCoeffLevel(std::uint64_t normMeDist, std::int32_t qp,
                                      ResolutionRange inputResolution);

// OrderHintInfo (av1_structs.h:79-96): the two fields get_relative_dist
// reads (the landed l5 amvp.h:314-320 twin, module-boundary duplication).
struct OrderHintInfoMd {
    std::uint8_t enableOrderHint;
    std::uint8_t enableJntComp;
    std::uint8_t enableRefFrameMvs;
    std::uint8_t orderHintBits;
};

// get_relative_dist (md_config_process.c:383-398, verbatim; the landed twin
// is l5 amvp.cpp getRelativeDist).
std::int32_t getRelativeDistMd(const OrderHintInfoMd* oh, std::int32_t a, std::int32_t b);

// The MV-rate context fields svt_aom_estimate_mv_rate fills
// (md_rate_estimation.c:449-479; the MdRateEstimationContext's MV family -
// the landed rate_est.h context parks it, so the fill threads as the
// carrier).
struct NmvRateCtx {
    std::int32_t nmvVecCost[MV_JOINTS];       // :451/:466 out
    std::int32_t nmvCosts[2][MV_VALS];        // :452/:461-462 out
    std::int32_t nmvCostsHp[2][MV_VALS];      // :463-464 out
    std::int32_t* nmvCostStack[2];            // :453-454/:470-473 out
    std::int32_t dvCost[2][MV_VALS];          // :476 out
    std::int32_t dvJointCost[MV_JOINTS];      // :477 out
};

// svt_aom_estimate_mv_rate (md_rate_estimation.c:449-479, verbatim over the
// carrier): approx_inter_rate zeroes the tables and points the stack at
// nmv_costs; else the landed buildNmvCostTable twin fills from the fc
// nmvc/ndvc contexts (allow_intrabc gates the dv fill). allow_high_
// precision_mv selects the hp pair.
void estimateMvRate(NmvRateCtx* ctx, bool approxInterRate, bool allowHighPrecisionMv, bool allowIntrabc,
                    const NmvContext* nmvc, const NmvContext* ndvc);

// P2-6: md_config_process.c:297-331 init_frame_rate_tables - the frame-start
// rate-table derivation. The reference body (a) selects pcs->md_frame_context
// (copy the primary-ref object's frame_context, else svt_av1_default_coef_probs
// + svt_aom_init_mode_probs) and (b) derives the three rate tables:
// svt_aom_estimate_syntax_rate(..., pcs->slice_type == I_SLICE, ...),
// svt_aom_estimate_mv_rate(pcs, md_rate_est_ctx, &pcs->md_frame_context), and
// under (pcs->rdoq_level || pcs->rate_est_level)
// svt_aom_estimate_coefficients_rate. In the port the FRAME_CONTEXT is split
// across the l7 frame-context owners (EcFrameContext + InterFc; the default
// init is l7's initDefaultEcFrameContext / initDefaultInterFrameContext) and
// the l16 cdf carries, so the selection arm (a) belongs to the l6 frame-
// context owner and the caller passes the selected cdf carries in; the
// derivation tail (b) is ported verbatim here over the landed estimators. The
// reference's md_rate_est_ctx nmv/dv family is the landed NmvRateCtx carrier,
// so the MV-rate output goes to mvRate (the CDF inputs are its nmvc/ndvc).
struct FrameRateTableIn {
    bool isISlice;                        // pcs->slice_type == I_SLICE
    std::uint8_t filterIntraLevel;        // ppcs->scs->seq_header.filter_intra_level
    std::uint8_t allowScreenContentTools; // ppcs->frm_hdr.allow_screen_content_tools
    std::uint8_t enableRestoration;       // ppcs->enable_restoration
    std::uint8_t allowIntrabc;            // ppcs->frm_hdr.allow_intrabc
    bool approxInterRate;                 // pcs->approx_inter_rate
    bool allowHighPrecisionMv;            // ppcs->frm_hdr.allow_high_precision_mv
    bool estimateCoefficients;            // pcs->rdoq_level || pcs->rate_est_level
};
void initFrameRateTables(const FrameRateTableIn& in, MdRateEstimationContext* me, const FcSyntaxCdfs* fc,
                         const FcTokenCdfs* token, NmvRateCtx* mvRate, const NmvContext* nmvc,
                         const NmvContext* ndvc);

}  // namespace l16_rdo
