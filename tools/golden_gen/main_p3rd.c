// tools/golden_gen/main_p3rd.c
// G-P3RD: the compiled-SVT full-RD cost oracle (P3-1). #includes
// svt_p3rd_gen.c (verbatim extracts; extract_p3rd.ps1) over p3rd_shims.h.
// stdout = expected_p3rd.txt, replayed against the port by
// src/l16_rdo/tests/test_p3_1_full_cost.cpp.
//
// Rows (all ints, space separated, tag first):
//   fc_txsz  <case> <bsize> <txMode> <txSize> <txDepth> <skip> <isInter>
//            <upAvail> <leftAvail> <aboveInter> <leftInter> <aboveIn>
//            <leftIn> <mbR> <mbB> <bits> <aboveOut[16]> <leftOut[16]>
//            svt_aom_tx_size_bits (rd_cost.c:1749-1778); Arrays are
//            TXFM_CONTEXT (uint8) printed as ints.
//   fc_txsz_wrap <case> <bsize> <txMode> <txDepth> <isInter> <upAvail>
//            <leftAvail> <aboveInter> <leftInter> <blkOrgX> <blkOrgY>
//            <blockHasCoeff> <bits> <aboveOut[16]> <leftOut[16]>
//            svt_aom_get_tx_size_bits (rd_cost.c:1782-1816); the wrapper
//            copies the na_top/left pointers into ctx->above/left_txfm_context
//            and sets xd/mbmi from the candidate.
//   fc_full  <case> <lambda> <bsize> <txMode> <shutFastRate> <skipCoeffCtx>
//            <skipModeCtx> <tuneSsim> <blkSkipDecision> <isInter> <isCompound>
//            <blockHasCoeff> <skipModeAllowed> <txDepthIn> <fastLumaRate>
//            <fastChromaRate> <yCoeffBits> <cbCoeffBits> <crCoeffBits>
//            <ySsd0> <ySsd1> <cbSsd0> <cbSsd1> <crSsd0> <crSsd1>
//            <ySsim0> <ySsim1> <cbSsim0> <cbSsim1> <crSsim0> <crSsim1>
//            <blkOrgX> <blkOrgY> <fullCost> <totalRate> <fullDist>
//            <blockHasCoeffOut> <yHasCoeff> <uHasCoeff> <vHasCoeff>
//            <cntNzCoeff> <txDepthOut> <txType0> <txType1> <txTypeUv>
//            <quantDcY0> <eobY0> <skipModeOut> <fullCostSsim>
//            <aboveOut[16]> <leftOut[16]>
//            svt_aom_full_cost (rd_cost.c:1349-1470); 81 columns.
//   fc_full_pd0 <case> <lambda> <yCoeffBits> <yDist> <fullCost>
//            svt_aom_full_cost_pd0 (rd_cost.c:1330-1343).
//   rd_quad  <case> <sqSize> <bsize> <hasUv> <uvMode> <x> <y> <cx> <cy>
//            <d0> <d1> <d2> <d3>
//            calc_scr_to_recon_dist_per_quadrant (product_coding_loop.c:
//            7980-8033) over the fixed src/recon plane fixture below (luma
//            96x96 stride 96, chroma 48x48 stride 48; src[i] = (i*7 +
//            (i/96)*13 + 3) & 0xFF, rec[i] = (i*5 + (i/96)*11 + 17) & 0xFF;
//            u/v use src[i] = (i*3 + 5) & 0xFF / (i*11 + 7) & 0xFF and
//            rec[i] = (i*9 + 29) & 0xFF / (i*13 + 31) & 0xFF). Quadrant order
//            c + (r << 1): d0 = (0,0), d1 = (1,0), d2 = (0,1), d3 = (1,1).
//
// The rate-table fixture (identical formula in test_p3_1_full_cost.cpp):
//   skip_fac_bits[c][0] = 100 + c*17;          [c][1] = 130 + c*19
//   skip_mode_fac_bits[c][0] = 150 + c*23;     [c][1] = 180 + c*29
//   partition_fac_bits[ctx][p] = 200 + ctx*31 + p*7
//   tx_size_fac_bits[cat][c][d] = 300 + cat*41 + c*13 + d*5
//   txfm_partition_fac_bits[ctx][0] = 400 + ctx*11; [ctx][1] = 450 + ctx*13
// The tables are inputs to the cost composition (the rate tables themselves
// are G2's pinned surface); formula values keep the oracle independent of
// the CDF-fill world while exercising every lookup index.

#include "svt_p3rd_gen.c"

static MdRateEstimationContext g_me;
static PictureParentControlSet g_ppcs;
static PictureControlSet      g_pcs;
static ModeDecisionContext    g_ctx;
static BlkStruct              g_blk;
static BlockGeom              g_geom;
static MacroBlockD            g_xd;
static MbModeInfo             g_cur, g_above, g_left;
static MbModeInfo*            g_miPtr[3];
static NeighborArrayUnit      g_na;
static uint8_t                g_topArr[64], g_leftArr[64];
static uint8_t                g_aboveCtx[32], g_leftCtx[32];
static ModeDecisionCandidate  g_cand;
static ModeDecisionCandidateBuffer g_bf;
static uint64_t               g_fullCost, g_fullCostSsim;

