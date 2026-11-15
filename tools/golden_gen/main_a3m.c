// main_a3m.c - the A3 independent-oracle golden driver for the l5_motion
// motion-search surface. Includes svt_a3m_gen.c (single TU) so the EXPECTED
// VALUES come from the COMPILED SVT C, never from the port.
//
// The drive is fully deterministic: every fixture value is a pure function
// of its case index (NO sequence-coupled RNG), so the port test can rebuild
// the identical inputs without replicating a call order. Every case prints
// ONE line: a function token, its input values, and the value(s) the
// compiled SVT C produced. The committed expected_a3m.txt is the verbatim
// stdout of this program (UTF-8, LF); the port test
// src/l5_motion/tests/test_motion_golden.cpp replays the same inputs against
// the port and compares line by line.
//
// SHARED SCAFFOLDING (named, and mirrored verbatim in the port test): the
// fn_ptr vtable members are INPUTS to the extracted searches, so both sides
// must supply the same arithmetic. The SAD side is NOT shared-by-formula:
// the generator extracts the SVT 16x16 SAD (svt_nxm_sad_kernel_helper_c via
// the sadMxN macro) and the port passes its own 1:1 sad16x16/sad16x16x4d.
// The variance/subpel-variance members are pure test scaffolding (plain
// 16x16 SSD / 8x8 SSD + offset terms) defined with IDENTICAL formulas on
// both sides - they exist so the mv arithmetic inside get_mvpred_var /
// estimated_pref_error is exercised with offset-sensitive inputs.
#include <stdio.h>

#include "svt_a3m_gen.c"

// ---------------------------------------------------------------------------
// Shared scaffolding formulas (mirrored verbatim in test_motion_golden.cpp).
// ---------------------------------------------------------------------------

