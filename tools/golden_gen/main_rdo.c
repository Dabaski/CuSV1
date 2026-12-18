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
// P2-15: the real switchable_interp_fac_bits table captured before
// dt_init_default_tables' sentinel overwrite (the IFS fast-cost rows read it).
static int32_t g_real_switchable_interp_fac[4][3];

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

// =====================================================================
// Section 11 (P2-7b): the inter fast-cost family (rd_cost.c :643-:1202 +
// product_coding_loop.c :7947-:7978)
// =====================================================================
// Tables: fill_fc_lcg("RDO6") -> estimate_syntax_rate(is_i_slice=false) ->
// estimate_mv_rate(approx=0, hp=0, intrabc=0). The rate tables are fixture
// INPUTS (the same construction the port test reproduces); the cells the
// reference's own layout-UB landings make divergent (P2-6 exempt cells) are
// pinned to fixture constants on both sides, and the skip-mode row-2
// second-symbol cost is pinned high so the skip_mode_rate >= luma_rate arm
// is exercised.
//
// Row families:
//   icf_cost     full + light arms over the profile matrix x approx 0/1/2
//                (all inputs echoed; outputs: full cost/luma/chroma, light
//                cost/luma, the two estimate_ref_frames_num_bits entries)
//   icf_reftype  estimate_ref_frame_type_bits over all 7 single refs and all
//                21 compound ref types x 4 neighbor-state pairs
//   icf_swrate   svt_aom_get_switchable_rate over interp filter x dual x
//                rf pair x filter y/x x neighbor states
//   icf_comprate get_compound_mode_rate over compound family x group/index
//                x masked/jnt flags x order hints x neighbor states
struct IcfCase {
    int approx;
    int bsize;
    int above, left;        // kIcStates indices
    int skipModeCtx, isInterCtx, ifsLevel;
    int referenceMode, interpFilter, enableDual, allowScreen, skipModeFlag;
    int enableMasked, enableJnt, enableII;
    int motionSwitchable, forceInteger, allowWarped, gmTypeRf0, overlappable, numProjRef;
    int mode, rf0, rf1;
    int curHint, stackPattern, modeCtxNewmv, modeCtxRefmv, refMvCount, drlIndex;
    int mv0x, mv0y, pred0x, pred0y, mv1x, mv1y, pred1x, pred1y;
    int interpY, interpX;
    int compGroupIdx, compoundIdx, compType, wedgeIdx;
    int motionMode, isIIUsed, iiMode, useWedgeII, iiWedge, skipModeAllowed;
};

static void icf_init_tables(void) {
    fill_fc_lcg(0x52444F36ULL);  // "RDO6"
    memset(&g_me, 0, sizeof(g_me));
    g_me.nmvcoststack[0] = NULL;
    g_me.nmvcoststack[1] = NULL;
    svt_aom_estimate_syntax_rate(&g_me, false, 0, 0, 0, 0, &g_fc);
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.approx_inter_rate = 0;
    g_ppcs.frm_hdr.allow_high_precision_mv = 0;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    svt_aom_estimate_mv_rate(&g_pcs, &g_me, &g_fc);
    // Fixture overrides for the P2-6 layout-UB cells the fast cost reads.
    g_me.switchable_interp_fac_bitss[0][0] = 777;
    g_me.motion_mode_fac_bits[0][0] = 888;
    g_me.skip_mode_fac_bits[2][1] = 900000;
}

static struct IcfCase icf_base(void) {
    struct IcfCase c;
    memset(&c, 0, sizeof(c));
    c.bsize = BLOCK_16X16;
    c.above = 2;
    c.left = 9;
    c.skipModeCtx = 0;
    c.isInterCtx = 1;
    c.ifsLevel = 0;
    c.referenceMode = REFERENCE_MODE_SELECT;
    c.interpFilter = SWITCHABLE;
    c.enableDual = 1;
    c.allowScreen = 0;
    c.skipModeFlag = 0;
    c.enableMasked = 1;
    c.enableJnt = 1;
    c.enableII = 1;
    c.motionSwitchable = 0;
    c.forceInteger = 0;
    c.allowWarped = 0;
    c.gmTypeRf0 = TRANSLATION;
    c.overlappable = 0;
    c.numProjRef = 0;
    c.mode = NEWMV;
    c.rf0 = LAST_FRAME;
    c.rf1 = NONE_FRAME;
    c.curHint = 8;
    c.stackPattern = 0;
    c.modeCtxNewmv = 2;
    c.modeCtxRefmv = 2;
    c.refMvCount = 5;
    c.drlIndex = 0;
    c.mv0x = 0;
    c.mv0y = 0;
    c.pred0x = 0;
    c.pred0y = 0;
    c.mv1x = 0;
    c.mv1y = 0;
    c.pred1x = 0;
    c.pred1y = 0;
    c.interpY = 0;
    c.interpX = 0;
    c.compType = COMPOUND_AVERAGE;
    c.wedgeIdx = 0;
    c.motionMode = SIMPLE_TRANSLATION;
    return c;
}

// The three ref-MV stack weight patterns (av1_drl_ctx: weight >= 640).
static const int32_t kIcfWeights[3][8] = {
    {700, 300, 300, 700, 100, 100, 700, 0},
    {300, 300, 300, 300, 300, 300, 300, 0},
    {700, 700, 700, 700, 700, 700, 700, 0},
};
static const int32_t kIcfOrderHints[7] = {4, 6, 8, 10, 12, 14, 16};

static void icf_setup_ctx(struct IcfCase* c, ModeDecisionContext* ctx, BlkStruct* blk, BlockGeom* geom,
                          ModeDecisionCandidate* cand, int* refTypeOut) {
    int i;
    MvReferenceFrame rfm[2];
    memset(ctx, 0, sizeof(*ctx));
    memset(blk, 0, sizeof(*blk));
    memset(geom, 0, sizeof(*geom));
    memset(cand, 0, sizeof(*cand));

    // xd fixture: above/left neighbor states + the current block.
    ic_build_xd(c->above, c->left);
    rfm[0] = (MvReferenceFrame)c->rf0;
    rfm[1] = (MvReferenceFrame)c->rf1;
    *refTypeOut = (int)av1_ref_frame_type(rfm);
    g_icXd.ref_mv_count[*refTypeOut] = (uint8_t)c->refMvCount;

    blk->av1xd = &g_icXd;
    blk->overlappable_neighbors = (uint32_t)c->overlappable;
    geom->bsize = (BlockSize)c->bsize;
    geom->bwidth = block_size_wide[c->bsize];
    geom->bheight = block_size_high[c->bsize];

    ctx->md_rate_est_ctx = &g_me;
    ctx->blk_ptr = blk;
    ctx->blk_geom = geom;
    ctx->skip_mode_ctx = (uint8_t)c->skipModeCtx;
    ctx->is_inter_ctx = (uint8_t)c->isInterCtx;
    ctx->approx_inter_rate = 0;
    ctx->ifs_ctrls.level = (IfsLevel)c->ifsLevel;
    ctx->inter_mode_ctx[*refTypeOut] = (int16_t)(c->modeCtxNewmv | (c->modeCtxRefmv << 4));
    ctx->tot_ref_frame_types = 2;
    ctx->ref_frame_type_arr[0] = (MvReferenceFrame)*refTypeOut;
    // second entry: the opposite kind (single <-> compound) so both arms of
    // estimate_ref_frames_num_bits run in every row.
    if (c->rf1 == NONE_FRAME) {
        MvReferenceFrame pair[2];
        pair[0] = LAST_FRAME;
        pair[1] = BWDREF_FRAME;
        ctx->ref_frame_type_arr[1] = av1_ref_frame_type(pair);
    } else {
        ctx->ref_frame_type_arr[1] = (MvReferenceFrame)c->rf0;
    }
    for (i = 0; i < 8; ++i) {
        ctx->ref_mv_stack[*refTypeOut][i].weight = kIcfWeights[c->stackPattern][i];
        ctx->ref_mv_stack[*refTypeOut][i].this_mv.x = 0;
        ctx->ref_mv_stack[*refTypeOut][i].this_mv.y = 0;
        ctx->ref_mv_stack[*refTypeOut][i].comp_mv.x = 0;
        ctx->ref_mv_stack[*refTypeOut][i].comp_mv.y = 0;
    }

    cand->block_mi.mode = (PredictionMode)c->mode;
    cand->block_mi.ref_frame[0] = (MvReferenceFrame)c->rf0;
    cand->block_mi.ref_frame[1] = (MvReferenceFrame)c->rf1;
    cand->block_mi.mv[0].x = (int16_t)c->mv0x;
    cand->block_mi.mv[0].y = (int16_t)c->mv0y;
    cand->block_mi.mv[1].x = (int16_t)c->mv1x;
    cand->block_mi.mv[1].y = (int16_t)c->mv1y;
    cand->block_mi.interp_filters = (uint32_t)c->interpY | ((uint32_t)c->interpX << 16);
    cand->block_mi.comp_group_idx = (uint8_t)c->compGroupIdx;
    cand->block_mi.compound_idx = (uint8_t)c->compoundIdx;
    cand->block_mi.interinter_comp.type = (CompoundType)c->compType;
    cand->block_mi.interinter_comp.wedge_index = (uint8_t)c->wedgeIdx;
    cand->block_mi.motion_mode = (MotionMode)c->motionMode;
    cand->block_mi.num_proj_ref = (uint8_t)c->numProjRef;
    cand->block_mi.is_interintra_used = (uint8_t)c->isIIUsed;
    cand->block_mi.interintra_mode = (InterIntraMode)c->iiMode;
    cand->block_mi.use_wedge_interintra = (uint8_t)c->useWedgeII;
    cand->block_mi.interintra_wedge_index = (int8_t)c->iiWedge;
    cand->block_mi.skip_mode = 0;
    cand->block_mi.use_intrabc = 0;
    cand->pred_mv[0].x = (int16_t)c->pred0x;
    cand->pred_mv[0].y = (int16_t)c->pred0y;
    cand->pred_mv[1].x = (int16_t)c->pred1x;
    cand->pred_mv[1].y = (int16_t)c->pred1y;
    cand->drl_index = (uint8_t)c->drlIndex;
    cand->skip_mode_allowed = c->skipModeAllowed != 0;

    // pcs fixture.
    memset(&g_ppcs.frm_hdr, 0, sizeof(g_ppcs.frm_hdr));
    g_ppcs.frm_hdr.reference_mode = (ReferenceMode)c->referenceMode;
    g_ppcs.frm_hdr.interpolation_filter = (InterpFilter)c->interpFilter;
    g_ppcs.frm_hdr.is_motion_mode_switchable = (uint8_t)c->motionSwitchable;
    g_ppcs.frm_hdr.force_integer_mv = (uint8_t)c->forceInteger;
    g_ppcs.frm_hdr.allow_warped_motion = (uint8_t)c->allowWarped;
    g_ppcs.frm_hdr.allow_screen_content_tools = (uint8_t)c->allowScreen;
    g_ppcs.frm_hdr.skip_mode_params.skip_mode_flag = c->skipModeFlag;
    g_ppcs.frm_hdr.allow_high_precision_mv = 0;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    memset(&g_scs.seq_header, 0, sizeof(g_scs.seq_header));
    g_scs.seq_header.enable_interintra_compound = (uint8_t)c->enableII;
    g_scs.seq_header.enable_masked_compound = (uint8_t)c->enableMasked;
    g_scs.seq_header.enable_dual_filter = (uint8_t)c->enableDual;
    g_scs.seq_header.order_hint_info.enable_order_hint = 1;
    g_scs.seq_header.order_hint_info.enable_jnt_comp = (uint8_t)c->enableJnt;
    g_scs.seq_header.order_hint_info.enable_ref_frame_mvs = 0;
    g_scs.seq_header.order_hint_info.order_hint_bits = 5;
    g_ppcs.cur_order_hint = (uint32_t)c->curHint;
    for (i = 0; i < 7; ++i) g_ppcs.ref_order_hint[i] = (uint32_t)kIcfOrderHints[i];
    for (i = 0; i < 8; ++i) g_ppcs.global_motion[i].wmtype = TRANSLATION;
    g_ppcs.global_motion[c->rf0].wmtype = (TransformationType)c->gmTypeRf0;
}

static void icf_run(struct IcfCase c, int* caseIdx) {
    int refType = 0;
    int refType2 = 0;
    int approx;
    for (approx = 0; approx < 3; ++approx) {
        ModeDecisionContext ctx;
        BlkStruct blk;
        BlockGeom geom;
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        int ci = (*caseIdx)++;
        uint64_t lambda, lumaDist, fullCost, lightCost;
        c.approx = approx;
        icf_setup_ctx(&c, &ctx, &blk, &geom, &cand, &refType);
        ctx.approx_inter_rate = (uint8_t)approx;
        memset(&cb, 0, sizeof(cb));
        cb.cand = &cand;
        lambda = 100000 + (uint64_t)(ci * 977) % 50000;
        lumaDist = 20000 + (uint64_t)(ci * 131) % 70000;
        estimate_ref_frames_num_bits(&ctx, &g_pcs);
        refType2 = ctx.ref_frame_type_arr[1];
        fullCost = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, lumaDist);
        {
            uint64_t fullLuma = cb.fast_luma_rate;
            uint64_t fullChroma = cb.fast_chroma_rate;
            ModeDecisionCandidateBuffer cbLight;
            int in[50];
            memset(&cbLight, 0, sizeof(cbLight));
            cbLight.cand = &cand;
            lightCost = av1_inter_fast_cost_light(&ctx, &blk, &cbLight, lumaDist, lambda, &g_pcs,
                                                  &ctx.ref_mv_stack[refType][0]);
            in[0] = c.approx; in[1] = c.bsize; in[2] = c.above; in[3] = c.left; in[4] = c.skipModeCtx;
            in[5] = c.isInterCtx; in[6] = c.ifsLevel; in[7] = c.referenceMode; in[8] = c.interpFilter;
            in[9] = c.enableDual; in[10] = c.allowScreen; in[11] = c.skipModeFlag; in[12] = c.enableMasked;
            in[13] = c.enableJnt; in[14] = c.enableII; in[15] = c.motionSwitchable;
            in[16] = c.forceInteger; in[17] = c.allowWarped; in[18] = c.gmTypeRf0;
            in[19] = c.overlappable; in[20] = c.numProjRef; in[21] = c.mode; in[22] = c.rf0;
            in[23] = c.rf1; in[24] = c.curHint; in[25] = c.stackPattern; in[26] = c.modeCtxNewmv;
            in[27] = c.modeCtxRefmv; in[28] = c.refMvCount; in[29] = c.drlIndex;
            in[30] = c.mv0x; in[31] = c.mv0y; in[32] = c.pred0x; in[33] = c.pred0y;
            in[34] = c.mv1x; in[35] = c.mv1y; in[36] = c.pred1x; in[37] = c.pred1y;
            in[38] = c.interpY; in[39] = c.interpX; in[40] = c.compGroupIdx; in[41] = c.compoundIdx;
            in[42] = c.compType; in[43] = c.wedgeIdx; in[44] = c.motionMode; in[45] = c.isIIUsed;
            in[46] = c.iiMode; in[47] = c.useWedgeII; in[48] = c.iiWedge; in[49] = c.skipModeAllowed;
            printf("icf_cost %d", ci);
            {
                int ii;
                for (ii = 0; ii < 50; ++ii) printf(" %d", in[ii]);
            }
            printf(" %llu %llu %llu %llu %llu %llu %llu\n",
                   (unsigned long long)fullCost, (unsigned long long)fullLuma,
                   (unsigned long long)fullChroma, (unsigned long long)lightCost,
                   (unsigned long long)cbLight.fast_luma_rate,
                   (unsigned long long)ctx.estimate_ref_frames_num_bits[refType],
                   (unsigned long long)ctx.estimate_ref_frames_num_bits[refType2]);
        }
    }
}

