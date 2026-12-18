// P3-1: compiled-SVT replay for the rd_cost.c full-RD cost surface.
//
// Oracle: tools/golden_gen/expected_p3rd.txt (golden_p3rd, built from
// svt_p3rd_gen.c = verbatim rd_cost.c extracts; see extract_p3rd.ps1 and
// p3rd_shims.h). This test reconstructs the same fixtures and compares the
// port's l16_rdo::txSizeBits / getTxSizeBits / fullCost / fullCostPd0
// outputs field by field, plus enumerated range pins for the reference TX
// domain that the pre-P3-1 port got wrong (TXFM_PARTITION_CONTEXTS 15 -> 21,
// MAX_TX_CATS 3 -> 4, tx_size_to_depth cat 3 reachable at BLOCK_64X64).
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "rd_cost.h"
#include "rate_est.h"

namespace {

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

// The rate-table fixture formula, identical to main_p3rd.c's
// init_rate_tables(). The tables are inputs to the cost composition (the rate
// tables themselves are G2's pinned surface).
void initRateTables(l16_rdo::MdRateEstimationContext* me) {
    using namespace l16_rdo;
    std::memset(me, 0, sizeof(*me));
    for (int c = 0; c < SKIP_CONTEXTS; ++c) {
        me->skipFacBits[c][0] = 100 + c * 17;
        me->skipFacBits[c][1] = 130 + c * 19;
        me->skipModeFacBits[c][0] = 150 + c * 23;
        me->skipModeFacBits[c][1] = 180 + c * 29;
    }
    for (int ctx = 0; ctx < PARTITION_CONTEXTS; ++ctx)
        for (int p = 0; p < EXT_PARTITION_TYPES; ++p)
            me->partitionFacBits[ctx][p] = 200 + ctx * 31 + p * 7;
    for (int cat = 0; cat < MAX_TX_CATS; ++cat)
        for (int c = 0; c < TX_SIZE_CONTEXTS; ++c)
            for (int d = 0; d <= MAX_TX_DEPTH; ++d)
                me->txSizeFacBits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
    for (int ctx = 0; ctx < TXFM_PARTITION_CONTEXTS; ++ctx) {
        me->txfmPartitionFacBits[ctx][0] = 400 + ctx * 11;
        me->txfmPartitionFacBits[ctx][1] = 450 + ctx * 13;
    }
}

constexpr int kIntraRef = 0;
constexpr int kLastRef = 1;
constexpr int kBwdRef = 5;
constexpr int kTxModeLargest = 0;
constexpr int kTxModeSelect = 1;

// fc_txsz: 0 case,1 bsize,2 txMode,3 txSize,4 txDepth,5 skip,6 isInter,
// 7 upAvail,8 leftAvail,9 aboveInter,10 leftInter,11 aboveIn,12 leftIn,
// 13 mbR,14 mbB,15 bits,16..31 aboveOut,32..47 leftOut.
void replayTxSz(const Rows& rows, l16_rdo::MdRateEstimationContext* me) {
    using namespace l16_rdo;
    const auto& v = rows.byTag.at("fc_txsz");
    REQUIRE(v.size() == 20);
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 48);
        REQUIRE(r[0] == (long long)ci);
        TxSizeBitsInput in{};
        in.bsize = (std::int32_t)r[1];
        in.txMode = (std::int32_t)r[2];
        in.txSize = (std::int32_t)r[3];
        in.txDepth = (std::int32_t)r[4];
        in.skip = (std::uint8_t)r[5];
        in.refFrame0 = r[6] ? kLastRef : kIntraRef;
        in.useIntrabc = 0;
        in.upAvailable = (std::int32_t)r[7];
        in.leftAvailable = (std::int32_t)r[8];
        in.aboveBsize = (std::int32_t)r[1];
        in.leftBsize = (std::int32_t)r[1];
        in.aboveInter = (std::int32_t)r[9];
        in.leftInter = (std::int32_t)r[10];
        in.mbToRightEdge = (std::int32_t)r[13];
        in.mbToBottomEdge = (std::int32_t)r[14];
        std::uint8_t above[16], left[16];
        for (int i = 0; i < 16; ++i) {
            above[i] = (std::uint8_t)r[11];
            left[i] = (std::uint8_t)r[12];
        }
        in.aboveTxfmCtx = above;
        in.leftTxfmCtx = left;
        const std::uint64_t got = txSizeBits(in, me, nullptr, 0);
        INFO("fc_txsz case " << ci);
        CHECK(got == (std::uint64_t)r[15]);
        for (int i = 0; i < 16; ++i) {
            INFO("fc_txsz case " << ci << " i " << i);
            CHECK((long long)above[i] == r[16 + i]);
            CHECK((long long)left[i] == r[32 + i]);
        }
    }
}

