// l16_rdo A4E tests - the mode_decision.c INJECTION REMAINDER surface (the
// inj_*/3x3/mvp/comb/new/global/master injectors A4M-10..13 did not land) +
// the md_config_process.c config derivations.
// Independent oracles transcribe the reference arithmetic in the test (a
// second transcription of the cited span); every expectation cites the
// reference line it derives from. Poisoned carriers throughout: every array
// starts at a poison value and the assertions check the exact writes.
#include <doctest.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "md_inject.h"

using l16_rdo::InterInjectedCandidate;
using l16_rdo::InjectedMvCarrier;
using l16_rdo::InjCompCtrls;
using l16_rdo::injCompModes;
using l16_rdo::SkipCompXdCarrier;
using l16_rdo::BlockSize;
using l16_rdo::BLOCK_4X4;
using l16_rdo::BLOCK_8X8;
using l16_rdo::BLOCK_16X16;
using l16_rdo::LAST_FRAME_MV;
using l16_rdo::ALTREF_FRAME_MV;
using l16_rdo::NONE_FRAME_MV;

namespace {

// INTER_COMP_GROUP (md_process.h:65-80, the 11th enumerator).
constexpr std::uint8_t kInterCompGroup = 10;

// The poison value for the candidate fields the injectors are expected to
// overwrite; an assertion on a missed write reads the poison, not zero.
constexpr std::int32_t kPoison = -12345;

// Poison every field of the array, then place the AVG candidate (the
// injector contract: the previously injected candidate,
// mode_decision.c:1064-1067).
void poisonArray(InterInjectedCandidate* cands, std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; i++) {
        InterInjectedCandidate& c = cands[i];
        c.mode = kPoison;
        c.motionMode = kPoison;
        c.skipModeAllowed = true;  // poison true: a missed write stays true
        c.drlIndex = 0x7f;
        c.refFrame[0] = kPoison;
        c.refFrame[1] = kPoison;
        c.mv[0] = kPoison;
        c.mv[1] = kPoison;
        c.predMv[0] = kPoison;
        c.predMv[1] = kPoison;
        c.numProjRef = kPoison;
        c.useIntrabc = kPoison;
        c.isInterintraUsed = kPoison;
        c.compGroupIdx = kPoison;
        c.compoundIdx = kPoison;
        c.compoundType = kPoison;
        c.maskType = kPoison;
        c.transformType = kPoison;
        c.transformTypeUv = kPoison;
    }
}

// The bipred pruning oracle (the test-side transcription of the landed
// isValidBipredRef inputs): a simple PASS-EVERYTHING pruning surface so the
// inj_comp_modes gate logic (not the validator) is what the fixtures
// exercise. Every other fixture variant is built by flipping one field.
void makePassEverything(l16_rdo::RefPruningCtrls& pruning, l16_rdo::RefFilteringRes filtering) {
    pruning.enabled = 0;
    for (int g = 0; g < TOT_INTER_GROUP; g++) {
        pruning.maxDevToBest[g] = 0;
        pruning.closestRefs[g] = 0;
    }
    pruning.useTplInfoOffset = 0;
    pruning.checkClosestMultiplier = 0;
    std::memset(filtering, 0, sizeof(l16_rdo::RefFilteringRes));
}

}  // namespace

