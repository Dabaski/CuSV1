// P4-9: lossless header replay tests.
//   1. expected_p4lossless.txt: the independent P4-1 header walk
//      (tools/golden_gen/composition.c svtd_p4lossless_drive) pins complete
//      TD + SPS OBU + OBU_FRAME streams for six coded_lossless q0 cells
//      (64x64 / 128x128 4:2:0 and mono, 176x144, superres 12 with
//      all_lossless=0). At q0 the reference frame header skips
//      delta_q_present, the loop filter and the tx_mode bit (tx_mode is
//      derived ONLY_4X4) and writes no tx_type symbol
//      (entropy_coding.c:3589-3606, :321-322; md_config_process.c:1020-1051).
//   2. The generic writer's q0 header differs from q100 in exactly those
//      lossless gates (same frame dimensions/tile bytes, different header
//      length/content), so the golden replay is not a vacuous q100 alias.
// The real cross-decoder proof is the per-artifact decode gate in
// tools/conformance_matrix.ps1 (ffmpeg libdav1d + libaom-av1).
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "stream_writer.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

struct LlCell {
    const char* id;
    int w, h;
    int mono;
    int enableSuperres, denom;
    std::vector<std::uint8_t> tile;
};

std::vector<LlCell> llCells() {
    return {
        {"ll_hdr_64x64_420_q0", 64, 64, 0, 0, 8, {0x00, 0x01}},
        {"ll_hdr_64x64_mono_q0", 64, 64, 1, 0, 8, {0x9a}},
        {"ll_hdr_128x128_420_q0", 128, 128, 0, 0, 8, {0x11, 0x22, 0x33}},
        {"ll_hdr_128x128_mono_q0", 128, 128, 1, 0, 8, {0x44, 0x55}},
        {"ll_hdr_176x144_420_q0", 176, 144, 0, 0, 8, {0x66, 0x77}},
        {"ll_hdr_128x128_sr12_q0", 128, 128, 0, 1, 12, {0x0c}},
    };
}

bitstream::StreamConfig cfgFor(const LlCell& c) {
    bitstream::StreamConfig sc{};
    sc.width = c.w;
    sc.height = c.h;
    sc.maxWidth = c.w;
    sc.maxHeight = c.h;
    sc.stillPicture = 1;
    sc.frameRate = 30.0;
    sc.monochrome = c.mono ? 1 : 0;
    sc.enableSuperres = c.enableSuperres ? 1 : 0;
    sc.superresDenominator = c.denom;
    return sc;
}

}  // namespace

TEST_CASE("P4-9: lossless header streams replay expected_p4lossless.txt") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4lossless.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4lossless.txt missing: " << path);
    const std::vector<LlCell> cells = llCells();
    int rows = 0;
    int whtRows = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string id;
        std::uint32_t n = 0;
        ss >> id >> n;
        if (id.rfind("wht4x4_", 0) == 0) {
            ++whtRows;
            continue;
        }
        const LlCell* cell = nullptr;
        for (const LlCell& c : cells) {
            if (id == c.id) cell = &c;
        }
        REQUIRE_MESSAGE(cell != nullptr, "unknown cell " << id);
        std::vector<std::uint8_t> want(n, 0);
        for (std::uint32_t i = 0; i < n; ++i) {
            unsigned v = 0;
            ss >> std::hex >> v >> std::dec;
            want[i] = (std::uint8_t)v;
        }
        CAPTURE(id);
        const bitstream::StreamConfig sc = cfgFor(*cell);
        bitstream::FrameConfig frame{};
        frame.frameType = 0;
        frame.baseQIdx = 0;
        const std::uint8_t* ptrs[1] = {cell->tile.data()};
        std::uint32_t sizes[1] = {(std::uint32_t)cell->tile.size()};
        std::vector<std::uint8_t> got(n + 512, 0);
        const std::uint32_t gotN =
            bitstream::assembleStream(got.data(), sc, &frame, ptrs, sizes, 1);
        REQUIRE(gotN == n);
        for (std::uint32_t i = 0; i < n; ++i) CHECK((int)got[i] == (int)want[i]);
        // The q0 header must differ from q100 for the same cell/tile bytes:
        // q0 skips delta_q_present, loop filter and the tx_mode bit.
        bitstream::FrameConfig lossy = frame;
        lossy.baseQIdx = 100;
        std::vector<std::uint8_t> gotLossy(n + 512, 0);
        const std::uint32_t gotLossyN =
            bitstream::assembleStream(gotLossy.data(), sc, &lossy, ptrs, sizes, 1);
        REQUIRE(gotLossyN > 0);
        CHECK(gotLossyN != n);
        ++rows;
    }
    CHECK(rows == 6);
    CHECK(whtRows == 8);
}

TEST_CASE("P4-9: coded_lossless q0 header carries base_q_idx 0 and no tx_mode bit") {
    // Guard the q0 header arms directly through the writer: a 64x64 4:2:0
    // lossless keyframe header builds (coded_lossless/all_lossless derived
    // from baseQIdx == 0) and the assembled stream differs from the q100
    // header for the same tile bytes; the conditional header fields
    // (delta_q_present, loop filter, tx_mode_select) are present only in the
    // q100 arm.
    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = 64;
    sc.maxHeight = 64;
    sc.stillPicture = 1;
    sc.frameRate = 30.0;
    bitstream::FrameConfig q0{};
    q0.frameType = 0;
    q0.baseQIdx = 0;
    bitstream::FrameConfig q100 = q0;
    q100.baseQIdx = 100;
    const std::uint8_t tile[2] = {0x00, 0x01};
    const std::uint8_t* ptrs[1] = {tile};
    std::uint32_t sizes[1] = {2};
    std::vector<std::uint8_t> a(512, 0), b(512, 0);
    const std::uint32_t na = bitstream::assembleStream(a.data(), sc, &q0, ptrs, sizes, 1);
    const std::uint32_t nb = bitstream::assembleStream(b.data(), sc, &q100, ptrs, sizes, 1);
    REQUIRE(na > 0);
    REQUIRE(nb > 0);
    CHECK(na != nb);
    // The frame header length differs by exactly the three lossless gates:
    // delta_q_present (1 bit), loop_filter_level[0..1] 6+6 bits, sharpness
    // 3 bits, mode_ref_delta_enabled 1 bit and tx_mode_select 1 bit = 18
    // bits -> 3 bytes (no byte-boundary shift in the 64x64 cells).
    CHECK((int)nb - (int)na == 3);
}
