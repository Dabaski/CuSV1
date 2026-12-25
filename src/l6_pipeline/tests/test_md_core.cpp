// A4C tests: the product_coding_loop.c remainder (fast loops, ME searches,
// PME, ref pruning, inverse-recon) + the md_process.c tail. Independent
// oracles throughout: the variance dispatch against test-side variance
// transcriptions, the fast-loop cost flows against hand-computed RDCOST
// values, the stage walks over enumerated candidate counts and cost
// orderings (ties included), the search ladders against brute-force
// full-search replicas, and the recon chains against the landed l3
// transforms.
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <amvp.h>
#include <md_core.h>
#include <motion.h>
#include <picops.h>
#include <subpel.h>
#include <transform_hbd.h>

#include <algorithm>

namespace mdc = pipeline::mdc;
namespace amvp = motion::amvp;
namespace picops = pipeline::picops;

namespace {

// The 8-bit variance transcription oracle (C_DEFAULT/variance.c VAR(W,H)
// shape): sse + sum over the a/b window, return = sse - sum*sum/area with
// the truncating division.
struct VarOracle {
    std::uint32_t sse;
    std::uint32_t variance(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride, int w, int h) {
        std::int32_t sum = 0;
        std::uint64_t sq = 0;
        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                const std::int32_t d = static_cast<std::int32_t>(a[r * aStride + c]) -
                    static_cast<std::int32_t>(b[r * bStride + c]);
                sum += d;
                sq += static_cast<std::uint64_t>(d) * static_cast<std::uint64_t>(d);
            }
        }
        sse = static_cast<std::uint32_t>(sq);
        return sse - static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (w * h));
    }
};

}  // namespace

// trip 1: the mefn vf dispatch (av1me.h:57-69 AomVarianceFnPtr.svf/vf) - the
// bsize -> (W, H) mapping. Oracle: the test-side VAR transcription at the
// dims each BlockSize names.
TEST_CASE("l6 mdc mefnVf dispatches bsize to the right-dim variance") {
    VarOracle o;
    std::uint8_t a[128 * 128];
    std::uint8_t b[128 * 128];
    for (int i = 0; i < 128 * 128; ++i) {
        a[i] = static_cast<std::uint8_t>(i * 5 + 3);
        b[i] = static_cast<std::uint8_t>(i * 3 + 11);
    }
    struct Case {
        entropy::BlockSize bsize;
        int w;
        int h;
    };
    const Case cases[] = {
        {entropy::BLOCK_4X4, 4, 4},     {entropy::BLOCK_8X8, 8, 8},     {entropy::BLOCK_16X16, 16, 16},
        {entropy::BLOCK_32X32, 32, 32}, {entropy::BLOCK_8X16, 8, 16},   {entropy::BLOCK_16X8, 16, 8},
        {entropy::BLOCK_4X8, 4, 8},     {entropy::BLOCK_8X4, 8, 4},     {entropy::BLOCK_32X64, 32, 64},
        {entropy::BLOCK_64X32, 64, 32}, {entropy::BLOCK_4X16, 4, 16},   {entropy::BLOCK_16X4, 16, 4},
        {entropy::BLOCK_8X32, 8, 32},   {entropy::BLOCK_32X8, 32, 8},   {entropy::BLOCK_16X64, 16, 64},
        {entropy::BLOCK_64X16, 64, 16},
    };
    for (const Case& tc : cases) {
        mdc::VarianceFn vf = mdc::mefnVf(tc.bsize);
        REQUIRE(vf != nullptr);
        std::uint32_t sse = 0;
        const std::uint32_t got = vf(a, 128, b, 128, &sse);
        const std::uint32_t want = o.variance(a, 128, b, 128, tc.w, tc.h);
        CHECK(sse == o.sse);
        CHECK_MESSAGE(got == want, "bsize dispatch dims wrong");
    }
}

// Stub prediction / fast-cost callables: record which table slot fired.
namespace {
int g_pred_calls[2];
l16_rdo::PredictionMode g_pred_mode_seen[2];
void predIntra(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx;
    g_pred_calls[0]++;
    g_pred_mode_seen[0] = bf.cand->mode;
}
void predInter(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx;
    g_pred_calls[1]++;
    g_pred_mode_seen[1] = bf.cand->mode;
}
std::uint64_t fastCostIntra(mdc::FlCtx& ctx, mdc::MdCandBf& bf, std::uint64_t lambda, std::uint64_t dist) {
    (void)ctx;
    (void)bf;
    (void)lambda;
    return dist + 1000;  // a recognizable intra signature
}
std::uint64_t fastCostInter(mdc::FlCtx& ctx, mdc::MdCandBf& bf, std::uint64_t lambda, std::uint64_t dist) {
    (void)ctx;
    (void)bf;
    (void)lambda;
    return dist + 2000;  // a recognizable inter signature
}
}  // namespace

// trip 2: fast_loop_core_pd0 (product_coding_loop.c:966-:979): prediction
// via the pd0 table slot selected by is_inter_mode, then the variance at
// (cu_origin, input_origin) written to *fast_cost.
TEST_CASE("l6 mdc fastLoopCorePd0 predicts through the mode slot and stores the variance") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predIntra;
    ctx.predTable[1] = predInter;
    g_pred_calls[0] = g_pred_calls[1] = 0;

    std::uint8_t src[16 * 16];
    std::uint8_t predBuf[16 * 16];
    for (int i = 0; i < 256; ++i) {
        src[i] = static_cast<std::uint8_t>(i * 7 + 1);
        predBuf[i] = static_cast<std::uint8_t>(i * 5 + 2);
    }
    mdc::PicBuf input{};
    input.buf = src;
    input.stride = 16;
    mdc::PicBuf predP{};
    predP.buf = predBuf;
    predP.stride = 16;

    std::uint64_t fast_cost = 0xDEADBEEF;
    mdc::MdCand cand{};
    cand.mode = l16_rdo::PAETH_PRED;  // intra -> table slot 0
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predP;
    bf.fast_cost = &fast_cost;

    mdc::fastLoopCorePd0(&bf, &ctx, input, 5 * 16 + 3, 2 * 16 + 1);

    CHECK(g_pred_calls[0] == 1);
    CHECK(g_pred_calls[1] == 0);
    // The variance is taken at cu_origin (pred) vs input_origin (src).
    VarOracle o;
    const std::uint32_t want = o.variance(predBuf + 2 * 16 + 1, 16, src + 5 * 16 + 3, 16, 8, 8);
    CHECK(fast_cost == want);
}

// trip 3: fast_loop_core_light_pd1 (product_coding_loop.c:981-:1038). The
// three decision gates over poisoned carriers: (a) the cand-elimination
// intra skip (best_dist < th with the DC/non-DC th fold), (b) the
// distortion-cost early exit (RDCOST(lambda, 0, dist<<4) > mds0_best_cost),
// (c) the fast-cost write (shut_fast_rate -> raw dist; else the mode-slot
// fast-cost fn). RDCOST(rd_cost.h:36-38) at rate 0 = dist << RDDIV_BITS(7).
TEST_CASE("l6 mdc fastLoopCoreLightPd1 runs the elimination and early-exit gates") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predIntra;
    ctx.predTable[1] = predInter;
    ctx.fastCostTable[0] = fastCostIntra;
    ctx.fastCostTable[1] = fastCostInter;
    ctx.full_lambda_md[0] = 100;
    g_pred_calls[0] = g_pred_calls[1] = 0;

    std::uint8_t src[16 * 16];
    std::uint8_t predBuf[16 * 16];
    for (int i = 0; i < 256; ++i) {
        src[i] = static_cast<std::uint8_t>(i * 7 + 1);
        predBuf[i] = static_cast<std::uint8_t>(i * 5 + 2);
    }
    mdc::PicBuf input{};
    input.buf = src;
    input.stride = 16;
    mdc::PicBuf predP{};
    predP.buf = predBuf;
    predP.stride = 16;

    // A best-buffer carrying a known luma_fast_dist.
    std::uint64_t best_cost_slot = 0;
    mdc::MdCand best_cand{};
    best_cand.mode = l16_rdo::PAETH_PRED;
    mdc::MdCandBf best_bf{};
    best_bf.cand = &best_cand;
    best_bf.fast_cost = &best_cost_slot;
    best_bf.luma_fast_dist = 10;
    mdc::MdCandBf* bufs[2] = {&best_bf, nullptr};
    ctx.cand_bf_ptr_array = bufs;
    ctx.mds0_best_idx = 0;

    // (a) elimination: intra candidate, elim enabled, best_dist 10 < th.
    // th = dc_only_th(=5) * area(64) = 320 -> skip fires. The elimination
    // gate sits inside `mds0_best_cost != ~0`, so seed a finite best cost.
    ctx.cand_elim_enabled = 1;
    ctx.dc_only_th = 5;
    ctx.skip_dc_th = 3;
    ctx.mds0_best_cost = 1000000000000ull;

    std::uint64_t fast_cost = 12345;
    mdc::MdCand cand{};
    cand.mode = l16_rdo::V_PRED;  // intra, non-DC -> dc_only_th path
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predP;
    bf.fast_cost = &fast_cost;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(fast_cost == mdc::kMaxModeCost);
    CHECK(g_pred_calls[0] == 0);  // skipped before prediction
    // DC candidate uses skip_dc_th instead: th = 3*64 = 192 > 10 -> skip.
    cand.mode = l16_rdo::DC_PRED;
    fast_cost = 12345;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(fast_cost == mdc::kMaxModeCost);
    // th = 0 -> no elimination (10 < 0 false); the prediction + variance
    // path runs.
    ctx.dc_only_th = 0;
    cand.mode = l16_rdo::V_PRED;
    fast_cost = 12345;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(g_pred_calls[0] == 1);
    VarOracle o;
    const std::uint32_t var = o.variance(predBuf, 16, src, 16, 8, 8);
    // (b) early exit: distortion_cost = RDCOST(100, 0, var<<4) = var<<11.
    const std::uint64_t dist_cost = static_cast<std::uint64_t>(var) << 11;
    ctx.mds0_best_cost = dist_cost - 1;
    fast_cost = 12345;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(fast_cost == mdc::kMaxModeCost);
    // (c) shut_fast_rate: fast_cost = luma_fast_dist = var << 4. The ~0
    // best cost silences both gates.
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    ctx.shut_fast_rate = 1;
    fast_cost = 12345;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4));
    CHECK(bf.fast_luma_rate == 0);
    CHECK(bf.fast_chroma_rate == 0);
    CHECK(bf.full_dist == o.sse);
    // (d) the fast-cost table: intra slot with the shifted dist.
    ctx.shut_fast_rate = 0;
    fast_cost = 12345;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 1000);
    // inter candidate routes to the inter slot.
    cand.mode = l16_rdo::NEARESTMV;
    fast_cost = 12345;
    g_pred_calls[1] = 0;
    mdc::fastLoopCoreLightPd1(&bf, &ctx, input, 0);
    CHECK(g_pred_calls[1] == 1);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 2000);
}

// OBMC stubs: the threaded walls (svt_aom_obmc_motion_mode_allowed +
// svt_aom_inter_pu_prediction_av1_obmc). The prediction stub repaints the
// pred buffer so the OBMC variance differs from the simple-translation one.
namespace {
int g_obmc_pred_calls = 0;
bool g_obmc_allowed = true;
int g_last_motion_mode = 1;  // OBMC_CAUSAL
bool obmcAllowedStub(const mdc::FlCtx& ctx, const mdc::MdCand& cand) {
    (void)ctx;
    (void)cand;
    return g_obmc_allowed;
}
int motionModeAllowedStub(const mdc::FlCtx& ctx, const mdc::MdCand& cand) {
    (void)ctx;
    (void)cand;
    return g_last_motion_mode;
}
void obmcPredStub(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx;
    // Repaint the 8x8 pred block at the origin with zeros so the OBMC
    // variance differs from the simple-translation one.
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) bf.pred.buf[r * bf.pred.stride + c] = 0;
    g_obmc_pred_calls++;
}
}  // namespace

// trip 4: obmc_trans_face_off (product_coding_loop.c:1040-:1136). The
// face-off: save the simple-translation results, derive the OBMC rate
// (fast_luma_rate + num_obmc - num_translation), predict via the OBMC
// driver, re-measure, cost = RDCOST(full_lambda, luma+chroma, dist<<4),
// keep OBMC when cheaper else restore + valid_luma_pred = 0.
TEST_CASE("l6 mdc obmcTransFaceOff keeps the cheaper motion mode") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.full_lambda_md[0] = 100;
    ctx.obmcPredFn = obmcPredStub;
    ctx.obmcAllowedFn = obmcAllowedStub;
    ctx.motionModeAllowedFn = motionModeAllowedStub;
    // motion_mode_fac_bits1[8X8] = {10 translation, 25 obmc} (row bsize).
    std::int32_t fac1[entropy::BLOCK_SIZES_ALL * 2] = {};
    fac1[entropy::BLOCK_8X8 * 2 + 0] = 10;
    fac1[entropy::BLOCK_8X8 * 2 + 1] = 25;
    ctx.motionModeFacBits1 = fac1;

    std::uint8_t src[16 * 16];
    std::uint8_t predBuf[16 * 16];
    for (int i = 0; i < 256; ++i) {
        src[i] = static_cast<std::uint8_t>(i * 7 + 1);
        predBuf[i] = static_cast<std::uint8_t>(i * 5 + 2);
    }
    mdc::PicBuf input{};
    input.buf = src;
    input.stride = 16;
    mdc::PicBuf predP{};
    predP.buf = predBuf;
    predP.stride = 16;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::NEARESTMV;  // single-ref inter
    cand.ref_frame[0] = amvp::kLastFrame;
    cand.ref_frame[1] = amvp::kNoneFrame;
    cand.motion_mode = mdc::kSimpleTranslation;
    cand.is_interintra_used = 0;
    std::uint64_t fast_cost = 5000000;
    std::uint64_t full_cost = 0;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predP;
    bf.fast_cost = &fast_cost;
    bf.full_cost = &full_cost;
    bf.fast_luma_rate = 100;
    bf.fast_chroma_rate = 7;
    bf.luma_fast_dist = 0;
    bf.valid_luma_pred = 0;

    VarOracle o;
    // Scenario 1: the OBMC prediction zeroes the pred block, so the OBMC
    // distortion is huge while the seeded simple cost is 1 -> OBMC loses
    // and the simple-translation results restore.
    fast_cost = 1;
    g_obmc_pred_calls = 0;
    mdc::obmcTransFaceOff(&bf, &ctx, input, 0);
    CHECK(g_obmc_pred_calls == 1);
    CHECK(cand.motion_mode == mdc::kSimpleTranslation);  // restored
    CHECK(fast_cost == 1);                               // restored
    CHECK(bf.fast_luma_rate == 100);
    CHECK(bf.fast_chroma_rate == 7);
    CHECK(bf.valid_luma_pred == 0);

    // Scenario 2: OBMC wins. The pred block is src ^ 1 (a known distortion),
    // the simple cost is seeded far above the zeroed-pred OBMC cost.
    for (int i = 0; i < 256; ++i) predBuf[i] = static_cast<std::uint8_t>(src[i] ^ 1);
    fast_cost = 0xFFFFFFFFFFFFFFFFull;
    bf.fast_luma_rate = 100;
    bf.valid_luma_pred = 0;
    mdc::obmcTransFaceOff(&bf, &ctx, input, 0);
    CHECK(cand.motion_mode == mdc::kObmcCausal);
    CHECK(bf.valid_luma_pred == 1);
    CHECK(bf.fast_luma_rate == 115);  // 100 + 25 - 10
    CHECK(g_obmc_pred_calls == 2);
    // fast_cost = RDCOST(100, 115 + 7, dObmc<<4); the zeroed OBMC pred vs
    // src gives dObmc = sum((src-128... the population variance of src)).
    const std::uint32_t dObmc = o.variance(predBuf, 16, src, 16, 8, 8);  // pred is zeros now
    const std::uint64_t rate = 115 + 7;
    const std::uint64_t want = (static_cast<std::uint64_t>((rate * 100 + 256)) >> 9) +
        (static_cast<std::uint64_t>(dObmc) << 4) * 128;
    CHECK(fast_cost == want);
}

// trip 5: fast_loop_core (product_coding_loop.c:1209-:1293). The hadamard
// vs variance distortion paths, the mds0 pruning gates (per-class and
// global), the fast cost, valid_luma_pred, the obmc hand-off and the
// full-cost init.
TEST_CASE("l6 mdc fastLoopCore routes hadamard and variance and prunes") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predIntra;
    ctx.predTable[1] = predInter;
    ctx.fastCostTable[0] = fastCostIntra;
    ctx.fastCostTable[1] = fastCostInter;
    ctx.full_lambda_md[0] = 100;
    g_pred_calls[0] = g_pred_calls[1] = 0;

    std::uint8_t src[16 * 16];
    std::uint8_t predBuf[16 * 16];
    for (int i = 0; i < 256; ++i) {
        src[i] = static_cast<std::uint8_t>(i * 7 + 1);
        predBuf[i] = static_cast<std::uint8_t>(i * 5 + 2);
    }
    mdc::PicBuf input{};
    input.buf = src;
    input.stride = 16;
    mdc::PicBuf predP{};
    predP.buf = predBuf;
    predP.stride = 16;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    std::uint64_t fast_cost = 12345;
    std::uint64_t full_cost = 999;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predP;
    bf.fast_cost = &fast_cost;
    bf.full_cost = &full_cost;

    // (a) the variance path (mds0_use_hadamard_blk = 0), pruning off.
    ctx.mds0_use_hadamard_blk = 0;
    ctx.pruning_method_th = 0;
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    ctx.shut_fast_rate = 0;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    VarOracle o;
    const std::uint32_t var = o.variance(predBuf, 16, src, 16, 8, 8);
    CHECK(g_pred_calls[0] == 1);
    CHECK(bf.luma_fast_dist == var);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 1000);
    CHECK(bf.valid_luma_pred == 1);
    CHECK(full_cost == fast_cost);

    // (b) the hadamard path: the satd from the landed hadamardPath on the
    // same buffers is the luma_fast_dist.
    ctx.mds0_use_hadamard_blk = 1;
    std::vector<std::int16_t> residual(16 * 16);
    std::vector<std::int32_t> coeff(1024);
    bf.residual.buf = reinterpret_cast<std::uint8_t*>(residual.data());
    bf.residual.stride = 16;
    ctx.txCoeffBuf = coeff.data();
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    std::uint32_t satd_ref = 0;
    pipeline::hadamardPath(src, 16, 0, predBuf, 16, residual.data(), 16, coeff.data(), entropy::BLOCK_8X8, false,
                           &satd_ref);
    CHECK(bf.luma_fast_dist == satd_ref);
    CHECK(fast_cost == (static_cast<std::uint64_t>(satd_ref) << 4) + 1000);

    // (c) the global pruning gate (branch B: pruning_method_th == ~0).
    ctx.mds0_use_hadamard_blk = 0;
    ctx.pruning_method_th = 0xFF;
    ctx.pd_pass = 1;
    ctx.dist_to_cost_th = 50;
    ctx.mds0_best_cost = 1000;
    fast_cost = 12345;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    CHECK(fast_cost == mdc::kMaxModeCost);
    // The distortion cost is var*2048: (100*(var*2048 - 1000)) must exceed
    // 1000*50 for the prune; prove the non-prune side by lifting the best
    // cost above it.
    ctx.mds0_best_cost = static_cast<std::uint64_t>(var) * 2048;
    fast_cost = 12345;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 1000);

    // (d) the per-class gate (branch A): pruning_method_th = 1 and the
    // min me/pme distortion over area above it.
    ctx.pruning_method_th = 1;
    ctx.md_me_dist = 8000;
    ctx.md_pme_dist = 9000;  // min 8000/64 = 125 > 1
    ctx.per_class_dist_to_cost_th[0] = 50;
    ctx.mds0_best_cost_per_class[0] = 1000;
    ctx.mds0_best_cost = static_cast<std::uint64_t>(var) * 2048;  // no global prune
    fast_cost = 12345;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    CHECK(fast_cost == mdc::kMaxModeCost);
    // The class gate passes when the best per-class cost is ~0.
    ctx.mds0_best_cost_per_class[0] = 0xFFFFFFFFFFFFFFFFull;
    fast_cost = 12345;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 1000);

    // (e) the obmc hand-off: obmc_ctrls.enabled && trans_face_off == 1
    // routes into obmc_trans_face_off (the stub counts).
    ctx.obmc_enabled = 1;
    ctx.obmc_trans_face_off = 1;
    ctx.obmcAllowedFn = obmcAllowedStub;
    ctx.motionModeAllowedFn = motionModeAllowedStub;
    ctx.obmcPredFn = obmcPredStub;
    std::int32_t fac1[entropy::BLOCK_SIZES_ALL * 2] = {};
    fac1[entropy::BLOCK_8X8 * 2 + 0] = 10;
    fac1[entropy::BLOCK_8X8 * 2 + 1] = 25;
    ctx.motionModeFacBits1 = fac1;
    cand.mode = l16_rdo::NEARESTMV;
    cand.ref_frame[0] = amvp::kLastFrame;
    cand.ref_frame[1] = amvp::kNoneFrame;
    cand.motion_mode = mdc::kSimpleTranslation;
    cand.is_interintra_used = 0;
    g_obmc_pred_calls = 0;
    mdc::fastLoopCore(&bf, &ctx, input, 0);
    CHECK(g_obmc_pred_calls == 1);
    // The zeroed OBMC pred loses to the simple cost here -> restore. The
    // mode slot is INTER (NEARESTMV) so the fast-cost signature is +2000.
    CHECK(cand.motion_mode == mdc::kSimpleTranslation);
    CHECK(fast_cost == (static_cast<std::uint64_t>(var) << 4) + 2000);
    CHECK(full_cost == fast_cost);
}

// trip 6: process_cand_itr (product_coding_loop.c:1500-:1580) - the MDS0
// iteration gate over the three ctrl combinations and the two iterations.
// The sentinel FILTER_INTRA_MODES = 5 (l16 rate_est); FILTER_DC_PRED = 0.
TEST_CASE("l6 mdc processCandItr gates the three itr-0 ctrl combinations") {
    mdc::FlCtx ctx{};
    mdc::MdCand cand{};
    std::vector<std::uint64_t> reg(13, 0xFFFFFFFFFFFFFFFFull);

    // (i) reduce_filter_intra + any skip_angular: regular only at itr 0.
    ctx.reduce_filter_intra = 1;
    ctx.skip_angular_delta1_th = 10;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = -1;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;  // FILTER_INTRA_MODES sentinel
    CHECK(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
    cand.angle_delta_y = 2;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 1;  // a filter mode
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));

    // (ii) angular only (reduce_filter_intra off): regular + filter pass,
    // angular rejected.
    ctx.reduce_filter_intra = 0;
    cand.angle_delta_y = 1;
    cand.filter_intra_mode = 5;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
    cand.angle_delta_y = 0;
    CHECK(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
    cand.filter_intra_mode = 2;
    CHECK(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));

    // (iii) reduce_filter_intra only (no angular ths): regular + angular
    // pass, filter rejected.
    ctx.skip_angular_delta1_th = -1;
    ctx.reduce_filter_intra = 1;
    cand.angle_delta_y = 3;
    cand.filter_intra_mode = 5;
    CHECK(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 4;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 0, l16_rdo::DC_PRED, 1000, reg.data()));
}

TEST_CASE("l6 mdc processCandItr gates itr 1 and the angular cost bands") {
    mdc::FlCtx ctx{};
    mdc::MdCand cand{};
    std::vector<std::uint64_t> reg(13, 0xFFFFFFFFFFFFFFFFull);

    // (iv) reduce_filter_intra + angular: itr 1 evals angular + filter,
    // rejects the regular candidate.
    ctx.reduce_filter_intra = 1;
    ctx.skip_angular_delta1_th = 10;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = -1;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::DC_PRED, 1000, reg.data()));
    // Angular candidate survives the shape gate, then the cost band: the
    // best_reg mode differs -> the |delta|=1 band applies. reg_cost for the
    // mode is 2000, best 1000 -> (2000-1000)*100 = 100000 > 10*1000 ->
    // reject.
    cand.mode = l16_rdo::V_PRED;
    cand.angle_delta_y = 1;
    reg[l16_rdo::V_PRED] = 2000;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    // Lift the th: (100000 <= 100*1000) -> accept.
    ctx.skip_angular_delta1_th = 100;
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    // Same parent mode -> no band check at all.
    ctx.skip_angular_delta1_th = 10;
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::V_PRED, 1000, reg.data()));
    // The |delta|=2 band: th1 is set but does not gate a delta-2
    // candidate; the th2 band decides.
    cand.angle_delta_y = 2;
    reg[l16_rdo::V_PRED] = 2000;
    ctx.skip_angular_delta2_th = -1;
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    ctx.skip_angular_delta2_th = 5;  // 100000 > 5*1000 -> reject
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    ctx.skip_angular_delta2_th = 100;  // 100000 <= 100*1000 -> accept
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    // The |delta|=3 band uses th3.
    cand.angle_delta_y = 3;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = 5;  // 100000 > 5*1000 -> reject
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    ctx.skip_angular_delta3_th = 100;
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));

    // (v) itr 1 filter candidates: FILTER_DC_PRED always tested; the others
    // only when fimode_to_intramode[fm] == best_reg_intra_mode.
    ctx.reduce_filter_intra = 0;
    ctx.skip_angular_delta1_th = -1;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = -1;
    ctx.reduce_filter_intra = 1;  // the filter-only branch
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 0;  // FILTER_DC_PRED
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::SMOOTH_PRED, 1000, reg.data()));
    cand.filter_intra_mode = 1;  // FILTER_V_PRED -> fimode_to_intramode[1] = V_PRED
    CHECK(mdc::processCandItr(ctx, cand, 1, l16_rdo::V_PRED, 1000, reg.data()));
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::H_PRED, 1000, reg.data()));
    // The regular candidate at itr 1 with reduce-only: filter sentinel
    // candidates are rejected.
    cand.filter_intra_mode = 5;
    CHECK_FALSE(mdc::processCandItr(ctx, cand, 1, l16_rdo::V_PRED, 1000, reg.data()));
}

// Mode-indexed stubs: the prediction stub fills the 8x8 pred block with
// (i + mode) & 0xFF so the variance (the pd0 cost) is mode-dependent and
// oracle-computable; the fast-cost stubs give mode-indexed signatures.
namespace {
void predFillByMode(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx;
    const std::uint8_t m = static_cast<std::uint8_t>(bf.cand->mode);
    // A mode-dependent SHAPE (not a shift): variance varies with the mode.
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            bf.pred.buf[r * bf.pred.stride + c] =
                static_cast<std::uint8_t>((r * bf.pred.stride + c) * (m + 1) & 0xFF);
}
std::uint64_t fastCostByMode(mdc::FlCtx& ctx, mdc::MdCandBf& bf, std::uint64_t lambda, std::uint64_t dist) {
    (void)ctx;
    (void)lambda;
    (void)dist;
    return 1000u * (static_cast<unsigned>(bf.cand->mode) + 1) + 7;
}
}  // namespace

// trip 7: md_stage_0_pd0 (product_coding_loop.c:1448-:1464) - the two-slot
// ping-pong: the buffer flips only when a new best appears; ties keep the
// earlier buffer. The pd0 cost IS the variance (fast_loop_core_pd0 writes
// the variance straight into *fast_cost).
TEST_CASE("l6 mdc mdStage0Pd0 ping-pongs the buffers on new bests only") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predFillByMode;
    ctx.predTable[1] = predFillByMode;
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;

    std::uint8_t srcBuf[16 * 16] = {};
    mdc::PicBuf input{};
    input.buf = srcBuf;
    input.stride = 16;
    std::uint8_t predStorage[16 * 16] = {};
    mdc::PicBuf predP{};
    predP.buf = predStorage;
    predP.stride = 16;

    VarOracle o;
    // The per-mode variance of the stub-filled block vs the zero source.
    // The stub writes the strided 8x8 window (r*stride + c), so the
    // scratch replicates that layout, not a contiguous 64-run.
    const int kModes[3] = {l16_rdo::DC_PRED, l16_rdo::H_PRED, l16_rdo::PAETH_PRED};
    std::uint8_t scratch[16 * 16] = {};
    std::uint64_t wantVar[3];
    for (int k = 0; k < 3; ++k) {
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                scratch[r * 16 + c] = static_cast<std::uint8_t>((r * 16 + c) * (kModes[k] + 1) & 0xFF);
        wantVar[k] = o.variance(scratch, 16, srcBuf, 16, 8, 8);
    }
    REQUIRE(wantVar[0] != wantVar[1]);
    REQUIRE(wantVar[1] != wantVar[2]);

    mdc::MdCand cands[3]{};
    cands[0].mode = static_cast<l16_rdo::PredictionMode>(kModes[0]);
    cands[1].mode = static_cast<l16_rdo::PredictionMode>(kModes[1]);
    cands[2].mode = static_cast<l16_rdo::PredictionMode>(kModes[2]);
    std::uint64_t costs[3] = {};
    mdc::MdCandBf bufs[2];
    for (int i = 0; i < 2; ++i) {
        bufs[i].cand = nullptr;
        bufs[i].pred = predP;
        bufs[i].fast_cost = &costs[i];
        bufs[i].full_cost = &costs[i];
    }
    mdc::MdCandBf* ptrs[2] = {&bufs[0], &bufs[1]};
    ctx.cand_bf_ptr_array = ptrs;

    mdc::mdStage0Pd0(&ctx, input, 0, 0, cands, 3);
    // cand0 (wantVar0) wins at buf0 and flips; cand1 (wantVar1) compares
    // against wantVar0; cand2 lands in the other slot. The winner is the
    // candidate whose variance is smallest.
    const int best_k = wantVar[0] < wantVar[1] ? (wantVar[0] < wantVar[2] ? 0 : 2)
                                               : (wantVar[1] < wantVar[2] ? 1 : 2);
    const std::uint64_t best_cost = wantVar[best_k];
    CHECK(ctx.mds0_best_cost == best_cost);
    CHECK(ctx.mds0_best_idx == (best_k == 0 ? 0 : 1));
    // The last candidate processed (index 2) sits in the slot NOT flipped
    // by the best: the flip only happened on new bests.
    CHECK((bufs[0].cand == &cands[2] || bufs[1].cand == &cands[2]));

    // Tie case: two candidates with the same mode produce equal variances;
    // the second does not steal the best (strict <).
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    cands[1].mode = cands[0].mode;
    mdc::mdStage0Pd0(&ctx, input, 0, 0, cands, 2);
    CHECK(ctx.mds0_best_cost == wantVar[0]);
    CHECK(ctx.mds0_best_idx == 0);
}

// trip 8: md_stage_0_light_pd1 (product_coding_loop.c:1466-:1498) - the
// interp-filter default (SWITCHABLE -> 0, else the broadcast pair), the
// mds_do_chroma write and the same ping-pong over light-PD1 costs
// (shut_fast_rate -> the variance << 4).
TEST_CASE("l6 mdc mdStage0LightPd1 seeds interp filters and walks the slots") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predFillByMode;
    ctx.predTable[1] = predFillByMode;
    ctx.fastCostTable[0] = fastCostByMode;
    ctx.fastCostTable[1] = fastCostByMode;
    ctx.shut_fast_rate = 1;
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;

    std::uint8_t srcBuf[16 * 16] = {};
    mdc::PicBuf input{};
    input.buf = srcBuf;
    input.stride = 16;
    std::uint8_t predStorage[16 * 16] = {};
    mdc::PicBuf predP{};
    predP.buf = predStorage;
    predP.stride = 16;

    VarOracle o;
    std::uint8_t scratch[16 * 16] = {};
    const int kModes[2] = {l16_rdo::DC_PRED, l16_rdo::H_PRED};
    std::uint64_t wantVar[2];
    for (int k = 0; k < 2; ++k) {
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                scratch[r * 16 + c] = static_cast<std::uint8_t>((r * 16 + c) * (kModes[k] + 1) & 0xFF);
        wantVar[k] = o.variance(scratch, 16, srcBuf, 16, 8, 8);
    }

    mdc::MdCand cands[2]{};
    cands[0].mode = static_cast<l16_rdo::PredictionMode>(kModes[0]);
    cands[1].mode = static_cast<l16_rdo::PredictionMode>(kModes[1]);
    std::uint64_t costs[2] = {};
    mdc::MdCandBf bufs[2];
    for (int i = 0; i < 2; ++i) {
        bufs[i].cand = nullptr;
        bufs[i].pred = predP;
        bufs[i].fast_cost = &costs[i];
        bufs[i].full_cost = &costs[i];
    }
    mdc::MdCandBf* ptrs[2] = {&bufs[0], &bufs[1]};

    // SWITCHABLE (= 4) -> the 0 default.
    mdc::mdStage0LightPd1(&ctx, ptrs, cands, 2, input, 0, mdc::kSwitchable);
    CHECK(ctx.mds_do_chroma == 0);
    CHECK(cands[0].interp_filters == 0);
    CHECK(cands[1].interp_filters == 0);
    CHECK(cands[0].tx_depth == 0);
    CHECK(ctx.mds0_best_cost == (wantVar[0] < wantVar[1] ? wantVar[0] << 4 : wantVar[1] << 4));
    CHECK(ctx.mds0_best_idx == (wantVar[0] < wantVar[1] ? 0 : 1));

    // A fixed filter broadcasts to the packed pair.
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    mdc::mdStage0LightPd1(&ctx, ptrs, cands, 2, input, 0, mdc::kEighttapRegular);
    CHECK(cands[0].interp_filters == mdc::av1BroadcastInterpFilter(mdc::kEighttapRegular));
}

