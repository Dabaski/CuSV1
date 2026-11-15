// main_a11.c - the A11 independent-oracle golden driver (l9_analysis +
// l11_resize). Includes svt_a11_gen.c (single TU) so the EXPECTED VALUES
// come from the COMPILED SVT C, never from the port.
//
// The drive is deterministic: fixed interesting-value arrays plus one fixed
// LCG (identically re-implemented in the port tests - exact uint64 integer
// math, no float drift). Buffer inputs are LCG-filled from a per-case seed;
// every case line carries the byte-sum checksum ("chk") of its input
// buffers so the test can verify its regeneration matches before comparing
// outputs. Every case prints ONE line: a function token, its input scalars,
// the checksum(s), and the values the compiled SVT C produced. The
// committed expected_a11.txt is the verbatim stdout of this program (UTF-8,
// LF); the port tests src/l9_analysis/tests/test_analysis_golden.cpp and
// src/l11_resize/tests/test_resize_golden.cpp replay the same inputs
// against the port and compare line by line.
//
// PARKED (named, not faked): svt_aom_wiener_denoise_2d + the noise_tx
// malloc/forward/inverse dispatchers (the aom_noise_tx_t function-pointer
// wall), svt_aom_noise_model_get_grain_parameters (the AomFilmGrain carrier),
// the temporal subpel searches + apply_filtering_block_plane_wise (the
// pcs-walled drivers), the pad_*/vmaf_* families (outside the A11 golden
// target list), the resize highbd family (the 8-bit discipline park).
#include <stdio.h>

#include "svt_a11_gen.c"

static uint64_t svtd_state = 1;

static void svtd_seed(uint64_t s) { svtd_state = s; }

static uint8_t svtd_byte(void) {
    svtd_state = svtd_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (uint8_t)(svtd_state >> 56);
}

static uint32_t svtd_u32(void) {
    uint32_t v = 0;
    int i;
    for (i = 0; i < 4; ++i) v = (v << 8) | (uint32_t)svtd_byte();
    return v;
}

static int svtd_int(int lo, int hi) {
    return lo + (int)(svtd_u32() % (uint32_t)(hi - lo + 1));
}

static double svtd_double(double lo, double hi) {
    return lo + (hi - lo) * ((double)(svtd_u32() >> 8) / 16777216.0);
}

static void svtd_fill_u8(uint8_t* buf, int n) {
    int i;
    for (i = 0; i < n; ++i) buf[i] = svtd_byte();
}

static void svtd_fill_f32(float* buf, int n) {
    int i;
    for (i = 0; i < n; ++i) buf[i] = (float)((int)(svtd_u32() % 2048) - 1024) / 64.0f;
}

static int svtd_byte_sum(const uint8_t* buf, int n) {
    int s = 0, i;
    for (i = 0; i < n; ++i) s += buf[i];
    return s;
}

static uint64_t svtd_bytes_sum(const void* buf, int n) {
    uint64_t s = 0;
    int i;
    const unsigned char* p = (const unsigned char*)buf;
    for (i = 0; i < n; ++i) s += p[i];
    return s;
}

static void print_u64(uint64_t v) { printf("%llu", (unsigned long long)v); }
static void print_double(double v) { printf("%.17g", v); }
static void print_float(float v) { printf("%.9g", (double)v); }

// Screen-content fixture: LCG noise (photo-like), then alternating 16x16
// blocks quantized to 4 levels (palette candidates: 2..4 colors, nonzero
// variance) and two-tone 16x16 patches (exactly 2 colors, high variance) -
// palette + photo + solid regions in one deterministic image.
static void svtd_fill_sc_image(uint8_t* img, int w, int h, int stride, uint64_t seed) {
    int rr, cc;
    svtd_seed(seed);
    for (rr = 0; rr < h; ++rr) {
        for (cc = 0; cc < w; ++cc) img[rr * stride + cc] = svtd_byte();
    }
    for (rr = 0; rr + 16 <= h; rr += 32) {
        for (cc = 0; cc + 16 <= w; cc += 32) {
            int r2, c2;
            for (r2 = 0; r2 < 16; ++r2)
                for (c2 = 0; c2 < 16; ++c2) {
                    uint8_t v = img[(rr + r2) * stride + (cc + c2)];
                    img[(rr + r2) * stride + (cc + c2)] = (uint8_t)(v >> 6);
                }
        }
    }
    for (rr = 0; rr + 16 <= h; rr += 48) {
        for (cc = 16; cc + 16 <= w; cc += 48) {
            int r2, c2;
            for (r2 = 0; r2 < 16; ++r2)
                for (c2 = 0; c2 < 16; ++c2) img[(rr + r2) * stride + (cc + c2)] = (c2 < 8) ? 100 : 140;
        }
    }
}

// ---------------------------------------------------------------------------
// pixel analysis: the mean / mean-square / sub-mean family
// ---------------------------------------------------------------------------
static void emit_mean_family(void) {
    static const int strides8[6] = {8, 9, 12, 16, 24, 40};
    static const int wh[16][2] = {{8, 8},  {8, 7},  {7, 8},  {4, 4},  {16, 16}, {8, 16}, {16, 8}, {4, 16},
                                  {16, 4}, {3, 9},  {9, 3},  {32, 32}, {5, 5},  {12, 6}, {6, 12}, {2, 2}};
    static uint8_t buf[16 * 96];
    static uint64_t m[4], sq[4];
    int c, i;
    for (c = 0; c < 16; ++c) {
        int stride = strides8[c % 6];
        svtd_seed(0xA1100 + c);
        if (c == 0)
            memset(buf, 128, sizeof(buf));
        else if (c == 1)
            memset(buf, 255, sizeof(buf));
        else
            svtd_fill_u8(buf, 16 * 96);
        printf("mean8 8 8 %d %d ", stride, svtd_byte_sum(buf, 16 * 96));
        print_u64(svt_compute_mean_c(buf, (uint32_t)stride, 8, 8));
        printf("\n");
        printf("meansq8 8 8 %d %d ", stride, svtd_byte_sum(buf, 16 * 96));
        print_u64(svt_compute_mean_squared_values_c(buf, (uint32_t)stride, 8, 8));
        printf("\n");
        printf("submean8 8 %d %d ", stride, svtd_byte_sum(buf, 16 * 96));
        print_u64(svt_compute_sub_mean_8x8_c(buf, (uint16_t)stride));
        printf("\n");
    }
    for (c = 0; c < 16; ++c) {
        int w = wh[c][0], h = wh[c][1];
        int stride = w + (c % 5);
        svtd_seed(0xA1200 + c);
        svtd_fill_u8(buf, 16 * 96);
        printf("submeansq %d %d %d %d ", w, h, stride, svtd_byte_sum(buf, 16 * 96));
        print_u64(svt_aom_compute_sub_mean_squared_values_c(buf, (uint32_t)stride, (uint32_t)w, (uint32_t)h));
        printf("\n");
    }
    for (c = 0; c < 8; ++c) {
        int stride = 16 + c * 8;
        svtd_seed(0xA1300 + c);
        svtd_fill_u8(buf, 16 * 96);
        svt_compute_interm_var_four8x8_c(buf, (uint16_t)stride, m, sq);
        printf("four8x8 %d %d ", stride, svtd_byte_sum(buf, 16 * 96));
        for (i = 0; i < 4; ++i) {
            print_u64(m[i]);
            printf(" ");
        }
        for (i = 0; i < 4; ++i) {
            print_u64(sq[i]);
            if (i < 3) printf(" ");
        }
        printf("\n");
    }
}

// ---------------------------------------------------------------------------
// histogram + downsample2d
// ---------------------------------------------------------------------------
static void emit_histogram_downsample(void) {
    static const int dims[4][2] = {{16, 16}, {32, 32}, {64, 32}, {32, 64}};
    static const uint8_t steps[3] = {1, 2, 4};
    static uint8_t buf[64 * 80];
    static uint8_t src[64 * 80], dst[32 * 40];
    static uint32_t hist[256];
    int c, i, r;
    for (c = 0; c < 8; ++c) {
        uint64_t sum = 0;
        int w = dims[c % 4][0], h = dims[c % 4][1];
        uint8_t step = steps[(c / 4) % 3];
        int stride = w + 16;
        svtd_seed(0xA1400 + c);
        svtd_fill_u8(buf, 64 * 80);
        memset(hist, 0, sizeof(hist));
        calculate_histogram(buf, (uint32_t)w, (uint32_t)h, (uint32_t)stride, step, hist, &sum);
        printf("hist %d %d %d %d %d %llu", w, h, (int)step, (int)stride, svtd_byte_sum(buf, 64 * 80),
               (unsigned long long)sum);
        for (i = 0; i < 256; ++i) printf(" %u", (unsigned)hist[i]);
        printf("\n");
    }
    for (c = 0; c < 8; ++c) {
        int w = dims[c % 4][0], h = dims[c % 4][1];
        uint32_t step = (c < 4) ? 2 : 4;
        uint32_t sstride = (uint32_t)w + 8;
        int dw = w / (int)step, dh = h / (int)step;
        svtd_seed(0xA1500 + c);
        svtd_fill_u8(src, 64 * 80);
        memset(dst, 0xAA, sizeof(dst));
        svt_aom_downsample_2d_c(src, sstride, (uint32_t)w, (uint32_t)h, dst, dw, step);
        printf("ds2d %d %d %u %d %d ", w, h, (unsigned)step, (int)sstride, svtd_byte_sum(src, 64 * 80));
        for (r = 0; r < dh; ++r)
            for (i = 0; i < dw; ++i) printf(" %u", (unsigned)dst[r * dw + i]);
        printf("\n");
    }
}

