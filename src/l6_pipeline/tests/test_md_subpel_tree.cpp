// P2-3: the l6 md_subpel_search / read_refine_me_mvs golden rows through the
// REAL l5 subpel tree (MdSubpelSearchFn bound to findBestSubPixelTreePruned).
//
// Oracle: the g4c_mdc rows of tools/golden_gen/expected_p2search.txt. Those
// rows are produced by the COMPILED SVT mcomp.c tree
// (svt_av1_find_best_sub_pixel_tree_pruned) on the exact MsParams the
// reference md_subpel_search derivation (product_coding_loop.c:2462-2578:
// mi-row/col limits, set_mv_search_range, set_subpel_mv_search_range, mv
// cost params, blk_org src/ref origins, subpel start mv) produces for each
// fixture; main_p2search.c's emit_mdc transcribes that derivation
// independently of the port. The port's mdSubpelSearch runs with the real
// l5 tree bound as MdSubpelSearchFn and must reproduce ret + best_mv; the
// port's readRefineMeMvs runs with the same binding and must book the same
// MV/cost.
//
// Fixtures and the injected variance/upsampled-pred shims are the shared
// scaffolding mirrored verbatim from tools/golden_gen/main_p2search.c.

#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <amvp.h>
#include <coding_loop_helpers.h>
#include <md_core.h>
#include <motion_search.h>
#include <subpel_tree.h>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace mdc = pipeline::mdc;
namespace amvp = motion::amvp;

namespace {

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

// The injected upsampled predictor (mirrors main_p2search.c's
// svt_aom_upsampled_pred -> the port's UpsampledPredFn shape).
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
    std::int32_t mvjcost[4];
    std::vector<std::int32_t> mvcostY;
    std::vector<std::int32_t> mvcostX;
    const std::int32_t* mvcostStack[2];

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

// common_utils.c:286-291: block_size_wide / block_size_high.
constexpr int kBlockWide[22] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
constexpr int kBlockHigh[22] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};

// The MdSubpelSearchFn binding: adapts the l6 MdSubpelParams window to the
// l5 SubpelTreeParams and calls the real pruned subpel tree. The variance
// dispatch and the injected upsampled predictor are the shared test shims.
int mdSubpelTreeBinding(mdc::FlCtx& ctx, const mdc::MdSubpelParams& p, pipeline::Mv2 start, pipeline::Mv2* best) {
    (void)ctx;
    motion::SubpelTreeParams tp{};
    tp.allowHp = p.allow_hp;
    tp.forcedStop = p.forced_stop;
    tp.itersPerStep = p.iters_per_step;
    tp.predVarianceTh = p.pred_variance_th;
    tp.absThMult = p.abs_th_mult;
    tp.roundDevTh = p.round_dev_th;
    tp.skipDiagRefinement = p.skip_diag_refinement;
    tp.searchStage = p.search_stage;
    tp.listIdx = p.list_idx;
    tp.refIdx = p.ref_idx;
    tp.mvLimits.col_min = p.col_min;
    tp.mvLimits.col_max = p.col_max;
    tp.mvLimits.row_min = p.row_min;
    tp.mvLimits.row_max = p.row_max;
    tp.mvCostParams.refMv = p.mv_cost_params.ref_mv;
    tp.mvCostParams.mvCostType = (motion::MvCostType)p.mv_cost_params.mv_cost_type;
    tp.mvCostParams.mvjcost = p.mv_cost_params.mvjcost;
    tp.mvCostParams.mvcost[0] = p.mv_cost_params.mvcost[0];
    tp.mvCostParams.mvcost[1] = p.mv_cost_params.mvcost[1];
    tp.mvCostParams.errorPerBit = p.mv_cost_params.error_per_bit;
    tp.mvCostParams.earlyExitTh = (int)p.mv_cost_params.early_exit_th;
    tp.varParams.vf = &shimVf;
    tp.varParams.svf = &shimSvf;
    tp.varParams.srcBuf = p.src_buf.buf;
    tp.varParams.srcStride = p.src_buf.stride;
    tp.varParams.refBuf = p.ref_buf.buf;
    tp.varParams.refStride = p.ref_buf.stride;
    tp.varParams.subpelSearchType = p.subpel_search_type;
    tp.varParams.w = p.var_w;
    tp.varParams.h = p.var_h;
    tp.varParams.biasFp = p.bias_fp;
    tp.varParams.upsampledPredFn = &shimUpsampledPred;
    g_w = p.var_w;
    g_h = p.var_h;

    motion::Mv startMv = start;
    motion::Mv bestMv = start;
    int dist = 0;
    std::uint32_t sse = 0;
    const int ret = motion::findBestSubPixelTreePruned(nullptr, &tp, startMv, &bestMv, &dist, &sse,
                                                       (motion::amvp::BlockSize)p.bsize);
    best->x = bestMv.x;
    best->y = bestMv.y;
    return ret;
}

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p2search.txt";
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
    REQUIRE_MESSAGE(lines.size() > 200, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }
unsigned tokU(const std::vector<std::string>& t, int i) { return (unsigned)std::strtoul(t[i].c_str(), nullptr, 10); }

// The g4c_mdc row schema (main_p2search.c emit_mdc):
// 0 token, 1 scenario, 2 bsize, 3 blk_org_x, 4 blk_org_y, 5 me_mvx, 6 me_mvy,
// 7 allow_hp, 8 forced_stop, 9 iters, 10 predvar, 11 absmult, 12 rounddev,
// 13 ctrls_skipdiag, 14 ctx_skipdiag, 15 bias, 16 sst, 17 refx, 18 refy,
// 19 epb, 20 sq_size, 21 mi_row, 22 mi_col, 23 cm_mi_rows, 24 cm_mi_cols,
// 25 besterr, 26 bestx, 27 besty, 28 distortion, 29 sse1.
struct MdcCase {
    int sc, bsize, orgx, orgy, memvx, memvy, allowHp, fs, iters, predvar, absmult, rounddev, csd, ctxsd, bias, sst;
    int rx, ry, epb, sq, mir, mic, cmr, cmc;
    int besterr, bestx, besty;
};

MdcCase parseMdc(const std::vector<std::string>& t) {
    REQUIRE(t.size() == 30);
    MdcCase c;
    c.sc = tokInt(t, 1);
    c.bsize = tokInt(t, 2);
    c.orgx = tokInt(t, 3);
    c.orgy = tokInt(t, 4);
    c.memvx = tokInt(t, 5);
    c.memvy = tokInt(t, 6);
    c.allowHp = tokInt(t, 7);
    c.fs = tokInt(t, 8);
    c.iters = tokInt(t, 9);
    c.predvar = tokInt(t, 10);
    c.absmult = tokInt(t, 11);
    c.rounddev = tokInt(t, 12);
    c.csd = tokInt(t, 13);
    c.ctxsd = tokInt(t, 14);
    c.bias = tokInt(t, 15);
    c.sst = tokInt(t, 16);
    c.rx = tokInt(t, 17);
    c.ry = tokInt(t, 18);
    c.epb = tokInt(t, 19);
    c.sq = tokInt(t, 20);
    c.mir = tokInt(t, 21);
    c.mic = tokInt(t, 22);
    c.cmr = tokInt(t, 23);
    c.cmc = tokInt(t, 24);
    c.besterr = tokInt(t, 25);
    c.bestx = tokInt(t, 26);
    c.besty = tokInt(t, 27);
    return c;
}

// Fill the FlCtx / PicBuf / MdSubPelCtrls fixture for one mdc row (exactly the
// fields mdSubpelSearch's derivation consumes).
struct MdcEnv {
    mdc::FlCtx ctx{};
    mdc::PicBuf input{};
    mdc::PicBuf refP{};
    mdc::MdSubPelCtrls ctrls{};
};

MdcEnv makeMdcEnv(const MdcCase& c) {
    Fixture& fx = fixture();
    MdcEnv e;
    e.ctx.geom.bsize = (entropy::BlockSize)c.bsize;
    e.ctx.geom.bwidth = (std::uint32_t)kBlockWide[c.bsize];
    e.ctx.geom.bheight = (std::uint32_t)kBlockHigh[c.bsize];
    e.ctx.geom.sq_size = (std::uint32_t)c.sq;
    e.ctx.blk_org_x = c.orgx;
    e.ctx.blk_org_y = c.orgy;
    e.ctx.ref_mv.x = (std::int16_t)c.rx;
    e.ctx.ref_mv.y = (std::int16_t)c.ry;
    e.ctx.nmv_vec_cost = fx.mvjcost;
    e.ctx.nmvcoststack0 = fx.mvcostStack[0];
    e.ctx.nmvcoststack1 = fx.mvcostStack[1];
    e.ctx.full_lambda_md[0] = (std::uint32_t)c.epb << 6;
    e.ctx.md_subpel_skip_diag_refinement = (std::uint8_t)c.ctxsd;
    e.ctx.meBlockOffset = 4;
    e.ctx.meCandOffset = 4 * 23;
    e.ctx.totRefFrameTypes = 1;
    e.ctx.refFrameTypeArr[0] = amvp::kLastFrame;
    e.ctx.shape = 0;  // PART_N
    e.ctx.mdSubpelSearchMethod = mdc::kSubpelTree;
    e.ctx.refPicArr[0][0] = &e.refP;

    e.input.buf = (std::uint8_t*)fx.srcBaseFor(kBlockWide[c.bsize], kBlockHigh[c.bsize]);
    e.input.stride = (std::uint32_t)Fixture::srcStrideFor(kBlockWide[c.bsize], kBlockHigh[c.bsize]);
    e.input.width = e.input.stride;
    e.input.height = e.input.stride;
    e.refP.buf = (std::uint8_t*)fx.refBase(c.sc);
    e.refP.stride = kRefStride;
    e.refP.width = kRefStride;
    e.refP.height = kRefH;
    e.refP.max_width = kRefStride;
    e.refP.max_height = kRefH;
    // The real references carry a border; readRefineMeMvs's boundary clip
    // keeps small negative subpel mvs unclipped only when border > 0.
    e.refP.border = 32;

    e.ctrls.enabled = 1;
    e.ctrls.max_precision = (mdc::SubpelForceStop)c.fs;
    e.ctrls.subpel_iters_per_step = c.iters;
    e.ctrls.subpel_search_type = (mdc::SubpelSearchType)c.sst;
    e.ctrls.pred_variance_th = c.predvar;
    e.ctrls.abs_th_mult = (std::uint8_t)c.absmult;
    e.ctrls.round_dev_th = c.rounddev;
    e.ctrls.skip_diag_refinement = (std::uint8_t)c.csd;
    e.ctrls.bias_fp = c.bias;
    return e;
}