// fc_txsz_wrap: 0 case,1 bsize,2 txMode,3 txDepth,4 isInter,5 upAvail,
// 6 leftAvail,7 aboveInter,8 leftInter,9 blkOrgX,10 blkOrgY,11 blockHasCoeff,
// 12 bits,13..28 aboveOut,29..44 leftOut.
void replayTxSzWrap(const Rows& rows, l16_rdo::MdRateEstimationContext* me) {
    using namespace l16_rdo;
    const auto& v = rows.byTag.at("fc_txsz_wrap");
    REQUIRE(v.size() == 12);
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 45);
        REQUIRE(r[0] == (long long)ci);
        std::uint8_t topArr[64], leftArr[64];
        for (int i = 0; i < 64; ++i) {
            topArr[i] = (std::uint8_t)((i * 5 + (int)ci * 7 + 2) & 0x3F);
            leftArr[i] = (std::uint8_t)((i * 3 + (int)ci * 11 + 4) & 0x3F);
        }
        std::uint8_t aboveCtx[32], leftCtx[32];
        for (int i = 0; i < 32; ++i) {
            aboveCtx[i] = 0xAA;
            leftCtx[i] = 0xAA;
        }
        FullCostCtx ctx{};
        ctx.me = me;
        ctx.txMode = (std::int32_t)r[2];
        ctx.bsize = (std::int32_t)r[1];
        ctx.bwidth = (std::int32_t)blockSizeWide[ctx.bsize];
        ctx.bheight = (std::int32_t)blockSizeHigh[ctx.bsize];
        ctx.blkOrgX = (std::int32_t)r[9];
        ctx.blkOrgY = (std::int32_t)r[10];
        ctx.upAvailable = (std::int32_t)r[5];
        ctx.leftAvailable = (std::int32_t)r[6];
        ctx.aboveBsize = ctx.bsize;
        ctx.leftBsize = ctx.bsize;
        ctx.aboveInter = (std::int32_t)r[7];
        ctx.leftInter = (std::int32_t)r[8];
        ctx.mbToRightEdge = 0;
        ctx.mbToBottomEdge = 0;
        ctx.txfmAbovePtr = topArr + (ctx.blkOrgX >> 2);
        ctx.txfmLeftPtr = leftArr + (ctx.blkOrgY >> 2);
        ctx.aboveTxfmCtx = aboveCtx;
        ctx.leftTxfmCtx = leftCtx;
        FullCostCand cand{};
        cand.refFrame[0] = r[4] ? kLastRef : kIntraRef;
        cand.refFrame[1] = -1;
        cand.useIntrabc = 0;
        cand.txDepth = (std::int32_t)r[3];
        const std::uint64_t got = getTxSizeBits(ctx, cand, (std::uint8_t)r[3], r[11] != 0);
        CHECK(got == (std::uint64_t)r[12]);
        for (int i = 0; i < 16; ++i) {
            CHECK((long long)aboveCtx[i] == r[13 + i]);
            CHECK((long long)leftCtx[i] == r[29 + i]);
        }
    }
}

