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
        // The A4E-8/10/12 fields: deterministic poison (the palette info is
        // a non-null garbage pointer so a missed clear reads as poison).
        c.interintraMode = kPoison;
        c.useWedgeInterintra = kPoison;
        c.wmParamsL0.wmtype = l16_rdo::IDENTITY_TT;
        c.wmParamsL0.wmmat[0] = kPoison;
        c.wmParamsL0.wmmat[5] = kPoison;
        c.wmParamsL1.wmtype = l16_rdo::IDENTITY_TT;
        c.uvMode = kPoison;
        c.angleDelta[0] = kPoison;
        c.angleDelta[1] = kPoison;
        c.cflAlphaSigns = kPoison;
        c.cflAlphaIdx = kPoison;
        c.filterIntraMode = kPoison;
        c.paletteSize[0] = kPoison;
        c.paletteSize[1] = kPoison;
        c.paletteInfo = &c;  // non-null garbage
        c.candClass = kPoison;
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
                cands[candCount].wmParamsL0.wmtype = l16_rdo::AFFINE_TT;    // AFFINE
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

    // Value-initialize: the driver function pointers are null (the test
    // exercises the injected-write stand-ins) and flags are set below. An
    // uninitialized walls struct passed garbage callbacks; Release happened
    // to see zero, Debug ASan jumped to 0xffffcfc7ffffcfc7 (md_inject.cpp:80).
    l16_rdo::InjNsWalls walls{};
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
        CHECK(cands[3].wmParamsL0.wmtype == 3);  // AFFINE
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
        CHECK(cands[1].wmParamsL0.wmtype == 3);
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

// ---------------------------------------------------------------------------
// A4E-3: unipred_3x3_candidates_injection (mode_decision.c:1121-1200).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo unipred3x3 injects the refinement grid over the ME candidates") {
    // The oracle: the test-side transcription of mode_decision.c:1121-1200
    // (the leaf twins - chooseBest/mvIsAlreadyInjected/injNonSimpleModes -
    // are the landed tested surfaces; the span under test is the loop, the
    // gating and the bookkeeping around them).
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MeSbResults* meResults, std::uint32_t meBlockOffset,
                                 std::uint32_t meCandOffset, std::uint8_t allowHighPrecisionMv,
                                 const l16_rdo::Mv* const sbMeMv[2], std::uint8_t unipred3x3Injection,
                                 const l16_rdo::CandidateMv refMvStack[l16_rdo::MODE_CTX_REF_FRAMES_MV]
                                     [MAX_REF_MV_STACK_SIZE_MD],
                                 const std::uint8_t* refMvCount, const l16_rdo::ChooseBestMvCtx& chooseBest,
                                 const std::uint8_t* wmSampleInfoNum, const l16_rdo::InjNsCtrls& nsCtrls,
                                 const l16_rdo::InjNsWalls& nsWalls, const l16_rdo::RefPruningCtrls& pruning,
                                 const l16_rdo::RefFilteringRes filtering, l16_rdo::InjectedMvCarrier& injected) {
            std::uint32_t candTotalCnt = total;
            const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];
            const l16_rdo::MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];
            for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {
                const l16_rdo::MeCandidate* p = &meBlockResults[meCandidateIndex];
                const std::uint8_t interDirection = p->direction;
                const std::uint8_t list0RefIndex = p->refIdxL0;
                const std::uint8_t list1RefIndex = p->refIdxL1;
                if (interDirection == 2 /* BI_PRED */) {
                    continue;
                }
                const std::uint8_t listIdx = interDirection;
                const std::uint8_t refIdx = listIdx == 0 ? list0RefIndex : list1RefIndex;
                if (!l16_rdo::isValidUnipredRef(pruning, filtering, 1 /* UNI_3x3_GROUP */, listIdx, refIdx)) {
                    continue;
                }
                for (int unipredIndex = 0; unipredIndex < 8; ++unipredIndex) {
                    if (unipred3x3Injection >= 2) {
                        if (l16_rdo::allowRefinementFlag[unipredIndex] == 0) {
                            continue;
                        }
                    }
                    l16_rdo::Mv toInjMv = sbMeMv[listIdx][refIdx];
                    // :1155-1156 the << !hp lift (the bool operand is cast to
                    // int for /WX; arithmetic identical).
                    toInjMv.x += (std::int16_t)(l16_rdo::bipred3x3XPos[unipredIndex]
                                                << (std::int32_t)(!allowHighPrecisionMv));
                    toInjMv.y += (std::int16_t)(l16_rdo::bipred3x3YPos[unipredIndex]
                                                << (std::int32_t)(!allowHighPrecisionMv));
                    const std::int32_t toInjectRefType = l16_rdo::getRefFrameType(listIdx, refIdx);
                    if ((injected.injectedMvCount == 0 ||
                         l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int,
                                                      (std::int32_t)toInjMv.as_int,
                                                      (std::uint8_t)toInjectRefType) == false)) {
                        std::uint8_t drlIndex = 0;
                        l16_rdo::Mv bestPredMv[2] = {};
                        l16_rdo::chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,
                                                     chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                                     chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                                     (l16_rdo::MvReferenceFrame)toInjectRefType, l16_rdo::NEWMV_PM,
                                                     toInjMv, l16_rdo::Mv{0, 0}, &drlIndex, bestPredMv);
                        if (!injected.corruptedMvCheck ||
                            l16_rdo::isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                   (std::int32_t)bestPredMv[1].as_int,
                                                   (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int, 0)) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->mode = l16_rdo::NEWMV_PM;
                            cand->motionMode = 0;  // SIMPLE_TRANSLATION
                            cand->isInterintraUsed = 0;
                            cand->drlIndex = drlIndex;
                            cand->mv[0] = (std::int32_t)toInjMv.as_int;
                            cand->refFrame[0] = toInjectRefType;
                            cand->refFrame[1] = -1;  // NONE_FRAME
                            cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;
                            cand->numProjRef = wmSampleInfoNum[toInjectRefType];
                            if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                            // :1186 the nested inj_non_simple_modes (enable_ii
                            // true; warp/obmc false).
                            l16_rdo::injNonSimpleModes(cands, &candTotalCnt, maxCanCount, true, false, false,
                                                       nsCtrls, pruning, filtering,
                                                       const_cast<l16_rdo::InjNsWalls&>(nsWalls));
                            injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;
                            ++injected.injectedMvCount;
                        }
                    }
                }
            }
            return candTotalCnt;
        }
    };

    // The ME fixture: one SB row of candidates at meBlockOffset 0.
    l16_rdo::MeCandidate meCands[4];
    meCands[0] = {};  // dir 0 (list 0), ref_idx_l0 = 0
    meCands[0].direction = 0;
    meCands[0].refIdxL0 = 0;
    meCands[1] = {};  // dir 1 (list 1), ref_idx_l1 = 0
    meCands[1].direction = 1;
    meCands[1].refIdxL1 = 0;
    meCands[2] = {};  // dir 2 = BI_PRED: skipped by the unipred injector
    meCands[2].direction = 2;
    meCands[2].refIdxL0 = 0;
    meCands[2].refIdxL1 = 0;
    std::uint8_t totalMeIdx[2] = {3, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    meResults.meCandidateArray = meCands;

    l16_rdo::Mv sbMeMvStore[2][8];
    for (int l = 0; l < 2; l++)
        for (int r = 0; r < 8; r++) {
            sbMeMvStore[l][r].x = (std::int16_t)(10 + l * 3);
            sbMeMvStore[l][r].y = (std::int16_t)(-6 + r);
        }
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvStore[0], sbMeMvStore[1]};

    // The choose-best fixture: the stack's this_mv == the ME mv for LAST and
    // BWDREF, so the landed twin returns predMv == the injected mv (diff 0)
    // and drl 0.
    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    std::memset(stack, 0, sizeof(stack));
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;
    stack[1][0].this_mv = sbMeMvStore[0][0];   // LAST (type 1)
    stack[5][0].this_mv = sbMeMvStore[1][0];   // BWDREF (type 5)
    l16_rdo::ChooseBestMvCtx chooseBest;
    chooseBest.shutFastRate = false;
    chooseBest.approxInterRate = 0;
    static const std::int32_t nmvVecCost[10] = {0};
    static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
    static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    chooseBest.nmvVecCost = nmvVecCost;
    chooseBest.nmvCostStack = nmvCostStack;
    chooseBest.drlModeFacBits = drlModeFacBits;

    std::uint8_t wmSampleInfoNum[29] = {};
    wmSampleInfoNum[1] = 7;  // LAST
    wmSampleInfoNum[5] = 9;  // BWDREF

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    // The nested-injector controls: II disabled so the 3x3 walk is the only
    // candidate source.
    l16_rdo::InjNsCtrls nsCtrls;
    nsCtrls.bsize = l16_rdo::BLOCK_4X4;  // II not allowed at 4x4
    nsCtrls.shape = l16_rdo::PART_N_MD;
    nsCtrls.iiEnabled = 1;
    nsCtrls.interIntraCfg = 1;
    l16_rdo::InjNsWalls nsWalls = {};
    nsWalls.iiSearchCalled = false;

    // Fixture A: hp = 0 (full-pel), injection level 1: all 8 positions x 2
    // uni lists = 16 candidates from 3 ME candidates (BI skipped).
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injected.corruptedMvCheck = 0;
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0 /* hp */, sbMeMvRows,
                                      1 /* level */, stack, refMvCount, chooseBest, wmSampleInfoNum, nsCtrls,
                                      nsWalls, pruning, filtering, injected);
        CHECK(cnt == 16);
        // The oracle agreement.
        InterInjectedCandidate oc[64];
        poisonArray(oc, 64);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        ocnt = Oracle::run(oc, ocnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount, chooseBest,
                           wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering, oinj);
        CHECK(ocnt == 16);
        // The candidate fields: the first 8 come from list 0 (LAST, type 1).
        // predMv is the landed choose-best's output: with this_mv == the ME
        // mv on the stack the pred is the stack row (10, -6) for every
        // position - the pred does not track the refinement offsets.
        const std::int32_t lastPred = (10 & 0xffff) | (((-6) & 0xffff) << 16);
        const std::int32_t bwdPred = (13 & 0xffff) | (((-6) & 0xffff) << 16);
        for (std::uint32_t i = 0; i < 8; i++) {
            CHECK(cands[i].mode == l16_rdo::NEWMV_PM);
            CHECK(cands[i].refFrame[0] == 1);  // LAST
            CHECK(cands[i].refFrame[1] == -1);
            CHECK(cands[i].skipModeAllowed == false);
            CHECK(cands[i].useIntrabc == 0);
            CHECK(cands[i].motionMode == 0);
            CHECK(cands[i].isInterintraUsed == 0);
            CHECK(cands[i].numProjRef == 7);
            // The full-pel lift: pos << 1 (hp = 0).
            const std::int32_t expectX = 10 + (l16_rdo::bipred3x3XPos[i] << 1);
            const std::int32_t expectY = -6 + (l16_rdo::bipred3x3YPos[i] << 1);
            const std::int32_t packed = (expectX & 0xffff) | ((expectY & 0xffff) << 16);
            CHECK(cands[i].mv[0] == packed);
            CHECK(cands[i].predMv[0] == lastPred);
        }
        // The next 8 come from list 1 (BWDREF, type 5).
        for (std::uint32_t i = 8; i < 16; i++) {
            CHECK(cands[i].refFrame[0] == 5);
            CHECK(cands[i].numProjRef == 9);
            const std::int32_t expectX = 13 + (l16_rdo::bipred3x3XPos[i - 8] << 1);
            const std::int32_t expectY = -6 + (l16_rdo::bipred3x3YPos[i - 8] << 1);
            const std::int32_t packed = (expectX & 0xffff) | ((expectY & 0xffff) << 16);
            CHECK(cands[i].mv[0] == packed);
            CHECK(cands[i].predMv[0] == bwdPred);
        }
        // The BI ME candidate injected nothing extra.
        CHECK(cands[16].mode == kPoison);
        // The bookkeeping: one entry per injected candidate, in order.
        CHECK(injected.injectedMvCount == 16);
        for (int i = 0; i < 8; i++) {
            const std::int32_t expectX = 10 + (l16_rdo::bipred3x3XPos[i] << 1);
            const std::int32_t expectY = -6 + (l16_rdo::bipred3x3YPos[i] << 1);
            CHECK(injected.injectedMvs[i][0] == ((expectX & 0xffff) | ((expectY & 0xffff) << 16)));
            CHECK(injected.injectedRefTypes[i] == 1);
        }
        for (int i = 8; i < 16; i++) CHECK(injected.injectedRefTypes[i] == 5);
        // Oracle field agreement over the whole range.
        for (std::uint32_t i = 0; i < 16; i++) {
            CHECK(cands[i].mv[0] == oc[i].mv[0]);
            CHECK(cands[i].predMv[0] == oc[i].predMv[0]);
            CHECK(cands[i].refFrame[0] == oc[i].refFrame[0]);
        }
    }

    // Fixture B: injection level 2 - only the allow_refinement_flag == 1
    // positions (0, 2, 4, 6): 4 candidates per list.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 2, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                                      injected);
        CHECK(cnt == 8);
        // Positions 0/2/4/6, full-pel: x offsets {-2, 0, +2, 0}.
        const std::int32_t expectX[4] = {8, 10, 12, 10};
        const std::int32_t expectY[4] = {-6, -4, -6, -8};
        for (int i = 0; i < 4; i++) {
            const std::int32_t packed = (expectX[i] & 0xffff) | ((expectY[i] & 0xffff) << 16);
            CHECK(cands[i].mv[0] == packed);
        }
    }

    // Fixture C: hp = 1 - the shift is 0, raw table positions.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 1 /* hp */, sbMeMvRows, 1, stack,
                                      refMvCount, chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, pruning,
                                      filtering, injected);
        CHECK(cnt == 16);
        CHECK(cands[0].mv[0] == ((9 & 0xffff) | (((-6) & 0xffff) << 16)));   // x -1
        CHECK(cands[1].mv[0] == ((9 & 0xffff) | (((-5) & 0xffff) << 16)));   // y +1
        CHECK(cands[2].mv[0] == ((10 & 0xffff) | (((-5) & 0xffff) << 16)));  // +0/+1
        CHECK(cands[3].mv[0] == ((11 & 0xffff) | (((-5) & 0xffff) << 16)));  // +1/+1
    }

    // Fixture D: the duplicate suppression - a pre-loaded injected entry with
    // position 2's MV and type kills exactly that position.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injected.injectedMvCount = 1;
        injected.injectedRefTypes[0] = 1;  // LAST
        const std::int32_t pos2 = ((10 & 0xffff) | (((-4) & 0xffff) << 16));
        injected.injectedMvs[0][0] = pos2;
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                                      injected);
        CHECK(cnt == 15);  // one list-0 position suppressed
        CHECK(cands[2].mv[0] != pos2);
        CHECK(injected.injectedMvCount == 16);  // 15 new + the pre-loaded one
    }

    // Fixture E: the UNI_3x3_GROUP pruning gate - filtering[1][0][0] = 0
    // kills the whole list-0 ME candidate, the list-1 one survives.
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
        f[1][0][0].doRef = 0;  // UNI_3x3_GROUP, list 0, ref 0
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, p, f, injected);
        CHECK(cnt == 8);  // only the list-1 candidate's 8 positions
        CHECK(cands[0].refFrame[0] == 5);
    }

    // Fixture F: the corrupted-mv arm - corruptedMvCheck = 1 with VALID mvs
    // still injects (the || is_valid_mv_diff arm passes at diff 0).
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injected.corruptedMvCheck = 1;
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                                      injected);
        CHECK(cnt == 16);
    }

    // Fixture G: the max_can_count cap - the count pins at 4 and the
    // candidate writes continue in place; the injected-mv bookkeeping is
    // UNCAPPED (the reference's SVT_ERROR arm does not abort the walk).
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        unipred3x3CandidatesInjection(cands, &cnt, 5, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                                      injected);
        CHECK(cnt == 4);
        CHECK(injected.injectedMvCount == 16);
        CHECK(cands[4].refFrame[0] == 5);  // the last in-place write is a list-1
                                           // candidate (BWDREF type 5)
    }

    // Fixture H: the nested inj_non_simple_modes runs with enable_ii - the
    // II branch fires for each 3x3 candidate (wedge split off).
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrls;
        ns.bsize = l16_rdo::BLOCK_16X16;  // II allowed
        unipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, 1, stack, refMvCount,
                                      chooseBest, wmSampleInfoNum, ns, nsWalls, pruning, filtering, injected);
        // 16 base + 16 II candidates (wedge_mode_sq 0, PART_N).
        CHECK(cnt == 32);
        // The first II candidate follows the first 3x3 one.
        CHECK(cands[1].isInterintraUsed == 1);
        CHECK(cands[1].refFrame[1] == l16_rdo::INTRA_FRAME_MV);
        CHECK(cands[1].mv[0] == cands[0].mv[0]);
        CHECK(nsWalls.iiSearchCalled == true);
    }
}

