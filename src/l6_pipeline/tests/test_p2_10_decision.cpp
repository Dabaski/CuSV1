// P2-10a: the searched single-ref inter decision driver.
//
// Oracles:
// 1. dtrace G2 rows (tools/golden_gen/expected_rdo.txt Section 14), produced
//    by the COMPILED SVT svt_aom_inter_fast_cost over the default frame-1
//    (primary_ref NONE) CDF tables: for each candidate in injection order the
//    fixture echoes the descriptor + luma fast distortion; the generator
//    computes the fast cost and the strict-< first-min chosen index. Case 0
//    is the artifact-A cell; the port's full driver (ME -> AMVP -> injection ->
//    mdStage0 with the real l17 prediction wall + l16 fast cost) must
//    reproduce the row's candidates, MVs, luma distortions, costs and chosen
//    index exactly. Cases 1.. replay explicit candidate+distortion fixtures
//    through runInterDecisionTrace (the same fast cost + chooser code).
// 2. The chooser semantics (strict-< first-min, tie keeps the earlier
//    candidate, MAX_MODE_COST never beats a real cost) and the fastLoopCore
//    kMaxModeCost sentinel arms (md_core.cpp:2068/:2078 =
//    product_coding_loop.c:1262/:1271) are pinned by direct cases.
//
// Fixture (the artifact-A cell): frame 0 = the CS4 S=32 keyframe walk
// (encodeFrameChromaQ lumaB 64, qindex 100); its recon is the reference.
// Frame 1 source = CS4 shifted down by 4 luma rows / 2 chroma rows so the ME
// finds a non-zero MV and NEWMV beats the zero-MV candidates on the fast cost.
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Include order: pipeline.h pulls intra.h before its rdlite.h -> rate_est.h
// macros (INTRA_MODES rewrites intra.h's UV_INTRA_MODES), so it parses first.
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

// The full_lambda_md[0] fixture for the q100 P2 cell: the reference
// av1_lambda_assign_md derivation (md_process.c:730-:765 /
// rc_process.c:364-:464) at qindex 100, inter frame, LF_UPDATE, temporal
// layer 1, hierarchical_levels 3, no rtc / stats modulation / delta-q, unit
// lambda weight/scale:
//   q = dc_qlookup_QTX[100] = 93;
//   rdmult = (int64)((3.2 + 0.0015 * 93) * 93 * 93) = 28883;
//   update_lambda: INTNL_ARF factor 150 -> (28883 * 150) >> 7 = 33847.
// NOTE: the landed pipeline::av1LambdaAssignMd / computeRdMult pair passes
// bit_depth 0/1 while l15_rc::dcQuantQtx expects kEbEightBit = 8, so its
// computeRdMultBasedOnQindex returns the floor 3 for every qindex (q = -1).
// That pre-existing defect (P2-6 lineage, outside P2-10) is reported to the
// lead; P2-10 threads the reference-derived lambda as a fixture input instead
// of baking the floor value into the golden.
constexpr std::uint32_t kP2FullLambda = 33847;
std::uint32_t p2FullLambda() { return kP2FullLambda; }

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

// Edge-replicate a reconstructed reference plane into its 8-px padding (the
// decoder's frame-edge extension): the artifact-A cell's NEWMV reaches 4 luma
// rows / 2 chroma rows above the frame and the l17 predictor reads those rows
// from the reference padding (the P2 decision contract: refY/refU/refV are
// border-extended planes).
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
// Frame-0 CS4 keyframe walk -> recon (the artifact's reference frame).
struct ArtifactFixture {
    pixels::Plane f0Y{64, 64, 8}, f0U{32, 32, 8}, f0V{32, 32, 8};  // recon
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};  // frame-1 source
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

        // The reference planes are border-extended (rows -4..-1 are read by
        // the searched NEWMV); the ME fixture replicates the visible block
        // into its own 16-px pad, so only the l17 prediction reads these.
        extendBorders8(f0Y);
        extendBorders8(f0U);
        extendBorders8(f0V);

        // Frame-1 source: CS4 shifted DOWN by 4 luma rows / 2 chroma rows,
        // edge clamped at row 0. The vertical shift crosses the CS4 ramp/zero
        // boundary (rows 31/32): the zero-MV prediction gets a large-variance
        // residual while the shifted match is near-exact, so the ME finds the
        // non-zero MV and NEWMV beats the zero-MV candidates on the fast cost.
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

pipeline::InterDecisionInput makeInput(const ArtifactFixture& fx, std::uint32_t lambda,
                                       std::uint16_t distToCostTh = 0xFFFF) {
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
    in.fullLambda = lambda;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = distToCostTh;
    return in;
}

