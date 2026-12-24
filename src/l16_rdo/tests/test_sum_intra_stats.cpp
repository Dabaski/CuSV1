// P3-7c Slice 2: sum_intra_stats (md_rate_estimation.c:755-:818, verbatim) -
// the intra stats/CDF update for one block: the y-mode cdf arm (intra-only
// kf row vs inter-mode-group row), the filter-intra gate, the y angle-delta arm,
// then (if chroma-reference) the uv_mode/angle-delta/cfl_*/palette arms.
// Independent oracle: the reference arithmetic transcribed from the pinned
// reference, over the same carriers.
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <cstdio>

#include "inter_ctx.h"
#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::BlockSize;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::InterBlockMi;
using l16_rdo::InterCtxXd;
using l16_rdo::IntraStatsBlk;
using l16_rdo::PaletteModeCtx;
using l16_rdo::PredictionMode;
using l16_rdo::UvPredictionMode;

constexpr std::int32_t kCdfTop = 32768;  // CDF_PROB_TOP (cabac_context_model.h:38-40)

// Oracle CFL helpers (definitions.h:1113-1135, verbatim).
inline int cfSignU(int js) { return ((js + 1) * 11) >> 5; }
inline int cfSignV(int js) { return (js + 1) - 3 * cfSignU(js); }
inline int cfContextU(int js) { return js + 1 - 3; }
inline int cfContextV(int js) { return cfSignV(js) * 3 + cfSignU(js) - 3; }
inline int cfIdxU(int idx) { return idx >> 4; }
inline int cfIdxV(int idx) { return idx & 15; }

// Oracle update_cdf (cabac_context_model.h:76-106, verbatim transcription).
void oracleUpdateCdf(AomCdfProb* cdf, std::int32_t val, std::int32_t nsymbs) {
    const std::int32_t count = cdf[nsymbs];
    cdf[nsymbs] += (count < 32);
    const std::int32_t rate = 4 + (count >> 4) + (nsymbs > 3);
    std::int32_t i = 0;
    for (; i < val; ++i) cdf[i] += (kCdfTop - cdf[i]) >> rate;
    for (; i < nsymbs - 1; ++i) cdf[i] -= cdf[i] >> rate;
}

// Oracle get_y_mode_cdf (entropy_coding.c:1004-1021 + md_rate_estimation.c:586-590, verbatim).
AomCdfProb* oracleGetYModeCdf(const InterCtxXd* xd, FcSyntaxCdfs* fc) {
    PredictionMode top = l16_rdo::DC_PRED;
    PredictionMode left = l16_rdo::DC_PRED;
    if (xd->leftAvailable) left = xd->mi[-1]->mode;
    if (xd->upAvailable) top = xd->mi[-xd->miStride]->mode;
    const std::uint8_t aboveCtx = l16_rdo::intraModeContext[(int)top];
    const std::uint8_t leftCtx = l16_rdo::intraModeContext[(int)left];
    return &fc->kf_y_cdf[aboveCtx][leftCtx][0];
}

// Oracle is_chroma_reference (common_utils.h:315-320, verbatim).
bool oracleIsChromaReference(std::int32_t miRow, std::int32_t miCol, BlockSize bsize,
                             std::int32_t ssX, std::int32_t ssY) {
    const std::int32_t bw = l16_rdo::miSizeWide[bsize];
    const std::int32_t bh = l16_rdo::miSizeHigh[bsize];
    return ((miRow & 0x01) || !(bh & 0x01) || !ssY) && ((miCol & 0x01) || !(bw & 0x01) || !ssX);
}

// Oracle filter_intra_allowed (mode_decision.c:115-120, verbatim).
bool oracleFilterIntraAllowed(std::int32_t enableFilterIntra, BlockSize bsize,
                              std::int32_t paletteSize, PredictionMode mode) {
    if (!enableFilterIntra) return false;
    return mode == l16_rdo::DC_PRED && paletteSize == 0 &&
           l16_rdo::blockSizeWide[bsize] <= 32 && l16_rdo::blockSizeHigh[bsize] <= 32;
}

// Oracle av1_is_directional_mode (intra_prediction.h:206-208, verbatim).
bool oracleIsDirectionalMode(PredictionMode mode) {
    return mode >= l16_rdo::V_PRED && mode <= l16_rdo::D67_PRED;
}

// Oracle av1_use_angle_delta (intra_prediction.h:214-216, verbatim).
bool oracleUseAngleDelta(BlockSize bsize) {
    return bsize >= l16_rdo::BLOCK_8X8;
}

