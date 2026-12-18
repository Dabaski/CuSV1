// P2-15b: artifact F2 - the inter-intra two-frame stream.
//
// encodeSearchedInterIiFrame composes:
//   frame 0 = CS4 S=32 keyframe (artifact-B fixture: luma ramp top half,
//             zero bottom half, chroma 2*(x+y+2) / 255-u top half, zero bottom);
//   frame 1 source = (CS4 shifted down 4 luma / 2 chroma rows + 128 + 1) >> 1
//             (the 50/50 blend with 128);
//   decision = searched 2x2 grid with enableInterintra = 1: SPS
//             enable_interintra_compound = 1, the l16 interIntraSearch driver
//             injects the inter-intra candidate for the top-left 32x32 leaf,
//             and every allowed 32x32 candidate pays the interintra_cdf
//             session-flag rate. Chosen: TL NEWMV mv (26,-4) with
//             is_interintra_used 1, interintra_mode DC (0), non-wedge;
//             TR NEWMV mv (36,-6) pred (26,-4); BL/BR NEARESTMV mv (26,-4);
//   header = v6 walk with motion-mode flags 0 (88-bit base), regular
//            interpolation filter, allow_high_precision 1, plus the SPS
//            enable_interintra_compound bit (payload ...9c 30 21);
//   emission = writeInterIntraBlock per leaf after the MV suffix (TL: flag 1 +
//            mode 0 + wedge flag 0; TR/BL/BR: session flag 0), while the l19
//            adapter combines the inter prediction with the top-left intra
//            predictor per component mask (DC 128 at the TL origin).
//
// Three-way identity:
//  (1) driver TU == committed
//      src/l8_bitstream/tests/goldens/structural_inter_search64_interintra.obu;
//  (2) decision oracle (modes/MVs/DRL/II fields/chosen);
//  (3) driver recon == committed
//      src/l8_bitstream/tests/goldens/inter_search64_interintra_recon.raw
//      (12,288 B = frame 0 CS4 recon Y/U/V + frame 1 II-inter recon Y/U/V),
//      which tools/verify_decode4.ps1 -InterSearchII 64 compares all six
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
    _dupenv_s(&v, &n, "P2_DUMP_II");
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

