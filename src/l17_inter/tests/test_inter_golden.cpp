// G4b independent-oracle golden test for the l17_inter warped-motion +
// RANSAC + inter-prediction pure surface.
//
// The expected values in tools/golden_gen/expected_a3w.txt come from the
// COMPILED SVT C (tools/golden_gen/main_a3w.c driving svt_a3w_gen.c, the
// verbatim extracts listed in that file's provenance comments - see
// tools/golden_gen/extract_a3w.ps1). They are NOT the port's own outputs and
// NOT hand-typed literals, so a shared misreading between port and test
// cannot pass both sides (the external-review finding this slice closes).
//
// The port's own self-authored tests (test_warped_motion.cpp,
// test_ransac.cpp, ...) remain; this file is the independent arbiter on top.
//
// COMPARISON DISCIPLINE (decided up front per the module's float rule):
// integer outputs are compared EXACTLY; double outputs (linsolve params,
// RANSAC models, model_rd curvfit) at 1e-9 ABSOLUTE - the goldens are
// emitted by the same UCRT math library the port links, so exact equality
// would hold; 1e-9 keeps the oracle robust to benign codegen reassociation
// and still catches any table or formula divergence. The warp checksums are
// exact integer folds. Parse failure, missing file, or an unknown function
// token is a HARD failure - a truncated golden must never read as green.
//
// NAMESPACES: the warp + ransac surfaces live in l17_inter; the
// inter_prediction.h surface (scale factors, dist-wtd, wedge sse, model_rd)
// lives in inter (the layer's shared namespace).

#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "inter_prediction.h"
#include "ransac.h"
#include "warped_motion.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using l17_inter::BlockSize;
using l17_inter::Correspondence;
using l17_inter::MotionModel;
using l17_inter::Mv;
using l17_inter::RansacMotion;
using l17_inter::TransformationType;
using l17_inter::WarpedMotionParams;
using inter::ConvolveParams;
using inter::ScaleFactors;
using inter::SubpelParams;

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_a3w.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<std::vector<std::string>> lines;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        REQUIRE_MESSAGE(tok.size() >= 2, "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 400, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }

long long tokI64(const std::vector<std::string>& t, int i) { return std::atoll(t[i].c_str()); }

std::uint32_t tokU32(const std::vector<std::string>& t, int i) {
    return (std::uint32_t)std::strtoul(t[i].c_str(), nullptr, 10);
}

std::uint64_t tokU64(const std::vector<std::string>& t, int i) {
    return (std::uint64_t)std::strtoull(t[i].c_str(), nullptr, 10);
}

double tokD(const std::vector<std::string>& t, int i) { return std::strtod(t[i].c_str(), nullptr); }

// The deterministic byte fill (mirrored verbatim from main_a3w.c).
std::uint8_t svtdPixel(int index, std::uint32_t salt) {
    std::uint32_t v = (std::uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (std::uint8_t)(v & 0xFF);
}

constexpr int kWrefStride = 96;
constexpr int kWrefDim = 96;
constexpr int kWpredStride = 96;

struct WarpFixture {
    std::uint8_t wref[kWrefStride * kWrefDim];
    std::uint8_t wpred[kWpredStride * kWrefDim];
    std::uint8_t hbd8[kWrefStride * kWrefDim];
    std::uint8_t hbd2[kWrefStride * kWrefDim];
    std::uint16_t hpred[kWpredStride * kWrefDim];
    std::uint16_t hconv[kWpredStride * kWrefDim];
    WarpFixture() {
        for (int i = 0; i < kWrefStride * kWrefDim; ++i) {
            wref[i] = svtdPixel(i, 0x3A3Au);
            const std::uint32_t v =
                ((std::uint32_t)svtdPixel(i, 0x6A5Au) << 2) | ((std::uint32_t)svtdPixel(i, 0x2B37u) & 3u);
            hbd8[i] = (std::uint8_t)(v >> 2);
            hbd2[i] = (std::uint8_t)(((v & 3u) << 6) & 0xFFu);
            hpred[i] = 0;
            hconv[i] = 0;
        }
    }
};

WarpFixture& warpFixture() {
    static WarpFixture fx;
    return fx;
}

// The checksum fold (mirrored verbatim from main_a3w.c).
std::uint32_t bufChecksum(const std::uint8_t* p, int stride, int w, int h) {
    std::uint32_t chk = 2166136261u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) chk = (chk * 16777619u) ^ p[r * stride + c];
    return chk;
}

std::uint32_t buf16Checksum(const std::uint16_t* p, int stride, int w, int h) {
    std::uint32_t chk = 2166136261u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) chk = (chk * 16777619u) ^ (std::uint32_t)p[r * stride + c];
    return chk;
}

void fillWm(WarpedMotionParams& wm, const int mats[6]) {
    wm.wmtype = l17_inter::Affine;
    wm.invalid = 0;
    for (int k = 0; k < 6; ++k) wm.wmmat[k] = mats[k];
    wm.alpha = wm.beta = wm.gamma = wm.delta = 0;
}

bool approxEq(double a, double b) { return std::fabs(a - b) < 1e-9; }

}  // namespace

