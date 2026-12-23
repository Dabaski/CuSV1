// l16_rdo A4M-14..15 tests - the cand_bf pair ctors/dctors + assert_release.
// Independent oracles transcribe the reference arithmetic; every expectation
// cites the reference line it derives from.
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include "md_shells.h"

// The port's types at namespace scope.
using l16_rdo::CandBf;
using l16_rdo::CandPictureDesc;
using l16_rdo::CandPictureDescInitData;
using l16_rdo::modeDecisionCandBfCtor;
using l16_rdo::modeDecisionScratchCandBfCtor;
using l16_rdo::modeDecisionCandBfDctor;
using l16_rdo::modeDecisionScratchCandBfDctor;
using l16_rdo::assertRelease;

// ---------------------------------------------------------------------------
// A4M-14: svt_aom_mode_decision_cand_bf_ctor (mode_decision.c:665-686).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo modeDecisionCandBfCtor wires the borrowed children and the cost slots") {
    // mode_decision.c:665-686. The cand ctor takes five borrowed buffers and
    // three cost slots; it sets the no-op dctor, leaves cand NULL, wires the
    // five buffers (pred/residual/rec_coeff/quant/recon) and returns EB_ErrorNone.
    CandPictureDesc pred{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc recCoeff{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc quant{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc residual{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc recon{{0, 0, 0, 0, 0, 0, false, false}, true};
    std::uint64_t fastCost = 11, fullCost = 22, fullCostSsim = 33;

    CandBf buf{};
    const int err = modeDecisionCandBfCtor(&buf, &pred, &recCoeff, &quant, &residual, &recon,
                                           &fastCost, &fullCost, &fullCostSsim);

    CHECK(err == 0);                         // EB_ErrorNone
    CHECK(buf.dctor == &modeDecisionCandBfDctor);  // the no-op dctor
    CHECK(buf.cand == nullptr);              // NULL candidate pointer
    CHECK(buf.pred == &pred);
    CHECK(buf.residual == &residual);
    CHECK(buf.recCoeff == &recCoeff);
    CHECK(buf.quant == &quant);
    CHECK(buf.recon == &recon);
    CHECK(buf.fastCost == &fastCost);
    CHECK(buf.fullCost == &fullCost);
    CHECK(buf.fullCostSsim == &fullCostSsim);
}

// ---------------------------------------------------------------------------
// A4M-14: mode_decision_cand_bf_dctor (mode_decision.c:647-651).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo modeDecisionCandBfDctor is a no-op (the buffer owns nothing)") {
    // mode_decision.c:647-651: the body is (void)p; pred/rec_coeff/quant are
    // borrowed, residual/recon are shared. The children must survive a dctor
    // call (the cand ctor borrows; the scratch dctor is what deletes).
    CandPictureDesc pred{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc recCoeff{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc quant{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc residual{{0, 0, 0, 0, 0, 0, false, false}, true};
    CandPictureDesc recon{{0, 0, 0, 0, 0, 0, false, false}, true};
    std::uint64_t fastCost = 0, fullCost = 0, fullCostSsim = 0;

    CandBf buf{};
    modeDecisionCandBfCtor(&buf, &pred, &recCoeff, &quant, &residual, &recon,
                           &fastCost, &fullCost, &fullCostSsim);
    modeDecisionCandBfDctor(&buf);  // must not free the borrowed children
    CHECK(buf.pred == &pred);
    CHECK(buf.residual == &residual);
    CHECK(buf.recCoeff == &recCoeff);
    CHECK(buf.quant == &quant);
    CHECK(buf.recon == &recon);
}

// ---------------------------------------------------------------------------
// A4M-14: svt_aom_mode_decision_scratch_cand_bf_ctor (mode_decision.c:689-735).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo modeDecisionScratchCandBfCtor constructs the five children with the per-role init data") {
    // mode_decision.c:689-735. pred/recon: max_width/max_height = sb_size,
    // bit_depth = max_bitdepth, EB_YUV420, FULL_MASK, border 0, split_mode
    // false, is_16bit_pipeline = (max_bitdepth > 8). residual: bit_depth =
    // EB_SIXTEEN_BIT (16), is_16bit_pipeline = true. rec_coeff/quant: bit_depth
    // = EB_THIRTYTWO_BIT (32), is_16bit_pipeline = true.
    CandBf buf{};
    const int err = modeDecisionScratchCandBfCtor(&buf, /*sb_size=*/64, /*max_bitdepth=*/10);

    CHECK(err == 0);                          // EB_ErrorNone
    CHECK(buf.dctor == &modeDecisionScratchCandBfDctor);
    CHECK(buf.cand == nullptr);               // NULL candidate pointer

    CHECK(buf.pred != nullptr);
    CHECK(buf.pred->alive);
    CHECK(buf.pred->init.maxWidth == 64);
    CHECK(buf.pred->init.maxHeight == 64);
    CHECK(buf.pred->init.bitDepth == 10);
    CHECK(buf.pred->init.colorFormat == 1);   // EB_YUV420
    CHECK(buf.pred->init.bufferEnableMask == 7);  // PICTURE_BUFFER_DESC_FULL_MASK
    CHECK(buf.pred->init.border == 0);
    CHECK(buf.pred->init.splitMode == false);
    CHECK(buf.pred->init.is16bitPipeline == true);   // 10 > 8

    CHECK(buf.residual != nullptr);
    CHECK(buf.residual->alive);
    CHECK(buf.residual->init.maxWidth == 64);
    CHECK(buf.residual->init.maxHeight == 64);
    CHECK(buf.residual->init.bitDepth == 16);  // EB_SIXTEEN_BIT
    CHECK(buf.residual->init.colorFormat == 1);
    CHECK(buf.residual->init.bufferEnableMask == 7);
    CHECK(buf.residual->init.border == 0);
    CHECK(buf.residual->init.splitMode == false);
    CHECK(buf.residual->init.is16bitPipeline == true);

    CHECK(buf.recCoeff != nullptr);
    CHECK(buf.recCoeff->alive);
    CHECK(buf.recCoeff->init.bitDepth == 32);  // EB_THIRTYTWO_BIT
    CHECK(buf.recCoeff->init.is16bitPipeline == true);
    CHECK(buf.recCoeff->init.maxWidth == 64);
    CHECK(buf.recCoeff->init.maxHeight == 64);

    CHECK(buf.quant != nullptr);
    CHECK(buf.quant->alive);
    CHECK(buf.quant->init.bitDepth == 32);
    CHECK(buf.quant->init.is16bitPipeline == true);
    CHECK(buf.quant->init.maxWidth == 64);
    CHECK(buf.quant->init.maxHeight == 64);

    CHECK(buf.recon != nullptr);
    CHECK(buf.recon->alive);
    CHECK(buf.recon->init.bitDepth == 10);
    CHECK(buf.recon->init.is16bitPipeline == true);
    CHECK(buf.recon->init.maxWidth == 64);
    CHECK(buf.recon->init.maxHeight == 64);

    modeDecisionScratchCandBfDctor(&buf);   // the owned children are released
    CHECK(buf.pred == nullptr);
    CHECK(buf.residual == nullptr);
    CHECK(buf.recCoeff == nullptr);
    CHECK(buf.quant == nullptr);
    CHECK(buf.recon == nullptr);
}

TEST_CASE("l16_rdo modeDecisionScratchCandBfCtor folds the 8-bit is_16bit_pipeline to false") {
    // mode_decision.c:705: is_16bit_pipeline = max_bitdepth > EB_EIGHT_BIT.
    // At 8-bit the pred/recon children are 8-bit (is_16bit_pipeline == false).
    CandBf buf{};
    modeDecisionScratchCandBfCtor(&buf, /*sb_size=*/128, /*max_bitdepth=*/8);
    CHECK(buf.pred->init.is16bitPipeline == false);
    CHECK(buf.recon->init.is16bitPipeline == false);
    CHECK(buf.pred->init.bitDepth == 8);
    modeDecisionScratchCandBfDctor(&buf);
}

// ---------------------------------------------------------------------------
// A4M-15: assert_release (mode_decision.c:3005-3009).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo assertRelease logs on a failed statement only") {
    // mode_decision.c:3005-3009. The log wall is the injectable callback;
    // the statement predicate is the port's own.
    static int calls = 0;
    static const char* lastMsg = nullptr;
    auto logFn = [](const char* msg) {
        ++calls;
        lastMsg = msg;
    };
    calls = 0;
    lastMsg = nullptr;
    assertRelease(1, logFn);
    CHECK(calls == 0);
    assertRelease(0, logFn);
    CHECK(calls == 1);
    CHECK(lastMsg != nullptr);
    CHECK(std::strcmp(lastMsg, "ASSERT_ERRRR\n") == 0);
}

// ---------------------------------------------------------------------------
// A4M-16: intra_bc_search (mode_decision.c:3011-3161).
// ---------------------------------------------------------------------------
#include <vector>
#include "motion_search.h"
#include "hash_motion.h"
#include "amvp.h"
#include "motion.h"

namespace {

// The l5-test-style vf stub: deterministic, returns 100 (the l5 oracle shape).
std::uint32_t stubVf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                     std::uint32_t* sse) {
    (void)a; (void)aStride; (void)b; (void)bStride;
    if (sse) *sse = 0;
    return 100;
}

// The log wall stub (the port's plain function pointer; the counter is static).
static int g_logCalls = 0;
static void logStub(const char* msg) { (void)msg; ++g_logCalls; }

// The 8x8 SAD pair the diamond search would use (not exercised on the hash path).
std::uint32_t landedSad8x8(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride) {
    return motion::sad8x8(a, (std::uint32_t)aStride, b, (std::uint32_t)bStride);
}
void landedSad8x8x4(const std::uint8_t* a, int aStride, const std::uint8_t* const bArray[], int bStride,
                    std::uint32_t* sadArray) {
    motion::sad8x8x4d(a, (std::uint32_t)aStride, bArray, (std::uint32_t)bStride, sadArray);
}

// The l5-test-style cost tables (joint + comp rows addressed at [MV_LOW]).
struct TestCostTables {
    int joint[4];
    std::vector<int> comp0;
    std::vector<int> comp1;
    TestCostTables() : joint{7, 11, 13, 17}, comp0(2 * 16384 + 1), comp1(2 * 16384 + 1) {
        for (int i = 0; i < 2 * 16384 + 1; ++i) {
            const int v = i - 16384;
            comp0[i] = ((13 * v + 5) % 1009 + 1009) % 1009;
            comp1[i] = ((29 * v + 71) % 1013 + 1013) % 1013;
        }
    }
    const int* row0() const { return comp0.data() + 16384; }
    const int* row1() const { return comp1.data() + 16384; }
};

}  // namespace

TEST_CASE("l16_rdo intraBcSearch: ABOVE path, hash-produced candidate appends") {
    // mode_decision.c:3011-3161. The 8x8 block sits at (mi 64, mi 64) in a
    // 128x128 mi tile; the ABOVE case produces the only candidate.
    std::vector<std::uint8_t> src(4096, 0);
    for (int i = 0; i < 4096; ++i) src[i] = (std::uint8_t)(i * 3 + 7);

    motion::amvp::MacroBlockD xd{};
    xd.tile.mi_row_start = 0;
    xd.tile.mi_row_end = 128;
    xd.tile.mi_col_start = 0;
    xd.tile.mi_col_end = 128;
    xd.mb_to_top_edge = -64 * 32;
    xd.mb_to_left_edge = -64 * 32;
    xd.ref_mv_count[0] = 1;

    motion::amvp::CandidateMv refMvStack[motion::amvp::kModeCtxRefFrames][motion::amvp::kMaxRefMvStackSize]{};
    refMvStack[0][0].this_mv.x = 64;
    refMvStack[0][0].this_mv.y = 32;

    // The hash table: two candidates in the same bucket. The in-limits one
    // (256, 224) produces the candidate; the out-of-limits one (256, 300) is
    // skipped by the is_mv_in gate.
    motion::HashTable table;
    motion::hashTableCreate(&table);
    std::uint32_t h1 = 0, h2 = 0;
    motion::getBlockHashValue(src.data() + 64 * 4 * 8 + 64 * 4, 8, 8, &h1, &h2);
    motion::BlockHash bhA{(std::int16_t)256, (std::int16_t)224, h2};
    motion::BlockHash bhB{(std::int16_t)256, (std::int16_t)300, h2};
    motion::hashTableAddToTable(&table, h1, bhA, 8);
    motion::hashTableAddToTable(&table, h1, bhB, 8);

    l16_rdo::Yv12Lite curBuf{src.data(), nullptr, nullptr, 8, 8, 8, 8};
    TestCostTables t;
    const int* const comp[2] = {t.row0(), t.row1()};

    motion::SearchSiteConfig ssCfg;
    motion::init3smotionCompensation(&ssCfg, 8);

    l16_rdo::IntraBcSearchCtx c{};
    c.hbdMd = 0;
    c.fullLambdaMd[0] = 100;
    c.fullLambdaMd[1] = 100;
    c.approxInterRate = 0;
    c.nmvVecCost = t.joint;
    c.mvCostStack = comp;
    c.bsize = l16_rdo::BLOCK_8X8;
    for (int i = 0; i < motion::amvp::kModeCtxRefFrames; ++i) { for (int j = 0; j < motion::amvp::kMaxRefMvStackSize; ++j) { c.refMvStack[i][j] = refMvStack[i][j]; } }
    c.curBuf = &curBuf;
    c.miRows = 128;
    c.miCols = 128;
    c.searchDir = 1;   // ABOVE only
    c.exhaustiveMeshThresh = 0;
    c.meshSearchMvDiffThreshold = 0;
    c.meshPatterns = nullptr;
    c.maxBlockSizeHash = 8;
    c.hashTable = &table;
    c.baseQIdx = 0;
    c.sadPerBit = 100;
    c.sbSizeLog2 = 4;
    c.sbMiSize = 16;
    c.xd = &xd;
    c.ssCfg = &ssCfg;
    c.sdf = &landedSad8x8;
    c.sdx4df = &landedSad8x8x4;
    c.vf = &stubVf;
    c.logFn = &logStub;

    g_logCalls = 0;

    motion::Mv dv_cand[4];
    std::uint8_t num_dv_cand = 0;
    l16_rdo::intraBcSearch(c, dv_cand, &num_dv_cand);

    CHECK(num_dv_cand == 1);
    CHECK(dv_cand[0].x == 0);
    CHECK(dv_cand[0].y == -256);
    CHECK(c.refMvStack[0][0].this_mv.x == 64);
    CHECK(c.refMvStack[0][0].this_mv.y == 32);
    CHECK(g_logCalls == 0);

    motion::hashTableDestroy(&table);
}

TEST_CASE("l16_rdo intraBcSearch: the continue gate skips and the ref-DV write lands") {
    // mode_decision.c:3011-3161. The stack's this_mv is 0, so the ref-DV
    // derivation fires; the ABOVE case's limits are inverted (row_max < row_min)
    // and the search skips with no candidates.
    std::vector<std::uint8_t> src(1024, 0);
    for (int i = 0; i < 1024; ++i) src[i] = (std::uint8_t)(i * 5 + 3);

    motion::amvp::MacroBlockD xd{};
    xd.tile.mi_row_start = 0;
    xd.tile.mi_row_end = 32;
    xd.tile.mi_col_start = 0;
    xd.tile.mi_col_end = 32;
    xd.mb_to_top_edge = -1 * 32;
    xd.mb_to_left_edge = -1 * 32;
    xd.ref_mv_count[0] = 1;

    motion::amvp::CandidateMv refMvStack[motion::amvp::kModeCtxRefFrames][motion::amvp::kMaxRefMvStackSize]{};
    refMvStack[0][0].this_mv.x = 0;
    refMvStack[0][0].this_mv.y = 0;

    l16_rdo::Yv12Lite curBuf{src.data(), nullptr, nullptr, 8, 8, 8, 8};
    TestCostTables t;
    const int* const comp[2] = {t.row0(), t.row1()};

    motion::SearchSiteConfig ssCfg;
    motion::init3smotionCompensation(&ssCfg, 8);

    l16_rdo::IntraBcSearchCtx c{};
    c.hbdMd = 0;
    c.fullLambdaMd[0] = 100;
    c.fullLambdaMd[1] = 100;
    c.approxInterRate = 0;
    c.nmvVecCost = t.joint;
    c.mvCostStack = comp;
    c.bsize = l16_rdo::BLOCK_8X8;
    for (int i = 0; i < motion::amvp::kModeCtxRefFrames; ++i) { for (int j = 0; j < motion::amvp::kMaxRefMvStackSize; ++j) { c.refMvStack[i][j] = refMvStack[i][j]; } }
    c.curBuf = &curBuf;
    c.miRows = 32;
    c.miCols = 32;
    c.searchDir = 1;   // ABOVE only
    c.exhaustiveMeshThresh = 0;
    c.meshSearchMvDiffThreshold = 0;
    c.meshPatterns = nullptr;
    c.maxBlockSizeHash = 8;
    c.hashTable = nullptr;   // the search never reaches the hash table
    c.baseQIdx = 0;
    c.sadPerBit = 100;
    c.sbSizeLog2 = 4;
    c.sbMiSize = 16;
    c.xd = &xd;
    c.ssCfg = &ssCfg;
    c.sdf = &landedSad8x8;
    c.sdx4df = &landedSad8x8x4;
    c.vf = &stubVf;
    c.logFn = nullptr;

    motion::Mv dv_cand[4];
    std::uint8_t num_dv_cand = 0;
    l16_rdo::intraBcSearch(c, dv_cand, &num_dv_cand);

    // The continue gate fired: no candidates appended.
    CHECK(num_dv_cand == 0);
    // The ref-DV write landed on the stack (the find_ref_dv derivation).
    CHECK(c.refMvStack[0][0].this_mv.x == -2560);
    CHECK(c.refMvStack[0][0].this_mv.y == 0);
}

// ---------------------------------------------------------------------------
// A4M-17: svt_aom_product_full_mode_decision_light_pd1
// (mode_decision.c:3752-3870).
// ---------------------------------------------------------------------------

TEST_CASE("l16_rdo productFullModeDecisionLightPd1: INTER NEWMV single-ref commit") {
    // mode_decision.c:3752-3870. The INTER branch: the blk signals commit, the
    // drl contexts write over the ref_mv_stack.
    l16_rdo::InterBlockMi candMi{};
    candMi.mode = l16_rdo::NEWMV;
    candMi.refFrame[0] = l16_rdo::LAST_FRAME_MV;
    candMi.refFrame[1] = l16_rdo::NONE_FRAME_MV;
    candMi.compGroupIdx = 0;
    candMi.compoundIdx = 1;

    l16_rdo::LightPd1Cand cand{};
    cand.blockMi = candMi;
    cand.txDepth = 0;
    cand.predMv[0].x = 64; cand.predMv[0].y = 32;
    cand.predMv[1].x = 0;  cand.predMv[1].y = 0;
    cand.drlIndex = 2;
    cand.skipModeAllowed = false;
    cand.transformType = 0;
    cand.transformTypeUv = 0;

    l16_rdo::LightPd1CandBf candBf{};
    candBf.cand = &cand;
    candBf.totalRate = 1234;
    candBf.blockHasCoeff = 1;
    candBf.cntNzCoeff = 7;
    candBf.yHasCoeff = 0x1001;
    candBf.uHasCoeff = 1;
    candBf.vHasCoeff = 2;
    candBf.quantDcY = 3; candBf.quantDcU = 4; candBf.quantDcV = 5;
    candBf.eobY = 0x1000; candBf.eobU = 0; candBf.eobV = 0;

    l16_rdo::CandidateMv stack[29][8]{};
    stack[1][0].weight = 100;
    stack[1][1].weight = 800;
    stack[1][2].weight = 800;
    const l16_rdo::CandidateMv* refMvStack[29] = {};
    refMvStack[1] = stack[1];
    std::int16_t interModeCtx[29] = {};
    interModeCtx[1] = 77;
    std::uint8_t refMvCount[29] = {};
    refMvCount[1] = 3;

    l16_rdo::LightPd1Ctx ctx{};
    ctx.bypassEncdec = 0;
    ctx.bsize = l16_rdo::BLOCK_8X8;
    ctx.interModeCtx = interModeCtx;
    ctx.refMvStack = refMvStack;
    ctx.refMvCount = refMvCount;
    ctx.interpolationFilter = 0;
    ctx.codedAreaSb = 0;
    ctx.codedAreaSbUv = 0;
    ctx.quantizedCoeffY = nullptr;
    ctx.quantizedCoeffU = nullptr;
    ctx.quantizedCoeffV = nullptr;

    l16_rdo::LightPd1Blk out{};
    l16_rdo::productFullModeDecisionLightPd1(&ctx, &candBf, &out);

    CHECK(out.totalRate == 1234);
    CHECK(out.drlIndex == 2);
    CHECK(out.predmv[0] == (64 | (32 << 16)));
    CHECK(out.interModeCtx == 77);
    CHECK(out.drlCtx[0] == 0);
    CHECK(out.drlCtx[1] == 0);
    CHECK(out.blockHasCoeff == 1);
    CHECK(out.cntNzCoeff == 7);
    CHECK(out.yHasCoeff == 0x1001);
    CHECK(out.uHasCoeff == 1);
    CHECK(out.vHasCoeff == 2);
    CHECK(out.txType == 0);
    CHECK(out.txTypeUv == 0);
    CHECK(out.quantDcY == 3);
    CHECK(out.quantDcU == 4);
    CHECK(out.quantDcV == 5);
    CHECK(out.paletteSize[0] == 0);
    CHECK(out.paletteSize[1] == 0);
    CHECK(out.blockMi.skip == 0);
    CHECK(out.blockMi.skipMode == 0);
}

TEST_CASE("l16_rdo productFullModeDecisionLightPd1: INTRA branch clears skip_mode_allowed") {
    // mode_decision.c:3813-3814: the INTRA branch writes cand->skip_mode_allowed
    // = false.
    l16_rdo::InterBlockMi candMi{};
    candMi.mode = l16_rdo::DC_PRED;

    l16_rdo::LightPd1Cand cand{};
    cand.blockMi = candMi;
    cand.txDepth = 0;
    cand.skipModeAllowed = true;
    cand.transformType = 0;
    cand.transformTypeUv = 0;

    l16_rdo::LightPd1CandBf candBf{};
    candBf.cand = &cand;
    candBf.totalRate = 0;
    candBf.blockHasCoeff = 1;
    candBf.cntNzCoeff = 0;
    candBf.yHasCoeff = 0x100;
    candBf.uHasCoeff = 1;
    candBf.vHasCoeff = 1;

    l16_rdo::LightPd1Ctx ctx{};
    ctx.bypassEncdec = 0;
    ctx.bsize = l16_rdo::BLOCK_8X8;
    ctx.interModeCtx = nullptr;
    ctx.refMvStack = nullptr;
    ctx.refMvCount = nullptr;
    ctx.interpolationFilter = 0;

    l16_rdo::LightPd1Blk out{};
    l16_rdo::productFullModeDecisionLightPd1(&ctx, &candBf, &out);

    CHECK(cand.skipModeAllowed == false);
    CHECK(out.blockHasCoeff == 1);
    CHECK(out.yHasCoeff == 0x100);
    CHECK(out.blockMi.skip == 0);
    CHECK(out.blockMi.skipMode == 0);
}

TEST_CASE("l16_rdo productFullModeDecisionLightPd1: the skip_mode branch zeroes the coeff flags") {
    // mode_decision.c:3843-3852: skip_mode fires when skip_mode_allowed and the
    // block has no coeffs; the has_coeff flags zero. The INTER branch is the
    // only path that keeps skip_mode_allowed (the INTRA branch clears it).
    l16_rdo::InterBlockMi candMi{};
    candMi.mode = l16_rdo::NEWMV;
    candMi.refFrame[0] = l16_rdo::LAST_FRAME_MV;
    candMi.refFrame[1] = l16_rdo::NONE_FRAME_MV;

    l16_rdo::LightPd1Cand cand{};
    cand.blockMi = candMi;
    cand.txDepth = 0;
    cand.skipModeAllowed = true;
    cand.transformType = 0;
    cand.transformTypeUv = 0;

    l16_rdo::LightPd1CandBf candBf{};
    candBf.cand = &cand;
    candBf.totalRate = 0;
    candBf.blockHasCoeff = 0;
    candBf.cntNzCoeff = 0;
    candBf.yHasCoeff = 0x1234;
    candBf.uHasCoeff = 1;
    candBf.vHasCoeff = 1;

    l16_rdo::CandidateMv stack[8]{};
    const l16_rdo::CandidateMv* refMvStack[29] = {};
    refMvStack[1] = stack;
    std::int16_t interModeCtx[29] = {};
    std::uint8_t refMvCount[29] = {};
    refMvCount[1] = 1;

    l16_rdo::LightPd1Ctx ctx{};
    ctx.bypassEncdec = 0;
    ctx.bsize = l16_rdo::BLOCK_8X8;
    ctx.interModeCtx = interModeCtx;
    ctx.refMvStack = refMvStack;
    ctx.refMvCount = refMvCount;
    ctx.interpolationFilter = 0;

    l16_rdo::LightPd1Blk out{};
    l16_rdo::productFullModeDecisionLightPd1(&ctx, &candBf, &out);

    CHECK(out.blockMi.skipMode == 1);
    CHECK(out.blockHasCoeff == 0);
    CHECK(candBf.yHasCoeff == 0);
    CHECK(candBf.uHasCoeff == 0);
    CHECK(candBf.vHasCoeff == 0);
    CHECK(out.blockMi.skip == 1);
    CHECK(out.yHasCoeff == 0);
}

TEST_CASE("l16_rdo productFullModeDecisionLightPd1: bypass_encdec copies the quantized coeff planes") {
    // mode_decision.c:3858-3884: the bypass-encdec arm - the eob writes and the
    // quantized-coeff memcpy over the coded area.
    l16_rdo::InterBlockMi candMi{};
    candMi.mode = l16_rdo::NEWMV;
    candMi.refFrame[0] = l16_rdo::LAST_FRAME_MV;
    candMi.refFrame[1] = l16_rdo::NONE_FRAME_MV;

    l16_rdo::LightPd1Cand cand{};
    cand.blockMi = candMi;
    cand.txDepth = 0;
    cand.skipModeAllowed = false;
    cand.transformType = 0;
    cand.transformTypeUv = 0;

    std::int32_t quantY[64], quantU[16], quantV[16];
    std::int32_t tgtY[64], tgtU[16], tgtV[16];
    for (int i = 0; i < 64; ++i) quantY[i] = 1000 + i;
    for (int i = 0; i < 16; ++i) quantU[i] = 2000 + i;
    for (int i = 0; i < 16; ++i) quantV[i] = 3000 + i;
    for (int i = 0; i < 64; ++i) tgtY[i] = -1;
    for (int i = 0; i < 16; ++i) tgtU[i] = -1;
    for (int i = 0; i < 16; ++i) tgtV[i] = -1;

    l16_rdo::LightPd1CandBf candBf{};
    candBf.cand = &cand;
    candBf.totalRate = 0;
    candBf.blockHasCoeff = 1;
    candBf.cntNzCoeff = 0;
    candBf.yHasCoeff = 1;
    candBf.uHasCoeff = 1;
    candBf.vHasCoeff = 1;
    candBf.quantDcY = 0; candBf.quantDcU = 0; candBf.quantDcV = 0;
    candBf.eobY = 0x1000; candBf.eobU = 0x2000; candBf.eobV = 0x3000;
    candBf.quantYBuffer = quantY;
    candBf.quantUBuffer = quantU;
    candBf.quantVBuffer = quantV;

    l16_rdo::CandidateMv stack[8]{};
    const l16_rdo::CandidateMv* refMvStack[29] = {};
    refMvStack[1] = stack;
    std::int16_t interModeCtx[29] = {};
    std::uint8_t refMvCount[29] = {};
    refMvCount[1] = 1;

    l16_rdo::LightPd1Ctx ctx{};
    ctx.bypassEncdec = 1;
    ctx.bsize = l16_rdo::BLOCK_8X8;
    ctx.interModeCtx = interModeCtx;
    ctx.refMvStack = refMvStack;
    ctx.refMvCount = refMvCount;
    ctx.interpolationFilter = 0;
    ctx.codedAreaSb = 0;
    ctx.codedAreaSbUv = 0;
    ctx.quantizedCoeffY = tgtY;
    ctx.quantizedCoeffU = tgtU;
    ctx.quantizedCoeffV = tgtV;

    l16_rdo::LightPd1Blk out{};
    l16_rdo::productFullModeDecisionLightPd1(&ctx, &candBf, &out);

    CHECK(out.eobY == 0x1000);
    CHECK(out.eobU == 0x2000);
    CHECK(out.eobV == 0x3000);
    CHECK(ctx.codedAreaSb == 64);       // 8x8
    CHECK(ctx.codedAreaSbUv == 16);     // 4x4
    for (int i = 0; i < 64; ++i) CHECK(tgtY[i] == 1000 + i);
    for (int i = 0; i < 16; ++i) CHECK(tgtU[i] == 2000 + i);
    for (int i = 0; i < 16; ++i) CHECK(tgtV[i] == 3000 + i);
}
