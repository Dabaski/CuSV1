#include <algorithm>

#include "restoration_pick.h"

#include <cassert>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <cstring>
#include <cstring>

#include "convolve.h"

namespace l10_filters {

namespace restoration_pick {

// definitions.h:457: ROUND_POWER_OF_TWO on a possibly negative value
// (arithmetic shift; file-local, the restoration.cpp twin is in its own
// anonymous namespace).
std::int32_t roundPowerOfTwoI32(std::int32_t value, std::int32_t n) {
    return (value + (((1 << n) >> 1))) >> n;
}

// wrap_index (restoration_pick.c:745-:750). 1:1.
std::int32_t wrapIndex(std::int32_t i, std::int32_t wiener_win) {
    const std::int32_t wiener_halfwin1 = (wiener_win >> 1) + 1;
    return (i >= wiener_halfwin1 ? wiener_win - 1 - i : i);
}

// find_average (restoration_pick.h:21-:31). 1:1.
std::uint8_t findAverage(const std::uint8_t* src, std::int32_t h_start, std::int32_t h_end, std::int32_t v_start,
    std::int32_t v_end, std::int32_t stride) {
    std::uint64_t sum = 0;
    for (std::int32_t i = v_start; i < v_end; i++) {
        for (std::int32_t j = h_start; j < h_end; j++) {
            sum += src[i * stride + j];
        }
    }
    std::uint64_t avg = sum / ((std::uint64_t)(v_end - v_start) * (std::uint64_t)(h_end - h_start));
    return (std::uint8_t)avg;
}

// find_average_highbd (restoration_pick.h:33-:43). 1:1.
std::uint16_t findAverageHighbd(const std::uint16_t* src, std::int32_t h_start, std::int32_t h_end,
    std::int32_t v_start, std::int32_t v_end, std::int32_t stride) {
    std::uint64_t sum = 0;
    for (std::int32_t i = v_start; i < v_end; i++) {
        for (std::int32_t j = h_start; j < h_end; j++) {
            sum += src[i * stride + j];
        }
    }
    std::uint64_t avg = sum / ((std::uint64_t)(v_end - v_start) * (std::uint64_t)(h_end - h_start));
    return (std::uint16_t)avg;
}

// svt_av1_compute_stats_c (restoration_pick.c:652-:690). 1:1: the avg comes
// from the DGD window (find_average), y gathers the dgd window around
// (i, j) with the column offset k in the OUTER loop (slot
// (k+halfwin)*win + (l+halfwin)), M gets y[k]*x, H the upper triangle of
// y[k]*y[l], and H is mirrored after the walk.
void computeStats(std::int32_t wiener_win, const std::uint8_t* dgd, const std::uint8_t* src, std::int32_t h_start,
    std::int32_t h_end, std::int32_t v_start, std::int32_t v_end, std::int32_t dgd_stride, std::int32_t src_stride,
    std::int64_t* M, std::int64_t* H) {
    std::int32_t i, j, k, l;
    std::int16_t y[wienerWin2] = {0};
    const std::int32_t wiener_win2    = wiener_win * wiener_win;
    const std::int32_t wiener_halfwin = (wiener_win >> 1);
    std::uint8_t avg = findAverage(dgd, h_start, h_end, v_start, v_end, dgd_stride);

    std::memset(M, 0, sizeof(*M) * wiener_win2);
    std::memset(H, 0, sizeof(*H) * wiener_win2 * wiener_win2);
    for (i = v_start; i < v_end; i++) {
        for (j = h_start; j < h_end; j++) {
            const std::int16_t x = (std::int16_t)src[i * src_stride + j] - (std::int16_t)avg;
            std::int32_t idx = 0;
            for (k = -wiener_halfwin; k <= wiener_halfwin; k++) {
                for (l = -wiener_halfwin; l <= wiener_halfwin; l++) {
                    y[idx] = (std::int16_t)dgd[(i + l) * dgd_stride + (j + k)] - (std::int16_t)avg;
                    idx++;
                }
            }
            for (k = 0; k < wiener_win2; ++k) {
                M[k] += (std::int32_t)y[k] * x;
                for (l = k; l < wiener_win2; ++l) {
                    // H is a symmetric matrix, so we only need to fill out the upper
                    // triangle here. We can copy it down to the lower triangle outside
                    // the (i, j) loops.
                    H[k * wiener_win2 + l] += (std::int32_t)y[k] * y[l];
                }
            }
        }
    }
    for (k = 0; k < wiener_win2; ++k) {
        for (l = k + 1; l < wiener_win2; ++l) {
            H[l * wiener_win2 + k] = H[k * wiener_win2 + l];
        }
    }
}

// svt_av1_compute_stats_highbd_c (restoration_pick.c:692-:743). 1:1 with
// the CONVERT_TO_SHORTPTR reads folded to a reinterpret (the uint16 planes
// are aliased through the uint8 params, MC1 sseHighbd precedent) and the
// EbBitDepth parameter folded to its integer values (named deviations).
// The divider (16 at EB_TWELVE_BIT, 4 at EB_TEN_BIT, else 1) is applied to
// M and the H upper triangle after the walk, and H is mirrored from the
// DIVIDED upper triangle.
void computeStatsHighbd(std::int32_t wiener_win, const std::uint8_t* dgd8, const std::uint8_t* src8,
    std::int32_t h_start, std::int32_t h_end, std::int32_t v_start, std::int32_t v_end, std::int32_t dgd_stride,
    std::int32_t src_stride, std::int64_t* M, std::int64_t* H, std::int32_t bit_depth) {
    std::int32_t i, j, k, l;
    std::int32_t y[wienerWin2] = {0};
    const std::int32_t wiener_win2    = wiener_win * wiener_win;
    const std::int32_t wiener_halfwin = (wiener_win >> 1);
    const std::uint16_t* src = reinterpret_cast<const std::uint16_t*>(src8);
    const std::uint16_t* dgd = reinterpret_cast<const std::uint16_t*>(dgd8);
    std::uint16_t avg = findAverageHighbd(dgd, h_start, h_end, v_start, v_end, dgd_stride);

    std::uint8_t bit_depth_divider = 1;
    if (bit_depth == 12) {
        bit_depth_divider = 16;
    } else if (bit_depth == 10) {
        bit_depth_divider = 4;
    }

    std::memset(M, 0, sizeof(*M) * wiener_win2);
    std::memset(H, 0, sizeof(*H) * wiener_win2 * wiener_win2);
    for (i = v_start; i < v_end; i++) {
        for (j = h_start; j < h_end; j++) {
            const std::int32_t x = (std::int32_t)src[i * src_stride + j] - (std::int32_t)avg;
            std::int32_t idx = 0;
            for (k = -wiener_halfwin; k <= wiener_halfwin; k++) {
                for (l = -wiener_halfwin; l <= wiener_halfwin; l++) {
                    y[idx] = (std::int32_t)dgd[(i + l) * dgd_stride + (j + k)] - (std::int32_t)avg;
                    idx++;
                }
            }
            for (k = 0; k < wiener_win2; ++k) {
                M[k] += (std::int64_t)y[k] * x;
                for (l = k; l < wiener_win2; ++l) {
                    // H is a symmetric matrix, so we only need to fill out the upper
                    // triangle here. We can copy it down to the lower triangle outside
                    // the (i, j) loops.
                    H[k * wiener_win2 + l] += (std::int64_t)y[k] * y[l];
                }
            }
        }
    }
    for (k = 0; k < wiener_win2; ++k) {
        M[k] /= bit_depth_divider;
        H[k * wiener_win2 + k] /= bit_depth_divider;
        for (l = k + 1; l < wiener_win2; ++l) {
            H[k * wiener_win2 + l] /= bit_depth_divider;
            H[l * wiener_win2 + k] = H[k * wiener_win2 + l];
        }
    }
}

// svt_av1_lowbd_pixel_proj_error_c (restoration_pick.c:161-:226). 1:1: the
// four-branch chain keyed on params->r[0]/r[1]; per pixel
// u = dat << SGRPROJ_RST_BITS, v = u << SGRPROJ_PRJ_BITS plus the xq-weighted
// filter deviations, e = ROUND_POWER_OF_TWO(v, RST + PRJ) - src, err += e*e.
std::int64_t lowbdPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, const std::int32_t* xq,
    const restoration::SgrParamsType* params) {
    std::int32_t i, j;
    const std::uint8_t* src = src8;
    const std::uint8_t* dat = dat8;
    std::int64_t err = 0;
    if (params->r[0] > 0 && params->r[1] > 0) {
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t u = (std::int32_t)(dat[j] << restoration::sgrprojRstBits);
                std::int32_t v = u << restoration::sgrprojPrjBits;
                v += xq[0] * (flt0[j] - u) + xq[1] * (flt1[j] - u);
                const std::int32_t e = roundPowerOfTwoI32(v,
                                             restoration::sgrprojRstBits + restoration::sgrprojPrjBits) -
                    src[j];
                err += e * e;
            }
            dat += dat_stride;
            src += src_stride;
            flt0 += flt0_stride;
            flt1 += flt1_stride;
        }
    } else if (params->r[0] > 0) {
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t u = (std::int32_t)(dat[j] << restoration::sgrprojRstBits);
                std::int32_t v = u << restoration::sgrprojPrjBits;
                v += xq[0] * (flt0[j] - u);
                const std::int32_t e = roundPowerOfTwoI32(v,
                                             restoration::sgrprojRstBits + restoration::sgrprojPrjBits) -
                    src[j];
                err += e * e;
            }
            dat += dat_stride;
            src += src_stride;
            flt0 += flt0_stride;
        }
    } else if (params->r[1] > 0) {
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t u = (std::int32_t)(dat[j] << restoration::sgrprojRstBits);
                std::int32_t v = u << restoration::sgrprojPrjBits;
                v += xq[1] * (flt1[j] - u);
                const std::int32_t e = roundPowerOfTwoI32(v,
                                             restoration::sgrprojRstBits + restoration::sgrprojPrjBits) -
                    src[j];
                err += e * e;
            }
            dat += dat_stride;
            src += src_stride;
            flt1 += flt1_stride;
        }
    } else {
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t e = (std::int32_t)(dat[j]) - src[j];
                err += e * e;
            }
            dat += dat_stride;
            src += src_stride;
        }
    }

    return err;
}

// svt_av1_highbd_pixel_proj_error_c (restoration_pick.c:228-:299). 1:1
// with the CONVERT_TO_SHORTPTR reads folded to reinterprets (uint16 planes
// aliased through the uint8 params, named deviation). Truncating-shift
// form: v starts at 1 << (RST + PRJ - 1), e = (v >> (RST + PRJ)) + d - s.
std::int64_t highbdPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, const std::int32_t* xq,
    const restoration::SgrParamsType* params) {
    const std::uint16_t* src = reinterpret_cast<const std::uint16_t*>(src8);
    const std::uint16_t* dat = reinterpret_cast<const std::uint16_t*>(dat8);
    std::int32_t i, j;
    std::int64_t err = 0;
    const std::int32_t half = 1 << (restoration::sgrprojRstBits + restoration::sgrprojPrjBits - 1);
    if (params->r[0] > 0 && params->r[1] > 0) {
        std::int32_t xq0 = xq[0];
        std::int32_t xq1 = xq[1];
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t d = dat[j];
                const std::int32_t s = src[j];
                const std::int32_t u = (std::int32_t)(d << restoration::sgrprojRstBits);
                std::int32_t v0 = flt0[j] - u;
                std::int32_t v1 = flt1[j] - u;
                std::int32_t v = half;
                v += xq0 * v0;
                v += xq1 * v1;
                const std::int32_t e = (v >> (restoration::sgrprojRstBits + restoration::sgrprojPrjBits)) + d - s;
                err += e * e;
            }
            dat += dat_stride;
            flt0 += flt0_stride;
            flt1 += flt1_stride;
            src += src_stride;
        }
    } else if (params->r[0] > 0 || params->r[1] > 0) {
        std::int32_t exq;
        std::int32_t* flt;
        std::int32_t flt_stride;
        if (params->r[0] > 0) {
            exq = xq[0];
            flt = flt0;
            flt_stride = flt0_stride;
        } else {
            exq = xq[1];
            flt = flt1;
            flt_stride = flt1_stride;
        }
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t d = dat[j];
                const std::int32_t s = src[j];
                const std::int32_t u = (std::int32_t)(d << restoration::sgrprojRstBits);
                std::int32_t v = half;
                v += exq * (flt[j] - u);
                const std::int32_t e = (v >> (restoration::sgrprojRstBits + restoration::sgrprojPrjBits)) + d - s;
                err += e * e;
            }
            dat += dat_stride;
            flt += flt_stride;
            src += src_stride;
        }
    } else {
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const std::int32_t d = dat[j];
                const std::int32_t s = src[j];
                const std::int32_t e = d - s;
                err += e * e;
            }
            dat += dat_stride;
            src += src_stride;
        }
    }
    return err;
}

// get_pixel_proj_error (restoration_pick.c:301-:322). The pinned reference's
// normal build has CONFIG_ENABLE_HIGH_BIT_DEPTH=1, so highbd selects
// highbdPixelProjError on the real uint16 planes.
std::int64_t getPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth,
    std::int32_t* flt0, std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, std::int32_t* xqd,
    const restoration::SgrParamsType* params) {
    std::int32_t xq[2];
    restoration::decodeXq(xqd, xq, params);
    if (use_highbitdepth) {
        return highbdPixelProjError(src8, width, height, src_stride, dat8, dat_stride, flt0,
            flt0_stride, flt1, flt1_stride, xq, params);
    }
    return lowbdPixelProjError(
        src8, width, height, src_stride, dat8, dat_stride, flt0, flt0_stride, flt1, flt1_stride, xq, params);
}

// encode_xq (restoration_pick.c:512-:524). 1:1; clamp is the CLIP macro
// shape (restoration.h:31).
void encodeXq(std::int32_t* xq, std::int32_t* xqd, const restoration::SgrParamsType* params) {
    const auto clip = [](std::int32_t v, std::int32_t lo, std::int32_t hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    };
    if (params->r[0] == 0) {
        xqd[0] = 0;
        xqd[1] = clip((1 << restoration::sgrprojPrjBits) - xq[1], sgrprojPrjMin1, sgrprojPrjMax1);
    } else if (params->r[1] == 0) {
        xqd[0] = clip(xq[0], sgrprojPrjMin0, sgrprojPrjMax0);
        xqd[1] = clip((1 << restoration::sgrprojPrjBits) - xqd[0], sgrprojPrjMin1, sgrprojPrjMax1);
    } else {
        xqd[0] = clip(xq[0], sgrprojPrjMin0, sgrprojPrjMax0);
        xqd[1] = clip((1 << restoration::sgrprojPrjBits) - xqd[0] - xq[1], sgrprojPrjMin1, sgrprojPrjMax1);
    }
}

// linsolve_wiener (restoration_pick.c:752-:796). 1:1: partial pivoting by
// llabs, the lossy forward elimination (c / 256 * A / cd * 256 truncation
// chain), back-substitution at WIENER_TAP_SCALE_FACTOR.
std::int32_t linsolveWiener(std::int32_t n, std::int64_t* A, std::int32_t stride, std::int64_t* b, std::int32_t* x) {
    for (std::int32_t k = 0; k < n - 1; k++) {
        // Partial pivoting: bring the row with the largest pivot to the top
        for (std::int32_t i = n - 1; i > k; i--) {
            // If row i has a better (bigger) pivot than row (i-1), swap them
            if (std::llabs(A[(i - 1) * stride + k]) < std::llabs(A[i * stride + k])) {
                for (std::int32_t j = 0; j < n; j++) {
                    const std::int64_t c = A[i * stride + j];
                    A[i * stride + j] = A[(i - 1) * stride + j];
                    A[(i - 1) * stride + j] = c;
                }
                const std::int64_t c = b[i];
                b[i] = b[i - 1];
                b[i - 1] = c;
            }
        }
        // Forward elimination (convert A to row-echelon form)
        for (std::int32_t i = k; i < n - 1; i++) {
            if (A[k * stride + k] == 0) {
                return 0;
            }
            const std::int64_t c = A[(i + 1) * stride + k];
            const std::int64_t cd = A[k * stride + k];
            for (std::int32_t j = 0; j < n; j++) {
                A[(i + 1) * stride + j] -= c / 256 * A[k * stride + j] / cd * 256;
            }
            b[i + 1] -= c * b[k] / cd;
        }
    }
    // Back-substitution
    for (std::int32_t i = n - 1; i >= 0; i--) {
        if (A[i * stride + i] == 0) {
            return 0;
        }
        std::int64_t c = 0;
        for (std::int32_t j = i + 1; j <= n - 1; j++) {
            c += A[i * stride + j] * x[j] / wienerTapScaleFactor;
        }
        // Store filter taps x in scaled form.
        x[i] = (std::int32_t)(wienerTapScaleFactor * (b[i] - c) / A[i * stride + i]);
    }

    return 1;
}

// finer_search_pixel_proj_error (restoration_pick.c:324-:420). 1:1 in the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 shape (use_highbitdepth UNUSED).
std::int64_t finerSearchPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth,
    std::int32_t* flt0, std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride,
    std::int32_t start_step, std::int32_t* xqd, std::int8_t do_refine, const restoration::SgrParamsType* params) {
    std::int64_t err = getPixelProjError(src8,
        width,
        height,
        src_stride,
        dat8,
        dat_stride,
        use_highbitdepth,
        flt0,
        flt0_stride,
        flt1,
        flt1_stride,
        xqd,
        params);
    if (!do_refine) {
        return err;
    }

    std::int64_t err2;
    const std::int32_t tap_min[] = {sgrprojPrjMin0, sgrprojPrjMin1};
    const std::int32_t tap_max[] = {sgrprojPrjMax0, sgrprojPrjMax1};
    for (std::int32_t s = start_step; s >= 1; s >>= 1) {
        for (std::int32_t p = 0; p < 2; ++p) {
            if ((params->r[0] == 0 && p == 0) || (params->r[1] == 0 && p == 1)) {
                continue;
            }
            std::int32_t skip = 0;
            do {
                if (xqd[p] - s >= tap_min[p]) {
                    xqd[p] -= s;
                    err2 = getPixelProjError(src8,
                        width,
                        height,
                        src_stride,
                        dat8,
                        dat_stride,
                        use_highbitdepth,
                        flt0,
                        flt0_stride,
                        flt1,
                        flt1_stride,
                        xqd,
                        params);
                    if (err2 > err) {
                        xqd[p] += s;
                    } else {
                        err = err2;
                        skip = 1;
                        // At the highest step size continue moving in the same direction
                        if (s == start_step) {
                            continue;
                        }
                    }
                }
                break;
            } while (1);
            if (skip) {
                break;
            }
            do {
                if (xqd[p] + s <= tap_max[p]) {
                    xqd[p] += s;
                    err2 = getPixelProjError(src8,
                        width,
                        height,
                        src_stride,
                        dat8,
                        dat_stride,
                        use_highbitdepth,
                        flt0,
                        flt0_stride,
                        flt1,
                        flt1_stride,
                        xqd,
                        params);
                    if (err2 > err) {
                        xqd[p] -= s;
                    } else {
                        err = err2;
                        // At the highest step size continue moving in the same direction
                        if (s == start_step) {
                            continue;
                        }
                    }
                }
                break;
            } while (1);
        }
    }

    return err;
}

