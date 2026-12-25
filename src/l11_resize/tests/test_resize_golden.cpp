// G-series independent-oracle golden test for the l11_resize surface (the
// resize 1D kernels + the superres decision). Reads the SAME golden the l9
// test reads: tools/golden_gen/expected_a11.txt, produced by
// tools/golden_gen/main_a11.c from the compiled SVT C (see
// tools/golden_gen/extract_a11.ps1). Expected values are NOT the port's own
// outputs and NOT hand-typed literals.
//
// Comparison discipline: integer outputs EXACT; the superres energy doubles
// at 1e-9 relative (same expression graph, same UCRT). Input regeneration
// checksums are hard-failed on mismatch (the shared test header discipline).

#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "resize.h"
#include "superres.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

struct Lcg {
    std::uint64_t s = 1;
    void seed(std::uint64_t v) { s = v; }
    std::uint8_t byte() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return (std::uint8_t)(s >> 56);
    }
    std::uint32_t u32() {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | (std::uint32_t)byte();
        return v;
    }
    double dbl(double lo, double hi) { return lo + (hi - lo) * ((double)(u32() >> 8) / 16777216.0); }
    void fillU8(std::uint8_t* buf, int n) {
        for (int i = 0; i < n; ++i) buf[i] = byte();
    }
};

int byteSum(const std::uint8_t* buf, int n) {
    int s = 0;
    for (int i = 0; i < n; ++i) s += buf[i];
    return s;
}

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_a11.txt";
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
        REQUIRE_MESSAGE(!tok.empty(), "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 500, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }
std::uint32_t tokU32(const std::vector<std::string>& t, int i) {
    return (std::uint32_t)std::strtoul(t[i].c_str(), nullptr, 10);
}
double tokD(const std::vector<std::string>& t, int i) { return std::strtod(t[i].c_str(), nullptr); }

bool closeD(double a, double b) { return std::fabs(a - b) <= 1e-9 * std::fabs(b); }

void requireChk(const std::vector<std::string>& t, int idx, int regenerated) {
    REQUIRE_MESSAGE(tokInt(t, idx) == regenerated, "input regeneration checksum mismatch at token " << idx);
}

}  // namespace

TEST_CASE("golden d2len/d2steps: down2 length/steps match compiled SVT C") {
    static const int lens[8] = {4, 8, 9, 16, 31, 32, 63, 64};
    int checked[2] = {0, 0};
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "d2len") {
            REQUIRE(t.size() == 4);
            CHECK(resize::getDown2Length(tokInt(t, 1), tokInt(t, 2)) == tokInt(t, 3));
            ++checked[0];
        } else if (t[0] == "d2steps") {
            REQUIRE(t.size() == 4);
            CHECK(resize::getDown2Steps(tokInt(t, 1), tokInt(t, 2)) == tokInt(t, 3));
            ++checked[1];
        }
    }
    CHECK(checked[0] == 8);
    CHECK(checked[1] == 8);
}

TEST_CASE("golden d2: down2_symeven/symodd match compiled SVT C") {
    static std::uint8_t in[96 * 128], outBuf[96];
    int checked = 0;
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "d2") continue;
        const int len = tokInt(t, 1);
        REQUIRE(t.size() == (size_t)(4 + (len + 1) / 2));
        lcg.seed(0xA4000 + checked);
        lcg.fillU8(in, 96 * 128);
        requireChk(t, 3, byteSum(in, len));
        std::memset(outBuf, 0xAA, sizeof(outBuf));
        if (len % 2 == 0)
            resize::down2Symeven(in, len, outBuf);
        else
            resize::down2Symodd(in, len, outBuf);
        for (int i = 0; i < (len + 1) / 2; ++i) CHECK(outBuf[i] == (std::uint8_t)tokU32(t, 4 + i));
        ++checked;
    }
    CHECK(checked == 8);
}