static void init_rate_tables(void) {
    int c, p, cat, d, ctx;
    memset(&g_me, 0, sizeof(g_me));
    for (c = 0; c < SKIP_CONTEXTS; ++c) {
        g_me.skip_fac_bits[c][0] = 100 + c * 17;
        g_me.skip_fac_bits[c][1] = 130 + c * 19;
        g_me.skip_mode_fac_bits[c][0] = 150 + c * 23;
        g_me.skip_mode_fac_bits[c][1] = 180 + c * 29;
    }
    for (ctx = 0; ctx < PARTITION_CONTEXTS; ++ctx)
        for (p = 0; p < EXT_PARTITION_TYPES; ++p)
            g_me.partition_fac_bits[ctx][p] = 200 + ctx * 31 + p * 7;
    for (cat = 0; cat < 4; ++cat)
        for (c = 0; c < 3; ++c)
            for (d = 0; d <= MAX_TX_DEPTH; ++d)
                g_me.tx_size_fac_bits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
    for (ctx = 0; ctx < 21; ++ctx) {
        g_me.txfm_partition_fac_bits[ctx][0] = 400 + ctx * 11;
        g_me.txfm_partition_fac_bits[ctx][1] = 450 + ctx * 13;
    }
}

static void reset_ctx(void) {
    memset(&g_ctx, 0, sizeof(g_ctx));
    memset(&g_blk, 0, sizeof(g_blk));
    memset(&g_geom, 0, sizeof(g_geom));
    memset(&g_xd, 0, sizeof(g_xd));
    memset(&g_cur, 0, sizeof(g_cur));
    memset(&g_above, 0, sizeof(g_above));
    memset(&g_left, 0, sizeof(g_left));
    memset(&g_cand, 0, sizeof(g_cand));
    memset(&g_bf, 0, sizeof(g_bf));
    g_ppcs.frm_hdr.tx_mode = TX_MODE_LARGEST;
    g_pcs.ppcs = &g_ppcs;
    g_ctx.md_rate_est_ctx = &g_me;
    g_ctx.blk_ptr = &g_blk;
    g_ctx.blk_geom = &g_geom;
    g_ctx.txfm_context_array = &g_na;
    g_ctx.above_txfm_context = g_aboveCtx;
    g_ctx.left_txfm_context = g_leftCtx;
    g_blk.av1xd = &g_xd;
    g_xd.mi = g_miPtr;
    g_miPtr[0] = &g_cur;
    g_xd.above_mbmi = &g_above;
    g_xd.left_mbmi = &g_left;
    g_xd.above_txfm_context = g_aboveCtx;
    g_xd.left_txfm_context = g_leftCtx;
    g_na.top_array = g_topArr;
    g_na.left_array = g_leftArr;
    g_bf.cand = &g_cand;
    g_bf.full_cost = &g_fullCost;
    g_bf.full_cost_ssim = &g_fullCostSsim;
}

static void print_row(const char* tag, const long long* v, int n) {
    int i;
    printf("%s", tag);
    for (i = 0; i < n; ++i) printf(" %lld", v[i]);
    printf("\n");
}

// ---------------------------------------------------------------------------
// Section 1: svt_aom_tx_size_bits (rd_cost.c:1749-1778)
// ---------------------------------------------------------------------------
struct TxSzCase {
    int bsize, txMode, txSize, txDepth, skip, isInter;
    int upAvail, leftAvail, aboveInter, leftInter;
    int aboveIn, leftIn, mbR, mbB;
};
static const struct TxSzCase kTxSz[] = {
    /* 0 */ {BLOCK_8X8,   TX_MODE_SELECT,  TX_4X4,   0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0},
    /* 1 */ {BLOCK_8X8,   TX_MODE_SELECT,  TX_4X4,   0, 0, 1, 0, 1, 1, 1, 0, 0, 0, 0},
    /* 2 */ {BLOCK_8X8,   TX_MODE_SELECT,  TX_8X8,   1, 0, 1, 1, 1, 1, 1, 8, 8, 0, 0},
    /* 3 */ {BLOCK_16X16, TX_MODE_SELECT,  TX_16X16, 0, 0, 0, 1, 1, 0, 0, 16, 16, 0, 0},
    /* 4 */ {BLOCK_16X16, TX_MODE_SELECT,  TX_8X8,   1, 0, 0, 1, 1, 0, 0, 8, 8, 0, 0},
    /* 5 */ {BLOCK_16X16, TX_MODE_SELECT,  TX_8X8,   1, 0, 1, 1, 1, 1, 1, 4, 4, 0, 0},
    /* 6 */ {BLOCK_32X32, TX_MODE_SELECT,  TX_32X32, 0, 0, 0, 1, 1, 0, 0, 32, 32, 0, 0},
    /* 7 */ {BLOCK_32X32, TX_MODE_SELECT,  TX_16X16, 1, 0, 0, 1, 1, 0, 0, 16, 16, 0, 0},
    /* 8 */ {BLOCK_32X32, TX_MODE_SELECT,  TX_16X16, 0, 0, 1, 1, 1, 1, 1, 8, 8, 0, 0},
    /* 9 */ {BLOCK_64X64, TX_MODE_SELECT,  TX_64X64, 0, 0, 0, 1, 1, 0, 0, 64, 64, 0, 0},
    /* 10 */{BLOCK_64X64, TX_MODE_SELECT,  TX_32X32, 1, 0, 0, 1, 1, 0, 0, 32, 32, 0, 0},
    /* 11 */{BLOCK_64X64, TX_MODE_SELECT,  TX_32X32, 0, 0, 1, 1, 1, 1, 1, 16, 16, 0, 0},
    /* 12 */{BLOCK_64X64, TX_MODE_SELECT,  TX_16X16, 2, 0, 1, 0, 1, 1, 0, 8, 8, 0, 0},
    /* 13 */{BLOCK_8X8,   TX_MODE_LARGEST, TX_4X4,   0, 1, 1, 1, 1, 1, 1, 4, 4, 0, 0},
    /* 14 */{BLOCK_16X16, TX_MODE_LARGEST, TX_16X16, 0, 0, 0, 1, 0, 0, 0, 16, 0, 0, 0},
    /* 15 */{BLOCK_32X32, TX_MODE_LARGEST, TX_32X32, 0, 0, 1, 1, 1, 1, 1, 32, 32, 0, 0},
    /* 16 */{BLOCK_8X16,  TX_MODE_SELECT,  TX_8X16,  0, 0, 1, 1, 1, 1, 1, 8, 16, 0, 0},
    /* 17 */{BLOCK_16X8,  TX_MODE_SELECT,  TX_16X8,  0, 0, 0, 1, 1, 0, 0, 16, 8, 0, 0},
    /* 18 */{BLOCK_64X64, TX_MODE_SELECT,  TX_32X32, 0, 0, 1, 1, 1, 1, 1, 16, 16, -32, -32},
    /* 19 */{BLOCK_16X16, TX_MODE_SELECT,  TX_8X8,   1, 0, 0, 1, 0, 0, 0, 8, 8, 0, 0},
};

