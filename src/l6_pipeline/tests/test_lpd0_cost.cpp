// compute_lpd0_cost_* (product_coding_loop.c:8107-8256): the lpd0 cost
// family (VLPD0/allintra, from-variance, inter).
//
// compute_lpd0_cost_from_variance (:8163-:8175): the variance -> cost fold.
// Oracle (reference :8163-:8175):
//   lambda = ctx->full_sb_lambda_md[EB_8_BIT_MD]
//   area = bwidth * bheight
//   partition_rate = md_rate_est->partition_fac_bits[0][PARTITION_NONE]
//   noise = lambda >> VLPD0_NOISE_SHIFT (10)
//   var_pp = variance / area
//   dist = (var_pp < noise ? var_pp : noise) * area
//   return RDCOST(lambda, partition_rate, dist)
// RDCOST (rd_cost.h:36-38) = ROUND_POWER_OF_TWO(R*RM, 9) + dist*128
//   (RDDIV_BITS = 7). ROUND_POWER_OF_TWO(x, 9) = (x + 256) >> 9.
//
// compute_lpd0_cost_allintra (:8107-:8158): the QP-adaptive absolute-variance
// + sub-block spread bias fold, normalized by block area.
#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#pragma warning(pop)

namespace {

using namespace l16_rdo;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;
using pipeline::mdc::MdMeSbResults;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::EncodeBlockBlk;

static constexpr std::uint32_t kLambda8 = 33847;

static std::int64_t roundPowerOfTwo64Oracle(std::int64_t value, int n) {
    return (value + (((std::int64_t)1 << n) >> 1)) >> n;
}

static std::uint64_t rdCostOracle(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist) {
    const std::int64_t rm = static_cast<std::int64_t>(rate) * static_cast<std::int64_t>(lambda);
    return static_cast<std::uint64_t>(roundPowerOfTwo64Oracle(rm, 9 /* AV1_PROB_COST_SHIFT */) +
                                      static_cast<std::int64_t>(dist) * (1 << 7 /* RDDIV_BITS */));
}

static MdRateEstimationContext makeMe(std::int32_t partitionRate) {
    MdRateEstimationContext me{};
    me.partitionFacBits[0][PARTITION_NONE] = partitionRate;
    return me;
}

// Reference formula computed independently (the oracle, not the port).
static std::uint64_t costFromVarianceOracle(std::uint32_t lambda, std::uint32_t area, std::int32_t partitionRate,
                                            std::uint32_t variance) {
    const std::uint32_t noise = lambda >> 10 /* VLPD0_NOISE_SHIFT */;
    const std::uint32_t var_pp = variance / area;
    const std::uint64_t dist =
        static_cast<std::uint64_t>(var_pp < noise ? var_pp : noise) * area;
    return rdCostOracle(lambda, partitionRate, dist);
}

struct Fixture {
    FlCtx ctx{};
    MdRateEstimationContext me{};

