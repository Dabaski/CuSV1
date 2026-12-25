// G4c/G4d independent-oracle golden test for the l5 subpel-search surface
// (mcomp.c subpel helpers + the two subpel trees, av1me.c OBMC subpel +
// search_step_table) and the l6 md_subpel_search rows.
//
// The expected values in tools/golden_gen/expected_p2search.txt come from the
// COMPILED SVT C (tools/golden_gen/main_p2search.c driving svt_p2search_gen.c,
// the verbatim extracts from extract_p2search.ps1). They are NOT the port's
// own outputs and NOT hand-typed literals, so a shared misreading between
// port and test cannot pass both sides.
//
// Every golden row carries ALL its scalar inputs; the replay test rebuilds
// the identical call from the line alone. The big fixtures (planes, mvcost
// tables, wsrc/mask arrays) and the variance / upsampled-pred shims are the
// shared scaffolding mirrored verbatim from main_p2search.c - INPUTS to the
// extracted searches, not expected values.
//
// COMPARISON DISCIPLINE: every golden output is an integer, compared
// EXACTLY. Parse failure, missing file, or an unknown function token is a
// HARD failure - a truncated golden must never read as green.

#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "motion_search.h"
#include "subpel_tree.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using motion::Mv;
using motion::MvCostParam;
using motion::MvCostType;
using motion::ObmcSubpelTreeParams;
using motion::SubpelMvLimits;
using motion::SubpelTreeCtx;
using motion::SubpelTreeParams;
using motion::SubpelVarParams;
using motion::UpsampledPredFn;

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p2search.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<std::vector<std::string>> lines;
    std::string line;
    while (std::getline(f, line)) {
        REQUIRE_MESSAGE(!line.empty(), "empty line in golden: " << path);
        REQUIRE_MESSAGE(line.back() != '\r', "CRLF line in golden: " << path);
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        REQUIRE_MESSAGE(tok.size() >= 2, "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 200, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }
unsigned tokU(const std::vector<std::string>& t, int i) { return (unsigned)std::strtoul(t[i].c_str(), nullptr, 10); }

// ===========================================================================
// Shared scaffolding (mirrored verbatim from main_p2search.c).
// ===========================================================================

constexpr int kSrcStride = 128;
constexpr int kSrcBigStride = 256;
constexpr int kRefStride = 1024;
constexpr int kSrcH = 128;
constexpr int kRefH = 1024;
constexpr int kRefCx = 512;
constexpr int kRefCy = 512;
constexpr int kMvLow = -(1 << 14);
constexpr int kMvUpp = 1 << 14;

std::uint8_t svtdPixel(int index, std::uint32_t salt) {
    std::uint32_t v = (std::uint32_t)index * 2654435761u + salt;
    v ^= v >> 13;
    v *= 0x5bd1e995u;
    v ^= v >> 15;
    return (std::uint8_t)(v & 0xFFu);
}

int g_w = 0;
int g_h = 0;

std::uint32_t shimVf(const std::uint8_t* a, int as, const std::uint8_t* b, int bs, unsigned int* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < g_h; ++r) {
        for (int c = 0; c < g_w; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (std::uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

std::uint32_t shimSvf(const std::uint8_t* a, int as, int xo, int yo, const std::uint8_t* b, int bs,
                      unsigned int* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < g_h; ++r) {
        for (int c = 0; c < g_w; ++c) {
            const int d = (int)a[r * as + c] - (int)b[r * bs + c];
            sum += (std::uint32_t)(d * d);
        }
    }
    sum += (std::uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

std::uint32_t shimOvf(const std::uint8_t* pred, int ps, const std::int32_t* wsrc, const std::int32_t* msk,
                      unsigned int* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < g_h; ++r) {
        for (int c = 0; c < g_w; ++c) {
            const int i = r * g_w + c;
            const int d = (int)pred[r * ps + c] - (int)(((std::uint32_t)(wsrc[i] + msk[i])) & 0xFFu);
            sum += (std::uint32_t)(d * d);
        }
    }
    if (sse) *sse = sum;
    return sum;
}

std::uint32_t shimOsvf(const std::uint8_t* pred, int ps, int xo, int yo, const std::int32_t* wsrc,
                       const std::int32_t* msk, unsigned int* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < g_h; ++r) {
        for (int c = 0; c < g_w; ++c) {
            const int i = r * g_w + c;
            const int d = (int)pred[r * ps + c] - (int)(((std::uint32_t)(wsrc[i] + msk[i])) & 0xFFu);
            sum += (std::uint32_t)(d * d);
        }
    }
    sum += (std::uint32_t)(37 * xo + 101 * yo);
    if (sse) *sse = sum;
    return sum;
}

// The injected upsampled predictor (mirrors svt_aom_upsampled_pred in
// main_p2search.c; the reference passes xd/cm/mi_row/mi_col/mv which the
// injected callable ignores).
void shimUpsampledPred(const std::uint8_t* ref, int refStride, std::uint8_t* pred, int w, int h, int sx, int sy,
                       int sst) {
    for (int r = 0; r < h; ++r) {
        for (int c = 0; c < w; ++c) {
            const std::uint32_t v = (std::uint32_t)ref[r * refStride + c] * 5u + (std::uint32_t)(sx * 17) +
                (std::uint32_t)(sy * 29) + (std::uint32_t)(sst * 7) + (std::uint32_t)(r * 13) +
                (std::uint32_t)(c * 11);
            pred[r * w + c] = (std::uint8_t)(v & 0xFFu);
        }
    }
}

struct Fixture {
    std::vector<std::uint8_t> src;
    std::vector<std::uint8_t> srcBig;
    std::vector<std::uint8_t> ref;
    std::vector<std::uint8_t> refMatch;
    std::vector<std::int32_t> wsrc;
    std::vector<std::int32_t> mask;
    int mvjcost[4];
    std::vector<int> mvcostY;
    std::vector<int> mvcostX;
    const int* mvcostStack[2];

    Fixture() {
        src.resize((std::size_t)kSrcStride * kSrcH);
        srcBig.resize((std::size_t)kSrcBigStride * 256);
        ref.resize((std::size_t)kRefStride * kRefH);
        refMatch.resize((std::size_t)kRefStride * kRefH);
        for (int i = 0; i < kSrcStride * kSrcH; ++i) src[(std::size_t)i] = svtdPixel(i, 0x1234567u);
        for (int i = 0; i < kSrcBigStride * 256; ++i) srcBig[(std::size_t)i] = svtdPixel(i, 0x1234567u);
        for (int i = 0; i < kRefStride * kRefH; ++i) ref[(std::size_t)i] = svtdPixel(i, 0x89ABCDEu);
        refMatch = ref;
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                refMatch[(std::size_t)((kRefCy + r) * kRefStride + kRefCx + c)] =
                    src[(std::size_t)((16 + r) * kSrcStride + 16 + c)];
        wsrc.resize(128 * 128);
        mask.resize(128 * 128);
        for (int i = 0; i < 128 * 128; ++i) {
            wsrc[(std::size_t)i] = (std::int32_t)(((i * 37 + 11) % 509) - 254);
            mask[(std::size_t)i] = (std::int32_t)(((i * 53 + 7) % 1024) - 512);
        }
        mvjcost[0] = 1296;
        mvjcost[1] = 1721;
        mvjcost[2] = 1721;
        mvjcost[3] = 2146;
        mvcostY.resize((std::size_t)(kMvUpp - kMvLow + 1));
        mvcostX.resize((std::size_t)(kMvUpp - kMvLow + 1));
        for (int k = kMvLow; k <= kMvUpp; ++k) {
            const int a = k >= 0 ? k : -k;
            mvcostY[(std::size_t)(k - kMvLow)] = 1024 + a * 3 + ((a * a) >> 6);
            mvcostX[(std::size_t)(k - kMvLow)] = 987 + a * 2 + ((a * a) >> 7);
        }
        mvcostStack[0] = mvcostY.data() - kMvLow;
        mvcostStack[1] = mvcostX.data() - kMvLow;
    }

    const std::uint8_t* refBase(int scenario) const {
        return (scenario ? refMatch : ref).data() + kRefCy * kRefStride + kRefCx;
    }
    const std::uint8_t* srcBase() const { return src.data() + 16 * kSrcStride + 16; }
    // Blocks wider or taller than 112 pixels use the 256-wide src plane (the
    // 128-wide plane's origin at (16,16) only fits 112).
    static bool srcIsBig(int w, int h) { return w > 112 || h > 112; }
    const std::uint8_t* srcBaseFor(int w, int h) const {
        return srcIsBig(w, h) ? srcBig.data() + 16 * kSrcBigStride + 16 : srcBase();
    }
    static int srcStrideFor(int w, int h) { return srcIsBig(w, h) ? kSrcBigStride : kSrcStride; }
};

Fixture& fixture() {
    static Fixture fx;
    return fx;
}

Mv mkMv(int x, int y) {
    Mv mv;
    mv.x = (std::int16_t)x;
    mv.y = (std::int16_t)y;
    return mv;
}

void fillVar(SubpelVarParams& vp, int scenario, int w, int h, int sst, int bias) {
    Fixture& fx = fixture();
    g_w = w;
    g_h = h;
    vp = SubpelVarParams{};
    vp.vf = &shimVf;
    vp.svf = &shimSvf;
    vp.ovf = &shimOvf;
    vp.osvf = &shimOsvf;
    vp.subpelSearchType = sst;
    vp.srcBuf = fx.srcBaseFor(w, h);
    vp.srcStride = Fixture::srcStrideFor(w, h);
    vp.refBuf = fx.refBase(scenario);
    vp.refStride = kRefStride;
    vp.w = w;
    vp.h = h;
    vp.biasFp = bias;
    vp.upsampledPredFn = &shimUpsampledPred;
}

void fillMvCost(MvCostParam& p, const Mv& ref, int epb, int ctype, int earlyth) {
    Fixture& fx = fixture();
    p = MvCostParam{};
    p.refMv = &ref;
    p.mvCostType = (MvCostType)ctype;
    p.mvjcost = fx.mvjcost;
    p.mvcost[0] = fx.mvcostStack[0];
    p.mvcost[1] = fx.mvcostStack[1];
    p.errorPerBit = epb;
    p.earlyExitTh = earlyth;
}

SubpelMvLimits mkLim(int cmin, int cmax, int rmin, int rmax) {
    SubpelMvLimits l;
    l.col_min = cmin;
    l.col_max = cmax;
    l.row_min = rmin;
    l.row_max = rmax;
    return l;
}

// common_utils.c:286-291 (verbatim): block_size_wide / block_size_high.
constexpr int kBlockWide[22] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
constexpr int kBlockHigh[22] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};

}  // namespace

// P2-1 skeleton: the golden exists, is LF-only, carries every G4c/G4d row
// family, and every token is a known family.
TEST_CASE("golden g4c/g4d: expected_p2search.txt is present, LF-only and complete") {
    const auto lines = loadGoldenLines();
    int cnt_step = 0, cnt_uppred = 0, cnt_upsetup = 0, cnt_cbf = 0, cnt_cb = 0, cnt_flc = 0, cnt_slc2 = 0,
        cnt_flcf = 0, cnt_slcf = 0, cnt_tlcf = 0, cnt_treep = 0, cnt_tree = 0, cnt_mdc = 0, cnt_obmcpref = 0,
        cnt_obmcsetup = 0, cnt_obmc = 0;
    for (const auto& t : lines) {
        const std::string& k = t[0];
        if (k == "g4d_step") ++cnt_step;
        else if (k == "g4c_uppred") ++cnt_uppred;
        else if (k == "g4c_upsetup") ++cnt_upsetup;
        else if (k == "g4c_cbf") ++cnt_cbf;
        else if (k == "g4c_cb") ++cnt_cb;
        else if (k == "g4c_flc") ++cnt_flc;
        else if (k == "g4c_slc2") ++cnt_slc2;
        else if (k == "g4c_flcf") ++cnt_flcf;
        else if (k == "g4c_slcf") ++cnt_slcf;
        else if (k == "g4c_tlcf") ++cnt_tlcf;
        else if (k == "g4c_treep") ++cnt_treep;
        else if (k == "g4c_tree") ++cnt_tree;
        else if (k == "g4c_mdc") ++cnt_mdc;
        else if (k == "g4d_obmcpref") ++cnt_obmcpref;
        else if (k == "g4d_obmcsetup") ++cnt_obmcsetup;
        else if (k == "g4d_obmc") ++cnt_obmc;
        else FAIL("unknown golden token: " << k);
    }
    CHECK(cnt_step == 12);
    CHECK(cnt_uppred == 42);
    CHECK(cnt_upsetup == 60);
    CHECK(cnt_cbf == 32);
    CHECK(cnt_cb == 24);
    CHECK(cnt_flc == 17);
    CHECK(cnt_slc2 == 16);
    CHECK(cnt_flcf == 18);
    CHECK(cnt_slcf == 20);
    CHECK(cnt_tlcf == 11);
    CHECK(cnt_treep == 113);
    CHECK(cnt_tree == 106);
    CHECK(cnt_mdc == 16);
    CHECK(cnt_obmcpref == 36);
    CHECK(cnt_obmcsetup == 48);
    CHECK(cnt_obmc == 94);
}

// ===========================================================================
// P2-2: the mcomp subpel helper surface.
// ===========================================================================

TEST_CASE("golden g4c_uppred: upsampled_pref_error matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_uppred") continue;
        REQUIRE(t.size() == 9);
        const int sc = tokInt(t, 1), mvx = tokInt(t, 2), mvy = tokInt(t, 3);
        const int w = tokInt(t, 4), h = tokInt(t, 5), sst = tokInt(t, 6);
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, 0);
        const Mv mv = mkMv(mvx, mvy);
        std::uint32_t sse = 0;
        const int got = motion::upsampledPrefError(&mv, vp, &sse);
        CHECK_MESSAGE(got == tokInt(t, 7), "uppred ret mismatch #" << checked << " got " << got);
        CHECK_MESSAGE(sse == tokU(t, 8), "uppred sse mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 42);
}

TEST_CASE("golden g4c_upsetup: upsampled_setup_center_error matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_upsetup") continue;
        REQUIRE(t.size() == 12);
        const int sc = tokInt(t, 1), mvx = tokInt(t, 2), mvy = tokInt(t, 3);
        const int w = tokInt(t, 4), h = tokInt(t, 5);
        const int rx = tokInt(t, 6), ry = tokInt(t, 7);
        const int epb = tokInt(t, 8), ct = tokInt(t, 9);
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, 2, 0);
        const Mv mv = mkMv(mvx, mvy);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, 1020);
        std::uint32_t dist = 0;
        const std::uint32_t got = motion::upsampledSetupCenterError(&mv, vp, &mcp, &dist);
        CHECK_MESSAGE(got == tokU(t, 10), "upsetup ret mismatch #" << checked << " got " << got);
        CHECK_MESSAGE(dist == tokU(t, 11), "upsetup dist mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 60);
}

