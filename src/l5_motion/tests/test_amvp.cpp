// AMVP1 tests: the AMVP candidate machinery of adaptive_mv_pred.c.
// Every expectation is pinned to an integer and derives from the cited
// reference line (the span is quoted in the comment above the CHECK).
#include <doctest.h>
#include <amvp.h>

using namespace motion::amvp;

namespace {

// A synthetic 4x4-mi (16x16 px) mi grid, stride 4. Cell layout row-major:
//   0  1  2  3
//   4  5  6  7
//   8  9 10 11
//  12 13 14 15
struct Grid4 {
    MbModeInfo cells[16] = {};
    // The reference's mi grid is a grid of POINTERS (MbModeInfo**, each cell
    // pointing at an MbModeInfo - adaptive_mv_pred.c:1090-1091); the fixture
    // mirrors that shape.
    MbModeInfo* grid[16] = {};

    Grid4() {
        for (int i = 0; i < 16; ++i) {
            auto& c = cells[i];
            c.block_mi.mode = NEARESTMV;
            c.block_mi.ref_frame[0] = kIntraFrame;
            c.block_mi.ref_frame[1] = kNoneFrame;
            c.block_mi.use_intrabc = 0;
            c.bsize = BLOCK_8X8;
            c.partition = PARTITION_NONE;
            grid[i] = &cells[i];
        }
    }

    // Makes cell (r, c) an inter block on rf with the given mv.
    void inter(int r, int c, int rf0, int rf1, int mvx, int mvy, int mode = NEARESTMV) {
        MbModeInfo& m = cells[r * 4 + c];
        m.block_mi.mode = mode;
        m.block_mi.ref_frame[0] = rf0;
        m.block_mi.ref_frame[1] = rf1;
        m.block_mi.mv[0].x = static_cast<std::int16_t>(mvx);
        m.block_mi.mv[0].y = static_cast<std::int16_t>(mvy);
    }

    Av1Common cm() const {
        Av1Common c{};
        c.mi_rows = 4;
        c.mi_cols = 4;
        c.mi_stride = 4;
        for (int i = 0; i < kRefFrames; ++i) {
            c.ref_frame_sign_bias[i] = 0;
        }
        return c;
    }

    // The xd carrier for the block at (1,1), 8x8 (n8 = 2, n4 = 2).
    MacroBlockD xd11() {
        MacroBlockD x{};
        x.tile.mi_row_start = 0;
        x.tile.mi_row_end = 4;
        x.tile.mi_col_start = 0;
        x.tile.mi_col_end = 4;
        x.mi_stride = 4;
        x.mi_row = 1;
        x.mi_col = 1;
        x.n4_w = 2;
        x.n4_h = 2;
        x.n8_w = 2;
        x.n8_h = 2;
        x.up_available = 1;
        x.left_available = 1;
        x.is_sec_rect = 0;
        // coding_unit.h / svt_aom_init_xd (adaptive_mv_pred.c:1054-1057):
        // mb_to_top = -GET_MV_SUBPEL(mi_row*MI_SIZE) = -32,
        // mb_to_bottom = GET_MV_SUBPEL((mi_rows - bh - mi_row)*MI_SIZE) = 32,
        // left/right mirrored.
        x.mb_to_top_edge = -32;
        x.mb_to_bottom_edge = 32;
        x.mb_to_left_edge = -32;
        x.mb_to_right_edge = 32;
        x.mi = &grid[1 * 4 + 1];
        return x;
    }
};

// A 16x16-mi (64x64 px) grid, for the outer-offset / light-ctx scans.
struct Grid16 {
    MbModeInfo cells[256] = {};
    MbModeInfo* grid[256] = {};

    Grid16() {
        for (int i = 0; i < 256; ++i) {
            auto& c = cells[i];
            c.block_mi.mode = NEARESTMV;
            c.block_mi.ref_frame[0] = kIntraFrame;
            c.block_mi.ref_frame[1] = kNoneFrame;
            c.block_mi.use_intrabc = 0;
            c.bsize = BLOCK_8X8;
            c.partition = PARTITION_NONE;
            grid[i] = &cells[i];
        }
    }

    void inter(int r, int c, int rf0, int rf1, int mvx, int mvy) {
        MbModeInfo& m = cells[r * 16 + c];
        m.block_mi.mode = NEARESTMV;
        m.block_mi.ref_frame[0] = rf0;
        m.block_mi.ref_frame[1] = rf1;
        m.block_mi.mv[0].x = static_cast<std::int16_t>(mvx);
        m.block_mi.mv[0].y = static_cast<std::int16_t>(mvy);
    }

    Av1Common cm() const {
        Av1Common c{};
        c.mi_rows = 16;
        c.mi_cols = 16;
        c.mi_stride = 16;
        for (int i = 0; i < kRefFrames; ++i) {
            c.ref_frame_sign_bias[i] = 0;
        }
        return c;
    }

    // The xd carrier for the block at (3,3), 8x8.
    MacroBlockD xd33() {
        MacroBlockD x{};
        x.tile.mi_row_start = 0;
        x.tile.mi_row_end = 16;
        x.tile.mi_col_start = 0;
        x.tile.mi_col_end = 16;
        x.mi_stride = 16;
        x.mi_row = 3;
        x.mi_col = 3;
        x.n4_w = 2;
        x.n4_h = 2;
        x.n8_w = 2;
        x.n8_h = 2;
        x.up_available = 1;
        x.left_available = 1;
        x.is_sec_rect = 0;
        // init_xd edges at mi (3,3), bw=bh=2 mi: mb_to_top = -(3*4*8) = -96,
        // bottom = ((16-2-3)*4)*8 = 352, left = -96, right = 352.
        x.mb_to_top_edge = -96;
        x.mb_to_bottom_edge = 352;
        x.mb_to_left_edge = -96;
        x.mb_to_right_edge = 352;
        x.mi = &grid[3 * 16 + 3];
        return x;
    }
};

Mv mvOf(int x, int y) {
    Mv m{};
    m.x = static_cast<std::int16_t>(x);
    m.y = static_cast<std::int16_t>(y);
    return m;
}

}  // namespace

// ===========================================================================
// A1: MV primitives
// ===========================================================================

TEST_CASE("clampMv clamps both components into the box") {
    // mv.h:70-73: mv->x = clamp(mv->x, min_col, max_col); mv->y likewise.
    Mv m = mvOf(100, 50);
    clampMv(&m, 0, 7, -3, 3);
    CHECK(m.x == 7);
    CHECK(m.y == 3);
    Mv n = mvOf(-100, -50);
    clampMv(&n, 0, 7, -3, 3);
    CHECK(n.x == 0);
    CHECK(n.y == -3);
}

TEST_CASE("lowerMvPrecision drops the bottom bit only when allow_hp is 0") {
    // inter_prediction.h:207-213: x = (x + (x < 0)) & ~1 (and y likewise);
    // allow_hp returns early.
    Mv a = mvOf(5, 4);
    lowerMvPrecision(&a, 0);
    CHECK(a.x == 4);
    CHECK(a.y == 4);
    Mv b = mvOf(-5, -4);
    lowerMvPrecision(&b, 0);
    CHECK(b.x == -4);
    CHECK(b.y == -4);
    Mv c = mvOf(5, -5);
    lowerMvPrecision(&c, 1);
    CHECK(c.x == 5);
    CHECK(c.y == -5);
}