    void init(int w, int h, std::int32_t partitionRate, std::uint32_t lambda) {
        ctx = FlCtx{};
        ctx.geom = pipeline::mdc::MdGeom{};
        ctx.geom.bwidth = w;
        ctx.geom.bheight = h;
        ctx.geom.bwidth_uv = w / 2;
        ctx.geom.bheight_uv = h / 2;
        ctx.geom.sq_size = w;
        ctx.geom.bsize = entropy::BLOCK_32X32;
        ctx.geom.bsize_uv = entropy::BLOCK_16X16;
        ctx.full_sb_lambda_md[0] = lambda;
        ctx.full_sb_lambda_md[1] = lambda;
        me = makeMe(partitionRate);
        ctx.mdRateEstCtx = &me;
    }
};

// compute_lpd0_cost_allintra oracle (the reference formulas computed
// independently from the spec - the oracle, never the port).

static std::uint32_t divideAndRound(std::uint32_t x, std::uint32_t y) {
    return (x + (y >> 1)) / y;   // DIVIDE_AND_ROUND (product_coding_loop.c:47)
}

static std::uint32_t qWeightOracle(bool enable, std::uint32_t qp) {
    // svt_aom_get_qp_based_th_scaling_factors (enc_mode_config.c:26-54).
    if (!enable) return 1;
    uint32_t q_weight = qp > 10 ? qp : 10;   // MAX(10, qp)
    if (qp >= 46) {
        const double ex = -((qp > 40 ? (double)qp : 40.0) - 35.0) / 10.0;
        double q_weight_int = 1.05 - exp(ex);
        q_weight_int *= 10000;
        return static_cast<std::uint32_t>(q_weight_int);
    }
    return q_weight;
}

static std::uint32_t qWeightDenomOracle(bool enable, std::uint32_t qp) {
    if (!enable) return 1;
    return (qp >= 46) ? 10000u : 63u;   // MAX_QP_VALUE
}

static std::uint32_t lpd0CostAllintraOracle(std::uint32_t sq_size, const std::uint16_t* sbVar,
                                            std::int32_t orgX, std::int32_t orgY,
                                            bool enableScaling, std::uint32_t qp) {
    const std::uint32_t q_weight = qWeightOracle(enableScaling, qp);
    const std::uint32_t q_weight_denom = qWeightDenomOracle(enableScaling, qp);
    int blk_idx = 0, sub_idx[4] = {0, 0, 0, 0};
    l16_rdo::getBlkVarMap(sq_size, orgX, orgY, &blk_idx, sub_idx);
    const std::uint32_t blk_var = sbVar[blk_idx];
    const std::uint32_t blk_size = sq_size;
    const std::uint32_t area = blk_size * blk_size;
    std::uint32_t bias = 1000;
    if (blk_size == 64) {
        const std::uint32_t abs_th = divideAndRound(100 * q_weight, q_weight_denom);
        bias += 50 * std::min<std::uint32_t>(blk_var / abs_th, 10);
    } else if (blk_size >= 16) {
        std::uint32_t min_var = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t max_var = 0;
        for (int i = 0; i < 4; ++i) {
            const std::uint32_t v = sbVar[sub_idx[i]];
            min_var = std::min(min_var, v);
            max_var = std::max(max_var, v);
        }
        const std::uint32_t spread_var = max_var - min_var;
        const std::uint32_t abs_th = divideAndRound(400 * q_weight, q_weight_denom);
        bias += 25 * std::min<std::uint32_t>(blk_var / abs_th, 10);
        const std::uint32_t peak_th = divideAndRound(25 * q_weight, q_weight_denom);
        bias += 10 * std::min<std::uint32_t>(spread_var / peak_th, 10);
    } else {
        const std::uint32_t abs_th = divideAndRound(25 * q_weight, q_weight_denom);
        bias += 40 * std::min<std::uint32_t>(blk_var / abs_th, 10);
    }
    return (area * bias) / 1000;
}

// Fixture for the allintra path: the variance window.
struct Fixture64 {
    FlCtx ctx{};

    void init(int sqSize, int blkOrgX, int blkOrgY, const std::uint16_t* sbVar,
              bool scaling, std::uint32_t qp) {
        ctx = FlCtx{};
        ctx.geom = pipeline::mdc::MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_32X32;   // sq_size drives the fold
        ctx.geom.bwidth = sqSize;
        ctx.geom.bheight = sqSize;
        ctx.geom.bwidth_uv = sqSize / 2;
        ctx.geom.bheight_uv = sqSize / 2;
        ctx.geom.sq_size = sqSize;
        ctx.blk_org_x = blkOrgX;
        ctx.blk_org_y = blkOrgY;
        ctx.sb_origin_x = 0;
        ctx.sb_origin_y = 0;
        ctx.hbd_md = 0;
        ctx.sbVar = sbVar;
        ctx.sbIndex = 0;
        ctx.staticConfigQp = qp;
        ctx.lpd0QpBasedThScaling = scaling ? 1 : 0;
    }
};

}  // namespace