// ---------------------------------------------------------------------------
// A4E-4: bipred_3x3_candidates_injection (mode_decision.c:1202-1355).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo bipred3x3 injects both-list refinement grids") {
    // The oracle: the test-side transcription of mode_decision.c:1202-1355.
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MeSbResults* meResults, std::uint32_t meBlockOffset,
                                 std::uint32_t meCandOffset, std::uint8_t allowHighPrecisionMv,
                                 const l16_rdo::Mv* const sbMeMv[2], const l16_rdo::Bipred3x3Ctrls& ctrls,
                                 const std::uint32_t* const postSubpelMeMvCost[2], bool do3x3Bi,
                                 l16_rdo::CmpStore& cmpStore, const l16_rdo::InjCompCtrls& compCtrls, l16_rdo::BlockSize bsize,
                                 const l16_rdo::CandidateMv refMvStack[l16_rdo::MODE_CTX_REF_FRAMES_MV]
                                     [MAX_REF_MV_STACK_SIZE_MD],
                                 const std::uint8_t* refMvCount, const l16_rdo::ChooseBestMvCtx& chooseBest,
                                 const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
                                 l16_rdo::InjectedMvCarrier& injected) {
            std::uint32_t candTotalCnt = total;
            const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];
            const l16_rdo::MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];
            for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {
                const l16_rdo::MeCandidate* p = &meBlockResults[meCandidateIndex];
                const std::uint8_t interDirection = p->direction;
                const std::uint8_t list0RefIndex = p->refIdxL0;
                const std::uint8_t list1RefIndex = p->refIdxL1;
                if (interDirection < 2 /* BI_PRED */) {
                    continue;
                }
                const std::uint8_t ref0List = p->ref0List;
                const std::uint8_t ref1List = p->ref1List;
                if (!l16_rdo::isValidBipredRef(pruning, filtering, 2 /* BI_3x3_GROUP */, ref0List, list0RefIndex,
                                               ref1List, list1RefIndex)) {
                    continue;
                }
                std::int8_t bestList = -1;
                const std::int64_t diff =
                    ((std::int64_t)postSubpelMeMvCost[ref0List][list0RefIndex] -
                     (std::int64_t)postSubpelMeMvCost[ref1List][list1RefIndex]) *
                    100;
                if (ctrls.useL0L1Dev != (std::uint8_t)~0) {
                    if (std::llabs(diff) >
                        ((std::int64_t)ctrls.useL0L1Dev * (std::int32_t)postSubpelMeMvCost[ref0List][list0RefIndex])) {
                        return candTotalCnt;  // NOTE: return, not continue
                    }
                }
                if (ctrls.useBestList) {
                    bestList = (std::int8_t)ref0List;
                    if (diff > 0) {
                        bestList = (std::int8_t)ref1List;
                    }
                }
                const std::int32_t rfArr[2] = {l16_rdo::getRefFrameType(ref0List, list0RefIndex),
                                               l16_rdo::getRefFrameType(ref1List, list1RefIndex)};
                const std::int32_t toInjectRefType =
                    l16_rdo::av1RefFrameType((const std::int32_t*)rfArr);
                for (int half = 0; half < 2; half++) {
                    if (!(bestList == -1 || bestList == (std::int8_t)(half == 0 ? ref0List : ref1List))) {
                        continue;
                    }
                    for (std::uint32_t bipredIndex = 0; bipredIndex < 8; ++bipredIndex) {
                        if (!ctrls.searchDiag) {
                            if (l16_rdo::allowRefinementFlag[bipredIndex] == 0) {
                                continue;
                            }
                        }
                        l16_rdo::Mv toInjMv0 = sbMeMv[ref0List][list0RefIndex];
                        l16_rdo::Mv toInjMv1 = sbMeMv[ref1List][list1RefIndex];
                        // :1265-1266 / :1311-1312 the first loop refines mv1,
                        // the second refines mv0 (the * (1 << !hp) form).
                        if (half == 0) {
                            toInjMv1.x = (std::int16_t)(toInjMv1.x +
                                l16_rdo::bipred3x3XPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                            toInjMv1.y = (std::int16_t)(toInjMv1.y +
                                l16_rdo::bipred3x3YPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                        } else {
                            toInjMv0.x = (std::int16_t)(toInjMv0.x +
                                l16_rdo::bipred3x3XPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                            toInjMv0.y = (std::int16_t)(toInjMv0.y +
                                l16_rdo::bipred3x3YPos[bipredIndex] * (1 << (std::int32_t)(!allowHighPrecisionMv)));
                        }
                        if ((injected.injectedMvCount == 0 ||
                             l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                          (std::int32_t)toInjMv1.as_int,
                                                          (std::uint8_t)toInjectRefType) == false)) {
                            std::uint8_t drlIndex = 0;
                            l16_rdo::Mv bestPredMv[2] = {};
                            l16_rdo::chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,
                                                         chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                                         chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                                         (l16_rdo::MvReferenceFrame)toInjectRefType,
                                                         l16_rdo::NEW_NEWMV_PM, toInjMv0, toInjMv1, &drlIndex,
                                                         bestPredMv);
                            if (!injected.corruptedMvCheck ||
                                l16_rdo::isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                       (std::int32_t)bestPredMv[1].as_int,
                                                       (std::int32_t)toInjMv0.as_int,
                                                       (std::int32_t)toInjMv1.as_int, 1)) {
                                l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                                cand->useIntrabc = 0;
                                cand->skipModeAllowed = false;
                                cand->drlIndex = drlIndex;
                                cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                                cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                                cand->mode = l16_rdo::NEW_NEWMV_PM;
                                cand->motionMode = 0;
                                cand->isInterintraUsed = 0;
                                cand->refFrame[0] = rfArr[0];
                                cand->refFrame[1] = rfArr[1];
                                cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;
                                cand->predMv[1] = (std::int32_t)bestPredMv[1].as_int;
                                // determine_compound_mode(MD_COMP_AVG)
                                cand->compoundType = 0;
                                cand->compGroupIdx = 0;
                                cand->compoundIdx = 1;
                                if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                                if (do3x3Bi) {
                                    cmpStore.pred0Cnt = 0;
                                    cmpStore.pred1Cnt = 0;
                                    l16_rdo::injCompModes(cands, &candTotalCnt, maxCanCount, compCtrls, bsize,
                                                          pruning, filtering);
                                }
                                injected.injectedMvs[injected.injectedMvCount][0] =
                                    (std::int32_t)toInjMv0.as_int;
                                injected.injectedMvs[injected.injectedMvCount][1] =
                                    (std::int32_t)toInjMv1.as_int;
                                injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;
                                ++injected.injectedMvCount;
                            }
                        }
                    }
                }
            }
            return candTotalCnt;
        }
    };

    // The ME fixture: one BI candidate (direction 2), ref0 list 0 / idx 0,
    // ref1 list 1 / idx 1.
    l16_rdo::MeCandidate meCands[2];
    meCands[0] = {};
    meCands[0].direction = 2;
    meCands[0].refIdxL0 = 0;
    meCands[0].refIdxL1 = 1;
    meCands[0].ref0List = 0;
    meCands[0].ref1List = 1;
    std::uint8_t totalMeIdx[2] = {1, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    meResults.meCandidateArray = meCands;

    l16_rdo::Mv sbMeMvStore[2][8];
    for (int l = 0; l < 2; l++)
        for (int r = 0; r < 8; r++) {
            sbMeMvStore[l][r].x = (std::int16_t)(4 + l);
            sbMeMvStore[l][r].y = (std::int16_t)(-2 + r * 2);
        }
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvStore[0], sbMeMvStore[1]};

    std::uint32_t cost0[4] = {100, 200, 300, 400};
    std::uint32_t cost1[4] = {150, 250, 350, 450};
    const std::uint32_t* postCost[2] = {cost0, cost1};

    // The choose-best fixture: the compound stack row for type 12 carries
    // this_mv = list0[0] and comp_mv = list1[1], so the landed twin's predMv
    // is the fixed pair and drlIndex 0.
    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;
    stack[12][0].this_mv = sbMeMvStore[0][0];  // (4, -2)
    stack[12][0].comp_mv = sbMeMvStore[1][1];  // (5, 0)
    const std::int32_t bipredPred0 = (std::int32_t)stack[12][0].this_mv.as_int;
    const std::int32_t bipredPred1 = (std::int32_t)stack[12][0].comp_mv.as_int;
    l16_rdo::ChooseBestMvCtx bipredChooseBest;
    bipredChooseBest.shutFastRate = false;
    bipredChooseBest.approxInterRate = 0;
    static const std::int32_t bipredNmvVecCost[10] = {0};
    static const std::int32_t* bipredNmvCostStack[2] = {bipredNmvVecCost, bipredNmvVecCost};
    static const std::int32_t bipredDrlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    bipredChooseBest.nmvVecCost = bipredNmvVecCost;
    bipredChooseBest.nmvCostStack = bipredNmvCostStack;
    bipredChooseBest.drlModeFacBits = bipredDrlModeFacBits;

    l16_rdo::Bipred3x3Ctrls ctrls;
    ctrls.searchDiag = 0;
    ctrls.useBestList = 0;
    ctrls.useL0L1Dev = (std::uint8_t)~0;

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 0;
    cmpStore.pred1Cnt = 0;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;  // the nested inj_comp_modes gate (A off)
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    // rf = {LAST(1), ALTREF2(6)} -> the compound type 12 (ref_frame_map row 4).
    const std::int32_t kType126 = 12;

    // Fixture A: search_diag = 0, both loops (best_list == -1): 4 + 4 = 8.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0 /* hp */, sbMeMvRows, ctrls, postCost,
                                     false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 8);
        // Oracle agreement.
        InterInjectedCandidate oc[64];
        poisonArray(oc, 64);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        l16_rdo::CmpStore ocmp = cmpStore;
        ocnt = Oracle::run(oc, ocnt, 64, &meResults, 0, 0, 0, sbMeMvRows, ctrls, postCost, false, ocmp,
                           compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, oinj);
        CHECK(ocnt == 8);
        // First loop (Best_L0 fixed): mv0 = list0[0] = (4,-2); mv1 refined
        // with the full-pel lift (hp = 0: pos * 2).
        for (int i = 0; i < 4; i++) {
            const int pos = 2 * i;  // positions 0,2,4,6
            const std::int32_t mv0 = (4 & 0xffff) | (((-2) & 0xffff) << 16);
            const std::int32_t x1 = 5 + 2 * l16_rdo::bipred3x3XPos[pos];
            const std::int32_t y1 = 0 + 2 * l16_rdo::bipred3x3YPos[pos];
            const std::int32_t mv1 = (x1 & 0xffff) | ((y1 & 0xffff) << 16);
            CHECK(cands[i].mode == l16_rdo::NEW_NEWMV_PM);
            CHECK(cands[i].mv[0] == mv0);
            CHECK(cands[i].mv[1] == mv1);
            CHECK(cands[i].refFrame[0] == 1);   // LAST
            CHECK(cands[i].refFrame[1] == 6);   // ALTREF2
            CHECK(cands[i].compoundType == 0);  // COMPOUND_AVERAGE via MD_COMP_AVG
            CHECK(cands[i].compGroupIdx == 0);
            CHECK(cands[i].compoundIdx == 1);
            CHECK(cands[i].skipModeAllowed == false);
            // The choose-best outputs: the compound stack row's fixed pair.
            CHECK(cands[i].predMv[0] == bipredPred0);
            CHECK(cands[i].predMv[1] == bipredPred1);
            CHECK(cands[i].drlIndex == 0);
        }
        // Second loop (Best_L1 fixed): mv1 = list1[1] = (5,0); mv0 refined.
        for (int i = 4; i < 8; i++) {
            const int pos = 2 * (i - 4);
            const std::int32_t mv1 = (5 & 0xffff) | ((0 & 0xffff) << 16);
            const std::int32_t x0 = 4 + 2 * l16_rdo::bipred3x3XPos[pos];
            const std::int32_t y0 = -2 + 2 * l16_rdo::bipred3x3YPos[pos];
            const std::int32_t mv0 = (x0 & 0xffff) | ((y0 & 0xffff) << 16);
            CHECK(cands[i].mv[0] == mv0);
            CHECK(cands[i].mv[1] == mv1);
        }
        // The bookkeeping: (mv0, mv1, type) per candidate.
        CHECK(injected.injectedMvCount == 8);
        CHECK(injected.injectedRefTypes[0] == kType126);
        CHECK(injected.injectedMvs[0][0] == cands[0].mv[0]);
        CHECK(injected.injectedMvs[0][1] == cands[0].mv[1]);
        // Oracle field agreement.
        for (std::uint32_t i = 0; i < 8; i++) {
            CHECK(cands[i].mv[0] == oc[i].mv[0]);
            CHECK(cands[i].mv[1] == oc[i].mv[1]);
        }
    }

    // Fixture B: search_diag = 1 -> all 8 positions per loop: 16.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::Bipred3x3Ctrls c = ctrls;
        c.searchDiag = 1;
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, c, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 16);
    }

    // Fixture C: use_best_list = 1 - diff > 0 (cost0 > cost1) -> only the
    // second loop; diff < 0 -> only the first.
    {
        std::uint32_t c0[4] = {300, 200, 300, 400};
        std::uint32_t c1[4] = {150, 250, 350, 450};
        const std::uint32_t* pc[2] = {c0, c1};
        l16_rdo::Bipred3x3Ctrls c = ctrls;
        c.useBestList = 1;
        // list0 idx0 = 300 vs list1 idx1 = 250: diff = 50 * 100 = 5000 > 0 ->
        // best_list = ref1_list = 1: second loop only (4 candidates).
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, c, pc, false, cmpStore,
                                     compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 4);
        // The first injected candidate is the second loop's (refined mv0).
        CHECK(cands[0].mv[1] == ((5 & 0xffff) | (0 << 16)));
        CHECK(cands[0].mv[0] != ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        // diff < 0: cost0 100 vs cost1 250 -> best_list = ref0_list = 0:
        // first loop only.
        std::uint32_t c2[4] = {100, 200, 300, 400};
        std::uint32_t c3[4] = {250, 250, 350, 450};
        const std::uint32_t* pc2[2] = {c2, c3};
        InterInjectedCandidate cands2[64];
        poisonArray(cands2, 64);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        bipred3x3CandidatesInjection(cands2, &cnt2, 64, &meResults, 0, 0, 0, sbMeMvRows, c, pc2, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected2);
        CHECK(cnt2 == 4);
        CHECK(cands2[0].mv[0] == ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        CHECK(cands2[0].mv[1] != ((5 & 0xffff) | (0 << 16)));
    }

    // Fixture D: the use_l0_l1_dev RETURN - one oversized deviation ends the
    // whole injection (not just the candidate). cost0[0]=100, cost1[1]=250
    // (the ME candidate's list1 idx is 1): diff = -15000; dev 40 -> 15000 >
    // 4000 -> return. A SECOND ME candidate follows (list0 idx 1, list1
    // idx 0: diff = (200-150)*100 = 5000, 5000 > 40*200 false -> it would
    // inject 8) - the return kills it too, a continue would let it inject.
    {
        l16_rdo::MeCandidate meCands2[2];
        meCands2[0] = meCands[0];
        meCands2[1] = {};
        meCands2[1].direction = 2;
        meCands2[1].refIdxL0 = 1;
        meCands2[1].refIdxL1 = 0;
        meCands2[1].ref0List = 0;
        meCands2[1].ref1List = 1;
        std::uint8_t totalMeIdx2[2] = {2, 0};
        l16_rdo::MeSbResults meResults2;
        meResults2.totalMeCandidateIndex = totalMeIdx2;
        meResults2.meCandidateArray = meCands2;
        l16_rdo::Bipred3x3Ctrls c = ctrls;
        c.useL0L1Dev = 40;
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults2, 0, 0, 0, sbMeMvRows, c, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount,
                                     bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 0);
        // The boundary: dev 150 -> 15000 > 15000 false -> injects (dev 149
        // still returns). Both ME candidates inject: 8 + 8.
        c.useL0L1Dev = 150;
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        bipred3x3CandidatesInjection(cands, &cnt2, 64, &meResults2, 0, 0, 0, sbMeMvRows, c, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount,
                                     bipredChooseBest, pruning, filtering, injected2);
        CHECK(cnt2 == 16);
        c.useL0L1Dev = 149;
        std::uint32_t cnt3 = 0;
        l16_rdo::InjectedMvCarrier injected3 = {};
        bipred3x3CandidatesInjection(cands, &cnt3, 64, &meResults2, 0, 0, 0, sbMeMvRows, c, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount,
                                     bipredChooseBest, pruning, filtering, injected3);
        CHECK(cnt3 == 0);
        // The single-candidate boundary on the original fixture: dev 150.
        c.useL0L1Dev = 150;
        std::uint32_t cnt4 = 0;
        l16_rdo::InjectedMvCarrier injected4 = {};
        bipred3x3CandidatesInjection(cands, &cnt4, 64, &meResults, 0, 0, 0, sbMeMvRows, c, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount,
                                     bipredChooseBest, pruning, filtering, injected4);
        CHECK(cnt4 == 8);
    }

    // Fixture E: do_3x3_bi - the nested inj_comp_modes runs after each AVG
    // candidate with the cmp_store reset; 8 AVG + 3 compound each = 32.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjCompCtrls cc = compCtrls;
        cc.totCompTypes = 4;  // DIST + DIFF0 + WEDGE per AVG
        l16_rdo::CmpStore cs = cmpStore;
        cs.pred0Cnt = 7;  // poisoned: the reset must clear it
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, ctrls, postCost, true,
                                     cs, cc, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 32);
        // The AVG/compound interleave: candidate 0 AVG, then DIST/DIFF/WEDGE.
        CHECK(cands[0].compoundType == 0);
        CHECK(cands[1].compoundType == 1);  // DISTWTD
        CHECK(cands[2].compoundType == 3);  // DIFFWTD
        CHECK(cands[3].compoundType == 2);  // WEDGE
        CHECK(cands[4].compoundType == 0);  // the second AVG
        CHECK(cs.pred0Cnt == 0);
        CHECK(cs.pred1Cnt == 0);
    }

    // Fixture F: the BI_3x3_GROUP pruning gate - filtering[2][0][1].doRef = 0
    // (list 0 idx 0) with closestRefs[2] = 0 kills the ME candidate.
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
        f[2][0][0].doRef = 0;
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 0, sbMeMvRows, ctrls, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, p, f, injected);
        CHECK(cnt == 0);
    }

    // Fixture G: the cap - the count pins, the writes continue in place, the
    // bookkeeping keeps growing.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 3, &meResults, 0, 0, 0, sbMeMvRows, ctrls, postCost, false,
                                     cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 2);  // INC stops at 2 (2+1 < 3 once)
        CHECK(injected.injectedMvCount == 8);
    }

    // Fixture H: hp = 1 - the (1 << !hp) factor is 1, raw offsets.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        bipred3x3CandidatesInjection(cands, &cnt, 64, &meResults, 0, 0, 1 /* hp */, sbMeMvRows, ctrls, postCost,
                                     false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, stack, refMvCount, bipredChooseBest, pruning, filtering, injected);
        CHECK(cnt == 8);
        // First loop position 0: mv1 = list1[1] + (-1, 0) = (4, 0).
        CHECK(cands[0].mv[1] == ((4 & 0xffff) | (0 << 16)));
        // Second loop position 0: mv0 = list0[0] + (-1, 0) = (3, -2).
        CHECK(cands[4].mv[0] == ((3 & 0xffff) | (((-2) & 0xffff) << 16)));
    }
}

// ---------------------------------------------------------------------------
// A4E-5: inject_mvp_candidates_ii (mode_decision.c:1520-1693).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injectMvpCandidatesIi injects NEAREST/NEAR and the compound NN pair") {
    // The oracle: the test-side transcription of mode_decision.c:1520-1693
    // (the nested injectors + the drl/compound twins are the landed tested
    // surfaces; the span under test is the ref-pair walk, the skip-mode
    // fold, the near-count caps and the bookkeeping).
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                                 const l16_rdo::CandidateMv refMvStack[l16_rdo::MODE_CTX_REF_FRAMES_MV]
                                     [MAX_REF_MV_STACK_SIZE_MD],
                                 const std::uint8_t* refMvCount, bool allowBipred, bool nearCountCtrlEnabled,
                                 std::uint8_t nearCount, std::uint8_t nearNearCount, std::uint8_t skipModeFlag,
                                 std::int32_t skipRefIdx0, std::int32_t skipRefIdx1, bool losslessSegment,
                                 bool doNearestNearest, bool doNearNear, l16_rdo::CmpStore& cmpStore,
                                 const l16_rdo::InjCompCtrls& compCtrls, l16_rdo::BlockSize bsize,
                                 const std::uint8_t* wmSampleInfoNum, const l16_rdo::InjNsCtrls& nsCtrls,
                                 l16_rdo::InjNsWalls& nsWalls, const l16_rdo::RefPruningCtrls& pruning,
                                 const l16_rdo::RefFilteringRes filtering, l16_rdo::InjectedMvCarrier& injected) {
            (void)cmpStore;  // the MVP path never resets the cmp_store
            std::uint32_t candIdx = total;
            l16_rdo::Mv nearestmv[2], nearmv[2], refMv[2];
            for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {
                const l16_rdo::MvReferenceFrame refPair = refFrameTypeArr[refIt];
                l16_rdo::MvReferenceFrame rf[2];
                l16_rdo::av1SetRefFrame(rf, (std::int8_t)refPair);
                if (rf[1] == NONE_FRAME_MV) {  // single ref/list
                    const l16_rdo::MvReferenceFrame frameType = rf[0];
                    const std::uint8_t listIdx = l16_rdo::getListIdx(rf[0]);
                    const std::uint8_t refIdx = l16_rdo::getRefFrameIdx(rf[0]);
                    if (!l16_rdo::isValidUnipredRef(pruning, filtering, 4 /* NRST_NEAR_GROUP */, listIdx,
                                                    refIdx)) {
                        continue;
                    }
                    // NEAREST
                    l16_rdo::Mv toInjMv;
                    toInjMv.as_int = refMvStack[frameType][0].this_mv.as_int;
                    if ((injected.injectedMvCount == 0 ||
                         l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int,
                                                      (std::int32_t)toInjMv.as_int,
                                                      (std::uint8_t)frameType) == false)) {
                        l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                        cand->mode = l16_rdo::NEARESTMV_PM;
                        cand->motionMode = 0;
                        cand->useIntrabc = 0;
                        cand->skipModeAllowed = false;
                        cand->drlIndex = 0;
                        cand->refFrame[0] = rf[0];
                        cand->refFrame[1] = rf[1];
                        cand->mv[0] = (std::int32_t)toInjMv.as_int;
                        cand->isInterintraUsed = 0;
                        cand->numProjRef = wmSampleInfoNum[frameType];
                        if (candIdx + 1 < maxCanCount) candIdx++;
                        l16_rdo::injNonSimpleModes(cands, &candIdx, maxCanCount, true,
                                                   nsCtrls.wmUseForMvp ? true : false, true, nsCtrls, pruning,
                                                   filtering, nsWalls);
                        injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv.as_int;
                        injected.injectedRefTypes[injected.injectedMvCount] = frameType;
                        ++injected.injectedMvCount;
                    }
                    // NEAR
                    const std::uint8_t maxDrlIndex = l16_rdo::getMaxDrlIndex(refMvCount[frameType],
                                                                             l16_rdo::NEARMV_PM);
                    std::uint8_t capMaxDrlIndex = 0;
                    if (nearCountCtrlEnabled) {
                        capMaxDrlIndex = (std::uint8_t)(nearCount < maxDrlIndex ? nearCount : maxDrlIndex);
                    }
                    for (std::uint8_t drli = 0; drli < capMaxDrlIndex; drli++) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, frameType, 0, l16_rdo::NEARMV_PM, drli,
                                                 nearestmv, nearmv, refMv);
                        toInjMv.as_int = nearmv[0].as_int;
                        if ((injected.injectedMvCount == 0 ||
                             l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int,
                                                          (std::int32_t)toInjMv.as_int,
                                                          (std::uint8_t)frameType) == false)) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                            cand->mode = l16_rdo::NEARMV_PM;
                            cand->motionMode = 0;
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->drlIndex = drli;
                            cand->refFrame[0] = rf[0];
                            cand->refFrame[1] = rf[1];
                            cand->mv[0] = (std::int32_t)toInjMv.as_int;
                            cand->isInterintraUsed = 0;
                            cand->numProjRef = wmSampleInfoNum[frameType];
                            if (candIdx + 1 < maxCanCount) candIdx++;
                            l16_rdo::injNonSimpleModes(cands, &candIdx, maxCanCount, true,
                                                       nsCtrls.wmUseForMvp ? true : false, true, nsCtrls,
                                                       pruning, filtering, nsWalls);
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = frameType;
                            ++injected.injectedMvCount;
                        }
                    }
                } else if (allowBipred) {
                    const std::uint8_t refIdx0 = l16_rdo::getRefFrameIdx(rf[0]);
                    const std::uint8_t refIdx1 = l16_rdo::getRefFrameIdx(rf[1]);
                    const std::uint8_t listIdx0 = l16_rdo::getListIdx(rf[0]);
                    const std::uint8_t listIdx1 = l16_rdo::getListIdx(rf[1]);
                    if (!l16_rdo::isValidBipredRef(pruning, filtering, 4 /* NRST_NEAR_GROUP */, listIdx0, refIdx0,
                                                   listIdx1, refIdx1)) {
                        continue;
                    }
                    // NEAREST_NEAREST
                    l16_rdo::Mv toInjMv0;
                    toInjMv0.as_int = refMvStack[refPair][0].this_mv.as_int;
                    l16_rdo::Mv toInjMv1;
                    toInjMv1.as_int = refMvStack[refPair][0].comp_mv.as_int;
                    if ((injected.injectedMvCount == 0 ||
                         l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                      (std::int32_t)toInjMv1.as_int,
                                                      (std::uint8_t)refPair) == false)) {
                        const bool isSkipMode = !losslessSegment && skipModeFlag &&
                            (rf[0] == (l16_rdo::MvReferenceFrame)skipRefIdx0) &&
                            (rf[1] == (l16_rdo::MvReferenceFrame)skipRefIdx1);
                        l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                        cand->mode = l16_rdo::NEAREST_NEARESTMV_PM;
                        cand->motionMode = 0;
                        cand->isInterintraUsed = 0;
                        cand->useIntrabc = 0;
                        cand->skipModeAllowed = isSkipMode ? true : false;
                        cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                        cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                        cand->drlIndex = 0;
                        cand->refFrame[0] = rf[0];
                        cand->refFrame[1] = rf[1];
                        cand->compoundType = 0;   // determine_compound_mode(MD_COMP_AVG)
                        cand->compGroupIdx = 0;
                        cand->compoundIdx = 1;
                        if (candIdx + 1 < maxCanCount) candIdx++;
                        if (doNearestNearest) {
                            // Don't reset cmp_store.pred0_cnt for MVP
                            l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                  filtering);
                        }
                        injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv0.as_int;
                        injected.injectedMvs[injected.injectedMvCount][1] = (std::int32_t)toInjMv1.as_int;
                        injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                        ++injected.injectedMvCount;
                    }
                    // NEAR_NEAR
                    const std::uint8_t maxDrlIndex =
                        l16_rdo::getMaxDrlIndex(refMvCount[refPair], l16_rdo::NEAR_NEARMV_PM);
                    std::uint8_t capMaxDrlIndex = 0;
                    if (nearCountCtrlEnabled) {
                        capMaxDrlIndex = (std::uint8_t)(nearNearCount < maxDrlIndex ? nearNearCount : maxDrlIndex);
                    }
                    for (std::uint8_t drli = 0; drli < capMaxDrlIndex; drli++) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, l16_rdo::NEAR_NEARMV_PM,
                                                 drli, nearestmv, nearmv, refMv);
                        toInjMv0.as_int = nearmv[0].as_int;
                        toInjMv1.as_int = nearmv[1].as_int;
                        if ((injected.injectedMvCount == 0 ||
                             l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                          (std::int32_t)toInjMv1.as_int,
                                                          (std::uint8_t)refPair) == false)) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                            cand->mode = l16_rdo::NEAR_NEARMV_PM;
                            cand->motionMode = 0;
                            cand->isInterintraUsed = 0;
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                            cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                            cand->drlIndex = drli;
                            cand->refFrame[0] = rf[0];
                            cand->refFrame[1] = rf[1];
                            cand->compoundType = 0;
                            cand->compGroupIdx = 0;
                            cand->compoundIdx = 1;
                            if (candIdx + 1 < maxCanCount) candIdx++;
                            if (doNearNear) {
                                l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                      filtering);
                            }
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv0.as_int;
                            injected.injectedMvs[injected.injectedMvCount][1] =
                                (std::int32_t)toInjMv1.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                            ++injected.injectedMvCount;
                        }
                    }
                }
            }
            return candIdx;
        }
    };

    // The ref-type fixture: LAST (single), the LAST+ALTREF2 compound (12),
    // BWDREF (single).
    const l16_rdo::MvReferenceFrame refTypes[3] = {1, 12, 5};
    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 3;
    stack[1][0].this_mv = l16_rdo::Mv{4, -2};
    stack[1][1].this_mv = l16_rdo::Mv{6, -4};
    stack[1][2].this_mv = l16_rdo::Mv{8, -6};
    stack[1][3].this_mv = l16_rdo::Mv{10, -8};
    stack[5][0].this_mv = l16_rdo::Mv{2, 3};
    stack[12][0].this_mv = l16_rdo::Mv{4, -2};
    stack[12][0].comp_mv = l16_rdo::Mv{5, 0};
    stack[12][1].this_mv = l16_rdo::Mv{6, -4};
    stack[12][1].comp_mv = l16_rdo::Mv{7, 1};
    stack[12][2].this_mv = l16_rdo::Mv{8, -6};
    stack[12][2].comp_mv = l16_rdo::Mv{9, 2};

    std::uint8_t wmSampleInfoNum[29] = {};
    wmSampleInfoNum[1] = 7;   // LAST
    wmSampleInfoNum[5] = 9;   // BWDREF
    wmSampleInfoNum[12] = 4;  // the compound

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 5;  // poisoned: the MVP path must NOT reset it
    cmpStore.pred1Cnt = 6;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    // The nested-injector controls: II disabled (4x4) so the MVP walk is the
    // only source; wm_use_wm_for_mvp off (no WARP at the nested call).
    l16_rdo::InjNsCtrls nsCtrls;
    nsCtrls.bsize = l16_rdo::BLOCK_4X4;
    nsCtrls.shape = l16_rdo::PART_N_MD;
    nsCtrls.iiEnabled = 1;
    nsCtrls.interIntraCfg = 1;
    nsCtrls.wmUseForMvp = 0;
    nsCtrls.obmcEnabled = 1;
    nsCtrls.obmcMaxBlkSize = 64;
    nsCtrls.obmcTransFaceOff = 0;
    nsCtrls.obmcRefineLevel = 1;
    nsCtrls.isMotionModeSwitchable = true;
    nsCtrls.forceIntegerMv = 1;
    nsCtrls.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    nsCtrls.overlappableNeighbors = 0;
    nsCtrls.allowWarpedMotion = true;
    nsCtrls.wmEnabled = 1;
    l16_rdo::InjNsWalls nsWalls = {};

    // Fixture A: no bipred, no near ctrl: LAST -> 1 NEAREST, BWD -> 1
    // NEAREST, the compound skipped. cmp_store untouched.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::CmpStore cs = cmpStore;
        injectMvpCandidatesIi(cands, &cnt, 16, refTypes, 3, stack, refMvCount, false, false, 0, 0, 0, 0, 0,
                              false, false, false, cs, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 2);
        CHECK(cands[0].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[0].mv[0] == ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        CHECK(cands[0].refFrame[0] == 1);
        CHECK(cands[0].numProjRef == 7);
        CHECK(cands[0].skipModeAllowed == false);
        CHECK(cands[1].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[1].mv[0] == ((2 & 0xffff) | ((3 & 0xffff) << 16)));
        CHECK(cands[1].refFrame[0] == 5);
        CHECK(cands[1].numProjRef == 9);
        CHECK(injected.injectedMvCount == 2);
        CHECK(cs.pred0Cnt == 5);  // the MVP path never resets the cmp_store
        // The oracle agreement.
        InterInjectedCandidate oc[16];
        poisonArray(oc, 16);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        l16_rdo::CmpStore ocs = cmpStore;
        l16_rdo::InjNsWalls owalls = nsWalls;
        ocnt = Oracle::run(oc, ocnt, 16, refTypes, 3, stack, refMvCount, false, false, 0, 0, 0, 0, 0, false,
                           false, false, ocs, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum, nsCtrls, owalls,
                           pruning, filtering, oinj);
        CHECK(ocnt == 2);
        for (std::uint32_t i = 0; i < 2; i++) {
            CHECK(cands[i].mv[0] == oc[i].mv[0]);
            CHECK(cands[i].mode == oc[i].mode);
            CHECK(cands[i].numProjRef == oc[i].numProjRef);
        }
    }

    // Fixture B: near ctrl enabled, nearCount 2, refMvCount[LAST] 3 -> max
    // drl 2, cap 2: LAST gets NEAREST + 2 NEAR.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectMvpCandidatesIi(cands, &cnt, 16, refTypes, 3, stack, refMvCount, false, true, 2, 2, 0, 0, 0,
                              false, false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, pruning, filtering, injected);
        // LAST: NEAREST + NEAR(0) + NEAR(1); BWD: NEAREST + 1 NEAR (the two
        // zero-MV stack entries collapse to one via the duplicate check).
        CHECK(cnt == 5);
        CHECK(cands[1].mode == l16_rdo::NEARMV_PM);
        CHECK(cands[1].drlIndex == 0);
        CHECK(cands[1].mv[0] == ((6 & 0xffff) | (((-4) & 0xffff) << 16)));  // stack[1][1]
        CHECK(cands[2].drlIndex == 1);
        CHECK(cands[2].mv[0] == ((8 & 0xffff) | (((-6) & 0xffff) << 16)));  // stack[1][2]
        CHECK(cands[3].refFrame[0] == 5);
        CHECK(cands[3].mv[0] == ((2 & 0xffff) | ((3 & 0xffff) << 16)));
        // BWDREF's first NEAR: stack[5][1] is the zero Mv; the second NEAR
        // (also zero) is suppressed as a duplicate.
        CHECK(cands[4].mv[0] == 0);
    }

    // Fixture C: the compound branch - allow_bipred, do_nearest_nearest with
    // compCtrls tot 4 (DIST/DIFF/WEDGE per NN), near_near off.
    {
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjCompCtrls cc = compCtrls;
        cc.totCompTypes = 4;
        injectMvpCandidatesIi(cands, &cnt, 32, refTypes, 3, stack, refMvCount, true, false, 0, 0, 0, 0, 0,
                              false, true, false, cmpStore, cc, l16_rdo::BLOCK_8X8, wmSampleInfoNum, nsCtrls,
                              nsWalls, pruning, filtering, injected);
        // LAST: 1 NEAREST; compound 12: NN + 3 compound; BWD: 1 NEAREST.
        CHECK(cnt == 6);
        CHECK(cands[1].mode == l16_rdo::NEAREST_NEARESTMV_PM);
        CHECK(cands[1].mv[0] == ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        CHECK(cands[1].mv[1] == ((5 & 0xffff) | ((0 & 0xffff) << 16)));
        CHECK(cands[1].compoundType == 0);
        CHECK(cands[1].compoundIdx == 1);
        CHECK(cands[1].skipModeAllowed == false);  // skip_mode_flag 0
        // The compound modes follow the AVG.
        CHECK(cands[2].compoundType == 1);
        CHECK(cands[3].compoundType == 3);
        CHECK(cands[4].compoundType == 2);
        CHECK(cands[5].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[5].refFrame[0] == 5);
    }

    // Fixture D: the skip-mode fold - flag 1 with the ref pair (1, 6) = the
    // compound's pair -> skip_mode_allowed true on the NN candidate.
    {
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectMvpCandidatesIi(cands, &cnt, 32, refTypes, 3, stack, refMvCount, true, false, 0, 0, 1, 1, 6,
                              false, false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, pruning, filtering, injected);
        // LAST: 1; compound: NN (skip allowed) ; BWD: 1.
        CHECK(cnt == 3);
        CHECK(cands[1].skipModeAllowed == true);
        // The lossless-segment fold kills it.
        InterInjectedCandidate c2[32];
        poisonArray(c2, 32);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        injectMvpCandidatesIi(c2, &cnt2, 32, refTypes, 3, stack, refMvCount, true, false, 0, 0, 1, 1, 6, true,
                              false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum, nsCtrls,
                              nsWalls, pruning, filtering, injected2);
        CHECK(cnt2 == 3);
        CHECK(c2[1].skipModeAllowed == false);
        // A mismatched ref pair keeps it false.
        InterInjectedCandidate c3[32];
        poisonArray(c3, 32);
        std::uint32_t cnt3 = 0;
        l16_rdo::InjectedMvCarrier injected3 = {};
        injectMvpCandidatesIi(c3, &cnt3, 32, refTypes, 3, stack, refMvCount, true, false, 0, 0, 1, 1, 5, false,
                              false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum, nsCtrls,
                              nsWalls, pruning, filtering, injected3);
        CHECK(cnt3 == 3);
        CHECK(c3[1].skipModeAllowed == false);
    }

    // Fixture E: NEAR_NEAR with do_near_near - the compound NEAR pair from
    // stack[12][1+drl].
    {
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjCompCtrls cc = compCtrls;
        cc.totCompTypes = 4;
        injectMvpCandidatesIi(cands, &cnt, 32, refTypes, 3, stack, refMvCount, true, true, 1, 1, 0, 0, 0,
                              false, false, true, cmpStore, cc, l16_rdo::BLOCK_8X8, wmSampleInfoNum, nsCtrls,
                              nsWalls, pruning, filtering, injected);
        // LAST: NEAREST + 1 NEAR (nearCount 1); compound: NN (no compounds -
        // do_nearest_nearest off) + NEAR_NEAR (nearNearCount 1) + its 3
        // compound modes; BWD: NEAREST + 1 NEAR (the zero-MV duplicate check
        // collapses the second).
        CHECK(cnt == 9);
        // The NEAR_NEAR candidate: nearmv from stack[12][1].
        CHECK(cands[3].mode == l16_rdo::NEAR_NEARMV_PM);
        CHECK(cands[3].mv[0] == ((6 & 0xffff) | (((-4) & 0xffff) << 16)));
        CHECK(cands[3].mv[1] == ((7 & 0xffff) | ((1 & 0xffff) << 16)));
        CHECK(cands[3].drlIndex == 0);
        // Its compound modes follow.
        CHECK(cands[4].compoundType == 1);
        CHECK(cands[5].compoundType == 3);
        CHECK(cands[6].compoundType == 2);
    }

    // Fixture F: the duplicate suppression - the LAST NEAREST mv pre-loaded.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injected.injectedMvCount = 1;
        injected.injectedRefTypes[0] = 1;
        injected.injectedMvs[0][0] = (4 & 0xffff) | (((-2) & 0xffff) << 16);
        injectMvpCandidatesIi(cands, &cnt, 16, refTypes, 3, stack, refMvCount, false, false, 0, 0, 0, 0, 0,
                              false, false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 1);  // only BWD's NEAREST
        CHECK(cands[0].refFrame[0] == 5);
    }

    // Fixture G: the NRST_NEAR_GROUP gate - filtering[4][0][0].doRef = 0
    // kills both single-ref candidates (list 0, ref idx 0).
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
        f[4][0][0].doRef = 0;
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectMvpCandidatesIi(cands, &cnt, 16, refTypes, 3, stack, refMvCount, false, false, 0, 0, 0, 0, 0,
                              false, false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, p, f, injected);
        // The gate kills LAST (list 0, idx 0); BWD (list 1) survives.
        CHECK(cnt == 1);
        CHECK(cands[0].refFrame[0] == 5);
    }

    // Fixture H: the max_can_count cap - the count pins at 1, the BWD
    // NEAREST writes in place at index 1, the bookkeeping keeps growing.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectMvpCandidatesIi(cands, &cnt, 2, refTypes, 3, stack, refMvCount, false, false, 0, 0, 0, 0, 0,
                              false, false, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8, wmSampleInfoNum,
                              nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 1);  // LAST injects (0 -> 1); BWD's INC hits the cap
        CHECK(injected.injectedMvCount == 2);
        CHECK(cands[0].refFrame[0] == 1);
        CHECK(cands[1].refFrame[0] == 5);  // written in place at the capped index
    }
}

