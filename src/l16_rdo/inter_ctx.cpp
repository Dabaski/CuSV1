// l16_rdo P2-7a - the inter-reference prediction-context family (see
// inter_ctx.h for the span map and the carrier design). Bodies verbatim from
// the pinned SVT-AV1 reference over the InterBlockMi/InterCtxXd carriers.
#include "inter_ctx.h"

#include <cassert>
#include <cstdlib>
#include <cstring>

namespace l16_rdo {

// ---------------------------------------------------------------------------
// Predicate helpers.
// ---------------------------------------------------------------------------

// IS_BACKWARD_REF_FRAME (inter_prediction.h:250-251).
bool isBackwardRefFrame(std::int32_t rf) {
    return rf >= kBwdrefFrame && rf <= kAltrefFrame;
}

// has_second_ref (block_structures.h:106-111; CONFIG_ENABLE_INTER_COMPOUND=1).
bool hasSecondRef(const InterBlockMi* mi) {
    return mi->refFrame[1] > INTRA_FRAME;
}

// has_uni_comp_refs (block_structures.h:113-116).
bool hasUniCompRefs(const InterBlockMi* mi) {
    return hasSecondRef(mi) && (!((mi->refFrame[0] >= kBwdrefFrame) ^ (mi->refFrame[1] >= kBwdrefFrame)));
}

// is_inter_block (block_structures.h:124-126 + is_intrabc_block :118-122;
// CONFIG_ENABLE_INTRA_BC=1).
bool isInterBlock(const InterBlockMi* mi) {
    return (mi->useIntrabc != 0) || mi->refFrame[0] > INTRA_FRAME;
}

// av1_extract_interp_filter (filter.h:60-62).
std::int32_t av1ExtractInterpFilter(std::uint32_t filters, int xFilter) {
    return (std::int32_t)((filters >> (xFilter ? 16 : 0)) & 0xffff);
}

// svt_aom_is_masked_compound_type (inter_prediction.c:37-39).
bool isMaskedCompoundType(std::int32_t type) {
    return type == COMPOUND_WEDGE_L16 || type == COMPOUND_DIFFWTD_L16;
}

// is_interinter_compound_used (inter_prediction.h:259-272).
bool isInterinterCompoundUsed(std::int32_t type, BlockSize bsize) {
    const bool compAllowed = isCompRefAllowed(bsize) != 0;
    switch (type) {
    case COMPOUND_AVERAGE_L16:
    case COMPOUND_DISTWTD_L16:
    case COMPOUND_DIFFWTD_L16:
        return compAllowed;
    case COMPOUND_WEDGE_L16:
        return compAllowed && wedgeParamsBits[bsize] > 0;
    default:
        return false;
    }
}

// is_any_masked_compound_used (inter_prediction.h:274-287).
bool isAnyMaskedCompoundUsed(BlockSize bsize) {
    if (!isCompRefAllowed(bsize)) {
        return false;
    }
    for (std::int32_t i = 0; i < COMPOUND_TYPES_L16; ++i) {
        if (isMaskedCompoundType(i) && isInterinterCompoundUsed(i, bsize)) {
            return true;
        }
    }
    return false;
}

// svt_aom_is_interintra_wedge_used (inter_prediction.c:2026-2028).
bool isInterintraWedgeUsed(BlockSize bsize) {
    return wedgeParamsBits[bsize] > 0;
}

// svt_aom_mode_context_analyzer (inter_prediction.c:2576-2592).
std::int16_t modeContextAnalyzer(std::int16_t modeContext, const MvReferenceFrame* rf) {
    static const unsigned compoundModeCtxMap[3][5] = {
        {0, 1, 1, 1, 1},
        {1, 2, 3, 4, 4},
        {4, 4, 5, 6, 7},
    };
    if (rf[1] <= INTRA_FRAME_MV) {
        return modeContext;
    }
    const unsigned newmvCtx = (unsigned)(modeContext & kNewmvCtxMask);
    const unsigned refmvCtx = (unsigned)((modeContext >> kRefmvOffset) & kRefmvCtxMask);
    const unsigned newmvIdx = newmvCtx < 4 ? newmvCtx : 4;  // AOMMIN(newmv_ctx, COMP_NEWMV_CTXS - 1)
    const unsigned compCtx = compoundModeCtxMap[refmvCtx >> 1][newmvIdx];
    return (std::int16_t)compCtx;
}

// have_nearmv_in_inter_mode (inter_prediction.h:390-392).
bool haveNearmvInInterMode(PredictionMode mode) {
    return mode == NEARMV || mode == NEAR_NEARMV || mode == NEAR_NEWMV || mode == NEW_NEARMV;
}

// NOTE: svt_aom_have_newmv_in_inter_mode is the landed md_slices.h twin
// (haveNewmvInInterMode, md_slices.cpp:602); not duplicated here.

// ---------------------------------------------------------------------------
// Context functions.
// ---------------------------------------------------------------------------

// svt_aom_get_relative_dist_enc (inter_prediction.c:276-285).
std::int32_t getRelativeDistEnc(const InterOrderHintInfo* oh, int refHint, int orderHint) {
    int diff, m;
    if (!oh->enableOrderHint) {
        return 0;
    }
    diff = refHint - orderHint;
    m = 1 << (oh->orderHintBits - 1);
    diff = (diff & (m - 1)) - (diff & m);
    return diff;
}

// svt_aom_get_comp_index_context_enc (entropy_coding.c:52-78).
std::int32_t getCompIndexContextEnc(const InterCtxXd* xd, int curFrameIndex, int bckFrameIndex,
                                    int fwdFrameIndex, const InterOrderHintInfo* oh) {
    const int fwd = std::abs(getRelativeDistEnc(oh, fwdFrameIndex, curFrameIndex));
    const int bck = std::abs(getRelativeDistEnc(oh, curFrameIndex, bckFrameIndex));

    const InterBlockMi* const above_mi = xd->above_mbmi;
    const InterBlockMi* const left_mi = xd->left_mbmi;
    const int offset = fwd == bck;
    int above_ctx = 0, left_ctx = 0;

    if (above_mi) {
        if (hasSecondRef(above_mi)) {
            above_ctx = above_mi->compoundIdx;
        } else if (above_mi->refFrame[0] == kAltrefFrame) {
            above_ctx = 1;
        }
    }

    if (left_mi) {
        if (hasSecondRef(left_mi)) {
            left_ctx = left_mi->compoundIdx;
        } else if (left_mi->refFrame[0] == kAltrefFrame) {
            left_ctx = 1;
        }
    }
    return above_ctx + left_ctx + 3 * offset;
}

// svt_aom_get_comp_group_idx_context_enc (entropy_coding.c:80-99).
std::int32_t getCompGroupIdxContextEnc(const InterCtxXd* xd) {
    const InterBlockMi* const above_mi = xd->above_mbmi;
    const InterBlockMi* const left_mi = xd->left_mbmi;
    int above_ctx = 0, left_ctx = 0;
    if (above_mi) {
        if (hasSecondRef(above_mi)) {
            above_ctx = above_mi->compGroupIdx;
        } else if (above_mi->refFrame[0] == kAltrefFrame) {
            above_ctx = 3;
        }
    }
    if (left_mi) {
        if (hasSecondRef(left_mi)) {
            left_ctx = left_mi->compGroupIdx;
        } else if (left_mi->refFrame[0] == kAltrefFrame) {
            left_ctx = 3;
        }
    }
    return above_ctx + left_ctx > 5 ? 5 : above_ctx + left_ctx;  // AOMMIN(5, ...)
}

// svt_aom_get_ref_filter_type (entropy_coding.c:1522-1527).
std::int32_t getRefFilterType(const InterBlockMi* refMbmi, int dir, std::int32_t refFrame) {
    return ((refMbmi->refFrame[0] == refFrame || refMbmi->refFrame[1] == refFrame)
                ? av1ExtractInterpFilter(refMbmi->interpFilters, dir & 0x01)
                : SWITCHABLE_FILTERS);
}

// svt_aom_get_pred_context_switchable_interp (entropy_coding.c:1530-1573).
std::int32_t getPredContextSwitchableInterp(std::int32_t rf0, std::int32_t rf1, const InterCtxXd* xd, int dir) {
    const std::int32_t ctx_offset = (rf1 > INTRA_FRAME) * kInterFilterCompOffset;
    const std::int32_t ref_frame = rf0;

    int filter_type_ctx = ctx_offset + (dir & 0x01) * kInterFilterDirOffset;
    int left_type = SWITCHABLE_FILTERS;
    int above_type = SWITCHABLE_FILTERS;

    if (xd->leftAvailable) {
        left_type = getRefFilterType(xd->mi[-1], dir, ref_frame);
    }

    if (xd->upAvailable) {
        above_type = getRefFilterType(xd->mi[-xd->miStride], dir, ref_frame);
    }

    if (left_type == above_type) {
        filter_type_ctx += left_type;
    } else if (left_type == SWITCHABLE_FILTERS) {
        filter_type_ctx += above_type;
    } else if (above_type == SWITCHABLE_FILTERS) {
        filter_type_ctx += left_type;
    } else {
        filter_type_ctx += SWITCHABLE_FILTERS;
    }
    return filter_type_ctx;
}

// svt_aom_get_comp_reference_type_context_new (entropy_coding.c:1701-1770).
std::int32_t getCompReferenceTypeContext(const InterCtxXd* xd) {
    int pred_context;
    const InterBlockMi* const above_mbmi = xd->above_mbmi;
    const InterBlockMi* const left_mbmi = xd->left_mbmi;
    const int above_in_image = xd->upAvailable;
    const int left_in_image = xd->leftAvailable;

    if (above_in_image && left_in_image) {  // both edges available
        const int above_intra = !isInterBlock(above_mbmi);
        const int left_intra = !isInterBlock(left_mbmi);

        if (above_intra && left_intra) {  // intra/intra
            pred_context = 2;
        } else if (above_intra || left_intra) {  // intra/inter
            const InterBlockMi* inter_mbmi = above_intra ? left_mbmi : above_mbmi;

            if (!hasSecondRef(inter_mbmi)) {  // single pred
                pred_context = 2;
            } else {  // comp pred
                pred_context = 1 + 2 * (hasUniCompRefs(inter_mbmi) ? 1 : 0);
            }
        } else {  // inter/inter
            const int a_sg = !hasSecondRef(above_mbmi);
            const int l_sg = !hasSecondRef(left_mbmi);
            const std::int32_t frfa = above_mbmi->refFrame[0];
            const std::int32_t frfl = left_mbmi->refFrame[0];

            if (a_sg && l_sg) {  // single/single
                pred_context = 1 + 2 * (!(isBackwardRefFrame(frfa) ^ isBackwardRefFrame(frfl)));
            } else if (l_sg || a_sg) {  // single/comp
                const int uni_rfc = a_sg ? (hasUniCompRefs(left_mbmi) ? 1 : 0)
                                         : (hasUniCompRefs(above_mbmi) ? 1 : 0);

                if (!uni_rfc) {  // comp bidir
                    pred_context = 1;
                } else {  // comp unidir
                    pred_context = 3 + (!(isBackwardRefFrame(frfa) ^ isBackwardRefFrame(frfl)));
                }
            } else {  // comp/comp
                const int a_uni_rfc = hasUniCompRefs(above_mbmi) ? 1 : 0;
                const int l_uni_rfc = hasUniCompRefs(left_mbmi) ? 1 : 0;

                if (!a_uni_rfc && !l_uni_rfc) {  // bidir/bidir
                    pred_context = 0;
                } else if (!a_uni_rfc || !l_uni_rfc) {  // unidir/bidir
                    pred_context = 2;
                } else {  // unidir/unidir
                    pred_context = 3 + (!((frfa == kBwdrefFrame) ^ (frfl == kBwdrefFrame)));
                }
            }
        }
    } else if (above_in_image || left_in_image) {  // one edge available
        const InterBlockMi* edge_mbmi = above_in_image ? above_mbmi : left_mbmi;

        if (!isInterBlock(edge_mbmi)) {  // intra
            pred_context = 2;
        } else {  // inter
            if (!hasSecondRef(edge_mbmi)) {  // single pred
                pred_context = 2;
            } else {  // comp pred
                pred_context = 4 * (hasUniCompRefs(edge_mbmi) ? 1 : 0);
            }
        }
    } else {  // no edges available
        pred_context = 2;
    }
    return pred_context;
}

// svt_av1_get_pred_context_uni_comp_ref_p (entropy_coding.c:1780-1793).
std::int32_t getPredContextUniCompRefP(const InterCtxXd* xd) {
    const std::uint8_t* const ref_counts = &xd->neighborsRefCounts[0];

    // Count of forward references (L, L2, L3, or G)
    const int frf_count = ref_counts[kLastFrame] + ref_counts[kLast2Frame] + ref_counts[kLast3Frame] +
        ref_counts[kGoldenFrame];
    // Count of backward references (b or A)
    const int brf_count = ref_counts[kBwdrefFrame] + ref_counts[kAltref2Frame] + ref_counts[kAltrefFrame];

    return (frf_count == brf_count) ? 1 : ((frf_count < brf_count) ? 0 : 2);
}

// svt_av1_get_pred_context_uni_comp_ref_p1 (entropy_coding.c:1803-1815).
std::int32_t getPredContextUniCompRefP1(const InterCtxXd* xd) {
    const std::uint8_t* const ref_counts = &xd->neighborsRefCounts[0];

    // Count of LAST2
    const int last2_count = ref_counts[kLast2Frame];
    // Count of LAST3 or GOLDEN
    const int last3_or_gld_count = ref_counts[kLast3Frame] + ref_counts[kGoldenFrame];

    return (last2_count == last3_or_gld_count) ? 1 : ((last2_count < last3_or_gld_count) ? 0 : 2);
}

// svt_av1_get_pred_context_uni_comp_ref_p2 (entropy_coding.c:1825-1837).
std::int32_t getPredContextUniCompRefP2(const InterCtxXd* xd) {
    const std::uint8_t* const ref_counts = &xd->neighborsRefCounts[0];

    // Count of LAST3
    const int last3_count = ref_counts[kLast3Frame];
    // Count of GOLDEN
    const int gld_count = ref_counts[kGoldenFrame];

    return (last3_count == gld_count) ? 1 : ((last3_count < gld_count) ? 0 : 2);
}

// svt_aom_get_reference_mode_context_new (entropy_coding.c:1839-1881).
std::int32_t getReferenceModeContext(const InterCtxXd* xd) {
    int ctx;
    const InterBlockMi* const above_mbmi = xd->above_mbmi;
    const InterBlockMi* const left_mbmi = xd->left_mbmi;
    const int has_above = xd->upAvailable;
    const int has_left = xd->leftAvailable;

    if (has_above && has_left) {  // both edges available
        if (!hasSecondRef(above_mbmi) && !hasSecondRef(left_mbmi)) {
            // neither edge uses comp pred (0/1)
            ctx = isBackwardRefFrame(above_mbmi->refFrame[0]) ^ isBackwardRefFrame(left_mbmi->refFrame[0]);
        } else if (!hasSecondRef(above_mbmi)) {
            // one of two edges uses comp pred (2/3)
            ctx = 2 + (isBackwardRefFrame(above_mbmi->refFrame[0]) || !isInterBlock(above_mbmi));
        } else if (!hasSecondRef(left_mbmi)) {
            // one of two edges uses comp pred (2/3)
            ctx = 2 + (isBackwardRefFrame(left_mbmi->refFrame[0]) || !isInterBlock(left_mbmi));
        } else {  // both edges use comp pred (4)
            ctx = 4;
        }
    } else if (has_above || has_left) {  // one edge available
        const InterBlockMi* edge_mbmi = has_above ? above_mbmi : left_mbmi;

        if (!hasSecondRef(edge_mbmi)) {
            // edge does not use comp pred (0/1)
            ctx = isBackwardRefFrame(edge_mbmi->refFrame[0]) ? 1 : 0;
        } else {
            // edge uses comp pred (3)
            ctx = 3;
        }
    } else {  // no edges available (1)
        ctx = 1;
    }
    return ctx;
}

// svt_aom_collect_neighbors_ref_counts_new (entropy_coding.c:1883-1908).
void collectNeighborsRefCounts(InterCtxXd* xd) {
    std::memset(xd->neighborsRefCounts, 0, sizeof(xd->neighborsRefCounts));

    std::uint8_t* const ref_counts = xd->neighborsRefCounts;

    const InterBlockMi* const above_mbmi = xd->above_mbmi;
    const InterBlockMi* const left_mbmi = xd->left_mbmi;
    const int above_in_image = xd->upAvailable;
    const int left_in_image = xd->leftAvailable;

    // Above neighbor
    if (above_in_image && isInterBlock(above_mbmi)) {
        ref_counts[above_mbmi->refFrame[0]]++;
        if (hasSecondRef(above_mbmi)) {
            ref_counts[above_mbmi->refFrame[1]]++;
        }
    }

    // Left neighbor
    if (left_in_image && isInterBlock(left_mbmi)) {
        ref_counts[left_mbmi->refFrame[0]]++;
        if (hasSecondRef(left_mbmi)) {
            ref_counts[left_mbmi->refFrame[1]]++;
        }
    }
}

// P3-3: intra_mode_context (common_utils.c:134-148, verbatim; the l16 twin
// of entropy::intraModeContext).
const std::uint8_t intraModeContext[INTRA_MODES] = {
    0, 1, 2, 3, 4, 4, 4, 4, 3, 0, 1, 2, 0,
};

// av1_get_skip_context (entropy_coding.c:983-990, verbatim over the carrier).
std::int32_t getSkipContext(const InterCtxXd* xd) {
    const InterBlockMi* const above_mi = xd->above_mbmi;
    const InterBlockMi* const left_mi = xd->left_mbmi;
    const std::uint8_t above_skip = above_mi ? above_mi->skip : 0;
    const std::uint8_t left_skip = left_mi ? left_mi->skip : 0;
    return static_cast<std::int32_t>(above_skip + left_skip);
}

// av1_get_skip_mode_context (entropy_coding.c:1097-1104, verbatim).
std::int32_t getSkipModeContext(const InterCtxXd* xd) {
    const InterBlockMi* const above_mi = xd->above_mbmi;
    const InterBlockMi* const left_mi = xd->left_mbmi;
    const int above_skip_mode = above_mi ? above_mi->skipMode : 0;
    const int left_skip_mode = left_mi ? left_mi->skipMode : 0;
    return above_skip_mode + left_skip_mode;
}

// svt_av1_get_intra_inter_context (entropy_coding.c:1126-1143, verbatim).
std::int32_t getIntraInterContext(const InterCtxXd* xd) {
    const InterBlockMi* const above_mbmi = xd->above_mbmi;
    const InterBlockMi* const left_mbmi = xd->left_mbmi;
    const int has_above = xd->upAvailable;
    const int has_left = xd->leftAvailable;
    if (has_above && has_left) {  // both edges available
        const int above_intra = !isInterBlock(above_mbmi);
        const int left_intra = !isInterBlock(left_mbmi);
        return left_intra && above_intra ? 3 : left_intra || above_intra;
    } else if (has_above || has_left) {  // one edge available
        return 2 * !isInterBlock(has_above ? above_mbmi : left_mbmi);
    } else {
        return 0;
    }
}

// svt_aom_get_kf_y_mode_ctx (entropy_coding.c:1004-1021, verbatim). The
// availability flags and the mi[-1]/mi[-mi_stride] pointers mirror the
// reference: the neighbour MODE is read from the decided mi grid, not from
// above_mbmi/left_mbmi.
void getKfYModeCtx(const InterCtxXd* xd, std::uint8_t* aboveCtx, std::uint8_t* leftCtx) {
    PredictionMode intra_luma_left_mode = DC_PRED;
    PredictionMode intra_luma_top_mode = DC_PRED;
    if (xd->leftAvailable) {
        const InterBlockMi* const left_mi = xd->mi[-1];
        assert(!isInterBlock(left_mi) || left_mi->useIntrabc != 0);
        intra_luma_left_mode = left_mi->mode;
    }
    if (xd->upAvailable) {
        const InterBlockMi* const above_mi = xd->mi[-xd->miStride];
        assert(!isInterBlock(above_mi) || above_mi->useIntrabc != 0);
        intra_luma_top_mode = above_mi->mode;
    }
    *aboveCtx = intraModeContext[static_cast<int>(intra_luma_top_mode)];
    *leftCtx = intraModeContext[static_cast<int>(intra_luma_left_mode)];
}

// The common comp/single-ref context helpers (entropy_coding.c:1918-1991).
namespace {

// get_pred_context_ll2_or_l3gld (:1918-1931).
std::int32_t getPredContextLl2OrL3Gld(const std::uint8_t* ref_counts) {
    // Count of LAST + LAST2
    const std::int32_t last_last2_count = ref_counts[kLastFrame] + ref_counts[kLast2Frame];
    // Count of LAST3 + GOLDEN
    const std::int32_t last3_gld_count = ref_counts[kLast3Frame] + ref_counts[kGoldenFrame];

    return (last_last2_count == last3_gld_count) ? 1 : ((last_last2_count < last3_gld_count) ? 0 : 2);
}

// get_pred_context_last_or_last2 (:1934-1946).
std::int32_t getPredContextLastOrLast2(const std::uint8_t* ref_counts) {
    // Count of LAST
    const std::int32_t last_count = ref_counts[kLastFrame];
    // Count of LAST2
    const std::int32_t last2_count = ref_counts[kLast2Frame];

    return (last_count == last2_count) ? 1 : ((last_count < last2_count) ? 0 : 2);
}

// get_pred_context_last3_or_gld (:1949-1961).
std::int32_t getPredContextLast3OrGld(const std::uint8_t* ref_counts) {
    // Count of LAST3
    const std::int32_t last3_count = ref_counts[kLast3Frame];
    // Count of GOLDEN
    const std::int32_t gld_count = ref_counts[kGoldenFrame];

    return (last3_count == gld_count) ? 1 : ((last3_count < gld_count) ? 0 : 2);
}

// get_pred_context_brfarf2_or_arf (:1965-1976).
std::int32_t getPredContextBrfArf2OrArf(const std::uint8_t* ref_counts) {
    // Counts of BWDREF, ALTREF2, or ALTREF frames (b, A2, or A)
    const std::int32_t brfarf2_count = ref_counts[kBwdrefFrame] + ref_counts[kAltref2Frame];
    const std::int32_t arf_count = ref_counts[kAltrefFrame];

    return (brfarf2_count == arf_count) ? 1 : ((brfarf2_count < arf_count) ? 0 : 2);
}

// get_pred_context_brf_or_arf2 (:1979-1991).
std::int32_t getPredContextBrfOrArf2(const std::uint8_t* ref_counts) {
    // Count of BWDREF frames (b)
    const std::int32_t brf_count = ref_counts[kBwdrefFrame];
    // Count of ALTREF2 frames (A2)
    const std::int32_t arf2_count = ref_counts[kAltref2Frame];

    return (brf_count == arf2_count) ? 1 : ((brf_count < arf2_count) ? 0 : 2);
}

}  // namespace

// svt_av1_get_pred_context_comp_ref_p (:1998-2000).
std::int32_t getPredContextCompRefP(const InterCtxXd* xd) {
    return getPredContextLl2OrL3Gld(&xd->neighborsRefCounts[0]);
}

// svt_av1_get_pred_context_comp_ref_p1 (:2005-2007).
std::int32_t getPredContextCompRefP1(const InterCtxXd* xd) {
    return getPredContextLastOrLast2(&xd->neighborsRefCounts[0]);
}

// svt_av1_get_pred_context_comp_ref_p2 (:2012-2014).
std::int32_t getPredContextCompRefP2(const InterCtxXd* xd) {
    return getPredContextLast3OrGld(&xd->neighborsRefCounts[0]);
}

// svt_av1_get_pred_context_comp_bwdref_p (:2018-2020).
std::int32_t getPredContextCompBwdrefP(const InterCtxXd* xd) {
    return getPredContextBrfArf2OrArf(&xd->neighborsRefCounts[0]);
}

// svt_av1_get_pred_context_comp_bwdref_p1 (:2024-2026).
std::int32_t getPredContextCompBwdrefP1(const InterCtxXd* xd) {
    return getPredContextBrfOrArf2(&xd->neighborsRefCounts[0]);
}

// svt_av1_get_pred_context_single_ref_p1 (:2032-2045).
std::int32_t getPredContextSingleRefP1(const InterCtxXd* xd) {
    const std::uint8_t* const ref_counts = &xd->neighborsRefCounts[0];

    // Count of forward reference frames
    const std::int32_t fwd_count = ref_counts[kLastFrame] + ref_counts[kLast2Frame] + ref_counts[kLast3Frame] +
        ref_counts[kGoldenFrame];
    // Count of backward reference frames
    const std::int32_t bwd_count = ref_counts[kBwdrefFrame] + ref_counts[kAltref2Frame] + ref_counts[kAltrefFrame];

    return (fwd_count == bwd_count) ? 1 : ((fwd_count < bwd_count) ? 0 : 2);
}

// svt_av1_get_pred_context_single_ref_p2 (:2074-2076).
std::int32_t getPredContextSingleRefP2(const InterCtxXd* xd) {
    return getPredContextBrfArf2OrArf(&xd->neighborsRefCounts[0]);
}
// svt_av1_get_pred_context_single_ref_p3 (:2080-2082).
std::int32_t getPredContextSingleRefP3(const InterCtxXd* xd) {
    return getPredContextLl2OrL3Gld(&xd->neighborsRefCounts[0]);
}
// svt_av1_get_pred_context_single_ref_p4 (:2086-2088).
std::int32_t getPredContextSingleRefP4(const InterCtxXd* xd) {
    return getPredContextLastOrLast2(&xd->neighborsRefCounts[0]);
}
// svt_av1_get_pred_context_single_ref_p5 (:2092-2094).
std::int32_t getPredContextSingleRefP5(const InterCtxXd* xd) {
    return getPredContextLast3OrGld(&xd->neighborsRefCounts[0]);
}
// svt_av1_get_pred_context_single_ref_p6 (:2098-2100).
std::int32_t getPredContextSingleRefP6(const InterCtxXd* xd) {
    return getPredContextBrfOrArf2(&xd->neighborsRefCounts[0]);
}

}  // namespace l16_rdo
