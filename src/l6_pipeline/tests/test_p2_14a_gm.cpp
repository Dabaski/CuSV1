// P2-14a: the global-motion + GLOBALMV decision wiring (artifact E cell).
//
// Fixture: frame 0 is a deterministic 8x8-block hash texture (8x8 blocks with
// hash-distinct values; a gradient like CS4 is translation-degenerate for the
// GM RANSAC). Frame 1 source is frame 0 source shifted right 4 / down 2 luma
// pixels (2 / 1 chroma pixels), edge-clamped: the shift is inside the P2-5
// b64 ME fixture's 8x8 search window (+-4). The asymmetric shift makes the
// set_global_motion_field wmmat[0]/[1] swap observable.
//
// expected_rdo.txt carries four dtrace5 rows (appended after the dtrace4 rows,
// same layout as dtrace3/4): the candidate descriptors (now including the
// injected GLOBALMV candidate with mv from gm_get_motion_vector_enc), the ME
// triple, the neighbour-derived contexts and the overlappable counts are the
// port driver's measured inputs; the fast costs and chosen index are the
// COMPILED-SVT svt_aom_inter_fast_cost over the echoed context with
// is_motion_mode_switchable = 0 (allow_warped 0). The replay test below pins
// the driver against those compiled-SVT numbers.
//
// GM path under test: P2-5 performGmDetection (gmEnabled=1 -> rc_me_allow_gm),
// gm_level 4 controls (MV_8x8 correspondence over the ME results,
// TRANSLATION..ROTZOOM search, 5 refinement steps, chess_rfn 1,
// rfn_early_exit 1, skip_identity 1), set_global_motion_field (TRANSLATION
// convert_to_trans_prec * 8192 + spec swap), GLOBALMV injection.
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

#include <pipeline.h>
#include <pixels.h>
#include <entropy.h>
#include <coding_loop_helpers.h>
#include <md_core.h>

#include "inter_decision.h"
#include "inter_grid_ctx.h"
#include "p3_10_dtrace9.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

constexpr std::uint32_t kCellQindex = 100;
constexpr std::uint32_t kP2FullLambda = 33847;
constexpr int kFixturesPad = 16;

void fillHashBlocks(pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
    for (int by = 0; by < 8; ++by)
        for (int bx = 0; bx < 8; ++bx)
            for (int yy = 0; yy < 8; ++yy)
                for (int xx = 0; xx < 8; ++xx) {
                    const int h = (bx * 37 + by * 91 + bx * by * 13 + 29 + 17) & 0x7FF;
                    y.at(bx * 8 + xx, by * 8 + yy) = static_cast<std::uint8_t>(40 + (h * 53) % 190);
                }
    for (int by = 0; by < 4; ++by)
        for (int bx = 0; bx < 4; ++bx)
            for (int yy = 0; yy < 8; ++yy)
                for (int xx = 0; xx < 8; ++xx) {
                    const int h = (bx * 41 + by * 83 + bx * by * 7 + 31 + 23) & 0x7FF;
                    const std::uint8_t val = static_cast<std::uint8_t>(30 + (h * 47) % 200);
                    u.at(bx * 8 + xx, by * 8 + yy) = val;
                    v.at(bx * 8 + xx, by * 8 + yy) = static_cast<std::uint8_t>(255 - val);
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

struct GmFixture {
    pixels::Plane srcY{64, 64, 8}, srcU{32, 32, 8}, srcV{32, 32, 8};
    pixels::Plane f0Y{64, 64, kFixturesPad}, f0U{32, 32, kFixturesPad}, f0V{32, 32, kFixturesPad};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    GmFixture() {
        fillHashBlocks(srcY, srcU, srcV);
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
        extendBorders16(f0Y);
        extendBorders16(f0U);
        extendBorders16(f0V);
        // Frame 1 source = frame 0 source shifted right 4 / down 2 (chroma
        // 2 / 1), edge-clamped.
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const int rx = x >= 4 ? x - 4 : 0;
                const int ry = y >= 2 ? y - 2 : 0;
                s1Y.at(x, y) = srcY.at(rx, ry);
            }
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const int rx = x >= 2 ? x - 2 : 0;
                const int ry = y >= 1 ? y - 1 : 0;
                s1U.at(x, y) = srcU.at(rx, ry);
                s1V.at(x, y) = srcV.at(rx, ry);
            }
        ok = true;
    }
};