// ---------------------------------------------------------------------------
// b64 variance pyramid (both prec branches x gate on/off; only the sbVar row
// is observable in the reference - the intermediate means live on its stack)
// ---------------------------------------------------------------------------
static void emit_b64_variance(void) {
    static uint8_t img[64 * 96];
    int c, i;
    for (c = 0; c < 6; ++c) {
        static uint16_t varianceRow[209];
        uint16_t* variance[1];
        SequenceControlSet scs;
        PictureParentControlSet pcs;
        EbPictureBufferDesc pic;
        int stride = 96;
        int prec = c % 2;  // 0 = FULL, 1 = SUB
        int gate = (c / 2) % 2;
        memset(&scs, 0, sizeof(scs));
        memset(&pcs, 0, sizeof(pcs));
        memset(&pic, 0, sizeof(pic));
        memset(varianceRow, 0xCD, sizeof(varianceRow));
        variance[0] = varianceRow;
        pcs.variance = variance;
        scs.block_mean_calc_prec = prec ? BLOCK_MEAN_PREC_SUB : BLOCK_MEAN_PREC_FULL;
        scs.allintra = gate;
        scs.static_config.aq_mode = gate ? 1 : 0;
        scs.static_config.variance_octile = 0;
        pic.y_buffer = img;
        pic.y_stride = (uint16_t)stride;
        svtd_seed(0xA1600 + c);
        if (c % 3 == 0)
            memset(img, 90, sizeof(img));
        else
            svtd_fill_u8(img, 64 * 96);
        compute_b64_variance(&scs, &pcs, &pic, 0, 0);
        printf("b64var %d %d %d %d", prec, gate, stride, svtd_byte_sum(img, 64 * 96));
        for (i = 0; i < 85; ++i) printf(" %u", (unsigned)varianceRow[i]);
        printf("\n");
    }
}

// ---------------------------------------------------------------------------
// palette / screen-content primitives + the luma-dominant detector
// ---------------------------------------------------------------------------
static void emit_palette_detectors(void) {
    static uint8_t blk[32 * 40];
    static uint8_t dil[32 * 32];
    static uint8_t img[136 * 160];  // +8 rows: the is_screen_content 8x8 pass's 16x16-window over-read (pic_analysis_process.c:1366/:1417)
    static uint8_t u[96 * 112], v[96 * 112];
    static EbPictureBufferDesc pic;
    int c, i, r;
    for (c = 0; c < 16; ++c) {
        int rows = (c % 2) ? 8 : 16;
        int cols = (c % 3) ? 16 : 8;
        int stride = 32;
        int thr = 1 + (c % 8);
        int nc = -1;
        svtd_seed(0xA1800 + c);
        if (c == 0)
            memset(blk, 77, sizeof(blk));
        else
            svtd_fill_u8(blk, 32 * 40);
        if (c >= 8) {
            int n = rows * stride;
            for (i = 0; i < n; ++i) blk[i] = (uint8_t)(blk[i] >> 6);
        }
        printf("ccolorst %d %d %d %d %d %d %d\n", rows, cols, stride, thr, svtd_byte_sum(blk, rows * stride),
               (int)svt_av1_count_colors_with_threshold(blk, stride, rows, cols, thr, &nc), nc);
    }
    for (c = 0; c < 16; ++c) {
        int rows = (c % 2) ? 8 : 16;
        int cols = (c % 3) ? 16 : 8;
        int stride = 32;
        int thr = 1 + (c % 8);
        svtd_seed(0xA1900 + c);
        if (c == 0)
            memset(blk, 77, sizeof(blk));
        else if (c == 3)
            memset(blk, 0, sizeof(blk));
        else
            svtd_fill_u8(blk, 32 * 40);
        if (c >= 8) {
            int n = rows * stride;
            for (i = 0; i < n; ++i) blk[i] = (uint8_t)(blk[i] >> 6);
        }
        printf("palnb %d %d %d %d %d %d\n", rows, cols, stride, thr, svtd_byte_sum(blk, rows * stride),
               (int)is_valid_palette_nb_colors(blk, stride, rows, cols, thr));
    }
    for (c = 0; c < 16; ++c) {
        int rows = (c % 2) ? 8 : 16;
        int cols = (c % 3) ? 16 : 8;
        int stride = 32;
        svtd_seed(0xA1A00 + c);
        svtd_fill_u8(blk, 32 * 40);
        if (c >= 8) {
            int n = rows * stride;
            for (i = 0; i < n; ++i) blk[i] = (uint8_t)(blk[i] >> 5);
        }
        printf("domval %d %d %d %d %u\n", rows, cols, stride, svtd_byte_sum(blk, rows * stride),
               (unsigned)svt_av1_find_dominant_value(blk, stride, rows, cols));
    }
    for (c = 0; c < 8; ++c) {
        int rows = 16, cols = 16, stride = 32;
        svtd_seed(0xA1B00 + c);
        svtd_fill_u8(blk, 32 * 40);
        if (c >= 4) {
            int n = rows * stride;
            for (i = 0; i < n; ++i) blk[i] = (uint8_t)(blk[i] >> 5);
        }
        memset(dil, 0x5A, sizeof(dil));
        svt_av1_dilate_block(blk, stride, dil, 32, rows, cols);
        printf("dilate %d %d %d ", stride, svtd_byte_sum(blk, rows * stride), svtd_byte_sum(dil, rows * stride));
        for (r = 0; r < rows; ++r)
            for (i = 0; i < cols; ++i) printf(" %u", (unsigned)dil[r * 32 + i]);
        printf("\n");
    }
    for (c = 0; c < 8; ++c) {
        svtd_seed(0xA1C00 + c);
        svtd_fill_u8(blk, 32 * 40);
        if (c == 0) memset(blk, 128, sizeof(blk));
        if (c == 1) {
            int n = 32 * 40;
            for (i = 0; i < n; ++i) blk[i] = (uint8_t)(blk[i] >> 4);
        }
        if (c < 4)
            printf("sbyvar 16 %d %d %u\n", 32, svtd_byte_sum(blk, 32 * 40),
                   svt_av1_get_sby_perpixel_variance(&svt_aom_mefn_ptr[BLOCK_16X16], blk, 32, BLOCK_16X16));
        else
            printf("sbyvar 8 %d %d %u\n", 32, svtd_byte_sum(blk, 32 * 40),
                   svt_av1_get_sby_perpixel_variance(&svt_aom_mefn_ptr[BLOCK_8X8], blk, 32, BLOCK_8X8));
    }
    for (c = 0; c < 8; ++c) {
        int w = (c % 2) ? 128 : 64;
        int h = (c % 3) ? 128 : 64;
        int stride = 160;
        int bw = (c < 4) ? 16 : 8;
        int fast = (c / 2) % 2;
        Sc_AA_Counts counts;
        svtd_fill_sc_image(img, w, h, stride, 0xA1D00 + c);
        svtd_fill_u8(img + h * stride, 8 * stride);
        memset(&pic, 0, sizeof(pic));
        pic.width = (uint32_t)w;
        pic.height = (uint32_t)h;
        pic.y_buffer = img;
        pic.y_stride = (uint32_t)stride;
        memset(dil, 0, sizeof(dil));
        counts = svt_aom_sc_AA_collect_counts(&pic, bw, bw, bw == 16 ? BLOCK_16X16 : BLOCK_8X8,
                                              &svt_aom_mefn_ptr[bw == 16 ? BLOCK_16X16 : BLOCK_8X8], 40, 4,
                                              bw == 16 ? 6 : 8, bw == 16 ? 5 : 50, fast ? true : false, dil);
        printf("scaa %d %d %d %d %d %d %lld %lld %lld", bw, fast, w, h, stride,
               svtd_byte_sum(img, (h + 8) * stride), (long long)counts.count_photo,
               (long long)counts.count_palette, (long long)counts.count_intrabc);
        for (i = 0; i < 4; ++i) printf(" %d", counts.region_palette[i]);
        for (i = 0; i < 4; ++i) printf(" %d", counts.region_intrabc[i]);
        for (i = 0; i < 4; ++i) printf(" %d", counts.region_photo[i]);
        printf("\n");
    }
    for (c = 0; c < 8; ++c) {
        SequenceControlSet scs;
        PictureParentControlSet pcs;
        int w = (c % 2) ? 128 : 64;
        int h = 128;
        int stride = 160;
        int fast = (c / 2) % 2;
        memset(&scs, 0, sizeof(scs));
        memset(&pcs, 0, sizeof(pcs));
        pic.width = (uint32_t)w;
        pic.height = (uint32_t)h;
        pic.y_buffer = img;
        pic.y_stride = (uint32_t)stride;
        scs.fast_aa_aware_screen_detection_mode = fast;
        pcs.scs = &scs;
        pcs.enhanced_pic = &pic;
        svtd_fill_sc_image(img, w, h, stride, 0xA1E00 + c);
        svtd_fill_u8(img + h * stride, 8 * stride);
        if (c == 1) {
            svtd_seed(0xA1E10);
            svtd_fill_u8(img, (h + 8) * stride);
        }
        svt_aom_is_screen_content_antialiasing_aware(&pcs);
        printf("isscaa %d %d %d %d %d %d %d %d %d %d %d\n", fast, w, h, stride, svtd_byte_sum(img, (h + 8) * stride),
               (int)pcs.sc_class0, (int)pcs.sc_class1, (int)pcs.sc_class2, (int)pcs.sc_class3, (int)pcs.sc_class4,
               (int)pcs.sc_class5);
    }
    for (c = 0; c < 8; ++c) {
        PictureParentControlSet pcs;
        int w = (c % 2) ? 128 : 64;
        int h = 128;
        int stride = 160;
        memset(&pcs, 0, sizeof(pcs));
        pic.width = (uint32_t)w;
        pic.height = (uint32_t)h;
        pic.y_buffer = img;
        pic.y_stride = (uint32_t)stride;
        pcs.enhanced_pic = &pic;
        svtd_fill_sc_image(img, w, h, stride, 0xA1F00 + c);
        svtd_fill_u8(img + h * stride, 8 * stride);
        if (c == 5) {
            svtd_seed(0xA1F50);
            svtd_fill_u8(img, (h + 8) * stride);
        }
        svt_aom_is_screen_content(&pcs);
        printf("issc %d %d %d %d %d %d %d %d %d\n", w, h, stride, svtd_byte_sum(img, (h + 8) * stride), (int)pcs.sc_class0,
               (int)pcs.sc_class1, (int)pcs.sc_class2, (int)pcs.sc_class3, (int)pcs.sc_class4);
    }
    for (c = 0; c < 8; ++c) {
        int w = 64, h = 64;
        int stride = 96;
        memset(&pic, 0, sizeof(pic));
        pic.width = (uint32_t)w;
        pic.height = (uint32_t)h;
        pic.u_buffer = u;
        pic.v_buffer = v;
        pic.u_stride = (uint32_t)stride;
        pic.v_stride = (uint32_t)stride;
        pic.color_format = (c == 7) ? EB_YUV400 : EB_YUV420;
        svtd_seed(0xA2000 + c);
        svtd_fill_u8(u, 96 * 112);
        svtd_fill_u8(v, 96 * 112);
        if (c < 4) {
            int n = 96 * 112;
            for (i = 0; i < n; ++i) {
                u[i] = (uint8_t)(128 + ((svtd_byte() >> 4) - 4));
                v[i] = (uint8_t)(128 + ((svtd_byte() >> 4) - 4));
            }
        }
        printf("lumadom %d %d %d %d %d %d\n", w, h, stride, svtd_byte_sum(u, 96 * 112), svtd_byte_sum(v, 96 * 112),
               (int)svt_aom_is_input_luma_dominant(&pic));
    }
}

