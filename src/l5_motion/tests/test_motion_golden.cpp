// G4a independent-oracle golden test for the l5_motion motion-search
// surface.
//
// The expected values in tools/golden_gen/expected_a3m.txt come from the
// COMPILED SVT C (tools/golden_gen/main_a3m.c driving svt_a3m_gen.c, the
// verbatim extracts listed in that file's provenance comments - see
// tools/golden_gen/extract_a3m.ps1). They are NOT the port's own outputs and
// NOT hand-typed literals, so a shared misreading between port and test
// cannot pass both sides (the external-review finding this slice closes).
//
// The port's own self-authored tests (test_motion_search.cpp etc.) remain;
// this file is the independent arbiter on top.
//
// COMPARISON DISCIPLINE: every golden output here is an integer, compared
// EXACTLY. Parse failure, missing file, or an unknown function token is a
// HARD failure - a truncated golden must never read as green.
//
// SHARED SCAFFOLDING (mirrored verbatim from main_a3m.c): the deterministic
// plane fill (a pure function of the linear index) and the variance /
// subpel-variance vtable members the extracted searches take as INPUTS. The
// SAD members are NOT scaffolding: the port passes its own 1:1
// sad16x16/sad16x16x4d against the generator's extracted SVT SAD.

#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "motion.h"
#include "motion_search.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using motion::Mv;
using motion::MvLimits;
using motion::SadFn;
using motion::SadMultiDFn;
using motion::SearchCtx;
using motion::SearchSiteConfig;
using motion::SubpelVarParams;
using motion::VarianceFn;

constexpr int kMvLow = -(1 << 14);
constexpr int kMvUpp = 1 << 14;

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_a3m.txt";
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
    REQUIRE_MESSAGE(lines.size() > 1500, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }

std::uint32_t tokU32(const std::vector<std::string>& t, int i) {
    return (std::uint32_t)std::strtoul(t[i].c_str(), nullptr, 10);
}

std::uint64_t tokU64(const std::vector<std::string>& t, int i) {
    return (std::uint64_t)std::strtoull(t[i].c_str(), nullptr, 10);
}

// ---------------------------------------------------------------------------
// Shared scaffolding (mirrored verbatim from main_a3m.c).
// ---------------------------------------------------------------------------