TEST_CASE("golden icore/interp: interpolation matches compiled SVT C") {
    static std::uint8_t in[96 * 128], outBuf[128];
    static const int lens[8] = {4, 8, 9, 16, 31, 32, 63, 64};
    int checked[2] = {0, 0};
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "icore") {
            const int inLen = tokInt(t, 1), outLen = tokInt(t, 2);
            REQUIRE(t.size() == (size_t)(5 + outLen));
            lcg.seed(0xA4100 + checked[0]);
            lcg.fillU8(in, 96 * 128);
            requireChk(t, 4, byteSum(in, inLen));
            const std::int16_t* filters = resize::chooseInterpFilter(inLen, outLen);
            CHECK((int)filters[0] == tokInt(t, 3));  // the table's first tap (the generator's filters[0][0])
            std::memset(outBuf, 0xAA, sizeof(outBuf));
            resize::interpolateCore(in, inLen, outBuf, outLen, filters);
            for (int i = 0; i < outLen; ++i) CHECK(outBuf[i] == (std::uint8_t)tokU32(t, 5 + i));
            ++checked[0];
        } else if (t[0] == "interp") {
            const int inLen = tokInt(t, 1), outLen = tokInt(t, 2);
            REQUIRE(t.size() == (size_t)(4 + outLen));
            lcg.seed(0xA4100 + checked[1]);
            lcg.fillU8(in, 96 * 128);
            requireChk(t, 3, byteSum(in, inLen));
            std::memset(outBuf, 0xAA, sizeof(outBuf));
            resize::interpolate(in, inLen, outBuf, outLen);
            for (int i = 0; i < outLen; ++i) CHECK(outBuf[i] == (std::uint8_t)tokU32(t, 4 + i));
            ++checked[1];
        }
    }
    CHECK(checked[0] == 8);
    CHECK(checked[1] == 8);
}

TEST_CASE("golden rmulti: resize_multistep matches compiled SVT C") {
    static std::uint8_t in[96 * 128], outBuf[128], otmp[256];
    static const int lens[8] = {4, 8, 9, 16, 31, 32, 63, 64};
    int checked = 0;
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "rmulti") continue;
        const int inLen = tokInt(t, 1), outLen = tokInt(t, 2);
        REQUIRE(t.size() == (size_t)(4 + outLen));
        lcg.seed(0xA4200 + checked);
        lcg.fillU8(in, 96 * 128);
        requireChk(t, 3, byteSum(in, inLen));
        std::memset(outBuf, 0xAA, sizeof(outBuf));
        resize::resizeMultistep(in, inLen, outBuf, outLen, otmp);
        for (int i = 0; i < outLen; ++i) CHECK(outBuf[i] == (std::uint8_t)tokU32(t, 4 + i));
        (void)lens;
        ++checked;
    }
    CHECK(checked == 6);
}

TEST_CASE("golden rplane/rplaneh: resize_plane matches compiled SVT C") {
    static std::uint8_t in[96 * 128], out[96 * 128];
    int checked[2] = {0, 0};
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "rplane") {
            const int w = tokInt(t, 1), h = tokInt(t, 2), w2 = tokInt(t, 3), h2 = tokInt(t, 4),
                      inStride = tokInt(t, 5), outStride = tokInt(t, 6);
            REQUIRE(t.size() == (size_t)(8 + w2 * h2));
            lcg.seed(0xA4300 + checked[0]);
            lcg.fillU8(in, 96 * 128);
            requireChk(t, 7, byteSum(in, 96 * 128));
            std::memset(out, 0xAA, sizeof(out));
            CHECK(resize::resizePlaneC(in, h, w, inStride, out, h2, w2, outStride));
            for (int r2 = 0; r2 < h2; ++r2)
                for (int i2 = 0; i2 < w2; ++i2)
                    CHECK(out[r2 * outStride + i2] == (std::uint8_t)tokU32(t, 8 + r2 * w2 + i2));
            ++checked[0];
        } else if (t[0] == "rplaneh") {
            const int w = tokInt(t, 1), h = tokInt(t, 2), w2 = tokInt(t, 3),
                      inStride = tokInt(t, 5), outStride = tokInt(t, 6);
            REQUIRE(t.size() == (size_t)(8 + h * w2));
            lcg.seed(0xA4300 + checked[1]);
            lcg.fillU8(in, 96 * 128);
            requireChk(t, 7, byteSum(in, 96 * 128));
            std::memset(out, 0xAA, sizeof(out));
            CHECK(resize::resizePlaneHorizontal(in, h, w, inStride, out, h, w2, outStride));
            for (int r2 = 0; r2 < h; ++r2)
                for (int i2 = 0; i2 < w2; ++i2)
                    CHECK(out[r2 * outStride + i2] == (std::uint8_t)tokU32(t, 8 + r2 * w2 + i2));
            ++checked[1];
        }
    }
    CHECK(checked[0] == 3);
    CHECK(checked[1] == 3);
}