static void emit_txsz(void) {
    int c;
    for (c = 0; c < (int)(sizeof(kTxSz) / sizeof(kTxSz[0])); ++c) {
        const struct TxSzCase* k = &kTxSz[c];
        int i;
        long long row[64];
        uint64_t bits;
        reset_ctx();
        g_ppcs.frm_hdr.tx_mode = (TxMode)k->txMode;
        g_geom.bsize = (BlockSize)k->bsize;
        g_geom.bwidth = block_size_wide[k->bsize];
        g_geom.bheight = block_size_high[k->bsize];
        g_cur.bsize = (BlockSize)k->bsize;
        g_cur.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_cur.block_mi.ref_frame[1] = NONE_FRAME;
        g_cur.block_mi.use_intrabc = 0;
        g_cur.block_mi.tx_depth = (uint8_t)k->txDepth;
        g_above.bsize = (BlockSize)k->bsize;
        g_above.block_mi.ref_frame[0] = k->aboveInter ? LAST_FRAME : INTRA_FRAME;
        g_above.block_mi.ref_frame[1] = NONE_FRAME;
        g_left.bsize = (BlockSize)k->bsize;
        g_left.block_mi.ref_frame[0] = k->leftInter ? LAST_FRAME : INTRA_FRAME;
        g_left.block_mi.ref_frame[1] = NONE_FRAME;
        g_ctx.blk_org_x = 0;
        g_ctx.blk_org_y = 0;
        g_xd.up_available = (int8_t)k->upAvail;
        g_xd.left_available = (int8_t)k->leftAvail;
        g_xd.mb_to_right_edge = k->mbR;
        g_xd.mb_to_bottom_edge = k->mbB;
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 3);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 3);
        for (i = 0; i < 16; ++i) {
            g_aboveCtx[i] = (uint8_t)k->aboveIn;
            g_leftCtx[i] = (uint8_t)k->leftIn;
        }
        for (i = 16; i < 32; ++i) {
            g_aboveCtx[i] = 0xAA;
            g_leftCtx[i] = 0xAA;
        }
        bits = svt_aom_tx_size_bits(&g_pcs, 0, &g_me, &g_xd, &g_cur, (TxSize)k->txSize,
                                    (TxMode)k->txMode, (BlockSize)k->bsize, (uint8_t)k->skip, NULL, 0);
        row[0] = c;
        row[1] = k->bsize;
        row[2] = k->txMode;
        row[3] = k->txSize;
        row[4] = k->txDepth;
        row[5] = k->skip;
        row[6] = k->isInter;
        row[7] = k->upAvail;
        row[8] = k->leftAvail;
        row[9] = k->aboveInter;
        row[10] = k->leftInter;
        row[11] = k->aboveIn;
        row[12] = k->leftIn;
        row[13] = k->mbR;
        row[14] = k->mbB;
        row[15] = (long long)bits;
        for (i = 0; i < 16; ++i) row[16 + i] = g_aboveCtx[i];
        for (i = 0; i < 16; ++i) row[32 + i] = g_leftCtx[i];
        print_row("fc_txsz", row, 48);
    }
}

// ---------------------------------------------------------------------------
// Section 2: svt_aom_get_tx_size_bits (rd_cost.c:1782-1816)
// ---------------------------------------------------------------------------
struct TxSzWrapCase {
    int bsize, txMode, txDepth, isInter, upAvail, leftAvail, aboveInter, leftInter;
    int blkOrgX, blkOrgY, blockHasCoeff;
};
static const struct TxSzWrapCase kTxSzWrap[] = {
    /* 0 */ {BLOCK_64X64, TX_MODE_SELECT,  0, 1, 1, 1, 1, 1, 16, 16, 1},
    /* 1 */ {BLOCK_64X64, TX_MODE_SELECT,  0, 0, 1, 1, 0, 0, 32, 8, 1},
    /* 2 */ {BLOCK_64X64, TX_MODE_SELECT,  1, 0, 1, 0, 0, 0, 8, 32, 1},
    /* 3 */ {BLOCK_32X32, TX_MODE_SELECT,  0, 1, 1, 1, 1, 1, 8, 8, 1},
    /* 4 */ {BLOCK_32X32, TX_MODE_SELECT,  0, 0, 1, 1, 0, 0, 24, 24, 1},
    /* 5 */ {BLOCK_8X8,   TX_MODE_SELECT,  0, 0, 1, 1, 0, 0, 8, 8, 1},
    /* 6 */ {BLOCK_8X8,   TX_MODE_SELECT,  0, 1, 1, 1, 1, 1, 8, 8, 0},
    /* 7 */ {BLOCK_16X16, TX_MODE_SELECT,  0, 0, 1, 1, 0, 0, 16, 16, 1},
    /* 8 */ {BLOCK_16X16, TX_MODE_SELECT,  1, 0, 0, 1, 0, 0, 16, 16, 1},
    /* 9 */ {BLOCK_64X64, TX_MODE_LARGEST, 0, 1, 1, 1, 1, 1, 16, 16, 1},
    /* 10 */{BLOCK_16X32, TX_MODE_SELECT,  0, 1, 1, 1, 1, 1, 16, 16, 1},
    /* 11 */{BLOCK_128X128, TX_MODE_SELECT, 0, 0, 1, 1, 0, 0, 0, 0, 1},
};

