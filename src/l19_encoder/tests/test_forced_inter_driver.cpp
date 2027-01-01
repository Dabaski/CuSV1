// M1-a4b: the l19 driver `encodeForcedInterFrame` - the real-adapter 2-frame
// stream. Frame 0 = the CS4 S=32 (c32) keyframe walk (pipeline::encodeFrameChromaQ);
// frame 1 = the forced inter walk (pipeline::encodeFrameInterQ) with the REAL
// a1 prediction adapter (l19_encoder::interPredictAdapter) and frame 0's recon
// as the reference; the two tiles are packed by bitstream::assembleTwoFrameTUv3.
// The three-way identity: assembled TU == committed
// src/l8_bitstream/tests/goldens/structural_inter_64.obu == generator gate line
// tu_inter64 (the artifact bytes come from the generator, never hand-typed).
// Content-1:1 decoding of the committed artifact is tools/verify_decode4.ps1
// -Inter 64 (ffmpeg 8.1.2; the a4b decode gate).
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// Include order: pipeline.h pulls intra.h before its rdlite.h -> rate_est.h
// macros, so it parses first; inter_decision.h follows.
#include <pipeline.h>
#include <bitstream.h>
#include <inter_decision.h>
#include <gm_warp_window.h>
#include <rc_arith.h>
#include <pixels.h>
#include <forced_inter_driver.h>
#include <transform.h>
#include <transform_hbd.h>
#include <rd_cost.h>
#include <inter_rate_bridge.h>
#include "inter_prediction_adapter.h"

namespace {

// Read a ByteArray gate line ("<tag> <count> <hex>...") from the committed
// generator output. Returns the byte count, or 0 when the line is absent or
// malformed. Every byte comes from the gate; nothing is hand-typed.
size_t loadGateBytes(const char* tag, unsigned char* out, size_t cap) {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_primitives.txt";
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "r");
    if (!f) return 0;
    char line[8192];
    const size_t tlen = strlen(tag);
    size_t n = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, tag, tlen) != 0 || line[tlen] != ' ') continue;
        char* ctx = nullptr;
        char* tok = strtok_s(line + tlen + 1, " \t\r\n", &ctx);
        if (!tok) break;
        const long count = strtol(tok, nullptr, 10);
        if (count <= 0 || (size_t)count > cap) break;
        size_t got = 0;
        while ((tok = strtok_s(nullptr, " \t\r\n", &ctx)) != nullptr && got < (size_t)count) {
            out[got++] = (unsigned char)strtol(tok, nullptr, 16);
        }
        if (got == (size_t)count) n = got;
        break;
    }
    fclose(f);
    return n;
}

}  // namespace

TEST_CASE("l19 encodeForcedInterFrame: real-adapter 2-frame TU == committed artifact == gate") {
    // The CS4 S=32 fixture: 64x64 luma ramp rows 0-31 = x+y+1, rows 32-63 = 0;
    // U = the CH3 template 32x32 (rows 0-15 = 2*(x+y+2)), V = 255 - U.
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

    unsigned char tu[4096];
    memset(tu, 0, sizeof(tu));
    const std::uint32_t tuSize =
        l19_encoder::encodeForcedInterFrame(tu, (std::uint32_t)sizeof(tu), srcY, srcU, srcV);
    REQUIRE(tuSize > 0);

    // 1. the generator gate line tu_inter64
    unsigned char gateBytes[4096];
    memset(gateBytes, 0, sizeof(gateBytes));
    const size_t gateN = loadGateBytes("tu_inter64", gateBytes, sizeof(gateBytes));
    REQUIRE(gateN > 0);
    REQUIRE(tuSize == (std::uint32_t)gateN);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)gateBytes[i]);

    // 2. the committed artifact src/l8_bitstream/tests/goldens/structural_inter_64.obu
    // (bytes extracted mechanically from the generator tu_inter64 gate line)
    const std::string path =
        std::string(REPO_ROOT) + "/src/l8_bitstream/tests/goldens/structural_inter_64.obu";
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    REQUIRE(fp != nullptr);
    unsigned char fileBytes[4096] = {0};
    const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
    fclose(fp);
    REQUIRE(rd == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)fileBytes[i]);
}

// M1-a4c: the l19 driver `encodeForcedInter2x2Frame` - the real-adapter 2x2
// 32x32 two-frame stream. Frame 0 = the CS4 S=16 (ecs416) keyframe walk
// (lumaB 32); frame 1 = pipeline::encodeFrameInterQ with lumaB 32 (root
// PARTITION_SPLIT + four 32x32 NONE leaves, neighbor contexts, luma TX_32X32
// with the inter tx-type symbol, U/V TX_16X16) through the REAL a1 adapter;
// packed by bitstream::assembleTwoFrameTUv3. Three-way identity: assembled TU
// == committed structural_inter_64_g32.obu == generator gate line
// tu_inter64_g32. Decode gate: tools/verify_decode4.ps1 -Inter2 64.
TEST_CASE("l19 encodeForcedInter2x2Frame: real-adapter g32 2-frame TU == committed artifact == gate") {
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

    unsigned char tu[4096];
    memset(tu, 0, sizeof(tu));
    const std::uint32_t tuSize =
        l19_encoder::encodeForcedInter2x2Frame(tu, (std::uint32_t)sizeof(tu), srcY, srcU, srcV);
    REQUIRE(tuSize > 0);

    // 1. the generator gate line tu_inter64_g32
    unsigned char gateBytes[4096];
    memset(gateBytes, 0, sizeof(gateBytes));
    const size_t gateN = loadGateBytes("tu_inter64_g32", gateBytes, sizeof(gateBytes));
    REQUIRE(gateN > 0);
    REQUIRE(tuSize == (std::uint32_t)gateN);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)gateBytes[i]);

    // 2. the committed artifact src/l8_bitstream/tests/goldens/structural_inter_64_g32.obu
    // (bytes extracted mechanically from the generator tu_inter64_g32 gate line)
    const std::string path =
        std::string(REPO_ROOT) + "/src/l8_bitstream/tests/goldens/structural_inter_64_g32.obu";
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    REQUIRE(fp != nullptr);
    unsigned char fileBytes[4096] = {0};
    const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
    fclose(fp);
    REQUIRE(rd == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)fileBytes[i]);
}

// Read the dtrace case-0 row tokens from the Section 14 golden rows.
static std::vector<std::string> loadDtraceCase0Tokens() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
    std::ifstream f(path, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("dtrace 0 ", 0) == 0) {
            std::istringstream ss(line);
            std::vector<std::string> tok;
            std::string t;
            while (ss >> t) tok.push_back(t);
            return tok;
        }
    }
    return {};
}

static bool readFileBytes(const std::string& relPath, std::vector<unsigned char>* out) {
    const std::string path = std::string(REPO_ROOT) + "/" + relPath;
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    if (fp == nullptr) return false;
    fseek(fp, 0, SEEK_END);
    const long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n <= 0) {
        fclose(fp);
        return false;
    }
    out->assign((size_t)n, 0);
    const size_t rd = fread(out->data(), 1, (size_t)n, fp);
    fclose(fp);
    return rd == (size_t)n;
}

// Edge-replicate a reconstructed reference plane into its 8-px padding (the
// decoder's frame-edge extension). The artifact-A cell's NEWMV reaches 4 luma
// rows / 2 chroma rows above the frame; the l17 predictor reads those rows
// from the reference padding.
static void extendBorders8(pixels::Plane& p) {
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

// P2-10b: artifact A - the searched-decision two-frame stream.
//
// Three-way identity:
//   (1) l19_encoder::encodeSearchedInterFrame TU == committed
//       src/l8_bitstream/tests/goldens/structural_inter_search64.obu;
//   (2) the decision driver's trace over the same cell == the dtrace case-0
//       golden row (expected_rdo.txt Section 14): NEWMV chosen, meFpMv
//       (0,-32) -> subpel meMv (4,-32), predmv (0,0), drl 0;
//   (3) the direct searched walk's frame-1 recon == committed
//       src/l8_bitstream/tests/goldens/inter_search64_recon.raw (6,144 B),
//       which tools/verify_decode4.ps1 -InterSearch 64 compares the decoded
//       frame-1 planes against (frame 0 there vs the ecs432 gate lines).
// The fixture mirrors the l6 test_p2_10_decision ArtifactFixture: frame-1
// source = CS4 shifted DOWN by 4 luma rows / 2 chroma rows (edge-clamped at
// row 0), frame-0 recon border-extended into its 8-px padding before the
// decision and the inter walk.
TEST_CASE("l19 encodeSearchedInterFrame: artifact A TU == committed artifact; decision == dtrace row; recon == raw") {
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
    // Frame-1 source: the searched-cell fixture.
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }

    // 1. the driver's temporal unit vs the committed artifact.
    unsigned char tu[8192];
    memset(tu, 0, sizeof(tu));
    const std::uint32_t tuSize =
        l19_encoder::encodeSearchedInterFrame(tu, (std::uint32_t)sizeof(tu), srcY, srcU, srcV);
    REQUIRE(tuSize > 0);
    // P4-3b re-baseline aid: P4B_DUMP_A writes the fresh artifact bytes.
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4B_DUMP_A");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                if (tuSize > 0) fwrite(tu, 1, tuSize, fp);
                fclose(fp);
            }
        }
        free(v);
    }
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64.obu", &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // 2. the direct walk: frame-0 keyframe recon (borders extended), decision
    //    trace (dtrace case 0), searched inter walk, frame-1 recon.
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<unsigned char> keyTile(32768, 0);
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
    extendBorders8(f0Y);
    extendBorders8(f0U);
    extendBorders8(f0V);

    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;  // reference q100 full_lambda_md[0] (dtrace lambda)
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk{};
    pipeline::InterDecisionTrace tr{};
    // P4-3b: carry the full-RD winner's TX state into the single-leaf emitter.
    std::vector<pipeline::InterCarriedState> gridCarried(1);
    const std::uint32_t chosen = pipeline::decideInterBlock64(in, &blk, &tr, gridCarried.data());

    // dtrace case-0 token layout: [0]=dtrace [1]=case [2]=lambda [3]=numCands
    // [4]=meMv [5]=meFpMv [6]=meSad; candidate 0 at [7..13], candidate 1 at
    // [14..20]; [21]=chosen; [22..23]=costs.
    const std::vector<std::string> dt = loadDtraceCase0Tokens();
    REQUIRE(dt.size() == 24);
    auto tok = [&](size_t i) -> long long {
        const long long v = std::strtoll(dt[i].c_str(), nullptr, 10);
        return v;
    };
    {
        const long long vNumCands = tok(3);
        const long long vMeMv = tok(4);
        const long long vMeFpMv = tok(5);
        const long long vMeSad = tok(6);
        const long long vChosen = tok(21);
        CHECK(tr.numCands == (std::uint32_t)vNumCands);
        CHECK(tr.meMv == (std::int32_t)vMeMv);
        CHECK(tr.meFpMv == (std::int32_t)vMeFpMv);
        CHECK(tr.meSad == (std::uint32_t)vMeSad);
        CHECK(chosen == (std::uint32_t)vChosen);
        CHECK(tr.chosenIndex == (std::uint32_t)vChosen);
        // P3-10: dtrace is the fast-cost hybrid row; the driver's chosen
        // cost is now the full-RD full_cost (dtrace9 case 0: 90,635,492
        // after the fdct32N2 stage-2 fix; was 90,703,390).
        CHECK(tr.chosenCost == (std::uint64_t)90635492ULL);
        CHECK(tr.chosenCost == tr.cands[tr.chosenIndex].fullCost);
    }
    for (std::uint32_t c = 0; c < tr.numCands; ++c) {
        const size_t base = 7 + 7 * (size_t)c;
        const long long vMode = tok(base + 0);
        const long long vRf0 = tok(base + 1);
        const long long vRf1 = tok(base + 2);
        const long long vMv0 = tok(base + 3);
        const long long vPred0 = tok(base + 4);
        const long long vDrl = tok(base + 5);
        const long long vDist = tok(base + 6);
        const long long vCost = tok(22 + (size_t)c);
        const auto& tc = tr.cands[c];
        CHECK((int)tc.mode == (int)vMode);
        CHECK(tc.refFrame[0] == (std::int32_t)vRf0);
        CHECK(tc.refFrame[1] == (std::int32_t)vRf1);
        CHECK(tc.mv[0] == (std::int32_t)vMv0);
        CHECK(tc.predMv[0] == (std::int32_t)vPred0);
        CHECK((int)tc.drlIndex == (int)vDrl);
        CHECK(tc.lumaFastDist == (std::uint64_t)vDist);
        CHECK(tc.fastCost == (std::uint64_t)vCost);
    }
    // the decided leaf: NEWMV, mv (4,-32) (subpel refined), predmv (0,0).
    CHECK(chosen == 1);
    CHECK((int)blk.block_mi.mode == 16);
    CHECK(blk.block_mi.mv[0][0] == 4);
    CHECK(blk.block_mi.mv[0][1] == -32);
    CHECK(blk.block_mi.ref_frame[0] == 1);
    CHECK(blk.block_mi.ref_frame[1] == -1);
    CHECK(blk.predmv[0].x == 0);
    CHECK(blk.predmv[0].y == 0);
    CHECK(blk.drl_index == 0);

    // 3. the direct searched inter walk -> frame-1 recon vs committed raw.
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[1] = {0}, e1U[1] = {0}, e1V[1] = {0};
    std::vector<unsigned char> interTile(32768, 0);
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(),
                                c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &l19_encoder::interPredictAdapter, 64, &blk);
    REQUIRE(w1.pos > 0);
    // Re-assembling key + inter tile via assembleTwoFrameTUv4 must equal the
    // driver's TU byte-for-byte.
    std::vector<unsigned char> tu2(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize2 =
        bitstream::assembleTwoFrameTUv4(tu2.data(), keyTile.data(), w0.pos, interTile.data(),
                                        w1.pos, 64, 1);
    REQUIRE(tuSize2 == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu2[i] == (unsigned)tu[i]);

    std::vector<unsigned char> raw(6144, 0);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) raw[(size_t)y * 64 + x] = rY.at(x, y);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            raw[4096 + (size_t)y * 32 + x] = rU.at(x, y);
            raw[5120 + (size_t)y * 32 + x] = rV.at(x, y);
        }
    // P4-3b re-baseline aid: P4B_DUMP_A_RAW writes the fresh recon raw.
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4B_DUMP_A_RAW");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                fwrite(raw.data(), 1, raw.size(), fp);
                fclose(fp);
            }
        }
        free(v);
    }
    std::vector<unsigned char> want;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_recon.raw", &want));
    REQUIRE(want.size() == raw.size());
    for (size_t i = 0; i < raw.size(); ++i) CHECK((unsigned)raw[i] == (unsigned)want[i]);

    // P4-3c oracle: the full-RD winner's recon (carried cb.recon, the dtrace9
    // recon-digest source) must equal the decode-side emitted recon for the
    // single 64x64 TX_64X64 leaf (x=0 control; the full-loop inverse now
    // expands the compacted 32x32 coefficient block like the reference's
    // compacting 64x64 facade).
    {
        int lumaDiff = 0, uDiff = 0, vDiff = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                if (gridCarried[0].reconY[y * 64 + x] != raw[(size_t)y * 64 + x]) ++lumaDiff;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                if (gridCarried[0].reconU[y * gridCarried[0].reconStrideU + x] != raw[4096 + (size_t)y * 32 + x]) {
                    ++uDiff;
                }
                if (gridCarried[0].reconV[y * gridCarried[0].reconStrideV + x] != raw[5120 + (size_t)y * 32 + x]) {
                    ++vDiff;
                }
            }
        CAPTURE(lumaDiff);
        CAPTURE(uDiff);
        CAPTURE(vDiff);
        CHECK(lumaDiff == 0);
        CHECK(uDiff == 0);
        CHECK(vDiff == 0);
    }
}

// P2-11b: artifact B - the searched 2x2-of-32x32 two-frame stream.
//
// Three-way identity:
//   (1) l19_encoder::encodeSearchedInterGrid2x2Frame TU == committed
//       src/l8_bitstream/tests/goldens/structural_inter_search64_g32.obu;
//   (2) the four leaf decisions == the dtrace2 rows (expected_rdo.txt): TL
//       NEWMV (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV
//       (-26,-32) drl 1, with the neighbour-derived contexts (mode_ctx
//       0/50/50/84, ref counts 0/1/1/2);
//   (3) the direct searched-grid walk's frame-1 recon == committed
//       src/l8_bitstream/tests/goldens/inter_search64_g32_recon.raw (6,144 B),
//       which tools/verify_decode4.ps1 -InterSearch2 64 compares the decoded
//       frame-1 planes against (frame 0 there vs the ecs432 gate lines).
// Fixture = artifact A's (frame 0 = CS4 S=32 keyframe; frame 1 source = CS4
// shifted down 4 luma / 2 chroma rows).
TEST_CASE("l19 encodeSearchedInterGrid2x2Frame: artifact B TU == committed artifact; decisions == dtrace2 rows; recon == raw") {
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
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }

    // 1. the driver's temporal unit vs the committed artifact.
    unsigned char tu[8192];
    memset(tu, 0, sizeof(tu));
    const std::uint32_t tuSize =
        l19_encoder::encodeSearchedInterGrid2x2Frame(tu, (std::uint32_t)sizeof(tu), srcY, srcU, srcV);
    REQUIRE(tuSize > 0);
    // P4-3b re-baseline aid (P3_DTRACE9_DUMP precedent): P4B_DUMP_B writes the
    // fresh artifact bytes, P4B_DUMP_B_RAW the fresh frame-1 recon raw.
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4B_DUMP_B");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(tu, 1, tuSize, fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }

    // 2. the four dtrace2 rows (expected_rdo.txt, appended after P2-10's rows).
    std::vector<std::vector<std::string>> rows;
    {
        const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_rdo.txt";
        std::ifstream f(path, std::ios::binary);
        REQUIRE(f.good());
        std::string line;
        while (std::getline(f, line)) {
            if (line.rfind("dtrace2 ", 0) != 0) continue;
            std::istringstream ss(line);
            std::vector<std::string> tok;
            std::string t;
            while (ss >> t) tok.push_back(t);
            rows.push_back(tok);
        }
    }
    REQUIRE(rows.size() == 4);

    // 3. the direct walk: frame-0 keyframe recon, the grid driver, the four
    //    decisions vs the dtrace2 chosen fields, frame-1 recon, TU assembly.
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<unsigned char> keyTile(32768, 0);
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
    extendBorders8(f0Y);
    extendBorders8(f0U);
    extendBorders8(f0V);

    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    pipeline::InterGridDecision gd{};
    // P4-3b: the carried full-RD state (one carrier per leaf) must outlive
    // the decision call so the direct walk emits the same carried block.
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    REQUIRE(pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) == 0);
    REQUIRE(gd.numLeaves == 4);
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const auto& row = rows[(size_t)li];
        REQUIRE(row.size() > 21);
        REQUIRE(stoll(row[1]) == li);
        const long long nc = stoll(row[3]);
        REQUIRE(nc >= 1);
        REQUIRE(nc <= 8);
        const size_t chosen = (size_t)stoll(row[21 + 7 * nc]);
        const size_t base = 21 + 7 * chosen;
        REQUIRE(base + 5 < row.size());
        const long long mode = stoll(row[base + 0]);
        const long long mv0 = stoll(row[base + 3]);
        const long long pred0 = stoll(row[base + 4]);
        const long long drl = stoll(row[base + 5]);
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        const int wantMvx = (int)(std::int16_t)(mv0 & 0xFFFF);
        const int wantMvy = (int)(std::int16_t)((mv0 >> 16) & 0xFFFF);
        const int gotMvx = (int)(std::int16_t)b.block_mi.mv[0][0];
        const int gotMvy = (int)(std::int16_t)b.block_mi.mv[0][1];
        CHECK((int)b.block_mi.mode == (int)mode);
        CHECK(gotMvx == wantMvx);
        CHECK(gotMvy == wantMvy);
        CHECK((int)b.predmv[0].as_int == (int)pred0);
        CHECK((int)b.drl_index == (int)drl);
        grid[li] = b;
    }

    // The direct searched-grid walk (same grid as the driver): frame-1 recon
    // and the independent TU assembly.
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};
    std::vector<unsigned char> interTile(32768, 0);
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(),
                                c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &l19_encoder::interPredictAdapter, 32, nullptr, grid, 1);
    REQUIRE(w1.pos > 0);
    std::vector<unsigned char> tu2(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize2 =
        bitstream::assembleTwoFrameTUv4(tu2.data(), keyTile.data(), w0.pos, interTile.data(),
                                        w1.pos, 64, 1);
    REQUIRE(tuSize2 == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu2[i] == (unsigned)tu[i]);

    std::vector<unsigned char> raw(6144, 0);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) raw[(size_t)y * 64 + x] = rY.at(x, y);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            raw[4096 + (size_t)y * 32 + x] = rU.at(x, y);
            raw[5120 + (size_t)y * 32 + x] = rV.at(x, y);
        }
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4B_DUMP_B_RAW");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(raw.data(), 1, raw.size(), fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }

    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_g32.obu", &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    std::vector<unsigned char> want;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_g32_recon.raw", &want));
    REQUIRE(want.size() == raw.size());
    for (size_t i = 0; i < raw.size(); ++i) CHECK((unsigned)raw[i] == (unsigned)want[i]);

    // P4-3c oracle: the full-RD winner's recon (carried cb.recon, the dtrace9
    // recon-digest source) must equal the decoder-conformant emitted recon for
    // every leaf. x=0 control: TL (leaf 0) and BL (leaf 2). Right-column
    // fractional-MV leaves: TR (leaf 1, NEARESTMV mv (0,-36)) and BR (leaf 3,
    // NEWMV mv (-26,-32)); these are the cells whose carried recon disagreed
    // with the decode-side recon (TR leaf 1: skip=1 sync of the prediction;
    // BR leaf 3: TX depth 1 winner).
    {
        const int leafX[4] = {0, 32, 0, 32};
        const int leafY[4] = {0, 0, 32, 32};
        for (int li = 0; li < 4; ++li) {
            int lumaDiff = 0, uDiff = 0, vDiff = 0;
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    if (gridCarried[li].reconY[y * 64 + x] !=
                        raw[(size_t)(leafY[li] + y) * 64 + leafX[li] + x]) {
                        ++lumaDiff;
                    }
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) {
                    if (gridCarried[li].reconU[y * gridCarried[li].reconStrideU + x] !=
                        raw[4096 + (size_t)(leafY[li] / 2 + y) * 32 + leafX[li] / 2 + x]) {
                        ++uDiff;
                    }
                    if (gridCarried[li].reconV[y * gridCarried[li].reconStrideV + x] !=
                        raw[5120 + (size_t)(leafY[li] / 2 + y) * 32 + leafX[li] / 2 + x]) {
                        ++vDiff;
                    }
                }
            CAPTURE(li);
            CAPTURE(lumaDiff);
            CAPTURE(uDiff);
            CAPTURE(vDiff);
            CHECK(lumaDiff == 0);
            CHECK(uDiff == 0);
            CHECK(vDiff == 0);
        }
    }
}

// ---------------------------------------------------------------------------
// P4-6 F0: the 4-frame all-intra stream (task-72).
// Three-way / structural identity:
//   (1) l19_encoder::encodeF0FourFrame TU == committed
//       src/l8_bitstream/tests/goldens/structural_f0_4frame.obu;
//   (2) the four per-frame recons == committed f0_4frame_recon.raw
//       (24,576 B = 4 x 6,144 B: per frame Y 4096 + U 1024 + V 1024);
//   (3) the stream is 4 self-contained temporal units, one per KEY_FRAME:
//       each TU = TD (12 00) + SPS (the expected_p4rps sps row) + OBU_FRAME
//       (32 + uleb payload + the expected_p4rps fhdr row + tile), matching the
//       reference packetizer's "SPS on every KEY_FRAME" rule
//       (packetization_process.c:779-785) and the RPS-projected keyframe state
//       (allintra RPS: refresh_frame_mask 0xFF, primary_ref PRIMARY_REF_NONE;
//       neither field is written in the keyframe header).
// ---------------------------------------------------------------------------
TEST_CASE("P4-6 F0: 4-frame all-intra stream - TU == artifact, per-frame recon == raw, 4 RPS/keyframe TUs") {
    // expected_p4rps sps/fhdr rows (independent generic-walk oracle).
    std::vector<unsigned char> spsWant, fhdrWant;
    {
        const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps.txt";
        std::ifstream f(path, std::ios::binary);
        REQUIRE_MESSAGE(f.good(), "expected_p4rps.txt missing: " << path);
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream ss(line);
            std::string tag, nstr, h;
            if (!(ss >> tag >> nstr)) continue;
            std::vector<unsigned char>* dst =
                (tag == "sps") ? &spsWant : (tag == "fhdr") ? &fhdrWant : nullptr;
            if (dst == nullptr) continue;
            while (ss >> h) dst->push_back((unsigned char)std::strtoul(h.c_str(), nullptr, 16));
        }
    }
    REQUIRE(spsWant.size() == 11);
    REQUIRE(fhdrWant.size() == 6);

    std::vector<unsigned char> tu(4u * 8192u, 0);
    std::vector<unsigned char> recon(4u * 6144u, 0);
    const std::uint32_t tuSize =
        l19_encoder::encodeF0FourFrame(tu.data(), (std::uint32_t)tu.size(), recon.data(),
                                       (std::uint32_t)recon.size());
    REQUIRE(tuSize > 0);
    tu.resize(tuSize);
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4F0_DUMP_OBU");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(tu.data(), 1, tu.size(), fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4F0_DUMP_RAW");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(recon.data(), 1, recon.size(), fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }

    // (1) TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_f0_4frame.obu", &artifact));
    REQUIRE(tu.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) per-frame recon == committed raw (4 frames; frame 0 of the raw is the
    // CS4 keyframe recon, identical to the first 6,144 B of the other raws'
    // frame 0; frames 1..3 are the shifted sources' recon).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/f0_4frame_recon.raw", &raw));
    REQUIRE(raw.size() == 4u * 6144u);
    for (std::size_t i = 0; i < raw.size(); ++i) CHECK((unsigned)recon[i] == (unsigned)raw[i]);
    // The four frames are distinct content (no accidental repeated frame).
    for (int f = 1; f < 4; ++f) {
        const unsigned char* a = recon.data();
        const unsigned char* b = recon.data() + (std::size_t)f * 6144u;
        int diff = 0;
        for (int i = 0; i < 6144; ++i) if (a[i] != b[i]) ++diff;
        CAPTURE(f);
        CHECK(diff > 0);
    }

    // (3) Structural parse: 4 self-contained TUs, each = TD + SPS + OBU_FRAME
    // with the independent SPS / keyframe-header bytes.
    std::size_t pos = 0;
    for (int f = 0; f < 4; ++f) {
        CAPTURE(f);
        REQUIRE(pos + 2 + spsWant.size() + 2 <= tu.size());
        CHECK((int)tu[pos] == 0x12);
        CHECK((int)tu[pos + 1] == 0x00);
        pos += 2;
        for (std::size_t i = 0; i < spsWant.size(); ++i)
            CHECK((int)tu[pos + i] == (int)spsWant[i]);
        pos += spsWant.size();
        REQUIRE(pos + 1 < tu.size());
        CHECK((int)tu[pos] == 0x32);  // OBU_FRAME, has_size = 1
        pos += 1;
        std::uint32_t payload = 0;
        int shift = 0;
        while (pos < tu.size() && shift < 28) {
            const int byte = (int)tu[pos++];
            payload |= (std::uint32_t)(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) break;
            shift += 7;
        }
        REQUIRE(payload >= fhdrWant.size());
        REQUIRE(pos + payload <= tu.size());
        for (std::size_t i = 0; i < fhdrWant.size(); ++i)
            CHECK((int)tu[pos + i] == (int)fhdrWant[i]);
        const std::uint32_t tileSize = payload - (std::uint32_t)fhdrWant.size();
        CHECK(tileSize > 0);
        pos += payload;
    }
    CHECK(pos == tu.size());
}

