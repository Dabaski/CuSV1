// P2-12b: artifact C - the multi-reference + compound three-frame stream.
//
// encodeSearchedInterCompoundFrame composes:
//   frame 0 = CS4 S=32 keyframe walk (refreshed into slot 0);
//   frame 1 = searched single-ref LAST decision over frame 0's recon (the
//             artifact-A cell: NEWMV, mv (4,-32), predmv (0,0), drl 0) with the
//             v5 header (refresh 0x02, reference_mode SELECT, hp 1);
//   frame 2 = multi-ref + compound decision over the ref list
//             {LAST=r1 slot 1, BWDREF=f0 slot 0, LAST+BWDREF} (reference_mode
//             SELECT, masked compound on, jnt comp off) where the source is the
//             50/50 average of the two recons: the chosen block is
//             NEAREST_NEARESTMV compound AVERAGE on LAST+BWDREF at MV
//             (0,0)/(0,0) (chosen index 2, dist 0); the DIFFWTD candidates
//             (indices 3/5, group 1) are injected, searched by the l17
//             pickInterinterMask and fast-costed in the same trace;
//   TU      = assembleThreeFrameTUv5 (TD + SPS(multi, masked=1) + key OBU +
//             TD + inter1 OBU + TD + inter2 OBU).
//
// Three-way identity:
//  (1) the driver's TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_compound.obu;
//  (2) the driver's frame-2 decision trace == the G2 `cmp 16` row
//      (tools/golden_gen/expected_rdo.txt Section 15): the candidates, their
//      luma fast distortions, and the compiled-SVT fast costs / luma / chroma
//      rates (the row's outputs come from compiled SVT, the driver's from the
//      port; equality is the parity check), with chosen index 2;
//  (3) the driver's frame-2 recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_compound_recon.raw
//      (6,144 B), which tools/verify_decode4.ps1 -InterSearchC 64 compares the
//      decoded frame-2 planes against; decoded frame 1 is compared there
//      against the artifact-A recon raw (byte-identical frame-1 walk) and
//      frame 0 against the ecs432 gate lines.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Include order: pipeline.h pulls intra.h before its rdlite.h -> rate_est.h
// macros, so it parses first; inter_decision.h follows.
#include <pipeline.h>
#include <bitstream.h>
#include <inter_decision.h>
#include <pixels.h>
#include <forced_inter_driver.h>
#include "inter_prediction_adapter.h"

namespace {

bool readFileBytes(const std::string& relPath, std::vector<unsigned char>* out) {
    const std::string path = std::string(REPO_ROOT) + "/" + relPath;
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    const long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n < 0) { fclose(fp); return false; }
    out->resize((size_t)n);
    const size_t rd = n > 0 ? fread(out->data(), 1, (size_t)n, fp) : 0;
    fclose(fp);
    return rd == (size_t)n;
}

// P4-3b re-baseline aid (P2_DUMP_GM precedent): dump a file when the env var
// names a non-empty path.
void dumpIfEnv(const char* env, const void* data, size_t n) {
    char* v = nullptr;
    size_t vn = 0;
    _dupenv_s(&v, &vn, env);
    if (v != nullptr && vn > 1) {
        FILE* fp = nullptr;
        if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
            if (n > 0) fwrite(data, 1, n, fp);
            fclose(fp);
        }
    }
    free(v);
}

void dumpRecon6144IfEnv(const char* env, const pixels::Plane& y, const pixels::Plane& u,
                        const pixels::Plane& v) {
    std::vector<unsigned char> raw(6144, 0);
    for (int yy = 0; yy < 64; ++yy)
        for (int xx = 0; xx < 64; ++xx) raw[(size_t)yy * 64 + xx] = y.at(xx, yy);
    for (int yy = 0; yy < 32; ++yy)
        for (int xx = 0; xx < 32; ++xx) {
            raw[4096 + (size_t)yy * 32 + xx] = u.at(xx, yy);
            raw[5120 + (size_t)yy * 32 + xx] = v.at(xx, yy);
        }
    dumpIfEnv(env, raw.data(), raw.size());
}

std::vector<std::string> loadCmpRow(const char* prefix) {
    std::ifstream in(std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt");
    REQUIRE(in.good());
    std::string line;
    const std::string p = prefix;
    while (std::getline(in, line)) {
        if (line.rfind(p, 0) != 0) continue;
        std::istringstream is(line);
        std::vector<std::string> t;
        std::string tok;
        while (is >> tok) t.push_back(tok);
        return t;
    }
    return {};
}

std::vector<std::string> loadCmp16Row() { return loadCmpRow("cmp 16 "); }

std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return (std::int64_t)std::strtoll(t[i].c_str(), nullptr, 10);
}
std::uint64_t tokU(const std::vector<std::string>& t, std::size_t i) {
    return (std::uint64_t)std::strtoull(t[i].c_str(), nullptr, 10);
}

}  // namespace