std::uint8_t svtdPixel(int index, std::uint32_t salt) {
    std::uint32_t v = (std::uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (std::uint8_t)(v & 0xFF);
}

constexpr int kSrcStride = 128;
constexpr int kRefStride = 1024;
constexpr int kSrcH = 128;
constexpr int kRefH = 1024;
constexpr int kRefCx = 512;
constexpr int kRefCy = 512;

struct Fixture {
    std::uint8_t srcPlane[kSrcStride * kSrcH];
    std::uint8_t refPlane[kRefStride * kRefH];
    int mvjcost[4];
    std::vector<int> mvcostY;  // addressed at [MV_LOW] by the callers
    std::vector<int> mvcostX;
    const int* mvcostStack[2];

    Fixture() {
        for (int i = 0; i < kSrcStride * kSrcH; ++i) srcPlane[i] = svtdPixel(i, 0x1234567u);
        for (int i = 0; i < kRefStride * kRefH; ++i) refPlane[i] = svtdPixel(i, 0x89ABCDEu);
        mvjcost[0] = 1296;
        mvjcost[1] = 1721;
        mvjcost[2] = 1721;
        mvjcost[3] = 2146;
        mvcostY.resize(kMvUpp - kMvLow + 1);
        mvcostX.resize(kMvUpp - kMvLow + 1);
        for (int k = kMvLow; k <= kMvUpp; ++k) {
            const int a = k >= 0 ? k : -k;
            mvcostY[k - kMvLow] = 1024 + a * 3 + ((a * a) >> 6);
            mvcostX[k - kMvLow] = 987 + a * 2 + ((a * a) >> 7);
        }
        mvcostStack[0] = mvcostY.data() - kMvLow;
        mvcostStack[1] = mvcostX.data() - kMvLow;
    }

    const std::uint8_t* srcBuf() const { return srcPlane + 16 * kSrcStride + 16; }
    const std::uint8_t* refBuf() const { return refPlane + kRefCy * kRefStride + kRefCx; }
};

// 16x16 sum of squared differences (the svtd_vf16 scaffolding).
std::uint32_t svtdVf16(const std::uint8_t* a, int as, const std::uint8_t* b, int bs, std::uint32_t* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < 16; ++r) {
        for (int c = 0; c < 16; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (std::uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

// 8x8 SSD + offset terms (the svtd_svf8 scaffolding).
std::uint32_t svtdSvf8(const std::uint8_t* a, int as, int xo, int yo, const std::uint8_t* b, int bs,
                       std::uint32_t* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (std::uint32_t)(d * d);
        }
    }
    sum += (std::uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

Mv mkMv(int x, int y) {
    Mv mv;
    mv.x = (std::int16_t)x;
    mv.y = (std::int16_t)y;
    return mv;
}

// The fn_ptr vtable wrappers: the port's own 1:1 SAD instances against the
// generator's extracted SVT SAD (NOT shared scaffolding - the independent
// side of the fixture).
std::uint32_t sad16Wrapper(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride) {
    return motion::sad16x16(a, (std::uint32_t)aStride, b, (std::uint32_t)bStride);
}

void sad16x4dWrapper(const std::uint8_t* a, int aStride, const std::uint8_t* const bArray[], int bStride,
                     std::uint32_t* sadArray) {
    motion::sad16x16x4d(a, (std::uint32_t)aStride, bArray, (std::uint32_t)bStride, sadArray);
}
constexpr SadFn sad16Fn = sad16Wrapper;
constexpr SadMultiDFn sad16x4dFn = sad16x4dWrapper;

SearchCtx ctxFor(const Fixture& fx, int colMin, int colMax, int rowMin, int rowMax, int epb, int approx, Mv* secondBestOut) {
    SearchCtx x{};
    x.srcBuf = fx.srcBuf();
    x.srcStride = kSrcStride;
    x.refBuf = fx.refBuf();
    x.refStride = kRefStride;
    x.mvLimits.col_min = colMin;
    x.mvLimits.col_max = colMax;
    x.mvLimits.row_min = rowMin;
    x.mvLimits.row_max = rowMax;
    x.errorperbit = epb;
    x.approxInterRate = (std::uint8_t)approx;
    x.secondBestMv = secondBestOut;
    x.nmvVecCost = fx.mvjcost;
    x.mvCostStack = fx.mvcostStack;
    return x;
}

const int* const* costStack(const Fixture& fx) { return (const int* const*)fx.mvcostStack; }

// The static the TEST_CASEs share (fixtures are immutable after fill).
Fixture& fixture() {
    static Fixture fx;
    return fx;
}

}  // namespace

TEST_CASE("golden mvj: get_mv_joint matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "mvj") continue;
        REQUIRE(t.size() == 4);
        const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
        CHECK_MESSAGE(motion::getMvJoint(&mv) == tokInt(t, 3),
                      "mvj mismatch " << tokInt(t, 1) << " " << tokInt(t, 2));
        ++checked;
    }
    CHECK(checked == 10);
}

TEST_CASE("golden mvcost: mv_cost matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "mvcost") continue;
        REQUIRE(t.size() == 4);
        const Mv diff = mkMv(tokInt(t, 1), tokInt(t, 2));
        const int* const comps[2] = {fixture().mvcostStack[0], fixture().mvcostStack[1]};
        CHECK_MESSAGE(motion::mvCost(&diff, fixture().mvjcost, comps) == tokInt(t, 3),
                      "mvcost mismatch " << tokInt(t, 1) << " " << tokInt(t, 2));
        ++checked;
    }
    CHECK(checked == 60);
}

TEST_CASE("golden mecl/msadl: the light cost pair matches compiled SVT C") {
    int checkedMecl = 0, checkedMsadl = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "mecl") {
            REQUIRE(t.size() == 6);
            const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
            const Mv ref = mkMv(tokInt(t, 3), tokInt(t, 4));
            CHECK_MESSAGE(motion::mvErrCostLight(&mv, &ref) == tokInt(t, 5), "mecl mismatch line " << checkedMecl);
            ++checkedMecl;
        } else if (t[0] == "msadl") {
            REQUIRE(t.size() == 6);
            const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
            const Mv ref = mkMv(tokInt(t, 3), tokInt(t, 4));
            CHECK_MESSAGE(motion::mvsadErrCostLight(&mv, &ref) == tokInt(t, 5),
                          "msadl mismatch line " << checkedMsadl);
            ++checkedMsadl;
        }
    }
    CHECK(checkedMecl == 60);
    CHECK(checkedMsadl == 60);
}

