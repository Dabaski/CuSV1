// Test-only borrowed SVT transform/quantize golden generator.
// Pinned reference: third_party/SVT-AV1 commit
// fd116158a00986d923db8a1fdddd0dbd5fd0e240.
// Expected values come from the compiled vendor C functions in
// svt_tx_quant_bridge.c; inputs are explicit deterministic patterns from
// svt_tx_quant_patterns.h (no SVT RNG is reimplemented).
// The borrowed SVT test parameter matrices are from third_party/SVT-AV1/test/
// (BSD 2-Clause Clear License; copyright Netflix, Inc. and Alliance for Open
// Media) at pinned commit fd116158a00986d923db8a1fdddd0dbd5fd0e240.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "svt_tx_quant_patterns.h"

extern "C" {
void cusv1_txq_init(void);
void cusv1_txq_vendor_fwd2d(int tx_size, int tx_type, const int16_t* input, int stride,
                              int32_t* output);
void cusv1_txq_vendor_fwd2d_n2(int tx_size, int tx_type, const int16_t* input, int stride,
                                 int32_t* output);
void cusv1_txq_vendor_fwd2d_n4(int tx_size, int tx_type, const int16_t* input, int stride,
                                 int32_t* output);
void cusv1_txq_vendor_inv2d(int tx_size, int tx_type, const int32_t* coeff, uint8_t* dst,
                              int stride);
void cusv1_txq_vendor_quant(int bd, int qindex, int tx_size, const int32_t* coeff,
                              int32_t* qcoeff, int32_t* dqcoeff, uint16_t* eob);
void cusv1_txq_vendor_fwd1d(int type, int cos_bit, const int32_t* input, int32_t* output);
void cusv1_txq_vendor_inv1d(int type, int cos_bit, const int32_t* input, int32_t* output);
void cusv1_txq_vendor_fwht(const int16_t* input, int stride, int32_t* output);
void cusv1_txq_vendor_scan(int tx_size, int tx_type, int16_t* scan, int16_t* iscan);
void cusv1_txq_vendor_levels(const int32_t* coeff, int width, int height, uint8_t* levels);
}

namespace {
using namespace svt_txq;

bool isFwdAllowed(int ts, int tt) {
    switch (ts) {
    case 3:  // TX_32X32
        return tt == 0 || tt == 9 || tt == 10 || tt == 11;
    case 11:  // TX_32X64
    case 12:  // TX_64X32
    case 17:  // TX_16X64
    case 18:  // TX_64X16
        return tt == 0;
    case 9:  // TX_16X32
    case 10:  // TX_32X16
    case 4:  // TX_64X64
    case 15:  // TX_8X32
    case 16:  // TX_32X8
        return tt == 0 || tt == 9;
    default:
        return tt >= 0 && tt < 16;
    }
}

// The non-lossless support matrix from SVT's InvTxfm2dAsmTest.cc:
// txfm_support_matrix[tx_size][tx_type] & 2.
bool isInvSvtAllowed(int ts, int tt) {
    switch (ts) {
    case 0:
    case 1:
    case 5:
    case 6:
    case 7:
    case 8:
    case 13:
    case 14:
        return tt >= 0 && tt < 16;
    case 2:  // TX_16X16
        return tt >= 0 && tt < 12;
    case 3:  // TX_32X32
        return tt == 0 || tt == 9;
    case 4:  // TX_64X64
        return tt == 0;
    case 9:  // TX_16X32
    case 15:  // TX_8X32
        return tt == 0 || tt == 2 || tt == 5 || tt == 9 || tt == 10 || tt == 11 || tt == 13 || tt == 15;
    case 10:  // TX_32X16
    case 16:  // TX_32X8
        return tt == 0 || tt == 1 || tt == 4 || tt == 9 || tt == 10 || tt == 11 || tt == 12 || tt == 14;
    case 11:  // TX_32X64
    case 12:  // TX_64X32
        return tt == 0 || tt == 9 || tt == 10 || tt == 11;
    case 17:  // TX_16X64
        return tt == 0 || tt == 2 || tt == 5 || tt == 9 || tt == 10 || tt == 11 || tt == 13 || tt == 15;
    case 18:  // TX_64X16
        return tt == 0 || tt == 1 || tt == 4 || tt == 9 || tt == 10 || tt == 11 || tt == 12 || tt == 14;
    default:
        return false;
    }
}

int maxEob(int ts) {
    if (ts == 4 || ts == 12 || ts == 11) return 1024;
    if (ts == 17 || ts == 18) return 512;
    return kTxW[ts] * kTxH[ts];
}
}  // namespace

