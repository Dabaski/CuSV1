// P2-13a: the OBMC motion-mode decision wiring (artifact D cell).
//
// The 2x2 searched grid runs with enableObmc = 1 on a two-zone vertical
// fixture (rows 0..35 shifted down 4, rows 36..63 shifted down 8; chroma rows
// 0..17 / 18..31 shifted down 2 / 4). That makes the BL/BR leaves straddle the
// zone boundary: the top overlap matches the TL leaf's (0,-36) MV while the
// rest matches a diagonal (~(8,-8)) MV, so the real P2-8 OBMC refinement
// (svt_aom_obmc_motion_refinement -> single_motion_search -> obmc full-pixel +
// upsampled subpel tree) finds better MVs and the OBMC candidate wins.
//
// expected_rdo.txt carries four dtrace3 rows (appended after the dtrace2 rows):
// the candidate descriptors (mode, refs, mv, predmv, drl, motion_mode,
// num_proj_ref, luma distortion), the ME triple and the neighbour-derived
// contexts are the port driver's measured fixture inputs; the fast costs and
// chosen index are the COMPILED-SVT svt_aom_inter_fast_cost over the echoed
// context with frm_hdr.is_motion_mode_switchable = 1. The replay test below
// pins the driver against those compiled-SVT numbers.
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

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

constexpr std::uint32_t kCellQindex = 100;
constexpr std::uint32_t kP2FullLambda = 33847;  // dtrace fixture lambda
constexpr int kFixturesPad = 16;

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

void extendBorders16(pixels::Plane& p) {
    const int w = p.width(), h = p.height();
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= kFixturesPad; ++k) {
            p.at(-k, y) = p.at(0, y);
            p.at(w - 1 + k, y) = p.at(w - 1, y);
        }
    for (int x = -kFixturesPad; x < w + kFixturesPad; ++x) {
        const int cx = x < 0 ? 0 : (x >= w ? w - 1 : x);
        for (int k = 1; k <= kFixturesPad; ++k) {
            p.at(x, -k) = p.at(cx, 0);
            p.at(x, h - 1 + k) = p.at(cx, h - 1);
        }
    }
}

// Frame 0 = the CS4 S=32 keyframe walk (the same frame 0 as artifacts A/B/D),
// with a 16-px edge-replicated border: the OBMC artifact's BR leaf reaches
// 7.75 px right of the block edge, so its 8-tap filter needs more than the
// 8-px P2-10/P2-11 padding (the decoder reference carries the full UMV
// border; the 8-px padding gave the driver out-of-bounds reads and changed the
// decisions).
struct ObmcFixture {
    pixels::Plane f0Y{64, 64, kFixturesPad}, f0U{32, 32, kFixturesPad}, f0V{32, 32, kFixturesPad};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    ObmcFixture() {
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
        extendBorders16(f0Y);
        extendBorders16(f0U);
        extendBorders16(f0V);
        // Two-zone vertical shift: rows 0..35 down 4, rows 36..63 down 8.
        for (int yy = 0; yy < 64; ++yy) {
            int sy = yy - ((yy < 36) ? 4 : 8);
            if (sy < 0) sy = 0;
            for (int xx = 0; xx < 64; ++xx) s1Y.at(xx, yy) = srcY.at(xx, sy);
        }
        for (int yy = 0; yy < 32; ++yy) {
            int sy = yy - ((yy < 18) ? 2 : 4);
            if (sy < 0) sy = 0;
            for (int xx = 0; xx < 32; ++xx) {
                s1U.at(xx, yy) = srcU.at(xx, sy);
                s1V.at(xx, yy) = srcV.at(xx, sy);
            }
        }
    }
};

pipeline::InterDecisionInput makeInput(const ObmcFixture& fx, std::uint8_t enableObmc) {
    pipeline::InterDecisionInput in{};
    in.srcY = &fx.s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(fx.s1Y.stride());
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
    in.enableObmc = enableObmc;
    return in;
}

// --- dtrace3 row parsing --------------------------------------------------
struct Dtrace3Cand {
    int mode = 0;
    int rf0 = 0;
    int rf1 = 0;
    int mv0 = 0;
    int pred0 = 0;
    int drl = 0;
    int mm = 0;
    int npr = 0;
    std::uint64_t lumaDist = 0;
};

struct Dtrace3Row {
    int leaf = 0;
    std::uint64_t lambda = 0;
    int numCands = 0;
    int meMv = 0;
    int meFpMv = 0;
    std::uint32_t meSad = 0;
    int modeCtx = 0;
    int refMvCount = 0;
    int ov = 0;
    int refMvWeight[4] = {0, 0, 0, 0};
    int neighborsRefCounts[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    Dtrace3Cand cands[8];
    int chosen = 0;
    std::uint64_t costs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

std::vector<Dtrace3Row> loadDtrace3Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "cannot open " << path);
    std::vector<Dtrace3Row> out;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "dtrace3") continue;
        Dtrace3Row r{};
        ss >> r.leaf >> r.lambda >> r.numCands >> r.meMv >> r.meFpMv >> r.meSad >> r.modeCtx >>
            r.refMvCount >> r.ov;
        for (int i = 0; i < 4; ++i) ss >> r.refMvWeight[i];
        for (int i = 0; i < 8; ++i) ss >> r.neighborsRefCounts[i];
        REQUIRE(r.numCands <= 8);
        for (int i = 0; i < r.numCands; ++i) {
            Dtrace3Cand& c = r.cands[i];
            ss >> c.mode >> c.rf0 >> c.rf1 >> c.mv0 >> c.pred0 >> c.drl >> c.mm >> c.npr >> c.lumaDist;
        }
        ss >> r.chosen;
        for (int i = 0; i < r.numCands; ++i) ss >> r.costs[i];
        out.push_back(r);
    }
    return out;
}

}  // namespace

