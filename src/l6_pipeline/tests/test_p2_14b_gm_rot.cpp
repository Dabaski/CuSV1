// P2-14b: ROTZOOM global motion + GLOBALMV shear-quad decision rows
// (artifact E2 cell).
//
// Fixture: frame 0 is the artifact-E deterministic 8x8-block hash texture;
// frame 1 source is that source rotated 6 degrees about the frame centre
// (luma (32,32), chroma (16,16)) and bilinearly resampled, so the local
// motion is non-translational and the GM RANSAC (gm_level 4: TRANSLATION..
// ROTZOOM) selects ROTZOOM and refines it. The resulting GLOBALMV model has
// non-zero shear: each leaf's GLOBALMV MV comes from the shear quad evaluated
// at the leaf centre (gm_get_motion_vector_enc), and the decision luma
// distortion is the warp prediction through predictInjected's shear gate.
//
// expected_rdo.txt carries one `gmrot` row (the frame-level ROTZOOM
// conversion outcome: applied/wmtype/estWmtype/correspondences/refSad and
// est == field wmmat) plus four `dtrace6` rows (same layout as dtrace5: the
// candidate descriptors, luma distortions, ME triple, neighbour-derived
// contexts and overlappable counts are the port driver's measured inputs; the
// fast costs and chosen index are the COMPILED-SVT svt_aom_inter_fast_cost
// over the echoed context with is_motion_mode_switchable = 0, allow_warped 0;
// at IFS_OFF the compiled fast cost does not read the GM model). The replay
// test below pins the driver against those compiled-SVT numbers.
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

struct GmRotFixture {
    pixels::Plane srcY{64, 64, 8}, srcU{32, 32, 8}, srcV{32, 32, 8};
    pixels::Plane f0Y{64, 64, kFixturesPad}, f0U{32, 32, kFixturesPad}, f0V{32, 32, kFixturesPad};
    pixels::Plane s1Y{64, 64, 8}, s1U{32, 32, 8}, s1V{32, 32, 8};
    bool ok{false};

    GmRotFixture() {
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
        const double kDeg = 6.0;
        const double rad = kDeg * 3.14159265358979323846 / 180.0;
        const double cs = std::cos(rad), sn = std::sin(rad);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const double dx = x - 32.0, dy = y - 32.0;
                s1Y.at(x, y) = rotSample(srcY, cs * dx + sn * dy + 32.0, -sn * dx + cs * dy + 32.0);
            }
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const double dx = x - 16.0, dy = y - 16.0;
                const double rx = cs * dx + sn * dy + 16.0;
                const double ry = -sn * dx + cs * dy + 16.0;
                s1U.at(x, y) = rotSample(srcU, rx, ry);
                s1V.at(x, y) = rotSample(srcV, rx, ry);
            }
        ok = true;
    }
};

pipeline::InterDecisionInput makeGmRotInput(const GmRotFixture& fx, int enableGm = 1) {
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

// --- gmrot / dtrace6 row parsing ---------------------------------------------
struct GmRotRow {
    int applied, wmtype, estWmtype;
    int corr;
    std::int64_t refSad;
    std::int32_t estWmmat[6];
    std::int32_t fieldWmmat[6];
};

struct Dt6Cand {
    int mode, rf0, rf1, mv0, pred0, drl, mm, npr;
    std::uint64_t lumaDist;
};
struct Dt6Row {
    int leaf;
    std::uint64_t lambda;
    int numCands;
    int meMv, meFpMv;
    std::uint32_t meSad;
    int modeCtx, refMvCount, ov;
    int refMvWeight[4];
    int neighborsRefCounts[8];
    Dt6Cand cands[8];
    int chosen;
    std::uint64_t costs[8];
};

std::vector<Dt6Row> loadDtrace6Rows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "cannot open " << path);
    std::vector<Dt6Row> out;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "dtrace6") continue;
        Dt6Row r{};
        ss >> r.leaf >> r.lambda >> r.numCands >> r.meMv >> r.meFpMv >> r.meSad >> r.modeCtx >>
            r.refMvCount >> r.ov;
        for (int i = 0; i < 4; ++i) ss >> r.refMvWeight[i];
        for (int i = 0; i < 8; ++i) ss >> r.neighborsRefCounts[i];
        REQUIRE(r.numCands <= 8);
        for (int i = 0; i < r.numCands; ++i) {
            Dt6Cand& c = r.cands[i];
            ss >> c.mode >> c.rf0 >> c.rf1 >> c.mv0 >> c.pred0 >> c.drl >> c.mm >> c.npr >> c.lumaDist;
        }
        ss >> r.chosen;
        for (int i = 0; i < r.numCands; ++i) ss >> r.costs[i];
        out.push_back(r);
    }
    return out;
}