TEST_CASE("golden mec: svt_aom_mv_err_cost matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "mec") continue;
        REQUIRE(t.size() == 8);
        const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
        const Mv ref = mkMv(tokInt(t, 3), tokInt(t, 4));
        const int epb = tokInt(t, 5);
        const int hasCost = tokInt(t, 6);
        const int expected = tokInt(t, 7);
        const int got = motion::mvErrCost(&mv, &ref, fixture().mvjcost, hasCost ? costStack(fixture()) : nullptr, epb);
        CHECK_MESSAGE(got == expected, "mec mismatch #" << checked << " got " << got << " want " << expected);
        ++checked;
    }
    CHECK(checked == 120);
}

TEST_CASE("golden merr/merrp/fperr: the mcomp cost-param family matches compiled SVT C") {
    int checkedMerr = 0, checkedMerrp = 0, checkedFperr = 0;
    for (const auto& t : loadGoldenLines()) {
        const Mv mv = mkMv(t.size() >= 8 ? tokInt(t, 1) : 0, t.size() >= 8 ? tokInt(t, 2) : 0);
        const Mv ref = mkMv(t.size() >= 8 ? tokInt(t, 3) : 0, t.size() >= 8 ? tokInt(t, 4) : 0);
        const int epb = t.size() >= 8 ? tokInt(t, 5) : 0;
        const int ct = t.size() >= 8 ? tokInt(t, 6) : 0;
        const int expected = t.size() >= 8 ? tokInt(t, 7) : 0;
        if (t[0] == "merr") {
            REQUIRE(t.size() == 8);
            const int got = motion::mvErrCostMcomp(&mv, &ref, fixture().mvjcost, costStack(fixture()), epb,
                                                   (motion::MvCostType)ct);
            CHECK_MESSAGE(got == expected, "merr mismatch #" << checkedMerr << " ct " << ct << " got " << got);
            ++checkedMerr;
        } else if (t[0] == "merrp") {
            REQUIRE(t.size() == 8);
            motion::MvCostParam p{};
            p.refMv = &ref;
            p.mvCostType = (motion::MvCostType)ct;
            p.mvjcost = fixture().mvjcost;
            p.mvcost[0] = fixture().mvcostStack[0];
            p.mvcost[1] = fixture().mvcostStack[1];
            p.errorPerBit = epb;
            const int got = motion::mvErrCostFromParams(&mv, &p);
            CHECK_MESSAGE(got == expected, "merrp mismatch #" << checkedMerrp << " ct " << ct << " got " << got);
            ++checkedMerrp;
        } else if (t[0] == "fperr") {
            REQUIRE(t.size() == 8);
            motion::MvCostParam p{};
            p.refMv = &ref;
            p.mvCostType = (motion::MvCostType)ct;
            p.mvjcost = fixture().mvjcost;
            p.mvcost[0] = fixture().mvcostStack[0];
            p.mvcost[1] = fixture().mvcostStack[1];
            p.errorPerBit = epb;
            const int got = motion::fpMvErrCost(&mv, &p);
            CHECK_MESSAGE(got == expected, "fperr mismatch #" << checkedFperr << " ct " << ct << " got " << got);
            ++checkedFperr;
        }
    }
    CHECK(checkedMerr == 360);
    CHECK(checkedMerrp == 360);
    CHECK(checkedFperr == 360);
}

