// A3 (mi-map mutation quartet) tests: the two walled functions of
// adaptive_mv_pred.c:1459 svt_aom_update_mi_map_enc_dec and
// adaptive_mv_pred.c:1541 svt_aom_update_mi_map. The two clean utilities
// (svt_copy_mi_map_grid_c :1492 and get_mbmi :1522) landed in W24 as
// copyMiMapGrid / getMbmi (S3) and are NOT re-ported here.
//
// Every expectation is pinned independently of the port: the reference body
// is quoted per CHECK group. The cross-layer deps (segmentation + palette)
// are threaded as caller-supplied dispatch function pointers (the S4b
// precedent); the test's own stubs record calls and return scripted values,
// so a wrong branch in the port is caught by an independent expectation.
#include <doctest.h>
#include <amvp.h>
#include <cstring>

using namespace motion::amvp;

namespace {

// ---------------------------------------------------------------------------
// Test-side oracles for the cross-layer segmentation / palette dispatch seams.
// Flat free-function stubs (the S4b precedent) - file-scope statics record the
// args the port passed through, so a wrong bsize / origin / segment_id /
// palette_level is caught. Reset per test.
// ---------------------------------------------------------------------------
struct SegState {
    int getResult = 0;
    int calls = 0;
    int lastX = -1, lastY = -1;
    const MacroBlockD* lastXd = nullptr;
};
struct SegUpdateState {
    int calls = 0;
    int lastBsize = -1;
    int lastX = -1, lastY = -1, lastSegId = -1;
};
struct AllowPaletteState {
    int lastLevel = -1;
    int lastBsize = -1;
    int result = 0;
};

static SegState g_seg;
static SegUpdateState g_segUpdate;
static AllowPaletteState g_allow;

static int oracleSegGet(const MacroBlockD& xd, std::uint32_t x, std::uint32_t y, int* cdf) {
    g_seg.calls++;
    g_seg.lastXd = &xd;
    g_seg.lastX = (int)x;
    g_seg.lastY = (int)y;
    *cdf = 2;
    return g_seg.getResult;
}
static void oracleSegUpdate(BlockSize bs, std::uint32_t x, std::uint32_t y, std::uint8_t segId) {
    g_segUpdate.calls++;
    g_segUpdate.lastBsize = (int)bs;
    g_segUpdate.lastX = (int)x;
    g_segUpdate.lastY = (int)y;
    g_segUpdate.lastSegId = (int)segId;
}
static int oracleAllowPalette(int level, BlockSize bs) {
    g_allow.lastLevel = level;
    g_allow.lastBsize = (int)bs;
    return g_allow.result;
}

static void resetSegState() {
    g_seg = SegState{};
    g_segUpdate = SegUpdateState{};
    g_allow = AllowPaletteState{};
}

// ---------------------------------------------------------------------------
// Fixtures.
// ---------------------------------------------------------------------------
struct MiMapFixture {
    MbModeInfo cells[256] = {};
    MbModeInfo* grid[256] = {};

    MiMapFixture() {
        for (int i = 0; i < 256; ++i) {
            MbModeInfo& c = cells[i];
            c.bsize = BLOCK_8X8;
            c.partition = PARTITION_NONE;
            c.segment_id = 0;
            c.palette_mode_info.palette_size = 0;
            for (int k = 0; k < kPaletteMaxSize; ++k)
                c.palette_mode_info.palette_colors[k] = 0;
            grid[i] = &cells[i];
        }
    }

