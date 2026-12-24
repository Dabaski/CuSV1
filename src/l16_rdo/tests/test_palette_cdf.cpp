// RE6: get_palette_mode_ctx (entropy_coding.c:4236-:4245, verbatim) +
// update_palette_cdf (md_rate_estimation.c:724-:753, verbatim).
// Independent oracle: the reference arithmetic transcribed on issue-side
// constants, never shared with the port.
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::BlockSize;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::BLOCK_SIZES_ALL;

constexpr std::int32_t kCdfProbTop = 32768;  // cabac_context_model.h:38-40 (CDF_PROB_BITS 15)

// Transcribed update_cdf (cabac_context_model.h:76-:106): one update over a
// CDF row of nsymbs symbols + the 0 terminator.
void oracleUpdateCdf(AomCdfProb* cdf, std::int32_t val, std::int32_t nsymbs) {
    const std::int32_t count = cdf[nsymbs];
    cdf[nsymbs] += (count < 32);
    const std::int32_t rate = 4 + (count >> 4) + (nsymbs > 3);
    std::int32_t i = 0;
    for (; i < val; ++i) cdf[i] += (kCdfProbTop - cdf[i]) >> rate;
    for (; i < nsymbs - 1; ++i) cdf[i] -= cdf[i] >> rate;
}

// Transcribed is_chroma_reference (common_utils.h:315-320, verbatim).
bool oracleIsChromaReference(std::int32_t miRow, std::int32_t miCol, BlockSize bsize, std::int32_t ssX,
                             std::int32_t ssY) {
    const std::int32_t bw = l16_rdo::miSizeWide[bsize];
    const std::int32_t bh = l16_rdo::miSizeHigh[bsize];
    return ((miRow & 0x01) || !(bh & 0x01) || !ssY) && ((miCol & 0x01) || !(bw & 0x01) || !ssX);
}

// Transcribed get_palette_mode_ctx (entropy_coding.c:4236-:4245, verbatim).
std::int32_t oracleGetPaletteModeCtx(bool abovePresent, bool leftPresent) {
    std::int32_t ctx = 0;
    if (abovePresent) ctx += 1;
    if (leftPresent) ctx += 1;
    return ctx;
}

// Transcribed update_palette_cdf (md_rate_estimation.c:724-:753, verbatim).
void oracleUpdatePaletteCdf(FcSyntaxCdfs* fc, BlockSize bsize, int yMode, int uvMode,
                            int paletteSize0, int paletteSize1, bool abovePresent, bool leftPresent,
                            int miRow, int miCol) {
    const std::int32_t palette_bsize_ctx = l16_rdo::ebNumPelsLog2Lookup[bsize] -
                                           l16_rdo::ebNumPelsLog2Lookup[l16_rdo::BLOCK_8X8];
    if (yMode == l16_rdo::DC_PRED) {
        const int n = paletteSize0;
        const int palette_mode_ctx = oracleGetPaletteModeCtx(abovePresent, leftPresent);
        oracleUpdateCdf(fc->palette_y_mode_cdf[palette_bsize_ctx][palette_mode_ctx], n > 0, 2);
        if (n > 0) {
            oracleUpdateCdf(fc->palette_y_size_cdf[palette_bsize_ctx], n - 2, 7);  // PALETTE_MIN_SIZE 2, PALETTE_SIZES 7
        }
    }
    const int uv_dc_pred = (uvMode == l16_rdo::UV_DC_PRED) &&
                            oracleIsChromaReference(miRow, miCol, bsize, 1, 1) ? 1 : 0;
    if (uv_dc_pred) {
        const int n = paletteSize1;
        const int palette_uv_mode_ctx = (paletteSize0 > 0) ? 1 : 0;
        oracleUpdateCdf(fc->palette_uv_mode_cdf[palette_uv_mode_ctx], n > 0, 2);
        if (n > 0) {
            oracleUpdateCdf(fc->palette_uv_size_cdf[palette_bsize_ctx], n - 2, 7);
        }
    }
}

}  // namespace

TEST_CASE("RE6 getPaletteModeCtx: the four above/left cells") {
    CHECK(l16_rdo::getPaletteModeCtx(l16_rdo::PaletteModeCtx{false, false}) == 0);
    CHECK(l16_rdo::getPaletteModeCtx(l16_rdo::PaletteModeCtx{true, false}) == 1);
    CHECK(l16_rdo::getPaletteModeCtx(l16_rdo::PaletteModeCtx{false, true}) == 1);
    CHECK(l16_rdo::getPaletteModeCtx(l16_rdo::PaletteModeCtx{true, true}) == 2);
    for (int a = 0; a <= 1; ++a) {
        for (int b = 0; b <= 1; ++b) {
            const l16_rdo::PaletteModeCtx ctx{a != 0, b != 0};
            CHECK(l16_rdo::getPaletteModeCtx(ctx) == oracleGetPaletteModeCtx(a != 0, b != 0));
        }
    }
}