TEST_CASE("integerMvPrecision rounds to the nearest multiple of 8, ties toward zero") {
    // inter_prediction.h:201-205: x = (x + 3 + (x < 0)) & ~7.
    CHECK(([x = mvOf(4, 4)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == 0);
    CHECK(([x = mvOf(5, 4)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == 8);
    CHECK(([x = mvOf(7, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == 8);
    CHECK(([x = mvOf(8, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == 8);
    CHECK(([x = mvOf(-4, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == 0);
    CHECK(([x = mvOf(-5, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == -8);
    CHECK(([x = mvOf(-8, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == -8);
    CHECK(([x = mvOf(-9, 8)]() mutable {
        integerMvPrecision(&x);
        return x.x;
    }()) == -8);
}

TEST_CASE("clampMvRef bounds to the block's clamp box") {
    // adaptive_mv_pred.c:49-55 + inter_prediction.h:31 (MV_BORDER = 128):
    // left = mb_to_left - bw*8 - 128 etc. A full-frame 64x64 block at (0,0)
    // of a 64x64 frame has zero edges: box = [-640, 640] for bw = 64.
    MacroBlockD x{};
    x.mb_to_left_edge = 0;
    x.mb_to_right_edge = 0;
    x.mb_to_top_edge = 0;
    x.mb_to_bottom_edge = 0;
    Mv m = mvOf(700, -700);
    clampMvRef(&m, 64, 64, &x);
    CHECK(m.x == 640);
    CHECK(m.y == -640);
    Mv z = mvOf(0, 0);
    clampMvRef(&z, 64, 64, &x);
    CHECK(z.x == 0);
    CHECK(z.y == 0);
    // The setup_ref_mv_list call form: bw = xd->n8_w << MI_SIZE_LOG2
    // (adaptive_mv_pred.c:965). An 8x8 block (n8_w = 2 -> bw = 8) at mi (2,0)
    // of a 16x4-mi frame: x box [-64-64-128, 192+64+128] = [-256, 384],
    // y box [0-64-128, 0+64+128] = [-192, 192] (init_xd arithmetic).
    MacroBlockD y{};
    y.mb_to_left_edge = -64;
    y.mb_to_right_edge = 192;
    y.mb_to_top_edge = 0;
    y.mb_to_bottom_edge = 0;
    Mv q = mvOf(400, -300);
    clampMvRef(&q, 8, 8, &y);
    CHECK(q.x == 384);
    CHECK(q.y == -192);
}

TEST_CASE("MV_BORDER and INVALID_MV are the reference constants") {
    // inter_prediction.h:31 and mv.h:21.
    CHECK(kMvBorder == 128);
    CHECK(kInvalidMv == 0x80008000u);
}

// ===========================================================================
// A2: MV projection + precision conversion
// ===========================================================================

TEST_CASE("getMvProjection clamps den and num to MAX_FRAME_DISTANCE") {
    // inter_prediction.h:215-224 + inter_prediction.c:32-34 (div_mult) +
    // definitions.h:383-384 (MAX_FRAME_DISTANCE = 31). den 36 -> 31,
    // div_mult[31] = 528: row = RPOTS(-8*31*528, 14) = -8, col = +8.
    Mv ref = mvOf(8, -8);
    Mv out{};
    getMvProjection(&out, ref, 31, 36);
    CHECK(out.x == 8);
    CHECK(out.y == -8);
    Mv out2{};
    getMvProjection(&out2, ref, 31, 31);
    CHECK(out2.x == 8);
    CHECK(out2.y == -8);
    // num = -100 clamps to -31.
    Mv ref2 = mvOf(8, 8);
    Mv out3{};
    getMvProjection(&out3, ref2, -100, 31);
    CHECK(out3.x == -8);
    CHECK(out3.y == -8);
}

TEST_CASE("getMvProjection clamps to MV_LOW+1 / MV_UPP-1") {
    // inter_prediction.h:220-224: clamp_min = MV_LOW + 1 = -16383,
    // clamp_max = MV_UPP - 1 = 16383 (cabac_context_model.h:197-199).
    // ref 8000, num 31, den 3 (div_mult[3] = 5461):
    // 8000*31*5461 = 1,354,328,000 -> RPOTS(.., 14) = 82662 -> clamps to 16383.
    Mv ref = mvOf(8000, 8000);
    Mv out{};
    getMvProjection(&out, ref, 31, 3);
    CHECK(out.x == 16383);
    CHECK(out.y == 16383);
    // ref 10, num -3, den 3: -10*5461 = RPOTS -> -10 (no clamp).
    Mv ref2 = mvOf(10, 10);
    Mv out2{};
    getMvProjection(&out2, ref2, -3, 3);
    CHECK(out2.x == -10);
    CHECK(out2.y == -10);
    // The lower clamp needs its own probe: ref -8000, num 31, den 3 -> -82662
    // -> clamps to MV_LOW + 1 = -16383. A clamp_min of plain MV_LOW (-16384)
    // survives the upper-clamp fixtures above.
    Mv ref3 = mvOf(-8000, -8000);
    Mv out3{};
    getMvProjection(&out3, ref3, 31, 3);
    CHECK(out3.x == -16383);
    CHECK(out3.y == -16383);
}

TEST_CASE("convertToTransPrec matches the reference shifts") {
    // utility.h:217-223: allow_hp: RPOTS(coor, WARPEDMODEL_PREC_BITS - 3) =
    // RPOTS(coor, 13); else RPOTS(coor, 14) * 2.
    CHECK(convertToTransPrec(1, 8192) == 1);
    CHECK(convertToTransPrec(1, -8192) == -1);
    CHECK(convertToTransPrec(1, 100) == 0);
    CHECK(convertToTransPrec(0, 8192) == 2);
    CHECK(convertToTransPrec(0, -8192) == -2);
}

// ===========================================================================
// A3: ref-frame maps
// ===========================================================================

TEST_CASE("av1SetRefFrame expands single types and the 21 compound rows") {
    // inter_prediction.h:487-496 + ref_frame_map :461-485. All SEVEN single
    // types and all 21 compound rows, transcribed from the reference table
    // in its own order.
    int rf[2] = {0, 0};
    static const int singles[7] = {kLastFrame,    kLast2Frame,  kLast3Frame, kGoldenFrame,
                                   kBwdrefFrame,  kAltref2Frame, kAltrefFrame};
    for (int s = 0; s < 7; ++s) {
        av1SetRefFrame(rf, (std::int8_t)singles[s]);
        CHECK(rf[0] == singles[s]);
        CHECK(rf[1] == kNoneFrame);
    }
    static const int comp[21][2] = {
        {kLastFrame, kBwdrefFrame},   {kLast2Frame, kBwdrefFrame},  {kLast3Frame, kBwdrefFrame},
        {kGoldenFrame, kBwdrefFrame}, {kLastFrame, kAltref2Frame},  {kLast2Frame, kAltref2Frame},
        {kLast3Frame, kAltref2Frame}, {kGoldenFrame, kAltref2Frame}, {kLastFrame, kAltrefFrame},
        {kLast2Frame, kAltrefFrame},  {kLast3Frame, kAltrefFrame},  {kGoldenFrame, kAltrefFrame},
        {kLastFrame, kLast2Frame},    {kLastFrame, kLast3Frame},    {kLastFrame, kGoldenFrame},
        {kBwdrefFrame, kAltrefFrame}, {kLast2Frame, kLast3Frame},   {kLast2Frame, kGoldenFrame},
        {kLast3Frame, kGoldenFrame},  {kBwdrefFrame, kAltref2Frame}, {kAltref2Frame, kAltrefFrame},
    };
    for (int c = 0; c < 21; ++c) {
        av1SetRefFrame(rf, (std::int8_t)(kTotalRefsPerFrame + c));
        CHECK(rf[0] == comp[c][0]);
        CHECK(rf[1] == comp[c][1]);
    }
}

TEST_CASE("getListIdx and getRefFrameIdx match the reference tables") {
    // inter_prediction.h:505-515.
    CHECK(getListIdx(1) == 0);
    CHECK(getListIdx(4) == 0);
    CHECK(getListIdx(5) == 1);
    CHECK(getListIdx(7) == 1);
    CHECK(getRefFrameIdx(1) == 0);
    CHECK(getRefFrameIdx(2) == 1);
    CHECK(getRefFrameIdx(3) == 2);
    CHECK(getRefFrameIdx(4) == 3);
    CHECK(getRefFrameIdx(5) == 0);
    CHECK(getRefFrameIdx(6) == 1);
    CHECK(getRefFrameIdx(7) == 2);
}

TEST_CASE("av1RefFrameType resolves singles, uni-compound and fwd*bwd pairs") {
    // inter_prediction.h:447-459 + comp_ref0/1 :396-426.
    int single[2] = {kLastFrame, kNoneFrame};
    CHECK(av1RefFrameType(single) == kLastFrame);
    int lastBwd[2] = {kLastFrame, kBwdrefFrame};
    CHECK(av1RefFrameType(lastBwd) == kTotalRefsPerFrame + 0);  // 8
    int last2Alt[2] = {kLast2Frame, kAltrefFrame};
    CHECK(av1RefFrameType(last2Alt) == kTotalRefsPerFrame + 1 + 2 * kFwdRefs);  // 17
    int last3Golden[2] = {kLast3Frame, kGoldenFrame};
    CHECK(av1RefFrameType(last3Golden) == kTotalRefsPerFrame + kFwdRefs * kBwdRefs + 6);  // 26
    int alt2Alt[2] = {kAltref2Frame, kAltrefFrame};
    CHECK(av1RefFrameType(alt2Alt) == kTotalRefsPerFrame + kFwdRefs * kBwdRefs + 8);  // 28
    int bwdAlt[2] = {kBwdrefFrame, kAltrefFrame};
    CHECK(av1RefFrameType(bwdAlt) == kTotalRefsPerFrame + kFwdRefs * kBwdRefs + 3);  // 23
}

// ===========================================================================
// A4: block/mi geometry tables + centers
// ===========================================================================

TEST_CASE("block geometry tables are the reference transcriptions") {
    // common_utils.c:286-290 (block_size_wide/high) and :292-293
    // (mi_size_wide/high): the full 22-row domain, exact.
    const std::uint8_t wide[] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                 64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
    const std::uint8_t high[] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                 32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};
    const std::uint8_t miW[] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
    const std::uint8_t miH[] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};
    for (int i = 0; i < BLOCK_SIZES_ALL; ++i) {
        CHECK(kBlockSizeWide[i] == wide[i]);
        CHECK(kBlockSizeHigh[i] == high[i]);
        CHECK(kMiSizeWide[i] == miW[i]);
        CHECK(kMiSizeHigh[i] == miH[i]);
    }
}

TEST_CASE("div_mult is the reference table") {
    // inter_prediction.c:32-34.
    const int d[] = {0,    16384, 8192, 5461, 4096, 3276, 2730, 2340, 2048, 1820, 1638,
                     1489, 1365,  1260, 1170, 1092, 1024, 963,  910,  862,  819,  780,
                     744,  712,   682,  655,  630,  606,  585,  564,  546,  528};
    for (int i = 0; i < 32; ++i) {
        CHECK(kDivMult[i] == d[i]);
    }
}

TEST_CASE("block centers are mi*size + half - 1") {
    // adaptive_mv_pred.c:973-981.
    CHECK(blockCenterX(3, BLOCK_16X16) == 19);  // 3*4 + 16/2 - 1
    CHECK(blockCenterY(2, BLOCK_8X8) == 11);
    CHECK(blockCenterX(0, BLOCK_128X128) == 63);
}

// ===========================================================================
// A5: the stack add core
// ===========================================================================

TEST_CASE("addRefMvCandidate single ref: add, dedup, newmv and match counts") {
    // adaptive_mv_pred.c:57-128 (single branch :66-94).
    const int rf[2] = {kLastFrame, kNoneFrame};
    MbModeInfo cand{};
    cand.bsize = BLOCK_8X8;
    cand.partition = PARTITION_NONE;
    cand.block_mi.mode = NEARESTMV;
    cand.block_mi.ref_frame[0] = kLastFrame;
    cand.block_mi.ref_frame[1] = kNoneFrame;
    cand.block_mi.mv[0] = mvOf(10, 20);
    WarpedMotionParams gm[8];
    for (auto& g : gm) {
        g.wmtype = IDENTITY;
        g.wmmat[0] = 0;
        g.wmmat[1] = 0;
        g.wmmat[2] = 1 << kWarpedModelPrecBits;
        g.wmmat[3] = 0;
        g.wmmat[4] = 0;
        g.wmmat[5] = 1 << kWarpedModelPrecBits;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    addRefMvCandidate(cand, rf, &count, &match, &newmv, stack, 4, gmMv, gm, 2);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == 10);
    CHECK(stack[0].this_mv.y == 20);
    CHECK(stack[0].weight == 8);  // weight * len = 2 * 4
    CHECK(match == 1);
    CHECK(newmv == 0);
    // Second candidate, same mv, NEWMV: dedup (weight accumulates) (:77-88),
    // newmv_count increments (:89-91).
    MbModeInfo cand2 = cand;
    cand2.block_mi.mode = NEWMV;
    addRefMvCandidate(cand2, rf, &count, &match, &newmv, stack, 4, gmMv, gm, 2);
    CHECK(count == 1);
    CHECK(stack[0].weight == 16);
    CHECK(match == 2);
    CHECK(newmv == 1);
}

TEST_CASE("addRefMvCandidate uses the gm candidate for global mv blocks") {
    // adaptive_mv_pred.c:71-75 + inter_prediction.h:382-388
    // (is_global_mv_block: GLOBALMV mode && type > TRANSLATION && bsize
    // allows motion variation).
    const int rf[2] = {kLastFrame, kNoneFrame};
    MbModeInfo cand{};
    cand.bsize = BLOCK_8X8;
    cand.partition = PARTITION_NONE;
    cand.block_mi.mode = GLOBALMV;
    cand.block_mi.ref_frame[0] = kLastFrame;
    cand.block_mi.ref_frame[1] = kNoneFrame;
    cand.block_mi.mv[0] = mvOf(10, 20);
    WarpedMotionParams gm[8];
    for (auto& g : gm) {
        g.wmtype = IDENTITY;
        g.wmmat[0] = 0;
        g.wmmat[1] = 0;
        g.wmmat[2] = 1 << kWarpedModelPrecBits;
        g.wmmat[3] = 0;
        g.wmmat[4] = 0;
        g.wmmat[5] = 1 << kWarpedModelPrecBits;
    }
    gm[kLastFrame].wmtype = ROTZOOM;
    Mv gmMv[2] = {mvOf(100, 50), mvOf(0, 0)};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    addRefMvCandidate(cand, rf, &count, &match, &newmv, stack, 4, gmMv, gm, 2);
    CHECK(stack[0].this_mv.x == 100);
    CHECK(stack[0].this_mv.y == 50);
    CHECK(newmv == 0);  // GLOBALMV is not a newmv mode (mode_decision.c:274-277)
    // TRANSLATION (1) does NOT trip the gate: the block mv is used.
    gm[kLastFrame].wmtype = TRANSLATION;
    CandidateMv stack2[kMaxRefMvStackSize] = {};
    std::uint8_t count2 = 0, match2 = 0, newmv2 = 0;
    addRefMvCandidate(cand, rf, &count2, &match2, &newmv2, stack2, 4, gmMv, gm, 2);
    CHECK(stack2[0].this_mv.x == 10);
    CHECK(stack2[0].this_mv.y == 20);
}

TEST_CASE("addRefMvCandidate skips intra candidates") {
    // adaptive_mv_pred.c:61-63: !is_inter_block returns early (for intrabc).
    const int rf[2] = {kLastFrame, kNoneFrame};
    MbModeInfo cand{};
    cand.bsize = BLOCK_8X8;
    cand.partition = PARTITION_NONE;
    cand.block_mi.mode = DC_PRED;
    cand.block_mi.ref_frame[0] = kIntraFrame;
    cand.block_mi.ref_frame[1] = kNoneFrame;
    WarpedMotionParams gm[8];
    for (auto& g : gm) {
        g.wmtype = IDENTITY;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    addRefMvCandidate(cand, rf, &count, &match, &newmv, stack, 4, gmMv, gm, 2);
    CHECK(count == 0);
    CHECK(match == 0);
    CHECK(newmv == 0);
}

TEST_CASE("addRefMvCandidate compound: pair dedup and mismatch skip") {
    // adaptive_mv_pred.c:95-127 (compound branch).
    const int rf[2] = {kLastFrame, kBwdrefFrame};
    MbModeInfo cand{};
    cand.bsize = BLOCK_8X8;
    cand.partition = PARTITION_NONE;
    cand.block_mi.mode = NEAR_NEARMV;
    cand.block_mi.ref_frame[0] = kLastFrame;
    cand.block_mi.ref_frame[1] = kBwdrefFrame;
    cand.block_mi.mv[0] = mvOf(10, 20);
    cand.block_mi.mv[1] = mvOf(30, 40);
    WarpedMotionParams gm[8];
    for (auto& g : gm) {
        g.wmtype = IDENTITY;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    addRefMvCandidate(cand, rf, &count, &match, &newmv, stack, 4, gmMv, gm, 2);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == 10);
    CHECK(stack[0].this_mv.y == 20);
    CHECK(stack[0].comp_mv.x == 30);
    CHECK(stack[0].comp_mv.y == 40);
    CHECK(stack[0].weight == 8);
    CHECK(match == 1);
    CHECK(newmv == 0);
    // A compound candidate with a mismatching second ref is skipped
    // (:97: ref_frame[0] == rf[0] && ref_frame[1] == rf[1]).
    MbModeInfo cand2 = cand;
    cand2.block_mi.ref_frame[1] = kAltrefFrame;
    CandidateMv stack2[kMaxRefMvStackSize] = {};
    std::uint8_t count2 = 0, match2 = 0, newmv2 = 0;
    addRefMvCandidate(cand2, rf, &count2, &match2, &newmv2, stack2, 4, gmMv, gm, 2);
    CHECK(count2 == 0);
    CHECK(match2 == 0);
}

TEST_CASE("getBlockMv returns the indexed block mv") {
    // adaptive_mv_pred.c:40-42.
    MbModeInfo cand{};
    cand.block_mi.mv[0] = mvOf(1, 2);
    cand.block_mi.mv[1] = mvOf(3, 4);
    CHECK(getBlockMv(cand, 0).x == 1);
    CHECK(getBlockMv(cand, 1).x == 3);
}

// ===========================================================================
// A6 + A9: the scans and the builder driver
// ===========================================================================

TEST_CASE("scanRowMbmi weights the above candidate by weight*len") {
    // adaptive_mv_pred.c:130-184 with max_row_offset = -1, row_offset = -1:
    // inc = MIN(1, 2) = 1 -> weight = MAX(2, 1) = 2; len = MIN(n8, n8) = 2.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kNoneFrame};
    WarpedMotionParams gm[8];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    std::int32_t processedRows = 0;
    scanRowMbmi(cm, x, 1, rf, -1, stack, &count, &match, &newmv, gmMv, gm, -1, &processedRows);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == 5);
    CHECK(stack[0].this_mv.y == 7);
    CHECK(stack[0].weight == 4);  // 2 * 2
    CHECK(match == 1);
    CHECK(newmv == 0);
    CHECK(processedRows == 1);
}

TEST_CASE("scanColMbmi weights the left candidate the same way") {
    // adaptive_mv_pred.c:186-239.
    Grid4 g;
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kNoneFrame};
    WarpedMotionParams gm[8];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0, match = 0, newmv = 0;
    std::int32_t processedCols = 0;
    scanColMbmi(cm, x, 1, rf, -1, stack, &count, &match, &newmv, gmMv, gm, -1, &processedCols);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == 3);
    CHECK(stack[0].this_mv.y == 4);
    CHECK(stack[0].weight == 4);
    CHECK(match == 1);
    CHECK(processedCols == 1);
}

TEST_CASE("scanBlkMbmi adds the inside candidate with the 8x8 weight") {
    // adaptive_mv_pred.c:241-264: len = mi_size_wide[BLOCK_8X8] = 2,
    // weight = 2 -> weight*len = 4; outside candidates are skipped.
    Grid4 g;
    g.inter(0, 3, kLastFrame, kNoneFrame, 9, 9);
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kNoneFrame};
    WarpedMotionParams gm[8];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
    }
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t match = 0, newmv = 0, count = 0;
    scanBlkMbmi(x, 1, 1, rf, -1, 2, stack, &match, &newmv, gmMv, gm, &count);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == 9);
    CHECK(stack[0].weight == 4);
    // The top-left diagonal of an interior block IS inside; an intra there
    // is skipped by addRefMvCandidate.
    MacroBlockD x2 = g.xd11();
    CandidateMv stack2[kMaxRefMvStackSize] = {};
    std::uint8_t match2 = 0, newmv2 = 0, count2 = 0;
    scanBlkMbmi(x2, 1, 1, rf, -1, -1, stack2, &match2, &newmv2, gmMv, gm, &count2);
    CHECK(count2 == 0);
}

TEST_CASE("hasTopRight follows the mask and rect rules") {
    // adaptive_mv_pred.c:266-325.
    Grid4 g;
    MacroBlockD base = g.xd11();
    // A 64x64 SB root block (bs = 16): mask_row = mask_col = 0 -> 1.
    MacroBlockD x = base;
    x.n8_w = 16;
    x.n8_h = 16;
    CHECK(hasTopRight(BLOCK_64X64, x, 0, 0, 16) == 1);
    // The bottom-right leaf of a 64x64 split into four 32x32s (bs = 8 at
    // mi (8,8)): mask 8&8 -> 0.
    x.n8_w = 8;
    x.n8_h = 8;
    CHECK(hasTopRight(BLOCK_64X64, x, 8, 8, 8) == 0);
    // A horizontal rectangle with is_sec_rect = 0 never has a top right
    // (:274-278) - BLOCK_64X16 second row.
    MacroBlockD h = base;
    h.n8_w = 4;
    h.n8_h = 1;
    h.is_sec_rect = 1;
    CHECK(hasTopRight(BLOCK_64X64, h, 1, 1, 4) == 0);
    // A non-sec horizontal rectangle falls through to the mask logic
    // (:288-311). At mi (4,0): mask_row = 4, mask_col = 0 -> has_tr = 1;
    // the while loop breaks on mask_col & bs = 0.
    MacroBlockD h2 = base;
    h2.n8_w = 4;
    h2.n8_h = 1;
    h2.is_sec_rect = 0;
    CHECK(hasTopRight(BLOCK_64X64, h2, 4, 0, 4) == 1);
    // The left hand of two vertical rectangles always has a top right
    // (:282-286).
    MacroBlockD v = base;
    v.n8_w = 1;
    v.n8_h = 4;
    v.is_sec_rect = 0;
    CHECK(hasTopRight(BLOCK_64X64, v, 1, 1, 4) == 1);
    // bs beyond the SB span is 0 (:268-270).
    CHECK(hasTopRight(BLOCK_64X64, x, 0, 0, 32) == 0);
    // The PARTITION_VERT_A quirk (:316-322): an 8x8 block at mi (2,0) in a
    // VERT_A partition loses its top right (mask_row & bs = 2 & 2 != 0),
    // while the same block under PARTITION_NONE keeps it.
    Grid16 g16;
    MacroBlockD va = g16.xd33();
    va.mi = &g16.grid[2 * 16 + 0];
    va.n8_w = 2;
    va.n8_h = 2;
    va.is_sec_rect = 0;
    va.mi[0]->partition = PARTITION_VERT_A;
    CHECK(hasTopRight(BLOCK_64X64, va, 2, 0, 2) == 0);
    va.mi[0]->partition = PARTITION_NONE;
    CHECK(hasTopRight(BLOCK_64X64, va, 2, 0, 2) == 1);
}

TEST_CASE("sortMvpTable is a stable-weight bubble to the top") {
    // adaptive_mv_pred.c:450-465: while (len > 0) .. nr_len bubble.
    CandidateMv stack[kMaxRefMvStackSize] = {};
    stack[0] = {mvOf(1, 1), Mv{}, 2};
    stack[1] = {mvOf(2, 2), Mv{}, 8};
    stack[2] = {mvOf(3, 3), Mv{}, 4};
    stack[3] = {mvOf(4, 4), Mv{}, 8};
    std::uint8_t count = 4;
    sortMvpTable(stack, &count);
    CHECK(count == 4);
    CHECK(stack[0].this_mv.x == 2);
    CHECK(stack[1].this_mv.x == 4);
    CHECK(stack[2].this_mv.x == 3);
    CHECK(stack[3].this_mv.x == 1);
}

TEST_CASE("getRelativeDist folds the order-hint distance into signed range") {
    // adaptive_mv_pred.c:335-350.
    OrderHintInfo oh{};
    oh.enable_order_hint = 0;
    oh.order_hint_bits = 4;
    CHECK(getRelativeDist(oh, 5, 2) == 0);
    oh.enable_order_hint = 1;
    CHECK(getRelativeDist(oh, 5, 2) == 3);
    CHECK(getRelativeDist(oh, 2, 5) == -3);
    CHECK(getRelativeDist(oh, 0, 15) == 1);  // wraps to +1
    oh.order_hint_bits = 5;
    CHECK(getRelativeDist(oh, 0, 31) == 1);
}

TEST_CASE("findValidRow/ColOffset clamp to the tile") {
    // adaptive_mv_pred.c:327-333.
    TileInfo t{0, 4, 0, 4};
    CHECK(findValidRowOffset(t, 1, -6) == -1);
    CHECK(findValidColOffset(t, 1, -6) == -1);
    TileInfo t16{0, 16, 0, 16};
    CHECK(findValidRowOffset(t16, 3, -6) == -3);
    CHECK(findValidColOffset(t16, 3, -6) == -3);
}

TEST_CASE("isInside tests the tile bounds") {
    // adaptive_mv_pred.c:44-47.
    TileInfo t{0, 4, 0, 4};
    CHECK(isInside(t, 1, 1, -1, 0) == 1);
    CHECK(isInside(t, 1, 1, -1, 2) == 1);
    CHECK(isInside(t, 1, 1, -1, 3) == 0);
    CHECK(isInside(t, 1, 1, 3, 0) == 0);  // mi_row + 3 = 4 >= mi_row_end (exclusive)
    CHECK(isInside(t, 1, 1, 4, 0) == 0);
}

TEST_CASE("setupRefMvList end-to-end: the 3-neighbor grid, MFMV off") {
    // adaptive_mv_pred.c:651-971 over the Grid4 fixture: ROW-1 adds {5,7}
    // (weight 4), COL-1 adds {3,4} (4), top-right adds {9,9} (4); REF_CAT_LEVEL
    // (640) lifts the three; top-left is intra; row3/col3 skipped
    // (|row_offset| = 3 > |max_row_offset| = 1); nearest_match = 2 with
    // newmv 0 -> mode_ctx = 5 | (5 << 4) = 85; light scan skipped (count >= 2);
    // clamp leaves the small mvs inside the +/-224 box.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    g.inter(0, 3, kLastFrame, kNoneFrame, 9, 9);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    WarpedMotionParams gm[8];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
        p.wmmat[0] = 0;
        p.wmmat[1] = 0;
        p.wmmat[2] = 1 << kWarpedModelPrecBits;
        p.wmmat[3] = 0;
        p.wmmat[4] = 0;
        p.wmmat[5] = 1 << kWarpedModelPrecBits;
    }
    Mv gmMv[2] = {};
    MvRefSetup setup{};
    setup.sbSize = BLOCK_64X64;
    setup.useRefFrameMvs = 0;
    setup.allowHighPrecisionMv = 1;
    setup.sb64SqNo4xnGeom = 0;
    setup.tplMvs = nullptr;
    setup.curOrderHint = 0;
    for (int l = 0; l < 2; ++l) {
        for (int i = 0; i < 4; ++i) {
            setup.refOrderHints[l][i] = 0;
        }
    }
    setup.orderHintInfo.enable_order_hint = 0;
    setup.orderHintInfo.order_hint_bits = 4;
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0;
    std::int16_t modeCtx = 0;
    Mv mvRef0[64] = {};
    setupRefMvList(setup, cm, x, kLastFrame, &count, stack, gmMv, gm, 1, 1, 0, mvRef0, &modeCtx);
    CHECK(count == 3);
    CHECK(stack[0].this_mv.x == 5);
    CHECK(stack[0].this_mv.y == 7);
    CHECK(stack[0].weight == 4 + kRefCatLevel);
    CHECK(stack[1].this_mv.x == 3);
    CHECK(stack[1].this_mv.y == 4);
    CHECK(stack[1].weight == 4 + kRefCatLevel);
    CHECK(stack[2].this_mv.x == 9);
    CHECK(stack[2].this_mv.y == 9);
    CHECK(stack[2].weight == 4 + kRefCatLevel);
    CHECK(modeCtx == 85);
}

TEST_CASE("setupRefMvList with MFMV: tpl candidates join with weight 2") {
    // adaptive_mv_pred.c:756-860 + add_tpl_ref_mv :352-447. The block at
    // (1,1) with n4 = 2: the main tpl loop steps blk_row AND blk_col by 2
    // over ends of 2, so ONLY the (0,0) unit is visited - tpl[0], INVALID
    // (is_available = 0 -> GLOBALMV bit 8 set). Both tpl candidates come
    // from the extension samples: {2,-2} is outside the SB border
    // (check_sb_border: col 1-2 = -1 -> skipped), {2,2} hits tpl[3] (the
    // (1,1) tpl-grid unit) projecting {24,30} (RPOTS(48*2*4096, 14) = 24.5
    // -> 24) added weight 2, and {0,2} hits tpl[1] (the (0,1) tpl-grid
    // unit) projecting {100,100} (div_mult[2]: 100*2*8192 >> 14 = 100)
    // added weight 2. Nothing dedups - each projection is new.
    // mode_ctx gains the GLOBALMV bit: 85 | 8 = 93.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    g.inter(0, 3, kLastFrame, kNoneFrame, 9, 9);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    TplMvRef tpl[4] = {};
    tpl[0].mfmv0 = mvOf(0, 0);
    tpl[0].mfmv0.as_int = kInvalidMv;
    tpl[1].mfmv0 = mvOf(100, 100);
    tpl[1].ref_frame_offset = 2;
    tpl[2].mfmv0 = mvOf(0, 0);
    tpl[2].mfmv0.as_int = kInvalidMv;
    tpl[3].mfmv0 = mvOf(48, 60);  // RPOTS(48*2*4096, 14) = 24.5 -> 24; 50 would give exactly 25
    tpl[3].ref_frame_offset = 4;
    WarpedMotionParams gm[8];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
        p.wmmat[0] = 0;
        p.wmmat[1] = 0;
        p.wmmat[2] = 1 << kWarpedModelPrecBits;
        p.wmmat[3] = 0;
        p.wmmat[4] = 0;
        p.wmmat[5] = 1 << kWarpedModelPrecBits;
    }
    Mv gmMv[2] = {};
    MvRefSetup setup{};
    setup.sbSize = BLOCK_64X64;
    setup.useRefFrameMvs = 1;
    setup.allowHighPrecisionMv = 1;
    setup.sb64SqNo4xnGeom = 0;
    setup.tplMvs = tpl;
    setup.curOrderHint = 4;  // cur_offset_0 = dist(4, refOrderHints[0][0]=2) = +2
    setup.refOrderHints[0][0] = 2;
    setup.orderHintInfo.enable_order_hint = 1;
    setup.orderHintInfo.order_hint_bits = 4;
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0;
    std::int16_t modeCtx = 0;
    Mv mvRef0[64] = {};
    setupRefMvList(setup, cm, x, kLastFrame, &count, stack, gmMv, gm, 1, 1, 0, mvRef0, &modeCtx);
    CHECK(count == 5);
    CHECK(stack[0].this_mv.x == 5);
    CHECK(stack[0].weight == 4 + kRefCatLevel);
    CHECK(stack[1].this_mv.x == 3);
    CHECK(stack[2].this_mv.x == 9);
    CHECK(stack[3].this_mv.x == 24);
    CHECK(stack[3].this_mv.y == 30);
    CHECK(stack[3].weight == 2);  // extension-only add ({2,2} sample)
    CHECK(stack[4].this_mv.x == 100);
    CHECK(stack[4].this_mv.y == 100);
    CHECK(stack[4].weight == 2);  // extension-only add ({0,2} sample)
    CHECK(modeCtx == 93);
}

// ===========================================================================
// A10: the light scan
// ===========================================================================

TEST_CASE("scanRowColLight single ref: fills from the neighbors then gm") {
    // adaptive_mv_pred.c:469-648 (single branch :577-647): the ROW=-1 rescan
    // adds {5,7} (weight 2, dedup against the stack), the COL=-1 rescan adds
    // {3,4}; the gm fill loop stops at MAX_MV_REF_CANDIDATES.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kNoneFrame};
    Mv gmMv[2] = {mvOf(7, 7), mvOf(7, 7)};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0;
    scanRowColLight(cm, x, 1, 1, rf, stack, &count, gmMv, -1, -1);
    CHECK(count == 2);
    CHECK(stack[0].this_mv.x == 5);
    CHECK(stack[0].weight == 2);
    CHECK(stack[1].this_mv.x == 3);
    CHECK(stack[1].weight == 2);
    CHECK(stack[2].this_mv.as_int == 0u);
}

TEST_CASE("scanRowColLight negates across sign bias") {
    // adaptive_mv_pred.c:498-501/:590-594: a candidate on a frame with a
    // different sign bias has its mv negated.
    Grid4 g;
    g.cells[1].block_mi.ref_frame[0] = kBwdrefFrame;
    g.cells[1].block_mi.ref_frame[1] = kNoneFrame;
    g.cells[1].block_mi.mv[0] = mvOf(5, 7);
    Av1Common cm = g.cm();
    cm.ref_frame_sign_bias[kBwdrefFrame] = 1;
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kNoneFrame};
    Mv gmMv[2] = {};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0;
    scanRowColLight(cm, x, 1, 1, rf, stack, &count, gmMv, -1, -1);
    CHECK(count == 1);
    CHECK(stack[0].this_mv.x == -5);
    CHECK(stack[0].this_mv.y == -7);
}

TEST_CASE("scanRowColLight compound: comp_list from ref ids and the gm fill") {
    // adaptive_mv_pred.c:479-576 (compound branch): ref_id collects the two
    // matching-ref mvs from the ROW=-1 scan ({5,7} this, {3,4} comp) and the
    // COL=-1 id {9,9}; the ref_diff rows are only consumed while
    // comp_idx < MAX_MV_REF_CANDIDATES = 2, so list 1's second slot takes the
    // diff fallback {5,7} (the above candidate's mv[0]) and the third row is
    // never written; count 0 -> only MAX_MV_REF_CANDIDATES (2) rows land on
    // the stack with weight 2 (:567-574).
    Grid4 g;
    g.inter(0, 1, kLastFrame, kBwdrefFrame, 5, 7);   // above: ids both lists
    g.cells[1].block_mi.mv[1] = mvOf(3, 4);
    g.inter(1, 0, kLastFrame, kNoneFrame, 9, 9);     // left: id list 0
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    const int rf[2] = {kLastFrame, kBwdrefFrame};
    Mv gmMv[2] = {mvOf(7, 7), mvOf(7, 7)};
    CandidateMv stack[kMaxRefMvStackSize] = {};
    std::uint8_t count = 0;
    scanRowColLight(cm, x, 1, 1, rf, stack, &count, gmMv, -1, -1);
    CHECK(count == 2);
    CHECK(stack[0].this_mv.x == 5);
    CHECK(stack[0].this_mv.y == 7);
    CHECK(stack[0].comp_mv.x == 3);
    CHECK(stack[0].comp_mv.y == 4);
    CHECK(stack[0].weight == 2);
    CHECK(stack[1].this_mv.x == 9);
    CHECK(stack[1].comp_mv.x == 5);
    CHECK(stack[1].comp_mv.y == 7);
    CHECK(stack[1].weight == 2);
}

// ===========================================================================
// A11: global-motion MV evaluation
// ===========================================================================

TEST_CASE("gmGetMotionVectorEnc IDENTITY is the zero mv") {
    // adaptive_mv_pred.c:987-990.
    WarpedMotionParams gm{};
    gm.wmtype = IDENTITY;
    Mv r = gmGetMotionVectorEnc(gm, 1, BLOCK_8X8, 0, 0, 0);
    CHECK(r.as_int == 0u);
}

TEST_CASE("gmGetMotionVectorEnc TRANSLATION keeps the spec's swapped wmmat read") {
    // adaptive_mv_pred.c:992-1014: res.y = wmmat[0] >> GM_TRANS_ONLY_PREC_DIFF
    // (13) and res.x = wmmat[1] >> 13 - the AV1 spec bug the reference
    // documents (see also https://crbug.com/aomedia/3328).
    WarpedMotionParams gm{};
    gm.wmtype = TRANSLATION;
    gm.wmmat[0] = 65536;
    gm.wmmat[1] = 131072;
    Mv r = gmGetMotionVectorEnc(gm, 1, BLOCK_8X8, 0, 0, 0);
    CHECK(r.y == 8);
    CHECK(r.x == 16);
    // is_integer rounds both to multiples of 8 (inter_prediction.h:201-205).
    Mv r2 = gmGetMotionVectorEnc(gm, 1, BLOCK_8X8, 0, 0, 1);
    CHECK(r2.y == 8);
    CHECK(r2.x == 16);
}

TEST_CASE("gmGetMotionVectorEnc ROTZOOM evaluates the block center") {
    // adaptive_mv_pred.c:1015-1030 + block_center_x/y :973-981. For BLOCK_8X8
    // at mi (0,0): center = (3,3). wmmat[2] = 2^16 + 8192: xc = 8192*3 = 24576
    // -> convert_to_trans_prec(hp) = RPOTS(24576, 13) = 3; wmmat[5] = 2^16 ->
    // yc = 0.
    WarpedMotionParams gm{};
    gm.wmtype = ROTZOOM;
    gm.wmmat[0] = 0;
    gm.wmmat[1] = 0;
    gm.wmmat[2] = (1 << kWarpedModelPrecBits) + 8192;
    gm.wmmat[3] = 0;
    gm.wmmat[4] = 0;
    gm.wmmat[5] = 1 << kWarpedModelPrecBits;
    Mv r = gmGetMotionVectorEnc(gm, 1, BLOCK_8X8, 0, 0, 0);
    CHECK(r.x == 3);
    CHECK(r.y == 0);
    // allow_hp = 0: RPOTS(24576, 14) * 2 = 4.
    Mv r2 = gmGetMotionVectorEnc(gm, 0, BLOCK_8X8, 0, 0, 0);
    CHECK(r2.x == 4);
    CHECK(r2.y == 0);
}

// ===========================================================================
// A12: the light inter-mode context
// ===========================================================================

TEST_CASE("computeInterModeCtxLight nearest_match 2 gives 85") {
    // adaptive_mv_pred.c:1138-1327 over the Grid4 fixture: row_match 2
    // (above + top-right), col_match 1, nearest_match = 2 -> mode_ctx =
    // 5 | (5 << REFMV_OFFSET) = 85. The top-left is intra and does not
    // change the counters; the outer scan is skipped once both matched
    // (:1236).
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    g.inter(0, 3, kLastFrame, kNoneFrame, 9, 9);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CHECK(computeInterModeCtxLight(x, cm, 1, 1, kLastFrame, BLOCK_64X64) == 85);
}

TEST_CASE("computeInterModeCtxLight outer scans and the ctx table") {
    // adaptive_mv_pred.c:1236-1327 over the Grid16 fixture (block at (3,3),
    // max offsets -3). At (3,3) the mask is (3,3): 3 & 2 = 2 closes
    // has_top_right, so the (2,5) cell is never read (the staged comment's
    // "top-right" term is actually the outer row candidate); row_match 3
    // (above + top-left + outer row), col_match 1 (outer col),
    // nearest_match = 1, newmv 0 -> ctx = 3 | (4 << 4) = 67.
    Grid16 g;
    g.inter(2, 3, kLastFrame, kNoneFrame, 5, 7);   // above-left
    g.inter(2, 5, kLastFrame, kNoneFrame, 9, 9);   // (never read: has_tr = 0)
    g.inter(3, 2, kIntraFrame, kNoneFrame, 0, 0);  // left intra
    g.inter(2, 2, kLastFrame, kNoneFrame, 1, 2);   // top-left inter (quirk: row_match AFTER nearest)
    g.inter(0, 4, kLastFrame, kNoneFrame, 2, 2);   // outer row-3 candidate (at row_mi[1])
    g.inter(4, 0, kLastFrame, kNoneFrame, 4, 4);   // outer col-3 candidate
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd33();
    CHECK(computeInterModeCtxLight(x, cm, 3, 3, kLastFrame, BLOCK_64X64) == 67);
    // Variant: the top-right candidate is NEWMV -> newmv_count 1, left stays
    // intra -> nearest_match = 1 -> ctx = 2 | (4 << 4) = 66. Two geometry
    // constraints pin the block position: has_top_right must be 1 (mask_col
    // & bs 2 = 0 -> mi_col even; at (3,3) the 3 & 2 = 2 mask closed it) and
    // the outer col scan must pass (|col_offset -3| <= |max_col_offset| ->
    // mi_col >= 3; at (3,1) max_col_offset clamps to -1 and the outer col
    // candidate is unreachable, giving 50 - the G9 re-derivation's own
    // error, caught by this build). (3,4) satisfies both: mask_row 3,
    // mask_col 4. inter() resets mode, so the NEWMV assert follows inter().
    Grid16 g2;
    g2.inter(2, 4, kLastFrame, kNoneFrame, 5, 7);  // above
    g2.inter(2, 6, kLastFrame, kNoneFrame, 9, 9);  // top-right read: xd->mi[-mi_stride + n8_w] = (2, 4+2)
    g2.cells[2 * 16 + 6].block_mi.mode = NEWMV;
    g2.inter(2, 3, kLastFrame, kNoneFrame, 1, 2);  // top-left
    g2.inter(0, 5, kLastFrame, kNoneFrame, 2, 2);  // outer row-3 candidate (row_mi[1])
    g2.inter(4, 1, kLastFrame, kNoneFrame, 4, 4);  // outer col-3 candidate
    MacroBlockD x2 = g2.xd33();
    x2.mi_col = 4;
    x2.mi = &g2.grid[3 * 16 + 4];
    x2.mb_to_left_edge = -128;
    x2.mb_to_right_edge = 320;
    CHECK(computeInterModeCtxLight(x2, cm, 3, 4, kLastFrame, BLOCK_64X64) == 66);
    // Variant: no nearest match (all intra), one outer row inter ->
    // nearest 0, ref_match 1 -> ctx = 1 | (1 << 4) = 17.
    Grid16 g3;
    g3.inter(0, 4, kLastFrame, kNoneFrame, 2, 2);
    MacroBlockD x3 = g3.xd33();
    CHECK(computeInterModeCtxLight(x3, cm, 3, 3, kLastFrame, BLOCK_64X64) == 17);
}

TEST_CASE("countRefMatch counts matching refs and newmv modes") {
    // adaptive_mv_pred.c:1128-1136.
    BlockModeInfo bmi{};
    bmi.mode = NEWMV;
    bmi.ref_frame[0] = kLastFrame;
    bmi.ref_frame[1] = kNoneFrame;
    std::uint8_t match = 0, newmv = 0;
    countRefMatch(bmi, kLastFrame, &match, &newmv);
    CHECK(match == 1);
    CHECK(newmv == 1);
    bmi.mode = NEARESTMV;
    countRefMatch(bmi, kBwdrefFrame, &match, &newmv);
    CHECK(match == 1);
    CHECK(newmv == 1);
}

// ===========================================================================
// A13: the mvp-table driver
// ===========================================================================

TEST_CASE("generateAv1MvpTable fills per-ref stacks and contexts") {
    // adaptive_mv_pred.c:1329-1405: the ref loop, gm_mv from the (IDENTITY)
    // global motion, setupRefMvList per ref. LAST gets the 3-neighbor stack
    // and ctx 85; LAST_BWD (the {LAST,BWD} pair) matches nothing -> ctx 0
    // and the light scan's compound path fills MAX_MV_REF_CANDIDATES (2) rows
    // from the comp_list: list 0 = the two ref ids, list 1 = the diff
    // fallbacks (the same mvs) - weight 2 each.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    g.inter(0, 3, kLastFrame, kNoneFrame, 9, 9);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    WarpedMotionParams gm[kRefFrames];
    for (auto& p : gm) {
        p.wmtype = IDENTITY;
        p.wmmat[0] = 0;
        p.wmmat[1] = 0;
        p.wmmat[2] = 1 << kWarpedModelPrecBits;
        p.wmmat[3] = 0;
        p.wmmat[4] = 0;
        p.wmmat[5] = 1 << kWarpedModelPrecBits;
    }
    MvRefSetup setup{};
    setup.sbSize = BLOCK_64X64;
    setup.useRefFrameMvs = 0;
    setup.allowHighPrecisionMv = 1;
    setup.sb64SqNo4xnGeom = 0;
    setup.tplMvs = nullptr;
    setup.curOrderHint = 0;
    setup.orderHintInfo.enable_order_hint = 0;
    setup.orderHintInfo.order_hint_bits = 4;
    CandidateMv stack[kModeCtxRefFrames][kMaxRefMvStackSize] = {};
    std::int16_t ctx[kModeCtxRefFrames] = {};
    std::uint8_t counts[kModeCtxRefFrames] = {};
    const int refs[3] = {kLastFrame, kBwdrefFrame, kLastBwdFrame};
    generateAv1MvpTable(x, cm, setup, gm, 1, 0, BLOCK_8X8, 4, 4, refs, 3, 1, true, stack, ctx, counts);
    CHECK(counts[kLastFrame] == 3);
    CHECK(stack[kLastFrame][0].this_mv.x == 5);
    CHECK(stack[kLastFrame][0].weight == 4 + kRefCatLevel);
    CHECK(ctx[kLastFrame] == 85);
    CHECK(counts[kLastBwdFrame] == 2);
    CHECK(stack[kLastBwdFrame][0].this_mv.x == 5);
    CHECK(stack[kLastBwdFrame][0].comp_mv.x == 5);
    CHECK(stack[kLastBwdFrame][0].weight == 2);
    CHECK(stack[kLastBwdFrame][1].this_mv.x == 3);
    CHECK(stack[kLastBwdFrame][1].comp_mv.x == 3);
    CHECK(ctx[kLastBwdFrame] == 0);
}

// ===========================================================================
// A14: the DRL / nearest-near assembly
// ===========================================================================

TEST_CASE("getAv1MvPredDrl single-ref selection") {
    // adaptive_mv_pred.c:1407-1457 with the 3-neighbor stack.
    Grid4 g;
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CandidateMv stack[kModeCtxRefFrames][kMaxRefMvStackSize] = {};
    stack[kLastFrame][0] = {mvOf(5, 7), Mv{}, 644};
    stack[kLastFrame][1] = {mvOf(3, 4), Mv{}, 644};
    stack[kLastFrame][2] = {mvOf(9, 9), Mv{}, 644};
    x.ref_mv_count[kLastFrame] = 3;
    Mv nearest[2] = {};
    Mv near[2] = {};
    Mv refMv[2] = {};
    getAv1MvPredDrl(stack, x, kLastFrame, 0, NEARESTMV, 0, nearest, near, refMv);
    CHECK(nearest[0].x == 5);
    CHECK(near[0].x == 3);
    CHECK(refMv[0].x == 5);
    // NEWMV with drl 2 reads stack[2] (:1451-1455, count > 1).
    Mv nearest2[2] = {};
    Mv near2[2] = {};
    Mv refMv2[2] = {};
    getAv1MvPredDrl(stack, x, kLastFrame, 0, NEWMV, 2, nearest2, near2, refMv2);
    CHECK(nearest2[0].x == 5);
    CHECK(refMv2[0].x == 9);
    // GLOBALMV leaves the caller's nearestmv untouched (:1413 gate).
    Mv nearest3[2] = {mvOf(1, 1), mvOf(1, 1)};
    Mv near3[2] = {};
    Mv refMv3[2] = {};
    getAv1MvPredDrl(stack, x, kLastFrame, 0, GLOBALMV, 0, nearest3, near3, refMv3);
    CHECK(nearest3[0].x == 1);
    CHECK(refMv3[0].x == 1);
}

TEST_CASE("getAv1MvPredDrl compound selection") {
    // adaptive_mv_pred.c:1419-1449.
    Grid4 g;
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CandidateMv stack[kModeCtxRefFrames][kMaxRefMvStackSize] = {};
    stack[kLastBwdFrame][0] = {mvOf(5, 7), mvOf(6, 8), 644};
    stack[kLastBwdFrame][1] = {mvOf(3, 4), mvOf(4, 5), 644};
    stack[kLastBwdFrame][2] = {mvOf(9, 9), mvOf(8, 8), 644};
    x.ref_mv_count[kLastBwdFrame] = 3;
    Mv nearest[2] = {};
    Mv near[2] = {};
    Mv refMv[2] = {};
    getAv1MvPredDrl(stack, x, kLastBwdFrame, 1, NEAREST_NEARESTMV, 0, nearest, near, refMv);
    CHECK(nearest[0].x == 5);
    CHECK(nearest[1].x == 6);
    CHECK(near[0].x == 3);
    CHECK(near[1].x == 4);
    CHECK(refMv[0].x == 5);
    CHECK(refMv[1].x == 6);
    // NEAR_NEWMV drl 1: near = stack[2]; ref_mv[1] = stack[1+1].comp_mv
    // (compound_ref1_mode(NEAR_NEWMV) == NEWMV, inter_prediction.h:345-376).
    Mv nearest2[2] = {};
    Mv near2[2] = {};
    Mv refMv2[2] = {};
    getAv1MvPredDrl(stack, x, kLastBwdFrame, 1, NEAR_NEWMV, 1, nearest2, near2, refMv2);
    CHECK(near2[0].x == 9);
    CHECK(refMv2[1].x == 8);
    // NEW_NEWMV: ref_mv_idx = drl_index (not 1 + drl).
    Mv nearest3[2] = {};
    Mv near3[2] = {};
    Mv refMv3[2] = {};
    getAv1MvPredDrl(stack, x, kLastBwdFrame, 1, NEW_NEWMV, 0, nearest3, near3, refMv3);
    CHECK(refMv3[0].x == 5);
    CHECK(refMv3[1].x == 6);
}

TEST_CASE("getRefMvFromStack and findBestRefMvsFromStack") {
    // adaptive_mv_pred.c:2002-2038.
    Grid4 g;
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CandidateMv stack[kModeCtxRefFrames][kMaxRefMvStackSize] = {};
    stack[kLastBwdFrame][0] = {mvOf(5, 7), mvOf(6, 8), 0};
    stack[kLastFrame][0] = {mvOf(5, 7), Mv{}, 0};
    x.ref_mv_count[kLastFrame] = 1;
    const int comp[2] = {kLastFrame, kBwdrefFrame};
    CHECK(getRefMvFromStack(0, comp, 0, stack, x).x == 5);
    CHECK(getRefMvFromStack(1, comp, 0, stack, x).x == 6);
    const int single[2] = {kLastFrame, kNoneFrame};
    CHECK(getRefMvFromStack(0, single, 0, stack, x).x == 5);
    // idx >= count -> INVALID_MV (:2020-2025).
    CHECK(getRefMvFromStack(0, single, 1, stack, x).as_int == kInvalidMv);
    // findBestRefMvsFromStack lowers the precision (allow_hp = 0):
    // {5,7} -> {4,6}, {3,4} -> {2,4}.
    stack[kLastFrame][1] = {mvOf(3, 4), Mv{}, 0};
    x.ref_mv_count[kLastFrame] = 2;
    Mv nearest = mvOf(0, 0);
    Mv near = mvOf(0, 0);
    findBestRefMvsFromStack(stack, x, kLastFrame, &nearest, &near);
    CHECK(nearest.x == 4);
    CHECK(nearest.y == 6);
    CHECK(near.x == 2);
    CHECK(near.y == 4);
}

// ===========================================================================
// A15: warped-motion samples
// ===========================================================================

TEST_CASE("av1FindSamples collects the above/left sample coordinates") {
    // adaptive_mv_pred.c:1594-1750. Above block 16x16 (n4_w = 4) over the
    // 8x8 current block at (1,1): the "<=" branch (:1628-1647) with
    // col_offset = -1 % 4 = -1; record_samples :1594-1605 with bw = 16:
    // x = -1*4 + 16/2 - 1 = 3, y = -1*8 - 1 = -9 -> pts = {24, -72};
    // the left block likewise gives {-72, 24}.
    Grid4 g;
    g.cells[1].bsize = BLOCK_16X16;
    g.inter(0, 1, kLastFrame, kNoneFrame, 2, 3);
    g.cells[4].bsize = BLOCK_16X16;
    g.inter(1, 0, kLastFrame, kNoneFrame, 2, 3);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    int pts[kSamplesArraySize] = {};
    int ptsInref[kSamplesArraySize] = {};
    std::uint8_t n = av1FindSamples(cm, BLOCK_64X64, x, kLastFrame, pts, ptsInref);
    CHECK(n == 2);
    CHECK(pts[0] == 24);
    CHECK(pts[1] == -72);
    CHECK(ptsInref[0] == 26);   // 24 + mv.x
    CHECK(ptsInref[1] == -69);  // -72 + mv.y
    CHECK(pts[2] == -72);
    CHECK(pts[3] == 24);
    CHECK(ptsInref[2] == -70);
    CHECK(ptsInref[3] == 27);
    // An above row of two 4x4s: the ">" branch scans per mi unit
    // (:1648-1666): only the inter one counts. For a 4x4 above block
    // (bw = bh = 4): x = 0*4 + 4/2 - 1 = 1, y = -1*4/2 - 1 = -3 ->
    // pts = {8, -24}.
    Grid4 g2;
    g2.cells[1].bsize = BLOCK_4X4;
    g2.inter(0, 1, kLastFrame, kNoneFrame, 2, 3);
    g2.cells[2].bsize = BLOCK_4X4;
    Av1Common cm2 = g2.cm();
    MacroBlockD x2 = g2.xd11();
    int pts2[kSamplesArraySize] = {};
    int ptsInref2[kSamplesArraySize] = {};
    std::uint8_t n2 = av1FindSamples(cm2, BLOCK_64X64, x2, kLastFrame, pts2, ptsInref2);
    CHECK(n2 == 1);
    CHECK(pts2[0] == 8);
    CHECK(pts2[1] == -24);
}

// ===========================================================================
// A16: overlappable neighbors
// ===========================================================================

TEST_CASE("countOverlappableNbAbove counts inter neighbors above") {
    // adaptive_mv_pred.c:1830-1862.
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CHECK(countOverlappableNbAbove(cm, x, 1, 0xFFFFFFFFu) == 1);
    // The 4x4 pair shuffle (:1842-1858): a 4x4 above candidate is treated
    // as the second block of its pair.
    Grid4 g2;
    g2.cells[1].bsize = BLOCK_4X4;
    g2.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g2.cells[2].bsize = BLOCK_4X4;
    MacroBlockD x2 = g2.xd11();
    CHECK(countOverlappableNbAbove(cm, x2, 1, 0xFFFFFFFFu) == 1);
}

TEST_CASE("countOverlappableNeighbors gates on the block size and sums") {
    // adaptive_mv_pred.c:1893-1906 + inter_prediction.h:378-380: blocks
    // narrower than 8 px are never motion-variation candidates -> 0. The
    // 8x8 sum is above (cells[1]) + left (cells[8], two rows down the
    // left column of the block).
    Grid4 g;
    g.inter(0, 1, kLastFrame, kNoneFrame, 5, 7);
    g.inter(1, 0, kLastFrame, kNoneFrame, 3, 4);
    g.inter(2, 0, kLastFrame, kNoneFrame, 8, 8);
    Av1Common cm = g.cm();
    MacroBlockD x = g.xd11();
    CHECK(countOverlappableNeighbors(cm, x, BLOCK_4X4, 1, 1) == 0);
    CHECK(countOverlappableNeighbors(cm, x, BLOCK_8X8, 1, 1) == 2);
}

TEST_CASE("isMotionVariationAllowedBsize and isNeighborOverlappable") {
    // inter_prediction.h:378-380, :242-244.
    CHECK(isMotionVariationAllowedBsize(BLOCK_4X4) == false);
    CHECK(isMotionVariationAllowedBsize(BLOCK_8X8) == true);
    MbModeInfo intra{};
    intra.block_mi.ref_frame[0] = kIntraFrame;
    CHECK(isNeighborOverlappable(intra) == 0);
    MbModeInfo inter{};
    inter.block_mi.ref_frame[0] = kLastFrame;
    CHECK(isNeighborOverlappable(inter) == 1);
}

TEST_CASE("isGlobalMvBlock follows the reference gates") {
    // inter_prediction.h:382-388 (CONFIG_ENABLE_GLOBAL_MOTION = 1 in the
    // default tree): GLOBALMV/GLOBAL_GLOBALMV && type > TRANSLATION &&
    // bsize allows motion variation.
    CHECK(isGlobalMvBlock(GLOBALMV, BLOCK_8X8, ROTZOOM) == 1);
    CHECK(isGlobalMvBlock(GLOBAL_GLOBALMV, BLOCK_16X16, AFFINE) == 1);
    CHECK(isGlobalMvBlock(GLOBALMV, BLOCK_8X8, TRANSLATION) == 0);
    CHECK(isGlobalMvBlock(NEARESTMV, BLOCK_8X8, ROTZOOM) == 0);
    CHECK(isGlobalMvBlock(GLOBALMV, BLOCK_4X4, ROTZOOM) == 0);
}

TEST_CASE("hasOverlappableCandidates reads the threaded counter") {
    // adaptive_mv_pred.h:47-49.
    CHECK(hasOverlappableCandidates(0) == false);
    CHECK(hasOverlappableCandidates(3) == true);
}

// ===========================================================================
// A17: intrabc DV validity
// ===========================================================================

TEST_CASE("isDvValid gates subpel, tile edges and the SB delay") {
    // adaptive_mv_pred.c:1908-2000 over a 64x64-mi tile, block at (32,8),
    // mib_size_log2 = 4 (a 64x64 SB). The staged fixture's (8,8) sat in
    // SB row 0: active_sb64 = 0 makes the delay gate (src_sb64 >=
    // active_sb64 - 4 = -4) reject EVERY DV, so no valid case existed -
    // caught by this build. (32,8) is SB row 2 (active_sb64 = 8), which
    // admits a source two SB rows up.
    Grid16 g;
    MacroBlockD x = g.xd33();
    x.tile.mi_row_end = 64;
    x.tile.mi_col_end = 64;
    x.mi_row = 32;
    x.mi_col = 8;
    // Subpel DVs are rejected (:1913-1917).
    CHECK(isDvValid(mvOf(4, 0), x, 32, 8, BLOCK_8X8, 4) == 0);
    // Above the tile top edge (:1919-1925): src_top = 32*32 - 1032 = -8 < 0.
    CHECK(isDvValid(mvOf(0, -1032), x, 32, 8, BLOCK_8X8, 4) == 0);
    // A valid full-pel DV two SB rows up: edges, delay and both wavefront
    // gates pass (:1919-1997) -> 1. src_bottom = 1088 - 640 = 448 px
    // (SB row 0, src_sb64 = 0 < 8 - 4); wf: 0 >= 0 - 4 + 5*2 = 6 is false;
    // SW wavefront: 0 > 0 + 2 is false.
    CHECK(isDvValid(mvOf(0, -640), x, 32, 8, BLOCK_8X8, 4) == 1);
    // A DV one SB down trips the INTRABC_DELAY_SB64 check (:1965-1976):
    // src_sb64 = 2*4 + 1 = 9 >= active_sb64 - 4 = 4 -> 0.
    CHECK(isDvValid(mvOf(0, 256), x, 32, 8, BLOCK_8X8, 4) == 0);
    // The delay gate's own boundary: src_sb64 == active_sb64 - 4 exactly is
    // STILL rejected (the gate is >=). src_bottom = (32*4+2)*8 - 520 = 520 px
    // -> src_sb_row = 1, src_sb64 = 4 == 8 - 4. A > gate would accept it.
    CHECK(isDvValid(mvOf(0, -520), x, 32, 8, BLOCK_8X8, 4) == 0);
}

TEST_CASE("isChromaReference follows the subsampled-grid rule") {
    // common_utils.h:315-320.
    CHECK(isChromaReference(0, 0, BLOCK_8X8, 1, 1) == true);
    CHECK(isChromaReference(0, 0, BLOCK_4X4, 1, 1) == false);
    CHECK(isChromaReference(1, 1, BLOCK_4X4, 1, 1) == true);
}

TEST_CASE("checkSbBorder rejects offsets outside the SB") {
    // inter_prediction.h:226-237.
    CHECK(checkSbBorder(1, 1, 2, -2) == 0);
    CHECK(checkSbBorder(1, 1, 2, 2) == 1);
    CHECK(checkSbBorder(0, 0, 0, 0) == 1);
}

// ---------------------------------------------------------------------------
// S2 (W24): init_xd (adaptive_mv_pred.c:1038-1123) - the xd initialization.
// RED = LNK2019 on initXd / kFromShapeToPart (the amvp.h declarations landed,
// the amvp.cpp definitions have not). The Grid16 fixture's stride 16 keeps
// every neighbor offset the reference computes (above/left/chroma_above/
// chroma_left at xd.mi[-k], :1093-1120) in range for an interior block; a
// stride-4 grid would read grid[-3] for a (1,1) block.
// ---------------------------------------------------------------------------

TEST_CASE("kFromShapeToPart pins the reference shape-index to partition table") {
    // common_utils.c:272-282, all EXT_PARTITION_TYPES (10) entries, the port's
    // PartitionType enum values in the reference's shape-index order.
    CHECK(kFromShapeToPart[0] == PARTITION_NONE);
    CHECK(kFromShapeToPart[1] == PARTITION_HORZ);
    CHECK(kFromShapeToPart[2] == PARTITION_VERT);
    CHECK(kFromShapeToPart[3] == PARTITION_HORZ_4);
    CHECK(kFromShapeToPart[4] == PARTITION_VERT_4);
    CHECK(kFromShapeToPart[5] == PARTITION_HORZ_A);
    CHECK(kFromShapeToPart[6] == PARTITION_HORZ_B);
    CHECK(kFromShapeToPart[7] == PARTITION_VERT_A);
    CHECK(kFromShapeToPart[8] == PARTITION_VERT_B);
    CHECK(kFromShapeToPart[9] == PARTITION_SPLIT);
}

TEST_CASE("initXd initializes an interior 8x8 block end to end") {
    // adaptive_mv_pred.c:1038-1123, the (3,3) 8x8 block of a 16x16-mi grid.
    Grid16 g;
    Av1Common cm = g.cm();  // mi_rows = mi_cols = 16, mi_stride = 16
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    XdInitCtx ctx{};
    ctx.tile = &tile;
    ctx.blk_org_x = 12;  // mi_col 3 (12 px >> 2)
    ctx.blk_org_y = 12;  // mi_row 3
    ctx.bsize = BLOCK_8X8;
    ctx.bwidth = 8;
    ctx.bheight = 8;
    ctx.skip_intra = 0;
    ctx.inter_intra_comp_ctrls_enabled = 0;
    ctx.shape = 0;  // PART_N
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    MacroBlockD xd{};
    // Pre-set the target cell's partition so the :1122 write is discriminating.
    g.cells[51].partition = PARTITION_HORZ;

    initXd(ctx, grid, cm, &xd);

    // Geometry (:1049-1050, :1061-1062).
    CHECK(xd.n4_w == 2);
    CHECK(xd.n4_h == 2);
    CHECK(xd.n8_w == 2);
    CHECK(xd.n8_h == 2);
    CHECK(xd.mi_row == 3);
    CHECK(xd.mi_col == 3);
    // Edges (:1054-1057), GET_MV_SUBPEL(x) = x * 8 (mv.h:58).
    CHECK(xd.mb_to_top_edge == -96);      // -(3 * 4 * 8)
    CHECK(xd.mb_to_bottom_edge == 352);   // ((16 - 2 - 3) * 4) * 8
    CHECK(xd.mb_to_left_edge == -96);
    CHECK(xd.mb_to_right_edge == 352);    // ((16 - 2 - 3) * 4) * 8
    // Availability (:1058-1059).
    CHECK(xd.up_available == 1);
    CHECK(xd.left_available == 1);
    // is_sec_rect (:1063-1077): n8_w == n8_h -> neither branch -> 0.
    CHECK(xd.is_sec_rect == 0);
    // Tile copy (:1079-1082).
    CHECK(xd.tile.mi_col_start == 0);
    CHECK(xd.tile.mi_col_end == 16);
    CHECK(xd.tile.mi_row_start == 0);
    CHECK(xd.tile.mi_row_end == 16);
    // mi-grid write (:1084-1091): offset = 3 * 16 + 3 = 51, mip_offset = 51.
    CHECK(xd.mi_stride == 16);
    CHECK(xd.mi == &g.grid[51]);
    CHECK(g.grid[51] == &g.cells[51]);
    // Neighbor mbmi (:1093-1094).
    CHECK(xd.above_mbmi == &g.cells[51 - 16]);
    CHECK(xd.left_mbmi == &g.cells[51 - 1]);
    // Chroma branch (:1095-1121): skip_intra = 0 -> !skip_intra taken.
    // bh = 2 not < 2 -> chroma_up_available = up_available = 1; bw = 2 likewise.
    CHECK(xd.chroma_up_available == 1);
    CHECK(xd.chroma_left_available == 1);
    // chroma_ref = ((3 & 1) || !(2 & 1)) && ((3 & 1) || !(2 & 1)) = 1.
    // base_mbmi_offset = -(3 & 1) * 16 - (3 & 1) = -17 (:1108).
    CHECK(xd.chroma_above_mbmi == &g.cells[51 - 17 - 16 + 1]);  // xd.mi[-32]
    CHECK(xd.chroma_left_mbmi == &g.cells[51 - 17 + 16 - 1]);   // xd.mi[-2]
    // Partition (:1122): kFromShapeToPart[0] = PARTITION_NONE overwrites HORZ.
    CHECK(xd.mi[0]->partition == PARTITION_NONE);
}

TEST_CASE("initXd is_sec_rect enumerates the w<h / w>h / w==h branches over the 22 sizes") {
    // adaptive_mv_pred.c:1063-1077 at the canonical interior position mi (4,4):
    //   w < h: is_sec_rect = ((mi_col + n8_w) & (n8_h - 1)) == 0;
    //   w > h: is_sec_rect = (mi_row & (n8_w - 1)) != 0;
    //   w == h: 0.
    // The expected column is hand-computed from the reference formulae at this
    // position: BLOCK_16X32 is the only w<h size that fires ((4+4)&7 = 0), and
    // of the w>h sizes the bw >= 8 ones fire (4 & (bw-1) = 4 != 0 at mi_row 4)
    // while the bw <= 4 ones read 0 (4 & 1 = 4 & 3 = 0). The mix of 0s and 1s
    // makes the column discriminating against both branch directions.
    Grid16 g;
    Av1Common cm = g.cm();
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    struct Row {
        int bsize;
        int bw;
        int bh;
        int secRect;
    };
    // kMiSizeWide/High (common_utils.c:292-293) + the hand-computed is_sec_rect.
    static const Row kRows[22] = {
        {BLOCK_4X4, 1, 1, 0},      {BLOCK_4X8, 1, 2, 0},      {BLOCK_8X4, 2, 1, 0},
        {BLOCK_8X8, 2, 2, 0},      {BLOCK_8X16, 2, 4, 0},     {BLOCK_16X8, 4, 2, 0},
        {BLOCK_16X16, 4, 4, 0},    {BLOCK_16X32, 4, 8, 1},    {BLOCK_32X16, 8, 4, 1},
        {BLOCK_32X32, 8, 8, 0},    {BLOCK_32X64, 8, 16, 0},   {BLOCK_64X32, 16, 8, 1},
        {BLOCK_64X64, 16, 16, 0},  {BLOCK_64X128, 16, 32, 0}, {BLOCK_128X64, 32, 16, 1},
        {BLOCK_128X128, 32, 32, 0}, {BLOCK_4X16, 1, 4, 0},    {BLOCK_16X4, 4, 1, 0},
        {BLOCK_8X32, 2, 8, 0},     {BLOCK_32X8, 8, 2, 1},     {BLOCK_16X64, 4, 16, 0},
        {BLOCK_64X16, 16, 4, 1},
    };
    for (const Row& r : kRows) {
        XdInitCtx ctx{};
        ctx.tile = &tile;
        ctx.blk_org_x = 4 * 4;  // mi_col 4
        ctx.blk_org_y = 4 * 4;  // mi_row 4
        ctx.bsize = r.bsize;
        ctx.bwidth = r.bw * 4;
        ctx.bheight = r.bh * 4;
        ctx.skip_intra = 0;
        ctx.inter_intra_comp_ctrls_enabled = 0;
        ctx.shape = 0;
        MacroBlockD xd{};
        initXd(ctx, grid, cm, &xd);
        INFO("bsize ", r.bsize);
        CHECK(xd.n8_w == r.bw);
        CHECK(xd.n8_h == r.bh);
        CHECK(xd.is_sec_rect == r.secRect);
    }
}

TEST_CASE("initXd clears the neighbor pointers at the tile top-left edge") {
    // adaptive_mv_pred.c:1058-1059/:1093-1120 at mi (0,0): up/left_available
    // are 0, so above/left/chroma_above/chroma_left_mbmi stay NULL and the
    // chroma availability flags follow (bh = 2 not < 2 -> up_available = 0).
    Grid16 g;
    Av1Common cm = g.cm();
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    XdInitCtx ctx{};
    ctx.tile = &tile;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.bsize = BLOCK_8X8;
    ctx.bwidth = 8;
    ctx.bheight = 8;
    ctx.skip_intra = 0;
    ctx.inter_intra_comp_ctrls_enabled = 0;
    ctx.shape = 0;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    MacroBlockD xd{};

    initXd(ctx, grid, cm, &xd);

    CHECK(xd.up_available == 0);
    CHECK(xd.left_available == 0);
    CHECK(xd.above_mbmi == nullptr);
    CHECK(xd.left_mbmi == nullptr);
    CHECK(xd.chroma_up_available == 0);
    CHECK(xd.chroma_left_available == 0);
    CHECK(xd.chroma_above_mbmi == nullptr);
    CHECK(xd.chroma_left_mbmi == nullptr);
    // Edges at the origin (:1054-1057): top/left are 0, bottom/right reach the
    // block's far edge ((16 - 2) * 4 * 8 = 448).
    CHECK(xd.mb_to_top_edge == 0);
    CHECK(xd.mb_to_left_edge == 0);
    CHECK(xd.mb_to_bottom_edge == 448);
    CHECK(xd.mb_to_right_edge == 448);
}

TEST_CASE("initXd skips the chroma branch when skip_intra is set without inter-intra comp") {
    // adaptive_mv_pred.c:1095: the branch is !ctx->skip_intra ||
    // ctx->inter_intra_comp_ctrls.enabled. skip_intra = 1, inter-intra = 0 ->
    // the chroma fields are never written (the zero-initialized carrier keeps
    // NULL), while the luma neighbors still initialize.
    Grid16 g;
    Av1Common cm = g.cm();
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    XdInitCtx ctx{};
    ctx.tile = &tile;
    ctx.blk_org_x = 12;
    ctx.blk_org_y = 12;
    ctx.bsize = BLOCK_8X8;
    ctx.bwidth = 8;
    ctx.bheight = 8;
    ctx.skip_intra = 1;
    ctx.inter_intra_comp_ctrls_enabled = 0;
    ctx.shape = 0;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    MacroBlockD xd{};

    initXd(ctx, grid, cm, &xd);

    CHECK(xd.above_mbmi == &g.cells[35]);  // luma neighbors still initialize
    CHECK(xd.left_mbmi == &g.cells[50]);
    CHECK(xd.chroma_up_available == 0);
    CHECK(xd.chroma_left_available == 0);
    CHECK(xd.chroma_above_mbmi == nullptr);
    CHECK(xd.chroma_left_mbmi == nullptr);
}

TEST_CASE("initXd runs the chroma branch when inter-intra comp is enabled despite skip_intra") {
    // adaptive_mv_pred.c:1095: skip_intra = 1 BUT inter_intra_comp_ctrls.
    // enabled = 1 -> the branch is still taken (the || rhs).
    Grid16 g;
    Av1Common cm = g.cm();
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    XdInitCtx ctx{};
    ctx.tile = &tile;
    ctx.blk_org_x = 12;
    ctx.blk_org_y = 12;
    ctx.bsize = BLOCK_8X8;
    ctx.bwidth = 8;
    ctx.bheight = 8;
    ctx.skip_intra = 1;
    ctx.inter_intra_comp_ctrls_enabled = 1;
    ctx.shape = 0;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    MacroBlockD xd{};

    initXd(ctx, grid, cm, &xd);

    CHECK(xd.chroma_up_available == 1);
    CHECK(xd.chroma_left_available == 1);
    CHECK(xd.chroma_above_mbmi == &g.cells[51 - 17 - 16 + 1]);
    CHECK(xd.chroma_left_mbmi == &g.cells[51 - 17 + 16 - 1]);
}

TEST_CASE("initXd shifts the mip offset when 4x4 is disallowed") {
    // adaptive_mv_pred.c:1086-1090: mip_offset = (mi_row >> (d4+d8)) *
    // (mi_stride >> (d4+d8)) + (mi_col >> (d4+d8)). With disallow_4x4 = 1 the
    // shift is 1: at mi (3,3), stride 16, mip_offset = 1 * 8 + 1 = 9, while
    // the grid offset stays 51.
    Grid16 g;
    Av1Common cm = g.cm();
    TileInfo tile{};
    tile.mi_row_start = 0;
    tile.mi_row_end = 16;
    tile.mi_col_start = 0;
    tile.mi_col_end = 16;
    XdInitCtx ctx{};
    ctx.tile = &tile;
    ctx.blk_org_x = 12;
    ctx.blk_org_y = 12;
    ctx.bsize = BLOCK_8X8;
    ctx.bwidth = 8;
    ctx.bheight = 8;
    ctx.skip_intra = 0;
    ctx.inter_intra_comp_ctrls_enabled = 0;
    ctx.shape = 0;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 1;
    grid.disallow_8x8_all_frames = 0;
    MacroBlockD xd{};

    initXd(ctx, grid, cm, &xd);

    CHECK(xd.mi == &g.grid[51]);
    CHECK(g.grid[51] == &g.cells[9]);  // mip_offset 9, not 51
}

// ---------------------------------------------------------------------------
// S3 (W24): the mi-map utilities - the clean two of the quartet. RED = LNK2019
// on copyMiMapGrid / getMbmi (declarations landed, definitions not). The
// walled two (update_mi_map_enc_dec :1459-1490, update_mi_map :1541-1592)
// stay named-parked: they need the BlkStruct wall + ctx/pcs (forbidden
// carrier classes) + the cross-layer segmentation (l7 entropy.cpp:1113/:1130)
// and palette (l7/l9) calls, which l5 cannot link.
// ---------------------------------------------------------------------------

TEST_CASE("copyMiMapGrid copies the target in 1/2/4-wide runs per the num_cols branch") {
    // adaptive_mv_pred.c:1492-1520 svt_copy_mi_map_grid_c. The admitted
    // num_cols domain: 1 (4px, :1494-1499), 2 (8px, :1500-1506), >=4 (16px,
    // the 4-at-a-time else branch, :1507-1518, mi_x += 4). Stride 16. Each
    // branch is pinned by its covered cells AND the first uncovered column.
    MbModeInfo pool[64] = {};
    MbModeInfo* grid[64] = {};
    MbModeInfo* const target = &pool[5];

    // num_cols == 1: one cell per row at col 0.
    for (int i = 0; i < 64; ++i) grid[i] = nullptr;
    grid[0] = target;
    copyMiMapGrid(grid, 16, 4, 1);
    for (int y = 0; y < 4; ++y) CHECK(grid[y * 16] == target);
    CHECK(grid[1] == nullptr);    // col 1 uncovered
    CHECK(grid[17] == nullptr);   // row 1 col 1 uncovered

    // num_cols == 2: two cells per row at cols 0-1.
    for (int i = 0; i < 64; ++i) grid[i] = nullptr;
    grid[0] = target;
    copyMiMapGrid(grid, 16, 3, 2);
    for (int y = 0; y < 3; ++y) {
        CHECK(grid[y * 16] == target);
        CHECK(grid[y * 16 + 1] == target);
        CHECK(grid[y * 16 + 2] == nullptr);  // col 2 uncovered
    }

    // else branch, num_cols == 4: one 4-wide run per row (mi_x = 0 only).
    for (int i = 0; i < 64; ++i) grid[i] = nullptr;
    grid[0] = target;
    copyMiMapGrid(grid, 16, 2, 4);
    for (int y = 0; y < 2; ++y) {
        for (int k = 0; k < 4; ++k) CHECK(grid[y * 16 + k] == target);
        CHECK(grid[y * 16 + 4] == nullptr);  // col 4 uncovered
    }

    // else branch, num_cols == 8: two 4-wide runs per row (mi_x = 0, 4).
    for (int i = 0; i < 64; ++i) grid[i] = nullptr;
    grid[0] = target;
    copyMiMapGrid(grid, 16, 1, 8);
    for (int k = 0; k < 8; ++k) CHECK(grid[k] == target);
    CHECK(grid[8] == nullptr);  // col 8 uncovered
}

TEST_CASE("getMbmi resets the grid cell and returns the mip-offset MbModeInfo") {
    // adaptive_mv_pred.c:1522-1539. The mip-offset formula (:1531-1533)
    // mirrors init_xd :1086-1090; enumerated over the four disallow-flag
    // combinations at mi (3,3) plus a second position, so the shift is pinned
    // for shift 0/1/2 (the d4+d8 range).
    Grid16 g;
    MiGrid grid{};
    grid.mi_grid_base = g.grid;
    grid.mip = g.cells;
    grid.mi_stride = 16;

    // (d4, d8) = (0, 0): shift 0, mip_offset = offset = 3*16+3 = 51.
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    MbModeInfo* m = getMbmi(grid, 12, 12);  // mi (3,3)
    CHECK(m == &g.cells[51]);
    CHECK(g.grid[51] == &g.cells[51]);

    // (1, 0): shift 1, mip_offset = (3>>1)*(16>>1) + (3>>1) = 8 + 1 = 9.
    grid.disallow_4x4_all_frames = 1;
    grid.disallow_8x8_all_frames = 0;
    m = getMbmi(grid, 12, 12);
    CHECK(m == &g.cells[9]);
    CHECK(g.grid[51] == &g.cells[9]);

    // (0, 1): shift 1, same mip_offset as (1, 0).
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 1;
    m = getMbmi(grid, 12, 12);
    CHECK(m == &g.cells[9]);

    // (1, 1): shift 2, mip_offset = (3>>2)*(16>>2) + (3>>2) = 0 + 0 = 0.
    grid.disallow_4x4_all_frames = 1;
    grid.disallow_8x8_all_frames = 1;
    m = getMbmi(grid, 12, 12);
    CHECK(m == &g.cells[0]);
    CHECK(g.grid[51] == &g.cells[0]);

    // A second position, mi (5, 2) = blk_org (8, 20), (0, 0): offset = 82.
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;
    m = getMbmi(grid, 8, 20);
    CHECK(m == &g.cells[82]);
    CHECK(g.grid[82] == &g.cells[82]);
}

// ---------------------------------------------------------------------------
// S4 (W24): init_wm_samples. RED = LNK2019 on initWmSamples (declaration
// landed, definition not). The deps (av1FindSamples / av1SetRefFrame /
// isMotionVariationAllowedBsize / hasOverlappableCandidates) are all landed in
// this layer, so the loop-path test uses the real Grid4 fixture (the same one
// the av1FindSamples test at :1262 uses).
// ---------------------------------------------------------------------------

TEST_CASE("initWmSamples zeroes the sample cache when any warp-gate predicate is false") {
    // adaptive_mv_pred.c:1753-1754 (the 3-predicate gate: allow_warped_motion
    // && is_motion_variation_allowed_bsize(bsize) && has_overlappable_candidates)
    // + :1769-1773 (the else zeroing over REF_FRAMES). Enumerated over each
    // gate-false trigger: allow_warped_motion=0, bsize < 8x8 (motion-variation
    // disallowed), overlappable=0 (no candidates). Each must zero
    // wm[0..kRefFrames).num; the -1 sentinel proves the write lands.
    for (int trigger = 0; trigger < 3; ++trigger) {
        WmSampleInfo wm[kRefFrames];
        for (int i = 0; i < kRefFrames; ++i) wm[i].num = -1;
        WmInitCtx ctx{};
        ctx.allow_warped_motion = (trigger == 0) ? 0 : 1;
        ctx.bsize = (trigger == 1) ? BLOCK_4X4 : BLOCK_8X8;
        ctx.overlappable_neighbors = (trigger == 2) ? 0u : 0xFFFFFFFFu;
        ctx.tot_ref_frame_types = 1;
        ctx.ref_frame_type_arr = nullptr;  // unused on the else path
        ctx.sb_size = 0;
        Av1Common cm{};
        MacroBlockD xd{};
        initWmSamples(ctx, cm, xd, wm);
        for (int i = 0; i < kRefFrames; ++i) {
            INFO("trigger ", trigger, " slot ", i);
            CHECK(wm[i].num == 0);
        }
    }
}

TEST_CASE("initWmSamples fills the cache for a single-ref warp candidate") {
    // adaptive_mv_pred.c:1755-1768 (the loop path). The Grid4 fixture from the
    // av1FindSamples test (:1262-1286): an above 16x16 at mi (0,1) + a left
    // 16x16 at mi (1,0), both referencing kLastFrame (single ref), over the 8x8
    // current block at mi (1,1) -> av1FindSamples returns 2 with pts {24,-72}
    // (above) and {-72,24} (left). ref_frame_type_arr = {1}: kLastFrame (1) <
    // kTotalRefsPerFrame (8) so av1SetRefFrame gives rf = {1, kNoneFrame}, the
    // single-ref path (:1760). Gate all-true: allow_warped_motion=1, bsize
    // BLOCK_8X8 (isMotionVariationAllowedBsize true), overlappable != 0.
    Grid4 g;
    g.cells[1].bsize = BLOCK_16X16;
    g.inter(0, 1, kLastFrame, kNoneFrame, 2, 3);
    g.cells[4].bsize = BLOCK_16X16;
    g.inter(1, 0, kLastFrame, kNoneFrame, 2, 3);
    Av1Common cm = g.cm();
    MacroBlockD xd = g.xd11();

    WmSampleInfo wm[kRefFrames] = {};
    const std::int8_t refs[1] = {static_cast<std::int8_t>(kLastFrame)};
    WmInitCtx ctx{};
    ctx.allow_warped_motion = 1;
    ctx.bsize = BLOCK_8X8;
    ctx.overlappable_neighbors = 0xFFFFFFFFu;
    ctx.tot_ref_frame_types = 1;
    ctx.ref_frame_type_arr = refs;
    ctx.sb_size = BLOCK_64X64;

    initWmSamples(ctx, cm, xd, wm);

    CHECK(wm[kLastFrame].num == 2);       // av1FindSamples found 2 samples
    CHECK(wm[kLastFrame].pts[0] == 24);   // the above sample (matches :1279)
    CHECK(wm[kLastFrame].pts[1] == -72);
    CHECK(wm[kLastFrame].pts_inref[0] == 26);  // 24 + mv.x (matches :1281)
    // Every other slot untouched (num stays 0 - the loop only writes rf[0]).
    for (int i = 0; i < kRefFrames; ++i) {
        if (i != kLastFrame) CHECK(wm[i].num == 0);
    }
}

// ---------------------------------------------------------------------------
// S4b (W24): warped_motion_parameters. RED = LNK2019 on warpedMotionParameters.
// The deps selectSamples/findProjection live in l17_inter (not linkable from
// l5), so per lead ruling 4(d) the tests use test-side oracles matching the
// flat dispatch signatures. The oracles do NOT duplicate l17's projection math
// (that stays in l17; the production adapter is the lead's integration
// follow-up) - they only exercise the ported span's threading + band-gate
// arithmetic.
// ---------------------------------------------------------------------------
namespace {

// Test-side oracles for the S4b dispatch params. Configured via statics, reset
// per test. selectSamples returns g_selReturn (or len when 0); findProjection
// writes the g_* quad into wm and returns g_projReturn.
std::uint8_t g_selReturn = 0;
bool g_projReturn = false;
std::int16_t g_alpha = 0;
std::int16_t g_beta = 0;
std::int16_t g_gamma = 0;
std::int16_t g_delta = 0;

std::uint8_t oracleSelect(Mv, std::int32_t*, std::int32_t*, int len, BlockSize) {
    return g_selReturn ? g_selReturn : static_cast<std::uint8_t>(len);
}
bool oracleProject(int, const std::int32_t*, const std::int32_t*, BlockSize, Mv, WarpedMotionParams* wm, int,
                   int) {
    wm->alpha = g_alpha;
    wm->beta = g_beta;
    wm->gamma = g_gamma;
    wm->delta = g_delta;
    return g_projReturn;
}

// A valid sample slot for the main path: `num` samples with distinct pts.
WmSampleInfo makeSample(int num) {
    WmSampleInfo s = {};
    s.num = num;
    for (int i = 0; i < num; ++i) {
        s.pts[i] = 10 + i;
        s.pts_inref[i] = 20 + i;
    }
    return s;
}

}  // namespace

TEST_CASE("warpedMotionParameters early-returns on sub-8x8 geometry or zero samples") {
    // adaptive_mv_pred.c:1789-1792 (*num_samples=0 + the bwidth/bheight<8 gate)
    // and :1806-1808 (the nsamples==0 gate). Each returns apply_wm=false with
    // *num_samples=0; no dispatch call is reachable.
    const Mv mv = mvOf(2, 3);
    MacroBlockD xd{};
    WarpedMotionParams wm{};
    WmSampleInfo slots[kRefFrames] = {};

    // Gate 1: bwidth < 8.
    slots[kLastFrame] = makeSample(2);
    std::uint8_t numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 4, 8, kLastFrame, &wm, &numSamples, 3, 100, false,
                                 oracleSelect, oracleProject) == false);
    CHECK(numSamples == 0);

    // Gate 2: bheight < 8.
    slots[kLastFrame] = makeSample(2);
    numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 4, kLastFrame, &wm, &numSamples, 3, 100, false,
                                 oracleSelect, oracleProject) == false);
    CHECK(numSamples == 0);

    // Gate 3: nsamples == 0.
    slots[kLastFrame] = makeSample(0);
    numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, false,
                                 oracleSelect, oracleProject) == false);
    CHECK(numSamples == 0);
}

TEST_CASE("warpedMotionParameters threads select+project through the dispatch params") {
    // adaptive_mv_pred.c:1809-1814. Sub A: nsamples==1 -> selectSamples NOT
    // called, findProjection succeeds (g_projReturn=false) -> apply_wm=true,
    // *num_samples=1. Sub B: nsamples=3 -> selectSamples called (g_selReturn=2)
    // -> nsamples=2, findProjection succeeds -> apply_wm=true, *num_samples=2.
    // Sub C: findProjection fails -> apply_wm=false (*num_samples still written
    // at :1812, before the project call at :1814).
    const Mv mv = mvOf(2, 3);
    MacroBlockD xd{};
    WarpedMotionParams wm{};
    WmSampleInfo slots[kRefFrames] = {};

    // Sub A: single sample, no select, project succeeds, shut_approx skips bands.
    g_selReturn = 0;
    g_projReturn = false;
    slots[kLastFrame] = makeSample(1);
    std::uint8_t numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, true,
                                 oracleSelect, oracleProject) == true);
    CHECK(numSamples == 1);

    // Sub B: three samples, select compacts to two, project succeeds.
    g_selReturn = 2;
    g_projReturn = false;
    slots[kLastFrame] = makeSample(3);
    numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, true,
                                 oracleSelect, oracleProject) == true);
    CHECK(numSamples == 2);  // selectSamples returned 2

    // Sub C: project fails -> apply_wm false.
    g_selReturn = 0;
    g_projReturn = true;
    slots[kLastFrame] = makeSample(1);
    numSamples = 0xFF;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, true,
                                 oracleSelect, oracleProject) == false);
    CHECK(numSamples == 1);
}

