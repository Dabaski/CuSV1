// l6_pipeline inter-emission seam (M1-a4b + M1-a4c) - the only l6 TU that
// includes l7's inter_symbols.h (see inter_emission.h for why the wrapper
// exists) and the only one that includes l5's amvp.h alongside it.
#include "inter_emission.h"

#include <amvp.h>
#include <inter_symbols.h>
#include <transform.h>

#include <cstdio>
#include <cstring>

#include "inter_grid_ctx.h"

namespace pipeline {

// ---------------------------------------------------------------------------
// M1-a4c: the 2x2-of-32x32 forced-inter grid walk.
// ---------------------------------------------------------------------------
namespace {

constexpr int kGridLeaves = 4;

// The per-frame grid state (design sec 1.3: single-threaded state reset on leaf
// 0). The two carrier copies (l5 MbModeInfo grid, l7 InterMbMi/InterMbD) are
// filled from one forced LeafPlan; the InterFc and the partition above/left
// bytes run across the leaves. a4c6: the state serves both forced walks - the
// 1x1 grid of 64x64 leaves (a4b, lumaB 64) and the 2x2 grid of 32x32 leaves
// (a4c, lumaB 32) - through one leaf walk and one context helper.
struct InterGridState {
    int active;
    int lumaB;    // 64 (1x1 single leaf) or 32 (2x2 grid)
    int gridSide; // 64 / lumaB = 1 or 2 leaves per side
    int leafMi;   // lumaB / 4 = 16 or 8 mi units per leaf side
    entropy::InterFc ifc;
    std::uint8_t pAbove[64];
    std::uint8_t pLeft[16];
    motion::amvp::MbModeInfo cells[kGridLeaves];
    motion::amvp::MbModeInfo intraCell;
    motion::amvp::MbModeInfo* grid[256];
    motion::amvp::Av1Common cm;
    entropy::InterMbMi mbmi[kGridLeaves];
    // writer plans (what the writer actually derived/emitted per leaf), used
    // by verifyForcedInter2x2Tile
    int planModeCtx[kGridLeaves];
    int planP1[kGridLeaves];
    int planP3[kGridLeaves];
    int planP4[kGridLeaves];
    int planLeafCtx[kGridLeaves];
    // reader-side coefficient NA state (verify helper only; the writer's NA
    // state lives in the caller's pipeline loop)
    std::uint8_t naLAbove[16], naLLeft[16];
    std::uint8_t naUAbove[8], naULeft[8], naVAbove[8], naVLeft[8];
    // P4-3b: per-tile transform-context arrays for the TX_MODE_SELECT tx-size
    // / txfm-partition symbols (mi units; 0xFF = NEIGHBOR_ARRAY_INVALID).
    std::uint8_t txfmAbove[16], txfmLeft[16];
    // P4-3b: per-leaf skip flags (leaf Z-order) for the skip context.
    std::uint8_t leafSkip[kGridLeaves];
};

InterGridState g;

// P4-6 F1: the carried InterFc across a low-delay P frame chain (the
// primary_ref slot's saved inter CDFs, counters reset).
entropy::InterFc savedInterFc;
int hasSavedInterFc = 0;
int loadSavedInterFc = 0;

void resetGridState(InterGridState& s, int lumaB) {
    s.active = 1;
    s.lumaB = lumaB;
    s.gridSide = 64 / lumaB;
    s.leafMi = lumaB / 4;
    if (loadSavedInterFc != 0) {
        s.ifc = savedInterFc;
        loadSavedInterFc = 0;
    } else {
        entropy::initDefaultInterFrameContext(&s.ifc);
    }
    memset(s.pAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.pAbove));
    memset(s.pLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.pLeft));
    // every unwritten mi cell points at an intra default (the reference's mi
    // pointer grid always has a valid owner for every cell; the extent fill
    // replaces the cells of decoded leaves).
    s.intraCell = motion::amvp::MbModeInfo{};
    s.intraCell.block_mi.mode = motion::amvp::NEARESTMV;
    s.intraCell.block_mi.ref_frame[0] = motion::amvp::kIntraFrame;
    s.intraCell.block_mi.ref_frame[1] = motion::amvp::kNoneFrame;
    s.intraCell.block_mi.use_intrabc = 0;
    s.intraCell.bsize = (lumaB == 64) ? motion::amvp::BLOCK_64X64 : motion::amvp::BLOCK_32X32;
    s.intraCell.partition = motion::amvp::PARTITION_NONE;
    for (int i = 0; i < 256; ++i) s.grid[i] = &s.intraCell;
    s.cm = motion::amvp::Av1Common{};
    s.cm.mi_rows = 16;
    s.cm.mi_cols = 16;
    s.cm.mi_stride = 16;
    for (int i = 0; i < motion::amvp::kRefFrames; ++i) s.cm.ref_frame_sign_bias[i] = 0;
    for (int i = 0; i < kGridLeaves; ++i) {
        s.cells[i] = motion::amvp::MbModeInfo{};
        s.mbmi[i] = entropy::InterMbMi{};
        s.planModeCtx[i] = 0;
        s.planP1[i] = 0;
        s.planP3[i] = 0;
        s.planP4[i] = 0;
        s.planLeafCtx[i] = 0;
        s.leafSkip[i] = 0;
    }
    memset(s.naLAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naLAbove));
    memset(s.naLLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naLLeft));
    memset(s.naUAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naUAbove));
    memset(s.naULeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naULeft));
    memset(s.naVAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naVAbove));
    memset(s.naVLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naVLeft));
    memset(s.txfmAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.txfmAbove));
    memset(s.txfmLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.txfmLeft));
}

