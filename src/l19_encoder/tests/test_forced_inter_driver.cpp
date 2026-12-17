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
#include <cstring>
#include <string>

#include <pixels.h>
#include <forced_inter_driver.h>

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
