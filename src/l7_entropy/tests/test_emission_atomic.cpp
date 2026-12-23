// A5 atomic emission-driver spans (entropy_coding.c:5423-5551 (svt_aom_
// write_modes_sb) and :4932-5418 (write_modes_b)) - the SB-walk + block-emission
// atomic spans. Structural dispatch assertions: the guard, the restoration block,
// the partition encode, and the per-partition switch dispatch are verified by a
// counting block driver + a restoration-plan probe. The composed l6 walk is the
// LIVE path; this is the parity/ledger port.
#include <doctest.h>

#include <cstring>
#include <cstdint>
#include <vector>

#include "emission_atomic.h"

namespace {

entropy::AomWriter makeWriter(unsigned char* buf) {
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    return w;
}

struct Probe {
    int calls = 0;
    std::vector<int> leafRows;
    std::vector<int> leafCols;
    std::vector<entropy::BlockSize> leafBsizes;
    static void driver(void* user, int leaf_index, entropy::BlockSize bsize, int mi_row, int mi_col) {
        auto* self = static_cast<Probe*>(user);
        self->calls++;
        (void)leaf_index;
        self->leafRows.push_back(mi_row);
        self->leafCols.push_back(mi_col);
        self->leafBsizes.push_back(bsize);
    }
};

}  // namespace

// Guard (entropy_coding.c:5426-5428): mi_row >= mi_rows || mi_col >= mi_cols
// returns early - no restoration, no partition symbol, no block emission.
TEST_CASE("writeModesSb: the off-frame guard returns early (entropy_coding.c:5426-5428)") {
    Probe probe;
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);

    entropy::SbSubTree tree{};
    tree.bsize = entropy::BLOCK_16X16;
    tree.partition = entropy::PARTITION_NONE;

    entropy::WriteModesSbWalls walls{};
    walls.mi_rows = 16;
    walls.mi_cols = 16;
    walls.aligned_width = 64;
    walls.aligned_height = 64;
    walls.partition_context_above = new std::uint8_t[256];
    std::memset(walls.partition_context_above, 0, 256);
    walls.partition_context_left = new std::uint8_t[256];
    std::memset(walls.partition_context_left, 0, 256);
    walls.frame_context = &fc;
    walls.ec_writer = &w;
    walls.write_modes_b = &Probe::driver;
    walls.block_user = &probe;

    entropy::writeModesSb(walls, tree, 16, 0);   // mi_row out of range
    CHECK_EQ(probe.calls, 0);
    CHECK_EQ(w.pos, 0);

    entropy::writeModesSb(walls, tree, 0, 16);   // mi_col out of range
    CHECK_EQ(probe.calls, 0);
    CHECK_EQ(w.pos, 0);

    delete[] walls.partition_context_above; delete[] walls.partition_context_left;
}

// Partition encode (entropy_coding.c:5465-5472 + encode_partition_av1:932):
// bsize >= BLOCK_8X8 writes the partition symbol.
TEST_CASE("writeModesSb: the partition symbol is written for bsize >= 8x8 (entropy_coding.c:5440-5472)") {
    Probe probe;
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);

    entropy::SbSubTree tree{};
    tree.bsize = entropy::BLOCK_16X16;
    tree.partition = entropy::PARTITION_NONE;

    entropy::WriteModesSbWalls walls{};
    walls.mi_rows = 16;
    walls.mi_cols = 16;
    walls.aligned_width = 128;
    walls.aligned_height = 128;
    walls.partition_context_above = new std::uint8_t[256];
    std::memset(walls.partition_context_above, 0, 256);
    walls.partition_context_left = new std::uint8_t[256];
    std::memset(walls.partition_context_left, 0, 256);
    walls.frame_context = &fc;
    walls.ec_writer = &w;
    walls.write_modes_b = &Probe::driver;
    walls.block_user = &probe;

    // Copy the default partition-cdf row for the block's context before the
    // write; the symbol write adapts it (allow_update_cdf = 1).
    // ctx = (left*2 + above) + bsl * PARTITION_PLOFFSET; above/left = 0 here
    // (16x16 block, bsl = 1).
    const int ctx = 0 + 1 * 4;  // PARTITION_PLOFFSET = 4 (definitions.h)

    const int cdfSize = 11;  // CDF_SIZE(EXT_PARTITION_TYPES) = 11
    entropy::AomCdfProb defaultRow[11];
    std::memcpy(defaultRow, fc.partition_cdf[ctx], sizeof(defaultRow));

    entropy::writeModesSb(walls, tree, 0, 0);
    entropy::odEcStopEncode(&w);

    // The partition symbol was written: at least one entry in the context's
    // partition cdf adapted (the default row was not merely flushed).
    bool adapted = false;
    for (int i = 0; i < cdfSize; ++i) {
        if (fc.partition_cdf[ctx][i] != defaultRow[i]) { adapted = true; break; }
    }
    CHECK_EQ(adapted, true);
    CHECK_EQ(probe.calls, 1);  // PARTITION_NONE -> one leaf

    delete[] walls.partition_context_above; delete[] walls.partition_context_left;
}