// trip 9: md_stage_0 (product_coding_loop.c:1582-:1714) - the iterated
// class-filtered walk: the regular-cost tracking, the prune_using_best_mode
// skips, the buffer rotation over max_buffers, the mds1 count clamp and the
// MAX_CU_COST scratch poison.
TEST_CASE("l6 mdc mdStage0 walks two iterations with the class filter and poisons the scratch") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predFillByMode;
    ctx.predTable[1] = predFillByMode;
    ctx.fastCostTable[0] = fastCostByMode;
    ctx.fastCostTable[1] = fastCostByMode;
    ctx.shut_fast_rate = 1;
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    for (int i = 0; i < 5; ++i) ctx.mds0_best_cost_per_class[i] = 0xFFFFFFFFFFFFFFFFull;
    ctx.target_class = 0;
    ctx.reduce_filter_intra = 1;  // -> tot_itr = 2
    ctx.skip_angular_delta1_th = -1;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = -1;
    ctx.prune_using_best_mode = 0;
    ctx.ifs_level = 1;  // IFS_MDS0 -> mds_do_ifs = 1

    std::uint8_t srcBuf[16 * 16] = {};
    mdc::PicBuf input{};
    input.buf = srcBuf;
    input.stride = 16;
    std::uint8_t predStorage[3][16 * 16];
    std::memset(predStorage, 0, sizeof(predStorage));

    VarOracle o;
    std::uint8_t scratch[16 * 16] = {};
    const int kModes[3] = {l16_rdo::DC_PRED, l16_rdo::H_PRED, l16_rdo::PAETH_PRED};
    std::uint64_t wantVar[3];
    for (int k = 0; k < 3; ++k) {
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                scratch[r * 16 + c] = static_cast<std::uint8_t>((r * 16 + c) * (kModes[k] + 1) & 0xFF);
        wantVar[k] = o.variance(scratch, 16, srcBuf, 16, 8, 8);
    }
    REQUIRE(wantVar[0] < wantVar[1]);
    REQUIRE(wantVar[1] < wantVar[2]);

    mdc::MdCand cands[4]{};
    cands[0].mode = l16_rdo::DC_PRED;
    cands[0].cand_class = 0;
    cands[0].filter_intra_mode = 5;  // FILTER_INTRA_MODES: a regular candidate
    cands[1].mode = l16_rdo::H_PRED;
    cands[1].cand_class = 0;
    cands[1].filter_intra_mode = 5;
    cands[2].mode = l16_rdo::V_PRED;
    cands[2].cand_class = 1;  // filtered out by the class gate
    cands[2].filter_intra_mode = 5;
    cands[3].mode = l16_rdo::PAETH_PRED;
    cands[3].cand_class = 0;
    cands[3].filter_intra_mode = 5;

    std::uint64_t costs[3];
    mdc::MdCandBf bufs[3];
    for (int i = 0; i < 3; ++i) {
        bufs[i].cand = nullptr;
        bufs[i].pred.buf = predStorage[i];
        bufs[i].pred.stride = 16;
        bufs[i].fast_cost = &costs[i];
        bufs[i].full_cost = &costs[i];
        costs[i] = 777;  // a sentinel the walk must overwrite or leave
    }
    mdc::MdCandBf* ptrs[3] = {&bufs[0], &bufs[1], &bufs[2]};
    std::uint64_t fast_cost_array[3] = {};
    ctx.fast_cost_array = fast_cost_array;
    // The buffer costs share the ctx array in the reference (each buffer's
    // fast_cost points at its slot), so the selection reads the same
    // storage the fast loop writes.
    for (int i = 0; i < 3; ++i) {
        bufs[i].fast_cost = &fast_cost_array[i];
        bufs[i].full_cost = &costs[i];
    }

    ctx.md_stage_1_count[0] = 10;
    mdc::mdStage0(&ctx, ptrs, cands, 4, input, 0, 0, 3, 0, 0, mdc::kSwitchable);

    CHECK(ctx.mds_do_ifs == 1);
    // The walk processed cands 0, 1, 3 (the class-1 cand skipped): the best
    // is the smallest mode variance among them.
    CHECK(ctx.mds0_best_cost == wantVar[0] << 4);
    CHECK(ctx.mds0_best_class == 0);
    CHECK(ctx.mds0_best_class0_cost == wantVar[0] << 4);
    CHECK(ctx.mds0_best_cost_per_class[0] == wantVar[0] << 4);
    // md_stage_1_count clamped to the processed count.
    CHECK(ctx.md_stage_1_count[0] == 3);
    // The scratch buffer holds MAX_CU_COST at the highest-cost index: the
    // argmax over the three written costs.
    const std::uint64_t w[3] = {wantVar[0] << 4, wantVar[1] << 4, wantVar[2] << 4};
    const int argmax = w[0] > w[1] ? (w[0] > w[2] ? 0 : 2) : (w[1] > w[2] ? 1 : 2);
    CHECK(fast_cost_array[argmax] == mdc::kMaxCuCost);
    // The processed cands sit at the buffers the walk rotated through: the
    // last processed (PAETH) landed at the scratch slot.
    CHECK(bufs[argmax].cand == &cands[3]);
    // The class-1 candidate never ran (its variance never touched a cost).
    CHECK(costs[0] == w[0]);
    CHECK(costs[1] == w[1]);
    CHECK(costs[2] == w[2]);
}

TEST_CASE("l6 mdc mdStage0 pruneUsingBestMode skips H after V and smooth after DC") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.predTable[0] = predFillByMode;
    ctx.predTable[1] = predFillByMode;
    ctx.fastCostTable[0] = fastCostByMode;
    ctx.fastCostTable[1] = fastCostByMode;
    ctx.shut_fast_rate = 1;
    ctx.mds0_best_cost = 0xFFFFFFFFFFFFFFFFull;
    for (int i = 0; i < 5; ++i) ctx.mds0_best_cost_per_class[i] = 0xFFFFFFFFFFFFFFFFull;
    ctx.target_class = 0;
    ctx.reduce_filter_intra = 1;
    ctx.skip_angular_delta1_th = -1;
    ctx.skip_angular_delta2_th = -1;
    ctx.skip_angular_delta3_th = -1;
    ctx.prune_using_best_mode = 1;
    ctx.intra_mode_end = 12;

    std::uint8_t srcBuf[16 * 16] = {};
    mdc::PicBuf input{};
    input.buf = srcBuf;
    input.stride = 16;
    std::uint8_t predStorage[3][16 * 16];
    std::memset(predStorage, 0, sizeof(predStorage));

    mdc::MdCand cands[3]{};
    // Order: H first (best_reg starts INTRA_INVALID so H runs), then DC
    // (runs, becomes the best regular), then SMOOTH (skipped: best == DC).
    cands[0].mode = l16_rdo::H_PRED;
    cands[0].cand_class = 0;
    cands[0].filter_intra_mode = 5;
    cands[1].mode = l16_rdo::DC_PRED;
    cands[1].cand_class = 0;
    cands[1].filter_intra_mode = 5;
    cands[2].mode = l16_rdo::SMOOTH_PRED;
    cands[2].cand_class = 0;
    cands[2].filter_intra_mode = 5;

    std::uint64_t costs[3];
    mdc::MdCandBf bufs[3];
    for (int i = 0; i < 3; ++i) {
        bufs[i].cand = nullptr;
        bufs[i].pred.buf = predStorage[i];
        bufs[i].pred.stride = 16;
        bufs[i].full_cost = &costs[i];
    }
    mdc::MdCandBf* ptrs[3] = {&bufs[0], &bufs[1], &bufs[2]};
    std::uint64_t fast_cost_array[3] = {};
    ctx.fast_cost_array = fast_cost_array;
    for (int i = 0; i < 3; ++i) bufs[i].fast_cost = &fast_cost_array[i];
    ctx.md_stage_1_count[0] = 10;

    mdc::mdStage0(&ctx, ptrs, cands, 3, input, 0, 0, 3, 0, 0, mdc::kSwitchable);
    // Only H and DC processed; the best is DC (v0 < v2 by the *1 vs *3
    // shapes).
    CHECK(ctx.md_stage_1_count[0] == 2);
    VarOracle o;
    std::uint8_t scratch[16 * 16] = {};
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) scratch[r * 16 + c] = static_cast<std::uint8_t>((r * 16 + c) * 1 & 0xFF);
    const std::uint64_t v_dc = o.variance(scratch, 16, srcBuf, 16, 8, 8);
    CHECK(ctx.mds0_best_cost == v_dc << 4);
    CHECK(ctx.mds0_best_class0_cost == v_dc << 4);
}

// trip 10: md_full_pel_search (product_coding_loop.c:1855-:1989) - the SAD
// walk over the clamped search area with the OPT mv-cost term, the
// sparse-skip rule, and the VAR/SSD dist-type branches. Oracle: a test-side
// brute force over the same (clamped) position set.
TEST_CASE("l6 mdc mdFullPelSearch finds the SAD optimum over the clamped area") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;
    ctx.ref_mv.x = 0;
    ctx.ref_mv.y = 0;
    ctx.md_subpel_skip_diag_refinement = 3;  // -> MV_COST_OPT (table-free)
    ctx.full_lambda_md[0] = 1024;
    ctx.fast_lambda_md[0] = 1024;

    // src block at (40,40) in a 64x64 plane; ref plane with border 32.
    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane((64 + 64) * (64 + 64));  // border 32 all around
    for (int i = 0; i < 64 * 64; ++i) srcPlane[i] = static_cast<std::uint8_t>(i * 3 + 7);
    for (int i = 0; i < (64 + 64) * (64 + 64); ++i) refPlane[i] = static_cast<std::uint8_t>(i * 5 + 1);
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    input.width = 64;
    input.height = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 32 * (64 + 64) + 32;  // the (0,0) sample
    ref.stride = 64 + 64;
    ref.width = 64;
    ref.height = 64;
    ref.max_width = 64;
    ref.max_height = 64;
    ref.border = 32;

    const std::uint32_t input_origin_index = 40 * 64 + 40;
    std::int16_t best_x = 0, best_y = 0;
    std::uint32_t best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, input_origin_index, mdc::DIST_SAD, 0, 0, -2, 2, -2, 2, 1, 0, &best_x,
                         &best_y, &best_cost, 0, 100);

    // Independent brute force over the same (clamped) window: SAD + the
    // OPT mv cost = ROUND((|dy|+|dx|)<<8 * epb, 14), epb = rdmult>>6 = 16.
    const std::uint8_t* srcB = srcPlane.data() + input_origin_index;
    std::uint32_t want_cost = 0xFFFFFFFFu;
    std::int16_t want_x = 0, want_y = 0;
    for (int py = -2; py <= 2; ++py) {
        for (int px = -2; px <= 2; ++px) {
            std::uint32_t sad = 0;
            const std::uint8_t* rp = ref.buf + (40 + py) * ref.stride + (40 + px);
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c) {
                    const int a = srcB[r * 64 + c];
                    const int b = rp[r * ref.stride + c];
                    sad += static_cast<std::uint32_t>(a > b ? a - b : b - a);
                }
            const int dx = px * 8, dy = py * 8;
            const int adx = dx < 0 ? -dx : dx;
            const int ady = dy < 0 ? -dy : dy;
            const std::int64_t mv_cost = (((ady + adx) << 8) * 16 + 8192) >> 14;
            const std::uint32_t cost = sad + static_cast<std::uint32_t>(mv_cost);
            if (cost < want_cost) {
                want_cost = cost;
                want_x = static_cast<std::int16_t>(px * 8);
                want_y = static_cast<std::int16_t>(py * 8);
            }
        }
    }
    CHECK(best_cost == want_cost);
    CHECK(best_x == want_x);
    CHECK(best_y == want_y);
}

TEST_CASE("l6 mdc mdFullPelSearch clamps the area at the ref border and skips sparse") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.md_subpel_skip_diag_refinement = 3;
    ctx.full_lambda_md[0] = 1024;
    ctx.fast_lambda_md[0] = 1024;

    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane((64 + 64) * (64 + 64));
    for (int i = 0; i < 64 * 64; ++i) srcPlane[i] = static_cast<std::uint8_t>(i * 3 + 7);
    for (int i = 0; i < (64 + 64) * (64 + 64); ++i) refPlane[i] = static_cast<std::uint8_t>(i * 5 + 1);
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 32 * (64 + 64) + 32;
    ref.stride = 64 + 64;
    ref.max_width = 64;
    ref.max_height = 64;
    ref.border = 32;

    // (a) The clamp: blk at x=1 with mvx = -64 (>>3 = -8): the start-side
    // clamp keeps (blk_org + mv>>3 + start) >= -border + 1 = -31 ->
    // start >= -31 - (1 - 8) = -24... the raw start -2 stays (1-8-2 = -9
    // > -31). End side: 1 + 8 + (-8) + end <= border + max_w - 1 = 95 ->
    // end <= 94; raw end 2 stays. So no clamp fires here; force it: put
    // the block at x = 90 (out of the 64 max but the clamp math does not
    // care) and mvx = +64: 90 + 8 + end <= 95 -> end <= -3.
    ctx.blk_org_x = 90;
    ctx.blk_org_y = 40;
    std::int16_t best_x = 0, best_y = 0;
    std::uint32_t best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, 40 * 64 + 40, mdc::DIST_SAD, 64, 0, -2, 2, -2, 2, 1, 0, &best_x, &best_y,
                         &best_cost, 0, 100);
    // The end-side clamp pulls end_x to -3: the walk visits x in [-2, -3]
    // -> EMPTY -> no position visited -> best stays untouched.
    CHECK(best_cost == 0xFFFFFFFFu);
    CHECK(best_x == 0);
    CHECK(best_y == 0);

    // (b) The start-side clamp: blk at y=2, mvy = -64 (>>3 = -8): start_y
    // raw -2 -> 2 - 8 - 2 = -8 < -31? No (-8 > -31). Force: blk_org_y = 90,
    // mvy = 64: 90 + 8 + end_y <= 95 -> end_y <= -3.
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 90;
    best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, 40 * 64 + 40, mdc::DIST_SAD, 0, 64, -2, 2, -2, 2, 1, 0, &best_x, &best_y,
                         &best_cost, 0, 100);
    CHECK(best_cost == 0xFFFFFFFFu);

    // (c) The sparse-skip: step 2 with lev0 performed; the positions
    // inside the lev0 box at (%4 == 0, %4 == 0) are skipped. Put the lev0
    // box to cover the whole window: positions (x % 4 == 0 && y % 4 == 0)
    // within it are skipped, so with start=-2..end=2, the skipped x are
    // {0} hmm: x%4==0 within [-2,2] = {0}, y likewise. With step 2 the y
    // positions are {-2, 0, 2}: y=0 skipped; x positions {-2,0,2}: x=0
    // skipped. So (0,0) is skipped; the rest run.
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;
    ctx.sprs_lev0_start_x = -100;
    ctx.sprs_lev0_end_x = 100;
    ctx.sprs_lev0_start_y = -100;
    ctx.sprs_lev0_end_y = 100;
    best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, 40 * 64 + 40, mdc::DIST_SAD, 0, 0, -2, 2, -2, 2, 2, 1, &best_x, &best_y,
                         &best_cost, 0, 100);
    // The oracle over the same visited set (skip (0,0)).
    const std::uint8_t* srcB = srcPlane.data() + 40 * 64 + 40;
    std::uint32_t want_cost = 0xFFFFFFFFu;
    std::int16_t want_x = 0, want_y = 0;
    for (int py = -2; py <= 2; py += 2) {
        for (int px = -2; px <= 2; px += 2) {
            if (px == 0 && py == 0) continue;
            std::uint32_t sad = 0;
            const std::uint8_t* rp = ref.buf + (40 + py) * ref.stride + (40 + px);
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c) {
                    const int a = srcB[r * 64 + c];
                    const int b = rp[r * ref.stride + c];
                    sad += static_cast<std::uint32_t>(a > b ? a - b : b - a);
                }
            const int dx = px * 8, dy = py * 8;
            const std::int64_t mv_cost = (((((dy < 0 ? -dy : dy) + (dx < 0 ? -dx : dx)) << 8) * 16) + 8192) >> 14;
            const std::uint32_t cost = sad + static_cast<std::uint32_t>(mv_cost);
            if (cost < want_cost) {
                want_cost = cost;
                want_x = static_cast<std::int16_t>(px * 8);
                want_y = static_cast<std::int16_t>(py * 8);
            }
        }
    }
    CHECK(best_cost == want_cost);
    CHECK(best_x == want_x);
    CHECK(best_y == want_y);
}

TEST_CASE("l6 mdc mdFullPelSearch runs the VAR and SSD dist types and the hbd SAD") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.md_subpel_skip_diag_refinement = 3;
    ctx.full_lambda_md[0] = 1024;
    ctx.fast_lambda_md[0] = 1024;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;

    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane((64 + 64) * (64 + 64));
    for (int i = 0; i < 64 * 64; ++i) srcPlane[i] = static_cast<std::uint8_t>(i * 3 + 7);
    for (int i = 0; i < (64 + 64) * (64 + 64); ++i) refPlane[i] = static_cast<std::uint8_t>(i * 5 + 1);
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 32 * (64 + 64) + 32;
    ref.stride = 64 + 64;
    ref.max_width = 64;
    ref.max_height = 64;
    ref.border = 32;

    // VAR: the variance at each position; oracle over the window.
    std::int16_t best_x = 0, best_y = 0;
    std::uint32_t best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, 40 * 64 + 40, mdc::DIST_VAR, 0, 0, -1, 1, -1, 1, 1, 0, &best_x, &best_y,
                         &best_cost, 0, 100);
    VarOracle o;
    const std::uint8_t* srcB = srcPlane.data() + 40 * 64 + 40;
    std::uint32_t want_cost = 0xFFFFFFFFu;
    std::int16_t want_x = 0, want_y = 0;
    for (int py = -1; py <= 1; ++py) {
        for (int px = -1; px <= 1; ++px) {
            const std::uint8_t* rp = ref.buf + (40 + py) * ref.stride + (40 + px);
            const std::uint32_t var = o.variance(rp, static_cast<int>(ref.stride), srcB, 64, 8, 8);
            const std::int64_t mv_cost = (((((py * 8 < 0 ? -py * 8 : py * 8) + (px * 8 < 0 ? -px * 8 : px * 8)) << 8) * 16) + 8192) >> 14;
            const std::uint32_t cost = var + static_cast<std::uint32_t>(mv_cost);
            if (cost < want_cost) {
                want_cost = cost;
                want_x = static_cast<std::int16_t>(px * 8);
                want_y = static_cast<std::int16_t>(py * 8);
            }
        }
    }
    CHECK(best_cost == want_cost);
    CHECK(best_x == want_x);
    CHECK(best_y == want_y);

    // SSD: the spatial full distortion (sum of squared diffs) at (0,0).
    std::uint64_t ssd_ref = picops::spatialFullDistortion(srcPlane.data(), 40 * 64 + 40, 64,
                                                                   refPlane.data() + 32 * (64 + 64) + 32,
                                                                   (40 + 0) * ref.stride + (40 + 0), ref.stride, 8, 8);
    best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, input, ref, 40 * 64 + 40, mdc::DIST_SSD, 0, 0, 0, 0, 0, 0, 1, 0, &best_x, &best_y,
                         &best_cost, 0, 100);
    CHECK(best_cost == static_cast<std::uint32_t>(ssd_ref) + (((0 << 8) * 16 + 8192) >> 14));

    // hbd SAD: uint16 planes through sad16b at (0,0).
    std::vector<std::uint16_t> srcHbd(64 * 64);
    std::vector<std::uint16_t> refHbd((64 + 64) * (64 + 64));
    for (int i = 0; i < 64 * 64; ++i) srcHbd[i] = static_cast<std::uint16_t>(i * 37 + 11);
    for (int i = 0; i < (64 + 64) * (64 + 64); ++i) refHbd[i] = static_cast<std::uint16_t>(i * 13 + 3);
    mdc::PicBuf inputH{};
    inputH.buf = reinterpret_cast<std::uint8_t*>(srcHbd.data());
    inputH.stride = 64;
    mdc::PicBuf refH{};
    refH.buf = reinterpret_cast<std::uint8_t*>(refHbd.data() + 32 * (64 + 64) + 32);
    refH.stride = 64 + 64;
    refH.max_width = 64;
    refH.max_height = 64;
    refH.border = 32;
    best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearch(&ctx, inputH, refH, 40 * 64 + 40, mdc::DIST_SAD, 0, 0, 0, 0, 0, 0, 1, 0, &best_x, &best_y,
                         &best_cost, 1, 100);
    const std::uint32_t sad16 = motion::sad16b(srcHbd.data() + 40 * 64 + 40, 64,
                                               refHbd.data() + (40 + 32) * (64 + 64) + (40 + 32), 64 + 64, 8, 8);
    CHECK(best_cost == sad16);
}

// trip 11: md_full_pel_search_large_lbd (product_coding_loop.c:1771-:1840).
// The remain padding rounds the window width up to a multiple of 8, so the
// pme-kernel part covers the whole x range (the tail walk is dead by the
// assert - ported verbatim, unreachable). Oracle: a brute force over the
// padded window with the same SAD + OPT-cost model.
TEST_CASE("l6 mdc mdFullPelSearchLargeLbd covers the padded window via the pme kernel") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;
    ctx.ref_mv.x = 0;
    ctx.ref_mv.y = 0;

    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane((64 + 64) * (64 + 64));
    for (int i = 0; i < 64 * 64; ++i) srcPlane[i] = static_cast<std::uint8_t>(i * 3 + 7);
    for (int i = 0; i < (64 + 64) * (64 + 64); ++i) refPlane[i] = static_cast<std::uint8_t>(i * 5 + 1);
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 32 * (64 + 64) + 32;
    ref.stride = 64 + 64;

    pipeline::SvtMvCostParam params;
    std::memset(&params, 0, sizeof(params));
    const pipeline::Mv2 zero_mv{};
    params.ref_mv = &zero_mv;
    params.error_per_bit = 16;
    params.mv_cost_type = pipeline::MV_COST_OPT;

    const std::uint32_t input_origin_index = 40 * 64 + 40;
    std::int16_t best_x = 0, best_y = 0;
    std::uint32_t best_cost = 0xFFFFFFFFu;
    mdc::mdFullPelSearchLargeLbd(params, &ctx, input, ref, input_origin_index, 0, 0, 0, 10, 0, 2, 1, &best_x, &best_y,
                                 &best_cost);

    // The remain padding: 10 % 8 = 2 -> remain 6 -> end 16 -> width 16, all
    // via the kernel. Brute force 16 x 3 positions.
    const std::uint8_t* srcB = srcPlane.data() + input_origin_index;
    std::uint32_t want_cost = 0xFFFFFFFFu;
    std::int16_t want_x = 0, want_y = 0;
    for (int py = 0; py <= 2; ++py) {
        for (int px = 0; px <= 15; ++px) {
            std::uint32_t sad = 0;
            const std::uint8_t* rp = ref.buf + (40 + py) * ref.stride + (40 + px);
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c) {
                    const int a = srcB[r * 64 + c];
                    const int b = rp[r * ref.stride + c];
                    sad += static_cast<std::uint32_t>(a > b ? a - b : b - a);
                }
            const int dx = px * 8, dy = py * 8;
            const std::int64_t mv_cost = (((((dy < 0 ? -dy : dy) + (dx < 0 ? -dx : dx)) << 8) * 16) + 8192) >> 14;
            const std::uint32_t cost = sad + static_cast<std::uint32_t>(mv_cost);
            if (cost < want_cost) {
                want_cost = cost;
                want_x = static_cast<std::int16_t>(px * 8);
                want_y = static_cast<std::int16_t>(py * 8);
            }
        }
    }
    CHECK(best_cost == want_cost);
    CHECK(best_x == want_x);
    CHECK(best_y == want_y);
}

// trip 12: the SQUARE_PU_COUNT = 85 tables (motion_estimation.h:97-:130)
// the NSQ MVC derivation consumes: partition_width / partition_height /
// pu_search_index_map. RC1 precedent: the oracle parses the reference
// header itself and diffs every entry.
TEST_CASE("l6 mdc pu tables match the reference header byte for byte") {
    std::ifstream f(REPO_ROOT "\\third_party\\SVT-AV1\\Source\\Lib\\Codec\\motion_estimation.h", std::ios::binary);
    REQUIRE(f.is_open());
    std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::string text(buf.begin(), buf.end());
    // Strip // comments first: the reference initializers carry per-row
    // count comments ("// (1)", "// (4)", ...) whose digits would pollute
    // the number scan.
    std::string clean;
    bool in_comment = false;
    for (char c : text) {
        if (in_comment) {
            if (c == '\n') {
                in_comment = false;
                clean += c;
            }
        } else if (c == '/' ) {
            in_comment = true;  // tentatively; a lone '/' is dropped, fine
        } else {
            clean += c;
        }
    }
    const std::string& src_text = clean;

    // Extract the named initializer, brace-depth matched (the map's body
    // nests per-row braces).
    auto extract = [&src_text](const char* name) {
        const std::size_t at = src_text.find(name);
        REQUIRE(at != std::string::npos);
        const std::size_t open = src_text.find('{', at);
        REQUIRE(open != std::string::npos);
        int depth = 1;
        std::size_t close = open + 1;
        while (depth > 0 && close < src_text.size()) {
            if (src_text[close] == '{') {
                ++depth;
            } else if (src_text[close] == '}') {
                --depth;
            }
            ++close;
        }
        REQUIRE(depth == 0);
        return src_text.substr(open + 1, close - open - 1);
    };
    auto parse = [](const std::string& body) {
        std::vector<long> vals;
        std::string cur;
        for (char c : body) {
            if ((c >= '0' && c <= '9') || c == '-') {
                cur += c;
            } else if (!cur.empty()) {
                vals.push_back(std::strtol(cur.c_str(), nullptr, 10));
                cur.clear();
            }
        }
        if (!cur.empty()) vals.push_back(std::strtol(cur.c_str(), nullptr, 10));
        return vals;
    };
    const std::vector<long> wRef = parse(extract("partition_width[SQUARE_PU_COUNT]"));
    const std::vector<long> hRef = parse(extract("partition_height[SQUARE_PU_COUNT]"));
    const std::vector<long> mRef = parse(extract("pu_search_index_map[SQUARE_PU_COUNT][2]"));
    REQUIRE(wRef.size() == 85);
    REQUIRE(hRef.size() == 85);
    REQUIRE(mRef.size() == 170);
    for (int i = 0; i < 85; ++i) {
        CHECK(mdc::partitionWidth[i] == wRef[i]);
        CHECK(mdc::partitionHeight[i] == hRef[i]);
        CHECK(mdc::puSearchIndexMap[i][0] == mRef[i * 2]);
        CHECK(mdc::puSearchIndexMap[i][1] == mRef[i * 2 + 1]);
    }
}

// trip 13: md_nsq_motion_search (product_coding_loop.c:2021-:2190). The
// MVC derivation over the PU tables (the width/height match + the block
// window + the ME-data gate), the round-to-integer of every entry, the
// degenerate-ladder trick (full_pel_search_* = 0 -> one position per
// search) that makes the center selection directly observable, and the
// step-4 ladder finding an integer match the centers miss. The dedup of
// equal MVC entries is a pure search-count optimization - no observable
// output difference (noted, not testable without instrumentation).
namespace {
struct NsqFixture {
    std::vector<std::uint8_t> srcPlane;
    std::vector<std::uint8_t> refPlane;
    mdc::PicBuf input{};
    mdc::PicBuf ref{};
    std::vector<std::uint8_t> totalCnt;
    std::vector<l16_rdo::MeCandidate> cands;
    std::vector<pipeline::Mv2> mvArr;
    mdc::MdMeSbResults me{};
};
NsqFixture makeNsqFixture(int shift, bool list1) {
    NsqFixture fx;
    fx.srcPlane.assign(64 * 64, 0);
    fx.refPlane.assign((64 + 64) * (64 + 64), 0);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) fx.srcPlane[r * 64 + c] = static_cast<std::uint8_t>(((r * 64 + c) * 2654435761u) >> 24);
    // ref(x, y) = src(x + shift, y) for EVERY plane sample (border
    // included, modular wrap): the block sits at the origin, so the
    // negative search positions read the top/left border rows and those
    // must carry the shifted pattern too.
    for (int r = 0; r < 64 + 64; ++r)
        for (int c = 0; c < 64 + 64; ++c) {
            const int sy = ((r - 32) % 64 + 64) % 64;
            const int sx = ((c - 32 + shift) % 64 + 64) % 64;
            fx.refPlane[r * (64 + 64) + c] = fx.srcPlane[sy * 64 + sx];
        }
    fx.input.buf = fx.srcPlane.data();
    fx.input.stride = 64;
    fx.ref.buf = fx.refPlane.data() + 32 * (64 + 64) + 32;
    fx.ref.stride = 64 + 64;
    fx.ref.max_width = 64;
    fx.ref.max_height = 64;
    fx.ref.border = 32;
    fx.totalCnt.assign(85, 0);
    fx.cands.assign(85 * 23, {});
    fx.mvArr.assign(85 * 8, pipeline::Mv2{0, 0});
    fx.me.total_me_candidate_index = fx.totalCnt.data();
    fx.me.me_mv_array = fx.mvArr.data();
    fx.me.me_candidate_array = fx.cands.data();
    (void)list1;
    return fx;
}
void plantPu(NsqFixture& fx, int pu, int mv_x, bool list1) {
    fx.totalCnt[pu] = 1;
    l16_rdo::MeCandidate& c = fx.cands[pu * 23];
    c.direction = 0;
    c.ref0List = list1 ? 1 : 0;  // the list the ref_idx_l0 slot belongs to
    c.refIdxL0 = 0;
    fx.mvArr[pu * 8 + (list1 ? 4 : 0)] = pipeline::Mv2{static_cast<std::int16_t>(mv_x), 0};
}
mdc::FlCtx nsqCtx() {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X32;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 32;
    ctx.geom.sq_size = 16;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    ctx.geom_offset_x = 0;
    ctx.geom_offset_y = 0;
    ctx.ref_mv.x = 0;
    ctx.ref_mv.y = 0;
    ctx.md_subpel_skip_diag_refinement = 3;
    ctx.fast_lambda_md[0] = 1024;
    ctx.full_lambda_md[0] = 1024;
    return ctx;
}
}  // namespace