// ---------------------------------------------------------------------------
// Steering item 1: the high-bit-depth re-rank of the 64x64 low-delay P
// decision. chooseInterHbdCandidate re-evaluates the injected candidate set on
// the real high-bit-depth planes: HBD prediction through the landed inter
// prediction wall (l19 interPredictAdapter), HBD distortion on the real uint16
// planes, and the high-bit-depth full lambda (av1LambdaAssignMd
// full_lambda_md[1]). The 8-bit mechanical front-end (ME / injection) still
// proposes the MVs, as the pinned reference's ME is an 8-bit search; this is
// the decision half of the reference's SVT_EFFECTIVE_HBD_MD arm.
// ---------------------------------------------------------------------------
namespace {

// q100 inter-frame full_lambda_md[1] measured from interDecisionLambdas(100)
// (av1LambdaAssignMd's high-bit-depth lambda slot; full_lambda_md[0] is 33847).
constexpr std::uint32_t kHbdTestLambda = 511088u;

pipeline::InterDecisionCand makeHbdCand(std::int32_t mode, int mvx, int mvy,
                                        std::uint64_t fastLumaRate, std::uint64_t totalRate) {
    pipeline::InterDecisionCand c{};
    c.mode = mode;
    c.refFrame[0] = 1;   // LAST_FRAME
    c.refFrame[1] = -1;  // NONE_FRAME (single reference)
    c.mv[0] = (std::int32_t)((std::uint32_t)(std::uint16_t)(std::int16_t)mvx |
                             ((std::uint32_t)(std::uint16_t)(std::int16_t)mvy << 16));
    c.mv[1] = 0;
    c.predMv[0] = c.mv[0];
    c.predMv[1] = 0;
    c.drlIndex = 0;
    c.candClass = 1;
    c.fastLumaRate = fastLumaRate;
    c.fastChromaRate = 0;
    c.totalRate = totalRate;
    return c;
}

// Bordered uint16 reference plane: the w x h payload sits at (pad, pad) and is
// edge-replicated into the border. Returns the padded buffer and the stride in
// uint16 elements; the caller points at payload (0, 0) as pad*stride + pad.
std::vector<std::uint16_t> makePaddedRef(const std::vector<std::uint16_t>& plane, int w, int h,
                                         int pad, std::uint32_t* stride) {
    const int sw = w + 2 * pad;
    *stride = (std::uint32_t)sw;
    std::vector<std::uint16_t> out((std::size_t)sw * (h + 2 * pad), 0);
    for (int y = -pad; y < h + pad; ++y) {
        int sy = y;
        if (sy < 0) sy = 0;
        if (sy >= h) sy = h - 1;
        for (int x = -pad; x < w + pad; ++x) {
            int sx = x;
            if (sx < 0) sx = 0;
            if (sx >= w) sx = w - 1;
            out[(std::size_t)(y + pad) * sw + (x + pad)] = plane[(std::size_t)sy * w + sx];
        }
    }
    return out;
}

// Lossless WHT coefficient-bit oracle for the real-plane re-rank: the same
// 4x4 WHT levels the lossless inter TU emitter codes (fwht4x4, reference
// transpose, /4), estimated with txbEstimateCoeffBits over the default inter
// rate tables at qindex 0 for TX_4X4.
struct LosslessBitOracle {
    pipeline::InterRateTables tables{};
    std::uint8_t levelsBuf[(64 + 4) * (64 + 4) + 16]{};
    std::int8_t coeffContexts[l16_rdo::kMaxTxSquare]{};
    l16_rdo::TxbEstimateCtx tc{};

    LosslessBitOracle() {
        pipeline::buildDefaultInterRateTables(&tables, 0, 1);
        tc.me = &tables.me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levelsBuf;
        tc.coeffContexts = coeffContexts;
        tc.lumaMode = 13;
        tc.filterIntraMode = 5;
        tc.isInter = true;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
    }

    std::uint64_t tuBits(const std::int16_t res[16], int plane) {
        std::int16_t scan4[16];
        transforms::defaultScan4x4(scan4);
        std::int32_t fwd[16], buf[16], levels[16];
        transforms::fwdFwht4x4(res, fwd, 4);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) buf[(j << 2) + i] = fwd[(i << 2) + j];
        for (int k = 0; k < 16; ++k) levels[k] = buf[k] / 4;
        int eob = 0;
        for (int k = 0; k < 16; ++k)
            if (levels[scan4[k]] != 0) eob = k + 1;
        std::memset(levelsBuf, 0, sizeof(levelsBuf));
        std::memset(coeffContexts, 0, sizeof(coeffContexts));
        l16_rdo::TxbCoeffBufs bufs{
            plane == 0 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr,
            plane == 1 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr,
            plane == 2 ? reinterpret_cast<const std::uint8_t*>(levels) : nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = plane == 0 ? (std::uint32_t)eob : 0;
        tin.cbEob = plane == 1 ? (std::uint32_t)eob : 0;
        tin.crEob = plane == 2 ? (std::uint32_t)eob : 0;
        tin.txSize = static_cast<std::int32_t>(entropy::TX_4X4);
        tin.txSizeUv = static_cast<std::int32_t>(entropy::TX_4X4);
        tin.txType = 0;
        tin.txTypeUv = 0;
        tin.componentType = plane == 0 ? l16_rdo::kComponentLuma
                                       : (plane == 1 ? l16_rdo::kComponentChromaCb
                                                     : l16_rdo::kComponentChromaCr);
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        return plane == 0 ? tout.y : (plane == 1 ? tout.cb : tout.cr);
    }

    std::uint64_t plane8(const std::uint8_t* src, int srcW, const std::uint8_t* pred, int predW,
                         int w, int h, int plane) {
        std::uint64_t bits = 0;
        for (int ty = 0; ty < h; ty += 4)
            for (int tx = 0; tx < w; tx += 4) {
                std::int16_t res[16];
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        res[y * 4 + x] = static_cast<std::int16_t>(
                            (int)src[(ty + y) * srcW + tx + x] -
                            (int)pred[(ty + y) * predW + tx + x]);
                bits += tuBits(res, plane);
            }
        return bits;
    }

    std::uint64_t plane16(const std::uint16_t* src, int srcW, const std::uint16_t* pred,
                          int predW, int w, int h, int plane) {
        std::uint64_t bits = 0;
        for (int ty = 0; ty < h; ty += 4)
            for (int tx = 0; tx < w; tx += 4) {
                std::int16_t res[16];
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        res[y * 4 + x] = static_cast<std::int16_t>(
                            (int)src[(ty + y) * srcW + tx + x] -
                            (int)pred[(ty + y) * predW + tx + x]);
                bits += tuBits(res, plane);
            }
        return bits;
    }
};

// Bordered uint8 reference plane for the 8-bit re-rank tests.
std::vector<std::uint8_t> makeBytePaddedRef(const std::vector<std::uint8_t>& plane, int w, int h,
                                            int pad, std::uint32_t* stride) {
    const int sw = w + 2 * pad;
    *stride = (std::uint32_t)sw;
    std::vector<std::uint8_t> out((std::size_t)sw * (h + 2 * pad), 0);
    for (int y = -pad; y < h + pad; ++y) {
        int sy = y;
        if (sy < 0) sy = 0;
        if (sy >= h) sy = h - 1;
        for (int x = -pad; x < w + pad; ++x) {
            int sx = x;
            if (sx < 0) sx = 0;
            if (sx >= w) sx = w - 1;
            out[(std::size_t)(y + pad) * sw + (x + pad)] = plane[(std::size_t)sy * w + sx];
        }
    }
    return out;
}

}  // namespace

TEST_CASE("HBD re-rank: zero-MV candidate is an exact reference copy on real uint16 planes") {
    std::vector<std::uint16_t> src(64 * 64), ref(64 * 64);
    for (int r = 0; r < 64; ++r) {
        for (int c = 0; c < 64; ++c) {
            src[(std::size_t)r * 64 + c] = (std::uint16_t)((r * 13 + c * 7 + 100) & 1023);
            ref[(std::size_t)r * 64 + c] = src[(std::size_t)r * 64 + c];
        }
    }
    std::uint32_t refStride = 0;
    const std::vector<std::uint16_t> pad = makePaddedRef(ref, 64, 64, 16, &refStride);
    const std::uint16_t* refY = pad.data() + (std::size_t)16 * refStride + 16;

    pipeline::InterDecisionTrace tr{};
    tr.numCands = 1;
    tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
    pipeline::InterHbdRerankInput in{};
    in.srcY = src.data();
    in.srcStrideY = 64;
    in.refY = refY;
    in.refStrideY = refStride;
    in.fullLambdaHbd = kHbdTestLambda;
    in.bitDepth = 10;
    in.monochrome = true;
    in.interPredictionFn = &l19_encoder::interPredictAdapter;
    pipeline::InterHbdRerankResult rr{};
    const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
    REQUIRE(chosen == 0u);
    CHECK(rr.evaluated == 1u);
    // Lossless qindex == 0: exact recon (SSE 0); the rate is the luma symbol
    // rate plus the real-plane 4x4 WHT coefficient bits of the zero residual.
    CHECK(rr.candHbdSse[0] == 0u);
    CHECK(rr.candHbdRate[0] > tr.cands[0].fastLumaRate);
    CHECK(rr.candCost[0] ==
          (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                (std::int64_t)rr.candHbdRate[0], 0));
}

TEST_CASE("HBD re-rank: selects on the real high-bit-depth planes, not the 8-bit downshift") {
    for (int bitDepth : {10, 12}) {
        const int shift = bitDepth - 8;
        const std::uint16_t base = (std::uint16_t)(128 << shift);
        std::vector<std::uint16_t> ref(64 * 64), src(64 * 64);
        for (int r = 0; r < 64; ++r) {
            for (int c = 0; c < 64; ++c) {
                // The 8-bit downshift (>> shift) of every pixel is a flat 128:
                // the 8-bit decision sees no signal at all. The low bits differ
                // per column and are the only signal the HBD decision can use.
                ref[(std::size_t)r * 64 + c] = (std::uint16_t)(base + ((r + c) & 3));
            }
        }
        for (int r = 0; r < 64; ++r) {
            for (int c = 0; c < 64; ++c) {
                const int sc = c + 1 < 64 ? c + 1 : 63;
                src[(std::size_t)r * 64 + c] = ref[(std::size_t)r * 64 + sc];
            }
        }
        std::uint32_t refStride = 0;
        const std::vector<std::uint16_t> pad = makePaddedRef(ref, 64, 64, 16, &refStride);
        const std::uint16_t* refY = pad.data() + (std::size_t)16 * refStride + 16;

        pipeline::InterDecisionTrace tr{};
        tr.numCands = 2;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        tr.cands[1] = makeHbdCand(15 /* NEWMV */, 8 /* +1 pixel, q3 */, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = src.data();
        in.srcStrideY = 64;
        in.refY = refY;
        in.refStrideY = refStride;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = bitDepth;
        in.monochrome = true;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterHbdRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
        CAPTURE(bitDepth);
        CHECK(rr.evaluated == 2u);
        // Lossless qindex == 0: both candidates reconstruct exactly (SSE 0);
        // the zero-residual +1-pixel candidate has the lower real-plane WHT
        // rate, so the real high-bit-depth planes decide through the rate.
        CHECK(rr.candHbdSse[0] == 0u);
        CHECK(rr.candHbdSse[1] == 0u);
        CHECK(rr.candHbdRate[0] > rr.candHbdRate[1]);
        CHECK(chosen == 1u);
        CHECK(rr.chosenIndex == 1u);
        CHECK(rr.chosenCost == rr.candCost[1]);
    }
}

TEST_CASE("HBD re-rank: chroma planes take part in the high-bit-depth cost") {
    // Luma is flat and identical in source and reference, so the luma SSE is
    // zero for both candidates; only the U/V planes distinguish them. An 8-bit
    // downshift of the chroma is a flat 128, so only the real HBD chroma
    // prediction and distortion can pick candidate 1.
    std::vector<std::uint16_t> srcY(64 * 64, 512), refYv(64 * 64, 512);
    std::vector<std::uint16_t> refU(32 * 32), refV(32 * 32), srcU(32 * 32), srcV(32 * 32);
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            refU[(std::size_t)r * 32 + c] = (std::uint16_t)(512 + ((r + c) & 3));
            refV[(std::size_t)r * 32 + c] = (std::uint16_t)(512 + ((r * 3 + c) & 3));
        }
    }
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            const int sc = c + 1 < 32 ? c + 1 : 31;
            srcU[(std::size_t)r * 32 + c] = refU[(std::size_t)r * 32 + sc];
            srcV[(std::size_t)r * 32 + c] = refV[(std::size_t)r * 32 + sc];
        }
    }
    std::uint32_t strideY = 0, strideC = 0;
    const std::vector<std::uint16_t> padY = makePaddedRef(refYv, 64, 64, 16, &strideY);
    const std::vector<std::uint16_t> padU = makePaddedRef(refU, 32, 32, 16, &strideC);
    const std::vector<std::uint16_t> padV = makePaddedRef(refV, 32, 32, 16, &strideC);
    const std::uint16_t* refY = padY.data() + (std::size_t)16 * strideY + 16;
    const std::uint16_t* refUc = padU.data() + (std::size_t)16 * strideC + 16;
    const std::uint16_t* refVc = padV.data() + (std::size_t)16 * strideC + 16;

    pipeline::InterDecisionTrace tr{};
    tr.numCands = 2;
    tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
    // +2 luma pixels (q3 16) = +1 chroma pixel in 4:2:0.
    tr.cands[1] = makeHbdCand(15 /* NEWMV */, 16, 0, 1000, 2000);
    pipeline::InterHbdRerankInput in{};
    in.srcY = srcY.data();
    in.srcStrideY = 64;
    in.srcU = srcU.data();
    in.srcStrideU = 32;
    in.srcV = srcV.data();
    in.srcStrideV = 32;
    in.refY = refY;
    in.refStrideY = strideY;
    in.refU = refUc;
    in.refStrideU = strideC;
    in.refV = refVc;
    in.refStrideV = strideC;
    in.fullLambdaHbd = kHbdTestLambda;
    in.bitDepth = 10;
    in.monochrome = false;
    in.interPredictionFn = &l19_encoder::interPredictAdapter;
    pipeline::InterHbdRerankResult rr{};
    const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
    CHECK(rr.evaluated == 2u);
    // Lossless qindex == 0: exact recon for both candidates; the real HBD
    // chroma residual of candidate 0 costs WHT bits, candidate 1 has none.
    CHECK(rr.candHbdSse[0] == 0u);
    CHECK(rr.candHbdSse[1] == 0u);
    CHECK(rr.candHbdRate[0] > rr.candHbdRate[1]);
    CHECK(chosen == 1u);
}

TEST_CASE("interDecisionLambdas: the high-bit-depth decision lambda is full_lambda_md[1]") {
    std::uint32_t l0 = 0, l1 = 0;
    pipeline::interDecisionLambdas(100, &l0, &l1);
    CHECK(l0 == 33847u);
    CHECK(l1 == kHbdTestLambda);
    pipeline::interDecisionLambdas(0, nullptr, nullptr);  // null outputs are allowed
}

// Steering item 1, slice 2: for lossy qindex the HBD re-rank scores each
// candidate on the real high-bit-depth fixed-emission chain the HBD inter leaf
// uses: HBD forward transform (TX_64X64 luma in the 32x32 token domain,
// TX_32X32 chroma), quantizeFpHb with buildQuantTablesBd(qindex, bitDepth),
// inverse transform on the prediction, and the txbEstimateCoeffBits coefficient
// rate estimate. The distortion is the resulting reconstruction SSE, and the
// rate is fastLumaRate + luma/chroma coefficient bits. Lossless qindex == 0
// keeps the slice-1 prediction-SSE re-rank.
TEST_CASE("HBD re-rank: lossy scoring uses HBD reconstruction distortion and coefficient bits") {
    for (int bd : {10, 12}) {
        const int factor = 1 << (bd - 10);
        const std::uint16_t base = (std::uint16_t)(200 * factor);
        const int aY = 700 * factor, aU = 600 * factor, aV = 500 * factor;
        std::vector<std::uint16_t> srcY(64 * 64), refY(64 * 64);
        std::vector<std::uint16_t> srcU(32 * 32), refU(32 * 32), srcV(32 * 32), refV(32 * 32);
        for (int i = 0; i < 64 * 64; ++i) {
            refY[i] = base;
            srcY[i] = (std::uint16_t)(base + aY);
        }
        for (int i = 0; i < 32 * 32; ++i) {
            refU[i] = base;
            srcU[i] = (std::uint16_t)(base + aU);
            refV[i] = base;
            srcV[i] = (std::uint16_t)(base + aV);
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint16_t> padY = makePaddedRef(refY, 64, 64, 16, &strideY);
        const std::vector<std::uint16_t> padU = makePaddedRef(refU, 32, 32, 16, &strideC);
        const std::vector<std::uint16_t> padV = makePaddedRef(refV, 32, 32, 16, &strideC);
        const std::uint16_t* refYc = padY.data() + (std::size_t)16 * strideY + 16;
        const std::uint16_t* refUc = padU.data() + (std::size_t)16 * strideC + 16;
        const std::uint16_t* refVc = padV.data() + (std::size_t)16 * strideC + 16;

        // Independent oracle of the fixed lossy HBD emission chain on the flat
        // residual (the zero-MV prediction is the reference copy).
        transforms::QuantTables qt{};
        transforms::buildQuantTablesBd(100, bd, qt);
        std::int16_t scan32[1024];
        transforms::defaultScan32x32(scan32);

        std::int16_t lres[4096];
        for (int i = 0; i < 4096; ++i) lres[i] = (std::int16_t)((int)srcY[i] - (int)base);
        transforms::TxfmParamHb tp{};
        tp.txType = transforms::TxType::DCT_DCT;
        tp.txSize = transforms::TxSize::TX_64X64;
        tp.lossless = 0;
        tp.bd = bd;
        tp.isHbd = 1;
        tp.eob = 0;
        std::int32_t coeff64[4096] = {0};
        transforms::highbdFwdTxfmHb(lres, coeff64, 64, tp);
        std::int32_t coeffTok[1024] = {0}, qc[1024] = {0}, dq[1024] = {0};
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) coeffTok[r * 32 + c] = coeff64[r * 64 + c];
        std::uint16_t eob = 0;
        transforms::quantizeFpHb(coeffTok, qt, scan32, 1024, 2, qc, dq, &eob);
        std::uint16_t recY[4096];
        for (int i = 0; i < 4096; ++i) recY[i] = base;
        if (eob > 0) {
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dq[r * 32 + c];
            transforms::invTxfm2dAddHb64x64(dq64, recY, 64, recY, 64,
                                            transforms::TxType::DCT_DCT, bd);
        }
        std::uint64_t oracleSse = 0;
        for (int i = 0; i < 4096; ++i) {
            const int d = (int)recY[i] - (int)srcY[i];
            oracleSse += (std::uint64_t)(d * d);
        }
        const std::vector<std::uint16_t>* chromaSrc[2] = {&srcU, &srcV};
        for (int plane = 0; plane < 2; ++plane) {
            const std::vector<std::uint16_t>& srcC = *chromaSrc[plane];
            std::int16_t cres[1024];
            for (int i = 0; i < 1024; ++i) cres[i] = (std::int16_t)((int)srcC[i] - (int)base);
            transforms::TxfmParamHb ctp{};
            ctp.txType = transforms::TxType::DCT_DCT;
            ctp.txSize = transforms::TxSize::TX_32X32;
            ctp.lossless = 0;
            ctp.bd = bd;
            ctp.isHbd = 1;
            ctp.eob = 0;
            std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
            transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
            std::uint16_t ceob = 0;
            transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
            std::uint16_t rec[1024];
            for (int i = 0; i < 1024; ++i) rec[i] = base;
            if (ceob > 0)
                transforms::invTxfm2dAddHb32x32(cdq, rec, 32, rec, 32,
                                                transforms::TxType::DCT_DCT, bd);
            for (int i = 0; i < 1024; ++i) {
                const int d = (int)rec[i] - (int)srcC[i];
                oracleSse += (std::uint64_t)(d * d);
            }
        }

        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = 32;
        in.srcV = srcV.data();
        in.srcStrideV = 32;
        in.refY = refYc;
        in.refStrideY = strideY;
        in.refU = refUc;
        in.refStrideU = strideC;
        in.refV = refVc;
        in.refStrideV = strideC;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = bd;
        in.monochrome = false;
        in.qindex = 100;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterHbdRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
        CAPTURE(bd);
        REQUIRE(chosen == 0u);
        CHECK(rr.evaluated == 1u);
        CHECK(rr.candHbdSse[0] == oracleSse);
        const std::uint64_t predSse = (std::uint64_t)4096 * aY * aY +
                                      (std::uint64_t)1024 * aU * aU +
                                      (std::uint64_t)1024 * aV * aV;
        CHECK(oracleSse > 0u);
        CHECK(oracleSse < predSse);
        CHECK(rr.candHbdRate[0] > tr.cands[0].fastLumaRate);
        CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                                      (std::int64_t)rr.candHbdRate[0],
                                                      (std::int64_t)rr.candHbdSse[0]));
        CHECK(rr.chosenCost == rr.candCost[0]);
    }
}

// Steering item 1, slice 1/3: when every HBD TU end-of-blocks to zero,
// svt_aom_full_cost takes its no-coefficient arm (skipFacBits[0][1], no
// coefficient or TX-size bits) and the leaf emits skip=1: reconstruction =
// prediction, distortion = prediction SSE. This holds with skipSearch off or
// on (there is no residual to code).
TEST_CASE("HBD re-rank: zero-coefficient residual is coded as skip with the fullCost no-coeff rate") {
    for (int bd : {10, 12}) {
        const int factor = 1 << (bd - 10);
        const std::uint16_t base = (std::uint16_t)(200 * factor);
        const int delta = 3 * factor;
        std::vector<std::uint16_t> srcY(64 * 64), refY(64 * 64);
        std::vector<std::uint16_t> srcU(32 * 32), refU(32 * 32), srcV(32 * 32), refV(32 * 32);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refY[i] = base;
            // High-frequency residual at qindex 220: every TU quantizes to eob 0.
            srcY[i] = (std::uint16_t)(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < 32 * 32; ++i) {
            refU[i] = base;
            srcU[i] = base;
            refV[i] = base;
            srcV[i] = base;
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint16_t> padY = makePaddedRef(refY, 64, 64, 16, &strideY);
        const std::vector<std::uint16_t> padU = makePaddedRef(refU, 32, 32, 16, &strideC);
        const std::vector<std::uint16_t> padV = makePaddedRef(refV, 32, 32, 16, &strideC);
        const std::uint16_t* refYc = padY.data() + (std::size_t)16 * strideY + 16;
        const std::uint16_t* refUc = padU.data() + (std::size_t)16 * strideC + 16;
        const std::uint16_t* refVc = padV.data() + (std::size_t)16 * strideC + 16;
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 220, 1);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = 32;
        in.srcV = srcV.data();
        in.srcStrideV = 32;
        in.refY = refYc;
        in.refStrideY = strideY;
        in.refU = refUc;
        in.refStrideU = strideC;
        in.refV = refVc;
        in.refStrideV = strideC;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = bd;
        in.monochrome = false;
        in.qindex = 220;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        const std::uint64_t predSse = (std::uint64_t)4096 * delta * delta;
        for (int skipSearch : {0, 1}) {
            in.skipSearch = skipSearch;
            pipeline::InterHbdRerankResult rr{};
            CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rr) == 0u);
            CAPTURE(bd);
            CAPTURE(skipSearch);
            CHECK(rr.candHbdSkip[0] == 1u);
            CHECK(rr.candHbdCoeffBits[0] == 0u);
            CHECK(rr.candHbdSse[0] == predSse);
            CHECK(rr.candHbdRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                           (std::uint64_t)tables->me.skipFacBits[0][1]);
            CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                                          (std::int64_t)rr.candHbdRate[0],
                                                          (std::int64_t)rr.candHbdSse[0]));
            CHECK(rr.chosenCost == rr.candCost[0]);
        }
    }
}

