// P3-9a: compiled-SVT replay for the partition-search foundations
// (product_coding_loop.c:10638-10650 update_part_neighs, rd_cost.c:1822-1867
// svt_aom_partition_rate_cost, product_coding_loop.c:10788-10933 test_depth).
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 17 tags part_ctx (10),
// part_rate (47), part_depth (34) (golden_p3rd; svt_p3rd_gen.c verbatim
// extracts; see extract_p3rd.ps1 / p3rd_shims.h / main_p3rd.c). The
// deterministic fixture below mirrors main_p3rd.c emit_part_ctx /
// emit_part_rate / emit_part_depth: the leaf_partition_na ring pattern, the
// partition rate table fillers, and the child-cost formula
//   cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11
//                                 + seed*13) % 11)
// plus the record-only wall callbacks and the FNV-1a 64 call/encode digests.
// Named oracle deviations: the partition rate tables and child costs are
// deterministic fixtures (the real default-CDF-derived rate family is pinned
// by the l16 rate_est / P3-7a tests and wired by P3-10); the NSQ skip /
// redundant / neighbour-update walls are record-only here and wired by
// P3-9b; the 64-entry blk_geom table is folded to the row's single geom.
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>

#include "md_partition.h"
#include "full_loop.h"
#include "md_core.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using namespace pipeline;
using pipeline::mdp::PartBlk;
using pipeline::mdp::PartCallbacks;
using pipeline::mdp::PartCtx;
using pipeline::mdp::PartGeom;
using pipeline::mdp::PartScan;
using pipeline::mdp::PartTree;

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

Rows gRows;
bool gLoaded = [] {
    gRows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt");
    return true;
}();

// Mirror of main_p3rd.c init_rate_tables: the deterministic partition rate
// families (and only those are read by the Section 17 rows).
l16_rdo::MdRateEstimationContext makeRates() {
    l16_rdo::MdRateEstimationContext me;
    std::memset(&me, 0, sizeof(me));
    for (int ctx = 0; ctx < 20; ++ctx) {
        for (int p = 0; p < 10; ++p) me.partitionFacBits[ctx][p] = 200 + ctx * 31 + p * 7;
        for (int p = 0; p < 2; ++p) {
            me.partitionVertAlikeFacBits[ctx][p] = 300 + ctx * 29 + p * 11;
            me.partitionHorzAlikeFacBits[ctx][p] = 400 + ctx * 37 + p * 13;
            me.partitionVertAlike128FacBits[ctx][p] = 500 + ctx * 41 + p * 17;
            me.partitionHorzAlike128FacBits[ctx][p] = 600 + ctx * 43 + p * 19;
        }
    }
    return me;
}

// ---------------------------------------------------------------------------
// The part_depth deterministic child-cost + record fixture (mirror of the
// p3rd_part_* hooks in main_p3rd.c).
// ---------------------------------------------------------------------------
struct PartFixture {
    std::uint64_t encBase = 0;
    std::uint64_t encStep = 0;
    std::uint32_t seed = 0;
    int redundantRet = 0;
    int counters[8] = {0};  // init, encode, skip, faster, redundant, update, copy, sig
    int sigArm = -1;
    std::uint64_t callDigest = 14695981039346656037ULL;
    std::uint64_t encodeDigest = 14695981039346656037ULL;
};

void fnvRec(std::uint64_t* h, std::uint64_t a, std::uint64_t b, std::uint64_t c, std::uint64_t d, std::uint64_t e,
            std::uint64_t f) {
    *h ^= a; *h *= 1099511628211ULL;
    *h ^= b; *h *= 1099511628211ULL;
    *h ^= c; *h *= 1099511628211ULL;
    *h ^= d; *h *= 1099511628211ULL;
    *h ^= e; *h *= 1099511628211ULL;
    *h ^= f; *h *= 1099511628211ULL;
}
void fnvValue(std::uint64_t* h, std::uint64_t v) {
    *h ^= v;
    *h *= 1099511628211ULL;
}

