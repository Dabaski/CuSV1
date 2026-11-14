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