// The deterministic plane fill: a pure function of the linear pixel index
// (xorshift-mixed index hash). No sequence coupling.
static uint8_t svtd_pixel(int index, uint32_t salt) {
    uint32_t v = (uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (uint8_t)(v & 0xFF);
}

// 16x16 sum of squared differences; *sse receives the same value.
static uint32_t svtd_vf16(const uint8_t* a, int as, const uint8_t* b, int bs, unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < 16; ++r) {
        for (c = 0; c < 16; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

// 8x8 SSD plus offset-sensitive deterministic terms so the subpel-part
// arithmetic inside estimated_pref_error is observable.
static uint32_t svtd_svf8(const uint8_t* a, int as, int xo, int yo, const uint8_t* b, int bs, unsigned int* sse) {
    uint32_t sum = 0;
    int      r, c;
    for (r = 0; r < 8; ++r) {
        for (c = 0; c < 8; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (uint32_t)(d * d);
        }
    }
    sum += (uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

// ---------------------------------------------------------------------------
// Deterministic fixtures.
// ---------------------------------------------------------------------------

#define SVTD_SRC_STRIDE 128
#define SVTD_REF_STRIDE 1024
#define SVTD_SRC_H 128
#define SVTD_REF_H 1024
// The ref-plane pixel the mv coordinates address (pre[0].buf convention:
// mv (0,0) reads this pixel).
#define SVTD_REF_CX 512
#define SVTD_REF_CY 512

static uint8_t svtd_src_plane[SVTD_SRC_STRIDE * SVTD_SRC_H];
static uint8_t svtd_ref_plane[SVTD_REF_STRIDE * SVTD_REF_H];

static int svtd_mvjcost[4];
// The mvcost convention (motion_search.h:69-71 / mcomp.h:138-142): the rows
// are ADDRESSED AT [MV_LOW] by the caller, so the stack pointers point at
// base - MV_LOW (i.e. p[MV_LOW] == base[0]).
static int svtd_mvcost_y_s[MV_UPP - MV_LOW + 1];
static int svtd_mvcost_x_s[MV_UPP - MV_LOW + 1];
static const int* svtd_mvcost_stack[2];

static AomVarianceFnPtr svtd_fn;

static void svtd_fill_planes(void) {
    int i;
    for (i = 0; i < SVTD_SRC_STRIDE * SVTD_SRC_H; ++i) svtd_src_plane[i] = svtd_pixel(i, 0x1234567u);
    for (i = 0; i < SVTD_REF_STRIDE * SVTD_REF_H; ++i) svtd_ref_plane[i] = svtd_pixel(i, 0x89ABCDEu);
    svtd_mvjcost[0] = 1296;
    svtd_mvjcost[1] = 1721;
    svtd_mvjcost[2] = 1721;
    svtd_mvjcost[3] = 2146;
    {
        int k;
        for (k = MV_LOW; k <= MV_UPP; ++k) {
            const int a = ABS(k);
            svtd_mvcost_y_s[k - MV_LOW] = 1024 + a * 3 + ((a * a) >> 6);
            svtd_mvcost_x_s[k - MV_LOW] = 987 + a * 2 + ((a * a) >> 7);
        }
    }
    svtd_mvcost_stack[0] = svtd_mvcost_y_s - MV_LOW;
    svtd_mvcost_stack[1] = svtd_mvcost_x_s - MV_LOW;
    svtd_fn.sdf       = svt_aom_sad16x16_c;
    svtd_fn.sdx4df    = svt_aom_sad16x16x4d_c;
    svtd_fn.vf        = svtd_vf16;
    svtd_fn.svf       = svtd_svf8;
    svtd_fn.vf_hbd_10 = NULL;
    svtd_fn.osdf      = NULL;
    svtd_fn.ovf       = NULL;
    svtd_fn.osvf      = NULL;
}

// The IntraBcContext env: a full-pel 16x16 compare at a fixed src position
// over the ref plane addressed by full-pel mv coordinates.
typedef struct SvtdMeEnv {
    IntraBcContext x;
} SvtdMeEnv;

static void svtd_fill_env(SvtdMeEnv* env, int colMin, int colMax, int rowMin, int rowMax, int epb, int approx) {
    memset(env, 0, sizeof(*env));
    env->x.plane[0].src.buf    = svtd_src_plane + 16 * SVTD_SRC_STRIDE + 16;
    env->x.plane[0].src.stride = SVTD_SRC_STRIDE;
    env->x.xdplane[0].pre[0].buf    = svtd_ref_plane + SVTD_REF_CY * SVTD_REF_STRIDE + SVTD_REF_CX;
    env->x.xdplane[0].pre[0].stride = SVTD_REF_STRIDE;
    env->x.mv_limits.col_min = colMin;
    env->x.mv_limits.col_max = colMax;
    env->x.mv_limits.row_min = rowMin;
    env->x.mv_limits.row_max = rowMax;
    env->x.errorperbit       = epb;
    env->x.approx_inter_rate = (uint8_t)approx;
    env->x.nmv_vec_cost      = svtd_mvjcost;
    env->x.mv_cost_stack     = svtd_mvcost_stack;
}

static void print_mv(const Mv* mv) { printf("%d %d", (int)mv->x, (int)mv->y); }

int main(void) {
    static const int mvset[10][2] = {{0, 0}, {8, 0}, {0, -8}, {100, -64}, {-512, 300},
                                     {1023, 1023}, {-1023, 1023}, {8191, -8191}, {-16384, 16383}, {4000, -4000}};
    static const int refset[6][2] = {{0, 0}, {8, -8}, {-64, 32}, {512, 512}, {-16384, 16384}, {17, -19}};
    int i, j, c;

    svtd_fill_planes();

    // ---- mvj: get_mv_joint ----
    for (i = 0; i < 10; ++i) {
        Mv mv;
        mv.x = (int16_t)mvset[i][0];
        mv.y = (int16_t)mvset[i][1];
        printf("mvj %d %d %d\n", (int)mv.x, (int)mv.y, (int)svt_av1_get_mv_joint(&mv));
    }

    // ---- mvcost: svt_mv_cost over the table (the diff form the callers pass) ----
    for (i = 0; i < 10; ++i) {
        for (j = 0; j < 6; ++j) {
            Mv diff;
            diff.x = (int16_t)(mvset[i][0] - refset[j][0]);
            diff.y = (int16_t)(mvset[i][1] - refset[j][1]);
            printf("mvcost %d %d %d\n", (int)diff.x, (int)diff.y,
                   svt_mv_cost(&diff, svtd_mvjcost, (const int* const*)svtd_mvcost_stack));
        }
    }

    // ---- mecl / msadl: the light cost pair ----
    for (i = 0; i < 10; ++i) {
        for (j = 0; j < 6; ++j) {
            Mv mv, ref;
            mv.x  = (int16_t)mvset[i][0];
            mv.y  = (int16_t)mvset[i][1];
            ref.x = (int16_t)refset[j][0];
            ref.y = (int16_t)refset[j][1];
            printf("mecl %d %d %d %d %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y,
                   svt_aom_mv_err_cost_light(&mv, &ref));
            printf("msadl %d %d %d %d %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y,
                   mvsad_err_cost_light(&mv, &ref));
        }
    }

    // ---- mec: svt_aom_mv_err_cost (tables + error_per_bit; NULL-mvcost case) ----
    for (i = 0; i < 10; ++i) {
        for (j = 0; j < 6; ++j) {
            Mv mv, ref;
            int epb;
            mv.x  = (int16_t)mvset[i][0];
            mv.y  = (int16_t)mvset[i][1];
            ref.x = (int16_t)refset[j][0];
            ref.y = (int16_t)refset[j][1];
            epb   = 1 << (i % 9);
            printf("mec %d %d %d %d %d 1 %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, epb,
                   svt_aom_mv_err_cost(&mv, &ref, svtd_mvjcost, (const int* const*)svtd_mvcost_stack, epb));
            printf("mec %d %d %d %d %d 0 %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, epb,
                   svt_aom_mv_err_cost(&mv, &ref, svtd_mvjcost, NULL, epb));
        }
    }

    // ---- msadc: mvsad_err_cost through the IntraBcContext wall ----
    for (c = 0; c < 2; ++c) {  // approx_inter_rate 0 / 1
        SvtdMeEnv env;
        svtd_fill_env(&env, -1023, 1023, -1023, 1023, 100, c);
        for (i = 0; i < 10; ++i) {
            for (j = 0; j < 6; ++j) {
                Mv mv, ref;
                mv.x  = (int16_t)mvset[i][0];
                mv.y  = (int16_t)mvset[i][1];
                ref.x = (int16_t)refset[j][0];
                ref.y = (int16_t)refset[j][1];
                printf("msadc %d %d %d %d %d %d %d\n", c, (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, 100,
                       mvsad_err_cost(&env.x, &mv, &ref, 100));
            }
        }
    }

    // ---- srng: set_mv_search_range (limits x mv grid, boundary classes) ----
    {
        static const int lims[4][4] = {{-1023, 1023, -1023, 1023}, {-16, 16, -16, 16}, {-600, 200, -100, 480},
                                       {0, 7, -5, 3}};
        for (i = 0; i < 4; ++i) {
            for (j = 0; j < 10; ++j) {
                MvLimits lim;
                Mv mv;
                lim.col_min = lims[i][0];
                lim.col_max = lims[i][1];
                lim.row_min = lims[i][2];
                lim.row_max = lims[i][3];
                mv.x        = (int16_t)mvset[j][0];
                mv.y        = (int16_t)mvset[j][1];
                svt_av1_set_mv_search_range(&lim, &mv);
                printf("srng %d %d %d %d %d %d %d %d %d %d\n", lims[i][0], lims[i][1], lims[i][2], lims[i][3],
                       (int)mv.x, (int)mv.y, lim.col_min, lim.col_max, lim.row_min, lim.row_max);
            }
        }
    }

    // ---- ssub: set_subpel_mv_search_range ----
    {
        static const int lims[3][4] = {{-1023, 1023, -1023, 1023}, {-16, 16, -16, 16}, {-600, 200, -100, 480}};
        for (i = 0; i < 3; ++i) {
            for (j = 0; j < 10; ++j) {
                MvLimits lim;
                Mv mv;
                int cmin, cmax, rmin, rmax;
                lim.col_min = lims[i][0];
                lim.col_max = lims[i][1];
                lim.row_min = lims[i][2];
                lim.row_max = lims[i][3];
                mv.x        = (int16_t)mvset[j][0];
                mv.y        = (int16_t)mvset[j][1];
                set_subpel_mv_search_range(&lim, &cmin, &cmax, &rmin, &rmax, &mv);
                printf("ssub %d %d %d %d %d %d %d %d %d %d\n", lims[i][0], lims[i][1], lims[i][2], lims[i][3],
                       (int)mv.x, (int)mv.y, cmin, cmax, rmin, rmax);
            }
        }
    }

    // ---- isin: is_mv_in ----
    {
        static const int lims[3][4] = {{-16, 16, -16, 16}, {0, 0, 0, 0}, {-600, 200, -100, 480}};
        for (i = 0; i < 3; ++i) {
            for (j = 0; j < 10; ++j) {
                MvLimits lim;
                Mv mv;
                lim.col_min = lims[i][0];
                lim.col_max = lims[i][1];
                lim.row_min = lims[i][2];
                lim.row_max = lims[i][3];
                mv.x        = (int16_t)mvset[j][0];
                mv.y        = (int16_t)mvset[j][1];
                printf("isin %d %d %d %d %d %d %d\n", lims[i][0], lims[i][1], lims[i][2], lims[i][3],
                       (int)mv.x, (int)mv.y, is_mv_in(&lim, &mv));
            }
        }
    }

    // ---- init3s: the full site table for two strides ----
    {
        static const int strides[2] = {SVTD_REF_STRIDE, 96};
        int s;
        for (s = 0; s < 2; ++s) {
            SearchSiteConfig cfg;
            memset(&cfg, 0, sizeof(cfg));
            svt_av1_init3smotion_compensation(&cfg, strides[s]);
            printf("init3s %d %d %d\n", strides[s], cfg.ss_count, cfg.searches_per_step);
            for (i = 0; i < cfg.ss_count; ++i) {
                printf("site3s %d %d %d %d %d\n", strides[s], i, (int)cfg.ss[i].mv.x, (int)cfg.ss[i].mv.y,
                       cfg.ss[i].offset);
            }
        }
    }

    // ---- mvpv: get_mvpred_var (approx x use_mvcost grid over best/center mv) ----
    for (c = 0; c < 2; ++c) {
        for (i = 0; i < 2; ++i) {
            SvtdMeEnv env;
            int k;
            svtd_fill_env(&env, -64, 64, -64, 64, 100, c);
            for (k = 0; k < 8; ++k) {
                Mv best, center;
                best.x    = (int16_t)(k * 4 - 16);
                best.y    = (int16_t)(-k * 2 + 8);
                center.x  = (int16_t)(k * 8);
                center.y  = (int16_t)(-k * 8 + 16);
                printf("mvpv %d %d %d %d %d %d %d\n", c, i, (int)best.x, (int)best.y, (int)center.x,
                       (int)center.y, svt_av1_get_mvpred_var(&env.x, &best, &center, &svtd_fn, i));
            }
        }
    }

    // ---- merr / merrp / fperr: the mcomp.c cost-param family ----
    // (svt_mv_err_cost, svt_mv_err_cost_ via the params carrier, and
    // svt_aom_fp_mv_err_cost - all six MV_COST_TYPE rows. NO NULL-mvcost
    // case: the reference's svt_mv_cost_param.mvcost rows are never null at
    // any live call site, and the svt_mv_cost_ guard tests the outer
    // carrier pointer only - a null-row case is out of contract and would
    // read through NULL.)
    for (i = 0; i < 10; ++i) {
        for (j = 0; j < 6; ++j) {
            Mv mv, ref;
            svt_mv_cost_param p;
            int ct, epb = 1 << (i % 9);
            mv.x  = (int16_t)mvset[i][0];
            mv.y  = (int16_t)mvset[i][1];
            ref.x = (int16_t)refset[j][0];
            ref.y = (int16_t)refset[j][1];
            p.ref_mv        = &ref;
            p.full_ref_mv   = ref;
            p.mvjcost       = svtd_mvjcost;
            p.mvcost[0]     = svtd_mvcost_stack[0];
            p.mvcost[1]     = svtd_mvcost_stack[1];
            p.error_per_bit = epb;
            p.early_exit_th = 0;
            p.sad_per_bit   = 0;
            for (ct = 0; ct < 6; ++ct) {
                p.mv_cost_type = (MV_COST_TYPE)ct;
                printf("merr %d %d %d %d %d %d %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, epb, ct,
                       svt_mv_err_cost(&mv, &ref, svtd_mvjcost, (const int* const*)svtd_mvcost_stack, epb,
                                       (MV_COST_TYPE)ct));
                printf("merrp %d %d %d %d %d %d %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, epb, ct,
                       svt_mv_err_cost_(&mv, &p));
                printf("fperr %d %d %d %d %d %d %d\n", (int)mv.x, (int)mv.y, (int)ref.x, (int)ref.y, epb, ct,
                       svt_aom_fp_mv_err_cost(&mv, &p));
            }
        }
    }

    // ---- exh: exhaustive_mesh_search ----
    {
        static const int cfgs[8][4] = {
            // range, step, sadpb, approx
            {16, 1, 74, 0}, {16, 2, 74, 0}, {16, 4, 200, 0}, {8, 1, 74, 1},
            {16, 1, 133, 1}, {3, 1, 74, 0}, {16, 3, 500, 0}, {1, 1, 74, 0},
        };
        static const int lims[8][4] = {{-64, 64, -64, 64}, {-64, 64, -64, 64}, {-32, 48, -48, 32},
                                       {-16, 16, -16, 16}, {-64, 64, -64, 64}, {-8, 8, -8, 8},
                                       {-64, 64, -64, 64}, {-2, 2, -2, 2}};
        for (c = 0; c < 8; ++c) {
            SvtdMeEnv env;
            Mv refMv, bestMv, centerMv;
            uint32_t bestSad;
            svtd_fill_env(&env, lims[c][0], lims[c][1], lims[c][2], lims[c][3], 100, cfgs[c][3]);
            refMv.x    = (int16_t)((c % 9) - 4);
            refMv.y    = (int16_t)((c % 7) - 3);
            centerMv.x = (int16_t)(8 * ((c % 5) - 2));
            centerMv.y = (int16_t)(8 * ((c % 3) - 1));
            bestSad = exhaustive_mesh_search(&env.x, &refMv, &bestMv, cfgs[c][0], cfgs[c][1], cfgs[c][2], &svtd_fn,
                                             &centerMv);
            printf("exh %d %d %d %d %d %d %d %d %u %u ", cfgs[c][0], cfgs[c][1], cfgs[c][2], cfgs[c][3],
                   (int)centerMv.x, (int)centerMv.y, (int)refMv.x, (int)refMv.y, bestSad,
                   (unsigned)env.x.second_best_mv.as_int);
            print_mv(&bestMv);
            printf("\n");
        }
    }

    // ---- diam: diamond_search_sad ----
    {
        static const int sps[5] = {0, 1, 2, 3, 4};
        static const int lims[5][4] = {{-480, 480, -480, 480}, {-480, 480, -480, 480}, {-480, 480, -480, 480},
                                       {-480, 480, -480, 480}, {-16, 16, -16, 16}};
        static const int sadpbs[5] = {74, 100, 133, 200, 74};
        SearchSiteConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        svt_av1_init3smotion_compensation(&cfg, SVTD_REF_STRIDE);
        for (c = 0; c < 5; ++c) {
            SvtdMeEnv env;
            Mv refMv, bestMv, centerMv;
            int num00;
            uint32_t bestSad;
            svtd_fill_env(&env, lims[c][0], lims[c][1], lims[c][2], lims[c][3], 100, c % 2);
            refMv.x    = (int16_t)(8 * ((c % 9) - 4));
            refMv.y    = (int16_t)(8 * ((c % 7) - 3));
            centerMv.x = (int16_t)(8 * ((c % 5) - 2));
            centerMv.y = (int16_t)(8 * ((c % 3) - 1));
            bestSad = svt_av1_diamond_search_sad_c(&env.x, &cfg, &refMv, &bestMv, sps[c], sadpbs[c], &num00,
                                                   &svtd_fn, &centerMv);
            printf("diam %d %d %d %d %d %d %u %d %u ", sps[c], sadpbs[c], (int)centerMv.x, (int)centerMv.y,
                   (int)refMv.x, (int)refMv.y, bestSad, num00, (unsigned)env.x.second_best_mv.as_int);
            print_mv(&bestMv);
            printf("\n");
        }
    }

    // ---- refn: svt_av1_refining_search_sad ----
    {
        static const int ranges[6] = {1, 2, 4, 8, 16, 32};
        for (c = 0; c < 6; ++c) {
            SvtdMeEnv env;
            Mv refMv, centerMv;
            uint32_t bestSad;
            svtd_fill_env(&env, -64, 64, -64, 64, 100, c % 2);
            refMv.x    = (int16_t)(((c * 5) % 25) - 12);
            refMv.y    = (int16_t)(((c * 7) % 21) - 10);
            centerMv.x = (int16_t)(8 * ((c % 5) - 2));
            centerMv.y = (int16_t)(8 * ((c % 3) - 1));
            bestSad = svt_av1_refining_search_sad(&env.x, &refMv, 74, ranges[c], &svtd_fn, &centerMv);
            printf("refn %d %d %d %d %d %d %u %u ", ranges[c], 74, (int)centerMv.x, (int)centerMv.y,
                   (int)((c * 5) % 25) - 12, (int)((c * 7) % 21) - 10, bestSad,
                   (unsigned)env.x.second_best_mv.as_int);
            print_mv(&refMv);
            printf("\n");
        }
    }

    // ---- bdgs: get_best_diag_step ----
    for (i = 1; i <= 8; i *= 2) {
        for (j = 0; j < 6; ++j) {
            Mv step = get_best_diag_step(i, (uint32_t)(j * 13), (uint32_t)(j * 7 + 3), (uint32_t)(j * 29),
                                         (uint32_t)(j * 11 + 5));
            printf("bdgs %d %d %d %d\n", i, j, (int)step.x, (int)step.y);
        }
    }

    // ---- spart: svt_get_subpel_part ----
    for (i = -24; i <= 24; ++i) printf("spart %d %d\n", i, svt_get_subpel_part(i));

    // ---- sbuf: svt_get_buf_from_mv (offset relative to the plane base) ----
    for (i = 0; i < 12; ++i) {
        svt_buf_2d buf;
        Mv mv;
        const uint8_t* p;
        buf.buf    = svtd_ref_plane;
        buf.stride = SVTD_REF_STRIDE;
        mv.x       = (int16_t)(i * 7 - 40);
        mv.y       = (int16_t)(i * 5 - 28);
        p          = svt_get_buf_from_mv(&buf, mv);
        printf("sbuf %d %d %d\n", (int)mv.x, (int)mv.y, (int)(p - buf.buf));
    }

    // ---- epe: svt_estimated_pref_error (subpel mv grid) ----
    {
        SUBPEL_SEARCH_VAR_PARAMS vp;
        svt_buf_2d srcB, refB;
        MSBuffers ms;
        vp.vfp = &svtd_fn;
        srcB.buf    = svtd_src_plane + 16 * SVTD_SRC_STRIDE + 16;
        srcB.stride = SVTD_SRC_STRIDE;
        refB.buf    = svtd_ref_plane + SVTD_REF_CY * SVTD_REF_STRIDE + SVTD_REF_CX;
        refB.stride = SVTD_REF_STRIDE;
        ms.src = &srcB;
        ms.ref = &refB;
        vp.ms_buffers = ms;
        for (i = 0; i < 24; ++i) {
            Mv mv;
            unsigned sse = 0;
            int v;
            mv.x = (int16_t)(i * 11 - 120);
            mv.y = (int16_t)(i * 7 - 84);
            v    = svt_estimated_pref_error(&mv, &vp, &sse);
            printf("epe %d %d %d %u\n", (int)mv.x, (int)mv.y, v, sse);
        }
    }

    // ---- ext-SAD quintet: 16x16 grids on the plane pair ----
    {
        static const int offs[6][2] = {{0, 0}, {16, 24}, {48, 8}, {80, 40}, {7, 3}, {31, 63}};
        for (c = 0; c < 6; ++c) {
            uint8_t* src = svtd_src_plane + offs[c][1] * SVTD_SRC_STRIDE + offs[c][0];
            uint8_t* ref = svtd_ref_plane + (SVTD_REF_CY + offs[c][1]) * SVTD_REF_STRIDE + SVTD_REF_CX + offs[c][0];
            uint32_t bestSad8x8[4], bestSad16x16[1], bestMv8x8[4], bestMv16x16[1], sad16x16[1], sad8x8[4];
            uint32_t mv = (uint32_t)(0x12345678u + (unsigned)c * 7919u);
            int k;
            for (k = 0; k < 4; ++k) {
                // Half the cases start "impossible-bad" (updates fire), half
                // start below the first candidate (updates suppressed).
                bestSad8x8[k] = (k % 2) ? 0x3FFFFFFFu : 1u;
                bestMv8x8[k]  = 0u;
            }
            bestSad16x16[0] = (c % 2) ? 0x3FFFFFFFu : 1u;
            bestMv16x16[0]  = 0u;
            sad16x16[0]     = 0u;
            for (k = 0; k < 4; ++k) sad8x8[k] = 0u;
            svt_ext_sad_calculation_8x8_16x16_c(src, SVTD_SRC_STRIDE, ref, SVTD_REF_STRIDE, bestSad8x8,
                                                bestSad16x16, bestMv8x8, bestMv16x16, mv, sad16x16, sad8x8,
                                                (c % 2) != 0);
            printf("esad816 %d %u %u ", c, mv, (unsigned)(c % 2));
            for (k = 0; k < 4; ++k) printf("%u %u %u ", sad8x8[k], bestSad8x8[k], bestMv8x8[k]);
            printf("%u %u %u\n", sad16x16[0], bestSad16x16[0], bestMv16x16[0]);
        }

        for (c = 0; c < 6; ++c) {
            uint32_t sad16x16[16], bestSad32x32[4], bestSad64x64[1], bestMv32x32[4], bestMv64x64[1], sad32x32[4];
            uint32_t mv = (uint32_t)(0x0badf00du + (unsigned)c * 104729u);
            int k;
            for (k = 0; k < 16; ++k) sad16x16[k] = svtd_pixel(k + c * 16, 0xABCDu) * 257u;
            for (k = 0; k < 4; ++k) {
                bestSad32x32[k] = (k % 2) ? 0x3FFFFFFFu : 3u;
                bestMv32x32[k]  = 0u;
            }
            bestSad64x64[0] = (c % 2) ? 0x3FFFFFFFu : 5u;
            bestMv64x64[0]  = 0u;
            for (k = 0; k < 4; ++k) sad32x32[k] = 0u;
            svt_ext_sad_calculation_32x32_64x64_c(sad16x16, bestSad32x32, bestSad64x64, bestMv32x32, bestMv64x64,
                                                  mv, sad32x32);
            printf("esad3264 %d %u ", c, mv);
            for (k = 0; k < 4; ++k) printf("%u %u %u ", sad32x32[k], bestSad32x32[k], bestMv32x32[k]);
            printf("%u %u\n", bestSad64x64[0], bestMv64x64[0]);
        }

        for (c = 0; c < 6; ++c) {
            uint8_t* src = svtd_src_plane + offs[c][1] * SVTD_SRC_STRIDE + offs[c][0];
            uint8_t* ref = svtd_ref_plane + (SVTD_REF_CY + offs[c][1]) * SVTD_REF_STRIDE + SVTD_REF_CX + offs[c][0];
            uint32_t bestSad8x8[85], bestSad16x16[21], bestMv8x8[85], bestMv16x16[21];
            uint32_t pEightSad16x16[16][8], pEightSad8x8[64][8];
            uint32_t mv = (uint32_t)(0xfeedfaceu + (unsigned)c * 15485863u);
            uint32_t start16 = (uint32_t)c;
            int k, r, s;
            for (k = 0; k < 85; ++k) {
                bestSad8x8[k] = (k % 3) ? 0x3FFFFFFFu : 2u;
                bestMv8x8[k]  = 0u;
            }
            for (k = 0; k < 21; ++k) {
                bestSad16x16[k] = (k % 3) ? 0x3FFFFFFFu : 4u;
                bestMv16x16[k]  = 0u;
            }
            for (r = 0; r < 16; ++r)
                for (s = 0; s < 8; ++s) pEightSad16x16[r][s] = 0;
            for (r = 0; r < 64; ++r)
                for (s = 0; s < 8; ++s) pEightSad8x8[r][s] = 0;
            svt_ext_eight_sad_calculation_8x8_16x16(src, SVTD_SRC_STRIDE, ref, SVTD_REF_STRIDE, mv, start16,
                                                    bestSad8x8, bestSad16x16, bestMv8x8, bestMv16x16,
                                                    pEightSad16x16, pEightSad8x8, (c % 2) != 0);
            printf("e8sad816 %d %u %u ", c, mv, (unsigned)(c % 2));
            for (k = 0; k < 4; ++k) printf("%u %u ", bestSad8x8[start16 * 4 + k], bestMv8x8[start16 * 4 + k]);
            printf("%u %u ", bestSad16x16[start16], bestMv16x16[start16]);
            for (k = 0; k < 8; ++k) printf("%u ", pEightSad16x16[start16][k]);
            printf("\n");
        }

        for (c = 0; c < 4; ++c) {
            uint8_t* src = svtd_src_plane + offs[c][1] * SVTD_SRC_STRIDE + offs[c][0];
            uint8_t* ref = svtd_ref_plane + (SVTD_REF_CY + offs[c][1]) * SVTD_REF_STRIDE + SVTD_REF_CX + offs[c][0];
            uint32_t bestSad8x8[85], bestSad16x16[21], bestMv8x8[85], bestMv16x16[21];
            uint32_t pEightSad16x16[16][8], pEightSad8x8[64][8];
            uint32_t mv = (uint32_t)(0xc0ffee11u + (unsigned)c * 32452843u);
            int k, r, s;
            for (k = 0; k < 85; ++k) {
                bestSad8x8[k] = (k % 3) ? 0x3FFFFFFFu : 2u;
                bestMv8x8[k]  = 0u;
            }
            for (k = 0; k < 21; ++k) {
                bestSad16x16[k] = (k % 3) ? 0x3FFFFFFFu : 4u;
                bestMv16x16[k]  = 0u;
            }
            for (r = 0; r < 16; ++r)
                for (s = 0; s < 8; ++s) pEightSad16x16[r][s] = 0;
            for (r = 0; r < 64; ++r)
                for (s = 0; s < 8; ++s) pEightSad8x8[r][s] = 0;
            svt_ext_all_sad_calculation_8x8_16x16_c(src, SVTD_SRC_STRIDE, ref, SVTD_REF_STRIDE, mv, bestSad8x8,
                                                    bestSad16x16, bestMv8x8, bestMv16x16, pEightSad16x16,
                                                    pEightSad8x8, (c % 2) != 0);
            printf("eall816 %d %u %u ", c, mv, (unsigned)(c % 2));
            {
                uint32_t chk = 2166136261u;
                for (k = 0; k < 85; ++k) chk = (chk * 16777619u) ^ bestSad8x8[k];
                for (k = 0; k < 85; ++k) chk = (chk * 16777619u) ^ bestMv8x8[k];
                for (k = 0; k < 21; ++k) chk = (chk * 16777619u) ^ bestSad16x16[k];
                for (k = 0; k < 21; ++k) chk = (chk * 16777619u) ^ bestMv16x16[k];
                printf("%u ", chk);
            }
            {
                uint32_t chk = 2166136261u;
                for (r = 0; r < 16; ++r)
                    for (s = 0; s < 8; ++s) chk = (chk * 16777619u) ^ pEightSad16x16[r][s];
                printf("%u\n", chk);
            }
        }

        for (c = 0; c < 4; ++c) {
            uint32_t pSad16x16[16][8], bestSad32x32[4], bestSad64x64[1], bestMv32x32[4], bestMv64x64[1];
            uint32_t pSad32x32[4][8];
            uint32_t mv = (uint32_t)(0x5eed1234u + (unsigned)c * 273689u);
            int k, r, s;
            for (r = 0; r < 16; ++r)
                for (s = 0; s < 8; ++s) pSad16x16[r][s] = svtd_pixel(r * 8 + s + c * 128, 0x7777u) * 1021u;
            for (k = 0; k < 4; ++k) {
                bestSad32x32[k] = (k % 2) ? 0x3FFFFFFFu : 6u;
                bestMv32x32[k]  = 0u;
            }
            bestSad64x64[0] = (c % 2) ? 0x3FFFFFFFu : 8u;
            bestMv64x64[0]  = 0u;
            for (r = 0; r < 4; ++r)
                for (s = 0; s < 8; ++s) pSad32x32[r][s] = 0;
            svt_ext_eight_sad_calculation_32x32_64x64_c(pSad16x16, bestSad32x32, bestSad64x64, bestMv32x32,
                                                        bestMv64x64, mv, pSad32x32);
            printf("e8sad3264 %d %u ", c, mv);
            {
                uint32_t chk = 2166136261u;
                for (r = 0; r < 4; ++r)
                    for (s = 0; s < 8; ++s) chk = (chk * 16777619u) ^ pSad32x32[r][s];
                printf("%u ", chk);
            }
            for (k = 0; k < 4; ++k) printf("%u %u ", bestSad32x32[k], bestMv32x32[k]);
            printf("%u %u\n", bestSad64x64[0], bestMv64x64[0]);
        }
    }

    // ---- sdist: get_scaled_picture_distance ----
    {
        static const int dists[8] = {0, 1, 2, 7, 8, 100, 1000, 65535};
        for (i = 0; i < 8; ++i)
            printf("sdist %d %u\n", dists[i], (unsigned)svt_aom_get_scaled_picture_distance((uint16_t)dists[i]));
    }

    // ---- meboost: apply_me_sa_boost (threshold boundaries + boost classes) ----
    {
        static const uint64_t sads[9] = {0, 8191, 8192, 12287, 12288, 16383, 16384, 16385, 100000};
        for (c = 1; c <= 3; ++c) {
            for (i = 0; i < 9; ++i) {
                int16_t w = (int16_t)(24 + 8 * i);
                int16_t h = (int16_t)(96 - 8 * i);
                apply_me_sa_boost(&w, &h, sads[i], c);
                printf("meboost %d %llu %d %d\n", c, (unsigned long long)sads[i], (int)w, (int)h);
            }
        }
    }

    return 0;
}