static void emit_txsz_wrap(void) {
    int c;
    for (c = 0; c < (int)(sizeof(kTxSzWrap) / sizeof(kTxSzWrap[0])); ++c) {
        const struct TxSzWrapCase* k = &kTxSzWrap[c];
        int i;
        long long row[48];
        uint64_t bits;
        reset_ctx();
        g_ppcs.frm_hdr.tx_mode = (TxMode)k->txMode;
        g_geom.bsize = (BlockSize)k->bsize;
        g_geom.bwidth = (uint8_t)block_size_wide[k->bsize];
        g_geom.bheight = (uint8_t)block_size_high[k->bsize];
        g_cur.bsize = (BlockSize)k->bsize;
        g_cur.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_cur.block_mi.ref_frame[1] = NONE_FRAME;
        g_cur.block_mi.use_intrabc = 0;
        g_cur.block_mi.tx_depth = (uint8_t)k->txDepth;
        g_above.bsize = (BlockSize)k->bsize;
        g_above.block_mi.ref_frame[0] = k->aboveInter ? LAST_FRAME : INTRA_FRAME;
        g_above.block_mi.ref_frame[1] = NONE_FRAME;
        g_left.bsize = (BlockSize)k->bsize;
        g_left.block_mi.ref_frame[0] = k->leftInter ? LAST_FRAME : INTRA_FRAME;
        g_left.block_mi.ref_frame[1] = NONE_FRAME;
        g_ctx.blk_org_x = (uint16_t)k->blkOrgX;
        g_ctx.blk_org_y = (uint16_t)k->blkOrgY;
        g_xd.up_available = (int8_t)k->upAvail;
        g_xd.left_available = (int8_t)k->leftAvail;
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 3);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 3);
        g_cand.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_cand.block_mi.ref_frame[1] = NONE_FRAME;
        g_cand.block_mi.use_intrabc = 0;
        g_cand.block_mi.tx_depth = (uint8_t)k->txDepth;
        for (i = 0; i < 64; ++i) {
            g_topArr[i] = (uint8_t)((i * 5 + c * 7 + 2) & 0x3F);
            g_leftArr[i] = (uint8_t)((i * 3 + c * 11 + 4) & 0x3F);
        }
        for (i = 0; i < 32; ++i) {
            g_aboveCtx[i] = 0xAA;
            g_leftCtx[i] = 0xAA;
        }
        bits = svt_aom_get_tx_size_bits(&g_bf, &g_ctx, &g_pcs, (uint8_t)k->txDepth,
                                        k->blockHasCoeff != 0);
        row[0] = c;
        row[1] = k->bsize;
        row[2] = k->txMode;
        row[3] = k->txDepth;
        row[4] = k->isInter;
        row[5] = k->upAvail;
        row[6] = k->leftAvail;
        row[7] = k->aboveInter;
        row[8] = k->leftInter;
        row[9] = k->blkOrgX;
        row[10] = k->blkOrgY;
        row[11] = k->blockHasCoeff;
        row[12] = (long long)bits;
        for (i = 0; i < 16; ++i) row[13 + i] = g_aboveCtx[i];
        for (i = 0; i < 16; ++i) row[29 + i] = g_leftCtx[i];
        print_row("fc_txsz_wrap", row, 45);
    }
}

