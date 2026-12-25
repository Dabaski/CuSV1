// l16_rdo A4E - the mode_decision.c injection-remainder surface.
// GREEN step lands per nano-slice; see md_inject.h for the span map. Every
// body is a verbatim transcription of its cited reference span with the
// ModeDecisionContext/pcs walls threaded as carrier structs.
#include "md_inject.h"

#include <cstdlib>
#include <cstring>
#include <cmath>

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
        walls.iiSearchCalled = true;                           // :916 recorded
        if (walls.drivers.interIntraSearch) {                  // :916 the real driver
            walls.drivers.interIntraSearch(cand, walls.drivers.ctxt);
        }
        cand->isInterintraUsed = 1;                            // :917
        cand->refFrame[1] = INTRA_FRAME_MV;                    // :918
        const std::int32_t iiMode = cand->interintraMode;      // :919 (the driver's write)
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
        cand->wmParamsL0.wmtype = AFFINE_TT;                   // :947
        std::uint8_t motionModeValid = 1;                      // :949
        if (cand->mode == NEWMV_PM && ctrls.wmRefineIters && ctrls.wmRefineLevel == 0) {  // :950
            // Perform refinement; if refinement is off, then MV is valid,
            // since it's been checked above (:951)
            if (walls.drivers.wmMotionRefinement) {            // :952 the real driver
                motionModeValid = walls.drivers.wmMotionRefinement(cand, walls.drivers.ctxt);
                walls.wmRefineValid = motionModeValid;
            } else {
                motionModeValid = walls.wmRefineValid;         // :952 legacy stub
            }
        }
        if (motionModeValid) {                                 // :955
            if (walls.drivers.warpedMotionParameters) {        // :956 the real driver
                motionModeValid = walls.drivers.warpedMotionParameters(cand, walls.drivers.ctxt);
                walls.wmParamsValid = motionModeValid;
            } else {
                motionModeValid = walls.wmParamsValid;         // :956 legacy stub
            }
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
            if (walls.drivers.obmcMotionRefinement) {          // :991 the real driver
                motionModeValid = walls.drivers.obmcMotionRefinement(cand, walls.drivers.ctxt);
                walls.obmcRefineValid = motionModeValid;
            } else {
                motionModeValid = walls.obmcRefineValid;       // :991 legacy stub
            }
        }
        if (motionModeValid) {                                 // :994
            incMdCandCntA4e(candCount, maxCanCount);           // :995
        }
    }

    *candTotCnt = candCount;  // :1003
}

// ---------------------------------------------------------------------------
// A4E-3: the 3x3 tables (mode_decision.c:843-845) +
// unipred_3x3_candidates_injection (:1121-1200).
// ---------------------------------------------------------------------------

// BIPRED_3x3_REFINMENT_POSITIONS tables (:843-845, verbatim).
const std::int8_t allowRefinementFlag[BIPRED_3X3_REFINMENT_POSITIONS] = {1, 0, 1, 0, 1, 0, 1, 0};
const std::int8_t bipred3x3XPos[BIPRED_3X3_REFINMENT_POSITIONS] = {-1, -1, 0, 1, 1, 1, 0, -1};
const std::int8_t bipred3x3YPos[BIPRED_3X3_REFINMENT_POSITIONS] = {0, 1, 1, 1, 0, -1, -1, -1};

// unipred_3x3_candidates_injection (:1121-1200, verbatim over the carriers).
void unipred3x3CandidatesInjection(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                                   std::uint32_t maxCanCount, const MeSbResults* meResults,
                                   std::uint32_t meBlockOffset, std::uint32_t meCandOffset,
                                   std::uint8_t allowHighPrecisionMv, const Mv* const sbMeMv[2],
                                   std::uint8_t unipred3x3Injection,
                                   const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                   const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                   const std::uint8_t* wmSampleInfoNum, const InjNsCtrls& nsCtrls,
                                   InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                                   const RefFilteringRes filtering, InjectedMvCarrier& injected) {
    std::uint32_t candTotalCnt = (*candidateTotalCnt);  // :1123
    // (8 Best_L0 neighbors)
    const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];         // :1126
    const MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];          // :1127
    for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {  // :1131
        const MeCandidate* meBlockResultsPtr = &meBlockResults[meCandidateIndex];            // :1132
        const std::uint8_t interDirection = meBlockResultsPtr->direction;                    // :1133
        const std::uint8_t list0RefIndex = meBlockResultsPtr->refIdxL0;                      // :1134
        const std::uint8_t list1RefIndex = meBlockResultsPtr->refIdxL1;                      // :1135
        if (interDirection == BI_PRED_MD) {                                                  // :1136
            continue;
        }
        const std::uint8_t listIdx = interDirection;  // :1140
        const std::uint8_t refIdx = listIdx == 0 /* REF_LIST_0 */ ? list0RefIndex : list1RefIndex;  // :1141
        if (!isValidUnipredRef(pruning, filtering, kUni3x3GroupInj, listIdx, refIdx)) {  // :1142
            continue;
        }
        for (int unipredIndex = 0; unipredIndex < BIPRED_3X3_REFINMENT_POSITIONS; ++unipredIndex) {  // :1145
            // NEWMV L0 (:1147-1153)
            if (unipred3x3Injection >= 2) {                                      // :1149
                if (allowRefinementFlag[unipredIndex] == 0) {                    // :1150
                    continue;
                }
            }
            Mv toInjMv = sbMeMv[listIdx][refIdx];                                // :1154
            // :1155-1156 the << !hp lift (the bool operand is cast to int for
            // /WX; arithmetic identical).
            toInjMv.x += (std::int16_t)(bipred3x3XPos[unipredIndex] << (std::int32_t)(!allowHighPrecisionMv));
            toInjMv.y += (std::int16_t)(bipred3x3YPos[unipredIndex] << (std::int32_t)(!allowHighPrecisionMv));
            const std::int32_t toInjectRefType = getRefFrameType(listIdx, refIdx);  // :1157
            if ((injected.injectedMvCount == 0 ||                                  // :1159
                 mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int,
                                     (std::uint8_t)toInjectRefType) == false)) {
                std::uint8_t drlIndex = 0;                                        // :1161
                Mv bestPredMv[2] = {{0, 0}, {0, 0}};                              // :1162
                chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,           // :1163
                                    chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                    chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                    (MvReferenceFrame)toInjectRefType, NEWMV_PM, toInjMv, Mv{0, 0},
                                    &drlIndex, bestPredMv);
                if (!injected.corruptedMvCheck ||                                 // :1165
                    isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                                  (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int, 0)) {
                    InterInjectedCandidate* cand = &candArray[candTotalCnt];      // :1166
                    cand->useIntrabc = 0;                                         // :1167
                    cand->skipModeAllowed = false;                                // :1168
                    cand->mode = NEWMV_PM;                                        // :1169
                    cand->motionMode = SIMPLE_TRANSLATION;                        // :1170
                    cand->isInterintraUsed = 0;                                   // :1171
                    cand->drlIndex = drlIndex;                                    // :1172
                    cand->mv[0] = (std::int32_t)toInjMv.as_int;                   // :1173
                    cand->refFrame[0] = toInjectRefType;                          // :1174
                    cand->refFrame[1] = NONE_FRAME_MV;                            // :1175
                    cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;         // :1176
                    cand->numProjRef = wmSampleInfoNum[toInjectRefType];          // :1177
                    incMdCandCntA4e(candTotalCnt, maxCanCount);                   // :1179
                    const bool enableIi = true;                                   // :1181
                    // OBMC and WM perform a refinement search around the ME
                    // MV, so they are not injected as unipred3x3 candidates,
                    // since this is effectively a refinement search (:1182-1185)
                    const bool enableObmc = false;
                    const bool enableWarp = false;
                    injNonSimpleModes(candArray, &candTotalCnt, maxCanCount, enableIi, enableWarp, enableObmc,
                                      nsCtrls, pruning, filtering, nsWalls);        // :1186
                    injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv.as_int;  // :1188
                    injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;             // :1189
                    ++injected.injectedMvCount;                                                        // :1190
                }
            }
        }
    }
    // update the total number of candidates injected (:1197)
    (*candidateTotalCnt) = candTotalCnt;
}

// ---------------------------------------------------------------------------
// A4E-4: bipred_3x3_candidates_injection (mode_decision.c:1202-1355).
// ---------------------------------------------------------------------------