TEST_CASE("golden srdenom/c2smi/futype/eq2t/srra: superres scalars match compiled SVT C") {
    int checked[5] = {0, 0, 0, 0, 0};
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "srdenom") {
            REQUIRE(t.size() == 3);
            CHECK((unsigned)resize::getDenomIdx((std::uint8_t)tokInt(t, 1)) == tokU32(t, 2));
            ++checked[0];
        } else if (t[0] == "c2smi") {
            REQUIRE(t.size() == 4);
            CHECK(resize::codedToSuperresMi(tokInt(t, 1), tokInt(t, 2)) == tokInt(t, 3));
            ++checked[1];
        } else if (t[0] == "futype") {
            REQUIRE(t.size() == 5);
            CHECK(resize::getFrameUpdateType(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3)) == tokInt(t, 4));
            ++checked[2];
        } else if (t[0] == "eq2t") {
            REQUIRE(t.size() == 4);
#ifndef NDEBUG
            // getEnergyByQ2Thresh defaults to assert(0) for frame_update_type
            // outside KF(0)/ARF(3); those golden rows pin the NDEBUG
            // fall-through return 0 only. Calling them in Debug would abort
            // on the reference's own assert (2026-12-25 ASan run).
            const int fut = tokInt(t, 2);
            if (fut != 0 && fut != 3) continue;
#endif
            CHECK(closeD(resize::getEnergyByQ2Thresh(tokInt(t, 1), tokInt(t, 2)), tokD(t, 3)));
            ++checked[3];
        } else if (t[0] == "srra") {
            REQUIRE(t.size() == 4);
            CHECK(resize::superresInRecodeAllowed((std::uint8_t)tokInt(t, 1), (std::uint8_t)tokInt(t, 2)) ==
                  tokInt(t, 3));
            ++checked[4];
        }
    }
    CHECK(checked[0] == 8);
    CHECK(checked[1] == 8);
    CHECK(checked[2] == 8);
#ifdef NDEBUG
    CHECK(checked[3] == 8);
#else
    CHECK(checked[3] == 4);
#endif
    CHECK(checked[4] == 8);
}

TEST_CASE("golden srdqe: get_superres_denom_from_qindex_energy matches compiled SVT C") {
    int checked = 0;
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "srdqe") continue;
        // tokens: srdqe qindex threshq threshp energy[1..16] denom
        REQUIRE(t.size() == 21);
        const int qindex = tokInt(t, 1);
        const double threshq = tokD(t, 2), threshp = tokD(t, 3);
        double energy[17];
        lcg.seed(0xA4500 + checked);
        for (int i = 1; i <= 16; ++i) energy[i] = lcg.dbl(0.0, 100000.0);
        for (int i = 1; i <= 16; ++i)
            REQUIRE_MESSAGE(std::fabs(energy[i] - tokD(t, 3 + i)) <= 1e-9 * std::fabs(tokD(t, 3 + i)),
                            "input regeneration drift at energy[" << i << "]");
        CHECK((unsigned)resize::getSuperresDenomFromQindexEnergy(qindex, energy, threshq, threshp) == tokU32(t, 20));
        ++checked;
    }
    CHECK(checked == 6);
}