void cbResetParams(void* user, PartCtx* ctx, int arm) {
    (void)ctx;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->sigArm = arm;
    fx->counters[7]++;
    fnvRec(&fx->callDigest, 1, (std::uint64_t)arm, 0, 0, 0, 0);
}
void cbInitBlock(void* user, PartCtx* ctx, PartTree* tree, int mi_row, int mi_col, pipeline::Part shape,
                 std::uint32_t blk_idx_mds) {
    (void)tree;
    PartFixture* fx = static_cast<PartFixture*>(user);
    ctx->blk_org_x = static_cast<std::uint16_t>(mi_col << 2);
    ctx->blk_org_y = static_cast<std::uint16_t>(mi_row << 2);
    ctx->shape = static_cast<std::uint8_t>(shape);
    if (ctx->md_blk_arr_nsq) ctx->md_blk_arr_nsq[blk_idx_mds].mds_idx = static_cast<std::uint16_t>(blk_idx_mds);
    fx->counters[0]++;
    fnvRec(&fx->callDigest, 2, (std::uint64_t)mi_row, (std::uint64_t)mi_col, (std::uint64_t)shape,
           (std::uint64_t)blk_idx_mds, 0);
}
int cbSkipProcessingNsq(void* user, PartCtx* ctx, const PartTree* tree, const PartScan* mds, pipeline::Part shape,
                        std::uint32_t nsi) {
    (void)ctx; (void)tree; (void)mds;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->counters[2]++;
    fnvRec(&fx->callDigest, 3, (std::uint64_t)shape, (std::uint64_t)nsi, 0, 0, 0);
    return 0;
}
void cbFasterMdSettingsNsq(void* user, PartCtx* ctx, const PartTree* tree, bool is_child) {
    (void)ctx; (void)tree;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->counters[3]++;
    fnvRec(&fx->callDigest, 4, is_child ? 1u : 0u, 0, 0, 0, 0);
}
int cbUpdateRedundant(void* user, PartCtx* ctx, PartTree* tree, std::uint32_t nsi) {
    (void)ctx; (void)tree;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->counters[4]++;
    fnvRec(&fx->callDigest, 5, (std::uint64_t)nsi, (std::uint64_t)fx->redundantRet, 0, 0, 0);
    return fx->redundantRet;
}
void cbEncodeBlock(void* user, PartCtx* ctx, PartTree* tree, const PartScan* mds, int mi_row, int mi_col,
                   pipeline::Part shape, std::uint32_t nsi, std::uint32_t blk_idx_mds) {
    (void)tree; (void)mds; (void)nsi;
    PartFixture* fx = static_cast<PartFixture*>(user);
    // The encode wall reads the block origin/shape from ctx (set by
    // init_block_data) and the blk index from blk_ptr - md_blk_arr_nsq; the
    // replay pins that the port's init/encode hand-off agrees with the
    // reference's.
    const int mi_row_ctx = (int)(ctx->blk_org_y >> 2);
    const int mi_col_ctx = (int)(ctx->blk_org_x >> 2);
    const int shape_ctx = (int)ctx->shape;
    const std::uint32_t blk_idx_ctx = (std::uint32_t)(ctx->blk_ptr - ctx->md_blk_arr_nsq);
    const bool agree = mi_row_ctx == mi_row && mi_col_ctx == mi_col && shape_ctx == (int)shape &&
                       blk_idx_ctx == blk_idx_mds;
    const std::uint32_t h =
        (std::uint32_t)(blk_idx_ctx * 3 + shape_ctx * 5 + mi_row_ctx * 7 + mi_col_ctx * 11 + (int)fx->seed * 13);
    const std::uint64_t cost = fx->encBase + fx->encStep * (std::uint64_t)(h % 11);
    PartBlk* blk = &ctx->md_blk_arr_nsq[blk_idx_ctx];
    blk->cost = cost;
    blk->block_has_coeff = static_cast<std::uint8_t>(((int)blk_idx_ctx + shape_ctx) & 1);
    blk->cnt_nz_coeff = static_cast<std::uint16_t>((blk_idx_ctx * 5 + (std::uint32_t)shape_ctx) & 0xFF);
    fx->counters[1]++;
    fnvRec(&fx->encodeDigest, (std::uint64_t)blk_idx_ctx, (std::uint64_t)shape_ctx, (std::uint64_t)mi_row_ctx,
           (std::uint64_t)mi_col_ctx, cost, agree ? 0u : 1u);
    fnvRec(&fx->callDigest, agree ? 6u : 0x606u, (std::uint64_t)blk_idx_ctx, (std::uint64_t)shape_ctx,
           (std::uint64_t)mi_row_ctx, (std::uint64_t)mi_col_ctx, cost);
}
void cbUpdateAllNeighbourArrays(void* user, PartCtx* ctx, PartTree* tree, pipeline::Part shape, std::uint32_t nsi) {
    (void)ctx; (void)tree;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->counters[5]++;
    fnvRec(&fx->callDigest, 7, (std::uint64_t)shape, (std::uint64_t)nsi, 0, 0, 0);
}
void cbCopyNeighbourArrays(void* user, PartCtx* ctx, PartTree* tree, std::uint32_t src_idx, std::uint32_t dst_idx,
                           entropy::BlockSize bsize, int mi_row, int mi_col) {
    (void)ctx; (void)tree;
    PartFixture* fx = static_cast<PartFixture*>(user);
    fx->counters[6]++;
    fnvRec(&fx->callDigest, 8, (std::uint64_t)src_idx, (std::uint64_t)dst_idx, (std::uint64_t)bsize,
           (std::uint64_t)mi_row, (std::uint64_t)mi_col);
}

}  // namespace