TEST_CASE("warpedMotionParameters applies the lower/upper band gates and shut_approx") {
    // adaptive_mv_pred.c:1816-1825. The band logic runs only when apply_wm &&
    // !shut_approx. Lower gate (:1817-1820): (|alpha|+|beta|)<lower &&
    // (|gamma|+|delta|)<lower -> apply_wm=0. Upper gate (:1821-1824):
    // (4|alpha|+7|beta|)>upper && (4|gamma|+4|delta|)>upper -> apply_wm=0.
    // The third case (large params, no gate fires) is the discriminator: a
    // zero-params or always-false implementation cannot pass it.
    const Mv mv = mvOf(2, 3);
    MacroBlockD xd{};
    WmSampleInfo slots[kRefFrames] = {};
    slots[kLastFrame] = makeSample(1);
    g_projReturn = false;  // project succeeds -> apply_wm starts true
    std::uint8_t numSamples = 0;

    // Case 1 - lower gate fires: quad=1, lower=3 -> 2<3 && 2<3 -> 0. Upper must
    // NOT fire: 4+7=11, 4+4=8, upper=100 -> false.
    g_alpha = g_beta = g_gamma = g_delta = 1;
    WarpedMotionParams wm{};
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, false,
                                 oracleSelect, oracleProject) == false);

    // Case 2 - upper gate fires: quad=10, upper=50 -> 110>50 && 80>50. Lower
    // must NOT fire: 20<5 false.
    g_alpha = g_beta = g_gamma = g_delta = 10;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 5, 50, false,
                                 oracleSelect, oracleProject) == false);

    // Case 3 - no gate fires (discriminator): quad=10, lower=3 (20<3 false),
    // upper=1000 (110>1000 false) -> apply_wm stays true.
    g_alpha = g_beta = g_gamma = g_delta = 10;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 1000, false,
                                 oracleSelect, oracleProject) == true);

    // Case 4 - shut_approx skips the bands: the quad=1/lower=3 params that fire
    // the lower gate in case 1, but shut_approx=true -> apply_wm stays true.
    g_alpha = g_beta = g_gamma = g_delta = 1;
    CHECK(warpedMotionParameters(slots, xd, mv, BLOCK_8X8, 8, 8, kLastFrame, &wm, &numSamples, 3, 100, true,
                                 oracleSelect, oracleProject) == true);
}