// ---------------------------------------------------------------------------
// temporal filtering: the scalar kernels
// ---------------------------------------------------------------------------
static void emit_temporal_scalars(void) {
    static const uint64_t errs[8] = {0, (1ULL << 12) - 1, 1ULL << 12, 2000, 2001, 1 << 24, 1ULL << 40, ~0ULL};
    static const uint32_t xs[8] = {0, 1, 15, 16, 255, 4096, 65535, 1u << 30};
    int c, i;
    svtd_seed(0xA2100);
    for (c = 0; c < 24; ++c) {
        static const int levels[8] = {-70000, -1, 0, 1, 1000, 65536, 458751, 458752};
        int lvl = (c < 8) ? levels[c] : (int)(svtd_u32() % 800000) - 100000;
        printf("log1p %d %d\n", lvl, svt_aom_noise_log1p_fp16(lvl));
    }
    for (c = 0; c < 8; ++c) {
        MeContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.tf_64x64_block_error = errs[c];
        printf("tfshift %llu %d\n", (unsigned long long)errs[c], (int)calculate_tf_shift_factor(&ctx));
    }
    for (c = 0; c < 8; ++c) printf("sqrtf %u %u\n", (unsigned)xs[c], (unsigned)sqrt_fast(xs[c]));
    for (c = 0; c < 8; ++c) {
        uint32_t x = svtd_u32() % 100000;
        printf("sqrtf %u %u\n", (unsigned)x, (unsigned)sqrt_fast(x));
    }
    for (c = 0; c < 12; ++c) {
        uint32_t tfDecay[3] = {0, 0, 0};
        int32_t nDecay = svtd_int(0, 4000);
        uint32_t qDecay = (uint32_t)svtd_int(1, 255);
        int cu = svtd_int(0, 400), cv = svtd_int(0, 400);
        int32_t noise[3] = {svtd_int(0, 100000), svtd_int(0, 100000), svtd_int(0, 100000)};
        uint8_t shift = (uint8_t)svtd_int(10, 14);
        int chroma = c % 2;
        int32_t nIn = nDecay;
        svt_av1_calculate_decay_factor(tfDecay, &nDecay, qDecay, cu, cv, 45875, noise, shift, (uint8_t)chroma);
        printf("decay %d %d %d %d %d %d %d %u %d %u %u %u\n", nIn, (int)qDecay, cu, cv, 45875, noise[1], noise[2],
               (unsigned)shift, chroma, (unsigned)tfDecay[0], (unsigned)tfDecay[1], (unsigned)tfDecay[2]);
    }
    {
        static uint8_t sbuf[48 * 64], pbuf[48 * 64];
        static uint16_t sbuf16[48 * 64], pbuf16[48 * 64];
        for (c = 0; c < 8; ++c) {
            int w = (c % 2) ? 32 : 64, h = (c % 3) ? 32 : 16;
            int ss = 40 + (c % 4) * 8;
            int shift = (c % 3) * 2;
            svtd_seed(0xA2200 + c);
            svtd_fill_u8(sbuf, 48 * 64);
            svtd_fill_u8(pbuf, 48 * 64);
            for (i = 0; i < 48 * 64; ++i) {
                sbuf16[i] = sbuf[i];
                pbuf16[i] = (uint16_t)(pbuf[i] + (uint16_t)((svtd_byte() & 3) * 64));
            }
            printf("sse %d %d %d %d %d %u\n", w, h, ss, svtd_byte_sum(sbuf, 48 * 64), svtd_byte_sum(pbuf, 48 * 64),
                   (unsigned)calculate_squared_errors_sum(sbuf, ss, pbuf, ss, (unsigned)w, (unsigned)h));
            printf("ssehbd %d %d %d %d %d %d %u\n", w, h, ss, shift, svtd_byte_sum(sbuf, 48 * 64),
                   svtd_byte_sum(pbuf, 48 * 64),
                   (unsigned)calculate_squared_errors_sum_highbd(sbuf16, ss, pbuf16, ss, (unsigned)w, (unsigned)h,
                                                                 shift));
        }
    }
}