TEST_CASE("RE6 updatePaletteCdf: DC_PRED arm over palette sizes, vs the oracle") {
    static const l16_rdo::BlockSize kBsizes[] = {l16_rdo::BLOCK_8X8, l16_rdo::BLOCK_64X64};
    for (std::size_t b = 0; b < 2; ++b) {
        const BlockSize bsize = kBsizes[b];
        static const int kPalSizes[] = {0, 1, 2, 4, 8};
        for (std::size_t i = 0; i < 5; ++i) {
        const int paletteSize0 = kPalSizes[i];
            FcSyntaxCdfs port{};
            FcSyntaxCdfs ref{};
            // Seed deterministically: uniform rows + tag. The port and the
            // oracle start from the same bytes.
            std::memset(&port, 0x66, sizeof(port));
            std::memset(&ref, 0x66, sizeof(ref));
            l16_rdo::updatePaletteCdf(&port, bsize, l16_rdo::DC_PRED, l16_rdo::UV_V_PRED, paletteSize0, 0,
                                     l16_rdo::PaletteModeCtx{true, false}, 4, 4);
            oracleUpdatePaletteCdf(&ref, bsize, l16_rdo::DC_PRED, l16_rdo::UV_V_PRED, paletteSize0, 0,
                                  true, false, 4, 4);
            CHECK(std::memcmp(&port.palette_y_mode_cdf, &ref.palette_y_mode_cdf,
                              sizeof(port.palette_y_mode_cdf)) == 0);
            CHECK(std::memcmp(&port.palette_y_size_cdf, &ref.palette_y_size_cdf,
                              sizeof(port.palette_y_size_cdf)) == 0);
        }
    }
}

TEST_CASE("RE6 updatePaletteCdf: non-DC_PRED arm leaves the y palette CDFs untouched") {
    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    l16_rdo::updatePaletteCdf(&port, l16_rdo::BLOCK_64X64, l16_rdo::V_PRED, l16_rdo::UV_DC_PRED, 4, 2,
                             l16_rdo::PaletteModeCtx{true, false}, 0, 0);
    oracleUpdatePaletteCdf(&ref, l16_rdo::BLOCK_64X64, l16_rdo::V_PRED, l16_rdo::UV_DC_PRED, 4, 2,
                           true, false, 0, 0);
    CHECK(std::memcmp(&port.palette_y_mode_cdf, &ref.palette_y_mode_cdf,
                      sizeof(port.palette_y_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_y_size_cdf, &ref.palette_y_size_cdf,
                      sizeof(port.palette_y_size_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_uv_mode_cdf, &ref.palette_uv_mode_cdf,
                      sizeof(port.palette_uv_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_uv_size_cdf, &ref.palette_uv_size_cdf,
                      sizeof(port.palette_uv_size_cdf)) == 0);
}

TEST_CASE("RE6 updatePaletteCdf: uv_dc_pred arm over palette sizes, vs the oracle") {
    static const int kPalSizes[] = {0, 1, 2, 4, 8};
        for (std::size_t i = 0; i < 5; ++i) {
        const int paletteSize0 = kPalSizes[i];
        for (std::size_t j = 0; j < 5; ++j) {
        const int paletteSize1 = kPalSizes[j];
            FcSyntaxCdfs port{};
            FcSyntaxCdfs ref{};
            std::memset(&port, 0x66, sizeof(port));
            std::memset(&ref, 0x66, sizeof(ref));
            l16_rdo::updatePaletteCdf(&port, l16_rdo::BLOCK_64X64, l16_rdo::DC_PRED, l16_rdo::UV_DC_PRED,
                                     paletteSize0, paletteSize1, l16_rdo::PaletteModeCtx{true, false}, 0, 0);
            oracleUpdatePaletteCdf(&ref, l16_rdo::BLOCK_64X64, l16_rdo::DC_PRED, l16_rdo::UV_DC_PRED,
                                  paletteSize0, paletteSize1, true, false, 0, 0);
            CHECK(std::memcmp(&port.palette_y_mode_cdf, &ref.palette_y_mode_cdf,
                              sizeof(port.palette_y_mode_cdf)) == 0);
            CHECK(std::memcmp(&port.palette_y_size_cdf, &ref.palette_y_size_cdf,
                              sizeof(port.palette_y_size_cdf)) == 0);
            CHECK(std::memcmp(&port.palette_uv_mode_cdf, &ref.palette_uv_mode_cdf,
                              sizeof(port.palette_uv_mode_cdf)) == 0);
            CHECK(std::memcmp(&port.palette_uv_size_cdf, &ref.palette_uv_size_cdf,
                              sizeof(port.palette_uv_size_cdf)) == 0);
        }
    }
}