// ===========================================================================
// M1-a4c: the 2x2-of-32x32 grid characterization for the inter walk.
// ===========================================================================
// The inter walk's neighbor contexts need all 8x8 mi cells of each 32x32 leaf
// to point at that leaf's MbModeInfo (aom set_mi_offsets fills the extent,
// decodeframe.c:351-357; the light scan reads the top-right cell
// xd->mi[-mi_stride + n8_w], adaptive_mv_pred.c:1213-1219). Leaves TL (0,0),
// TR (0,8), BL (8,0), BR (8,8) on the 16x16-mi / 64x64-px grid; sbSize is the
// BlockSize ENUM BLOCK_64X64 (12) - the pixel 64 is an out-of-bounds table
// read (a4c R9); n8_w = n8_h = 8; the super-block mask makes has_top_right
// true for BL (mask_row 8, mask_col 0) and false for BR (mask 8,8), and the
// top-left cell (7,7) belongs to TL. Expected mode_ctx TL/TR/BL/BR =
// 0/51/51/85 (design sec 1.2). Discriminating control: a sparse grid that
// fills only each leaf's origin cell gives 0/0/0/0 - proving the extent fill
// is what produces the neighbor matches, not the origin cells alone.
namespace {

struct Grid2x2 {
    MbModeInfo cells[4] = {};
    MbModeInfo intraDefault = {};
    MbModeInfo* grid[256] = {};