// ---------------------------------------------------------------------------
// A4E-6: inject_new_nearest_new_comb_candidates (mode_decision.c:1695-1908).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injectNewNearestNewComb injects the NN/NEW_NEAREST/NEW_NEAR/NEAR_NEW set") {
    // The oracle: the test-side transcription of mode_decision.c:1695-1908.
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                                 const l16_rdo::CandidateMv refMvStack[l16_rdo::MODE_CTX_REF_FRAMES_MV]
                                     [MAX_REF_MV_STACK_SIZE_MD],
                                 const std::uint8_t* refMvCount, const l16_rdo::Mv* const sbMeMv[2],
                                 const l16_rdo::MeSbResults* meResults, std::uint32_t meBlockOffset,
                                 std::uint32_t meCandOffset, std::uint8_t newNearestNearCombInjection,
                                 bool doNearestNearNew, l16_rdo::CmpStore& cmpStore,
                                 const l16_rdo::InjCompCtrls& compCtrls, l16_rdo::BlockSize bsize,
                                 const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
                                 l16_rdo::InjectedMvCarrier& injected) {
            std::uint32_t candIdx = total;
            l16_rdo::Mv nearestmv[2], nearmv[2], refMv[2];
            for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {
                const l16_rdo::MvReferenceFrame refPair = refFrameTypeArr[refIt];
                l16_rdo::MvReferenceFrame rf[2];
                l16_rdo::av1SetRefFrame(rf, (std::int8_t)refPair);
                if (rf[1] == NONE_FRAME_MV) {
                    continue;
                }
                const std::uint8_t refIdx0 = l16_rdo::getRefFrameIdx(rf[0]);
                const std::uint8_t refIdx1 = l16_rdo::getRefFrameIdx(rf[1]);
                const std::uint8_t listIdx0 = l16_rdo::getListIdx(rf[0]);
                const std::uint8_t listIdx1 = l16_rdo::getListIdx(rf[1]);
                if (!l16_rdo::isValidUnipredRef(pruning, filtering, 3 /* NRST_NEW_NEAR_GROUP */, listIdx0,
                                                refIdx0) ||
                    !l16_rdo::isValidUnipredRef(pruning, filtering, 3, listIdx1, refIdx1)) {
                    continue;
                }
                l16_rdo::Mv toInjMv0, toInjMv1;
                {  // NEAREST_NEWMV
                    toInjMv0.as_int = refMvStack[refPair][0].this_mv.as_int;
                    toInjMv1 = sbMeMv[listIdx1][refIdx1];
                    const bool injMv = (injected.injectedMvCount == 0 ||
                                        !l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                                      (std::int32_t)toInjMv1.as_int,
                                                                      (std::uint8_t)refPair)) &&
                        l16_rdo::isMeDataPresent(meBlockOffset, meCandOffset, meResults,
                                                 l16_rdo::getListIdx(rf[1]), refIdx1);
                    if (injMv) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, l16_rdo::NEAREST_NEWMV_PM, 0,
                                                 nearestmv, nearmv, refMv);
                        l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                        cand->mode = l16_rdo::NEAREST_NEWMV_PM;
                        cand->motionMode = 0;
                        cand->isInterintraUsed = 0;
                        cand->useIntrabc = 0;
                        cand->skipModeAllowed = false;
                        cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                        cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                        cand->drlIndex = 0;
                        cand->refFrame[0] = rf[0];
                        cand->refFrame[1] = rf[1];
                        cand->predMv[1] = (std::int32_t)refMv[1].as_int;
                        cand->compoundType = 0;
                        cand->compGroupIdx = 0;
                        cand->compoundIdx = 1;
                        if (candIdx + 1 < maxCanCount) candIdx++;
                        if (doNearestNearNew) {
                            cmpStore.pred0Cnt = 0;
                            cmpStore.pred1Cnt = 0;
                            l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                  filtering);
                        }
                        injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv0.as_int;
                        injected.injectedMvs[injected.injectedMvCount][1] = (std::int32_t)toInjMv1.as_int;
                        injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                        ++injected.injectedMvCount;
                    }
                }
                {  // NEW_NEARESTMV
                    toInjMv0 = sbMeMv[listIdx0][refIdx0];
                    toInjMv1.as_int = refMvStack[refPair][0].comp_mv.as_int;
                    const bool injMv = (injected.injectedMvCount == 0 ||
                                        !l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                                      (std::int32_t)toInjMv1.as_int,
                                                                      (std::uint8_t)refPair)) &&
                        l16_rdo::isMeDataPresent(meBlockOffset, meCandOffset, meResults, 0, refIdx0);
                    if (injMv) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, l16_rdo::NEW_NEARESTMV_PM, 0,
                                                 nearestmv, nearmv, refMv);
                        l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                        cand->mode = l16_rdo::NEW_NEARESTMV_PM;
                        cand->motionMode = 0;
                        cand->isInterintraUsed = 0;
                        cand->useIntrabc = 0;
                        cand->skipModeAllowed = false;
                        cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                        cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                        cand->drlIndex = 0;
                        cand->refFrame[0] = rf[0];
                        cand->refFrame[1] = rf[1];
                        cand->predMv[0] = (std::int32_t)refMv[0].as_int;
                        cand->compoundType = 0;
                        cand->compGroupIdx = 0;
                        cand->compoundIdx = 1;
                        if (candIdx + 1 < maxCanCount) candIdx++;
                        if (doNearestNearNew) {
                            cmpStore.pred0Cnt = 0;
                            cmpStore.pred1Cnt = 0;
                            l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                  filtering);
                        }
                        injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv0.as_int;
                        injected.injectedMvs[injected.injectedMvCount][1] = (std::int32_t)toInjMv1.as_int;
                        injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                        ++injected.injectedMvCount;
                    }
                }
                if (newNearestNearCombInjection >= 2) {
                    continue;
                }
                {  // NEW_NEARMV
                    const std::uint8_t maxDrlIndex =
                        l16_rdo::getMaxDrlIndex(refMvCount[refPair], l16_rdo::NEW_NEARMV_PM);
                    for (std::uint8_t drli = 0; drli < maxDrlIndex; drli++) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, l16_rdo::NEW_NEARMV_PM, drli,
                                                 nearestmv, nearmv, refMv);
                        toInjMv0 = sbMeMv[listIdx0][refIdx0];
                        toInjMv1.as_int = nearmv[1].as_int;
                        const bool injMv = (injected.injectedMvCount == 0 ||
                                            !l16_rdo::mvIsAlreadyInjected(injected,
                                                                          (std::int32_t)toInjMv0.as_int,
                                                                          (std::int32_t)toInjMv1.as_int,
                                                                          (std::uint8_t)refPair)) &&
                            l16_rdo::isMeDataPresent(meBlockOffset, meCandOffset, meResults, 0, refIdx0);
                        if (injMv) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                            cand->mode = l16_rdo::NEW_NEARMV_PM;
                            cand->motionMode = 0;
                            cand->isInterintraUsed = 0;
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                            cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                            cand->drlIndex = drli;
                            cand->refFrame[0] = rf[0];
                            cand->refFrame[1] = rf[1];
                            cand->predMv[0] = (std::int32_t)refMv[0].as_int;
                            cand->compoundType = 0;
                            cand->compGroupIdx = 0;
                            cand->compoundIdx = 1;
                            if (candIdx + 1 < maxCanCount) candIdx++;
                            if (doNearestNearNew) {
                                cmpStore.pred0Cnt = 0;
                                cmpStore.pred1Cnt = 0;
                                l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                      filtering);
                            }
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv0.as_int;
                            injected.injectedMvs[injected.injectedMvCount][1] =
                                (std::int32_t)toInjMv1.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                            ++injected.injectedMvCount;
                        }
                    }
                }
                {  // NEAR_NEWMV
                    const std::uint8_t maxDrlIndex =
                        l16_rdo::getMaxDrlIndex(refMvCount[refPair], l16_rdo::NEAR_NEWMV_PM);
                    for (std::uint8_t drli = 0; drli < maxDrlIndex; drli++) {
                        l16_rdo::getAv1MvPredDrl(refMvStack, refMvCount, refPair, 1, l16_rdo::NEAR_NEWMV_PM, drli,
                                                 nearestmv, nearmv, refMv);
                        toInjMv0.as_int = nearmv[0].as_int;
                        toInjMv1 = sbMeMv[listIdx1][refIdx1];
                        const bool injMv = (injected.injectedMvCount == 0 ||
                                            !l16_rdo::mvIsAlreadyInjected(injected,
                                                                          (std::int32_t)toInjMv0.as_int,
                                                                          (std::int32_t)toInjMv1.as_int,
                                                                          (std::uint8_t)refPair)) &&
                            l16_rdo::isMeDataPresent(meBlockOffset, meCandOffset, meResults, listIdx1, refIdx1);
                        if (injMv) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candIdx];
                            cand->mode = l16_rdo::NEAR_NEWMV_PM;
                            cand->motionMode = 0;
                            cand->isInterintraUsed = 0;
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                            cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                            cand->drlIndex = drli;
                            cand->refFrame[0] = rf[0];
                            cand->refFrame[1] = rf[1];
                            cand->predMv[1] = (std::int32_t)refMv[1].as_int;
                            cand->compoundType = 0;
                            cand->compGroupIdx = 0;
                            cand->compoundIdx = 1;
                            if (candIdx + 1 < maxCanCount) candIdx++;
                            if (doNearestNearNew) {
                                cmpStore.pred0Cnt = 0;
                                cmpStore.pred1Cnt = 0;
                                l16_rdo::injCompModes(cands, &candIdx, maxCanCount, compCtrls, bsize, pruning,
                                                      filtering);
                            }
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv0.as_int;
                            injected.injectedMvs[injected.injectedMvCount][1] =
                                (std::int32_t)toInjMv1.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                            ++injected.injectedMvCount;
                        }
                    }
                }
            }
            return candIdx;
        }
    };

    const l16_rdo::MvReferenceFrame refTypes[1] = {12};  // LAST + ALTREF2
    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 3;
    stack[12][0].this_mv = l16_rdo::Mv{4, -2};
    stack[12][0].comp_mv = l16_rdo::Mv{5, 0};
    stack[12][1].this_mv = l16_rdo::Mv{6, -4};
    stack[12][1].comp_mv = l16_rdo::Mv{7, 1};
    stack[12][2].this_mv = l16_rdo::Mv{8, -6};
    stack[12][2].comp_mv = l16_rdo::Mv{9, 2};

    l16_rdo::Mv sbMeMvStore[2][8];
    for (int l = 0; l < 2; l++)
        for (int r = 0; r < 8; r++) {
            sbMeMvStore[l][r].x = (std::int16_t)(20 + l * 10);
            sbMeMvStore[l][r].y = (std::int16_t)(5 + r);
        }
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvStore[0], sbMeMvStore[1]};

    // ME data present for (list0, ref0) and (list1, ref1) - the ALTREF2 slot
    // is ref_idx 1 of list 1, which the NN/NEAR_NEW gates probe.
    l16_rdo::MeCandidate meCands[2];
    meCands[0] = {};
    meCands[0].direction = 0;
    meCands[0].refIdxL0 = 0;
    meCands[0].ref0List = 0;
    meCands[1] = {};
    meCands[1].direction = 1;
    meCands[1].refIdxL1 = 1;
    meCands[1].ref1List = 1;
    std::uint8_t totalMeIdx[2] = {2, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    meResults.meCandidateArray = meCands;

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 5;
    cmpStore.pred1Cnt = 6;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 4;
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    // Fixture A: level 1, do_nearest_near_new: 6 base + 3 compound each = 24.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::CmpStore cs = cmpStore;
        injectNewNearestNewCombCandidates(cands, &cnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults, 0, 0, 1, true, cs, compCtrls, l16_rdo::BLOCK_8X8,
                                          pruning, filtering, injected);
        CHECK(cnt == 24);
        // NEAREST_NEWMV: mv0 = stack, mv1 = sb_me_mv[list1][0] = (30, 5).
        CHECK(cands[0].mode == l16_rdo::NEAREST_NEWMV_PM);
        CHECK(cands[0].mv[0] == ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        CHECK(cands[0].mv[1] == ((30 & 0xffff) | ((6 & 0xffff) << 16)));  // sb_me_mv[list1][1]
        CHECK(cands[0].predMv[1] == ((5 & 0xffff) | ((0 & 0xffff) << 16)));  // stack comp_mv
        CHECK(cands[0].compoundType == 0);
        // Its 3 compound modes.
        CHECK(cands[1].compoundType == 1);
        CHECK(cands[2].compoundType == 3);
        CHECK(cands[3].compoundType == 2);
        // NEW_NEARESTMV: mv0 = sb_me_mv[list0][0] = (20, 5), mv1 = stack comp.
        CHECK(cands[4].mode == l16_rdo::NEW_NEARESTMV_PM);
        CHECK(cands[4].mv[0] == ((20 & 0xffff) | ((5 & 0xffff) << 16)));
        CHECK(cands[4].mv[1] == ((5 & 0xffff) | ((0 & 0xffff) << 16)));
        CHECK(cands[4].predMv[0] == ((4 & 0xffff) | (((-2) & 0xffff) << 16)));
        // NEW_NEARMV(0): mv0 = (20,5), mv1 = nearmv[1] = stack[12][1].comp_mv.
        CHECK(cands[8].mode == l16_rdo::NEW_NEARMV_PM);
        CHECK(cands[8].mv[1] == ((7 & 0xffff) | ((1 & 0xffff) << 16)));
        CHECK(cands[8].predMv[0] == ((6 & 0xffff) | (((-4) & 0xffff) << 16)));
        // NEAR_NEWMV(0): mv0 = nearmv[0] = stack[12][1].this_mv, mv1 = ME mv.
        CHECK(cands[16].mode == l16_rdo::NEAR_NEWMV_PM);
        CHECK(cands[16].mv[0] == ((6 & 0xffff) | (((-4) & 0xffff) << 16)));
        CHECK(cands[16].mv[1] == ((30 & 0xffff) | ((6 & 0xffff) << 16)));  // sb_me_mv[list1][1]
        CHECK(cands[16].predMv[1] == ((7 & 0xffff) | ((1 & 0xffff) << 16)));
        // The cmp_store resets happened (the last write cleared both).
        CHECK(cs.pred0Cnt == 0);
        CHECK(cs.pred1Cnt == 0);
        // The oracle agreement.
        InterInjectedCandidate oc[64];
        poisonArray(oc, 64);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        l16_rdo::CmpStore ocs = cmpStore;
        ocnt = Oracle::run(oc, ocnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows, &meResults, 0, 0, 1, true,
                           ocs, compCtrls, l16_rdo::BLOCK_8X8, pruning, filtering, oinj);
        CHECK(ocnt == 24);
        for (std::uint32_t i = 0; i < 24; i++) {
            CHECK(cands[i].mode == oc[i].mode);
            CHECK(cands[i].mv[0] == oc[i].mv[0]);
            CHECK(cands[i].mv[1] == oc[i].mv[1]);
            CHECK(cands[i].drlIndex == oc[i].drlIndex);
        }
    }

    // Fixture B: level 2 - only NN + NEW_NEAREST (+ compounds) = 8.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewNearestNewCombCandidates(cands, &cnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults, 0, 0, 2, true, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                                          pruning, filtering, injected);
        CHECK(cnt == 8);
        CHECK(cands[4].mode == l16_rdo::NEW_NEARESTMV_PM);
        CHECK(cands[5].compoundType == 1);
        CHECK(cands[6].compoundType == 3);
        CHECK(cands[7].compoundType == 2);
        CHECK(cands[8].mode == kPoison);  // the level-2 cut
    }

    // Fixture C: me data missing for list1 -> NN and NEAR_NEW skipped; the
    // NEW_NEAREST and NEW_NEAR families (gated on list0 data) survive.
    {
        std::uint8_t totalMeIdx1[2] = {1, 0};
        l16_rdo::MeSbResults meResults1;
        meResults1.totalMeCandidateIndex = totalMeIdx1;
        meResults1.meCandidateArray = meCands;  // only the list-0 entry
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewNearestNewCombCandidates(cands, &cnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults1, 0, 0, 1, false, cmpStore, compCtrls,
                                          l16_rdo::BLOCK_8X8, pruning, filtering, injected);
        // NEW_NEAREST (1) + NEW_NEAR x2 = 3 (no compounds, do flag off).
        CHECK(cnt == 3);
        CHECK(cands[0].mode == l16_rdo::NEW_NEARESTMV_PM);
        CHECK(cands[1].mode == l16_rdo::NEW_NEARMV_PM);
        CHECK(cands[2].mode == l16_rdo::NEW_NEARMV_PM);
        CHECK(cands[2].drlIndex == 1);
    }

    // Fixture D: the duplicate suppression - pre-load the NN pair.
    {
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injected.injectedMvCount = 1;
        injected.injectedRefTypes[0] = 12;
        injected.injectedMvs[0][0] = (4 & 0xffff) | (((-2) & 0xffff) << 16);
        injected.injectedMvs[0][1] = (30 & 0xffff) | ((6 & 0xffff) << 16);
        injectNewNearestNewCombCandidates(cands, &cnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults, 0, 0, 1, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                                          pruning, filtering, injected);
        CHECK(cnt == 5);  // NN killed: NEW_NEAREST + 2 NEW_NEAR + 2 NEAR_NEW
        CHECK(cands[0].mode == l16_rdo::NEW_NEARESTMV_PM);
    }

    // Fixture E: the NRST_NEW_NEAR_GROUP gate - filtering[3][1][0] = 0 kills
    // the whole ref pair (list 1 = ALTREF2's list).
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
        f[3][1][1].doRef = 0;
        InterInjectedCandidate cands[64];
        poisonArray(cands, 64);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewNearestNewCombCandidates(cands, &cnt, 64, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults, 0, 0, 1, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                                          p, f, injected);
        CHECK(cnt == 0);
    }

    // Fixture F: the cap.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewNearestNewCombCandidates(cands, &cnt, 5, refTypes, 1, stack, refMvCount, sbMeMvRows,
                                          &meResults, 0, 0, 1, true, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                                          pruning, filtering, injected);
        CHECK(cnt == 4);  // INC stops at 4 (4+1 < 5 once)
        // inj_comp_modes adds no bookkeeping (it records no injected mvs) -
        // only the 6 base candidates grew the carrier.
        CHECK(injected.injectedMvCount == 6);
    }
}

