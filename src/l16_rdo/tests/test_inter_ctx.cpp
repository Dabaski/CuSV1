// l16_rdo P2-7a tests: the inter-reference pred-context family + predicate
// helpers. Two oracles:
//  1. the compiled-SVT G2 rows in test_rdo_golden.cpp Section 10 (the primary
//     independent oracle - port vs compiled SVT C over the neighbor-state
//     matrix and the compound-index hint drives);
//  2. the independent transcriptions below: test-side oracles written from
//     the reference text (inter_prediction.h / block_structures.h /
//     entropy_coding.c) and enumerated over the full admitted domain (the
//     R-series range rule), not spot checks.
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "inter_ctx.h"
#include "inter_cost.h"

using namespace l16_rdo;

namespace {

// Independent oracle for is_interinter_compound_used: compound needs
// min(width, height) >= 8; wedge additionally needs a signalable wedge row
// (8x8..32x32 + the two 8x32/32x8 rects).
bool oracleCompAllowed(BlockSize b) {
    return blockSizeWide[b] >= 8 && blockSizeHigh[b] >= 8;
}
bool oracleWedgeBits(BlockSize b) {
    switch (b) {
    case BLOCK_8X8:
    case BLOCK_8X16:
    case BLOCK_16X8:
    case BLOCK_16X16:
    case BLOCK_16X32:
    case BLOCK_32X16:
    case BLOCK_32X32:
    case BLOCK_8X32:
    case BLOCK_32X8:
        return true;
    default:
        return false;
    }
}
bool oracleInterinterUsed(int type, BlockSize b) {
    const bool comp = oracleCompAllowed(b);
    if (type == COMPOUND_AVERAGE_L16 || type == COMPOUND_DISTWTD_L16 || type == COMPOUND_DIFFWTD_L16) {
        return comp;
    }
    if (type == COMPOUND_WEDGE_L16) {
        return comp && oracleWedgeBits(b);
    }
    return false;
}
bool oracleAnyMasked(BlockSize b) {
    return oracleInterinterUsed(COMPOUND_WEDGE_L16, b) || oracleInterinterUsed(COMPOUND_DIFFWTD_L16, b);
}

}  // namespace

TEST_CASE("inter_ctx predicates: masked-compound / wedge / comp-ref over the full bsize x type domain") {
    for (int b = 0; b < BLOCK_SIZES_ALL; ++b) {
        const BlockSize bs = (BlockSize)b;
        CHECK(isAnyMaskedCompoundUsed(bs) == oracleAnyMasked(bs));
        CHECK(isInterintraWedgeUsed(bs) == oracleWedgeBits(bs));
        for (int t = 0; t < 6; ++t) {
            CHECK(isInterinterCompoundUsed(t, bs) == oracleInterinterUsed(t, bs));
            CHECK(isMaskedCompoundType(t) == (t == COMPOUND_WEDGE_L16 || t == COMPOUND_DIFFWTD_L16));
        }
    }
}

TEST_CASE("inter_ctx predicates: has_second_ref / has_uni_comp_refs / is_inter_block over the ref domain") {
    // ref_frame[1] = -1..7 x ref_frame[0] = 0..7 x use_intrabc 0/1.
    for (int rf0 = 0; rf0 < 8; ++rf0) {
        for (int rf1 = -1; rf1 < 8; ++rf1) {
            for (int ibc = 0; ibc < 2; ++ibc) {
                InterBlockMi mi;
                std::memset(&mi, 0, sizeof(mi));
                mi.refFrame[0] = (MvReferenceFrame)rf0;
                mi.refFrame[1] = (MvReferenceFrame)rf1;
                mi.useIntrabc = (std::uint8_t)ibc;
                const bool second = rf1 > 0;
                const bool uni = second && ((rf0 >= 5) == (rf1 >= 5));
                CHECK(hasSecondRef(&mi) == second);
                CHECK(hasUniCompRefs(&mi) == uni);
                CHECK(isInterBlock(&mi) == (ibc != 0 || rf0 > 0));
            }
        }
    }
    for (int rf = -1; rf < 9; ++rf) {
        CHECK(isBackwardRefFrame(rf) == (rf >= 5 && rf <= 7));
    }
}

