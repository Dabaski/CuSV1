// P4-4: multi-tile surface tests for the generic bitstream writer.
//   1. validateTileConfig: the reference get_tile_limits / setTileInfo
//      uniform-tile limits (4096-px tile width, 2304-SB tile area, 64x64
//      max tile grid, 128 tile count, power-of-two uniform layout), with
//      the out-of-surface 4096x4096 / 4096x2560 limits exercised directly.
//   2. expected_p4tile.txt replay: the independent spec-order tile walk
//      (tools/golden_gen/composition.c svtd_p4tile_drive) pins the frame
//      header tile_info bits (uniform flag, tile_cols/tile_rows unary,
//      tile id, tile_size_bytes_minus_1) and the OBU_FRAME tile-group layout
//      (1-byte tile group header for >1 tiles, LE tile_size-1 prefixes,
//      last tile unprefixed) across 1-byte and 2-byte prefix arms and the
//      255/256 size boundaries.
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "stream_writer.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

struct TileCell {
    const char* id;
    int w, h;
    int colsLog2, rowsLog2;
    int tileCount;
    int sizes[4];
};

// Mirrors tools/golden_gen/composition.c kP4TileCells.
static const TileCell kCells[] = {
    {"tiles_128x128_2x1_q100", 128, 128, 1, 0, 2, {4, 3, 0, 0}},
    {"tiles_128x128_2x1_big_q100", 128, 128, 1, 0, 2, {300, 3, 0, 0}},
    {"tiles_128x128_1x2_q100", 128, 128, 0, 1, 2, {4, 300, 0, 0}},
    {"tiles_192x128_2x1_q100", 192, 128, 1, 0, 2, {300, 6, 0, 0}},
    {"tiles_256x128_2x2_q100", 256, 128, 1, 1, 4, {300, 260, 400, 7}},
    {"tiles_256x128_2x2_small_q100", 256, 128, 1, 1, 4, {5, 6, 7, 8}},
    {"tiles_256x128_2x1_q100", 256, 128, 1, 0, 2, {256, 300, 0, 0}},
    {"tiles_256x128_2x1_edge255_q100", 256, 128, 1, 0, 2, {255, 300, 0, 0}},
};

std::vector<std::uint8_t> synthTile(int t, int n) {
    std::vector<std::uint8_t> b((std::size_t)n);
    for (int i = 0; i < n; ++i) b[(std::size_t)i] = (std::uint8_t)((t * 53 + i * 7 + 1) & 0xFF);
    return b;
}

std::vector<std::uint8_t> hexBytes(const std::string& s) {
    std::vector<std::uint8_t> b;
    std::istringstream ss(s);
    std::string h;
    while (ss >> h) b.push_back((std::uint8_t)std::strtoul(h.c_str(), nullptr, 16));
    return b;
}

bitstream::StreamConfig cellCfg(const TileCell& c, int colsLog2, int rowsLog2) {
    bitstream::StreamConfig sc{};
    sc.width = c.w;
    sc.height = c.h;
    sc.maxWidth = c.w;
    sc.maxHeight = c.h;
    sc.stillPicture = 1;
    sc.frameRate = 30.0;
    sc.tileColsLog2 = colsLog2;
    sc.tileRowsLog2 = rowsLog2;
    return sc;
}

}  // namespace