static void emit_icf_cost_rows(void) {
    int caseIdx = 0;
    struct IcfCase c;

    // 1: NEWMV single LAST, fullpel, drl 1 of stack A (refMvCount 4).
    c = icf_base(); c.mode = NEWMV; c.drlIndex = 1; c.refMvCount = 4;
    icf_run(c, &caseIdx);
    // 2: NEWMV single LAST, subpel diff (+/-), drl 2, stack B.
    c = icf_base(); c.mode = NEWMV; c.mv0x = 3; c.mv0y = -5; c.pred0x = -1; c.pred0y = 2;
    c.drlIndex = 2; c.stackPattern = 1; c.refMvCount = 3;
    icf_run(c, &caseIdx);
    // 3: NEWMV single GOLDEN, large clamped MV diff, allow_screen=1, drl 3.
    c = icf_base(); c.mode = NEWMV; c.rf0 = GOLDEN_FRAME; c.mv0x = 20000; c.mv0y = -20000;
    c.pred0x = -20000; c.pred0y = 19990; c.allowScreen = 1; c.drlIndex = 3; c.refMvCount = 5;
    c.stackPattern = 2;
    icf_run(c, &caseIdx);
    // 4: NEARMV single BWDREF (nearmv DRL loop), drl 1, stack A.
    c = icf_base(); c.mode = NEARMV; c.rf0 = BWDREF_FRAME; c.drlIndex = 1; c.refMvCount = 4;
    c.above = 6; c.left = 15;
    icf_run(c, &caseIdx);
    // 5: NEARMV single ALTREF (nearmv DRL loop), drl 0, refMvCount 2.
    c = icf_base(); c.mode = NEARMV; c.rf0 = ALTREF_FRAME; c.refMvCount = 2; c.drlIndex = 0;
    c.above = 8; c.left = 17;
    icf_run(c, &caseIdx);
    // 6: ZEROMV single ALTREF2.
    c = icf_base(); c.mode = NEARESTMV; c.rf0 = ALTREF2_FRAME; c.above = 7; c.left = 8;
    c.modeCtxNewmv = 0; c.modeCtxRefmv = 0;
    icf_run(c, &caseIdx);
    // 7: GLOBALMV single LAST3.
    c = icf_base(); c.mode = GLOBALMV; c.rf0 = LAST3_FRAME; c.modeCtxNewmv = 0; c.modeCtxRefmv = 1;
    icf_run(c, &caseIdx);
    // 8: NEARESTMV single LAST2 (newmv!=0, zeromv!=0, refmv branch).
    c = icf_base(); c.mode = NEARESTMV; c.rf0 = LAST2_FRAME; c.modeCtxNewmv = 3; c.modeCtxRefmv = 4;
    icf_run(c, &caseIdx);
    // 9: NEWMV single LAST + screen content (light factor 20), skip mode ctx.
    c = icf_base(); c.mode = NEWMV; c.allowScreen = 1; c.mv0x = 7; c.mv0y = 3;
    c.pred0x = 1; c.pred0y = 1; c.skipModeCtx = 1;
    icf_run(c, &caseIdx);
    // 10: NEAREST_NEARESTMV compound LAST+LAST2 (uni), AVERAGE, ci=1.
    c = icf_base(); c.mode = NEAREST_NEARESTMV; c.rf0 = LAST_FRAME; c.rf1 = LAST2_FRAME;
    c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1; c.skipModeCtx = 2; c.skipModeAllowed = 1;
    c.skipModeFlag = 1;
    icf_run(c, &caseIdx);
    // 11: NEAR_NEARMV compound LAST+BWDREF (bi), DISTWTD ci=0, curHint 7
    // (unequal order-hint distances).
    c = icf_base(); c.mode = NEAR_NEARMV; c.rf0 = LAST_FRAME; c.rf1 = BWDREF_FRAME;
    c.compType = COMPOUND_DISTWTD; c.curHint = 7; c.above = 12; c.left = 9;
    icf_run(c, &caseIdx);
    // 12: NEAREST_NEWMV compound LAST+ALTREF, AVERAGE ci=1, mv1/pred1 diff.
    c = icf_base(); c.mode = NEAREST_NEWMV; c.rf0 = LAST_FRAME; c.rf1 = ALTREF_FRAME;
    c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1; c.mv1x = -9; c.mv1y = 13;
    c.pred1x = 2; c.pred1y = -3; c.curHint = 7;
    icf_run(c, &caseIdx);
    // 13: NEW_NEARESTMV compound LAST+ALTREF2, WEDGE idx 7, mv0/pred0 diff.
    c = icf_base(); c.mode = NEW_NEARESTMV; c.rf0 = LAST_FRAME; c.rf1 = ALTREF2_FRAME;
    c.compType = COMPOUND_WEDGE; c.compGroupIdx = 1; c.compoundIdx = 1; c.wedgeIdx = 7;
    c.mv0x = 11; c.mv0y = -7; c.pred0x = 3; c.pred0y = -2;
    icf_run(c, &caseIdx);
    // 14: NEAR_NEWMV compound LAST+GOLDEN, DIFFWTD, mv1/pred1 diff.
    c = icf_base(); c.mode = NEAR_NEWMV; c.rf0 = LAST_FRAME; c.rf1 = GOLDEN_FRAME;
    c.compType = COMPOUND_DIFFWTD; c.compGroupIdx = 1; c.compoundIdx = 1; c.wedgeIdx = 3;
    c.mv1x = 4; c.mv1y = 4; c.pred1x = 1; c.pred1y = 1; c.curHint = 7;
    icf_run(c, &caseIdx);
    // 15: NEW_NEARMV compound LAST+GOLDEN, WEDGE idx 15, comp ci=0 cgi=0.
    c = icf_base(); c.mode = NEW_NEARMV; c.rf0 = LAST_FRAME; c.rf1 = GOLDEN_FRAME;
    c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1; c.mv0x = -5; c.mv0y = 6;
    c.pred0x = 2; c.pred0y = 1;
    icf_run(c, &caseIdx);
    // 16: NEW_NEWMV compound LAST+BWDREF, WEDGE idx 15, both MV diffs.
    c = icf_base(); c.mode = NEW_NEWMV; c.rf0 = LAST_FRAME; c.rf1 = BWDREF_FRAME;
    c.compType = COMPOUND_WEDGE; c.compGroupIdx = 1; c.compoundIdx = 1; c.wedgeIdx = 15;
    c.mv0x = 8; c.mv0y = -8; c.pred0x = 0; c.pred0y = 0; c.mv1x = -3; c.mv1y = 5;
    c.pred1x = 1; c.pred1y = 1; c.above = 12; c.left = 13;
    icf_run(c, &caseIdx);
    // 17: GLOBAL_GLOBALMV compound GOLDEN+ALTREF, ROTZOOM gm on rf0,
    // forceInteger 0: motion_mode_allowed early-out through is_global_mv_block.
    c = icf_base(); c.mode = GLOBAL_GLOBALMV; c.rf0 = GOLDEN_FRAME; c.rf1 = ALTREF_FRAME;
    c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1; c.gmTypeRf0 = ROTZOOM;
    c.motionSwitchable = 1; c.allowWarped = 1; c.overlappable = 3; c.numProjRef = 2;
    c.motionMode = SIMPLE_TRANSLATION;
    icf_run(c, &caseIdx);
    // 18: NEARMV single LAST + inter-intra: II enabled, used, wedge idx 5.
    c = icf_base(); c.mode = NEARMV; c.isIIUsed = 1; c.iiMode = II_SMOOTH_PRED;
    c.useWedgeII = 1; c.iiWedge = 5; c.above = 9; c.left = 12;
    icf_run(c, &caseIdx);
    // 19: NEARMV single LAST + inter-intra used without wedge (non-wedge bsize).
    c = icf_base(); c.mode = NEWMV; c.rf0 = LAST_FRAME; c.bsize = BLOCK_4X4;
    c.isIIUsed = 1; c.iiMode = II_V_PRED; c.useWedgeII = 0; c.iiWedge = 0;
    icf_run(c, &caseIdx);
    // 20: NEARMV single LAST + OBMC_CAUSAL (switchable, overlappable, no warp).
    c = icf_base(); c.mode = NEARMV; c.motionSwitchable = 1; c.overlappable = 2;
    c.allowWarped = 0; c.numProjRef = 0; c.motionMode = OBMC_CAUSAL;
    icf_run(c, &caseIdx);
    // 21: NEWMV single LAST + WARPED_CAUSAL (allowWarped, numProjRef 2):
    // default motion_mode arm + is_interp_needed_md false (WARPED_CAUSAL).
    c = icf_base(); c.mode = NEWMV; c.motionSwitchable = 1; c.allowWarped = 1;
    c.overlappable = 1; c.numProjRef = 2; c.motionMode = WARPED_CAUSAL;
    icf_run(c, &caseIdx);
    // 22: NEWMV single LAST + forceInteger + allowWarped + numProjRef 1:
    // motion_mode_allowed returns OBMC_CAUSAL (force_integer_mv arm).
    c = icf_base(); c.mode = NEWMV; c.motionSwitchable = 1; c.allowWarped = 1;
    c.forceInteger = 1; c.overlappable = 1; c.numProjRef = 1; c.motionMode = OBMC_CAUSAL;
    icf_run(c, &caseIdx);
    // 23: NEARMV single LAST + IFS at MDS0 + switchable interpolation +
    // dual filter, non-warped: ifs_rate from get_switchable_rate.
    c = icf_base(); c.mode = NEARMV; c.ifsLevel = IFS_MDS0; c.enableDual = 1;
    c.interpY = 1; c.interpX = 2; c.above = 2; c.left = 6;
    icf_run(c, &caseIdx);
    // 24: NEWMV single LAST + IFS at MDS0 + switchable + dual 0, EIGHTAP
    // neighbor filters; rf topology (1,0) so only y is read.
    c = icf_base(); c.mode = NEWMV; c.ifsLevel = IFS_MDS0; c.enableDual = 0;
    c.interpY = 2; c.interpX = 0; c.above = 15; c.left = 17;
    icf_run(c, &caseIdx);
    // 25: NEWMV single LAST + IFS MDS0 but EIGHTAP_REGULAR frame filter
    // (no switchable rate even with IFS on).
    c = icf_base(); c.mode = NEWMV; c.ifsLevel = IFS_MDS0; c.interpFilter = EIGHTTAP_REGULAR;
    c.interpY = 1; c.interpX = 1;
    icf_run(c, &caseIdx);
    // 26: NEARMV single LAST + IFS MDS0 + WARPED_CAUSAL: is_interp_needed_md 0
    // -> no switchable rate.
    c = icf_base(); c.mode = NEARMV; c.ifsLevel = IFS_MDS0; c.motionSwitchable = 1;
    c.allowWarped = 1; c.overlappable = 1; c.numProjRef = 2; c.motionMode = WARPED_CAUSAL;
    icf_run(c, &caseIdx);
    // 27: mask compound disabled (enable_masked_compound=0) with compound
    // candidate: comp group idx rate 0, comp idx path still runs.
    c = icf_base(); c.mode = NEAREST_NEARESTMV; c.rf0 = LAST_FRAME; c.rf1 = LAST2_FRAME;
    c.enableMasked = 0; c.compoundIdx = 1; c.curHint = 7;
    icf_run(c, &caseIdx);
    // 28: jnt comp disabled (enable_jnt_comp=0) with compound candidate:
    // comp idx rate skipped (assert compound_idx==1 dropped).
    c = icf_base(); c.mode = NEAREST_NEARESTMV; c.rf0 = LAST_FRAME; c.rf1 = LAST2_FRAME;
    c.enableJnt = 0; c.compoundIdx = 1;
    icf_run(c, &caseIdx);
    // 29: compound BWDREF+ALTREF (uni) + II off; skip mode allowed with
    // skipModeCtx 2 (pinned high skip cost -> full luma_rate return arm).
    c = icf_base(); c.mode = NEAREST_NEARESTMV; c.rf0 = BWDREF_FRAME; c.rf1 = ALTREF_FRAME;
    c.compoundIdx = 1; c.enableII = 0; c.skipModeCtx = 2; c.skipModeAllowed = 1;
    c.skipModeFlag = 1; c.above = 15; c.left = 16;
    icf_run(c, &caseIdx);
    // 30: single ALTREF + skip mode allowed, skipModeCtx 0 (skip cost <
    // luma rate -> skip-mode cost return).
    c = icf_base(); c.mode = NEARMV; c.rf0 = ALTREF_FRAME; c.skipModeCtx = 0;
    c.skipModeAllowed = 1; c.skipModeFlag = 1;
    icf_run(c, &caseIdx);
    // 31: compound DIFFWTD on a small non-comp-allowed bsize (4x4): wedge
    // bits 0; skip_mode_rate gated off by is_comp_ref_allowed.
    c = icf_base(); c.mode = NEAREST_NEARESTMV; c.rf0 = LAST_FRAME; c.rf1 = BWDREF_FRAME;
    c.bsize = BLOCK_4X4; c.compType = COMPOUND_DIFFWTD; c.compGroupIdx = 0;
    c.compoundIdx = 1; c.skipModeAllowed = 1; c.skipModeFlag = 1;
    icf_run(c, &caseIdx);
    // 32: compound 8x8 (min(w,h) >= 8 boundary of the reference-mode bits
    // gate) LAST+BWDREF, reference_mode select.
    c = icf_base(); c.mode = NEW_NEWMV; c.rf0 = LAST_FRAME; c.rf1 = BWDREF_FRAME;
    c.bsize = BLOCK_8X8; c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1;
    c.above = 9; c.left = 12;
    icf_run(c, &caseIdx);
    // 33: compound 4x16 (min(w,h) = 4 < 8, max = 16): reference-mode bits
    // gate off; MIN/MAX swap would turn it on.
    c = icf_base(); c.mode = NEAR_NEARMV; c.rf0 = LAST_FRAME; c.rf1 = LAST2_FRAME;
    c.bsize = BLOCK_4X16; c.compType = COMPOUND_AVERAGE; c.compoundIdx = 1;
    icf_run(c, &caseIdx);
}

static void emit_icf_reftype_rows(void) {
    static const int pairs[4][2] = {{2, 3}, {8, 6}, {12, 15}, {17, 14}};
    int p, rt, ci = 0;
    for (p = 0; p < 4; ++p) {
        for (rt = 1; rt <= 28; ++rt) {
            ModeDecisionContext ctx;
            BlkStruct blk;
            BlockGeom geom;
            int isComp = rt >= TOTAL_REFS_PER_FRAME;
            uint64_t bits;
            memset(&ctx, 0, sizeof(ctx));
            memset(&blk, 0, sizeof(blk));
            memset(&geom, 0, sizeof(geom));
            ic_build_xd(pairs[p][0], pairs[p][1]);
            blk.av1xd = &g_icXd;
            ctx.blk_ptr = &blk;
            ctx.blk_geom = &geom;
            ctx.md_rate_est_ctx = &g_me;
            bits = estimate_ref_frame_type_bits(&ctx, &blk, (uint8_t)rt, isComp);
            printf("icf_reftype %d %d %d %d %d %llu\n", ci++, pairs[p][0], pairs[p][1], rt, isComp,
                   (unsigned long long)bits);
        }
    }
}

static void emit_icf_swrate_rows(void) {
    static const int statePairs[4][2] = {{2, 9}, {12, 17}, {6, 15}, {8, 14}};
    static const int rfPairs[3][2] = {{1, 0}, {1, 5}, {7, 0}};
    static const int filters[5][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}, {2, 2}};
    static const int interpFilters[2] = {SWITCHABLE, EIGHTTAP_REGULAR};
    int ci = 0, f, d, r, s, x;
    for (f = 0; f < 2; ++f) {
        for (d = 0; d < 2; ++d) {
            for (r = 0; r < 3; ++r) {
                for (s = 0; s < 4; ++s) {
                    for (x = 0; x < 5; ++x) {
                        ModeDecisionContext ctx;
                        BlkStruct blk;
                        BlockGeom geom;
                        BlockModeInfo bmi;
                        int32_t rate;
                        memset(&ctx, 0, sizeof(ctx));
                        memset(&blk, 0, sizeof(blk));
                        memset(&geom, 0, sizeof(geom));
                        memset(&bmi, 0, sizeof(bmi));
                        ic_build_xd(statePairs[s][0], statePairs[s][1]);
                        blk.av1xd = &g_icXd;
                        ctx.blk_ptr = &blk;
                        ctx.blk_geom = &geom;
                        ctx.md_rate_est_ctx = &g_me;
                        g_ppcs.frm_hdr.interpolation_filter = (InterpFilter)interpFilters[f];
                        g_scs.seq_header.enable_dual_filter = (uint8_t)d;
                        bmi.ref_frame[0] = (MvReferenceFrame)rfPairs[r][0];
                        bmi.ref_frame[1] = (MvReferenceFrame)rfPairs[r][1];
                        bmi.interp_filters = (uint32_t)filters[x][0] | ((uint32_t)filters[x][1] << 16);
                        rate = svt_aom_get_switchable_rate(&bmi, &g_ppcs.frm_hdr, &ctx, d != 0);
                        printf("icf_swrate %d %d %d %d %d %d %d %d %d %d\n", ci++, interpFilters[f], d,
                               rfPairs[r][0], rfPairs[r][1], filters[x][0], filters[x][1],
                               statePairs[s][0], statePairs[s][1], rate);
                    }
                }
            }
        }
    }
}