// svt_get_proj_subspace_c (restoration_pick.c:422-:510). 1:1 with the
// CONVERT_TO_SHORTPTR reads folded to reinterprets (named deviation); rint
// is <cmath> rint (round-half-to-even, the C rint default rounding).
void getProjSubspace(const std::uint8_t* src8, std::int32_t width, std::int32_t height, std::int32_t src_stride,
    const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, std::int32_t* xq,
    const restoration::SgrParamsType* params) {
    std::int32_t i, j;
    double H[2][2] = {{0, 0}, {0, 0}};
    double C[2] = {0, 0};
    double det;
    double x[2];
    const std::int32_t size = width * height;

    // Default
    xq[0] = 0;
    xq[1] = 0;
    if (!use_highbitdepth) {
        const std::uint8_t* src = src8;
        const std::uint8_t* dat = dat8;
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const double u = (double)(dat[i * dat_stride + j] << restoration::sgrprojRstBits);
                const double s = (double)(src[i * src_stride + j] << restoration::sgrprojRstBits) - u;
                const double f1 = (params->r[0] > 0) ? (double)flt0[i * flt0_stride + j] - u : 0;
                const double f2 = (params->r[1] > 0) ? (double)flt1[i * flt1_stride + j] - u : 0;
                H[0][0] += f1 * f1;
                H[1][1] += f2 * f2;
                H[0][1] += f1 * f2;
                C[0] += f1 * s;
                C[1] += f2 * s;
            }
        }
    } else {
        const std::uint16_t* src = reinterpret_cast<const std::uint16_t*>(src8);
        const std::uint16_t* dat = reinterpret_cast<const std::uint16_t*>(dat8);
        for (i = 0; i < height; ++i) {
            for (j = 0; j < width; ++j) {
                const double u = (double)(dat[i * dat_stride + j] << restoration::sgrprojRstBits);
                const double s = (double)(src[i * src_stride + j] << restoration::sgrprojRstBits) - u;
                const double f1 = (params->r[0] > 0) ? (double)flt0[i * flt0_stride + j] - u : 0;
                const double f2 = (params->r[1] > 0) ? (double)flt1[i * flt1_stride + j] - u : 0;
                H[0][0] += f1 * f1;
                H[1][1] += f2 * f2;
                H[0][1] += f1 * f2;
                C[0] += f1 * s;
                C[1] += f2 * s;
            }
        }
    }
    H[0][0] /= size;
    H[0][1] /= size;
    H[1][1] /= size;
    H[1][0] = H[0][1];
    C[0] /= size;
    C[1] /= size;
    if (params->r[0] == 0) {
        // H matrix is now only the scalar H[1][1]
        // C vector is now only the scalar C[1]
        det = H[1][1];
        if (det < 1e-8) {
            return; // ill-posed, return default values
        }
        x[0] = 0;
        x[1] = C[1] / det;

        xq[0] = 0;
        xq[1] = (std::int32_t)std::rint(x[1] * (1 << restoration::sgrprojPrjBits));
    } else if (params->r[1] == 0) {
        // H matrix is now only the scalar H[0][0]
        // C vector is now only the scalar C[0]
        det = H[0][0];
        if (det < 1e-8) {
            return; // ill-posed, return default values
        }
        x[0] = C[0] / det;
        x[1] = 0;

        xq[0] = (std::int32_t)std::rint(x[0] * (1 << restoration::sgrprojPrjBits));
        xq[1] = 0;
    } else {
        det = (H[0][0] * H[1][1] - H[0][1] * H[1][0]);
        if (det < 1e-8) {
            return; // ill-posed, return default values
        }
        x[0] = (H[1][1] * C[0] - H[0][1] * C[1]) / det;
        x[1] = (H[0][0] * C[1] - H[1][0] * C[0]) / det;

        xq[0] = (std::int32_t)std::rint(x[0] * (1 << restoration::sgrprojPrjBits));
        xq[1] = (std::int32_t)std::rint(x[1] * (1 << restoration::sgrprojPrjBits));
    }
}

// apply_sgr (restoration_pick.c:526-:552). 1:1: AOMMIN-truncated tiles,
// the landed selfguidedRestoration per tile.
void applySgr(std::int32_t sgr_params_idx, const std::uint8_t* dat8, std::int32_t width, std::int32_t height,
    std::int32_t dat_stride, std::int32_t use_highbd, std::int32_t bit_depth, std::int32_t pu_width,
    std::int32_t pu_height, std::int32_t* flt0, std::int32_t* flt1, std::int32_t flt_stride) {
    for (std::int32_t i = 0; i < height; i += pu_height) {
        const std::int32_t h = (pu_height < height - i) ? pu_height : height - i;
        std::int32_t* flt0_row = flt0 + i * flt_stride;
        std::int32_t* flt1_row = flt1 + i * flt_stride;
        const std::uint8_t* dat8_row = dat8 + i * dat_stride;

        // Iterate over the stripe in blocks of width pu_width
        for (std::int32_t j = 0; j < width; j += pu_width) {
            const std::int32_t w = (pu_width < width - j) ? pu_width : width - j;

            restoration::selfguidedRestoration(dat8_row + j,
                w,
                h,
                dat_stride,
                flt0_row + j,
                flt1_row + j,
                flt_stride,
                sgr_params_idx,
                bit_depth,
                use_highbd);
        }
    }
}

// search_selfguided_restoration (restoration_pick.c:554-:630). 1:1: the
// flt planes live in rstbuf (flt1 = flt0 + RESTORATION_UNITPELS_MAX), the
// stride rule ((width + 7) & ~7) + 8, the !!plane normalization, the
// end-exclusive ep loop, and the besterr == -1 first-accept.
restoration::SgrprojInfo searchSelfguidedRestoration(const std::uint8_t* dat8, std::int32_t width,
    std::int32_t height, std::int32_t dat_stride, const std::uint8_t* src8, std::int32_t src_stride,
    std::int32_t use_highbitdepth, std::int32_t bit_depth, std::int32_t pu_width, std::int32_t pu_height,
    std::int32_t* rstbuf, SgFilterCtrls* ctrls, std::int32_t plane) {
    std::int32_t* flt0 = rstbuf;
    std::int32_t* flt1 = flt0 + restoration::restorationUnitpelsMax;
    std::int32_t ep, bestep = 0;
    std::int64_t besterr = -1;
    std::int32_t exqd[2], bestxqd[2] = {0, 0};
    std::int32_t flt_stride = ((width + 7) & ~7) + 8;
    assert(pu_width == (restoration::restorationProcUnitSize >> 1) ||
           pu_width == restoration::restorationProcUnitSize);
    assert(pu_height == (restoration::restorationProcUnitSize >> 1) ||
           pu_height == restoration::restorationProcUnitSize);
    plane = !!plane; // plane > 0 ? 1 : 0;
    std::int8_t start_ep = ctrls->startEp[plane];
    std::int8_t end_ep = ctrls->endEp[plane];
    std::int8_t ep_inc = ctrls->epInc[plane];
    std::int8_t do_refine = ctrls->refine[plane];
    for (ep = start_ep; ep < end_ep; ep += ep_inc) {
        std::int32_t exq[2];
        applySgr(ep,
            dat8,
            width,
            height,
            dat_stride,
            use_highbitdepth,
            bit_depth,
            pu_width,
            pu_height,
            flt0,
            flt1,
            flt_stride);

        const restoration::SgrParamsType* const params = &restoration::sgrParams[ep];
        getProjSubspace(src8,
            width,
            height,
            src_stride,
            dat8,
            dat_stride,
            use_highbitdepth,
            flt0,
            flt_stride,
            flt1,
            flt_stride,
            exq,
            params);

        encodeXq(exq, exqd, params);
        std::int64_t err = finerSearchPixelProjError(src8,
            width,
            height,
            src_stride,
            dat8,
            dat_stride,
            use_highbitdepth,
            flt0,
            flt_stride,
            flt1,
            flt_stride,
            2,
            exqd,
            do_refine,
            params);
        if (besterr == -1 || err < besterr) {
            bestep = ep;
            besterr = err;
            bestxqd[0] = exqd[0];
            bestxqd[1] = exqd[1];
        }
    }

    restoration::SgrprojInfo ret;
    ret.ep = bestep;
    ret.xqd[0] = bestxqd[0];
    ret.xqd[1] = bestxqd[1];
    return ret;
}

// get_msb, portable #else body (definitions.h:628-:644): floor(log2(n)),
// n != 0. File-local (the l13/l16 per-module duplication precedent).
static std::int32_t getMsbPick(std::uint32_t n) {
    assert(n != 0);
    std::int32_t e = 31;
    std::int32_t m = 1 << 31;
    while (!(n & m)) {
        e--;
        m >>= 1;
    }
    return e;
}

// recenter_nonneg (entropy_coding.c:2842-:2850). 1:1.
static std::uint16_t recenterNonneg(std::uint16_t r, std::uint16_t v) {
    if (v > (r << 1)) {
        return v;
    } else if (v >= r) {
        return ((std::uint16_t)((v - r) << 1));
    } else {
        return ((std::uint16_t)(((r - v) << 1) - 1));
    }
}

// recenter_finite_nonneg (entropy_coding.c:2854-:2860). 1:1.
static std::uint16_t recenterFiniteNonneg(std::uint16_t n, std::uint16_t r, std::uint16_t v) {
    if ((r << 1) <= n) {
        return recenterNonneg(r, v);
    } else {
        return recenterNonneg((std::uint16_t)(n - 1 - r), (std::uint16_t)(n - 1 - v));
    }
}

// svt_aom_count_primitive_quniform (entropy_coding.c:2891-:2898). 1:1.
std::int32_t countPrimitiveQuniform(std::uint16_t n, std::uint16_t v) {
    if (n <= 1) {
        return 0;
    }
    const std::int32_t l = getMsbPick((std::uint32_t)(n - 1)) + 1;
    const std::int32_t m = (1 << l) - n;
    return v < m ? l - 1 : l;
}

// svt_aom_count_primitive_subexpfin (entropy_coding.c:2947-:2970). 1:1.
std::int32_t countPrimitiveSubexpfin(std::uint16_t n, std::uint16_t k, std::uint16_t v) {
    std::int32_t count = 0;
    std::int32_t i = 0;
    std::int32_t mk = 0;
    while (1) {
        std::int32_t b = (i ? k + i - 1 : k);
        std::int32_t a = (1 << b);
        if (n <= mk + 3 * a) {
            count += countPrimitiveQuniform((std::uint16_t)(n - mk), (std::uint16_t)(v - mk));
            break;
        } else {
            std::int32_t t = (v >= mk + a);
            count++;
            if (t) {
                i = i + 1;
                mk += a;
            } else {
                count += b;
                break;
            }
        }
    }
    return count;
}

// svt_aom_count_primitive_refsubexpfin (entropy_coding.c:2992-:2994). 1:1.
std::int32_t countPrimitiveRefsubexpfin(std::uint16_t n, std::uint16_t k, std::uint16_t ref, std::uint16_t v) {
    return countPrimitiveSubexpfin(n, k, recenterFiniteNonneg(n, ref, v));
}

// count_sgrproj_bits (restoration_pick.c:634-:650). 1:1.
std::int32_t countSgrprojBits(restoration::SgrprojInfo* sgrproj_info, restoration::SgrprojInfo* ref_sgrproj_info) {
    std::int32_t bits = sgrprojParamsBits;
    const restoration::SgrParamsType* params = &restoration::sgrParams[sgrproj_info->ep];
    if (params->r[0] > 0) {
        bits += countPrimitiveRefsubexpfin((std::uint16_t)(sgrprojPrjMax0 - sgrprojPrjMin0 + 1),
            (std::uint16_t)sgrprojPrjSubexpK, (std::uint16_t)(ref_sgrproj_info->xqd[0] - sgrprojPrjMin0),
            (std::uint16_t)(sgrproj_info->xqd[0] - sgrprojPrjMin0));
    }
    if (params->r[1] > 0) {
        bits += countPrimitiveRefsubexpfin((std::uint16_t)(sgrprojPrjMax1 - sgrprojPrjMin1 + 1),
            (std::uint16_t)sgrprojPrjSubexpK, (std::uint16_t)(ref_sgrproj_info->xqd[1] - sgrprojPrjMin1),
            (std::uint16_t)(sgrproj_info->xqd[1] - sgrprojPrjMin1));
    }
    return bits;
}

// count_wiener_bits (restoration_pick.c:1005-:1039). 1:1: the tap0 terms
// gated on wiener_win == WIENER_WIN, taps 1/2 unconditional, vfilter then
// hfilter order.
std::int32_t countWienerBits(std::int32_t wiener_win, restoration::WienerInfo* wiener_info,
    restoration::WienerInfo* ref_wiener_info) {
    std::int32_t bits = 0;
    if (wiener_win == wienerWin) {
        bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap0Maxv - wienerFiltTap0Minv + 1),
            (std::uint16_t)wienerFiltTap0SubexpK, (std::uint16_t)(ref_wiener_info->vfilter[0] - wienerFiltTap0Minv),
            (std::uint16_t)(wiener_info->vfilter[0] - wienerFiltTap0Minv));
    }
    bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap1Maxv - wienerFiltTap1Minv + 1),
        (std::uint16_t)wienerFiltTap1SubexpK, (std::uint16_t)(ref_wiener_info->vfilter[1] - wienerFiltTap1Minv),
        (std::uint16_t)(wiener_info->vfilter[1] - wienerFiltTap1Minv));
    bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap2Maxv - wienerFiltTap2Minv + 1),
        (std::uint16_t)wienerFiltTap2SubexpK, (std::uint16_t)(ref_wiener_info->vfilter[2] - wienerFiltTap2Minv),
        (std::uint16_t)(wiener_info->vfilter[2] - wienerFiltTap2Minv));
    if (wiener_win == wienerWin) {
        bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap0Maxv - wienerFiltTap0Minv + 1),
            (std::uint16_t)wienerFiltTap0SubexpK, (std::uint16_t)(ref_wiener_info->hfilter[0] - wienerFiltTap0Minv),
            (std::uint16_t)(wiener_info->hfilter[0] - wienerFiltTap0Minv));
    }
    bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap1Maxv - wienerFiltTap1Minv + 1),
        (std::uint16_t)wienerFiltTap1SubexpK, (std::uint16_t)(ref_wiener_info->hfilter[1] - wienerFiltTap1Minv),
        (std::uint16_t)(wiener_info->hfilter[1] - wienerFiltTap1Minv));
    bits += countPrimitiveRefsubexpfin((std::uint16_t)(wienerFiltTap2Maxv - wienerFiltTap2Minv + 1),
        (std::uint16_t)wienerFiltTap2SubexpK, (std::uint16_t)(ref_wiener_info->hfilter[2] - wienerFiltTap2Minv),
        (std::uint16_t)(wiener_info->hfilter[2] - wienerFiltTap2Minv));
    return bits;
}

// update_a_sep_sym (restoration_pick.c:798-:848). 1:1: fix b, update a.
void updateASepSym(std::int32_t wiener_win, std::int64_t** mc, std::int64_t** hc, std::int32_t* a, std::int32_t* b) {
    std::int32_t i, j;
    std::int32_t S[wienerWin];
    std::int64_t A[wienerHalfwin1], B[wienerHalfwin1 * wienerHalfwin1];
    const std::int32_t wiener_win2 = wiener_win * wiener_win;
    const std::int32_t wiener_halfwin1 = (wiener_win >> 1) + 1;
    std::memset(A, 0, sizeof(A));
    std::memset(B, 0, sizeof(B));
    for (i = 0; i < wiener_win; i++) {
        for (j = 0; j < wiener_win; ++j) {
            const std::int32_t jj = wrapIndex(j, wiener_win);
            A[jj] += mc[i][j] * b[i] / wienerTapScaleFactor;
        }
    }
    for (i = 0; i < wiener_win; i++) {
        for (j = 0; j < wiener_win; j++) {
            std::int32_t k, l;
            for (k = 0; k < wiener_win; ++k) {
                for (l = 0; l < wiener_win; ++l) {
                    const std::int32_t kk = wrapIndex(k, wiener_win);
                    const std::int32_t ll = wrapIndex(l, wiener_win);
                    B[ll * wiener_halfwin1 + kk] += hc[j * wiener_win + i][k * wiener_win2 + l] * b[i] /
                        wienerTapScaleFactor * b[j] / wienerTapScaleFactor;
                }
            }
        }
    }
    // Normalization enforcement in the system of equations itself
    assert(wiener_halfwin1 <= wienerHalfwin1);
    std::int64_t a_halfwin_1 = A[wiener_halfwin1 - 1];
    for (i = 0; i < wiener_halfwin1 - 1; ++i) {
        A[i] -= a_halfwin_1 * 2 + B[i * wiener_halfwin1 + wiener_halfwin1 - 1] -
            2 * B[(wiener_halfwin1 - 1) * wiener_halfwin1 + (wiener_halfwin1 - 1)];
    }
    for (i = 0; i < wiener_halfwin1 - 1; ++i) {
        for (j = 0; j < wiener_halfwin1 - 1; ++j) {
            B[i * wiener_halfwin1 + j] -= 2 *
                (B[i * wiener_halfwin1 + (wiener_halfwin1 - 1)] + B[(wiener_halfwin1 - 1) * wiener_halfwin1 + j] -
                    2 * B[(wiener_halfwin1 - 1) * wiener_halfwin1 + (wiener_halfwin1 - 1)]);
        }
    }
    if (linsolveWiener(wiener_halfwin1 - 1, B, wiener_halfwin1, A, S)) {
        S[wiener_halfwin1 - 1] = (std::int32_t)wienerTapScaleFactor;
        for (i = wiener_halfwin1; i < wiener_win; ++i) {
            S[i] = S[wiener_win - 1 - i];
            S[wiener_halfwin1 - 1] -= 2 * S[i];
        }
        std::memcpy(a, S, wiener_win * sizeof(*a));
    }
}