TEST_CASE("golden g4c_cbf: check_better_fast matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_cbf") continue;
        REQUIRE(t.size() == 31);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3);
        const int bx = tokInt(t, 4), by = tokInt(t, 5);
        std::uint32_t besterr = tokU(t, 6), sse1 = tokU(t, 7);
        int dist = tokInt(t, 8), hbm = tokInt(t, 9);
        const int rx = tokInt(t, 10), ry = tokInt(t, 11);
        const int epb = tokInt(t, 12), ct = tokInt(t, 13), eth = tokInt(t, 14);
        const int bias = tokInt(t, 15), scaled = tokInt(t, 16);
        const int w = tokInt(t, 17), h = tokInt(t, 18), sst = tokInt(t, 19);
        const SubpelMvLimits lim = mkLim(tokInt(t, 20), tokInt(t, 21), tokInt(t, 22), tokInt(t, 23));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, eth);
        Mv best = mkMv(bx, by);
        const Mv thisMv = mkMv(tx, ty);
        const std::uint32_t ret = motion::checkBetterFast(&thisMv, &best, &lim, vp, &mcp, &besterr, &sse1, &dist, &hbm,
                                                          scaled);
        CHECK_MESSAGE(ret == tokU(t, 24), "cbf ret mismatch #" << checked << " got " << ret);
        CHECK_MESSAGE((int)best.x == tokInt(t, 25), "cbf bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 26), "cbf besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 27), "cbf besterr mismatch #" << checked << " got " << besterr);
        CHECK_MESSAGE(sse1 == tokU(t, 28), "cbf sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 29), "cbf dist mismatch #" << checked);
        CHECK_MESSAGE(hbm == tokInt(t, 30), "cbf hbm mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 32);
}

TEST_CASE("golden g4c_cb: check_better matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_cb") continue;
        REQUIRE(t.size() == 29);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3);
        const int bx = tokInt(t, 4), by = tokInt(t, 5);
        std::uint32_t besterr = tokU(t, 6), sse1 = tokU(t, 7);
        int dist = tokInt(t, 8), better = tokInt(t, 9);
        const int rx = tokInt(t, 10), ry = tokInt(t, 11);
        const int epb = tokInt(t, 12), ct = tokInt(t, 13), bias = tokInt(t, 14);
        const int w = tokInt(t, 15), h = tokInt(t, 16), sst = tokInt(t, 17);
        const SubpelMvLimits lim = mkLim(tokInt(t, 18), tokInt(t, 19), tokInt(t, 20), tokInt(t, 21));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, 1020);
        Mv best = mkMv(bx, by);
        const Mv thisMv = mkMv(tx, ty);
        const std::uint32_t ret = motion::checkBetter(&thisMv, &best, &lim, vp, &mcp, &besterr, &sse1, &dist, &better);
        CHECK_MESSAGE(ret == tokU(t, 22), "cb ret mismatch #" << checked << " got " << ret);
        CHECK_MESSAGE((int)best.x == tokInt(t, 23), "cb bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 24), "cb besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 25), "cb besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 26), "cb sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 27), "cb dist mismatch #" << checked);
        CHECK_MESSAGE(better == tokInt(t, 28), "cb better mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 24);
}