TEST_CASE("P3-9a part_ctx replay: updatePartNeighs over the leaf_partition_na ring") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_ctx"];
    REQUIRE(rows.size() == 10);
    std::uint8_t leftArr[64], topArr[64];
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 7);
        REQUIRE(r[0] == (long long)ci);
        const int miRow = (int)r[1];
        const int miCol = (int)r[2];
        for (int i = 0; i < 64; ++i) {
            leftArr[i] = (std::uint8_t)(i & 0x3F);
            topArr[i] = (std::uint8_t)((i * 3 + 1) & 0x3F);
        }
        leftArr[miRow] = (std::uint8_t)r[3];
        topArr[miCol] = (std::uint8_t)r[4];
        NeighborArrayUnit na;
        std::memset(&na, 0, sizeof(na));
        na.left_array = leftArr;
        na.top_array = topArr;
        na.granularity_log2 = 2;
        std::uint8_t leftCtx = 0x55, aboveCtx = 0x55;
        mdp::updatePartNeighs(na, miRow, miCol, &leftCtx, &aboveCtx);
        INFO("part_ctx case " << ci << " mi_row " << miRow << " mi_col " << miCol);
        CHECK((long long)leftCtx == r[5]);
        CHECK((long long)aboveCtx == r[6]);
    }
}

TEST_CASE("P3-9a part_rate replay: partitionRateCost over bsizes/contexts/boundaries") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_rate"];
    REQUIRE(rows.size() == 47);
    const l16_rdo::MdRateEstimationContext me = makeRates();
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 10);
        REQUIRE(r[0] == (long long)ci);
        const std::int64_t rate = mdc::partitionRateCost(
            me, static_cast<entropy::BlockSize>(r[1]), (int)r[2], (int)r[3], (int)r[4], (int)r[5],
            (std::uint8_t)r[6], (std::uint8_t)r[7], static_cast<l16_rdo::PartitionType>(r[8]));
        INFO("part_rate case " << ci << " bsize " << r[1] << " mi " << r[2] << "," << r[3] << " rows/cols " << r[4]
                               << "/" << r[5] << " ctx " << r[6] << "/" << r[7] << " p " << r[8]);
        CHECK((long long)rate == r[9]);
    }
    // Readable pins: an in-bounds 64x64 high-bit context pair (bsl 3,
    // left/above bit 3 -> ctx 15), the bottom arm's vert_alike table, the
    // 128x128 bottom arm's vert_alike_128 table (bsl 4 -> ctx 19), the right
    // arm's horz_alike table, and the <8x8 zero arm.
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_64X64, 0, 0, 64, 64, 0x1F, 0x1F, l16_rdo::PARTITION_NONE) ==
          200 + 15 * 31);
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_32X32, 4, 0, 6, 64, 0, 0x1F, l16_rdo::PARTITION_NONE) ==
          300 + ((1 + 2 * 4) * 29));
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_64X64, 32, 0, 36, 64, 0x1F, 0x1F, l16_rdo::PARTITION_SPLIT) ==
          300 + 15 * 29 + 11);
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_128X128, 18, 0, 20, 128, 0x1F, 0x1F, l16_rdo::PARTITION_SPLIT) ==
          500 + 19 * 41 + 17);
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_64X64, 0, 10, 64, 12, 0x1F, 0x1F, l16_rdo::PARTITION_SPLIT) ==
          400 + 15 * 37 + 13);
    CHECK(mdc::partitionRateCost(me, entropy::BLOCK_4X4, 0, 0, 64, 64, 0, 0, l16_rdo::PARTITION_SPLIT) == 0);
}