// Steering item 1, slice 3: the lossy HBD rate follows svt_aom_full_cost
// (rd_cost.c:1349-1470): modeRate = fastLumaRate + fastChromaRate +
// coeffBits + nonSkipTxSizeBits + skipFacBits[0][0] for a coded residual,
// where nonSkipTxSizeBits is getTxSizeBits for the chosen TX depth with the
// 64x64 decision cell's zero neighbor TX context and skipFacBits comes from
// the same default inter rate tables the search uses.
TEST_CASE("HBD re-rank: lossy rate follows the reference fullCost components") {
    for (int bd : {10, 12}) {
        const int factor = 1 << (bd - 10);
        const std::uint16_t base = (std::uint16_t)(400 * factor);
        const int delta = 150 * factor;
        std::vector<std::uint16_t> srcY(64 * 64), refY(64 * 64);
        std::vector<std::uint16_t> srcU(32 * 32), refU(32 * 32), srcV(32 * 32), refV(32 * 32);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refY[i] = base;
            srcY[i] = (std::uint16_t)(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < 32 * 32; ++i) {
            refU[i] = base;
            srcU[i] = base;
            refV[i] = base;
            srcV[i] = base;
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint16_t> padY = makePaddedRef(refY, 64, 64, 16, &strideY);
        const std::vector<std::uint16_t> padU = makePaddedRef(refU, 32, 32, 16, &strideC);
        const std::vector<std::uint16_t> padV = makePaddedRef(refV, 32, 32, 16, &strideC);
        const std::uint16_t* refYc = padY.data() + (std::size_t)16 * strideY + 16;
        const std::uint16_t* refUc = padU.data() + (std::size_t)16 * strideC + 16;
        const std::uint16_t* refVc = padV.data() + (std::size_t)16 * strideC + 16;
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 10, 1);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = 32;
        in.srcV = srcV.data();
        in.srcStrideV = 32;
        in.refY = refYc;
        in.refStrideY = strideY;
        in.refU = refUc;
        in.refStrideU = strideC;
        in.refV = refVc;
        in.refStrideV = strideC;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = bd;
        in.monochrome = false;
        in.qindex = 10;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;

        // Oracle for getTxSizeBits depth 0 with the 64x64 leaf's zero TX context
        // (configureFullRd: miRow=miCol=0, up/left unavailable, edges 0).
        std::uint8_t above[16] = {0}, left[16] = {0};
        const std::uint8_t zero[16] = {0};
        l16_rdo::FullCostCtx fc{};
        fc.me = &tables->me;
        fc.txMode = l16_rdo::kTxModeSelect;
        fc.skipCoeffCtx = 0;
        fc.skipModeCtx = 0;
        fc.tuneSsimLevel = 0;
        fc.shutFastRate = 0;
        fc.blkSkipDecision = 1;
        fc.bsize = static_cast<std::int32_t>(entropy::BLOCK_64X64);
        fc.bwidth = 64;
        fc.bheight = 64;
        fc.blkOrgX = 0;
        fc.blkOrgY = 0;
        fc.upAvailable = 0;
        fc.leftAvailable = 0;
        fc.aboveBsize = 0;
        fc.leftBsize = 0;
        fc.aboveInter = 0;
        fc.leftInter = 0;
        fc.mbToRightEdge = 0;
        fc.mbToBottomEdge = 0;
        fc.txfmAbovePtr = zero;
        fc.txfmLeftPtr = zero;
        fc.aboveTxfmCtx = above;
        fc.leftTxfmCtx = left;
        l16_rdo::FullCostCand cand{};
        cand.refFrame[0] = 1;  // LAST_FRAME
        cand.useIntrabc = 0;
        const std::uint64_t txSizeBits = l16_rdo::getTxSizeBits(fc, cand, 0, true);
        const std::uint64_t skipFacCoded = (std::uint64_t)tables->me.skipFacBits[0][0];

        pipeline::InterHbdRerankResult rr{};
        CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rr) == 0u);
        CAPTURE(bd);
        CHECK(rr.candHbdSkip[0] == 0u);
        CHECK(rr.candHbdCoeffBits[0] > 0u);
        CHECK(rr.candHbdSse[0] < (std::uint64_t)4096 * delta * delta);
        CHECK(txSizeBits > 0u);
        CHECK(rr.candHbdRate[0] ==
              tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate + rr.candHbdCoeffBits[0] +
                  txSizeBits + skipFacCoded);

        // fastChromaRate is part of the fullCost mode rate.
        tr.cands[0].fastChromaRate = 37;
        pipeline::InterHbdRerankResult rrC{};
        CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rrC) == 0u);
        CHECK(rrC.candHbdRate[0] == rr.candHbdRate[0] + 37u);

        // With skipSearch on, a coded high-frequency residual whose TX_64X64
        // reconstruction saves less distortion than its coefficient bits cost
        // is coded as skip (strict-< reference fullCost skip decision): rate is
        // fastLumaRate + fastChromaRate + skipFacBits[0][1] (inter skip has no
        // TX-size symbol bits) and reconstruction stays the prediction.
        tr.cands[0].fastChromaRate = 0;
        in.skipSearch = 1;
        pipeline::InterHbdRerankResult rrS{};
        CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rrS) == 0u);
        CAPTURE(bd);
        CHECK(rrS.candHbdSkip[0] == 1u);
        CHECK(rrS.candHbdCoeffBits[0] == 0u);
        const std::uint64_t predSse = (std::uint64_t)4096 * delta * delta;
        CHECK(rrS.candHbdSse[0] == predSse);
        CHECK(rrS.candHbdRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                     (std::uint64_t)tables->me.skipFacBits[0][1]);
        CHECK(rrS.candCost[0] < rr.candCost[0]);
    }
}

// Steering item 1, slice 2: the HBD re-rank searches the two TX depths the
// ENC_MR TXS inter class admits for a 64x64 block (getEndTxDepth 2 capped by
// interClassMaxDepthSq 1): depth 0 = one TX_64X64, depth 1 = four TX_32X32
// luma TUs. A 64x64 checkerboard residual has its energy at the Nyquist
// corner, which the compacted 32x32 TX_64X64 token domain cannot represent;
// the four TX_32X32 TUs capture it, so txSearch picks depth 1 and lowers the
// HBD RD cost. Without txSearch the old depth-0 contract is kept.
TEST_CASE("HBD re-rank: TX search picks depth 1 when four TX_32X32 TUs beat one TX_64X64") {
    for (int bd : {10, 12}) {
        const int factor = 1 << (bd - 10);
        const std::uint16_t base = (std::uint16_t)(400 * factor);
        const int delta = 150 * factor;
        std::vector<std::uint16_t> srcY(64 * 64), refY(64 * 64);
        std::vector<std::uint16_t> srcU(32 * 32), refU(32 * 32), srcV(32 * 32), refV(32 * 32);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refY[i] = base;
            srcY[i] = (std::uint16_t)(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < 32 * 32; ++i) {
            refU[i] = base;
            srcU[i] = base;
            refV[i] = base;
            srcV[i] = base;
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint16_t> padY = makePaddedRef(refY, 64, 64, 16, &strideY);
        const std::vector<std::uint16_t> padU = makePaddedRef(refU, 32, 32, 16, &strideC);
        const std::vector<std::uint16_t> padV = makePaddedRef(refV, 32, 32, 16, &strideC);
        const std::uint16_t* refYc = padY.data() + (std::size_t)16 * strideY + 16;
        const std::uint16_t* refUc = padU.data() + (std::size_t)16 * strideC + 16;
        const std::uint16_t* refVc = padV.data() + (std::size_t)16 * strideC + 16;
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = 32;
        in.srcV = srcV.data();
        in.srcStrideV = 32;
        in.refY = refYc;
        in.refStrideY = strideY;
        in.refU = refUc;
        in.refStrideU = strideC;
        in.refV = refVc;
        in.refStrideV = strideC;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = bd;
        in.monochrome = false;
        in.qindex = 10;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;

        // TX search off: the residual-only depth-0 contract is unchanged.
        pipeline::InterHbdRerankResult rr0{};
        CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rr0) == 0u);
        CHECK(rr0.candHbdTxDepth[0] == 0u);

        in.txSearch = 1;
        pipeline::InterHbdRerankResult rr{};
        CHECK(pipeline::chooseInterHbdCandidate(tr, in, &rr) == 0u);
        CAPTURE(bd);
        CHECK(rr.candHbdTxDepth[0] == 1u);
        CHECK(rr.candHbdSse[0] < rr0.candHbdSse[0]);
        CHECK(rr.candCost[0] < rr0.candCost[0]);
        CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                                      (std::int64_t)rr.candHbdRate[0],
                                                      (std::int64_t)rr.candHbdSse[0]));
        CHECK(rr.chosenCost == rr.candCost[0]);
    }
}

// Steering item 1/3: the HBD 4:4:4/4:2:2 low-delay P leaf uses the HBD skip
// decision from chooseInterHbdCandidate. A P frame identical to its reference
// has zero residual (every TU eobs to zero), so the fullCost no-coefficient arm
// selects skip=1 and the emitter codes the block as skip (recon stays the
// prediction); F1FrameDecision reports the signalled skip flag.
TEST_CASE("HBD 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip") {
    for (int bd : {10, 12}) {
        for (int f422 : {0, 1}) {
            const int w = 64, h = 64;
            const int cw = f422 ? 32 : 64, ch = 64;
            const std::uint16_t value = static_cast<std::uint16_t>(512 * (1 << (bd - 10)));
            std::vector<std::uint16_t> srcY((std::size_t)w * h, value);
            std::vector<std::uint16_t> srcU((std::size_t)cw * ch, value);
            std::vector<std::uint16_t> srcV((std::size_t)cw * ch, value);
            l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
                4, false, w, h, false, true, false, false, f422 ? false : true, f422 ? true : false,
                bd);
            CAPTURE(bd);
            CAPTURE(f422);
            REQUIRE(enc != nullptr);
            std::vector<std::uint8_t> dst(1u << 20);
            std::vector<std::uint16_t> recY((std::size_t)w * h, 0);
            std::vector<std::uint16_t> recU((std::size_t)cw * ch, 0);
            std::vector<std::uint16_t> recV((std::size_t)cw * ch, 0);
            l19_encoder::F1FrameDecision d0{};
            const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY.data(), srcU.data(), srcV.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d0, 100, 33847u, 30.0, w, h, 0);
            REQUIRE(tu0 > 0u);
            // P-frame source = frame-0 recon: the reference is identical, so the
            // whole 64x64 block has zero residual.
            const std::vector<std::uint16_t> srcY2 = recY;
            const std::vector<std::uint16_t> srcU2 = recU;
            const std::vector<std::uint16_t> srcV2 = recV;
            l19_encoder::F1FrameDecision d1{};
            const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY2.data(), srcU2.data(), srcV2.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d1, 100, 33847u, 30.0, w, h, 0);
            REQUIRE(tu1 > 0u);
            CHECK(d1.skip == 1u);
            CHECK(recY == srcY2);
            l19_encoder::lowDelayPDestroy(enc);
        }
    }
}

// Steering item 3: the 8-bit 4:4:4/4:2:2 low-delay P leaf uses the skip
// decision from chooseInterCandidate. A P frame identical to its reference has
// zero residual (every TU eobs to zero), so the fullCost no-coefficient arm
// selects skip=1 and the emitter codes the block as skip (recon stays the
// prediction); F1FrameDecision reports the signalled skip flag.
TEST_CASE("8-bit 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip") {
    for (int f422 : {0, 1}) {
        const int w = 64, h = 64;
        const int cw = f422 ? 32 : 64, ch = 64;
        const std::uint8_t value = 128;
        pixels::Plane srcY(w, h, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY.at(x, y) = value;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU.at(x, y) = value;
                srcV.at(x, y) = value;
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, w, h, false, false, false, false, f422 ? false : true, f422 ? true : false, 8);
        CAPTURE(f422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20);
        pixels::Plane recY(w, h, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::F1FrameDecision d0{};
        const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY, srcU, srcV, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY, &recU,
            &recV, &d0, 100, 33847u, 30.0, w, h, 0);
        REQUIRE(tu0 > 0u);
        // P-frame source = frame-0 recon: the reference is identical, so the
        // whole 64x64 block has zero residual.
        pixels::Plane srcY2(w, h, 8), srcU2(cw, ch, 8), srcV2(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY2.at(x, y) = recY.at(x, y);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU2.at(x, y) = recU.at(x, y);
                srcV2.at(x, y) = recV.at(x, y);
            }
        l19_encoder::F1FrameDecision d1{};
        const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY2, srcU2, srcV2, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY,
            &recU, &recV, &d1, 100, 33847u, 30.0, w, h, 0);
        REQUIRE(tu1 > 0u);
        CHECK(d1.skip == 1u);
        bool reconOk = true;
        for (int y = 0; y < h && reconOk; ++y)
            for (int x = 0; x < w; ++x)
                if (recY.at(x, y) != srcY2.at(x, y)) {
                    reconOk = false;
                    break;
                }
        CHECK(reconOk);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// Reference full_cost (rd_cost.c:1372, 1380-1415, :1754-1755) plus
// mode_decision.c:3819 / adaptive_mv_pred.c:1463: at lossless qindex == 0 a
// coded residual is never signalled skip (the lossless-segment gate), while a
// block with no coefficients is signalled skip=1 with no coefficient symbols
// and reconstruction = prediction. A P frame identical to its reference has
// zero residual, so the lossless low-delay P leaf must emit skip=1 with
// recon == source, and its re-rank prices the block with the fullCost
// no-coefficient rate (fastLumaRate + fastChromaRate + skipFacBits[0][1]).
TEST_CASE("lossless low-delay P: zero-residual P frame is coded as skip") {
    // 8-bit 4:4:4 / 4:2:2: chooseInterCandidate lossless re-rank.
    for (int f422 : {0, 1}) {
        const int w = 64, h = 64;
        const int cw = f422 ? 32 : 64, ch = 64;
        const std::uint8_t value = 128;
        pixels::Plane srcY(w, h, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY.at(x, y) = value;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU.at(x, y) = value;
                srcV.at(x, y) = value;
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, w, h, false, false, false, false, f422 ? false : true, f422 ? true : false, 8);
        CAPTURE(f422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20);
        pixels::Plane recY(w, h, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::F1FrameDecision d0{};
        const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY, srcU, srcV, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY, &recU,
            &recV, &d0, 0, 33847u, 30.0, w, h, 0);
        REQUIRE(tu0 > 0u);
        pixels::Plane srcY2(w, h, 8), srcU2(cw, ch, 8), srcV2(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY2.at(x, y) = recY.at(x, y);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU2.at(x, y) = recU.at(x, y);
                srcV2.at(x, y) = recV.at(x, y);
            }
        l19_encoder::F1FrameDecision d1{};
        const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY2, srcU2, srcV2, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY,
            &recU, &recV, &d1, 0, 33847u, 30.0, w, h, 0);
        REQUIRE(tu1 > 0u);
        CHECK(d1.skip == 1u);
        bool reconOk = true;
        for (int y = 0; y < h && reconOk; ++y)
            for (int x = 0; x < w; ++x)
                if (recY.at(x, y) != srcY2.at(x, y)) reconOk = false;
        CHECK(reconOk);
        l19_encoder::lowDelayPDestroy(enc);
    }
    // 8-bit 4:2:0 / monochrome: the 8-bit full-RD searched path.
    for (int mono : {0, 1}) {
        const int w = 64, h = 64;
        const int cw = 32, ch = 32;  // geometry check requires 32x32 chroma planes
        const std::uint8_t value = 128;
        pixels::Plane srcY(w, h, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY.at(x, y) = value;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU.at(x, y) = value;
                srcV.at(x, y) = value;
            }
        l19_encoder::LowDelayPEncoder* enc =
            l19_encoder::lowDelayPCreate(4, false, w, h, mono != 0, false, false, false, false, false, 8);
        CAPTURE(mono);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20);
        pixels::Plane recY(w, h, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::F1FrameDecision d0{};
        const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY, srcU, srcV, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY, &recU,
            &recV, &d0, 0, 33847u, 30.0, w, h, 0);
        REQUIRE(tu0 > 0u);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY.at(x, y) = recY.at(x, y);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU.at(x, y) = recU.at(x, y);
                srcV.at(x, y) = recV.at(x, y);
            }
        l19_encoder::F1FrameDecision d1{};
        const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY, srcU, srcV, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY, &recU,
            &recV, &d1, 0, 33847u, 30.0, w, h, 0);
        REQUIRE(tu1 > 0u);
        CHECK(d1.skip == 1u);
        bool reconOk = true;
        for (int y = 0; y < h && reconOk; ++y)
            for (int x = 0; x < w; ++x)
                if (recY.at(x, y) != srcY.at(x, y)) reconOk = false;
        CHECK(reconOk);
        l19_encoder::lowDelayPDestroy(enc);
    }
    // 10/12-bit 4:2:0 / monochrome and 4:4:4 / 4:2:2: chooseInterHbdCandidate.
    for (int bd : {10, 12}) {
        const int factor = 1 << (bd - 10);
        const std::uint16_t value = static_cast<std::uint16_t>(512 * factor);
        for (int f422 : {0, 1}) {
            const int w = 64, h = 64;
            const int cw = f422 ? 32 : 64, ch = 64;
            std::vector<std::uint16_t> srcY((std::size_t)w * h, value);
            std::vector<std::uint16_t> srcU((std::size_t)cw * ch, value);
            std::vector<std::uint16_t> srcV((std::size_t)cw * ch, value);
            l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
                4, false, w, h, false, true, false, false, f422 ? false : true, f422 ? true : false,
                bd);
            CAPTURE(bd);
            CAPTURE(f422);
            REQUIRE(enc != nullptr);
            std::vector<std::uint8_t> dst(1u << 20);
            std::vector<std::uint16_t> recY((std::size_t)w * h, 0);
            std::vector<std::uint16_t> recU((std::size_t)cw * ch, 0);
            std::vector<std::uint16_t> recV((std::size_t)cw * ch, 0);
            l19_encoder::F1FrameDecision d0{};
            const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY.data(), srcU.data(), srcV.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d0, 0, 33847u, 30.0, w, h, 0);
            REQUIRE(tu0 > 0u);
            const std::vector<std::uint16_t> srcY2 = recY;
            const std::vector<std::uint16_t> srcU2 = recU;
            const std::vector<std::uint16_t> srcV2 = recV;
            l19_encoder::F1FrameDecision d1{};
            const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY2.data(), srcU2.data(), srcV2.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d1, 0, 33847u, 30.0, w, h, 0);
            REQUIRE(tu1 > 0u);
            CHECK(d1.skip == 1u);
            CHECK(recY == srcY2);
            CHECK(recU == srcU2);
            CHECK(recV == srcV2);
            l19_encoder::lowDelayPDestroy(enc);
        }
        for (int mono : {0, 1}) {
            const int w = 64, h = 64;
            const int cw = 32, ch = 32;  // geometry check requires 32x32 chroma planes
            std::vector<std::uint16_t> srcY((std::size_t)w * h, value);
            std::vector<std::uint16_t> srcU((std::size_t)cw * ch, value);
            std::vector<std::uint16_t> srcV((std::size_t)cw * ch, value);
            l19_encoder::LowDelayPEncoder* enc =
                l19_encoder::lowDelayPCreate(4, false, w, h, mono != 0, true, false, false, false, false, bd);
            CAPTURE(bd);
            CAPTURE(mono);
            REQUIRE(enc != nullptr);
            std::vector<std::uint8_t> dst(1u << 20);
            std::vector<std::uint16_t> recY((std::size_t)w * h, 0);
            std::vector<std::uint16_t> recU((std::size_t)cw * ch, 0);
            std::vector<std::uint16_t> recV((std::size_t)cw * ch, 0);
            l19_encoder::F1FrameDecision d0{};
            const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY.data(), srcU.data(), srcV.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d0, 0, 33847u, 30.0, w, h, 0);
            REQUIRE(tu0 > 0u);
            const std::vector<std::uint16_t> srcY2 = recY;
            const std::vector<std::uint16_t> srcU2 = recU;
            const std::vector<std::uint16_t> srcV2 = recV;
            l19_encoder::F1FrameDecision d1{};
            const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY2.data(), srcU2.data(), srcV2.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d1, 0, 33847u, 30.0, w, h, 0);
            REQUIRE(tu1 > 0u);
            CHECK(d1.skip == 1u);
            CHECK(recY == srcY2);
            if (!mono) {
                CHECK(recU == srcU2);
                CHECK(recV == srcV2);
            }
            l19_encoder::lowDelayPDestroy(enc);
        }
    }
}

// Steering item 1/3: the HBD 4:4:4/4:2:2 low-delay P leaf uses the HBD TX-depth
// decision from chooseInterHbdCandidate. A P frame whose residual is a 64x64
// checkerboard has its energy at the Nyquist corner, which the compacted 32x32
// TX_64X64 token domain cannot represent; four TX_32X32 luma TUs capture it, so
// txSearch picks depth 1 and F1FrameDecision reports txDepth 1.
TEST_CASE("HBD 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual") {
    for (int bd : {10, 12}) {
        for (int f422 : {0, 1}) {
            const int w = 64, h = 64;
            const int cw = f422 ? 32 : 64, ch = 64;
            const int factor = 1 << (bd - 10);
            const std::uint16_t base = static_cast<std::uint16_t>(512 * factor);
            const int delta = 150 * factor;
            std::vector<std::uint16_t> srcY((std::size_t)w * h, base);
            std::vector<std::uint16_t> srcU((std::size_t)cw * ch, base);
            std::vector<std::uint16_t> srcV((std::size_t)cw * ch, base);
            l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
                4, false, w, h, false, true, false, false, f422 ? false : true, f422 ? true : false,
                bd);
            CAPTURE(bd);
            CAPTURE(f422);
            REQUIRE(enc != nullptr);
            std::vector<std::uint8_t> dst(1u << 20);
            std::vector<std::uint16_t> recY((std::size_t)w * h, 0);
            std::vector<std::uint16_t> recU((std::size_t)cw * ch, 0);
            std::vector<std::uint16_t> recV((std::size_t)cw * ch, 0);
            l19_encoder::F1FrameDecision d0{};
            const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY.data(), srcU.data(), srcV.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d0, 100, 33847u, 30.0, w, h, 0);
            REQUIRE(tu0 > 0u);
            // P-frame source: frame-0 recon plus a checkerboard luma residual;
            // chroma source = frame-0 recon (zero chroma residual).
            std::vector<std::uint16_t> srcY2((std::size_t)w * h);
            for (int i = 0; i < w * h; ++i) {
                const int x = i % w, y = i / w;
                srcY2[i] = static_cast<std::uint16_t>(
                    static_cast<int>(recY[i]) + (((x + y) & 1) ? delta : -delta));
            }
            const std::vector<std::uint16_t> srcU2 = recU;
            const std::vector<std::uint16_t> srcV2 = recV;
            l19_encoder::F1FrameDecision d1{};
            const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame10(
                enc, srcY2.data(), srcU2.data(), srcV2.data(), dst.data(),
                static_cast<std::uint32_t>(dst.size()), recY.data(), recU.data(), recV.data(),
                &d1, 100, 33847u, 30.0, w, h, 0);
            REQUIRE(tu1 > 0u);
            CHECK(d1.skip == 0u);
            CHECK(d1.txDepth == 1u);
            l19_encoder::lowDelayPDestroy(enc);
        }
    }
}