TEST_CASE("golden rdiv64/rdiv32: resolve_divisor matches compiled SVT C") {
    int checked64 = 0, checked32 = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "rdiv64") {
            REQUIRE(t.size() == 4);
            std::int16_t shift = 0;
            const std::int16_t y = l17_inter::resolveDivisor64((std::uint64_t)tokU64(t, 1), &shift);
            CHECK((int)y == tokInt(t, 2));
            CHECK((int)shift == tokInt(t, 3));
            ++checked64;
        } else if (t[0] == "rdiv32") {
            REQUIRE(t.size() == 4);
            std::int16_t shift = 0;
            const std::int16_t y = l17_inter::resolveDivisor32((std::uint32_t)tokU32(t, 1), &shift);
            CHECK((int)y == tokInt(t, 2));
            CHECK((int)shift == tokInt(t, 3));
            ++checked32;
        }
    }
    CHECK(checked64 == 12);
    CHECK(checked32 == 10);
}

TEST_CASE("golden msnd/msdg: get_mult_shift matches compiled SVT C") {
    int checkedN = 0, checkedD = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "msnd") {
            REQUIRE(t.size() == 5);
            const std::int32_t got =
                l17_inter::getMultShiftNdiag((std::int64_t)tokI64(t, 1), (std::int16_t)tokInt(t, 2), tokInt(t, 3));
            CHECK((int)got == tokInt(t, 4));
            ++checkedN;
        } else if (t[0] == "msdg") {
            REQUIRE(t.size() == 5);
            const std::int32_t got =
                l17_inter::getMultShiftDiag((std::int64_t)tokI64(t, 1), (std::int16_t)tokInt(t, 2), tokInt(t, 3));
            CHECK((int)got == tokInt(t, 4));
            ++checkedD;
        }
    }
    CHECK(checkedN == 16);
    CHECK(checkedD == 16);
}

TEST_CASE("golden affval/shearval/shear: the affine gates + shear params match compiled SVT C") {
    int checkedAff = 0, checkedShearVal = 0, checkedShear = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "affval") {
            REQUIRE(t.size() == 3);
            WarpedMotionParams wm{};
            wm.wmtype = l17_inter::Affine;
            wm.wmmat[2] = tokInt(t, 1);
            CHECK((int)l17_inter::isAffineValid(&wm) == tokInt(t, 2));
            ++checkedAff;
        } else if (t[0] == "shearval") {
            REQUIRE(t.size() == 6);
            const bool got = l17_inter::isAffineShearAllowed((std::int16_t)tokInt(t, 1), (std::int16_t)tokInt(t, 2),
                                                             (std::int16_t)tokInt(t, 3), (std::int16_t)tokInt(t, 4));
            CHECK((int)got == tokInt(t, 5));
            ++checkedShearVal;
        } else if (t[0] == "shear") {
            REQUIRE(t.size() == 12);
            WarpedMotionParams wm;
            const int mats[6] = {tokInt(t, 6), tokInt(t, 7), tokInt(t, 8), tokInt(t, 9), tokInt(t, 10),
                                 tokInt(t, 11)};
            fillWm(wm, mats);
            const bool got = l17_inter::getShearParams(&wm);
            CHECK((int)got == tokInt(t, 1));
            CHECK((int)wm.alpha == tokInt(t, 2));
            CHECK((int)wm.beta == tokInt(t, 3));
            CHECK((int)wm.gamma == tokInt(t, 4));
            CHECK((int)wm.delta == tokInt(t, 5));
            ++checkedShear;
        }
    }
    CHECK(checkedAff == 9);
    CHECK(checkedShearVal == 12);
    CHECK(checkedShear == 10);
}

TEST_CASE("golden fproj: svt_find_projection matches compiled SVT C") {
    static const BlockSize bsizes[4] = {l17_inter::BLOCK_8X8, l17_inter::BLOCK_16X16, l17_inter::BLOCK_32X32,
                                        l17_inter::BLOCK_64X64};
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "fproj") continue;
        REQUIRE(t.size() == 46);
        REQUIRE(checked < 4);
        const int np = tokInt(t, 1);
        Mv mv;
        mv.x = (std::int16_t)tokInt(t, 3);
        mv.y = (std::int16_t)tokInt(t, 4);
        std::int32_t pts1[16], pts2[16];
        for (int k = 0; k < 2 * np; ++k) {
            pts1[k] = tokInt(t, 7 + k);
            pts2[k] = tokInt(t, 23 + k);
        }
        WarpedMotionParams wm{};
        wm.wmtype = l17_inter::Rotzoom;
        const bool got = l17_inter::findProjection(np, pts1, pts2, bsizes[checked], mv, &wm, tokInt(t, 5),
                                                   tokInt(t, 6));
        CHECK((int)got == tokInt(t, 39));
        for (int k = 0; k < 6; ++k) CHECK(wm.wmmat[k] == tokInt(t, 40 + k));
        ++checked;
    }
    CHECK(checked == 4);
}

