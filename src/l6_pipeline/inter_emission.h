// l6_pipeline inter-emission seam (M1-a4b).
//
// The forced single-leaf inter symbol block is emitted through the landed l7
// inter writers (entropy::writePartition / writeSkip / writeIsInter /
// writeRefFrames / writeInterMode), so the port has ONE implementation of the
// inter symbol surface. It lives in inter_emission.cpp, the ONLY l6 TU that
// includes l7's inter_symbols.h: l16_rdo's rate_est.h (pulled by rdlite.h and
// coding_loop_driver.h) defines SWITCHABLE_FILTERS / SWITCHABLE_FILTER_CONTEXTS
// macros that collide with l7's InterpFilter enum, so a TU that includes both
// headers cannot compile. This header therefore includes only entropy.h.
#pragma once

#include <entropy.h>
#include <cstdint>
#include <vector>

namespace pipeline {

// P4-6 F1: carried inter-CDF state for low-delay P (primary_ref_frame = 0,
// refresh_frame_context = BACKWARD). The reference FRAME_CONTEXT is saved
// with reset symbol counters (packetization_process.c:764) and reloaded by
// the next frame whose primary_ref selects that slot (ec_process.c:104-111).
// The inter families (InterFc) live in inter_emission.cpp's running grid
// state; these entry points reset it for a KEY_FRAME boundary (default CDFs,
// counters 0), load the saved state at the start of a carry frame, and save
// the adapted state with counters reset at the end of a carry frame.
void interCdfResetForKeyFrame();
// keepCdfState = 1 loads the saved state into the next grid reset; 0 resets
// the running InterFc to the default CDFs (the pre-F1 primary_ref NONE /
// refresh DISABLED shape).
void interCdfBeginFrame(int keepCdfState);
void interCdfEndCarryFrame();
// Multi-tile low-delay carry: snapshot/restore the saved InterFc so every tile
// starts from the same reference context and tile 0's final state is kept.
std::vector<std::uint8_t> interCdfSnapshot();
void interCdfRestore(const std::vector<std::uint8_t>& in);

// M1-a4b: emit the forced 64x64-leaf inter MODE symbol block in decoder read
// order (aom decodemv.c:1512-1555; SVT entropy_coding.c:5114-5403):
//   [partition NONE at the 64x64 root]         writePartition, fresh ctx
//   [skip = 0, ctx 0]                          writeSkip
//   [is_inter = 1, ctx 0]                      writeIsInter (no neighbors)
//   [single ref LAST: p1/p3/p4 = 0,0,0 ctx 1]  writeRefFrames (SINGLE_REFERENCE)
//   [inter mode NEARESTMV, mode_ctx 0: newmv=1, zeromv=1, refmv=0]
//                                              writeInterMode
// The single-block neighbor state is all-unavailable (above_mi = left_mi =
// null, up_available = left_available = 0, zero ref counts), which is what
// makes the mode context 0 and the three single-ref contexts 1. A fresh
// default InterFc is built here: the frame is primary_ref NONE with
// refresh_frame_context DISABLED, so frame 1 starts from the default CDFs.
// The per-TU coefficient chains follow the mode block (luma, U, V); this
// function emits only the mode block. a4c6: this a4b entry is now a wrapper
// over the ONE forced-inter leaf walk shared with writeForcedInterGridLeaf
// (lumaB 64, 1x1 grid: root PARTITION_NONE; byte-identical to the a4b walk).
void writeForcedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc);

// P2-10b: the searched single 64x64 inter leaf (artifact A). Same single-leaf
// walk as the forced a4b block (root PARTITION_NONE, skip=0, is_inter=1,
// single ref LAST through the neighbor-derived contexts; mode ctx 0 and
// single-ref contexts 1/1/1 at the top-left with no neighbours), with the
// DECIDED mode / MV / DRL carried in. Symbol order per entropy_coding.c:
// 5195-5240: write_inter_mode -> write_drl_idx (called for NEWMV and the
// near modes; with the P2 cell's empty AMVP stack drl_ctx = {-1,-1}, so no
// symbol is written) -> svt_av1_encode_mv for NEWMV (mv - predmv, with
// allow_high_precision_mv = 1 for the v4 header's fractional MV).
void writeSearchedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc, int mode,
                                   std::int32_t mvx, std::int32_t mvy, std::int32_t predMvx,
                                   std::int32_t predMvy, std::uint8_t drlIndex,
                                   std::uint8_t allowHighPrecisionMv, int skip = 0,
                                   int interpolationFilter = 0,
                                   std::uint32_t interpFilters = 0,
                                   const int* gmWmtype = nullptr);