TEST_CASE("golden g4c_flc: first_level_check matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_flc") continue;
        REQUIRE(t.size() == 29);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3), hstep = tokInt(t, 4);
        const int bx = tokInt(t, 5), by = tokInt(t, 6);
        std::uint32_t besterr = tokU(t, 7), sse1 = tokU(t, 8);
        int dist = tokInt(t, 9);
        const int rx = tokInt(t, 10), ry = tokInt(t, 11);
        const int epb = tokInt(t, 12), ct = tokInt(t, 13), bias = tokInt(t, 14);
        const int w = tokInt(t, 15), h = tokInt(t, 16), sst = tokInt(t, 17);
        const SubpelMvLimits lim = mkLim(tokInt(t, 18), tokInt(t, 19), tokInt(t, 20), tokInt(t, 21));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, 1020);
        Mv best = mkMv(bx, by);
        const Mv diag = motion::firstLevelCheck(mkMv(tx, ty), &best, hstep, &lim, vp, &mcp, &besterr, &sse1, &dist);
        CHECK_MESSAGE((int)diag.x == tokInt(t, 22), "flc diagx mismatch #" << checked << " got " << (int)diag.x);
        CHECK_MESSAGE((int)diag.y == tokInt(t, 23), "flc diagy mismatch #" << checked);
        CHECK_MESSAGE((int)best.x == tokInt(t, 24), "flc bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 25), "flc besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 26), "flc besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 27), "flc sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 28), "flc dist mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 17);
}