TEST_CASE("P4-4: validateTileConfig enumerates the reference uniform-tile limits") {
    struct Case {
        int w, h, cols, rows;
        bool ok;
    };
    // Surface <= 2304 SBs (the SPS max-dims area bound stays): the limit
    // exercised is the log2 tile count (max_log2_tile_cols/rows from
    // get_tile_limits:2450-2467) plus the power-of-two uniform layout
    // (setTileInfo:2537-2579 / calculateTileCols:2469-2509).
    static const Case cases[] = {
        // 128x128 = 2x2 SBs: 1/2 tile cols/rows valid; 4 cols/rows refused.
        {128, 128, 0, 0, true},  {128, 128, 1, 0, true},  {128, 128, 0, 1, true},
        {128, 128, 1, 1, true},  {128, 128, 2, 0, false}, {128, 128, 0, 2, false},
        {128, 128, 2, 1, false}, {128, 128, 1, 2, false}, {128, 128, -1, 0, false},
        {128, 128, 0, -1, false}, {128, 128, 7, 0, false},
        // 192x128 = 3x2 SBs: 2 cols = 128+64 px; 4 cols would need 3 tiles
        // (not the 2^2=4 the header would signal) -> refused.
        {192, 128, 0, 0, true},  {192, 128, 1, 0, true},  {192, 128, 0, 1, true},
        {192, 128, 1, 1, true},  {192, 128, 2, 0, false}, {192, 128, 2, 1, false},
        // 256x128 = 4x2 SBs: up to 4 cols, 2 rows; 8 tiles (2x1 logs=2,0)
        // and 8 tiles (4x2: logs 2,1) valid.
        {256, 128, 0, 0, true},  {256, 128, 1, 0, true},  {256, 128, 2, 0, true},
        {256, 128, 1, 1, true},  {256, 128, 2, 1, true},  {256, 128, 0, 2, false},
        {256, 128, 1, 2, false}, {256, 128, 2, 2, false},
        // 64x64 and 128x64: one SB row/col -> no tile split possible.
        {64, 64, 0, 0, true},    {64, 64, 1, 0, false},   {64, 64, 0, 1, false},
        {128, 64, 1, 0, true},   {128, 64, 0, 1, false},  {128, 64, 2, 0, false},
        // 1280x720 = 20x12 SBs: max col log2 = 4 (16 <= 20; 16 cols would
        // need 10 tiles), col log2 2 = 4 tiles of 5 SBs; row log2 2 = 4 rows
        // of 3 SBs; 3/8 col or row logs give a non-power-of-two tile count.
        {1280, 720, 0, 0, true}, {1280, 720, 1, 0, true}, {1280, 720, 2, 0, true},
        {1280, 720, 4, 0, false}, {1280, 720, 3, 0, false}, {1280, 720, 2, 2, true},
        {1280, 720, 0, 2, true}, {1280, 720, 0, 3, false}, {1280, 720, 3, 2, false},
        // 4096x2304 = 64x36 SBs: 64 cols = 1-SB tiles; 36 rows is not a
        // power of two (row log2 5 would signal 32 rows but uniform spacing
        // yields 18) -> refused; row log2 2 = 4 rows of 9 SBs valid.
        {4096, 2304, 0, 0, true}, {4096, 2304, 6, 0, true}, {4096, 2304, 0, 5, false},
        {4096, 2304, 0, 2, true}, {4096, 2304, 6, 0, true},
    };
    for (const Case& c : cases) {
        CAPTURE(c.w);
        CAPTURE(c.h);
        CAPTURE(c.cols);
        CAPTURE(c.rows);
        bitstream::StreamConfig sc{};
        sc.width = c.w;
        sc.height = c.h;
        sc.maxWidth = c.w;
        sc.maxHeight = c.h;
        sc.tileColsLog2 = c.cols;
        sc.tileRowsLog2 = c.rows;
        CHECK(bitstream::validateTileConfig(sc, c.cols, c.rows) == c.ok);
    }
    // The reference minimum-tile-count arm (min_log2_tiles from the 2304-SB
    // max tile area) is exercised directly at the out-of-surface 4096x4096
    // (64x64 SBs = 4096 SBs -> at least 2 tiles) and 4096x2560 (64x40 =
    // 2560 -> at least 2 tiles): one tile is refused, 2 tiles accepted.
    {
        bitstream::StreamConfig sc{};
        sc.width = 4096;
        sc.height = 4096;
        sc.maxWidth = 4096;
        sc.maxHeight = 4096;
        CHECK_FALSE(bitstream::validateTileConfig(sc, 0, 0));
        CHECK(bitstream::validateTileConfig(sc, 0, 1));
        CHECK(bitstream::validateTileConfig(sc, 1, 0));
        CHECK(bitstream::validateTileConfig(sc, 1, 1));
        sc.height = 2560;
        sc.maxHeight = 2560;
        CHECK_FALSE(bitstream::validateTileConfig(sc, 0, 0));
        CHECK(bitstream::validateTileConfig(sc, 0, 1));
        CHECK(bitstream::validateTileConfig(sc, 1, 0));
    }
}