// ---------------------------------------------------------------------------
// Section 3: svt_aom_full_cost (rd_cost.c:1349-1470)
// ---------------------------------------------------------------------------
struct FullCase {
    int bsize, txMode, shutFastRate, skipCoeffCtx, skipModeCtx, tuneSsim;
    int blkSkipDecision, isInter, isCompound, blockHasCoeff, skipModeAllowed;
    int txDepthIn, fastLumaRate, fastChromaRate;
    int yCoeffBits, cbCoeffBits, crCoeffBits;
    int ySsd0, ySsd1, cbSsd0, cbSsd1, crSsd0, crSsd1;
    int ySsim0, ySsim1, cbSsim0, cbSsim1, crSsim0, crSsim1;
    int lambda;
    int blkOrgX, blkOrgY;
};
static const struct FullCase kFull[] = {
    /* 0 intra, largest, no coeffs */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 100, 40,
     0, 0, 0, 500, 0, 100, 0, 30, 0, 0, 0, 0, 0, 0, 0, 33847, 0, 0},
    /* 1 inter NEWMV, coeffs, skip decision off -> non-skip kept */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 2, 1, 0, 0, 1, 0, 1, 0, 0, 220, 90,
     1400, 320, 280, 9000, 600, 2200, 500, 700, 400, 0, 0, 0, 0, 0, 0, 33847, 0, 0},
    /* 2 inter NEWMV, skip decision on, skip wins -> clears coeffs/tx types */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 2, 1, 0, 1, 1, 0, 1, 0, 0, 220, 90,
     1400, 320, 280, 9000, 200, 2200, 100, 700, 60, 0, 0, 0, 0, 0, 0, 33847, 0, 0},
    /* 3 inter NEWMV, skip_mode_allowed, skip mode wins (<=) */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 100, 30,
     80, 40, 20, 4000, 300, 800, 100, 300, 100, 0, 0, 0, 0, 0, 0, 50000, 0, 0},
    /* 4 inter NEWMV, skip_mode_allowed, skip mode loses */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 100, 30,
     80, 40, 20, 4000, 3900, 800, 1100, 300, 1300, 0, 0, 0, 0, 0, 0, 50000, 0, 0},
    /* 5 intra, tune_ssim 1 -> full_cost_ssim set */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 150, 60,
     300, 120, 80, 5000, 0, 900, 0, 400, 0, 5000, 0, 900, 0, 400, 0, 33847, 0, 0},
    /* 6 compound NEAREST_NEARESTMV, coeffs, skip decision off */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 2, 1, 0, 0, 1, 1, 1, 0, 0, 180, 70,
     900, 200, 150, 7000, 400, 1500, 300, 600, 200, 0, 0, 0, 0, 0, 0, 33847, 0, 0},
    /* 7 inter, TX_MODE_SELECT, 64x64 txDepth 0, coeffs -> vartx bits (non-skip) */
    {BLOCK_64X64, TX_MODE_SELECT, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 260, 100,
     1800, 500, 350, 12000, 700, 2500, 500, 900, 400, 0, 0, 0, 0, 0, 0, 33847, 16, 16},
    /* 8 inter, TX_MODE_SELECT, 32x32 txDepth 1, coeffs */
    {BLOCK_32X32, TX_MODE_SELECT, 0, 2, 1, 0, 0, 1, 0, 1, 0, 1, 240, 80,
     1300, 300, 220, 8000, 500, 1800, 400, 700, 300, 0, 0, 0, 0, 0, 0, 33847, 8, 8},
    /* 9 inter, TX_MODE_SELECT, 32x32 txDepth 0, skip decision wins -> skip tx bits */
    {BLOCK_32X32, TX_MODE_SELECT, 0, 2, 1, 0, 1, 1, 0, 1, 0, 0, 200, 70,
     1200, 250, 180, 7000, 150, 1600, 80, 600, 40, 0, 0, 0, 0, 0, 0, 33847, 8, 8},
    /* 10 inter, TX_MODE_SELECT, 64x64 txDepth 0, no coeffs (skip path) */
    {BLOCK_64X64, TX_MODE_SELECT, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 33847, 16, 16},
    /* 11 intra, TX_MODE_SELECT, 32x32 txDepth 0, coeffs -> selected tx size bits */
    {BLOCK_32X32, TX_MODE_SELECT, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 160, 50,
     1000, 200, 150, 6000, 300, 1200, 200, 500, 100, 0, 0, 0, 0, 0, 0, 33847, 8, 8},
    /* 12 intra, TX_MODE_SELECT, 32x32 txDepth 1, coeffs */
    {BLOCK_32X32, TX_MODE_SELECT, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 170, 55,
     1100, 230, 170, 6500, 350, 1300, 250, 550, 150, 0, 0, 0, 0, 0, 0, 33847, 8, 8},
    /* 13 intra, TX_MODE_SELECT, 64x64 txDepth 0, no coeffs -> skip tx bits
       (cost_selected_tx_size cat 3 / depth 0) + txfm context set */
    {BLOCK_64X64, TX_MODE_SELECT, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 33847, 32, 8},
    /* 14 shut_fast_rate 1, TX_MODE_SELECT -> tx bits skipped */
    {BLOCK_64X64, TX_MODE_SELECT, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 250, 95,
     1600, 400, 300, 10000, 600, 2000, 450, 800, 350, 0, 0, 0, 0, 0, 0, 33847, 16, 16},
    /* 15 blk_skip_decision 0, skip would win -> non-skip kept */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 2, 1, 0, 0, 1, 0, 1, 0, 0, 220, 90,
     1400, 320, 280, 9000, 200, 2200, 100, 700, 60, 0, 0, 0, 0, 0, 0, 33847, 0, 0},
    /* 16 lambda 5000 (low) on the non-skip fixture */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 2, 1, 0, 0, 1, 0, 1, 0, 0, 220, 90,
     1400, 320, 280, 9000, 600, 2200, 500, 700, 400, 0, 0, 0, 0, 0, 0, 5000, 0, 0},
    /* 17 tune_ssim 1 + skip_mode_allowed, skip mode wins -> ssim cleared state */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 100, 30,
     90, 45, 25, 4000, 300, 800, 100, 300, 100, 3000, 250, 700, 90, 250, 90, 50000, 0, 0},
    /* 18 skip-decision TIE at lambda 32768: R1=211,D1=100 vs R2=165,D2=123 ->
       both RDCOST 26304; reference `skip_cost < non_skip_cost` keeps non-skip */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 1, 0, 0, 1, 1, 0, 1, 0, 0, 10, 6,
     78, 0, 0, 60, 70, 30, 35, 10, 18, 0, 0, 0, 0, 0, 0, 32768, 0, 0},
    /* 19 skip-mode TIE at lambda 50000: mode rate 180 / dist 450 == skip-mode
       rate 180 / dist 450; reference `skip_mode_cost <= mode_cost` adopts it */
    {BLOCK_32X32, TX_MODE_LARGEST, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 30, 20,
     0, 0, 0, 300, 200, 100, 100, 50, 150, 0, 0, 0, 0, 0, 0, 50000, 0, 0},
    /* 20 skip adoption with txDepthIn 1 + TX_MODE_SELECT: non-skip vartx
       bits at txDepth 1, then skip wins and clears txDepth 1 -> 0 */
    {BLOCK_32X32, TX_MODE_SELECT, 0, 2, 1, 0, 1, 1, 0, 1, 0, 1, 200, 70,
     1200, 250, 180, 7000, 150, 1600, 80, 600, 40, 0, 0, 0, 0, 0, 0, 33847, 8, 8},
};