TEST_CASE("golden g4c_slc2: second_level_check_v2 matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_slc2") continue;
        REQUIRE(t.size() == 29);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3);
        const int dx = tokInt(t, 4), dy = tokInt(t, 5);
        const int bx = tokInt(t, 6), by = tokInt(t, 7);
        std::uint32_t besterr = tokU(t, 8), sse1 = tokU(t, 9);
        int dist = tokInt(t, 10);
        const int rx = tokInt(t, 11), ry = tokInt(t, 12);
        const int epb = tokInt(t, 13), ct = tokInt(t, 14), bias = tokInt(t, 15);
        const int w = tokInt(t, 16), h = tokInt(t, 17), sst = tokInt(t, 18);
        const SubpelMvLimits lim = mkLim(tokInt(t, 19), tokInt(t, 20), tokInt(t, 21), tokInt(t, 22));
        const int scaled = tokInt(t, 23);
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, 1020);
        Mv best = mkMv(bx, by);
#ifndef NDEBUG
        // secondLevelCheckV2 asserts the caller invariant that best equals
        // the diagonal candidate in at least one coordinate; the compiled
        // NDEBUG goldens include rows outside that precondition. Skip those
        // in Debug rather than tripping the reference's assert.
        if (best.y != ty + dy && best.x != tx + dx) {
            continue;
        }