// ---------------------------------------------------------------------------
// temporal filtering: the planewise kernels (the resolved per-call values the
// port threads are printed explicitly)
// ---------------------------------------------------------------------------
static void emit_temporal_kernels(void) {
    static uint8_t yPre[80 * 80], uPre[48 * 48], vPre[48 * 48];
    static uint8_t ySrc[80 * 80], uSrc[48 * 48], vSrc[48 * 48];
    static uint32_t yAcc[64 * 64], uAcc[32 * 32], vAcc[32 * 32];
    static uint16_t yCnt[64 * 64], uCnt[32 * 32], vCnt[32 * 32];
    static uint64_t be16[4] = {100, 3000, 70000, 5000000};
    int c, i, j, r;
    for (c = 0; c < 6; ++c) {
        MeContext ctx;
        int idx = c % 4;
        int bw = (c < 4) ? 32 : 64;
        int stride = 80;
        uint32_t decay = 1u << 14;
        uint64_t be32 = 1 << 20;
        int split = c % 2;
        int row = (c / 2) % 2, col = c % 2;
        svtd_seed(0xA2300 + c);
        svtd_fill_u8(yPre, 80 * 80);
        memset(&ctx, 0, sizeof(ctx));
        ctx.tf_block_col = col;
        ctx.tf_block_row = row;
        ctx.tf_32x32_block_split_flag[idx] = split;
        for (i = 0; i < 4; ++i) ctx.tf_16x16_block_error[idx * 4 + i] = be16[i];
        ctx.tf_32x32_block_error[idx] = be32;
        memset(yAcc, 0, sizeof(yAcc));
        memset(yCnt, 0, sizeof(yCnt));
        svt_av1_apply_zz_based_temporal_filter_planewise_medium_partial_c(&ctx, yPre, stride, (unsigned)bw,
                                                                          (unsigned)bw, yAcc, yCnt, decay);
        printf("zzpart %d %d %d %d %u %d %llu %llu %llu %llu %llu", bw, stride, split, (int)decay,
               svtd_byte_sum(yPre, 80 * 80), idx, (unsigned long long)be16[0], (unsigned long long)be16[1],
               (unsigned long long)be16[2], (unsigned long long)be16[3], (unsigned long long)be32);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yAcc[i]);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yCnt[i]);
        printf("\n");
    }
    for (c = 0; c < 3; ++c) {
        MeContext ctx;
        int bw = 32;
        int ystride = 80, uvstride = 48;
        uint32_t decay[3] = {1u << 14, 1u << 15, 1u << 13};
        uint64_t be32 = 1 << 18;
        int split = c % 2;
        svtd_seed(0xA2400 + c);
        svtd_fill_u8(yPre, 80 * 80);
        svtd_fill_u8(uPre, 48 * 48);
        svtd_fill_u8(vPre, 48 * 48);
        memset(&ctx, 0, sizeof(ctx));
        ctx.tf_chroma = (uint8_t)c;
        ctx.tf_block_col = c % 2;
        ctx.tf_32x32_block_split_flag[c % 2] = split;
        ctx.tf_decay_factor_fp16[0] = decay[0];
        ctx.tf_decay_factor_fp16[1] = decay[1];
        ctx.tf_decay_factor_fp16[2] = decay[2];
        ctx.tf_32x32_block_error[c % 2] = be32;
        memset(yAcc, 0, sizeof(yAcc));
        memset(yCnt, 0, sizeof(yCnt));
        memset(uAcc, 0, sizeof(uAcc));
        memset(uCnt, 0, sizeof(uCnt));
        memset(vAcc, 0, sizeof(vAcc));
        memset(vCnt, 0, sizeof(vCnt));
        svt_av1_apply_zz_based_temporal_filter_planewise_medium_c(&ctx, yPre, ystride, uPre, vPre, uvstride,
                                                                  (unsigned)bw, (unsigned)bw, 1, 1, yAcc, yCnt, uAcc,
                                                                  uCnt, vAcc, vCnt);
        printf("zzfull %d %d %d %d %d %d %d %u %u %u %d %llu", c, c % 2, split, ystride, uvstride,
               svtd_byte_sum(yPre, 80 * 80), svtd_byte_sum(uPre, 48 * 48), svtd_byte_sum(vPre, 48 * 48),
               (unsigned)decay[0], (unsigned)decay[1], (unsigned)decay[2], (unsigned long long)be32);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yAcc[i]);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yCnt[i]);
        for (i = 0; i < 16 * 16; ++i) printf(" %u", (unsigned)uAcc[i]);
        for (i = 0; i < 16 * 16; ++i) printf(" %u", (unsigned)vAcc[i]);
        printf("\n");
    }
    for (c = 0; c < 6; ++c) {
        MeContext ctx;
        uint32_t quad[4] = {0, 0, 0, 0};
        int bw = (c < 4) ? 32 : 64;
        int stride = 80;
        uint32_t decay = 1u << 14;
        uint16_t mvDistTh = (uint16_t)(10 + c * 7);
        int split = c % 2, row = (c / 2) % 2, col = c % 2;
        int16_t m16x[4], m16y[4];
        uint64_t be16v[4];
        int16_t m32x = (int16_t)svtd_int(-80, 80), m32y = (int16_t)svtd_int(-80, 80);
        uint64_t be32 = (uint64_t)svtd_int(0, 1 << 24);
        svtd_seed(0xA2500 + c);
        for (i = 0; i < 4; ++i) {
            m16x[i] = (int16_t)svtd_int(-40, 40);
            m16y[i] = (int16_t)svtd_int(-40, 40);
            be16v[i] = (uint64_t)svtd_int(0, 1 << 22);
        }
        svtd_fill_u8(ySrc, 80 * 80);
        svtd_fill_u8(yPre, 80 * 80);
        memset(&ctx, 0, sizeof(ctx));
        ctx.tf_mv_dist_th = mvDistTh;
        ctx.tf_block_col = col;
        ctx.tf_block_row = row;
        ctx.tf_32x32_block_split_flag[col + row * 2] = split;
        for (i = 0; i < 4; ++i) {
            ctx.tf_16x16_mv_x[(col + row * 2) * 4 + i] = m16x[i];
            ctx.tf_16x16_mv_y[(col + row * 2) * 4 + i] = m16y[i];
            ctx.tf_16x16_block_error[(col + row * 2) * 4 + i] = be16v[i];
        }
        ctx.tf_32x32_mv_x[col + row * 2] = m32x;
        ctx.tf_32x32_mv_y[col + row * 2] = m32y;
        ctx.tf_32x32_block_error[col + row * 2] = be32;
        memset(yAcc, 0, sizeof(yAcc));
        memset(yCnt, 0, sizeof(yCnt));
        svt_av1_apply_temporal_filter_planewise_medium_partial_c(&ctx, ySrc, stride, yPre, stride, (unsigned)bw,
                                                                 (unsigned)bw, yAcc, yCnt, decay, quad, 0);
        printf("pwpart %d %d %d %d %u %d %d %d", bw, stride, split, (int)mvDistTh, (unsigned)decay,
               svtd_byte_sum(ySrc, 80 * 80), svtd_byte_sum(yPre, 80 * 80), col + row * 2);
        for (i = 0; i < 4; ++i) printf(" %d %d %llu", (int)m16x[i], (int)m16y[i], (unsigned long long)be16v[i]);
        printf(" %d %d %llu", (int)m32x, (int)m32y, (unsigned long long)be32);
        for (i = 0; i < 4; ++i) printf(" %u", (unsigned)quad[i]);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yAcc[i]);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yCnt[i]);
        printf("\n");
    }
    for (c = 0; c < 3; ++c) {
        MeContext ctx;
        int bw = 32;
        int ystride = 80, uvstride = 48;
        uint32_t decay[3] = {1u << 14, 1u << 15, 1u << 13};
        uint16_t mvDistTh = (uint16_t)(12 + c * 5);
        uint64_t be32 = 1 << 20;
        int split = c % 2;
        svtd_seed(0xA2600 + c);
        svtd_fill_u8(ySrc, 80 * 80);
        svtd_fill_u8(yPre, 80 * 80);
        svtd_fill_u8(uSrc, 48 * 48);
        svtd_fill_u8(vSrc, 48 * 48);
        svtd_fill_u8(uPre, 48 * 48);
        svtd_fill_u8(vPre, 48 * 48);
        memset(&ctx, 0, sizeof(ctx));
        ctx.tf_chroma = (uint8_t)c;
        ctx.tf_mv_dist_th = mvDistTh;
        ctx.tf_block_col = c % 2;
        ctx.tf_32x32_block_split_flag[c % 2] = split;
        ctx.tf_decay_factor_fp16[0] = decay[0];
        ctx.tf_decay_factor_fp16[1] = decay[1];
        ctx.tf_decay_factor_fp16[2] = decay[2];
        ctx.tf_32x32_mv_x[c % 2] = 3;
        ctx.tf_32x32_mv_y[c % 2] = -2;
        ctx.tf_32x32_block_error[c % 2] = be32;
        memset(yAcc, 0, sizeof(yAcc));
        memset(yCnt, 0, sizeof(yCnt));
        memset(uAcc, 0, sizeof(uAcc));
        memset(uCnt, 0, sizeof(uCnt));
        memset(vAcc, 0, sizeof(vAcc));
        memset(vCnt, 0, sizeof(vCnt));
        svt_av1_apply_temporal_filter_planewise_medium_c(&ctx, ySrc, ystride, yPre, ystride, uSrc, vSrc, uvstride,
                                                         uPre, vPre, uvstride, (unsigned)bw, (unsigned)bw, 1, 1,
                                                         yAcc, yCnt, uAcc, uCnt, vAcc, vCnt);
        printf("pwfull %d %d %d %d %d %d %d %d %d %d %d %d %u %u %u %d %d %llu", c, c % 2, split, (int)mvDistTh,
               ystride, uvstride, svtd_byte_sum(ySrc, 80 * 80), svtd_byte_sum(yPre, 80 * 80),
               svtd_byte_sum(uSrc, 48 * 48), svtd_byte_sum(uPre, 48 * 48), svtd_byte_sum(vSrc, 48 * 48),
               svtd_byte_sum(vPre, 48 * 48), (unsigned)decay[0], (unsigned)decay[1], (unsigned)decay[2], 3, -2,
               (unsigned long long)be32);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yAcc[i]);
        for (i = 0; i < bw * bw; ++i) printf(" %u", (unsigned)yCnt[i]);
        for (i = 0; i < 16 * 16; ++i) printf(" %u", (unsigned)uAcc[i]);
        for (i = 0; i < 16 * 16; ++i) printf(" %u", (unsigned)vAcc[i]);
        printf("\n");
    }
    // get_final_filtered_pixels: TF_BW x TF_BH luma + 32x32 chroma
    {
        static uint32_t accum[3][64 * 64];
        static uint16_t count[3][64 * 64];
        static uint8_t srcY[80 * 80], srcU[64 * 64], srcV[64 * 64];
        static uint8_t* srcPtr[3];
        static uint32_t* accPtr[3];
        static uint16_t* cntPtr[3];
        static uint32_t stride[3] = {80, 64, 64};
        srcPtr[0] = srcY;
        srcPtr[1] = srcU;
        srcPtr[2] = srcV;
        accPtr[0] = accum[0];
        accPtr[1] = accum[1];
        accPtr[2] = accum[2];
        cntPtr[0] = count[0];
        cntPtr[1] = count[1];
        cntPtr[2] = count[2];
        for (c = 0; c < 4; ++c) {
            MeContext ctx;
            int offY = 8 * 80 + 8;
            int offCh = 4 * 64 + 4;
            int chroma = c % 2;
            uint64_t accSum = 0, cntSum = 0;
            svtd_seed(0xA2700 + c);
            svtd_fill_u8(srcY, 80 * 80);
            svtd_fill_u8(srcU, 64 * 64);
            svtd_fill_u8(srcV, 64 * 64);
            for (j = 0; j < 3; ++j) {
                for (i = 0; i < 64 * 64; ++i) {
                    accum[j][i] = 1 + svtd_u32() % 100000;
                    count[j][i] = (uint16_t)(1 + svtd_u32() % 2000);
                }
            }
            for (j = 0; j < 3; ++j) {
                for (i = 0; i < 64 * 64; ++i) {
                    accSum += accum[j][i];
                    cntSum += count[j][i];
                }
            }
            memset(&ctx, 0, sizeof(ctx));
            ctx.tf_chroma = (uint8_t)chroma;
            svt_aom_get_final_filtered_pixels_c(&ctx, srcPtr, NULL, accPtr, cntPtr, stride, offY, offCh, 32, 32,
                                                false);
            printf("gfpix %d %d %d %d %d %d %d %d %llu %llu", chroma, offY, offCh, (int)stride[0], (int)stride[1],
                   svtd_byte_sum(srcY, 80 * 80), svtd_byte_sum(srcU, 64 * 64), svtd_byte_sum(srcV, 64 * 64),
                   (unsigned long long)accSum, (unsigned long long)cntSum);
            for (r = 0; r < TF_BH; ++r)
                for (i = 0; i < TF_BW; ++i) printf(" %u", (unsigned)srcY[(8 + r) * 80 + (8 + i)]);
            for (r = 0; r < 32; ++r)
                for (i = 0; i < 32; ++i) printf(" %u", (unsigned)srcU[(4 + r) * 64 + (4 + i)]);
            for (r = 0; r < 32; ++r)
                for (i = 0; i < 32; ++i) printf(" %u", (unsigned)srcV[(4 + r) * 64 + (4 + i)]);
            printf("\n");
        }
    }
    // tf_use_64x64_pred + set_hme_search_params_mctf + convert_64x64 (8-bit)
    {
        static uint8_t predP[96 * 96], srcP[96 * 96];
        svtd_seed(0xA2750);
        for (c = 0; c < 8; ++c) {
            MeContext ctx;
            uint8_t th = (uint8_t)(10 + c * 30);
            memset(&ctx, 0, sizeof(ctx));
            for (i = 0; i < 4; ++i) ctx.p_best_sad_32x32[i] = (uint32_t)svtd_int(0, 500000);
            ctx.p_best_sad_64x64[0] = (uint32_t)svtd_int(0, 2000000);
            ctx.tf_use_pred_64x64_only_th = th;  // STORE the threshold (the first draft only printed it)
            printf("tf64 %u %u %u %u %u %u %d\n", (unsigned)ctx.p_best_sad_32x32[0],
                   (unsigned)ctx.p_best_sad_32x32[1], (unsigned)ctx.p_best_sad_32x32[2],
                   (unsigned)ctx.p_best_sad_32x32[3], (unsigned)ctx.p_best_sad_64x64[0], (unsigned)th,
                   (int)tf_use_64x64_pred(&ctx));
        }
        svtd_seed(0xA2760);
        for (c = 0; c < 6; ++c) {
            MeContext ctx;
            uint16_t mnw = (uint16_t)svtd_int(8, 200), mnh = (uint16_t)svtd_int(8, 200);
            uint16_t mxw = (uint16_t)svtd_int(200, 1000), mxh = (uint16_t)svtd_int(200, 1000);
            memset(&ctx, 0, sizeof(ctx));
            ctx.hme_l0_sa_default_tf.sa_min.width = mnw;
            ctx.hme_l0_sa_default_tf.sa_min.height = mnh;
            ctx.hme_l0_sa_default_tf.sa_max.width = mxw;
            ctx.hme_l0_sa_default_tf.sa_max.height = mxh;
            set_hme_search_params_mctf(&ctx, (uint8_t)(c % 2));
            printf("sethme %d %u %u %u %u %u %u %u %u\n", c % 2, (unsigned)mnw, (unsigned)mnh, (unsigned)mxw,
                   (unsigned)mxh, (unsigned)ctx.hme_l0_sa.sa_min.width, (unsigned)ctx.hme_l0_sa.sa_min.height,
                   (unsigned)ctx.hme_l0_sa.sa_max.width, (unsigned)ctx.hme_l0_sa.sa_max.height);
        }
        for (c = 0; c < 4; ++c) {
            MeContext ctx;
            EbByte predPtr[3], srcPtr2[3];
            uint32_t stridePred[3], strideSrc[3];
            PictureParentControlSet pcs;
            svtd_seed(0xA2800 + c);
            svtd_fill_u8(predP, 96 * 96);
            svtd_fill_u8(srcP, 96 * 96);
            memset(&ctx, 0, sizeof(ctx));
            memset(&pcs, 0, sizeof(pcs));
            predPtr[0] = predP;
            srcPtr2[0] = srcP;
            stridePred[0] = 96;
            strideSrc[0] = 96;
            ctx.tf_64x64_mv_x = (int16_t)svtd_int(-100, 100);
            ctx.tf_64x64_mv_y = (int16_t)svtd_int(-100, 100);
            pcs.tf_ctrls.sub_sampling_shift = (uint8_t)(c % 2);
            convert_64x64_info_to_32x32_info(&pcs, &ctx, predPtr, NULL, stridePred, srcPtr2, NULL, strideSrc, false);
            printf("conv32 %d %d %d %d %d %d", c % 2, (int)ctx.tf_64x64_mv_x, (int)ctx.tf_64x64_mv_y,
                   svtd_byte_sum(predP, 96 * 96), svtd_byte_sum(srcP, 96 * 96),
                   (int)pcs.tf_ctrls.sub_sampling_shift);
            for (i = 0; i < 4; ++i) printf(" %d", (int)ctx.tf_32x32_mv_x[i]);
            for (i = 0; i < 4; ++i) printf(" %d", (int)ctx.tf_32x32_mv_y[i]);
            for (i = 0; i < 4; ++i) printf(" %llu", (unsigned long long)ctx.tf_32x32_block_error[i]);
            for (i = 0; i < 4; ++i) printf(" %d", ctx.tf_32x32_block_split_flag[i]);
            printf("\n");
        }
    }
}