TEST_CASE("golden msadc: mvsad_err_cost through the SearchCtx wall matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "msadc") continue;
        REQUIRE(t.size() == 8);
        Mv secondBest{};
        const SearchCtx x = ctxFor(fixture(), -1023, 1023, -1023, 1023, 100, tokInt(t, 1), &secondBest);
        const Mv mv = mkMv(tokInt(t, 2), tokInt(t, 3));
        const Mv ref = mkMv(tokInt(t, 4), tokInt(t, 5));
        CHECK_MESSAGE(motion::mvsadErrCost(x, &mv, &ref, tokInt(t, 6)) == tokInt(t, 7),
                      "msadc mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 120);
}

TEST_CASE("golden srng/ssub/isin: the search-range surface matches compiled SVT C") {
    int checkedSrng = 0, checkedSsub = 0, checkedIsin = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "srng") {
            REQUIRE(t.size() == 11);
            MvLimits lim{tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4)};
            const Mv mv = mkMv(tokInt(t, 5), tokInt(t, 6));
            motion::setMvSearchRange(&lim, &mv);
            CHECK(lim.col_min == tokInt(t, 7));
            CHECK(lim.col_max == tokInt(t, 8));
            CHECK(lim.row_min == tokInt(t, 9));
            CHECK(lim.row_max == tokInt(t, 10));
            ++checkedSrng;
        } else if (t[0] == "ssub") {
            REQUIRE(t.size() == 11);
            const MvLimits lim{tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4)};
            const Mv mv = mkMv(tokInt(t, 5), tokInt(t, 6));
            int cmin, cmax, rmin, rmax;
            motion::setSubpelMvSearchRange(&lim, &cmin, &cmax, &rmin, &rmax, &mv);
            CHECK(cmin == tokInt(t, 7));
            CHECK(cmax == tokInt(t, 8));
            CHECK(rmin == tokInt(t, 9));
            CHECK(rmax == tokInt(t, 10));
            ++checkedSsub;
        } else if (t[0] == "isin") {
            REQUIRE(t.size() == 8);
            const MvLimits lim{tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4)};
            const Mv mv = mkMv(tokInt(t, 5), tokInt(t, 6));
            CHECK(motion::isMvIn(&lim, &mv) == tokInt(t, 7));
            ++checkedIsin;
        }
    }
    CHECK(checkedSrng == 40);
    CHECK(checkedSsub == 30);
    CHECK(checkedIsin == 30);
}

TEST_CASE("golden init3s/site3s: the 3-step site table matches compiled SVT C") {
    int checkedCfg = 0, checkedSites = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "init3s") {
            REQUIRE(t.size() == 4);
            motion::SearchSiteConfig cfg{};
            motion::init3smotionCompensation(&cfg, tokInt(t, 1));
            CHECK(cfg.ssCount == tokInt(t, 2));
            CHECK(cfg.searchesPerStep == tokInt(t, 3));
            ++checkedCfg;
        } else if (t[0] == "site3s") {
            REQUIRE(t.size() == 6);
            motion::SearchSiteConfig cfg{};
            motion::init3smotionCompensation(&cfg, tokInt(t, 1));
            const int i = tokInt(t, 2);
            CHECK(cfg.ss[i].mv.x == (std::int16_t)tokInt(t, 3));
            CHECK(cfg.ss[i].mv.y == (std::int16_t)tokInt(t, 4));
            CHECK(cfg.ss[i].offset == tokInt(t, 5));
            ++checkedSites;
        }
    }
    CHECK(checkedCfg == 2);
    CHECK(checkedSites == 178);
}

TEST_CASE("golden mvpv: get_mvpred_var matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "mvpv") continue;
        REQUIRE(t.size() == 8);
        Mv secondBest{};
        const SearchCtx x = ctxFor(fixture(), -64, 64, -64, 64, 100, tokInt(t, 1), &secondBest);
        const Mv best = mkMv(tokInt(t, 3), tokInt(t, 4));
        const Mv center = mkMv(tokInt(t, 5), tokInt(t, 6));
        const int got = motion::getMvpredVar(x, &best, &center, svtdVf16, tokInt(t, 2));
        CHECK_MESSAGE(got == tokInt(t, 7), "mvpv mismatch #" << checked << " got " << got);
        ++checked;
    }
    CHECK(checked == 32);
}

TEST_CASE("golden exh: exhaustive_mesh_search matches compiled SVT C") {
    static const int lims[8][4] = {{-64, 64, -64, 64}, {-64, 64, -64, 64}, {-32, 48, -48, 32},
                                   {-16, 16, -16, 16}, {-64, 64, -64, 64}, {-8, 8, -8, 8},
                                   {-64, 64, -64, 64}, {-2, 2, -2, 2}};
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "exh") continue;
        REQUIRE(t.size() == 13);
        REQUIRE(checked < 8);
        const int range = tokInt(t, 1), step = tokInt(t, 2), sadpb = tokInt(t, 3), approx = tokInt(t, 4);
        const Mv center = mkMv(tokInt(t, 5), tokInt(t, 6));
        Mv refMv = mkMv(tokInt(t, 7), tokInt(t, 8));
        Mv secondBest{};
        SearchCtx x = ctxFor(fixture(), lims[checked][0], lims[checked][1], lims[checked][2], lims[checked][3], 100,
                             approx, &secondBest);
        Mv bestMv{};
        const std::uint32_t got = motion::exhaustiveMeshSearch(x, &refMv, &bestMv, range, step, sadpb,
                                                               sad16Fn, sad16x4dFn, &center);
        CHECK(got == tokU32(t, 9));
        CHECK((*x.secondBestMv).as_int == tokU32(t, 10));
        CHECK(bestMv.x == (std::int16_t)tokInt(t, 11));
        CHECK(bestMv.y == (std::int16_t)tokInt(t, 12));
        ++checked;
    }
    CHECK(checked == 8);
}