TEST_CASE("golden warp/warpc/wplane: the warp kernels match compiled SVT C") {
    static const int mats[6][6] = {
        {0, 0, 65536, 0, 0, 65536},
        {512, -256, 66000, 100, -80, 65400},
        {-1024, 512, 65000, -200, 300, 65800},
        {2048, -1024, 64536, 300, -400, 66200},
        {-4096, 2048, 67000, -500, 600, 64000},
        {8192, -4096, 63500, 700, -800, 67500},
    };
    static const std::int16_t abgd[6][4] = {
        {0, 0, 0, 0}, {128, -96, 64, -32}, {-256, 192, -128, 96}, {384, -288, 224, -160},
        {-512, 384, -288, 224}, {640, -480, 352, -288},
    };
    WarpFixture& fx = warpFixture();
    int checkedWarp = 0, checkedWarpc = 0, checkedWplane = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "warp") {
            REQUIRE(t.size() == 13);
            const int c = tokInt(t, 1);
            int32_t mat[6];
            for (int k = 0; k < 6; ++k) mat[k] = tokInt(t, 2 + k);
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            memset(fx.wpred, 0, sizeof(fx.wpred));
            l17_inter::warpAffineC(mat, fx.wref, 64, 64, kWrefStride, fx.wpred, 0, 0, 64, 64, kWpredStride, 0, 0, &cp,
                                   abgd[c][0], abgd[c][1], abgd[c][2], abgd[c][3]);
            CHECK(bufChecksum(fx.wpred, kWpredStride, 64, 64) == tokU32(t, 12));
            ++checkedWarp;
        } else if (t[0] == "warpc") {
            REQUIRE(t.size() == 3);
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            memset(fx.wpred, 0, sizeof(fx.wpred));
            l17_inter::warpAffineC(mats[1], fx.wref, 64, 64, kWrefStride, fx.wpred, 8, 8, 32, 32, kWpredStride, 0, 0,
                                   &cp, abgd[1][0], abgd[1][1], abgd[1][2], abgd[1][3]);
            CHECK(bufChecksum(fx.wpred + 8 * kWpredStride + 8, kWpredStride, 32, 32) == tokU32(t, 2));
            ++checkedWarpc;
        } else if (t[0] == "wplane") {
            REQUIRE(t.size() == 10);
            const int c = tokInt(t, 1);
            WarpedMotionParams wm;
            const int matsIn[6] = {tokInt(t, 3), tokInt(t, 4), tokInt(t, 5), tokInt(t, 6), tokInt(t, 7),
                                   tokInt(t, 8)};
            fillWm(wm, matsIn);
            wm.wmtype = (c % 2) ? l17_inter::Affine : l17_inter::Rotzoom;
            wm.alpha = abgd[c][0];
            wm.beta = abgd[c][1];
            wm.gamma = abgd[c][2];
            wm.delta = abgd[c][3];
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            memset(fx.wpred, 0, sizeof(fx.wpred));
            l17_inter::warpPlane(&wm, fx.wref, 64, 64, kWrefStride, fx.wpred, 0, 0, 64, 64, kWpredStride, 0, 0, &cp);
            CHECK((int)wm.wmtype == tokInt(t, 2));
            for (int k = 0; k < 6; ++k) CHECK(wm.wmmat[k] == tokInt(t, 3 + k));
            CHECK(bufChecksum(fx.wpred, kWpredStride, 64, 64) == tokU32(t, 9));
            ++checkedWplane;
        }
    }
    CHECK(checkedWarp == 6);
    CHECK(checkedWarpc == 1);
    CHECK(checkedWplane == 6);
}