// ---------------------------------------------------------------------------
// A4E-7: inject_new_candidates (mode_decision.c:2517-2639).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injectNewCandidates injects raw ME mvs + the NEW_NEWMV chain") {
    // The oracle: the test-side transcription of mode_decision.c:2517-2639.
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MeSbResults* meResults, std::uint32_t meBlockOffset,
                                 std::uint32_t meCandOffset, bool reduceUnipredCandidates, bool allowBipred,
                                 bool intraBorderedNeighbouring,
                                 const l16_rdo::CandidateMv refMvStack[l16_rdo::MODE_CTX_REF_FRAMES_MV]
                                     [MAX_REF_MV_STACK_SIZE_MD],
                                 const std::uint8_t* refMvCount, const l16_rdo::ChooseBestMvCtx& chooseBest,
                                 const std::uint8_t* wmSampleInfoNum, bool doMe,
                                 const l16_rdo::Mv* const sbMeMvRows[2], l16_rdo::CmpStore& cmpStore,
                                 const l16_rdo::InjCompCtrls& compCtrls, l16_rdo::BlockSize bsize,
                                 const l16_rdo::InjNsCtrls& nsCtrls, l16_rdo::InjNsWalls& nsWalls,
                                 const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
                                 l16_rdo::InjectedMvCarrier& injected) {
            std::uint32_t candTotalCnt = total;
            l16_rdo::Mv bestPredMv[2] = {};
            const std::uint8_t totalMeCnt = meResults->totalMeCandidateIndex[meBlockOffset];
            const l16_rdo::MeCandidate* meBlockResults = &meResults->meCandidateArray[meCandOffset];
            for (std::uint8_t meCandidateIndex = 0; meCandidateIndex < totalMeCnt; ++meCandidateIndex) {
                const l16_rdo::MeCandidate* p = &meBlockResults[meCandidateIndex];
                const std::uint8_t interDirection = p->direction;
                const std::uint8_t list0RefIndex = p->refIdxL0;
                const std::uint8_t list1RefIndex = p->refIdxL1;
                if (reduceUnipredCandidates) {
                    if ((totalMeCnt > 3) && (interDirection != 2)) {
                        continue;
                    }
                }
                if (interDirection < 2 /* BI_PRED */) {
                    const std::uint8_t listIdx = interDirection;
                    const std::uint8_t refIdx = listIdx == 0 ? list0RefIndex : list1RefIndex;
                    if (!l16_rdo::isValidUnipredRef(pruning, filtering, 0 /* PA_ME_GROUP */, listIdx, refIdx)) {
                        continue;
                    }
                    l16_rdo::Mv toInjMv = sbMeMvRows[listIdx][refIdx];
                    const std::int32_t toInjectRefType = l16_rdo::getRefFrameType(listIdx, refIdx);
                    if ((injected.injectedMvCount == 0 ||
                         l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv.as_int,
                                                      (std::int32_t)toInjMv.as_int,
                                                      (std::uint8_t)toInjectRefType) == false)) {
                        std::uint8_t drlIndex = 0;
                        l16_rdo::chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,
                                                     chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                                     chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                                     (l16_rdo::MvReferenceFrame)toInjectRefType,
                                                     l16_rdo::NEWMV_PM, toInjMv, l16_rdo::Mv{0, 0}, &drlIndex,
                                                     bestPredMv);
                        if (!injected.corruptedMvCheck ||
                            l16_rdo::isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                   (std::int32_t)bestPredMv[1].as_int,
                                                   (std::int32_t)toInjMv.as_int, (std::int32_t)toInjMv.as_int, 0)) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->mode = l16_rdo::NEWMV_PM;
                            cand->drlIndex = drlIndex;
                            cand->mv[0] = (std::int32_t)toInjMv.as_int;
                            cand->refFrame[0] = toInjectRefType;
                            cand->refFrame[1] = -1;
                            cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;
                            cand->isInterintraUsed = 0;
                            cand->motionMode = 0;
                            cand->numProjRef = wmSampleInfoNum[toInjectRefType];
                            if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                            l16_rdo::injNonSimpleModes(cands, &candTotalCnt, maxCanCount, true, true, true,
                                                       nsCtrls, pruning, filtering, nsWalls);
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;
                            ++injected.injectedMvCount;
                        }
                    }
                } else if (allowBipred && !intraBorderedNeighbouring) {
                    if (!l16_rdo::isValidBipredRef(pruning, filtering, 0 /* PA_ME_GROUP */, p->ref0List,
                                                   list0RefIndex, p->ref1List, list1RefIndex)) {
                        continue;
                    }
                    const l16_rdo::Mv toInjMv0 = sbMeMvRows[p->ref0List][list0RefIndex];
                    const l16_rdo::Mv toInjMv1 = sbMeMvRows[p->ref1List][list1RefIndex];
                    const std::int32_t rfArr[2] = {l16_rdo::getRefFrameType(p->ref0List, list0RefIndex),
                                                   l16_rdo::getRefFrameType(p->ref1List, list1RefIndex)};
                    const std::int32_t toInjectRefType = l16_rdo::av1RefFrameType((const std::int32_t*)rfArr);
                    if ((injected.injectedMvCount == 0 ||
                         l16_rdo::mvIsAlreadyInjected(injected, (std::int32_t)toInjMv0.as_int,
                                                      (std::int32_t)toInjMv1.as_int,
                                                      (std::uint8_t)toInjectRefType) == false)) {
                        std::uint8_t drlIndex = 0;
                        l16_rdo::chooseBestAv1MvPred(refMvStack, refMvCount, chooseBest.shutFastRate,
                                                     chooseBest.approxInterRate, chooseBest.nmvVecCost,
                                                     chooseBest.nmvCostStack, chooseBest.drlModeFacBits,
                                                     (l16_rdo::MvReferenceFrame)toInjectRefType,
                                                     l16_rdo::NEW_NEWMV_PM, toInjMv0, toInjMv1, &drlIndex,
                                                     bestPredMv);
                        if (!injected.corruptedMvCheck ||
                            l16_rdo::isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                   (std::int32_t)bestPredMv[1].as_int,
                                                   (std::int32_t)toInjMv0.as_int, (std::int32_t)toInjMv1.as_int, 1)) {
                            l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                            cand->useIntrabc = 0;
                            cand->skipModeAllowed = false;
                            cand->drlIndex = drlIndex;
                            cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                            cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                            cand->mode = l16_rdo::NEW_NEWMV_PM;
                            cand->motionMode = 0;
                            cand->isInterintraUsed = 0;
                            cand->refFrame[0] = rfArr[0];
                            cand->refFrame[1] = rfArr[1];
                            cand->predMv[0] = (std::int32_t)bestPredMv[0].as_int;
                            cand->predMv[1] = (std::int32_t)bestPredMv[1].as_int;
                            cand->compoundType = 0;
                            cand->compGroupIdx = 0;
                            cand->compoundIdx = 1;
                            if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                            if (doMe) {
                                cmpStore.pred0Cnt = 0;
                                cmpStore.pred1Cnt = 0;
                                l16_rdo::injCompModes(cands, &candTotalCnt, maxCanCount, compCtrls, bsize,
                                                      pruning, filtering);
                            }
                            injected.injectedMvs[injected.injectedMvCount][0] =
                                (std::int32_t)toInjMv0.as_int;
                            injected.injectedMvs[injected.injectedMvCount][1] =
                                (std::int32_t)toInjMv1.as_int;
                            injected.injectedRefTypes[injected.injectedMvCount] = toInjectRefType;
                            ++injected.injectedMvCount;
                        }
                    }
                }
            }
            return candTotalCnt;
        }
    };

    // The ME fixture: dir0 (list0 ref0), dir1 (list1 ref0), BI (l0 r0 / l1 r0).
    l16_rdo::MeCandidate meCands[3];
    meCands[0] = {};
    meCands[0].direction = 0;
    meCands[0].refIdxL0 = 0;
    meCands[1] = {};
    meCands[1].direction = 1;
    meCands[1].refIdxL1 = 0;
    meCands[2] = {};
    meCands[2].direction = 2;
    meCands[2].refIdxL0 = 0;
    meCands[2].refIdxL1 = 0;
    meCands[2].ref0List = 0;
    meCands[2].ref1List = 1;
    std::uint8_t totalMeIdx[2] = {3, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    meResults.meCandidateArray = meCands;

    l16_rdo::Mv sbMeMvStore[2][8];
    for (int l = 0; l < 2; l++)
        for (int r = 0; r < 8; r++) {
            sbMeMvStore[l][r].x = (std::int16_t)(1 + l * 2);
            sbMeMvStore[l][r].y = (std::int16_t)(-3 + r);
        }
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvStore[0], sbMeMvStore[1]};

    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;
    stack[1][0].this_mv = sbMeMvStore[0][0];   // LAST
    stack[5][0].this_mv = sbMeMvStore[1][0];   // BWDREF
    stack[8][0].this_mv = sbMeMvStore[0][0];   // the LAST+BWDREF compound
    stack[8][0].comp_mv = sbMeMvStore[1][0];
    l16_rdo::ChooseBestMvCtx chooseBest;
    chooseBest.shutFastRate = false;
    chooseBest.approxInterRate = 0;
    static const std::int32_t nmvVecCost[10] = {0};
    static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
    static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    chooseBest.nmvVecCost = nmvVecCost;
    chooseBest.nmvCostStack = nmvCostStack;
    chooseBest.drlModeFacBits = drlModeFacBits;

    std::uint8_t wmSampleInfoNum[29] = {};
    wmSampleInfoNum[1] = 3;
    wmSampleInfoNum[5] = 4;
    wmSampleInfoNum[8] = 5;

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 5;
    cmpStore.pred1Cnt = 6;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    // The nested-injector controls: warp off (allow_warped_motion false), II
    // off (4x4), OBMC with no neighbours.
    l16_rdo::InjNsCtrls nsCtrls;
    nsCtrls.bsize = l16_rdo::BLOCK_4X4;
    nsCtrls.shape = l16_rdo::PART_N_MD;
    nsCtrls.iiEnabled = 1;
    nsCtrls.interIntraCfg = 1;
    nsCtrls.allowWarpedMotion = false;
    nsCtrls.overlappableNeighbors = 0;
    nsCtrls.obmcEnabled = 1;
    nsCtrls.obmcMaxBlkSize = 64;
    nsCtrls.obmcTransFaceOff = 0;
    nsCtrls.isMotionModeSwitchable = true;
    nsCtrls.forceIntegerMv = 1;
    nsCtrls.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    l16_rdo::InjNsWalls nsWalls = {};

    // Fixture A: 3 candidates (NEWMV LAST, NEWMV BWD, NEW_NEWMV LAST+BWDREF),
    // no compound chain.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::CmpStore cs = cmpStore;
        injectNewCandidates(cands, &cnt, 16, &meResults, 0, 0, false, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cs, compCtrls, l16_rdo::BLOCK_8X8, nsCtrls,
                            nsWalls, pruning, filtering, injected);
        CHECK(cnt == 3);
        CHECK(cands[0].mode == l16_rdo::NEWMV_PM);
        CHECK(cands[0].mv[0] == ((1 & 0xffff) | (((-3) & 0xffff) << 16)));
        CHECK(cands[0].refFrame[0] == 1);
        CHECK(cands[0].predMv[0] == ((1 & 0xffff) | (((-3) & 0xffff) << 16)));  // the stack this_mv
        CHECK(cands[0].numProjRef == 3);
        CHECK(cands[1].refFrame[0] == 5);
        CHECK(cands[1].numProjRef == 4);
        CHECK(cands[2].mode == l16_rdo::NEW_NEWMV_PM);
        CHECK(cands[2].refFrame[0] == 1);
        CHECK(cands[2].refFrame[1] == 5);
        CHECK(cands[2].mv[0] == ((1 & 0xffff) | (((-3) & 0xffff) << 16)));
        CHECK(cands[2].mv[1] == ((3 & 0xffff) | (((-3) & 0xffff) << 16)));
        CHECK(cands[2].compoundType == 0);
        CHECK(cands[2].compGroupIdx == 0);
        CHECK(cands[2].compoundIdx == 1);
        CHECK(cs.pred0Cnt == 5);  // do_me off: no reset
        CHECK(injected.injectedMvCount == 3);
        CHECK(injected.injectedRefTypes[2] == 8);  // LAST+BWDREF = compound 8
        // The oracle agreement.
        InterInjectedCandidate oc[16];
        poisonArray(oc, 16);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        l16_rdo::CmpStore ocs = cmpStore;
        l16_rdo::InjNsWalls owalls = nsWalls;
        ocnt = Oracle::run(oc, ocnt, 16, &meResults, 0, 0, false, true, false, stack, refMvCount, chooseBest,
                           wmSampleInfoNum, false, sbMeMvRows, ocs, compCtrls, l16_rdo::BLOCK_8X8, nsCtrls, owalls,
                           pruning, filtering, oinj);
        CHECK(ocnt == 3);
        for (std::uint32_t i = 0; i < 3; i++) {
            CHECK(cands[i].mode == oc[i].mode);
            CHECK(cands[i].mv[0] == oc[i].mv[0]);
            CHECK(cands[i].numProjRef == oc[i].numProjRef);
        }
    }

    // Fixture B: do_me - the NEW_NEWMV candidate + its 3 compound modes; the
    // cmp_store reset observed on a poisoned store.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjCompCtrls cc = compCtrls;
        cc.totCompTypes = 4;
        l16_rdo::CmpStore cs = cmpStore;
        injectNewCandidates(cands, &cnt, 16, &meResults, 0, 0, false, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, true, cs, cc, l16_rdo::BLOCK_8X8, nsCtrls, nsWalls,
                            pruning, filtering, injected);
        CHECK(cnt == 6);  // 3 base + 3 compound modes after NEW_NEWMV
        CHECK(cands[3].compoundType == 1);
        CHECK(cands[4].compoundType == 3);
        CHECK(cands[5].compoundType == 2);
        CHECK(cs.pred0Cnt == 0);
        CHECK(cs.pred1Cnt == 0);
    }

    // Fixture C: reduce_unipred with 4 ME candidates (total > 3): the uni
    // candidates drop, the BI survives.
    {
        l16_rdo::MeCandidate meCands4[4];
        meCands4[0] = meCands[0];
        meCands4[1] = meCands[1];
        meCands4[2] = meCands[0];
        meCands4[3] = meCands[2];
        std::uint8_t totalMeIdx4[2] = {4, 0};
        l16_rdo::MeSbResults meResults4;
        meResults4.totalMeCandidateIndex = totalMeIdx4;
        meResults4.meCandidateArray = meCands4;
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewCandidates(cands, &cnt, 16, &meResults4, 0, 0, true, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                            nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 1);  // only the NEW_NEWMV from the BI candidate
        CHECK(cands[0].mode == l16_rdo::NEW_NEWMV_PM);
        // With 3 total the gate does not bite.
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        injectNewCandidates(c2, &cnt2, 16, &meResults, 0, 0, true, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                            nsCtrls, nsWalls, pruning, filtering, injected2);
        CHECK(cnt2 == 3);
    }

    // Fixture D: the intra-bordered x neighbouring conjunction blocks the
    // bipred branch (the uni branch is unaffected).
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewCandidates(cands, &cnt, 16, &meResults, 0, 0, false, true, true, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                            nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 2);  // the two NEWMV candidates only
    }

    // Fixture E: the PA_ME_GROUP gate - filtering[0][0][0] = 0 kills the
    // list-0 NEWMV and (both lists) the NEW_NEWMV.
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
        f[0][0][0].doRef = 0;
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewCandidates(cands, &cnt, 16, &meResults, 0, 0, false, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                            nsCtrls, nsWalls, p, f, injected);
        CHECK(cnt == 1);  // only the list-1 NEWMV (BWD)
        CHECK(cands[0].refFrame[0] == 5);
    }

    // Fixture F: the cap.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectNewCandidates(cands, &cnt, 2, &meResults, 0, 0, false, true, false, sbMeMvRows, stack, refMvCount,
                            chooseBest, wmSampleInfoNum, false, cmpStore, compCtrls, l16_rdo::BLOCK_8X8,
                            nsCtrls, nsWalls, pruning, filtering, injected);
        CHECK(cnt == 1);  // INC stops at 1 (1+1 < 2 once)
        CHECK(injected.injectedMvCount == 3);
    }
}

// ---------------------------------------------------------------------------
// A4E-8: gmGetMotionVectorEncMd + inject_global_candidates (mode_decision.c
// :2641-2759).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo gmGetMotionVectorEncMd carries the l5 twin") {
    // IDENTITY -> the zero Mv (:985-988).
    l16_rdo::WmParamsMd gm;
    std::memset(&gm, 0, sizeof(gm));
    gm.wmtype = l16_rdo::IDENTITY_TT;
    l16_rdo::Mv res = l16_rdo::gmGetMotionVectorEncMd(gm, 0, l16_rdo::BLOCK_16X16, 0, 0, 0);
    CHECK(res.as_int == 0);
    // TRANSLATION: res.y = wmmat[0] >> 13, res.x = wmmat[1] >> 13 - the spec
    // bug's reversed assignments (:990-997).
    gm.wmtype = l16_rdo::TRANSLATION_TT;
    gm.wmmat[0] = 81920;  // >> 13 = 10
    gm.wmmat[1] = -40960; // >> 13 = -5
    res = l16_rdo::gmGetMotionVectorEncMd(gm, 1, l16_rdo::BLOCK_16X16, 0, 0, 0);
    CHECK(res.y == 10);
    CHECK(res.x == -5);
    // ROTZOOM: the mat[2..5] walk through block_center + convert_to_trans_
    // prec. mi 0, 16x16: center x = 0*4 + 8 - 1 = 7 (MI_SIZE 4).
    gm.wmtype = l16_rdo::ROTZOOM_TT;
    gm.wmmat[2] = 1 << 16;  // the model's identity diagonal
    gm.wmmat[5] = 1 << 16;
    gm.wmmat[3] = 1 << 13;  // the x shear
    gm.wmmat[4] = 0;
    gm.wmmat[0] = 0;
    gm.wmmat[1] = 0;
    // xc = (2^16 - 2^16)*7 + 2^13*7 + 0 = 57344; hp: ROUND(57344, 13) = 7;
    // yc = 0*7 + (2^16 - 2^16)*7 + 0 = 0.
    res = l16_rdo::gmGetMotionVectorEncMd(gm, 1, l16_rdo::BLOCK_16X16, 0, 0, 0);
    CHECK(res.x == 7);
    CHECK(res.y == 0);
    // isInteger rounds both halves to the 8-pel grid.
    gm.wmmat[3] = 0;
    res = l16_rdo::gmGetMotionVectorEncMd(gm, 1, l16_rdo::BLOCK_16X16, 0, 0, 0);
    CHECK(res.x == 0);
    CHECK(res.y == 0);
    gm.wmmat[0] = 65536;  // the translation term: xc = 2^16
    res = l16_rdo::gmGetMotionVectorEncMd(gm, 1, l16_rdo::BLOCK_16X16, 0, 0, 1);
    CHECK(res.x == 8);  // 2^16 -> ROUND(,13) = 8 -> integer grid
}

