// P2-14a: artifact E - the global-motion + GLOBALMV two-frame stream.
//
// encodeSearchedInterGmFrame composes:
//   frame 0 = keyframe walk over a deterministic 8x8-block hash texture;
//   frame 1 source = frame 0 source shifted right 4 / down 2 luma px (2 / 1
//             chroma px), edge-clamped (inside the P2-5 ME 8x8 search
//             window; the asymmetric shift makes the wmmat[0]/[1] swap
//             observable);
//   decision = searched 2x2 grid with enableGm = 1: gm_level 4 controls
//             (P2-5 performGmDetection -> rc_me_allow_gm; MV_8x8
//             correspondence_from_mvs over the ME results; RANSAC
//             TRANSLATION..ROTZOOM; 5 refine steps; chess_rfn 1;
//             rfn_early_exit 1; skip_identity 1), set_global_motion_field
//             (TRANSLATION convert_to_trans_prec * 8192 + the spec wmmat
//             swap), inject_global_candidates (GLOBALMV mv from
//             gm_get_motion_vector_enc);
//   oracle = GM estimate TRANSLATION (-262144,-131072) (-4,-2 px) ->
//             set_global_motion_field field/header wmmat
//             (-131072,-262144,65536,0,0,65536); TL GLOBALMV (-32,-16)
//             chosen; TR/BL/BR NEARESTMV (-32,-16) chosen (the global MV
//             inherited through
//             the AMVP stack; NEARESTMV at the same MV is cheaper than
//             GLOBALMV on the zeromv symbol);
//   header = v6 walk with motion-mode flags 0 (88-bit base) plus
//             write_global_motion for LAST (TRANSLATION, the recovered
//             wmmat; the other refs IDENTITY).
//
// Three-way identity:
//  (1) driver TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_gm.obu;
//  (2) decision oracle + GLOBALMV candidate / cost structure + GM model;
//  (3) driver recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_gm_recon.raw (12,288 B =
//      frame 0 hash-keyframe recon Y/U/V + frame 1 GM-inter recon Y/U/V; the
//      frame-0 keyframe is not an ecs4 gate fixture, so its recon travels in
//      the committed raw), which tools/verify_decode4.ps1 -InterSearchG 64
//      compares all six decoded planes against.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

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

void writeFileBytes(const std::string& relPath, const unsigned char* data, size_t n) {
    const std::string path = std::string(REPO_ROOT) + "/" + relPath;
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "wb");
    if (!fp) return;
    if (n > 0) fwrite(data, 1, n, fp);
    fclose(fp);
}

bool dumpRequested() {
    char* v = nullptr;
    size_t n = 0;
    _dupenv_s(&v, &n, "P2_DUMP_GM");
    const bool on = v != nullptr && n > 1;
    free(v);
    return on;
}

}  // namespace