// update_b_sep_sym (restoration_pick.c:850-:899). 1:1: fix a, update b.
void updateBSepSym(std::int32_t wiener_win, std::int64_t** Mc, std::int64_t** hc, std::int32_t* a, std::int32_t* b) {
    std::int32_t i, j;
    std::int32_t S[wienerWin];
    std::int64_t A[wienerHalfwin1], B[wienerHalfwin1 * wienerHalfwin1];
    const std::int32_t wiener_win2 = wiener_win * wiener_win;
    const std::int32_t wiener_halfwin1 = (wiener_win >> 1) + 1;
    std::memset(A, 0, sizeof(A));
    std::memset(B, 0, sizeof(B));
    for (i = 0; i < wiener_win; i++) {
        const std::int32_t ii = wrapIndex(i, wiener_win);
        for (j = 0; j < wiener_win; j++) {
            A[ii] += Mc[i][j] * a[j] / wienerTapScaleFactor;
        }
    }

    for (i = 0; i < wiener_win; i++) {
        for (j = 0; j < wiener_win; j++) {
            const std::int32_t ii = wrapIndex(i, wiener_win);
            const std::int32_t jj = wrapIndex(j, wiener_win);
            std::int32_t k, l;
            for (k = 0; k < wiener_win; ++k) {
                for (l = 0; l < wiener_win; ++l) {
                    B[jj * wiener_halfwin1 + ii] += hc[i * wiener_win + j][k * wiener_win2 + l] * a[k] /
                        wienerTapScaleFactor * a[l] / wienerTapScaleFactor;
                }
            }
        }
    }
    // Normalization enforcement in the system of equations itself
    std::int64_t a_halfwin_1 = A[wiener_halfwin1 - 1];
    for (i = 0; i < wiener_halfwin1 - 1; ++i) {
        A[i] -= a_halfwin_1 * 2 + B[i * wiener_halfwin1 + wiener_halfwin1 - 1] -
            2 * B[(wiener_halfwin1 - 1) * wiener_halfwin1 + (wiener_halfwin1 - 1)];
    }
    for (i = 0; i < wiener_halfwin1 - 1; ++i) {
        for (j = 0; j < wiener_halfwin1 - 1; ++j) {
            B[i * wiener_halfwin1 + j] -= 2 *
                (B[i * wiener_halfwin1 + (wiener_halfwin1 - 1)] + B[(wiener_halfwin1 - 1) * wiener_halfwin1 + j] -
                    2 * B[(wiener_halfwin1 - 1) * wiener_halfwin1 + (wiener_halfwin1 - 1)]);
        }
    }
    if (linsolveWiener(wiener_halfwin1 - 1, B, wiener_halfwin1, A, S)) {
        S[wiener_halfwin1 - 1] = (std::int32_t)wienerTapScaleFactor;
        for (i = wiener_halfwin1; i < wiener_win; ++i) {
            S[i] = S[wiener_win - 1 - i];
            S[wiener_halfwin1 - 1] -= 2 * S[i];
        }
        std::memcpy(b, S, wiener_win * sizeof(*b));
    }
}

// wiener_decompose_sep_sym (restoration_pick.c:901-:932). 1:1: the
// init_filt seeding (plane_off-shifted, 512x), the mc/hc row-pointer
// assembly over the flat M/H, and NUM_WIENER_ITERS-1 = 4 alternating
// iterations.
void wienerDecomposeSepSym(std::int32_t wiener_win, std::int64_t* M, std::int64_t* H, std::int32_t* a,
    std::int32_t* b) {
    static const std::int32_t init_filt[wienerWin] = {
        wienerFiltTap0Midv,
        wienerFiltTap1Midv,
        wienerFiltTap2Midv,
        // WIENER_FILT_TAP3_MIDV (restoration.h:132-:133):
        // WIENER_FILT_STEP - 2*(TAP0 + TAP1 + TAP2) = 106.
        wienerFiltStep - 2 * (wienerFiltTap0Midv + wienerFiltTap1Midv + wienerFiltTap2Midv),
        wienerFiltTap2Midv,
        wienerFiltTap1Midv,
        wienerFiltTap0Midv,
    };
    std::int64_t* hc[wienerWin2];
    std::int64_t* Mc[wienerWin];
    std::int32_t i, j, iter;
    const std::int32_t plane_off = (wienerWin - wiener_win) >> 1;
    const std::int32_t wiener_win2 = wiener_win * wiener_win;
    for (i = 0; i < wiener_win; i++) {
        a[i] = b[i] = (std::int32_t)(wienerTapScaleFactor / wienerFiltStep * init_filt[i + plane_off]);
    }
    for (i = 0; i < wiener_win; i++) {
        Mc[i] = M + i * wiener_win;
        for (j = 0; j < wiener_win; j++) {
            hc[i * wiener_win + j] = H + i * wiener_win * wiener_win2 + j * wiener_win;
        }
    }

    iter = 1;
    while (iter < numWienerIters) {
        updateASepSym(wiener_win, Mc, hc, a, b);
        updateBSepSym(wiener_win, Mc, hc, a, b);
        iter++;
    }
}

// compute_score (restoration_pick.c:934-:971). 1:1: a/b rebuilt from the
// finalized taps, the ab outer product, P/Q with the sequential
// /WIENER_FILT_STEP truncation chain, and the identity comparison at the
// M/H center.
std::int64_t computeScore(std::int32_t wiener_win, std::int64_t* M, std::int64_t* H,
    restoration::WienerKernel vfilt, restoration::WienerKernel hfilt) {
    std::int32_t ab[wienerWin * wienerWin];
    std::int16_t a[wienerWin], b[wienerWin];
    std::int64_t P = 0, Q = 0;
    std::int64_t i_p = 0, i_q = 0;
    std::int64_t score, i_score;
    std::int32_t i, k, l;
    const std::int32_t plane_off = (wienerWin - wiener_win) >> 1;
    const std::int32_t wiener_win2 = wiener_win * wiener_win;

    a[wienerHalfwin] = b[wienerHalfwin] = (std::int16_t)wienerFiltStep;
    for (i = 0; i < wienerHalfwin; ++i) {
        a[i] = a[wienerWin - i - 1] = vfilt[i];
        b[i] = b[wienerWin - i - 1] = hfilt[i];
        a[wienerHalfwin] -= 2 * a[i];
        b[wienerHalfwin] -= 2 * b[i];
    }
    std::memset(ab, 0, sizeof(ab));
    for (k = 0; k < wiener_win; ++k) {
        for (l = 0; l < wiener_win; ++l) {
            ab[k * wiener_win + l] = a[l + plane_off] * b[k + plane_off];
        }
    }
    for (k = 0; k < wiener_win2; ++k) {
        P += ab[k] * M[k] / wienerFiltStep / wienerFiltStep;
        for (l = 0; l < wiener_win2; ++l) {
            Q += ab[k] * H[k * wiener_win2 + l] * ab[l] / wienerFiltStep / wienerFiltStep / wienerFiltStep /
                wienerFiltStep;
        }
    }
    score = Q - 2 * P;

    i_p = M[wiener_win2 >> 1];
    i_q = H[(wiener_win2 >> 1) * wiener_win2 + (wiener_win2 >> 1)];
    i_score = i_q - 2 * i_p;

    return score - i_score;
}

// finalize_sym_filter (restoration_pick.c:973-:1003). 1:1: the
// round-half-away division, the per-win clamp order, the mirror and the
// implicit center.
void finalizeSymFilter(std::int32_t wiener_win, std::int32_t* f, restoration::WienerKernel fi) {
    std::int32_t i;
    const std::int32_t wiener_halfwin = (wiener_win >> 1);

    for (i = 0; i < wiener_halfwin; ++i) {
        const std::int64_t dividend = (std::int64_t)f[i] * wienerFiltStep;
        const std::int64_t divisor = wienerTapScaleFactor;
        // Perform this division with proper rounding rather than truncation
        if (dividend < 0) {
            fi[i] = (std::int16_t)((dividend - (divisor / 2)) / divisor);
        } else {
            fi[i] = (std::int16_t)((dividend + (divisor / 2)) / divisor);
        }
    }
    // Specialize for 7-tap filter
    const auto clip = [](std::int32_t v, std::int32_t lo, std::int32_t hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    };
    if (wiener_win == wienerWin) {
        fi[0] = (std::int16_t)clip(fi[0], wienerFiltTap0Minv, wienerFiltTap0Maxv);
        fi[1] = (std::int16_t)clip(fi[1], wienerFiltTap1Minv, wienerFiltTap1Maxv);
        fi[2] = (std::int16_t)clip(fi[2], wienerFiltTap2Minv, wienerFiltTap2Maxv);
    } else {
        fi[2] = (std::int16_t)clip(fi[1], wienerFiltTap2Minv, wienerFiltTap2Maxv);
        fi[1] = (std::int16_t)clip(fi[0], wienerFiltTap1Minv, wienerFiltTap1Maxv);
        fi[0] = 0;
    }
    // Satisfy filter constraints
    fi[wienerWin - 1] = fi[0];
    fi[wienerWin - 2] = fi[1];
    fi[wienerWin - 3] = fi[2];
    // The central element has an implicit +WIENER_FILT_STEP
    fi[3] = (std::int16_t)(-2 * (fi[0] + fi[1] + fi[2]));
}

// ---------------------------------------------------------------------------
// A8E RP1: the restoration_pick driver plumbing.
// ---------------------------------------------------------------------------

// set_default_sgrproj (restoration.h:243-:246). 1:1.
void setDefaultSgrproj(restoration::SgrprojInfo* sgrproj_info) {
    sgrproj_info->xqd[0] = (sgrprojPrjMin0 + sgrprojPrjMax0) / 2;
    sgrproj_info->xqd[1] = (sgrprojPrjMin1 + sgrprojPrjMax1) / 2;
}

// set_default_wiener (restoration.h:248-:257). 1:1.
void setDefaultWiener(restoration::WienerInfo* wiener_info) {
    wiener_info->vfilter[0] = wiener_info->hfilter[0] = wienerFiltTap0Midv;
    wiener_info->vfilter[1] = wiener_info->hfilter[1] = wienerFiltTap1Midv;
    wiener_info->vfilter[2] = wiener_info->hfilter[2] = wienerFiltTap2Midv;
    wiener_info->vfilter[wienerHalfwin] = wiener_info->hfilter[wienerHalfwin] =
        -2 * (wienerFiltTap2Midv + wienerFiltTap1Midv + wienerFiltTap0Midv);
    wiener_info->vfilter[4] = wiener_info->hfilter[4] = wienerFiltTap2Midv;
    wiener_info->vfilter[5] = wiener_info->hfilter[5] = wienerFiltTap1Midv;
    wiener_info->vfilter[6] = wiener_info->hfilter[6] = wienerFiltTap0Midv;
}

// rsc_on_tile (restoration_pick.c:85-:93). 1:1; the cm->child_pcs->
// rst_end_stripe read is the threaded RestCm::rstEndStripe.
void rscOnTile(std::int32_t tile_row, std::int32_t tile_col, void* priv) {
    (void)tile_col;

    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    setDefaultSgrproj(&rsc->sgrproj);
    setDefaultWiener(&rsc->wiener);

    rsc->tileStripe0 = (tile_row == 0) ? 0 : rsc->cm->rstEndStripe[tile_row - 1];
}

// reset_rsc (restoration_pick.c:95-:98). 1:1.
void resetRsc(RestSearchCtxt* rsc) {
    rsc->sse = 0;
    rsc->bits = 0;
}

// init_rsc_seg (restoration_pick.c:100-:121). 1:1; the Yv12 walls are the
// RestFrame carriers; the crop identity asserts are the callers' fixtures.
void initRscSeg(RestFrame* org_fts, const RestFrame* src, RestCm* cm, const RestMb* x, std::int32_t plane,
    RestUnitSearchInfo* rusi, RestFrame* dst, RestSearchCtxt* rsc) {
    rsc->src = src;
    rsc->dst = dst;
    rsc->cm = cm;
    rsc->x = x;
    rsc->plane = plane;
    rsc->rusi = rusi;

    rsc->orgFrameToShow = org_fts;

    const RestFrame* dgd = org_fts;
    const std::int32_t is_uv = plane != 0;
    rsc->planeWidth = src->cropWidth[is_uv];
    rsc->planeHeight = src->cropHeight[is_uv];
    rsc->srcBuffer = src->buf[plane];
    rsc->srcStride = src->stride[is_uv];
    rsc->dgdBuffer = dgd->buf[plane];
    rsc->dgdStride = dgd->stride[is_uv];
    assert(src->cropWidth[is_uv] == dgd->cropWidth[is_uv]);
    assert(src->cropHeight[is_uv] == dgd->cropHeight[is_uv]);
}

// copy_unit_info (restoration_pick.c:1220-:1229). 1:1.
void copyUnitInfo(restoration::RestorationType frame_rtype, const RestUnitSearchInfo* rusi,
    restoration::RestorationUnitInfo* rui) {
    if (frame_rtype >= 1) {
        rui->restoration_type = rusi->bestRtype[frame_rtype - 1];
    }
    if (rui->restoration_type == restoration::RESTORE_WIENER) {
        rui->wiener_info = rusi->wiener;
    } else {
        rui->sgrproj_info = rusi->sgrproj;
    }
}

// rest_tiles_in_plane (restoration_pick.c:1231-:1234). 1:1; the
// cm->child_pcs->rst_info[plane] read is the threaded RestCm::rstInfo.
std::int32_t restTilesInPlane(const RestCm* cm, std::int32_t plane) {
    const restoration::RestorationInfo* rsi = &cm->rstInfo[plane];
    return rsi->unitsPerTile;
}

// ---------------------------------------------------------------------------
// A8E RP2: the unit walkers (restoration.c:1227-:1297).
// ---------------------------------------------------------------------------

// foreach_rest_unit_in_tile (restoration.c:1227-:1272). 1:1.
void foreachRestUnitInTile(const restoration::Av1PixelRect* tile_rect, std::int32_t tile_row,
    std::int32_t tile_col, std::int32_t tile_cols, std::int32_t hunits_per_tile, std::int32_t units_per_tile,
    std::int32_t unit_size, std::int32_t ss_y, RestUnitVisitor on_rest_unit, void* priv) {
    const std::int32_t tile_w = tile_rect->right - tile_rect->left;
    const std::int32_t tile_h = tile_rect->bottom - tile_rect->top;
    const std::int32_t ext_size = unit_size * 3 / 2;

    const std::int32_t tile_idx = tile_col + tile_row * tile_cols;
    const std::int32_t unit_idx0 = tile_idx * units_per_tile;

    std::int32_t y0 = 0, i = 0;
    while (y0 < tile_h) {
        const std::int32_t remaining_h = tile_h - y0;
        const std::int32_t h = (remaining_h < ext_size) ? remaining_h : unit_size;

        restoration::RestorationTileLimits limits;
        limits.v_start = tile_rect->top + y0;
        limits.v_end = tile_rect->top + y0 + h;
        assert(limits.v_end <= tile_rect->bottom);
        // Offset the tile upwards to align with the restoration processing stripe
        const std::int32_t voffset = restoration::restorationUnitOffset >> ss_y;
        limits.v_start = (limits.v_start - voffset) > tile_rect->top ? (limits.v_start - voffset)
                                                                     : tile_rect->top;
        if (limits.v_end < tile_rect->bottom) {
            limits.v_end -= voffset;
        }

        std::int32_t x0 = 0, j = 0;
        while (x0 < tile_w) {
            const std::int32_t remaining_w = tile_w - x0;
            const std::int32_t w = (remaining_w < ext_size) ? remaining_w : unit_size;

            limits.h_start = tile_rect->left + x0;
            limits.h_end = tile_rect->left + x0 + w;
            assert(limits.h_end <= tile_rect->right);

            const std::int32_t unit_idx = unit_idx0 + i * hunits_per_tile + j;
            on_rest_unit(&limits, tile_rect, unit_idx, priv);

            x0 += w;
            ++j;
        }

        y0 += h;
        ++i;
    }
}

// svt_aom_foreach_rest_unit_in_frame (restoration.c:1274-:1297). 1:1.
void foreachRestUnitInFrame(const RestCm* cm, std::int32_t plane, RestTileStartVisitor on_tile,
    RestUnitVisitor on_rest_unit, void* priv) {
    const std::int32_t is_uv = plane > 0;
    const std::int32_t ss_y = is_uv && cm->subsamplingY;

    const restoration::RestorationInfo* rsi = &cm->rstInfo[plane];

    restoration::FrameSize frm_size = cm->frmSize; // wholeFrameRect takes FrameSize*
    const restoration::Av1PixelRect tile_rect = restoration::wholeFrameRect(
        &frm_size, cm->subsamplingX, cm->subsamplingY, is_uv);

    if (on_tile) {
        on_tile(0, 0, priv);
    }

    foreachRestUnitInTile(&tile_rect,
        0,
        0,
        1,
        rsi->horzUnitsPerTile,
        rsi->unitsPerTile,
        rsi->restorationUnitSize,
        ss_y,
        on_rest_unit,
        priv);
}

// ---------------------------------------------------------------------------
// A8E RP3: the segment unit walkers (restoration.c:1299-:1408).
// ---------------------------------------------------------------------------