TEST_CASE("l16_rdo injectGlobalCandidates injects GLOBALMV / GLOBAL_GLOBALMV") {
    // The oracle: the test-side transcription of mode_decision.c:2641-2759.
    struct Oracle {
        static std::uint32_t run(InterInjectedCandidate* cands, std::uint32_t total, std::uint32_t maxCanCount,
                                 const l16_rdo::MvReferenceFrame* refFrameTypeArr, std::uint32_t totRefFrameTypes,
                                 bool allowBipred, const l16_rdo::WmParamsMd* globalMotion, bool gmSkipIdentity,
                                 std::uint8_t allowHighPrecisionMv, l16_rdo::BlockSize bsize, std::uint32_t miRow,
                                 std::uint32_t miCol, bool doGlobal, l16_rdo::CmpStore& cmpStore,
                                 const l16_rdo::InjCompCtrls& compCtrls, const std::uint8_t* wmSampleInfoNum,
                                 const l16_rdo::InjNsCtrls& nsCtrls, l16_rdo::InjNsWalls& nsWalls,
                                 const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
                                 l16_rdo::InjectedMvCarrier& injected) {
            std::uint32_t candTotalCnt = total;
            for (std::uint32_t refIt = 0; refIt < totRefFrameTypes; ++refIt) {
                const l16_rdo::MvReferenceFrame refPair = refFrameTypeArr[refIt];
                l16_rdo::MvReferenceFrame rf[2];
                l16_rdo::av1SetRefFrame(rf, (std::int8_t)refPair);
                if (rf[1] == NONE_FRAME_MV) {
                    const l16_rdo::MvReferenceFrame frameType = rf[0];
                    const std::uint8_t listIdx = l16_rdo::getListIdx(rf[0]);
                    const std::uint8_t refIdx = l16_rdo::getRefFrameIdx(rf[0]);
                    if (!l16_rdo::isValidUnipredRef(pruning, filtering, 6 /* GLOBAL_GROUP */, listIdx, refIdx)) {
                        continue;
                    }
                    const l16_rdo::WmParamsMd gmParams = globalMotion[frameType];
                    if (gmSkipIdentity && gmParams.wmtype == l16_rdo::IDENTITY_TT) {
                        continue;
                    }
                    const l16_rdo::Mv toInjMv = l16_rdo::gmGetMotionVectorEncMd(
                        gmParams, allowHighPrecisionMv, bsize, (std::int32_t)miCol, (std::int32_t)miRow, 0);
                    l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                    cand->mode = l16_rdo::GLOBALMV_PM;
                    cand->motionMode = 0;
                    cand->isInterintraUsed = 0;
                    cand->wmParamsL0 = gmParams;
                    cand->wmParamsL1 = gmParams;
                    cand->useIntrabc = 0;
                    cand->skipModeAllowed = false;
                    cand->mv[0] = (std::int32_t)toInjMv.as_int;
                    cand->drlIndex = 0;
                    cand->refFrame[0] = rf[0];
                    cand->refFrame[1] = rf[1];
                    cand->numProjRef = wmSampleInfoNum[frameType];
                    if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                    l16_rdo::injNonSimpleModes(cands, &candTotalCnt, maxCanCount, true, false, false, nsCtrls,
                                               pruning, filtering, nsWalls);
                    injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = frameType;
                    ++injected.injectedMvCount;
                } else if (allowBipred) {
                    const std::uint8_t refIdx0 = l16_rdo::getRefFrameIdx(rf[0]);
                    const std::uint8_t refIdx1 = l16_rdo::getRefFrameIdx(rf[1]);
                    const std::uint8_t listIdx0 = l16_rdo::getListIdx(rf[0]);
                    const std::uint8_t listIdx1 = l16_rdo::getListIdx(rf[1]);
                    if (!l16_rdo::isValidBipredRef(pruning, filtering, 6 /* GLOBAL_GROUP */, listIdx0, refIdx0,
                                                   listIdx1, refIdx1)) {
                        return candTotalCnt;  // NOTE: return, not continue
                    }
                    const l16_rdo::WmParamsMd gmParams0 =
                        globalMotion[l16_rdo::getRefFrameType(listIdx0, refIdx0)];
                    const l16_rdo::WmParamsMd gmParams1 =
                        globalMotion[l16_rdo::getRefFrameType(listIdx1, refIdx1)];
                    if (gmSkipIdentity && (gmParams0.wmtype == l16_rdo::IDENTITY_TT ||
                                           gmParams1.wmtype == l16_rdo::IDENTITY_TT)) {
                        continue;
                    }
                    const l16_rdo::Mv toInjMv0 = l16_rdo::gmGetMotionVectorEncMd(
                        gmParams0, allowHighPrecisionMv, bsize, (std::int32_t)miCol, (std::int32_t)miRow, 0);
                    const l16_rdo::Mv toInjMv1 = l16_rdo::gmGetMotionVectorEncMd(
                        gmParams1, allowHighPrecisionMv, bsize, (std::int32_t)miCol, (std::int32_t)miRow, 0);
                    l16_rdo::InterInjectedCandidate* cand = &cands[candTotalCnt];
                    cand->useIntrabc = 0;
                    cand->skipModeAllowed = false;
                    cand->mode = l16_rdo::GLOBAL_GLOBALMV_PM;
                    cand->motionMode = 0;
                    cand->wmParamsL0 = gmParams0;
                    cand->wmParamsL1 = gmParams1;
                    cand->isInterintraUsed = 0;
                    cand->drlIndex = 0;
                    cand->refFrame[0] = rf[0];
                    cand->refFrame[1] = rf[1];
                    cand->mv[0] = (std::int32_t)toInjMv0.as_int;
                    cand->mv[1] = (std::int32_t)toInjMv1.as_int;
                    cand->compoundType = 0;
                    cand->compGroupIdx = 0;
                    cand->compoundIdx = 1;
                    if (candTotalCnt + 1 < maxCanCount) candTotalCnt++;
                    if (doGlobal) {
                        cmpStore.pred0Cnt = 0;
                        cmpStore.pred1Cnt = 0;
                        l16_rdo::injCompModes(cands, &candTotalCnt, maxCanCount, compCtrls, bsize, pruning,
                                              filtering);
                    }
                    injected.injectedMvs[injected.injectedMvCount][0] = (std::int32_t)toInjMv0.as_int;
                    injected.injectedMvs[injected.injectedMvCount][1] = (std::int32_t)toInjMv1.as_int;
                    injected.injectedRefTypes[injected.injectedMvCount] = refPair;
                    ++injected.injectedMvCount;
                }
            }
            return candTotalCnt;
        }
    };

    // The global-motion fixture: LAST gets a TRANSLATION model, BWDREF
    // IDENTITY, the LAST+BWDREF compound pair reads both.
    l16_rdo::WmParamsMd gmStore[8];
    std::memset(gmStore, 0, sizeof(gmStore));
    for (int i = 0; i < 8; i++) gmStore[i].wmtype = l16_rdo::IDENTITY_TT;
    gmStore[1].wmtype = l16_rdo::TRANSLATION_TT;  // LAST
    gmStore[1].wmmat[0] = 81920;                  // y = 10
    gmStore[1].wmmat[1] = -40960;                 // x = -5

    const l16_rdo::MvReferenceFrame refTypes[2] = {1, 8};  // LAST, LAST+BWDREF
    std::uint8_t wmSampleInfoNum[29] = {};
    wmSampleInfoNum[1] = 3;

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 5;
    cmpStore.pred1Cnt = 6;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    l16_rdo::InjNsCtrls nsCtrls;
    nsCtrls.bsize = l16_rdo::BLOCK_4X4;
    nsCtrls.shape = l16_rdo::PART_N_MD;
    nsCtrls.iiEnabled = 1;
    nsCtrls.interIntraCfg = 1;
    nsCtrls.allowWarpedMotion = false;
    nsCtrls.overlappableNeighbors = 0;
    nsCtrls.obmcEnabled = 1;
    nsCtrls.obmcMaxBlkSize = 64;
    nsCtrls.obmcTransFaceOff = 0;
    nsCtrls.isMotionModeSwitchable = true;
    nsCtrls.forceIntegerMv = 1;
    nsCtrls.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    l16_rdo::InjNsWalls nsWalls = {};

    // Fixture A: single-ref LAST only (no bipred) - the TRANSLATION gm.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::CmpStore cs = cmpStore;
        injectGlobalCandidates(cands, &cnt, 16, refTypes, 2, false, gmStore, false, 1, l16_rdo::BLOCK_16X16, 0,
                               0, false, cs, compCtrls, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                               injected);
        CHECK(cnt == 1);
        CHECK(cands[0].mode == l16_rdo::GLOBALMV_PM);
        CHECK(cands[0].mv[0] == (((-5) & 0xffff) | ((10 & 0xffff) << 16)));  // x -5, y 10
        CHECK(cands[0].wmParamsL0.wmtype == l16_rdo::TRANSLATION_TT);
        CHECK(cands[0].wmParamsL0.wmmat[0] == 81920);
        CHECK(cands[0].wmParamsL1.wmmat[0] == 81920);  // both lists carry the model
        CHECK(cands[0].numProjRef == 3);
        CHECK(cs.pred0Cnt == 5);  // do_global off: no reset
        // The oracle agreement.
        InterInjectedCandidate oc[16];
        poisonArray(oc, 16);
        std::uint32_t ocnt = 0;
        l16_rdo::InjectedMvCarrier oinj = {};
        l16_rdo::CmpStore ocs = cmpStore;
        l16_rdo::InjNsWalls owalls = nsWalls;
        ocnt = Oracle::run(oc, ocnt, 16, refTypes, 2, false, gmStore, false, 1, l16_rdo::BLOCK_16X16, 0, 0,
                           false, ocs, compCtrls, wmSampleInfoNum, nsCtrls, owalls, pruning, filtering, oinj);
        CHECK(ocnt == 1);
        CHECK(cands[0].mv[0] == oc[0].mv[0]);
        CHECK(cands[0].wmParamsL0.wmmat[0] == oc[0].wmParamsL0.wmmat[0]);
    }

    // Fixture B: the compound branch - GLOBAL_GLOBALMV with both models and
    // do_global's 3 compound modes.
    {
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjCompCtrls cc = compCtrls;
        cc.totCompTypes = 4;
        l16_rdo::CmpStore cs = cmpStore;
        injectGlobalCandidates(cands, &cnt, 32, refTypes, 2, true, gmStore, false, 1, l16_rdo::BLOCK_16X16, 0,
                               0, true, cs, cc, wmSampleInfoNum, nsCtrls, nsWalls, pruning, filtering,
                               injected);
        // LAST: GLOBALMV; compound: GLOBAL_GLOBALMV + 3 compound modes.
        CHECK(cnt == 5);
        CHECK(cands[0].mode == l16_rdo::GLOBALMV_PM);
        CHECK(cands[1].mode == l16_rdo::GLOBAL_GLOBALMV_PM);
        // mv0 from the LAST model (x -5, y 10); mv1 from BWDREF's IDENTITY
        // (0, 0).
        CHECK(cands[1].mv[0] == (((-5) & 0xffff) | ((10 & 0xffff) << 16)));
        CHECK(cands[1].mv[1] == 0);
        CHECK(cands[1].wmParamsL0.wmtype == l16_rdo::TRANSLATION_TT);
        CHECK(cands[1].wmParamsL1.wmtype == l16_rdo::IDENTITY_TT);
        CHECK(cands[1].compoundType == 0);
        CHECK(cands[2].compoundType == 1);
        CHECK(cands[3].compoundType == 3);
        CHECK(cands[4].compoundType == 2);
        CHECK(cs.pred0Cnt == 0);
        CHECK(cs.pred1Cnt == 0);
    }

    // Fixture C: skip_identity - BWDREF's IDENTITY is skipped, the compound
    // branch also skips when either side is IDENTITY.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectGlobalCandidates(cands, &cnt, 16, refTypes, 2, true, gmStore, true, 1, l16_rdo::BLOCK_16X16, 0,
                               0, false, cmpStore, compCtrls, wmSampleInfoNum, nsCtrls, nsWalls, pruning,
                               filtering, injected);
        CHECK(cnt == 1);  // the single-ref LAST has a TRANSLATION model, so it
                          // injects; the compound branch skips (BWDREF's
                          // IDENTITY side).
        CHECK(cands[0].mode == l16_rdo::GLOBALMV_PM);
    }

    // Fixture D: the GLOBAL_GROUP bipred pruning RETURN - the first compound
    // pair (LAST+BWD, type 8: list0 refIdx 0) hits the gate, which RETURNS;
    // a second pair (GOLDEN+BWD, type 11: refIdx 3) would inject if the gate
    // were a continue.
    {
        const l16_rdo::MvReferenceFrame refTypes2[2] = {8, 11};  // LAST+BWD, GOLDEN+BWD
        l16_rdo::RefPruningCtrls p = pruning;
        l16_rdo::RefFilteringRes f;
        makePassEverything(p, f);
        p.enabled = 1;
        std::memset(f, 0, sizeof(f));
        for (int g = 0; g < TOT_INTER_GROUP; g++)
            for (int l = 0; l < MAX_NUM_OF_REF_PIC_LIST; l++)
                for (int d = 0; d < REF_LIST_MAX_DEPTH; d++)
                    f[g][l][d].doRef = 1;
        f[6][0][0].doRef = 0;  // GLOBAL_GROUP, list 0, ref 0 (LAST)
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectGlobalCandidates(cands, &cnt, 16, refTypes2, 2, true, gmStore, false, 1, l16_rdo::BLOCK_16X16,
                               0, 0, false, cmpStore, compCtrls, wmSampleInfoNum, nsCtrls, nsWalls, p, f,
                               injected);
        CHECK(cnt == 0);  // the first pair's RETURN ends the injection
    }

    // Fixture E: the cap.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        injectGlobalCandidates(cands, &cnt, 2, refTypes, 2, false, gmStore, false, 1, l16_rdo::BLOCK_16X16, 0,
                               0, false, cmpStore, compCtrls, wmSampleInfoNum, nsCtrls, nsWalls, pruning,
                               filtering, injected);
        CHECK(cnt == 1);  // the LAST GLOBALMV injects; the compound branch is
                          // skipped (allow_bipred false)
        CHECK(injected.injectedMvCount == 1);
    }
}

// ---------------------------------------------------------------------------
// A4E-9: the dispatch drivers (mode_decision.c:2873-2957).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injectInterCandidates dispatches the seven injectors in order") {
    // The reference order (:2929-2956): MVP -> comb -> new -> global ->
    // bipred3x3 -> unipred3x3 -> pme. The fixtures turn the gates on one at
    // a time and pin the injected sequence.
    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;
    stack[1][0].this_mv = l16_rdo::Mv{1, -1};   // LAST
    stack[5][0].this_mv = l16_rdo::Mv{2, 1};    // BWDREF

    l16_rdo::Mv sbMeMvStore[2][8];
    sbMeMvStore[0][0] = l16_rdo::Mv{10, -2};
    sbMeMvStore[1][0] = l16_rdo::Mv{11, 2};
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvStore[0], sbMeMvStore[1]};

    // ME data: one uni list-0 candidate.
    l16_rdo::MeCandidate meCands[1];
    meCands[0] = {};
    meCands[0].direction = 0;
    meCands[0].refIdxL0 = 0;
    std::uint8_t totalMeIdx[2] = {1, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    meResults.meCandidateArray = meCands;

    l16_rdo::ChooseBestMvCtx chooseBest;
    chooseBest.shutFastRate = false;
    chooseBest.approxInterRate = 2;  // the fast arm: pred = stack row 0, drl 0
    static const std::int32_t nmvVecCost[10] = {0};
    static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
    static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    chooseBest.nmvVecCost = nmvVecCost;
    chooseBest.nmvCostStack = nmvCostStack;
    chooseBest.drlModeFacBits = drlModeFacBits;

    std::uint8_t wmSampleInfoNum[29] = {};
    wmSampleInfoNum[1] = 3;
    wmSampleInfoNum[5] = 4;
    wmSampleInfoNum[8] = 5;

    std::uint8_t validPmeMv[2][7] = {};
    l16_rdo::Mv bestPmeMv[2][7] = {};
    validPmeMv[0][0] = 1;
    bestPmeMv[0][0] = l16_rdo::Mv{7, 7};

    std::uint32_t cost0[4] = {100, 200, 300, 400};
    std::uint32_t cost1[4] = {100, 200, 300, 400};
    const std::uint32_t* postCost[2] = {cost0, cost1};

    l16_rdo::WmParamsMd gmStore[8];
    std::memset(gmStore, 0, sizeof(gmStore));
    for (int i = 0; i < 8; i++) gmStore[i].wmtype = l16_rdo::IDENTITY_TT;

    l16_rdo::Bipred3x3Ctrls bipredCtrls;
    bipredCtrls.enabled = 1;
    bipredCtrls.searchDiag = 0;
    bipredCtrls.useBestList = 0;
    bipredCtrls.useL0L1Dev = (std::uint8_t)~0;

    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);

    l16_rdo::CmpStore cmpStore;
    cmpStore.pred0Cnt = 0;
    cmpStore.pred1Cnt = 0;

    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;  // the compound chain gates: off
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;

    l16_rdo::InjNsCtrls nsCtrlsBase;
    nsCtrlsBase.bsize = l16_rdo::BLOCK_16X16;
    nsCtrlsBase.shape = l16_rdo::PART_N_MD;
    nsCtrlsBase.iiEnabled = 0;
    nsCtrlsBase.interIntraCfg = 1;
    nsCtrlsBase.allowWarpedMotion = false;
    nsCtrlsBase.overlappableNeighbors = 0;
    nsCtrlsBase.obmcEnabled = 0;
    nsCtrlsBase.obmcMaxBlkSize = 64;
    nsCtrlsBase.obmcTransFaceOff = 0;
    nsCtrlsBase.isMotionModeSwitchable = true;
    nsCtrlsBase.forceIntegerMv = 1;
    nsCtrlsBase.gmTypeRf0 = l16_rdo::IDENTITY_TT;

    l16_rdo::InjectorWallCalls wallCallsStore = {};
    // A driver bundle with everything wired; each fixture flips gates.
    l16_rdo::InjInterDriver d;
    d.maxCanCount = 64;
    d.refFrameTypeArr = nullptr;
    d.totRefFrameTypes = 0;
    d.refMvStack = stack;
    d.refMvCount = refMvCount;
    d.sbMeMv = sbMeMvRows;
    d.meResults = &meResults;
    d.meBlockOffset = 0;
    d.meCandOffset = 0;
    d.chooseBest = &chooseBest;
    d.wmSampleInfoNum = wmSampleInfoNum;
    d.validPmeMv = validPmeMv;
    d.bestPmeMv = bestPmeMv;
    d.postSubpelMeMvCost = postCost;
    d.referenceMode = 1;  // COMPOUND_REFERENCE: bipred allowed at 16x16
    d.isIntraBordered = false;
    d.useNeighbouringEnabled = false;
    d.nearCountCtrlEnabled = false;
    d.nearCount = 0;
    d.nearNearCount = 0;
    d.skipModeFlag = 0;
    d.skipRefIdx0 = 0;
    d.skipRefIdx1 = 0;
    d.losslessSegment = false;
    d.lpd1MvpBestMeList = 0;
    d.reduceUnipredCandidates = 0;
    d.newNearestNearCombInjection = 0;
    d.doNearestNearest = false;
    d.doNearNear = false;
    d.doNearestNearNew = false;
    d.doMe = false;
    d.doGlobal = false;
    d.do3x3Bi = false;
    d.doPme = false;
    d.unipred3x3Injection = 0;
    d.bipred3x3 = &bipredCtrls;
    d.globalMotion = gmStore;
    d.gmSkipIdentity = false;
    d.allowHighPrecisionMv = 1;
    d.miRow = 0;
    d.miCol = 0;
    d.cmpStore = &cmpStore;
    d.compCtrls = &compCtrls;
    d.bsize = l16_rdo::BLOCK_16X16;
    d.nsCtrls = &nsCtrlsBase;
    d.nsWalls = nullptr;  // per-fixture
    d.pruning = &pruning;
    d.filtering = (const l16_rdo::RefResults(*)[2][4])filtering;
    d.injected = nullptr;  // per-fixture
    d.wallCalls = &wallCallsStore;

    // Fixture A: only the MVP gate on (single-ref LAST): 1 NEARESTMV.
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        d.refFrameTypeArr = refTypes;
        d.totRefFrameTypes = 1;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        bool countCalled = false, initCalled = false, precompCalled = false;
        (void)countCalled;
        injectInterCandidates(cands, &cnt, d, true /* mvp */, false, false, false, false, false,
                              precompCalled, initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1,
                              l16_rdo::IDENTITY_TT, ns);
        CHECK(cnt == 1);
        CHECK(cands[0].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[0].mv[0] == ((1 & 0xffff) | (((-1) & 0xffff) << 16)));
        CHECK(cands[1].mode == kPoison);  // no further families ran
        CHECK(initCalled == true);
        CHECK(precompCalled == false);  // obmc disabled
    }

    // Fixture B: mvp + comb + new + global + bipred3x3 + unipred3x3 + pme
    // all on - the dispatch order pins: MVP(LAST), ME NEW (LAST),
    // GLOBALMV(LAST), [bipred3x3 needs a BI ME candidate: none], unipred
    // (LAST), pme (LAST). allow_bipred gates the comb family off (single
    // ref types only here).
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        d.refFrameTypeArr = refTypes;
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        bool countCalled = false, initCalled = false, precompCalled = false;
        (void)countCalled;
        d.unipred3x3Injection = 1;
        injectInterCandidates(cands, &cnt, d, true, true /* comb */, true /* new */, true /* global */,
                              true /* pme */, true, precompCalled, initCalled,
                              l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1, l16_rdo::IDENTITY_TT, ns);
        // MVP NEAREST(LAST) + NEW(LAST) + GLOBALMV(LAST) + the unipred3x3
        // grid (8 NEWMVs from the ME candidate at hp=1) + pme NEWMV(LAST)
        // = 12.
        CHECK(cnt == 12);
        CHECK(cands[0].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[1].mode == l16_rdo::NEWMV_PM);
        CHECK(cands[1].mv[0] == ((10 & 0xffff) | (((-2) & 0xffff) << 16)));
        CHECK(cands[2].mode == l16_rdo::GLOBALMV_PM);
        CHECK(cands[2].mv[0] == 0);  // the IDENTITY model
        CHECK(cands[3].mode == l16_rdo::NEWMV_PM);  // the unipred grid starts
        CHECK(cands[10].mode == l16_rdo::NEWMV_PM);
        CHECK(cands[11].mode == l16_rdo::NEWMV_PM);
        CHECK(cands[11].mv[0] == ((7 & 0xffff) | ((7 & 0xffff) << 16)));  // the pme mv
        CHECK(cands[12].mode == kPoison);
    }

    // Fixture C: the OBMC precompute wall fires under the A4M-4 gate
    // (obmc enabled + refine 0 + OBMC_CAUSAL at situation 1).
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        d.refFrameTypeArr = refTypes;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        ns.overlappableNeighbors = 2;
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        d.unipred3x3Injection = 0;
        bool countCalled = false, initCalled = false, precompCalled = false;
        (void)countCalled;
        injectInterCandidates(cands, &cnt, d, false, false, false, false, false, false, precompCalled,
                              initCalled, l16_rdo::ObmcCtrlsCarrier{1, 64, 0}, true, 1,
                              l16_rdo::IDENTITY_TT, ns);
        CHECK(precompCalled == true);
        CHECK(cnt == 0);  // all injector gates off
        // The gate rejects with refine_level != 0.
        InterInjectedCandidate c2[8];
        poisonArray(c2, 8);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        d.injected = &injected2;
        bool precomp2 = false, init2 = false;
        // refine_level threads through the A4M-4 twin's obmcCtrls... the
        // master's gate is obmcEnabled && refineLevel == 0 - refineLevel
        // travels as the obmc carrier's field in the port surface; here the
        // disabled ctrl covers the arm.
        injectInterCandidates(c2, &cnt2, d, false, false, false, false, false, false, precomp2, init2,
                              l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1, l16_rdo::IDENTITY_TT, ns);
        CHECK(precomp2 == false);
    }

    // Fixture D: the allow_bipred fold - reference_mode SINGLE (0) kills the
    // comb family even with the gate on; bsize 4x4 kills it too.
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {8};  // the compound
        d.refFrameTypeArr = refTypes;
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        d.unipred3x3Injection = 0;
        d.referenceMode = 0;  // SINGLE_REFERENCE
        bool precomp = false, init = false;
        injectInterCandidates(cands, &cnt, d, true, true /* comb gate on */, false, false, false, false,
                              precomp, init, l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1,
                              l16_rdo::IDENTITY_TT, ns);
        // With SINGLE_REFERENCE the MVP injector's compound branch is also
        // allow_bipred-gated: nothing injects.
        CHECK(cnt == 0);
        CHECK(cands[0].mode == kPoison);
        // The 4x4 fold: bipred dies at BLOCK_4X4.
        d.referenceMode = 1;
        d.bsize = l16_rdo::BLOCK_4X4;
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        l16_rdo::InjNsCtrls ns2 = nsCtrlsBase;
        ns2.bsize = l16_rdo::BLOCK_4X4;
        l16_rdo::InjNsWalls walls2 = {};
        d.nsWalls = &walls2;
        d.injected = &injected2;
        bool precomp2 = false, init2 = false;
        injectInterCandidates(c2, &cnt2, d, true, true, false, false, false, false, precomp2, init2,
                              l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1, l16_rdo::IDENTITY_TT, ns2);
        CHECK(cnt2 == 0);  // the 4x4 fold kills the compound MVP too
    }

    // Fixture E: the intra-bordered conjunction kills the MVP and new gates.
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        d.refFrameTypeArr = refTypes;
        d.bsize = l16_rdo::BLOCK_16X16;
        d.referenceMode = 1;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        d.unipred3x3Injection = 0;
        d.isIntraBordered = true;
        d.useNeighbouringEnabled = true;
        bool precomp = false, init = false;
        injectInterCandidates(cands, &cnt, d, true /* mvp */, false, true /* new */, false, false, false,
                              precomp, init, l16_rdo::ObmcCtrlsCarrier{0, 64, 0}, true, 1,
                              l16_rdo::IDENTITY_TT, ns);
        // The conjunction kills the MVP gate and the new injector's bipred
        // branch - the new injector's UNI branch still runs.
        CHECK(cnt == 1);
        CHECK(cands[0].mode == l16_rdo::NEWMV_PM);
        d.isIntraBordered = false;
        d.useNeighbouringEnabled = false;
    }

    // Fixture F: the light-pd1 driver - the overlappable zero-write in the
    // else branch and the two landed injector calls.
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        d.refFrameTypeArr = refTypes;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns = nsCtrlsBase;
        ns.overlappableNeighbors = 7;  // poisoned: the else must zero it
        l16_rdo::InjNsWalls walls = {};
        d.nsWalls = &walls;
        d.injected = &injected;
        bool countCalled = false, initCalled = false;
        (void)countCalled;
        injectInterCandidatesLightPd1(cands, &cnt, d, true /* mvp */, true /* new */, false
                                      /* not switchable */, countCalled, initCalled, ns);
        CHECK(countCalled == false);
        CHECK(ns.overlappableNeighbors == 0);  // the :2888 write
        CHECK(initCalled == true);
        CHECK(cnt == 2);  // the light MVP NEAREST + the light NEW
        CHECK(cands[0].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[1].mode == l16_rdo::NEWMV_PM);
        // The switchable branch records the wall and does NOT zero.
        InterInjectedCandidate c2[8];
        poisonArray(c2, 8);
        std::uint32_t cnt2 = 0;
        l16_rdo::InjectedMvCarrier injected2 = {};
        l16_rdo::InjNsCtrls ns2 = nsCtrlsBase;
        ns2.overlappableNeighbors = 7;
        l16_rdo::InjNsWalls walls2 = {};
        d.nsWalls = &walls2;
        d.injected = &injected2;
        bool countCalled2 = false, initCalled2 = false;
        injectInterCandidatesLightPd1(c2, &cnt2, d, true, true, true /* switchable */, countCalled2,
                                      initCalled2, ns2);
        CHECK(countCalled2 == true);
        CHECK(ns2.overlappableNeighbors == 7);  // the wall's write is parked
    }
}

