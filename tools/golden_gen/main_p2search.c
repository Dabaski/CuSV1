// main_p2search.c - the G4c/G4d independent-oracle golden driver for the l5
// subpel search surface (mcomp.c subpel helpers + the two subpel trees,
// av1me.c OBMC subpel + search_step_table), plus the l6 md_subpel_search
// golden rows (the tree result on the params MD derives for a fixture).
// Includes svt_p2search_gen.c (single TU) so the EXPECTED VALUES come from the
// COMPILED SVT C, never from the port.
//
// Every fixture value is a pure function of the row's own scalar fields (NO
// sequence-coupled RNG), and every row carries ALL its scalar inputs, so the
// replay test src/l5_motion/tests/test_p2search_golden.cpp rebuilds the
// identical call from the line alone. The committed expected_p2search.txt is
// the verbatim stdout of this program (ASCII, LF).
//
// SHARED SCAFFOLDING (mirrored verbatim in the port tests): the plane fills
// and the variance vtable members are INPUTS to the extracted searches, so
// both sides must supply the same arithmetic. The variance shims (vf/svf/ovf/
// osvf) are plain deterministic functions of the block dims and the subpel
// offsets; the upsampled predictor is an INJECTED callable (l12 owns the real
// predictor): the golden pins tree arithmetic, not the upsampled predictor.
#include <stdio.h>

#include "svt_p2search_gen.c"

// ---------------------------------------------------------------------------
// Shared scaffolding formulas (mirrored verbatim in the port tests).
// ---------------------------------------------------------------------------