// Steering item 3: the 8-bit 4:4:4/4:2:2 low-delay P leaf uses the TX-depth
// decision from chooseInterCandidate. A P frame whose residual is a 64x64
// checkerboard has its energy at the Nyquist corner, which the compacted 32x32
// TX_64X64 token domain cannot represent; four TX_32X32 luma TUs capture it, so
// txSearch picks depth 1 and F1FrameDecision reports txDepth 1.
TEST_CASE("8-bit 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual") {
    for (int f422 : {0, 1}) {
        const int w = 64, h = 64;
        const int cw = f422 ? 32 : 64, ch = 64;
        const std::uint8_t base = 100;
        const int delta = 70;
        pixels::Plane srcY(w, h, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) srcY.at(x, y) = base;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU.at(x, y) = base;
                srcV.at(x, y) = base;
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, w, h, false, false, false, false, f422 ? false : true, f422 ? true : false, 8);
        CAPTURE(f422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20);
        pixels::Plane recY(w, h, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::F1FrameDecision d0{};
        const std::uint32_t tu0 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY, srcU, srcV, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY, &recU,
            &recV, &d0, 100, 33847u, 30.0, w, h, 0);
        REQUIRE(tu0 > 0u);
        // P-frame source: frame-0 recon plus a checkerboard luma residual;
        // chroma source = frame-0 recon (zero chroma residual).
        pixels::Plane srcY2(w, h, 8), srcU2(cw, ch, 8), srcV2(cw, ch, 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                srcY2.at(x, y) = static_cast<std::uint8_t>(
                    static_cast<int>(recY.at(x, y)) + (((x + y) & 1) ? delta : -delta));
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                srcU2.at(x, y) = recU.at(x, y);
                srcV2.at(x, y) = recV.at(x, y);
            }
        l19_encoder::F1FrameDecision d1{};
        const std::uint32_t tu1 = l19_encoder::lowDelayPEncodeFrame(
            enc, srcY2, srcU2, srcV2, dst.data(), static_cast<std::uint32_t>(dst.size()), &recY,
            &recU, &recV, &d1, 100, 33847u, 30.0, w, h, 0);
        REQUIRE(tu1 > 0u);
        CHECK(d1.skip == 0u);
        CHECK(d1.txDepth == 1u);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// Steering item 3: searched 4:4:4 / 4:2:2 low-delay P. The l19 prediction wall
// must predict luma and both chroma planes at the searched MV with the real
// chroma subsampling: 4:4:4 subsampling (0,0); 4:2:2 subsampling (1,0), where
// one chroma pixel is 2 luma pixels horizontally and 1 vertically.
TEST_CASE("4:4:4/4:2:2 inter prediction: searched MV predicts luma and chroma at real subsampling") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const std::uint8_t ssX = chroma444 ? 0 : 1;
        const std::uint8_t ssY = 0;
        const int mvX = chroma444 ? 8 : 16;  // q3: +1 luma px (444) / +2 luma px (422)
        // Reference planes with a border so the +MV read is in bounds.
        const int kPad = 16;
        pixels::Plane refY(64, 64, kPad), refU(cw, ch, kPad), refV(cw, ch, kPad);
        auto pat = [](int r, int c, int salt) {
            return static_cast<std::uint8_t>((r * 13 + c * 7 + salt * 29 + 40) & 0xFF);
        };
        for (int y = -kPad; y < 64 + kPad; ++y) {
            const int sy = std::max(0, std::min(63, y));
            for (int x = -kPad; x < 64 + kPad; ++x) {
                const int sx = std::max(0, std::min(63, x));
                refY.at(x, y) = pat(sy, sx, 0);
            }
        }
        for (int y = -kPad; y < ch + kPad; ++y) {
            const int sy = std::max(0, std::min(ch - 1, y));
            for (int x = -kPad; x < cw + kPad; ++x) {
                const int sx = std::max(0, std::min(cw - 1, x));
                refU.at(x, y) = pat(sy, sx, 1);
                refV.at(x, y) = pat(sy, sx, 2);
            }
        }

        pipeline::cl::ClEdCtx ed{};
        ed.bsize = entropy::BLOCK_64X64;
        ed.bwidth = 64;
        ed.bheight = 64;
        ed.bwidth_uv = static_cast<std::uint16_t>(cw);
        ed.bheight_uv = static_cast<std::uint16_t>(ch);
        ed.sq_size = 64;
        pipeline::cl::ClBlk blk{};
        blk.block_mi.mode = static_cast<l16_rdo::PredictionMode>(15);  // NEWMV
        blk.block_mi.ref_frame[0] = 1;  // LAST_FRAME
        blk.block_mi.interp_filters = 0;  // EIGHTAP_REGULAR
        blk.block_mi.motion_mode = 0;
        blk.block_mi.mv[0][0] = mvX;
        blk.block_mi.mv[0][1] = 0;
        pipeline::cl::InterPredictionArgs a{};
        a.blk = &blk;
        a.bsize = entropy::BLOCK_64X64;
        a.shape = 0;
        a.blk_org_x = 0;
        a.blk_org_y = 0;
        a.component_mask = pipeline::cl::kPictureBufferDescFullMask;
        a.encoder_bit_depth = 8;
        a.is_16bit = 0;
        a.ref_pic_l0 = &refY.at(0, 0);
        a.ref_l0_stride = static_cast<std::uint32_t>(refY.stride());
        a.ref_pic_u = &refU.at(0, 0);
        a.ref_u_stride = static_cast<std::uint32_t>(refU.stride());
        a.ref_pic_v = &refV.at(0, 0);
        a.ref_v_stride = static_cast<std::uint32_t>(refV.stride());
        a.frame_width = 64;
        a.frame_height = 64;
        a.super_block_size = 64;
        a.mb_to_left_edge = 0;
        a.mb_to_right_edge = 0;
        a.mb_to_top_edge = 0;
        a.mb_to_bottom_edge = 0;
        a.subsampling_x = ssX;
        a.subsampling_y = ssY;
        pixels::Plane recY(64, 64, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::interPredictAdapter(
            ed, a, nullptr, nullptr, nullptr, &recY.at(0, 0),
            static_cast<std::uint32_t>(recY.stride()), &recU.at(0, 0),
            static_cast<std::uint32_t>(recU.stride()), &recV.at(0, 0),
            static_cast<std::uint32_t>(recV.stride()));
        CAPTURE(chroma444);
        const int lumaShift = chroma444 ? 1 : 2;
        for (int r = 0; r < 64; ++r) {
            for (int c = 0; c < 64; ++c) {
                const int sc = std::min(63, c + lumaShift);
                CHECK((int)recY.at(c, r) == (int)pat(r, sc, 0));
            }
        }
        const int chromaShift = 1;
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                const int sc = std::min(cw - 1, c + chromaShift);
                CHECK((int)recU.at(c, r) == (int)pat(r, sc, 1));
                CHECK((int)recV.at(c, r) == (int)pat(r, sc, 2));
            }
        }
    }
}

// Steering item 3: the searched 4:4:4 / 4:2:2 inter leaf predicts at the
// searched mode/MV, writes the searched symbols and codes the residual against
// that prediction. With a full-pel searched MV and a source equal to the
// prediction, the lossless residual is exactly zero and the recon equals the
// source on all planes.
TEST_CASE("4:4:4/4:2:2 searched inter leaf: searched-MV prediction and lossless residual") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const int mvX = chroma444 ? 8 : 16;  // +1 luma px (444) / +2 luma px (422)
        const int lumaShift = chroma444 ? 1 : 2;
        const int chromaShift = 1;
        const int kPad = 16;
        pixels::Plane refY(64, 64, kPad), refU(cw, ch, kPad), refV(cw, ch, kPad);
        auto pat = [](int r, int c, int salt) {
            return static_cast<std::uint8_t>((r * 13 + c * 7 + salt * 29 + 40) & 0xFF);
        };
        for (int y = -kPad; y < 64 + kPad; ++y) {
            const int sy = std::max(0, std::min(63, y));
            for (int x = -kPad; x < 64 + kPad; ++x) {
                const int sx = std::max(0, std::min(63, x));
                refY.at(x, y) = pat(sy, sx, 0);
            }
        }
        for (int y = -kPad; y < ch + kPad; ++y) {
            const int sy = std::max(0, std::min(ch - 1, y));
            for (int x = -kPad; x < cw + kPad; ++x) {
                const int sx = std::max(0, std::min(cw - 1, x));
                refU.at(x, y) = pat(sy, sx, 1);
                refV.at(x, y) = pat(sy, sx, 2);
            }
        }
        // Source equals the searched-MV prediction (border-clamped at the tile edge).
        pixels::Plane srcY(64, 64, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                srcY.at(c, r) = pat(r, std::min(63, c + lumaShift), 0);
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                srcU.at(c, r) = pat(r, std::min(cw - 1, c + chromaShift), 1);
                srcV.at(c, r) = pat(r, std::min(cw - 1, c + chromaShift), 2);
            }
        pixels::Plane recY(64, 64, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        pipeline::cl::ClBlk blk{};
        blk.block_mi.mode = static_cast<l16_rdo::PredictionMode>(15);  // NEWMV
        blk.block_mi.ref_frame[0] = 1;  // LAST_FRAME
        blk.block_mi.interp_filters = 0;  // EIGHTAP_REGULAR
        blk.block_mi.motion_mode = 0;
        blk.block_mi.mv[0][0] = mvX;
        blk.block_mi.mv[0][1] = 0;
        blk.predmv[0].as_int = 0;
        blk.predmv[1].as_int = 0;
        blk.drl_index = 0;
        std::vector<std::uint8_t> tile(65536, 0);
        entropy::AomWriter w{};
        w.ec.buf = tile.data();
        entropy::EcFrameContext fc{};
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        std::int32_t coeffsY[4096] = {0}, coeffsU[1024] = {0}, coeffsV[1024] = {0};
        std::uint16_t eobsY[1] = {0}, eobsU[1] = {0}, eobsV[1] = {0};
        pipeline::encodeFrameInterZeroMvChromaQ(
            srcY, srcU, srcV, refY, refU, refV, recY, recU, recV, coeffsY, coeffsU,
            coeffsV, eobsY, eobsU, eobsV, 0 /* lossless */, &w, &fc, &naY, &naU, &naV,
            chroma444, chroma444 ? 0 : 1, nullptr, &blk, &l19_encoder::interPredictAdapter);
        CAPTURE(chroma444);
        REQUIRE(w.pos > 0);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) CHECK((int)recY.at(c, r) == (int)srcY.at(c, r));
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                CHECK((int)recU.at(c, r) == (int)srcU.at(c, r));
                CHECK((int)recV.at(c, r) == (int)srcV.at(c, r));
            }
    }
}

// Steering item 3 / item 1 continuation: HBD re-rank on the real 4:4:4 and
// 4:2:2 planes. Candidate prediction uses the real chroma subsampling and
// distortion/rate cover every chroma sample (TX_32X32 chroma TUs: four for
// 4:4:4, two for 4:2:2).
TEST_CASE("HBD re-rank: 4:4:4/4:2:2 candidates are scored on all real chroma samples") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const int mvX = chroma444 ? 8 : 16;  // +1 chroma px in both formats
        const std::uint16_t base = 512;
        std::vector<std::uint16_t> srcY(64 * 64, base), refYv(64 * 64, base);
        std::vector<std::uint16_t> refU(cw * ch), refV(cw * ch), srcU(cw * ch), srcV(cw * ch);
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                refU[r * cw + c] = static_cast<std::uint16_t>(base + ((r + c) & 3));
                refV[r * cw + c] = static_cast<std::uint16_t>(base + ((r * 3 + c) & 3));
            }
        }
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                const int sc = std::min(cw - 1, c + 1);
                srcU[r * cw + c] = refU[r * cw + sc];
                srcV[r * cw + c] = refV[r * cw + sc];
            }
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint16_t> padY = makePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint16_t> padU = makePaddedRef(refU, cw, ch, 16, &strideC);
        const std::vector<std::uint16_t> padV = makePaddedRef(refV, cw, ch, 16, &strideC);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 2;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        tr.cands[1] = makeHbdCand(15 /* NEWMV */, mvX, 0, 1000, 2000);
        pipeline::InterHbdRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambdaHbd = kHbdTestLambda;
        in.bitDepth = 10;
        in.monochrome = false;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 100;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterHbdRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
        CAPTURE(chroma444);
        REQUIRE(chosen == 1u);
        CHECK(rr.evaluated == 2u);
        CHECK(rr.candHbdSse[0] > 0u);
        CHECK(rr.candHbdSse[1] == 0u);
        CHECK(rr.candHbdRate[0] >= tr.cands[0].fastLumaRate);
        CHECK(rr.candHbdRate[1] >= tr.cands[1].fastLumaRate);
        for (std::uint32_t i = 0; i < 2; ++i) {
            CHECK(rr.candCost[i] ==
                  (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                        (std::int64_t)rr.candHbdRate[i],
                                        (std::int64_t)rr.candHbdSse[i]));
        }
    }
}

TEST_CASE("HBD re-rank: 4:4:4/4:2:2 lossy chroma reconstruction uses every TX_32X32 chroma TU") {
    for (int bd : {10, 12}) {
        for (int chroma444 : {1, 0}) {
            const int factor = 1 << (bd - 10);
            const int cw = chroma444 ? 64 : 32;
            const int ch = 64;
            const std::uint16_t base = static_cast<std::uint16_t>(200 * factor);
            const int aU = 600 * factor, aV = 500 * factor;
            std::vector<std::uint16_t> srcY(64 * 64, base), refYv(64 * 64, base);
            std::vector<std::uint16_t> srcU(cw * ch, static_cast<std::uint16_t>(base + aU));
            std::vector<std::uint16_t> refU(cw * ch, base);
            std::vector<std::uint16_t> srcV(cw * ch, static_cast<std::uint16_t>(base + aV));
            std::vector<std::uint16_t> refV(cw * ch, base);
            std::uint32_t strideY = 0, strideC = 0;
            const std::vector<std::uint16_t> padY = makePaddedRef(refYv, 64, 64, 16, &strideY);
            const std::vector<std::uint16_t> padU = makePaddedRef(refU, cw, ch, 16, &strideC);
            const std::vector<std::uint16_t> padV = makePaddedRef(refV, cw, ch, 16, &strideC);
            transforms::QuantTables qt{};
            transforms::buildQuantTablesBd(100, bd, qt);
            std::int16_t scan32[1024];
            transforms::defaultScan32x32(scan32);
            std::uint64_t oracleSse = 0;
            // Flat residual oracle over every chroma TX_32X32 TU.
            for (int plane = 0; plane < 2; ++plane) {
                const int aC = plane ? aV : aU;
                for (int ty = 0; ty < ch; ty += 32) {
                    for (int tx = 0; tx < cw; tx += 32) {
                        std::int16_t cres[1024];
                        for (int i = 0; i < 1024; ++i) cres[i] = static_cast<std::int16_t>(aC);
                        transforms::TxfmParamHb ctp{};
                        ctp.txType = transforms::TxType::DCT_DCT;
                        ctp.txSize = transforms::TxSize::TX_32X32;
                        ctp.lossless = 0;
                        ctp.bd = bd;
                        ctp.isHbd = 1;
                        ctp.eob = 0;
                        std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
                        transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
                        std::uint16_t ceob = 0;
                        transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
                        std::uint16_t rec[1024];
                        for (int i = 0; i < 1024; ++i) rec[i] = base;
                        if (ceob > 0)
                            transforms::invTxfm2dAddHb32x32(cdq, rec, 32, rec, 32,
                                                            transforms::TxType::DCT_DCT, bd);
                        for (int i = 0; i < 1024; ++i) {
                            const int d = (int)rec[i] - (int)(base + aC);
                            oracleSse += (std::uint64_t)(d * d);
                        }
                    }
                }
            }
            pipeline::InterDecisionTrace tr{};
            tr.numCands = 1;
            tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
            pipeline::InterHbdRerankInput in{};
            in.srcY = srcY.data();
            in.srcStrideY = 64;
            in.srcU = srcU.data();
            in.srcStrideU = static_cast<std::uint32_t>(cw);
            in.srcV = srcV.data();
            in.srcStrideV = static_cast<std::uint32_t>(cw);
            in.refY = padY.data() + (std::size_t)16 * strideY + 16;
            in.refStrideY = strideY;
            in.refU = padU.data() + (std::size_t)16 * strideC + 16;
            in.refStrideU = strideC;
            in.refV = padV.data() + (std::size_t)16 * strideC + 16;
            in.refStrideV = strideC;
            in.fullLambdaHbd = kHbdTestLambda;
            in.bitDepth = bd;
            in.monochrome = false;
            in.chroma444 = chroma444;
            in.chroma422 = chroma444 ? 0 : 1;
            in.qindex = 100;
            in.allowHighPrecisionMv = 1;
            in.interPredictionFn = &l19_encoder::interPredictAdapter;
            pipeline::InterHbdRerankResult rr{};
            const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
            CAPTURE(bd);
            CAPTURE(chroma444);
            REQUIRE(chosen == 0u);
            CHECK(rr.evaluated == 1u);
            CHECK(rr.candHbdSse[0] == oracleSse);
            CHECK(oracleSse > 0u);
            CHECK(rr.candHbdRate[0] > tr.cands[0].fastLumaRate);
            CHECK(rr.candCost[0] ==
                  (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                        (std::int64_t)rr.candHbdRate[0],
                                        (std::int64_t)rr.candHbdSse[0]));
        }
    }
}

// Steering item 3 continuation: the 8-bit 4:4:4/4:2:2 low-delay P re-rank on
// the real planes. Candidate prediction uses the real chroma subsampling;
// lossless scoring is the real-plane prediction SSE, lossy scoring the real
// 8-bit reconstruction/coefficient-bit chain.
TEST_CASE("8-bit re-rank: lossless 4:4:4/4:2:2 candidates are scored by real-plane WHT bits") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const int mvX = chroma444 ? 8 : 16;  // +1 chroma px in both formats
        const std::uint8_t base = 120;
        std::vector<std::uint8_t> srcY(64 * 64, base), refYv(64 * 64, base);
        std::vector<std::uint8_t> refU(cw * ch), refV(cw * ch), srcU(cw * ch), srcV(cw * ch);
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                refU[r * cw + c] = static_cast<std::uint8_t>(base + ((r + c) & 3));
                refV[r * cw + c] = static_cast<std::uint8_t>(base + ((r * 3 + c) & 3));
            }
        }
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                const int sc = std::min(cw - 1, c + 1);
                srcU[r * cw + c] = refU[r * cw + sc];
                srcV[r * cw + c] = refV[r * cw + sc];
            }
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refU, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refV, cw, ch, 16, &strideC);
        const auto oracle = std::make_unique<LosslessBitOracle>();
        // Lossless recon is exact (SSE 0). Reference full_cost still charges
        // fastLumaRate + fastChromaRate plus skipFacBits (rd_cost.c:1372,
        // 1409-1417; svt_aom_tx_size_bits returns 0 at lossless): candidate 0
        // keeps the zero-MV copy (chroma residual -> coded arm, skip=0, rate =
        // fastLumaRate + fastChromaRate + WHT bits + skipFacBits[0][0]);
        // candidate 1 predicts src exactly (every WHT TU eobs to zero ->
        // block_has_coeff 0 -> skip=1, rate = fastLumaRate + fastChromaRate +
        // skipFacBits[0][1], no coefficient bits: the per-TU txb-skip estimate
        // bits1 is not coded and is dropped by the no-coefficient arm).
        const std::uint64_t bitsY = oracle->plane8(srcY.data(), 64, refYv.data(), 64, 64, 64, 0);
        const std::uint64_t bits0 = bitsY + oracle->plane8(srcU.data(), cw, refU.data(), cw, cw, ch, 1) +
                                    oracle->plane8(srcV.data(), cw, refV.data(), cw, cw, ch, 2);
        const std::uint64_t bits1 = bitsY + oracle->plane8(srcU.data(), cw, srcU.data(), cw, cw, ch, 1) +
                                    oracle->plane8(srcV.data(), cw, srcV.data(), cw, cw, ch, 2);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 2;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        tr.cands[1] = makeHbdCand(15 /* NEWMV */, mvX, 0, 1000, 2000);
        tr.cands[0].fastChromaRate = 37;
        tr.cands[1].fastChromaRate = 41;
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 0, 1);
        const std::uint64_t skipFacCoded = (std::uint64_t)tables->me.skipFacBits[0][0];
        const std::uint64_t skipFacSkip = (std::uint64_t)tables->me.skipFacBits[0][1];
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 0;  // lossless: real-plane WHT coefficient bits, exact recon
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterCandidate(tr, in, &rr);
        CAPTURE(chroma444);
        REQUIRE(chosen == 1u);
        CHECK(rr.evaluated == 2u);
        CHECK(rr.candSse[0] == 0u);
        CHECK(rr.candSse[1] == 0u);
        CHECK(rr.candSkip[0] == 0u);
        CHECK(rr.candSkip[1] == 1u);
        CHECK(rr.candCoeffBits[0] == bits0);
        CHECK(rr.candCoeffBits[1] == 0u);
        CHECK(rr.candRate[0] == tr.cands[0].fastLumaRate + 37u + bits0 + skipFacCoded);
        CHECK(rr.candRate[1] == tr.cands[1].fastLumaRate + 41u + skipFacSkip);
        CHECK(bits0 > bits1);
        for (std::uint32_t i = 0; i < 2; ++i) {
            CHECK(rr.candCost[i] ==
                  (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                        (std::int64_t)rr.candRate[i],
                                        (std::int64_t)rr.candSse[i]));
        }
    }
}

TEST_CASE("8-bit lossless re-rank: flat residual beats an equal-SSE dense residual") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const int mvX = chroma444 ? 8 : 16;  // +1 chroma px in both formats
        const std::uint8_t base = 100;
        const int F = 2;       // flat residual of candidate 1
        const int A = -2 * F;  // impulse at each TU origin: residual0 = F + A there
        // ref: R(c+1) = R(c) + (c % 4 == 0 ? A : 0); src = R(c+1) + F. Candidate
        // 0 (zero-MV) has residual F + A at each TU origin, F elsewhere; its
        // prediction SSE equals flat F (A = -2F) but its WHT has all 16 levels
        // nonzero, while candidate 1 (+1 chroma px) has the flat residual (DC
        // only). Rate scoring must pick the flat residual.
        std::vector<std::uint8_t> srcY(64 * 64, base), refYv(64 * 64, base);
        std::vector<std::uint8_t> refU(cw * ch), refV(cw * ch), srcU(cw * ch), srcV(cw * ch);
        for (int plane = 0; plane < 2; ++plane) {
            std::vector<std::uint8_t>& ref = plane ? refV : refU;
            std::vector<std::uint8_t>& src = plane ? srcV : srcU;
            for (int r = 0; r < ch; ++r) {
                int R = plane ? 180 : 200;
                for (int c = 0; c < cw; ++c) {
                    ref[r * cw + c] = static_cast<std::uint8_t>(R);
                    const int next = R + ((c % 4 == 0) ? A : 0);
                    src[r * cw + c] = static_cast<std::uint8_t>(next + F);
                    R = next;
                }
            }
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refU, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refV, cw, ch, 16, &strideC);
        std::uint64_t predSse0 = 0, predSse1 = 0;
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                const int sc = std::min(cw - 1, c + 1);
                int d0 = (int)refU[r * cw + c] - (int)srcU[r * cw + c];
                predSse0 += (std::uint64_t)(d0 * d0);
                int d1 = (int)refU[r * cw + sc] - (int)srcU[r * cw + c];
                predSse1 += (std::uint64_t)(d1 * d1);
                d0 = (int)refV[r * cw + c] - (int)srcV[r * cw + c];
                predSse0 += (std::uint64_t)(d0 * d0);
                d1 = (int)refV[r * cw + sc] - (int)srcV[r * cw + c];
                predSse1 += (std::uint64_t)(d1 * d1);
            }
        }
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 2;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        tr.cands[1] = makeHbdCand(15 /* NEWMV */, mvX, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 0;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterCandidate(tr, in, &rr);
        CAPTURE(chroma444);
        CHECK(predSse0 == predSse1);
        CHECK(predSse0 > 0u);
        REQUIRE(rr.evaluated == 2u);
        CHECK(rr.candSse[0] == 0u);
        CHECK(rr.candSse[1] == 0u);
        CHECK(rr.candRate[0] > rr.candRate[1]);
        CHECK(chosen == 1u);
    }
}

TEST_CASE("8-bit re-rank: 4:4:4/4:2:2 lossy chroma reconstruction uses every TX_32X32 chroma TU") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        const std::uint8_t base = 100;
        const int aU = 40, aV = 30;
        std::vector<std::uint8_t> srcY(64 * 64, base), refYv(64 * 64, base);
        std::vector<std::uint8_t> srcU(cw * ch), srcV(cw * ch);
        std::vector<std::uint8_t> refU(cw * ch, base);
        std::vector<std::uint8_t> refV(cw * ch, base);
        for (int r = 0; r < ch; ++r) {
            for (int c = 0; c < cw; ++c) {
                srcU[r * cw + c] = static_cast<std::uint8_t>(base + aU + ((r * 5 + c * 3) & 15));
                srcV[r * cw + c] = static_cast<std::uint8_t>(base + aV + ((r * 3 + c * 7) & 15));
            }
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refU, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refV, cw, ch, 16, &strideC);
        transforms::QuantTables qt{};
        transforms::buildQuantTables(100, qt);
        std::int16_t scan32[1024];
        transforms::defaultScan32x32(scan32);
        std::uint64_t oracleSse = 0;
        // Per-TU reconstruction oracle over every chroma TX_32X32 TU.
        for (int plane = 0; plane < 2; ++plane) {
            const std::vector<std::uint8_t>& srcC = plane ? srcV : srcU;
            for (int ty = 0; ty < ch; ty += 32) {
                for (int tx = 0; tx < cw; tx += 32) {
                    std::int16_t cres[1024];
                    for (int r = 0; r < 32; ++r)
                        for (int c = 0; c < 32; ++c)
                            cres[r * 32 + c] = static_cast<std::int16_t>(
                                (int)srcC[(ty + r) * cw + tx + c] - (int)base);
                    std::int32_t cCb[1024] = {0}, cQc[1024] = {0}, cDq[1024] = {0};
                    std::uint16_t ceob = 0;
                    transforms::fwdTxfm2d32x32(cres, cCb, 32, transforms::TxType::DCT_DCT);
                    transforms::quantizeFp32x32(cCb, qt, scan32, cQc, cDq, &ceob);
                    std::uint8_t rec[1024];
                    for (int i = 0; i < 1024; ++i) rec[i] = base;
                    if (ceob > 0)
                        transforms::invTxfm2dAdd32x32(cDq, rec, 32, transforms::TxType::DCT_DCT);
                    for (int r = 0; r < 32; ++r)
                        for (int c = 0; c < 32; ++c) {
                            const int d = (int)rec[r * 32 + c] -
                                          (int)srcC[(ty + r) * cw + tx + c];
                            oracleSse += (std::uint64_t)(d * d);
                        }
                }
            }
        }
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 100;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        pipeline::InterRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterCandidate(tr, in, &rr);
        CAPTURE(chroma444);
        REQUIRE(chosen == 0u);
        CHECK(rr.evaluated == 1u);
        CHECK(rr.candSse[0] == oracleSse);
        CHECK(oracleSse > 0u);
        CHECK(rr.candRate[0] > tr.cands[0].fastLumaRate);
        CHECK(rr.candCost[0] ==
              (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                    (std::int64_t)rr.candRate[0],
                                    (std::int64_t)rr.candSse[0]));
    }
}