static void emit_icf_comprate_rows(void) {
    static const int rfPairs[5][2] = {{1, 2}, {1, 5}, {5, 7}, {4, 7}, {1, 7}};
    static const int statePairs[2][2] = {{2, 9}, {12, 17}};
    struct IcfVariant { int cgi, ci, type, wedge; int bsize; int masked; };
    static const struct IcfVariant variants[8] = {
        {0, 0, COMPOUND_AVERAGE, 0, BLOCK_16X16, 1},
        {0, 1, COMPOUND_AVERAGE, 0, BLOCK_16X16, 1},
        {1, 1, COMPOUND_WEDGE, 0, BLOCK_16X16, 1},
        {1, 1, COMPOUND_WEDGE, 7, BLOCK_16X16, 1},
        {1, 1, COMPOUND_WEDGE, 15, BLOCK_16X16, 1},
        {1, 1, COMPOUND_DIFFWTD, 0, BLOCK_16X16, 1},
        {0, 1, COMPOUND_AVERAGE, 0, BLOCK_4X4, 0},
        {1, 1, COMPOUND_WEDGE, 3, BLOCK_8X8, 1},
    };
    int ci = 0, rp, v, jnt, hint, sp;
    for (rp = 0; rp < 5; ++rp) {
        for (v = 0; v < 8; ++v) {
            for (jnt = 0; jnt < 2; ++jnt) {
                for (hint = 0; hint < 2; ++hint) {
                    for (sp = 0; sp < 2; ++sp) {
                        ModeDecisionContext ctx;
                        BlkStruct blk;
                        BlockGeom geom;
                        ModeDecisionCandidate cand;
                        uint32_t rate;
                        memset(&ctx, 0, sizeof(ctx));
                        memset(&blk, 0, sizeof(blk));
                        memset(&geom, 0, sizeof(geom));
                        memset(&cand, 0, sizeof(cand));
                        ic_build_xd(statePairs[sp][0], statePairs[sp][1]);
                        blk.av1xd = &g_icXd;
                        ctx.blk_ptr = &blk;
                        ctx.blk_geom = &geom;
                        ctx.md_rate_est_ctx = &g_me;
                        geom.bsize = (BlockSize)variants[v].bsize;
                        geom.bwidth = block_size_wide[variants[v].bsize];
                        geom.bheight = block_size_high[variants[v].bsize];
                        memset(&g_ppcs.frm_hdr, 0, sizeof(g_ppcs.frm_hdr));
                        g_ppcs.frm_hdr.reference_mode = REFERENCE_MODE_SELECT;
                        memset(&g_scs.seq_header, 0, sizeof(g_scs.seq_header));
                        g_scs.seq_header.enable_masked_compound = (uint8_t)variants[v].masked;
                        g_scs.seq_header.enable_interintra_compound = 1;
                        g_scs.seq_header.enable_dual_filter = 1;
                        g_scs.seq_header.order_hint_info.enable_order_hint = 1;
                        g_scs.seq_header.order_hint_info.enable_jnt_comp = (uint8_t)jnt;
                        g_scs.seq_header.order_hint_info.order_hint_bits = 5;
                        g_ppcs.cur_order_hint = hint == 0 ? 8u : 7u;
                        {
                            int i;
                            for (i = 0; i < 7; ++i) g_ppcs.ref_order_hint[i] = (uint32_t)kIcfOrderHints[i];
                        }
                        cand.block_mi.mode = (rfPairs[rp][1] >= 5 && rfPairs[rp][0] < 5)
                            ? NEAREST_NEARESTMV
                            : (rfPairs[rp][0] >= 5 ? NEW_NEWMV : NEAREST_NEARESTMV);
                        cand.block_mi.ref_frame[0] = (MvReferenceFrame)rfPairs[rp][0];
                        cand.block_mi.ref_frame[1] = (MvReferenceFrame)rfPairs[rp][1];
                        cand.block_mi.comp_group_idx = (uint8_t)variants[v].cgi;
                        cand.block_mi.compound_idx = (uint8_t)variants[v].ci;
                        cand.block_mi.interinter_comp.type = (CompoundType)variants[v].type;
                        cand.block_mi.interinter_comp.wedge_index = (uint8_t)variants[v].wedge;
                        rate = get_compound_mode_rate(&g_pcs, &ctx, &cand, (BlockSize)variants[v].bsize);
                        printf("icf_comprate %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u\n", ci++,
                               variants[v].bsize, variants[v].masked, jnt, hint, statePairs[sp][0],
                               statePairs[sp][1], (int)cand.block_mi.mode, rfPairs[rp][0], rfPairs[rp][1],
                               variants[v].cgi, variants[v].ci, variants[v].type, variants[v].wedge,
                               (unsigned)rate);
                    }
                }
            }
        }
    }
}

static void emit_inter_cost(void) {
    icf_init_tables();
    emit_icf_cost_rows();
    emit_icf_reftype_rows();
    emit_icf_swrate_rows();
    emit_icf_comprate_rows();
}

// =====================================================================
// Section 12 (P2-8): model_rd_for_sb_with_curvfit
// (enc_inter_prediction.c:629-679 over model_rd_with_curvfit :316-361,
// av1_model_rd_curvfit :294-312, the curv tables :197-270, svt_aom_sse_c
// :615-627). The source/prediction fixture is closed-form and identical in
// src/l17_inter/tests/test_p2_8_helpers.cpp; every echoed row scalar is the
// only input. 8-bit cells only (hbd_md = 0; CONFIG_ENABLE_HIGH_BIT_DEPTH is
// folded to 0 in rdo_shims.h - the hbd rows are P4). The dequant table is a
// fixture: y_dequant_qtx[0][1] = quantizer, base_q_idx = 0.
// =====================================================================
struct MrcCase {
    int bsize, bw, bh, planeFrom, planeTo, srcStride, predStride, quantizer, fullLambda;
};
static const struct MrcCase kMrcCases[18] = {
    {BLOCK_4X4, 4, 4, 0, 0, 8, 8, 8, 20000},
    {BLOCK_8X8, 8, 8, 0, 0, 16, 16, 40, 50000},
    {BLOCK_16X16, 16, 16, 0, 0, 32, 32, 80, 100000},
    {BLOCK_32X32, 32, 32, 0, 0, 48, 48, 120, 200000},
    {BLOCK_64X64, 64, 64, 0, 0, 80, 80, 200, 400000},
    {BLOCK_4X8, 4, 8, 0, 0, 8, 12, 56, 15000},
    {BLOCK_8X16, 8, 16, 0, 0, 16, 20, 100, 60000},
    {BLOCK_16X8, 16, 8, 0, 0, 24, 24, 160, 80000},
    {BLOCK_4X16, 4, 16, 0, 0, 16, 8, 256, 30000},
    {BLOCK_16X4, 16, 4, 0, 0, 24, 24, 400, 40000},
    {BLOCK_8X32, 8, 32, 0, 0, 16, 16, 300, 70000},
    {BLOCK_32X8, 32, 8, 0, 0, 40, 36, 512, 120000},
    {BLOCK_16X16, 16, 16, 0, 2, 32, 32, 80, 100000},
    {BLOCK_8X8, 8, 8, 1, 2, 16, 16, 100, 50000},
    {BLOCK_32X32, 32, 32, 0, 1, 48, 48, 20, 150000},
    {BLOCK_8X16, 8, 16, 0, 2, 16, 20, 240, 90000},
    {BLOCK_16X16, 16, 16, 0, 0, 32, 20, 1, 25000},
    {BLOCK_16X16, 16, 16, 0, 0, 32, 32, 120, 100000},
};

static void emit_model_rd_curvfit(void) {
    static EncodeContext enc;
    ModeDecisionContext ctx;
    int c;
    memset(&ctx, 0, sizeof(ctx));
    memset(&enc, 0, sizeof(enc));
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_scs.enc_ctx = &enc;
    ctx.hbd_md = 0;
    for (c = 0; c < 18; ++c) {
        const struct MrcCase* k = &kMrcCases[c];
        uint8_t src[8192];
        uint8_t pred[8192];
        int r, col;
        int rate_sum = 0;
        int64_t dist_sum = 0;
        int plane_rate[3] = {0, 0, 0};
        int64_t plane_sse[3] = {0, 0, 0};
        int64_t plane_dist[3] = {0, 0, 0};
        memset(src, 0xCC, sizeof(src));
        memset(pred, 0xCC, sizeof(pred));
        for (r = 0; r < k->bh; ++r) {
            for (col = 0; col < k->bw; ++col) {
                uint8_t s = (uint8_t)((r * 31 + col * 7 + c * 13 + 3) & 255);
                uint8_t p = (c == 17) ? s : (uint8_t)((s + ((r * 3 + col * 5 + c * 11) % 17) - 8) & 255);
                src[r * k->srcStride + col] = s;
                pred[r * k->predStride + col] = p;
            }
        }
        g_ppcs.frm_hdr.quantization_params.base_q_idx = 0;
        enc.deq_8bit.y_dequant_qtx[0][1] = (int16_t)k->quantizer;
        enc.deq_bd.y_dequant_qtx[0][1] = (int16_t)k->quantizer;
        ctx.full_lambda_md[0] = (uint32_t)k->fullLambda;
        ctx.full_lambda_md[1] = (uint32_t)k->fullLambda;
        model_rd_for_sb_with_curvfit(&g_pcs, &ctx, (BlockSize)k->bsize, k->bw, k->bh, src, (uint32_t)k->srcStride,
                                     pred, (uint32_t)k->predStride, k->planeFrom, k->planeTo, 0, 0, &rate_sum,
                                     &dist_sum, plane_rate, plane_sse, plane_dist);
        printf("mrc_curv %d %d %d %d %d %d %d %d %d %d %d %d %lld %d %d %d %lld %lld %lld %lld %lld %lld\n", c,
               k->bsize, k->bw, k->bh, k->planeFrom, k->planeTo, k->srcStride, k->predStride, k->quantizer,
               k->fullLambda, 0, rate_sum, (long long)dist_sum, plane_rate[0], plane_rate[1], plane_rate[2],
               (long long)plane_sse[0], (long long)plane_sse[1], (long long)plane_sse[2],
               (long long)plane_dist[0], (long long)plane_dist[1], (long long)plane_dist[2]);
    }
}

// =====================================================================
// Section 13 (P2-9): model_rd_for_sb
// (enc_inter_prediction.c:1983-2045 over model_rd_from_sse :1960-1981,
// svt_av1_model_rd_from_var_lapndz :1939-1958, model_rd_norm :1883-1937,
// get_svt_psy_full_dist / svt_psy_distortion (ac_bias.c), get_effective_ac_bias
// (ac_bias.c:197-211), the hadamard/satd full-dist kernels from
// C_DEFAULT/picture_operators_c.c, common_dsp_rtcd.c and Codec/pic_operators.c).
// 8-bit cells only (hbd rows are P4). The source/prediction buffers are
// closed-form deterministic and identical in src/l17_inter/tests/
// test_p2_9_model_rd.cpp; every echoed row scalar is the only input.
// =====================================================================
struct MrdCase {
    int bsize, bsize_uv, bw, bh, bw_uv, bh_uv;
    int org_x, org_y, plane_from, plane_to;
    int ac_bias_milli, is_i_slice, temporal_layer, base_q_idx, quantizer, zero;
};
static const struct MrdCase kMrdCases[18] = {
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0,    0, 0, 0, 0,  40, 0},
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0, 2000, 0, 0, 0,  40, 0},
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0, 2000, 1, 0, 0,  40, 0},
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0, 2000, 0, 1, 0,  40, 0},
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0, 2000, 0, 2, 0,  40, 0},
    { 3, 0,  8,  8,  4,  4,  0,  0,  0,  0, 2000, 0, 3, 0,  40, 0},
    { 6, 3, 16, 16,  8,  8,  8,  4,  0,  2, 2000, 0, 0, 0,  80, 0},
    { 6, 3, 16, 16,  8,  8,  8,  4,  0,  2,    0, 0, 0, 0,  80, 0},
    { 6, 3, 16, 16,  8,  8,  4,  8,  0,  0, 2000, 0, 0, 0,  80, 0},
    { 6, 3, 16, 16,  8,  8,  4,  4,  1,  2, 2000, 0, 0, 0,  80, 0},
    { 9, 6, 32, 32, 16, 16,  8,  4,  0,  2, 2000, 1, 0, 0, 120, 0},
    { 4, 1,  8, 16,  4,  8,  4,  8,  0,  2, 1500, 0, 1, 0, 100, 0},
    { 5, 2, 16,  8,  8,  4,  8,  8,  0,  2, 1000, 0, 2, 0, 160, 0},
    {12, 9, 64, 64, 32, 32,  0,  0,  0,  2, 2000, 0, 0, 0, 200, 0},
    { 0, 0,  4,  4,  4,  4,  8,  4,  0,  2, 2000, 0, 0, 0,   8, 0},
    { 6, 3, 16, 16,  8,  8,  8,  4,  0,  2, 2000, 0, 0, 0,  80, 1},
    { 6, 3, 16, 16,  8,  8,  8,  4,  0,  2, 2000, 1, 0, 1, 512, 0},
    { 9, 6, 32, 32, 16, 16,  8,  4,  0,  2, 2000, 0, 0, 0,   1, 0},
};

static void mrd_fill(int c, int plane, int stride, int zero, uint8_t* src, uint8_t* pred) {
    int r, col;
    for (r = 0; r < 96; ++r) {
        for (col = 0; col < stride; ++col) {
            uint8_t s = (uint8_t)((r * 37 + col * 11 + plane * 53 + c * 7 + 3) & 255);
            uint8_t p = zero ? s : (uint8_t)((s + ((r * 5 + col * 13 + plane * 29 + c * 17) % 23) - 11) & 255);
            src[r * stride + col] = s;
            pred[r * stride + col] = p;
        }
    }
}

static void emit_model_rd_sb(void) {
    static EncodeContext enc;
    static const int kStride[3] = {96, 80, 72};
    ModeDecisionContext ctx;
    BlockGeom geom;
    EbPictureBufferDesc inputPic;
    EbPictureBufferDesc predPic;
    uint8_t srcBuf[3][96 * 96];
    uint8_t predBuf[3][96 * 96];
    int c, p;
    memset(&ctx, 0, sizeof(ctx));
    memset(&enc, 0, sizeof(enc));
    memset(&geom, 0, sizeof(geom));
    memset(&inputPic, 0, sizeof(inputPic));
    memset(&predPic, 0, sizeof(predPic));
    g_ppcs.scs = &g_scs;
    g_ppcs.enhanced_pic = &inputPic;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.input_frame16bit = NULL;
    g_scs.enc_ctx = &enc;
    g_scs.subsampling_x = 1;
    g_scs.subsampling_y = 1;
    g_scs.static_config.encoder_bit_depth = 8;
    ctx.hbd_md = 0;
    ctx.blk_geom = &geom;
    inputPic.stride[0] = (uint16_t)kStride[0];
    inputPic.stride[1] = (uint16_t)kStride[1];
    inputPic.stride[2] = (uint16_t)kStride[2];
    predPic.stride[0] = (uint16_t)kStride[0];
    predPic.stride[1] = (uint16_t)kStride[1];
    predPic.stride[2] = (uint16_t)kStride[2];
    for (p = 0; p < 3; ++p) {
        inputPic.buffer[p] = srcBuf[p];
        predPic.buffer[p] = predBuf[p];
    }
    for (c = 0; c < 18; ++c) {
        const struct MrdCase* k = &kMrdCases[c];
        int rate_sum = 0;
        int64_t dist_sum = 0;
        for (p = 0; p < 3; ++p) {
            mrd_fill(c, p, kStride[p], k->zero, srcBuf[p], predBuf[p]);
        }
        g_ppcs.frm_hdr.quantization_params.base_q_idx = (uint8_t)k->base_q_idx;
        g_pcs.slice_type = k->is_i_slice ? I_SLICE : B_SLICE;
        g_pcs.temporal_layer_index = (uint8_t)k->temporal_layer;
        g_scs.static_config.ac_bias = (double)k->ac_bias_milli / 1000.0;
        enc.deq_8bit.y_dequant_qtx[k->base_q_idx][1] = (int16_t)k->quantizer;
        enc.deq_bd.y_dequant_qtx[k->base_q_idx][1] = (int16_t)k->quantizer;
        geom.bsize = (BlockSize)k->bsize;
        geom.bsize_uv = (BlockSize)k->bsize_uv;
        geom.bwidth = (uint8_t)k->bw;
        geom.bheight = (uint8_t)k->bh;
        geom.bwidth_uv = (uint8_t)k->bw_uv;
        geom.bheight_uv = (uint8_t)k->bh_uv;
        ctx.blk_org_x = k->org_x;
        ctx.blk_org_y = k->org_y;
        model_rd_for_sb(&g_pcs, &predPic, &ctx, k->plane_from, k->plane_to, &rate_sum, &dist_sum, 8);
        printf("mrd_sb %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %lld\n", c,
               k->bsize, k->bsize_uv, k->bw, k->bh, k->bw_uv, k->bh_uv, k->org_x, k->org_y, k->plane_from,
               k->plane_to, 1, 1, k->ac_bias_milli, k->is_i_slice, k->temporal_layer, k->base_q_idx, k->quantizer,
               kStride[0], kStride[1], kStride[2], kStride[0], kStride[1], kStride[2], k->zero, rate_sum,
               (long long)dist_sum);
    }
}