// ---------------------------------------------------------------------------
// A4E-1: inj_comp_modes (mode_decision.c:1056-1119).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injCompModes injects DIST/DIFF/WEDGE copies of the avg candidate") {
    // The oracle: the test-side transcription of mode_decision.c:1064-1117.
    struct Oracle {
        static void run(InterInjectedCandidate* cands, std::uint32_t* candTotCnt, std::uint32_t maxCanCount,
                        std::int32_t totCompTypes, BlockSize bsize, std::uint16_t maxMvLength,
                        std::uint8_t noSymDist, bool skipOnRefInfo, bool maskedCompoundError,
                        const SkipCompXdCarrier& xd) {
            (void)bsize;
            const std::uint32_t avgCandIdx = *candTotCnt - 1;
            // :1070 get_tot_comp_types_bsize over the landed wedge-params bits:
            // BLOCK_8X8 carries bits 4 (wedge signalable), BLOCK_4X4 carries 0.
            const std::int32_t wedgeBits = bsize == BLOCK_4X4 ? 0 : 4;
            std::int32_t derived = (wedgeBits == 0) ? (totCompTypes < 3 ? totCompTypes : 3) : totCompTypes;
            if (derived == 1 /* MD_COMP_DIST */) {
                return;
            }
            const InterInjectedCandidate& avg = cands[avgCandIdx];
            // :1085 skip_compound_on_ref_types: with both edges unavailable the
            // walk returns false (no skip); with an available neighbour that
            // did not select the pair, skip -> early return.
            if (skipOnRefInfo) {
                if (xd.leftAvailable == 0 && xd.upAvailable == 0) {
                    // fall through: skip_comp = false
                } else {
                    bool leftKept = false;
                    if (xd.leftAvailable) {
                        const bool single = avg.refFrame[1] == -1;  // NONE_FRAME
                        leftKept = (single && (xd.leftMbmi->refFrame[0] == avg.refFrame[0] ||
                                               xd.leftMbmi->refFrame[0] == avg.refFrame[1])) ||
                            (!single && xd.leftMbmi->refFrame[0] == avg.refFrame[0] &&
                             xd.leftMbmi->refFrame[1] == avg.refFrame[1]);
                    }
                    bool upKept = false;
                    if (!leftKept && xd.upAvailable) {
                        const bool single = avg.refFrame[1] == -1;
                        upKept = (single && (xd.aboveMbmi->refFrame[0] == avg.refFrame[0] ||
                                             xd.aboveMbmi->refFrame[0] == avg.refFrame[1])) ||
                            (!single && xd.aboveMbmi->refFrame[0] == avg.refFrame[0] &&
                             xd.aboveMbmi->refFrame[1] == avg.refFrame[1]);
                    }
                    if (!leftKept && !upKept) {
                        return;
                    }
                }
            }
            if (maxMvLength) {
                const auto x0 = (std::int16_t)(avg.mv[0] & 0xffff);
                const auto y0 = (std::int16_t)((unsigned)avg.mv[0] >> 16);
                const auto x1 = (std::int16_t)(avg.mv[1] & 0xffff);
                const auto y1 = (std::int16_t)((unsigned)avg.mv[1] >> 16);
                if (std::abs(x0) > maxMvLength || std::abs(y0) > maxMvLength || std::abs(x1) > maxMvLength ||
                    std::abs(y1) > maxMvLength) {
                    return;
                }
            }
            if (derived > 1 && maskedCompoundError) {
                return;
            }
            std::uint32_t candCount = *candTotCnt;
            // ref_type_to_ref_idx (inter_prediction.h:511): 8 rows.
            static const std::uint8_t refTypeToRefIdx[8] = {0, 0, 1, 2, 3, 0, 1, 2};
            const std::uint8_t refIdx0 = refTypeToRefIdx[avg.refFrame[0]];
            const std::uint8_t refIdx1 = refTypeToRefIdx[avg.refFrame[1]];
            for (std::int32_t curType = 1 /* MD_COMP_DIST */; curType < derived; curType++) {
                if (noSymDist && curType == 1 && refIdx0 == 0 && refIdx1 == 0) {
                    continue;
                }
                InterInjectedCandidate& cand = cands[candCount];
                cand = cands[avgCandIdx];  // :1112 the full-candidate copy
                cand.skipModeAllowed = false;  // :1113
                // :1114 determine_compound_mode(pcs, ctx, cand, cur_type):
                const std::int32_t lut[4] = {0, 1, 3, 2};  // to_av1_compound_lut
                                                           // over the COMPOUND_TYPE
                                                           // order AVG/DISTWTD/WEDGE/DIFFWTD
                cand.compoundType = lut[curType];
                if (curType == 1) {  // MD_COMP_DIST
                    cand.compGroupIdx = 0;
                    cand.compoundIdx = 0;
                } else if (curType == 2) {  // MD_COMP_DIFF0
                    cand.compGroupIdx = 1;
                    cand.compoundIdx = 1;
                    cand.maskType = 55;
                } else if (curType == 3) {  // MD_COMP_WEDGE
                    cand.compGroupIdx = 1;
                    cand.compoundIdx = 1;
                }
                if (candCount + 1 < maxCanCount) {
                    candCount++;
                }
            }
            *candTotCnt = candCount;
        }
    };

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    // The AVG candidate: LAST + ALTREF bipred (LAST_FRAME=1, ALTREF_FRAME=7).
    const std::int32_t avgMv0 = (2 & 0xffff) | (3 << 16);
    const std::int32_t avgMv1 = (5 & 0xffff) | ((-4) << 16);

    // Fixture A: tot_comp_types = MD_COMP_TYPES (4, the enc_mode_config.c:2642
    // setter value) -> the loop :1107 injects DIST + DIFF0 + WEDGE.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        cands[3].mv[0] = avgMv0;
        cands[3].mv[1] = avgMv1;
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        ctrls.xd.leftAvailable = 0;
        ctrls.xd.upAvailable = 0;
        ctrls.xd.leftMbmi = nullptr;
        ctrls.xd.aboveMbmi = nullptr;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 7);  // 4 + DIST + DIFF0 + WEDGE
        // The oracle on a poisoned twin array.
        InterInjectedCandidate oc[16];
        poisonArray(oc, 16);
        oc[3] = cands[3];
        std::uint32_t ocnt = 4;
        Oracle::run(oc, &ocnt, 16, 4, BLOCK_8X8, 0, 0, false, false, ctrls.xd);
        CHECK(ocnt == 7);
        for (std::uint32_t i = 4; i < 7; i++) {
            // The full-candidate copy (:1112): every avg-candidate field carries.
            CHECK(cands[i].mode == cands[3].mode);
            CHECK(cands[i].mv[0] == avgMv0);
            CHECK(cands[i].mv[1] == avgMv1);
            CHECK(cands[i].refFrame[0] == LAST_FRAME_MV);
            CHECK(cands[i].refFrame[1] == ALTREF_FRAME_MV);
            // :1113 the injected candidate never allows skip.
            CHECK(cands[i].skipModeAllowed == false);
            // The compound fields per determine_compound_mode (:1114).
            CHECK(cands[i].compoundType == (i == 4 ? 1 : i == 5 ? 3 : 2));  // DISTWTD/DIFFWTD/WEDGE
            CHECK(cands[i].compGroupIdx == oc[i].compGroupIdx);
            CHECK(cands[i].compoundIdx == oc[i].compoundIdx);
            CHECK(cands[i].maskType == oc[i].maskType);
        }
        // :529-530 DIST keeps group 0 / idx 0; :533-535 DIFF0 sets 1/1 + mask 55.
        CHECK(cands[4].compGroupIdx == 0);
        CHECK(cands[4].compoundIdx == 0);
        CHECK(cands[5].compGroupIdx == 1);
        CHECK(cands[5].compoundIdx == 1);
        CHECK(cands[5].maskType == 55);
        // The oracle must agree field-for-field on the whole written range.
        // to_av1_compound_lut (:513) over the reference's COMPOUND_TYPE order
        // (definitions.h:1238-1245: AVERAGE/DISTWTD/WEDGE/DIFFWTD): cur_type
        // DIST->DISTWTD(1), DIFF0->DIFFWTD(3), WEDGE->WEDGE(2).
        for (std::uint32_t i = 4; i < 7; i++) {
            CHECK(cands[i].compoundType == oc[i].compoundType);
            CHECK(cands[i].skipModeAllowed == oc[i].skipModeAllowed);
        }
        // Poisoned slots past the write range stay poisoned.
        CHECK(cands[7].compoundType == kPoison);
    }

    // Fixture B: bsize 4x4 - wedgeParamsBits[4X4] == 0 folds tot_comp_types to
    // MD_COMP_WEDGE (:1070 get_tot_comp_types_bsize).
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;  // even the full set folds
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        ctrls.xd.leftAvailable = 0;
        ctrls.xd.upAvailable = 0;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_4X4, pruning, filtering);
        CHECK(cnt == 6);  // the fold caps at MD_COMP_WEDGE (3): DIST + DIFF0
        CHECK(cands[4].compoundType == 1);
        CHECK(cands[5].compoundType == 3);  // DIFFWTD (the reference enum order)
    }

    // Fixture C: tot_comp_types == MD_COMP_DIST (1) -> the :1071 early return.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 1;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 4);  // unchanged
        CHECK(cands[4].compoundType == kPoison);
    }

    // Fixture D: the masked-compound wall errors (:1100-1102) -> early return.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = true;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 4);
    }

    // Fixture E: the max_mv_length gate (:1090-1096). |mv0.x| = 5 exceeds 4.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        cands[3].mv[0] = avgMv0;  // x=5 > 4
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 4;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 4);
        // A second variant where only mv[1].y exceeds: y1 = -4, limit 3.
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        c2[3].refFrame[0] = LAST_FRAME_MV;
        c2[3].refFrame[1] = ALTREF_FRAME_MV;
        c2[3].mv[0] = avgMv0;
        c2[3].mv[1] = avgMv1;  // y = -4, |y| = 4 > 3
        std::uint32_t cnt2 = 4;
        ctrls.maxMvLength = 3;
        injCompModes(c2, &cnt2, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt2 == 4);
    }

    // Fixture F: skip_compound_on_ref_types with a left neighbour that did not
    // select the pair -> skip (:1085-1087). The avg pair is the cross-list
    // LAST(1)+BWDREF(5) (a same-list pair would hit the :1018 same-list skip
    // before the neighbour walk). The left neighbour is single-ref LAST2: it
    // selects neither rf[0] nor rf[1] -> skip.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;   // 1
        cands[3].refFrame[1] = 5;               // BWDREF
        static l16_rdo::SkipCompNdMi nd;
        nd.mode = l16_rdo::NEARESTMV_PM;
        nd.refFrame[0] = 2;                     // LAST2
        nd.refFrame[1] = NONE_FRAME_MV;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = true;
        ctrls.maskedCompoundError = false;
        ctrls.xd.leftAvailable = 1;
        ctrls.xd.upAvailable = 0;
        ctrls.xd.leftMbmi = &nd;
        ctrls.xd.aboveMbmi = nullptr;
        std::uint32_t cnt = 4;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 4);  // skipped
        // The kept variant: the left neighbour single-ref selects rf[1]=5.
        nd.refFrame[0] = 5;  // BWDREF
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        c2[3].refFrame[0] = LAST_FRAME_MV;
        c2[3].refFrame[1] = 5;
        std::uint32_t cnt2 = 4;
        injCompModes(c2, &cnt2, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt2 == 7);
    }

    // Fixture G: no_sym_dist + both ref_idx 0 (LAST=idx0 list0, BWDREF=idx0
    // list1) -> the DIST candidate is skipped (:1108-1110), 2 injected.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[3].refFrame[0] = LAST_FRAME_MV;    // list0, ref_idx 0
        cands[3].refFrame[1] = 5;                // BWDREF: list1, ref_idx 0
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 1;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        injCompModes(cands, &cnt, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt == 6);  // DIFF0 + WEDGE only
        CHECK(cands[4].compoundType == 3);  // DIFFWTD
        CHECK(cands[5].compoundType == 2);  // WEDGE
        // The asymmetric pair (ALTREF is list1 idx 2) does NOT skip.
        InterInjectedCandidate c3[16];
        poisonArray(c3, 16);
        c3[3].refFrame[0] = LAST_FRAME_MV;
        c3[3].refFrame[1] = ALTREF_FRAME_MV;  // list1 idx 2
        std::uint32_t cnt3 = 4;
        injCompModes(c3, &cnt3, 16, ctrls, BLOCK_8X8, pruning, filtering);
        CHECK(cnt3 == 7);
    }

    // Fixture H: the max_can_count cap - INC_MD_CAND_CNT stops incrementing
    // at the cap (mode_decision.c:61-68), the loop keeps writing in place.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[3].refFrame[0] = LAST_FRAME_MV;
        cands[3].refFrame[1] = ALTREF_FRAME_MV;
        std::uint32_t cnt = 4;
        InjCompCtrls ctrls;
        ctrls.totCompTypes = 4;
        ctrls.maxMvLength = 0;
        ctrls.noSymDist = 0;
        ctrls.skipOnRefInfo = false;
        ctrls.maskedCompoundError = false;
        injCompModes(cands, &cnt, 6, ctrls, BLOCK_8X8, pruning, filtering);
        // INC at cnt=4: 5 < 6 ok -> 5; at 5: 6 < 6 false -> stays 5.
        CHECK(cnt == 5);
        CHECK(cands[4].compoundType == 1);
        CHECK(cands[5].compoundType == 2);  // written in place at the cap (the
                                            // last loop iteration WEDGE overwrites)
        CHECK(cands[6].compoundType == kPoison);
    }
}