// bipred_3x3_candidates_injection (:1202-1355, verbatim over the carriers).
// NOTE the :1238-1241 use_l0_l1_dev early exit is a RETURN, not a continue.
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
                                  InjectedMvCarrier& injected) {
    std::uint32_t candTotalCnt = (*candidateTotalCnt);  // :1204
    Mv bestPredMv[2] = {{0, 0}, {0, 0}};                // :1210
    const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];         // :1207
    const MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];          // :1208
    // NEW_NEWMV (:1212-1214)
    for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {  // :1215
        const MeCandidate* meBlockResultsPtr = &meBlockResults[meCandidateIndex];            // :1216
        const std::uint8_t interDirection = meBlockResultsPtr->direction;                    // :1217
        const std::uint8_t list0RefIndex = meBlockResultsPtr->refIdxL0;                      // :1218
        const std::uint8_t list1RefIndex = meBlockResultsPtr->refIdxL1;                      // :1219
        if (interDirection < BI_PRED_MD) {                                                   // :1220
            continue;
        }
        const std::uint8_t ref0List = meBlockResultsPtr->ref0List;   // :1225
        const std::uint8_t ref1List = meBlockResultsPtr->ref1List;   // :1226
        if (!isValidBipredRef(pruning, filtering, kBi3x3GroupInj, ref0List, list0RefIndex, ref1List,
                              list1RefIndex)) {  // :1227
            continue;
        }
        std::int8_t bestList = -1;  // :1231
        // 64-bit: (cost0 - cost1) * 100 can overflow int (:1232-1235)
        const std::int64_t diff =
            ((std::int64_t)postSubpelMeMvCost[ref0List][list0RefIndex] -
             (std::int64_t)postSubpelMeMvCost[ref1List][list1RefIndex]) *
            100;
        if (ctrls.useL0L1Dev != (std::uint8_t)~0) {  // :1237
                if (std::llabs(diff) > ((std::int64_t)ctrls.useL0L1Dev *
                                    (std::int32_t)postSubpelMeMvCost[ref0List][list0RefIndex])) {  // :1238
                return;  // :1240 the reference returns, not continues
            }
        }
        // Best list in terms of distortion reduction (:1244-1250)
        if (ctrls.useBestList) {
            bestList = (std::int8_t)ref0List;
            if (diff > 0) {
                bestList = (std::int8_t)ref1List;
            }
        }
        const std::int32_t rfArr[2] = {getRefFrameType(ref0List, list0RefIndex),   // :1252
                                       getRefFrameType(ref1List, list1RefIndex)};
        const std::int32_t toInjectRefType =
            av1RefFrameType((const std::int32_t*)rfArr);  // :1254
        for (int half = 0; half < 2; half++) {
            // :1255 (Best_L0, 8 Best_L1 neighbors) / :1302 (8 Best_L0
            // neighbors, Best_L1)
            if (!(bestList == -1 ||
                  bestList == (std::int8_t)(half == 0 ? ref0List : ref1List))) {
                continue;
            }
            for (std::uint32_t bipredIndex = 0; bipredIndex < BIPRED_3X3_REFINMENT_POSITIONS;
                 ++bipredIndex) {  // :1257/:1304
                if (!ctrls.searchDiag) {  // :1258/:1305
                    if (allowRefinementFlag[bipredIndex] == 0) {  // :1259/:1306
                        continue;
                    }
                }
                Mv toInjMv0 = sbMeMv[ref0List][list0RefIndex];  // :1263/:1310
                Mv toInjMv1 = sbMeMv[ref1List][list1RefIndex];  // :1264/:1313
                // the first loop refines mv1 (:1265-1266), the second mv0
                // (:1311-1312); the * (1 << !hp) form.
                if (half == 0) {
                    toInjMv1.x = (std::int16_t)(toInjMv1.x +
                        bipred3x3XPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                    toInjMv1.y = (std::int16_t)(toInjMv1.y +
                        bipred3x3YPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                } else {
                    toInjMv0.x = (std::int16_t)(toInjMv0.x +
                        bipred3x3XPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                    toInjMv0.y = (std::int16_t)(toInjMv0.y +
                        bipred3x3YPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                }
                if ((injected.injectedMvCount == 0 ||                          // :1267/:1314
                     mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int,
                                         (std::uint8_t)toInjectRefType) == false)) {
                    std::uint8_t drlIndex = 0;                                // :1269/:1316
                    chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,   // :1270/:1317
                                        chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                        chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                        (MvReferenceFrame)toInjectRefType, NEW_NEWMV_PM, toInjMv0, toInjMv1,
                                        &drlIndex, bestPredMv);
                    if (!injected.corruptedMvCheck ||                         // :1272/:1319
                        isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                                      (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int, 1)) {
                        InterInjectedCandidate* cand = &candArray[candTotalCnt];  // :1273/:1320
                        cand->useIntrabc = 0;                                 // :1274/:1321
                        cand->skipModeAllowed = false;                        // :1275/:1322
                        cand->drlIndex = drlIndex;                            // :1276/:1323
                        cand->mv[0] = (std::int32_t)toInjMv0.as_int;          // :1277/:1324
                        cand->mv[1] = (std::int32_t)toInjMv1.as_int;          // :1278/:1325
                        cand->mode = NEW_NEWMV_PM;                            // :1279/:1326
                        cand->motionMode = SIMPLE_TRANSLATION;                // :1280/:1327
                        cand->isInterintraUsed = 0;                           // :1281/:1328
                        cand->refFrame[0] = rfArr[0];                         // :1282/:1329
                        cand->refFrame[1] = rfArr[1];                         // :1283/:1330
                        cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;  // :1284/:1331
                        cand->predMv[1] = (std::int32_t)bestPredMv[1].as_int;  // :1285/:1332
                        // determine_compound_mode(pcs, ctx, cand, MD_COMP_AVG)
                        // (:1286/:1333) over the landed A4M-3 twin.
                        CompoundModeCarrier blockMi;
                        blockMi.interinterCompType = (CompoundType)cand->compoundType;
                        blockMi.compGroupIdx = cand->compGroupIdx;
                        blockMi.compoundIdx = cand->compoundIdx;
                        blockMi.maskType = cand->maskType;
                        blockMi.searchDiffWedgeCalled = false;
                        determineCompoundMode(&blockMi, MD_COMP_AVG);
                        cand->compoundType = blockMi.interinterCompType;
                        cand->compGroupIdx = blockMi.compGroupIdx;
                        cand->compoundIdx = blockMi.compoundIdx;
                        cand->maskType = blockMi.maskType;
                        incMdCandCntA4e(candTotalCnt, maxCanCount);           // :1287/:1334
                        if (do3x3Bi) {                                        // :1289/:1336
                            cmpStore.pred0Cnt = 0;                            // :1290/:1337
                            cmpStore.pred1Cnt = 0;                            // :1291/:1338
                            injCompModes(candArray, &candTotalCnt, maxCanCount, compCtrls, bsize,
                                         pruning, filtering);                 // :1292/:1339
                        }
                        injected.injectedMvs[injected.injectedMvCount][0] =
                            (std::int32_t)toInjMv0.as_int;                    // :1294/:1341
                        injected.injectedMvs[injected.injectedMvCount][1] =
                            (std::int32_t)toInjMv1.as_int;                    // :1295/:1342
                        injected.injectedRefTypes[injected.injectedMvCount] =
                            toInjectRefType;                                  // :1296/:1343
                        ++injected.injectedMvCount;                           // :1297/:1344
                    }
                }
            }
        }
    }
    // update the total number of candidates injected (:1352)
    (*candidateTotalCnt) = candTotalCnt;
}

// ---------------------------------------------------------------------------
// A4E-5: inject_mvp_candidates_ii (mode_decision.c:1520-1693).
// ---------------------------------------------------------------------------

// inject_mvp_candidates_ii (:1520-1693, verbatim over the carriers).
void injectMvpCandidatesIi(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                           const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                           const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                           const std::uint8_t* refMvCount, bool allowBipred, bool nearCountCtrlEnabled,
                           std::uint8_t nearCount, std::uint8_t nearNearCount, std::uint8_t skipModeFlag,
                           std::int32_t skipRefIdx0, std::int32_t skipRefIdx1, bool losslessSegment,
                           bool doNearestNearest, bool doNearNear, CmpStore& cmpStore,
                           const InjCompCtrls& compCtrls, BlockSize bsize, const std::uint8_t* wmSampleInfoNum,
                           const InjNsCtrls& nsCtrls, InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                           const RefFilteringRes filtering, InjectedMvCarrier& injected) {
    (void)cmpStore;  // the MVP path never resets the cmp_store (:1643)
    std::uint32_t candIdx = *candTotCnt;  // :1524
    Mv nearestmv[2], nearmv[2], refMv[2];  // :1527
    // all of ref pairs: (1)single-ref List0  (2)single-ref List1  (3)compound
    // Bi-Dir List0-List1  (4)compound Uni-Dir List0-List0  (5)compound
    // Uni-Dir List1-List1 (:1529)
    for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {  // :1530
        const MvReferenceFrame refPair = refFrameTypeArr[refIt];        // :1531
        MvReferenceFrame rf[2];
        av1SetRefFrame(rf, (std::int8_t)refPair);                       // :1533
        if (rf[1] == NONE_FRAME_MV) {                                   // :1535 single ref/list
            const MvReferenceFrame frameType = rf[0];                   // :1536
            const std::uint8_t listIdx = getListIdx(rf[0]);             // :1537
            const std::uint8_t refIdx = getRefFrameIdx(rf[0]);          // :1538
            // Always consider the 2 closet ref frames (i.e. ref_idx=0) @ MVP
            // cand generation (:1539)
            if (!isValidUnipredRef(pruning, filtering, kNrstNearGroupInj, listIdx, refIdx)) {  // :1540
                continue;
            }
            // NEAREST (:1543)
            Mv toInjMv;
            toInjMv.as_int = refMvStack[frameType][0].this_mv.as_int;   // :1544
            if ((injected.injectedMvCount == 0 ||                        // :1545
                 mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int,
                                     (std::uint8_t)frameType) == false)) {
                InterInjectedCandidate* cand = &candArray[candIdx];      // :1548
                cand->mode = NEARESTMV_PM;                               // :1549
                cand->motionMode = SIMPLE_TRANSLATION;                   // :1550
                cand->useIntrabc = 0;                                    // :1551
                cand->skipModeAllowed = false;                           // :1552
                cand->drlIndex = 0;                                      // :1553
                cand->refFrame[0] = rf[0];                               // :1554
                cand->refFrame[1] = rf[1];                               // :1555
                cand->mv[0] = (std::int32_t)toInjMv.as_int;              // :1556
                cand->isInterintraUsed = 0;                              // :1557
                cand->numProjRef = wmSampleInfoNum[frameType];           // :1558
                incMdCandCntA4e(candIdx, maxCanCount);                   // :1559
                const bool enableIi = true;                              // :1561
                const bool enableObmc = true;                            // :1562
                const bool enableWarp = nsCtrls.wmUseForMvp ? true : false;  // :1563
                injNonSimpleModes(candArray, &candIdx, maxCanCount, enableIi, enableWarp, enableObmc, nsCtrls,
                                  pruning, filtering, nsWalls);          // :1564
                injected.injectedMvs[injected.injectedMvCount][0] =      // :1565
                    (std::int32_t)toInjMv.as_int;
                injected.injectedRefTypes[injected.injectedMvCount] = frameType;  // :1566
                ++injected.injectedMvCount;                              // :1567
            }
            // NEAR (:1570)
            const std::uint8_t maxDrlIndex = getMaxDrlIndex(refMvCount[frameType], NEARMV_PM);  // :1571
            std::uint8_t capMaxDrlIndex = 0;                             // :1572
            if (nearCountCtrlEnabled) {                                  // :1573
                capMaxDrlIndex = (std::uint8_t)aomMin(nearCount, maxDrlIndex);  // :1574
            }
            for (std::uint8_t drli = 0; drli < capMaxDrlIndex; drli++) {  // :1576
                getAv1MvPredDrl(refMvStack, refMvCount, frameType, 0, NEARMV_PM, drli, nearestmv, nearmv,
                                refMv);                                   // :1577
                toInjMv.as_int = nearmv[0].as_int;                        // :1579
                if ((injected.injectedMvCount == 0 ||                      // :1580
                     mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int,
                                         (std::uint8_t)frameType) == false)) {
                    InterInjectedCandidate* cand = &candArray[candIdx];   // :1583
                    cand->mode = NEARMV_PM;                               // :1584
                    cand->motionMode = SIMPLE_TRANSLATION;                // :1585
                    cand->useIntrabc = 0;                                 // :1586
                    cand->skipModeAllowed = false;                        // :1587
                    cand->drlIndex = drli;                                // :1588
                    cand->refFrame[0] = rf[0];                            // :1589
                    cand->refFrame[1] = rf[1];                            // :1590
                    cand->mv[0] = (std::int32_t)toInjMv.as_int;           // :1591
                    cand->isInterintraUsed = 0;                           // :1592
                    cand->numProjRef = wmSampleInfoNum[frameType];        // :1593
                    incMdCandCntA4e(candIdx, maxCanCount);                // :1594
                    const bool enableIi = true;                           // :1596
                    const bool enableObmc = true;                         // :1597
                    const bool enableWarp = nsCtrls.wmUseForMvp ? true : false;  // :1598
                    injNonSimpleModes(candArray, &candIdx, maxCanCount, enableIi, enableWarp, enableObmc,
                                      nsCtrls, pruning, filtering, nsWalls);  // :1599
                    injected.injectedMvs[injected.injectedMvCount][0] =   // :1600
                        (std::int32_t)toInjMv.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = frameType;  // :1601
                    ++injected.injectedMvCount;                           // :1602
                }
            }
        } else if (allowBipred) {                                       // :1605
            const std::uint8_t refIdx0 = getRefFrameIdx(rf[0]);         // :1606
            const std::uint8_t refIdx1 = getRefFrameIdx(rf[1]);         // :1607
            const std::uint8_t listIdx0 = getListIdx(rf[0]);            // :1609
            const std::uint8_t listIdx1 = getListIdx(rf[1]);            // :1610
            // Always consider the 2 closet ref frames (i.e. ref_idx=0) @ MVP
            // cand generation (:1615)
            if (!isValidBipredRef(pruning, filtering, kNrstNearGroupInj, listIdx0, refIdx0, listIdx1,
                                  refIdx1)) {  // :1616
                continue;
            }
            // NEAREST_NEAREST (:1620)
            Mv toInjMv0;
            toInjMv0.as_int = refMvStack[refPair][0].this_mv.as_int;    // :1621
            Mv toInjMv1;
            toInjMv1.as_int = refMvStack[refPair][0].comp_mv.as_int;    // :1622
            if ((injected.injectedMvCount == 0 ||                        // :1623
                 mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int,
                                     (std::uint8_t)refPair) == false)) {
                const bool isSkipMode = !losslessSegment && skipModeFlag &&  // :1625-1627
                    (rf[0] == (MvReferenceFrame)skipRefIdx0) &&
                    (rf[1] == (MvReferenceFrame)skipRefIdx1);
                InterInjectedCandidate* cand = &candArray[candIdx];     // :1628
                cand->mode = NEAREST_NEARESTMV_PM;                      // :1629
                cand->motionMode = SIMPLE_TRANSLATION;                  // :1630
                cand->isInterintraUsed = 0;                             // :1631
                cand->useIntrabc = 0;                                   // :1632
                cand->skipModeAllowed = isSkipMode ? true : false;      // :1633
                cand->mv[0] = (std::int32_t)toInjMv0.as_int;            // :1634
                cand->mv[1] = (std::int32_t)toInjMv1.as_int;            // :1635
                cand->drlIndex = 0;                                     // :1636
                cand->refFrame[0] = rf[0];                              // :1637
                cand->refFrame[1] = rf[1];                              // :1638
                // determine_compound_mode(pcs, ctx, cand, MD_COMP_AVG) (:1639)
                CompoundModeCarrier blockMi;
                blockMi.interinterCompType = (CompoundType)cand->compoundType;
                blockMi.compGroupIdx = cand->compGroupIdx;
                blockMi.compoundIdx = cand->compoundIdx;
                blockMi.maskType = cand->maskType;
                blockMi.searchDiffWedgeCalled = false;
                determineCompoundMode(&blockMi, MD_COMP_AVG);
                cand->compoundType = blockMi.interinterCompType;
                cand->compGroupIdx = blockMi.compGroupIdx;
                cand->compoundIdx = blockMi.compoundIdx;
                cand->maskType = blockMi.maskType;
                incMdCandCntA4e(candIdx, maxCanCount);                  // :1640
                if (doNearestNearest) {                                 // :1642
                    // Don't reset ctx->cmp_store.pred0_cnt for MVP (:1643)
                    injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                 filtering);                            // :1644
                }
                injected.injectedMvs[injected.injectedMvCount][0] =     // :1646
                    (std::int32_t)toInjMv0.as_int;
                injected.injectedMvs[injected.injectedMvCount][1] =     // :1647
                    (std::int32_t)toInjMv1.as_int;
                injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1648
                ++injected.injectedMvCount;                             // :1649
            }
            // NEAR_NEAR (:1652)
            const std::uint8_t maxDrlIndex = getMaxDrlIndex(refMvCount[refPair], NEAR_NEARMV_PM);  // :1653
            std::uint8_t capMaxDrlIndex = 0;                            // :1654
            if (nearCountCtrlEnabled) {                                 // :1655
                capMaxDrlIndex = (std::uint8_t)aomMin(nearNearCount, maxDrlIndex);  // :1656
            }
            for (std::uint8_t drli = 0; drli < capMaxDrlIndex; drli++) {  // :1658
                getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, NEAR_NEARMV_PM, drli, nearestmv, nearmv,
                                refMv);                                   // :1659
                toInjMv0.as_int = nearmv[0].as_int;                       // :1661
                toInjMv1.as_int = nearmv[1].as_int;                       // :1662
                if ((injected.injectedMvCount == 0 ||                      // :1663
                     mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int,
                                         (std::uint8_t)refPair) == false)) {
                    InterInjectedCandidate* cand = &candArray[candIdx];   // :1665
                    cand->mode = NEAR_NEARMV_PM;                          // :1666
                    cand->motionMode = SIMPLE_TRANSLATION;                // :1667
                    cand->isInterintraUsed = 0;                           // :1668
                    cand->useIntrabc = 0;                                 // :1669
                    cand->skipModeAllowed = false;                        // :1670
                    cand->mv[0] = (std::int32_t)toInjMv0.as_int;          // :1671
                    cand->mv[1] = (std::int32_t)toInjMv1.as_int;          // :1672
                    cand->drlIndex = drli;                                // :1673
                    cand->refFrame[0] = rf[0];                            // :1674
                    cand->refFrame[1] = rf[1];                            // :1675
                    // determine_compound_mode(pcs, ctx, cand, MD_COMP_AVG) (:1676)
                    CompoundModeCarrier blockMi2;
                    blockMi2.interinterCompType = (CompoundType)cand->compoundType;
                    blockMi2.compGroupIdx = cand->compGroupIdx;
                    blockMi2.compoundIdx = cand->compoundIdx;
                    blockMi2.maskType = cand->maskType;
                    blockMi2.searchDiffWedgeCalled = false;
                    determineCompoundMode(&blockMi2, MD_COMP_AVG);
                    cand->compoundType = blockMi2.interinterCompType;
                    cand->compGroupIdx = blockMi2.compGroupIdx;
                    cand->compoundIdx = blockMi2.compoundIdx;
                    cand->maskType = blockMi2.maskType;
                    incMdCandCntA4e(candIdx, maxCanCount);                // :1677
                    if (doNearNear) {                                     // :1679
                        // Don't reset ctx->cmp_store.pred0_cnt for MVP (:1680)
                        injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                     filtering);                          // :1681
                    }
                    injected.injectedMvs[injected.injectedMvCount][0] =   // :1683
                        (std::int32_t)toInjMv0.as_int;
                    injected.injectedMvs[injected.injectedMvCount][1] =   // :1684
                        (std::int32_t)toInjMv1.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1685
                    ++injected.injectedMvCount;                           // :1686
                }
            }
        }
    }
    // update tot Candidate count (:1692)
    *candTotCnt = candIdx;
}