    Grid2x2() {
        intraDefault.block_mi.mode = NEARESTMV;
        intraDefault.block_mi.ref_frame[0] = kIntraFrame;
        intraDefault.block_mi.ref_frame[1] = kNoneFrame;
        intraDefault.block_mi.use_intrabc = 0;
        intraDefault.bsize = BLOCK_32X32;
        intraDefault.partition = PARTITION_NONE;
        for (int i = 0; i < 256; ++i) grid[i] = &intraDefault;
    }

    // Fill the leaf's whole 8x8 mi extent with its owner (extent fill).
    void fillLeaf(int by, int bx) {
        MbModeInfo& m = cells[by * 2 + bx];
        m.block_mi.mode = NEARESTMV;
        m.block_mi.ref_frame[0] = kLastFrame;
        m.block_mi.ref_frame[1] = kNoneFrame;
        m.block_mi.mv[0] = mvOf(0, 0);
        m.block_mi.mv[1] = mvOf(0, 0);
        m.block_mi.use_intrabc = 0;
        m.bsize = BLOCK_32X32;
        m.partition = PARTITION_NONE;
        const int r0 = by * 8, c0 = bx * 8;
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) grid[(r0 + r) * 16 + (c0 + c)] = &m;
    }

    // Sparse control: only the leaf's origin cell is its owner.
    void fillSparse(int by, int bx) {
        MbModeInfo& m = cells[by * 2 + bx];
        m.block_mi.mode = NEARESTMV;
        m.block_mi.ref_frame[0] = kLastFrame;
        m.block_mi.ref_frame[1] = kNoneFrame;
        m.block_mi.mv[0] = mvOf(0, 0);
        m.block_mi.mv[1] = mvOf(0, 0);
        m.block_mi.use_intrabc = 0;
        m.bsize = BLOCK_32X32;
        m.partition = PARTITION_NONE;
        grid[(by * 8) * 16 + bx * 8] = &m;
    }

