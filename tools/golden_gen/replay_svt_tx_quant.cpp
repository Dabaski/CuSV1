// Test-only replay of the borrowed SVT transform/quantize vendor fixtures
// through CuSV1's production l3_transforms and l16_rdo functions.
// Standalone executable, deliberately not registered with CTest.
// Borrowed SVT test matrices come from third_party/SVT-AV1/test/
// (BSD 2-Clause Clear License; copyright Netflix, Inc. and Alliance for Open
// Media) at pinned commit fd116158a00986d923db8a1fdddd0dbd5fd0e240.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include <transform.h>
#include <transform_hbd.h>
#include <rate_est.h>

#include "svt_tx_quant_patterns.h"

using namespace svt_txq;

namespace {

int maxEob(int ts) {
    if (ts == 4 || ts == 12 || ts == 11) return 1024;
    if (ts == 17 || ts == 18) return 512;
    return kTxW[ts] * kTxH[ts];
}

const int kLogScale[19] = {0, 0, 0, 1, 2, 0, 0, 0, 0, 1, 1, 2, 2, 0, 0, 0, 0, 1, 1};

std::uint32_t hashU32Array(const std::int32_t* p, int n) {
    return fnv32(p, static_cast<std::size_t>(n) * sizeof(std::int32_t));
}

std::uint32_t hashI16Array(const std::int16_t* p, int n) {
    return fnv32(p, static_cast<std::size_t>(n) * sizeof(std::int16_t));
}

void portFwd1d(int ty, const std::int32_t* in, std::int32_t* out) {
    switch (ty) {
    case 0: transforms::fdct4(in, out); break;
    case 1: transforms::fdct8(in, out); break;
    case 2: transforms::fdct16(in, out); break;
    case 3: transforms::fdct32(in, out); break;
    case 4: transforms::fdct64(in, out); break;
    case 5: transforms::fadst4(in, out); break;
    case 6: transforms::fadst8(in, out); break;
    case 7: transforms::fadst16(in, out); break;
    case 8: transforms::fwdIdentity4(in, out, 0); break;
    case 9: transforms::fwdIdentity8(in, out, 0); break;
    case 10: transforms::fwdIdentity16(in, out, 0); break;
    case 11: transforms::fwdIdentity32(in, out, 0); break;
    default: break;
    }
}

void portInv1d(int ty, const std::int32_t* in, std::int32_t* out) {
    const std::int8_t sr[12] = {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
    switch (ty) {
    case 0: transforms::idct4(in, out); break;
    case 1: transforms::idct8(in, out); break;
    case 2: transforms::idct16(in, out); break;
    case 3: transforms::idct32(in, out); break;
    case 4: transforms::idct64(in, out); break;
    case 5: transforms::iadst4(in, out); break;
    case 6: transforms::iadst8(in, out); break;
    case 7: transforms::iadst16(in, out); break;
    case 8: transforms::invIdentity4Hb(in, out, sr); break;
    case 9: transforms::invIdentity8Hb(in, out, sr); break;
    case 10: transforms::invIdentity16Hb(in, out, sr); break;
    case 11: transforms::invIdentity32Hb(in, out, sr); break;
    default: break;
    }
}

void portFwd2dN2(int ts, const std::int16_t* in, std::int32_t* out, std::uint32_t stride,
                  transforms::TxType tt) {
    switch (ts) {
    case 0: transforms::fwdTxfm2d4x4N2(in, out, stride, tt, 8); break;
    case 1: transforms::fwdTxfm2d8x8N2(in, out, stride, tt, 8); break;
    case 2: transforms::fwdTxfm2d16x16N2(in, out, stride, tt, 8); break;
    case 3: transforms::fwdTxfm2d32x32N2(in, out, stride, tt, 8); break;
    case 4: transforms::fwdTxfm2d64x64N2(in, out, stride, tt, 8); break;
    case 5: transforms::fwdTxfm2d4x8N2(in, out, stride, tt, 8); break;
    case 6: transforms::fwdTxfm2d8x4N2(in, out, stride, tt, 8); break;
    case 7: transforms::fwdTxfm2d8x16N2(in, out, stride, tt, 8); break;
    case 8: transforms::fwdTxfm2d16x8N2(in, out, stride, tt, 8); break;
    case 9: transforms::fwdTxfm2d16x32N2(in, out, stride, tt, 8); break;
    case 10: transforms::fwdTxfm2d32x16N2(in, out, stride, tt, 8); break;
    case 11: transforms::fwdTxfm2d32x64N2(in, out, stride, tt, 8); break;
    case 12: transforms::fwdTxfm2d64x32N2(in, out, stride, tt, 8); break;
    case 13: transforms::fwdTxfm2d4x16N2(in, out, stride, tt, 8); break;
    case 14: transforms::fwdTxfm2d16x4N2(in, out, stride, tt, 8); break;
    case 15: transforms::fwdTxfm2d8x32N2(in, out, stride, tt, 8); break;
    case 16: transforms::fwdTxfm2d32x8N2(in, out, stride, tt, 8); break;
    case 17: transforms::fwdTxfm2d16x64N2(in, out, stride, tt, 8); break;
    case 18: transforms::fwdTxfm2d64x16N2(in, out, stride, tt, 8); break;
    default: break;
    }
}

void portFwd2dN4(int ts, const std::int16_t* in, std::int32_t* out, std::uint32_t stride,
                  transforms::TxType tt) {
    switch (ts) {
    case 0: transforms::fwdTxfm2d4x4N4(in, out, stride, tt, 8); break;
    case 1: transforms::fwdTxfm2d8x8N4(in, out, stride, tt, 8); break;
    case 2: transforms::fwdTxfm2d16x16N4(in, out, stride, tt, 8); break;
    case 3: transforms::fwdTxfm2d32x32N4(in, out, stride, tt, 8); break;
    case 4: transforms::fwdTxfm2d64x64N4(in, out, stride, tt, 8); break;
    case 5: transforms::fwdTxfm2d4x8N4(in, out, stride, tt, 8); break;
    case 6: transforms::fwdTxfm2d8x4N4(in, out, stride, tt, 8); break;
    case 7: transforms::fwdTxfm2d8x16N4(in, out, stride, tt, 8); break;
    case 8: transforms::fwdTxfm2d16x8N4(in, out, stride, tt, 8); break;
    case 9: transforms::fwdTxfm2d16x32N4(in, out, stride, tt, 8); break;
    case 10: transforms::fwdTxfm2d32x16N4(in, out, stride, tt, 8); break;
    case 11: transforms::fwdTxfm2d32x64N4(in, out, stride, tt, 8); break;
    case 12: transforms::fwdTxfm2d64x32N4(in, out, stride, tt, 8); break;
    case 13: transforms::fwdTxfm2d4x16N4(in, out, stride, tt, 8); break;
    case 14: transforms::fwdTxfm2d16x4N4(in, out, stride, tt, 8); break;
    case 15: transforms::fwdTxfm2d8x32N4(in, out, stride, tt, 8); break;
    case 16: transforms::fwdTxfm2d32x8N4(in, out, stride, tt, 8); break;
    case 17: transforms::fwdTxfm2d16x64N4(in, out, stride, tt, 8); break;
    case 18: transforms::fwdTxfm2d64x16N4(in, out, stride, tt, 8); break;
    default: break;
    }
}

}  // namespace

int main() {
    l16_rdo::initScans();
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_svt_tx_quant.txt");
    if (!f.good()) {
        std::printf("missing expected_svt_tx_quant.txt\n");
        return 2;
    }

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
    std::int32_t levelIn[64 * 64];
    std::uint8_t levels[8192];

    std::size_t rows = 0;
    std::size_t assertions = 0;
    std::size_t passed = 0;
    std::size_t failed = 0;
    std::size_t unsupported = 0;
    std::size_t catRows[16] = {0};
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (line.rfind("svt_tx_quant_vendor_v1", 0) == 0) continue;
        std::istringstream ss(line);
        std::string cat;
        ss >> cat;
        ++rows;
        auto check = [&](const char* field, std::uint64_t expected, std::uint64_t actual) {
            ++assertions;
            if (expected == actual) {
                ++passed;
            } else {
                ++failed;
                std::printf("MISMATCH %s %s expected=%llu actual=%llu\n", line.c_str(), field,
                            static_cast<unsigned long long>(expected),
                            static_cast<unsigned long long>(actual));
            }
        };

        if (cat == "fwd2d") {
            ++catRows[0];
            int ts = 0, tt = 0, pat = 0;
            std::uint32_t ih = 0, oh = 0;
            ss >> ts >> tt >> pat >> ih >> oh;
            const int w = kTxW[ts];
            const int h = kTxH[ts];
            std::memset(fwdIn, 0, sizeof(fwdIn));
            std::memset(fwdOut, 0, sizeof(fwdOut));
            fillFwd2d(pat, w, h, fwdIn);
            check("inHash", ih, hashI16Array(fwdIn, w * h));
            if (!transforms::fwdTxfmSupported(static_cast<transforms::TxSize>(ts),
                                               static_cast<transforms::TxType>(tt))) {
                ++unsupported;
                std::printf("UNSUPPORTED fwd2d ts=%d tt=%d pat=%d (port fwdTxfmSupported=false)\n",
                            ts, tt, pat);
                continue;
            }
            transforms::fwdTxfm2d(static_cast<transforms::TxSize>(ts), fwdIn, fwdOut,
                                   static_cast<std::uint32_t>(w),
                                   static_cast<transforms::TxType>(tt));
            check("outHash", oh, hashU32Array(fwdOut, w * h));
        } else if (cat == "fwd2d_n2" || cat == "fwd2d_n4") {
            const bool isN2 = (cat == "fwd2d_n2");
            ++catRows[isN2 ? 10 : 11];
            int ts = 0, tt = 0;
            std::uint32_t ih = 0, oh = 0;
            ss >> ts >> tt >> ih >> oh;
            const int w = kTxW[ts];
            const int h = kTxH[ts];
            std::memset(fwdIn, 0, sizeof(fwdIn));
            std::memset(fwdOut, 0, sizeof(fwdOut));
            fillFwd2d(1, w, h, fwdIn);
            check("inHash", ih, hashI16Array(fwdIn, w * h));
            if (!transforms::fwdTxfmSupported(static_cast<transforms::TxSize>(ts),
                                               static_cast<transforms::TxType>(tt))) {
                ++unsupported;
                std::printf("UNSUPPORTED %s ts=%d tt=%d (port fwdTxfmSupported=false)\n",
                            cat.c_str(), ts, tt);
                continue;
            }
            if (isN2) {
                portFwd2dN2(ts, fwdIn, fwdOut, static_cast<std::uint32_t>(w),
                             static_cast<transforms::TxType>(tt));
            } else {
                portFwd2dN4(ts, fwdIn, fwdOut, static_cast<std::uint32_t>(w),
                             static_cast<transforms::TxType>(tt));
            }
            check("outHash", oh, hashU32Array(fwdOut, w * h));
        } else if (cat == "inv2d") {
            ++catRows[1];
            int ts = 0, tt = 0, pat = 0;
            std::uint32_t ch = 0, dh = 0, oh = 0;
            ss >> ts >> tt >> pat >> ch >> dh >> oh;
            const int n = maxEob(ts);
            std::memset(quantIn, 0, sizeof(quantIn));
            fillInv2d(pat, n, quantIn);
            fillDst64(dstInit);
            std::memcpy(dst, dstInit, sizeof(dst));
            check("coeffHash", ch, hashU32Array(quantIn, n));
            check("dstInitHash", dh, fnv32(dstInit, sizeof(dstInit)));
            if (ts == 4) {
                std::int32_t full64[64 * 64] = {0};
                for (int r = 0; r < 32; ++r) {
                    for (int c = 0; c < 32; ++c) {
                        full64[r * 64 + c] = quantIn[r * 32 + c];
                    }
                }
                transforms::invTxfm2dAdd(static_cast<transforms::TxSize>(ts), full64, dst, 64,
                                          static_cast<transforms::TxType>(tt));
            } else {
                transforms::invTxfm2dAdd(static_cast<transforms::TxSize>(ts), quantIn, dst, 64,
                                          static_cast<transforms::TxType>(tt));
            }
            check("outHash", oh, fnv32(dst, sizeof(dst)));
        } else if (cat == "quant") {
            ++catRows[2];
            int bd = 0, qindex = 0, ts = 0, pat = 0;
            std::uint32_t ih = 0, qh = 0, dqh = 0;
            unsigned eob = 0;
            ss >> bd >> qindex >> ts >> pat >> ih >> qh >> dqh >> eob;
            const int n = maxEob(ts);
            const l16_rdo::ScanOrder& sc = l16_rdo::getScanOrder(ts, 0);
            std::memset(quantIn, 0, sizeof(quantIn));
            std::memset(qcoeff, 0, sizeof(qcoeff));
            std::memset(dqcoeff, 0, sizeof(dqcoeff));
            uint16_t peob = 0;
            fillQuant(bd, qindex, pat, n, quantIn);
            transforms::QuantTables qt;
            if (bd == 8) {
                transforms::buildQuantTables(qindex, qt);
                if (n == 16) {
                    transforms::quantizeFp4x4(quantIn, qt, sc.scan, qcoeff, dqcoeff, &peob);
                } else if (n == 64) {
                    transforms::quantizeFp8x8(quantIn, qt, sc.scan, qcoeff, dqcoeff, &peob);
                } else if (n == 256 && kLogScale[ts] == 0) {
                    transforms::quantizeFp16x16(quantIn, qt, sc.scan, qcoeff, dqcoeff, &peob);
                } else if (kLogScale[ts] == 1) {
                    transforms::quantizeFp32x32Facade(quantIn, n, qt, sc.scan, sc.iscan, qcoeff,
                                                        dqcoeff, &peob);
                } else if (ts == 4) {
                    transforms::quantizeFp64x64Token(quantIn, qt, sc.scan, qcoeff, dqcoeff, &peob);
                } else {
                    transforms::quantizeFp64x64Facade(quantIn, n, qt, sc.scan, sc.iscan, qcoeff,
                                                        dqcoeff, &peob);
                }
            } else {
                transforms::buildQuantTablesBd(qindex, bd, qt);
                transforms::quantizeFpHb(quantIn, qt, sc.scan, n, kLogScale[ts], qcoeff,
                                          dqcoeff, &peob);
            }
            check("inHash", ih, hashU32Array(quantIn, n));
            check("qHash", qh, hashU32Array(qcoeff, n));
            check("dqHash", dqh, hashU32Array(dqcoeff, n));
            check("eob", eob, peob);
        } else if (cat == "fwd1d") {
            ++catRows[3];
            int ty = 0, pat = 0;
            std::uint32_t ih = 0, oh = 0;
            ss >> ty >> pat >> ih >> oh;
            static const int sz[12] = {4, 8, 16, 32, 64, 4, 8, 16, 4, 8, 16, 32};
            std::memset(oneDIn, 0, sizeof(oneDIn));
            std::memset(oneDOut, 0, sizeof(oneDOut));
            fillOneD(pat, sz[ty], oneDIn);
            check("inHash", ih, hashU32Array(oneDIn, sz[ty]));
            portFwd1d(ty, oneDIn, oneDOut);
            check("outHash", oh, hashU32Array(oneDOut, sz[ty]));
        } else if (cat == "inv1d") {
            ++catRows[4];
            int ty = 0, pat = 0;
            std::uint32_t ih = 0, oh = 0;
            ss >> ty >> pat >> ih >> oh;
            static const int sz[12] = {4, 8, 16, 32, 64, 4, 8, 16, 4, 8, 16, 32};
            std::memset(oneDIn, 0, sizeof(oneDIn));
            std::memset(oneDOut, 0, sizeof(oneDOut));
            fillOneD(pat, sz[ty], oneDIn);
            check("inHash", ih, hashU32Array(oneDIn, sz[ty]));
            portInv1d(ty, oneDIn, oneDOut);
            check("outHash", oh, hashU32Array(oneDOut, sz[ty]));
        } else if (cat == "fwht") {
            ++catRows[5];
            int stride = 0, pat = 0;
            std::uint32_t ih = 0, oh = 0;
            ss >> stride >> pat >> ih >> oh;
            std::memset(fwhtIn, 0, sizeof(fwhtIn));
            std::memset(fwhtOut, 0, sizeof(fwhtOut));
            fillFwht(pat, stride, fwhtIn);
            check("inHash", ih, hashI16Array(fwhtIn, 4 * stride));
            transforms::fwdFwht4x4(fwhtIn, fwhtOut, static_cast<std::uint32_t>(stride));
            check("outHash", oh, hashU32Array(fwhtOut, 16));
        } else if (cat == "scan") {
            ++catRows[6];
            int ts = 0, tt = 0;
            std::uint32_t sh = 0, ish = 0;
            ss >> ts >> tt >> sh >> ish;
            const int n = maxEob(ts);
            const l16_rdo::ScanOrder& sc = l16_rdo::getScanOrder(ts, tt);
            check("scanHash", sh, hashI16Array(sc.scan, n));
            check("iscanHash", ish, hashI16Array(sc.iscan, n));
        } else if (cat == "default_scan") {
            ++catRows[7];
            int ts = 0;
            std::uint32_t sh = 0;
            ss >> ts >> sh;
            std::memset(scan, 0, sizeof(scan));
            if (ts == 0) transforms::defaultScan4x4(scan);
            else if (ts == 1) transforms::defaultScan8x8(scan);
            else if (ts == 2) transforms::defaultScan16x16(scan);
            else transforms::defaultScan32x32(scan);
            check("scanHash", sh, hashI16Array(scan, maxEob(ts)));
        } else if (cat == "token_scan64") {
            ++catRows[8];
            std::uint32_t sh = 0;
            ss >> sh;
            std::memset(scan, 0, sizeof(scan));
            transforms::defaultScan32x32(scan);
            check("scanHash", sh, hashI16Array(scan, 1024));
        } else if (cat == "levels") {
            ++catRows[9];
            int ts = 0, pat = 0;
            std::uint32_t ih = 0, lh = 0;
            ss >> ts >> pat >> ih >> lh;
            const int w = kTxW[ts];
            const int h = kTxH[ts];
            std::memset(levelIn, 0, sizeof(levelIn));
            std::memset(levels, 0, sizeof(levels));
            fillLevels(pat, w, h, levelIn);
            check("inHash", ih, hashU32Array(levelIn, w * h));
            l16_rdo::txbInitLevels(levelIn, w, h, levels);
            check("levelsHash", lh, fnv32(levels, sizeof(levels)));
        } else {
            std::printf("UNKNOWN ROW %s\n", line.c_str());
            ++failed;
        }
    }

    std::printf(
        "svt_tx_quant replay: rows=%zu assertions=%zu passed=%zu failed=%zu unsupported=%zu\n",
        rows, assertions, passed, failed, unsupported);
    std::printf(
        "categories: fwd2d=%zu inv2d=%zu quant=%zu fwd1d=%zu inv1d=%zu fwht=%zu scan=%zu "
        "default_scan=%zu token_scan64=%zu levels=%zu fwd2d_n2=%zu fwd2d_n4=%zu\n",
        catRows[0], catRows[1], catRows[2], catRows[3], catRows[4], catRows[5], catRows[6],
        catRows[7], catRows[8], catRows[9], catRows[10], catRows[11]);
    return failed == 0 ? 0 : 1;
}
