// P2-11a: the per-leaf searched decision driver over the 2x2 grid of 32x32
// leaves (artifact B).
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Include order: pipeline.h pulls intra.h before its rdlite.h -> rate_est.h
// macros, so it parses first.
#include <pipeline.h>
#include <pixels.h>
#include <entropy.h>
#include <coding_loop_helpers.h>
#include <md_core.h>

#include "inter_decision.h"
#include "p3_10_dtrace9.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

constexpr std::uint32_t kCellQindex = 100;
constexpr std::uint32_t kP2FullLambda = 33847;  // dtrace case-0 fixture lambda

void fillCs4(pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
    for (int yy = 0; yy < 64; ++yy)
        for (int xx = 0; xx < 64; ++xx)
            y.at(xx, yy) = static_cast<std::uint8_t>((yy < 32) ? (xx + yy + 1) : 0);
    for (int yy = 0; yy < 32; ++yy)
        for (int xx = 0; xx < 32; ++xx) {
            const std::uint8_t uu = static_cast<std::uint8_t>((yy < 16) ? 2 * (xx + yy + 2) : 0);
            u.at(xx, yy) = uu;
            v.at(xx, yy) = static_cast<std::uint8_t>(255 - uu);
        }
}

void extendBorders8(pixels::Plane& p) {
    const int w = p.width(), h = p.height();
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= 8; ++k) {
            p.at(-k, y) = p.at(0, y);
            p.at(w - 1 + k, y) = p.at(w - 1, y);
        }
    for (int x = -8; x < w + 8; ++x) {
        const int cx = x < 0 ? 0 : (x >= w ? w - 1 : x);
        for (int k = 1; k <= 8; ++k) {
            p.at(x, -k) = p.at(cx, 0);
            p.at(x, h - 1 + k) = p.at(cx, h - 1);
        }
    }
}

struct ArtifactFixture {
    pixels::Plane f0Y{64, 64, 8}, f0U{32, 32, 8}, f0V{32, 32, 8};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    ArtifactFixture() {
        pixels::Plane srcY{64, 64, 8}, srcU{32, 32, 8}, srcV{32, 32, 8};
        fillCs4(srcY, srcU, srcV);
        std::int32_t cY[4096] = {0}, cU[1024] = {0}, cV[1024] = {0};
        std::uint8_t mY[1] = {0}, mU[1] = {0}, mV[1] = {0};
        std::uint16_t eY[1] = {0}, eU[1] = {0}, eV[1] = {0};
        std::vector<unsigned char> tile(32768, 0);
        entropy::AomWriter w{};
        w.ec.buf = tile.data();
        entropy::EcFrameContext fc;
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, cY, cU, cV, mY, mU, mV, eY, eU,
                                     eV, kCellQindex, 64, &w, &fc, &naY, &naU, &naV);
        ok = w.pos > 0;
        if (!ok) return;
        extendBorders8(f0Y);
        extendBorders8(f0U);
        extendBorders8(f0V);
        for (int yy = 0; yy < 64; ++yy)
            for (int xx = 0; xx < 64; ++xx)
                s1Y.at(xx, yy) = srcY.at(xx, yy >= 4 ? yy - 4 : 0);
        for (int yy = 0; yy < 32; ++yy)
            for (int xx = 0; xx < 32; ++xx) {
                s1U.at(xx, yy) = srcU.at(xx, yy >= 2 ? yy - 2 : 0);
                s1V.at(xx, yy) = srcV.at(xx, yy >= 2 ? yy - 2 : 0);
            }
    }
};

pipeline::InterDecisionInput makeInput(const ArtifactFixture& fx) {
    pipeline::InterDecisionInput in{};
    in.srcY = &fx.s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(fx.s1Y.stride());
    in.srcU = &fx.s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(fx.s1U.stride());
    in.srcV = &fx.s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(fx.s1V.stride());
    in.refY = &fx.f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(fx.f0Y.stride());
    in.refU = &fx.f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(fx.f0U.stride());
    in.refV = &fx.f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(fx.f0V.stride());
    in.qindex = (std::int32_t)kCellQindex;
    in.fullLambda = kP2FullLambda;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    return in;
}

