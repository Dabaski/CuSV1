// P3-9b: compiled-SVT replay for the recursive partition tree
// (product_coding_loop.c:10944-10991 svt_aom_pick_partition, :10699-10786
// test_split_partition, :676-689 md_update_all_neighbour_arrays_multiple,
// :10279-10295 get_skip_processing_nsq_block + its four arms, :10297-10325
// eval_sub_depth_skip_cond1).
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 18 tag part_tree (39
// rows; golden_p3rd; svt_p3rd_gen.c verbatim extracts; see extract_p3rd.ps1 /
// p3rd_shims.h / main_p3rd.c). The deterministic fixture below mirrors
// main_p3rd.c pt_build / pt_emit: a flat 3-level tree (root -> 4 children ->
// 16 grandchildren, 21 nodes, mds_idx = node * 32), the child-cost formula
//   cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11
//                                 + seed*13) % 11) + depth_bias * depth
// (clamped at 0), the deterministic total_rate / full_dist / block_mi.mode /
// block_has_coeff / cnt_nz_coeff fill, the leaf_partition_na ring pattern and
// the record-only walls. The NSQ skip family and md_update_all_neighbour_
// arrays_multiple are the real ported code: the replay binds
// PartCallbacks::skipProcessingNsq to mdp::getSkipProcessingNsqBlock (the
// bridge to the landed mdc family) and PartCallbacks::updateAllNeighbourArrays
// to the single-block record wall the ported multiple calls.
//
// Named oracle deviations: the partition rate tables and child costs are
// deterministic fixtures (the real default-CDF-derived rate family is pinned
// by the l16 rate_est / P3-7a tests and wired by P3-10); the single-block
// wall md_update_all_neighbour_arrays and the walls faster_md_settings_nsq /
// update_redundant / svt_aom_copy_neighbour_arrays are record-only here; the
// 64-entry blk_geom table is folded to the current node's square geometry;
// update_redundant is the record stub (returns the row's redundant_ret for
// every shape, including SQ).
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
// families (and only those are read by the Section 18 rows).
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

constexpr int kNodes = 21;
constexpr int kStride = 32;
constexpr int kBlks = kNodes * kStride;

struct PtFixture {
    PartTree nodes[kNodes];
    PartScan mds[kNodes];
    PartBlk blks[kBlks];
    std::uint64_t encBase = 0;
    std::uint64_t encStep = 0;
    long long depthBias = 0;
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
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->sigArm = arm;
    fx->counters[7]++;
    fnvRec(&fx->callDigest, 1, (std::uint64_t)arm, 0, 0, 0, 0);
}
void cbInitBlock(void* user, PartCtx* ctx, PartTree* tree, int mi_row, int mi_col, pipeline::Part shape,
                 std::uint32_t blk_idx_mds) {
    (void)tree;
    PtFixture* fx = static_cast<PtFixture*>(user);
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
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->counters[2]++;
    fnvRec(&fx->callDigest, 3, (std::uint64_t)shape, (std::uint64_t)nsi, 0, 0, 0);
    // The reference reads ctx->shape (set by init_block_data); the replay sets
    // it from the callback argument as well so the bridge is shape-explicit.
    ctx->shape = static_cast<std::uint8_t>(shape);
    return mdp::getSkipProcessingNsqBlock(ctx, tree, mds) ? 1 : 0;
}
void cbFasterMdSettingsNsq(void* user, PartCtx* ctx, const PartTree* tree, bool is_child) {
    (void)ctx; (void)tree;
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->counters[3]++;
    fnvRec(&fx->callDigest, 4, is_child ? 1u : 0u, 0, 0, 0, 0);
}
int cbUpdateRedundant(void* user, PartCtx* ctx, PartTree* tree, std::uint32_t nsi) {
    (void)ctx; (void)tree;
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->counters[4]++;
    fnvRec(&fx->callDigest, 5, (std::uint64_t)nsi, (std::uint64_t)fx->redundantRet, 0, 0, 0);
    return fx->redundantRet;
}
void cbEncodeBlock(void* user, PartCtx* ctx, PartTree* tree, const PartScan* mds, int mi_row, int mi_col,
                   pipeline::Part shape, std::uint32_t nsi, std::uint32_t blk_idx_mds) {
    (void)tree; (void)nsi;
    PtFixture* fx = static_cast<PtFixture*>(user);
    const int mi_row_ctx = (int)(ctx->blk_org_y >> 2);
    const int mi_col_ctx = (int)(ctx->blk_org_x >> 2);
    const int shape_ctx = (int)ctx->shape;
    const std::uint32_t blk_idx_ctx = (std::uint32_t)(ctx->blk_ptr - ctx->md_blk_arr_nsq);
    const bool agree = mi_row_ctx == mi_row && mi_col_ctx == mi_col && shape_ctx == (int)shape &&
                       blk_idx_ctx == blk_idx_mds;
    const int node = (int)(mds->mds_idx / kStride);
    const int depth = node == 0 ? 0 : (node <= 4 ? 1 : 2);
    const std::int64_t h = (std::int64_t)blk_idx_ctx * 3 + shape_ctx * 5 + mi_row_ctx * 7 + mi_col_ctx * 11 +
                           (std::int64_t)fx->seed * 13;
    std::int64_t cost = (std::int64_t)fx->encBase + (std::int64_t)fx->encStep * (h % 11) + fx->depthBias * depth;
    if (cost < 0) cost = 0;
    PartBlk* blk = &ctx->md_blk_arr_nsq[blk_idx_ctx];
    blk->cost = (std::uint64_t)cost;
    blk->total_rate = (std::uint64_t)((blk_idx_ctx * 7 + shape_ctx * 3 + (int)fx->seed * 5) % 1000);
    blk->full_dist = (std::uint64_t)((blk_idx_ctx * 11 + shape_ctx * 5 + (int)fx->seed * 3) % 5000);
    blk->mode = (l16_rdo::PredictionMode)((blk_idx_ctx + shape_ctx + (int)fx->seed) % 13);
    blk->block_has_coeff = static_cast<std::uint8_t>(((int)blk_idx_ctx + shape_ctx) & 1);
    blk->cnt_nz_coeff = static_cast<std::uint16_t>((blk_idx_ctx * 5 + (std::uint32_t)shape_ctx * 7 + 13) & 0xFF);
    fx->counters[1]++;
    fnvRec(&fx->encodeDigest, (std::uint64_t)blk_idx_ctx, (std::uint64_t)shape_ctx, (std::uint64_t)mi_row_ctx,
           (std::uint64_t)mi_col_ctx, (std::uint64_t)cost, agree ? 0u : 1u);
    fnvRec(&fx->callDigest, agree ? 6u : 0x606u, (std::uint64_t)blk_idx_ctx, (std::uint64_t)shape_ctx,
           (std::uint64_t)mi_row_ctx, (std::uint64_t)mi_col_ctx, (std::uint64_t)cost);
}
void cbUpdateAllNeighbourArrays(void* user, PartCtx* ctx, PartTree* tree, pipeline::Part shape, std::uint32_t nsi) {
    (void)ctx; (void)tree;
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->counters[5]++;
    fnvRec(&fx->callDigest, 7, (std::uint64_t)shape, (std::uint64_t)nsi, 0, 0, 0);
}
void cbCopyNeighbourArrays(void* user, PartCtx* ctx, PartTree* tree, std::uint32_t src_idx, std::uint32_t dst_idx,
                           entropy::BlockSize bsize, int mi_row, int mi_col) {
    (void)ctx; (void)tree;
    PtFixture* fx = static_cast<PtFixture*>(user);
    fx->counters[6]++;
    fnvRec(&fx->callDigest, 8, (std::uint64_t)src_idx, (std::uint64_t)dst_idx, (std::uint64_t)bsize,
           (std::uint64_t)mi_row, (std::uint64_t)mi_col);
}

// Mirror of main_p3rd.c pt_build: the flat 3-level tree.
void buildTree(PtFixture* fx, int root_bsize, int root_mi_row, int root_mi_col, int root_tot, const int* root_shapes,
               int child_tot, const int* child_shapes, int leaf_tot, const int* leaf_shapes, int root_split,
               int child_split) {
    std::memset(fx->nodes, 0, sizeof(fx->nodes));
    std::memset(fx->mds, 0, sizeof(fx->mds));
    std::memset(fx->blks, 0, sizeof(fx->blks));
    const int bsize_lvl[3] = {
        root_bsize,
        (int)pipeline::getPartitionSubsize((entropy::BlockSize)root_bsize, entropy::PARTITION_SPLIT),
        (int)pipeline::getPartitionSubsize(
            (entropy::BlockSize)pipeline::getPartitionSubsize((entropy::BlockSize)root_bsize, entropy::PARTITION_SPLIT),
            entropy::PARTITION_SPLIT)};
    const int step0 = l16_rdo::miSizeWide[bsize_lvl[0]] / 2;
    const int step1 = l16_rdo::miSizeWide[bsize_lvl[1]] / 2;
    for (int n = 0; n < kNodes; ++n) {
        int depth, bsize, mi_row, mi_col, index, parent;
        if (n == 0) {
            depth = 0; bsize = bsize_lvl[0]; mi_row = root_mi_row; mi_col = root_mi_col; index = 0; parent = -1;
        } else if (n <= 4) {
            const int i = n - 1;
            depth = 1; bsize = bsize_lvl[1]; index = i; parent = 0;
            mi_row = root_mi_row + (i >> 1) * step0;
            mi_col = root_mi_col + (i & 1) * step0;
        } else {
            const int i = (n - 5) / 4, j = (n - 5) % 4;
            depth = 2; bsize = bsize_lvl[2]; index = j; parent = 1 + i;
            mi_row = root_mi_row + (i >> 1) * step0 + (j >> 1) * step1;
            mi_col = root_mi_col + (i & 1) * step0 + (j & 1) * step1;
        }
        fx->nodes[n].bsize = (entropy::BlockSize)bsize;
        fx->nodes[n].mi_row = mi_row;
        fx->nodes[n].mi_col = mi_col;
        fx->nodes[n].index = index;
        fx->nodes[n].parent = parent >= 0 ? &fx->nodes[parent] : nullptr;
        fx->nodes[n].partition = l16_rdo::PARTITION_NONE;
        fx->nodes[n].rdc_valid = 0;
        fx->nodes[n].rdc_rd_cost = 0;
        fx->nodes[n].left_part_ctx = 0;
        fx->nodes[n].above_part_ctx = 0;
        fx->mds[n].bsize = (entropy::BlockSize)bsize;
        fx->mds[n].mds_idx = (std::uint32_t)(n * kStride);
        fx->mds[n].index = index;
        fx->mds[n].is_child = depth > 0 ? 1 : 0;
        fx->mds[n].split_flag = (depth == 0) ? (root_split != 0 ? 1 : 0) : (depth == 1 ? (child_split != 0 ? 1 : 0) : 0);
        if (depth == 0) {
            fx->mds[n].tot_shapes = (std::uint8_t)root_tot;
            for (int k = 0; k < root_tot; ++k) fx->mds[n].shapes[k] = (pipeline::Part)root_shapes[k];
        } else if (depth == 1) {
            fx->mds[n].tot_shapes = (std::uint8_t)child_tot;
            for (int k = 0; k < child_tot; ++k) fx->mds[n].shapes[k] = (pipeline::Part)child_shapes[k];
        } else {
            fx->mds[n].tot_shapes = (std::uint8_t)leaf_tot;
            for (int k = 0; k < leaf_tot; ++k) fx->mds[n].shapes[k] = (pipeline::Part)leaf_shapes[k];
        }
    }
    for (int n = 0; n < kNodes; ++n) {
        if (fx->mds[n].split_flag) {
            if (n == 0) {
                for (int i = 0; i < 4; ++i) {
                    fx->mds[0].split[i] = &fx->mds[1 + i];
                    fx->nodes[0].split[i] = &fx->nodes[1 + i];
                }
            } else if (n <= 4) {
                const int i = n - 1;
                for (int j = 0; j < 4; ++j) {
                    const int child = 5 + i * 4 + j;
                    fx->mds[n].split[j] = &fx->mds[child];
                    fx->nodes[n].split[j] = &fx->nodes[child];
                }
            }
        }
    }
}

}  // namespace