// ===========================================================================
// Section 14: P2-10 dtrace - the inter decision row.
//
// Compiled-SVT oracle: svt_aom_inter_fast_cost (rd_cost.c:1005-1202) over the
// default (primary_ref NONE) inter rate tables derived from the default
// FRAME_CONTEXT CDF families (cabac_context_model.c: default_newmv_cdf ...
// default_switchable_interp_cdf + default_nmv_context; svt_rdo_gen.c P2-10
// extract). A row echoes the fixture inputs (lambda, candidate descriptor and
// luma fast distortion per candidate; the ME triple is echoed for case 0) and
// prints the fast cost per candidate and the chosen index under the
// product_full_mode_decision strict-< first-min rule. The port's decision
// driver / runInterDecisionTrace must reproduce the rows
// (src/l6_pipeline/tests/test_p2_10_decision.cpp).
//
// The layout-UB fixture cells g_me.switchable_interp_fac_bitss[0][0],
// motion_mode_fac_bits[0][0], skip_mode_fac_bits[2][1] are pinned with the
// same sentinels as icf_init_tables; the dtrace cell (64x64,
// EIGHTAP_REGULAR, SIMPLE_TRANSLATION, skip_mode_flag 0) never reads them.
// ===========================================================================
static void dt_init_default_tables(void) {
    int i;
    // Valid CDFs everywhere first (the unused families keep the lcg fill),
    // then the real SVT defaults for the inter families the fast cost reads.
    fill_fc_lcg(0x50443231ULL);  // "PD21"
    memcpy(g_fc.newmv_cdf, default_newmv_cdf, sizeof(default_newmv_cdf));
    memcpy(g_fc.zeromv_cdf, default_zeromv_cdf, sizeof(default_zeromv_cdf));
    memcpy(g_fc.refmv_cdf, default_refmv_cdf, sizeof(default_refmv_cdf));
    memcpy(g_fc.drl_cdf, default_drl_cdf, sizeof(default_drl_cdf));
    memcpy(g_fc.inter_compound_mode_cdf, default_inter_compound_mode_cdf, sizeof(default_inter_compound_mode_cdf));
    memcpy(g_fc.interintra_cdf, default_interintra_cdf, sizeof(default_interintra_cdf));
    memcpy(g_fc.interintra_mode_cdf, default_interintra_mode_cdf, sizeof(default_interintra_mode_cdf));
    memcpy(g_fc.wedge_interintra_cdf, default_wedge_interintra_cdf, sizeof(default_wedge_interintra_cdf));
    memcpy(g_fc.compound_type_cdf, default_compound_type_cdf, sizeof(default_compound_type_cdf));
    memcpy(g_fc.wedge_idx_cdf, default_wedge_idx_cdf, sizeof(default_wedge_idx_cdf));
    memcpy(g_fc.motion_mode_cdf, default_motion_mode_cdf, sizeof(default_motion_mode_cdf));
    memcpy(g_fc.obmc_cdf, default_obmc_cdf, sizeof(default_obmc_cdf));
    memcpy(g_fc.intra_inter_cdf, default_intra_inter_cdf, sizeof(default_intra_inter_cdf));
    memcpy(g_fc.comp_inter_cdf, default_comp_inter_cdf, sizeof(default_comp_inter_cdf));
    memcpy(g_fc.comp_ref_type_cdf, default_comp_ref_type_cdf, sizeof(default_comp_ref_type_cdf));
    memcpy(g_fc.single_ref_cdf, default_single_ref_cdf, sizeof(default_single_ref_cdf));
    memcpy(g_fc.comp_ref_cdf, default_comp_ref_cdf, sizeof(default_comp_ref_cdf));
    memcpy(g_fc.comp_bwdref_cdf, default_comp_bwdref_cdf, sizeof(default_comp_bwdref_cdf));
    memcpy(g_fc.skip_cdfs, default_skip_cdfs, sizeof(default_skip_cdfs));
    memcpy(g_fc.skip_mode_cdfs, default_skip_mode_cdfs, sizeof(default_skip_mode_cdfs));
    memcpy(g_fc.compound_index_cdf, default_compound_idx_cdfs, sizeof(default_compound_idx_cdfs));
    memcpy(g_fc.comp_group_idx_cdf, default_comp_group_idx_cdfs, sizeof(default_comp_group_idx_cdfs));
    memcpy(g_fc.switchable_interp_cdf, default_switchable_interp_cdf, sizeof(default_switchable_interp_cdf));
    g_fc.nmvc = default_nmv_context;
    g_fc.ndvc = default_nmv_context;

    memset(&g_me, 0, sizeof(g_me));
    g_me.nmvcoststack[0] = NULL;
    g_me.nmvcoststack[1] = NULL;
    svt_aom_estimate_syntax_rate(&g_me, false, 0, 0, 0, 0, &g_fc);

    // The frame-1 cell header: single reference, EIGHTAP_REGULAR, non-
    // switchable motion mode, no skip mode, allow_high_precision_mv = 1
    // (qindex 100 < HIGH_PRECISION_MV_QTHRESH_0 128).
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.approx_inter_rate = 0;
    memset(&g_ppcs.frm_hdr, 0, sizeof(g_ppcs.frm_hdr));
    memset(&g_scs.seq_header, 0, sizeof(g_scs.seq_header));
    g_ppcs.frm_hdr.reference_mode = SINGLE_REFERENCE;
    g_ppcs.frm_hdr.interpolation_filter = EIGHTTAP_REGULAR;
    g_ppcs.frm_hdr.is_motion_mode_switchable = 0;
    g_ppcs.frm_hdr.force_integer_mv = 0;
    g_ppcs.frm_hdr.allow_warped_motion = 0;
    g_ppcs.frm_hdr.allow_screen_content_tools = 0;
    g_ppcs.frm_hdr.skip_mode_params.skip_mode_flag = 0;
    g_ppcs.frm_hdr.allow_high_precision_mv = 1;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    g_ppcs.cur_order_hint = 0;
    for (i = 0; i < 7; ++i) g_ppcs.ref_order_hint[i] = 0;
    for (i = 0; i < 8; ++i) g_ppcs.global_motion[i].wmtype = IDENTITY;

    svt_aom_estimate_mv_rate(&g_pcs, &g_me, &g_fc);
    // P2-15: keep the REAL switchable_interp_fac_bits table for the IFS rows
    // (the sentinel below deliberately poisons [0][0] for the pre-IFS rows,
    // whose fast cost must not read the switchable rate).
    memcpy(g_real_switchable_interp_fac, g_me.switchable_interp_fac_bitss,
           sizeof(g_real_switchable_interp_fac));
    g_me.switchable_interp_fac_bitss[0][0] = 777;
    g_me.motion_mode_fac_bits[0][0] = 888;
    g_me.skip_mode_fac_bits[2][1] = 900000;
}

static int dt_pack_mv(int x, int y) {
    return (int)(((uint32_t)(uint16_t)y << 16) | (uint32_t)(uint16_t)x);
}

struct DtCand {
    int mode, rf0, rf1, mv0, pred0, drl;
    uint64_t lumaDist;
};

static void dt_setup_cell(ModeDecisionContext* ctx, BlkStruct* blk, BlockGeom* geom) {
    static MbModeInfo g_dtCur;
    static MbModeInfo* g_dtMiPtr[1];
    memset(ctx, 0, sizeof(*ctx));
    memset(blk, 0, sizeof(*blk));
    memset(geom, 0, sizeof(*geom));
    memset(&g_icXd, 0, sizeof(g_icXd));  // no neighbours (up/left unavailable, counts 0)
    memset(&g_dtCur, 0, sizeof(g_dtCur));
    g_dtMiPtr[0] = &g_dtCur;
    g_icXd.mi = &g_dtMiPtr[0];
    g_icXd.mi_stride = 1;
    blk->av1xd = &g_icXd;
    blk->overlappable_neighbors = 0;
    geom->bsize = BLOCK_64X64;
    geom->bwidth = 64;
    geom->bheight = 64;
    ctx->md_rate_est_ctx = &g_me;
    ctx->blk_ptr = blk;
    ctx->blk_geom = geom;
    ctx->skip_mode_ctx = 0;
    ctx->is_inter_ctx = 0;
    ctx->approx_inter_rate = 0;
    ctx->ifs_ctrls.level = 0;
    ctx->tot_ref_frame_types = 1;
    ctx->ref_frame_type_arr[0] = LAST_FRAME;
}

static void dt_emit(int caseIdx, uint64_t lambda, int nc, const struct DtCand* cands, int meMv, int meFpMv,
                    uint32_t meSad) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = SIMPLE_TRANSLATION;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace %d %llu %d %d %d %u", caseIdx, (unsigned long long)lambda, nc, meMv, meFpMv, meSad);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1, cands[i].mv0, cands[i].pred0,
               cands[i].drl, (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_decision(void) {
    dt_init_default_tables();

    // Case 0: the artifact-A cell (measured on the port's real ME + l17
    // prediction + l16 fast cost; the ME triple and the luma distortions are
    // fixture inputs echoed in the row, the costs and chosen index are the
    // compiled-SVT oracle).
    {
        static const struct DtCand c0[2] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 15593824ULL},               // NEARESTMV (mv 0,0)
            {16, LAST_FRAME, NONE_FRAME, -2097148, 0, 0, 687200ULL},          // NEWMV (mv 4,-32)
        };
        dt_emit(0, 33847ULL, 2, c0, -2097148, -2097152, 42629u);
    }
    // Case 1: exact tie (three identical NEARESTMV candidates) -> chosen 0.
    {
        static const struct DtCand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 1000000ULL},
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 1000000ULL},
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 1000000ULL},
        };
        dt_emit(1, 33847ULL, 3, c, 0, 0, 0);
    }
    // Case 2: GLOBALMV vs NEWMV vs NEARESTMV.
    {
        static const struct DtCand c[3] = {
            {15, LAST_FRAME, NONE_FRAME, 0, 0, 0, 1500000ULL},                // GLOBALMV
            {16, LAST_FRAME, NONE_FRAME, -4297064448, 0, 0, 500000ULL},  // NEWMV
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 900000ULL},                 // NEARESTMV
        };
        dt_emit(2, 33847ULL, 3, c, 0, 0, 0);
    }
    // Case 3: single candidate (chosen 0 regardless).
    {
        static const struct DtCand c[1] = {
            {16, LAST_FRAME, NONE_FRAME, -4295491576, -4295229436, 0, 250000ULL},
        };
        dt_emit(3, 33847ULL, 1, c, 0, 0, 0);
    }
    // Case 4: two tied NEARESTMV candidates + one lower-distortion NEWMV.
    {
        static const struct DtCand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 800000ULL},
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 800000ULL},
            {16, LAST_FRAME, NONE_FRAME, -4296540160, 0, 0, 600000ULL},
        };
        dt_emit(4, 33847ULL, 3, c, 0, 0, 0);
    }
    // Case 5: three NEWMV candidates with different MVs / pred MVs / DRL
    // indices and close distortions (no ref-MV stack: the DRL cost is not
    // read; the MV cost + distortion decide).
    {
        static const struct DtCand c[3] = {
            {16, LAST_FRAME, NONE_FRAME, -4294967280, -4294967288, 0, 400000ULL},
            {16, LAST_FRAME, NONE_FRAME, -4294442976, -4294705136, 1, 390000ULL},
            {16, LAST_FRAME, NONE_FRAME, -4294967296, -4294967296, 2, 380000ULL},
        };
        dt_emit(5, 33847ULL, 3, c, 0, 0, 0);
    }
}

// P2-11a: the 2x2 searched-grid decision rows (artifact B). Per leaf, the
// candidate list / luma distortions / ME triple / neighbour-derived contexts
// are the port driver's measured fixture inputs (echoed in the row); the fast
// costs and chosen index are the COMPILED-SVT svt_aom_inter_fast_cost over the
// row's echoed context (mode_ctx, ref_mv_count, the first four ref-MV stack
// weights, the eight neighbour ref counts). dtrace2 row layout:
//   dtrace2 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount
//           w0 w1 w2 w3 nrc0..nrc7
//           [mode rf0 rf1 mv0 pred0 drl lumaDist]*nc chosen [cost]*nc
static void dt2_emit(int leafIdx, uint64_t lambda, int nc, const struct DtCand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, const int weights[4],
                     const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = SIMPLE_TRANSLATION;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace2 %d %llu %d %d %d %u %d %d", leafIdx, (unsigned long long)lambda, nc, meMv, meFpMv,
           meSad, modeCtx, refMvCount);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1, cands[i].mv0,
               cands[i].pred0, cands[i].drl, (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_decision(void) {
    dt_init_default_tables();

    // Leaf 0 (TL, no neighbours): mode_ctx 0, empty ref-MV stack, no ref
    // counts. ME fp MV (0,-32) -> subpel (0,-36); chosen NEWMV.
    {
        static const struct DtCand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 117184ULL},                    // NEARESTMV mv (0,0)
            {16, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 16112ULL},              // NEWMV mv (0,-36)
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt2_emit(0, 33847ULL, 2, c, -2359296, -2097152, 838u, 0, 0, w, nrc);
    }
    // Leaf 1 (TR, left = TL): mode_ctx 50, stack [TL mv (0,-36)] weight 688,
    // neighbour ref counts {0,1,...}; the refined ME MV equals the neighbour MV
    // so the NEWMV candidate is deduped -> single NEARESTMV candidate.
    {
        static const struct DtCand c[1] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 23568ULL},  // NEARESTMV mv (0,-36)
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt2_emit(1, 33847ULL, 1, c, -2359296, -2097152, 954u, 50, 1, w, nrc);
    }
    // Leaf 2 (BL, above = TL): mode_ctx 50, stack [TL mv (0,-36)] weight 692;
    // chosen NEWMV mv (-18,-32), predmv (0,-36), drl 0.
    {
        static const struct DtCand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 301296ULL},         // NEARESTMV mv (0,-36)
            {16, LAST_FRAME, NONE_FRAME, -2031634, -2359296, 0, 184064ULL},  // NEWMV mv (-18,-32)
        };
        static const int w[4] = {692, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt2_emit(2, 33847ULL, 2, c, -2031634, -2031640, 11750u, 50, 1, w, nrc);
    }
    // Leaf 3 (BR, above = TR, left = BL): mode_ctx 84, stack [TR (0,-36) w
    // 692, BL (-18,-32) w 688], neighbour ref counts {0,2,...}; chosen NEWMV
    // mv (-26,-32), predmv (-18,-32), drl 1.
    {
        static const struct DtCand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 824512ULL},          // NEARESTMV mv (0,-36)
            {16, LAST_FRAME, NONE_FRAME, -2031642, -2031634, 1, 483424ULL},   // NEWMV mv (-26,-32)
        };
        static const int w[4] = {692, 688, 0, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt2_emit(3, 33847ULL, 2, c, -2031642, -2031648, 30341u, 84, 2, w, nrc);
    }
}

// P2-13a: the OBMC 2x2 searched-grid decision rows (artifact D). Same hybrid
// oracle shape as dtrace2: per leaf the candidate descriptors (now including
// motion_mode and num_proj_ref) + luma distortions + ME triple +
// neighbour-derived contexts + the overlappable-neighbour count are the port
// driver's measured fixture inputs; the fast costs and chosen index are the
// COMPILED-SVT svt_aom_inter_fast_cost over the row's echoed context, with
// frm_hdr.is_motion_mode_switchable = 1 (allow_warped_motion = 0). The four
// leaves: TL NEWMV (0,-36) SIMPLE (ov 0); TR NEARESTMV (0,-36) SIMPLE vs
// OBMC; BL NEWMV (64,-64) OBMC wins over its SIMPLE twin; BR NEWMV (72,-64)
// OBMC drl 1. dtrace3 row layout:
//   dtrace3 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov
//           w0 w1 w2 w3 nrc0..nrc7
//           [mode rf0 rf1 mv0 pred0 drl mm npr lumaDist]*nc chosen [cost]*nc
struct Dt3Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr;
    uint64_t lumaDist;
};

static void dt3_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt3Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    blk.overlappable_neighbors = (uint32_t)ov;
    g_ppcs.frm_hdr.is_motion_mode_switchable = 1;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    g_ppcs.frm_hdr.is_motion_mode_switchable = 0;
    printf("dtrace3 %d %llu %d %d %d %u %d %d %d", leafIdx, (unsigned long long)lambda, nc, meMv,
           meFpMv, meSad, modeCtx, refMvCount, ov);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1,
               cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_obmc_decision(void) {
    dt_init_default_tables();
    // Leaf 0 (TL): no neighbours, ov 0 -> SIMPLE only; chose NEWMV mv (0,-36).
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 117184ULL},
            {16, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 16112ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt3_emit(0, 33847ULL, 2, c, -2359296, -2097152, 838u, 0, 0, 0, w, nrc);
    }
    // Leaf 1 (TR, above/left = TL): ov 1; NEARESTMV SIMPLE beats its OBMC twin
    // on the motion-mode bit.
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 23568ULL},
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 1, 0, 23568ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt3_emit(1, 33847ULL, 2, c, -2359296, -2097152, 954u, 50, 1, 1, w, nrc);
    }
    // Leaf 2 (BL, above = TL): ov 1; the refined OBMC NEWMV (64,-64) wins with
    // lumaDist 196352 over the plain NEWMV (-18,-44) at 2301984.
    {
        static const struct Dt3Cand c[4] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 3137616ULL},
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 1, 0, 3137616ULL},
            {16, LAST_FRAME, NONE_FRAME, -2818066, -2359296, 0, 0, 0, 2301984ULL},
            {16, LAST_FRAME, NONE_FRAME, -4194240, -2359296, 0, 1, 0, 196352ULL},
        };
        static const int w[4] = {692, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt3_emit(2, 33847ULL, 4, c, -2818066, -2031640, 138012u, 50, 1, 1, w, nrc);
    }
    // Leaf 3 (BR, above = TR, left = BL): ov 2; refined OBMC NEWMV (72,-64) drl
    // 1 wins with lumaDist 663568.
    {
        static const struct Dt3Cand c[4] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 8741424ULL},
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 1, 0, 7853760ULL},
            {16, LAST_FRAME, NONE_FRAME, -2818074, -2359296, 0, 0, 0, 6327840ULL},
            {16, LAST_FRAME, NONE_FRAME, -4194232, -4194240, 1, 1, 0, 663568ULL},
        };
        static const int w[4] = {692, 688, 0, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt3_emit(3, 33847ULL, 4, c, -2818074, -2031648, 379024u, 84, 2, 2, w, nrc);
    }
}

