// A5 emission-driver tx-size cluster: the four atomic spans from
// third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c, ported into the l7
// surface. See the per-span comments below for the reference citations and
// the named deviations.
#include <doctest.h>

#include <cstring>
#include <cstdint>

#include "atomic_spans.h"

// set_mi_row_col (entropy_coding.c:4677-4721, 34-39 nb): the MacroBlockD
// edge/availability/sec_rect setup. Pure computation + pointer arithmetic;
// the l6 port inlines this, the atomic span is the named function.
TEST_CASE("set_mi_row_col: edge formula + availability + sec_rect + pointers (entropy_coding.c:4677-4721)") {
    // mi grid base: a small fake grid. mi_stride = 16 (64x64 frame), mi_rows
    // = mi_cols = 16. bh = bw = 1 (a single mi block, BLOCK_4X4's mi extent).
    static const entropy::InterMbMi grid[16 * 16] = {};
    const entropy::InterMbMi* base = grid;

    // (mi_row, mi_col) = (1, 2): not at the tile start (availability), 1x1 block.
    entropy::MiRowColState out{};
    entropy::setMiRowCol(out, base, /*mi_row*/ 1, /*bh*/ 1, /*mi_col*/ 2, /*bw*/ 1,
                         /*mi_stride*/ 16, /*mi_rows*/ 16, /*mi_cols*/ 16,
                         /*mi_row_start*/ 0, /*mi_col_start*/ 0);
    // mb_to_top_edge = -((mi_row * MI_SIZE) * 8) = -(1 * 4 * 8) = -32
    CHECK_EQ(out.mb_to_top_edge, -32);
    // mb_to_bottom_edge = ((mi_rows - bh - mi_row) * MI_SIZE) * 8 = ((16 - 1 - 1) * 4) * 8 = 448
    CHECK_EQ(out.mb_to_bottom_edge, 14 * 4 * 8);
    // mb_to_left_edge = -((mi_col * MI_SIZE) * 8) = -(2 * 4 * 8) = -64
    CHECK_EQ(out.mb_to_left_edge, -64);
    // mb_to_right_edge = ((mi_cols - bw - mi_col) * MI_SIZE) * 8 = ((16 - 1 - 2) * 4) * 8 = 416
    CHECK_EQ(out.mb_to_right_edge, 13 * 4 * 8);
    CHECK_EQ(out.mi_stride, 16);
    // availability: mi_row=1 > tile->mi_row_start=0, mi_col=2 > 0 -> both 1
    CHECK_EQ(out.up_available, 1);
    CHECK_EQ(out.left_available, 1);
    // mi = base + (mi_row * mi_stride + mi_col) = base + (1*16 + 2) = base + 18
    CHECK(out.mi == base + 18);
    // above = mi[-mi_stride] = base + (18 - 16) = base + 2
    CHECK(out.above_mbmi == base + 2);
    // left = mi[-1] = base + 17
    CHECK(out.left_mbmi == base + 17);
    CHECK_EQ(out.n8_w, 1);
    CHECK_EQ(out.n8_h, 1);
    // 1x1 block: neither rect branch fires -> sec_rect = 0
    CHECK_EQ(out.is_sec_rect, 0);
}