    // Build a MacroBlockD pointing at grid[offset] (mi[0]) so the
    // enc_dec path can read blk_ptr->av1xd->mi[0].
    MacroBlockD xdAt(int offset) {
        MacroBlockD xd{};
        xd.mi_stride = 16;
        xd.mi = &grid[offset];
        return xd;
    }
};

// A blk carrier whose block_mi has the given content, with the caller-owned
// av1xd/palette_info pointers the reference threads through.
BlkStructWindow makeBlk(MacroBlockD* xd, bool blockHasCoeff, std::uint8_t skipMode,
                        std::uint8_t segmentId, std::uint8_t paletteSize0,
                        const PaletteInfo* paletteInfo) {
    BlkStructWindow blk{};
    blk.av1xd = xd;
    blk.block_has_coeff = blockHasCoeff;
    blk.block_mi.mode = NEARESTMV;
    blk.block_mi.ref_frame[0] = kLastFrame;
    blk.block_mi.ref_frame[1] = kIntraFrame;
    blk.block_mi.use_intrabc = 0;
    blk.block_mi.skip_mode = (std::uint8_t)skipMode;  // bitfield-shaped, stored flat here
    blk.segment_id = segmentId;
    blk.palette_size[0] = paletteSize0;
    blk.palette_size[1] = 0;
    blk.palette_info = paletteInfo;
    return blk;
}

PpcsWindow makePpcs(bool segmentationEnabled, int paletteLevel) {
    PpcsWindow ppcs{};
    ppcs.frm_hdr.segmentation_enabled = segmentationEnabled;
    ppcs.palette_level = paletteLevel;
    return ppcs;
}

MiMapCtx makeCtx(std::uint16_t orgX, std::uint16_t orgY, std::int32_t bsize,
                 std::uint8_t encoderBitDepth, std::uint8_t hbdMd, bool bypassEncdec) {
    MiMapCtx ctx{};
    ctx.blk_org_x = orgX;
    ctx.blk_org_y = orgY;
    ctx.bsize = bsize;
    ctx.encoder_bit_depth = encoderBitDepth;
    ctx.hbd_md = hbdMd;
    ctx.bypass_encdec = bypassEncdec;
    return ctx;
}

}  // namespace

// ===========================================================================
// svt_aom_update_mi_map_enc_dec (:1459-1490)
// ===========================================================================

TEST_CASE("updateMiMapEncDec: block_has_coeff=true sets skip=false, copies skip_mode") {
    resetSegState();
    // adaptive_mv_pred.c:1462-1464. Oracle: mbmi->block_mi.skip =
    // !block_has_coeff (false), skip_mode copied from blk_ptr->block_mi.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/1, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                          /*hbdMd=*/0, /*bypassEncdec=*/false);

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    MbModeInfo& mbmi = fx.cells[0];
    CHECK(mbmi.block_mi.skip == 0u);              // :1463 !block_has_coeff -> false
    CHECK(mbmi.block_mi.skip_mode == 1u);         // :1464 copied from blk
    // segmentation disabled: no seg prediction, no map update
    CHECK(g_seg.calls == 0);
    CHECK(g_segUpdate.calls == 0);
    // segment_id untouched (not written when segmentation disabled): stays 0
    CHECK(mbmi.segment_id == 0);
}

TEST_CASE("updateMiMapEncDec: block_has_coeff=false sets skip=true") {
    resetSegState();
    // adaptive_mv_pred.c:1462-1464 with block_has_coeff=0.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/false, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                          /*hbdMd=*/0, /*bypassEncdec=*/false);

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    MbModeInfo& mbmi = fx.cells[0];
    CHECK(mbmi.block_mi.skip == 1u);
    CHECK(mbmi.block_mi.skip_mode == 0u);
}

TEST_CASE("updateMiMapEncDec: segmentation enabled + no coeff predicts segment_id and updates the map") {
    resetSegState();
    // adaptive_mv_pred.c:1466-1479. Oracle: get_spatial_seg_prediction is called
    // with the xd/origin/cdf_num; blk_ptr->segment_id = the stub result; the
    // update_segmentation_map call carries the predicted id; mbmi->segment_id =
    // the predicted id.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/false, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/true, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(/*orgX=*/12, /*orgY=*/20, /*bsize=*/BLOCK_8X8,
                           /*encoderBitDepth=*/8, /*hbdMd=*/0, /*bypassEncdec=*/false);

        g_seg.getResult = 7;
        updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    MbModeInfo& mbmi = fx.cells[0];
    CHECK(g_seg.calls == 1);
    CHECK(g_seg.lastX == 12);
    CHECK(g_seg.lastY == 20);
    // blk->segment_id is now the stub's predicted value (:1473-1474)
    CHECK(blk.segment_id == 7);
    // the map update carries the predicted id (:1477)
    CHECK(g_segUpdate.calls == 1);
    CHECK(g_segUpdate.lastBsize == (int)BLOCK_8X8);
    CHECK(g_segUpdate.lastX == 12);
    CHECK(g_segUpdate.lastY == 20);
    CHECK(g_segUpdate.lastSegId == 7);
    // mbmi->segment_id = the predicted id (:1478)
    CHECK(mbmi.segment_id == 7);
}

