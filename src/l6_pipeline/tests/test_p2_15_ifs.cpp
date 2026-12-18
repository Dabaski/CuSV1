// P2-15a: interpolation filter search (IFS) on the searched 2x2 grid.
//
// Fixture: the artifact-B cell (CS4 ramp keyframe; frame 1 source = CS4
// shifted down 4 luma rows / 2 chroma rows), with enableIfs = 1: the frame
// header interpolation_filter is SWITCHABLE (4), the l17 dispatcher runs
// interpolation_filter_search (IFS_MDS0) inside every candidate prediction,
// the selected filter pack is carried back onto the candidate and the fast
// cost charges svt_aom_get_switchable_rate's luma rate.
//
// expected_rdo.txt carries four `dtrace7` rows (layout in the generator's
// emit_inter_grid_ifs_decision comment): the candidate descriptors (mode, ref
// frames, MV, pred MV, DRL, motion mode, num_proj_ref, IFS-selected filter
// pack, luma distortion), the ME triple, the neighbour-derived contexts, the
// switchable-interp context `ifsc` (0..3) and the compiled-SVT fast costs.
// The replay test below pins the driver against those numbers; a second case
// shows enableIfs = 0 keeps EIGHTTAP_REGULAR (pack 0) and drops the switchable
// rate, while the chosen modes/MVs stay the artifact-B decisions.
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

struct IfsFixture {
    pixels::Plane f0Y{64, 64, 8}, f0U{32, 32, 8}, f0V{32, 32, 8};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    IfsFixture() {
        // CS4 ramp: luma (x + y + 1) on the top half, 0 on the bottom half;
        // chroma 2*(x + y + 2) / 255-u on the top half, 0 on the bottom half.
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
            for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
                s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
            }
        ok = true;
    }
};

pipeline::InterDecisionInput makeIfsInput(const IfsFixture& fx, int enableIfs) {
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
    in.enableIfs = static_cast<std::uint8_t>(enableIfs);
    return in;
}

// --- dtrace7 row parsing ----------------------------------------------------
struct Dt7Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr, filt;
    std::uint64_t lumaDist;
};
struct Dt7Row {
    int leaf;
    std::uint64_t lambda;
    int numCands;
    int meMv, meFpMv;
    std::uint32_t meSad;
    int modeCtx, refMvCount, ov, ifsc;
    int refMvWeight[4];
    int neighborsRefCounts[8];
    Dt7Cand cands[8];
    int chosen;
    std::uint64_t costs[8];
};

std::vector<Dt7Row> loadDtrace7Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "cannot open " << path);
    std::vector<Dt7Row> out;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "dtrace7") continue;
        Dt7Row r{};
        ss >> r.leaf >> r.lambda >> r.numCands >> r.meMv >> r.meFpMv >> r.meSad >> r.modeCtx >>
            r.refMvCount >> r.ov >> r.ifsc;
        for (int i = 0; i < 4; ++i) ss >> r.refMvWeight[i];
        for (int i = 0; i < 8; ++i) ss >> r.neighborsRefCounts[i];
        REQUIRE(r.numCands <= 8);
        for (int i = 0; i < r.numCands; ++i) {
            Dt7Cand& c = r.cands[i];
            ss >> c.mode >> c.rf0 >> c.rf1 >> c.mv0 >> c.pred0 >> c.drl >> c.mm >> c.npr >> c.filt >>
                c.lumaDist;
        }
        ss >> r.chosen;
        for (int i = 0; i < r.numCands; ++i) ss >> r.costs[i];
        out.push_back(r);
    }
    return out;
}

// Independent transcription of svt_aom_get_pred_context_switchable_interp
// (entropy_coding.c:1530-1573) for a single-reference LAST cell, dir 0, and
// the decoder-derived neighbour filter packs (above/left are the previously
// awarded leaves' chosen packs; unavailable edges read SWITCHABLE_FILTERS=3).
// Returns the context for the leaf: TL 3 (both unavailable), one SMOOTH (1)
// neighbour -> 1.
int expectedIfsc(int leaf, const int chosenFilters[4]) {
    const int sw = 3;  // SWITCHABLE_FILTERS
    int above = sw, left = sw;
    if (leaf == 1) left = chosenFilters[0] & 0xffff;        // TR: left = TL
    if (leaf == 2) above = chosenFilters[0] & 0xffff;       // BL: above = TL
    if (leaf == 3) {                                        // BR: above = TR, left = BL
        above = chosenFilters[1] & 0xffff;
        left = chosenFilters[2] & 0xffff;
    }
    if (left == above) return left;
    if (left == sw) return above;
    if (above == sw) return left;
    return sw;
}

}  // namespace

