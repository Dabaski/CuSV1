// main_a3w.c - the A3 independent-oracle golden driver for the l17_inter
// warped-motion + RANSAC + inter-prediction pure surface. Includes
// svt_a3w_gen.c (single TU) so the EXPECTED VALUES come from the COMPILED
// SVT C, never from the port.
//
// Deterministic like main_a3m.c: every fixture value is a pure function of
// its case index. The committed expected_a3w.txt is the verbatim stdout
// (UTF-8, LF); the port test src/l17_inter/tests/test_inter_golden.cpp
// replays the same inputs against the port and compares line by line.
//
// NO shared scaffolding is needed on this side: every extracted function is
// self-contained (buffers and structs are the only inputs, and the struct
// carriers are plumbing defined identically in the test).
#include <stdio.h>

#include "svt_a3w_gen.c"

// The deterministic byte fill: the same pure-index hash main_a3m.c uses.
static uint8_t svtd_pixel(int index, uint32_t salt) {
    uint32_t v = (uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (uint8_t)(v & 0xFF);
}

#define SVTD_WREF_STRIDE 96
#define SVTD_WREF_DIM 96
#define SVTD_WPRED_STRIDE 96

static uint8_t svtd_wref[SVTD_WREF_STRIDE * SVTD_WREF_DIM];
static uint8_t svtd_wpred[SVTD_WPRED_STRIDE * SVTD_WREF_DIM];
static uint8_t svtd_hbd8[SVTD_WREF_STRIDE * SVTD_WREF_DIM];
static uint8_t svtd_hbd2[SVTD_WREF_STRIDE * SVTD_WREF_DIM];
static uint16_t svtd_hpred[SVTD_WPRED_STRIDE * SVTD_WREF_DIM];
static uint16_t svtd_hconv[SVTD_WPRED_STRIDE * SVTD_WREF_DIM];

static void print_wmmat(const int32_t* m) {
    int i;
    for (i = 0; i < MAX_PARAMDIM; ++i) printf(" %d", (int)m[i]);
}

// A checksum fold over a byte buffer (mirrored verbatim in the port test).
static uint32_t svtd_buf_checksum(const uint8_t* p, int stride, int w, int h) {
    uint32_t chk = 2166136261u;
    int      r, c;
    for (r = 0; r < h; ++r)
        for (c = 0; c < w; ++c) chk = (chk * 16777619u) ^ p[r * stride + c];
    return chk;
}

static uint32_t svtd_buf16_checksum(const uint16_t* p, int stride, int w, int h) {
    uint32_t chk = 2166136261u;
    int      r, c;
    for (r = 0; r < h; ++r)
        for (c = 0; c < w; ++c) chk = (chk * 16777619u) ^ (uint32_t)p[r * stride + c];
    return chk;
}

// The SeqHeader-carrier fill for svt_av1_dist_wtd_comp_weight_assign and
// svt_aom_get_relative_dist_enc (the extracts read only the two
// order_hint_info fields).
static void svtd_dwca(int enable, int bits, int cur, int bck, int fwd, int compoundIdx, int orderIdx, int* fwdOff,
                      int* bckOff, int* use, int isCompound) {
    SeqHeader sh;
    sh.order_hint_info.enable_order_hint = enable;
    sh.order_hint_info.order_hint_bits   = bits;
    svt_av1_dist_wtd_comp_weight_assign(&sh, cur, bck, fwd, compoundIdx, orderIdx, fwdOff, bckOff, use, isCompound);
}

static int svtd_rdist(int enable, int bits, int refHint, int orderHint) {
    SeqHeader sh;
    sh.order_hint_info.enable_order_hint = enable;
    sh.order_hint_info.order_hint_bits   = bits;
    return svt_aom_get_relative_dist_enc(&sh, refHint, orderHint);
}

int main(void) {
    int i, j, c;

    for (i = 0; i < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++i) svtd_wref[i] = svtd_pixel(i, 0x3A3Au);

    // ---- rdiv64 / rdiv32: resolve_divisor (powers of two + neighbors) ----
    {
        static const uint64_t d64[12] = {1,  2,  3,  7,  255, 256, 257,
                                         1024, 65535, 1ULL << 20, 1ULL << 40, 0xAAAAAAAAULL};
        for (i = 0; i < 12; ++i) {
            int16_t shift = 0;
            const int y = (int)resolve_divisor_64(d64[i], &shift);
            printf("rdiv64 %llu %d %d\n", (unsigned long long)d64[i], y, (int)shift);
        }
        {
            static const uint32_t d32[10] = {1, 2, 3, 7, 255, 256, 257, 1024, 65535, 0xAAAAAAAAu};
            for (i = 0; i < 10; ++i) {
                int16_t shift = 0;
                const int y = (int)resolve_divisor_32(d32[i], &shift);
                printf("rdiv32 %u %d %d\n", d32[i], y, (int)shift);
            }
        }
    }

    // ---- msnd / msdg: get_mult_shift (clamp boundaries inside the draws) ----
    for (i = 0; i < 16; ++i) {
        const int64_t px = (int64_t)(i * 9871 - 70000) * (1 + i % 3);
        const int16_t idet = (int16_t)(8192 + (i % 8) * 512 + (i % 2) * 13);
        const int shift = i % 17;
        printf("msnd %lld %d %d %d\n", (long long)px, (int)idet, shift,
               (int)get_mult_shift_ndiag(px, idet, shift));
        printf("msdg %lld %d %d %d\n", (long long)px, (int)idet, shift,
               (int)get_mult_shift_diag(px, idet, shift));
    }

    // ---- affval / shearval: the two gates ----
    for (i = -4; i <= 12; i += 2) {
        WarpedMotionParams wm;
        wm.wmtype = AFFINE;
        wm.wmmat[2] = i * 4096;
        printf("affval %d %d\n", i * 4096, is_affine_valid(&wm));
    }
    for (i = 0; i < 12; ++i) {
        const int16_t a = (int16_t)(i * 1024 - 4096);
        const int16_t b = (int16_t)(i * 512);
        const int16_t g = (int16_t)(i * 256 - 1024);
        const int16_t d = (int16_t)(i * 128);
        printf("shearval %d %d %d %d %d\n", (int)a, (int)b, (int)g, (int)d,
               is_affine_shear_allowed(a, b, g, d));
    }

    // ---- shear: svt_get_shear_params (wmmat grid; identity + shear-safe +
    // shear-violating cases) ----
    {
        static const int mats[10][6] = {
            {0, 0, 65536, 0, 0, 65536},          // identity
            {100, -50, 66000, 200, 300, 65500},  // small shear
            {0, 0, 70000, 300, -200, 66000},     // larger shear
            {0, 0, 50000, 0, 0, 50000},          // zoom only
            {0, 0, 80000, 1000, 1000, 80000},    // near the shear gate
            {0, 0, 90000, 2000, -1500, 95000},   // likely gate violation
            {-300, 400, 65536, -500, 600, 65536},
            {0, 0, 1 << 17, 0, 0, 1 << 16},
            {0, 0, -65536, 0, 0, 65536},         // mat[2] <= 0 -> invalid affine
            {0, 0, 65536, 4000, 4000, 65536},    // large shear -> gate violation
        };
        for (i = 0; i < 10; ++i) {
            WarpedMotionParams wm;
            int k;
            wm.wmtype = AFFINE;
            wm.invalid = 0;
            wm.alpha = wm.beta = wm.gamma = wm.delta = 0;
            for (k = 0; k < MAX_PARAMDIM; ++k) wm.wmmat[k] = mats[i][k];
            printf("shear %d", svt_get_shear_params(&wm));
            printf(" %d %d %d %d", (int)wm.alpha, (int)wm.beta, (int)wm.gamma, (int)wm.delta);
            print_wmmat(wm.wmmat);
            printf("\n");
        }
    }

    // ---- fproj: svt_find_projection (deterministic sample grids) ----
    {
        static const int bsizes[4] = {BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64};
        static const int mvs[4][2] = {{0, 0}, {32, -16}, {-64, 48}, {128, -128}};
        for (c = 0; c < 4; ++c) {
            const int np = 8;
            int32_t pts1[2 * 8], pts2[2 * 8];
            WarpedMotionParams wm;
            Mv mv;
            int k;
            for (k = 0; k < np; ++k) {
                pts1[2 * k + 0] = 8 * k - 24 + ((c * 13 + k * 7) % 11) - 5;
                pts1[2 * k + 1] = 8 * ((k + 1) % np) - 24 + ((c * 5 + k * 3) % 9) - 4;
                pts2[2 * k + 0] = pts1[2 * k + 0] + (c - 1) * 3 + (k % 3);
                pts2[2 * k + 1] = pts1[2 * k + 1] + (2 - c) * 2 - (k % 2);
            }
            mv.x = (int16_t)mvs[c][0];
            mv.y = (int16_t)mvs[c][1];
            memset(&wm, 0, sizeof(wm));
            wm.wmtype = ROTZOOM;
            printf("fproj %d %d %d %d %d %d", np, bsizes[c], (int)mv.x, (int)mv.y, c, c / 2);
            for (k = 0; k < 2 * np; ++k) printf(" %d", (int)pts1[k]);
            for (k = 0; k < 2 * np; ++k) printf(" %d", (int)pts2[k]);
            {
                const int ret = (int)svt_find_projection(np, pts1, pts2, (BlockSize)bsizes[c], mv, &wm, c, c / 2);
                printf(" %d", ret);
                print_wmmat(wm.wmmat);
                printf("\n");
            }
        }
    }

    // ---- warp: svt_av1_warp_affine_c + svt_warp_plane over safe models ----
    {
        // wmmat sets near identity so the derived alpha/beta/gamma/delta keep
        // the filter offsets inside the table (the shear-allowed regime).
        static const int mats[6][6] = {
            {0, 0, 65536, 0, 0, 65536},
            {512, -256, 66000, 100, -80, 65400},
            {-1024, 512, 65000, -200, 300, 65800},
            {2048, -1024, 64536, 300, -400, 66200},
            {-4096, 2048, 67000, -500, 600, 64000},
            {8192, -4096, 63500, 700, -800, 67500},
        };
        static const int16_t abgd[6][4] = {
            {0, 0, 0, 0}, {128, -96, 64, -32}, {-256, 192, -128, 96}, {384, -288, 224, -160},
            {-512, 384, -288, 224}, {640, -480, 352, -288},
        };
        for (c = 0; c < 6; ++c) {
            ConvolveParams cp;
            int k;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            memset(svtd_wpred, 0, sizeof(svtd_wpred));
            svt_av1_warp_affine_c(mats[c], svtd_wref, 64, 64, SVTD_WREF_STRIDE, svtd_wpred, 0, 0, 64, 64,
                                  SVTD_WPRED_STRIDE, 0, 0, &cp, abgd[c][0], abgd[c][1], abgd[c][2], abgd[c][3]);
            printf("warp %d ", c);
            for (k = 0; k < MAX_PARAMDIM; ++k) printf("%d ", (int)mats[c][k]);
            printf("%d %d %d %d %u\n", (int)abgd[c][0], (int)abgd[c][1], (int)abgd[c][2], (int)abgd[c][3],
                   svtd_buf_checksum(svtd_wpred, SVTD_WPRED_STRIDE, 64, 64));
        }
        // A cropped pass: p_rect (8, 8, 32, 32) inside a 64x64 frame.
        {
            ConvolveParams cp;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            memset(svtd_wpred, 0, sizeof(svtd_wpred));
            svt_av1_warp_affine_c(mats[1], svtd_wref, 64, 64, SVTD_WREF_STRIDE, svtd_wpred, 8, 8, 32, 32,
                                  SVTD_WPRED_STRIDE, 0, 0, &cp, abgd[1][0], abgd[1][1], abgd[1][2], abgd[1][3]);
            printf("warpc 1 %u\n", svtd_buf_checksum(svtd_wpred + 8 * SVTD_WPRED_STRIDE + 8, SVTD_WPRED_STRIDE, 32, 32));
        }
        // wplane: the ROTZOOM expansion path (wmmat[5] = wmmat[2], [4] = -[3])
        // and the AFFINE passthrough; pred bytes emitted for identity check.
        for (c = 0; c < 6; ++c) {
            WarpedMotionParams wm;
            ConvolveParams cp;
            wm.wmtype = (c % 2) ? AFFINE : ROTZOOM;
            for (j = 0; j < MAX_PARAMDIM; ++j) wm.wmmat[j] = mats[c][j];
            wm.alpha = abgd[c][0];
            wm.beta = abgd[c][1];
            wm.gamma = abgd[c][2];
            wm.delta = abgd[c][3];
            wm.invalid = 0;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            memset(svtd_wpred, 0, sizeof(svtd_wpred));
            svt_warp_plane(&wm, svtd_wref, 64, 64, SVTD_WREF_STRIDE, svtd_wpred, 0, 0, 64, 64, SVTD_WPRED_STRIDE, 0,
                           0, &cp);
            printf("wplane %d %d", c, (int)wm.wmtype);
            print_wmmat(wm.wmmat);
            printf(" %u\n", svtd_buf_checksum(svtd_wpred, SVTD_WPRED_STRIDE, 64, 64));
        }
    }

    // ---- selsamp: svt_aom_select_samples ----
    {
        static const int lens[4] = {4, 6, 8, 12};
        static const int bsize = BLOCK_16X16;
        for (c = 0; c < 4; ++c) {
            const int len = lens[c];
            int32_t pts[2 * 12], ptsInref[2 * 12];
            int32_t pts0[2 * 12], ptsInref0[2 * 12];
            Mv mv;
            uint8_t ret;
            int k;
            for (k = 0; k < len; ++k) {
                pts0[2 * k + 0] = -32 + k * 8;
                pts0[2 * k + 1] = -24 + ((k * 13) % 40);
                ptsInref0[2 * k + 0] = pts0[2 * k + 0] + ((k % 3) - 1) * (c + 1) * 6;
                ptsInref0[2 * k + 1] = pts0[2 * k + 1] + ((k % 2) ? -1 : 1) * (c + 1) * 5;
            }
            mv.x = (int16_t)(8 * (c - 1));
            mv.y = (int16_t)(8 * (1 - c));
            memcpy(pts, pts0, sizeof(pts));
            memcpy(ptsInref, ptsInref0, sizeof(ptsInref));
            ret = svt_aom_select_samples(mv, pts, ptsInref, len, (BlockSize)bsize);
            printf("selsamp %d %d %d %d %u", c, (int)mv.x, (int)mv.y, len, (unsigned)ret);
            for (k = 0; k < len; ++k) printf(" %d %d", (int)pts[2 * k], (int)pts[2 * k + 1]);
            for (k = 0; k < len; ++k) printf(" %d %d", (int)ptsInref[2 * k], (int)ptsInref[2 * k + 1]);
            printf("\n");
        }
    }

    // ---- lcg: the random.h family (independent draws per line) ----
    {
        static const uint32_t seeds[5] = {1u, 0xDEADBEEFu, 12345u, 0xAAAAAAAAu, 7u};
        for (c = 0; c < 5; ++c) {
            uint32_t st = seeds[c];
            printf("lcg %u n %u\n", seeds[c], lcg_next(&st));
            st = seeds[c];
            printf("lcg %u r16 %u\n", seeds[c], lcg_rand16(&st));
            st = seeds[c];
            printf("lcg %u ri %u %u\n", seeds[c], 100u, lcg_randint(&st, 100u));
            st = seeds[c];
            printf("lcg %u rr %u %u %u\n", seeds[c], 10u, 90u, lcg_randrange(&st, 10u, 90u));
            {
                int out[4];
                st = seeds[c];
                lcg_pick(24, 4, out, &st);
                printf("lcg %u pk %d %d %d %d %d\n", seeds[c], 24, out[0], out[1], out[2], out[3]);
            }
        }
    }

    // ---- lins: linsolve (nonsingular + singular + n=3) ----
    {
        double a2[4], b2[2], x2[2];
        // case 0: nonsingular
        x2[0] = 0.0; x2[1] = 0.0;
        a2[0] = 4.0; a2[1] = 1.0; a2[2] = 2.0; a2[3] = 3.0;
        b2[0] = 5.0; b2[1] = 6.0;
        printf("lins 2 0 %d %.17g %.17g\n", (int)linsolve(2, a2, 2, b2, x2), x2[0], x2[1]);
        // case 1: singular (x stays zero-initialized on the early return)
        x2[0] = 0.0; x2[1] = 0.0;
        a2[0] = 1.0; a2[1] = 2.0; a2[2] = 2.0; a2[3] = 4.0;
        b2[0] = 1.0; b2[1] = 2.0;
        printf("lins 2 1 %d %.17g %.17g\n", (int)linsolve(2, a2, 2, b2, x2), x2[0], x2[1]);
        // case 2: n=3
        {
            double a3[9] = {2, 1, -1, -3, -1, 2, -2, 1, 2};
            double b3[3] = {8, -11, -3}, x3[3] = {0, 0, 0};
            printf("lins 3 2 %d %.17g %.17g %.17g\n", (int)linsolve(3, a3, 3, b3, x3), x3[0], x3[1], x3[2]);
        }
    }

    // ---- ftrn / frtz / faff: the RANSAC fitting trio ----
    {
        // Deterministic correspondence sets: a near-translation, a
        // near-rotzoom and a near-affine field over an 8-point grid.
        static const int kinds[3] = {0, 1, 2};
        Correspondence pts[16];
        int idx[8];
        double params[6];
        int k;
        for (k = 0; k < 3; ++k) {
            int g;
            for (g = 0; g < 8; ++g) {
                const int gx = g % 4, gy = g / 4;
                pts[g].x = 16 * gx;
                pts[g].y = 16 * gy;
                pts[g].rx = pts[g].x + (k == 0 ? 3 : (gx - 1) * 2) + (g % 2);
                pts[g].ry = pts[g].y + (k == 0 ? -2 : (gy - 1) * 2) - (g % 2);
            }
            for (g = 0; g < 8; ++g) idx[g] = g;
            printf("ftrn %d ", k);
            printf("%d", (int)find_translation(pts, idx, 8, params));
            for (g = 0; g < 6; ++g) printf(" %.17g", params[g]);
            printf("\n");
            printf("frtz %d ", k);
            printf("%d", (int)find_rotzoom(pts, idx, 8, params));
            for (g = 0; g < 6; ++g) printf(" %.17g", params[g]);
            printf("\n");
            printf("faff %d ", k);
            printf("%d", (int)find_affine(pts, idx, 8, params));
            for (g = 0; g < 6; ++g) printf(" %.17g", params[g]);
            printf("\n");
        }
    }

    // ---- strn / saff: the scoring pair + the comparison pair ----
    {
        Correspondence pts[8];
        double mat[6];
        RANSAC_MOTION ma, mb;
        int inl[16];
        int k, g;
        for (g = 0; g < 8; ++g) {
            const int gx = g % 4, gy = g / 4;
            pts[g].x = 16 * gx;
            pts[g].y = 16 * gy;
            pts[g].rx = pts[g].x + 2 + (g % 3);
            pts[g].ry = pts[g].y - 1 - (g % 2);
        }
        mat[0] = 2.5; mat[1] = -1.25; mat[2] = 1.0; mat[3] = 0.0; mat[4] = 0.0; mat[5] = 1.0;
        ma.inlier_indices = inl;
        score_translation(mat, pts, 8, &ma);
        printf("strn %d %.17g", ma.num_inliers, ma.sse);
        for (g = 0; g < ma.num_inliers; ++g) printf(" %d", ma.inlier_indices[g]);
        printf("\n");
        score_affine(mat, pts, 8, &ma);
        printf("saff %d %.17g", ma.num_inliers, ma.sse);
        for (g = 0; g < ma.num_inliers; ++g) printf(" %d", ma.inlier_indices[g]);
        printf("\n");
        mb.num_inliers = 4;
        mb.sse = 3.5;
        mb.inlier_indices = NULL;
        printf("cmpmo %d %d\n", compare_motions(&ma, &mb), compare_motions(&mb, &ma));
        printf("isbmo %d %d\n", (int)is_better_motion(&ma, &mb), (int)is_better_motion(&mb, &ma));
        (void)k;
    }

    // ---- ransac: svt_aom_ransac end-to-end over the three model types ----
    {
        static const int types[3] = {TRANSLATION, ROTZOOM, AFFINE};
        for (c = 0; c < 3; ++c) {
            Correspondence pts[24];
            MotionModel mm[1];
            int inl[2 * 24];
            bool allocFailed = false;
            int g;
            // A near-rigid field with a few outliers: inliers lie on an
            // affine map (tx, ty, a), outliers are perturbed hard.
            const int npoints = 24;
            for (g = 0; g < npoints; ++g) {
                const int gx = g % 6, gy = g / 6;
                pts[g].x = 10 * gx + 3 * gy;
                pts[g].y = 10 * gy - 2 * gx;
                if (g % 7 == 3) {  // outliers
                    pts[g].rx = pts[g].x + 40 + g;
                    pts[g].ry = pts[g].y - 35 - g;
                } else {
                    pts[g].rx = pts[g].x + 5 + (g % 2);
                    pts[g].ry = pts[g].y + 3 - (g % 2);
                }
            }
            mm[0].inliers = inl;
            mm[0].num_inliers = 0;
            {
                const int ok = (int)svt_aom_ransac(pts, npoints, (TransformationType)types[c], mm, 1, &allocFailed);
                printf("ransac %d %d %d %d", c, ok, (int)allocFailed, mm[0].num_inliers);
                for (g = 0; g < MAX_PARAMDIM; ++g) printf(" %.17g", mm[0].params[g]);
                for (g = 0; g < 2 * mm[0].num_inliers; ++g) printf(" %d", mm[0].inliers[g]);
                printf("\n");
            }
        }
    }

    // ---- divm: the div_mult table (32 entries) ----
    for (i = 0; i < 32; ++i) printf("divm %d %d\n", i, (int)div_mult[i]);

    // ---- mcmp: is_masked_compound_type ----
    for (i = 0; i < 5; ++i) printf("mcmp %d %d\n", i, svt_aom_is_masked_compound_type((CompoundType)i));

    // ---- rdist: get_relative_dist_enc ----
    {
        static const int bits[4] = {4, 8, 12, 16};
        for (i = 0; i < 4; ++i) {
            for (j = 0; j < 8; ++j) {
                const int ref = (j * 37) % (1 << bits[i]);
                const int hint = (j * 91 + 13) % (1 << bits[i]);
                printf("rdist 1 %d %d %d %d\n", bits[i], ref, hint, svtd_rdist(1, bits[i], ref, hint));
            }
        }
        printf("rdist 0 8 5 9 %d\n", svtd_rdist(0, 8, 5, 9));
    }

    // ---- sfps / fp2cps / setupsfx / setupsfy: the scale-factor chain ----
    {
        static const int pairs[8][2] = {{64, 64}, {1920, 1080}, {1080, 1920}, {64, 128},
                                        {128, 64}, {33, 17}, {17, 33}, {8, 8}};
        for (i = 0; i < 8; ++i) {
            for (j = 0; j < 8; ++j) {
                const int32_t v = get_fixed_point_scale_factor(pairs[i][0], pairs[j][1]);
                printf("sfps %d %d %d %d\n", pairs[i][0], pairs[j][1], (int)v,
                       (int)fixed_point_scale_to_coarse_point_scale(v));
            }
        }
        static const int frames[6][4] = {{64, 64, 64, 64}, {1920, 1080, 960, 540}, {960, 540, 1920, 1080},
                                         {64, 128, 128, 256}, {3200, 1800, 64, 64}, {64, 64, 48, 48}};
        for (i = 0; i < 6; ++i) {
            ScaleFactors sf;
            memset(&sf, 0, sizeof(sf));
            svt_av1_setup_scale_factors_for_frame(&sf, frames[i][0], frames[i][1], frames[i][2], frames[i][3]);
            printf("setupsf %d %d %d %d %d %d %d %d\n", frames[i][0], frames[i][1], frames[i][2],
                   frames[i][3], (int)sf.x_scale_fp, (int)sf.y_scale_fp, (int)sf.x_step_q4, (int)sf.y_step_q4);
        }
        // The scale-value functions driven DIRECTLY (the setup path's fn
        // pointers are caller-visible state; for the INVALID frame case they
        // stay unset, so the direct calls are the contract-observable form).
        {
            static const int xfps[5] = {16384, 8192, 32768, 21845, -1};
            static const int yfps[5] = {16384, 8192, 32768, 21845, -1};
            static const int vals[6] = {-33, 0, 7, 13, 100, 1000};
            for (i = 0; i < 5; ++i) {
                for (j = 0; j < 6; ++j) {
                    ScaleFactors sf;
                    memset(&sf, 0, sizeof(sf));
                    sf.x_scale_fp = xfps[i];
                    sf.y_scale_fp = yfps[i];
                    printf("sfx %d %d %d\n", vals[j], xfps[i], (int)scaled_x(vals[j], &sf));
                    printf("sfy %d %d %d\n", vals[j], yfps[i], (int)scaled_y(vals[j], &sf));
                    printf("sfu %d %d\n", vals[j], (int)unscaled_value(vals[j], &sf));
                }
            }
        }
    }

    // ---- hass / revsx: has_scale + revert_scale_extra_bits ----
    for (i = 0; i < 4; ++i) {
        for (j = 0; j < 4; ++j) {
            const int xs = (i == 0) ? 16 : 16 + i * 4;
            const int ys = (j == 0) ? 16 : 16 + j * 4;
            SubpelParams sp;
            sp.subpel_x = xs * 16;
            sp.subpel_y = ys * 16;
            sp.xs = xs;
            sp.ys = ys;
            revert_scale_extra_bits(&sp);
            printf("hass %d %d %d %d %d %d\n", xs, ys, (int)sp.subpel_x, (int)sp.subpel_y, (int)sp.xs, (int)sp.ys);
        }
    }

    // ---- dwca: dist_wtd_comp_weight_assign ----
    {
        static const int bits[3] = {4, 8, 12};
        for (i = 0; i < 3; ++i) {
            for (j = 0; j < 8; ++j) {
                const int cur = (j * 29) % (1 << bits[i]);
                const int bck = (j * 13 + 5) % (1 << bits[i]);
                const int fwd = (j * 7 + 11) % (1 << bits[i]);
                int fwdOff = -1, bckOff = -1, use = -1;
                // order_idx has a 2-row lookup table in the reference
                // (quant_dist_lookup_table[2][4][2]) - the live callers pass
                // 0/1 only; order_idx 2 would read out of bounds, so the
                // drive stays in contract.
                svtd_dwca(1, bits[i], cur, bck, fwd, j % 2, j % 2, &fwdOff, &bckOff, &use, 1);
                printf("dwca %d %d %d %d %d %d %d %d %d\n", bits[i], cur, bck, fwd, j % 2, j % 2, use, fwdOff,
                       bckOff);
                // the !is_compound path
                fwdOff = -1; bckOff = -1; use = -1;
                svtd_dwca(0, bits[i], cur, bck, fwd, 0, 0, &fwdOff, &bckOff, &use, 0);
                printf("dwca0 %d %d %d %d\n", bits[i], use, fwdOff, bckOff);
            }
        }
    }

    // ---- wsse: wedge_sse_from_residuals ----
    {
        int16_t r1[64], d[64];
        uint8_t m[64];
        for (i = 0; i < 64; ++i) {
            r1[i] = (int16_t)((i * 37 % 61) - 30);
            d[i] = (int16_t)((i * 53 % 47) - 23);
            m[i] = (uint8_t)(i * 11 % 64);
        }
        for (i = 1; i <= 64; i *= 4) {
            printf("wsse %d %llu\n", i, (unsigned long long)svt_av1_wedge_sse_from_residuals_c(r1, d, m, i));
        }
        // The INT16-clamp boundary case: a big partial term.
        for (i = 0; i < 64; ++i) {
            r1[i] = (i % 2) ? 16000 : -16000;
            d[i] = (i % 3) ? 12000 : -12000;
        }
        printf("wsse 64 %llu\n", (unsigned long long)svt_av1_wedge_sse_from_residuals_c(r1, d, m, 64));
    }

    // ---- mrdn / mrdl: model_rd_norm + from_var_lapndz ----
    {
        // The contract domain: xsq_q10 <= MAX_XSQ_Q10 = 245727 (the lapndz
        // clamp; beyond it the table index runs out of bounds - out of
        // contract, not driven).
        static const uint32_t xsqs[8] = {0, 1, 7, 8, 100, 4096, 65535, 245727};
        for (i = 0; i < 8; ++i) {
            int32_t r = -1, d = -1;
            model_rd_norm((int32_t)xsqs[i], &r, &d);
            printf("mrdn %u %d %d\n", xsqs[i], (int)r, (int)d);
        }
        {
            static const uint64_t vars[6] = {0, 1, 100, 100000, 1ULL << 40, (uint64_t)1 << 62};
            static const uint32_t nls[3] = {4, 6, 8};
            for (i = 0; i < 6; ++i) {
                for (j = 0; j < 3; ++j) {
                    int32_t rate = -1;
                    int64_t dist = -1;
                    svt_av1_model_rd_from_var_lapndz((int64_t)vars[i], nls[j], 32 + 7 * j, &rate, &dist);
                    printf("mrdl %llu %u %u %d %lld\n", (unsigned long long)vars[i], nls[j], 32u + 7u * (uint32_t)j,
                           (int)rate, (long long)dist);
                }
            }
        }
    }

    // ---- mrds: model_rd_from_sse (numPelsLog2 threaded per the port) ----
    {
        static const int bsizes[6] = {BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64, BLOCK_16X8, BLOCK_8X16};
        for (i = 0; i < 6; ++i) {
            for (j = 0; j < 4; ++j) {
                const uint16_t q = (uint16_t)(1 + j * 83);
                const uint64_t sse = (uint64_t)(1 + i) * (uint64_t)(12345 + j * 7919);
                uint32_t rate = 0;
                uint64_t dist = 0;
                const int simple = j % 2;
                model_rd_from_sse((BlockSize)bsizes[i], (int16_t)q, 8, sse, &rate, &dist, (uint8_t)simple);
                printf("mrds %d %d %u %d %llu %u %llu\n", bsizes[i], (int)eb_num_pels_log2_lookup[bsizes[i]],
                       (unsigned)q, simple, (unsigned long long)sse, rate, (unsigned long long)dist);
            }
        }
    }

    // ---- mrdc: av1_model_rd_curvfit ----
    {
        static const int bsizes[5] = {BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64, BLOCK_4X4};
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 4; ++j) {
                const double sseNorm = (j == 0) ? 1e-9 : (double)(j * j) * 10.0;
                const double xqr = (double)(1 + j) * 4.7;
                double rateF = -1.0, distF = -1.0;
                av1_model_rd_curvfit((BlockSize)bsizes[i], sseNorm, xqr, &rateF, &distF);
                printf("mrdc %d %.17g %.17g %.17g %.17g\n", bsizes[i], sseNorm, xqr, rateF, distF);
            }
        }
    }

    // ---- hbwarp: the highbd warp twin with packed 10-bit reference planes ----
    {
        static const int mats[6][6] = {
            {0, 0, 65536, 0, 0, 65536},
            {512, -256, 66000, 100, -80, 65400},
            {-1024, 512, 65000, -200, 300, 65800},
            {2048, -1024, 64536, 300, -400, 66200},
            {-4096, 2048, 67000, -500, 600, 64000},
            {8192, -4096, 63500, 700, -800, 67500},
        };
        static const int16_t abgd[6][4] = {
            {0, 0, 0, 0}, {128, -96, 64, -32}, {-256, 192, -128, 96}, {384, -288, 224, -160},
            {-512, 384, -288, 224}, {640, -480, 352, -288},
        };
        for (i = 0; i < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++i) {
            const uint32_t v = ((uint32_t)svtd_pixel(i, 0x6A5Au) << 2) | ((uint32_t)svtd_pixel(i, 0x2B37u) & 3u);
            svtd_hbd8[i] = (uint8_t)(v >> 2);
            svtd_hbd2[i] = (uint8_t)(((v & 3u) << 6) & 0xFFu);
            svtd_hpred[i] = 0;
            svtd_hconv[i] = 0;
        }
        for (c = 0; c < 6; ++c) {
            ConvolveParams cp;
            int k;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            for (k = 0; k < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++k) svtd_hpred[k] = 0;
            svt_av1_highbd_warp_affine_c(mats[c], svtd_hbd8, svtd_hbd2, 64, 64, SVTD_WREF_STRIDE,
                                          SVTD_WREF_STRIDE, svtd_hpred, 0, 0, 64, 64, SVTD_WPRED_STRIDE,
                                          0, 0, 10, &cp, abgd[c][0], abgd[c][1], abgd[c][2], abgd[c][3]);
            printf("hbwarp %d ", c);
            for (k = 0; k < MAX_PARAMDIM; ++k) printf("%d ", (int)mats[c][k]);
            printf("%d %d %d %d %u\n", (int)abgd[c][0], (int)abgd[c][1], (int)abgd[c][2], (int)abgd[c][3],
                   svtd_buf16_checksum(svtd_hpred, SVTD_WPRED_STRIDE, 64, 64));
        }
        {
            ConvolveParams cp;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            for (i = 0; i < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++i) svtd_hpred[i] = 0;
            svt_av1_highbd_warp_affine_c(mats[1], svtd_hbd8, svtd_hbd2, 64, 64, SVTD_WREF_STRIDE,
                                          SVTD_WREF_STRIDE, svtd_hpred, 8, 8, 32, 32, SVTD_WPRED_STRIDE,
                                          0, 0, 10, &cp, abgd[1][0], abgd[1][1], abgd[1][2], abgd[1][3]);
            printf("hbwarpc 1 %u\n", svtd_buf16_checksum(svtd_hpred + 8 * SVTD_WPRED_STRIDE + 8,
                                                           SVTD_WPRED_STRIDE, 32, 32));
        }
        for (c = 0; c < 3; ++c) {
            ConvolveParams cp;
            int k;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 7;
            cp.is_compound = 1;
            cp.dst = svtd_hconv;
            cp.dst_stride = SVTD_WPRED_STRIDE;
            if (c == 0) {
                cp.do_average = 0;
            } else if (c == 1) {
                cp.do_average = 1;
                cp.use_jnt_comp_avg = 0;
            } else {
                cp.do_average = 1;
                cp.use_jnt_comp_avg = 1;
                cp.fwd_offset = 10;
                cp.bck_offset = 6;
            }
            for (k = 0; k < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++k) {
                svtd_hpred[k] = 0;
                svtd_hconv[k] = (uint16_t)(24576u + (((uint32_t)svtd_pixel(k, 0x7C31u) << 6) |
                                                     ((uint32_t)svtd_pixel(k, 0x1357u) & 63u)));
            }
            svt_av1_highbd_warp_affine_c(mats[2], svtd_hbd8, svtd_hbd2, 64, 64, SVTD_WREF_STRIDE,
                                          SVTD_WREF_STRIDE, svtd_hpred, 0, 0, 64, 64, SVTD_WPRED_STRIDE,
                                          0, 0, 10, &cp, abgd[2][0], abgd[2][1], abgd[2][2], abgd[2][3]);
            if (c == 0) {
                printf("hbwarp_comp %d %u\n", c, svtd_buf16_checksum(svtd_hconv, SVTD_WPRED_STRIDE, 64, 64));
            } else {
                printf("hbwarp_comp %d %u\n", c, svtd_buf16_checksum(svtd_hpred, SVTD_WPRED_STRIDE, 64, 64));
            }
        }
        for (c = 0; c < 6; ++c) {
            WarpedMotionParams wm;
            ConvolveParams cp;
            int k;
            wm.wmtype = (c % 2) ? AFFINE : ROTZOOM;
            for (k = 0; k < MAX_PARAMDIM; ++k) wm.wmmat[k] = mats[c][k];
            wm.alpha = abgd[c][0];
            wm.beta = abgd[c][1];
            wm.gamma = abgd[c][2];
            wm.delta = abgd[c][3];
            wm.invalid = 0;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            for (k = 0; k < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++k) svtd_hpred[k] = 0;
            highbd_warp_plane(&wm, svtd_hbd8, svtd_hbd2, 64, 64, SVTD_WREF_STRIDE, (uint8_t*)svtd_hpred,
                               0, 0, 64, 64, SVTD_WPRED_STRIDE, 0, 0, 10, &cp);
            printf("hbwplane %d %d", c, (int)wm.wmtype);
            print_wmmat(wm.wmmat);
            printf(" %u\n", svtd_buf16_checksum(svtd_hpred, SVTD_WPRED_STRIDE, 64, 64));
        }
        for (c = 0; c < 2; ++c) {
            WarpedMotionParams wm;
            ConvolveParams cp;
            int k;
            wm.wmtype = ROTZOOM;
            for (k = 0; k < MAX_PARAMDIM; ++k) wm.wmmat[k] = mats[2][k];
            wm.alpha = abgd[2][0];
            wm.beta = abgd[2][1];
            wm.gamma = abgd[2][2];
            wm.delta = abgd[2][3];
            wm.invalid = 0;
            memset(&cp, 0, sizeof(cp));
            cp.round_0 = 3;
            cp.round_1 = 2;
            if (c == 0) {
                memset(svtd_wpred, 0, sizeof(svtd_wpred));
                svt_av1_warp_plane(&wm, 0, 8, svtd_wref, NULL, 64, 64, SVTD_WREF_STRIDE, svtd_wpred, 0, 0,
                                    64, 64, SVTD_WPRED_STRIDE, 0, 0, &cp);
                printf("hwplane %d %d", c, (int)wm.wmtype);
                print_wmmat(wm.wmmat);
                printf(" %u\n", svtd_buf_checksum(svtd_wpred, SVTD_WPRED_STRIDE, 64, 64));
            } else {
                for (k = 0; k < SVTD_WREF_STRIDE * SVTD_WREF_DIM; ++k) svtd_hpred[k] = 0;
                svt_av1_warp_plane(&wm, 1, 10, svtd_hbd8, svtd_hbd2, 64, 64, SVTD_WREF_STRIDE,
                                    (uint8_t*)svtd_hpred, 0, 0, 64, 64, SVTD_WPRED_STRIDE, 0, 0, &cp);
                printf("hwplane %d %d", c, (int)wm.wmtype);
                print_wmmat(wm.wmmat);
                printf(" %u\n", svtd_buf16_checksum(svtd_hpred, SVTD_WPRED_STRIDE, 64, 64));
            }
        }
    }

    return 0;
}