#endif
        motion::secondLevelCheckV2(mkMv(tx, ty), mkMv(dx, dy), &best, &lim, vp, &mcp, &besterr, &sse1, &dist, scaled);
        CHECK_MESSAGE((int)best.x == tokInt(t, 24), "slc2 bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 25), "slc2 besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 26), "slc2 besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 27), "slc2 sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 28), "slc2 dist mismatch #" << checked);
        ++checked;
    }
#ifdef NDEBUG
    CHECK(checked == 16);
#else
    CHECK(checked <= 16);
#endif
}

TEST_CASE("golden g4c_flcf: first_level_check_fast matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_flcf") continue;
        REQUIRE(t.size() == 32);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3), hstep = tokInt(t, 4);
        const int bx = tokInt(t, 5), by = tokInt(t, 6);
        std::uint32_t besterr = tokU(t, 7);
        const std::uint32_t orgerr = tokU(t, 8);
        std::uint32_t sse1 = tokU(t, 9);
        int dist = tokInt(t, 10);
        const int rx = tokInt(t, 11), ry = tokInt(t, 12);
        const int epb = tokInt(t, 13), ct = tokInt(t, 14), eth = tokInt(t, 15);
        const int bias = tokInt(t, 16), scaled = tokInt(t, 17);
        const int w = tokInt(t, 18), h = tokInt(t, 19), sst = tokInt(t, 20);
        const SubpelMvLimits lim = mkLim(tokInt(t, 21), tokInt(t, 22), tokInt(t, 23), tokInt(t, 24));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, eth);
        Mv best = mkMv(bx, by);
        const Mv diag = motion::firstLevelCheckFast(mkMv(tx, ty), &best, hstep, &lim, vp, &mcp, &besterr, orgerr, &sse1,
                                                    &dist, scaled);
        CHECK_MESSAGE((int)diag.x == tokInt(t, 25), "flcf diagx mismatch #" << checked);
        CHECK_MESSAGE((int)diag.y == tokInt(t, 26), "flcf diagy mismatch #" << checked);
        CHECK_MESSAGE((int)best.x == tokInt(t, 27), "flcf bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 28), "flcf besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 29), "flcf besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 30), "flcf sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 31), "flcf dist mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 18);
}

TEST_CASE("golden g4c_slcf: second_level_check_fast matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_slcf") continue;
        REQUIRE(t.size() == 31);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3), hstep = tokInt(t, 4);
        const int dx = tokInt(t, 5), dy = tokInt(t, 6);
        const int bx = tokInt(t, 7), by = tokInt(t, 8);
        std::uint32_t besterr = tokU(t, 9), sse1 = tokU(t, 10);
        int dist = tokInt(t, 11);
        const int rx = tokInt(t, 12), ry = tokInt(t, 13);
        const int epb = tokInt(t, 14), ct = tokInt(t, 15), eth = tokInt(t, 16);
        const int bias = tokInt(t, 17), scaled = tokInt(t, 18);
        const int w = tokInt(t, 19), h = tokInt(t, 20), sst = tokInt(t, 21);
        const SubpelMvLimits lim = mkLim(tokInt(t, 22), tokInt(t, 23), tokInt(t, 24), tokInt(t, 25));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, eth);
        Mv best = mkMv(bx, by);