TEST_CASE("golden diam: diamond_search_sad matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "diam") continue;
        REQUIRE(t.size() == 12);
        static const int lims[5][4] = {{-480, 480, -480, 480}, {-480, 480, -480, 480}, {-480, 480, -480, 480},
                                       {-480, 480, -480, 480}, {-16, 16, -16, 16}};
        REQUIRE(checked < 5);
        const int sp = tokInt(t, 1), sadpb = tokInt(t, 2);
        const Mv center = mkMv(tokInt(t, 3), tokInt(t, 4));
        Mv refMv = mkMv(tokInt(t, 5), tokInt(t, 6));
        Mv secondBest{};
        SearchCtx x = ctxFor(fixture(), lims[checked][0], lims[checked][1], lims[checked][2], lims[checked][3], 100,
                             checked % 2, &secondBest);
        motion::SearchSiteConfig cfg{};
        motion::init3smotionCompensation(&cfg, kRefStride);
        Mv bestMv{};
        int num00 = -1;
        const std::uint32_t got = motion::diamondSearchSad(x, cfg, &refMv, &bestMv, sp, sadpb, &num00,
                                                           sad16Fn, sad16x4dFn, &center);
        CHECK(got == tokU32(t, 7));
        CHECK(num00 == tokInt(t, 8));
        CHECK((*x.secondBestMv).as_int == tokU32(t, 9));
        CHECK(bestMv.x == (std::int16_t)tokInt(t, 10));
        CHECK(bestMv.y == (std::int16_t)tokInt(t, 11));
        ++checked;
    }
    CHECK(checked == 5);
}

TEST_CASE("golden refn: refining_search_sad matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "refn") continue;
        REQUIRE(t.size() == 11);
        const int range = tokInt(t, 1);
        const Mv center = mkMv(tokInt(t, 3), tokInt(t, 4));
        Mv refMv = mkMv(tokInt(t, 5), tokInt(t, 6));
        Mv secondBest{};
        SearchCtx x = ctxFor(fixture(), -64, 64, -64, 64, 100, checked % 2, &secondBest);
        const std::uint32_t got =
            motion::refiningSearchSad(x, &refMv, tokInt(t, 2), range, sad16Fn, sad16x4dFn, &center);
        CHECK(got == tokU32(t, 7));
        CHECK((*x.secondBestMv).as_int == tokU32(t, 8));
        CHECK(refMv.x == (std::int16_t)tokInt(t, 9));
        CHECK(refMv.y == (std::int16_t)tokInt(t, 10));
        ++checked;
    }
    CHECK(checked == 6);
}

