#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "EbSvtAv1.h"
#include "pic_buffer_desc.h"

extern void svt_av1_add_film_grain(EbPictureBufferDesc* src, EbPictureBufferDesc* dst, AomFilmGrain* film_grain_ptr);

static uint32_t checksum(const uint8_t* p, int n) {
    uint32_t c = 2166136261u;
    for (int i = 0; i < n; ++i) c = (c * 16777619u) ^ p[i];
    return c;
}

int main(void) {
    uint8_t sy[64 * 64], su[32 * 32], sv[32 * 32];
    uint8_t dy[64 * 64], du[32 * 32], dv[32 * 32];
    for (int i = 0; i < 64 * 64; ++i) sy[i] = (uint8_t)((i * 37 + 11) % 256);
    for (int i = 0; i < 32 * 32; ++i) { su[i] = (uint8_t)((i * 17 + 3) % 256); sv[i] = (uint8_t)((i * 29 + 7) % 256); }
    EbPictureBufferDesc src, dst;
    memset(&src, 0, sizeof(src));
    memset(&dst, 0, sizeof(dst));
    src.y_buffer = sy; src.u_buffer = su; src.v_buffer = sv;
    src.y_stride = 64; src.u_stride = 32; src.v_stride = 32;
    src.width = 64; src.height = 64; src.max_width = 64; src.max_height = 64;
    src.bit_depth = EB_EIGHT_BIT;
    dst.y_buffer = dy; dst.u_buffer = du; dst.v_buffer = dv;
    dst.y_stride = 64; dst.u_stride = 32; dst.v_stride = 32;
    dst.width = 64; dst.height = 64; dst.max_width = 64; dst.max_height = 64;
    dst.bit_depth = EB_EIGHT_BIT;
    memset(dy, 0xCD, sizeof(dy)); memset(du, 0xCD, sizeof(du)); memset(dv, 0xCD, sizeof(dv));
    AomFilmGrain p;
    memset(&p, 0, sizeof(p));
    p.apply_grain = 1;
    p.bit_depth = 8;
    p.grain_scale_shift = 1;
    p.ar_coeff_lag = 2;
    p.ar_coeff_shift = 7;
    p.scaling_shift = 9;
    p.num_y_points = 5;
    p.num_cb_points = 3;
    p.num_cr_points = 3;
    p.overlap_flag = 1;
    p.chroma_scaling_from_luma = 0;
    p.random_seed = 0xABCD;
    const int32_t yPts[5][2] = {{0, 4}, {64, 72}, {128, 130}, {192, 190}, {255, 252}};
    const int32_t cbPts[3][2] = {{0, 20}, {128, 130}, {255, 240}};
    const int32_t crPts[3][2] = {{0, 15}, {128, 125}, {255, 250}};
    for (int i = 0; i < 5; ++i) { p.scaling_points_y[i][0] = yPts[i][0]; p.scaling_points_y[i][1] = yPts[i][1]; }
    for (int i = 0; i < 3; ++i) { p.scaling_points_cb[i][0] = cbPts[i][0]; p.scaling_points_cb[i][1] = cbPts[i][1]; p.scaling_points_cr[i][0] = crPts[i][0]; p.scaling_points_cr[i][1] = crPts[i][1]; }
    for (int i = 0; i < 12; ++i) { p.ar_coeffs_y[i] = (i % 3) - 1; p.ar_coeffs_cb[i] = (i % 4) - 1; p.ar_coeffs_cr[i] = (i % 5) - 1; }
    p.ar_coeffs_cb[12] = 12;
    p.ar_coeffs_cr[12] = 10;
    svt_av1_add_film_grain(&src, &dst, &p);
    printf("grainwrap %u %u %u\n", checksum(dy, 64 * 64), checksum(du, 32 * 32), checksum(dv, 32 * 32));
    return 0;
}