TEST_CASE("golden hbwarp/hbwarpc/hbwarp_comp: highbd warp matches compiled SVT C") {
    static const int mats[6][6] = {
        {0, 0, 65536, 0, 0, 65536},
        {512, -256, 66000, 100, -80, 65400},
        {-1024, 512, 65000, -200, 300, 65800},
        {2048, -1024, 64536, 300, -400, 66200},
        {-4096, 2048, 67000, -500, 600, 64000},
        {8192, -4096, 63500, 700, -800, 67500},
    };
    static const std::int16_t abgd[6][4] = {
        {0, 0, 0, 0}, {128, -96, 64, -32}, {-256, 192, -128, 96}, {384, -288, 224, -160},
        {-512, 384, -288, 224}, {640, -480, 352, -288},
    };
    WarpFixture& fx = warpFixture();
    int checkedH = 0, checkedC = 0, checkedComp = 0, checkedPlane = 0, checkedDispatch = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "hbwarp") {
            REQUIRE(t.size() == 13);
            const int c = tokInt(t, 1);
            std::int32_t mat[6];
            for (int k = 0; k < 6; ++k) mat[k] = tokInt(t, 2 + k);
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            std::memset(fx.hpred, 0, sizeof(fx.hpred));
            l17_inter::highbdWarpAffineC(mat, fx.hbd8, fx.hbd2, 64, 64, kWrefStride, kWrefStride, fx.hpred, 0, 0,
                                          64, 64, kWpredStride, 0, 0, 10, &cp, abgd[c][0], abgd[c][1], abgd[c][2],
                                          abgd[c][3]);
            CHECK(buf16Checksum(fx.hpred, kWpredStride, 64, 64) == tokU32(t, 12));
            ++checkedH;
        } else if (t[0] == "hbwarpc") {
            REQUIRE(t.size() == 3);
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            std::memset(fx.hpred, 0, sizeof(fx.hpred));
            l17_inter::highbdWarpAffineC(mats[1], fx.hbd8, fx.hbd2, 64, 64, kWrefStride, kWrefStride, fx.hpred, 8,
                                          8, 32, 32, kWpredStride, 0, 0, 10, &cp, abgd[1][0], abgd[1][1], abgd[1][2],
                                          abgd[1][3]);
            CHECK(buf16Checksum(fx.hpred + 8 * kWpredStride + 8, kWpredStride, 32, 32) == tokU32(t, 2));
            ++checkedC;
        } else if (t[0] == "hbwarp_comp") {
            REQUIRE(t.size() == 3);
            const int c = tokInt(t, 1);
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 7;
            cp.isCompound = 1;
            cp.dst = fx.hconv;
            cp.dstStride = kWpredStride;
            if (c == 0) {
                cp.doAverage = 0;
            } else if (c == 1) {
                cp.doAverage = 1;
                cp.useJntCompAvg = 0;
            } else {
                cp.doAverage = 1;
                cp.useJntCompAvg = 1;
                cp.fwdOffset = 10;
                cp.bckOffset = 6;
            }
            for (int k = 0; k < kWrefStride * kWrefDim; ++k) {
                fx.hpred[k] = 0;
                fx.hconv[k] = (std::uint16_t)(24576u + (((std::uint32_t)svtdPixel(k, 0x7C31u) << 6) |
                                                     ((std::uint32_t)svtdPixel(k, 0x1357u) & 63u)));
            }
            l17_inter::highbdWarpAffineC(mats[2], fx.hbd8, fx.hbd2, 64, 64, kWrefStride, kWrefStride, fx.hpred, 0,
                                          0, 64, 64, kWpredStride, 0, 0, 10, &cp, abgd[2][0], abgd[2][1], abgd[2][2],
                                          abgd[2][3]);
            if (c == 0) {
                CHECK(buf16Checksum(fx.hconv, kWpredStride, 64, 64) == tokU32(t, 2));
            } else {
                CHECK(buf16Checksum(fx.hpred, kWpredStride, 64, 64) == tokU32(t, 2));
            }
            ++checkedComp;
        } else if (t[0] == "hbwplane") {
            REQUIRE(t.size() == 10);
            const int c = tokInt(t, 1);
            WarpedMotionParams wm;
            const int matsIn[6] = {tokInt(t, 3), tokInt(t, 4), tokInt(t, 5), tokInt(t, 6), tokInt(t, 7),
                                   tokInt(t, 8)};
            fillWm(wm, matsIn);
            wm.wmtype = (c % 2) ? l17_inter::Affine : l17_inter::Rotzoom;
            wm.alpha = abgd[c][0];
            wm.beta = abgd[c][1];
            wm.gamma = abgd[c][2];
            wm.delta = abgd[c][3];
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            std::memset(fx.hpred, 0, sizeof(fx.hpred));
            l17_inter::highbdWarpPlane(&wm, fx.hbd8, fx.hbd2, 64, 64, kWrefStride,
                                        reinterpret_cast<std::uint8_t*>(fx.hpred), 0, 0, 64, 64, kWpredStride,
                                        0, 0, 10, &cp);
            CHECK((int)wm.wmtype == tokInt(t, 2));
            for (int k = 0; k < 6; ++k) CHECK(wm.wmmat[k] == tokInt(t, 3 + k));
            CHECK(buf16Checksum(fx.hpred, kWpredStride, 64, 64) == tokU32(t, 9));
            ++checkedPlane;
        } else if (t[0] == "hwplane") {
            REQUIRE(t.size() == 10);
            const int useHbd = tokInt(t, 1);
            WarpedMotionParams wm;
            const int matsIn[6] = {tokInt(t, 3), tokInt(t, 4), tokInt(t, 5), tokInt(t, 6), tokInt(t, 7),
                                   tokInt(t, 8)};
            fillWm(wm, matsIn);
            wm.wmtype = l17_inter::Rotzoom;
            wm.alpha = abgd[2][0];
            wm.beta = abgd[2][1];
            wm.gamma = abgd[2][2];
            wm.delta = abgd[2][3];
            ConvolveParams cp{};
            cp.round0 = 3;
            cp.round1 = 2;
            if (useHbd) {
                std::memset(fx.hpred, 0, sizeof(fx.hpred));
                l17_inter::av1WarpPlane(&wm, 1, 10, fx.hbd8, fx.hbd2, 64, 64, kWrefStride,
                                              reinterpret_cast<std::uint8_t*>(fx.hpred), 0, 0, 64, 64,
                                              kWpredStride, 0, 0, &cp);
                CHECK((int)wm.wmtype == tokInt(t, 2));
                for (int k = 0; k < 6; ++k) CHECK(wm.wmmat[k] == tokInt(t, 3 + k));
                CHECK(buf16Checksum(fx.hpred, kWpredStride, 64, 64) == tokU32(t, 9));
            } else {
                std::memset(fx.wpred, 0, sizeof(fx.wpred));
                l17_inter::av1WarpPlane(&wm, 0, 8, fx.wref, nullptr, 64, 64, kWrefStride, fx.wpred, 0, 0,
                                              64, 64, kWpredStride, 0, 0, &cp);
                CHECK((int)wm.wmtype == tokInt(t, 2));
                for (int k = 0; k < 6; ++k) CHECK(wm.wmmat[k] == tokInt(t, 3 + k));
                CHECK(bufChecksum(fx.wpred, kWpredStride, 64, 64) == tokU32(t, 9));
            }
            ++checkedDispatch;
        }
    }
    CHECK(checkedH == 6);
    CHECK(checkedC == 1);
    CHECK(checkedComp == 3);
    CHECK(checkedPlane == 6);
    CHECK(checkedDispatch == 2);
}

