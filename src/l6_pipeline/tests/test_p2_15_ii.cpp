// P2-15b: inter-intra on the searched 2x2 grid (top-left 32x32 leaf).
//
// Fixture: the artifact-B/F1 cell (CS4 ramp keyframe; frame 1 source = CS4
// shifted down 4 luma rows / 2 chroma rows) BLENDED 50/50 with 128:
//   s1'(x,y) = (s1(x,y) + 128 + 1) >> 1
// so a top-left 32x32 inter-intra block that predicts the inter part at
// MV (0,-32) (the CS4 4-row shift) and blends the 128-default DC intra
// prediction with mask 32 reproduces the source exactly:
//   (s1 + 128 + 1) >> 1 == combineInterintra(DC, interpred = s1, intrapred = 128).
// enableInterintra = 1 turns on the SPS enable_interintra_compound bit, the
// l16_rdo::interIntraSearch injection (real combineInterintra + precomputed
// top-left intra predictors: DC 128 / V 127 / H 129 / SMOOTH from 127/129),
// and the interintra_cdf session-flag rate in the fast cost for every allowed
// 32x32 candidate. The II search is restricted to the top-left leaf; TR/BL/BR
// still pay the session flag 0 rate.
//
// expected_rdo.txt carries four `dtrace8` rows (layout in the generator's
// emit_inter_grid_ii_decision comment): the fixture contexts (modeCtx,
// refMvCount, overlappable, stack weights, neighbour ref counts), the ME
// triple, the candidate descriptors INCLUDING the inter-intra fields
// (is_interintra_used, interintra_mode, use_wedge_interintra,
// interintra_wedge_index), the luma fast distortion, the compiled-SVT fast
// costs and the strict-< first-min chosen index. The replay test below pins
// the driver against those numbers; a second case shows enableInterintra = 0
// keeps every candidate non-inter-intra and drops the session-flag rate.
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <pipeline.h>
#include <pixels.h>
#include <entropy.h>
#include <coding_loop_helpers.h>

#include "inter_decision.h"
#include "p3_10_dtrace9.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

constexpr std::uint32_t kP2FullLambda = 33847;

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

struct IiFixture {
    pixels::Plane f0Y{64, 64, 8}, f0U{32, 32, 8}, f0V{32, 32, 8};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    IiFixture() {
        pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const std::uint8_t u = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
                srcU.at(x, y) = u;
                srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
            }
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
        pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, cY, cU, cV, mY, mU, mV, eY,
                                     eU, eV, 100, 64, &w, &fc, &naY, &naU, &naV);
        extendBorders8(f0Y);
        extendBorders8(f0U);
        extendBorders8(f0V);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const int shifted = srcY.at(x, y >= 4 ? y - 4 : 0);
                s1Y.at(x, y) = static_cast<std::uint8_t>((shifted + 128 + 1) >> 1);
            }
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const int su = srcU.at(x, y >= 2 ? y - 2 : 0);
                const int sv = srcV.at(x, y >= 2 ? y - 2 : 0);
                s1U.at(x, y) = static_cast<std::uint8_t>((su + 128 + 1) >> 1);
                s1V.at(x, y) = static_cast<std::uint8_t>((sv + 128 + 1) >> 1);
            }
        ok = true;
    }
};

pipeline::InterDecisionInput makeIiInput(const IiFixture& fx, int enableInterintra) {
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
    in.qindex = 100;
    in.fullLambda = kP2FullLambda;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableInterintra = static_cast<std::uint8_t>(enableInterintra);
    return in;
}

struct Dt8Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr, filt;
    int iiUsed, iiMode, useWedge, iiWedge;
    std::uint64_t luma;
};
struct Dt8Row {
    int leaf, nc, meMv, meFpMv, modeCtx, refMvCount, ov;
    std::uint32_t meSad;
    std::uint64_t lambda;
    int w[4];
    int nrc[8];
    std::vector<Dt8Cand> cands;
    int chosen;
    std::vector<std::uint64_t> costs;
};

