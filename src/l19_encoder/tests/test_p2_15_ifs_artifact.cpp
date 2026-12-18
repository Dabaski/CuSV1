// P2-15a: artifact F1 - the interpolation-filter-search (IFS) two-frame
// stream.
//
// encodeSearchedInterIfsFrame composes:
//   frame 0 = CS4 S=32 keyframe (artifact-B fixture: luma ramp top half,
//             zero bottom half, chroma 2*(x+y+2) / 255-u top half, zero bottom);
//   frame 1 source = CS4 shifted down 4 luma / 2 chroma rows;
//   decision = searched 2x2 grid with enableIfs = 1: frame-header
//             interpolation_filter = SWITCHABLE (4), IFS_MDS0 in every
//             candidate prediction (l17 interpolation_filter_search), the
//             selected pack carried back onto the candidate and the
//             switchable rate charged in the fast cost. Chosen leaves:
//             TL NEWMV (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32),
//             BR NEWMV (-26,-32) drl 1; all four pick the EIGHTTAP_SMOOTH /
//             EIGHTTAP_SMOOTH broadcast pack (0x00010001 = 65537); the
//             candidate lists also exercise EIGHTTAP_REGULAR (0) and
//             MULTITAP_SHARP (0x00020002 = 131074);
//   header = v6 walk with motion-mode flags 0 (88-bit base), the switchable
//            interpolation_filter (byte 5 0x43 -> 0x6d in the 11-byte header
//            pinned by the l8 test) and the 7 identity GM bits;
//   prediction = the decided per-leaf filter pack through the l19 adapter
//                (encMakeInterPredictor for luma and 4:2:0 chroma), while the
//                emitted tile carries write_mb_interp_filter symbols per leaf
//                at the reference position (after motion-mode / compound).
//
// Three-way identity:
//  (1) driver TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_ifs.obu;
//  (2) decision oracle (modes/MVs/DRL/filters/chosen);
//  (3) driver recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_ifs_recon.raw
//      (12,288 B = frame 0 CS4 recon Y/U/V + frame 1 IFS-inter recon Y/U/V),
//      which tools/verify_decode4.ps1 -InterSearchF 64 compares all six
//      decoded planes against.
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
    if (n < 0) {
        fclose(fp);
        return false;
    }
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
    _dupenv_s(&v, &n, "P2_DUMP_IFS");
    const bool on = v != nullptr && n > 1;
    free(v);
    return on;
}

bool containsBytes(const std::vector<unsigned char>& hay, const unsigned char* needle, size_t n) {
    if (n == 0 || hay.size() < n) return false;
    for (size_t i = 0; i + n <= hay.size(); ++i)
        if (std::memcmp(&hay[i], needle, n) == 0) return true;
    return false;
}

}  // namespace

TEST_CASE("P2-15a artifact F1: IFS 2-frame TU == artifact; oracle; recon == raw") {
    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r0Y(64, 64, 16), r0U(32, 32, 16), r0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    pipeline::InterGridDecision gd{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterIfsFrame(
        tu.data(), (std::uint32_t)tu.size(), &r0Y, &r0U, &r0V, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);

    if (dumpRequested()) {
        writeFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_ifs.obu", tu.data(),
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
        writeFileBytes("src/l8_bitstream/tests/goldens/inter_search64_ifs_recon.raw", raw.data(), raw.size());
    }

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_ifs.obu", &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // The switchable V6 inter frame header (11 bytes: base 88 + 7 identity GM
    // bits; byte 5 0x43 -> 0x6d is the SWITCHABLE interpolation_filter,
    // is_motion_mode_switchable 0, allow_warped_motion 0, allow_high_precision
    // 1, tx_mode_select 1 - P4-3b carried TX state) from the l8 test pins
    // appears in the TU.
    static const unsigned char kHdr[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x6d,
                                           0x90, 0x00, 0x00, 0x0a, 0x00};
    CHECK(containsBytes(artifact, kHdr, sizeof(kHdr)));

    // (2) decision oracle: the CS4-shift 2x2 grid with IFS on. Chosen: TL
    // NEWMV (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV
    // (-26,-32) drl 1; all four filter packs 0x00010001 = 65537.
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, -18, -26};
    static const std::int16_t kAimMvy[4] = {-36, -36, -32, -32};
    static const int kAimChosen[4] = {1, 0, 1, 1};
    static const std::uint32_t kAimNc[4] = {2, 1, 2, 2};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK((int)ld.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK(ld.blk.drl_index == kAimDrl[li]);
        CHECK((int)ld.blk.block_mi.motion_mode == 0);
        CHECK((int)ld.blk.block_mi.ref_frame[0] == 1);
        CHECK((int)ld.blk.block_mi.ref_frame[1] == -1);
        CHECK((int)ld.trace.chosenIndex == kAimChosen[li]);
        CHECK(ld.trace.numCands == (int)kAimNc[li]);
        CHECK(ld.blk.block_mi.interp_filters == 65537u);
        CHECK(ld.trace.cands[ld.trace.chosenIndex].interpFilters == 65537);
    }
    // Candidate filter variety: TL fullpel NEARESTMV -> EIGHTTAP_REGULAR (0);
    // TR NEARESTMV -> SMOOTH; BL NEARESTMV over the flat region -> REGULAR,
    // NEWMV -> SMOOTH; BR NEARESTMV over the flat region with the noisy
    // boundary -> MULTITAP_SHARP (131074), NEWMV -> SMOOTH.
    CHECK(gd.leaves[0].trace.cands[0].interpFilters == 0);
    CHECK(gd.leaves[1].trace.cands[0].interpFilters == 65537);
    CHECK(gd.leaves[2].trace.cands[0].interpFilters == 0);
    CHECK(gd.leaves[2].trace.cands[1].interpFilters == 65537);
    CHECK(gd.leaves[3].trace.cands[0].interpFilters == 131074);
    CHECK(gd.leaves[3].trace.cands[1].interpFilters == 65537);

    // (3) driver recon == committed raw (F0 Y/U/V then F1 Y/U/V, 4:2:0).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_ifs_recon.raw", &raw));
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