static uint8_t svtd_pixel(int index, uint32_t salt) {
    uint32_t v = (uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (uint8_t)(v & 0xFF);
}

#define SRC_STRIDE 128
#define SRC_BIG_STRIDE 256
#define REF_STRIDE 1024
#define REF_CX 512
#define REF_CY 512

static uint8_t svtd_src[SRC_STRIDE * 128];
static uint8_t svtd_src_big[SRC_BIG_STRIDE * 256];
static uint8_t svtd_ref[REF_STRIDE * 1024];
static uint8_t svtd_ref_match[REF_STRIDE * 1024];

static int32_t svtd_wsrc[MAX_SB_SQUARE];
static int32_t svtd_mask[MAX_SB_SQUARE];

static int svtd_mvjcost[4];
static int svtd_mvcost_y[MV_UPP - MV_LOW + 1];
static int svtd_mvcost_x[MV_UPP - MV_LOW + 1];
static const int* svtd_mvcost_stack[2];

static AomVarianceFnPtr svtd_vfp;

// The variance shims read the block dims from these globals (the reference
// vtable is instantiated per block size).
static int svtd_w;
static int svtd_h;

static uint32_t svtd_vf(const uint8_t* a, int as, const uint8_t* b, int bs, unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < svtd_h; ++r) {
        for (c = 0; c < svtd_w; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

static uint32_t svtd_svf(const uint8_t* a, int as, int xo, int yo, const uint8_t* b, int bs, unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < svtd_h; ++r) {
        for (c = 0; c < svtd_w; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (uint32_t)(d * d);
        }
    }
    sum += (uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

static uint32_t svtd_ovf(const uint8_t* pred, int ps, const int32_t* wsrc, const int32_t* msk, unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < svtd_h; ++r) {
        for (c = 0; c < svtd_w; ++c) {
            const int i = r * svtd_w + c;
            const int d = (int)pred[r * ps + c] - (int)(((uint32_t)(wsrc[i] + msk[i])) & 0xFFu);
            sum += (uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

static uint32_t svtd_osvf(const uint8_t* pred, int ps, int xo, int yo, const int32_t* wsrc, const int32_t* msk,
                          unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < svtd_h; ++r) {
        for (c = 0; c < svtd_w; ++c) {
            const int i = r * svtd_w + c;
            const int d = (int)pred[r * ps + c] - (int)(((uint32_t)(wsrc[i] + msk[i])) & 0xFFu);
            sum += (uint32_t)(d * d);
        }
    }
    sum += (uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

// The injected upsampled predictor (the reference's rtcd callable): a
// deterministic function of the ref window and the subpel offsets.
void svt_aom_upsampled_pred(MacroBlockD* xd, const struct AV1Common* const cm, int mi_row, int mi_col,
                            const Mv* const mv, uint8_t* comp_pred, int width, int height, int subpel_x_q3,
                            int subpel_y_q3, const uint8_t* ref, int ref_stride, int subpel_search) {
    int r, c;
    (void)xd;
    (void)cm;
    (void)mi_row;
    (void)mi_col;
    (void)mv;
    for (r = 0; r < height; ++r) {
        for (c = 0; c < width; ++c) {
            const uint32_t v = (uint32_t)ref[r * ref_stride + c] * 5u + (uint32_t)(subpel_x_q3 * 17) +
                (uint32_t)(subpel_y_q3 * 29) + (uint32_t)(subpel_search * 7) + (uint32_t)(r * 13) + (uint32_t)(c * 11);
            comp_pred[r * width + c] = (uint8_t)(v & 0xFFu);
        }
    }
}

static void svtd_init(void) {
    int i;
    for (i = 0; i < SRC_STRIDE * 128; ++i) svtd_src[i] = svtd_pixel(i, 0x1234567u);
    for (i = 0; i < SRC_BIG_STRIDE * 256; ++i) svtd_src_big[i] = svtd_pixel(i, 0x1234567u);
    for (i = 0; i < REF_STRIDE * 1024; ++i) svtd_ref[i] = svtd_pixel(i, 0x89ABCDEu);
    memcpy(svtd_ref_match, svtd_ref, sizeof(svtd_ref));
    // The matched fixture: the ref plane at the origin equals the 64x64 src
    // block pixel-for-pixel, so the fullpel center error at mv (0,0) is 0.
    {
        int r, c;
        for (r = 0; r < 64; ++r)
            for (c = 0; c < 64; ++c)
                svtd_ref_match[(REF_CY + r) * REF_STRIDE + REF_CX + c] = svtd_src[(16 + r) * SRC_STRIDE + 16 + c];
    }
    for (i = 0; i < MAX_SB_SQUARE; ++i) {
        svtd_wsrc[i] = (int32_t)(((i * 37 + 11) % 509) - 254);
        svtd_mask[i] = (int32_t)(((i * 53 + 7) % 1024) - 512);
    }
    svtd_mvjcost[0] = 1296;
    svtd_mvjcost[1] = 1721;
    svtd_mvjcost[2] = 1721;
    svtd_mvjcost[3] = 2146;
    for (i = MV_LOW; i <= MV_UPP; ++i) {
        const int a = ABS(i);
        svtd_mvcost_y[i - MV_LOW] = 1024 + a * 3 + ((a * a) >> 6);
        svtd_mvcost_x[i - MV_LOW] = 987 + a * 2 + ((a * a) >> 7);
    }
    svtd_mvcost_stack[0] = svtd_mvcost_y - MV_LOW;
    svtd_mvcost_stack[1] = svtd_mvcost_x - MV_LOW;
    svtd_vfp.sdf = NULL;
    svtd_vfp.vf = svtd_vf;
    svtd_vfp.vf_hbd_10 = NULL;
    svtd_vfp.svf = svtd_svf;
    svtd_vfp.sdx4df = NULL;
    svtd_vfp.osdf = NULL;
    svtd_vfp.ovf = svtd_ovf;
    svtd_vfp.osvf = svtd_osvf;
}

static const uint8_t* svtd_ref_base(int scenario) {
    return (scenario ? svtd_ref_match : svtd_ref) + REF_CY * REF_STRIDE + REF_CX;
}

static const uint8_t* svtd_src_base(void) { return svtd_src + 16 * SRC_STRIDE + 16; }

// Blocks wider or taller than 112 pixels (the three 64x128/128x64/128x128
// superblock sizes) use the 256-wide src plane; the 128-wide plane's block
// origin at (16,16) only fits 112 pixels. The ref plane is big enough for
// every size at the (512,512) origin.
static int svtd_src_is_big(int w, int h) { return w > 112 || h > 112; }
static const uint8_t* svtd_src_base_for(int w, int h) {
    return svtd_src_is_big(w, h) ? svtd_src_big + 16 * SRC_BIG_STRIDE + 16 : svtd_src_base();
}
static int svtd_src_stride_for(int w, int h) { return svtd_src_is_big(w, h) ? SRC_BIG_STRIDE : SRC_STRIDE; }

static void svtd_fill_var(SUBPEL_SEARCH_VAR_PARAMS* vp, int scenario, int w, int h, int sst, int bias) {
    static svt_buf_2d refb;
    static svt_buf_2d srcb;
    svtd_w = w;
    svtd_h = h;
    memset(vp, 0, sizeof(*vp));
    vp->vfp = &svtd_vfp;
    vp->subpel_search_type = (SUBPEL_SEARCH_TYPE)sst;
    refb.buf = (uint8_t*)svtd_ref_base(scenario);
    refb.width = REF_STRIDE;
    refb.height = 1024;
    refb.stride = REF_STRIDE;
    srcb.buf = (uint8_t*)svtd_src_base_for(w, h);
    srcb.width = svtd_src_stride_for(w, h);
    srcb.height = svtd_src_stride_for(w, h);
    srcb.stride = svtd_src_stride_for(w, h);
    vp->ms_buffers.ref = &refb;
    vp->ms_buffers.src = &srcb;
    vp->w = w;
    vp->h = h;
    vp->bias_fp = bias;
}

static void svtd_fill_mv_cost(svt_mv_cost_param* mcp, const Mv* ref, int epb, int ctype, int earlyth) {
    memset(mcp, 0, sizeof(*mcp));
    mcp->ref_mv = ref;
    mcp->full_ref_mv = *ref;
    mcp->mv_cost_type = (MV_COST_TYPE)ctype;
    mcp->mvjcost = svtd_mvjcost;
    mcp->mvcost[0] = svtd_mvcost_stack[0];
    mcp->mvcost[1] = svtd_mvcost_stack[1];
    mcp->error_per_bit = epb;
    mcp->early_exit_th = earlyth;
}

// Fill the SUBPEL_MOTION_SEARCH_PARAMS common part; scenario selects the ref
// plane, the src plane is fixed at svtd_src_base().
static void svtd_fill_msp(SUBPEL_MOTION_SEARCH_PARAMS* p, int scenario, int refx, int refy, int epb, int ctype,
                          int earlyth, int bias, int w, int h, int sst) {
    static Mv         refmv;
    static svt_mv_cost_param mcp;
    memset(p, 0, sizeof(*p));
    refmv.x = (int16_t)refx;
    refmv.y = (int16_t)refy;
    svtd_fill_mv_cost(&mcp, &refmv, epb, ctype, earlyth);
    p->mv_cost_params = mcp;
    svtd_fill_var(&p->var_params, scenario, w, h, sst, bias);
}

static Mv svtd_mk_mv(int x, int y) {
    Mv m;
    m.x = (int16_t)x;
    m.y = (int16_t)y;
    return m;
}

// One golden row: the token followed by its decimal values. Every output is a
// non-negative 32-bit integer (< 2^31); using one uniform emitter keeps the
// token/column count of every family trivially auditable.
static void svtd_emit(const char* token, const long long* v, int n) {
    int i;
    printf("%s", token);
    for (i = 0; i < n; ++i) printf(" %lld", v[i]);
    printf("\n");
}

// ===========================================================================
// G4c helper rows
// ===========================================================================

// g4c_uppred: svt_upsampled_pref_error.
static void emit_uppred(int scenario, int mvx, int mvy, int w, int h, int sst) {
    MacroBlockD              xd;
    SUBPEL_SEARCH_VAR_PARAMS vp;
    Mv                       mv = svtd_mk_mv(mvx, mvy);
    unsigned int             sse = 0;
    int                      ret;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    svtd_fill_var(&vp, scenario, w, h, sst, 0);
    ret = svt_upsampled_pref_error(&xd, NULL, &mv, &vp, &sse);
    {
        const long long v[] = {scenario, mvx, mvy, w, h, sst, ret, (long long)sse};
        svtd_emit("g4c_uppred", v, 8);
    }
}

// g4c_upsetup: svt_upsampled_setup_center_error.
static void emit_upsetup(int scenario, int mvx, int mvy, int w, int h, int refx, int refy, int epb, int ctype) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       mv = svtd_mk_mv(mvx, mvy);
    Mv                       ref = svtd_mk_mv(refx, refy);
    unsigned int             distortion = 0;
    unsigned int             ret;
    svtd_fill_var(&vp, scenario, w, h, USE_4_TAPS, 0);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, 1020);
    ret = svt_upsampled_setup_center_error(&mv, &vp, &mcp, &distortion);
    {
        const long long v[] = {scenario, mvx, mvy, w, h, refx, refy, epb, ctype, (long long)ret,
                               (long long)distortion};
        svtd_emit("g4c_upsetup", v, 11);
    }
}

// g4c_cbf: svt_check_better_fast. tune_pct != 0 probes the raw candidate cost
// first and sets the initial besterr to tune_pct% of it (a bias-discriminating
// fixture); tune_pct == 0 uses best0 as given.
static void emit_cbf(int scenario, int tx, int ty, int bx, int by, unsigned best0, int refx, int refy, int epb,
                     int ctype, int earlyth, int bias, int is_scaled, int w, int h, int sst, int cmin, int cmax,
                     int rmin, int rmax, int tune_pct) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    int                      hbm = 0;
    unsigned int             ret;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, earlyth);
    if (tune_pct != 0) {
        Mv           pbest = best_mv;
        unsigned int pbes = (unsigned int)~0u;
        unsigned int psse = 0;
        int          pdist = 0, phbm = 0;
        const unsigned int probe = svt_check_better_fast(&xd, NULL, &this_mv, &pbest, &lim, &vp, &mcp, &pbes, &psse,
                                                         &pdist, &phbm, is_scaled);
        if (probe != (unsigned int)INT_MAX) {
            best0 = (unsigned)(((uint64_t)probe * (uint64_t)tune_pct) / 100u);
            besterr = best0;
            best_mv = svtd_mk_mv(bx, by);
        }
    }
    ret = svt_check_better_fast(&xd, NULL, &this_mv, &best_mv, &lim, &vp, &mcp, &besterr, &sse1, &distortion, &hbm,
                                is_scaled);
    {
        const long long v[] = {scenario, tx, ty, bx, by, (long long)best0, 0, 0, 0, refx, refy, epb, ctype, earlyth,
                               bias, is_scaled, w, h, sst, cmin, cmax, rmin, rmax, (long long)ret, (long long)best_mv.x,
                               (long long)best_mv.y, (long long)besterr, (long long)sse1, (long long)distortion, hbm};
        svtd_emit("g4c_cbf", v, 30);
    }
}

// g4c_cb: svt_check_better (always the upsampled-pref path; no is_scaled).
static void emit_cb(int scenario, int tx, int ty, int bx, int by, unsigned best0, int refx, int refy, int epb,
                    int ctype, int bias, int w, int h, int sst, int cmin, int cmax, int rmin, int rmax,
                    int tune_pct) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    int                      is_better = 0;
    unsigned int             ret;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, 1020);
    if (tune_pct != 0) {
        Mv           pbest = best_mv;
        unsigned int pbes = (unsigned int)~0u;
        unsigned int psse = 0;
        int          pdist = 0, pbetter = 0;
        const unsigned int probe = svt_check_better(&xd, NULL, &this_mv, &pbest, &lim, &vp, &mcp, &pbes, &psse,
                                                    &pdist, &pbetter);
        if (probe != (unsigned int)INT_MAX) {
            best0 = (unsigned)(((uint64_t)probe * (uint64_t)tune_pct) / 100u);
            besterr = best0;
            best_mv = svtd_mk_mv(bx, by);
        }
    }
    ret = svt_check_better(&xd, NULL, &this_mv, &best_mv, &lim, &vp, &mcp, &besterr, &sse1, &distortion, &is_better);
    {
        const long long v[] = {scenario, tx, ty, bx, by, (long long)best0, 0, 0, 0, refx, refy, epb, ctype, bias,
                               w, h, sst, cmin, cmax, rmin, rmax, (long long)ret, (long long)best_mv.x,
                               (long long)best_mv.y, (long long)besterr, (long long)sse1, (long long)distortion,
                               is_better};
        svtd_emit("g4c_cb", v, 28);
    }
}

// g4c_flc: svt_first_level_check (returns the diag step; writes the best state).
static void emit_flc(int scenario, int tx, int ty, int hstep, int bx, int by, unsigned best0, int refx, int refy,
                     int epb, int ctype, int bias, int w, int h, int sst, int cmin, int cmax, int rmin, int rmax) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    Mv                       diag;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, 1020);
    diag = svt_first_level_check(&xd, NULL, this_mv, &best_mv, hstep, &lim, &vp, &mcp, &besterr, &sse1, &distortion);
    {
        const long long v[] = {scenario, tx, ty, hstep, bx, by, (long long)best0, 0, 0, refx, refy, epb, ctype, bias,
                               w, h, sst, cmin, cmax, rmin, rmax, (long long)diag.x, (long long)diag.y,
                               (long long)best_mv.x, (long long)best_mv.y, (long long)besterr, (long long)sse1,
                               (long long)distortion};
        svtd_emit("g4c_flc", v, 28);
    }
}