TEST_CASE("P2-12b artifact C: multi-ref + compound 3-frame TU == artifact; trace == cmp 16; recon == raw") {
    // The CS4 S=32 fixture (same as artifact A / the ecs432 keyframe fixture).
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

    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r2Y(64, 64, 8), r2U(32, 32, 8), r2V(32, 32, 8);
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterCompoundFrame(
        tu.data(), (std::uint32_t)tu.size(), srcY, srcU, srcV, &r2Y, &r2U, &r2V);
    REQUIRE(tuSize > 0);
    dumpIfEnv("P2_DUMP_C", tu.data(), tuSize);
    dumpRecon6144IfEnv("P2_DUMP_C_RAW", r2Y, r2U, r2V);

    // (1) the driver's TU == the committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_compound.obu",
                          &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) the driver's frame-2 decision trace vs the compiled-SVT G2 row.
    const std::vector<std::string> row = loadCmp16Row();
    REQUIRE(row.size() == 178);
    CHECK_EQ((int)tokI(row, 1), 16);
    CHECK_EQ((int)tokI(row, 25), 12);  // BLOCK_64X64
    CHECK_EQ((int)tokI(row, 23), 1);   // enable_masked_compound
    CHECK_EQ((int)tokI(row, 24), 0);   // enable_jnt_comp
    const std::uint32_t nc = (std::uint32_t)tokI(row, 44);
    REQUIRE(nc == 7u);

    // The direct driver trace over the same frames (the l19 driver pins the
    // chosen block inside; this re-runs the decision to compare the full
    // candidate list against the compiled-SVT row).
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane r1Y(64, 64, 8), r1U(32, 32, 8), r1V(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<unsigned char> keyTile(32768, 0), i1Tile(32768, 0);
    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(),
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &na0Y, &na0U,
                                 &na0V);
    REQUIRE(w0.pos > 0);
    REQUIRE(w0.pos <= keyTile.size());
    // border-extend f0 (the driver does this before frame 1's decision).
    {
        auto ext = [](pixels::Plane& p) {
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
        };
        ext(f0Y);
        ext(f0U);
        ext(f0V);
    }
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }
    pipeline::InterDecisionInput in1{};
    in1.srcY = &s1Y.at(0, 0);
    in1.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in1.srcU = &s1U.at(0, 0);
    in1.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in1.srcV = &s1V.at(0, 0);
    in1.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in1.refY = &f0Y.at(0, 0);
    in1.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in1.refU = &f0U.at(0, 0);
    in1.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in1.refV = &f0V.at(0, 0);
    in1.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in1.qindex = 100;
    in1.fullLambda = 33847u;
    in1.allowHighPrecisionMv = 1;
    in1.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk1{};
    // P4-3b: the direct walk carries the full-RD TX state so its frame-1 recon
    // matches the driver's (the frame-2 source is built from it).
    std::vector<pipeline::InterCarriedState> gridCarried(1);
    REQUIRE(pipeline::decideInterBlock64(in1, &blk1, nullptr, gridCarried.data()) == 1u);
    // reproduce the driver's frame-1 walk (same emission path as the driver).
    {
        // The multi-ref plan for frame 1: single LAST NEWMV mv (4,-32) pred
        // (0,0), drl 0 (the artifact-A cell).
        // (The driver itself already proved the walk; here we only need r1 for
        // the frame-2 source, so use the same encodeFrameInterQ call the driver
        // makes with a single-ref searched decision.)
        entropy::AomWriter w1{};
        w1.ec.buf = i1Tile.data();
        entropy::EcFrameContext fc1;
        entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
        std::memset(&na1Y, 0xFF, sizeof(na1Y));
        std::memset(&na1U, 0xFF, sizeof(na1U));
        std::memset(&na1V, 0xFF, sizeof(na1V));
        std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
        std::uint16_t e1Y[1] = {0}, e1U[1] = {0}, e1V[1] = {0};
        pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, r1Y, r1U, r1V, c1Y.data(),
                                    c1U.data(), c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y,
                                    &na1U, &na1V, &l19_encoder::interPredictAdapter, 64, &blk1);
        REQUIRE(w1.pos > 0);
        // the driver border-extends r1 before frame 2 (the subpel refinement
        // and the prediction read the reference padding).
        auto extR1 = [](pixels::Plane& p) {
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
        };
        extR1(r1Y);
        extR1(r1U);
        extR1(r1V);
    }
    pixels::Plane s2Y(64, 64, 8), s2U(32, 32, 8), s2V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            s2Y.at(x, y) = (std::uint8_t)((f0Y.at(x, y) + r1Y.at(x, y) + 1) >> 1);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s2U.at(x, y) = (std::uint8_t)((f0U.at(x, y) + r1U.at(x, y) + 1) >> 1);
            s2V.at(x, y) = (std::uint8_t)((f0V.at(x, y) + r1V.at(x, y) + 1) >> 1);
        }
    pipeline::InterDecisionInput in2{};
    in2.srcY = &s2Y.at(0, 0);
    in2.srcStrideY = static_cast<std::uint32_t>(s2Y.stride());
    in2.srcU = &s2U.at(0, 0);
    in2.srcStrideU = static_cast<std::uint32_t>(s2U.stride());
    in2.srcV = &s2V.at(0, 0);
    in2.srcStrideV = static_cast<std::uint32_t>(s2V.stride());
    in2.refY = &r1Y.at(0, 0);
    in2.refStrideY = static_cast<std::uint32_t>(r1Y.stride());
    in2.refU = &r1U.at(0, 0);
    in2.refStrideU = static_cast<std::uint32_t>(r1U.stride());
    in2.refV = &r1V.at(0, 0);
    in2.refStrideV = static_cast<std::uint32_t>(r1V.stride());
    in2.ref1Y = &f0Y.at(0, 0);
    in2.ref1StrideY = static_cast<std::uint32_t>(f0Y.stride());
    in2.ref1U = &f0U.at(0, 0);
    in2.ref1StrideU = static_cast<std::uint32_t>(f0U.stride());
    in2.ref1V = &f0V.at(0, 0);
    in2.ref1StrideV = static_cast<std::uint32_t>(f0V.stride());
    in2.multiRef = 1;
    in2.enableMaskedCompound = 1;
    in2.qindex = 100;
    in2.fullLambda = 33847u;
    in2.allowHighPrecisionMv = 1;
    in2.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk2{};
    pipeline::InterDecisionTrace tr2{};
    const std::uint32_t chosen2 = pipeline::decideInterCompoundBlock64(in2, &blk2, &tr2);
    REQUIRE(tr2.numCands == nc);
    REQUIRE(chosen2 == 2u);
    CHECK_EQ(tr2.chosenIndex, 2u);
    CHECK_EQ((int)blk2.block_mi.mode, 17);  // NEAREST_NEARESTMV
    CHECK_EQ((int)blk2.block_mi.ref_frame[0], 1);  // LAST
    CHECK_EQ((int)blk2.block_mi.ref_frame[1], 5);  // BWDREF
    CHECK_EQ((int)blk2.block_mi.mv[0][0], 0);
    CHECK_EQ((int)blk2.block_mi.mv[0][1], 0);
    CHECK_EQ((int)blk2.block_mi.mv[1][0], 0);
    CHECK_EQ((int)blk2.block_mi.mv[1][1], 0);
    CHECK_EQ((int)blk2.block_mi.comp_group_idx, 0);
    CHECK_EQ((int)blk2.block_mi.compound_idx, 1);
    CHECK_EQ((int)blk2.block_mi.interinter_type, 0);  // COMPOUND_AVERAGE

    std::size_t p = 45;
    for (std::uint32_t i = 0; i < nc; ++i, p += 15) {
        const pipeline::InterDecisionCand& c = tr2.cands[i];
        CHECK_EQ((std::int64_t)c.mode, tokI(row, p + 0));
        CHECK_EQ((std::int64_t)c.refFrame[0], tokI(row, p + 1));
        CHECK_EQ((std::int64_t)c.refFrame[1], tokI(row, p + 2));
        CHECK_EQ((std::int64_t)c.mv[0], tokI(row, p + 3));
        CHECK_EQ((std::int64_t)c.mv[1], tokI(row, p + 4));
        CHECK_EQ((std::int64_t)c.predMv[0], tokI(row, p + 5));
        CHECK_EQ((std::int64_t)c.predMv[1], tokI(row, p + 6));
        CHECK_EQ((std::int64_t)c.drlIndex, tokI(row, p + 7));
        CHECK_EQ((std::int64_t)c.compGroupIdx, tokI(row, p + 8));
        CHECK_EQ((std::int64_t)c.compoundIdx, tokI(row, p + 9));
        CHECK_EQ((std::int64_t)c.compoundType, tokI(row, p + 10));
        CHECK_EQ((std::int64_t)c.wedgeIndex, tokI(row, p + 11));
        CHECK_EQ((std::int64_t)c.maskType, tokI(row, p + 12));
        CHECK_EQ((std::int64_t)c.wedgeSign, tokI(row, p + 13));
        CHECK_EQ(c.lumaFastDist, tokU(row, p + 14));
    }
    std::size_t q = 45 + (std::size_t)nc * 15;
    for (std::uint32_t i = 0; i < nc; ++i, q += 4) {
        CHECK_EQ(tr2.cands[i].fastCost, tokU(row, q + 0));
        CHECK_EQ(tr2.cands[i].fastLumaRate, tokU(row, q + 1));
        CHECK_EQ(tr2.cands[i].fastChromaRate, tokU(row, q + 2));
    }
    // P3-10: the chosen cost is the full-RD full_cost (candidate 2's fast cost
    // 274,676 is pinned by cmp 16; the full-RD full_cost is 440,606).
    CHECK_EQ(tr2.chosenCost, 440606ULL);
    CHECK_EQ(tr2.chosenCost, tr2.cands[tr2.chosenIndex].fullCost);

    // (3) the driver's frame-2 recon == the committed raw (Y then U then V).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_compound_recon.raw", &raw));
    REQUIRE(raw.size() == 6144u);
    std::size_t k = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) CHECK_EQ((unsigned)r2Y.at(x, y), (unsigned)raw[k++]);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) CHECK_EQ((unsigned)r2U.at(x, y), (unsigned)raw[k++]);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) CHECK_EQ((unsigned)r2V.at(x, y), (unsigned)raw[k++]);
    CHECK(k == 6144u);
}