// ---------------------------------------------------------------------------
// A4E-6: inject_new_nearest_new_comb_candidates (mode_decision.c:1695-1908).
// ---------------------------------------------------------------------------

// determine_compound_mode(pcs, ctx, cand, MD_COMP_AVG) through the landed
// A4M-3 twin over the candidate's compound fields (the field-mapped carrier;
// shared by the A4E-5/A4E-6 injection sites).
static void determineCompoundModeFromCarrier(InterInjectedCandidate* cand) {
    CompoundModeCarrier blockMi;
    blockMi.interinterCompType = (CompoundType)cand->compoundType;
    blockMi.compGroupIdx = cand->compGroupIdx;
    blockMi.compoundIdx = cand->compoundIdx;
    blockMi.maskType = cand->maskType;
    blockMi.searchDiffWedgeCalled = false;
    determineCompoundMode(&blockMi, MD_COMP_AVG);
    cand->compoundType = blockMi.interinterCompType;
    cand->compGroupIdx = blockMi.compGroupIdx;
    cand->compoundIdx = blockMi.compoundIdx;
    cand->maskType = blockMi.maskType;
}

// inject_new_nearest_new_comb_candidates (:1695-1908, verbatim over the
// carriers).
void injectNewNearestNewCombCandidates(
    InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
    const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
    const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
    const std::uint8_t* refMvCount, const Mv* const sbMeMv[2], const MeSbResults* meResults,
    std::uint32_t meBlockOffset, std::uint32_t meCandOffset, std::uint8_t newNearestNearCombInjection,
    bool doNearestNearNew, CmpStore& cmpStore, const InjCompCtrls& compCtrls, BlockSize bsize,
    const RefPruningCtrls& pruning, const RefFilteringRes filtering, InjectedMvCarrier& injected) {
    std::uint32_t candIdx = *candTotCnt;   // :1697
    Mv nearestmv[2], nearmv[2], refMv[2];  // :1700
    for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {  // :1703
        const MvReferenceFrame refPair = refFrameTypeArr[refIt];        // :1704
        MvReferenceFrame rf[2];
        av1SetRefFrame(rf, (std::int8_t)refPair);                       // :1706
        if (rf[1] == NONE_FRAME_MV) {                                   // :1707
            continue;
        }
        const std::uint8_t refIdx0 = getRefFrameIdx(rf[0]);             // :1708
        const std::uint8_t refIdx1 = getRefFrameIdx(rf[1]);             // :1709
        const std::uint8_t listIdx0 = getListIdx(rf[0]);                // :1710
        const std::uint8_t listIdx1 = getListIdx(rf[1]);                // :1711
        if (!isValidUnipredRef(pruning, filtering, kNrstNewNearGroupInj, listIdx0, refIdx0) ||   // :1712
            !isValidUnipredRef(pruning, filtering, kNrstNewNearGroupInj, listIdx1, refIdx1)) {   // :1714
            continue;
        }
        Mv toInjMv0, toInjMv1;
        {  // NEAREST_NEWMV (:1719-1764)
            toInjMv0.as_int = refMvStack[refPair][0].this_mv.as_int;    // :1722
            toInjMv1 = sbMeMv[listIdx1][refIdx1];                       // :1723
            const bool injMv = (injected.injectedMvCount == 0 ||        // :1724
                                !mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                     (std::int32_t)toInjMv1.as_int,
                                                     (std::uint8_t)refPair)) &&
                isMeDataPresent(meBlockOffset, meCandOffset, meResults, getListIdx(rf[1]),
                                refIdx1);                                // :1726-1727
            if (injMv) {                                                 // :1728
                getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, NEAREST_NEWMV_PM, 0, nearestmv, nearmv,
                                refMv);                                  // :1729-1737
                InterInjectedCandidate* cand = &candArray[candIdx];      // :1739
                cand->mode = NEAREST_NEWMV_PM;                           // :1740
                cand->motionMode = SIMPLE_TRANSLATION;                   // :1741
                cand->isInterintraUsed = 0;                              // :1742
                cand->useIntrabc = 0;                                    // :1743
                cand->skipModeAllowed = false;                           // :1744
                cand->mv[0] = (std::int32_t)toInjMv0.as_int;             // :1745
                cand->mv[1] = (std::int32_t)toInjMv1.as_int;             // :1746
                cand->drlIndex = 0;                                      // :1747
                cand->refFrame[0] = rf[0];                               // :1748
                cand->refFrame[1] = rf[1];                               // :1749
                cand->predMv[1] = (std::int32_t)refMv[1].as_int;         // :1750
                determineCompoundModeFromCarrier(cand);                  // :1751 (MD_COMP_AVG)
                incMdCandCntA4e(candIdx, maxCanCount);                   // :1752
                if (doNearestNearNew) {                                  // :1754
                    cmpStore.pred0Cnt = 0;                               // :1755
                    cmpStore.pred1Cnt = 0;                               // :1756
                    injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                 filtering);                             // :1757
                }
                injected.injectedMvs[injected.injectedMvCount][0] =      // :1759
                    (std::int32_t)toInjMv0.as_int;
                injected.injectedMvs[injected.injectedMvCount][1] =      // :1760
                    (std::int32_t)toInjMv1.as_int;
                injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1761
                ++injected.injectedMvCount;                              // :1762
            }
        }
        {  // NEW_NEARESTMV (:1766-1810)
            toInjMv0 = sbMeMv[listIdx0][refIdx0];                        // :1769
            toInjMv1.as_int = refMvStack[refPair][0].comp_mv.as_int;     // :1770
            const bool injMv = (injected.injectedMvCount == 0 ||         // :1771
                                !mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                     (std::int32_t)toInjMv1.as_int,
                                                     (std::uint8_t)refPair)) &&
                isMeDataPresent(meBlockOffset, meCandOffset, meResults, 0, refIdx0);  // :1773
            if (injMv) {                                                 // :1774
                getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, NEW_NEARESTMV_PM, 0, nearestmv, nearmv,
                                refMv);                                  // :1775-1783
                InterInjectedCandidate* cand = &candArray[candIdx];      // :1785
                cand->mode = NEW_NEARESTMV_PM;                           // :1786
                cand->motionMode = SIMPLE_TRANSLATION;                   // :1787
                cand->isInterintraUsed = 0;                              // :1788
                cand->useIntrabc = 0;                                    // :1789
                cand->skipModeAllowed = false;                           // :1790
                cand->mv[0] = (std::int32_t)toInjMv0.as_int;             // :1791
                cand->mv[1] = (std::int32_t)toInjMv1.as_int;             // :1792
                cand->drlIndex = 0;                                      // :1793
                cand->refFrame[0] = rf[0];                               // :1794
                cand->refFrame[1] = rf[1];                               // :1795
                cand->predMv[0] = (std::int32_t)refMv[0].as_int;         // :1796
                determineCompoundModeFromCarrier(cand);                  // :1797 (MD_COMP_AVG)
                incMdCandCntA4e(candIdx, maxCanCount);                   // :1798
                if (doNearestNearNew) {                                  // :1800
                    cmpStore.pred0Cnt = 0;                               // :1801
                    cmpStore.pred1Cnt = 0;                               // :1802
                    injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                 filtering);                             // :1803
                }
                injected.injectedMvs[injected.injectedMvCount][0] =      // :1805
                    (std::int32_t)toInjMv0.as_int;
                injected.injectedMvs[injected.injectedMvCount][1] =      // :1806
                    (std::int32_t)toInjMv1.as_int;
                injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1807
                ++injected.injectedMvCount;                              // :1808
            }
        }
        // For level 2, only inject NEAREST_NEW/NEW_NEAREST candidates (:1811)
        if (newNearestNearCombInjection >= 2) {                          // :1812
            continue;
        }
        {  // NEW_NEARMV (:1816-1858)
            const std::uint8_t maxDrlIndex = getMaxDrlIndex(refMvCount[refPair], NEW_NEARMV_PM);  // :1818
            for (std::uint8_t drli = 0; drli < maxDrlIndex; drli++) {    // :1820
                getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, NEW_NEARMV_PM, drli, nearestmv, nearmv,
                                refMv);                                  // :1821-1822
                toInjMv0 = sbMeMv[listIdx0][refIdx0];                    // :1826
                toInjMv1.as_int = nearmv[1].as_int;                      // :1827
                const bool injMv = (injected.injectedMvCount == 0 ||      // :1828
                                    !mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                         (std::int32_t)toInjMv1.as_int,
                                                         (std::uint8_t)refPair)) &&
                    isMeDataPresent(meBlockOffset, meCandOffset, meResults, 0, refIdx0);  // :1830
                if (injMv) {                                             // :1831
                    InterInjectedCandidate* cand = &candArray[candIdx];  // :1832
                    cand->mode = NEW_NEARMV_PM;                          // :1833
                    cand->motionMode = SIMPLE_TRANSLATION;               // :1834
                    cand->isInterintraUsed = 0;                          // :1835
                    cand->useIntrabc = 0;                                // :1836
                    cand->skipModeAllowed = false;                       // :1837
                    cand->mv[0] = (std::int32_t)toInjMv0.as_int;         // :1838
                    cand->mv[1] = (std::int32_t)toInjMv1.as_int;         // :1839
                    cand->drlIndex = drli;                               // :1840
                    cand->refFrame[0] = rf[0];                           // :1841
                    cand->refFrame[1] = rf[1];                           // :1842
                    cand->predMv[0] = (std::int32_t)refMv[0].as_int;     // :1843
                    determineCompoundModeFromCarrier(cand);              // :1844 (MD_COMP_AVG)
                    incMdCandCntA4e(candIdx, maxCanCount);               // :1845
                    if (doNearestNearNew) {                              // :1847
                        cmpStore.pred0Cnt = 0;                           // :1848
                        cmpStore.pred1Cnt = 0;                           // :1849
                        injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                     filtering);                         // :1850
                    }
                    injected.injectedMvs[injected.injectedMvCount][0] =  // :1852
                        (std::int32_t)toInjMv0.as_int;
                    injected.injectedMvs[injected.injectedMvCount][1] =  // :1853
                        (std::int32_t)toInjMv1.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1854
                    ++injected.injectedMvCount;                          // :1855
                }
            }
        }
        {  // NEAR_NEWMV (:1859-1903)
            const std::uint8_t maxDrlIndex = getMaxDrlIndex(refMvCount[refPair], NEAR_NEWMV_PM);  // :1861
            for (std::uint8_t drli = 0; drli < maxDrlIndex; drli++) {    // :1863
                getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, NEAR_NEWMV_PM, drli, nearestmv, nearmv,
                                refMv);                                  // :1864-1865
                toInjMv0.as_int = nearmv[0].as_int;                      // :1869
                toInjMv1 = sbMeMv[listIdx1][refIdx1];                    // :1870
                const bool injMv = (injected.injectedMvCount == 0 ||      // :1871
                                    !mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                         (std::int32_t)toInjMv1.as_int,
                                                         (std::uint8_t)refPair)) &&
                    isMeDataPresent(meBlockOffset, meCandOffset, meResults, listIdx1,
                                    refIdx1);                             // :1873-1874
                if (injMv) {                                             // :1876
                    InterInjectedCandidate* cand = &candArray[candIdx];  // :1877
                    cand->mode = NEAR_NEWMV_PM;                          // :1878
                    cand->motionMode = SIMPLE_TRANSLATION;               // :1879
                    cand->isInterintraUsed = 0;                          // :1880
                    cand->useIntrabc = 0;                                // :1881
                    cand->skipModeAllowed = false;                       // :1882
                    cand->mv[0] = (std::int32_t)toInjMv0.as_int;         // :1883
                    cand->mv[1] = (std::int32_t)toInjMv1.as_int;         // :1884
                    cand->drlIndex = drli;                               // :1885
                    cand->refFrame[0] = rf[0];                           // :1886
                    cand->refFrame[1] = rf[1];                           // :1887
                    cand->predMv[1] = (std::int32_t)refMv[1].as_int;     // :1888
                    determineCompoundModeFromCarrier(cand);              // :1889 (MD_COMP_AVG)
                    incMdCandCntA4e(candIdx, maxCanCount);               // :1890
                    if (doNearestNearNew) {                              // :1892
                        cmpStore.pred0Cnt = 0;                           // :1893
                        cmpStore.pred1Cnt = 0;                           // :1894
                        injCompModes(candArray, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                     filtering);                         // :1895
                    }
                    injected.injectedMvs[injected.injectedMvCount][0] =  // :1897
                        (std::int32_t)toInjMv0.as_int;
                    injected.injectedMvs[injected.injectedMvCount][1] =  // :1898
                        (std::int32_t)toInjMv1.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = refPair;  // :1899
                    ++injected.injectedMvCount;                          // :1900
                }
            }
        }
    }
    // update tot Candidate count (:1907)
    *candTotCnt = candIdx;
}