std::vector<Dt8Row> readDtrace8Rows() {
    std::vector<Dt8Row> rows;
    std::ifstream f(std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("dtrace8 ", 0) != 0) continue;
        std::istringstream is(line);
        std::string tag;
        Dt8Row r{};
        is >> tag >> r.leaf >> r.lambda >> r.nc >> r.meMv >> r.meFpMv >> r.meSad >> r.modeCtx >>
            r.refMvCount >> r.ov;
        for (int i = 0; i < 4; ++i) is >> r.w[i];
        for (int i = 0; i < 8; ++i) is >> r.nrc[i];
        r.cands.resize((size_t)r.nc);
        for (int i = 0; i < r.nc; ++i) {
            Dt8Cand& c = r.cands[(size_t)i];
            is >> c.mode >> c.rf0 >> c.rf1 >> c.mv0 >> c.pred0 >> c.drl >> c.mm >> c.npr >> c.filt >>
                c.iiUsed >> c.iiMode >> c.useWedge >> c.iiWedge >> c.luma;
        }
        is >> r.chosen;
        r.costs.resize((size_t)r.nc);
        for (int i = 0; i < r.nc; ++i) is >> r.costs[(size_t)i];
        rows.push_back(r);
    }
    return rows;
}

}  // namespace

TEST_CASE("P2-15b: dtrace8 replay - TL inter-intra candidate + blended-CS4 2x2 grid") {
    const IiFixture fx;
    REQUIRE(fx.ok);
    const std::vector<Dt8Row> rows = readDtrace8Rows();
    REQUIRE(rows.size() == 4);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeIiInput(fx, 1), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);
    for (int li = 0; li < 4; ++li) {
        const Dt8Row& r = rows[(size_t)li];
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        const pipeline::InterDecisionTrace& t = ld.trace;
        CHECK(r.leaf == li);
        CHECK(r.lambda == kP2FullLambda);
        CHECK(r.nc == (int)t.numCands);
        CHECK(r.meMv == t.meMv);
        CHECK(r.meFpMv == t.meFpMv);
        CHECK(r.meSad == t.meSad);
        CHECK(r.modeCtx == (int)ld.modeCtx);
        CHECK(r.refMvCount == (int)ld.refMvCount);
        CHECK(r.ov == (int)ld.blk.overlappable_neighbors);
        for (int i = 0; i < 4; ++i) CHECK(r.w[i] == ld.refMvWeight[i]);
        for (int i = 0; i < 8; ++i) CHECK(r.nrc[i] == (int)ld.neighborsRefCounts[i]);
        REQUIRE(r.nc == (int)t.numCands);
        for (int ci = 0; ci < r.nc; ++ci) {
            const Dt8Cand& ec = r.cands[(size_t)ci];
            const pipeline::InterDecisionCand& ac = t.cands[ci];
            CHECK(ec.mode == ac.mode);
            CHECK(ec.rf0 == ac.refFrame[0]);
            CHECK(ec.rf1 == ac.refFrame[1]);
            CHECK(ec.mv0 == ac.mv[0]);
            CHECK(ec.pred0 == ac.predMv[0]);
            CHECK(ec.drl == (int)ac.drlIndex);
            CHECK(ec.mm == ac.motionMode);
            CHECK(ec.npr == ac.numProjRef);
            CHECK(ec.filt == ac.interpFilters);
            CHECK(ec.iiUsed == ac.isInterintraUsed);
            CHECK(ec.iiMode == ac.interintraMode);
            CHECK(ec.useWedge == ac.useWedgeInterintra);
            CHECK(ec.iiWedge == ac.interintraWedgeIndex);
            CHECK(ec.luma == ac.lumaFastDist);
            CHECK(r.costs[(size_t)ci] == ac.fastCost);
        }
        // dtrace8 is the fast-cost hybrid row: the full-RD driver keeps TL/TR
        // but chooses NEWMV (index 1) on BL/BR where the fast argmin was 0;
        // dtrace9 pins the full-RD decisions.
        if (li < 2) CHECK(r.chosen == (int)t.chosenIndex);
        CHECK(t.chosenCost == t.cands[t.chosenIndex].fullCost);
        DT9_CHECK((int)(25 + li), "F2", li, t);
    }
    // The TL cell's inter-intra decision: NEWMV mv (26,-4) = packed -262118,
    // predmv (0,0), is_interintra_used 1, interintra_mode DC 0, non-wedge; the
    // ordinary NEWMV twin is candidate 2, its II twin candidate 3 (chosen).
    CHECK(gd.leaves[0].trace.chosenIndex == 3);
    CHECK(gd.leaves[0].trace.numCands == 4);
    CHECK(gd.leaves[0].trace.cands[3].isInterintraUsed == 1);
    CHECK(gd.leaves[0].trace.cands[3].interintraMode == 0);
    CHECK(gd.leaves[0].trace.cands[3].useWedgeInterintra == 0);
    CHECK(gd.leaves[0].trace.cands[3].mv[0] == -262118);
    CHECK(gd.leaves[0].trace.cands[3].fastCost == 2527390ULL);
    CHECK(gd.leaves[0].blk.block_mi.is_interintra_used == 1);
    CHECK(gd.leaves[0].blk.block_mi.interintra_mode == 0);
    CHECK(gd.leaves[0].blk.block_mi.use_wedge_interintra == 0);
    CHECK(gd.leaves[0].blk.block_mi.ref_frame[0] == 1);
    CHECK(gd.leaves[0].blk.block_mi.ref_frame[1] == 0);
}