TEST_CASE("P3-9a part_depth replay: testDepth over deterministic child-cost trees") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_depth"];
    REQUIRE(rows.size() == 34);
    const l16_rdo::MdRateEstimationContext me = makeRates();
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 60);
        REQUIRE(r[0] == (long long)ci);
        PartCtx ctx;
        std::memset(&ctx, 0, sizeof(ctx));
        PartTree tree;
        std::memset(&tree, 0, sizeof(tree));
        PartScan mds;
        std::memset(&mds, 0, sizeof(mds));
        PartBlk blks[48];
        std::memset(blks, 0, sizeof(blks));
        PartFixture fx;
        fx.encBase = (std::uint64_t)r[36];
        fx.encStep = (std::uint64_t)r[37];
        fx.seed = (std::uint32_t)r[35];
        fx.redundantRet = (int)r[38];
        // do_md_recon: recompute through the landed l16 twin from the row's
        // mdrecon flag bits, and pin the emitted value.
        const int flags = (int)r[39];
        const std::uint8_t dmr = l16_rdo::doMdRecon(
            (flags >> 2) & 1, flags & 1, (flags >> 4) & 1, (unsigned)r[23], r[22] != 0, (flags >> 3) & 1,
            (flags >> 5) & 1, (flags >> 6) & 1, (flags >> 7) & 1, (flags >> 8) & 1, (flags >> 9) & 1,
            (flags >> 10) & 1, (flags >> 1) & 1);
        INFO("part_depth case " << ci << " bsize " << r[1] << " mi " << r[2] << "," << r[3] << " shapes " << r[7]);
        CHECK((long long)dmr == r[40]);
        ctx.md_rate_est_ctx = &me;
        ctx.full_sb_lambda_md[0] = (std::uint32_t)r[18];
        ctx.full_sb_lambda_md[1] = (std::uint32_t)r[19];
        ctx.hbd_md = (std::uint8_t)r[20];
        ctx.encoder_bit_depth = (std::uint8_t)r[21];
        ctx.bypass_encdec = (std::uint8_t)r[22];
        ctx.pd_pass = (std::uint8_t)r[23];
        ctx.do_md_recon = dmr;
        ctx.params_status = (std::uint8_t)r[24];
        ctx.allintra = (std::uint8_t)r[25];
        ctx.rtc = (std::uint8_t)r[26];
        ctx.slice_type = (std::uint8_t)r[27];
        ctx.redundant_blk = (std::uint8_t)r[33];
        ctx.copied_neigh_arrays = (std::uint8_t)r[34];
        ctx.mi_rows = (int)r[4];
        ctx.mi_cols = (int)r[5];
        ctx.md_blk_arr_nsq = blks;
        ctx.md_blk_arr_count = 48;
        ctx.geom.bsize = static_cast<entropy::BlockSize>(r[1]);
        ctx.geom.sq_size = (std::uint8_t)l16_rdo::miSizeWide[r[1]];
        ctx.geom.bwidth = (std::uint8_t)entropy::blockSizeWide[r[1]];
        ctx.geom.bheight = (std::uint8_t)entropy::blockSizeHigh[r[1]];
        ctx.blk_geom = &ctx.geom;
        ctx.cb.user = &fx;
        ctx.cb.resetParams = cbResetParams;
        ctx.cb.initBlock = cbInitBlock;
        ctx.cb.skipProcessingNsq = cbSkipProcessingNsq;
        ctx.cb.fasterMdSettingsNsq = cbFasterMdSettingsNsq;
        ctx.cb.updateRedundant = cbUpdateRedundant;
        ctx.cb.encodeBlock = cbEncodeBlock;
        ctx.cb.updateAllNeighbourArrays = cbUpdateAllNeighbourArrays;
        ctx.cb.copyNeighbourArrays = cbCopyNeighbourArrays;
        tree.bsize = static_cast<entropy::BlockSize>(r[1]);
        tree.mi_row = (int)r[2];
        tree.mi_col = (int)r[3];
        tree.partition = static_cast<l16_rdo::PartitionType>(r[30]);
        tree.rdc_valid = (std::uint8_t)r[28];
        tree.rdc_rd_cost = (std::int64_t)r[29];
        tree.left_part_ctx = (std::uint8_t)r[31];
        tree.above_part_ctx = (std::uint8_t)r[32];
        mds.mds_idx = (std::uint32_t)r[6];
        mds.bsize = static_cast<entropy::BlockSize>(r[1]);
        mds.tot_shapes = (std::uint8_t)r[7];
        for (int k = 0; k < 8; ++k) mds.shapes[k] = (pipeline::Part)r[8 + k];
        mds.is_child = (std::uint8_t)r[16];
        mds.split_flag = (std::uint8_t)r[17];
        // blk_ptr = block_data[shape][nsi] is assigned by testDepth; the
        // fixture init/encode callbacks resolve the block by blk_idx.
        const bool ret = mdp::testDepth(&ctx, &mds, &tree, (int)r[2], (int)r[3]);
        std::uint64_t costDigest = 14695981039346656037ULL;
        for (int i = 0; i < 48; ++i) fnvValue(&costDigest, blks[i].cost);
        long long testedMask = 0;
        for (int s = 0; s < 9; ++s)
            for (int k = 0; k < 4; ++k)
                if (tree.tested_blk[s][k]) testedMask |= (1LL << (s * 4 + k));
        CHECK((ret ? 1 : 0) == r[41]);
        CHECK((long long)tree.partition == r[42]);
        CHECK((long long)tree.rdc_valid == r[43]);
        CHECK((long long)tree.rdc_rd_cost == r[44]);
        CHECK((long long)ctx.params_status == r[45]);
        CHECK((long long)ctx.copied_neigh_arrays == r[46]);
        CHECK((long long)fx.sigArm == r[47]);
        CHECK((long long)fx.counters[7] == r[48]);
        CHECK((long long)fx.callDigest == r[49]);
        CHECK((long long)fx.encodeDigest == r[50]);
        CHECK((long long)costDigest == r[51]);
        CHECK(testedMask == r[52]);
        CHECK((long long)fx.counters[0] == r[53]);
        CHECK((long long)fx.counters[1] == r[54]);
        CHECK((long long)fx.counters[2] == r[55]);
        CHECK((long long)fx.counters[3] == r[56]);
        CHECK((long long)fx.counters[4] == r[57]);
        CHECK((long long)fx.counters[5] == r[58]);
        CHECK((long long)fx.counters[6] == r[59]);
    }
}

