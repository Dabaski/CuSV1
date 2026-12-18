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
#include <cmath>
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
        CHECK_MESSAGE(t.chosenCost == t.cands[t.chosenIndex].fullCost, "leaf " << li << " chosen full cost");
        DT9_CHECK((int)(5 + li), "D", (int)li, t);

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
    // BL/BR: the toggle off has only SIMPLE candidates (2 fewer); the full-RD
    // driver chooses the SIMPLE NEARESTMV candidate (index 0) on both; the
    // toggle on adds the OBMC candidates and chooses the OBMC_CAUSAL NEWMV
    // candidate (index 3).
    for (int li = 2; li < 4; ++li) {
        CHECK(off.leaves[li].trace.numCands == 2);
        CHECK(on.leaves[li].trace.numCands == 4);
        for (std::uint32_t ci = 0; ci < off.leaves[li].trace.numCands; ++ci) {
            CHECK(off.leaves[li].trace.cands[ci].motionMode == 0);
        }
        CHECK((int)off.leaves[li].blk.block_mi.motion_mode == 0);
        CHECK((int)on.leaves[li].blk.block_mi.motion_mode == 1);
        CHECK((int)off.leaves[li].blk.block_mi.mode == 13);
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

// P2-13b: the warped-motion fixture. Frame 1 source = CS4 rotated 6 degrees
// about the frame centre and bilinearly resampled (luma centre (32,32),
// chroma centre (16,16)); the local motion is non-translational, so the
// neighbour-fitted affine model predicts the TR/BL leaves better than a
// single translation.
namespace {
double rotCos = 0.0, rotSin = 0.0;
void rotInit(double deg) {
    const double r = deg * 3.14159265358979323846 / 180.0;
    rotCos = std::cos(r);
    rotSin = std::sin(r);
}
std::uint8_t rotSample(const pixels::Plane& p, double rx, double ry) {
    const int w = p.width(), h = p.height();
    if (rx < 0) rx = 0;
    if (ry < 0) ry = 0;
    if (rx > w - 1) rx = w - 1;
    if (ry > h - 1) ry = h - 1;
    const int x0 = (int)rx, y0 = (int)ry;
    const int x1 = x0 + 1 < w ? x0 + 1 : x0;
    const int y1 = y0 + 1 < h ? y0 + 1 : y0;
    const double fx = rx - x0, fy = ry - y0;
    const double v = (1 - fx) * (1 - fy) * p.at(x0, y0) + fx * (1 - fy) * p.at(x1, y0) +
        (1 - fx) * fy * p.at(x0, y1) + fx * fy * p.at(x1, y1);
    return (std::uint8_t)(v + 0.5);
}
struct WarpedFixture {
    pixels::Plane f0Y{64, 64, kFixturesPad}, f0U{32, 32, kFixturesPad}, f0V{32, 32, kFixturesPad};
    pixels::Plane s1Y{64, 64, 16}, s1U{32, 32, 16}, s1V{32, 32, 16};
    bool ok{false};
    WarpedFixture() {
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
        rotInit(6.0);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const double dx = x - 32.0, dy = y - 32.0;
                s1Y.at(x, y) = rotSample(f0Y, rotCos * dx + rotSin * dy + 32.0,
                                         -rotSin * dx + rotCos * dy + 32.0);
            }
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const double dx = x - 16.0, dy = y - 16.0;
                const double rx = rotCos * dx + rotSin * dy + 16.0;
                const double ry = -rotSin * dx + rotCos * dy + 16.0;
                s1U.at(x, y) = rotSample(f0U, rx, ry);
                s1V.at(x, y) = rotSample(f0V, rx, ry);
            }
    }
};

pipeline::InterDecisionInput makeWarpInput(const WarpedFixture& fx, std::uint8_t enableWarped,
                                           std::uint8_t enableObmc) {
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
    in.enableWarped = enableWarped;
    in.enableObmc = enableObmc;
    return in;
}

// --- dtrace4 row parsing (same layout as dtrace3) --------------------------
std::vector<Dtrace3Row> loadDtrace4Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "cannot open " << path);
    std::vector<Dtrace3Row> out;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "dtrace4") continue;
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