// ---------------------------------------------------------------------------
// A4E-7: inject_new_candidates (mode_decision.c:2517-2639).
// ---------------------------------------------------------------------------

// inject_new_candidates (:2517-2639, verbatim over the carriers).
void injectNewCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                         std::uint32_t maxCanCount, const MeSbResults* meResults, std::uint32_t meBlockOffset,
                         std::uint32_t meCandOffset, bool reduceUnipredCandidates, bool allowBipred,
                         bool intraBorderedNeighbouring, const Mv* const sbMeMv[2],
                         const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                         const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                         const std::uint8_t* wmSampleInfoNum, bool doMe, CmpStore& cmpStore,
                         const InjCompCtrls& compCtrls, BlockSize bsize, const InjNsCtrls& nsCtrls,
                         InjNsWalls& nsWalls, const RefPruningCtrls& pruning, const RefFilteringRes filtering,
                         InjectedMvCarrier& injected) {
    Mv bestPredMv[2] = {{0, 0}, {0, 0}};                                    // :2522
    std::uint32_t candTotalCnt = (*candidateTotalCnt);                      // :2523
    const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];         // :2525
    const MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];          // :2526
    for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {  // :2528
        const MeCandidate* meBlockResultsPtr = &meBlockResults[meCandidateIndex];            // :2529
        const std::uint8_t interDirection = meBlockResultsPtr->direction;                    // :2530
        const std::uint8_t list0RefIndex = meBlockResultsPtr->refIdxL0;                      // :2531
        const std::uint8_t list1RefIndex = meBlockResultsPtr->refIdxL1;                      // :2532
        if (reduceUnipredCandidates) {                                        // :2534
            if ((totalMeCnt > 3) && (interDirection != BI_PRED_MD)) {         // :2535
                continue;
            }
        }
        // NEWMV unipred (:2540-2580)
        if (interDirection < BI_PRED_MD) {                                    // :2543
            const std::uint8_t listIdx = interDirection;                      // :2544
            const std::uint8_t refIdx = listIdx == 0 /* REF_LIST_0 */ ? list0RefIndex : list1RefIndex;  // :2545
            if (!isValidUnipredRef(pruning, filtering, kPaMeGroupInj, listIdx, refIdx)) {  // :2546
                continue;
            }
            Mv toInjMv = sbMeMv[listIdx][refIdx];                        // :2549
            const std::int32_t toInjectRefType = getRefFrameType(listIdx, refIdx);  // :2550
            if ((injected.injectedMvCount == 0 ||                              // :2551
                 mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int,
                                     (std::uint8_t)toInjectRefType) == false)) {
                std::uint8_t drlIndex = 0;                                    // :2553
                chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,        // :2554
                                    chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                    chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                    (MvReferenceFrame)toInjectRefType, NEWMV_PM, toInjMv, Mv{0, 0},
                                    &drlIndex, bestPredMv);
                if (!injected.corruptedMvCheck ||                              // :2556
                    isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                                  (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int, 0)) {
                    InterInjectedCandidate* cand = &candArray[candTotalCnt];  // :2557
                    cand->useIntrabc = 0;                                     // :2558
                    cand->skipModeAllowed = false;                            // :2559
                    cand->mode = NEWMV_PM;                                    // :2560
                    cand->drlIndex = drlIndex;                                // :2561
                    cand->mv[0] = (std::int32_t)toInjMv.as_int;               // :2562
                    cand->refFrame[0] = toInjectRefType;                      // :2563
                    cand->refFrame[1] = NONE_FRAME_MV;                        // :2564
                    cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;     // :2565
                    cand->isInterintraUsed = 0;                               // :2566
                    cand->motionMode = SIMPLE_TRANSLATION;                    // :2567
                    cand->numProjRef = wmSampleInfoNum[toInjectRefType];      // :2568
                    incMdCandCntA4e(candTotalCnt, maxCanCount);               // :2569
                    const bool enableIi = true;                               // :2571
                    const bool enableObmc = true;                             // :2572
                    const bool enableWarp = true;                             // :2573
                    injNonSimpleModes(candArray, &candTotalCnt, maxCanCount, enableIi, enableWarp, enableObmc,
                                      nsCtrls, pruning, filtering, nsWalls);  // :2574
                    injected.injectedMvs[injected.injectedMvCount][0] =       // :2576
                        (std::int32_t)toInjMv.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;  // :2577
                    ++injected.injectedMvCount;                               // :2578
                }
            }
        } else if (allowBipred && !intraBorderedNeighbouring) {               // :2581-2582
            // NEW_NEWMV (:2584-2634)
            if (!isValidBipredRef(pruning, filtering, kPaMeGroupInj, meBlockResultsPtr->ref0List,
                                  list0RefIndex, meBlockResultsPtr->ref1List, list1RefIndex)) {  // :2587
                continue;
            }
            const Mv toInjMv0 = sbMeMv[meBlockResultsPtr->ref0List][list0RefIndex];   // :2595
            const Mv toInjMv1 = sbMeMv[meBlockResultsPtr->ref1List][list1RefIndex];   // :2596
            const std::int32_t rfArr[2] = {getRefFrameType(meBlockResultsPtr->ref0List, list0RefIndex),
                                           getRefFrameType(meBlockResultsPtr->ref1List, list1RefIndex)};
            const std::int32_t toInjectRefType =
                av1RefFrameType((const std::int32_t*)rfArr);                       // :2597-2599
            if ((injected.injectedMvCount == 0 ||                                   // :2600
                 mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int,
                                     (std::uint8_t)toInjectRefType) == false)) {
                std::uint8_t drlIndex = 0;                                          // :2602
                chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,  // :2603
                                    chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                    chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                    (MvReferenceFrame)toInjectRefType, NEW_NEWMV_PM, toInjMv0, toInjMv1,
                                    &drlIndex, bestPredMv);
                if (!injected.corruptedMvCheck ||                                   // :2605
                    isValidMvDiff((std::int32_t)bestPredMv[0].as_int, (std::int32_t)bestPredMv[1].as_int,
                                  (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int, 1)) {
                    InterInjectedCandidate* cand = &candArray[candTotalCnt];        // :2608
                    cand->useIntrabc = 0;                                           // :2609
                    cand->skipModeAllowed = false;                                  // :2610
                    cand->drlIndex = drlIndex;                                      // :2611
                    cand->mv[0] = (std::int32_t)toInjMv0.as_int;                    // :2612
                    cand->mv[1] = (std::int32_t)toInjMv1.as_int;                    // :2613
                    cand->mode = NEW_NEWMV_PM;                                      // :2614
                    cand->motionMode = SIMPLE_TRANSLATION;                          // :2615
                    cand->isInterintraUsed = 0;                                     // :2616
                    cand->refFrame[0] = rfArr[0];                                   // :2617
                    cand->refFrame[1] = rfArr[1];                                   // :2618
                    cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;           // :2619
                    cand->predMv[1] = (std::int32_t)bestPredMv[1].as_int;           // :2620
                    determineCompoundModeFromCarrier(cand);                         // :2621 (MD_COMP_AVG)
                    incMdCandCntA4e(candTotalCnt, maxCanCount);                     // :2622
                    if (doMe) {                                                     // :2624
                        cmpStore.pred0Cnt = 0;                                      // :2625
                        cmpStore.pred1Cnt = 0;                                      // :2626
                        injCompModes(candArray, &candTotalCnt, maxCanCount, compCtrls, bsize, pruning,
                                     filtering);                                    // :2627
                    }
                    injected.injectedMvs[injected.injectedMvCount][0] =             // :2629
                        (std::int32_t)toInjMv0.as_int;
                    injected.injectedMvs[injected.injectedMvCount][1] =             // :2630
                        (std::int32_t)toInjMv1.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;  // :2631
                    ++injected.injectedMvCount;                                     // :2632
                }
            }
        }
    }
    // update the total number of candidates injected (:2638)
    (*candidateTotalCnt) = candTotalCnt;
}