// ===========================================================================
// P2-12d: artifact C2 - the decoded masked-compound three-frame stream.
// ===========================================================================
// encodeSearchedInterMaskedFrame is artifact C with the frame-2 source built
// as the DIFFWTD_38 masked blend of the two references (r1 = LAST, f0 =
// BWDREF) instead of their 50/50 average. The group-1 candidates then win:
//   candidate 3 = NEAREST_NEARESTMV LAST+BWDREF at MV (0,0)/(0,0),
//                 comp_group_idx 1, COMPOUND_DIFFWTD (type 3),
//                 mask_type 0 (DIFFWTD_38);
// so frame 2's tile carries comp_group_idx = 1 and the diffwtd mask literal
// through the real l7 writeCompoundMode, and the decoder rebuilds the mask
// from the two reference predictions. The WEDGE branch of the compound-type
// symbol is not signalable at 64x64 (is_interinter_compound_used(COMPOUND_WEDGE,
// BLOCK_64X64) is false): at this geometry the masked compound type is always
// DIFFWTD, so the emitted group-1 symbols are comp_group_idx and the mask
// literal; wedge's compound_type/wedge_idx/sign remain covered by the l7
// writer tests and the G2 cmp rows at 32x32/8x8.
//
// Three-way identity:
//  (1) the driver's TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_masked.obu;
//  (2) the driver's frame-2 decision trace == the G2 `cmp 17` row
//      (tools/golden_gen/expected_rdo.txt Section 15): candidates, luma fast
//      distortions, compiled-SVT fast costs / rates, chosen index 3;
//  (3) the driver's frame-2 recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_masked_recon.raw
//      (6,144 B), decoded 1:1 by tools/verify_decode4.ps1 -InterSearchM 64.
TEST_CASE("P2-12d artifact C2: masked-compound 3-frame TU == artifact; trace == cmp 17; recon == raw") {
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

    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r2Y(64, 64, 8), r2U(32, 32, 8), r2V(32, 32, 8);
    pipeline::InterDecisionTrace tr2{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterMaskedFrame(
        tu.data(), (std::uint32_t)tu.size(), srcY, srcU, srcV, &r2Y, &r2U, &r2V, &tr2);
    REQUIRE(tuSize > 0);
    dumpIfEnv("P2_DUMP_C2", tu.data(), tuSize);
    dumpRecon6144IfEnv("P2_DUMP_C2_RAW", r2Y, r2U, r2V);

    // (1) the driver's TU == the committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_masked.obu",
                          &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) the driver's frame-2 decision trace vs the compiled-SVT G2 row.
    const std::vector<std::string> row = loadCmpRow("cmp 17 ");
    REQUIRE(row.size() == 178);
    CHECK_EQ((int)tokI(row, 1), 17);
    CHECK_EQ((int)tokI(row, 25), 12);  // BLOCK_64X64
    CHECK_EQ((int)tokI(row, 23), 1);   // enable_masked_compound
    CHECK_EQ((int)tokI(row, 24), 0);   // enable_jnt_comp
    const std::uint32_t nc = (std::uint32_t)tokI(row, 44);
    REQUIRE(nc == 7u);
    REQUIRE(tr2.numCands == nc);

    // The masked group-1 candidate wins: candidate 3, DIFFWTD at MV 0/0.
    REQUIRE(tr2.chosenIndex == 3u);
    // P3-10: full-RD full_cost of candidate 3 (cmp 17 pins its fast cost
    // 379,919); the full-RD cost is 545,849.
    CHECK_EQ(tr2.chosenCost, 545849ULL);
    CHECK_EQ(tr2.chosenCost, tr2.cands[3].fullCost);
    CHECK_EQ(tr2.cands[3].mode, 17);           // NEAREST_NEARESTMV
    CHECK_EQ(tr2.cands[3].refFrame[0], 1);     // LAST
    CHECK_EQ(tr2.cands[3].refFrame[1], 5);     // BWDREF
    CHECK_EQ(tr2.cands[3].mv[0], 0);
    CHECK_EQ(tr2.cands[3].mv[1], 0);
    CHECK_EQ(tr2.cands[3].compGroupIdx, 1);
    CHECK_EQ(tr2.cands[3].compoundIdx, 1);
    CHECK_EQ(tr2.cands[3].compoundType, 3);    // COMPOUND_DIFFWTD
    CHECK_EQ(tr2.cands[3].maskType, 0);        // DIFFWTD_38
    CHECK_EQ(tr2.cands[3].wedgeIndex, 0);
    CHECK_EQ(tr2.cands[3].wedgeSign, 0);
    // The average candidates can no longer predict the source exactly.
    CHECK(tr2.cands[2].lumaFastDist > 0);
    CHECK(tr2.cands[2].fastCost > tr2.cands[3].fastCost);

    std::size_t p = 45;
    for (std::uint32_t i = 0; i < nc; ++i, p += 15) {
        const pipeline::InterDecisionCand& c = tr2.cands[i];
        CHECK_EQ((std::int64_t)c.mode, tokI(row, p + 0));
        CHECK_EQ((std::int64_t)c.refFrame[0], tokI(row, p + 1));
        CHECK_EQ((std::int64_t)c.refFrame[1], tokI(row, p + 2));
        CHECK_EQ((std::int64_t)c.mv[0], tokI(row, p + 3));
        CHECK_EQ((std::int64_t)c.mv[1], tokI(row, p + 4));
        CHECK_EQ((std::int64_t)c.predMv[0], tokI(row, p + 5));
        CHECK_EQ((std::int64_t)c.predMv[1], tokI(row, p + 6));
        CHECK_EQ((std::int64_t)c.drlIndex, tokI(row, p + 7));
        CHECK_EQ((std::int64_t)c.compGroupIdx, tokI(row, p + 8));
        CHECK_EQ((std::int64_t)c.compoundIdx, tokI(row, p + 9));
        CHECK_EQ((std::int64_t)c.compoundType, tokI(row, p + 10));
        CHECK_EQ((std::int64_t)c.wedgeIndex, tokI(row, p + 11));
        CHECK_EQ((std::int64_t)c.maskType, tokI(row, p + 12));
        CHECK_EQ((std::int64_t)c.wedgeSign, tokI(row, p + 13));
        CHECK_EQ(c.lumaFastDist, tokU(row, p + 14));
    }
    std::size_t q = 45 + (std::size_t)nc * 15;
    for (std::uint32_t i = 0; i < nc; ++i, q += 4) {
        CHECK_EQ(tr2.cands[i].fastCost, tokU(row, q + 0));
        CHECK_EQ(tr2.cands[i].fastLumaRate, tokU(row, q + 1));
        CHECK_EQ(tr2.cands[i].fastChromaRate, tokU(row, q + 2));
    }
    CHECK_EQ(tr2.chosenCost, 545849ULL);
    CHECK_EQ(tr2.chosenCost, tr2.cands[3].fullCost);

    // (3) the driver's frame-2 recon == the committed raw (Y then U then V).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_masked_recon.raw", &raw));
    REQUIRE(raw.size() == 6144u);
    std::size_t k = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) CHECK_EQ((unsigned)r2Y.at(x, y), (unsigned)raw[k++]);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) CHECK_EQ((unsigned)r2U.at(x, y), (unsigned)raw[k++]);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) CHECK_EQ((unsigned)r2V.at(x, y), (unsigned)raw[k++]);
    CHECK(k == 6144u);
}