// g4c_slc2: svt_second_level_check_v2 (void).
static void emit_slc2(int scenario, int tx, int ty, int dx, int dy, int bx, int by, unsigned best0, int refx, int refy,
                      int epb, int ctype, int bias, int w, int h, int sst, int cmin, int cmax, int rmin, int rmax,
                      int is_scaled) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       diag = svtd_mk_mv(dx, dy);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, 1020);
    svt_second_level_check_v2(&xd, NULL, this_mv, diag, &best_mv, &lim, &vp, &mcp, &besterr, &sse1, &distortion,
                              is_scaled);
    {
        const long long v[] = {scenario, tx, ty, dx, dy, bx, by, (long long)best0, 0, 0, refx, refy, epb, ctype,
                               bias, w, h, sst, cmin, cmax, rmin, rmax, is_scaled, (long long)best_mv.x,
                               (long long)best_mv.y, (long long)besterr, (long long)sse1, (long long)distortion};
        svtd_emit("g4c_slc2", v, 28);
    }
}

// g4c_flcf: first_level_check_fast (returns the diag step).
static void emit_flcf(int scenario, int tx, int ty, int hstep, int bx, int by, unsigned best0, unsigned orgerr,
                      int refx, int refy, int epb, int ctype, int earlyth, int bias, int is_scaled, int w, int h,
                      int sst, int cmin, int cmax, int rmin, int rmax) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    Mv                       diag;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, earlyth);
    diag = first_level_check_fast(&xd, NULL, this_mv, &best_mv, hstep, &lim, &vp, &mcp, &besterr, orgerr, &sse1,
                                  &distortion, is_scaled);
    {
        const long long v[] = {scenario, tx, ty, hstep, bx, by, (long long)best0, (long long)orgerr, 0, 0, refx, refy,
                               epb, ctype, earlyth, bias, is_scaled, w, h, sst, cmin, cmax, rmin, rmax,
                               (long long)diag.x, (long long)diag.y, (long long)best_mv.x, (long long)best_mv.y,
                               (long long)besterr, (long long)sse1, (long long)distortion};
        svtd_emit("g4c_flcf", v, 31);
    }
}

// g4c_slcf: second_level_check_fast (void).
static void emit_slcf(int scenario, int tx, int ty, int hstep, int dx, int dy, int bx, int by, unsigned best0,
                      int refx, int refy, int epb, int ctype, int earlyth, int bias, int is_scaled, int w, int h,
                      int sst, int cmin, int cmax, int rmin, int rmax) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       diag = svtd_mk_mv(dx, dy);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, earlyth);
    second_level_check_fast(&xd, NULL, this_mv, diag, &best_mv, hstep, &lim, &vp, &mcp, &besterr, &sse1, &distortion,
                            is_scaled);
    {
        const long long v[] = {scenario, tx, ty, hstep, dx, dy, bx, by, (long long)best0, 0, 0, refx, refy, epb,
                               ctype, earlyth, bias, is_scaled, w, h, sst, cmin, cmax, rmin, rmax,
                               (long long)best_mv.x, (long long)best_mv.y, (long long)besterr, (long long)sse1,
                               (long long)distortion};
        svtd_emit("g4c_slcf", v, 30);
    }
}

// g4c_tlcf: two_level_checks_fast (void).
static void emit_tlcf(int scenario, int tx, int ty, int hstep, int iters, int bx, int by, unsigned best0,
                      unsigned orgerr, int refx, int refy, int epb, int ctype, int earlyth, int bias, int is_scaled,
                      int w, int h, int sst, int cmin, int cmax, int rmin, int rmax) {
    SUBPEL_SEARCH_VAR_PARAMS vp;
    svt_mv_cost_param        mcp;
    Mv                       ref = svtd_mk_mv(refx, refy);
    Mv                       this_mv = svtd_mk_mv(tx, ty);
    Mv                       best_mv = svtd_mk_mv(bx, by);
    SubpelMvLimits           lim;
    unsigned int             besterr = best0;
    unsigned int             sse1 = 0;
    int                      distortion = 0;
    MacroBlockD              xd;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    lim.col_min = cmin;
    lim.col_max = cmax;
    lim.row_min = rmin;
    lim.row_max = rmax;
    svtd_fill_var(&vp, scenario, w, h, sst, bias);
    svtd_fill_mv_cost(&mcp, &ref, epb, ctype, earlyth);
    two_level_checks_fast(&xd, NULL, this_mv, &best_mv, hstep, &lim, &vp, &mcp, &besterr, orgerr, &sse1, &distortion,
                          iters, is_scaled);
    {
        const long long v[] = {scenario, tx, ty, hstep, iters, bx, by, (long long)best0, (long long)orgerr, 0, 0, refx,
                               refy, epb, ctype, earlyth, bias, is_scaled, w, h, sst, cmin, cmax, rmin, rmax,
                               (long long)best_mv.x, (long long)best_mv.y, (long long)besterr, (long long)sse1,
                               (long long)distortion};
        svtd_emit("g4c_tlcf", v, 30);
    }
}

// ===========================================================================
// G4c tree rows (the two mcomp trees) and the l6 md_subpel_search rows
// ===========================================================================

static void svtd_ictx_reset(ModeDecisionContext* ctx) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->pd_pass = PD_PASS_0;
}

// Common tree call. ictx_mode: 0 NULL, 1 nonnull SPEL_ME pd0, 2 nonnull
// SPEL_ME pd1 (mvp-skip arm), 3 nonnull SPEL_PME.
static void emit_tree(const char* token, int pruned, int scenario, int bsize, int startx, int starty, int allow_hp,
                      int forced_stop, int iters, int predvar, int absmult, int rounddev, int skipdiag, int bias,
                      int refx, int refy, int epb, int ctype, int earlyth, int lridx, int ictx_mode, int mvp_th,
                      int hp_mv_th, int bfpdist, int mvp_idx, int mvpx, int mvpy, int fpme_init) {
    static SUBPEL_MOTION_SEARCH_PARAMS msp;
    static ModeDecisionContext         ctx;
    MacroBlockD                        xd;
    Mv                                 start_mv = svtd_mk_mv(startx, starty);
    Mv                                 best_mv;
    Mv                                 ref_mv;
    int                                distortion = 0;
    unsigned int                       sse1 = 0;
    int                                besterr;
    int                                w = block_size_wide[bsize];
    int                                h = block_size_high[bsize];
    const int                          lr = lridx >> 2;
    const int                          rr = lridx & 3;
    memset(&xd, 0, sizeof(xd));
    xd.mi_row = 3;
    xd.mi_col = 5;
    svtd_fill_msp(&msp, scenario, refx, refy, epb, ctype, earlyth, bias, w, h, USE_4_TAPS);
    msp.allow_hp = allow_hp;
    msp.forced_stop = (SUBPEL_FORCE_STOP)forced_stop;
    msp.iters_per_step = iters;
    msp.pred_variance_th = predvar;
    msp.abs_th_mult = (uint8_t)absmult;
    msp.round_dev_th = rounddev;
    msp.skip_diag_refinement = (uint8_t)skipdiag;
    msp.search_stage = (ictx_mode == 3) ? SPEL_PME : SPEL_ME;
    msp.list_idx = (uint8_t)lr;
    msp.ref_idx = (uint8_t)rr;
    msp.mv_limits.col_min = -1024;
    msp.mv_limits.col_max = 1024;
    msp.mv_limits.row_min = -1024;
    msp.mv_limits.row_max = 1024;
    if (ictx_mode != 0) {
        svtd_ictx_reset(&ctx);
        ctx.pd_pass = (ictx_mode == 2) ? PD_PASS_1 : PD_PASS_0;
        ctx.md_subpel_me_ctrls.mvp_th = (uint8_t)mvp_th;
        ctx.md_subpel_me_ctrls.hp_mv_th = hp_mv_th;
        ctx.best_fp_mvp_idx[lr][rr] = (uint16_t)mvp_idx;
        ctx.best_fp_mvp_dist[lr][rr] = (uint32_t)bfpdist;
        ctx.fp_me_dist[lr][rr] = (uint32_t)fpme_init;
        ctx.mvp_array[lr][rr][mvp_idx] = svtd_mk_mv(mvpx, mvpy);
    }
    ref_mv.x = (int16_t)refx;
    ref_mv.y = (int16_t)refy;
    best_mv = start_mv;
    if (pruned) {
        besterr = svt_av1_find_best_sub_pixel_tree_pruned(ictx_mode ? &ctx : NULL, &xd, NULL, &msp, start_mv, &best_mv,
                                                          &distortion, &sse1, (BlockSize)bsize);
    } else {
        besterr = svt_av1_find_best_sub_pixel_tree(ictx_mode ? &ctx : NULL, &xd, NULL, &msp, start_mv, &best_mv,
                                                   &distortion, &sse1, (BlockSize)bsize);
    }
    {
        unsigned int fpme_after = 0;
        if (ictx_mode != 0) fpme_after = ctx.fp_me_dist[lr][rr];
        (void)ref_mv;
        {
            const long long v[] = {scenario, bsize, startx, starty, allow_hp, forced_stop, iters, predvar, absmult,
                                   rounddev, skipdiag, bias, refx, refy, epb, ctype, earlyth, -1024, 1024, -1024,
                                   1024, lridx, ictx_mode, mvp_th, hp_mv_th, bfpdist, mvp_idx, mvpx, mvpy,
                                   (long long)fpme_init, (long long)besterr, (long long)best_mv.x,
                                   (long long)best_mv.y, (long long)distortion, (long long)sse1,
                                   (long long)fpme_after};
            svtd_emit(token, v, 36);
        }
    }
}