// compute_lpd0_cost_from_variance: the three folds (var_pp >= noise,
// var_pp < noise, and the 1:1 area fold).
TEST_CASE("computeLpd0CostFromVariance: var_pp >= noise uses noise*area") {
    Fixture f;
    f.init(32, 32, 4000, kLambda8);
    const std::uint32_t area = 32u * 32u;
    const std::uint32_t variance = 100000;
    const std::uint64_t expected =
        costFromVarianceOracle(kLambda8, area, 4000, variance);
    CHECK(pipeline::mdc::computeLpd0CostFromVariance(&f.ctx, variance) == expected);
}

TEST_CASE("computeLpd0CostFromVariance: var_pp < noise uses var_pp*area") {
    Fixture f;
    f.init(32, 32, 4000, kLambda8);
    const std::uint32_t area = 32u * 32u;
    const std::uint32_t variance = 60;   // var_pp = 0 < noise (33)
    const std::uint64_t expected =
        costFromVarianceOracle(kLambda8, area, 4000, variance);
    CHECK(pipeline::mdc::computeLpd0CostFromVariance(&f.ctx, variance) == expected);
}

TEST_CASE("computeLpd0CostFromVariance: a different area folds correctly") {
    Fixture f;
    f.init(64, 64, 8000, kLambda8);
    const std::uint32_t area = 64u * 64u;
    const std::uint32_t variance = 5000;
    const std::uint64_t expected =
        costFromVarianceOracle(kLambda8, area, 8000, variance);
    CHECK(pipeline::mdc::computeLpd0CostFromVariance(&f.ctx, variance) == expected);
}

// compute_lpd0_cost_allintra: 64x64 arm (single var, lvl 0).
TEST_CASE("computeLpd0CostAllintra: 64x64 arm uses the single-var bias") {
    std::uint16_t var[64];
    std::memset(var, 0, sizeof(var));
    var[0] = 3000;
    Fixture64 f;
    f.init(64, 0, 0, var, true, 100);
    const std::uint32_t expected =
        lpd0CostAllintraOracle(64, var, 0, 0, true, 100);
    CHECK(pipeline::mdc::computeLpd0CostAllintra(&f.ctx) == expected);
}

// compute_lpd0_cost_allintra: 16x16 arm (sub_idx spread, lvl 2).
TEST_CASE("computeLpd0CostAllintra: 16x16 arm uses the spread bias") {
    std::uint16_t var[64];
    for (int i = 0; i < 64; ++i) var[i] = static_cast<std::uint16_t>(100 + i * 10);
    Fixture64 f;
    f.init(16, 0, 0, var, true, 100);
    const std::uint32_t expected =
        lpd0CostAllintraOracle(16, var, 0, 0, true, 100);
    CHECK(pipeline::mdc::computeLpd0CostAllintra(&f.ctx) == expected);
}

// compute_lpd0_cost_allintra: 8x8 arm (below spread, lvl 3).
TEST_CASE("computeLpd0CostAllintra: 8x8 arm uses the single-var bias") {
    std::uint16_t var[64];
    for (int i = 0; i < 64; ++i) var[i] = static_cast<std::uint16_t>(100 + i * 5);
    Fixture64 f;
    f.init(8, 0, 0, var, true, 100);
    const std::uint32_t expected =
        lpd0CostAllintraOracle(8, var, 0, 0, true, 100);
    CHECK(pipeline::mdc::computeLpd0CostAllintra(&f.ctx) == expected);
}