// --- dtrace2 row parsing --------------------------------------------------
struct Dtrace2Row {
    int leaf = 0;
    std::uint32_t lambda = 0;
    std::uint32_t numCands = 0;
    std::int32_t meMv = 0;
    std::int32_t meFpMv = 0;
    std::uint32_t meSad = 0;
    std::int16_t modeCtx = 0;
    std::uint8_t refMvCount = 0;
    std::int32_t refMvWeight[4] = {0, 0, 0, 0};
    std::uint8_t neighborsRefCounts[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    struct Cand {
        std::int32_t mode = 0;
        std::int32_t rf0 = 0;
        std::int32_t rf1 = 0;
        std::int32_t mv0 = 0;
        std::int32_t pred0 = 0;
        std::int32_t drl = 0;
        std::uint64_t lumaDist = 0;
    };
    std::vector<Cand> cands;
    std::uint32_t chosen = 0;
    std::vector<std::uint64_t> costs;
};

std::vector<Dtrace2Row> loadDtrace2Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<Dtrace2Row> out;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        if (tok.empty() || tok[0] != "dtrace2") continue;
        Dtrace2Row r{};
        std::size_t i = 1;
        auto nextI = [&]() -> long long {
            REQUIRE(i < tok.size());
            return std::strtoll(tok[i++].c_str(), nullptr, 10);
        };
        r.leaf = (int)nextI();
        r.lambda = (std::uint32_t)nextI();
        r.numCands = (std::uint32_t)nextI();
        r.meMv = (std::int32_t)nextI();
        r.meFpMv = (std::int32_t)nextI();
        r.meSad = (std::uint32_t)nextI();
        r.modeCtx = (std::int16_t)nextI();
        r.refMvCount = (std::uint8_t)nextI();
        for (int k = 0; k < 4; ++k) r.refMvWeight[k] = (std::int32_t)nextI();
        for (int k = 0; k < 8; ++k) r.neighborsRefCounts[k] = (std::uint8_t)nextI();
        REQUIRE(r.numCands <= 8);
        for (std::uint32_t c = 0; c < r.numCands; ++c) {
            Dtrace2Row::Cand cd{};
            cd.mode = (std::int32_t)nextI();
            cd.rf0 = (std::int32_t)nextI();
            cd.rf1 = (std::int32_t)nextI();
            cd.mv0 = (std::int32_t)nextI();
            cd.pred0 = (std::int32_t)nextI();
            cd.drl = (std::int32_t)nextI();
            cd.lumaDist = (std::uint64_t)nextI();
            r.cands.push_back(cd);
        }
        r.chosen = (std::uint32_t)nextI();
        for (std::uint32_t c = 0; c < r.numCands; ++c) r.costs.push_back((std::uint64_t)nextI());
        REQUIRE(i == tok.size());
        out.push_back(r);
    }
    return out;
}

}  // namespace