TEST_CASE("P2-15a grid driver vs dtrace7 rows: IFS-selected filters, switchable rate, costs") {
    const std::vector<Dt7Row> rows = loadDtrace7Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace7 rows in expected_rdo.txt, got " << rows.size());

    const IfsFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeIfsInput(fx, 1), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);

    // IFS on: all four chosen leaves pick EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH
    // (pack 0x00010001 = 65537); the candidate list exercises EIGHTTAP_REGULAR
    // (0, fullpel rate-only and flat-region candidates) and MULTITAP_SHARP
    // (0x00020002 = 131074, BR's inherited NEARESTMV over the flat region).
    static const int kAimMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, -18, -26};
    static const std::int16_t kAimMvy[4] = {-36, -36, -32, -32};
    static const int kAimChosen[4] = {1, 0, 1, 1};
    static const int kAimFilter[4] = {65537, 65537, 65537, 65537};
    int chosenFilters[4] = {0, 0, 0, 0};
    bool sawRegular0 = false, sawSmooth = false, sawSharp = false;

    for (std::uint32_t li = 0; li < 4; ++li) {
        const Dt7Row& r = rows[li];
        const pipeline::InterGridLeafDecision& l = gd.leaves[li];
        const pipeline::InterDecisionTrace& t = l.trace;

        CHECK_MESSAGE(r.leaf == (int)li, "row order leaf " << li);
        CHECK_MESSAGE(r.lambda == kP2FullLambda, "leaf " << li << " lambda");
        CHECK_MESSAGE(t.numCands == r.numCands, "leaf " << li << " numCands got " << t.numCands
                                                               << " want " << r.numCands);
        CHECK_MESSAGE(t.meMv == r.meMv, "leaf " << li << " meMv");
        CHECK_MESSAGE(t.meFpMv == r.meFpMv, "leaf " << li << " meFpMv");
        CHECK_MESSAGE(t.meSad == r.meSad, "leaf " << li << " meSad");
        CHECK_MESSAGE((int)l.modeCtx == r.modeCtx, "leaf " << li << " modeCtx");
        CHECK_MESSAGE((int)l.refMvCount == r.refMvCount, "leaf " << li << " refMvCount");
        CHECK_MESSAGE((int)l.blk.overlappable_neighbors == r.ov, "leaf " << li << " overlappable");
        CHECK_MESSAGE(expectedIfsc((int)li, chosenFilters) == r.ifsc, "leaf " << li << " ifsc");
        for (int k = 0; k < 4; ++k)
            CHECK_MESSAGE(l.refMvWeight[k] == r.refMvWeight[k], "leaf " << li << " stack weight " << k);
        for (int k = 0; k < 8; ++k)
            CHECK_MESSAGE((int)l.neighborsRefCounts[k] == r.neighborsRefCounts[k],
                          "leaf " << li << " ref count " << k);
        for (int c = 0; c < r.numCands && c < (int)t.numCands; ++c) {
            const pipeline::InterDecisionCand& ac = t.cands[c];
            const Dt7Cand& ec = r.cands[c];
            CHECK_MESSAGE(ac.mode == ec.mode, "leaf " << li << " cand " << c << " mode");
            CHECK_MESSAGE(ac.refFrame[0] == ec.rf0, "leaf " << li << " cand " << c << " rf0");
            CHECK_MESSAGE(ac.refFrame[1] == ec.rf1, "leaf " << li << " cand " << c << " rf1");
            CHECK_MESSAGE(ac.mv[0] == ec.mv0, "leaf " << li << " cand " << c << " mv0");
            CHECK_MESSAGE(ac.predMv[0] == ec.pred0, "leaf " << li << " cand " << c << " pred0");
            CHECK_MESSAGE((int)ac.drlIndex == ec.drl, "leaf " << li << " cand " << c << " drl");
            CHECK_MESSAGE(ac.motionMode == ec.mm, "leaf " << li << " cand " << c << " motionMode");
            CHECK_MESSAGE(ac.numProjRef == ec.npr, "leaf " << li << " cand " << c << " numProjRef");
            CHECK_MESSAGE(ac.interpFilters == ec.filt, "leaf " << li << " cand " << c << " filt got "
                                                                     << ac.interpFilters << " want " << ec.filt);
            CHECK_MESSAGE(ac.lumaFastDist == ec.lumaDist, "leaf " << li << " cand " << c << " lumaDist");
            CHECK_MESSAGE(ac.fastCost == r.costs[c], "leaf " << li << " cand " << c << " cost got "
                                                                   << ac.fastCost << " want " << r.costs[c]);
            if (ec.filt == 0) sawRegular0 = true;
            if (ec.filt == 0x00010001) sawSmooth = true;
            if (ec.filt == 0x00020002) sawSharp = true;
        }
        CHECK_MESSAGE(t.chosenIndex == r.chosen, "leaf " << li << " chosen");
        CHECK_MESSAGE(t.chosenCost == t.cands[t.chosenIndex].fullCost, "leaf " << li << " chosen full cost");
        DT9_CHECK((int)(21 + li), "F1", (int)li, t);

        // Chosen leaf oracle: the IFS-selected pack is the SMOOTH/SMOOTH
        // broadcast pack and rides block_mi.interp_filters.
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)t.chosenIndex == kAimChosen[li]);
        CHECK((int)l.blk.block_mi.interp_filters == kAimFilter[li]);
        chosenFilters[li] = (int)l.blk.block_mi.interp_filters;
        CHECK((chosenFilters[li] & 0xffff) == 1);         // dir 0 = EIGHTTAP_SMOOTH
        CHECK(((chosenFilters[li] >> 16) & 0xffff) == 1); // dir 1 = EIGHTTAP_SMOOTH
    }
    CHECK(sawRegular0);
    CHECK(sawSmooth);
    CHECK(sawSharp);
}