int main() {
    cusv1_txq_init();
    std::printf("svt_tx_quant_vendor_v1\n");

    std::int16_t fwdIn[64 * 64];
    std::int32_t fwdOut[64 * 64];
    std::uint8_t dstInit[64 * 64];
    std::uint8_t dst[64 * 64];
    std::int32_t quantIn[1024];
    std::int32_t qcoeff[1024];
    std::int32_t dqcoeff[1024];
    std::int32_t oneDIn[64];
    std::int32_t oneDOut[64];
    std::int16_t fwhtIn[4 * 16];
    std::int32_t fwhtOut[16];
    std::int16_t scan[1024];
    std::int16_t iscan[1024];
    std::int32_t levelIn[64 * 64];
    std::uint8_t levels[8192];

    // 2D forward: SVT's 162 allowed (shape, type) pairs x 3 patterns.
    for (int ts = 0; ts < 19; ++ts) {
        const int w = kTxW[ts];
        const int h = kTxH[ts];
        for (int tt = 0; tt < 16; ++tt) {
            if (!isFwdAllowed(ts, tt)) continue;
            for (int pat = 0; pat < 3; ++pat) {
                std::memset(fwdIn, 0, sizeof(fwdIn));
                std::memset(fwdOut, 0, sizeof(fwdOut));
                fillFwd2d(pat, w, h, fwdIn);
                const std::uint32_t ih = fnv32(fwdIn, static_cast<std::size_t>(w * h) * sizeof(std::int16_t));
                cusv1_txq_vendor_fwd2d(ts, tt, fwdIn, w, fwdOut);
                const std::uint32_t oh = fnv32(fwdOut, static_cast<std::size_t>(w * h) * sizeof(std::int32_t));
                std::printf("fwd2d %d %d %d %u %u\n", ts, tt, pat, ih, oh);
            }
        }
    }

    // Approximate N2/N4 forward shapes: SVT's 162 allowed (shape, type) pairs,
    // one deterministic pattern per pair (full output buffer hashed).
    for (int ts = 0; ts < 19; ++ts) {
        const int w = kTxW[ts];
        const int h = kTxH[ts];
        for (int tt = 0; tt < 16; ++tt) {
            if (!isFwdAllowed(ts, tt)) continue;
            std::memset(fwdIn, 0, sizeof(fwdIn));
            std::memset(fwdOut, 0, sizeof(fwdOut));
            fillFwd2d(1, w, h, fwdIn);
            const std::uint32_t ih =
                fnv32(fwdIn, static_cast<std::size_t>(w * h) * sizeof(std::int16_t));
            cusv1_txq_vendor_fwd2d_n2(ts, tt, fwdIn, w, fwdOut);
            std::printf("fwd2d_n2 %d %d %u %u\n", ts, tt, ih,
                        fnv32(fwdOut, static_cast<std::size_t>(w * h) * sizeof(std::int32_t)));
            std::memset(fwdOut, 0, sizeof(fwdOut));
            cusv1_txq_vendor_fwd2d_n4(ts, tt, fwdIn, w, fwdOut);
            std::printf("fwd2d_n4 %d %d %u %u\n", ts, tt, ih,
                        fnv32(fwdOut, static_cast<std::size_t>(w * h) * sizeof(std::int32_t)));
        }
    }

    // 2D inverse add: SVT's 199 non-lossless supported pairs x 3 patterns.
    for (int ts = 0; ts < 19; ++ts) {
        for (int tt = 0; tt < 16; ++tt) {
            if (!isInvSvtAllowed(ts, tt)) continue;
            const int n = maxEob(ts);
            for (int pat = 0; pat < 3; ++pat) {
                std::memset(quantIn, 0, sizeof(quantIn));
                fillInv2d(pat, n, quantIn);
                fillDst64(dstInit);
                std::memcpy(dst, dstInit, sizeof(dst));
                const std::uint32_t ch = fnv32(quantIn, static_cast<std::size_t>(n) * sizeof(std::int32_t));
                const std::uint32_t dh = fnv32(dstInit, sizeof(dstInit));
                cusv1_txq_vendor_inv2d(ts, tt, quantIn, dst, 64);
                const std::uint32_t oh = fnv32(dst, sizeof(dst));
                std::printf("inv2d %d %d %d %u %u %u\n", ts, tt, pat, ch, dh, oh);
            }
        }
    }

    // FP quantize: SVT's 9 quantize shapes plus the 4x4/8x8/64x32/32x64
    // production shapes; qindex and bit-depth variants and edge patterns.
    const int quantShapes[13] = {0, 1, 2, 3, 4, 13, 14, 16, 15, 17, 18, 11, 12};
    const int qindexes[5] = {0, 25, 100, 200, 255};
    const int qbitdepths[3] = {8, 10, 12};
    for (int bi = 0; bi < 3; ++bi) {
        const int bd = qbitdepths[bi];
        for (int si = 0; si < 13; ++si) {
            const int ts = quantShapes[si];
            const int n = maxEob(ts);
            for (int qi = 0; qi < 5; ++qi) {
                const int qindex = qindexes[qi];
                for (int pat = 0; pat < 5; ++pat) {
                    std::memset(quantIn, 0, sizeof(quantIn));
                    std::memset(qcoeff, 0, sizeof(qcoeff));
                    std::memset(dqcoeff, 0, sizeof(dqcoeff));
                    uint16_t eob = 0;
                    fillQuant(bd, qindex, pat, n, quantIn);
                    cusv1_txq_vendor_quant(bd, qindex, ts, quantIn, qcoeff, dqcoeff, &eob);
                    const std::uint32_t ih =
                        fnv32(quantIn, static_cast<std::size_t>(n) * sizeof(std::int32_t));
                    const std::uint32_t qh =
                        fnv32(qcoeff, static_cast<std::size_t>(n) * sizeof(std::int32_t));
                    const std::uint32_t dqh =
                        fnv32(dqcoeff, static_cast<std::size_t>(n) * sizeof(std::int32_t));
                    std::printf("quant %d %d %d %d %u %u %u %u\n", bd, qindex, ts, pat, ih, qh,
                                dqh, (unsigned)eob);
                }
            }
        }
    }

    const int oneDSize[12] = {4, 8, 16, 32, 64, 4, 8, 16, 4, 8, 16, 32};
    const int fwdCosBit[12] = {13, 13, 13, 12, 13, 13, 13, 13, 0, 0, 0, 0};
    const int invCosBit[12] = {12, 12, 12, 12, 12, 12, 12, 12, 0, 0, 0, 0};
    for (int ty = 0; ty < 12; ++ty) {
        for (int pat = 0; pat < 3; ++pat) {
            std::memset(oneDIn, 0, sizeof(oneDIn));
            std::memset(oneDOut, 0, sizeof(oneDOut));
            fillOneD(pat, oneDSize[ty], oneDIn);
            const std::uint32_t ih =
                fnv32(oneDIn, static_cast<std::size_t>(oneDSize[ty]) * sizeof(std::int32_t));
            cusv1_txq_vendor_fwd1d(ty, fwdCosBit[ty], oneDIn, oneDOut);
            const std::uint32_t oh =
                fnv32(oneDOut, static_cast<std::size_t>(oneDSize[ty]) * sizeof(std::int32_t));
            std::printf("fwd1d %d %d %u %u\n", ty, pat, ih, oh);
        }
    }
    for (int ty = 0; ty < 12; ++ty) {
        for (int pat = 0; pat < 3; ++pat) {
            std::memset(oneDIn, 0, sizeof(oneDIn));
            std::memset(oneDOut, 0, sizeof(oneDOut));
            fillOneD(pat, oneDSize[ty], oneDIn);
            const std::uint32_t ih =
                fnv32(oneDIn, static_cast<std::size_t>(oneDSize[ty]) * sizeof(std::int32_t));
            cusv1_txq_vendor_inv1d(ty, invCosBit[ty], oneDIn, oneDOut);
            const std::uint32_t oh =
                fnv32(oneDOut, static_cast<std::size_t>(oneDSize[ty]) * sizeof(std::int32_t));
            std::printf("inv1d %d %d %u %u\n", ty, pat, ih, oh);
        }
    }

    // FWHT: SVT's zero/min/max/checkerboard/16-impulse cases at stride 4,
    // plus a deterministic ramp at strides 8 and 16.
    for (int stride : {4, 8, 16}) {
        for (int pat = 0; pat < 21; ++pat) {
            if (stride != 4 && pat != 20) continue;
            std::memset(fwhtIn, 0, sizeof(fwhtIn));
            std::memset(fwhtOut, 0, sizeof(fwhtOut));
            fillFwht(pat, stride, fwhtIn);
            const std::uint32_t ih =
                fnv32(fwhtIn, static_cast<std::size_t>(4 * stride) * sizeof(std::int16_t));
            cusv1_txq_vendor_fwht(fwhtIn, stride, fwhtOut);
            const std::uint32_t oh = fnv32(fwhtOut, sizeof(fwhtOut));
            std::printf("fwht %d %d %u %u\n", stride, pat, ih, oh);
        }
    }

    // Adaptive scan: SVT's 162 allowed (shape, type) scan/iscan pairs.
    for (int ts = 0; ts < 19; ++ts) {
        for (int tt = 0; tt < 16; ++tt) {
            if (!isFwdAllowed(ts, tt)) continue;
            const int n = maxEob(ts);
            std::memset(scan, 0, sizeof(scan));
            std::memset(iscan, 0, sizeof(iscan));
            cusv1_txq_vendor_scan(ts, tt, scan, iscan);
            const std::uint32_t sh =
                fnv32(scan, static_cast<std::size_t>(n) * sizeof(std::int16_t));
            const std::uint32_t ish =
                fnv32(iscan, static_cast<std::size_t>(n) * sizeof(std::int16_t));
            std::printf("scan %d %d %u %u\n", ts, tt, sh, ish);
        }
    }

    // The default square scans used by the production keyframe path.
    for (int ts = 0; ts < 4; ++ts) {
        const int n = maxEob(ts);
        std::memset(scan, 0, sizeof(scan));
        std::memset(iscan, 0, sizeof(iscan));
        cusv1_txq_vendor_scan(ts, 0, scan, iscan);
        const std::uint32_t sh =
            fnv32(scan, static_cast<std::size_t>(n) * sizeof(std::int16_t));
        std::printf("default_scan %d %u\n", ts, sh);
    }

    // TX_64X64 production token scan is defaultScan32x32 (1024 positions).
    {
        std::memset(scan, 0, sizeof(scan));
        std::memset(iscan, 0, sizeof(iscan));
        cusv1_txq_vendor_scan(4, 0, scan, iscan);
        const std::uint32_t sh = fnv32(scan, static_cast<std::size_t>(1024) * sizeof(std::int16_t));
        std::printf("token_scan64 %u\n", sh);
    }

    // Coefficient levels: the size/shape set used by SVT's EncodeTxb tests.
    const int levelShapes[8] = {0, 5, 6, 1, 2, 16, 3, 4};
    for (int i = 0; i < 8; ++i) {
        const int ts = levelShapes[i];
        const int w = kTxW[ts];
        const int h = kTxH[ts];
        for (int pat = 0; pat < 2; ++pat) {
            std::memset(levelIn, 0, sizeof(levelIn));
            std::memset(levels, 0, sizeof(levels));
            fillLevels(pat, w, h, levelIn);
            const std::uint32_t ih =
                fnv32(levelIn, static_cast<std::size_t>(w * h) * sizeof(std::int32_t));
            cusv1_txq_vendor_levels(levelIn, w, h, levels);
            const std::uint32_t lh = fnv32(levels, sizeof(levels));
            std::printf("levels %d %d %u %u\n", ts, pat, ih, lh);
        }
    }
    return 0;
}