// fc_full: 81 columns; see main_p3rd.c header for the layout
// (0..32 inputs, 33..48 outputs, 49..64 aboveOut, 65..80 leftOut).
void replayFull(const Rows& rows, l16_rdo::MdRateEstimationContext* me) {
    using namespace l16_rdo;
    const auto& v = rows.byTag.at("fc_full");
    REQUIRE(v.size() == 21);
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 81);
        REQUIRE(r[0] == (long long)ci);
        std::uint8_t topArr[64], leftArr[64];
        for (int i = 0; i < 64; ++i) {
            topArr[i] = (std::uint8_t)((i * 5 + (int)ci * 7 + 2) & 0x3F);
            leftArr[i] = (std::uint8_t)((i * 3 + (int)ci * 11 + 4) & 0x3F);
        }
        std::uint8_t aboveCtx[32], leftCtx[32];
        for (int i = 0; i < 32; ++i) {
            aboveCtx[i] = 0xAA;
            leftCtx[i] = 0xAA;
        }
        const bool isInter = r[9] != 0;
        const bool isCompound = r[10] != 0;
        FullCostCtx ctx{};
        ctx.me = me;
        ctx.txMode = (std::int32_t)r[3];
        ctx.skipCoeffCtx = (std::int32_t)r[5];
        ctx.skipModeCtx = (std::int32_t)r[6];
        ctx.tuneSsimLevel = (std::int32_t)r[7];
        ctx.shutFastRate = (std::uint8_t)r[4];
        ctx.blkSkipDecision = (std::uint8_t)r[8];
        ctx.bsize = (std::int32_t)r[2];
        ctx.bwidth = (std::int32_t)blockSizeWide[ctx.bsize];
        ctx.bheight = (std::int32_t)blockSizeHigh[ctx.bsize];
        ctx.blkOrgX = (std::int32_t)r[31];
        ctx.blkOrgY = (std::int32_t)r[32];
        ctx.upAvailable = 1;
        ctx.leftAvailable = 1;
        ctx.aboveBsize = ctx.bsize;
        ctx.leftBsize = ctx.bsize;
        ctx.aboveInter = isInter ? 1 : 0;
        ctx.leftInter = isInter ? 1 : 0;
        ctx.mbToRightEdge = 0;
        ctx.mbToBottomEdge = 0;
        ctx.txfmAbovePtr = topArr + (ctx.blkOrgX >> 2);
        ctx.txfmLeftPtr = leftArr + (ctx.blkOrgY >> 2);
        ctx.aboveTxfmCtx = aboveCtx;
        ctx.leftTxfmCtx = leftCtx;

        FullCostCand cand{};
        cand.mode = isInter ? (isCompound ? (std::int32_t)NEAREST_NEARESTMV : (std::int32_t)NEWMV)
                            : (std::int32_t)DC_PRED;
        cand.txDepth = (std::int32_t)r[13];
        cand.refFrame[0] = isInter ? kLastRef : kIntraRef;
        cand.refFrame[1] = isCompound ? kBwdRef : -1;
        cand.useIntrabc = 0;
        cand.skipMode = 0;
        cand.skipModeAllowed = (std::uint8_t)r[12];
        cand.transformType[0] = 1;  // ADST_DCT (seed)
        cand.transformType[1] = 2;  // DCT_ADST
        cand.transformType[2] = 3;
        cand.transformType[3] = 9;
        cand.transformTypeUv = 1;
        cand.fastLumaRate = (std::uint64_t)r[14];
        cand.fastChromaRate = (std::uint64_t)r[15];
        const bool hasCoeff = r[11] != 0;
        cand.blockHasCoeff = (std::uint8_t)(hasCoeff ? 1 : 0);
        cand.yHasCoeff = (std::uint16_t)(hasCoeff ? 0x0005 : 0);
        cand.uHasCoeff = (std::uint8_t)(hasCoeff ? 1 : 0);
        cand.vHasCoeff = (std::uint8_t)(hasCoeff ? 1 : 0);
        cand.cntNzCoeff = (std::uint16_t)(hasCoeff ? 42 : 0);
        cand.quantDcY[0] = (std::uint8_t)(hasCoeff ? 7 : 0);
        cand.quantDcU[0] = (std::uint8_t)(hasCoeff ? 3 : 0);
        cand.quantDcV[0] = (std::uint8_t)(hasCoeff ? 2 : 0);
        cand.eobY[0] = (std::uint16_t)(hasCoeff ? 9 : 0);
        cand.eobU[0] = (std::uint16_t)(hasCoeff ? 4 : 0);
        cand.eobV[0] = (std::uint16_t)(hasCoeff ? 3 : 0);

        std::uint64_t yDist[2][2] = {{(std::uint64_t)r[19], (std::uint64_t)r[20]},
                                     {(std::uint64_t)r[25], (std::uint64_t)r[26]}};
        std::uint64_t cbDist[2][2] = {{(std::uint64_t)r[21], (std::uint64_t)r[22]},
                                      {(std::uint64_t)r[27], (std::uint64_t)r[28]}};
        std::uint64_t crDist[2][2] = {{(std::uint64_t)r[23], (std::uint64_t)r[24]},
                                      {(std::uint64_t)r[29], (std::uint64_t)r[30]}};
        FullCostOut out{};
        out.fullCostSsim = 0;  // main_p3rd resets g_fullCostSsim = 0 before the call
        fullCost(ctx, &cand, (std::uint64_t)r[1], yDist, cbDist, crDist, (std::uint64_t)r[16],
                 (std::uint64_t)r[17], (std::uint64_t)r[18], &out);
        CHECK((long long)out.fullCost == r[33]);
        CHECK((long long)out.totalRate == r[34]);
        CHECK((long long)out.fullDist == r[35]);
        CHECK((long long)cand.blockHasCoeff == r[36]);
        CHECK((long long)cand.yHasCoeff == r[37]);
        CHECK((long long)cand.uHasCoeff == r[38]);
        CHECK((long long)cand.vHasCoeff == r[39]);
        CHECK((long long)cand.cntNzCoeff == r[40]);
        CHECK((long long)cand.txDepth == r[41]);
        CHECK((long long)cand.transformType[0] == r[42]);
        CHECK((long long)cand.transformType[1] == r[43]);
        CHECK((long long)cand.transformTypeUv == r[44]);
        CHECK((long long)cand.quantDcY[0] == r[45]);
        CHECK((long long)cand.eobY[0] == r[46]);
        CHECK((long long)cand.skipMode == r[47]);
        CHECK((long long)out.fullCostSsim == r[48]);
        for (int i = 0; i < 16; ++i) {
            CHECK((long long)aboveCtx[i] == r[49 + i]);
            CHECK((long long)leftCtx[i] == r[65 + i]);
        }
    }
}