TEST_CASE("P3-9b part_tree replay: pickPartition over the deterministic flat tree") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_tree"];
    REQUIRE(rows.size() == 42);
    const l16_rdo::MdRateEstimationContext me = makeRates();
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 142);
        REQUIRE(r[0] == (long long)ci);
        PtFixture fx;
        fx.encBase = (std::uint64_t)r[75];
        fx.encStep = (std::uint64_t)r[76];
        fx.depthBias = (long long)r[77];
        fx.seed = (std::uint32_t)r[74];
        fx.redundantRet = (int)r[73];
        int root_shapes[8], child_shapes[8], leaf_shapes[8];
        for (int k = 0; k < 8; ++k) {
            root_shapes[k] = (int)r[7 + k];
            child_shapes[k] = (int)r[16 + k];
            leaf_shapes[k] = (int)r[25 + k];
        }
        buildTree(&fx, (int)r[1], (int)r[2], (int)r[3], (int)r[6], root_shapes, (int)r[15], child_shapes, (int)r[24],
                  leaf_shapes, (int)r[33], (int)r[34]);
        PartCtx ctx;
        std::memset(&ctx, 0, sizeof(ctx));
        const int flags = (int)r[78];
        const std::uint8_t dmr = l16_rdo::doMdRecon(
            (flags >> 2) & 1, flags & 1, (flags >> 4) & 1, (unsigned)r[40], r[39] != 0, (flags >> 3) & 1,
            (flags >> 5) & 1, (flags >> 6) & 1, (flags >> 7) & 1, (flags >> 8) & 1, (flags >> 9) & 1,
            (flags >> 10) & 1, (flags >> 1) & 1);
        INFO("part_tree case " << ci << " root_bsize " << r[1] << " root " << r[2] << "," << r[3] << " rows/cols "
                               << r[4] << "/" << r[5]);
        CHECK((long long)dmr == r[79]);
        ctx.md_rate_est_ctx = &me;
        ctx.full_sb_lambda_md[0] = (std::uint32_t)r[35];
        ctx.full_sb_lambda_md[1] = (std::uint32_t)r[36];
        ctx.full_lambda_md[0] = (std::uint32_t)r[35];
        ctx.full_lambda_md[1] = (std::uint32_t)r[36];
        ctx.hbd_md = (std::uint8_t)r[37];
        ctx.encoder_bit_depth = (std::uint8_t)r[38];
        ctx.bypass_encdec = (std::uint8_t)r[39];
        ctx.pd_pass = (std::uint8_t)r[40];
        ctx.do_md_recon = dmr;
        ctx.allintra = (std::uint8_t)r[41];
        ctx.rtc = (std::uint8_t)r[42];
        ctx.slice_type = (std::uint8_t)r[43];
        ctx.use_accurate_part_ctx = (std::uint8_t)r[44];
        ctx.parent_cost_bias = (std::uint32_t)r[45];
        ctx.depth_split_cost_th = (std::uint16_t)r[46];
        ctx.depth_early_exit_th = (std::uint16_t)r[47];
        ctx.skip_sub_depth.enabled = (std::uint8_t)r[48];
        ctx.skip_sub_depth.max_size = (std::uint8_t)r[49];
        ctx.skip_sub_depth.quad_deviation_th = (int)r[50];
        ctx.skip_sub_depth.coeff_perc = (std::uint8_t)r[51];
        for (int i = 0; i < 4; ++i) ctx.rec_dist_per_quadrant[i] = (std::uint64_t)r[52 + i];
        ctx.nsq.enabled = 1;
        ctx.nsq.sq_weight = (std::uint32_t)r[63];
        ctx.nsq.hv_weight = (std::uint32_t)r[64];
        ctx.nsq.max_part0_to_part1_dev = (std::uint32_t)r[62];
        ctx.nsq.nsq_split_cost_th = (std::uint32_t)r[56];
        ctx.nsq.lower_depth_split_cost_th = (std::uint32_t)r[60];
        ctx.nsq.H_vs_V_split_rate_th = (std::uint32_t)r[58];
        ctx.nsq.non_HV_split_rate_th = (std::uint32_t)r[59];
        ctx.nsq.rate_th_offset_lte16 = (std::uint32_t)r[57];
        ctx.nsq.component_multiple_th = (std::uint32_t)r[61];
        ctx.nsq.sub_depth_block_lvl = (std::uint8_t)r[65];
        ctx.nsq_psq_txs.enabled = (std::uint8_t)r[66];
        ctx.nsq_psq_txs.hv_to_sq_th = (std::uint32_t)r[67];
        ctx.nsq_psq_txs.h_to_v_th = (std::uint32_t)r[68];
        ctx.min_nz_h = (std::uint16_t)r[69];
        ctx.min_nz_v = (std::uint16_t)r[70];
        ctx.copied_neigh_arrays = (std::uint8_t)r[71];
        ctx.redundant_blk = (std::uint8_t)r[72];
        ctx.mi_rows = (int)r[4];
        ctx.mi_cols = (int)r[5];
        ctx.md_blk_arr_nsq = fx.blks;
        ctx.md_blk_arr_count = kBlks;
        ctx.geom.bsize = static_cast<entropy::BlockSize>(r[1]);
        ctx.geom.sq_size = (std::uint8_t)entropy::blockSizeWide[r[1]];
        ctx.geom.bwidth = (std::uint8_t)entropy::blockSizeWide[r[1]];
        ctx.geom.bheight = (std::uint8_t)entropy::blockSizeHigh[r[1]];
        ctx.blk_geom = &ctx.geom;
        // Row 40 deliberately probes the bottom-boundary origin (mi_row ==
        // mi_rows == 64), so the 4-px neighbour lookup addresses index 64.
        // The reference unit ctor allocates one entry per MI row, but this
        // fixture is a context ring that must stay addressable for that
        // boundary check; extend the same periodic pattern past 64.
        std::uint8_t leftArr[128], topArr[128];
        for (int i = 0; i < 128; ++i) {
            leftArr[i] = (std::uint8_t)(i & 0x3F);
            topArr[i] = (std::uint8_t)((i * 3 + 1) & 0x3F);
        }
        NeighborArrayUnit na;
        std::memset(&na, 0, sizeof(na));
        na.left_array = leftArr;
        na.top_array = topArr;
        ctx.leaf_partition_na = &na;
        ctx.cb.user = &fx;
        ctx.cb.resetParams = cbResetParams;
        ctx.cb.initBlock = cbInitBlock;
        ctx.cb.skipProcessingNsq = cbSkipProcessingNsq;
        ctx.cb.fasterMdSettingsNsq = cbFasterMdSettingsNsq;
        ctx.cb.updateRedundant = cbUpdateRedundant;
        ctx.cb.encodeBlock = cbEncodeBlock;
        ctx.cb.updateAllNeighbourArrays = cbUpdateAllNeighbourArrays;
        ctx.cb.copyNeighbourArrays = cbCopyNeighbourArrays;
        const bool ret = mdp::pickPartition(&ctx, &fx.mds[0], &fx.nodes[0], (int)r[2], (int)r[3]);
        std::uint64_t costDigest = 14695981039346656037ULL;
        for (int i = 0; i < kBlks; ++i) fnvValue(&costDigest, fx.blks[i].cost);
        std::uint64_t testedDigest = 14695981039346656037ULL;
        long long nodeValidMask = 0;
        for (int n = 0; n < kNodes; ++n) {
            if (fx.nodes[n].rdc_valid) nodeValidMask |= (1LL << n);
            for (int s = 0; s < 9; ++s)
                for (int k = 0; k < 4; ++k) fnvValue(&testedDigest, fx.nodes[n].tested_blk[s][k] ? 1u : 0u);
        }
        CHECK((ret ? 1 : 0) == r[80]);
        CHECK((long long)fx.nodes[0].partition == r[81]);
        CHECK((long long)fx.nodes[0].rdc_valid == r[82]);
        CHECK((long long)fx.nodes[0].rdc_rd_cost == r[83]);
        for (int n = 0; n < kNodes; ++n) {
            CHECK((long long)fx.nodes[n].partition == r[84 + n]);
            CHECK((long long)fx.nodes[n].rdc_rd_cost == r[105 + n]);
        }
        CHECK(nodeValidMask == r[126]);
        CHECK((long long)testedDigest == r[127]);
        CHECK((long long)costDigest == r[128]);
        CHECK((long long)fx.callDigest == r[129]);
        CHECK((long long)fx.encodeDigest == r[130]);
        CHECK((long long)ctx.copied_neigh_arrays == r[131]);
        CHECK((long long)ctx.params_status == r[132]);
        CHECK((long long)fx.sigArm == r[133]);
        for (int i = 0; i < 8; ++i) CHECK((long long)fx.counters[i] == r[134 + i]);
    }
}