TEST_CASE("golden selsamp: svt_aom_select_samples matches compiled SVT C") {
    static const int lens[4] = {4, 6, 8, 12};
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "selsamp") continue;
        const int c = tokInt(t, 1);
        REQUIRE(t.size() == (size_t)(6 + 4 * lens[c]));
        REQUIRE(checked < 4);
        const int len = lens[c];
        Mv mv;
        mv.x = (std::int16_t)tokInt(t, 2);
        mv.y = (std::int16_t)tokInt(t, 3);
        std::int32_t pts[24], ptsInref[24], pts0[24], ptsInref0[24];
        for (int k = 0; k < len; ++k) {
            pts0[2 * k + 0] = -32 + k * 8;
            pts0[2 * k + 1] = -24 + ((k * 13) % 40);
            ptsInref0[2 * k + 0] = pts0[2 * k + 0] + ((k % 3) - 1) * (c + 1) * 6;
            ptsInref0[2 * k + 1] = pts0[2 * k + 1] + ((k % 2) ? -1 : 1) * (c + 1) * 5;
        }
        memcpy(pts, pts0, sizeof(pts));
        memcpy(ptsInref, ptsInref0, sizeof(ptsInref));
        const std::uint8_t ret = l17_inter::selectSamples(mv, pts, ptsInref, len, l17_inter::BLOCK_16X16);
        CHECK((unsigned)ret == tokU32(t, 5));
        int base = 6;
        for (int k = 0; k < len; ++k) {
            CHECK(pts[2 * k] == tokInt(t, base + 2 * k));
            CHECK(pts[2 * k + 1] == tokInt(t, base + 2 * k + 1));
        }
        base = 6 + 2 * len;
        for (int k = 0; k < len; ++k) {
            CHECK(ptsInref[2 * k] == tokInt(t, base + 2 * k));
            CHECK(ptsInref[2 * k + 1] == tokInt(t, base + 2 * k + 1));
        }
        ++checked;
    }
    CHECK(checked == 4);
}

TEST_CASE("golden lcg: the random.h family matches compiled SVT C") {
    static const std::uint32_t seeds[5] = {1u, 0xDEADBEEFu, 12345u, 0xAAAAAAAAu, 7u};
    (void)seeds;
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "lcg") continue;
        const std::uint32_t seed = tokU32(t, 1);
        const std::string op = t[2];
        std::uint32_t st = seed;
        if (op == "n") {
            REQUIRE(t.size() == 4);
            CHECK(l17_inter::lcgNext(&st) == tokU32(t, 3));
        } else if (op == "r16") {
            REQUIRE(t.size() == 4);
            CHECK(l17_inter::lcgRand16(&st) == tokU32(t, 3));
        } else if (op == "ri") {
            REQUIRE(t.size() == 5);
            CHECK(l17_inter::lcgRandint(&st, tokU32(t, 3)) == tokU32(t, 4));
        } else if (op == "rr") {
            REQUIRE(t.size() == 6);
            CHECK(l17_inter::lcgRandrange(&st, tokU32(t, 3), tokU32(t, 4)) == tokU32(t, 5));
        } else if (op == "pk") {
            REQUIRE(t.size() == 8);
            int out[4];
            l17_inter::lcgPick(tokInt(t, 3), 4, out, &st);
            for (int k = 0; k < 4; ++k) CHECK(out[k] == tokInt(t, 4 + k));
        } else {
            FAIL("unknown lcg op: " << op);
        }
        ++checked;
    }
    CHECK(checked == 25);
}

TEST_CASE("golden lins: linsolve matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "lins") continue;
        const int n = tokInt(t, 1);
        const int kase = tokInt(t, 2);
        if (n == 2) {
            REQUIRE(t.size() == 6);
            double a[4], b[2], x[2] = {0, 0};
            if (kase == 0) {
                a[0] = 4.0; a[1] = 1.0; a[2] = 2.0; a[3] = 3.0;
                b[0] = 5.0; b[1] = 6.0;
            } else {
                a[0] = 1.0; a[1] = 2.0; a[2] = 2.0; a[3] = 4.0;
                b[0] = 1.0; b[1] = 2.0;
            }
            const std::int32_t got = l17_inter::linsolve(2, a, 2, b, x);
            CHECK((int)got == tokInt(t, 3));
            CHECK(approxEq(x[0], tokD(t, 4)));
            CHECK(approxEq(x[1], tokD(t, 5)));
        } else {
            REQUIRE(t.size() == 7);
            double a[9] = {2, 1, -1, -3, -1, 2, -2, 1, 2};
            double b[3] = {8, -11, -3}, x[3] = {0, 0, 0};
            const std::int32_t got = l17_inter::linsolve(3, a, 3, b, x);
            CHECK((int)got == tokInt(t, 3));
            CHECK(approxEq(x[0], tokD(t, 4)));
            CHECK(approxEq(x[1], tokD(t, 5)));
            CHECK(approxEq(x[2], tokD(t, 6)));
        }
        ++checked;
    }
    CHECK(checked == 3);
}