// Steering item 3: the 8-bit 4:4:4/4:2:2 lossy re-rank rate follows
// svt_aom_full_cost (rd_cost.c:1349-1470): coded residual rate = fastLumaRate +
// fastChromaRate + coefficient bits + getTxSizeBits(0) at the 64x64 cell's zero
// TX context + skipFacBits[0][0]; the skipSearch option uses fastChromaRate +
// skipFacBits[0][1] (inter skip has no TX-size bits) and wins only when
// strictly cheaper. A zero-coefficient residual always takes the no-coeff arm.
TEST_CASE("8-bit re-rank: lossy rate follows the reference fullCost components") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32, ch = 64;
        const int base = 100, delta = 70;
        std::vector<std::uint8_t> srcY(64 * 64), refYv(64 * 64);
        std::vector<std::uint8_t> srcU(cw * ch), refUv(cw * ch), srcV(cw * ch), refVv(cw * ch);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refYv[i] = static_cast<std::uint8_t>(base);
            srcY[i] = static_cast<std::uint8_t>(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < cw * ch; ++i) {
            refUv[i] = static_cast<std::uint8_t>(base);
            srcU[i] = static_cast<std::uint8_t>(base);
            refVv[i] = static_cast<std::uint8_t>(base);
            srcV[i] = static_cast<std::uint8_t>(base);
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refUv, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refVv, cw, ch, 16, &strideC);
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 10, 1);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 10;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;

        std::uint8_t above[16] = {0}, left[16] = {0};
        const std::uint8_t zero[16] = {0};
        l16_rdo::FullCostCtx fc{};
        fc.me = &tables->me;
        fc.txMode = l16_rdo::kTxModeSelect;
        fc.skipCoeffCtx = 0;
        fc.skipModeCtx = 0;
        fc.tuneSsimLevel = 0;
        fc.shutFastRate = 0;
        fc.blkSkipDecision = 1;
        fc.bsize = static_cast<std::int32_t>(entropy::BLOCK_64X64);
        fc.bwidth = 64;
        fc.bheight = 64;
        fc.blkOrgX = 0;
        fc.blkOrgY = 0;
        fc.upAvailable = 0;
        fc.leftAvailable = 0;
        fc.aboveBsize = 0;
        fc.leftBsize = 0;
        fc.aboveInter = 0;
        fc.leftInter = 0;
        fc.mbToRightEdge = 0;
        fc.mbToBottomEdge = 0;
        fc.txfmAbovePtr = zero;
        fc.txfmLeftPtr = zero;
        fc.aboveTxfmCtx = above;
        fc.leftTxfmCtx = left;
        l16_rdo::FullCostCand cand{};
        cand.refFrame[0] = 1;  // LAST_FRAME
        cand.useIntrabc = 0;
        const std::uint64_t txSizeBits = l16_rdo::getTxSizeBits(fc, cand, 0, true);
        const std::uint64_t skipFacCoded = (std::uint64_t)tables->me.skipFacBits[0][0];

        pipeline::InterRerankResult rr{};
        CHECK(pipeline::chooseInterCandidate(tr, in, &rr) == 0u);
        CAPTURE(chroma444);
        CHECK(rr.candSkip[0] == 0u);
        CHECK(rr.candCoeffBits[0] > 0u);
        const std::uint64_t predSse = (std::uint64_t)4096 * delta * delta;
        CHECK(rr.candSse[0] < predSse);
        CHECK(txSizeBits > 0u);
        CHECK(rr.candRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                   rr.candCoeffBits[0] + txSizeBits + skipFacCoded);
        CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                                      (std::int64_t)rr.candRate[0],
                                                      (std::int64_t)rr.candSse[0]));

        // fastChromaRate is part of the fullCost mode rate.
        tr.cands[0].fastChromaRate = 37;
        pipeline::InterRerankResult rrC{};
        CHECK(pipeline::chooseInterCandidate(tr, in, &rrC) == 0u);
        CHECK(rrC.candRate[0] == rr.candRate[0] + 37u);

        // With skipSearch on, the strong checkerboard residual (depth-0
        // TX_64X64 cannot represent its Nyquist energy while its coefficient
        // bits are expensive) is coded as skip with the fullCost skip rate.
        tr.cands[0].fastChromaRate = 0;
        in.skipSearch = 1;
        pipeline::InterRerankResult rrS{};
        CHECK(pipeline::chooseInterCandidate(tr, in, &rrS) == 0u);
        CHECK(rrS.candSkip[0] == 1u);
        CHECK(rrS.candCoeffBits[0] == 0u);
        CHECK(rrS.candSse[0] == predSse);
        CHECK(rrS.candRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                     (std::uint64_t)tables->me.skipFacBits[0][1]);
        CHECK(rrS.candCost[0] < rr.candCost[0]);
    }
}

// Steering item 3: the 8-bit 4:4:4/4:2:2 re-rank searches luma TX depth 0 vs 1
// when in.txSearch is set, mirroring the HBD re-rank: depth 0 = one TX_64X64
// TU on the compacted 32x32 token domain, depth 1 = four TX_32X32 TUs. Rate =
// fastLumaRate + fastChromaRate + coefficient bits + getTxSizeBits(depth, true)
// + skipFacBits[0][0]; the cheaper RDCOST wins. With txSearch off the depth-0
// contract is unchanged.
TEST_CASE("8-bit re-rank: TX search picks depth 1 when four TX_32X32 TUs beat one TX_64X64") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32, ch = 64;
        const int base = 100, delta = 70;
        std::vector<std::uint8_t> srcY(64 * 64), refYv(64 * 64);
        std::vector<std::uint8_t> srcU(cw * ch), refUv(cw * ch), srcV(cw * ch), refVv(cw * ch);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refYv[i] = static_cast<std::uint8_t>(base);
            srcY[i] = static_cast<std::uint8_t>(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < cw * ch; ++i) {
            refUv[i] = static_cast<std::uint8_t>(base);
            srcU[i] = static_cast<std::uint8_t>(base);
            refVv[i] = static_cast<std::uint8_t>(base);
            srcV[i] = static_cast<std::uint8_t>(base);
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refUv, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refVv, cw, ch, 16, &strideC);
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 10, 1);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 10;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;

        std::uint8_t above[16] = {0}, left[16] = {0};
        const std::uint8_t zero[16] = {0};
        l16_rdo::FullCostCtx fc{};
        fc.me = &tables->me;
        fc.txMode = l16_rdo::kTxModeSelect;
        fc.skipCoeffCtx = 0;
        fc.skipModeCtx = 0;
        fc.tuneSsimLevel = 0;
        fc.shutFastRate = 0;
        fc.blkSkipDecision = 1;
        fc.bsize = static_cast<std::int32_t>(entropy::BLOCK_64X64);
        fc.bwidth = 64;
        fc.bheight = 64;
        fc.blkOrgX = 0;
        fc.blkOrgY = 0;
        fc.upAvailable = 0;
        fc.leftAvailable = 0;
        fc.aboveBsize = 0;
        fc.leftBsize = 0;
        fc.aboveInter = 0;
        fc.leftInter = 0;
        fc.mbToRightEdge = 0;
        fc.mbToBottomEdge = 0;
        fc.txfmAbovePtr = zero;
        fc.txfmLeftPtr = zero;
        fc.aboveTxfmCtx = above;
        fc.leftTxfmCtx = left;
        l16_rdo::FullCostCand cand{};
        cand.refFrame[0] = 1;  // LAST_FRAME
        cand.useIntrabc = 0;
        const std::uint64_t txSizeBits1 = l16_rdo::getTxSizeBits(fc, cand, 1, true);
        const std::uint64_t skipFacCoded = (std::uint64_t)tables->me.skipFacBits[0][0];

        // TX search off: the residual-only depth-0 contract is unchanged.
        pipeline::InterRerankResult rr0{};
        CHECK(pipeline::chooseInterCandidate(tr, in, &rr0) == 0u);
        CAPTURE(chroma444);
        CHECK(rr0.candTxDepth[0] == 0u);

        in.txSearch = 1;
        pipeline::InterRerankResult rr{};
        CHECK(pipeline::chooseInterCandidate(tr, in, &rr) == 0u);
        CHECK(rr.candTxDepth[0] == 1u);
        CHECK(rr.candSkip[0] == 0u);
        CHECK(rr.candCoeffBits[0] > 0u);
        CHECK(rr.candSse[0] < rr0.candSse[0]);
        CHECK(rr.candRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                   rr.candCoeffBits[0] + txSizeBits1 + skipFacCoded);
        CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                                      (std::int64_t)rr.candRate[0],
                                                      (std::int64_t)rr.candSse[0]));
        CHECK(rr.candCost[0] < rr0.candCost[0]);
        CHECK(rr.chosenCost == rr.candCost[0]);
    }
}

TEST_CASE("8-bit re-rank: zero-coefficient residual is coded as skip with the fullCost no-coeff rate") {
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32, ch = 64;
        const int base = 100, delta = 3;
        std::vector<std::uint8_t> srcY(64 * 64), refYv(64 * 64);
        std::vector<std::uint8_t> srcU(cw * ch), refUv(cw * ch), srcV(cw * ch), refVv(cw * ch);
        for (int i = 0; i < 64 * 64; ++i) {
            const int x = i % 64, y = i / 64;
            refYv[i] = static_cast<std::uint8_t>(base);
            srcY[i] = static_cast<std::uint8_t>(base + (((x + y) & 1) ? delta : -delta));
        }
        for (int i = 0; i < cw * ch; ++i) {
            refUv[i] = static_cast<std::uint8_t>(base);
            srcU[i] = static_cast<std::uint8_t>(base);
            refVv[i] = static_cast<std::uint8_t>(base);
            srcV[i] = static_cast<std::uint8_t>(base);
        }
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, 16, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refUv, cw, ch, 16, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refVv, cw, ch, 16, &strideC);
        std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
        pipeline::buildDefaultInterRateTables(tables.get(), 220, 1);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = srcY.data();
        in.srcStrideY = 64;
        in.srcU = srcU.data();
        in.srcStrideU = static_cast<std::uint32_t>(cw);
        in.srcV = srcV.data();
        in.srcStrideV = static_cast<std::uint32_t>(cw);
        in.refY = padY.data() + (std::size_t)16 * strideY + 16;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)16 * strideC + 16;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)16 * strideC + 16;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 220;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        const std::uint64_t predSse = (std::uint64_t)4096 * delta * delta;
        for (int skipSearch : {0, 1}) {
            in.skipSearch = skipSearch;
            pipeline::InterRerankResult rr{};
            CHECK(pipeline::chooseInterCandidate(tr, in, &rr) == 0u);
            CAPTURE(chroma444);
            CAPTURE(skipSearch);
            CHECK(rr.candSkip[0] == 1u);
            CHECK(rr.candCoeffBits[0] == 0u);
            CHECK(rr.candSse[0] == predSse);
            CHECK(rr.candRate[0] == tr.cands[0].fastLumaRate + tr.cands[0].fastChromaRate +
                                         (std::uint64_t)tables->me.skipFacBits[0][1]);
            CHECK(rr.candCost[0] == (std::uint64_t)RDCOST((std::int64_t)in.fullLambda,
                                                          (std::int64_t)rr.candRate[0],
                                                          (std::int64_t)rr.candSse[0]));
            CHECK(rr.chosenCost == rr.candCost[0]);
        }
    }
}

TEST_CASE("HBD re-rank: lossless 4:4:4/4:2:2 candidates are scored by real-plane WHT bits") {
    for (int bd : {10, 12}) {
        for (int chroma444 : {1, 0}) {
            const int factor = 1 << (bd - 10);
            const int cw = chroma444 ? 64 : 32;
            const int ch = 64;
            const int mvX = chroma444 ? 8 : 16;  // +1 chroma px in both formats
            const std::uint16_t base = static_cast<std::uint16_t>(512 * factor);
            std::vector<std::uint16_t> srcY(64 * 64, base), refYv(64 * 64, base);
            std::vector<std::uint16_t> refU(cw * ch), refV(cw * ch), srcU(cw * ch), srcV(cw * ch);
            for (int r = 0; r < ch; ++r) {
                for (int c = 0; c < cw; ++c) {
                    refU[r * cw + c] =
                        static_cast<std::uint16_t>(base + ((r + c) & 3) * factor);
                    refV[r * cw + c] =
                        static_cast<std::uint16_t>(base + ((r * 3 + c) & 3) * factor);
                }
            }
            for (int r = 0; r < ch; ++r) {
                for (int c = 0; c < cw; ++c) {
                    const int sc = std::min(cw - 1, c + 1);
                    srcU[r * cw + c] = refU[r * cw + sc];
                    srcV[r * cw + c] = refV[r * cw + sc];
                }
            }
            std::uint32_t strideY = 0, strideC = 0;
            const std::vector<std::uint16_t> padY = makePaddedRef(refYv, 64, 64, 16, &strideY);
            const std::vector<std::uint16_t> padU = makePaddedRef(refU, cw, ch, 16, &strideC);
            const std::vector<std::uint16_t> padV = makePaddedRef(refV, cw, ch, 16, &strideC);
            const auto oracle = std::make_unique<LosslessBitOracle>();
            const std::uint64_t bitsY = oracle->plane16(srcY.data(), 64, refYv.data(), 64, 64, 64, 0);
            const std::uint64_t bits0 = bitsY + oracle->plane16(srcU.data(), cw, refU.data(), cw, cw, ch, 1) +
                                        oracle->plane16(srcV.data(), cw, refV.data(), cw, cw, ch, 2);
            const std::uint64_t bits1 = bitsY + oracle->plane16(srcU.data(), cw, srcU.data(), cw, cw, ch, 1) +
                                        oracle->plane16(srcV.data(), cw, srcV.data(), cw, cw, ch, 2);
            pipeline::InterDecisionTrace tr{};
            tr.numCands = 2;
            tr.cands[0] = makeHbdCand(13 /* NEARESTMV */, 0, 0, 1000, 2000);
            tr.cands[1] = makeHbdCand(15 /* NEWMV */, mvX, 0, 1000, 2000);
            tr.cands[0].fastChromaRate = 37;
            tr.cands[1].fastChromaRate = 41;
            std::unique_ptr<pipeline::InterRateTables> tables(new pipeline::InterRateTables());
            pipeline::buildDefaultInterRateTables(tables.get(), 0, 1);
            const std::uint64_t skipFacCoded = (std::uint64_t)tables->me.skipFacBits[0][0];
            const std::uint64_t skipFacSkip = (std::uint64_t)tables->me.skipFacBits[0][1];
            pipeline::InterHbdRerankInput in{};
            in.srcY = srcY.data();
            in.srcStrideY = 64;
            in.srcU = srcU.data();
            in.srcStrideU = static_cast<std::uint32_t>(cw);
            in.srcV = srcV.data();
            in.srcStrideV = static_cast<std::uint32_t>(cw);
            in.refY = padY.data() + (std::size_t)16 * strideY + 16;
            in.refStrideY = strideY;
            in.refU = padU.data() + (std::size_t)16 * strideC + 16;
            in.refStrideU = strideC;
            in.refV = padV.data() + (std::size_t)16 * strideC + 16;
            in.refStrideV = strideC;
            in.fullLambdaHbd = kHbdTestLambda;
            in.bitDepth = bd;
            in.monochrome = false;
            in.chroma444 = chroma444;
            in.chroma422 = chroma444 ? 0 : 1;
            in.qindex = 0;  // lossless: real-plane WHT coefficient bits, exact recon
            in.allowHighPrecisionMv = 1;
            in.interPredictionFn = &l19_encoder::interPredictAdapter;
            pipeline::InterHbdRerankResult rr{};
            const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
            CAPTURE(bd);
            CAPTURE(chroma444);
            REQUIRE(chosen == 1u);
            CHECK(rr.evaluated == 2u);
            CHECK(rr.candHbdSse[0] == 0u);
            CHECK(rr.candHbdSse[1] == 0u);
                CHECK(rr.candHbdSkip[0] == 0u);
            CHECK(rr.candHbdSkip[1] == 1u);
            CHECK(rr.candHbdCoeffBits[0] == bits0);
            CHECK(rr.candHbdCoeffBits[1] == 0u);
            CHECK(rr.candHbdRate[0] == tr.cands[0].fastLumaRate + 37u + bits0 + skipFacCoded);
            CHECK(rr.candHbdRate[1] == tr.cands[1].fastLumaRate + 41u + skipFacSkip);
            CHECK(bits0 > bits1);
            for (std::uint32_t i = 0; i < 2; ++i) {
                CHECK(rr.candCost[i] ==
                      (std::uint64_t)RDCOST((std::int64_t)in.fullLambdaHbd,
                                            (std::int64_t)rr.candHbdRate[i],
                                            (std::int64_t)rr.candHbdSse[i]));
            }
        }
    }
}

// P4-12j: the preset global-motion model. A fixed frame-level GM model (the
// P2-14a TRANSLATION field model: wmmat (-131072,-262144,65536,0,0,65536),
// i.e. a (-4,-2) px translation) is handed to the single-leaf decision through
// the new InterDecisionInput preset fields; the injector must emit a GLOBALMV
// candidate at the corresponding global MV (-32,-16) at 1/8-pel precision.
TEST_CASE("P4-12j: a preset global-motion model injects a GLOBALMV candidate at the global MV") {
    pixels::Plane sY(64, 64, 8), sU(32, 32, 8), sV(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::uint32_t st = 4321u;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            st = st * 1664525u + 1013904223u;
            sY.at(x, y) = (std::uint8_t)(st >> 24);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            sU.at(x, y) = 120;
            sV.at(x, y) = 136;
        }
    // The reference is the same texture shifted by (+4,+2): a perfect
    // translation match at MV (-32,-16) (1/8-pel units).
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const int sx = (x + 4 < 64) ? x + 4 : 63;
            const int sy = (y + 2 < 64) ? y + 2 : 63;
            rY.at(x, y) = sY.at(sx, sy);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const int sx = (x + 2 < 32) ? x + 2 : 31;
            const int sy = (y + 1 < 32) ? y + 1 : 31;
            rU.at(x, y) = sU.at(sx, sy);
            rV.at(x, y) = sV.at(sx, sy);
        }
    extendBorders8(rY);
    extendBorders8(rU);
    extendBorders8(rV);
    pipeline::InterDecisionInput in{};
    in.srcY = &sY.at(0, 0);
    in.srcStrideY = (std::uint32_t)sY.stride();
    in.srcU = &sU.at(0, 0);
    in.srcStrideU = (std::uint32_t)sU.stride();
    in.srcV = &sV.at(0, 0);
    in.srcStrideV = (std::uint32_t)sV.stride();
    in.refY = &rY.at(0, 0);
    in.refStrideY = (std::uint32_t)rY.stride();
    in.refU = &rU.at(0, 0);
    in.refStrideU = (std::uint32_t)rU.stride();
    in.refV = &rV.at(0, 0);
    in.refStrideV = (std::uint32_t)rV.stride();
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.gmPresetWmtype = 1;  // TRANSLATION
    static const std::int32_t kWm[6] = {-131072, -262144, 65536, 0, 0, 65536};
    for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = kWm[k];
    pipeline::cl::ClBlk blk{};
    pipeline::InterDecisionTrace tr{};
    std::vector<pipeline::InterCarriedState> carried(1);
    (void)pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
    bool foundGlobal = false;
    int gx = 0, gy = 0;
    for (std::uint32_t ci = 0; ci < tr.numCands; ++ci) {
        if (tr.cands[ci].mode == 15 /* GLOBALMV */) {
            foundGlobal = true;
            gx = (int)(std::int16_t)(tr.cands[ci].mv[0] & 0xFFFF);
            gy = (int)(std::int16_t)((tr.cands[ci].mv[0] >> 16) & 0xFFFF);
        }
    }
    CHECK(foundGlobal);
    if (foundGlobal) {
        CHECK(gx == -32);
        CHECK(gy == -16);
    }
}

// P4-12j: the production 128x128 8-bit 4:2:0 low-delay P session (multi-tile
// path): the frame-level CORNERS global motion is estimated over the current
// source vs the previous source and reported on F1FrameDecision; the keyframe
// reports no GM, the translated P frame reports the applied model.
TEST_CASE("P4-12j: low-delay P 8-bit 4:2:0 estimates frame-level global motion") {
    const int W = 128, H = 128;
    pixels::Plane f0Y(W, H, 8), f0U(W / 2, H / 2, 8), f0V(W / 2, H / 2, 8);
    pixels::Plane f1Y(W, H, 8), f1U(W / 2, H / 2, 8), f1V(W / 2, H / 2, 8);
    std::uint32_t s = 987654321u;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            s = s * 1664525u + 1013904223u;
            f0Y.at(x, y) = (std::uint8_t)(s >> 24);
        }
    for (int y = 0; y < W / 2; ++y)
        for (int x = 0; x < W / 2; ++x) {
            f0U.at(x, y) = 120;
            f0V.at(x, y) = 136;
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int sx = (x + 4 < W) ? x + 4 : W - 1;
            const int sy = (y + 2 < H) ? y + 2 : H - 1;
            f1Y.at(x, y) = f0Y.at(sx, sy);
        }
    for (int y = 0; y < W / 2; ++y)
        for (int x = 0; x < W / 2; ++x) {
            const int sx = (x + 2 < W / 2) ? x + 2 : W / 2 - 1;
            const int sy = (y + 1 < H / 2) ? y + 1 : H / 2 - 1;
            f1U.at(x, y) = f0U.at(sx, sy);
            f1V.at(x, y) = f0V.at(sx, sy);
        }
    l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
        4, false, W, H, false, false, false, false, false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> out(1 << 20, 0);
    pixels::Plane recY(W, H, 8), recU(W / 2, H / 2, 8), recV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d0{};
    l19_encoder::F1FrameDecision d1{};
    const std::uint32_t n0 = l19_encoder::lowDelayPEncodeFrame(
        enc, f0Y, f0U, f0V, out.data(), (std::uint32_t)out.size(), &recY, &recU, &recV, &d0,
        100, 33847u, 30.0, W, H, 0);
    REQUIRE(n0 > 0);
    CHECK(d0.gmApplied == 0);
    const std::uint32_t n1 = l19_encoder::lowDelayPEncodeFrame(
        enc, f1Y, f1U, f1V, out.data(), (std::uint32_t)out.size(), &recY, &recU, &recV, &d1,
        100, 33847u, 30.0, W, H, 0);
    REQUIRE(n1 > 0);
    CHECK(d1.gmApplied == 1);
    CHECK(d1.gmWmtype == 1);  // TRANSLATION
    l19_encoder::lowDelayPDestroy(enc);
}