TEST_CASE("P2-15b artifact F2: inter-intra 2-frame TU == artifact; oracle; recon == raw") {
    std::vector<unsigned char> tu(1 << 16, 0);
    pixels::Plane r0Y(64, 64, 16), r0U(32, 32, 16), r0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    pipeline::InterGridDecision gd{};
    const std::uint32_t tuSize = l19_encoder::encodeSearchedInterIiFrame(
        tu.data(), (std::uint32_t)tu.size(), &r0Y, &r0U, &r0V, &rY, &rU, &rV, &gd);
    REQUIRE(tuSize > 0);

    if (dumpRequested()) {
        writeFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_interintra.obu",
                       tu.data(), tuSize);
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
        writeFileBytes("src/l8_bitstream/tests/goldens/inter_search64_interintra_recon.raw", raw.data(),
                       raw.size());
    }

    // (1) driver TU == committed artifact.
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_interintra.obu",
                          &artifact));
    REQUIRE(tuSize == (std::uint32_t)artifact.size());
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // The SPS enable_interintra_compound bit (multi SPS payload 9 bytes,
    // byte 6 0x98 -> 0x9c) and the 11-byte V6 inter frame header for a regular
    // interpolation filter + allow_high_precision_mv 1 + motion-mode flags 0
    // (the byte-5 0x43 base value) + tx_mode_select 1 (P4-3b carried TX state).
    static const unsigned char kSps[9] = {0x00, 0x00, 0x00, 0x02, 0xaf, 0xff, 0x9c, 0x30, 0x21};
    CHECK(containsBytes(artifact, kSps, sizeof(kSps)));
    static const unsigned char kHdr[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x43,
                                           0x64, 0x00, 0x00, 0x02, 0x80};
    CHECK(containsBytes(artifact, kHdr, sizeof(kHdr)));

    // (2) decision oracle: the blended-CS4 2x2 grid with inter-intra on. TL is
    // the inter-intra leaf: NEWMV (26,-4), predmv (0,0), drl 0,
    // is_interintra_used 1, interintra_mode 0 (DC), non-wedge, refs LAST/INTRA;
    // TR NEWMV (36,-6) pred (26,-4) drl 0; the full-RD driver chooses NEWMV
    // (16,-28) on BL (pred (26,-4), drl 0) and BR (pred (16,-28), drl 1).
    REQUIRE(gd.numLeaves == 4);
    static const int kAimMode[4] = {16 /* NEWMV */, 16, 16, 16};
    static const std::int16_t kAimMvx[4] = {26, 36, 16, 16};
    static const std::int16_t kAimMvy[4] = {-4, -6, -28, -28};
    static const std::int16_t kAimPredx[4] = {0, 26, 26, 16};
    static const std::int16_t kAimPredy[4] = {0, -4, -4, -28};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    static const int kAimChosen[4] = {3, 1, 1, 1};
    static const std::uint32_t kAimNc[4] = {4, 2, 2, 2};
    static const int kAimIi[4] = {1, 0, 0, 0};
    static const int kAimIim[4] = {0, 0, 0, 0};
    static const int kAimRef1[4] = {0 /*INTRA*/, -1, -1, -1};
    for (int li = 0; li < 4; ++li) {
        const pipeline::InterGridLeafDecision& ld = gd.leaves[li];
        CHECK((int)ld.blk.block_mi.mode == kAimMode[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][0] == (int)kAimMvx[li]);
        CHECK((int)(std::int16_t)ld.blk.block_mi.mv[0][1] == (int)kAimMvy[li]);
        CHECK((int)ld.blk.predmv[0].x == (int)kAimPredx[li]);
        CHECK((int)ld.blk.predmv[0].y == (int)kAimPredy[li]);
        CHECK((int)ld.blk.drl_index == kAimDrl[li]);
        CHECK((int)ld.blk.block_mi.motion_mode == 0);
        CHECK((int)ld.blk.block_mi.ref_frame[0] == 1);
        CHECK((int)ld.blk.block_mi.ref_frame[1] == kAimRef1[li]);
        CHECK((int)ld.blk.block_mi.is_interintra_used == kAimIi[li]);
        CHECK((int)ld.blk.block_mi.interintra_mode == kAimIim[li]);
        CHECK((int)ld.blk.block_mi.use_wedge_interintra == 0);
        CHECK((int)ld.blk.block_mi.interintra_wedge_index == 0);
        CHECK((int)ld.trace.chosenIndex == kAimChosen[li]);
        CHECK(ld.trace.numCands == (int)kAimNc[li]);
    }
    // The TL candidate list carries both II twins (NEARESTMV and NEWMV); the
    // other leaves carry no II candidates (II restricted to the top-left leaf).
    CHECK(gd.leaves[0].trace.cands[0].isInterintraUsed == 0);
    CHECK(gd.leaves[0].trace.cands[1].isInterintraUsed == 1);
    CHECK(gd.leaves[0].trace.cands[2].isInterintraUsed == 0);
    CHECK(gd.leaves[0].trace.cands[3].isInterintraUsed == 1);
    CHECK(gd.leaves[0].trace.cands[3].interintraMode == 0);
    for (int li = 1; li < 4; ++li)
        for (unsigned c = 0; c < gd.leaves[li].trace.numCands; ++c)
            CHECK(gd.leaves[li].trace.cands[c].isInterintraUsed == 0);

    // (3) driver recon == committed raw (F0 Y/U/V then F1 Y/U/V, 4:2:0).
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_interintra_recon.raw", &raw));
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