TEST_CASE("l6 mdc mdNsqMotionSearch picks the best MVC center and gates the PU window") {
    NsqFixture fx = makeNsqFixture(2, false);
    // PU 5 = the 16x16 PU at (0,0), inside the 16x32 block: perfect match.
    plantPu(fx, 5, -2, false);
    // PU 9 = the 16x16 PU at (0,16), also inside: same MV (dedup'd).
    plantPu(fx, 9, -2, false);
    // PU 1 = the 32x32 PU at (0,0): partition width 32 != min 16 -> the
    // width gate must reject it even though its MV is perfect.
    plantPu(fx, 1, -16, false);
    // PU 21 = the 8x8 PU at (0,0): partition 8 != 16 -> rejected.
    plantPu(fx, 21, -16, false);

    mdc::FlCtx ctx = nsqCtx();
    mdc::MdNsqCtrls ctrls{};
    ctrls.dist_type = mdc::DIST_SAD;
    ctrls.full_pel_search_width = 0;
    ctrls.full_pel_search_height = 0;
    ctrls.enable_psad = 0;

    std::int16_t me_x = 0, me_y = 0;
    mdc::mdNsqMotionSearch(&ctx, fx.input, fx.ref, 0, amvp::kLastFrame, &fx.me, &me_x, &me_y, ctrls, 8, 4, 1, 1, 85,
                           23, 100);
    CHECK(ctx.enable_psad == 0);
    // The best center is the PU-5 MV (-2 full-pel -> -16 1/8-pel); the
    // SQ (0) and the out-of-window PUs never win.
    CHECK(me_x == -16);
    CHECK(me_y == 0);
}

TEST_CASE("l6 mdc mdNsqMotionSearch ladder refines and the list-1 slot indexes") {
    // (a) The step-4 ladder reaches an integer match the centers miss.
    NsqFixture fx = makeNsqFixture(8, false);  // true match at (-8, 0)
    mdc::FlCtx ctx = nsqCtx();
    mdc::MdNsqCtrls ctrls{};
    ctrls.dist_type = mdc::DIST_SAD;
    ctrls.full_pel_search_width = 16;
    ctrls.full_pel_search_height = 0;
    ctrls.enable_psad = 0;
    std::int16_t me_x = 0, me_y = 0;
    mdc::mdNsqMotionSearch(&ctx, fx.input, fx.ref, 0, amvp::kLastFrame, &fx.me, &me_x, &me_y, ctrls, 8, 4, 1, 1, 85,
                           23, 100);
    CHECK(me_x == -64);
    CHECK(me_y == 0);

    // (b) The list-1 slot: plant the perfect MV in [pu*max_refs + max_l0]
    // for a BWDREF (list 1, ref 0) candidate.
    NsqFixture fx1 = makeNsqFixture(2, true);
    plantPu(fx1, 5, -2, true);
    mdc::FlCtx ctx1 = nsqCtx();
    std::int16_t me1_x = 0, me1_y = 0;
    mdc::mdNsqMotionSearch(&ctx1, fx1.input, fx1.ref, 0, amvp::kBwdrefFrame, &fx1.me, &me1_x, &me1_y, ctrls, 8, 4, 1,
                           1, 85, 23, 100);
    CHECK(me1_x == -16);
    CHECK(me1_y == 0);

    // (c) The MVC round-to-integer: the SQ MV 5 (1/8 pel) rounds to 8, the
    // center search at the true match (-16... shift 2 -> -16) hmm: with the
    // SQ MV rounding to 8 and the true match at -16 the PU-5 entry still
    // wins; use shift -1 (match at +8) so the ROUNDED SQ MV is the winner.
    NsqFixture fx2 = makeNsqFixture(-1, false);  // ref(x) = src(x - 1): match at (+1, 0)
    mdc::FlCtx ctx2 = nsqCtx();
    std::int16_t me2_x = 5, me2_y = 0;  // 0.625 px -> rounds to 8 = the match
    mdc::mdNsqMotionSearch(&ctx2, fx2.input, fx2.ref, 0, amvp::kLastFrame, &fx2.me, &me2_x, &me2_y, ctrls, 8, 4, 1, 1,
                           85, 23, 100);
    CHECK(me2_x == 8);
    CHECK(me2_y == 0);
}

// trip 14: md_sq_motion_search (product_coding_loop.c:2270-:2457). The
// high-motion gate (RDCOST(fast_lambda, 16, pa_me_cost) vs the per-pixel
// th), the spatial vs temporal multiplier derivation, the sparse level
// scaling formula and the lev0 box write.
namespace {
mdc::FlCtx sqCtx() {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.geom.sq_size = 64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    ctx.ref_mv.x = 0;
    ctx.ref_mv.y = 0;
    ctx.md_subpel_skip_diag_refinement = 3;
    ctx.fast_lambda_md[0] = 0;  // the RDCOST gate reduces to the distortion pair
    ctx.full_lambda_md[0] = 1024;
    return ctx;
}
}  // namespace

TEST_CASE("l6 mdc mdSqMotionSearch gates on distortion and expands via the sparse ladder") {
    // Planes: src patterned; ref = src shifted by (+16, 0) (the match at
    // integer +16 -> mv 128). The bordered ref plane is 144 wide with
    // border 40 so the +-32 lev0 window never trips the border clamps
    // (the clamps would shift the step-4 grid off the match).
    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane(144 * 144);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) srcPlane[r * 64 + c] = static_cast<std::uint8_t>(((r * 64 + c) * 2654435761u) >> 24);
    for (int r = 0; r < 144; ++r)
        for (int c = 0; c < 144; ++c) {
            const int sy = ((r - 40) % 64 + 64) % 64;
            const int sx = ((c - 40 - 16) % 64 + 64) % 64;  // ref(x) = src(x - 16)
            refPlane[r * 144 + c] = srcPlane[sy * 64 + sx];
        }
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 40 * 144 + 40;
    ref.stride = 144;
    ref.max_width = 64;
    ref.max_height = 64;
    ref.border = 40;

    mdc::FlCtx ctx = sqCtx();
    mdc::MdSqCtrls ctrls{};
    ctrls.dist_type = mdc::DIST_SAD;
    ctrls.pame_distortion_th = 1;
    ctrls.sprs_lev0_enabled = 1;
    ctrls.sprs_lev0_step = 4;
    ctrls.sprs_lev0_w = 16;
    ctrls.sprs_lev0_h = 16;
    ctrls.max_sprs_lev0_w = 64;
    ctrls.max_sprs_lev0_h = 64;
    ctrls.sprs_lev0_multiplier = 100;
    ctrls.enable_psad = 0;

    // Spatial path: one MVP above the HIGH threshold -> multiplier 3.
    std::vector<pipeline::Mv2> mvp(1);
    mvp[0] = pipeline::Mv2{3000, 0};
    ctx.mvpArr[0][0] = mvp.data();
    ctx.mvpCnt[0][0] = 1;

    std::int16_t me_x = 0, me_y = 0;
    mdc::mdSqMotionSearch(&ctx, input, ref, 0, amvp::kLastFrame, &me_x, &me_y, ctrls, 10, 8, 1, 0, 0, 0, 100);
    // The lev0 ladder: dist = |10-8| = 2 -> scaled 2; w = 100*MIN(16*3*2,
    // 64)/100 = 64 -> the +-32 step-4 window reaches +16: SAD 0 there.
    CHECK(me_x == 128);
    CHECK(me_y == 0);
    CHECK(ctx.sprs_lev0_start_x == -32);
    CHECK(ctx.sprs_lev0_end_x == 32);
    CHECK(ctx.sprs_lev0_start_y == -32);
    CHECK(ctx.sprs_lev0_end_y == 32);
    CHECK(ctx.enable_psad == 0);
}

TEST_CASE("l6 mdc mdSqMotionSearch low distortion keeps the pa-me mv and the temporal path scales") {
    std::vector<std::uint8_t> srcPlane(64 * 64);
    std::vector<std::uint8_t> refPlane(144 * 144);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) srcPlane[r * 64 + c] = static_cast<std::uint8_t>(((r * 64 + c) * 2654435761u) >> 24);
    for (int r = 0; r < 144; ++r)
        for (int c = 0; c < 144; ++c) {
            const int sy = ((r - 40) % 64 + 64) % 64;
            const int sx = ((c - 40 - 16) % 64 + 64) % 64;
            refPlane[r * 144 + c] = srcPlane[sy * 64 + sx];
        }
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 64;
    mdc::PicBuf ref{};
    ref.buf = refPlane.data() + 40 * 144 + 40;
    ref.stride = 144;
    ref.max_width = 64;
    ref.max_height = 64;
    ref.border = 40;

    mdc::FlCtx ctx = sqCtx();
    mdc::MdSqCtrls ctrls{};
    ctrls.dist_type = mdc::DIST_SAD;
    ctrls.pame_distortion_th = 1;
    ctrls.sprs_lev0_enabled = 1;
    ctrls.sprs_lev0_step = 4;
    ctrls.sprs_lev0_w = 16;
    ctrls.sprs_lev0_h = 16;
    ctrls.max_sprs_lev0_w = 64;
    ctrls.max_sprs_lev0_h = 64;
    ctrls.sprs_lev0_multiplier = 100;
    ctrls.enable_psad = 0;

    // (a) The gate closed: th * area >> the pa-me distortion -> no
    // expansion; the mv stays the pa-me result (the window-0 search keeps
    // the input mv).
    ctx.fast_lambda_md[0] = 0;
    std::int16_t me_x = 0, me_y = 0;
    // th huge: RDCOST(0, 16, th*4096) dwarfs any SAD.
    mdc::MdSqCtrls ctrls_hi = ctrls;
    ctrls_hi.pame_distortion_th = 0xFFFF;
    mdc::mdSqMotionSearch(&ctx, input, ref, 0, amvp::kLastFrame, &me_x, &me_y, ctrls_hi, 10, 8, 1, 0, 0, 0, 100);
    CHECK(me_x == 0);
    CHECK(me_y == 0);
    CHECK(ctx.sprs_lev0_start_x == 0);  // untouched by the skipped ladder
    CHECK(ctx.sprs_lev0_end_x == 0);

    // (b) The temporal path: mfmv0 above the MEDIUM th -> multiplier 2;
    // dist 2 -> scaled 2 -> w = 100*MIN(16*2*2, 64)/100 = 64 -> +-32.
    me_x = 0;
    me_y = 0;
    ctx.sprs_lev0_start_x = 77;  // a canary the ladder must overwrite
    mdc::mdSqMotionSearch(&ctx, input, ref, 0, amvp::kLastFrame, &me_x, &me_y, ctrls, 10, 8, 0,
                          0x11223344, 3000, 0, 100);
    CHECK(me_x == 128);
    CHECK(ctx.sprs_lev0_start_x == -32);
    CHECK(ctx.sprs_lev0_end_x == 32);

    // (c) The temporal INVALID_MV -> multiplier 0 -> no expansion.
    me_x = 0;
    me_y = 0;
    ctx.sprs_lev0_start_x = 77;
    mdc::mdSqMotionSearch(&ctx, input, ref, 0, amvp::kLastFrame, &me_x, &me_y, ctrls, 10, 8, 0,
                          motion::amvp::kInvalidMv, 3000, 0, 100);
    CHECK(me_x == 0);
    CHECK(ctx.sprs_lev0_start_x == 77);
}

// trip 15: md_subpel_search_fixed_stage (product_coding_loop.c:2582-:2681).
// The walk is transcribed in the test over the LANDED kernels (the mefn vf
// + analysis::subpel svf): the integer baseline, the pred-variance gate
// (the var_offs constant-128 call), the four half-pel neighbours with the
// bias_fp rule, the quarter-pel round gated on max_precision, and the
// th_normalizer early exits.
TEST_CASE("l6 mdc mdSubpelSearchFixedStage walks hpel then qpel with the bias rule") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;

    // ref plane: a curved ramp; the src block equals the kernel's own
    // horizontal half-pel interpolation of the ramp ((a0 + a1 + 2) >> 2,
    // the {64,64} bilinear row), so the hpel (4, 0) neighbour reproduces
    // the src exactly (variance 0) while the integer baseline diff varies.
    std::vector<std::uint8_t> refPlane(144 * 144);
    std::vector<std::uint8_t> srcPlane(64 * 64);
    for (int r = 0; r < 144; ++r)
        for (int c = 0; c < 144; ++c) refPlane[r * 144 + c] = static_cast<std::uint8_t>(((c * c) >> 6) + r * 3);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            const int a0 = refPlane[(40 + r) * 144 + (40 + c)];
            const int a1 = refPlane[(40 + r) * 144 + (41 + c)];
            srcPlane[r * 64 + c] = static_cast<std::uint8_t>((a0 + a1 + 2) >> 2);
        }
    mdc::PicBuf ref{};
    ref.buf = refPlane.data();  // the PLANE ORIGIN (blk_org indexes absolutely)
    ref.stride = 144;

    mdc::MdSubPelCtrls sub{};
    sub.abs_th_mult = 0;           // th_normalizer 0 -> no early exit
    sub.pred_variance_th = 0;      // the offs gate off
    sub.max_precision = mdc::kEighthPel;
    sub.bias_fp = 30;              // penalize the (0,0)-delta hpel/qpel

    pipeline::Mv2 me_mv{};
    me_mv.x = 0;  // mv_x_fp = 0: the integer baseline is the block itself
    me_mv.y = 0;
    const std::uint32_t got = mdc::mdSubpelSearchFixedStage(&ctx, ref, srcPlane.data(), 64, &me_mv, sub);

    // Independent transcription of the walk over the landed kernels.
    VarOracle o;
    auto svf = [](const std::uint8_t* a, int aStride, int xo, int yo, const std::uint8_t* b, int bStride,
                  std::uint32_t* sse) {
        return analysis::subpel::subPixelVariance8x8(a, aStride, xo, yo, b, bStride, sse);
    };
    (void)svf;
    const std::uint8_t* refO = refPlane.data() + 40 * 144 + 40;
    std::uint32_t want_var = o.variance(refO, 144, srcPlane.data(), 64, 8, 8);
    REQUIRE(want_var > 0);  // the baseline diff is not constant
    int want_dx = 0, want_dy = 0;
    static const int hpel_dx[4] = {4, -4, 0, 0};
    static const int hpel_dy[4] = {0, 0, 4, -4};
    for (int i = 0; i < 4; ++i) {
        const int subx = (0 + hpel_dx[i]) & 7;
        const int suby = (0 + hpel_dy[i]) & 7;
        const std::uint8_t* rp = refO + (hpel_dx[i] >> 3) + (hpel_dy[i] >> 3) * 144;
        std::uint32_t sse2;
        const std::uint32_t var = svf(rp, 144, subx, suby, srcPlane.data(), 64, &sse2);
        const std::uint32_t biased = (want_dx == 0 && want_dy == 0)
            ? static_cast<std::uint32_t>((static_cast<std::uint64_t>(var) * 30) / 100)
            : var;
        if (biased < want_var) {
            want_var = var;
            want_dx = hpel_dx[i];
            want_dy = hpel_dy[i];
        }
    }
    // max_precision = EIGHTH_PEL -> the qpel round runs.
    static const int qpel_dx[4] = {2, -2, 0, 0};
    static const int qpel_dy[4] = {0, 0, 2, -2};
    for (int i = 0; i < 4; ++i) {
        const int tot_dx = want_dx + qpel_dx[i];
        const int tot_dy = want_dy + qpel_dy[i];
        const int subx = (0 + tot_dx) & 7;
        const int suby = (0 + tot_dy) & 7;
        const std::uint8_t* rp = refO + (tot_dx >> 3) + (tot_dy >> 3) * 144;
        std::uint32_t sse2;
        const std::uint32_t var = svf(rp, 144, subx, suby, srcPlane.data(), 64, &sse2);
        const std::uint32_t biased = (want_dx == 0 && want_dy == 0)
            ? static_cast<std::uint32_t>((static_cast<std::uint64_t>(var) * 30) / 100)
            : var;
        if (biased < want_var) {
            want_var = var;
            want_dx = tot_dx;
            want_dy = tot_dy;
        }
    }
    CHECK(got == want_var);
    CHECK(me_mv.x == 0 + want_dx);
    CHECK(me_mv.y == 0 + want_dy);
    // The bias rule: the first hpel candidate is evaluated at 30% (the
    // winner moved off (0,0) delta), so the result is a real subpel mv.
    CHECK((want_dx != 0 || want_dy != 0));
}

TEST_CASE("l6 mdc mdSubpelSearchFixedStage early exits on the two thresholds") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;

    std::vector<std::uint8_t> refPlane(144 * 144);
    std::vector<std::uint8_t> srcPlane(64 * 64, 0);
    for (int r = 0; r < 144; ++r)
        for (int c = 0; c < 144; ++c) refPlane[r * 144 + c] = static_cast<std::uint8_t>(c * 2 + r);
    // src = the ref block shifted by a constant +2 -> the population
    // variance of the constant-diff block is 0 -> the first early exit
    // (best_var < th_normalizer) fires with abs_th_mult = 1.
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            srcPlane[r * 64 + c] = static_cast<std::uint8_t>(refPlane[(40 + r) * 144 + (42 + c)]);

    mdc::PicBuf ref{};
    ref.buf = refPlane.data();  // the PLANE ORIGIN
    ref.stride = 144;

    mdc::MdSubPelCtrls sub{};
    sub.abs_th_mult = 1;  // th = 64; best_var = 0 < 64 -> exit at the baseline
    sub.pred_variance_th = 0;
    sub.max_precision = mdc::kEighthPel;
    sub.bias_fp = 0;
    pipeline::Mv2 me_mv{};
    me_mv.x = 16;  // 2 px
    me_mv.y = 0;
    const std::uint32_t got = mdc::mdSubpelSearchFixedStage(&ctx, ref, srcPlane.data(), 64, &me_mv, sub);
    CHECK(got == 0);
    CHECK(me_mv.x == 16);  // unchanged: the baseline returned
    CHECK(me_mv.y == 0);

    // The pred-variance gate: abs_th_mult = 0 (no first exit), the ref
    // block variance vs 128 is the ramp variance; th above it exits.
    mdc::MdSubPelCtrls sub2{};
    sub2.abs_th_mult = 0;
    sub2.pred_variance_th = 100000;
    sub2.max_precision = mdc::kEighthPel;
    sub2.bias_fp = 0;
    // Make the baseline variance nonzero: src = ref ^ 1 (a +/1-1 diff has
    // nonzero population variance).
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            srcPlane[r * 64 + c] = static_cast<std::uint8_t>(refPlane[(40 + r) * 144 + (40 + c)] ^ 1);
    me_mv.x = 0;
    me_mv.y = 0;
    VarOracle o2;
    const std::uint8_t* refO2 = refPlane.data() + 40 * 144 + 40;
    const std::uint32_t want2 = o2.variance(refO2, 144, srcPlane.data(), 64, 8, 8);
    const std::uint32_t got2 = mdc::mdSubpelSearchFixedStage(&ctx, ref, srcPlane.data(), 64, &me_mv, sub2);
    CHECK(got2 == want2);
    CHECK(me_mv.x == 0);
}

// trip 16: md_subpel_search (product_coding_loop.c:2462-:2578). The setup
// is the ported body: the mv_limits derivation, the two search-range
// calls (the landed l5 helpers), the mv-cost params, the ref/src buf2d
// windows and the subpel start mv. The subpel TREE is the A3M park - the
// stub records what it received and returns a canned winner.
TEST_CASE("l6 mdc mdSubpelSearch derives the limits and hands the tree the right windows") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.sq_size = 16;
    ctx.blk_org_x = 48;
    ctx.blk_org_y = 32;
    ctx.ref_mv.x = 24;
    ctx.ref_mv.y = -40;
    ctx.md_subpel_skip_diag_refinement = 2;
    ctx.full_lambda_md[0] = 4096;

    std::vector<std::uint8_t> srcPlane(128 * 128, 7);
    std::vector<std::uint8_t> refPlane(256 * 256, 9);
    mdc::PicBuf input{};
    input.buf = srcPlane.data();
    input.stride = 128;
    input.width = 128;
    input.height = 128;
    mdc::PicBuf refP{};
    refP.buf = refPlane.data();
    refP.stride = 256;
    refP.width = 192;
    refP.height = 192;

    mdc::MdSubPelCtrls ctrls{};
    ctrls.max_precision = mdc::kQuarterPel;
    ctrls.subpel_iters_per_step = 3;
    ctrls.subpel_search_type = mdc::kUse4Taps;
    ctrls.pred_variance_th = 11;
    ctrls.abs_th_mult = 5;
    ctrls.round_dev_th = 7;
    ctrls.skip_diag_refinement = 2;
    ctrls.bias_fp = 44;

    static mdc::MdSubpelParams seen;
    static pipeline::Mv2 seen_start;
    auto treeStub = [](mdc::FlCtx& c, const mdc::MdSubpelParams& p, pipeline::Mv2 start, pipeline::Mv2* best) {
        (void)c;
        seen = p;
        seen_start = start;
        best->x = 33;
        best->y = -17;
        return 4321;
    };

    pipeline::Mv2 me_mv{};
    me_mv.x = 33 * 8;  // best_mv.x = 33, the start re-expands to 264
    me_mv.y = -17 * 8;
    const int besterr = mdc::mdSubpelSearch(&ctx, input, refP, mdc::kSpelMe, ctrls, amvp::kLastFrame, &me_mv, 1, 2, 3,
                                            36, 36, 100, treeStub);
    CHECK(besterr == 4321);
    CHECK(me_mv.x == 33);
    CHECK(me_mv.y == -17);
    CHECK(seen_start.x == 264);
    CHECK(seen_start.y == -136);
    CHECK(seen.list_idx == 0);
    CHECK(seen.ref_idx == 0);
    CHECK(seen.allow_hp == 1);
    CHECK(seen.forced_stop == mdc::kQuarterPel);
    CHECK(seen.iters_per_step == 3);
    CHECK(seen.subpel_search_type == mdc::kUse4Taps);
    CHECK(seen.var_w == 16);
    CHECK(seen.var_h == 16);
    CHECK(seen.pred_variance_th == 11);
    CHECK(seen.abs_th_mult == 5);
    CHECK(seen.round_dev_th == 7);
    CHECK(seen.skip_diag_refinement == 2);
    CHECK(seen.bias_fp == 44);
    CHECK(seen.mv_cost_params.error_per_bit == 64);  // 4096 >> 6
    CHECK(seen.mv_cost_params.mv_cost_type == pipeline::MV_COST_ENTROPY);
    CHECK(seen.src_buf.buf == srcPlane.data() + 32 * 128 + 48);
    CHECK(seen.src_buf.stride == 128);
    CHECK(seen.ref_buf.buf == refPlane.data() + 32 * 256 + 48);
    CHECK(seen.ref_buf.stride == 256);
    CHECK(seen.ref_buf.width == 192);
    // The mv_limits derivation + the two search-range calls against the
    // independent transcription: the raw limits are row [-28, 140] / col
    // [-32, 136] (col_max = (36-3)*4+4); set_mv_search_range's ref_mv
    // window does not intersect-tighten them; set_subpel_mv_search_range
    // scales by 8 around ref_mv and clamps to the MV_LOW/MV_UPP band.
    CHECK(seen.row_min == -224);
    CHECK(seen.col_min == -256);
    CHECK(seen.row_max == 1120);
    CHECK(seen.col_max == 1088);
    // The list/ref split for a BWDREF (list 1, ref 0).
    me_mv.x = 0;
    me_mv.y = 0;
    mdc::mdSubpelSearch(&ctx, input, refP, mdc::kSpelMe, ctrls, amvp::kBwdrefFrame, &me_mv, 1, 2, 3, 36, 36, 100,
                        treeStub);
    CHECK(seen.list_idx == 1);
    CHECK(seen.ref_idx == 0);
}

// Shared read_refine fixtures: a bordered ref plane whose block at
// (blk_org + shift) matches the src block exactly, and stub callables.
namespace {
struct RrmFixture {
    std::vector<std::uint8_t> srcPlane;
    std::vector<std::uint8_t> refPlane;
    mdc::PicBuf input{};
    mdc::PicBuf refP{};
    std::vector<std::uint8_t> totalCnt;
    std::vector<l16_rdo::MeCandidate> cands;
    std::vector<pipeline::Mv2> mvArr;
    mdc::MdMeSbResults me{};
};
RrmFixture makeRrm(int shift_x, int shift_y) {
    RrmFixture fx;
    fx.srcPlane.assign(128 * 128, 0);
    fx.refPlane.assign(192 * 192, 0);
    for (int r = 0; r < 128; ++r)
        for (int c = 0; c < 128; ++c)
            fx.srcPlane[r * 128 + c] = static_cast<std::uint8_t>(((r * 128 + c) * 2654435761u) >> 24);
    for (int r = 0; r < 192; ++r)
        for (int c = 0; c < 192; ++c) {
            const int sy = ((r - 32 + shift_y) % 128 + 128) % 128;
            const int sx = ((c - 32 + shift_x) % 128 + 128) % 128;
            fx.refPlane[r * 192 + c] = fx.srcPlane[sy * 128 + sx];
        }
    fx.input.buf = fx.srcPlane.data();
    fx.input.stride = 128;
    fx.refP.buf = fx.refPlane.data() + 32 * 192 + 32;  // the bordered picture origin
    fx.refP.stride = 192;
    fx.refP.max_width = 128;
    fx.refP.max_height = 128;
    fx.refP.border = 32;
    fx.totalCnt.assign(85, 0);
    fx.cands.assign(85 * 23, {});
    fx.mvArr.assign(85 * 8, pipeline::Mv2{0, 0});
    fx.me.total_me_candidate_index = fx.totalCnt.data();
    fx.me.me_mv_array = fx.mvArr.data();
    fx.me.me_candidate_array = fx.cands.data();
    return fx;
}
void plantRrmMe(RrmFixture& fx, std::uint32_t block_offset, int ref, int mv_x, int mv_y) {
    fx.totalCnt[block_offset] = 1;
    l16_rdo::MeCandidate& c = fx.cands[block_offset * 23];
    c.direction = 0;
    c.ref0List = 0;
    c.refIdxL0 = static_cast<std::uint8_t>(ref);
    fx.mvArr[block_offset * 8 + ref] = pipeline::Mv2{static_cast<std::int16_t>(mv_x), static_cast<std::int16_t>(mv_y)};
}
int g_choose_calls = 0;
pipeline::Mv2 g_choose_out = {};
void chooseZero(mdc::FlCtx& ctx, std::int32_t ref_pair, pipeline::Mv2 me_mv, pipeline::Mv2* best_pred_mv) {
    (void)ctx;
    (void)ref_pair;
    (void)me_mv;
    g_choose_calls++;
    best_pred_mv[0] = g_choose_out;
}
int g_tree_calls = 0;
pipeline::Mv2 g_tree_out = {};
int g_tree_err = 0;
int treeStub(mdc::FlCtx& ctx, const mdc::MdSubpelParams& p, pipeline::Mv2 start, pipeline::Mv2* best) {
    (void)ctx;
    (void)p;
    (void)start;
    g_tree_calls++;
    *best = g_tree_out;
    return g_tree_err;
}
}  // namespace

// trip 17: read_refine_me_mvs_light_pd1 (product_coding_loop.c:2685-:2760).
TEST_CASE("l6 mdc readRefineMeMvsLightPd1 runs subpel and books the mv slots") {
    RrmFixture fx = makeRrm(3, -2);  // the exact match at integer (+3, -2) -> mv (24, -16)
    plantRrmMe(fx, 5, 0, 3, -2);

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.blk_org_x = 16;
    ctx.blk_org_y = 16;
    ctx.totRefFrameTypes = 1;
    ctx.refFrameTypeArr[0] = amvp::kLastFrame;  // single ref: rf[1] = NONE
    ctx.refPicArr[0][0] = &fx.refP;
    ctx.mdSubpelSearchMethod = mdc::kSubpelTree;  // the tree path
    ctx.mdSubpelMinBlkSz = 4;
    g_choose_calls = 0;
    g_tree_calls = 0;
    g_tree_out.x = 24;
    g_tree_out.y = -16;
    g_tree_err = 123;

    mdc::MdSubPelCtrls sub{};
    sub.enabled = 1;
    mdc::readRefineMeMvsLightPd1(&ctx, fx.input, &fx.me, 5, 5 * 23, 4, 8, 100, chooseZero, treeStub, sub, 0, 0, 16,
                                 16);
    CHECK(g_tree_calls == 1);
    CHECK(g_choose_calls == 1);
    CHECK(ctx.postSubpelMeMvCost[0][0] == 123);
    CHECK(ctx.md_me_dist == 123);
    CHECK(ctx.sbMeMv[0][0].x == 24);
    CHECK(ctx.sbMeMv[0][0].y == -16);
    CHECK(ctx.ref_mv.x == 0);
    CHECK(ctx.ref_mv.y == 0);  // no_mv_stack via shut_fast_rate = 0 + the stub writes (0,0)
    // shut_fast_rate skips the choose call and zeroes the ref mv.
    ctx.shut_fast_rate = 1;
    g_choose_calls = 0;
    g_tree_calls = 0;
    mdc::readRefineMeMvsLightPd1(&ctx, fx.input, &fx.me, 5, 5 * 23, 4, 8, 100, chooseZero, treeStub, sub, 0, 0, 16,
                                 16);
    CHECK(g_choose_calls == 0);
    CHECK(g_tree_calls == 1);
    CHECK(ctx.ref_mv.as_int == 0);

    // The skip_subpel gate: sq_size <= min_blk_sz -> no subpel, the raw
    // ME mv is booked (clipped).
    ctx.shut_fast_rate = 0;
    ctx.geom.sq_size = 4;
    ctx.mdSubpelMinBlkSz = 8;
    g_tree_calls = 0;
    mdc::readRefineMeMvsLightPd1(&ctx, fx.input, &fx.me, 5, 5 * 23, 4, 8, 100, chooseZero, treeStub, sub, 0, 0, 16,
                                 16);
    CHECK(g_tree_calls == 0);
    CHECK(ctx.md_me_dist == (std::uint32_t)~0);
    CHECK(ctx.sbMeMv[0][0].x == 24);
    CHECK(ctx.sbMeMv[0][0].y == -16);
}