// ---------------------------------------------------------------------------
// A4E-10: inject_palette_candidates + eliminate_candidate +
// reject_candidate_sframe (mode_decision.c:3404-3487, :3544-3562).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo injectPaletteCandidates / eliminate / rejectSframe") {
    // fixture helper: a palette-size array + a candidate array.
    std::uint8_t palSizes[4] = {3, 5, 2, 7};
    double palBase[4] = {0};
    const void* palBasePtr = palBase;

    // inject_palette_candidates: the inter-frame residual floor (the LIVE
    // FTR_RTC_INTER_PALETTE guard) + the per-candidate writes.
    {
        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        // I_SLICE: no floor gate; 3 palette candidates.
        injectPaletteCandidates(cands, &cnt, 16, false /* intra slice */, ~0u, ~0u, l16_rdo::BLOCK_16X16,
                                palSizes, 3, palBasePtr, sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt == 3);
        CHECK(cands[0].mode == l16_rdo::DC_PRED_PM);
        CHECK(cands[0].paletteSize[0] == 3);
        CHECK(cands[0].paletteSize[1] == 0);  // chroma unsupported
        CHECK(cands[0].paletteInfo == palBasePtr);   // &array[0]
        CHECK(cands[1].paletteInfo == (const void*)((double*)palBasePtr + 1));
        CHECK(cands[2].paletteSize[0] == 2);
        CHECK(cands[0].skipModeAllowed == false);
        CHECK(cands[0].useIntrabc == 0);
        CHECK(cands[0].uvMode == l16_rdo::intraLumaToChroma[0]);  // DC -> UV_DC
        CHECK(cands[0].angleDelta[0] == 0);
        CHECK(cands[0].cflAlphaSigns == 0);
        CHECK(cands[0].transformType == 0);
        // transform_type_uv from the landed getIntraUvTxType twin.
        CHECK(cands[0].transformTypeUv == l16_rdo::getIntraUvTxType(cands[0].uvMode, 1, 0));
        CHECK(cands[0].refFrame[0] == l16_rdo::INTRA_FRAME_MV);
        CHECK(cands[0].refFrame[1] == NONE_FRAME_MV);
        CHECK(cands[3].mode == kPoison);
        // The inter-frame floor: md_me_dist 16x16=256 pixels, per-pix <= 4
        // kills the search (me dist 1000 / 256 = 3 <= 4).
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        std::uint32_t cnt2 = 0;
        injectPaletteCandidates(c2, &cnt2, 16, true, 1000, ~0u, l16_rdo::BLOCK_16X16, palSizes, 3, palBasePtr,
                                sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt2 == 0);
        // per-pix 5 > 4: the search runs (me dist 1280 / 256 = 5).
        InterInjectedCandidate c3[16];
        poisonArray(c3, 16);
        std::uint32_t cnt3 = 0;
        injectPaletteCandidates(c3, &cnt3, 16, true, 1280, ~0u, l16_rdo::BLOCK_16X16, palSizes, 3, palBasePtr,
                                sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt3 == 3);
        // The pme dist wins when smaller.
        InterInjectedCandidate c4[16];
        poisonArray(c4, 16);
        std::uint32_t cnt4 = 0;
        injectPaletteCandidates(c4, &cnt4, 16, true, 1280, 256, l16_rdo::BLOCK_16X16, palSizes, 3, palBasePtr,
                                sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt4 == 0);  // pme 256/256 = 1 <= 4
        // The boundary: per-pix exactly 4 (me dist 1024 / 256) still floors
        // (the <= gate).
        InterInjectedCandidate c6[16];
        poisonArray(c6, 16);
        std::uint32_t cnt6 = 0;
        injectPaletteCandidates(c6, &cnt6, 16, true, 1024, ~0u, l16_rdo::BLOCK_16X16, palSizes, 3, palBasePtr,
                                sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt6 == 0);
        // The absent dists pass through.
        InterInjectedCandidate c5[16];
        poisonArray(c5, 16);
        std::uint32_t cnt5 = 0;
        injectPaletteCandidates(c5, &cnt5, 16, true, ~0u, ~0u, l16_rdo::BLOCK_16X16, palSizes, 3, palBasePtr,
                                sizeof(double), false, nullptr, nullptr, false, 0);
        CHECK(cnt5 == 3);
    }

    // eliminate_candidate_based_on_pme_me_results.
    {
        bool dc = false;
        // Both absent: no flag.
        eliminateCandidateBasedOnPmeMeResults(~0u, ~0u, 10, l16_rdo::BLOCK_16X16, dc);
        CHECK(dc == false);
        // me dist 500, th 10 * 256 = 2560: 500 < 2560 -> flag.
        eliminateCandidateBasedOnPmeMeResults(500, ~0u, 10, l16_rdo::BLOCK_16X16, dc);
        CHECK(dc == true);
        // me dist above th: no flag.
        dc = false;
        eliminateCandidateBasedOnPmeMeResults(5000, ~0u, 10, l16_rdo::BLOCK_16X16, dc);
        CHECK(dc == false);
        // pme wins (MIN).
        dc = false;
        eliminateCandidateBasedOnPmeMeResults(5000, 100, 10, l16_rdo::BLOCK_16X16, dc);
        CHECK(dc == true);
        // The block-size scaling: 4x4 -> th 10 * 16 = 160: 200 stays above.
        dc = false;
        eliminateCandidateBasedOnPmeMeResults(200, ~0u, 10, l16_rdo::BLOCK_4X4, dc);
        CHECK(dc == false);
    }

    // reject_candidate_sframe.
    {
        // The ref-type fixture: LAST (1) valid, the stale type 9 invalid.
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
        std::memset(stack, 0, sizeof(stack));
        std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
        for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;
        l16_rdo::ChooseBestMvCtx chooseBest;
        chooseBest.shutFastRate = true;  // the landed twin's no-op arm
        static const std::int32_t nmvVecCost[10] = {0};
        static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
        static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
        chooseBest.nmvVecCost = nmvVecCost;
        chooseBest.nmvCostStack = nmvCostStack;
        chooseBest.drlModeFacBits = drlModeFacBits;
        std::uint8_t wmSampleInfoNum[29] = {};

        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        // 4 candidates: LAST, stale 9, LAST, LAST. The stale one shifts the
        // tail left.
        cands[0].refFrame[0] = 1;
        cands[0].refFrame[1] = NONE_FRAME_MV;
        cands[1].refFrame[0] = 9;  // not in the ref-type array
        cands[1].refFrame[1] = NONE_FRAME_MV;
        cands[2].refFrame[0] = 1;
        cands[2].refFrame[1] = NONE_FRAME_MV;
        cands[3].refFrame[0] = 1;
        cands[3].refFrame[1] = NONE_FRAME_MV;
        std::uint32_t cnt = 4;
        cnt = rejectCandidateSframe(cands, cnt, refTypes, 1, 8, stack, refMvCount, chooseBest,
                                    wmSampleInfoNum);
        CHECK(cnt == 3);
        CHECK(cands[0].refFrame[0] == 1);
        CHECK(cands[1].refFrame[0] == 1);  // the old cands[2]
        CHECK(cands[2].refFrame[0] == 1);  // the old cands[3]
        // The compound candidate whose pair IS in the array survives.
        const l16_rdo::MvReferenceFrame refTypes2[2] = {1, 8};
        InterInjectedCandidate c2[8];
        poisonArray(c2, 8);
        c2[0].refFrame[0] = 1;
        c2[0].refFrame[1] = NONE_FRAME_MV;
        c2[1].refFrame[0] = 1;
        c2[1].refFrame[1] = 5;  // LAST+BWDREF = compound 8: valid
        c2[2].refFrame[0] = 9;
        c2[2].refFrame[1] = NONE_FRAME_MV;
        std::uint32_t cnt2 = 3;
        cnt2 = rejectCandidateSframe(c2, cnt2, refTypes2, 2, 8, stack, refMvCount, chooseBest,
                                     wmSampleInfoNum);
        CHECK(cnt2 == 2);
        CHECK(c2[0].refFrame[0] == 1);
        CHECK(c2[1].refFrame[1] == 5);
        // The zero-count backup: the landed injectSframeBackupCandidate twin
        // injects the zero-MV BWDREF candidate (drl via the choose-best
        // no-op arm).
        InterInjectedCandidate c3[8];
        poisonArray(c3, 8);
        c3[0].refFrame[0] = 9;
        c3[0].refFrame[1] = NONE_FRAME_MV;
        std::uint32_t cnt3 = 1;
        cnt3 = rejectCandidateSframe(c3, cnt3, refTypes, 1, 8, stack, refMvCount, chooseBest,
                                     wmSampleInfoNum);
        CHECK(cnt3 == 1);
        CHECK(c3[0].refFrame[0] == 5);  // BWDREF (list 1 ref 0)
        CHECK(c3[0].mode == l16_rdo::NEWMV_PM);
        CHECK(c3[0].mv[0] == 0);
    }
}
// ---------------------------------------------------------------------------
// A4E-11: the stage-0 drivers (mode_decision.c:3564-3632).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo generateMdStage0CandPd0 / LightPd1 drive the injection chain") {
    l16_rdo::ChooseBestMvCtx chooseBest;
    chooseBest.shutFastRate = false;
    chooseBest.approxInterRate = 2;
    static const std::int32_t nmvVecCost[10] = {0};
    static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
    static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    chooseBest.nmvVecCost = nmvVecCost;
    chooseBest.nmvCostStack = nmvCostStack;
    chooseBest.drlModeFacBits = drlModeFacBits;
    std::uint8_t wmSampleInfoNum[29] = {};

    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;

    // Fixture A: pd0, I_SLICE with intra on: the intra wall's 1 candidate.
    {
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        const std::int32_t rc = generateMdStage0CandPd0(cands, &cnt, 8, false /* I_SLICE */, true, 64, nullptr,
                                                        0, 0, 1, 1, l16_rdo::PD0_LVL_0_MD, l16_rdo::BLOCK_8X8, 0, true, false,
                                                        nullptr, 0, stack, refMvCount, chooseBest,
                                                        wmSampleInfoNum);
        CHECK(rc == 0);  // EB_ErrorNone
        CHECK(cnt == 1); // the intra wall's production
        CHECK(cands[0].mode == kPoison);  // the wall's writes stay parked
    }

    // Fixture B: pd0, inter slice: the intra wall (1) + the pd0 inter
    // injector (the raw ME rows: 1 uni candidate).
    {
        l16_rdo::MeCandidate meCands[1];
        meCands[0] = {};
        meCands[0].direction = 0;
        meCands[0].refIdxL0 = 0;
        std::uint8_t totalMeIdx[2] = {1, 0};
        l16_rdo::Mv meMv[8];
        meMv[0] = l16_rdo::Mv{5, -5};
        l16_rdo::MeSbResultsPd0 meResults;
        meResults.totalMeCandidateIndex = totalMeIdx;
        meResults.meCandidateArray = meCands;
        meResults.meMvArray = meMv;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        generateMdStage0CandPd0(cands, &cnt, 8, true, true, 64, &meResults, 0, 0, 1, 1,
                                l16_rdo::PD0_LVL_0_MD, l16_rdo::BLOCK_8X8, 1, true, false, nullptr, 0, stack, refMvCount,
                                chooseBest, wmSampleInfoNum);
        CHECK(cnt == 2);  // intra wall + the ME uni row
        CHECK(cands[0].mode == kPoison);   // the intra wall parked
        CHECK(cands[1].mode == l16_rdo::NEWMV_PM);
        // The landed pd0 twin's <<3 sub-pel lift (the A4M-13 note).
        CHECK(cands[1].mv[0] == (((5 << 3) & 0xffff) | ((((-5) << 3) & 0xffff) << 16)));
        CHECK(cands[1].refFrame[0] == 1);  // LAST
    }

    // Fixture C: pd0 with zero ME rows -> the zz backup wall fires (its
    // production threaded true).
    {
        std::uint8_t totalMeIdx0[2] = {0, 0};
        l16_rdo::MeSbResultsPd0 meResults0;
        meResults0.totalMeCandidateIndex = totalMeIdx0;
        l16_rdo::MeCandidate meCands0[1] = {};
        meResults0.meCandidateArray = meCands0;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        generateMdStage0CandPd0(cands, &cnt, 8, true, false /* intra off */, 64, &meResults0, 0, 0, 1, 1,
                                l16_rdo::PD0_LVL_0_MD, l16_rdo::BLOCK_8X8, 1, true, false, nullptr, 0, stack, refMvCount,
                                chooseBest, wmSampleInfoNum);
        CHECK(cnt == 1);  // the zz backup wall's production
        CHECK(cands[0].mode == kPoison);  // parked (the wall writes InjectedCandidate)
    }

    // Fixture D: pd0 with the sframe reject - a stale-type candidate from
    // the ME row is rejected, the count follows.
    {
        const l16_rdo::MvReferenceFrame refTypes[1] = {5};  // BWDREF only
        l16_rdo::MeCandidate meCands[1];
        meCands[0] = {};
        meCands[0].direction = 0;
        meCands[0].refIdxL0 = 0;  // -> LAST (1), not in the array
        std::uint8_t totalMeIdx[2] = {1, 0};
        l16_rdo::Mv meMv[8];
        meMv[0] = l16_rdo::Mv{5, -5};
        l16_rdo::MeSbResultsPd0 meResults;
        meResults.totalMeCandidateIndex = totalMeIdx;
        meResults.meCandidateArray = meCands;
        meResults.meMvArray = meMv;
        InterInjectedCandidate cands[8];
        poisonArray(cands, 8);
        std::uint32_t cnt = 0;
        generateMdStage0CandPd0(cands, &cnt, 8, true, false, 64, &meResults, 0, 0, 1, 1,
                                l16_rdo::PD0_LVL_0_MD, l16_rdo::BLOCK_8X8, 1, true, true /* sframe pruned */, refTypes, 1, stack,
                                refMvCount, chooseBest, wmSampleInfoNum);
        // intra off; the ME candidate (LAST) rejects; the count 0... the
        // reject's backup fires (the landed A4M-12 twin, a REAL call):
        // BWDREF zero-MV.
        CHECK(cnt == 1);
        CHECK(cands[0].refFrame[0] == 5);
        CHECK(cands[0].mv[0] == 0);
    }

    // Fixture E: light_pd1 - the dc-elimination fold and the gates.
    {
        l16_rdo::DcOnlyCarrier dc;
        dc.pruneUsingEdgeInfo = false;
        dc.superBlockSize = 64;
        dc.shape = l16_rdo::PART_N_MD;
        dc.sqSize = 64;
        dc.blkOrgX = 0;
        dc.blkOrgY = 0;
        dc.sbOriginX = 0;
        dc.sbOriginY = 0;
        dc.sbIndex = 0;
        static std::uint16_t sbVar[25] = {0};
        dc.sbVar = sbVar;
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjNsCtrls ns;
        ns.bsize = l16_rdo::BLOCK_16X16;
        ns.shape = l16_rdo::PART_N_MD;
        ns.iiEnabled = 0;
        ns.interIntraCfg = 1;
        ns.allowWarpedMotion = false;
        ns.overlappableNeighbors = 0;
        ns.obmcEnabled = 0;
        ns.obmcMaxBlkSize = 64;
        ns.obmcTransFaceOff = 0;
        ns.isMotionModeSwitchable = true;
        ns.forceIntegerMv = 1;
        ns.gmTypeRf0 = l16_rdo::IDENTITY_TT;
        l16_rdo::InjNsWalls walls = {};
        l16_rdo::InjInterDriver d;
        d.maxCanCount = 16;
        d.refFrameTypeArr = nullptr;
        d.totRefFrameTypes = 0;
        d.refMvStack = stack;
        d.refMvCount = refMvCount;
        d.sbMeMv = nullptr;
        d.meResults = nullptr;
        d.meBlockOffset = 0;
        d.meCandOffset = 0;
        d.chooseBest = &chooseBest;
        d.wmSampleInfoNum = wmSampleInfoNum;
        d.validPmeMv = nullptr;
        d.bestPmeMv = nullptr;
        d.postSubpelMeMvCost = nullptr;
        d.referenceMode = 1;
        d.isIntraBordered = false;
        d.useNeighbouringEnabled = false;
        d.nearCountCtrlEnabled = false;
        d.nearCount = 0;
        d.nearNearCount = 0;
        d.skipModeFlag = 0;
        d.skipRefIdx0 = 0;
        d.skipRefIdx1 = 0;
        d.losslessSegment = false;
        d.lpd1MvpBestMeList = 0;
        d.reduceUnipredCandidates = 0;
        d.newNearestNearCombInjection = 0;
        d.doNearestNearest = false;
        d.doNearNear = false;
        d.doNearestNearNew = false;
        d.doMe = false;
        d.doGlobal = false;
        d.do3x3Bi = false;
        d.doPme = false;
        d.unipred3x3Injection = 0;
        d.bipred3x3 = nullptr;
        d.globalMotion = nullptr;
        d.gmSkipIdentity = false;
        d.allowHighPrecisionMv = 1;
        d.miRow = 0;
        d.miCol = 0;
        d.cmpStore = nullptr;
        d.compCtrls = nullptr;
        d.bsize = l16_rdo::BLOCK_16X16;
        d.nsCtrls = &ns;
        d.nsWalls = &walls;
        d.pruning = nullptr;
        d.filtering = nullptr;
        d.injected = &injected;
        d.wallCalls = nullptr;

        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        bool countCalled = false, initCalled = false;
        bool intraDc = false;
        // I_SLICE: no inter driver; intra on with the dc-elimination fold
        // (candElim on, me dist below th -> dc-only) + the intra wall
        // production 2.
        generateMdStage0CandLightPd1(cands, &cnt, 16, false, true, 64, injected, d, true, false, countCalled,
                                     initCalled, ns, false /* intra_mode_end != DC */, dc, true /* elim on */,
                                     100 /* md_me_dist */, 1 /* th = 1 * 256 = 256 */, 2, true, false, intraDc);
        CHECK(cnt == 2);
        CHECK(intraDc == true);  // me dist 100 < 256
        CHECK(injected.injectedMvCount == 0);  // the :3601 reset + no inter
        // The me dist ABOVE th keeps dc-only off (the wall production is
        // threaded either way - the driver's own logic is the fold).
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        std::uint32_t cnt2 = 0;
        bool count2 = false, init2 = false;
        generateMdStage0CandLightPd1(c2, &cnt2, 16, false, true, 64, injected, d, true, false, count2,
                                     init2, ns, false, dc, true, 5000, 1, 2, true, false, intraDc);
        CHECK(cnt2 == 2);
        CHECK(intraDc == false);  // me dist 5000 > 256
        // intra_mode_end == DC forces dc-only without the elimination.
        InterInjectedCandidate c3[16];
        poisonArray(c3, 16);
        std::uint32_t cnt3 = 0;
        bool count3 = false, init3 = false;
        generateMdStage0CandLightPd1(c3, &cnt3, 16, false, true, 64, injected, d, true, false, count3,
                                     init3, ns, true /* intra_mode_end == DC */, dc, false, 0, 0, 1, true,
                                     false, intraDc);
        CHECK(cnt3 == 1);
        // sq_size >= 128 kills the intra block entirely.
        InterInjectedCandidate c4[16];
        poisonArray(c4, 16);
        std::uint32_t cnt4 = 0;
        bool count4 = false, init4 = false;
        generateMdStage0CandLightPd1(c4, &cnt4, 16, false, true, 128, injected, d, true, false, count4,
                                     init4, ns, false, dc, false, 0, 0, 0, true, false, intraDc);
        CHECK(cnt4 == 0);
        // The absent me dist (~0) skips the fold entirely.
        InterInjectedCandidate c7[16];
        poisonArray(c7, 16);
        std::uint32_t cnt7 = 0;
        bool count7 = false, init7 = false;
        generateMdStage0CandLightPd1(c7, &cnt7, 16, false, true, 64, injected, d, true, false, count7,
                                     init7, ns, false, dc, true, (std::uint32_t)~0, 1, 1, true, false,
                                     intraDc);
        CHECK(cnt7 == 1);
        CHECK(intraDc == false);  // the absent dist never enters the fold
    }

    // Fixture F: light_pd1 inter slice - the light driver runs (the MVP
    // NEAREST), then the intra wall, then the sframe reject. The light
    // driver's new injector reads the ME row (the reference's ctx->
    // inject_new_me = 1 set at :3602), so the bundle carries a zero-count
    // ME row.
    {
        std::uint8_t totalMeIdxF[2] = {0, 0};
        l16_rdo::MeSbResults meResultsF;
        meResultsF.totalMeCandidateIndex = totalMeIdxF;
        l16_rdo::MeCandidate meCandsF[1] = {};
        meResultsF.meCandidateArray = meCandsF;
        const l16_rdo::MvReferenceFrame refTypes[1] = {1};
        l16_rdo::InjNsCtrls ns;
        ns.bsize = l16_rdo::BLOCK_16X16;
        ns.shape = l16_rdo::PART_N_MD;
        ns.iiEnabled = 0;
        ns.interIntraCfg = 1;
        ns.allowWarpedMotion = false;
        ns.overlappableNeighbors = 0;
        ns.obmcEnabled = 0;
        ns.obmcMaxBlkSize = 64;
        ns.obmcTransFaceOff = 0;
        ns.isMotionModeSwitchable = false;
        ns.forceIntegerMv = 1;
        ns.gmTypeRf0 = l16_rdo::IDENTITY_TT;
        l16_rdo::InjNsWalls walls = {};
        l16_rdo::InjectedMvCarrier injected = {};
        l16_rdo::InjInterDriver d;
        d.maxCanCount = 16;
        d.refFrameTypeArr = refTypes;
        d.totRefFrameTypes = 1;
        d.refMvStack = stack;
        d.refMvCount = refMvCount;
        static l16_rdo::Mv sbMeMvF[2][8];
        const l16_rdo::Mv* sbMeMvRowsF[2] = {sbMeMvF[0], sbMeMvF[1]};
        d.sbMeMv = sbMeMvRowsF;
        d.meResults = &meResultsF;
        d.meBlockOffset = 0;
        d.meCandOffset = 0;
        d.chooseBest = &chooseBest;
        d.wmSampleInfoNum = wmSampleInfoNum;
        d.validPmeMv = nullptr;
        d.bestPmeMv = nullptr;
        d.postSubpelMeMvCost = nullptr;
        d.referenceMode = 0;  // SINGLE: bipred off
        d.isIntraBordered = false;
        d.useNeighbouringEnabled = false;
        d.nearCountCtrlEnabled = false;
        d.nearCount = 0;
        d.nearNearCount = 0;
        d.skipModeFlag = 0;
        d.skipRefIdx0 = 0;
        d.skipRefIdx1 = 0;
        d.losslessSegment = false;
        d.lpd1MvpBestMeList = 0;
        d.reduceUnipredCandidates = 0;
        d.newNearestNearCombInjection = 0;
        d.doNearestNearest = false;
        d.doNearNear = false;
        d.doNearestNearNew = false;
        d.doMe = false;
        d.doGlobal = false;
        d.do3x3Bi = false;
        d.doPme = false;
        d.unipred3x3Injection = 0;
        d.bipred3x3 = nullptr;
        d.globalMotion = nullptr;
        d.gmSkipIdentity = false;
        d.allowHighPrecisionMv = 1;
        d.miRow = 0;
        d.miCol = 0;
        d.cmpStore = nullptr;
        d.compCtrls = nullptr;
        d.bsize = l16_rdo::BLOCK_16X16;
        d.nsCtrls = &ns;
        d.nsWalls = &walls;
        d.pruning = nullptr;
        d.filtering = nullptr;
        d.injected = &injected;
        d.wallCalls = nullptr;

        InterInjectedCandidate cands[16];
        poisonArray(cands, 16);
        std::uint32_t cnt = 0;
        bool countCalled = false, initCalled = false;
        bool intraDcF = false;
        generateMdStage0CandLightPd1(cands, &cnt, 16, true, false, 64, injected, d, true, false, countCalled,
                                     initCalled, ns, false, l16_rdo::DcOnlyCarrier{}, false, 0, 0, 1, true,
                                     false, intraDcF);
        CHECK(cnt == 1);  // the light MVP NEAREST
        CHECK(cands[0].mode == l16_rdo::NEARESTMV_PM);
        CHECK(cands[0].mv[0] == 0);  // stack[1][0] zeroed
        CHECK(injected.injectedMvCount == 1);
        // The sframe reject: the NEAREST (LAST) is valid for refTypes, stays.
        // (the sframe flag was false; run again with it set)
        InterInjectedCandidate c2[16];
        poisonArray(c2, 16);
        std::uint32_t cnt2 = 0;
        bool count2 = false, init2 = false;
        bool intraDcF2 = false;
        generateMdStage0CandLightPd1(c2, &cnt2, 16, true, false, 64, injected, d, true, false, count2,
                                     init2, ns, false, l16_rdo::DcOnlyCarrier{}, false, 0, 0, 1, true,
                                     true /* sframe pruned */, intraDcF2);
        CHECK(cnt2 == 1);
        CHECK(c2[0].refFrame[0] == 1);  // the LAST candidate survives the walk
    }
}