TEST_CASE("P4-4: tile header + tile-group layout replay expected_p4tile.txt") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4tile.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4tile.txt missing: " << path);
    int rows = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string id;
        std::uint32_t n = 0;
        ss >> id >> n;
        const TileCell* cell = nullptr;
        for (const TileCell& c : kCells) {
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
        bitstream::StreamConfig sc = cellCfg(*cell, cell->colsLog2, cell->rowsLog2);
        bitstream::FrameConfig frame{};
        frame.frameType = 0;
        frame.baseQIdx = 100;
        std::vector<std::uint8_t> tiles[4];
        const std::uint8_t* tilePtrs[4] = {nullptr, nullptr, nullptr, nullptr};
        std::uint32_t tileSizes[4] = {0, 0, 0, 0};
        for (int t = 0; t < cell->tileCount; ++t) {
            tiles[t] = synthTile(t, cell->sizes[t]);
            tilePtrs[t] = tiles[t].data();
            tileSizes[t] = (std::uint32_t)tiles[t].size();
        }
        std::vector<std::uint8_t> got(n + 512, 0);
        const std::uint32_t gotN = bitstream::assembleFrameTilesTu(
            got.data(), sc, frame, tilePtrs, tileSizes, cell->tileCount);
        REQUIRE(gotN == n);
        for (std::uint32_t i = 0; i < n; ++i) CHECK((int)got[i] == (int)want[i]);
        ++rows;
    }
    CHECK(rows == 8);
}

TEST_CASE("P4-4: FrameConfig tile log2 override + assembler tile-count refusals") {
    // FrameConfig tileColsLog2/tileRowsLog2 override the StreamConfig values
    // (-1 = use StreamConfig): a 128x128 2-tile-column stream built with
    // sc.tileColsLog2=0 and fc.tileColsLog2=1 is byte-identical to the
    // StreamConfig-configured one.
    bitstream::StreamConfig sc{};
    sc.width = 128;
    sc.height = 128;
    sc.maxWidth = 128;
    sc.maxHeight = 128;
    sc.stillPicture = 1;
    sc.frameRate = 30.0;
    bitstream::FrameConfig fc{};
    fc.frameType = 0;
    fc.baseQIdx = 100;
    std::vector<std::uint8_t> t0 = synthTile(0, 4), t1 = synthTile(1, 3);
    const std::uint8_t* ptrs[2] = {t0.data(), t1.data()};
    std::uint32_t sizes[2] = {4, 3};

    std::vector<std::uint8_t> a(512, 0), b(512, 0);
    const std::uint32_t na = bitstream::assembleFrameTilesTu(a.data(), sc, fc, ptrs, sizes, 2);
    CHECK(na == 0);  // StreamConfig says 1 tile; 2 tiles passed -> refused
    bitstream::StreamConfig scT = sc;
    scT.tileColsLog2 = 1;
    const std::uint32_t nb = bitstream::assembleFrameTilesTu(b.data(), scT, fc, ptrs, sizes, 2);
    REQUIRE(nb > 0);
    std::vector<std::uint8_t> c(512, 0);
    fc.tileColsLog2 = 1;
    const std::uint32_t nc = bitstream::assembleFrameTilesTu(c.data(), sc, fc, ptrs, sizes, 2);
    REQUIRE(nc == nb);
    for (std::uint32_t i = 0; i < nb; ++i) CHECK((int)b[i] == (int)c[i]);

    // Wrong tile count / missing tile sizes: refused.
    CHECK(bitstream::assembleFrameTilesTu(c.data(), scT, bitstream::FrameConfig{}, ptrs, sizes,
                                          1) == 0);
    CHECK(bitstream::assembleFrameTilesTu(c.data(), scT, bitstream::FrameConfig{}, ptrs, sizes,
                                          3) == 0);
    CHECK(bitstream::assembleFrameTu(c.data(), scT, bitstream::FrameConfig{}, t0.data(), 4) == 0);
    // Header-only multi-tile write requires the tile size table.
    std::uint8_t hdr[64] = {0};
    CHECK(bitstream::writeFrameHeaderObu(hdr, scT, bitstream::FrameConfig{}, nullptr, 0) == 0);
    CHECK(bitstream::writeFrameHeaderObu(hdr, scT, bitstream::FrameConfig{}, sizes, 2) > 0);
}
