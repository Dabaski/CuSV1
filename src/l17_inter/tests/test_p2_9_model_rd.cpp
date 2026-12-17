// P2-9a: the l17 model_rd_for_sb + psy/full-dist chain and the switchable-rate
// / interp-needed predicates.
//
// 1. modelRdForSb: compiled-SVT G2 rows (tag mrd_sb, emitted by
//    tools/golden_gen/main_rdo.c Section 13 and committed in
//    tools/golden_gen/expected_rdo.txt). The reference body is the verbatim
//    extract enc_inter_prediction.c:1983-2045 over model_rd_from_sse :1960-1981,
//    svt_av1_model_rd_from_var_lapndz :1939-1958, model_rd_norm :1883-1937,
//    get_svt_psy_full_dist / svt_psy_distortion (ac_bias.c:150-162 / :22-99),
//    get_effective_ac_bias (ac_bias.c:197-211), svt_aom_satd_c
//    (common_dsp_rtcd.c:48-55), hadamard_4x4/8x8_c +
//    svt_spatial_full_distortion_kernel_c (C_DEFAULT/picture_operators_c.c)
//    and svt_full_distortion_kernel16_bits_c (Codec/pic_operators.c:100-123)
//    compiled into golden_rdo. 8-bit cells only (hbd rows are P4).
//
// Fixture discipline: the source/prediction buffers are closed-form
// deterministic (the same formulas in main_rdo.c and here); the echoed row
// scalars are the only inputs. The EXPECTED outputs travel only through the
// golden file.
//
// 2. The psy/full-dist primitives are separately checked against hand
//    transcriptions/direct formulas (the 8-bit psy chain is also pinned by the
//    mrd_sb rows, where psy-off vs psy-on rows differ in dist_sum).
//
// 3. getSwitchableRate (rd_cost.c:849-866) and isInterpNeededMd (rd_cost.h
//    :71-83) are checked against a test-side transcription of the reference's
//    own context walk (the P2-7a context tests' pattern).
#include <doctest.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "convolve.h"
#include "enc_prediction.h"

namespace {

struct Golden {
    std::vector<std::string> lines;
    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f.good()) return false;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::istringstream is(text);
        std::string line;
        while (std::getline(is, line)) {
            if (!line.empty()) lines.push_back(line);
        }
        return true;
    }
};

std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return std::strtoll(t[i].c_str(), nullptr, 10);
}

// Closed-form fixture shared with main_rdo.c Section 13. 96 rows; the plane
// stride is echoed per row.
constexpr int kMrdRows = 96;
constexpr int kMrdMaxStride = 96;

void mrdFillSrc(int c, int plane, int stride, std::vector<std::uint8_t>& buf) {
    buf.assign((std::size_t)kMrdRows * (std::size_t)stride, 0);
    for (int r = 0; r < kMrdRows; ++r) {
        for (int col = 0; col < stride; ++col) {
            buf[(std::size_t)r * stride + col] =
                (std::uint8_t)((r * 37 + col * 11 + plane * 53 + c * 7 + 3) & 255);
        }
    }
}

