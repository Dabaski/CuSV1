// P3-1x: lpd1_try_mds0_bypass (product_coding_loop.c:8857-:8998) - the light-PD1
// MDS0 synthetic GLOBALMV bypass. The span is driven directly (the fast-loop
// entry is tested through test_md_encode_block.cpp's wall orchestration).
//
// The fixture is a non-inter DC_PRED-like B_SLICE block at the origin, 64x64,
// 8-bit, lpd1_pd1_level = 3 (> REGULAR_PD1), lpd1_globalmv_bypass_th > 0,
// global motion = IDENTITY warp, me_mv == (0,0), pd0_mds0_best_cost < th * area.
// The inter_mode_ctx / is_inter_ctx / rate tables are caller-provided
// (the neighbor-scan computation is NOT threaded in the lpd1 full loop - see
// md_core.h's lpd1TryMds0Bypass declaration).
#pragma warning(push)
#pragma warning(disable : 4005)
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <entropy.h>
#include "md_core.h"
#pragma warning(pop)

namespace {

namespace mdc = pipeline::mdc;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;
using pipeline::Mv2;

// 64x64 fixture. The src plane is the flat 64x64 buffer.
static std::uint8_t gSrcY[64 * 64];
static std::uint8_t gPredY[64 * 64];

// A local rate context with only the families the span reads.
static l16_rdo::MdRateEstimationContext gRates{};
static bool gRatesInit = [] {
    for (int c = 0; c < NEWMV_MODE_CONTEXTS; ++c) {
        gRates.newMvModeFacBits[c][0] = 200 + c * 11;
        gRates.newMvModeFacBits[c][1] = 100 + c * 13;
    }
    for (int c = 0; c < GLOBALMV_MODE_CONTEXTS; ++c) {
        gRates.zeroMvModeFacBits[c][0] = 50 + c * 3;
        gRates.zeroMvModeFacBits[c][1] = 80 + c * 7;
    }
    for (int c = 0; c < INTRA_INTER_CONTEXTS; ++c) {
        gRates.intraInterFacBits[c][0] = 11 + c * 2;
        gRates.intraInterFacBits[c][1] = 22 + c * 5;
    }
    return true;
}();

static void fixturePredInter(FlCtx& ctx, MdCandBf& bf) {
    (void)ctx;
    std::memset(bf.pred.buf, 128, 64 * 64);
}

struct Harness {
    FlCtx ctx{};
    MdCand cand{};
    MdCandBf bf{};
    MdCandBf* bfArr[1];
    mdc::EncodeBlockBlk blk{};
    std::uint32_t bestCost[4] = {3, 3, 3, 3};
    Mv2 meMv[3] = {{0, 0}, {0, 0}, {0, 0}};
    mdc::MdMeSbResults meSb{};
    PicBuf input{};
    std::uint64_t fastCostSlot = 0;
    std::uint64_t fullCostSlot = 0;

    Harness() {
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gPredY, 0, sizeof(gPredY));
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                gSrcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));

        ctx = FlCtx{};
        ctx.geom = MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_64X64;
        ctx.geom.bwidth = 64;
        ctx.geom.bheight = 64;
        ctx.geom.bwidth_uv = 32;
        ctx.geom.bheight_uv = 32;
        ctx.geom.sq_size = 64;
        ctx.geom.bsize_uv = entropy::BLOCK_32X32;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;

        ctx.slice_type = 0;               // B_SLICE
        ctx.lpd1_globalmv_bypass_th = 4;   // > 0 (bypass enabled)
        ctx.shape = 0;                    // PART_N
        ctx.use_ref_frame_mvs = 0;
        ctx.gmParams.wmtype = 0;          // IDENTITY warp params for L0/R0
        ctx.gmParams.wmmat[0] = 0;
        ctx.gmParams.wmmat[1] = 0;
        ctx.gmParams.wmmat[2] = 0;
        ctx.gmParams.wmmat[3] = 0;
        ctx.gmParams.wmmat[4] = 0;
        ctx.gmParams.wmmat[5] = 0;
        ctx.gmParams.alpha = 0;
        ctx.gmParams.beta = 0;
        ctx.gmParams.gamma = 0;
        ctx.gmParams.delta = 0;
        ctx.gmParams.invalid = 0;
        ctx.interModeCtx = 0x05;          // caller-provided (neighbor scan not threaded)
        ctx.is_inter_ctx = 0;
        ctx.full_lambda_md[0] = 1000;
        ctx.full_lambda_md[1] = 1000;
        ctx.mdRateEstCtx = &gRates;
        ctx.maxRefs = 2;
        ctx.meBlockOffset = 1;            // me_mv_array slot = 1 * maxRefs = 2
        ctx.mdStage = 3;                  // set back by the bypass to MD_STAGE_0
        ctx.mds0_best_cost = static_cast<std::uint64_t>(~0ull);
        ctx.mds0_best_idx = 0;
        ctx.performMds1 = 1;
        ctx.uv_intra_comp_only = 1;

        ctx.fast_cand_array = &cand;
        ctx.cand_bf_ptr_array = bfArr;
        bfArr[0] = &bf;

        // The ME results carrier: me_mv_array slot 2 = Mv(0, 0).
        meSb.me_mv_array = meMv;
        meSb.total_me_candidate_index = nullptr;
        meSb.me_candidate_array = nullptr;
        ctx.meResults = &meSb;

        // The caller-owned pd0_mds0_best_cost array + the blk pointer with mds_idx.
        ctx.pd0_mds0_best_cost = bestCost;
        ctx.blk_ptr = &blk;
        blk.mds_idx = 0;

        cand = MdCand{};
        bf = MdCandBf{};
        bf.cand = &cand;
        bf.pred = PicBuf{};
        bf.pred.buf = gPredY;
        bf.pred.stride = 64;
        bf.pred.width = 64;
        bf.pred.height = 64;
        bf.fast_cost = &fastCostSlot;
        bf.full_cost = &fullCostSlot;
        bf.valid_luma_pred = 1;
        bf.y_has_coeff = 0;
        bf.u_has_coeff = 0;
        bf.v_has_coeff = 0;
        bf.block_has_coeff = 0;
        bf.cnt_nz_coeff = 0;

        ctx.predTable[0] = fixturePredInter;
        ctx.predTable[1] = fixturePredInter;

        // The input plane: the flat 64x64 src buffer, flat index 0 == blk origin.
        input = PicBuf{};
        input.buf = gSrcY;
        input.stride = 64;
        input.width = 64;
        input.height = 64;

        fastCostSlot = 0;
        fullCostSlot = 0;
    }
};