// One forced LeafPlan -> both carrier copies and the extent-filled l5 grid.
// Forced decision (a4 sec 0): LAST only, NEARESTMV, MV=(0,0),
// EIGHTTAP_REGULAR pack, skip=0, skip_mode=0, SIMPLE_TRANSLATION,
// use_intrabc=0. The leaf at (by,bx) fills its whole leafMi x leafMi mi extent
// in the owner-pointer grid (aom set_mi_offsets; decodeframe.c:351-357).
void fillLeafCarriers(InterGridState& s, int leafIndex) {
    const int by = leafIndex / s.gridSide, bx = leafIndex % s.gridSide;
    const int blockMi = s.leafMi;
    const motion::amvp::BlockSize bsize =
        (s.lumaB == 64) ? motion::amvp::BLOCK_64X64 : motion::amvp::BLOCK_32X32;
    motion::amvp::MbModeInfo& m = s.cells[leafIndex];
    m.block_mi.mode = motion::amvp::NEARESTMV;
    m.block_mi.mv[0].x = 0;
    m.block_mi.mv[0].y = 0;
    m.block_mi.mv[1].x = 0;
    m.block_mi.mv[1].y = 0;
    m.block_mi.ref_frame[0] = motion::amvp::kLastFrame;
    m.block_mi.ref_frame[1] = motion::amvp::kNoneFrame;
    m.block_mi.use_intrabc = 0;
    m.bsize = bsize;
    m.partition = motion::amvp::PARTITION_NONE;
    for (int r = 0; r < blockMi; ++r)
        for (int c = 0; c < blockMi; ++c)
            s.grid[(by * blockMi + r) * 16 + (bx * blockMi + c)] = &m;

    entropy::InterMbMi& mb = s.mbmi[leafIndex];
    mb.mode = entropy::NEARESTMV;
    mb.ref_frame[0] = LAST_FRAME;
    mb.ref_frame[1] = NONE_FRAME;
    mb.interp_filters = 0;  // EIGHTTAP_REGULAR pack
    mb.motion_mode = entropy::SIMPLE_TRANSLATION;
    mb.num_proj_ref = 0;
    mb.compound_idx = 0;
    mb.comp_group_idx = 0;
    mb.skip_mode = 0;
    mb.skip = 0;
}

// P2-11b: the searched leaf's decided mode / MV replaces the forced defaults
// on both carrier copies after the extent fill; the single reference stays
// LAST with EIGHTTAP_REGULAR and SIMPLE_TRANSLATION (the P2 cell controls).
void fillSearchedLeafCarriers(InterGridState& s, int leafIndex, const InterSearchedLeafPlan& plan) {
    fillLeafCarriers(s, leafIndex);
    motion::amvp::MbModeInfo& m = s.cells[leafIndex];
    m.block_mi.mode = plan.mode;
    m.block_mi.mv[0].x = plan.mvx;
    m.block_mi.mv[0].y = plan.mvy;
    m.block_mi.mv[1].x = 0;
    m.block_mi.mv[1].y = 0;
    m.block_mi.ref_frame[0] = motion::amvp::kLastFrame;
    m.block_mi.ref_frame[1] = motion::amvp::kNoneFrame;
    m.block_mi.use_intrabc = 0;

    entropy::InterMbMi& mb = s.mbmi[leafIndex];
    mb.mode = static_cast<entropy::PredictionMode>(plan.mode);
    mb.ref_frame[0] = LAST_FRAME;
    // P2-15b: an inter-intra block carries ref_frame[1] = INTRA_FRAME (the
    // reference's write_modes_b sets it before the II symbol block); the
    // single-ref tree still sees has_second_ref false (rf[1] > INTRA_FRAME).
    mb.ref_frame[1] = plan.isInterintraUsed ? INTRA_FRAME : NONE_FRAME;
    mb.interp_filters = plan.interpFilters;  // P2-15: decided filter pack (0 = regular)
    mb.motion_mode = (entropy::MotionMode)plan.motionMode;
    mb.num_proj_ref = plan.numProjRef;
    mb.is_interintra_used = plan.isInterintraUsed ? 1 : 0;
    mb.interintra_mode = (int)plan.interintraMode;
    mb.use_wedge_interintra = plan.useWedgeInterintra ? 1 : 0;
    mb.interintra_wedge_index = (int)plan.interintraWedgeIndex;
    mb.compound_idx = 0;
    mb.comp_group_idx = 0;
    mb.skip_mode = 0;
    // P4-3b: the full-RD skip flag rides the single-ref tree verbatim.
    mb.skip = plan.skip;
    s.leafSkip[leafIndex] = plan.skip ? 1 : 0;
}

// l7 neighbor carrier for the leaf: above = (by-1,bx), left = (by,bx-1);
// NULL outside the frame. mi_stride 16 (64x64 frame = 16x16 mi).
entropy::InterMbD makeL7Xd(InterGridState& s, int leafIndex) {
    const int by = leafIndex / s.gridSide, bx = leafIndex % s.gridSide;
    entropy::InterMbD xd{};
    xd.above_mi = (by > 0) ? &s.mbmi[(by - 1) * s.gridSide + bx] : nullptr;
    xd.left_mi = (bx > 0) ? &s.mbmi[by * s.gridSide + bx - 1] : nullptr;
    xd.up_available = (by > 0) ? 1 : 0;
    xd.left_available = (bx > 0) ? 1 : 0;
    xd.mi_stride = 16;
    entropy::collectNeighborsRefCounts(&xd);
    return xd;
}

// l5 MacroBlockD for the leaf: tile = whole 16x16-mi frame, mi at the leaf
// origin, n4 = n8 = leafMi (16 at a 64x64 leaf, 8 at a 32x32 leaf), true mb
// edges in 1/8-pel (set_mi_row_col av1_common_int.h:1361-1364: left -px*8,
// right (64-px-lumaB)*8, top -py*8, bottom (64-py-lumaB)*8).
motion::amvp::MacroBlockD makeL5Xd(InterGridState& s, int leafIndex) {
    const int by = leafIndex / s.gridSide, bx = leafIndex % s.gridSide;
    const int miRow = by * s.leafMi, miCol = bx * s.leafMi;
    const int px = bx * s.lumaB, py = by * s.lumaB;
    const int n = s.leafMi;
    motion::amvp::MacroBlockD x{};
    x.tile.mi_row_start = 0;
    x.tile.mi_row_end = 16;
    x.tile.mi_col_start = 0;
    x.tile.mi_col_end = 16;
    x.mi_stride = 16;
    x.mi_row = miRow;
    x.mi_col = miCol;
    x.n4_w = n;
    x.n4_h = n;
    x.n8_w = n;
    x.n8_h = n;
    x.up_available = (miRow > 0) ? 1 : 0;
    x.left_available = (miCol > 0) ? 1 : 0;
    x.is_sec_rect = 0;
    x.mb_to_left_edge = -px * 8;
    x.mb_to_top_edge = -py * 8;
    x.mb_to_right_edge = (64 - px - s.lumaB) * 8;
    x.mb_to_bottom_edge = (64 - py - s.lumaB) * 8;
    x.mi = &s.grid[miRow * 16 + miCol];
    return x;
}

// The landed l5 light rule (adaptive_mv_pred.c:1128-1327) on the
// extent-filled owner grid. sbSize is the BlockSize ENUM (BLOCK_64X64 = 12),
// not the 64-pixel superblock size (a4c R9: hasTopRight indexes kMiSizeWide).
int derivedModeCtx(InterGridState& s, int leafIndex) {
    const motion::amvp::MacroBlockD xd = makeL5Xd(s, leafIndex);
    return motion::amvp::computeInterModeCtxLight(xd, s.cm, xd.mi_row, xd.mi_col,
                                                  motion::amvp::kLastFrame,
                                                  motion::amvp::BLOCK_64X64);
}