// foreach_rest_unit_in_tile_seg (restoration.c:1299-:1374). 1:1; the
// SEGMENT_* macros (av1_common.h:25-:30) unfold to their arithmetic.
void foreachRestUnitInTileSeg(const restoration::Av1PixelRect* tile_rect, std::int32_t tile_row,
    std::int32_t tile_col, std::int32_t tile_cols, std::int32_t hunits_per_tile, std::int32_t units_per_tile,
    std::int32_t unit_size, std::int32_t ss_y, RestUnitVisitor on_rest_unit, void* priv,
    std::int32_t vunits_per_tile, std::uint8_t rest_segments_column_count,
    std::uint8_t rest_segments_row_count, std::uint32_t segment_index) {
    const std::int32_t tile_w = tile_rect->right - tile_rect->left;
    const std::int32_t tile_h = tile_rect->bottom - tile_rect->top;
    const std::int32_t ext_size = unit_size * 3 / 2;

    const std::int32_t tile_idx = tile_col + tile_row * tile_cols;
    const std::int32_t unit_idx0 = tile_idx * units_per_tile;

    std::uint32_t x_seg_idx;
    std::uint32_t y_seg_idx;
    std::uint32_t picture_width_in_units = static_cast<std::uint32_t>(hunits_per_tile);
    std::uint32_t picture_height_in_units = static_cast<std::uint32_t>(vunits_per_tile);
    // SEGMENT_CONVERT_IDX_TO_XY (av1_common.h:25-:28).
    y_seg_idx = segment_index / rest_segments_column_count;
    x_seg_idx = segment_index - y_seg_idx * rest_segments_column_count;
    const std::uint32_t x_unit_start_idx =
        x_seg_idx * picture_width_in_units / rest_segments_column_count;
    const std::uint32_t x_unit_end_idx =
        (x_seg_idx + 1) * picture_width_in_units / rest_segments_column_count;
    const std::uint32_t y_unit_start_idx =
        y_seg_idx * picture_height_in_units / rest_segments_row_count;
    const std::uint32_t y_unit_end_idx =
        (y_seg_idx + 1) * picture_height_in_units / rest_segments_row_count;

    std::int32_t y0 = static_cast<std::int32_t>(y_unit_start_idx) * unit_size;
    std::int32_t yend = (static_cast<std::int32_t>(y_unit_end_idx) ==
                            static_cast<std::int32_t>(picture_height_in_units))
        ? tile_h
        : static_cast<std::int32_t>(y_unit_end_idx) * unit_size;
    std::int32_t i = static_cast<std::int32_t>(y_unit_start_idx);

    while (y0 < yend) {
        std::int32_t remaining_h = tile_h - y0;
        std::int32_t h = (remaining_h < ext_size) ? remaining_h : unit_size;

        restoration::RestorationTileLimits limits;
        limits.v_start = tile_rect->top + y0;
        limits.v_end = tile_rect->top + y0 + h;
        assert(limits.v_end <= tile_rect->bottom);
        // Offset the tile upwards to align with the restoration processing stripe
        const std::int32_t voffset = restoration::restorationUnitOffset >> ss_y;
        limits.v_start = (limits.v_start - voffset) > tile_rect->top ? (limits.v_start - voffset)
                                                                     : tile_rect->top;
        if (limits.v_end < tile_rect->bottom) {
            limits.v_end -= voffset;
        }

        std::int32_t x0 = static_cast<std::int32_t>(x_unit_start_idx) * unit_size;
        // for the superblock below-right. If we're at the bottom or right of the tile,
        // this restoration unit might not exist, in which case we'll clamp accordingly.
        std::int32_t xend = (static_cast<std::int32_t>(x_unit_end_idx) ==
                                static_cast<std::int32_t>(picture_width_in_units))
            ? tile_w
            : std::min(static_cast<std::int32_t>(x_unit_end_idx) * unit_size, tile_w);
        std::int32_t j = static_cast<std::int32_t>(x_unit_start_idx);

        while (x0 < xend) {
            std::int32_t remaining_w = tile_w - x0;
            std::int32_t w = (remaining_w < ext_size) ? remaining_w : unit_size;

            limits.h_start = tile_rect->left + x0;
            limits.h_end = tile_rect->left + x0 + w;
            assert(limits.h_end <= tile_rect->right);

            const std::int32_t unit_idx = unit_idx0 + i * hunits_per_tile + j;
            on_rest_unit(&limits, tile_rect, unit_idx, priv);

            x0 += w;
            ++j;
        }

        y0 += h;
        ++i;
    }
}

// svt_aom_foreach_rest_unit_in_frame_seg (restoration.c:1379-:1408). 1:1.
void foreachRestUnitInFrameSeg(const RestCm* cm, std::int32_t plane, RestTileStartVisitor on_tile,
    RestUnitVisitor on_rest_unit, void* priv, std::uint8_t rest_segments_column_count,
    std::uint8_t rest_segments_row_count, std::uint32_t segment_index) {
    const std::int32_t is_uv = plane > 0;
    const std::int32_t ss_y = is_uv && cm->subsamplingY;

    const restoration::RestorationInfo* rsi = &cm->rstInfo[plane];

    restoration::FrameSize frm_size = cm->frmSize; // wholeFrameRect takes FrameSize*
    const restoration::Av1PixelRect tile_rect = restoration::wholeFrameRect(
        &frm_size, cm->subsamplingX, cm->subsamplingY, is_uv);

    if (on_tile) {
        on_tile(0, 0, priv);
    }

    foreachRestUnitInTileSeg(&tile_rect,
        0,
        0,
        1,
        rsi->horzUnitsPerTile,
        rsi->unitsPerTile,
        rsi->restorationUnitSize,
        ss_y,
        on_rest_unit,
        priv,
        rsi->vertUnitsPerTile,
        rest_segments_column_count,
        rest_segments_row_count,
        segment_index);
}

// ---------------------------------------------------------------------------
// A8E RP5: search_sgrproj_seg + search_sgrproj_finish.
// ---------------------------------------------------------------------------

// search_sgrproj_seg (restoration_pick.c:1237-:1273). 1:1.
void searchSgrprojSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile, std::int32_t rest_unit_idx, void* priv) {
    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];

    RestCm* cm = rsc->cm;
    const std::int32_t highbd = cm->useHighbd;
    const std::int32_t bit_depth = cm->bitDepth;

    // Real-address convention: highbd buffers are real uint16 planes with
    // element strides, so the unit offset is scaled by sizeof(uint16_t).
    std::uint8_t* dgd_start;
    const std::uint8_t* src_start;
    if (highbd) {
        dgd_start = reinterpret_cast<std::uint8_t*>(
            reinterpret_cast<std::uint16_t*>(rsc->dgdBuffer) +
            limits->v_start * rsc->dgdStride + limits->h_start);
        src_start = reinterpret_cast<const std::uint8_t*>(
            reinterpret_cast<const std::uint16_t*>(rsc->srcBuffer) +
            limits->v_start * rsc->srcStride + limits->h_start);
    } else {
        dgd_start = rsc->dgdBuffer + limits->v_start * rsc->dgdStride + limits->h_start;
        src_start = rsc->srcBuffer + limits->v_start * rsc->srcStride + limits->h_start;
    }

    const std::int32_t is_uv = rsc->plane > 0;
    const std::int32_t ss_x = is_uv && cm->subsamplingX;
    const std::int32_t ss_y = is_uv && cm->subsamplingY;
    const std::int32_t procunit_width = restoration::restorationProcUnitSize >> ss_x;
    const std::int32_t procunit_height = restoration::restorationProcUnitSize >> ss_y;

    rusi->sgrproj = searchSelfguidedRestoration(dgd_start,
        limits->h_end - limits->h_start,
        limits->v_end - limits->v_start,
        rsc->dgdStride,
        src_start,
        rsc->srcStride,
        highbd,
        bit_depth,
        procunit_width,
        procunit_height,
        rsc->tmpbuf,
        &cm->sgFilterCtrls,
        rsc->plane);
    restoration::RestorationUnitInfo rui;
    rui.restoration_type = restoration::RESTORE_SGRPROJ;
    rui.sgrproj_info = rusi->sgrproj;

    rusi->sse[restoration::RESTORE_SGRPROJ] = tryRestorationUnitSeg(rsc, limits, tile, &rui);
}

// search_sgrproj_finish (restoration_pick.c:1276-:1303). 1:1.
void searchSgrprojFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile, std::int32_t rest_unit_idx, void* priv) {
    (void)limits;
    (void)tile;
    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];

    const RestMb* x = rsc->x;

    rusi->sse[restoration::RESTORE_SGRPROJ] = rsc->rusiPic[rest_unit_idx].sse[restoration::RESTORE_SGRPROJ];
    rusi->sgrproj = rsc->rusiPic[rest_unit_idx].sgrproj;

    const std::int64_t bits_none = x->sgrprojRestoreCost[0];
    const std::int64_t bits_sgr = x->sgrprojRestoreCost[1] +
        (static_cast<std::int64_t>(countSgrprojBits(&rusi->sgrproj, &rsc->sgrproj)) << av1ProbCostShift);

    const double cost_none = rdCostDbl(x->rdmult, bits_none >> 4, rusi->sse[restoration::RESTORE_NONE]);
    const double cost_sgr = rdCostDbl(x->rdmult, bits_sgr >> 4, rusi->sse[restoration::RESTORE_SGRPROJ]);

    const restoration::RestorationType rtype =
        (cost_sgr < cost_none) ? restoration::RESTORE_SGRPROJ : restoration::RESTORE_NONE;
    rusi->bestRtype[restoration::RESTORE_SGRPROJ - 1] = rtype;

    rsc->sse += rusi->sse[rtype];
    rsc->bits += (cost_sgr < cost_none) ? bits_sgr : bits_none;
    if (cost_sgr < cost_none) {
        rsc->sgrproj = rusi->sgrproj;
    }
}

// ---------------------------------------------------------------------------
// A8E RP6: search_wiener_seg + finer_tile_search_wiener_seg.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// A8E RP6: search_wiener_seg + finer_tile_search_wiener_seg.
// ---------------------------------------------------------------------------

// finer_tile_search_wiener_seg (restoration_pick.c:1041-:1152). 1:1.
std::int64_t finerTileSearchWienerSeg(const RestSearchCtxt* rsc,
    const restoration::RestorationTileLimits* limits, const restoration::Av1PixelRect* tile,
    restoration::RestorationUnitInfo* rui, std::int32_t wiener_win) {
    const RestCm* cm = rsc->cm;
    const std::int32_t plane_off = (wienerWin - wiener_win) >> 1;
    std::int64_t err = tryRestorationUnitSeg(rsc, limits, tile, rui);
    restoration::WienerInfo* plane_wiener = &rui->wiener_info;

    if (cm->wnFilterCtrls.useRefinement) {
        const std::int32_t start_step = 4;
        const std::int32_t end_step = cm->wnFilterCtrls.maxOneRefinementStep ? 4 : 1;
        std::int64_t err2;
        const std::int32_t tap_min[] = {wienerFiltTap0Minv, wienerFiltTap1Minv, wienerFiltTap2Minv};
        const std::int32_t tap_max[] = {wienerFiltTap0Maxv, wienerFiltTap1Maxv, wienerFiltTap2Maxv};
        for (std::int32_t s = start_step; s >= end_step; s >>= 1) {
            for (std::int32_t p = plane_off; p < wienerHalfwin; ++p) {
                std::int32_t skip = 0;
                do {
                    if (plane_wiener->hfilter[p] - s >= tap_min[p]) {
                        plane_wiener->hfilter[p] = (std::int16_t)(plane_wiener->hfilter[p] - s);
                        plane_wiener->hfilter[wienerWin - p - 1] =
                            (std::int16_t)(plane_wiener->hfilter[wienerWin - p - 1] - s);
                        plane_wiener->hfilter[wienerHalfwin] =
                            (std::int16_t)(plane_wiener->hfilter[wienerHalfwin] + 2 * s);
                        err2 = tryRestorationUnitSeg(rsc, limits, tile, rui);
                        if (err2 > err) {
                            plane_wiener->hfilter[p] = (std::int16_t)(plane_wiener->hfilter[p] + s);
                            plane_wiener->hfilter[wienerWin - p - 1] =
                                (std::int16_t)(plane_wiener->hfilter[wienerWin - p - 1] + s);
                            plane_wiener->hfilter[wienerHalfwin] =
                                (std::int16_t)(plane_wiener->hfilter[wienerHalfwin] - 2 * s);
                        } else {
                            err = err2;
                            skip = 1;
                            // At the highest step size continue moving in the same direction
                            if (s == start_step && !cm->wnFilterCtrls.maxOneRefinementStep) {
                                continue;
                            }
                        }
                    }
                    break;
                } while (1);
                if (skip) {
                    break;
                }
                do {
                    if (plane_wiener->hfilter[p] + s <= tap_max[p]) {
                        plane_wiener->hfilter[p] = (std::int16_t)(plane_wiener->hfilter[p] + s);
                        plane_wiener->hfilter[wienerWin - p - 1] =
                            (std::int16_t)(plane_wiener->hfilter[wienerWin - p - 1] + s);
                        plane_wiener->hfilter[wienerHalfwin] =
                            (std::int16_t)(plane_wiener->hfilter[wienerHalfwin] - 2 * s);
                        err2 = tryRestorationUnitSeg(rsc, limits, tile, rui);
                        if (err2 > err) {
                            plane_wiener->hfilter[p] = (std::int16_t)(plane_wiener->hfilter[p] - s);
                            plane_wiener->hfilter[wienerWin - p - 1] =
                                (std::int16_t)(plane_wiener->hfilter[wienerWin - p - 1] - s);
                            plane_wiener->hfilter[wienerHalfwin] =
                                (std::int16_t)(plane_wiener->hfilter[wienerHalfwin] + 2 * s);
                        } else {
                            err = err2;
                            // At the highest step size continue moving in the same direction
                            if (s == start_step && !cm->wnFilterCtrls.maxOneRefinementStep) {
                                continue;
                            }
                        }
                    }
                    break;
                } while (1);
            }
            for (std::int32_t p = plane_off; p < wienerHalfwin; ++p) {
                std::int32_t skip = 0;
                do {
                    if (plane_wiener->vfilter[p] - s >= tap_min[p]) {
                        plane_wiener->vfilter[p] = (std::int16_t)(plane_wiener->vfilter[p] - s);
                        plane_wiener->vfilter[wienerWin - p - 1] =
                            (std::int16_t)(plane_wiener->vfilter[wienerWin - p - 1] - s);
                        plane_wiener->vfilter[wienerHalfwin] =
                            (std::int16_t)(plane_wiener->vfilter[wienerHalfwin] + 2 * s);
                        err2 = tryRestorationUnitSeg(rsc, limits, tile, rui);
                        if (err2 > err) {
                            plane_wiener->vfilter[p] = (std::int16_t)(plane_wiener->vfilter[p] + s);
                            plane_wiener->vfilter[wienerWin - p - 1] =
                                (std::int16_t)(plane_wiener->vfilter[wienerWin - p - 1] + s);
                            plane_wiener->vfilter[wienerHalfwin] =
                                (std::int16_t)(plane_wiener->vfilter[wienerHalfwin] - 2 * s);
                        } else {
                            err = err2;
                            skip = 1;
                            // At the highest step size continue moving in the same direction
                            if (s == start_step && !cm->wnFilterCtrls.maxOneRefinementStep) {
                                continue;
                            }
                        }
                    }
                    break;
                } while (1);
                if (skip) {
                    break;
                }
                do {
                    if (plane_wiener->vfilter[p] + s <= tap_max[p]) {
                        plane_wiener->vfilter[p] = (std::int16_t)(plane_wiener->vfilter[p] + s);
                        plane_wiener->vfilter[wienerWin - p - 1] =
                            (std::int16_t)(plane_wiener->vfilter[wienerWin - p - 1] + s);
                        plane_wiener->vfilter[wienerHalfwin] =
                            (std::int16_t)(plane_wiener->vfilter[wienerHalfwin] - 2 * s);
                        err2 = tryRestorationUnitSeg(rsc, limits, tile, rui);
                        if (err2 > err) {
                            plane_wiener->vfilter[p] = (std::int16_t)(plane_wiener->vfilter[p] - s);
                            plane_wiener->vfilter[wienerWin - p - 1] =
                                (std::int16_t)(plane_wiener->vfilter[wienerWin - p - 1] - s);
                            plane_wiener->vfilter[wienerHalfwin] =
                                (std::int16_t)(plane_wiener->vfilter[wienerHalfwin] + 2 * s);
                        } else {
                            err = err2;
                            // At the highest step size continue moving in the same direction
                            if (s == start_step && !cm->wnFilterCtrls.maxOneRefinementStep) {
                                continue;
                            }
                        }
                    }
                    break;
                } while (1);
            }
        }
    }
    return err;
}

// search_wiener_seg (restoration_pick.c:1306-:1380). 1:1.
void searchWienerSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];
    const RestCm* cm = rsc->cm;
    const WnFilterCtrls* wn_ctrls = &cm->wnFilterCtrls;
    assert(wn_ctrls->filterTapLvl == 1 || wn_ctrls->filterTapLvl == 2);
    const std::int32_t wn_luma = wn_ctrls->filterTapLvl == 1 ? wienerWin : wienerWinChroma;

    const std::int32_t wiener_win = rsc->plane == 0 ? wn_luma : wienerWinChroma;

    restoration::RestorationUnitInfo rui;
    std::memset(&rui, 0, sizeof(rui));
    rui.restoration_type = restoration::RESTORE_WIENER;
    // Check whether you can use the filter coeffs from previous frames; if not, must generate new coeffs
    if (wn_ctrls->usePrevFrameCoeffs && !cm->frameIsIntraOnly &&
        cm->rstInfo[rsc->plane].unitInfo[rest_unit_idx].restoration_type == restoration::RESTORE_WIENER) {
        // Copy filter info, stored from previous frame(s)
        rui.wiener_info = cm->rstInfo[rsc->plane].unitInfo[rest_unit_idx].wiener_info;
    } else {
        alignas(32) std::int64_t M[wienerWin2];
        alignas(32) std::int64_t H[wienerWin2 * wienerWin2];
        std::int32_t vfilterd[wienerWin], hfilterd[wienerWin];

        // The pinned reference's normal build has
        // CONFIG_ENABLE_HIGH_BIT_DEPTH=1: highbd computes the Wiener statistics
        // on the real uint16 planes with the live bit-depth divider.
        if (cm->useHighbd) {
            computeStatsHighbd(wiener_win,
                rsc->dgdBuffer,
                rsc->srcBuffer,
                limits->h_start,
                limits->h_end,
                limits->v_start,
                limits->v_end,
                rsc->dgdStride,
                rsc->srcStride,
                M,
                H,
                cm->bitDepth);
        } else {
            computeStats(wiener_win,
                rsc->dgdBuffer,
                rsc->srcBuffer,
                limits->h_start,
                limits->h_end,
                limits->v_start,
                limits->v_end,
                rsc->dgdStride,
                rsc->srcStride,
                M,
                H);
        }

        wienerDecomposeSepSym(wiener_win, M, H, vfilterd, hfilterd);
        finalizeSymFilter(wiener_win, vfilterd, rui.wiener_info.vfilter);
        finalizeSymFilter(wiener_win, hfilterd, rui.wiener_info.hfilter);

        // Filter score computes the value of the function x'*A*x - x'*b for the
        // learned filter and compares it against identity filer. If there is no
        // reduction in the function, the filter is reverted back to identity
        if (computeScore(wiener_win, M, H, rui.wiener_info.vfilter, rui.wiener_info.hfilter) > 0) {
            rusi->sse[restoration::RESTORE_WIENER] = INT64_MAX;
            return;
        }
    }
    // Perform refinement search for filter coeffs and compute SSE
    rusi->sse[restoration::RESTORE_WIENER] = finerTileSearchWienerSeg(rsc, limits, tile_rect, &rui, wiener_win);
    rusi->wiener = rui.wiener_info;

    if (wiener_win != wienerWin) {
        assert(rui.wiener_info.vfilter[0] == 0 && rui.wiener_info.vfilter[wienerWin - 1] == 0);
        assert(rui.wiener_info.hfilter[0] == 0 && rui.wiener_info.hfilter[wienerWin - 1] == 0);
    }
}