// ---------------------------------------------------------------------------
// compute_lpd0_cost_inter (product_coding_loop.c:8183-8256).
//
// Oracle (reference :8183-:8256):
//   me_sb_addr = sb_ptr->index (carrier: meSbAddr)
//   me_block_offset = get_me_block_offset(blk_org_x, blk_org_y, bsize,
//                                        enable_me_8x8, enable_me_16x16)
//   me_cand_offset = me_block_offset * max_cand
//   input_origin_index = blk_org_y * input_pic->y_stride + blk_org_x
//   src_y = input_pic->y_buffer + input_origin_index
//   me_results = pa_me_data->me_results[me_sb_addr]
//   total_me_cnt = me_results->total_me_candidate_index[me_block_offset]
//   me_block_results = &me_results->me_candidate_array[me_cand_offset]
//   max_refs = pa_me_data->max_refs; max_l0 = pa_me_data->max_l0
//   best_cost = ~0; cand_count = 0
//   for each candidate (direction != BI_PRED):
//     list_idx = direction; ref_idx = direction ? ref_idx_l1 : ref_idx_l0
//     mv_arr_idx = me_block_offset * max_refs + (direction ? max_l0 : 0) + ref_idx
//     mv_x = me_mv_array[mv_arr_idx].x * 8; mv_y = ... y * 8
//     ref_frame = svt_get_ref_frame_type(list_idx, ref_idx)  (informational)
//     ref_pic = refPicArr[list_idx][ref_idx]  (pre-resolved; the scaling no-op
//       fold is the pinned build's width-match arm)
//     clip_mv_on_pic_boundary(blk_org, bwidth, bheight, ref_pic, &mv_x, &mv_y)
//     ref_origin_index = blk_org_x + (mv_x>>3) + (blk_org_y + (mv_y>>3)) * ref_pic->y_stride
//     cost = fn_ptr->vf(ref_pic->y_buffer + ref_origin_index, ref_pic->y_stride,
//                     src_y, input_pic->y_stride, &sse)
//     best_cost = min(best_cost, cost); if (++cand_count > 2) break;
//   // fallback (best_cost == ~0): zero-MV on LAST
//     ref_frame = svt_get_ref_frame_type(REF_LIST_0, 0)
//     ref_pic = refPicArr[REF_LIST_0][0]
//     ref_origin_index = blk_org_x + blk_org_y * ref_pic->y_stride
//     best_cost = fn_ptr->vf(ref_pic->y_buffer + ref_origin_index, ref_pic->y_stride,
//                          src_y, input_pic->y_stride, &sse)
//   ctx->blk_ptr->cost = compute_lpd0_cost_from_variance(ctx, (uint32_t)best_cost)
//   ctx->pd0_mds0_best_cost[blk_ptr->mds_idx] = (uint32_t)best_cost

// The variance window (the variance + the me_results + the strides).
struct InterFixture {
    FlCtx ctx{};
    MdMeSbResults me{};
    MdRateEstimationContext meCtx{};
    // Planes: a small 32x32 block in a 64x64 pic (src and ref are 64x64,
    // 32x32 used block at origin (0,0)).
    std::uint8_t srcPool[64 * 64]{};
    std::uint8_t refPool[64 * 64]{};
    PicBuf srcPic{}, refPic{};
    // me_results window
    std::uint8_t totalMeCnt[8]{};
    l16_rdo::MeCandidate meCandidate[8]{};
    l16_rdo::MeCandidate meCandidateArr[8]{};
    pipeline::Mv2 meMvArray[8 * 4]{};   // [PU * max_refs + ref]

    void init(int bsize, bool enableMe8x8, bool enableMe16x16) {
        (void)bsize;
        ctx = FlCtx{};
        ctx.geom = pipeline::mdc::MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_32X32;
        ctx.geom.bwidth = 32;
        ctx.geom.bheight = 32;
        ctx.geom.bwidth_uv = 16;
        ctx.geom.bheight_uv = 16;
        ctx.geom.sq_size = 32;
        ctx.geom.bsize_uv = entropy::BLOCK_16X16;
        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.hbd_md = 0;
        ctx.full_sb_lambda_md[0] = kLambda8;

        // src / ref pics: a non-constant gradient (so the variance fold is
        // non-zero, which is what the test asserts on).
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                srcPool[r * 64 + c] = static_cast<std::uint8_t>(80 + ((r * 7 + c * 3) % 50));
                refPool[r * 64 + c] = static_cast<std::uint8_t>(120 + ((r * 11 + c * 5) % 60));
            }
        srcPic = PicBuf{};
        srcPic.buf = srcPool;
        srcPic.stride = 64;
        srcPic.width = 64;
        srcPic.height = 64;
        srcPic.max_width = 64;
        srcPic.max_height = 64;
        srcPic.border = 0;
        refPic = PicBuf{};
        refPic.buf = refPool;
        refPic.stride = 64;
        refPic.width = 64;
        refPic.height = 64;
        refPic.max_width = 64;
        refPic.max_height = 64;
        refPic.border = 0;

