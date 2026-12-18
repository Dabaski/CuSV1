// P2-14b: artifact E2 - the ROTZOOM global-motion + GLOBALMV two-frame stream.
//
// encodeSearchedInterGmRotFrame composes:
//   frame 0 = keyframe walk over the artifact-E 8x8-block hash texture;
//   frame 1 source = frame 0 source rotated 6 degrees about the frame centre
//             (luma (32,32), chroma (16,16)), bilinearly resampled;
//   decision = searched 2x2 grid with enableGm = 1: gm_level 4 controls,
//             RANSAC TRANSLATION..ROTZOOM selects ROTZOOM (57 inliers of 64,
//             refinement produces wmmat (-221184,228352,65418,6908,-6908,
//             65418) - estimate == field model: no wmmat[0]/[1] swap for a
//             non-translation model; the swap is TRANSLATION-only);
//             GLOBALMV MVs from the shear quad at the leaf centres:
//             TL (-15,15), TR (-15,-12), BL (12,15), BR (12,-12); all four
//             leaves choose GLOBALMV (candidate index 2 of 3);
//   header = v6 walk with motion-mode flags 0 (88-bit base) plus
//             write_global_motion for LAST (ROTZOOM + quantized wmmat);
//   prediction = the header GM model through the l17 warp predictor (the
//             adapter's nontranslational GLOBALMV arm), matching the
//             decoder's is_global_mv_block warp path.
//
// Three-way identity:
//  (1) driver TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_gm_rot.obu;
//  (2) decision oracle + model/MV/cost structure;
//  (3) driver recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_gm_rot_recon.raw
//      (12,288 B = frame 0 hash-keyframe recon Y/U/V + frame 1 GM-inter recon
//      Y/U/V), which tools/verify_decode4.ps1 -InterSearchG2 64 compares all
//      six decoded planes against.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    _dupenv_s(&v, &n, "P2_DUMP_GMR");
    const bool on = v != nullptr && n > 1;
    free(v);
    return on;
}

}  // namespace

TEST_CASE("P2-14b artifact E2: ROTZOOM GM 2-frame TU == artifact; oracle; recon == raw") {
    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r0Y(64, 64, 16), r0U(32, 32, 16), r0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    pipeline::InterGridDecision gd{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterGmRotFrame(
        tu.data(), (std::uint32_t)tu.size(), &r0Y, &r0U, &r0V, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);

    if (dumpRequested()) {
        writeFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_gm_rot.obu", tu.data(),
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
        writeFileBytes("src/l8_bitstream/tests/goldens/inter_search64_gm_rot_recon.raw", raw.data(), raw.size());
    }

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_gm_rot.obu", &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) ROTZOOM model + decision oracle.
    CHECK((int)gd.gmApplied == 1);
    CHECK(gd.gmWmtype == 2 /* ROTZOOM */);
    CHECK(gd.gmEstWmtype == 2);
    static const std::int32_t kAimGm[6] = {-221184, 228352, 65418, 6908, -6908, 65418};
    for (int k = 0; k < 6; ++k) {
        CHECK(gd.gmWmmat[k] == kAimGm[k]);
        CHECK(gd.gmEstWmmat[k] == kAimGm[k]);
    }
    CHECK(gd.gmCorrespondences == 64);
    CHECK(gd.gmRefSad == 91890);
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {15 /* GLOBALMV */, 15, 15, 15};
    static const std::int16_t kAimMvx[4] = {-15, -15, 12, 12};
    static const std::int16_t kAimMvy[4] = {15, -12, 15, -12};
    static const int kAimChosen[4] = {2, 2, 2, 2};
    static const std::uint32_t kAimNc[4] = {3, 3, 3, 3};
    static const std::uint64_t kAimFull[4] = {224202690ULL, 362496398ULL, 234494541ULL, 191234175ULL};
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
        // Candidate list: NEARESTMV, NEWMV, GLOBALMV; GLOBALMV's MV is the
        // shear-quad GLOBALMV MV and its warp prediction has by far the
        // lowest luma fast distortion (the shear gate is exercised).
        CHECK(ld.trace.cands[0].mode == 13);
        CHECK(ld.trace.cands[1].mode == 16);
        CHECK(ld.trace.cands[2].mode == 15);
        CHECK(ld.trace.cands[2].motionMode == 0);
        CHECK(ld.trace.cands[2].numProjRef == 0);
        CHECK(ld.trace.cands[2].lumaFastDist < ld.trace.cands[1].lumaFastDist);
        CHECK(ld.trace.cands[2].fastCost < ld.trace.cands[1].fastCost);
        CHECK(ld.trace.chosenCost == ld.trace.cands[2].fullCost);
        CHECK(ld.trace.chosenCost == kAimFull[li]);  // dtrace9 cases 17..20
    }
    // The shear-quad MVs are non-trivial and differ per leaf.
    CHECK(gd.leaves[0].trace.cands[2].mv[0] != gd.leaves[3].trace.cands[2].mv[0]);

    // (3) driver recon == committed raw (F0 Y/U/V then F1 Y/U/V, 4:2:0).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_gm_rot_recon.raw", &raw));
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