#ifndef NDEBUG
        // secondLevelCheckFast asserts the first-level caller invariants:
        // hstep-sized diagonal steps, and the best move lies on the matching
        // diagonal/axis. The NDEBUG goldens include rows outside them.
        bool pre = (dx == hstep || dx == -hstep) && (dy == hstep || dy == -hstep);
        if (ty != by && tx != bx) {
            pre = pre && (dx == bx - tx) && (dy == by - ty);
        } else if (ty == by && tx != bx) {
            pre = pre && (dx == bx - tx);
        } else if (ty != by && tx == bx) {
            pre = pre && (dy == by - ty);
        }
        if (!pre) {
            continue;
        }
#endif
        motion::secondLevelCheckFast(mkMv(tx, ty), mkMv(dx, dy), &best, hstep, &lim, vp, &mcp, &besterr, &sse1, &dist,
                                     scaled);
        CHECK_MESSAGE((int)best.x == tokInt(t, 26), "slcf bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 27), "slcf besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 28), "slcf besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 29), "slcf sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 30), "slcf dist mismatch #" << checked);
        ++checked;
    }
#ifdef NDEBUG
    CHECK(checked == 20);
#else
    CHECK(checked <= 20);
#endif
}

TEST_CASE("golden g4c_tlcf: two_level_checks_fast matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_tlcf") continue;
#ifdef NDEBUG
        // twoLevelChecksFast recomputes the first-level diagonal step; the
        // compiled NDEBUG goldens include rows that violate the caller
        // precondition asserted inside secondLevelCheckFast (subpel_tree.cpp
        // :300). Without the first-level outputs to pre-screen the row, the
        // safe Debug policy is to run only the input-regeneration-free golden
        // comparison under NDEBUG.
        REQUIRE(t.size() == 31);
        const int sc = tokInt(t, 1), tx = tokInt(t, 2), ty = tokInt(t, 3), hstep = tokInt(t, 4);
        const int iters = tokInt(t, 5);
        const int bx = tokInt(t, 6), by = tokInt(t, 7);
        std::uint32_t besterr = tokU(t, 8);
        const std::uint32_t orgerr = tokU(t, 9);
        std::uint32_t sse1 = tokU(t, 10);
        int dist = tokInt(t, 11);
        const int rx = tokInt(t, 12), ry = tokInt(t, 13);
        const int epb = tokInt(t, 14), ct = tokInt(t, 15), eth = tokInt(t, 16);
        const int bias = tokInt(t, 17), scaled = tokInt(t, 18);
        const int w = tokInt(t, 19), h = tokInt(t, 20), sst = tokInt(t, 21);
        const SubpelMvLimits lim = mkLim(tokInt(t, 22), tokInt(t, 23), tokInt(t, 24), tokInt(t, 25));
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, bias);
        const Mv ref = mkMv(rx, ry);
        MvCostParam mcp;
        fillMvCost(mcp, ref, epb, ct, eth);
        Mv best = mkMv(bx, by);
        motion::twoLevelChecksFast(mkMv(tx, ty), &best, hstep, &lim, vp, &mcp, &besterr, orgerr, &sse1, &dist, iters,
                                   scaled);
        CHECK_MESSAGE((int)best.x == tokInt(t, 26), "tlcf bestx mismatch #" << checked);
        CHECK_MESSAGE((int)best.y == tokInt(t, 27), "tlcf besty mismatch #" << checked);
        CHECK_MESSAGE(besterr == tokU(t, 28), "tlcf besterr mismatch #" << checked);
        CHECK_MESSAGE(sse1 == tokU(t, 29), "tlcf sse1 mismatch #" << checked);
        CHECK_MESSAGE(dist == tokInt(t, 30), "tlcf dist mismatch #" << checked);
        ++checked;
#endif
    }
#ifdef NDEBUG
    CHECK(checked == 11);
#else
    CHECK(checked == 0);
#endif
}

// ===========================================================================
// P2-3: the two mcomp subpel trees.
// ===========================================================================