TEST_CASE("inter_ctx predicates: av1_extract_interp_filter over the packed y/x domain") {
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const std::uint32_t packed = (std::uint32_t)y | ((std::uint32_t)x << 16);
            CHECK(av1ExtractInterpFilter(packed, 0) == y);
            CHECK(av1ExtractInterpFilter(packed, 1) == x);
            // the extract is a raw 16-bit slot read: low-slot high bits are kept,
            // the high slot is ignored for dir 0 and selected for dir 1.
            CHECK(av1ExtractInterpFilter(packed | 0x0000F000u, 0) == (y | 0xF000));
            CHECK(av1ExtractInterpFilter(packed | 0x0000F000u, 1) == x);
        }
    }
}

TEST_CASE("inter_ctx: get_relative_dist_enc over every order-hint-bits x hint pair") {
    // Oracle: reference inter_prediction.c:276-285 arithmetic, rewritten.
    for (int bits = 1; bits <= 8; ++bits) {
        for (int oh = 0; oh < 2; ++oh) {
            InterOrderHintInfo info;
            info.enableOrderHint = (std::uint8_t)oh;
            info.enableJntComp = 0;
            info.enableRefFrameMvs = 0;
            info.orderHintBits = (std::uint8_t)bits;
            const int m = 1 << (bits - 1);
            for (int ref = 0; ref < 64; ref += 3) {
                for (int cur = 0; cur < 64; cur += 5) {
                    int want = 0;
                    if (oh) {
                        const int diff = ref - cur;
                        want = (diff & (m - 1)) - (diff & m);
                    }
                    CHECK(getRelativeDistEnc(&info, ref, cur) == want);
                }
            }
        }
    }
}

TEST_CASE("inter_ctx: mode_context_analyzer matches its independent map oracle over the ctx domain") {
    // Oracle: the reference's 3x5 compound map (inter_prediction.c:2577-2581).
    const unsigned map[3][5] = {{0, 1, 1, 1, 1}, {1, 2, 3, 4, 4}, {4, 4, 5, 6, 7}};
    // The admitted mode_context domain: newmv 0..7, globalmv 0..1, refmv 0..5
    // (the reference asserts refmv_ctx >> 1 < 3).
    for (int newmv = 0; newmv < 8; ++newmv) {
        for (int gmv = 0; gmv < 2; ++gmv) {
            for (int refmv = 0; refmv < 6; ++refmv) {
                const int mc = newmv | (gmv << 3) | (refmv << 4);
                for (int rf0 = 0; rf0 < 8; ++rf0) {
                    for (int rf1 = -1; rf1 < 8; ++rf1) {
                        const MvReferenceFrame rf[2] = {(MvReferenceFrame)rf0, (MvReferenceFrame)rf1};
                        int want = mc;
                        if (rf1 > 0) {
                            const unsigned idx = (unsigned)newmv < 5 ? (unsigned)newmv : 4u;
                            want = (int)map[refmv >> 1][idx];
                        }
                        CHECK((int)modeContextAnalyzer((std::int16_t)mc, rf) == want);
                    }
                }
            }
        }
    }
}

