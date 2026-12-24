// l16_rdo partition family (product_coding_loop.c pd0/lpd1 slices) tests.
// Independent oracle: a second transcription of the reference arithmetic
// (product_coding_loop.c:10351-:10525 + :10529-:10631); every expectation
// cites the reference line it derives from.
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include "md_config.h"

using namespace l16_rdo;

namespace {

// Poison value for walls we never expect to use.
constexpr std::uint64_t kPoisonCost = 0;

// The walls record calls; the encode writes the fixture cost so the tree's
// rdc.rd_cost is deterministic.
struct WallLog {
    int partitionRateCalls = 0;
    int initBlockCalls = 0;
    int encodeBlockPd0Calls = 0;
    int encodeBlockLightPd1Calls = 0;
    int neighborArrayWritePuCalls = 0;
    int neighborArrayWriteMaskTop = 0;
    int neighborArrayWriteMaskLeft = 0;
    int updateNeighborArraysPd0Calls = 0;
    int updateMiMapCalls = 0;
    std::int64_t partitionRateReturn = 0;
    // per-block encode cost (indexed by blk origin).
    std::uint64_t encodeCost = 250;
};

std::int64_t oraclePartitionRateCost(void* user, BlockSize bsize, int miRow, int miCol,
                                      int cmMiRows, int cmMiCols,
                                      const MdRateEstimationContext* me, PartitionType p,
                                      std::uint8_t leftCtx, std::uint8_t aboveCtx) {
    (void)bsize; (void)miRow; (void)miCol; (void)cmMiRows; (void)cmMiCols;
    (void)me; (void)p; (void)leftCtx; (void)aboveCtx;
    WallLog* log = static_cast<WallLog*>(user);
    log->partitionRateCalls++;
    return log->partitionRateReturn;
}
void oracleInitBlock(void* user, PartCtx* ctx, int miRow, int miCol, PartShape shape, std::uint32_t blkIdxMds) {
    (void)blkIdxMds;
    WallLog* log = static_cast<WallLog*>(user);
    log->initBlockCalls++;
    ctx->shape = shape;
    ctx->blkOrgX = static_cast<std::uint16_t>(miCol << kMiSizeLog2);
    ctx->blkOrgY = static_cast<std::uint16_t>(miRow << kMiSizeLog2);
}
void oracleEncodeBlockPd0(void* user, PartCtx* ctx) {
    WallLog* log = static_cast<WallLog*>(user);
    log->encodeBlockPd0Calls++;
    if (ctx->blkPtr) ctx->blkPtr->cost = log->encodeCost;
}
void oracleEncodeBlockLightPd1(void* user, PartCtx* ctx) {
    WallLog* log = static_cast<WallLog*>(user);
    log->encodeBlockLightPd1Calls++;
    if (ctx->blkPtr) ctx->blkPtr->cost = log->encodeCost;
}
void oracleUpdateNeighborArraysPd0(void* user, PartCtx* ctx, const PartPoint* point, PartShape shape) {
    (void)ctx; (void)point; (void)shape;
    WallLog* log = static_cast<WallLog*>(user);
    log->updateNeighborArraysPd0Calls++;
}
void oracleNeighborArrayWritePu(void* user, PartCtx* ctx, const std::uint8_t* value,
                                int orgX, int orgY, int bwidth, int bheight, std::uint32_t mask) {
    (void)ctx; (void)value; (void)orgX; (void)orgY; (void)bwidth; (void)bheight;
    WallLog* log = static_cast<WallLog*>(user);
    log->neighborArrayWritePuCalls++;
    if (mask & kNeighborArrayTopMask) log->neighborArrayWriteMaskTop++;
    if (mask & kNeighborArrayLeftMask) log->neighborArrayWriteMaskLeft++;
}
void oracleUpdateMiMap(void* user, PartCtx* ctx, PartitionType part, BlockSize bsize, int miRow, int miCol) {
    (void)ctx; (void)part; (void)bsize; (void)miRow; (void)miCol;
    WallLog* log = static_cast<WallLog*>(user);
    log->updateMiMapCalls++;
}

PartWalls makeWalls(WallLog& log) {
    PartWalls w{};
    w.user = &log;
    w.partitionRateCost = oraclePartitionRateCost;
    w.initBlock = oracleInitBlock;
    w.encodeBlockPd0 = oracleEncodeBlockPd0;
    w.encodeBlockLightPd1 = oracleEncodeBlockLightPd1;
    w.updateNeighborArraysPd0 = oracleUpdateNeighborArraysPd0;
    w.neighborArrayWritePu = oracleNeighborArrayWritePu;
    w.updateMiMap = oracleUpdateMiMap;
    return w;
}

// A deterministic single-block fixture for the leaf (pick_partition_pd0) test.
void makeLeafFixture(PartCtx& ctx, PartScan& mds, PartPoint& root, std::uint8_t allintra, std::uint8_t pd0Level,
                     std::uint8_t useAccuratePartCtx) {
    // The caller-owned md_blk_arr_nsq used by the recursion; the 4-entry
    // array is indexed by the (0..3) child blk_idx_mds (PART_N, ns offset 0).
    static PartBlk kBlkArr[4];
    for (int i = 0; i < 4; ++i) { kBlkArr[i].cost = kPoisonCost; kBlkArr[i].txDepth = 0; }
    ctx.mdBlkArrNsq = kBlkArr;

    ctx.fullSbLambdaMd[0] = 256;
    ctx.fullSbLambdaMd[1] = 512;
    ctx.allintra = allintra;
    ctx.pd0Level = pd0Level;
    ctx.splitCostTh = 0;
    ctx.earlyExitTh = 1000;
    ctx.parentCostBias = 1000;
    ctx.useAccuratePartCtx = useAccuratePartCtx;
    ctx.miRows = 256;
    ctx.miCols = 256;
    ctx.blkGeomBsize = BLOCK_64X64;
    ctx.blkGeomBwidth = 64;
    ctx.blkGeomBheight = 64;

    root.bsize = BLOCK_64X64;
    root.partition = PARTITION_NONE;
    root.rdcValid = 0;
    root.rdcRdCost = 0;
    root.index = 0;
    root.parent = nullptr;

    mds.mdsIdx = 0;
    mds.bsize = BLOCK_64X64;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 0;
    mds.index = 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// svt_aom_pick_partition_pd0 (product_coding_loop.c:10447-10500).
// Leaf block (PART_N, totShapes=1, split_flag=0): encode sets the tree.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo pickPartitionPd0 leaf: encodes the block and sets tree state") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);

    WallLog log{};
    log.encodeCost = 250;
    PartWalls walls = makeWalls(log);

    const bool valid = pickPartitionPd0(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(valid == true);                       // :10500 return rdc.valid
    CHECK(root.partition == PARTITION_NONE);    // :10487 from_shape_to_part[PART_N]
    CHECK(root.rdcValid == 1);                  // :10480
    CHECK(root.rdcRdCost == 250);               // :10475 rdc.rd_cost = block_data[shape][0]->cost
    CHECK(root.testedBlk[PART_N][0] == 1);      // :10478
    CHECK(root.miRow == 2);                     // :10456
    CHECK(root.miCol == 2);                     // :10457
    CHECK(log.initBlockCalls == 1);            // :10475
    CHECK(log.encodeBlockPd0Calls == 1);       // :10476
    CHECK(log.updateNeighborArraysPd0Calls == 1);  // :10494 (mds->index<3, valid)
    CHECK(root.blockData[PART_N][0] != nullptr);  // :10478
}

// ---------------------------------------------------------------------------
// test_split_partition_pd0 (product_coding_loop.c:10351-10445): the split
// arm with 4 valid quadrant children (all forcing the array_update_part
// retention-vs-assign split in the last arm).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionPd0: 4 valid children, root keeps its rdc (retention arm)") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);

    // Root: the encode already happened (so rdc is valid) - retention arm.
    // rdcRdCost=1300 is chosen to keep the depth early-exit from firing at
    // any quadrant (split cost ranges 500 -> 750 -> 1000 -> 1250):
    // 1300*1000*1000 = 1.3e9 > 1250*1e6 = 1.25e9.
    root.rdcValid = 1;
    root.rdcRdCost = 1300;

    // 4 child scans + trees; each block encodes to 250.
    PartScan childScan[4];
    PartPoint childTree[4];
    for (int i = 0; i < 4; ++i) {
        childScan[i].mdsIdx = static_cast<std::uint32_t>(i);
        childScan[i].bsize = BLOCK_64X64;
        childScan[i].totShapes = 1;
        childScan[i].shapes[0] = PART_N;
        childScan[i].splitFlag = 0;
        childScan[i].index = 0;
        childScan[i].split[0] = nullptr; childScan[i].split[1] = nullptr;
        childScan[i].split[2] = nullptr; childScan[i].split[3] = nullptr;

        childTree[i].bsize = BLOCK_64X64;
        childTree[i].partition = PARTITION_NONE;
        childTree[i].rdcValid = 0;
        childTree[i].rdcRdCost = 0;
        childTree[i].index = 0;
        childTree[i].parent = &root;

        // child blocks live in the root's md_blk_arr_nsq region; we seed the
        // fixture so block_data[shape][0] points at a local PartBlk. The port
        // sets block_data[shape][0] = &ctx.mdBlkArrNsq[blk_idx_mds], so we
        // provide a real array of 64 PartBlks.
        childTree[i].blockData[PART_N][0] = nullptr;  // set by the port
    }

    // Root scan: splitFlag = 1, 4 child scans.
    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 1;
    mds.index = 0;
    for (int i = 0; i < 4; ++i) mds.split[i] = &childScan[i];
    for (int i = 0; i < 4; ++i) root.split[i] = &childTree[i];

    WallLog log{};
    log.encodeCost = 250;
    log.partitionRateReturn = 1000;
    PartWalls walls = makeWalls(log);

    const bool valid = testSplitPartitionPd0(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    // :10446 - all quadrants valid (the children encode to 250, so each
    // child returns valid)
    CHECK(valid == true);

    // :10443 - root keeps its rdc (retention arm: 1000*1300 <= split_cost*1000)
    // split_cost = RDCOST(256, 1000, 0) + 4 * 250 = 500 + 1000 = 1500.
    // retention: 1000 * 1300 = 1.3e6 <= 1500 * 1000 = 1.5e6 -> true.
    CHECK(root.rdcValid == 1);
    CHECK(root.rdcRdCost == 1300);          // root keeps its original cost
    CHECK(root.partition == PARTITION_NONE);  // unchanged (retention arm)

    // 4 children encoded: encodeBlockPd0 called 4 times (each recursion).
    CHECK(log.encodeBlockPd0Calls == 4);
    // 4 child pick_partition_pd0 calls updateNeighborArraysPd0 (mds->index<3
    // and rdc valid) + 1 root array_update_part call (retention: root is the
    // array_update_part and its partition (NONE) != SPLIT) = 5.
    CHECK(log.updateNeighborArraysPd0Calls == 5);
}

// ---------------------------------------------------------------------------
// test_split_partition_pd0 (:10433): retention-FAIL arm - root cost > split
// cost. Root: rdc.valid=1, rdcRdCost=5000; children encode to 250 each;
// partitionRateReturn = 1000. split_cost = 500 + 1000 = 1500. retention
// 1000 * 5000 = 5_000_000 <= 1500*1000 = 1_500_000? No -> assign arm.
// Expected: pc_tree.partition = PARTITION_SPLIT, rdc.rd_cost = split_cost,
// rdc.valid = 1, array_update_part = split[3] (all quadrants valid).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionPd0: retention-FAIL arm assigns SPLIT partition") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);

    root.rdcValid = 1;
    root.rdcRdCost = 5000;

    PartScan childScan[4];
    PartPoint childTree[4];
    for (int i = 0; i < 4; ++i) {
        childScan[i].mdsIdx = static_cast<std::uint32_t>(i);
        childScan[i].bsize = BLOCK_64X64;
        childScan[i].totShapes = 1;
        childScan[i].shapes[0] = PART_N;
        childScan[i].splitFlag = 0;
        childScan[i].index = 0;
        childTree[i].bsize = BLOCK_64X64;
        childTree[i].partition = PARTITION_NONE;
        childTree[i].rdcValid = 0;
        childTree[i].rdcRdCost = 0;
        childTree[i].parent = &root;
    }

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 1;
    mds.index = 0;
    for (int i = 0; i < 4; ++i) mds.split[i] = &childScan[i];
    for (int i = 0; i < 4; ++i) root.split[i] = &childTree[i];

    WallLog log{};
    log.encodeCost = 250;
    log.partitionRateReturn = 1000;
    PartWalls walls = makeWalls(log);

    const bool valid = testSplitPartitionPd0(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(valid == true);
    // :10443 - assign arm
    CHECK(root.rdcValid == 1);
    CHECK(root.rdcRdCost == 1500);            // split_cost = 500 + 4*250
    CHECK(root.partition == PARTITION_SPLIT);  // :10437
    // 4 child pick_partition_pd0 calls updateNeighborArraysPd0 (index<3) + 1
    // root array_update_part call (assign arm: split[3]->partition != SPLIT)
    CHECK(log.updateNeighborArraysPd0Calls == 5);
}

// ---------------------------------------------------------------------------
// test_split_partition_pd0 (:10362-10367): the out-of-bounds guard.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionPd0: out-of-bounds block returns false") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);
    ctx.miCols = 2;  // only 2 columns
    ctx.miRows = 2;

    root.rdcValid = 1;
    WallLog log{};
    PartWalls walls = makeWalls(log);

    // miRow = 5 >= miRows (2) -> guard fires
    const bool valid = testSplitPartitionPd0(&ctx, &mds, &root, /*miRow=*/5, /*miCol=*/0, &walls);
    CHECK(valid == false);
}

// ---------------------------------------------------------------------------
// test_split_partition_pd0 (:10409-10414): early-exit gate. root rdc.valid=1,
// splitCostTh=0, earlyExitTh=0 -> th = 1000 for both tiers. depth-early-exit
// arm fires when parentCostBias * root.rdcRdCost <= split_cost * 1e6. With
// child failing fast (partitionRateReturn=1000; the min child is the
// first test - all children valid), split_cost = 500 + 4*250 = 1500; the
// root first-quadrant check is (1000*500) <= 1500e6? The first-quadrant arm
// (i==0, th=1000): rdc.rd_cost * 1000 * parentCostBias = 500 * 1000 * 1000
// = 5e8 <= split_cost(500)*1e6 = 5e8 -> TRUE -> early exit, return false.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionPd0: depth early-exit returns false") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);