    Av1Common cm() const {
        Av1Common c{};
        c.mi_rows = 16;
        c.mi_cols = 16;
        c.mi_stride = 16;
        for (int i = 0; i < kRefFrames; ++i) c.ref_frame_sign_bias[i] = 0;
        return c;
    }

    // The xd carrier for the 32x32 leaf at (by,bx): mi origin (by*8,bx*8),
    // n4 = n8 = 8, tile = whole 16x16-mi frame, true mb edges (set_mi_row_col
    // av1_common_int.h:1361-1364), mi pointing at the leaf origin.
    MacroBlockD xd(int by, int bx) {
        MacroBlockD x{};
        const int miRow = by * 8, miCol = bx * 8;
        const int px = bx * 32, py = by * 32;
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
        x.up_available = miRow > 0;
        x.left_available = miCol > 0;
        x.is_sec_rect = 0;
        x.mb_to_left_edge = -px * 8;
        x.mb_to_top_edge = -py * 8;
        x.mb_to_right_edge = (64 - px - 32) * 8;
        x.mb_to_bottom_edge = (64 - py - 32) * 8;
        x.mi = &grid[miRow * 16 + miCol];
        return x;
    }
};

}  // namespace

TEST_CASE("computeInterModeCtxLight 2x2 32x32 extent-filled grid gives 0/51/51/85") {
    // Z-order fill: TL, TR, BL, BR; query each leaf after its predecessors are
    // filled (only earlier leaves are decoded).
    Grid2x2 g;
    const int order[4][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
    const int want[4] = {0, 51, 51, 85};
    for (int i = 0; i < 4; ++i) {
        const int by = order[i][0], bx = order[i][1];
        MacroBlockD x = g.xd(by, bx);
        CHECK(computeInterModeCtxLight(x, g.cm(), by * 8, bx * 8, kLastFrame, BLOCK_64X64) ==
              want[i]);
        g.fillLeaf(by, bx);
    }
    // Control: origin-only sparse fill gives no neighbor matches at all
    // (0/0/0/0) - the extent fill is what the matches come from.
    Grid2x2 s;
    const int wantSparse[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) {
        const int by = order[i][0], bx = order[i][1];
        MacroBlockD x = s.xd(by, bx);
        CHECK(computeInterModeCtxLight(x, s.cm(), by * 8, bx * 8, kLastFrame, BLOCK_64X64) ==
              wantSparse[i]);
        s.fillSparse(by, bx);
    }
}
