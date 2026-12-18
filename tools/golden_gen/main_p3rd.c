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
//   txb      <case> <qindex> <txSize> <txType> <txSizeUv> <txTypeUv>
//            <mode> <filterIntraMode> <reducedTxSet> <subresStep>
//            <fastCoeffEstLevel> <txbSkipY> <txbSkipCb> <txbSkipCr>
//            <dcSignY> <dcSignCb> <dcSignCr> <yOrigin> <cbOrigin>
//            <yEob> <cbEob> <crEob> <yBits> <cbBits> <crBits>
//            svt_aom_txb_estimate_coeff_bits (rd_cost.c:1233-1328) over the
//            default rate tables (qindex 100, token buckets from
//            svt_av1_default_coef_probs + svt_aom_estimate_coefficients_rate;
//            ext-tx rate tables from default_intra/inter_ext_tx_cdf through
//            svt_aom_get_syntax_rate_from_cdf). 19 shapes x 5 eob grid points
//            = 95 rows; component_type = COMPONENT_ALL; coefficient buffers
//            are the LCG fixture below (fill_txb_coeff), placed at the
//            row's origin index, with the last scanned coefficient forced
//            non-zero when eob > 0.
//   txb_pd0  <case> <qindex> <txSize> <mode> <filterIntraMode> <reducedTxSet>
//            <subresStep> <fastCoeffEstLevel> <yOrigin> <yEob> <yBits>
//            svt_aom_txb_estimate_coeff_bits_pd0 (rd_cost.c:1206-1231):
//            19 shapes x 4 eob grid points {0, 1, n/2, n} = 76 rows.
//   txb_comp <case> <qindex> <txSize> <txType> <txSizeUv> <txTypeUv> <mode>
//            <filterIntraMode> <reducedTxSet> <subresStep>
//            <fastCoeffEstLevel> <txbSkipY> <txbSkipCb> <txbSkipCr>
//            <dcSignY> <dcSignCb> <dcSignCr> <yOrigin> <cbOrigin>
//            <yEob> <cbEob> <crEob> <component> <yBits> <cbBits> <crBits>
//            5 rows: component arm dispatch {LUMA, CHROMA, CHROMA_CB,
//            CHROMA_CR, ALL} with qindex {0, 40, 61, 100, 130} (all four
//            TOKEN_CDF_Q_CTXS buckets). Unselected outputs are initialised to
//            the sentinel 0x5A5A5A5AA5A5A5A5 and must stay untouched.
//   txb_upd  <case> <qindex> <txSize> <txType> <txSizeUv> <txTypeUv> <mode>
//            <filterIntraMode> <reducedTxSet> <subresStep>
//            <fastCoeffEstLevel> <txbSkipY> <txbSkipCb> <txbSkipCr>
//            <dcSignY> <dcSignCb> <dcSignCr> <yOrigin> <cbOrigin>
//            <yEob> <cbEob> <crEob> <component> <yBits> <cbBits> <crBits>
//            <cdfHash>
//            8 rows with allow_update_cdf = 1 (component ALL): bits plus the
//            FNV-1a 64 hash of the canonical CDF walk below over the frame
//            context after the call (sum of the updated txb_skip / eob /
//            coeff_base / coeff_br / dc_sign / ext_tx cdfs; order fixed in
//            hash_txb_cdfs()).
//   ctxgen   <case> <sliceType> <shutFastRate> <allowIntrabc> <approxInterRate>
//            <updateSkipCoeffCtx> <upAvail> <leftAvail>
//            <aboveMode> <aboveRef0> <aboveRef1> <aboveSkip> <aboveSkipMode>
//            <aboveIntrabc> <leftMode> <leftRef0> <leftRef1> <leftSkip>
//            <leftSkipMode> <leftIntrabc> <curMode> <curRef0> <curRef1>
//            <curIntrabc> <curSkip> <curSkipMode>
//            <outTxDepth> <outBlkTxDepth> <intraLumaTop> <intraLumaLeft>
//            <isInterCtx> <skipModeCtx> <skipCoeffCtx> <refCount0..7>
//            svt_aom_coding_loop_context_generation (rd_cost.c:1475-1494) run
//            through product_coding_loop_init_fast_loop
//            (product_coding_loop.c:958-964): 6 scenario classes x 4
//            availability patterns (none / up / left / both) = 24 rows. The
//            contexts start at 0x51..0x55, tx_depth at 2/2, and
//            neighbors_ref_counts at 0x50+i so the gates (shut_fast_rate,
//            approx_inter_rate, update_skip_coeff_ctx, slice_type,
//            allow_intrabc) are visible in the outputs. above_mbmi/left_mbmi
//            always point at the neighbour grid entries; xd.mi[-mi_stride] is
//            the above entry and xd.mi[-1] the left entry (mi_stride 3).
//            For the B_SLICE rows the neighbour inter/intra type is
//            independent of availability (bit 1 / bit 2 of the case index),
//            so the collect path counts inter single-ref and compound-ref
//            neighbours; the I_SLICE intrabc rows put intrabc on an
//            available edge (above on row 9, left on row 11).
//
// Coefficient fixture for the txb* sections (identical formula in
// src/l6_pipeline/tests/test_p3_2b_txb.cpp):
//   lcg(s): s = s * 1664525 + 1013904223 (uint32); r = s;
//   mag = (r >> 2) % 24; if ((r & 3) == 0) mag = 0;
//   coeff[i] = ((r >> 8) & 1) ? -mag : mag;
//   seed(case, base) = base + case * 2654435761 (uint32);
//   base: txb 0x5EED0000, txb_pd0 0x5EED1000, txb_comp 0x5EED2000,
//         txb_upd 0x5EED3000.
//   The buffer is uint8_t; the origin index is applied exactly as the
//   reference callers do: (int32_t*)&buffer[origin * sizeof(int32_t)].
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

// ===========================================================================
// P3-4: the full_loop_core single-DCT fixture leaves + prediction callbacks.
// Identical formulas in src/l6_pipeline/tests/test_p3_4_full_loop.cpp.
//
// prediction (block-local planes, blk_geom 32x32 / 16x16 uv):
//   leaf = (blk_org_x >> 5) + (blk_org_y >> 5) * 2
//   predY[r][c] = 128 + ((r*7 + c*11 + leaf*37 + (isInter ? 0 : 60)) % 41) - 20
//   predU[r][c] = 128 + ((r*5 + c*13 + leaf*23 + (isInter ? 0 : 40)) % 31) - 15
//   predV[r][c] = 128 + ((r*11 + c*3 + leaf*29 + (isInter ? 0 : 40)) % 27) - 13
// source frame (64x64 4:2:0):
//   srcY[r][c] = 128 + ((r*13 + c*7 + 3) % 45) - 22
//   srcU[r][c] = 128 + ((r*3 + c*17 + 5) % 33) - 16
//   srcV[r][c] = 128 + ((r*19 + c*5 + 7) % 35) - 17
// The zero-residual rows build the 32x32 / 16x16 block of the source from the
// leaf-0 inter prediction (residual == 0).
//
// fixture leaves (the reference transform / quantizer / inverse-transform
// chains are pinned by their own oracles; P3-4 pins the full-loop orchestration):
//   estimate:  coeff[k] = residual[k] * 8 (raster), three_quad_energy = 0
//   quantize:  q = (k == 0) ? 93 : 112  (reference dc/ac_qlookup_QTX[100]);
//              quant = trunc(coeff / q); recon_coeff = quant * q;
//              eob = last nonzero scan position + 1 (0 if all zero)
//   inv recon: rec[r][c] = clip(pred[r][c] + recon_coeff[r][c] / 8, 0, 255)
// ===========================================================================
#include "p3rd_shims.h"

static void fl_fill_pred_planes(ModeDecisionContext* ctx, ModeDecisionCandidateBuffer* cand_bf, int isInter,
                                int extra) {
    const int bw = ctx->blk_geom->bwidth, bh = ctx->blk_geom->bheight;
    const int bw_uv = ctx->blk_geom->bwidth_uv, bh_uv = ctx->blk_geom->bheight_uv;
    const int leaf = (ctx->blk_org_x >> 5) + ((ctx->blk_org_y >> 5) << 1);
    int r, c;
    for (r = 0; r < bh; ++r)
        for (c = 0; c < bw; ++c)
            cand_bf->pred->y_buffer[r * cand_bf->pred->y_stride + c] =
                (uint8_t)(128 + (((r * 7 + c * 11 + leaf * 37 + (isInter ? 0 : 60)) % 41) - 20) + extra);
    for (r = 0; r < bh_uv; ++r)
        for (c = 0; c < bw_uv; ++c) {
            cand_bf->pred->u_buffer[r * cand_bf->pred->u_stride + c] =
                (uint8_t)(128 + (((r * 5 + c * 13 + leaf * 23 + (isInter ? 0 : 40)) % 31) - 15) + extra);
            cand_bf->pred->v_buffer[r * cand_bf->pred->v_stride + c] =
                (uint8_t)(128 + (((r * 11 + c * 3 + leaf * 29 + (isInter ? 0 : 40)) % 27) - 13) + extra);
        }
}
static EbErrorType fl_pred_intra(uint8_t hbd_md, ModeDecisionContext* ctx, PictureControlSet* pcs,
                                 ModeDecisionCandidateBuffer* cand_bf) {
    (void)hbd_md; (void)pcs;
    fl_fill_pred_planes(ctx, cand_bf, 0, 0);
    return EB_ErrorNone;
}
static EbErrorType fl_pred_inter(uint8_t hbd_md, ModeDecisionContext* ctx, PictureControlSet* pcs,
                                 ModeDecisionCandidateBuffer* cand_bf) {
    (void)hbd_md; (void)pcs;
    fl_fill_pred_planes(ctx, cand_bf, 1, 0);
    return EB_ErrorNone;
}
EbPredictionFunc product_prediction_fun_table[2] = {fl_pred_intra, fl_pred_inter};

static void svt_aom_estimate_transform(PictureControlSet* pcs, ModeDecisionContext* ctx, int16_t* residual_buffer,
                                       uint32_t residual_stride, int32_t* coeff_buffer, uint32_t coeff_stride,
                                       TxSize transform_size, uint64_t* three_quad_energy, uint32_t bit_depth,
                                       TxType transform_type, PlaneType component_type, TxCoeffShape trans_coeff_shape) {
    (void)pcs; (void)ctx; (void)coeff_stride; (void)bit_depth; (void)transform_type; (void)component_type;
    (void)trans_coeff_shape;
    const int w = tx_size_wide[transform_size];
    const int h = tx_size_high[transform_size];
    int r, c;
    for (r = 0; r < h; ++r)
        for (c = 0; c < w; ++c) coeff_buffer[r * w + c] = (int32_t)residual_buffer[r * residual_stride + c] * 8;
    *three_quad_energy = 0;
}

static uint8_t svt_aom_quantize_inv_quantize(PictureControlSet* pcs, ModeDecisionContext* ctx, int32_t* coeff,
                                             int32_t* quant_coeff, int32_t* recon_coeff, uint32_t qindex,
                                             int32_t segmentation_qp_offset, TxSize txsize, uint16_t* eob,
                                             uint32_t component_type, uint32_t bit_depth, TxType tx_type,
                                             int16_t txb_skip_context, int16_t dc_sign_context,
                                             PredictionMode pred_mode, uint32_t lambda, bool is_encode_pass) {
    (void)pcs; (void)ctx; (void)qindex; (void)segmentation_qp_offset; (void)component_type; (void)bit_depth;
    (void)txb_skip_context; (void)dc_sign_context; (void)pred_mode; (void)lambda; (void)is_encode_pass;
    const int w = tx_size_wide[txsize];
    const int h = tx_size_high[txsize];
    const int n = w * h;
    const int16_t* scan = get_scan_order(txsize, tx_type)->scan;
    int i;
    uint16_t e = 0;
    for (i = 0; i < n; ++i) {
        const int q = (i == 0) ? 93 : 112;
        const int32_t qc = coeff[i] / q;
        quant_coeff[i] = qc;
        recon_coeff[i] = qc * q;
    }
    for (i = 0; i < n; ++i) {
        if (quant_coeff[scan[i]] != 0) e = (uint16_t)(i + 1);
    }
    *eob = e;
    return 0;
}

static void svt_aom_inv_transform_recon_wrapper(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                                uint8_t* pred_buffer, uint32_t pred_offset, uint32_t pred_stride,
                                                uint8_t* rec_buffer, uint32_t rec_offset, uint32_t rec_stride,
                                                int32_t* rec_coeff_buffer, uint32_t coeff_offset, bool hbd,
                                                TxSize txsize, TxType transform_type, PlaneType component_type,
                                                uint32_t eob) {
    (void)pcs; (void)ctx; (void)hbd; (void)transform_type; (void)component_type; (void)eob;
    const int w = tx_size_wide[txsize];
    const int h = tx_size_high[txsize];
    int r, c;
    for (r = 0; r < h; ++r)
        for (c = 0; c < w; ++c) {
            const int32_t d = rec_coeff_buffer[coeff_offset + r * w + c] / 8;
            const int v = (int)pred_buffer[pred_offset + r * pred_stride + c] + d;
            rec_buffer[rec_offset + r * rec_stride + c] = (uint8_t)CLIP3(0, 255, v);
        }
}

#include "svt_p3rd_gen.c"

// P3-7: the reference default transform-size / transform-partition CDF
// tables, mechanically extracted verbatim from cabac_context_model.c
// (:587-592, :666-671) by tools/extract_tx_cdfs.ps1 - no hand-transcribed
// values. The replay test hashes the l7 InterFc tables and the bridge-derived
// fac bits and compares against the rows emitted by emit_tx_cdf below.
#include "tx_cdfs_ref.inc"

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

// P3-8: the deterministic CFL / intra-uv rate fixture (intra_uv_mode,
// cfl_alpha, angle_delta, palette_uv_mode fac bits). Filled into g_me for the
// cfl_uvrate rows and into g_flMe for the cfl_cost / cfl_pick rows.
static void fill_cfl_rate_families(MdRateEstimationContext* me) {
    int im, uv, js, pl, k, d, a, y, u;
    for (im = 0; im < INTRA_MODES; ++im)
        for (uv = 0; uv < UV_INTRA_MODES; ++uv) {
            me->intra_uv_mode_fac_bits[0][im][uv] = 1000 + im * 17 + uv * 5;
            me->intra_uv_mode_fac_bits[1][im][uv] = 1000 + 113 + im * 17 + uv * 5;
        }
    for (js = 0; js < CFL_JOINT_SIGNS; ++js)
        for (pl = 0; pl < CFL_PRED_PLANES; ++pl)
            for (k = 0; k < CFL_ALPHABET_SIZE; ++k)
                me->cfl_alpha_fac_bits[js][pl][k] = 500 + js * 31 + pl * 23 + k * 7;
    for (d = 0; d < DIRECTIONAL_MODES; ++d)
        for (a = 0; a < 2 * MAX_ANGLE_DELTA + 1; ++a)
            me->angle_delta_fac_bits[d][a] = 300 + d * 11 + a * 13;
    for (y = 0; y < PALETTE_UV_MODE_CONTEXTS; ++y)
        for (u = 0; u < 2; ++u) me->palette_uv_mode_fac_bits[y][u] = 700 + y * 29 + u * 17;
}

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
    // P3-9a: the four neighbour-derived partition rate families
    // svt_aom_partition_rate_cost reads at picture boundaries.
    for (ctx = 0; ctx < PARTITION_CONTEXTS; ++ctx)
        for (p = 0; p < 2; ++p) {
            g_me.partition_vert_alike_fac_bits[ctx][p] = 300 + ctx * 29 + p * 11;
            g_me.partition_horz_alike_fac_bits[ctx][p] = 400 + ctx * 37 + p * 13;
            g_me.partition_vert_alike_128x128_fac_bits[ctx][p] = 500 + ctx * 41 + p * 17;
            g_me.partition_horz_alike_128x128_fac_bits[ctx][p] = 600 + ctx * 43 + p * 19;
        }
    for (cat = 0; cat < 4; ++cat)
        for (c = 0; c < 3; ++c)
            for (d = 0; d <= MAX_TX_DEPTH; ++d)
                g_me.tx_size_fac_bits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
    for (ctx = 0; ctx < 21; ++ctx) {
        g_me.txfm_partition_fac_bits[ctx][0] = 400 + ctx * 11;
        g_me.txfm_partition_fac_bits[ctx][1] = 450 + ctx * 13;
    }
    fill_cfl_rate_families(&g_me);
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
        // Reference xd->n8_w/n8_h are MI units: mi_size_wide/high[bsize] =
        // bwidth/bheight >> 2 (adaptive_mv_pred.c:1061-1062,
        // entropy_coding.c:4704-4705). P3-1 used >> 3 (half); fixed forward at
        // the P3-10 re-baseline of the tx_size_bits rows.
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 2);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 2);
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
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 2);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 2);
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
        g_xd.n8_w = (uint8_t)(g_geom.bwidth >> 2);
        g_xd.n8_h = (uint8_t)(g_geom.bheight >> 2);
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

// ---------------------------------------------------------------------------
// P3-2b: the coefficient-cost chain rows (rd_cost.c:84-474, :1206-1328).
// ---------------------------------------------------------------------------
#define TXB_COEFF_BYTES ((MAX_TX_SQUARE + 4) * 4)
#define TXB_SENTINEL 0x5A5A5A5AA5A5A5A5ULL
static uint8_t g_txbCoeffY[TXB_COEFF_BYTES];
static uint8_t g_txbCoeffU[TXB_COEFF_BYTES];
static uint8_t g_txbCoeffV[TXB_COEFF_BYTES];
static EbPictureBufferDesc g_txbCoeffBuf;
static MdRateEstimationContext g_txbMe;
static FRAME_CONTEXT g_txbFc;
static ModeDecisionContext g_txbCtx;
static ModeDecisionCandidate g_txbCand;
static ModeDecisionCandidateBuffer g_txbBf;
static PictureParentControlSet g_txbPpcs;
static PictureControlSet g_txbPcs;

static const int kTxbTxTypes[16] = {
    DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, FLIPADST_DCT, DCT_FLIPADST,
    FLIPADST_FLIPADST, ADST_FLIPADST, FLIPADST_ADST, IDTX, V_DCT, H_DCT,
    V_ADST, H_ADST, V_FLIPADST, H_FLIPADST,
};

static uint32_t txb_lcg(uint32_t* s) {
    *s = *s * 1664525u + 1013904223u;
    return *s;
}

static int txb_num_coeffs(int txSize) {
    return get_txb_wide((TxSize)txSize) * get_txb_high((TxSize)txSize);
}

// Default rate tables: qindex-bucketed token CDFs (svt_av1_default_coef_probs)
// + the default ext-tx CDFs, fed through the reference coefficient rate
// estimator and svt_aom_get_syntax_rate_from_cdf exactly as
// svt_aom_estimate_syntax_rate fills the tx-type tables.
static void init_default_rate_tables(MdRateEstimationContext* me, FRAME_CONTEXT* fc, int qindex) {
    int i, j, s;
    memset(me, 0, sizeof(*me));
    memset(fc, 0, sizeof(*fc));
    svt_av1_default_coef_probs(fc, qindex);
    memcpy(fc->inter_ext_tx_cdf, default_inter_ext_tx_cdf, sizeof(default_inter_ext_tx_cdf));
    memcpy(fc->intra_ext_tx_cdf, default_intra_ext_tx_cdf, sizeof(default_intra_ext_tx_cdf));
    svt_aom_estimate_coefficients_rate(me, fc);
    for (i = TX_4X4; i < EXT_TX_SIZES; ++i) {
        for (s = 1; s < EXT_TX_SETS_INTER; ++s) {
            if (use_inter_ext_tx_for_txsize[s][i]) {
                svt_aom_get_syntax_rate_from_cdf(me->inter_tx_type_fac_bits[s][i], fc->inter_ext_tx_cdf[s][i],
                                                 av1_ext_tx_inv[av1_ext_tx_set_idx_to_type[1][s]]);
            }
        }
        for (s = 1; s < EXT_TX_SETS_INTRA; ++s) {
            if (use_intra_ext_tx_for_txsize[s][i]) {
                for (j = 0; j < INTRA_MODES; ++j) {
                    svt_aom_get_syntax_rate_from_cdf(me->intra_tx_type_fac_bits[s][i][j],
                                                     fc->intra_ext_tx_cdf[s][i][j],
                                                     av1_ext_tx_inv[av1_ext_tx_set_idx_to_type[0][s]]);
                }
            }
        }
    }
}

// LCG coefficient-buffer fixture (formula in the header comment).
static void fill_txb_coeff(uint8_t* buf, int origin, int txSize, int txType, int eob, uint32_t seed) {
    const int n = txb_num_coeffs(txSize);
    int32_t* c = (int32_t*)(buf + origin * (int)sizeof(int32_t));
    uint32_t s = seed;
    int i;
    for (i = 0; i < n; ++i) {
        uint32_t r = txb_lcg(&s);
        int32_t mag = (int32_t)((r >> 2) % 24u);
        if ((r & 3u) == 0u) mag = 0;
        c[i] = ((r >> 8) & 1u) ? -mag : mag;
    }
    if (eob > 0) {
        const int16_t* scan = get_scan_order((TxSize)txSize, (TxType)txType)->scan;
        const int pos = scan[eob - 1];
        if (c[pos] == 0) c[pos] = (eob & 1) ? 5 : -3;
    }
}

static void txb_prepare(int qindex, int txSize, int txType, int mode, int filterIntraMode, int reducedTxSet,
                        int subresStep, int fastCoeffEstLevel, int txbSkipY, int txbSkipCb, int txbSkipCr,
                        int dcSignY, int dcSignCb, int dcSignCr) {
    (void)txSize;
    (void)txType;
    init_default_rate_tables(&g_txbMe, &g_txbFc, qindex);
    memset(&g_txbCtx, 0, sizeof(g_txbCtx));
    memset(&g_txbCand, 0, sizeof(g_txbCand));
    memset(&g_txbBf, 0, sizeof(g_txbBf));
    memset(&g_txbPpcs, 0, sizeof(g_txbPpcs));
    memset(&g_txbPcs, 0, sizeof(g_txbPcs));
    g_txbCtx.md_rate_est_ctx = &g_txbMe;
    g_txbCtx.mds_subres_step = (uint8_t)subresStep;
    g_txbCtx.mds_fast_coeff_est_level = (uint8_t)fastCoeffEstLevel;
    g_txbCtx.luma_txb_skip_context = (int16_t)txbSkipY;
    g_txbCtx.luma_dc_sign_context = (int16_t)dcSignY;
    g_txbCtx.cb_txb_skip_context = (int16_t)txbSkipCb;
    g_txbCtx.cb_dc_sign_context = (int16_t)dcSignCb;
    g_txbCtx.cr_txb_skip_context = (int16_t)txbSkipCr;
    g_txbCtx.cr_dc_sign_context = (int16_t)dcSignCr;
    g_txbCand.block_mi.mode = (PredictionMode)mode;
    g_txbCand.block_mi.filter_intra_mode = (uint8_t)filterIntraMode;
    g_txbBf.cand = &g_txbCand;
    g_txbPpcs.frm_hdr.reduced_tx_set = (uint8_t)reducedTxSet;
    g_txbPcs.ppcs = &g_txbPpcs;
    g_txbCoeffBuf.y_buffer = g_txbCoeffY;
    g_txbCoeffBuf.u_buffer = g_txbCoeffU;
    g_txbCoeffBuf.v_buffer = g_txbCoeffV;
}

// The 5-point eob grid: index 0..4.
static void txb_eob_grid(int g, int n, int nuv, int* y, int* cb, int* cr) {
    switch (g) {
    case 0: *y = 1; *cb = 0; *cr = 0; break;
    case 1: *y = 2; *cb = 2; *cr = 0; break;
    case 2: *y = n / 4; *cb = nuv / 4; *cr = 1; break;
    case 3: *y = n / 2; *cb = 0; *cr = nuv; break;
    default: *y = n; *cb = nuv; *cr = nuv; break;
    }
}

static void emit_txb(void) {
    int s, g;
    for (s = 0; s < 19; ++s) {
        for (g = 0; g < 5; ++g) {
            const int ci = s * 5 + g;
            const int txSize = s;
            const int txType = kTxbTxTypes[(s + g * 3) % 16];
            const int uvShape = s % 4;
            const int txTypeUv = kTxbTxTypes[(s * 2 + g * 5 + 3) % 16];
            const int isInter = ((s + g) & 1) == 0;
            const int mode = isInter ? (13 + ((s + g) % 12)) : ((s * 3 + g) % 13);
            const int fim = isInter ? 5 : ((s + g) % 6);
            const int reduced = ((s + g) % 3 == 0) ? 1 : 0;
            const int subres = (s + g) % 2;
            const int fast = (s + 2 * g) % 4;
            const int skipY = (s * 3 + g * 7) % 13;
            const int skipCb = (s * 5 + g * 3 + 1) % 13;
            const int skipCr = (s * 7 + g + 4) % 13;
            const int dcY = (s + g) % 3;
            const int dcCb = (s + 2 * g + 1) % 3;
            const int dcCr = (s + 3 * g + 2) % 3;
            const int yOrigin = (s + g) % 4;
            const int cbOrigin = (s + 2 * g) % 4;
            const int n = txb_num_coeffs(txSize);
            const int nuv = txb_num_coeffs(uvShape);
            int eobY, eobCb, eobCr;
            uint32_t seed = 0x5EED0000u + (uint32_t)ci * 2654435761u;
            uint64_t yb = TXB_SENTINEL, cbb = TXB_SENTINEL, crb = TXB_SENTINEL;
            long long row[32];
            txb_eob_grid(g, n, nuv, &eobY, &eobCb, &eobCr);
            txb_prepare(100, txSize, txType, mode, fim, reduced, subres, fast, skipY, skipCb, skipCr, dcY, dcCb,
                        dcCr);
            fill_txb_coeff(g_txbCoeffY, yOrigin, txSize, txType, eobY, seed);
            fill_txb_coeff(g_txbCoeffU, cbOrigin, uvShape, txTypeUv, eobCb, seed ^ 0xA5A5A5A5u);
            fill_txb_coeff(g_txbCoeffV, cbOrigin, uvShape, txTypeUv, eobCr, seed ^ 0x5A5A5A5Au);
            svt_aom_txb_estimate_coeff_bits(
                &g_txbCtx, 0, NULL, &g_txbPcs, &g_txbBf, (uint32_t)yOrigin, (uint32_t)cbOrigin, &g_txbCoeffBuf,
                (uint32_t)eobY, (uint32_t)eobCb, (uint32_t)eobCr, &yb, &cbb, &crb, (TxSize)txSize, (TxSize)uvShape,
                (TxType)txType, (TxType)txTypeUv, COMPONENT_ALL);
            row[0] = ci;
            row[1] = 100;
            row[2] = txSize;
            row[3] = txType;
            row[4] = uvShape;
            row[5] = txTypeUv;
            row[6] = mode;
            row[7] = fim;
            row[8] = reduced;
            row[9] = subres;
            row[10] = fast;
            row[11] = skipY;
            row[12] = skipCb;
            row[13] = skipCr;
            row[14] = dcY;
            row[15] = dcCb;
            row[16] = dcCr;
            row[17] = yOrigin;
            row[18] = cbOrigin;
            row[19] = eobY;
            row[20] = eobCb;
            row[21] = eobCr;
            row[22] = (long long)yb;
            row[23] = (long long)cbb;
            row[24] = (long long)crb;
            print_row("txb", row, 25);
        }
    }
}

static void emit_txb_pd0(void) {
    int s, g;
    for (s = 0; s < 19; ++s) {
        for (g = 0; g < 4; ++g) {
            const int ci = s * 4 + g;
            const int txSize = s;
            const int isInter = ((s + g) & 1) == 0;
            const int mode = isInter ? (13 + ((s + g) % 12)) : ((s * 3 + g) % 13);
            const int fim = isInter ? 5 : ((s + g) % 6);
            const int reduced = ((s + g) % 3 == 0) ? 1 : 0;
            const int subres = (s + g) % 2;
            const int fast = (s + 2 * g) % 4;
            const int yOrigin = (s + g) % 4;
            const int n = txb_num_coeffs(txSize);
            const int eob = (g == 0) ? 0 : (g == 1) ? 1 : (g == 2) ? (n / 2) : n;
            uint32_t seed = 0x5EED1000u + (uint32_t)ci * 2654435761u;
            uint64_t yb = TXB_SENTINEL;
            long long row[12];
            txb_prepare(100, txSize, DCT_DCT, mode, fim, reduced, subres, fast, 0, 0, 0, 0, 0, 0);
            fill_txb_coeff(g_txbCoeffY, yOrigin, txSize, DCT_DCT, eob, seed);
            svt_aom_txb_estimate_coeff_bits_pd0(&g_txbCtx, &g_txbBf, (uint32_t)yOrigin, &g_txbCoeffBuf,
                                                (uint32_t)eob, &yb, (TxSize)txSize);
            row[0] = ci;
            row[1] = 100;
            row[2] = txSize;
            row[3] = mode;
            row[4] = fim;
            row[5] = reduced;
            row[6] = subres;
            row[7] = fast;
            row[8] = yOrigin;
            row[9] = eob;
            row[10] = (long long)yb;
            print_row("txb_pd0", row, 11);
        }
    }
}

struct TxbCompCase {
    int qindex, txSize, txType, uvShape, txTypeUv, mode, fim, reduced, subres, fast;
    int yEob, cbEob, crEob, component;
};
static const struct TxbCompCase kTxbComp[5] = {
    /* 0 */ {0, TX_16X16, ADST_ADST, TX_8X8, DCT_DCT, 16 /*NEWMV*/, 5, 0, 0, 0, 256, 64, 64, COMPONENT_LUMA},
    /* 1 */ {40, TX_32X32, IDTX, TX_16X16, ADST_DCT, 0 /*DC_PRED*/, 2, 0, 1, 1, 1024, 256, 256,
             COMPONENT_CHROMA},
    /* 2 */ {61, TX_8X16, V_DCT, TX_4X4, H_DCT, 14 /*NEARMV*/, 5, 0, 0, 2, 128, 16, 16, COMPONENT_CHROMA_CB},
    /* 3 */ {100, TX_16X32, H_ADST, TX_8X8, ADST_ADST, 3 /*D45_PRED*/, 1, 1, 1, 3, 512, 64, 64,
             COMPONENT_CHROMA_CR},
    /* 4 */ {130, TX_64X64, DCT_DCT, TX_4X4, DCT_DCT, 24 /*NEW_NEWMV*/, 5, 0, 0, 0, 1024, 16, 16, COMPONENT_ALL},
};

static void emit_txb_comp(void) {
    int c;
    for (c = 0; c < 5; ++c) {
        const struct TxbCompCase* k = &kTxbComp[c];
        uint32_t seed = 0x5EED2000u + (uint32_t)c * 2654435761u;
        uint64_t yb = TXB_SENTINEL, cbb = TXB_SENTINEL, crb = TXB_SENTINEL;
        long long row[32];
        const int yOrigin = c % 4;
        const int cbOrigin = (c + 1) % 4;
        txb_prepare(k->qindex, k->txSize, k->txType, k->mode, k->fim, k->reduced, k->subres, k->fast,
                    (c * 3 + 1) % 13, (c * 5 + 2) % 13, (c * 7 + 3) % 13, c % 3, (c + 1) % 3, (c + 2) % 3);
        fill_txb_coeff(g_txbCoeffY, yOrigin, k->txSize, k->txType, k->yEob, seed);
        fill_txb_coeff(g_txbCoeffU, cbOrigin, k->uvShape, k->txTypeUv, k->cbEob, seed ^ 0xA5A5A5A5u);
        fill_txb_coeff(g_txbCoeffV, cbOrigin, k->uvShape, k->txTypeUv, k->crEob, seed ^ 0x5A5A5A5Au);
        svt_aom_txb_estimate_coeff_bits(
            &g_txbCtx, 0, NULL, &g_txbPcs, &g_txbBf, (uint32_t)yOrigin, (uint32_t)cbOrigin, &g_txbCoeffBuf,
            (uint32_t)k->yEob, (uint32_t)k->cbEob, (uint32_t)k->crEob, &yb, &cbb, &crb, (TxSize)k->txSize,
            (TxSize)k->uvShape, (TxType)k->txType, (TxType)k->txTypeUv, (COMPONENT_TYPE)k->component);
        row[0] = c;
        row[1] = k->qindex;
        row[2] = k->txSize;
        row[3] = k->txType;
        row[4] = k->uvShape;
        row[5] = k->txTypeUv;
        row[6] = k->mode;
        row[7] = k->fim;
        row[8] = k->reduced;
        row[9] = k->subres;
        row[10] = k->fast;
        row[11] = (c * 3 + 1) % 13;
        row[12] = (c * 5 + 2) % 13;
        row[13] = (c * 7 + 3) % 13;
        row[14] = c % 3;
        row[15] = (c + 1) % 3;
        row[16] = (c + 2) % 3;
        row[17] = yOrigin;
        row[18] = cbOrigin;
        row[19] = k->yEob;
        row[20] = k->cbEob;
        row[21] = k->crEob;
        row[22] = k->component;
        row[23] = (long long)yb;
        row[24] = (long long)cbb;
        row[25] = (long long)crb;
        print_row("txb_comp", row, 26);
    }
}