// P2-13b: the WARPED 2x2 searched-grid decision rows (artifact D2). Same
// hybrid oracle shape as dtrace3: per leaf the candidate descriptors (mode,
// refs, mv, predmv, drl, motion_mode, num_proj_ref, luma distortion), ME
// triple, neighbour-derived contexts and the overlappable-neighbour count are
// the port driver's measured rotation-fixture inputs; the fast costs and
// chosen index are the COMPILED-SVT svt_aom_inter_fast_cost over the row's
// echoed context with frm_hdr.is_motion_mode_switchable = 1 and
// allow_warped_motion = 1 (SPS enable_warped_motion = 1). The four leaves:
// TL NEWMV (-14,10) SIMPLE (ov 0); TR NEWMV (-14,-12) WARPED npr 1; BL
// NEARESTMV (-14,10) WARPED npr 2; BR NEWMV (-15,-21) OBMC drl 1 npr 3.
// dtrace4 row layout is identical to dtrace3.
static void dt4_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt3Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    blk.overlappable_neighbors = (uint32_t)ov;
    g_ppcs.frm_hdr.is_motion_mode_switchable = 1;
    g_ppcs.frm_hdr.allow_warped_motion = 1;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    g_ppcs.frm_hdr.is_motion_mode_switchable = 0;
    g_ppcs.frm_hdr.allow_warped_motion = 0;
    printf("dtrace4 %d %llu %d %d %d %u %d %d %d", leafIdx, (unsigned long long)lambda, nc, meMv,
           meFpMv, meSad, modeCtx, refMvCount, ov);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1,
               cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_warped_decision(void) {
    dt_init_default_tables();
    // Leaf 0 (TL): no neighbours, ov 0 -> SIMPLE only; NEWMV (-14,10).
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 945040ULL},
            {16, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 0, 0, 408000ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt4_emit(0, 33847ULL, 2, c, 720882, 1114096, 23860u, 0, 0, 0, w, nrc);
    }
    // Leaf 1 (TR, left = TL): ov 1; NEWMV WARPED (-14,-12) npr 1 wins.
    {
        static const struct Dt3Cand c[6] = {
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 0, 1, 3002400ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 2, 1, 3026624ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 1, 1, 3002400ULL},
            {16, LAST_FRAME, NONE_FRAME, -720908, 720882, 0, 0, 1, 114560ULL},
            {16, LAST_FRAME, NONE_FRAME, -720910, 720882, 0, 2, 1, 19248ULL},
            {16, LAST_FRAME, NONE_FRAME, -720918, 720882, 0, 1, 1, 107856ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt4_emit(1, 33847ULL, 6, c, -720908, -983056, 5756u, 50, 1, 1, w, nrc);
    }
    // Leaf 2 (BL, above = TL, top-right = TR): ov 1; NEARESTMV WARPED
    // (-14,10) npr 2 wins over its SIMPLE twin at the same MV.
    {
        static const struct Dt3Cand c[6] = {
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 0, 2, 19984ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 2, 2, 7840ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 1, 2, 19984ULL},
            {16, LAST_FRAME, NONE_FRAME, 1310734, 720882, 0, 0, 2, 17232ULL},
            {16, LAST_FRAME, NONE_FRAME, 1114122, 720882, 0, 2, 1, 19136ULL},
            {16, LAST_FRAME, NONE_FRAME, 1179662, 720882, 0, 1, 2, 16800ULL},
        };
        static const int w[4] = {688, 644, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt4_emit(2, 33847ULL, 6, c, 1310734, 1048584, 1342u, 50, 2, 1, w, nrc);
    }
    // Leaf 3 (BR, above = TR, left = BL, tl = TL): ov 2; refined OBMC NEWMV
    // (-15,-21) drl 1 wins.
    {
        static const struct Dt3Cand c[6] = {
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 0, 3, 4617824ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 2, 3, 3979696ULL},
            {13, LAST_FRAME, NONE_FRAME, 720882, 0, 0, 1, 3, 2225920ULL},
            {16, LAST_FRAME, NONE_FRAME, -852000, -720910, 1, 0, 3, 1050432ULL},
            {16, LAST_FRAME, NONE_FRAME, -1048611, -720910, 1, 2, 1, 1018192ULL},
            {16, LAST_FRAME, NONE_FRAME, -1310735, -720910, 1, 1, 3, 642176ULL},
        };
        static const int w[4] = {692, 688, 0, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt4_emit(3, 33847ULL, 6, c, -852000, -983064, 62633u, 84, 2, 2, w, nrc);
    }
}

// P2-14a: the GM + GLOBALMV 2x2 searched-grid decision rows (artifact E).
// Same hybrid oracle shape as dtrace3/4: per leaf the candidate descriptors
// (now including the GLOBALMV candidate at the global MV), luma distortions,
// ME triple, neighbour contexts and overlappable count are the port driver's
// measured hash-block translation fixture inputs; the fast costs and chosen
// index are the COMPILED-SVT svt_aom_inter_fast_cost over the row's echoed
// context (motion-mode switchable off, allow_warped 0). The four leaves:
// TL GLOBALMV (-32,-32) chosen (no neighbours -> NEARESTMV mv 0 loses, NEWMV
// at the same MV loses the MV rate); TR/BL/BR NEARESTMV (-32,-32) chosen
// (the global MV inherited through the AMVP stack beats GLOBALMV on the
// zeromv symbol rate). dtrace5 row layout is identical to dtrace3.
static void dt5_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt3Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    blk.overlappable_neighbors = (uint32_t)ov;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace5 %d %llu %d %d %d %u %d %d %d", leafIdx, (unsigned long long)lambda, nc, meMv,
           meFpMv, meSad, modeCtx, refMvCount, ov);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1,
               cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_gm_decision(void) {
    dt_init_default_tables();
    // Hash-block source shifted right 4 / down 2 px: the ME (8x8 search
    // window +-4) recovers full-pel (-4,-2); GM RANSAC fit params (-4,-2) ->
    // set_global_motion_field swap yields wmmat (-131072,-262144,...) and the
    // GLOBALMV MV (-32,-16) packed as -983072.
    // Leaf 0 (TL): no neighbours (mv 0 for NEARESTMV); GLOBALMV (-32,-16)
    // wins over NEWMV at the same MV via the saved MV rate.
    {
        static const struct Dt3Cand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 47220224ULL},
            {16, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 3073904ULL},
            {15, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 3073904ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt5_emit(0, 33847ULL, 3, c, -983072, -983072, 192398u, 0, 0, 0, w, nrc);
    }
    // Leaf 1 (TR): NEARESTMV (-32,-16) inherited from TL beats GLOBALMV.
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 5049776ULL},
            {15, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 5049776ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt5_emit(1, 33847ULL, 2, c, -983072, -983072, 315661u, 51, 1, 1, w, nrc);
    }
    // Leaf 2 (BL): NEARESTMV (-32,-16) beats GLOBALMV.
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 3755632ULL},
            {15, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 3755632ULL},
        };
        static const int w[4] = {692, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt5_emit(2, 33847ULL, 2, c, -983072, -983072, 234777u, 51, 1, 1, w, nrc);
    }
    // Leaf 3 (BR): NEARESTMV (-32,-16) beats GLOBALMV.
    {
        static const struct Dt3Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 2647056ULL},
            {15, LAST_FRAME, NONE_FRAME, -983072, 0, 0, 0, 0, 2647056ULL},
        };
        static const int w[4] = {740, 0, 0, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt5_emit(3, 33847ULL, 2, c, -983072, -983072, 165491u, 85, 1, 2, w, nrc);
    }
}

// P2-14b: the ROTZOOM global-motion + GLOBALMV 2x2 searched-grid decision
// rows (artifact E2). Same hybrid oracle shape as dtrace3/4/5: per leaf the
// candidate descriptors (NEARESTMV, NEWMV, GLOBALMV), luma distortions, ME
// triple, neighbour contexts and overlappable count are the port driver's
// measured rotated-hash-fixture inputs; the fast costs and chosen index are
// the COMPILED-SVT svt_aom_inter_fast_cost over the row's echoed context
// (motion-mode switchable off, allow_warped 0; the compiled fast cost does
// not read the GM model at IFS_OFF, so the echo is exact).
// The `gmrot` header row (before the four dtrace6 rows) pins the frame-level
// GM conversion outcome: applied=1, ROTZOOM (2), estimate wmtype 2,
// 64 correspondences, ref SAD 91890, and est == field wmmat
// (-221184, 228352, 65418, 6908, -6908, 65418) - the AV1 spec wmmat[0]/[1]
// swap is TRANSLATION-only, so a non-translation model is unchanged by
// set_global_motion_field. dtrace6 row layout is identical to dtrace5.
static void dt6_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt3Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    blk.overlappable_neighbors = (uint32_t)ov;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace6 %d %llu %d %d %d %u %d %d %d", leafIdx, (unsigned long long)lambda, nc, meMv,
           meFpMv, meSad, modeCtx, refMvCount, ov);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1,
               cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_gm_rot_decision(void) {
    dt_init_default_tables();
    // Frame-level ROTZOOM conversion row: applied wmtype estWmtype corr refSad
    // estWmmat[6] fieldWmmat[6]. The 6-degree hash rotation's estimate
    // (-221184, 228352, 65418, 6908, -6908, 65418) is ROTZOOM
    // (wmmat[2]==wmmat[5]==65418, wmmat[4]==-wmmat[3]==-6908); estimate and
    // field model are identical (no TRANSLATION-style swap).
    printf("gmrot 1 2 2 64 91890 -221184 228352 65418 6908 -6908 65418 -221184 228352 65418 6908 -6908 65418\n");
    // Leaf 0 (TL): NEARESTMV 0, NEWMV (-12,14) = 983028, GLOBALMV (-15,15) =
    // 1048561; GLOBALMV's warp prediction (luma 1,675,360) wins by >7x over
    // NEWMV (12,079,904).
    {
        static const struct Dt3Cand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 27323072ULL},
            {16, LAST_FRAME, NONE_FRAME, 983028, 0, 0, 0, 0, 12079904ULL},
            {15, LAST_FRAME, NONE_FRAME, 1048561, 0, 0, 0, 0, 1675360ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt6_emit(0, 33847ULL, 3, c, 983028, 1114104, 692158u, 0, 0, 0, w, nrc);
    }
    // Leaf 1 (TR): NEARESTMV (-15,15) inherited from TL, NEWMV (-14,-12),
    // GLOBALMV (-15,-12) = -720911; chosen GLOBALMV.
    {
        static const struct Dt3Cand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 1048561, 0, 0, 0, 0, 51268512ULL},
            {16, LAST_FRAME, NONE_FRAME, -720910, 1048561, 0, 0, 0, 14991712ULL},
            {15, LAST_FRAME, NONE_FRAME, -720911, 0, 0, 0, 0, 2576560ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt6_emit(1, 33847ULL, 3, c, -720910, -983056, 863291u, 51, 1, 1, w, nrc);
    }
    // Leaf 2 (BL): NEARESTMV (-15,15), NEWMV (12,12), GLOBALMV (12,15) =
    // 983052; chosen GLOBALMV.
    {
        static const struct Dt3Cand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, 1048561, 0, 0, 0, 0, 38273536ULL},
            {16, LAST_FRAME, NONE_FRAME, 786444, 1048561, 0, 0, 0, 11387984ULL},
            {15, LAST_FRAME, NONE_FRAME, 983052, 0, 0, 0, 0, 1799056ULL},
        };
        static const int w[4] = {688, 644, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt6_emit(2, 33847ULL, 3, c, 786444, 524304, 647630u, 51, 2, 1, w, nrc);
    }
    // Leaf 3 (BR): NEARESTMV (-15,-12) from TR, NEWMV (14,-14) drl 1,
    // GLOBALMV (12,-12) = -786420; chosen GLOBALMV.
    {
        static const struct Dt3Cand c[3] = {
            {13, LAST_FRAME, NONE_FRAME, -720911, 0, 0, 0, 0, 27439520ULL},
            {16, LAST_FRAME, NONE_FRAME, -917490, 983052, 1, 0, 0, 7873520ULL},
            {15, LAST_FRAME, NONE_FRAME, -786420, 0, 0, 0, 0, 1339520ULL},
        };
        static const int w[4] = {688, 688, 4, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt6_emit(3, 33847ULL, 3, c, -917490, -1048560, 454579u, 85, 3, 2, w, nrc);
    }
}

// P2-15a: the IFS (interpolation filter search at MDS0) decision rows on the
// CS4-shift 2x2 grid (the artifact-B fixture with the frame header
// interpolation_filter = SWITCHABLE and ctx->ifs_ctrls.level = IFS_MDS0).
// The fast cost is the COMPILED-SVT svt_aom_inter_fast_cost, which adds
// svt_aom_get_switchable_rate's luma rate for every candidate (the header
// filter is SWITCHABLE and the row's per-candidate filter pack was selected
// by the port's interpolation_filter_search). The neighbour carrier is the
// bordered xd pointer array (mi[-mi_stride] = above, mi[-1] = left, mi[0] =
// current); above/left are the previously CHOSEN leaves' states (ref LAST /
// NONE, interp_filters = chosen pack), so the switchable-interp context
// (ifsc) is the decoder-derived one. Row layout:
//   dtrace7 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov ifsc
//           w[4] nrc[8]
//           { mode rf0 rf1 mv0 pred0 drl mm npr filt luma }*
//           chosen { cost }*
// where filt is the candidate's IFS-selected filter pack and ifsc the
// switchable-interp context dir 0 (0..3).
struct Dt7Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr, filt;
    uint64_t lumaDist;
};

// The xd neighbour fixture for the IFS rows: above/left neighbour states are
// LAST/NONE with the given chosen filter packs; g_icXd.mi points at the
// current slot of a 3-slot bordered array (stride 2).
static MbModeInfo g_dtIfsAbove;
static MbModeInfo g_dtIfsLeft;
static MbModeInfo g_dtIfsCur;
static MbModeInfo* g_dtIfsPtr[3];
static void dt7_set_xd(int upAvail, int leftAvail, int upFilter, int leftFilter) {
    memset(&g_icXd, 0, sizeof(g_icXd));
    memset(&g_dtIfsAbove, 0, sizeof(g_dtIfsAbove));
    memset(&g_dtIfsLeft, 0, sizeof(g_dtIfsLeft));
    memset(&g_dtIfsCur, 0, sizeof(g_dtIfsCur));
    g_dtIfsAbove.bsize = BLOCK_32X32;
    g_dtIfsAbove.block_mi.mode = NEWMV;
    g_dtIfsAbove.block_mi.ref_frame[0] = LAST_FRAME;
    g_dtIfsAbove.block_mi.ref_frame[1] = NONE_FRAME;
    g_dtIfsAbove.block_mi.interp_filters = (uint32_t)upFilter;
    g_dtIfsLeft.bsize = BLOCK_32X32;
    g_dtIfsLeft.block_mi.mode = NEWMV;
    g_dtIfsLeft.block_mi.ref_frame[0] = LAST_FRAME;
    g_dtIfsLeft.block_mi.ref_frame[1] = NONE_FRAME;
    g_dtIfsLeft.block_mi.interp_filters = (uint32_t)leftFilter;
    g_dtIfsCur.bsize = BLOCK_32X32;
    g_dtIfsPtr[0] = &g_dtIfsAbove;
    g_dtIfsPtr[1] = &g_dtIfsLeft;
    g_dtIfsPtr[2] = &g_dtIfsCur;
    g_icXd.mi = &g_dtIfsPtr[2];
    g_icXd.mi_stride = 2;
    g_icXd.up_available = (int8_t)(upAvail ? 1 : 0);
    g_icXd.left_available = (int8_t)(leftAvail ? 1 : 0);
    g_icXd.above_mbmi = upAvail ? &g_dtIfsAbove : NULL;
    g_icXd.left_mbmi = leftAvail ? &g_dtIfsLeft : NULL;
}

static void dt7_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt7Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8], int upAvail, int leftAvail,
                     int upFilter, int leftFilter) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    int ifsc;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    dt7_set_xd(upAvail, leftAvail, upFilter, leftFilter);
    blk.overlappable_neighbors = (uint32_t)ov;
    blk.av1xd = &g_icXd;
    ctx.ifs_ctrls.level = IFS_MDS0;
    ctx.blk_ptr = &blk;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    ifsc = svt_aom_get_pred_context_switchable_interp(LAST_FRAME, NONE_FRAME, &g_icXd, 0);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = (uint32_t)cands[i].filt;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace7 %d %llu %d %d %d %u %d %d %d %d", leafIdx, (unsigned long long)lambda, nc,
           meMv, meFpMv, meSad, modeCtx, refMvCount, ov, ifsc);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0, cands[i].rf1,
               cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               cands[i].filt, (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_ifs_decision(void) {
    dt_init_default_tables();
    // Restore the real switchable_interp_fac_bits table for the IFS rate (the
    // pre-IFS rows' sentinel [0][0] = 777 is overwritten for these rows and
    // put back afterwards).
    memcpy(g_me.switchable_interp_fac_bitss, g_real_switchable_interp_fac,
           sizeof(g_real_switchable_interp_fac));
    g_ppcs.frm_hdr.interpolation_filter = SWITCHABLE;
    g_scs.seq_header.enable_dual_filter = 0;
    // CS4-shift fixture (the artifact-B cell): TL NEWMV (0,-36) -> IFS picks
    // EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH (0x00010001 = 65537), luma 8,016; TR
    // NEARESTMV inherits TL's MV, filter 65537; BL NEWMV (-18,-32) filter
    // 65537; BR NEWMV (-26,-32) drl 1 filter 65537. The leftover NEARESTMV
    // candidates: TL fullpel (rate-only -> EIGHTTAP_REGULAR 0), BL over a
    // flat region (regular 0), BR over the flat region with a noisy boundary
    // (MULTITAP_SHARP 0x00020002 = 131074). The switchable-interp contexts
    // are TL 3 (no neighbours), TR/BL/BR 1 (one SMOOTH neighbour).
    {
        static const struct Dt7Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 117184ULL},
            {16, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 65537, 8016ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt7_emit(0, 33847ULL, 2, c, -2359296, -2097152, 838u, 0, 0, 0, w, nrc, 0, 0, 0, 0);
    }
    {
        static const struct Dt7Cand c[1] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 65537, 10848ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt7_emit(1, 33847ULL, 1, c, -2359296, -2097152, 954u, 50, 1, 1, w, nrc, 0, 1, 0, 65537);
    }
    {
        static const struct Dt7Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 0, 301296ULL},
            {16, LAST_FRAME, NONE_FRAME, -2031634, -2359296, 0, 0, 0, 65537, 184352ULL},
        };
        static const int w[4] = {692, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt7_emit(2, 33847ULL, 2, c, -2031634, -2031640, 11750u, 50, 1, 1, w, nrc, 1, 0, 65537, 0);
    }
    {
        static const struct Dt7Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -2359296, 0, 0, 0, 0, 131074, 818608ULL},
            {16, LAST_FRAME, NONE_FRAME, -2031642, -2031634, 1, 0, 0, 65537, 482944ULL},
        };
        static const int w[4] = {692, 688, 0, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt7_emit(3, 33847ULL, 2, c, -2031642, -2031648, 30341u, 84, 2, 2, w, nrc, 1, 1, 65537, 65537);
    }
    // Restore the pre-IFS sentinel so the table's state is as dt_init left it.
    g_me.switchable_interp_fac_bitss[0][0] = 777;
}

