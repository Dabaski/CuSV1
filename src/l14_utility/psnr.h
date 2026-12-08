// l14_utility - the svt_psnr.c SSE surface (A13, PS1).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/svt_psnr.c.
// BRIEF CORRECTION (measured): svt_psnr.c contains NO svt_aom_psnr
// function (grep-verified) - the file's surface is the per-plane SSE
// arithmetic; the PSNR dB conversion is not in this file.
// LANDED: variance (file-local static in the reference; exported - the
// mdScanAllBlks statics-exported precedent), svt_aom_mse16x16_c,
// svt_aom_get_sse [PS1]; highbdVariance, highbdGetSse, the getSsePartY/U/V
// trio + the highbdGetSsePartY/U/V trio [S7, W20/A13].
// ALREADY COVERED ELSEWHERE (ledger, grep-verified): the :125-:186 block
// (highbd_variance64 + highbd_10_variance + the 22 HIGHBD_VAR instances)
// landed in l9 - A11D-T4 (temporal_filter.h:154-159, highbd10Var32x32/32x16)
// + A11E-S5 (temporal_filter.h:161-169, the remaining instances); the hbd
// mse16x16 dependency landed at l9 packunpack.cpp:232 (HB1,
// C_DEFAULT/variance.c:337-352). The trio's only reference consumer
// (restoration_pick.c:39-45, the sse_part_extractors table) is PARKED named
// in l10 (restoration_pick.h:46-57, enable_restoration 0); the wall threads
// as SsePartFn (restoration_pick.h:388, consumed restoration_pick.cpp:1914)
// - the carrier-system replacement, covered-by-named-deviation. The earlier
// PS1 note claimed the hbd block config-dead per EbConfigMacros.h:56; that
// is the #ifndef fallback of the "8-bit only" premise header, and the hbd
// surface is live (l9 ported the HIGHBD_VAR instances as live deps) - the
// note is repaired here, repair-on-touch.
#pragma once

#include <cstdint>

namespace l14_utility {

// variance - svt_psnr.c:19-:33 verbatim: the strided SSE over w x h.
std::uint32_t variance(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                       std::int32_t w, std::int32_t h);

// svt_aom_mse16x16_c - svt_psnr.c:35-:38 verbatim.
std::uint32_t mse16x16(const std::uint8_t* src_ptr, std::int32_t source_stride, const std::uint8_t* ref_ptr,
                       std::int32_t recon_stride);

// svt_aom_get_sse - svt_psnr.c:40-:75 verbatim: the dw column strip, the
// dh row strip and the 16x16 grid tile the region exactly.
std::int64_t getSse(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                    std::int32_t width, std::int32_t height);

// ---- W20/A13 S7: the sse_part carrier surface ----

// Minimal carrier for the Yv12BufferConfig fields the sse_part trio reads
// (named deviation; the ColorConfig minimal-carrier precedent is
// mathutil.h:416-422). The reference threads the full Yv12BufferConfig
// (the l18/l6 wall); the trio reads exactly these five fields
// (svt_psnr.c:191-216). For the hbd trio the buffers are uint16 sample
// storage viewed as uint8_t* (the reference's half-encoded byte-pointer
// staging is folded - see highbdGetSsePartY).
struct SSEPlanes {
    const std::uint8_t* y_buffer;
    std::int32_t y_stride;
    const std::uint8_t* u_buffer;
    const std::uint8_t* v_buffer;
    std::int32_t uv_stride;
};

// svt_aom_get_y_sse_part - svt_psnr.c:189-197: the y-plane offset shell
// over getSse.
std::int64_t getSsePartY(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height);
// svt_aom_get_u_sse_part - svt_psnr.c:199-207 (the shared uv_stride).
std::int64_t getSsePartU(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height);
// svt_aom_get_v_sse_part - svt_psnr.c:209-217.
std::int64_t getSsePartV(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                         std::int32_t vstart, std::int32_t height);

// highbd_variance - svt_psnr.c:78-91 (static inline in the reference): the
// hbd SSE core. Named deviation: the reference folds its uint8_t* staging
// via CONVERT_TO_SHORTPTR (definitions.h:998); this port folds to uint16_t*
// internally and does all arithmetic in element units (the S6
// convolve_hbd.h precedent).
std::int64_t highbdVariance(const std::uint8_t* a8, std::int32_t a_stride, const std::uint8_t* b8,
                            std::int32_t b_stride, std::int32_t w, std::int32_t h);

// svt_aom_highbd_get_sse - svt_psnr.c:93-123: the hbd twin of getSse (the
// dw column strip / dh row strip / 16x16 grid). The 16x16 grid dep is the
// reference's RTCD svt_aom_highbd_mse16x16 (C_DEFAULT/variance.c:337-352,
// OUTSIDE the A13 file set); l9 carries a uint16-param twin at
// packunpack.cpp:232 (HB1) but l14 cannot link l9 - the per-TU duplication
// precedent is SYM1/AMVP1, so highbdGetSse carries a file-local uint8_t*-
// staging twin of the same math.
std::int64_t highbdGetSse(const std::uint8_t* a, std::int32_t a_stride, const std::uint8_t* b, std::int32_t b_stride,
                          std::int32_t width, std::int32_t height);

// svt_aom_highbd_get_{y,u,v}_sse_part - svt_psnr.c:219-249 (the
// CONFIG_ENABLE_HIGH_BIT_DEPTH block). The reference's hbd Yv12BufferConfig
// buffers are half-encoded byte pointers (CONVERT_TO_BYTEPTR,
// definitions.h:999), so its offset arithmetic is in uint16 element units;
// the port folds first, offsets in element units, and hands highbdGetSse
// the folded pointer (the identity round-trip, the S6 precedent).
std::int64_t highbdGetSsePartY(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height);
std::int64_t highbdGetSsePartU(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height);
std::int64_t highbdGetSsePartV(const SSEPlanes& a, const SSEPlanes& b, std::int32_t hstart, std::int32_t width,
                               std::int32_t vstart, std::int32_t height);

}  // namespace l14_utility
