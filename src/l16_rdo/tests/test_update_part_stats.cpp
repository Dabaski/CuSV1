// P3-7c Slice 3: svt_aom_update_part_stats (md_rate_estimation.c:1043-1073, verbatim).
// The partition CDF update for one block: the partition context is computed
// from the above/left partition-context bytes (the neighbor array's top/left
// arrays, PU granularity), and only blocks >= 8x8 that sit fully in the image
// update the CDF.
// Independent oracle: the reference arithmetic transcribed from the pinned
// reference, over the same carriers.
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::BlockSize;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::PartitionContextNa;
using l16_rdo::PartitionType;

constexpr std::int32_t kCdfTop = 32768;  // CDF_PROB_TOP (cabac_context_model.h:38-40)

// Oracle update_cdf (cabac_context_model.h:76-106, verbatim transcription).
void oracleUpdateCdf(AomCdfProb* cdf, std::int32_t val, std::int32_t nsymbs) {
    const std::int32_t count = cdf[nsymbs];
    cdf[nsymbs] += (count < 32);
    const std::int32_t rate = 4 + (count >> 4) + (nsymbs > 3);
    std::int32_t i = 0;
    for (; i < val; ++i) cdf[i] += (kCdfTop - cdf[i]) >> rate;
    for (; i < nsymbs - 1; ++i) cdf[i] -= cdf[i] >> rate;
}

// Oracle partition_cdf_length (entropy_coding.c:922-930, verbatim; the port's
// landed partitionCdfLength is the reference, transcribed here against it).
std::int32_t oraclePartitionCdfLength(BlockSize bsize) {
    if (bsize <= l16_rdo::BLOCK_8X8) {
        return l16_rdo::PARTITION_TYPES;
    } else if (bsize == l16_rdo::BLOCK_128X128) {
        return l16_rdo::EXT_PARTITION_TYPES - 2;
    } else {
        return l16_rdo::EXT_PARTITION_TYPES;
    }
}

// mi_size_wide_log2[BLOCK_8X8] = 1 (common_utils.c:211, verbatim).
constexpr std::uint8_t kMiWideLog2Block8x8 = 1;

// Transcribed svt_aom_update_part_stats (md_rate_estimation.c:1043-1073, verbatim).
void oracleUpdatePartStats(FcSyntaxCdfs* fc, const PartitionContextNa& na,
                           BlockSize bsize, PartitionType partition,
                           int miRow, int miCol, int miRows, int miCols) {
    const int isPartitionRoot = bsize >= l16_rdo::BLOCK_8X8;
    if (miRow >= miRows || miCol >= miCols || !isPartitionRoot) {
        return;
    }
    const int hbs = l16_rdo::miSizeWide[bsize] >> 1;
    const int hasRows = (miRow + hbs) < miRows;
    const int hasCols = (miCol + hbs) < miCols;

    const std::uint8_t aboveByte = na.top[miCol];
    const std::uint8_t leftByte = na.left[miRow];

    const int aboveCtx = (aboveByte == 0xFF) ? 0 : (int)aboveByte;
    const int leftCtx = (leftByte == 0xFF) ? 0 : (int)leftByte;

    const int bsl = l16_rdo::miSizeWideLog2[bsize] - kMiWideLog2Block8x8;
    const int above = (aboveCtx >> bsl) & 1;
    const int left = (leftCtx >> bsl) & 1;

    const int ctx = (left * 2 + above) + bsl * 4;  // PARTITION_PLOFFSET = 4

    if (hasRows && hasCols) {
        oracleUpdateCdf(fc->partition_cdf[ctx], partition, oraclePartitionCdfLength(bsize));
    }
}

}  // namespace

TEST_CASE("P3-7c Slice 3 updatePartStats: 8x8 root, the full 4-cell (above/left x has_rows/has_cols) domain") {
    // 8x8: mi_size_wide = 2, hbs = 1; mi_rows/mi_cols = 3 (so has_rows/has_cols both fire/misfire).
    const int miRows = 3, miCols = 3;
    std::uint8_t topBytes[40] = {0xFF, 1, 2, 4, 0xFF, 3, 2, 1};
    std::uint8_t leftBytes[40] = {0xFF, 1, 3, 5, 0xFF, 2, 4, 0xFF};
    PartitionContextNa na{topBytes, leftBytes};
    for (int miRow = 0; miRow < miRows; ++miRow) {
        for (int miCol = 0; miCol < miCols; ++miCol) {
            FcSyntaxCdfs port{};
            FcSyntaxCdfs ref{};
            std::memset(&port, 0x66, sizeof(port));
            std::memset(&ref, 0x66, sizeof(ref));

            l16_rdo::updatePartStats(&port, na, l16_rdo::BLOCK_8X8,
                                     l16_rdo::PARTITION_HORZ_B, miRow, miCol,
                                     miRows, miCols);
            oracleUpdatePartStats(&ref, na, l16_rdo::BLOCK_8X8,
                                  l16_rdo::PARTITION_HORZ_B, miRow, miCol,
                                  miRows, miCols);

            CHECK(std::memcmp(&port.partition_cdf, &ref.partition_cdf,
                              sizeof(port.partition_cdf)) == 0);
        }
    }
}