// P4-12u: switchable interpolation filters on the single 64x64 searched leaf.
// When interpolationFilter is SWITCHABLE (4) the per-leaf write_mb_interp_filter
// symbol is emitted at the reference position after the mode/MV suffix (and
// before the tx-size/coefficient symbols, entropy_coding.c:1614-1631) from
// interpFilters (pack y | (x << 16), 0 = EIGHTTAP_REGULAR). gmWmtype is the
// frame-level GM model per reference slot (identity default): isInterpNeeded
// skips WARPED_CAUSAL and nontranslation GLOBALMV leaves. The defaults keep
// every pre-P4-12u caller and stream byte-identical.
// P4-3b: writeSearchedInterLeafSymbols' skip flag is honored on the carried
// path (skip = 0 default keeps the pre-P4-3b streams byte-identical).
// P4-3b: after writeSearchedInterLeafSymbols on a single 64x64 leaf under a
// TX_MODE_SELECT header, emit the block's tx-size / txfm-partition symbols on
// the same running InterFc (entropy_coding.c:5369-5379 -> code_tx_size). The
// txfm-context arrays start at NEIGHBOR_ARRAY_INVALID (0xFF) per tile, as in
// the reference ec_process reset.
void writeSearchedInterLeafTxSize(entropy::AomWriter* w, entropy::BlockSize bsize, int txDepth,
                                  int skip, int n8w, int n8h);
// P4-3b: the same TX_MODE_SELECT tx-size block for the searched 2x2 grid
// (after writeSearchedInterGridLeaf on the running InterFc; the txfm-context
// arrays are indexed at the leaf's mi origin).
void writeSearchedInterGridLeafTxSize(entropy::AomWriter* w, int leafIndex,
                                      entropy::BlockSize bsize, int txDepth, int skip);

// M1-a4c: the 2x2-of-32x32 forced-inter grid walk (docs/m1_a4c_design_2026-
// 12-17.md sec 1.3). A single-threaded per-frame state, reset on leaf 0 and
// advanced leaf-by-leaf in decode_partition Z-order (TL, TR, BL, BR). It owns
// the RUNNING state a4b's local-InterFc single-leaf helper could not carry:
//   - the running InterFc (default CDFs at leaf 0, adapted across the four
//     leaves; the single-ref and inter-mode CDFs live there),
//   - the running partition above/left context bytes (root PARTITION_SPLIT
//     at the 64x64 node on leaf 0; per-leaf PARTITION_NONE at BLOCK_32X32
//     with the leaf context derived from those bytes; update after each
//     leaf),
//   - the neighbor carriers: the l5 MbModeInfo extent-filled owner-pointer
//     grid (16x16 mi) + Av1Common + per-leaf MacroBlockD for
//     motion::amvp::computeInterModeCtxLight, and the l7 InterMbMi/InterMbD
//     carriers for collectNeighborsRefCounts / writeIsInter / writeRefFrames
//     / writeInterMode. Both carrier copies are filled from one forced
//     LeafPlan (same values: LAST, NEARESTMV, MV=(0,0), EIGHTTAP_REGULAR,
//     skip=0, skip_mode=0, SIMPLE_TRANSLATION).
// Emits, for Z-order leaf leafIndex (0..3, (by,bx) = (leafIndex/2, leafIndex%2)):
//   [root PARTITION_SPLIT at 64x64 (leaf 0 only), ctx 12]
//   [leaf PARTITION_NONE at BLOCK_32X32, ctx 8][skip=0, ctx 0]
//   [is_inter=1, ctx 0][single ref LAST: p1/p3/p4 bits 0,0,0 at the
//    neighbor-derived contexts (1 at TL; 2 at TR/BL/BR)][inter mode
//    NEARESTMV at the derived mode_ctx (0/51/51/85): newmv=1, zeromv=1,
//    refmv=0].
// The caller (pipeline.cpp encodeFrameInterQ, lumaB = 32) emits this call
// immediately before each leaf's luma/U/V coefficient chains (the bitstream
// interleaves mode and residual per leaf). The 64x64 single-leaf path stays on
// writeForcedInterLeafSymbols (a4b; bytes unchanged).
void writeForcedInterGridLeaf(entropy::AomWriter* w, entropy::EcFrameContext* fc, int leafIndex);

