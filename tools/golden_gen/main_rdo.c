// tools/golden_gen/main_rdo.c
// G2: the INDEPENDENT oracle for the l16 rate-estimation + mode-config
// surface. Expected values are produced by COMPILED SVT C (the verbatim
// extracts in svt_rdo_gen.c), never by the port. Output: golden lines
// diffed/committed as tools/golden_gen/expected_rdo.txt and read by
// src/l16_rdo/tests/test_rdo_golden.cpp.
//
// Fixture discipline: one deterministic 64-bit LCG (identical code on the
// C++ test side) generates pseudo-random icdf arrays and scalar inputs.
// The generated VALUES are not goldens - the goldens are the outputs the
// compiled SVT C writes for them.
//
// Build/run (see tools/golden_gen/README.md):
//   cmake --build build --config Release --target golden_rdo
//   build\tools\golden_gen\Release\golden_rdo.exe > expected_rdo.txt
// (write with an LF/ASCII writer, NOT the PowerShell 1> redirect - the
// UTF-16 trap is documented in AGENTS.md).
#include "svt_rdo_gen.c"

// The threaded CONFIG_ENABLE_INTER_INTRA shim (see rdo_shims.h). Driven at
// the pinned non-RTC build value 1 (EbConfigMacros.h:191).
int svtd_inter_intra_enabled = 1;

// ---- the shared LCG (identical transcription in test_rdo_golden.cpp) ----
static uint64_t g_lcg;
static void lcg_seed(uint64_t s) { g_lcg = s; }
static uint32_t lcg_next(void) {
    g_lcg = g_lcg * 6364136223846793005ULL + 1442695040888963407ULL;
    return (uint32_t)(g_lcg >> 33);
}

// AomCdfProb poison for the unwritten-context determinism contract.
#define RDO_POISON_BYTE 0xAA

// ---- icdf fixture generation ----
// Generates a valid icdf array of nsymbs symbols: non-increasing icdf,
// icdf[nsymbs] = AOM_ICDF(CDF_PROB_TOP) = 0. Occasionally duplicates cuts
// (p15 = 0 -> the EC_MIN_PROB clamp path) per the `allow_dupes` flag.
static void lcg_cdf(AomCdfProb* cdf, int nsymbs, int allow_dupes) {
    // cuts[0..nsymbs-1]: strictly-shaped boundary values in [4, 32764].
    int cuts[CDF_SIZE(16)];
    int i, j;
    for (i = 0; i < nsymbs; ++i) cuts[i] = 4 + (int)(lcg_next() % 32761);
    // ascending sort (icdf descending)
    for (i = 0; i < nsymbs; ++i)
        for (j = i + 1; j < nsymbs; ++j)
            if (cuts[j] < cuts[i]) { int t = cuts[i]; cuts[i] = cuts[j]; cuts[j] = t; }
    if (!allow_dupes) {
        for (i = 1; i < nsymbs; ++i)
            if (cuts[i] == cuts[i - 1] && cuts[i] < 32764) ++cuts[i];
    }
    for (i = 0; i < nsymbs; ++i) cdf[i] = (AomCdfProb)(CDF_PROB_TOP - cuts[i]);
    cdf[nsymbs] = AOM_ICDF(CDF_PROB_TOP);
}

// Print helpers.
static void print_ints(const char* tag, int case_idx, const int32_t* v, int n) {
    int i;
    printf("%s %d", tag, case_idx);
    for (i = 0; i < n; ++i) printf(" %d", v[i]);
    printf("\n");
}