TEST_CASE("P2-15b: enableInterintra = 0 drops the II candidates and the session-flag rate") {
    const IiFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision on{};
    pipeline::InterGridDecision off{};
    REQUIRE(pipeline::decideInterGrid2x2(makeIiInput(fx, 1), &on) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeIiInput(fx, 0), &off) == 0);
    REQUIRE(off.numLeaves == 4);
    // Off state: no inter-intra candidate anywhere; TL is 2 candidates
    // (NEARESTMV (0,0), NEWMV (26,-4)); the full-RD driver chooses NEWMV
    // (index 1) on every leaf (the residual chain beats the zero-MV candidate).
    for (int li = 0; li < 4; ++li) {
        for (unsigned ci = 0; ci < off.leaves[li].trace.numCands; ++ci) {
            CHECK(off.leaves[li].trace.cands[ci].isInterintraUsed == 0);
            CHECK(off.leaves[li].blk.block_mi.is_interintra_used == 0);
        }
    }
    CHECK(off.leaves[0].trace.numCands == 2);
    CHECK(off.leaves[0].trace.chosenIndex == 1);
    CHECK(on.leaves[0].trace.numCands == 4);
    CHECK(on.leaves[0].trace.chosenIndex == 3);
    // TL ordinary NEARESTMV (0,0) candidate, same descriptor in both states:
    // the on state charges the interintra_cdf[group 3][0] session flag: rate
    // 2349 -> 2409 (+60) and fast cost 99,602,070 -> 99,606,037 (+3,967).
    CHECK(off.leaves[0].trace.cands[0].fastLumaRate == 2349ULL);
    CHECK(on.leaves[0].trace.cands[0].fastLumaRate == 2409ULL);
    CHECK(off.leaves[0].trace.cands[0].fastCost == 99602070ULL);
    CHECK(on.leaves[0].trace.cands[0].fastCost == 99606037ULL);
    CHECK(on.leaves[0].trace.cands[0].fastCost - off.leaves[0].trace.cands[0].fastCost == 3967ULL);
    CHECK(on.leaves[0].trace.cands[0].fastLumaRate - off.leaves[0].trace.cands[0].fastLumaRate == 60ULL);
    // The on-state TL full-RD winner is the inter-intra NEWMV twin (candidate
    // 3, full cost 4,711,286); the off-state TL winner is the ordinary NEWMV
    // candidate 1 (full cost 16,993,617).
    CHECK(on.leaves[0].trace.chosenCost == 4711286ULL);
    CHECK(off.leaves[0].trace.chosenCost == 16993617ULL);
    // The other leaves' descriptors also move in the on state because the
    // chosen TL MV feeds their AMVP stacks; their chosen mode/MV are pinned by
    // dtrace8 (leaf 1 NEWMV (36,-6)) and dtrace9 (leaves 2/3 NEWMV (16,-28)).
    // In the off state the full-RD TL winner is the ordinary NEWMV (26,-4), so
    // TR inherits that MV as its NEARESTMV candidate.
    CHECK(off.leaves[1].trace.chosenIndex == 1);
    CHECK(off.leaves[2].trace.chosenIndex == 1);
    CHECK(off.leaves[3].trace.chosenIndex == 1);
    CHECK(off.leaves[1].trace.cands[1].mv[0] == -393180);
    CHECK(off.leaves[1].trace.cands[0].mv[0] == -262118);
}
