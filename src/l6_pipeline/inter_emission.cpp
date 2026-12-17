// l6_pipeline inter-emission seam (M1-a4b + M1-a4c) - the only l6 TU that
// includes l7's inter_symbols.h (see inter_emission.h for why the wrapper
// exists) and the only one that includes l5's amvp.h alongside it.
#include "inter_emission.h"

#include <amvp.h>
#include <inter_symbols.h>
#include <transform.h>

#include <cstdio>
#include <cstring>

namespace pipeline {

void writeForcedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc) {
    // 1. partition NONE at the 64x64 root. The SB root's partition context is
    // derived from fresh (INVALID) above/left bytes: single 64x64 frame, root
    // is the whole SB, has_rows = has_cols = 1 (aom decodeframe.c:1309-1310,
    // 1343-1345). writePartition computes the context internally.
    entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, INVALID_NEIGHBOR_DATA,
                            INVALID_NEIGHBOR_DATA, entropy::PARTITION_NONE);
    // 2. skip = 0 at ctx 0: no above/left neighbors -> above_skip + left_skip
    // = 0 (entropy_coding.c:983-989).
    entropy::writeSkip(w, fc, 0, 0);

    // 3. the forced single-reference inter block: LAST, NEARESTMV, MV = (0,0),
    // EIGHTTAP_REGULAR, skip_mode = 0, SIMPLE_TRANSLATION. The forced decision
    // fills the block-mode carrier the same way the walk's prediction args do.
    entropy::InterMbMi mbmi{};
    mbmi.mode = entropy::NEARESTMV;
    mbmi.ref_frame[0] = LAST_FRAME;
    mbmi.ref_frame[1] = NONE_FRAME;
    mbmi.interp_filters = 0;  // EIGHTTAP_REGULAR packed y|(x<<16)
    mbmi.motion_mode = entropy::SIMPLE_TRANSLATION;
    mbmi.num_proj_ref = 0;
    mbmi.compound_idx = 0;
    mbmi.comp_group_idx = 0;
    mbmi.skip_mode = 0;
    mbmi.skip = 0;

    // The single-block neighbor state: no above, no left, zero ref counts.
    entropy::InterMbD xd{};
    xd.above_mi = nullptr;
    xd.left_mi = nullptr;
    xd.up_available = 0;
    xd.left_available = 0;
    xd.mi_stride = 16;  // 64x64 frame = 16x16 mi
    entropy::collectNeighborsRefCounts(&xd);

    // Frame 1 starts from the default inter CDFs: primary_ref_frame =
    // PRIMARY_REF_NONE and refresh_frame_context = DISABLED (design section 2.2
    // decoder invariants: aom decodeframe.c:5138, :5326).
    entropy::InterFc ifc;
    entropy::initDefaultInterFrameContext(&ifc);

    // 4. is_inter = 1 at ctx 0 (no above/left -> getIntraInterContext = 0).
    entropy::writeIsInter(w, &ifc, &xd, 1);
    // 5. reference frames: single LAST. reference_mode = SINGLE_REFERENCE emits
    // no block-level reference-mode symbol (writeRefFrames :2104-2187 only
    // writes it for REFERENCE_MODE_SELECT); the single-ref tree then writes
    // p1 = 0 (not BWDREF..ALTREF), p3 = 0 (not LAST3/GOLDEN), p4 = 0 (LAST).
    // Each context getter takes its equality branch on the zero neighbor
    // counts -> ctx 1 for all three (entropy_coding.c:2032-2089).
    entropy::writeRefFrames(w, &ifc, &xd, &mbmi, entropy::BLOCK_64X64,
                            entropy::SINGLE_REFERENCE);
    // 6. inter mode NEARESTMV at mode_ctx 0: write_inter_mode writes
    // (mode != NEWMV)=1, (mode != GLOBALMV)=1, (mode != NEARESTMV)=0 through
    // newmv_cdf[0], zeromv_cdf[0], refmv_cdf[0] (entropy_coding.c:1386-1404).
    entropy::writeInterMode(w, &ifc, mbmi.mode, 0);
}

// ---------------------------------------------------------------------------
// M1-a4c: the 2x2-of-32x32 forced-inter grid walk.
// ---------------------------------------------------------------------------
namespace {

constexpr int kGridLeaves = 4;

// The per-frame grid state (design sec 1.3: single-threaded state reset on leaf
// 0). The two carrier copies (l5 MbModeInfo grid, l7 InterMbMi/InterMbD) are
// filled from one forced LeafPlan; the InterFc and the partition above/left
// bytes run across the four leaves.
struct InterGridState {
    int active;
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
};

InterGridState g;

void resetGridState(InterGridState& s) {
    s.active = 1;
    entropy::initDefaultInterFrameContext(&s.ifc);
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
    s.intraCell.bsize = motion::amvp::BLOCK_32X32;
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
    }
    memset(s.naLAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naLAbove));
    memset(s.naLLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naLLeft));
    memset(s.naUAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naUAbove));
    memset(s.naULeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naULeft));
    memset(s.naVAbove, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naVAbove));
    memset(s.naVLeft, static_cast<int>(INVALID_NEIGHBOR_DATA), sizeof(s.naVLeft));
}