TEST_CASE("golden ftrn/frtz/faff: the RANSAC fitting trio matches compiled SVT C") {
    int checkedFtrn = 0, checkedFrtz = 0, checkedFaff = 0;
    for (const auto& t : loadGoldenLines()) {
        const int kind = tokInt(t, 1);
        Correspondence pts[8];
        int idx[8];
        double params[6] = {0, 0, 0, 0, 0, 0};
        for (int g = 0; g < 8; ++g) {
            const int gx = g % 4, gy = g / 4;
            pts[g].x = 16 * gx;
            pts[g].y = 16 * gy;
            pts[g].rx = pts[g].x + (kind == 0 ? 3 : (gx - 1) * 2) + (g % 2);
            pts[g].ry = pts[g].y + (kind == 0 ? -2 : (gy - 1) * 2) - (g % 2);
        }
        for (int g = 0; g < 8; ++g) idx[g] = g;
        if (t[0] == "ftrn") {
            REQUIRE(t.size() == 9);
            const bool got = l17_inter::findTranslation(pts, idx, 8, params);
            CHECK((int)got == tokInt(t, 2));
            for (int k = 0; k < 6; ++k) CHECK_MESSAGE(approxEq(params[k], tokD(t, 3 + k)), "ftrn param " << k);
            ++checkedFtrn;
        } else if (t[0] == "frtz") {
            REQUIRE(t.size() == 9);
            const bool got = l17_inter::findRotzoom(pts, idx, 8, params);
            CHECK((int)got == tokInt(t, 2));
            for (int k = 0; k < 6; ++k) CHECK_MESSAGE(approxEq(params[k], tokD(t, 3 + k)), "frtz param " << k);
            ++checkedFrtz;
        } else if (t[0] == "faff") {
            REQUIRE(t.size() == 9);
            const bool got = l17_inter::findAffine(pts, idx, 8, params);
            CHECK((int)got == tokInt(t, 2));
            for (int k = 0; k < 6; ++k) CHECK_MESSAGE(approxEq(params[k], tokD(t, 3 + k)), "faff param " << k);
            ++checkedFaff;
        }
    }
    CHECK(checkedFtrn == 3);
    CHECK(checkedFrtz == 3);
    CHECK(checkedFaff == 3);
}

TEST_CASE("golden strn/saff/cmpmo/isbmo: the scoring + comparison pair matches compiled SVT C") {
    int checkedStrn = 0, checkedSaff = 0;
    int gotIsbA = -1;
    for (const auto& t : loadGoldenLines()) {
        Correspondence pts[8];
        for (int g = 0; g < 8; ++g) {
            const int gx = g % 4, gy = g / 4;
            pts[g].x = 16 * gx;
            pts[g].y = 16 * gy;
            pts[g].rx = pts[g].x + 2 + (g % 3);
            pts[g].ry = pts[g].y - 1 - (g % 2);
        }
        const double mat[6] = {2.5, -1.25, 1.0, 0.0, 0.0, 1.0};
        if (t[0] == "strn") {
            REQUIRE(t.size() >= 4);
            RansacMotion m{};
            int inl[16];
            m.inlier_indices = inl;
            l17_inter::scoreTranslation(mat, pts, 8, &m);
            CHECK(m.num_inliers == tokInt(t, 1));
            CHECK(approxEq(m.sse, tokD(t, 2)));
            for (int g = 0; g < m.num_inliers; ++g) CHECK(inl[g] == tokInt(t, 3 + g));
            ++checkedStrn;
        } else if (t[0] == "saff") {
            REQUIRE(t.size() >= 4);
            RansacMotion m{};
            int inl[16];
            m.inlier_indices = inl;
            l17_inter::scoreAffine(mat, pts, 8, &m);
            CHECK(m.num_inliers == tokInt(t, 1));
            CHECK(approxEq(m.sse, tokD(t, 2)));
            for (int g = 0; g < m.num_inliers; ++g) CHECK(inl[g] == tokInt(t, 3 + g));
            ++checkedSaff;
        } else if (t[0] == "cmpmo") {
            REQUIRE(t.size() == 3);
            RansacMotion a{}, b{};
            a.num_inliers = 6;
            a.sse = 3.375;
            b.num_inliers = 4;
            b.sse = 3.5;
            CHECK(l17_inter::compareMotions(&a, &b) == tokInt(t, 1));
            CHECK(l17_inter::compareMotions(&b, &a) == tokInt(t, 2));
        } else if (t[0] == "isbmo") {
            REQUIRE(t.size() == 3);
            RansacMotion a{}, b{};
            a.num_inliers = 6;
            a.sse = 3.375;
            b.num_inliers = 4;
            b.sse = 3.5;
            gotIsbA = (int)l17_inter::isBetterMotion(&a, &b);
            CHECK(gotIsbA == tokInt(t, 1));
            CHECK((int)l17_inter::isBetterMotion(&b, &a) == tokInt(t, 2));
        }
    }
    CHECK(checkedStrn == 1);
    CHECK(checkedSaff == 1);
    CHECK(gotIsbA == 1);
}