TEST_CASE("golden tx164: the 16x4 H_DCT vector matches compiled SVT C") {
    int checked = 0;
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "tx164") continue;
        // tokens: tx164 chk coeff[64]; cases 0-3 LCG-filled, 4-6 constant 1/2/3
        REQUIRE(t.size() == 66);
        std::int16_t src16[16 * 4];
        lcg.seed(0xA4650 + checked);
        if (checked < 4) {
            for (int i = 0; i < 16 * 4; ++i) {
                const std::uint8_t lo = lcg.byte(), hi = lcg.byte();
                src16[i] = (std::int16_t)(lo | ((hi & 1) << 8));
            }
        } else {
            std::memset(src16, checked - 3, sizeof(src16));
        }
        const int chk = byteSum((const std::uint8_t*)src16, 16 * 4 * 2);
        REQUIRE_MESSAGE(tokInt(t, 1) == chk, "input regeneration checksum mismatch");
        std::int32_t coeff[16 * 4] = {0};
        resize::fwdDct2d16x4(src16, 16, coeff);
        for (int i = 0; i < 16 * 4; ++i)
            CHECK_MESSAGE(coeff[i] == tokInt(t, 2 + i), "tx164 coeff[" << i << "] mismatch");
        ++checked;
    }
    CHECK(checked == 7);
}

TEST_CASE("golden ahrf: analyze_hor_freq matches compiled SVT C") {
    static std::uint8_t img[128 * 144];
    int checked = 0;
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "ahrf") continue;
        REQUIRE(t.size() == 20);
        const int w = tokInt(t, 1), h = tokInt(t, 2), stride = tokInt(t, 3);
        lcg.seed(0xA4600 + checked);
        lcg.fillU8(img, 128 * 144);
        requireChk(t, 4, byteSum(img, 128 * 144));
        double energy[17] = {0};
        resize::analyzeHorFreq(img, w, h, stride, energy);
        for (int i = 1; i <= 15; ++i)
            CHECK_MESSAGE(closeD(energy[i], tokD(t, 4 + i)), "ahrf energy[" << i << "] mismatch");
        ++checked;
    }
    CHECK(checked == 4);
}

TEST_CASE("golden calcsp: calc_superres_params matches compiled SVT C") {
    static std::uint8_t img[128 * 144];
    int checked = 0;
    std::uint32_t seedCell = 34567;  // the reference's own static seed value
    Lcg lcg;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "calcsp") continue;
        REQUIRE(t.size() == 25);
        const int mode = tokInt(t, 1);
        resize::SuperresPcsCarrier pcs;
        resize::SuperresCfgCarrier cfg;
        resize::SuperresOutCarrier spr;
        cfg.superresMode = (std::uint8_t)mode;
        cfg.superresDenom = (std::uint8_t)tokInt(t, 2);
        cfg.superresKfDenom = (std::uint8_t)tokInt(t, 3);
        cfg.superresQthres = (std::uint8_t)tokInt(t, 4);
        cfg.superresKfQthres = (std::uint8_t)tokInt(t, 5);
        cfg.superresAutoSearchType = (std::uint8_t)tokInt(t, 6);
        pcs.frameType = tokInt(t, 7) ? 1 : 0;  // INTER : KEY
        pcs.allowIntrabc = tokInt(t, 8);
        pcs.allowScreenContentTools = tokInt(t, 9);
        pcs.pictureQp = (std::uint8_t)tokInt(t, 10);
        pcs.hierarchicalLevels = tokInt(t, 11);
        pcs.temporalLayerIndex = tokInt(t, 12);
        lcg.seed(0xA4700 + checked);
        lcg.fillU8(img, 128 * 144);
        pcs.enhancedY = img;
        pcs.enhancedWidth = 128;
        pcs.enhancedHeight = 128;
        pcs.enhancedYStride = 144;
        resize::calcSuperresParams(&pcs, cfg, &spr, &seedCell);
        CHECK((int)spr.superresDenom == tokInt(t, 13));
        CHECK(pcs.superresTotalRecodeLoop == tokInt(t, 14));
        CHECK(pcs.superresRecodeLoop == tokInt(t, 15));
        for (int i = 0; i <= 8; ++i) CHECK((unsigned)pcs.superresDenomArray[i] == tokU32(t, 16 + i));
        ++checked;
    }
    CHECK(checked == 8);
}