pipeline::InterDecisionInput makeGmInput(const GmFixture& fx, int enableGm) {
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
    in.enableGm = static_cast<std::uint8_t>(enableGm);
    in.gmRefY = &fx.srcY.at(0, 0);
    in.gmRefStrideY = static_cast<std::uint32_t>(fx.srcY.stride());
    return in;
}

// --- dtrace5 row parsing (same layout as dtrace3/4) -------------------------
struct Dt5Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr;
    std::uint64_t lumaDist;
};
struct Dt5Row {
    int leaf;
    std::uint64_t lambda;
    int numCands;
    int meMv, meFpMv;
    std::uint32_t meSad;
    int modeCtx, refMvCount, ov;
    int refMvWeight[4];
    int neighborsRefCounts[8];
    Dt5Cand cands[8];
    int chosen;
    std::uint64_t costs[8];
};

std::vector<Dt5Row> loadDtrace5Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "cannot open " << path);
    std::vector<Dt5Row> out;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "dtrace5") continue;
        Dt5Row r{};
        ss >> r.leaf >> r.lambda >> r.numCands >> r.meMv >> r.meFpMv >> r.meSad >> r.modeCtx >>
            r.refMvCount >> r.ov;
        for (int i = 0; i < 4; ++i) ss >> r.refMvWeight[i];
        for (int i = 0; i < 8; ++i) ss >> r.neighborsRefCounts[i];
        REQUIRE(r.numCands <= 8);
        for (int i = 0; i < r.numCands; ++i) {
            Dt5Cand& c = r.cands[i];
            ss >> c.mode >> c.rf0 >> c.rf1 >> c.mv0 >> c.pred0 >> c.drl >> c.mm >> c.npr >> c.lumaDist;
        }
        ss >> r.chosen;
        for (int i = 0; i < r.numCands; ++i) ss >> r.costs[i];
        out.push_back(r);
    }
    return out;
}

}  // namespace