// Discriminator: with enableIfs = 0 the header stays EIGHTTAP_REGULAR, the IFS
// search does not run (every candidate/filter pack is 0), the fast cost drops
// the switchable rate (same candidates cost less than the IFS rows), and the
// chosen modes/MVs remain the artifact-B decisions (TL NEWMV (0,-36), TR
// NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV (-26,-32) drl 1).
TEST_CASE("P2-15a IFS toggle: enableIfs=0 keeps EIGHTTAP_REGULAR and drops the switchable rate") {
    const std::vector<Dt7Row> rows = loadDtrace7Rows();
    REQUIRE(rows.size() == 4);
    const IfsFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision off{};
    pipeline::InterGridDecision on{};
    REQUIRE(pipeline::decideInterGrid2x2(makeIfsInput(fx, 0), &off) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeIfsInput(fx, 1), &on) == 0);
    REQUIRE(off.numLeaves == 4);
    REQUIRE(on.numLeaves == 4);

    static const int kAimMode[4] = {16, 13, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, -18, -26};
    static const std::int16_t kAimMvy[4] = {-36, -36, -32, -32};
    static const int kAimChosen[4] = {1, 0, 1, 1};
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& l = off.leaves[li];
        const pipeline::InterDecisionTrace& t = l.trace;
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)t.chosenIndex == kAimChosen[li]);
        CHECK((int)l.blk.block_mi.interp_filters == 0);
        for (unsigned c = 0; c < t.numCands; ++c) CHECK((int)t.cands[c].interpFilters == 0);
        // The IFS-on chosen candidate differs in both the selected filter (and
        // hence the prediction) and the switchable rate appended to the luma
        // rate: off cost differs from the IFS row cost, and the on-state luma
        // rate is strictly larger (the switchable symbol rate is added).
        const std::uint64_t offCost = t.cands[t.chosenIndex].fastCost;
        const std::uint64_t onCost = on.leaves[li].trace.cands[t.chosenIndex].fastCost;
        CHECK(offCost != onCost);
        CHECK_MESSAGE(on.leaves[li].trace.cands[t.chosenIndex].fastLumaRate >
                          t.cands[t.chosenIndex].fastLumaRate,
                      "leaf " << li << " on luma rate must include the switchable rate");
        // The IFS rows are the on-state oracle (not the off-state).
        CHECK_MESSAGE(offCost != rows[li].costs[t.chosenIndex],
                      "leaf " << li << " off cost must differ from the IFS row cost");
    }
    // The descriptor (mode/MV/filter) is the only difference on the chosen
    // candidates: the on-state luma distortions are identical to off (the
    // IFS search only changes the prediction through the selected filter, and
    // the chosen SMOOTH filter's luma differs from regular -> not equal in
    // general; the exact equality contract is pinned by the dtrace7 rows).
    CHECK((int)on.leaves[0].blk.block_mi.interp_filters == 65537);
    CHECK((int)off.leaves[0].blk.block_mi.interp_filters == 0);
}