// P2-13: the overlappable-neighbour count the decoder derives from its
// decoded neighbour mi grid (svt_av1_count_overlappable_neighbors,
// adaptive_mv_pred.c:1893-1906) over the same extent-filled owner grid the
// AMVP table uses. Feeds write_motion_mode's motion_mode_allowed gate.
int derivedOverlappableNeighbors(InterGridState& s, int leafIndex) {
    const int by = leafIndex / s.gridSide, bx = leafIndex % s.gridSide;
    const int miRow = by * s.leafMi, miCol = bx * s.leafMi;
    motion::amvp::MacroBlockD xd = makeL5Xd(s, leafIndex);
    const int bsize = (s.lumaB == 64) ? (int)motion::amvp::BLOCK_64X64 : (int)motion::amvp::BLOCK_32X32;
    return (int)motion::amvp::countOverlappableNeighbors(s.cm, xd, bsize, miRow, miCol);
}

// Reader-side coefficient contexts from the packed NA (entropy_coding.c:
// 248-315; the same rules as getTxbCtx): luma whole-block TU -> txb_skip_ctx
// 0, dc_sign_ctx from the above/left signs; chroma -> txb_skip_ctx =
// ((left != 0) + (top != 0)) + 7, dc_sign_ctx from the signs.
void lumaCtxFromNa(const std::uint8_t* above, const std::uint8_t* left, int unit, int col,
                   int row, int* dcSignCtx) {
    static const std::int8_t signs[3] = {0, -1, 1};
    int16_t dc_sign = 0;
    int32_t top = 0, leftacc = 0;
    for (int k = 0; k < unit; ++k) {
        const std::uint8_t v = above[col + k];
        if (v != static_cast<std::uint8_t>(INVALID_NEIGHBOR_DATA)) {
            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
            top |= v;
        }
    }
    for (int k = 0; k < unit; ++k) {
        const std::uint8_t v = left[row + k];
        if (v != static_cast<std::uint8_t>(INVALID_NEIGHBOR_DATA)) {
            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
            leftacc |= v;
        }
    }
    (void)top;
    (void)leftacc;
    *dcSignCtx = dc_sign > 0 ? 2 : (dc_sign < 0 ? 1 : 0);
}

void chromaCtxFromNa(const std::uint8_t* above, const std::uint8_t* left, int unit, int col,
                     int row, int* txbSkipCtx, int* dcSignCtx) {
    static const std::int8_t signs[3] = {0, -1, 1};
    int16_t dc_sign = 0;
    int32_t top = 0, leftacc = 0;
    for (int k = 0; k < unit; ++k) {
        const std::uint8_t v = above[col + k];
        if (v != static_cast<std::uint8_t>(INVALID_NEIGHBOR_DATA)) {
            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
            top |= v;
        }
    }
    for (int k = 0; k < unit; ++k) {
        const std::uint8_t v = left[row + k];
        if (v != static_cast<std::uint8_t>(INVALID_NEIGHBOR_DATA)) {
            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
            leftacc |= v;
        }
    }
    *txbSkipCtx = ((leftacc != 0) + (top != 0)) + 7;
    *dcSignCtx = dc_sign > 0 ? 2 : (dc_sign < 0 ? 1 : 0);
}

// NA update after a decoded TU (the reader's mirror of l7 readBlockCoeffs /
// writeBlockCoeffs): cul = min(sum |coeff|, mask) + DC sign bits, written over
// the TU's mi extent.
void updateNa(std::uint8_t* above, std::uint8_t* left, int unit, int col, int row,
              const std::int32_t* coeff, const std::int16_t* scan, int eob) {
    std::int32_t cul = 0;
    for (int q = 0; q < eob; ++q) cul += std::abs(coeff[scan[q]]);
    cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
    if (eob > 0) {
        if (coeff[scan[0]] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
        else if (coeff[scan[0]] > 0) cul += 2 << COEFF_CONTEXT_BITS;
    }
    for (int k = 0; k < unit; ++k) above[col + k] = static_cast<std::uint8_t>(cul);
    for (int k = 0; k < unit; ++k) left[row + k] = static_cast<std::uint8_t>(cul);
}

// The ONE forced-inter leaf walk, shared by the 1x1 (lumaB 64, a4b) and 2x2
// (lumaB 32, a4c) grids. Emits, for the Z-order leaf leafIndex:
//   [root partition at 64x64 on leaf 0: NONE (single leaf) or SPLIT (grid)]
//   [leaf PARTITION_NONE at BLOCK_32X32 (grid only)][skip=0][partition
//    update (grid only)][is_inter=1][single ref LAST p1/p3/p4 bits 0,0,0 at
//    the neighbor-derived contexts][inter mode NEARESTMV at the derived
//    mode_ctx].
void writeForcedInterLeafSymbolsFor(entropy::AomWriter* w, entropy::EcFrameContext* fc,
                                    int leafIndex, int lumaB) {
    if (!w || !fc) return;
    const int grid = 64 / lumaB;
    if (leafIndex < 0 || leafIndex >= grid * grid) return;
    if (leafIndex == 0) {
        resetGridState(g, lumaB);
        // root partition at the 64x64 node: fresh above/left bytes -> ctx 12;
        // single 64x64 leaf = NONE at the root (a4b), 2x2 grid = SPLIT then
        // four leaf NONEs (a4c, design sec 1.2).
        const entropy::PartitionType rootPart =
            (lumaB == 64) ? entropy::PARTITION_NONE : entropy::PARTITION_SPLIT;
        entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, g.pAbove[0], g.pLeft[0],
                                rootPart);
    }
    const int by = leafIndex / grid, bx = leafIndex % grid;
    const int px = bx * lumaB, py = by * lumaB;
    const int miRow = py / 4, miCol = px / 4;
    const entropy::BlockSize leafBs =
        (lumaB == 64) ? entropy::BLOCK_64X64 : entropy::BLOCK_32X32;

    // both carrier copies from one forced LeafPlan; extent-filled l5 grid
    fillLeafCarriers(g, leafIndex);
    entropy::InterMbD xdL7 = makeL7Xd(g, leafIndex);

    // the leaf PARTITION_NONE at BLOCK_32X32: context from the running
    // above/left bytes (root SPLIT + the four leaf extents -> ctx 8 for every
    // leaf; design sec 1.2). Update after the leaf.
    if (lumaB == 32) {
        const int leafCtx = entropy::partitionPlaneContext(g.pAbove[miCol], g.pLeft[miRow & 15],
                                                           entropy::BLOCK_32X32);
        g.planLeafCtx[leafIndex] = leafCtx;
        entropy::writePartition(w, fc, entropy::BLOCK_32X32, 1, 1, g.pAbove[miCol],
                                g.pLeft[miRow & 15], entropy::PARTITION_NONE);
    }
    // skip = 0 at ctx 0 (no neighbor carries skip=1; TL has no neighbors).
    entropy::writeSkip(w, fc, 0, 0);
    if (lumaB == 32)
        entropy::updatePartitionContext(g.pAbove, g.pLeft, miRow, miCol, entropy::BLOCK_32X32);

    // Leaf contexts: mode ctx from the l5 extent-grid rule; single-ref
    // contexts from the l7 ref-count getters over the same neighbor state.
    const int modeCtx = derivedModeCtx(g, leafIndex);
    const int p1 = entropy::getPredContextSingleRefP1(&xdL7);
    const int p3 = entropy::getPredContextSingleRefP3(&xdL7);
    const int p4 = entropy::getPredContextSingleRefP4(&xdL7);
    g.planModeCtx[leafIndex] = modeCtx;
    g.planP1[leafIndex] = p1;
    g.planP3[leafIndex] = p3;
    g.planP4[leafIndex] = p4;

    // is_inter = 1 (ctx from getIntraInterContext: 0 for every leaf - no
    // edges at TL, all-inter edges elsewhere).
    entropy::writeIsInter(w, &g.ifc, &xdL7, 1);
    // single ref LAST: writeRefFrames' single-ref tree emits p1 bit 0 (LAST is
    // not BWDREF..ALTREF), p3 bit 0 (not LAST3/GOLDEN), p4 bit 0 (LAST) on
    // single_ref_cdf[p1][0], [p3][2], [p4][3].
    entropy::writeRefFrames(w, &g.ifc, &xdL7, &g.mbmi[leafIndex], leafBs,
                            entropy::SINGLE_REFERENCE);
    // inter mode NEARESTMV at the derived mode_ctx: newmv=1, zeromv=1, refmv=0.
    entropy::writeInterMode(w, &g.ifc, g.mbmi[leafIndex].mode,
                            static_cast<std::int16_t>(modeCtx));
}

}  // namespace

void writeForcedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc) {
    // a4b: the single 64x64 leaf (1x1 grid, root PARTITION_NONE)
    writeForcedInterLeafSymbolsFor(w, fc, 0, 64);
}

// P2-10b: the searched single 64x64 inter leaf (see inter_emission.h).
void writeSearchedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc, int mode,
                                   std::int32_t mvx, std::int32_t mvy, std::int32_t predMvx,
                                   std::int32_t predMvy, std::uint8_t drlIndex,
                                   std::uint8_t allowHighPrecisionMv, int skip,
                                   int interpolationFilter, std::uint32_t interpFilters,
                                   const int* gmWmtype) {
    if (!w || !fc) return;
    resetGridState(g, 64);
    // root partition at the 64x64 node: fresh above/left bytes -> ctx 12.
    entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, g.pAbove[0], g.pLeft[0],
                            entropy::PARTITION_NONE);
    fillLeafCarriers(g, 0);
    // The decided leaf plan replaces the forced defaults on both carriers
    // (the l5 owner grid cell and the l7 InterMbMi).
    g.cells[0].block_mi.mode = mode;
    g.cells[0].block_mi.mv[0].x = static_cast<std::int16_t>(mvx);
    g.cells[0].block_mi.mv[0].y = static_cast<std::int16_t>(mvy);
    g.mbmi[0].mode = static_cast<entropy::PredictionMode>(mode);
    entropy::InterMbD xdL7 = makeL7Xd(g, 0);

    // skip at ctx 0 (P4-3b: the carried flag; 0 for the pre-P4-3b drivers).
    entropy::writeSkip(w, fc, 0, skip);

    // Leaf contexts: mode ctx from the l5 extent-grid rule (0 at the top-left
    // leaf with no neighbours); single-ref contexts 1/1/1 from the empty ref
    // counts.
    const int modeCtx = derivedModeCtx(g, 0);
    g.planModeCtx[0] = modeCtx;
    g.planP1[0] = entropy::getPredContextSingleRefP1(&xdL7);
    g.planP3[0] = entropy::getPredContextSingleRefP3(&xdL7);
    g.planP4[0] = entropy::getPredContextSingleRefP4(&xdL7);

    entropy::writeIsInter(w, &g.ifc, &xdL7, 1);
    entropy::writeRefFrames(w, &g.ifc, &xdL7, &g.mbmi[0], entropy::BLOCK_64X64,
                            entropy::SINGLE_REFERENCE);
    entropy::writeInterMode(w, &g.ifc, static_cast<entropy::PredictionMode>(mode),
                            static_cast<std::int16_t>(modeCtx));

    const bool newMv =
        (mode == (int)entropy::NEWMV || mode == (int)entropy::NEW_NEWMV);
    const bool nearMv =
        (mode == (int)entropy::NEARMV || mode == (int)entropy::NEAR_NEARMV ||
         mode == (int)entropy::NEAREST_NEWMV || mode == (int)entropy::NEW_NEARESTMV ||
         mode == (int)entropy::NEAR_NEWMV || mode == (int)entropy::NEW_NEARMV);
    if (newMv || nearMv) {
        // The P2 cell's AMVP stack is empty (ref_mv_count[LAST] = 0): both
        // drl_ctx slots are -1 (mode_decision.c:3779-3798) and writeDrlIdx
        // emits nothing; the call keeps the reference order.
        const std::int8_t drlCtx[2] = {-1, -1};
        const std::int8_t drlNear[2] = {-1, -1};
        entropy::writeDrlIdx(w, &g.ifc, static_cast<entropy::PredictionMode>(mode), drlCtx, drlNear,
                             drlIndex);
    }
    if (newMv) {
        entropy::Mv mv{};
        mv.x = static_cast<std::int16_t>(mvx);
        mv.y = static_cast<std::int16_t>(mvy);
        entropy::Mv refMv{};
        refMv.x = static_cast<std::int16_t>(predMvx);
        refMv.y = static_cast<std::int16_t>(predMvy);
        entropy::encodeMv(0 /* frm_hdr.force_integer_mv */, w, mv, refMv, &g.ifc.nmvc,
                          (int)allowHighPrecisionMv);
    }
    // P4-12u: write_mb_interp_filter at the reference position (after the
    // mode/MV suffix, before the tx-size/coefficient symbols). A non-SWITCHABLE
    // header writes nothing, so the defaults keep prior streams unchanged.
    static const int kIdentityGm[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    g.mbmi[0].interp_filters = interpFilters;
    entropy::writeMbInterpFilter(w, &g.ifc, entropy::BLOCK_64X64,
                                 (std::int32_t)LAST_FRAME, (std::int32_t)NONE_FRAME,
                                 interpolationFilter, 0 /* enable_dual_filter */, &g.mbmi[0],
                                 &xdL7, gmWmtype != nullptr ? gmWmtype : kIdentityGm);
}