TEST_CASE("P3-9a partition search discriminators: tie, mid-shape break, lambda fold, boundaries") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_depth"];
    REQUIRE(rows.size() == 34);
    // Row 30: parent rdc valid with cost == the SQ shape's RD cost and
    // parent partition HORZ: strict-< keeps the parent (partition 1, cost
    // 2117) instead of replacing it with the equal-cost PARTITION_NONE.
    CHECK(rows[30][30] == PART_H);
    CHECK(rows[30][29] == 2117);
    CHECK(rows[30][42] == PART_H);
    CHECK(rows[30][44] == 2117);
    CHECK(rows[30][52] == 1);
    // Row 31: H shape (2 blocks) breaks after nsi 1 when the accumulated
    // part_cost reaches the parent: tested H[0] and H[1] (0x30) but only
    // nsi 0 reached the neighbour update.
    CHECK(rows[31][52] == 0x30);
    CHECK(rows[31][58] == 1);
    CHECK(rows[31][42] == PART_N);
    CHECK(rows[31][44] == 3000);
    // Rows 32/33: parent cost 2000 between the 8-bit (1875) and 10-bit
    // (2750) RD costs of the SQ shape: do_md_recon 1 -> 10-bit lambda ->
    // parent kept; do_md_recon 0 -> 8-bit lambda -> shape wins.
    CHECK(rows[32][40] == 1);
    CHECK(rows[32][44] == 2000);
    CHECK(rows[33][40] == 0);
    CHECK(rows[33][44] == 1875);
    // Row 7: both bounds out -> nothing tested, return 0.
    CHECK(rows[7][52] == 0);
    CHECK(rows[7][41] == 0);
}