// ---------------------------------------------------------------------------
// noise model: linsolve / equation system / strength solver / flat-block
// finder / AR update
// ---------------------------------------------------------------------------
static void svtd_print_doubles(const double* v, int n) {
    int i;
    for (i = 0; i < n; ++i) {
        printf(" ");
        print_double(v[i]);
    }
}

static void emit_noise_model(void) {
    int c, i, j;
    // linsolve: well-conditioned + singular systems at n = 2..4
    for (c = 0; c < 12; ++c) {
        double A[16], b[4], x[4];
        int n = 2 + (c % 3);
        svtd_seed(0xA3000 + c);
        for (i = 0; i < n * n; ++i) A[i] = svtd_double(-4.0, 4.0);
        for (i = 0; i < n; ++i) A[i * n + i] += 8.0;  // diagonally dominant
        for (i = 0; i < n; ++i) b[i] = svtd_double(-10.0, 10.0);
        if (c >= 9) A[0] = 0.0;  // singular first pivot
        printf("linsolve %d %d", n, c >= 9 ? 1 : 0);
        for (i = 0; i < n * n; ++i) {
            printf(" ");
            print_double(A[i]);
        }
        for (i = 0; i < n; ++i) {
            printf(" ");
            print_double(b[i]);
        }
        {
            int ret = linsolve(n, A, n, b, x);
            printf(" %d", ret);
            if (ret) svtd_print_doubles(x, n);
        }
        printf("\n");
    }
    // equation_system_solve through the solver: init, measurements, solve
    for (c = 0; c < 8; ++c) {
        AomNoiseStrengthSolver solver;
        int numBins = 8 + (c % 3) * 6;
        int m = 4 + c * 2;
        svtd_seed(0xA3100 + c);
        printf("nsssolve %d %d", numBins, m);
        if (svt_aom_noise_strength_solver_init(&solver, numBins, 8)) {
            for (i = 0; i < m; ++i) {
                double mean = svtd_double(0.0, 255.0);
                double std = svtd_double(0.1, 6.0);
                svt_aom_noise_strength_solver_add_measurement(&solver, mean, std);
                printf(" ");
                print_double(mean);
                printf(" ");
                print_double(std);
            }
            {
                int ret = svt_aom_noise_strength_solver_solve(&solver);
                printf(" %d", ret);
                if (ret) svtd_print_doubles(solver.eqns.x, numBins);
            }
        } else {
            printf(" 0");
        }
        printf("\n");
        equation_system_free(&solver.eqns);
    }
    // fit_piecewise: the reduced lut
    for (c = 0; c < 6; ++c) {
        AomNoiseStrengthSolver solver;
        AomNoiseStrengthLut lut;
        int numBins = 12 + (c % 3) * 4;
        int maxOut = 3 + c;
        int m = 10 + c * 3;
        svtd_seed(0xA3200 + c);
        printf("fitpiece %d %d %d", numBins, maxOut, m);
        if (svt_aom_noise_strength_solver_init(&solver, numBins, 8)) {
            for (i = 0; i < m; ++i) {
                const double mean = svtd_double(0.0, 255.0), std = svtd_double(0.1, 6.0);  // sequenced draws
                svt_aom_noise_strength_solver_add_measurement(&solver, mean, std);
            }
            svt_aom_noise_strength_solver_solve(&solver);
            for (i = 0; i < numBins; ++i) {
                printf(" ");
                print_double(solver.eqns.x[i]);
            }
            i = svt_aom_noise_strength_solver_fit_piecewise(&solver, maxOut, &lut);
            printf(" %d %d", i, lut.num_points);
            for (j = 0; j < lut.num_points; ++j) {
                printf(" ");
                print_double(lut.points[j][0]);
                printf(" ");
                print_double(lut.points[j][1]);
            }
        }
        printf("\n");
        equation_system_free(&solver.eqns);
    }
    // num_coeffs + noise_state_init + chroma fallback
    for (c = 0; c < 8; ++c) {
        AomNoiseModelParams params;
        params.shape = (AomNoiseShape)(c % 2);
        params.lag = 1 + (c % 4);
        params.bit_depth = 8;
        params.use_highbd = 0;
        printf("numcoeffs %d %d %d\n", (int)params.shape, params.lag, num_coeffs(params));
    }
    for (c = 0; c < 4; ++c) {
        AomNoiseState state;
        memset(&state, 0, sizeof(state));
        printf("nstateinit %d %d %d\n", 4 + c, 8, noise_state_init(&state, 4 + c, 8));
    }
    for (c = 0; c < 4; ++c) {
        AomEquationSystem eqns;
        int n = 3 + c;
        svtd_seed(0xA3300 + c);
        equation_system_init(&eqns, n);
        for (i = 0; i < n * n; ++i) eqns.A[i] = svtd_double(-2.0, 2.0);
        for (i = 0; i < n; ++i) eqns.A[i * n + i] += 6.0;
        for (i = 0; i < n; ++i) eqns.b[i] = svtd_double(-5.0, 5.0);
        set_chroma_coefficient_fallback_soln(&eqns);
        printf("chromafall %d %d", n, c);
        svtd_print_doubles(eqns.x, n);
        printf("\n");
        equation_system_free(&eqns);
    }
    // get_block_mean / get_noise_var (the lowbd instantiations, edge-clamped)
    {
        static uint8_t data[64 * 80], den[64 * 80];
        for (c = 0; c < 12; ++c) {
            int w = 64, h = 64, stride = 80;
            int bs = 8 + (c % 3) * 8;
            int xO = (c % 2) ? w - bs / 2 : svtd_int(0, w - 1);  // force edge clamping
            int yO = (c % 2) ? h - bs / 2 : svtd_int(0, h - 1);
            svtd_seed(0xA3400 + c);
            svtd_fill_u8(data, 64 * 80);
            svtd_fill_u8(den, 64 * 80);
            printf("gbmean %d %d %d %d %d %d %d ", w, h, stride, bs, xO, yO, svtd_byte_sum(data, 64 * 80));
            print_double(get_block_mean(data, w, h, stride, xO, yO, bs, 0));
            printf("\n");
            printf("gnvar %d %d %d %d %d %d %d %d %d ", w, h, stride, bs, bs, xO, yO, svtd_byte_sum(data, 64 * 80),
                   svtd_byte_sum(den, 64 * 80));
            // NOTE the argument order: the reference's dispatcher declares
            // (w, h, stride) while its macro body takes (stride, w, h), and
            // the live caller (add_noise_std_observations, noise_model.c:929)
            // passes (stride, w', h') - the double transposition cancels.
            // Mirroring the LIVE CALLER's argument list captures the
            // reference's effective behavior.
            print_double(get_noise_var(data, den, stride, w, h, xO, yO, bs, bs, 0));
            printf("\n");
        }
    }
    // extract_ar_row (with and without the alt luma plane)
    {
        static uint8_t data[48 * 64], den[48 * 64], alt[48 * 64], altden[48 * 64];
        int32_t coords[6][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {0, -2}};
        double buffer[8];
        for (c = 0; c < 8; ++c) {
            int stride = 48 + (c % 3) * 8;
            int x = 8 + c, y = 8 + (c % 5);
            int subLog2[2] = {1, 1};
            double val;
            svtd_seed(0xA3500 + c);
            svtd_fill_u8(data, 48 * 64);
            svtd_fill_u8(den, 48 * 64);
            svtd_fill_u8(alt, 48 * 64);
            svtd_fill_u8(altden, 48 * 64);
            val = extract_ar_row_lowbd(coords, 6, data, den, stride, subLog2,
                                       (c % 2) ? alt : NULL, (c % 2) ? altden : NULL, 56, x, y, buffer);
            printf("earow %d %d %d %d %d %d ", stride, x, y, c % 2, svtd_byte_sum(data, 48 * 64),
                   svtd_byte_sum(den, 48 * 64));
            print_double(val);
            svtd_print_doubles(buffer, c % 2 ? 7 : 6);
            printf("\n");
        }
    }
    // add_block_observations + add_noise_std + ar solve + the model update
    {
        static uint8_t data[3][64 * 72], den[3][64 * 72], flat[128];
        AomNoiseModel model;
        AomNoiseModelParams params;
        const uint8_t* dataPtr[3];
        const uint8_t* denPtr[3];
        int32_t strideArr[3];
        int32_t sub[2] = {1, 1};
        for (c = 0; c < 3; ++c) {
            int w = 64, h = 64, stride = 72, blockSize = 8;
            svtd_seed(0xA3600 + c);
            for (j = 0; j < 3; ++j) {
                svtd_fill_u8(data[j], 64 * 72);
                svtd_fill_u8(den[j], 64 * 72);
                strideArr[j] = stride;
                dataPtr[j] = data[j];
                denPtr[j] = den[j];
            }
            // flat map: mostly flat with two photo blocks
            memset(flat, 0, sizeof(flat));
            for (i = 0; i < 64; ++i) flat[i] = (i % 7 == 3) ? 0 : 255;
            memset(&model, 0, sizeof(model));
            params.shape = AOM_NOISE_SHAPE_DIAMOND;
            params.lag = 2;
            params.bit_depth = 8;
            params.use_highbd = 0;
            svt_aom_noise_model_init(&model, params);
            printf("nmupdate %d %d %d %d %d %d", w, h, stride, blockSize, c, svtd_byte_sum(flat, 64));
            for (j = 0; j < 3; ++j) printf(" %d", svtd_byte_sum(data[j], 64 * 72));
            for (j = 0; j < 3; ++j) printf(" %d", svtd_byte_sum(den[j], 64 * 72));
            {
                AomNoiseStatus st = noise_model_update(&model, dataPtr, denPtr, w, h, strideArr, sub, flat,
                                                       blockSize);
                printf(" %d", (int)st);
                if (st == AOM_NOISE_STATUS_OK) {
                    for (j = 0; j < 3; ++j) {
                        int n = model.latest_state[j].eqns.n;
                        printf(" %d %lld", n, (long long)model.latest_state[j].num_observations);
                        svtd_print_doubles(model.latest_state[j].eqns.x, n);
                        printf(" %lld", (long long)model.latest_state[j].strength_solver.num_equations);
                        svtd_print_doubles(model.latest_state[j].strength_solver.eqns.x,
                                           model.latest_state[j].strength_solver.num_bins);
                    }
                }
            }
            printf("\n");
            svt_aom_noise_model_free(&model);
        }
    }
    // flat-block finder
    {
        static uint8_t img[64 * 80], flatBlocks[64];
        AomFlatBlockFinder bf;
        for (c = 0; c < 4; ++c) {
            int w = 64, h = 64, stride = 80, bs = (c < 2) ? 16 : 8;
            double plane[16 * 16], block[16 * 16];
            svtd_seed(0xA3700 + c);
            if (c % 2 == 0)
                svtd_fill_sc_image(img, w, h, stride, 0xA3700 + c);
            else
                svtd_fill_u8(img, 64 * 80);
            svt_aom_flat_block_finder_init(&bf, bs, 8, 0);
            svt_aom_flat_block_finder_extract_block_c(&bf, img, w, h, stride, c * 3, c * 5, plane, block);
            printf("fbfextract %d %d %d %d %d %d", bs, w, h, stride, c * 3, c * 5);
            svtd_print_doubles(plane, bs * bs);
            printf(" %d", (int)svt_aom_flat_block_finder_run(&bf, img, w, h, stride, flatBlocks));
            for (i = 0; i < (w / bs) * (h / bs); ++i) printf(" %u", (unsigned)flatBlocks[i]);
            printf("\n");
            svt_aom_flat_block_finder_free(&bf);
        }
    }
    // noise psd + tx filter + pointwise + window function
    for (c = 0; c < 8; ++c) {
        int bs = 8 + (c % 3) * 8;
        float factor = 2.0f + c * 0.5f;
        printf("psd %d ", bs);
        print_float(svt_aom_noise_psd_get_default_value(bs, factor));
        printf(" %d\n", (int)(factor * 10));
    }
    {
        static float txBlock[32 * 32 * 2];
        for (c = 0; c < 4; ++c) {
            int bs = (c < 2) ? 8 : 16;
            float psd = 0.5f + c * 0.7f;
            svtd_seed(0xA3800 + c);
            svtd_fill_f32(txBlock, 32 * 32 * 2);
            printf("ntxfilter %d ", bs);
            print_float(psd);
            printf(" %llu", (unsigned long long)svtd_bytes_sum(txBlock, 32 * 32 * 8));
            svt_aom_noise_tx_filter_c(bs, txBlock, psd);
            for (i = 0; i < bs * bs * 2; ++i) {
                printf(" ");
                print_float(txBlock[i]);
            }
            printf("\n");
        }
    }
    {
        static float a[64], b[64], cc[64];
        static double bD[64], cD[64];
        for (c = 0; c < 4; ++c) {
            int n = 16 + c * 16;
            svtd_seed(0xA3900 + c);
            svtd_fill_f32(a, 64);
            svtd_fill_f32(b, 64);
            svtd_fill_f32(cc, 64);
            for (i = 0; i < 64; ++i) {
                bD[i] = b[i];
                cD[i] = cc[i];
            }
            printf("pointwise %d %d", n, c);
            svt_av1_pointwise_multiply_c(a, b, cc, bD, cD, n);
            for (i = 0; i < n; ++i) {
                printf(" ");
                print_float(cc[i]);
            }
            printf("\n");
        }
    }
    {
        static float result[16 * 16], block[16 * 16], plane[16 * 16];
        static const float wf[16] = {0.5f, 0.9f, 1.0f, 0.9f, 0.5f, 0.1f, 0.0f, 0.0f,
                                     0.5f, 0.9f, 1.0f, 0.9f, 0.5f, 0.1f, 0.0f, 0.0f};
        for (c = 0; c < 4; ++c) {
            int ys = 16, xs = 16;
            svtd_seed(0xA3950 + c);
            svtd_fill_f32(result, 16 * 16);
            svtd_fill_f32(block, 16 * 16);
            svtd_fill_f32(plane, 16 * 16);
            printf("winfun %d %d %u ", ys, xs, (unsigned)(c % 3));
            svt_av1_apply_window_function_to_plane_c(ys, xs, result, 16, block, plane, wf);
            for (i = 0; i < 16; ++i) {
                printf(" ");
                print_float(result[i]);
            }
            printf("\n");
        }
    }
}