// P4-3b: the TX_MODE_SELECT tx-size block for the single 64x64 leaf, emitted
// on the running InterFc after the mode/MV block (entropy_coding.c:5369-5379
// write_modes_b -> code_tx_size -> av1_code_tx_size's inter arm).
void writeSearchedInterLeafTxSize(entropy::AomWriter* w, entropy::BlockSize bsize, int txDepth,
                                  int skip, int n8w, int n8h) {
    if (!w) return;
    entropy::TxfmCtx xd{g.txfmAbove, g.txfmLeft, 0, 0};
    entropy::codeTxSizeInter(w, &g.ifc, xd, bsize, txDepth, skip, n8w, n8h, 1);
}

void writeSearchedInterGridLeafTxSize(entropy::AomWriter* w, int leafIndex,
                                      entropy::BlockSize bsize, int txDepth, int skip) {
    if (!w) return;
    const int by = leafIndex / g.gridSide, bx = leafIndex % g.gridSide;
    const int miRow = by * g.leafMi, miCol = bx * g.leafMi;
    // The 64x64 cell is always inside its frame: max_block_wide/high are the
    // full leaf extent, so the edge fields are 0.
    entropy::TxfmCtx xd{g.txfmAbove + miCol, g.txfmLeft + miRow, 0, 0};
    entropy::codeTxSizeInter(w, &g.ifc, xd, bsize, txDepth, skip, g.leafMi, g.leafMi, 1);
}

// P2-11b: the searched 2x2 grid leaf (see inter_emission.h). Root SPLIT on
// leaf 0, then per leaf the same partition/skip/is_inter/single-ref/mode walk
// as the forced a4c grid with the decided plan, followed by the reference's
// searched suffix: write_drl_idx through the AMVP-stack-derived contexts and
// svt_av1_encode_mv for NEWMV (entropy_coding.c:5195-5240).
void writeSearchedInterGridLeaf(entropy::AomWriter* w, entropy::EcFrameContext* fc, int leafIndex,
                                const InterSearchedLeafPlan& plan) {
    if (!w || !fc || leafIndex < 0 || leafIndex >= kGridLeaves) return;
    if (leafIndex == 0) {
        resetGridState(g, 32);
        // root partition at the 64x64 node: fresh above/left bytes -> ctx 12.
        entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, g.pAbove[0], g.pLeft[0],
                                entropy::PARTITION_SPLIT);
    }
    const int by = leafIndex / 2, bx = leafIndex % 2;
    const int px = bx * 32, py = by * 32;
    const int miRow = py / 4, miCol = px / 4;

    // The decided leaf on both carrier copies (l5 owner grid + l7 InterMbMi);
    // the extent fill is what the neighbour scans and context getters mirror.
    fillSearchedLeafCarriers(g, leafIndex, plan);
    entropy::InterMbD xdL7 = makeL7Xd(g, leafIndex);


    // leaf PARTITION_NONE at BLOCK_32X32 with the running above/left bytes;
    // skip = 0 at ctx 0; update the partition context after the leaf.
    const int leafCtx = entropy::partitionPlaneContext(g.pAbove[miCol], g.pLeft[miRow & 15],
                                                       entropy::BLOCK_32X32);
    g.planLeafCtx[leafIndex] = leafCtx;
    entropy::writePartition(w, fc, entropy::BLOCK_32X32, 1, 1, g.pAbove[miCol],
                            g.pLeft[miRow & 15], entropy::PARTITION_NONE);
    // P4-3b: skip context from the extended neighbour grid (av1_get_skip_context).
    {
        const int aboveSkip = by > 0 ? (int)g.leafSkip[(by - 1) * 2 + bx] : 0;
        const int leftSkip = bx > 0 ? (int)g.leafSkip[by * 2 + bx - 1] : 0;
        entropy::writeSkip(w, fc, aboveSkip + leftSkip, plan.skip ? 1 : 0);
    }
    entropy::updatePartitionContext(g.pAbove, g.pLeft, miRow, miCol, entropy::BLOCK_32X32);

    // The AMVP table over the decoded-neighbour owner grid: the reference
    // encoder reads inter_mode_ctx and the drl_ctx arrays from this table
    // (mode_decision.c:3779-3798) and the decoder derives the same table from
    // its decoded neighbours.
    gridctx::GridAmvpInput gi{};
    gi.grid = g.grid;
    gi.miRows = 16;
    gi.miCols = 16;
    gi.miStride = 16;
    gi.miRow = miRow;
    gi.miCol = miCol;
    gi.leafMi = 8;
    gi.bsize = (int)motion::amvp::BLOCK_32X32;
    gi.blkOrgX = px;
    gi.blkOrgY = py;
    gi.sbSize = (int)motion::amvp::BLOCK_64X64;
    gi.allowHighPrecisionMv = plan.allowHighPrecisionMv;
    gridctx::GridAmvpOutput mvp{};
    gridctx::gridAmvp(gi, &mvp);
    const int modeCtx = mvp.modeCtx[motion::amvp::kLastFrame];

    // Single-ref contexts from the l7 ref-count getters over the same state.
    const int p1 = entropy::getPredContextSingleRefP1(&xdL7);
    const int p3 = entropy::getPredContextSingleRefP3(&xdL7);
    const int p4 = entropy::getPredContextSingleRefP4(&xdL7);
    g.planModeCtx[leafIndex] = modeCtx;
    g.planP1[leafIndex] = p1;
    g.planP3[leafIndex] = p3;
    g.planP4[leafIndex] = p4;

    entropy::writeIsInter(w, &g.ifc, &xdL7, 1);
    entropy::writeRefFrames(w, &g.ifc, &xdL7, &g.mbmi[leafIndex], entropy::BLOCK_32X32,
                            entropy::SINGLE_REFERENCE);
    entropy::writeInterMode(w, &g.ifc, static_cast<entropy::PredictionMode>(plan.mode),
                            static_cast<std::int16_t>(modeCtx));

    const bool newMv = (plan.mode == (int)entropy::NEWMV || plan.mode == (int)entropy::NEW_NEWMV);
    const bool nearMv = (plan.mode == (int)entropy::NEARMV || plan.mode == (int)entropy::NEAR_NEARMV ||
                         plan.mode == (int)entropy::NEAREST_NEWMV || plan.mode == (int)entropy::NEW_NEARESTMV ||
                         plan.mode == (int)entropy::NEAR_NEWMV || plan.mode == (int)entropy::NEW_NEARMV);
    std::int8_t drlCtx[2], drlNear[2];
    gridctx::drlContexts(mvp, motion::amvp::kLastFrame, plan.mode, drlCtx, drlNear);
    if (newMv || nearMv) {
        entropy::writeDrlIdx(w, &g.ifc, static_cast<entropy::PredictionMode>(plan.mode), drlCtx,
                             drlNear, plan.drlIndex);
    }
    if (newMv) {
        entropy::Mv mv{};
        mv.x = plan.mvx;
        mv.y = plan.mvy;
        entropy::Mv refMv{};
        refMv.x = plan.predMvx;
        refMv.y = plan.predMvy;
        entropy::encodeMv(0 /* frm_hdr.force_integer_mv */, w, mv, refMv, &g.ifc.nmvc,
                          (int)plan.allowHighPrecisionMv);
    }
    // P2-15b: the inter-intra symbol block (entropy_coding.c:5241-5269) at the
    // reference position: after the MV suffix and before write_motion_mode.
    // The SPS enable_interintra_compound is the outer gate; the per-block
    // is_interintra_allowed predicate inside the writer. A non-wedge 32x32
    // inter-intra block still emits the wedge_interintra flag 0 (the wedge
    // mask/index family is a named P2-15b gap).
    entropy::writeInterIntraBlock(w, &g.ifc, &g.mbmi[leafIndex], entropy::BLOCK_32X32,
                                  (int)plan.enableInterintraCompound);
    // P2-13: write_motion_mode (entropy_coding.c:1201-1217), after the MV
    // suffix and before the compound group / interp filter positions. The
    // decoder derives overlappable_neighbors from its decoded neighbours, so
    // the writer derives the same count from the owner grid; the frame
    // header flags (is_motion_mode_switchable / allow_warped_motion) are the
    // ones the V6 header emitted. No symbol when the header is non-switchable
    // or the allowed mode is SIMPLE_TRANSLATION (motionModeAllowed gate).
    if (plan.isMotionModeSwitchable) {
        const std::uint32_t overlappable = (std::uint32_t)derivedOverlappableNeighbors(g, leafIndex);
        entropy::writeMotionMode(w, &g.ifc, entropy::BLOCK_32X32,
                                 static_cast<entropy::PredictionMode>(plan.mode),
                                 (std::uint8_t)plan.numProjRef, overlappable,
                                 (std::int32_t)LAST_FRAME, (std::int32_t)NONE_FRAME,
                                 (entropy::MotionMode)plan.motionMode,
                                 (int)plan.isMotionModeSwitchable, 0 /* force_integer_mv */,
                                 (int)plan.allowWarpedMotion, 0 /* gm_type_rf0 = IDENTITY */);
    }
    // P2-15: write_mb_interp_filter (entropy_coding.c:1614-1631) at the
    // reference position: after the motion-mode / compound group, before the
    // coefficients. Only a SWITCHABLE frame header writes the symbol and
    // isInterpNeeded skips WARPED_CAUSAL / nontranslation GLOBALMV blocks.
    entropy::writeMbInterpFilter(w, &g.ifc, entropy::BLOCK_32X32,
                                 (std::int32_t)LAST_FRAME, (std::int32_t)NONE_FRAME,
                                 (int)plan.interpolationFilter, (int)plan.enableDualFilter,
                                 &g.mbmi[leafIndex], &xdL7, plan.gmWmtype);
}

