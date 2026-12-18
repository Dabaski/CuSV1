// P4-10: 10-bit keyframe header replay. expected_p4hbd.txt (tools/golden_gen/
// composition.c svtd_p4hbd_drive, independent walk of write_sequence_header /
// write_color_config with high_bitdepth=1) pins the complete TD + SPS OBU +
// OBU_FRAME streams for 10-bit MAIN-profile 4:2:0 keyframes at 64x64 and
// 128x128. The generic l8 writer (StreamConfig.encoderBitDepth = 10) must
// reproduce both (high_bitdepth bit set, no twelve_bit bit under profile 0,
// same q100 frame header); 12-bit and non-MAIN HBD configs are refused.
#include <doctest.h>

#include <cstdint>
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

struct HbdCell {
    const char* id;
    int w, h;
    std::vector<std::uint8_t> tile;
};

std::vector<HbdCell> hbdCells() {
    return {
        {"hbd_hdr_64x64_420_q100", 64, 64, {0x00, 0x01}},
        {"hbd_hdr_128x128_420_q100", 128, 128, {0x11, 0x22, 0x33}},
    };
}

bitstream::StreamConfig hbdCfg(const HbdCell& c) {
    bitstream::StreamConfig sc{};
    sc.width = c.w;
    sc.height = c.h;
    sc.maxWidth = c.w;
    sc.maxHeight = c.h;
    sc.stillPicture = 1;
    sc.frameRate = 30.0;
    sc.encoderBitDepth = 10;
    sc.profile = 0;  // MAIN
    return sc;
}

}  // namespace

TEST_CASE("P4-10: 10-bit 4:2:0 keyframe headers replay expected_p4hbd.txt") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4hbd.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4hbd.txt missing: " << path);
    const std::vector<HbdCell> cells = hbdCells();
    int rows = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string id;
        std::uint32_t n = 0;
        ss >> id >> n;
        if (id.rfind("qtx", 0) == 0) continue;  // qtx rows belong to the l15 test
        const HbdCell* cell = nullptr;
        for (const HbdCell& c : cells) {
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
        const bitstream::StreamConfig sc = hbdCfg(*cell);
        bitstream::FrameConfig frame{};
        frame.frameType = 0;
        frame.baseQIdx = 100;
        const std::uint8_t* ptrs[1] = {cell->tile.data()};
        std::uint32_t sizes[1] = {(std::uint32_t)cell->tile.size()};
        std::vector<std::uint8_t> got(n + 512, 0);
        const std::uint32_t gotN =
            bitstream::assembleStream(got.data(), sc, &frame, ptrs, sizes, 1);
        REQUIRE(gotN == n);
        for (std::uint32_t i = 0; i < n; ++i) CHECK((int)got[i] == (int)want[i]);
        // The 10-bit SPS differs from the 8-bit SPS for the same geometry and
        // frame header (high_bitdepth bit): not a vacuous alias.
        bitstream::StreamConfig sc8 = sc;
        sc8.encoderBitDepth = 8;
        std::vector<std::uint8_t> got8(n + 512, 0);
        const std::uint32_t got8N =
            bitstream::assembleStream(got8.data(), sc8, &frame, ptrs, sizes, 1);
        REQUIRE(got8N > 0);
        // Same bit count (high_bitdepth replaces a 0 bit with 1 in the SPS);
        // the bytes must still differ, proving the 10-bit bit is live.
        int byteDiffs = 0;
        for (std::uint32_t i = 0; i < n && i < got8N; ++i) {
            if (got8[i] != got[i]) ++byteDiffs;
        }
        CHECK(byteDiffs > 0);
        ++rows;
    }
    CHECK(rows == 2);
}

TEST_CASE("P4-10: non-MAIN / 12-bit / mono 10-bit configs are refused by the stream validator") {
    bitstream::StreamConfig base{};
    base.width = 128;
    base.height = 128;
    base.maxWidth = 128;
    base.maxHeight = 128;
    base.stillPicture = 1;
    base.frameRate = 30.0;
    base.encoderBitDepth = 10;
    base.profile = 0;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = 100;
    const std::uint8_t tile[2] = {0x00, 0x01};
    const std::uint8_t* ptrs[1] = {tile};
    std::uint32_t sizes[1] = {2};
    std::vector<std::uint8_t> out(2048, 0);
    // Control: the supported 10-bit MAIN 4:2:0 config assembles.
    CHECK(bitstream::assembleStream(out.data(), base, &frame, ptrs, sizes, 1) > 0);
    {
        bitstream::StreamConfig sc = base;
        sc.encoderBitDepth = 12;  // 12-bit MAIN is not an AV1 profile cell
        CHECK_EQ(bitstream::assembleStream(out.data(), sc, &frame, ptrs, sizes, 1), 0u);
    }
    {
        bitstream::StreamConfig sc = base;
        sc.profile = 1;  // HIGH profile: 4:4:4 only; not wired
        CHECK_EQ(bitstream::assembleStream(out.data(), sc, &frame, ptrs, sizes, 1), 0u);
    }
    {
        bitstream::StreamConfig sc = base;
        sc.monochrome = 1;  // 10-bit mono is not in the P4-10a 4:2:0 cell
        CHECK_EQ(bitstream::assembleStream(out.data(), sc, &frame, ptrs, sizes, 1), 0u);
    }
}
