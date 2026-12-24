// P3-7c Slice 4b: svt_aom_update_stats (md_rate_estimation.c:823-1041, verbatim).
// The full stats/CDF update for the current block. Independent oracle: the
// reference arithmetic transcribed, using the landed inter_ctx context fns
// for the index computations (they are separately tested).
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "inter_cost.h"
#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::BlockSize;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::InterBlockMi;
using l16_rdo::InterCtxXd;
using l16_rdo::NmvContext;
using l16_rdo::PredictionMode;
using l16_rdo::StatsBlk;
using l16_rdo::StatsPcs;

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

// A minimal xd fixture: mi[-1] = left, mi[-miStride] = above, mi[0] = current.
struct XdFixture {
    InterBlockMi above, left, current;
    const InterBlockMi* ptrs[3] = {&above, &left, &current};
    InterCtxXd xd{};
    XdFixture(PredictionMode topMode, PredictionMode leftMode, bool upAvail, bool leftAvail,
              PredictionMode currentMode) {
        std::memset(&above, 0, sizeof(above));
        std::memset(&left, 0, sizeof(left));
        std::memset(&current, 0, sizeof(current));
        above.mode = topMode;
        left.mode = leftMode;
        current.mode = currentMode;
        xd.mi = &ptrs[2];
        xd.miStride = 2;
        xd.upAvailable = upAvail ? 1 : 0;
        xd.leftAvailable = leftAvail ? 1 : 0;
        xd.above_mbmi = upAvail ? &above : nullptr;
        xd.left_mbmi = leftAvail ? &left : nullptr;
    }
};

StatsPcs makePcs(const std::int32_t* gmWmtype, std::uint32_t curOrderHint = 0) {
    StatsPcs pcs;
    std::memset(&pcs, 0, sizeof(pcs));
    pcs.gmWmtype = gmWmtype;
    pcs.curOrderHint = curOrderHint;
    return pcs;
}

constexpr std::int32_t kGmWmtype[8] = {0, 0, 0, 0, 0, 0, 0, 0};

}  // namespace

// -------------------------------------------------------------------------
// TEST 1: intra-only path, skip arms, intrabc gate.
// -------------------------------------------------------------------------
TEST_CASE("P3-7c Slice 4b updateStats: intra-only path (kf row, skip arms, intrabc)") {
    StatsPcs pcs = makePcs(kGmWmtype);
    pcs.skipModeFlag = true;
    pcs.allowScreenContentTools = true;
    pcs.allowIntrabc = true;

    XdFixture fix(l16_rdo::DC_PRED, l16_rdo::DC_PRED, true, true, l16_rdo::DC_PRED);
    fix.current.skip = 0;
    fix.current.skipMode = 0;
    fix.current.useIntrabc = 0;

    StatsBlk blk;
    std::memset(&blk, 0, sizeof(blk));
    blk.bsize = l16_rdo::BLOCK_8X8;
    blk.uvMode = l16_rdo::UV_DC_PRED;

    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    NmvContext nmvc{};
    std::memset(&nmvc, 0, sizeof(nmvc));

    l16_rdo::updateStats(&fix.xd, &port, &nmvc, blk, true /* isISlice */, 1 /* intraOnly */, 0, 0, pcs);

    // skip_mode_cdfs[skip_mode_ctx] <- 0; skip_cdfs[skip_ctx] <- 0;
    const int skipModeCtx = l16_rdo::getSkipModeContext(&fix.xd);
    oracleUpdateCdf(ref.skip_mode_cdfs[skipModeCtx], 0, 2);
    const int skipCtx = l16_rdo::getSkipContext(&fix.xd);
    oracleUpdateCdf(ref.skip_cdfs[skipCtx], 0, 2);
    oracleUpdateCdf(ref.intrabc_cdf, 0, 2);  // useIntrabc = 0
    // the intra arm (intraOnly): kf row for DC_PRED (both above/left DC_PRED).
    const std::uint8_t aboveCtx = l16_rdo::intraModeContext[0];
    const std::uint8_t leftCtx = l16_rdo::intraModeContext[0];
    oracleUpdateCdf(&ref.kf_y_cdf[aboveCtx][leftCtx][0], 0 /* DC_PRED */, 13);

    CHECK(std::memcmp(&port.skip_mode_cdfs, &ref.skip_mode_cdfs, sizeof(port.skip_mode_cdfs)) == 0);
    CHECK(std::memcmp(&port.skip_cdfs, &ref.skip_cdfs, sizeof(port.skip_cdfs)) == 0);
    CHECK(std::memcmp(&port.intrabc_cdf, &ref.intrabc_cdf, sizeof(port.intrabc_cdf)) == 0);
    CHECK(std::memcmp(&port.kf_y_cdf, &ref.kf_y_cdf, sizeof(port.kf_y_cdf)) == 0);
}