    root.rdcValid = 1;
    root.rdcRdCost = 500;
    ctx.splitCostTh = 0;        // -> 1000
    ctx.earlyExitTh = 0;        // -> 1000
    ctx.parentCostBias = 1000;

    PartScan childScan[4];
    PartPoint childTree[4];
    for (int i = 0; i < 4; ++i) {
        childScan[i].mdsIdx = static_cast<std::uint32_t>(i);
        childScan[i].bsize = BLOCK_64X64;
        childScan[i].totShapes = 1;
        childScan[i].shapes[0] = PART_N;
        childScan[i].splitFlag = 0;
        childScan[i].index = 0;
        childTree[i].bsize = BLOCK_64X64;
        childTree[i].partition = PARTITION_NONE;
        childTree[i].rdcValid = 0;
        childTree[i].rdcRdCost = 0;
        childTree[i].parent = &root;
    }

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 1;
    mds.index = 0;
    for (int i = 0; i < 4; ++i) mds.split[i] = &childScan[i];
    for (int i = 0; i < 4; ++i) root.split[i] = &childTree[i];

    WallLog log{};
    log.encodeCost = 250;
    log.partitionRateReturn = 1000;
    PartWalls walls = makeWalls(log);

    const bool valid = testSplitPartitionPd0(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(valid == false);   // :10414 early exit on quadrant 0
}

// ---------------------------------------------------------------------------
// svt_aom_pick_partition_lpd1 (product_coding_loop.c:10529-10631): the leaf.
// lpd1 does NOT call the partition-rate wall; the neighbors are the fixed
// leaf_partition_na above/left writes, plus the txfm arm when TXS is enabled.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo pickPartitionLdp1 leaf: fixed partition + 2 neighbor writes + mi_map") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);
    ctx.txMode = 0;  // TX_MODE_LARGEST - no txfm arm

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 0;
    mds.index = 0;