// trip 18: read_refine_me_mvs (product_coding_loop.c:2764-:2887). The
// three me_mv derivation branches, the nsq/sq dispatch on b_w_ne_h, the
// subpel/fp-me-dist fork, and the PART_N sq write-back.
TEST_CASE("l6 mdc readRefineMeMvs derives the me_mv per branch and dispatches nsq/sq") {
    RrmFixture fx = makeRrm(0, 0);  // the exact match at (0,0) -> mv 0
    plantRrmMe(fx, 5, 0, 0, 0);

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X8;  // b_w_ne_h, not the 64x128 pair
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 16;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    ctx.geom_offset_x = 0;
    ctx.geom_offset_y = 0;
    ctx.totRefFrameTypes = 1;
    ctx.refFrameTypeArr[0] = amvp::kLastFrame;
    ctx.refPicArr[0][0] = &fx.refP;
    ctx.meBlockOffset = 5;
    ctx.meCandOffset = 5 * 23;
    ctx.mdSubpelSearchMethod = mdc::kSubpelTree;
    ctx.md_subpel_skip_diag_refinement = 3;  // MV_COST_OPT: table-free mv err
    ctx.enableMe8x8 = 1;
    ctx.enableMe16x16 = 1;
    g_choose_calls = 0;
    g_tree_calls = 0;
    g_tree_out.x = 0;
    g_tree_out.y = 0;
    g_tree_err = 55;

    mdc::MdSubPelCtrls sub{};
    sub.enabled = 0;  // the fp_me_dist fallback path
    mdc::MdNsqCtrls nsq{};
    nsq.enabled = 1;
    nsq.dist_type = mdc::DIST_SAD;
    nsq.full_pel_search_width = 0;
    nsq.full_pel_search_height = 0;
    nsq.enable_psad = 0;
    mdc::MdSqCtrls sq{};
    sq.enabled = 1;

    // Branch (a): blk_avail_sqi && b_w_ne_h -> the sq carrier MV rounded;
    // the NSQ search then finds the exact match at (0,0) (SAD 0 + err 0)
    // and the ladder keeps it.
    ctx.sqSbMeMv[0][0].x = 11;  // (11 + 4) & ~7 = 8
    ctx.sqSbMeMv[0][0].y = -5;  // (-5 + 4) & ~7 = -8
    ctx.updatedEnablePme = 1;
    ctx.fpMeDist[0][0] = 999;
    mdc::readRefineMeMvs(&ctx, fx.input, &fx.me, 4, 8, 23, 100, chooseZero, treeStub, sub, nsq, sq, 0, 0, 16, 16,
                         true, false);
    CHECK(g_choose_calls == 1);
    CHECK(g_tree_calls == 0);  // subpel disabled
    CHECK(ctx.fpMeMv[0][0].x == 0);
    CHECK(ctx.fpMeMv[0][0].y == 0);
    // The fp_me_dist fallback ran (subpel off + updated_enable_pme): the
    // variance at the exact match is 0 + the mv err 0.
    CHECK(ctx.fpMeDist[0][0] == 0);
    CHECK(ctx.sbMeMv[0][0].x == 0);
    CHECK(ctx.sbMeMv[0][0].y == 0);
    CHECK(ctx.subMeMv[0][0].x == 0);
    // shape == PART_N -> the sq write-back.
    ctx.shape = 0;  // PART_N
    CHECK(ctx.sqSbMeMv[0][0].x == 0);
    CHECK(ctx.sqSbMeMv[0][0].y == 0);

    // Branch (c): sqi unavailable -> the me_mv_array read (0,0 here).
    ctx.shape = 3;  // not PART_N
    ctx.sqSbMeMv[0][0].x = 77;
    ctx.sqSbMeMv[0][0].y = 77;
    ctx.fpMeDist[0][0] = 999;
    mdc::readRefineMeMvs(&ctx, fx.input, &fx.me, 4, 8, 23, 100, chooseZero, treeStub, sub, nsq, sq, 0, 0, 16, 16,
                         false, false);
    CHECK(ctx.fpMeMv[0][0].x == 0);
    CHECK(ctx.fpMeMv[0][0].y == 0);
    CHECK(ctx.sqSbMeMv[0][0].x == 77);  // not PART_N -> untouched

    // Branch (b): BLOCK_4X4 with a tested parent -> the sq MV rounded;
    // the 4x4 block takes neither NSQ (b_w_ne_h false) nor SQ.
    ctx.geom.bsize = entropy::BLOCK_4X4;
    ctx.geom.bwidth = 4;
    ctx.geom.bheight = 4;
    ctx.geom.sq_size = 4;
    ctx.sqSbMeMv[0][0].x = 11;
    ctx.sqSbMeMv[0][0].y = -5;
    ctx.fpMeDist[0][0] = 999;
    mdc::readRefineMeMvs(&ctx, fx.input, &fx.me, 4, 8, 23, 100, chooseZero, treeStub, sub, nsq, sq, 0, 0, 16, 16,
                         false, true);
    CHECK(ctx.fpMeMv[0][0].x == 8);
    CHECK(ctx.fpMeMv[0][0].y == -8);
}

// trip 19: get_sb_tpl_inter_stats (product_coding_loop.c:2895-:2955). The
// SB walk over the flat TPL stats array: the dispenser level -> block
// size/step, the intra/inter classification (is_intra_mode vs
// NEARESTMV), the per-list max ref idx and the inter percentage.
TEST_CASE("l6 mdc getSbTplInterStats walks the SB grid and classifies inter") {
    // A 64x64 SB at origin (0,0); dispenser level 0 -> 16x16 blocks, step
    // 1: 4x4 = 16 blocks in a 128-wide aligned grid.
    std::vector<mdc::TplSrcStatsWindow> stats(8 * 128);
    for (auto& s : stats) {
        s.best_mode = l16_rdo::DC_PRED;   // intra
        s.best_rf_idx = 0;
    }
    // Make blocks (1,0) and (2,1) inter: list 1 ref 2 and list 0 ref 3.
    stats[0 * 128 + 1] = mdc::TplSrcStatsWindow{l16_rdo::NEARESTMV, 6};   // list 1, ref 2
    stats[1 * 128 + 2] = mdc::TplSrcStatsWindow{l16_rdo::NEWMV, 3};       // list 0, ref 3

    mdc::TplPcsWindow ppcs{};
    ppcs.tpl_enable = 1;
    ppcs.tpl_src_data_ready = 1;
    ppcs.disable_intra_pred_nref = 0;
    ppcs.temporal_layer_index = 1;
    ppcs.hierarchical_levels = 2;
    ppcs.aligned_width = 2048;  // aligned16_width = 128
    ppcs.dispenser_search_level = 0;
    ppcs.sb_width = 64;
    ppcs.sb_height = 64;
    ppcs.tpl_src_stats = stats.data();
    ppcs.tpl_src_stride = 128;

    std::uint8_t inter_sel = 0, max0 = 0, max1 = 0;
    bool ok = mdc::getSbTplInterStats(ppcs, 0, 0, &inter_sel, &max0, &max1);
    CHECK(ok);
    CHECK(inter_sel == (2 * 100) / 16);
    CHECK(max0 == 3);
    CHECK(max1 == 2);

    // The gate: tpl off -> false and the outs untouched.
    mdc::TplPcsWindow off = ppcs;
    off.tpl_enable = 0;
    inter_sel = 7;
    CHECK_FALSE(mdc::getSbTplInterStats(off, 0, 0, &inter_sel, &max0, &max1));
    CHECK(inter_sel == 7);

    // The disable_intra_pred_nref gate at the top temporal layer.
    mdc::TplPcsWindow nref = ppcs;
    nref.temporal_layer_index = 2;
    nref.hierarchical_levels = 2;
    nref.disable_intra_pred_nref = 1;
    CHECK_FALSE(mdc::getSbTplInterStats(nref, 0, 0, &inter_sel, &max0, &max1));

    // The dispenser level 2: 64-blocks, step 4 - a 64x64 SB holds exactly
    // ONE block (the (0,0) one), so the single visited slot decides.
    std::vector<mdc::TplSrcStatsWindow> stats2(16 * 128);
    for (auto& s : stats2) {
        s.best_mode = l16_rdo::PAETH_PRED;
        s.best_rf_idx = 0;
    }
    stats2[0] = mdc::TplSrcStatsWindow{l16_rdo::NEARESTMV, 5};  // rf_idx 5 = list 1, ref 1
    mdc::TplPcsWindow lv2 = ppcs;
    lv2.dispenser_search_level = 2;
    lv2.tpl_src_stats = stats2.data();
    ok = mdc::getSbTplInterStats(lv2, 0, 0, &inter_sel, &max0, &max1);
    CHECK(ok);
    CHECK(inter_sel == 100);
    CHECK(max0 == 0);
    CHECK(max1 == 1);
}

// trip 20: perform_md_reference_pruning (product_coding_loop.c:2957-:3045).
// The early-distortion collection, the closest-multiplier shortcut and the
// deviation-threshold branch over the full (group, list, ref) grid.
TEST_CASE("l6 mdc performMdReferencePruning fills the filtering verdicts") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.totRefFrameTypes = 2;
    ctx.refFrameTypeArr[0] = amvp::kLastFrame;    // list 0 ref 0
    ctx.refFrameTypeArr[1] = amvp::kBwdrefFrame;  // list 1 ref 0
    ctx.meBlockOffset = 5;
    ctx.meCandOffset = 5 * 23;

    RrmFixture fx = makeRrm(0, 0);
    fx.totalCnt[5] = 1;  // ME data present for the block
    l16_rdo::MeCandidate& c = fx.cands[5 * 23];
    c.direction = 0;
    c.ref0List = 0;
    c.refIdxL0 = 0;

    ctx.bestFpMvpDist[0][0] = 1000;
    ctx.bestFpMvpDist[1][0] = 2000;
    ctx.fpMeDist[0][0] = 800;   // the ME data present -> min 800
    ctx.fpMeDist[1][0] = 3000;  // present too -> min(3000, 2000) = 2000

    l16_rdo::RefPruningCtrls pruning{};
    // check_closest_multiplier = 0 -> the deviation branch.
    pruning.maxDevToBest[0] = 50;              // PA_ME_GROUP
    for (int g = 1; g < TOT_INTER_GROUP; ++g) pruning.maxDevToBest[g] = (std::uint32_t)~0;
    pruning.useTplInfoOffset = 0;
    pruning.checkClosestMultiplier = 0;

    mdc::performMdReferencePruning(&ctx, pruning, &fx.me, nullptr, 30);
    // min_dist = 800. dev[l0r0] = 0 -> every group: 0 < th -> do_ref=1.
    // dev[l1r0] = (2000-800)*100/800 = 150 -> do_ref only where th > 150:
    // gi=0 th=50 -> no; gi!=0 th=~0 -> yes.
    for (int g = 0; g < TOT_INTER_GROUP; ++g) {
        CHECK(ctx.refFilteringRes[g][0][0] == 1);
        CHECK(ctx.refFilteringRes[g][1][0] == (g == 0 ? 0 : 1));
        // ri != 0 slots keep the 0xFE preset: dev is huge, so the th =
        // ~0 groups enable them and th = 50 does not (the reference's own
        // preset interaction).
        CHECK(ctx.refFilteringRes[g][0][1] == (g == 0 ? 0 : 1));
    }

    // The closest-multiplier shortcut: th = 1 * 64 * 30 / 24 = 80; both
    // early[0] (800) and early[4] (2000) are >= 80 -> the shortcut does
    // NOT fire. Make the distortions tiny to fire it.
    ctx.bestFpMvpDist[0][0] = 10;
    ctx.bestFpMvpDist[1][0] = 20;
    ctx.fpMeDist[0][0] = 5;
    ctx.fpMeDist[1][0] = 6;
    pruning.checkClosestMultiplier = 1;
    mdc::performMdReferencePruning(&ctx, pruning, &fx.me, nullptr, 30);
    // ri == 0 (every list) + every group -> do_ref = 1; ri != 0: the shortcut writes ri==0 always, plus every slot for
    // the th = ~0 groups (g != 0 here).
    for (int g = 0; g < TOT_INTER_GROUP; ++g) {
        CHECK(ctx.refFilteringRes[g][0][0] == 1);
        CHECK(ctx.refFilteringRes[g][1][0] == 1);
        // ri != 0: the shortcut writes ri==0 always, plus every slot for
        // the th = ~0 groups (g != 0 here).
        CHECK(ctx.refFilteringRes[g][0][2] == (g == 0 ? 0 : 1));
    }

    // The mixed case: only early[0] under th -> the shortcut must NOT
    // fire (the conjunction), so the list-1 verdicts follow the deviation
    // branch (dev[l1r0] = (2000-800)*100/800 = 150 -> th 50 rejects g0).
    ctx.bestFpMvpDist[0][0] = 10;
    ctx.bestFpMvpDist[1][0] = 2000;
    ctx.fpMeDist[0][0] = 5;
    ctx.fpMeDist[1][0] = 3000;
    mdc::performMdReferencePruning(&ctx, pruning, &fx.me, nullptr, 30);
    CHECK(ctx.refFilteringRes[0][0][0] == 1);  // early[0] = 5 < 80... no wait
    CHECK(ctx.refFilteringRes[0][1][0] == 0);  // the deviation branch: 150 > 50
    CHECK(ctx.refFilteringRes[1][1][0] == 1);  // th = ~0
    pruning.checkClosestMultiplier = 0;

    // The TPL offset: use_tpl_info_offset with a tpl window whose TPL
    // blocks picked list-0 refs only -> sb_max_list1 = 0, so the list-1
    // ref-1 pair gains the offset and its threshold drops below the dev.
    std::vector<mdc::TplSrcStatsWindow> stats(8 * 128);
    for (auto& s : stats) {
        s.best_mode = l16_rdo::NEARESTMV;
        s.best_rf_idx = 0;  // list 0 ref 0
    }
    mdc::TplPcsWindow tpl{};
    tpl.tpl_enable = 1;
    tpl.tpl_src_data_ready = 1;
    tpl.temporal_layer_index = 0;
    tpl.hierarchical_levels = 0;
    tpl.aligned_width = 2048;
    tpl.dispenser_search_level = 0;
    tpl.sb_width = 64;
    tpl.sb_height = 64;
    tpl.tpl_src_stats = stats.data();
    tpl.tpl_src_stride = 128;
    ctx.totRefFrameTypes = 3;
    ctx.refFrameTypeArr[2] = amvp::kAltref2Frame;  // list 1 ref 1
    pruning.checkClosestMultiplier = 0;
    pruning.useTplInfoOffset = 30;
    for (int g = 0; g < TOT_INTER_GROUP; ++g) pruning.maxDevToBest[g] = 100;
    ctx.bestFpMvpDist[0][0] = 1000;
    ctx.bestFpMvpDist[1][0] = 1000;
    ctx.bestFpMvpDist[1][1] = 1360;  // dev = (1360-800)*100/800 = 70
    ctx.fpMeDist[0][0] = 800;
    ctx.fpMeDist[1][0] = 800;
    mdc::performMdReferencePruning(&ctx, pruning, &fx.me, &tpl, 30);
    // dev[l0r0] = 0 < 100 -> 1; dev[l1r0] = 0 < 100 -> 1; dev[l1r1] = 70:
    // the offset 30 drops th to 70 -> 70 < 70 false -> 0.
    CHECK(ctx.refFilteringRes[0][0][0] == 1);
    CHECK(ctx.refFilteringRes[0][1][0] == 1);
    CHECK(ctx.refFilteringRes[0][1][1] == 0);
    // Without the TPL window the same dev passes th = 100.
    mdc::performMdReferencePruning(&ctx, pruning, &fx.me, nullptr, 30);
    CHECK(ctx.refFilteringRes[0][1][1] == 1);
}

// trip 21: build_single_ref_mvp_array (product_coding_loop.c:3050-:3141).
// The NEAREST + dedup'd NEAR injection, the rounding + clip, the
// shut_fast_rate single-{0} path and the best-FP-MVP selection.
TEST_CASE("l6 mdc buildSingleRefMvpArray injects the nearest and near MVPs") {
    RrmFixture fx = makeRrm(4, 0);  // the exact match at integer (+4, 0) -> mv (32, 0)
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.blk_org_x = 40;
    ctx.blk_org_y = 40;
    ctx.totRefFrameTypes = 1;
    ctx.refFrameTypeArr[0] = amvp::kLastFrame;
    ctx.refPicArr[0][0] = &fx.refP;

    // The ref_mv_stack for LAST_FRAME (frame_type 1): NEAREST (-32, 0)
    // (the exact match: ref(x) = src(x+4) minimizes at dx = -4), NEAR[0]
    // (24, 0), NEAR[1] (-32, 0) (a NEAREST duplicate -> dedup'd).
    pipeline::Mv2 stack[3];
    stack[0] = pipeline::Mv2{-32, 0};
    stack[1] = pipeline::Mv2{24, 0};
    stack[2] = pipeline::Mv2{-32, 0};
    mdc::MdRefMvStack rms{};
    rms.thisMv[amvp::kLastFrame] = stack;

    std::vector<pipeline::Mv2> mvp(8);
    ctx.mvpArr[0][0] = mvp.data();

    mdc::buildSingleRefMvpArray(&ctx, fx.input, 100, rms);
    CHECK(ctx.mvpCnt[0][0] == 2);  // NEAR[1] dedup'd against NEAREST
    CHECK(mvp[0].x == -32);
    CHECK(mvp[0].y == 0);
    CHECK(mvp[1].x == 24);
    CHECK(mvp[1].y == 0);
    // The best-FP-MVP: the (-32, 0) MVP sits on the exact match -> var 0.
    CHECK(ctx.bestFpMvpIdx[0][0] == 0);
    CHECK(ctx.bestFpMvpDist[0][0] == 0);

    // shut_fast_rate: the single {0} MVP, count 1.
    ctx.shut_fast_rate = 1;
    mdc::buildSingleRefMvpArray(&ctx, fx.input, 100, rms);
    CHECK(ctx.mvpCnt[0][0] == 1);
    CHECK(mvp[0].as_int == 0);
}

// trip 22: pme_search (product_coding_loop.c:3150-:3325). The early-exit
// chain (the mvp-direction check, the pre/post fp dev gates), the qp-
// scaled search area and the md_pme_dist fold.
TEST_CASE("l6 mdc pmeSearch runs the early-exit chain and the full-pel search") {
    RrmFixture fx = makeRrm(0, 0);  // the exact match at (0,0) -> mv 0
    plantRrmMe(fx, 5, 0, 0, 0);

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 8;
    ctx.geom.sq_size = 8;
    ctx.blk_org_x = 16;
    ctx.blk_org_y = 16;
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    ctx.totRefFrameTypes = 1;
    ctx.refFrameTypeArr[0] = amvp::kLastFrame;
    ctx.refPicArr[0][0] = &fx.refP;
    ctx.meBlockOffset = 5;
    ctx.meCandOffset = 5 * 23;
    ctx.md_subpel_skip_diag_refinement = 3;
    ctx.full_lambda_md[0] = 1024;
    ctx.md_pme_dist = (std::uint32_t)~0;
    std::vector<pipeline::Mv2> mvp(8);
    ctx.mvpArr[0][0] = mvp.data();
    mvp[0] = pipeline::Mv2{0, 0};  // the best MVP: the exact match
    ctx.mvpCnt[0][0] = 1;
    ctx.bestFpMvpIdx[0][0] = 0;
    ctx.bestFpMvpDist[0][0] = 0;
    ctx.fpMeMv[0][0].x = 0;
    ctx.fpMeMv[0][0].y = 0;
    ctx.fpMeDist[0][0] = 0;  // the ME MV is already perfect
    ctx.subMeMv[0][0].x = 0;
    ctx.subMeMv[0][0].y = 0;
    ctx.postSubpelMeMvCost[0][0] = 77;

    for (int l = 0; l < 2; ++l) for (int r = 0; r < 4; ++r) ctx.pmeResDist[l][r] = (std::uint32_t)~0;  // the caller's reset
    mdc::MdPmeCtrls pme{};
    pme.dist_type = mdc::DIST_SAD;
    pme.full_pel_search_width = 8;
    pme.full_pel_search_height = 8;
    pme.early_check_mv_th_multiplier = (-2147483647 - 1);  // off
    pme.pre_fp_pme_to_me_cost_th = 50;
    pme.pre_fp_pme_to_me_mv_th = 4;
    pme.post_fp_pme_to_me_cost_th = 50;
    pme.post_fp_pme_to_me_mv_th = 4;
    pme.enable_psad = 0;
    pme.sa_q_weight = 0;

    mdc::MdSubPelCtrls subPme{};
    subPme.enabled = 0;
    mdc::MdSubPelCtrls subMe{};
    subMe.subpel_search_method = mdc::kSubpelTree;

    g_choose_calls = 0;
    g_tree_calls = 0;
    l16_rdo::RefPruningCtrls pruning{};
    l16_rdo::RefFilteringRes filtering = {};
    for (int g = 0; g < TOT_INTER_GROUP; ++g)
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) filtering[g][l][r].doRef = 1;  // every ref valid

    // The pre-FP gate: the ME MV == the best MVP and dev = ((1-1)*100)/1
    // = 0 < 50 -> PME = ME_MV, no search.
    mdc::pmeSearch(&ctx, fx.input, &fx.me, pme, subPme, 100, 30, 0, 0, 1, pruning, filtering, treeStub, subMe,
                   chooseZero, 0, 0, 16, 16);
    CHECK(g_tree_calls == 0);
    CHECK(ctx.validPmeMv[0][0] == 1);
    CHECK(ctx.pmeResDist[0][0] == 77);
    CHECK(ctx.bestPmeMv[0][0].x == 0);
    CHECK(ctx.md_pme_dist == 77);

    // The full search: make the ME MV far away so the pre gate misses.
    ctx.fpMeMv[0][0].x = 400;
    ctx.fpMeMv[0][0].y = 0;
    ctx.fpMeDist[0][0] = 5000;
    ctx.md_pme_dist = (std::uint32_t)~0;
    for (int l = 0; l < 2; ++l) for (int r = 0; r < 4; ++r) ctx.pmeResDist[l][r] = (std::uint32_t)~0;
    g_tree_calls = 0;
    g_tree_out.x = 8;
    g_tree_out.y = 0;
    g_tree_err = 99;
    subPme.enabled = 1;
    mdc::pmeSearch(&ctx, fx.input, &fx.me, pme, subPme, 100, 30, 0, 0, 1, pruning, filtering, treeStub, subMe,
                   chooseZero, 0, 0, 16, 16);
    // The post-FP gate: |400 - 8| = 392 > 4 and dev = ((? - 5000+..)*100)/
    // ... the post mv th misses -> the search result books.
    CHECK(g_tree_calls == 1);
    CHECK(ctx.bestPmeMv[0][0].x == 8);
    CHECK(ctx.validPmeMv[0][0] == 1);
    CHECK(ctx.pmeResDist[0][0] == 99);
    CHECK(ctx.md_pme_dist == 99);

    // The pme_ref0_only skip: a LAST2 (list 0 ref 1) pair is skipped
    // entirely (no search, no verdict) while LAST (ref 0) runs.
    ctx.totRefFrameTypes = 2;
    ctx.refFrameTypeArr[1] = amvp::kLast2Frame;  // list 0 ref 1
    ctx.bestFpMvpDist[0][1] = 10;
    ctx.fpMeDist[0][1] = 5;
    ctx.md_pme_dist = (std::uint32_t)~0;
    for (int l = 0; l < 2; ++l) for (int r = 0; r < 4; ++r) ctx.pmeResDist[l][r] = (std::uint32_t)~0;
    g_tree_calls = 0;
    mdc::pmeSearch(&ctx, fx.input, &fx.me, pme, subPme, 100, 30, 0, 1, 1, pruning, filtering, treeStub, subMe,
                   chooseZero, 0, 0, 16, 16);
    CHECK(g_tree_calls == 1);  // only the ref-0 pair reached the search
    CHECK(ctx.validPmeMv[0][1] == 0);  // the skipped pair never set a verdict
    CHECK(ctx.pmeResDist[0][1] == (std::uint32_t)~0);
}

// trip 23: the inverse-recon chain (product_coding_loop.c:695-:953 +
// full_loop.c:1755-:1789 + inv_transforms.c:3139-:3165). The 8-bit wrapper
// routes through the landed l3 invTxfmAddStagingHb; the test verifies the
// recon = pred + invTxfm2dAdd composition against the landed l3 inverse.
TEST_CASE("l6 mdc invTransformReconWrapper 8bit composes the staging inverse") {
    const int N = 8;
    std::vector<std::int32_t> coeff(N * N, 0);
    // A DCT_DCT-ish sparse pattern: DC 1000, one AC 500.
    coeff[0] = 1000;
    coeff[1] = 500;
    std::vector<std::uint8_t> predBuf(N * N);
    std::vector<std::uint8_t> reconBuf(N * N);
    for (int i = 0; i < N * N; ++i) predBuf[i] = static_cast<std::uint8_t>(i * 7 + 1);

    mdc::invTransformReconWrapper(coeff.data(), 0, predBuf.data(), 0, N, reconBuf.data(), 0, N, false,
                                  entropy::TX_8X8, entropy::DCT_DCT, 2, false);

    // The landed l3 twin: the same dqcoeff through invTxfm2dAdd8x8 + pred.
    std::vector<std::int32_t> dq(N * N, 0);
    std::memcpy(dq.data(), coeff.data(), sizeof(std::int32_t) * N * N);
    std::vector<std::uint16_t> recon16(N * N);
    transforms::invTxfm2dAddHb(dq.data(), recon16.data(), N, transforms::TxSize::TX_8X8,
                               transforms::TxType::DCT_DCT, 8);
    for (int i = 0; i < N * N; ++i) {
        const int want = std::clamp<int>(predBuf[i] + recon16[i], 0, 255);
        CHECK(reconBuf[i] == want);
    }
}

TEST_CASE("l6 mdc invTransformReconWrapper forces the eob when r != w") {
    const int N = 8;
    std::vector<std::int32_t> coeff(N * N, 0);
    coeff[0] = 1000;  // eob 1 would zero everything else; the forced eob copies all
    std::vector<std::uint8_t> predBuf(N * N, 0);
    std::vector<std::uint8_t> reconBuf(N * N, 0);
    // r != w: the recon writes into a separate buffer.
    mdc::invTransformReconWrapper(coeff.data(), 0, predBuf.data(), 0, N, reconBuf.data(), 0, N, false,
                                  entropy::TX_8X8, entropy::DCT_DCT, 1, false);
    // The staging path with the forced max eob (64) replicates the full
    // inverse; the same coeff with eob 1 through the landed twin:
    std::vector<std::int32_t> dq(N * N, 0);
    std::memcpy(dq.data(), coeff.data(), sizeof(std::int32_t) * N * N);
    std::vector<std::uint16_t> recon16(N * N, 0);
    transforms::TxfmParamHb p{};
    p.txType = transforms::TxType::DCT_DCT;
    p.txSize = transforms::TxSize::TX_8X8;
    p.eob = mdc::av1GetMaxEob(entropy::TX_8X8);
    p.lossless = 0;
    p.bd = 8;
    p.isHbd = 1;
    transforms::invTxfmAddStagingHb(dq.data(), predBuf.data(), N, reconBuf.data(), N, p);
    std::vector<std::uint16_t> recon16b(N * N);
    transforms::invTxfm2dAddHb(dq.data(), recon16b.data(), N, transforms::TxSize::TX_8X8,
                               transforms::TxType::DCT_DCT, 8);
    for (int i = 0; i < N * N; ++i) {
        CHECK(reconBuf[i] == std::clamp<int>(recon16b[i], 0, 255));
    }
    CHECK(mdc::av1GetMaxEob(entropy::TX_8X8) == 64);
    CHECK(mdc::av1GetMaxEob(entropy::TX_64X64) == 1024);
    CHECK(mdc::av1GetMaxEob(entropy::TX_16X64) == 512);

    // Mutation-audit discriminators. The forced-eob rule is only observable
    // at TX_4X4 LOSSLESS - there eob > 1 vs eob <= 1 selects iwht4x4_16 vs
    // iwht4x4_1, and iwht4x4_1 ignores every coefficient but in[0]; at every
    // other size the staging inverse consumes eob not at all (equivalence,
    // recorded in tools/mutation_l6_l9.txt).
    // (a) r != w, TX_4X4 lossless, eob 1, AC present: the forced max eob
    // (16) runs the full WHT - equals the staging twin at that eob.
    std::vector<std::int32_t> coeffAc(16, 0);
    coeffAc[0] = 100;
    coeffAc[1] = 40;
    std::vector<std::uint8_t> predAc(16, 0), reconAc(16, 0);
    mdc::invTransformReconWrapper(coeffAc.data(), 0, predAc.data(), 0, 4, reconAc.data(), 0, 4,
                                  false, entropy::TX_4X4, entropy::DCT_DCT, 1, true);
    std::vector<std::uint8_t> wantAc(16, 0);
    std::vector<std::int32_t> dq4(16, 0);
    std::memcpy(dq4.data(), coeffAc.data(), sizeof(std::int32_t) * 16);
    transforms::TxfmParamHb pF{};
    pF.txType = transforms::TxType::DCT_DCT;
    pF.txSize = transforms::TxSize::TX_4X4;
    pF.eob = mdc::av1GetMaxEob(entropy::TX_4X4);
    pF.lossless = 1;
    pF.bd = 8;
    pF.isHbd = 1;
    transforms::invTxfmAddStagingHb(dq4.data(), predAc.data(), 4, wantAc.data(), 4, pF);
    int acDiff = 0;
    for (int i = 0; i < 16; ++i) {
        if (reconAc[i] != wantAc[i]) ++acDiff;
    }
    CHECK(acDiff == 0);
    CHECK(mdc::av1GetMaxEob(entropy::TX_4X4) == 16);
    // (b) r == w does NOT force the eob: the in-place path with eob 1 must
    // match a staging twin run at the SAME eob 1 (an inverted condition
    // would force the max eob and take the full-WHT branch).
    std::vector<std::uint8_t> bufInPlace(16, 0), wantInPlace(16, 0);
    mdc::invTransformReconWrapper(coeffAc.data(), 0, bufInPlace.data(), 0, 4,
                                  bufInPlace.data(), 0, 4, false, entropy::TX_4X4,
                                  entropy::DCT_DCT, 1, true);
    transforms::TxfmParamHb p1{};
    p1.txType = transforms::TxType::DCT_DCT;
    p1.txSize = transforms::TxSize::TX_4X4;
    p1.eob = 1;
    p1.lossless = 1;
    p1.bd = 8;
    p1.isHbd = 1;
    std::vector<std::uint8_t> zeroInPlace(16, 0);
    transforms::invTxfmAddStagingHb(dq4.data(), zeroInPlace.data(), 4, wantInPlace.data(), 4, p1);
    int inPlaceDiff = 0;
    for (int i = 0; i < 16; ++i) {
        if (bufInPlace[i] != wantInPlace[i]) ++inPlaceDiff;
    }
    CHECK(inPlaceDiff == 0);
}

// trip 24: av1_perform_inverse_transform_recon_luma (product_coding_loop.c
// :695-:752): the txOrg walk, the has_coeff/else-copy branches, and the
// recon = pred + inverse composition at 16x16 tx_depth 0.
TEST_CASE("l6 mdc av1PerformInverseTransformReconLuma composes the recon") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.sq_size = 16;
    ctx.blk_org_x = 32;
    ctx.blk_org_y = 32;
    ctx.sb_origin_x = 0;
    ctx.sb_origin_y = 0;
    pipeline::buildTxOrg();
    std::vector<std::uint8_t> cflTemp(64 * 64, 0);
    ctx.cfl_temp_luma_recon = cflTemp.data();

    const int STRIDE = 64;
    std::vector<std::uint8_t> predBuf(STRIDE * 64);
    std::vector<std::uint8_t> reconBuf(64 * STRIDE);
    for (int i = 0; i < STRIDE * 64; ++i) predBuf[i] = static_cast<std::uint8_t>(i * 3 + 5);

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    cand.tx_depth = 0;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred.buf = predBuf.data();
    bf.pred.stride = STRIDE;
    bf.recon.buf = reconBuf.data();
    bf.recon.stride = STRIDE;
    std::vector<std::int32_t> coeff(16 * 16, 0);
    bf.rec_coeff.buf = reinterpret_cast<std::uint8_t*>(coeff.data());
    bf.rec_coeff.stride = STRIDE;
    bf.y_has_coeff = 1;
    bf.eob_y[0] = 3;
    bf.transform_type[0] = static_cast<std::uint8_t>(entropy::DCT_DCT);
    coeff[0] = 800;
    coeff[1] = -300;

    mdc::av1PerformInverseTransformReconLuma(&ctx, &bf);

    // The landed l3 twin: the 16x16 inverse of the same dqcoeff + pred.
    std::vector<std::uint16_t> recon16(16 * 16);
    transforms::invTxfm2dAddHb(coeff.data(), recon16.data(), 16, transforms::TxSize::TX_16X16,
                               transforms::TxType::DCT_DCT, 8);
    // The txOrg origin for (16X16, intra, depth 0) is (0, 0) - the recon
    // lands in the CFL temp buffer at the block origin (32, 32) in the
    // 64-strided buffer; the PRED read is at the candidate buffer origin
    // (the per-candidate buffer models the block at (0,0)).
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            const int want = std::clamp<int>(predBuf[r * STRIDE + c] + recon16[r * 16 + c], 0, 255);
            CHECK(cflTemp[(32 + r) * STRIDE + 32 + c] == want);
        }

    // The no-coeff branch: the pred copies into the CFL temp.
    bf.y_has_coeff = 0;
    for (int i = 0; i < 64 * STRIDE; ++i) cflTemp[i] = 0xEE;
    mdc::av1PerformInverseTransformReconLuma(&ctx, &bf);
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            CHECK(cflTemp[(32 + r) * STRIDE + 32 + c] == predBuf[r * STRIDE + c]);
        }
}

