// P2-13a: artifact D - the OBMC 2x2 motion-mode two-frame stream.
//
// encodeSearchedInterObmcFrame composes:
//   frame 0 = CS4 S=32 keyframe walk (refreshed into slot 0);
//   frame 1 source = CS4 shifted by a two-zone vertical profile (rows 0..35
//             down 4, rows 36..63 down 8; chroma rows 0..17 / 18..31 down 2/4),
//             searched with enableObmc = 1 (obmc_mode 1 controls, real P2-8
//             OBMC refinement driver, precomputeObmcData, OBMC prediction) over
//             frame 0's border-extended recon;
//   decisions (oracle): TL NEWMV mv (0,-36); TR NEARESTMV mv (0,-36) SIMPLE;
//             BL NEWMV mv (64,-64) OBMC_CAUSAL; BR NEWMV mv (72,-64)
//             OBMC_CAUSAL drl 1;
//   header  = v6: is_motion_mode_switchable 1, allow_warped_motion 0 (SPS
//             enable_warped_motion 0), allow_high_precision_mv 1;
//   TU      = assembleTwoFrameTUv6 (TD + SPS(multi) + key OBU + TD + inter OBU).
//
// Three-way identity:
//  (1) the driver's TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_obmc.obu;
//  (2) the driver's decision oracle (modes, motion modes, MVs, DRL) and the
//      OBMC candidate trace (simple vs OBMC fast-cost split on the OBMC leaves);
//  (3) the driver's recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_obmc_recon.raw (6,144 B),
//      which tools/verify_decode4.ps1 -InterSearchO 64 compares the decoded
//      frame-1 planes against (frame 0 vs the ecs432 gate lines).
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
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

TEST_CASE("P2-13a artifact D: OBMC 2-frame TU == artifact; oracle; recon == raw") {
    // The CS4 fixture (same as artifacts A/B/C).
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
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterObmcFrame(
        tu.data(), (std::uint32_t)tu.size(), srcY, srcU, srcV, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);
    dumpIfEnv("P2_DUMP_OBMC", tu.data(), tuSize);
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
    dumpIfEnv("P2_DUMP_OBMC_RAW", raw.data(), raw.size());

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_obmc.obu",
                          &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) decision oracle + OBMC trace structure.
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {16, 13, 16, 16};
    static const int kAimMm[4] = {0, 0, 1, 1};
    static const std::int16_t kAimMvx[4] = {0, 0, 64, 72};
    static const std::int16_t kAimMvy[4] = {-36, -36, -64, -64};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    static const int kAimCands[4] = {2, 2, 4, 4};
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK((int)ld.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)ld.blk.block_mi.motion_mode == kAimMm[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)ld.blk.drl_index == kAimDrl[li]);
        CHECK((int)ld.blk.overlappable_neighbors == (li == 0 ? 0 : (li == 3 ? 2 : 1)));
        CHECK((int)ld.trace.numCands == kAimCands[li]);
        if (li >= 2) CHECK((int)ld.trace.chosenIndex == 3);
        // The two candidate classes of an OBMC leaf: simple (mm 0) and OBMC
        // (mm 1); the OBMC candidate wins on BL/BR with distinct motion-mode
        // rate (simple vs OBMC fast cost differ even at equal MV only when the
        // prediction differs; BL/BR were refined to a different MV).
        if (li >= 2) {
            CHECK(ld.trace.cands[2].motionMode == 0);
            CHECK(ld.trace.cands[3].motionMode == 1);
            CHECK(ld.trace.cands[3].fastCost < ld.trace.cands[2].fastCost);
        }
        if (li == 1) {
            // TR: OBMC candidate exists over the same MV; simple wins on rate.
            CHECK(ld.trace.chosenIndex == 0);
            CHECK(ld.trace.cands[1].motionMode == 1);
            CHECK(ld.trace.cands[0].fastCost < ld.trace.cands[1].fastCost);
        }
    }

    // (3) driver recon == committed raw (raw built above).
    std::vector<unsigned char> want;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_obmc_recon.raw", &want));
    REQUIRE(want.size() == 6144u);
    for (size_t i = 0; i < raw.size(); ++i) CHECK(raw[i] == want[i]);
}