bool loadGmrotRow(GmRotRow* out) {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream in(path);
    if (!in.good()) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok != "gmrot") continue;
        ss >> out->applied >> out->wmtype >> out->estWmtype >> out->corr >> out->refSad;
        for (int k = 0; k < 6; ++k) ss >> out->estWmmat[k];
        for (int k = 0; k < 6; ++k) ss >> out->fieldWmmat[k];
        return true;
    }
    return false;
}

// Independent transcription of the spec's non-translation GLOBALMV MV
// derivation (gm_get_motion_vector_enc / gm_get_motion_vector), used to pin
// the shear-quad MVs from the row's field model: for a non-IDENTITY,
// non-TRANSLATION model at block centre (x,y),
//   xc = (wmmat[2] - 1<<16) * x + wmmat[3] * y + wmmat[0]
//   yc = wmmat[4] * x + (wmmat[5] - 1<<16) * y + wmmat[1]
//   mv.x = convert_to_trans_prec(allow_hp=1, xc), mv.y = ... (round to 1/8 px).
std::int16_t transPrecHp1(int coor) {
    if (coor < 0) return (std::int16_t)(-(((-coor) + 4096) >> 13));
    return (std::int16_t)((coor + 4096) >> 13);
}

}  // namespace

TEST_CASE("P2-14b grid driver vs gmrot+dtrace6 rows: ROTZOOM model, shear-quad GLOBALMV, costs") {
    const std::vector<Dt6Row> rows = loadDtrace6Rows();
    REQUIRE_MESSAGE(rows.size() == 4, "expected 4 dtrace6 rows in expected_rdo.txt, got " << rows.size());
    GmRotRow gr{};
    REQUIRE_MESSAGE(loadGmrotRow(&gr), "gmrot row missing from expected_rdo.txt");

    const GmRotFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision gd{};
    REQUIRE(pipeline::decideInterGrid2x2(makeGmRotInput(fx, 1), &gd) == 0);
    REQUIRE(gd.numLeaves == 4);

    // --- gmrot row: frame-level ROTZOOM conversion outcome -------------------
    CHECK((int)gd.gmApplied == gr.applied);
    CHECK(gd.gmWmtype == gr.wmtype);
    CHECK(gd.gmEstWmtype == gr.estWmtype);
    CHECK(gd.gmCorrespondences == gr.corr);
    CHECK(gd.gmRefSad == gr.refSad);
    for (int k = 0; k < 6; ++k) {
        CHECK_MESSAGE(gd.gmEstWmmat[k] == gr.estWmmat[k], "est wmmat " << k);
        CHECK_MESSAGE(gd.gmWmmat[k] == gr.fieldWmmat[k], "field wmmat " << k);
        // ROTZOOM classification + estimate == field (no TRANSLATION swap).
        CHECK(gd.gmEstWmmat[k] == gd.gmWmmat[k]);
    }
    CHECK(gd.gmWmtype == 2 /* ROTZOOM */);
    CHECK(gd.gmWmmat[2] == gd.gmWmmat[5]);
    CHECK(gd.gmWmmat[4] == -gd.gmWmmat[3]);
    CHECK(gd.gmWmmat[0] != 0);
    CHECK(gd.gmWmmat[1] != 0);
    CHECK(gd.gmWmmat[3] != 0);
    // Header quantization round-trip (AV1 spec write_global_motion_params ->
    // read_global_motion_params): alpha terms are written at 15-bit precision
    // (>> 1) and ROTZOOM translation terms at GM_TRANS_PREC_BITS=6 (>> 10);
    // the 6-degree model is exactly representable, so the decoder reconstructs
    // the field wmmat bit-for-bit (and warps with the same model).
    for (int k = 0; k < 2; ++k) {
        const std::int32_t w = gd.gmWmmat[k];
        CHECK(((w >> 10) << 10) == w);
    }
    for (int k = 2; k < 6; ++k) {
        const std::int32_t w = gd.gmWmmat[k];
        CHECK(((w >> 1) << 1) == w);
    }

    static const int kAimMode[4] = {15 /* GLOBALMV */, 15, 15, 15};
    static const std::int16_t kAimMvx[4] = {-15, -15, 12, 12};
    static const std::int16_t kAimMvy[4] = {15, -12, 15, -12};
    static const int kAimChosen[4] = {2, 2, 2, 2};

    for (std::uint32_t li = 0; li < 4; ++li) {
        const Dt6Row& r = rows[li];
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
        for (int k = 0; k < 4; ++k)
            CHECK_MESSAGE(l.refMvWeight[k] == r.refMvWeight[k], "leaf " << li << " stack weight " << k);
        for (int k = 0; k < 8; ++k)
            CHECK_MESSAGE((int)l.neighborsRefCounts[k] == r.neighborsRefCounts[k],
                          "leaf " << li << " ref count " << k);
        for (int c = 0; c < r.numCands && c < (int)t.numCands; ++c) {
            const pipeline::InterDecisionCand& ac = t.cands[c];
            const Dt6Cand& ec = r.cands[c];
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
        DT9_CHECK((int)(17 + li), "E2", (int)li, t);

        // Chosen leaf oracle: every leaf picks its GLOBALMV candidate (mode 15,
        // candidate index 2), SIMPLE, single-ref LAST, at the shear-quad MV.
        CHECK((int)l.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)l.blk.block_mi.motion_mode == 0);
        CHECK(l.blk.block_mi.ref_frame[0] == 1);
        CHECK(l.blk.block_mi.ref_frame[1] == -1);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)l.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)t.chosenIndex == kAimChosen[li]);
        CHECK((int)l.blk.numProjRef == 0);
        // The GLOBALMV candidate's MV equals the leaf's chosen MV.
        CHECK(t.cands[2].mode == 15);
        CHECK(t.cands[2].mv[0] == t.cands[t.chosenIndex].mv[0]);
        // The shear-gate warp prediction beats every single-translation
        // candidate on luma distortion by a wide margin.
        CHECK(t.cands[2].lumaFastDist < t.cands[1].lumaFastDist);
        CHECK(t.cands[2].lumaFastDist < t.cands[0].lumaFastDist);
        CHECK(t.cands[2].fastCost < t.cands[1].fastCost);
        CHECK(t.cands[2].fastCost < t.cands[0].fastCost);

        // Shear-quad transcription: derive the GLOBALMV MV independently from
        // the gmrot field wmmat at this leaf's block centre (miCol/miRow =
        // (0,0),(8,0),(0,8),(8,8); BLOCK_32X32 centre = mi*4 + 15).
        const int miCol = (li % 2) * 8, miRow = (li / 2) * 8;
        const int x = miCol * 4 + 15, y = miRow * 4 + 15;
        const std::int32_t* m = gr.fieldWmmat;
        const int xc = (m[2] - (1 << 16)) * x + m[3] * y + m[0];
        const int yc = m[4] * x + (m[5] - (1 << 16)) * y + m[1];
        const std::int16_t mvx = transPrecHp1(xc);
        const std::int16_t mvy = transPrecHp1(yc);
        CHECK_MESSAGE((int)mvx == (int)kAimMvx[li], "leaf " << li << " transcribed mv x");
        CHECK_MESSAGE((int)mvy == (int)kAimMvy[li], "leaf " << li << " transcribed mv y");
        const std::int32_t candMvx = (std::int32_t)(std::int16_t)(t.cands[2].mv[0] & 0xFFFF);
        const std::int32_t candMvy = (std::int32_t)(std::int16_t)((t.cands[2].mv[0] >> 16) & 0xFFFF);
        CHECK(candMvx == (int)mvx);
        CHECK(candMvy == (int)mvy);
    }
}