// -------------------------------------------------------------------------
// TEST 2: skip_mode -> early return (skip arm fires, skip_cdf not, no inter arms).
// -------------------------------------------------------------------------
TEST_CASE("P3-7c Slice 4b updateStats: skip_mode arm early-returns") {
    StatsPcs pcs = makePcs(kGmWmtype);
    pcs.skipModeFlag = true;

    XdFixture fix(l16_rdo::DC_PRED, l16_rdo::DC_PRED, true, true, l16_rdo::DC_PRED);
    fix.current.skip = 0;
    fix.current.skipMode = 1;  // skip_mode -> early return

    StatsBlk blk;
    std::memset(&blk, 0, sizeof(blk));
    blk.bsize = l16_rdo::BLOCK_8X8;
    blk.uvMode = l16_rdo::UV_DC_PRED;

    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    NmvContext nmvc{};
    std::memset(&nmvc, 0, sizeof(nmvc));

    l16_rdo::updateStats(&fix.xd, &port, &nmvc, blk, true /* isISlice */, 1 /* intraOnly */, 0, 0, pcs);

    // skip_mode_cdfs[skip_mode_ctx] <- 1
    const int skipModeCtx = l16_rdo::getSkipModeContext(&fix.xd);
    oracleUpdateCdf(ref.skip_mode_cdfs[skipModeCtx], 1, 2);

    CHECK(std::memcmp(&port.skip_mode_cdfs, &ref.skip_mode_cdfs, sizeof(port.skip_mode_cdfs)) == 0);
    // skip_cdfs NOT updated (skip_mode && gate fails)
    CHECK(std::memcmp(&port.skip_cdfs, &ref.skip_cdfs, sizeof(port.skip_cdfs)) == 0);
    // inter_compound_mode_cdf NOT updated (early return)
    CHECK(std::memcmp(&port.inter_compound_mode_cdf, &ref.inter_compound_mode_cdf,
                      sizeof(port.inter_compound_mode_cdf)) == 0);
}

// -------------------------------------------------------------------------
// TEST 3: intrabc gate requires I_SLICE + tools + allow_intrabc.
// -------------------------------------------------------------------------
TEST_CASE("P3-7c Slice 4b updateStats: the intrabc gate requires I_SLICE + tools + allow_intrabc") {
    StatsPcs pcs = makePcs(kGmWmtype);
    pcs.allowScreenContentTools = true;
    pcs.allowIntrabc = true;

    XdFixture fix(l16_rdo::DC_PRED, l16_rdo::DC_PRED, true, true, l16_rdo::DC_PRED);
    fix.current.useIntrabc = 1;

    StatsBlk blk;
    std::memset(&blk, 0, sizeof(blk));
    blk.bsize = l16_rdo::BLOCK_8X8;
    blk.uvMode = l16_rdo::UV_DC_PRED;

    NmvContext nmvc{};
    std::memset(&nmvc, 0, sizeof(nmvc));

    // I_SLICE = false: intrabc_cdf NOT updated.
    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    l16_rdo::updateStats(&fix.xd, &port, &nmvc, blk, false /* isISlice */, 1 /* intraOnly */, 0, 0, pcs);
    CHECK(std::memcmp(&port.intrabc_cdf, &ref.intrabc_cdf, sizeof(port.intrabc_cdf)) == 0);

    // I_SLICE = true: intrabc_cdf <- 1.
    FcSyntaxCdfs port2{};
    FcSyntaxCdfs ref2{};
    std::memset(&port2, 0x66, sizeof(port2));
    std::memset(&ref2, 0x66, sizeof(ref2));
    l16_rdo::updateStats(&fix.xd, &port2, &nmvc, blk, true /* isISlice */, 1 /* intraOnly */, 0, 0, pcs);
    oracleUpdateCdf(ref2.intrabc_cdf, 1, 2);
    CHECK(std::memcmp(&port2.intrabc_cdf, &ref2.intrabc_cdf, sizeof(port2.intrabc_cdf)) == 0);
}