TEST_CASE("updateMiMapEncDec: segmentation enabled + block_has_coeff does NOT re-predict") {
    resetSegState();
    // adaptive_mv_pred.c:1466-1479 with block_has_coeff=1. The prediction is
    // skipped (:1469 guard), but the map update still runs (:1477-1478) and
    // mbmi->segment_id mirrors blk_ptr->segment_id.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/true, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(4, 4, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/false);

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    MbModeInfo& mbmi = fx.cells[0];
    // no re-prediction: get_spatial_seg_prediction not called (:1469 guard false)
    CHECK(g_seg.calls == 0);
    // blk->segment_id is unchanged (we did not overwrite it)
    CHECK(blk.segment_id == 0xAB);
    // map update runs with the unchanged id (:1477)
    CHECK(g_segUpdate.calls == 1);
    CHECK(g_segUpdate.lastSegId == 0xAB);
    // mbmi->segment_id mirrors blk_ptr->segment_id (:1478)
    CHECK(mbmi.segment_id == 0xAB);
}

TEST_CASE("updateMiMapEncDec: 10-bit + hbd_md==0 + palette_size>0 copies the Y palette_colors") {
    resetSegState();
    // adaptive_mv_pred.c:1483-1489. Oracle: the port copies sizeof(colors[0])*PALETTE_MAX_SIZE
    // bytes from blk_ptr->palette_info->pmi.palette_colors into mbmi->palette_mode_info.palette_colors.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);

    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(100 + k);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/3, /*paletteInfo=*/&paletteInfo);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8,
                           /*encoderBitDepth=*/10, /*hbdMd=*/0, /*bypassEncdec=*/false);

    // pre-seed mbmi->palette_mode_info (so we can tell a memcpy from a no-op)
    MbModeInfo& mbmi = fx.cells[0];
    mbmi.palette_mode_info.palette_size = 3;
    for (int k = 0; k < kPaletteMaxSize; ++k)
        mbmi.palette_mode_info.palette_colors[k] = 9999;

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    // The memcpy copied ALL PALETTE_MAX_SIZE (8) entries, not just palette_size (:1485-1487)
    for (int k = 0; k < kPaletteMaxSize; ++k)
        CHECK(mbmi.palette_mode_info.palette_colors[k] == (std::uint16_t)(100 + k));
    CHECK(mbmi.palette_mode_info.palette_size == 3);  // untouched - the reference does not rewrite it
}

TEST_CASE("updateMiMapEncDec: palette NOT copied when hbd_md != 0") {
    resetSegState();
    // adaptive_mv_pred.c:1483. With hbd_md != 0, the palette branch is dead.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(100 + k);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/3, /*paletteInfo=*/&paletteInfo);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8,
                           /*encoderBitDepth=*/10, /*hbdMd=*/1, /*bypassEncdec=*/false);

    MbModeInfo& mbmi = fx.cells[0];
    mbmi.palette_mode_info.palette_size = 3;
    for (int k = 0; k < kPaletteMaxSize; ++k)
        mbmi.palette_mode_info.palette_colors[k] = 9999;

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    // untouched: every entry stays 9999
    for (int k = 0; k < kPaletteMaxSize; ++k)
        CHECK(mbmi.palette_mode_info.palette_colors[k] == 9999);
}