TEST_CASE("P2-14a grid driver vs dtrace5 rows: GLOBALMV list, GM model, costs, chosen leaves") {
    const std::vector<Dt5Row> rows = loadDtrace5Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace5 rows in expected_rdo.txt, got " << rows.size());

    const GmFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeGmInput(fx, 1), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);

    // GM oracle: estimate (-4,-2) px = wmmat (-262144,-131072) -> the
    // set_global_motion_field swap writes header wmmat (-131072,-262144) so
    // the spec-reversed gm MV is (-32,-16) in 1/8-px.
    CHECK((int)gd.gmApplied == 1);
    CHECK(gd.gmWmtype == 1 /* TRANSLATION */);
    CHECK(gd.gmEstWmtype == 1);
    static const std::int32_t kAimEst[6] = {-262144, -131072, 65536, 0, 0, 65536};
    static const std::int32_t kAimGm[6] = {-131072, -262144, 65536, 0, 0, 65536};
    for (int k = 0; k < 6; ++k) {
        CHECK_MESSAGE(gd.gmEstWmmat[k] == kAimEst[k], "est wmmat " << k);
        CHECK_MESSAGE(gd.gmWmmat[k] == kAimGm[k], "field wmmat " << k);
    }
    CHECK(gd.gmCorrespondences == 64);
    CHECK(gd.gmRefSad == 153960);

    static const int kAimMode[4] = {15 /* GLOBALMV */, 13 /* NEARESTMV */, 13, 13};
    static const std::int16_t kAimMvx[4] = {-32, -32, -32, -32};
    static const std::int16_t kAimMvy[4] = {-16, -16, -16, -16};
    static const int kAimChosen[4] = {2, 0, 0, 0};

    for (std::uint32_t li = 0; li < 4; ++li) {
        const Dt5Row& r = rows[li];
        const pipeline::InterGridLeafDecision& l = gd.leaves[li];
        const pipeline::InterDecisionTrace& t = l.trace;

        CHECK_MESSAGE(r.leaf == (int)li, "row order leaf " << li);
        CHECK_MESSAGE(r.lambda == kP2FullLambda, "leaf " << li << " lambda");
        CHECK_MESSAGE(l.leafIndex == li, "leaf index");
        CHECK_MESSAGE(t.numCands == r.numCands, "leaf " << li << " numCands got " << t.numCands
                                                               << " want " << r.numCands);
        CHECK_MESSAGE(t.meMv == r.meMv, "leaf " << li << " meMv");
        CHECK_MESSAGE(t.meFpMv == r.meFpMv, "leaf " << li << " meFpMv");
        CHECK_MESSAGE(t.meSad == r.meSad, "leaf " << li << " meSad");
        CHECK_MESSAGE((int)l.modeCtx == r.modeCtx, "leaf " << li << " modeCtx");
        CHECK_MESSAGE((int)l.refMvCount == r.refMvCount, "leaf " << li << " refMvCount");
        CHECK_MESSAGE((int)l.blk.overlappable_neighbors == r.ov, "leaf " << li << " overlappable");
        for (int k = 0; k < 4; ++k)
            CHECK_MESSAGE(l.refMvWeight[k] == r.refMvWeight[k], "leaf " << li << " stack weight " << k);
        for (int k = 0; k < 8; ++k)
            CHECK_MESSAGE((int)l.neighborsRefCounts[k] == r.neighborsRefCounts[k],
                          "leaf " << li << " ref count " << k);
        for (int c = 0; c < r.numCands && c < (int)t.numCands; ++c) {
            const pipeline::InterDecisionCand& ac = t.cands[c];
            const Dt5Cand& ec = r.cands[c];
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
        DT9_CHECK((int)(13 + li), "E", (int)li, t);

        // Chosen leaf oracle: TL GLOBALMV, TR/BL/BR NEARESTMV; all at the
        // global MV (-32,-16); SIMPLE; single-ref LAST.
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)l.blk.block_mi.motion_mode == 0);
        CHECK(l.blk.block_mi.ref_frame[0] == 1);
        CHECK(l.blk.block_mi.ref_frame[1] == -1);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)t.chosenIndex == kAimChosen[li]);
        CHECK((int)l.blk.numProjRef == 0);
    }

    // TL: the injected GLOBALMV candidate (mode 15, mv = global MV, pred 0)
    // beats its NEWMV twin at the SAME MV on the MV rate (equal distortion).
    {
        const pipeline::InterGridLeafDecision& tl = gd.leaves[0];
        CHECK(tl.trace.numCands == 3);
        CHECK(tl.trace.cands[0].mode == 13);
        CHECK(tl.trace.cands[1].mode == 16);
        CHECK(tl.trace.cands[2].mode == 15);
        CHECK(tl.trace.cands[1].mv[0] == tl.trace.cands[2].mv[0]);
        CHECK(tl.trace.cands[1].lumaFastDist == tl.trace.cands[2].lumaFastDist);
        CHECK(tl.trace.cands[2].fastCost < tl.trace.cands[1].fastCost);
    CHECK(tl.trace.chosenCost == tl.trace.cands[2].fullCost);
    }
    // TR/BL/BR: NEARESTMV at the same global MV beats GLOBALMV on the zeromv
    // symbol rate (equal distortion).
    for (int li = 1; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK(ld.trace.numCands == 2);
        CHECK(ld.trace.cands[0].mode == 13);
        CHECK(ld.trace.cands[1].mode == 15);
        CHECK(ld.trace.cands[0].mv[0] == ld.trace.cands[1].mv[0]);
        CHECK(ld.trace.cands[0].lumaFastDist == ld.trace.cands[1].lumaFastDist);
        CHECK(ld.trace.cands[0].fastCost < ld.trace.cands[1].fastCost);
    CHECK(ld.trace.chosenCost == ld.trace.cands[0].fullCost);
    }
}