TEST_CASE("golden ransac: svt_aom_ransac end-to-end matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "ransac") continue;
        REQUIRE(t.size() >= 11);
        const int c = tokInt(t, 1);
        static const TransformationType types[3] = {l17_inter::Translation, l17_inter::Rotzoom, l17_inter::Affine};
        const int npoints = 24;
        Correspondence pts[24];
        for (int g = 0; g < npoints; ++g) {
            const int gx = g % 6, gy = g / 6;
            pts[g].x = 10 * gx + 3 * gy;
            pts[g].y = 10 * gy - 2 * gx;
            if (g % 7 == 3) {
                pts[g].rx = pts[g].x + 40 + g;
                pts[g].ry = pts[g].y - 35 - g;
            } else {
                pts[g].rx = pts[g].x + 5 + (g % 2);
                pts[g].ry = pts[g].y + 3 - (g % 2);
            }
        }
        MotionModel mm[1];
        int inl[2 * 24];
        mm[0].inliers = inl;
        mm[0].num_inliers = 0;
        bool allocFailed = false;
        const bool ok = l17_inter::svtAomRansac(pts, npoints, types[c], mm, 1, &allocFailed);
        CHECK((int)ok == tokInt(t, 2));
        CHECK((int)allocFailed == tokInt(t, 3));
        CHECK(mm[0].num_inliers == tokInt(t, 4));
        for (int k = 0; k < 6; ++k) CHECK_MESSAGE(approxEq(mm[0].params[k], tokD(t, 5 + k)), "ransac param " << k);
        const int nInlTok = (int)t.size() - 11;
        REQUIRE(mm[0].num_inliers * 2 == nInlTok);
        for (int k = 0; k < mm[0].num_inliers * 2; ++k) CHECK(inl[k] == tokInt(t, 11 + k));
        ++checked;
    }
    CHECK(checked == 3);
}

TEST_CASE("golden divm/mcmp/rdist: the inter misc surface matches compiled SVT C") {
    int checkedDivm = 0, checkedMcmp = 0, checkedRdist = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "divm") {
            REQUIRE(t.size() == 3);
            CHECK(inter::divMult[tokInt(t, 1)] == tokInt(t, 2));
            ++checkedDivm;
        } else if (t[0] == "mcmp") {
            REQUIRE(t.size() == 3);
            CHECK((int)inter::isMaskedCompoundType((inter::CompoundType)tokInt(t, 1)) == tokInt(t, 2));
            ++checkedMcmp;
        } else if (t[0] == "rdist") {
            REQUIRE(t.size() == 6);
            const std::int32_t got = inter::getRelativeDistEnc(tokInt(t, 1) != 0, tokInt(t, 2), tokInt(t, 3),
                                                               tokInt(t, 4));
            CHECK((int)got == tokInt(t, 5));
            ++checkedRdist;
        }
    }
    CHECK(checkedDivm == 32);
    CHECK(checkedMcmp == 5);
    CHECK(checkedRdist == 33);
}

TEST_CASE("golden sfps/setupsf/sfx/sfy/sfu/hass: the scale-factor chain matches compiled SVT C") {
    int checkedSfps = 0, checkedSetupsf = 0, checkedHass = 0;
    int checkedSfx = 0, checkedSfy = 0, checkedSfu = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "sfps") {
            REQUIRE(t.size() == 5);
            const std::int32_t v = inter::getFixedPointScaleFactor(tokInt(t, 1), tokInt(t, 2));
            CHECK((int)v == tokInt(t, 3));
            CHECK((int)inter::fixedPointScaleToCoarsePointScale(v) == tokInt(t, 4));
            ++checkedSfps;
        } else if (t[0] == "setupsf") {
            REQUIRE(t.size() == 9);
            ScaleFactors sf{};
            inter::setupScaleFactorsForFrame(&sf, tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4));
            CHECK((int)sf.xScaleFp == tokInt(t, 5));
            CHECK((int)sf.yScaleFp == tokInt(t, 6));
            CHECK((int)sf.xStepQ4 == tokInt(t, 7));
            CHECK((int)sf.yStepQ4 == tokInt(t, 8));
            ++checkedSetupsf;
        } else if (t[0] == "sfx" || t[0] == "sfy" || t[0] == "sfu") {
            REQUIRE(t.size() == (size_t)(t[0] == "sfu" ? 3 : 4));
            ScaleFactors sf{};
            sf.xScaleFp = tokInt(t, 2);
            sf.yScaleFp = tokInt(t, 2);
            const int val = tokInt(t, 1);
            if (t[0] == "sfx") {
                CHECK((int)inter::scaledX(val, &sf) == tokInt(t, 3));
                ++checkedSfx;
            } else if (t[0] == "sfy") {
                CHECK((int)inter::scaledY(val, &sf) == tokInt(t, 3));
                ++checkedSfy;
            } else {
                CHECK((int)inter::unscaledValue(val, &sf) == tokInt(t, 2));
                ++checkedSfu;
            }
        } else if (t[0] == "hass") {
            REQUIRE(t.size() == 7);
            SubpelParams sp{};
            sp.xs = tokInt(t, 1);
            sp.ys = tokInt(t, 2);
            sp.subpelX = tokInt(t, 1) * 16;
            sp.subpelY = tokInt(t, 2) * 16;
            inter::revertScaleExtraBits(&sp);
            CHECK((int)sp.subpelX == tokInt(t, 3));
            CHECK((int)sp.subpelY == tokInt(t, 4));
            CHECK((int)sp.xs == tokInt(t, 5));
            CHECK((int)sp.ys == tokInt(t, 6));
            ++checkedHass;
        }
    }
    CHECK(checkedSfps == 64);
    CHECK(checkedSetupsf == 6);
    CHECK(checkedSfx == 30);
    CHECK(checkedSfy == 30);
    CHECK(checkedSfu == 30);
    CHECK(checkedHass == 16);
}