// Dispatch: the per-partition switch forwards to the block driver with the
// right mi offsets (entropy_coding.c:5477-5547).
TEST_CASE("writeModesSb: the partition switch dispatches per-partition (entropy_coding.c:5477-5547)") {
    // PARTITION_NONE: one leaf at (mi_row, mi_col)
    {
        Probe probe;
        unsigned char buf[128] = {0};
        auto w = makeWriter(buf);
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 0);
        entropy::SbSubTree tree{};
        tree.bsize = entropy::BLOCK_16X16;
        tree.partition = entropy::PARTITION_NONE;
        entropy::WriteModesSbWalls walls{};
        walls.mi_rows = 16;
        walls.mi_cols = 16;
        walls.aligned_width = 128;
        walls.aligned_height = 128;
        walls.partition_context_above = new std::uint8_t[256];
        std::memset(walls.partition_context_above, 0, 256);
        walls.partition_context_left = new std::uint8_t[256];
        std::memset(walls.partition_context_left, 0, 256);
        walls.frame_context = &fc;
        walls.ec_writer = &w;
        walls.write_modes_b = &Probe::driver;
        walls.block_user = &probe;
        entropy::writeModesSb(walls, tree, 2, 3);
        CHECK_EQ(probe.calls, 1);
        CHECK_EQ(probe.leafRows[0], 2);
        CHECK_EQ(probe.leafCols[0], 3);
        delete[] walls.partition_context_above; delete[] walls.partition_context_left;
    }

    // PARTITION_HORZ: the top leaf + the bottom leaf (mi_row + hbs).
    // BLOCK_32X32, bh = 8 mi, hbs = 4; mi_row = 0, mi_rows = 16 -> both in-bounds.
    {
        Probe probe;
        unsigned char buf[128] = {0};
        auto w = makeWriter(buf);
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 0);
        entropy::SbSubTree tree{};
        tree.bsize = entropy::BLOCK_32X32;
        tree.partition = entropy::PARTITION_HORZ;
        entropy::WriteModesSbWalls walls{};
        walls.mi_rows = 16;
        walls.mi_cols = 16;
        walls.aligned_width = 128;
        walls.aligned_height = 128;
        walls.partition_context_above = new std::uint8_t[256];
        std::memset(walls.partition_context_above, 0, 256);
        walls.partition_context_left = new std::uint8_t[256];
        std::memset(walls.partition_context_left, 0, 256);
        walls.frame_context = &fc;
        walls.ec_writer = &w;
        walls.write_modes_b = &Probe::driver;
        walls.block_user = &probe;
        entropy::writeModesSb(walls, tree, 0, 0);
        CHECK_EQ(probe.calls, 2);
        CHECK_EQ(probe.leafRows[0], 0);
        CHECK_EQ(probe.leafRows[1], 4);    // hbs = 4 (32x32 block: 8 mi wide / 2)
        CHECK_EQ(probe.leafCols[0], 0);
        CHECK_EQ(probe.leafCols[1], 0);
        delete[] walls.partition_context_above; delete[] walls.partition_context_left;
    }
}