// --- dtrace row parsing / formatting -------------------------------------
struct DtraceRow {
    int caseIdx = 0;
    std::uint32_t lambda = 0;
    std::uint32_t numCands = 0;
    std::int32_t meMv = 0;
    std::int32_t meFpMv = 0;
    std::uint32_t meSad = 0;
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

std::vector<std::vector<std::string>> loadTokens(const char* relPath) {
    const std::string path = std::string(REPO_ROOT) + "/" + relPath;
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<std::vector<std::string>> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        rows.push_back(tok);
    }
    return rows;
}

std::vector<DtraceRow> loadDtraceRows() {
    const auto rows = loadTokens("tools/golden_gen/expected_rdo.txt");
    std::vector<DtraceRow> out;
    for (const auto& tok : rows) {
        if (tok.empty() || tok[0] != "dtrace") continue;
        DtraceRow r{};
        std::size_t i = 1;
        auto nextI = [&]() -> long long { REQUIRE(i < tok.size()); return std::strtoll(tok[i++].c_str(), nullptr, 10); };
        r.caseIdx = (int)nextI();
        r.lambda = (std::uint32_t)nextI();
        r.numCands = (std::uint32_t)nextI();
        r.meMv = (std::int32_t)nextI();
        r.meFpMv = (std::int32_t)nextI();
        r.meSad = (std::uint32_t)nextI();
        REQUIRE(r.numCands <= 8);
        for (std::uint32_t c = 0; c < r.numCands; ++c) {
            DtraceRow::Cand cd{};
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

// --- direct fastLoopCore harness (sentinel arms) --------------------------
struct SentinelHarness {
    pipeline::mdc::FlCtx fl{};
    pipeline::mdc::MdCand cand{};
    pipeline::mdc::MdCandBf bf{};
    std::vector<std::uint8_t> pred;
    std::vector<std::uint8_t> src;
    std::uint64_t fastCost = 0;
    int fastCostCalls = 0;

    static void predCb(pipeline::mdc::FlCtx&, pipeline::mdc::MdCandBf& b) {
        std::memset(b.pred.buf, 0, (std::size_t)64 * 64);
    }
    static std::uint64_t fastCostCb(pipeline::mdc::FlCtx& f, pipeline::mdc::MdCandBf&, std::uint64_t,
                                    std::uint64_t) {
        SentinelHarness* h = static_cast<SentinelHarness*>(f.driverCtx);
        ++h->fastCostCalls;
        return 42;
    }

    SentinelHarness() {
        pred.assign(64 * 64, 0);
        src.assign(64 * 64, 0);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) src[(std::size_t)r * 64 + c] = (std::uint8_t)((r * 17 + c * 29 + 3) & 255);
        std::memset(&cand, 0, sizeof(cand));
        cand.mode = l16_rdo::NEARESTMV;
        cand.ref_frame[0] = 1;
        cand.ref_frame[1] = -1;
        cand.cand_class = 0;
        cand.interp_filters = 0;
        bf = pipeline::mdc::MdCandBf{};
        bf.cand = &cand;
        bf.pred.buf = pred.data();
        bf.pred.stride = 64;
        bf.pred.width = 64;
        bf.pred.height = 64;
        bf.fast_cost = &fastCost;
        bf.full_cost = &fastCost;
        fl = pipeline::mdc::FlCtx{};
        fl.geom.bsize = entropy::BLOCK_64X64;
        fl.geom.bwidth = 64;
        fl.geom.bheight = 64;
        fl.geom.bwidth_uv = 32;
        fl.geom.bheight_uv = 32;
        fl.geom.sq_size = 64;
        fl.hbd_md = 0;
        fl.pd_pass = 1;
        fl.full_lambda_md[0] = 1;
        fl.full_lambda_md[1] = 0;
        fl.mds0_use_hadamard_blk = 0;
        fl.predTable[1] = &predCb;
        fl.fastCostTable[1] = &fastCostCb;
        fl.driverCtx = this;
        fl.md_me_dist = (std::uint32_t)~0;
        fl.md_pme_dist = (std::uint32_t)~0;
        fl.pruning_method_th = 0;
        fl.dist_to_cost_th = 0xFFFF;
        fl.mds0_best_cost = (std::uint64_t)~0;
        for (int i = 0; i < 5; ++i) {
            fl.per_class_dist_to_cost_th[i] = 0xFFFF;
            fl.mds0_best_cost_per_class[i] = (std::uint64_t)~0;
        }
    }

    void run() {
        pipeline::mdc::PicBuf input{};
        input.buf = src.data();
        input.stride = 64;
        input.width = 64;
        input.height = 64;
        pipeline::mdc::fastLoopCore(&bf, &fl, input, 0);
    }
};

}  // namespace

TEST_CASE("P2-10 chooseBestInterCandidate: strict-< first-min, sentinel never beats a real cost") {
    using pipeline::chooseBestInterCandidate;
    const std::uint64_t kMax = (std::uint64_t)~0;
    const std::uint64_t kSent = pipeline::mdc::kMaxModeCost;

    CHECK(chooseBestInterCandidate(nullptr, 0) == 0);
    {
        const std::uint64_t c1[1] = {123};
        CHECK(chooseBestInterCandidate(c1, 1) == 0);
    }
    {
        const std::uint64_t c[2] = {5, 5};  // tie -> earlier
        CHECK(chooseBestInterCandidate(c, 2) == 0);
    }
    {
        const std::uint64_t c[2] = {3, 5};
        CHECK(chooseBestInterCandidate(c, 2) == 0);
    }
    {
        const std::uint64_t c[2] = {5, 3};
        CHECK(chooseBestInterCandidate(c, 2) == 1);
    }
    {
        const std::uint64_t c[3] = {7, 7, 7};
        CHECK(chooseBestInterCandidate(c, 3) == 0);
    }
    {
        const std::uint64_t c[3] = {9, 4, 4};
        CHECK(chooseBestInterCandidate(c, 3) == 1);
    }
    {
        const std::uint64_t c[2] = {kMax, kMax};  // all-sentinel -> index 0
        CHECK(chooseBestInterCandidate(c, 2) == 0);
    }
    {
        const std::uint64_t c[2] = {kSent, 100};  // a real cost beats MAX_MODE_COST
        CHECK(chooseBestInterCandidate(c, 2) == 1);
    }
    {
        const std::uint64_t c[2] = {100, kSent};
        CHECK(chooseBestInterCandidate(c, 2) == 0);
    }
    {
        const std::uint64_t c[2] = {kSent, kSent};
        CHECK(chooseBestInterCandidate(c, 2) == 0);
    }
}

TEST_CASE("P2-10 fastLoopCore MAX_MODE_COST sentinel arms (md_core.cpp:2068/:2078)") {
    // Arm A (pruning_method_th arm, md_core.cpp:2068 = product_coding_loop.c:1262).
    {
        SentinelHarness h;
        h.fl.pruning_method_th = 1;  // md_me_dist / area = 2 > 1
        h.fl.md_me_dist = 2 * 64 * 64;
        h.fl.md_pme_dist = (std::uint32_t)~0;
        h.fl.mds0_best_cost_per_class[0] = 1;  // non-sentinel best
        h.fl.per_class_dist_to_cost_th[0] = 0;
        h.run();
        CHECK(h.fastCostCalls == 0);                     // pruned before the fast cost
        CHECK(h.bf.fast_cost != nullptr);
        CHECK(*h.bf.fast_cost == pipeline::mdc::kMaxModeCost);
    }
    // Arm B (dist_to_cost_th arm, md_core.cpp:2078 = product_coding_loop.c:1271).
    {
        SentinelHarness h;
        h.fl.pruning_method_th = 1;
        h.fl.md_me_dist = 64 * 64;  // ratio 1, not > pruning_method_th -> else arm
        h.fl.dist_to_cost_th = 0;  // any distortion above best prunes
        h.fl.mds0_best_cost = 1;
        h.run();
        CHECK(h.fastCostCalls == 0);
        CHECK(*h.bf.fast_cost == pipeline::mdc::kMaxModeCost);
    }
    // Control: pruning disabled -> the fast-cost callback runs.
    {
        SentinelHarness h;
        h.run();
        CHECK(h.fastCostCalls == 1);
        CHECK(*h.bf.fast_cost == 42);
    }
}

TEST_CASE("P2-10 driver vs dtrace rows: artifact cell + trace fixtures") {
    const std::vector<DtraceRow> rows = loadDtraceRows();
    REQUIRE_MESSAGE(rows.size() >= 6, "no dtrace rows in expected_rdo.txt (Section 14)");

    const ArtifactFixture fx;
    REQUIRE(fx.ok);
    const std::uint32_t lambda = p2FullLambda();

    int checked = 0;
    for (const DtraceRow& r : rows) {
        ++checked;
        CHECK_MESSAGE(r.caseIdx >= 0, "row " << checked);
        if (r.caseIdx == 0) {
            // --- the full driver on the artifact-A cell ---
            const pipeline::InterDecisionInput in = makeInput(fx, r.lambda);
            pipeline::cl::ClBlk blk{};
            pipeline::InterDecisionTrace tr{};
            const std::uint32_t chosen = pipeline::decideInterBlock64(in, &blk, &tr);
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
            CHECK_MESSAGE(r.lambda == lambda, "row lambda mismatch got " << r.lambda << " want " << lambda);
            CHECK_MESSAGE(tr.numCands == r.numCands, "numCands got " << tr.numCands << " want " << r.numCands);
            CHECK_MESSAGE(tr.meMv == r.meMv, "meMv got " << tr.meMv << " want " << r.meMv);
            CHECK_MESSAGE(tr.meFpMv == r.meFpMv, "meFpMv got " << tr.meFpMv << " want " << r.meFpMv);
            CHECK_MESSAGE(tr.meSad == r.meSad, "meSad got " << tr.meSad << " want " << r.meSad);
            for (std::uint32_t c = 0; c < r.numCands && c < tr.numCands; ++c) {
                const auto& ac = tr.cands[c];
                const auto& ec = r.cands[c];
                CHECK_MESSAGE(ac.mode == ec.mode, "cand " << c << " mode got " << ac.mode << " want " << ec.mode);
                CHECK_MESSAGE(ac.refFrame[0] == ec.rf0, "cand " << c << " rf0");
                CHECK_MESSAGE(ac.refFrame[1] == ec.rf1, "cand " << c << " rf1");
                CHECK_MESSAGE(ac.mv[0] == ec.mv0, "cand " << c << " mv0 got " << ac.mv[0] << " want " << ec.mv0);
                CHECK_MESSAGE(ac.predMv[0] == ec.pred0,
                              "cand " << c << " pred0 got " << ac.predMv[0] << " want " << ec.pred0);
                CHECK_MESSAGE((int)ac.drlIndex == ec.drl, "cand " << c << " drl");
                CHECK_MESSAGE(ac.lumaFastDist == ec.lumaDist,
                              "cand " << c << " lumaDist got " << ac.lumaFastDist << " want " << ec.lumaDist);
                CHECK_MESSAGE(ac.fastCost == r.costs[c],
                              "cand " << c << " cost got " << ac.fastCost << " want " << r.costs[c]);
            }
            CHECK_MESSAGE(chosen == r.chosen, "chosen got " << chosen << " want " << r.chosen);
            CHECK_MESSAGE(tr.chosenIndex == r.chosen, "trace chosen got " << tr.chosenIndex << " want " << r.chosen);
            CHECK_MESSAGE(tr.chosenCost == tr.cands[tr.chosenIndex].fullCost, "chosen full cost");
            DT9_CHECK(0, "A", 0, tr);

            // The selected ClBlk mirrors the chosen candidate.
            REQUIRE(chosen < r.numCands);
            const auto& wc = tr.cands[chosen];
            CHECK((int)blk.block_mi.mode == wc.mode);
            CHECK(blk.block_mi.ref_frame[0] == wc.refFrame[0]);
            CHECK(blk.block_mi.ref_frame[1] == wc.refFrame[1]);
            CHECK(blk.predmv[0].as_int == (std::uint32_t)wc.predMv[0]);
            CHECK((int)blk.drl_index == (int)wc.drlIndex);
            CHECK(blk.overlappable_neighbors == 0);
            CHECK((int)blk.block_mi.mv[0][0] == (std::int16_t)(wc.mv[0] & 0xFFFF));
            CHECK((int)blk.block_mi.mv[0][1] == (std::int16_t)((wc.mv[0] >> 16) & 0xFFFF));

            // Cross-check: the explicit trace replay over the same echoed
            // candidate+distortion fixture reproduces costs and chosen.
            pipeline::InterTraceInput ti{};
            ti.fullLambda = r.lambda;
            ti.numCands = r.numCands;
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
            pipeline::InterDecisionTrace tr2{};
            pipeline::runInterDecisionTrace(ti, &tr2);
            CHECK(tr2.numCands == r.numCands);
            for (std::uint32_t c = 0; c < r.numCands; ++c) {
                CHECK_MESSAGE(tr2.cands[c].fastCost == r.costs[c], "replay cand " << c << " cost");
            }
            CHECK_MESSAGE(tr2.chosenIndex == r.chosen, "replay chosen");
        } else {
            // --- explicit trace fixture replay ---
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
            pipeline::InterDecisionTrace tr{};
            pipeline::runInterDecisionTrace(ti, &tr);
            CHECK_MESSAGE(tr.numCands == r.numCands, "case " << r.caseIdx);
            for (std::uint32_t c = 0; c < r.numCands; ++c) {
                CHECK_MESSAGE(tr.cands[c].fastCost == r.costs[c],
                              "case " << r.caseIdx << " cand " << c << " cost got " << tr.cands[c].fastCost
                                      << " want " << r.costs[c]);
            }
            CHECK_MESSAGE(tr.chosenIndex == r.chosen,
                          "case " << r.caseIdx << " chosen got " << tr.chosenIndex << " want " << r.chosen);
            CHECK_MESSAGE(tr.chosenCost == r.costs[r.chosen], "case " << r.caseIdx << " chosen cost");
        }
    }
    CHECK(checked >= 6);
}
