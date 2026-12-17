#pragma once

// P2-2/P2-3/P2-4: the mcomp.c subpel search surface (the check_better family,
// the two subpel trees) and the av1me.c OBMC subpel tree, ported 1:1 from
// third_party/SVT-AV1/Source/Lib/Codec/{mcomp.c,av1me.c}.
//
// Oracle: G4c/G4d goldens (tools/golden_gen/expected_p2search.txt, produced by
// the COMPILED SVT bodies in main_p2search.c) replayed by
// src/l5_motion/tests/test_p2search_golden.cpp and, through the real l6
// binding, src/l6_pipeline/tests/test_md_subpel_tree.cpp.
//
// Struct-free threading (the A3M precedent): the reference's MacroBlockD xd
// and AV1Common cm are never dereferenced by the ported arithmetic - the only
// consumer was the upsampled predictor, which arrives as the injected
// SubpelVarParams::upsampledPredFn (l12 owns the real predictor). Everything
// else (variance dispatch, cost tables, var params) travels in the landed
// MvCostParam / SubpelVarParams carriers; the trees take the reference's
// SUBPEL_MOTION_SEARCH_PARAMS as SubpelTreeParams.

#include <cstdint>

#include "motion_search.h"

namespace motion {

// ---------------------------------------------------------------------------
// P2-2: the mcomp.c subpel helpers (mcomp.c:112-595).
// ---------------------------------------------------------------------------

// mcomp.c:112-152 svt_upsampled_pref_error: runs the injected upsampled
// predictor for this_mv and scores it with vfp->vf (pred w x h vs src).
int upsampledPrefError(const Mv* thisMv, const SubpelVarParams& varParams, std::uint32_t* sse);

// mcomp.c:176-215 svt_check_better_fast: mv cost + bilinear estimated error
// (svf) or, when is_scaled, the upsampled prediction error (vf); the bias_fp
// weight applies only against a fullpel best_mv; MV_COST_OPT early-exits on
// bestcost > besterr * early_exit_th / 1000. Mv* is better when
// (cost * weight) / 100 < *besterr (strict).
std::uint32_t checkBetterFast(const Mv* thisMv, Mv* bestMv, const SubpelMvLimits* mvLimits,
                              const SubpelVarParams& varParams, const MvCostParam* mvCostParams,
                              std::uint32_t* besterr, std::uint32_t* sse1, int* distortion, int* hasBetterMv,
                              int isScaled);

// mcomp.c:219-246 svt_check_better: the accurate form (always the upsampled
// prediction + vf), same strict update rule; is_better |= 1 on update.
std::uint32_t checkBetter(const Mv* thisMv, Mv* bestMv, const SubpelMvLimits* mvLimits,
                          const SubpelVarParams& varParams, const MvCostParam* mvCostParams,
                          std::uint32_t* besterr, std::uint32_t* sse1, int* distortion, int* isBetter);

// mcomp.c:256-284 svt_first_level_check: four cardinal checks + the best
// diagonal check; returns the diagonal step chosen by getBestDiagStep.
Mv firstLevelCheck(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                   const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                   std::uint32_t* sse1, int* distortion);

// mcomp.c:289-348 svt_second_level_check_v2: the row/col bias re-check around
// the best mv (with the diagonal follow-up only if one of them improved).
void secondLevelCheckV2(const Mv thisMv, Mv diagStep, Mv* bestMv, const SubpelMvLimits* mvLimits,
                        const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                        std::uint32_t* sse1, int* distortion, int isScaled);

// mcomp.c:351-359 svt_upsampled_setup_center_error: the fullpel center cost
// (vf + mv cost; *distortion receives the vf error).
std::uint32_t upsampledSetupCenterError(const Mv* bestMv, const SubpelVarParams& varParams,
                                        const MvCostParam* mvCostParams, std::uint32_t* distortion);

// mcomp.c:364-418 first_level_check_fast: the fast (bilinear) cardinal +
// conditional diagonal checks; returns the diagonal step.
Mv firstLevelCheckFast(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                       const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                       std::uint32_t orgerr, std::uint32_t* sse1, int* distortion, int isScaled);

// mcomp.c:422-554 second_level_check_fast: the fast chess-pattern follow-up
// (diagonal move, x-only move, y-only move, or no move).
void secondLevelCheckFast(const Mv thisMv, const Mv diagStep, Mv* bestMv, int hstep,
                          const SubpelMvLimits* mvLimits, const SubpelVarParams& varParams,
                          const MvCostParam* mvCostParams, std::uint32_t* besterr, std::uint32_t* sse1,
                          int* distortion, int isScaled);

// mcomp.c:559-595 two_level_checks_fast: first_level_check_fast followed by
// second_level_check_fast only when the error improved below orgerr and
// iters > 1.
void twoLevelChecksFast(const Mv thisMv, Mv* bestMv, int hstep, const SubpelMvLimits* mvLimits,
                        const SubpelVarParams& varParams, const MvCostParam* mvCostParams, std::uint32_t* besterr,
                        std::uint32_t orgerr, std::uint32_t* sse1, int* distortion, int iters, int isScaled);

// ---------------------------------------------------------------------------
// P2-3: the two mcomp.c subpel trees (mcomp.c:599-770).
// ---------------------------------------------------------------------------

// The consumed ModeDecisionContext window (md_process.h:1129-1171) for the
// ictx side effects: the fp_me_dist write when search_stage == SPEL_ME, and
// the non-pruned tree's mvp-skip arm (pd_pass == PD_PASS_1 && mvp_th).
struct SubpelTreeCtx {
    std::uint32_t fpMeDist[2][4];      // ctx->fp_me_dist
    std::uint16_t bestFpMvpIdx[2][4];  // ctx->best_fp_mvp_idx
    std::uint32_t bestFpMvpDist[2][4]; // ctx->best_fp_mvp_dist
    Mv            mvpArray[2][4][4];   // ctx->mvp_array
    std::uint8_t  pdPass;              // ctx->pd_pass (0 PD_PASS_0, 1 PD_PASS_1)
    std::uint8_t  mvpTh;               // ctx->md_subpel_me_ctrls.mvp_th
    int           hpMvTh;              // ctx->md_subpel_me_ctrls.hp_mv_th
};

// The reference's SUBPEL_MOTION_SEARCH_PARAMS window (mcomp.h:87-105).
struct SubpelTreeParams {
    int            allowHp;
    int            forcedStop;         // SUBPEL_FORCE_STOP
    int            itersPerStep;
    int            predVarianceTh;
    int            absThMult;
    int            roundDevTh;
    int            skipDiagRefinement;
    int            searchStage;        // 0 SPEL_ME, 1 SPEL_PME
    int            listIdx;
    int            refIdx;
    SubpelMvLimits mvLimits;
    MvCostParam    mvCostParams;
    SubpelVarParams varParams;
};

// mcomp.c:599-681 svt_av1_find_best_sub_pixel_tree_pruned: the pruned tree
// (fast two-level checks; skip_diag_refinement / round_dev_th early exits).
// ictx may be null; when non-null and searchStage == SPEL_ME it records
// fpMeDist[listIdx][refIdx]. Returns the best error (int, as the reference).
int findBestSubPixelTreePruned(SubpelTreeCtx* ictx, const SubpelTreeParams* msParams, Mv startMv, Mv* bestMv,
                               int* distortion, std::uint32_t* sse1, amvp::BlockSize bsize);

// mcomp.c:683-770 svt_av1_find_best_sub_pixel_tree: the unpruned tree
// (accurate first/second-level checks; the mvp-skip arm on ictx).
int findBestSubPixelTree(SubpelTreeCtx* ictx, const SubpelTreeParams* msParams, Mv startMv, Mv* bestMv,
                         int* distortion, std::uint32_t* sse1, amvp::BlockSize bsize);

}  // namespace motion