TEST_CASE("updateMiMapEncDec: palette NOT copied when palette_size == 0") {
    resetSegState();
    // adaptive_mv_pred.c:1484. The 10-bit+hbd_md==0 gate holds, but the size is
    // zero so the memcpy is skipped.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(0);
    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(100 + k);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/0, /*paletteInfo=*/&paletteInfo);

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8,
                           /*encoderBitDepth=*/10, /*hbdMd=*/0, /*bypassEncdec=*/false);

    MbModeInfo& mbmi = fx.cells[0];
    mbmi.palette_mode_info.palette_size = 0;  // zero size: memcpy skipped
    for (int k = 0; k < kPaletteMaxSize; ++k)
        mbmi.palette_mode_info.palette_colors[k] = 9999;

            updateMiMapEncDec(blk, ctx, ppcs, &oracleSegGet, &oracleSegUpdate);

    for (int k = 0; k < kPaletteMaxSize; ++k)
        CHECK(mbmi.palette_mode_info.palette_colors[k] == 9999);
}

// ===========================================================================
// svt_aom_update_mi_map (:1541-1592)
// ===========================================================================

TEST_CASE("updateMiMap: copies block_mi, bsize, partition; allow_palette=1 copies palette") {
    resetSegState();
    // adaptive_mv_pred.c:1559-1572. Oracle: the BlockModeInfo is memcpy'd
    // (:1563); mbmi->bsize=bsize and mbmi->partition=part (:1574-1575);
    // allow_palette=1 -> palette_size=blk->palette_size[0] and the colors copied
    // (:1565-1569).
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);
    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(200 + k);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/1, /*segmentId=*/0xAB,
                        /*paletteSize0=*/2, /*paletteInfo=*/&paletteInfo);
    // blk->block_mi is the BlockModeInfo the port must copy verbatim
    blk.block_mi.mode = NEWMV;
    blk.block_mi.ref_frame[0] = kLastFrame;
    blk.block_mi.ref_frame[1] = kIntraFrame;
    blk.block_mi.mv[0].x = 3;
    blk.block_mi.mv[0].y = -4;

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/1);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/false);

        g_allow.result = 1;

    updateMiMap(grid, ppcs, blk, ctx, /*part=*/PARTITION_NONE, /*bsize=*/BLOCK_8X8,
                /*mi_row=*/3, /*mi_col=*/3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    auto& mbmi = fx.cells[51];
    // allow_palette stub threaded the palette_level + bsize (:1565)
    CHECK(g_allow.lastLevel == 1);
    CHECK(g_allow.lastBsize == (int)BLOCK_8X8);
    // block_mi copied (:1563): mode + mv + ref_frame (the consumed fields)
    CHECK(mbmi.block_mi.mode == NEWMV);
    CHECK(mbmi.block_mi.mv[0].x == 3);
    CHECK(mbmi.block_mi.mv[0].y == -4);
    CHECK(mbmi.block_mi.ref_frame[0] == kLastFrame);
    CHECK(mbmi.block_mi.ref_frame[1] == kIntraFrame);
    CHECK(mbmi.block_mi.skip_mode == 1u);
    // bsize + partition (:1574-1575)
    CHECK(mbmi.bsize == (int)BLOCK_8X8);
    CHECK(mbmi.partition == (int)PARTITION_NONE);
    // palette_size + the Y-part colors copied (:1566-1569)
    CHECK(mbmi.palette_mode_info.palette_size == 2);
    for (int k = 0; k < kPaletteMaxSize; ++k)
        CHECK(mbmi.palette_mode_info.palette_colors[k] == (std::uint16_t)(200 + k));

    // grid copy: (bheight >> 2) x (bwidth >> 2) = 2x2 cells, all pointing to the
    // top-left mbmi (:1591). offset = 3*16+3 = 51; target is cells[51].
    // cells[51], [52], [67], [68] are all the target.
    CHECK(fx.grid[51] == &mbmi);
    CHECK(fx.grid[52] == &mbmi);
    CHECK(fx.grid[67] == &mbmi);
    CHECK(fx.grid[68] == &mbmi);
    // the cells just outside the partition keep their original pointers
    CHECK(fx.grid[69] == &fx.cells[69]);
}

