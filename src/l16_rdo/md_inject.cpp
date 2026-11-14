// l16_rdo A4E - the mode_decision.c injection-remainder surface.
// GREEN step lands per nano-slice; see md_inject.h for the span map. Every
// body is a verbatim transcription of its cited reference span with the
// ModeDecisionContext/pcs walls threaded as carrier structs.
#include "md_inject.h"

#include <cstdlib>

namespace l16_rdo {

namespace {

// INC_MD_CAND_CNT (mode_decision.c:61-68): increments cnt only when
// cnt + 1 < max_can_count; else SVT_ERROR (the count is not incremented; the
// port's deviation: no console print). The landed file-local twins
// (rate_est.cpp incMdCandCnt, md_slices2.cpp incMdCandCntA4m) are not
// exported (the l7-l13 duplication precedent).
inline void incMdCandCntA4e(std::uint32_t& cnt, std::uint32_t maxCanCount) {
    if (cnt + 1 < maxCanCount) {
        cnt++;
    }
}

// The packed-Mv unpackers (mv.h:42-49, x low / y high) - the rate_est.cpp
// mvX/mvY file-local twins, duplicated (the l7-l13 precedent).
inline std::int32_t mvX(std::int32_t packed) {
    return (std::int16_t)(packed & 0xffff);
}
inline std::int32_t mvY(std::int32_t packed) {
    return (std::int16_t)((unsigned)packed >> 16);
}

}  // namespace

// ---------------------------------------------------------------------------
// A4E-2: warped_motion_mode_allowed (mode_decision.c:222-226) +
// inj_non_simple_modes (:892-1004).
// ---------------------------------------------------------------------------

// warped_motion_mode_allowed (:222-226, verbatim; the walls thread as the
// two flags + the neighbour count; has_overlappable_candidates is
// adaptive_mv_pred.h:47-49, neighbours != 0).
bool warpedMotionModeAllowed(bool allowWarpedMotion, std::uint32_t overlappableNeighbors, BlockSize bsize,
                             std::uint8_t wmEnabled) {
    return allowWarpedMotion && (overlappableNeighbors != 0) &&
        (blockSizeWide[bsize] >= 8) && (blockSizeHigh[bsize] >= 8) && wmEnabled;
}

// inj_non_simple_modes (:892-1004, verbatim over the carriers; the three
// picture-buffer walls thread per the InjNsWalls contract in md_inject.h).
void injNonSimpleModes(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                       bool enableIi, bool enableWm, bool enableObmc, const InjNsCtrls& ctrls,
                       const RefPruningCtrls& pruning, const RefFilteringRes filtering, InjNsWalls& walls) {
    // index of simple translation candidate (to be used to copy cand info for
    // other modes); assumes the simple trans cand is the previously injected
    // candidate (:894-897)
    const std::uint32_t simpleTransCandIdx = *candTotCnt - 1;
    const InterInjectedCandidate simpleTransCand = candArray[simpleTransCandIdx];

    // The candidate count to be used to track number of inj cands, and the
    // index of fast_cand_array for new candidates (:900)
    std::uint32_t candCount = *candTotCnt;

    const std::uint8_t listIdx = getListIdx((MvReferenceFrame)simpleTransCand.refFrame[0]);   // :903
    const std::uint8_t refIdx = getRefFrameIdx((MvReferenceFrame)simpleTransCand.refFrame[0]); // :904

    // INJECT INTER-INTRA (:906-935)
    const std::int32_t simpleRf[2] = {simpleTransCand.refFrame[0], simpleTransCand.refFrame[1]};
    const bool isIiAllowed =
        isValidUnipredRef(pruning, filtering, kInterIntraGroupInj, listIdx, refIdx) &&
        isInterintraAllowed(ctrls.iiEnabled, ctrls.interIntraCfg, ctrls.bsize,
                            (PredictionMode)simpleTransCand.mode, simpleRf);
    if (enableIi && isIiAllowed) {
        InterInjectedCandidate* cand = &candArray[candCount];  // :913
        *cand = simpleTransCand;                               // :914
        walls.iiSearchCalled = true;                           // :916 the wall (writes parked)
        cand->isInterintraUsed = 1;                            // :917
        cand->refFrame[1] = INTRA_FRAME_MV;                    // :918
        const std::int32_t iiMode = cand->interintraMode;      // :919 (the wall's write)
        incMdCandCntA4e(candCount, maxCanCount);               // :920
        // if ii_wedge_mode is 1, then inject wedge/non-wedge as separate
        // candidates; OW, only inject the best (above) (:922-924)
        const std::uint8_t iiWedgeMode =
            ctrls.shape == PART_N_MD ? ctrls.wedgeModeSq : ctrls.wedgeModeNsq;
        if (iiWedgeMode == 1) {  // :925
            cand = &candArray[candCount];  // :926
            *cand = simpleTransCand;       // :927
            cand->isInterintraUsed = 1;    // :929
            cand->refFrame[1] = INTRA_FRAME_MV;   // :930
            cand->interintraMode = iiMode;        // :931
            cand->useWedgeInterintra = 0;         // :932
            incMdCandCntA4e(candCount, maxCanCount);  // :933
        }
    }

    // INJECT WARP (:937-970; CONFIG_ENABLE_OBMC = 1 under the pinned build)
    const bool isWarpAllowed =
        warpedMotionModeAllowed(ctrls.allowWarpedMotion, ctrls.overlappableNeighbors, ctrls.bsize,
                                ctrls.wmEnabled) &&
        isValidUnipredRef(pruning, filtering, kWarpGroupInj, listIdx, refIdx);  // :939-940
    if (enableWm && isWarpAllowed) {  // :941
        InterInjectedCandidate* cand = &candArray[candCount];  // :942
        *cand = simpleTransCand;                               // :943
        cand->isInterintraUsed = 0;                            // :945
        cand->motionMode = WARPED_CAUSAL;                      // :946
        cand->wmTypeL0 = AFFINE_TT;                            // :947
        std::uint8_t motionModeValid = 1;                      // :949
        if (cand->mode == NEWMV_PM && ctrls.wmRefineIters && ctrls.wmRefineLevel == 0) {  // :950
            // Perform refinement; if refinement is off, then MV is valid,
            // since it's been checked above (:951)
            motionModeValid = walls.wmRefineValid;             // :952 the wall
        }
        if (motionModeValid) {                                 // :955
            motionModeValid = walls.wmParamsValid;             // :956 the wall
        }
        if (motionModeValid) {                                 // :967
            incMdCandCntA4e(candCount, maxCanCount);           // :968
        }
    }

    // INJECT OBMC (:972-997)
    const bool isObmcAllowed =
        isValidUnipredRef(pruning, filtering, kObmcGroupInj, listIdx, refIdx) &&  // :973
        (obmcMotionModeAllowed(
             ObmcCtrlsCarrier{ctrls.obmcEnabled, ctrls.obmcMaxBlkSize, ctrls.obmcTransFaceOff},
             ctrls.isMotionModeSwitchable, ctrls.forceIntegerMv, ctrls.gmTypeRf0,
             ctrls.overlappableNeighbors, ctrls.bsize, 0,
             (MvReferenceFrame)simpleTransCand.refFrame[1],
             (PredictionMode)simpleTransCand.mode) == OBMC_CAUSAL);  // :974-980
    if (enableObmc && isObmcAllowed) {  // :981
        InterInjectedCandidate* cand = &candArray[candCount];  // :982
        *cand = simpleTransCand;                               // :983
        cand->isInterintraUsed = 0;                            // :985
        cand->motionMode = OBMC_CAUSAL;                        // :986
        std::uint8_t motionModeValid = 1;                      // :988
        if (cand->mode == NEWMV_PM && ctrls.obmcRefineLevel == 0) {  // :989
            motionModeValid = walls.obmcRefineValid;           // :991 the wall
        }
        if (motionModeValid) {                                 // :994
            incMdCandCntA4e(candCount, maxCanCount);           // :995
        }
    }

    *candTotCnt = candCount;  // :1003
}

// ---------------------------------------------------------------------------
// A4E-1: inj_comp_modes (mode_decision.c:1056-1119, verbatim over the
// carriers).
// ---------------------------------------------------------------------------

// to_av1_compound_lut lives in md_slices2.cpp (A4M-3, file-local); the
// determineCompoundMode twin IS the consumer, so the injection only maps the
// candidate fields onto the A4M-3 carrier and back.
void injCompModes(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                  const InjCompCtrls& ctrls, BlockSize bsize, const RefPruningCtrls& pruning,
                  const RefFilteringRes filtering) {
    // index of MD_COMP_AVG candidate (to be used to copy cand info for other
    // modes); assumes the avg cand is the previously injected candidate
    // (mode_decision.c:1064-1067)
    const std::uint32_t avgCandIdx = *candTotCnt - 1;

    // Get allowable compound types based on settings and block size (:1070)
    const std::int32_t totCompTypes = getTotCompTypesBsize(ctrls.totCompTypes, bsize);
    if (totCompTypes == MD_COMP_DIST) {  // :1071-1073
        return;
    }

    // Distortion-based ref pruning for compound types (:1076-1082)
    const InterInjectedCandidate& avg = candArray[avgCandIdx];
    const std::uint8_t refIdx0 = getRefFrameIdx((MvReferenceFrame)avg.refFrame[0]);
    const std::uint8_t refIdx1 = getRefFrameIdx((MvReferenceFrame)avg.refFrame[1]);
    const std::uint8_t listIdx0 = getListIdx((MvReferenceFrame)avg.refFrame[0]);
    const std::uint8_t listIdx1 = getListIdx((MvReferenceFrame)avg.refFrame[1]);
    if (!isValidBipredRef(pruning, filtering, kInterCompGroupInj, listIdx0, refIdx0, listIdx1, refIdx1)) {
        return;
    }

    // Skip compound on neighbour info (:1085-1087)
    const MvReferenceFrame avgRf[2] = {(MvReferenceFrame)avg.refFrame[0], (MvReferenceFrame)avg.refFrame[1]};
    if (skipCompoundOnRefTypes(ctrls.skipOnRefInfo, ctrls.xd, avgRf)) {
        return;
    }

    // Skip compound on MV length (:1090-1096)
    if (ctrls.maxMvLength) {
        const std::uint16_t maxMvLength = ctrls.maxMvLength;
        if (std::abs(mvX(avg.mv[0])) > maxMvLength || std::abs(mvY(avg.mv[0])) > maxMvLength ||
            std::abs(mvX(avg.mv[1])) > maxMvLength || std::abs(mvY(avg.mv[1])) > maxMvLength) {
            return;
        }
    }

    // If compound modes are to be tested for this block, generate the buffers
    // that will be used in the DIFF/WEDGE search (:1097-1103). Even if
    // DIFF/WEDGE are not used, still call the function because it is needed
    // for pred0_to_pred1_mult to work. The svt_aom_calc_pred_masked_compound
    // wall threads as the error flag.
    if (totCompTypes > MD_COMP_DIST) {
        if (ctrls.maskedCompoundError) {
            return;
        }
    }

    // The candidate count to be used to track number of inj cands, and the
    // index of fast_cand_array for new candidates (:1106)
    std::uint32_t candCount = *candTotCnt;
    for (std::int32_t curType = MD_COMP_DIST; curType < totCompTypes; curType++) {  // :1107
        if (ctrls.noSymDist && curType == MD_COMP_DIST && refIdx0 == 0 && refIdx1 == 0) {  // :1108-1110
            continue;
        }
        InterInjectedCandidate* cand = &candArray[candCount];  // :1111
        *cand = candArray[avgCandIdx];                         // :1112 the full-candidate copy
        cand->skipModeAllowed = false;                         // :1113
        // determine_compound_mode(pcs, ctx, cand, cur_type) (:1114) over the
        // landed A4M-3 twin: the candidate's compound fields map onto the
        // carrier and back.
        CompoundModeCarrier blockMi;
        blockMi.interinterCompType = (CompoundType)cand->compoundType;
        blockMi.compGroupIdx = cand->compGroupIdx;
        blockMi.compoundIdx = cand->compoundIdx;
        blockMi.maskType = cand->maskType;
        blockMi.searchDiffWedgeCalled = false;
        determineCompoundMode(&blockMi, (MdCompType)curType);
        cand->compoundType = blockMi.interinterCompType;
        cand->compGroupIdx = blockMi.compGroupIdx;
        cand->compoundIdx = blockMi.compoundIdx;
        cand->maskType = blockMi.maskType;
        incMdCandCntA4e(candCount, maxCanCount);  // :1115
    }
    *candTotCnt = candCount;  // :1117
}

}  // namespace l16_rdo