TEST_CASE("golden bdgs/spart/sbuf/epe: the subpel helpers match compiled SVT C") {
    int checkedBdgs = 0, checkedSpart = 0, checkedSbuf = 0, checkedEpe = 0;
    Fixture& fx = fixture();
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "bdgs") {
            REQUIRE(t.size() == 5);
            const int stepSize = tokInt(t, 1);
            const int j = tokInt(t, 2);
            const Mv step = motion::getBestDiagStep(stepSize, (std::uint32_t)(j * 13), (std::uint32_t)(j * 7 + 3),
                                                    (std::uint32_t)(j * 29), (std::uint32_t)(j * 11 + 5));
            CHECK(step.x == (std::int16_t)tokInt(t, 3));
            CHECK(step.y == (std::int16_t)tokInt(t, 4));
            ++checkedBdgs;
        } else if (t[0] == "spart") {
            REQUIRE(t.size() == 3);
            CHECK(motion::subpelPart(tokInt(t, 1)) == tokInt(t, 2));
            ++checkedSpart;
        } else if (t[0] == "sbuf") {
            REQUIRE(t.size() == 4);
            const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
            const std::uint8_t* p = motion::subpelBufFromMv(fx.refPlane, kRefStride, mv);
            CHECK_MESSAGE((int)(p - fx.refPlane) == tokInt(t, 3), "sbuf mismatch #" << checkedSbuf);
            ++checkedSbuf;
        } else if (t[0] == "epe") {
            REQUIRE(t.size() == 5);
            const Mv mv = mkMv(tokInt(t, 1), tokInt(t, 2));
            SubpelVarParams vp{};
            vp.svf = svtdSvf8;
            vp.srcBuf = fx.srcBuf();
            vp.srcStride = kSrcStride;
            vp.refBuf = fx.refBuf();
            vp.refStride = kRefStride;
            std::uint32_t sse = 0;
            const int got = motion::estimatedPrefError(&mv, vp, &sse);
            CHECK(got == tokInt(t, 3));
            CHECK(sse == tokU32(t, 4));
            ++checkedEpe;
        }
    }
    CHECK(checkedBdgs == 24);
    CHECK(checkedSpart == 49);
    CHECK(checkedSbuf == 12);
    CHECK(checkedEpe == 24);
}