// g4c_mdc: the tree result on the exact params the l6 md_subpel_search
// derivation produces for the fixture. blk_org_x/y select the src/ref block
// origin; scenario 1 (matched) is only used at origin (0,0).
static void emit_mdc(int scenario, int bsize, int blk_org_x, int blk_org_y, int me_mvx, int me_mvy, int allow_hp,
                     int forced_stop, int iters, int predvar, int absmult, int rounddev, int ctrls_skipdiag,
                     int ctx_skipdiag, int bias, int sst, int refx, int refy, int epb, int sq_size, int mi_row,
                     int mi_col, int cm_mi_rows, int cm_mi_cols) {
    static SUBPEL_MOTION_SEARCH_PARAMS msp;
    MacroBlockD                        xd;
    MvLimits                           raw_lim;
    Mv                                 ref_mv = svtd_mk_mv(refx, refy);
    Mv                                 me_mv;
    Mv                                 best_mv;
    Mv                                 start_mv;
    int                                distortion = 0;
    unsigned int                       sse1 = 0;
    int                                besterr;
    const int                          w = block_size_wide[bsize];
    const int                          h = block_size_high[bsize];
    const int                          mi_w = mi_size_wide[bsize];
    const int                          mi_h = mi_size_high[bsize];
    const int                          earlyth = 1020 - (sq_size >> 2);
    const int                          ctype = (ctx_skipdiag >= 3) ? MV_COST_OPT : MV_COST_ENTROPY;
    memset(&xd, 0, sizeof(xd));
    // md_subpel_search derivation (product_coding_loop.c:2462-2578):
    me_mv.x = (int16_t)me_mvx;
    me_mv.y = (int16_t)me_mvy;
    best_mv.x = (int16_t)(me_mv.x >> 3);
    best_mv.y = (int16_t)(me_mv.y >> 3);
    start_mv.x = (int16_t)(best_mv.x * 8);
    start_mv.y = (int16_t)(best_mv.y * 8);
    // raw mv_limits (row/col order as in md_core.cpp), then set_mv_search_range
    // and set_subpel_mv_search_range.
    raw_lim.row_min = -(((mi_row + mi_h) * 4) + 4);
    raw_lim.col_min = -(((mi_col + mi_w) * 4) + 4);
    raw_lim.row_max = (cm_mi_rows - mi_row) * 4 + 4;
    raw_lim.col_max = (cm_mi_cols - mi_col) * 4 + 4;
    svt_av1_set_mv_search_range(&raw_lim, &ref_mv);
    svtd_fill_msp(&msp, scenario, refx, refy, epb, ctype, earlyth, bias, w, h, sst);
    // ref/src buffer origins for the block.
    {
        static svt_buf_2d refb;
        static svt_buf_2d srcb;
        refb.buf = (uint8_t*)(svtd_ref_base(scenario) + blk_org_y * REF_STRIDE + blk_org_x);
        refb.width = REF_STRIDE;
        refb.height = 1024;
        refb.stride = REF_STRIDE;
        srcb.buf = (uint8_t*)(svtd_src_base_for(w, h) + blk_org_y * svtd_src_stride_for(w, h) + blk_org_x);
        srcb.width = svtd_src_stride_for(w, h);
        srcb.height = svtd_src_stride_for(w, h);
        srcb.stride = svtd_src_stride_for(w, h);
        msp.var_params.ms_buffers.ref = &refb;
        msp.var_params.ms_buffers.src = &srcb;
    }
    set_subpel_mv_search_range(&raw_lim, &msp.mv_limits.col_min, &msp.mv_limits.col_max, &msp.mv_limits.row_min,
                               &msp.mv_limits.row_max, &ref_mv);
    msp.allow_hp = allow_hp;
    msp.forced_stop = (SUBPEL_FORCE_STOP)forced_stop;
    msp.iters_per_step = iters;
    msp.pred_variance_th = predvar;
    msp.abs_th_mult = (uint8_t)absmult;
    msp.round_dev_th = rounddev;
    msp.skip_diag_refinement = (uint8_t)ctrls_skipdiag;
    msp.search_stage = SPEL_ME;
    msp.list_idx = 0;
    msp.ref_idx = 0;
    besterr = svt_av1_find_best_sub_pixel_tree_pruned(NULL, &xd, NULL, &msp, start_mv, &best_mv, &distortion, &sse1,
                                                      (BlockSize)bsize);
    {
        const long long v[] = {scenario, bsize, blk_org_x, blk_org_y, me_mvx, me_mvy, allow_hp, forced_stop, iters,
                               predvar, absmult, rounddev, ctrls_skipdiag, ctx_skipdiag, bias, sst, refx, refy, epb,
                               sq_size, mi_row, mi_col, cm_mi_rows, cm_mi_cols, (long long)besterr,
                               (long long)best_mv.x, (long long)best_mv.y, (long long)distortion, (long long)sse1};
        svtd_emit("g4c_mdc", v, 29);
    }
}

// ===========================================================================
// G4d OBMC helper + tree rows
// ===========================================================================

// g4d_obmcpref: upsampled_obmc_pref_error at pre(ref, stride, r, c).
static void emit_obmcpref(int scenario, int w, int h, int sst, int r, int c, int yoff) {
    MacroBlockD    xd;
    const uint8_t* refb = svtd_ref_base(scenario) + yoff;
    Mv             mv = svtd_mk_mv(c, r);
    unsigned int   sse = 0;
    int            ret;
    memset(&xd, 0, sizeof(xd));
    svtd_w = w;
    svtd_h = h;
    ret = (int)upsampled_obmc_pref_error(&xd, NULL, 3, 5, &mv, svtd_mask, &svtd_vfp, svtd_wsrc,
                                         pre(refb, REF_STRIDE, r, c), REF_STRIDE, sp(c), sp(r), w, h, &sse, sst);
    {
        const long long v[] = {scenario, w, h, sst, r, c, yoff, ret, (long long)sse};
        svtd_emit("g4d_obmcpref", v, 9);
    }
}

// g4d_obmcsetup: upsampled_setup_obmc_center_error.
static void emit_obmcsetup(int scenario, int w, int h, int sst, int bx, int by, int mvx, int mvy, int refx, int refy,
                           int epb, int ctype, int lp) {
    MacroBlockD             xd;
    const uint8_t*          yb = svtd_ref_base(scenario);
    Mv                      bestmv = svtd_mk_mv(mvx, mvy);
    Mv                      ref_mv = svtd_mk_mv(refx, refy);
    int                     offset = by * REF_STRIDE + bx;
    int                     distortion = 0;
    unsigned int            sse = 0;
    unsigned int            ret;
    memset(&xd, 0, sizeof(xd));
    svtd_w = w;
    svtd_h = h;
    ret = upsampled_setup_obmc_center_error(&xd, NULL, 3, 5, svtd_mask, &bestmv, &ref_mv, epb, &svtd_vfp, svtd_wsrc, yb,
                                            REF_STRIDE, w, h, offset, svtd_mvjcost, svtd_mvcost_stack, &sse,
                                            &distortion, (uint8_t)lp, sst);
    {
        const long long v[] = {scenario, w, h, sst, bx, by, mvx, mvy, refx, refy, epb, ctype, lp, (long long)ret,
                               (long long)distortion, (long long)sse};
        svtd_emit("g4d_obmcsetup", v, 16);
    }
}

