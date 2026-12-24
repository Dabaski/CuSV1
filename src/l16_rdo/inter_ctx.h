// l16_rdo P2-7a - the inter-reference prediction-context family.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c
// :52-:99 (comp index / comp group idx contexts), :1522-:1573 (switchable
// interp context), :1701-:1770 (comp reference type context), :1780-:1837
// (uni comp ref contexts), :1839-:1908 (reference-mode context + neighbor
// ref counts), :1918-:2100 (common comp / single ref context helpers).
// Plus the predicate helpers the inter fast cost shares: inter_prediction.h
// :250-:287, :378-:392; block_structures.h :106-:126; inter_prediction.c
// :37-:39, :2026-:2028, :2576-:2592; definitions.h :1603-:1612.
//
// Module boundary (the l7-l13 duplication precedent): l16_rdo cannot link
// av1_entropy / av1_inter, so the l7 twins (entropy::getCompIndexContextEnc
// etc.) are duplicated here over l16's own carriers; the arithmetic is
// verbatim. The golden oracle is the compiled-SVT G2 section 10 rows
// (tools/golden_gen/main_rdo.c emit_inter_ctx over svt_rdo_gen.c).
//
// Carrier shape: InterBlockMi mirrors the BlockModeInfo fields the context
// family and the fast cost read (reference field names); InterCtxXd mirrors
// the MacroBlockD neighbor surface exactly as the reference reads it, so
// xd->mi[-1] is the left block and xd->mi[-mi_stride] the above block.
#pragma once

#include <cstdint>

#include "md_slices2.h"  // Mv, MvReferenceFrame, ReferenceMode, md_slices helpers
#include "rate_est.h"    // BlockSize, PredictionMode, rate constants

