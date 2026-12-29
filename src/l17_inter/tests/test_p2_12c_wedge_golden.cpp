// Compiled-SVT golden for the WEDGE arm:
//   pick_interinter_mask -> pick_interinter_wedge -> pick_wedge
// plus pick_wedge_fixed_sign.
// Expected rows are emitted by tools/golden_gen/golden_wedge (main_wedge.c
// compiles the pinned vendor wedge functions and tables directly).
#include <doctest.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "inter_prediction.h"

namespace {

constexpr int kOracleQuantizer = 256;
constexpr uint32_t kOracleFullLambda = 33847u;

std::uint8_t g_src[64 * 64];
std::uint8_t g_p0[32 * 32];
std::uint8_t g_p1[32 * 32];
std::int16_t g_r1[32 * 32];
std::int16_t g_diff10[32 * 32];

void fillFixture(int pattern) {
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            g_src[y * 64 + x] = (std::uint8_t)((x * 7 + y * 13 + 11) & 255);
    for (int i = 0; i < 32 * 32; ++i) {
        g_p0[i] = (std::uint8_t)((i * 37 + 17) & 255);
        g_p1[i] = (std::uint8_t)((i * 29 + 5) & 255);
        if (pattern == 0) {
            g_r1[i] = (std::int16_t)(((i * 53) % 129) - 64);
            g_diff10[i] = (std::int16_t)(((i * 19) % 129) - 64);
        } else {
            g_r1[i] = 0;
            g_diff10[i] = 0;
        }
    }
}

std::uint32_t fnvMask(const std::uint8_t* p, int n) {
    std::uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int blockWide(int bsize);
int blockHigh(int bsize);

std::uint32_t allMasksHash(int bsize) {
    const int bw = blockWide(bsize);
    const int bh = blockHigh(bsize);
    const int n = bw * bh;
    const int types = 1 << inter::getWedgeBitsLookup(bsize);
    std::uint32_t h = 2166136261u;
    for (int t = 0; t < types; ++t) {
        for (int sign = 0; sign < 2; ++sign) {
            const std::uint8_t* m = inter::getContiguousSoftMask(t, sign, bsize);
            for (int i = 0; i < n; ++i) {
                h ^= m[i];
                h *= 16777619u;
            }
        }
    }
    return h;
}

int blockWide(int bsize) {
    static const int w[] = {4,4,8,8,8,16,16,16,32,32,32,64,64,64,128,128,4,16,8,32,16,64};
    return w[bsize];
}
int blockHigh(int bsize) {
    static const int h[] = {4,8,4,8,16,8,16,32,16,32,64,32,64,128,64,128,16,4,32,8,64,16};
    return h[bsize];
}

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_wedge.txt";
    std::ifstream in(path, std::ios::binary);
    REQUIRE_MESSAGE(in.good(), "missing " << path);
    std::vector<std::vector<std::string>> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        lines.push_back(tok);
    }
    return lines;
}

}  // namespace