// =====================================================================
// Section 1: svt_aom_get_syntax_rate_from_cdf (md_rate_estimation.c:50-69)
// =====================================================================
// 10 LCG cdf fixtures: 8 plain (symbol counts 2..13), 1 with duplicate
// cuts (the EC_MIN_PROB clamp), 1 crafted all-zero-gathered partition row
// (cdf[0] == 0 -> the early-exit + 6656 patch regime). Then the same 10
// through a permutation inv_map (the av1_ext_tx_inv DTT4_IDTX row, the
// inv_map path the ext-tx fills use).
// inv_map fixture for the sr_cdf_inv lines: the verbatim av1_ext_tx_inv
// row 2 (EXT_TX_SET_DTT4_IDTX, cabac_context_model.c:43-50 - the same
// extract carries the table; the test side transcribes these 16 values as
// an INPUT fixture, cited, and a wrong copy fails the compare loudly).
static const int32_t kInvMapDtt4Idtx[TX_TYPES] = {
    9, 0, 3, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

static void emit_sr_cdf(void) {
    int c;
    lcg_seed(0x52444F31ULL);  // "RDO1"
    for (c = 0; c < 10; ++c) {
        AomCdfProb cdf[CDF_SIZE(16)];
        int nsymbs = 2 + (int)(lcg_next() % 12);
        int allow_dupes = (c == 8);
        int32_t costs[CDF_SIZE(16) + 8];
        memset(costs, RDO_POISON_BYTE, sizeof(costs));
        lcg_cdf(cdf, nsymbs, allow_dupes);
        if (c == 9) {
            // the crafted partition row: gathered probs all zero
            int i;
            cdf[0] = (AomCdfProb)(CDF_PROB_TOP - 10000);  // NONE prob 10000
            for (i = 1; i <= 8; ++i) cdf[i] = cdf[0];     // HORZ..VERT_4 probs 0
            cdf[9] = AOM_ICDF(CDF_PROB_TOP);
            nsymbs = 9;
        }
        svt_aom_get_syntax_rate_from_cdf(costs, cdf, NULL);
        print_ints("sr_cdf", c, costs, nsymbs + 1);
        memset(costs, RDO_POISON_BYTE, sizeof(costs));
        svt_aom_get_syntax_rate_from_cdf(costs, cdf, kInvMapDtt4Idtx);
        print_ints("sr_cdf_inv", c, costs, TX_TYPES);
    }
}

// =====================================================================
// Section 2: svt_aom_estimate_syntax_rate (md_rate_estimation.c:76-364)
// =====================================================================
// 4 cases, all is_i_slice = true (the port's hardcoded path):
//   0: all guard flags 0 (the pinned-build default drive)
//   1: pic_filter_intra_level = 1
//   2: allow_screen_content_tools = 1
//   3: enable_restoration = 1 + allow_intrabc = 1
// Every family the shim context carries is emitted in full (poison
// 0xAA in the unwritten entries is part of the golden: the port must
// leave them unwritten too).
static FRAME_CONTEXT g_fc;
static MdRateEstimationContext g_me;

static void fill_fc_lcg(uint64_t seed) {
    int i, j, k, s;
    lcg_seed(seed);
    // every cdf family gets a random LCG array
    for (i = 0; i < PARTITION_CONTEXTS; ++i) lcg_cdf(g_fc.partition_cdf[i], 10, 1);
    for (i = 0; i < SKIP_CONTEXTS; ++i) {
        lcg_cdf(g_fc.skip_mode_cdfs[i], 2, 1);
        lcg_cdf(g_fc.skip_cdfs[i], 2, 1);
    }
    for (i = 0; i < KF_MODE_CONTEXTS; ++i)
        for (j = 0; j < KF_MODE_CONTEXTS; ++j) lcg_cdf(g_fc.kf_y_cdf[i][j], 13, 1);
    for (i = 0; i < BlockSize_GROUPS; ++i) lcg_cdf(g_fc.y_mode_cdf[i], 13, 1);
    for (i = 0; i < INTRA_INTER_CONTEXTS; ++i) lcg_cdf(g_fc.intra_inter_cdf[i], 2, 1);
    for (i = 0; i < CFL_ALLOWED_TYPES; ++i)
        for (j = 0; j < INTRA_MODES; ++j) lcg_cdf(g_fc.uv_mode_cdf[i][j], 14, 1);
    for (i = 0; i < SWITCHABLE_FILTER_CONTEXTS; ++i) lcg_cdf(g_fc.switchable_interp_cdf[i], 3, 1);
    lcg_cdf(g_fc.cfl_sign_cdf, 8, 1);
    for (i = 0; i < CFL_ALPHA_CONTEXTS; ++i) lcg_cdf(g_fc.cfl_alpha_cdf[i], 16, 1);
    for (i = 0; i < MAX_TX_CATS; ++i)
        for (j = 0; j < TX_SIZE_CONTEXTS; ++j) lcg_cdf(g_fc.tx_size_cdf[i][j], 3, 1);
    for (i = 0; i < TXFM_PARTITION_CONTEXTS; ++i) lcg_cdf(g_fc.txfm_partition_cdf[i], 2, 1);
    for (i = 0; i < EXT_TX_SETS_INTRA; ++i)
        for (j = 0; j < EXT_TX_SIZES; ++j)
            for (k = 0; k < INTRA_MODES; ++k) lcg_cdf(g_fc.intra_ext_tx_cdf[i][j][k], 16, 1);
    for (i = 0; i < EXT_TX_SETS_INTER; ++i)
        for (j = 0; j < EXT_TX_SIZES; ++j) lcg_cdf(g_fc.inter_ext_tx_cdf[i][j], 16, 1);
    for (i = 0; i < DIRECTIONAL_MODES; ++i) lcg_cdf(g_fc.angle_delta_cdf[i], 7, 1);
    lcg_cdf(g_fc.switchable_restore_cdf, 3, 1);
    lcg_cdf(g_fc.wiener_restore_cdf, 2, 1);
    lcg_cdf(g_fc.sgrproj_restore_cdf, 2, 1);
    lcg_cdf(g_fc.intrabc_cdf, 2, 1);
    lcg_cdf(g_fc.filter_intra_mode_cdf, 5, 1);
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.filter_intra_cdfs[i], 2, 1);
    for (i = 0; i < PALATTE_BSIZE_CTXS; ++i) {
        lcg_cdf(g_fc.palette_y_size_cdf[i], 7, 1);
        lcg_cdf(g_fc.palette_uv_size_cdf[i], 7, 1);
        for (j = 0; j < PALETTE_Y_MODE_CONTEXTS; ++j) lcg_cdf(g_fc.palette_y_mode_cdf[i][j], 2, 1);
    }
    for (i = 0; i < PALETTE_UV_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.palette_uv_mode_cdf[i], 2, 1);
    for (i = 0; i < PALETTE_SIZES; ++i)
        for (j = 0; j < PALETTE_COLOR_INDEX_CONTEXTS; ++j) {
            lcg_cdf(g_fc.palette_y_color_index_cdf[i][j], 8, 1);
            lcg_cdf(g_fc.palette_uv_color_index_cdf[i][j], 8, 1);
        }
    // NOTE: the !is_i_slice block's inter cdf families (single_ref/newmv/
    // zeromv/refmv/drl/comp_inter + the compound/wedge/motion families) are
    // filled at the END of this function, AFTER the token and nmvc/ndvc
    // draws, so the pre-P2-6 fixture stream (and every pre-P2-6 golden row)
    // is unchanged. The token families follow here.
    // token families
    for (i = 0; i < PLANE_TYPES; ++i)
        for (j = 0; j < 2; ++j) {
            lcg_cdf(g_fc.eob_flag_cdf16[i][j], 5, 1);
            lcg_cdf(g_fc.eob_flag_cdf32[i][j], 6, 1);
            lcg_cdf(g_fc.eob_flag_cdf64[i][j], 7, 1);
            lcg_cdf(g_fc.eob_flag_cdf128[i][j], 8, 1);
            lcg_cdf(g_fc.eob_flag_cdf256[i][j], 9, 1);
            lcg_cdf(g_fc.eob_flag_cdf512[i][j], 10, 1);
            lcg_cdf(g_fc.eob_flag_cdf1024[i][j], 11, 1);
        }
    for (i = 0; i < TX_SIZES; ++i) {
        for (j = 0; j < TXB_SKIP_CONTEXTS; ++j) lcg_cdf(g_fc.txb_skip_cdf[i][j], 2, 1);
        for (j = 0; j < PLANE_TYPES; ++j) {
            for (k = 0; k < SIG_COEF_CONTEXTS_EOB; ++k) lcg_cdf(g_fc.coeff_base_eob_cdf[i][j][k], 3, 1);
            for (k = 0; k < SIG_COEF_CONTEXTS; ++k) lcg_cdf(g_fc.coeff_base_cdf[i][j][k], 4, 1);
            for (k = 0; k < EOB_COEF_CONTEXTS; ++k) lcg_cdf(g_fc.eob_extra_cdf[i][j][k], 2, 1);
        }
        for (j = 0; j < PLANE_TYPES; ++j)
            for (k = 0; k < LEVEL_CONTEXTS; ++k) lcg_cdf(g_fc.coeff_br_cdf[AOMMIN(i, TX_32X32)][j][k], 4, 1);
    }
    for (i = 0; i < PLANE_TYPES; ++i)
        for (j = 0; j < DC_SIGN_CONTEXTS; ++j) lcg_cdf(g_fc.dc_sign_cdf[i][j], 2, 1);
    // nmvc / ndvc
    lcg_cdf(g_fc.nmvc.joints_cdf, 4, 1);
    lcg_cdf(g_fc.ndvc.joints_cdf, 4, 1);
    for (i = 0; i < 2; ++i) {
        NmvComponent* nc = &g_fc.nmvc.comps[i];
        NmvComponent* nd = &g_fc.ndvc.comps[i];
        lcg_cdf(nc->classes_cdf, 11, 1);
        lcg_cdf(nd->classes_cdf, 11, 1);
        for (j = 0; j < CLASS0_SIZE; ++j) {
            lcg_cdf(nc->class0_fp_cdf[j], 4, 1);
            lcg_cdf(nd->class0_fp_cdf[j], 4, 1);
        }
        lcg_cdf(nc->fp_cdf, 4, 1);
        lcg_cdf(nd->fp_cdf, 4, 1);
        lcg_cdf(nc->sign_cdf, 2, 1);
        lcg_cdf(nd->sign_cdf, 2, 1);
        lcg_cdf(nc->class0_hp_cdf, 2, 1);
        lcg_cdf(nd->class0_hp_cdf, 2, 1);
        lcg_cdf(nc->hp_cdf, 2, 1);
        lcg_cdf(nd->hp_cdf, 2, 1);
        lcg_cdf(nc->class0_cdf, 2, 1);
        lcg_cdf(nd->class0_cdf, 2, 1);
        for (j = 0; j < MV_OFFSET_BITS; ++j) {
            lcg_cdf(nc->bits_cdf[j], 2, 1);
            lcg_cdf(nd->bits_cdf[j], 2, 1);
        }
    }
    // P2-6: the !is_i_slice inter cdf families (appended draws; the same
    // fill order is transcribed in test_rdo_golden.cpp fillFixtures).
    for (i = 0; i < COMP_INTER_CONTEXTS; ++i) lcg_cdf(g_fc.comp_inter_cdf[i], 2, 1);
    for (i = 0; i < REF_CONTEXTS; ++i)
        for (j = 0; j < SINGLE_REFS - 1; ++j) lcg_cdf(g_fc.single_ref_cdf[i][j], 2, 1);
    for (i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i) lcg_cdf(g_fc.comp_ref_type_cdf[i], 2, 1);
    for (i = 0; i < UNI_COMP_REF_CONTEXTS; ++i)
        for (j = 0; j < UNIDIR_COMP_REFS - 1; ++j) lcg_cdf(g_fc.uni_comp_ref_cdf[i][j], 2, 1);
    for (i = 0; i < REF_CONTEXTS; ++i)
        for (j = 0; j < FWD_REFS - 1; ++j) lcg_cdf(g_fc.comp_ref_cdf[i][j], 2, 1);
    for (i = 0; i < REF_CONTEXTS; ++i)
        for (j = 0; j < BWD_REFS - 1; ++j) lcg_cdf(g_fc.comp_bwdref_cdf[i][j], 2, 1);
    for (i = 0; i < INTER_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.inter_compound_mode_cdf[i], 8, 1);
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.compound_type_cdf[i], 2, 1);
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.wedge_idx_cdf[i], 16, 1);
    for (i = 0; i < BlockSize_GROUPS; ++i) {
        lcg_cdf(g_fc.interintra_cdf[i], 2, 1);
        lcg_cdf(g_fc.interintra_mode_cdf[i], 4, 1);
    }
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.wedge_interintra_cdf[i], 2, 1);
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.motion_mode_cdf[i], 3, 1);
    for (i = 0; i < BLOCK_SIZES_ALL; ++i) lcg_cdf(g_fc.obmc_cdf[i], 2, 1);
    for (i = 0; i < COMP_INDEX_CONTEXTS; ++i) lcg_cdf(g_fc.compound_index_cdf[i], 2, 1);
    for (i = 0; i < COMP_GROUP_IDX_CONTEXTS; ++i) lcg_cdf(g_fc.comp_group_idx_cdf[i], 2, 1);
    for (i = 0; i < NEWMV_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.newmv_cdf[i], 2, 1);
    for (i = 0; i < GLOBALMV_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.zeromv_cdf[i], 2, 1);
    for (i = 0; i < REFMV_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.refmv_cdf[i], 2, 1);
    for (i = 0; i < DRL_MODE_CONTEXTS; ++i) lcg_cdf(g_fc.drl_cdf[i], 2, 1);
    (void)s;
}