// The compiled-SVT G2 dtrace2 rows (expected_rdo.txt, appended after the P2-10
// dtrace rows) pin the four leaf decisions of the artifact-B cell: per leaf
// the candidate descriptors + luma distortions + ME triple + neighbour-derived
// contexts are the port driver's fixture inputs; the fast costs and chosen
// index are the compiled-SVT svt_aom_inter_fast_cost over those contexts.
TEST_CASE("P2-11 grid driver vs dtrace2 rows: 4 leaves, neighbour contexts, compiled-SVT costs") {
    const std::vector<Dtrace2Row> rows = loadDtrace2Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace2 rows in expected_rdo.txt, got " << rows.size());

    const ArtifactFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeInput(fx), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);
    {
        const pipeline::mdc::MdSubPelCtrls obs = pipeline::lastInterDecisionSubpelCtrls();
        const pipeline::mdc::MdSubPelCtrls exp = pipeline::deriveInterDecisionSubpelCtrls(1);
        CHECK(obs.enabled == exp.enabled);
        CHECK((int)obs.subpel_search_type == (int)exp.subpel_search_type);
        CHECK((int)obs.max_precision == (int)exp.max_precision);
        CHECK((int)obs.subpel_search_method == (int)exp.subpel_search_method);
        CHECK(obs.subpel_iters_per_step == exp.subpel_iters_per_step);
        CHECK(obs.pred_variance_th == exp.pred_variance_th);
        CHECK(obs.abs_th_mult == exp.abs_th_mult);
        CHECK(obs.round_dev_th == exp.round_dev_th);
        CHECK(obs.skip_diag_refinement == exp.skip_diag_refinement);
        CHECK(obs.min_blk_sz == exp.min_blk_sz);
        CHECK(obs.mvp_th == exp.mvp_th);
        CHECK(obs.hp_mv_th == exp.hp_mv_th);
        CHECK(obs.bias_fp == exp.bias_fp);
    }

    const int wantMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    const int wantDrl[4] = {0, 0, 0, 1};
    for (std::uint32_t li = 0; li < 4; ++li) {
        const Dtrace2Row& r = rows[li];
        const auto& l = gd.leaves[li];
        const auto& t = l.trace;
        CHECK_MESSAGE(r.leaf == (int)li, "row order leaf " << li);
        CHECK_MESSAGE(r.lambda == kP2FullLambda, "leaf " << li << " lambda");
        CHECK_MESSAGE(l.leafIndex == li, "leaf index");
        CHECK_MESSAGE(l.x == (int)(li % 2) * 32, "leaf x " << li);
        CHECK_MESSAGE(l.y == (int)(li / 2) * 32, "leaf y " << li);
        CHECK_MESSAGE(t.numCands == r.numCands, "leaf " << li << " numCands got " << t.numCands << " want "
                                                                   << r.numCands);
        CHECK_MESSAGE(t.meMv == r.meMv, "leaf " << li << " meMv got " << t.meMv << " want " << r.meMv);
        CHECK_MESSAGE(t.meFpMv == r.meFpMv, "leaf " << li << " meFpMv got " << t.meFpMv << " want " << r.meFpMv);
        CHECK_MESSAGE(t.meSad == r.meSad, "leaf " << li << " meSad got " << t.meSad << " want " << r.meSad);

        // The neighbour-derived contexts (driver-derived, echoed in the row).
        CHECK_MESSAGE(l.modeCtx == r.modeCtx, "leaf " << li << " modeCtx got " << (int)l.modeCtx << " want "
                                                               << (int)r.modeCtx);
        CHECK_MESSAGE(l.refMvCount == r.refMvCount,
                      "leaf " << li << " refMvCount got " << (int)l.refMvCount << " want " << (int)r.refMvCount);
        for (int k = 0; k < 4; ++k) {
            CHECK_MESSAGE(l.refMvWeight[k] == r.refMvWeight[k],
                          "leaf " << li << " stack weight " << k << " got " << l.refMvWeight[k] << " want "
                                  << r.refMvWeight[k]);
        }
        for (int k = 0; k < 8; ++k) {
            CHECK_MESSAGE(l.neighborsRefCounts[k] == r.neighborsRefCounts[k],
                          "leaf " << li << " ref count " << k << " got " << (int)l.neighborsRefCounts[k]
                                  << " want " << (int)r.neighborsRefCounts[k]);
        }

        for (std::uint32_t c = 0; c < r.numCands && c < t.numCands; ++c) {
            const auto& ac = t.cands[c];
            const auto& ec = r.cands[c];
            CHECK_MESSAGE(ac.mode == ec.mode, "leaf " << li << " cand " << c << " mode");
            CHECK_MESSAGE(ac.refFrame[0] == ec.rf0, "leaf " << li << " cand " << c << " rf0");
            CHECK_MESSAGE(ac.refFrame[1] == ec.rf1, "leaf " << li << " cand " << c << " rf1");
            CHECK_MESSAGE(ac.mv[0] == ec.mv0, "leaf " << li << " cand " << c << " mv0 got " << ac.mv[0]
                                                            << " want " << ec.mv0);
            CHECK_MESSAGE(ac.predMv[0] == ec.pred0, "leaf " << li << " cand " << c << " pred0 got "
                                                                   << ac.predMv[0] << " want " << ec.pred0);
            CHECK_MESSAGE((int)ac.drlIndex == ec.drl, "leaf " << li << " cand " << c << " drl");
            CHECK_MESSAGE(ac.lumaFastDist == ec.lumaDist, "leaf " << li << " cand " << c << " lumaDist");
            CHECK_MESSAGE(ac.fastCost == r.costs[c], "leaf " << li << " cand " << c << " cost got "
                                                                    << ac.fastCost << " want " << r.costs[c]);
        }
        CHECK_MESSAGE(t.chosenIndex == r.chosen, "leaf " << li << " chosen got " << t.chosenIndex << " want "
                                                               << r.chosen);
        CHECK_MESSAGE(t.chosenCost == t.cands[t.chosenIndex].fullCost, "leaf " << li << " chosen full cost");
        DT9_CHECK((int)(1 + li), "B", (int)li, t);

        // The ClBlk mirrors the chosen candidate.
        REQUIRE(r.chosen < r.numCands);
        const auto& wc = r.cands[r.chosen];
        CHECK((int)l.blk.block_mi.mode == wc.mode);
        CHECK((int)l.blk.block_mi.mode == wantMode[li]);
        CHECK(l.blk.block_mi.ref_frame[0] == 1);
        CHECK(l.blk.block_mi.ref_frame[1] == -1);
        const int wantMvx = (std::int16_t)(wc.mv0 & 0xFFFF);
        const int wantMvy = (std::int16_t)((wc.mv0 >> 16) & 0xFFFF);
        const int gotMvx = (std::int16_t)l.blk.block_mi.mv[0][0];
        const int gotMvy = (std::int16_t)l.blk.block_mi.mv[0][1];
        CHECK(gotMvx == wantMvx);
        CHECK(gotMvy == wantMvy);
        CHECK(l.blk.predmv[0].as_int == (std::uint32_t)wc.pred0);
        CHECK((int)l.blk.drl_index == wc.drl);
        CHECK((int)l.blk.drl_index == wantDrl[li]);
        CHECK(l.blk.inter_mode_ctx == r.modeCtx);

        // DRL contexts: only a NEWMV whose ref_mv_count > idx + 1 writes a DRL
        // symbol. Leaf 2 (count 1) has none; leaf 3 (count 2, drl 1) has
        // drl_ctx[0] = av1_drl_ctx(stack, 0) = 0 (both weights >= 640).
        if (li == 3) {
            CHECK(l.drlCtx[0] == 0);
            CHECK(l.drlCtx[1] == -1);
        } else {
            CHECK(l.drlCtx[0] == -1);
            CHECK(l.drlCtx[1] == -1);
        }
        CHECK(l.drlCtxNear[0] == -1);
        CHECK(l.drlCtxNear[1] == -1);
    }
}