// ---------------------------------------------------------------------------
// A8E RP7: search_wiener_finish + search_switchable.
// ---------------------------------------------------------------------------

// search_wiener_finish (restoration_pick.c:1383-:1430). 1:1.
void searchWienerFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    (void)limits;
    (void)tile_rect;
    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];
    const RestCm* cm = rsc->cm;
    const WnFilterCtrls* wn_ctrls = &cm->wnFilterCtrls;
    assert(wn_ctrls->filterTapLvl == 1 || wn_ctrls->filterTapLvl == 2);
    const std::int32_t wiener_win = rsc->plane == 0 ? wienerWin : wienerWinChroma;
    (void)wn_ctrls;
    const RestMb* x = rsc->x;
    const std::int64_t bits_none = x->wienerRestoreCost[0];

    restoration::RestorationUnitInfo rui;
    std::memset(&rui, 0, sizeof(rui));
    rui.restoration_type = restoration::RESTORE_WIENER;

    // Filter score computes the value of the function x'*A*x - x'*b for the
    // learned filter and compares it against identity filer. If there is no
    // reduction in the function, the filter is reverted back to identity

    rusi->sse[restoration::RESTORE_WIENER] = rsc->rusiPic[rest_unit_idx].sse[restoration::RESTORE_WIENER];
    if (rusi->sse[restoration::RESTORE_WIENER] == INT64_MAX) {
        rsc->bits += bits_none;
        rsc->sse += rusi->sse[restoration::RESTORE_NONE];
        rusi->bestRtype[restoration::RESTORE_NONE] = restoration::RESTORE_NONE;
        rusi->sse[restoration::RESTORE_WIENER] = INT64_MAX;
        return;
    }

    rusi->wiener = rsc->rusiPic[rest_unit_idx].wiener;

    const std::int64_t bits_wiener = x->wienerRestoreCost[1] +
        (static_cast<std::int64_t>(countWienerBits(wiener_win, &rusi->wiener, &rsc->wiener)) << av1ProbCostShift);

    const double cost_none = rdCostDbl(x->rdmult, bits_none >> 4, rusi->sse[restoration::RESTORE_NONE]);
    const double cost_wiener = rdCostDbl(x->rdmult, bits_wiener >> 4, rusi->sse[restoration::RESTORE_WIENER]);

    const restoration::RestorationType rtype =
        (cost_wiener < cost_none) ? restoration::RESTORE_WIENER : restoration::RESTORE_NONE;
    rusi->bestRtype[restoration::RESTORE_NONE] = rtype;

    rsc->sse += rusi->sse[rtype];
    rsc->bits += (cost_wiener < cost_none) ? bits_wiener : bits_none;
    if (cost_wiener < cost_none) {
        rsc->wiener = rusi->wiener;
    }
}

// search_switchable (restoration_pick.c:1154-:1218). 1:1.
void searchSwitchable(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    (void)limits;
    (void)tile_rect;
    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];

    const RestMb* x = rsc->x;

    const std::int32_t wiener_win = (rsc->plane == 0) ? wienerWin : wienerWinChroma;

    double best_cost = 0;
    std::int64_t best_bits = 0;
    restoration::RestorationType best_rtype = restoration::RESTORE_NONE;

    for (std::int32_t rest_type = 0; rest_type < restoration::RESTORE_SWITCHABLE_TYPES; ++rest_type) {
        const restoration::RestorationType r = (restoration::RestorationType)rest_type;

        // Check for the condition that wiener or sgrproj search could not
        // find a solution or the solution was worse than RESTORE_NONE.
        // In either case the best_rtype will be set as RESTORE_NONE. These
        // should be skipped from the test below.
        if (r > restoration::RESTORE_NONE) {
            if (rusi->bestRtype[r - 1] == restoration::RESTORE_NONE) {
                continue;
            }
        }
        const std::int64_t sse = rusi->sse[r];
        std::int64_t coeff_pcost = 0;
        switch (r) {
        case restoration::RESTORE_NONE: coeff_pcost = 0; break;
        case restoration::RESTORE_WIENER:
            coeff_pcost = countWienerBits(wiener_win, &rusi->wiener, &rsc->wiener);
            break;
        case restoration::RESTORE_SGRPROJ: coeff_pcost = countSgrprojBits(&rusi->sgrproj, &rsc->sgrproj); break;
        default: assert(0); break;
        }
        const std::int64_t coeff_bits = coeff_pcost << av1ProbCostShift;
        const std::int64_t bits = x->switchableRestoreCost[r] + coeff_bits;
        const double cost = rdCostDbl(x->rdmult, bits >> 4, sse);
        if (r == 0 || cost < best_cost) {
            best_cost = cost;
            best_bits = bits;
            best_rtype = r;
        }
    }

    rusi->bestRtype[restoration::RESTORE_SWITCHABLE - 1] = best_rtype;

    rsc->sse += rusi->sse[best_rtype];
    rsc->bits += best_bits;
    if (best_rtype == restoration::RESTORE_WIENER) {
        rsc->wiener = rusi->wiener;
    }
    if (best_rtype == restoration::RESTORE_SGRPROJ) {
        rsc->sgrproj = rusi->sgrproj;
    }
}
// ---------------------------------------------------------------------------
// A8E RP8: search_rest_type_finish + rest_finish_search.
// ---------------------------------------------------------------------------

// search_rest_type_finish (restoration_pick.c:1458-:1467). 1:1; the
// visitor table folds to the switch (the four finish visitors are the
// landed functions).
double searchRestTypeFinish(RestSearchCtxt* rsc, restoration::RestorationType rtype) {
    resetRsc(rsc);

    RestUnitVisitor fun = nullptr;
    switch (rtype) {
    case restoration::RESTORE_NONE: fun = &searchNorestoreFinish; break;
    case restoration::RESTORE_WIENER: fun = &searchWienerFinish; break;
    case restoration::RESTORE_SGRPROJ: fun = &searchSgrprojFinish; break;
    case restoration::RESTORE_SWITCHABLE: fun = &searchSwitchable; break;
    default: assert(0); break;
    }

    foreachRestUnitInFrame(rsc->cm, rsc->plane, &rscOnTile, fun, rsc);

    return rdCostDbl(rsc->x->rdmult, rsc->bits >> 4, rsc->sse);
}

// rest_finish_search (restoration_pick.c:1561-:1646). 1:1; the
// svt_aom_memalign/free wall parks - the rusi buffer threads as the
// caller-owned rusi_buf.
void restFinishSearch(RestFinishPcs* pcs, RestCm* cm, const RestMb* x, RestUnitSearchInfo* rusi_buf) {
    const restoration::RestorationType force_restore_type_d = (cm->wnFilterCtrls.enabled)
        ? ((cm->sgFilterCtrls.enabled) ? restoration::RESTORE_TYPES : restoration::RESTORE_WIENER)
        : ((cm->sgFilterCtrls.enabled) ? restoration::RESTORE_SGRPROJ : restoration::RESTORE_NONE);
    std::int32_t ntiles[2];
    for (std::int32_t is_uv = 0; is_uv < 2; ++is_uv) {
        ntiles[is_uv] = restTilesInPlane(cm, is_uv);
    }

    assert(ntiles[1] <= ntiles[0]);

    // If the restoration unit dimensions are not multiples of
    // rsi->restoration_unit_size then some elements of the rusi array may be
    // left uninitialised when we reach copy_unit_info(...). This is not a
    // problem, as these elements are ignored later, but in order to quiet
    // Valgrind's warnings we initialise the array below.
    const std::size_t rusiBytes = sizeof(RestUnitSearchInfo) * static_cast<std::size_t>(ntiles[0]);
    std::memset(rusi_buf, 0, rusiBytes);

    RestSearchCtxt rsc;
    const std::int32_t plane_start = 0;
    const std::int32_t plane_end =
        ((cm->wnFilterCtrls.enabled && cm->wnFilterCtrls.useChroma) ||
            (cm->sgFilterCtrls.enabled && cm->sgFilterCtrls.useChroma))
        ? 2
        : 0;

    for (std::int32_t plane = plane_start; plane <= plane_end; ++plane) {
        // init rsc context for this plane
        rsc.cm = cm;
        rsc.x = x;
        rsc.plane = plane;
        rsc.rusi = rusi_buf;
        rsc.picNum = cm->pictureNumber;
        rsc.rusiPic = pcs->rusiPicture[plane];

        const std::int32_t plane_ntiles = ntiles[plane > 0];
        const restoration::RestorationType num_rtypes =
            (plane_ntiles > 1) ? restoration::RESTORE_TYPES : restoration::RESTORE_SWITCHABLE_TYPES;

        double best_cost = 0;
        restoration::RestorationType best_rtype = restoration::RESTORE_NONE;

        for (std::int32_t rest_type = 0; rest_type < num_rtypes; ++rest_type) {
            const restoration::RestorationType r = (restoration::RestorationType)rest_type;

            if ((force_restore_type_d != restoration::RESTORE_TYPES) && (r != restoration::RESTORE_NONE) &&
                (r != force_restore_type_d)) {
                continue;
            }

            if (plane) {
                // if current filter was not tested for chroma plane, do not check the cost
                if ((r == restoration::RESTORE_WIENER && !cm->wnFilterCtrls.useChroma) ||
                    (r == restoration::RESTORE_SGRPROJ && !cm->sgFilterCtrls.useChroma)) {
                    continue;
                }
            }

            const double cost = searchRestTypeFinish(&rsc, r);

            if (r == 0 || cost < best_cost) {
                best_cost = cost;
                best_rtype = r;
            }
        }
        cm->rstInfo[plane].frameRestorationType = best_rtype;
        if (force_restore_type_d != restoration::RESTORE_TYPES) {
            assert(best_rtype == force_restore_type_d || best_rtype == restoration::RESTORE_NONE);
        }

        if (best_rtype != restoration::RESTORE_NONE) {
            for (std::int32_t u = 0; u < plane_ntiles; ++u) {
                copyUnitInfo(best_rtype, &rusi_buf[u], &cm->rstInfo[plane].unitInfo[u]);
            }
        }
    }

    // if restoration performed for luma only, set chroma to RESTORE_NONE
    if (plane_end == 0) {
        pcs->rstInfo[1].frameRestorationType = restoration::RESTORE_NONE;
        pcs->rstInfo[2].frameRestorationType = restoration::RESTORE_NONE;
    }
}
// ---------------------------------------------------------------------------
// A8E RP9: restoration_seg_search.
// ---------------------------------------------------------------------------

// restoration_seg_search (restoration_pick.c:1474-:1556). 1:1; the mutex
// walls park - the single-threaded form runs (the A8D RestKernelWalls
// precedent).
void restorationSegSearch(std::int32_t* rst_tmpbuf, RestFrame* org_fts, const RestFrame* src,
    RestFrame* trial_frame_rst, RestSegPcs* pcs, RestCm* cm, const RestMb* x, std::uint32_t segment_index) {
    // RestSearchCtxt rsc; this context is specific for this segment
    RestSearchCtxt rsc;

    const std::int32_t plane_start = 0;
    const std::int32_t plane_end =
        ((cm->wnFilterCtrls.enabled && cm->wnFilterCtrls.useChroma) ||
            (cm->sgFilterCtrls.enabled && cm->sgFilterCtrls.useChroma))
        ? 2
        : 0;

    for (std::int32_t plane = plane_start; plane <= plane_end; ++plane) {
        RestUnitSearchInfo* rusi = pcs->rusiPicture[plane];

        initRscSeg(org_fts, src, cm, x, plane, rusi, trial_frame_rst, &rsc);

        rsc.tmpbuf = rst_tmpbuf;
        rsc.ssePart = pcs->ssePart;

        const std::int32_t highbd = rsc.cm->useHighbd;
        if (!pcs->restExtendFlag[plane]) {
            // Add additional padding to align 16 pixel in width to address uninitialized memory warning in sanitizer.
            // There is a width extension of 16 pixel alignment in wiener_filter_stripe for SIMD, it causes warning of
            // access uninitialized memory reported in "C" code path when pictures are downscaled and are not aligned.
            // For the unscaled pictures, there will be no additional padding added.
            const std::int32_t align16_pad = (rsc.planeWidth % 16) ? 16 - (rsc.planeWidth % 16) : 0;
            // The horizontal padding is increased by 1 to address an uninitialized memory access when
            // using the "C" code path.  In svt_aom_horz_scalar_product, where the wiener filter is applied to the pixels,
            // the right-edge pixels will need 3 padded pixels to perform a 7-tap filter. However, the filter is applied
            // over 8 (SUBPEL_TAPS) pixels, with the final 8th weight being zero. Therefore, the extra right-most pixel
            // will not affect the result, but will cause a sanitizer failure if not initialized.
            restoration::extendFrame(rsc.dgdBuffer,
                rsc.planeWidth,
                rsc.planeHeight,
                rsc.dgdStride,
                restoration::restorationBorder + 1 + align16_pad,
                restoration::restorationBorder,
                highbd);
            pcs->restExtendFlag[plane] = true;
        }

        foreachRestUnitInFrameSeg(rsc.cm,
            rsc.plane,
            &rscOnTile,
            &searchNorestoreSeg,
            &rsc,
            pcs->restSegmentsColumnCount,
            pcs->restSegmentsRowCount,
            segment_index);

        if (cm->wnFilterCtrls.enabled && (!plane || cm->wnFilterCtrls.useChroma)) {
            foreachRestUnitInFrameSeg(rsc.cm,
                rsc.plane,
                &rscOnTile,
                &searchWienerSeg,
                &rsc,
                pcs->restSegmentsColumnCount,
                pcs->restSegmentsRowCount,
                segment_index);
        }

        if (cm->sgFilterCtrls.enabled && (!plane || cm->sgFilterCtrls.useChroma)) {
            foreachRestUnitInFrameSeg(rsc.cm,
                rsc.plane,
                &rscOnTile,
                &searchSgrprojSeg,
                &rsc,
                pcs->restSegmentsColumnCount,
                pcs->restSegmentsRowCount,
                segment_index);
        }
    }
}



// ---------------------------------------------------------------------------
// CDEF-4b brick 1: restorationDriveFrame - the encode-loop wiring seam. The
// session hands the drive tight-stride recon; the bordered frames the drivers
// consume are built here. Structural oracle for now; the decode gate is
// CDEF-4d.
// ---------------------------------------------------------------------------

namespace {

// The strided byte SSE the search's sse_part wall consumes. l10 does not link
// the l14 PS1 surface, so the drive threads this local walker as pcs.ssePart
// (the ssePartStandIn semantics, minus the test recording).
std::int64_t driveSsePart(const RestFrame* a, const RestFrame* b, std::int32_t plane,
    std::int32_t hstart, std::int32_t width, std::int32_t vstart, std::int32_t height) {
    const std::uint8_t* pa = a->buf[plane];
    const std::uint8_t* pb = b->buf[plane];
    const std::int32_t stride = a->stride[plane > 0 ? 1 : 0];
    std::int64_t sse = 0;
    for (std::int32_t r = vstart; r < vstart + height; ++r)
        for (std::int32_t c = hstart; c < hstart + width; ++c) {
            const std::int32_t e = static_cast<std::int32_t>(pa[r * stride + c]) - pb[r * stride + c];
            sse += static_cast<std::int64_t>(e) * e;
        }
    return sse;
}

// The highbd SSE walker (svt_aom_highbd_get_{y,u,v}_sse_part): same strided
// sum of squared differences on real uint16 planes with element strides.
std::int64_t driveSsePartHighbd(const RestFrame* a, const RestFrame* b, std::int32_t plane,
    std::int32_t hstart, std::int32_t width, std::int32_t vstart, std::int32_t height) {
    const std::uint16_t* pa = reinterpret_cast<const std::uint16_t*>(a->buf[plane]);
    const std::uint16_t* pb = reinterpret_cast<const std::uint16_t*>(b->buf[plane]);
    const std::int32_t stride = a->stride[plane > 0 ? 1 : 0];
    std::int64_t sse = 0;
    for (std::int32_t r = vstart; r < vstart + height; ++r)
        for (std::int32_t c = hstart; c < hstart + width; ++c) {
            const std::int32_t e = static_cast<std::int32_t>(pa[r * stride + c]) - pb[r * stride + c];
            sse += static_cast<std::int64_t>(e) * e;
        }
    return sse;
}

// CDEF-4b brick 3: the apply walls. CopyFun is a plain function pointer, so
// the per-plane copy functions hardcode their plane and read the plane buffers
// from the DriveFrameBufs structs the drive passes as the opaque frame pointers
// (restoration.c:1158-:1160, :1219).
struct DriveFrameBufs {
    std::uint8_t* bufs[3];   // crop-region plane pointers
    std::int32_t strides[2]; // [is_uv]
    std::int32_t cropW[2];
    std::int32_t cropH[2];
    int highbd = 0;
};

void driveCopyPlane(void* srcP, void* dstP, int plane) {
    auto* s = static_cast<DriveFrameBufs*>(srcP);
    auto* d = static_cast<DriveFrameBufs*>(dstP);
    const int isUv = plane > 0;
    const std::int32_t w = d->cropW[isUv];
    const std::int32_t h = d->cropH[isUv];
    if (d->highbd) {
        auto* db = reinterpret_cast<std::uint16_t*>(d->bufs[plane]);
        auto* sb = reinterpret_cast<const std::uint16_t*>(s->bufs[plane]);
        for (std::int32_t r = 0; r < h; ++r)
            std::memcpy(db + (std::size_t)r * d->strides[isUv],
                        sb + (std::size_t)r * s->strides[isUv],
                        (std::size_t)w * sizeof(std::uint16_t));
    } else {
        for (std::int32_t r = 0; r < h; ++r)
            std::memcpy(d->bufs[plane] + (std::size_t)r * d->strides[isUv],
                        s->bufs[plane] + (std::size_t)r * s->strides[isUv], (std::size_t)w);
    }
}
void driveCopyY(void* src, void* dst) { driveCopyPlane(src, dst, 0); }
void driveCopyU(void* src, void* dst) { driveCopyPlane(src, dst, 1); }
void driveCopyV(void* src, void* dst) { driveCopyPlane(src, dst, 2); }

// the dst realloc alloc wall (restoration.c:1166-:1178): the drive
// pre-allocates the dst buffers (l10 has no frame allocator), so the wall is a
// no-op reporting success (named deviation: the reference's SVT realloc has no
// l10 counterpart).
std::int32_t driveReallocFrameBuffer(void* dst, std::int32_t width, std::int32_t height, std::int32_t subsamplingX,
    std::int32_t subsamplingY, std::int32_t useHighbitdepth, std::int32_t border, std::int32_t byteAlignment) {
    (void)dst;
    (void)width;
    (void)height;
    (void)subsamplingX;
    (void)subsamplingY;
    (void)useHighbitdepth;
    (void)border;
    (void)byteAlignment;
    return 0;
}

// FilterUnitFn is the 17-argument callback; the landed loopRestorationFilterUnit
// carries the trailing defaulted highbd_convolve (restoration.h:428), so it
// cannot be a FilterUnitFn directly. This adapter forwards with nullptr (the
// 8-bit path does not use the highbd convolve wall).
void driveFilterUnit(std::uint8_t needBounadaries, const restoration::RestorationTileLimits* limits,
    const restoration::RestorationUnitInfo* rui, const restoration::RestorationStripeBoundaries* rsb,
    restoration::RestorationLineBuffers* rlbs, const restoration::Av1PixelRect* tile_rect, std::int32_t tileStripe0,
    std::int32_t ssX, std::int32_t ssY, std::int32_t highbd, std::int32_t bitDepth, std::uint8_t* data8,
    std::int32_t stride, std::uint8_t* dst8, std::int32_t dstStride, std::int32_t* tmpbuf,
    std::int32_t optimizedLr) {
    restoration::HighbdWienerConvolveFn hbdConvolve = nullptr;
    if (highbd) hbdConvolve = &convolve::wienerConvolveAddSrcHighbd;
    restoration::loopRestorationFilterUnit(needBounadaries, limits, rui, rsb, rlbs, tile_rect, tileStripe0, ssX, ssY,
        highbd, bitDepth, data8, stride, dst8, dstStride, tmpbuf, optimizedLr, hbdConvolve);
}

} // namespace