// Discriminator: enableGm = 0 turns off performGmDetection/GM estimation, so
// the model stays IDENTITY, skip_identity drops the GLOBALMV candidates, and
// the TL leaf falls back to NEWMV; the shear-gate GLOBALMV path disappears.
TEST_CASE("P2-14b GM toggle: enableGm=0 drops ROTZOOM/GLOBALMV and TL chooses NEWMV") {
    const GmRotFixture fx;
    REQUIRE(fx.ok);
    pipeline::InterGridDecision off{};
    pipeline::InterGridDecision on{};
    REQUIRE(pipeline::decideInterGrid2x2(makeGmRotInput(fx, 0), &off) == 0);
    REQUIRE(pipeline::decideInterGrid2x2(makeGmRotInput(fx, 1), &on) == 0);
    REQUIRE(off.numLeaves == 4);
    REQUIRE(on.numLeaves == 4);

    CHECK((int)off.gmApplied == 0);
    CHECK(off.gmWmtype == 0);
    CHECK(off.gmEstWmtype == 0);
    CHECK(off.gmCorrespondences == 0);
    CHECK(off.gmRefSad == 0);
    CHECK((int)on.gmApplied == 1);
    CHECK(on.gmWmtype == 2);
    CHECK((int)off.leaves[0].blk.block_mi.mode == 16 /* NEWMV */);
    CHECK((int)off.leaves[0].trace.chosenIndex == 1);
    CHECK((int)off.leaves[0].trace.numCands == 2);
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& l = off.leaves[li];
        for (std::uint32_t ci = 0; ci < l.trace.numCands; ++ci) {
            CHECK(l.trace.cands[ci].mode != 15);
            CHECK(l.trace.cands[ci].mode != 23);
        }
    }
    // On: all four leaves add the GLOBALMV candidate and choose it.
    for (int li = 0; li < 4; ++li) {
        CHECK((int)on.leaves[li].blk.block_mi.mode == 15);
        CHECK((int)on.leaves[li].trace.chosenIndex == 2);
        CHECK((int)on.leaves[li].trace.numCands == 3);
        CHECK(on.leaves[li].trace.cands[2].mode == 15);
    }
}
