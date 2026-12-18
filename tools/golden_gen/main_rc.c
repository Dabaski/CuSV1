// main_rc.c - the G1 independent-oracle golden driver for the l15_rc
// rate-control arithmetic. Includes svt_rc_gen.c (single TU) so the
// EXPECTED VALUES come from the COMPILED SVT C, never from the port.
//
// The drive is deterministic: fixed interesting-value arrays plus one fixed
// LCG. Every case prints ONE line: a function token, its input values, and
// the value the compiled SVT C returned. The committed expected_rc.txt is
// the verbatim stdout of this program (UTF-8, LF); the port test
// src/l15_rc/tests/test_rc_golden.cpp replays the same inputs against the
// port and compares line by line.
//
// P4-10a: CONFIG_ENABLE_HIGH_BIT_DEPTH=1 is defined before the generated
// include so the high-bit-depth (10/12-bit) qtx/lambda arms and tables are
// the live branch of the compiled SVT C oracle (matching the port's wired
// 10-bit support). The 8-bit rows are unchanged by this define.
#include <stdio.h>

#define CONFIG_ENABLE_HIGH_BIT_DEPTH 1
#include "svt_rc_gen.c"

static uint64_t svtd_lcg_state = 0x853c49e6748fea9bULL;

static uint64_t svtd_next(void) {
    svtd_lcg_state =
        svtd_lcg_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return svtd_lcg_state >> 11;  // 53 random bits
}

static int svtd_int(int lo, int hi) {
    return lo + (int)(svtd_next() % (uint64_t)(hi - lo + 1));
}

static double svtd_double(double lo, double hi) {
    return lo + (hi - lo) * ((double)svtd_next() / 9007199254740992.0);
}

static void print_double(double v) { printf("%.17g", v); }

// ---------------------------------------------------------------------------
// The lambda-family shim env: fills the minimal carrier structs from the
// case values (plumbing only; the arithmetic is the extracted functions').
// ---------------------------------------------------------------------------
typedef struct SvtdLambdaEnv {
    SequenceControlSet scs;
    EncodeContext enc_ctx;
    PictureParentControlSet ppcs;
    PictureControlSet pcs;
} SvtdLambdaEnv;

static void svtd_fill_lambda_env(SvtdLambdaEnv* env, int ft, int tl, int hier, int rtc, int smod,
                                 int dq, int r0d, int bqidx, int ut, const int* lambdaScales) {
    int i;
    for (i = 0; i < SVT_AV1_FRAME_UPDATE_TYPES; ++i) env->scs.static_config.lambda_scale_factors[i] = lambdaScales[i];
    env->scs.static_config.rtc = rtc;
    env->scs.stats_based_sb_lambda_modulation = smod;
    env->scs.encoder_bit_depth = EB_EIGHT_BIT;
    env->scs.first_pass_downsample = 0;
    env->scs.max_input_luma_width = 1920;
    env->scs.max_input_luma_height = 1080;
    env->scs.enc_ctx = &env->enc_ctx;
    env->scs.twopass.passes = 1;
    env->scs.static_config.pass = ENC_SINGLE_PASS;
    env->ppcs.scs = &env->scs;
    env->ppcs.frm_hdr.frame_type = (FrameType)ft;
    env->ppcs.frm_hdr.quantization_params.base_q_idx = bqidx;
    env->ppcs.frm_hdr.delta_q_params.delta_q_present = dq;
    env->ppcs.temporal_layer_index = (uint8_t)tl;
    env->ppcs.hierarchical_levels = (uint8_t)hier;
    env->ppcs.r0_delta_qp_md = r0d;
    env->ppcs.update_type = (SvtAv1FrameUpdateType)ut;
    env->pcs.ppcs = &env->ppcs;
    env->pcs.scs = &env->scs;
}

// The tpwq shim env: get_twopass_worst_quality reads scs + enc_ctx->rc +
// enc_ctx->rc_cfg through the ppcs wall.
typedef struct SvtdTpwqEnv {
    SequenceControlSet scs;
    EncodeContext enc_ctx;
    PictureParentControlSet ppcs;
} SvtdTpwqEnv;