TEST_CASE("P2-13b grid driver vs dtrace4 rows: WARPED candidate list, compiled-SVT costs, chosen leaves") {
    const std::vector<Dtrace3Row> rows = loadDtrace4Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace4 rows in expected_rdo.txt, got " << rows.size());

    const WarpedFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeWarpInput(fx, 1, 0), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);

    // The artifact-D2 decision oracle: TL NEWMV (-14,10) SIMPLE; TR NEWMV
    // (-14,-12) WARPED npr 1; BL NEARESTMV (-14,10) WARPED npr 2; BR NEWMV
    // (-15,-21) OBMC drl 1 npr 3.
    static const int kAimMode[4] = {16, 16, 13, 16};
    static const int kAimMm[4] = {0, 2, 2, 1};
    static const std::int16_t kAimMvx[4] = {-14, -14, -14, -15};
    static const std::int16_t kAimMvy[4] = {10, -12, 10, -21};
    static const int kAimNpr[4] = {0, 1, 2, 3};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    static const int kAimChosen[4] = {1, 4, 1, 5};
    static const int kAimCands[4] = {2, 6, 6, 6};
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
        CHECK_MESSAGE(t.chosenCost == t.cands[t.chosenIndex].fullCost, "leaf " << li << " chosen full cost");
        DT9_CHECK((int)(9 + li), "D2", (int)li, t);

        REQUIRE(r.chosen < r.numCands);
        const Dtrace3Cand& wc = r.cands[r.chosen];
        CHECK((int)l.blk.block_mi.mode == wc.mode);
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)l.blk.block_mi.motion_mode == wc.mm);
        CHECK((int)l.blk.block_mi.motion_mode == kAimMm[li]);
        CHECK((int)l.blk.numProjRef == wc.npr);
        CHECK((int)l.blk.numProjRef == kAimNpr[li]);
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
        // The two WARPED leaves carry a recovered non-identity AFFINE model.
        if (kAimMm[li] == 2) {
            CHECK((int)l.blk.wm[0].wmtype == 3);
            CHECK(l.blk.wm[0].wmmat[2] > 0);
            CHECK(l.blk.wm[0].wmmat[2] != (1 << 16));
        }
        // BL: the WARPED NEARESTMV twin wins at the SAME MV as SIMPLE by
        // prediction quality; its fast cost is strictly lower.
        if (li == 2) {
            CHECK(t.cands[0].motionMode == 0);
            CHECK(t.cands[1].motionMode == 2);
            CHECK(t.cands[0].mv[0] == t.cands[1].mv[0]);
            CHECK(t.cands[1].fastCost < t.cands[0].fastCost);
        }
        // The dtrace4 row's WARPED-npr descriptor must not be mistaken for a
        // rate-free SIMPLE candidate: BL's SIMPLE twin carries a lower npr in
        // the same position? (both npr 2 here: same sample count; the split is
        // the motion-mode symbol rate + prediction, verified above.)
    }
}

// Discriminator: with enableWarped = 0 (and OBMC off) the same rotation
// fixture has no WARPED candidates and the TR/BL decisions fall back to plain
// SIMPLE ones; the toggles prove the dtrace4 rows and the recovered warp
// models are live and not fixture freebies.
TEST_CASE("P2-13b warped toggle: enableWarped=0 drops the WARPED candidates and changes TR/BL") {
    const WarpedFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision off{};
    pipeline::InterGridDecision on{};
    REQUIRE(pipeline::decideInterGrid2x2(makeWarpInput(fx, 0, 0), &off) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeWarpInput(fx, 1, 0), &on) == 0);
    REQUIRE(off.numLeaves == 4);
    REQUIRE(on.numLeaves == 4);

    // Off: no motion-mode candidates anywhere, 2 candidates per leaf (the
    // MVP NEAREST and the ME NEWMV). On: TR/BL/BR add the WARP/OBMC twins.
    for (int li = 0; li < 4; ++li) {
        CHECK(off.leaves[li].trace.numCands == 2);
        for (std::uint32_t ci = 0; ci < off.leaves[li].trace.numCands; ++ci) {
            CHECK(off.leaves[li].trace.cands[ci].motionMode == 0);
        }
        CHECK((int)off.leaves[li].blk.block_mi.motion_mode == 0);
        CHECK((int)off.leaves[li].blk.numProjRef == 0);
    }
    CHECK(on.leaves[1].trace.numCands == 6);
    CHECK(on.leaves[2].trace.numCands == 6);
    CHECK(on.leaves[3].trace.numCands == 6);
    // On: leaves 1 and 2 choose WARPED; the off decisions at those leaves
    // differ in candidate count and mode (TR: NEWMV SIMPLE chosen off vs
    // WARPED on; BL: the WARPED NEARESTMV twin wins on with the same MV).
    CHECK((int)on.leaves[1].blk.block_mi.motion_mode == 2);
    CHECK((int)on.leaves[2].blk.block_mi.motion_mode == 2);
    CHECK(on.leaves[1].trace.chosenIndex == 4);
    CHECK((int)off.leaves[1].trace.chosenIndex == 1);
    CHECK((int)off.leaves[2].trace.chosenIndex == 0);
    CHECK((int)on.leaves[2].trace.chosenIndex == 1);
    // The WARPED candidate's model differs from identity on both leaves.
    CHECK(on.leaves[1].blk.wm[0].wmmat[2] > 0);
    CHECK(on.leaves[2].blk.wm[0].wmmat[2] > 0);
}