TEST_CASE("lpd1TryMds0Bypass: synthetic GLOBALMV candidate injected, rate/cost computed") {
    Harness h{};
    std::uint32_t count = 0;

    const bool fired = mdc::lpd1TryMds0Bypass(&h.ctx, h.input, &count);

    CHECK(fired);
    CHECK(count == 1);

    // The synthetic candidate: GLOBALMV mode, SIMPLE_TRANSLATION, mv=(0,0),
    // ref_frame[0]=LAST_FRAME, ref_frame[1]=NONE_FRAME, IDENTITY warp params.
    CHECK(h.cand.mode == l16_rdo::GLOBALMV);
    CHECK(h.cand.motion_mode == 0 /* SIMPLE_TRANSLATION */);
    CHECK(h.cand.mv_as_int[0] == 0);
    CHECK(h.cand.ref_frame[0] == 1 /* LAST_FRAME */);
    CHECK(h.cand.ref_frame[1] == -1 /* NONE_FRAME */);
    CHECK(h.cand.use_intrabc == 0);
    CHECK(h.cand.is_interintra_used == 0);
    CHECK(h.cand.tx_depth == 0);
    CHECK(h.cand.skip_mode_allowed == 0);
    CHECK(h.cand.drl_index == 0);
    CHECK(h.cand.num_proj_ref == 0);
    CHECK(h.cand.pred_mv_as_int[0] == 0);
    CHECK(h.cand.wm_params[0].wmtype == 0);   // IDENTITY warp
    CHECK(h.cand.wm_params[1].wmtype == 0);   // IDENTITY warp

    // The prediction + variance ran (mdStage reset, uv_intra_comp_only cleared).
    CHECK(h.ctx.mdStage == 0 /* MD_STAGE_0 */);
    CHECK(h.ctx.uv_intra_comp_only == 0);
    // The fixture fills pred with 128; the src plane varies, so variance > 0.
    CHECK(h.bf.luma_fast_dist > 0);

    // The rate: modeContextAnalyzer(interModeCtx, rf) with rf[1] = NONE_FRAME
    // (<= INTRA_FRAME) returns interModeCtx unchanged.
    const std::int16_t mode_context = static_cast<std::int16_t>(h.ctx.interModeCtx);
    const int16_t newmv_ctx = mode_context & 7;
    const int16_t zero_mv_ctx = (mode_context >> 3) & 1;
    const std::uint32_t want_luma_rate =
        (std::uint32_t)h.ctx.mdRateEstCtx->newMvModeFacBits[newmv_ctx][1] +
        (std::uint32_t)h.ctx.mdRateEstCtx->zeroMvModeFacBits[zero_mv_ctx][0] +
        (std::uint32_t)h.ctx.mdRateEstCtx->intraInterFacBits[h.ctx.is_inter_ctx][1];
    CHECK(h.bf.fast_luma_rate == want_luma_rate);
    CHECK(h.bf.fast_chroma_rate == 0);

    // The cost: RDCOST(full_lambda, luma_rate, luma_fast_dist << 4) =
    // ROUND_POWER_OF_TWO(luma_rate * full_lambda, 9) + (luma_fast_dist << 4) * (1 << 7).
    const std::uint64_t want_cost =
        static_cast<std::uint64_t>((static_cast<std::int64_t>(want_luma_rate) *
                                        static_cast<std::int64_t>(h.ctx.full_lambda_md[0]) +
                                    (1 << 8)) >>
                                   9) +
        (static_cast<std::uint64_t>(h.bf.luma_fast_dist) << 4) * static_cast<std::uint64_t>(1 << 7);
    CHECK(*h.bf.fast_cost == want_cost);
    CHECK(h.ctx.mds0_best_idx == 0);
    CHECK(h.ctx.mds0_best_cost == *h.bf.fast_cost);
    CHECK(h.ctx.performMds1 == 0);
}

TEST_CASE("lpd1TryMds0Bypass: early-return when me_mv != 0 (no injection)") {
    Harness h{};
    h.meMv[2].x = 2;    // me_mv at slot 2 != (0,0)
    std::uint32_t count = 9;

    const bool fired = mdc::lpd1TryMds0Bypass(&h.ctx, h.input, &count);

    CHECK_FALSE(fired);
    CHECK(count == 9);  // unchanged
    // No injection: the candidate stays zero-init, no prediction, no cost.
    CHECK(h.cand.mode == l16_rdo::DC_PRED);   // the Harness's zero-init (DC_PRED = 0)
    CHECK(h.ctx.mds0_best_cost == static_cast<std::uint64_t>(~0ull));
    CHECK(h.ctx.performMds1 == 1);
}

}  // namespace
