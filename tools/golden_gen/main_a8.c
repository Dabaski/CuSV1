// main_a8.c - the independent compiled-SVT golden driver for the A8
// deblocking (8-bit) + CDEF kernels. Includes svt_a8_gen.c (single TU) so
// the EXPECTED VALUES come from the COMPILED SVT C, never from the port.
//
// The drive is deterministic: fixed interesting-value sets plus one fixed
// LCG. Every case prints ONE line: a function token, its input values, and
// the output the compiled SVT C produced (int outputs decimal, byte windows
// hex row-major). The committed expected_a8.txt is the verbatim stdout of
// this program (UTF-8, LF); the port test
// src/l10_filters/tests/test_filters_golden.cpp replays the same inputs
// against the port and compares line by line.
//
// Window discipline (so the replay needs no duplicated LCG): for the in-place
// filters (lpf_* / the filter cores) and the CDEF filter kernels the line
// carries the full INPUT READ WINDOW plus the full OUTPUT WINDOW, hex
// row-major. The replay pastes the input window into a constant-filled
// buffer, calls the port, and compares the output window - values outside
// the window are never read by the kernels, so the constant filler cannot
// influence the result.
#include <stdio.h>
#include <string.h>

#include "svt_a8_gen.c"

static uint64_t svtd_lcg_state = 0x853c49e6748fea9bULL;

static uint64_t svtd_next(void) {
    svtd_lcg_state =
        svtd_lcg_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return svtd_lcg_state >> 11;  // 53 random bits
}

static int svtd_int(int lo, int hi) {
    return lo + (int)(svtd_next() % (uint64_t)(hi - lo + 1));
}

static void print_hex8(const uint8_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) printf("%02x", p[i]);
}

static void print_hex16(const uint16_t* p, int n) {
    int i;
    for (i = 0; i < n; ++i) printf("%04x", p[i]);
}

// ---------------------------------------------------------------------------
// Deblocking drive buffers. 32x32 with stride 32; the filtered edge sits at
// row/col 16, so every tap read of every lpf family stays inside the window
// printed on the line.
// ---------------------------------------------------------------------------
static uint8_t svtd_buf[32 * 32];

// Horizontal families filter across a horizontal edge (p = rows < 16):
// edge axis = row. Vertical families: edge axis = col.
static void svtd_fill_buf(int mode, int edgeIsRow) {
    int r, c;
    for (r = 0; r < 32; ++r) {
        for (c = 0; c < 32; ++c) {
            uint8_t v;
            switch (mode) {
            case 0: v = 100; break;
            case 1: {
                int edge = edgeIsRow ? (r < 16) : (c < 16);
                v = (uint8_t)(edge ? 200 : 56);
                break;
            }
            case 2: v = (uint8_t)svtd_int(0, 255); break;
            default: v = (uint8_t)(97 + svtd_int(0, 6)); break;
            }
            svtd_buf[r * 32 + c] = v;
        }
    }
}

// Window rows [r0, r1) x cols [c0, c1), row-major.
static void svtd_print_win(int r0, int r1, int c0, int c1) {
    int r, c;
    for (r = r0; r < r1; ++r)
        for (c = c0; c < c1; ++c) printf("%02x", svtd_buf[r * 32 + c]);
}

// {tok, isVert, r0, span}: horizontal families print window rows r0..r0+span
// x cols 16..20; vertical families print rows 16..20 x cols r0..r0+span.
static const struct { const char* tok; int isVert; int r0; int span; } svtd_lpf[8] = {
    {"lpfh4", 0, 14, 4},  {"lpfv4", 1, 14, 4},  {"lpfh6", 0, 13, 6},
    {"lpfv6", 1, 13, 6},  {"lpfh8", 0, 12, 8},  {"lpfv8", 1, 12, 8},
    {"lpfh14", 0, 9, 14}, {"lpfv14", 1, 9, 14},
};

// ---------------------------------------------------------------------------
// CDEF drive buffers. The in buffer is CDEF_BSTRIDE(144)-strided; the block
// under test sits at (16,16) so the +/-2 taps stay inside the printed 12x12
// window rows 14..25 x cols 14..25.
// ---------------------------------------------------------------------------
static uint16_t svtd_cin[64 * 144];
static uint16_t svtd_cin2[64 * 144];
static uint8_t svtd_cin8[64 * 144];
static uint8_t svtd_cin8_2[64 * 144];
static uint16_t svtd_win[144];   // 12x12 input window (16-bit kernels)
static uint8_t svtd_win8[144];   // 12x12 input window (8-bit kernels)
static uint8_t svtd_dst8[64];
static uint16_t svtd_dst16[64];
static uint16_t svtd_img8x8[64];
static uint16_t svtd_img8x8b[64];

static void svtd_fill_cin(int sixteenBit) {
    int r, c;
    if (sixteenBit) {
        for (r = 0; r < 64; ++r)
            for (c = 0; c < 144; ++c) svtd_cin[r * 144 + c] = 200;
        for (r = 0; r < 12; ++r)
            for (c = 0; c < 12; ++c) svtd_cin[(14 + r) * 144 + 14 + c] = svtd_win[r * 12 + c];
    } else {
        for (r = 0; r < 64; ++r)
            for (c = 0; c < 144; ++c) svtd_cin8[r * 144 + c] = 128;
        for (r = 0; r < 12; ++r)
            for (c = 0; c < 12; ++c) svtd_cin8[(14 + r) * 144 + 14 + c] = svtd_win8[r * 12 + c];
    }
}

static void svtd_print_cin_win(void) {
    int r, c;
    for (r = 14; r < 26; ++r)
        for (c = 14; c < 26; ++c) printf("%04x", svtd_cin[r * 144 + c]);
}