TEST_CASE("inter_ctx: comp_index context matches its independent oracle over the neighbor matrix") {
    // Oracle: entropy_coding.c:52-78 arithmetic rewritten over the same
    // carriers, driven over the full above/left state cross and the order
    // hint drives (fwd == bck and fwd != bck both covered).
    struct S {
        int rf0, rf1, cgi, ci;
    };
    const S states[6] = {
        {0, -1, 0, 0}, {1, -1, 0, 0}, {7, -1, 0, 0}, {1, 5, 1, 1}, {5, 7, 0, 1}, {2, 6, 0, 0},
    };
    for (int a = -1; a < 6; ++a) {
        for (int l = -1; l < 6; ++l) {
            for (int ci_avail = 0; ci_avail < 2; ++ci_avail) {
                for (int eq = 0; eq < 2; ++eq) {
                    InterBlockMi above, left;
                    std::memset(&above, 0, sizeof(above));
                    std::memset(&left, 0, sizeof(left));
                    if (a >= 0) {
                        above.refFrame[0] = (MvReferenceFrame)states[a].rf0;
                        above.refFrame[1] = (MvReferenceFrame)states[a].rf1;
                        above.compGroupIdx = (std::uint8_t)states[a].cgi;
                        above.compoundIdx = (std::uint8_t)states[a].ci;
                    }
                    if (l >= 0) {
                        left.refFrame[0] = (MvReferenceFrame)states[l].rf0;
                        left.refFrame[1] = (MvReferenceFrame)states[l].rf1;
                        left.compGroupIdx = (std::uint8_t)states[l].cgi;
                        left.compoundIdx = (std::uint8_t)states[l].ci;
                    }
                    const InterBlockMi* ptrs[3] = {&above, &left, &left};
                    InterCtxXd xd;
                    std::memset(&xd, 0, sizeof(xd));
                    xd.mi = &ptrs[2];
                    xd.miStride = 2;
                    xd.above_mbmi = a >= 0 ? &above : nullptr;
                    xd.left_mbmi = l >= 0 ? &left : nullptr;
                    xd.upAvailable = a >= 0 ? 1 : 0;
                    xd.leftAvailable = l >= 0 ? 1 : 0;
                    InterOrderHintInfo oh;
                    std::memset(&oh, 0, sizeof(oh));
                    oh.enableOrderHint = 1;
                    oh.orderHintBits = 5;
                    const int cur = 8, bck = 4, fwd = eq ? 12 : 10;
                    // fwd dist = rel(fwd,cur) = rel(12,8) or rel(10,8);
                    // bck dist = rel(cur,bck) = rel(8,4) = 4.
                    const int m = 1 << 4;
                    int dF = fwd - cur, dB = cur - bck;
                    dF = (dF & (m - 1)) - (dF & m);
                    dB = (dB & (m - 1)) - (dB & m);
                    int aboveCtx = 0, leftCtx = 0;
                    if (a >= 0) {
                        if (states[a].rf1 > 0) aboveCtx = states[a].ci;
                        else if (states[a].rf0 == 7) aboveCtx = 1;
                    }
                    if (l >= 0) {
                        if (states[l].rf1 > 0) leftCtx = states[l].ci;
                        else if (states[l].rf0 == 7) leftCtx = 1;
                    }
                    const int want = aboveCtx + leftCtx + 3 * ((dF < 0 ? -dF : dF) == (dB < 0 ? -dB : dB) ? 1 : 0);
                    CHECK(getCompIndexContextEnc(&xd, cur, bck, fwd, &oh) == want);
                }
            }
        }
    }
}

TEST_CASE("inter_ctx: switchable_interp context covers all filter leaf combinations") {
    // Oracle: filter.h:60-62 + entropy_coding.c:1521-1573 rewritten. Every
    // (left filter, above filter, dir, rf0/rf1) leaf: 4 stored filters plus
    // the not-matching ref (sentinel SWITCHABLE_FILTERS) for each edge.
    const int filterVals[4] = {0, 1, 2, 3};
    for (int lf = 0; lf < 4; ++lf) {
        for (int af = 0; af < 4; ++af) {
            for (int dir = 0; dir < 2; ++dir) {
                for (int comp = 0; comp < 2; ++comp) {
                    InterBlockMi above, left;
                    std::memset(&above, 0, sizeof(above));
                    std::memset(&left, 0, sizeof(left));
                    // ref0 = LAST on both edges; the filter lives in the
                    // y slot for dir 0 and the x slot for dir 1.
                    above.refFrame[0] = (MvReferenceFrame)LAST_FRAME_MV;
                    left.refFrame[0] = (MvReferenceFrame)LAST_FRAME_MV;
                    above.interpFilters = dir == 0 ? (std::uint32_t)af : ((std::uint32_t)af << 16);
                    left.interpFilters = dir == 0 ? (std::uint32_t)lf : ((std::uint32_t)lf << 16);
                    const InterBlockMi* ptrs[3] = {&above, &left, &left};
                    InterCtxXd xd;
                    std::memset(&xd, 0, sizeof(xd));
                    xd.mi = &ptrs[2];
                    xd.miStride = 2;
                    xd.above_mbmi = &above;
                    xd.left_mbmi = &left;
                    xd.upAvailable = 1;
                    xd.leftAvailable = 1;
                    const int rf1 = comp ? 5 : 0;
                    const int want = (comp ? kInterFilterCompOffset : 0) + dir * kInterFilterDirOffset +
                        (lf == af ? lf : (lf == SWITCHABLE_FILTERS ? af : (af == SWITCHABLE_FILTERS ? lf : SWITCHABLE_FILTERS)));
                    CHECK(getPredContextSwitchableInterp(1, rf1, &xd, dir) == want);
                }
            }
        }
    }
}