void writeForcedInterGridLeaf(entropy::AomWriter* w, entropy::EcFrameContext* fc, int leafIndex) {
    // a4c: the 2x2 grid of 32x32 leaves (root SPLIT + four leaf NONEs)
    writeForcedInterLeafSymbolsFor(w, fc, leafIndex, 32);
}

// P2-12b: the searched multi-reference 64x64 leaf (artifact C frame 2; see
// inter_emission.h). The chosen block is either single-ref (LAST or BWDREF)
// or compound LAST+BWDREF; the reference-mode SELECT bit is always written at
// the no-neighbour context, the compound block adds the l7 writeCompoundMode
// aggregate, and the mode/MV suffix follows entropy_coding.c:5195-5240.
void writeSearchedInterMultiRefLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc,
                                           const InterSearchedMultiRefPlan& plan, int skip) {
    if (!w || !fc) return;
    resetGridState(g, 64);
    entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, g.pAbove[0], g.pLeft[0],
                            entropy::PARTITION_NONE);
    fillLeafCarriers(g, 0);

    const bool hasSecond = plan.refFrame[1] > 0;
    const bool isCompoundMode =
        plan.mode >= (int)entropy::NEAREST_NEARESTMV && plan.mode <= (int)entropy::NEW_NEWMV;

    // Both carrier copies carry the decided refs / MVs / compound fields.
    motion::amvp::MbModeInfo& m = g.cells[0];
    m.block_mi.mode = plan.mode;
    m.block_mi.mv[0].x = plan.mv[0][0];
    m.block_mi.mv[0].y = plan.mv[0][1];
    m.block_mi.mv[1].x = plan.mv[1][0];
    m.block_mi.mv[1].y = plan.mv[1][1];
    m.block_mi.ref_frame[0] = plan.refFrame[0];
    m.block_mi.ref_frame[1] = plan.refFrame[1] > 0 ? plan.refFrame[1] : motion::amvp::kNoneFrame;
    m.block_mi.use_intrabc = 0;
    entropy::InterMbMi& mb = g.mbmi[0];
    mb.mode = static_cast<entropy::PredictionMode>(plan.mode);
    mb.ref_frame[0] = plan.refFrame[0];
    mb.ref_frame[1] = plan.refFrame[1] > 0 ? plan.refFrame[1] : NONE_FRAME;
    mb.interp_filters = 0;
    mb.motion_mode = entropy::SIMPLE_TRANSLATION;
    mb.num_proj_ref = 0;
    mb.comp_group_idx = plan.compGroupIdx;
    mb.compound_idx = plan.compoundIdx;
    mb.interinter_type = plan.interinterType;
    mb.wedge_index = plan.wedgeIndex;
    mb.wedge_sign = plan.wedgeSign;
    mb.mask_type = plan.maskType;
    mb.skip_mode = 0;
    mb.skip = static_cast<std::uint8_t>(skip);

    entropy::InterMbD xdL7 = makeL7Xd(g, 0);
    const int modeCtx = derivedModeCtx(g, 0);

    entropy::writeSkip(w, fc, 0, skip);
    entropy::writeIsInter(w, &g.ifc, &xdL7, 1);
    entropy::writeRefFrames(w, &g.ifc, &xdL7, &g.mbmi[0], entropy::BLOCK_64X64,
                            (int)plan.referenceMode);
    if (isCompoundMode) {
        entropy::writeInterCompoundMode(w, &g.ifc,
                                        static_cast<entropy::PredictionMode>(plan.mode),
                                        static_cast<std::int16_t>(modeCtx));
    } else {
        entropy::writeInterMode(w, &g.ifc, static_cast<entropy::PredictionMode>(plan.mode),
                                static_cast<std::int16_t>(modeCtx));
    }

    const bool newMv = plan.mode == (int)entropy::NEWMV || plan.mode == (int)entropy::NEW_NEWMV;
    const bool nearMv = plan.mode == (int)entropy::NEARMV ||
                        plan.mode == (int)entropy::NEAR_NEARMV ||
                        plan.mode == (int)entropy::NEAREST_NEWMV ||
                        plan.mode == (int)entropy::NEW_NEARESTMV ||
                        plan.mode == (int)entropy::NEAR_NEWMV ||
                        plan.mode == (int)entropy::NEW_NEARMV;
    if (newMv || nearMv) {
        // The cell's AMVP stack is empty (no neighbours): both drl_ctx slots
        // are -1 and writeDrlIdx emits nothing; the decoder derives drl 0.
        const std::int8_t drlCtx[2] = {-1, -1};
        const std::int8_t drlNear[2] = {-1, -1};
        entropy::writeDrlIdx(w, &g.ifc, static_cast<entropy::PredictionMode>(plan.mode), drlCtx,
                             drlNear, plan.drlIndex);
    }

    auto writeOne = [&](int ref) {
        entropy::Mv mv{};
        mv.x = plan.mv[ref][0];
        mv.y = plan.mv[ref][1];
        entropy::Mv refMv{};
        refMv.x = plan.predMv[ref][0];
        refMv.y = plan.predMv[ref][1];
        entropy::encodeMv(0 /* force_integer_mv */, w, mv, refMv, &g.ifc.nmvc,
                          (int)plan.allowHighPrecisionMv);
    };
    if (plan.mode == (int)entropy::NEW_NEWMV) {
        writeOne(0);
        writeOne(1);
    } else if (plan.mode == (int)entropy::NEAREST_NEWMV || plan.mode == (int)entropy::NEAR_NEWMV) {
        writeOne(1);
    } else if (plan.mode == (int)entropy::NEW_NEARESTMV || plan.mode == (int)entropy::NEW_NEARMV) {
        writeOne(0);
    } else if (plan.mode == (int)entropy::NEWMV) {
        writeOne(0);
    }

    if (hasSecond) {
        entropy::writeCompoundMode(w, &g.ifc, &xdL7, &g.mbmi[0], entropy::BLOCK_64X64,
                                   (int)plan.enableMaskedCompound, 0 /* enable_jnt_comp */,
                                   0, 0, 0, 0 /* order hints off */, 0);
    }
}