// One forced LeafPlan -> both carrier copies and the extent-filled l5 grid.
// Forced decision (a4 sec 0): LAST only, NEARESTMV, MV=(0,0),
// EIGHTTAP_REGULAR pack, skip=0, skip_mode=0, SIMPLE_TRANSLATION,
// use_intrabc=0. The 32x32 leaf at (by,bx) fills its whole 8x8 mi extent in
// the owner-pointer grid (aom set_mi_offsets; decodeframe.c:351-357).
void fillLeafCarriers(InterGridState& s, int leafIndex) {
    const int by = leafIndex / 2, bx = leafIndex % 2;
    motion::amvp::MbModeInfo& m = s.cells[leafIndex];
    m.block_mi.mode = motion::amvp::NEARESTMV;
    m.block_mi.mv[0].x = 0;
    m.block_mi.mv[0].y = 0;
    m.block_mi.mv[1].x = 0;
    m.block_mi.mv[1].y = 0;
    m.block_mi.ref_frame[0] = motion::amvp::kLastFrame;
    m.block_mi.ref_frame[1] = motion::amvp::kNoneFrame;
    m.block_mi.use_intrabc = 0;
    m.bsize = motion::amvp::BLOCK_32X32;
    m.partition = motion::amvp::PARTITION_NONE;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            s.grid[(by * 8 + r) * 16 + (bx * 8 + c)] = &m;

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

// l7 neighbor carrier for the leaf: above = (by-1,bx), left = (by,bx-1);
// NULL outside the frame. mi_stride 16 (64x64 frame = 16x16 mi).
entropy::InterMbD makeL7Xd(InterGridState& s, int leafIndex) {
    const int by = leafIndex / 2, bx = leafIndex % 2;
    entropy::InterMbD xd{};
    xd.above_mi = (by > 0) ? &s.mbmi[(by - 1) * 2 + bx] : nullptr;
    xd.left_mi = (bx > 0) ? &s.mbmi[by * 2 + bx - 1] : nullptr;
    xd.up_available = (by > 0) ? 1 : 0;
    xd.left_available = (bx > 0) ? 1 : 0;
    xd.mi_stride = 16;
    entropy::collectNeighborsRefCounts(&xd);
    return xd;
}

// l5 MacroBlockD for the leaf: tile = whole 16x16-mi frame, mi at the leaf
// origin, n4 = n8 = 8, true mb edges in 1/8-pel (set_mi_row_col
// av1_common_int.h:1361-1364: left -px*8, right (64-px-32)*8, top -py*8,
// bottom (64-py-32)*8).
motion::amvp::MacroBlockD makeL5Xd(InterGridState& s, int leafIndex) {
    const int by = leafIndex / 2, bx = leafIndex % 2;
    const int miRow = by * 8, miCol = bx * 8;
    const int px = bx * 32, py = by * 32;
    motion::amvp::MacroBlockD x{};
    x.tile.mi_row_start = 0;
    x.tile.mi_row_end = 16;
    x.tile.mi_col_start = 0;
    x.tile.mi_col_end = 16;
    x.mi_stride = 16;
    x.mi_row = miRow;
    x.mi_col = miCol;
    x.n4_w = 8;
    x.n4_h = 8;
    x.n8_w = 8;
    x.n8_h = 8;
    x.up_available = (miRow > 0) ? 1 : 0;
    x.left_available = (miCol > 0) ? 1 : 0;
    x.is_sec_rect = 0;
    x.mb_to_left_edge = -px * 8;
    x.mb_to_top_edge = -py * 8;
    x.mb_to_right_edge = (64 - px - 32) * 8;
    x.mb_to_bottom_edge = (64 - py - 32) * 8;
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

}  // namespace

void writeForcedInterGridLeaf(entropy::AomWriter* w, entropy::EcFrameContext* fc, int leafIndex) {
    if (!w || !fc || leafIndex < 0 || leafIndex >= kGridLeaves) return;
    if (leafIndex == 0) {
        resetGridState(g);
        // Root PARTITION_SPLIT at the 64x64 node: fresh above/left bytes ->
        // ctx 12 (design sec 1.2), 10 symbols.
        entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, g.pAbove[0], g.pLeft[0],
                                entropy::PARTITION_SPLIT);
    }
    const int by = leafIndex / 2, bx = leafIndex % 2;
    const int px = bx * 32, py = by * 32;
    const int miRow = py / 4, miCol = px / 4;

    // both carrier copies from one forced LeafPlan; extent-filled l5 grid
    fillLeafCarriers(g, leafIndex);
    entropy::InterMbD xdL7 = makeL7Xd(g, leafIndex);

    // Leaf PARTITION_NONE at BLOCK_32X32: context from the running above/left
    // bytes (the root SPLIT then the four leaf extents give ctx 8 for every
    // leaf; design sec 1.2). Update after the leaf.
    const int leafCtx = entropy::partitionPlaneContext(g.pAbove[miCol], g.pLeft[miRow & 15],
                                                       entropy::BLOCK_32X32);
    g.planLeafCtx[leafIndex] = leafCtx;
    entropy::writePartition(w, fc, entropy::BLOCK_32X32, 1, 1, g.pAbove[miCol],
                            g.pLeft[miRow & 15], entropy::PARTITION_NONE);
    // skip = 0 at ctx 0 (no neighbor carries skip=1; TL has no neighbors).
    entropy::writeSkip(w, fc, 0, 0);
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
    entropy::writeRefFrames(w, &g.ifc, &xdL7, &g.mbmi[leafIndex], entropy::BLOCK_32X32,
                            entropy::SINGLE_REFERENCE);
    // inter mode NEARESTMV at the derived mode_ctx: newmv=1, zeromv=1, refmv=0.
    entropy::writeInterMode(w, &g.ifc, g.mbmi[leafIndex].mode,
                            static_cast<std::int16_t>(modeCtx));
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
    resetGridState(st);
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

}  // namespace pipeline