void chooseStub(mdc::FlCtx& ctx, std::int32_t refPair, pipeline::Mv2 meMv, pipeline::Mv2* bestPredMv) {
    (void)refPair;
    (void)meMv;
    bestPredMv[0] = ctx.ref_mv;
}

}  // namespace

TEST_CASE("P2-3 g4c_mdc: mdSubpelSearch through the real l5 tree matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_mdc") continue;
        const MdcCase c = parseMdc(t);
        MdcEnv e = makeMdcEnv(c);
        pipeline::Mv2 meMv;
        meMv.x = (std::int16_t)c.memvx;
        meMv.y = (std::int16_t)c.memvy;
        const int ret = mdc::mdSubpelSearch(&e.ctx, e.input, e.refP, mdc::kSpelMe, e.ctrls, amvp::kLastFrame, &meMv,
                                            (std::uint8_t)c.allowHp, c.mir, c.mic, c.cmr, c.cmc, 100,
                                            mdSubpelTreeBinding);
        CHECK_MESSAGE(ret == c.besterr, "mdc besterr mismatch #" << checked << " got " << ret);
        CHECK_MESSAGE((int)meMv.x == c.bestx, "mdc bestx mismatch #" << checked << " got " << (int)meMv.x);
        CHECK_MESSAGE((int)meMv.y == c.besty, "mdc besty mismatch #" << checked << " got " << (int)meMv.y);
        ++checked;
    }
    CHECK(checked == 16);
}

TEST_CASE("P2-3 readRefineMeMvs through the real l5 tree books the golden mv/cost") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "g4c_mdc") continue;
        const MdcCase c = parseMdc(t);
        // read_refine_me_mvs calls md_subpel_search with allow_hp = 0 and
        // clips the ME mv to the picture boundary; only replay rows whose
        // allow_hp is 0 and whose fullpel ME mv is not clipped.
        if (c.allowHp != 0) continue;
        const int fullx = c.memvx / 8, fully = c.memvy / 8;
        const int bw = kBlockWide[c.bsize], bh = kBlockHigh[c.bsize];
        const int border = 32;
        if (c.orgx + fullx < -border || c.orgy + fully < -border || c.orgx + fullx + bw > kRefStride + border ||
            c.orgy + fully + bh > kRefH + border)
            continue;

        std::vector<std::uint8_t> totalCnt(85, 0);
        std::vector<l16_rdo::MeCandidate> cands(85 * 23);
        std::vector<pipeline::Mv2> mvArr(85 * 8);
        totalCnt[4] = 1;
        l16_rdo::MeCandidate& cand = cands[4 * 23];
        cand = l16_rdo::MeCandidate{};
        cand.direction = 0;
        cand.ref0List = 0;
        cand.refIdxL0 = 0;
        mvArr[4 * 8 + 0] = pipeline::Mv2{(std::int16_t)fullx, (std::int16_t)fully};
        mdc::MdMeSbResults me{};
        me.total_me_candidate_index = totalCnt.data();
        me.me_mv_array = mvArr.data();
        me.me_candidate_array = cands.data();

        MdcEnv e = makeMdcEnv(c);
        mdc::readRefineMeMvs(&e.ctx, e.input, &me, 4, 8, 23, 100, chooseStub, mdSubpelTreeBinding, e.ctrls,
                             mdc::MdNsqCtrls{}, mdc::MdSqCtrls{}, c.mir, c.mic, c.cmr, c.cmc, false, false);
        CHECK_MESSAGE(e.ctx.postSubpelMeMvCost[0][0] == c.besterr,
                      "rrm cost mismatch #" << checked << " got " << e.ctx.postSubpelMeMvCost[0][0]);
        CHECK_MESSAGE((int)e.ctx.sbMeMv[0][0].x == c.bestx, "rrm bestx mismatch #" << checked);
        CHECK_MESSAGE((int)e.ctx.sbMeMv[0][0].y == c.besty, "rrm besty mismatch #" << checked);
        CHECK_MESSAGE(e.ctx.md_me_dist == (std::uint32_t)c.besterr, "rrm md_me_dist mismatch #" << checked);
        ++checked;
    }
    CHECK(checked == 4);
}
