// Test-only C bridge: compiles pinned vendor rd_cost.c directly and exposes a
// small fixture driver for golden_intra_fast_cost (Slice B0).
#include <stdint.h>
#include <string.h>

#include "../../third_party/SVT-AV1/Source/Lib/Codec/rd_cost.c"
#include "svt_intra_fast_cost_gen.c"

static MdRateEstimationContext g_rate;
static PictureControlSet g_pcs;
static PictureParentControlSet g_ppcs;
static SequenceControlSet g_scs;
static BlkStruct g_blk;
static BlockGeom g_geom;
static ModeDecisionCandidate g_cand;
static ModeDecisionCandidateBuffer g_bf;
static ModeDecisionContext g_ctx;
static int g_ready = 0;

void cusv1_b0_vendor_init(void) {
    memset(&g_rate, 0, sizeof(g_rate));
    memset(&g_pcs, 0, sizeof(g_pcs));
    memset(&g_ppcs, 0, sizeof(g_ppcs));
    memset(&g_scs, 0, sizeof(g_scs));
    memset(&g_blk, 0, sizeof(g_blk));
    memset(&g_geom, 0, sizeof(g_geom));
    memset(&g_cand, 0, sizeof(g_cand));
    memset(&g_bf, 0, sizeof(g_bf));
    memset(&g_ctx, 0, sizeof(g_ctx));
    for (int i = 0; i < KF_MODE_CONTEXTS; ++i) {
        for (int j = 0; j < KF_MODE_CONTEXTS; ++j) {
            svt_aom_get_syntax_rate_from_cdf(g_rate.y_mode_fac_bits[i][j],
                                              svt_aom_default_kf_y_mode_cdf[i][j], NULL);
        }
    }
    for (int d = 0; d < DIRECTIONAL_MODES; ++d) {
        svt_aom_get_syntax_rate_from_cdf(g_rate.angle_delta_fac_bits[d],
                                          default_angle_delta_cdf[d], NULL);
    }
    g_pcs.ppcs = &g_ppcs;
    g_pcs.scs = &g_scs;
    g_pcs.slice_type = I_SLICE;
    g_ppcs.scs = &g_scs;
    g_ppcs.slice_type = I_SLICE;
    g_ppcs.frm_hdr.allow_screen_content_tools = 0;
    g_ppcs.frm_hdr.allow_intrabc = 0;
    g_ppcs.frm_hdr.skip_mode_params.skip_mode_flag = 0;
    g_scs.seq_header.filter_intra_level = 0;
    g_scs.encoder_bit_depth = 8;
    g_ctx.md_rate_est_ctx = &g_rate;
    g_ctx.blk_ptr = &g_blk;
    g_ctx.blk_geom = &g_geom;
    g_ctx.skip_mode_ctx = 0;
    g_ctx.is_inter_ctx = 0;
    g_ctx.approx_inter_rate = 0;
    g_ctx.has_uv = 0;
    g_bf.cand = &g_cand;
    g_ready = 1;
}

uint64_t cusv1_b0_vendor_cost(int bsize, int mode, int angle_delta, int top_ctx, int left_ctx,
                               uint64_t luma_distortion, uint64_t lambda, uint32_t* rate_out) {
    if (!g_ready) cusv1_b0_vendor_init();
    g_geom.bsize = (BlockSize)bsize;
    g_cand.block_mi.mode = (PredictionMode)mode;
    g_cand.block_mi.angle_delta[PLANE_TYPE_Y] = (int8_t)angle_delta;
    g_cand.block_mi.angle_delta[PLANE_TYPE_UV] = 0;
    g_cand.block_mi.filter_intra_mode = FILTER_INTRA_MODES;
    g_cand.block_mi.use_intrabc = 0;
    g_cand.palette_info = NULL;
    g_cand.palette_size[0] = 0;
    g_cand.palette_size[1] = 0;
    g_ctx.intra_luma_top_ctx = (uint8_t)top_ctx;
    g_ctx.intra_luma_left_ctx = (uint8_t)left_ctx;
    g_bf.fast_luma_rate = 0;
    g_bf.fast_chroma_rate = 0;
    const uint64_t cost = svt_aom_intra_fast_cost(&g_pcs, &g_ctx, &g_bf, lambda, luma_distortion);
    if (rate_out) *rate_out = g_bf.fast_luma_rate;
    return cost;
}