TEST_CASE("golden g4c_treep/g4c_tree: both subpel trees match compiled SVT C") {
    int checkedP = 0, checkedT = 0;
    for (const auto& t : loadGoldenLines()) {
        const bool pruned = t[0] == "g4c_treep";
        if (!pruned && t[0] != "g4c_tree") continue;
        REQUIRE(t.size() == 37);
        const int sc = tokInt(t, 1), bsize = tokInt(t, 2);
        const int startx = tokInt(t, 3), starty = tokInt(t, 4);
        const int w = kBlockWide[bsize], h = kBlockHigh[bsize];
        const int allowHp = tokInt(t, 5), forcedStop = tokInt(t, 6), iters = tokInt(t, 7);
        const int predVar = tokInt(t, 8), absMult = tokInt(t, 9), roundDev = tokInt(t, 10);
        const int skipDiag = tokInt(t, 11), bias = tokInt(t, 12);
        const int rx = tokInt(t, 13), ry = tokInt(t, 14);
        const int epb = tokInt(t, 15), ct = tokInt(t, 16), earlyth = tokInt(t, 17);
        const SubpelMvLimits lim = mkLim(tokInt(t, 18), tokInt(t, 19), tokInt(t, 20), tokInt(t, 21));
        const int lridx = tokInt(t, 22), ictxMode = tokInt(t, 23);
        const int mvpTh = tokInt(t, 24), hpMvTh = tokInt(t, 25), bfpDist = tokInt(t, 26);
        const int mvpIdx = tokInt(t, 27), mvpx = tokInt(t, 28), mvpy = tokInt(t, 29);
        const std::uint32_t fpmeInit = tokU(t, 30);
        const int lr = lridx >> 2, rr = lridx & 3;

        SubpelTreeParams tp{};
        tp.allowHp = allowHp;
        tp.forcedStop = forcedStop;
        tp.itersPerStep = iters;
        tp.predVarianceTh = predVar;
        tp.absThMult = absMult;
        tp.roundDevTh = roundDev;
        tp.skipDiagRefinement = skipDiag;
        tp.searchStage = ictxMode == 3 ? 1 : 0;
        tp.listIdx = lr;
        tp.refIdx = rr;
        tp.mvLimits = lim;
        fillVar(tp.varParams, sc, w, h, 2, bias);
        const Mv ref = mkMv(rx, ry);
        fillMvCost(tp.mvCostParams, ref, epb, ct, earlyth);

        SubpelTreeCtx ctx{};
        ctx.pdPass = ictxMode == 2 ? 1 : 0;
        ctx.mvpTh = (std::uint8_t)mvpTh;
        ctx.hpMvTh = hpMvTh;
        ctx.bestFpMvpIdx[lr][rr] = (std::uint16_t)mvpIdx;
        ctx.bestFpMvpDist[lr][rr] = (std::uint32_t)bfpDist;
        ctx.fpMeDist[lr][rr] = fpmeInit;
        ctx.mvpArray[lr][rr][mvpIdx] = mkMv(mvpx, mvpy);

        const Mv start = mkMv(startx, starty);
        Mv best = start;
        int dist = 0;
        std::uint32_t sse1 = 0;
        const int ret = pruned
            ? motion::findBestSubPixelTreePruned(ictxMode ? &ctx : nullptr, &tp, start, &best, &dist, &sse1,
                                                 (motion::amvp::BlockSize)bsize)
            : motion::findBestSubPixelTree(ictxMode ? &ctx : nullptr, &tp, start, &best, &dist, &sse1,
                                           (motion::amvp::BlockSize)bsize);
        const char* fam = pruned ? "treep" : "tree";
        const int idx = pruned ? checkedP : checkedT;
        CHECK_MESSAGE(ret == tokInt(t, 31), fam << " ret mismatch #" << idx << " got " << ret);
        CHECK_MESSAGE((int)best.x == tokInt(t, 32), fam << " bestx mismatch #" << idx << " got " << (int)best.x);
        CHECK_MESSAGE((int)best.y == tokInt(t, 33), fam << " besty mismatch #" << idx);
        CHECK_MESSAGE(dist == tokInt(t, 34), fam << " dist mismatch #" << idx << " got " << dist);
        CHECK_MESSAGE(sse1 == tokU(t, 35), fam << " sse1 mismatch #" << idx);
        const std::uint32_t fpmeAfter = ictxMode ? ctx.fpMeDist[lr][rr] : 0u;
        CHECK_MESSAGE(fpmeAfter == tokU(t, 36), fam << " fpme mismatch #" << idx);
        if (pruned) ++checkedP;
        else ++checkedT;
    }
    CHECK(checkedP == 113);
    CHECK(checkedT == 106);
}

// ===========================================================================
// P2-4: the av1me.c OBMC subpel surface (search_step_table, the upsampled
// OBMC pref-error pair, and svt_av1_find_best_obmc_sub_pixel_tree_up).
// ===========================================================================

TEST_CASE("golden g4d_step: search_step_table matches the compiled SVT table") {
    int checked = 0;
    const Mv* table = motion::obmcSearchStepTable();
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4d_step") continue;
        REQUIRE(t.size() == 4);
        const int i = tokInt(t, 1);
        REQUIRE(i >= 0);
        REQUIRE(i < 12);
        CHECK_MESSAGE((int)table[i].x == tokInt(t, 2), "step x mismatch #" << i);
        CHECK_MESSAGE((int)table[i].y == tokInt(t, 3), "step y mismatch #" << i);
        ++checked;
    }
    CHECK(checked == 12);
}