// ---------------------------------------------------------------------------
// A4E-8: the GM carries + inject_global_candidates (mode_decision.c
// :2641-2759).
// ---------------------------------------------------------------------------

// ROUND_POWER_OF_TWO_SIGNED (the aom macro; the l5 amvp.cpp:54-56 file-local
// twin, duplicated - the l7-l13 precedent).
static std::int32_t roundPowerOfTwoSignedMd(std::int32_t value, int n) {
    return value < 0 ? -(((-value) + (1 << (n - 1))) >> n) : ((value + (1 << (n - 1))) >> n);
}

// utility.h:217-223 convert_to_trans_prec, verbatim (the l5 amvp.cpp:69-75
// twin). WARPEDMODEL_PREC_BITS = 16 (definitions.h).
static int convertToTransPrecMd(int allowHp, int coor) {
    if (allowHp) {
        return roundPowerOfTwoSignedMd(coor, 16 - 3);
    } else {
        return roundPowerOfTwoSignedMd(coor, 16 - 2) * 2;
    }
}

// adaptive_mv_pred.c:973-976 / :978-981 block_center_x/y, verbatim (the l5
// amvp.cpp:953-961 twins; MI_SIZE_LOG2 = 2, the landed tables).
static int blockCenterXMd(int miCol, BlockSize bs) {
    const int bw = blockSizeWide[bs];
    return miCol * 4 + bw / 2 - 1;
}

static int blockCenterYMd(int miRow, BlockSize bs) {
    const int bh = blockSizeHigh[bs];
    return miRow * 4 + bh / 2 - 1;
}

// inter_prediction.h:201-205 integer_mv_precision, verbatim (the l5
// amvp.cpp:38-42 twin).
static void integerMvPrecisionMd(Mv* mv) {
    // round to nearest multiple of 8, ties (|rem|==4) toward zero
    mv->x = (mv->x + 3 + (mv->x < 0)) & ~7;
    mv->y = (mv->y + 3 + (mv->y < 0)) & ~7;
}

// svt_aom_gm_get_motion_vector_enc (adaptive_mv_pred.c:983-1036), verbatim
// over the WmParamsMd carry (the l5 amvp.cpp:967-997 twin).
Mv gmGetMotionVectorEncMd(const WmParamsMd& gm, std::int32_t allowHp, BlockSize bsize, std::int32_t miCol,
                          std::int32_t miRow, std::int32_t isInteger) {
    Mv res;
    if (gm.wmtype == IDENTITY_TT) {  // :988-991
        res.as_int = 0;
        return res;
    }
    if (gm.wmtype == TRANSLATION_TT) {  // :992-999
        // All global motion vectors are stored with WARPEDMODEL_PREC_BITS
        // (16) bits of fractional precision. After the right shifts, there
        // are 3 fractional bits of precision. If allow_hp is false, the
        // bottom bit is always zero. Note: the spec's assignments are
        // accidentally reversed, and this incorrect logic must be kept to
        // match the spec. (adaptive_mv_pred.c:994-999)
        constexpr int kGmTransOnlyPrecDiff = 16 - 3;  // definitions.h
        res.y = (std::int16_t)(gm.wmmat[0] >> kGmTransOnlyPrecDiff);
        res.x = (std::int16_t)(gm.wmmat[1] >> kGmTransOnlyPrecDiff);
    } else {  // :1000-1016
        const std::int32_t* mat = gm.wmmat;
        const int x = blockCenterXMd(miCol, bsize);
        const int y = blockCenterYMd(miRow, bsize);
        const int xc = (mat[2] - (1 << 16)) * x + mat[3] * y + mat[0];
        const int yc = mat[4] * x + (mat[5] - (1 << 16)) * y + mat[1];
        const int tx = convertToTransPrecMd(allowHp, xc);
        const int ty = convertToTransPrecMd(allowHp, yc);
        res.y = (std::int16_t)ty;
        res.x = (std::int16_t)tx;
    }
    if (isInteger) {  // :1017-1019
        integerMvPrecisionMd(&res);
    }
    return res;
}

// inject_global_candidates (:2641-2759, verbatim over the carriers). NOTE
// the :2704 bipred pruning exit is a RETURN, not a continue.
void injectGlobalCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                            std::uint32_t maxCanCount, const MvReferenceFrame* refFrameTypeArr,
                            std::uint32_t totRefFrameTypes, bool allowBipred, const WmParamsMd* globalMotion,
                            bool gmSkipIdentity, std::uint8_t allowHighPrecisionMv, BlockSize bsize,
                            std::uint32_t miRow, std::uint32_t miCol, bool doGlobal, CmpStore& cmpStore,
                            const InjCompCtrls& compCtrls, const std::uint8_t* wmSampleInfoNum,
                            const InjNsCtrls& nsCtrls, InjNsWalls& nsWalls, const RefPruningCtrls& pruning,
                            const RefFilteringRes filtering, InjectedMvCarrier& injected) {
    std::uint32_t candTotalCnt = (*candidateTotalCnt);  // :2644
    for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {  // :2648
        const MvReferenceFrame refPair = refFrameTypeArr[refIt];        // :2649
        MvReferenceFrame rf[2];
        av1SetRefFrame(rf, (std::int8_t)refPair);                       // :2651
        // single ref/list (:2653)
        if (rf[1] == NONE_FRAME_MV) {
            const MvReferenceFrame frameType = rf[0];                   // :2655
            const std::uint8_t listIdx = getListIdx(rf[0]);             // :2656
            const std::uint8_t refIdx = getRefFrameIdx(rf[0]);          // :2657
            if (!isValidUnipredRef(pruning, filtering, kGlobalGroupInj, listIdx, refIdx)) {  // :2659
                continue;
            }
            // Get gm params (:2662)
            const WmParamsMd gmParams = globalMotion[frameType];        // :2663
            if (gmSkipIdentity && gmParams.wmtype == IDENTITY_TT) {     // :2664
                continue;
            }
            const Mv toInjMv = gmGetMotionVectorEncMd(gmParams, allowHighPrecisionMv, bsize,  // :2667-2672
                                                      (std::int32_t)miCol, (std::int32_t)miRow, 0);
            InterInjectedCandidate* cand = &candArray[candTotalCnt];    // :2675
            cand->mode = GLOBALMV_PM;                                   // :2676
            cand->motionMode = SIMPLE_TRANSLATION;                      // :2677
            cand->isInterintraUsed = 0;                                 // :2678
            cand->wmParamsL0 = gmParams;                                // :2679
            cand->wmParamsL1 = gmParams;                                // :2680
            cand->useIntrabc = 0;                                       // :2681
            cand->skipModeAllowed = false;                              // :2682
            cand->mv[0] = (std::int32_t)toInjMv.as_int;                 // :2683
            cand->drlIndex = 0;                                         // :2684
            cand->refFrame[0] = rf[0];                                  // :2685
            cand->refFrame[1] = rf[1];                                  // :2686
            cand->numProjRef = wmSampleInfoNum[frameType];              // :2687
            incMdCandCntA4e(candTotalCnt, maxCanCount);                 // :2688
            const bool enableIi = true;                                 // :2690
            const bool enableObmc = false;                              // :2691
            const bool enableWarp = false;                              // :2692
            injNonSimpleModes(candArray, &candTotalCnt, maxCanCount, enableIi, enableWarp, enableObmc,
                              nsCtrls, pruning, filtering, nsWalls);    // :2693
            injected.injectedMvs[injected.injectedMvCount][0] =         // :2694
                (std::int32_t)toInjMv.as_int;
            injected.injectedRefTypes[injected.injectedMvCount] = frameType;  // :2695
            ++injected.injectedMvCount;                                 // :2696
        } else if (allowBipred) {                                       // :2697
            const std::uint8_t refIdx0 = getRefFrameIdx(rf[0]);         // :2698
            const std::uint8_t refIdx1 = getRefFrameIdx(rf[1]);         // :2699
            const std::uint8_t listIdx0 = getListIdx(rf[0]);            // :2700
            const std::uint8_t listIdx1 = getListIdx(rf[1]);            // :2701
            if (!isValidBipredRef(pruning, filtering, kGlobalGroupInj, listIdx0, refIdx0, listIdx1,
                                  refIdx1)) {  // :2703
                return;  // :2704 the reference returns, not continues
            }
            // Get gm params (:2706)
            const WmParamsMd gmParams0 =
                globalMotion[getRefFrameType(listIdx0, refIdx0)];       // :2707
            const WmParamsMd gmParams1 =
                globalMotion[getRefFrameType(listIdx1, refIdx1)];       // :2709
            if (gmSkipIdentity && (gmParams0.wmtype == IDENTITY_TT ||   // :2711
                                   gmParams1.wmtype == IDENTITY_TT)) {
                continue;
            }
            const Mv toInjMv0 = gmGetMotionVectorEncMd(gmParams0, allowHighPrecisionMv, bsize,  // :2715
                                                       (std::int32_t)miCol, (std::int32_t)miRow, 0);
            const Mv toInjMv1 = gmGetMotionVectorEncMd(gmParams1, allowHighPrecisionMv, bsize,  // :2722
                                                       (std::int32_t)miCol, (std::int32_t)miRow, 0);
            // av1RefFrameType carries the port's int32 twin (md_slices2.h:
            // 566); rf is MvReferenceFrame[2] = int8_t[2]. Casting it to
            // const int32_t* made rf[1] a 4-byte read starting one byte into a
            // 2-byte object (ASan stack-buffer-overflow at md_slices2.cpp:934
            // via the compound global branch, 2026-12-25). Widen as the other
            // callers do.
            const std::int32_t rfInt[2] = {(std::int32_t)rf[0], (std::int32_t)rf[1]};
            const std::int32_t toInjectRefType = av1RefFrameType(rfInt);  // :2728
            InterInjectedCandidate* cand = &candArray[candTotalCnt];    // :2730
            cand->useIntrabc = 0;                                       // :2731
            cand->skipModeAllowed = false;                              // :2732
            cand->mode = GLOBAL_GLOBALMV_PM;                            // :2733
            cand->motionMode = SIMPLE_TRANSLATION;                      // :2734
            cand->wmParamsL0 = gmParams0;                               // :2735
            cand->wmParamsL1 = gmParams1;                               // :2736
            cand->isInterintraUsed = 0;                                 // :2737
            cand->drlIndex = 0;                                         // :2738
            cand->refFrame[0] = rf[0];                                  // :2739
            cand->refFrame[1] = rf[1];                                  // :2740
            cand->mv[0] = (std::int32_t)toInjMv0.as_int;                // :2741
            cand->mv[1] = (std::int32_t)toInjMv1.as_int;                // :2742
            determineCompoundModeFromCarrier(cand);                     // :2743 (MD_COMP_AVG)
            incMdCandCntA4e(candTotalCnt, maxCanCount);                 // :2744
            if (doGlobal) {                                             // :2746
                cmpStore.pred0Cnt = 0;                                  // :2747
                cmpStore.pred1Cnt = 0;                                  // :2748
                injCompModes(candArray, &candTotalCnt, maxCanCount, compCtrls, bsize, pruning,
                             filtering);                                // :2749
            }
            injected.injectedMvs[injected.injectedMvCount][0] =         // :2751
                (std::int32_t)toInjMv0.as_int;
            injected.injectedMvs[injected.injectedMvCount][1] =         // :2752
                (std::int32_t)toInjMv1.as_int;
            injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;  // :2753
            ++injected.injectedMvCount;                                 // :2754
        }
    }
    // update the total number of candidates injected (:2758)
    (*candidateTotalCnt) = candTotalCnt;
}