// P2-11b: the searched 2x2 grid leaf plan (decided by inter_decision's
// decideInterGrid2x2). Emits the same leaf walk as writeForcedInterGridLeaf
// (root SPLIT at 64x64 on leaf 0; per leaf PARTITION_NONE at 32x32, skip=0,
// is_inter=1, single ref LAST, inter mode) with the DECIDED mode / MV / DRL
// replacing the forced defaults, and adds the reference's searched suffix:
// writeDrlIdx through the AMVP-stack-derived contexts (av1_drl_ctx) and
// encodeMv(mv - predmv, allow_high_precision_mv) for NEWMV. The mode ctx and
// the single-ref contexts come from the neighbour-derived rules over the
// decoded-neighbour carriers (the same rules the decoder mirrors).
struct InterSearchedLeafPlan {
    int mode;                    // PredictionMode
    std::int16_t mvx, mvy;       // decided MV (1/8 pel)
    std::int16_t predMvx, predMvy;  // chosen candidate's pred_mv
    std::uint8_t drlIndex;
    std::uint8_t allowHighPrecisionMv;
    // P4-3b: the carried block skip flag (full-RD winner); skip=1 writes the
    // skip symbol at the neighbour-derived context and suppresses the
    // tx-size symbols and coefficient chains (write_modes_b).
    std::uint8_t skip;
    // P2-13: the motion-mode suffix. isMotionModeSwitchable emits
    // write_motion_mode (entropy_coding.c:1201-1217) after the MV symbols;
    // the decoder derives overlappable_neighbors and num_proj_ref from its
    // decoded neighbour state, so the writer derives overlappable_neighbors
    // from the same owner grid (derivedOverlappableNeighbors) and uses the
    // decided numProjRef. All zero for the P2-10/P2-11 cells (no symbol).
    std::uint8_t motionMode;           // 0 SIMPLE, 1 OBMC_CAUSAL, 2 WARPED_CAUSAL
    std::uint8_t numProjRef;
    std::uint8_t isMotionModeSwitchable;
    std::uint8_t allowWarpedMotion;
    // P2-15: IFS. interpFilters is the decided filter pack (broadcast
    // EIGHTTAP_REGULAR = 0 when IFS is off); interpolationFilter is the
    // frame-header filter value (0 EIGHTTAP_REGULAR .. 4 SWITCHABLE);
    // enableDualFilter is the SPS enable_dual_filter bit (0 for the
    // single-direction IFS cell); gmWmtype is the frame-level GM wmtype read
    // by isInterpNeeded. A SWITCHABLE header writes write_mb_interp_filter at
    // the reference position after the motion-mode / compound group.
    std::uint32_t interpFilters;
    std::uint8_t interpolationFilter;
    std::uint8_t enableDualFilter;
    std::int32_t gmWmtype[8];
    // P2-15b: inter-intra. isInterintraUsed carries block_mi.is_interintra_used;
    // interintraMode/useWedgeInterintra/interintraWedgeIndex carry the decided
    // block_mi fields; enableInterintraCompound is the SPS bit (the
    // writeInterIntraBlock outer gate). All zero for the pre-P2-15b cells.
    std::uint8_t isInterintraUsed;
    std::uint8_t interintraMode;
    std::uint8_t useWedgeInterintra;
    std::uint8_t interintraWedgeIndex;
    std::uint8_t enableInterintraCompound;
};
void writeSearchedInterGridLeaf(entropy::AomWriter* w, entropy::EcFrameContext* fc, int leafIndex,
                                const InterSearchedLeafPlan& plan);