// The explicit replay: the echoed row context -> the same fast costs + chosen.
TEST_CASE("P2-11 grid trace replay reproduces the compiled-SVT costs from the echoed contexts") {
    const std::vector<Dtrace2Row> rows = loadDtrace2Rows();
    REQUIRE(rows.size() == 4);
    for (const Dtrace2Row& r : rows) {
        pipeline::InterTraceInput ti{};
        ti.fullLambda = r.lambda;
        ti.numCands = r.numCands;
        REQUIRE(r.numCands <= pipeline::kInterDecisionMaxTraceCands);
        for (std::uint32_t c = 0; c < r.numCands; ++c) {
            ti.cands[c].mode = r.cands[c].mode;
            ti.cands[c].refFrame[0] = r.cands[c].rf0;
            ti.cands[c].refFrame[1] = r.cands[c].rf1;
            ti.cands[c].mv[0] = r.cands[c].mv0;
            ti.cands[c].mv[1] = 0;
            ti.cands[c].predMv[0] = r.cands[c].pred0;
            ti.cands[c].predMv[1] = 0;
            ti.cands[c].drlIndex = (std::uint8_t)r.cands[c].drl;
            ti.cands[c].lumaFastDist = r.cands[c].lumaDist;
        }
        pipeline::InterGridTraceContext ctx{};
        ctx.modeCtx = r.modeCtx;
        ctx.refMvCount = r.refMvCount;
        for (int k = 0; k < 4; ++k) ctx.refMvWeight[k] = r.refMvWeight[k];
        for (int k = 0; k < 8; ++k) ctx.neighborsRefCounts[k] = r.neighborsRefCounts[k];
        pipeline::InterDecisionTrace tr{};
        pipeline::runInterGridTrace(ti, ctx, &tr);
        CHECK_MESSAGE(tr.numCands == r.numCands, "leaf " << r.leaf);
        for (std::uint32_t c = 0; c < r.numCands; ++c) {
            CHECK_MESSAGE(tr.cands[c].fastCost == r.costs[c],
                          "leaf " << r.leaf << " cand " << c << " got " << tr.cands[c].fastCost << " want "
                                  << r.costs[c]);
        }
        CHECK_MESSAGE(tr.chosenIndex == r.chosen, "leaf " << r.leaf << " chosen got " << tr.chosenIndex
                                                                << " want " << r.chosen);
    }
}