// ---------------------------------------------------------------------------
// A4E-2: warped_motion_mode_allowed + inj_non_simple_modes.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo warpedMotionModeAllowed gates on size, neighbours, flags") {
    // mode_decision.c:222-226: allow_warped_motion && overlappable != 0 &&
    // bwidth >= 8 && bheight >= 8 && wm_ctrls.enabled.
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 1, l16_rdo::BLOCK_8X8, 1) == true);
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 0, l16_rdo::BLOCK_8X8, 1) == false);  // no neighbours
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 1, l16_rdo::BLOCK_8X8, 0) == false);  // wm off
    CHECK(l16_rdo::warpedMotionModeAllowed(false, 1, l16_rdo::BLOCK_8X8, 1) == false);  // hdr off
    // 4x4: bwidth 4 < 8 -> false; 8x4 rect: bheight 4 < 8 -> false.
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 1, l16_rdo::BLOCK_4X4, 1) == false);
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 1, l16_rdo::BLOCK_8X4, 1) == false);
    // 8x8 is the smallest passing geometry.
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 3, l16_rdo::BLOCK_8X8, 1) == true);
    CHECK(l16_rdo::warpedMotionModeAllowed(true, 1, l16_rdo::BLOCK_16X16, 1) == true);
}

TEST_CASE("l16_rdo injNonSimpleModes injects II/wedge/WARP/OBMC copies") {
    // The oracle: the test-side transcription of mode_decision.c:892-1004.
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 bool enableIi, bool enableWm, bool enableObmc, const l16_rdo::InjNsCtrls& ctrls,
                                 const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
                                 const l16_rdo::InjNsWalls& walls) {
            std::uint32_t candCount = total;
            const std::uint32_t simpleIdx = total - 1;
            const InterInjectedCandidate simple = cands[simpleIdx];
            const std::uint8_t listIdx = l16_rdo::getListIdx((l16_rdo::MvReferenceFrame)simple.refFrame[0]);
            const std::uint8_t refIdx = l16_rdo::getRefFrameIdx((l16_rdo::MvReferenceFrame)simple.refFrame[0]);
            // :906-935 INTER-INTRA
            const bool isIiAllowed =
                l16_rdo::isValidUnipredRef(pruning, filtering, 9 /* INTER_INTRA_GROUP */, listIdx, refIdx) &&
                l16_rdo::isInterintraAllowed(ctrls.iiEnabled, ctrls.interIntraCfg, ctrls.bsize,
                                             (l16_rdo::PredictionMode)simple.mode, simple.refFrame);
            if (enableIi && isIiAllowed) {
                cands[candCount] = simple;
                (void)walls.iiSearchCalled;  // the wall's candidate writes park
                cands[candCount].isInterintraUsed = 1;
                cands[candCount].refFrame[1] = l16_rdo::INTRA_FRAME_MV;
                const std::int32_t iiMode = cands[candCount].interintraMode;  // :919 (the wall's write)
                if (candCount + 1 < maxCanCount) candCount++;
                const std::uint8_t iiWedgeMode =
                    ctrls.shape == l16_rdo::PART_N_MD ? ctrls.wedgeModeSq : ctrls.wedgeModeNsq;
                if (iiWedgeMode == 1) {
                    cands[candCount] = simple;
                    cands[candCount].isInterintraUsed = 1;
                    cands[candCount].refFrame[1] = l16_rdo::INTRA_FRAME_MV;
                    cands[candCount].interintraMode = iiMode;
                    cands[candCount].useWedgeInterintra = 0;
                    if (candCount + 1 < maxCanCount) candCount++;
                }
            }
            // :937-970 WARP
            const bool isWarpAllowed =
                l16_rdo::warpedMotionModeAllowed(ctrls.allowWarpedMotion, ctrls.overlappableNeighbors,
                                                 ctrls.bsize, ctrls.wmEnabled) &&
                l16_rdo::isValidUnipredRef(pruning, filtering, 7 /* WARP_GROUP */, listIdx, refIdx);
            if (enableWm && isWarpAllowed) {
                cands[candCount] = simple;
                cands[candCount].isInterintraUsed = 0;
                cands[candCount].motionMode = 2;  // WARPED_CAUSAL
                cands[candCount].wmTypeL0 = 3;    // AFFINE
                std::uint8_t motionModeValid = 1;
                if (cands[candCount].mode == l16_rdo::NEWMV_PM && ctrls.wmRefineIters &&
                    ctrls.wmRefineLevel == 0) {
                    motionModeValid = walls.wmRefineValid;
                }
                if (motionModeValid) {
                    motionModeValid = walls.wmParamsValid;
                }
                if (motionModeValid) {
                    if (candCount + 1 < maxCanCount) candCount++;
                }
            }
            // :972-997 OBMC
            const bool isObmcAllowed =
                l16_rdo::isValidUnipredRef(pruning, filtering, 8 /* OBMC_GROUP */, listIdx, refIdx) &&
                (l16_rdo::obmcMotionModeAllowed(
                     l16_rdo::ObmcCtrlsCarrier{ctrls.obmcEnabled, ctrls.obmcMaxBlkSize, ctrls.obmcTransFaceOff},
                     ctrls.isMotionModeSwitchable, ctrls.forceIntegerMv, ctrls.gmTypeRf0,
                     ctrls.overlappableNeighbors, ctrls.bsize, 0, (l16_rdo::MvReferenceFrame)simple.refFrame[1],
                     (l16_rdo::PredictionMode)simple.mode) == l16_rdo::OBMC_CAUSAL);
            if (enableObmc && isObmcAllowed) {
                cands[candCount] = simple;
                cands[candCount].isInterintraUsed = 0;
                cands[candCount].motionMode = 1;  // OBMC_CAUSAL
                std::uint8_t motionModeValid = 1;
                if (cands[candCount].mode == l16_rdo::NEWMV_PM && ctrls.obmcRefineLevel == 0) {
                    motionModeValid = walls.obmcRefineValid;
                }
                if (motionModeValid) {
                    if (candCount + 1 < maxCanCount) candCount++;
                }
            }
            return candCount;
        }
    };

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    // The simple-translation candidate (the previously injected candidate):
    // unipred LAST, NEARESTMV. Poisoned interintra fields stand in for the
    // parked inter_intra_search wall's writes.
    l16_rdo::InjNsCtrls ctrls;
    ctrls.bsize = l16_rdo::BLOCK_16X16;
    ctrls.shape = l16_rdo::PART_N_MD;
    ctrls.iiEnabled = 1;
    ctrls.interIntraCfg = 1;
    ctrls.wedgeModeSq = 1;
    ctrls.wedgeModeNsq = 0;
    ctrls.wmUseForMvp = 0;
    ctrls.wmRefineLevel = 0;
    ctrls.wmRefineIters = 0;
    ctrls.obmcEnabled = 1;
    ctrls.obmcMaxBlkSize = 64;
    ctrls.obmcTransFaceOff = 0;
    ctrls.obmcRefineLevel = 1;
    ctrls.isMotionModeSwitchable = true;
    ctrls.forceIntegerMv = 1;
    ctrls.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    ctrls.overlappableNeighbors = 2;
    ctrls.allowWarpedMotion = true;
    ctrls.wmEnabled = 1;

    l16_rdo::InjNsWalls walls;
    walls.iiSearchCalled = true;
    walls.wmRefineValid = 1;
    walls.wmParamsValid = 1;
    walls.obmcRefineValid = 1;

    // Fixture A: all three branches enabled, wedge_mode_sq = 1 (shape PART_N):
    // base 1 + II + II-wedge + WARP + OBMC = 5.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        cands[0].mode = l16_rdo::NEARESTMV_PM;
        cands[0].motionMode = 0;  // SIMPLE_TRANSLATION
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        cands[0].interintraMode = 2;  // the parked wall's write, read at :919
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 16, true, true, true, ctrls, pruning, filtering, walls);
        CHECK(cnt == 5);
        std::uint32_t ocnt = 1;
        InterInjectedCandidate oc[16];
        poisonArray(oc, 16);
        oc[0] = cands[0];
        ocnt = Oracle::run(oc, ocnt, 16, true, true, true, ctrls, pruning, filtering, walls);
        CHECK(ocnt == 5);
        // II candidate (:913-920): the copy carries the simple candidate; the
        // II writes land.
        CHECK(cands[1].isInterintraUsed == 1);
        CHECK(cands[1].refFrame[1] == l16_rdo::INTRA_FRAME_MV);
        CHECK(cands[1].refFrame[0] == LAST_FRAME_MV);
        CHECK(cands[1].mode == l16_rdo::NEARESTMV_PM);
        // II-wedge candidate (:926-934): the :919 ii_mode propagates.
        CHECK(cands[2].isInterintraUsed == 1);
        CHECK(cands[2].refFrame[1] == l16_rdo::INTRA_FRAME_MV);
        CHECK(cands[2].interintraMode == 2);
        CHECK(cands[2].useWedgeInterintra == 0);
        // WARP candidate (:942-968).
        CHECK(cands[3].motionMode == 2);  // WARPED_CAUSAL
        CHECK(cands[3].wmTypeL0 == 3);    // AFFINE
        CHECK(cands[3].isInterintraUsed == 0);
        // OBMC candidate (:982-996).
        CHECK(cands[4].motionMode == 1);  // OBMC_CAUSAL
        CHECK(cands[4].isInterintraUsed == 0);
        // Field-for-field oracle agreement over the written range.
        for (std::uint32_t i = 1; i < 5; i++) {
            CHECK(cands[i].isInterintraUsed == oc[i].isInterintraUsed);
            CHECK(cands[i].motionMode == oc[i].motionMode);
            CHECK(cands[i].refFrame[1] == oc[i].refFrame[1]);
            CHECK(cands[i].interintraMode == oc[i].interintraMode);
            CHECK(cands[i].useWedgeInterintra == oc[i].useWedgeInterintra);
        }
        // The poisoned tail stays poisoned.
        CHECK(cands[5].mode == kPoison);
    }

    // Fixture B: only enable_ii, and the wedge-mode split follows the SHAPE:
    // PART_H_MD selects wedge_mode_nsq (:923-924).
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[0].mode = l16_rdo::NEARESTMV_PM;
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        cands[0].interintraMode = 1;
        l16_rdo::InjNsCtrls c = ctrls;
        c.shape = l16_rdo::PART_H_MD;
        c.wedgeModeSq = 0;
        c.wedgeModeNsq = 1;
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 8, true, false, false, c, pruning, filtering, walls);
        CHECK(cnt == 3);  // base + II + II-wedge (nsq mode selected)
        // The nsq arm: wedge_mode_sq is irrelevant; nsq=1 splits.
        CHECK(cands[2].interintraMode == 1);
        CHECK(cands[2].useWedgeInterintra == 0);
        // And the no-split variant.
        InterInjectedCandidate c2[8];
        poisonArray(c2, 8);
        c2[0] = cands[0];
        c.wedgeModeNsq = 0;
        std::uint32_t cnt2 = 1;
        injNonSimpleModes(c2, &cnt2, 8, true, false, false, c, pruning, filtering, walls);
        CHECK(cnt2 == 2);
    }

    // Fixture C: WARP branch gating - the refinement wall return poisons the
    // INC when the NEWMV + refine_level==0 + iters condition holds, and is
    // IGNORED otherwise (the reference calls the wall only inside :950-953).
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[0].mode = l16_rdo::NEWMV_PM;
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        l16_rdo::InjNsWalls w = walls;
        w.wmRefineValid = 0;  // the poisoned refinement return
        w.wmParamsValid = 1;
        std::uint32_t cnt = 1;
        l16_rdo::InjNsCtrls c = ctrls;
        c.wmRefineLevel = 0;
        c.wmRefineIters = 3;
        injNonSimpleModes(cands, &cnt, 8, false, true, false, c, pruning, filtering, w);
        CHECK(cnt == 1);  // the refinement rejected: no candidate
        // The valid chain passes.
        w.wmRefineValid = 1;
        std::uint32_t cnt2 = 1;
        injNonSimpleModes(cands, &cnt2, 8, false, true, false, c, pruning, filtering, w);
        CHECK(cnt2 == 2);
        CHECK(cands[1].motionMode == 2);
        CHECK(cands[1].wmTypeL0 == 3);
        // The parameters wall gates after the refinement (:956-965).
        w.wmRefineValid = 1;
        w.wmParamsValid = 0;
        std::uint32_t cnt3 = 1;
        injNonSimpleModes(cands, &cnt3, 8, false, true, false, c, pruning, filtering, w);
        CHECK(cnt3 == 1);
        // NEARESTMV does not refine: the poisoned refinement return is inert
        // (the :950 condition is mode == NEWMV), only wm_params gates.
        InterInjectedCandidate c3[8];
        poisonArray(c3, 8);
        c3[0].mode = l16_rdo::NEARESTMV_PM;
        c3[0].refFrame[0] = LAST_FRAME_MV;
        c3[0].refFrame[1] = NONE_FRAME_MV;
        w.wmParamsValid = 1;
        std::uint32_t cnt4 = 1;
        injNonSimpleModes(c3, &cnt4, 8, false, true, false, c, pruning, filtering, w);
        CHECK(cnt4 == 2);
        // The wm_use_wm_for_mvp caller flag: off -> no WARP branch at all
        // (the caller passes enable_wm = use_wm_for_mvp, :1563).
        std::uint32_t cnt5 = 1;
        injNonSimpleModes(c3, &cnt5, 8, false, false, false, c, pruning, filtering, w);
        CHECK(cnt5 == 1);
    }

    // Fixture D: OBMC branch - the obmc_motion_mode_allowed twin must return
    // OBMC_CAUSAL, the poisoned refinement return is inert for NEARESTMV.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[0].mode = l16_rdo::NEARESTMV_PM;
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        l16_rdo::InjNsWalls w = walls;
        w.obmcRefineValid = 1;
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 8, false, false, true, ctrls, pruning, filtering, w);
        CHECK(cnt == 2);
        CHECK(cands[1].motionMode == 1);
        // The refinement gate bites for NEWMV at refine_level 0.
        InterInjectedCandidate c2[8];
        poisonArray(c2, 8);
        c2[0].mode = l16_rdo::NEWMV_PM;
        c2[0].refFrame[0] = LAST_FRAME_MV;
        c2[0].refFrame[1] = NONE_FRAME_MV;
        w.obmcRefineValid = 0;
        l16_rdo::InjNsCtrls c0 = ctrls;
        c0.obmcRefineLevel = 0;
        std::uint32_t cnt2 = 1;
        injNonSimpleModes(c2, &cnt2, 8, false, false, true, c0, pruning, filtering, w);
        CHECK(cnt2 == 1);
        // refine_level != 0 does not refine at all.
        l16_rdo::InjNsCtrls c3 = ctrls;
        c3.obmcRefineLevel = 2;
        std::uint32_t cnt3 = 1;
        injNonSimpleModes(c2, &cnt3, 8, false, false, true, c3, pruning, filtering, w);
        CHECK(cnt3 == 2);
    }

    // Fixture E: the INTER_INTRA pruning gate - filtering[9][list][ref].
    // doRef == 0 kills the II branch while WARP/OBMC (groups 7/8) stay alive.
    {
        l16_rdo::RefPruningCtrls p = pruning;
        l16_rdo::RefFilteringRes f;
        makePassEverything(p, f);
        p.enabled = 1;
        std::memset(f, 0, sizeof(f));
        for (int g = 0; g < TOT_INTER_GROUP; g++)
            for (int l = 0; l < MAX_NUM_OF_REF_PIC_LIST; l++)
                for (int d = 0; d < REF_LIST_MAX_DEPTH; d++)
                    f[g][l][d].doRef = 1;
        f[9][0][0].doRef = 0;  // INTER_INTRA_GROUP, list 0, ref 0 (LAST)
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[0].mode = l16_rdo::NEARESTMV_PM;
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        cands[0].interintraMode = 0;
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 8, true, true, true, ctrls, p, f, walls);
        CHECK(cnt == 3);  // base + WARP + OBMC (no II, no wedge)
    }

    // Fixture F: the max_can_count cap - the II pair (2 slots) fits, the rest
    // writes in place.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        cands[0].mode = l16_rdo::NEARESTMV_PM;
        cands[0].refFrame[0] = LAST_FRAME_MV;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        cands[0].interintraMode = 0;
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 3, true, true, true, ctrls, pruning, filtering, walls);
        // INC at 1: 2<3 -> 2 (II); at 2: 3<3 false -> stays 2 (wedge written
        // in place); WARP at 2: stays 2; OBMC at 2: stays 2.
        CHECK(cnt == 2);
        CHECK(cands[1].isInterintraUsed == 1);
        CHECK(cands[2].motionMode == 1);  // OBMC overwrote in place
    }
}
