#include <psnr.h>

namespace l14_utility {

// variance - svt_psnr.c:19-:33 verbatim.
std::uint32_t variance(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                       std::int32_t w, std::int32_t h) {
    int i, j;
    std::uint32_t sse = 0;

    for (i = 0; i < h; ++i) {
        for (j = 0; j < w; ++j) {
            sse += (unsigned)((a[j] - b[j]) * (a[j] - b[j]));
        }

        a += a_stride;
        b += b_stride;
    }
    return sse;
}

// svt_aom_mse16x16_c - svt_psnr.c:35-:38 verbatim.
std::uint32_t mse16x16(const std::uint8_t* src_ptr, std::int32_t source_stride, const std::uint8_t* ref_ptr,
                       std::int32_t recon_stride) {
    return variance(src_ptr, source_stride, ref_ptr, recon_stride, 16, 16);
}

// svt_aom_get_sse - svt_psnr.c:40-:75 verbatim.
std::int64_t getSse(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                    std::int32_t width, std::int32_t height) {
    const std::int32_t dw = width & 15;
    const std::int32_t dh = height & 15;
    std::int64_t total_sse = 0;
    std::uint32_t sse;
    std::int32_t x, y;

    if (dw > 0) {
        sse = variance(&a[width - dw], a_stride, &b[width - dw], b_stride, dw, height);
        total_sse += sse;
    }

    if (dh > 0) {
        sse = variance(&a[(height - dh) * a_stride], a_stride, &b[(height - dh) * b_stride], b_stride, width - dw, dh);
        total_sse += sse;
    }

    for (y = 0; y < height / 16; ++y) {
        const std::uint8_t* pa = a;
        const std::uint8_t* pb = b;
        for (x = 0; x < width / 16; ++x) {
            sse = mse16x16(pa, a_stride, pb, b_stride);

            total_sse += sse;

            pa += 16;
            pb += 16;
        }

        a += 16 * a_stride;
        b += 16 * b_stride;
    }

    return total_sse;
}

// ---- W20/A13 S7: the sse_part carrier surface ----

// File-local dep of highbdGetSse: the 16x16 hbd MSE tile. The reference
// calls the RTCD svt_aom_highbd_mse16x16 (C_DEFAULT/variance.c:337-352,
// outside the A13 file set); l9 carries a uint16-param twin (packunpack.cpp
// :232, HB1) but l14 cannot link l9 - the per-TU duplication precedent is
// SYM1/AMVP1. Named deviation: this form keeps the reference uint8_t*
// staging and folds CONVERT_TO_SHORTPTR internally (the S6 precedent),
// matching the :113 call site.
static std::uint32_t hbdMse16x16U8(const std::uint8_t* src_ptr, std::int32_t source_stride,
                                   const std::uint8_t* ref_ptr, std::int32_t recon_stride) {
    const std::uint16_t* a = reinterpret_cast<const std::uint16_t*>(src_ptr);
    const std::uint16_t* b = reinterpret_cast<const std::uint16_t*>(ref_ptr);
    std::uint64_t tsse = 0;

    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) {
            const int diff = a[j] - b[j];
            tsse += static_cast<std::uint32_t>(diff * diff);
        }
        a += source_stride;
        b += recon_stride;
    }
    return static_cast<std::uint32_t>(tsse);
}

// highbd_variance - svt_psnr.c:78-91. Named deviation: the reference folds
// its uint8_t* staging via CONVERT_TO_SHORTPTR (definitions.h:998); this
// port folds to uint16_t* internally (the S6 convolve_hbd.h precedent).
std::int64_t highbdVariance(const std::uint8_t* a8, std::int32_t a_stride, const std::uint8_t* b8,
                            std::int32_t b_stride, std::int32_t w, std::int32_t h) {
    const std::uint16_t* a = reinterpret_cast<const std::uint16_t*>(a8);
    const std::uint16_t* b = reinterpret_cast<const std::uint16_t*>(b8);
    std::int64_t sse = 0;

    for (std::int32_t i = 0; i < h; ++i) {
        for (std::int32_t j = 0; j < w; ++j) {
            const int diff = a[j] - b[j];
            sse += static_cast<std::uint32_t>(diff * diff);
        }
        a += a_stride;
        b += b_stride;
    }
    return sse;
}