// P4-12k (fix-forward of P4-12j): the production frame-level GM accepts
// TRANSLATION models. A TRANSLATION GLOBALMV MV is constant over the frame;
// ROTZOOM/AFFINE derive it from the block's frame position (aom mv.h:275-296),
// which the tile-local decisions at origin (0,0) could not represent at
// P4-12k (measured then: rotated 128x128 content mismatched the decoders on
// 34,259 bytes). P4-12k accepted the verified grids (2x2, 4x4, 4x2 and 2x1)
// and P4-12o extended TRANSLATION to every grid; P4-12p now accepts ROTZOOM on
// the 8-bit 4:2:0/mono path through the tile reference window (see the P4-12p
// case at the end of this file).
TEST_CASE("P4-12k: production GM accepts TRANSLATION on the verified 4x2 grid; P4-12p accepts ROTZOOM") {
    // 256x128 (4x2 tiles) translated noise: GM applies (gmApplied 1,
    // gmWmtype 1 TRANSLATION).
    {
        const int W = 256, H = 128;
        pixels::Plane f0Y(W, H, 8), f0U(W / 2, H / 2, 8), f0V(W / 2, H / 2, 8);
        pixels::Plane f1Y(W, H, 8), f1U(W / 2, H / 2, 8), f1V(W / 2, H / 2, 8);
        std::uint32_t s = 13579u;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                s = s * 1664525u + 1013904223u;
                f0Y.at(x, y) = (std::uint8_t)(s >> 24);
            }
        for (int y = 0; y < H / 2; ++y)
            for (int x = 0; x < W / 2; ++x) {
                f0U.at(x, y) = 120;
                f0V.at(x, y) = 136;
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int sx = (x + 4 < W) ? x + 4 : W - 1;
                const int sy = (y + 2 < H) ? y + 2 : H - 1;
                f1Y.at(x, y) = f0Y.at(sx, sy);
            }
        for (int y = 0; y < H / 2; ++y)
            for (int x = 0; x < W / 2; ++x) {
                const int sx = (x + 2 < W / 2) ? x + 2 : W / 2 - 1;
                const int sy = (y + 1 < H / 2) ? y + 1 : H / 2 - 1;
                f1U.at(x, y) = f0U.at(sx, sy);
                f1V.at(x, y) = f0V.at(sx, sy);
            }
        l19_encoder::LowDelayPEncoder* enc =
            l19_encoder::lowDelayPCreate(4, false, W, H, false, false, false, false, false, false, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> out(1u << 20, 0);
        pixels::Plane recY(W, H, 8), recU(W / 2, H / 2, 8), recV(W / 2, H / 2, 8);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f0Y, f0U, f0V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d0, 100, 33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f1Y, f1U, f1V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        CHECK(d0.gmApplied == 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 1);
        l19_encoder::lowDelayPDestroy(enc);
    }
    // 128x128 (2x2 tiles) with frame 1 rotated 4 degrees: the CORNERS
    // estimation recovers a ROTZOOM model. P4-12k rejected it (identity GM)
    // because the tile-local decision was translation-only; P4-12p accepts it
    // for 8-bit 4:2:0/mono while the warped footprint fits each tile's padded
    // reference window: gmApplied 1, gmWmtype 2 (ROTZOOM).
    {
        const int W = 128, H = 128;
        pixels::Plane f0Y(W, H, 8), f0U(W / 2, H / 2, 8), f0V(W / 2, H / 2, 8);
        pixels::Plane f1Y(W, H, 8), f1U(W / 2, H / 2, 8), f1V(W / 2, H / 2, 8);
        std::uint32_t s = 5551212u;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                s = s * 1664525u + 1013904223u;
                f0Y.at(x, y) = (std::uint8_t)(s >> 24);
            }
        for (int y = 0; y < H / 2; ++y)
            for (int x = 0; x < W / 2; ++x) {
                f0U.at(x, y) = 120;
                f0V.at(x, y) = 136;
            }
        const double rad = 4.0 * 3.14159265358979323846 / 180.0;
        const double cs = std::cos(rad), sn = std::sin(rad);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double dx = x - W / 2.0, dy = y - H / 2.0;
                int rx = (int)std::lround(cs * dx + sn * dy + W / 2.0);
                int ry = (int)std::lround(-sn * dx + cs * dy + H / 2.0);
                rx = rx < 0 ? 0 : (rx >= W ? W - 1 : rx);
                ry = ry < 0 ? 0 : (ry >= H ? H - 1 : ry);
                f1Y.at(x, y) = f0Y.at(rx, ry);
            }
        for (int y = 0; y < H / 2; ++y)
            for (int x = 0; x < W / 2; ++x) {
                f1U.at(x, y) = f0U.at(x, y);
                f1V.at(x, y) = f0V.at(x, y);
            }
        l19_encoder::LowDelayPEncoder* enc =
            l19_encoder::lowDelayPCreate(4, false, W, H, false, false, false, false, false, false, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> out(1u << 20, 0);
        pixels::Plane recY(W, H, 8), recU(W / 2, H / 2, 8), recV(W / 2, H / 2, 8);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f0Y, f0U, f0V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d0, 100, 33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f1Y, f1U, f1V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 2);  // ROTZOOM (P4-12p)
        CHECK(d1.mode == 15);     // GLOBALMV
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12l: the restoration pass-2 low-delay P re-decision must use the same
// frame-level GM preset as pass 1 (the frame header carries the model). On the
// 128x128 translated fixture with restoration enabled, pass 1 selects
// GLOBALMV (gmApplied 1, gmWmtype 1) and pass 2 must re-decide to GLOBALMV or
// its NEARESTMV twin at the same global MV (pass2GmApplied 1, pass2Mode 15 or
// 13). P4-12m seeds the encoder's ref-MV stack with the global MV for empty
// slots, so pass 2 now selects NEARESTMV (13) at the global MV where it
// previously selected GLOBALMV (15). Before the P4-12l fix pass 2 re-decided
// with the identity model and picked a non-GLOBALMV mode (16).
TEST_CASE("P4-12l: restoration pass-2 low-delay P re-decision uses the frame-level GM model") {
    const int W = 128, H = 128;
    pixels::Plane f0Y(W, H, 8), f0U(W / 2, H / 2, 8), f0V(W / 2, H / 2, 8);
    pixels::Plane f1Y(W, H, 8), f1U(W / 2, H / 2, 8), f1V(W / 2, H / 2, 8);
    std::uint32_t s = 24680u;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            s = s * 1664525u + 1013904223u;
            f0Y.at(x, y) = (std::uint8_t)(s >> 24);
        }
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x) {
            f0U.at(x, y) = 120;
            f0V.at(x, y) = 136;
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int sx = (x + 4 < W) ? x + 4 : W - 1;
            const int sy = (y + 2 < H) ? y + 2 : H - 1;
            f1Y.at(x, y) = f0Y.at(sx, sy);
        }
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x)
            f1U.at(x, y) = f0U.at(x, y);
    for (int y = 0; y < H / 2; ++y)
        for (int x = 0; x < W / 2; ++x)
            f1V.at(x, y) = f0V.at(x, y);
    l19_encoder::LowDelayPEncoder* enc =
        l19_encoder::lowDelayPCreate(4, /*restoration*/ true, W, H, false, false, false, false,
                                     false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> out(1u << 20, 0);
    pixels::Plane recY(W, H, 8), recU(W / 2, H / 2, 8), recV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d0{}, d1{};
    REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                enc, f0Y, f0U, f0V, out.data(), (std::uint32_t)out.size(), &recY, &recU, &recV,
                &d0, 100, 33847u, 30.0, W, H, 0) > 0);
    REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                enc, f1Y, f1U, f1V, out.data(), (std::uint32_t)out.size(), &recY, &recU, &recV,
                &d1, 100, 33847u, 30.0, W, H, 0) > 0);
    CHECK(d1.gmApplied == 1);
    CHECK(d1.gmWmtype == 1);
    CHECK(d1.pass2GmApplied == 1);
    CHECK((d1.pass2Mode == 15 || d1.pass2Mode == 13));  // GLOBALMV or NEARESTMV at the global MV
    l19_encoder::lowDelayPDestroy(enc);
}

// P4-12m: frame-level GM for the 8-bit 4:4:4/4:2:2 low-delay P searched leaf on
// the verified tile grids. With a GM header present the decoder fills empty
// nearest/near MV slots with the global MV (aom mvref_common.c lines 776-784),
// so the encoder's ref-MV stack must do the same (gridAmvp gmParams for LAST).
// Otherwise a per-tile NEARESTMV candidate carries (0,0) while the decoder
// predicts with the global MV. 128x128 translated noise -> translation model
// (+4,+2) px -> global MV (32,16); the chosen decision must carry that MV.
TEST_CASE("P4-12m: 8-bit 4:4:4/4:2:2 low-delay P carries frame-level GM at the global MV") {
    const int W = 128, H = 128;
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = (fmt == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        pixels::Plane f0Y(W, H, 8), f0U(cw, ch, 8), f0V(cw, ch, 8);
        pixels::Plane f1Y(W, H, 8), f1U(cw, ch, 8), f1V(cw, ch, 8);
        std::uint32_t s = 1357911u + (std::uint32_t)fmt;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                s = s * 1664525u + 1013904223u;
                f0U.at(x, y) = (std::uint8_t)(s >> 24);
                s = s * 1664525u + 1013904223u;
                f0V.at(x, y) = (std::uint8_t)(s >> 24);
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                s = s * 1664525u + 1013904223u;
                f0Y.at(x, y) = (std::uint8_t)(s >> 24);
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int sx = (x + 4 < W) ? x + 4 : W - 1;
                const int sy = (y + 2 < H) ? y + 2 : H - 1;
                f1Y.at(x, y) = f0Y.at(sx, sy);
            }
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const int sx = is444 ? ((x + 4 < cw) ? x + 4 : cw - 1) : x;
                const int sy = (y + 2 < ch) ? y + 2 : ch - 1;
                f1U.at(x, y) = f0U.at(sx, sy);
                f1V.at(x, y) = f0V.at(sx, sy);
            }
        l19_encoder::LowDelayPEncoder* enc =
            l19_encoder::lowDelayPCreate(4, /*restoration*/ false, W, H, false, false, false,
                                         false, is444, !is444, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> out(1u << 20, 0);
        pixels::Plane recY(W, H, 8), recU(cw, ch, 8), recV(cw, ch, 8);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f0Y, f0U, f0V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d0, 100, 33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, f1Y, f1U, f1V, out.data(), (std::uint32_t)out.size(), &recY, &recU,
                    &recV, &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 1);  // TRANSLATION
        CHECK(d1.ifs == 1u);      // P4-12v: switchable interpolation filters
        if (is444) {
            CHECK((d1.mode == 15 || d1.mode == 13));  // GLOBALMV or NEARESTMV
            CHECK(d1.mvX == 32);
            CHECK(d1.mvY == 16);
            CHECK(d1.interpFilters == 0u);  // EIGHTTAP_REGULAR
        } else {
            // P4-12v: with IFS on, the real-plane re-rank finds NEWMV at the
            // fine-subpel MV (30,16) with EIGHTTAP_SMOOTH cheaper than the
            // global-MV candidate; the frame-level GM model is still applied.
            CHECK(d1.mode == 16);  // NEWMV
            CHECK(d1.mvX == 30);
            CHECK(d1.mvY == 16);
            CHECK(d1.interpFilters == 0x10001u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12p: frame-level ROTZOOM global motion on the 8-bit 4:2:0 low-delay P
// multi-tile path. The GM estimator (CORNERS, gm_level 2) recovers a ROTZOOM
// model from rotated content (frame 1 is frame 0 rotated 4 degrees about the
// frame centre; chroma rotates about its own centre). The 64x64 tile
// decisions carry the model's tile-centre global MV as a translation preset,
// and the emission predicts GLOBALMV through the warp with a padded reference
// window around the tile (the header carries the frame-coordinate ROTZOOM
// model, gmWmtype 2). RED on ae9db9f: gmApplied 0 vs 1, gmWmtype 0 vs 2.
TEST_CASE("P4-12p: 8-bit low-delay P carries a frame-level ROTZOOM model") {
    const int W = 128, H = 128;
    const int cw = W / 2, ch = H / 2;
    const double kDeg = 4.0;
    const double rad = kDeg * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    std::vector<std::uint8_t> baseY((std::size_t)W * H), baseU((std::size_t)cw * ch),
        baseV((std::size_t)cw * ch);
    std::uint32_t s = 5551212u;
    for (std::size_t i = 0; i < baseY.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        baseY[i] = (std::uint8_t)(s >> 24);
    }
    for (std::size_t i = 0; i < baseU.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        baseU[i] = (std::uint8_t)(s >> 24);
        s = s * 1664525u + 1013904223u;
        baseV[i] = (std::uint8_t)(s >> 24);
    }
    auto rotSample = [](const std::vector<std::uint8_t>& p, int w, int h, int rx, int ry) {
        rx = std::max(0, std::min(w - 1, rx));
        ry = std::max(0, std::min(h - 1, ry));
        return p[(std::size_t)ry * w + rx];
    };
    pixels::Plane p0Y(W, H, 8), p0U(cw, ch, 8), p0V(cw, ch, 8);
    pixels::Plane p1Y(W, H, 8), p1U(cw, ch, 8), p1V(cw, ch, 8);
    pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            p0Y.at(x, y) = baseY[(std::size_t)y * W + x];
            const double dx = x - W / 2.0, dy = y - H / 2.0;
            const int rx = (int)std::lround(cs * dx + sn * dy + W / 2.0);
            const int ry = (int)std::lround(-sn * dx + cs * dy + H / 2.0);
            p1Y.at(x, y) = rotSample(baseY, W, H, rx, ry);
        }
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            p0U.at(x, y) = baseU[(std::size_t)y * cw + x];
            p0V.at(x, y) = baseV[(std::size_t)y * cw + x];
            const double dx = x - cw / 2.0, dy = y - ch / 2.0;
            const int rx = (int)std::lround(cs * dx + sn * dy + cw / 2.0);
            const int ry = (int)std::lround(-sn * dx + cs * dy + ch / 2.0);
            p1U.at(x, y) = rotSample(baseU, cw, ch, rx, ry);
            p1V.at(x, y) = rotSample(baseV, cw, ch, rx, ry);
        }
    l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
        4, false, W, H, false, false, false, false, false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> dst(1u << 20, 0);
    l19_encoder::F1FrameDecision d0{}, d1{};
    REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                enc, p0Y, p0U, p0V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                &d0, 100, 33847u, 30.0, W, H, 0) > 0);
    REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                enc, p1Y, p1U, p1V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                &d1, 100, 33847u, 30.0, W, H, 0) > 0);
    CHECK(d0.gmApplied == 0);
    CHECK(d1.gmApplied == 1);
    CHECK(d1.gmWmtype == 2);  // ROTZOOM
    // Every leaf of a ROTZOOM frame is coded GLOBALMV; the decoder derives the
    // tile-centre MV from the frame model and predicts through the warp, and
    // no AMVP-stack MV is coded.
    CHECK(d1.mode == 15);  // GLOBALMV
    l19_encoder::lowDelayPDestroy(enc);
}

// P4-12n: frame-level GM for HBD (10/12-bit) low-delay P on the verified tile
// grids. The 8-bit downshifted proxy decision carries the frame-level
// TRANSLATION preset, the HBD re-rank keeps the candidate at the global MV,
// and the HBD frame header carries the same model (the decoder's empty-slot
// default then agrees with the encoder's NEARESTMV/GLOBALMV MV). 128x128
// translated noise (+4,+2 luma px -> global MV (32,16)) for 10-bit and 12-bit
// 4:2:0, 10-bit 4:4:4 and 10-bit 4:2:2.
TEST_CASE("P4-12n: HBD low-delay P carries frame-level GM at the global MV") {
    struct HbdCfg { int bd; bool c444; bool c422; };
    const HbdCfg cfgs[4] = {{10, false, false}, {12, false, false}, {10, true, false}, {10, false, true}};
    const int W = 128, H = 128;
    for (const HbdCfg& cfg : cfgs) {
        const int cw = cfg.c444 ? W : W / 2;
        const int ch = (cfg.c444 || cfg.c422) ? H : H / 2;
        std::vector<std::uint16_t> f0Y((std::size_t)W * H), f1Y((std::size_t)W * H);
        std::vector<std::uint16_t> f0U((std::size_t)cw * ch), f1U((std::size_t)cw * ch);
        std::vector<std::uint16_t> f0V((std::size_t)cw * ch), f1V((std::size_t)cw * ch);
        std::uint32_t s = 246810u + (std::uint32_t)cfg.bd * 7u + (cfg.c444 ? 11u : 0u) +
                          (cfg.c422 ? 13u : 0u);
        const int shiftBits = 32 - cfg.bd;
        for (int i = 0; i < W * H; ++i) {
            s = s * 1664525u + 1013904223u;
            f0Y[(std::size_t)i] = (std::uint16_t)(s >> shiftBits);
        }
        for (int i = 0; i < cw * ch; ++i) {
            s = s * 1664525u + 1013904223u;
            f0U[(std::size_t)i] = (std::uint16_t)(s >> shiftBits);
            s = s * 1664525u + 1013904223u;
            f0V[(std::size_t)i] = (std::uint16_t)(s >> shiftBits);
        }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int sx = (x + 4 < W) ? x + 4 : W - 1;
                const int sy = (y + 2 < H) ? y + 2 : H - 1;
                f1Y[(std::size_t)y * W + x] = f0Y[(std::size_t)sy * W + sx];
            }
        const int cdx = cfg.c444 ? 4 : 2;
        const int cdy = cfg.c422 ? 2 : (cfg.c444 ? 2 : 1);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const int sx = (x + cdx < cw) ? x + cdx : cw - 1;
                const int sy = (y + cdy < ch) ? y + cdy : ch - 1;
                f1U[(std::size_t)y * cw + x] = f0U[(std::size_t)sy * cw + sx];
                f1V[(std::size_t)y * cw + x] = f0V[(std::size_t)sy * cw + sx];
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, /*restoration*/ false, W, H, false, /*hbd10*/ true, false, false, cfg.c444,
            cfg.c422, cfg.bd);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0), recU((std::size_t)cw * ch, 0),
            recV((std::size_t)cw * ch, 0);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                    enc, f0Y.data(), f0U.data(), f0V.data(), dst.data(),
                    (std::uint32_t)dst.size(), recY.data(), recU.data(), recV.data(), &d0, 100,
                    33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                    enc, f1Y.data(), f1U.data(), f1V.data(), dst.data(),
                    (std::uint32_t)dst.size(), recY.data(), recU.data(), recV.data(), &d1, 100,
                    33847u, 30.0, W, H, 0) > 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 1);  // TRANSLATION
        CHECK((d1.mode == 15 || d1.mode == 13));  // GLOBALMV or NEARESTMV
        CHECK(d1.mvX == 32);
        CHECK(d1.mvY == 16);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12o: with the P4-12m ref-MV stack fill in place, TRANSLATION GM is no
// longer limited to the power-of-two tile grids. The earlier 192x128/128x256/
// 64x128/320x192/384x256 mismatches came from NEARESTMV candidates whose
// encoder MV was (0,0) while the decoder filled the empty slot with the
// global MV. 192x128 (3x2 tiles) translated noise must now carry the model
// and choose at the global MV, for 8-bit 4:2:0, 10-bit 4:2:0 and 8-bit 4:4:4.
TEST_CASE("P4-12o: translation GM on non-power-of-two tile grids (192x128, 3x2)") {
    const int W = 192, H = 128;
    for (int kind = 0; kind < 3; ++kind) {
        const bool hbd = (kind == 1);
        const bool is444 = (kind == 2);
        const int cw = is444 ? W : W / 2;
        const int ch = is444 ? H : H / 2;
        const int sh = hbd ? 2 : 0;
        std::vector<std::uint16_t> f0Y((std::size_t)W * H), f1Y((std::size_t)W * H);
        std::vector<std::uint16_t> f0U((std::size_t)cw * ch), f1U((std::size_t)cw * ch);
        std::vector<std::uint16_t> f0V((std::size_t)cw * ch), f1V((std::size_t)cw * ch);
        std::uint32_t s = 314159u + (std::uint32_t)kind * 17u;
        for (int i = 0; i < W * H; ++i) {
            s = s * 1664525u + 1013904223u;
            f0Y[(std::size_t)i] = (std::uint16_t)(hbd ? (s >> 22) : ((s >> 24) << sh));
        }
        for (int i = 0; i < cw * ch; ++i) {
            s = s * 1664525u + 1013904223u;
            f0U[(std::size_t)i] = (std::uint16_t)(hbd ? (s >> 22) : ((s >> 24) << sh));
            s = s * 1664525u + 1013904223u;
            f0V[(std::size_t)i] = (std::uint16_t)(hbd ? (s >> 22) : ((s >> 24) << sh));
        }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int sx = (x + 4 < W) ? x + 4 : W - 1;
                const int sy = (y + 2 < H) ? y + 2 : H - 1;
                f1Y[(std::size_t)y * W + x] = f0Y[(std::size_t)sy * W + sx];
            }
        const int cdx = is444 ? 4 : 2;
        const int cdy = is444 ? 2 : 1;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const int sx = (x + cdx < cw) ? x + cdx : cw - 1;
                const int sy = (y + cdy < ch) ? y + cdy : ch - 1;
                f1U[(std::size_t)y * cw + x] = f0U[(std::size_t)sy * cw + sx];
                f1V[(std::size_t)y * cw + x] = f0V[(std::size_t)sy * cw + sx];
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, hbd, false, false, is444, false, 10);
        CAPTURE(kind);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        l19_encoder::F1FrameDecision d0{}, d1{};
        if (!hbd) {
            pixels::Plane p0Y(W, H, 8), p0U(cw, ch, 8), p0V(cw, ch, 8);
            pixels::Plane p1Y(W, H, 8), p1U(cw, ch, 8), p1V(cw, ch, 8);
            pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    p0Y.at(x, y) = (std::uint8_t)f0Y[(std::size_t)y * W + x];
                    p1Y.at(x, y) = (std::uint8_t)f1Y[(std::size_t)y * W + x];
                }
            for (int y = 0; y < ch; ++y)
                for (int x = 0; x < cw; ++x) {
                    p0U.at(x, y) = (std::uint8_t)f0U[(std::size_t)y * cw + x];
                    p1U.at(x, y) = (std::uint8_t)f1U[(std::size_t)y * cw + x];
                    p0V.at(x, y) = (std::uint8_t)f0V[(std::size_t)y * cw + x];
                    p1V.at(x, y) = (std::uint8_t)f1V[(std::size_t)y * cw + x];
                }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, p0Y, p0U, p0V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU,
                        &rV, &d0, 100, 33847u, 30.0, W, H, 0) > 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, p1Y, p1U, p1V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU,
                        &rV, &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        } else {
            std::vector<std::uint16_t> rY((std::size_t)W * H, 0), rU((std::size_t)cw * ch, 0),
                rV((std::size_t)cw * ch, 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, f0Y.data(), f0U.data(), f0V.data(), dst.data(),
                        (std::uint32_t)dst.size(), rY.data(), rU.data(), rV.data(), &d0, 100,
                        33847u, 30.0, W, H, 0) > 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, f1Y.data(), f1U.data(), f1V.data(), dst.data(),
                        (std::uint32_t)dst.size(), rY.data(), rU.data(), rV.data(), &d1, 100,
                        33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 1);  // TRANSLATION
        CHECK((d1.mode == 15 || d1.mode == 13));  // GLOBALMV or NEARESTMV
        CHECK(d1.mvX == 32);
        CHECK(d1.mvY == 16);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12q: ROTZOOM on the 8-bit 4:4:4/4:2:2 low-delay P leaf. The proxy
