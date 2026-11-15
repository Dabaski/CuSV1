// main_mdcore.c - the G3 independent-oracle golden driver for the l6
// md_core pure surface. Includes svt_mdcore_gen.c (single TU) so the
// EXPECTED VALUES come from the COMPILED SVT C, never from the port.
//
// Same discipline as main_rc.c: deterministic drive - fixed interesting-
// value arrays plus one fixed LCG. Every case prints ONE line: a function
// token, its inputs, and the values the compiled SVT C wrote/returned.
// The committed expected_mdcore.txt is the verbatim stdout of this program
// (UTF-8, LF); the port test src/l6_pipeline/tests/test_md_core_golden.cpp
// replays the same inputs against the port and compares line by line.
//
// Shared-input fillers: the MdRateEstimationContext partition tables are
// filled by a closed-form formula (svtd_me_v below) that the port test
// replicates exactly - the tables are INPUTS, not expected values.
//
// Named parks (see the commit message): copy_recon_md / copy_recon_light_pd1
// (the neighbour-array write chain); update_intra_chroma_mode's live arm
// (the tx-type + fast-rate chain; the stub records the call and the
// md_stage_3 cases drive ind_uv_last_mds = 0); the full_loop wall (stubbed,
// call count recorded); the real sizeof(MacroBlockD) for the blind-copy
// window (driven as the SVTD_MBD_BYTES window on both sides).
#include <stdio.h>

#include "svt_mdcore_gen.c"

static uint64_t svtd_lcg_state = 0x5eedc0ffee123456ULL;

static uint64_t svtd_next(void) {
    svtd_lcg_state =
        svtd_lcg_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return svtd_lcg_state >> 11;  // 53 random bits
}

static int svtd_int(int lo, int hi) {
    return lo + (int)(svtd_next() % (uint64_t)(hi - lo + 1));
}

static uint32_t svtd_u32(void) { return (uint32_t)(svtd_next() >> 8); }

// Shared with the port test: the me-table closed-form filler.
static int32_t svtd_me_v(int variant, int i, int j) {
    return (int32_t)(((i * 7 + j * 13 + variant * 101) % 4096) + 1);
}

// The wall-call counters (see the stub definitions at the file end).
static uint64_t svtd_fl_calls = 0;
static uint64_t svtd_fl_pd0_calls = 0;
static uint64_t svtd_fl_lpd1_calls = 0;
static uint64_t svtd_ucm_calls = 0;

// ---------------------------------------------------------------------------
// Case envs
// ---------------------------------------------------------------------------
static PictureParentControlSet svtd_ppcs;
static PictureControlSet svtd_pcs;
static SequenceControlSet svtd_scs;
static EncDecPtrWin svtd_encdec;
static struct SvtdAv1Cm svtd_cm;
static MdRateEstimationContext svtd_me;
// The NA pool: array_id 0..15 x slot 0..7 x tile 0..3 - index =
// (array_id * 32) + (slot * 4) + tile. Shared with the port test.
static NeighborArrayUnit svtd_na_pool[16 * SVTD_NA_SLOTS * SVTD_TILES];
#define SVTD_NA_ARRAYS 16

static void svtd_reset_pcs(void) {
    int a, s, t;
    memset(&svtd_pcs, 0, sizeof(svtd_pcs));
    svtd_pcs.ppcs = &svtd_ppcs;
    svtd_pcs.scs = &svtd_scs;
    svtd_pcs.slice_type = (uint8_t)((svtd_next() % 2) ? I_SLICE : B_SLICE);
    // The 16 NA arrays in pool-array-id order (the port test mirrors this
    // mapping); each is a contiguous [SVTD_NA_SLOTS][SVTD_TILES] block.
    NeighborArrayUnit** bases[SVTD_NA_ARRAYS];
    {
        int id = 0;
        bases[id++] = &svtd_pcs.mdleaf_partition_na[0][0];
        bases[id++] = &svtd_pcs.md_luma_recon_na[0][0];
        bases[id++] = &svtd_pcs.md_tx_depth_1_luma_recon_na[0][0];
        bases[id++] = &svtd_pcs.md_tx_depth_2_luma_recon_na[0][0];
        bases[id++] = &svtd_pcs.md_cb_recon_na[0][0];
        bases[id++] = &svtd_pcs.md_cr_recon_na[0][0];
        bases[id++] = &svtd_pcs.md_luma_recon_na_16bit[0][0];
        bases[id++] = &svtd_pcs.md_tx_depth_1_luma_recon_na_16bit[0][0];
        bases[id++] = &svtd_pcs.md_tx_depth_2_luma_recon_na_16bit[0][0];
        bases[id++] = &svtd_pcs.md_cb_recon_na_16bit[0][0];
        bases[id++] = &svtd_pcs.md_cr_recon_na_16bit[0][0];
        bases[id++] = &svtd_pcs.md_y_dcs_na[0][0];
        bases[id++] = &svtd_pcs.md_tx_depth_1_luma_dc_sign_level_coeff_na[0][0];
        bases[id++] = &svtd_pcs.md_cb_dc_sign_level_coeff_na[0][0];
        bases[id++] = &svtd_pcs.md_cr_dc_sign_level_coeff_na[0][0];
        bases[id++] = &svtd_pcs.md_txfm_context_array[0][0];
    }
    for (a = 0; a < SVTD_NA_ARRAYS; ++a) {
        NeighborArrayUnit** base = bases[a];
        for (s = 0; s < SVTD_NA_SLOTS; ++s)
            for (t = 0; t < SVTD_TILES; ++t)
                base[s * SVTD_TILES + t] = &svtd_na_pool[a * 32 + s * 4 + t];
    }
}

static void svtd_fill_me(int variant) {
    int c, p;
    for (c = 0; c < PARTITION_CONTEXTS; ++c)
        for (p = 0; p < EXT_PARTITION_TYPES; ++p)
            svtd_me.partition_fac_bits[c][p] = svtd_me_v(variant, c, p);
    for (c = 0; c < PARTITION_CONTEXTS; ++c) {
        svtd_me.partition_vert_alike_fac_bits[c][0] = svtd_me_v(variant, c, 1);
        svtd_me.partition_vert_alike_fac_bits[c][1] = svtd_me_v(variant, c, 2);
        svtd_me.partition_horz_alike_fac_bits[c][0] = svtd_me_v(variant, c, 3);
        svtd_me.partition_horz_alike_fac_bits[c][1] = svtd_me_v(variant, c, 4);
        svtd_me.partition_vert_alike_128x128_fac_bits[c][0] = svtd_me_v(variant, c, 5);
        svtd_me.partition_vert_alike_128x128_fac_bits[c][1] = svtd_me_v(variant, c, 6);
        svtd_me.partition_horz_alike_128x128_fac_bits[c][0] = svtd_me_v(variant, c, 7);
        svtd_me.partition_horz_alike_128x128_fac_bits[c][1] = svtd_me_v(variant, c, 8);
    }
}

static void svtd_print_bytes(const uint8_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) printf(" %02x", p[i]);
}

static void svtd_print_words16(const uint16_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) printf(" %u", (unsigned)p[i]);
}

static void svtd_print_bytes8(const uint8_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) printf(" %u", (unsigned)p[i]);
}

// The block geometry set the block-window drives use (8x8..64x64 square
// blocks; bwidth_uv = bwidth/2, sq_size = bwidth).
static void svtd_set_geom(BlockGeom* g, int sel) {
    static const int w[4] = {8, 16, 32, 64};
    g->bsize = (BlockSize)(BLOCK_8X8 + sel * 2);
    g->bwidth = (uint32_t)w[sel];
    g->bheight = (uint32_t)w[sel];
    g->bwidth_uv = (uint32_t)(w[sel] / 2);
    g->bheight_uv = (uint32_t)(w[sel] / 2);
    g->sq_size = (uint32_t)w[sel];
}