// g4d_obmc: svt_av1_find_best_obmc_sub_pixel_tree_up.
static void emit_obmc(int scenario, int bsize, int is_second, int allow_hp, int forced_stop, int iters, int epb,
                      int lp, int use_accurate, int refx, int refy, int bestx, int besty, int cmin, int cmax,
                      int rmin, int rmax) {
    static ModeDecisionContext ctx;
    static IntraBcContext      x;
    MacroBlockD                xd;
    const int                  w = block_size_wide[bsize];
    const int                  h = block_size_high[bsize];
    Mv                         ref_mv = svtd_mk_mv(refx, refy);
    Mv                         best_mv = svtd_mk_mv(bestx, besty);
    int                        distortion = 0;
    unsigned int               sse1 = 0;
    int                        ret;
    SvtdBlkGeomShim bg;
    memset(&xd, 0, sizeof(xd));
    memset(&ctx, 0, sizeof(ctx));
    memset(&x, 0, sizeof(x));
    svtd_w = w;
    svtd_h = h;
    bg.bsize = (BlockSize)bsize;
    ctx.wsrc_buf = svtd_wsrc;
    ctx.mask_buf = svtd_mask;
    ctx.blk_geom = &bg;
    ctx.approx_inter_rate = (uint8_t)lp;
    x.xd = &xd;
    x.xdplane[0].pre[is_second].buf = (uint8_t*)svtd_ref_base(scenario);
    x.xdplane[0].pre[is_second].stride = REF_STRIDE;
    x.mv_limits.col_min = cmin;
    x.mv_limits.col_max = cmax;
    x.mv_limits.row_min = rmin;
    x.mv_limits.row_max = rmax;
    x.approx_inter_rate = (uint8_t)lp;
    ret = svt_av1_find_best_obmc_sub_pixel_tree_up(&ctx, &x, NULL, 3, 5, &best_mv, &ref_mv, allow_hp, epb, &svtd_vfp,
                                                   forced_stop, iters, svtd_mvjcost, svtd_mvcost_stack, &distortion,
                                                   &sse1, is_second, use_accurate);
    {
        const long long v[] = {scenario, bsize, is_second, allow_hp, forced_stop, iters, epb, lp, use_accurate, refx,
                               refy, bestx, besty, cmin, cmax, rmin, rmax, (long long)best_mv.x,
                               (long long)best_mv.y, ret, distortion, (long long)sse1};
        svtd_emit("g4d_obmc", v, 22);
    }
}

// ===========================================================================
// Fixture tables + main
// ===========================================================================