// ---------------------------------------------------------------------------
// A4E-9: the inter-injection DISPATCH drivers (mode_decision.c:2873-2957).
// ---------------------------------------------------------------------------

// inject_inter_candidates_light_pd1 (:2873-2901, verbatim over the
// carriers).
void injectInterCandidatesLightPd1(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt,
                                   const InjInterDriver& d, bool newNearestInjection, bool injectNewMe,
                                   bool isMotionModeSwitchable, bool& countOverlappableCalled,
                                   bool& initWmSamplesCalled, InjNsCtrls& nsCtrls) {
    // Bipred prediction is only allowed when both dimensions are > 4 and the
    // frame-header reference mode allows it. See AV1 spec 5.11.25
    // (:2878-2880; CONFIG_ENABLE_INTER_COMPOUND is live = 1).
    const bool allowBipred = d.referenceMode != 0 /* SINGLE_REFERENCE */ &&
        blockSizeWide[d.bsize] != 4 && blockSizeHigh[d.bsize] != 4;
    // Needed in case WM/OBMC is on at the frame level (even though not used
    // in light-PD1 path) (:2881-2889)
    if (isMotionModeSwitchable) {
        // the svt_av1_count_overlappable_neighbors wall - the mi_row/mi_col
        // pair and the blk_ptr->overlappable_neighbors write stay parked
        // with the wall.
        countOverlappableCalled = true;  // :2885
    } else {
        // Overlappable neighbours only needed for non-"SIMPLE_TRANSLATION"
        // candidates (:2887-2888)
        nsCtrls.overlappableNeighbors = 0;
    }
    initWmSamplesCalled = true;  // :2890 the svt_aom_init_wm_samples wall
    // Inject MVP candidates (:2891-2895)
    if (newNearestInjection &&
        !(d.isIntraBordered && d.useNeighbouringEnabled)) {
        injectMvpCandidatesIiLightPd1(candArray, candTotCnt, d.maxCanCount, d.refMvStack, d.refMvCount,
                                      d.refFrameTypeArr, d.totRefFrameTypes, allowBipred, d.wmSampleInfoNum,
                                      d.lpd1MvpBestMeList, d.meResults, d.meBlockOffset, d.meCandOffset,
                                      d.nearCountCtrlEnabled, d.nearCount, d.nearNearCount, d.skipModeFlag,
                                      d.skipRefIdx0, d.skipRefIdx1, d.losslessSegment, *d.injected);
    }
    // Inject ME candidates (:2897-2900)
    if (injectNewMe) {
        injectNewCandidatesLightPd1(candArray, candTotCnt, d.maxCanCount, d.meResults, d.meBlockOffset,
                                    d.meCandOffset, d.sbMeMv, d.refMvStack, d.refMvCount, *d.chooseBest,
                                    d.wmSampleInfoNum, d.reduceUnipredCandidates, allowBipred,
                                    d.isIntraBordered, d.useNeighbouringEnabled,
                                    (bool)d.injected->corruptedMvCheck, *d.injected);
    }
}

// svt_aom_inject_inter_candidates (:2903-2957, verbatim over the carriers).
void injectInterCandidates(InterInjectedCandidate* candArray, std::uint32_t* candTotCnt, const InjInterDriver& d,
                           bool newNearestInjection, bool newNearestNearCombInjection, bool injectNewMe,
                           bool globalMvInjection, bool injectNewPme, bool updatedEnablePme,
                           bool& precomputeObmcCalled, bool& initWmSamplesCalled,
                           const ObmcCtrlsCarrier& obmcCtrls, bool isMotionModeSwitchable,
                           std::int32_t forceIntegerMv, TransformationType gmTypeRf0, InjNsCtrls& nsCtrls) {
    // Bipred prediction is only allowed when both dimensions are > 4 and the
    // frame-header reference mode allows it. See AV1 spec 5.11.25
    // (:2908-2910; CONFIG_ENABLE_INTER_COMPOUND is live = 1).
    const bool allowBipred = d.referenceMode != 0 /* SINGLE_REFERENCE */ &&
        blockSizeWide[d.bsize] != 4 && blockSizeHigh[d.bsize] != 4;
    // the svt_av1_count_overlappable_neighbors wall (:2915) - parked with
    // the wall (the blk_ptr write).
    initWmSamplesCalled = true;  // :2916 the svt_aom_init_wm_samples wall
    if (obmcCtrls.enabled && obmcCtrls.refineLevel == 0) {  // :2918 (CONFIG_ENABLE_OBMC live)
        const bool isObmcAllowed =
            obmcMotionModeAllowed(obmcCtrls, isMotionModeSwitchable, forceIntegerMv, gmTypeRf0,
                                  nsCtrls.overlappableNeighbors, d.bsize, 1, (MvReferenceFrame)-1,
                                  NEWMV_PM) == OBMC_CAUSAL;  // :2919-2920
        if (isObmcAllowed) {
            precomputeObmcCalled = true;  // :2922 the svt_aom_precompute_obmc_data wall
        }
    }
    // MVP (:2926-2932)
    if (newNearestInjection &&
        !(d.isIntraBordered && d.useNeighbouringEnabled)) {
        injectMvpCandidatesIi(candArray, candTotCnt, d.maxCanCount, d.refFrameTypeArr, d.totRefFrameTypes,
                              d.refMvStack, d.refMvCount, allowBipred, d.nearCountCtrlEnabled, d.nearCount,
                              d.nearNearCount, d.skipModeFlag, d.skipRefIdx0, d.skipRefIdx1, d.losslessSegment,
                              d.doNearestNearest, d.doNearNear, *d.cmpStore, *d.compCtrls, d.bsize,
                              d.wmSampleInfoNum, *d.nsCtrls, *d.nsWalls, *d.pruning, d.filtering,
                              *d.injected);
    }
    // NEAREST_NEWMV, NEW_NEARESTMV, NEAR_NEWMV, NEW_NEARMV (:2933-2938)
    if (newNearestNearCombInjection && allowBipred) {
        injectNewNearestNewCombCandidates(candArray, candTotCnt, d.maxCanCount, d.refFrameTypeArr,
                                          d.totRefFrameTypes, d.refMvStack, d.refMvCount, d.sbMeMv,
                                          d.meResults, d.meBlockOffset, d.meCandOffset,
                                          d.newNearestNearCombInjection, d.doNearestNearNew, *d.cmpStore,
                                          *d.compCtrls, d.bsize, *d.pruning, d.filtering, *d.injected);
    }
    if (injectNewMe) {  // :2939-2941
        injectNewCandidates(candArray, candTotCnt, d.maxCanCount, d.meResults, d.meBlockOffset, d.meCandOffset,
                            d.reduceUnipredCandidates != 0, allowBipred,
                            d.isIntraBordered && d.useNeighbouringEnabled, d.sbMeMv, d.refMvStack,
                            d.refMvCount, *d.chooseBest, d.wmSampleInfoNum, d.doMe, *d.cmpStore,
                            *d.compCtrls, d.bsize, *d.nsCtrls, *d.nsWalls, *d.pruning, d.filtering,
                            *d.injected);
    }
    if (globalMvInjection) {  // :2942-2944
        injectGlobalCandidates(candArray, candTotCnt, d.maxCanCount, d.refFrameTypeArr, d.totRefFrameTypes,
                               allowBipred, d.globalMotion, d.gmSkipIdentity, d.allowHighPrecisionMv, d.bsize,
                               d.miRow, d.miCol, d.doGlobal, *d.cmpStore, *d.compCtrls, d.wmSampleInfoNum,
                               *d.nsCtrls, *d.nsWalls, *d.pruning, d.filtering, *d.injected);
    }
    if (d.bipred3x3->enabled && allowBipred) {  // :2945-2947
        bipred3x3CandidatesInjection(candArray, candTotCnt, d.maxCanCount, d.meResults, d.meBlockOffset,
                                     d.meCandOffset, d.allowHighPrecisionMv, d.sbMeMv, *d.bipred3x3,
                                     d.postSubpelMeMvCost, d.do3x3Bi, *d.cmpStore, *d.compCtrls, d.bsize,
                                     d.refMvStack, d.refMvCount, *d.chooseBest, *d.pruning, d.filtering,
                                     *d.injected);
    }
    if (d.unipred3x3Injection) {  // :2949-2951
        unipred3x3CandidatesInjection(candArray, candTotCnt, d.maxCanCount, d.meResults, d.meBlockOffset,
                                      d.meCandOffset, d.allowHighPrecisionMv, d.sbMeMv,
                                      d.unipred3x3Injection, d.refMvStack, d.refMvCount, *d.chooseBest,
                                      d.wmSampleInfoNum, *d.nsCtrls, *d.nsWalls, *d.pruning, d.filtering,
                                      *d.injected);
    }
    // determine when to inject pme candidates based on size and resolution of
    // block (:2953-2956)
    if (injectNewPme && updatedEnablePme) {
        injectPmeCandidates(candArray, candTotCnt, d.maxCanCount, d.refFrameTypeArr, d.totRefFrameTypes,
                            d.validPmeMv, d.bestPmeMv, allowBipred, d.refMvStack, d.refMvCount,
                            *d.chooseBest, d.wmSampleInfoNum, (bool)d.injected->corruptedMvCheck, d.doPme,
                            *d.injected, *d.wallCalls);
    }
}

// ---------------------------------------------------------------------------
// A4E-10: inject_palette_candidates (:3404-3476) + eliminate_candidate
// (:3478-3487) + reject_candidate_sframe (:3544-3562).
// ---------------------------------------------------------------------------

// inject_palette_candidates (:3404-3476, verbatim over the carriers).
void injectPaletteCandidates(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCnt,
                             std::uint32_t maxCanCount, bool isInterSlice, std::uint32_t mdMeDist,
                             std::uint32_t mdPmeDist, BlockSize bsize, const std::uint8_t* paletteSizeArray0,
                             std::uint32_t totPaletteCands, const void* paletteCandArray, std::size_t paletteInfoStride,
                             bool indUvAvail,
                             const std::int32_t* bestUvMode, const std::int32_t* bestUvAngle,
                             bool isLosslessSegment, std::int32_t reducedTxSet) {
    // FTR_RTC_INTER_PALETTE = 1 (EbDebugMacros.h:37): skip the palette
    // search on inter blocks where inter prediction is essentially perfect
    // (:3405-3426).
    if (isInterSlice) {
        std::uint32_t bestMe = (std::uint32_t)~0;
        if (mdMeDist != (std::uint32_t)~0) {          // :3413
            bestMe = mdMeDist;
        }
        if (mdPmeDist != (std::uint32_t)~0 && mdPmeDist < bestMe) {  // :3416
            bestMe = mdPmeDist;
        }
        if (bestMe != (std::uint32_t)~0) {
            const std::uint32_t perPix =
                bestMe / (blockSizeWide[bsize] * blockSizeHigh[bsize]);  // :3420
            if (perPix <= RTC_INTER_PALETTE_RES_FLOOR) {  // :3421
                return;
            }
        }
    }
    std::uint32_t canTotalCnt = *candidateTotalCnt;       // :3427
    const std::int32_t txSizeUv = maxUvTxsize(bsize, 1, 1);  // :3429
    // the search_palette_luma wall (:3435) - its OUTPUTS (the palette-size
    // array and the count) thread as the flat carriers; the search itself
    // is the l13 palette wall.
    for (std::uint32_t candI = 0; candI < totPaletteCands; ++candI) {  // :3437
        InterInjectedCandidate* cand = &candArray[canTotalCnt];            // :3438
        cand->isInterintraUsed = 0;                                        // :3439
        cand->paletteSize[0] = paletteSizeArray0[candI];                   // :3440
        // Palette is not supported for chroma (:3441-3442)
        cand->paletteSize[1] = 0;
        cand->paletteInfo = (const char*)paletteCandArray + candI * paletteInfoStride;  // :3443
        //to re check these fields (:3445-3446)
        cand->skipModeAllowed = false;
        cand->mode = DC_PRED_PM;                                           // :3447
        cand->useIntrabc = 0;                                              // :3448
        cand->filterIntraMode = FILTER_INTRA_MODE_COUNT;                   // :3450
        cand->angleDelta[0] = 0;                                           // :3451
        // Palette is not supported for chroma mode, so we can set the intra
        // chroma mode to anything (:3452-3455)
        cand->uvMode = indUvAvail ? bestUvMode[DC_PRED_PM]
                                  : intraLumaToChroma[DC_PRED_PM];
        cand->angleDelta[1] = indUvAvail ? bestUvAngle[DC_PRED_PM]
                                         : cand->angleDelta[0];            // :3456-3457
        cand->cflAlphaSigns = 0;                                           // :3458
        cand->cflAlphaIdx = 0;                                             // :3459
        cand->transformType = 0;                                           // :3460 (DCT_DCT)
        cand->transformTypeUv = getIntraUvTxType(cand->uvMode, txSizeUv,   // :3461-3462
                                                 reducedTxSet);
        if (isLosslessSegment && cand->transformTypeUv != 0 /* DCT_DCT */) {  // :3463
            continue;
        }
        cand->refFrame[0] = INTRA_FRAME_MV;                                // :3466
        cand->refFrame[1] = NONE_FRAME_MV;                                 // :3467
        cand->motionMode = SIMPLE_TRANSLATION;                             // :3468
        incMdCandCntA4e(canTotalCnt, maxCanCount);                         // :3469
    }
    // update the total number of candidates injected (:3473)
    (*candidateTotalCnt) = canTotalCnt;
}