// decision keeps its translation preset at the tile-centre global MV and the
// leaf is emitted as GLOBALMV through the same windowed warp on the real
// 4:4:4/4:2:2 planes (pipeline encodeFrameInterZeroMvChromaQ gmBorder: luma
// and chroma reference windows at (128, 128) / 320x320 luma dims; chroma
// window borders 128 px for 4:4:4 and 64x128 for 4:2:2). RED on a20d41e:
// 4:4:4/4:2:2 rotated content kept identity GM (gmApplied 0, gmWmtype 0).
TEST_CASE("P4-12q: 8-bit 4:4:4/4:2:2 low-delay P carries a frame-level ROTZOOM model") {
    const int W = 128, H = 128;
    const double kDeg = 4.0;
    const double rad = kDeg * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    std::vector<std::uint8_t> baseY((std::size_t)W * H);
    std::uint32_t s = 5551212u;
    for (std::size_t i = 0; i < baseY.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        baseY[i] = (std::uint8_t)(s >> 24);
    }
    auto rotSample = [](const std::vector<std::uint8_t>& p, int w, int h, int rx, int ry) {
        rx = std::max(0, std::min(w - 1, rx));
        ry = std::max(0, std::min(h - 1, ry));
        return p[(std::size_t)ry * w + rx];
    };
    for (int kind = 0; kind < 2; ++kind) {
        const bool is444 = (kind == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        std::vector<std::uint8_t> baseU((std::size_t)cw * ch), baseV((std::size_t)cw * ch);
        for (std::size_t i = 0; i < baseU.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            baseU[i] = (std::uint8_t)(s >> 24);
            s = s * 1664525u + 1013904223u;
            baseV[i] = (std::uint8_t)(s >> 24);
        }
        pixels::Plane p0Y(W, H, 8), p0U(cw, ch, 8), p0V(cw, ch, 8);
        pixels::Plane p1Y(W, H, 8), p1U(cw, ch, 8), p1V(cw, ch, 8);
        pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                p0Y.at(x, y) = baseY[(std::size_t)y * W + x];
                const double dx = x - W / 2.0, dy = y - H / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + W / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + H / 2.0);
                p1Y.at(x, y) = rotSample(baseY, W, H, rx, ry);
            }
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                p0U.at(x, y) = baseU[(std::size_t)y * cw + x];
                p0V.at(x, y) = baseV[(std::size_t)y * cw + x];
                const double dx = x - cw / 2.0, dy = y - ch / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + cw / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + ch / 2.0);
                p1U.at(x, y) = rotSample(baseU, cw, ch, rx, ry);
                p1V.at(x, y) = rotSample(baseV, cw, ch, rx, ry);
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, false, false, false, is444, !is444, 8);
        CAPTURE(kind);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, p0Y, p0U, p0V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d0, 100, 33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, p1Y, p1U, p1V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        CHECK(d0.gmApplied == 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 2);  // ROTZOOM
        CHECK(d1.mode == 15);     // GLOBALMV
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12r: HBD ROTZOOM on the low-delay P leaf. The HBD driver now accepts the
// frame-level ROTZOOM model under the same ldpGmRotzoomFits footprint check as
// the 8-bit path; the 8-bit downshifted proxy decision keeps a TRANSLATION
// preset at the tile-centre global MV, every leaf is emitted GLOBALMV through
// the native 16-bit windowed warp on the real 10/12-bit planes (4:2:0, mono,
// 4:4:4 and 4:2:2). RED on 9bd58a4: the HBD path accepted only TRANSLATION,
// so 4-degree rotated content kept identity GM (gmApplied 0, gmWmtype 0).
TEST_CASE("P4-12r: HBD low-delay P carries a frame-level ROTZOOM model") {
    struct HbdRotCfg { int bd; bool mono; bool c444; bool c422; };
    const HbdRotCfg cfgs[5] = {{10, false, false, false}, {12, false, false, false},
                               {10, true, false, false}, {10, false, true, false},
                               {10, false, false, true}};
    const int W = 128, H = 128;
    const double rad = 4.0 * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    auto rotSample = [](const std::vector<std::uint16_t>& p, int w, int h, int rx, int ry) {
        rx = std::max(0, std::min(w - 1, rx));
        ry = std::max(0, std::min(h - 1, ry));
        return p[(std::size_t)ry * w + rx];
    };
    for (const HbdRotCfg& cfg : cfgs) {
        const int cw = cfg.mono ? 0 : (cfg.c444 ? W : W / 2);
        const int ch = cfg.mono ? 0 : ((cfg.c444 || cfg.c422) ? H : H / 2);
        std::vector<std::uint16_t> baseY((std::size_t)W * H), baseU((std::size_t)cw * ch),
            baseV((std::size_t)cw * ch);
        std::uint32_t s = 777001u + (std::uint32_t)cfg.bd * 13u + (cfg.mono ? 5u : 0u) +
                          (cfg.c444 ? 7u : 0u) + (cfg.c422 ? 11u : 0u);
        const int shiftBits = 32 - cfg.bd;
        for (std::size_t i = 0; i < baseY.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            baseY[i] = (std::uint16_t)(s >> shiftBits);
        }
        for (std::size_t i = 0; i < baseU.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            baseU[i] = (std::uint16_t)(s >> shiftBits);
            s = s * 1664525u + 1013904223u;
            baseV[i] = (std::uint16_t)(s >> shiftBits);
        }
        std::vector<std::uint16_t> f0Y((std::size_t)W * H), f1Y((std::size_t)W * H);
        std::vector<std::uint16_t> f0U((std::size_t)cw * ch), f1U((std::size_t)cw * ch);
        std::vector<std::uint16_t> f0V((std::size_t)cw * ch), f1V((std::size_t)cw * ch);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double dx = x - W / 2.0, dy = y - H / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + W / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + H / 2.0);
                f0Y[(std::size_t)y * W + x] = baseY[(std::size_t)y * W + x];
                f1Y[(std::size_t)y * W + x] = rotSample(baseY, W, H, rx, ry);
            }
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const double dx = x - cw / 2.0, dy = y - ch / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + cw / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + ch / 2.0);
                f0U[(std::size_t)y * cw + x] = baseU[(std::size_t)y * cw + x];
                f0V[(std::size_t)y * cw + x] = baseV[(std::size_t)y * cw + x];
                f1U[(std::size_t)y * cw + x] = rotSample(baseU, cw, ch, rx, ry);
                f1V[(std::size_t)y * cw + x] = rotSample(baseV, cw, ch, rx, ry);
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, cfg.mono, true, false, false, cfg.c444, cfg.c422, cfg.bd);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.mono);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            recV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        l19_encoder::F1FrameDecision d0{}, d1{};
        REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                    enc, f0Y.data(), cfg.mono ? nullptr : f0U.data(),
                    cfg.mono ? nullptr : f0V.data(), dst.data(), (std::uint32_t)dst.size(),
                    recY.data(), cfg.mono ? nullptr : recU.data(),
                    cfg.mono ? nullptr : recV.data(), &d0, 100, 33847u, 30.0, W, H, 0) > 0);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                    enc, f1Y.data(), cfg.mono ? nullptr : f1U.data(),
                    cfg.mono ? nullptr : f1V.data(), dst.data(), (std::uint32_t)dst.size(),
                    recY.data(), cfg.mono ? nullptr : recU.data(),
                    cfg.mono ? nullptr : recV.data(), &d1, 100, 33847u, 30.0, W, H, 0) > 0);
        CHECK(d0.gmApplied == 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 2);  // ROTZOOM
        CHECK(d1.mode == 15);     // GLOBALMV
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12s: ROTZOOM leaves run the real-plane skip / TX-depth decision. On a
// ROTZOOM frame every leaf is coded GLOBALMV and predicted through the
// windowed warp; P4-12q/P4-12r emitted the proxy's normalized skip=0 /
// tx_depth=0 without scoring the real planes. The re-rank now predicts the
// GLOBALMV leaf with the windowed warp on the real planes and decides skip
// (and luma TX depth) there. At qindex 255 the warp-predicted residual of the
// smooth rotated texture quantizes to zero, so the no-coefficient arm emits
// skip=1; RED on 1d1d517: skip forced to 0 (0 vs 1) for every format.
TEST_CASE("P4-12s: ROTZOOM leaves decide skip on the real planes") {
    struct RotCfg { bool hbd; bool c444; bool c422; };
    const RotCfg cfgs[5] = {{false, true, false}, {false, false, true}, {true, false, false},
                            {true, true, false}, {true, false, true}};
    const int W = 128, H = 128;
    const double rad = 4.0 * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    // Smooth bilinear blobs: strong feature corners for the GM estimator and
    // a small interpolation error under the 4-degree rotation.
    auto blobField = [](int w, int h, int bd, std::uint32_t seed) {
        const int cells = 12;
        std::vector<int> grid((std::size_t)cells * cells);
        std::uint32_t s = seed;
        const int maxv = (1 << bd) - 1;
        for (std::size_t i = 0; i < grid.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            grid[i] = (int)((s >> 8) % (std::uint32_t)(maxv + 1));
        }
        std::vector<std::uint16_t> out((std::size_t)w * h);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const double fx = (double)x * cells / w;
                const double fy = (double)y * cells / h;
                const int x0 = (int)fx, y0 = (int)fy;
                const int x1 = std::min(cells - 1, x0 + 1), y1 = std::min(cells - 1, y0 + 1);
                const double ax = fx - x0, ay = fy - y0;
                const double v = (1 - ay) * ((1 - ax) * grid[(std::size_t)y0 * cells + x0] +
                                             ax * grid[(std::size_t)y0 * cells + x1]) +
                                 ay * ((1 - ax) * grid[(std::size_t)y1 * cells + x0] +
                                       ax * grid[(std::size_t)y1 * cells + x1]);
                out[(std::size_t)y * w + x] = (std::uint16_t)std::lround(v);
            }
        }
        return out;
    };
    auto rotSample = [](const std::vector<std::uint16_t>& p, int w, int h, int rx, int ry) {
        rx = std::max(0, std::min(w - 1, rx));
        ry = std::max(0, std::min(h - 1, ry));
        return p[(std::size_t)ry * w + rx];
    };
    for (int ci = 0; ci < 5; ++ci) {
        const RotCfg& cfg = cfgs[ci];
        const int bd = cfg.hbd ? 10 : 8;
        const int cw = cfg.c444 ? W : W / 2;
        const int ch = (cfg.c444 || cfg.c422) ? H : H / 2;
        const std::vector<std::uint16_t> bY = blobField(W, H, bd, 9001u + (std::uint32_t)ci);
        const std::vector<std::uint16_t> bU = blobField(cw, ch, bd, 19001u + (std::uint32_t)ci);
        const std::vector<std::uint16_t> bV = blobField(cw, ch, bd, 29001u + (std::uint32_t)ci);
        std::vector<std::uint16_t> f0Y((std::size_t)W * H), f1Y((std::size_t)W * H);
        std::vector<std::uint16_t> f0U((std::size_t)cw * ch), f1U((std::size_t)cw * ch);
        std::vector<std::uint16_t> f0V((std::size_t)cw * ch), f1V((std::size_t)cw * ch);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double dx = x - W / 2.0, dy = y - H / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + W / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + H / 2.0);
                f0Y[(std::size_t)y * W + x] = bY[(std::size_t)y * W + x];
                f1Y[(std::size_t)y * W + x] = rotSample(bY, W, H, rx, ry);
            }
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                const double dx = x - cw / 2.0, dy = y - ch / 2.0;
                const int rx = (int)std::lround(cs * dx + sn * dy + cw / 2.0);
                const int ry = (int)std::lround(-sn * dx + cs * dy + ch / 2.0);
                f0U[(std::size_t)y * cw + x] = bU[(std::size_t)y * cw + x];
                f0V[(std::size_t)y * cw + x] = bV[(std::size_t)y * cw + x];
                f1U[(std::size_t)y * cw + x] = rotSample(bU, cw, ch, rx, ry);
                f1V[(std::size_t)y * cw + x] = rotSample(bV, cw, ch, rx, ry);
            }
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, cfg.hbd, false, false, cfg.c444, cfg.c422, bd);
        // The 8-bit leaf takes its full lambda from the qindex (the CLI/API
        // lowDelayPFullLambda path); at qindex 255 the reference updateLambda
        // is much larger than the q100 value, which is what lets the skip
        // option win on the real planes.
        l15_rc::PcsCarrier lambdaPcs{};
        lambdaPcs.frameType = l15_rc::kInterFrame;
        lambdaPcs.updateType = l15_rc::kSvtAv1LfUpdate;
        lambdaPcs.temporalLayerIndex = 0;
        lambdaPcs.hierarchicalLevels = 0;
        lambdaPcs.baseQIdx = 255;
        const std::uint32_t lambda255 = l15_rc::computeRdMult(
            lambdaPcs, 255, 255, l15_rc::kEbEightBit, false, false);
        CAPTURE(ci);
        CAPTURE(cfg.hbd);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        l19_encoder::F1FrameDecision d0{}, d1{};
        if (!cfg.hbd) {
            pixels::Plane p0Y(W, H, 8), p0U(cw, ch, 8), p0V(cw, ch, 8);
            pixels::Plane p1Y(W, H, 8), p1U(cw, ch, 8), p1V(cw, ch, 8);
            pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    p0Y.at(x, y) = (std::uint8_t)f0Y[(std::size_t)y * W + x];
                    p1Y.at(x, y) = (std::uint8_t)f1Y[(std::size_t)y * W + x];
                }
            for (int y = 0; y < ch; ++y)
                for (int x = 0; x < cw; ++x) {
                    p0U.at(x, y) = (std::uint8_t)f0U[(std::size_t)y * cw + x];
                    p0V.at(x, y) = (std::uint8_t)f0V[(std::size_t)y * cw + x];
                    p1U.at(x, y) = (std::uint8_t)f1U[(std::size_t)y * cw + x];
                    p1V.at(x, y) = (std::uint8_t)f1V[(std::size_t)y * cw + x];
                }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, p0Y, p0U, p0V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d0, 255, lambda255, 30.0, W, H, 0) > 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, p1Y, p1U, p1V, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d1, 255, lambda255, 30.0, W, H, 0) > 0);
        } else {
            std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
                recU((std::size_t)cw * ch, 0), recV((std::size_t)cw * ch, 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, f0Y.data(), f0U.data(), f0V.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(), recU.data(), recV.data(), &d0,
                        255, 33847u, 30.0, W, H, 0) > 0);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, f1Y.data(), f1U.data(), f1V.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(), recU.data(), recV.data(), &d1,
                        255, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d0.gmApplied == 0);
        CHECK(d1.gmApplied == 1);
        CHECK(d1.gmWmtype == 2);  // ROTZOOM
        CHECK(d1.mode == 15);     // GLOBALMV
        CHECK(d1.skip == 1);      // real-plane no-coefficient arm, not forced 0
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12s: the re-rank predicts a ROTZOOM GLOBALMV candidate with the windowed
// warp on the real planes. The source here is built by the same windowed warp
// from the reference tile, so a re-rank that (wrongly) predicted with the
// translational adapter path would see a non-zero residual; the real-plane
// decision then emits skip=1 with SSE 0 through the no-coefficient arm.
TEST_CASE("P4-12s: HBD ROTZOOM re-rank predicts the GLOBALMV leaf with the windowed warp") {
    const int B = 128;
    std::vector<std::uint16_t> ref(64 * 64);
    std::uint32_t s = 31337u;
    for (std::size_t i = 0; i < ref.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        ref[i] = (std::uint16_t)((s >> 22) & 0x3FF);
    }
    std::uint32_t stride = 0;
    const std::vector<std::uint16_t> pad = makePaddedRef(ref, 64, 64, B, &stride);
    const std::uint16_t* refTile = pad.data() + (std::size_t)B * stride + B;
    const int wm[6] = {3 << 16, -2 << 16, 65536 + 420, 380, -380, 65536 + 420};
    std::vector<std::uint16_t> src(64 * 64, 0);
    REQUIRE(pipeline::predictGmWarpWindowHbd(refTile, stride, nullptr, 0, nullptr, 0, B, 2, wm, 0, 0,
                                             10, 1 /* monochrome */, src.data(), 64u, nullptr, 0,
                                             nullptr, 0));

    pipeline::InterDecisionTrace tr{};
    tr.numCands = 1;
    tr.cands[0] = makeHbdCand(15 /* GLOBALMV */, 0, 0, 1000, 2000);
    pipeline::InterHbdRerankInput in{};
    in.srcY = src.data();
    in.srcStrideY = 64;
    in.refY = refTile;
    in.refStrideY = stride;
    in.fullLambdaHbd = kHbdTestLambda;
    in.bitDepth = 10;
    in.monochrome = true;
    in.qindex = 100;
    in.allowHighPrecisionMv = 1;
    in.interPredictionFn = &l19_encoder::interPredictAdapter;
    in.skipSearch = 1;
    in.txSearch = 1;
    in.gmBorder = B;
    in.gmWmtype = 2;
    for (int k = 0; k < 6; ++k) in.gmWmmat[k] = wm[k];
    pipeline::InterHbdRerankResult rr{};
    const std::uint32_t chosen = pipeline::chooseInterHbdCandidate(tr, in, &rr);
    REQUIRE(chosen == 0u);
    CHECK(rr.evaluated == 1u);
    CHECK(rr.candHbdSse[0] == 0u);
    CHECK(rr.candHbdSkip[0] == 1u);
    CHECK(rr.candHbdTxDepth[0] == 0u);
}

TEST_CASE("P4-12s: 8-bit ROTZOOM re-rank predicts the GLOBALMV leaf with the windowed warp") {
    const int B = 128;
    for (int chroma444 : {1, 0}) {
        const int cw = chroma444 ? 64 : 32;
        const int ch = 64;
        std::vector<std::uint8_t> refYv(64 * 64), refUv(cw * ch), refVv(cw * ch);
        std::uint32_t s = 4711u;
        for (std::size_t i = 0; i < refYv.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            refYv[i] = (std::uint8_t)(s >> 24);
        }
        for (std::size_t i = 0; i < refUv.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            refUv[i] = (std::uint8_t)(s >> 24);
            s = s * 1664525u + 1013904223u;
            refVv[i] = (std::uint8_t)(s >> 24);
        }
        pixels::Plane refYp(64, 64, B), refUp(cw, ch, B), refVp(cw, ch, B);
        for (int y = -B; y < 64 + B; ++y)
            for (int x = -B; x < 64 + B; ++x) {
                const int cx = std::max(0, std::min(63, x));
                const int cy = std::max(0, std::min(63, y));
                refYp.at(x, y) = refYv[(std::size_t)cy * 64 + cx];
            }
        for (int y = -B; y < ch + B; ++y)
            for (int x = -B; x < cw + B; ++x) {
                const int cx = std::max(0, std::min(cw - 1, x));
                const int cy = std::max(0, std::min(ch - 1, y));
                refUp.at(x, y) = refUv[(std::size_t)cy * cw + cx];
                refVp.at(x, y) = refVv[(std::size_t)cy * cw + cx];
            }
        const int wm[6] = {3 << 16, -2 << 16, 65536 + 420, 380, -380, 65536 + 420};
        pixels::Plane sY(64, 64, 8), sU(cw, ch, 8), sV(cw, ch, 8);
        REQUIRE(pipeline::predictGmWarpWindowQ8(refYp, refUp, refVp, B, 2, wm, chroma444,
                                                chroma444 ? 0 : 1, sY, sU, sV));
        std::uint32_t strideY = 0, strideC = 0;
        const std::vector<std::uint8_t> padY = makeBytePaddedRef(refYv, 64, 64, B, &strideY);
        const std::vector<std::uint8_t> padU = makeBytePaddedRef(refUv, cw, ch, B, &strideC);
        const std::vector<std::uint8_t> padV = makeBytePaddedRef(refVv, cw, ch, B, &strideC);
        pipeline::InterDecisionTrace tr{};
        tr.numCands = 1;
        tr.cands[0] = makeHbdCand(15 /* GLOBALMV */, 0, 0, 1000, 2000);
        pipeline::InterRerankInput in{};
        in.srcY = &sY.at(0, 0);
        in.srcStrideY = static_cast<std::uint32_t>(sY.stride());
        in.srcU = &sU.at(0, 0);
        in.srcStrideU = static_cast<std::uint32_t>(sU.stride());
        in.srcV = &sV.at(0, 0);
        in.srcStrideV = static_cast<std::uint32_t>(sV.stride());
        in.refY = padY.data() + (std::size_t)B * strideY + B;
        in.refStrideY = strideY;
        in.refU = padU.data() + (std::size_t)B * strideC + B;
        in.refStrideU = strideC;
        in.refV = padV.data() + (std::size_t)B * strideC + B;
        in.refStrideV = strideC;
        in.fullLambda = 33847u;
        in.chroma444 = chroma444;
        in.chroma422 = chroma444 ? 0 : 1;
        in.qindex = 100;
        in.allowHighPrecisionMv = 1;
        in.interPredictionFn = &l19_encoder::interPredictAdapter;
        in.skipSearch = 1;
        in.txSearch = 1;
        in.gmBorder = B;
        in.gmWmtype = 2;
        for (int k = 0; k < 6; ++k) in.gmWmmat[k] = wm[k];
        pipeline::InterRerankResult rr{};
        const std::uint32_t chosen = pipeline::chooseInterCandidate(tr, in, &rr);
        CAPTURE(chroma444);
        REQUIRE(chosen == 0u);
        CHECK(rr.evaluated == 1u);
        CHECK(rr.candSse[0] == 0u);
        CHECK(rr.candSkip[0] == 1u);
        CHECK(rr.candTxDepth[0] == 0u);
    }
}

// P4-12u: switchable interpolation filter search (IFS) on the 8-bit 4:2:0
// low-delay P multi-tile leaf. The reference ENC_MR arm runs interpolation
// filter search and signals interpolation_filter = SWITCHABLE; the port's
// decision engine already supports enableIfs (P2-15 IFS_MDS0), but the
// production low-delay P leaf kept EIGHTTAP_REGULAR and emitted no
// write_mb_interp_filter symbols. Smooth blobs translated by half a pixel per
// frame select EIGHTTAP_SMOOTH in both directions (pack 0x10001 = 1 | 1<<16).
// RED on f546834: F1FrameDecision had no interpFilters/ifs reporting; the
// reporting-only step reports ifs=0 and pack=0x0.
TEST_CASE("P4-12u: 8-bit low-delay P 4:2:0 selects switchable interpolation filters") {
    const int W = 128, H = 128;
    const int cells = 8;
    std::vector<int> grid((std::size_t)cells * cells);
    std::uint32_t s = 7u;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        grid[i] = (int)((s >> 8) % 256u);
    }
    auto sample = [&](double x, double y) {
        const double fx = std::max(0.0, std::min(cells - 1.001, x * cells / W));
        const double fy = std::max(0.0, std::min(cells - 1.001, y * cells / H));
        const int x0 = (int)fx, y0 = (int)fy;
        const double ax = fx - x0, ay = fy - y0;
        return (1 - ay) * ((1 - ax) * grid[(std::size_t)y0 * cells + x0] +
                           ax * grid[(std::size_t)y0 * cells + x0 + 1]) +
               ay * ((1 - ax) * grid[(std::size_t)(y0 + 1) * cells + x0] +
                     ax * grid[(std::size_t)(y0 + 1) * cells + x0 + 1]);
    };
    auto fillBlobFrame = [&](int f, pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) {
                const double val = sample(c + 0.5 * f, r + 0.5 * f * 0.5);
                y.at(c, r) = (std::uint8_t)std::max(0, std::min(255, (int)std::lround(val)));
            }
        for (int r = 0; r < H / 2; ++r)
            for (int c = 0; c < W / 2; ++c) {
                u.at(c, r) = 128;
                v.at(c, r) = 128;
            }
    };
    l19_encoder::LowDelayPEncoder* enc =
        l19_encoder::lowDelayPCreate(4, false, W, H, false, false, false, false, false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> dst(1u << 20, 0);
    pixels::Plane rY(W, H, 8), rU(W / 2, H / 2, 8), rV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d[3]{};
    pixels::Plane fY(W, H, 8), fU(W / 2, H / 2, 8), fV(W / 2, H / 2, 8);
    for (int f = 0; f < 3; ++f) {
        fillBlobFrame(f, fY, fU, fV);
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
    }
    CHECK(d[0].ifs == 0u);  // keyframe: no inter header field
    CHECK(d[1].ifs == 1u);  // P frame: interpolation_filter = SWITCHABLE
    CHECK(d[2].ifs == 1u);
    CHECK(d[1].interpFilters == 0x10001u);  // EIGHTTAP_SMOOTH in both directions
    l19_encoder::lowDelayPDestroy(enc);
}

// P4-12v: switchable interpolation filters on the 8-bit 4:4:4/4:2:2 low-delay
// P multi-tile leaf (the P4-12u wiring extended to the real 4:4:4/4:2:2 P
// leaf). Same smooth-blob content as P4-12u: the half-pixel translated P
// frames select EIGHTTAP_SMOOTH (pack 0x10001) and the header signals
// interpolation_filter = SWITCHABLE.
TEST_CASE("P4-12v: 8-bit low-delay P 4:4:4/4:2:2 selects switchable interpolation filters") {
    const int W = 128, H = 128;
    const int cells = 8;
    std::vector<int> grid((std::size_t)cells * cells);
    std::uint32_t s = 7u;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        grid[i] = (int)((s >> 8) % 256u);
    }
    auto sample = [&](double x, double y) {
        const double fx = std::max(0.0, std::min(cells - 1.001, x * cells / W));
        const double fy = std::max(0.0, std::min(cells - 1.001, y * cells / H));
        const int x0 = (int)fx, y0 = (int)fy;
        const double ax = fx - x0, ay = fy - y0;
        return (1 - ay) * ((1 - ax) * grid[(std::size_t)y0 * cells + x0] +
                           ax * grid[(std::size_t)y0 * cells + x0 + 1]) +
               ay * ((1 - ax) * grid[(std::size_t)(y0 + 1) * cells + x0] +
                     ax * grid[(std::size_t)(y0 + 1) * cells + x0 + 1]);
    };
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = (fmt == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        auto fillBlobFrame = [&](int f, pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) {
                    const double val = sample(c + 0.5 * f, r + 0.5 * f * 0.5);
                    y.at(c, r) = (std::uint8_t)std::max(0, std::min(255, (int)std::lround(val)));
                }
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    u.at(c, r) = 128;
                    v.at(c, r) = 128;
                }
        };
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, false, false, false, is444, !is444, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        l19_encoder::F1FrameDecision d[3]{};
        pixels::Plane fY(W, H, 8), fU(cw, ch, 8), fV(cw, ch, 8);
        for (int f = 0; f < 3; ++f) {
            fillBlobFrame(f, fY, fU, fV);
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[0].ifs == 0u);  // keyframe: no inter header field
        CHECK(d[1].ifs == 1u);  // P frame: interpolation_filter = SWITCHABLE
        CHECK(d[2].ifs == 1u);
        CHECK(d[1].interpFilters == 0x10001u);  // EIGHTTAP_SMOOTH in both directions
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P4-12w: switchable interpolation filters on the HBD (10/12-bit) low-delay P
// multi-tile leaf. Same smooth-blob content as P4-12u/P4-12v at the real bit
// depth; the half-pixel translated P frames select EIGHTTAP_SMOOTH (pack
// 0x10001) and the HBD frame header signals interpolation_filter = SWITCHABLE.
TEST_CASE("P4-12w: HBD low-delay P 10/12-bit selects switchable interpolation filters") {
    struct HbdIfsCfg { int bd; bool mono; bool c444; bool c422; };
    const HbdIfsCfg cfgs[5] = {{10, false, false, false}, {12, false, false, false},
                               {10, true, false, false}, {10, false, true, false},
                               {10, false, false, true}};
    const int W = 128, H = 128;
    const int cells = 8;
    std::vector<int> grid((std::size_t)cells * cells);
    std::uint32_t s = 7u;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        s = s * 1664525u + 1013904223u;
        grid[i] = (int)((s >> 8) % 256u);
    }
    auto sampleBlob = [&](double x, double y) {
        const double fx = std::max(0.0, std::min(cells - 1.001, x * cells / W));
        const double fy = std::max(0.0, std::min(cells - 1.001, y * cells / H));
        const int x0 = (int)fx, y0 = (int)fy;
        const double ax = fx - x0, ay = fy - y0;
        return (1 - ay) * ((1 - ax) * grid[(std::size_t)y0 * cells + x0] +
                           ax * grid[(std::size_t)y0 * cells + x0 + 1]) +
               ay * ((1 - ax) * grid[(std::size_t)(y0 + 1) * cells + x0] +
                     ax * grid[(std::size_t)(y0 + 1) * cells + x0 + 1]);
    };
    auto sampleSine = [&](double x, double y) {
        const double v = 128.0 + 60.0 * std::sin(2.0 * 3.14159265358979323846 * (x * 0.12) + 0.7) *
                                     std::cos(2.0 * 3.14159265358979323846 * (y * 0.12 * 0.7) + 0.3);
        return std::max(0.0, std::min(255.0, v));
    };
    for (const HbdIfsCfg& cfg : cfgs) {
        const int cw = cfg.mono ? 0 : (cfg.c444 ? W : W / 2);
        const int ch = cfg.mono ? 0 : ((cfg.c444 || cfg.c422) ? H : H / 2);
        const int maxv = (1 << cfg.bd) - 1;
        const int mid = 128 << (cfg.bd - 8);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0);
        std::vector<std::uint16_t> fU((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        std::vector<std::uint16_t> fV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, cfg.mono, true, false, false, cfg.c444, cfg.c422, cfg.bd);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.mono);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            recV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        l19_encoder::F1FrameDecision d[3]{};
        for (int f = 0; f < 3; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) {
                    const double val = (cfg.c444 || cfg.c422)
                        ? sampleBlob(c + 0.5 * f, r + 0.5 * f * 0.5)
                        : sampleSine(c + 0.5 * f, r + 0.5 * f * 0.5);
                    const int v = (int)std::lround(val * maxv / 255.0);
                    fY[(std::size_t)r * W + c] =
                        (std::uint16_t)std::max(0, std::min(maxv, v));
                }
            if (!cfg.mono) {
                for (int r = 0; r < ch; ++r)
                    for (int c = 0; c < cw; ++c) {
                        fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                        fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    }
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), cfg.mono ? nullptr : fU.data(),
                        cfg.mono ? nullptr : fV.data(), dst.data(), (std::uint32_t)dst.size(),
                        recY.data(), cfg.mono ? nullptr : recU.data(),
                        cfg.mono ? nullptr : recV.data(), &d[f], 100, 33847u, 30.0, W, H,
                        0) > 0);
        }
        CHECK(d[0].ifs == 0u);  // keyframe: no inter header field
        CHECK(d[1].ifs == 1u);  // P frame: interpolation_filter = SWITCHABLE
        CHECK(d[2].ifs == 1u);
        // 4:2:0/mono sine content picks MULTITAP_SHARP (0x20002); 4:4:4/4:2:2
        // smooth blobs pick EIGHTTAP_SMOOTH (0x10001); both directions share
        // the pack (enable_dual_filter 0).
        const std::uint32_t expPack = (cfg.c444 || cfg.c422) ? 0x10001u : 0x20002u;
        CHECK(d[1].interpFilters == expPack);
        const std::uint32_t p2 = d[2].interpFilters;
        CHECK((p2 & 0xFFFFu) == (p2 >> 16));
        CHECK((p2 & 0xFFFFu) <= 3u);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6d: multi-type transform search (TXT) on the 8-bit 4:2:0/mono low-delay