int main(void) {
    int i, j, k;
    static const int mvs[8][2] = {{0, 0}, {4, 2}, {-3, 5}, {8, 0}, {1, -7}, {15, 9}, {40, -24}, {-17, 33}};
    static const int refs[5][2] = {{0, 0}, {8, -8}, {-64, 32}, {17, -19}, {-23, 41}};
    static const int ctypes[6] = {0, 1, 2, 3, 4, 5};

    svtd_init();

    // ---- g4d_step: search_step_table (12 entries, reference order) ----
    for (i = 0; i < 12; ++i) {
        const long long v[] = {i, (long long)search_step_table[i].x, (long long)search_step_table[i].y};
        svtd_emit("g4d_step", v, 3);
    }

    // ---- g4c_uppred: 6 mvs x 6 (w,h,sst) configs ----
    {
        static const int cfgs[7][3] = {{4, 4, 0}, {8, 8, 1}, {16, 16, 2}, {32, 32, 3},
                                       {64, 64, 2}, {8, 16, 0}, {16, 8, 3}};
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 7; ++j)
                emit_uppred((i + j) & 1, mvs[i][0], mvs[i][1], cfgs[j][0], cfgs[j][1], cfgs[j][2]);
    }

    // ---- g4c_upsetup: 2 scenarios x 5 fullpel mvs x 6 cost types ----
    {
        static const int fullmvs[5][2] = {{0, 0}, {8, 0}, {0, -16}, {24, 16}, {-32, 8}};
        static const int cfgs[4][2] = {{8, 8}, {16, 16}, {32, 32}, {64, 64}};
        for (i = 0; i < 2; ++i)
            for (j = 0; j < 5; ++j)
                for (k = 0; k < 6; ++k)
                    emit_upsetup(i, fullmvs[j][0], fullmvs[j][1], cfgs[(j + k) & 3][0], cfgs[(j + k) & 3][1],
                                 refs[j % 5][0], refs[j % 5][1], (k & 1) ? 64 : 512, ctypes[k]);
    }

    // ---- g4c_cbf: check_better_fast ----
    // Fixed-besterr cases (plain entropy / L1 / OPT early-exit / out-of-range).
    {
        static const struct {
            int sc, tx, ty, bx, by;
            unsigned be;
            int ri, epb, ctype, earlyth, bias, scaled;
            int w, h, sst;
        } cases[] = {
            {0, 4, 0, 0, 0, 1000000u, 0, 64, 0, 1020, 0, 0, 16, 16, 2},
            {0, 4, 0, 0, 0, 1000000u, 1, 64, 0, 1020, 0, 1, 16, 16, 2},
            {0, -6, 3, 8, 0, 900000u, 2, 512, 0, 1020, 100, 0, 8, 8, 1},
            {0, -6, 3, 8, 0, 900000u, 2, 512, 0, 1020, 100, 1, 8, 8, 1},
            {1, 4, 0, 0, 0, 1000u, 0, 64, 0, 1020, 0, 0, 16, 16, 0},
            {1, 4, 0, 0, 0, 1000u, 0, 64, 0, 1020, 0, 1, 16, 16, 0},
            {0, 40, 24, 0, 0, 1000u, 3, 64, 4, 1020, 0, 0, 16, 16, 2},
            {0, 40, 24, 0, 0, 1000u, 3, 64, 4, 900, 0, 1, 16, 16, 2},
            {0, 40, 24, 0, 0, 100000000u, 3, 64, 4, 1020, 0, 1, 16, 16, 2},
            {0, 40, 24, 0, 0, 1000u, 3, 64, 4, 0, 0, 0, 16, 16, 2},
            {0, 12, -5, 0, 0, 600000u, 4, 512, 1, 1020, 0, 0, 32, 32, 3},
            {0, 12, -5, 0, 0, 600000u, 4, 512, 1, 1020, 0, 1, 32, 32, 3},
            {0, 4, 0, 0, 0, 700000u, 0, 64, 2, 1020, 0, 0, 16, 16, 2},
            {0, 4, 0, 0, 0, 700000u, 0, 64, 3, 1020, 0, 0, 16, 16, 2},
            {0, 4, 0, 0, 0, 700000u, 0, 64, 5, 1020, 0, 0, 16, 16, 2},
            {0, 8, 8, 0, 0, 100u, 0, 64, 0, 1020, 0, 0, 16, 16, 2},       // out of range (cmin..)
            {0, -8, 8, 8, 0, 100u, 0, 64, 0, 1020, 0, 0, 16, 16, 2},     // in range by exact bound
            {0, 4, 0, 0, 0, 0u, 0, 64, 0, 1020, 0, 0, 16, 16, 2},        // besterr 0: never better
            {0, 0, 0, 0, 0, 1u, 0, 64, 4, 1020, 0, 0, 16, 16, 2},        // this == best
            {1, 1, 1, 0, 0, 100u, 0, 64, 4, 1020, 0, 1, 4, 4, 0},
        };
        for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); ++i) {
            const int cmin = cases[i].tx == 8 ? 9 : -8;
            const int cmax = cases[i].tx == -8 ? -9 : 8;
            emit_cbf(cases[i].sc, cases[i].tx, cases[i].ty, cases[i].bx, cases[i].by, cases[i].be, refs[cases[i].ri][0],
                     refs[cases[i].ri][1], cases[i].epb, cases[i].ctype, cases[i].earlyth, cases[i].bias,
                     cases[i].scaled, cases[i].w, cases[i].h, cases[i].sst, cmin, cmax, -64, 64, 0);
        }
        // Bias-discriminating rows: probe the raw cost, then set best0 to 90%
        // (bias 60 must update where weight 100 would not) or 120% (bias 150
        // must not update where weight 100 would).
        static const int bf[6][4] = {{0, 0, 60, 90},   {0, 0, 150, 120}, {8, 0, 60, 90},
                                     {8, 0, 150, 120}, {0, 0, 0, 110},  {0, 0, 100, 90}};
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 2; ++j)
                emit_cbf(0, 4, 2, bf[i][0], bf[i][1], 0u, 0, 0, (i & 1) ? 512 : 64, 0, 1020, bf[i][2], j, 16, 16, 2,
                         -64, 64, -64, 64, bf[i][3]);
    }

    // ---- g4c_cb: check_better (upsampled path) ----
    {
        static const struct {
            int sc, tx, ty, bx, by;
            unsigned be;
            int ri, epb, ctype, bias, w, h, sst;
        } cases[] = {
            {0, 4, 0, 0, 0, 1000000u, 0, 64, 0, 0, 16, 16, 2},
            {1, 4, 0, 0, 0, 1000000u, 0, 64, 0, 0, 16, 16, 2},
            {0, -6, 3, 8, 0, 900000u, 2, 512, 0, 100, 8, 8, 1},
            {1, -6, 3, 8, 0, 900000u, 2, 512, 0, 100, 8, 8, 1},
            {0, 40, 24, 0, 0, 1000u, 3, 64, 4, 0, 16, 16, 2},
            {0, 40, 24, 0, 0, 1000u, 3, 64, 2, 0, 16, 16, 2},
            {0, 12, -5, 0, 0, 600000u, 4, 512, 1, 0, 32, 32, 3},
            {1, 12, -5, 0, 0, 600000u, 4, 512, 1, 0, 32, 32, 3},
            {0, 8, 8, 0, 0, 100u, 0, 64, 0, 0, 16, 16, 2},
            {0, 4, 0, 0, 0, 0u, 0, 64, 0, 0, 16, 16, 2},
            {0, 0, 0, 0, 0, 1u, 0, 64, 4, 0, 16, 16, 2},
            {1, 1, 1, 0, 0, 100u, 0, 64, 4, 0, 4, 4, 0},
        };
        for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); ++i) {
            const int cmin = cases[i].tx == 8 ? 9 : -8;
            const int cmax = cases[i].tx == -8 ? -9 : 8;
            emit_cb(cases[i].sc, cases[i].tx, cases[i].ty, cases[i].bx, cases[i].by, cases[i].be, refs[cases[i].ri][0],
                    refs[cases[i].ri][1], cases[i].epb, cases[i].ctype, cases[i].bias, cases[i].w, cases[i].h,
                    cases[i].sst, cmin, cmax, -64, 64, 0);
        }
        static const int bf[6][4] = {{0, 0, 60, 90},   {0, 0, 150, 120}, {8, 0, 60, 90},
                                     {8, 0, 150, 120}, {0, 0, 0, 110},  {0, 0, 100, 90}};
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 2; ++j)
                emit_cb(0, 4, 2, bf[i][0], bf[i][1], 0u, 0, 0, (i & 1) ? 512 : 64, 0, bf[i][2], 16, 16, 2, -64, 64,
                        -64, 64, bf[i][3]);
    }

    // ---- g4c_flc: first_level_check ----
    {
        static const int hs[3] = {4, 2, 1};
        for (i = 0; i < 3; ++i)
            for (j = 0; j < 4; ++j) {
                const int bx = (j & 1) ? 8 : 0;
                const int by = (j & 2) ? 8 : 0;
                const unsigned be = (j == 0) ? 400000u : (j == 1) ? 900000u : (j == 2) ? 20000u : 1000000u;
                emit_flc(j & 1, 8, -4, hs[i], bx, by, be, refs[j][0], refs[j][1], (j & 1) ? 512 : 64,
                         (i + j) & 3, 100, 16, 16, 2, -64, 64, -64, 64);
            }
        // tight limits so some cardinal arms are out of range
        for (i = 0; i < 3; ++i)
            emit_flc(1, 0, 0, hs[i], 0, 0, 500000u, 0, 0, 64, 0, 100, 16, 16, 2, -1, 1, -1, 1);
        // bias-discriminating: best0 at 90% of the center cost is not known
        // here, so use a fullpel best at (0,0) with besterr 1: the first
        // check_better's bias is applied to *best_mv (0,0) and weight vs 1
        // cannot pass; use a high besterr row with bias 150 instead.
        for (i = 0; i < 2; ++i)
            emit_flc(i, 4, 2, 2, 0, 0, (i ? 600000u : 900000u), 0, 0, 64, 0, i ? 150 : 60, 16, 16, 2, -64, 64, -64, 64);
    }

    // ---- g4c_slc2: second_level_check_v2 ----
    {
        // this_mv = (0,0), diag steps +-2/+-4; best_mv satisfies the assert.
        static const int ds[4][2] = {{-2, -2}, {2, 2}, {-2, 2}, {2, -2}};
        for (i = 0; i < 4; ++i)
            for (j = 0; j < 2; ++j) {
                const int bx = ds[i][0];
                const int by = ds[i][1];  // best moved to the diagonal corner
                emit_slc2(0, 0, 0, ds[i][0], ds[i][1], bx, by, (j ? 300000u : 900000u), refs[i][0], refs[i][1], 64,
                          0, 100, 16, 16, 2, -16, 16, -16, 16, j);
            }
        // best moved on one axis only (y matches this, x is diag) and the
        // early-return case (best == this).
        for (i = 0; i < 2; ++i) {
            emit_slc2(0, 0, 0, 2, 2, 2, 0, 400000u, 0, 0, 64, 0, 100, 16, 16, 2, -16, 16, -16, 16, i);
            emit_slc2(0, 0, 0, 2, 2, 0, 2, 400000u, 0, 0, 64, 0, 100, 16, 16, 2, -16, 16, -16, 16, i);
            emit_slc2(0, 0, 0, 2, 2, 0, 0, 400000u, 0, 0, 64, 0, 100, 16, 16, 2, -16, 16, -16, 16, i);
        }
        // tight limits: the row/col bias mvs can fall out of range
        for (i = 0; i < 2; ++i)
            emit_slc2(1, 4, 4, 2, 2, 6, 4, 300000u, 0, 0, 64, 4, 100, 16, 16, 2, 5, 7, 3, 5, i);
    }

    // ---- g4c_flcf: first_level_check_fast ----
    {
        static const int hs[3] = {4, 2, 1};
        for (i = 0; i < 3; ++i)
            for (j = 0; j < 4; ++j) {
                const unsigned be = (j == 0) ? 400000u : (j == 1) ? 900000u : (j == 2) ? 20000u : 1000000u;
                emit_flcf(j & 1, 8, -4, hs[i], 0, 0, be, (j & 2) ? 500000u : (unsigned)INT_MAX, refs[j][0], refs[j][1],
                          (j & 1) ? 512 : 64, (i + j) & 3, 1020, 100, j & 1, 16, 16, 2, -64, 64, -64, 64);
            }
        for (i = 0; i < 2; ++i)
            emit_flcf(i, 4, 2, 2, 0, 0, 600000u, (i ? 700000u : (unsigned)INT_MAX), 0, 0, 64, 4, 1020, i ? 150 : 60, i,
                      16, 16, 2, -64, 64, -64, 64);
        // OPT early-exit inside check_better_fast: low besterr vs distortion.
        for (i = 0; i < 2; ++i)
            emit_flcf(0, 4, 2, 4, 0, 0, 1000u, (unsigned)INT_MAX, 0, 0, 64, 4, i ? 1020 : 0, 0, 0, 16, 16, 2, -64, 64,
                      -64, 64);
        for (i = 0; i < 2; ++i)
            emit_flcf(1, 0, 0, 2, 0, 0, 300000u, (unsigned)INT_MAX, 0, 0, 64, 0, 1020, 100, 0, 16, 16, 2, -1, 1, -1, 1);
    }

    // ---- g4c_slcf: second_level_check_fast ----
    {
        // diagonal move (tr != br && tc != bc), horizontal only, vertical only, no move.
        static const int row_best[5][4] = {
            {2, 2, 2, 2},   // best at the diagonal corner (moved both axes)
            {2, 0, 2, 0},   // best moved on x only (y == this.y)
            {0, 2, 0, 2},   // best moved on y only (x == this.x)
            {0, 0, 0, 0},   // best did not move
            {-2, -2, 2, 2}, // negative quadrant corner
        };
        for (i = 0; i < 5; ++i)
            for (j = 0; j < 2; ++j)
                emit_slcf(j, 0, 0, 2, 2, 2, row_best[i][0], row_best[i][1], 400000u, refs[i % 5][0], refs[i % 5][1], 64,
                          (i + j) & 3, 1020, j ? 150 : 60, j, 16, 16, 2, -16, 16, -16, 16);
        // other quadrants and hstep 4/1
        for (i = 0; i < 4; ++i) {
            static const int dxs[4] = {4, -4, 4, -4};
            static const int dys[4] = {4, 4, -4, -4};
            emit_slcf(0, 0, 0, 4, dxs[i], dys[i], dxs[i], dys[i], 300000u, 0, 0, 128, 0, 1020, 100, 0, 16, 16, 2, -32,
                      32, -32, 32);
            emit_slcf(0, 0, 0, 1, dxs[i], dys[i], dxs[i], 0, 300000u, 0, 0, 128, 0, 1020, 100, 0, 16, 16, 2, -32, 32,
                      -32, 32);
        }
        for (i = 0; i < 2; ++i)
            emit_slcf(i, 4, 2, 2, 2, 2, 6, 4, 600000u, 0, 0, 64, 0, 1020, i ? 150 : 60, i, 16, 16, 2, 3, 9, 1, 7);
    }

    // ---- g4c_tlcf: two_level_checks_fast ----
    {
        static const int iters[4] = {0, 1, 2, 3};
        for (i = 0; i < 4; ++i)
            for (j = 0; j < 2; ++j)
                emit_tlcf(j, 8, -4, 2, iters[i], 0, 0, (j ? 250000u : 900000u), (j ? 400000u : (unsigned)INT_MAX), refs[i][0],
                          refs[i][1], 64, (i + j) & 3, 1020, 100, j, 16, 16, 2, -64, 64, -64, 64);
        for (i = 0; i < 3; ++i)
            emit_tlcf(1, 0, 0, 4, 2, 0, 0, 300000u, (unsigned)INT_MAX, 0, 0, 128, 4, 900, 0, i & 1, 16, 16, 3, -64, 64,
                      -64, 64);
    }

    // ---- g4c_treep / g4c_tree: both trees over all 22 block sizes + configs ----
    {
        static const int starts[6][2] = {{0, 0}, {8, 0}, {0, -8}, {-16, 24}, {40, -32}, {9, 5}};
        // Base sweep: all 22 sizes at a mid config (random ref).
        for (i = 0; i < BLOCK_SIZES_ALL; ++i) {
            emit_tree("g4c_treep", 1, 0, i, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            emit_tree("g4c_tree", 0, 0, i, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // Config variations on 16x16 (index 6), 8x8 (3), 64x64 (12), 8x16 (4), 32x16 (8), 8x32 (18).
        static const int bsels[6] = {6, 3, 12, 4, 8, 18};
        static const int fss[4] = {EIGHTH_PEL, QUARTER_PEL, HALF_PEL, FULL_PEL};
        for (i = 0; i < 6; ++i) {
            const int bs = bsels[i];
            for (j = 0; j < 6; ++j) {
                const int sc = (j == 1 || j == 4) ? 1 : 0;
                emit_tree("g4c_treep", 1, sc, bs, starts[j][0], starts[j][1], j & 1, fss[j % 4], 1 + (j % 3),
                          (j == 2) ? 1000 : (j == 3) ? 100000 : 0, 0, (j == 5) ? 0 : (j == 4) ? 100 : 100000, j & 3,
                          (j == 1) ? 60 : (j == 4) ? 150 : 100, 8, -8, (j & 1) ? 512 : 64, (j & 1) ? MV_COST_OPT : MV_COST_ENTROPY,
                          (j & 1) ? 900 : 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
                emit_tree("g4c_tree", 0, sc, bs, starts[j][0], starts[j][1], j & 1, fss[j % 4], 1 + (j % 3),
                          (j == 2) ? 1000 : (j == 3) ? 100000 : 0, 0, (j == 5) ? 0 : (j == 4) ? 100 : 100000, j & 3,
                          (j == 1) ? 60 : (j == 4) ? 150 : 100, 8, -8, (j & 1) ? 512 : 64, (j & 1) ? MV_COST_OPT : MV_COST_ENTROPY,
                          (j & 1) ? 900 : 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            }
        }
        // ictx arms: fp_me_dist write (pruned + unpruned), lridx [1][2], PME
        // stage (no write), mvp-skip arm of the unpruned tree (pd1 + mvp_th).
        static const int mvps[5][2] = {{0, 0}, {8, 0}, {33, -17}, {-24, 40}, {5, 6}};
        for (i = 0; i < 5; ++i) {
            const int lr = (i == 3) ? (1 * 4 + 2) : (i == 4 ? (1 * 4 + 0) : 0);
            const int mth = (i == 0) ? 0 : 5 + i * 7;
            const int hp = (i & 1) ? 8 : 40;
            const int bfp = (i == 1) ? 200000u : (i == 2 ? 80000u : 0);
            emit_tree("g4c_treep", 1, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, lr, 1, mth, hp, bfp, i % 4, mvps[i][0], mvps[i][1], 777u + i);
            emit_tree("g4c_tree", 0, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, lr, 2, mth, hp, bfp, i % 4, mvps[i][0], mvps[i][1], 777u + i);
            emit_tree("g4c_treep", 1, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, lr, 3, mth, hp, bfp, i % 4, mvps[i][0], mvps[i][1], 777u + i);
            emit_tree("g4c_tree", 0, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64, MV_COST_ENTROPY,
                      1020, lr, 3, mth, hp, bfp, i % 4, mvps[i][0], mvps[i][1], 777u + i);
        }
        // matched-ref scenario (zero center error) exercises the th_normalizer
        // early exit and the depth of the refinement loops; skip_diag 1..4.
        for (i = 0; i < 4; ++i) {
            emit_tree("g4c_treep", 1, 1, 6, 0, 0, 1, EIGHTH_PEL, 3, 0, 0, 100000, i + 1, 100, 0, 0, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            emit_tree("g4c_tree", 0, 1, 6, 0, 0, 1, EIGHTH_PEL, 3, 0, 0, 100000, i + 1, 100, 0, 0, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // pred_variance_th: matched ref (var small) vs random (var large).
        for (i = 0; i < 2; ++i) {
            emit_tree("g4c_treep", 1, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 5000, 0, 100000, 0, 100, 8, -8, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            emit_tree("g4c_treep", 1, 1, 6, 0, 0, 1, QUARTER_PEL, 2, 100000, 0, 100000, 0, 100, 0, 0, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // abs_th_mult early exit: matched-ref zero center error vs mult 1/8.
        for (i = 1; i <= 8; i *= 2) {
            emit_tree("g4c_treep", 1, 1, 6, 0, 0, 1, QUARTER_PEL, 2, 0, (int)i, 100000, 0, 100, 0, 0, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            emit_tree("g4c_treep", 1, 1, 6, 8, 0, 1, QUARTER_PEL, 2, 0, (int)i, 100000, 0, 100, 0, 0, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // round_dev_th: 0/50/500/100000, skip_diag rounds arms.
        for (i = 0; i < 4; ++i) {
            static const int devs[4] = {0, 50, 500, 100000};
            emit_tree("g4c_treep", 1, 0, 12, 8, 0, 1, EIGHTH_PEL, 3, 0, 0, devs[i], 0, 100, 8, -8, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
            emit_tree("g4c_tree", 0, 0, 12, 8, 0, 1, EIGHTH_PEL, 3, 0, 0, devs[i], 0, 100, 8, -8, 64,
                      MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // mv_cost_type coverage: L1 bands / NONE / OPT early-exit.
        for (i = 1; i < 6; ++i) {
            emit_tree("g4c_tree", 0, 0, 6, 8, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 100, 8, -8, 64,
                      ctypes[i], 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        }
        // skip_diag_refinement sweep on a diagonal-winning fixture (random
        // planes, start fullpel (1,0), EIGHTH_PEL, 3 rounds): skip_diag 0..4
        // produce distinct search trees, so the skip_diag thresholds and the
        // org_error update are golden-pinned for both trees.
        {
            static const int sdbs[5] = {0, 3, 6, 12, 18};
            int sd, bi;
            for (sd = 0; sd <= 4; ++sd) {
                for (bi = 0; bi < 5; ++bi) {
                    emit_tree("g4c_treep", 1, 0, sdbs[bi], 8, 0, 1, EIGHTH_PEL, 3, 0, 0, 100000, sd, 100, 8, -8, 64,
                              MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
                    emit_tree("g4c_tree", 0, 0, sdbs[bi], 8, 0, 1, EIGHTH_PEL, 3, 0, 0, 100000, sd, 100, 8, -8, 64,
                              MV_COST_ENTROPY, 1020, 0, 0, 0, 0, 0, 0, 0, 0, 0);
                }
            }
        }
    }

    // ---- g4c_mdc: md_subpel_search derivation + the pruned tree ----
    {
        static const struct {
            int sc, bs, orgx, orgy, memvx, memvy, allow_hp, fs, iters, predvar, absmult, rounddev, csd, csd2, bias, sst,
                rx, ry, epb, sq, mir, mic, cmr, cmc;
        } cases[] = {
            {0, BLOCK_16X16, 0, 0, 0, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 8, -8, 64, 16, 8, 8, 64, 64},
            {0, BLOCK_16X16, 0, 0, 24, -16, 1, QUARTER_PEL, 3, 0, 0, 100000, 0, 0, 100, 0, 17, -19, 512, 16, 4, 4, 48, 48},
            {0, BLOCK_16X16, 5, 7, 40, 24, 0, EIGHTH_PEL, 2, 0, 0, 100000, 1, 1, 150, 3, 8, 0, 64, 16, 12, 10, 64, 64},
            {0, BLOCK_8X8, 0, 0, -16, 24, 0, HALF_PEL, 2, 0, 0, 100000, 2, 2, 60, 1, 0, 0, 128, 8, 6, 6, 32, 32},
            {0, BLOCK_8X8, 0, 0, 8, 0, 1, QUARTER_PEL, 1, 0, 0, 100000, 0, 0, 100, 2, 8, -8, 64, 8, 3, 5, 24, 24},
            {0, BLOCK_32X32, 0, 0, 32, -24, 1, EIGHTH_PEL, 3, 0, 0, 100000, 3, 3, 100, 2, 8, -8, 64, 32, 4, 8, 32, 32},
            {0, BLOCK_32X32, 0, 0, -32, 16, 1, EIGHTH_PEL, 2, 0, 0, 100000, 4, 4, 100, 1, 0, 0, 64, 32, 6, 2, 28, 20},
            {0, BLOCK_64X64, 0, 0, 16, 8, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 0, 0, 64, 64, 2, 2, 16, 16},
            {1, BLOCK_16X16, 0, 0, 0, 0, 1, EIGHTH_PEL, 3, 0, 0, 100000, 0, 0, 100, 2, 0, 0, 64, 16, 5, 5, 40, 40},
            {1, BLOCK_16X16, 0, 0, 8, 0, 0, QUARTER_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 0, 0, 64, 16, 5, 5, 40, 40},
            {0, BLOCK_16X16, 0, 0, 0, 0, 0, QUARTER_PEL, 2, 0, 2000, 100000, 0, 0, 100, 2, 8, -8, 64, 16, 4, 4, 40, 40},
            {0, BLOCK_16X16, 0, 0, 0, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 1, 1, 100, 2, -8, 12, 256, 16, 20, 20, 40, 40},
            {0, BLOCK_8X16, 0, 0, 16, -8, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 8, -8, 64, 16, 6, 5, 32, 32},
            {0, BLOCK_16X8, 0, 0, 24, 8, 1, HALF_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 8, -8, 64, 8, 6, 5, 32, 32},
            {1, BLOCK_32X32, 0, 0, 0, 0, 1, QUARTER_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 0, 0, 64, 32, 2, 2, 12, 12},
            {0, BLOCK_4X4, 0, 0, 8, -8, 1, EIGHTH_PEL, 2, 0, 0, 100000, 0, 0, 100, 2, 0, 0, 256, 4, 8, 8, 64, 64}
        };
        for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); ++i) {
            emit_mdc(cases[i].sc, cases[i].bs, cases[i].orgx, cases[i].orgy, cases[i].memvx, cases[i].memvy,
                     cases[i].allow_hp, cases[i].fs, cases[i].iters, cases[i].predvar, cases[i].absmult, cases[i].rounddev,
                     cases[i].csd, cases[i].csd2, cases[i].bias, cases[i].sst, cases[i].rx, cases[i].ry, cases[i].epb,
                     cases[i].sq, cases[i].mir, cases[i].mic, cases[i].cmr, cases[i].cmc);
        }
    }

    // ---- g4d_obmcpref: upsampled_obmc_pref_error ----
    {
        static const int cfgs[6][3] = {{4, 4, 0}, {8, 8, 1}, {16, 16, 2}, {32, 32, 3}, {64, 64, 2}, {8, 16, 2}};
        static const int omvs[6][2] = {{0, 0}, {4, 2}, {-3, 5}, {8, 8}, {17, -11}, {40, 24}};
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 6; ++j)
                emit_obmcpref((i + j) & 1, cfgs[j][0], cfgs[j][1], cfgs[j][2], omvs[i][1], omvs[i][0],
                              (i & 1) ? 0 : (3 * REF_STRIDE + 5));
    }

    // ---- g4d_obmcsetup: upsampled_setup_obmc_center_error ----
    {
        static const int cfgs[6][3] = {{4, 4, 0}, {8, 8, 1}, {16, 16, 2}, {32, 32, 3}, {64, 64, 2}, {8, 16, 2}};
        static const int omvs[4][2] = {{0, 0}, {8, 8}, {0, 16}, {24, 8}};
        static const int offs[4][2] = {{0, 0}, {1, 3}, {-2, 4}, {5, -1}};
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 4; ++j)
                for (k = 0; k < 2; ++k)
                    emit_obmcsetup((i + j) & 1, cfgs[i][0], cfgs[i][1], cfgs[i][2], offs[(i + k) & 3][0],
                                   offs[(i + k) & 3][1], omvs[j][0], omvs[j][1], refs[(i + j) % 5][0],
                                   refs[(i + j) % 5][1], (j & 1) ? 64 : 512, ctypes[(i + j) % 4], (i + j + k) & 1);
    }

    // ---- g4d_obmc: the OBMC subpel tree ----
    {
        static const int starts[5][2] = {{0, 0}, {8, 0}, {0, -8}, {12, 4}, {5, 6}};
        static const int fss[4] = {EIGHTH_PEL, QUARTER_PEL, HALF_PEL, FULL_PEL};
        // base sweep: all 22 block sizes.
        for (i = 0; i < BLOCK_SIZES_ALL; ++i) {
            emit_obmc(0, i, 0, 1, EIGHTH_PEL, 2, 64, 0, 0, 8, -8, 0, 0, -128, 128, -128, 128);
            emit_obmc(0, i, 1, 1, QUARTER_PEL, 2, 64, 0, 1, 8, -8, 0, 0, -128, 128, -128, 128);
        }
        // config variations on 16x16 (6), 8x8 (3), 64x64 (12), 8x16 (4), 16x8 (5)
        static const int bsels[5] = {6, 3, 12, 4, 5};
        for (i = 0; i < 5; ++i) {
            const int bs = bsels[i];
            for (j = 0; j < 8; ++j) {
                const int sc = (j == 2 || j == 5) ? 1 : 0;
                const int acc = (j == 0) ? 0 : (j == 1) ? 1 : (j == 2) ? 2 : (j == 3) ? 0 : (j == 4) ? 1 : (j == 5) ? 2 : 1;
                emit_obmc(sc, bs, (j == 5) ? 1 : 0, (j & 1), fss[j % 4], 1 + (j % 3), (j & 1) ? 512 : 64, (j >> 1) & 1, acc,
                          8, -8, starts[j % 5][0], starts[j % 5][1], -128, 128, -128, 128);
            }
        }
        // tight limits so some subpel positions fall out of range
        for (i = 0; i < 4; ++i) {
            emit_obmc(i & 1, 6, 0, 1, EIGHTH_PEL, 2, 64, i & 1, i & 1, 8, -8, 0, 0, -2, 3, -3, 2);
            emit_obmc(i & 1, 8, 1, 0, QUARTER_PEL, 3, 128, (i + 1) & 1, 2, 0, 0, 8, 0, -4, 12, -4, 12);
        }
        // rec.2020-style extreme ref_mv window (set_subpel_mv_search_range clamp)
        for (i = 0; i < 2; ++i)
            emit_obmc(0, 12, 0, 1, EIGHTH_PEL, 2, 64, 0, i, 2040, -2040, 0, 0, -1023, 1023, -1023, 1023);
    }

    return 0;
}