static void emit_estimate_syntax_rate(void) {
    static const struct { uint8_t fi, sc, rs, ib; } cases[4] = {
        {0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 1},
    };
    int c, i, j;
    fill_fc_lcg(0x52444F32ULL);  // "RDO2" - one fixture set, four flag drives
    for (c = 0; c < 4; ++c) {
        memset(&g_me, RDO_POISON_BYTE, sizeof(g_me));
        g_me.nmvcoststack[0] = NULL;
        g_me.nmvcoststack[1] = NULL;
        svt_aom_estimate_syntax_rate(&g_me, 1 /* is_i_slice, the hardcoded port path */,
                                     cases[c].fi, cases[c].sc, cases[c].rs, cases[c].ib, &g_fc);
        printf("sr_ctx_init %d %u\n", c, (unsigned)g_me.initialized);
        print_ints("sr_ctx_p", c, &g_me.partition_fac_bits[0][0], PARTITION_CONTEXTS * EXT_PARTITION_TYPES);
        print_ints("sr_ctx_pva", c, &g_me.partition_vert_alike_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_ctx_pha", c, &g_me.partition_horz_alike_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_ctx_pva128", c, &g_me.partition_vert_alike_128x128_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_ctx_pha128", c, &g_me.partition_horz_alike_128x128_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_ctx_skm", c, &g_me.skip_mode_fac_bits[0][0], SKIP_CONTEXTS * 2);
        print_ints("sr_ctx_sk", c, &g_me.skip_fac_bits[0][0], SKIP_CONTEXTS * 2);
        print_ints("sr_ctx_ym", c, &g_me.y_mode_fac_bits[0][0][0],
                   KF_MODE_CONTEXTS * KF_MODE_CONTEXTS * INTRA_MODES);
        print_ints("sr_ctx_mbm", c, &g_me.mb_mode_fac_bits[0][0], BlockSize_GROUPS * INTRA_MODES);
        print_ints("sr_ctx_uvm", c, &g_me.intra_uv_mode_fac_bits[0][0][0],
                   CFL_ALLOWED_TYPES * INTRA_MODES * UV_INTRA_MODES);
        print_ints("sr_ctx_fim", c, g_me.filter_intra_mode_fac_bits, FILTER_INTRA_MODES);
        print_ints("sr_ctx_fi", c, &g_me.filter_intra_fac_bits[0][0], BLOCK_SIZES_ALL * 2);
        print_ints("sr_ctx_swi", c, &g_me.switchable_interp_fac_bitss[0][0],
                   SWITCHABLE_FILTER_CONTEXTS * SWITCHABLE_FILTERS);
        print_ints("sr_ctx_palsizey", c, &g_me.palette_ysize_fac_bits[0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_SIZES);
        print_ints("sr_ctx_palsizeuv", c, &g_me.palette_uv_size_fac_bits[0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_SIZES);
        print_ints("sr_ctx_palymode", c, &g_me.palette_ymode_fac_bits[0][0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_Y_MODE_CONTEXTS * 2);
        print_ints("sr_ctx_paluvmode", c, &g_me.palette_uv_mode_fac_bits[0][0],
                   PALETTE_UV_MODE_CONTEXTS * 2);
        print_ints("sr_ctx_palcoly", c, &g_me.palette_ycolor_fac_bitss[0][0][0],
                   PALETTE_SIZES * PALETTE_COLOR_INDEX_CONTEXTS * PALETTE_COLORS);
        print_ints("sr_ctx_palcoluv", c, &g_me.palette_uv_color_fac_bits[0][0][0],
                   PALETTE_SIZES * PALETTE_COLOR_INDEX_CONTEXTS * PALETTE_COLORS);
        print_ints("sr_ctx_cfl", c, &g_me.cfl_alpha_fac_bits[0][0][0],
                   CFL_JOINT_SIGNS * CFL_PRED_PLANES * CFL_ALPHABET_SIZE);
        print_ints("sr_ctx_txs", c, &g_me.tx_size_fac_bits[0][0][0],
                   MAX_TX_CATS * TX_SIZE_CONTEXTS * (MAX_TX_DEPTH + 1));
        print_ints("sr_ctx_txfmp", c, &g_me.txfm_partition_fac_bits[0][0], TXFM_PARTITION_CONTEXTS * 2);
        print_ints("sr_ctx_itx", c, &g_me.intra_tx_type_fac_bits[0][0][0][0],
                   EXT_TX_SETS_INTRA * EXT_TX_SIZES * INTRA_MODES * TX_TYPES);
        print_ints("sr_ctx_etx", c, &g_me.inter_tx_type_fac_bits[0][0][0],
                   EXT_TX_SETS_INTER * EXT_TX_SIZES * TX_TYPES);
        print_ints("sr_ctx_ang", c, &g_me.angle_delta_fac_bits[0][0],
                   DIRECTIONAL_MODES * (2 * MAX_ANGLE_DELTA + 1));
        print_ints("sr_ctx_rs", c, g_me.switchable_restore_fac_bits, RESTORE_SWITCHABLE_TYPES);
        print_ints("sr_ctx_wn", c, g_me.wiener_restore_fac_bits, 2);
        print_ints("sr_ctx_sg", c, g_me.sgrproj_restore_fac_bits, 2);
        print_ints("sr_ctx_ib", c, g_me.intrabc_fac_bits, 2);
    }
    // poison-note: g_me.nmv costs / inter families stay 0xAA-poisoned here
    // (not written by the is_i_slice path); they are covered by the
    // estimate_mv_rate / estimate_coefficients_rate sections.
    (void)i; (void)j;
}

// =====================================================================
// Section 3: svt_aom_estimate_coefficients_rate (md_rate_estimation.c:486-584)
// =====================================================================
static void emit_estimate_coefficients_rate(void) {
    int c, tx, pl;
    for (c = 0; c < 2; ++c) {
        fill_fc_lcg(0x52444F33ULL + (uint64_t)c);  // "RDO3"+c
        memset(&g_me, RDO_POISON_BYTE, sizeof(g_me));
        svt_aom_estimate_coefficients_rate(&g_me, &g_fc);
        for (tx = 0; tx < TX_SIZES; ++tx)
            for (pl = 0; pl < PLANE_TYPES; ++pl) {
                const LvMapCoeffCost* p = &g_me.coeff_fac_bits[tx][pl];
                char tag[64];
                sprintf(tag, "cr_ctx_skip_%d_%d", tx, pl);
                print_ints(tag, c, &p->txb_skip_cost[0][0], TXB_SKIP_CONTEXTS * 2);
                sprintf(tag, "cr_ctx_beob_%d_%d", tx, pl);
                print_ints(tag, c, &p->base_eob_cost[0][0], SIG_COEF_CONTEXTS_EOB * 3);
                sprintf(tag, "cr_ctx_base_%d_%d", tx, pl);
                print_ints(tag, c, &p->base_cost[0][0], SIG_COEF_CONTEXTS * 8);
                sprintf(tag, "cr_ctx_xtra_%d_%d", tx, pl);
                print_ints(tag, c, &p->eob_extra_cost[0][0], EOB_COEF_CONTEXTS * 2);
                sprintf(tag, "cr_ctx_dcs_%d_%d", tx, pl);
                print_ints(tag, c, &p->dc_sign_cost[0][0], DC_SIGN_CONTEXTS * 2);
                sprintf(tag, "cr_ctx_lps_%d_%d", tx, pl);
                print_ints(tag, c, &p->lps_cost[0][0],
                           LEVEL_CONTEXTS * (COEFF_BASE_RANGE + 1 + COEFF_BASE_RANGE + 1));
            }
        (void)pl;
        // the full [7][2] eob_frac_bits block in one line (the LvMapEobCost
        // rows are contiguous, so &eob_frac_bits[0][0] spans all 7 x 2 x 22
        // ints regardless of plane split)
        print_ints("cr_ctx_eob", c, &g_me.eob_frac_bits[0][0].eob_cost[0][0], 7 * 2 * 2 * 11);
    }
}

// =====================================================================
// Section 4: svt_aom_estimate_mv_rate (md_rate_estimation.c:449-479)
// =====================================================================
// The pcs wall is threaded through a minimal shim (rdo_shims.h): the
// function reads pcs->approx_inter_rate, pcs->ppcs->frm_hdr and the
// nmvc/ndvc cdf families - nothing else. The nmv cost rows are emitted
// at a FIXED boundary-covering magnitude set (every MvClassType base and
// first-over-base magnitude, both signs) instead of the 32,767-entry
// rows - the enumerated class surface, not a spot check.
static const int32_t kMvProbe[27] = {
    0, 1, 2, 3, 4, 8, 16, 17, 32, 33, 64, 65, 128, 129, 256, 257,
    512, 513, 1024, 1025, 2048, 2049, 4096, 4097, 8192, 8193, 16383,
};
#define MV_PROBE_N 27

static PictureParentControlSet g_ppcs;
static SequenceControlSet g_scs;
static PictureControlSet g_pcs;

static void print_mv_row(const char* tag, int case_idx, const int32_t* base /* &row[MV_MAX] */) {
    int i;
    printf("%s %d", tag, case_idx);
    for (i = 0; i < MV_PROBE_N; ++i) {
        int v = kMvProbe[i];
        printf(" %d", base[-v]);
        if (i != 0) printf(" %d", base[v]);
    }
    printf("\n");
}

static void emit_estimate_mv_rate(void) {
    static const struct { int approx, hp, intrabc; } cases[4] = {
        {1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0, 0, 1},
    };
    int c;
    fill_fc_lcg(0x52444F34ULL);  // "RDO4"
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    for (c = 0; c < 4; ++c) {
        memset(&g_me, RDO_POISON_BYTE, sizeof(g_me));
        g_pcs.approx_inter_rate = cases[c].approx;
        g_ppcs.frm_hdr.allow_high_precision_mv = (uint8_t)cases[c].hp;
        g_ppcs.frm_hdr.allow_intrabc = (uint8_t)cases[c].intrabc;
        svt_aom_estimate_mv_rate(&g_pcs, &g_me, &g_fc);
        print_ints("mv_ctx_vec", c, g_me.nmv_vec_cost, MV_JOINTS);
        print_mv_row("mv_ctx_lp0", c, &g_me.nmv_costs[0][MV_MAX]);
        print_mv_row("mv_ctx_lp1", c, &g_me.nmv_costs[1][MV_MAX]);
        print_mv_row("mv_ctx_hp0", c, &g_me.nmv_costs_hp[0][MV_MAX]);
        print_mv_row("mv_ctx_hp1", c, &g_me.nmv_costs_hp[1][MV_MAX]);
        print_ints("mv_ctx_dvjoint", c, g_me.dv_joint_cost, MV_JOINTS);
        print_mv_row("mv_ctx_dv0", c, &g_me.dv_cost[0][MV_MAX]);
        print_mv_row("mv_ctx_dv1", c, &g_me.dv_cost[1][MV_MAX]);
    }
}

// =====================================================================
// Section 5: the allowed predicates (mode_decision.{h,c})
// =====================================================================
static void emit_allowed_predicates(void) {
    int bs, mode;
    static const int rf[6][2] = {{0, 0}, {1, 0}, {1, 1}, {2, 0}, {0, 1}, {7, 3}};
    int r;
    for (bs = 0; bs < BLOCK_SIZES_ALL; ++bs) {
        printf("iia_bs %d %d\n", bs, svt_aom_is_interintra_allowed_bsize((BlockSize)bs));
        printf("fia_bs %d %d\n", bs, svt_aom_filter_intra_allowed_bsize((BlockSize)bs));
    }
    for (mode = 0; mode < MB_MODE_COUNT; ++mode)
        printf("iia_mode %d %d\n", mode, svt_aom_is_interintra_allowed_mode((PredictionMode)mode));
    for (r = 0; r < 6; ++r)
        printf("iia_ref %d %d %d\n", rf[r][0], rf[r][1],
               svt_aom_is_interintra_allowed_ref((const MvReferenceFrame*)rf[r]));
}

// =====================================================================
// Section 6: the enc_mode_config.c pure getters
// =====================================================================
static void emit_mode_config_getters(void) {
    static const EncMode ems[15] = {ENC_MR, ENC_M0, ENC_M1, ENC_M2, ENC_M3, ENC_M4, ENC_M5,
                                    ENC_M6, ENC_M7, ENC_M8, ENC_M9, ENC_M10, ENC_M11, ENC_M12, ENC_M13};
    static const uint8_t skip_perc[11] = {0, 24, 25, 49, 50, 75, 76, 94, 95, 96, 100};
    int em, res, nl, fd, ib, sp, cl, r;
    PictureControlSet pcs;
    PictureParentControlSet ppcs;
    SequenceControlSet scs;
    pcs.ppcs = &ppcs;
    pcs.scs = &scs;
    cl = NORMAL_LVL;  // the main sweep's coeff_lvl; the boundary sweep re-drives it below

    // qp-based th scaling: the full qp domain x both enable arms
    for (r = 0; r < 2; ++r) {
        int qp;
        for (qp = 0; qp <= MAX_QP_VALUE; ++qp) {
            uint32_t qw = 0, qwd = 0;
            svt_aom_get_qp_based_th_scaling_factors(r != 0, &qw, &qwd, (uint32_t)qp);
            printf("qp_th %u %d %u %u\n", (unsigned)qp, r, (unsigned)qw, (unsigned)qwd);
        }
    }

    // wn/sg/me8x8/maxcan/nic-level: full preset x resolution enumeration
    for (em = 0; em < 15; ++em) {
        for (res = 0; res < INPUT_SIZE_COUNT; ++res) {
            for (nl = 0; nl < 2; ++nl) {
                printf("wn_def %d %d %d %d\n", ems[em], res, nl,
                       svt_aom_get_wn_filter_level_default(ems[em], (uint8_t)res, nl != 0));
                for (fd = 0; fd < 3; ++fd) {
                    printf("sg_def %d %d %d %d\n", ems[em], res, fd,
                           svt_aom_get_sg_filter_level_default(ems[em], (uint8_t)res, (uint8_t)fd));
                    for (ib = 0; ib < 2; ++ib) {
                        pcs.coeff_lvl = (uint8_t)cl;
                        pcs.ref_skip_percentage = skip_perc[4];
                        printf("dlf_def %d %d %d %d %d %d %d %d\n", (int)skip_perc[4], cl, ems[em], nl, fd, res,
                               ib, get_dlf_level_default(&pcs, ems[em], (uint8_t)nl, (uint8_t)fd,
                                                         (ResolutionRange)res, ib));
                    }
                }
            }
            printf("wn_rtc %d %d\n", res, svt_aom_get_wn_filter_level_rtc((uint8_t)res));
            for (fd = 0; fd < 3; ++fd)
                printf("sg_rtc %d %d %d\n", res, fd, svt_aom_get_sg_filter_level_rtc((uint8_t)res, (uint8_t)fd));
            printf("me8x8 %d %d %d\n", ems[em], res, svt_aom_get_enable_me_8x8(ems[em], (ResolutionRange)res, 0));
            printf("me8x8r %d %d %d\n", ems[em], res, svt_aom_get_enable_me_8x8(ems[em], (ResolutionRange)res, 1));
            printf("maxcan %d %d %d\n", ems[em], 0, svt_aom_get_max_can_count(ems[em], 0));
            printf("maxcan %d %d %d\n", ems[em], 1, svt_aom_get_max_can_count(ems[em], 1));
            for (ib = 0; ib < 2; ++ib)
                printf("niclev_def %d %d %d\n", ems[em], ib, svt_aom_get_nic_level_default(ems[em], (uint8_t)ib));
            printf("niclev_rtc %d %d\n", ems[em], svt_aom_get_nic_level_rtc(ems[em]));
            printf("niclev_ai %d %d\n", ems[em], svt_aom_get_nic_level_allintra(ems[em]));
            printf("wn_ai %d %d\n", ems[em], svt_aom_get_wn_filter_level_allintra(ems[em]));
            printf("sg_ai %d %d\n", ems[em], svt_aom_get_sg_filter_level_allintra(ems[em]));
        }
        for (fd = 0; fd < 3; ++fd) {
            printf("dlf_ai %d %d %d %d\n", ems[em], fd, 3,
                   get_dlf_level_allintra(ems[em], (uint8_t)fd, INPUT_SIZE_1080p_RANGE));
            printf("dlf_ai %d %d %d %d\n", ems[em], fd, 1,
                   get_dlf_level_allintra(ems[em], (uint8_t)fd, INPUT_SIZE_360p_RANGE));
        }
        // dlf_rtc + dlf_modulation sweeps over the skip-percentage boundaries
        for (sp = 0; sp < 11; ++sp) {
            pcs.ref_skip_percentage = skip_perc[sp];
            for (ib = 0; ib < 2; ++ib)
                printf("dlf_rtc %d %d %d %d\n", skip_perc[sp], ems[em], ib,
                       get_dlf_level_rtc(&pcs, ems[em], ib));
            {
                uint8_t lvl3 = 3, lvl6 = 6, lvl8 = 8;
                dlf_level_modulation(&pcs, &lvl3, 1);
                printf("dlf_mod %d 1 3 %d\n", skip_perc[sp], lvl3);
                dlf_level_modulation(&pcs, &lvl6, 2);
                printf("dlf_mod %d 2 6 %d\n", skip_perc[sp], lvl6);
                dlf_level_modulation(&pcs, &lvl8, 3);
                printf("dlf_mod %d 3 8 %d\n", skip_perc[sp], lvl8);
            }
        }
    }
    // coeff_lvl boundary on the M10/M11 dlf default arm
    for (cl = 0; cl < 4; ++cl) {
        pcs.coeff_lvl = (uint8_t)cl;
        pcs.ref_skip_percentage = 90;
        printf("dlf_def_cl %d %d %d\n", cl, 0, get_dlf_level_default(&pcs, ENC_M10, 0, 0, INPUT_SIZE_720p_RANGE, 0));
        printf("dlf_def_cl %d %d %d\n", cl, 1, get_dlf_level_default(&pcs, ENC_M11, 1, 0, INPUT_SIZE_720p_RANGE, 1));
    }
}

// =====================================================================
// Section 7: svt_aom_set_nic_controls (enc_mode_config.c:4588-4966)
// =====================================================================
static void emit_set_nic_controls(void) {
    int lvl;
    ModeDecisionContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    // nic_level 0..11 = the switch arms; 12 = the Release default arm
    // (assert compiled out: writes only the tail scaling block from the
    // LEVEL-0 row + md_staging_mode 0).
    for (lvl = 0; lvl <= 12; ++lvl) {
        uint8_t ret;
        memset(&ctx.nic_ctrls, RDO_POISON_BYTE, sizeof(ctx.nic_ctrls));
        ret = svt_aom_set_nic_controls(&ctx, (uint8_t)lvl);
        printf("nic %d %u %u %u %u %u", lvl, (unsigned)ret,
               (unsigned)ctx.nic_ctrls.scaling_ctrls.stage1_scaling_num,
               (unsigned)ctx.nic_ctrls.scaling_ctrls.stage2_scaling_num,
               (unsigned)ctx.nic_ctrls.scaling_ctrls.stage3_scaling_num,
               (unsigned)ctx.nic_ctrls.md_staging_mode);
        printf(" %llu %u %llu %u %llu %u %u %u",
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds1_class_th,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds1_band_cnt,
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds2_class_th,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds2_band_cnt,
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds3_class_th,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.i_mds3_class_th_mult,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds3_band_cnt,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.enable_skipping_mds1);
        printf(" %llu %llu %u %llu %u %u %llu %u\n",
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds1_cand_base_th_intra,
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds1_cand_base_th_inter,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds1_cand_th_rank_factor,
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds2_cand_base_th,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds2_cand_th_rank_factor,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.mds2_relative_dev_th,
               (unsigned long long)ctx.nic_ctrls.pruning_ctrls.mds3_cand_base_th,
               (unsigned)ctx.nic_ctrls.pruning_ctrls.merge_inter_cands_mult);
    }
    // the ctx = NULL memory-allocation call shape: return value only
    for (lvl = 0; lvl <= 11; ++lvl)
        printf("nic_null %d %u\n", lvl, svt_aom_set_nic_controls(NULL, (uint8_t)lvl));
}

// =====================================================================
// Section 8: set_cand_reduction_ctrls (enc_mode_config.c:4164-4394)
// =====================================================================
// Deterministic LCG combos over the wall parameters + boundary corners.
static void emit_set_cand_reduction(void) {
    static const uint8_t levels[8] = {0, 1, 2, 3, 4, 5, 6, 7};  // 7 = Release default arm
    int it;
    PictureControlSet pcs;
    PictureParentControlSet ppcs;
    SequenceControlSet scs;
    ModeDecisionContext ctx;
    pcs.ppcs = &ppcs;
    pcs.scs = &scs;
    lcg_seed(0x52444F35ULL);  // "RDO5"
    for (it = 0; it < 120; ++it) {
        uint8_t level = levels[it % 8];
        int32_t pd1 = (int32_t)(lcg_next() % 6) - 1;  // REGULAR_PD1..LPD1_LVL_4
        ppcs.update_type = (lcg_next() & 1) ? SVT_AV1_LF_UPDATE : SVT_AV1_KF_UPDATE;
        scs.static_config.rtc = (uint8_t)(lcg_next() & 1);
        ppcs.hierarchical_levels = (uint8_t)(lcg_next() % 6);
        ppcs.ref_list0_count_try = (uint8_t)(1 + lcg_next() % 2);
        ppcs.ref_list1_count_try = (uint8_t)(1 + lcg_next() % 2);
        ppcs.use_best_me_unipred_cand_only = (uint8_t)(lcg_next() & 1);
        {
            uint32_t picture_qp = lcg_next() % 64;
            uint32_t me8v = lcg_next() % 70000;
            uint32_t me64d = lcg_next() % 70000;
            uint8_t l0s = (uint8_t)(lcg_next() & 1), l1s = (uint8_t)(lcg_next() & 1);
            uint8_t rsp = (uint8_t)(lcg_next() % 101);
            ctx.lpd1_ctrls.pd1_level = (Pd1Level)pd1;
            memset(&ctx.cand_reduction_ctrls, RDO_POISON_BYTE, sizeof(ctx.cand_reduction_ctrls));
            set_cand_reduction_ctrls(&pcs, &ctx, level, picture_qp, me8v, me64d, l0s, l1s, rsp);
            printf("crd %d %d %u %u %u %u %u %u %u %d", it, level, (unsigned)picture_qp, (unsigned)me8v,
                   (unsigned)me64d, l0s, l1s, rsp, (unsigned)ppcs.update_type, (int)ctx.lpd1_ctrls.pd1_level);
            printf(" %u %u %u", scs.static_config.rtc, ppcs.hierarchical_levels,
                   (unsigned)ppcs.ref_list0_count_try);
            printf(" %u %u", ppcs.ref_list1_count_try, ppcs.use_best_me_unipred_cand_only);
            printf(" |");
            printf(" %d %d %d %d %d %d %d %u %u %u %u %u\n",
                   ctx.cand_reduction_ctrls.reduce_filter_intra,
                   ctx.cand_reduction_ctrls.redundant_cand_ctrls.score_th,
                   ctx.cand_reduction_ctrls.redundant_cand_ctrls.mag_th,
                   ctx.cand_reduction_ctrls.near_count_ctrls.enabled,
                   ctx.cand_reduction_ctrls.near_count_ctrls.near_count,
                   ctx.cand_reduction_ctrls.near_count_ctrls.near_near_count,
                   ctx.cand_reduction_ctrls.lpd1_mvp_best_me_list,
                   (unsigned)ctx.cand_reduction_ctrls.use_neighbouring_mode_ctrls.enabled,
                   (unsigned)ctx.cand_reduction_ctrls.cand_elimination_ctrls.enabled,
                   (unsigned)ctx.cand_reduction_ctrls.cand_elimination_ctrls.dc_only_th,
                   (unsigned)ctx.cand_reduction_ctrls.cand_elimination_ctrls.skip_dc_th,
                   (unsigned)ctx.cand_reduction_ctrls.reduce_unipred_candidates);
        }
    }
}

// =====================================================================
// Section 9 (P2-6): svt_aom_estimate_syntax_rate with is_i_slice = false
// =====================================================================
// The !is_i_slice block (md_rate_estimation.c:270-363) fills the inter rate
// families and re-exercises the intra/inter flag family. Same 4 flag drives
// as Section 2 (g_me poisoned 0xAA first); one shared fc fixture
// (fill_fc_lcg 0x52444F32, now including the appended inter cdf draws).
// Emitted at the END of the golden file so every pre-P2-6 row is unchanged;
// tags are sr_inter_* so the Section-2 replay's forward-only cursor is not
// affected. Dedicated sr_inter_* spans for the new families; the shared
// spans are re-emitted under sr_inter_* (the reference's layout-UB landings
// in the is_i_slice = false end state are exempted/pinned in the replay).
static void emit_estimate_syntax_rate_inter(void) {
    static const struct { uint8_t fi, sc, rs, ib; } cases[4] = {
        {0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 1},
    };
    int c;
    fill_fc_lcg(0x52444F32ULL);  // "RDO2" - the same fixture as Section 2
    for (c = 0; c < 4; ++c) {
        memset(&g_me, RDO_POISON_BYTE, sizeof(g_me));
        g_me.nmvcoststack[0] = NULL;
        g_me.nmvcoststack[1] = NULL;
        svt_aom_estimate_syntax_rate(&g_me, false /* is_i_slice */, cases[c].fi, cases[c].sc, cases[c].rs,
                                     cases[c].ib, &g_fc);
        printf("sr_inter_init %d %u\n", c, (unsigned)g_me.initialized);
        print_ints("sr_inter_p", c, &g_me.partition_fac_bits[0][0], PARTITION_CONTEXTS * EXT_PARTITION_TYPES);
        print_ints("sr_inter_pva", c, &g_me.partition_vert_alike_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_inter_pha", c, &g_me.partition_horz_alike_fac_bits[0][0], PARTITION_CONTEXTS * 2);
        print_ints("sr_inter_pva128", c, &g_me.partition_vert_alike_128x128_fac_bits[0][0],
                   PARTITION_CONTEXTS * 2);
        print_ints("sr_inter_pha128", c, &g_me.partition_horz_alike_128x128_fac_bits[0][0],
                   PARTITION_CONTEXTS * 2);
        print_ints("sr_inter_skm", c, &g_me.skip_mode_fac_bits[0][0], SKIP_CONTEXTS * 2);
        print_ints("sr_inter_sk", c, &g_me.skip_fac_bits[0][0], SKIP_CONTEXTS * 2);
        print_ints("sr_inter_ym", c, &g_me.y_mode_fac_bits[0][0][0],
                   KF_MODE_CONTEXTS * KF_MODE_CONTEXTS * INTRA_MODES);
        print_ints("sr_inter_mbm", c, &g_me.mb_mode_fac_bits[0][0], BlockSize_GROUPS * INTRA_MODES);
        print_ints("sr_inter_uvm", c, &g_me.intra_uv_mode_fac_bits[0][0][0],
                   CFL_ALLOWED_TYPES * INTRA_MODES * UV_INTRA_MODES);
        print_ints("sr_inter_fim", c, g_me.filter_intra_mode_fac_bits, FILTER_INTRA_MODES);
        print_ints("sr_inter_fi", c, &g_me.filter_intra_fac_bits[0][0], BLOCK_SIZES_ALL * 2);
        print_ints("sr_inter_swi", c, &g_me.switchable_interp_fac_bitss[0][0],
                   SWITCHABLE_FILTER_CONTEXTS * SWITCHABLE_FILTERS);
        print_ints("sr_inter_palsizey", c, &g_me.palette_ysize_fac_bits[0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_SIZES);
        print_ints("sr_inter_palsizeuv", c, &g_me.palette_uv_size_fac_bits[0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_SIZES);
        print_ints("sr_inter_palymode", c, &g_me.palette_ymode_fac_bits[0][0][0],
                   PALATTE_BSIZE_CTXS * PALETTE_Y_MODE_CONTEXTS * 2);
        print_ints("sr_inter_paluvmode", c, &g_me.palette_uv_mode_fac_bits[0][0],
                   PALETTE_UV_MODE_CONTEXTS * 2);
        print_ints("sr_inter_palcoly", c, &g_me.palette_ycolor_fac_bitss[0][0][0],
                   PALETTE_SIZES * PALETTE_COLOR_INDEX_CONTEXTS * PALETTE_COLORS);
        print_ints("sr_inter_palcoluv", c, &g_me.palette_uv_color_fac_bits[0][0][0],
                   PALETTE_SIZES * PALETTE_COLOR_INDEX_CONTEXTS * PALETTE_COLORS);
        print_ints("sr_inter_cfl", c, &g_me.cfl_alpha_fac_bits[0][0][0],
                   CFL_JOINT_SIGNS * CFL_PRED_PLANES * CFL_ALPHABET_SIZE);
        print_ints("sr_inter_txs", c, &g_me.tx_size_fac_bits[0][0][0],
                   MAX_TX_CATS * TX_SIZE_CONTEXTS * (MAX_TX_DEPTH + 1));
        print_ints("sr_inter_txfmp", c, &g_me.txfm_partition_fac_bits[0][0], TXFM_PARTITION_CONTEXTS * 2);
        print_ints("sr_inter_itx", c, &g_me.intra_tx_type_fac_bits[0][0][0][0],
                   EXT_TX_SETS_INTRA * EXT_TX_SIZES * INTRA_MODES * TX_TYPES);
        print_ints("sr_inter_etx", c, &g_me.inter_tx_type_fac_bits[0][0][0],
                   EXT_TX_SETS_INTER * EXT_TX_SIZES * TX_TYPES);
        print_ints("sr_inter_ang", c, &g_me.angle_delta_fac_bits[0][0],
                   DIRECTIONAL_MODES * (2 * MAX_ANGLE_DELTA + 1));
        print_ints("sr_inter_rs", c, g_me.switchable_restore_fac_bits, RESTORE_SWITCHABLE_TYPES);
        print_ints("sr_inter_wn", c, g_me.wiener_restore_fac_bits, 2);
        print_ints("sr_inter_sg", c, g_me.sgrproj_restore_fac_bits, 2);
        print_ints("sr_inter_ib", c, g_me.intrabc_fac_bits, 2);
        // The P2-6 inter families (md_rate_estimation.c:270-363).
        print_ints("sr_inter_mvn", c, &g_me.new_mv_mode_fac_bits[0][0], NEWMV_MODE_CONTEXTS * 2);
        print_ints("sr_inter_zvm", c, &g_me.zero_mv_mode_fac_bits[0][0], GLOBALMV_MODE_CONTEXTS * 2);
        print_ints("sr_inter_rmv", c, &g_me.ref_mv_mode_fac_bits[0][0], REFMV_MODE_CONTEXTS * 2);
        print_ints("sr_inter_drl", c, &g_me.drl_mode_fac_bits[0][0], DRL_MODE_CONTEXTS * 2);
        print_ints("sr_inter_mm", c, &g_me.motion_mode_fac_bits[0][0], BLOCK_SIZES_ALL * MOTION_MODES);
        print_ints("sr_inter_mm1", c, &g_me.motion_mode_fac_bits1[0][0], BLOCK_SIZES_ALL * 2);
        print_ints("sr_inter_icm", c, &g_me.inter_compound_mode_fac_bits[0][0],
                   INTER_MODE_CONTEXTS * INTER_COMPOUND_MODES);
        print_ints("sr_inter_ct", c, &g_me.compound_type_fac_bits[0][0], BLOCK_SIZES_ALL * MASKED_COMPOUND_TYPES);
        print_ints("sr_inter_sr", c, &g_me.single_ref_fac_bits[0][0][0], REF_CONTEXTS * (SINGLE_REFS - 1) * 2);
        print_ints("sr_inter_crt", c, &g_me.comp_ref_type_fac_bits[0][0], COMP_REF_TYPE_CONTEXTS * 2);
        print_ints("sr_inter_ucr", c, &g_me.uni_comp_ref_fac_bits[0][0][0],
                   UNI_COMP_REF_CONTEXTS * (UNIDIR_COMP_REFS - 1) * 2);
        print_ints("sr_inter_cr", c, &g_me.comp_ref_fac_bits[0][0][0], REF_CONTEXTS * (FWD_REFS - 1) * 2);
        print_ints("sr_inter_cbr", c, &g_me.comp_bwd_ref_fac_bits[0][0][0],
                   REF_CONTEXTS * (BWD_REFS - 1) * 2);
        print_ints("sr_inter_ci", c, &g_me.comp_idx_fac_bits[0][0], COMP_INDEX_CONTEXTS * 2);
        print_ints("sr_inter_cgi", c, &g_me.comp_group_idx_fac_bits[0][0], COMP_GROUP_IDX_CONTEXTS * 2);
        print_ints("sr_inter_cm", c, &g_me.comp_inter_fac_bits[0][0], COMP_INTER_CONTEXTS * 2);
        print_ints("sr_inter_w", c, &g_me.wedge_idx_fac_bits[0][0], BLOCK_SIZES_ALL * 16);
        print_ints("sr_inter_ii", c, &g_me.inter_intra_fac_bits[0][0], BlockSize_GROUPS * 2);
        print_ints("sr_inter_ii_m", c, &g_me.inter_intra_mode_fac_bits[0][0],
                   BlockSize_GROUPS * INTERINTRA_MODES);
        print_ints("sr_inter_wii", c, &g_me.wedge_inter_intra_fac_bits[0][0], BLOCK_SIZES_ALL * 2);
    }
}

// =====================================================================
// Section 10 (P2-7a): the inter-reference pred-context family
// (entropy_coding.c :52-99, :1522-1573, :1701-2100)
// =====================================================================
// A neighbor-state fixture list: the above/left block_mi field set the
// context family reads (mode, ref_frame[0/1], interp_filters, comp group /
// index flags). 18 states cover intra, all seven single refs with a spread
// of filter pairs (incl. BILINEAR=3, the sentinel value the switchable-interp
// context compares against SWITCHABLE_FILTERS), the nine unidirectional
// compound pairs and bidirectional compounds.
struct IcNeighbor {
    int present;
    int mode;
    int rf0, rf1;
    uint32_t filters;
    int comp_group_idx;
    int compound_idx;
};
#define ICF(y, x) ((uint32_t)(y) | ((uint32_t)(x) << 16))
static const struct IcNeighbor kIcStates[18] = {
    {0, 0, 0, -1, 0, 0, 0},                                  // 0 absent
    {1, DC_PRED, INTRA_FRAME, NONE_FRAME, ICF(0, 0), 0, 0},       // 1 intra
    {1, NEARESTMV, LAST_FRAME, NONE_FRAME, ICF(0, 2), 0, 0},      // 2 single LAST (y=0,x=2)
    {1, NEARMV, LAST2_FRAME, NONE_FRAME, ICF(1, 2), 0, 0},        // 3 single LAST2
    {1, GLOBALMV, LAST3_FRAME, NONE_FRAME, ICF(2, 0), 0, 0},      // 4 single LAST3
    {1, NEWMV, GOLDEN_FRAME, NONE_FRAME, ICF(3, 3), 0, 0},        // 5 single GOLDEN
    {1, NEARESTMV, BWDREF_FRAME, NONE_FRAME, ICF(0, 1), 0, 0},    // 6 single BWDREF
    {1, NEARMV, ALTREF2_FRAME, NONE_FRAME, ICF(2, 2), 0, 0},      // 7 single ALTREF2
    {1, NEWMV, ALTREF_FRAME, NONE_FRAME, ICF(0, 2), 0, 0},        // 8 single ALTREF
    {1, NEAREST_NEARESTMV, LAST_FRAME, LAST2_FRAME, ICF(1, 0), 0, 0},   // 9 uni LAST,LAST2 (y=1)
    {1, NEAR_NEARMV, LAST2_FRAME, LAST3_FRAME, ICF(1, 0), 0, 1},        // 10 uni LAST2,LAST3
    {1, NEAREST_NEWMV, LAST3_FRAME, GOLDEN_FRAME, ICF(2, 1), 1, 0},     // 11 uni LAST3,GOLDEN
    {1, NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, ICF(2, 1), 1, 1},      // 12 bi LAST,BWDREF (y=2)
    {1, NEAR_NEWMV, LAST2_FRAME, ALTREF2_FRAME, ICF(1, 1), 0, 0},       // 13 bi LAST2,ALTREF2
    {1, NEW_NEARMV, GOLDEN_FRAME, ALTREF_FRAME, ICF(3, 0), 1, 1},       // 14 bi GOLDEN,ALTREF
    {1, GLOBAL_GLOBALMV, BWDREF_FRAME, ALTREF_FRAME, ICF(2, 1), 0, 1},  // 15 uni BWDREF,ALTREF
    {1, NEW_NEWMV, ALTREF2_FRAME, ALTREF_FRAME, ICF(1, 2), 1, 0},       // 16 uni ALTREF2,ALTREF
    {1, NEAREST_NEARESTMV, LAST3_FRAME, ALTREF_FRAME, ICF(3, 2), 0, 1}, // 17 bi LAST3,ALTREF (y=3)
};

static MbModeInfo g_icAbove;
static MbModeInfo g_icLeft;
static MbModeInfo g_icCur;
static MbModeInfo* g_icMiPtr[3];
static MacroBlockD g_icXd;

static void ic_set_state(MbModeInfo* mi, const struct IcNeighbor* s) {
    memset(mi, 0, sizeof(*mi));
    mi->bsize = BLOCK_16X16;
    mi->block_mi.mode = (PredictionMode)s->mode;
    mi->block_mi.ref_frame[0] = s->rf0;
    mi->block_mi.ref_frame[1] = s->rf1;
    mi->block_mi.interp_filters = s->filters;
    mi->block_mi.comp_group_idx = s->comp_group_idx;
    mi->block_mi.compound_idx = s->compound_idx;
}

// Build the xd fixture: mi[-mi_stride] = above, mi[-1] = left, mi[0] = cur.
// A NULL state index means the edge is absent (pointer NULL + flag 0).
static void ic_build_xd(int above_idx, int left_idx) {
    memset(&g_icXd, 0, sizeof(g_icXd));
    memset(&g_icCur, 0, sizeof(g_icCur));
    memset(&g_icAbove, 0, sizeof(g_icAbove));
    memset(&g_icLeft, 0, sizeof(g_icLeft));
    g_icCur.bsize = BLOCK_16X16;
    if (above_idx >= 0) ic_set_state(&g_icAbove, &kIcStates[above_idx]);
    if (left_idx >= 0) ic_set_state(&g_icLeft, &kIcStates[left_idx]);
    g_icMiPtr[0] = &g_icAbove;
    g_icMiPtr[1] = &g_icLeft;
    g_icMiPtr[2] = &g_icCur;
    g_icXd.mi = &g_icMiPtr[2];
    g_icXd.mi_stride = 2;
    g_icXd.up_available = (int8_t)(above_idx >= 0);
    g_icXd.left_available = (int8_t)(left_idx >= 0);
    g_icXd.above_mbmi = (above_idx >= 0) ? &g_icAbove : NULL;
    g_icXd.left_mbmi = (left_idx >= 0) ? &g_icLeft : NULL;
}

static void ic_emit_one(int c, int above_idx, int left_idx) {
    int i;
    ic_build_xd(above_idx, left_idx);
    svt_aom_collect_neighbors_ref_counts_new(&g_icXd);
    printf("ic_ctx %d %d %d %d %d %d %d %d %d %d %d %d %d",
           c, svt_aom_get_comp_group_idx_context_enc(&g_icXd),
           svt_aom_get_reference_mode_context_new(&g_icXd),
           svt_aom_get_comp_reference_type_context_new(&g_icXd),
           svt_av1_get_pred_context_uni_comp_ref_p(&g_icXd),
           svt_av1_get_pred_context_uni_comp_ref_p1(&g_icXd),
           svt_av1_get_pred_context_uni_comp_ref_p2(&g_icXd),
           svt_av1_get_pred_context_comp_ref_p(&g_icXd),
           svt_av1_get_pred_context_comp_ref_p1(&g_icXd),
           svt_av1_get_pred_context_comp_ref_p2(&g_icXd),
           svt_av1_get_pred_context_comp_bwdref_p(&g_icXd),
           svt_av1_get_pred_context_comp_bwdref_p1(&g_icXd),
           svt_av1_get_pred_context_single_ref_p1(&g_icXd));
    printf(" %d %d %d %d %d %d %d %d %d",
           svt_av1_get_pred_context_single_ref_p2(&g_icXd),
           svt_av1_get_pred_context_single_ref_p3(&g_icXd),
           svt_av1_get_pred_context_single_ref_p4(&g_icXd),
           svt_av1_get_pred_context_single_ref_p5(&g_icXd),
           svt_av1_get_pred_context_single_ref_p6(&g_icXd),
           svt_aom_get_pred_context_switchable_interp(LAST_FRAME, INTRA_FRAME, &g_icXd, 0),
           svt_aom_get_pred_context_switchable_interp(LAST_FRAME, INTRA_FRAME, &g_icXd, 1),
           svt_aom_get_pred_context_switchable_interp(LAST_FRAME, BWDREF_FRAME, &g_icXd, 0),
           svt_aom_get_pred_context_switchable_interp(ALTREF_FRAME, INTRA_FRAME, &g_icXd, 1));
    for (i = 0; i < TOTAL_REFS_PER_FRAME; ++i)
        printf(" %d", (int)g_icXd.neighbors_ref_counts[i]);
    printf("\n");
}

static void emit_inter_ctx(void) {
    static const struct { int eoh, bits, cur, bck, fwd; } hints[12] = {
        {0, 3, 10, 8, 12}, {0, 5, 10, 8, 12}, {1, 3, 10, 8, 12}, {1, 7, 10, 8, 12},
        {1, 3, 10, 10, 10}, {1, 5, 10, 9, 10}, {1, 5, 10, 11, 10}, {1, 7, 127, 100, 20},
        {1, 7, 127, 20, 100}, {1, 7, 5, 124, 126}, {1, 4, 0, 7, 8}, {1, 4, 9, 0, 1},
    };
    int c = 0, a, l, h;
    // no edges; above-only; left-only; both (18 x 18 = the full state cross)
    ic_emit_one(c++, -1, -1);
    for (a = 0; a < 18; ++a) ic_emit_one(c++, a, -1);
    for (l = 0; l < 18; ++l) ic_emit_one(c++, -1, l);
    for (a = 0; a < 18; ++a)
        for (l = 0; l < 18; ++l) ic_emit_one(c++, a, l);
    // the compound-index context: order-hint fixtures x neighbor-state pairs.
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    for (h = 0; h < 12; ++h) {
        int a2 = (h * 5 + 1) % 18;
        int l2 = (h * 7 + 3) % 18;
        int i;
        g_scs.seq_header.order_hint_info.enable_order_hint = (uint8_t)hints[h].eoh;
        g_scs.seq_header.order_hint_info.order_hint_bits = (uint8_t)hints[h].bits;
        g_scs.seq_header.order_hint_info.enable_jnt_comp = 1;
        g_ppcs.cur_order_hint = (uint32_t)hints[h].cur;
        for (i = 0; i < INTER_REFS_PER_FRAME; ++i) g_ppcs.ref_order_hint[i] = (uint32_t)(i * 3);
        ic_build_xd(a2, l2);
        svt_aom_collect_neighbors_ref_counts_new(&g_icXd);
        printf("ic_cidx %d %d %d %d %d %d %d %d %d %d",
               h, hints[h].eoh, hints[h].bits, hints[h].cur, hints[h].bck, hints[h].fwd,
               svt_aom_get_comp_index_context_enc(&g_ppcs, hints[h].cur, hints[h].bck, hints[h].fwd,
                                                  &g_icXd),
               svt_aom_get_comp_group_idx_context_enc(&g_icXd),
               svt_aom_get_comp_reference_type_context_new(&g_icXd),
               svt_aom_get_reference_mode_context_new(&g_icXd));
        for (i = 0; i < TOTAL_REFS_PER_FRAME; ++i)
            printf(" %d", (int)g_icXd.neighbors_ref_counts[i]);
        printf("\n");
    }
}

int main(void) {
    emit_sr_cdf();
    emit_estimate_syntax_rate();
    emit_estimate_coefficients_rate();
    emit_estimate_mv_rate();
    emit_allowed_predicates();
    emit_mode_config_getters();
    emit_set_nic_controls();
    emit_set_cand_reduction();
    emit_estimate_syntax_rate_inter();  // P2-6: appended at the end (intra-row guard)
    emit_inter_ctx();                   // P2-7a: appended at the end
    return 0;
}