// ---------------------------------------------------------------------------
// A4E-12: the classification walk + generate_md_stage_0_cand
// (mode_decision.c:3634-3745).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo classifyStage0Candidates splits the five classes") {
    InterInjectedCandidate cands[8];
    poisonArray(cands, 8);
    // [0] plain intra (DC): class 0.
    cands[0].mode = l16_rdo::DC_PRED_PM;
    cands[0].paletteInfo = nullptr;
    cands[0].paletteSize[0] = 0;
    cands[0].useIntrabc = 0;
    // [1] palette: paletteInfo set + size > 0: class 3.
    cands[1].mode = l16_rdo::DC_PRED_PM;
    static double palDummy = 0;
    cands[1].paletteInfo = &palDummy;
    cands[1].paletteSize[0] = 4;
    cands[1].useIntrabc = 0;
    // [2] palette with size 0 (info non-null): class 0 (the :3720 || arm).
    cands[2].mode = l16_rdo::DC_PRED_PM;
    cands[2].paletteInfo = &palDummy;
    cands[2].paletteSize[0] = 0;
    cands[2].useIntrabc = 0;
    // [3] intrabc: class 4 (the :3723 else-if arm).
    cands[3].mode = l16_rdo::DC_PRED_PM;
    cands[3].paletteInfo = nullptr;
    cands[3].paletteSize[0] = 0;
    cands[3].useIntrabc = 1;
    // [4] NEWMV: class 2.
    cands[4].mode = l16_rdo::NEWMV_PM;
    // [5] NEARESTMV: class 1.
    cands[5].mode = l16_rdo::NEARESTMV_PM;
    // [6] NEW_NEWMV: class 2.
    cands[6].mode = l16_rdo::NEW_NEWMV_PM;

    std::uint32_t counts[l16_rdo::kCandClassTotalInj] = {};
    classifyStage0Candidates(cands, 7, counts, false);
    CHECK(counts[0] == 2);  // plain + palette-size-0
    CHECK(counts[3] == 1);  // palette
    CHECK(counts[4] == 1);  // intrabc
    CHECK(counts[2] == 2);  // NEWMV + NEW_NEWMV
    CHECK(counts[1] == 1);  // NEARESTMV
    CHECK(cands[0].candClass == 0);
    CHECK(cands[1].candClass == 3);
    CHECK(cands[2].candClass == 0);
    CHECK(cands[3].candClass == 4);
    CHECK(cands[4].candClass == 2);
    CHECK(cands[5].candClass == 1);
    CHECK(cands[6].candClass == 2);
    // The memset prologue: re-running resets the counts (the first 2
    // candidates: plain intra -> 0, palette -> 3).
    std::uint32_t counts2[l16_rdo::kCandClassTotalInj] = {9, 9, 9, 9, 9};
    classifyStage0Candidates(cands, 2, counts2, false);
    CHECK(counts2[0] == 1);
    CHECK(counts2[3] == 1);
    CHECK(counts2[1] == 0);
    // The merge fold: every inter candidate becomes class 2.
    std::uint32_t counts3[l16_rdo::kCandClassTotalInj] = {};
    classifyStage0Candidates(cands, 7, counts3, true);
    CHECK(counts3[2] == 3);  // NEWMV + NEW_NEWMV + NEARESTMV merged
    CHECK(counts3[1] == 0);
}

TEST_CASE("l16_rdo generateMdStage0Cand drives the full stage-0 chain") {
    l16_rdo::ChooseBestMvCtx chooseBest;
    chooseBest.shutFastRate = false;
    chooseBest.approxInterRate = 2;
    static const std::int32_t nmvVecCost[10] = {0};
    static const std::int32_t* nmvCostStack[2] = {nmvVecCost, nmvVecCost};
    static const std::int32_t drlModeFacBits[3][2] = {{0, 0}, {0, 0}, {0, 0}};
    chooseBest.nmvVecCost = nmvVecCost;
    chooseBest.nmvCostStack = nmvCostStack;
    chooseBest.drlModeFacBits = drlModeFacBits;
    std::uint8_t wmSampleInfoNum[29] = {};

    l16_rdo::CandidateMv stack[l16_rdo::MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::memset(stack, 0, sizeof(stack));
    std::uint8_t refMvCount[l16_rdo::MODE_CTX_REF_FRAMES_MV] = {};
    for (int i = 0; i < l16_rdo::MODE_CTX_REF_FRAMES_MV; i++) refMvCount[i] = 1;

    // A zero-count ME row (the :3641 inject_new_me = 1 makes the new
    // injector run).
    std::uint8_t totalMeIdx[2] = {0, 0};
    l16_rdo::MeSbResults meResults;
    meResults.totalMeCandidateIndex = totalMeIdx;
    l16_rdo::MeCandidate meCands0[1] = {};
    meResults.meCandidateArray = meCands0;
    static l16_rdo::Mv sbMeMvZ[2][8];
    const l16_rdo::Mv* sbMeMvRows[2] = {sbMeMvZ[0], sbMeMvZ[1]};

    const l16_rdo::MvReferenceFrame refTypes[1] = {1};
    l16_rdo::InjNsCtrls ns;
    ns.bsize = l16_rdo::BLOCK_16X16;
    ns.shape = l16_rdo::PART_N_MD;
    ns.iiEnabled = 0;
    ns.interIntraCfg = 1;
    ns.allowWarpedMotion = false;
    ns.overlappableNeighbors = 0;
    ns.obmcEnabled = 0;
    ns.obmcMaxBlkSize = 64;
    ns.obmcTransFaceOff = 0;
    ns.isMotionModeSwitchable = false;
    ns.forceIntegerMv = 1;
    ns.gmTypeRf0 = l16_rdo::IDENTITY_TT;
    l16_rdo::InjNsWalls walls = {};
    l16_rdo::InjectedMvCarrier injected = {};
    l16_rdo::CmpStore cmpStore = {};
    l16_rdo::InjCompCtrls compCtrls;
    compCtrls.totCompTypes = 0;
    compCtrls.maxMvLength = 0;
    compCtrls.noSymDist = 0;
    compCtrls.skipOnRefInfo = false;
    compCtrls.maskedCompoundError = false;
    l16_rdo::RefPruningCtrls pruning;
    l16_rdo::RefFilteringRes filtering;
    makePassEverything(pruning, filtering);
    l16_rdo::InjectorWallCalls wallCalls = {};

    l16_rdo::InjInterDriver d;
    d.maxCanCount = 32;
    d.refFrameTypeArr = refTypes;
    d.totRefFrameTypes = 1;
    d.refMvStack = stack;
    d.refMvCount = refMvCount;
    d.sbMeMv = sbMeMvRows;
    d.meResults = &meResults;
    d.meBlockOffset = 0;
    d.meCandOffset = 0;
    d.chooseBest = &chooseBest;
    d.wmSampleInfoNum = wmSampleInfoNum;
    d.validPmeMv = nullptr;
    d.bestPmeMv = nullptr;
    d.postSubpelMeMvCost = nullptr;
    d.referenceMode = 0;  // SINGLE: bipred off
    d.isIntraBordered = false;
    d.useNeighbouringEnabled = false;
    d.nearCountCtrlEnabled = false;
    d.nearCount = 0;
    d.nearNearCount = 0;
    d.skipModeFlag = 0;
    d.skipRefIdx0 = 0;
    d.skipRefIdx1 = 0;
    d.losslessSegment = false;
    d.lpd1MvpBestMeList = 0;
    d.reduceUnipredCandidates = 0;
    d.newNearestNearCombInjection = 0;
    d.doNearestNearest = false;
    d.doNearNear = false;
    d.doNearestNearNew = false;
    d.doMe = false;
    d.doGlobal = false;
    d.do3x3Bi = false;
    d.doPme = false;
    d.unipred3x3Injection = 0;
    d.bipred3x3 = nullptr;
    d.globalMotion = nullptr;
    d.gmSkipIdentity = false;
    d.allowHighPrecisionMv = 1;
    // (fixture B's master dispatch reads bipred3x3->enabled unconditionally,
    // so the fixtures that reach it point at a disabled ctrl; fixture B
    // sets it below.)
    d.miRow = 0;
    d.miCol = 0;
    d.cmpStore = &cmpStore;
    d.compCtrls = &compCtrls;
    d.bsize = l16_rdo::BLOCK_16X16;
    d.nsCtrls = &ns;
    d.nsWalls = &walls;
    d.pruning = &pruning;
    d.filtering = (const l16_rdo::RefResults(*)[2][4])filtering;
    d.injected = &injected;
    d.wallCalls = &wallCalls;

    l16_rdo::DcOnlyCarrier dc;
    dc.pruneUsingEdgeInfo = false;
    dc.superBlockSize = 64;
    dc.shape = l16_rdo::PART_N_MD;
    dc.sqSize = 64;
    dc.blkOrgX = 0;
    dc.blkOrgY = 0;
    dc.sbOriginX = 0;
    dc.sbOriginY = 0;
    dc.sbIndex = 0;
    static std::uint16_t sbVar[25] = {0};
    dc.sbVar = sbVar;

    // Fixture A: I_SLICE, intra on with the dc-elimination fold, palette on
    // (3 wall candidates), intrabc on with the pc-tree gate passing - the
    // classification walks the whole array.
    {
        const std::uint8_t palSizes[3] = {2, 3, 4};
        static double palBaseA[3] = {0};
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        std::uint32_t counts[l16_rdo::kCandClassTotalInj] = {};
        bool countCalled = false, initCalled = false, precompCalled = false;
        (void)countCalled;
        bool intraDc = false, evalIntrabc = true;
        injected.injectedMvCount = 0;
        const std::int32_t rc = generateMdStage0Cand(
            cands, &cnt, 32, injected, d, true, false, true, false, false, false, precompCalled,
            initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0, 0}, false, 1, l16_rdo::IDENTITY_TT, ns,
            false /* I_SLICE */, true, false, dc, false, ~0u, ~0u, 0, 2 /* intra wall */, intraDc,
            false, false, 0 /* filter-intra wall */, true /* allow palette */, 3 /* palette wall */,
            evalIntrabc, true /* md_allow_intrabc */, false /* palette hint */, true /* pc gate */,
            2 /* intrabc wall */, true /* zz backup wall (unused: cnt > 0) */, false, counts, 255, 50, 64, false, nullptr, nullptr, palSizes, palBaseA, sizeof(double), 0);
        CHECK(rc == 0);
        CHECK(cnt == 7);  // intra 2 + palette 3 + intrabc 2
        CHECK(evalIntrabc == true);  // the palette call grew the count
        // The classification over the parked walls: the intra/intrabc wall
        // slots keep the poison (mode -12345 < INTRA_MODES -> the intra
        // arm; the poisoned palette fields push them to class 4); the REAL
        // palette slots (DC_PRED, useIntrabc 0, palette size > 0) land in
        // class 3.
        CHECK(counts[0] == 0);
        CHECK(counts[3] == 3);  // the real palette candidates
        CHECK(counts[4] == 4);  // the parked intra + intrabc wall slots
        CHECK(injected.injectedMvCount == 0);  // the resets
        // The palette-gated eval_intrabc: the palette call injects nothing
        // -> eval_intrabc false -> the intrabc block skipped (palette_hint).
        InterInjectedCandidate c2[32];
        poisonArray(c2, 32);
        std::uint32_t cnt2 = 0;
        std::uint32_t counts2[l16_rdo::kCandClassTotalInj] = {};
        bool intraDc2 = false, evalIntrabc2 = true;
        generateMdStage0Cand(c2, &cnt2, 32, injected, d, true, false, true, false, false, false,
                             precompCalled, initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0, 0}, false, 1,
                             l16_rdo::IDENTITY_TT, ns, false, true, false, dc, false, ~0u, ~0u, 0, 2,
                             intraDc2, false, false, 0, true, 0 /* palette wall: nothing */,
                             evalIntrabc2, true, true /* palette hint */, true, 2, true, false, counts2,
                             255, 50, 64, false, nullptr, nullptr, nullptr, nullptr, 0, 0);
        CHECK(cnt2 == 2);  // intra 2; the palette injects nothing ->
                           // eval_intrabc false -> the intrabc block skipped
        CHECK(evalIntrabc2 == false);
    }

    // Fixture B: inter slice - the inter dispatch adds the MVP NEAREST,
    // then the sframe walk keeps it, the classification runs.
    {
        l16_rdo::Bipred3x3Ctrls bipredOff = {};
        bipredOff.enabled = 0;
        d.bipred3x3 = &bipredOff;
        InterInjectedCandidate cands[32];
        poisonArray(cands, 32);
        std::uint32_t cnt = 0;
        std::uint32_t counts[l16_rdo::kCandClassTotalInj] = {};
        bool countCalled = false, initCalled = false, precompCalled = false;
        (void)countCalled;
        bool intraDc = false, evalIntrabc = true;
        injected.injectedMvCount = 0;
        generateMdStage0Cand(cands, &cnt, 32, injected, d, true, false, true, false, false, false,
                             precompCalled, initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0, 0}, false, 1,
                             l16_rdo::IDENTITY_TT, ns, true /* inter */, false, false, dc, false, ~0u, ~0u,
                             0, 0 /* intra wall off */, intraDc, false, false, 0, false, 0, evalIntrabc,
                             false, false, true, 0, true /* zz backup wall (cnt > 0) */, false, counts,
                             255, 50, 64, false, nullptr, nullptr, nullptr, nullptr, 0, 0);
        CHECK(cnt == 1);  // the MVP NEAREST
        CHECK(counts[1] == 1);  // NEARESTMV -> class 1
        // The merge fold: mult 3, qp 50 -> th = (3 * 13) >> 1 = 19;
        // MIN(me, pme) / 256 with both ~0... the fold reads the walls as
        // flat params: me ~0 pme ~0 -> MIN = ~0 / 256 huge -> no merge.
        // With me 100: 100 / 256 = 0 < 19 -> merge -> class 2.
        InterInjectedCandidate c2[32];
        poisonArray(c2, 32);
        std::uint32_t cnt2 = 0;
        std::uint32_t counts2[l16_rdo::kCandClassTotalInj] = {};
        bool intraDc2 = false, evalIntrabc2 = true;
        generateMdStage0Cand(c2, &cnt2, 32, injected, d, true, false, true, false, false, false,
                             precompCalled, initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0, 0}, false, 1,
                             l16_rdo::IDENTITY_TT, ns, true, false, false, dc, false, 100 /* me */, ~0u,
                             0, 0, intraDc2, false, false, 0, false, 0, evalIntrabc2, false, false, true,
                             0, true, false, counts2, 3 /* mult */, 50, 64, false, nullptr, nullptr, nullptr, nullptr, 0, 0);
        CHECK(cnt2 == 1);
        CHECK(counts2[2] == 1);  // the merged NEARESTMV -> class 2
        // qp 63 -> th 0 -> 0 < 0 false -> class 1.
        InterInjectedCandidate c3[32];
        poisonArray(c3, 32);
        std::uint32_t cnt3 = 0;
        std::uint32_t counts3[l16_rdo::kCandClassTotalInj] = {};
        bool intraDc3 = false, evalIntrabc3 = true;
        generateMdStage0Cand(c3, &cnt3, 32, injected, d, true, false, true, false, false, false,
                             precompCalled, initCalled, l16_rdo::ObmcCtrlsCarrier{0, 64, 0, 0}, false, 1,
                             l16_rdo::IDENTITY_TT, ns, true, false, false, dc, false, 100, ~0u, 0, 0,
                             intraDc3, false, false, 0, false, 0, evalIntrabc3, false, false, true, 0,
                             true, false, counts3, 3, 63, 64, false, nullptr, nullptr, nullptr, nullptr, 0, 0);
        CHECK(cnt3 == 1);
        CHECK(counts3[1] == 1);
    }
}

// ---------------------------------------------------------------------------
// A4E-13: the md_config derivations + the MV-rate fill.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo aomGetQmlevel / stillGetQmlevel derive the QM levels") {
    // md_config_process.c:183-186: first + qindex * (last + 1 - first) / 256.
    CHECK(l16_rdo::aomGetQmlevel(0, 0, 15) == 0);
    CHECK(l16_rdo::aomGetQmlevel(255, 0, 15) == 15);
    CHECK(l16_rdo::aomGetQmlevel(128, 0, 15) == 8);  // 128 * 16 / 256 = 8
    CHECK(l16_rdo::aomGetQmlevel(64, 5, 15) == 7);  // 5 + 64 * 11 / 256 = 7? no:
                                                     // 704/256 = 2 -> 7
    CHECK(l16_rdo::aomGetQmlevel(255, 3, 12) == 12);  // 3 + 255 * 10 / 256 = 12
    // :189-213: the degree-7 polynomial, round, clamp.
    // qindex 0 -> the constant term 9.86922373 -> round 10.
    CHECK(l16_rdo::stillGetQmlevel(0, 0, 15) == 10);
    // NOTE: the polynomial is NOT monotone in qindex (it decays past its
    // peak near q 10 - the still-image tuning); pin the round + clamps.
    for (int q = 0; q <= 255; q++) {
        const std::int32_t lvl = l16_rdo::stillGetQmlevel(q, 3, 12);
        CHECK(lvl >= 3);
        CHECK(lvl <= 12);
    }
    // The clamps bite at the band edges.
        // The high clamp bites at the peak (q 0 rounds to 10, above band 4).
    CHECK(l16_rdo::stillGetQmlevel(0, 3, 4) == 4);
    // q 255 decays to ~4: inside [3, 8], no clamp.
    CHECK(l16_rdo::stillGetQmlevel(255, 3, 8) == 4);
}