TEST_CASE("P2-14a artifact E: GM 2-frame TU == artifact; oracle; recon == raw") {
    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r0Y(64, 64, 16), r0U(32, 32, 16), r0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    pipeline::InterGridDecision gd{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterGmFrame(
        tu.data(), (std::uint32_t)tu.size(), &r0Y, &r0U, &r0V, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);

    if (dumpRequested()) {
        writeFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_gm.obu", tu.data(),
                       tuSize);
        std::vector<unsigned char> raw(12288, 0);
        for (int y = 0; y < 64; ++y)
            std::memcpy(&raw[(size_t)y * 64], &r0Y.at(0, 0) + (size_t)y * r0Y.stride(), 64);
        for (int y = 0; y < 32; ++y) {
            std::memcpy(&raw[4096 + (size_t)y * 32], &r0U.at(0, 0) + (size_t)y * r0U.stride(), 32);
            std::memcpy(&raw[4096 + 1024 + (size_t)y * 32], &r0V.at(0, 0) + (size_t)y * r0V.stride(), 32);
        }
        for (int y = 0; y < 64; ++y)
            std::memcpy(&raw[6144 + (size_t)y * 64], &rY.at(0, 0) + (size_t)y * rY.stride(), 64);
        for (int y = 0; y < 32; ++y) {
            std::memcpy(&raw[6144 + 4096 + (size_t)y * 32], &rU.at(0, 0) + (size_t)y * rU.stride(), 32);
            std::memcpy(&raw[6144 + 4096 + 1024 + (size_t)y * 32], &rV.at(0, 0) + (size_t)y * rV.stride(),
                        32);
        }
        writeFileBytes("src/l8_bitstream/tests/goldens/inter_search64_gm_recon.raw", raw.data(), raw.size());
    }

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_gm.obu", &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) GM model + decision oracle.
    CHECK((int)gd.gmApplied == 1);
    CHECK(gd.gmWmtype == 1 /* TRANSLATION */);
    CHECK(gd.gmEstWmtype == 1);
    static const std::int32_t kAimGmEst[6] = {-262144, -131072, 65536, 0, 0, 65536};
    static const std::int32_t kAimGm[6] = {-131072, -262144, 65536, 0, 0, 65536};
    for (int k = 0; k < 6; ++k) {
        CHECK(gd.gmWmmat[k] == kAimGm[k]);
        CHECK(gd.gmEstWmmat[k] == kAimGmEst[k]);
    }
    CHECK(gd.gmCorrespondences == 64);
    CHECK(gd.gmRefSad == 153960);
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {15 /* GLOBALMV */, 13 /* NEARESTMV */, 13, 13};
    static const std::int16_t kAimMvx[4] = {-32, -32, -32, -32};
    static const std::int16_t kAimMvy[4] = {-16, -16, -16, -16};
    static const int kAimChosen[4] = {2, 0, 0, 0};
    static const std::uint32_t kAimNc[4] = {3, 2, 2, 2};
    const std::int32_t kPackedMv32 =
        (std::int32_t)(((std::uint32_t)(std::uint16_t)(std::int16_t)-16 << 16) |
                       (std::uint32_t)(std::uint16_t)(std::int16_t)-32);
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK((int)ld.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)ld.blk.block_mi.motion_mode == 0);
        CHECK((int)ld.blk.block_mi.ref_frame[0] == 1);
        CHECK((int)ld.blk.block_mi.ref_frame[1] == -1);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)ld.trace.chosenIndex == kAimChosen[li]);
        CHECK(ld.trace.numCands == kAimNc[li]);
        // The injected GLOBALMV candidate: mode 15, mv = global MV, pred 0,
        // SIMPLE, npr 0.
        bool sawGlobal = false;
        for (std::uint32_t ci = 0; ci < ld.trace.numCands; ++ci) {
            const pipeline::InterDecisionCand& c = ld.trace.cands[ci];
            if (c.mode == 15) {
                sawGlobal = true;
                CHECK(c.mv[0] == kPackedMv32);
                CHECK(c.predMv[0] == 0);
                CHECK(c.motionMode == 0);
                CHECK(c.numProjRef == 0);
            }
        }
        CHECK(sawGlobal);
    }
    // TL: GLOBALMV beats its NEWMV twin at the same MV on the MV rate; its
    // luma distortion equals the NEWMV twin's.
    {
        const pipeline::InterGridLeafDecision& tl = gd.leaves[0];
        CHECK(tl.trace.cands[1].mode == 16);
        CHECK(tl.trace.cands[2].mode == 15);
        CHECK(tl.trace.cands[1].lumaFastDist == tl.trace.cands[2].lumaFastDist);
        CHECK(tl.trace.cands[2].fastCost < tl.trace.cands[1].fastCost);
        CHECK(tl.trace.chosenCost == tl.trace.cands[2].fullCost);
        CHECK(tl.trace.chosenCost == 399226140ULL);  // dtrace9 case 13 full_cost
    }
    // TR/BL/BR: NEARESTMV at the same MV is cheaper than GLOBALMV on the fast
    // cost and is also the full-RD winner.
    static const std::uint64_t kAimFull[3] = {655998313ULL, 492854633ULL, 353333054ULL};
    for (int li = 1; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK(ld.trace.cands[0].mode == 13);
        CHECK(ld.trace.cands[1].mode == 15);
        CHECK(ld.trace.cands[0].lumaFastDist == ld.trace.cands[1].lumaFastDist);
        CHECK(ld.trace.cands[0].fastCost < ld.trace.cands[1].fastCost);
        CHECK(ld.trace.chosenCost == ld.trace.cands[0].fullCost);
        CHECK(ld.trace.chosenCost == kAimFull[li - 1]);  // dtrace9 cases 14..16
    }

    // (3) driver recon == committed raw (F0 Y/U/V then F1 Y/U/V, 4:2:0).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_gm_recon.raw", &raw));
    REQUIRE(raw.size() == 12288);
    int diff = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            if (r0Y.at(x, y) != raw[(size_t)y * 64 + x]) ++diff;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            if (r0U.at(x, y) != raw[4096 + (size_t)y * 32 + x]) ++diff;
            if (r0V.at(x, y) != raw[4096 + 1024 + (size_t)y * 32 + x]) ++diff;
        }
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            if (rY.at(x, y) != raw[6144 + (size_t)y * 64 + x]) ++diff;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            if (rU.at(x, y) != raw[6144 + 4096 + (size_t)y * 32 + x]) ++diff;
            if (rV.at(x, y) != raw[6144 + 4096 + 1024 + (size_t)y * 32 + x]) ++diff;
        }
    CHECK(diff == 0);
}