static void emit_full(void) {
    int c;
    for (c = 0; c < (int)(sizeof(kFull) / sizeof(kFull[0])); ++c) {
        const struct FullCase* k = &kFull[c];
        int i;
        long long row[84];
        uint64_t yDist[2][2], cbDist[2][2], crDist[2][2];
        uint64_t yCoeffBits, cbCoeffBits, crCoeffBits;
        reset_ctx();
        g_ppcs.frm_hdr.tx_mode = (TxMode)k->txMode;
        g_ctx.skip_coeff_ctx = (uint8_t)k->skipCoeffCtx;
        g_ctx.skip_mode_ctx = (uint8_t)k->skipModeCtx;
        g_ctx.tune_ssim_level = (uint8_t)k->tuneSsim;
        g_ctx.shut_fast_rate = (uint8_t)k->shutFastRate;
        g_ctx.blk_skip_decision = (uint8_t)k->blkSkipDecision;
        g_ctx.blk_org_x = (uint16_t)k->blkOrgX;
        g_ctx.blk_org_y = (uint16_t)k->blkOrgY;
        g_geom.bsize = (BlockSize)k->bsize;
        g_geom.bwidth = (uint8_t)block_size_wide[k->bsize];
        g_geom.bheight = (uint8_t)block_size_high[k->bsize];
        g_cur.bsize = (BlockSize)k->bsize;
        g_cur.block_mi.mode = k->isInter ? (k->isCompound ? NEAREST_NEARESTMV : NEWMV) : DC_PRED;
        g_cur.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_cur.block_mi.ref_frame[1] = k->isCompound ? BWDREF_FRAME : NONE_FRAME;
        g_cur.block_mi.use_intrabc = 0;
        g_cur.block_mi.skip_mode = 0;
        g_cur.block_mi.tx_depth = (uint8_t)k->txDepthIn;
        g_above.bsize = (BlockSize)k->bsize;
        g_above.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_above.block_mi.ref_frame[1] = NONE_FRAME;
        g_left.bsize = (BlockSize)k->bsize;
        g_left.block_mi.ref_frame[0] = k->isInter ? LAST_FRAME : INTRA_FRAME;
        g_left.block_mi.ref_frame[1] = NONE_FRAME;
        g_xd.up_available = 1;
        g_xd.left_available = 1;
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 3);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 3);
        for (i = 0; i < 64; ++i) {
            g_topArr[i] = (uint8_t)((i * 5 + c * 7 + 2) & 0x3F);
            g_leftArr[i] = (uint8_t)((i * 3 + c * 11 + 4) & 0x3F);
        }
        for (i = 0; i < 32; ++i) {
            g_aboveCtx[i] = 0xAA;
            g_leftCtx[i] = 0xAA;
        }
        memset(&g_cand, 0, sizeof(g_cand));
        g_cand.block_mi.mode = g_cur.block_mi.mode;
        g_cand.block_mi.ref_frame[0] = g_cur.block_mi.ref_frame[0];
        g_cand.block_mi.ref_frame[1] = g_cur.block_mi.ref_frame[1];
        g_cand.block_mi.use_intrabc = 0;
        g_cand.block_mi.skip_mode = 0;
        g_cand.block_mi.tx_depth = (uint8_t)k->txDepthIn;
        g_cand.transform_type[0] = ADST_DCT;
        g_cand.transform_type[1] = DCT_ADST;
        g_cand.transform_type[2] = ADST_ADST;
        g_cand.transform_type[3] = IDTX;
        g_cand.transform_type_uv = ADST_DCT;
        g_cand.skip_mode_allowed = k->skipModeAllowed != 0;
        g_cand.drl_index = 0;
        g_bf.cand = &g_cand;
        g_bf.fast_luma_rate = (uint64_t)k->fastLumaRate;
        g_bf.fast_chroma_rate = (uint64_t)k->fastChromaRate;
        g_bf.block_has_coeff = (uint8_t)k->blockHasCoeff;
        g_bf.y_has_coeff = (uint16_t)(k->blockHasCoeff ? 0x0005 : 0);
        g_bf.u_has_coeff = (uint8_t)(k->blockHasCoeff ? 1 : 0);
        g_bf.v_has_coeff = (uint8_t)(k->blockHasCoeff ? 1 : 0);
        g_bf.cnt_nz_coeff = (uint16_t)(k->blockHasCoeff ? 42 : 0);
        g_bf.quant_dc.y[0] = (uint8_t)(k->blockHasCoeff ? 7 : 0);
        g_bf.quant_dc.u[0] = (uint8_t)(k->blockHasCoeff ? 3 : 0);
        g_bf.quant_dc.v[0] = (uint8_t)(k->blockHasCoeff ? 2 : 0);
        g_bf.eob.y[0] = (uint16_t)(k->blockHasCoeff ? 9 : 0);
        g_bf.eob.u[0] = (uint16_t)(k->blockHasCoeff ? 4 : 0);
        g_bf.eob.v[0] = (uint16_t)(k->blockHasCoeff ? 3 : 0);
        g_bf.total_rate = 0;
        g_bf.full_dist = 0;
        g_fullCost = 0;
        g_fullCostSsim = 0;
        yDist[DIST_SSD][0] = (uint64_t)k->ySsd0;
        yDist[DIST_SSD][1] = (uint64_t)k->ySsd1;
        cbDist[DIST_SSD][0] = (uint64_t)k->cbSsd0;
        cbDist[DIST_SSD][1] = (uint64_t)k->cbSsd1;
        crDist[DIST_SSD][0] = (uint64_t)k->crSsd0;
        crDist[DIST_SSD][1] = (uint64_t)k->crSsd1;
        yDist[DIST_SSIM][0] = (uint64_t)k->ySsim0;
        yDist[DIST_SSIM][1] = (uint64_t)k->ySsim1;
        cbDist[DIST_SSIM][0] = (uint64_t)k->cbSsim0;
        cbDist[DIST_SSIM][1] = (uint64_t)k->cbSsim1;
        crDist[DIST_SSIM][0] = (uint64_t)k->crSsim0;
        crDist[DIST_SSIM][1] = (uint64_t)k->crSsim1;
        yCoeffBits = (uint64_t)k->yCoeffBits;
        cbCoeffBits = (uint64_t)k->cbCoeffBits;
        crCoeffBits = (uint64_t)k->crCoeffBits;
        svt_aom_full_cost(&g_pcs, &g_ctx, &g_bf, (uint64_t)k->lambda, yDist, cbDist, crDist,
                          &yCoeffBits, &cbCoeffBits, &crCoeffBits);
        row[0] = c;
        row[1] = k->lambda;
        row[2] = k->bsize;
        row[3] = k->txMode;
        row[4] = k->shutFastRate;
        row[5] = k->skipCoeffCtx;
        row[6] = k->skipModeCtx;
        row[7] = k->tuneSsim;
        row[8] = k->blkSkipDecision;
        row[9] = k->isInter;
        row[10] = k->isCompound;
        row[11] = k->blockHasCoeff;
        row[12] = k->skipModeAllowed;
        row[13] = k->txDepthIn;
        row[14] = k->fastLumaRate;
        row[15] = k->fastChromaRate;
        row[16] = k->yCoeffBits;
        row[17] = k->cbCoeffBits;
        row[18] = k->crCoeffBits;
        row[19] = k->ySsd0;
        row[20] = k->ySsd1;
        row[21] = k->cbSsd0;
        row[22] = k->cbSsd1;
        row[23] = k->crSsd0;
        row[24] = k->crSsd1;
        row[25] = k->ySsim0;
        row[26] = k->ySsim1;
        row[27] = k->cbSsim0;
        row[28] = k->cbSsim1;
        row[29] = k->crSsim0;
        row[30] = k->crSsim1;
        row[31] = k->blkOrgX;
        row[32] = k->blkOrgY;
        row[33] = (long long)g_fullCost;
        row[34] = (long long)g_bf.total_rate;
        row[35] = (long long)g_bf.full_dist;
        row[36] = g_bf.block_has_coeff;
        row[37] = g_bf.y_has_coeff;
        row[38] = g_bf.u_has_coeff;
        row[39] = g_bf.v_has_coeff;
        row[40] = g_bf.cnt_nz_coeff;
        row[41] = g_cand.block_mi.tx_depth;
        row[42] = g_cand.transform_type[0];
        row[43] = g_cand.transform_type[1];
        row[44] = g_cand.transform_type_uv;
        row[45] = g_bf.quant_dc.y[0];
        row[46] = g_bf.eob.y[0];
        row[47] = g_cand.block_mi.skip_mode;
        row[48] = (long long)g_fullCostSsim;
        for (i = 0; i < 16; ++i) row[49 + i] = g_aboveCtx[i];
        for (i = 0; i < 16; ++i) row[65 + i] = g_leftCtx[i];
        print_row("fc_full", row, 81);
    }
}