// eliminate_candidate_based_on_pme_me_results (:3478-3487, verbatim over
// the carriers).
void eliminateCandidateBasedOnPmeMeResults(std::uint32_t mdMeDist, std::uint32_t mdPmeDist,
                                           std::uint32_t dcOnlyTh, BlockSize bsize, bool& dcCandOnlyFlag) {
    if (mdPmeDist != (std::uint32_t)~0 || mdMeDist != (std::uint32_t)~0) {  // :3479
        std::uint32_t th = dcOnlyTh;                                        // :3480
        th *= blockSizeHigh[bsize] * blockSizeWide[bsize];                  // :3481
        const std::uint32_t bestMeDistotion = mdPmeDist < mdMeDist ? mdPmeDist : mdMeDist;  // :3482
        if (bestMeDistotion < th) {                                         // :3483
            dcCandOnlyFlag = true;                                          // :3484
        }
    }
}

// reject_candidate_sframe (:3544-3562, verbatim over the carriers).
std::uint32_t rejectCandidateSframe(InterInjectedCandidate* candArray, std::uint32_t candTotalCnt,
                                    const MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                                    std::uint32_t maxCanCount,
                                    const CandidateMv refMvStack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD],
                                    const std::uint8_t* refMvCount, const ChooseBestMvCtx& chooseBest,
                                    const std::uint8_t* wmSampleInfoNum) {
    for (std::uint32_t i = 0; i < candTotalCnt;) {                          // :3545
        const MvReferenceFrame rf[2] = {(MvReferenceFrame)candArray[i].refFrame[0],
                                        (MvReferenceFrame)candArray[i].refFrame[1]};
        if (!validRefFrameType(rf, refFrameTypeArr, (std::uint8_t)totRefFrameTypes)) {  // :3546
            for (std::uint32_t j = i; j < candTotalCnt; j++) {              // :3548
                // the reference copies cand[j+1] - one PAST the last valid
                // slot (within the real fast_cand_array); the port reads the
                // same slot.
                candArray[j] = candArray[j + 1];                            // :3549
            }
            candTotalCnt--;
            continue;
        }
        i++;
    }
    // zero candidate in fast cand array risks in md stage 0, add a candidate
    // from ref list1 as backup (:3556-3559)
    if (candTotalCnt == 0) {
        injectSframeBackupCandidate(candArray, &candTotalCnt, maxCanCount, refMvStack, refMvCount,
                                    chooseBest, wmSampleInfoNum, false);
    }
    return candTotalCnt;                                                    // :3561
}

// ---------------------------------------------------------------------------
// A4E-11: generate_md_stage_0_cand_pd0 (:3564-3591) + _light_pd1
// (:3596-3632).
// ---------------------------------------------------------------------------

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
                                     const std::uint8_t* wmSampleInfoNum) {
    // const SliceType slice_type = pcs->slice_type (:3566)
    std::uint32_t candTotalCnt = 0;  // :3567
    // Intra (:3569-3572): the inject_intra_candidates_pd0 wall - the landed
    // RE4 twin writes the InjectedCandidate carrier; its production (1) and
    // its candidate writes stay parked with the wall.
    if (sqSize < 128 && enableIntra) {
        candTotalCnt += 1;  // :3571 the wall's production
    }
    if (isInterSlice) {  // :3574
        injectInterCandidatesPd0(candArray, &candTotalCnt, maxCanCount, meResults, meBlockOffset, meCandOffset,
                                 maxRefs, maxL0, pd0Level, (ReferenceMode)referenceMode, pd0Bsize);
    }
    // For I_SLICE, DC is always injected ... (:3578-3582)
    if (isInterSlice && candTotalCnt == 0) {
        if (zzBackupWallInjects) {  // :3581 the inject_zz_backup_candidate wall
            candTotalCnt += 1;
        }
    }
    if (sframeRefPruned) {  // :3584
        candTotalCnt = rejectCandidateSframe(candArray, candTotalCnt, refFrameTypeArr, totRefFrameTypes,
                                             maxCanCount, refMvStack, refMvCount, chooseBest,
                                             wmSampleInfoNum);  // :3585
    }
    *candidateTotalCount = candTotalCnt;  // :3588
    return 0;                             // :3590 EB_ErrorNone
}

void generateMdStage0CandLightPd1(InterInjectedCandidate* candArray, std::uint32_t* candidateTotalCount,
                                  std::uint32_t maxCanCount, bool isInterSlice, bool enableIntra,
                                  std::uint32_t sqSize, InjectedMvCarrier& injected, const InjInterDriver& d,
                                  bool newNearestInjection, bool isMotionModeSwitchable,
                                  bool& countOverlappableCalled, bool& initWmSamplesCalled, InjNsCtrls& nsCtrls,
                                  bool intraModeEndIsDc, const DcOnlyCarrier& dcCarrier, bool candElimEnabled,
                                  std::uint32_t mdMeDist, std::uint32_t dcOnlyTh, std::uint32_t intraWallCount,
                                  bool zzBackupWallInjects, bool sframeRefPruned, bool& intraWallDcOnly) {
    // Reset duplicates variables (:3600-3602)
    injected.injectedMvCount = 0;
    // inject_new_me = 1 - the driver gate reads it as the caller's
    // injectNewMe argument (the A4E-9 light driver takes it flat).
    std::uint32_t candTotalCnt = 0;  // :3599
    if (isInterSlice) {  // :3603
        injectInterCandidatesLightPd1(candArray, &candTotalCnt, d, newNearestInjection, true /* inject_new_me */,
                                      isMotionModeSwitchable, countOverlappableCalled, initWmSamplesCalled,
                                      nsCtrls);  // :3604
    }
    // Intra (:3606-3619)
    if (enableIntra && sqSize < 128) {
        bool dcCandOnlyFlag =
            intraModeEndIsDc || isDcOnlySafe(dcCarrier) != 0;  // :3609
        if (candElimEnabled && !dcCandOnlyFlag &&
            mdMeDist != (std::uint32_t)~0) {  // :3610-3611
            std::uint32_t th = dcOnlyTh;      // :3612
            th *= blockSizeHigh[d.bsize] * blockSizeWide[d.bsize];  // :3613
            if (mdMeDist < th) {              // :3614
                dcCandOnlyFlag = true;
            }
        }
        // the inject_intra_candidates wall (:3618) - the landed RE4 twin's
        // production threads as the count and its dc_cand_only_flag INPUT as
        // the out-flag.
        intraWallDcOnly = dcCandOnlyFlag;
        candTotalCnt += intraWallCount;
    }
    // For I_SLICE, DC is always injected ... (:3621-3625)
    if (isInterSlice && candTotalCnt == 0) {
        if (zzBackupWallInjects) {  // :3624 the inject_zz_backup_candidate wall
            candTotalCnt += 1;
        }
    }
    if (sframeRefPruned) {  // :3627
        candTotalCnt = rejectCandidateSframe(candArray, candTotalCnt, d.refFrameTypeArr, d.totRefFrameTypes,
                                             maxCanCount, d.refMvStack, d.refMvCount, *d.chooseBest,
                                             d.wmSampleInfoNum);  // :3628
    }
    *candidateTotalCount = candTotalCnt;  // :3631
}

// ---------------------------------------------------------------------------
// A4E-12: the classification walk (:3707-3743) + generate_md_stage_0_cand
// (:3634-3745).
// ---------------------------------------------------------------------------

// is_intra_mode (definitions.h:1595): mode <= PAETH_PRED - the landed enum
// spells INTRA_MODES = PAETH_PRED + 1.
static bool isIntraModeMd(std::int32_t mode) {
    return mode < INTRA_MODES;
}