// fc_full_pd0: 0 case,1 lambda,2 yCoeffBits,3 yDist,4 fullCost.
void replayFullPd0(const Rows& rows, l16_rdo::MdRateEstimationContext* me) {
    using namespace l16_rdo;
    const auto& v = rows.byTag.at("fc_full_pd0");
    REQUIRE(v.size() == 6);
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 5);
        REQUIRE(r[0] == (long long)ci);
        FullCostCtx ctx{};
        ctx.me = me;
        ctx.txMode = kTxModeLargest;
        const std::uint64_t got = fullCostPd0(ctx, (std::uint64_t)r[3], (std::uint64_t)r[1],
                                              (std::uint64_t)r[2]);
        CHECK((long long)got == r[4]);
    }
}

}  // namespace

TEST_CASE("P3-1 expected_p3rd.txt row counts and the reference TX domain constants") {
    using namespace l16_rdo;
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    // P3-2 appended Section 5 (rd_quad), P3-2b Sections 6-9 (txb, txb_pd0,
    // txb_comp, txb_upd), P3-3 Section 10 (ctxgen), P3-4 Section 11
    // (fl_recon_luma, fl_recon, fl_tx, fl_loop), P3-5 Section 12
    // (full_md_drl, full_md), P3-6 Section 13 (tx_dct_only, tx_start_end,
    // full_tx), P3-7 Section 14 (tx_cdf) and P3-7b Section 15 (mode_cfg,
    // coeff_lvl) to expected_p3rd.txt; this case pins its own four sections
    // plus the appended row counts (the rows are pinned by
    // test_p3_2_rd_dist / test_p3_2b_txb / test_p3_3_ctxgen /
    // test_p3_4_full_loop / test_p3_5_full_md / test_p3_6_full_tx /
    // test_p3_7_tx_cdfs / test_p3_7b_mode_cfg / test_p3_8_cfl (Section 16
    // cfl_alpha..cfl_uvrate) / test_p3_9_partition (Section 17 part_ctx,
    // part_rate, part_depth) / test_p3_9b_partition_tree (Section 18
    // part_tree)).
    CHECK(rows.byTag.size() == 33);
    CHECK(rows.byTag["full_md_drl"].size() == 12);
    CHECK(rows.byTag["full_md"].size() == 19);
    CHECK(rows.byTag["fl_recon_luma"].size() == 5);
    CHECK(rows.byTag["fl_recon"].size() == 5);
    CHECK(rows.byTag["fl_tx"].size() == 6);
    CHECK(rows.byTag["fl_loop"].size() == 14);
    CHECK(rows.byTag["rd_quad"].size() == 12);
    CHECK(rows.byTag["txb"].size() == 95);
    CHECK(rows.byTag["txb_pd0"].size() == 76);
    CHECK(rows.byTag["txb_comp"].size() == 5);
    CHECK(rows.byTag["txb_upd"].size() == 8);
    CHECK(rows.byTag["ctxgen"].size() == 24);
    CHECK(rows.byTag["fc_txsz"].size() == 20);
    CHECK(rows.byTag["fc_txsz_wrap"].size() == 12);
    CHECK(rows.byTag["fc_full"].size() == 21);
    CHECK(rows.byTag["fc_full_pd0"].size() == 6);
    CHECK(rows.byTag["tx_dct_only"].size() == 22);
    CHECK(rows.byTag["tx_start_end"].size() == 19);
    CHECK(rows.byTag["full_tx"].size() == 27);
    CHECK(rows.byTag["tx_cdf"].size() == 4);
    CHECK(rows.byTag["mode_cfg"].size() == 118);
    CHECK(rows.byTag["coeff_lvl"].size() == 36);
    CHECK(rows.byTag["cfl_alpha"].size() == 256);
    CHECK(rows.byTag["cfl_predict"].size() == 126);
    CHECK(rows.byTag["cfl_ac"].size() == 7);
    CHECK(rows.byTag["cfl_ac_comp"].size() == 7);
    CHECK(rows.byTag["cfl_cost"].size() == 33);
    CHECK(rows.byTag["cfl_pick"].size() == 6);
    CHECK(rows.byTag["cfl_uvrate"].size() == 20);
    CHECK(rows.byTag["part_ctx"].size() == 10);
    CHECK(rows.byTag["part_rate"].size() == 47);
    CHECK(rows.byTag["part_depth"].size() == 34);
    CHECK(rows.byTag["part_tree"].size() == 42);
    // Reference enum: TX_4X4..TX_64X64, TX_4X8=5 -> TX_SIZES=5; MAX_TX_CATS
    // 4; TXFM_PARTITION_CONTEXTS (5-1)*6-3 = 21 (definitions.h:975/:407/:1353).
    CHECK(L16_TX_SIZES == 5);
    CHECK(MAX_TX_CATS == 4);
    CHECK(TXFM_PARTITION_CONTEXTS == 21);
}