// Discriminator: enableGm = 0 turns off performGmDetection/GM estimation, so
// the model stays IDENTITY, skip_identity drops GLOBALMV, and the TL leaf
// falls back to NEWMV at the same ME MV; TR/BL/BR keep NEARESTMV (the MV is
// inherited from TL's NEWMV).
TEST_CASE("P2-14a GM toggle: enableGm=0 drops GLOBALMV and moves TL to NEWMV") {
    const GmFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision off{};
    pipeline::InterGridDecision on{};
    REQUIRE(pipeline::decideInterGrid2x2(makeGmInput(fx, 0), &off) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeGmInput(fx, 1), &on) == 0);
    REQUIRE(off.numLeaves == 4);
    REQUIRE(on.numLeaves == 4);

    CHECK((int)off.gmApplied == 0);
    CHECK(off.gmWmtype == 0);
    CHECK(off.gmCorrespondences == 0);
    CHECK((int)off.gmEstWmtype == 0);
    CHECK((int)on.gmApplied == 1);
    CHECK(on.gmWmtype == 1);

    // Off: no GLOBALMV candidate anywhere; TL has the NEARESTMV + NEWMV pair,
    // TR/BL/BR only the inherited NEARESTMV.
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& l = off.leaves[li];
        for (std::uint32_t ci = 0; ci < l.trace.numCands; ++ci)
            CHECK(l.trace.cands[ci].mode != 15);
        CHECK((int)l.trace.numCands == (li == 0 ? 2 : 1));
    }
    CHECK((int)off.leaves[0].trace.cands[0].mode == 13);
    CHECK((int)off.leaves[0].trace.cands[1].mode == 16);
    CHECK((int)off.leaves[0].blk.block_mi.mode == 16);
    CHECK((int)off.leaves[0].trace.chosenIndex == 1);
    CHECK((int)(std::int16_t)off.leaves[0].blk.block_mi.mv[0][0] == -32);
    CHECK((int)(std::int16_t)off.leaves[0].blk.block_mi.mv[0][1] == -16);
    for (int li = 1; li < 4; ++li) {
        CHECK((int)off.leaves[li].blk.block_mi.mode == 13);
        CHECK((int)(std::int16_t)off.leaves[li].blk.block_mi.mv[0][0] == -32);
        CHECK((int)(std::int16_t)off.leaves[li].blk.block_mi.mv[0][1] == -16);
    }
    // On: the same TL leaf chooses GLOBALMV (mode 15) at the same MV.
    CHECK((int)on.leaves[0].blk.block_mi.mode == 15);
    CHECK((int)on.leaves[0].trace.chosenIndex == 2);
    CHECK((int)on.leaves[0].trace.numCands == 3);
    CHECK((int)off.leaves[0].trace.cands[1].mv[0] == on.leaves[0].trace.cands[2].mv[0]);
}

// P4-12m: the encoder's ref-MV stack must fill the unused nearest/near slots
// with the global MV, exactly like the decoder's setup_ref_mv_list (aom
// mvref_common.c lines 776-784) and the reference encoder's scan_row_col_light
// (adaptive_mv_pred.c lines 644-646). A fresh 64x64 tile has no neighbours, so
// stack count is zero; without the fill the encoder's NEARESTMV candidate would
// carry MV (0,0) while the decoder derives the global MV for the same symbol.
TEST_CASE("P4-12m: gridAmvp fills empty LAST MV slots with the global MV") {
    std::vector<motion::amvp::MbModeInfo> cells(256);
    std::vector<motion::amvp::MbModeInfo*> rows(16);
    for (int r = 0; r < 16; ++r) rows[(std::size_t)r] = &cells[(std::size_t)r * 16];
    pipeline::gridctx::GridAmvpInput gi{};
    gi.grid = rows.data();
    gi.miRows = 16;
    gi.miCols = 16;
    gi.miStride = 16;
    gi.miRow = 0;
    gi.miCol = 0;
    gi.leafMi = 16;
    gi.bsize = (int)motion::amvp::BLOCK_64X64;
    gi.blkOrgX = 0;
    gi.blkOrgY = 0;
    gi.sbSize = (int)motion::amvp::BLOCK_64X64;
    gi.allowHighPrecisionMv = 1;
    // Identity model: empty stack slots stay zero.
    pipeline::gridctx::GridAmvpOutput id{};
    pipeline::gridctx::gridAmvp(gi, &id);
    CHECK((int)id.count[motion::amvp::kLastFrame] == 0);
    CHECK((int)id.stack[motion::amvp::kLastFrame][0].this_mv.x == 0);
    CHECK((int)id.stack[motion::amvp::kLastFrame][0].this_mv.y == 0);
    // Translation +4/+2 luma px: field wmmat (131072, 262144) -> global MV
    // (32, 16) in the decoder's MV units.
    gi.gmWmtype = (int)motion::amvp::TRANSLATION;
    gi.gmWmmat[0] = 131072;
    gi.gmWmmat[1] = 262144;
    gi.gmWmmat[2] = 65536;
    gi.gmWmmat[5] = 65536;
    pipeline::gridctx::GridAmvpOutput gm{};
    pipeline::gridctx::gridAmvp(gi, &gm);
    CHECK((int)gm.count[motion::amvp::kLastFrame] == 0);
    CHECK((int)gm.stack[motion::amvp::kLastFrame][0].this_mv.x == 32);
    CHECK((int)gm.stack[motion::amvp::kLastFrame][0].this_mv.y == 16);
}