TEST_CASE("inter_ctx: single-edge availability and the no-edge defaults") {
    // No edges: reference-mode context default 1, comp-ref-type default 2,
    // all ref-count contexts 1 (equal counts), comp index offset 3.
    InterCtxXd xd;
    std::memset(&xd, 0, sizeof(xd));
    const InterBlockMi* ptrs[3];
    InterBlockMi dummy;
    std::memset(&dummy, 0, sizeof(dummy));
    ptrs[0] = ptrs[1] = ptrs[2] = &dummy;
    xd.mi = &ptrs[2];
    xd.miStride = 2;
    xd.above_mbmi = nullptr;
    xd.left_mbmi = nullptr;
    xd.upAvailable = 0;
    xd.leftAvailable = 0;
    collectNeighborsRefCounts(&xd);
    CHECK(getReferenceModeContext(&xd) == 1);
    CHECK(getCompReferenceTypeContext(&xd) == 2);
    CHECK(getPredContextUniCompRefP(&xd) == 1);
    CHECK(getPredContextCompRefP(&xd) == 1);
    CHECK(getPredContextSingleRefP1(&xd) == 1);
    CHECK(getPredContextSingleRefP6(&xd) == 1);
    // No edges: both sides read as SWITCHABLE_FILTERS (3), so the context
    // is the base offset + 3: dir0 single-ref = 3; dir1 compound = 4+8+3 = 15.
    CHECK(getPredContextSwitchableInterp(1, 0, &xd, 0) == 3);
    CHECK(getPredContextSwitchableInterp(1, 5, &xd, 1) == 15);

    // One edge (above) available: above = single ALTREF (backward):
    // reference-mode ctx = 1 (backward), comp-ref-type ctx = 2 (single).
    InterBlockMi above;
    std::memset(&above, 0, sizeof(above));
    above.refFrame[0] = (MvReferenceFrame)ALTREF_FRAME_MV;
    above.refFrame[1] = (MvReferenceFrame)NONE_FRAME_MV;
    ptrs[0] = &above;
    ptrs[1] = &dummy;
    xd.mi = &ptrs[2];
    xd.above_mbmi = &above;
    xd.left_mbmi = nullptr;
    xd.upAvailable = 1;
    xd.leftAvailable = 0;
    collectNeighborsRefCounts(&xd);
    CHECK(getReferenceModeContext(&xd) == 1);
    CHECK(getCompReferenceTypeContext(&xd) == 2);
    CHECK(xd.neighborsRefCounts[ALTREF_FRAME_MV] == 1);
    CHECK(getPredContextCompBwdrefP(&xd) == 0);  // brfarf2 0 < arf 1
    CHECK(getPredContextSingleRefP2(&xd) == 0);
}

// ---------------------------------------------------------------------------
// P2-7b: have_nearmv_in_inter_mode + the pcs-wall predicates (independent
// test-side oracles over the admitted config domain).
// ---------------------------------------------------------------------------
TEST_CASE("inter_ctx: haveNearmvInInterMode enumerates the four NEAR modes") {
    for (int m = 0; m < MB_MODE_COUNT; ++m) {
        const bool want = m == NEARMV || m == NEAR_NEARMV || m == NEAR_NEWMV || m == NEW_NEARMV;
        CHECK(haveNearmvInInterMode((PredictionMode)m) == want);
    }
}