namespace l16_rdo {

// ---------------------------------------------------------------------------
// Constants (verbatim values, each cited).
// ---------------------------------------------------------------------------

// InterpFilter (definitions.h:818-827). SWITCHABLE_FILTERS = 3 is defined in
// rate_est.h; the switchable-interp context offsets are filter.h:77-78.
enum InterpFilterL16 {
    EIGHTTAP_REGULAR_L16 = 0,
    EIGHTTAP_SMOOTH_L16 = 1,
    MULTITAP_SHARP_L16 = 2,
    BILINEAR_L16 = 3,
};
constexpr std::int32_t kSwitchableFilterL16 = SWITCHABLE_FILTERS + 1;  // 4
constexpr std::int32_t kInterFilterCompOffset = SWITCHABLE_FILTERS + 1;  // 4
constexpr std::int32_t kInterFilterDirOffset = (SWITCHABLE_FILTERS + 1) * 2;  // 8

// CompReferenceType (definitions.h:1105-1109, verbatim order).
enum CompReferenceTypeL16 { UNIDIR_COMP_REFERENCE_L16 = 0, BIDIR_COMP_REFERENCE_L16 = 1 };

// CompoundTypeL16 (definitions.h:1238-1245, verbatim order; MASKED_COMPOUND_TYPES
// = 2, COMPOUND_TYPES = 4).
enum CompoundTypeL16 {
    COMPOUND_AVERAGE_L16 = 0,
    COMPOUND_DISTWTD_L16 = 1,
    COMPOUND_WEDGE_L16 = 2,
    COMPOUND_DIFFWTD_L16 = 3,
    COMPOUND_TYPES_L16 = 4,
};

// Mode-context bit packing (definitions.h:1319-1326, verbatim values):
// GLOBALMV_OFFSET 3, REFMV_OFFSET 4, NEWMV_CTX_MASK 7, GLOBALMV_CTX_MASK 1,
// REFMV_CTX_MASK 15.
constexpr std::int32_t kGlobalMvOffset = 3;
constexpr std::int32_t kRefmvOffset = 4;
constexpr std::int32_t kNewmvCtxMask = 7;
constexpr std::int32_t kGlobalMvCtxMask = 1;
constexpr std::int32_t kRefmvCtxMask = 15;

// The reference-frame slots (definitions.h:1357-1386): the _MV constants in
// md_slices2.h carry the same values; INTRA_FRAME = 0 is the rate_est.h macro.
constexpr std::int32_t kNoneFrame = -1;
constexpr std::int32_t kLastFrame = 1;
constexpr std::int32_t kLast2Frame = 2;
constexpr std::int32_t kLast3Frame = 3;
constexpr std::int32_t kGoldenFrame = 4;
constexpr std::int32_t kBwdrefFrame = 5;
constexpr std::int32_t kAltref2Frame = 6;
constexpr std::int32_t kAltrefFrame = 7;

// ---------------------------------------------------------------------------
// Carriers.
// ---------------------------------------------------------------------------

// InterInterCompoundData (definitions.h:1277-1293), the consumed fields.
struct InterInterCompoundDataL16 {
    std::int32_t type;         // CompoundType
    std::int32_t wedge_index;
    std::int32_t mask_type;
};

// InterBlockMi - the BlockModeInfo surface (block_structures.h:36-95) the
// context family and the inter fast cost read. Reference field names; the
// bit flags are plain 0/1 uint8_t.
struct InterBlockMi {
    PredictionMode mode;
    Mv mv[2];
    MvReferenceFrame refFrame[2];
    std::uint32_t interpFilters;
    InterInterCompoundDataL16 interinter_comp;
    MotionMode motion_mode;
    std::uint8_t numProjRef;
    std::int32_t interintraMode;      // InterIntraMode
    std::int8_t interintraWedgeIndex;
    std::uint8_t isInterintraUsed;
    std::uint8_t useWedgeInterintra;
    std::uint8_t compGroupIdx;
    std::uint8_t compoundIdx;
    std::uint8_t skip;
    std::uint8_t skipMode;
    std::uint8_t useIntrabc;
};

// InterSeqHeader - the SeqHeader surface the context / fast cost read
// (av1_structs.h:79-96, :215, :220, :231, :234).
struct InterOrderHintInfo {
    std::uint8_t enableOrderHint;
    std::uint8_t enableJntComp;
    std::uint8_t enableRefFrameMvs;
    std::uint8_t orderHintBits;
};
struct InterSeqHeader {
    InterOrderHintInfo orderHintInfo;
    std::uint8_t enableInterintraCompound;
    std::uint8_t enableMaskedCompound;
    std::uint8_t enableDualFilter;
    // P3-7c: filter_intra_level (seq_header.filter_intra_level) - read by
    // sum_intra_stats (the FI gate).
    std::uint8_t filterIntraLevel;
};

// InterCtxXd - the MacroBlockD surface (coding_unit.h:81-111): mi points at
// the current entry of a pointer array with a border (mi[-1] = left,
// mi[-mi_stride] = above, mi[0] = current); above_mbmi/left_mbmi are NULL
// when the edge is unavailable.
struct InterCtxXd {
    const InterBlockMi* const* mi;
    std::int32_t miStride;
    const InterBlockMi* above_mbmi;
    const InterBlockMi* left_mbmi;
    std::int32_t upAvailable;
    std::int32_t leftAvailable;
    std::uint8_t neighborsRefCounts[TOTAL_REFS_PER_FRAME_MV];
    // P2-7b: MacroBlockD.ref_mv_count (coding_unit.h:85), the per-ref-type
    // reference-MV stack count the fast cost's DRL loop bounds read.
    std::uint8_t refMvCount[MODE_CTX_REF_FRAMES_MV];
    // P3-7c: the above/left palette-mode-info surface (mbmi->palette_mode_info
    // .palette_size) - the palette-mode ctx the sum_intra_stats palette arm
    // derives. 0 when the edge is unavailable or does not use palette.
    std::uint8_t paletteSizeAbove;
    std::uint8_t paletteSizeLeft;
};

// ---------------------------------------------------------------------------
// Predicate helpers shared with the fast cost (inter_prediction.h /
// block_structures.h / inter_prediction.c / definitions.h spans above).
// ---------------------------------------------------------------------------

// IS_BACKWARD_REF_FRAME (inter_prediction.h:250-251).
bool isBackwardRefFrame(std::int32_t rf);
// has_second_ref / has_uni_comp_refs / is_inter_block (block_structures.h
// :106-:126; CONFIG_ENABLE_INTER_COMPOUND and CONFIG_ENABLE_INTRA_BC are
// live = 1 in the pinned build).
bool hasSecondRef(const InterBlockMi* mi);
bool hasUniCompRefs(const InterBlockMi* mi);
bool isInterBlock(const InterBlockMi* mi);
// av1_extract_interp_filter (filter.h:60-62).
std::int32_t av1ExtractInterpFilter(std::uint32_t filters, int xFilter);
// svt_aom_is_masked_compound_type (inter_prediction.c:37-39).
bool isMaskedCompoundType(std::int32_t type);
// is_interinter_compound_used / is_any_masked_compound_used
// (inter_prediction.h:259-287).
bool isInterinterCompoundUsed(std::int32_t type, BlockSize bsize);
bool isAnyMaskedCompoundUsed(BlockSize bsize);
// svt_aom_is_interintra_wedge_used (inter_prediction.c:2026-2028).
bool isInterintraWedgeUsed(BlockSize bsize);
// svt_aom_mode_context_analyzer (inter_prediction.c:2576-2592).
std::int16_t modeContextAnalyzer(std::int16_t modeContext, const MvReferenceFrame* rf);
// have_nearmv_in_inter_mode (inter_prediction.h:390-392).
bool haveNearmvInInterMode(PredictionMode mode);

// ---------------------------------------------------------------------------
// Context functions (entropy_coding.c, in the task's order).
// ---------------------------------------------------------------------------

// svt_aom_get_relative_dist_enc (inter_prediction.c:276-285).
std::int32_t getRelativeDistEnc(const InterOrderHintInfo* oh, int refHint, int orderHint);

// svt_aom_get_comp_index_context_enc (:52-78). The pcs wall threads as the
// seq-header order-hint block (the reference reads pcs->scs->seq_header).
std::int32_t getCompIndexContextEnc(const InterCtxXd* xd, int curFrameIndex, int bckFrameIndex,
                                    int fwdFrameIndex, const InterOrderHintInfo* oh);

// svt_aom_get_comp_group_idx_context_enc (:80-99).
std::int32_t getCompGroupIdxContextEnc(const InterCtxXd* xd);

// svt_aom_get_ref_filter_type (:1522-1527).
std::int32_t getRefFilterType(const InterBlockMi* refMbmi, int dir, std::int32_t refFrame);

// svt_aom_get_pred_context_switchable_interp (:1530-1573).
std::int32_t getPredContextSwitchableInterp(std::int32_t rf0, std::int32_t rf1, const InterCtxXd* xd, int dir);

// svt_aom_get_comp_reference_type_context_new (:1701-1770).
std::int32_t getCompReferenceTypeContext(const InterCtxXd* xd);

// svt_av1_get_pred_context_uni_comp_ref_p / _p1 / _p2 (:1780-1837).
std::int32_t getPredContextUniCompRefP(const InterCtxXd* xd);
std::int32_t getPredContextUniCompRefP1(const InterCtxXd* xd);
std::int32_t getPredContextUniCompRefP2(const InterCtxXd* xd);

// svt_aom_get_reference_mode_context_new (:1839-1881).
std::int32_t getReferenceModeContext(const InterCtxXd* xd);

// svt_aom_collect_neighbors_ref_counts_new (:1883-1908).
void collectNeighborsRefCounts(InterCtxXd* xd);

// P3-3: the coding-loop mode-context getters (entropy_coding.c:983-1137).
// intra_mode_context (common_utils.c:134-148) is duplicated here verbatim
// (l16_rdo cannot link l7_entropy's entropy::intraModeContext).
extern const std::uint8_t intraModeContext[INTRA_MODES];
// av1_get_skip_context (entropy_coding.c:983-990): neighbour pointers may be
// null; availability flags are deliberately NOT consulted.
std::int32_t getSkipContext(const InterCtxXd* xd);
// av1_get_skip_mode_context (entropy_coding.c:1097-1104).
std::int32_t getSkipModeContext(const InterCtxXd* xd);
// svt_av1_get_intra_inter_context (entropy_coding.c:1126-1143).
std::int32_t getIntraInterContext(const InterCtxXd* xd);
// svt_aom_get_kf_y_mode_ctx (entropy_coding.c:1004-1021): reads the DECIDED
// neighbour modes at xd->mi[-1] / xd->mi[-xd->mi_stride], not above/left_mbmi.
void getKfYModeCtx(const InterCtxXd* xd, std::uint8_t* aboveCtx, std::uint8_t* leftCtx);

// The comp-ref wrappers (:1998-2026).
std::int32_t getPredContextCompRefP(const InterCtxXd* xd);
std::int32_t getPredContextCompRefP1(const InterCtxXd* xd);
std::int32_t getPredContextCompRefP2(const InterCtxXd* xd);
std::int32_t getPredContextCompBwdrefP(const InterCtxXd* xd);
std::int32_t getPredContextCompBwdrefP1(const InterCtxXd* xd);

// The single-ref contexts (:2032-2045, :2074-2100).
std::int32_t getPredContextSingleRefP1(const InterCtxXd* xd);
std::int32_t getPredContextSingleRefP2(const InterCtxXd* xd);
std::int32_t getPredContextSingleRefP3(const InterCtxXd* xd);
std::int32_t getPredContextSingleRefP4(const InterCtxXd* xd);
std::int32_t getPredContextSingleRefP5(const InterCtxXd* xd);
std::int32_t getPredContextSingleRefP6(const InterCtxXd* xd);

}  // namespace l16_rdo