// AOM_RESTORATION_FRAME_BORDER (reference restoration.h:29).
constexpr std::int32_t kAomRestorationFrameBorder = 32;
// RESTORATION_BORDER (reference restoration.h:64).
constexpr std::int32_t kRestorationBorder = 3;
// num_planes (restoration.c:1157, av1_num_planes(cm)).
constexpr std::int32_t kNumPlanes = 3;

bool restorationDriveFrame(std::uint8_t* reconY, std::uint8_t* reconU, std::uint8_t* reconV,
    const std::uint8_t* inputY, const std::uint8_t* inputU, const std::uint8_t* inputV,
    std::int32_t strideY, std::int32_t strideU, std::int32_t strideV, std::int32_t width,
    std::int32_t height, RestSegPcs* outPcs, std::int32_t outType[3],
    restoration::RestorationInfo* outRsi, restoration::RestorationUnitInfo* outUnitInfo,
    const std::uint8_t* preFilteredY, const std::uint8_t* preFilteredU,
    const std::uint8_t* preFilteredV, int monochrome, int chroma444,
    int chroma422) {
    const std::int32_t cw = chroma444 ? width : width / 2; // 4:4:4 or 4:2:0/4:2:2 chroma
    const std::int32_t ch = (chroma444 || chroma422) ? height : height / 2;
    if (width <= 0 || height <= 0) return false;
    const std::int32_t unitsCols = (width + 63) / 64;
    const std::int32_t unitsRows = (height + 63) / 64;
    const std::int32_t units = unitsCols * unitsRows;
    const std::int32_t pad = 8; // bordered margin each side, >= the search's
                                // RESTORATION_BORDER + 1 + align16 extension

    // Bordered copies of the recon: org_fts (the frame to show, whose borders
    // the search extends) + src (the source) + a zeroed trial.
    std::vector<std::uint8_t> orgY, srcY, trialY, orgU, srcU, trialU, orgV, srcV, trialV;
    const std::int32_t strideL = width + 2 * pad;
    const std::int32_t strideC = cw + 2 * pad;
    auto fill = [&](const std::uint8_t* recon, std::int32_t reconStride, std::int32_t w,
        std::int32_t h, std::int32_t st, std::vector<std::uint8_t>& dst) {
        dst.assign((std::size_t)st * (h + 2 * pad), 0);
        std::uint8_t* f = dst.data() + (std::size_t)pad * st + pad;
        for (std::int32_t r = 0; r < h; ++r)
            for (std::int32_t c = 0; c < w; ++c)
                f[(std::size_t)r * st + c] = recon[(std::size_t)r * reconStride + c];
    };
    auto framePtr = [&](std::vector<std::uint8_t>& v, std::int32_t st) {
        return v.data() + (std::size_t)pad * st + pad;
    };
    // org_fts (the frame to show) is the recon; src (the distortion target the
    // filters recover toward) is the input (rest_process.c:305-:310).
    fill(reconY, strideY, width, height, strideL, orgY);
    fill(inputY, strideY, width, height, strideL, srcY);
    if (!monochrome) {
        fill(reconU, strideU, cw, ch, strideC, orgU);
        fill(inputU, strideU, cw, ch, strideC, srcU);
        fill(reconV, strideV, cw, ch, strideC, orgV);
        fill(inputV, strideV, cw, ch, strideC, srcV);
    } else {
        orgU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        srcU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        orgV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        srcV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
    }
    trialY.assign((std::size_t)strideL * (height + 2 * pad), 0);
    trialU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
    trialV.assign((std::size_t)strideC * (ch + 2 * pad), 0);

    // The common config (the A8E carrier template, 8-bit 4:2:0 intra).
    RestCm cm{};
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = monochrome ? 0 : 1;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.useChroma = monochrome ? 0 : 1;
    cm.sgFilterCtrls.startEp[0] = 0;
    cm.sgFilterCtrls.endEp[0] = 3;
    cm.sgFilterCtrls.epInc[0] = 1;
    cm.sgFilterCtrls.refine[0] = 1;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 0;
    cm.wnFilterCtrls.useRefinement = 0;
    cm.frameIsIntraOnly = 1;
    cm.frmSize.frameHeight = static_cast<std::uint16_t>(height);
    cm.frmSize.superresUpscaledWidth = static_cast<std::uint16_t>(width);
    cm.rstInfo[0].unitsPerTile = units;
    cm.rstInfo[0].horzUnitsPerTile = unitsCols;
    cm.rstInfo[0].vertUnitsPerTile = unitsRows;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.rstInfo[1] = cm.rstInfo[0];
    cm.rstInfo[2] = cm.rstInfo[0];
    // Real boundary buffers sized like the reference's allocRestorationBuffers
    // (restoration.c:1684-:1732): num_stripes = (ext_h + 63) / 64 for a single
    // tile row, buf_size = num_stripes * stride * CTX_VERT << 1 per plane.
    // The contents are saved from the recon frame before the filter runs.
    const std::int32_t mi_h_calc = (height + restoration::miSize - 1) >> restoration::miSizeLog2;
    const std::int32_t ext_h_calc = restoration::restorationUnitOffset + (mi_h_calc << restoration::miSizeLog2);
    const std::int32_t num_stripes = (ext_h_calc + 63) / 64;
    const std::int32_t luma_stride = restoration::alignPowerOfTwo(width + 2 * restoration::restorationExtraHorz, 5);
    const std::int32_t chroma_stride = restoration::alignPowerOfTwo(cw + 2 * restoration::restorationExtraHorz, 5);
    const std::size_t luma_buf_bytes = (std::size_t)num_stripes * luma_stride * restoration::restorationCtxVert * 2;
    const std::size_t chroma_buf_bytes = (std::size_t)num_stripes * chroma_stride * restoration::restorationCtxVert * 2;
    std::vector<std::uint8_t> bndYAbove(luma_buf_bytes, 0), bndYBelow(luma_buf_bytes, 0);
    std::vector<std::uint8_t> bndUAbove(chroma_buf_bytes, 0), bndUBelow(chroma_buf_bytes, 0);
    std::vector<std::uint8_t> bndVAbove(chroma_buf_bytes, 0), bndVBelow(chroma_buf_bytes, 0);
    cm.rstInfo[0].boundaries.stripe_boundary_stride = luma_stride;
    cm.rstInfo[0].boundaries.stripe_boundary_above = bndYAbove.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bndYBelow.data();
    cm.rstInfo[1].boundaries.stripe_boundary_stride = chroma_stride;
    cm.rstInfo[1].boundaries.stripe_boundary_above = bndUAbove.data();
    cm.rstInfo[1].boundaries.stripe_boundary_below = bndUBelow.data();
    cm.rstInfo[2].boundaries.stripe_boundary_stride = chroma_stride;
    cm.rstInfo[2].boundaries.stripe_boundary_above = bndVAbove.data();
    cm.rstInfo[2].boundaries.stripe_boundary_below = bndVBelow.data();
    // the finish search's copy_unit_info writes the winner into rst_info
    // .unit_info (restoration_pick.c:1811); one unit per plane at unit size 64.
    std::vector<restoration::RestorationUnitInfo> unitInfos[3];
    for (std::int32_t p = 0; p < 3; ++p) {
        unitInfos[p].resize(static_cast<std::size_t>(units));
        cm.rstInfo[p].unitInfo = unitInfos[p].data();
    }

    RestFrame orgFts{}, srcF{}, trialF{};
    orgFts.buf[0] = framePtr(orgY, strideL);
    orgFts.buf[1] = framePtr(orgU, strideC);
    orgFts.buf[2] = framePtr(orgV, strideC);
    orgFts.stride[0] = strideL;
    orgFts.stride[1] = strideC;
    orgFts.cropWidth[0] = width;
    orgFts.cropWidth[1] = cw;
    orgFts.cropHeight[0] = height;
    orgFts.cropHeight[1] = ch;
    srcF.buf[0] = framePtr(srcY, strideL);
    srcF.buf[1] = framePtr(srcU, strideC);
    srcF.buf[2] = framePtr(srcV, strideC);
    srcF.stride[0] = strideL;
    srcF.stride[1] = strideC;
    srcF.cropWidth[0] = width;
    srcF.cropWidth[1] = cw;
    srcF.cropHeight[0] = height;
    srcF.cropHeight[1] = ch;
    trialF.buf[0] = framePtr(trialY, strideL);
    trialF.buf[1] = framePtr(trialU, strideC);
    trialF.buf[2] = framePtr(trialV, strideC);
    trialF.stride[0] = strideL;
    trialF.stride[1] = strideC;
    cm.frameToShow = &orgFts;

    RestSegPcs pcs{};
    std::vector<RestUnitSearchInfo> rusiPic[3];
    for (std::int32_t p = 0; p < 3; ++p) {
        rusiPic[p].resize(static_cast<std::size_t>(units));
        pcs.rusiPicture[p] = rusiPic[p].data();
    }
    pcs.ssePart = &driveSsePart;
    pcs.restExtendFlag[0] = pcs.restExtendFlag[1] = pcs.restExtendFlag[2] = false;
    // Single search segment: segment 0 covers every restoration unit of each
    // plane. (The previous unitsCols x unitsRows segmentation only searched
    // segment 0 and left the remaining units unsearched; for partial-edge
    // chroma planes with fewer units than luma it also pushed the unit walk
    // past the plane's last unit - ASan heap-buffer-overflow in
    // searchNorestoreSeg at 4:2:0 128x96.) The remaining search is the same
    // single-segment configuration SVT uses for PARALLEL_LEVEL_1.
    pcs.restSegmentsColumnCount = 1;
    pcs.restSegmentsRowCount = 1;

    RestMb mb{};
    std::vector<std::int32_t> tmpbuf(2 * restoration::restorationUnitpelsMax, 0);

    restorationSegSearch(tmpbuf.data(), &orgFts, &srcF, &trialF, &pcs, &cm, &mb, 0);

    // CDEF-4b brick 2: the finish search (rest_process.c:339). It reads the
    // seg search's per-unit results out of rusi_picture and picks the
    // per-plane winner over NONE/WIENER/SGRPROJ into rst_info
    // .frame_restoration_type (restoration_pick.c:1561-:1646).
    RestFinishPcs finishPcs{};
    std::vector<RestUnitSearchInfo> rusiBuf(static_cast<std::size_t>(units));
    for (std::int32_t p = 0; p < 3; ++p) finishPcs.rusiPicture[p] = rusiPic[p].data();
    restFinishSearch(&finishPcs, &cm, &mb, rusiBuf.data());

    // CDEF-4b brick 3: the apply (rest_process.c:346). Build the frame-walker
    // walls and run loopRestorationFilterFrame over the recon. The dst buffers
    // are pre-allocated (the realloc wall is a no-op); the frame buffers are
    // fresh bordered copies of the recon; the per-plane copy funs write the
    // filtered dst back into the frame buffers; the filtered crop regions are
    // then written back over the tight-stride recon (the reference's
    // frame_to_show in-place semantics).
    {
        const std::int32_t dstPad = kAomRestorationFrameBorder; // 32, restoration.c:1172
        const std::int32_t dstStrideL = width + 2 * dstPad;
        const std::int32_t dstStrideC = cw + 2 * dstPad;
        std::vector<std::uint8_t> dstY((std::size_t)dstStrideL * (height + 2 * dstPad), 0);
        std::vector<std::uint8_t> dstU((std::size_t)dstStrideC * (ch + 2 * dstPad), 0);
        std::vector<std::uint8_t> dstV((std::size_t)dstStrideC * (ch + 2 * dstPad), 0);
        std::vector<std::uint8_t> appY, appU, appV; // fresh bordered recon copies
        fill(reconY, strideY, width, height, strideL, appY);
        if (!monochrome) {
            fill(reconU, strideU, cw, ch, strideC, appU);
            fill(reconV, strideV, cw, ch, strideC, appV);
        } else {
            appU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
            appV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        }

        // Save the stripe boundary lines from the recon frame before the filter
        // runs (reference cdef_process.c:734 / restoration.c:1667). The save
        // reads the SAME bordered recon copies the filter reads from.
        // The internal stripe boundaries are saved from the PRE-CDEF recon
        // (the deblocked context, dlf_process.c:134); the frame-edge boundaries
        // from the CDEF'd recon (cdef_process.c:734).
        restoration::SaverCm saverCm{};
        saverCm.frameWidth = static_cast<std::uint16_t>(width);
        saverCm.frameHeight = static_cast<std::uint16_t>(height);
        saverCm.superresUpscaledWidth = static_cast<std::uint16_t>(width);
        saverCm.superresDenominator = 0;
        saverCm.subsamplingX = chroma444 ? 0 : 1;
        saverCm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
        saverCm.bitDepth = 8;
        saverCm.useHighbd = 0;
        restoration::RestorationStripeBoundaries* bnds[3] = {
            &cm.rstInfo[0].boundaries, &cm.rstInfo[1].boundaries, &cm.rstInfo[2].boundaries};
        // Internal stripe boundaries: deblocked context (after_cdef = 0).
        // The reference saves these BEFORE CDEF runs (dlf_process.c:134), so
        // the save reads the deblocked recon, NOT the CDEF'd one.
        if (preFilteredY != nullptr) {
            std::vector<std::uint8_t> preY, preU, preV;
            fill(preFilteredY, strideY, width, height, strideL, preY);
            if (!monochrome) {
                fill(preFilteredU, strideU, cw, ch, strideC, preU);
                fill(preFilteredV, strideV, cw, ch, strideC, preV);
            } else {
                preU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
                preV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
            }
            restoration::SaverFrame preFrame{};
            preFrame.buf[0] = framePtr(preY, strideL);
            preFrame.buf[1] = framePtr(preU, strideC);
            preFrame.buf[2] = framePtr(preV, strideC);
            preFrame.stride[0] = strideL;
            preFrame.stride[1] = strideC;
            preFrame.stride[2] = strideC;
            preFrame.cropWidth[0] = width;
            preFrame.cropWidth[1] = cw;
            preFrame.cropHeight[0] = height;
            preFrame.cropHeight[1] = ch;
            restoration::loopRestorationSaveBoundaryLines(&preFrame, &saverCm, 0, bnds, nullptr);
        } else {
            restoration::SaverFrame cdefFrame{};
            cdefFrame.buf[0] = framePtr(appY, strideL);
            cdefFrame.buf[1] = framePtr(appU, strideC);
            cdefFrame.buf[2] = framePtr(appV, strideC);
            cdefFrame.stride[0] = strideL;
            cdefFrame.stride[1] = strideC;
            cdefFrame.stride[2] = strideC;
            cdefFrame.cropWidth[0] = width;
            cdefFrame.cropWidth[1] = cw;
            cdefFrame.cropHeight[0] = height;
            cdefFrame.cropHeight[1] = ch;
            restoration::loopRestorationSaveBoundaryLines(&cdefFrame, &saverCm, 0, bnds, nullptr);
        }
        // Frame-edge boundaries: CDEF context (after_cdef = 1), matching
        // cdef_process.c:734 in the reference. Overwrites only the frame
        // edges; the internal boundaries from the first call stay intact.
        {
            restoration::SaverFrame cdefFrame{};
            cdefFrame.buf[0] = framePtr(appY, strideL);
            cdefFrame.buf[1] = framePtr(appU, strideC);
            cdefFrame.buf[2] = framePtr(appV, strideC);
            cdefFrame.stride[0] = strideL;
            cdefFrame.stride[1] = strideC;
            cdefFrame.stride[2] = strideC;
            cdefFrame.cropWidth[0] = width;
            cdefFrame.cropWidth[1] = cw;
            cdefFrame.cropHeight[0] = height;
            cdefFrame.cropHeight[1] = ch;
            restoration::loopRestorationSaveBoundaryLines(&cdefFrame, &saverCm, 1, bnds, nullptr);
        }

        DriveFrameBufs dstBufs{}, frameBufs{};
        dstBufs.bufs[0] = dstY.data() + (std::size_t)dstPad * dstStrideL + dstPad;
        dstBufs.bufs[1] = dstU.data() + (std::size_t)dstPad * dstStrideC + dstPad;
        dstBufs.bufs[2] = dstV.data() + (std::size_t)dstPad * dstStrideC + dstPad;
        dstBufs.strides[0] = dstStrideL;
        dstBufs.strides[1] = dstStrideC;
        dstBufs.cropW[0] = width;
        dstBufs.cropW[1] = cw;
        dstBufs.cropH[0] = height;
        dstBufs.cropH[1] = ch;
        frameBufs.bufs[0] = framePtr(appY, strideL);
        frameBufs.bufs[1] = framePtr(appU, strideC);
        frameBufs.bufs[2] = framePtr(appV, strideC);
        frameBufs.strides[0] = strideL;
        frameBufs.strides[1] = strideC;
        frameBufs.cropW[0] = width;
        frameBufs.cropW[1] = cw;
        frameBufs.cropH[0] = height;
        frameBufs.cropH[1] = ch;

        RestFrameWalkerWalls w{};
        w.cm = &cm;
        w.rstFrame = &dstBufs;
        w.rstFrameBuffers[0] = dstBufs.bufs[0];
        w.rstFrameBuffers[1] = dstBufs.bufs[1];
        w.rstFrameBuffers[2] = dstBufs.bufs[2];
        w.rstFrameStrides[0] = dstStrideL;
        w.rstFrameStrides[1] = dstStrideC;
        w.frame = &frameBufs;
        w.frameBuffers[0] = frameBufs.bufs[0];
        w.frameBuffers[1] = frameBufs.bufs[1];
        w.frameBuffers[2] = frameBufs.bufs[2];
        w.frameStrides[0] = strideL;
        w.frameStrides[1] = strideC;
        w.cropWidths[0] = width;
        w.cropWidths[1] = cw;
        w.cropHeights[0] = height;
        w.cropHeights[1] = ch;
        w.byteAlignment = 0;
        w.rstTmpbuf = tmpbuf.data();
        w.optimizedLr = 0;
        w.reallocFrameBuffer = &driveReallocFrameBuffer;
        w.copyFun[0] = &driveCopyY;
        w.copyFun[1] = &driveCopyU;
        w.copyFun[2] = &driveCopyV;
        w.filterUnit = &driveFilterUnit;
        w.forEachRestUnit = &foreachRestUnitInFrame;

        loopRestorationFilterFrame(tmpbuf.data(), w);

        // write the filtered crop regions back over the tight-stride recon.
        auto writeBack = [&](std::vector<std::uint8_t>& src, std::int32_t srcStride, std::uint8_t* out,
            std::int32_t outStride, std::int32_t bw, std::int32_t bh) {
            const std::uint8_t* f = src.data() + (std::size_t)pad * srcStride + pad;
            for (std::int32_t r = 0; r < bh; ++r)
                for (std::int32_t c = 0; c < bw; ++c)
                    out[(std::size_t)r * outStride + c] = f[(std::size_t)r * srcStride + c];
        };
        writeBack(appY, strideL, reconY, strideY, width, height);
        if (!monochrome) {
            writeBack(appU, strideC, reconU, strideU, cw, ch);
            writeBack(appV, strideC, reconV, strideV, cw, ch);
        }
    }

    // Report the structural result: the extend flags the search set + the
    // per-plane restoration type.
    outPcs->restExtendFlag[0] = pcs.restExtendFlag[0];
    outPcs->restExtendFlag[1] = pcs.restExtendFlag[1];
    outPcs->restExtendFlag[2] = pcs.restExtendFlag[2];
    for (std::int32_t p = 0; p < 3; ++p)
        outType[p] = static_cast<std::int32_t>(cm.rstInfo[p].frameRestorationType);

    // CDEF-4d: copy the search's per-plane result out for the emission feed.
    // One unit per 64x64 cell (plane-major outUnitInfo[3*units]); each copied
    // rsi's unit_info pointer is re-pointed at the caller's storage so it
    // outlives this frame's locals. The copied boundaries pointers still name
    // this frame's stripe-boundary scratch; nothing on the emission path reads
    // them (named deviation).
    if (outRsi != nullptr && outUnitInfo != nullptr) {
        for (std::int32_t p = 0; p < 3; ++p) {
            outRsi[p] = cm.rstInfo[p];
            for (std::int32_t u = 0; u < units; ++u)
                outUnitInfo[p * units + u] = cm.rstInfo[p].unitInfo[u];
            outRsi[p].unitInfo = &outUnitInfo[p * units];
        }
    }
    return true;
}