TEST_CASE("updateMiMap: allow_palette=0 zeroes palette_size (does not copy colors)") {
    resetSegState();
    // adaptive_mv_pred.c:1570-1572. Oracle: palette_size = 0 and NO memcpy.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);
    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(200 + k);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/2, /*paletteInfo=*/&paletteInfo);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/false);

        g_allow.result = 0;

    auto& mbmi = fx.cells[51];
    mbmi.palette_mode_info.palette_size = 7;  // pre-seed; must become 0
    mbmi.palette_mode_info.palette_colors[0] = 9999;

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_8X8, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    CHECK(mbmi.palette_mode_info.palette_size == 0);  // :1571
    // The colors were NOT copied (no memcpy on the else path) - stay 9999
    CHECK(mbmi.palette_mode_info.palette_colors[0] == 9999);
}

TEST_CASE("updateMiMap: bypass_encdec + segmentation + no coeff -> predict + map update + segment_id") {
    resetSegState();
    // adaptive_mv_pred.c:1577-1587 with bypass_encdec=1 + segmentation_enabled=1 +
    // block_has_coeff=0. Oracle: get_spatial_seg_prediction is called, the map
    // is updated, and mbmi->segment_id = blk->segment_id (the predicted id).
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);

    PaletteInfo paletteInfo{};
    for (int k = 0; k < kPaletteMaxSize; ++k)
        paletteInfo.palette_colors[k] = (std::uint16_t)(300 + k);
    auto blk = makeBlk(&xd, /*blockHasCoeff=*/false, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/&paletteInfo);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/true, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(/*orgX=*/12, /*orgY=*/20, /*bsize=*/BLOCK_8X8,
                           /*encoderBitDepth=*/8, /*hbdMd=*/0, /*bypassEncdec=*/true);

        g_seg.getResult = 9;
        g_allow.result = 0;   // palette out of scope for this test

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_8X8, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    CHECK(g_seg.calls == 1);
    // the get_spatial_seg_prediction call receives the blk_org_x/y derived from
    // (mi_row, mi_col) = (3<<2, 3<<2) = (12, 12) - NOT ctx->blk_org_x/y (:1578-1580)
    CHECK(g_seg.lastX == 12);
    CHECK(g_seg.lastY == 12);
    // blk->segment_id = the stub result (:1581-1582)
    CHECK(blk.segment_id == 9);
    // map update carries the predicted id (:1585) with the bsize + the org
    CHECK(g_segUpdate.calls == 1);
    CHECK(g_segUpdate.lastBsize == (int)BLOCK_8X8);
    CHECK(g_segUpdate.lastX == 12);
    CHECK(g_segUpdate.lastY == 12);
    CHECK(g_segUpdate.lastSegId == 9);
    // mbmi->segment_id = the predicted id (:1586)
    auto& mbmi = fx.cells[51];
    CHECK(mbmi.segment_id == 9);
}

TEST_CASE("updateMiMap: bypass_encdec + segmentation + block_has_coeff -> reuse pre-set segment_id, no re-predict") {
    resetSegState();
    // adaptive_mv_pred.c:1577-1587 with block_has_coeff=1. The prediction is
    // skipped (:1578 guard), the map is still updated (:1585), and mbmi->segment_id
    // mirrors blk_ptr->segment_id.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/true, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/true);

                g_allow.result = 0;

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_8X8, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    CHECK(g_seg.calls == 0);              // no re-prediction (:1578 guard)
    CHECK(blk.segment_id == 0xAB);          // unchanged
    CHECK(g_segUpdate.calls == 1);            // map update still runs
    CHECK(g_segUpdate.lastSegId == 0xAB);
    auto& mbmi = fx.cells[51];
    CHECK(mbmi.segment_id == 0xAB);         // mirrors blk->segment_id
}