// Canonical CDF-state hash for the allow_update_cdf = 1 rows (FNV-1a 64 over
// the token + ext-tx families in fixed order; identical walk in the replay
// test over FcTokenCdfs + FcSyntaxCdfs).
static void fnv16(uint64_t* h, const AomCdfProb* p, int n) {
    int i;
    for (i = 0; i < n; ++i) {
        *h ^= (uint64_t)p[i];
        *h *= 1099511628211ULL;
    }
}
static uint64_t hash_txb_cdfs(const FRAME_CONTEXT* fc) {
    uint64_t h = 14695981039346656037ULL;
    fnv16(&h, &fc->inter_ext_tx_cdf[0][0][0], EXT_TX_SETS_INTER * EXT_TX_SIZES * CDF_SIZE(TX_TYPES));
    fnv16(&h, &fc->intra_ext_tx_cdf[0][0][0][0], EXT_TX_SETS_INTRA * EXT_TX_SIZES * INTRA_MODES * CDF_SIZE(TX_TYPES));
    fnv16(&h, &fc->eob_flag_cdf16[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(5));
    fnv16(&h, &fc->eob_flag_cdf32[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(6));
    fnv16(&h, &fc->eob_flag_cdf64[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(7));
    fnv16(&h, &fc->eob_flag_cdf128[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(8));
    fnv16(&h, &fc->eob_flag_cdf256[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(9));
    fnv16(&h, &fc->eob_flag_cdf512[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(10));
    fnv16(&h, &fc->eob_flag_cdf1024[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(11));
    fnv16(&h, &fc->txb_skip_cdf[0][0][0], TX_SIZES * TXB_SKIP_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &fc->coeff_base_eob_cdf[0][0][0][0], TX_SIZES * PLANE_TYPES * SIG_COEF_CONTEXTS_EOB * CDF_SIZE(3));
    fnv16(&h, &fc->coeff_base_cdf[0][0][0][0], TX_SIZES * PLANE_TYPES * SIG_COEF_CONTEXTS * CDF_SIZE(4));
    fnv16(&h, &fc->eob_extra_cdf[0][0][0][0], TX_SIZES * PLANE_TYPES * EOB_COEF_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &fc->dc_sign_cdf[0][0][0], PLANE_TYPES * DC_SIGN_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &fc->coeff_br_cdf[0][0][0][0], (TX_32X32 + 1) * PLANE_TYPES * LEVEL_CONTEXTS * CDF_SIZE(BR_CDF_SIZE));
    return h;
}

struct TxbUpdCase {
    int qindex, txSize, txType, uvShape, txTypeUv, mode, fim, reduced, subres, fast;
    int yEob, cbEob, crEob;
};
static const struct TxbUpdCase kTxbUpd[8] = {
    /* 0 */ {100, TX_4X4, DCT_DCT, TX_4X4, DCT_DCT, 16, 5, 0, 0, 0, 1, 0, 0},
    /* 1 */ {100, TX_8X8, ADST_ADST, TX_8X8, ADST_ADST, 0, 5, 0, 1, 1, 16, 4, 1},
    /* 2 */ {100, TX_16X16, IDTX, TX_8X8, DCT_DCT, 14, 5, 1, 0, 2, 100, 16, 16},
    /* 3 */ {100, TX_32X32, V_DCT, TX_16X16, ADST_DCT, 3, 1, 0, 1, 3, 1, 1, 1},
    /* 4 */ {100, TX_4X8, H_DCT, TX_4X4, DCT_DCT, 18, 5, 0, 0, 0, 32, 0, 2},
    /* 5 */ {100, TX_8X16, FLIPADST_ADST, TX_8X8, IDTX, 5, 1, 0, 1, 1, 64, 0, 0},
    /* 6 */ {100, TX_64X64, DCT_DCT, TX_4X4, DCT_DCT, 24, 5, 0, 0, 0, 1024, 1, 0},
    /* 7 */ {100, TX_32X64, ADST_DCT, TX_8X8, V_DCT, 15, 5, 0, 0, 0, 0, 0, 0},
};

static void emit_txb_upd(void) {
    int c;
    for (c = 0; c < 8; ++c) {
        const struct TxbUpdCase* k = &kTxbUpd[c];
        uint32_t seed = 0x5EED3000u + (uint32_t)c * 2654435761u;
        uint64_t yb = TXB_SENTINEL, cbb = TXB_SENTINEL, crb = TXB_SENTINEL;
        long long row[32];
        const int yOrigin = c % 4;
        const int cbOrigin = (c + 2) % 4;
        uint64_t hash;
        txb_prepare(k->qindex, k->txSize, k->txType, k->mode, k->fim, k->reduced, k->subres, k->fast,
                    (c * 3 + 1) % 13, (c * 5 + 2) % 13, (c * 7 + 3) % 13, c % 3, (c + 2) % 3, (c + 1) % 3);
        fill_txb_coeff(g_txbCoeffY, yOrigin, k->txSize, k->txType, k->yEob, seed);
        fill_txb_coeff(g_txbCoeffU, cbOrigin, k->uvShape, k->txTypeUv, k->cbEob, seed ^ 0xA5A5A5A5u);
        fill_txb_coeff(g_txbCoeffV, cbOrigin, k->uvShape, k->txTypeUv, k->crEob, seed ^ 0x5A5A5A5Au);
        svt_aom_txb_estimate_coeff_bits(
            &g_txbCtx, 1, &g_txbFc, &g_txbPcs, &g_txbBf, (uint32_t)yOrigin, (uint32_t)cbOrigin, &g_txbCoeffBuf,
            (uint32_t)k->yEob, (uint32_t)k->cbEob, (uint32_t)k->crEob, &yb, &cbb, &crb, (TxSize)k->txSize,
            (TxSize)k->uvShape, (TxType)k->txType, (TxType)k->txTypeUv, COMPONENT_ALL);
        hash = hash_txb_cdfs(&g_txbFc);
        row[0] = c;
        row[1] = k->qindex;
        row[2] = k->txSize;
        row[3] = k->txType;
        row[4] = k->uvShape;
        row[5] = k->txTypeUv;
        row[6] = k->mode;
        row[7] = k->fim;
        row[8] = k->reduced;
        row[9] = k->subres;
        row[10] = k->fast;
        row[11] = (c * 3 + 1) % 13;
        row[12] = (c * 5 + 2) % 13;
        row[13] = (c * 7 + 3) % 13;
        row[14] = c % 3;
        row[15] = (c + 2) % 3;
        row[16] = (c + 1) % 3;
        row[17] = yOrigin;
        row[18] = cbOrigin;
        row[19] = k->yEob;
        row[20] = k->cbEob;
        row[21] = k->crEob;
        row[22] = COMPONENT_ALL;
        row[23] = (long long)yb;
        row[24] = (long long)cbb;
        row[25] = (long long)crb;
        row[26] = (long long)hash;
        print_row("txb_upd", row, 27);
    }
}

// ---------------------------------------------------------------------------
// P3-3: coding-loop context generation (rd_cost.c:1475-1494 +
// product_coding_loop.c:958-964).
// ---------------------------------------------------------------------------
static MbModeInfo g_cgAbove, g_cgLeft, g_cgCur;
static MbModeInfo* g_cgMi[9];
static MacroBlockD g_cgXd;
static BlkStruct g_cgBlk;
static ModeDecisionContext g_cgCtx;
static PictureParentControlSet g_cgPpcs;
static PictureControlSet g_cgPcs;
static const PredictionMode kCgIntraModes[13] = {
    DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED,
    D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED,
};
static const struct {
    int sliceType, shut, intrabc, approx, update;
} kCgCases[6] = {
    /* 0 keyframe full */ {I_SLICE, 0, 0, 0, 1},
    /* 1 keyframe approx>=2 */ {I_SLICE, 0, 0, 2, 0},
    /* 2 keyframe intrabc */ {I_SLICE, 0, 1, 1, 1},
    /* 3 inter full */ {B_SLICE, 0, 0, 0, 1},
    /* 4 inter shut */ {B_SLICE, 1, 0, 0, 1},
    /* 5 inter approx>=2 */ {B_SLICE, 0, 0, 2, 0},
};
static const int kCgRefs[8] = {LAST_FRAME, LAST2_FRAME, LAST3_FRAME, GOLDEN_FRAME,
                               BWDREF_FRAME, ALTREF2_FRAME, ALTREF_FRAME, LAST_FRAME};

static void cg_fill_block(MbModeInfo* mi, int mode, int ref0, int ref1, int skip, int skipMode, int intrabc) {
    memset(mi, 0, sizeof(*mi));
    mi->block_mi.mode = (PredictionMode)mode;
    mi->block_mi.ref_frame[0] = (MvReferenceFrame)ref0;
    mi->block_mi.ref_frame[1] = (MvReferenceFrame)ref1;
    mi->block_mi.skip = (uint8_t)(skip & 1);
    mi->block_mi.skip_mode = (uint8_t)(skipMode & 1);
    mi->block_mi.use_intrabc = (uint8_t)(intrabc & 1);
}

static void emit_ctxgen(void) {
    int ci, i;
    for (ci = 0; ci < 24; ++ci) {
        const int c = ci / 4;
        const int a = ci % 4;
        const int up = (a & 1) != 0;
        const int left = (a & 2) != 0;
        const int slice = kCgCases[c].sliceType;
        const int shut = kCgCases[c].shut;
        const int intrabc = kCgCases[c].intrabc;
        const int approx = kCgCases[c].approx;
        const int update = kCgCases[c].update;
        int am, ar0, ar1, askip, asm_, aibc;
        int lm, lr0, lr1, lskip, lsm, libc;
        long long row[48];
        const int aboveSkip = (ci + 1) % 2;
        const int leftSkip = (ci / 2) % 2;
        const int aboveSkipMode = (ci + 2) % 2;
        const int leftSkipMode = (ci / 3) % 2;
        if (slice == I_SLICE) {
            am = (int)kCgIntraModes[(ci * 3 + 1) % 13];
            lm = (int)kCgIntraModes[(ci * 5 + 2) % 13];
            ar0 = INTRA_FRAME;
            lr0 = INTRA_FRAME;
            ar1 = NONE_FRAME;
            lr1 = NONE_FRAME;
            aibc = (intrabc && ((ci + 1) % 3 == 1)) ? 1 : 0;
            libc = (intrabc && ((ci + 2) % 3 == 1)) ? 1 : 0;
        } else {
            // Inter/intra type is deliberately independent of availability so
            // the collect path counts inter (single and compound) neighbours.
            const int aboveInter = (((ci / 2) & 1) == 0);
            const int leftInter = (((ci / 4) & 1) == 0);
            if (aboveInter) {
                am = 13 + ((ci * 3 + 1) % 12);
                ar0 = kCgRefs[ci % 8];
                ar1 = (ci % 3 == 2) ? ((ar0 == LAST_FRAME) ? BWDREF_FRAME : LAST_FRAME) : NONE_FRAME;
            } else {
                am = (int)kCgIntraModes[(ci * 3 + 1) % 13];
                ar0 = INTRA_FRAME;
                ar1 = NONE_FRAME;
            }
            if (leftInter) {
                lm = 13 + ((ci * 5 + 2) % 12);
                lr0 = kCgRefs[(ci + 3) % 8];
                lr1 = (ci % 3 == 0) ? ((lr0 == LAST_FRAME) ? ALTREF_FRAME : LAST_FRAME) : NONE_FRAME;
            } else {
                lm = (int)kCgIntraModes[(ci * 5 + 2) % 13];
                lr0 = INTRA_FRAME;
                lr1 = NONE_FRAME;
            }
            aibc = 0;
            libc = 0;
        }
        askip = aboveSkip;
        lskip = leftSkip;
        asm_ = aboveSkipMode;
        lsm = leftSkipMode;

        memset(&g_cgXd, 0, sizeof(g_cgXd));
        memset(&g_cgBlk, 0, sizeof(g_cgBlk));
        memset(&g_cgCtx, 0, sizeof(g_cgCtx));
        memset(&g_cgPpcs, 0, sizeof(g_cgPpcs));
        memset(&g_cgPcs, 0, sizeof(g_cgPcs));
        cg_fill_block(&g_cgAbove, am, ar0, ar1, askip, asm_, aibc);
        cg_fill_block(&g_cgLeft, lm, lr0, lr1, lskip, lsm, libc);
        cg_fill_block(&g_cgCur, 0 /*DC_PRED*/, INTRA_FRAME, NONE_FRAME, 0, 0, 0);
        for (i = 0; i < 9; ++i) g_cgMi[i] = &g_cgCur;
        g_cgMi[1] = &g_cgAbove;  // xd.mi[-3]
        g_cgMi[3] = &g_cgLeft;   // xd.mi[-1]
        g_cgMi[4] = &g_cgCur;    // xd.mi[0]
        g_cgXd.mi = &g_cgMi[4];
        g_cgXd.mi_stride = 3;
        g_cgXd.above_mbmi = &g_cgAbove;
        g_cgXd.left_mbmi = &g_cgLeft;
        g_cgXd.up_available = (int8_t)(up ? 1 : 0);
        g_cgXd.left_available = (int8_t)(left ? 1 : 0);
        for (i = 0; i < 8; ++i) g_cgXd.neighbors_ref_counts[i] = (uint8_t)(0x50 + i);

        g_cgCtx.blk_ptr = &g_cgBlk;
        g_cgBlk.av1xd = &g_cgXd;
        g_cgCtx.shut_fast_rate = (uint8_t)shut;
        g_cgCtx.approx_inter_rate = (uint8_t)approx;
        g_cgCtx.rate_est_ctrls.update_skip_coeff_ctx = update != 0;
        g_cgCtx.tx_depth = 2;
        g_cgBlk.block_mi.tx_depth = 2;
        g_cgCtx.intra_luma_top_ctx = 0x51;
        g_cgCtx.intra_luma_left_ctx = 0x52;
        g_cgCtx.is_inter_ctx = 0x53;
        g_cgCtx.skip_mode_ctx = 0x54;
        g_cgCtx.skip_coeff_ctx = 0x55;
        g_cgPcs.ppcs = &g_cgPpcs;
        g_cgPcs.slice_type = slice;
        g_cgPpcs.frm_hdr.allow_intrabc = (uint8_t)intrabc;

        product_coding_loop_init_fast_loop(&g_cgPcs, &g_cgCtx);

        row[0] = ci;
        row[1] = slice;
        row[2] = shut;
        row[3] = intrabc;
        row[4] = approx;
        row[5] = update;
        row[6] = up ? 1 : 0;
        row[7] = left ? 1 : 0;
        row[8] = am;
        row[9] = ar0;
        row[10] = ar1;
        row[11] = askip;
        row[12] = asm_;
        row[13] = aibc;
        row[14] = lm;
        row[15] = lr0;
        row[16] = lr1;
        row[17] = lskip;
        row[18] = lsm;
        row[19] = libc;
        row[20] = 0;
        row[21] = INTRA_FRAME;
        row[22] = NONE_FRAME;
        row[23] = 0;
        row[24] = 0;
        row[25] = 0;
        row[26] = g_cgCtx.tx_depth;
        row[27] = g_cgBlk.block_mi.tx_depth;
        row[28] = g_cgCtx.intra_luma_top_ctx;
        row[29] = g_cgCtx.intra_luma_left_ctx;
        row[30] = g_cgCtx.is_inter_ctx;
        row[31] = g_cgCtx.skip_mode_ctx;
        row[32] = g_cgCtx.skip_coeff_ctx;
        for (i = 0; i < 8; ++i) row[33 + i] = g_cgXd.neighbors_ref_counts[i];
        print_row("ctxgen", row, 41);
    }
}

// ===========================================================================
// Section 11 (P3-4): full_loop_core single-DCT path rows.
//   fl_recon_luma <case> <bsize> <mode> <txDepth> <yMask> <digestY>
//   fl_recon      <case> <bsize> <mode> <txDepth> <yMask> <uMask> <vMask>
//                 <hasUv> <uvMode> <digestY> <digestU> <digestV>
//   fl_tx         <case> <bsize> <mode> <blkOrgX> <blkOrgY> <txSkip>
//                 <doSpatialSse> <yEob> <yCoeffBits> <ySsdRes> <ySsdPred>
//                 <txTypeY> <txTypeUv> <yHasCoeff> <digestReconY>
//   fl_loop       <case> <leaf> <mode> <isInter> <mdsDoChroma> <doSpatialSse>
//                 <skipCtx> <blkSkipDecision> <skipModeAllowed> <zeroResidual>
//                 <yEob> <uEob> <vEob> <fullCost> <totalRate> <fullDist>
//                 <skipModeOut> <blockHasCoeff> <yHasCoeff> <uHasCoeff> <vHasCoeff>
//                 <cntNzCoeff> <txDepthOut> <txTypeY> <txTypeUv> <quantDcY0>
//                 <quantDcU0> <quantDcV0> <digestReconY> <digestReconU>
//                 <digestReconV>
// The digests are FNV-1a 64 (offset 14695981039346656037, prime
// 1099511628211) over the block region rows, width bytes per row at the
// buffer stride. Candidate buffers are initialised to 0x5A before each row so
// untouched bytes are pinned.
// ===========================================================================
#define FL_SENTINEL 0x5A
static uint8_t flSrcY[64 * 64], flSrcU[32 * 32], flSrcV[32 * 32];
static uint8_t flPredYB[64 * 64], flPredUB[32 * 32], flPredVB[32 * 32];
static uint8_t flResYB[64 * 64 * 2], flResUB[32 * 32 * 2], flResVB[32 * 32 * 2];
static uint8_t flReconYB[64 * 64], flReconUB[32 * 32], flReconVB[32 * 32];
static uint8_t flQuantYB[64 * 64 * 4], flQuantUB[32 * 32 * 4], flQuantVB[32 * 32 * 4];
static uint8_t flRecCoeffYB[64 * 64 * 4], flRecCoeffUB[32 * 32 * 4], flRecCoeffVB[32 * 32 * 4];
static uint8_t flTxCoeffYB[64 * 64 * 4], flTxCoeffUB[32 * 32 * 4], flTxCoeffVB[32 * 32 * 4];
static uint8_t flCflTemp[64 * 64];
static uint8_t flScratchU[32 * 32], flScratchV[32 * 32];
static int16_t flCflQ3[CFL_BUF_SQUARE];
static EbPictureBufferDesc flScratch;
static FRAME_CONTEXT g_flFc;
static MdRateEstimationContext g_flMe;

typedef struct FlFixture {
    PictureParentControlSet ppcs;
    PictureControlSet pcs;
    SequenceControlSet scs;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    ModeDecisionCandidate cand;
    ModeDecisionCandidateBuffer bf;
    EbPictureBufferDesc src, pred, residual, recon, quant, rec_coeff, tx_coeffs;
    uint64_t full_cost, full_cost_ssim;
    int y_stride, uv_stride;
} FlFixture;
static FlFixture fl;

static uint64_t fnv_bytes(uint64_t h, const uint8_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}
static uint64_t fl_digest_plane(const uint8_t* buf, int w, int h, int stride) {
    uint64_t hsh = 14695981039346656037ULL;
    int r;
    for (r = 0; r < h; ++r) hsh = fnv_bytes(hsh, buf + r * stride, w);
    return hsh;
}

static void fl_setup(int bsize, int blk_org_x, int blk_org_y, int mode) {
    memset(&fl, 0, sizeof(fl));
    fl.y_stride = (bsize == BLOCK_64X64) ? 64 : 32;
    fl.uv_stride = fl.y_stride >> 1;
    memset(flSrcY, 0, sizeof(flSrcY));
    memset(flSrcU, 0, sizeof(flSrcU));
    memset(flSrcV, 0, sizeof(flSrcV));
    memset(flPredYB, FL_SENTINEL, sizeof(flPredYB));
    memset(flPredUB, FL_SENTINEL, sizeof(flPredUB));
    memset(flPredVB, FL_SENTINEL, sizeof(flPredVB));
    memset(flResYB, FL_SENTINEL, sizeof(flResYB));
    memset(flResUB, FL_SENTINEL, sizeof(flResUB));
    memset(flResVB, FL_SENTINEL, sizeof(flResVB));
    memset(flReconYB, FL_SENTINEL, sizeof(flReconYB));
    memset(flReconUB, FL_SENTINEL, sizeof(flReconUB));
    memset(flReconVB, FL_SENTINEL, sizeof(flReconVB));
    memset(flQuantYB, FL_SENTINEL, sizeof(flQuantYB));
    memset(flQuantUB, FL_SENTINEL, sizeof(flQuantUB));
    memset(flQuantVB, FL_SENTINEL, sizeof(flQuantVB));
    memset(flRecCoeffYB, FL_SENTINEL, sizeof(flRecCoeffYB));
    memset(flRecCoeffUB, FL_SENTINEL, sizeof(flRecCoeffUB));
    memset(flRecCoeffVB, FL_SENTINEL, sizeof(flRecCoeffVB));
    memset(flTxCoeffYB, FL_SENTINEL, sizeof(flTxCoeffYB));
    memset(flTxCoeffUB, FL_SENTINEL, sizeof(flTxCoeffUB));
    memset(flTxCoeffVB, FL_SENTINEL, sizeof(flTxCoeffVB));
    memset(flCflTemp, FL_SENTINEL, sizeof(flCflTemp));

    fl.src.y_buffer = flSrcY; fl.src.u_buffer = flSrcU; fl.src.v_buffer = flSrcV;
    fl.src.y_stride = 64; fl.src.u_stride = 32; fl.src.v_stride = 32;
    fl.pred.y_buffer = flPredYB; fl.pred.u_buffer = flPredUB; fl.pred.v_buffer = flPredVB;
    fl.pred.y_stride = fl.y_stride; fl.pred.u_stride = fl.uv_stride; fl.pred.v_stride = fl.uv_stride;
    fl.residual.y_buffer = flResYB; fl.residual.u_buffer = flResUB; fl.residual.v_buffer = flResVB;
    fl.residual.y_stride = fl.y_stride; fl.residual.u_stride = fl.uv_stride; fl.residual.v_stride = fl.uv_stride;
    fl.recon.y_buffer = flReconYB; fl.recon.u_buffer = flReconUB; fl.recon.v_buffer = flReconVB;
    fl.recon.y_stride = fl.y_stride; fl.recon.u_stride = fl.uv_stride; fl.recon.v_stride = fl.uv_stride;
    fl.quant.y_buffer = flQuantYB; fl.quant.u_buffer = flQuantUB; fl.quant.v_buffer = flQuantVB;
    fl.quant.y_stride = fl.y_stride; fl.quant.u_stride = fl.uv_stride; fl.quant.v_stride = fl.uv_stride;
    fl.rec_coeff.y_buffer = flRecCoeffYB; fl.rec_coeff.u_buffer = flRecCoeffUB; fl.rec_coeff.v_buffer = flRecCoeffVB;
    fl.rec_coeff.y_stride = fl.y_stride; fl.rec_coeff.u_stride = fl.uv_stride; fl.rec_coeff.v_stride = fl.uv_stride;
    fl.tx_coeffs.y_buffer = flTxCoeffYB; fl.tx_coeffs.u_buffer = flTxCoeffUB; fl.tx_coeffs.v_buffer = flTxCoeffVB;
    fl.tx_coeffs.y_stride = fl.y_stride; fl.tx_coeffs.u_stride = fl.uv_stride; fl.tx_coeffs.v_stride = fl.uv_stride;

    fl.ppcs.aligned_width = 64;
    fl.ppcs.aligned_height = 64;
    fl.ppcs.enhanced_pic = &fl.src;
    fl.pcs.ppcs = &fl.ppcs;
    fl.pcs.scs = &fl.scs;
    fl.pcs.slice_type = 0;
    fl.pcs.temporal_layer_index = 0;
    fl.scs.static_config.ac_bias = 0.0;

    fl.geom.bsize = (BlockSize)bsize;
    fl.geom.sq_size = (uint8_t)fl.y_stride;
    fl.geom.bwidth = (uint8_t)fl.y_stride;
    fl.geom.bheight = (uint8_t)fl.y_stride;
    fl.geom.bwidth_uv = (uint8_t)fl.uv_stride;
    fl.geom.bheight_uv = (uint8_t)fl.uv_stride;
    fl.geom.bsize_uv = (bsize == BLOCK_64X64) ? BLOCK_32X32 : BLOCK_16X16;
    fl.blk.qindex = 100;
    fl.blk.segment_id = 0;
    fl.ctx.blk_ptr = &fl.blk;
    fl.ctx.blk_geom = &fl.geom;
    fl.ctx.blk_org_x = (uint16_t)blk_org_x;
    fl.ctx.blk_org_y = (uint16_t)blk_org_y;
    fl.ctx.sb_origin_x = 0;
    fl.ctx.sb_origin_y = 0;
    fl.ctx.md_rate_est_ctx = &g_flMe;
    fl.ctx.full_lambda_md[EB_8_BIT_MD] = 33847;
    fl.ctx.full_lambda_md[EB_10_BIT_MD] = 33847;
    fl.ctx.qp_index = 100;
    fl.ctx.has_uv = 1;
    fl.ctx.uv_ctrls.uv_mode = 0;
    fl.ctx.mds_subres_step = 0;
    fl.ctx.mds_fast_coeff_est_level = 1;
    fl.ctx.is_subres_safe = 0;
    fl.ctx.bypass_encdec = 0;
    fl.ctx.fixed_partition = 0;
    fl.ctx.pd_pass = 1;
    fl.ctx.perform_mds1 = 1;
    fl.ctx.tune_ssim_level = 0;
    fl.ctx.use_tx_shortcuts_mds3 = 0;
    fl.ctx.pf_ctrls.pf_shape = DEFAULT_SHAPE;
    fl.ctx.txs_ctrls.enabled = 0;
    fl.ctx.rate_est_ctrls.update_skip_ctx_dc_sign_ctx = false;
    fl.ctx.rate_est_ctrls.coeff_rate_est_lvl = 1;
    fl.ctx.tx_shortcut_ctrls.bypass_tx_th = 0;
    fl.ctx.tx_shortcut_ctrls.apply_pf_on_coeffs = 0;
    fl.ctx.tx_shortcut_ctrls.chroma_detector_level = 0;
    fl.ctx.cfl_ctrls.enabled = false;
    fl.ctx.cfl_ctrls.cplx_th = 0;
    fl.ctx.md_stage = MD_STAGE_3;
    fl.ctx.three_quad_energy = 0;
    fl.ctx.hbd_md = 0;
    fl.ctx.cfl_temp_luma_recon = flCflTemp;
    fl.ctx.cfl_temp_luma_recon16bit = NULL;
    fl.ctx.pred_buf_q3 = flCflQ3;
    flScratch.u_buffer = flScratchU;
    flScratch.v_buffer = flScratchV;
    flScratch.y_buffer = flScratchU;
    flScratch.u_stride = 32;
    flScratch.v_stride = 32;
    flScratch.y_stride = 32;
    fl.ctx.scratch_prediction_ptr = &flScratch;
    fl.ctx.tx_coeffs = &fl.tx_coeffs;

    fl.cand.block_mi.mode = (PredictionMode)mode;
    fl.cand.block_mi.use_intrabc = 0;
    fl.cand.block_mi.tx_depth = 0;
    fl.cand.transform_type_uv = DCT_DCT;
    fl.cand.block_mi.skip_mode = 0;
    fl.cand.skip_mode_allowed = 0;
    fl.bf.cand = &fl.cand;
    fl.bf.pred = &fl.pred;
    fl.bf.residual = &fl.residual;
    fl.bf.recon = &fl.recon;
    fl.bf.quant = &fl.quant;
    fl.bf.rec_coeff = &fl.rec_coeff;
    fl.bf.full_cost = &fl.full_cost;
    fl.bf.full_cost_ssim = &fl.full_cost_ssim;
    fl.bf.valid_luma_pred = 0;
}

static void fl_fill_src_normal(void) {
    int r, c;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 64; ++c) flSrcY[r * 64 + c] = (uint8_t)(128 + (((r * 13 + c * 7 + 3) % 45) - 22));
    for (r = 0; r < 32; ++r)
        for (c = 0; c < 32; ++c) {
            flSrcU[r * 32 + c] = (uint8_t)(128 + (((r * 3 + c * 17 + 5) % 33) - 16));
            flSrcV[r * 32 + c] = (uint8_t)(128 + (((r * 19 + c * 5 + 7) % 35) - 17));
        }
}
// Zero-residual rows: build the block region of the source from the leaf's
// prediction pattern (pred-fill for the row's leaf/inter flag), so residual is
// exactly zero.
static void fl_fill_src_zero_residual(void) {
    const int bx = fl.ctx.blk_org_x, by = fl.ctx.blk_org_y;
    const int bw = fl.geom.bwidth, bh = fl.geom.bheight;
    const int buv = fl.geom.bwidth_uv, bhv = fl.geom.bheight_uv;
    int r, c;
    fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 0);
    for (r = 0; r < bh; ++r)
        for (c = 0; c < bw; ++c)
            flSrcY[(by + r) * 64 + (bx + c)] = flPredYB[r * fl.y_stride + c];
    for (r = 0; r < bhv; ++r)
        for (c = 0; c < buv; ++c) {
            flSrcU[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredUB[r * fl.uv_stride + c];
            flSrcV[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredVB[r * fl.uv_stride + c];
        }
}

// Fill one TU's recon-coefficient buffer with a deterministic pattern inside
// the eob scan prefix (zero beyond), at txb_1d_offset (int32 elements).
static void fl_fill_tu_coeffs(int32_t* rc, int txb_1d_offset, TxSize tx_size, int txb_itr, int case_id, int eob) {
    const int n = tx_size_wide[tx_size] * tx_size_high[tx_size];
    const int16_t* scan = get_scan_order(tx_size, DCT_DCT)->scan;
    int i;
    for (i = 0; i < n; ++i) rc[txb_1d_offset + i] = 0;
    for (i = 0; i < eob; ++i) rc[txb_1d_offset + scan[i]] = ((i * 37 + txb_itr * 11 + case_id * 13) % 101) - 50;
}

static void fl_fill_pred_recon(int case_id, int bw, int bh, int buv, int bhv) {
    int r, c;
    for (r = 0; r < bh; ++r)
        for (c = 0; c < bw; ++c)
            flPredYB[r * fl.y_stride + c] = (uint8_t)(128 + (((r * 7 + c * 11 + case_id * 3) % 41) - 20));
    for (r = 0; r < bhv; ++r)
        for (c = 0; c < buv; ++c) {
            flPredUB[r * fl.uv_stride + c] = (uint8_t)(128 + (((r * 5 + c * 13 + case_id * 3) % 31) - 15));
            flPredVB[r * fl.uv_stride + c] = (uint8_t)(128 + (((r * 11 + c * 3 + case_id * 3) % 27) - 13));
        }
}

static void emit_fl_recon_luma(void) {
    static const struct {
        int bsize, mode, txDepth;
        unsigned mask;
    } kCases[] = {
        {BLOCK_32X32, DC_PRED, 1, 0x0F},
        {BLOCK_32X32, DC_PRED, 1, 0x05},
        {BLOCK_64X64, NEARESTMV, 2, 0xA5A5},
        {BLOCK_64X64, DC_PRED, 2, 0xA5A5},
        {BLOCK_64X64, NEARESTMV, 0, 0x01},
    };
    int ci;
    long long row[8];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        const int bsize = kCases[ci].bsize;
        const int bw = (bsize == BLOCK_64X64) ? 64 : 32;
        const int depth = kCases[ci].txDepth;
        const int is_inter = is_inter_mode((PredictionMode)kCases[ci].mode) ? 1 : 0;
        const int tu_count = tx_blocks_per_depth[bsize][depth];
        const TxSize tx_size = tx_depth_to_tx_size[depth][bsize];
        const int tw = tx_size_wide[tx_size], th = tx_size_high[tx_size];
        const int n_tu = tw * th;
        int32_t* rc = (int32_t*)flRecCoeffYB;
        int i;
        fl_setup(bsize, 0, 0, kCases[ci].mode);
        fl.cand.block_mi.tx_depth = (uint8_t)depth;
        fl.bf.y_has_coeff = (uint16_t)(kCases[ci].mask & 0xFFFF);
        fl_fill_pred_recon(ci, bw, bw, 0, 0);
        for (i = 0; i < tu_count; ++i) {
            const int txb_1d_offset = i * n_tu;
            if ((kCases[ci].mask >> i) & 1u) {
                const int eob = 1 + ((i * 5 + ci * 3) % n_tu);
                fl.bf.eob.y[i] = (uint16_t)eob;
                fl_fill_tu_coeffs(rc, txb_1d_offset, tx_size, i, ci, eob);
            } else {
                fl.bf.eob.y[i] = 0;
                fl_fill_tu_coeffs(rc, txb_1d_offset, tx_size, i, ci, 0);
            }
        }
        (void)is_inter;
        av1_perform_inverse_transform_recon_luma(&fl.pcs, &fl.ctx, &fl.bf);
        row[0] = ci;
        row[1] = bsize;
        row[2] = kCases[ci].mode;
        row[3] = depth;
        row[4] = (long long)(kCases[ci].mask & 0xFFFF);
        row[5] = (long long)fl_digest_plane(flCflTemp, bw, bw, bw);
        print_row("fl_recon_luma", row, 6);
    }
}

static void emit_fl_recon(void) {
    static const struct {
        int bsize, mode, txDepth;
        unsigned yMask, uMask, vMask;
        int hasUv, uvMode;
    } kCases[] = {
        {BLOCK_32X32, DC_PRED, 1, 0x0F, 0x01, 0x01, 1, 0},
        {BLOCK_32X32, NEARESTMV, 0, 0x01, 0x01, 0x01, 1, 1},
        {BLOCK_32X32, DC_PRED, 0, 0x01, 0x00, 0x00, 0, 0},
        {BLOCK_64X64, NEARESTMV, 2, 0xA5A5, 0x01, 0x01, 1, 0},
        {BLOCK_32X32, DC_PRED, 0, 0x00, 0x01, 0x01, 1, 1},
    };
    int ci;
    long long row[14];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        const int bsize = kCases[ci].bsize;
        const int bw = (bsize == BLOCK_64X64) ? 64 : 32;
        const int buv = bw >> 1;
        const int depth = kCases[ci].txDepth;
        const int is_inter = is_inter_mode((PredictionMode)kCases[ci].mode) ? 1 : 0;
        const int tu_count = tx_blocks_per_depth[bsize][depth];
        const TxSize tx_size = tx_depth_to_tx_size[depth][bsize];
        const int tw = tx_size_wide[tx_size], th = tx_size_high[tx_size];
        const int n_tu = tw * th;
        const TxSize tx_size_uv = av1_get_max_uv_txsize((BlockSize)bsize, 1, 1);
        const int n_uv = tx_size_wide[tx_size_uv] * tx_size_high[tx_size_uv];
        int32_t* rcy = (int32_t*)flRecCoeffYB;
        int32_t* rcu = (int32_t*)flRecCoeffUB;
        int32_t* rcv = (int32_t*)flRecCoeffVB;
        int i;
        fl_setup(bsize, 0, 0, kCases[ci].mode);
        fl.cand.block_mi.tx_depth = (uint8_t)depth;
        fl.cand.transform_type_uv = DCT_DCT;
        fl.blk.y_has_coeff = (uint16_t)(kCases[ci].yMask & 0xFFFF);
        fl.blk.u_has_coeff = (uint8_t)(kCases[ci].uMask & 0xFF);
        fl.blk.v_has_coeff = (uint8_t)(kCases[ci].vMask & 0xFF);
        fl.ctx.has_uv = (uint8_t)kCases[ci].hasUv;
        fl.ctx.uv_ctrls.uv_mode = (uint8_t)kCases[ci].uvMode;
        fl_fill_pred_recon(ci, bw, bw, buv, buv);
        for (i = 0; i < tu_count; ++i) {
            const int txb_1d_offset = i * n_tu;
            if ((kCases[ci].yMask >> i) & 1u) {
                const int eob = 1 + ((i * 5 + ci * 3) % n_tu);
                fl.bf.eob.y[i] = (uint16_t)eob;
                fl_fill_tu_coeffs(rcy, txb_1d_offset, tx_size, i, ci, eob);
            } else {
                fl.bf.eob.y[i] = 0;
                fl_fill_tu_coeffs(rcy, txb_1d_offset, tx_size, i, ci, 0);
            }
        }
        // chroma: one TU at txb_itr 0 (tx_depth == 0 || txb_itr == 0)
        {
            const int eob_u = (kCases[ci].uMask & 1u) ? 1 + ((ci * 7 + 5) % n_uv) : 0;
            const int eob_v = (kCases[ci].vMask & 1u) ? 1 + ((ci * 7 + 11) % n_uv) : 0;
            fl.bf.eob.u[0] = (uint16_t)eob_u;
            fl.bf.eob.v[0] = (uint16_t)eob_v;
            fl_fill_tu_coeffs(rcu, 0, tx_size_uv, 0, ci, eob_u);
            fl_fill_tu_coeffs(rcv, 0, tx_size_uv, 0, ci + 1, eob_v);
        }
        (void)is_inter;
        av1_perform_inverse_transform_recon(&fl.pcs, &fl.ctx, &fl.bf, &fl.geom);
        row[0] = ci;
        row[1] = bsize;
        row[2] = kCases[ci].mode;
        row[3] = depth;
        row[4] = (long long)(kCases[ci].yMask & 0xFFFF);
        row[5] = (long long)(kCases[ci].uMask & 0xFF);
        row[6] = (long long)(kCases[ci].vMask & 0xFF);
        row[7] = kCases[ci].hasUv;
        row[8] = kCases[ci].uvMode;
        row[9] = (long long)fl_digest_plane(flReconYB, bw, bw, fl.y_stride);
        row[10] = (long long)fl_digest_plane(flReconUB, buv, buv, fl.uv_stride);
        row[11] = (long long)fl_digest_plane(flReconVB, buv, buv, fl.uv_stride);
        print_row("fl_recon", row, 12);
    }
}

static void emit_fl_tx(void) {
    static const struct {
        int bsize, mode, leaf;
        int txSkip, spatial;
    } kCases[] = {
        {BLOCK_32X32, NEARESTMV, 0, 0, 1},
        {BLOCK_32X32, NEARESTMV, 1, 0, 1},
        {BLOCK_32X32, DC_PRED, 0, 0, 1},
        {BLOCK_32X32, DC_PRED, 3, 0, 1},
        {BLOCK_32X32, NEARESTMV, 2, 1, 1},
        {BLOCK_32X32, NEARESTMV, 1, 0, 0},
    };
    int ci;
    long long row[17];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        const int bx = (kCases[ci].leaf & 1) * 32;
        const int by = (kCases[ci].leaf >> 1) * 32;
        const int is_inter = is_inter_mode((PredictionMode)kCases[ci].mode) ? 1 : 0;
        uint64_t y_bits = 0;
        uint64_t y_dist[DIST_TOTAL][DIST_CALC_TOTAL];
        memset(y_dist, 0, sizeof(y_dist));
        fl_setup(kCases[ci].bsize, bx, by, kCases[ci].mode);
        fl_fill_src_normal();
        fl_fill_pred_planes(&fl.ctx, &fl.bf, is_inter, 0);
        fl.ctx.mds_do_spatial_sse = (uint8_t)kCases[ci].spatial;
        if (is_inter) {
            svt_aom_residual_kernel(flSrcY, (uint32_t)(by * 64 + bx), 64, flPredYB, 0, (uint32_t)fl.y_stride,
                                    (int16_t*)flResYB, 0, (uint32_t)fl.y_stride, false, (uint32_t)fl.y_stride,
                                    (uint32_t)fl.y_stride);
        }
        perform_dct_dct_tx(&fl.pcs, &fl.ctx, &fl.bf, (uint8_t)kCases[ci].txSkip, 100, &y_bits, y_dist);
        row[0] = ci;
        row[1] = kCases[ci].bsize;
        row[2] = kCases[ci].mode;
        row[3] = bx;
        row[4] = by;
        row[5] = kCases[ci].txSkip;
        row[6] = kCases[ci].spatial;
        row[7] = fl.bf.eob.y[0];
        row[8] = (long long)y_bits;
        row[9] = (long long)y_dist[DIST_SSD][DIST_CALC_RESIDUAL];
        row[10] = (long long)y_dist[DIST_SSD][DIST_CALC_PREDICTION];
        row[11] = fl.cand.transform_type[0];
        row[12] = fl.cand.transform_type_uv;
        row[13] = fl.bf.y_has_coeff;
        row[14] = (long long)fl_digest_plane(flReconYB, 32, 32, fl.y_stride);
        print_row("fl_tx", row, 15);
    }
}

static void emit_fl_loop(void) {
    static const struct {
        int leaf, mode, isInter, mdsDoChroma, doSpatialSse, skipCtx, blkSkipDecision, skipModeAllowed,
            zeroResidual;
    } kCases[] = {
        // 0-3: the 2x2 INTER grid (neighbour-derived skip contexts 0/2/1/2)
        {0, NEARESTMV, 1, 1, 1, 0, 0, 0, 0},
        {1, NEARESTMV, 1, 1, 1, 2, 0, 0, 0},
        {2, NEARESTMV, 1, 1, 1, 1, 0, 0, 0},
        {3, NEARESTMV, 1, 1, 1, 2, 0, 0, 0},
        // 4-7: the 2x2 INTRA grid
        {0, DC_PRED, 0, 1, 1, 0, 0, 0, 0},
        {1, DC_PRED, 0, 1, 1, 2, 0, 0, 0},
        {2, DC_PRED, 0, 1, 1, 1, 0, 0, 0},
        {3, DC_PRED, 0, 1, 1, 2, 0, 0, 0},
        // 8: MDS1-style INTER: chroma off, TX-domain distortion, no pred callback
        {0, NEARESTMV, 1, 0, 0, 0, 0, 0, 0},
        // 9: skip adoption then skip_mode adoption (zero residual)
        {0, NEARESTMV, 1, 1, 1, 0, 1, 1, 1},
        // 10: skip adoption only (zero residual)
        {0, NEARESTMV, 1, 1, 1, 0, 1, 0, 1},
        // 11: skip_mode on a nonzero residual (skip decision off)
        {2, NEARESTMV, 1, 1, 1, 1, 0, 1, 0},
        // 12: skip_mode on a zero residual (skip decision off, leaf 1)
        {1, NEARESTMV, 1, 1, 1, 2, 0, 1, 1},
        // 13: block_skip_decision gate with a nonzero residual (leaf 3)
        {3, NEARESTMV, 1, 1, 1, 2, 1, 0, 0},
    };
    int ci;
    long long row[33];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        const int leaf = kCases[ci].leaf;
        const int bx = (leaf & 1) * 32;
        const int by = (leaf >> 1) * 32;
        fl_setup(BLOCK_32X32, bx, by, kCases[ci].mode);
        fl_fill_src_normal();
        fl.ctx.mds_do_chroma = (uint8_t)kCases[ci].mdsDoChroma;
        fl.ctx.mds_do_spatial_sse = (uint8_t)kCases[ci].doSpatialSse;
        fl.ctx.skip_coeff_ctx = (uint8_t)kCases[ci].skipCtx;
        fl.ctx.skip_mode_ctx = (uint8_t)kCases[ci].skipCtx;
        fl.ctx.blk_skip_decision = (uint8_t)kCases[ci].blkSkipDecision;
        fl.ctx.md_stage = kCases[ci].mdsDoChroma ? MD_STAGE_3 : MD_STAGE_1;
        fl.cand.skip_mode_allowed = (uint8_t)kCases[ci].skipModeAllowed;
        fl.bf.fast_luma_rate = 100 + leaf * 11;
        fl.bf.fast_chroma_rate = 40 + leaf * 7;
        if (kCases[ci].zeroResidual) {
            fl_fill_src_zero_residual();
        }
        if (!kCases[ci].mdsDoChroma) {
            // MDS1-style row: the prediction callback must NOT run; prefill the
            // pred planes with a shifted pattern so a runaway callback would
            // change the result.
            fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 7);
            fl.bf.valid_luma_pred = 1;
        } else if (!kCases[ci].isInter) {
            fl.bf.valid_luma_pred = 1;  // intra: MDS0 produced the luma pred
        }
        {
            BlockLocation loc;
            loc.input_origin_index = (uint32_t)(by * 64 + bx);
            loc.input_cb_origin_in_index = (uint32_t)((by >> 1) * 32 + (bx >> 1));
            full_loop_core(&fl.pcs, &fl.ctx, &fl.bf, &fl.src, &loc);
        }
        row[0] = ci;
        row[1] = leaf;
        row[2] = kCases[ci].mode;
        row[3] = kCases[ci].isInter;
        row[4] = kCases[ci].mdsDoChroma;
        row[5] = kCases[ci].doSpatialSse;
        row[6] = kCases[ci].skipCtx;
        row[7] = kCases[ci].blkSkipDecision;
        row[8] = kCases[ci].skipModeAllowed;
        row[9] = kCases[ci].zeroResidual;
        row[10] = fl.bf.eob.y[0];
        row[11] = fl.bf.eob.u[0];
        row[12] = fl.bf.eob.v[0];
        row[13] = (long long)fl.full_cost;
        row[14] = (long long)fl.bf.total_rate;
        row[15] = (long long)fl.bf.full_dist;
        row[16] = fl.cand.block_mi.skip_mode;
        row[17] = fl.bf.block_has_coeff;
        row[18] = fl.bf.y_has_coeff;
        row[19] = fl.bf.u_has_coeff;
        row[20] = fl.bf.v_has_coeff;
        row[21] = fl.bf.cnt_nz_coeff;
        row[22] = fl.cand.block_mi.tx_depth;
        row[23] = fl.cand.transform_type[0];
        row[24] = fl.cand.transform_type_uv;
        row[25] = fl.bf.quant_dc.y[0];
        row[26] = fl.bf.quant_dc.u[0];
        row[27] = fl.bf.quant_dc.v[0];
        row[28] = (long long)fl_digest_plane(flReconYB, 32, 32, fl.y_stride);
        row[29] = (long long)fl_digest_plane(flReconUB, 16, 16, fl.uv_stride);
        row[30] = (long long)fl_digest_plane(flReconVB, 16, 16, fl.uv_stride);
        print_row("fl_loop", row, 31);
    }
}

// ===========================================================================
// Section 12 (P3-5): svt_aom_product_full_mode_decision rows.
//   full_md_drl <case> <w0> <w1> <w2> <w3> <refIdx> <result>
//   full_md <78 inputs> <66 outputs> (see the column list in the emit body and
//           the identical order in src/l6_pipeline/tests/test_p3_5_full_md.cpp)
// ===========================================================================
static ModeDecisionCandidate g_fmCand[3];
static ModeDecisionCandidateBuffer g_fmBuf[3];
static uint64_t g_fmCost[3], g_fmSsim[3];
static BlkStruct g_fmBlk;
static MacroBlockD g_fmXd;
static ModeDecisionContext g_fmCtx;
static PictureParentControlSet g_fmPpcs;
static PictureControlSet g_fmPcs;
static SequenceControlSet g_fmScs;
static BlockGeom g_fmGeom;
static PaletteInfo g_fmPal;

static void emit_full_md_drl(void) {
    // REF_CAT_LEVEL (640) boundary stacks included: {640,640,639,640} and
    // {640,639,640,639} pin the >= / < comparisons exactly.
    static const int kStacks[4][4] = {
        {700, 700, 500, 100}, {500, 500, 700, 100}, {640, 640, 639, 640}, {640, 639, 640, 639}};
    int ci, ri;
    long long row[8];
    for (ci = 0; ci < 4; ++ci) {
        CandidateMv stack[4];
        memset(stack, 0, sizeof(stack));
        for (ri = 0; ri < 4; ++ri) stack[ri].weight = kStacks[ci][ri];
        for (ri = 0; ri < 3; ++ri) {
            row[0] = ci;
            row[1] = kStacks[ci][0];
            row[2] = kStacks[ci][1];
            row[3] = kStacks[ci][2];
            row[4] = kStacks[ci][3];
            row[5] = ri;
            row[6] = av1_drl_ctx(stack, ri);
            print_row("full_md_drl", row, 7);
        }
    }
}

// The 19 full_md cases (case 0..18): each row carries its own inputs so the
// replay builds the fixture from the row (the P3-4 convention). Column order:
//   inputs: 0 case; 1-3 cand_mode[0..2]; 4-6 cand_rf0[0..2]; 7-9 cand_rf1[0..2];
//     10 uv_mode; 11 mv0; 12 mv1; 13 pred0; 14 pred1; 15 interp_filters;
//     16 motion_mode; 17 angle0; 18 angle1; 19 filter_intra; 20 tx_depth;
//     21 is_interintra; 22 use_wedge_intra; 23 wedge_index_intra; 24 wedge_sign;
//     25 comp_group; 26 comp_idx; 27 interinter_type; 28 mask_type;
//     29 skip_mode_allowed; 30 cand_skip_mode; 31 has_coeff; 32 y_has;
//     33 u_has; 34 v_has; 35 drl_index; 36 tx_type0; 37 tx_type_uv;
//     38 eob_y0; 39 quant_dc_y0; 40 cnt_nz; 41 wm_type0; 42 wm_type1;
//     43-48 wm_mat0[0..5]; 49-54 wm_mat1[0..5]; 55 n_cands;
//     56-58 cost[0..2]; 59-61 rate[0..2]; 62-64 dist[0..2]; 65 pd_pass;
//     66 fixed_part; 67 is_noise; 68 pic_qp; 69 unipred_bias; 70 pal_level;
//     71 palette_info; 72 stage3_total; 73 ref_mv_count; 74-77 stack_w[0..3]
//   outputs (78..143): 78 chosen; 79 total_rate; 80 cost; 81 full_dist;
//     82 mode; 83 uv_mode; 84 rf0; 85 rf1; 86 mv0x; 87 mv0y; 88 mv1x; 89 mv1y;
//     90 pred0; 91 pred1; 92 interp_filters; 93 motion_mode; 94 angle0;
//     95 angle1; 96 filter_intra; 97 tx_depth; 98 is_interintra;
//     99 use_wedge_intra; 100 wedge_index_intra; 101 wedge_sign;
//     102 comp_group; 103 comp_idx; 104 interinter_type; 105 mask_type;
//     106 skip; 107 skip_mode; 108 use_intrabc; 109 block_has_coeff;
//     110 y_has; 111 u_has; 112 v_has; 113 bf_y_has; 114 bf_u_has; 115 bf_v_has;
//     116 drl_index; 117 drl_ctx0; 118 drl_ctx1; 119 drl_ctx_near0;
//     120 drl_ctx_near1; 121 inter_mode_ctx; 122 pal0; 123 pal1;
//     124 tx_type0; 125 tx_type_uv; 126 eob_y0; 127 quant_dc_y0; 128 cnt_nz;
//     129 wm_type_l0; 130-135 wm_mat0_l0[0..5]; 136 wm_type_l1;
//     137-142 wm_mat0_l1[0..5]; 143 skip_mode_allowed_after
static void emit_full_md(void) {
    enum { kInputs = 78, kCols = 144 };
    // Input rows: 19 cases built by a compact initializer.
    //   mode[3] rf0[3] rf1[3] | uv mv0 mv1 pred0 pred1 interp motion angle0
    //   angle1 filter_intra tx_depth is_ii use_wedge w_idx w_sign comp_group
    //   comp_idx inter_type mask_type skip_allowed cand_skip has_coeff y u v
    //   drl_index tx0 txuv eob0 qdc0 cnt_nz | wm0t wm1t wm0[6] wm1[6] | n
    //   cost[3] rate[3] dist[3] | pd fixed noise qp unipred pal pal_info
    //   stage3 refcount stack[4]
    static const struct {
        int mode[3], rf0[3], rf1[3];
        int uv;
        unsigned mv0, mv1, pred0, pred1, interp;
        int motion, angle0, angle1, filter_intra, tx_depth;
        int is_ii, use_wedge, w_idx, w_sign, comp_group, comp_idx, inter_type, mask_type;
        int skip_allowed, cand_skip, has_coeff, y_has, u_has, v_has, drl_index;
        int tx0, txuv, eob0, qdc0, cnt_nz;
        int wm0t, wm1t, wm0[6], wm1[6];
        int n;
        unsigned cost[3], rate[3], dist[3];
        int pd, fixed, noise, qp, unipred, pal, pal_info, stage3, refcount;
        int stack[4];
    } kC[] = {
        // 0: 3-cand sort, pd_pass 0: measured winner idx1 NEWMV (mode 16,
        //    cost 3000); idx0 is NEARMV (mode 14, cost 5000)
        {{NEARMV, NEWMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0003FFFB, 0, 0x00050002, 0, 0, 0, 0, 0, 0, 1,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 3, 3, 2, 17, 9, 42,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {5000, 3000, 7000}, {100, 90, 110}, {1000, 900, 1200},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 1: NEWMV winner pd_pass 1, stack {700,700,500,100}, count 4: drl 0/1
        {{NEWMV, NEARESTMV, NEARMV}, {1, 1, 1}, {0, 0, 0}, 0, 0x0010FFFE, 0x00200004, 0x00110003, 0x00220005, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 2, 2, 5, 21, 11, 33,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {4000, 5000, 6000}, {200, 210, 220}, {2000, 2100, 2200},
         1, 0, 0, 48, 0, 0, 0, 3, 4, {700, 700, 500, 100}},
        // 2: NEARMV winner pd_pass 1: drl_ctx_near 1/2 (have_nearmv)
        {{NEARMV, NEARESTMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0008FFFD, 0, 0x00090004, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 5000, 7000}, {150, 160, 170}, {1500, 1600, 1700},
         1, 0, 0, 48, 0, 0, 0, 3, 4, {700, 700, 500, 100}},
        // 3: NEWMV pd_pass 1, ref_mv_count 2 -> drl_ctx[1] = -1 (count gate)
        {{NEWMV, NEARESTMV, NEARMV}, {1, 1, 1}, {0, 0, 0}, 0, 0x0004FFFC, 0, 0x00060007, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {2000, 5000, 9000}, {120, 130, 140}, {1200, 1300, 1400},
         1, 0, 0, 48, 0, 0, 0, 3, 2, {700, 700, 0, 0}},
        // 4: NEWMV pd_pass 1, stack {500,500,700,0} -> drl_ctx 2/0
        {{NEWMV, NEARMV, NEARESTMV}, {1, 1, 1}, {0, 0, 0}, 0, 0x0002FFFB, 0, 0x00030005, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {1500, 6000, 8000}, {130, 140, 150}, {1300, 1400, 1500},
         1, 0, 0, 48, 0, 0, 0, 3, 4, {500, 500, 700, 0}},
        // 5: GLOBALMV winner pd_pass 0: wm params copied (both lists)
        {{GLOBALMV, NEARESTMV, NEWMV}, {1, 1, 1}, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0,
         2, 1, {11, 12, 13, 14, 15, 16}, {21, 22, 23, 24, 25, 26}, 3, {5000, 6000, 7000}, {300, 310, 320},
         {3000, 3100, 3200}, 0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 6: NEARESTMV with motion_mode WARPED_CAUSAL pd_pass 0: wm params copied;
        //    non-zero interp/angle/filter-intra/tx-depth/inter-intra/interinter
        //    projection fields
        {{NEARESTMV, NEARMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0007FFFE, 0, 0x00080001, 0, 1, 2, 5, -2, 3, 1,
         1, 1, 2, -1, 1, 0, 3, 1, 0, 0, 1, 1, 1, 0, 2, 4, 5, 9, 3, 11,
         3, 2, {31, 32, 33, 34, 35, 36}, {41, 42, 43, 44, 45, 46}, 3, {4000, 5000, 6000}, {230, 240, 250},
         {2300, 2400, 2500}, 0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 7: INTRA DC_PRED winner, skip_mode_allowed 1, has_coeff 0 ->
        //    measured skip 1, skip_mode 0, block_has_coeff 0, bf y/u/v 0/0/0:
        //    the non-intrabc INTRA arm clears cand->skip_mode_allowed, so the
        //    skip_mode gate does not fire (case 10 is the INTER skip_mode=1
        //    + bf y/u/v 1/1/1 -> 0/0/0 row)
        {{DC_PRED, NEARESTMV, NEARMV}, {0, 1, 1}, {0, 0, 0}, 1, 0, 0, 0, 0, 0, 0, 5, -2, 3, 1,
         0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 4, 3, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 4000, 5000}, {80, 90, 100}, {800, 900, 1000},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 8: INTRA DC_PRED winner, skip_mode_allowed 1, has_coeff 1 -> skip_mode 0, skip 0
        {{DC_PRED, NEARESTMV, NEARMV}, {0, 1, 1}, {0, 0, 0}, 0, 0x0001FFFA, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 13, 2, 21,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 4000, 5000}, {81, 91, 101}, {810, 910, 1010},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 9: INTRA palette_info != NULL, palette_level 0 (gated) -> pal sizes 0
        {{DC_PRED, NEARESTMV, NEARMV}, {0, 1, 1}, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {2000, 4000, 5000}, {50, 60, 70}, {500, 600, 700},
         0, 0, 0, 48, 0, 0, 1, 3, 0, {0, 0, 0, 0}},
        // 10: INTER skip_mode adoption: skip_mode_allowed 1, has_coeff 0,
        //     y/u/v_has 1 -> skip_mode 1, has_coeff 0, bf y/u/v cleared, skip 1
        {{NEARESTMV, NEARMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0006FFFD, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 4000, 5000}, {82, 92, 102}, {820, 920, 1020},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 11: INTER skip_mode_allowed 1, has_coeff 1 -> skip_mode stays 0, skip 0
        {{NEARESTMV, NEARMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0006FFFD, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 4000, 5000}, {83, 93, 103}, {830, 930, 1030},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 12: unipred bias: qp 20 (95), inter 1000 -> 950 < intra 960 -> idx0
        {{NEARESTMV, DC_PRED, DC_PRED}, {1, 0, 0}, {0, 0, 0}, 0, 0x0005FFFC, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {1000, 960, 9000}, {60, 70, 80}, {600, 700, 800},
         0, 0, 1, 20, 1, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 13: same but noise level off -> inter 1000 > intra 960 -> idx1
        {{NEARESTMV, DC_PRED, DC_PRED}, {1, 0, 0}, {0, 0, 0}, 0, 0x0005FFFC, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {1000, 960, 9000}, {60, 70, 80}, {600, 700, 800},
         0, 0, 0, 20, 1, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 14: bias on but qp 48 (bias 100) -> inter 1000 > intra 960 -> idx1
        {{NEARESTMV, DC_PRED, DC_PRED}, {1, 0, 0}, {0, 0, 0}, 0, 0x0005FFFC, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {1000, 960, 9000}, {60, 70, 80}, {600, 700, 800},
         0, 0, 1, 48, 1, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 15: tie 4000/4000 -> first-min strict < -> idx0
        {{NEARESTMV, NEARMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0001FFFB, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {4000, 4000, 5000}, {110, 120, 130}, {1100, 1200, 1300},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
        // 16: single candidate (stage3_total 1) -> loop skipped, idx0
        {{NEARESTMV, 0, 0}, {1, 0, 0}, {0, 0, 0}, 0, 0x0002FFFD, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 1, {7777, 0, 0}, {123, 0, 0}, {456, 0, 0},
         0, 0, 0, 48, 0, 0, 0, 1, 0, {0, 0, 0, 0}},
        // 17: fixed_partition + pd_pass 1 -> cost/full_dist not written; drl/
        //     inter_mode_ctx written
        {{NEARESTMV, NEARMV, DC_PRED}, {1, 1, 0}, {0, 0, 0}, 0, 0x0009FFFE, 0, 0, 0, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3000, 4000, 5000}, {84, 94, 104}, {840, 940, 1040},
         1, 1, 0, 48, 0, 0, 0, 3, 4, {700, 700, 500, 100}},
        // 18: compound NEW_NEWMV winner pd_pass 0 (LAST+BWDREF, AVERAGE):
        //     has_second_ref copies predmv[1]; comp_group_idx 0 / compound_idx 1
        {{NEW_NEWMV, NEARESTMV, DC_PRED}, {1, 1, 0}, {5, 0, 0}, 0, 0x000BFFFD, 0x000C0003, 0x000D0002, 0x000E0005,
         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0,
         0, 0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 3, {3500, 4000, 5000}, {250, 260, 270}, {2500, 2600, 2700},
         0, 0, 0, 48, 0, 0, 0, 3, 0, {0, 0, 0, 0}},
    };
    int ci, i;
    long long row[kCols];
    g_fmGeom.bsize = BLOCK_32X32;
    g_fmGeom.bwidth = 32;
    g_fmGeom.bheight = 32;
    g_fmGeom.bwidth_uv = 16;
    g_fmGeom.bheight_uv = 16;
    g_fmGeom.sq_size = 32;
    for (ci = 0; ci < (int)(sizeof(kC) / sizeof(kC[0])); ++ci) {
        const int n = kC[ci].n;
        memset(&g_fmBlk, 0, sizeof(g_fmBlk));
        memset(&g_fmXd, 0, sizeof(g_fmXd));
        memset(&g_fmCtx, 0, sizeof(g_fmCtx));
        memset(&g_fmPpcs, 0, sizeof(g_fmPpcs));
        memset(&g_fmPcs, 0, sizeof(g_fmPcs));
        memset(&g_fmScs, 0, sizeof(g_fmScs));
        memset(g_fmCand, 0, sizeof(g_fmCand));
        memset(g_fmBuf, 0, sizeof(g_fmBuf));
        memset(g_fmCost, 0, sizeof(g_fmCost));
        memset(g_fmSsim, 0, sizeof(g_fmSsim));
        memset(&g_fmPal, 0, sizeof(g_fmPal));
        g_fmPcs.ppcs = &g_fmPpcs;
        g_fmPcs.scs = &g_fmScs;
        g_fmPpcs.is_noise_level = (uint8_t)kC[ci].noise;
        g_fmPpcs.picture_qp = (uint8_t)kC[ci].qp;
        g_fmPpcs.frm_hdr.interpolation_filter = 0;
        g_fmScs.vq_ctrls.sharpness_ctrls.unipred_bias = (uint8_t)kC[ci].unipred;
        g_fmCtx.blk_ptr = &g_fmBlk;
        g_fmCtx.blk_geom = &g_fmGeom;
        g_fmCtx.md_stage_3_total_count = (uint32_t)kC[ci].stage3;
        g_fmCtx.full_sb_lambda_md[EB_8_BIT_MD] = 33847;
        g_fmCtx.full_sb_lambda_md[EB_10_BIT_MD] = 33847;
        g_fmCtx.md_palette_level = (uint8_t)kC[ci].pal;
        g_fmCtx.pd_pass = (uint8_t)kC[ci].pd;
        g_fmCtx.fixed_partition = (uint8_t)kC[ci].fixed;
        g_fmCtx.bypass_encdec = 0;
        g_fmCtx.tune_ssim_level = 0;
        g_fmCtx.hbd_md = 0;
        g_fmCtx.inter_mode_ctx[1] = 77;
        g_fmCtx.inter_mode_ctx[2] = 88;
        g_fmBlk.av1xd = &g_fmXd;
        for (i = 0; i < 4; ++i) g_fmCtx.ref_mv_stack[1][i].weight = kC[ci].stack[i];
        g_fmXd.ref_mv_count[1] = (uint8_t)kC[ci].refcount;
        for (i = 0; i < n; ++i) {
            ModeDecisionCandidate* c = &g_fmCand[i];
            ModeDecisionCandidateBuffer* b = &g_fmBuf[i];
            c->block_mi.mode = (PredictionMode)kC[ci].mode[i];
            c->block_mi.ref_frame[0] = (MvReferenceFrame)kC[ci].rf0[i];
            c->block_mi.ref_frame[1] = (MvReferenceFrame)kC[ci].rf1[i];
            c->block_mi.uv_mode = (uint8_t)kC[ci].uv;
            c->block_mi.mv[0].as_int = (int32_t)kC[ci].mv0;
            c->block_mi.mv[1].as_int = (int32_t)kC[ci].mv1;
            c->pred_mv[0].as_int = (int32_t)kC[ci].pred0;
            c->pred_mv[1].as_int = (int32_t)kC[ci].pred1;
            c->block_mi.interp_filters = kC[ci].interp;
            c->block_mi.motion_mode = (uint8_t)kC[ci].motion;
            c->block_mi.angle_delta[0] = (int8_t)kC[ci].angle0;
            c->block_mi.angle_delta[1] = (int8_t)kC[ci].angle1;
            c->block_mi.filter_intra_mode = (uint8_t)kC[ci].filter_intra;
            c->block_mi.tx_depth = (uint8_t)kC[ci].tx_depth;
            c->block_mi.is_interintra_used = (uint8_t)kC[ci].is_ii;
            c->block_mi.use_wedge_interintra = (uint8_t)kC[ci].use_wedge;
            c->block_mi.interintra_wedge_index = (int8_t)kC[ci].w_idx;
            c->block_mi.interinter_comp.wedge_sign = (uint8_t)kC[ci].w_sign;
            c->block_mi.comp_group_idx = (uint8_t)kC[ci].comp_group;
            c->block_mi.compound_idx = (uint8_t)kC[ci].comp_idx;
            c->block_mi.interinter_comp.type = (uint8_t)kC[ci].inter_type;
            c->block_mi.interinter_comp.mask_type = (uint8_t)kC[ci].mask_type;
            c->skip_mode_allowed = (bool)kC[ci].skip_allowed;
            c->block_mi.skip_mode = (uint8_t)kC[ci].cand_skip;
            c->drl_index = (uint8_t)kC[ci].drl_index;
            c->transform_type[0] = (TxType)kC[ci].tx0;
            c->transform_type_uv = (TxType)kC[ci].txuv;
            c->wm_params_l0.wmtype = kC[ci].wm0t;
            c->wm_params_l1.wmtype = kC[ci].wm1t;
            for (int m = 0; m < 6; ++m) {
                c->wm_params_l0.wmmat[m] = kC[ci].wm0[m];
                c->wm_params_l1.wmmat[m] = kC[ci].wm1[m];
            }
            c->palette_info = kC[ci].pal_info ? &g_fmPal : NULL;
            b->cand = c;
            g_fmCost[i] = kC[ci].cost[i];
            g_fmSsim[i] = kC[ci].cost[i];
            b->full_cost = &g_fmCost[i];
            b->full_cost_ssim = &g_fmSsim[i];
            b->total_rate = kC[ci].rate[i];
            b->full_dist = kC[ci].dist[i];
            b->block_has_coeff = (uint8_t)kC[ci].has_coeff;
            b->cnt_nz_coeff = (uint16_t)kC[ci].cnt_nz;
            b->y_has_coeff = (uint16_t)kC[ci].y_has;
            b->u_has_coeff = (uint8_t)kC[ci].u_has;
            b->v_has_coeff = (uint8_t)kC[ci].v_has;
            b->eob.y[0] = (uint16_t)kC[ci].eob0;
            b->quant_dc.y[0] = (uint8_t)kC[ci].qdc0;
        }
        {
            ModeDecisionCandidateBuffer* ptrs[3] = {&g_fmBuf[0], &g_fmBuf[1], &g_fmBuf[2]};
            uint32_t best[3] = {0, 1, 2};
            uint32_t chosen = svt_aom_product_full_mode_decision(&g_fmPcs, &g_fmCtx, ptrs, (uint32_t)n, best);
            const ModeDecisionCandidateBuffer* wb = &g_fmBuf[chosen];
            const ModeDecisionCandidate* wc = wb->cand;
            int k = 0;
            row[k++] = ci;
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].mode[i];
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].rf0[i];
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].rf1[i];
            row[k++] = kC[ci].uv;
            row[k++] = (long long)(uint32_t)kC[ci].mv0;
            row[k++] = (long long)(uint32_t)kC[ci].mv1;
            row[k++] = (long long)(uint32_t)kC[ci].pred0;
            row[k++] = (long long)(uint32_t)kC[ci].pred1;
            row[k++] = kC[ci].interp;
            row[k++] = kC[ci].motion;
            row[k++] = kC[ci].angle0;
            row[k++] = kC[ci].angle1;
            row[k++] = kC[ci].filter_intra;
            row[k++] = kC[ci].tx_depth;
            row[k++] = kC[ci].is_ii;
            row[k++] = kC[ci].use_wedge;
            row[k++] = kC[ci].w_idx;
            row[k++] = kC[ci].w_sign;
            row[k++] = kC[ci].comp_group;
            row[k++] = kC[ci].comp_idx;
            row[k++] = kC[ci].inter_type;
            row[k++] = kC[ci].mask_type;
            row[k++] = kC[ci].skip_allowed;
            row[k++] = kC[ci].cand_skip;
            row[k++] = kC[ci].has_coeff;
            row[k++] = kC[ci].y_has;
            row[k++] = kC[ci].u_has;
            row[k++] = kC[ci].v_has;
            row[k++] = kC[ci].drl_index;
            row[k++] = kC[ci].tx0;
            row[k++] = kC[ci].txuv;
            row[k++] = kC[ci].eob0;
            row[k++] = kC[ci].qdc0;
            row[k++] = kC[ci].cnt_nz;
            row[k++] = kC[ci].wm0t;
            row[k++] = kC[ci].wm1t;
            for (i = 0; i < 6; ++i) row[k++] = kC[ci].wm0[i];
            for (i = 0; i < 6; ++i) row[k++] = kC[ci].wm1[i];
            row[k++] = n;
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].cost[i];
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].rate[i];
            for (i = 0; i < 3; ++i) row[k++] = kC[ci].dist[i];
            row[k++] = kC[ci].pd;
            row[k++] = kC[ci].fixed;
            row[k++] = kC[ci].noise;
            row[k++] = kC[ci].qp;
            row[k++] = kC[ci].unipred;
            row[k++] = kC[ci].pal;
            row[k++] = kC[ci].pal_info;
            row[k++] = kC[ci].stage3;
            row[k++] = kC[ci].refcount;
            for (i = 0; i < 4; ++i) row[k++] = kC[ci].stack[i];
            // outputs
            row[k++] = chosen;
            row[k++] = (long long)g_fmBlk.total_rate;
            row[k++] = (long long)g_fmBlk.cost;
            row[k++] = (long long)g_fmBlk.full_dist;
            row[k++] = g_fmBlk.block_mi.mode;
            row[k++] = g_fmBlk.block_mi.uv_mode;
            row[k++] = g_fmBlk.block_mi.ref_frame[0];
            row[k++] = g_fmBlk.block_mi.ref_frame[1];
            row[k++] = g_fmBlk.block_mi.mv[0].x;
            row[k++] = g_fmBlk.block_mi.mv[0].y;
            row[k++] = g_fmBlk.block_mi.mv[1].x;
            row[k++] = g_fmBlk.block_mi.mv[1].y;
            row[k++] = (long long)(uint32_t)g_fmBlk.predmv[0].as_int;
            row[k++] = (long long)(uint32_t)g_fmBlk.predmv[1].as_int;
            row[k++] = (long long)g_fmBlk.block_mi.interp_filters;
            row[k++] = g_fmBlk.block_mi.motion_mode;
            row[k++] = g_fmBlk.block_mi.angle_delta[0];
            row[k++] = g_fmBlk.block_mi.angle_delta[1];
            row[k++] = g_fmBlk.block_mi.filter_intra_mode;
            row[k++] = g_fmBlk.block_mi.tx_depth;
            row[k++] = g_fmBlk.block_mi.is_interintra_used;
            row[k++] = g_fmBlk.block_mi.use_wedge_interintra;
            row[k++] = g_fmBlk.block_mi.interintra_wedge_index;
            row[k++] = g_fmBlk.block_mi.interinter_comp.wedge_sign;
            row[k++] = g_fmBlk.block_mi.comp_group_idx;
            row[k++] = g_fmBlk.block_mi.compound_idx;
            row[k++] = g_fmBlk.block_mi.interinter_comp.type;
            row[k++] = g_fmBlk.block_mi.interinter_comp.mask_type;
            row[k++] = g_fmBlk.block_mi.skip;
            row[k++] = g_fmBlk.block_mi.skip_mode;
            row[k++] = g_fmBlk.block_mi.use_intrabc;
            row[k++] = g_fmBlk.block_has_coeff;
            row[k++] = g_fmBlk.y_has_coeff;
            row[k++] = g_fmBlk.u_has_coeff;
            row[k++] = g_fmBlk.v_has_coeff;
            row[k++] = wb->y_has_coeff;
            row[k++] = wb->u_has_coeff;
            row[k++] = wb->v_has_coeff;
            row[k++] = g_fmBlk.drl_index;
            row[k++] = g_fmBlk.drl_ctx[0];
            row[k++] = g_fmBlk.drl_ctx[1];
            row[k++] = g_fmBlk.drl_ctx_near[0];
            row[k++] = g_fmBlk.drl_ctx_near[1];
            row[k++] = g_fmBlk.inter_mode_ctx;
            row[k++] = g_fmBlk.palette_size[0];
            row[k++] = g_fmBlk.palette_size[1];
            row[k++] = g_fmBlk.tx_type[0];
            row[k++] = g_fmBlk.tx_type_uv;
            row[k++] = g_fmBlk.eob.y[0];
            row[k++] = g_fmBlk.quant_dc.y[0];
            row[k++] = g_fmBlk.cnt_nz_coeff;
            row[k++] = g_fmBlk.wm_params_l0.wmtype;
            for (i = 0; i < 6; ++i) row[k++] = g_fmBlk.wm_params_l0.wmmat[i];
            row[k++] = g_fmBlk.wm_params_l1.wmtype;
            for (i = 0; i < 6; ++i) row[k++] = g_fmBlk.wm_params_l1.wmmat[i];
            row[k++] = wc->skip_mode_allowed;
            print_row("full_md", row, k);
        }
    }
}

// ===========================================================================
// Section 13 (P3-6): TX search rows.
//   tx_dct_only <case> <bsize> <txDepth> <isInter> <reducedTxSet>
//               <mdsDoTxt> <mdStage> <useTxShortcutsMds3> <performMds1>
//               <bypassTxTh> <blockHasCoeff> <lumaFastDist> <bwidth> <bheight>
//               <qpIndex> <result>
//               search_dct_dct_only (product_coding_loop.c:4475-4503). The
//               rows enumerate the early-1 arms (TXT off; MDS3 shortcut;
//               bypass_tx_th shortcut) and the fall-through tx-size / ext-tx
//               checks (64x64 > 32, DCT-only sets, 4x4, 8x8/16x16/32x32,
//               inter/intra, reduced_tx_set).
//   tx_start_end <case> <bsize> <blkOrgX> <blkOrgY> <alignedW> <alignedH>
//                <shape> <isIntraMode> <mdsDoTxs> <txsEnabled> <candTxDepth>
//                <performMds1> <mdStage> <bypassTxTh> <blockHasCoeff>
//                <lumaFastDist> <bwidth> <bheight> <qpIndex>
//                <mimicOnlyTx4x4> <intraSq> <intraNsq> <interSq> <interNsq>
//                <startTxDepth> <endTxDepth>
//                get_start_end_tx_depth (product_coding_loop.c:6635-6674),
//                including the txs-enabled arms, the in-bounds gate, the
//                class max-depth MIN (PART_N vs NSQ), the bypass_tx_th
//                shortcut and the mimic_only_tx_4x4 force-4x4 arm.
//   full_tx <case> <leaf> <bsize> <mode> <mdsDoChroma> <mdsDoTxt> <txMode>
//           <txsEnabled> <mdsDoTxs> <interSq> <interNsq> <shape>
//           <performMds1> <mdStage> <bypassTxTh> <blockHasCoeffIn>
//           <lumaFastDist> <prevDepthCoeffExitTh> <quadrantThSf>
//           <useTxShortcutsMds3> <applyPfOnCoeffs> <mimicOnlyTx4x4>
//           <doSpatialSse> <skipCtx> <blkSkipDecision> <skipModeAllowed>
//           <srcMode> <coeffRateEstLvl> <fullLambda> <qpIndex>
//           <yEob0> <uEob0> <vEob0> <fullCost> <totalRate> <fullDist>
//           <skipModeOut> <blockHasCoeff> <yHasCoeff> <uHasCoeff> <vHasCoeff>
//           <cntNzCoeff> <txDepthOut> <txTypeY0> <txTypeUv> <quantDcY0>
//           <digestReconY> <digestReconU> <digestReconV> <digestQuantY>
//           <digestRecCoeffY> <aboveTxfm[0..7]> <leftTxfm[0..7]>
//           full_loop_core on a 32x32 (or 64x64) INTER leaf with TXS
//           enabled: perform_tx_partitioning at tx_depth 0..end, DCT-only
//           tx_type_search, per-TU origins, tx-size bits (TX_MODE_SELECT),
//           prev_depth_coeff_exit_th / quadrant_th_sf / bypass_tx_th /
//           use_tx_shortcuts_mds3 shortcuts, and the update_tx_cand_bf winner
//           commit. srcMode 0 = the Section 11 source, 1 = zero residual,
//           2 = small residual (src = pred + ((r*3 + c*5 + leaf*7) % 5) - 2).
//           The txfm-context arrays start at above[i] = (i*7+3)&0xFF,
//           left[i] = (i*5+11)&0xFF and the first 8 bytes of each after the
//           call are emitted (TX_MODE_SELECT rows write them).
// ===========================================================================
typedef struct FlTxBuf {
    ModeDecisionCandidate       cand;
    ModeDecisionCandidateBuffer bf;
    EbPictureBufferDesc         pred, residual, recon, quant, rec_coeff;
    uint8_t predY[64 * 64], predU[32 * 32], predV[32 * 32];
    uint8_t resY[64 * 64 * 2], resU[32 * 32 * 2], resV[32 * 32 * 2];
    uint8_t recY[64 * 64], recU[32 * 32], recV[32 * 32];
    uint8_t quantY[64 * 64 * 4], recCoeffY[64 * 64 * 4];
} FlTxBuf;
static FlTxBuf g_tx1, g_tx2;
static uint8_t flAboveCtx[64], flLeftCtx[64];
static uint8_t flTxfmTop[64], flTxfmLft[64];
static NeighborArrayUnit flTxfmNa;

static void fl_txbuf_init(FlTxBuf* b, int y_stride, int uv_stride) {
    memset(b, 0, sizeof(*b));
    memset(b->predY, FL_SENTINEL, sizeof(b->predY));
    memset(b->predU, FL_SENTINEL, sizeof(b->predU));
    memset(b->predV, FL_SENTINEL, sizeof(b->predV));
    memset(b->resY, FL_SENTINEL, sizeof(b->resY));
    memset(b->resU, FL_SENTINEL, sizeof(b->resU));
    memset(b->resV, FL_SENTINEL, sizeof(b->resV));
    memset(b->recY, FL_SENTINEL, sizeof(b->recY));
    memset(b->recU, FL_SENTINEL, sizeof(b->recU));
    memset(b->recV, FL_SENTINEL, sizeof(b->recV));
    memset(b->quantY, FL_SENTINEL, sizeof(b->quantY));
    memset(b->recCoeffY, FL_SENTINEL, sizeof(b->recCoeffY));
    b->bf.cand = &b->cand;
    b->bf.pred = &b->pred;
    b->bf.residual = &b->residual;
    b->bf.recon = &b->recon;
    b->bf.quant = &b->quant;
    b->bf.rec_coeff = &b->rec_coeff;
    b->pred.y_buffer = b->predY; b->pred.u_buffer = b->predU; b->pred.v_buffer = b->predV;
    b->pred.y_stride = (uint32_t)y_stride; b->pred.u_stride = (uint32_t)uv_stride;
    b->pred.v_stride = (uint32_t)uv_stride;
    b->residual.y_buffer = b->resY; b->residual.u_buffer = b->resU; b->residual.v_buffer = b->resV;
    b->residual.y_stride = (uint32_t)y_stride; b->residual.u_stride = (uint32_t)uv_stride;
    b->residual.v_stride = (uint32_t)uv_stride;
    b->recon.y_buffer = b->recY; b->recon.u_buffer = b->recU; b->recon.v_buffer = b->recV;
    b->recon.y_stride = (uint32_t)y_stride; b->recon.u_stride = (uint32_t)uv_stride;
    b->recon.v_stride = (uint32_t)uv_stride;
    b->quant.y_buffer = b->quantY; b->quant.u_buffer = b->quantY; b->quant.v_buffer = b->quantY;
    b->quant.y_stride = (uint32_t)y_stride; b->quant.u_stride = (uint32_t)y_stride;
    b->quant.v_stride = (uint32_t)y_stride;
    b->rec_coeff.y_buffer = b->recCoeffY; b->rec_coeff.u_buffer = b->recCoeffY;
    b->rec_coeff.v_buffer = b->recCoeffY;
    b->rec_coeff.y_stride = (uint32_t)y_stride; b->rec_coeff.u_stride = (uint32_t)y_stride;
    b->rec_coeff.v_stride = (uint32_t)y_stride;
}

static void fl_tx_setup_common(void) {
    int i;
    fl_txbuf_init(&g_tx1, fl.y_stride, fl.uv_stride);
    fl_txbuf_init(&g_tx2, fl.y_stride, fl.uv_stride);
    fl.ctx.cand_bf_tx_depth_1 = &g_tx1.bf;
    fl.ctx.cand_bf_tx_depth_2 = &g_tx2.bf;
    fl.ctx.above_txfm_context = flAboveCtx;
    fl.ctx.left_txfm_context = flLeftCtx;
    memset(flAboveCtx, FL_SENTINEL, sizeof(flAboveCtx));
    memset(flLeftCtx, FL_SENTINEL, sizeof(flLeftCtx));
    for (i = 0; i < 64; ++i) {
        flTxfmTop[i] = (uint8_t)((i * 7 + 3) & 0xFF);
        flTxfmLft[i] = (uint8_t)((i * 5 + 11) & 0xFF);
    }
    flTxfmNa.left_array = flTxfmLft;
    flTxfmNa.top_array = flTxfmTop;
    fl.ctx.txfm_context_array = &flTxfmNa;
    fl.blk.av1xd = &g_xd;
    g_xd.mi = g_miPtr;
    g_miPtr[0] = &g_cur;
    g_xd.above_mbmi = &g_above;
    g_xd.left_mbmi = &g_left;
}

// TXS small-eob residual source (srcMode 3): residual = +-16 on the block's
// top-left 8x8 (so the 32x32 depth-0 eob is 113 < 255), plus +12 at the
// smaller-TU origins (16,0), (0,16), (16,16), (8,8). At +12 the
// coefficient is 96: depth-0's q=112 rounds it to 0 (no eob change), while a
// sub-TU's local DC uses q=93 and keeps qc=1, so the smaller TUs win unless
// prev_depth_coeff_exit_th skips them.
static void fl_fill_src_tx_block8(void) {
    const int bx = fl.ctx.blk_org_x, by = fl.ctx.blk_org_y;
    const int bw = fl.geom.bwidth, bh = fl.geom.bheight;
    const int leaf = (bx >> 5) + ((by >> 5) << 1);
    int r, c;
    fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 0);
    for (r = 0; r < bh; ++r) {
        for (c = 0; c < bw; ++c) {
            int delta = 0;
            if (r < 8 && c < 8) delta = (((r + c + leaf) & 1) ? 16 : -16);
            if ((r == 16 && c == 0) || (r == 0 && c == 16) || (r == 16 && c == 16) ||
                (r == 8 && c == 8))
                delta = 12;
            flSrcY[(by + r) * 64 + (bx + c)] =
                (uint8_t)CLIP3(0, 255, (int)flPredYB[r * fl.y_stride + c] + delta);
        }
    }
    for (r = 0; r < (int)fl.geom.bheight_uv; ++r) {
        for (c = 0; c < (int)fl.geom.bwidth_uv; ++c) {
            flSrcU[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredUB[r * fl.uv_stride + c];
            flSrcV[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredVB[r * fl.uv_stride + c];
        }
    }
}

// TXS small-residual source: src = pred + ((r*3 + c*5 + leaf*7) % 5) - 2.
static void fl_fill_src_tx_small(void) {
    const int bx = fl.ctx.blk_org_x, by = fl.ctx.blk_org_y;
    const int bw = fl.geom.bwidth, bh = fl.geom.bheight;
    const int leaf = (bx >> 5) + ((by >> 5) << 1);
    int r, c;
    fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 0);
    for (r = 0; r < bh; ++r) {
        for (c = 0; c < bw; ++c) {
            const int delta = ((r * 3 + c * 5 + leaf * 7) % 5) - 2;
            const int v = (int)flPredYB[r * fl.y_stride + c] + delta;
            flSrcY[(by + r) * 64 + (bx + c)] = (uint8_t)CLIP3(0, 255, v);
        }
    }
    for (r = 0; r < (int)fl.geom.bheight_uv; ++r) {
        for (c = 0; c < (int)fl.geom.bwidth_uv; ++c) {
            flSrcU[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredUB[r * fl.uv_stride + c];
            flSrcV[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = flPredVB[r * fl.uv_stride + c];
        }
    }
}

static void emit_tx_dct_only(void) {
    static const struct {
        int bsize, txDepth, isInter, reduced, mdsDoTxt, mdStage, useTx, performMds1,
            bypass, blockHasCoeff, lumaFastDist, qp;
    } kC[] = {
        /* 0 */ {BLOCK_32X32, 0, 1, 0, 0, 3, 0, 1, 0, 0, 0, 100},
        /* 1 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 1, 1, 0, 0, 0, 100},
        /* 2 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 0, 100, 100},
        /* 3 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 0, 20000, 100},
        /* 4 */ {BLOCK_32X32, 0, 1, 0, 1, 2, 0, 1, 10, 0, 100, 100},
        /* 5 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 0, 10, 0, 100, 100},
        /* 6 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 1, 100, 100},
        /* 7 */ {BLOCK_64X64, 0, 1, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 8 */ {BLOCK_16X16, 0, 1, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 9 */ {BLOCK_16X16, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 10 */ {BLOCK_8X8, 1, 1, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 11 */ {BLOCK_8X8, 1, 1, 1, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 12 */ {BLOCK_8X8, 0, 1, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 13 */ {BLOCK_32X32, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 14 */ {BLOCK_16X16, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 15 */ {BLOCK_4X4, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 16 */ {BLOCK_4X4, 0, 1, 0, 1, 1, 0, 1, 0, 0, 0, 100},
        /* 17 */ {BLOCK_32X32, 0, 1, 1, 1, 3, 1, 1, 0, 0, 0, 100},
        /* 18 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 0, 10240, 100},
        /* 19 */ {BLOCK_32X32, 0, 1, 0, 1, 2, 0, 1, 10, 0, 20000, 100},
        /* 20 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 0, 0, 100},
        /* 21 */ {BLOCK_32X32, 0, 1, 0, 1, 3, 0, 1, 10, 0, 0, 0},
    };
    int ci;
    long long row[17];
    for (ci = 0; ci < (int)(sizeof(kC) / sizeof(kC[0])); ++ci) {
        const int bsize = kC[ci].bsize;
        memset(&fl, 0, sizeof(fl));
        fl.ppcs.frm_hdr.reduced_tx_set = (uint8_t)kC[ci].reduced;
        fl.pcs.ppcs = &fl.ppcs;
        fl.geom.bsize = (BlockSize)bsize;
        fl.geom.bwidth = block_size_wide[bsize];
        fl.geom.bheight = block_size_high[bsize];
        fl.ctx.blk_geom = &fl.geom;
        fl.ctx.qp_index = (uint8_t)kC[ci].qp;
        fl.ctx.mds_do_txt = (uint8_t)kC[ci].mdsDoTxt;
        fl.ctx.md_stage = (uint8_t)kC[ci].mdStage;
        fl.ctx.use_tx_shortcuts_mds3 = (uint8_t)kC[ci].useTx;
        fl.ctx.perform_mds1 = (uint8_t)kC[ci].performMds1;
        fl.ctx.tx_shortcut_ctrls.bypass_tx_th = (uint32_t)kC[ci].bypass;
        fl.cand.block_mi.mode = kC[ci].isInter ? NEARESTMV : DC_PRED;
        fl.bf.cand = &fl.cand;
        fl.bf.block_has_coeff = (uint8_t)kC[ci].blockHasCoeff;
        fl.bf.luma_fast_dist = (uint64_t)kC[ci].lumaFastDist;
        {
            const bool r = search_dct_dct_only(&fl.pcs, &fl.ctx, &fl.bf, (uint8_t)kC[ci].txDepth,
                                               (uint8_t)kC[ci].isInter);
            row[0] = ci;
            row[1] = bsize;
            row[2] = kC[ci].txDepth;
            row[3] = kC[ci].isInter;
            row[4] = kC[ci].reduced;
            row[5] = kC[ci].mdsDoTxt;
            row[6] = kC[ci].mdStage;
            row[7] = kC[ci].useTx;
            row[8] = kC[ci].performMds1;
            row[9] = kC[ci].bypass;
            row[10] = kC[ci].blockHasCoeff;
            row[11] = kC[ci].lumaFastDist;
            row[12] = block_size_wide[bsize];
            row[13] = block_size_high[bsize];
            row[14] = kC[ci].qp;
            row[15] = r ? 1 : 0;
            print_row("tx_dct_only", row, 16);
        }
    }
}

static void emit_tx_start_end(void) {
    static const struct {
        int bsize, bx, by, aw, ah, shape, isIntra, mdsDoTxs, txsEnabled, candTxDepth,
            performMds1, mdStage, bypass, blockHasCoeff, lumaFastDist, qp, mimic,
            intraSq, intraNsq, interSq, interNsq;
    } kC[] = {
        /* 0 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 1 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 1, 2},
        /* 2 */ {BLOCK_32X32, 0, 0, 64, 64, PART_H, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 0},
        /* 3 */ {BLOCK_32X32, 40, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 4 */ {BLOCK_32X32, 0, 40, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 5 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 0, 2, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 6 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 0, 1, 1, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 7 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 10, 0, 100, 100, 0, 2, 2, 2, 2},
        /* 8 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 10, 0, 20000, 100, 0, 2, 2, 2, 2},
        /* 9 */ {BLOCK_8X8, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 1, 2, 2, 2, 2},
        /* 10 */ {BLOCK_8X8, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 1, 2, 2, 2, 2},
        /* 11 */ {BLOCK_8X8, 0, 0, 64, 64, PART_N, 0, 0, 1, 0, 1, 3, 0, 0, 0, 100, 1, 2, 2, 2, 2},
        /* 12 */ {BLOCK_16X16, 0, 0, 64, 64, PART_N, 1, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 1, 0, 2, 2},
        /* 13 */ {BLOCK_32X16, 0, 0, 64, 64, PART_H, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 1},
        /* 14 */ {BLOCK_4X4, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 15 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 10, 0, 10240, 100, 0, 2, 2, 2, 2},
        /* 16 */ {BLOCK_32X32, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 2, 10, 0, 100, 100, 0, 2, 2, 2, 2},
        /* 17 */ {BLOCK_64X64, 0, 0, 64, 64, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
        /* 18 */ {BLOCK_128X128, 0, 0, 128, 128, PART_N, 0, 1, 1, 0, 1, 3, 0, 0, 0, 100, 0, 2, 2, 2, 2},
    };
    int ci;
    long long row[26];
    for (ci = 0; ci < (int)(sizeof(kC) / sizeof(kC[0])); ++ci) {
        uint8_t start = 0xAA, end = 0xAA;
        memset(&fl, 0, sizeof(fl));
        fl.ppcs.aligned_width = (uint16_t)kC[ci].aw;
        fl.ppcs.aligned_height = (uint16_t)kC[ci].ah;
        fl.pcs.ppcs = &fl.ppcs;
        fl.pcs.mimic_only_tx_4x4 = (uint8_t)kC[ci].mimic;
        fl.geom.bsize = (BlockSize)kC[ci].bsize;
        fl.geom.bwidth = block_size_wide[kC[ci].bsize];
        fl.geom.bheight = block_size_high[kC[ci].bsize];
        fl.geom.sq_size = (uint8_t)(block_size_wide[kC[ci].bsize] > block_size_high[kC[ci].bsize]
                                        ? block_size_wide[kC[ci].bsize]
                                        : block_size_high[kC[ci].bsize]);
        fl.ctx.blk_geom = &fl.geom;
        fl.ctx.blk_org_x = (uint16_t)kC[ci].bx;
        fl.ctx.blk_org_y = (uint16_t)kC[ci].by;
        fl.ctx.shape = (uint8_t)kC[ci].shape;
        fl.ctx.qp_index = (uint8_t)kC[ci].qp;
        fl.ctx.txs_ctrls.enabled = (uint8_t)kC[ci].txsEnabled;
        fl.ctx.txs_ctrls.intra_class_max_depth_sq = (uint8_t)kC[ci].intraSq;
        fl.ctx.txs_ctrls.intra_class_max_depth_nsq = (uint8_t)kC[ci].intraNsq;
        fl.ctx.txs_ctrls.inter_class_max_depth_sq = (uint8_t)kC[ci].interSq;
        fl.ctx.txs_ctrls.inter_class_max_depth_nsq = (uint8_t)kC[ci].interNsq;
        fl.ctx.mds_do_txs = (uint8_t)kC[ci].mdsDoTxs;
        fl.ctx.perform_mds1 = (uint8_t)kC[ci].performMds1;
        fl.ctx.md_stage = (uint8_t)kC[ci].mdStage;
        fl.ctx.tx_shortcut_ctrls.bypass_tx_th = (uint32_t)kC[ci].bypass;
        fl.cand.block_mi.mode = kC[ci].isIntra ? DC_PRED : NEARESTMV;
        fl.cand.block_mi.tx_depth = (uint8_t)kC[ci].candTxDepth;
        fl.bf.cand = &fl.cand;
        fl.bf.block_has_coeff = (uint8_t)kC[ci].blockHasCoeff;
        fl.bf.luma_fast_dist = (uint64_t)kC[ci].lumaFastDist;
        get_start_end_tx_depth(&fl.pcs, &fl.ctx, &fl.bf, &start, &end);
        row[0] = ci;
        row[1] = kC[ci].bsize;
        row[2] = kC[ci].bx;
        row[3] = kC[ci].by;
        row[4] = kC[ci].aw;
        row[5] = kC[ci].ah;
        row[6] = kC[ci].shape;
        row[7] = kC[ci].isIntra;
        row[8] = kC[ci].mdsDoTxs;
        row[9] = kC[ci].txsEnabled;
        row[10] = kC[ci].candTxDepth;
        row[11] = kC[ci].performMds1;
        row[12] = kC[ci].mdStage;
        row[13] = kC[ci].bypass;
        row[14] = kC[ci].blockHasCoeff;
        row[15] = kC[ci].lumaFastDist;
        row[16] = block_size_wide[kC[ci].bsize];
        row[17] = block_size_high[kC[ci].bsize];
        row[18] = kC[ci].qp;
        row[19] = kC[ci].mimic;
        row[20] = kC[ci].intraSq;
        row[21] = kC[ci].intraNsq;
        row[22] = kC[ci].interSq;
        row[23] = kC[ci].interNsq;
        row[24] = start;
        row[25] = end;
        print_row("tx_start_end", row, 26);
    }
}

static void emit_full_tx(void) {
    static const struct {
        int leaf, bsize, mode, mdsDoChroma, mdsDoTxt, txMode, txsEnabled, mdsDoTxs,
            interSq, interNsq, shape, performMds1, mdStage, bypass, blockHasCoeffIn,
            lumaFastDist, prevDepthExit, quadrantTh, useTx, applyPf, mimic, spatial,
            skipCtx, blkSkipDecision, skipModeAllowed, srcMode, coeffLvl, qp;
    } kC[] = {
        /* 0 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 1 */ {1, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 0, 0, 1, 100},
        /* 2 */ {2, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 100},
        /* 3 */ {3, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 4 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_SELECT, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 5 */ {1, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_SELECT, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 6 */ {2, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 1, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 7 */ {0, BLOCK_32X32, NEARESTMV, 1, 1, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 8 */ {1, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 9 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 3, 1, 100},
        /* 10 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 1, 100},
        /* 11 */ {2, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 10, 0, 0, 0, 1, 1, 0, 0, 0, 1, 100},
        /* 12 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 0, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 13 */ {0, BLOCK_32X32, NEARESTMV, 1, 1, TX_MODE_LARGEST, 1, 1, 0, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 14 */ {0, BLOCK_32X32, NEARESTMV, 1, 1, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 10, 0, 100, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 100},
        /* 15 */ {0, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 100},
        /* 16 */ {1, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, 100},
        /* 17 */ {0, BLOCK_64X64, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 18 */ {2, BLOCK_64X64, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 19 */ {3, BLOCK_64X64, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 100},
        /* 20 */ {3, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 100},
        /* 21 */ {3, BLOCK_32X32, NEARESTMV, 0, 1, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 22 */ {3, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 23 */ {3, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 100},
        /* 24 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 1, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 3, 1, 100},
        /* 25 */ {0, BLOCK_32X32, NEARESTMV, 1, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 1, 100},
        /* 26 */ {3, BLOCK_32X32, NEARESTMV, 0, 0, TX_MODE_LARGEST, 1, 1, 2, 2, PART_N, 1, 3, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 100},
    };
    int ci;
    long long row[80];
    init_default_rate_tables(&g_flMe, &g_flFc, 100);
    {
        int c, cat, d;
        for (c = 0; c < SKIP_CONTEXTS; ++c) {
            g_flMe.skip_fac_bits[c][0] = 100 + c * 17;
            g_flMe.skip_fac_bits[c][1] = 60 + c * 19;
            g_flMe.skip_mode_fac_bits[c][0] = 150 + c * 23;
            g_flMe.skip_mode_fac_bits[c][1] = 12 + c * 3;
        }
        for (cat = 0; cat < 4; ++cat)
            for (c = 0; c < 3; ++c)
                for (d = 0; d <= MAX_TX_DEPTH; ++d)
                    g_flMe.tx_size_fac_bits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
        for (c = 0; c < 21; ++c) {
            g_flMe.txfm_partition_fac_bits[c][0] = 400 + c * 11;
            g_flMe.txfm_partition_fac_bits[c][1] = 450 + c * 13;
        }
    }
    for (ci = 0; ci < (int)(sizeof(kC) / sizeof(kC[0])); ++ci) {
        const int bsize = kC[ci].bsize;
        const int y_stride = (bsize == BLOCK_64X64) ? 64 : 32;
        const int leaf = kC[ci].leaf;
        const int bx = (bsize == BLOCK_64X64) ? 0 : (leaf & 1) * 32;
        const int by = (bsize == BLOCK_64X64) ? 0 : (leaf >> 1) * 32;
        int k = 0, i;
        fl_setup(bsize, bx, by, kC[ci].mode);
        fl_tx_setup_common();
        fl.cand.block_mi.ref_frame[0] = LAST_FRAME;
        fl.cand.block_mi.ref_frame[1] = INTRA_FRAME;
        g_cur.block_mi.mode = kC[ci].mode;
        g_cur.block_mi.ref_frame[0] = LAST_FRAME;
        g_cur.block_mi.ref_frame[1] = INTRA_FRAME;
        g_cur.block_mi.use_intrabc = 0;
        g_cur.bsize = (BlockSize)bsize;
        // Reference xd->n8_w/n8_h in MI units = block size >> 2
        // (adaptive_mv_pred.c:1061-1062, entropy_coding.c:4704-4705). The
        // P3-1 fixture used >> 3 (half); fixed forward at the P3-10
        // re-baseline (the full_tx rows whose TX_MODE_SELECT skip write-back
        // fills the txfm-context entries).
        g_xd.n8_w = (uint8_t)(block_size_wide[bsize] >> 2);
        g_xd.n8_h = (uint8_t)(block_size_high[bsize] >> 2);
        memset(flSrcY, 0, sizeof(flSrcY));
        memset(flSrcU, 0, sizeof(flSrcU));
        memset(flSrcV, 0, sizeof(flSrcV));
        if (kC[ci].srcMode == 0) {
            fl_fill_src_normal();
        } else if (kC[ci].srcMode == 1) {
            fl_fill_src_zero_residual();
        } else if (kC[ci].srcMode == 3) {
            fl_fill_src_tx_block8();
        } else {
            fl_fill_src_tx_small();
        }
        fl.ctx.mds_do_chroma = (uint8_t)kC[ci].mdsDoChroma;
        fl.ctx.mds_do_txt = (uint8_t)kC[ci].mdsDoTxt;
        fl.ctx.mds_do_spatial_sse = (uint8_t)kC[ci].spatial;
        fl.ctx.txs_ctrls.enabled = (uint8_t)kC[ci].txsEnabled;
        fl.ctx.txs_ctrls.inter_class_max_depth_sq = (uint8_t)kC[ci].interSq;
        fl.ctx.txs_ctrls.inter_class_max_depth_nsq = (uint8_t)kC[ci].interNsq;
        fl.ctx.txs_ctrls.prev_depth_coeff_exit_th = (uint8_t)kC[ci].prevDepthExit;
        fl.ctx.txs_ctrls.quadrant_th_sf = kC[ci].quadrantTh;
        fl.ctx.mds_do_txs = (uint8_t)kC[ci].mdsDoTxs;
        fl.ctx.shape = (uint8_t)kC[ci].shape;
        fl.ctx.perform_mds1 = (uint8_t)kC[ci].performMds1;
        fl.ctx.md_stage = (uint8_t)kC[ci].mdStage;
        fl.ctx.tx_shortcut_ctrls.bypass_tx_th = (uint32_t)kC[ci].bypass;
        fl.ctx.tx_shortcut_ctrls.apply_pf_on_coeffs = (uint8_t)kC[ci].applyPf;
        fl.ctx.use_tx_shortcuts_mds3 = (uint8_t)kC[ci].useTx;
        fl.ctx.skip_coeff_ctx = (uint8_t)kC[ci].skipCtx;
        fl.ctx.skip_mode_ctx = (uint8_t)kC[ci].skipCtx;
        fl.ctx.blk_skip_decision = (uint8_t)kC[ci].blkSkipDecision;
        fl.ctx.rate_est_ctrls.coeff_rate_est_lvl = (uint8_t)kC[ci].coeffLvl;
        fl.ctx.qp_index = (uint8_t)kC[ci].qp;
        fl.ppcs.frm_hdr.tx_mode = (TxMode)kC[ci].txMode;
        fl.bf.block_has_coeff = (uint8_t)kC[ci].blockHasCoeffIn;
        fl.bf.luma_fast_dist = (uint64_t)kC[ci].lumaFastDist;
        fl.cand.skip_mode_allowed = (uint8_t)kC[ci].skipModeAllowed;
        fl.bf.fast_luma_rate = 100 + leaf * 11;
        fl.bf.fast_chroma_rate = 40 + leaf * 7;
        if (!kC[ci].mdsDoChroma) {
            fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 7);
            fl.bf.valid_luma_pred = 1;
        } else {
            fl_fill_pred_planes(&fl.ctx, &fl.bf, 1, 0);
        }
        {
            BlockLocation loc;
            loc.input_origin_index = (uint32_t)(by * 64 + bx);
            loc.input_cb_origin_in_index = (uint32_t)((by >> 1) * 32 + (bx >> 1));
            full_loop_core(&fl.pcs, &fl.ctx, &fl.bf, &fl.src, &loc);
        }
        row[k++] = ci;
        row[k++] = leaf;
        row[k++] = bsize;
        row[k++] = kC[ci].mode;
        row[k++] = kC[ci].mdsDoChroma;
        row[k++] = kC[ci].mdsDoTxt;
        row[k++] = kC[ci].txMode;
        row[k++] = kC[ci].txsEnabled;
        row[k++] = kC[ci].mdsDoTxs;
        row[k++] = kC[ci].interSq;
        row[k++] = kC[ci].interNsq;
        row[k++] = kC[ci].shape;
        row[k++] = kC[ci].performMds1;
        row[k++] = kC[ci].mdStage;
        row[k++] = kC[ci].bypass;
        row[k++] = kC[ci].blockHasCoeffIn;
        row[k++] = kC[ci].lumaFastDist;
        row[k++] = kC[ci].prevDepthExit;
        row[k++] = kC[ci].quadrantTh;
        row[k++] = kC[ci].useTx;
        row[k++] = kC[ci].applyPf;
        row[k++] = kC[ci].mimic;
        row[k++] = kC[ci].spatial;
        row[k++] = kC[ci].skipCtx;
        row[k++] = kC[ci].blkSkipDecision;
        row[k++] = kC[ci].skipModeAllowed;
        row[k++] = kC[ci].srcMode;
        row[k++] = kC[ci].coeffLvl;
        row[k++] = 33847;
        row[k++] = kC[ci].qp;
        row[k++] = fl.bf.eob.y[0];
        row[k++] = fl.bf.eob.u[0];
        row[k++] = fl.bf.eob.v[0];
        row[k++] = (long long)fl.full_cost;
        row[k++] = (long long)fl.bf.total_rate;
        row[k++] = (long long)fl.bf.full_dist;
        row[k++] = fl.cand.block_mi.skip_mode;
        row[k++] = fl.bf.block_has_coeff;
        row[k++] = fl.bf.y_has_coeff;
        row[k++] = fl.bf.u_has_coeff;
        row[k++] = fl.bf.v_has_coeff;
        row[k++] = fl.bf.cnt_nz_coeff;
        row[k++] = fl.cand.block_mi.tx_depth;
        row[k++] = fl.cand.transform_type[0];
        row[k++] = fl.cand.transform_type_uv;
        row[k++] = fl.bf.quant_dc.y[0];
        row[k++] = (long long)fl_digest_plane(flReconYB, 32, 32, fl.y_stride);
        row[k++] = (long long)fl_digest_plane(flReconUB, 16, 16, fl.uv_stride);
        row[k++] = (long long)fl_digest_plane(flReconVB, 16, 16, fl.uv_stride);
        row[k++] = (long long)fl_digest_plane(flQuantYB, y_stride, y_stride, fl.y_stride);
        row[k++] = (long long)fl_digest_plane(flRecCoeffYB, y_stride, y_stride, fl.y_stride);
        for (i = 0; i < 8; ++i) row[k++] = fl.ctx.above_txfm_context[i];
        for (i = 0; i < 8; ++i) row[k++] = fl.ctx.left_txfm_context[i];
        print_row("full_tx", row, k);
    }
}

static void emit_full_loop(void) {
    int c;
    init_default_rate_tables(&g_flMe, &g_flFc, 100);
    for (c = 0; c < SKIP_CONTEXTS; ++c) {
        g_flMe.skip_fac_bits[c][0] = 100 + c * 17;
        g_flMe.skip_fac_bits[c][1] = 60 + c * 19;
        g_flMe.skip_mode_fac_bits[c][0] = 150 + c * 23;
        g_flMe.skip_mode_fac_bits[c][1] = 12 + c * 3;
    }
    emit_fl_recon_luma();
    emit_fl_recon();
    emit_fl_tx();
    emit_fl_loop();
}

// ===========================================================================
// Section 14 (P3-7): default tx_size_cdf / txfm_partition_cdf.
//   tx_cdf <case> <tableId> <count> <hash>
//   case 0: reference default_txfm_partition_cdf bytes (21 rows);
//   case 1: reference default_tx_size_cdf bytes (4x3 rows);
//   case 2: derived tx_size_fac_bits[4][3][3] via the reference
//           svt_aom_get_syntax_rate_from_cdf (md_rate_estimation.c:228-232);
//   case 3: derived txfm_partition_fac_bits[21][2] (:234-236).
//   hash = FNV-1a 64 over the little-endian bytes, masked to 62 bits.
// ===========================================================================
static uint64_t tx_cdf_fnv1a64(const void* data, size_t n) {
    const unsigned char* p = (const unsigned char*)data;
    uint64_t h = 1469598103934665603ULL;
    size_t i;
    for (i = 0; i < n; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h & 0x3FFFFFFFFFFFFFFFULL;
}

static void emit_tx_cdf(void) {
    int32_t txSizeFac[MAX_TX_CATS][TX_SIZE_CONTEXTS][MAX_TX_DEPTH + 1];
    int32_t txfmPartFac[TXFM_PARTITION_CONTEXTS][2];
    int i, j;
    long long row[5];
    memset(txSizeFac, 0, sizeof(txSizeFac));
    memset(txfmPartFac, 0, sizeof(txfmPartFac));
    for (i = 0; i < MAX_TX_CATS; ++i) {
        for (j = 0; j < TX_SIZE_CONTEXTS; ++j) {
            svt_aom_get_syntax_rate_from_cdf(txSizeFac[i][j], default_tx_size_cdf[i][j], NULL);
        }
    }
    for (i = 0; i < TXFM_PARTITION_CONTEXTS; ++i) {
        svt_aom_get_syntax_rate_from_cdf(txfmPartFac[i], default_txfm_partition_cdf[i], NULL);
    }
    row[0] = 0;
    row[1] = 0;
    row[2] = TXFM_PARTITION_CONTEXTS;
    row[3] = (long long)tx_cdf_fnv1a64(default_txfm_partition_cdf, sizeof(default_txfm_partition_cdf));
    print_row("tx_cdf", row, 4);
    row[0] = 1;
    row[1] = 1;
    row[2] = MAX_TX_CATS * TX_SIZE_CONTEXTS;
    row[3] = (long long)tx_cdf_fnv1a64(default_tx_size_cdf, sizeof(default_tx_size_cdf));
    print_row("tx_cdf", row, 4);
    row[0] = 2;
    row[1] = 2;
    row[2] = MAX_TX_CATS * TX_SIZE_CONTEXTS * (MAX_TX_DEPTH + 1);
    row[3] = (long long)tx_cdf_fnv1a64(txSizeFac, sizeof(txSizeFac));
    print_row("tx_cdf", row, 4);
    row[0] = 3;
    row[1] = 3;
    row[2] = TXFM_PARTITION_CONTEXTS * 2;
    row[3] = (long long)tx_cdf_fnv1a64(txfmPartFac, sizeof(txfmPartFac));
    print_row("tx_cdf", row, 4);
}

// ===========================================================================
// Section 15 (P3-7b): the OQ default mode-decision-config composition.
//   mode_cfg <case> <42 inputs> <61 outputs>
// Reference: svt_aom_sig_deriv_mode_decision_config_default
// (enc_mode_config.c:8981-9557) + the helpers it calls (the level getters,
// set_cdf_controls, mfmv_controls, set_pic_pd0_lvl_default, the depth-removal
// / block-based-depth-refinement / lpd1 ladders, the lambda-weight block and
// the DLF controls; all extracted verbatim into svt_p3rd_gen.c).
// Inputs: encMode sliceType temporalLayerIndex inputResolution pictureQp
//   scClass5 hierarchicalLevels transitionPresent isHighestLayer isRef
//   frameType errorResilientMode baseQIdx refHpPercentage refIntraPercentage
//   refSkipPercentage coeffLvl fastDecode staticQp encoderBitDepth resizeMode
//   tune extendedCrfQindexOffset enableDlfFlag mfmvEnabled rcStatGenPassMode
//   seqQpMod superBlockSize tpl enableInterintraCompound refList0CountTry
//   refList1CountTry r0Gen r0Bp frameSuperresEnabled frameResizeEnabled
//   pictureSbWidth pictureSbHeight refL0Mfmv refL1Mfmv segmentationEnabled
//   allowIntrabc
// Outputs: rdoqLevel coeffShavingLevel rateEstLevel cdfUpdateMv cdfUpdateSe
//   cdfUpdateCoef cdfEnabled picFilterIntraLevel allowHighPrecisionMv wmLevel
//   allowWarpedMotion isMotionModeSwitchable picObmcLevel approxInterRate
//   skipIntra intraLevel distBasedAngIntraLevel candReductionLevel txtLevel
//   txShortcutLevel pd0CostBiasWeight interpolationSearchLevel
//   interpolationFilter chromaLevel cflLevel newNearestNearCombInjection
//   unipred3x3Injection bipred3x3Injection interCompoundMode
//   distBasedRefPruning spatialSseFullLoopLevel nsqGeomLevel nsqSearchLevel
//   interIntraLevel txsLevel txMode nicLevel mdSqMvSearchLevel
//   mdNsqMvSearchLevel mdPmeLevel meSubpelLevel pmeSubpelLevel mds0Level
//   picDisallow4x4 picBypassEncdec picPd0Lvl picDepthRemovalLevel
//   picBlockBasedDepthRefinementLevel picLpd1Lvl lambdaWeight useRefFrameMvs
//   dlfEnabled dlfSbBasedDlf dlfPickMethod dlfDlfAvg dlfUseRefAvgY
//   dlfUseRefAvgUv dlfEarlyExitConvergence dlfZeroFilterStrengthLvl
//   dlfPrevDlfDistTh useAccuratePartCtx.
//   coeff_lvl <case> <isIntra> <normMeDist> <picAvgVariance> <qp>
//   <inputResolution> <coeffLvl>
//
// Section 16 (P3-8a): CFL kernels + cost/alpha.
//   cfl_alpha <case> <jointSign> <plane> <alphaIdx> <alphaQ3>
//     cfl_idx_to_alpha (intra_prediction.h:134-142) over all 8 joint signs x
//     2 planes x 16 alphabet indices (256 rows).
//   cfl_predict <case> <w> <h> <alphaQ3> <inPlace> <d00> <d0w> <dh0> <dhw>
//     <dstHash>
//     svt_cfl_predict_lbd_c (cfl_c.c:26-41): pred_buf_q3 32x32 pattern
//     ((r*7 + c*13 + 5) % 31 - 15) * 48; pred plane 16x16 stride 16
//     90 + (r*5 + c*9 + 3) % 60; dst prefilled 0xA5; inPlace=1 passes dst==pred;
//     dstHash = FNV over the w x h written region at stride 16.
//   cfl_ac <case> <w> <h> <hashBefore> <sumBefore> <hashAfter> <sumAfter>
//     <firstAfter> <lastAfter>
//     svt_cfl_luma_subsampling_420_lbd_c + svt_subtract_average_c
//     (intra_prediction.c:421-443, :451-477) over luma 32x32 stride 32
//     96 + (r*11 + c*17 + 5) % 64; hashes over the (w/2 x h/2) chroma region
//     at stride 32 (FNV over int16 LE bytes); sums over the same region.
//   cfl_ac_comp <case> <bsize> <txDepth> <yMask> <hashCflTemp> <hashQ3>
//     <sumQ3> <firstQ3> <lastQ3>
//     compute_cfl_ac_components (product_coding_loop.c:3633-3676) over the
//     Section 11 recon fixture (fl_setup src/pred; yMask bit i sets eob.y[i] =
//     1 + (i*5 + ci*3) % nTu and fills rec_coeff through fl_fill_tu_coeffs;
//     hashCflTemp = FNV over the block's bwidth x bheight luma recon,
//     hashQ3/sumQ3 over the chroma_uv x bheight_uv pred_buf_q3 region).
//   cfl_cost <case> <bsize> <leaf> <alphaIdx> <signs> <checkDc> <coeffBits>
//     <fullSsdRes> <fullSsdPred> <hashScratchU> <hashScratchV>
//     <firstScratchU> <lastScratchV>
//     av1_cost_calc_cfl (product_coding_loop.c:3327-3488) with
//     component_mask=COMPONENT_CHROMA over the Section 11 fixture: src normal,
//     pred planes filled by fl_fill_pred_planes(intra), luma TX through
//     perform_dct_dct_tx (fixture leaves), compute_cfl_ac_components, then
//     av1_cost_calc_cfl with the given cfl_alpha_idx / cfl_alpha_signs
//     (check_dc=1 overrides alpha to 0 for both planes).
//   cfl_pick <case> <bsize> <leaf> <itrTh> <alphaIdx> <signs> <bestRd>
//     <nonCflBits> <nonCflDist> <hashScratchU> <hashScratchV>
//     md_cfl_rd_pick_alpha (product_coding_loop.c:3500-3631) over the same
//     fixture; bestRd is the returned RD, nonCflBits/nonCflDist the
//     av1_cost_calc_cfl(check_dc=1) pair; cfl_alpha_fac_bits /
//     intra_uv_mode_fac_bits are deterministic fixture fillers (see
//     init_cfl_rate_tables).
//   cfl_uvrate <case> <bsize> <mode> <uvMode> <angleDelta> <alphaIdx>
//     <signs> <useAccurate> <allowScreen> <paletteKind> <rate>
//     svt_aom_get_intra_uv_fast_rate (rd_cost.c:476-530).
// Reference: derive_intra_coeff_level / derive_inter_coeff_level
// (md_config_process.c:623-683).
// ===========================================================================
typedef struct McIn {
    int encMode, sliceType, temporalLayerIndex, inputResolution, pictureQp;
    int scClass5, hierarchicalLevels, transitionPresent, isHighestLayer, isRef;
    int frameType, errorResilientMode, baseQIdx, refHpPercentage, refIntraPercentage;
    int refSkipPercentage, coeffLvl, fastDecode, staticQp, encoderBitDepth;
    int resizeMode, tune, extendedCrfQindexOffset, enableDlfFlag, mfmvEnabled;
    int rcStatGenPassMode, seqQpMod, superBlockSize, tpl, enableInterintraCompound;
    int refList0CountTry, refList1CountTry, r0Gen, r0Bp, frameSuperresEnabled;
    int frameResizeEnabled, pictureSbWidth, pictureSbHeight, refL0Mfmv, refL1Mfmv;
    int segmentationEnabled, allowIntrabc;
} McIn;

static PictureControlSet       g_mcPcs;
static PictureParentControlSet g_mcPpcs;
static SequenceControlSet      g_mcScs;
static EbReferenceObject       g_mcRefL0, g_mcRefL1;
static EbObjectWrapper         g_mcRefW0, g_mcRefW1;

static McIn mcBase(void) {
    McIn x;
    x.encMode = 1;
    x.sliceType = 0;
    x.temporalLayerIndex = 2;
    x.inputResolution = 2;
    x.pictureQp = 30;
    x.scClass5 = 0;
    x.hierarchicalLevels = 3;
    x.transitionPresent = 0;
    x.isHighestLayer = 0;
    x.isRef = 1;
    x.frameType = INTER_FRAME;
    x.errorResilientMode = 0;
    x.baseQIdx = 100;
    x.refHpPercentage = 40;
    x.refIntraPercentage = 60;
    x.refSkipPercentage = 10;
    x.coeffLvl = NORMAL_LVL;
    x.fastDecode = 0;
    x.staticQp = 30;
    x.encoderBitDepth = 8;
    x.resizeMode = RESIZE_NONE;
    x.tune = TUNE_VQ;
    x.extendedCrfQindexOffset = 0;
    x.enableDlfFlag = 1;
    x.mfmvEnabled = 1;
    x.rcStatGenPassMode = 0;
    x.seqQpMod = 0;
    x.superBlockSize = 64;
    x.tpl = 0;
    x.enableInterintraCompound = 1;
    x.refList0CountTry = 2;
    x.refList1CountTry = 1;
    x.r0Gen = 0;
    x.r0Bp = 0;
    x.frameSuperresEnabled = 0;
    x.frameResizeEnabled = 0;
    x.pictureSbWidth = 1;
    x.pictureSbHeight = 1;
    x.refL0Mfmv = 0;
    x.refL1Mfmv = 0;
    x.segmentationEnabled = 0;
    x.allowIntrabc = 0;
    return x;
}

static void mc_emit(int c, const McIn* in) {
    long long row[1 + 42 + 61];
    int n = 0;
    memset(&g_mcScs, 0, sizeof(g_mcScs));
    memset(&g_mcPpcs, 0, sizeof(g_mcPpcs));
    memset(&g_mcPcs, 0, sizeof(g_mcPcs));
    memset(&g_mcRefL0, 0, sizeof(g_mcRefL0));
    memset(&g_mcRefL1, 0, sizeof(g_mcRefL1));
    g_mcScs.static_config.fast_decode = (uint8_t)in->fastDecode;
    g_mcScs.static_config.qp = (uint32_t)in->staticQp;
    g_mcScs.static_config.encoder_bit_depth = (uint8_t)in->encoderBitDepth;
    g_mcScs.static_config.resize_mode = (uint8_t)in->resizeMode;
    g_mcScs.static_config.tune = (uint8_t)in->tune;
    g_mcScs.static_config.extended_crf_qindex_offset = (uint8_t)in->extendedCrfQindexOffset;
    g_mcScs.static_config.enable_dlf_flag = (uint8_t)in->enableDlfFlag;
    g_mcScs.input_resolution = (uint8_t)in->inputResolution;
    g_mcScs.mfmv_enabled = (uint8_t)in->mfmvEnabled;
    g_mcScs.rc_stat_gen_pass_mode = (uint8_t)in->rcStatGenPassMode;
    g_mcScs.seq_qp_mod = (uint8_t)in->seqQpMod;
    g_mcScs.super_block_size = (uint32_t)in->superBlockSize;
    g_mcScs.tpl = (uint8_t)in->tpl;
    g_mcScs.seq_header.enable_interintra_compound = (uint8_t)in->enableInterintraCompound;

    g_mcPpcs.scs = &g_mcScs;
    g_mcPpcs.frm_hdr.frame_type = (uint8_t)in->frameType;
    g_mcPpcs.frm_hdr.error_resilient_mode = (uint8_t)in->errorResilientMode;
    g_mcPpcs.frm_hdr.segmentation_params.segmentation_enabled = (uint8_t)in->segmentationEnabled;
    g_mcPpcs.frm_hdr.allow_intrabc = (uint8_t)in->allowIntrabc;
    g_mcPpcs.frm_hdr.quantization_params.base_q_idx = (uint32_t)in->baseQIdx;
    g_mcPpcs.temporal_layer_index = (uint8_t)in->temporalLayerIndex;
    g_mcPpcs.input_resolution = (uint8_t)in->inputResolution;
    g_mcPpcs.sc_class5 = (uint8_t)in->scClass5;
    g_mcPpcs.hierarchical_levels = (uint8_t)in->hierarchicalLevels;
    g_mcPpcs.transition_present = (int8_t)in->transitionPresent;
    g_mcPpcs.is_highest_layer = (uint8_t)in->isHighestLayer;
    g_mcPpcs.is_ref = (uint8_t)in->isRef;
    g_mcPpcs.picture_qp = (uint8_t)in->pictureQp;
    g_mcPpcs.picture_sb_width = (uint16_t)in->pictureSbWidth;
    g_mcPpcs.picture_sb_height = (uint16_t)in->pictureSbHeight;
    g_mcPpcs.ref_list0_count_try = (uint8_t)in->refList0CountTry;
    g_mcPpcs.ref_list1_count_try = (uint8_t)in->refList1CountTry;
    g_mcPpcs.r0_gen = (uint8_t)in->r0Gen;
    g_mcPpcs.r0 = (double)in->r0Bp / 100.0;
    g_mcPpcs.frame_superres_enabled = (uint8_t)in->frameSuperresEnabled;
    g_mcPpcs.frame_resize_enabled = (uint8_t)in->frameResizeEnabled;
    g_mcPpcs.hbd_md = 0;

    g_mcRefL0.is_mfmv_used = (uint8_t)in->refL0Mfmv;
    g_mcRefL1.is_mfmv_used = (uint8_t)in->refL1Mfmv;
    g_mcRefW0.object_ptr = &g_mcRefL0;
    g_mcRefW1.object_ptr = &g_mcRefL1;
    g_mcPcs.ppcs = &g_mcPpcs;
    g_mcPcs.scs = &g_mcScs;
    g_mcPcs.slice_type = in->sliceType == 1 ? I_SLICE : B_SLICE;
    g_mcPcs.temporal_layer_index = (uint8_t)in->temporalLayerIndex;
    g_mcPcs.enc_mode = in->encMode;
    g_mcPcs.coeff_lvl = in->coeffLvl;
    g_mcPcs.ref_hp_percentage = (uint8_t)in->refHpPercentage;
    g_mcPcs.ref_intra_percentage = (uint8_t)in->refIntraPercentage;
    g_mcPcs.ref_skip_percentage = (uint8_t)in->refSkipPercentage;
    g_mcPcs.ref_pic_ptr_array[REF_LIST_0][0] = &g_mcRefW0;
    g_mcPcs.ref_pic_ptr_array[REF_LIST_1][0] = &g_mcRefW1;

    svt_aom_sig_deriv_mode_decision_config_default(&g_mcScs, &g_mcPcs);

    row[n++] = c;
    row[n++] = in->encMode;
    row[n++] = in->sliceType;
    row[n++] = in->temporalLayerIndex;
    row[n++] = in->inputResolution;
    row[n++] = in->pictureQp;
    row[n++] = in->scClass5;
    row[n++] = in->hierarchicalLevels;
    row[n++] = in->transitionPresent;
    row[n++] = in->isHighestLayer;
    row[n++] = in->isRef;
    row[n++] = in->frameType;
    row[n++] = in->errorResilientMode;
    row[n++] = in->baseQIdx;
    row[n++] = in->refHpPercentage;
    row[n++] = in->refIntraPercentage;
    row[n++] = in->refSkipPercentage;
    row[n++] = in->coeffLvl;
    row[n++] = in->fastDecode;
    row[n++] = in->staticQp;
    row[n++] = in->encoderBitDepth;
    row[n++] = in->resizeMode;
    row[n++] = in->tune;
    row[n++] = in->extendedCrfQindexOffset;
    row[n++] = in->enableDlfFlag;
    row[n++] = in->mfmvEnabled;
    row[n++] = in->rcStatGenPassMode;
    row[n++] = in->seqQpMod;
    row[n++] = in->superBlockSize;
    row[n++] = in->tpl;
    row[n++] = in->enableInterintraCompound;
    row[n++] = in->refList0CountTry;
    row[n++] = in->refList1CountTry;
    row[n++] = in->r0Gen;
    row[n++] = in->r0Bp;
    row[n++] = in->frameSuperresEnabled;
    row[n++] = in->frameResizeEnabled;
    row[n++] = in->pictureSbWidth;
    row[n++] = in->pictureSbHeight;
    row[n++] = in->refL0Mfmv;
    row[n++] = in->refL1Mfmv;
    row[n++] = in->segmentationEnabled;
    row[n++] = in->allowIntrabc;
    row[n++] = g_mcPcs.rdoq_level;
    row[n++] = g_mcPcs.coeff_shaving_level;
    row[n++] = g_mcPcs.rate_est_level;
    row[n++] = g_mcPcs.cdf_ctrl.update_mv;
    row[n++] = g_mcPcs.cdf_ctrl.update_se;
    row[n++] = g_mcPcs.cdf_ctrl.update_coef;
    row[n++] = g_mcPcs.cdf_ctrl.enabled;
    row[n++] = g_mcPcs.pic_filter_intra_level;
    row[n++] = g_mcPpcs.frm_hdr.allow_high_precision_mv;
    row[n++] = g_mcPcs.wm_level;
    row[n++] = g_mcPpcs.frm_hdr.allow_warped_motion;
    row[n++] = g_mcPpcs.frm_hdr.is_motion_mode_switchable;
    row[n++] = g_mcPpcs.pic_obmc_level;
    row[n++] = g_mcPcs.approx_inter_rate;
    row[n++] = g_mcPcs.skip_intra;
    row[n++] = g_mcPcs.intra_level;
    row[n++] = g_mcPcs.dist_based_ang_intra_level;
    row[n++] = g_mcPcs.cand_reduction_level;
    row[n++] = g_mcPcs.txt_level;
    row[n++] = g_mcPcs.tx_shortcut_level;
    row[n++] = g_mcPcs.pd0_cost_bias_weight;
    row[n++] = g_mcPcs.interpolation_search_level;
    row[n++] = g_mcPpcs.frm_hdr.interpolation_filter;
    row[n++] = g_mcPcs.chroma_level;
    row[n++] = g_mcPcs.cfl_level;
    row[n++] = g_mcPcs.new_nearest_near_comb_injection;
    row[n++] = g_mcPcs.unipred3x3_injection;
    row[n++] = g_mcPcs.bipred3x3_injection;
    row[n++] = g_mcPcs.inter_compound_mode;
    row[n++] = g_mcPcs.dist_based_ref_pruning;
    row[n++] = g_mcPcs.spatial_sse_full_loop_level;
    row[n++] = g_mcPcs.nsq_geom_level;
    row[n++] = g_mcPcs.nsq_search_level;
    row[n++] = g_mcPcs.inter_intra_level;
    row[n++] = g_mcPcs.txs_level;
    row[n++] = g_mcPpcs.frm_hdr.tx_mode;
    row[n++] = g_mcPcs.nic_level;
    row[n++] = g_mcPcs.md_sq_mv_search_level;
    row[n++] = g_mcPcs.md_nsq_mv_search_level;
    row[n++] = g_mcPcs.md_pme_level;
    row[n++] = g_mcPcs.me_subpel_level;
    row[n++] = g_mcPcs.pme_subpel_level;
    row[n++] = g_mcPcs.mds0_level;
    row[n++] = g_mcPcs.pic_disallow_4x4;
    row[n++] = g_mcPcs.pic_bypass_encdec;
    row[n++] = g_mcPcs.pic_pd0_lvl;
    row[n++] = g_mcPcs.pic_depth_removal_level;
    row[n++] = g_mcPcs.pic_block_based_depth_refinement_level;
    row[n++] = g_mcPcs.pic_lpd1_lvl;
    row[n++] = g_mcPcs.lambda_weight;
    row[n++] = g_mcPpcs.frm_hdr.use_ref_frame_mvs;
    row[n++] = g_mcPpcs.dlf_ctrls.enabled;
    row[n++] = g_mcPpcs.dlf_ctrls.sb_based_dlf;
    row[n++] = g_mcPpcs.dlf_ctrls.pick_method;
    row[n++] = g_mcPpcs.dlf_ctrls.dlf_avg;
    row[n++] = g_mcPpcs.dlf_ctrls.use_ref_avg_y;
    row[n++] = g_mcPpcs.dlf_ctrls.use_ref_avg_uv;
    row[n++] = g_mcPpcs.dlf_ctrls.early_exit_convergence;
    row[n++] = g_mcPpcs.dlf_ctrls.zero_filter_strength_lvl;
    row[n++] = g_mcPpcs.dlf_ctrls.prev_dlf_dist_th;
    row[n++] = g_mcPpcs.use_accurate_part_ctx;
    print_row("mode_cfg", row, n);
}

static void emit_mode_cfg(void) {
    McIn in;
    int c = 0;
    int m;
    static const int kModes[15] = {ENC_MR, ENC_M0, ENC_M1, ENC_M2, ENC_M3,
                                   ENC_M4, ENC_M5, ENC_M6, ENC_M7, ENC_M8,
                                   ENC_M9, ENC_M10, ENC_M11, ENC_M12, ENC_M13};
    /* cases 0..14: every enc_mode at the base inter scenario */
    for (m = 0; m < 15; ++m) {
        in = mcBase();
        in.encMode = kModes[m];
        mc_emit(c++, &in);
    }
    /* frame / layer / slice axes */
    in = mcBase();
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.temporalLayerIndex = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    in.refHpPercentage = 0;
    in.refIntraPercentage = 100;
    in.refSkipPercentage = 100;
    in.refList0CountTry = 1;
    in.refList1CountTry = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.transitionPresent = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.isHighestLayer = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.isRef = 0;
    in.refIntraPercentage = 40;
    mc_emit(c++, &in);
    in = mcBase();
    in.errorResilientMode = 1;
    mc_emit(c++, &in);
    /* resolution axes */
    in = mcBase();
    in.inputResolution = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.inputResolution = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.inputResolution = 3;
    mc_emit(c++, &in);
    in = mcBase();
    in.inputResolution = 4;
    mc_emit(c++, &in);
    in = mcBase();
    in.inputResolution = 5;
    mc_emit(c++, &in);
    in = mcBase();
    in.inputResolution = 6;
    mc_emit(c++, &in);
    /* picture_qp / lambda_weight axes (tune 0) */
    in = mcBase();
    in.pictureQp = 10;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 15;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 16;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 55;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 56;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 61;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 62;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 62;
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 63;
    in.staticQp = 63;
    in.extendedCrfQindexOffset = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 63;
    in.staticQp = 63;
    in.extendedCrfQindexOffset = 2;
    in.encMode = ENC_MR;
    mc_emit(c++, &in);
    in = mcBase();
    in.pictureQp = 63;
    in.staticQp = 63;
    in.extendedCrfQindexOffset = 4;
    mc_emit(c++, &in);
    /* tune axis */
    in = mcBase();
    in.tune = TUNE_IQ;
    in.pictureQp = 30;
    mc_emit(c++, &in);
    in = mcBase();
    in.tune = TUNE_IQ;
    in.pictureQp = 60;
    mc_emit(c++, &in);
    in = mcBase();
    in.tune = TUNE_SSIM;
    mc_emit(c++, &in);
    /* coeff_lvl axes */
    in = mcBase();
    in.coeffLvl = VLOW_LVL;
    mc_emit(c++, &in);
    in = mcBase();
    in.coeffLvl = LOW_LVL;
    mc_emit(c++, &in);
    in = mcBase();
    in.coeffLvl = HIGH_LVL;
    mc_emit(c++, &in);
    /* fast_decode axes */
    in = mcBase();
    in.fastDecode = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.fastDecode = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.fastDecode = 2;
    in.encMode = ENC_M9;
    mc_emit(c++, &in);
    in = mcBase();
    in.fastDecode = 2;
    in.encMode = ENC_M12;
    mc_emit(c++, &in);
    /* seq_qp_mod axes (obmc / nsq / txs banding) */
    in = mcBase();
    in.encMode = ENC_M2;
    in.staticQp = 40;
    in.pictureQp = 40;
    in.seqQpMod = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M2;
    in.staticQp = 44;
    in.pictureQp = 44;
    in.seqQpMod = 3;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M2;
    in.staticQp = 46;
    in.pictureQp = 46;
    in.seqQpMod = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M7;
    in.staticQp = 47;
    in.pictureQp = 47;
    in.seqQpMod = 3;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M7;
    in.staticQp = 57;
    in.pictureQp = 57;
    in.seqQpMod = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M5;
    in.staticQp = 61;
    in.pictureQp = 61;
    in.seqQpMod = 2;
    in.coeffLvl = HIGH_LVL;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M1;
    in.staticQp = 61;
    in.pictureQp = 61;
    in.seqQpMod = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M0;
    in.staticQp = 61;
    in.pictureQp = 61;
    in.seqQpMod = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M7;
    in.staticQp = 62;
    in.pictureQp = 62;
    in.seqQpMod = 1;
    in.coeffLvl = HIGH_LVL;
    mc_emit(c++, &in);
    /* mfmv axes */
    in = mcBase();
    in.mfmvEnabled = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.r0Gen = 1;
    in.r0Bp = 5;
    mc_emit(c++, &in);
    in = mcBase();
    in.r0Gen = 1;
    in.r0Bp = 40;
    in.tpl = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.r0Gen = 1;
    in.r0Bp = 8;
    in.tpl = 1;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.refL0Mfmv = 1;
    in.tpl = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.refL1Mfmv = 1;
    in.tpl = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.tpl = 1;
    in.r0Gen = 1;
    in.r0Bp = 8;
    in.temporalLayerIndex = 0;
    in.refL0Mfmv = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    in.r0Gen = 1;
    in.r0Bp = 5;
    in.tpl = 1;
    mc_emit(c++, &in);
    /* superres / resize / frame-header axes */
    in = mcBase();
    in.frameSuperresEnabled = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.frameResizeEnabled = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.baseQIdx = 150;
    in.refHpPercentage = 60;
    mc_emit(c++, &in);
    in = mcBase();
    in.baseQIdx = 200;
    in.refHpPercentage = 40;
    mc_emit(c++, &in);
    in = mcBase();
    in.baseQIdx = 128;
    in.refHpPercentage = 50;
    mc_emit(c++, &in);
    /* wm_level axes (enc_mode / hier / layer / res / qp banding) */
    in = mcBase();
    in.encMode = ENC_M2;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M3;
    in.temporalLayerIndex = 1;
    in.hierarchicalLevels = 4;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M4;
    in.temporalLayerIndex = 0;
    in.inputResolution = 3;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M4;
    in.temporalLayerIndex = 0;
    in.inputResolution = 4;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M10;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M8;
    in.hierarchicalLevels = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M5;
    in.hierarchicalLevels = 2;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M7;
    in.hierarchicalLevels = 1;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M4;
    in.temporalLayerIndex = 0;
    in.inputResolution = 3;
    in.staticQp = 56;
    in.pictureQp = 56;
    in.seqQpMod = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M3;
    in.temporalLayerIndex = 0;
    in.staticQp = 56;
    in.pictureQp = 56;
    in.seqQpMod = 2;
    mc_emit(c++, &in);
    /* depth-removal / block-based-refinement / lpd1 axes */
    in = mcBase();
    in.encMode = ENC_M5;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M5;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M5;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M5;
    in.coeffLvl = NORMAL_LVL;
    in.inputResolution = 3;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M8;
    in.coeffLvl = LOW_LVL;
    in.inputResolution = 4;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M9;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 2;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M10;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 2;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M10;
    in.coeffLvl = HIGH_LVL;
    in.inputResolution = 1;
    in.superBlockSize = 128;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M8;
    in.coeffLvl = HIGH_LVL;
    in.superBlockSize = 128;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M9;
    in.coeffLvl = HIGH_LVL;
    in.superBlockSize = 128;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M11;
    in.superBlockSize = 128;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M12;
    in.superBlockSize = 128;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M12;
    in.superBlockSize = 128;
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M7;
    in.coeffLvl = HIGH_LVL;
    in.superBlockSize = 128;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M13;
    in.superBlockSize = 128;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    /* sc_class5 axes for depth removal / refinement */
    in = mcBase();
    in.scClass5 = 1;
    in.encMode = ENC_M5;
    in.coeffLvl = HIGH_LVL;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    in.encMode = ENC_M8;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    in.encMode = ENC_M10;
    in.coeffLvl = VLOW_LVL;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    in.encMode = ENC_M3;
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    mc_emit(c++, &in);
    in = mcBase();
    in.scClass5 = 1;
    in.encMode = ENC_M4;
    in.temporalLayerIndex = 0;
    mc_emit(c++, &in);
    /* dlf axes */
    in = mcBase();
    in.enableDlfFlag = 2;
    in.encMode = ENC_M12;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 1;
    in.encMode = ENC_M8;
    in.coeffLvl = HIGH_LVL;
    in.temporalLayerIndex = 0;
    in.refSkipPercentage = 30;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 1;
    in.encMode = ENC_M10;
    in.coeffLvl = HIGH_LVL;
    in.temporalLayerIndex = 0;
    in.inputResolution = 0;
    in.refSkipPercentage = 80;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 1;
    in.encMode = ENC_M12;
    in.temporalLayerIndex = 0;
    in.refSkipPercentage = 10;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 1;
    in.encMode = ENC_M12;
    in.temporalLayerIndex = 0;
    in.fastDecode = 2;
    in.refSkipPercentage = 10;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableDlfFlag = 1;
    in.encMode = ENC_M5;
    in.isHighestLayer = 1;
    in.refSkipPercentage = 60;
    mc_emit(c++, &in);
    /* ref-list pruning / inter-intra / iic axes */
    in = mcBase();
    in.refList0CountTry = 1;
    in.refList1CountTry = 1;
    mc_emit(c++, &in);
    in = mcBase();
    in.enableInterintraCompound = 0;
    mc_emit(c++, &in);
    in = mcBase();
    in.allowIntrabc = 1;
    in.sliceType = 1;
    in.frameType = KEY_FRAME;
    mc_emit(c++, &in);
    in = mcBase();
    in.segmentationEnabled = 1;
    in.encMode = ENC_M0;
    mc_emit(c++, &in);
    in = mcBase();
    in.segmentationEnabled = 1;
    in.encMode = ENC_M5;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M9;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M10;
    mc_emit(c++, &in);
    in = mcBase();
    in.encMode = ENC_M11;
    mc_emit(c++, &in);
}

static void emit_coeff_lvl(void) {
    long long row[8];
    static const struct {
        int isIntra, normMe, picVar, qp, res, want;
    } kC[] = {
        /* inter: res 2 (480p, x1.3: th 78/157/451) */
        {0, 1000, 0, 30, 2, 0},
        {0, 2000, 0, 30, 2, 0},
        {0, 2310, 0, 30, 2, 0},
        {0, 2340, 0, 30, 2, 1},
        {0, 4000, 0, 30, 2, 1},
        {0, 4800, 0, 30, 2, 2},
        {0, 10000, 0, 30, 2, 2},
        {0, 13530, 0, 30, 2, 2},
        {0, 13560, 0, 30, 2, 3},
        /* res 0 (240p, x1.7: th 102/205/590) */
        {0, 3000, 0, 30, 0, 0},
        {0, 3100, 0, 30, 0, 1},
        {0, 6200, 0, 30, 0, 2},
        {0, 18000, 0, 30, 0, 3},
        /* res 3 (720p, x1.2: th 72/145/416) */
        {0, 3000, 0, 30, 3, 1},
        {0, 4500, 0, 30, 3, 2},
        {0, 13000, 0, 30, 3, 3},
        /* res 6 (8K, unscaled: th 60/121/347) */
        {0, 2000, 0, 30, 6, 1},
        {0, 4000, 0, 30, 6, 2},
        {0, 11000, 0, 30, 6, 3},
        /* qp 0: MAX(1, qp) = 1 */
        {0, 100, 0, 0, 2, 1},
        {0, 500, 0, 0, 6, 3},
        /* intra: res 2 (x1.3: th 32/65/195) */
        {1, 0, 900, 30, 2, 0},
        {1, 0, 1000, 30, 2, 1},
        {1, 0, 2000, 30, 2, 2},
        {1, 0, 6000, 30, 2, 3},
        /* intra res 0 (x1.7: th 42/85/255) */
        {1, 0, 900, 20, 0, 1},
        {1, 0, 2000, 20, 0, 2},
        {1, 0, 6000, 20, 0, 3},
        /* intra res 1/3 (x1.3 / x1.2) */
        {1, 0, 2000, 30, 1, 2},
        {1, 0, 6000, 30, 3, 3},
        /* intra res 4/5/6 (unscaled: th 25/50/150) */
        {1, 0, 700, 30, 4, 0},
        {1, 0, 1500, 30, 4, 2},
        {1, 0, 5000, 30, 4, 3},
        {1, 0, 700, 30, 6, 0},
        {1, 0, 4500, 30, 5, 2},
        {1, 0, 4530, 30, 5, 3},
    };
    int i;
    int n = (int)(sizeof(kC) / sizeof(kC[0]));
    for (i = 0; i < n; ++i) {
        memset(&g_mcScs, 0, sizeof(g_mcScs));
        memset(&g_mcPpcs, 0, sizeof(g_mcPpcs));
        memset(&g_mcPcs, 0, sizeof(g_mcPcs));
        g_mcScs.static_config.qp = (uint32_t)kC[i].qp;
        g_mcPpcs.scs = &g_mcScs;
        g_mcPpcs.input_resolution = (uint8_t)kC[i].res;
        g_mcPpcs.norm_me_dist = (uint64_t)kC[i].normMe;
        g_mcPpcs.pic_avg_variance = (uint16_t)kC[i].picVar;
        g_mcPcs.ppcs = &g_mcPpcs;
        g_mcPcs.scs = &g_mcScs;
        g_mcPcs.coeff_lvl = NORMAL_LVL;
        if (kC[i].isIntra) {
            derive_intra_coeff_level(&g_mcPcs);
        } else {
            derive_inter_coeff_level(&g_mcPcs);
        }
        row[0] = i;
        row[1] = kC[i].isIntra;
        row[2] = kC[i].normMe;
        row[3] = kC[i].picVar;
        row[4] = kC[i].qp;
        row[5] = kC[i].res;
        row[6] = g_mcPcs.coeff_lvl;
        row[7] = kC[i].want;
        print_row("coeff_lvl", row, 8);
    }
}

// ===========================================================================
// Section 16 (P3-8a): CFL kernels + cost/alpha.
// ===========================================================================
static uint64_t fnv_i16_region(uint64_t h, const int16_t* buf, int w, int hh, int stride) {
    int r, c;
    for (r = 0; r < hh; ++r)
        for (c = 0; c < w; ++c) {
            h ^= (uint64_t)(uint16_t)buf[r * stride + c];
            h *= 1099511628211ULL;
        }
    return h;
}
static int32_t i16_region_sum(const int16_t* buf, int w, int hh, int stride) {
    int r, c;
    int32_t sum = 0;
    for (r = 0; r < hh; ++r)
        for (c = 0; c < w; ++c) sum += buf[r * stride + c];
    return sum;
}
static void emit_cfl_alpha(void) {
    int ci = 0, js, pl, k;
    long long row[5];
    for (js = 0; js < CFL_JOINT_SIGNS; ++js)
        for (pl = 0; pl < CFL_PRED_PLANES; ++pl)
            for (k = 0; k < CFL_ALPHABET_SIZE; ++k) {
                const int idx = (pl == CFL_PRED_U) ? (k << CFL_ALPHABET_SIZE_LOG2) : k;
                row[0] = ci;
                row[1] = js;
                row[2] = pl;
                row[3] = idx;
                row[4] = cfl_idx_to_alpha(idx, js, (CflPredType)pl);
                print_row("cfl_alpha", row, 5);
                ++ci;
            }
}
static void emit_cfl_predict(void) {
    static const int kW[] = {4, 8, 16, 8, 4, 16, 8, 16, 4};
    static const int kH[] = {4, 8, 16, 4, 8, 8, 16, 4, 16};
    static const int kA[] = {-16, -9, -1, 0, 1, 5, 16};
    uint8_t pred[16 * 16], dst[16 * 16];
    int16_t q3[CFL_BUF_SQUARE];
    int ci = 0, si, ai, kind, r, c;
    long long row[10];
    for (r = 0; r < 32; ++r)
        for (c = 0; c < 32; ++c) q3[r * CFL_BUF_LINE + c] = (int16_t)((((r * 7 + c * 13 + 5) % 31) - 15) * 48);
    for (si = 0; si < 9; ++si)
        for (ai = 0; ai < 7; ++ai)
            for (kind = 0; kind < 2; ++kind) {
                const int w = kW[si], h = kH[si];
                for (r = 0; r < 16; ++r)
                    for (c = 0; c < 16; ++c) {
                        pred[r * 16 + c] = (uint8_t)(90 + ((r * 5 + c * 9 + 3) % 60));
                        dst[r * 16 + c] = 0xA5;
                    }
                if (kind)
                    svt_cfl_predict_lbd_c(q3, pred, 16, pred, 16, kA[ai], 8, w, h);
                else
                    svt_cfl_predict_lbd_c(q3, pred, 16, dst, 16, kA[ai], 8, w, h);
                row[0] = ci;
                row[1] = w;
                row[2] = h;
                row[3] = kA[ai];
                row[4] = kind;
                row[5] = (kind ? pred : dst)[0];
                row[6] = (kind ? pred : dst)[w - 1];
                row[7] = (kind ? pred : dst)[(h - 1) * 16];
                row[8] = (kind ? pred : dst)[(h - 1) * 16 + w - 1];
                row[9] = (long long)fl_digest_plane(kind ? pred : dst, w, h, 16);
                print_row("cfl_predict", row, 10);
                ++ci;
            }
}
static void emit_cfl_ac(void) {
    static const int kW[] = {8, 16, 8, 16, 32, 32, 16};
    static const int kH[] = {8, 8, 16, 16, 32, 16, 32};
    uint8_t luma[32 * 32];
    int16_t buf[CFL_BUF_SQUARE];
    int si, r, c;
    long long row[9];
    for (r = 0; r < 32; ++r)
        for (c = 0; c < 32; ++c) luma[r * 32 + c] = (uint8_t)(96 + ((r * 11 + c * 17 + 5) % 64));
    for (si = 0; si < 7; ++si) {
        const int w = kW[si], h = kH[si], cw = w >> 1, ch = h >> 1;
        int32_t sum_b, sum_a;
        uint64_t hb, ha;
        memset(buf, 0x5A, sizeof(buf));
        svt_cfl_luma_subsampling_420_lbd_c(luma, 32, buf, w, h);
        hb = fnv_i16_region(14695981039346656037ULL, buf, cw, ch, CFL_BUF_LINE);
        sum_b = i16_region_sum(buf, cw, ch, CFL_BUF_LINE);
        svt_subtract_average_c(buf, cw, ch, (cw * ch) >> 1, svt_log2f(cw) + svt_log2f(ch));
        ha = fnv_i16_region(14695981039346656037ULL, buf, cw, ch, CFL_BUF_LINE);
        sum_a = i16_region_sum(buf, cw, ch, CFL_BUF_LINE);
        row[0] = si;
        row[1] = w;
        row[2] = h;
        row[3] = (long long)hb;
        row[4] = (long long)sum_b;
        row[5] = (long long)ha;
        row[6] = (long long)sum_a;
        row[7] = buf[0];
        row[8] = buf[(ch - 1) * CFL_BUF_LINE + cw - 1];
        print_row("cfl_ac", row, 9);
    }
}

// Prepare the Section 11 recon fixture for a 32x32/64x64 block: luma rec_coeff
// + eob from the mask, so compute_cfl_ac_components' inverse transform runs a
// real (fixture-leaf) luma recon into ctx->cfl_temp_luma_recon.
static void fl_prep_luma_tx(int bsize, int txDepth, unsigned mask, int caseId) {
    const int tu_count = tx_blocks_per_depth[bsize][txDepth];
    const TxSize tx_size = tx_depth_to_tx_size[txDepth][bsize];
    const int tw = tx_size_wide[tx_size], th = tx_size_high[tx_size];
    const int n_tu = tw * th;
    int32_t* rc = (int32_t*)flRecCoeffYB;
    int i, k;
    fl_setup(bsize, 0, 0, DC_PRED);
    fl.cand.block_mi.tx_depth = (uint8_t)txDepth;
    fl.cand.block_mi.mode = DC_PRED;
    for (k = 0; k < MAX_TXB_COUNT; ++k) fl.cand.transform_type[k] = DCT_DCT;
    fl.ctx.has_uv = 1;
    fl.ctx.mds_do_chroma = 1;
    fl.ctx.md_stage = MD_STAGE_3;
    fl.ctx.cfl_ctrls.enabled = 1;
    fl.ctx.cfl_ctrls.itr_th = 0;
    fl.ctx.cfl_ctrls.cplx_th = 0;
    fl.ctx.mds_do_spatial_sse = 0;
    fl_fill_src_normal();
    fl_fill_pred_planes(&fl.ctx, &fl.bf, 0, 0);
    fl.bf.y_has_coeff = (uint16_t)(mask & 0xFFFF);
    for (i = 0; i < tu_count; ++i) {
        const int off = i * n_tu;
        if ((mask >> i) & 1u) {
            const int eob = 1 + ((i * 5 + caseId * 3) % n_tu);
            fl.bf.eob.y[i] = (uint16_t)eob;
            fl_fill_tu_coeffs(rc, off, tx_size, i, caseId, eob);
        } else {
            fl.bf.eob.y[i] = 0;
            fl_fill_tu_coeffs(rc, off, tx_size, i, caseId, 0);
        }
    }
}

static void emit_cfl_ac_comp(void) {
    static const struct {
        int bsize, txDepth;
        unsigned mask;
    } kCases[] = {
        {BLOCK_32X32, 1, 0x000F},
        {BLOCK_32X32, 1, 0x0005},
        {BLOCK_32X32, 1, 0x0000},
        {BLOCK_32X32, 0, 0x0001},
        {BLOCK_64X64, 2, 0x0001},
        {BLOCK_64X64, 2, 0x0005},
        {BLOCK_64X64, 0, 0x0001},
    };
    int ci;
    long long row[9];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        fl_prep_luma_tx(kCases[ci].bsize, kCases[ci].txDepth, kCases[ci].mask, ci);
        const int bw = fl.geom.bwidth, bh = fl.geom.bheight;
        const int cw = fl.geom.bwidth_uv, ch = fl.geom.bheight_uv;
        memset(flCflQ3, 0x5A, sizeof(flCflQ3));
        compute_cfl_ac_components(&fl.pcs, &fl.ctx, &fl.bf);
        row[0] = ci;
        row[1] = kCases[ci].bsize;
        row[2] = kCases[ci].txDepth;
        row[3] = (long long)(kCases[ci].mask & 0xFFFF);
        row[4] = (long long)fl_digest_plane(flCflTemp, bw, bh, fl.y_stride);
        row[5] = (long long)fnv_i16_region(14695981039346656037ULL, flCflQ3, cw, ch, CFL_BUF_LINE);
        row[6] = i16_region_sum(flCflQ3, cw, ch, CFL_BUF_LINE);
        row[7] = flCflQ3[0];
        row[8] = flCflQ3[(ch - 1) * CFL_BUF_LINE + cw - 1];
        print_row("cfl_ac_comp", row, 9);
    }
}

// The Section 16 cost/alpha fixture: a 32x32 DC block in one 32x32 leaf of the
// 2x2 grid (leaf 0..3), src normal, intra pred plane fill, luma TX through
// perform_dct_dct_tx (fixture leaves), then compute_cfl_ac_components.
static void fl_cfl_cost_setup(int leaf, int itrTh) {
    const int bx = (leaf & 1) * 32;
    const int by = (leaf >> 1) * 32;
    fill_cfl_rate_families(&g_flMe);
    fl_setup(BLOCK_32X32, bx, by, DC_PRED);
    fl.ctx.has_uv = 1;
    fl.ctx.mds_do_chroma = 1;
    fl.ctx.md_stage = MD_STAGE_3;
    fl.ctx.mds_do_spatial_sse = 0;
    fl.ctx.cfl_ctrls.enabled = 1;
    fl.ctx.cfl_ctrls.itr_th = (uint8_t)itrTh;
    fl.ctx.cfl_ctrls.cplx_th = 0;
    memset(flCflQ3, 0x5A, sizeof(flCflQ3));
    memset(flScratchU, 0xA5, sizeof(flScratchU));
    memset(flScratchV, 0xA5, sizeof(flScratchV));
    fl_fill_src_normal();
    fl_fill_pred_planes(&fl.ctx, &fl.bf, 0, 0);
    {
        uint64_t yb = 0;
        uint64_t yd[DIST_TOTAL][DIST_CALC_TOTAL];
        memset(yd, 0, sizeof(yd));
        perform_dct_dct_tx(&fl.pcs, &fl.ctx, &fl.bf, 0, 100, &yb, yd);
    }
    compute_cfl_ac_components(&fl.pcs, &fl.ctx, &fl.bf);
}

static void emit_cfl_cost(void) {
    static const struct {
        int leaf, signs, idx, checkDc;
    } kCases[] = {
        {0, 0, 0x00, 0}, {0, 1, 0x00, 0}, {0, 2, 0x00, 0}, {0, 3, 0x00, 0}, {0, 4, 0x00, 0},
        {0, 5, 0x00, 0}, {0, 6, 0x00, 0}, {0, 7, 0x00, 0}, {0, 7, 0x11, 0}, {0, 7, 0x22, 0},
        {0, 7, 0x33, 0}, {0, 7, 0x44, 0}, {0, 7, 0x55, 0}, {0, 7, 0x66, 0}, {0, 7, 0x77, 0},
        {0, 7, 0x88, 0}, {0, 7, 0x99, 0}, {0, 7, 0xAA, 0}, {0, 7, 0xBB, 0}, {0, 7, 0xCC, 0},
        {0, 7, 0xDD, 0}, {0, 7, 0xEE, 0}, {0, 7, 0xFF, 0}, {0, 4, 0x53, 0}, {0, 3, 0x4C, 0},
        {0, 2, 0x07, 0}, {0, 5, 0x80, 0}, {0, 1, 0xF1, 0}, {0, 7, 0xFF, 1}, {0, 4, 0x53, 1},
        {1, 7, 0x33, 0}, {2, 4, 0x53, 0}, {3, 3, 0x4C, 0},
    };
    int ci;
    long long row[13];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        uint64_t fd[DIST_TOTAL][DIST_CALC_TOTAL];
        uint64_t coeff_bits = 0;
        fl_cfl_cost_setup(kCases[ci].leaf, 0);
        fl.cand.block_mi.cfl_alpha_idx = (uint8_t)kCases[ci].idx;
        fl.cand.block_mi.cfl_alpha_signs = (uint8_t)kCases[ci].signs;
        memset(fd, 0, sizeof(fd));
        av1_cost_calc_cfl(&fl.pcs, &fl.bf, &fl.ctx, COMPONENT_CHROMA, &fl.src, 0, 0, fd, &coeff_bits,
                          (bool)kCases[ci].checkDc);
        row[0] = ci;
        row[1] = BLOCK_32X32;
        row[2] = kCases[ci].leaf;
        row[3] = kCases[ci].idx;
        row[4] = kCases[ci].signs;
        row[5] = kCases[ci].checkDc;
        row[6] = (long long)coeff_bits;
        row[7] = (long long)fd[DIST_SSD][DIST_CALC_RESIDUAL];
        row[8] = (long long)fd[DIST_SSD][DIST_CALC_PREDICTION];
        row[9] = (long long)fl_digest_plane(flScratchU, fl.geom.bwidth_uv, fl.geom.bheight_uv, 32);
        row[10] = (long long)fl_digest_plane(flScratchV, fl.geom.bwidth_uv, fl.geom.bheight_uv, 32);
        row[11] = flScratchU[0];
        row[12] = flScratchV[(fl.geom.bheight_uv - 1) * 32 + fl.geom.bwidth_uv - 1];
        print_row("cfl_cost", row, 13);
    }
}

static void emit_cfl_pick(void) {
    static const struct {
        int leaf, itrTh;
    } kCases[] = {{0, 1}, {1, 1}, {2, 1}, {3, 1}, {0, 2}, {1, 2}};
    int ci;
    long long row[11];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        uint8_t alpha_idx = 0, signs = 0;
        uint64_t best_rd;
        uint64_t fd[DIST_TOTAL][DIST_CALC_TOTAL];
        uint64_t non_bits = 0;
        fl_cfl_cost_setup(kCases[ci].leaf, kCases[ci].itrTh);
        best_rd = md_cfl_rd_pick_alpha(&fl.pcs, &fl.bf, &fl.ctx, &fl.src, 0, 0, &alpha_idx, &signs);
        fl.cand.block_mi.cfl_alpha_idx = 0;
        fl.cand.block_mi.cfl_alpha_signs = 0;
        memset(fd, 0, sizeof(fd));
        av1_cost_calc_cfl(&fl.pcs, &fl.bf, &fl.ctx, COMPONENT_CHROMA, &fl.src, 0, 0, fd, &non_bits, 1);
        row[0] = ci;
        row[1] = BLOCK_32X32;
        row[2] = kCases[ci].leaf;
        row[3] = kCases[ci].itrTh;
        row[4] = alpha_idx;
        row[5] = signs;
        row[6] = (long long)best_rd;
        row[7] = (long long)non_bits;
        row[8] = (long long)fd[DIST_SSD][DIST_CALC_RESIDUAL];
        row[9] = (long long)fl_digest_plane(flScratchU, fl.geom.bwidth_uv, fl.geom.bheight_uv, 32);
        row[10] = (long long)fl_digest_plane(flScratchV, fl.geom.bwidth_uv, fl.geom.bheight_uv, 32);
        print_row("cfl_pick", row, 11);
    }
}

static void emit_cfl_uvrate(void) {
    static const struct {
        int bsize, mode, uvMode, angleDelta, alphaIdx, signs, useAccurate, allowScreen, palKind;
    } kCases[] = {
        {BLOCK_32X32, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 1, 0, 0},
        {BLOCK_32X32, V_PRED, UV_V_PRED, 0, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, V_PRED, UV_V_PRED, 2, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, V_PRED, UV_V_PRED, -3, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, V_PRED, UV_H_PRED, 1, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, H_PRED, UV_D45_PRED, -1, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, SMOOTH_PRED, UV_SMOOTH_PRED, 0, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_CFL_PRED, 0, 0x00, 0, 0, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_CFL_PRED, 0, 0x12, 3, 0, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_CFL_PRED, 0, 0x00, 4, 1, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_CFL_PRED, 0, 0x12, 3, 1, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_CFL_PRED, 0, 0xFF, 7, 1, 0, 0},
        {BLOCK_32X32, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 1, 1},
        {BLOCK_32X32, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 1, 2},
        {BLOCK_32X32, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 0, 1},
        {BLOCK_64X64, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 1, 1},
        {BLOCK_4X4, DC_PRED, UV_DC_PRED, 0, 0x00, 0, 0, 1, 1},
        {BLOCK_8X8, V_PRED, UV_V_PRED, 0, 0x00, 0, 0, 0, 0},
        {BLOCK_16X16, H_PRED, UV_H_PRED, 2, 0x00, 0, 0, 0, 0},
    };
    static PaletteInfo pal;
    int ci;
    long long row[11];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        uint64_t rate;
        reset_ctx();
        g_ppcs.frm_hdr.allow_screen_content_tools = (uint8_t)kCases[ci].allowScreen;
        g_ppcs.slice_type = 0;
        g_geom.bsize = (BlockSize)kCases[ci].bsize;
        g_geom.bwidth = (uint8_t)block_size_wide[kCases[ci].bsize];
        g_geom.bheight = (uint8_t)block_size_high[kCases[ci].bsize];
        g_geom.bwidth_uv = (uint8_t)(g_geom.bwidth >> 1);
        g_geom.bheight_uv = (uint8_t)(g_geom.bheight >> 1);
        g_ctx.has_uv = 1;
        g_ctx.blk_geom = &g_geom;
        g_ctx.blk_org_x = 0;
        g_ctx.blk_org_y = 0;
        g_cand.block_mi.mode = (PredictionMode)kCases[ci].mode;
        g_cand.block_mi.uv_mode = (uint8_t)kCases[ci].uvMode;
        g_cand.block_mi.angle_delta[PLANE_TYPE_UV] = (int8_t)kCases[ci].angleDelta;
        g_cand.block_mi.cfl_alpha_idx = (uint8_t)kCases[ci].alphaIdx;
        g_cand.block_mi.cfl_alpha_signs = (uint8_t)kCases[ci].signs;
        g_cand.block_mi.use_intrabc = 0;
        g_cand.palette_info = NULL;
        g_cand.palette_size[0] = 0;
        g_cand.palette_size[1] = 0;
        if (kCases[ci].palKind) {
            g_cand.palette_info = &pal;
            g_cand.palette_size[0] = 1;
            g_cand.palette_size[1] = (kCases[ci].palKind == 2) ? 1 : 0;
        }
        rate = svt_aom_get_intra_uv_fast_rate(&g_pcs, &g_ctx, &g_bf, (bool)kCases[ci].useAccurate);
        row[0] = ci;
        row[1] = kCases[ci].bsize;
        row[2] = kCases[ci].mode;
        row[3] = kCases[ci].uvMode;
        row[4] = kCases[ci].angleDelta;
        row[5] = kCases[ci].alphaIdx;
        row[6] = kCases[ci].signs;
        row[7] = kCases[ci].useAccurate;
        row[8] = kCases[ci].allowScreen;
        row[9] = kCases[ci].palKind;
        row[10] = (long long)rate;
        print_row("cfl_uvrate", row, 11);
    }
}

// ===========================================================================
// Section 17 (P3-9a): partition search foundations.
//
// Three tags appended after Section 16:
//   part_ctx   x10: product_coding_loop.c:10638-10650 update_part_neighs over
//                  a fixture leaf_partition_na ring (index = mi_row / mi_col
//                  for the 4-px PU granularity), covering valid contexts
//                  0..5 and INVALID_NEIGHBOR_DATA (0xFF) on the left, the
//                  top, and both sides;
//   part_rate  x47: rd_cost.c:1822-1867 svt_aom_partition_rate_cost over the
//                  deterministic fixture partition rate families: every
//                  bsize 8x8..128x128 x every (left,above) context-bit pair
//                  (with the other context bits set, pinning `(ctx >> bsl)
//                  & 1`) x p cycling 0..9; the bottom / right / both-out
//                  boundary arms (vert_alike / horz_alike / the 128x128
//                  variants, p==PARTITION_SPLIT and not); and the <8x8 zero
//                  arm (4x4, 4x8, 8x4);
//   part_depth x34: product_coding_loop.c:10788-10933 test_depth over a
//                  deterministic child-cost fixture: cost = enc_base +
//                  enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11 +
//                  seed*13) % 11) written by the md_encode_block fixture hook.
//                  The other walls (sig_deriv trio, init_block_data's
//                  partition-observable subset, get_skip_processing_nsq_block,
//                  faster_md_settings_nsq, update_redundant,
//                  md_update_all_neighbour_arrays,
//                  svt_aom_copy_neighbour_arrays) are record-only fixture
//                  hooks in p3rd_shims.h; their call order/args are pinned by
//                  the FNV call digest and counters. Rows cover: shape-set
//                  accumulation (SQ / NSQ / H4,V4), parent-rdc early exit,
//                  strict-< parent retention on equal cost, mid-shape break,
//                  bottom / right / corner bounds (incl. the shape_block_cnt
//                  decrement and the H4/V4 quarter_step tests), 128x128
//                  ns_blk_offset_128_md, params_status reset arm selection
//                  (default / allintra / rtc), the 8-bit vs 10-bit-at-MDS3
//                  lambda fold via svt_aom_do_md_recon (full_loop.c:2544),
//                  the redundant_blk/update_redundant encode gate, and the
//                  copy_neigh_arrays / copied_neigh_arrays gating.
//
// The child-cost and partition-rate fixtures are deterministic (named
// deviation): the real default-CDF-derived partition rate family is pinned
// by the l16 rate_est / P3-7a tests and wired by P3-10; the real NSQ skip
// family is pinned by the A4D S2 tests and wired by P3-9b.
// ===========================================================================

static SequenceControlSet g_partScs;
static Av1Common          g_partCm;
static BlkStruct          g_partBlks[48];
static bool               g_partTested[PART_S][4];
static PC_TREE            g_partTree;
static MdScan             g_partMds;
static NeighborArrayUnit  g_partNa;
static uint8_t            g_partLeftArr[64], g_partTopArr[64];

// Fixture state for the part_depth rows.
static uint64_t g_partEncBase, g_partEncStep;
static int64_t  g_partDepthBias;  // P3-9b: signed per-depth cost bias (0 for Section 17)
static uint32_t g_partSeed;
static int      g_partRedundantRet;
static int      g_partCounters[8];  // init, encode, skip, faster, redundant, update, copy, sig
static int      g_partSigArm;
static uint64_t g_partCallDigest, g_partEncodeDigest;

BlockGeom p3rd_part_geom;
BlockGeom p3rd_part_node_geom[21];  // P3-9b: per-node geoms for the flat tree

static uint64_t part_fnv_value(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}
static void part_fnv_rec(uint64_t* h, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    *h ^= a; *h *= 1099511628211ULL;
    *h ^= b; *h *= 1099511628211ULL;
    *h ^= c; *h *= 1099511628211ULL;
    *h ^= d; *h *= 1099511628211ULL;
    *h ^= e; *h *= 1099511628211ULL;
    *h ^= f; *h *= 1099511628211ULL;
}

void p3rd_part_reset_params(int arm) {
    g_partSigArm = arm;
    g_partCounters[7]++;
    part_fnv_rec(&g_partCallDigest, 1, (uint64_t)arm, 0, 0, 0, 0);
}
void p3rd_part_init_block(int mi_row, int mi_col, int shape, int blk_idx_mds) {
    g_partCounters[0]++;
    part_fnv_rec(&g_partCallDigest, 2, (uint64_t)mi_row, (uint64_t)mi_col, (uint64_t)shape,
                 (uint64_t)blk_idx_mds, 0);
}
int p3rd_part_skip_nsq(int shape, int nsi) {
    g_partCounters[2]++;
    part_fnv_rec(&g_partCallDigest, 3, (uint64_t)shape, (uint64_t)nsi, 0, 0, 0);
    return 0;
}
void p3rd_part_faster_nsq(int is_child) {
    g_partCounters[3]++;
    part_fnv_rec(&g_partCallDigest, 4, (uint64_t)is_child, 0, 0, 0, 0);
}
int p3rd_part_update_redundant(int nsi) {
    g_partCounters[4]++;
    part_fnv_rec(&g_partCallDigest, 5, (uint64_t)nsi, (uint64_t)g_partRedundantRet, 0, 0, 0);
    return g_partRedundantRet;
}
void p3rd_part_encode_block(ModeDecisionContext* ctx, int blk_idx, int shape, int mi_row, int mi_col,
                            int node_mds_idx) {
    const int      node  = node_mds_idx / 32;
    const int      depth = node == 0 ? 0 : (node <= 4 ? 1 : 2);
    const int64_t  h     = (int64_t)blk_idx * 3 + shape * 5 + mi_row * 7 + mi_col * 11 + (int64_t)g_partSeed * 13;
    int64_t        cost  = (int64_t)g_partEncBase + (int64_t)g_partEncStep * (h % 11) + g_partDepthBias * depth;
    if (cost < 0) cost = 0;
    if (ctx->blk_ptr) {
        ctx->blk_ptr->cost = (uint64_t)cost;
        ctx->blk_ptr->total_rate = (uint64_t)((blk_idx * 7 + shape * 3 + (int)g_partSeed * 5) % 1000);
        ctx->blk_ptr->full_dist = (uint64_t)((blk_idx * 11 + shape * 5 + (int)g_partSeed * 3) % 5000);
        ctx->blk_ptr->block_mi.mode = (PredictionMode)((blk_idx + shape + (int)g_partSeed) % 13);
        ctx->blk_ptr->block_has_coeff = (uint8_t)((blk_idx + shape) & 1);
        ctx->blk_ptr->cnt_nz_coeff = (uint16_t)((blk_idx * 5 + shape * 7 + 13) & 0xFF);
    }
    g_partCounters[1]++;
    part_fnv_rec(&g_partEncodeDigest, (uint64_t)blk_idx, (uint64_t)shape, (uint64_t)mi_row, (uint64_t)mi_col,
                 (uint64_t)cost, 0);
    part_fnv_rec(&g_partCallDigest, 6, (uint64_t)blk_idx, (uint64_t)shape, (uint64_t)mi_row, (uint64_t)mi_col,
                 (uint64_t)cost);
}
void p3rd_part_update_neigh(int shape, int nsi) {
    g_partCounters[5]++;
    part_fnv_rec(&g_partCallDigest, 7, (uint64_t)shape, (uint64_t)nsi, 0, 0, 0);
}
void p3rd_part_copy_neigh(int src_idx, int dst_idx, int bsize, int mi_row, int mi_col) {
    g_partCounters[6]++;
    part_fnv_rec(&g_partCallDigest, 8, (uint64_t)src_idx, (uint64_t)dst_idx, (uint64_t)bsize, (uint64_t)mi_row,
                 (uint64_t)mi_col);
}

static void emit_part_ctx(void) {
    static const struct {
        int miRow, miCol, leftByte, topByte;
    } kCases[] = {
        {3, 5, 3, 1},
        {0, 0, 0, 0},
        {7, 9, INVALID_NEIGHBOR_DATA, 2},
        {6, 4, 4, INVALID_NEIGHBOR_DATA},
        {8, 11, INVALID_NEIGHBOR_DATA, INVALID_NEIGHBOR_DATA},
        {1, 2, 1, 4},
        {15, 31, 4, 4},
        {2, 14, 5, 5},
        {12, 6, 0, 3},
        {10, 20, 2, 0},
    };
    int ci, i;
    long long row[7];
    g_ctx.leaf_partition_na = &g_partNa;
    g_partNa.left_array = g_partLeftArr;
    g_partNa.top_array = g_partTopArr;
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        for (i = 0; i < 64; ++i) {
            g_partLeftArr[i] = (uint8_t)(i & 0x3F);
            g_partTopArr[i] = (uint8_t)((i * 3 + 1) & 0x3F);
        }
        g_partLeftArr[kCases[ci].miRow] = (uint8_t)kCases[ci].leftByte;
        g_partTopArr[kCases[ci].miCol] = (uint8_t)kCases[ci].topByte;
        g_partTree.left_part_ctx = 0x55;
        g_partTree.above_part_ctx = 0x55;
        update_part_neighs(&g_ctx, &g_partTree, kCases[ci].miRow, kCases[ci].miCol);
        row[0] = ci;
        row[1] = kCases[ci].miRow;
        row[2] = kCases[ci].miCol;
        row[3] = kCases[ci].leftByte;
        row[4] = kCases[ci].topByte;
        row[5] = (long long)(int)g_partTree.left_part_ctx;
        row[6] = (long long)(int)g_partTree.above_part_ctx;
        print_row("part_ctx", row, 7);
    }
}

static void emit_part_rate(void) {
    static const int kSq[5] = {BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64, BLOCK_128X128};
    static const int kSmall[3] = {BLOCK_4X4, BLOCK_4X8, BLOCK_8X4};
    int ci = 0, bsl, lb, ab, p, i;
    long long row[10];
    g_ppcs.av1_cm = &g_partCm;
    g_ctx.md_rate_est_ctx = &g_me;
    // in-bounds: every bsize x every (left,above) context bit (the other
    // context bits are set opposite so the bsl shift+mask is pinned).
    for (bsl = 0; bsl < 5; ++bsl) {
        const int bsize = kSq[bsl];
        const int dim = (bsize == BLOCK_128X128) ? 128 : 64;
        g_partCm.mi_rows = dim;
        g_partCm.mi_cols = dim;
        for (lb = 0; lb < 2; ++lb) {
            for (ab = 0; ab < 2; ++ab) {
                const int left = (int)((0x1F & ~(1 << bsl)) | (lb << bsl));
                const int above = (int)((0x1F & ~(1 << bsl)) | (ab << bsl));
                int64_t rate;
                p = (bsl * 4 + lb * 2 + ab) % 10;
                rate = svt_aom_partition_rate_cost(&g_ppcs, (BlockSize)bsize, 0, 0, &g_me, (PartitionType)p,
                                                   (PartitionContextType)left, (PartitionContextType)above);
                row[0] = ci++;
                row[1] = bsize;
                row[2] = 0;
                row[3] = 0;
                row[4] = dim;
                row[5] = dim;
                row[6] = left;
                row[7] = above;
                row[8] = p;
                row[9] = (long long)rate;
                print_row("part_rate", row, 10);
            }
        }
    }
    // boundary arms: bottom (has_rows=0), right (has_cols=0), both-out.
    for (i = 0; i < 4; ++i) {
        const int bsize = kSq[i + 1];  // 16x16, 32x32, 64x64, 128x128
        const int hbs = mi_size_wide[bsize] >> 1;
        int arm, pp;
        for (arm = 0; arm < 3; ++arm) {
            int mi_row, mi_col, mi_rows, mi_cols;
            if (arm == 0) {  // bottom: !has_rows && has_cols
                mi_rows = hbs + 4;
                mi_cols = (bsize == BLOCK_128X128) ? 128 : 64;
                mi_row = mi_rows - 2;
                mi_col = 0;
            } else if (arm == 1) {  // right: has_rows && !has_cols
                mi_rows = (bsize == BLOCK_128X128) ? 128 : 64;
                mi_cols = hbs + 4;
                mi_row = 0;
                mi_col = mi_cols - 2;
            } else {  // both out
                mi_rows = hbs + 4;
                mi_cols = hbs + 4;
                mi_row = mi_rows - 1;
                mi_col = mi_cols - 1;
            }
            g_partCm.mi_rows = mi_rows;
            g_partCm.mi_cols = mi_cols;
            for (pp = 0; pp < 2; ++pp) {
                const int part = pp == 0 ? 0 : PARTITION_SPLIT;
                const int left = (arm == 1) ? 0x1F : ((i & 1) ? 0x1F : 0);
                const int above = (arm == 0) ? 0x1F : ((i & 1) ? 0 : 0x1F);
                int64_t rate = svt_aom_partition_rate_cost(&g_ppcs, (BlockSize)bsize, mi_row, mi_col, &g_me,
                                                           (PartitionType)part, (PartitionContextType)left,
                                                           (PartitionContextType)above);
                row[0] = ci++;
                row[1] = bsize;
                row[2] = mi_row;
                row[3] = mi_col;
                row[4] = mi_rows;
                row[5] = mi_cols;
                row[6] = left;
                row[7] = above;
                row[8] = part;
                row[9] = (long long)rate;
                print_row("part_rate", row, 10);
            }
        }
    }
    // small blocks: bsize < BLOCK_8X8 -> 0.
    g_partCm.mi_rows = 64;
    g_partCm.mi_cols = 64;
    for (i = 0; i < 3; ++i) {
        int64_t rate = svt_aom_partition_rate_cost(&g_ppcs, (BlockSize)kSmall[i], 0, 0, &g_me, PARTITION_SPLIT, 0, 0);
        row[0] = ci++;
        row[1] = kSmall[i];
        row[2] = 0;
        row[3] = 0;
        row[4] = 64;
        row[5] = 64;
        row[6] = 0;
        row[7] = 0;
        row[8] = PARTITION_SPLIT;
        row[9] = (long long)rate;
        print_row("part_rate", row, 10);
    }
}

struct PartDepthCase {
    int      bsize, mi_row, mi_col, mi_rows, mi_cols;
    int      mds_idx, tot_shapes, shapes[8];
    int      is_child, split_flag;
    uint32_t lam8, lam10;
    int      hbd_md, bit_depth, bypass, pd_pass, params_status, allintra, rtc, slice_type;
    int      parent_valid, parent_part;
    long long parent_cost;
    int      left_ctx, above_ctx;
    int      redundant_blk, copied_neigh;
    uint32_t seed;
    long long enc_base, enc_step;
    int      redundant_ret;
    int      mdrecon_flags;
};

static void emit_part_depth(void) {
    static const struct PartDepthCase kCases[] = {
        // 0
        {BLOCK_64X64, 0, 0, 64, 64, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 5, 5, 0, 0, 1, 1000, 100, 0, 0},
        // 1
        {BLOCK_64X64, 0, 16, 64, 64, 0, 4, {PART_HA, PART_HB, PART_VA, PART_VB, 0, 0, 0, 0},
         0, 0, 3000, 3000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 3, 1, 0, 0, 2, 500, 37, 0, 0},
        // 2
        {BLOCK_64X64, 0, 0, 64, 64, 0, 5, {PART_N, PART_H, PART_V, PART_H4, PART_V4, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 3, 1000, 0, 0, 0},
        // 3
        {BLOCK_32X32, 0, 0, 32, 32, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         1, 1, 100, 2, 0, 0, 0, 4, 1000, 100, 0, 0},
        // 4
        {BLOCK_32X32, 0, 0, 32, 32, 0, 4, {PART_N, PART_H, PART_HA, PART_V, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         1, 0, 900000, 3, 2, 0, 0, 5, 1000, 100, 0, 0},
        // 5
        {BLOCK_64X64, 16, 0, 24, 64, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 2, 0, 0, 6, 1000, 100, 0, 0},
        // 6
        {BLOCK_64X64, 0, 16, 64, 24, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 2, 0, 0, 0, 7, 1000, 100, 0, 0},
        // 7
        {BLOCK_64X64, 16, 16, 24, 24, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 8, 1000, 100, 0, 0},
        // 8
        {BLOCK_64X64, 32, 0, 44, 64, 0, 2, {PART_H4, PART_V4, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 9, 1000, 100, 0, 0},
        // 9
        {BLOCK_64X64, 0, 32, 64, 44, 0, 2, {PART_H4, PART_V4, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 10, 1000, 100, 0, 0},
        // 10
        {BLOCK_128X128, 0, 0, 128, 128, 2, 5, {PART_N, PART_HA, PART_HB, PART_VA, PART_VB, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 11, 700, 53, 0, 0},
        // 11
        {BLOCK_128X128, 96, 0, 100, 128, 0, 3, {PART_N, PART_H, PART_V, 0, 0, 0, 0, 0},
         0, 1, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 12, 800, 41, 0, 0},
        // 12
        {BLOCK_64X64, 0, 0, 64, 64, 0, 1, {PART_N, 0, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 1, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 13, 1000, 100, 0, 0},
        // 13
        {BLOCK_64X64, 0, 0, 64, 64, 0, 1, {PART_N, 0, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 1, 1, 0, 1,
         0, 0, 0, 0, 0, 0, 0, 14, 1000, 100, 0, 0},
        // 14
        {BLOCK_64X64, 0, 0, 64, 64, 0, 1, {PART_N, 0, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 1, 0, 1, 0,
         0, 0, 0, 0, 0, 0, 0, 15, 1000, 100, 0, 0},
        // 15
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 1, 1, 0,
         0, 0, 0, 0, 0, 0, 0, 16, 1000, 100, 0, 0},
        // 16
        {BLOCK_64X64, 0, 0, 64, 64, 0, 3, {PART_N, PART_H, PART_HA, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 1,
         0, 0, 0, 0, 0, 0, 0, 17, 1000, 100, 0, 0},
        // 17
        {BLOCK_64X64, 0, 0, 64, 64, 0, 3, {PART_N, PART_H, PART_HA, 0, 0, 0, 0, 0},
         1, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 18, 1000, 100, 0, 0},
        // 18
        {BLOCK_64X64, 0, 0, 64, 64, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 1, 0, 19, 1000, 100, 1, 0},
        // 19
        {BLOCK_64X64, 0, 0, 64, 64, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 1, 0, 20, 1000, 100, 0, 0},
        // 20
        {BLOCK_64X64, 0, 0, 64, 64, 0, 3, {PART_N, PART_H, PART_HA, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 21, 1000, 100, 0, 0},
        // 21
        {BLOCK_64X64, 0, 0, 64, 64, 0, 2, {PART_H, PART_HA, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 1, 22, 1000, 100, 0, 0},
        // 22
        {BLOCK_64X64, 0, 0, 64, 64, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 23, 1000, 100, 0, 0},
        // 23
        {BLOCK_32X32, 0, 0, 32, 32, 0, 1, {PART_H, 0, 0, 0, 0, 0, 0, 0},
         0, 1, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 24, 1000, 100, 0, 0},
        // 24
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 10, 1, 1, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 25, 1000, 100, 0, 0},
        // 25
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 10, 1, 1, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 26, 1000, 100, 0, 4},
        // 26
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 1, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 27, 1000, 100, 0, 0},
        // 27
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 10, 1, 1, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 28, 1000, 100, 0, 260},
        // 28
        {BLOCK_16X16, 0, 0, 16, 16, 0, 3, {PART_N, PART_H4, PART_V4, 0, 0, 0, 0, 0},
         0, 0, 500, 900, 0, 8, 0, 0, 0, 0, 0, 0,
         0, 0, 0, 0, 0, 0, 0, 29, 600, 23, 0, 0},
        // 29
        {BLOCK_32X32, 8, 8, 64, 64, 1, 3, {PART_N, PART_H, PART_VA, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         1, 2, 900000, 4, 1, 0, 0, 30, 700, 61, 0, 0},
        // 30
        {BLOCK_64X64, 0, 0, 64, 64, 0, 1, {PART_N, 0, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         1, 1, 2117, 5, 5, 0, 0, 31, 1000, 0, 0, 0},
        // 31
        {BLOCK_64X64, 0, 0, 64, 64, 0, 1, {PART_H, 0, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 8, 0, 0, 0, 0, 0, 0,
         1, 0, 3000, 5, 5, 0, 0, 32, 1000, 100, 0, 0},
        // 32
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 10, 1, 1, 0, 0, 0, 0,
         1, 0, 2000, 0, 0, 0, 0, 33, 1000, 100, 0, 0},
        // 33
        {BLOCK_32X32, 0, 0, 32, 32, 0, 2, {PART_N, PART_H, 0, 0, 0, 0, 0, 0},
         0, 0, 1000, 2000, 0, 10, 1, 1, 0, 0, 0, 0,
         1, 0, 2000, 0, 0, 0, 0, 33, 1000, 100, 0, 4},
    };
    int ci, i, k;
    long long row[60];
    for (ci = 0; ci < (int)(sizeof(kCases) / sizeof(kCases[0])); ++ci) {
        const struct PartDepthCase* c = &kCases[ci];
        uint8_t do_md_recon;
        bool ret;
        uint64_t cost_digest = 14695981039346656037ULL;
        long long tested_mask = 0;
        memset(&g_partScs, 0, sizeof(g_partScs));
        memset(&g_partCm, 0, sizeof(g_partCm));
        memset(&g_ppcs, 0, sizeof(g_ppcs));
        memset(&g_pcs, 0, sizeof(g_pcs));
        memset(&g_ctx, 0, sizeof(g_ctx));
        memset(g_partBlks, 0, sizeof(g_partBlks));
        memset(g_partTested, 0, sizeof(g_partTested));
        memset(&g_partTree, 0, sizeof(g_partTree));
        memset(&g_partMds, 0, sizeof(g_partMds));
        memset(&p3rd_part_geom, 0, sizeof(p3rd_part_geom));
        // fixture state
        g_partEncBase = (uint64_t)c->enc_base;
        g_partEncStep = (uint64_t)c->enc_step;
        g_partDepthBias = 0;
        g_partSeed = c->seed;
        g_partRedundantRet = c->redundant_ret;
        memset(g_partCounters, 0, sizeof(g_partCounters));
        g_partSigArm = -1;
        g_partCallDigest = 14695981039346656037ULL;
        g_partEncodeDigest = 14695981039346656037ULL;
        // scs / ppcs / pcs / ctx
        g_partScs.static_config.rtc = (uint8_t)c->rtc;
        g_partScs.static_config.recon_enabled = (uint8_t)((c->mdrecon_flags >> 1) & 1);
        g_partScs.allintra = (uint8_t)c->allintra;
        g_partCm.mi_rows = c->mi_rows;
        g_partCm.mi_cols = c->mi_cols;
        g_ppcs.av1_cm = &g_partCm;
        g_ppcs.scs = &g_partScs;
        g_ppcs.is_ref = (uint8_t)(c->mdrecon_flags & 1);
        g_ppcs.dlf_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 4) & 1);
        g_ppcs.cdef_search_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 5) & 1);
        g_ppcs.cdef_search_ctrls.use_qp_strength = (uint8_t)((c->mdrecon_flags >> 6) & 1);
        g_ppcs.cdef_search_ctrls.use_reference_cdef_fs = (uint8_t)((c->mdrecon_flags >> 7) & 1);
        g_ppcs.enable_restoration = (uint8_t)((c->mdrecon_flags >> 8) & 1);
        g_ppcs.compute_psnr = (uint8_t)((c->mdrecon_flags >> 9) & 1);
        g_ppcs.compute_ssim = (uint8_t)((c->mdrecon_flags >> 10) & 1);
        g_pcs.ppcs = &g_ppcs;
        g_pcs.scs = &g_partScs;
        g_pcs.slice_type = c->slice_type;
        p3rd_part_geom.bsize = (BlockSize)c->bsize;
        p3rd_part_geom.sq_size = (uint8_t)mi_size_wide[c->bsize];
        p3rd_part_geom.bwidth = (uint8_t)block_size_wide[c->bsize];
        p3rd_part_geom.bheight = (uint8_t)block_size_high[c->bsize];
        g_ctx.md_rate_est_ctx = &g_me;
        g_ctx.blk_geom = &p3rd_part_geom;
        g_ctx.md_blk_arr_nsq = g_partBlks;
        g_ctx.full_sb_lambda_md[EB_8_BIT_MD] = c->lam8;
        g_ctx.full_sb_lambda_md[EB_10_BIT_MD] = c->lam10;
        g_ctx.hbd_md = (uint8_t)c->hbd_md;
        g_ctx.encoder_bit_depth = (uint8_t)c->bit_depth;
        g_ctx.bypass_encdec = (uint8_t)c->bypass;
        g_ctx.pd_pass = (uint8_t)c->pd_pass;
        g_ctx.params_status = (uint8_t)c->params_status;
        g_ctx.copied_neigh_arrays = (uint8_t)c->copied_neigh;
        g_ctx.redundant_blk = (uint8_t)c->redundant_blk;
        g_ctx.skip_intra = (uint8_t)((c->mdrecon_flags >> 2) & 1);
        g_ctx.inter_intra_comp_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 3) & 1);
        g_partTree.bsize = (BlockSize)c->bsize;
        g_partTree.mi_row = c->mi_row;
        g_partTree.mi_col = c->mi_col;
        g_partTree.partition = (PartitionType)c->parent_part;
        g_partTree.rdc.valid = c->parent_valid != 0;
        g_partTree.rdc.rd_cost = c->parent_cost;
        g_partTree.left_part_ctx = (PartitionContextType)c->left_ctx;
        g_partTree.above_part_ctx = (PartitionContextType)c->above_ctx;
        g_partTree.tested_blk = g_partTested;
        g_partMds.bsize = (BlockSize)c->bsize;
        g_partMds.mds_idx = (uint32_t)c->mds_idx;
        g_partMds.tot_shapes = (uint8_t)c->tot_shapes;
        for (k = 0; k < 8; ++k) g_partMds.shapes[k] = (Part)c->shapes[k];
        g_partMds.is_child = c->is_child != 0;
        g_partMds.split_flag = c->split_flag != 0;
        do_md_recon = svt_aom_do_md_recon(&g_ppcs, &g_ctx);
        ret = test_depth(&g_partScs, &g_pcs, &g_ctx, &g_partMds, &g_partTree, c->mi_row, c->mi_col);
        for (i = 0; i < 48; ++i) cost_digest = part_fnv_value(cost_digest, g_partBlks[i].cost);
        for (i = 0; i < PART_S; ++i)
            for (k = 0; k < 4; ++k)
                if (g_partTested[i][k]) tested_mask |= (1LL << (i * 4 + k));
        row[0] = ci;
        row[1] = c->bsize;
        row[2] = c->mi_row;
        row[3] = c->mi_col;
        row[4] = c->mi_rows;
        row[5] = c->mi_cols;
        row[6] = c->mds_idx;
        row[7] = c->tot_shapes;
        for (k = 0; k < 8; ++k) row[8 + k] = c->shapes[k];
        row[16] = c->is_child;
        row[17] = c->split_flag;
        row[18] = (long long)c->lam8;
        row[19] = (long long)c->lam10;
        row[20] = c->hbd_md;
        row[21] = c->bit_depth;
        row[22] = c->bypass;
        row[23] = c->pd_pass;
        row[24] = c->params_status;
        row[25] = c->allintra;
        row[26] = c->rtc;
        row[27] = c->slice_type;
        row[28] = c->parent_valid;
        row[29] = c->parent_cost;
        row[30] = c->parent_part;
        row[31] = c->left_ctx;
        row[32] = c->above_ctx;
        row[33] = c->redundant_blk;
        row[34] = c->copied_neigh;
        row[35] = (long long)c->seed;
        row[36] = c->enc_base;
        row[37] = c->enc_step;
        row[38] = c->redundant_ret;
        row[39] = c->mdrecon_flags;
        row[40] = do_md_recon;
        row[41] = ret ? 1 : 0;
        row[42] = (long long)g_partTree.partition;
        row[43] = g_partTree.rdc.valid ? 1 : 0;
        row[44] = (long long)g_partTree.rdc.rd_cost;
        row[45] = g_ctx.params_status;
        row[46] = g_ctx.copied_neigh_arrays;
        row[47] = g_partSigArm;
        row[48] = g_partCounters[7];
        row[49] = (long long)g_partCallDigest;
        row[50] = (long long)g_partEncodeDigest;
        row[51] = (long long)cost_digest;
        row[52] = tested_mask;
        row[53] = g_partCounters[0];
        row[54] = g_partCounters[1];
        row[55] = g_partCounters[2];
        row[56] = g_partCounters[3];
        row[57] = g_partCounters[4];
        row[58] = g_partCounters[5];
        row[59] = g_partCounters[6];
        print_row("part_depth", row, 60);
    }
}

// ===========================================================================
// Section 18 (P3-9b): recursive partition tree.
//
// Tag: part_tree xN: product_coding_loop.c:10944-10991 svt_aom_pick_partition
// over a deterministic flat 3-level tree (root -> 4 children -> 16
// grandchildren; 21 nodes; mds_idx = node * 32; per-node block_data /
// tested_blk) with the real NSQ skip family (get_skip_processing_nsq_block +
// its four arms), eval_sub_depth_skip_cond1, md_update_all_neighbour_arrays_
// multiple, test_split_partition and update_part_neighs. Child costs:
//   cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11
//                                 + seed*13) % 11) + depth_bias * depth
// (clamped at 0; depth 0 root / 1 children / 2 grandchildren). The encode
// hook also fills total_rate, full_dist, block_mi.mode, block_has_coeff and
// cnt_nz_coeff deterministically for the skip arms. The single-block wall
// md_update_all_neighbour_arrays and the walls faster_md_settings_nsq /
// update_redundant / svt_aom_copy_neighbour_arrays stay record-only fixture
// hooks; the call digest and counters pin their order and args.
//
// Row layout (all ints, 142 columns):
//   inputs  0..78: case, root_bsize, root_mi_row, root_mi_col, mi_rows,
//            mi_cols, root_tot, root_shapes[8], child_tot, child_shapes[8],
//            leaf_tot, leaf_shapes[8], root_split, child_split, lam8, lam10,
//            hbd_md, bit_depth, bypass, pd_pass, allintra, rtc, slice_type,
//            use_accurate_part_ctx, parent_cost_bias, split_cost_th,
//            early_exit_th, skip_sub_enabled, skip_sub_max_size,
//            skip_sub_quad_dev_th, skip_sub_coeff_perc, rec_dist[4],
//            nsq_split_cost_th, rate_th_offset_lte16, H_vs_V_split_rate_th,
//            non_HV_split_rate_th, lower_depth_split_cost_th,
//            component_multiple_th, max_part0_to_part1_dev, sq_weight,
//            hv_weight, sub_depth_block_lvl, nsq_psq_txs_enabled, hv_to_sq_th,
//            h_to_v_th, min_nz_h, min_nz_v, copied_neigh_init, redundant_blk,
//            redundant_ret, seed, enc_base, enc_step, depth_bias,
//            mdrecon_flags
//   outputs 79..141: do_md_recon, ret, root_partition, root_rdc_valid,
//            root_rdc_cost, node_part[21], node_cost[21], node_valid_mask,
//            tested_digest, cost_digest, call_digest, encode_digest,
//            copied_neigh_arrays, params_status, sig_arm, counters[8]
// ===========================================================================
#define PT_NODES 21
#define PT_STRIDE 32
#define PT_BLKS (PT_NODES * PT_STRIDE)

typedef struct PartTreeFx {
    PC_TREE   nodes[PT_NODES];
    MdScan    mds[PT_NODES];
    BlkStruct blks[PT_BLKS];
    bool      tested[PT_NODES][PART_S][4];
} PartTreeFx;
static PartTreeFx g_ptFx;

typedef struct PartTreeCase {
    int root_bsize, root_mi_row, root_mi_col, mi_rows, mi_cols;
    int root_tot, root_shapes[8];
    int child_tot, child_shapes[8];
    int leaf_tot, leaf_shapes[8];
    int root_split, child_split;
    uint32_t lam8, lam10;
    int hbd_md, bit_depth, bypass, pd_pass, allintra, rtc, slice_type;
    int use_accurate_part_ctx;
    int parent_cost_bias;
    int split_cost_th, early_exit_th;
    int skip_sub_enabled, skip_sub_max_size, skip_sub_quad_dev_th, skip_sub_coeff_perc;
    uint32_t rec_dist[4];
    int nsq_split_cost_th, rate_th_offset_lte16, H_vs_V_split_rate_th, non_HV_split_rate_th;
    int lower_depth_split_cost_th, component_multiple_th, max_part0_to_part1_dev;
    uint32_t sq_weight;
    int hv_weight, sub_depth_block_lvl;
    int nsq_psq_txs_enabled, hv_to_sq_th, h_to_v_th;
    int min_nz_h, min_nz_v;
    int copied_neigh_init, redundant_blk, redundant_ret;
    uint32_t seed;
    long long enc_base, enc_step, depth_bias;
    int mdrecon_flags;
} PartTreeCase;

static void pt_defaults(PartTreeCase* c) {
    memset(c, 0, sizeof(*c));
    c->root_bsize = BLOCK_64X64;
    c->mi_rows = 64;
    c->mi_cols = 64;
    c->root_tot = 1;
    c->root_shapes[0] = PART_N;
    c->child_tot = 1;
    c->child_shapes[0] = PART_N;
    c->leaf_tot = 1;
    c->leaf_shapes[0] = PART_N;
    c->lam8 = 1000;
    c->lam10 = 2000;
    c->bit_depth = 8;
    c->use_accurate_part_ctx = 1;
    c->parent_cost_bias = 1000;
    c->skip_sub_max_size = 64;
    c->sq_weight = 0xFFFFFFFFu;
    c->min_nz_h = 0xFFFF;
    c->min_nz_v = 0xFFFF;
    c->enc_base = 5000;
    c->enc_step = 10;
}

static void pt_build(const PartTreeCase* c) {
    int n, i, j, k;
    int bsize_lvl[3];
    int step0, step1;
    memset(&g_ptFx, 0, sizeof(g_ptFx));
    memset(p3rd_part_node_geom, 0, sizeof(p3rd_part_node_geom));
    bsize_lvl[0] = c->root_bsize;
    bsize_lvl[1] = (int)get_partition_subsize((BlockSize)bsize_lvl[0], PARTITION_SPLIT);
    bsize_lvl[2] = (int)get_partition_subsize((BlockSize)bsize_lvl[1], PARTITION_SPLIT);
    step0 = mi_size_wide[bsize_lvl[0]] / 2;
    step1 = mi_size_wide[bsize_lvl[1]] / 2;
    for (n = 0; n < PT_NODES; ++n) {
        int depth, bsize, mi_row, mi_col, index, parent;
        if (n == 0) {
            depth = 0; bsize = bsize_lvl[0]; mi_row = c->root_mi_row; mi_col = c->root_mi_col;
            index = 0; parent = -1;
        } else if (n <= 4) {
            i = n - 1; depth = 1; bsize = bsize_lvl[1]; index = i; parent = 0;
            mi_row = c->root_mi_row + (i >> 1) * step0;
            mi_col = c->root_mi_col + (i & 1) * step0;
        } else {
            i = (n - 5) / 4; j = (n - 5) % 4; depth = 2; bsize = bsize_lvl[2]; index = j; parent = 1 + i;
            mi_row = c->root_mi_row + (i >> 1) * step0 + (j >> 1) * step1;
            mi_col = c->root_mi_col + (i & 1) * step0 + (j & 1) * step1;
        }
        g_ptFx.nodes[n].bsize = (BlockSize)bsize;
        g_ptFx.nodes[n].mi_row = mi_row;
        g_ptFx.nodes[n].mi_col = mi_col;
        g_ptFx.nodes[n].index = index;
        g_ptFx.nodes[n].parent = parent >= 0 ? &g_ptFx.nodes[parent] : NULL;
        g_ptFx.nodes[n].tested_blk = g_ptFx.tested[n];
        g_ptFx.nodes[n].partition = PARTITION_NONE;
        g_ptFx.nodes[n].rdc.valid = false;
        g_ptFx.nodes[n].rdc.rd_cost = 0;
        g_ptFx.nodes[n].left_part_ctx = 0;
        g_ptFx.nodes[n].above_part_ctx = 0;
        g_ptFx.mds[n].bsize = (BlockSize)bsize;
        g_ptFx.mds[n].mds_idx = (uint32_t)(n * PT_STRIDE);
        g_ptFx.mds[n].index = index;
        g_ptFx.mds[n].is_child = depth > 0;
        g_ptFx.mds[n].split_flag = (depth == 0) ? (c->root_split != 0)
                                                : (depth == 1 ? (c->child_split != 0) : false);
        if (depth == 0) {
            g_ptFx.mds[n].tot_shapes = (uint8_t)c->root_tot;
            for (k = 0; k < c->root_tot; ++k) g_ptFx.mds[n].shapes[k] = (Part)c->root_shapes[k];
        } else if (depth == 1) {
            g_ptFx.mds[n].tot_shapes = (uint8_t)c->child_tot;
            for (k = 0; k < c->child_tot; ++k) g_ptFx.mds[n].shapes[k] = (Part)c->child_shapes[k];
        } else {
            g_ptFx.mds[n].tot_shapes = (uint8_t)c->leaf_tot;
            for (k = 0; k < c->leaf_tot; ++k) g_ptFx.mds[n].shapes[k] = (Part)c->leaf_shapes[k];
        }
        p3rd_part_node_geom[n].bsize = (BlockSize)bsize;
        p3rd_part_node_geom[n].sq_size = (uint8_t)block_size_wide[bsize];
        p3rd_part_node_geom[n].bwidth = (uint8_t)block_size_wide[bsize];
        p3rd_part_node_geom[n].bheight = (uint8_t)block_size_high[bsize];
    }
    for (n = 0; n < PT_NODES; ++n) {
        if (g_ptFx.mds[n].split_flag) {
            if (n == 0) {
                for (i = 0; i < 4; ++i) {
                    g_ptFx.mds[0].split[i] = &g_ptFx.mds[1 + i];
                    g_ptFx.nodes[0].split[i] = &g_ptFx.nodes[1 + i];
                }
            } else if (n <= 4) {
                i = n - 1;
                for (j = 0; j < 4; ++j) {
                    const int child = 5 + i * 4 + j;
                    g_ptFx.mds[n].split[j] = &g_ptFx.mds[child];
                    g_ptFx.nodes[n].split[j] = &g_ptFx.nodes[child];
                }
            }
        }
    }
}

static void pt_emit(const PartTreeCase* c, int ci) {
    int i, k, s, kk;
    long long row[160];
    uint8_t do_md_recon;
    bool ret;
    uint64_t cost_digest, tested_digest;
    long long node_valid_mask;
    memset(&g_partScs, 0, sizeof(g_partScs));
    memset(&g_partCm, 0, sizeof(g_partCm));
    memset(&g_ppcs, 0, sizeof(g_ppcs));
    memset(&g_pcs, 0, sizeof(g_pcs));
    memset(&g_ctx, 0, sizeof(g_ctx));
    memset(&g_partNa, 0, sizeof(g_partNa));
    memset(&g_partTree, 0, sizeof(g_partTree));
    memset(&g_partMds, 0, sizeof(g_partMds));
    memset(&p3rd_part_geom, 0, sizeof(p3rd_part_geom));
    // fixture state
    g_partEncBase = (uint64_t)c->enc_base;
    g_partEncStep = (uint64_t)c->enc_step;
    g_partDepthBias = c->depth_bias;
    g_partSeed = c->seed;
    g_partRedundantRet = c->redundant_ret;
    memset(g_partCounters, 0, sizeof(g_partCounters));
    g_partSigArm = -1;
    g_partCallDigest = 14695981039346656037ULL;
    g_partEncodeDigest = 14695981039346656037ULL;
    // scs / ppcs / pcs / ctx
    g_partScs.static_config.rtc = (uint8_t)c->rtc;
    g_partScs.static_config.recon_enabled = (uint8_t)((c->mdrecon_flags >> 1) & 1);
    g_partScs.allintra = (uint8_t)c->allintra;
    g_partCm.mi_rows = c->mi_rows;
    g_partCm.mi_cols = c->mi_cols;
    g_ppcs.av1_cm = &g_partCm;
    g_ppcs.scs = &g_partScs;
    g_ppcs.is_ref = (uint8_t)(c->mdrecon_flags & 1);
    g_ppcs.dlf_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 4) & 1);
    g_ppcs.cdef_search_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 5) & 1);
    g_ppcs.cdef_search_ctrls.use_qp_strength = (uint8_t)((c->mdrecon_flags >> 6) & 1);
    g_ppcs.cdef_search_ctrls.use_reference_cdef_fs = (uint8_t)((c->mdrecon_flags >> 7) & 1);
    g_ppcs.enable_restoration = (uint8_t)((c->mdrecon_flags >> 8) & 1);
    g_ppcs.compute_psnr = (uint8_t)((c->mdrecon_flags >> 9) & 1);
    g_ppcs.compute_ssim = (uint8_t)((c->mdrecon_flags >> 10) & 1);
    g_ppcs.use_accurate_part_ctx = (uint8_t)c->use_accurate_part_ctx;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_partScs;
    g_pcs.slice_type = c->slice_type;
    g_ctx.md_rate_est_ctx = &g_me;
    g_ctx.md_blk_arr_nsq = g_ptFx.blks;
    g_ctx.full_sb_lambda_md[EB_8_BIT_MD] = c->lam8;
    g_ctx.full_sb_lambda_md[EB_10_BIT_MD] = c->lam10;
    g_ctx.full_lambda_md[EB_8_BIT_MD] = c->lam8;
    g_ctx.full_lambda_md[EB_10_BIT_MD] = c->lam10;
    g_ctx.hbd_md = (uint8_t)c->hbd_md;
    g_ctx.encoder_bit_depth = (uint8_t)c->bit_depth;
    g_ctx.bypass_encdec = (uint8_t)c->bypass;
    g_ctx.pd_pass = (uint8_t)c->pd_pass;
    g_ctx.params_status = 0;
    g_ctx.copied_neigh_arrays = (uint8_t)c->copied_neigh_init;
    g_ctx.redundant_blk = (uint8_t)c->redundant_blk;
    g_ctx.skip_intra = (uint8_t)((c->mdrecon_flags >> 2) & 1);
    g_ctx.inter_intra_comp_ctrls.enabled = (uint8_t)((c->mdrecon_flags >> 3) & 1);
    g_ctx.parent_cost_bias = (uint32_t)c->parent_cost_bias;
    g_ctx.depth_early_exit_ctrls.split_cost_th = (uint16_t)c->split_cost_th;
    g_ctx.depth_early_exit_ctrls.early_exit_th = (uint16_t)c->early_exit_th;
    g_ctx.skip_sub_depth_ctrls.enabled = (uint8_t)c->skip_sub_enabled;
    g_ctx.skip_sub_depth_ctrls.max_size = (uint8_t)c->skip_sub_max_size;
    g_ctx.skip_sub_depth_ctrls.quad_deviation_th = c->skip_sub_quad_dev_th;
    g_ctx.skip_sub_depth_ctrls.coeff_perc = (uint8_t)c->skip_sub_coeff_perc;
    for (i = 0; i < 4; ++i) g_ctx.rec_dist_per_quadrant[i] = c->rec_dist[i];
    g_ctx.nsq_search_ctrls.sq_weight = c->sq_weight;
    g_ctx.nsq_search_ctrls.hv_weight = (uint32_t)c->hv_weight;
    g_ctx.nsq_search_ctrls.max_part0_to_part1_dev = (uint32_t)c->max_part0_to_part1_dev;
    g_ctx.nsq_search_ctrls.nsq_split_cost_th = (uint32_t)c->nsq_split_cost_th;
    g_ctx.nsq_search_ctrls.lower_depth_split_cost_th = (uint32_t)c->lower_depth_split_cost_th;
    g_ctx.nsq_search_ctrls.H_vs_V_split_rate_th = (uint32_t)c->H_vs_V_split_rate_th;
    g_ctx.nsq_search_ctrls.non_HV_split_rate_th = (uint32_t)c->non_HV_split_rate_th;
    g_ctx.nsq_search_ctrls.rate_th_offset_lte16 = (uint32_t)c->rate_th_offset_lte16;
    g_ctx.nsq_search_ctrls.component_multiple_th = (uint32_t)c->component_multiple_th;
    g_ctx.nsq_search_ctrls.sub_depth_block_lvl = (uint8_t)c->sub_depth_block_lvl;
    g_ctx.nsq_psq_txs_ctrls.enabled = (uint8_t)c->nsq_psq_txs_enabled;
    g_ctx.nsq_psq_txs_ctrls.hv_to_sq_th = (uint32_t)c->hv_to_sq_th;
    g_ctx.nsq_psq_txs_ctrls.h_to_v_th = (uint32_t)c->h_to_v_th;
    g_ctx.min_nz_h = (uint16_t)c->min_nz_h;
    g_ctx.min_nz_v = (uint16_t)c->min_nz_v;
    // leaf_partition_na ring (same pattern as part_ctx)
    for (i = 0; i < 64; ++i) {
        g_partLeftArr[i] = (uint8_t)(i & 0x3F);
        g_partTopArr[i] = (uint8_t)((i * 3 + 1) & 0x3F);
    }
    g_partNa.left_array = g_partLeftArr;
    g_partNa.top_array = g_partTopArr;
    g_ctx.leaf_partition_na = &g_partNa;
    // tree
    pt_build(c);
    g_ctx.blk_geom = &p3rd_part_node_geom[0];
    do_md_recon = svt_aom_do_md_recon(&g_ppcs, &g_ctx);
    ret = svt_aom_pick_partition(&g_partScs, &g_pcs, &g_ctx, &g_ptFx.mds[0], &g_ptFx.nodes[0], c->root_mi_row,
                                 c->root_mi_col);
    cost_digest = 14695981039346656037ULL;
    for (i = 0; i < PT_BLKS; ++i) cost_digest = part_fnv_value(cost_digest, g_ptFx.blks[i].cost);
    tested_digest = 14695981039346656037ULL;
    node_valid_mask = 0;
    for (i = 0; i < PT_NODES; ++i) {
        if (g_ptFx.nodes[i].rdc.valid) node_valid_mask |= (1LL << i);
        for (s = 0; s < PART_S; ++s)
            for (kk = 0; kk < 4; ++kk) tested_digest = part_fnv_value(tested_digest, g_ptFx.tested[i][s][kk] ? 1u : 0u);
    }
    // inputs 0..78
    row[0] = ci;
    row[1] = c->root_bsize;
    row[2] = c->root_mi_row;
    row[3] = c->root_mi_col;
    row[4] = c->mi_rows;
    row[5] = c->mi_cols;
    row[6] = c->root_tot;
    for (k = 0; k < 8; ++k) row[7 + k] = c->root_shapes[k];
    row[15] = c->child_tot;
    for (k = 0; k < 8; ++k) row[16 + k] = c->child_shapes[k];
    row[24] = c->leaf_tot;
    for (k = 0; k < 8; ++k) row[25 + k] = c->leaf_shapes[k];
    row[33] = c->root_split;
    row[34] = c->child_split;
    row[35] = (long long)c->lam8;
    row[36] = (long long)c->lam10;
    row[37] = c->hbd_md;
    row[38] = c->bit_depth;
    row[39] = c->bypass;
    row[40] = c->pd_pass;
    row[41] = c->allintra;
    row[42] = c->rtc;
    row[43] = c->slice_type;
    row[44] = c->use_accurate_part_ctx;
    row[45] = c->parent_cost_bias;
    row[46] = c->split_cost_th;
    row[47] = c->early_exit_th;
    row[48] = c->skip_sub_enabled;
    row[49] = c->skip_sub_max_size;
    row[50] = c->skip_sub_quad_dev_th;
    row[51] = c->skip_sub_coeff_perc;
    for (i = 0; i < 4; ++i) row[52 + i] = (long long)c->rec_dist[i];
    row[56] = c->nsq_split_cost_th;
    row[57] = c->rate_th_offset_lte16;
    row[58] = c->H_vs_V_split_rate_th;
    row[59] = c->non_HV_split_rate_th;
    row[60] = c->lower_depth_split_cost_th;
    row[61] = c->component_multiple_th;
    row[62] = c->max_part0_to_part1_dev;
    row[63] = (long long)c->sq_weight;
    row[64] = c->hv_weight;
    row[65] = c->sub_depth_block_lvl;
    row[66] = c->nsq_psq_txs_enabled;
    row[67] = c->hv_to_sq_th;
    row[68] = c->h_to_v_th;
    row[69] = c->min_nz_h;
    row[70] = c->min_nz_v;
    row[71] = c->copied_neigh_init;
    row[72] = c->redundant_blk;
    row[73] = c->redundant_ret;
    row[74] = (long long)c->seed;
    row[75] = c->enc_base;
    row[76] = c->enc_step;
    row[77] = c->depth_bias;
    row[78] = c->mdrecon_flags;
    // outputs 79..141
    row[79] = do_md_recon;
    row[80] = ret ? 1 : 0;
    row[81] = (long long)g_ptFx.nodes[0].partition;
    row[82] = g_ptFx.nodes[0].rdc.valid ? 1 : 0;
    row[83] = (long long)g_ptFx.nodes[0].rdc.rd_cost;
    for (i = 0; i < PT_NODES; ++i) row[84 + i] = (long long)g_ptFx.nodes[i].partition;
    for (i = 0; i < PT_NODES; ++i) row[105 + i] = (long long)g_ptFx.nodes[i].rdc.rd_cost;
    row[126] = node_valid_mask;
    row[127] = (long long)tested_digest;
    row[128] = (long long)cost_digest;
    row[129] = (long long)g_partCallDigest;
    row[130] = (long long)g_partEncodeDigest;
    row[131] = g_ctx.copied_neigh_arrays;
    row[132] = g_ctx.params_status;
    row[133] = g_partSigArm;
    for (i = 0; i < 8; ++i) row[134 + i] = g_partCounters[i];
    print_row("part_tree", row, 142);
}

static void emit_part_tree(void) {
    PartTreeCase c;
    int ci = 0;
    // 0: root split loses to the parent (children cost more: depth_bias 0)
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1;
    pt_emit(&c, ci++);
    // 1: split wins (children cheaper: depth_bias -5000); array_update_part =
    // split[3] (leaf) -> multiple on child 3; children 0..2 index<3 -> multiple
    // on themselves; copied_neigh_arrays save/restore arm fires.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 2: split wins with child_split=1 (grandchildren); split[3] is itself
    // SPLIT -> no array_update_part multiple; grandchildren index<3 update.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.child_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 3: last_quad_valid false: 64x64 at (0,0), mi_rows=8, mi_cols=8 -> only
    // quadrant 0 in bounds; split wins -> array_update_part = NULL.
    pt_defaults(&c);
    c.mi_rows = 8; c.mi_cols = 8;
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 4: bottom boundary: mi_rows=8, mi_cols=64 -> quadrants 0,1 in bounds.
    pt_defaults(&c);
    c.mi_rows = 8; c.mi_cols = 64;
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 5: right boundary: mi_rows=64, mi_cols=8 -> quadrants 0,2 in bounds.
    pt_defaults(&c);
    c.mi_rows = 64; c.mi_cols = 8;
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 6: parent_cost_bias 900 (favours the parent) with a near-tie
    // (parent 6117, split ~6058): 900*6117 <= 6058*1000 -> parent kept.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -4700; c.parent_cost_bias = 900;
    pt_emit(&c, ci++);
    // 7: parent_cost_bias 1100 (favours the split) with the same near-tie:
    // 1100*6117 > 6058*1000 -> split wins.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -4700; c.parent_cost_bias = 1100;
    pt_emit(&c, ci++);
    // 8: use_accurate_part_ctx=0 -> split rate *= 2 (depth_bias -4900):
    // split ~6417 > parent 6117 -> parent kept.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -4900; c.use_accurate_part_ctx = 0;
    pt_emit(&c, ci++);
    // 9: same tree with use_accurate_part_ctx=1: split ~5258 < parent 6117 ->
    // split wins (pins the *=2 bias).
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -4900;
    pt_emit(&c, ci++);
    // 10: depth early exit at i=0 (split_cost_th=150): parent 6117 <=
    // split_rate_cost 1158 / 0.15 -> test_split_partition returns false ->
    // multiple on root.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000; c.split_cost_th = 150;
    pt_emit(&c, ci++);
    // 11: depth early exit at i=1 (split_cost_th=1000, early_exit_th=150):
    // quadrant 0 runs, then parent 6117 <= 1158 / 0.15 -> exit; multiple on root.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000; c.early_exit_th = 150;
    pt_emit(&c, ci++);
    // 12: eval_sub_depth_skip_cond1 true (flat rec_dist, low coeff_perc) ->
    // split_flag cleared -> no split; index<3 -> multiple on root.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    c.skip_sub_enabled = 1; c.skip_sub_max_size = 64; c.skip_sub_quad_dev_th = 100; c.skip_sub_coeff_perc = 100;
    c.rec_dist[0] = 100; c.rec_dist[1] = 100; c.rec_dist[2] = 100; c.rec_dist[3] = 100;
    pt_emit(&c, ci++);
    // 13: eval_sub_depth_skip_cond1 false (high quadrant deviation) -> split.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    c.skip_sub_enabled = 1; c.skip_sub_max_size = 64; c.skip_sub_quad_dev_th = 100; c.skip_sub_coeff_perc = 100;
    c.rec_dist[0] = 0; c.rec_dist[1] = 1000; c.rec_dist[2] = 0; c.rec_dist[3] = 1000;
    pt_emit(&c, ci++);
    // 14: eval_sub_depth gate false (max_size 32 < root sq_size 64) -> split.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    c.skip_sub_enabled = 1; c.skip_sub_max_size = 32; c.skip_sub_quad_dev_th = 100; c.skip_sub_coeff_perc = 100;
    c.rec_dist[0] = 100; c.rec_dist[1] = 100; c.rec_dist[2] = 100; c.rec_dist[3] = 100;
    pt_emit(&c, ci++);
    // 15: NSQ nsq_split_cost_th=200 skips H and V (only N tested).
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.nsq_split_cost_th = 200;
    pt_emit(&c, ci++);
    // 16: NSQ H_vs_V_split_rate_th=100 -> V skipped, H tested.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.H_vs_V_split_rate_th = 100;
    pt_emit(&c, ci++);
    // 17: NSQ H_vs_V_split_rate_th=102 -> H and V both skipped.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.H_vs_V_split_rate_th = 102;
    pt_emit(&c, ci++);
    // 18: NSQ non_HV_split_rate_th=100 -> HA skipped.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_HA;
    c.non_HV_split_rate_th = 100;
    pt_emit(&c, ci++);
    // 19: NSQ lower_depth_split_cost_th=2500 with split_flag=1 (the arm is
    // gated on mds->split_flag) -> H skipped; the invalid children make
    // test_split_partition return false and the root rdc valid -> multiple on
    // root (encode 1).
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.lower_depth_split_cost_th = 2500;
    c.root_split = 1; c.child_tot = 0; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 20: NSQ component_multiple_th=10 (seed 7) -> H skipped.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.component_multiple_th = 10; c.seed = 7;
    pt_emit(&c, ci++);
    // 21: NSQ max_part0_to_part1_dev=100 (flat rec_dist) -> H skipped.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.max_part0_to_part1_dev = 100; c.seed = 7;
    c.rec_dist[0] = 100; c.rec_dist[1] = 100; c.rec_dist[2] = 100; c.rec_dist[3] = 100;
    pt_emit(&c, ci++);
    // 22: NSQ max_part0_to_part1_dev=100, asymmetric rec_dist -> H tested.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.max_part0_to_part1_dev = 100; c.seed = 7;
    c.rec_dist[0] = 0; c.rec_dist[1] = 1000; c.rec_dist[2] = 0; c.rec_dist[3] = 0;
    pt_emit(&c, ci++);
    // 23: NSQ shapes sq_weight=50 -> HA skipped (h_cost > 50% sq_cost). The
    // shape order {V,H,N,HA} lets H and V test both blocks before the parent
    // rdc early exit (H/V rate costs differ; V first completes both).
    pt_defaults(&c);
    c.root_tot = 4; c.root_shapes[0] = PART_V; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_N;
    c.root_shapes[3] = PART_HA;
    c.sq_weight = 50;
    pt_emit(&c, ci++);
    // 24: NSQ shapes hv_weight=90 with a high finite sq_weight -> HA skipped
    // via the H/V cost check (h_cost 10080 > v_cost*90/100 = 9072).
    pt_defaults(&c);
    c.root_tot = 4; c.root_shapes[0] = PART_V; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_N;
    c.root_shapes[3] = PART_HA;
    c.sq_weight = 100000; c.hv_weight = 90;
    pt_emit(&c, ci++);
    // 25: NSQ sq_txs enabled, min_nz 1/1, h_to_v_th=10 -> H skipped.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.nsq_psq_txs_enabled = 1; c.min_nz_h = 1; c.min_nz_v = 1; c.hv_to_sq_th = 50; c.h_to_v_th = 10;
    pt_emit(&c, ci++);
    // 26: NSQ sq_txs enabled, min_nz 1/1, h_to_v_th=50 -> H tested.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.nsq_psq_txs_enabled = 1; c.min_nz_h = 1; c.min_nz_v = 1; c.hv_to_sq_th = 50; c.h_to_v_th = 50;
    pt_emit(&c, ci++);
    // 27: NSQ sq_txs enabled, min_nz 10/10, hv_to_sq_th=50 -> H skipped.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.nsq_psq_txs_enabled = 1; c.min_nz_h = 10; c.min_nz_v = 10; c.hv_to_sq_th = 50; c.h_to_v_th = 50;
    pt_emit(&c, ci++);
    // 28: copied_neigh_arrays save/restore with split_flag=1 and shape order
    // {H,V,N}: H is tested first (rdc invalid) so both H blocks run and the
    // save fires at H nsi=0; V restores; pick_partition restores again because
    // copied_neigh_arrays && split_flag.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_H; c.root_shapes[1] = PART_V; c.root_shapes[2] = PART_N;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 29: copied_neigh_init=1 with split_flag=0 -> test_depth restore copies on
    // each shape nsi=0; no pick_partition restore.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.copied_neigh_init = 1;
    pt_emit(&c, ci++);
    // 30: 10-bit-at-MDS3 lambda fold (bypass 1, bit_depth 10, pd_pass 1,
    // do_md_recon 1) -> full_lambda = lam10; split wins (enc_base 12000).
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.enc_base = 12000; c.depth_bias = -12000;
    c.bypass = 1; c.bit_depth = 10; c.pd_pass = 1; c.mdrecon_flags = 3;
    pt_emit(&c, ci++);
    // 31: same with bit_depth 8 -> full_lambda = lam8.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.enc_base = 12000; c.depth_bias = -12000;
    c.bypass = 1; c.bit_depth = 8; c.pd_pass = 1; c.mdrecon_flags = 3;
    pt_emit(&c, ci++);
    // 32: root tot_shapes=0 (rdc invalid from test_depth) + split -> split
    // wins; array_update_part = split[3] -> multiple on child 3.
    pt_defaults(&c);
    c.root_tot = 0;
    c.child_tot = 3; c.child_shapes[0] = PART_N; c.child_shapes[1] = PART_H; c.child_shapes[2] = PART_V;
    c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 33: child invalid (child_tot=0, child_split=0) -> test_split_partition
    // returns false at i=0; root rdc valid -> multiple on root.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.child_tot = 0; c.root_split = 1; c.depth_bias = -5000;
    pt_emit(&c, ci++);
    // 34: root split_flag=0, index 0 < 3 -> multiple on root.
    pt_defaults(&c);
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    pt_emit(&c, ci++);
    // 35: redundant_blk=1, redundant_ret=1 -> update_redundant stub gate skips
    // encode for every block (N0 cost stays 0).
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.redundant_blk = 1; c.redundant_ret = 1;
    pt_emit(&c, ci++);
    // 36: redundant_blk=1, redundant_ret=0 -> encode runs.
    pt_defaults(&c);
    c.root_tot = 2; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H;
    c.redundant_blk = 1; c.redundant_ret = 0;
    pt_emit(&c, ci++);
    // 37: NSQ shapes sq_weight=300, hv_weight=100000 -> h_cost 10080 <=
    // sq_cost*300/100 = 15000 and <= v_cost*100000/100 -> HA tested.
    pt_defaults(&c);
    c.root_tot = 4; c.root_shapes[0] = PART_V; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_N;
    c.root_shapes[3] = PART_HA;
    c.sq_weight = 300; c.hv_weight = 100000;
    pt_emit(&c, ci++);
    // 38: NSQ shapes H4 with sq_weight=50 -> conservative offset (+5) and
    // H4 skip (h_cost > sq_cost*55/100).
    pt_defaults(&c);
    c.root_tot = 4; c.root_shapes[0] = PART_V; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_N;
    c.root_shapes[3] = PART_H4;
    c.sq_weight = 50;
    pt_emit(&c, ci++);
    // 39: bottom-boundary H-only shape: shape_block_cnt decrements 2 -> 1, so
    // only H0 is tested; H wins and md_update_all_neighbour_arrays_multiple
    // skips the untested H1 (update 1, not 2).
    pt_defaults(&c);
    c.mi_rows = 8; c.mi_cols = 64;
    c.root_tot = 1; c.root_shapes[0] = PART_H;
    pt_emit(&c, ci++);
    // 40: root origin at mi_row == mi_rows (out of bounds): test_depth tests
    // only the H shape (the boundary arm), then test_split_partition's
    // mi_row >= mi_rows guard returns false -> multiple on root.
    pt_defaults(&c);
    c.root_mi_row = 64; c.mi_rows = 64; c.mi_cols = 64;
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    c.root_split = 1; c.child_tot = 1;
    pt_emit(&c, ci++);
    // 41: root origin (8,8): update_part_neighs reads left[8]=8 / top[8]=25
    // -> 64x64 bsl 3 context bits left=1, above=1 -> ctx 15 (N rate 665 ->
    // root cost 6309); dropping update_part_neighs would leave ctx 12 (6127).
    pt_defaults(&c);
    c.root_mi_row = 8; c.root_mi_col = 8;
    c.root_tot = 3; c.root_shapes[0] = PART_N; c.root_shapes[1] = PART_H; c.root_shapes[2] = PART_V;
    pt_emit(&c, ci++);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    init_rate_tables();
    init_quad_planes();
    svt_aom_init_iscan();
    svt_aom_build_tx_org();
    emit_txsz();
    emit_txsz_wrap();
    emit_full();
    emit_full_pd0();
    emit_rd_quad();
    emit_txb();
    emit_txb_pd0();
    emit_txb_comp();
    emit_txb_upd();
    emit_ctxgen();
    emit_full_loop();
    emit_full_md_drl();
    emit_full_md();
    emit_tx_dct_only();
    emit_tx_start_end();
    emit_full_tx();
    emit_tx_cdf();
    emit_mode_cfg();
    emit_coeff_lvl();
    emit_cfl_alpha();
    emit_cfl_predict();
    emit_cfl_ac();
    emit_cfl_ac_comp();
    emit_cfl_cost();
    emit_cfl_pick();
    emit_cfl_uvrate();
    emit_part_ctx();
    emit_part_rate();
    emit_part_depth();
    emit_part_tree();
    return 0;
}