TEST_CASE("P3-1 txSizeBits replays the compiled-SVT fc_txsz rows") {
    l16_rdo::MdRateEstimationContext me;
    initRateTables(&me);
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxSz(rows, &me);
}

TEST_CASE("P3-1 getTxSizeBits replays the compiled-SVT fc_txsz_wrap rows") {
    l16_rdo::MdRateEstimationContext me;
    initRateTables(&me);
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxSzWrap(rows, &me);
}

TEST_CASE("P3-1 fullCost replays the compiled-SVT fc_full rows") {
    l16_rdo::MdRateEstimationContext me;
    initRateTables(&me);
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayFull(rows, &me);
}

TEST_CASE("P3-1 fullCostPd0 replays the compiled-SVT fc_full_pd0 rows") {
    l16_rdo::MdRateEstimationContext me;
    initRateTables(&me);
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayFullPd0(rows, &me);
}

TEST_CASE("P3-1 txfmPartitionContext covers the full reference context range 0..20") {
    using namespace l16_rdo;
    // Enumerated range (audit rule R-series): every reachable (bsize, txSize)
    // pair of the reference. tx_size == TX_4X4 returns 0. For bsize ==
    // BLOCK_4X4 the reference's max_tx_size is TX_4X4 (get_sqr_tx_size(4)) so
    // the category stays TXFM_PARTITION_CONTEXTS and no valid caller passes a
    // non-4x4 tx size there; only the TX_4X4 early return applies. Every other
    // bsize x every tx shape 0..18 x above/left {0,1} must land in 0..20 and
    // equal the reference formula:
    //   category = (txsize_sqr_up_map[tx] != maxTx && maxTx > TX_8X8)
    //              + (TX_SIZES - 1 - maxTx) * 2
    //   ctx = category * 3 + above + left.
    for (int tx = 0; tx < TXS_ALL; ++tx) {
        for (int rawA = 0; rawA <= 1; ++rawA) {
            for (int rawL = 0; rawL <= 1; ++rawL) {
                std::uint8_t a = (std::uint8_t)(rawA ? 64 : 0);
                std::uint8_t l = (std::uint8_t)(rawL ? 64 : 0);
                CHECK(txfmPartitionContext(&a, &l, BLOCK_4X4, TXS_4X4) == 0);
                if (tx == TXS_4X4) continue;
                const std::int32_t txw = txSizeWide[tx];
                const std::int32_t txh = txSizeHigh[tx];
                const std::int32_t above = (a < txw) ? 1 : 0;
                const std::int32_t left = (l < txh) ? 1 : 0;
                for (int bsize = BLOCK_4X8; bsize < BLOCK_SIZES_ALL; ++bsize) {
                    const std::int32_t maxTx = getSqrTxSize(
                        blockSizeWide[bsize] > blockSizeHigh[bsize] ? blockSizeWide[bsize]
                                                                     : blockSizeHigh[bsize]);
                    REQUIRE(maxTx >= TXS_8X8);
                    const std::int32_t cat =
                        ((txsizeSqrUpMap[tx] != maxTx && maxTx > TXS_8X8) ? 1 : 0) +
                        (L16_TX_SIZES - 1 - maxTx) * 2;
                    const std::int32_t want = cat * 3 + above + left;
                    const std::int32_t got = txfmPartitionContext(&a, &l, (BlockSize)bsize, tx);
                    REQUIRE(want >= 0);
                    REQUIRE(want < TXFM_PARTITION_CONTEXTS);
                    CHECK(got == want);
                }
            }
        }
    }
}