    WallLog log{};
    log.encodeCost = 250;
    PartWalls walls = makeWalls(log);

    pickPartitionLdp1(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(root.partition == PARTITION_NONE);    // :10576 from_shape_to_part[PART_N]
    CHECK(root.testedBlk[PART_N][0] == 1);    // :10572
    CHECK(log.initBlockCalls == 1);            // :10559
    CHECK(log.encodeBlockLightPd1Calls == 1);  // :10563
    CHECK(log.neighborArrayWritePuCalls == 2); // :10568/:10577 two PU writes
    CHECK(log.updateMiMapCalls == 1);         // :10640
    CHECK(log.neighborArrayWriteMaskTop == 1);   // :10568
    CHECK(log.neighborArrayWriteMaskLeft == 1);  // :10577
}

// ---------------------------------------------------------------------------
// svt_aom_pick_partition_lpd1 (product_coding_loop.c:10596-10619): the txfm
// arm - TXS enabled at the frame level, 4 neighbor writes (above+left for
// leaf_partition_na + the 2 txfm_context_array writes).
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo pickPartitionLdp1 txfm arm: TXS-enabled adds 2 txfm writes") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);
    ctx.txMode = 2;  // TX_MODE_SELECT

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 0;
    mds.index = 0;

    WallLog log{};
    log.encodeCost = 250;
    PartWalls walls = makeWalls(log);