TEST_CASE("l16_rdo deriveIntraCoeffLevel / deriveInterCoeffLevel fold the ladder") {
    using l16_rdo::INPUT_SIZE_240p_RANGE;
    using l16_rdo::INPUT_SIZE_480p_RANGE;
    using l16_rdo::INPUT_SIZE_720p_RANGE;
    using l16_rdo::INPUT_SIZE_1080p_RANGE;
    using l16_rdo::InputCoeffLvlMd;
    using l16_rdo::VLOW_LVL_MD;
    using l16_rdo::LOW_LVL_MD;
    using l16_rdo::NORMAL_LVL_MD;
    using l16_rdo::HIGH_LVL_MD;
    // Intra: th ladder 25/50/150 at 1080p; 1.7x at 240p, 1.3x at <=480p,
    // 1.2x at <=720p.
    // qp 0 folds MAX(1, 0) = 1.
    CHECK(l16_rdo::deriveIntraCoeffLevel(24, 0, INPUT_SIZE_1080p_RANGE) == VLOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(25, 0, INPUT_SIZE_1080p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(50, 0, INPUT_SIZE_1080p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(150, 0, INPUT_SIZE_1080p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(151, 0, INPUT_SIZE_1080p_RANGE) == HIGH_LVL_MD);
    // 240p: th 42.5 -> truncates to 42; 85; 255.
    CHECK(l16_rdo::deriveIntraCoeffLevel(42, 0, INPUT_SIZE_240p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(43, 0, INPUT_SIZE_240p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(85, 0, INPUT_SIZE_240p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(86, 0, INPUT_SIZE_240p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(255, 0, INPUT_SIZE_240p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(256, 0, INPUT_SIZE_240p_RANGE) == HIGH_LVL_MD);
    // 480p: th 32.5 -> 32; 65; 195.
    CHECK(l16_rdo::deriveIntraCoeffLevel(32, 0, INPUT_SIZE_480p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(33, 0, INPUT_SIZE_480p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(195, 0, INPUT_SIZE_480p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(196, 0, INPUT_SIZE_480p_RANGE) == HIGH_LVL_MD);
    // 720p: th 30; 60; 180.
    CHECK(l16_rdo::deriveIntraCoeffLevel(30, 0, INPUT_SIZE_720p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(31, 0, INPUT_SIZE_720p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(180, 0, INPUT_SIZE_720p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveIntraCoeffLevel(181, 0, INPUT_SIZE_720p_RANGE) == HIGH_LVL_MD);
    // qp scaling: cmplx = var / MAX(1, qp).
    CHECK(l16_rdo::deriveIntraCoeffLevel(2500, 10, INPUT_SIZE_1080p_RANGE) == HIGH_LVL_MD);  // 250 > 150
    CHECK(l16_rdo::deriveIntraCoeffLevel(1000, 10, INPUT_SIZE_1080p_RANGE) == NORMAL_LVL_MD);  // 100
    // Inter: th ladder 60/121/347 (5833/96=60, 5833/48=121, 16666/48=347).
    CHECK(l16_rdo::deriveInterCoeffLevel(59, 0, INPUT_SIZE_1080p_RANGE) == VLOW_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(60, 0, INPUT_SIZE_1080p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(121, 0, INPUT_SIZE_1080p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(347, 0, INPUT_SIZE_1080p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(348, 0, INPUT_SIZE_1080p_RANGE) == HIGH_LVL_MD);
    // 240p: th 102 (60*1.7 = 102); 205 (121*1.7 = 205.7 -> 205); 589
    // (347*1.7 = 589.9 -> 589).
    CHECK(l16_rdo::deriveInterCoeffLevel(102, 0, INPUT_SIZE_240p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(103, 0, INPUT_SIZE_240p_RANGE) == LOW_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(589, 0, INPUT_SIZE_240p_RANGE) == NORMAL_LVL_MD);
    CHECK(l16_rdo::deriveInterCoeffLevel(590, 0, INPUT_SIZE_240p_RANGE) == HIGH_LVL_MD);
}

TEST_CASE("l16_rdo getRelativeDistMd carries the l5 twin") {
    l16_rdo::OrderHintInfoMd oh = {};
    oh.enableOrderHint = 0;
    CHECK(l16_rdo::getRelativeDistMd(&oh, 5, 9) == 0);  // disabled: 0
    oh.enableOrderHint = 1;
    oh.orderHintBits = 4;
    // a - b = -4; m = 8: (-4 & 7) - (-4 & 8) = 4 - 0 = 4.
    CHECK(l16_rdo::getRelativeDistMd(&oh, 5, 9) == -4);
    // a - b = 4: (4 & 7) - (4 & 8) = 4 - 0 = 4.
    CHECK(l16_rdo::getRelativeDistMd(&oh, 9, 5) == 4);
    // a - b = 7 (the wrap boundary): (7 & 7) - (7 & 8) = 7 - 0 = 7.
    CHECK(l16_rdo::getRelativeDistMd(&oh, 15, 8) == 7);
    // a - b = 8: (8 & 7) - (8 & 8) = 0 - 8 = -8.
    CHECK(l16_rdo::getRelativeDistMd(&oh, 8, 0) == -8);
    // bits 1: m = 1: diff 1 -> (1 & 0) - (1 & 1) = -1.
    oh.orderHintBits = 1;
    CHECK(l16_rdo::getRelativeDistMd(&oh, 1, 0) == -1);
    CHECK(l16_rdo::getRelativeDistMd(&oh, 0, 1) == -1);
    CHECK(l16_rdo::getRelativeDistMd(&oh, 1, 0) == -1);
}

TEST_CASE("l16_rdo estimateMvRate fills the MV cost tables") {
    // The NmvContext fixtures: zeroed contexts give deterministic costs.
    l16_rdo::NmvContext nmvc = {};
    l16_rdo::NmvContext ndvc = {};
    // approx_inter_rate: the zero-fill + the nmv_costs stack arm.
    l16_rdo::NmvRateCtx ctx;
    std::memset(&ctx, 0xAA, sizeof(ctx));
    estimateMvRate(&ctx, true, false, false, &nmvc, &ndvc);
    for (int j = 0; j < MV_JOINTS; j++) CHECK(ctx.nmvVecCost[j] == 0);
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < MV_VALS; i++) CHECK(ctx.nmvCosts[r][i] == 0);
    CHECK(ctx.nmvCostStack[0] == &ctx.nmvCosts[0][MV_MAX]);
    CHECK(ctx.nmvCostStack[1] == &ctx.nmvCosts[1][MV_MAX]);
    // The full path: the landed buildNmvCostTable twin fills; the stack
    // points at the selected pair. With a zeroed context every cost is the
    // zero-prob rate; pin the structure (non-aliasing stacks + hp select).
    std::memset(&ctx, 0xAA, sizeof(ctx));
    estimateMvRate(&ctx, false, false, false, &nmvc, &ndvc);
    CHECK(ctx.nmvCostStack[0] == &ctx.nmvCosts[0][MV_MAX]);
    CHECK(ctx.nmvCostStack[1] == &ctx.nmvCosts[1][MV_MAX]);
    CHECK(ctx.nmvCostStack[0] != &ctx.nmvCostsHp[0][MV_MAX]);
    // The hp select: the stack points at the hp pair.
    std::memset(&ctx, 0xAA, sizeof(ctx));
    estimateMvRate(&ctx, false, true, false, &nmvc, &ndvc);
    CHECK(ctx.nmvCostStack[0] == &ctx.nmvCostsHp[0][MV_MAX]);
    CHECK(ctx.nmvCostStack[1] == &ctx.nmvCostsHp[1][MV_MAX]);
    // allow_intrabc: the dv tables fill from the ndvc context (non-zero
    // costs with the zeroed context? the zero cdf gives EC_MIN_PROB rates).
    std::memset(&ctx, 0xAA, sizeof(ctx));
    estimateMvRate(&ctx, false, false, true, &nmvc, &ndvc);
    // The dv stack arm wrote into dvCost via the local pointer pair.
    CHECK(ctx.dvJointCost[0] != (std::int32_t)0xAAAAAAAA);
    // allow_intrabc false leaves the dv tables at the poison.
    std::memset(&ctx, 0xAA, sizeof(ctx));
    estimateMvRate(&ctx, false, false, false, &nmvc, &ndvc);
    CHECK(ctx.dvJointCost[0] == (std::int32_t)0xAAAAAAAA);
}

// ===========================================================================
// P2-6: initFrameRateTables (md_config_process.c:297-331)
// ===========================================================================
namespace {

using namespace l16_rdo;

// Valid uniform icdf fixture. Release uses the reference CDF_SIZE(n)=n+1
// shape (n probabilities + terminal at cdf[n]); that runs the reference's
// own one-past av1ExtTxInv read for 16-symbol ext-tx rows. Debug/ASan uses
// n-slot rows (terminal in the last slot) so the same test can exercise the
// rate estimator without tripping ASan on the reference UB.
void fillUniformCdf(l16_rdo::AomCdfProb* cdf, int nsymbs) {
#ifdef NDEBUG
    for (int i = 0; i < nsymbs; ++i) {
        cdf[i] = (l16_rdo::AomCdfProb)(CDF_PROB_TOP - (CDF_PROB_TOP * (i + 1)) / (nsymbs + 1));
    }
    cdf[nsymbs] = AOM_ICDF(CDF_PROB_TOP);
#else
    for (int i = 0; i < nsymbs - 1; ++i) {
        cdf[i] = (l16_rdo::AomCdfProb)(CDF_PROB_TOP - (CDF_PROB_TOP * (i + 1)) / nsymbs);
    }
    cdf[nsymbs - 1] = AOM_ICDF(CDF_PROB_TOP);
#endif
}

// Fill every cdf family of the syntax/token carries (uniform rows) so the
// estimators read valid cdfs throughout.
void fillAllSyntaxCdfs(l16_rdo::FcSyntaxCdfs& s) {
    for (int i = 0; i < PARTITION_CONTEXTS; ++i) fillUniformCdf(s.partition_cdf[i], 10);
    for (int i = 0; i < SKIP_CONTEXTS; ++i) {
        fillUniformCdf(s.skip_mode_cdfs[i], 2);
        fillUniformCdf(s.skip_cdfs[i], 2);
    }
    for (int i = 0; i < KF_MODE_CONTEXTS; ++i)
        for (int j = 0; j < KF_MODE_CONTEXTS; ++j) fillUniformCdf(s.kf_y_cdf[i][j], 13);
    for (int i = 0; i < BlockSize_GROUPS; ++i) fillUniformCdf(s.y_mode_cdf[i], 13);
    for (int i = 0; i < INTRA_INTER_CONTEXTS; ++i) fillUniformCdf(s.intra_inter_cdf[i], 2);
    for (int i = 0; i < CFL_ALLOWED_TYPES; ++i)
        for (int j = 0; j < INTRA_MODES; ++j) fillUniformCdf(s.uv_mode_cdf[i][j], 14);
    for (int i = 0; i < SWITCHABLE_FILTER_CONTEXTS; ++i) fillUniformCdf(s.switchable_interp_cdf[i], 3);
    fillUniformCdf(s.cfl_sign_cdf, CFL_JOINT_SIGNS);
    for (int i = 0; i < CFL_ALPHA_CONTEXTS; ++i) fillUniformCdf(s.cfl_alpha_cdf[i], 16);
    for (int i = 0; i < MAX_TX_CATS; ++i)
        for (int j = 0; j < TX_SIZE_CONTEXTS; ++j) fillUniformCdf(s.tx_size_cdf[i][j], 3);
    for (int i = 0; i < TXFM_PARTITION_CONTEXTS; ++i) fillUniformCdf(s.txfm_partition_cdf[i], 2);
    for (int i = 0; i < EXT_TX_SETS_INTRA; ++i)
        for (int j = 0; j < EXT_TX_SIZES; ++j)
            for (int k = 0; k < INTRA_MODES; ++k) fillUniformCdf(s.intra_ext_tx_cdf[i][j][k], 16);
    for (int i = 0; i < EXT_TX_SETS_INTER; ++i)
        for (int j = 0; j < EXT_TX_SIZES; ++j) fillUniformCdf(s.inter_ext_tx_cdf[i][j], 16);
    for (int i = 0; i < DIRECTIONAL_MODES; ++i) fillUniformCdf(s.angle_delta_cdf[i], 7);
    fillUniformCdf(s.switchable_restore_cdf, 3);
    fillUniformCdf(s.wiener_restore_cdf, 2);
    fillUniformCdf(s.sgrproj_restore_cdf, 2);
    fillUniformCdf(s.intrabc_cdf, 2);
    fillUniformCdf(s.filter_intra_mode_cdf, 5);
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.filter_intra_cdfs[i], 2);
    for (int i = 0; i < PALATTE_BSIZE_CTXS; ++i) {
        fillUniformCdf(s.palette_y_size_cdf[i], 7);
        fillUniformCdf(s.palette_uv_size_cdf[i], 7);
        for (int j = 0; j < PALETTE_Y_MODE_CONTEXTS; ++j) fillUniformCdf(s.palette_y_mode_cdf[i][j], 2);
    }
    for (int i = 0; i < PALETTE_UV_MODE_CONTEXTS; ++i) fillUniformCdf(s.palette_uv_mode_cdf[i], 2);
    for (int i = 0; i < PALETTE_SIZES; ++i)
        for (int j = 0; j < PALETTE_COLOR_INDEX_CONTEXTS; ++j) {
            fillUniformCdf(s.palette_y_color_index_cdf[i][j], 8);
            fillUniformCdf(s.palette_uv_color_index_cdf[i][j], 8);
        }
    for (int i = 0; i < COMP_INTER_CONTEXTS; ++i) fillUniformCdf(s.comp_inter_cdf[i], 2);
    for (int i = 0; i < REF_CONTEXTS; ++i)
        for (int j = 0; j < SINGLE_REFS - 1; ++j) fillUniformCdf(s.single_ref_cdf[i][j], 2);
    for (int i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i) fillUniformCdf(s.comp_ref_type_cdf[i], 2);
    for (int i = 0; i < UNI_COMP_REF_CONTEXTS; ++i)
        for (int j = 0; j < UNIDIR_COMP_REFS - 1; ++j) fillUniformCdf(s.uni_comp_ref_cdf[i][j], 2);
    for (int i = 0; i < REF_CONTEXTS; ++i)
        for (int j = 0; j < FWD_REFS - 1; ++j) fillUniformCdf(s.comp_ref_cdf[i][j], 2);
    for (int i = 0; i < REF_CONTEXTS; ++i)
        for (int j = 0; j < BWD_REFS - 1; ++j) fillUniformCdf(s.comp_bwdref_cdf[i][j], 2);
    for (int i = 0; i < INTER_MODE_CONTEXTS; ++i) fillUniformCdf(s.inter_compound_mode_cdf[i], 8);
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.compound_type_cdf[i], 2);
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.wedge_idx_cdf[i], 16);
    for (int i = 0; i < BlockSize_GROUPS; ++i) {
        fillUniformCdf(s.interintra_cdf[i], 2);
        fillUniformCdf(s.interintra_mode_cdf[i], 4);
    }
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.wedge_interintra_cdf[i], 2);
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.motion_mode_cdf[i], 3);
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) fillUniformCdf(s.obmc_cdf[i], 2);
    for (int i = 0; i < COMP_INDEX_CONTEXTS; ++i) fillUniformCdf(s.compound_index_cdf[i], 2);
    for (int i = 0; i < COMP_GROUP_IDX_CONTEXTS; ++i) fillUniformCdf(s.comp_group_idx_cdf[i], 2);
    for (int i = 0; i < NEWMV_MODE_CONTEXTS; ++i) fillUniformCdf(s.newmv_cdf[i], 2);
    for (int i = 0; i < GLOBALMV_MODE_CONTEXTS; ++i) fillUniformCdf(s.zeromv_cdf[i], 2);
    for (int i = 0; i < REFMV_MODE_CONTEXTS; ++i) fillUniformCdf(s.refmv_cdf[i], 2);
    for (int i = 0; i < DRL_MODE_CONTEXTS; ++i) fillUniformCdf(s.drl_cdf[i], 2);
}

void fillAllTokenCdfs(l16_rdo::FcTokenCdfs& t) {
    for (int i = 0; i < PLANE_TYPES; ++i)
        for (int j = 0; j < 2; ++j) {
            fillUniformCdf(t.eobFlagCdf16[i][j], 5);
            fillUniformCdf(t.eobFlagCdf32[i][j], 6);
            fillUniformCdf(t.eobFlagCdf64[i][j], 7);
            fillUniformCdf(t.eobFlagCdf128[i][j], 8);
            fillUniformCdf(t.eobFlagCdf256[i][j], 9);
            fillUniformCdf(t.eobFlagCdf512[i][j], 10);
            fillUniformCdf(t.eobFlagCdf1024[i][j], 11);
        }
    for (int i = 0; i < L16_TX_SIZES; ++i) {
        for (int j = 0; j < TXB_SKIP_CONTEXTS; ++j) fillUniformCdf(t.txbSkipCdf[i][j], 2);
        for (int j = 0; j < PLANE_TYPES; ++j) {
            for (int k = 0; k < SIG_COEF_CONTEXTS_EOB; ++k) fillUniformCdf(t.coeffBaseEobCdf[i][j][k], 3);
            for (int k = 0; k < SIG_COEF_CONTEXTS; ++k) fillUniformCdf(t.coeffBaseCdf[i][j][k], 4);
            for (int k = 0; k < EOB_COEF_CONTEXTS; ++k) fillUniformCdf(t.eobExtraCdf[i][j][k], 2);
        }
        for (int j = 0; j < PLANE_TYPES; ++j)
            for (int k = 0; k < LEVEL_CONTEXTS; ++k)
                fillUniformCdf(t.coeffBrCdf[i < TX_32X32 ? i : TX_32X32][j][k], 4);
    }
    for (int i = 0; i < PLANE_TYPES; ++i)
        for (int j = 0; j < DC_SIGN_CONTEXTS; ++j) fillUniformCdf(t.dcSignCdf[i][j], 2);
}

void fillAllNmvCtx(l16_rdo::NmvContext& c) {
    fillUniformCdf(c.joints_cdf, 4);
    for (int i = 0; i < 2; ++i) {
        l16_rdo::NmvComponent& comp = c.comps[i];
        fillUniformCdf(comp.classes_cdf, 11);
        for (int j = 0; j < CLASS0_SIZE; ++j) fillUniformCdf(comp.class0_fp_cdf[j], 4);
        fillUniformCdf(comp.fp_cdf, 4);
        fillUniformCdf(comp.sign_cdf, 2);
        fillUniformCdf(comp.class0_hp_cdf, 2);
        fillUniformCdf(comp.hp_cdf, 2);
        fillUniformCdf(comp.class0_cdf, 2);
        for (int j = 0; j < MV_OFFSET_BITS; ++j) fillUniformCdf(comp.bits_cdf[j], 2);
    }
}

}  // namespace

TEST_CASE("l16_rdo initFrameRateTables derives the syntax/MV/coefficient tables with the slice and gate flags") {
    // These CDF/table structs are hundreds of KB; as ASan-instrumented stack
    // locals they exhausted the 1 MB Windows stack (ASan stack-overflow,
    // 2026-12-25). Keep the same objects in static storage; each block memsets
    // or fills them before use.
    static l16_rdo::FcSyntaxCdfs syn;
    fillAllSyntaxCdfs(syn);
    static l16_rdo::FcTokenCdfs tok;
    fillAllTokenCdfs(tok);
    static l16_rdo::NmvContext nmvc, ndvc;
    fillAllNmvCtx(nmvc);
    fillAllNmvCtx(ndvc);
    // Uniform 2-symbol CDF (Release CDF_SIZE shape: cuts 10922/21845 ->
    // costSymbol(10922)); Debug/ASan n-slot shape: half cut 16384. Uniform
    // 16-symbol: Release first cut 32768/17 = 1927; Debug 32768/16 = 2048.
#ifdef NDEBUG
    const std::int32_t cost2 = l16_rdo::costSymbol((l16_rdo::AomCdfProb)10922);
    const std::int32_t cost16 = l16_rdo::costSymbol((l16_rdo::AomCdfProb)1927);
#else
    const std::int32_t cost2 = l16_rdo::costSymbol((l16_rdo::AomCdfProb)16384);
    const std::int32_t cost16 = l16_rdo::costSymbol((l16_rdo::AomCdfProb)2048);
#endif
    const std::int32_t poison = (std::int32_t)0xAAAAAAAA;

    // (1) inter frame, all flags 0, coefficients enabled: the syntax inter
    // block and the token tables fill; the MV tables fill the non-approx arm;
    // the intrabc dv tables stay poison (allow_intrabc = 0).
    {
        static l16_rdo::MdRateEstimationContext me;
        std::memset(&me, 0xAA, sizeof(me));
        static l16_rdo::NmvRateCtx mv;
        std::memset(&mv, 0xAA, sizeof(mv));
        l16_rdo::FrameRateTableIn in{};
        in.isISlice = false;
        in.estimateCoefficients = true;
        l16_rdo::initFrameRateTables(in, &me, &syn, &tok, &mv, &nmvc, &ndvc);
        CHECK(me.initialized == true);
        // :318-324 estimate_syntax_rate with is_i_slice = false: the inter
        // families and the intra_inter flag family fill.
        CHECK(me.compInterFacBits[0][0] == cost2);
        CHECK(me.intraInterFacBits[0][0] == cost2);
        CHECK(me.newMvModeFacBits[0][0] == cost2);
        // The wedge_idx fill is gated by get_interinter_wedge_bits: BLOCK_8X8
        // (index 3) fills, BLOCK_4X4 (index 0) is not written (index 1 stays
        // the poison; index 0 holds the comp_inter row-4 terminator).
        CHECK(me.wedgeIdxFacBits[3][0] == cost16);
        CHECK(me.wedgeIdxFacBits[1][0] == poison);
        // :328-330 the coefficient tables fill only under the rdoq/rate_est gate.
        CHECK(me.coeffFacBits[0][0].txbSkipCost[0][0] == cost2);
        CHECK(me.eobFracBits[0][0].eobCost[0][0] != poison);
        // :326 estimate_mv_rate, approx_inter_rate = 0: the cost tables fill
        // and the stack points at the non-hp pair; dv stays poison.
        CHECK(mv.nmvVecCost[0] != 0);
        CHECK(mv.nmvVecCost[0] != poison);
        CHECK(mv.nmvCostStack[0] == &mv.nmvCosts[0][MV_MAX]);
        CHECK(mv.nmvCostStack[1] == &mv.nmvCosts[1][MV_MAX]);
        CHECK(mv.dvJointCost[0] == poison);
    }

    // (2) I frame, coefficients gated off, approx_inter_rate = 1: the inter
    // block is skipped (inter/intra_inter families and the coefficient tables
    // keep the poison); the MV zero-fill arm runs and returns before the
    // intrabc dv branch even with allow_intrabc = 1.
    {
        static l16_rdo::MdRateEstimationContext me;
        std::memset(&me, 0xAA, sizeof(me));
        static l16_rdo::NmvRateCtx mv;
        std::memset(&mv, 0xAA, sizeof(mv));
        l16_rdo::FrameRateTableIn in{};
        in.isISlice = true;
        in.estimateCoefficients = false;
        in.approxInterRate = true;
        in.allowIntrabc = 1;
        in.allowHighPrecisionMv = true;
        l16_rdo::initFrameRateTables(in, &me, &syn, &tok, &mv, &nmvc, &ndvc);
        CHECK(me.initialized == true);
        CHECK(me.compInterFacBits[0][0] == poison);
        // is_i_slice = true skips the inter block. In the Release CDF_SIZE
        // shape the intrabc row terminator overflows into the next declared
        // field, intraInterFacBits[0][0] (reference layout UB pinned here).
        // The n-slot Debug shape writes only intrabcFacBits[0..1].
#ifdef NDEBUG
        CHECK(me.intraInterFacBits[0][0] == l16_rdo::costSymbol((l16_rdo::AomCdfProb)10923));
#else
        CHECK(me.intraInterFacBits[0][0] == poison);
        CHECK(me.intrabcFacBits[0] == l16_rdo::costSymbol((l16_rdo::AomCdfProb)16384));
#endif
        CHECK(me.wedgeIdxFacBits[3][0] == poison);
        CHECK(me.coeffFacBits[0][0].txbSkipCost[0][0] == poison);
        CHECK(mv.nmvVecCost[0] == 0);
        CHECK(mv.nmvCosts[0][MV_MAX] == 0);
        CHECK(mv.nmvCostStack[0] == &mv.nmvCosts[0][MV_MAX]);
        CHECK(mv.dvJointCost[0] == poison);
    }

    // (3) high-precision MV + allow_intrabc: the stack selects the hp pair and
    // the dv tables fill from ndvc.
    {
        static l16_rdo::MdRateEstimationContext me;
        std::memset(&me, 0xAA, sizeof(me));
        static l16_rdo::NmvRateCtx mv;
        std::memset(&mv, 0xAA, sizeof(mv));
        l16_rdo::FrameRateTableIn in{};
        in.isISlice = true;
        in.estimateCoefficients = false;
        in.approxInterRate = false;
        in.allowHighPrecisionMv = true;
        in.allowIntrabc = 1;
        l16_rdo::initFrameRateTables(in, &me, &syn, &tok, &mv, &nmvc, &ndvc);
        CHECK(mv.nmvCostStack[0] == &mv.nmvCostsHp[0][MV_MAX]);
        CHECK(mv.nmvCostStack[1] == &mv.nmvCostsHp[1][MV_MAX]);
        CHECK(mv.dvJointCost[0] != poison);
        CHECK(me.coeffFacBits[0][0].txbSkipCost[0][0] == poison);
        CHECK(me.compInterFacBits[0][0] == poison);
    }
}