// set_mi_row_col: tile-start availability (up/left NULLed) + is_sec_rect.
TEST_CASE("set_mi_row_col: tile-start availability + is_sec_rect rect branches (entropy_coding.c:4677-4721)") {
    static const entropy::InterMbMi grid[16 * 16] = {};
    const entropy::InterMbMi* base = grid;

    // Tile-start block: mi_row=0, mi_col=0 (tile start) -> availability 0, NULLs.
    entropy::MiRowColState out{};
    entropy::setMiRowCol(out, base, 0, 1, 0, 1, 16, 16, 16, 0, 0);
    CHECK_EQ(out.up_available, 0);
    CHECK_EQ(out.left_available, 0);
    CHECK(out.above_mbmi == nullptr);
    CHECK(out.left_mbmi == nullptr);

    // Tile-start at a tile boundary: mi_row = mi_row_start (e.g. a 4x4-mi
    // tile) -> availability 0 (strict >).
    entropy::MiRowColState out2{};
    entropy::setMiRowCol(out2, base, 4, 1, 4, 1, 16, 16, 16, 4, 4);
    CHECK_EQ(out2.up_available, 0);
    CHECK_EQ(out2.left_available, 0);

    // is_sec_rect: n8_w < n8_h (tall rect). mi_col=1, n8_w=1, n8_h=2:
    // (mi_col + n8_w) = 2; (n8_h - 1) = 1; 2 & 1 = 0 -> !(0) = 1 -> sec_rect = 1.
    entropy::MiRowColState out3{};
    entropy::setMiRowCol(out3, base, 0, 2 /*bh*/, 1 /*mi_col*/, 1 /*bw*/,
                         16, 16, 16, 0, 0);
    CHECK_EQ(out3.n8_w, 1);
    CHECK_EQ(out3.n8_h, 2);
    CHECK_EQ(out3.is_sec_rect, 1);

    // is_sec_rect: n8_w < n8_h, other case. mi_col=2, n8_w=2, n8_h=4:
    // (mi_col + n8_w) = 4; (n8_h - 1) = 3; 4 & 3 = 0 -> !(0) = 1 -> sec_rect = 1.
    // (the reference's "last block" case)
    entropy::MiRowColState out4{};
    entropy::setMiRowCol(out4, base, 0, 4 /*bh*/, 2 /*mi_col*/, 2 /*bw*/,
                         16, 16, 16, 0, 0);
    CHECK_EQ(out4.is_sec_rect, 1);

    // is_sec_rect: n8_w > n8_h (wide rect). mi_row=2, n8_w=2, n8_h=1:
    // mi_row & (n8_w - 1) = 2 & 1 = 0 -> sec_rect = 0.
    entropy::MiRowColState out5{};
    entropy::setMiRowCol(out5, base, 2 /*mi_row*/, 1 /*bh*/, 0 /*mi_col*/, 2 /*bw*/,
                         16, 16, 16, 0, 0);
    CHECK_EQ(out5.is_sec_rect, 0);
    // mi_row=3, n8_w=2: 3 & 1 = 1 -> sec_rect = 1
    entropy::MiRowColState out6{};
    entropy::setMiRowCol(out6, base, 3 /*mi_row*/, 1 /*bh*/, 0 /*mi_col*/, 2 /*bw*/,
                         16, 16, 16, 0, 0);
    CHECK_EQ(out6.is_sec_rect, 1);
}

// av1_code_tx_size (entropy_coding.c:4645-4722): the atomic gate + dispatch.
// The distinctive new behavior is the intra arm (writeSelectedTxSize +
// setTxfmCtxs with skip=0) - the inter arm is covered by codeTxSizeInter
// (existing) and the else arm (setTxfmCtxs) by the existing tests.
TEST_CASE("av1_code_tx_size: intra arm writes the depth symbol + skip=0 contexts (entropy_coding.c:4645-4722)") {
    std::uint8_t above[16], left[16];
    std::memset(above, 0xFF, sizeof(above));
    std::memset(left, 0xFF, sizeof(left));
    entropy::InterFc fc;
    entropy::initDefaultInterFrameContext(&fc);
    unsigned char buf[128] = {0};
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    entropy::TxfmCtx xd{above, left, 0, 0};
    // 16x16 block, tx_depth 0 (-> tx_size 16x16), intra (is_inter=0),
    // txModeSelect=1, tx_size_ctx=1. n8w/n8h = 2 (only the first half of the
    // 16x16 block's 4-mi extent is an "active" block - the intra arm's
    // setTxfmCtxs writes exactly n8w/n8h entries; the inter arm's vartx would
    // write the full block extent, 0xff must survive past the mi extent).
    entropy::av1CodeTxSize(&w, &fc, xd, entropy::BLOCK_16X16, 0 /*txDepth*/, 0 /*skip*/,
                           2 /*n8w*/, 2 /*n8h*/, 0 /*is_inter*/, 1 /*txModeSelect*/,
                           1 /*tx_size_ctx*/);
    entropy::odEcStopEncode(&w);
    // the depth symbol was written (tx_size_cat=1, ctx=1, depth=0)
    CHECK(w.pos > 0);
    // intra arm's setTxfmCtxs is called with skip=0 -> 16x16 tx extent over
    // only the n8w=2 mi extent: above[0]=above[1]=16, above[2..3] untouched.
    CHECK_EQ((int)above[0], 16);
    CHECK_EQ((int)above[1], 16);
    CHECK_EQ((int)above[2], 0xFF);
    CHECK_EQ((int)left[0], 16);
    CHECK_EQ((int)left[1], 16);
    CHECK_EQ((int)left[2], 0xFF);
}