    pickPartitionLdp1(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(log.neighborArrayWritePuCalls == 4);  // 2 leaf_partition_na + 2 txfm
    CHECK(log.neighborArrayWriteMaskTop == 2);   // :10568 + :10596/10601
    CHECK(log.neighborArrayWriteMaskLeft == 2);  // :10577 + :10598/10604
    CHECK(log.updateMiMapCalls == 1);           // :10640
}

// ---------------------------------------------------------------------------
// test_split_partition_lpd1 (product_coding_loop.c:10502-10525): 4 children
// each encode the leaf and the root partition flips to PARTITION_SPLIT.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionLdp1: 4 children encode, root lands SPLIT") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);
    ctx.txMode = 0;

    PartScan childScan[4];
    PartPoint childTree[4];
    for (int i = 0; i < 4; ++i) {
        childScan[i].mdsIdx = static_cast<std::uint32_t>(i);
        childScan[i].bsize = BLOCK_64X64;
        childScan[i].totShapes = 1;
        childScan[i].shapes[0] = PART_N;
        childScan[i].splitFlag = 0;
        childScan[i].index = 0;
        childTree[i].bsize = BLOCK_64X64;
        childTree[i].partition = PARTITION_NONE;
        childTree[i].rdcValid = 0;
        childTree[i].rdcRdCost = 0;
        childTree[i].parent = &root;
    }

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 1;
    mds.index = 0;
    for (int i = 0; i < 4; ++i) mds.split[i] = &childScan[i];
    for (int i = 0; i < 4; ++i) root.split[i] = &childTree[i];