// Dispatch: PARTITION_SPLIT recurses into the 4 sub-trees (entropy_coding.c:5493-5502).
TEST_CASE("writeModesSb: PARTITION_SPLIT recurses into the sub-trees (entropy_coding.c:5493-5502)") {
    // 4x4 sub-blocks: parent BLOCK_16X16 (bh = 4 mi, hbs = 2), 4 children each
    // BLOCK_8X8 (bh = 2 mi, hbs = 1). mi_row = 0, mi_col = 0, mi_rows = mi_cols = 8.
    entropy::SbSubTree children[4];
    for (int i = 0; i < 4; ++i) {
        children[i].bsize = entropy::BLOCK_8X8;
        children[i].partition = entropy::PARTITION_NONE;
        for (int j = 0; j < 4; ++j) children[i].sub_tree[j] = nullptr;
    }
    entropy::SbSubTree parent{};
    parent.bsize = entropy::BLOCK_16X16;
    parent.partition = entropy::PARTITION_SPLIT;
    for (int i = 0; i < 4; ++i) parent.sub_tree[i] = &children[i];

    Probe probe;
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);
    entropy::WriteModesSbWalls walls{};
    walls.mi_rows = 8;
    walls.mi_cols = 8;
    walls.aligned_width = 64;
    walls.aligned_height = 64;
    walls.partition_context_above = new std::uint8_t[256];
    std::memset(walls.partition_context_above, 0, 256);
    walls.partition_context_left = new std::uint8_t[256];
    std::memset(walls.partition_context_left, 0, 256);
    walls.frame_context = &fc;
    walls.ec_writer = &w;
    walls.write_modes_b = &Probe::driver;
    walls.block_user = &probe;

    entropy::writeModesSb(walls, parent, 0, 0);
    // TL (0,0) + TR (0,2) + BL (2,0) + BR (2,2): 4 leaf calls
    CHECK_EQ(probe.calls, 4);
    CHECK_EQ(probe.leafRows[0], 0);
    CHECK_EQ(probe.leafCols[0], 0);
    CHECK_EQ(probe.leafRows[1], 0);
    CHECK_EQ(probe.leafCols[1], 2);
    CHECK_EQ(probe.leafRows[2], 2);
    CHECK_EQ(probe.leafCols[2], 0);
    CHECK_EQ(probe.leafRows[3], 2);
    CHECK_EQ(probe.leafCols[3], 2);

    delete[] walls.partition_context_above; delete[] walls.partition_context_left;
}

// Restoration block (entropy_coding.c:5440-5463): when a per-plane restoration
// plan exists, the plane's overlapping units are visited in rrow/rcol order and
// the running refs are updated (the recenter memcpy into refs.wiener_info[plane]).
TEST_CASE("writeModesSb: the restoration block visits each plane's overlapping units (entropy_coding.c:5440-5463)") {
    // 4 units (rstride=2 + tile_tl_idx=0: indices 0,1,2,3): plane 0, plan
    // rcol0=0 rcol1=2 rrow0=0 rrow1=2
    entropy::RestorationUnitInfo units[4]{};
    for (int i = 0; i < 4; ++i) {
        units[i].restoration_type = entropy::HD_RESTORE_WIENER;
        units[i].wiener_info.vfilter[0] = static_cast<std::int16_t>(i + 1);
        units[i].wiener_info.vfilter[1] = static_cast<std::int16_t>(-1 - i);
        units[i].wiener_info.hfilter[0] = static_cast<std::int16_t>(i + 3);
    }

    entropy::SbSubTree tree{};
    tree.bsize = entropy::BLOCK_16X16;
    tree.partition = entropy::PARTITION_NONE;

    Probe probe;
    unsigned char buf[256] = {0};
    auto w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);
    entropy::RestorationRunningRefs refs{{}};

    entropy::RestorationPlan plan{};
    plan.rcol0 = 0; plan.rcol1 = 2; plan.rrow0 = 0; plan.rrow1 = 2;
    plan.tile_tl_idx = 0;
    plan.rstride = 2;
    plan.frame_rtype = entropy::HD_RESTORE_WIENER;
    plan.unit_info = units;

    entropy::WriteModesSbWalls walls{};
    walls.mi_rows = 16;
    walls.mi_cols = 16;
    walls.aligned_width = 128;
    walls.aligned_height = 128;
    walls.partition_context_above = new std::uint8_t[256];
    std::memset(walls.partition_context_above, 0, 256);
    walls.partition_context_left = new std::uint8_t[256];
    std::memset(walls.partition_context_left, 0, 256);
    walls.frame_context = &fc;
    walls.ec_writer = &w;
    walls.restoration[0] = &plan;
    walls.restoration_refs[0] = &refs;
    walls.write_modes_b = &Probe::driver;
    walls.block_user = &probe;

    entropy::writeModesSb(walls, tree, 0, 0);
    entropy::odEcStopEncode(&w);
    // the 4 units (0,1,2,3) overlapping the 2-unit block were visited in
    // rrow/rcol order; the running refs received the LAST-visited unit's taps
    // (unit 3: hfilter[0] = 3+3 = 6)
    CHECK(refs.wiener_info[0].hfilter[0] == 6);
    CHECK(probe.calls == 1);

    delete[] walls.partition_context_above; delete[] walls.partition_context_left;
}