TEST_CASE("P2-13a grid driver vs dtrace3 rows: OBMC candidate list, compiled-SVT costs, chosen leaves") {
    const std::vector<Dtrace3Row> rows = loadDtrace3Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace3 rows in expected_rdo.txt, got " << rows.size());

    const ObmcFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeInput(fx, 1), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);

    // The artifact-D decision oracle: TL NEWMV (0,-36); TR NEARESTMV (0,-36)
    // SIMPLE (OBMC twin loses the motion-mode bit); BL NEWMV (64,-64)
    // OBMC_CAUSAL; BR NEWMV (72,-64) OBMC_CAUSAL drl 1.
    static const int kAimMode[4] = {16, 13, 16, 16};
    static const int kAimMm[4] = {0, 0, 1, 1};
    static const std::int16_t kAimMvx[4] = {0, 0, 64, 72};
    static const std::int16_t kAimMvy[4] = {-36, -36, -64, -64};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    static const int kAimChosen[4] = {1, 0, 3, 3};
    static const int kAimCands[4] = {2, 2, 4, 4};
    static const int kAimOverlap[4] = {0, 1, 1, 2};

    for (std::uint32_t li = 0; li < 4; ++li) {
        const Dtrace3Row& r = rows[li];
        const pipeline::InterGridLeafDecision& l = gd.leaves[li];
        const pipeline::InterDecisionTrace& t = l.trace;

        CHECK_MESSAGE(r.leaf == (int)li, "row order leaf " << li);
        CHECK_MESSAGE(r.lambda == kP2FullLambda, "leaf " << li << " lambda");
        CHECK_MESSAGE(l.leafIndex == li, "leaf index");
        CHECK_MESSAGE(l.x == (int)(li % 2) * 32, "leaf x " << li);
        CHECK_MESSAGE(l.y == (int)(li / 2) * 32, "leaf y " << li);
        CHECK_MESSAGE(t.numCands == r.numCands, "leaf " << li << " numCands got " << t.numCands
                                                               << " want " << r.numCands);
        CHECK_MESSAGE(t.meMv == r.meMv, "leaf " << li << " meMv");
        CHECK_MESSAGE(t.meFpMv == r.meFpMv, "leaf " << li << " meFpMv");
        CHECK_MESSAGE(t.meSad == r.meSad, "leaf " << li << " meSad");
        CHECK_MESSAGE((int)l.modeCtx == r.modeCtx, "leaf " << li << " modeCtx");
        CHECK_MESSAGE((int)l.refMvCount == r.refMvCount, "leaf " << li << " refMvCount");
        CHECK_MESSAGE((int)l.blk.overlappable_neighbors == r.ov, "leaf " << li << " overlappable");
        for (int k = 0; k < 4; ++k) {
            CHECK_MESSAGE(l.refMvWeight[k] == r.refMvWeight[k], "leaf " << li << " stack weight " << k);
        }
        for (int k = 0; k < 8; ++k) {
            CHECK_MESSAGE((int)l.neighborsRefCounts[k] == r.neighborsRefCounts[k],
                          "leaf " << li << " ref count " << k);
        }

        for (int c = 0; c < r.numCands && c < (int)t.numCands; ++c) {
            const pipeline::InterDecisionCand& ac = t.cands[c];
            const Dtrace3Cand& ec = r.cands[c];
            CHECK_MESSAGE(ac.mode == ec.mode, "leaf " << li << " cand " << c << " mode");
            CHECK_MESSAGE(ac.refFrame[0] == ec.rf0, "leaf " << li << " cand " << c << " rf0");
            CHECK_MESSAGE(ac.refFrame[1] == ec.rf1, "leaf " << li << " cand " << c << " rf1");
            CHECK_MESSAGE(ac.mv[0] == ec.mv0, "leaf " << li << " cand " << c << " mv0");
            CHECK_MESSAGE(ac.predMv[0] == ec.pred0, "leaf " << li << " cand " << c << " pred0");
            CHECK_MESSAGE((int)ac.drlIndex == ec.drl, "leaf " << li << " cand " << c << " drl");
            CHECK_MESSAGE(ac.motionMode == ec.mm, "leaf " << li << " cand " << c << " motionMode");
            CHECK_MESSAGE(ac.numProjRef == ec.npr, "leaf " << li << " cand " << c << " numProjRef");
            CHECK_MESSAGE(ac.lumaFastDist == ec.lumaDist, "leaf " << li << " cand " << c << " lumaDist");
            CHECK_MESSAGE(ac.fastCost == r.costs[c], "leaf " << li << " cand " << c << " cost got "
                                                                   << ac.fastCost << " want " << r.costs[c]);
        }
        CHECK_MESSAGE(t.chosenIndex == r.chosen, "leaf " << li << " chosen");
        CHECK_MESSAGE(t.chosenCost == r.costs[r.chosen], "leaf " << li << " chosen cost");

        // The decided leaf mirrors the chosen candidate (and the oracle).
        REQUIRE(r.chosen < r.numCands);
        const Dtrace3Cand& wc = r.cands[r.chosen];
        CHECK((int)l.blk.block_mi.mode == wc.mode);
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)l.blk.block_mi.motion_mode == wc.mm);
        CHECK((int)l.blk.block_mi.motion_mode == kAimMm[li]);
        CHECK(l.blk.block_mi.ref_frame[0] == 1);
        CHECK(l.blk.block_mi.ref_frame[1] == -1);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK(l.blk.predmv[0].as_int == (std::uint32_t)wc.pred0);
        CHECK((int)l.blk.drl_index == wc.drl);
        CHECK((int)l.blk.drl_index == kAimDrl[li]);
        CHECK((int)l.blk.overlappable_neighbors == kAimOverlap[li]);
        CHECK((int)t.numCands == kAimCands[li]);
        CHECK((int)t.chosenIndex == kAimChosen[li]);
        CHECK(l.blk.inter_mode_ctx == r.modeCtx);
    }
}