// -------------------------------------------------------------------------
// TEST 4: inter block — intra_inter_cdf + reference_mode + comp_ref arms.
// -------------------------------------------------------------------------
TEST_CASE("P3-7c Slice 4b updateStats: inter block — intra_inter + reference mode + comp_ref") {
    StatsPcs pcs = makePcs(kGmWmtype);
    pcs.referenceModeSelect = true;

    // Inter block: ref_frame[0] = LAST_FRAME (1), ref_frame[1] = BWDREF (5) -> compound.
    XdFixture fix(l16_rdo::DC_PRED, l16_rdo::DC_PRED, false, false, l16_rdo::NEW_NEARESTMV);
    fix.current.skip = 0;
    fix.current.skipMode = 0;
    fix.current.useIntrabc = 0;
    fix.current.refFrame[0] = l16_rdo::kLastFrame;
    fix.current.refFrame[1] = l16_rdo::kBwdrefFrame;
    fix.current.compGroupIdx = 0;
    fix.current.compoundIdx = 1;

    StatsBlk blk;
    std::memset(&blk, 0, sizeof(blk));
    blk.bsize = l16_rdo::BLOCK_8X8;
    blk.overlappable_neighbors = 1;

    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    NmvContext nmvc{};
    std::memset(&nmvc, 0, sizeof(nmvc));

    l16_rdo::updateStats(&fix.xd, &port, &nmvc, blk, false /* isISlice */, 0 /* intraOnly */, 0, 0, pcs);

    // intra_inter_cdf[intra_inter_ctx] <- inter_block (=1)
    const int intraInterCtx = l16_rdo::getIntraInterContext(&fix.xd);
    oracleUpdateCdf(ref.intra_inter_cdf[intraInterCtx], 1, 2);
    // reference_mode_cdf <- has_second_ref (=1)
    if (l16_rdo::isCompRefAllowed(l16_rdo::BLOCK_8X8) != 0) {
        oracleUpdateCdf(ref.comp_inter_cdf[l16_rdo::getReferenceModeContext(&fix.xd)], 1, 2);
    }
    // comp_ref_type: has_second_ref -> comp_ref_type_cdf <- UNIDIR_COMP_REFERENCE (0)
    const int compRefType = l16_rdo::hasUniCompRefs(&fix.current) ? l16_rdo::UNIDIR_COMP_REFERENCE_L16
                                                                  : l16_rdo::BIDIR_COMP_REFERENCE_L16;
    oracleUpdateCdf(ref.comp_ref_type_cdf[l16_rdo::getCompReferenceTypeContext(&fix.xd)], compRefType, 2);

    CHECK(std::memcmp(&port.intra_inter_cdf, &ref.intra_inter_cdf, sizeof(port.intra_inter_cdf)) == 0);
    CHECK(std::memcmp(&port.comp_inter_cdf, &ref.comp_inter_cdf, sizeof(port.comp_inter_cdf)) == 0);
    CHECK(std::memcmp(&port.comp_ref_type_cdf, &ref.comp_ref_type_cdf, sizeof(port.comp_ref_type_cdf)) == 0);
}

// -------------------------------------------------------------------------
// TEST 5: seg_ref_active suppresses the inter-block arms.
// -------------------------------------------------------------------------
TEST_CASE("P3-7c Slice 4b updateStats: seg_ref_active suppresses the inter-block arms") {
    StatsPcs pcs = makePcs(kGmWmtype);
    pcs.skipModeFlag = true;
    pcs.segmentationEnabled = true;
    pcs.segIdPreSkip = true;
    pcs.allowScreenContentTools = true;
    pcs.allowIntrabc = true;

    XdFixture fix(l16_rdo::DC_PRED, l16_rdo::DC_PRED, false, false, l16_rdo::NEW_NEARESTMV);
    fix.current.skip = 0;
    fix.current.skipMode = 0;
    fix.current.useIntrabc = 1;
    fix.current.refFrame[0] = l16_rdo::kLastFrame;
    fix.current.refFrame[1] = l16_rdo::kBwdrefFrame;
    fix.current.compGroupIdx = 0;
    fix.current.compoundIdx = 1;

    StatsBlk blk;
    std::memset(&blk, 0, sizeof(blk));
    blk.bsize = l16_rdo::BLOCK_8X8;

    FcSyntaxCdfs port{};
    FcSyntaxCdfs ref{};
    std::memset(&port, 0x66, sizeof(port));
    std::memset(&ref, 0x66, sizeof(ref));
    NmvContext nmvc{};
    std::memset(&nmvc, 0, sizeof(nmvc));

    l16_rdo::updateStats(&fix.xd, &port, &nmvc, blk, true /* isISlice */, 0 /* intraOnly */, 0, 0, pcs);

    // skip_mode NOT updated (seg_ref_active)
    CHECK(std::memcmp(&port.skip_mode_cdfs, &ref.skip_mode_cdfs, sizeof(port.skip_mode_cdfs)) == 0);
    // skip NOT updated (seg_ref_active)
    CHECK(std::memcmp(&port.skip_cdfs, &ref.skip_cdfs, sizeof(port.skip_cdfs)) == 0);
    // intra_inter_cdf NOT updated (seg_ref_active gate)
    CHECK(std::memcmp(&port.intra_inter_cdf, &ref.intra_inter_cdf, sizeof(port.intra_inter_cdf)) == 0);
    // intrabc_cdf updated (the allow_intrabc gate is NOT seg-gated)
    oracleUpdateCdf(ref.intrabc_cdf, 1, 2);
    CHECK(std::memcmp(&port.intrabc_cdf, &ref.intrabc_cdf, sizeof(port.intrabc_cdf)) == 0);
}