// svt_aom_highbd_get_sse - svt_psnr.c:93-123. Named deviation: the
// reference's uint8_t* buffers are half-encoded byte pointers, so its
// `+ k` arithmetic is in uint16 element units; the port folds at entry and
// does ALL arithmetic in element space, handing the folded element pointer
// back to the uint8_t*-signature deps via the identity round-trip (the S6
// precedent).
std::int64_t highbdGetSse(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                          std::int32_t width, std::int32_t height) {
    const std::uint16_t* a16 = reinterpret_cast<const std::uint16_t*>(a);
    const std::uint16_t* b16 = reinterpret_cast<const std::uint16_t*>(b);
    std::int64_t total_sse = 0;
    std::int32_t x, y;
    const std::int32_t dw = width % 16;
    const std::int32_t dh = height % 16;
    std::uint32_t sse;

    if (dw > 0) {
        sse = static_cast<std::uint32_t>(
            highbdVariance(reinterpret_cast<const std::uint8_t*>(&a16[width - dw]), a_stride,
                           reinterpret_cast<const std::uint8_t*>(&b16[width - dw]), b_stride, dw, height));
        total_sse += sse;
    }
    if (dh > 0) {
        sse = static_cast<std::uint32_t>(
            highbdVariance(reinterpret_cast<const std::uint8_t*>(&a16[(height - dh) * a_stride]), a_stride,
                           reinterpret_cast<const std::uint8_t*>(&b16[(height - dh) * b_stride]), b_stride,
                           width - dw, dh));
        total_sse += sse;
    }
    for (y = 0; y < height / 16; ++y) {
        const std::uint16_t* pa = a16;
        const std::uint16_t* pb = b16;
        for (x = 0; x < width / 16; ++x) {
            sse = hbdMse16x16U8(reinterpret_cast<const std::uint8_t*>(pa), a_stride,
                                reinterpret_cast<const std::uint8_t*>(pb), b_stride);
            total_sse += sse;
            pa += 16;
            pb += 16;
        }
        a16 += 16 * a_stride;
        b16 += 16 * b_stride;
    }
    return total_sse;
}

// The lowbd trio - svt_psnr.c:189-217. The reference's lowbd Yv12BufferConfig
// buffers are plain uint8_t* (byte strides), so the offset arithmetic is
// plain byte-space, verbatim.
std::int64_t getSsePartY(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height) {
    return getSse(a.y_buffer + vstart * a.y_stride + hstart, a.y_stride, b.y_buffer + vstart * b.y_stride + hstart,
                  b.y_stride, width, height);
}

std::int64_t getSsePartU(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height) {
    return getSse(a.u_buffer + vstart * a.uv_stride + hstart, a.uv_stride, b.u_buffer + vstart * b.uv_stride + hstart,
                  b.uv_stride, width, height);
}

std::int64_t getSsePartV(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height) {
    return getSse(a.v_buffer + vstart * a.uv_stride + hstart, a.uv_stride, b.v_buffer + vstart * b.uv_stride + hstart,
                  b.uv_stride, width, height);
}

// The hbd trio - svt_psnr.c:219-249 (the CONFIG_ENABLE_HIGH_BIT_DEPTH
// block). Named deviation: the reference's hbd buffers are half-encoded byte
// pointers, so the offsets are computed in uint16 element space (fold
// first, offset, identity round-trip into highbdGetSse - the S6 precedent).
std::int64_t highbdGetSsePartY(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height) {
    const std::uint16_t* ya = reinterpret_cast<const std::uint16_t*>(a.y_buffer) + vstart * a.y_stride + hstart;
    const std::uint16_t* yb = reinterpret_cast<const std::uint16_t*>(b.y_buffer) + vstart * b.y_stride + hstart;
    return highbdGetSse(reinterpret_cast<const std::uint8_t*>(ya), a.y_stride,
                        reinterpret_cast<const std::uint8_t*>(yb), b.y_stride, width, height);
}

std::int64_t highbdGetSsePartU(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height) {
    const std::uint16_t* ua = reinterpret_cast<const std::uint16_t*>(a.u_buffer) + vstart * a.uv_stride + hstart;
    const std::uint16_t* ub = reinterpret_cast<const std::uint16_t*>(b.u_buffer) + vstart * b.uv_stride + hstart;
    return highbdGetSse(reinterpret_cast<const std::uint8_t*>(ua), a.uv_stride,
                        reinterpret_cast<const std::uint8_t*>(ub), b.uv_stride, width, height);
}

std::int64_t highbdGetSsePartV(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height) {
    const std::uint16_t* va = reinterpret_cast<const std::uint16_t*>(a.v_buffer) + vstart * a.uv_stride + hstart;
    const std::uint16_t* vb = reinterpret_cast<const std::uint16_t*>(b.v_buffer) + vstart * b.uv_stride + hstart;
    return highbdGetSse(reinterpret_cast<const std::uint8_t*>(va), a.uv_stride,
                        reinterpret_cast<const std::uint8_t*>(vb), b.uv_stride, width, height);
}

}  // namespace l14_utility