TEST_CASE("golden esad816/esad3264/e8sad816/eall816/e8sad3264: the ext-SAD quintet matches compiled SVT C") {
    static const int offs[6][2] = {{0, 0}, {16, 24}, {48, 8}, {80, 40}, {7, 3}, {31, 63}};
    Fixture& fx = fixture();
    int checkedEsad816 = 0, checkedEsad3264 = 0, checkedE8sad816 = 0, checkedEall816 = 0, checkedE8sad3264 = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "esad816") {
            REQUIRE(t.size() == 19);
            const int c = tokInt(t, 1);
            std::uint8_t* src = fx.srcPlane + offs[c][1] * kSrcStride + offs[c][0];
            std::uint8_t* ref = fx.refPlane + (kRefCy + offs[c][1]) * kRefStride + kRefCx + offs[c][0];
            std::uint32_t bestSad8x8[4], bestSad16x16[1], bestMv8x8[4], bestMv16x16[1], sad16x16[1], sad8x8[4];
            const std::uint32_t mv = tokU32(t, 2);
            const bool subSad = tokInt(t, 3) != 0;
            for (int k = 0; k < 4; ++k) {
                bestSad8x8[k] = (k % 2) ? 0x3FFFFFFFu : 1u;
                bestMv8x8[k] = 0u;
            }
            bestSad16x16[0] = (c % 2) ? 0x3FFFFFFFu : 1u;
            bestMv16x16[0] = 0u;
            sad16x16[0] = 0u;
            for (int k = 0; k < 4; ++k) sad8x8[k] = 0u;
            motion::extSadCalculation8x8_16x16(src, kSrcStride, ref, kRefStride, bestSad8x8, bestSad16x16,
                                               bestMv8x8, bestMv16x16, mv, sad16x16, sad8x8, subSad);
            for (int k = 0; k < 4; ++k) {
                CHECK(sad8x8[k] == tokU32(t, 4 + k * 3));
                CHECK(bestSad8x8[k] == tokU32(t, 5 + k * 3));
                CHECK(bestMv8x8[k] == tokU32(t, 6 + k * 3));
            }
            CHECK(sad16x16[0] == tokU32(t, 16));
            CHECK(bestSad16x16[0] == tokU32(t, 17));
            CHECK(bestMv16x16[0] == tokU32(t, 18));
            ++checkedEsad816;
        } else if (t[0] == "esad3264") {
            REQUIRE(t.size() == 17);
            const int c = tokInt(t, 1);
            std::uint32_t sad16x16[16], bestSad32x32[4], bestSad64x64[1], bestMv32x32[4], bestMv64x64[1],
                sad32x32[4];
            const std::uint32_t mv = tokU32(t, 2);
            for (int k = 0; k < 16; ++k) sad16x16[k] = svtdPixel(k + c * 16, 0xABCDu) * 257u;
            for (int k = 0; k < 4; ++k) {
                bestSad32x32[k] = (k % 2) ? 0x3FFFFFFFu : 3u;
                bestMv32x32[k] = 0u;
            }
            bestSad64x64[0] = (c % 2) ? 0x3FFFFFFFu : 5u;
            bestMv64x64[0] = 0u;
            for (int k = 0; k < 4; ++k) sad32x32[k] = 0u;
            motion::extSadCalculation32x32_64x64(sad16x16, bestSad32x32, bestSad64x64, bestMv32x32, bestMv64x64, mv,
                                                 sad32x32);
            for (int k = 0; k < 4; ++k) {
                CHECK(sad32x32[k] == tokU32(t, 3 + k * 3));
                CHECK(bestSad32x32[k] == tokU32(t, 4 + k * 3));
                CHECK(bestMv32x32[k] == tokU32(t, 5 + k * 3));
            }
            CHECK(bestSad64x64[0] == tokU32(t, 15));
            CHECK(bestMv64x64[0] == tokU32(t, 16));
            ++checkedEsad3264;
        } else if (t[0] == "e8sad816") {
            REQUIRE(t.size() == 22);
            const int c = tokInt(t, 1);
            std::uint8_t* src = fx.srcPlane + offs[c][1] * kSrcStride + offs[c][0];
            std::uint8_t* ref = fx.refPlane + (kRefCy + offs[c][1]) * kRefStride + kRefCx + offs[c][0];
            std::uint32_t bestSad8x8[85], bestSad16x16[21], bestMv8x8[85], bestMv16x16[21];
            std::uint32_t pEightSad16x16[16][8], pEightSad8x8[64][8];
            const std::uint32_t mv = tokU32(t, 2);
            const std::uint32_t start16 = (std::uint32_t)c;
            for (int k = 0; k < 85; ++k) {
                bestSad8x8[k] = (k % 3) ? 0x3FFFFFFFu : 2u;
                bestMv8x8[k] = 0u;
            }
            for (int k = 0; k < 21; ++k) {
                bestSad16x16[k] = (k % 3) ? 0x3FFFFFFFu : 4u;
                bestMv16x16[k] = 0u;
            }
            memset(pEightSad16x16, 0, sizeof(pEightSad16x16));
            memset(pEightSad8x8, 0, sizeof(pEightSad8x8));
            motion::extEightSadCalculation8x8_16x16(src, kSrcStride, ref, kRefStride, mv, start16, bestSad8x8,
                                                    bestSad16x16, bestMv8x8, bestMv16x16, pEightSad16x16,
                                                    pEightSad8x8, tokInt(t, 3) != 0);
            for (int k = 0; k < 4; ++k) {
                CHECK(bestSad8x8[start16 * 4 + k] == tokU32(t, 4 + k * 2));
                CHECK(bestMv8x8[start16 * 4 + k] == tokU32(t, 5 + k * 2));
            }
            CHECK(bestSad16x16[start16] == tokU32(t, 12));
            CHECK(bestMv16x16[start16] == tokU32(t, 13));
            for (int k = 0; k < 8; ++k) CHECK(pEightSad16x16[start16][k] == tokU32(t, 14 + k));
            ++checkedE8sad816;
        } else if (t[0] == "eall816") {
            REQUIRE(t.size() == 6);
            const int c = tokInt(t, 1);
            std::uint8_t* src = fx.srcPlane + offs[c][1] * kSrcStride + offs[c][0];
            std::uint8_t* ref = fx.refPlane + (kRefCy + offs[c][1]) * kRefStride + kRefCx + offs[c][0];
            std::uint32_t bestSad8x8[85], bestSad16x16[21], bestMv8x8[85], bestMv16x16[21];
            std::uint32_t pEightSad16x16[16][8], pEightSad8x8[64][8];
            const std::uint32_t mv = tokU32(t, 2);
            for (int k = 0; k < 85; ++k) {
                bestSad8x8[k] = (k % 3) ? 0x3FFFFFFFu : 2u;
                bestMv8x8[k] = 0u;
            }
            for (int k = 0; k < 21; ++k) {
                bestSad16x16[k] = (k % 3) ? 0x3FFFFFFFu : 4u;
                bestMv16x16[k] = 0u;
            }
            memset(pEightSad16x16, 0, sizeof(pEightSad16x16));
            memset(pEightSad8x8, 0, sizeof(pEightSad8x8));
            motion::extAllSadCalculation8x8_16x16(src, kSrcStride, ref, kRefStride, mv, bestSad8x8, bestSad16x16,
                                                  bestMv8x8, bestMv16x16, pEightSad16x16, pEightSad8x8,
                                                  tokInt(t, 3) != 0);
            std::uint32_t chk = 2166136261u;
            for (int k = 0; k < 85; ++k) chk = (chk * 16777619u) ^ bestSad8x8[k];
            for (int k = 0; k < 85; ++k) chk = (chk * 16777619u) ^ bestMv8x8[k];
            for (int k = 0; k < 21; ++k) chk = (chk * 16777619u) ^ bestSad16x16[k];
            for (int k = 0; k < 21; ++k) chk = (chk * 16777619u) ^ bestMv16x16[k];
            CHECK(chk == tokU32(t, 4));
            std::uint32_t chk2 = 2166136261u;
            for (int r = 0; r < 16; ++r)
                for (int s = 0; s < 8; ++s) chk2 = (chk2 * 16777619u) ^ pEightSad16x16[r][s];
            CHECK(chk2 == tokU32(t, 5));
            ++checkedEall816;
        } else if (t[0] == "e8sad3264") {
            REQUIRE(t.size() == 14);
            std::uint32_t pSad16x16[16][8], bestSad32x32[4], bestSad64x64[1], bestMv32x32[4], bestMv64x64[1];
            std::uint32_t pSad32x32[4][8];
            const int c = tokInt(t, 1);
            const std::uint32_t mv = tokU32(t, 2);
            for (int r = 0; r < 16; ++r)
                for (int s = 0; s < 8; ++s) pSad16x16[r][s] = svtdPixel(r * 8 + s + c * 128, 0x7777u) * 1021u;
            for (int k = 0; k < 4; ++k) {
                bestSad32x32[k] = (k % 2) ? 0x3FFFFFFFu : 6u;
                bestMv32x32[k] = 0u;
            }
            bestSad64x64[0] = (c % 2) ? 0x3FFFFFFFu : 8u;
            bestMv64x64[0] = 0u;
            memset(pSad32x32, 0, sizeof(pSad32x32));
            motion::extEightSadCalculation32x32_64x64(pSad16x16, bestSad32x32, bestSad64x64, bestMv32x32,
                                                      bestMv64x64, mv, pSad32x32);
            std::uint32_t chk = 2166136261u;
            for (int r = 0; r < 4; ++r)
                for (int s = 0; s < 8; ++s) chk = (chk * 16777619u) ^ pSad32x32[r][s];
            CHECK(chk == tokU32(t, 3));
            for (int k = 0; k < 4; ++k) {
                CHECK(bestSad32x32[k] == tokU32(t, 4 + k * 2));
                CHECK(bestMv32x32[k] == tokU32(t, 5 + k * 2));
            }
            CHECK(bestSad64x64[0] == tokU32(t, 12));
            CHECK(bestMv64x64[0] == tokU32(t, 13));
            ++checkedE8sad3264;
        }
    }
    CHECK(checkedEsad816 == 6);
    CHECK(checkedEsad3264 == 6);
    CHECK(checkedE8sad816 == 6);
    CHECK(checkedEall816 == 4);
    CHECK(checkedE8sad3264 == 4);
}