// ---------------------------------------------------------------------------
// resize 1D kernels + the superres decision
// ---------------------------------------------------------------------------
static void emit_resize(void) {
    static uint8_t in[96 * 128], out[96 * 128], otmp[256];
    static const int lens[8] = {4, 8, 9, 16, 31, 32, 63, 64};
    int c, i, r;
    for (c = 0; c < 8; ++c) {
        printf("d2len %d %d %d\n", lens[c], c % 3, get_down2_length(lens[c], c % 3));
        printf("d2steps %d %d %d\n", lens[c] * (1 + c % 4), lens[c],
               get_down2_steps(lens[c] * (1 + c % 4), lens[c]));
    }
    for (c = 0; c < 8; ++c) {
        static uint8_t outBuf[96];
        int len = lens[c];
        svtd_seed(0xA4000 + c);
        svtd_fill_u8(in, 96 * 128);
        memset(outBuf, 0xAA, sizeof(outBuf));
        if (len % 2 == 0)
            svt_av1_down2_symeven_c(in, len, outBuf);
        else
            down2_symodd(in, len, outBuf);
        printf("d2 %d %d %d ", len, len % 2, svtd_byte_sum(in, len));
        for (i = 0; i < (len + 1) / 2; ++i) printf(" %u", (unsigned)outBuf[i]);
        printf("\n");
    }
    for (c = 0; c < 8; ++c) {
        static uint8_t outBuf[128];
        int inLen = lens[c % 8], outLen = lens[(c + 3) % 8];
        const InterpKernel* filters = choose_interp_filter(inLen, outLen);
        svtd_seed(0xA4100 + c);
        svtd_fill_u8(in, 96 * 128);
        memset(outBuf, 0xAA, sizeof(outBuf));
        printf("icore %d %d %d %d ", inLen, outLen, (int)filters[0][0], svtd_byte_sum(in, inLen));
        svt_av1_interpolate_core_c(in, inLen, outBuf, outLen, &filters[0][0]);
        for (i = 0; i < outLen; ++i) printf(" %u", (unsigned)outBuf[i]);
        printf("\n");
        memset(outBuf, 0xAA, sizeof(outBuf));
        interpolate(in, inLen, outBuf, outLen);
        printf("interp %d %d %d ", inLen, outLen, svtd_byte_sum(in, inLen));
        for (i = 0; i < outLen; ++i) printf(" %u", (unsigned)outBuf[i]);
        printf("\n");
    }
    for (c = 0; c < 6; ++c) {
        static uint8_t outBuf[128];
        int inLen = lens[c], outLen = lens[(c + 5) % 8];
        svtd_seed(0xA4200 + c);
        svtd_fill_u8(in, 96 * 128);
        memset(outBuf, 0xAA, sizeof(outBuf));
        resize_multistep(in, inLen, outBuf, outLen, otmp);
        printf("rmulti %d %d %d ", inLen, outLen, svtd_byte_sum(in, inLen));
        for (i = 0; i < outLen; ++i) printf(" %u", (unsigned)outBuf[i]);
        printf("\n");
    }
    for (c = 0; c < 3; ++c) {
        int w = (c == 0) ? 16 : (c == 1) ? 64 : 32;
        int h = (c == 0) ? 16 : (c == 1) ? 64 : 32;
        int w2 = w / 2, h2 = h / 2;
        int inStride = w + 8, outStride = w2 + 4;
        svtd_seed(0xA4300 + c);
        svtd_fill_u8(in, 96 * 128);
        memset(out, 0xAA, sizeof(out));
        printf("rplane %d %d %d %d %d %d %d ", w, h, w2, h2, inStride, outStride, svtd_byte_sum(in, 96 * 128));
        if (svt_av1_resize_plane_c(in, h, w, inStride, out, h2, w2, outStride) == EB_ErrorNone) {
            for (r = 0; r < h2; ++r)
                for (i = 0; i < w2; ++i) printf(" %u", (unsigned)out[r * outStride + i]);
        }
        printf("\n");
        memset(out, 0xAA, sizeof(out));
        printf("rplaneh %d %d %d %d %d %d %d ", w, h, w2, h, inStride, outStride, svtd_byte_sum(in, 96 * 128));
        if (svt_av1_resize_plane_horizontal(in, h, w, inStride, out, h, w2, outStride) == EB_ErrorNone) {
            for (r = 0; r < h; ++r)
                for (i = 0; i < w2; ++i) printf(" %u", (unsigned)out[r * outStride + i]);
        }
        printf("\n");
    }
    // superres decision: the scalar predicates
    for (c = 0; c < 8; ++c) {
        printf("srdenom %d %u\n", 8 + c, (unsigned)svt_aom_get_denom_idx((uint8_t)(8 + c)));
        printf("c2smi %d %d %d\n", c * 7, 8 + (c % 5), coded_to_superres_mi(c * 7, 8 + (c % 5)));
    }
    svtd_seed(0xA4400);
    for (c = 0; c < 8; ++c) {
        int ft = c % 2;
        int hier = c % 3;
        int tl = c % 3;
        RATE_CONTROL rc;
        SequenceControlSet scs;
        PictureParentControlSet pcs;
        memset(&rc, 0, sizeof(rc));
        memset(&scs, 0, sizeof(scs));
        memset(&pcs, 0, sizeof(pcs));
        rc.frames_to_key = 1 + (c % 3);
        scs.static_config.superres_mode = (c % 2) ? SUPERRES_AUTO : SUPERRES_QTHRESH;
        scs.static_config.superres_auto_search_type = c % 3;
        pcs.frm_hdr.frame_type = ft ? INTER_FRAME : KEY_FRAME;
        pcs.hierarchical_levels = hier;
        pcs.temporal_layer_index = tl;
        printf("futype %d %d %d %d\n", ft, hier, tl, svt_aom_get_frame_update_type(&pcs));
        printf("eq2t %d %d %.17g\n", rc.frames_to_key, svt_aom_get_frame_update_type(&pcs),
               get_energy_by_q2_thresh(&rc, svt_aom_get_frame_update_type(&pcs)));
        printf("srra %d %d %d\n", scs.static_config.superres_mode,
               scs.static_config.superres_auto_search_type, av1_superres_in_recode_allowed(&scs));
    }
    {
        static const double threshq[4] = {0.008, 0.012, 0.02, 0.05};
        static const double threshp[4] = {0.2, 0.5, 1.0, 2.0};
        for (c = 0; c < 6; ++c) {
            double energy[17];
            int qindex = (int)(svtd_u32() % 256);
            svtd_seed(0xA4500 + c);
            for (i = 1; i <= 16; ++i) energy[i] = svtd_double(0.0, 100000.0);
            printf("srdqe %d ", qindex);
            print_double(threshq[c % 4]);
            printf(" ");
            print_double(threshp[c % 4]);
            for (i = 1; i <= 16; ++i) {
                printf(" ");
                print_double(energy[i]);
            }
            printf(" %u\n", (unsigned)get_superres_denom_from_qindex_energy(qindex, energy, threshq[c % 4],
                                                                            threshp[c % 4]));
        }
    }
    // raw 16x4 DCT vectors (localizes an analyze_hor_freq divergence to the
    // transform itself vs the energy walk)
    {
        Txfm2dFlipCfg cfgDbg;
        svt_aom_transform_config(H_DCT, TX_16X4, &cfgDbg);
        printf("cfg164 txsize %d ud %d lr %d cbc %d cbr %d tcol %d trow %d snc %d snr %d shift %d %d %d\n",
               (int)cfgDbg.tx_size, cfgDbg.ud_flip, cfgDbg.lr_flip, (int)cfgDbg.cos_bit_col,
               (int)cfgDbg.cos_bit_row, (int)cfgDbg.txfm_type_col, (int)cfgDbg.txfm_type_row,
               (int)cfgDbg.stage_num_col, (int)cfgDbg.stage_num_row, (int)cfgDbg.shift[0], (int)cfgDbg.shift[1],
               (int)cfgDbg.shift[2]);
    }
    for (c = 0; c < 7; ++c) {
        static int16_t src16[16 * 4];
        static int32_t coeff[16 * 4];
        svtd_seed(0xA4650 + c);
        if (c < 4) {
            for (i = 0; i < 16 * 4; ++i) {
                const uint8_t lo = svtd_byte(), hi = svtd_byte();  // sequenced: the C++ mirror must match
                src16[i] = (int16_t)(lo | ((hi & 1) << 8));
            }
        } else {
            memset(src16, (int)(c - 3), sizeof(src16));  // constant blocks 1/2/3
        }
        svt_av1_fwd_txfm2d_16x4_c(src16, coeff, 16, H_DCT, EB_EIGHT_BIT);
        printf("tx164 %d", svtd_byte_sum((const uint8_t*)src16, 16 * 4 * 2));
        for (i = 0; i < 16 * 4; ++i) printf(" %d", coeff[i]);
        printf("\n");
    }
    // analyze_hor_freq + calc_superres_params (the capstones)
    {
        static uint8_t img[128 * 144];
        SequenceControlSet scs;
        PictureParentControlSet pcs;
        SvtdA11EncCtx encCtx;
        EbPictureBufferDesc pic;
        for (c = 0; c < 4; ++c) {
            int w = (c < 2) ? 64 : 128;
            int h = (c < 2) ? 64 : 128;
            int stride = 144;
            double energy[17];
            memset(&scs, 0, sizeof(scs));
            memset(&pcs, 0, sizeof(pcs));
            memset(&encCtx, 0, sizeof(encCtx));
            memset(&pic, 0, sizeof(pic));
            scs.enc_ctx = &encCtx;
            scs.enc_ctx->rc.frames_to_key = 1 + c;
            pic.width = (uint32_t)w;
            pic.height = (uint32_t)h;
            pic.y_buffer = img;
            pic.y_stride = (uint32_t)stride;
            pcs.enhanced_pic = &pic;
            svtd_seed(0xA4600 + c);
            svtd_fill_u8(img, 128 * 144);
            analyze_hor_freq(&pcs, energy);
            printf("ahrf %d %d %d %d", w, h, stride, svtd_byte_sum(img, 128 * 144));
            for (i = 1; i <= 15; ++i) {
                printf(" ");
                print_double(energy[i]);
            }
            printf("\n");
        }
        for (c = 0; c < 8; ++c) {
            superres_params_type spr;
            memset(&scs, 0, sizeof(scs));
            memset(&pcs, 0, sizeof(pcs));
            memset(&encCtx, 0, sizeof(encCtx));
            memset(&pic, 0, sizeof(pic));
            memset(&spr, 0, sizeof(spr));
            scs.enc_ctx = &encCtx;
            scs.enc_ctx->rc.frames_to_key = 1 + (c % 3);
            scs.static_config.superres_mode = c % 5;
            scs.static_config.superres_denom = (uint8_t)(9 + c);
            scs.static_config.superres_kf_denom = (uint8_t)(10 + c);
            scs.static_config.superres_qthres = (uint8_t)(10 + c * 5);
            scs.static_config.superres_kf_qthres = (uint8_t)(20 + c * 5);
            scs.static_config.superres_auto_search_type = c % 3;
            pcs.scs = &scs;
            pcs.frm_hdr.frame_type = (c % 2) ? INTER_FRAME : KEY_FRAME;
            pcs.frm_hdr.allow_intrabc = (c == 6) ? 1 : 0;
            pcs.frm_hdr.allow_screen_content_tools = (c == 5) ? 1 : 0;
            pcs.picture_qp = (uint8_t)(5 + c * 7);  // 5..54: inside the 64-entry quantizer_to_qindex table
            pcs.hierarchical_levels = c % 3;
            pcs.temporal_layer_index = c % 2;
            pic.width = 128;
            pic.height = 128;
            pic.y_buffer = img;
            pic.y_stride = 144;
            pcs.enhanced_pic = &pic;
            svtd_seed(0xA4700 + c);
            svtd_fill_u8(img, 128 * 144);
            calc_superres_params(&spr, &scs, &pcs);
            printf("calcsp %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", c % 5, 9 + c, 10 + c, 10 + c * 5, 20 + c * 5,
                   c % 3, (c % 2) ? 1 : 0, (c == 6) ? 1 : 0, (c == 5) ? 1 : 0, 5 + c * 7, c % 3, c % 2,
                   (int)spr.superres_denom, pcs.superres_total_recode_loop, pcs.superres_recode_loop);
            for (i = 0; i <= NUM_SR_SCALES; ++i) printf(" %u", (unsigned)pcs.superres_denom_array[i]);
            printf("\n");
        }
    }
}