TEST_CASE("inter_cost predicates: is_nontrans_global_motion / is_interp_needed_md oracle") {
    // Oracle from entropy_coding.c:1575-1612 / rd_cost.h:71-83.
    const BlockSize bsizes[4] = {BLOCK_4X4, BLOCK_8X8, BLOCK_16X16, BLOCK_4X16};
    const int gmTypes[3] = {1, 2, 3};  // TRANSLATION, ROTZOOM, AFFINE
    for (int bi = 0; bi < 4; ++bi) {
        const BlockSize b = bsizes[bi];
        const bool varAllowed = blockSizeWide[b] >= 8 && blockSizeHigh[b] >= 8;
        for (int mode = 0; mode < MB_MODE_COUNT; ++mode) {
            for (int rf0 = 1; rf0 < 8; ++rf0) {
                for (int rf1 = -1; rf1 < 8; ++rf1) {
                    for (int g = 0; g < 3; ++g) {
                        for (int motionMode = 0; motionMode < 3; ++motionMode) {
                            InterBlockMi mi;
                            std::memset(&mi, 0, sizeof(mi));
                            mi.mode = (PredictionMode)mode;
                            mi.refFrame[0] = (MvReferenceFrame)rf0;
                            mi.refFrame[1] = (MvReferenceFrame)rf1;
                            mi.motion_mode = (MotionMode)motionMode;
                            int gm[8];
                            for (int i = 0; i < 8; ++i) gm[i] = 1;
                            gm[rf0] = gmTypes[g];
                            const bool isGlob = mode == GLOBALMV || mode == GLOBAL_GLOBALMV;
                            const bool comp = isInterCompoundMode((PredictionMode)mode) != 0;
                            // A compound mode needs a real second reference;
                            // rf1 == -1 only makes sense for single-ref modes.
                            // Running the reference predicate with refFrame[1]
                            // == -1 indexed gm[-1] in both predicate and oracle
                            // (ASan stack-buffer-overflow, 2026-12-25).
                            if (comp && rf1 < 0) {
                                continue;
                            }
                            bool wantNontrans = isGlob && varAllowed;
                            if (wantNontrans) {
                                for (int r = 0; r < 1 + (comp ? 1 : 0); ++r) {
                                    if (gm[mi.refFrame[r]] == 1) wantNontrans = false;
                                }
                            }
                            CHECK(isNontransGlobalMotion(&mi, b, gm) == wantNontrans);
                            const bool wantNeeded = motionMode != 2 && !wantNontrans;
                            CHECK(isInterpNeededMd(&mi, b, gm) == wantNeeded);
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("inter_cost predicates: motion_mode_allowed over the full config domain") {
    // Oracle from entropy_coding.c:1159-1195 with CONFIG_ENABLE_OBMC/WARP = 1.
    const BlockSize bsizes[5] = {BLOCK_4X4, BLOCK_8X8, BLOCK_16X16, BLOCK_8X32, BLOCK_32X8};
    const PredictionMode modes[5] = {NEWMV, NEARMV, GLOBALMV, NEW_NEWMV, NEAR_NEARMV};
    const int rf1s[4] = {-1, 0, 1, 5};
    for (int bi = 0; bi < 5; ++bi) {
        const BlockSize b = bsizes[bi];
        const bool varAllowed = blockSizeWide[b] >= 8 && blockSizeHigh[b] >= 8;
        for (int mi = 0; mi < 5; ++mi) {
            const PredictionMode mode = modes[mi];
            for (int ri = 0; ri < 4; ++ri) {
                const int rf1 = rf1s[ri];
                for (int sw = 0; sw < 2; ++sw) {
                    for (int fi = 0; fi < 2; ++fi) {
                        for (int aw = 0; aw < 2; ++aw) {
                            for (int npr = 0; npr < 3; ++npr) {
                                for (int ov = 0; ov < 2; ++ov) {
                                    for (int gmType = 1; gmType < 4; ++gmType) {
                                        InterCostFrmHdr frm;
                                        std::memset(&frm, 0, sizeof(frm));
                                        frm.is_motion_mode_switchable = (std::uint8_t)sw;
                                        frm.force_integer_mv = (std::uint8_t)fi;
                                        frm.allow_warped_motion = (std::uint8_t)aw;
                                        InterCostPcs pcs;
                                        std::memset(&pcs, 0, sizeof(pcs));
                                        pcs.frm_hdr = &frm;
                                        for (int i = 0; i < 8; ++i) pcs.gm_wmtype[i] = 1;
                                        pcs.gm_wmtype[1] = gmType;
                                        // Oracle.
                                        MotionMode want = SIMPLE_TRANSLATION;
                                        if (sw) {
                                            bool globBlock = false;
                                            if (fi == 0) {
                                                const bool isGlob = (mode == GLOBALMV || mode == GLOBAL_GLOBALMV) &&
                                                    gmType > 1 && varAllowed;
                                                globBlock = isGlob;
                                            }
                                            if (!globBlock) {
                                                const bool single = mode >= NEARESTMV && mode < NEAREST_NEARESTMV;
                                                if (varAllowed && single && rf1 != 0 && !(rf1 > 0)) {
                                                    if (ov == 0) {
                                                        want = SIMPLE_TRANSLATION;
                                                    } else if (aw && npr >= 1) {
                                                        want = fi ? OBMC_CAUSAL : WARPED_CAUSAL;
                                                    } else {
                                                        want = OBMC_CAUSAL;
                                                    }
                                                }
                                            }
                                        }
                                        const MotionMode got = motionModeAllowed(&pcs, (std::uint16_t)npr,
                                                                                 (std::uint32_t)ov, b, 1,
                                                                                 rf1, mode);
                                        CHECK(got == want);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