static void svtd_print_cin8_win(void) {
    int r, c;
    for (r = 14; r < 26; ++r)
        for (c = 14; c < 26; ++c) printf("%02x", svtd_cin8[r * 144 + c]);
}

// Block extents from the CdefBlockSize value (the kernels' own rule:
// rows = (8X8 || 4X8) ? 8 : 4, cols = (8X8 || 8X4) ? 8 : 4).
static void svtd_block_dims(int bsize, int* rows, int* cols) {
    *rows = (bsize == BLOCK_8X8 || bsize == BLOCK_4X8) ? 8 : 4;
    *cols = (bsize == BLOCK_8X8 || bsize == BLOCK_8X4) ? 8 : 4;
}

// 16 find_dir image modes (8x8 logical, uint16; the caller applies stride).
static void svtd_finddir_img(int mode, uint16_t* img) {
    int i, j;
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 8; ++j) {
            int v;
            switch (mode) {
            case 0: v = 200; break;
            case 1: v = (j < 4) ? 40 : 216; break;
            case 2: v = (i < 4) ? 40 : 216; break;
            case 3: v = ((i + j) < 8) ? 60 : 200; break;
            case 4: v = ((i + (7 - j)) < 8) ? 60 : 200; break;
            case 5: v = 24 * i; break;
            case 6: v = 24 * j; break;
            case 7: v = ((i + j) & 1) ? 180 : 76; break;
            case 8: case 9: case 10: case 11: case 12: case 13:
                v = svtd_int(0, 1023); break;
            case 14: case 15:
                v = ((i * 8 + j) % 5 == 0) ? 0x7F7F : svtd_int(0, 1023); break;
            default: v = 0; break;
            }
            img[i * 8 + j] = (uint16_t)v;
        }
    }
}

// 12 find_dir image modes, 8-bit.
static void svtd_finddir_img8(int mode, uint8_t* img) {
    int i, j;
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 8; ++j) {
            int v;
            switch (mode) {
            case 0: v = 100; break;
            case 1: v = (j < 4) ? 40 : 216; break;
            case 2: v = (i < 4) ? 40 : 216; break;
            case 3: v = ((i + j) < 8) ? 60 : 200; break;
            case 4: v = ((i + (7 - j)) < 8) ? 60 : 200; break;
            case 5: v = 24 * i; break;
            case 6: v = 24 * j; break;
            case 7: v = ((i + j) & 1) ? 180 : 76; break;
            case 8: case 9: case 10: case 11: v = svtd_int(0, 255); break;
            default: v = 0; break;
            }
            img[i * 8 + j] = (uint8_t)v;
        }
    }
}

// Find_dir drives: paste the logical 8x8 image at the buffer origin and
// return the buffer (find_dir reads img[i*stride + j], i,j in [0,8), and
// never taps - the origin placement needs no halo).
static uint16_t* svtd_cin_fill(const uint16_t* img, int stride) {
    int r, c;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin[r * 144 + c] = 0;
    for (r = 0; r < 8; ++r)
        for (c = 0; c < 8; ++c) svtd_cin[r * stride + c] = img[r * 8 + c];
    return svtd_cin;
}

static uint16_t* svtd_cin_fill_b(const uint16_t* img, int stride) {
    int r, c;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin2[r * 144 + c] = 0;
    for (r = 0; r < 8; ++r)
        for (c = 0; c < 8; ++c) svtd_cin2[r * stride + c] = img[r * 8 + c];
    return svtd_cin2;
}

static uint8_t* svtd_cin8_fill(const uint8_t* img, int stride) {
    int r, c;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin8[r * 144 + c] = 0;
    for (r = 0; r < 8; ++r)
        for (c = 0; c < 8; ++c) svtd_cin8[r * stride + c] = img[r * 8 + c];
    return svtd_cin8;
}

static uint8_t* svtd_cin8_fill_b(const uint8_t* img, int stride) {
    int r, c;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin8_2[r * 144 + c] = 0;
    for (r = 0; r < 8; ++r)
        for (c = 0; c < 8; ++c) svtd_cin8_2[r * stride + c] = img[r * 8 + c];
    return svtd_cin8_2;
}

// List-walker drives: dlist[k] = {k/4, k%4}; block k carries image A (even
// k) or B (odd k). Blocks outside the dlist stay zero (never read).
static void svtd_cin_fill_list(const uint16_t* imgA, const uint16_t* imgB, CdefList* dlist, int count) {
    int bi, r, c;
    const uint16_t* img;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin[r * 144 + c] = 0;
    for (bi = 0; bi < count; ++bi) {
        dlist[bi].by = (uint8_t)(bi / 4);
        dlist[bi].bx = (uint8_t)(bi % 4);
        img = (bi % 2) ? imgB : imgA;
        for (r = 0; r < 8; ++r)
            for (c = 0; c < 8; ++c)
                svtd_cin[(8 * dlist[bi].by + r) * 144 + 8 * dlist[bi].bx + c] = img[r * 8 + c];
    }
}

static void svtd_cin8_fill_list(const uint8_t* imgA, const uint8_t* imgB, CdefList* dlist, int count) {
    int bi, r, c;
    const uint8_t* img;
    for (r = 0; r < 64; ++r)
        for (c = 0; c < 144; ++c) svtd_cin8[r * 144 + c] = 0;
    for (bi = 0; bi < count; ++bi) {
        dlist[bi].by = (uint8_t)(bi / 4);
        dlist[bi].bx = (uint8_t)(bi % 4);
        img = (bi % 2) ? imgB : imgA;
        for (r = 0; r < 8; ++r)
            for (c = 0; c < 8; ++c)
                svtd_cin8[(8 * dlist[bi].by + r) * 144 + 8 * dlist[bi].bx + c] = img[r * 8 + c];
    }
}