// av1_code_tx_size: the gate/else arm (txModeSelect=0, or the bsize <= BLOCK_4X4
// block_signals_txsize gate) - no symbols, setTxfmCtxs with skip && is_inter.
TEST_CASE("av1_code_tx_size: else arm (txModeSelect=0) emits no symbols + skip-extent contexts (entropy_coding.c:4645-4722)") {
    std::uint8_t above[16], left[16];
    std::memset(above, 0, sizeof(above));
    std::memset(left, 0, sizeof(left));
    entropy::InterFc fc;
    entropy::initDefaultInterFrameContext(&fc);
    unsigned char buf[128] = {0};
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    entropy::TxfmCtx xd{above, left, 0, 0};
    // txModeSelect=0: the gate folds false -> else arm; is_inter=1, skip=0.
    entropy::av1CodeTxSize(&w, &fc, xd, entropy::BLOCK_8X8, 0 /*txDepth*/, 0 /*skip*/,
                           2 /*n8w*/, 2 /*n8h*/, 1 /*is_inter*/, 0 /*txModeSelect*/,
                           0 /*tx_size_ctx*/);
    entropy::odEcStopEncode(&w);
    entropy::AomWriter base{};
    unsigned char bbuf[128] = {0};
    base.ec.buf = bbuf;
    entropy::odEcEncReset(&base.ec);
    base.allow_update_cdf = 1;
    base.pos = 0;
    entropy::odEcStopEncode(&base);
    CHECK_EQ(w.pos, base.pos);
    CHECK(std::memcmp(buf, bbuf, w.pos) == 0);
    // setTxfmCtxs with skip && is_inter = 0 && 1 = 0 -> tx extent (8x8)
    CHECK_EQ((int)above[0], 8);
    CHECK_EQ((int)above[1], 8);
    CHECK_EQ((int)left[0], 8);
    CHECK_EQ((int)left[1], 8);
}

// av1_code_tx_size: the block_signals_txsize gate (bsize <= BLOCK_4X4) folds
// false -> the else arm (even with txModeSelect=1 and intra).
TEST_CASE("av1_code_tx_size: bsize <= 4x4 folds false (block_signals_txsize) (entropy_coding.c:4645-4722)") {
    std::uint8_t above[16], left[16];
    std::memset(above, 0, sizeof(above));
    std::memset(left, 0, sizeof(left));
    entropy::InterFc fc;
    entropy::initDefaultInterFrameContext(&fc);
    unsigned char buf[128] = {0};
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    entropy::TxfmCtx xd{above, left, 0, 0};
    // 4x4 block: block_signals_txsize false -> else arm; is_inter=0 (intra).
    entropy::av1CodeTxSize(&w, &fc, xd, entropy::BLOCK_4X4, 0 /*txDepth*/, 0 /*skip*/,
                           1 /*n8w*/, 1 /*n8h*/, 0 /*is_inter*/, 1 /*txModeSelect*/,
                           0 /*tx_size_ctx*/);
    entropy::odEcStopEncode(&w);
    entropy::AomWriter base{};
    unsigned char bbuf[128] = {0};
    base.ec.buf = bbuf;
    entropy::odEcEncReset(&base.ec);
    base.allow_update_cdf = 1;
    base.pos = 0;
    entropy::odEcStopEncode(&base);
    CHECK_EQ(w.pos, base.pos);
    CHECK(std::memcmp(buf, bbuf, w.pos) == 0);
    // setTxfmCtxs with skip && is_inter = 0 && 0 = 0 -> tx extent (4x4)
    CHECK_EQ((int)above[0], 4);
    CHECK_EQ((int)left[0], 4);
}