// Full high-bit-depth restoration search: the pinned reference's normal build
// has CONFIG_ENABLE_HIGH_BIT_DEPTH=1, so the search runs on the real bitDepth
// planes with the highbd stats (Wiener), highbd pixel-projection error (SGR),
// highbd SSE walker and highbd trial filtering, then the selected coefficients
// are applied to the real planes by restorationDriveFrameHighbd below.
static bool restorationSearchFrameHbd(
    const std::uint16_t* reconY, const std::uint16_t* reconU,
    const std::uint16_t* reconV, const std::uint16_t* inputY,
    const std::uint16_t* inputU, const std::uint16_t* inputV,
    std::int32_t strideY, std::int32_t strideU, std::int32_t strideV,
    std::int32_t width, std::int32_t height, RestSegPcs* outPcs,
    std::int32_t outType[3], restoration::RestorationInfo* outRsi,
    restoration::RestorationUnitInfo* outUnitInfo, int monochrome,
    int chroma444, int chroma422, int bitDepth) {
    if (width <= 0 || height <= 0) return false;
    if (reconY == nullptr || inputY == nullptr) return false;
    const std::int32_t cw = chroma444 ? width : width / 2;
    const std::int32_t ch = (chroma444 || chroma422) ? height : height / 2;
    if (!monochrome && (reconU == nullptr || reconV == nullptr || inputU == nullptr ||
                        inputV == nullptr))
        return false;
    const std::int32_t unitsCols = (width + 63) / 64;
    const std::int32_t unitsRows = (height + 63) / 64;
    const std::int32_t units = unitsCols * unitsRows;
    const std::int32_t pad = 8;

    std::vector<std::uint16_t> orgY, srcY, trialY, orgU, srcU, trialU, orgV, srcV, trialV;
    const std::int32_t strideL = width + 2 * pad;
    const std::int32_t strideC = cw + 2 * pad;
    auto fill = [&](const std::uint16_t* recon, std::int32_t reconStride, std::int32_t w,
        std::int32_t h, std::int32_t st, std::vector<std::uint16_t>& dst) {
        dst.assign((std::size_t)st * (h + 2 * pad), 0);
        std::uint16_t* f = dst.data() + (std::size_t)pad * st + pad;
        for (std::int32_t r = 0; r < h; ++r)
            for (std::int32_t c = 0; c < w; ++c)
                f[(std::size_t)r * st + c] = recon[(std::size_t)r * reconStride + c];
    };
    auto framePtr = [&](std::vector<std::uint16_t>& v, std::int32_t st) -> std::uint8_t* {
        return reinterpret_cast<std::uint8_t*>(v.data() + (std::size_t)pad * st + pad);
    };
    fill(reconY, strideY, width, height, strideL, orgY);
    fill(inputY, strideY, width, height, strideL, srcY);
    if (!monochrome) {
        fill(reconU, strideU, cw, ch, strideC, orgU);
        fill(inputU, strideU, cw, ch, strideC, srcU);
        fill(reconV, strideV, cw, ch, strideC, orgV);
        fill(inputV, strideV, cw, ch, strideC, srcV);
    } else {
        orgU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        srcU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        orgV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
        srcV.assign((std::size_t)strideC * (ch + 2 * pad), 0);
    }
    trialY.assign((std::size_t)strideL * (height + 2 * pad), 0);
    trialU.assign((std::size_t)strideC * (ch + 2 * pad), 0);
    trialV.assign((std::size_t)strideC * (ch + 2 * pad), 0);

    RestCm cm{};
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
    cm.bitDepth = bitDepth;
    cm.useHighbd = 1;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = monochrome ? 0 : 1;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.useChroma = monochrome ? 0 : 1;
    cm.sgFilterCtrls.startEp[0] = 0;
    cm.sgFilterCtrls.endEp[0] = 3;
    cm.sgFilterCtrls.epInc[0] = 1;
    cm.sgFilterCtrls.refine[0] = 1;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 0;
    cm.wnFilterCtrls.useRefinement = 0;
    cm.frameIsIntraOnly = 1;
    cm.frmSize.frameHeight = static_cast<std::uint16_t>(height);
    cm.frmSize.superresUpscaledWidth = static_cast<std::uint16_t>(width);
    cm.rstInfo[0].unitsPerTile = units;
    cm.rstInfo[0].horzUnitsPerTile = unitsCols;
    cm.rstInfo[0].vertUnitsPerTile = unitsRows;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.rstInfo[1] = cm.rstInfo[0];
    cm.rstInfo[2] = cm.rstInfo[0];
    const std::int32_t mi_h_calc = (height + restoration::miSize - 1) >> restoration::miSizeLog2;
    const std::int32_t ext_h_calc =
        restoration::restorationUnitOffset + (mi_h_calc << restoration::miSizeLog2);
    const std::int32_t num_stripes = (ext_h_calc + 63) / 64;
    const std::int32_t luma_stride =
        restoration::alignPowerOfTwo(width + 2 * restoration::restorationExtraHorz, 5);
    const std::int32_t chroma_stride =
        restoration::alignPowerOfTwo(cw + 2 * restoration::restorationExtraHorz, 5);
    // Boundary buffers sized for uint16 samples (bytes = elements * 2), like
    // the HBD apply path below. The search does not read them
    // (useBoundariesInRestSearch is 0).
    const std::size_t luma_buf_bytes =
        (std::size_t)num_stripes * luma_stride * restoration::restorationCtxVert * 4;
    const std::size_t chroma_buf_bytes =
        (std::size_t)num_stripes * chroma_stride * restoration::restorationCtxVert * 4;
    std::vector<std::uint8_t> bndYAbove(luma_buf_bytes, 0), bndYBelow(luma_buf_bytes, 0);
    std::vector<std::uint8_t> bndUAbove(chroma_buf_bytes, 0), bndUBelow(chroma_buf_bytes, 0);
    std::vector<std::uint8_t> bndVAbove(chroma_buf_bytes, 0), bndVBelow(chroma_buf_bytes, 0);
    cm.rstInfo[0].boundaries.stripe_boundary_stride = luma_stride;
    cm.rstInfo[0].boundaries.stripe_boundary_above = bndYAbove.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bndYBelow.data();
    cm.rstInfo[1].boundaries.stripe_boundary_stride = chroma_stride;
    cm.rstInfo[1].boundaries.stripe_boundary_above = bndUAbove.data();
    cm.rstInfo[1].boundaries.stripe_boundary_below = bndUBelow.data();
    cm.rstInfo[2].boundaries.stripe_boundary_stride = chroma_stride;
    cm.rstInfo[2].boundaries.stripe_boundary_above = bndVAbove.data();
    cm.rstInfo[2].boundaries.stripe_boundary_below = bndVBelow.data();
    std::vector<restoration::RestorationUnitInfo> unitInfos[3];
    for (std::int32_t p = 0; p < 3; ++p) {
        unitInfos[p].resize(static_cast<std::size_t>(units));
        cm.rstInfo[p].unitInfo = unitInfos[p].data();
    }

    RestFrame orgFts{}, srcF{}, trialF{};
    orgFts.buf[0] = framePtr(orgY, strideL);
    orgFts.buf[1] = framePtr(orgU, strideC);
    orgFts.buf[2] = framePtr(orgV, strideC);
    orgFts.stride[0] = strideL;
    orgFts.stride[1] = strideC;
    orgFts.cropWidth[0] = width;
    orgFts.cropWidth[1] = cw;
    orgFts.cropHeight[0] = height;
    orgFts.cropHeight[1] = ch;
    srcF.buf[0] = framePtr(srcY, strideL);
    srcF.buf[1] = framePtr(srcU, strideC);
    srcF.buf[2] = framePtr(srcV, strideC);
    srcF.stride[0] = strideL;
    srcF.stride[1] = strideC;
    srcF.cropWidth[0] = width;
    srcF.cropWidth[1] = cw;
    srcF.cropHeight[0] = height;
    srcF.cropHeight[1] = ch;
    trialF.buf[0] = framePtr(trialY, strideL);
    trialF.buf[1] = framePtr(trialU, strideC);
    trialF.buf[2] = framePtr(trialV, strideC);
    trialF.stride[0] = strideL;
    trialF.stride[1] = strideC;
    cm.frameToShow = &orgFts;

    RestSegPcs pcs{};
    std::vector<RestUnitSearchInfo> rusiPic[3];
    for (std::int32_t p = 0; p < 3; ++p) {
        rusiPic[p].resize(static_cast<std::size_t>(units));
        pcs.rusiPicture[p] = rusiPic[p].data();
    }
    pcs.ssePart = &driveSsePartHighbd;
    pcs.restExtendFlag[0] = pcs.restExtendFlag[1] = pcs.restExtendFlag[2] = false;
    pcs.restSegmentsColumnCount = 1;
    pcs.restSegmentsRowCount = 1;

    RestMb mb{};
    std::vector<std::int32_t> tmpbuf(2 * restoration::restorationUnitpelsMax, 0);
    restorationSegSearch(tmpbuf.data(), &orgFts, &srcF, &trialF, &pcs, &cm, &mb, 0);

    RestFinishPcs finishPcs{};
    std::vector<RestUnitSearchInfo> rusiBuf(static_cast<std::size_t>(units));
    for (std::int32_t p = 0; p < 3; ++p) finishPcs.rusiPicture[p] = rusiPic[p].data();
    restFinishSearch(&finishPcs, &cm, &mb, rusiBuf.data());

    if (outPcs != nullptr) {
        outPcs->restExtendFlag[0] = pcs.restExtendFlag[0];
        outPcs->restExtendFlag[1] = pcs.restExtendFlag[1];
        outPcs->restExtendFlag[2] = pcs.restExtendFlag[2];
    }
    for (std::int32_t p = 0; p < 3; ++p)
        outType[p] = static_cast<std::int32_t>(cm.rstInfo[p].frameRestorationType);
    if (outRsi != nullptr && outUnitInfo != nullptr) {
        for (std::int32_t p = 0; p < 3; ++p) {
            outRsi[p] = cm.rstInfo[p];
            for (std::int32_t u = 0; u < units; ++u)
                outUnitInfo[p * units + u] = cm.rstInfo[p].unitInfo[u];
            outRsi[p].unitInfo = &outUnitInfo[p * units];
        }
    }
    return true;
}