TEST_CASE("golden dwca: dist_wtd_comp_weight_assign matches compiled SVT C") {
    int checked = 0, checked0 = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "dwca") {
            REQUIRE(t.size() == 10);
            int fwdOff = -1, bckOff = -1, use = -1;
            inter::distWtdCompWeightAssign(true, tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4),
                                           tokInt(t, 5), tokInt(t, 6), &fwdOff, &bckOff, &use, 1);
            CHECK(use == tokInt(t, 7));
            CHECK(fwdOff == tokInt(t, 8));
            CHECK(bckOff == tokInt(t, 9));
            ++checked;
        } else if (t[0] == "dwca0") {
            REQUIRE(t.size() == 5);
            int fwdOff = -1, bckOff = -1, use = -1;
            inter::distWtdCompWeightAssign(false, tokInt(t, 1), 0, 0, 0, 0, 0, &fwdOff, &bckOff, &use, 0);
            CHECK(use == tokInt(t, 2));
            CHECK(fwdOff == tokInt(t, 3));
            CHECK(bckOff == tokInt(t, 4));
            ++checked0;
        }
    }
    CHECK(checked == 24);
    CHECK(checked0 == 24);
}

TEST_CASE("golden wsse: wedge_sse_from_residuals matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "wsse") continue;
        REQUIRE(t.size() == 3);
        const int n = tokInt(t, 1);
        std::int16_t r1[64], d[64];
        std::uint8_t m[64];
        for (int i = 0; i < 64; ++i) {
            r1[i] = (std::int16_t)((i * 37 % 61) - 30);
            d[i] = (std::int16_t)((i * 53 % 47) - 23);
            m[i] = (std::uint8_t)(i * 11 % 64);
        }
        if (checked == 4) {
            // The INT16-clamp boundary fixture: big partial terms (the m
            // table stays the base fill, as in the generator).
            for (int i = 0; i < 64; ++i) {
                r1[i] = (i % 2) ? 16000 : -16000;
                d[i] = (i % 3) ? 12000 : -12000;
            }
        }
        CHECK(inter::wedgeSseFromResiduals(r1, d, m, n) == tokU64(t, 2));
        ++checked;
    }
    CHECK(checked == 5);
}

TEST_CASE("golden mrdn/mrdl/mrds/mrdc: the model_rd family matches compiled SVT C") {
    int checkedMrdn = 0, checkedMrdl = 0, checkedMrds = 0, checkedMrdc = 0;
    static const int bsizesC[5] = {l17_inter::BLOCK_8X8, l17_inter::BLOCK_16X16, l17_inter::BLOCK_32X32,
                                   l17_inter::BLOCK_64X64, l17_inter::BLOCK_4X4};
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "mrdn") {
            REQUIRE(t.size() == 4);
            std::int32_t r = -1, d = -1;
            inter::modelRdNorm((std::int32_t)tokU32(t, 1), &r, &d);
            CHECK((int)r == tokInt(t, 2));
            CHECK((int)d == tokInt(t, 3));
            ++checkedMrdn;
        } else if (t[0] == "mrdl") {
            REQUIRE(t.size() == 6);
            std::int32_t rate = -1;
            std::int64_t dist = -1;
            inter::modelRdFromVarLapndz((std::int64_t)tokU64(t, 1), (std::uint32_t)tokU32(t, 2),
                                        (std::uint32_t)tokU32(t, 3), &rate, &dist);
            CHECK((int)rate == tokInt(t, 4));
            CHECK((std::int64_t)tokI64(t, 5) == dist);
            ++checkedMrdl;
        } else if (t[0] == "mrds") {
            REQUIRE(t.size() == 8);
            std::uint32_t rate = 0;
            std::uint64_t dist = 0;
            inter::modelRdFromSse(tokInt(t, 2), (std::int16_t)tokU32(t, 3), 8, tokU64(t, 5), &rate, &dist,
                                  (std::uint8_t)tokInt(t, 4));
            CHECK(rate == tokU32(t, 6));
            CHECK(dist == tokU64(t, 7));
            ++checkedMrds;
        } else if (t[0] == "mrdc") {
            REQUIRE(t.size() == 6);
            double rateF = -1.0, distF = -1.0;
            inter::modelRdCurvfit(bsizesC[checkedMrdc / 4], tokD(t, 2), tokD(t, 3), &rateF, &distF);
            CHECK_MESSAGE(approxEq(rateF, tokD(t, 4)), "mrdc rateF #" << checkedMrdc);
            CHECK_MESSAGE(approxEq(distF, tokD(t, 5)), "mrdc distF #" << checkedMrdc);
            ++checkedMrdc;
        }
    }
    CHECK(checkedMrdn == 8);
    CHECK(checkedMrdl == 18);
    CHECK(checkedMrds == 24);
    CHECK(checkedMrdc == 20);
}