int main(void) {
    svtd_ppcs.scs = &svtd_scs;
    svtd_scs.static_config.qp = 50;
    // ---- prc: svt_aom_partition_rate_cost (rd_cost.c:1822) ----
    {
        static const BlockSize bsizes[10] = {BLOCK_4X4,   BLOCK_8X4,     BLOCK_8X8,
                                             BLOCK_16X16, BLOCK_32X32,   BLOCK_64X64,
                                             BLOCK_128X128, BLOCK_8X8,   BLOCK_16X16,
                                             BLOCK_32X32};
        int c;
        svtd_cm.mi_rows = 24;
        svtd_cm.mi_cols = 24;
        svtd_ppcs.av1_cm = &svtd_cm;
        for (c = 0; c < 40; ++c) {
            BlockSize bsize = bsizes[c % 10];
            int mi_row = (int)(svtd_next() % 40ULL);
            int mi_col = (int)(svtd_next() % 40ULL);
            PartitionType p = (PartitionType)(c % EXT_PARTITION_TYPES);
            uint8_t lctx = (uint8_t)(svtd_next() % 32ULL);
            uint8_t actx = (uint8_t)(svtd_next() % 32ULL);
            svtd_fill_me(c % 4);
            printf("prc %d %d %d %d %d %u %u %u %lld\n", (int)bsize, mi_row, mi_col, svtd_cm.mi_rows,
                   svtd_cm.mi_cols, (unsigned)p, (unsigned)lctx, (unsigned)actx,
                   (long long)svt_aom_partition_rate_cost(&svtd_ppcs, bsize, mi_row, mi_col, &svtd_me, p,
                                                          lctx, actx));
        }
    }

    // ---- nic0/nic1/nic2: the post_mds*_nic_pruning trio ----
    {
        static ModeDecisionCandidateBuffer svtd_bufs[64];
        static ModeDecisionCandidate svtd_cands[64];
        static uint64_t svtd_fcost[64];
        static uint64_t svtd_fdcost[64];
        static uint32_t svtd_idx[5][8];
        static ModeDecisionCandidateBuffer* svtd_buf_ptrs[64];
        static PictureControlSet pcs;
        static ModeDecisionContext ctx;
        int c, k, cls;
        for (k = 0; k < 64; ++k) {
            svtd_bufs[k].cand = &svtd_cands[k];
            svtd_bufs[k].fast_cost = &svtd_fcost[k];
            svtd_bufs[k].full_cost = &svtd_fdcost[k];
            svtd_buf_ptrs[k] = &svtd_bufs[k];
        }
        for (cls = 0; cls < 5; ++cls)
            for (k = 0; k < 8; ++k) svtd_idx[cls][k] = (uint32_t)(cls * 8 + k);
        memset(&pcs, 0, sizeof(pcs));
        pcs.ppcs = &svtd_ppcs;
        pcs.scs = &svtd_scs;
        for (c = 0; c < 24; ++c) {
            uint64_t best_stage = 1000 + (uint64_t)c * 3 + 1 + (uint64_t)(c % 3);
            memset(&ctx, 0, sizeof(ctx));
            pcs.slice_type = (uint8_t)((c % 2) ? I_SLICE : B_SLICE);
            svtd_scs.static_config.qp = (uint32_t)(10 + (c % 7) * 8);
            svtd_scs.qp_based_th_scaling_ctrls.nic_pruning_qp_based_th_scaling =
                (uint8_t)((c / 2) % 2);
            ctx.nic_ctrls.pruning_ctrls.mds1_class_th =
                (c % 4 == 3) ? ~(uint64_t)0 : 20 + (uint64_t)c * 7;
            ctx.nic_ctrls.pruning_ctrls.mds1_band_cnt = (uint8_t)(1 + c % 4);
            ctx.nic_ctrls.pruning_ctrls.mds2_band_cnt = (uint8_t)(1 + (c / 2) % 4);
            ctx.nic_ctrls.pruning_ctrls.mds3_band_cnt = (uint8_t)(1 + (c / 3) % 4);
            ctx.nic_ctrls.pruning_ctrls.i_mds3_class_th_mult = (uint8_t)(1 + c % 5);
            ctx.nic_ctrls.pruning_ctrls.mds1_cand_base_th_intra =
                (c % 5 == 4) ? ~(uint64_t)0 : 100 + (uint64_t)c * 13;
            ctx.nic_ctrls.pruning_ctrls.mds1_cand_base_th_inter =
                (c % 3 == 2) ? ~(uint64_t)0 : 150 + (uint64_t)c * 11;
            ctx.nic_ctrls.pruning_ctrls.mds1_cand_th_rank_factor = (uint16_t)(c % 5);
            ctx.nic_ctrls.pruning_ctrls.mds2_cand_base_th =
                (c % 6 == 5) ? ~(uint64_t)0 : 120 + (uint64_t)c * 9;
            ctx.nic_ctrls.pruning_ctrls.mds2_cand_th_rank_factor = (uint16_t)(c % 4);
            ctx.nic_ctrls.pruning_ctrls.mds2_relative_dev_th = (uint16_t)((c / 4) % 3);
            ctx.nic_ctrls.pruning_ctrls.mds3_cand_base_th =
                (c % 7 == 6) ? ~(uint64_t)0 : 200 + (uint64_t)c * 17;
            ctx.nic_ctrls.pruning_ctrls.enable_skipping_mds1 = (c % 3) != 0;
            ctx.cand_bf_ptr_array = svtd_buf_ptrs;
            for (cls = 0; cls < 5; ++cls) {
                ctx.md_stage_0_count[cls] = (uint32_t)(1 + (c + cls) % 3);
                ctx.md_stage_1_count[cls] = (uint32_t)(1 + (c * 2 + cls) % 3);
                ctx.md_stage_2_count[cls] = (uint32_t)(1 + (c + cls * 2) % 3);
                ctx.md_stage_3_count[cls] = (uint32_t)(1 + (c * 3 + cls) % 3);
                ctx.cand_buff_indices[cls] = svtd_idx[cls];
                for (k = 0; k < 8; ++k) {
                    uint64_t base = (uint64_t)(1000 + cls * 500 + c * 3);
                    svtd_fcost[cls * 8 + k] = base + (uint64_t)(k * 37 + (c % 11));
                    svtd_fdcost[cls * 8 + k] = base + (uint64_t)(k * 41 + (c % 13));
                }
            }
            ctx.mds0_best_idx = (uint8_t)(c % 3);
            ctx.mds1_best_idx = (uint8_t)((c / 2) % 3);
            ctx.mds1_best_class_it = (uint8_t)(c % 5);
            ctx.perform_mds1 = 1;
            ctx.md_stage_1_total_count = (uint32_t)(c % 10);
            ctx.md_stage_2_total_count = (uint32_t)(c % 8);
            ctx.md_stage_3_total_count = (uint32_t)(c % 6);
            post_mds0_nic_pruning(&pcs, &ctx, best_stage);
            printf("nic0 %d %d %u", (int)pcs.slice_type,
                   (int)svtd_scs.qp_based_th_scaling_ctrls.nic_pruning_qp_based_th_scaling,
                   svtd_scs.static_config.qp);
            for (cls = 0; cls < 5; ++cls)
                printf(" %u %u %u", ctx.md_stage_0_count[cls], ctx.md_stage_1_count[cls],
                       ctx.md_stage_1_total_count);
            printf(" %u %llu\n", ctx.perform_mds1, (unsigned long long)best_stage);
            {
                ModeDecisionContext c1 = ctx;
                post_mds1_nic_pruning(&pcs, &c1, best_stage);
                printf("nic1 %d %d %u", (int)pcs.slice_type,
                       (int)svtd_scs.qp_based_th_scaling_ctrls.nic_pruning_qp_based_th_scaling,
                       svtd_scs.static_config.qp);
                for (cls = 0; cls < 5; ++cls)
                    printf(" %u %u %u", c1.md_stage_1_count[cls], c1.md_stage_2_count[cls],
                           c1.md_stage_2_total_count);
                printf("\n");
                post_mds2_nic_pruning(&pcs, &c1, best_stage);
                printf("nic2 %d %d %u", (int)pcs.slice_type,
                       (int)svtd_scs.qp_based_th_scaling_ctrls.nic_pruning_qp_based_th_scaling,
                       svtd_scs.static_config.qp);
                for (cls = 0; cls < 5; ++cls)
                    printf(" %u %u %u", c1.md_stage_2_count[cls], c1.md_stage_3_count[cls],
                           c1.md_stage_3_total_count);
                printf("\n");
            }
        }
    }

    // ---- mbd / mbdr: the move_blk_data pair ----
    {
        static uint8_t src_xd[SVTD_MBD_BYTES], dst_xd[SVTD_MBD_BYTES];
        static uint8_t nl8[2][3][128], nt8[2][3][128];
        static uint16_t nl16[2][3][64], nt16[2][3][64];
        static BlkStruct src;
        static EcBlkStruct edst;
        static BlkStruct rdst;
        static PictureControlSet pcs;
        static EncDecContext ectx;
        static ModeDecisionContext ctx;
        static BlockGeom geom;
        int c, i;
        memset(&pcs, 0, sizeof(pcs));
        pcs.ppcs = &svtd_ppcs;
        svtd_ppcs.palette_level = 0;  // svt_av1_allow_palette = 0 (CONFIG=0 arm)
        for (c = 0; c < 8; ++c) {
            memset(&src, 0, sizeof(src));
            memset(&edst, 0, sizeof(edst));
            memset(&rdst, 0, sizeof(rdst));
            for (i = 0; i < SVTD_MBD_BYTES; ++i)
                src_xd[i] = (uint8_t)(svtd_next() & 0xFF);
            src.block_mi.mode = (PredictionMode)(svtd_next() % (unsigned)MB_MODE_COUNT);
            src.block_mi.use_intrabc = (uint8_t)(svtd_next() % 2);
            src.block_mi.uv_mode = (UvPredictionMode)(svtd_next() % (unsigned)UV_INTRA_MODES);
            src.block_mi.angle_delta[0] = (int8_t)(svtd_next() % 7 - 3);
            src.block_mi.angle_delta[1] = (int8_t)(svtd_next() % 7 - 3);
            src.segment_id = (uint8_t)(svtd_next() % 8);
            src.qindex = (uint8_t)(svtd_next() % 256);
            src.mds_idx = (uint16_t)(svtd_next() % 1000);
            src.drl_index = (uint8_t)(svtd_next() % 3);
            src.drl_ctx[0] = (int8_t)(svtd_next() % 4);
            src.drl_ctx[1] = (int8_t)(svtd_next() % 4);
            src.drl_ctx_near[0] = (int8_t)(svtd_next() % 4);
            src.drl_ctx_near[1] = (int8_t)(svtd_next() % 4);
            src.inter_mode_ctx = (int16_t)(svtd_next() % 8);
            src.overlappable_neighbors = svtd_u32() % 64;
            src.cost = svtd_next();
            src.full_dist = svtd_next();
            for (i = 0; i < MAX_TXB_COUNT; ++i) {
                src.eob.y[i] = (uint16_t)(svtd_next() % 4096);
                src.tx_type[i] = (uint8_t)(svtd_next() % (unsigned)TX_TYPES);
                src.quant_dc.y[i] = (uint8_t)(svtd_next() % 256);
            }
            for (i = 0; i < MAX_TXB_COUNT_UV; ++i) {
                src.eob.u[i] = (uint16_t)(svtd_next() % 4096);
                src.eob.v[i] = (uint16_t)(svtd_next() % 4096);
                src.quant_dc.u[i] = (uint8_t)(svtd_next() % 256);
                src.quant_dc.v[i] = (uint8_t)(svtd_next() % 256);
            }
            src.tx_type_uv = (uint8_t)(svtd_next() % (unsigned)TX_TYPES);
            src.y_has_coeff = (uint16_t)(svtd_next() % 65536);
            src.u_has_coeff = (uint8_t)(svtd_next() % 2);
            src.v_has_coeff = (uint8_t)(svtd_next() % 2);
            src.predmv[0].as_int = (int32_t)svtd_u32();
            src.predmv[1].as_int = (int32_t)svtd_u32();
            src.wm_params_l0.wmtype = (int32_t)(svtd_next() % 8);
            src.wm_params_l1.wmtype = (int32_t)(svtd_next() % 8);
            src.wm_params_l0.mat[0] = (int32_t)(svtd_next() % 100000);
            src.wm_params_l1.mat[0] = (int32_t)(svtd_next() % 100000);
            src.cnt_nz_coeff = (unsigned)(svtd_next() % 4096);
            src.block_has_coeff = (unsigned)(svtd_next() % 2);
            src.av1xd = (MacroBlockD*)src_xd;
            // The neigh recon windows the redund arm memcpys (fresh input
            // bytes on the src side, zeroed dst side).
            for (i = 0; i < 128; ++i) {
                nl8[0][0][i] = (uint8_t)(svtd_next() & 0xFF);
                nt8[0][0][i] = (uint8_t)(svtd_next() & 0xFF);
                nl8[0][1][i] = (uint8_t)(svtd_next() & 0xFF);
                nt8[0][1][i] = (uint8_t)(svtd_next() & 0xFF);
                nl8[0][2][i] = (uint8_t)(svtd_next() & 0xFF);
                nt8[0][2][i] = (uint8_t)(svtd_next() & 0xFF);
                nl8[1][0][i] = 0;
                nt8[1][0][i] = 0;
                nl8[1][1][i] = 0;
                nt8[1][1][i] = 0;
                nl8[1][2][i] = 0;
                nt8[1][2][i] = 0;
            }
            for (i = 0; i < 64; ++i) {
                nl16[0][0][i] = (uint16_t)(svtd_next() % 1024);
                nt16[0][0][i] = (uint16_t)(svtd_next() % 1024);
                nl16[0][1][i] = (uint16_t)(svtd_next() % 1024);
                nt16[0][1][i] = (uint16_t)(svtd_next() % 1024);
                nl16[0][2][i] = (uint16_t)(svtd_next() % 1024);
                nt16[0][2][i] = (uint16_t)(svtd_next() % 1024);
                nl16[1][0][i] = 0;
                nt16[1][0][i] = 0;
                nl16[1][1][i] = 0;
                nt16[1][1][i] = 0;
                nl16[1][2][i] = 0;
                nt16[1][2][i] = 0;
            }
            for (i = 0; i < 3; ++i) {
                src.neigh_left_recon[i] = nl8[0][i];
                src.neigh_top_recon[i] = nt8[0][i];
                src.neigh_left_recon_16bit[i] = nl16[0][i];
                src.neigh_top_recon_16bit[i] = nt16[0][i];
                rdst.neigh_left_recon[i] = nl8[1][i];
                rdst.neigh_top_recon[i] = nt8[1][i];
                rdst.neigh_left_recon_16bit[i] = nl16[1][i];
                rdst.neigh_top_recon_16bit[i] = nt16[1][i];
            }
            edst.av1xd = (MacroBlockD*)dst_xd;
            memset(dst_xd, 0, sizeof(dst_xd));
            // mbd: svt_aom_move_blk_data (the EncDecContext wall = the
            // blk_geom window; the port threads it the same way).
            ectx.blk_geom = &geom;
            svtd_set_geom(&geom, c % 4);
            svt_aom_move_blk_data(&pcs, &ectx, &src, &edst);
            printf("mbd %d", c);
            printf(" %u %u %u %u %u %d %u %u", edst.palette_size[0], edst.palette_size[1],
                   edst.tx_type_uv, edst.overlappable_neighbors, edst.qindex,
                   (int)edst.inter_mode_ctx, edst.drl_index, edst.mds_idx);
            printf(" %d %d %d %d", edst.drl_ctx[0], edst.drl_ctx[1], edst.drl_ctx_near[0],
                   edst.drl_ctx_near[1]);
            printf(" %d %d", edst.predmv[0].as_int, edst.predmv[1].as_int);
            svtd_print_words16(edst.eob.y, MAX_TXB_COUNT);
            svtd_print_words16(edst.eob.u, MAX_TXB_COUNT_UV);
            svtd_print_words16(edst.eob.v, MAX_TXB_COUNT_UV);
            svtd_print_bytes8(edst.tx_type, MAX_TXB_COUNT);
            svtd_print_bytes(dst_xd, SVTD_MBD_BYTES);
            printf("\n");

            // mbdr: move_blk_data_redund. Arm selection: c%3 == 0 -> 8bit,
            // c%3 == 1 -> save_both (10bit bypass pd1), c%3 == 2 -> hbd.
            ctx.blk_geom = &geom;
            ctx.encoder_bit_depth = (uint8_t)((c % 3 == 1) ? EB_TEN_BIT : EB_EIGHT_BIT);
            ctx.bypass_encdec = (uint8_t)(c % 3 == 1);
            ctx.hbd_md = (uint8_t)(c % 3 == 2);
            ctx.pd_pass = 1;
            memset(dst_xd, 0, sizeof(dst_xd));
            rdst.av1xd = (MacroBlockD*)dst_xd;
            move_blk_data_redund(&pcs, &ctx, &src, &rdst);
            printf("mbdr %d %u %u %u %u", c, (unsigned)ctx.encoder_bit_depth, ctx.bypass_encdec,
                   ctx.hbd_md, ctx.pd_pass);
            printf(" %u %u %u %u %u %d %u %u", rdst.segment_id, rdst.palette_size[0],
                   rdst.palette_size[1], rdst.tx_type_uv, rdst.qindex, (int)rdst.inter_mode_ctx,
                   rdst.drl_index, rdst.mds_idx);
            printf(" %d %d %d %d", rdst.drl_ctx[0], rdst.drl_ctx[1], rdst.drl_ctx_near[0],
                   rdst.drl_ctx_near[1]);
            printf(" %d %d %u %u", rdst.predmv[0].as_int, rdst.predmv[1].as_int,
                   rdst.cnt_nz_coeff, (unsigned)rdst.block_has_coeff);
            printf(" %u %u %u", rdst.y_has_coeff, rdst.u_has_coeff, rdst.v_has_coeff);
            printf(" %llu %llu %u %u", (unsigned long long)rdst.cost,
                   (unsigned long long)rdst.full_dist, rdst.overlappable_neighbors,
                   (unsigned)rdst.block_mi.mode);
            printf(" %d %d %d", rdst.wm_params_l0.wmtype, rdst.wm_params_l0.mat[0],
                   rdst.wm_params_l1.wmtype);
            svtd_print_words16(rdst.eob.y, MAX_TXB_COUNT);
            svtd_print_words16(rdst.eob.u, MAX_TXB_COUNT_UV);
            svtd_print_words16(rdst.eob.v, MAX_TXB_COUNT_UV);
            svtd_print_bytes8(rdst.tx_type, MAX_TXB_COUNT);
            svtd_print_bytes8(rdst.quant_dc.y, MAX_TXB_COUNT);
            svtd_print_bytes8(rdst.quant_dc.u, MAX_TXB_COUNT_UV);
            svtd_print_bytes8(rdst.quant_dc.v, MAX_TXB_COUNT_UV);
            svtd_print_bytes((const uint8_t*)&rdst.block_mi, sizeof(BlockModeInfo));
            svtd_print_bytes(dst_xd, SVTD_MBD_BYTES);
            printf(" rec");
            svtd_print_bytes(rdst.neigh_left_recon[0], (int)geom.bheight);
            svtd_print_bytes(rdst.neigh_left_recon[1], (int)geom.bheight_uv);
            svtd_print_bytes(rdst.neigh_left_recon[2], (int)geom.bheight_uv);
            svtd_print_bytes(rdst.neigh_top_recon[0], (int)geom.bwidth);
            svtd_print_bytes(rdst.neigh_top_recon[1], (int)geom.bwidth_uv);
            svtd_print_bytes(rdst.neigh_top_recon[2], (int)geom.bwidth_uv);
            printf(" rec16");
            {
                int w;
                for (w = 0; w < (int)geom.bheight; ++w)
                    printf(" %u", (unsigned)rdst.neigh_left_recon_16bit[0][w]);
                for (w = 0; w < (int)geom.bheight_uv; ++w)
                    printf(" %u", (unsigned)rdst.neigh_left_recon_16bit[1][w]);
                for (w = 0; w < (int)geom.bheight_uv; ++w)
                    printf(" %u", (unsigned)rdst.neigh_left_recon_16bit[2][w]);
                for (w = 0; w < (int)geom.bwidth; ++w)
                    printf(" %u", (unsigned)rdst.neigh_top_recon_16bit[0][w]);
                for (w = 0; w < (int)geom.bwidth_uv; ++w)
                    printf(" %u", (unsigned)rdst.neigh_top_recon_16bit[1][w]);
                for (w = 0; w < (int)geom.bwidth_uv; ++w)
                    printf(" %u", (unsigned)rdst.neigh_top_recon_16bit[2][w]);
            }
            printf("\n");
        }
    }

    // ---- una0 / una: update_neighbour_arrays_pd0 + update_neighbour_arrays
    // (the golden prints the selected pool INDEX per ctx field; the port
    // test resolves the same mapping) ----
    for (int c = 0; c < 12; ++c) {
        ModeDecisionContext ctx;
        svtd_reset_pcs();
        memset(&ctx, 0, sizeof(ctx));
        ctx.tile_index = (uint16_t)(c % SVTD_TILES);
        ctx.encoder_bit_depth = (uint8_t)((c % 3 == 0) ? EB_TEN_BIT : EB_EIGHT_BIT);
        ctx.bypass_encdec = (uint8_t)((c % 4) == 1);
        ctx.hbd_md = (uint8_t)((c % 5) == 2);
        ctx.pd_pass = (uint8_t)((c % 6) == 3);
        update_neighbour_arrays_pd0(&svtd_pcs, &ctx);
        {
            uintptr_t idx = (uintptr_t)((uint8_t*)ctx.recon_neigh_y - (uint8_t*)svtd_na_pool) /
                            sizeof(NeighborArrayUnit);
            printf("una0 %d %u %u %llu\n", c, ctx.tile_index, ctx.encoder_bit_depth,
                   (unsigned long long)idx);
        }
        update_neighbour_arrays(&svtd_pcs, &ctx);
        printf("una %d %u %u %u %u", c, ctx.tile_index, ctx.encoder_bit_depth, ctx.bypass_encdec,
               ctx.hbd_md);
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.leaf_partition_na -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.recon_neigh_y -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.recon_neigh_cb -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.recon_neigh_cr -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.luma_recon_na_16bit -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.cb_recon_na_16bit -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.cr_recon_na_16bit -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.luma_dc_sign_level_coeff_na -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.cb_dc_sign_level_coeff_na -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u", (unsigned)((uintptr_t)((uint8_t*)ctx.cr_dc_sign_level_coeff_na -
                                             (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
        printf(" %u\n", (unsigned)((uintptr_t)((uint8_t*)ctx.txfm_context_array -
                                               (uint8_t*)svtd_na_pool) / sizeof(NeighborArrayUnit)));
    }

    // ---- ibd: init_block_data ----
    {
        static BlkStruct blk;
        static ModeDecisionContext ctx;
        static BlockGeom geom;
        int c;
        for (c = 0; c < 12; ++c) {
            int sel = c % 4;
            int mi_row = svtd_int(0, 8);
            int mi_col = svtd_int(0, 8);
            Part shape = (Part)(svtd_next() % (unsigned)PART_S + 1);
            memset(&blk, 0, sizeof(blk));
            memset(&ctx, 0, sizeof(ctx));
            memset(&geom, 0, sizeof(geom));
            svtd_set_geom(&geom, sel);
            ctx.blk_geom = &geom;
            ctx.blk_ptr = &blk;
            ctx.qp_index = (uint8_t)(svtd_next() % 256);
            svtd_scs.super_block_size = (c % 2) ? 64 : 128;
            svtd_ppcs.palette_level = 0;
            init_block_data(&svtd_pcs, &ctx, mi_row, mi_col, shape, (uint32_t)(c * 7 + 1));
            printf("ibd %d %d %d %u %u %u %u %u %d %d %u %u %u %u %u %u %u\n", c, mi_row, mi_col,
                   (unsigned)shape, ctx.qp_index, svtd_scs.super_block_size, blk.mds_idx, blk.qindex,
                   ctx.blk_org_x, ctx.blk_org_y, ctx.round_origin_x, ctx.round_origin_y, ctx.has_uv,
                   ctx.scale_palette, ctx.sb64_sq_no4xn_geom, blk.palette_size[0], blk.palette_size[1]);
        }
    }

    // ---- ur: update_redundant ----
    {
        static BlkStruct src_pool[2];
        static uint8_t recon_l[3][128], recon_t[3][128], recon_l8[3][128], recon_t8[3][128];
        static uint16_t recon_l16[3][64], recon_t16[3][64], recon_l16b[3][64], recon_t16b[3][64];
        static uint8_t recon_pic_buf[4][64 * 80];
        static int32_t coeff_buf[2][64 * 64];
        static PC_TREE tree;
        static ModeDecisionContext ctx;
        static BlkStruct dstblk;
        static uint8_t src_xd[SVTD_MBD_BYTES], dst_xd[SVTD_MBD_BYTES];
        static BlockGeom geom;
        int c, i, p;
        for (c = 0; c < 12; ++c) {
            Part shape;
            BlkStruct* redund;
            int sel = c % 4;
            svtd_set_geom(&geom, sel);
            memset(&tree, 0, sizeof(tree));
            memset(&ctx, 0, sizeof(ctx));
            memset(&dstblk, 0, sizeof(dstblk));
            memset(&src_pool, 0, sizeof(src_pool));
            ctx.blk_geom = &geom;
            ctx.blk_ptr = &dstblk;
            shape = (Part)((const Part[]){PART_HB, PART_VB, PART_VA, PART_N, PART_H, PART_V,
                                          PART_HA, PART_H4, PART_V4, PART_N, PART_HB, PART_VB}[c]);
            ctx.shape = shape;
            ctx.redundant_blk = (uint8_t)((c % 7) != 3);
            ctx.bypass_encdec = (uint8_t)((c % 3) == 1);
            ctx.pd_pass = 1;
            ctx.encoder_bit_depth = (uint8_t)((c % 4 == 1) ? EB_TEN_BIT : EB_EIGHT_BIT);
            ctx.hbd_md = (uint8_t)((c % 5) == 2);
            // tested flags: the match arms need [PART_H][0]/[PART_V][0]/[PART_HA][0]
            tree.tested_blk[PART_H][0] = (c % 8) != 4;
            tree.tested_blk[PART_V][0] = (c % 8) != 5;
            tree.tested_blk[PART_HA][0] = (c % 8) != 6;
            redund = &src_pool[0];
            tree.block_data[PART_H][0] = redund;
            tree.block_data[PART_V][0] = redund;
            tree.block_data[PART_HA][0] = redund;
            // the redund source windows
            for (i = 0; i < 128; ++i) {
                recon_l[0][i] = (uint8_t)(svtd_next() & 0xFF);
                recon_t[0][i] = (uint8_t)(svtd_next() & 0xFF);
                recon_l8[0][i] = (uint8_t)(svtd_next() & 0xFF);
                recon_t8[0][i] = (uint8_t)(svtd_next() & 0xFF);
            }
            for (i = 0; i < 64; ++i) {
                recon_l16[0][i] = (uint16_t)(svtd_next() % 1024);
                recon_t16[0][i] = (uint16_t)(svtd_next() % 1024);
                recon_l16b[0][i] = (uint16_t)(svtd_next() % 1024);
                recon_t16b[0][i] = (uint16_t)(svtd_next() % 1024);
            }
            redund->neigh_left_recon[0] = recon_l[0];
            redund->neigh_top_recon[0] = recon_t[0];
            redund->neigh_left_recon[1] = recon_l8[0];
            redund->neigh_top_recon[1] = recon_t8[0];
            redund->neigh_left_recon[2] = recon_l8[0];
            redund->neigh_top_recon[2] = recon_t8[0];
            redund->neigh_left_recon_16bit[0] = recon_l16[0];
            redund->neigh_top_recon_16bit[0] = recon_t16[0];
            redund->neigh_left_recon_16bit[1] = recon_l16b[0];
            redund->neigh_top_recon_16bit[1] = recon_t16b[0];
            redund->neigh_left_recon_16bit[2] = recon_l16b[0];
            redund->neigh_top_recon_16bit[2] = recon_t16b[0];
            // the dst windows (fresh buffers)
            for (i = 0; i < 128; ++i) {
                recon_l[1][i] = 0;
                recon_t[1][i] = 0;
                recon_l8[1][i] = 0;
                recon_t8[1][i] = 0;
            }
            for (i = 0; i < 64; ++i) {
                recon_l16[1][i] = 0;
                recon_t16[1][i] = 0;
                recon_l16b[1][i] = 0;
                recon_t16b[1][i] = 0;
            }
            dstblk.neigh_left_recon[0] = recon_l[1];
            dstblk.neigh_top_recon[0] = recon_t[1];
            dstblk.neigh_left_recon[1] = recon_l8[1];
            dstblk.neigh_top_recon[1] = recon_t8[1];
            dstblk.neigh_left_recon[2] = recon_l8[1];
            dstblk.neigh_top_recon[2] = recon_t8[1];
            dstblk.neigh_left_recon_16bit[0] = recon_l16[1];
            dstblk.neigh_top_recon_16bit[0] = recon_t16[1];
            dstblk.neigh_left_recon_16bit[1] = recon_l16b[1];
            dstblk.neigh_top_recon_16bit[1] = recon_t16b[1];
            dstblk.neigh_left_recon_16bit[2] = recon_l16b[1];
            dstblk.neigh_top_recon_16bit[2] = recon_t16b[1];
            // the bypass recon_tmp / coeff_tmp windows (dst + src pics)
            for (p = 0; p < 4; ++p)
                for (i = 0; i < 64 * 80; ++i)
                    recon_pic_buf[p][i] = (uint8_t)(svtd_next() & 0xFF);
            for (p = 0; p < 2; ++p)
                for (i = 0; i < 64 * 64; ++i)
                    coeff_buf[p][i] = (int32_t)(svtd_next() % 100000);
            {
                static EbPictureBufferDesc src_pic, dst_pic;
                memset(&src_pic, 0, sizeof(src_pic));
                memset(&dst_pic, 0, sizeof(dst_pic));
                dst_pic.y_buffer = recon_pic_buf[0];
                dst_pic.u_buffer = recon_pic_buf[1];
                dst_pic.v_buffer = recon_pic_buf[2];
                dst_pic.y_stride = 80;
                dst_pic.u_stride = 80;
                dst_pic.v_stride = 80;
                src_pic.y_buffer = recon_pic_buf[3];
                src_pic.u_buffer = recon_pic_buf[3];
                src_pic.v_buffer = recon_pic_buf[3];
                src_pic.y_stride = 80;
                src_pic.u_stride = 80;
                src_pic.v_stride = 80;
                dstblk.recon_tmp = &dst_pic;
                redund->recon_tmp = &src_pic;
                dstblk.coeff_tmp = (EbPictureBufferDesc*)coeff_buf[0];
                redund->coeff_tmp = (EbPictureBufferDesc*)coeff_buf[1];
            }
            for (i = 0; i < SVTD_MBD_BYTES; ++i) src_xd[i] = (uint8_t)(svtd_next() & 0xFF);
            redund->av1xd = (MacroBlockD*)src_xd;
            memset(dst_xd, 0, sizeof(dst_xd));
            dstblk.av1xd = (MacroBlockD*)dst_xd;
            svtd_ppcs.palette_level = 0;
            int nsi = c % 2;
            bool res = update_redundant(&svtd_pcs, &ctx, &tree, nsi);
            printf("ur %d %u %u %u %u %u %d %u", c, (unsigned)shape, ctx.redundant_blk,
                   ctx.bypass_encdec, ctx.encoder_bit_depth, ctx.hbd_md, nsi, (unsigned)res);
            // the move_blk_data_redund-written fields
            printf(" %u %u %u %u %u %d %u %u", dstblk.segment_id, dstblk.palette_size[0],
                   dstblk.palette_size[1], dstblk.tx_type_uv, dstblk.qindex,
                   (int)dstblk.inter_mode_ctx, dstblk.drl_index, dstblk.mds_idx);
            printf(" %d %d", dstblk.predmv[0].as_int, dstblk.predmv[1].as_int);
            printf(" %u %u %u", dstblk.y_has_coeff, dstblk.u_has_coeff, dstblk.v_has_coeff);
            printf(" %llu %llu %u %u", (unsigned long long)dstblk.cost,
                   (unsigned long long)dstblk.full_dist, dstblk.overlappable_neighbors,
                   (unsigned)dstblk.block_mi.mode);
            printf(" %d %d %d", dstblk.wm_params_l0.wmtype, dstblk.wm_params_l0.mat[0],
                   dstblk.wm_params_l1.wmtype);
            svtd_print_words16(dstblk.eob.y, MAX_TXB_COUNT);
            svtd_print_words16(dstblk.eob.u, MAX_TXB_COUNT_UV);
            svtd_print_words16(dstblk.eob.v, MAX_TXB_COUNT_UV);
            svtd_print_bytes8(dstblk.tx_type, MAX_TXB_COUNT);
            svtd_print_bytes8(dstblk.quant_dc.y, MAX_TXB_COUNT);
            svtd_print_bytes8(dstblk.quant_dc.u, MAX_TXB_COUNT_UV);
            svtd_print_bytes8(dstblk.quant_dc.v, MAX_TXB_COUNT_UV);
            svtd_print_bytes((const uint8_t*)&dstblk.block_mi, sizeof(BlockModeInfo));
            svtd_print_bytes(dst_xd, SVTD_MBD_BYTES);
            // the recon/coeff copies (the bypass arm)
            {
                int bw = (int)geom.bwidth, bh = (int)geom.bheight;
                int bwuv = (int)geom.bwidth_uv, bhuv = (int)geom.bheight_uv;
                printf(" cpy");
                svtd_print_bytes(dstblk.recon_tmp->y_buffer, bw * bh);
                svtd_print_bytes(dstblk.recon_tmp->u_buffer, bwuv * bhuv);
                svtd_print_bytes(dstblk.recon_tmp->v_buffer, bwuv * bhuv);
                printf(" cfc");
                svtd_print_bytes((const uint8_t*)coeff_buf[0], bw * bh * 4);
                svtd_print_bytes((const uint8_t*)coeff_buf[0] + 64 * 64 * 4, bwuv * bhuv * 4);
                svtd_print_bytes((const uint8_t*)coeff_buf[0] + 2 * 64 * 64 * 4, bwuv * bhuv * 4);
            }
            printf("\n");
        }
    }

    // ---- essc: eval_sub_depth_skip_cond1 ----
    for (int c = 0; c < 16; ++c) {
        ModeDecisionContext ctx;
        PC_TREE tree;
        BlkStruct blk;
        BlockGeom geom;
        int q;
        memset(&ctx, 0, sizeof(ctx));
        memset(&tree, 0, sizeof(tree));
        memset(&blk, 0, sizeof(blk));
        svtd_set_geom(&geom, c % 4);
        ctx.blk_geom = &geom;
        for (q = 0; q < 4; ++q)
            ctx.rec_dist_per_quadrant[q] = (uint64_t)(svtd_next() % 100000ULL);
        tree.block_data[PART_N][0] = &blk;
        blk.cnt_nz_coeff = (unsigned)(svtd_next() % 3000);
        ctx.skip_sub_depth_ctrls.quad_deviation_th = (uint32_t)(svtd_next() % 5000);
        ctx.skip_sub_depth_ctrls.coeff_perc = (uint8_t)(svtd_next() % 100);
        bool res = eval_sub_depth_skip_cond1(&ctx, &tree);
        printf("essc %d", c);
        for (q = 0; q < 4; ++q)
            printf(" %llu", (unsigned long long)ctx.rec_dist_per_quadrant[q]);
        printf(" %u %u %u %u %d\n", geom.sq_size, blk.cnt_nz_coeff,
               ctx.skip_sub_depth_ctrls.quad_deviation_th,
               ctx.skip_sub_depth_ctrls.coeff_perc, (int)res);
    }

    // ---- fmsn: faster_md_settings_nsq ----
    svtd_pcs.ppcs = &svtd_ppcs;
    svtd_pcs.scs = &svtd_scs;
    for (int c = 0; c < 12; ++c) {
        ModeDecisionContext ctx;
        PC_TREE tree;
        BlkStruct blk;
        static const PredictionMode modes[6] = {GLOBAL_GLOBALMV, GLOBALMV, NEWMV, DC_PRED,
                                                NEAREST_NEARESTMV, PAETH_PRED};
        memset(&ctx, 0, sizeof(ctx));
        memset(&tree, 0, sizeof(tree));
        memset(&blk, 0, sizeof(blk));
        tree.block_data[PART_N][0] = &blk;
        tree.tested_blk[PART_N][0] = (c % 5) != 4;
        blk.block_mi.mode = modes[c % 6];
        svtd_ppcs.gm_ctrls.enabled = (uint8_t)(c % 3 != 2);
        svtd_ppcs.gm_ctrls.inj_psq_glb = (uint8_t)(c % 2);
        ctx.pd_pass = (uint8_t)(c % 2);
        ctx.nsq_search_ctrls.sub_depth_block_lvl = (uint8_t)(c % 2);
        ctx.nsq_search_ctrls.sq_weight = 40 + (uint32_t)(c * 7);
        ctx.nsq_search_ctrls.nsq_split_cost_th = 30 + (uint32_t)(c * 5);
        ctx.nsq_search_ctrls.H_vs_V_split_rate_th = 50 + (uint32_t)(c * 3);
        ctx.nsq_search_ctrls.non_HV_split_rate_th = 55 + (uint32_t)(c * 11);
        ctx.params_status = (uint8_t)(svtd_next() % 2);
        ctx.global_mv_injection = (uint8_t)(svtd_next() % 2);
        uint8_t p0 = ctx.params_status, g0 = ctx.global_mv_injection;
        faster_md_settings_nsq(&svtd_pcs, &ctx, &tree, (c % 4) == 1);
        printf("fmsn %d %u %u %u %d %u %u %u %u %u %u %u %u\n", c, (unsigned)blk.block_mi.mode,
               tree.tested_blk[PART_N][0], svtd_ppcs.gm_ctrls.enabled,
               svtd_ppcs.gm_ctrls.inj_psq_glb, ctx.pd_pass,
               ctx.nsq_search_ctrls.sub_depth_block_lvl, (c % 4) == 1, p0, g0,
               ctx.params_status, ctx.global_mv_injection,
               (unsigned)ctx.nsq_search_ctrls.sq_weight);
    }

    // ---- splt / sqrd / sqs / sqtx / gsp: the skip-nsq family ----
    {
        static BlkStruct blk_pool[8];
        static uint32_t cand_idx[5][8];
        static const BlockSize bsizes_skip[5] = {BLOCK_8X8, BLOCK_16X16, BLOCK_32X32,
                                                 BLOCK_64X64, BLOCK_128X128};
        int c, q, cls;
        for (cls = 0; cls < 5; ++cls)
            for (q = 0; q < 8; ++q) cand_idx[cls][q] = (uint32_t)(cls * 8 + q);
        for (c = 0; c < 16; ++c) {
            ModeDecisionContext ctx;
            PC_TREE tree;
            MdScan mds;
            static const Part shapes[9] = {PART_H,  PART_V,  PART_HA, PART_HB,
                                           PART_VA, PART_VB, PART_H4, PART_V4,
                                           PART_N};
            svtd_reset_pcs();
            svtd_fill_me(c % 3);
            svtd_cm.mi_rows = 32;
            svtd_cm.mi_cols = 32;
            memset(&ctx, 0, sizeof(ctx));
            memset(&tree, 0, sizeof(tree));
            memset(&mds, 0, sizeof(mds));
            for (q = 0; q < 8; ++q) {
                blk_pool[q].cost = (uint64_t)(1000 + svtd_next() % 100000ULL);
                blk_pool[q].total_rate = (uint64_t)(svtd_next() % 5000ULL);
                blk_pool[q].full_dist = (uint64_t)(svtd_next() % 100000ULL);
                blk_pool[q].block_mi.mode =
                    (PredictionMode)(svtd_next() % (unsigned)MB_MODE_COUNT);
                blk_pool[q].block_has_coeff = (unsigned)(svtd_next() % 2);
                blk_pool[q].cnt_nz_coeff = (unsigned)(svtd_next() % 2000);
            }
            tree.bsize = (BlockSize)bsizes_skip[c % 5];            tree.mi_row = svtd_int(0, 16);
            tree.mi_col = svtd_int(0, 16);
            tree.partition = (PartitionType)(svtd_next() % (unsigned)EXT_PARTITION_TYPES);
            tree.left_part_ctx = (uint8_t)(svtd_next() % 32);
            tree.above_part_ctx = (uint8_t)(svtd_next() % 32);
            tree.tested_blk[PART_N][0] = (c % 6) != 5;
            tree.tested_blk[PART_H][0] = (c % 3) != 2;
            tree.tested_blk[PART_H][1] = (c % 4) != 3;
            tree.tested_blk[PART_V][0] = (c % 5) != 4;
            tree.tested_blk[PART_V][1] = (c % 7) != 6;
            for (q = 0; q < 8; ++q) {
                tree.block_data[q][0] = &blk_pool[q % 8];
                tree.block_data[q][1] = &blk_pool[(q + 1) % 8];
            }
            mds.split_flag = (c % 2) == 1;
            ctx.shape = shapes[c % 9];
            static BlockGeom geom;
            svtd_set_geom(&geom, c % 4);
            ctx.blk_geom = &geom;
            ctx.encoder_bit_depth = (uint8_t)((c % 4 == 0) ? EB_TEN_BIT : EB_EIGHT_BIT);
            ctx.bypass_encdec = (uint8_t)((c % 3) == 1);
            ctx.hbd_md = (uint8_t)((c % 5) == 2);
            ctx.pd_pass = 1;
            ctx.full_sb_lambda_md[0] = 1000 + svtd_u32() % 5000;
            ctx.full_sb_lambda_md[1] = 1000 + svtd_u32() % 5000;
            ctx.full_lambda_md[0] = 1000 + svtd_u32() % 5000;
            ctx.full_lambda_md[1] = 1000 + svtd_u32() % 5000;
            for (q = 0; q < 4; ++q)
                ctx.rec_dist_per_quadrant[q] = (uint64_t)(svtd_next() % 100000ULL);
            ctx.nsq_search_ctrls.enabled = 1;
            ctx.nsq_search_ctrls.sq_weight = (uint32_t)(20 + svtd_next() % 200ULL);
            ctx.nsq_search_ctrls.hv_weight = (uint32_t)(20 + svtd_next() % 200ULL);
            ctx.nsq_search_ctrls.max_part0_to_part1_dev = (uint32_t)(svtd_next() % 200ULL);
            ctx.nsq_search_ctrls.nsq_split_cost_th = (uint32_t)(svtd_next() % 100ULL);
            ctx.nsq_search_ctrls.lower_depth_split_cost_th = (uint32_t)(svtd_next() % 100ULL);
            ctx.nsq_search_ctrls.H_vs_V_split_rate_th = (uint32_t)(svtd_next() % 150ULL);
            ctx.nsq_search_ctrls.non_HV_split_rate_th = (uint32_t)(svtd_next() % 150ULL);
            ctx.nsq_search_ctrls.rate_th_offset_lte16 = (uint32_t)(svtd_next() % 30ULL);
            ctx.nsq_search_ctrls.component_multiple_th = (uint32_t)(svtd_next() % 10ULL);
            ctx.nsq_psq_txs_ctrls.enabled = (uint8_t)((c % 3) != 0);
            ctx.nsq_psq_txs_ctrls.hv_to_sq_th = (uint32_t)(50 + svtd_next() % 100ULL);
            ctx.nsq_psq_txs_ctrls.h_to_v_th = (uint32_t)(50 + svtd_next() % 100ULL);
            ctx.min_nz_h = (uint16_t)((c % 4 == 3) ? ~(uint16_t)0 : svtd_next() % 300);
            ctx.min_nz_v = (uint16_t)((c % 4 == 3) ? ~(uint16_t)0 : svtd_next() % 300);
            ctx.skip_intra = (uint8_t)(svtd_next() % 2);
            ctx.inter_intra_comp_ctrls.enabled = (uint8_t)(svtd_next() % 2);
            ctx.md_rate_est_ctx = &svtd_me;
            svtd_ppcs.is_ref = (uint8_t)(svtd_next() % 2);
            svtd_scs.static_config.recon_enabled = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.dlf_ctrls.enabled = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.cdef_search_ctrls.enabled = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.cdef_search_ctrls.use_qp_strength = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.cdef_search_ctrls.use_reference_cdef_fs = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.enable_restoration = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.compute_psnr = (uint8_t)(svtd_next() % 2);
            svtd_ppcs.compute_ssim = (uint8_t)(svtd_next() % 2);
            printf("splt %d", c);
            printf(" %d %u %d %d %u %u %u", (int)ctx.shape, geom.sq_size, tree.mi_row, tree.mi_col,
                   (unsigned)tree.partition, tree.left_part_ctx, tree.above_part_ctx);
            printf(" %u %u %u %u %u %u", tree.tested_blk[PART_N][0], tree.tested_blk[PART_H][0],
                   tree.tested_blk[PART_H][1], tree.tested_blk[PART_V][0], tree.tested_blk[PART_V][1],
                   mds.split_flag);
            printf(" %u %u %u %u", (unsigned)ctx.encoder_bit_depth, ctx.bypass_encdec, ctx.hbd_md,
                   ctx.pd_pass);
            printf(" %u %u %u %u", ctx.full_sb_lambda_md[0], ctx.full_sb_lambda_md[1],
                   ctx.full_lambda_md[0], ctx.full_lambda_md[1]);
            printf(" %llu %llu %llu %llu", (unsigned long long)ctx.rec_dist_per_quadrant[0],
                   (unsigned long long)ctx.rec_dist_per_quadrant[1],
                   (unsigned long long)ctx.rec_dist_per_quadrant[2],
                   (unsigned long long)ctx.rec_dist_per_quadrant[3]);
            printf(" %u %u %u %u %u %u %u %u %u %u", ctx.nsq_search_ctrls.sq_weight,
                   ctx.nsq_search_ctrls.hv_weight, ctx.nsq_search_ctrls.max_part0_to_part1_dev,
                   ctx.nsq_search_ctrls.nsq_split_cost_th, ctx.nsq_search_ctrls.lower_depth_split_cost_th,
                   ctx.nsq_search_ctrls.H_vs_V_split_rate_th, ctx.nsq_search_ctrls.non_HV_split_rate_th,
                   ctx.nsq_search_ctrls.rate_th_offset_lte16, ctx.nsq_search_ctrls.component_multiple_th,
                   ctx.nsq_search_ctrls.sub_depth_block_lvl);
            printf(" %u %u %u", ctx.nsq_psq_txs_ctrls.enabled, ctx.nsq_psq_txs_ctrls.hv_to_sq_th,
                   ctx.nsq_psq_txs_ctrls.h_to_v_th);
            printf(" %u %u", ctx.min_nz_h, ctx.min_nz_v);
            printf(" %u %u", ctx.skip_intra, ctx.inter_intra_comp_ctrls.enabled);
            printf(" %u %u %u %u %u %u %u %u %u", svtd_ppcs.is_ref,
                   svtd_scs.static_config.recon_enabled, svtd_ppcs.dlf_ctrls.enabled,
                   svtd_ppcs.cdef_search_ctrls.enabled, svtd_ppcs.cdef_search_ctrls.use_qp_strength,
                   svtd_ppcs.cdef_search_ctrls.use_reference_cdef_fs, svtd_ppcs.enable_restoration,
                   svtd_ppcs.compute_psnr, svtd_ppcs.compute_ssim);
            // the 8 pool blocks: cost rate dist mode has_coeff nz (h0..hb1 = pool 0..7)
            for (q = 0; q < 8; ++q)
                printf(" %llu %llu %llu %d %u %u", (unsigned long long)blk_pool[q].cost,
                       (unsigned long long)blk_pool[q].total_rate,
                       (unsigned long long)blk_pool[q].full_dist, (int)blk_pool[q].block_mi.mode,
                       (unsigned)blk_pool[q].block_has_coeff, (unsigned)blk_pool[q].cnt_nz_coeff);
            bool r1 = update_skip_nsq_based_on_split_rate(&svtd_pcs, &ctx, &tree, &mds);
            printf(" %d", (int)r1);
            bool r2 = update_skip_nsq_based_on_sq_recon_dist(&ctx, &tree);
            bool r3 = update_skip_nsq_shapes(&ctx, &tree);
            bool r4 = update_skip_nsq_based_on_sq_txs(&ctx, &tree);
            bool r5 = get_skip_processing_nsq_block(&svtd_pcs, &ctx, &tree, &mds);
            printf(" %d %d %d %d\n", (int)r2, (int)r3, (int)r4, (int)r5);
        }
    }

    // ---- mdrec: svt_aom_do_md_recon ----
    for (int c = 0; c < 12; ++c) {
        ModeDecisionContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.bypass_encdec = (uint8_t)(c % 2);
        ctx.pd_pass = (uint8_t)(c % 3 == 0);
        ctx.skip_intra = (uint8_t)(c % 4 == 1);
        ctx.inter_intra_comp_ctrls.enabled = (uint8_t)(c % 5 == 2);
        svtd_ppcs.is_ref = (uint8_t)(c % 3);
        svtd_scs.static_config.recon_enabled = (uint8_t)(c % 4);
        svtd_ppcs.dlf_ctrls.enabled = (uint8_t)(c % 2);
        svtd_ppcs.cdef_search_ctrls.enabled = (uint8_t)(c % 3);
        svtd_ppcs.cdef_search_ctrls.use_qp_strength = (uint8_t)(c % 2);
        svtd_ppcs.cdef_search_ctrls.use_reference_cdef_fs = (uint8_t)(c % 5);
        svtd_ppcs.enable_restoration = (uint8_t)(c % 7);
        svtd_ppcs.compute_psnr = (uint8_t)(c % 6);
        svtd_ppcs.compute_ssim = (uint8_t)(c % 8);
        printf("mdrec %d %u\n", c, (unsigned)svt_aom_do_md_recon(&svtd_ppcs, &ctx));
    }

    // ---- st1 / st2: the md_stage_1/2 walks (full_loop wall stubbed) ----
    {
        static ModeDecisionCandidateBuffer svtd_bufs[8];
        static ModeDecisionCandidate svtd_cands[8];
        static ModeDecisionCandidateBuffer* buf_ptrs[8];
        static uint32_t idx[5][8];
        static uint32_t best_idx[16];
        static uint64_t costs[8];
        int c, cls, k;
        for (k = 0; k < 8; ++k) {
            svtd_bufs[k].cand = &svtd_cands[k];
            svtd_bufs[k].fast_cost = &costs[k];
            svtd_bufs[k].full_cost = &costs[k];
            buf_ptrs[k] = &svtd_bufs[k];
        }
        for (cls = 0; cls < 5; ++cls)
            for (k = 0; k < 8; ++k) idx[cls][k] = (uint32_t)(k);
        for (k = 0; k < 16; ++k) best_idx[k] = (uint32_t)(k % 8);
        for (c = 0; c < 8; ++c) {
            ModeDecisionContext ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.cand_bf_ptr_array = buf_ptrs;
            ctx.target_class = (uint8_t)(c % 5);
            for (cls = 0; cls < 5; ++cls) {
                ctx.md_stage_1_count[cls] = (uint32_t)(1 + (c + cls) % 3);
                ctx.md_stage_2_count[cls] = (uint32_t)(1 + (c * 2 + cls) % 3);
                ctx.cand_buff_indices[cls] = idx[cls];
            }
            ctx.ifs_ctrls.level = (uint8_t)(c % 5);
            ctx.spatial_sse_ctrls.level = (uint8_t)(c % 4);
            ctx.rate_est_ctrls.pd0_fast_coeff_est_level = (uint8_t)(c % 3);
            ctx.subres_ctrls.step = (uint8_t)(c % 3);
            ctx.txt_ctrls.enabled = (uint8_t)(c % 2);
            ctx.txs_ctrls.enabled = (uint8_t)((c / 2) % 2);
            ctx.pd_pass = (uint8_t)(c % 2);
            ctx.perform_mds1 = (uint8_t)(c % 2);
            ctx.bypass_md_stage_1 = (uint8_t)((c / 2) % 2);
            ctx.bypass_md_stage_2 = (uint8_t)((c / 3) % 2);
            ctx.ind_uv_avail = 0;
            ctx.uv_ctrls.ind_uv_last_mds = 0;
            ctx.scale_palette = (uint8_t)(c % 2);
            ctx.uv_ctrls.uv_mode = (uint8_t)(c % 3);
            ctx.has_uv = 1;
            ctx.full_lambda_md[0] = 1000 + c;
            for (k = 0; k < 8; ++k) {
                costs[k] = (uint64_t)(1000 + k * 997);
                svtd_cands[k].block_mi.mode =
                    (PredictionMode)((c % 2) ? DC_PRED : NEWMV);
                svtd_cands[k].block_mi.uv_mode = UV_DC_PRED;
                svtd_cands[k].block_mi.angle_delta[0] = 0;
                svtd_cands[k].block_mi.angle_delta[1] = 0;
                svtd_cands[k].palette_size[0] = 0;
                svtd_cands[k].palette_size[1] = 0;
                svtd_cands[k].palette_info = NULL;
            }
            svtd_fl_calls = 0;
            svtd_fl_pd0_calls = 0;
            svtd_fl_lpd1_calls = 0;
            svtd_ucm_calls = 0;
            // The md_stage drives need a pcs + input pic shell (the walls
            // are stubs; the pcs slice gate feeds is_lossless_segment).
            svtd_pcs.ppcs = &svtd_ppcs;
            svtd_pcs.scs = &svtd_scs;
            svtd_pcs.slice_type = (uint8_t)((c % 2) ? I_SLICE : B_SLICE);
            svtd_ppcs.frm_hdr.reduced_tx_set = 0;
            {
                static BlkStruct blkseg;
                blkseg.segment_id = 2;
                ctx.blk_ptr = &blkseg;
            }
            md_stage_1(&svtd_pcs, &ctx, NULL, NULL);
            printf("st1 %d %u %u %u %u %u %u %u %u %llu\n", c, ctx.target_class,
                   ctx.ifs_ctrls.level, ctx.spatial_sse_ctrls.level, ctx.mds_do_txs,
                   ctx.mds_do_txt, ctx.mds_do_spatial_sse, ctx.mds_fast_coeff_est_level,
                   ctx.mds_subres_step, (unsigned long long)svtd_fl_calls);
            printf("st1b %u %u %u\n", ctx.mds_do_chroma, ctx.mds_do_ifs, ctx.mds_do_rdoq);
            svtd_fl_calls = 0;
            md_stage_2(&svtd_pcs, &ctx, NULL, NULL);
            printf("st2 %d %u %u %u %u %u %u %u %u %u %u %u %llu\n", c, ctx.target_class,
                   ctx.perform_mds1, ctx.bypass_md_stage_1, ctx.spatial_sse_ctrls.level,
                   ctx.mds_do_txs, ctx.mds_do_txt, ctx.mds_do_ifs, ctx.mds_do_rdoq,
                   ctx.mds_do_spatial_sse, ctx.mds_fast_coeff_est_level, ctx.mds_subres_step,
                   (unsigned long long)svtd_fl_calls);
        }
    }

    // ---- st3p / st3l / st3: the md_stage_3 walks ----
    {
        static ModeDecisionCandidateBuffer svtd_bufs[8];
        static ModeDecisionCandidate svtd_cands[8];
        static ModeDecisionCandidateBuffer* buf_ptrs[8];
        static uint32_t best_idx[16];
        static PaletteInfo pinfo;
        static uint16_t pcolors[24];
        static ModeDecisionContext ctx;
        static uint32_t input_origin = 7;
        static BlockGeom geom;
        int c, k;
        for (k = 0; k < 8; ++k) {
            svtd_bufs[k].cand = &svtd_cands[k];
            svtd_bufs[k].fast_cost = NULL;
            svtd_bufs[k].full_cost = NULL;
            buf_ptrs[k] = &svtd_bufs[k];
        }
        for (k = 0; k < 16; ++k) best_idx[k] = (uint32_t)(k % 8);
        for (k = 0; k < 24; ++k) pcolors[k] = (uint16_t)(1 + k * 3);
        memcpy(pinfo.pmi.palette_colors, pcolors, sizeof(pcolors));
        for (c = 0; c < 8; ++c) {
            memset(&ctx, 0, sizeof(ctx));
            ctx.cand_bf_ptr_array = buf_ptrs;
            ctx.mds0_best_idx = (uint8_t)(c % 3);
            ctx.target_class = (uint8_t)(c % 5);
            for (k = 0; k < 8; ++k) {
                svtd_cands[k].block_mi.mode =
                    (PredictionMode)((k == ctx.mds0_best_idx) ? DC_PRED : NEWMV);
                svtd_cands[k].block_mi.uv_mode = UV_DC_PRED;
                svtd_cands[k].block_mi.angle_delta[0] = 0;
                svtd_cands[k].block_mi.angle_delta[1] = 0;
                svtd_cands[k].palette_size[0] = (uint8_t)((c == 6) ? 3 : 0);
                svtd_cands[k].palette_size[1] = 0;
                svtd_cands[k].palette_info = (c == 6) ? &pinfo : NULL;
            }
            ctx.bypass_encdec = (uint8_t)(c % 2);
            ctx.pd_pass = 1;
            ctx.best_candidate_index_array = best_idx;
            ctx.pf_ctrls.pf_shape = (uint8_t)(1 + c % 6);
            ctx.rdoq_ctrls.skip_uv = (uint8_t)(c % 2);
            ctx.rdoq_ctrls.dct_dct_only = (uint8_t)(c % 2);
            ctx.ifs_ctrls.level = (uint8_t)(c % 5);
            ctx.perform_mds1 = (uint8_t)(c % 2);
            ctx.bypass_md_stage_1 = (uint8_t)((c / 2) % 2);
            ctx.bypass_md_stage_2 = (uint8_t)((c / 3) % 2);
            ctx.txs_ctrls.enabled = (uint8_t)((c / 4) % 2);
            ctx.spatial_sse_ctrls.level = (uint8_t)(c % 4);
            ctx.rate_est_ctrls.pd0_fast_coeff_est_level = (uint8_t)(c % 3);
            ctx.subres_ctrls.step = (uint8_t)(c % 3);
            ctx.has_uv = 1;
            ctx.uv_ctrls.uv_mode = (uint8_t)(c % 3);
            ctx.ind_uv_avail = 0;
            ctx.uv_ctrls.ind_uv_last_mds = 0;
            ctx.scale_palette = (uint8_t)((c == 6) ? 1 : 0);
            ctx.txt_ctrls.enabled = (uint8_t)(c % 2);
            {
                static BlkStruct blkseg;
                blkseg.segment_id = 2;
                ctx.blk_ptr = &blkseg;
            }
            svtd_set_geom(&geom, c % 4);
            ctx.blk_geom = &geom;
            svtd_fl_pd0_calls = 0;
            md_stage_3_pd0(&svtd_pcs, &ctx, NULL, input_origin, 3);
            printf("st3p %d %u %u %u %llu\n", c, ctx.mds0_best_idx, ctx.mds_subres_step,
                   geom.sq_size, (unsigned long long)svtd_fl_pd0_calls);
            svtd_fl_lpd1_calls = 0;
            md_stage_3_light_pd1(&svtd_pcs, &ctx, NULL, NULL);
            printf("st3l %d %u %u %u %u %u %u %u %llu\n", c, ctx.mds_do_chroma,
                   ctx.uv_intra_comp_only, ctx.mds_do_rdoq, ctx.rdoq_ctrls.skip_uv,
                   ctx.rdoq_ctrls.dct_dct_only, ctx.mds_fast_coeff_est_level,
                   ctx.mds_subres_step, (unsigned long long)svtd_fl_lpd1_calls);
            svtd_fl_calls = 0;
            svtd_ucm_calls = 0;
            for (k = 0; k < 24; ++k) pcolors[k] = (uint16_t)(1 + k * 3);
            md_stage_3(&svtd_pcs, &ctx, NULL, NULL, 4);
            printf("st3 %d %u %u %u %u %u %u %u %u %u %u %u %llu", c, ctx.bypass_encdec,
                   ctx.pf_ctrls.pf_shape, ctx.rdoq_ctrls.skip_uv, ctx.rdoq_ctrls.dct_dct_only,
                   ctx.mds_do_ifs, ctx.mds_do_txs, ctx.mds_do_rdoq, ctx.mds_do_spatial_sse,
                   ctx.mds_fast_coeff_est_level, ctx.mds_subres_step, ctx.mds_do_chroma,
                   (unsigned long long)svtd_fl_calls);
            for (k = 0; k < 24; ++k) printf(" %u", (unsigned)pcolors[k]);
            printf(" %llu\n", (unsigned long long)svtd_ucm_calls);
        }
    }

    // ---- cnv: convert_md_recon_16bit_to_8bit ----
    {
        static EbPictureBufferDesc pic8, pic16;
        static uint8_t y8[64 * 80], u8[32 * 40], v8[32 * 40];
        static uint8_t y8n[64 * 80], u8n[32 * 40], v8n[32 * 40];
        static uint16_t y16[64 * 80], u16[32 * 40], v16[32 * 40];
        static ModeDecisionContext ctx;
        static BlkStruct blk;
        static BlockGeom geom;
        int c, i;
        for (c = 0; c < 8; ++c) {
            int sel = c % 4;
            svtd_set_geom(&geom, sel);
            memset(&ctx, 0, sizeof(ctx));
            ctx.blk_geom = &geom;
            ctx.blk_ptr = &blk;
            ctx.blk_org_x = (int32_t)(c * 8);
            ctx.blk_org_y = (int32_t)(c * 4);
            ctx.fixed_partition = (uint8_t)(c % 2);
            memset(&pic8, 0, sizeof(pic8));
            memset(&pic16, 0, sizeof(pic16));
            memset(y8, 0, sizeof(y8));
            memset(u8, 0, sizeof(u8));
            memset(v8, 0, sizeof(v8));
            memset(y8n, 0, sizeof(y8n));
            memset(u8n, 0, sizeof(u8n));
            memset(v8n, 0, sizeof(v8n));
            for (i = 0; i < 64 * 80; ++i) y16[i] = (uint16_t)(100 + (i * 7 + c) % 900);
            for (i = 0; i < 32 * 40; ++i) {
                u16[i] = (uint16_t)(50 + (i * 5 + c) % 400);
                v16[i] = (uint16_t)(150 + (i * 3 + c) % 400);
            }
            pic8.y_buffer = y8;
            pic8.u_buffer = u8;
            pic8.v_buffer = v8;
            pic8.y_stride = 80;
            pic8.u_stride = 40;
            pic8.v_stride = 40;
            pic8.y_buffer_bit_inc = y8n;
            pic8.u_buffer_bit_inc = u8n;
            pic8.v_buffer_bit_inc = v8n;
            pic8.y_stride_bit_inc = 80;
            pic8.u_stride_bit_inc = 40;
            pic8.v_stride_bit_inc = 40;
            pic16.y_buffer = (uint8_t*)y16;
            pic16.u_buffer = (uint8_t*)u16;
            pic16.v_buffer = (uint8_t*)v16;
            pic16.y_stride = 80;
            pic16.u_stride = 40;
            pic16.v_stride = 40;
            svtd_pcs.ppcs = &svtd_ppcs;
            svtd_ppcs.is_ref = 0;
            svtd_ppcs.enc_dec_ptr = &svtd_encdec;
            svtd_encdec.recon_pic = &pic8;
            svtd_encdec.recon_pic_16bit = &pic16;
            blk.recon_tmp = &pic16;
            convert_md_recon_16bit_to_8bit(&svtd_pcs, &ctx);
            printf("cnv %d %u %u", c, (int)geom.bwidth, ctx.fixed_partition);
            svtd_print_bytes(y8, (int)geom.bwidth * (int)geom.bheight);
            svtd_print_bytes(u8, (int)geom.bwidth_uv * (int)geom.bheight_uv);
            svtd_print_bytes(v8, (int)geom.bwidth_uv * (int)geom.bheight_uv);
            printf("\n");
        }
    }

    return 0;
}

// ---------------------------------------------------------------------------
// Threaded-wall stubs (see the shim declarations): the full_loop walls are
// the named park; the stubs record the call count so the staging walks'
// own writes (the golden) stay observable. The counters are defined before
// main().
// ---------------------------------------------------------------------------

void full_loop_core(PictureControlSet* pcs, ModeDecisionContext* ctx,
                    ModeDecisionCandidateBuffer* cand_bf, EbPictureBufferDesc* input_pic,
                    void* loc) {
    (void)pcs; (void)ctx; (void)cand_bf; (void)input_pic; (void)loc;
    ++svtd_fl_calls;
}

void full_loop_core_pd0(PictureControlSet* pcs, ModeDecisionContext* ctx,
                        ModeDecisionCandidateBuffer* cand_bf, EbPictureBufferDesc* input_pic,
                        uint32_t input_origin_index, uint32_t blk_origin_index) {
    (void)pcs; (void)ctx; (void)cand_bf; (void)input_pic;
    (void)input_origin_index; (void)blk_origin_index;
    ++svtd_fl_pd0_calls;
}

void full_loop_core_light_pd1(PictureControlSet* pcs, ModeDecisionContext* ctx,
                              ModeDecisionCandidateBuffer* cand_bf, EbPictureBufferDesc* input_pic,
                              void* loc) {
    (void)pcs; (void)ctx; (void)cand_bf; (void)input_pic; (void)loc;
    ++svtd_fl_lpd1_calls;
}

void update_intra_chroma_mode(PictureControlSet* pcs, ModeDecisionContext* ctx,
                              ModeDecisionCandidateBuffer* cand_bf) {
    (void)pcs; (void)ctx; (void)cand_bf;
    ++svtd_ucm_calls;
}