// Discriminator: with enableObmc = 0 the same cell has no OBMC candidates, the
// BL/BR decisions fall back to the plain NEWMV candidates (different MVs /
// costs), and the motion-mode field stays SIMPLE. Proves the dtrace3 rows and
// the OBMC refinements are live (the test cannot pass with the wiring off).
TEST_CASE("P2-13a OBMC toggle: enableObmc=0 drops the OBMC candidates and changes BL/BR") {
    const ObmcFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision off{};
    pipeline::InterGridDecision on{};
    REQUIRE(pipeline::decideInterGrid2x2(makeInput(fx, 0), &off) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeInput(fx, 1), &on) == 0);
    REQUIRE(off.numLeaves == 4);
    REQUIRE(on.numLeaves == 4);

    // Leaves 0 and 1: no OBMC candidate with the toggle off; the TL/TR
    // decisions are unchanged (TL has no neighbour, TR's SIMPLE candidate wins
    // both ways).
    CHECK(off.leaves[0].trace.numCands == 2);
    CHECK(on.leaves[0].trace.numCands == 2);
    CHECK(off.leaves[1].trace.numCands == 1);
    CHECK(on.leaves[1].trace.numCands == 2);
    for (int li = 0; li < 2; ++li) {
        CHECK((int)off.leaves[li].blk.block_mi.motion_mode == 0);
        CHECK((int)off.leaves[li].blk.block_mi.mode == (int)on.leaves[li].blk.block_mi.mode);
        for (std::uint32_t ci = 0; ci < off.leaves[li].trace.numCands; ++ci) {
            CHECK(off.leaves[li].trace.cands[ci].motionMode == 0);
        }
    }
    // BL/BR: the toggle off has only SIMPLE candidates (2 fewer); the chosen
    // MVs are the unrefined ME ones; the toggle on adds the OBMC candidates
    // and chooses OBMC_CAUSAL.
    for (int li = 2; li < 4; ++li) {
        CHECK(off.leaves[li].trace.numCands == 2);
        CHECK(on.leaves[li].trace.numCands == 4);
        for (std::uint32_t ci = 0; ci < off.leaves[li].trace.numCands; ++ci) {
            CHECK(off.leaves[li].trace.cands[ci].motionMode == 0);
        }
        CHECK((int)off.leaves[li].blk.block_mi.motion_mode == 0);
        CHECK((int)on.leaves[li].blk.block_mi.motion_mode == 1);
        CHECK((int)off.leaves[li].blk.block_mi.mode == 16);
        CHECK((int)on.leaves[li].blk.block_mi.mode == 16);
        const int offMvx = (int)(std::int16_t)off.leaves[li].blk.block_mi.mv[0][0];
        const int onMvx = (int)(std::int16_t)on.leaves[li].blk.block_mi.mv[0][0];
        CHECK(offMvx != onMvx);
    }
    // The missing OBMC candidates are exactly the motionMode == 1 candidates:
    // 0 on leaves 0/1 (TL has no neighbour; TR's OBMC twin exists on the toggle
    // on -> 1 OBMC candidate), 2 on BL/BR.
    CHECK(off.leaves[2].trace.cands[0].motionMode == 0);
    CHECK(on.leaves[1].trace.cands[1].motionMode == 1);
    CHECK(on.leaves[2].trace.cands[1].motionMode == 1);
    CHECK(on.leaves[2].trace.cands[3].motionMode == 1);
    CHECK(on.leaves[3].trace.cands[1].motionMode == 1);
    CHECK(on.leaves[3].trace.cands[3].motionMode == 1);
}