static void svtd_fill_tpwq_env(SvtdTpwqEnv* env, int fpd, int w, int h, int bd, int us, int os,
                               int best, int worst) {
    env->scs.enc_ctx = &env->enc_ctx;
    env->scs.first_pass_downsample = fpd;
    env->scs.max_input_luma_width = w;
    env->scs.max_input_luma_height = h;
    env->scs.encoder_bit_depth = bd;
    env->enc_ctx.rc_cfg.under_shoot_pct = us;
    env->enc_ctx.rc_cfg.over_shoot_pct = os;
    env->enc_ctx.rc.best_quality = best;
    env->enc_ctx.rc.worst_quality = worst;
    env->ppcs.scs = &env->scs;
}

int main(void) {
    static const int qset[10] = {0, 1, 2, 7, 49, 100, 155, 200, 254, 255};
    static const int bds[3] = {EB_EIGHT_BIT, EB_TEN_BIT, EB_TWELVE_BIT};
    int i, j, c;

    // ---- q2q: convert_qindex_to_q (8/10/12-bit tables; HBD live) ----
    for (c = 0; c < 3; ++c) {
        for (i = 0; i < 10; ++i) {
            printf("q2q %d %d ", bds[c], qset[i]);
            print_double(svt_av1_convert_qindex_to_q(qset[i], bds[c]));
            printf("\n");
        }
    }

    // ---- qdelta: compute_qdelta over qstart/qtarget pairs derived from the
    // table (both sides re-derive the same doubles; values printed) ----
    {
        static const int qd[5] = {5, 30, 100, 180, 255};
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 5; ++j) {
                double qstart = svt_av1_convert_qindex_to_q(qd[i], EB_EIGHT_BIT);
                double qtarget = svt_av1_convert_qindex_to_q(qd[j], EB_EIGHT_BIT) * 1.1;
                printf("qdelta %d ", EB_EIGHT_BIT);
                print_double(qstart);
                printf(" ");
                print_double(qtarget);
                printf(" %d\n", svt_av1_compute_qdelta(qstart, qtarget, EB_EIGHT_BIT));
            }
        }
    }

    // ---- bpm: rc_bits_per_mb ----
    {
        static const double cfs[5] = {0.05, 0.7, 1.0, 1.5, 50.0};
        int c2;
        for (c = 0; c < 2; ++c) {              // frame type KEY/INTER
            for (j = 0; j < 2; ++j) {          // screen content flag
                for (c2 = 0; c2 < 10; ++c2) {  // qindex
                    int k;
                    for (k = 0; k < 5; ++k) {  // correction factor
                        int qindex = (c2 < 5) ? qset[c2] : 32 + c2 * 22;
                        if (qindex > 255) qindex = 255;
                        printf("bpm %d %d ", c, qindex);
                        print_double(cfs[k]);
                        printf(" %d %d %d\n", EB_EIGHT_BIT, j,
                               svt_av1_rc_bits_per_mb((FrameType)c, qindex, cfs[k], EB_EIGHT_BIT, j));
                    }
                }
            }
        }
    }

    // ---- fqbr: find_qindex_by_rate (LCG desired rates, varied bounds) ----
    for (c = 0; c < 96; ++c) {
        int desired = 200 + (int)(svtd_next() % 5000000ULL);
        int ft = c % 2;
        int screen = (c / 2) % 2;
        static const int bests[3] = {0, 40, 100};
        static const int worsts[3] = {255, 200, 180};
        int best = bests[c % 3];
        int worst = worsts[(c / 3) % 3];
        printf("fqbr %d %d %d %d %d %d %d\n", desired, EB_EIGHT_BIT, ft, screen, best, worst,
               find_qindex_by_rate(desired, EB_EIGHT_BIT, (FrameType)ft, screen, best, worst));
    }

    // ---- qdbr: compute_qdelta_by_rate ----
    {
        static const double ratios[4] = {0.5, 0.75, 1.0, 1.3};
        for (c = 0; c < 48; ++c) {
            int best = (c % 3) * 50;
            int worst = 180 + (c % 4) * 25;
            int ft = c % 2;
            int qindex = (int)(svtd_next() % 256ULL);
            double ratio = ratios[c % 4];
            int screen = (c / 2) % 2;
            RATE_CONTROL rc;
            rc.best_quality = best;
            rc.worst_quality = worst;
            printf("qdbr %d %d %d %d ", best, worst, ft, qindex);
            print_double(ratio);
            printf(" %d %d %d\n", EB_EIGHT_BIT, screen,
                   svt_av1_compute_qdelta_by_rate(&rc, (FrameType)ft, qindex, ratio, EB_EIGHT_BIT, screen));
        }
    }

    // ---- qsr: get_q_index_from_qstep_ratio ----
    {
        static const double rs[7] = {0.25, 0.5, 0.9, 1.0, 1.1, 2.0, 4.0};
        static const int leaves[6] = {0, 1, 49, 100, 200, 255};
        for (i = 0; i < 6; ++i) {
            for (j = 0; j < 7; ++j) {
                printf("qsr %d ", leaves[i]);
                print_double(rs[j]);
                printf(" %d %d\n", EB_EIGHT_BIT,
                       svt_av1_get_q_index_from_qstep_ratio(leaves[i], rs[j], EB_EIGHT_BIT));
            }
        }
    }

    // ---- kfr0: get_cqp_kf_boost_from_r0 (r0 floor + factor clamp + res) ----
    {
        static const double r0s[5] = {0.0, 0.05, 0.3, 0.8, 1.0};
        static const int ftks[6] = {-1, 1, 4, 9, 16, 100};
        static const int res[4] = {0, 3, 4, 6};
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 6; ++j) {
                for (c = 0; c < 4; ++c) {
                    printf("kfr0 ");
                    print_double(r0s[i]);
                    printf(" %d %d %d\n", ftks[j], res[c],
                           svt_av1_get_cqp_kf_boost_from_r0(r0s[i], ftks[j], (ResolutionRange)res[c]));
                }
            }
        }
    }

    // ---- gfur0: get_gfu_boost_from_r0_lap ----
    {
        static const double minfs[2] = {4.0, 7.0};
        static const double maxfs[2] = {10.0, 14.0};
        static const double r0s[4] = {0.0, 0.05, 0.3, 1.0};
        static const int ftks[3] = {1, 9, 64};
        for (i = 0; i < 2; ++i) {
            for (j = 0; j < 2; ++j) {
                for (c = 0; c < 4; ++c) {
                    int m;
                    for (m = 0; m < 3; ++m) {
                        printf("gfur0 ");
                        print_double(minfs[i]);
                        printf(" ");
                        print_double(maxfs[j]);
                        printf(" ");
                        print_double(r0s[c]);
                        printf(" %d %d\n", ftks[m],
                               svt_av1_get_gfu_boost_from_r0_lap(minfs[i], maxfs[j], r0s[c], ftks[m]));
                    }
                }
            }
        }
    }

    // ---- boost: calculate_boost_bits (all three arms + the overflow guard) ----
    {
        static const int fcs[5] = {0, 1, 3, 16, 100};
        static const int boosts[6] = {0, 100, 500, 2700, 4800, 5000};
        static const int64_t tgbs[4] = {0, 1000, 500000, 1LL << 30};
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 6; ++j) {
                for (c = 0; c < 4; ++c) {
                    printf("boost %d %d %lld %d\n", fcs[i], boosts[j], (long long)tgbs[c],
                           svt_av1_calculate_boost_bits(fcs[i], boosts[j], tgbs[c]));
                }
            }
        }
    }

    // ---- rdmq: compute_rd_mult_based_on_qindex (8/10/12-bit, HBD live) ----
    for (i = 0; i < 3; ++i) {
        for (j = 0; j < SVT_AV1_FRAME_UPDATE_TYPES; ++j) {
            for (c = 0; c < 10; ++c) {
                printf("rdmq %d %d %d %d\n", bds[i], j, qset[c],
                       svt_aom_compute_rd_mult_based_on_qindex(bds[i], (SvtAv1FrameUpdateType)j, qset[c]));
            }
        }
    }

    // ---- ulam: update_lambda (the shim-env family) ----
    for (c = 0; c < 64; ++c) {
        SvtdLambdaEnv env;
        int ft = c % 2;
        int tl = (c / 2) % 6;
        int hier = (c % 2) ? 5 : 3;
        int rtc = (c / 3) % 2;
        int smod = (c / 6) % 2;
        int dq = (c / 12) % 2;
        int r0d = (c / 24) % 2;
        int qi = (int)(svtd_next() % 256ULL);
        int meqi = (int)(svtd_next() % 256ULL);
        int bqidx = (int)(svtd_next() % 256ULL);
        int bd = (c % 4 == 0) ? EB_TEN_BIT : EB_EIGHT_BIT;
        int64_t rdmult = (int64_t)svtd_next() % 1000000000LL;
        int scales[SVT_AV1_FRAME_UPDATE_TYPES];
        for (i = 0; i < SVT_AV1_FRAME_UPDATE_TYPES; ++i) scales[i] = 128;
        svtd_fill_lambda_env(&env, ft, tl, hier, rtc, smod, dq, r0d, bqidx, SVT_AV1_KF_UPDATE, scales);
        printf("ulam %d %d %d %d %d %d %d %d %d %d %d %lld %u\n", ft, tl, hier, rtc, smod, dq, r0d, qi, meqi,
               bqidx, bd, (long long)rdmult, update_lambda(&env.pcs, (uint8_t)qi, (uint8_t)meqi, bd, rdmult));
    }

    // ---- rdm: compute_rd_mult (8-bit rows + bd 10/12 every 8th; HBD live) ----
    for (c = 0; c < 64; ++c) {
        SvtdLambdaEnv env;
        int ut = c % SVT_AV1_FRAME_UPDATE_TYPES;
        int ft = (c / 2) % 2;
        int tl = (c / 4) % 6;
        int hier = (c % 2) ? 5 : 3;
        int rtc = (c / 8) % 2;
        int smod = (c / 16) % 2;
        int dq = (c / 32) % 2;
        int r0d = (c / 12) % 2;
        int qi = (int)(svtd_next() % 256ULL);
        int meqi = (int)(svtd_next() % 256ULL);
        int bqidx = (int)(svtd_next() % 256ULL);
        int bd = (c % 8 == 0) ? EB_TEN_BIT : (c % 8 == 1) ? EB_TWELVE_BIT : EB_EIGHT_BIT;
        int scales[SVT_AV1_FRAME_UPDATE_TYPES];
        for (i = 0; i < SVT_AV1_FRAME_UPDATE_TYPES; ++i) scales[i] = 128;
        svtd_fill_lambda_env(&env, ft, tl, hier, rtc, smod, dq, r0d, bqidx, ut, scales);
        printf("rdm %d %d %d %d %d %d %d %d %d %d %d %d %u\n", ut, ft, tl, hier, rtc, smod, dq, r0d, qi, meqi,
               bqidx, bd, svt_aom_compute_rd_mult(&env.pcs, (uint8_t)qi, (uint8_t)meqi, bd));
    }

    // ---- flam: compute_fast_lambda ----
    for (c = 0; c < 64; ++c) {
        SvtdLambdaEnv env;
        int ft = (c / 4) % 2;
        int tl = (c / 8) % 6;
        int hier = (c % 2) ? 5 : 3;
        int rtc = (c / 2) % 2;
        int smod = (c / 16) % 2;
        int dq = (c / 32) % 2;
        int r0d = (c / 6) % 2;
        int qi = (int)(svtd_next() % 256ULL);
        int meqi = (int)(svtd_next() % 256ULL);
        int bqidx = (int)(svtd_next() % 256ULL);
        int bd = (c % 4 == 0) ? EB_TEN_BIT : EB_EIGHT_BIT;
        int scales[SVT_AV1_FRAME_UPDATE_TYPES];
        for (i = 0; i < SVT_AV1_FRAME_UPDATE_TYPES; ++i) scales[i] = 128;
        svtd_fill_lambda_env(&env, ft, tl, hier, rtc, smod, dq, r0d, bqidx, SVT_AV1_KF_UPDATE, scales);
        printf("flam %d %d %d %d %d %d %d %d %d %d %d %u\n", ft, tl, hier, rtc, smod, dq, r0d, qi, meqi,
               bqidx, bd, svt_aom_compute_fast_lambda(&env.pcs, (uint8_t)qi, (uint8_t)meqi, bd));
    }

    // ---- lass: lambda_assign (bd 8 only: the 10/12 else-arm leaves the
    // caller's values in place - uninitializable in a golden, PARKED) ----
    for (c = 0; c < 32; ++c) {
        SvtdLambdaEnv env;
        int ut = c % SVT_AV1_FRAME_UPDATE_TYPES;
        int ft = (c / 2) % 2;
        int tl = (c / 4) % 6;
        int hier = (c % 2) ? 5 : 3;
        int rtc = (c / 8) % 2;
        int smod = (c / 16) % 2;
        int qi = (int)(svtd_next() % 256ULL);
        int bqidx = (int)(svtd_next() % 256ULL);
        int scales[SVT_AV1_FRAME_UPDATE_TYPES];
        uint32_t fastLambda = 0, fullLambda = 0;
        int k;
        for (k = 0; k < SVT_AV1_FRAME_UPDATE_TYPES; ++k) scales[k] = 100 + k * 13;
        svtd_fill_lambda_env(&env, ft, tl, hier, rtc, smod, 0, 0, bqidx, ut, scales);
        svt_aom_lambda_assign(&env.pcs, &fastLambda, &fullLambda, EB_EIGHT_BIT, (uint8_t)qi, 0);
        printf("lass %d %d %d %d %d %d %d %d %d %u %u\n", ut, ft, tl, hier, rtc, smod, qi, bqidx,
               scales[ut], (unsigned)fastLambda, (unsigned)fullLambda);
    }

    // ---- ccf: calc_correction_factor ----
    {
        static const double errs[6] = {0.0, 1.0, 24.5, 96.0, 480.0, 1000.0};
        static const int qs[6] = {0, 31, 32, 100, 224, 255};
        for (i = 0; i < 6; ++i) {
            for (j = 0; j < 6; ++j) {
                printf("ccf ");
                print_double(errs[i]);
                printf(" %d ", qs[j]);
                print_double(calc_correction_factor(errs[i], qs[j]));
                printf("\n");
            }
        }
    }

    // ---- qbpm: qbpm_enumerator ----
    {
        static const int tols[6] = {0, 10, 25, 50, 75, 100};
        for (i = 0; i < 6; ++i) printf("qbpm %d %d\n", tols[i], qbpm_enumerator(tols[i]));
    }

    // ---- fqrc: find_qindex_by_rate_with_correction ----
    for (c = 0; c < 64; ++c) {
        int desired = 100 + (int)(svtd_next() % 2000000ULL);
        double err = svtd_double(0.0, 500.0);
        static const double gwfs[3] = {0.5, 1.0, 1.5};
        static const int tols[3] = {25, 50, 75};
        static const int bests[3] = {0, 40, 100};
        static const int worsts[3] = {255, 200, 180};
        double gwf = gwfs[c % 3];
        int tol = tols[(c / 3) % 3];
        int best = bests[(c / 9) % 3];
        int worst = worsts[c % 3];
        printf("fqrc %d %d ", desired, EB_EIGHT_BIT);
        print_double(err);
        printf(" ");
        print_double(gwf);
        printf(" %d %d %d %d\n", tol, best, worst,
               find_qindex_by_rate_with_correction(desired, EB_EIGHT_BIT, err, gwf, tol, best, worst));
    }

    // ---- tpwq: get_twopass_worst_quality ----
    for (c = 0; c < 48; ++c) {
        SvtdTpwqEnv env;
        static const int ws[4] = {640, 1280, 1920, 3840};
        static const int hs[4] = {360, 720, 1080, 2160};
        static const int usos[3] = {25, 50, 70};
        static const double iazs[4] = {0.0, 0.3, 1.0, 1.5};
        static const double gwfs[3] = {0.75, 1.0, 1.25};
        int fpd = c % 2;
        int w = ws[(c / 2) % 4];
        int h = hs[(c / 3) % 4];
        int us = usos[(c / 4) % 3];
        int os = usos[c % 3];
        int bw = (c % 3 == 0) ? 0 : (c % 3 == 1) ? 5000 : 500000;
        double sectionErr = svtd_double(0.0, 100000.0);
        double iaz = iazs[(c / 5) % 4];
        double gwf = gwfs[(c / 7) % 3];
        int best = (c % 3) * 50;
        int worst = 180 + (c % 4) * 25;
        svtd_fill_tpwq_env(&env, fpd, w, h, EB_EIGHT_BIT, us, os, best, worst);
        printf("tpwq %d %d %d %d %d %d %d ", fpd, w, h, EB_EIGHT_BIT, us, os, bw);
        print_double(sectionErr);
        printf(" ");
        print_double(iaz);
        printf(" ");
        print_double(gwf);
        printf(" %d %d %d\n", best, worst,
               get_twopass_worst_quality(&env.ppcs, sectionErr, iaz, bw, gwf));
    }

    // ---- cawq: calculate_active_worst_quality ----
    for (c = 0; c < 48; ++c) {
        SvtdTpwqEnv env;
        GF_GROUP_STATS gf;
        static const int bgis[3] = {1, 4, 8};
        static const int awqIns[4] = {48, 100, 183, 255};
        static const int tbrs[3] = {0, 1000000, 5000000};
        static const int gfWorstQs[3] = {60, 172, 240};
        static const int mbRowsList[2] = {36, 68};
        int bgi = bgis[c % 3];
        int64_t gfbits = (int64_t)(svtd_next() % 100000000ULL);
        int64_t vbrOff = (int64_t)(svtd_next() % 200000000ULL) - 100000000LL;
        int awqIn = awqIns[(c / 3) % 4];
        int bd = EB_EIGHT_BIT;
        int fpd = c % 2;
        int us = 25 + (c / 4) % 3 * 20;
        int os = 70 - (c / 5) % 3 * 20;
        int tbr = tbrs[(c / 6) % 3];
        int gop = (c / 7) % 2;
        int passes = (c % 2) ? 2 : 1;
        int scsPass = (c % 4 < 2) ? ENC_SINGLE_PASS : ENC_SECOND_PASS;
        double gfErr = svtd_double(0.0, 50000.0);
        double gfRaw = svtd_double(0.0, 500.0);
        double gfSkip = svtd_double(0.0, 100.0);
        double gfIaz = svtd_double(0.0, 200.0);
        int gfWorstQ = gfWorstQs[(c / 11) % 3];
        int mbRows = mbRowsList[c % 2];
        env.scs.enc_ctx = &env.enc_ctx;
        env.scs.first_pass_downsample = fpd;
        env.scs.max_input_luma_width = 1920;
        env.scs.max_input_luma_height = 1080;
        env.scs.encoder_bit_depth = bd;
        env.scs.static_config.target_bit_rate = tbr;
        env.scs.static_config.gop_constraint_rc = gop;
        env.scs.static_config.pass = scsPass;
        env.scs.twopass.passes = passes;
        env.enc_ctx.rc_cfg.under_shoot_pct = us;
        env.enc_ctx.rc_cfg.over_shoot_pct = os;
        env.enc_ctx.rc.baseline_gf_interval = bgi;
        env.enc_ctx.rc.gf_group_bits = gfbits;
        env.enc_ctx.rc.vbr_bits_off_target = vbrOff;
        env.enc_ctx.rc.active_worst_quality = awqIn;
        env.enc_ctx.rc.best_quality = 0;
        env.enc_ctx.rc.worst_quality = 255;
        env.ppcs.scs = &env.scs;
        gf.gf_group_err = gfErr;
        gf.gf_stat_struct.worst_qindex = (uint8_t)gfWorstQ;
        gf.gf_group_raw_error = gfRaw;
        gf.gf_group_skip_pct = gfSkip;
        gf.gf_group_inactive_zone_rows = gfIaz;
        calculate_active_worst_quality(&env.ppcs, gf);
        printf("cawq %d %lld %lld %d %d %d %d %d %d %d %d %d %d %d %d ", bgi, (long long)gfbits,
               (long long)vbrOff, awqIn, bd, fpd, 1920, 1080, us, os, tbr, gop, passes,
               (int)scsPass, mbRows);
        print_double(gfErr);
        printf(" ");
        print_double(gfRaw);
        printf(" ");
        print_double(gfSkip);
        printf(" ");
        print_double(gfIaz);
        printf(" %d %d\n", gfWorstQ, env.enc_ctx.rc.active_worst_quality);
    }

    return 0;
}