// P2-15b: the inter-intra decision rows on the blended-CS4 2x2 grid (the
// artifact-F2 fixture with the SPS enable_interintra_compound = 1). The fast
// cost is the COMPILED-SVT svt_aom_inter_fast_cost: because the SPS bit is on,
// every allowed 32x32 candidate pays interintra_cdf[group][is_interintra_used]
// (and the mode / wedge terms for inter-intra candidates); the TL leaf also
// carries the two inter-intra twins of its simple candidates. The row echoes
// the port driver's measured fixture inputs (modeCtx, refMvCount, stack
// weights, neighbour ref counts, the ME triple) and the candidate descriptors
// (including the inter-intra fields), and prints the compiled-SVT fast costs
// and the strict-< first-min chosen index. Row layout:
//   dtrace8 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov
//           w[4] nrc[8]
//           { mode rf0 rf1 mv0 pred0 drl mm npr filt iiUsed iiMode useWedge iiWedge luma }*
//           chosen { cost }*
struct Dt8Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr, filt;
    int iiUsed, iiMode, useWedge, iiWedge;
    uint64_t lumaDist;
};

static void dt8_emit(int leafIdx, uint64_t lambda, int nc, const struct Dt8Cand* cands, int meMv,
                     int meFpMv, uint32_t meSad, int modeCtx, int refMvCount, int ov,
                     const int weights[4], const int nrc[8]) {
    int i;
    uint64_t costs[8];
    int chosen = 0;
    uint64_t bestCost = (uint64_t)~0;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    dt_setup_cell(&ctx, &blk, &geom);
    geom.bsize = BLOCK_32X32;
    geom.bwidth = 32;
    geom.bheight = 32;
    blk.overlappable_neighbors = (uint32_t)ov;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
    g_icXd.ref_mv_count[LAST_FRAME] = (uint8_t)refMvCount;
    ctx.inter_mode_ctx[LAST_FRAME] = (int16_t)modeCtx;
    for (i = 0; i < 4; ++i) ctx.ref_mv_stack[LAST_FRAME][i].weight = weights[i];
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = (uint32_t)cands[i].filt;
        cand.block_mi.interinter_comp.type = COMPOUND_AVERAGE;
        cand.block_mi.motion_mode = (MotionMode)cands[i].mm;
        cand.block_mi.num_proj_ref = (uint8_t)cands[i].npr;
        cand.block_mi.is_interintra_used = (uint8_t)cands[i].iiUsed;
        cand.block_mi.interintra_mode = (InterIntraMode)cands[i].iiMode;
        cand.block_mi.use_wedge_interintra = (uint8_t)cands[i].useWedge;
        cand.block_mi.interintra_wedge_index = (int8_t)cands[i].iiWedge;
        cand.drl_index = (uint8_t)cands[i].drl;
        cb.cand = &cand;
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        if (costs[i] < bestCost) {
            bestCost = costs[i];
            chosen = i;
        }
    }
    printf("dtrace8 %d %llu %d %d %d %u %d %d %d", leafIdx, (unsigned long long)lambda, nc, meMv,
           meFpMv, meSad, modeCtx, refMvCount, ov);
    for (i = 0; i < 4; ++i) printf(" %d", weights[i]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0,
               cands[i].rf1, cands[i].mv0, cands[i].pred0, cands[i].drl, cands[i].mm, cands[i].npr,
               cands[i].filt, cands[i].iiUsed, cands[i].iiMode, cands[i].useWedge, cands[i].iiWedge,
               (unsigned long long)cands[i].lumaDist);
    printf(" %d", chosen);
    for (i = 0; i < nc; ++i) printf(" %llu", (unsigned long long)costs[i]);
    printf("\n");
}

static void emit_inter_grid_ii_decision(void) {
    dt_init_default_tables();
    // The SPS enable_interintra_compound bit: every allowed 32x32 candidate
    // pays the interintra_cdf session-flag rate (and inter-intra candidates pay
    // the mode / wedge terms).
    g_scs.seq_header.enable_interintra_compound = 1;
    g_ppcs.frm_hdr.interpolation_filter = EIGHTTAP_REGULAR;
    // Leaf 0 (TL): the inter-intra leaf. Candidates: NEARESTMV (0,0) and
    // NEWMV (26,-4) = packed -262118, each with an inter-intra twin carrying
    // is_interintra_used 1, interintra_mode DC (0), non-wedge, ref_frame[1]
    // INTRA_FRAME. The NEWMV inter-intra twin wins (cost 2,527,390).
    {
        static const struct Dt8Cand c[4] = {
            {13, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 776928ULL},
            {13, LAST_FRAME, INTRA_FRAME, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 31632ULL},
            {16, LAST_FRAME, NONE_FRAME, -262118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 789184ULL},
            {16, LAST_FRAME, INTRA_FRAME, -262118, 0, 0, 0, 0, 0, 1, 0, 0, 0, 13872ULL},
        };
        static const int w[4] = {0, 0, 0, 0};
        static const int nrc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        dt8_emit(0, 33847ULL, 4, c, -262118, 24, 47780u, 0, 0, 0, w, nrc);
    }
    // Leaf 1 (TR): non-II. NEARESTMV (26,-4) inherited from TL's chosen MV;
    // NEWMV (36,-6) = -393180 pred (26,-4) = -262118; chosen NEWMV.
    {
        static const struct Dt8Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -262118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 798368ULL},
            {16, LAST_FRAME, NONE_FRAME, -393180, -262118, 0, 0, 0, 0, 0, 0, 0, 0, 787552ULL},
        };
        static const int w[4] = {688, 0, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt8_emit(1, 33847ULL, 2, c, -393180, 24, 44924u, 50, 1, 1, w, nrc);
    }
    // Leaf 2 (BL): NEARESTMV (26,-4); NEWMV (16,-28) = -1834992 pred (26,-4);
    // chosen NEARESTMV.
    {
        static const struct Dt8Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -262118, 0, 0, 0, 0, 0, 0, 0, 0, 0, 728272ULL},
            {16, LAST_FRAME, NONE_FRAME, -1834992, -262118, 0, 0, 0, 0, 0, 0, 0, 0, 959312ULL},
        };
        static const int w[4] = {688, 644, 0, 0};
        static const int nrc[8] = {0, 1, 0, 0, 0, 0, 0, 0};
        dt8_emit(2, 33847ULL, 2, c, -1834992, -2097128, 56116u, 50, 2, 1, w, nrc);
    }
    // Leaf 3 (BR): the full-RD BL choice (NEWMV (16,-28)) feeds BR's AMVP
    // stack, so the NEARESTMV candidate is TR's chosen NEWMV (36,-6) =
    // -393180 and the NEWMV candidate is (16,-28) = -1834992 with the same
    // pred, drl 1 (the row's chosen is the compiled-SVT fast-cost argmin; the
    // full-RD driver picks NEWMV - dtrace9 case 28).
    {
        static const struct Dt8Cand c[2] = {
            {13, LAST_FRAME, NONE_FRAME, -393180, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1984624ULL},
            {16, LAST_FRAME, NONE_FRAME, -1834992, -1834992, 1, 0, 0, 0, 0, 0, 0, 0, 2530496ULL},
        };
        static const int w[4] = {688, 688, 4, 0};
        static const int nrc[8] = {0, 2, 0, 0, 0, 0, 0, 0};
        dt8_emit(3, 33847ULL, 2, c, -1834992, -2097128, 146314u, 84, 3, 2, w, nrc);
    }
}
// ===========================================================================
// Section 15 (P2-12a): multi-reference + compound oracle rows (artifact C).
// ---------------------------------------------------------------------------
// Artifact C (the 3-frame stream) sets the SPS enable_masked_compound = 1,
// enable_jnt_comp = 0 and order hints off. The inter2 frame references slot 1
// through LAST (list0 ref0) and slot 0 through BWDREF (list1 ref0), so its
// ref_frame_type list is {LAST, BWDREF, LAST+BWDREF} and every block is
// single-ref LAST/BWDREF or the bidirectional compound LAST+BWDREF (comp type
// 8). The BIDIR pair keeps the compound ref-rate path on the correctly-shaped
// comp_ref / comp_bwdref / comp_ref_type tables. (P2-12c fixed the shim's
// UNIDIR_COMP_REFS 2 -> 4, so the uni-directional pairs are now real
// three-column tables and are covered by Section 16 below plus the
// regenerated icf_reftype rows for ref types 8..11.)
//
// Row families:
//   refs  estimate_ref_frame_type_bits (LAST, BWDREF, LAST+BWDREF) and
//         estimate_ref_frames_num_bits over the 3-entry list, with the
//         neighbor-state x neighbor-ref-count fixtures.
//   cmp   svt_aom_inter_fast_cost + get_compound_mode_rate over the artifact-C
//         candidate matrix (single LAST/BWDREF, compound LAST+BWDREF across the
//         inter modes x compound group/type/wedge/mask), with the echoed
//         contexts (mode_ctx, ref-MV counts/weights, neighbor ref counts,
//         neighbor compound states).
//
// The neighbor states are echoed explicitly so the port test builds the same
// above/left mbmi without an index table:
//   aAvail aSecond aGroup aIdx aRf0  lAvail lSecond lGroup lIdx lRf0
// ===========================================================================
static MbModeInfo g_p212Above;
static MbModeInfo g_p212Left;
static MbModeInfo g_p212Cur;
static MbModeInfo* g_p212MiPtr[3];
// The echoed neighbor states: {avail, second, group, idx, rf0}. State 0 =
// no neighbour; 1 = single ALTREF (the group-ctx 3 branch); 2 = compound
// group 0 idx 0; 3 = compound group 1 idx 1.
static const int kP212States[4][5] = {
    {0, 0, 0, 0, 0},
    {1, 0, 0, 0, ALTREF_FRAME},
    {1, 1, 0, 0, LAST_FRAME},
    {1, 1, 1, 1, LAST_FRAME},
};

static void p212_build_xd(int aAvail, int aSecond, int aGroup, int aIdx, int aRf0,
                          int lAvail, int lSecond, int lGroup, int lIdx, int lRf0,
                          const int nrc[8]) {
    int i;
    memset(&g_icXd, 0, sizeof(g_icXd));
    memset(&g_p212Cur, 0, sizeof(g_p212Cur));
    memset(&g_p212Above, 0, sizeof(g_p212Above));
    memset(&g_p212Left, 0, sizeof(g_p212Left));
    g_p212Cur.bsize = BLOCK_32X32;
    if (aAvail) {
        g_p212Above.bsize = BLOCK_32X32;
        g_p212Above.block_mi.ref_frame[0] = (MvReferenceFrame)aRf0;
        g_p212Above.block_mi.ref_frame[1] = aSecond ? LAST_FRAME : NONE_FRAME;
        g_p212Above.block_mi.comp_group_idx = (uint8_t)aGroup;
        g_p212Above.block_mi.compound_idx = (uint8_t)aIdx;
    }
    if (lAvail) {
        g_p212Left.bsize = BLOCK_32X32;
        g_p212Left.block_mi.ref_frame[0] = (MvReferenceFrame)lRf0;
        g_p212Left.block_mi.ref_frame[1] = lSecond ? LAST_FRAME : NONE_FRAME;
        g_p212Left.block_mi.comp_group_idx = (uint8_t)lGroup;
        g_p212Left.block_mi.compound_idx = (uint8_t)lIdx;
    }
    g_p212MiPtr[0] = &g_p212Above;
    g_p212MiPtr[1] = &g_p212Left;
    g_p212MiPtr[2] = &g_p212Cur;
    g_icXd.mi = &g_p212MiPtr[2];
    g_icXd.mi_stride = 2;
    g_icXd.up_available = (int8_t)(aAvail != 0);
    g_icXd.left_available = (int8_t)(lAvail != 0);
    g_icXd.above_mbmi = aAvail ? &g_p212Above : NULL;
    g_icXd.left_mbmi = lAvail ? &g_p212Left : NULL;
    for (i = 0; i < 8; ++i) g_icXd.neighbors_ref_counts[i] = (uint8_t)nrc[i];
}

// The artifact-C frame-1/inter2 header constants: SELECT, masked on, jnt off,
// order hints off, EIGHTTAP_REGULAR, allow_high_precision_mv.
static void p212_init_tables(int enableMasked, int enableJnt) {
    int i;
    dt_init_default_tables();
    memset(&g_ppcs.frm_hdr, 0, sizeof(g_ppcs.frm_hdr));
    memset(&g_scs.seq_header, 0, sizeof(g_scs.seq_header));
    g_ppcs.frm_hdr.reference_mode = REFERENCE_MODE_SELECT;
    g_ppcs.frm_hdr.interpolation_filter = EIGHTTAP_REGULAR;
    g_ppcs.frm_hdr.is_motion_mode_switchable = 0;
    g_ppcs.frm_hdr.force_integer_mv = 0;
    g_ppcs.frm_hdr.allow_warped_motion = 0;
    g_ppcs.frm_hdr.allow_screen_content_tools = 0;
    g_ppcs.frm_hdr.skip_mode_params.skip_mode_flag = 0;
    g_ppcs.frm_hdr.allow_high_precision_mv = 1;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    g_ppcs.cur_order_hint = 0;
    for (i = 0; i < 7; ++i) g_ppcs.ref_order_hint[i] = 0;
    for (i = 0; i < 8; ++i) g_ppcs.global_motion[i].wmtype = IDENTITY;
    g_scs.seq_header.enable_interintra_compound = 0;
    g_scs.seq_header.enable_masked_compound = (uint8_t)enableMasked;
    g_scs.seq_header.enable_dual_filter = 0;
    g_scs.seq_header.order_hint_info.enable_order_hint = 0;
    g_scs.seq_header.order_hint_info.enable_jnt_comp = (uint8_t)enableJnt;
    g_scs.seq_header.order_hint_info.enable_ref_frame_mvs = 0;
    g_scs.seq_header.order_hint_info.order_hint_bits = 0;
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
}

static void p212_setup_ctx(ModeDecisionContext* ctx, BlkStruct* blk, BlockGeom* geom, int bsize,
                           int above, int left, const int nrc[8], int enableMasked, int enableJnt) {
    int i;
    // The artifact-C compound pair is BIDIR LAST+BWDREF (list0 ref0 = the
    // refreshed inter1 frame, list1 ref0 = the key frame): comp type 8.
    MvReferenceFrame pair[2] = {LAST_FRAME, BWDREF_FRAME};
    const int compType = (int)av1_ref_frame_type(pair);
    p212_init_tables(enableMasked, enableJnt);
    p212_build_xd(kP212States[above][0], kP212States[above][1], kP212States[above][2],
                  kP212States[above][3], kP212States[above][4], kP212States[left][0],
                  kP212States[left][1], kP212States[left][2], kP212States[left][3],
                  kP212States[left][4], nrc);
    memset(ctx, 0, sizeof(*ctx));
    memset(blk, 0, sizeof(*blk));
    memset(geom, 0, sizeof(*geom));
    blk->av1xd = &g_icXd;
    blk->overlappable_neighbors = 0;
    geom->bsize = (BlockSize)bsize;
    geom->bwidth = block_size_wide[bsize];
    geom->bheight = block_size_high[bsize];
    ctx->md_rate_est_ctx = &g_me;
    ctx->blk_ptr = blk;
    ctx->blk_geom = geom;
    ctx->skip_mode_ctx = 0;
    ctx->is_inter_ctx = 0;
    ctx->approx_inter_rate = 0;
    ctx->ifs_ctrls.level = 0;
    ctx->tot_ref_frame_types = 3;
    ctx->ref_frame_type_arr[0] = LAST_FRAME;
    ctx->ref_frame_type_arr[1] = BWDREF_FRAME;
    ctx->ref_frame_type_arr[2] = (MvReferenceFrame)compType;
    for (i = 0; i < 9; ++i) ctx->inter_mode_ctx[i] = 0;
}

static void refs_emit(int caseIdx, int above, int left, const int nrc[8]) {
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    MvReferenceFrame pair[2] = {LAST_FRAME, BWDREF_FRAME};
    const int compType = (int)av1_ref_frame_type(pair);
    uint64_t bLast, bBwd, bComp;
    int i;
    p212_setup_ctx(&ctx, &blk, &geom, BLOCK_32X32, above, left, nrc, 1, 0);
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    bLast = estimate_ref_frame_type_bits(&ctx, &blk, (uint8_t)LAST_FRAME, 0);
    bBwd = estimate_ref_frame_type_bits(&ctx, &blk, (uint8_t)BWDREF_FRAME, 0);
    bComp = estimate_ref_frame_type_bits(&ctx, &blk, (uint8_t)compType, 1);
    printf("refs %d %d %d %d %d %d %d %d %d %d %d", caseIdx, above, left, kP212States[above][0],
           kP212States[above][1], kP212States[above][2], kP212States[above][3],
           kP212States[above][4], kP212States[left][0], kP212States[left][1],
           kP212States[left][2]);
    printf(" %d %d %d", kP212States[left][3], kP212States[left][4], compType);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    printf(" %llu %llu %llu %llu %llu %llu\n", (unsigned long long)bLast,
           (unsigned long long)bBwd, (unsigned long long)bComp,
           (unsigned long long)ctx.estimate_ref_frames_num_bits[LAST_FRAME],
           (unsigned long long)ctx.estimate_ref_frames_num_bits[BWDREF_FRAME],
           (unsigned long long)ctx.estimate_ref_frames_num_bits[compType]);
}

struct P212Cand {
    int mode, rf0, rf1;
    int mv0, mv1, pred0, pred1, drl;
    int cgi, ci, ctype, wedgeIdx, wedgeSign, maskType;
    uint64_t lumaDist;
};