// Oracle get_uv_mode (common_utils.h:130-133, verbatim).
std::int32_t oracleGetUvMode(UvPredictionMode uvMode) {
    return l16_rdo::gUv2y[(int)uvMode];
}

// Oracle svt_aom_allow_palette (entropy_coding.c:4218-4222, verbatim; the
// CONFIG_ENABLE_PALETTE guard threaded as the enable parameter).
bool oracleAllowPalette(std::int32_t enable, std::int32_t allowScreenContentTools, BlockSize bsize) {
    return enable && allowScreenContentTools && l16_rdo::blockSizeWide[bsize] <= 64 &&
           l16_rdo::blockSizeHigh[bsize] <= 64 && bsize >= l16_rdo::BLOCK_8X8;
}

// Oracle update_palette_cdf (md_rate_estimation.c:724-753, verbatim).
void oracleUpdatePaletteCdf(FcSyntaxCdfs* fc, BlockSize bsize, int yMode, int uvMode,
                            int paletteSize0, int paletteSize1, bool abovePresent, bool leftPresent,
                            int miRow, int miCol) {
    const std::int32_t palette_bsize_ctx = l16_rdo::ebNumPelsLog2Lookup[bsize] -
                                            l16_rdo::ebNumPelsLog2Lookup[l16_rdo::BLOCK_8X8];
    if (yMode == l16_rdo::DC_PRED) {
        const int n = paletteSize0;
        const int palette_mode_ctx = (abovePresent ? 1 : 0) + (leftPresent ? 1 : 0);
        oracleUpdateCdf(fc->palette_y_mode_cdf[palette_bsize_ctx][palette_mode_ctx], n > 0, 2);
        if (n > 0) {
            oracleUpdateCdf(fc->palette_y_size_cdf[palette_bsize_ctx], n - 2, 7);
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

// Transcribed sum_intra_stats (md_rate_estimation.c:755-818, verbatim).
void oracleSumIntraStats(const InterCtxXd* xd, FcSyntaxCdfs* fc, const IntraStatsBlk& blk,
                         std::int32_t intraOnly, int miRow, int miCol,
                         std::int32_t filterIntraLevel, std::int32_t allowScreenContentTools,
                         std::int32_t enablePalette, const PaletteModeCtx& paletteModeCtx) {
    const PredictionMode y_mode = blk.mode;
    const BlockSize bsize = blk.bsize;
    const int bwidth = l16_rdo::blockSizeWide[bsize];
    const int bheight = l16_rdo::blockSizeHigh[bsize];

    if (intraOnly) {
        oracleUpdateCdf(oracleGetYModeCdf(xd, fc), y_mode, 13);  // INTRA_MODES
    } else {
        oracleUpdateCdf(fc->y_mode_cdf[l16_rdo::ebSizeGroupLookup[bsize]], y_mode, 13);
    }

    if (blk.useIntrabc == 0 &&
        oracleFilterIntraAllowed(filterIntraLevel, bsize, blk.paletteSize[0], y_mode)) {
        const int use_filter_intra_mode = blk.filterIntraMode != 5;  // FILTER_INTRA_MODE_COUNT sentinel
        oracleUpdateCdf(fc->filter_intra_cdfs[bsize], use_filter_intra_mode, 2);
        if (use_filter_intra_mode) {
            oracleUpdateCdf(fc->filter_intra_mode_cdf, blk.filterIntraMode, 5);
        }
    }

    if (oracleIsDirectionalMode(y_mode) && oracleUseAngleDelta(bsize)) {
        oracleUpdateCdf(fc->angle_delta_cdf[y_mode - l16_rdo::V_PRED],
                        blk.angleDelta[0] + 3,  // MAX_ANGLE_DELTA
                        2 * 3 + 1);  // 2 * MAX_ANGLE_DELTA + 1
    }

    const bool chroma_ref = oracleIsChromaReference(miRow, miCol, bsize, 1, 1);
    if (!chroma_ref) {
        return;
    }

    const UvPredictionMode uv_mode = blk.uvMode;
    const int cfl_allowed = bwidth <= 32 && bheight <= 32;
    oracleUpdateCdf(fc->uv_mode_cdf[cfl_allowed][y_mode], uv_mode,
                    14 - !cfl_allowed);

    if (uv_mode == l16_rdo::UV_CFL_PRED) {
        const std::int8_t joint_sign = blk.cflAlphaSigns;
        const std::uint8_t idx = blk.cflAlphaIdx;
        oracleUpdateCdf(fc->cfl_sign_cdf, joint_sign, 8);  // CFL_JOINT_SIGNS
        if (cfSignU(joint_sign) != 0) {  // CFL_SIGN_U, CFL_SIGN_ZERO
            oracleUpdateCdf(fc->cfl_alpha_cdf[cfContextU(joint_sign)], cfIdxU(idx), 16);  // CFL_ALPHABET_SIZE
        }
        if (cfSignV(joint_sign) != 0) {
            oracleUpdateCdf(fc->cfl_alpha_cdf[cfContextV(joint_sign)], cfIdxV(idx), 16);
        }
    }

    if (oracleIsDirectionalMode((PredictionMode)oracleGetUvMode(uv_mode)) && oracleUseAngleDelta(bsize)) {
        oracleUpdateCdf(fc->angle_delta_cdf[uv_mode - l16_rdo::UV_V_PRED],
                        blk.angleDelta[1] + 3, 2 * 3 + 1);  // MAX_ANGLE_DELTA
    }

    if (oracleAllowPalette(enablePalette, allowScreenContentTools, bsize)) {
        oracleUpdatePaletteCdf(fc, bsize, y_mode, uv_mode, blk.paletteSize[0], blk.paletteSize[1],
                               paletteModeCtx.above_palette_present, paletteModeCtx.left_palette_present,
                               miRow, miCol);
    }
}

// Stack fixture: the xd's ptrs array points at 3 stack slots (left, current, above).
struct XdFixture {
    InterBlockMi above, left, current;
    const InterBlockMi* ptrs[3] = {&above, &left, &current};
    InterCtxXd xd{};
    XdFixture(PredictionMode top, PredictionMode leftMode, bool up, bool leftFlag) {
        above.mode = top;
        left.mode = leftMode;
        xd.mi = &ptrs[2];
        xd.miStride = 2;
        xd.upAvailable = up ? 1 : 0;
        xd.leftAvailable = leftFlag ? 1 : 0;
        xd.above_mbmi = up ? &above : nullptr;
        xd.left_mbmi = leftFlag ? &left : nullptr;
    }
};

void checkFamilies(const FcSyntaxCdfs& port, const FcSyntaxCdfs& ref) {
    CHECK(std::memcmp(&port.kf_y_cdf, &ref.kf_y_cdf, sizeof(port.kf_y_cdf)) == 0);
    CHECK(std::memcmp(&port.y_mode_cdf, &ref.y_mode_cdf, sizeof(port.y_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.filter_intra_cdfs, &ref.filter_intra_cdfs,
                      sizeof(port.filter_intra_cdfs)) == 0);
    CHECK(std::memcmp(&port.filter_intra_mode_cdf, &ref.filter_intra_mode_cdf,
                      sizeof(port.filter_intra_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.angle_delta_cdf, &ref.angle_delta_cdf,
                      sizeof(port.angle_delta_cdf)) == 0);
    CHECK(std::memcmp(&port.uv_mode_cdf, &ref.uv_mode_cdf, sizeof(port.uv_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.cfl_sign_cdf, &ref.cfl_sign_cdf, sizeof(port.cfl_sign_cdf)) == 0);
    CHECK(std::memcmp(&port.cfl_alpha_cdf, &ref.cfl_alpha_cdf, sizeof(port.cfl_alpha_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_y_mode_cdf, &ref.palette_y_mode_cdf,
                      sizeof(port.palette_y_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_y_size_cdf, &ref.palette_y_size_cdf,
                      sizeof(port.palette_y_size_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_uv_mode_cdf, &ref.palette_uv_mode_cdf,
                      sizeof(port.palette_uv_mode_cdf)) == 0);
    CHECK(std::memcmp(&port.palette_uv_size_cdf, &ref.palette_uv_size_cdf,
                      sizeof(port.palette_uv_size_cdf)) == 0);
}

}  // namespace

TEST_CASE("P3-7c Slice 2 sumIntraStats: intra-only kf-row path over the y-mode domain") {
    for (int yMode = 0; yMode < 13; ++yMode) {
        for (int upAvail = 0; upAvail <= 1; ++upAvail) {
            for (int leftAvail = 0; leftAvail <= 1; ++leftAvail) {
                XdFixture fix(l16_rdo::V_PRED, l16_rdo::D45_PRED, upAvail != 0, leftAvail != 0);

                IntraStatsBlk blk;
                std::memset(&blk, 0, sizeof(blk));
                blk.bsize = l16_rdo::BLOCK_8X8;
                blk.mode = (PredictionMode)yMode;
                blk.uvMode = l16_rdo::UV_DC_PRED;
                blk.filterIntraMode = 5;
                blk.useIntrabc = 0;
                blk.angleDelta[0] = 2;
                blk.angleDelta[1] = 1;
                blk.cflAlphaSigns = 0;
                blk.cflAlphaIdx = 0;
                blk.paletteSize[0] = 0;
                blk.paletteSize[1] = 0;

                PaletteModeCtx pctx{false, false};

                FcSyntaxCdfs port{};
                FcSyntaxCdfs ref{};
                std::memset(&port, 0x66, sizeof(port));
                std::memset(&ref, 0x66, sizeof(ref));

                l16_rdo::sumIntraStats(&fix.xd, &port, blk, 1 /* intraOnly */, 0, 0,
                                      0, 0, 0, pctx);
                oracleSumIntraStats(&fix.xd, &ref, blk, 1, 0, 0, 0, 0, 0, pctx);


                checkFamilies(port, ref);
            }
        }
    }
}

TEST_CASE("P3-7c Slice 2 sumIntraStats: inter path + filter-intra + angle-delta arms") {
    // 8x8 and 32x32 (the cfl-allowed boundary) x miRow/miCol.
    for (int bs = 0; bs < l16_rdo::BLOCK_SIZES_ALL; ++bs) {
        const BlockSize bsize = (BlockSize)bs;
        const int bwidth = l16_rdo::blockSizeWide[bsize];
        const int bheight = l16_rdo::blockSizeHigh[bsize];
        if (bwidth > 32 || bheight > 32) continue;  // FI only allowed <= 32x32
        for (int yMode = 1; yMode <= 8; ++yMode) {  // directional modes V..D67
            for (int miRow = 0; miRow < 2; ++miRow) {
                for (int miCol = 0; miCol < 2; ++miCol) {
                    XdFixture fix(l16_rdo::V_PRED, l16_rdo::D45_PRED, true, true);

                    IntraStatsBlk blk;
                    std::memset(&blk, 0, sizeof(blk));
                    blk.bsize = bsize;
                    blk.mode = (PredictionMode)yMode;
                    blk.uvMode = l16_rdo::UV_DC_PRED;
                    blk.filterIntraMode = 2;  // FILTER_H_PRED (fi allowed: DC_PRED requires DC mode!)
                    blk.useIntrabc = 0;
                    blk.angleDelta[0] = 1;
                    blk.angleDelta[1] = 2;
                    blk.cflAlphaSigns = 0;
                    blk.cflAlphaIdx = 0;
                    blk.paletteSize[0] = 0;  // FI requires palette_size == 0
                    blk.paletteSize[1] = 0;

                    PaletteModeCtx pctx{true, false};

                    FcSyntaxCdfs port{};
                    FcSyntaxCdfs ref{};
                    std::memset(&port, 0x66, sizeof(port));
                    std::memset(&ref, 0x66, sizeof(ref));

                    l16_rdo::sumIntraStats(&fix.xd, &port, blk, 0 /* intraOnly */, miRow, miCol,
                                          1 /* filterIntraLevel */, 1 /* allowScreenContentTools */,
                                          1 /* enablePalette */, pctx);
                    oracleSumIntraStats(&fix.xd, &ref, blk, 0, miRow, miCol, 1, 1, 1, pctx);

                    checkFamilies(port, ref);
                }
            }
        }
    }
}

TEST_CASE("P3-7c Slice 2 sumIntraStats: filter-intra fires only on DC_PRED (y_mode == DC_PRED)") {
    // The FI gate requires mode == DC_PRED (mode_decision.c:115-120).
    for (int miRow = 0; miRow < 2; ++miRow) {
        for (int miCol = 0; miCol < 2; ++miCol) {
            XdFixture fix(l16_rdo::V_PRED, l16_rdo::D45_PRED, true, true);

            for (int fiMode = 0; fiMode < 5; ++fiMode) {
                IntraStatsBlk blk;
                std::memset(&blk, 0, sizeof(blk));
                blk.bsize = l16_rdo::BLOCK_8X8;
                blk.mode = l16_rdo::DC_PRED;
                blk.uvMode = l16_rdo::UV_DC_PRED;
                blk.filterIntraMode = fiMode;
                blk.useIntrabc = 0;
                blk.angleDelta[0] = 0;
                blk.angleDelta[1] = 0;
                blk.cflAlphaSigns = 0;
                blk.cflAlphaIdx = 0;
                blk.paletteSize[0] = 0;  // FI requires palette_size == 0
                blk.paletteSize[1] = 0;

                PaletteModeCtx pctx{false, false};

                FcSyntaxCdfs port{};
                FcSyntaxCdfs ref{};
                std::memset(&port, 0x66, sizeof(port));
                std::memset(&ref, 0x66, sizeof(ref));

                l16_rdo::sumIntraStats(&fix.xd, &port, blk, 0, miRow, miCol,
                                      1 /* filterIntraLevel */, 0, 0, pctx);
                oracleSumIntraStats(&fix.xd, &ref, blk, 0, miRow, miCol, 1, 0, 0, pctx);

                CHECK(std::memcmp(&port.filter_intra_cdfs, &ref.filter_intra_cdfs,
                                  sizeof(port.filter_intra_cdfs)) == 0);
                CHECK(std::memcmp(&port.filter_intra_mode_cdf, &ref.filter_intra_mode_cdf,
                                  sizeof(port.filter_intra_mode_cdf)) == 0);
            }
        }
    }
}

TEST_CASE("P3-7c Slice 2 sumIntraStats: palette arm with DC_PRED + allows") {
    // palette fires on 8x8-64x64 with allowScreenContentTools + enable.
    for (int miRow = 0; miRow < 2; ++miRow) {
        for (int miCol = 0; miCol < 2; ++miCol) {
            XdFixture fix(l16_rdo::V_PRED, l16_rdo::D45_PRED, true, true);

            for (int pal0 = 0; pal0 <= 1; ++pal0) {
                for (int pal1 = 0; pal1 <= 1; ++pal1) {
                    IntraStatsBlk blk;
                    std::memset(&blk, 0, sizeof(blk));
                    blk.bsize = l16_rdo::BLOCK_64X64;
                    blk.mode = l16_rdo::DC_PRED;
                    blk.uvMode = l16_rdo::UV_DC_PRED;
                    blk.filterIntraMode = 5;
                    blk.useIntrabc = 0;
                    blk.angleDelta[0] = 0;
                    blk.angleDelta[1] = 0;
                    blk.cflAlphaSigns = 0;
                    blk.cflAlphaIdx = 0;
                    blk.paletteSize[0] = pal0 ? 4 : 0;
                    blk.paletteSize[1] = pal1 ? 2 : 0;

                    PaletteModeCtx pctx{true, false};

                    FcSyntaxCdfs port{};
                    FcSyntaxCdfs ref{};
                    std::memset(&port, 0x66, sizeof(port));
                    std::memset(&ref, 0x66, sizeof(ref));

                    l16_rdo::sumIntraStats(&fix.xd, &port, blk, 0 /* intraOnly */, miRow, miCol,
                                          0, 1 /* allowScreenContentTools */,
                                          1 /* enablePalette */, pctx);
                    oracleSumIntraStats(&fix.xd, &ref, blk, 0, miRow, miCol, 0, 1, 1, pctx);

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
    }
}

TEST_CASE("P3-7c Slice 2 sumIntraStats: CFL arm over the joint_sign x idx domain") {
    for (int jointSign = 0; jointSign < 8; ++jointSign) {
        for (int idx = 0; idx < 16; ++idx) {
            XdFixture fix(l16_rdo::V_PRED, l16_rdo::D45_PRED, true, true);

            IntraStatsBlk blk;
            std::memset(&blk, 0, sizeof(blk));
            blk.bsize = l16_rdo::BLOCK_8X8;
            blk.mode = l16_rdo::V_PRED;
            blk.uvMode = l16_rdo::UV_CFL_PRED;
            blk.filterIntraMode = 5;
            blk.useIntrabc = 0;
            blk.angleDelta[0] = 0;
            blk.angleDelta[1] = 0;
            blk.cflAlphaSigns = (std::int8_t)jointSign;
            blk.cflAlphaIdx = (std::uint8_t)idx;
            blk.paletteSize[0] = 0;
            blk.paletteSize[1] = 0;

            PaletteModeCtx pctx{false, false};

            FcSyntaxCdfs port{};
            FcSyntaxCdfs ref{};
            std::memset(&port, 0x66, sizeof(port));
            std::memset(&ref, 0x66, sizeof(ref));

            l16_rdo::sumIntraStats(&fix.xd, &port, blk, 0, 0, 0, 0, 0, 0, pctx);
            oracleSumIntraStats(&fix.xd, &ref, blk, 0, 0, 0, 0, 0, 0, pctx);

            CHECK(std::memcmp(&port.cfl_sign_cdf, &ref.cfl_sign_cdf, sizeof(port.cfl_sign_cdf)) == 0);
            CHECK(std::memcmp(&port.cfl_alpha_cdf, &ref.cfl_alpha_cdf, sizeof(port.cfl_alpha_cdf)) == 0);
        }
    }
}