TEST_CASE("updateMiMap: bypass_encdec but segmentation disabled -> no seg prediction or map update") {
    resetSegState();
    // adaptive_mv_pred.c:1577. bypass_encdec=1 but segmentation_enabled=0 -> the
    // whole segment block (:1578-1587) is skipped.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/false, /*skipMode=*/0, /*segmentId=*/0xAB,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_8X8, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/true);

                g_allow.result = 0;

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_8X8, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    CHECK(g_seg.calls == 0);
    CHECK(g_segUpdate.calls == 0);
    CHECK(blk.segment_id == 0xAB);  // unchanged
    auto& mbmi = fx.cells[51];
    CHECK(mbmi.segment_id == 0);    // never written here (stays the fixture default)
}

TEST_CASE("updateMiMap: grid copy over a 4x4 partition (1 mi cell) covers only the top-left") {
    resetSegState();
    // adaptive_mv_pred.c:1591 + svt_copy_mi_map_grid_c. For a 4x4 block
    // (block_size_wide/high[BLOCK_4X4] = 4), (bheight>>2)=(bwidth>>2)=1, so the
    // whole partition is one mi cell. The remaining cells keep their pointers.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_4X4, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/false);

        g_allow.result = 0;

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_4X4, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    // offset = 51; grid cell 51 = target (top-left mbmi)
    CHECK(fx.grid[51] == &fx.cells[51]);
    // 53-cell row above: cells 51/52/67 etc. must NOT be touched
    CHECK(fx.grid[54] == &fx.cells[54]);   // the adjacent column to the right
}

TEST_CASE("updateMiMap: grid copy over a 16x4 partition (1 row x 4 cols) - the copy covers only those cells") {
    // adaptive_mv_pred.c:1591 + svt_copy_mi_map_grid_c. For a 16X4 block
    // (block_size_wide[BLOCK_16X4] = 16, block_size_high[BLOCK_16X4] = 4), the
    // grid copy is (bheight>>2)=1 row x (bwidth>>2)=4 cols: only the cells in row
    // 3, cols 3-6 are pointed at the top-left mbmi; every other cell keeps its
    // original pointer. This is the asymmetric (non-square) partition the
    // 4-wide copy branch exercises.
    MiMapFixture fx;
    MacroBlockD xd = fx.xdAt(51);

    auto blk = makeBlk(&xd, /*blockHasCoeff=*/true, /*skipMode=*/0, /*segmentId=*/0,
                        /*paletteSize0=*/0, /*paletteInfo=*/nullptr);

    MiGrid grid{};
    grid.mi_grid_base = fx.grid;
    grid.mip = fx.cells;
    grid.mi_stride = 16;
    grid.disallow_4x4_all_frames = 0;
    grid.disallow_8x8_all_frames = 0;

    PpcsWindow ppcs = makePpcs(/*segmentationEnabled=*/false, /*paletteLevel=*/0);
    MiMapCtx ctx = makeCtx(0, 0, /*bsize=*/BLOCK_16X4, /*encoderBitDepth=*/8,
                           /*hbdMd=*/0, /*bypassEncdec=*/false);

        g_allow.result = 0;

    updateMiMap(grid, ppcs, blk, ctx, PARTITION_NONE, BLOCK_16X4, 3, 3,
                &oracleSegGet, &oracleSegUpdate, &oracleAllowPalette);

    // offset = 3*16+3 = 51; target = cells[51]
    auto& target = fx.cells[51];
    // row 3, cols 3,4,5,6 (cells 51, 52, 53, 54) - all point at target
    CHECK(fx.grid[51] == &target);
    CHECK(fx.grid[52] == &target);
    CHECK(fx.grid[53] == &target);
    CHECK(fx.grid[54] == &target);
    // row 4 (cells 67-70) and col 7 (cell 55) untouched
    CHECK(fx.grid[67] == &fx.cells[67]);
    CHECK(fx.grid[55] == &fx.cells[55]);
}