// One cfb-family case: fill the 12x12 in window, paste it, run the kernel,
// print input + output windows. dst prefill: 0xA5 (dst8) / 0x7FA5 (dst16);
// dstride = cols.
static void svtd_cfb_case(int dstsel, int bsize, int pri, int sec, int dir, int pd, int sd,
                          int coeff, int sub, int sixteenBit) {
    int rows, cols, r, c, i;
    svtd_block_dims(bsize, &rows, &cols);
    svtd_fill_cin(sixteenBit);
    memset(svtd_dst8, 0xA5, sizeof(svtd_dst8));
    for (i = 0; i < 64; ++i) svtd_dst16[i] = 0x7FA5;
    printf("cfb%s %d %d %d %d %d %d %d %d %d ", sixteenBit ? "" : "8", dstsel, bsize, pri, sec,
           dir, pd, sd, coeff, sub);
    if (sixteenBit) {
        svtd_print_cin_win();
        printf(" ");
        if (dstsel == 0)
            svt_cdef_filter_block_c(svtd_dst8, NULL, cols, &svtd_cin[16 * 144 + 16], pri, sec, dir,
                                    pd, sd, bsize, coeff, (uint8_t)sub);
        else
            svt_cdef_filter_block_c(NULL, svtd_dst16, cols, &svtd_cin[16 * 144 + 16], pri, sec, dir,
                                    pd, sd, bsize, coeff, (uint8_t)sub);
    } else {
        (void)dstsel;
        svtd_print_cin8_win();
        printf(" ");
        svt_cdef_filter_block_8bit_c(svtd_dst8, cols, &svtd_cin8[16 * 144 + 16], pri, sec, dir,
                                     pd, bsize, coeff, (uint8_t)sub);
    }
    for (r = 0; r < rows; ++r)
        for (c = 0; c < cols; ++c) {
            if (sixteenBit && dstsel == 1) printf("%04x", svtd_dst16[r * cols + c]);
            else printf("%02x", svtd_dst8[r * cols + c]);
        }
    printf("\n");
}