        // me_results: one SB at me_sb_addr 0; the candidate sits at the
        // me_block_offset the port computes via getMeBlockOffset.
        me.total_me_candidate_index = totalMeCnt;
        me.me_candidate_array = meCandidateArr;
        me.me_mv_array = meMvArray;

        const std::uint32_t meBlock = l16_rdo::getMeBlockOffset(
            ctx.blk_org_x, ctx.blk_org_y, static_cast<l16_rdo::BlockSize>(ctx.geom.bsize),
            enableMe8x8 != 0, enableMe16x16 != 0);
        const std::uint32_t meCand = meBlock * ctx.max_cand;

        ctx.meResults = &me;
        ctx.meSbAddr = 0;
        ctx.enableMe8x8 = enableMe8x8 ? 1 : 0;
        ctx.enableMe16x16 = enableMe16x16 ? 1 : 0;
        ctx.max_cand = 4;   // max_cand (the me_cand_offset stride)
        ctx.maxRefs = 4;   // max_refs
        ctx.maxL0 = 2;     // max_l0

        // the me ctx (the from_variance fold's partition_rate source).
        meCtx = makeMe(4000);
        ctx.mdRateEstCtx = &meCtx;

        // refPicArr: REF_LIST_0 / REF_LIST_1, each full of ref pics.
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r)
                ctx.refPicArr[l][r] = &refPic;

        meCandidateArr[meCand] = l16_rdo::MeCandidate{};
        meCandidateArr[meCand].direction = 0;   // UNI_PRED_LIST_0
        meCandidateArr[meCand].refIdxL0 = 0;
        meCandidateArr[meCand].refIdxL1 = 0;
        meCandidateArr[meCand].ref0List = 0;
        meCandidateArr[meCand].ref1List = 0;

        std::memset(totalMeCnt, 0, sizeof(totalMeCnt));
        totalMeCnt[meBlock] = 1;   // one candidate at me_block_offset
        meMvArray[meBlock * ctx.maxRefs] = pipeline::Mv2{};
        meMvArray[meBlock * ctx.maxRefs].x = 0;
        meMvArray[meBlock * ctx.maxRefs].y = 0;
    }
    // blk/pd0Best are set per-test.
    pipeline::mdc::EncodeBlockBlk blk{};
    std::uint32_t pd0Best[8]{};

    void setBlk() {
        blk = pipeline::mdc::EncodeBlockBlk{};
        blk.mds_idx = 3;
        blk.qindex = 100;
        ctx.blk_ptr = &blk;
        ctx.pd0_mds0_best_cost = pd0Best;
        std::memset(pd0Best, 0, sizeof(pd0Best));
    }
};

// compute_lpd0_cost_inter: a single zero-MV candidate, fallback path is not
// taken (best_cost is bounded by the real vf cost).
TEST_CASE("computeLpd0CostInter: one zero-MV candidate writes cost + pd0 best") {
    InterFixture f;
    f.init(entropy::BLOCK_32X32, true, true);
    f.setBlk();

    pipeline::mdc::computeLpd0CostInter(&f.ctx, f.srcPic);

    CHECK(f.blk.cost != 0);
    CHECK(f.pd0Best[3] != 0);
}

// compute_lpd0_cost_inter: zero-candidate SB falls back to the LAST zero-MV.
TEST_CASE("computeLpd0CostInter: zero candidates falls back to the LAST zero-MV") {
    InterFixture f;
    f.init(entropy::BLOCK_32X32, true, true);
    // Zero every candidate slot (the port reads total_me_candidate_index[meBlock]).
    for (std::size_t i = 0; i < std::size(f.totalMeCnt); ++i) f.totalMeCnt[i] = 0;
    f.setBlk();

    pipeline::mdc::computeLpd0CostInter(&f.ctx, f.srcPic);

    // The fallback computed a real (zero-MV last-frame) cost.
    CHECK(f.blk.cost != 0);
    CHECK(f.pd0Best[3] != 0);
}