// code_tx_size (entropy_coding.c:4742-4762): the wrapper - tx_size derivation
// + av1_code_tx_size call. Same behavior as av1CodeTxSize but routed through
// the wrapper; the NA-pointer-resolution wall is threaded implicitly by the
// caller.
TEST_CASE("code_tx_size: wrapper routes tx_size + dispatch (entropy_coding.c:4742-4762)") {
    std::uint8_t above[16], left[16];
    std::memset(above, 0, sizeof(above));
    std::memset(left, 0, sizeof(left));
    entropy::InterFc fc;
    entropy::initDefaultInterFrameContext(&fc);
    unsigned char buf[128] = {0};
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    entropy::TxfmCtx xd{above, left, 0, 0};
    // 16x16 block, tx_depth 1 (-> tx_size 8x8), intra, txModeSelect=0.
    entropy::codeTxSize(&w, &fc, xd, entropy::BLOCK_16X16, 1 /*txDepth*/, 0 /*skip*/,
                        2 /*n8w*/, 2 /*n8h*/, 0 /*is_inter*/, 0 /*txModeSelect*/,
                        0 /*tx_size_ctx*/);
    entropy::odEcStopEncode(&w);
    // txModeSelect=0: else arm -> setTxfmCtxs(8x8, skip=0)
    CHECK_EQ((int)above[0], 8);
    CHECK_EQ((int)above[1], 8);
    CHECK_EQ((int)left[0], 8);
    CHECK_EQ((int)left[1], 8);
    // intra arm via the wrapper (single arm check - the wrapper must pass the
    // tx_size/ctx through to av1CodeTxSize); 16x16 block, tx_depth 0, intra.
    std::memset(above, 0, sizeof(above));
    std::memset(left, 0, sizeof(left));
    entropy::AomWriter w2{};
    w2.ec.buf = buf;
    entropy::odEcEncReset(&w2.ec);
    w2.allow_update_cdf = 1;
    w2.pos = 0;
    entropy::TxfmCtx xd2{above, left, 0, 0};
    entropy::codeTxSize(&w2, &fc, xd2, entropy::BLOCK_16X16, 0 /*txDepth*/, 0 /*skip*/,
                        2 /*n8w*/, 2 /*n8h*/, 0 /*is_inter*/, 1 /*txModeSelect*/,
                        1 /*tx_size_ctx*/);
    entropy::odEcStopEncode(&w2);
    CHECK(w2.pos > 0);
    CHECK_EQ((int)above[0], 16);
    CHECK_EQ((int)above[1], 16);
    CHECK_EQ((int)above[2], 0);
    CHECK_EQ((int)left[0], 16);
}