TEST_CASE("P3-9b partition tree discriminators: split arms, bias, boundary, NSQ gates") {
    REQUIRE(gLoaded);
    const auto& rows = gRows.byTag["part_tree"];
    REQUIRE(rows.size() == 42);
    // Row 0: parent kept (children cost more); row 1: split wins.
    CHECK(rows[0][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[0][83] == 6117);
    CHECK(rows[1][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[1][83] == 4802);
    CHECK(rows[1][134 + 6] == 6);  // 6 copy calls: save/restore in the tree
    // Row 2: split wins with grandchildren; split[3] is SPLIT -> no extra
    // array_update_part multiple (update 12 vs 10).
    CHECK(rows[2][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[2][134 + 5] == 12);
    // Rows 3-5: boundary rows (1 / 2 / 2 quadrants in bounds).
    CHECK(rows[3][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[3][83] == 955);
    CHECK(rows[4][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[5][81] == l16_rdo::PARTITION_SPLIT);
    // Rows 6/7: parent_cost_bias 900 keeps the parent at the near-tie; 1100
    // lets the split win.
    CHECK(rows[6][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[6][83] == 6117);
    CHECK(rows[7][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[7][83] == 6018);
    // Rows 8/9: use_accurate_part_ctx 0 (split rate *= 2) keeps the parent;
    // 1 lets the split win.
    CHECK(rows[8][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[9][81] == l16_rdo::PARTITION_SPLIT);
    // Rows 10/11: depth early exit at i=0 (only the root depth runs: encode 3)
    // and at i=1 (quadrant 0 runs: encode 8).
    CHECK(rows[10][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[10][134 + 1] == 3);
    CHECK(rows[11][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[11][134 + 1] == 8);
    // Rows 12-14: eval_sub_depth_skip_cond1 clears split_flag (parent kept,
    // encode 3); high quadrant deviation or max_size 32 lets the split run.
    CHECK(rows[12][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[12][134 + 1] == 3);
    CHECK(rows[13][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[14][81] == l16_rdo::PARTITION_SPLIT);
    // Rows 15-22: NSQ ctrl arms (encode counts pin which shapes were skipped).
    CHECK(rows[15][134 + 1] == 1);  // nsq_split_cost_th: only N
    CHECK(rows[16][134 + 1] == 2);  // H_vs_V=100: H tested, V skipped
    CHECK(rows[17][134 + 1] == 1);  // H_vs_V=102: H and V skipped
    CHECK(rows[18][134 + 1] == 1);  // non_HV: HA skipped
    CHECK(rows[19][134 + 1] == 1);  // lower_depth_split_cost_th (split_flag=1): H skipped
    CHECK(rows[20][134 + 1] == 1);  // component_multiple_th: H skipped
    CHECK(rows[21][134 + 1] == 1);  // max_part0_to_part1_dev flat: H skipped
    CHECK(rows[22][134 + 1] == 3);  // max_part0_to_part1_dev asymmetric: H0+H1 tested
    // Rows 23/24/37/38: shapes arm (sq_weight / hv_weight / H4 offset).
    CHECK(rows[23][134 + 1] == 5);  // sq_weight=50: HA skipped
    CHECK(rows[24][134 + 1] == 5);  // hv_weight=90: HA skipped
    CHECK(rows[37][134 + 1] == 6);  // sq_weight=300: HA tested
    CHECK(rows[38][134 + 1] == 5);  // H4 skipped with conservative offset
    // Rows 25-27: sq_txs arm.
    CHECK(rows[25][134 + 1] == 1);  // h_to_v_th=10: H skipped
    CHECK(rows[26][134 + 1] == 2);  // h_to_v_th=50: H tested
    CHECK(rows[27][134 + 1] == 1);  // min_nz 10/10: H skipped
    // Row 28: pick_partition's copied_neigh_arrays && split_flag restore arm
    // (copy 10 = 4 root + 6 children); row 29: copied_neigh_init=1 with
    // split_flag=0 -> 3 test_depth restores, no pick_partition restore.
    CHECK(rows[28][81] == l16_rdo::PARTITION_SPLIT);
    CHECK(rows[28][134 + 6] == 10);
    CHECK(rows[29][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[29][134 + 6] == 3);
    // Rows 30/31: 10-bit-at-MDS3 lambda fold (do_md_recon 1 -> lam10 2000 vs
    // lam8 1000): same tree, different root cost.
    CHECK(rows[30][79] == 1);
    CHECK(rows[30][83] == 9473);
    CHECK(rows[31][79] == 1);
    CHECK(rows[31][83] == 4802);
    // Row 32: root tot_shapes=0 (rdc invalid) + split -> split wins.
    CHECK(rows[32][81] == l16_rdo::PARTITION_SPLIT);
    // Row 33: child invalid -> test_split_partition false, root rdc valid ->
    // multiple on root (update 1).
    CHECK(rows[33][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[33][134 + 5] == 1);
    // Row 34: root split_flag=0, index 0 < 3 -> multiple on root.
    CHECK(rows[34][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[34][134 + 5] == 1);
    // Rows 35/36: redundant_blk gate (ret 1 -> encode 0, N0 cost 0 -> 1117;
    // ret 0 -> encode 2).
    CHECK(rows[35][83] == 1117);
    CHECK(rows[35][134 + 1] == 0);
    CHECK(rows[36][83] == 6117);
    CHECK(rows[36][134 + 1] == 2);
    // Row 39: bottom-boundary H-only shape (shape_block_cnt 2 -> 1): only H0
    // tested; multiple on root updates H0 only (update 1, not 2).
    CHECK(rows[39][81] == l16_rdo::PARTITION_HORZ);
    CHECK(rows[39][134 + 5] == 1);
    // Row 40: root origin at mi_row == mi_rows: test_depth tests only H (the
    // boundary arm); test_split_partition's out-of-bounds guard returns false
    // -> multiple on root (update 1, partition H, not SPLIT).
    CHECK(rows[40][81] == l16_rdo::PARTITION_HORZ);
    CHECK(rows[40][134 + 5] == 1);
    // Row 41: root origin (8,8) -> update_part_neighs yields 64x64 bsl-3
    // context bits left=1, above=1 (ctx 15): N rate 665 -> root cost 6309
    // (without the neighbour read the ctx would be 12 -> 6127).
    CHECK(rows[41][81] == l16_rdo::PARTITION_NONE);
    CHECK(rows[41][83] == 6309);
}