bool restorationDriveFrameHighbd(std::uint16_t* reconY, std::uint16_t* reconU,
    std::uint16_t* reconV, const std::uint16_t* inputY, const std::uint16_t* inputU,
    const std::uint16_t* inputV, std::int32_t strideY, std::int32_t strideU,
    std::int32_t strideV, std::int32_t width, std::int32_t height, RestSegPcs* outPcs,
    std::int32_t outType[3], restoration::RestorationInfo* outRsi,
    restoration::RestorationUnitInfo* outUnitInfo, int monochrome, const std::uint16_t* preFilteredY, const std::uint16_t* preFilteredU, const std::uint16_t* preFilteredV, int chroma444, int chroma422, int bitDepth) {
    if (width <= 0 || height <= 0) return false;
    if (reconY == nullptr || inputY == nullptr) return false;
    const std::int32_t cw = chroma444 ? width : width / 2;
    const std::int32_t ch = (chroma444 || chroma422) ? height : height / 2;
    if (!monochrome && (reconU == nullptr || reconV == nullptr || inputU == nullptr ||
                           inputV == nullptr))
        return false;
    const std::int32_t unitsCols = (width + 63) / 64;
    const std::int32_t unitsRows = (height + 63) / 64;
    const std::int32_t units = unitsCols * unitsRows;
    // Full high-bit-depth search on the real bitDepth planes; the selected
    // coefficients are then applied to the real bitDepth planes below.
    RestSegPcs pcs8{};
    std::int32_t type8[3] = {0, 0, 0};
    restoration::RestorationInfo rsi8[3]{};
    std::vector<restoration::RestorationUnitInfo> unitInfo8((std::size_t)3 * units);
    if (!restorationSearchFrameHbd(reconY, monochrome ?
nullptr : reconU, monochrome ?
nullptr : reconV,
            inputY, monochrome ?
nullptr : inputU, monochrome ?
nullptr : inputV, strideY, strideU, strideV,
            width, height, &pcs8, type8, rsi8, unitInfo8.data(), monochrome, chroma444,
            chroma422, bitDepth))
        return false;
    if (outPcs != nullptr) *outPcs = pcs8;
    for (std::int32_t p = 0; p < 3; ++p) {
        outType[p] = type8[p];
        if (outRsi != nullptr) {
            outRsi[p] = rsi8[p];
            outRsi[p].boundaries = restoration::RestorationStripeBoundaries{};
        }
        if (outUnitInfo != nullptr)
            for (std::int32_t u = 0; u < units; ++u)
                outUnitInfo[p * units + u] = unitInfo8[p * units + u];
    }
    if (outRsi != nullptr && outUnitInfo != nullptr)
        for (std::int32_t p = 0; p < 3; ++p) outRsi[p].unitInfo = &outUnitInfo[p * units];

    bool anyRestore = false;
    for (std::int32_t p = 0; p < 3; ++p)
        if (type8[p] != 0) anyRestore = true;
    if (!anyRestore) return true;

    const std::int32_t pad = 8;
    const std::int32_t strideL = width + 2 * pad;
    const std::int32_t strideC = cw + 2 * pad;
    std::vector<std::uint16_t> appY((std::size_t)strideL * (height + 2 * pad), 0);
    std::vector<std::uint16_t> appU((std::size_t)strideC * (ch + 2 * pad), 0);
    std::vector<std::uint16_t> appV((std::size_t)strideC * (ch + 2 * pad), 0);
    for (std::int32_t r = 0; r < height; ++r)
        for (std::int32_t c = 0; c < width; ++c)
            appY[(std::size_t)(r + pad) * strideL + c + pad] =
                reconY[(std::size_t)r * strideY + c];
    if (!monochrome) {
        for (std::int32_t r = 0; r < ch; ++r)
            for (std::int32_t c = 0; c < cw; ++c) {
                appU[(std::size_t)(r + pad) * strideC + c + pad] =
                    reconU[(std::size_t)r * strideU + c];
                appV[(std::size_t)(r + pad) * strideC + c + pad] =
                    reconV[(std::size_t)r * strideV + c];
            }
    }

    RestCm cm{};
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
    cm.bitDepth = bitDepth;
    cm.useHighbd = 1;
    cm.frameIsIntraOnly = 1;
    cm.frmSize.frameHeight = static_cast<std::uint16_t>(height);
    cm.frmSize.superresUpscaledWidth = static_cast<std::uint16_t>(width);

    const std::int32_t mi_h_calc =
        (height + restoration::miSize - 1) >> restoration::miSizeLog2;
    const std::int32_t ext_h_calc =
        restoration::restorationUnitOffset + (mi_h_calc << restoration::miSizeLog2);
    const std::int32_t num_stripes = (ext_h_calc + 63) / 64;
    const std::int32_t luma_stride =
        restoration::alignPowerOfTwo(width + 2 * restoration::restorationExtraHorz, 5);
    const std::int32_t chroma_stride =
        restoration::alignPowerOfTwo(cw + 2 * restoration::restorationExtraHorz, 5);
    const std::size_t luma_buf_bytes =
        (std::size_t)num_stripes * luma_stride * restoration::restorationCtxVert * 4;
    const std::size_t chroma_buf_bytes =
        (std::size_t)num_stripes * chroma_stride * restoration::restorationCtxVert * 4;
    std::vector<std::uint8_t> bndYAbove(luma_buf_bytes, 0), bndYBelow(luma_buf_bytes, 0);
    std::vector<std::uint8_t> bndUAbove(chroma_buf_bytes, 0), bndUBelow(chroma_buf_bytes, 0);
    std::vector<std::uint8_t> bndVAbove(chroma_buf_bytes, 0), bndVBelow(chroma_buf_bytes, 0);
    for (std::int32_t p = 0; p < 3; ++p) {
        cm.rstInfo[p] = rsi8[p];
        cm.rstInfo[p].unitInfo = &unitInfo8[p * units];
        cm.rstInfo[p].boundaries.stripe_boundary_stride = (p == 0) ?
luma_stride : chroma_stride;
        cm.rstInfo[p].boundaries.stripe_boundary_above =
            (p == 0) ?
bndYAbove.data() : (p == 1) ?
bndUAbove.data() : bndVAbove.data();
        cm.rstInfo[p].boundaries.stripe_boundary_below =
            (p == 0) ?
bndYBelow.data() : (p == 1) ?
bndUBelow.data() : bndVBelow.data();
    }
    restoration::SaverCm saverCm{};
    saverCm.frameWidth = static_cast<std::uint16_t>(width);
    saverCm.frameHeight = static_cast<std::uint16_t>(height);
    saverCm.superresUpscaledWidth = static_cast<std::uint16_t>(width);
    saverCm.superresDenominator = 0;
    saverCm.subsamplingX = chroma444 ? 0 : 1;
    saverCm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
    saverCm.bitDepth = bitDepth;
    saverCm.useHighbd = 1;
    restoration::SaverFrame saverFrame{};
    saverFrame.buf[0] = reinterpret_cast<std::uint8_t*>(appY.data() + (std::size_t)pad * strideL + pad);
    saverFrame.buf[1] = reinterpret_cast<std::uint8_t*>(appU.data() + (std::size_t)pad * strideC + pad);
    saverFrame.buf[2] = reinterpret_cast<std::uint8_t*>(appV.data() + (std::size_t)pad * strideC + pad);
    saverFrame.stride[0] = strideL;
    saverFrame.stride[1] = strideC;
    saverFrame.stride[2] = strideC;
    saverFrame.cropWidth[0] = width;
    saverFrame.cropWidth[1] = cw;
    saverFrame.cropHeight[0] = height;
    saverFrame.cropHeight[1] = ch;
    restoration::RestorationStripeBoundaries* bnds[3] = {
        &cm.rstInfo[0].boundaries, &cm.rstInfo[1].boundaries, &cm.rstInfo[2].boundaries};
    if (preFilteredY != nullptr) {
        std::vector<std::uint16_t> preY((std::size_t)strideL * (height + 2 * pad), 0);
        std::vector<std::uint16_t> preU((std::size_t)strideC * (ch + 2 * pad), 0);
        std::vector<std::uint16_t> preV((std::size_t)strideC * (ch + 2 * pad), 0);
        for (std::int32_t r = 0; r < height; ++r)
            for (std::int32_t c = 0; c < width; ++c)
                preY[(std::size_t)(r + pad) * strideL + c + pad] =
                    preFilteredY[(std::size_t)r * strideY + c];
        if (!monochrome) {
            for (std::int32_t r = 0; r < ch; ++r)
                for (std::int32_t c = 0; c < cw; ++c) {
                    preU[(std::size_t)(r + pad) * strideC + c + pad] =
                        preFilteredU[(std::size_t)r * strideU + c];
                    preV[(std::size_t)(r + pad) * strideC + c + pad] =
                        preFilteredV[(std::size_t)r * strideV + c];
                }
        }
        restoration::SaverFrame preFrame{};
        preFrame.buf[0] = reinterpret_cast<std::uint8_t*>(preY.data() + (std::size_t)pad * strideL + pad);
        preFrame.buf[1] = reinterpret_cast<std::uint8_t*>(preU.data() + (std::size_t)pad * strideC + pad);
        preFrame.buf[2] = reinterpret_cast<std::uint8_t*>(preV.data() + (std::size_t)pad * strideC + pad);
        preFrame.stride[0] = strideL;
        preFrame.stride[1] = strideC;
        preFrame.stride[2] = strideC;
        preFrame.cropWidth[0] = width;
        preFrame.cropWidth[1] = cw;
        preFrame.cropHeight[0] = height;
        preFrame.cropHeight[1] = ch;
        restoration::loopRestorationSaveBoundaryLines(&preFrame, &saverCm, 0, bnds, nullptr);
    } else {
        restoration::loopRestorationSaveBoundaryLines(&saverFrame, &saverCm, 0, bnds, nullptr);
    }
    restoration::loopRestorationSaveBoundaryLines(&saverFrame, &saverCm, 1, bnds, nullptr);

    const std::int32_t dstPad = kAomRestorationFrameBorder;
    const std::int32_t dstStrideL = width + 2 * dstPad;
    const std::int32_t dstStrideC = cw + 2 * dstPad;
    std::vector<std::uint16_t> dstY((std::size_t)dstStrideL * (height + 2 * dstPad), 0);
    std::vector<std::uint16_t> dstU((std::size_t)dstStrideC * (ch + 2 * dstPad), 0);
    std::vector<std::uint16_t> dstV((std::size_t)dstStrideC * (ch + 2 * dstPad), 0);

    DriveFrameBufs dstBufs{}, frameBufs{};
    dstBufs.bufs[0] = reinterpret_cast<std::uint8_t*>(dstY.data() + (std::size_t)dstPad * dstStrideL + dstPad);
    dstBufs.bufs[1] = reinterpret_cast<std::uint8_t*>(dstU.data() + (std::size_t)dstPad * dstStrideC + dstPad);
    dstBufs.bufs[2] = reinterpret_cast<std::uint8_t*>(dstV.data() + (std::size_t)dstPad * dstStrideC + dstPad);
    dstBufs.strides[0] = dstStrideL;
    dstBufs.strides[1] = dstStrideC;
    dstBufs.cropW[0] = width;
    dstBufs.cropW[1] = cw;
    dstBufs.cropH[0] = height;
    dstBufs.cropH[1] = ch;
    dstBufs.highbd = 1;
    frameBufs.bufs[0] = reinterpret_cast<std::uint8_t*>(appY.data() + (std::size_t)pad * strideL + pad);
    frameBufs.bufs[1] = reinterpret_cast<std::uint8_t*>(appU.data() + (std::size_t)pad * strideC + pad);
    frameBufs.bufs[2] = reinterpret_cast<std::uint8_t*>(appV.data() + (std::size_t)pad * strideC + pad);
    frameBufs.strides[0] = strideL;
    frameBufs.strides[1] = strideC;
    frameBufs.cropW[0] = width;
    frameBufs.cropW[1] = cw;
    frameBufs.cropH[0] = height;
    frameBufs.cropH[1] = ch;
    frameBufs.highbd = 1;

    std::vector<std::int32_t> tmpbuf(2 * restoration::restorationUnitpelsMax, 0);
    RestFrameWalkerWalls w{};
    w.cm = &cm;
    w.rstFrame = &dstBufs;
    w.rstFrameBuffers[0] = dstBufs.bufs[0];
    w.rstFrameBuffers[1] = dstBufs.bufs[1];
    w.rstFrameBuffers[2] = dstBufs.bufs[2];
    w.rstFrameStrides[0] = dstStrideL;
    w.rstFrameStrides[1] = dstStrideC;
    w.frame = &frameBufs;
    w.frameBuffers[0] = frameBufs.bufs[0];
    w.frameBuffers[1] = frameBufs.bufs[1];
    w.frameBuffers[2] = frameBufs.bufs[2];
    w.frameStrides[0] = strideL;
    w.frameStrides[1] = strideC;
    w.cropWidths[0] = width;
    w.cropWidths[1] = cw;
    w.cropHeights[0] = height;
    w.cropHeights[1] = ch;
    w.byteAlignment = 0;
    w.rstTmpbuf = tmpbuf.data();
    w.optimizedLr = 0;
    w.reallocFrameBuffer = &driveReallocFrameBuffer;
    w.copyFun[0] = &driveCopyY;
    w.copyFun[1] = &driveCopyU;
    w.copyFun[2] = &driveCopyV;
    w.filterUnit = &driveFilterUnit;
    w.forEachRestUnit = &foreachRestUnitInFrame;
    loopRestorationFilterFrame(tmpbuf.data(), w);

    auto writeBack = [&](std::vector<std::uint16_t>& src, std::int32_t srcStride,
        std::uint16_t* out, std::int32_t outStride, std::int32_t bw, std::int32_t bh) {
        for (std::int32_t r = 0; r < bh; ++r)
            for (std::int32_t c = 0; c < bw; ++c)
                out[(std::size_t)r * outStride + c] =
                    src[(std::size_t)(r + pad) * srcStride + c + pad];
    };
    writeBack(appY, strideL, reconY, strideY, width, height);
    if (!monochrome) {
        writeBack(appU, strideC, reconU, strideU, cw, ch);
        writeBack(appV, strideC, reconV, strideV, cw, ch);
    }
    return true;
}

// ---------------------------------------------------------------------------
// A8E RP4: sse_restoration_unit + try_restoration_unit_seg +
// search_norestore_seg/finish.
// ---------------------------------------------------------------------------

// sse_restoration_unit (restoration_pick.c:48-:52). 1:1 with the
// extractor-table dispatch folded to the threaded wall.
std::int64_t sseRestorationUnit(const restoration::RestorationTileLimits* limits, const RestFrame* src,
    const RestFrame* dst, std::int32_t plane, std::int32_t highbd, SsePartFn sse_part) {
    (void)highbd; // the hbd table entries are CONFIG-gated dead in the pinned build
    return sse_part(src, dst, plane, limits->h_start, limits->h_end - limits->h_start, limits->v_start,
        limits->v_end - limits->v_start);
}

// try_restoration_unit_seg (restoration_pick.c:123-:159). 1:1.
std::int64_t tryRestorationUnitSeg(const RestSearchCtxt* rsc, const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, const restoration::RestorationUnitInfo* rui) {
    const RestCm* cm = rsc->cm;
    const std::int32_t plane = rsc->plane;
    const std::int32_t is_uv = plane > 0;
    const restoration::RestorationInfo* rsi = &cm->rstInfo[plane];
    restoration::RestorationLineBuffers rlbs;
    const std::int32_t bit_depth = cm->bitDepth;
    const std::int32_t highbd = cm->useHighbd;

    const RestFrame* fts = rsc->orgFrameToShow;

    const std::int32_t optimized_lr = 0;

    // If boundaries are enabled for filtering, recon gets updated using setup/restore
    // processing_stripe_bounadaries.  Many threads doing so will result in race condition.
    // Only use boundaries during the filter search if a copy of recon is made for each
    // thread (controlled with scs->seq_header.use_boundaries_in_rest_search).
    restoration::loopRestorationFilterUnit(static_cast<std::uint8_t>(cm->useBoundariesInRestSearch),
        limits,
        rui,
        &rsi->boundaries,
        &rlbs,
        tile_rect,
        rsc->tileStripe0,
        is_uv && cm->subsamplingX,
        is_uv && cm->subsamplingY,
        highbd,
        bit_depth,
        fts->buf[plane],
        fts->stride[is_uv],
        rsc->dst->buf[plane],
        rsc->dst->stride[is_uv],
        rsc->tmpbuf,
        optimized_lr,
        highbd ? &convolve::wienerConvolveAddSrcHighbd : nullptr);
    return sseRestorationUnit(limits, rsc->src, rsc->dst, plane, highbd, rsc->ssePart);
}

// search_norestore_seg (restoration_pick.c:1432-:1441). 1:1.
void searchNorestoreSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    (void)tile_rect;

    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];

    const std::int32_t highbd = rsc->cm->useHighbd;
    rusi->sse[restoration::RESTORE_NONE] =
        sseRestorationUnit(limits, rsc->src, rsc->cm->frameToShow, rsc->plane, highbd, rsc->ssePart);
}

// search_norestore_finish (restoration_pick.c:1444-:1455). 1:1.
void searchNorestoreFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    (void)tile_rect;
    (void)limits;

    RestSearchCtxt* rsc = (RestSearchCtxt*)priv;
    RestUnitSearchInfo* rusi = &rsc->rusi[rest_unit_idx];

    rusi->sse[restoration::RESTORE_NONE] = rsc->rusiPic[rest_unit_idx].sse[restoration::RESTORE_NONE];

    rsc->sse += rusi->sse[restoration::RESTORE_NONE];
}

// ---------------------------------------------------------------------------
// A8E Slice E: the restoration frame walker (restoration.c:1112-:1225).
// ---------------------------------------------------------------------------

// filter_frame_on_tile (restoration.c:1124-:1128).
void filterFrameOnTile(std::int32_t tile_row, std::int32_t tile_col, void* priv) {
    (void)tile_col;
    FilterFrameCtxt* ctxt = (FilterFrameCtxt*)priv;
    ctxt->tileStripe0 = (tile_row == 0) ? 0 : ctxt->cm->rstEndStripe[tile_row - 1];
}

// filter_frame_on_unit (restoration.c:1130-:1152).
void filterFrameOnUnit(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    FilterFrameCtxt* ctxt = (FilterFrameCtxt*)priv;
    const restoration::RestorationInfo* rsi = ctxt->rsi;
    ctxt->filterUnit(1, limits, &rsi->unitInfo[rest_unit_idx], &rsi->boundaries, ctxt->rlbs, tile_rect,
        ctxt->tileStripe0, ctxt->ssX, ctxt->ssY, ctxt->highbd, ctxt->bitDepth, ctxt->data8, ctxt->dataStride,
        ctxt->dst8, ctxt->dstStride, ctxt->tmpbuf, ctxt->optimizedLr);
}

// svt_av1_loop_restoration_filter_frame (restoration.c:1154-:1225).
void loopRestorationFilterFrame(std::int32_t* rstTmpbuf, RestFrameWalkerWalls& w) {
    // :1164-:1165 the frame dims
    const std::int32_t frameWidth = w.cropWidths[0];
    const std::int32_t frameHeight = w.cropHeights[0];
    // :1166-:1178 the dst realloc - the alloc wall; the reference only logs on
    // failure (no early return), so the port calls and ignores the result
    // (named deviation: the SVT_LOG failure path has no port counterpart)
    w.reallocFrameBuffer(w.rstFrame, frameWidth, frameHeight, w.cm->subsamplingX, w.cm->subsamplingY,
        w.cm->useHighbd, kAomRestorationFrameBorder, w.byteAlignment);
    // :1181-:1182 the bit-depth carries; :1180 the line buffers are stack-local
    const std::int32_t bitDepth = w.cm->bitDepth;
    const std::int32_t highbd = w.cm->useHighbd;
    restoration::RestorationLineBuffers rlbs{};
    // :1184-:1220 the per-plane loop (RANGE: plane 0..2, num_planes = 3)
    for (std::int32_t plane = 0; plane < kNumPlanes; ++plane) {
        restoration::RestorationInfo* rsi = &w.cm->rstInfo[plane];
        const restoration::RestorationType rtype = rsi->frameRestorationType;
        rsi->optimizedLr = w.optimizedLr; // :1187 (precedes the NONE continue)
        if (rtype == restoration::RESTORE_NONE) {
            continue; // :1189-:1191
        }
        const std::int32_t is_uv = plane > 0; // :1192
        const std::int32_t planeWidth = w.cropWidths[is_uv];
        const std::int32_t planeHeight = w.cropHeights[is_uv];
        // :1196-:1202 the frame extension (the landed dispatcher)
        restoration::extendFrame(static_cast<std::uint8_t*>(w.frameBuffers[plane]), planeWidth, planeHeight,
            w.frameStrides[is_uv], kRestorationBorder, kRestorationBorder, highbd);
        // :1204-:1216 the walk context
        FilterFrameCtxt ctxt{};
        ctxt.rsi = rsi;
        ctxt.rlbs = &rlbs;
        ctxt.cm = w.cm;
        ctxt.ssX = is_uv && w.cm->subsamplingX; // :1208
        ctxt.ssY = is_uv && w.cm->subsamplingY; // :1209
        ctxt.highbd = highbd;
        ctxt.bitDepth = bitDepth;
        ctxt.data8 = static_cast<std::uint8_t*>(w.frameBuffers[plane]);
        ctxt.dst8 = static_cast<std::uint8_t*>(w.rstFrameBuffers[plane]);
        ctxt.dataStride = w.frameStrides[is_uv];
        ctxt.dstStride = w.rstFrameStrides[is_uv];
        ctxt.tmpbuf = rstTmpbuf;
        ctxt.optimizedLr = w.optimizedLr;
        ctxt.filterUnit = w.filterUnit;
        // :1217 the frame walk (the landed whole-frame walker, threaded)
        w.forEachRestUnit(w.cm, plane, +filterFrameOnTile, +filterFrameOnUnit, &ctxt);
        // :1219 the copy back (rst_frame -> frame)
        w.copyFun[plane](w.rstFrame, w.frame);
    }
    // :1221-:1224 the trailing dst free - the EB_FREE_ARRAY parks (the caller
    // owns the buffer, the restKernelIter precedent); the size write stays
    if (w.rstFrameBufferAllocSz) {
        w.rstFrameBufferAllocSz = 0;
    }
}

} // namespace restoration_pick

} // namespace l10_filters
