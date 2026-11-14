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
#pragma once

#include <cstdint>

#include "md_slices2.h"  // the A4M carriers (Mv, InterInjectedCandidate, ...)
#include "md_slices.h"   // the MD1 carriers (RefPruningCtrls, RefFilteringRes, ...)

namespace l16_rdo {

// INTER_COMP_GROUP (md_process.h:65-80): the 11th enumerator; spelled here
// because the landed md_slices.h define owns TOT_INTER_GROUP only.
constexpr std::uint8_t kInterCompGroupInj = 10;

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

}  // namespace l16_rdo