// ---------------------------------------------------------------------------
// Section 4: svt_aom_full_cost_pd0 (rd_cost.c:1330-1343)
// ---------------------------------------------------------------------------
struct FullPd0Case {
    int lambda, yCoeffBits, yDist, blkOrgX, blkOrgY;
};
static const struct FullPd0Case kFullPd0[] = {
    {33847, 0, 0, 0, 0},
    {33847, 1200, 5000, 0, 0},
    {100000, 300, 900, 0, 0},
    {5000, 0, 0, 8, 8},
    {33847, 7777, 123456, 16, 16},
    {1, 6400, 6400, 0, 0},
};

static void emit_full_pd0(void) {
    int c;
    for (c = 0; c < (int)(sizeof(kFullPd0) / sizeof(kFullPd0[0])); ++c) {
        const struct FullPd0Case* k = &kFullPd0[c];
        long long row[8];
        uint64_t yDist[2];
        uint64_t yCoeffBits;
        reset_ctx();
        g_ppcs.frm_hdr.tx_mode = TX_MODE_LARGEST;
        g_ctx.blk_org_x = (uint16_t)k->blkOrgX;
        g_ctx.blk_org_y = (uint16_t)k->blkOrgY;
        g_geom.bsize = BLOCK_32X32;
        g_geom.bwidth = 32;
        g_geom.bheight = 32;
        g_cur.bsize = BLOCK_32X32;
        g_cur.block_mi.mode = NEWMV;
        g_cur.block_mi.ref_frame[0] = LAST_FRAME;
        g_cur.block_mi.ref_frame[1] = NONE_FRAME;
        memset(&g_cand, 0, sizeof(g_cand));
        g_cand.block_mi = g_cur.block_mi;
        g_bf.cand = &g_cand;
        g_fullCost = 0;
        yDist[0] = (uint64_t)k->yDist;
        yDist[1] = 0;
        yCoeffBits = (uint64_t)k->yCoeffBits;
        svt_aom_full_cost_pd0(&g_ctx, &g_bf, yDist, (uint64_t)k->lambda, &yCoeffBits);
        row[0] = c;
        row[1] = k->lambda;
        row[2] = k->yCoeffBits;
        row[3] = k->yDist;
        row[4] = (long long)g_fullCost;
        print_row("fc_full_pd0", row, 5);
    }
}