// P2-11b emission equivalence (lumaB == 32 searched walk vs the forced a4c
// walk): a searched grid plan holding the forced leaf values (LAST /
// NEARESTMV / MV=(0,0) / predmv 0 / drl 0) must emit the SAME tile bytes,
// coeffs, eobs and recon as the forced walk - i.e. the searched mode-block
// path derives the same partition / mode_ctx 0,51,51,85 / single-ref 1,2,2,2
// contexts as the gate-pinned forced walk. A plan with a NEWMV leaf (mv 8,
// drl 0) and the artifact-B NEWMV/drl-1 plan add symbols: the tile differs
// while the stub-predicted residual chains stay identical.
namespace {

// MV-independent prediction stub: copy the reference planes at the leaf
// origin (EIGHTAP_REGULAR / SIMPLE_TRANSLATION at MV=0; the searched plans
// below only need their symbol blocks to differ).
void copyPredStub32(const pipeline::cl::ClEdCtx& ed, const pipeline::cl::InterPredictionArgs& a,
                    pipeline::NeighborArrayUnit*, pipeline::NeighborArrayUnit*,
                    pipeline::NeighborArrayUnit*, std::uint8_t* ry, std::uint32_t rys,
                    std::uint8_t* ru, std::uint32_t rus, std::uint8_t* rv, std::uint32_t rvs) {
    (void)ed;
    const int px = (int)a.blk_org_x, py = (int)a.blk_org_y;
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c)
            ry[(std::size_t)(py + r) * rys + px + c] =
                a.ref_pic_l0[(std::size_t)(py + r) * a.ref_l0_stride + px + c];
    const int ux = px >> 1, uy = py >> 1;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            ru[(std::size_t)(uy + r) * rus + ux + c] =
                a.ref_pic_u[(std::size_t)(uy + r) * a.ref_u_stride + ux + c];
            rv[(std::size_t)(uy + r) * rvs + ux + c] =
                a.ref_pic_v[(std::size_t)(uy + r) * a.ref_v_stride + ux + c];
        }
}

struct Emit2x2Out {
    std::vector<unsigned char> tile;
    std::uint32_t size{0};
    std::int32_t cY[4096]{};
    std::int32_t cU[1024]{};
    std::int32_t cV[1024]{};
    std::uint16_t eY[4]{};
    std::uint16_t eU[4]{};
    std::uint16_t eV[4]{};
};

pipeline::cl::ClBlk forcedLeafBlk() {
    pipeline::cl::ClBlk b{};
    b.block_mi.mode = l16_rdo::NEARESTMV;
    b.block_mi.ref_frame[0] = 1;
    b.block_mi.ref_frame[1] = -1;
    b.block_mi.mv[0][0] = 0;
    b.block_mi.mv[0][1] = 0;
    b.block_mi.interp_filters = 0;
    b.block_mi.motion_mode = 0;
    b.predmv[0].x = 0;
    b.predmv[0].y = 0;
    b.drl_index = 0;
    b.qindex = (std::uint8_t)kCellQindex;
    return b;
}

}  // namespace