static void cmp_emit(int caseIdx, uint64_t lambda, int above, int left, const int nrc[8],
                     int enableMasked, int enableJnt, int bsize,
                     const int modeCtx[3], const int refMvCnt[3], const int weights[3][4],
                     const struct P212Cand* cands, int nc) {
    int i, k;
    ModeDecisionContext ctx;
    BlkStruct blk;
    BlockGeom geom;
    MvReferenceFrame pair[2] = {LAST_FRAME, BWDREF_FRAME};
    const int compType = (int)av1_ref_frame_type(pair);
    const int rts[3] = {LAST_FRAME, BWDREF_FRAME, compType};
    uint64_t costs[16];
    uint32_t lumaRates[16], chromaRates[16], compRates[16];
    p212_setup_ctx(&ctx, &blk, &geom, bsize, above, left, nrc, enableMasked, enableJnt);
    ctx.tot_ref_frame_types = 3;
    ctx.ref_frame_type_arr[0] = (MvReferenceFrame)rts[0];
    ctx.ref_frame_type_arr[1] = (MvReferenceFrame)rts[1];
    ctx.ref_frame_type_arr[2] = (MvReferenceFrame)rts[2];
    for (i = 0; i < 3; ++i) {
        ctx.inter_mode_ctx[rts[i]] = (int16_t)modeCtx[i];
        g_icXd.ref_mv_count[rts[i]] = (uint8_t)refMvCnt[i];
        for (k = 0; k < 4; ++k) ctx.ref_mv_stack[rts[i]][k].weight = weights[i][k];
    }
    estimate_ref_frames_num_bits(&ctx, &g_pcs);
    for (i = 0; i < nc; ++i) {
        ModeDecisionCandidate cand;
        ModeDecisionCandidateBuffer cb;
        memset(&cand, 0, sizeof(cand));
        memset(&cb, 0, sizeof(cb));
        cand.block_mi.mode = (PredictionMode)cands[i].mode;
        cand.block_mi.ref_frame[0] = (MvReferenceFrame)cands[i].rf0;
        cand.block_mi.ref_frame[1] = (MvReferenceFrame)cands[i].rf1;
        cand.block_mi.mv[0].x = (int16_t)(cands[i].mv0 & 0xFFFF);
        cand.block_mi.mv[0].y = (int16_t)((cands[i].mv0 >> 16) & 0xFFFF);
        cand.block_mi.mv[1].x = (int16_t)(cands[i].mv1 & 0xFFFF);
        cand.block_mi.mv[1].y = (int16_t)((cands[i].mv1 >> 16) & 0xFFFF);
        cand.pred_mv[0].x = (int16_t)(cands[i].pred0 & 0xFFFF);
        cand.pred_mv[0].y = (int16_t)((cands[i].pred0 >> 16) & 0xFFFF);
        cand.pred_mv[1].x = (int16_t)(cands[i].pred1 & 0xFFFF);
        cand.pred_mv[1].y = (int16_t)((cands[i].pred1 >> 16) & 0xFFFF);
        cand.block_mi.interp_filters = 0;  // EIGHTTAP_REGULAR pack
        cand.block_mi.comp_group_idx = (uint8_t)cands[i].cgi;
        cand.block_mi.compound_idx = (uint8_t)cands[i].ci;
        cand.block_mi.interinter_comp.type = (CompoundType)cands[i].ctype;
        cand.block_mi.interinter_comp.wedge_index = (uint8_t)cands[i].wedgeIdx;
        cand.block_mi.interinter_comp.wedge_sign = (uint8_t)cands[i].wedgeSign;
        cand.block_mi.interinter_comp.mask_type = (DIFFWTD_MASK_TYPE)cands[i].maskType;
        cand.block_mi.motion_mode = SIMPLE_TRANSLATION;
        cand.drl_index = (uint8_t)cands[i].drl;
        cand.skip_mode_allowed = false;
        cb.cand = &cand;
        compRates[i] = get_compound_mode_rate(&g_pcs, &ctx, &cand, (BlockSize)bsize);
        costs[i] = svt_aom_inter_fast_cost(&g_pcs, &ctx, &cb, lambda, cands[i].lumaDist);
        lumaRates[i] = (uint32_t)cb.fast_luma_rate;
        chromaRates[i] = (uint32_t)cb.fast_chroma_rate;
    }
    printf("cmp %d %llu %d %d %d %d %d %d %d %d %d %d %d %d", caseIdx, (unsigned long long)lambda,
           above, left, kP212States[above][0], kP212States[above][1], kP212States[above][2],
           kP212States[above][3], kP212States[above][4], kP212States[left][0],
           kP212States[left][1], kP212States[left][2], kP212States[left][3],
           kP212States[left][4]);
    for (i = 0; i < 8; ++i) printf(" %d", nrc[i]);
    printf(" %d %d %d", enableMasked, enableJnt, bsize);
    for (i = 0; i < 3; ++i) printf(" %d %d", modeCtx[i], refMvCnt[i]);
    for (i = 0; i < 3; ++i)
        for (k = 0; k < 4; ++k) printf(" %d", weights[i][k]);
    printf(" %d", nc);
    for (i = 0; i < nc; ++i)
        printf(" %d %d %d %d %d %d %d %d %d %d %d %d %d %d %llu", cands[i].mode, cands[i].rf0,
               cands[i].rf1, cands[i].mv0, cands[i].mv1, cands[i].pred0, cands[i].pred1,
               cands[i].drl, cands[i].cgi, cands[i].ci, cands[i].ctype, cands[i].wedgeIdx,
               cands[i].maskType, cands[i].wedgeSign, (unsigned long long)cands[i].lumaDist);
    for (i = 0; i < nc; ++i)
        printf(" %llu %u %u %u", (unsigned long long)costs[i], lumaRates[i], chromaRates[i],
               compRates[i]);
    printf("\n");
}

static void emit_inter_refs_compound(void) {
    // Neighbor state table (see the section comment): avail, second, group,
    // idx, rf0 for the above and left neighbours.
    static const int nrcFixtures[3][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 1, 0, 0, 0, 0, 0, 0},
        {0, 2, 0, 0, 0, 0, 0, 0},
    };
    int c = 0, s, n;
    p212_init_tables(1, 0);
    for (s = 0; s < 4; ++s)
        for (n = 0; n < 3; ++n) refs_emit(c++, s, (s + 1) & 3, nrcFixtures[n]);

    // The artifact-C inter2 candidate matrix (state x candidates): states 0
    // (TL leaf, no neighbours) and 3 (above+left compound), with the context
    // fixtures below. lumaDist fixtures are the only non-compiled input.
    static const int weights0[3][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    static const int refMvCnt0[3] = {0, 0, 0};
    static const int modeCtx0[3] = {0, 0, 0};
    static const int weights3[3][4] = {{692, 688, 300, 0}, {688, 0, 0, 0}, {692, 688, 300, 0}};
    static const int refMvCnt3[3] = {2, 1, 3};
    static const int modeCtx3[3] = {51, 60, 84};
    static const struct P212Cand cands[15] = {
        // compound LAST+BWDREF (bidir), the inter modes x compound type.
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 100000ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x00080008 /*(8,8)*/, 0xFFF8FFF8 /*(-8,-8)*/, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 90000ULL},
        {NEW_NEWMV, LAST_FRAME, BWDREF_FRAME, 0xFFF0FFF0 /*(-16,-16)*/, 0x000F000F /*(15,15)*/, 0, 0, 1, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 80000ULL},
        {NEAREST_NEWMV, LAST_FRAME, BWDREF_FRAME, 0, 0x0004FFF4 /*(-12,4)*/, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 70000ULL},
        {NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x0004FFF4 /*(-12,4)*/, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 65000ULL},
        {NEAR_NEWMV, LAST_FRAME, BWDREF_FRAME, 0x00040004 /*(4,4)*/, 0xFFFA0006 /*(6,-6)*/, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 60000ULL},
        {NEW_NEARMV, LAST_FRAME, BWDREF_FRAME, 0xFFFA0006 /*(6,-6)*/, 0x00040004 /*(4,4)*/, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 55000ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 1, 1, COMPOUND_WEDGE, 7, 0, 0, 500000ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 1, 1, COMPOUND_DIFFWTD, 0, 1, 0, 450000ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 1, 1, COMPOUND_WEDGE, 15, 1, 0, 400000ULL},
        {NEAR_NEARMV, LAST_FRAME, BWDREF_FRAME, 0x00020002 /*(2,2)*/, 0xFFFEFFFE /*(-2,-2)*/, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 95000ULL},
        // single-ref LAST and BWDREF.
        {NEARESTMV, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 120000ULL},
        {NEWMV, LAST_FRAME, NONE_FRAME, 0xFFF6000A /*(10,-10)*/, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 110000ULL},
        {NEARESTMV, BWDREF_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 130000ULL},
        {NEWMV, BWDREF_FRAME, NONE_FRAME, 0x0006FFF2 /*(-14,6)*/, 0, 0, 0, 1, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 100000ULL},
    };
    cmp_emit(c++, 33847ULL, 0, 0, nrcFixtures[0], 1, 0, BLOCK_32X32, modeCtx0, refMvCnt0, weights0,
             cands, 15);
    cmp_emit(c++, 33847ULL, 3, 3, nrcFixtures[1], 1, 0, BLOCK_32X32, modeCtx3, refMvCnt3, weights3,
             cands, 15);
    // masked compound disabled: comp_group_idx is not written; group-0 only.
    cmp_emit(c++, 33847ULL, 0, 0, nrcFixtures[0], 0, 0, BLOCK_32X32, modeCtx0, refMvCnt0, weights0,
             cands, 15);
    // 8x8 compound (min(w,h) >= 8 boundary of the reference-mode bits).
    cmp_emit(c++, 33847ULL, 0, 0, nrcFixtures[0], 1, 0, BLOCK_8X8, modeCtx0, refMvCnt0, weights0,
             cands, 15);

    // P2-12b artifact-C frame-2 cell (64x64, multi-ref + compound): the seven
    // candidates measured on the port driver's trace for the average fixture
    // (hybrid row as dtrace case 0: candidate list + lumaFastDist from the
    // driver; costs/rates are compiled-SVT). Chosen index 2 =
    // NEAREST_NEARESTMV compound AVERAGE on LAST+BWDREF at MV (0,0)/(0,0).
    // At BLOCK_64X64 the masked compound is DIFFWTD only (wedge stops at
    // 32x32); the DIFFWTD candidates (cases 3/5) were picked by the l17
    // pickInterinterMask in the driver and are fast-costed here.
    static const struct P212Cand candsC[7] = {
        {NEARESTMV, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 3711680ULL},
        {NEARESTMV, BWDREF_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 3720592ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 0ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 1, 1, COMPOUND_DIFFWTD, 0, 0, 0, 348496ULL},
        {NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x00060008 /*(8,6)*/, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 318656ULL},
        {NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x00060008 /*(8,6)*/, 0, 0, 0, 0, 1, 1, COMPOUND_DIFFWTD, 0, 0, 0, 530288ULL},
        {NEWMV, LAST_FRAME, NONE_FRAME, 0x00060008 /*(8,6)*/, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 3024288ULL},
    };
    cmp_emit(c++, 33847ULL, 0, 0, nrcFixtures[0], 1, 0, BLOCK_64X64, modeCtx0, refMvCnt0, weights0,
             candsC, 7);
}

// ===========================================================================
// Section 16 (P2-12c): uni-directional comp-ref defaults.
// ---------------------------------------------------------------------------
// Reference: definitions.h:1396-1410 (UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES
// + 1 = 4) and cabac_context_model.c:453-457 (default_uni_comp_ref_cdf
// [3][3][3], the verbatim extract at the end of svt_rdo_gen.c). Rows:
//   uni_dflt_cdf  <ctx> <9 values>   default CDF rows (3 columns x 3 slots)
//   uni_crt_dflt  <i> <3 values>     default comp_ref_type CDF rows
//   uni_dflt_rate <ctx> <6 values>   svt_aom_get_syntax_rate_from_cdf on the
//                                    default uni CDF rows (3 columns x 2)
//   uni_crt_rate  <i> <2 values>     same on the default comp_ref_type rows
//   uni_refbits   <case> <above> <left> <rt> <bits>
//                                    estimate_ref_frame_type_bits for the
//                                    four explicit uni-dir pairs (ref types
//                                    20..23 = TOTAL_REFS_PER_FRAME 8 +
//                                    FWD_REFS*BWD_REFS 12 + uni_idx 0..3:
//                                    LAST_LAST2, LAST_LAST3, LAST_GOLDEN,
//                                    BWDREF_ALTREF) under the default-rate
//                                    tables at the four neighbor-state pairs
//                                    of Section 11.
// ===========================================================================
static MdRateEstimationContext g_me_uni_dflt;

static void emit_uni_comp_ref_defaults(void) {
    static const int pairs[4][2] = {{2, 3}, {8, 6}, {12, 15}, {17, 14}};
    int i, j, p, rt, ci;
    memset(&g_me_uni_dflt, 0, sizeof(g_me_uni_dflt));
    for (i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i)
        svt_aom_get_syntax_rate_from_cdf(
            g_me_uni_dflt.comp_ref_type_fac_bits[i], default_comp_ref_type_cdf[i], NULL);
    for (i = 0; i < UNI_COMP_REF_CONTEXTS; ++i)
        for (j = 0; j < UNIDIR_COMP_REFS - 1; ++j)
            svt_aom_get_syntax_rate_from_cdf(
                g_me_uni_dflt.uni_comp_ref_fac_bits[i][j], default_uni_comp_ref_cdf[i][j], NULL);
    for (i = 0; i < UNI_COMP_REF_CONTEXTS; ++i) {
        printf("uni_dflt_cdf %d", i);
        for (j = 0; j < UNIDIR_COMP_REFS - 1; ++j) {
            int k;
            for (k = 0; k < CDF_SIZE(2); ++k) printf(" %d", (int)default_uni_comp_ref_cdf[i][j][k]);
        }
        printf("\n");
    }
    for (i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i) {
        int k;
        printf("uni_crt_dflt %d", i);
        for (k = 0; k < CDF_SIZE(2); ++k) printf(" %d", (int)default_comp_ref_type_cdf[i][k]);
        printf("\n");
    }
    for (i = 0; i < UNI_COMP_REF_CONTEXTS; ++i) {
        printf("uni_dflt_rate %d", i);
        for (j = 0; j < UNIDIR_COMP_REFS - 1; ++j)
            printf(" %d %d",
                   g_me_uni_dflt.uni_comp_ref_fac_bits[i][j][0],
                   g_me_uni_dflt.uni_comp_ref_fac_bits[i][j][1]);
        printf("\n");
    }
    for (i = 0; i < COMP_REF_TYPE_CONTEXTS; ++i)
        printf("uni_crt_rate %d %d %d\n", i, g_me_uni_dflt.comp_ref_type_fac_bits[i][0],
               g_me_uni_dflt.comp_ref_type_fac_bits[i][1]);
    ci = 0;
    for (p = 0; p < 4; ++p) {
        for (rt = 20; rt <= 23; ++rt) {
            ModeDecisionContext ctx;
            BlkStruct blk;
            BlockGeom geom;
            uint64_t bits;
            memset(&ctx, 0, sizeof(ctx));
            memset(&blk, 0, sizeof(blk));
            memset(&geom, 0, sizeof(geom));
            ic_build_xd(pairs[p][0], pairs[p][1]);
            blk.av1xd = &g_icXd;
            ctx.blk_ptr = &blk;
            ctx.blk_geom = &geom;
            ctx.md_rate_est_ctx = &g_me_uni_dflt;
            bits = estimate_ref_frame_type_bits(&ctx, &blk, (uint8_t)rt, true);
            printf("uni_refbits %d %d %d %d %llu\n", ci++, pairs[p][0], pairs[p][1], rt,
                   (unsigned long long)bits);
        }
    }
}