void mrdFillPred(int c, int zero, int plane, int stride, std::vector<std::uint8_t>& buf) {
    buf.assign((std::size_t)kMrdRows * (std::size_t)stride, 0);
    for (int r = 0; r < kMrdRows; ++r) {
        for (int col = 0; col < stride; ++col) {
            const std::uint8_t s = (std::uint8_t)((r * 37 + col * 11 + plane * 53 + c * 7 + 3) & 255);
            const std::uint8_t p =
                zero ? s : (std::uint8_t)((s + ((r * 5 + col * 13 + plane * 29 + c * 17) % 23) - 11) & 255);
            buf[(std::size_t)r * stride + col] = p;
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// P2-9a: model_rd_for_sb golden rows (G2 Section 13)
// ---------------------------------------------------------------------------
TEST_CASE("golden mrd_sb: model_rd_for_sb matches compiled SVT C") {
    Golden g;
    REQUIRE(g.load(REPO_ROOT "/tools/golden_gen/expected_rdo.txt"));
    int rows = 0;
    for (const std::string& line : g.lines) {
        std::istringstream is(line);
        std::vector<std::string> tok;
        std::string s;
        while (is >> s) tok.push_back(s);
        if (tok.empty() || tok[0] != "mrd_sb") continue;
        ++rows;
        REQUIRE(tok.size() == 28);
        const int c = (int)tokI(tok, 1);
        const int bsize = (int)tokI(tok, 2);
        const int bsizeUv = (int)tokI(tok, 3);
        const int bw = (int)tokI(tok, 4);
        const int bh = (int)tokI(tok, 5);
        const int bwUv = (int)tokI(tok, 6);
        const int bhUv = (int)tokI(tok, 7);
        const int orgX = (int)tokI(tok, 8);
        const int orgY = (int)tokI(tok, 9);
        const int planeFrom = (int)tokI(tok, 10);
        const int planeTo = (int)tokI(tok, 11);
        const int ssX = (int)tokI(tok, 12);
        const int ssY = (int)tokI(tok, 13);
        const int acBiasMilli = (int)tokI(tok, 14);
        const int isISlice = (int)tokI(tok, 15);
        const int temporalLayer = (int)tokI(tok, 16);
        const int baseQIdx = (int)tokI(tok, 17);
        const int quantizer = (int)tokI(tok, 18);
        const int stride[3] = {(int)tokI(tok, 19), (int)tokI(tok, 20), (int)tokI(tok, 21)};
        const int predStride[3] = {(int)tokI(tok, 22), (int)tokI(tok, 23), (int)tokI(tok, 24)};
        const int zero = (int)tokI(tok, 25);

        std::vector<std::uint8_t> src[3], pred[3];
        for (int p = 0; p < 3; ++p) {
            mrdFillSrc(c, p, stride[p], src[p]);
            mrdFillPred(c, zero, p, predStride[p], pred[p]);
        }

        inter::ModelRdSbCtx fx{};
        for (int p = 0; p < 3; ++p) {
            fx.inputBuf[p] = src[p].data();
            fx.inputStride[p] = (std::uint32_t)stride[p];
            fx.predBuf[p] = pred[p].data();
            fx.predStride[p] = (std::uint32_t)predStride[p];
        }
        fx.blkOrgX = orgX;
        fx.blkOrgY = orgY;
        fx.bwidth = (std::uint32_t)bw;
        fx.bheight = (std::uint32_t)bh;
        fx.bwidthUv = (std::uint32_t)bwUv;
        fx.bheightUv = (std::uint32_t)bhUv;
        fx.bsize = bsize;
        fx.bsizeUv = bsizeUv;
        fx.ssX = (std::uint32_t)ssX;
        fx.ssY = (std::uint32_t)ssY;
        fx.acBias = (double)acBiasMilli / 1000.0;
        fx.isISlice = (std::uint8_t)isISlice;
        fx.temporalLayerIndex = (std::uint8_t)temporalLayer;
        std::int16_t deq[2][8] = {};
        REQUIRE(baseQIdx >= 0);
        REQUIRE(baseQIdx < 2);
        deq[baseQIdx][1] = (std::int16_t)quantizer;
        fx.yDequantQtx = deq;
        fx.baseQIdx = (std::uint8_t)baseQIdx;
        fx.bitDepth = 8;

        std::int32_t rateSum = -1;
        std::int64_t distSum = -1;
        inter::modelRdForSb(fx, planeFrom, planeTo, &rateSum, &distSum);

        const std::int64_t got[2] = {(std::int64_t)rateSum, distSum};
        const std::int64_t want[2] = {tokI(tok, 26), tokI(tok, 27)};
        if (got[0] != want[0] || got[1] != want[1]) {
            std::ostringstream os;
            os << "mrd_sb case " << c << ": got rate " << got[0] << " dist " << got[1] << " want rate " << want[0]
               << " dist " << want[1];
            CHECK_MESSAGE(false, os.str());
        } else {
            CHECK_MESSAGE(true, "mrd_sb");
        }
    }
    REQUIRE(rows == 18);
}

// ---------------------------------------------------------------------------
// P2-9a: the psy / full-distortion chain primitives.
// ---------------------------------------------------------------------------
TEST_CASE("psy chain: getEffectiveAcBias pins the layer/intra scale factors") {
    CHECK(inter::getEffectiveAcBias(2.0, false, 0) == 2.0 * 0.6);
    CHECK(inter::getEffectiveAcBias(2.0, false, 1) == 2.0 * 0.8);
    CHECK(inter::getEffectiveAcBias(2.0, false, 2) == 2.0 * 0.9);
    CHECK(inter::getEffectiveAcBias(2.0, false, 3) == 2.0);
    CHECK(inter::getEffectiveAcBias(2.0, false, 7) == 2.0);
    CHECK(inter::getEffectiveAcBias(2.0, true, 0) == 2.0 * 0.3);
    CHECK(inter::getEffectiveAcBias(2.0, true, 3) == 2.0 * 0.3);
    CHECK(inter::getEffectiveAcBias(0.0, false, 0) == 0.0);
}

TEST_CASE("psy chain: full-distortion kernels match the direct SSE sums") {
    // 8-bit spatial full distortion over an offset block with padded strides.
    std::uint8_t in8[8 * 12], re8[8 * 12];
    for (int i = 0; i < 8 * 12; ++i) {
        in8[i] = (std::uint8_t)((i * 29 + 5) & 255);
        re8[i] = (std::uint8_t)((i * 13 + 7) & 255);
    }
    const int inOff = 2 * 12 + 3;
    const int reOff = 1 * 12 + 1;
    std::uint64_t want8 = 0;
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 6; ++c) {
            const std::int64_t d = (std::int64_t)in8[inOff + r * 12 + c] - (std::int64_t)re8[reOff + r * 12 + c];
            want8 += (std::uint64_t)(d * d);
        }
    CHECK(inter::spatialFullDistortionKernel(in8, (std::uint32_t)inOff, 12, re8, reOff, 12, 6, 5) == want8);

    // 16-bit full distortion (Codec/pic_operators.c:100-123): the buffers are
    // uint8 bases read as uint16 with the offset/stride in 16-bit samples.
    std::uint16_t in16[8 * 10], re16[8 * 10];
    for (int i = 0; i < 8 * 10; ++i) {
        in16[i] = (std::uint16_t)((i * 173 + 11) & 1023);
        re16[i] = (std::uint16_t)((i * 97 + 3) & 1023);
    }
    const int in16Off = 1 * 10 + 2;
    const int re16Off = 2 * 10 + 1;
    std::uint64_t want16 = 0;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 5; ++c) {
            const std::int64_t d = (std::int64_t)in16[in16Off + r * 10 + c] - (std::int64_t)re16[re16Off + r * 10 + c];
            want16 += (std::uint64_t)(d * d);
        }
    CHECK(inter::fullDistortionKernel16Bits((const std::uint8_t*)in16, (std::uint32_t)in16Off, 10,
                                            (const std::uint8_t*)re16, re16Off, 10, 5, 4) == want16);
}

TEST_CASE("psy chain: getSvtPsyFullDist is the 8-bit energy gap scaled by ac_bias; hbd returns 0") {
    std::uint8_t in8[16 * 16], re8[16 * 16];
    for (int i = 0; i < 16 * 16; ++i) {
        in8[i] = (std::uint8_t)((i * 31 + 9) & 255);
        re8[i] = (std::uint8_t)((i * 17 + 1) & 255);
    }
    const std::uint64_t gap = inter::psyDistortion(in8, 16, re8, 16, 16, 16);
    CHECK(gap > 0);
    CHECK(inter::getSvtPsyFullDist(in8, 0, 16, re8, 0, 16, 16, 16, 0, 0.0) == 0);
    CHECK(inter::getSvtPsyFullDist(in8, 0, 16, re8, 0, 16, 16, 16, 0, 1.0) == gap);
    CHECK(inter::getSvtPsyFullDist(in8, 0, 16, re8, 0, 16, 16, 16, 0, 2.0) == gap * 2);
    // hbd branch: pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -> 0 (named deviation).
    CHECK(inter::getSvtPsyFullDist(in8, 0, 16, re8, 0, 16, 16, 16, 1, 2.0) == 0);
}

// ---------------------------------------------------------------------------
// P2-9a: getSwitchableRate (rd_cost.c:849-866) over the ObmcXd neighbor grid.
// Test-side transcription of svt_aom_get_ref_filter_type (:1522-1527) and
// svt_aom_get_pred_context_switchable_interp (:1530-1573).
// ---------------------------------------------------------------------------
namespace {

constexpr int kSwitchableFilters = 3;
constexpr int kInterFilterCompOffset = 4;
constexpr int kInterFilterDirOffset = 8;

int extractFilterOracle(std::uint32_t filters, int dir) {
    return (int)((filters >> (dir ? 16 : 0)) & 0xffff);
}

int refFilterTypeOracle(const inter::ObmcNbMi& nb, int dir, int refFrame) {
    return (nb.refFrame0 == refFrame || nb.refFrame1 == refFrame) ? extractFilterOracle(nb.interpFilters, dir)
                                                                  : kSwitchableFilters;
}

int switchableCtxOracle(int rf0, int rf1, const inter::ObmcXd& xd, int dir) {
    const int ctxOffset = (rf1 > 0) ? kInterFilterCompOffset : 0;
    int filterTypeCtx = ctxOffset + dir * kInterFilterDirOffset;
    int leftType = kSwitchableFilters;
    int aboveType = kSwitchableFilters;
    if (xd.leftAvailable) leftType = refFilterTypeOracle(xd.mi[-1], dir, rf0);
    if (xd.upAvailable) aboveType = refFilterTypeOracle(xd.mi[-xd.miStride], dir, rf0);
    if (leftType == aboveType) {
        filterTypeCtx += leftType;
    } else if (leftType == kSwitchableFilters) {
        filterTypeCtx += aboveType;
    } else if (aboveType == kSwitchableFilters) {
        filterTypeCtx += leftType;
    } else {
        filterTypeCtx += kSwitchableFilters;
    }
    return filterTypeCtx;
}

std::int32_t swRateOracle(const inter::BlockMiCarrier& bm, const inter::ObmcXd& xd, int interpolationFilter,
                          const std::int32_t (*rate)[3], bool enableDualFilter) {
    if (interpolationFilter != (int)convolve::InterpFilter::SWITCHABLE) return 0;
    std::int32_t cost = 0;
    const int maxDir = enableDualFilter ? 2 : 1;
    for (int dir = 0; dir < maxDir; ++dir) {
        const int predCtx = switchableCtxOracle(bm.refFrame[0], bm.refFrame[1], xd, dir);
        cost += rate[predCtx][extractFilterOracle(bm.interpFilters, dir)];
    }
    return cost;
}

}  // namespace

TEST_CASE("getSwitchableRate: dual-filter, ref matching and the non-switchable early-out") {
    std::int32_t rate[16][3];
    for (int p = 0; p < 16; ++p)
        for (int f = 0; f < 3; ++f) rate[p][f] = 100 * p + 7 * f + 3;

    std::vector<inter::ObmcNbMi> grid(16);
    for (auto& m : grid) m = inter::ObmcNbMi{};
    // current at row 1, col 1 in a 4-wide grid: left = grid[4], above = grid[1]
    inter::ObmcXd xd{};
    xd.mi = &grid[5];
    xd.miStride = 4;
    xd.upAvailable = 1;
    xd.leftAvailable = 1;

    // left: same ref (LAST) with regular/smooth; above: other ref with sharp.
    grid[4].refFrame0 = 1;
    grid[4].refFrame1 = 0;
    grid[4].interpFilters = convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                        convolve::InterpFilter::EIGHTTAP_SMOOTH);
    grid[1].refFrame0 = 2;
    grid[1].refFrame1 = 0;
    grid[1].interpFilters = convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                        convolve::InterpFilter::MULTITAP_SHARP);

    inter::InterPdCtxCarrier ctx{};
    ctx.xd = &xd;
    ctx.interpolationFilter = (int)convolve::InterpFilter::SWITCHABLE;
    ctx.switchableInterpFacBits = rate;

    inter::BlockMiCarrier bm{};
    bm.refFrame[0] = 1;
    bm.refFrame[1] = 0;
    bm.interpFilters = convolve::makeInterpFilters(convolve::InterpFilter::MULTITAP_SHARP,
                                                   convolve::InterpFilter::EIGHTTAP_SMOOTH);
    for (int dual = 0; dual <= 1; ++dual) {
        const std::int32_t want = swRateOracle(bm, xd, ctx.interpolationFilter, rate, dual != 0);
        CHECK(inter::getSwitchableRate(bm, ctx, dual != 0) == want);
    }

    // Compound current block: ref_frame[1] > 0 shifts the context by 4.
    bm.refFrame[1] = 5;
    for (int dual = 0; dual <= 1; ++dual) {
        const std::int32_t want = swRateOracle(bm, xd, ctx.interpolationFilter, rate, dual != 0);
        CHECK(inter::getSwitchableRate(bm, ctx, dual != 0) == want);
    }

    // Neighbor with no matching ref: sentinel 3 is selected on the other edge.
    grid[4].refFrame0 = 6;
    grid[4].refFrame1 = 0;
    for (int dual = 0; dual <= 1; ++dual) {
        const std::int32_t want = swRateOracle(bm, xd, ctx.interpolationFilter, rate, dual != 0);
        CHECK(inter::getSwitchableRate(bm, ctx, dual != 0) == want);
    }

    // Both edges unavailable -> left=above=sentinel -> context 3 base.
    xd.upAvailable = 0;
    xd.leftAvailable = 0;
    for (int dual = 0; dual <= 1; ++dual) {
        const std::int32_t want = swRateOracle(bm, xd, ctx.interpolationFilter, rate, dual != 0);
        CHECK(inter::getSwitchableRate(bm, ctx, dual != 0) == want);
    }

    // Non-SWITCHABLE frame filter -> 0.
    ctx.interpolationFilter = (int)convolve::InterpFilter::EIGHTTAP_REGULAR;
    CHECK(inter::getSwitchableRate(bm, ctx, true) == 0);
    ctx.interpolationFilter = (int)convolve::InterpFilter::SWITCHABLE;

    // Unavailable left / above single-edge cases.
    xd.upAvailable = 1;
    CHECK(inter::getSwitchableRate(bm, ctx, false) == swRateOracle(bm, xd, ctx.interpolationFilter, rate, false));
    xd.upAvailable = 0;
    xd.leftAvailable = 1;
    CHECK(inter::getSwitchableRate(bm, ctx, false) == swRateOracle(bm, xd, ctx.interpolationFilter, rate, false));
}