    WallLog log{};
    log.encodeCost = 250;
    PartWalls walls = makeWalls(log);

    testSplitPartitionLdp1(&ctx, &mds, &root, /*miRow=*/2, /*miCol=*/2, &walls);

    CHECK(root.partition == PARTITION_SPLIT);   // :10521
    CHECK(log.encodeBlockLightPd1Calls == 4);   // each child encodes
    CHECK(log.neighborArrayWritePuCalls == 8);  // 4 children x 2 pump
    CHECK(log.updateMiMapCalls == 4);          // each child maps once
    // Each child sets its own partition (fixed, not SPLIT) and tested flag.
    for (int i = 0; i < 4; ++i) {
        CHECK(childTree[i].partition == PARTITION_NONE);  // :10576
        CHECK(childTree[i].testedBlk[PART_N][0] == 1);
    }
}

// ---------------------------------------------------------------------------
// test_split_partition_lpd1: out-of-bounds quadrants are skipped.
// ---------------------------------------------------------------------------
TEST_CASE("l16_rdo testSplitPartitionLdp1: out-of-bounds quadrants are skipped") {
    PartCtx ctx;
    PartPoint root{};
    PartScan mds{};
    makeLeafFixture(ctx, mds, root, /*allintra=*/0, /*pd0Level=*/0, /*useAccuratePartCtx=*/1);
    ctx.txMode = 0;
    // 8x8 block: miSizeWide = 2, hbs = 1, miStep = 1. miRows = 5: root at
    // (4, 2) - quadrant 2/3 (y=+1) land beyond the bottom edge and are
    // skipped by the driver before the recursion.
    ctx.miRows = 5;
    ctx.miCols = 5;
    root.bsize = BLOCK_8X8;
    mds.bsize = BLOCK_8X8;

    PartScan childScan[4];
    PartPoint childTree[4];
    for (int i = 0; i < 4; ++i) {
        childScan[i].mdsIdx = static_cast<std::uint32_t>(i);
        childScan[i].bsize = BLOCK_8X8;
        childScan[i].totShapes = 1;
        childScan[i].shapes[0] = PART_N;
        childScan[i].splitFlag = 0;
        childScan[i].index = 0;
        childTree[i].bsize = BLOCK_8X8;
        childTree[i].partition = PARTITION_NONE;
        childTree[i].rdcValid = 0;
        childTree[i].rdcRdCost = 0;
        childTree[i].parent = &root;
    }

    mds.mdsIdx = 0;
    mds.totShapes = 1;
    mds.shapes[0] = PART_N;
    mds.splitFlag = 1;
    mds.index = 0;
    for (int i = 0; i < 4; ++i) mds.split[i] = &childScan[i];
    for (int i = 0; i < 4; ++i) root.split[i] = &childTree[i];

    WallLog log{};
    log.encodeCost = 250;
    PartWalls walls = makeWalls(log);

    // miRow=4: i=0 (0,0) -> recursion; i=1 (1,0) col=3 <5 -> recursion;
    // i=2 (0,1) row=5 >= 5 -> skip; i=3 (1,1) row=5 >= 5 -> skip.
    // The two recursed children are shape-gated to no-encode (miRow+hbs =
    // 4+1 = 5 >= miRows = 5), so both skip the encode.
    testSplitPartitionLdp1(&ctx, &mds, &root, /*miRow=*/4, /*miCol=*/2, &walls);

    // 2 recursions drive the children, but the shape gate zeroes them, so no
    // encode happens; the 12-chunk copy that would follow the encode is not
    // reached either (totShapes = 0).
    CHECK(log.encodeBlockLightPd1Calls == 0);
    CHECK(root.partition == PARTITION_SPLIT);   // :10521
}