TEST_CASE("golden wedge: pickInterinterMask WEDGE branch matches compiled SVT C") {
    inter::initWedgeMasks();
    const auto lines = loadGoldenLines();
    REQUIRE(lines.size() == 55);
    REQUIRE(lines[0].size() == 3);
    CHECK(lines[0][0] == "wedge_vendor_v1");
    CHECK(std::atoi(lines[0][1].c_str()) == kOracleQuantizer);
    CHECK(std::strtoul(lines[0][2].c_str(), nullptr, 10) == kOracleFullLambda);

    int checkedWedge = 0;
    int checkedFixed = 0;
    for (std::size_t li = 1; li < lines.size(); ++li) {
        const auto& t = lines[li];
        if (t[0] == "wedge") {
            REQUIRE(t.size() == 13);
            const int bsize = std::atoi(t[1].c_str());
            const int pattern = std::atoi(t[2].c_str());
            const int useRate = std::atoi(t[3].c_str());
            const int expectTypes = std::atoi(t[4].c_str());
            const int expectIndex = std::atoi(t[5].c_str());
            const int expectSign = std::atoi(t[6].c_str());
            const std::uint32_t expectSelHash = (std::uint32_t)std::strtoul(t[7].c_str(), nullptr, 10);
            const std::uint32_t expectAllHash = (std::uint32_t)std::strtoul(t[8].c_str(), nullptr, 10);
            const std::uint64_t expectSse = std::strtoull(t[9].c_str(), nullptr, 10);
            const std::uint32_t expectRate = (std::uint32_t)std::strtoul(t[10].c_str(), nullptr, 10);
            const std::int64_t expectDist = std::strtoll(t[11].c_str(), nullptr, 10);
            const std::int64_t expectRd = std::strtoll(t[12].c_str(), nullptr, 10);
            CAPTURE(bsize); CAPTURE(pattern); CAPTURE(useRate);

            fillFixture(pattern);
            inter::WedgePickCtx ctx{};
            ctx.hbdMd = 0;
            ctx.fullLambdaMd[0] = kOracleFullLambda;
            ctx.fullLambdaMd[1] = kOracleFullLambda;
            ctx.useRate = (std::uint8_t)useRate;
            ctx.quantizer = (std::int16_t)kOracleQuantizer;
            ctx.blkOrgX = 0;
            ctx.blkOrgY = 0;

            inter::InterInterCompoundData viaMask{};
            viaMask.type = inter::CompoundWedge;
            inter::pickInterinterMask(ctx, &viaMask, bsize, g_p0, g_p1, g_r1, g_diff10, g_src, 64);
            inter::InterInterCompoundData viaWedge{};
            viaWedge.type = inter::CompoundWedge;
            inter::pickInterinterWedge(ctx, &viaWedge, bsize, g_p0, g_r1, g_diff10, g_src, 64);

            CHECK((int)viaMask.type == (int)inter::CompoundWedge);
            CHECK((int)viaMask.wedgeIndex == expectIndex);
            CHECK((int)viaMask.wedgeSign == expectSign);
            CHECK((int)viaWedge.wedgeIndex == (int)viaMask.wedgeIndex);
            CHECK((int)viaWedge.wedgeSign == (int)viaMask.wedgeSign);

            const int types = 1 << inter::getWedgeBitsLookup(bsize);
            CHECK(types == expectTypes);
            const int n = blockWide(bsize) * blockHigh(bsize);
            const std::uint8_t* mask =
                inter::getContiguousSoftMask(viaMask.wedgeIndex, viaMask.wedgeSign, bsize);
            const std::uint32_t selHash = fnvMask(mask, n);
            const std::uint32_t allHash = allMasksHash(bsize);
            CHECK(selHash == expectSelHash);
            CHECK(allHash == expectAllHash);

            const std::uint64_t sse = inter::wedgeSseFromResiduals(g_r1, g_diff10, mask, n);
            CHECK(sse == expectSse);
            std::uint32_t rate = 0;
            std::uint64_t dist = 0;
            std::int64_t rd = (std::int64_t)sse;
            if (useRate) {
                inter::modelRdWithCurvfit(bsize, (std::int64_t)sse, n, (std::int16_t)kOracleQuantizer,
                                            kOracleFullLambda, &rate, &dist);
                rd = inter::rdCost(kOracleFullLambda, (std::int64_t)rate, (std::int64_t)dist);
            }
            CHECK(rate == expectRate);
            CHECK((std::int64_t)dist == expectDist);
            CHECK(rd == expectRd);
            ++checkedWedge;
        } else if (t[0] == "fixed") {
            REQUIRE(t.size() == 9);
            const int bsize = std::atoi(t[1].c_str());
            const int sign = std::atoi(t[2].c_str());
            const int expectTypes = std::atoi(t[3].c_str());
            const int expectIndex = std::atoi(t[4].c_str());
            const std::uint64_t expectSse = std::strtoull(t[5].c_str(), nullptr, 10);
            const std::uint32_t expectRate = (std::uint32_t)std::strtoul(t[6].c_str(), nullptr, 10);
            const std::int64_t expectDist = std::strtoll(t[7].c_str(), nullptr, 10);
            const std::int64_t expectBestRd = std::strtoll(t[8].c_str(), nullptr, 10);
            CAPTURE(bsize); CAPTURE(sign);

            fillFixture(0);
            inter::WedgePickCtx ctx{};
            ctx.hbdMd = 0;
            ctx.fullLambdaMd[0] = kOracleFullLambda;
            ctx.fullLambdaMd[1] = kOracleFullLambda;
            ctx.useRate = 1;
            ctx.useRdModel = 1;
            ctx.quantizer = (std::int16_t)kOracleQuantizer;
            int costs[16];
            for (int i = 0; i < 16; ++i) costs[i] = i * 7 + 1;
            std::int8_t bestIndex = -1;
            const std::int64_t bestRd =
                inter::pickWedgeFixedSign(ctx, bsize, g_r1, g_diff10, (std::int8_t)sign, &bestIndex, costs);
            CHECK(expectTypes == (1 << inter::getWedgeBitsLookup(bsize)));
            CHECK((int)bestIndex == expectIndex);
            CHECK(bestRd == expectBestRd);
            const int n = blockWide(bsize) * blockHigh(bsize);
            const std::uint8_t* mask = inter::getContiguousSoftMask(bestIndex, sign, bsize);
            const std::uint64_t sse = inter::wedgeSseFromResiduals(g_r1, g_diff10, mask, n);
            CHECK(sse == expectSse);
            std::uint32_t rate = 0;
            std::uint64_t dist = 0;
            inter::modelRdWithCurvfit(bsize, (std::int64_t)sse, n, (std::int16_t)kOracleQuantizer,
                                        kOracleFullLambda, &rate, &dist);
            CHECK(rate == expectRate);
            CHECK((std::int64_t)dist == expectDist);
            ++checkedFixed;
        }
    }
    CHECK(checkedWedge == 36);
    CHECK(checkedFixed == 18);
}