// ---------------------------------------------------------------------------
// firstpass: the pure accumulation
// ---------------------------------------------------------------------------
static void emit_firstpass(void) {
    FIRSTPASS_STATS section, frame;
    int c;
    svtd_seed(0xA4800);
    svt_av1_twopass_zero_stats(&section);
    printf("fpzero %.17g %.17g %.17g %.17g\n", section.frame, section.coded_error, section.count, section.duration);
    for (c = 0; c < 4; ++c) {
        frame.frame = svtd_double(0.0, 100.0);
        frame.coded_error = svtd_double(0.0, 1e6);
        frame.count = 1.0;
        frame.duration = svtd_double(0.0, 1.0);
        svt_av1_accumulate_stats(&section, &frame);
        printf("fpacc ");
        print_double(frame.frame);
        printf(" ");
        print_double(frame.coded_error);
        printf(" ");
        print_double(frame.duration);
        printf(" ");
        print_double(section.frame);
        printf(" ");
        print_double(section.coded_error);
        printf(" ");
        print_double(section.count);
        printf(" ");
        print_double(section.duration);
        printf("\n");
    }
}

// ---------------------------------------------------------------------------
// fft 1D/2D
// ---------------------------------------------------------------------------
static void emit_fft(void) {
    static float in[32 * 32], temp[32 * 32], out[2 * 32 * 32];
    static const int ns[5] = {2, 4, 8, 16, 32};
    int c, n, i;
    for (c = 0; c < 20; ++c) {
        n = ns[c % 5];
        svtd_seed(0xA5000 + c);
        svtd_fill_f32(in, n);
        memset(out, 0, sizeof(out));
        switch (n) {
        case 2: svt_aom_fft1d_2_float(in, out, 1); break;
        case 4: svt_aom_fft1d_4_float(in, out, 1); break;
        case 8: svt_aom_fft1d_8_float(in, out, 1); break;
        case 16: svt_aom_fft1d_16_float(in, out, 1); break;
        case 32: svt_aom_fft1d_32_float(in, out, 1); break;
        }
        printf("fft1d %d %llu", n, (unsigned long long)svtd_bytes_sum(in, n * 4));
        for (i = 0; i < n; ++i) {
            printf(" ");
            print_float(out[i]);
        }
        printf("\n");
        // inverse on the forward's packed spectrum
        memset(out, 0, sizeof(out));
        switch (n) {
        case 2: svt_aom_ifft1d_2_float(in, out, 1); break;
        case 4: svt_aom_ifft1d_4_float(in, out, 1); break;
        case 8: svt_aom_ifft1d_8_float(in, out, 1); break;
        case 16: svt_aom_ifft1d_16_float(in, out, 1); break;
        case 32: svt_aom_ifft1d_32_float(in, out, 1); break;
        }
        printf("ifft1d %d %llu", n, (unsigned long long)svtd_bytes_sum(in, n * 4));
        for (i = 0; i < n; ++i) {
            printf(" ");
            print_float(out[i]);
        }
        printf("\n");
    }
    for (c = 0; c < 15; ++c) {
        n = ns[c % 5];
        svtd_seed(0xA5100 + c);
        svtd_fill_f32(in, n * n);
        memset(temp, 0, sizeof(temp));
        memset(out, 0, sizeof(out));
        switch (n) {
        case 2: svt_aom_fft2x2_float_c(in, temp, out); break;
        case 4: svt_aom_fft4x4_float_c(in, temp, out); break;
        case 8: svt_aom_fft8x8_float_c(in, temp, out); break;
        case 16: svt_aom_fft16x16_float_c(in, temp, out); break;
        case 32: svt_aom_fft32x32_float_c(in, temp, out); break;
        }
        printf("fft2d %d %llu", n, (unsigned long long)svtd_bytes_sum(in, n * n * 4));
        for (i = 0; i < n * (n / 2 + 1) * 2; ++i) {
            printf(" ");
            print_float(out[i]);
        }
        printf("\n");
        // inverse on the FORWARD's packed spectrum (the ifft_2d_gen contract:
        // the input is the 2*n*n packed form, so the fixture builds it with
        // the forward first - the raw LCG block is not a valid spectrum)
        {
            static float spec[2 * 32 * 32], out2[32 * 32];
            memset(spec, 0, sizeof(spec));
            memcpy(spec, out, sizeof(float) * n * (n / 2 + 1) * 2);
            memset(temp, 0, sizeof(temp));
            memset(out2, 0, sizeof(out2));
            switch (n) {
            case 2: svt_aom_ifft2x2_float_c(spec, temp, out2); break;
            case 4: svt_aom_ifft4x4_float_c(spec, temp, out2); break;
            case 8: svt_aom_ifft8x8_float_c(spec, temp, out2); break;
            case 16: svt_aom_ifft16x16_float_c(spec, temp, out2); break;
            case 32: svt_aom_ifft32x32_float_c(spec, temp, out2); break;
            }
            printf("ifft2d %d %llu", n, (unsigned long long)svtd_bytes_sum(in, n * n * 4));
            for (i = 0; i < n * n; ++i) {
                printf(" ");
                print_float(out2[i]);
            }
            printf("\n");
        }
    }
}

int main(void) {
    svtd_a11_init_fn_ptr();
    emit_mean_family();
    emit_histogram_downsample();
    emit_b64_variance();
    emit_palette_detectors();
    emit_temporal_scalars();
    emit_temporal_kernels();
    emit_noise_model();
    emit_resize();
    emit_firstpass();
    emit_fft();
    return 0;
}