TEST_CASE("P2-11 searched 2x2 emission: forced-equivalent plan == forced tile; NEWMV/DRL plan differs") {
    const ArtifactFixture fx;  // frame 0 = c32 keyframe recon, frame 1 = shifted source
    REQUIRE(fx.ok);

    Emit2x2Out forced, equiv, newMv, artifactPlan;
    auto runOne = [&](Emit2x2Out& out, const pipeline::cl::ClBlk* grid) {
        out.tile.assign(32768, 0);
        entropy::AomWriter w{};
        w.ec.buf = out.tile.data();
        entropy::EcFrameContext fc;
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        pixels::Plane rY{64, 64, 8}, rU{32, 32, 8}, rV{32, 32, 8};
        pipeline::encodeFrameInterQ(fx.s1Y, fx.s1U, fx.s1V, fx.f0Y, fx.f0U, fx.f0V, rY, rU, rV,
                                    out.cY, out.cU, out.cV, out.eY, out.eU, out.eV, kCellQindex, &w,
                                    &fc, &naY, &naU, &naV, &copyPredStub32, 32, nullptr, grid, 1);
        out.size = w.pos;
    };
    runOne(forced, nullptr);
    REQUIRE(forced.size > 0);

    pipeline::cl::ClBlk equivGrid[4];
    for (int i = 0; i < 4; ++i) equivGrid[i] = forcedLeafBlk();
    runOne(equiv, equivGrid);
    REQUIRE(equiv.size == forced.size);
    CHECK(std::memcmp(equiv.tile.data(), forced.tile.data(), forced.size) == 0);
    CHECK(std::memcmp(equiv.cY, forced.cY, sizeof(forced.cY)) == 0);
    CHECK(std::memcmp(equiv.cU, forced.cU, sizeof(forced.cU)) == 0);
    CHECK(std::memcmp(equiv.cV, forced.cV, sizeof(forced.cV)) == 0);
    for (int i = 0; i < 4; ++i) {
        CHECK(equiv.eY[i] == forced.eY[i]);
        CHECK(equiv.eU[i] == forced.eU[i]);
        CHECK(equiv.eV[i] == forced.eV[i]);
    }

    // Leaf 0 NEWMV (mv 8,0; pred 0; drl 0): the symbol block grows (newmv=0 +
    // the MV joint/class symbols), the stub prediction keeps the residual
    // chains identical.
    pipeline::cl::ClBlk newGrid[4];
    for (int i = 0; i < 4; ++i) newGrid[i] = forcedLeafBlk();
    newGrid[0].block_mi.mode = l16_rdo::NEWMV;
    newGrid[0].block_mi.mv[0][0] = 8;
    runOne(newMv, newGrid);
    REQUIRE(newMv.size > 0);
    {
        const std::size_t n = std::min(newMv.size, forced.size);
        CHECK(std::memcmp(newMv.tile.data(), forced.tile.data(), n) != 0);
        std::size_t first = 0;
        while (first < n && newMv.tile[first] == forced.tile[first]) ++first;
        CHECK(first < 8);
        CHECK(std::memcmp(newMv.cY, forced.cY, sizeof(forced.cY)) == 0);
        CHECK(std::memcmp(newMv.cU, forced.cU, sizeof(forced.cU)) == 0);
        CHECK(std::memcmp(newMv.cV, forced.cV, sizeof(forced.cV)) == 0);
    }

    // The artifact-B plan (dtrace2 rows): TL NEWMV (0,-36); TR NEARESTMV
    // (0,-36); BL NEWMV (-18,-32) pred (0,-36); BR NEWMV (-26,-32) pred
    // (-18,-32) drl 1. Different symbol block (DRL symbol at BR) -> differs.
    {
        pipeline::cl::ClBlk plan[4];
        for (int i = 0; i < 4; ++i) plan[i] = forcedLeafBlk();
        plan[0].block_mi.mode = l16_rdo::NEWMV;
        plan[0].block_mi.mv[0][0] = 0;
        plan[0].block_mi.mv[0][1] = -36;
        plan[1].block_mi.mv[0][0] = 0;
        plan[1].block_mi.mv[0][1] = -36;
        plan[2].block_mi.mode = l16_rdo::NEWMV;
        plan[2].block_mi.mv[0][0] = -18;
        plan[2].block_mi.mv[0][1] = -32;
        plan[2].predmv[0].x = 0;
        plan[2].predmv[0].y = -36;
        plan[3].block_mi.mode = l16_rdo::NEWMV;
        plan[3].block_mi.mv[0][0] = -26;
        plan[3].block_mi.mv[0][1] = -32;
        plan[3].predmv[0].x = -18;
        plan[3].predmv[0].y = -32;
        plan[3].drl_index = 1;
        runOne(artifactPlan, plan);
        REQUIRE(artifactPlan.size > 0);
        const std::size_t n = std::min(artifactPlan.size, forced.size);
        CHECK(std::memcmp(artifactPlan.tile.data(), forced.tile.data(), n) != 0);
    }
}
