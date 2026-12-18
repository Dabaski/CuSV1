// P2-13b: artifact D2 - the warped-motion 2x2 two-frame stream.
//
// encodeSearchedInterWarpedFrame composes:
//   frame 0 = CS4 S=32 keyframe walk (refreshed into slot 0);
//   frame 1 source = CS4 rotated 6 degrees about the frame centre and
//             bilinearly resampled (luma centre (32,32), chroma (16,16));
//   decision = searched 2x2 grid with enableWarped = 1: wm_level 1 controls,
//             svt_aom_init_wm_samples over the decoded-neighbour grid, the
//             real P2-8 wm refinement + warped_motion_parameters bridge;
//   oracle = TL NEWMV (-14,10) SIMPLE; TR NEWMV (-14,-12) WARPED npr 1;
//             BL NEARESTMV (-14,10) WARPED npr 2; BR NEWMV (-15,-21) OBMC
//             drl 1 npr 3;
//   header = v6: is_motion_mode_switchable 1, allow_warped_motion 1 (SPS
//             enable_warped_motion 1, 89-bit / 12-byte header),
//             allow_high_precision_mv 1.
//
// Three-way identity:
//  (1) the driver's TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_warped.obu;
//  (2) the driver's decision oracle + the warp candidate trace (the WARPED
//      leaves carry num_proj_ref 1/2 and the motion-mode rate; the BL WARPED
//      candidate beats its SIMPLE twin at the same MV);
//  (3) the driver's recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_warped_recon.raw
//      (6,144 B), which tools/verify_decode4.ps1 -InterSearchW 64 compares the
//      decoded frame-1 planes against.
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

// P4-3b re-baseline aid (P2_DUMP_GM precedent): dumps a file when the env var
// names a non-empty path.
void dumpIfEnv(const char* env, const void* data, size_t n) {
    char* v = nullptr;
    size_t vn = 0;
    _dupenv_s(&v, &vn, env);
    if (v != nullptr && vn > 1) {
        FILE* fp = nullptr;
        if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
            fwrite(data, 1, n, fp);
            fclose(fp);
        }
    }
    free(v);
}

}  // namespace

TEST_CASE("P2-13b artifact D2: warped 2-frame TU == artifact; oracle; recon == raw") {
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
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    pipeline::InterGridDecision gd{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterWarpedFrame(
        tu.data(), (std::uint32_t)tu.size(), srcY, srcU, srcV, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);
    dumpIfEnv("P2_DUMP_WARPED", tu.data(), tuSize);
    // P4-3b: also dump the driver recon raw here (before the artifact pin
    // aborts on a re-baseline run).
    std::vector<unsigned char> raw;
    raw.reserve(6144);
    for (int yy = 0; yy < 64; ++yy)
        for (int xx = 0; xx < 64; ++xx) raw.push_back(rY.at(xx, yy));
    for (int yy = 0; yy < 32; ++yy)
        for (int xx = 0; xx < 32; ++xx) raw.push_back(rU.at(xx, yy));
    for (int yy = 0; yy < 32; ++yy)
        for (int xx = 0; xx < 32; ++xx) raw.push_back(rV.at(xx, yy));
    dumpIfEnv("P2_DUMP_WARPED_RAW", raw.data(), raw.size());

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_warped.obu",
                          &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) decision oracle + warped candidate trace structure.
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {16, 16, 13, 16};
    static const int kAimMm[4] = {0, 2, 2, 1};
    static const std::int16_t kAimMvx[4] = {-14, -14, -14, -15};
    static const std::int16_t kAimMvy[4] = {10, -12, 10, -21};
    static const int kAimNpr[4] = {0, 1, 2, 3};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK((int)ld.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)ld.blk.block_mi.motion_mode == kAimMm[li]);
        CHECK((int)ld.blk.numProjRef == kAimNpr[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)ld.blk.drl_index == kAimDrl[li]);
        CHECK((int)ld.blk.overlappable_neighbors == (li == 0 ? 0 : (li == 3 ? 2 : 1)));
        // The warp candidate's recovered model is a non-identity AFFINE
        // (wmtype 3) with a real wmmat for the two WARPED leaves.
        if (kAimMm[li] == 2) {
            CHECK((int)ld.blk.wm[0].wmtype == 3);
            CHECK(ld.blk.wm[0].wmmat[2] > 0);
            CHECK(ld.trace.cands[0].motionMode == 0);
        }
        if (li == 1) {
            // TR: the NEWMV WARPED twin exists over the refined MV (npr 1)
            // and wins over the plain NEWMV.
            CHECK(ld.trace.numCands == 6);
            bool sawWarp = false;
            for (std::uint32_t ci = 0; ci < ld.trace.numCands; ++ci) {
                if (ld.trace.cands[ci].motionMode == 2 && ld.trace.cands[ci].mode == 16)
                    sawWarp = true;
            }
            CHECK(sawWarp);
            CHECK(ld.trace.cands[ld.trace.chosenIndex].motionMode == 2);
        }
        if (li == 2) {
            // BL: the NEARESTMV WARPED twin wins at the same MV; its fast
            // cost is strictly below the SIMPLE twin (warp prediction).
            CHECK(ld.trace.numCands == 6);
            CHECK(ld.trace.cands[0].motionMode == 0);
            CHECK(ld.trace.cands[1].motionMode == 2);
            CHECK(ld.trace.cands[1].fastCost < ld.trace.cands[0].fastCost);
            CHECK(ld.trace.chosenIndex == 1);
        }
    }

    // (3) driver recon == committed raw (raw built above).
    std::vector<unsigned char> want;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_warped_recon.raw", &want));
    REQUIRE(want.size() == 6144u);
    for (size_t i = 0; i < raw.size(); ++i) CHECK(raw[i] == want[i]);
}