// P2-12b: the searched MULTI-REFERENCE single 64x64 leaf plan (artifact C
// frame 2: ref list {LAST, BWDREF, LAST+BWDREF}, reference_mode SELECT, masked
// compound on, jnt comp off). The plan carries either a single-ref candidate
// (LAST or BWDREF, refFrame[1] = NONE_FRAME) or a compound candidate (LAST +
// BWDREF, comp_group_idx/compound_idx/interinter_comp fields). Emits the same
// root PARTITION_NONE / skip=0 / is_inter=1 walk as writeSearchedInterLeafSymbols,
// with: writeRefFrames at reference_mode SELECT (the is_compound bit then the
// single or compound ref bits at the empty-neighbour contexts);
// writeInterCompoundMode for compound modes (writeInterMode otherwise);
// writeDrlIdx with the empty-AMVP-stack contexts {-1,-1}; the reference's
// mv suffix (NEW_NEWMV writes both refs, NEAREST_NEWMV/NEAR_NEWMV mv[1],
// NEW_NEARESTMV/NEW_NEARMV mv[0], NEWMV mv[0]); and, for a compound block, the
// writeCompoundMode block (comp_group_idx / compound_idx / compound_type /
// wedge_idx+sign or diffwtd mask bit) between the motion-mode and the
// interpolated-filter symbol positions (the cell has no motion-mode or
// interp-filter symbols: non-switchable, EIGHTTAP_REGULAR).
struct InterSearchedMultiRefPlan {
    int mode;                     // PredictionMode (single or compound)
    std::int32_t refFrame[2];     // ref_frame[0/1] (NONE_FRAME = -1 for single)
    std::int16_t mv[2][2];        // mv[ref][x/y] (1/8 pel)
    std::int16_t predMv[2][2];    // pred_mv[ref][x/y]
    std::uint8_t drlIndex;
    std::uint8_t compGroupIdx;
    std::uint8_t compoundIdx;
    std::uint8_t interinterType;
    std::uint8_t wedgeIndex;
    std::uint8_t wedgeSign;
    std::uint8_t maskType;
    std::uint8_t allowHighPrecisionMv;
    std::uint8_t enableMaskedCompound;
    std::uint8_t referenceMode;   // REFERENCE_MODE_SELECT
    // P4-3b: carried full-RD state for the single 64x64 leaf. The pointers
    // reference the driver's InterCarriedState (which outlives the emitter
    // call); all-null = the pre-P4-3b fixed recomputation chain.
    const std::int32_t* carriedQuantY = nullptr;
    const std::int32_t* carriedQuantU = nullptr;
    const std::int32_t* carriedQuantV = nullptr;
    const std::int32_t* carriedDqY = nullptr;
    const std::int32_t* carriedDqU = nullptr;
    const std::int32_t* carriedDqV = nullptr;
    int carriedEobY = 0;
    int carriedEobU = 0;
    int carriedEobV = 0;
    int carriedSkip = 0;
    int carriedTxDepth = 0;
};
void writeSearchedInterMultiRefLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc,
                                           const InterSearchedMultiRefPlan& plan, int skip = 0);

// M1-a4c read-back helper (a4 R14: test_fs3_emission.cpp includes pipeline.h,
// so it cannot include inter_symbols.h; this helper lives here). Re-decodes a
// 2x2 forced-inter tile through l7 readers on fresh InterFc/EcFrameContext,
// deriving every inter context from the decoded neighbor state (the same
// getters the writer used), re-reading the four coefficient chains with the
// reader-derived NA contexts, and comparing against the writer state: the
// caller's EcFrameContext (ecFrameCdfsEqual over partition/skip/coefficient/
// inter_ext_tx CDFs), the writer's InterFc (memcmp), and the writer's leaf
// plans (partition ctx, single-ref ctx 1/2/2/2, mode ctx 0/51/51/85, refs
// LAST). Returns 0 on full match; nonzero with a stderr diagnostic otherwise.
int verifyForcedInter2x2Tile(const unsigned char* tile, std::uint32_t len,
                             const entropy::EcFrameContext* fcWriter);

}  // namespace pipeline