// ec_update_neighbors (entropy_coding.c:4156-4216, 56-58 nb): the full-extent
// NA write. The partition-context write (covered by updatePartitionContextFull,
// P4-3 tail) plus the skip_coeff / dc_sign / has_uv / cursor parts (new).
TEST_CASE("ec_update_neighbors: skip_coeff=1 writes partition context + dc_sign NA + cb/cr + cursors (entropy_coding.c:4156-4216)") {
    constexpr int N = 64;
    entropy::DcSignLevelCoeffNaT<N> lumaNa{}, cbNa{}, crNa{};
    std::memset(&lumaNa, 0xFF, sizeof(lumaNa));
    std::memset(&cbNa, 0xFF, sizeof(cbNa));
    std::memset(&crNa, 0xFF, sizeof(crNa));
    // 8x8 block at the origin -> mi_w = mi_h = 2; has_uv = true (is_chroma_reference).
    std::uint8_t pAbove[64], pLeft[64];
    std::memset(pAbove, 0xFF, sizeof(pAbove));
    std::memset(pLeft, 0xFF, sizeof(pLeft));
    int coded_area_sb = 0, coded_area_sb_uv = 0;
    entropy::ecUpdateNeighbors<N>(pAbove, pLeft, 0 /*mi_col*/, 0 /*mi_row*/,
                                  entropy::BLOCK_8X8,
                                  &lumaNa, &cbNa, &crNa,
                                  /*skip_coeff*/ true,
                                  /*blk_org_x*/ 0, /*blk_org_y*/ 0,
                                  &coded_area_sb, &coded_area_sb_uv);
    // partition context write: above/left over the 8x8 block's 2-mi extent
    // (partitionContextLookupAbove[BLOCK_8X8] = 30).
    CHECK_EQ((int)pAbove[0], 30);
    CHECK_EQ((int)pAbove[1], 30);
    CHECK_EQ((int)pLeft[0], 30);
    CHECK_EQ((int)pLeft[1], 30);
    // luma dc_sign NA write (value 0 over the 2-mi extent)
    CHECK_EQ((int)lumaNa.above[0], 0);
    CHECK_EQ((int)lumaNa.above[1], 0);
    CHECK_EQ((int)lumaNa.left[0], 0);
    CHECK_EQ((int)lumaNa.left[1], 0);
    // cb/cr NA write (value 0 over the 1-mi extent; 4x4 UV block)
    CHECK_EQ((int)cbNa.above[0], 0);
    CHECK_EQ((int)cbNa.left[0], 0);
    CHECK_EQ((int)crNa.above[0], 0);
    CHECK_EQ((int)crNa.left[0], 0);
    // cursors: luma 8*8 = 64, uv 4*4 = 16
    CHECK_EQ(coded_area_sb, 64);
    CHECK_EQ(coded_area_sb_uv, 16);
}

// ec_update_neighbors: skip_coeff=0 -> partition context write only (no dc_sign
// NA write, no cursor advance).
TEST_CASE("ec_update_neighbors: skip_coeff=0 writes only the partition context (entropy_coding.c:4156-4216)") {
    constexpr int N = 64;
    entropy::DcSignLevelCoeffNaT<N> lumaNa{}, cbNa{}, crNa{};
    std::memset(&lumaNa, 0xFF, sizeof(lumaNa));
    std::memset(&cbNa, 0xFF, sizeof(cbNa));
    std::memset(&crNa, 0xFF, sizeof(crNa));
    std::uint8_t pAbove[64], pLeft[64];
    std::memset(pAbove, 0xFF, sizeof(pAbove));
    std::memset(pLeft, 0xFF, sizeof(pLeft));
    int coded_area_sb = 0, coded_area_sb_uv = 0;
    entropy::ecUpdateNeighbors<N>(pAbove, pLeft, 0 /*mi_col*/, 0 /*mi_row*/,
                                  entropy::BLOCK_8X8,
                                  &lumaNa, &cbNa, &crNa,
                                  /*skip_coeff*/ false,
                                  /*blk_org_x*/ 0, /*blk_org_y*/ 0,
                                  &coded_area_sb, &coded_area_sb_uv);
    // partition context write happens (same as the skip path)
    CHECK_EQ((int)pAbove[0], 30);
    CHECK_EQ((int)pLeft[0], 30);
    // no dc_sign NA write
    CHECK_EQ((int)lumaNa.above[0], 0xFF);
    CHECK_EQ((int)lumaNa.left[0], 0xFF);
    // no cursor advance
    CHECK_EQ(coded_area_sb, 0);
    CHECK_EQ(coded_area_sb_uv, 0);
}