// trip 25: av1_perform_inverse_transform_recon (product_coding_loop.c
// :754-:953): the luma + chroma walk at 32x32 (uv tx 16x16), all three
// has_coeff branches through the landed l3 twins.
TEST_CASE("l6 mdc av1PerformInverseTransformRecon composes luma and chroma recon") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.sq_size = 32;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.has_uv = 1;
    ctx.uv_mode = 1;  // CHROMA_MODE_1
    ctx.mds_subres_step = 0;
    pipeline::buildTxOrg();

    const int STRIDE = 64;
    const int UVSTRIDE = 32;
    std::vector<std::uint8_t> predBuf(STRIDE * 64);
    std::vector<std::uint8_t> predU(UVSTRIDE * 32);
    std::vector<std::uint8_t> predV(UVSTRIDE * 32);
    std::vector<std::uint8_t> reconY(STRIDE * 64);
    std::vector<std::uint8_t> reconU(UVSTRIDE * 32);
    std::vector<std::uint8_t> reconV(UVSTRIDE * 32);
    for (int i = 0; i < STRIDE * 64; ++i) predBuf[i] = static_cast<std::uint8_t>(i * 3 + 5);
    for (int i = 0; i < UVSTRIDE * 32; ++i) {
        predU[i] = static_cast<std::uint8_t>(i * 5 + 1);
        predV[i] = static_cast<std::uint8_t>(i * 7 + 2);
    }

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    cand.tx_depth = 0;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred.buf = predBuf.data();
    bf.pred.stride = STRIDE;
    bf.pred.u_buf = predU.data();
    bf.pred.v_buf = predV.data();
    bf.pred.u_stride = UVSTRIDE;
    bf.pred.v_stride = UVSTRIDE;
    bf.recon.buf = reconY.data();
    bf.recon.stride = STRIDE;
    bf.recon.u_buf = reconU.data();
    bf.recon.v_buf = reconV.data();
    bf.recon.u_stride = UVSTRIDE;
    bf.recon.v_stride = UVSTRIDE;
    std::vector<std::int32_t> coeffY(32 * 32, 0);
    std::vector<std::int32_t> coeffU(16 * 16, 0);
    std::vector<std::int32_t> coeffV(16 * 16, 0);
    bf.rec_coeff.buf = reinterpret_cast<std::uint8_t*>(coeffY.data());
    bf.rec_coeff.u_buf = reinterpret_cast<std::uint8_t*>(coeffU.data());
    bf.rec_coeff.v_buf = reinterpret_cast<std::uint8_t*>(coeffV.data());
    bf.rec_coeff.stride = STRIDE;
    bf.rec_coeff.u_stride = UVSTRIDE;
    bf.rec_coeff.v_stride = UVSTRIDE;
    bf.eob_y[0] = 5;
    bf.eob_u[0] = 3;
    bf.eob_v[0] = 2;
    bf.transform_type[0] = static_cast<std::uint8_t>(entropy::DCT_DCT);
    bf.transform_type_uv = static_cast<std::uint8_t>(entropy::DCT_DCT);
    coeffY[0] = 900;
    coeffY[3] = -200;
    coeffU[0] = 400;
    coeffV[0] = -300;

    ctx.blk_y_has_coeff = 1;
    ctx.blk_u_has_coeff = 1;
    ctx.blk_v_has_coeff = 1;

    mdc::MdGeom geom = ctx.geom;
    mdc::av1PerformInverseTransformRecon(&ctx, &bf, geom);

    // The oracle: the same TxfmParamHb the wrapper builds (the eob forced
    // to the tx 2d size when r != w, bd 8, isHbd 1), staged through the
    // landed l3 entry on fresh buffers - the core math is pinned by l3's
    // own tests; this pins the offsets, strides and param building.
    auto stageOracle = [](const std::int32_t* coeff, std::uint32_t coeffOff, const std::uint8_t* pred, uint32_t predOff,
                          uint32_t predStride, uint32_t reconStride, entropy::TxSize txSize, std::uint32_t eob) {
        std::vector<std::uint8_t> predCopy(predStride * 64, 0);
        for (int r = 0; r < 32; ++r)
            std::memcpy(predCopy.data() + predOff + r * predStride, pred + predOff + r * predStride, 32);
        std::vector<std::uint8_t> reconCopy(reconStride * 64, 0);
        transforms::TxfmParamHb p{};
        p.txType = transforms::TxType::DCT_DCT;
        p.txSize = static_cast<transforms::TxSize>(txSize);
        p.eob = static_cast<int>(eob);
        p.lossless = 0;
        p.bd = 8;
        p.isHbd = 1;
        transforms::invTxfmAddStagingHb(coeff + coeffOff, predCopy.data() + predOff, predStride,
                                        reconCopy.data() + predOff, reconStride, p);
        return reconCopy;
    };
    {
        const std::vector<std::uint8_t> wantY =
            stageOracle(coeffY.data(), 0, predBuf.data(), 0, STRIDE, STRIDE, entropy::TX_32X32, 1024);
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) CHECK(reconY[r * STRIDE + c] == wantY[r * STRIDE + c]);
        const std::vector<std::uint8_t> wantU = stageOracle(coeffU.data(), 0, predU.data(), 0, UVSTRIDE, UVSTRIDE, entropy::TX_16X16, 256);
        for (int r = 0; r < 16; ++r)
            for (int c = 0; c < 16; ++c) CHECK(reconU[r * UVSTRIDE + c] == wantU[r * UVSTRIDE + c]);
        const std::vector<std::uint8_t> wantV = stageOracle(coeffV.data(), 0, predV.data(), 0, UVSTRIDE, UVSTRIDE, entropy::TX_16X16, 256);
        for (int r = 0; r < 16; ++r)
            for (int c = 0; c < 16; ++c) CHECK(reconV[r * UVSTRIDE + c] == wantV[r * UVSTRIDE + c]);
    }

    // The no-coff paths copy pred into the recon planes.
    ctx.blk_y_has_coeff = 0;
    ctx.blk_u_has_coeff = 0;
    ctx.blk_v_has_coeff = 0;
    for (int i = 0; i < STRIDE * 64; ++i) reconY[i] = 0xDD;
    for (int i = 0; i < UVSTRIDE * 32; ++i) {
        reconU[i] = 0xCC;
        reconV[i] = 0xBB;
    }
    mdc::av1PerformInverseTransformRecon(&ctx, &bf, geom);
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) CHECK(reconY[r * STRIDE + c] == predBuf[r * STRIDE + c]);
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            CHECK(reconU[r * UVSTRIDE + c] == predU[r * UVSTRIDE + c]);
            CHECK(reconV[r * UVSTRIDE + c] == predV[r * UVSTRIDE + c]);
        }

    // The split-mask case: luma has coeffs, chroma does not - the luma
    // inverse runs while both chroma planes copy.
    ctx.blk_y_has_coeff = 1;
    ctx.blk_u_has_coeff = 0;
    ctx.blk_v_has_coeff = 0;
    for (int i = 0; i < STRIDE * 64; ++i) reconY[i] = 0xDD;
    for (int i = 0; i < UVSTRIDE * 32; ++i) {
        reconU[i] = 0xCC;
        reconV[i] = 0xBB;
    }
    mdc::av1PerformInverseTransformRecon(&ctx, &bf, geom);
    {
        const std::vector<std::uint8_t> wantY2 =
            stageOracle(coeffY.data(), 0, predBuf.data(), 0, STRIDE, STRIDE, entropy::TX_32X32, 1024);
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) CHECK(reconY[r * STRIDE + c] == wantY2[r * STRIDE + c]);
    }
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            CHECK(reconU[r * UVSTRIDE + c] == predU[r * UVSTRIDE + c]);
            CHECK(reconV[r * UVSTRIDE + c] == predV[r * UVSTRIDE + c]);
        }
}

// trip 26: svt_aom_reset_mode_decision (md_process.c:767-:791) +
// svt_aom_mode_decision_configure_sb (:796-:812).
TEST_CASE("l6 mdc resetModeDecision walks the tile group and configureSb assigns the lambda") {
    mdc::FlCtx ctx{};
    // The NA carriers: two slots, each a tiny array.
    std::vector<std::uint8_t> storage(2 * 16 * 16);
    pipeline::NeighborArrayUnit nas[2][16];
    mdc::MdPcsNa carrier{};
    for (int s = 0; s < 2; ++s) {
        for (int k = 0; k < 16; ++k) {
            nas[s][k].left_array = storage.data() + (s * 16 + k) * 16;
            nas[s][k].top_array = nullptr;
            nas[s][k].top_left_array = nullptr;
            nas[s][k].left_array_size = 16;
            nas[s][k].top_array_size = 0;
            nas[s][k].top_left_array_size = 0;
            nas[s][k].unit_size = 1;
            nas[s][k].granularity_log2 = 0;
        }
    }
    carrier.mdleaf_partition_na[0] = &nas[0][0];
    carrier.mdleaf_partition_na[1] = &nas[1][0];
    carrier.md_luma_recon_na[0] = &nas[0][1];
    carrier.md_luma_recon_na[1] = &nas[1][1];
    carrier.md_tx_depth_1_luma_recon_na[0] = &nas[0][2];
    carrier.md_tx_depth_1_luma_recon_na[1] = &nas[1][2];
    carrier.md_tx_depth_2_luma_recon_na[0] = &nas[0][3];
    carrier.md_tx_depth_2_luma_recon_na[1] = &nas[1][3];
    carrier.md_cb_recon_na[0] = &nas[0][4];
    carrier.md_cb_recon_na[1] = &nas[1][4];
    carrier.md_cr_recon_na[0] = &nas[0][5];
    carrier.md_cr_recon_na[1] = &nas[1][5];
    carrier.md_luma_recon_na_16bit[0] = &nas[0][6];
    carrier.md_luma_recon_na_16bit[1] = &nas[1][6];
    carrier.md_tx_depth_1_luma_recon_na_16bit[0] = &nas[0][7];
    carrier.md_tx_depth_1_luma_recon_na_16bit[1] = &nas[1][7];
    carrier.md_tx_depth_2_luma_recon_na_16bit[0] = &nas[0][8];
    carrier.md_tx_depth_2_luma_recon_na_16bit[1] = &nas[1][8];
    carrier.md_cb_recon_na_16bit[0] = &nas[0][9];
    carrier.md_cb_recon_na_16bit[1] = &nas[1][9];
    carrier.md_cr_recon_na_16bit[0] = &nas[0][10];
    carrier.md_cr_recon_na_16bit[1] = &nas[1][10];
    carrier.md_y_dcs_na[0] = &nas[0][11];
    carrier.md_y_dcs_na[1] = &nas[1][11];
    carrier.md_tx_depth_1_luma_dc_sign_level_coeff_na[0] = &nas[0][12];
    carrier.md_tx_depth_1_luma_dc_sign_level_coeff_na[1] = &nas[1][12];
    carrier.md_cb_dc_sign_level_coeff_na[0] = &nas[0][13];
    carrier.md_cb_dc_sign_level_coeff_na[1] = &nas[1][13];
    carrier.md_cr_dc_sign_level_coeff_na[0] = &nas[0][14];
    carrier.md_cr_dc_sign_level_coeff_na[1] = &nas[1][14];
    carrier.md_txfm_context_array[0] = &nas[0][15];
    carrier.md_txfm_context_array[1] = &nas[1][15];

    // Preset every array with 0x11; the reset must fill the 8-bit sets
    // with 0xFF (hbd 0: the 8-bit set resets, the 16-bit set does not
    // without bypass_encdec).
    for (auto& b : storage) b = 0x11;
    mdc::MdTileGroupInfo tg{1, 2, 0, 2};  // rows [1,2), cols [0,2): 2 tiles
    mdc::resetModeDecision(&ctx, tg, 2, 0 /* hbd */, 0 /* bypass */, carrier, 0);
    // Slot 0 arrays: reset. Slot 1 (the second tile in the walk): reset.
    CHECK(nas[0][0].left_array[3] == 0xFF);
    CHECK(nas[1][1].left_array[5] == 0xFF);
    CHECK(nas[0][6].left_array[0] == 0x11);  // the 16-bit set untouched (hbd 0, no bypass)
    // segment_index != 0: no reset.
    for (auto& b : storage) b = 0x11;
    mdc::resetModeDecision(&ctx, tg, 2, 0, 0, carrier, 1);
    CHECK(nas[0][0].left_array[3] == 0x11);
    // The bypass_encdec write.
    CHECK(ctx.bypass_encdec == 0);
    mdc::resetModeDecision(&ctx, tg, 2, 0, 1, carrier, 1);
    CHECK(ctx.bypass_encdec == 1);
    // With bypass AND segment 0 the 16-bit set resets too.
    for (auto& b : storage) b = 0x11;
    mdc::resetModeDecision(&ctx, tg, 2, 0, 1, carrier, 0);
    CHECK(nas[0][6].left_array[0] == 0xFF);
    CHECK(nas[0][0].left_array[3] == 0xFF);

    // configureSb: delta_q_present -> sb_qp; else base_q_idx.
    mdc::FlCtx ctx2{};
    pipeline::LambdaAssignPcs pcs{};
    pcs.rtc = 1;
    pcs.delta_q_present = 1;
    pcs.r0_delta_qp_md = 0;
    pcs.base_q_idx = 100;
    ctx2.full_lambda_md[0] = 7;
    ctx2.fast_lambda_md[0] = 9;
    mdc::modeDecisionConfigureSb(&ctx2, 41, 43, pcs);
    CHECK(ctx2.qp_index == 41);
    CHECK(ctx2.me_q_index == 43);
    CHECK(ctx2.hbd_pack_done == 0);
    // The lambda chain ran (the rtc path folds to the base tables).
    CHECK(ctx2.full_lambda_md[0] != 7);
    // delta_q off -> the base q index.
    pcs.delta_q_present = 0;
    mdc::modeDecisionConfigureSb(&ctx2, 41, 43, pcs);
    CHECK(ctx2.qp_index == 100);
}

// trip 27: svt_aom_partition_rate_cost (rd_cost.c:1822-:1867). Oracle: an
// independent test-side derivation of the AV1 partition-context arithmetic -
// bsl from the mi width, the 2-bit above/left context at bsl, and the
// has_rows/has_cols gate - compared against the port over the FULL
// admissible range: every square bsize >= 16x16 with all four
// has_rows/has_cols combinations, and 8x8 only where both edges are in the
// picture or both are outside (the reference forbids a 8x8 with exactly one
// edge in the picture; see md_core.cpp's asserts and AV1 spec 8.3.2).
TEST_CASE("l6 mdc partitionRateCost matches the partition-context derivation over the full range") {
    // The rate-table carrier: distinct deterministic values per cell so a
    // table-substitution bug cannot pass (the RE1 M3 lesson - the fixture
    // must diverge).
    l16_rdo::MdRateEstimationContext me{};
    for (int i = 0; i < 20; ++i)
        for (int j = 0; j < 10; ++j) me.partitionFacBits[i][j] = 100 + i * 10 + j;
    for (int i = 0; i < 20; ++i) {
        me.partitionVertAlikeFacBits[i][0] = 200 + i;
        me.partitionVertAlikeFacBits[i][1] = 250 + i;
        me.partitionHorzAlikeFacBits[i][0] = 300 + i;
        me.partitionHorzAlikeFacBits[i][1] = 350 + i;
        me.partitionVertAlike128FacBits[i][0] = 400 + i;
        me.partitionVertAlike128FacBits[i][1] = 450 + i;
        me.partitionHorzAlike128FacBits[i][0] = 500 + i;
        me.partitionHorzAlike128FacBits[i][1] = 550 + i;
    }

    // The five square bsizes >= 8x8 (miSizeWide == miSizeHigh).
    const entropy::BlockSize sizes[] = {entropy::BLOCK_8X8,   entropy::BLOCK_16X16, entropy::BLOCK_32X32,
                                        entropy::BLOCK_64X64, entropy::BLOCK_128X128};
    const l16_rdo::PartitionType parts[] = {
        l16_rdo::PARTITION_NONE, l16_rdo::PARTITION_HORZ, l16_rdo::PARTITION_VERT, l16_rdo::PARTITION_SPLIT,
        l16_rdo::PARTITION_HORZ_A, l16_rdo::PARTITION_HORZ_B, l16_rdo::PARTITION_VERT_A,
        l16_rdo::PARTITION_VERT_B, l16_rdo::PARTITION_HORZ_4, l16_rdo::PARTITION_VERT_4};

    for (const entropy::BlockSize bsize : sizes) {
        const int mi_w = l16_rdo::miSizeWide[bsize];
        const int hbs = mi_w >> 1;
        int bsl = 0;
        while ((1 << (bsl + 1)) < mi_w) ++bsl;  // bsl = mi_size_wide_log2 - 1 (8x8 is 2 mi wide)
        for (int above_bit = 0; above_bit <= 1; ++above_bit) {
            for (int left_bit = 0; left_bit <= 1; ++left_bit) {
                const int context_index = (left_bit * 2 + above_bit) + bsl * 4 /* PARTITION_PLOFFSET */;
                for (const l16_rdo::PartitionType p : parts) {
                    // All four has_rows/has_cols combinations per bsl + mi_rows/mi_cols.
                    for (int has_rows = 0; has_rows <= 1; ++has_rows) {
                        for (int has_cols = 0; has_cols <= 1; ++has_cols) {
                            // An 8x8 with exactly one edge available cannot use
                            // the split_or_horz / split_or_vert CDFs (AV1 spec
                            // 8.3.2); the reference asserts this out, so it is
                            // not an admissible input and has no oracle.
                            if (bsize == entropy::BLOCK_8X8 && (has_rows != has_cols)) continue;
                            const int mi_row = has_rows ? 0 : 1024 - hbs;
                            const int mi_col = has_cols ? 0 : 1024 - hbs;
                            const int mi_rows = has_rows ? 1024 : 1024 - hbs + 1;
                            const int mi_cols = has_cols ? 1024 : 1024 - hbs + 1;
                            // The oracle recomputes the expected rate from the
                            // same four-table split the reference reads; the
                            // 128x128 block reads the 128-specific tables.
                            const bool is_128 = bsize == entropy::BLOCK_128X128;
                            std::uint64_t want = 0;
                            if (has_rows && has_cols) {
                                want = static_cast<std::uint64_t>(me.partitionFacBits[context_index][p]);
                            } else if (!has_rows && has_cols) {
                                const std::int32_t v = is_128 ? me.partitionVertAlike128FacBits[context_index][p == l16_rdo::PARTITION_SPLIT ? 1 : 0]
                                                              : me.partitionVertAlikeFacBits[context_index][p == l16_rdo::PARTITION_SPLIT ? 1 : 0];
                                want = static_cast<std::uint64_t>(v);
                            } else if (has_rows && !has_cols) {
                                const std::int32_t v = is_128 ? me.partitionHorzAlike128FacBits[context_index][p == l16_rdo::PARTITION_SPLIT ? 1 : 0]
                                                              : me.partitionHorzAlikeFacBits[context_index][p == l16_rdo::PARTITION_SPLIT ? 1 : 0];
                                want = static_cast<std::uint64_t>(v);
                            }
                            // The reference's gate: both out -> 0.
                            if (!has_rows && !has_cols) want = 0;
                            CHECK(mdc::partitionRateCost(me, bsize, mi_row, mi_col, mi_rows, mi_cols,
                                                         static_cast<std::uint8_t>(left_bit << bsl),
                                                         static_cast<std::uint8_t>(above_bit << bsl),
                                                         p) ==
                                  static_cast<std::int64_t>(want));
                        }
                    }
                }
            }
        }
    }
    // bsize < 8x8: the rate is 0 regardless of the tables.
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_4X4, 0, 0, 16, 16, 0, 0, l16_rdo::PARTITION_SPLIT) == 0);
}

// ---------------------------------------------------------------------------
// S2: the update_skip_nsq family (product_coding_loop.c:9632-:10024,
// :10279-:10295) + get_skip_processing_nsq_block. Oracles: independent
// test-side transcriptions of each gate's arithmetic, with the fixture
// values chosen so every band boundary is exercised by a named case.
// ---------------------------------------------------------------------------

namespace {

// A deterministic rate-table carrier for the skip tests (distinct per cell).
l16_rdo::MdRateEstimationContext makeSkipRateCtx() {
    l16_rdo::MdRateEstimationContext me{};
    for (int i = 0; i < 20; ++i)
        for (int j = 0; j < 10; ++j) me.partitionFacBits[i][j] = 11 + i * 10 + j;
    return me;
}

// The lambda expected by the split-rate walk: hbd||10bit -> slot 1, else 0.
std::uint32_t skipFullLambda(const mdc::NsqSkipCtx& c, bool used10Bit) {
    return (c.hbd_md || used10Bit) ? c.full_sb_lambda_md[1] : c.full_sb_lambda_md[0];
}

// The RDCOST transcription (rd_cost.h:36-38).
std::int64_t rdCostO(std::uint32_t lambda, std::uint64_t rate, std::uint64_t dist) {
    const std::int64_t rm = static_cast<std::int64_t>(rate) * static_cast<std::int64_t>(lambda);
    return ((rm + ((static_cast<std::int64_t>(1) << 9) >> 1)) >> 9) +
        static_cast<std::int64_t>(dist) * 128;
}

// A base tree: square parent available; every shape present with distinct
// costs the caller overwrites.
mdc::NsqTree makeSkipTree(entropy::BlockSize bsize) {
    mdc::NsqTree t{};
    t.bsize = bsize;
    t.mi_row = 0;
    t.mi_col = 0;
    t.partition = l16_rdo::PARTITION_HORZ;
    t.left_part_ctx = 0;
    t.above_part_ctx = 0;
    t.testedN0 = true;
    t.testedH0 = t.testedH1 = t.testedV0 = t.testedV1 = true;
    
    t.n0.cost = 400000;
    t.n0.full_dist = 3000;
    t.n0.total_rate = 500;
    t.n0.mode = l16_rdo::NEARESTMV;
    t.n0.cnt_nz_coeff = 100;
    t.n0.blockHasCoeff = 1;
    t.h0.cost = 200000;
    t.h1.cost = 200000;
    t.h0.blockHasCoeff = 1;
    t.h1.blockHasCoeff = 1;
    t.v0.cost = 200000;
    t.v1.cost = 200000;
    t.v0.blockHasCoeff = 1;
    t.v1.blockHasCoeff = 1;
    t.ha0.cost = 190000;
    t.hb1.cost = 190000;
    return t;
}

}  // namespace

// trip 28: update_skip_nsq_based_on_split_rate's five gates. The oracle is
// the second transcription of :9632-:9769; the rate lookups run through the
// landed partitionRateCost (S1). Rate arithmetic (ctxIdx = 0 + 2*4 = 8,
// lambda 1000): HORZ 92 -> RDCOST = round(92*1000/512) = 180; VERT 93 ->
// 182; HORZ_4 99 -> 193; SPLIT 94 -> 184; HORZ_A 95 -> 186; lambda 4000:
// HORZ 92 -> 719.
TEST_CASE("l6 mdc updateSkipNsqBasedOnSplitRate gates") {
    l16_rdo::MdRateEstimationContext me = makeSkipRateCtx();
    mdc::NsqSkipCtx c{};
    c.shape = pipeline::PART_N;
    c.sq_size = 32;
    c.hbd_md = 0;
    c.full_sb_lambda_md[0] = 1000;
    c.full_sb_lambda_md[1] = 4000;

    mdc::NsqCtrls ctrls{};
    ctrls.nsq_split_cost_th = 40;        // split-cost band (the only active gate here)
    ctrls.rate_th_offset_lte16 = 10;
    ctrls.H_vs_V_split_rate_th = 0;      // H/V band (own fixture)
    ctrls.non_HV_split_rate_th = 0;      // non-HV band (own fixture)
    ctrls.lower_depth_split_cost_th = 0;
    ctrls.component_multiple_th = 0;

    // PART_N: immediate false, no lookup at all.
    mdc::NsqTree t = makeSkipTree(entropy::BLOCK_32X32);
    t.n0.cost = 10000;
    CHECK(!mdc::updateSkipNsqBasedOnSplitRate(c, t, ctrls, true, false, 64, 64, me));
    // Parent untested: false.
    t.testedN0 = false;
    c.shape = pipeline::PART_H;
    CHECK(!mdc::updateSkipNsqBasedOnSplitRate(c, t, ctrls, true, false, 64, 64, me));
    t.testedN0 = true;

    // Gate 1: the 8-bit lambda slot (1000) leaves 180*1000 = 180000 below
    // 10000*40 = 400000 (no skip); the 10-bit slot (4000) lifts 719*1000
    // over it (skip).
    c.hbd_md = 1;
    CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, t, ctrls, true, false, 64, 64, me));
    c.hbd_md = 0;
    CHECK(!mdc::updateSkipNsqBasedOnSplitRate(c, t, ctrls, true, false, 64, 64, me));

    // H_vs_V band: gate 1 disabled (th 0), cost 0. H/V rates 92/93 -> 8-bit
    // costs 180/182: 180*200 > 182*100 (H arm) and 182*200 > 180*100 (V
    // arm) both fire.
    {
        mdc::NsqTree tv = makeSkipTree(entropy::BLOCK_32X32);
        tv.n0.cost = 0;
        mdc::NsqCtrls g1{};
        g1.nsq_split_cost_th = 0;
        g1.H_vs_V_split_rate_th = 200;
        g1.non_HV_split_rate_th = 200;
        g1.lower_depth_split_cost_th = 7000;
        c.shape = pipeline::PART_H;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tv, g1, true, false, 64, 64, me));
        c.shape = pipeline::PART_V;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tv, g1, true, false, 64, 64, me));
        // The same fixture with H/V gates off and shape HA: only the
        // non-HV band can fire (HORZ_A 95 -> 186 vs best HORZ 92 -> 180:
        // 186*200 > 180*100 -> skip).
        g1.H_vs_V_split_rate_th = 0;
        c.shape = pipeline::PART_HA;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tv, g1, true, false, 64, 64, me));
    }

    // non_HV band: PART_H4 with a costly shape rate vs the tested parent
    // partition (PARTITION_HORZ, cheap) -> skip (193*200 > 180*100).
    {
        mdc::NsqTree tn = makeSkipTree(entropy::BLOCK_32X32);
        tn.n0.cost = 0;
        mdc::NsqCtrls g1{};
        g1.nsq_split_cost_th = 0;
        g1.non_HV_split_rate_th = 200;
        g1.lower_depth_split_cost_th = 7000;
        c.shape = pipeline::PART_H4;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tn, g1, true, false, 64, 64, me));
        // The best partition rate dominates: set the tree partition to
        // VERT_4 (rate 103 -> 201) - 193*200 = 38600 > 201*100 = 20100
        // still skips; then pick a cheap shape partition NONE (rate 90 ->
        // 175): 175*200 = 35000 > 180*100 = 18000 still. The verdict flips
        // only when the shape rate is CHEAP: tree partition HORZ_4 (193)
        // vs shape NONE (175): 175*200 = 35000 > 19300 still true. Use th
        // 500: 175*500 = 87500 > 193*100 = 19300 true; th 150:
        // 175*150 = 26250 > 19300 true; th 100: 17500 < 19300 false.
        tn.partition = l16_rdo::PARTITION_HORZ_4;
        mdc::NsqCtrls g1b{};
        g1b.nsq_split_cost_th = 0;
        g1b.non_HV_split_rate_th = 100;
        g1b.lower_depth_split_cost_th = 7000;
        c.shape = pipeline::PART_H;
        CHECK(!mdc::updateSkipNsqBasedOnSplitRate(c, tn, g1b, true, false, 64, 64, me));
        g1b.non_HV_split_rate_th = 0;
    }

    // lower-depth band: cost 300, split rate 94 -> 184; 184*10000 = 1840000
    // < 300*7000 = 2100000 -> skip; without split_flag -> false.
    {
        mdc::NsqTree tl = makeSkipTree(entropy::BLOCK_32X32);
        tl.n0.cost = 300;
        mdc::NsqCtrls g1{};
        g1.nsq_split_cost_th = 0;
        g1.lower_depth_split_cost_th = 7000;
        c.shape = pipeline::PART_HA;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tl, g1, true, false, 64, 64, me));
        CHECK(!mdc::updateSkipNsqBasedOnSplitRate(c, tl, g1, false, false, 64, 64, me));
    }

    // component band: a huge total_rate with a tiny full_dist -> skip.
    {
        mdc::NsqTree tc = makeSkipTree(entropy::BLOCK_32X32);
        tc.n0.cost = 1;
        tc.n0.total_rate = 900000;
        tc.n0.full_dist = 1;
        mdc::NsqCtrls g1{};
        g1.nsq_split_cost_th = 0;
        g1.component_multiple_th = 10;
        c.shape = pipeline::PART_HA;
        const std::int64_t pr = rdCostO(skipFullLambda(c, false), 900000, 0);
        const std::int64_t pd = rdCostO(skipFullLambda(c, false), 0, 1);
        const std::int64_t mx = pr > pd ? pr : pd;
        const std::int64_t mn = pr > pd ? pd : pr;
        const bool want = mx > 10 * mn;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, tc, g1, true, false, 64, 64, me) == want);
    }

    // The used_10bit path: bit-depth > 8 + bypass + PD_PASS_1 + do_recon
    // forces slot 1 lambda through gate 1 (cost 8000, th 40: 8-bit 180000
    // < 320000 no-skip; 10-bit 719000 > 320000 skip).
    {
        mdc::NsqTree t10 = makeSkipTree(entropy::BLOCK_32X32);
        c.shape = pipeline::PART_H;
        t10.n0.cost = 8000;
        c.hbd_md = 0;
        const std::uint32_t lam0 = skipFullLambda(c, false);
        const std::uint32_t lam1 = skipFullLambda(c, true);
        const std::uint64_t hR = static_cast<std::uint64_t>(me.partitionFacBits[8][l16_rdo::PARTITION_HORZ]);
        const std::int64_t pc0 = rdCostO(lam0, hR, 0);
        const std::int64_t pc1 = rdCostO(lam1, hR, 0);
        REQUIRE((pc0 * 1000 > 8000 * 40) == false);
        REQUIRE((pc1 * 1000 > 8000 * 40) == true);
        mdc::NsqCtrls c10{};
        c10.nsq_split_cost_th = 40;
        c.encoder_bit_depth_gt_8 = 1;
        c.bypass_encdec = 1;
        c.pd_pass = 1;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, t10, c10, true, false, 64, 64, me) == false);
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, t10, c10, true, true, 64, 64, me) == true);
        c.encoder_bit_depth_gt_8 = 0;
        c.bypass_encdec = 0;
        c.pd_pass = 0;
    }

    // The 16x16 offset fold: sq_size <= 16 subtracts rate_th_offset_lte16
    // from nsq_split_cost_th with a floor of 1. 16x16 rate 52 -> 102; th
    // 40-10 = 30; cost 3400 -> 102000 > 102000 false; cost 3399 -> fires.
    {
        mdc::NsqTree t16 = makeSkipTree(entropy::BLOCK_16X16);
        c.shape = pipeline::PART_H;
        c.sq_size = 16;
        const std::uint64_t hR = static_cast<std::uint64_t>(me.partitionFacBits[4][l16_rdo::PARTITION_HORZ]);
        const std::int64_t pc = rdCostO(skipFullLambda(c, false), hR, 0);
        REQUIRE(pc * 1000 == 102000);
        const std::uint64_t costAt = static_cast<std::uint64_t>(pc * 1000) / 30;
        t16.n0.cost = costAt;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, t16, ctrls, true, false, 64, 64, me) == false);
        t16.n0.cost = costAt - 1;
        CHECK(mdc::updateSkipNsqBasedOnSplitRate(c, t16, ctrls, true, false, 64, 64, me) == true);
        c.sq_size = 32;
    }
}