// ===========================================================================
// Section 17 (P2-12d): the artifact-C2 masked-compound decision row.
// ---------------------------------------------------------------------------
// The C2 frame-2 cell (64x64, multi-ref + compound over the DIFFWTD_38-blend
// source) as a hybrid cmp row, same construction as cmp 16: the seven
// candidates + lumaFastDist are measured on the port driver's trace; the
// fast costs / rates are compiled-SVT. The masked group-1 candidate 3
// (NEAREST_NEARESTMV LAST+BWDREF at MV (0,0)/(0,0), comp_group_idx 1,
// COMPOUND_DIFFWTD, mask_type 0) predicts the source exactly (lumaDist 0) and
// wins (fast cost 379919); the average candidate 2 has lumaDist 348496. The
// ME candidates' MVs are the ones the driver's search finds on this source
// ((0,4)) and are echoed here. Emitted AFTER Section 16 so the P2-12c
// expected_rdo prefix stays byte-identical and this row is a pure append.
// ===========================================================================
static void emit_inter_masked_compound(void) {
    static const int nrc0[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    static const int weights0[3][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    static const int refMvCnt0[3] = {0, 0, 0};
    static const int modeCtx0[3] = {0, 0, 0};
    static const struct P212Cand candsC2[7] = {
        {NEARESTMV, LAST_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 1834576ULL},
        {NEARESTMV, BWDREF_FRAME, NONE_FRAME, 0, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 6279360ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 348496ULL},
        {NEAREST_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0, 0, 0, 0, 0, 1, 1, COMPOUND_DIFFWTD, 0, 0, 0, 0ULL},
        {NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x00040000 /*(0,4)*/, 0, 0, 0, 0, 0, 1, COMPOUND_AVERAGE, 0, 0, 0, 654976ULL},
        {NEW_NEARESTMV, LAST_FRAME, BWDREF_FRAME, 0x00040000 /*(0,4)*/, 0, 0, 0, 0, 1, 1, COMPOUND_DIFFWTD, 0, 0, 0, 249680ULL},
        {NEWMV, LAST_FRAME, NONE_FRAME, 0x00040000 /*(0,4)*/, 0, 0, 0, 0, 0, 0, COMPOUND_AVERAGE, 0, 0, 0, 1532800ULL},
    };
    p212_init_tables(1, 0);
    cmp_emit(17, 33847ULL, 0, 0, nrc0, 1, 0, BLOCK_64X64, modeCtx0, refMvCnt0, weights0, candsC2, 7);
}

// ===========================================================================
// Section 18 (P2-12c2): the DIFFWTD mask_type selection oracle
// (pick_interinter_seg, the DIFFWTD arm of pick_interinter_mask).
// ---------------------------------------------------------------------------
// Reference: enc_inter_prediction.c:540-584 (pick_interinter_seg) over the
// reference 8-bit/highbd mask builders (inter_prediction.c:71-169), the wedge
// residual SSE (:2468-2477) and model_rd_with_curvfit (:316-361, already
// extracted for P2-8). The fixture is closed-form and identical in
// src/l17_inter/tests/test_p2_12c_mask_golden.cpp: p0/p1 with a spread of
// pixel differences, masks built from them, and residual1 targeted at the
// normal (inv = 0) or inverse (inv = 1) mask prediction plus a small noise so
// both mask types are exercised and the intended type wins on SSE / RD. The
// WEDGE arm (pick_wedge) is not extracted; the rows cover DIFFWTD mask_type
// selection at 64x64 / 32x32 / 8x8 / 16x16 / 32x8 with use_rate 0 and 1.
// Row: pi_seg <case> <bsize> <bw> <bh> <useRate> <quantizer> <fullLambda>
//      <inv> <sumP0> <sumP1> <sumRes1> <sumDiff10> <maskType>
// The four sums are echoed fixture checksums (the l17 replay recomputes the
// same fixture and compares them before the mask_type output).
// ===========================================================================
struct PiSegCase {
    int bsize, useRate, quantizer, fullLambda, inv;
};
static const struct PiSegCase kPiSegCases[10] = {
    {BLOCK_64X64, 1, 120, 400000, 0},
    {BLOCK_64X64, 1, 120, 400000, 1},
    {BLOCK_64X64, 0, 120, 400000, 1},
    {BLOCK_32X32, 1, 80, 100000, 0},
    {BLOCK_32X32, 1, 80, 100000, 1},
    {BLOCK_32X32, 0, 80, 100000, 0},
    {BLOCK_8X8, 1, 40, 50000, 1},
    {BLOCK_8X8, 0, 40, 50000, 0},
    {BLOCK_16X16, 1, 200, 80000, 1},
    {BLOCK_32X8, 1, 60, 60000, 0},
};

static void piSegFixture(int c, int bsize, int inv, uint8_t* p0, uint8_t* p1, int16_t* res1,
                         int16_t* diff10, long long* sumP0, long long* sumP1, long long* sumRes1,
                         long long* sumDiff10) {
    const int bw = block_size_wide[bsize];
    const int bh = block_size_high[bsize];
    const int n = bw * bh;
    long long s0 = 0, s1 = 0, sr = 0, sd = 0;
    int i;
    for (i = 0; i < n; ++i) {
        int p0v = (i * 7 + c * 13 + 3) & 255;
        int dd = ((i * 5 + c * 11) % 241) - 120;
        int p1v = p0v + dd;
        int diff, m, target, noise;
        if (p1v < 0) p1v = 0;
        if (p1v > 255) p1v = 255;
        p0[i] = (uint8_t)p0v;
        p1[i] = (uint8_t)p1v;
        diff = p0v - p1v;
        if (diff < 0) diff = -diff;
        m = 38 + diff / DIFF_FACTOR;
        if (m > AOM_BLEND_A64_MAX_ALPHA) m = AOM_BLEND_A64_MAX_ALPHA;
        target = inv ? (((AOM_BLEND_A64_MAX_ALPHA - m) * p0v + m * p1v + 32) >> 6)
                     : ((m * p0v + (AOM_BLEND_A64_MAX_ALPHA - m) * p1v + 32) >> 6);
        noise = ((i * 3 + c * 5) % 5) - 2;
        res1[i] = (int16_t)(target - p1v + noise);
        diff10[i] = (int16_t)(p1v - p0v);
        s0 += p0[i];
        s1 += p1[i];
        sr += res1[i];
        sd += diff10[i];
    }
    *sumP0 = s0;
    *sumP1 = s1;
    *sumRes1 = sr;
    *sumDiff10 = sd;
}

static void emit_inter_mask_pick(void) {
    static EncodeContext enc;
    int c;
    memset(&enc, 0, sizeof(enc));
    g_ppcs.scs = &g_scs;
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_scs.enc_ctx = &enc;
    g_ppcs.frm_hdr.quantization_params.base_q_idx = 0;
    for (c = 0; c < 10; ++c) {
        const struct PiSegCase* k = &kPiSegCases[c];
        uint8_t p0[4096], p1[4096];
        int16_t res1[4096], diff10[4096];
        long long s0 = 0, s1 = 0, sr = 0, sd = 0;
        ModeDecisionContext ctx;
        InterInterCompoundData comp;
        const int bw = block_size_wide[k->bsize];
        const int bh = block_size_high[k->bsize];
        piSegFixture(c, k->bsize, k->inv, p0, p1, res1, diff10, &s0, &s1, &sr, &sd);
        enc.deq_8bit.y_dequant_qtx[0][1] = (int16_t)k->quantizer;
        enc.deq_bd.y_dequant_qtx[0][1] = (int16_t)k->quantizer;
        memset(&ctx, 0, sizeof(ctx));
        ctx.hbd_md = 0;
        ctx.full_lambda_md[0] = (uint32_t)k->fullLambda;
        ctx.full_lambda_md[1] = (uint32_t)k->fullLambda;
        ctx.inter_comp_ctrls.use_rate = (uint8_t)k->useRate;
        memset(&comp, 0, sizeof(comp));
        comp.type = COMPOUND_DIFFWTD;
        pick_interinter_seg(&g_pcs, &ctx, &comp, (BlockSize)k->bsize, p0, p1, res1, diff10);
        printf("pi_seg %d %d %d %d %d %d %d %d %lld %lld %lld %lld %d\n", c, k->bsize, bw, bh,
               k->useRate, k->quantizer, k->fullLambda, k->inv, s0, s1, sr, sd,
               (int)comp.mask_type);
    }
}

// ===========================================================================
// Section 19 (P3-10): full-RD inter decision pins (dtrace9).
// ---------------------------------------------------------------------------
// The switched inter driver (src/l6_pipeline/inter_decision.cpp runStage0)
// runs MDS1..MDS3 fullLoopCore with the real l3/l16 leaves, TXS and
// productFullModeDecision. The compiled-SVT G2 extract has no full_loop_core /
// product_full_mode_decision, so these rows are MEASURED PINS: the 29 rows
// below (artifact cells A/B/D/D2/E/E2/F1/F2 by leaf) were measured on the port
// driver and are replayed against it by src/l6_pipeline/tests/p3_10_dtrace9.h
// (DT9_CHECK) inside the P2-10/11/13/14/15 driver tests. Layout:
//   dtrace9 case tag leaf nc lambda chosen fastChosen fullCost totalRate
//           fullDist skip txDepth txTypeY txTypeUv hasCoeff cntNz
//           reconY reconU reconV (16-hex FNV-1a 62-bit digests)
//           eobY[16] eobU[4] eobV[4] qdcY[16] qdcU[4] qdcV[4]
//           candFullCost[nc] candFastCost[nc]
// Cases: 0 A; 1-4 B; 5-8 D; 9-12 D2; 13-16 E; 17-20 E2; 21-24 F1; 25-28 F2.
// The C/C2 compound cells (l19 drivers) are pinned by the cmp 16/17 rows and
// the artifact tests.
static void emit_p3_10_dtrace9(void) {
    static const char* const rows[] = {
        "dtrace9 0 A 0 2 33847 1 1 96060958 54982 722080 0 0 0 0 1 466 33a7bc95f4c90cea 12995bab9afe0440 1d3754c804d81a75 466 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 56 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 396358941 96060958 1996164758 88464611",
        "dtrace9 1 B 0 2 33847 1 1 3853615 9376 25264 1 0 0 0 0 0 2b9aeb8f67fc5f9b 2e5c5bd5c89b618f 3dcc6dc9a9796da4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 12956003 3853615 15154838 2516230",
        "dtrace9 2 B 1 1 33847 0 0 4633906 3273 34512 1 0 0 0 0 0 1e385727ccd4c9e0 009f2ae6f7d221d7 0d115c83ed4bc395 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 4633906 3067144",
        "dtrace9 3 B 2 2 33847 1 1 26112312 47311 179568 0 0 0 0 1 136 11eb8a1d0921b654 01fcb5dfe564777e 0d094a581758f284 136 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 3 0 0 0 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 28968883 26112312 38616328 24031802",
        "dtrace9 4 B 3 2 33847 1 1 59185840 49919 436608 0 1 0 0 1 58 3ea422a942abf22d 27e56ff7717a31af 30d505fed84a386c 22 36 0 0 0 0 0 0 0 0 0 0 0 0 0 0 4 0 0 0 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 65705480 59185840 105597429 62173838",
        "dtrace9 5 D 0 2 33847 1 1 3853615 9376 25264 1 0 0 0 0 0 2b9aeb8f67fc5f9b 2e5c5bd5c89b618f 3dcc6dc9a9796da4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 12956003 3853615 15154838 2516230",
        "dtrace9 6 D 1 2 33847 0 0 4645474 3448 34512 1 0 0 0 0 0 1e385727ccd4c9e0 009f2ae6f7d221d7 0d115c83ed4bc395 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 4645474 4709665 3078713 3142903",
        "dtrace9 7 D 2 4 33847 3 3 26405214 55893 177424 0 1 0 0 1 44 1115deff0228be5e 0fe9a122a51947e1 275a280d7dda8514 21 22 1 0 0 0 0 0 0 0 0 0 0 0 0 0 11 0 0 0 22 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 94953764 95017954 108332090 26405214 401676857 401741047 295148964 25855081",
        "dtrace9 8 D 3 4 33847 3 3 69198586 105529 486112 0 1 0 0 1 59 36ca8704139c1223 15dbcd1b6b1e8974 2ef064b68e9826c0 22 36 0 1 0 0 0 0 0 0 0 0 0 0 0 0 36 0 0 0 36 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 234139592 219614428 264450251 69198586 1118973734 1005416932 810519483 85308029",
        "dtrace9 9 D2 0 2 33847 1 1 25461702 142615 125264 0 1 0 0 1 77 0aa33fe35b7af9c7 346b6e25eb5b38b7 31c753bd4681eaca 2 1 38 36 0 0 0 0 0 0 0 0 0 0 0 0 53 0 0 0 53 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 34292733 25461702 121120406 52790078",
        "dtrace9 10 D2 1 6 33847 4 4 6038592 9961 42032 1 0 0 0 0 0 0284e0386f6fc49c 2099cf2922419cc6 321142f7b1b7c5af 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 81367498 88333586 81475650 14889724 6038592 14280266 384368482 387565538 384476633 15148776 2956310 14439208",
        "dtrace9 11 D2 2 6 33847 1 1 1622028 4895 10144 1 0 0 0 0 0 003f5dc870eefe72 103e68c2bc481d4e 1c94d06b97498730 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 3125131 1622028 3233283 3177130 3496169 3193162 2619234 1161186 2727385 2785921 3049663 2797856",
        "dtrace9 12 D2 3 6 33847 5 5 28000829 165782 133136 0 1 0 0 1 74 330276ab48ae70cf 2fb06995fa065ad5 11634472670de550 36 38 0 0 0 0 0 0 0 0 0 0 0 0 0 0 53 0 0 0 38 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 52032590 59155294 33172625 37534373 40780417 28000829 591152207 509568208 285096647 134945086 131010606 82696052",
        "dtrace9 13 E 0 3 33847 2 2 399226140 73597 3080944 0 1 0 0 1 110 135cf6a6b75493dd 2b6378ce531612a7 3f6902a73dcae3a0 31 49 30 0 0 0 0 0 0 0 0 0 0 0 0 0 2 0 0 0 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 826158570 399527458 399226140 6044343958 394030021 393728703",
        "dtrace9 14 E 1 2 33847 0 0 655998313 3026 5123424 1 0 0 0 0 0 35a4ded12d9920bd 07fb592aa24f24b1 1fd767cf992ef93a 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 655998313 656120810 646405439 646527936",
        "dtrace9 15 E 2 2 33847 0 0 492854633 3026 3848864 1 0 0 0 0 0 15bf04ebba02248c 326cada1b5cad9da 19a6956e218be22d 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 492854633 492977130 480755007 480877504",
        "dtrace9 16 E 3 2 33847 0 0 353333054 3188 2758768 1 0 0 0 0 0 0b8d6664a35beb07 17c3c896ecc00ef5 15c7010e04379016 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 353333054 353437901 338867989 338972835",
        "dtrace9 17 E2 0 3 33847 2 2 224202690 215650 1640208 0 1 0 0 1 263 08f78ebf52cf7526 2500ad66102f642c 2067ed603a408856 74 62 74 53 0 0 0 0 0 0 0 0 0 0 0 0 52 0 0 0 35 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 564717157 380748563 224202690 3497508502 1546806813 214715071",
        "dtrace9 18 E2 1 3 33847 2 2 362496398 238706 2708720 0 1 0 0 1 243 1a321ddf4d9702a2 3907f70a990d1f9c 15d670daa1d3725b 53 63 74 53 0 0 0 0 0 0 0 0 0 0 0 0 35 0 0 0 43 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 766309055 603964022 362496398 6562403647 1919391046 329956288",
        "dtrace9 19 E2 2 3 33847 2 2 234494541 241621 1707200 0 1 0 0 1 300 01c22fd5ed0c5976 2152e812cf954efa 067f721170bd1308 99 98 43 60 0 0 0 0 0 0 0 0 0 0 0 0 49 0 0 0 49 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 484402387 347276727 234494541 4899046719 1458187109 230435776",
        "dtrace9 20 E2 3 3 33847 2 2 191234175 206204 1387520 0 1 0 0 1 286 0fe4c3456cf8633e 0b95027b88fec718 0e1f8b0d572388a5 72 86 84 44 0 0 0 0 0 0 0 0 0 0 0 0 72 0 0 0 53 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 492492133 362399236 191234175 3512303381 1008386951 171608227",
        "dtrace9 21 F1 0 2 33847 1 1 2637365 10867 14992 1 0 0 0 0 0 0b791fa5b547ddc9 2d61ef66d0343fdd 0fdc7974877a09f8 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 12963209 2637365 15162044 1578508",
        "dtrace9 22 F1 1 1 33847 0 0 2750743 3412 19728 1 0 0 0 0 0 315dbdf25dad99bd 05ef2f078e6874c0 133d24435d3ccef1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 2750743 1448173",
        "dtrace9 23 F1 2 2 33847 1 1 26154269 47450 179824 0 0 0 0 1 136 1e37b066381b1c8b 3eba3a129d236626 035b591b6325b0cd 136 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 3 0 0 0 3 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 29055418 26154269 38702863 24077855",
        "dtrace9 24 F1 3 2 33847 1 1 58922645 50058 434480 0 1 0 0 1 58 1944ce1a3212c8e3 19caf6ff82c71b9d 2d0c0357debb385f 22 36 0 0 0 0 0 0 0 0 0 0 0 0 0 0 4 0 0 0 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 64845967 58922645 105159363 62121587",
        "dtrace9 25 F2 0 4 33847 3 3 4711286 26811 22960 0 0 0 0 1 1 33401d63c1a92849 0ab20beeb86a499e 052acc0abe316d53 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 20909881 5696582 16997584 4711286 99606037 4438930 101536545 2527390",
        "dtrace9 26 F2 1 2 33847 1 1 20241195 146702 82368 0 1 0 0 1 66 32d75f078e498a96 19c2a9786e70edd4 39c9151590c889dd 3 6 36 21 0 0 0 0 0 0 0 0 0 0 0 0 21 0 0 0 21 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 22808864 20241195 102245510 101195302",
        "dtrace9 27 F2 2 2 33847 1 0 27067778 157585 130080 0 0 0 0 1 136 200637404ef2d581 03f304b0ce47e300 28fc2deea065ff3e 136 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 36 0 0 0 36 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 38284673 27067778 93273222 123350874",
        "dtrace9 28 F2 3 2 33847 1 0 44880122 201373 246624 0 1 0 0 1 74 33514fecbaca1b36 12ce701141c332fd 269b4eaa408128b4 36 36 1 1 0 0 0 0 0 0 0 0 0 0 0 0 36 0 0 0 36 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 91148675 44880122 254095732 324089713"
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) printf("%s\n", rows[i]);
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
    emit_inter_cost();                  // P2-7b: appended at the end
    emit_model_rd_curvfit();            // P2-8: appended at the end
    emit_model_rd_sb();                 // P2-9: appended at the end
    emit_inter_decision();              // P2-10: appended at the end
    emit_inter_grid_decision();         // P2-11: appended at the end
    emit_inter_refs_compound();         // P2-12a: appended at the end
    emit_uni_comp_ref_defaults();       // P2-12c: appended at the end
    emit_inter_masked_compound();       // P2-12d: appended at the end
    emit_inter_mask_pick();             // P2-12c2: appended at the end
    emit_inter_grid_obmc_decision();    // P2-13a: appended at the end
    emit_inter_grid_warped_decision();  // P2-13b: appended after the OBMC rows
    emit_inter_grid_gm_decision();      // P2-14a: appended after the warped rows
    emit_inter_grid_gm_rot_decision();  // P2-14b: appended after the GM rows
    emit_inter_grid_ifs_decision();     // P2-15a: appended after the GM-ROT rows
    emit_inter_grid_ii_decision();      // P2-15b: appended after the IFS rows
    emit_p3_10_dtrace9();                // P3-10: appended after the II rows
    return 0;
}