// P leaf. The ENC_MR cell's reduced_tx_set=1 inter ext-tx set is DCT_IDTX, so
// the leaf's tx_type_search tests DCT_DCT and IDTX per TU under the TXT
// rate-cost gate (txtRateCostTh=250) and the 15% SATD early exit
// (satdEarlyExitThInter=15). A 64x64 inter leaf whose frame-1 residual is a 4x4
// block of +120 impulses at the TU0 origin (TX_32X32 at tx_depth=1) selects
// IDTX for luma TU0: DCT_DCT eob 186 / dist 350,704 / cost 60,384,634 vs IDTX
// eob 25 / dist 15,616 / cost 6,405,635. The inter chroma transform type
// follows luma TU0 (IDTX), and the final leaf decision reports txDepth=1,
// txTypeY=9, txTypeUv=9.
TEST_CASE("P3-6d: 8-bit low-delay P 4:2:0 selects IDTX for a corner TU0 residual") {
    const int W = 128, H = 128;
    l19_encoder::LowDelayPEncoder* enc =
        l19_encoder::lowDelayPCreate(4, false, W, H, false, false, false, false, false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> dst(1u << 20, 0);
    pixels::Plane rY(W, H, 8), rU(W / 2, H / 2, 8), rV(W / 2, H / 2, 8);
    pixels::Plane fY(W, H, 8), fU(W / 2, H / 2, 8), fV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d[2]{};
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
        if (f == 1) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) fY.at(x, y) = 248;
        }
        for (int r = 0; r < H / 2; ++r)
            for (int c = 0; c < W / 2; ++c) { fU.at(c, r) = 128; fV.at(c, r) = 128; }
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
    }
    CHECK(d[0].txTypeY == 0u);   // keyframe: reporting left zero
    CHECK(d[0].txTypeUv == 0u);
    CHECK(d[1].skip == 0u);
    CHECK(d[1].txDepth == 1u);   // TX_32X32 TUs (the depth-0 TX_64X64 stays DCT_DCT)
    CHECK(d[1].txTypeY == 9u);   // IDTX for luma TU0
    CHECK(d[1].txTypeUv == 9u);  // inter chroma follows luma TU0
    CHECK(d[1].mode == 13);      // the single-leaf inter winner
    CHECK(d[1].mvX == 0);
    CHECK(d[1].mvY == 0);
    CHECK(d[1].fullDist == 15616ull);
    CHECK(d[1].totalRate == 81699ull);
    CHECK(d[1].chosenCost == 7399758ull);
    l19_encoder::lowDelayPDestroy(enc);
}

// P3-6d: the same leaf keeps DCT_DCT when the residual is a 4x4 grid of +120
// impulses at stride 3 (positions 0,3,6,9): DCT_DCT's SATD is 6,259 and IDTX's
// is 7,680, so the 15% SATD early exit prunes IDTX and the leaf reports
// txDepth=1, txTypeY=0, txTypeUv=0 (dist 3,092,016, rate 112,448). This pins
// content-driven TXT selection rather than an unconditional IDTX override.
TEST_CASE("P3-6d: 8-bit low-delay P 4:2:0 SATD early exit keeps DCT_DCT") {
    const int W = 128, H = 128;
    l19_encoder::LowDelayPEncoder* enc =
        l19_encoder::lowDelayPCreate(4, false, W, H, false, false, false, false, false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> dst(1u << 20, 0);
    pixels::Plane rY(W, H, 8), rU(W / 2, H / 2, 8), rV(W / 2, H / 2, 8);
    pixels::Plane fY(W, H, 8), fU(W / 2, H / 2, 8), fV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d[2]{};
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
        if (f == 1) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) fY.at(3 * x, 3 * y) = 248;
        }
        for (int r = 0; r < H / 2; ++r)
            for (int c = 0; c < W / 2; ++c) { fU.at(c, r) = 128; fV.at(c, r) = 128; }
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
    }
    CHECK(d[1].skip == 0u);
    CHECK(d[1].txDepth == 1u);
    CHECK(d[1].txTypeY == 0u);   // DCT_DCT: IDTX pruned by the SATD early exit
    CHECK(d[1].txTypeUv == 0u);
    CHECK(d[1].mode == 13);
    CHECK(d[1].fullDist == 3092016ull);
    CHECK(d[1].totalRate == 112448ull);
    CHECK(d[1].chosenCost == 403211695ull);
    l19_encoder::lowDelayPDestroy(enc);
}

// P3-6d: the restoration pass-2 re-decision must run the same multi-type TXT
// search as pass 1. The restoration drive builds its parameters and the emitted
// recon from the pass-1 stream; a DCT-only pass-2 re-decision (the historical
// omission of in.enableTxt on the pass-2 decideInterBlock64 input) emits
// different transform types/coefficients than the recon that was filtered, so
// decoders diverge from the encoder recon. Corner-impulse fixture with
// restoration enabled: pass 1 selects IDTX for luma TU0 (txTypeY 9) and the
// pass-2 re-decision must select the same IDTX (pass2TxTypeY 9).
TEST_CASE("P3-6d: restoration pass-2 re-decision carries the TXT transform type") {
    const int W = 128, H = 128;
    l19_encoder::LowDelayPEncoder* enc =
        l19_encoder::lowDelayPCreate(4, /*restoration*/ true, W, H, false, false, false, false,
                                     false, false, 8);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> dst(1u << 20, 0);
    pixels::Plane rY(W, H, 8), rU(W / 2, H / 2, 8), rV(W / 2, H / 2, 8);
    pixels::Plane fY(W, H, 8), fU(W / 2, H / 2, 8), fV(W / 2, H / 2, 8);
    l19_encoder::F1FrameDecision d[2]{};
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
        if (f == 1) {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) fY.at(x, y) = 248;
        }
        for (int r = 0; r < H / 2; ++r)
            for (int c = 0; c < W / 2; ++c) { fU.at(c, r) = 128; fV.at(c, r) = 128; }
        REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                    enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                    &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
    }
    CHECK(d[1].skip == 0u);
    CHECK(d[1].txDepth == 1u);
    CHECK(d[1].txTypeY == 9u);   // IDTX selected by pass 1
    CHECK(d[1].txTypeUv == 9u);  // chroma follows luma TU0
    CHECK(d[1].pass2TxTypeY == 9u);   // pass 2 re-decides to the same IDTX
    CHECK(d[1].pass2TxTypeUv == 9u);
    l19_encoder::lowDelayPDestroy(enc);
}

// P3-6e: multi-type TXT on the 8-bit 4:4:4/4:2:2 low-delay P leaf. The
// real-plane re-rank evaluates DCT_DCT and IDTX for each lossy depth-1
// TX_32X32 luma TU (ENC_MR level-3 controls: rate-cost threshold 250, 15%
// inter SATD early exit) and the emitter carries the chosen types. Corner
// TU0 fixture (frame 1 = flat 128 + 4x4 block of +120 impulses at the TU0
// origin, chroma flat): the luma TU0 residual is a corner impulse so IDTX
// wins (txTypeY 9) and the inter chroma TU0 follows luma TU0 (txTypeUv 9);
// TUs 1..3 have a zero residual and stay DCT_DCT.
TEST_CASE("P3-6e: 8-bit low-delay P 4:4:4/4:2:2 selects IDTX for a corner TU0 residual") {
    const int W = 128, H = 128;
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = (fmt == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, false, false, false, is444, !is444, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        pixels::Plane fY(W, H, 8), fU(cw, ch, 8), fV(cw, ch, 8);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU.at(c, r) = 128;
                    fV.at(c, r) = 128;
                }
            if (f == 1) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x) fY.at(x, y) = 248;
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[0].txTypeY == 0u);   // keyframe: TXT off
        CHECK(d[0].txTypeUv == 0u);
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 9u);   // IDTX for luma TU0
        CHECK(d[1].txTypeUv == 9u);  // chroma TU0 follows luma TU0
        CHECK(d[1].txTypeYTu[0] == 9u);
        CHECK(d[1].txTypeYTu[1] == 0u);
        CHECK(d[1].txTypeYTu[2] == 0u);
        CHECK(d[1].txTypeYTu[3] == 0u);
        CHECK(d[1].txTypeUvTu[0] == 9u);
        CHECK(d[1].txTypeUvTu[1] == 0u);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6e: inter chroma follows the luma transform type at the chroma TU's
// origin (av1_get_tx_type: luma tx_type_map at the subsampled origin). 4:4:4:
// a bottom-right impulse makes luma TU3 and chroma TU3 IDTX while TU0..2 stay
// DCT_DCT. 4:2:2: a left-middle impulse at luma (0,32) makes luma TU2 IDTX;
// the chroma TU at (0,32) (chroma TU1) maps to luma TU2 and follows it.
TEST_CASE("P3-6e: 8-bit low-delay P 4:4:4/4:2:2 chroma follows the luma TU at its origin") {
    const int W = 128, H = 128;
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = (fmt == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        // Impulse origins in luma and chroma coordinates.
        const int lx = is444 ? 32 : 0;
        const int ly = 32;
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, false, false, false, is444, !is444, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        pixels::Plane fY(W, H, 8), fU(cw, ch, 8), fV(cw, ch, 8);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU.at(c, r) = 128;
                    fV.at(c, r) = 128;
                }
            if (f == 1) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x) fY.at(lx + x, ly + y) = 248;
                if (is444) {
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x) {
                            fU.at(32 + x, 32 + y) = 248;
                            fV.at(32 + x, 32 + y) = 248;
                        }
                } else {
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x) {
                            fU.at(0 + x, 32 + y) = 248;
                            fV.at(0 + x, 32 + y) = 248;
                        }
                }
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 0u);   // luma TU0 is flat
        CHECK(d[1].txTypeUv == 0u);  // chroma TU0 maps to luma TU0
        if (is444) {
            CHECK(d[1].txTypeYTu[0] == 0u);
            CHECK(d[1].txTypeYTu[1] == 0u);
            CHECK(d[1].txTypeYTu[2] == 0u);
            CHECK(d[1].txTypeYTu[3] == 9u);
            CHECK(d[1].txTypeUvTu[0] == 0u);
            CHECK(d[1].txTypeUvTu[1] == 0u);
            CHECK(d[1].txTypeUvTu[2] == 0u);
            CHECK(d[1].txTypeUvTu[3] == 9u);
        } else {
            CHECK(d[1].txTypeYTu[0] == 0u);
            CHECK(d[1].txTypeYTu[1] == 0u);
            CHECK(d[1].txTypeYTu[2] == 9u);
            CHECK(d[1].txTypeYTu[3] == 0u);
            CHECK(d[1].txTypeUvTu[0] == 0u);
            CHECK(d[1].txTypeUvTu[1] == 9u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6e: the re-rank TXT search is a real RD comparison, not an unconditional
// IDTX preference. Frame 1 carries a dense smooth ramp (128 + x + y) in the
// top-left 32x32 TU only, zeros elsewhere: depth 1 localizes the residual to
// TU0 (TUs 1..3 are all-zero) and inside TU0 the DCT_DCT RD cost (a few
// low-frequency coefficients) beats IDTX (1024 dense identity coefficients),
// so the TUs stay DCT_DCT. (The 15% inter SATD early exit is the same TU
// search's gate; on this fixture the RD comparison already favours DCT.)
TEST_CASE("P3-6e: 8-bit low-delay P 4:4:4/4:2:2 keeps DCT_DCT on a smooth localized ramp") {
    const int W = 128, H = 128;
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = (fmt == 0);
        const int cw = is444 ? W : W / 2;
        const int ch = H;
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, false, false, false, is444, !is444, 8);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        pixels::Plane rY(W, H, 8), rU(cw, ch, 8), rV(cw, ch, 8);
        pixels::Plane fY(W, H, 8), fU(cw, ch, 8), fV(cw, ch, 8);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY.at(c, r) = 128;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU.at(c, r) = 128;
                    fV.at(c, r) = 128;
                }
            if (f == 1) {
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c)
                        fY.at(c, r) = static_cast<std::uint8_t>(128 + c + r);
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame(
                        enc, fY, fU, fV, dst.data(), (std::uint32_t)dst.size(), &rY, &rU, &rV,
                        &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 0u);
        CHECK(d[1].txTypeUv == 0u);
        for (int ti = 0; ti < 4; ++ti) {
            CHECK(d[1].txTypeYTu[ti] == 0u);
            CHECK(d[1].txTypeUvTu[ti] == 0u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6f: multi-type TXT on the HBD (10/12-bit) 4:2:0/mono low-delay P leaf.
// The HBD real-plane re-rank (evaluateHbdLossy) evaluates DCT_DCT and IDTX
// for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 controls
// and the emitter (encodeHbd10InterLeaf) transforms/quantizes/writes/inverse-
// transforms each luma TU with the chosen type; the single 4:2:0 chroma TU at
// (0,0) follows luma TU0. Corner-TU0 fixture (frame 1 = mid + a 4x4 block of
// +120<<(bd-8) impulses at the TU0 origin, chroma flat): luma TU0 selects
// IDTX (txTypeY 9), chroma reports the mapped type 9 on 4:2:0 (no chroma on
// mono), TUs 1..3 stay DCT_DCT.
TEST_CASE("P3-6f: HBD low-delay P 4:2:0/mono selects IDTX for a corner TU0 residual") {
    struct HbdTxtCfg { int bd; bool mono; };
    const HbdTxtCfg cfgs[3] = {{10, false}, {12, false}, {10, true}};
    const int W = 128, H = 128;
    for (const HbdTxtCfg& cfg : cfgs) {
        const int cw = cfg.mono ? 0 : W / 2;
        const int ch = cfg.mono ? 0 : H / 2;
        const int maxv = (1 << cfg.bd) - 1;
        const int mid = 128 << (cfg.bd - 8);
        const int amp = 120 << (cfg.bd - 8);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.mono);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, cfg.mono, true, false, false, false, false, cfg.bd);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            recV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0),
            fU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            fV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY[(std::size_t)r * W + c] = (std::uint16_t)mid;
            if (!cfg.mono) {
                for (int r = 0; r < ch; ++r)
                    for (int c = 0; c < cw; ++c) {
                        fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                        fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    }
            }
            if (f == 1) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        fY[(std::size_t)y * W + x] =
                            (std::uint16_t)std::min(maxv, mid + amp);
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), cfg.mono ? nullptr : fU.data(),
                        cfg.mono ? nullptr : fV.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(),
                        cfg.mono ? nullptr : recU.data(),
                        cfg.mono ? nullptr : recV.data(), &d[f], 100, 33847u, 30.0, W, H,
                        0) > 0);
        }
        CHECK(d[0].txTypeY == 0u);   // keyframe: TXT off
        CHECK(d[0].txTypeUv == 0u);
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 9u);   // IDTX for luma TU0
        CHECK(d[1].txTypeYTu[0] == 9u);
        CHECK(d[1].txTypeYTu[1] == 0u);
        CHECK(d[1].txTypeYTu[2] == 0u);
        CHECK(d[1].txTypeYTu[3] == 0u);
        if (cfg.mono) {
            CHECK(d[1].txTypeUv == 0u);
            CHECK(d[1].txTypeUvTu[0] == 0u);
        } else {
            CHECK(d[1].txTypeUv == 9u);      // 4:2:0 chroma TU0 follows luma TU0
            CHECK(d[1].txTypeUvTu[0] == 9u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6f: the HBD re-rank TXT search is a real RD comparison, not an
// unconditional IDTX preference. Frame 1 carries a dense smooth ramp
// (mid + (x + y) << (bd - 8)) in the top-left 32x32 TU only, zeros elsewhere:
// depth 1 localizes the residual to TU0 and the DCT_DCT RD cost beats IDTX,
// so the TUs stay DCT_DCT (txTypeY/txTypeUv and every per-TU type 0).
TEST_CASE("P3-6f: HBD low-delay P 4:2:0/mono keeps DCT_DCT on a smooth localized ramp") {
    struct HbdTxtCfg { int bd; bool mono; };
    const HbdTxtCfg cfgs[2] = {{10, false}, {10, true}};
    const int W = 128, H = 128;
    for (const HbdTxtCfg& cfg : cfgs) {
        const int cw = cfg.mono ? 0 : W / 2;
        const int ch = cfg.mono ? 0 : H / 2;
        const int mid = 128 << (cfg.bd - 8);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.mono);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, cfg.mono, true, false, false, false, false, cfg.bd);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            recV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0),
            fU((std::size_t)std::max(1, cw) * std::max(1, ch), 0),
            fV((std::size_t)std::max(1, cw) * std::max(1, ch), 0);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY[(std::size_t)r * W + c] = (std::uint16_t)mid;
            if (!cfg.mono) {
                for (int r = 0; r < ch; ++r)
                    for (int c = 0; c < cw; ++c) {
                        fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                        fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    }
            }
            if (f == 1) {
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c)
                        fY[(std::size_t)r * W + c] =
                            (std::uint16_t)(mid + ((c + r) << (cfg.bd - 8)));
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), cfg.mono ? nullptr : fU.data(),
                        cfg.mono ? nullptr : fV.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(),
                        cfg.mono ? nullptr : recU.data(),
                        cfg.mono ? nullptr : recV.data(), &d[f], 100, 33847u, 30.0, W, H,
                        0) > 0);
        }
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 0u);
        CHECK(d[1].txTypeUv == 0u);
        for (int ti = 0; ti < 4; ++ti) {
            CHECK(d[1].txTypeYTu[ti] == 0u);
            CHECK(d[1].txTypeUvTu[ti] == 0u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6g: multi-type TXT on the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P leaf.
// The HBD real-plane re-rank (evaluateHbdLossy) evaluates DCT_DCT and IDTX for
// each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 controls and
// the emitter (encodeFrameInterZeroMvChromaHbd10Q) transforms/quantizes/
// writes/inverse-transforms each luma TU with the chosen type; inter chroma
// follows the luma type at its origin (av1_get_tx_type). Corner-TU0 fixture
// (frame 1 = mid + a 4x4 block of +120<<(bd-8) impulses at the TU0 origin,
// chroma flat): luma TU0 selects IDTX (txTypeY 9), chroma TU0 reports the
// mapped luma TU0 type 9, TUs 1..3 stay DCT_DCT. On 4:2:2 chroma TU1
// reports luma TU2 (0); on 4:4:4 chroma TUs 1..3 report luma TUs 1..3 (0).
TEST_CASE("P3-6g: HBD low-delay P 4:4:4/4:2:2 selects IDTX for a corner TU0 residual") {
    struct HbdTxtCfg { int bd; bool c444; bool c422; };
    const HbdTxtCfg cfgs[3] = {{10, true, false}, {12, true, false},
                               {10, false, true}};
    const int W = 128, H = 128;
    for (const HbdTxtCfg& cfg : cfgs) {
        const int cw = cfg.c444 ? W : W / 2;
        const int ch = H;
        const int maxv = (1 << cfg.bd) - 1;
        const int mid = 128 << (cfg.bd - 8);
        const int amp = 120 << (cfg.bd - 8);
        CAPTURE(cfg.bd);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, true, false, false, cfg.c444, cfg.c422, cfg.bd);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)cw * ch, 0), recV((std::size_t)cw * ch, 0);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0),
            fU((std::size_t)cw * ch, 0), fV((std::size_t)cw * ch, 0);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY[(std::size_t)r * W + c] = (std::uint16_t)mid;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                }
            if (f == 1) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        fY[(std::size_t)y * W + x] =
                            (std::uint16_t)std::min(maxv, mid + amp);
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), fU.data(), fV.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(), recU.data(),
                        recV.data(), &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[0].txTypeY == 0u);   // keyframe: TXT off
        CHECK(d[0].txTypeUv == 0u);
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 9u);   // IDTX for luma TU0
        CHECK(d[1].txTypeUv == 9u);  // chroma TU0 follows luma TU0
        CHECK(d[1].txTypeYTu[0] == 9u);
        CHECK(d[1].txTypeYTu[1] == 0u);
        CHECK(d[1].txTypeYTu[2] == 0u);
        CHECK(d[1].txTypeYTu[3] == 0u);
        CHECK(d[1].txTypeUvTu[0] == 9u);
        CHECK(d[1].txTypeUvTu[1] == 0u);
        CHECK(d[1].txTypeUvTu[2] == 0u);
        CHECK(d[1].txTypeUvTu[3] == 0u);
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6g: HBD inter chroma follows the luma transform type at the chroma TU's
// origin (av1_get_tx_type: luma tx_type_map at the subsampled origin). 4:4:4:
// a bottom-right impulse makes luma TU3 and chroma TU3 IDTX while TU0..2 stay
// DCT_DCT. 4:2:2: a left-middle impulse at luma (0,32) makes luma TU2 IDTX;
// the chroma TU at (0,32) (chroma TU1) maps to luma TU2 and follows it.
TEST_CASE("P3-6g: HBD low-delay P 4:4:4/4:2:2 chroma follows the luma TU at its origin") {
    struct HbdTxtCfg { int bd; bool c444; bool c422; };
    const HbdTxtCfg cfgs[2] = {{10, true, false}, {10, false, true}};
    const int W = 128, H = 128;
    for (const HbdTxtCfg& cfg : cfgs) {
        const int cw = cfg.c444 ? W : W / 2;
        const int ch = H;
        const int maxv = (1 << cfg.bd) - 1;
        const int mid = 128 << (cfg.bd - 8);
        const int amp = 120 << (cfg.bd - 8);
        const int lx = cfg.c444 ? 32 : 0;
        const int ly = 32;
        const int cx = cfg.c444 ? 32 : 0;
        const int cy = 32;
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, true, false, false, cfg.c444, cfg.c422, cfg.bd);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)cw * ch, 0), recV((std::size_t)cw * ch, 0);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0),
            fU((std::size_t)cw * ch, 0), fV((std::size_t)cw * ch, 0);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY[(std::size_t)r * W + c] = (std::uint16_t)mid;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                }
            if (f == 1) {
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        fY[(std::size_t)(ly + y) * W + lx + x] =
                            (std::uint16_t)std::min(maxv, mid + amp);
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x) {
                        fU[(std::size_t)(cy + y) * cw + cx + x] =
                            (std::uint16_t)std::min(maxv, mid + amp);
                        fV[(std::size_t)(cy + y) * cw + cx + x] =
                            (std::uint16_t)std::min(maxv, mid + amp);
                    }
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), fU.data(), fV.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(), recU.data(),
                        recV.data(), &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 0u);   // luma TU0 is flat
        CHECK(d[1].txTypeUv == 0u);  // chroma TU0 maps to luma TU0
        if (cfg.c444) {
            CHECK(d[1].txTypeYTu[0] == 0u);
            CHECK(d[1].txTypeYTu[1] == 0u);
            CHECK(d[1].txTypeYTu[2] == 0u);
            CHECK(d[1].txTypeYTu[3] == 9u);
            CHECK(d[1].txTypeUvTu[0] == 0u);
            CHECK(d[1].txTypeUvTu[1] == 0u);
            CHECK(d[1].txTypeUvTu[2] == 0u);
            CHECK(d[1].txTypeUvTu[3] == 9u);
        } else {
            CHECK(d[1].txTypeYTu[0] == 0u);
            CHECK(d[1].txTypeYTu[1] == 0u);
            CHECK(d[1].txTypeYTu[2] == 9u);
            CHECK(d[1].txTypeYTu[3] == 0u);
            CHECK(d[1].txTypeUvTu[0] == 0u);
            CHECK(d[1].txTypeUvTu[1] == 9u);
            CHECK(d[1].txTypeUvTu[2] == 0u);
            CHECK(d[1].txTypeUvTu[3] == 0u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}

// P3-6g: the HBD 4:4:4/4:2:2 re-rank TXT search is a real RD comparison, not
// an unconditional IDTX preference. Frame 1 carries a dense smooth ramp
// (mid + (x + y) << (bd - 8)) in the top-left 32x32 TU only, elsewhere mid:
// depth 1 localizes the residual to TU0 and the DCT_DCT RD cost beats IDTX,
// so the TUs stay DCT_DCT (txTypeY/txTypeUv and every per-TU type 0).
TEST_CASE("P3-6g: HBD low-delay P 4:4:4/4:2:2 keeps DCT_DCT on a smooth localized ramp") {
    struct HbdTxtCfg { int bd; bool c444; bool c422; };
    const HbdTxtCfg cfgs[2] = {{10, true, false}, {10, false, true}};
    const int W = 128, H = 128;
    for (const HbdTxtCfg& cfg : cfgs) {
        const int cw = cfg.c444 ? W : W / 2;
        const int ch = H;
        const int mid = 128 << (cfg.bd - 8);
        CAPTURE(cfg.c444);
        CAPTURE(cfg.c422);
        l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(
            4, false, W, H, false, true, false, false, cfg.c444, cfg.c422, cfg.bd);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> dst(1u << 20, 0);
        std::vector<std::uint16_t> recY((std::size_t)W * H, 0),
            recU((std::size_t)cw * ch, 0), recV((std::size_t)cw * ch, 0);
        std::vector<std::uint16_t> fY((std::size_t)W * H, 0),
            fU((std::size_t)cw * ch, 0), fV((std::size_t)cw * ch, 0);
        l19_encoder::F1FrameDecision d[2]{};
        for (int f = 0; f < 2; ++f) {
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) fY[(std::size_t)r * W + c] = (std::uint16_t)mid;
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    fU[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                    fV[(std::size_t)r * cw + c] = (std::uint16_t)mid;
                }
            if (f == 1) {
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c)
                        fY[(std::size_t)r * W + c] =
                            (std::uint16_t)(mid + ((c + r) << (cfg.bd - 8)));
            }
            REQUIRE(l19_encoder::lowDelayPEncodeFrame10(
                        enc, fY.data(), fU.data(), fV.data(), dst.data(),
                        (std::uint32_t)dst.size(), recY.data(), recU.data(),
                        recV.data(), &d[f], 100, 33847u, 30.0, W, H, 0) > 0);
        }
        CHECK(d[1].skip == 0u);
        CHECK(d[1].txDepth == 1u);
        CHECK(d[1].txTypeY == 0u);
        CHECK(d[1].txTypeUv == 0u);
        for (int ti = 0; ti < 4; ++ti) {
            CHECK(d[1].txTypeYTu[ti] == 0u);
            CHECK(d[1].txTypeUvTu[ti] == 0u);
        }
        l19_encoder::lowDelayPDestroy(enc);
    }
}