TEST_CASE("golden sdist/meboost: the SA-boost helpers match compiled SVT C") {
    int checkedSdist = 0, checkedMeboost = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] == "sdist") {
            REQUIRE(t.size() == 3);
            CHECK(motion::getScaledPictureDistance((std::uint16_t)tokInt(t, 1)) == tokU32(t, 2));
            ++checkedSdist;
        } else if (t[0] == "meboost") {
            REQUIRE(t.size() == 5);
            // w/h depend on the case's sad-table position i, which the line
            // does not carry; recover i from the sad value (unique per i).
            static const std::uint64_t sads[9] = {0, 8191, 8192, 12287, 12288, 16383, 16384, 16385, 100000};
            int idx = -1;
            for (int k = 0; k < 9; ++k)
                if (sads[k] == tokU64(t, 2)) idx = k;
            REQUIRE(idx >= 0);
            std::int16_t w = (std::int16_t)(24 + 8 * idx);
            std::int16_t h = (std::int16_t)(96 - 8 * idx);
            motion::applyMeSaBoost(&w, &h, tokU64(t, 2), tokInt(t, 1));
            CHECK((int)w == tokInt(t, 3));
            CHECK((int)h == tokInt(t, 4));
            ++checkedMeboost;
        }
    }
    CHECK(checkedSdist == 8);
    CHECK(checkedMeboost == 27);
}