// ---------------------------------------------------------------------------
// Section 5 (P3-2): calc_scr_to_recon_dist_per_quadrant
// (product_coding_loop.c:7980-8033) over the fixed src/recon plane fixture.
// ---------------------------------------------------------------------------
static uint8_t g_srcY[96 * 96], g_recY[96 * 96];
static uint8_t g_srcU[48 * 48], g_recU[48 * 48];
static uint8_t g_srcV[48 * 48], g_recV[48 * 48];
static EbPictureBufferDesc g_inBuf, g_recBuf;
static ModeDecisionCandidateBuffer g_phaseBuf;
static ModeDecisionContext g_quadCtx;
static BlkStruct g_quadBlk;

static void init_quad_planes(void) {
    int i;
    for (i = 0; i < 96 * 96; ++i) {
        g_srcY[i] = (uint8_t)((i * 7 + (i / 96) * 13 + 3) & 0xFF);
        g_recY[i] = (uint8_t)((i * 5 + (i / 96) * 11 + 17) & 0xFF);
    }
    for (i = 0; i < 48 * 48; ++i) {
        g_srcU[i] = (uint8_t)((i * 3 + 5) & 0xFF);
        g_recU[i] = (uint8_t)((i * 9 + 29) & 0xFF);
        g_srcV[i] = (uint8_t)((i * 11 + 7) & 0xFF);
        g_recV[i] = (uint8_t)((i * 13 + 31) & 0xFF);
    }
    g_inBuf.y_buffer = g_srcY;
    g_inBuf.u_buffer = g_srcU;
    g_inBuf.v_buffer = g_srcV;
    g_inBuf.y_stride = 96;
    g_inBuf.u_stride = 48;
    g_inBuf.v_stride = 48;
    g_recBuf.y_buffer = g_recY;
    g_recBuf.u_buffer = g_recU;
    g_recBuf.v_buffer = g_recV;
    g_recBuf.y_stride = 96;
    g_recBuf.u_stride = 48;
    g_recBuf.v_stride = 48;
}

struct RdQuadCase {
    int sqSize, bsize, hasUv, uvMode, x, y, cx, cy;
};
static const struct RdQuadCase kRdQuad[] = {
    /* 0 */ {64, BLOCK_64X64, 0, 0, 0, 0, 0, 0},
    /* 1 */ {64, BLOCK_64X64, 1, 0, 16, 16, 8, 8},
    /* 2 */ {64, BLOCK_64X64, 1, 1, 0, 32, 0, 16},
    /* 3 */ {32, BLOCK_32X32, 1, 0, 8, 8, 4, 4},
    /* 4 */ {32, BLOCK_32X32, 1, 2, 24, 16, 12, 8},
    /* 5 */ {16, BLOCK_16X16, 1, 1, 12, 20, 6, 10},
    /* 6 */ {8, BLOCK_8X8, 1, 0, 4, 4, 2, 2},
    /* 7 */ {4, BLOCK_4X4, 1, 0, 2, 2, 1, 1},
    /* 8 */ {16, BLOCK_8X16, 1, 0, 3, 5, 1, 2},
    /* 9 */ {64, BLOCK_64X64, 1, 1, 0, 0, 0, 0},
    /* 10 */ {32, BLOCK_32X32, 0, 1, 16, 0, 8, 0},
    /* 11 */ {16, BLOCK_16X16, 1, 0, 0, 0, 0, 0},
};

static void emit_rd_quad(void) {
    int c, r;
    for (c = 0; c < (int)(sizeof(kRdQuad) / sizeof(kRdQuad[0])); ++c) {
        const struct RdQuadCase* k = &kRdQuad[c];
        long long row[16];
        reset_ctx();
        g_geom.sq_size = (uint8_t)k->sqSize;
        g_geom.bsize = (BlockSize)k->bsize;
        g_geom.bwidth = (uint8_t)block_size_wide[k->bsize];
        g_geom.bheight = (uint8_t)block_size_high[k->bsize];
        g_quadCtx = g_ctx;  // keeps md_rate_est_ctx/blk_ptr/blk_geom wiring
        g_quadCtx.hbd_md = 0;
        g_quadCtx.has_uv = (uint8_t)k->hasUv;
        g_quadCtx.uv_ctrls.uv_mode = (uint8_t)k->uvMode;
        for (r = 0; r < 4; ++r) g_quadCtx.rec_dist_per_quadrant[r] = 0;
        g_phaseBuf = g_bf;
        g_bf.recon = &g_recBuf;
        calc_scr_to_recon_dist_per_quadrant(&g_quadCtx, &g_inBuf,
                                            (uint32_t)(k->y * 96 + k->x),
                                            (uint32_t)(k->cy * 48 + k->cx), &g_bf,
                                            (uint32_t)(k->y * 96 + k->x),
                                            (uint32_t)(k->cy * 48 + k->cx));
        row[0] = c;
        row[1] = k->sqSize;
        row[2] = k->bsize;
        row[3] = k->hasUv;
        row[4] = k->uvMode;
        row[5] = k->x;
        row[6] = k->y;
        row[7] = k->cx;
        row[8] = k->cy;
        for (r = 0; r < 4; ++r) row[9 + r] = (long long)g_quadCtx.rec_dist_per_quadrant[r];
        print_row("rd_quad", row, 13);
    }
}

int main(void) {
    init_rate_tables();
    init_quad_planes();
    emit_txsz();
    emit_txsz_wrap();
    emit_full();
    emit_full_pd0();
    emit_rd_quad();
    return 0;
}