int main(void) {
    static const int kPixLimits[9] = {0, 1, 2, 3, 7, 15, 16, 31, 63};
    static const int kThresh[8] = {0, 1, 2, 3, 7, 63, 127, 255};
    int i, j, k;

    // ---- scc: signed_char_clamp (the filter4 clamp helper) ----
    {
        static const int ts[17] = {-2147483647 - 1, -1000000, -1000, -129, -128, -127, -2, -1, 0,
                                   1, 2, 127, 128, 129, 1000, 1000000, 2147483647};
        for (i = 0; i < 17; ++i) printf("scc %d %d\n", ts[i], (int)signed_char_clamp(ts[i]));
        for (i = 0; i < 8; ++i) {
            int t = svtd_int(-600, 600);
            printf("scc %d %d\n", t, (int)signed_char_clamp(t));
        }
    }

    // ---- m2: filter_mask2 ----
    {
        static const int cur[8][4] = {{100, 100, 100, 100}, {90, 100, 100, 110}, {200, 56, 200, 56},
                                      {56, 200, 56, 200}, {0, 255, 255, 0}, {255, 0, 0, 255},
                                      {128, 127, 127, 128}, {0, 1, 254, 255}};
        for (i = 0; i < 9; ++i) {
            for (j = 0; j < 32; ++j) {
                int p1, p0, q0, q1;
                if (j < 8) { p1 = cur[j][0]; p0 = cur[j][1]; q0 = cur[j][2]; q1 = cur[j][3]; }
                else { p1 = svtd_int(0, 255); p0 = svtd_int(0, 255); q0 = svtd_int(0, 255); q1 = svtd_int(0, 255); }
                printf("m2 %d %d %d %d %d %d %d\n", kPixLimits[i], kPixLimits[(i + j) % 9], p1, p0, q0, q1,
                       (int)filter_mask2((uint8_t)kPixLimits[i], (uint8_t)kPixLimits[(i + j) % 9],
                                         (uint8_t)p1, (uint8_t)p0, (uint8_t)q0, (uint8_t)q1));
            }
        }
    }

    // ---- m3: filter_mask ----
    {
        static const int cur[8][8] = {{100, 100, 100, 100, 100, 100, 100, 100},
                                      {90, 100, 100, 100, 100, 100, 100, 110},
                                      {200, 200, 200, 200, 56, 56, 56, 56},
                                      {56, 56, 56, 56, 200, 200, 200, 200},
                                      {0, 64, 128, 128, 128, 128, 192, 255},
                                      {255, 254, 0, 1, 254, 255, 0, 1},
                                      {128, 128, 128, 128, 129, 129, 129, 129},
                                      {56, 200, 56, 200, 56, 200, 56, 200}};
        for (i = 0; i < 9; ++i) {
            for (j = 0; j < 32; ++j) {
                int px[8];
                int t;
                for (t = 0; t < 8; ++t) px[t] = (j < 8) ? cur[j][t] : svtd_int(0, 255);
                printf("m3 %d %d", kPixLimits[i], kPixLimits[(i + j) % 9]);
                for (t = 0; t < 8; ++t) printf(" %d", px[t]);
                printf(" %d\n",
                       (int)filter_mask((uint8_t)kPixLimits[i], (uint8_t)kPixLimits[(i + j) % 9],
                                        (uint8_t)px[0], (uint8_t)px[1], (uint8_t)px[2], (uint8_t)px[3],
                                        (uint8_t)px[4], (uint8_t)px[5], (uint8_t)px[6], (uint8_t)px[7]));
            }
        }
    }

    // ---- m3c: filter_mask3_chroma ----
    {
        static const int cur[8][6] = {{100, 100, 100, 100, 100, 100},
                                      {90, 100, 100, 100, 100, 110},
                                      {200, 200, 56, 56, 56, 56},
                                      {56, 56, 200, 200, 200, 200},
                                      {0, 64, 128, 128, 192, 255},
                                      {255, 254, 0, 1, 254, 255},
                                      {128, 128, 128, 129, 129, 129},
                                      {56, 200, 56, 200, 56, 200}};
        for (i = 0; i < 9; ++i) {
            for (j = 0; j < 32; ++j) {
                int px[6];
                int t;
                for (t = 0; t < 6; ++t) px[t] = (j < 8) ? cur[j][t] : svtd_int(0, 255);
                printf("m3c %d %d", kPixLimits[i], kPixLimits[(i + j) % 9]);
                for (t = 0; t < 6; ++t) printf(" %d", px[t]);
                printf(" %d\n",
                       (int)filter_mask3_chroma((uint8_t)kPixLimits[i], (uint8_t)kPixLimits[(i + j) % 9],
                                                (uint8_t)px[0], (uint8_t)px[1], (uint8_t)px[2],
                                                (uint8_t)px[3], (uint8_t)px[4], (uint8_t)px[5]));
            }
        }
    }

    // ---- f3c: flat_mask3_chroma ----
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 32; ++j) {
            int p2 = svtd_int(0, 255), p1 = svtd_int(0, 255), p0 = svtd_int(0, 255);
            int q0 = svtd_int(0, 255), q1 = svtd_int(0, 255), q2 = svtd_int(0, 255);
            if (j == 0) { p2 = 100; p1 = 100; p0 = 100; q0 = 100; q1 = 100; q2 = 100; }
            if (j == 1) { p2 = 98; p1 = 100; p0 = 100; q0 = 100; q1 = 100; q2 = 102; }
            if (j == 2) { p2 = 40; p1 = 100; p0 = 100; q0 = 100; q1 = 100; q2 = 216; }
            printf("f3c %d %d %d %d %d %d %d %d\n", kThresh[i], p2, p1, p0, q0, q1, q2,
                   (int)flat_mask3_chroma((uint8_t)kThresh[i], (uint8_t)p2, (uint8_t)p1, (uint8_t)p0,
                                          (uint8_t)q0, (uint8_t)q1, (uint8_t)q2));
        }
    }

    // ---- f4m: flat_mask4 ----
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 32; ++j) {
            int px[8];
            int t;
            for (t = 0; t < 8; ++t) px[t] = svtd_int(0, 255);
            if (j == 0) for (t = 0; t < 8; ++t) px[t] = 100;
            if (j == 1) { px[0] = 98; px[7] = 102; for (t = 1; t < 7; ++t) px[t] = 100; }
            if (j == 2) { for (t = 0; t < 4; ++t) px[t] = 200; for (t = 4; t < 8; ++t) px[t] = 56; }
            printf("f4m %d", kThresh[i]);
            for (t = 0; t < 8; ++t) printf(" %d", px[t]);
            printf(" %d\n",
                   (int)flat_mask4((uint8_t)kThresh[i], (uint8_t)px[0], (uint8_t)px[1], (uint8_t)px[2],
                                   (uint8_t)px[3], (uint8_t)px[4], (uint8_t)px[5], (uint8_t)px[6],
                                   (uint8_t)px[7]));
        }
    }

    // ---- hev: hev_mask ----
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 24; ++j) {
            int p1 = svtd_int(0, 255), p0 = svtd_int(0, 255), q0 = svtd_int(0, 255), q1 = svtd_int(0, 255);
            if (j == 0) { p1 = 100; p0 = 100; q0 = 100; q1 = 100; }
            if (j == 1) { p1 = 90; p0 = 100; q0 = 100; q1 = 110; }
            if (j == 2) { p1 = 200; p0 = 56; q0 = 56; q1 = 200; }
            printf("hev %d %d %d %d %d %d\n", kThresh[i], p1, p0, q0, q1,
                   (int)hev_mask((uint8_t)kThresh[i], (uint8_t)p1, (uint8_t)p0, (uint8_t)q0, (uint8_t)q1));
        }
    }

    // ---- f4: the 4-tap core filter (in-place over 4 bytes) ----
    {
        static const int masks[7] = {-128, -64, -1, 0, 1, 63, 127};
        static const int thr[6] = {0, 1, 2, 63, 127, 255};
        static const int cur[12][4] = {{100, 100, 100, 100}, {90, 100, 100, 110}, {200, 56, 56, 200},
                                       {56, 200, 200, 56}, {0, 255, 255, 0}, {255, 0, 0, 255},
                                       {128, 127, 127, 128}, {0, 1, 254, 255}, {64, 192, 192, 64},
                                       {127, 128, 128, 127}, {10, 245, 12, 243}, {200, 200, 56, 56}};
        uint8_t px[4];
        for (i = 0; i < 7; ++i) {
            for (j = 0; j < 6; ++j) {
                for (k = 0; k < 12; ++k) {
                    int t;
                    for (t = 0; t < 4; ++t) px[t] = (uint8_t)cur[k][t];
                    printf("f4 %d %d", masks[i], thr[j]);
                    for (t = 0; t < 4; ++t) printf(" %d", px[t]);
                    printf(" ");
                    filter4((int8_t)masks[i], (uint8_t)thr[j], &px[0], &px[1], &px[2], &px[3]);
                    print_hex8(px, 4);
                    printf("\n");
                }
            }
        }
    }

    // ---- f6: the 5-tap flat core (6-byte window op2..oq2) ----
    {
        static const int masks[5] = {-128, -1, 0, 1, 127};
        static const int thr[3] = {0, 63, 255};
        static const int flats[3] = {0, -1, 1};
        static const int cur[8][6] = {{100, 100, 100, 100, 100, 100}, {200, 200, 56, 56, 56, 56},
                                      {90, 100, 100, 100, 100, 110}, {0, 64, 128, 128, 192, 255},
                                      {255, 254, 0, 1, 254, 255}, {128, 128, 128, 129, 129, 129},
                                      {56, 200, 56, 200, 56, 200}, {10, 245, 12, 243, 77, 199}};
        uint8_t px[6];
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 3; ++j) {
                for (k = 0; k < 3; ++k) {
                    int t, c;
                    for (c = 0; c < 8; ++c) {
                        for (t = 0; t < 6; ++t) px[t] = (uint8_t)cur[c][t];
                        printf("f6 %d %d %d", masks[i], thr[j], flats[k]);
                        for (t = 0; t < 6; ++t) printf(" %d", px[t]);
                        printf(" ");
                        filter6((int8_t)masks[i], (uint8_t)thr[j], (int8_t)flats[k], &px[0], &px[1],
                                &px[2], &px[3], &px[4], &px[5]);
                        print_hex8(px, 6);
                        printf("\n");
                    }
                }
            }
        }
    }

    // ---- f8: the 7-tap flat core (8-byte window op3..oq3) ----
    {
        static const int masks[5] = {-128, -1, 0, 1, 127};
        static const int thr[3] = {0, 63, 255};
        static const int flats[3] = {0, -1, 1};
        static const int cur[8][8] = {{100, 100, 100, 100, 100, 100, 100, 100},
                                      {200, 200, 200, 200, 56, 56, 56, 56},
                                      {90, 100, 100, 100, 100, 100, 100, 110},
                                      {0, 64, 128, 128, 128, 128, 192, 255},
                                      {255, 254, 0, 1, 254, 255, 0, 1},
                                      {128, 128, 128, 128, 129, 129, 129, 129},
                                      {56, 200, 56, 200, 56, 200, 56, 200},
                                      {10, 245, 12, 243, 77, 199, 5, 250}};
        uint8_t px[8];
        for (i = 0; i < 5; ++i) {
            for (j = 0; j < 3; ++j) {
                for (k = 0; k < 3; ++k) {
                    int t, c;
                    for (c = 0; c < 8; ++c) {
                        for (t = 0; t < 8; ++t) px[t] = (uint8_t)cur[c][t];
                        printf("f8 %d %d %d", masks[i], thr[j], flats[k]);
                        for (t = 0; t < 8; ++t) printf(" %d", px[t]);
                        printf(" ");
                        filter8((int8_t)masks[i], (uint8_t)thr[j], (int8_t)flats[k], &px[0], &px[1],
                                &px[2], &px[3], &px[4], &px[5], &px[6], &px[7]);
                        print_hex8(px, 8);
                        printf("\n");
                    }
                }
            }
        }
    }

    // ---- f14: the 13-tap flat core (14-byte window op6..oq6) ----
    {
        static const int masks[3] = {0, -1, -128};
        static const int thr[3] = {0, 63, 255};
        static const int cur[6][14] = {
            {100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100},
            {200, 200, 200, 200, 200, 200, 200, 56, 56, 56, 56, 56, 56, 56},
            {0, 18, 36, 54, 72, 90, 108, 126, 144, 162, 180, 198, 216, 234},
            {56, 200, 56, 200, 56, 200, 56, 200, 56, 200, 56, 200, 56, 200},
            {0, 1, 2, 3, 252, 253, 254, 255, 0, 1, 254, 255, 128, 127},
            {90, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 110}};
        uint8_t px[14];
        for (i = 0; i < 3; ++i) {
            for (j = 0; j < 3; ++j) {
                int f, f2;
                for (f = 0; f < 2; ++f) {
                    for (f2 = 0; f2 < 2; ++f2) {
                        int t, c;
                        for (c = 0; c < 6; ++c) {
                            for (t = 0; t < 14; ++t) px[t] = (uint8_t)cur[c][t];
                            printf("f14 %d %d %d %d", masks[i], thr[j], f ? -1 : 0, f2 ? -1 : 0);
                            for (t = 0; t < 14; ++t) printf(" %d", px[t]);
                            printf(" ");
                            filter14((int8_t)masks[i], (uint8_t)thr[j], (int8_t)(f ? -1 : 0),
                                     (int8_t)(f2 ? -1 : 0), &px[0], &px[1], &px[2], &px[3], &px[4],
                                     &px[5], &px[6], &px[7], &px[8], &px[9], &px[10], &px[11],
                                     &px[12], &px[13]);
                            print_hex8(px, 14);
                            printf("\n");
                        }
                    }
                }
            }
        }
    }

    // ---- lpf families: the entry points over the 32x32 drive buffer ----
    {
        static const uint8_t bl[6] = {0, 1, 2, 8, 30, 63};
        static const uint8_t lm[6] = {1, 1, 2, 16, 60, 63};
        static const uint8_t th[6] = {0, 0, 1, 2, 10, 63};
        int fam;
        for (fam = 0; fam < 8; ++fam) {
            int r0 = svtd_lpf[fam].r0, span = svtd_lpf[fam].span;
            int isVert = svtd_lpf[fam].isVert;
            for (i = 0; i < 6; ++i) {
                for (j = 0; j < 4; ++j) {
                    uint8_t* s = &svtd_buf[16 * 32 + 16];
                    printf("%s %d %d %d ", svtd_lpf[fam].tok, bl[i], lm[i], th[i]);
                    svtd_fill_buf(j, !isVert);
                    // INPUT WINDOW first (the replay pastes it), then run, then OUTPUT WINDOW.
                    if (isVert) svtd_print_win(16, 20, r0, r0 + span);
                    else svtd_print_win(r0, r0 + span, 16, 20);
                    if (fam == 0) svt_aom_lpf_horizontal_4_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 1) svt_aom_lpf_vertical_4_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 2) svt_aom_lpf_horizontal_6_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 3) svt_aom_lpf_vertical_6_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 4) svt_aom_lpf_horizontal_8_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 5) svt_aom_lpf_vertical_8_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else if (fam == 6) svt_aom_lpf_horizontal_14_c(s, 32, &bl[i], &lm[i], &th[i]);
                    else svt_aom_lpf_vertical_14_c(s, 32, &bl[i], &lm[i], &th[i]);
                    printf(" ");
                    if (isVert) svtd_print_win(16, 20, r0, r0 + span);
                    else svtd_print_win(r0, r0 + span, 16, 20);
                    printf("\n");
                }
            }
        }
    }

    // ---- usharp: svt_aom_update_sharpness ----
    {
        static const int sharp[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 64, -1};
        static LoopFilterInfoN lfi;
        int lvl, b;
        for (i = 0; i < 12; ++i) {
            memset(&lfi, 0xA5, sizeof(lfi));
            svt_aom_update_sharpness(&lfi, sharp[i]);
            printf("usharp %d ", sharp[i]);
            for (lvl = 0; lvl <= MAX_LOOP_FILTER; ++lvl) {
                for (b = 0; b < SIMD_WIDTH; ++b) printf("%02x", lfi.lfthr[lvl].mblim[b]);
                for (b = 0; b < SIMD_WIDTH; ++b) printf("%02x", lfi.lfthr[lvl].lim[b]);
            }
            printf("\n");
        }
    }

    // ---- csign / ccon / cadjs ----
    {
        static const int is[17] = {-2147483647 - 1, -1000000, -1000, -129, -128, -127, -2, -1, 0,
                                   1, 2, 127, 128, 129, 1000, 1000000, 2147483647};
        for (i = 0; i < 17; ++i) printf("csign %d %d\n", is[i], sign(is[i]));
        for (i = 0; i < 3; ++i) {
            int v = svtd_int(-1000000, 1000000);
            printf("csign %d %d\n", v, sign(v));
        }
    }
    {
        static const int diffs[32] = {0, 1, -1, 2, -2, 3, -3, 7, -7, 8, -8, 15, -15, 16, -16, 63,
                                      -63, 64, -64, 127, -127, 128, -128, 255, -255, 256, -256, 511,
                                      -511, 1000, -1000, 4095};
        static const int thr[10] = {0, 1, 2, 3, 7, 15, 63, 127, 255, 1000};
        static const int damp[4] = {0, 2, 4, 8};
        for (i = 0; i < 32; ++i) {
            for (j = 0; j < 10; ++j) {
                for (k = 0; k < 4; ++k) {
                    printf("ccon %d %d %d %d\n", diffs[i], thr[j], damp[k],
                           constrain(diffs[i], thr[j], damp[k]));
                }
            }
        }
        for (i = 0; i < 8; ++i) {
            int d = svtd_int(-20000, 20000);
            int t = thr[svtd_int(0, 9)];
            int dm = damp[svtd_int(0, 3)];
            printf("ccon %d %d %d %d\n", d, t, dm, constrain(d, t, dm));
        }
    }
    {
        static const int st[12] = {0, 1, 2, 3, 7, 8, 15, 16, 31, 63, 255, 1000};
        static const int vars[20] = {0, 1, 2, 63, 64, 65, 127, 128, 255, 256, 447, 448, 511, 512,
                                     1023, 1024, 4095, 4096, 65535, 1048576};
        for (i = 0; i < 12; ++i)
            for (j = 0; j < 20; ++j)
                printf("cadjs %d %d %d\n", st[i], vars[j], adjust_strength(st[i], vars[j]));
    }

    // ---- cfd: svt_aom_cdef_find_dir_c (16-bit SPEC kernel) ----
    for (i = 0; i < 16; ++i) {
        int var = 0;
        uint8_t dir;
        int co;
        svtd_finddir_img(i, svtd_img8x8);
        for (co = 0; co < 3; ++co) {
            printf("cfd 144 %d ", co);
            print_hex16(svtd_img8x8, 64);
            var = 0;
            dir = svt_aom_cdef_find_dir_c(svtd_cin_fill(svtd_img8x8, 144), 144, &var, co);
            printf(" %d %d\n", (int)dir, var);
        }
    }
    for (i = 0; i < 8; ++i) {
        int var = 0;
        uint8_t dir;
        svtd_finddir_img(i, svtd_img8x8);
        printf("cfd 8 0 ");
        print_hex16(svtd_img8x8, 64);
        dir = svt_aom_cdef_find_dir_c(svtd_cin_fill(svtd_img8x8, 8), 8, &var, 0);
        printf(" %d %d\n", (int)dir, var);
    }

    // ---- cfdd: svt_aom_cdef_find_dir_dual_c ----
    {
        static const int pr[10][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {8, 9},
                                      {10, 11}, {12, 13}, {14, 15}, {1, 8}, {5, 14}};
        for (i = 0; i < 10; ++i) {
            int var1 = 0, var2 = 0;
            uint8_t o1 = 0, o2 = 0;
            svtd_finddir_img(pr[i][0], svtd_img8x8);
            svtd_finddir_img(pr[i][1], svtd_img8x8b);
            printf("cfdd 144 0 ");
            print_hex16(svtd_img8x8, 64);
            printf(" ");
            print_hex16(svtd_img8x8b, 64);
            svt_aom_cdef_find_dir_dual_c(svtd_cin_fill(svtd_img8x8, 144), svtd_cin_fill_b(svtd_img8x8b, 144),
                                         144, &var1, &var2, 0, &o1, &o2);
            printf(" %d %d %d %d\n", (int)o1, var1, (int)o2, var2);
        }
    }

    // ---- cfdl: cdef_find_dir (the 16-bit list walker) ----
    {
        static const int counts[4] = {2, 3, 4, 5};
        int ci;
        for (ci = 0; ci < 4; ++ci) {
            for (k = 0; k < 2; ++k) {
                int var[16][16];
                uint8_t dir[16][16];
                CdefList dlist[16];
                int count = counts[ci];
                int bi;
                memset(var, 0, sizeof(var));
                memset(dir, 0, sizeof(dir));
                svtd_finddir_img(8 + k, svtd_img8x8);
                svtd_finddir_img(10 + k, svtd_img8x8b);
                printf("cfdl %d 0 ", count);
                print_hex16(svtd_img8x8, 64);
                printf(" ");
                print_hex16(svtd_img8x8b, 64);
                printf(" ");
                svtd_cin_fill_list(svtd_img8x8, svtd_img8x8b, dlist, count);
                for (bi = 0; bi < count; ++bi) printf("%d %d ", dlist[bi].by, dlist[bi].bx);
                cdef_find_dir(svtd_cin, dlist, var, count, 0, dir);
                for (bi = 0; bi < count; ++bi)
                    printf("%d %d ", (int)dir[dlist[bi].by][dlist[bi].bx], var[dlist[bi].by][dlist[bi].bx]);
                printf("\n");
            }
        }
    }

    // ---- cfb: svt_cdef_filter_block_c (the 16-bit SPEC filter kernel) ----
    {
        static const int pris[4] = {0, 63, 4095, 8192};
        static const int secs[4] = {0, 2, 8, 32};
        for (k = 0; k < 128; ++k) {
            int di;
            int bsize = k % 4;
            int dir = (k / 4) % 8;
            int pri = pris[(k / 32) % 4];
            int sec = secs[(k / 7) % 4];
            int pd = 4 + ((k / 11) % 5);
            int sd = 4 + ((k / 13) % 5);
            int coeff = (k / 17) % 3;
            int sub = 1 + ((k / 5) % 2);
            int dstsel = (k / 9) % 2;
            for (di = 0; di < 144; ++di) svtd_win[di] = (uint16_t)svtd_int(0, 1023);
            svtd_cfb_case(dstsel, bsize, pri, sec, dir, pd, sd, coeff, sub, 1);
        }
        // 16 sentinel cases: 0x7F7F pixels at tap positions (row 15 = the
        // row above the block, col 14 = left of it, plus the window
        // corners). The dstsel==1 path prints the 16-bit dst.
        for (k = 0; k < 16; ++k) {
            int r, c;
            int bsize = k % 4;
            int dir = (k / 4) % 8;
            int pri = (k % 2) ? 63 : 4095;
            int sec = 2;
            int pd = 5, sd = 5, coeff = 0, sub = 1 + (k % 2);
            int dstsel = (k / 8) % 2;
            for (r = 0; r < 12; ++r)
                for (c = 0; c < 12; ++c) svtd_win[r * 12 + c] = (uint16_t)svtd_int(0, 1023);
            svtd_win[0] = 0x7F7F;
            svtd_win[11] = 0x7F7F;
            svtd_win[132] = 0x7F7F;
            svtd_win[143] = 0x7F7F;
            for (c = 1; c < 11; ++c) svtd_win[12 + c] = 0x7F7F;       // row 15 (above block)
            for (r = 1; r < 11; ++r) svtd_win[r * 12 + 1] = 0x7F7F;   // col 15 (left of block)
            svtd_cfb_case(dstsel, bsize, pri, sec, dir, pd, sd, coeff, sub, 1);
        }
    }

    // ---- cfb8: svt_cdef_filter_block_8bit_c (interior 8-bit twin) ----
    {
        static const int pris[4] = {0, 63, 4095, 8192};
        static const int secs[4] = {0, 2, 8, 32};
        for (k = 0; k < 96; ++k) {
            int di;
            int bsize = k % 4;
            int dir = (k / 4) % 8;
            int pri = pris[(k / 6) % 4];
            int sec = secs[(k / 13) % 4];
            int damp = 4 + ((k / 11) % 5);
            int coeff = (k / 17) % 3;
            int sub = 1 + ((k / 5) % 2);
            for (di = 0; di < 144; ++di) svtd_win8[di] = (uint8_t)svtd_int(0, 255);
            svtd_cfb_case(0, bsize, pri, sec, dir, damp, 0, coeff, sub, 0);
        }
    }

    // ---- cfd8: svt_aom_cdef_find_dir_8bit_c ----
    {
        static uint8_t img8[64];
        for (i = 0; i < 12; ++i) {
            int var = 0;
            uint8_t dir;
            svtd_finddir_img8(i, img8);
            printf("cfd8 144 0 ");
            print_hex8(img8, 64);
            dir = svt_aom_cdef_find_dir_8bit_c(svtd_cin8_fill(img8, 144), 144, &var, 0);
            printf(" %d %d\n", (int)dir, var);
        }
        for (i = 0; i < 4; ++i) {
            int var = 0;
            uint8_t dir;
            svtd_finddir_img8(i, img8);
            printf("cfd8 8 0 ");
            print_hex8(img8, 64);
            dir = svt_aom_cdef_find_dir_8bit_c(svtd_cin8_fill(img8, 8), 8, &var, 0);
            printf(" %d %d\n", (int)dir, var);
        }
    }

    // ---- cfdd8: svt_aom_cdef_find_dir_dual_8bit_c ----
    {
        static uint8_t imga8[64], imgb8[64];
        static const int pr[6][2] = {{0, 1}, {2, 3}, {4, 5}, {7, 8}, {9, 10}, {3, 11}};
        for (i = 0; i < 6; ++i) {
            int var1 = 0, var2 = 0;
            uint8_t o1 = 0, o2 = 0;
            svtd_finddir_img8(pr[i][0], imga8);
            svtd_finddir_img8(pr[i][1], imgb8);
            printf("cfdd8 144 0 ");
            print_hex8(imga8, 64);
            printf(" ");
            print_hex8(imgb8, 64);
            svt_aom_cdef_find_dir_dual_8bit_c(svtd_cin8_fill(imga8, 144), svtd_cin8_fill_b(imgb8, 144),
                                              144, &var1, &var2, 0, &o1, &o2);
            printf(" %d %d %d %d\n", (int)o1, var1, (int)o2, var2);
        }
    }

    // ---- cfd8l: cdef_find_dir_8bit (the 8-bit list walker) ----
    {
        static const int counts[3] = {2, 3, 4};
        static uint8_t imga8[64], imgb8[64];
        int ci;
        for (ci = 0; ci < 3; ++ci) {
            for (k = 0; k < 2; ++k) {
                int var[16][16];
                uint8_t dir[16][16];
                CdefList dlist[16];
                int count = counts[ci];
                int bi;
                memset(var, 0, sizeof(var));
                memset(dir, 0, sizeof(dir));
                svtd_finddir_img8(8 + k, imga8);
                svtd_finddir_img8(10 + k, imgb8);
                printf("cfd8l %d 0 ", count);
                print_hex8(imga8, 64);
                printf(" ");
                print_hex8(imgb8, 64);
                printf(" ");
                svtd_cin8_fill_list(imga8, imgb8, dlist, count);
                for (bi = 0; bi < count; ++bi) printf("%d %d ", dlist[bi].by, dlist[bi].bx);
                cdef_find_dir_8bit(svtd_cin8, dlist, var, count, 0, dir);
                for (bi = 0; bi < count; ++bi)
                    printf("%d %d ", (int)dir[dlist[bi].by][dlist[bi].bx], var[dlist[bi].by][dlist[bi].bx]);
                printf("\n");
            }
        }
    }

    // ---- ctof: cdef_tap_off_frame ----
    {
        static const int rc[6] = {-3, 0, 4, 7, 8, 11};
        static const int dims[3][2] = {{4, 4}, {8, 8}, {4, 8}};
        static const int flags[10][4] = {{0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0},
                                         {0, 0, 0, 1}, {1, 1, 0, 0}, {0, 0, 1, 1}, {1, 1, 1, 1},
                                         {1, 0, 0, 1}, {0, 1, 1, 0}};
        int a, b, d, e;
        for (a = 0; a < 6; ++a) {
            for (b = 0; b < 6; ++b) {
                for (d = 0; d < 3; ++d) {
                    for (e = 0; e < 10; ++e) {
                        // Flags are printed and passed in the function's own
                        // arg order: (top, bottom, left, right).
                        printf("ctof %d %d %d %d %d %d %d %d %d\n", rc[a], rc[b], dims[d][0],
                               dims[d][1], flags[e][0], flags[e][1], flags[e][2], flags[e][3],
                               cdef_tap_off_frame(rc[a], rc[b], dims[d][0], dims[d][1], flags[e][0],
                                                  flags[e][1], flags[e][2], flags[e][3]));
                    }
                }
            }
        }
    }

    // ---- cfbb: svt_cdef_filter_block_8bit_bounded_c (frame-edge kernel) ----
    {
        static const int flags[10][4] = {{0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0},
                                         {0, 0, 0, 1}, {1, 1, 0, 0}, {0, 0, 1, 1}, {1, 1, 1, 1},
                                         {1, 0, 0, 1}, {0, 1, 1, 0}};
        static const int pris[3] = {0, 63, 4095};
        int f, v;
        for (f = 0; f < 10; ++f) {
            for (v = 0; v < 6; ++v) {
                int di, r, c;
                int rows, cols;
                int bsize = v % 4;
                int dir = (v / 2) % 8;
                int pri = pris[v % 3];
                int sec = 2 + (v % 3);
                int damp = 4 + (v % 5);
                int coeff = v % 2;
                int sub = 1 + (v % 2);
                svtd_block_dims(bsize, &rows, &cols);
                for (di = 0; di < 144; ++di) svtd_win8[di] = (uint8_t)svtd_int(0, 255);
                if (v == 5) for (di = 0; di < 144; ++di) svtd_win8[di] = 100;
                svtd_fill_cin(0);
                memset(svtd_dst8, 0xA5, sizeof(svtd_dst8));
                // Flags are printed and passed in the kernel's own arg
                // order: (top, left, bottom, right).
                printf("cfbb %d %d %d %d %d %d %d %d %d %d %d ", bsize, pri, sec, dir, damp, coeff,
                       sub, flags[f][0], flags[f][1], flags[f][2], flags[f][3]);
                svtd_print_cin8_win();
                printf(" ");
                svt_cdef_filter_block_8bit_bounded_c(svtd_dst8, cols, &svtd_cin8[16 * 144 + 16],
                                                     pri, sec, dir, damp, bsize, coeff, (uint8_t)sub,
                                                     flags[f][0], flags[f][1], flags[f][2], flags[f][3]);
                for (r = 0; r < rows; ++r)
                    for (c = 0; c < cols; ++c) printf("%02x", svtd_dst8[r * cols + c]);
                printf("\n");
            }
        }
    }

    return 0;
}