TEST_CASE("P3-1 tx-size helpers pin the cat-3 (64x64) and 8x8-context paths") {
    using namespace l16_rdo;
    MdRateEstimationContext me;
    initRateTables(&me);
    std::uint8_t a[16], l[16];
    for (int i = 0; i < 16; ++i) {
        a[i] = 64;
        l[i] = 64;
    }
    // 64x64: max tx TX_64X64; above/left read 64 >= 64 -> ctx = 2. tx_size
    // TX_32X32 has depth 1 below TX_64X64 and bsize_to_tx_size_cat(64x64) = 3
    // (the pre-P3-1 [3]-sized table was out of bounds here).
    CHECK(getTxSizeContext(a, l, BLOCK_64X64, BLOCK_64X64, false, BLOCK_64X64, false, true, true) == 2);
    CHECK(costSelectedTxSize(a, l, BLOCK_64X64, BLOCK_64X64, false, BLOCK_64X64, false, true, true,
                             TXS_32X32, &me) == 300 + 3 * 41 + 2 * 13 + 1 * 5);
    CHECK(costSelectedTxSize(a, l, BLOCK_64X64, BLOCK_64X64, false, BLOCK_64X64, false, true, true,
                             TXS_32X32, &me) == 454);
    // 8x8: max tx TX_8X8 (wide 8); contexts 4 < 8 -> above = left = 0 -> ctx 0;
    // TX_4X4 depth 1; cat 0 -> txSizeFacBits[0][0][1].
    for (int i = 0; i < 16; ++i) {
        a[i] = 4;
        l[i] = 4;
    }
    CHECK(costSelectedTxSize(a, l, BLOCK_8X8, BLOCK_8X8, false, BLOCK_8X8, false, true, true,
                             TXS_4X4, &me) == 305);
    // context 20 (8x8, tx 8x8, above/left 0,0 -> above=1, left=1):
    // txfm_partition_fac_bits[20][0] = 400 + 20*11 = 620.
    std::uint8_t a0 = 0, l0 = 0, l8 = 8;
    CHECK(txfmPartitionContext(&a0, &l8, BLOCK_8X8, TXS_8X8) == 19);
    CHECK(txfmPartitionContext(&a0, &l0, BLOCK_8X8, TXS_8X8) == 20);
    std::uint8_t a16[16], l16b[16];
    for (int i = 0; i < 16; ++i) {
        a16[i] = 0;
        l16b[i] = 0;
    }
    CHECK(costTxSizeVartx(a16, l16b, BLOCK_8X8, 0, TXS_8X8, 0, 0, 0, 0, 0, &me) == 620);
    // getTxSizeContext inter-neighbour override: above txfm 8 < 16 but
    // above_mbmi is inter at 32x32 (wide 32 >= max_tx_wide 16) -> above = 1;
    // left txfm 8 < 16 and left_mbmi intra -> left = 0 -> ctx = 1.
    std::uint8_t a8 = 8, l8b = 8;
    CHECK(getTxSizeContext(&a8, &l8b, BLOCK_16X16, BLOCK_32X32, true, BLOCK_16X16, false, true, true) == 1);
    CHECK(getTxSizeContext(&a8, &l8b, BLOCK_16X16, BLOCK_16X16, false, BLOCK_16X16, false, true, true) == 0);
}