// trip 29: update_skip_nsq_based_on_sq_recon_dist (:9771-:9895) - the
// mode-modulated TH + the quadrant deviations. Fixture arithmetic (hbd 0,
// lambda 1000): dist = RDCOST(1000, 0, 3000) = 3000*128 = 384000; with cost
// 384000 the dist_cost_ratio r = 100 -> the modulation is the identity
// (modTh = 100). Base TH 50: NEW_NEWMV 37 -> 40 after the quad term; the
// *2 class -> 110; the diagonal class -> 220.
TEST_CASE("l6 mdc updateSkipNsqBasedOnSqReconDist modulates the threshold") {
    mdc::NsqSkipCtx c{};
    c.shape = pipeline::PART_H;
    c.hbd_md = 0;
    c.full_lambda_md[0] = 1000;
    c.full_lambda_md[1] = 4000;

    mdc::NsqCtrls ctrls{};
    ctrls.max_part0_to_part1_dev = 50;

    // PART_N / parent-untested / TH 0 -> false.
    mdc::NsqTree t = makeSkipTree(entropy::BLOCK_32X32);
    t.n0.cost = 384000;
    t.n0.full_dist = 3000;
    c.shape = pipeline::PART_N;
    CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
    c.shape = pipeline::PART_H;
    t.testedN0 = false;
    CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
    t.testedN0 = true;
    mdc::NsqCtrls off{};
    off.max_part0_to_part1_dev = 0;
    CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, off));

    // Fixture A: quads (1000, 3000, 1000, 3000). H arm: h0 = h1 = 4000 ->
    // dev 0 < th -> SKIP. V arm: v0 = 2000, v1 = 6000 -> dev
    // 4000*100/2000 = 200, th 100 (quad_l = |1000-1000| = 0) -> NO SKIP.
    {
        c.rec_dist_per_quadrant[0] = 1000;
        c.rec_dist_per_quadrant[1] = 3000;
        c.rec_dist_per_quadrant[2] = 1000;
        c.rec_dist_per_quadrant[3] = 3000;
        c.shape = pipeline::PART_H;
        t.n0.mode = l16_rdo::NEARESTMV;
        CHECK(mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        c.shape = pipeline::PART_V;
        CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
    }

    // Fixture B: quads (1000, 1100, 2100, 1050). H arm: h0 = 2100,
    // h1 = 3150 -> dev = 1050*100/2100 = 50; quad_t = 100, quad_b = 100 ->
    // min 10? (|1000-1100|*100/1000 = 10; |2100-1050|*100/1050 = 100; min
    // 10) -> th = base + base*10/100. NEW_NEWMV: 37+3 = 40 -> 50 < 40
    // FALSE; NEARESTMV: 110 -> TRUE; D45_PRED: 220 -> TRUE.
    {
        c.rec_dist_per_quadrant[0] = 1000;
        c.rec_dist_per_quadrant[1] = 1100;
        c.rec_dist_per_quadrant[2] = 2100;
        c.rec_dist_per_quadrant[3] = 1050;
        c.shape = pipeline::PART_H;
        t.n0.mode = l16_rdo::NEW_NEWMV;
        CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        t.n0.mode = l16_rdo::NEARESTMV;
        CHECK(mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        t.n0.mode = l16_rdo::D45_PRED;
        CHECK(mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        // The r > 100 arm: cost below dist -> th = r itself (max 100);
        // with dev 50 the NEW_NEWMV 40-TH still cannot skip but a cost of
        // half gives r = 200 -> th 200 -> the NEW verdict flips.
        t.n0.cost = 192000;
        t.n0.mode = l16_rdo::NEW_NEWMV;
        CHECK(mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        t.n0.cost = 384000;
    }

    // The H arm's parent-mode H_PRED kills the TH to 0 -> NO SKIP; V_PRED
    // (not H_PRED) survives.
    {
        c.rec_dist_per_quadrant[0] = 1000;
        c.rec_dist_per_quadrant[1] = 1100;
        c.rec_dist_per_quadrant[2] = 2100;
        c.rec_dist_per_quadrant[3] = 1050;
        t.n0.mode = l16_rdo::H_PRED;
        CHECK(!mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
        t.n0.mode = l16_rdo::V_PRED;
        CHECK(mdc::updateSkipNsqBasedOnSqReconDist(c, t, ctrls));
    }
}

// trip 30: update_skip_nsq_shapes (:9909-:9986) - the sq/H/V cost ratios
// with the conservative + aggressive offsets and the uint32 wrap quirk.
TEST_CASE("l6 mdc updateSkipNsqShapes cost ratios") {
    mdc::NsqSkipCtx c{};
    c.shape = pipeline::PART_N;
    mdc::NsqTree t = makeSkipTree(entropy::BLOCK_32X32);
    mdc::NsqCtrls ctrls{};
    ctrls.sq_weight = 100;
    ctrls.hv_weight = 100;

    // PART_N -> false; sq_weight ~0 -> false.
    CHECK(!mdc::updateSkipNsqShapes(c, t, ctrls));
    c.shape = pipeline::PART_HA;
    mdc::NsqCtrls inf{};
    inf.sq_weight = 0xFFFFFFFFu;
    CHECK(!mdc::updateSkipNsqShapes(c, t, inf));

    // H4 arm, both bands below the THs: h 400000 vs sq 400000*105/100 =
    // 420000 (not skip); V band: h 400000 vs v 500000 (not skip).
    c.shape = pipeline::PART_H4;
    t.n0.cost = 400000;
    t.h0.cost = 200000;
    t.h1.cost = 200000;
    t.v0.cost = 250000;
    t.v1.cost = 250000;
    CHECK(!mdc::updateSkipNsqShapes(c, t, ctrls));
    // H expensive vs sq: h 600000 > 420000 -> skip.
    t.h0.cost = 300000;
    t.h1.cost = 300000;
    CHECK(mdc::updateSkipNsqShapes(c, t, ctrls));

    // The conservative offset: H4 adds 5 to sq_weight.
    c.shape = pipeline::PART_H4;
    t.h0.cost = 200000;
    t.h1.cost = 200000;   // h 400000
    t.v0.cost = 100000;
    t.v1.cost = 100000;   // v 200000
    // th = (400000 * 105)/100 = 420000 -> 400000 not > 420000; V band:
    // 400000 > 200000 -> skip.
    CHECK(mdc::updateSkipNsqShapes(c, t, ctrls));
    // The +5 offset is the H4/HA distinguisher at hv_weight 300: sq 340000,
    // h 350000, v 200000. HA: th = 340000 -> 350000 > 340000 -> skip. H4:
    // th = 357000 -> no; V band: 350000 > 600000 -> no -> false.
    {
        t.n0.cost = 340000;
        t.h0.cost = 175000;
        t.h1.cost = 175000;
        mdc::NsqCtrls w300{};
        w300.sq_weight = 100;
        w300.hv_weight = 300;
        c.shape = pipeline::PART_HA;
        const bool ha = mdc::updateSkipNsqShapes(c, t, w300);
        c.shape = pipeline::PART_H4;
        const bool h4 = mdc::updateSkipNsqShapes(c, t, w300);
        CHECK(ha == true);
        CHECK(h4 == false);
    }

    // The aggressive offset: HA with h0 missing coeffs adds -10 (uint32
    // wrap for sq_weight < 10; a huge TH -> never skip via SQ; the V band
    // below its TH too).
    {
        mdc::NsqTree tw = makeSkipTree(entropy::BLOCK_32X32);
        tw.n0.cost = 1000;
        tw.h0.cost = 500;
        tw.h1.cost = 500;
        tw.h0.blockHasCoeff = 0;
        tw.v0.cost = 100000;
        tw.v1.cost = 100000;
        c.shape = pipeline::PART_HA;
        mdc::NsqCtrls small{};
        small.sq_weight = 5;
        small.hv_weight = 100;
        // sq_weight 5 -> (int32)5 - 10 = -5 -> uint32 wrap 0xFFFFFFFB.
        // h 1000 > (1000 * huge)/100 -> false; V band 1000 > 200000 false.
        CHECK(!mdc::updateSkipNsqShapes(c, tw, small));
    }

    // The V arm mirrors H.
    {
        mdc::NsqTree tv = makeSkipTree(entropy::BLOCK_32X32);
        tv.n0.cost = 400000;
        tv.v0.cost = 300000;
        tv.v1.cost = 300000;
        tv.h0.cost = 100000;
        tv.h1.cost = 100000;
        c.shape = pipeline::PART_V4;
        CHECK(mdc::updateSkipNsqShapes(c, tv, ctrls));
        // The untested V -> false.
        tv.testedV0 = false;
        CHECK(!mdc::updateSkipNsqShapes(c, tv, ctrls));
    }
}

// trip 31: update_skip_nsq_based_on_sq_txs (:9988-:10024).
TEST_CASE("l6 mdc updateSkipNsqBasedOnSqTxs nz bands") {
    mdc::NsqSkipCtx c{};
    c.shape = pipeline::PART_H;
    c.min_nz_h = 20;
    c.min_nz_v = 20;
    mdc::NsqTree t = makeSkipTree(entropy::BLOCK_32X32);
    t.n0.cnt_nz_coeff = 100;
    mdc::NsqPsqTxsCtrls txs{};
    txs.enabled = 1;
    txs.hv_to_sq_th = 100;
    txs.h_to_v_th = 100;

    // cnt_h_best = 40, cnt_v_best = 40; sq_nz * 100/100 = 100 -> 40 >= 100
    // false; H band 40 >= 100 false -> false.
    CHECK(!mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    // hv band: sq_nz 100 * 150/100 = 150; still > 40 -> false.
    txs.hv_to_sq_th = 40;
    // 40 >= 40 -> true.
    CHECK(mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    // Disable: off.
    txs.hv_to_sq_th = 100;
    txs.enabled = 0;
    CHECK(!mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    txs.enabled = 1;
    // min_nz sentinel: (uint16)~0 -> the whole walk is guarded false.
    c.min_nz_h = 0xFFFF;
    CHECK(!mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    c.min_nz_h = 20;
    // PART_N -> false.
    c.shape = pipeline::PART_N;
    CHECK(!mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    // The H/V asymmetric bands: cnt_h_best 40, cnt_v_best 30; the hv band
    // (th 100 -> 100) cannot fire; h_to_v 30: 40 >= 30 and 30 <= 40 ->
    // H arm skip.
    c.min_nz_v = 15;
    c.shape = pipeline::PART_H;
    txs.h_to_v_th = 30;
    CHECK(mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
    c.shape = pipeline::PART_V;
    // V arm: h_best 80 <= v_best 60? false -> no skip.
    CHECK(!mdc::updateSkipNsqBasedOnSqTxs(c, t, txs));
}

// trip 32: get_skip_processing_nsq_block (:10279-:10295) - the four gates
// in order (split-rate, sq-txs, sq-recon-dist, shapes); each alone can
// fire.
TEST_CASE("l6 mdc getSkipProcessingNsqBlock composes the four gates") {
    l16_rdo::MdRateEstimationContext me = makeSkipRateCtx();
    mdc::NsqSkipCtx c{};
    c.shape = pipeline::PART_H;
    c.sq_size = 32;
    c.hbd_md = 0;
    c.full_lambda_md[0] = 1000;
    c.full_lambda_md[1] = 4000;
    c.full_sb_lambda_md[0] = 1000;
    c.full_sb_lambda_md[1] = 4000;
    c.rec_dist_per_quadrant[0] = 1000;
    c.rec_dist_per_quadrant[1] = 3000;
    c.rec_dist_per_quadrant[2] = 1000;
    c.rec_dist_per_quadrant[3] = 3000;
    c.min_nz_h = 20;
    c.min_nz_v = 20;
    mdc::NsqTree t = makeSkipTree(entropy::BLOCK_32X32);
    t.n0.cost = 384000;
    mdc::NsqCtrls ctrls{};
    ctrls.sq_weight = 100;
    ctrls.hv_weight = 100;
    ctrls.max_part0_to_part1_dev = 50;
    ctrls.nsq_split_cost_th = 0;
    mdc::NsqPsqTxsCtrls txs{};

    // The recon-dist gate alone: NEARESTMV th 100 + quad 200 = 300; H dev
    // 0 < 300 -> skip.
    CHECK(mdc::getSkipProcessingNsqBlock(c, t, ctrls, txs, false, false, 64, 64, me));
    // With the dist gate disabled the txs gate can fire alone.
    ctrls.max_part0_to_part1_dev = 0;
    txs.enabled = 1;
    txs.hv_to_sq_th = 100;
    txs.h_to_v_th = 30;
    c.min_nz_v = 15;
    CHECK(mdc::getSkipProcessingNsqBlock(c, t, ctrls, txs, false, false, 64, 64, me));
    // All off -> false.
    txs.enabled = 0;
    c.min_nz_v = 20;
    CHECK(!mdc::getSkipProcessingNsqBlock(c, t, ctrls, txs, false, false, 64, 64, me));
    // The split-rate gate alone: th 40 with cost 0.
    ctrls.nsq_split_cost_th = 40;
    t.n0.cost = 0;
    CHECK(mdc::getSkipProcessingNsqBlock(c, t, ctrls, txs, false, false, 64, 64, me));
    // The shapes gate alone: HA with h_cost over the sq ratio.
    ctrls.nsq_split_cost_th = 0;
    c.shape = pipeline::PART_HA;
    t.n0.cost = 1000;
    t.h0.cost = 900;
    t.h1.cost = 900;   // h 1800 > (1000 * 100)/100
    t.v0.cost = 100;
    t.v1.cost = 100;
    CHECK(mdc::getSkipProcessingNsqBlock(c, t, ctrls, txs, false, false, 64, 64, me));
}

// ---------------------------------------------------------------------------
// S3: the md_stage_1/2/3 family + update_intra_chroma_mode
// (product_coding_loop.c:6964-:7129). The full-loop entries thread as
// callables; the oracles record the fired sequence and compare the flag
// writes against the enumerated level tables.
// ---------------------------------------------------------------------------

namespace {

// IfsLevel (definitions.h:856-862) / SpatialSseLevel (:864-869) ordinals.
constexpr int kIfsMds1 = 2, kIfsMds2 = 3, kIfsMds3 = 4;
constexpr int kSsseMds1 = 0, kSsseMds2 = 1, kSsseMds3 = 2;

// The full-loop recorder: pushes the fired cand pointers.
std::vector<mdc::MdCandBf*> g_fl_fired;
void flRecord(mdc::FlCtx* ctx, mdc::MdCandBf* bf, const mdc::PicBuf& input, std::uint32_t origin) {
    (void)ctx;
    (void)input;
    (void)origin;
    g_fl_fired.push_back(bf);
}
void flRecordPd0(mdc::FlCtx* ctx, mdc::MdCandBf* bf, const mdc::PicBuf& input, std::uint32_t origin,
                 std::uint32_t blk_origin) {
    (void)ctx;
    (void)input;
    (void)origin;
    (void)blk_origin;
    g_fl_fired.push_back(bf);
}
void flRecordLight(mdc::FlCtx* ctx, mdc::MdCandBf* bf, const mdc::PicBuf& input, std::uint32_t origin) {
    (void)ctx;
    (void)input;
    (void)origin;
    g_fl_fired.push_back(bf);
}

// A deterministic intra-uv fast-rate callable: returns 7*use_accurate_cfl.
std::uint64_t fastRate7(mdc::FlCtx& ctx, mdc::MdCandBf& bf, bool use_accurate_cfl) {
    (void)ctx;
    (void)bf;
    return use_accurate_cfl ? 7 : 3;
}

mdc::FlCtx makeStageCtx() {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.sq_size = 32;
    ctx.has_uv = 1;
    ctx.pd_pass = 1;
    ctx.reducedTxSet = 1;
    ctx.ifs_level = kIfsMds1;
    ctx.spatialSseLevel = kSsseMds1;
    ctx.txtEnabled = 1;
    ctx.performMds1 = 1;
    ctx.subresStep = 2;
    ctx.rateEstPd0FastCoeffEstLevel = 4;
    ctx.fullLoopFn = flRecord;
    ctx.fullLoopPd0Fn = flRecordPd0;
    ctx.fullLoopLightPd1Fn = flRecordLight;
    ctx.intraUvFastRateFn = fastRate7;
    return ctx;
}

// cand_bf_ptr_array of NB buffers, each carrying its own cand + costs.
struct StageRig {
    std::vector<mdc::MdCand> cands;
    std::vector<std::uint64_t> fast_costs;
    std::vector<std::uint64_t> full_costs;
    std::vector<mdc::MdCandBf> bfs;
    std::vector<mdc::MdCandBf*> ptrs;
    StageRig(int n) {
        cands.resize(n);
        fast_costs.resize(n);
        full_costs.resize(n);
        bfs.resize(n);
        ptrs.resize(n);
        for (int i = 0; i < n; ++i) {
            bfs[i].cand = &cands[i];
            bfs[i].fast_cost = &fast_costs[i];
            bfs[i].full_cost = &full_costs[i];
            ptrs[i] = &bfs[i];
        }
    }
};

}  // namespace

// trip 33: md_stage_1 (:6964-:6983) - the flag writes + the class walk.
TEST_CASE("l6 mdc mdStage1 sets the MDS1 staging flags and walks the class indices") {
    g_fl_fired.clear();
    mdc::FlCtx ctx = makeStageCtx();
    StageRig rig(4);
    ctx.cand_bf_ptr_array = rig.ptrs.data();
    std::uint32_t idx0[3] = {2, 0, 1};
    std::uint32_t idx1[3] = {1, 3, 2};
    ctx.candBuffIndices[0] = idx0;
    ctx.candBuffIndices[1] = idx1;
    ctx.candBuffIndices[2] = idx0;
    ctx.candBuffIndices[3] = idx0;
    ctx.md_stage_1_count[1] = 3;
    ctx.target_class = 1;
    ctx.rateEstPd0FastCoeffEstLevel = 4;
    ctx.subresStep = 2;
    ctx.ifs_level = kIfsMds1;
    ctx.spatialSseLevel = kSsseMds1;

    mdc::PicBuf input{};
    mdc::mdStage1(&ctx, input, 0);

    CHECK(ctx.mds_do_txs == 0);
    CHECK(ctx.mds_do_txt == 0);
    CHECK(ctx.mds_do_spatial_sse == 1);   // SSSE_MDS1 <= SSSE_MDS1
    CHECK(ctx.mds_fast_coeff_est_level == 1);  // pd_pass 1 -> the pd1 arm
    CHECK(ctx.mds_subres_step == 2);
    CHECK(ctx.mds_do_chroma == 0);
    CHECK(ctx.mds_do_ifs == 1);           // IFS_MDS1
    CHECK(ctx.mds_do_rdoq == 0);
    REQUIRE(g_fl_fired.size() == 3);
    CHECK(g_fl_fired[0] == rig.ptrs[1]);
    CHECK(g_fl_fired[1] == rig.ptrs[3]);
    CHECK(g_fl_fired[2] == rig.ptrs[2]);
}

// trip 34: md_stage_2 (:6985-:7018) - the IFS/MDS1-bypass fold, the inter
// skip gate, the txt decision per lossless/intra.
TEST_CASE("l6 mdc mdStage2 staging flags, the inter skip and the txt arm") {
    mdc::FlCtx ctx = makeStageCtx();
    StageRig rig(4);
    ctx.cand_bf_ptr_array = rig.ptrs.data();
    std::uint32_t idx[2] = {0, 1};
    ctx.candBuffIndices[1] = idx;
    ctx.mdStage2Count[1] = 2;
    ctx.target_class = 1;
    ctx.subresStep = 3;
    // Two inter candidates -> both skipped unless IFS/first-ssse applies.
    rig.cands[0].mode = l16_rdo::NEARESTMV;
    rig.cands[1].mode = l16_rdo::NEARESTMV;
    g_fl_fired.clear();

    // No IFS at MDS2 (level IFS_MDS1 + mds1 performed), no first-ssse ->
    // both inter candidates skipped; zero calls.
    ctx.ifs_level = kIfsMds1;
    ctx.spatialSseLevel = kSsseMds1;
    ctx.pd_pass = 1;
    mdc::PicBuf input{};
    mdc::mdStage2(&ctx, input, 0, mdc::MdLosslessSeg{0, nullptr, 0}, 0);
    CHECK(g_fl_fired.empty());
    CHECK(ctx.mds_do_ifs == 0);
    CHECK(ctx.mds_do_txs == 0);
    CHECK(ctx.mds_do_rdoq == 0);
    CHECK(ctx.mds_do_spatial_sse == 1);
    CHECK(ctx.mds_fast_coeff_est_level == 1);
    CHECK(ctx.mds_subres_step == 0);   // pd1 -> 0
    CHECK(ctx.mds_do_chroma == 0);

    // IFS_MDS2 -> mds_do_ifs 1: the inter candidates are NOT skipped.
    ctx.ifs_level = kIfsMds2;
    g_fl_fired.clear();
    mdc::mdStage2(&ctx, input, 0, mdc::MdLosslessSeg{0, nullptr, 0}, 0);
    CHECK(ctx.mds_do_ifs == 1);
    CHECK(g_fl_fired.size() == 2);
    // txt: inter candidates -> 0 (the lossless-off arm).
    CHECK(ctx.mds_do_txt == 0);

    // The lossless arm (CONFIG threaded as 1 per the EMC1 convention)
    // forces txt 0 even for intra candidates.
    g_fl_fired.clear();
    rig.cands[0].mode = l16_rdo::PAETH_PRED;
    rig.cands[1].mode = l16_rdo::PAETH_PRED;
    ctx.txtEnabled = 1;
    std::uint8_t lossless[8] = {0, 0, 0, 1, 0, 0, 0, 0};
    ctx.ifs_level = kIfsMds2;
    mdc::mdStage2(&ctx, input, 0, mdc::MdLosslessSeg{1, lossless, 1}, 3);
    CHECK(ctx.mds_do_txt == 0);
    CHECK(g_fl_fired.size() == 2);

    // The intra arm: txt = txt_ctrls.enabled (lossless off at segment 0).
    std::uint8_t losslessOff[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    ctx.ifs_level = kIfsMds2;
    mdc::mdStage2(&ctx, input, 0, mdc::MdLosslessSeg{1, losslessOff, 1}, 0);
    CHECK(ctx.mds_do_txt == 1);
}

// trip 35: md_stage_3 (:7084-:7129) - the three-way IFS fold, the DC
// palette scale, the ind-uv chroma update and the txt decision.
TEST_CASE("l6 mdc mdStage3 folds IFS levels and walks the best-candidate array") {
    mdc::FlCtx ctx = makeStageCtx();
    StageRig rig(4);
    ctx.cand_bf_ptr_array = rig.ptrs.data();
    std::uint8_t losslessOff3[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    std::uint32_t best[3] = {3, 1, 2};
    ctx.bestCandidateIndexArray = best;
    ctx.mdStage3Count[1] = 3;
    ctx.target_class = 1;
    ctx.txsEnabled = 1;
    ctx.subresStep = 2;
    ctx.ifs_level = kIfsMds3;
    ctx.spatialSseLevel = kSsseMds2;
    ctx.uv_mode = pipeline::kChromaMode1;  // chroma allowed
    ctx.scalePalette = 0;
    ctx.indUvAvail = 0;
    g_fl_fired.clear();

    // The plain walk: palette colors untouched, 3 calls in best order.
    std::uint16_t paletteColors[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    rig.cands[3].mode = l16_rdo::DC_PRED;
    rig.cands[3].palette_colors = paletteColors;
    rig.cands[3].palette_size[0] = 4;
    rig.cands[3].palette_size[1] = 0;
    mdc::PicBuf input{};
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    REQUIRE(g_fl_fired.size() == 3);
    CHECK(g_fl_fired[0] == rig.ptrs[3]);
    CHECK(g_fl_fired[1] == rig.ptrs[1]);
    CHECK(g_fl_fired[2] == rig.ptrs[2]);
    CHECK(ctx.mds_do_txs == 1);
    CHECK(ctx.mds_do_rdoq == 1);
    CHECK(ctx.mds_do_spatial_sse == 1);   // SSSE_MDS2 <= SSSE_MDS3
    CHECK(ctx.mds_fast_coeff_est_level == 1);
    CHECK(ctx.mds_subres_step == 0);      // pd1 -> 0
    CHECK(ctx.mds_do_chroma == 1);
    CHECK(paletteColors[0] == 1);         // scale_palette off

    // The palette scale: scale_palette on + DC + size > 0 -> colors *4.
    ctx.scalePalette = 1;
    g_fl_fired.clear();
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(paletteColors[0] == 4);
    CHECK(paletteColors[3] == 16);
    CHECK(paletteColors[4] == 5);   // beyond palette_size[0]
    // The second pass would scale again - reset.
    ctx.scalePalette = 0;
    paletteColors[0] = 1;
    paletteColors[1] = 2;
    paletteColors[2] = 3;
    paletteColors[3] = 4;

    // The IFS fold: IFS_MDS1 with both stages bypassed -> mds_do_ifs 1.
    ctx.ifs_level = kIfsMds1;
    ctx.performMds1 = 0;
    ctx.bypassMdStage1 = 1;
    ctx.bypassMdStage2 = 1;
    g_fl_fired.clear();
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(ctx.mds_do_ifs == 1);
    // IFS_MDS1, mds1 performed, stage 1 bypassed but not 2 -> 0.
    ctx.performMds1 = 1;
    ctx.bypassMdStage1 = 1;
    ctx.bypassMdStage2 = 0;
    g_fl_fired.clear();
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(ctx.mds_do_ifs == 0);
    // IFS_MDS2 + mds1 performed + stage2 not bypassed -> 0.
    ctx.ifs_level = kIfsMds2;
    g_fl_fired.clear();
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(ctx.mds_do_ifs == 0);

    // The ind-uv chroma update arm runs through updateIntraChromaMode.
    ctx.ifs_level = kIfsMds3;
    ctx.indUvAvail = 1;
    ctx.indUvLastMds = 1;
    g_fl_fired.clear();
    rig.cands[3].mode = l16_rdo::PAETH_PRED;  // intra
    rig.cands[3].uv_mode = 0;                  // UV_DC_PRED
    rig.cands[3].angle_delta_uv = 0;
    ctx.bestUvMode[l16_rdo::PAETH_PRED] = 1;  // UV_V_PRED
    ctx.bestUvAngle[l16_rdo::PAETH_PRED] = -1;
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(rig.cands[3].uv_mode == 1);
    CHECK(rig.cands[3].angle_delta_uv == -1);
    CHECK(rig.cands[3].transform_type_uv == l16_rdo::getIntraUvTxType(1, entropy::TX_16X16, 1));
    CHECK(rig.bfs[3].fast_chroma_rate == 7);
    // Chroma off (uv_mode > CHROMA_MODE_1) -> mds_do_chroma 0.
    ctx.uv_mode = 2;
    g_fl_fired.clear();
    mdc::mdStage3(&ctx, input, 0, 3, mdc::MdLosslessSeg{0, losslessOff3, 0}, 0);
    CHECK(ctx.mds_do_chroma == 0);
}

// trip 36: md_stage_3_pd0 + md_stage_3_light_pd1 (:7047-:7082).
TEST_CASE("l6 mdc mdStage3Pd0/LightPd1 staging") {
    mdc::FlCtx ctx = makeStageCtx();
    StageRig rig(2);
    ctx.cand_bf_ptr_array = rig.ptrs.data();
    ctx.mds0_best_idx = 1;
    ctx.subresStep = 2;
    g_fl_fired.clear();

    // pd0: 32x32 -> subres step 2; the callable fires on ptrs[1].
    mdc::PicBuf input{};
    mdc::mdStage3Pd0(&ctx, input, 0, 4);
    CHECK(ctx.mds_subres_step == 2);
    REQUIRE(g_fl_fired.size() == 1);
    CHECK(g_fl_fired[0] == rig.ptrs[1]);

    // pd0 with 8x8: MIN(1, 2) = 1.
    ctx.geom.bsize = entropy::BLOCK_8X8;
    ctx.geom.sq_size = 8;
    ctx.mds_subres_step = 2;
    g_fl_fired.clear();
    mdc::mdStage3Pd0(&ctx, input, 0, 4);
    CHECK(ctx.mds_subres_step == 1);
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.sq_size = 32;

    // light pd1: chroma + uv_intra_comp_only + rdoq; the bypass clears.
    ctx.bypass_encdec = 1;
    ctx.rdoqSkipUv = 1;
    ctx.rdoqDctDctOnly = 1;
    g_fl_fired.clear();
    mdc::mdStage3LightPd1(&ctx, input, 0);
    CHECK(ctx.mds_do_chroma == 1);
    CHECK(ctx.uv_intra_comp_only == 1);
    CHECK(ctx.rdoqSkipUv == 0);
    CHECK(ctx.rdoqDctDctOnly == 0);
    CHECK(ctx.mds_do_rdoq == 1);
    CHECK(ctx.mds_fast_coeff_est_level == 1);
    CHECK(ctx.mds_subres_step == 0);
    REQUIRE(g_fl_fired.size() == 1);
    CHECK(g_fl_fired[0] == rig.ptrs[1]);
}

// trip 37: update_intra_chroma_mode (:7020-:7045).
TEST_CASE("l6 mdc updateIntraChromaMode rewrites the chroma mode for intra-only blocks") {
    mdc::FlCtx ctx = makeStageCtx();
    StageRig rig(1);
    ctx.cand_bf_ptr_array = rig.ptrs.data();

    // Inter -> nothing.
    rig.cands[0].mode = l16_rdo::NEARESTMV;
    rig.cands[0].uv_mode = 0;
    mdc::updateIntraChromaMode(&ctx, &rig.bfs[0]);
    CHECK(rig.cands[0].uv_mode == 0);

    // sq_size 128 gate.
    rig.cands[0].mode = l16_rdo::PAETH_PRED;
    ctx.geom.sq_size = 128;
    ctx.geom.bsize = entropy::BLOCK_128X128;
    mdc::updateIntraChromaMode(&ctx, &rig.bfs[0]);
    CHECK(rig.cands[0].uv_mode == 0);
    ctx.geom.sq_size = 32;
    ctx.geom.bsize = entropy::BLOCK_32X32;

    // No uv -> nothing.
    ctx.has_uv = 0;
    mdc::updateIntraChromaMode(&ctx, &rig.bfs[0]);
    CHECK(rig.cands[0].uv_mode == 0);
    ctx.has_uv = 1;

    // Same mode + angle -> no rewrite, no rate call.
    rig.cands[0].uv_mode = 1;
    rig.cands[0].angle_delta_uv = -1;
    ctx.bestUvMode[l16_rdo::PAETH_PRED] = 1;
    ctx.bestUvAngle[l16_rdo::PAETH_PRED] = -1;
    mdc::updateIntraChromaMode(&ctx, &rig.bfs[0]);
    CHECK(rig.cands[0].uv_mode == 1);
    CHECK(rig.cands[0].transform_type_uv == 0);  // untouched (zero-init)

    // Different mode -> the rewrite + the derived tx type + the rate.
    ctx.bestUvMode[l16_rdo::PAETH_PRED] = 2;  // UV_H_PRED
    mdc::updateIntraChromaMode(&ctx, &rig.bfs[0]);
    CHECK(rig.cands[0].uv_mode == 2);
    CHECK(rig.cands[0].angle_delta_uv == -1);
    CHECK(rig.cands[0].transform_type_uv == l16_rdo::getIntraUvTxType(2, entropy::TX_16X16, 1));
    CHECK(rig.bfs[0].fast_chroma_rate == 7);
}

// ---------------------------------------------------------------------------
// S4: the post_mds0/1/2_nic_pruning trio (product_coding_loop.c
// :7734-:7938). Oracles: hand-derived band arithmetic at named boundaries
// (the qp-scaled THs, the class kill/dev bands, the rank-factor cand
// walks, the uint64 sentinel ~0 arm). Cost arithmetic: fc0 1000, fc1 1090,
// fc2 1080 (fast); fl0 1000, fl1 1010, fl2 1090 (full).
// ---------------------------------------------------------------------------

TEST_CASE("l6 mdc postMds0NicPruning class + cand bands") {
    // The qp fold: nic_pruning_qp_based_th_scaling disabled -> 1/1 (the
    // landed getQpBasedThScalingFactors default); the trio's THs scale by
    // DIVIDE_AND_ROUND(th * w, d).
    {
        std::uint32_t w = 0, d = 0;
        l16_rdo::mode_config::getQpBasedThScalingFactors(false, &w, &d, 50);
        CHECK(w == 1);
        CHECK(d == 1);
    }

    mdc::MdCandBf bf0{}, bf1{}, bf2{};
    std::uint64_t fc0 = 1000, fc1 = 1090, fc2 = 1080;
    bf0.fast_cost = &fc0;
    bf1.fast_cost = &fc1;
    bf2.fast_cost = &fc2;
    std::vector<mdc::MdCandBf*> ptrs{&bf0, &bf1, &bf2};
    std::uint32_t idx0[8] = {0, 2};
    std::uint32_t idx1[8] = {1};

    // Fixture A: the inter class kill + the intra cand walk.
    mdc::NicPruneCtx ctx{};
    ctx.slice_type_is_i = 0;
    ctx.md_stage_0_count[1] = 1;
    ctx.md_stage_1_count[1] = 1;
    ctx.md_stage_0_count[0] = 1;
    ctx.md_stage_1_count[0] = 2;
    ctx.cand_buff_indices[1] = idx1;
    ctx.cand_buff_indices[0] = idx0;
    ctx.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls ctrl{};
    ctrl.mds1_class_th = 5;    // dev 9 >= 5 -> kill class 1 (class 0's best == stage -> skipped)
    ctrl.mds1_band_cnt = 0;
    ctrl.mds1_cand_base_th_intra = 100;
    ctrl.mds1_cand_base_th_inter = 100;
    ctrl.mds1_cand_th_rank_factor = 0;
    ctx.perform_mds1 = 1;

    mdc::postMds0NicPruning(&ctx, ctrl, 1000);
    // Class 1: best 1090 vs stage 1000 -> dev 9 >= 5 -> killed; class 0's best == stage -> its class-th block is skipped.
    CHECK(ctx.md_stage_1_count[1] == 0);
    // Class 0: idx0[0] = fc0 1000; the walk: (fc2 1080-1000)*100/1000 = 8
    // < 100/1 -> count 2; loop ends (count == 2).
    CHECK(ctx.md_stage_1_count[0] == 2);
    CHECK(ctx.md_stage_1_total_count == 2);
    // Two surviving cands -> no MDS1 skip.
    CHECK(ctx.perform_mds1 == 1);

    // Fixture A2: one survivor -> enable_skipping_mds1 clears perform_mds1.
    mdc::NicPruneCtx ctxA{};
    ctxA.slice_type_is_i = 0;
    ctxA.md_stage_0_count[0] = 1;
    ctxA.md_stage_1_count[0] = 1;
    std::uint32_t idxA[8] = {0};
    ctxA.cand_buff_indices[0] = idxA;
    ctxA.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls a2{};
    a2.mds1_class_th = (std::uint64_t)~0;
    a2.mds1_cand_base_th_intra = (std::uint64_t)~0;
    a2.enable_skipping_mds1 = 1;
    ctxA.perform_mds1 = 1;
    // stage cost == best (1000) -> the class-th block skipped; the cand
    // walk keeps 1 -> total 1.
    mdc::postMds0NicPruning(&ctxA, a2, 1000);
    CHECK(ctxA.md_stage_1_count[0] == 1);
    CHECK(ctxA.md_stage_1_total_count == 1);
    CHECK(ctxA.perform_mds1 == 0);

    // Fixture B: the band split (no kill) + the intra/inter TH split.
    // class 3 idx {2,1}: best 1080 vs stage 1030 -> dev 4 < 10; band_cnt
    // 3, count 2 -> band 0 -> count DIVIDE_AND_ROUND(2, 1) = 2; the cand
    // walk (intra th 100): (1090-1080)*100/1080 = 0 < 100 -> keeps 2. The
    // inter TH is 0 - an inter-classed walk would stop at 1.
    mdc::NicPruneCtx ctx2{};
    ctx2.slice_type_is_i = 0;
    ctx2.md_stage_0_count[3] = 1;
    ctx2.md_stage_1_count[3] = 2;
    std::uint32_t idx3[8] = {2, 1};
    ctx2.cand_buff_indices[3] = idx3;
    ctx2.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls b{};
    b.mds1_class_th = 10;
    b.mds1_band_cnt = 3;
    b.mds1_cand_base_th_intra = 100;
    b.mds1_cand_base_th_inter = 0;
    ctx2.perform_mds1 = 1;
    mdc::postMds0NicPruning(&ctx2, b, 1030);
    CHECK(ctx2.md_stage_1_count[3] == 2);
    CHECK(ctx2.md_stage_1_total_count == 2);

    // Fixture C: the qp-scaled TH with the fold live (w 10, d 63 at qp 10):
    // class th 30 -> DIVIDE_AND_ROUND(300, 63) = 5; dev (1080-900)*100/900
    // = 20 >= 5 -> killed (the unscaled 30 would have kept it).
    mdc::NicPruneCtx ctx3{};
    ctx3.slice_type_is_i = 0;
    ctx3.qp_scaling_enable = 1;
    ctx3.qp = 10;
    ctx3.md_stage_0_count[1] = 1;
    ctx3.md_stage_1_count[1] = 2;
    std::uint32_t idx1b[8] = {2, 1};
    ctx3.cand_buff_indices[1] = idx1b;
    ctx3.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls c{};
    c.mds1_class_th = 30;
    c.mds1_cand_base_th_inter = 10;
    ctx3.perform_mds1 = 1;
    mdc::postMds0NicPruning(&ctx3, c, 900);
    CHECK(ctx3.md_stage_1_count[1] == 0);

    // Fixture D: the sentinel ~0 cand TH keeps the whole pre-count.
    mdc::NicPruneCtx ctx4{};
    ctx4.slice_type_is_i = 0;
    ctx4.md_stage_0_count[1] = 1;
    ctx4.md_stage_1_count[1] = 3;
    std::uint32_t idx1c[8] = {0, 2, 1};
    ctx4.cand_buff_indices[1] = idx1c;
    ctx4.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls d{};
    d.mds1_class_th = (std::uint64_t)~0;
    d.mds1_cand_base_th_inter = (std::uint64_t)~0;
    ctx4.perform_mds1 = 1;
    mdc::postMds0NicPruning(&ctx4, d, 900);
    CHECK(ctx4.md_stage_1_count[1] == 3);
    CHECK(ctx4.md_stage_1_total_count == 3);
}

TEST_CASE("l6 mdc postMds1NicPruning relative-deviation cand walk") {
    mdc::MdCandBf bf0{}, bf1{}, bf2{};
    std::uint64_t fl0 = 1000, fl1 = 1010, fl2 = 1090;
    bf0.full_cost = &fl0;
    bf1.full_cost = &fl1;
    bf2.full_cost = &fl2;
    std::vector<mdc::MdCandBf*> ptrs{&bf0, &bf1, &bf2};
    std::uint32_t idx1[8] = {0, 1, 2};

    mdc::NicPruneCtx ctx{};
    ctx.slice_type_is_i = 0;
    ctx.md_stage_1_count[1] = 3;
    ctx.md_stage_2_count[1] = 3;
    ctx.cand_buff_indices[1] = idx1;
    ctx.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls ctrl{};
    ctrl.mds2_class_th = (std::uint64_t)~0;
    ctrl.mds2_cand_base_th = 10;
    ctrl.mds2_cand_th_rank_factor = 0;
    ctrl.mds2_relative_dev_th = 0;
    // best 1000; dev(1) = 1 < 10 -> keep; dev(2) = 9 < 10 -> keep; count 3.
    mdc::postMds1NicPruning(&ctx, ctrl, 900);
    CHECK(ctx.md_stage_2_count[1] == 3);
    CHECK(ctx.md_stage_2_total_count == 3);

    // The rank-factor bump: cidx != mds1_best_class_it adds 3.
    mdc::NicPruneCtx ctx2{};
    ctx2.slice_type_is_i = 0;
    ctx2.md_stage_1_count[2] = 2;
    ctx2.md_stage_2_count[2] = 2;
    std::uint32_t idx2[8] = {1, 2};
    ctx2.cand_buff_indices[2] = idx2;
    ctx2.cand_bf_ptr_array = ptrs.data();
    ctx2.mds1_best_class_it = 1;  // class 2 != 1 -> +3
    mdc::NicPruningCtrls rf{};
    rf.mds2_class_th = (std::uint64_t)~0;
    rf.mds2_cand_base_th = 5;
    rf.mds2_cand_th_rank_factor = 1;
    rf.mds2_relative_dev_th = 0;
    // best = fl1 = 1010; dev(fl2) = 80*100/1010 = 7; th = 5/(1+3) = 1 ->
    // 7 < 1 false -> count 1.
    mdc::postMds1NicPruning(&ctx2, rf, 900);
    CHECK(ctx2.md_stage_2_count[2] == 1);
    CHECK(ctx2.md_stage_2_total_count == 1);

    // The mds0_best_idx == mds1_best_idx bump (+2) on the same class.
    mdc::NicPruneCtx ctx3{};
    ctx3.slice_type_is_i = 0;
    ctx3.md_stage_1_count[1] = 2;
    ctx3.md_stage_2_count[1] = 2;
    ctx3.cand_buff_indices[1] = idx1;
    ctx3.cand_bf_ptr_array = ptrs.data();
    ctx3.mds1_best_class_it = 1;
    ctx3.mds0_best_idx = 0;
    ctx3.mds1_best_idx = 0;
    mdc::NicPruningCtrls rf2{};
    rf2.mds2_class_th = (std::uint64_t)~0;
    rf2.mds2_cand_base_th = 5;
    rf2.mds2_cand_th_rank_factor = 1;
    rf2.mds2_relative_dev_th = 0;
    // best fl0 1000; dev(fl1) = 1; th = 5/3 = 1 -> 1 < 1 false -> 1.
    mdc::postMds1NicPruning(&ctx3, rf2, 900);
    CHECK(ctx3.md_stage_2_count[1] == 1);

    // The relative-dev gate extends: dev(1) = 1 <= 0 + 100 AND dev(1) = 1
    // < 1 false... the fl2 arm: dev = 9 <= 1 + 100 AND 9 < 1 false. Both
    // blocked by the abs TH -> count 1.
    mdc::NicPruneCtx ctx4{};
    ctx4.slice_type_is_i = 0;
    ctx4.md_stage_1_count[1] = 3;
    ctx4.md_stage_2_count[1] = 3;
    ctx4.cand_buff_indices[1] = idx1;
    ctx4.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls rel{};
    rel.mds2_class_th = (std::uint64_t)~0;
    rel.mds2_cand_base_th = 1;
    rel.mds2_cand_th_rank_factor = 0;
    rel.mds2_relative_dev_th = 100;
    mdc::postMds1NicPruning(&ctx4, rel, 900);
    CHECK(ctx4.md_stage_2_count[1] == 1);

    // The relative-dev arm LIVE: th 1000 (huge) keeps everything below the
    // absolute band at the first candidate: dev 1 < 1000 -> keep; count 2
    // then dev 9 <= 1 + 1000 and 9 < 1000 -> keep 3.
    mdc::NicPruningCtrls rel2{};
    rel2.mds2_class_th = (std::uint64_t)~0;
    rel2.mds2_cand_base_th = 1000;
    rel2.mds2_cand_th_rank_factor = 0;
    rel2.mds2_relative_dev_th = 100;
    mdc::postMds1NicPruning(&ctx, rel2, 900);
    CHECK(ctx.md_stage_2_count[1] == 3);
}

TEST_CASE("l6 mdc postMds2NicPruning i-multiply class fold + cand walk") {
    mdc::MdCandBf bf0{}, bf1{}, bf2{};
    std::uint64_t fl0 = 1000, fl1 = 1050, fl2 = 1010;
    bf0.full_cost = &fl0;
    bf1.full_cost = &fl1;
    bf2.full_cost = &fl2;
    std::vector<mdc::MdCandBf*> ptrs{&bf0, &bf1, &bf2};
    std::uint32_t idx0[8] = {0};
    std::uint32_t idx2[8] = {2, 1};

    // The I_SLICE class fold: MAX(25, 20*2) = 40; dev (1000-900)*100/900
    // = 11 < 40 -> no kill; band_cnt 0; the cand walk with the ~0 sentinel
    // keeps the pre-count.
    mdc::NicPruneCtx ctx{};
    ctx.slice_type_is_i = 1;
    ctx.md_stage_2_count[0] = 2;
    ctx.md_stage_3_count[0] = 3;
    ctx.cand_buff_indices[0] = idx0;
    ctx.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls ctrl{};
    ctrl.mds3_class_th = 20;
    ctrl.i_mds3_class_th_mult = 2;
    ctrl.mds3_band_cnt = 0;
    ctrl.mds3_cand_base_th = (std::uint64_t)~0;
    mdc::postMds2NicPruning(&ctx, ctrl, 900);
    CHECK(ctx.md_stage_3_count[0] == 3);
    CHECK(ctx.md_stage_3_total_count == 3);

    // The I-multiply fold is the live distinguisher at dev 33: best 1200
    // vs stage 900 -> dev = 300*100/900 = 33. mult 2 -> MAX(25, 40) = 40
    // -> 33 < 40 survives; mult 0 -> MAX(25, 0) = 25 -> 33 >= 25 kills.
    mdc::MdCandBf bf3{};
    std::uint64_t fl3 = 1200;
    bf3.full_cost = &fl3;
    std::vector<mdc::MdCandBf*> ptrs2{&bf3};
    std::uint32_t idxA[8] = {0};
    mdc::NicPruneCtx ctxB{};
    ctxB.slice_type_is_i = 1;
    ctxB.md_stage_2_count[0] = 1;
    ctxB.md_stage_3_count[0] = 1;
    ctxB.cand_buff_indices[0] = idxA;
    ctxB.cand_bf_ptr_array = ptrs2.data();
    mdc::NicPruningCtrls cB{};
    cB.mds3_class_th = 20;
    cB.i_mds3_class_th_mult = 2;   // 40
    cB.mds3_band_cnt = 0;
    cB.mds3_cand_base_th = (std::uint64_t)~0;
    mdc::postMds2NicPruning(&ctxB, cB, 900);
    CHECK(ctxB.md_stage_3_count[0] == 1);
    cB.i_mds3_class_th_mult = 0;   // 25
    mdc::postMds2NicPruning(&ctxB, cB, 900);
    CHECK(ctxB.md_stage_3_count[0] == 0);
}

// The mds3 cand walk + class kill (class 2, post-MDS2 full costs).
TEST_CASE("l6 mdc postMds2NicPruning cand walk + class kill") {
    mdc::MdCandBf bf0{}, bf1{}, bf2{};
    std::uint64_t fl0 = 1000, fl1 = 1050, fl2 = 1010;
    bf0.full_cost = &fl0;
    bf1.full_cost = &fl1;
    bf2.full_cost = &fl2;
    std::vector<mdc::MdCandBf*> ptrs{&bf0, &bf1, &bf2};
    std::uint32_t idx2[8] = {2, 1};

    // The cand walk on class 2: best fl2 1010; (fl1 1050-1010)*100/1010
    // = 3 < 10 -> keep 2.
    mdc::NicPruneCtx ctx2{};
    ctx2.slice_type_is_i = 0;
    ctx2.md_stage_2_count[2] = 2;
    ctx2.md_stage_3_count[2] = 2;
    ctx2.cand_buff_indices[2] = idx2;
    ctx2.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls c2{};
    c2.mds3_class_th = (std::uint64_t)~0;
    c2.mds3_cand_base_th = 10;
    mdc::postMds2NicPruning(&ctx2, c2, 900);
    CHECK(ctx2.md_stage_3_count[2] == 2);
    CHECK(ctx2.md_stage_3_total_count == 2);

    // The class kill: dev (1010-900)*100/900 = 12 >= 5 -> zero.
    mdc::NicPruneCtx ctx3{};
    ctx3.slice_type_is_i = 0;
    ctx3.md_stage_2_count[2] = 2;
    ctx3.md_stage_3_count[2] = 2;
    ctx3.cand_buff_indices[2] = idx2;
    ctx3.cand_bf_ptr_array = ptrs.data();
    mdc::NicPruningCtrls c3{};
    c3.mds3_class_th = 5;
    c3.mds3_cand_base_th = 10;
    mdc::postMds2NicPruning(&ctx3, c3, 900);
    CHECK(ctx3.md_stage_3_count[2] == 0);
    CHECK(ctx3.md_stage_3_total_count == 0);
}

// ---------------------------------------------------------------------------
// S5: svt_aom_move_blk_data + move_blk_data_redund (product_coding_loop.c
// :7131-:7236). Oracles: field-by-field copy comparisons; the palette gate
// runs through the landed allowPalette (CONFIG threaded); the blind
// byte-window copies are compared byte-by-byte.
// ---------------------------------------------------------------------------

namespace {

mdc::BlkMove makeBlkMove() {
    mdc::BlkMove m{};
    m.segment_id = 3;
    m.palette_size[0] = 2;
    m.palette_size[1] = 0;
    m.eob_y[0] = 11;
    m.eob_y[15] = 12;
    m.eob_u[0] = 13;
    m.eob_v[3] = 14;
    for (int i = 0; i < pipeline::kMaxTxbCount; ++i) m.tx_type[i] = static_cast<std::uint8_t>(i + 1);
    m.tx_type_uv = 7;
    for (int i = 0; i < pipeline::kMaxTxbCount; ++i) m.quant_dc_y[i] = static_cast<std::uint8_t>(i * 2);
    for (int i = 0; i < pipeline::kMaxTxbCountUv; ++i) {
        m.quant_dc_u[i] = 9;
        m.quant_dc_v[i] = 10;
    }
    m.y_has_coeff = 0x0F0F;
    m.u_has_coeff = 1;
    m.v_has_coeff = 1;
    m.overlappable_neighbors = 5;
    m.block_has_coeff = 1;
    m.qindex = 42;
    m.inter_mode_ctx = -3;
    m.mds_idx = 77;
    m.drl_index = 4;
    m.drl_ctx[0] = -1;
    m.drl_ctx[1] = 2;
    m.drl_ctx_near[0] = 3;
    m.drl_ctx_near[1] = -4;
    m.predmv_as_int[0] = 0x12345678;
    m.predmv_as_int[1] = 0x9ABCDEF0;
    m.cnt_nz_coeff = 33;
    m.full_dist = 12345;
    m.cost = 6789;
    m.wm0.wmtype = motion::amvp::IDENTITY;
    m.wm0.wmmat[0] = 111;
    m.wm1.wmtype = motion::amvp::AFFINE;
    m.wm1.wmmat[3] = 222;
    return m;
}

}  // namespace

TEST_CASE("l6 mdc moveBlkData copies the EcBlkStruct window with the palette gate") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.bwidth_uv = 16;
    ctx.geom.bheight_uv = 16;

    mdc::BlkMove src = makeBlkMove();
    std::uint16_t colors[24] = {5, 6, 7, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    src.palette_colors = colors;
    mdc::EcBlkMove dst{};

    // The palette gate (CONFIG_ENABLE_PALETTE threaded as 0 - the pinned
    // build): the palette copy is skipped, sizes copied.
    mdc::moveBlkData(&ctx, src, &dst, 0 /* palette cfg */, 1 /* palette level */);
    CHECK(dst.palette_size[0] == 2);
    CHECK(dst.eob_y[15] == 12);
    CHECK(dst.eob_v[3] == 14);
    CHECK(dst.tx_type[5] == 6);
    CHECK(dst.tx_type_uv == 7);
    CHECK(dst.overlappable_neighbors == 5);
    CHECK(dst.qindex == 42);
    CHECK(dst.inter_mode_ctx == -3);
    CHECK(dst.mds_idx == 77);
    CHECK(dst.drl_index == 4);
    CHECK(dst.drl_ctx[1] == 2);
    CHECK(dst.drl_ctx_near[0] == 3);
    CHECK(dst.predmv_as_int[0] == 0x12345678);
    CHECK(dst.predmv_as_int[1] == 0x9ABCDEF0);
    // The null-guarded av1xd copy: null dst -> nothing to observe; a
    // non-null dst window receives src bytes.
    std::uint8_t xdSrc[64], xdDst[64];
    for (int i = 0; i < 64; ++i) {
        xdSrc[i] = static_cast<std::uint8_t>(i * 3);
        xdDst[i] = 0xEE;
    }
    src.av1xd_bytes = xdSrc;
    src.av1xd_size = 64;
    dst.av1xd = xdDst;
    dst.av1xd_size = 64;
    mdc::moveBlkData(&ctx, src, &dst, 0, 1);
    CHECK(xdDst[0] == 0);
    CHECK(xdDst[63] == 189);
    // The palette arm live (cfg 1): the colors + idx map copy.
    std::uint8_t idxMap[4096] = {1, 2, 3, 4, 5, 6, 7, 8};
    src.palette_idx_map = idxMap;
    std::uint16_t dstColors[24] = {0};
    std::uint8_t dstIdx[4096] = {0};
    dst.palette_colors = dstColors;
    dst.palette_idx_map = dstIdx;
    mdc::moveBlkData(&ctx, src, &dst, 1, 1);
    CHECK(dstColors[0] == 5);
    CHECK(dstColors[1] == 6);
    CHECK(dstColors[7] == 0);
    CHECK(dstIdx[0] == 1);
    CHECK(dstIdx[7] == 8);
    CHECK(dstIdx[8] == 0);
    // The bsize gate: 4x4 -> allowPalette false even with cfg 1.
    ctx.geom.bsize = entropy::BLOCK_4X4;
    ctx.geom.bwidth = 4;
    ctx.geom.bheight = 4;
    ctx.geom.bwidth_uv = 2;
    ctx.geom.bheight_uv = 2;
    for (int i = 0; i < 24; ++i) dstColors[i] = 0;
    mdc::moveBlkData(&ctx, src, &dst, 1, 1);
    CHECK(dstColors[0] == 0);
}

TEST_CASE("l6 mdc moveBlkDataRedund copies the BlkStruct window + the recon pointers") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.bwidth_uv = 16;
    ctx.geom.bheight_uv = 16;
    ctx.pd_pass = 1;
    ctx.hbd_md = 0;

    mdc::BlkMove src = makeBlkMove();
    mdc::BlkMove dst{};

    std::uint16_t colors[24] = {5, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::uint8_t idxMap[4096] = {1, 2, 3, 4, 5, 6, 7, 8};
    src.palette_colors = colors;
    src.palette_idx_map = idxMap;
    std::uint16_t dstColors[24] = {0};
    std::uint8_t dstIdx[4096] = {0};
    dst.palette_colors = dstColors;
    dst.palette_idx_map = dstIdx;

    std::uint8_t bmSrc[16], bmDst[16];
    for (int i = 0; i < 16; ++i) {
        bmSrc[i] = static_cast<std::uint8_t>(i + 7);
        bmDst[i] = 0xDD;
    }
    src.block_mi_bytes = bmSrc;
    src.block_mi_size = 16;
    dst.block_mi_bytes = bmDst;
    dst.block_mi_size = 16;
    std::uint8_t xdSrc[8], xdDst[8];
    for (int i = 0; i < 8; ++i) {
        xdSrc[i] = static_cast<std::uint8_t>(i + 100);
        xdDst[i] = 0xCC;
    }
    src.av1xd_bytes = xdSrc;
    src.av1xd_size = 8;
    dst.av1xd_bytes = xdDst;
    dst.av1xd_size = 8;

    // The recon-pointer buffers must be bound BEFORE the first call - the
    // redundant walk always copies through the six pointers.
    std::uint8_t srcL[32], srcL1[16], srcL2[16], srcT[32], srcT1[16], srcT2[16];
    std::uint8_t dstL[32], dstL1[16], dstL2[16], dstT[32], dstT1[16], dstT2[16];
    std::uint16_t srcL16[32], srcL16b[16], srcL16c[16], srcT16[32], srcT16b[16], srcT16c[16];
    std::uint16_t dstL16[32], dstL16b[16], dstL16c[16], dstT16[32], dstT16b[16], dstT16c[16];
    for (int i = 0; i < 32; ++i) {
        srcL[i] = static_cast<std::uint8_t>(i + 1);
        dstL[i] = 0;
        srcT[i] = static_cast<std::uint8_t>(i + 2);
        dstT[i] = 0;
        srcL16[i] = static_cast<std::uint16_t>(i + 500);
        dstL16[i] = 7;
        srcT16[i] = static_cast<std::uint16_t>(i + 600);
        dstT16[i] = 7;
    }
    for (int i = 0; i < 16; ++i) {
        srcL1[i] = 21; dstL1[i] = 0;
        srcL2[i] = 22; dstL2[i] = 0;
        srcT1[i] = 23; dstT1[i] = 0;
        srcT2[i] = 24; dstT2[i] = 0;
        srcL16b[i] = 41; dstL16b[i] = 7;
        srcL16c[i] = 42; dstL16c[i] = 7;
        srcT16b[i] = 43; dstT16b[i] = 7;
        srcT16c[i] = 44; dstT16c[i] = 7;
    }
    src.neigh_left_recon[0] = srcL;
    src.neigh_left_recon[1] = srcL1;
    src.neigh_left_recon[2] = srcL2;
    src.neigh_top_recon[0] = srcT;
    src.neigh_top_recon[1] = srcT1;
    src.neigh_top_recon[2] = srcT2;
    src.neigh_left_recon_16bit[0] = srcL16;
    src.neigh_left_recon_16bit[1] = srcL16b;
    src.neigh_left_recon_16bit[2] = srcL16c;
    src.neigh_top_recon_16bit[0] = srcT16;
    src.neigh_top_recon_16bit[1] = srcT16b;
    src.neigh_top_recon_16bit[2] = srcT16c;
    dst.neigh_left_recon[0] = dstL;
    dst.neigh_left_recon[1] = dstL1;
    dst.neigh_left_recon[2] = dstL2;
    dst.neigh_top_recon[0] = dstT;
    dst.neigh_top_recon[1] = dstT1;
    dst.neigh_top_recon[2] = dstT2;
    dst.neigh_left_recon_16bit[0] = dstL16;
    dst.neigh_left_recon_16bit[1] = dstL16b;
    dst.neigh_left_recon_16bit[2] = dstL16c;
    dst.neigh_top_recon_16bit[0] = dstT16;
    dst.neigh_top_recon_16bit[1] = dstT16b;
    dst.neigh_top_recon_16bit[2] = dstT16c;

    mdc::moveBlkDataRedund(&ctx, src, &dst, 1 /* palette cfg */, 1 /* palette level */);
    CHECK(dst.segment_id == 3);
    CHECK(dstColors[0] == 5);
    CHECK(dstColors[1] == 6);
    CHECK(dstColors[2] == 0);
    CHECK(dstIdx[7] == 8);
    CHECK(dstIdx[8] == 0);
    CHECK(dst.palette_size[0] == 2);
    CHECK(dst.y_has_coeff == 0x0F0F);
    CHECK(dst.u_has_coeff == 1);
    CHECK(dst.overlappable_neighbors == 5);
    CHECK(dst.block_has_coeff == 1);
    CHECK(dst.qindex == 42);
    for (int i = 0; i < 16; ++i) CHECK(bmDst[i] == (i + 7));
    for (int i = 0; i < 8; ++i) CHECK(xdDst[i] == (i + 100));
    CHECK(dst.drl_ctx[1] == 2);
    CHECK(dst.cnt_nz_coeff == 33);
    CHECK(dst.full_dist == 12345);
    CHECK(dst.cost == 6789);
    CHECK(dst.wm0.wmmat[0] == 111);
    CHECK(dst.wm1.wmmat[3] == 222);
    CHECK(dst.tx_type[0] == 1);
    CHECK(dst.quant_dc_y[1] == 2);
    CHECK(dstL[0] == 1);
    CHECK(dstL[31] == 32);
    CHECK(dstT[0] == 2);
    CHECK(dstT[31] == 33);
    CHECK(dstL1[0] == 21);
    CHECK(dstL2[15] == 22);
    CHECK(dstT1[15] == 23);
    CHECK(dstT2[0] == 24);
    // The 16-bit set untouched at hbd 0 without the save-both gate.
    CHECK(dstL16[0] == 7);
    CHECK(dstT16[31] == 7);

    // The save-both gate: bit-depth > 8 + bypass + hbd_md 0 + PD_PASS_1.
    ctx.encoder_bit_depth_gt_8 = 1;
    ctx.bypass_encdec = 1;
    mdc::moveBlkDataRedund(&ctx, src, &dst, 1, 1);
    CHECK(dstL16[0] == 500);
    CHECK(dstL16[31] == 531);
    CHECK(dstT16[0] == 600);
    CHECK(dstT16[31] == 631);
    // And the 8-bit set copied too.
    CHECK(dstL[0] == 1);
    ctx.encoder_bit_depth_gt_8 = 0;
    ctx.bypass_encdec = 0;

    // The hbd walk: hbd_md 1 copies ONLY the 16-bit set.
    ctx.hbd_md = 1;
    for (int i = 0; i < 32; ++i) {
        dstL[i] = 0xEE;
        dstT[i] = 0xEE;
        dstL16[i] = 7;
        dstT16[i] = 7;
    }
    mdc::moveBlkDataRedund(&ctx, src, &dst, 1, 1);
    CHECK(dstL[0] == 0xEE);
    CHECK(dstT[31] == 0xEE);
    CHECK(dstL16[0] == 500);
    CHECK(dstT16[31] == 631);
    // The save-both gate's !hbd_md term: hbd 1 + bd>8 + bypass + PD_PASS_1
    // still does NOT copy the 8-bit set (the hbd_md arm alone runs).
    for (int i = 0; i < 32; ++i) {
        dstL[i] = 0xEE;
        dstT[i] = 0xEE;
        dstL16[i] = 7;
        dstT16[i] = 7;
    }
    ctx.encoder_bit_depth_gt_8 = 1;
    ctx.bypass_encdec = 1;
    mdc::moveBlkDataRedund(&ctx, src, &dst, 1, 1);
    CHECK(dstL[0] == 0xEE);
    CHECK(dstT[31] == 0xEE);
    CHECK(dstL16[0] == 500);
    CHECK(dstT16[31] == 631);
    ctx.encoder_bit_depth_gt_8 = 0;
    ctx.bypass_encdec = 0;
    ctx.hbd_md = 0;
}

// ---------------------------------------------------------------------------
// S6: copy_recon_md + copy_recon_light_pd1 + convert_md_recon_16bit_to_8bit
// (product_coding_loop.c:8375-:8853). Oracles: pointer-walk comparisons -
// the top/bottom-row and left/right-column recon copies against the same
// gather transcribed in the test; the 16-bit NA half-offset quirk pinned
// (the CONFIG=0 byte-arithmetic na helpers).
// ---------------------------------------------------------------------------

namespace {

// A sample-granularity NA ring over caller-owned storage: left/top rings +
// the topleft ring of (w + h) entries.
struct NaRig {
    pipeline::NeighborArrayUnit na;
    std::vector<std::uint8_t> left;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> tl;
    NaRig(int w, int h, int unitSize = 1) {
        left.assign((h >> 0) * unitSize, 0x55);
        top.assign((w >> 0) * unitSize, 0x55);
        tl.assign(((w + h) >> 0) * unitSize, 0x55);
        na.left_array = left.data();
        na.top_array = top.data();
        na.top_left_array = tl.data();
        na.left_array_size = static_cast<std::uint32_t>(left.size());
        na.top_array_size = static_cast<std::uint32_t>(top.size());
        na.top_left_array_size = static_cast<std::uint32_t>(tl.size());
        na.unit_size = static_cast<std::uint8_t>(unitSize);
        na.granularity_log2 = 0;
    }
};

}  // namespace

// trip 38: copy_recon_md (:8375-:8598) - the plain 8-bit arm, the CFL arm,
// the bypass buffer selection and the 16-bit/hbd arms.
TEST_CASE("l6 mdc copyReconMd walks the recon edges into the blk window") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.bwidth_uv = 8;
    ctx.geom.bheight_uv = 8;
    ctx.geom.sq_size = 16;
    ctx.hbd_md = 0;
    ctx.pd_pass = 1;
    ctx.has_uv = 1;
    ctx.uv_mode = 1;   // <= CHROMA_MODE_1

    mdc::BlkMove blk{};
    std::uint8_t topY[32], leftY[32], topU[16], leftU[16], topV[16], leftV[16];
    std::uint16_t topY16[32], leftY16[32], topU16[16], leftU16[16], topV16[16], leftV16[16];
    blk.neigh_top_recon[0] = topY;
    blk.neigh_left_recon[0] = leftY;
    blk.neigh_top_recon[1] = topU;
    blk.neigh_left_recon[1] = leftU;
    blk.neigh_top_recon[2] = topV;
    blk.neigh_left_recon[2] = leftV;
    blk.neigh_top_recon_16bit[0] = topY16;
    blk.neigh_left_recon_16bit[0] = leftY16;
    blk.neigh_top_recon_16bit[1] = topU16;
    blk.neigh_left_recon_16bit[1] = leftU16;
    blk.neigh_top_recon_16bit[2] = topV16;
    blk.neigh_left_recon_16bit[2] = leftV16;
    for (int i = 0; i < 32; ++i) {
        topY[i] = 0x77; leftY[i] = 0x77; topY16[i] = 0x7777; leftY16[i] = 0x7777;
    }
    for (int i = 0; i < 16; ++i) {
        topU[i] = 0x77; leftU[i] = 0x77; topV[i] = 0x77; leftV[i] = 0x77;
        topU16[i] = 0x7777; leftU16[i] = 0x7777; topV16[i] = 0x7777; leftV16[i] = 0x7777;
    }

    // The recon buffer: 16x16 blocks with the bottom row 1..16 and the
    // right column 101..116; the chroma 8x8 with the bottom row 201..208
    // and the right column 251..258.
    mdc::PicBuf recon{};
    std::vector<std::uint8_t> y(16 * 20, 0);
    std::vector<std::uint8_t> u(8 * 10, 0);
    std::vector<std::uint8_t> v(8 * 10, 0);
    for (int c = 0; c < 15; ++c) y[15 * 16 + c] = static_cast<std::uint8_t>(c + 1);
    for (int r = 0; r < 15; ++r) y[r * 16 + 15] = static_cast<std::uint8_t>(r + 101);
    y[15 * 16 + 15] = 0xFF;  // the corner
    for (int c = 0; c < 7; ++c) u[7 * 8 + c] = static_cast<std::uint8_t>(c + 201);
    for (int r = 0; r < 8; ++r) u[r * 8 + 7] = static_cast<std::uint8_t>(r + 221);
    for (int c = 0; c < 7; ++c) v[7 * 8 + c] = static_cast<std::uint8_t>(c + 201);
    for (int r = 0; r < 8; ++r) v[r * 8 + 7] = static_cast<std::uint8_t>(r + 221);
    recon.buf = y.data();
    recon.stride = 16;
    recon.u_buf = u.data();
    recon.u_stride = 8;
    recon.v_buf = v.data();
    recon.v_stride = 8;

    mdc::MdCandBf bf{};
    bf.recon = recon;

    mdc::copyReconMd(&ctx, &bf, &blk);
    for (int c = 0; c < 15; ++c) {
        CHECK(topY[c] == c + 1);
        CHECK(leftY[c] == c + 101);
    }
    CHECK(topY[15] == 0xFF);   // the corner pixel
    CHECK(leftY[15] == 0xFF);
    for (int c = 0; c < 7; ++c) {
        CHECK(topU[c] == c + 201);
        CHECK(leftU[c] == c + 221);
        CHECK(topV[c] == c + 201);
        CHECK(leftV[c] == c + 221);
    }
    CHECK(topU[7] == 228);   // the corner pixel
    CHECK(topV[7] == 228);
    // The 16-bit set untouched at hbd 0 without the save-both gate.
    CHECK(topY16[0] == 0x7777);

    // The bypass arm: fixed_partition routes to the threaded recon pic
    // (the svt_aom_get_recon_pic wall pre-resolved); else recon_tmp.
    ctx.bypass_encdec = 1;
    ctx.fixed_partition = 1;
    mdc::PicBuf finalRecon{};
    finalRecon.buf = y.data();
    finalRecon.stride = 16;
    finalRecon.u_buf = u.data();
    finalRecon.u_stride = 8;
    finalRecon.v_buf = v.data();
    finalRecon.v_stride = 8;
    ctx.bypass_recon_pic = finalRecon;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    // Re-zero the dst and re-paint the buffer at the block origin: the
    // bypass read starts at (blk_org_y*stride + blk_org_x) - 0 here.
    for (int i = 0; i < 32; ++i) {
        topY[i] = 0x77; leftY[i] = 0x77;
    }
    mdc::copyReconMd(&ctx, &bf, &blk);
    CHECK(topY[0] == 1);    // the bypass read's bottom row (same buffer)
    // The recon_tmp arm: fixed_partition 0 -> the recon_tmp buffer at
    // offset 0 (the blk_ptr->recon_tmp wall threaded on the carrier).
    ctx.fixed_partition = 0;
    ctx.recon_tmp = finalRecon;
    for (int i = 0; i < 32; ++i) {
        topY[i] = 0x77; leftY[i] = 0x77;
    }
    mdc::copyReconMd(&ctx, &bf, &blk);
    CHECK(topY[0] == 1);
    ctx.bypass_encdec = 0;
    ctx.recon_tmp = mdc::PicBuf{};

    // The CFL arm: has_uv 0 + cfl enabled -> the luma-only copy into the
    // cfl_temp window at the SB-relative offset (all 16 recon rows).
    ctx.has_uv = 0;
    ctx.cflEnabled = 1;
    ctx.blk_org_x = 33;
    ctx.blk_org_y = 16;
    ctx.sb_origin_x = 32;
    ctx.sb_origin_y = 16;
    // Reference md_process.c:313 sizes this buffer sb_size*sb_size; the
    // fixture's dst_offset is 1 and each of the 16 rows writes 16 bytes at
    // stride 16, so the last row reaches byte 256. Give the fixture a
    // 32x32 window rather than the old exact 16x16 that clipped that row.
    std::vector<std::uint8_t> cflTemp(32 * 32, 0xEE);
    ctx.cfl_temp_luma_recon = cflTemp.data();
    mdc::copyReconMd(&ctx, &bf, &blk);
    // dst_offset = (33-32) + (16-16)*16 = 1. The recon row 15 col 0 = 1.
    CHECK(cflTemp[1] == 0);                 // recon row 0 col 0
    CHECK(cflTemp[1 + 15 * 16] == 1);       // recon row 15 col 0
    CHECK(cflTemp[1 + 15 * 16 + 15] == 0xFF); // the recon corner
    ctx.cflEnabled = 0;
    ctx.has_uv = 1;
}

// trip 39: copy_recon_light_pd1 (:8602-:8748) - the NA ring writes.
TEST_CASE("l6 mdc copyReconLightPd1 writes the NA rings from the recon") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.bwidth_uv = 8;
    ctx.geom.bheight_uv = 8;
    ctx.blk_org_x = 16;
    ctx.blk_org_y = 16;
    ctx.round_origin_x = 16;
    ctx.round_origin_y = 16;
    ctx.hbd_md = 0;

    NaRig rigY(64, 64);
    NaRig rigU(32, 32);
    NaRig rigV(32, 32);
    ctx.reconNeighY = &rigY.na;
    ctx.reconNeighCb = &rigU.na;
    ctx.reconNeighCr = &rigV.na;

    mdc::PicBuf recon{};
    std::vector<std::uint8_t> y(32 * 32, 0);
    std::vector<std::uint8_t> u(16 * 16, 0);
    std::vector<std::uint8_t> v(16 * 16, 0);
    // The no-bypass read sits at the BUFFER ORIGIN: the block's bottom row
    // (y[15*32 + 0..15]) and right column (y[0..15 rows, col 15]).
    // The no-bypass read sits at the buffer origin (0,0).
    for (int c = 0; c < 15; ++c) y[15 * 32 + c] = static_cast<std::uint8_t>(c + 1);
    for (int r = 0; r < 15; ++r) y[r * 32 + 15] = static_cast<std::uint8_t>(r + 101);
    y[15 * 32 + 15] = 0xFF;  // the corner
    // The bypass arm reads at (16,16): the same block painted there.
    for (int c = 0; c < 15; ++c) y[31 * 32 + 16 + c] = static_cast<std::uint8_t>(c + 1);
    for (int r = 0; r < 15; ++r) y[(16 + r) * 32 + 31] = static_cast<std::uint8_t>(r + 101);
    y[31 * 32 + 31] = 0xFF;
    for (int c = 0; c < 7; ++c) u[7 * 16 + c] = static_cast<std::uint8_t>(c + 201);
    for (int r = 0; r < 8; ++r) u[r * 16 + 7] = static_cast<std::uint8_t>(r + 221);
    for (int c = 0; c < 7; ++c) v[7 * 16 + c] = static_cast<std::uint8_t>(c + 201);
    for (int r = 0; r < 8; ++r) v[r * 16 + 7] = static_cast<std::uint8_t>(r + 221);
    recon.buf = y.data();
    recon.stride = 32;
    recon.u_buf = u.data();
    recon.u_stride = 16;
    recon.v_buf = v.data();
    recon.v_stride = 16;

    mdc::MdCandBf bf{};
    bf.recon = recon;

    // The no-bypass arm: recon = cand_bf->recon, offsets 0.
    mdc::copyReconLightPd1(&ctx, &bf);
    // Y: top ring at na top[(16 + 0..15)] = 1..15 + corner; left ring left
    // [(16 + 0..15)] = 101..115 + corner.
    for (int c = 0; c < 15; ++c) {
        CHECK(rigY.top[16 + c] == c + 1);
        CHECK(rigY.left[16 + c] == c + 101);
    }
    CHECK(rigY.top[31] == 0xFF);
    CHECK(rigY.left[31] == 0xFF);
    // The botleft/topright ring writes (the topleft offset = left_size + x
    // - y, left_size 64): the bottom row lands at tl[49..64] = {1..15,
    // corner}; the right column walks tl[79] down to tl[64] = {101..115,
    // corner} - tl[64] holds the corner (the last write wins: 0xFF).
    CHECK(rigY.tl[49] == 1);
    CHECK(rigY.tl[63] == 15);
    CHECK(rigY.tl[64] == 0xFF);
    CHECK(rigY.tl[79] == 101);
    for (int c = 0; c < 7; ++c) {
        CHECK(rigU.top[8 + c] == c + 201);
        CHECK(rigV.top[8 + c] == c + 201);
    }
    CHECK(rigU.top[15] == 228);
    CHECK(rigV.top[15] == 228);
    // Cb left ring: left[(8 + 0..7)] = 221..228.
    CHECK(rigU.left[8] == 221);
    CHECK(rigU.left[15] == 228);

    // The bypass arm: the recon pic threads (the is_ref/recon_pic wall
    // pre-resolved); the offsets recompute from blk_org.
    ctx.bypass_encdec = 1;
    ctx.bypass_recon_pic = recon;
    NaRig rigY2(64, 64);
    ctx.reconNeighY = &rigY2.na;
    mdc::copyReconLightPd1(&ctx, &bf);
    // rec_luma_offset = 16*32 + 16 = 528; the bottom row source = 528 +
    // 15*32 + c = 1008 + c = y[1008 + c] = (c + 1) + the corner at 31.
    CHECK(rigY2.top[16] == 1);
    CHECK(rigY2.top[31] == 0xFF);
    ctx.bypass_encdec = 0;
}

// trip 40: convert_md_recon_16bit_to_8bit (:8753-:8853) - the unpack walk
// through the landed msbUnPack2d (the svt_aom_un_pack2d C twin).
TEST_CASE("l6 mdc convertMdRecon16bitTo8bit unpacks through msbUnPack2d") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.bwidth_uv = 8;
    ctx.geom.bheight_uv = 8;
    ctx.blk_org_x = 8;
    ctx.blk_org_y = 8;
    ctx.round_origin_x = 8;
    ctx.round_origin_y = 8;

    // The 16-bit recon (the fixed_partition arm threads the 16-bit pic;
    // the else arm threads recon_tmp) - 10-bit values.
    mdc::PicBuf r16{};
    std::vector<std::uint8_t> y16b(32 * 24 * 2, 0);
    std::vector<std::uint8_t> u16b(16 * 12 * 2, 0);
    std::vector<std::uint8_t> v16b(16 * 12 * 2, 0);
    auto y16 = reinterpret_cast<std::uint16_t*>(y16b.data());
    auto u16 = reinterpret_cast<std::uint16_t*>(u16b.data());
    auto v16 = reinterpret_cast<std::uint16_t*>(v16b.data());
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) y16[(8 + r) * 32 + (8 + c)] = static_cast<std::uint16_t>(r * 16 + c);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) u16[(4 + r) * 16 + (4 + c)] = static_cast<std::uint16_t>(0x300 + r * 8 + c);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) v16[(4 + r) * 16 + (4 + c)] = static_cast<std::uint16_t>(0x3FF - (r * 8 + c));
    r16.buf = y16b.data();
    r16.stride = 32;
    r16.u_buf = u16b.data();
    r16.u_stride = 16;
    r16.v_buf = v16b.data();
    r16.v_stride = 16;

    // The 8-bit recon pic with the bit-inc planes.
    mdc::PicBuf r8{};
    std::vector<std::uint8_t> y8(32 * 24, 0xEE);
    std::vector<std::uint8_t> u8(16 * 12, 0xEE);
    std::vector<std::uint8_t> v8(16 * 12, 0xEE);
    std::vector<std::uint8_t> y8n(32 * 24, 0xEE);
    std::vector<std::uint8_t> u8n(16 * 12, 0xEE);
    std::vector<std::uint8_t> v8n(16 * 12, 0xEE);
    r8.buf = y8.data();
    r8.stride = 32;
    r8.u_buf = u8.data();
    r8.u_stride = 16;
    r8.v_buf = v8.data();
    r8.v_stride = 16;
    r8.y_bit_inc = y8n.data();
    r8.y_stride_bit_inc = 32;
    r8.u_bit_inc = u8n.data();
    r8.u_stride_bit_inc = 16;
    r8.v_bit_inc = v8n.data();
    r8.v_stride_bit_inc = 16;

    // The fixed_partition arm: the 16-bit offsets are the blk origin.
    ctx.fixed_partition = 1;
    mdc::convertMdRecon16bitTo8bit(&ctx, r8, r16);
    // The unpack semantics (svt_enc_msb_un_pack2_d): out8 = in16 >> 2; the
    // nbit plane = (in16 & 3) << 6.
    CHECK(y8[8 * 32 + 8] == (0 >> 2));
    CHECK(y8[8 * 32 + 9] == (1 >> 2));
    CHECK(y8[9 * 32 + 8] == (16 >> 2));
    CHECK(y8n[8 * 32 + 9] == ((1 & 3) << 6));
    CHECK(u8[4 * 16 + 4] == (0x300 >> 2));
    CHECK(v8[4 * 16 + 4] == (0x3FF >> 2));
    CHECK(v8n[4 * 16 + 4] == ((0x3FF & 3) << 6));

    // The recon_tmp arm: the 16-bit offsets fold to 0.
    ctx.fixed_partition = 0;
    for (int i = 0; i < y8.size(); ++i) y8[i] = 0xEE;
    mdc::convertMdRecon16bitTo8bit(&ctx, r8, r16);
    // The 16-bit read starts at (0,0) of the 16-bit buffer: element 0 = 0.
    CHECK(y8[8 * 32 + 8] == 0);
}


// ---------------------------------------------------------------------------
// S7: init_block_data + update_neighbour_arrays(+pd0) + the palette alloc
// gate + update_redundant + eval_sub_depth_skip_cond1 + faster_md_settings
// _nsq (product_coding_loop.c:10112-:10349). Oracles: the arithmetic
// transcriptions (the mi/ROUND_UV folds, the three-arm NA select, the
// float std-dev gate, the MIN/MAX settings folds).
// ---------------------------------------------------------------------------

TEST_CASE("l6 mdc initBlockData derives the block geometry state") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.bwidth_uv = 8;
    ctx.geom.bheight_uv = 8;
    ctx.geom.sq_size = 16;
    ctx.qp_index = 33;
    ctx.sb64SbSizeIs64 = 1;   // scs->super_block_size == 64

    mdc::BlkMove blk{};
        std::uint16_t palColors[24];
    std::uint8_t palIdx[4096];
    mdc::initBlockData(&ctx, &blk, 8 /* mi_row */, 4 /* mi_col */, pipeline::PART_H, 7 /* blk_idx_mds */,
                       1 /* palette cfg */, 1 /* palette level */, palColors, palIdx);
    CHECK(blk.palette_colors == palColors);
    CHECK(blk.palette_idx_map == palIdx);
    CHECK(blk.palette_mem == 1);
    // The mem gate: a second init does not rebind.
    mdc::initBlockData(&ctx, &blk, 8, 4, pipeline::PART_H, 7, 1, 1, nullptr, nullptr);
    CHECK(blk.palette_colors == palColors);
    // The palette gate off: no bind, no mem.
    mdc::BlkMove blk2{};
    mdc::initBlockData(&ctx, &blk2, 8, 4, pipeline::PART_H, 7, 0, 1, palColors, palIdx);
    CHECK(blk2.palette_colors == nullptr);
    CHECK(blk2.palette_mem == 0);
    CHECK(ctx.scalePalette == 0);
    CHECK(ctx.blk_org_x == 16);   // mi_col << MI_SIZE_LOG2
    CHECK(ctx.blk_org_y == 32);
    CHECK(ctx.round_origin_x == 16);   // ROUND_UV
    CHECK(ctx.round_origin_y == 32);
    CHECK(ctx.has_uv == 1);       // is_chroma_reference(8, 4, 16x16, 1, 1)
    CHECK(ctx.shape == pipeline::PART_H);
    CHECK(blk.mds_idx == 7);
    CHECK(blk.qindex == 33);
    CHECK(blk.palette_size[0] == 0);
    CHECK(blk.palette_size[1] == 0);
    CHECK(ctx.sb64_sq_no4xn_geom == 1);   // 64 SB + square + > BLOCK_8X4

    // The 8x4 gate: bwidth != bheight -> the flag stays 0.
    ctx.geom.bsize = entropy::BLOCK_8X16;
    ctx.geom.bwidth = 8;
    ctx.geom.bheight = 16;
    ctx.sb64_sq_no4xn_geom = 0;
    mdc::initBlockData(&ctx, &blk, 0, 0, pipeline::PART_N, 0, 1, 1, nullptr, nullptr);
    CHECK(ctx.sb64_sq_no4xn_geom == 0);

    // The chroma gate: 8x8 at (1,1) IS a chroma reference (bh even); the
    // 4x4 at (1, 0) is not (odd-row 4x4 carries no chroma).
    ctx.geom.bsize = entropy::BLOCK_8X8;
    mdc::initBlockData(&ctx, &blk, 1, 1, pipeline::PART_N, 0, 1, 1, nullptr, nullptr);
    CHECK(ctx.has_uv == 1);
    ctx.geom.bsize = entropy::BLOCK_4X4;
    ctx.geom.bwidth = 4;
    ctx.geom.bheight = 4;
    ctx.geom.bwidth_uv = 2;
    ctx.geom.bheight_uv = 2;
    mdc::initBlockData(&ctx, &blk, 1, 0, pipeline::PART_N, 0, 1, 1, nullptr, nullptr);
    CHECK(ctx.has_uv == 0);
}

TEST_CASE("l6 mdc updateNeighbourArrays selects the NA set per depth state") {
    mdc::FlCtx ctx{};
    ctx.encoder_bit_depth_gt_8 = 0;
    ctx.bypass_encdec = 0;
    ctx.hbd_md = 0;
    ctx.pd_pass = 0;
    ctx.tile_index = 1;

    pipeline::NeighborArrayUnit na;
    pipeline::MdPcs nas{};
    // Slot MD_NEIGHBOR_ARRAY_INDEX = 1, tile 1: the selected set.
    nas.mdleaf_partition_na[1] = &na;
    nas.md_luma_recon_na[1] = &na;
    nas.md_cb_recon_na[1] = &na;
    nas.md_cr_recon_na[1] = &na;
    nas.md_luma_recon_na_16bit[1] = &na;
    nas.md_cb_recon_na_16bit[1] = &na;
    nas.md_cr_recon_na_16bit[1] = &na;
    nas.md_y_dcs_na[1] = &na;
    nas.md_cb_dc_sign_level_coeff_na[1] = &na;
    nas.md_cr_dc_sign_level_coeff_na[1] = &na;
    nas.md_txfm_context_array[1] = &na;

    // The !hbd arm: the 8-bit recon set + the dc/txfm set.
    mdc::updateNeighbourArrays(&ctx, nas);
    CHECK(ctx.reconNeighY == &na);
    CHECK(ctx.reconNeighCb == &na);
    CHECK(ctx.reconNeighCr == &na);
    CHECK(ctx.lumaReconNa16bit == nullptr);   // untouched
    CHECK(ctx.leafPartitionNa == &na);
    CHECK(ctx.lumaDcSignLevelCoeffNa == &na);
    CHECK(ctx.cbDcSignLevelCoeffNa == &na);
    CHECK(ctx.crDcSignLevelCoeffNa == &na);
    CHECK(ctx.txfmContextArray == &na);

    // The hbd arm: ONLY the 16-bit set + the dc/txfm set.
    ctx.reconNeighY = nullptr;
    ctx.hbd_md = 1;
    mdc::updateNeighbourArrays(&ctx, nas);
    CHECK(ctx.reconNeighY == nullptr);
    CHECK(ctx.lumaReconNa16bit == &na);

    // The save-both arm: BOTH sets (bd>8 + bypass + !hbd + PD_PASS_1).
    ctx.hbd_md = 0;
    ctx.encoder_bit_depth_gt_8 = 1;
    ctx.bypass_encdec = 1;
    ctx.pd_pass = 1;
    mdc::updateNeighbourArrays(&ctx, nas);
    CHECK(ctx.reconNeighY == &na);
    CHECK(ctx.lumaReconNa16bit == &na);

    // The pd0 arm: recon_neigh_y only.
    mdc::FlCtx ctx2{};
    ctx2.tile_index = 1;
    mdc::updateNeighbourArraysPd0(&ctx2, nas);
    CHECK(ctx2.reconNeighY == &na);
    CHECK(ctx2.reconNeighCb == nullptr);
}

TEST_CASE("l6 mdc updateRedundant copies the redundant block under the gates") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_16X16;
    ctx.geom.bwidth = 16;
    ctx.geom.bheight = 16;
    ctx.geom.bwidth_uv = 8;
    ctx.geom.bheight_uv = 8;
    ctx.shape = pipeline::PART_N;   // SQ -> no redundancy
    ctx.redundant_blk = 1;

    mdc::BlkMove src = makeBlkMove();
    mdc::BlkMove dst{};
    // The redund move always walks the six recon pointers - bind them on
    // every BlkMove the walk targets.
    std::uint8_t sL0[16], sL1[8], sL2[8], sT0[16], sT1[8], sT2[8];
    std::uint8_t dL0[16], dL1[8], dL2[8], dT0[16], dT1[8], dT2[8];
    std::uint16_t sL16[16], sT16[16], dL16[16], dT16[16];
    std::uint16_t dL16b[16], dL16c[16], dT16b[16], dT16c[16];
    std::uint16_t sL16b[16], sL16c[16], sT16b[16], sT16c[16];
    auto bindRecon = [](mdc::BlkMove& m, std::uint8_t l0[16], std::uint8_t l1[8], std::uint8_t l2[8],
                        std::uint8_t t0[16], std::uint8_t t1[8], std::uint8_t t2[8], std::uint16_t l16[16],
                        std::uint16_t l16b[16], std::uint16_t l16c[16], std::uint16_t t16[16],
                        std::uint16_t t16b[16], std::uint16_t t16c[16]) {
        m.neigh_left_recon[0] = l0; m.neigh_left_recon[1] = l1; m.neigh_left_recon[2] = l2;
        m.neigh_top_recon[0] = t0; m.neigh_top_recon[1] = t1; m.neigh_top_recon[2] = t2;
        m.neigh_left_recon_16bit[0] = l16; m.neigh_left_recon_16bit[1] = l16b; m.neigh_left_recon_16bit[2] = l16c;
        m.neigh_top_recon_16bit[0] = t16; m.neigh_top_recon_16bit[1] = t16b; m.neigh_top_recon_16bit[2] = t16c;
    };
    bindRecon(src, sL0, sL1, sL2, sT0, sT1, sT2, sL16, sL16b, sL16c, sT16, sT16b, sT16c);
    bindRecon(dst, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);
    mdc::NsqTree tree = makeSkipTree(entropy::BLOCK_16X16);
    tree.testedH0 = true;
    tree.testedHA0 = false;
    tree.testedV0 = false;

    // SQ -> false.
    CHECK(!mdc::updateRedundant(&ctx, tree, src, &dst, 0, 1, 1));
    // HB with nsi 0 and tested H0 -> redundant from h0.
    ctx.shape = pipeline::PART_HB;
    tree.testedH0 = true;
    CHECK(mdc::updateRedundant(&ctx, tree, src, &dst, 0, 1, 1));
    CHECK(dst.segment_id == 3);
    CHECK(dst.qindex == 42);
    CHECK(dst.cost == 6789);
    CHECK(dst.y_has_coeff == 0x0F0F);
    // The nsi != 0 arm: PART_HB at nsi 1 needs tested[PART_H][1].
    mdc::BlkMove dst2{};
    bindRecon(dst2, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);
    tree.testedH1 = false;
    CHECK(mdc::updateRedundant(&ctx, tree, src, &dst2, 1, 1, 1) == false);
    tree.testedH1 = true;
    mdc::BlkMove dst3{};
    bindRecon(dst3, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);
    CHECK(mdc::updateRedundant(&ctx, tree, src, &dst3, 1, 1, 1));
    // The VA arm: nsi 0 needs tested[PART_HA][0].
    ctx.shape = pipeline::PART_VA;
    tree.testedHA0 = true;
    mdc::BlkMove dst4{};
    bindRecon(dst4, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);
    CHECK(mdc::updateRedundant(&ctx, tree, src, &dst4, 0, 1, 1));
    // The redundant_blk off gate.
    ctx.redundant_blk = 0;
    mdc::BlkMove dst5{};
    bindRecon(dst5, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);
    CHECK(!mdc::updateRedundant(&ctx, tree, src, &dst5, 0, 1, 1));
    ctx.redundant_blk = 1;

    // The bypass copy: recon_tmp + coeff windows copied under
    // bypass + PD_PASS_1.
    ctx.shape = pipeline::PART_HB;
    ctx.bypass_encdec = 1;
    ctx.pd_pass = 1;
    mdc::BlkMove src2 = makeBlkMove();
    mdc::BlkMove dst6{};
    bindRecon(src2, sL0, sL1, sL2, sT0, sT1, sT2, sL16, sL16b, sL16c, sT16, sT16b, sT16c);
    bindRecon(dst6, dL0, dL1, dL2, dT0, dT1, dT2, dL16, dL16b, dL16c, dT16, dT16b, dT16c);

    mdc::PicBuf st{}, dt{};
    std::vector<std::uint8_t> sy(16 * 16, 0x11), su(8 * 8, 0x22), sv(8 * 8, 0x33);
    std::vector<std::uint8_t> dy(16 * 16, 0), du(8 * 8, 0), dv(8 * 8, 0);
    st.buf = sy.data(); st.stride = 16; st.u_buf = su.data(); st.u_stride = 8; st.v_buf = sv.data(); st.v_stride = 8;
    dt.buf = dy.data(); dt.stride = 16; dt.u_buf = du.data(); dt.u_stride = 8; dt.v_buf = dv.data(); dt.v_stride = 8;
    src2.reconTmp = st;
    dst6.reconTmp = dt;
    std::int32_t cy[16 * 16], cu[8 * 8], cv[8 * 8];
    std::int32_t dy_c[16 * 16], du_c[8 * 8], dv_c[8 * 8];
    for (int i = 0; i < 16 * 16; ++i) { cy[i] = i; dy_c[i] = -1; }
    for (int i = 0; i < 8 * 8; ++i) { cu[i] = 100 + i; du_c[i] = -1; cv[i] = 200 + i; dv_c[i] = -1; }
    src2.coeffY = cy; src2.coeffU = cu; src2.coeffV = cv;
    dst6.coeffY = dy_c; dst6.coeffU = du_c; dst6.coeffV = dv_c;
    mdc::updateRedundant(&ctx, tree, src2, &dst6, 0, 1, 1);
    for (int i = 0; i < 16 * 4; ++i) CHECK(dy[i] == 0x11);
    for (int i = 0; i < 8 * 4; ++i) {
        CHECK(du[i] == 0x22);
        CHECK(dv[i] == 0x33);
    }
    CHECK(dy_c[0] == 0);
    CHECK(dy_c[15] == 15);
    CHECK(du_c[0] == 100);
    CHECK(dv_c[7] == 207);
}

TEST_CASE("l6 mdc evalSubDepthSkipCond1 gates on the quad std-dev + coeff percent") {
    mdc::NsqSkipCtx c{};
    c.sq_size = 16;
    mdc::NsqTree tree = makeSkipTree(entropy::BLOCK_16X16);
    tree.n0.cnt_nz_coeff = 10;   // coeff_perc = 1000/256 = 3 (int div)
    mdc::SkipSubDepthCtrls ctrls{};
    ctrls.quad_deviation_th = 100;
    ctrls.coeff_perc = 5;

    // Equal quadrants: std_dev 0 < 100 and 3 < 5 -> skip.
    c.rec_dist_per_quadrant[0] = 1000;
    c.rec_dist_per_quadrant[1] = 1000;
    c.rec_dist_per_quadrant[2] = 1000;
    c.rec_dist_per_quadrant[3] = 1000;
    CHECK(mdc::evalSubDepthSkipCond1(c, tree, ctrls));

    // Spread quadrants: mean 1000, deviations 300/100 each -> variance =
    // (90000*2 + 10000*2)/4 = 50000 -> std ~223.6 > 100 -> no skip.
    c.rec_dist_per_quadrant[0] = 700;
    c.rec_dist_per_quadrant[1] = 900;
    c.rec_dist_per_quadrant[2] = 1100;
    c.rec_dist_per_quadrant[3] = 1300;
    CHECK(!mdc::evalSubDepthSkipCond1(c, tree, ctrls));

    // The coeff-percent gate: cnt 20 -> 2000/256 = 7 >= 5 -> no skip
    // (std-dev still 0).
    c.rec_dist_per_quadrant[0] = 1000;
    c.rec_dist_per_quadrant[1] = 1000;
    c.rec_dist_per_quadrant[2] = 1000;
    c.rec_dist_per_quadrant[3] = 1000;
    tree.n0.cnt_nz_coeff = 20;
    CHECK(!mdc::evalSubDepthSkipCond1(c, tree, ctrls));
}

TEST_CASE("l6 mdc fasterMdSettingsNsq folds the NSQ settings") {
    mdc::FlCtx ctx{};
    ctx.pd_pass = 1;
    mdc::NsqTree tree = makeSkipTree(entropy::BLOCK_32X32);
    tree.n0.mode = l16_rdo::NEARESTMV;
    mdc::NsqCtrls ctrls{};
    ctrls.sq_weight = 90;
    ctrls.nsq_split_cost_th = 70;
    ctrls.H_vs_V_split_rate_th = 50;
    ctrls.non_HV_split_rate_th = 50;
    ctrls.sub_depth_block_lvl = 1;
    std::uint8_t params_status = 0;
    std::uint8_t gm_injection = 1;

    // The sub-depth arm: the four folds + params_status.
    mdc::fasterMdSettingsNsq(&ctx, tree, ctrls, true /* is_child */, 1 /* gm enabled */,
                             1 /* inj_psq_glb */, &params_status, &gm_injection);
    CHECK(ctrls.sq_weight == 85);            // MIN(85, 90)
    CHECK(ctrls.nsq_split_cost_th == 60);    // MIN(60, 70)
    CHECK(ctrls.H_vs_V_split_rate_th == 60); // MAX(60, 50)
    CHECK(ctrls.non_HV_split_rate_th == 60);
    CHECK(params_status == 1);

    // The GM arm: the SQ mode not GLOBAL* -> the injection cleared.
    mdc::NsqTree tree2 = makeSkipTree(entropy::BLOCK_32X32);
    tree2.n0.mode = l16_rdo::NEARESTMV;
    tree2.testedN0 = true;
    params_status = 0;
    gm_injection = 1;
    mdc::fasterMdSettingsNsq(&ctx, tree2, ctrls, false, 1, 1, &params_status, &gm_injection);
    CHECK(params_status == 1);
    CHECK(gm_injection == 0);

    // The SQ GLOBALMV mode: the injection survives.
    mdc::NsqTree tree3 = makeSkipTree(entropy::BLOCK_32X32);
    tree3.n0.mode = l16_rdo::GLOBALMV;
    params_status = 0;
    gm_injection = 1;
    mdc::fasterMdSettingsNsq(&ctx, tree3, ctrls, false, 1, 1, &params_status, &gm_injection);
    CHECK(gm_injection == 1);
    CHECK(params_status == 0);

    // The child gate off: the folds do not run.
    mdc::NsqCtrls before = ctrls;
    mdc::fasterMdSettingsNsq(&ctx, tree, ctrls, false, 0, 0, &params_status, &gm_injection);
    CHECK(ctrls.sq_weight == before.sq_weight);
}