TEST_CASE("P3-7c Slice 3 updatePartStats: bsize family over partition bytes") {
    // 8x8..128x128 (is_partition_root), both >= 8x8.
    for (int bs = 3; bs < l16_rdo::BLOCK_SIZES_ALL; ++bs) {
        const BlockSize bsize = (BlockSize)bs;
        // The reference asserts mi_size_wide_log2[bsize] ==
        // mi_size_high_log2[bsize] and bsl >= 0; the non-square sizes later
        // in the enum violate that and made bsl negative (partition_cdf[-n],
        // ASan stack-buffer-overflow at updateCdf, 2026-12-25). Only square
        // sizes 8x8..128x128 belong to this loop.
        if (l16_rdo::blockSizeWide[bsize] != l16_rdo::blockSizeHigh[bsize]) {
            continue;
        }
        const int miSize = l16_rdo::miSizeWide[bsize];
        const int hbs = miSize >> 1;
        const int miRows = hbs + 1;  // exactly one tile of hbs rows/cols
        const int miCols = hbs + 2;  // deliberately asymmetric to exercise has_rows vs has_cols
        std::uint8_t topBytes[40] = {0xFF, 1, 2, 4, 8};
        std::uint8_t leftBytes[40] = {0xFF, 1, 3, 5, 6};
        PartitionContextNa na{topBytes, leftBytes};
        for (int miRow = 0; miRow < miRows; ++miRow) {
            for (int miCol = 0; miCol < miCols; ++miCol) {
                FcSyntaxCdfs port{};
                FcSyntaxCdfs ref{};
                std::memset(&port, 0x66, sizeof(port));
                std::memset(&ref, 0x66, sizeof(ref));
                l16_rdo::updatePartStats(&port, na, bsize,
                                         (PartitionType)(l16_rdo::PARTITION_HORZ_4), miRow, miCol,
                                         miRows, miCols);
                oracleUpdatePartStats(&ref, na, bsize, (PartitionType)l16_rdo::PARTITION_HORZ_4,
                                     miRow, miCol, miRows, miCols);

                CHECK(std::memcmp(&port.partition_cdf, &ref.partition_cdf,
                                  sizeof(port.partition_cdf)) == 0);
            }
        }
    }
}

TEST_CASE("P3-7c Slice 3 updatePartStats: the early-return cells") {
    // (a) non-root bsize (< 8x8): skip.
    for (int bs = 0; bs < l16_rdo::BLOCK_8X8; ++bs) {
        const BlockSize bsize = (BlockSize)bs;
        std::uint8_t topBytes[2] = {0xFF, 1};
        std::uint8_t leftBytes[2] = {0xFF, 1};
        PartitionContextNa na{topBytes, leftBytes};
        FcSyntaxCdfs port{};
        FcSyntaxCdfs ref{};
        std::memset(&port, 0x66, sizeof(port));
        std::memset(&ref, 0x66, sizeof(ref));
        l16_rdo::updatePartStats(&port, na, bsize, l16_rdo::PARTITION_NONE, 0, 0, 4, 4);
        oracleUpdatePartStats(&ref, na, bsize, l16_rdo::PARTITION_NONE, 0, 0, 4, 4);
        CHECK(std::memcmp(&port.partition_cdf, &ref.partition_cdf, sizeof(port.partition_cdf)) == 0);
    }
    // (b) mi out of bounds: skip.
    std::uint8_t topBytes[2] = {0xFF, 1};
    std::uint8_t leftBytes[2] = {0xFF, 1};
    PartitionContextNa na{topBytes, leftBytes};
    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    l16_rdo::updatePartStats(&port, na, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ, 5, 0, 3, 3);
    oracleUpdatePartStats(&ref, na, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ, 5, 0, 3, 3);
    CHECK(std::memcmp(&port.partition_cdf, &ref.partition_cdf, sizeof(port.partition_cdf)) == 0);
    l16_rdo::updatePartStats(&port, na, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ, 0, 5, 3, 3);
    oracleUpdatePartStats(&ref, na, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ, 0, 5, 3, 3);
    CHECK(std::memcmp(&port.partition_cdf, &ref.partition_cdf, sizeof(port.partition_cdf)) == 0);
    // (c) has_rows/has_cols misses: no update (but the context still computed).
    // 8x8: hbs = 1; miRows = 2; miRow = 1: has_rows = (1+1) < 2 = false -> no update.
    std::uint8_t topBytes2[4] = {0x02, 0x02, 0x02, 0x02};  // plain byte 2
    std::uint8_t leftBytes2[4] = {0x01, 0x01, 0x01, 0x01};
    PartitionContextNa na2{topBytes2, leftBytes2};
    FcSyntaxCdfs port2{};
    FcSyntaxCdfs ref2{};
    std::memset(&port2, 0x66, sizeof(port2));
    std::memset(&ref2, 0x66, sizeof(ref2));
    l16_rdo::updatePartStats(&port2, na2, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ_B, 1, 0, 2, 4);
    oracleUpdatePartStats(&ref2, na2, l16_rdo::BLOCK_8X8, l16_rdo::PARTITION_HORZ_B, 1, 0, 2, 4);
    CHECK(std::memcmp(&port2.partition_cdf, &ref2.partition_cdf, sizeof(port2.partition_cdf)) == 0);
}