// writeModesB (entropy_coding.c:4932-5418): the atomic block emission driver.
// Slice 1: the setup + the I-slice arm's skip/cdef/delta_q composition, and
// the ec_update_neighbors tail.
TEST_CASE("writeModesB: the I-slice arm composes the skip/cdef/delta-q/ec_update_neighbors (entropy_coding.c:4932-5418)") {
    entropy::WriteModesBWalls walls{};
    walls.mi_row = 1;
    walls.mi_col = 2;
    walls.mi_stride = 16;
    walls.mi_rows = 16;
    walls.mi_cols = 16;
    walls.mi_row_start = 0;
    walls.mi_col_start = 0;
    walls.sb_mi_size = 16;
    walls.sb_size = entropy::BLOCK_64X64;
    walls.bsize = entropy::BLOCK_16X16;
    walls.skip_coeff = 1;
    walls.skip_mode = 0;
    walls.mode = entropy::DC_PRED;
    walls.uv_mode = entropy::UV_DC_PRED;
    walls.tx_depth = 0;
    walls.qindex = 100;
    walls.use_intrabc = 0;
    walls.filter_intra_mode = entropy::FILTER_INTRA_MODES;
    walls.segmentation_enabled = 0;
    walls.seg_id_pre_skip = 0;
    walls.segment_id = 0;
    walls.last_active_seg_id = 0;
    walls.delta_q_present = 0;
    walls.delta_q_res = 0;
    walls.prev_qindex = 0;
    walls.allow_screen_content_tools = 0;
    walls.filter_intra_level = 0;
    walls.is_inter = 0;
    walls.tx_mode_select = 0;

    // stateful cdef wall
    struct CdefState { int count = 0; int miX = -1; int miY = -1; int skip = -1; };
    CdefState cdefState{};
    walls.write_cdef = [](void* user, entropy::AomWriter*, int mi_x, int mi_y, int skip) {
        auto* state = static_cast<CdefState*>(user);
        state->count++;
        state->miX = mi_x;
        state->miY = mi_y;
        state->skip = skip;
    };
    walls.cdef_user = &cdefState;

    // sample frame context + writer
    unsigned char buf[128] = {0};
    entropy::AomWriter w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);
    walls.w = &w;
    walls.fc = &fc;

    // the NA for the ecUpdateNeighbors tail
    entropy::DcSignLevelCoeffNaT<64> lumaNa{}, cbNa{}, crNa{};
    std::memset(&lumaNa, 0xFF, sizeof(lumaNa));
    std::memset(&cbNa, 0xFF, sizeof(cbNa));
    std::memset(&crNa, 0xFF, sizeof(crNa));
    std::uint8_t pAbove[64], pLeft[64];
    std::memset(pAbove, 0xFF, sizeof(pAbove));
    std::memset(pLeft, 0xFF, sizeof(pLeft));
    walls.partition_context_above = pAbove;
    walls.partition_context_left = pLeft;
    walls.luma_na = &lumaNa;
    walls.cb_na = &cbNa;
    walls.cr_na = &crNa;
    int coded_area_sb = 0, coded_area_sb_uv = 0;
    walls.coded_area_sb = &coded_area_sb;
    walls.coded_area_sb_uv = &coded_area_sb_uv;

    entropy::writeModesB(&walls, 0 /*leaf_index*/, walls.bsize, walls.mi_row, walls.mi_col);
    entropy::odEcStopEncode(&w);

    // the cdef wall fired once with the mi coords (blk_org_x>>2 = mi_col,
    // blk_org_y>>2 = mi_row) and the skip flag
    CHECK_EQ(cdefState.count, 1);
    CHECK_EQ(cdefState.miX, walls.mi_col);
    CHECK_EQ(cdefState.miY, walls.mi_row);
    CHECK_EQ(cdefState.skip, walls.skip_coeff);

    // the intra-mode emission advanced the stream (writeSkip + writeKfLumaMode
    // + writeUvMode + the writeKfLumaMode's angle delta): a skipped-coeff block
    // still emits its mode symbols. (The coefficient chain is gated off by
    // skip_coeff.)
    CHECK(w.pos > 0);

    // ecUpdateNeighbors: partition context + luma dc_sign NA + cb/cr + cursors
    // (skip_coeff = 1, 16x16 block: 4x4 mi extent). partition context is always
    // written; the luma dc_sign NA + cb/cr NA + cursor advance run only when
    // skip_coeff is set (the reference's `if (skip_coeff)` block).
    CHECK_EQ((int)pAbove[walls.mi_col], 28);  // partitionContextLookupAbove[16X16]
    CHECK_EQ((int)pAbove[walls.mi_col + 1], 28);
    CHECK_EQ((int)lumaNa.above[walls.mi_col], 0);  // skip_coeff=1 -> luma dc_sign NA
    CHECK_EQ(coded_area_sb, 16 * 16);  // bwidth * bheight
}