int verifyForcedInter2x2Tile(const unsigned char* tile, std::uint32_t len,
                             const entropy::EcFrameContext* fcWriter) {
    if (!tile || len == 0 || !fcWriter) return 1;
    if (!g.active) {
        fprintf(stderr, "a4c verify: no writer state (writeForcedInterGridLeaf never ran)\n");
        return 1;
    }
    entropy::EcFrameContext fcR;
    entropy::initDefaultEcFrameContext(&fcR, 100);
    InterGridState st;
    resetGridState(st, 32);
    entropy::AomReader r;
    if (entropy::odEcReaderInit(&r, tile, len) != 0) return 1;
    r.allow_update_cdf = 1;
    std::int16_t scan32[1024], scan16[256];
    transforms::defaultScan32x32(scan32);
    transforms::defaultScan16x16(scan16);

    // design sec 1.2 expected tables: root ctx 12, leaf ctx 8 for all four
    // leaves, single-ref ctx 1/2/2/2, mode ctx 0/51/51/85.
    static const int wantMode[kGridLeaves] = {0, 51, 51, 85};
    static const int wantRef[kGridLeaves] = {1, 2, 2, 2};

    // root PARTITION_SPLIT at 64x64 (ctx 12, 10 symbols)
    {
        const int rootCtx = entropy::partitionPlaneContext(st.pAbove[0], st.pLeft[0],
                                                          entropy::BLOCK_64X64);
        if (rootCtx != 12) {
            fprintf(stderr, "a4c verify: root ctx %d (want 12)\n", rootCtx);
            return 2;
        }
        const entropy::PartitionType p =
            entropy::readPartition(&r, &fcR, entropy::BLOCK_64X64, 1, 1, st.pAbove[0], st.pLeft[0]);
        if (p != entropy::PARTITION_SPLIT) {
            fprintf(stderr, "a4c verify: root part %d (want SPLIT)\n", (int)p);
            return 2;
        }
    }
    for (int li = 0; li < kGridLeaves; ++li) {
        const int by = li / 2, bx = li % 2;
        const int px = bx * 32, py = by * 32;
        const int miRow = py / 4, miCol = px / 4;
        const int uvX = ((px >> 3) << 3) >> 1, uvY = ((py >> 3) << 3) >> 1;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;

        // decoded carriers for this leaf (ref LAST / NEARESTMV once the ref and
        // mode symbols are read, which is verified below); extent-filled grid
        fillLeafCarriers(st, li);
        entropy::InterMbD xdL7 = makeL7Xd(st, li);

        // leaf PARTITION_NONE at BLOCK_32X32 (ctx 8)
        const int leafCtx = entropy::partitionPlaneContext(st.pAbove[miCol], st.pLeft[miRow & 15],
                                                           entropy::BLOCK_32X32);
        if (leafCtx != 8 || leafCtx != g.planLeafCtx[li]) {
            fprintf(stderr, "a4c verify: leaf %d ctx %d (want 8; writer %d)\n", li, leafCtx,
                    g.planLeafCtx[li]);
            return 2;
        }
        const entropy::PartitionType p = entropy::readPartition(&r, &fcR, entropy::BLOCK_32X32, 1, 1,
                                                                st.pAbove[miCol],
                                                                st.pLeft[miRow & 15]);
        if (p != entropy::PARTITION_NONE) {
            fprintf(stderr, "a4c verify: leaf %d part %d (want NONE)\n", li, (int)p);
            return 2;
        }
        // skip = 0 at ctx 0
        const int rskip = entropy::readSkip(&r, &fcR, 0);
        if (rskip != 0) {
            fprintf(stderr, "a4c verify: leaf %d skip %d (want 0)\n", li, rskip);
            return 2;
        }
        entropy::updatePartitionContext(st.pAbove, st.pLeft, miRow, miCol, entropy::BLOCK_32X32);

        // contexts derived from the DECODED neighbor state; asserted equal to
        // the design table and to the writer's plans.
        const int modeCtx = derivedModeCtx(st, li);
        const int p1 = entropy::getPredContextSingleRefP1(&xdL7);
        const int p3 = entropy::getPredContextSingleRefP3(&xdL7);
        const int p4 = entropy::getPredContextSingleRefP4(&xdL7);
        if (modeCtx != wantMode[li] || modeCtx != g.planModeCtx[li] || p1 != wantRef[li] ||
            p1 != g.planP1[li] || p3 != wantRef[li] || p3 != g.planP3[li] || p4 != wantRef[li] ||
            p4 != g.planP4[li]) {
            fprintf(stderr,
                    "a4c verify: leaf %d ctx mismatch mode_ctx=%d/%d p1=%d/%d p3=%d/%d p4=%d/%d\n",
                    li, modeCtx, g.planModeCtx[li], p1, g.planP1[li], p3, g.planP3[li], p4,
                    g.planP4[li]);
            return 2;
        }
        // is_inter = 1 at getIntraInterContext (0 for every leaf)
        const int iictx = entropy::getIntraInterContext(&xdL7);
        if (iictx != 0) {
            fprintf(stderr, "a4c verify: leaf %d intra/inter ctx %d (want 0)\n", li, iictx);
            return 2;
        }
        {
            const int ris = entropy::odEcReadSymbol(&r, st.ifc.intra_inter_cdf[iictx], 2);
            if (ris != 1) {
                fprintf(stderr, "a4c verify: leaf %d is_inter %d (want 1)\n", li, ris);
                return 2;
            }
        }
        // single ref LAST: p1 bit 0, p3 bit 0, p4 bit 0 (rows at the derived ctxs)
        {
            const int b0 = entropy::odEcReadSymbol(&r, st.ifc.single_ref_cdf[p1][0], 2);
            const int b2 = entropy::odEcReadSymbol(&r, st.ifc.single_ref_cdf[p3][2], 2);
            const int b3 = entropy::odEcReadSymbol(&r, st.ifc.single_ref_cdf[p4][3], 2);
            if (b0 != 0 || b2 != 0 || b3 != 0) {
                fprintf(stderr, "a4c verify: leaf %d single-ref bits %d %d %d (want 0 0 0)\n", li,
                        b0, b2, b3);
                return 2;
            }
        }
        // inter mode NEARESTMV: newmv=1, zeromv=1, refmv=0 on the derived rows
        {
            const int rnew = entropy::odEcReadSymbol(&r, st.ifc.newmv_cdf[modeCtx & 7], 2);
            const int rzero = entropy::odEcReadSymbol(&r, st.ifc.zeromv_cdf[(modeCtx >> 3) & 1], 2);
            const int rref = entropy::odEcReadSymbol(&r, st.ifc.refmv_cdf[(modeCtx >> 4) & 15], 2);
            if (rnew != 1 || rzero != 1 || rref != 0) {
                fprintf(stderr, "a4c verify: leaf %d mode bits %d %d %d (want 1 1 0)\n", li, rnew,
                        rzero, rref);
                return 2;
            }
        }

        // luma TX_32X32 chain: reader-derived NA contexts; tx-type DCT_DCT
        // (inter, eset 3, symbol 1) is consumed inside readTxbCoeffs.
        {
            int dcSignCtx = 0;
            lumaCtxFromNa(st.naLAbove, st.naLLeft, 8, miCol, miRow, &dcSignCtx);
            std::int32_t coeff[1024];
            entropy::TxType txType = entropy::INVALID_TX_TYPE;
            const int eob = entropy::readTxbCoeffs(&r, &fcR, coeff, scan32, entropy::TX_32X32, 0,
                                                   dcSignCtx, 1, entropy::DC_PRED,
                                                   entropy::COMPONENT_LUMA, 100, &txType, 1);
            if (txType != entropy::DCT_DCT) {
                fprintf(stderr, "a4c verify: leaf %d luma tx_type %d (want DCT_DCT)\n", li,
                        (int)txType);
                return 2;
            }
            updateNa(st.naLAbove, st.naLLeft, 8, miCol, miRow, coeff, scan32, eob);
        }
        // U then V TX_16X16 chains: chroma never signals a tx-type; contexts
        // from the reader's per-plane NA.
        for (int comp = 0; comp < 2; ++comp) {
            std::uint8_t* above = comp ? st.naVAbove : st.naUAbove;
            std::uint8_t* left = comp ? st.naVLeft : st.naULeft;
            int txbSkipCtx = 7, dcSignCtx = 0;
            chromaCtxFromNa(above, left, 4, uvmiCol, uvmiRow, &txbSkipCtx, &dcSignCtx);
            std::int32_t coeff[256];
            const int eob = entropy::readTxbCoeffs(&r, &fcR, coeff, scan16, entropy::TX_16X16,
                                                   txbSkipCtx, dcSignCtx, 1, entropy::DC_PRED,
                                                   entropy::COMPONENT_CHROMA, 100, nullptr, 1);
            updateNa(above, left, 4, uvmiCol, uvmiRow, coeff, scan16, eob);
        }
    }
    if (!entropy::ecFrameCdfsEqual(&fcR, fcWriter)) {
        fprintf(stderr, "a4c verify: EcFrameContext CDFs differ (writer vs reader)\n");
        return 3;
    }
    if (memcmp(&st.ifc, &g.ifc, sizeof(entropy::InterFc)) != 0) {
        fprintf(stderr, "a4c verify: InterFc CDFs differ (writer vs reader)\n");
        return 3;
    }
    return 0;
}

// P4-6 F1: carried inter-CDF boundaries (see inter_emission.h).
void interCdfResetForKeyFrame() {
    entropy::initDefaultInterFrameContext(&savedInterFc);
    hasSavedInterFc = 1;
    loadSavedInterFc = 0;
}

void interCdfBeginFrame(int keepCdfState) {
    loadSavedInterFc = (keepCdfState != 0 && hasSavedInterFc != 0) ? 1 : 0;
}

void interCdfEndCarryFrame() {
    savedInterFc = g.ifc;
    entropy::resetInterFcCounters(&savedInterFc);
    hasSavedInterFc = 1;
    loadSavedInterFc = 0;
}

std::vector<std::uint8_t> interCdfSnapshot() {
    const std::uint8_t* p = reinterpret_cast<const std::uint8_t*>(&savedInterFc);
    return std::vector<std::uint8_t>(p, p + sizeof(savedInterFc));
}

void interCdfRestore(const std::vector<std::uint8_t>& in) {
    if (in.size() != sizeof(savedInterFc)) return;
    std::memcpy(&savedInterFc, in.data(), sizeof(savedInterFc));
    hasSavedInterFc = 1;
    loadSavedInterFc = 0;
}

}  // namespace pipeline