// ---------------------------------------------------------------------------
// P2-9a: isInterpNeededMd (rd_cost.h:71-83) + isNontransGlobalMotion
// (entropy_coding.c:1575-1596).
// ---------------------------------------------------------------------------
TEST_CASE("isInterpNeededMd: warped/global-motion gates and the block-size floor") {
    std::int32_t gm[8] = {0};
    gm[1] = 2;  // ROTZOOM
    gm[2] = 1;  // TRANSLATION
    gm[5] = 3;  // AFFINE

    inter::BlockMiCarrier bm{};
    bm.refFrame[0] = 1;
    bm.refFrame[1] = 0;
    bm.mode = 13;       // NEARESTMV
    bm.motionMode = 0;  // SIMPLE_TRANSLATION
    // ordinary single-ref candidate: interpolation needed
    CHECK(inter::isInterpNeededMd(&bm, 3 /*BLOCK_8X8*/, gm));
    CHECK(inter::isInterpNeededMd(&bm, 0 /*BLOCK_4X4*/, gm));

    // warped causal: not needed
    bm.motionMode = 2;  // WARPED_CAUSAL
    CHECK_FALSE(inter::isInterpNeededMd(&bm, 3, gm));
    bm.motionMode = 0;

    // GLOBALMV (15) with non-translational global motion, block >= 8x8
    bm.mode = 15;
    CHECK_FALSE(inter::isInterpNeededMd(&bm, 3, gm));
    CHECK(inter::isInterpNeededMd(&bm, 0 /*BLOCK_4X4*/, gm));  // size gate
    // GLOBALMV with translation: needed
    bm.refFrame[0] = 2;
    CHECK(inter::isInterpNeededMd(&bm, 3, gm));
    bm.refFrame[0] = 1;

    // GLOBAL_GLOBALMV (23) with both refs non-translational
    bm.mode = 23;
    bm.refFrame[0] = 1;
    bm.refFrame[1] = 5;
    CHECK_FALSE(inter::isInterpNeededMd(&bm, 6 /*BLOCK_16X16*/, gm));
    // one translation -> needed
    bm.refFrame[1] = 2;
    CHECK(inter::isInterpNeededMd(&bm, 6, gm));
    // NEW_NEWMV (24) is not a global mode: needed even with non-translational gm
    bm.mode = 24;
    bm.refFrame[0] = 1;
    bm.refFrame[1] = 5;
    CHECK(inter::isInterpNeededMd(&bm, 6, gm));
}