// writeModesB (entropy_coding.c:4932-5418): the non-skip intra arm. Exercises
// the intra-mode emission + the tx-size intra arm (codeTxSize -> writeSelectedTxSize
// + setTxfmCtxs) + the coefficient-chain wall (txb_count = 0, a no-op) + the
// ec_update_neighbors tail with skip_coeff = 0 (partition context only).
TEST_CASE("writeModesB: the non-skip I-slice arm emits the kf luma mode + tx-size + partition-context tail (entropy_coding.c:4932-5418)") {
    entropy::WriteModesBWalls walls{};
    walls.mi_row = 1;
    walls.mi_col = 2;
    walls.mi_stride = 16;
    walls.mi_rows = 16;
    walls.mi_cols = 16;
    walls.mi_row_start = 0;
    walls.mi_col_start = 0;
    walls.sb_mi_size = 16;
    walls.sb_size = entropy::BLOCK_64X64;
    walls.bsize = entropy::BLOCK_16X16;
    walls.skip_coeff = 0;   // no skip: the coefficient chain runs
    walls.skip_mode = 0;
    walls.mode = entropy::DC_PRED;
    walls.uv_mode = entropy::UV_DC_PRED;
    walls.tx_depth = 0;
    walls.qindex = 100;
    walls.use_intrabc = 0;
    walls.filter_intra_mode = entropy::FILTER_INTRA_MODES;
    walls.segmentation_enabled = 0;
    walls.delta_q_present = 0;
    walls.allow_screen_content_tools = 0;
    walls.filter_intra_level = 0;
    walls.is_inter = 0;
    walls.tx_mode_select = 1;   // the tx-size intra arm runs
    walls.above_ctx = 2;
    walls.left_ctx = 1;

    // valid txfm context arrays + edge fields (the tx-size writer consumes these)
    std::uint8_t aboveTxfm[8] = {0};
    std::uint8_t leftTxfm[8] = {0};
    walls.above_txfm_context = aboveTxfm;
    walls.left_txfm_context = leftTxfm;
    walls.mb_to_right_edge = 0;
    walls.mb_to_bottom_edge = 0;

    // valid inter frame context (the codeTxSize intra arm consumes it)
    entropy::InterFc interFc;
    entropy::initDefaultInterFrameContext(&interFc);

    // sample writer + Intra frame context
    unsigned char buf[128] = {0};
    entropy::AomWriter w = makeWriter(buf);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 0);
    walls.w = &w;
    walls.fc = &fc;
    walls.inter_fc = &interFc;

    // the NA for the ecUpdateNeighbors tail (skip_coeff=0: only the partition
    // context is written; the dc_sign NA + cursor advance are skipped)
    entropy::DcSignLevelCoeffNaT<64> lumaNa{}, cbNa{}, crNa{};
    std::memset(&lumaNa, 0xFF, sizeof(lumaNa));
    std::memset(&cbNa, 0xFF, sizeof(cbNa));
    std::memset(&crNa, 0xFF, sizeof(crNa));
    std::uint8_t pAbove[64], pLeft[64];
    std::memset(pAbove, 0xFF, sizeof(pAbove));
    std::memset(pLeft, 0xFF, sizeof(pLeft));
    walls.partition_context_above = pAbove;
    walls.partition_context_left = pLeft;
    walls.luma_na = &lumaNa;
    walls.cb_na = &cbNa;
    walls.cr_na = &crNa;
    int coded_area_sb = 0, coded_area_sb_uv = 0;
    walls.coded_area_sb = &coded_area_sb;
    walls.coded_area_sb_uv = &coded_area_sb_uv;

    // the coefficient chain: txb_count = 0 (a no-op) - the intra-mode emission +
    // tx-size + partition-context tail are what the test verifies.
    walls.txb_count = 0;

    entropy::writeModesB(&walls, 0 /*leaf_index*/, walls.bsize, walls.mi_row, walls.mi_col);
    entropy::odEcStopEncode(&w);

    // the intra-mode emission + tx-size intra arm advanced the stream
    CHECK(w.pos > 0);
    // ecUpdateNeighbors with skip_coeff = 0: partition context only
    // (partitionContextLookupAbove[16X16] = 28); the dc_sign NA + cursor advance
    // are gated off.
    CHECK_EQ((int)pAbove[walls.mi_col], 28);
    CHECK_EQ((int)pAbove[walls.mi_col + 1], 28);
    CHECK_EQ((int)lumaNa.above[walls.mi_col], 0xFF);  // not written (skip_coeff = 0)
    CHECK_EQ(coded_area_sb, 0);
    CHECK_EQ(coded_area_sb_uv, 0);
}