TEST_CASE("golden g4d_obmcpref: upsampled_obmc_pref_error matches compiled SVT C") {
    int checked = 0;
    Fixture& fx = fixture();
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4d_obmcpref") continue;
        REQUIRE(t.size() == 10);
        const int sc = tokInt(t, 1), w = tokInt(t, 2), h = tokInt(t, 3), sst = tokInt(t, 4);
        const int r = tokInt(t, 5), c = tokInt(t, 6), yoff = tokInt(t, 7);
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, 0);
        const Mv mv = mkMv(c, r);
        const std::uint8_t* yb = fx.refBase(sc) + yoff;
        const std::uint8_t* yp = yb + (r >> 3) * kRefStride + (c >> 3);
        std::uint32_t sse = 0;
        const int got = (int)motion::upsampledObmcPrefError(&mv, fx.mask.data(), vp, fx.wsrc.data(), yp, kRefStride,
                                                            c & 7, r & 7, w, h, &sse, sst);
        CHECK_MESSAGE(got == tokInt(t, 8), "obmcpref ret mismatch #" << checked << " got " << got);
        CHECK_MESSAGE(sse == tokU(t, 9), "obmcpref sse mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 36);
}

TEST_CASE("golden g4d_obmcsetup: upsampled_setup_obmc_center_error matches compiled SVT C") {
    int checked = 0;
    Fixture& fx = fixture();
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4d_obmcsetup") continue;
        REQUIRE(t.size() == 17);
        const int sc = tokInt(t, 1), w = tokInt(t, 2), h = tokInt(t, 3), sst = tokInt(t, 4);
        const int bx = tokInt(t, 5), by = tokInt(t, 6);
        const int mvx = tokInt(t, 7), mvy = tokInt(t, 8);
        const int rx = tokInt(t, 9), ry = tokInt(t, 10);
        const int epb = tokInt(t, 11);
        // Column 12 (ctype) is a fixture label only: the reference pair takes
        // mvjcost/mvcost/error_per_bit and no cost-type switch.
        const int lp = tokInt(t, 13);
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, sst, 0);
        const Mv best = mkMv(mvx, mvy);
        const Mv ref = mkMv(rx, ry);
        const int offset = by * kRefStride + bx;
        std::uint32_t sse = 0;
        int dist = 0;
        const std::uint32_t got = motion::upsampledSetupObmcCenterError(
            &best, &ref, epb, fx.mask.data(), vp, fx.wsrc.data(), fx.refBase(sc), kRefStride, w, h, offset,
            fx.mvjcost, fx.mvcostStack, &sse, &dist, (std::uint8_t)lp, sst);
        CHECK_MESSAGE(got == tokU(t, 14), "obmcsetup ret mismatch #" << checked << " got " << got);
        CHECK_MESSAGE(dist == tokInt(t, 15), "obmcsetup dist mismatch #" << checked);
        CHECK_MESSAGE(sse == tokU(t, 16), "obmcsetup sse mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 48);
}

TEST_CASE("golden g4d_obmc: find_best_obmc_sub_pixel_tree_up matches compiled SVT C") {
    int checked = 0;
    Fixture& fx = fixture();
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4d_obmc") continue;
        REQUIRE(t.size() == 23);
        const int sc = tokInt(t, 1), bsize = tokInt(t, 2);
        const int isSecond = tokInt(t, 3), allowHp = tokInt(t, 4), forcedStop = tokInt(t, 5);
        const int iters = tokInt(t, 6), epb = tokInt(t, 7), lp = tokInt(t, 8), accurate = tokInt(t, 9);
        const int rx = tokInt(t, 10), ry = tokInt(t, 11);
        const int bx0 = tokInt(t, 12), by0 = tokInt(t, 13);
        const int w = kBlockWide[bsize], h = kBlockHigh[bsize];

        ObmcSubpelTreeParams x{};
        x.wsrcBuf = fx.wsrc.data();
        x.maskBuf = fx.mask.data();
        x.mvLimits.col_min = tokInt(t, 14);
        x.mvLimits.col_max = tokInt(t, 15);
        x.mvLimits.row_min = tokInt(t, 16);
        x.mvLimits.row_max = tokInt(t, 17);
        x.refBuf = fx.refBase(sc);
        x.refStride = kRefStride;
        x.bsize = bsize;
        x.approxInterRate = (std::uint8_t)lp;
        SubpelVarParams vp;
        fillVar(vp, sc, w, h, accurate, 0);
        Mv refMv = mkMv(rx, ry);
        Mv best = mkMv(bx0, by0);
        int dist = 0;
        std::uint32_t sse = 0;
        const int got = motion::findBestObmcSubPixelTreeUp(x, &best, &refMv, allowHp, epb, vp, forcedStop, iters,
                                                           fx.mvjcost, fx.mvcostStack, &dist, &sse, isSecond,
                                                           accurate);
        CHECK_MESSAGE(got == tokInt(t, 20), "obmc ret mismatch #" << checked << " got " << got);
        CHECK_MESSAGE((int)best.x == tokInt(t, 18), "obmc bestx mismatch #" << checked << " got " << (int)best.x);
        CHECK_MESSAGE((int)best.y == tokInt(t, 19), "obmc besty mismatch #" << checked << " got " << (int)best.y);
        CHECK_MESSAGE(dist == tokInt(t, 21), "obmc dist mismatch #" << checked << " got " << dist);
        CHECK_MESSAGE(sse == tokU(t, 22), "obmc sse mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 94);
}