void classifyStage0Candidates(InterInjectedCandidate* candArray, std::uint32_t candTotalCnt,
                              std::uint32_t mdStage0Count[kCandClassTotalInj], bool mergeInterCands) {
    std::memset(mdStage0Count, 0, kCandClassTotalInj * sizeof(std::uint32_t));  // :3707
    for (std::uint32_t candI = 0; candI < candTotalCnt; candI++) {              // :3716
        InterInjectedCandidate* cand = &candArray[candI];                       // :3717
        if (isIntraModeMd(cand->mode)) {                                        // :3718
            // Intra prediction (:3719)
            if ((cand->paletteInfo == nullptr || cand->paletteSize[0] == 0) &&  // :3720
                cand->useIntrabc == 0) {
                cand->candClass = 0; /* CAND_CLASS_0 */                         // :3721
                mdStage0Count[0]++;                                             // :3722
            } else if (cand->useIntrabc == 0) {                                 // :3723
                // Palette Prediction (:3724)
                cand->candClass = 3; /* CAND_CLASS_3 */                         // :3725
                mdStage0Count[3]++;                                             // :3726
            } else {
                // Intra-BC Prediction (:3728)
                cand->candClass = 4; /* CAND_CLASS_4 */                         // :3729
                mdStage0Count[4]++;                                             // :3730
            }
        } else {  // INTER (:3732)
            if (cand->mode == NEWMV_PM || cand->mode == NEW_NEWMV_PM || mergeInterCands) {  // :3733
                // MV Prediction (:3734)
                cand->candClass = 2; /* CAND_CLASS_2 */                         // :3735
                mdStage0Count[2]++;                                             // :3736
            } else {
                // MVP Prediction (:3738)
                cand->candClass = 1; /* CAND_CLASS_1 */                         // :3739
                mdStage0Count[1]++;                                             // :3740
            }
        }
    }
}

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
    const void* paletteCandArray, std::size_t paletteStride, std::int32_t reducedTxSet) {
    // Reset duplicates variables (:3639-3642)
    injected.injectedMvCount = 0;
    std::uint32_t candTotalCnt = 0;  // :3638
    // Intra (:3644-3691)
    if (enableIntra) {  // :3645
        bool dcCandOnlyFlag =
            intraModeEndIsDc || isDcOnlySafe(dcCarrier) != 0;  // :3646
        if (candElimEnabled) {                                 // :3647
            eliminateCandidateBasedOnPmeMeResults(mdMeDist, mdPmeDist, dcOnlyTh, d.bsize,
                                                  dcCandOnlyFlag);  // :3648
        }
        if (sqSize < 128) {                                     // :3650
            // the inject_intra_candidates wall (:3651)
            intraWallDcOnly = dcCandOnlyFlag;
            candTotalCnt += intraWallCount;
        }
        if (filterIntraEnabled && filterIntraAllowed) {         // :3653
            // the inject_filter_intra_candidates wall (:3654)
            candTotalCnt += filterIntraWallCount;
        }
        bool evalIntrabc = true;                                // :3657
        if (allowPalette) {                                     // :3659
            const std::uint32_t paletteStartCnt = candTotalCnt;  // :3660
            injectPaletteCandidates(candArray, &candTotalCnt, maxCanCount, isInterSlice, mdMeDist,
                                    mdPmeDist, d.bsize, paletteSizeArray0, paletteWallCount,
                                    paletteCandArray, paletteStride, paletteIndUvAvail,
                                    paletteBestUvMode, paletteBestUvAngle, d.losslessSegment,
                                    reducedTxSet);  // :3662
            evalIntrabc = candTotalCnt > paletteStartCnt;                // :3664
        }
        evalIntrabcOut = evalIntrabc;
        if (mdAllowIntrabc) {                                   // :3667
            if (!paletteHint || evalIntrabc) {                  // :3668
                bool doIntraBc = true;                          // :3669
                // the PC_TREE gating wall (:3671-3684) threads as the
                // pcTreeGatePass flag (the parent's use_intrabc read stays
                // parked with the wall).
                if (!pcTreeGatePass) {
                    doIntraBc = false;
                }
                if (doIntraBc) {
                    // the inject_intra_bc_candidates wall (:3687)
                    candTotalCnt += intrabcWallCount;
                }
            }
        }
    }
    if (isInterSlice) {  // :3692
        injectInterCandidates(candArray, &candTotalCnt, d, newNearestInjection, newNearestNearCombInjection,
                              injectNewMe, globalMvInjection, injectNewPme, updatedEnablePme,
                              precomputeObmcCalled, initWmSamplesCalled, obmcCtrls, isMotionModeSwitchable,
                              forceIntegerMv, gmTypeRf0, nsCtrls);  // :3693
    }
    // For I_SLICE, DC is always injected ... (:3695-3699)
    if (isInterSlice && candTotalCnt == 0) {
        if (zzBackupWallInjects) {  // :3698 the inject_zz_backup_candidate wall
            candTotalCnt += 1;
        }
    }
    if (sframeRefPruned) {  // :3701
        candTotalCnt = rejectCandidateSframe(candArray, candTotalCnt, d.refFrameTypeArr, d.totRefFrameTypes,
                                             maxCanCount, d.refMvStack, d.refMvCount, *d.chooseBest,
                                             d.wmSampleInfoNum);  // :3702
    }
    *candidateTotalCount = candTotalCnt;  // :3705
    // the merge_inter_cands derivation (:3708-3714)
    bool mergeInterCands = false;
    if (mergeInterCandsMult != (std::uint8_t)~0) {  // :3709
        const std::uint16_t th =
            (std::uint16_t)((mergeInterCandsMult * (63 - qp)) >> 1);  // :3710
        const std::uint32_t bestDist = mdMeDist < mdPmeDist ? mdMeDist : mdPmeDist;  // :3711
        if ((bestDist / (blockSizeWide[d.bsize] * blockSizeHigh[d.bsize])) < th) {  // :3711
            mergeInterCands = true;
        }
    }
    classifyStage0Candidates(candArray, candTotalCnt, mdStage0Count, mergeInterCands);  // :3716
    return 0;  // :3744 EB_ErrorNone
}

// ---------------------------------------------------------------------------
// A4E-13: the md_config_process.c pure config derivations + the MV-rate
// fill (md_config_process.c:183-213, :383-398, :623-681 +
// md_rate_estimation.c:449-479).
// ---------------------------------------------------------------------------

// aom_get_qmlevel (:183-186, verbatim).
std::int32_t aomGetQmlevel(std::int32_t qindex, std::int32_t first, std::int32_t last) {
    // mapping qindex(0, 255) to QM level(first, last)
    return first + (qindex * (last + 1 - first)) / kQindexRangeMd;
}

// svt_av1_still_get_qmlevel (:189-213, verbatim).
std::int32_t stillGetQmlevel(std::int32_t qindex, std::int32_t min, std::int32_t max) {
    // Polynomial coefficients
    static const double coeffs[] = {1.10464272e-14,
                                    -9.78597634e-12,
                                    3.46261763e-09,
                                    -6.26759877e-07,
                                    6.10876647e-05,
                                    -3.04942759e-03,
                                    4.79930113e-02,
                                    9.86922373e+00};
    // Degree of the polynomial
    const int degree = 7;

    double result  = 0.0;
    double q_power = 1.0;
    for (int coeffIdx = degree; coeffIdx >= 0; coeffIdx--) {
        result += coeffs[coeffIdx] * q_power;
        q_power *= qindex;
    }

    const int qmLevel = (int)std::round(result);

    // Clamp the result to the (min, max)
    return qmLevel < min ? min : (qmLevel > max ? max : qmLevel);
}

// derive_intra_coeff_level (:623-652, verbatim over the carriers; the pcs
// reads thread as the three flat params).
InputCoeffLvlMd deriveIntraCoeffLevel(std::uint64_t picAvgVariance, std::int32_t qp,
                                      ResolutionRange inputResolution) {
    const std::uint64_t cmplx = picAvgVariance / (std::uint64_t)(qp > 1 ? qp : 1);  // :624
    std::uint64_t coeffVlowLevelTh = 25;   // COEFF_LVL_INTRA_TH_0 (definitions.h:254)
    std::uint64_t coeffLowLevelTh  = 50;   // COEFF_LVL_INTRA_TH_1 (:255)
    std::uint64_t coeffHighLevelTh = 150;  // COEFF_LVL_INTRA_TH_2 (:256)

    if (inputResolution == INPUT_SIZE_240p_RANGE) {      // :630
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.7);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.7);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.7);
    } else if (inputResolution <= INPUT_SIZE_480p_RANGE) {  // :634
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.3);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.3);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.3);
    } else if (inputResolution <= INPUT_SIZE_720p_RANGE) {  // :638
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.2);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.2);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.2);
    }

    InputCoeffLvlMd lvl = NORMAL_LVL_MD;  // :644
    if (cmplx < coeffVlowLevelTh) {       // :645
        lvl = VLOW_LVL_MD;
    } else if (cmplx < coeffLowLevelTh) {  // :647
        lvl = LOW_LVL_MD;
    } else if (cmplx > coeffHighLevelTh) {  // :649
        lvl = HIGH_LVL_MD;
    }
    return lvl;
}

// derive_inter_coeff_level (:654-681, verbatim over the carriers).
InputCoeffLvlMd deriveInterCoeffLevel(std::uint64_t normMeDist, std::int32_t qp,
                                      ResolutionRange inputResolution) {
    const std::uint64_t cmplx = normMeDist / (std::uint64_t)(qp > 1 ? qp : 1);  // :655
    std::uint64_t coeffVlowLevelTh = 5833 / 96;   // COEFF_LVL_INTER_TH_0 (definitions.h:258)
    std::uint64_t coeffLowLevelTh  = 5833 / 48;   // COEFF_LVL_INTER_TH_1 (:259)
    std::uint64_t coeffHighLevelTh = 16666 / 48;  // COEFF_LVL_INTER_TH_2 (:260)
    if (inputResolution == INPUT_SIZE_240p_RANGE) {      // :659
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.7);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.7);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.7);
    } else if (inputResolution <= INPUT_SIZE_480p_RANGE) {  // :663
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.3);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.3);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.3);
    } else if (inputResolution <= INPUT_SIZE_720p_RANGE) {  // :667
        coeffVlowLevelTh = (std::uint64_t)((double)coeffVlowLevelTh * 1.2);
        coeffLowLevelTh  = (std::uint64_t)((double)coeffLowLevelTh * 1.2);
        coeffHighLevelTh = (std::uint64_t)((double)coeffHighLevelTh * 1.2);
    }

    InputCoeffLvlMd lvl = NORMAL_LVL_MD;  // :673
    if (cmplx < coeffVlowLevelTh) {       // :674
        lvl = VLOW_LVL_MD;
    } else if (cmplx < coeffLowLevelTh) {  // :676
        lvl = LOW_LVL_MD;
    } else if (cmplx > coeffHighLevelTh) {  // :678
        lvl = HIGH_LVL_MD;
    }
    return lvl;
}

// get_relative_dist (:383-398, verbatim; the landed twin is l5 amvp.cpp
// getRelativeDist - module-boundary duplication, the l7-l13 precedent).
std::int32_t getRelativeDistMd(const OrderHintInfoMd* oh, std::int32_t a, std::int32_t b) {
    if (!oh->enableOrderHint) {  // :384
        return 0;
    }

    const int bits = oh->orderHintBits;  // :388

    int diff = a - b;                    // :394
    const int m = 1 << (bits - 1);       // :395
    diff = (diff & (m - 1)) - (diff & m);  // :396
    return diff;                         // :397
}

// svt_aom_estimate_mv_rate (md_rate_estimation.c:449-479, verbatim over the
// carrier).
void estimateMvRate(NmvRateCtx* ctx, bool approxInterRate, bool allowHighPrecisionMv, bool allowIntrabc,
                    const NmvContext* nmvc, const NmvContext* ndvc) {
    if (approxInterRate) {  // :450
        std::memset(ctx->nmvVecCost, 0, sizeof(std::int32_t) * MV_JOINTS);            // :451
        std::memset(ctx->nmvCosts, 0, sizeof(std::int32_t) * MV_VALS * 2);            // :452
        ctx->nmvCostStack[0] = &ctx->nmvCosts[0][MV_MAX];                             // :453
        ctx->nmvCostStack[1] = &ctx->nmvCosts[1][MV_MAX];                             // :454
        return;
    }
    const std::uint8_t allowHp = allowHighPrecisionMv ? 1 : 0;                        // :465
    std::int32_t* nmvCost[2] = {&ctx->nmvCosts[0][MV_MAX], &ctx->nmvCosts[1][MV_MAX]};   // :457-458
    std::int32_t* nmvCostHp[2] = {&ctx->nmvCostsHp[0][MV_MAX], &ctx->nmvCostsHp[1][MV_MAX]};  // :459-460
    buildNmvCostTable(ctx->nmvVecCost,                                                // :466
                      allowHp ? nmvCostHp : nmvCost,
                      nmvc, allowHp ? MvSubpelHighPrecision : MvSubpelLowPrecision);
    ctx->nmvCostStack[0] = allowHp ? &ctx->nmvCostsHp[0][MV_MAX]                      // :470
                                   : &ctx->nmvCosts[0][MV_MAX];
    ctx->nmvCostStack[1] = allowHp ? &ctx->nmvCostsHp[1][MV_MAX]                      // :472
                                   : &ctx->nmvCosts[1][MV_MAX];
    if (allowIntrabc) {  // :475
        std::int32_t* dvCost[2] = {&ctx->dvCost[0][MV_MAX], &ctx->dvCost[1][MV_MAX]};  // :476
        buildNmvCostTable(ctx->dvJointCost, dvCost, ndvc, MvSubpelNone);               // :477
    }
}

// P2-6: md_config_process.c:297-331 init_frame_rate_tables, the derivation
// tail (see md_inject.h for the named selection split and the NmvRateCtx
// carry). :318-324 syntax rate, :326 MV rate, :328-330 the rdoq/rate_est-gated
// coefficient rate.
void initFrameRateTables(const FrameRateTableIn& in, MdRateEstimationContext* me, const FcSyntaxCdfs* fc,
                         const FcTokenCdfs* token, NmvRateCtx* mvRate, const NmvContext* nmvc,
                         const NmvContext* ndvc) {
    estimateSyntaxRate(me, in.isISlice, in.filterIntraLevel, in.allowScreenContentTools, in.enableRestoration,
                       in.allowIntrabc, fc);
    estimateMvRate(mvRate, in.approxInterRate, in.allowHighPrecisionMv, in.allowIntrabc, nmvc, ndvc);
    if (in.estimateCoefficients) {
        estimateCoefficientsRate(me, token);
    }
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
