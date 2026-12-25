// A6R tests: the coding-loop drivers (coding_loop.c walk helpers),
// the block-structure predicates (block_structures.h/.c) and the
// prediction-structure arithmetic (pred_structure.c). Independent oracles
// throughout: the tile setters against a hand transcription of the
// assignment rules, tile_log2 against an independent bit-length oracle,
// the predicates against a full (ref0, ref1) enumeration oracle, and the
// pred-structure tables against a runtime parse of the reference file
// (the RC1 paired-metric convention: tables are transcription, the
// parse is the authority).
#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <coding_loop_driver.h>

#include <fstream>
#include <sstream>

namespace cl = pipeline::cl;
namespace mdc = pipeline::mdc;

// The reference source for the table-parse oracles (REPO_ROOT is the
// test target's compile definition).
#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif
static const std::string ref_source = [] {
    std::ifstream f(std::string(REPO_ROOT) + "/third_party/SVT-AV1/Source/Lib/Codec/pred_structure.c",
                    std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}();

// ---------------------------------------------------------------------------
// S1: block_structures.h/.c - the tile setters, tile_log2 and the
// block-mode predicates.
// ---------------------------------------------------------------------------

// tile_log2 (block_structures.h:131-135): the smallest k with
// (blk_size << k) >= target, 0 when already satisfied. The oracle is the
// independent count of doublings, hand-rolled without the reference loop.
namespace {
std::int32_t tileLog2Oracle(std::int32_t blk_size, std::int32_t target) {
    std::int32_t k = 0;
    std::int64_t v = blk_size;
    while (v < target) {
        v *= 2;
        ++k;
    }
    return k;
}
}  // namespace

TEST_CASE("l6 cl tileLog2 matches the doubling oracle over a sweep") {
    for (std::int32_t blk : {1, 2, 4, 8, 16, 32, 64}) {
        for (std::int32_t target : {1, 2, 3, 7, 16, 64, 65, 128, 4096, 4096 * 2304}) {
            CHECK(cl::tileLog2(blk, target) == tileLog2Oracle(blk, target));
        }
    }
    // the identity point and the exact-power boundary (the loop exits
    // when (blk_size << k) >= target, so an exact hit returns k)
    CHECK(cl::tileLog2(64, 64) == 0);
    CHECK(cl::tileLog2(64, 65) == 1);
    CHECK(cl::tileLog2(4096, 4096 * 2304) == 12);
}

// svt_av1_tile_set_row / svt_av1_tile_set_col (block_structures.c:14-:32):
// the four writes, the AOMMIN clamps at the frame edge and the
// tg_horz_boundary = 0.
TEST_CASE("l6 cl tileSetRow/Col assign starts and clamp at the frame mi edge") {
    std::uint16_t row_starts[7] = {0, 4, 8, 12, 16, 20, 24};
    std::uint16_t col_starts[5] = {0, 3, 6, 9, 12};
    cl::TilesInfo tiles;
    tiles.tile_rows = 6;
    tiles.tile_cols = 4;
    tiles.tile_row_start_mi = row_starts;
    tiles.tile_col_start_mi = col_starts;

    for (int row = 0; row < 6; ++row) {
        cl::TileInfo t{};
        cl::tileSetRow(&t, &tiles, 22, row);
        CHECK(t.tile_row == row);
        CHECK(t.mi_row_start == row_starts[row]);
        // the AOMMIN(mi_row_end, mi_rows) clamp
        CHECK(t.mi_row_end == (row_starts[row + 1] < 22 ? row_starts[row + 1] : 22));
        CHECK(t.tg_horz_boundary == 0);
    }

    for (int col = 0; col < 4; ++col) {
        cl::TileInfo t{};
        cl::tileSetCol(&t, &tiles, 10, col);
        CHECK(t.tile_col == col);
        CHECK(t.mi_col_start == col_starts[col]);
        CHECK(t.mi_col_end == (col_starts[col + 1] < 10 ? col_starts[col + 1] : 10));
    }
}

// the predicates (block_structures.h:106-:126), enumerated over the full
// MvReferenceFrame domain including NONE_FRAME (-1) and INTRA_FRAME (0).
// The oracles re-derive the rules from the reference text with the pinned
// build's CONFIG_ENABLE_INTER_COMPOUND = 1 / CONFIG_ENABLE_INTRA_BC = 1.
TEST_CASE("l6 cl predicates match the enumeration oracle over all ref pairs") {
    const std::int32_t kNone = -1;
    for (std::int32_t rf0 = kNone; rf0 <= 8; ++rf0) {
        for (std::int32_t rf1 = kNone; rf1 <= 8; ++rf1) {
            cl::BlockModeInfo mi{};
            mi.ref_frame[0] = rf0;
            mi.ref_frame[1] = rf1;
            mi.use_intrabc = 0;
            // has_second_ref: ref_frame[1] > INTRA_FRAME
            const int oracle_second = (rf1 > 0) ? 1 : 0;
            // has_uni_comp_refs: second && the two-list backward-band match
            const int oracle_uni = oracle_second &&
                (!((rf0 >= 5) ^ (rf1 >= 5))) ? 1 : 0;
            // is_inter_block: intrabc || ref_frame[0] > INTRA_FRAME
            const int oracle_inter = (rf0 > 0) ? 1 : 0;
            CHECK(cl::hasSecondRef(&mi) == oracle_second);
            CHECK(cl::hasUniCompRefs(&mi) == oracle_uni);
            CHECK(cl::isInterBlock(&mi) == oracle_inter);
        }
    }
    // the intrabc arm (CONFIG_ENABLE_INTRA_BC = 1 folds the gate live)
    cl::BlockModeInfo mi{};
    mi.ref_frame[0] = 0;  // INTRA_FRAME
    mi.ref_frame[1] = 0;
    CHECK(cl::isInterBlock(&mi) == 0);
    mi.use_intrabc = 1;
    CHECK(cl::isIntrabcBlock(&mi) == 1);
    CHECK(cl::isInterBlock(&mi) == 1);
}

// ---------------------------------------------------------------------------
// S2: pred_structure.c - the six steady-state tables, the config array,
// PRED_STRUCT_INDEX, the ctor's decode-order rule and the group index
// walk.
// ---------------------------------------------------------------------------

// THE PAIRED-METRIC CAVEAT STATED (the RC1/AN14 convention): the six
// tables are TRANSCRIPTION of reference data - the table test below is
// transcription-verified, not algorithm-verified, and the parse of the
// reference file itself (this next helper) is the authority.
namespace {
struct ParsedPredTable {
    std::uint32_t temporal_layer[32] = {};
    std::uint32_t decode_order[32] = {};
    int count = 0;
};

// Parse one `static PredictionStructureEntry name[] = { {...}, ... };`
// block out of the reference source: entries are the distinctive
// `N, // GOP Index i - Temporal Layer` / `M // GOP Index i - Decode Order`
// pairs. The value integer is the run of digits (with an optional
// trailing comma) immediately left of the marker, back to the first
// character that is not digit/comma/space (newline or '{').
bool parsePredTable(const std::string& src, const char* name, ParsedPredTable* out) {
    const std::size_t at = src.find(name);
    if (at == std::string::npos) return false;
    const std::size_t open = src.find("[", at);
    const std::size_t end = src.find("};", open);
    if (open == std::string::npos || end == std::string::npos) return false;
    const std::string body = src.substr(open, end - open);
    out->count = 0;
    std::size_t pos = 0;
    while (true) {
        const std::size_t tl = body.find("- Temporal Layer", pos);
        if (tl == std::string::npos) break;
        // the entry value is the first integer on the marker's line
        std::size_t i = body.rfind('\n', tl);
        i = (i == std::string::npos) ? 0 : i + 1;
        while (i < tl && body[i] == ' ') ++i;
        std::size_t j = i;
        while (j < tl && body[j] >= '0' && body[j] <= '9') ++j;
        if (j == i) return false;
        out->temporal_layer[out->count] = std::stoul(body.substr(i, j - i));
        const std::size_t dord = body.find("- Decode Order", tl);
        if (dord == std::string::npos) return false;
        i = body.rfind('\n', dord);
        i = (i == std::string::npos) ? 0 : i + 1;
        while (i < dord && body[i] == ' ') ++i;
        j = i;
        while (j < dord && body[j] >= '0' && body[j] <= '9') ++j;
        if (j == i) return false;
        out->decode_order[out->count] = std::stoul(body.substr(i, j - i));
        ++out->count;
        pos = dord;
    }
    return out->count > 0;
}
}  // namespace

TEST_CASE("l6 cl pred-structure tables are byte-identical to the reference parse") {
    const char* names[6] = {"flat_pred_struct", "two_level_hierarchical_pred_struct",
                            "three_level_hierarchical_pred_struct", "four_level_hierarchical_pred_struct",
                            "five_level_hierarchical_pred_struct", "six_level_hierarchical_pred_struct"};
    const int expect_count[6] = {1, 2, 4, 8, 16, 32};
    for (int t = 0; t < 6; ++t) {
        ParsedPredTable parsed;
        REQUIRE(parsePredTable(ref_source, names[t], &parsed));
        CHECK(parsed.count == expect_count[t]);
        for (int e = 0; e < parsed.count; ++e) {
            CHECK(cl::predictionStructureConfig(t).entry_array[e].temporal_layer_index ==
                  parsed.temporal_layer[e]);
            CHECK(cl::predictionStructureConfig(t).entry_array[e].decode_order == parsed.decode_order[e]);
        }
    }
    // the config array row counts + the terminating null entry
    for (int t = 0; t < 6; ++t) {
        CHECK(cl::predictionStructureConfig(t).entry_count == static_cast<std::uint32_t>(expect_count[t]));
    }
    CHECK(cl::predictionStructureConfig(6).entry_count == 0);
    CHECK(cl::predictionStructureConfig(6).entry_array == nullptr);
}

// PRED_STRUCT_INDEX (pred_structure.c:21): h * PRED_TOTAL_COUNT + p,
// PRED_TOTAL_COUNT = 3 (EbSvtAv1Enc.h:134).
TEST_CASE("l6 cl predStructIndex is h * 3 + p over the full group domain") {
    for (std::uint32_t h = 0; h < 6; ++h) {
        for (std::uint32_t p = 0; p < 3; ++p) {
            CHECK(cl::predStructIndex(h, p) == h * 3 + p);
        }
    }
}

// prediction_structure_ctor (pred_structure.c:668-:700): temporal_layer
// copies verbatim; decode_order = cfg only under RANDOM_ACCESS, else
// entry_idx. Enumerated over all 6 configs x 3 pred types = 18 builds.
TEST_CASE("l6 cl predictionStructureCtor decode-order rule over all 18 builds") {
    for (std::uint32_t h = 0; h < 6; ++h) {
        const cl::PredictionStructureConfig* cfg = &cl::predictionStructureConfig(h);
        for (std::uint32_t pt = 0; pt < 3; ++pt) {
            cl::PredictionStructureEntry storage[32];
            cl::PredictionStructure ps{};
            cl::predictionStructureCtor(&ps, cfg, pt, storage);
            CHECK(ps.pred_struct_entry_count == cfg->entry_count);
            CHECK(ps.pred_type == pt);
            CHECK(ps.init_pic_index == 0);
            for (std::uint32_t e = 0; e < cfg->entry_count; ++e) {
                CHECK(ps.pred_struct_entry_ptr_array[e].temporal_layer_index ==
                      cfg->entry_array[e].temporal_layer_index);
                const std::uint32_t oracle_do = (pt == 2) ? cfg->entry_array[e].decode_order : e;
                CHECK(ps.pred_struct_entry_ptr_array[e].decode_order == oracle_do);
            }
        }
    }
}

// svt_aom_get_prediction_structure (:477-:483) + the group-ctor count
// (pred_structure.c:729): MAX_TEMPORAL_LAYERS * PRED_TOTAL_COUNT = 18.
TEST_CASE("l6 cl getPredictionStructure resolves the full 6x3 domain") {
    cl::PredictionStructure slots[6][3];
    cl::PredictionStructure* group[18];
    for (std::uint32_t h = 0; h < 6; ++h) {
        for (std::uint32_t p = 0; p < 3; ++p) {
            group[cl::predStructIndex(h, p)] = &slots[h][p];
        }
    }
    CHECK(cl::kPredictionStructureGroupCount == 18);
    for (std::uint32_t h = 0; h < 6; ++h) {
        for (std::uint32_t p = 0; p < 3; ++p) {
            CHECK(cl::getPredictionStructure(group, p, h) == &slots[h][p]);
        }
    }
}

// ---------------------------------------------------------------------------
// S3: svt_aom_move_blk_data (product_coding_loop.c:7131-:7172) over the
// ClBlk / EcBlk carriers.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// S3: svt_aom_move_blk_data (product_coding_loop.c:7131-:7172) over the
// ClBlk / EcBlk carriers.
// ---------------------------------------------------------------------------

// update_b's only live caller shape: dst->av1xd pre-set to NULL
// (coding_loop.c:1738) so the move fires with the copy branch dead and
// the caller assigns the SB's own xd pointer afterwards (:1751); the
// MD-side palette info buffer is the caller's.
TEST_CASE("l6 cl moveBlkData from a pre-nulled EcBlk matches the update_b shape") {
    cl::PaletteInfo src_pal{};
    std::uint8_t src_map[cl::kMaxPaletteSquare] = {};
    src_pal.color_idx_map = src_map;
    cl::ClBlk src{};
    src.palette_info = &src_pal;
    src.qindex = 5;
    src.mds_idx = 9;
    cl::PaletteInfo dst_pal{};
    std::uint8_t dst_map[cl::kMaxPaletteSquare] = {};
    dst_pal.color_idx_map = dst_map;
    cl::EcBlk dst{};
    dst.av1xd = nullptr;
    dst.palette_info = &dst_pal;
    cl::moveBlkData(1, entropy::BLOCK_32X32, src, dst);
    CHECK(dst.qindex == 5);
    CHECK(dst.mds_idx == 9);
    CHECK(dst.av1xd == nullptr);
    CHECK(std::memcmp(dst_map, src_map, cl::kMaxPaletteSquare) == 0);
}

TEST_CASE("l6 cl moveBlkData copies every field and gates the palette on allow_palette") {
    cl::PaletteInfo src_pal{}, dst_pal{};
    std::uint8_t src_map[cl::kMaxPaletteSquare], dst_map[cl::kMaxPaletteSquare];
    std::memset(src_map, 0x5A, sizeof(src_map));
    std::memset(dst_map, 0xA5, sizeof(dst_map));  // the poison that must be overwritten
    src_pal.color_idx_map = src_map;
    dst_pal.color_idx_map = dst_map;

    motion::amvp::MacroBlockD src_xd{}, dst_xd{};
    std::memset(&src_xd, 0x3C, sizeof(src_xd));
    std::memset(&dst_xd, 0xC3, sizeof(dst_xd));  // the poison

    cl::ClBlk src{};
    src.palette_size[0] = 7;
    src.palette_size[1] = 3;
    src.palette_info = &src_pal;
    for (int i = 0; i < 3 * cl::kPaletteMaxSize; ++i) src_pal.pmi.palette_colors[i] = static_cast<std::uint16_t>(100 + i);
    for (int t = 0; t < cl::kMaxTxbCount; ++t) src.eob.y[t] = static_cast<std::uint16_t>(t + 1);
    for (int t = 0; t < cl::kMaxTxbCountUv; ++t) {
        src.eob.u[t] = static_cast<std::uint16_t>(10 + t);
        src.eob.v[t] = static_cast<std::uint16_t>(20 + t);
    }
    for (int t = 0; t < cl::kMaxTxbCount; ++t) src.tx_type[t] = static_cast<entropy::TxType>(t % 16);
    src.tx_type_uv = entropy::ADST_ADST;
    src.overlappable_neighbors = 99;
    src.qindex = 111;
    src.av1xd = &src_xd;
    src.inter_mode_ctx = -5;
    src.drl_index = 2;
    src.predmv[0].as_int = 0x12345678;
    src.predmv[1].as_int = 0x87654321;
    src.mds_idx = 42;
    src.drl_ctx[0] = 1;
    src.drl_ctx[1] = 2;
    src.drl_ctx_near[0] = 3;
    src.drl_ctx_near[1] = 4;

    cl::EcBlk dst{};
    dst.av1xd = &dst_xd;
    dst.palette_info = &dst_pal;

    // allow_palette live (palette_level 1, bsize 16x16 passes the
    // bsize <= 64 && >= 8x8 gate; the l7 allowPalette is the landed twin)
    cl::moveBlkData(1, entropy::BLOCK_16X16, src, dst);

    CHECK(dst.palette_size[0] == 7);
    CHECK(dst.palette_size[1] == 3);
    for (int i = 0; i < 3 * cl::kPaletteMaxSize; ++i) {
        CHECK(dst.palette_info->pmi.palette_colors[i] == src_pal.pmi.palette_colors[i]);
    }
    CHECK(std::memcmp(dst_map, src_map, cl::kMaxPaletteSquare) == 0);
    for (int t = 0; t < cl::kMaxTxbCount; ++t) CHECK(dst.eob.y[t] == src.eob.y[t]);
    for (int t = 0; t < cl::kMaxTxbCountUv; ++t) {
        CHECK(dst.eob.u[t] == src.eob.u[t]);
        CHECK(dst.eob.v[t] == src.eob.v[t]);
    }
    for (int t = 0; t < cl::kMaxTxbCount; ++t) CHECK(dst.tx_type[t] == src.tx_type[t]);
    CHECK(dst.tx_type_uv == entropy::ADST_ADST);
    CHECK(dst.overlappable_neighbors == 99);
    CHECK(dst.qindex == 111);
    // the av1xd window copy (dst non-null): the full struct memcpy
    CHECK(std::memcmp(&dst_xd, &src_xd, sizeof(dst_xd)) == 0);
    CHECK(dst.inter_mode_ctx == -5);
    CHECK(dst.drl_index == 2);
    CHECK(dst.predmv[0].as_int == 0x12345678);
    CHECK(dst.predmv[1].as_int == 0x87654321);
    CHECK(dst.mds_idx == 42);
    CHECK(dst.drl_ctx[0] == 1);
    CHECK(dst.drl_ctx[1] == 2);
    CHECK(dst.drl_ctx_near[0] == 3);
    CHECK(dst.drl_ctx_near[1] == 4);

    // the palette gate OFF (palette_level 0): the palette write is skipped
    cl::EcBlk dst2{};
    dst2.palette_size[0] = 0xEE;
    dst2.palette_info = &dst_pal;
    cl::moveBlkData(0, entropy::BLOCK_16X16, src, dst2);
    CHECK(dst2.palette_size[0] == 7);   // palette_size copies unconditionally
    CHECK(dst2.palette_size[1] == 3);
    // the color_idx_map poison survives (no palette copy fired)
    CHECK(dst_map[0] == 0x5A);

    // the size gate OFF (bsize 4x4 < BLOCK_8X8)
    std::memset(dst_map, 0xA5, sizeof(dst_map));
    cl::EcBlk dst3{};
    dst3.palette_info = &dst_pal;
    cl::moveBlkData(1, entropy::BLOCK_4X4, src, dst3);
    CHECK(dst_map[0] == 0xA5);

    // the av1xd NULL branch: no copy, no crash, the pointer stays null
    cl::EcBlk dst4{};
    cl::moveBlkData(0, entropy::BLOCK_16X16, src, dst4);
    CHECK(dst4.av1xd == nullptr);
}

// ---------------------------------------------------------------------------
// S4a: update_b's stats walk (coding_loop.c:1597-:1646) + the parked
// mi-map gate (:1690-:1695).
// ---------------------------------------------------------------------------

namespace {
cl::ClPcs MakeStatsPcs(std::uint8_t* sb_intra, std::uint8_t* sb_skip, std::uint8_t* sb_mvp,
                       std::uint32_t* sb_min, std::uint32_t* sb_max) {
    cl::ClPcs pcs{};
    pcs.allintra = 0;
    pcs.sb_size = 64;
    pcs.allow_high_precision_mv = 1;
    pcs.sb_intra = sb_intra;
    pcs.sb_skip = sb_skip;
    pcs.sb_64x64_mvp = sb_mvp;
    pcs.sb_min_sq_size = sb_min;
    pcs.sb_max_sq_size = sb_max;
    return pcs;
}

// the tail walk needs a real final_blk_arr slot (the S4a/S4b slices do
// not observe it, but the reference's :1738-:1751 writes land there)
cl::ClSb MakeDummySb() {
    // one reused dummy sb appends across five updateB calls in the stats walk
    static cl::EcBlk blks[8] = {};
    cl::ClSb sb{};
    sb.final_blk_arr = blks;
    sb.final_blk_cnt = 0;
    return sb;
}

cl::ClEdCtx MakeStatsCtx(std::uint32_t bwidth, std::uint32_t bheight, std::uint32_t sq_size) {
    cl::ClEdCtx ctx{};
    ctx.bwidth = bwidth;
    ctx.bheight = bheight;
    ctx.sq_size = sq_size;
    ctx.sb_index = 2;
    ctx.bypass_encdec = 0;
    return ctx;
}
}  // namespace

TEST_CASE("l6 cl updateB stats walk: the intra arm accumulates and flags sb_intra") {
    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
    cl::ClPcs pcs = MakeStatsPcs(sb_intra, sb_skip, sb_mvp, sb_min, sb_max);
    cl::ClEdCtx ctx = MakeStatsCtx(16, 16, 16);
    cl::ClBlk blk{};
    blk.block_mi.mode = l16_rdo::DC_PRED;
    blk.total_rate = 77;
    blk.block_has_coeff = 1;

    cl::ClSb sb = MakeDummySb(); cl::EcBlk* out = nullptr;
    const bool gate = cl::updateB(pcs, ctx, blk, sb, &out);
    CHECK(gate == true);  // !bypass_encdec -> the parked mi-map call's gate
    CHECK(ctx.tot.tot_intra_coded_area == 256);
    CHECK(sb_intra[2] == 1);
    CHECK(ctx.tot.tot_total_rate == 77);
    CHECK(sb_min[2] == 16);
    CHECK(sb_max[2] == 16);
    CHECK(sb_mvp[2] == 0);   // the intra arm skips the mvp flag
    CHECK(sb_skip[2] == 0);  // has_coeff -> the sb_skip clear is skipped
    CHECK(ctx.tot.tot_skip_coded_area == 0);
}

TEST_CASE("l6 cl updateB stats walk: the inter arm folds hp/zero-mv/mvp bands") {
    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
    cl::ClPcs pcs = MakeStatsPcs(sb_intra, sb_skip, sb_mvp, sb_min, sb_max);

    // zero-MV compound: both refs sub-8 -> tot_cnt_zero_mv
    {
        cl::ClEdCtx ctx = MakeStatsCtx(16, 16, 16);
        cl::ClBlk blk{};
        blk.block_mi.mode = l16_rdo::NEAREST_NEARESTMV;
        blk.block_mi.mv[0][0] = 0;
        blk.block_mi.mv[0][1] = 0;
        blk.block_mi.mv[1][0] = 0;
        blk.block_mi.mv[1][1] = 0;
        blk.block_mi.ref_frame[0] = 1;
        blk.block_mi.ref_frame[1] = 2;
        blk.block_has_coeff = 1;
        cl::ClSb sb = MakeDummySb(); cl::EcBlk* out = nullptr;
        cl::updateB(pcs, ctx, blk, sb, &out);
        CHECK(ctx.tot.tot_cnt_zero_mv == 256);
        CHECK(ctx.tot.tot_hp_coded_area == 0);  // even MVs under allow_hp
        CHECK(sb_intra[2] == 0);
        CHECK(sb_mvp[2] == 0);  // sq_size 16 != sb_size 64
    }
    // half-pel single ref: tot_hp
    {
        cl::ClEdCtx ctx = MakeStatsCtx(64, 64, 64);
        cl::ClBlk blk{};
        blk.block_mi.mode = l16_rdo::NEWMV;
        blk.block_mi.mv[0][0] = 3;
        blk.block_mi.ref_frame[0] = 1;
        blk.block_has_coeff = 1;
        cl::ClSb sb = MakeDummySb(); cl::EcBlk* out = nullptr;
        cl::updateB(pcs, ctx, blk, sb, &out);
        CHECK(ctx.tot.tot_hp_coded_area == 4096);
        CHECK(sb_mvp[2] == 0);  // NEWMV at sq_size == sb_size -> NOT flagged
    }
    // non-NEWMV at the SB square: sb_64x64_mvp flags
    {
        cl::ClEdCtx ctx = MakeStatsCtx(64, 64, 64);
        cl::ClBlk blk{};
        blk.block_mi.mode = l16_rdo::GLOBALMV;
        blk.block_mi.mv[0][0] = 4;
        blk.block_mi.mv[0][1] = 6;
        blk.block_mi.ref_frame[0] = 1;
        blk.block_has_coeff = 1;
        cl::ClSb sb = MakeDummySb(); cl::EcBlk* out = nullptr;
        cl::updateB(pcs, ctx, blk, sb, &out);
        CHECK(ctx.tot.tot_hp_coded_area == 0);  // even MVs
        CHECK(sb_mvp[2] == 1);
        CHECK(ctx.tot.tot_cnt_zero_mv == 4096);  // |4| < 8 && |6| < 8 -> zero-mv, area 64x64
    }
}

TEST_CASE("l6 cl updateB stats walk: the skip/min-max folds and the allintra gate") {    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {1, 1, 1, 1}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
    cl::ClPcs pcs = MakeStatsPcs(sb_intra, sb_skip, sb_mvp, sb_min, sb_max);

    // no coeffs -> tot_skip; then coeffs -> sb_skip clears
    cl::ClEdCtx ctx = MakeStatsCtx(32, 16, 32);
    cl::ClBlk blk{};
    blk.block_mi.mode = l16_rdo::NEWMV;
    blk.block_mi.mv[0][0] = 16;  // sub-8 fails, hp fails
    blk.block_mi.ref_frame[0] = 1;
    blk.block_has_coeff = 0;
    cl::ClSb sb = MakeDummySb(); cl::EcBlk* out = nullptr;
    cl::updateB(pcs, ctx, blk, sb, &out);
    CHECK(ctx.tot.tot_skip_coded_area == 512);
    CHECK(sb_skip[2] == 1);
    CHECK(sb_min[2] == 32);
    CHECK(sb_max[2] == 32);

    blk.block_has_coeff = 1;
    blk.total_rate = 10;
    cl::updateB(pcs, ctx, blk, sb, &out);
    CHECK(ctx.tot.tot_skip_coded_area == 512);
    CHECK(sb_skip[2] == 0);
    CHECK(ctx.tot.tot_total_rate == 10);

    // the min/max fold across two sizes
    cl::ClEdCtx ctx2 = MakeStatsCtx(64, 64, 64);
    cl::updateB(pcs, ctx2, blk, sb, &out);
    CHECK(sb_min[2] == 32);
    CHECK(sb_max[2] == 64);

    // allintra: only total_rate moves
    std::uint8_t sb_intra2[4] = {}, sb_skip2[4] = {}, sb_mvp2[4] = {};
    std::uint32_t sb_min2[4] = {255, 255, 255, 255}, sb_max2[4] = {};
    cl::ClPcs pcs2 = MakeStatsPcs(sb_intra2, sb_skip2, sb_mvp2, sb_min2, sb_max2);
    pcs2.allintra = 1;
    cl::ClEdCtx ctx3 = MakeStatsCtx(16, 16, 16);
    cl::ClBlk blk2{};
    blk2.block_mi.mode = l16_rdo::DC_PRED;
    blk2.total_rate = 5;
    const bool gate = cl::updateB(pcs2, ctx3, blk2, sb, &out);
    CHECK(gate == true);
    CHECK(ctx3.tot.tot_intra_coded_area == 0);
    CHECK(sb_intra2[2] == 0);
    CHECK(sb_min2[2] == 255);
    CHECK(sb_max2[2] == 0);
    CHECK(ctx3.tot.tot_total_rate == 5);

    // the parked mi-map gate: bypass_encdec -> false (fixed_partition
    // blocks the S4b bypass walk - the S4a pcs carries no recon buffers)
    cl::ClEdCtx ctx4 = MakeStatsCtx(16, 16, 16);
    ctx4.bypass_encdec = 1;
    ctx4.fixed_partition = 1;
    const bool gate2 = cl::updateB(pcs2, ctx4, blk2, sb, &out);
    CHECK(gate2 == false);
}



// ---------------------------------------------------------------------------
// S4b: update_b's cdf/bypass walk (coding_loop.c:1648-:1689) - the
// landed copy_recon / copy_qcoeffs / update_coeff_cdf twins assembled
// from the walk's own accumulators.
// ---------------------------------------------------------------------------

namespace {
// The full S4b fixture: a 16x16 block with UV, bypass on, coeffs on.
struct S4bFixture {
    std::vector<std::uint8_t> recon = std::vector<std::uint8_t>(64 * 64 * 2, 0);
    std::vector<std::uint8_t> recon_uv = std::vector<std::uint8_t>(32 * 32 * 2, 0);
    std::vector<std::int32_t> coeff_sb = std::vector<std::int32_t>(4096, 0);
    std::vector<std::int32_t> coeff_tmp = std::vector<std::int32_t>(4096, 0);
    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
    cl::NeighborArrayUnit luma_na{}, cb_na{}, cr_na{};
    std::vector<std::uint8_t> luma_buf = std::vector<std::uint8_t>(64, 0xAA);
    std::vector<std::uint8_t> cb_buf = std::vector<std::uint8_t>(32, 0xAA);
    std::vector<std::uint8_t> cr_buf = std::vector<std::uint8_t>(32, 0xAA);
    l16_rdo::FcTokenCdfs fc{};
    l16_rdo::FcSyntaxCdfs fs{};
    l16_rdo::MdRateEstimationContext me{};
    std::uint8_t levels_buf[16] = {};
    std::int8_t coeff_contexts[16] = {};
    cl::PaletteInfo pal{};
    std::uint8_t pal_map[cl::kMaxPaletteSquare] = {};

    cl::ClPcs pcs{};
    cl::ClEdCtx ctx{};
    cl::ClBlk blk{};

    S4bFixture() {
        pal.color_idx_map = pal_map;

        luma_buf.assign(64, 0xAA);
        cb_buf.assign(32, 0xAA);
        cr_buf.assign(32, 0xAA);
        luma_na.left_array = luma_buf.data();
        luma_na.top_array = luma_buf.data();
        luma_na.granularity_log2 = 2;
        cb_na.left_array = cb_buf.data();
        cb_na.top_array = cb_buf.data();
        cb_na.granularity_log2 = 2;
        cr_na.left_array = cr_buf.data();
        cr_na.top_array = cr_buf.data();
        cr_na.granularity_log2 = 2;

        pcs.allintra = 0;
        pcs.sb_size = 64;
        pcs.allow_high_precision_mv = 1;
        pcs.palette_level = 0;  // the S4b walk slices carry no palette storage
        pcs.aligned_width = 64;
        pcs.aligned_height = 64;
        pcs.sb_intra = sb_intra;
        pcs.sb_skip = sb_skip;
        pcs.sb_64x64_mvp = sb_mvp;
        pcs.sb_min_sq_size = sb_min;
        pcs.sb_max_sq_size = sb_max;
        pcs.recon_y = recon.data();
        pcs.recon_y_stride = 64;
        pcs.recon_u = recon_uv.data();
        pcs.recon_u_stride = 32;
        pcs.recon_v = recon_uv.data() + 512;
        pcs.recon_v_stride = 32;
        pcs.coeff_sb_y = coeff_sb.data();
        pcs.coeff_sb_u = coeff_sb.data() + 1024;
        pcs.coeff_sb_v = coeff_sb.data() + 2048;
        pcs.ep_luma_dc_sign_na_update = &luma_na;
        pcs.ep_cb_dc_sign_na_update = &cb_na;
        pcs.ep_cr_dc_sign_na_update = &cr_na;
        pcs.update_coef = 1;  // the CDF walk lives (the skip-path estimate)
        pcs.ec_ctx = &fc;
        pcs.ec_syntax_ctx = &fs;
        pcs.md_rate_est_ctx = &me;
        pcs.levels_buf = levels_buf;
        pcs.coeff_contexts = coeff_contexts;

        ctx.bsize = entropy::BLOCK_16X16;
        ctx.bwidth = 16;
        ctx.bheight = 16;
        ctx.bwidth_uv = 8;
        ctx.bheight_uv = 8;
        ctx.sq_size = 16;
        ctx.blk_org_x = 16;
        ctx.blk_org_y = 0;
        ctx.sb_index = 2;
        ctx.coded_area_sb_update = 256;
        ctx.coded_area_sb_uv_update = 64;
        ctx.has_uv = 1;
        ctx.bypass_encdec = 1;
        ctx.fixed_partition = 0;
        ctx.bit_depth = 0;  // EB_EIGHT_BIT

        blk.block_mi.tx_depth = 0;
        blk.y_has_coeff = 1;
        blk.u_has_coeff = 1;
        blk.v_has_coeff = 1;
        blk.eob.y[0] = 0;  // the skip-path estimate (the A6C fixture convention)
        blk.eob.u[0] = 0;
        blk.eob.v[0] = 0;
        blk.quant_dc.y[0] = 5;
        blk.quant_dc.u[0] = 6;
        blk.quant_dc.v[0] = 7;
        blk.tx_type[0] = entropy::DCT_DCT;
        blk.tx_type_uv = entropy::DCT_DCT;
        blk.coeff_tmp_y = coeff_tmp.data();
        blk.coeff_tmp_u = coeff_tmp.data() + 256;
        blk.coeff_tmp_v = coeff_tmp.data() + 320;
        blk.recon_tmp_y = recon.data() + 1000;
        blk.recon_tmp_y_stride = 64;
        blk.recon_tmp_u = recon_uv.data() + 100;
        blk.recon_tmp_u_stride = 32;
        blk.recon_tmp_v = recon_uv.data() + 300;
        blk.recon_tmp_v_stride = 32;
        blk.palette_info = &pal;
    }
};
}  // namespace

TEST_CASE("l6 cl updateB bypass walk: the txb loop drives qcoeff copies and the coded-area folds") {
    S4bFixture f;
    // the MD quantized coeffs the copy pulls from (Y [0..255], U [256..319],
    // V [320..383] - disjoint planes)
    for (int i = 0; i < 256; ++i) f.blk.coeff_tmp_y[i] = 100 + i;
    for (int i = 0; i < 64; ++i) f.blk.coeff_tmp_u[i] = 200 + i;
    for (int i = 0; i < 64; ++i) f.blk.coeff_tmp_v[i] = 300 + i;

    cl::ClSb fsb = MakeDummySb(); cl::EcBlk* fout = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, fsb, &fout);


    // one txb (16x16, tx_depth 0): ep_coeff_y = coeff_sb + 256 pulls the
    // MD coeffs; the UV ep slices sit at coded_area_sb_uv_update = 64
    CHECK(f.coeff_sb[256] == 100);
    CHECK(f.coeff_sb[256 + 255] == 100 + 255);
    CHECK(f.coeff_sb[1024 + 64] == 200);
    CHECK(f.coeff_sb[1024 + 64 + 63] == 200 + 63);
    CHECK(f.coeff_sb[2048 + 64] == 300);
    CHECK(f.coeff_sb[2048 + 64 + 63] == 300 + 63);
    // the accumulator folds: coded_area_sb_update 256 -> 512 (one 16x16)
    CHECK(f.ctx.coded_area_sb_update == 256 + 256);
    CHECK(f.ctx.coded_area_sb_uv_update == 64 + 64);
}

TEST_CASE("l6 cl updateB bypass walk: the gates pick which pieces run") {
    // fixed_partition blocks the bypass copy AND the whole walk (the
    // reference gate: update_coef || (bypass && !fixed))
    {
        S4bFixture f;
        f.ctx.fixed_partition = 1;
        f.pcs.update_coef = 0;
        for (int i = 0; i < 256; ++i) f.blk.coeff_tmp_y[i] = 100 + i;
        cl::ClSb fsb = MakeDummySb(); cl::EcBlk* fout = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, fsb, &fout);
        CHECK(f.coeff_sb[256] == 0);  // no qcoeff copy fired
        CHECK(f.ctx.coded_area_sb_update == 256);  // no loop at all
        CHECK(f.ctx.coded_area_sb_uv_update == 64);
    }
    // both gates off (update_coef 0, bypass off): no loop at all
    {
        S4bFixture f;
        f.ctx.bypass_encdec = 0;
        f.pcs.update_coef = 0;
        cl::ClSb fsb = MakeDummySb(); cl::EcBlk* fout = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, fsb, &fout);
        CHECK(f.ctx.coded_area_sb_update == 256);
        CHECK(f.ctx.coded_area_sb_uv_update == 64);
    }
    // update_coef alone (bypass off): the loop runs, no qcoeff copy, and
    // the landed updateCoeffCdf's dc-sign writes land at the txb origin
    {
        S4bFixture f;
        f.ctx.bypass_encdec = 0;
        for (int i = 0; i < 256; ++i) f.blk.coeff_tmp_y[i] = 100 + i;
        cl::ClSb fsb = MakeDummySb(); cl::EcBlk* fout = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, fsb, &fout);
        CHECK(f.coeff_sb[256] == 0);  // bypass off -> no qcoeff copy
        CHECK(f.ctx.coded_area_sb_update == 256 + 256);
        // quant_dc 5 lands on the luma NA at the txb origin (16, 0): 4
        // top units + 4 left units; the uv NAs get 6/7 at (8, 0): 2 units
        CHECK(f.luma_na.top_array[4] == 5);
        CHECK(f.luma_na.top_array[7] == 5);
        CHECK(f.luma_na.left_array[0] == 5);
        CHECK(f.luma_na.left_array[3] == 5);
        CHECK(f.cb_na.top_array[2] == 6);
        CHECK(f.cb_na.top_array[3] == 6);
        CHECK(f.cr_na.top_array[2] == 7);
        CHECK(f.cr_na.left_array[2] == 7);
    }
    // bypass on: the recon copy pulled the MD recon rows into the ep recon
    {
        S4bFixture f;
        std::vector<std::uint8_t> md_recon(64 * 64, 0x77);
        f.blk.recon_tmp_y = md_recon.data();
        f.blk.recon_tmp_y_stride = 64;
        cl::ClSb fsb = MakeDummySb(); cl::EcBlk* fout = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, fsb, &fout);
        CHECK(f.recon[16 + 0 * 64] == 0x77);  // blk_org (16, 0): col 16, row 0
        CHECK(f.recon[16 + 15 * 64 + 15] == 0x77);
        CHECK(f.recon[15] == 0);  // col 15 untouched
        CHECK(f.recon[16 + 16] == 0);  // col 32 untouched
    }
}

// ---------------------------------------------------------------------------
// S4c: update_b's tail - the update_se walk (coding_loop.c:1696-:1734),
// the final-blk copy (:1736-:1751) and the MFMV update (:1752-:1764).
// ---------------------------------------------------------------------------

namespace {
// The update_se fixture: the S4b base + the partition/txfm NAs + the
// threaded-wall recorders (the recorders live in globals because the
// wall callables are plain function pointers).
struct WallRec {
    std::uint8_t segment_id = 0xEE;
    entropy::TxSize tx_size = static_cast<entropy::TxSize>(0xEE);
    std::uint32_t tx_mode = 0xFFFF;
    entropy::BlockSize bsize = static_cast<entropy::BlockSize>(0xEE);
    std::uint8_t skip = 0xEE;
    std::int32_t mi_row = -999;
    std::int32_t mi_col = -999;
    const void* ec_ctx_seen = nullptr;
    int calls = 0;
};
WallRec g_rec;

std::uint64_t recTxSizeBits(const cl::ClPcs&, std::uint8_t segment_id, l16_rdo::MdRateEstimationContext*,
                            motion::amvp::MacroBlockD*, const cl::MbModeInfo*, entropy::TxSize ts,
                            std::uint32_t tx_mode, entropy::BlockSize bs, std::uint8_t skip,
                            entropy::EcFrameContext* ec_ctx, std::uint8_t) {
    g_rec.segment_id = segment_id;
    g_rec.tx_size = ts;
    g_rec.tx_mode = tx_mode;
    g_rec.bsize = bs;
    g_rec.skip = skip;
    g_rec.ec_ctx_seen = ec_ctx;
    ++g_rec.calls;
    return 7;
}
void recUpdateStats(const cl::ClPcs&, const cl::ClBlk*, std::int32_t mi_row, std::int32_t mi_col) {
    g_rec.mi_row = mi_row;
    g_rec.mi_col = mi_col;
    ++g_rec.calls;
}

struct S4cFixture {
    std::vector<std::uint8_t> part_buf = std::vector<std::uint8_t>(64, 0x11);
    std::vector<std::uint8_t> txfm_buf = std::vector<std::uint8_t>(64, 0x22);
    cl::NeighborArrayUnit part_na{}, txfm_na{};
    entropy::EcFrameContext ec{};
    cl::MbModeInfo mmi{};
    cl::PaletteInfo pal{};
    std::uint8_t pal_map[cl::kMaxPaletteSquare] = {};
    cl::PaletteInfo blk_pal{};
    std::uint8_t blk_map[cl::kMaxPaletteSquare] = {};

    cl::ClPcs pcs{};
    cl::ClEdCtx ctx{};
    cl::ClBlk blk{};
    cl::ClSb sb{};
    std::vector<cl::EcBlk> final_blks = std::vector<cl::EcBlk>(4);

    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};

    S4cFixture() {
        g_rec = WallRec{};
        part_na.left_array = part_buf.data();
        part_na.top_array = part_buf.data();
        part_na.granularity_log2 = 2;
        txfm_na.left_array = txfm_buf.data();
        txfm_na.top_array = txfm_buf.data();
        txfm_na.granularity_log2 = 2;
        pcs.update_se = 1;
        pcs.ep_partition_context_na = &part_na;
        pcs.ep_txfm_context_na = &txfm_na;
        pcs.tx_mode = 3;
        pcs.txSizeBitsFn = &recTxSizeBits;
        pcs.updateStatsFn = &recUpdateStats;
        pcs.palette_storage = &pal;
        pcs.palette_map_storage = pal_map;
        pcs.ec_ctx_array_slice = &ec;
        pcs.sb_intra = sb_intra;
        pcs.sb_skip = sb_skip;
        pcs.sb_64x64_mvp = sb_mvp;
        pcs.sb_min_sq_size = sb_min;
        pcs.sb_max_sq_size = sb_max;


        ctx.bsize = entropy::BLOCK_16X16;
        ctx.bwidth = 16;
        ctx.bheight = 16;
        ctx.bwidth_uv = 8;
        ctx.bheight_uv = 8;
        ctx.sq_size = 16;
        ctx.blk_org_x = 40;
        ctx.blk_org_y = 8;
        ctx.sb_index = 1;
        ctx.has_uv = 0;
        ctx.bypass_encdec = 1;
        ctx.fixed_partition = 1;  // block the S4b walk - this slice is the tail
        ctx.sb_ptr = &sb;
        blk.block_mi.tx_depth = 1;
        blk.block_has_coeff = 1;
        blk.segment_id = 4;
        blk.mi0 = nullptr;
        blk.palette_info = &blk_pal;
        blk_pal.color_idx_map = blk_map;
        sb.final_blk_arr = final_blks.data();
        sb.final_blk_cnt = 1;
    }
};
}  // namespace

TEST_CASE("l6 cl updateB update_se walk: the partition/txfm NA writes and the threaded walls") {
    S4cFixture f;
    cl::EcBlk* out = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);

    // partition NA: above written at (40, 8): top[40>>2 .. 40>>2+3] ==
    // partitionContextLookupAbove[16X16]; left[8>>2..] == the left value
    for (int i = 0; i < 4; ++i) {
        CHECK(f.part_na.top_array[(40 >> 2) + i] == cl::partitionContextLookupAbove[entropy::BLOCK_16X16]);
        CHECK(f.part_na.left_array[(8 >> 2) + i] == cl::partitionContextLookupLeft[entropy::BLOCK_16X16]);
    }
    // the xd ctx-window writes: tile_ctx + the txfm ring pointers
    CHECK(f.blk.tile_ctx == &f.ec);
    CHECK(f.blk.above_txfm_context == f.txfm_na.top_array + (40 >> 2));
    CHECK(f.blk.left_txfm_context == f.txfm_na.left_array + (8 >> 2));
    // the threaded walls received the derived args
    CHECK(g_rec.segment_id == 4);
    CHECK(g_rec.tx_size == entropy::txDepthToTxSize[1][entropy::BLOCK_16X16]);
    CHECK(g_rec.tx_mode == 3);
    CHECK(g_rec.bsize == entropy::BLOCK_16X16);
    CHECK(g_rec.skip == 0);  // !block_has_coeff
    CHECK(g_rec.mi_row == 2);
    CHECK(g_rec.mi_col == 10);
    CHECK(g_rec.ec_ctx_seen == &f.ec);
    CHECK(g_rec.calls == 2);
}

TEST_CASE("l6 cl updateB tail: the final-blk copy + the palette gate") {
    S4cFixture f;
    f.pcs.update_se = 0;  // the tail slice only
    f.pcs.palette_level = 1;
    f.sb.av1xd = reinterpret_cast<motion::amvp::MacroBlockD*>(0x1);
    f.blk.qindex = 55;
    f.blk.mds_idx = 12;
    f.blk.total_rate = 9;
    f.ctx.tot.tot_total_rate = 0;

    cl::EcBlk* out = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);

    CHECK(out == &f.final_blks[1]);
    // the palette gate ON (palette_level 1, 16x16): the caller-owned
    // palette + map landed on the final blk
    CHECK(f.final_blks[1].palette_info == &f.pal);
    CHECK(f.final_blks[1].palette_info->color_idx_map == f.pal_map);
    CHECK(f.final_blks[1].qindex == 55);
    CHECK(f.final_blks[1].mds_idx == 12);
    CHECK(f.sb.final_blk_cnt == 2);
    CHECK(f.final_blks[1].av1xd == f.sb.av1xd);  // the :1751 pointer assignment
    CHECK(f.ctx.tot.tot_total_rate == 9);

    // the palette gate OFF (palette_level 0): palette_info = NULL
    S4cFixture f2;
    f2.pcs.update_se = 0;
    f2.pcs.palette_level = 0;
    cl::EcBlk* out2 = nullptr;
    cl::updateB(f2.pcs, f2.ctx, f2.blk, f2.sb, &out2);
    CHECK(f2.final_blks[1].palette_info == nullptr);
    CHECK(f2.sb.final_blk_cnt == 2);
}

TEST_CASE("l6 cl updateB tail: the MFMV arm feeds the landed av1CopyFrameMvs") {
    S4cFixture f;
    f.pcs.update_se = 0;
    f.pcs.mfmv_enabled = 1;
    f.pcs.slice_type = 2;  // B_SLICE
    f.pcs.is_ref = 1;
    f.pcs.mi_stride = 20;
    f.pcs.cm_mi_rows = 20;
    f.pcs.cm_mi_cols = 20;
    f.pcs.mi_grid_entry = &f.mmi;
    f.mmi.block_mi.mode = l16_rdo::NEWMV;
    f.mmi.block_mi.ref_frame[0] = 1;
    f.mmi.block_mi.ref_frame[1] = 0;
    f.mmi.block_mi.mv[0][0] = 100;
    f.mmi.block_mi.mv[0][1] = -50;
    std::vector<std::int32_t> fmvs_ref(64, -99);
    std::vector<std::uint32_t> fmvs_mv(64, 0xFFFFFFFF);
    f.pcs.frame_mvs_ref_frame = fmvs_ref.data();
    f.pcs.frame_mvs_mv = fmvs_mv.data();
    f.pcs.frame_mvs_stride = 8;
    static const std::int8_t sides[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    f.pcs.ref_frame_side = sides;

    cl::EcBlk* out = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);

    // mi_row = 8>>2 = 2, mi_col = 40>>2 = 10; x_mis = min(16>>2, 20-10)=4,
    // y_mis = min(16>>2, 20-2)=4; the landed av1CopyFrameMvs wrote the
    // (mi_row>>1, mi_col>>1) = (1, 5) 2x2 tile: ref LAST (1), mv packed
    const std::size_t base = 1 * 8 + 5;
    for (int h = 0; h < 2; ++h) {
        for (int w = 0; w < 2; ++w) {
            const std::size_t at = base + h * 8 + w;
            CHECK(fmvs_ref[at] == 1);
            motion::amvp::Mv mv{};
            mv.as_int = fmvs_mv[at];
            CHECK(mv.x == 100);
            CHECK(mv.y == -50);
        }
    }
    CHECK(fmvs_ref[base + 2] == -99);  // outside the 2x2 tile
}

TEST_CASE("l6 cl updateB tail: the MFMV gate arms (I-slice / non-ref / disabled)") {
    S4cFixture f;
    f.pcs.update_se = 0;
    f.pcs.mfmv_enabled = 1;
    f.pcs.slice_type = 2;
    f.pcs.is_ref = 1;
    f.pcs.mi_grid_entry = &f.mmi;
    std::vector<std::int32_t> fmvs_ref(64, -99);
    std::vector<std::uint32_t> fmvs_mv(64, 0xFFFFFFFF);
    f.pcs.frame_mvs_ref_frame = fmvs_ref.data();
    f.pcs.frame_mvs_mv = fmvs_mv.data();
    f.pcs.frame_mvs_stride = 8;
    static const std::int8_t sides[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    f.pcs.ref_frame_side = sides;

    // I_SLICE: no MFMV write
    f.pcs.slice_type = 0;
    cl::EcBlk* out = nullptr;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);
    CHECK(fmvs_ref[13] == -99);

    // is_ref 0: no write
    f.pcs.slice_type = 2;
    f.pcs.is_ref = 0;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);
    CHECK(fmvs_ref[13] == -99);

    // mfmv disabled: no write
    f.pcs.is_ref = 1;
    f.pcs.mfmv_enabled = 0;
    cl::updateB(f.pcs, f.ctx, f.blk, f.sb, &out);
    CHECK(fmvs_ref[13] == -99);
}

TEST_CASE("l6 cl ecRtimeAllocPaletteInfo assigns the caller-owned palette + map") {
    cl::EcBlk blk{};
    cl::PaletteInfo pal{};
    std::uint8_t map[cl::kMaxPaletteSquare] = {};
    cl::ecRtimeAllocPaletteInfo(&blk, &pal, map);
    CHECK(blk.palette_info == &pal);
    CHECK(blk.palette_info->color_idx_map == map);
}

// ---------------------------------------------------------------------------
// S5: av1_encode_generate_recon (coding_loop.c:596-:679) - the landed
// mdc::invTransformReconWrapper dispatched by the has_coeff/skip gates.
// ---------------------------------------------------------------------------

namespace {
struct S5Fixture {
    cl::ClBlk blk{};
    std::vector<std::uint8_t> pred = std::vector<std::uint8_t>(64 * 64, 0x40);
    std::vector<std::uint8_t> pred_uv = std::vector<std::uint8_t>(32 * 32, 0x40);
    std::vector<std::int32_t> res = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> res_uv = std::vector<std::int32_t>(32 * 32, 0);
    std::uint16_t eobs[3] = {4, 4, 4};

    cl::EncodeReconCarrier MakeCarrier(std::uint32_t mask) {
        cl::EncodeReconCarrier c{};
        c.blk = &blk;
        c.bsize = entropy::BLOCK_8X8;
        c.txb_itr = 0;
        c.coded_area_sb = 0;
        c.coded_area_sb_uv = 0;
        c.hbd = 0;
        c.lossless = 0;
        c.pred_y = pred.data();
        c.pred_y_stride = 64;
        c.pred_u = pred_uv.data();
        c.pred_u_stride = 32;
        c.pred_v = pred_uv.data() + 512;
        c.pred_v_stride = 32;
        c.res_y = res.data();
        c.res_u = res_uv.data();
        c.res_v = res_uv.data() + 128;
        c.component_mask = mask;
        c.eob = eobs;
        return c;
    }
};
}  // namespace

TEST_CASE("l6 cl encodeGenerateRecon: the 4x4 luma recon equals the landed wrapper applied in place") {
    S5Fixture f;
    f.blk.y_has_coeff = 1;
    f.blk.u_has_coeff = 1;
    f.blk.v_has_coeff = 1;
    f.blk.tx_type[0] = entropy::DCT_DCT;
    f.blk.tx_type_uv = entropy::DCT_DCT;
    for (int i = 0; i < 4; ++i) f.res[i] = 10 + i;  // the eob-4 residual row

    // the oracle: the landed wrapper applied at the same (12, 20) on a copy
    std::vector<std::uint8_t> want = f.pred;
    mdc::invTransformReconWrapper(f.res.data(), 0, want.data(), 20 * 64 + 12, 64, want.data(), 20 * 64 + 12, 64,
                                  false, entropy::TX_4X4, entropy::DCT_DCT, 4, false);


    cl::EncodeReconCarrier c = f.MakeCarrier(cl::kPictureBufferDescLumaMask);
    cl::encodeGenerateRecon(c, 12, 20);
    // the recon lands at org (12, 20): 4x4
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const std::size_t at = 20 * 64 + 12 + i * 64 + j;
            CHECK(f.pred[at] == want[at]);
        }
    }
    CHECK(f.pred[0] == 0x40);  // outside the 4x4 untouched
}

TEST_CASE("l6 cl encodeGenerateRecon: the chroma arm at the ROUND_UV origin and the gate arms") {
    S5Fixture f;
    f.blk.y_has_coeff = 0;
    f.blk.u_has_coeff = 1;
    f.blk.v_has_coeff = 1;
    f.blk.tx_type[0] = entropy::DCT_DCT;
    f.blk.tx_type_uv = entropy::DCT_DCT;
    for (int i = 0; i < 4; ++i) f.res_uv[i] = 7 + i;
    for (int i = 0; i < 4; ++i) f.res_uv[128 + i] = 7 + i;  // the Cr plane coeffs

    std::vector<std::uint8_t> want = f.pred_uv;
    mdc::invTransformReconWrapper(f.res_uv.data(), 0, want.data(), 4 * 32 + 0, 32, want.data(), 4 * 32 + 0, 32,
                                  false, entropy::TX_4X4, entropy::DCT_DCT, 4, false);

    // org (6, 10): ROUND_UV(6) = 0, ROUND_UV(10) = 8 -> cb offset (0, 4)
    cl::EncodeReconCarrier c = f.MakeCarrier(cl::kPictureBufferDescChromaMask);
    cl::encodeGenerateRecon(c, 6, 10);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const std::size_t at_cb = 4 * 32 + 0 + i * 32 + j;
            CHECK(f.pred_uv[at_cb] == want[at_cb]);
            const std::size_t at_cr = 512 + at_cb;
            CHECK(f.pred_uv[at_cr] == want[at_cb]);
        }
    }

    // the skip_mode gate: the recon write is skipped
    S5Fixture f2;
    f2.blk.y_has_coeff = 1;
    f2.blk.block_mi.skip_mode = 1;
    cl::EncodeReconCarrier c2 = f2.MakeCarrier(cl::kPictureBufferDescFullMask);
    cl::encodeGenerateRecon(c2, 0, 0);
    CHECK(f2.pred[0] == 0x40);

    // the has_coeff gate: no coeffs -> no write
    S5Fixture f3;
    cl::EncodeReconCarrier c3 = f3.MakeCarrier(cl::kPictureBufferDescFullMask);
    cl::encodeGenerateRecon(c3, 0, 0);
    CHECK(f3.pred[0] == 0x40);
}

// ---------------------------------------------------------------------------
// S6: av1_encode_loop (coding_loop.c:307-:575) - the residual/estimate/
// quantize walk with the threaded walls recorded.
// ---------------------------------------------------------------------------

namespace {
struct S6Rec {
    const std::int16_t* est_residual[3] = {nullptr, nullptr, nullptr};
    std::uint32_t est_stride[3] = {};
    std::int32_t* est_coeff[3] = {nullptr, nullptr, nullptr};
    entropy::TxSize est_tx[3] = {};
    int est_component[3] = {};
    int est_calls = 0;
    const std::int32_t* q_coeff[3] = {nullptr, nullptr, nullptr};
    std::int32_t* q_quant[3] = {nullptr, nullptr, nullptr};
    std::int32_t* q_recon[3] = {nullptr, nullptr, nullptr};
    std::uint32_t q_qindex[3] = {};
    std::int32_t q_seg_qp[3] = {};
    entropy::TxSize q_tx[3] = {};
    std::uint16_t* q_eob[3] = {nullptr, nullptr, nullptr};
    std::uint32_t q_component[3] = {};
    entropy::TxType q_tx_type[3] = {};
    std::int16_t q_skip_ctx[3] = {};
    std::int16_t q_dc_ctx[3] = {};
    l16_rdo::PredictionMode q_mode[3] = {};
    std::uint32_t q_lambda[3] = {};
    int q_calls = 0;
    int cfl_calls = 0;
    int tune_calls = 0;
    int ssim_calls = 0;
    std::int32_t ssim_mi_row = -1;
    std::int32_t ssim_mi_col = -1;
};
S6Rec g_s6;
std::uint8_t g_s6_eob_out = 2;

void recEstimate(const cl::ClPcs&, const cl::ClEdCtx&, const cl::EstimateTransformArgs& a) {
    g_s6.est_residual[g_s6.est_calls] = a.residual;
    g_s6.est_stride[g_s6.est_calls] = a.residual_stride;
    g_s6.est_coeff[g_s6.est_calls] = a.coeff_buffer;
    g_s6.est_tx[g_s6.est_calls] = a.tx_size;
    g_s6.est_component[g_s6.est_calls] = a.component_type;
    *a.three_quad_energy = 42;
    ++g_s6.est_calls;
}

std::uint8_t recQuantize(const cl::ClPcs&, const cl::ClEdCtx&, const cl::QuantizeInvQuantizeArgs& a) {
    g_s6.q_coeff[g_s6.q_calls] = a.coeff;
    g_s6.q_quant[g_s6.q_calls] = a.quant_coeff;
    g_s6.q_recon[g_s6.q_calls] = a.recon_coeff;
    g_s6.q_qindex[g_s6.q_calls] = a.qindex;
    g_s6.q_seg_qp[g_s6.q_calls] = a.segmentation_qp_offset;
    g_s6.q_tx[g_s6.q_calls] = a.txsize;
    g_s6.q_eob[g_s6.q_calls] = a.eob;
    g_s6.q_component[g_s6.q_calls] = a.component_type;
    g_s6.q_tx_type[g_s6.q_calls] = a.tx_type;
    g_s6.q_skip_ctx[g_s6.q_calls] = a.txb_skip_context;
    g_s6.q_dc_ctx[g_s6.q_calls] = a.dc_sign_context;
    g_s6.q_mode[g_s6.q_calls] = a.pred_mode;
    g_s6.q_lambda[g_s6.q_calls] = a.lambda;
    ++g_s6.q_calls;
    *a.eob = g_s6_eob_out;
    return 3;
}
void recCfl(const cl::ClEdCtx&) {
    ++g_s6.cfl_calls;
}
void recTune(const cl::ClEdCtx&) {
    ++g_s6.tune_calls;
}
void recSsim(const cl::ClEdCtx&, std::int32_t mi_row, std::int32_t mi_col) {
    ++g_s6.ssim_calls;
    g_s6.ssim_mi_row = mi_row;
    g_s6.ssim_mi_col = mi_col;
}

struct S6Fixture {
    cl::ClBlk blk{};
    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    std::vector<std::uint8_t> input = std::vector<std::uint8_t>(64 * 64, 200);
    std::vector<std::uint8_t> pred = std::vector<std::uint8_t>(64 * 64, 64);
    std::vector<std::uint8_t> pred_uv = std::vector<std::uint8_t>(64 * 64, 64);
    std::vector<std::int16_t> residual = std::vector<std::int16_t>(64 * 64, 0);
    std::vector<std::int32_t> transform = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> coeff_sb = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> inverse_quant = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> transform_uv = std::vector<std::int32_t>(32 * 32, 0);
    std::vector<std::int32_t> coeff_sb_uv = std::vector<std::int32_t>(32 * 32, 0);
    std::vector<std::int32_t> inverse_quant_uv = std::vector<std::int32_t>(32 * 32, 0);

    S6Fixture() {
        g_s6 = S6Rec{};
        g_s6_eob_out = 2;
        blk.block_mi.mode = l16_rdo::DC_PRED;
        blk.block_mi.uv_mode = entropy::UV_DC_PRED;
        blk.tx_type[0] = entropy::DCT_DCT;
        blk.tx_type_uv = entropy::DCT_DCT;
        ed.bsize = entropy::BLOCK_4X4;
        ed.bwidth = 4;
        ed.bheight = 4;
        ed.bwidth_uv = 4;
        ed.bheight_uv = 4;
        ed.bit_depth = 0;
        ed.md_blk_org_x = 40;
        ed.md_blk_org_y = 24;
    }

    cl::EncodeLoopCarrier MakeCarrier() {
        cl::EncodeLoopCarrier c{};
        c.pcs = &pcs;
        c.ed = &ed;
        c.blk = &blk;
        c.bsize = entropy::BLOCK_4X4;
        c.bwidth = 4;
        c.bheight = 4;
        c.bwidth_uv = 4;
        c.bheight_uv = 4;
        c.txb_itr = 0;
        c.coded_area_sb = 16;
        c.coded_area_sb_uv = 8;
        c.is_16bit = 0;
        c.bit_depth = 0;
        c.md_skip_blk = 0;
        c.component_mask = cl::kPictureBufferDescFullMask;
        c.sb_origin_x = 8;
        c.sb_origin_y = 8;
        c.md_blk_org_x = 40;
        c.md_blk_org_y = 24;
        c.input_y = input.data();
        c.input_y_stride = 64;
        c.input_u = input.data();
        c.input_u_stride = 64;
        c.input_v = input.data();
        c.input_v_stride = 64;
        c.pred_y = pred.data();
        c.pred_y_stride = 64;
        c.pred_u = pred_uv.data();
        c.pred_u_stride = 64;
        c.pred_v = pred_uv.data() + 512;
        c.pred_v_stride = 64;
        c.coeff_sb_y = coeff_sb.data();
        c.coeff_sb_u = coeff_sb_uv.data();
        c.coeff_sb_v = coeff_sb_uv.data() + 256;
        c.residual_y = residual.data();
        c.residual_y_stride = 64;
        c.residual_u = residual.data() + 1024;
        c.residual_u_stride = 64;
        c.residual_v = residual.data() + 2048;
        c.residual_v_stride = 64;
        c.transform_y = transform.data();
        c.transform_u = transform_uv.data();
        c.transform_v = transform_uv.data() + 512;
        c.inverse_quant_y = inverse_quant.data();
        c.inverse_quant_u = inverse_quant_uv.data();
        c.inverse_quant_v = inverse_quant_uv.data() + 256;
        c.qindex = 77;
        c.seg_qp = 5;
        c.full_lambda_md[0] = 1111;
        c.full_lambda_md[1] = 2222;
        c.luma_txb_skip_context = 1;
        c.luma_dc_sign_context = 2;
        c.cb_txb_skip_context = 3;
        c.cb_dc_sign_context = 4;
        c.cr_txb_skip_context = 5;
        c.cr_dc_sign_context = 6;
        c.estimateTransformFn = &recEstimate;
        c.quantizeInvQuantizeFn = &recQuantize;
        c.tuneLambdaFn = &recTune;
        c.ssimRdmultFn = &recSsim;
        c.cflPredFn = &recCfl;
        return c;
    }
};
}  // namespace

TEST_CASE("l6 cl encodeLoop: the residual/estimate/quantize chain at the derived offsets") {
    S6Fixture f;
    cl::EncodeLoopCarrier c = f.MakeCarrier();
    std::uint16_t eob[3] = {0, 0, 0};
    cl::encodeLoop(c, 12, 20, eob);

    // the residual kernel (landed): input - pred over the 4x4 at the tx
    // origin; tx_org = (12-8, 20-8) = (4, 12) -> scratch = 4 + 12*64 = 772
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            CHECK(f.residual[772 + i * 64 + j] == 136);
        }
    }
    // the estimate args: the residual AT the scratch, the coeff at the
    // coded area, the 4x4 tx, the luma plane
    CHECK(g_s6.est_residual[0] == f.residual.data() + 772);
    CHECK(g_s6.est_stride[0] == 64);
    CHECK(g_s6.est_coeff[0] == f.transform.data() + 16);
    CHECK(g_s6.est_tx[0] == entropy::TX_4X4);
    CHECK(g_s6.est_component[0] == 0);
    // the quantize args
    CHECK(g_s6.q_coeff[0] == f.transform.data() + 16);
    CHECK(g_s6.q_quant[0] == f.coeff_sb.data() + 16);
    CHECK(g_s6.q_recon[0] == f.inverse_quant.data() + 16);
    CHECK(g_s6.q_qindex[0] == 77);
    CHECK(g_s6.q_seg_qp[0] == 5);
    CHECK(g_s6.q_tx[0] == entropy::TX_4X4);
    CHECK(g_s6.q_eob[0] == &eob[0]);
    CHECK(g_s6.q_component[0] == 0);
    CHECK(g_s6.q_tx_type[0] == entropy::DCT_DCT);
    CHECK(g_s6.q_skip_ctx[0] == 1);
    CHECK(g_s6.q_dc_ctx[0] == 2);
    CHECK(g_s6.q_mode[0] == l16_rdo::DC_PRED);
    CHECK(g_s6.q_lambda[0] == 1111);  // the 8-bit lambda slot
    // the writes: quant_dc/eob/has_coeff
    CHECK(f.blk.quant_dc.y[0] == 3);
    CHECK(f.blk.eob.y[0] == 2);
    CHECK((f.blk.y_has_coeff & 1) == 1);
    // the chroma chain at the ROUND_UV offsets: tx_org (4, 12) ->
    // roundUv(4) = 0, roundUv(12) = 8 -> scratch_cb = 0/2 + 8/2*64 = 256
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            CHECK(f.residual[1024 + 256 + i * 64 + j] == 136);
        }
    }
    CHECK(g_s6.q_component[2] == 2);  // the LAST quantize call is the Cr plane
    CHECK(g_s6.est_calls == 3);       // luma + cb + cr
    CHECK(g_s6.q_calls == 3);
    CHECK(f.blk.quant_dc.u[0] == 3);
    CHECK(f.blk.quant_dc.v[0] == 3);
    CHECK(f.blk.eob.u[0] == 2);
    CHECK(f.blk.eob.v[0] == 2);
    CHECK((f.blk.u_has_coeff & 1) == 1);
    CHECK((f.blk.v_has_coeff & 1) == 1);
    CHECK(c.three_quad_energy == 42);
    // no tune branch, no cfl
    CHECK(g_s6.tune_calls == 0);
    CHECK(g_s6.ssim_calls == 0);
    CHECK(g_s6.cfl_calls == 0);
}

TEST_CASE("l6 cl encodeLoop: the md_skip_blk path zeroes the chain") {
    S6Fixture f;
    cl::EncodeLoopCarrier c = f.MakeCarrier();
    c.md_skip_blk = 1;
    std::uint16_t eob[3] = {9, 9, 9};
    cl::encodeLoop(c, 12, 20, eob);
    CHECK(eob[0] == 0);
    CHECK(eob[1] == 0);
    CHECK(eob[2] == 0);
    CHECK(f.blk.quant_dc.y[0] == 0);
    CHECK(f.blk.quant_dc.u[0] == 0);
    CHECK(f.blk.quant_dc.v[0] == 0);
    CHECK(f.blk.eob.y[0] == 0);
    CHECK(f.blk.eob.u[0] == 0);
    CHECK(f.blk.eob.v[0] == 0);
    CHECK((f.blk.y_has_coeff & 1) == 0);
    CHECK(g_s6.est_calls == 0);
    CHECK(g_s6.q_calls == 0);
}

TEST_CASE("l6 cl encodeLoop: the eob-0 tx-type reset and the inter chroma follow") {
    // the inter block at txb 0: both the luma type and tx_type_uv reset
    S6Fixture f;
    f.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f.blk.block_mi.ref_frame[0] = 1;
    f.blk.tx_type[0] = entropy::ADST_ADST;
    f.blk.tx_type_uv = entropy::ADST_ADST;
    g_s6_eob_out = 0;  // the zero-eob quantize wall (after the ctor's reset)
    cl::EncodeLoopCarrier c = f.MakeCarrier();
    std::uint16_t eob[3] = {0, 0, 0};
    cl::encodeLoop(c, 12, 20, eob);
    CHECK(f.blk.tx_type[0] == entropy::DCT_DCT);
    CHECK(f.blk.tx_type_uv == entropy::DCT_DCT);

    // the intra block: only the luma type resets
    S6Fixture f2;
    f2.blk.tx_type[0] = entropy::ADST_ADST;
    f2.blk.tx_type_uv = entropy::ADST_ADST;
    g_s6_eob_out = 0;
    cl::EncodeLoopCarrier c2 = f2.MakeCarrier();
    cl::encodeLoop(c2, 12, 20, eob);
    CHECK(f2.blk.tx_type[0] == entropy::DCT_DCT);
    CHECK(f2.blk.tx_type_uv == entropy::ADST_ADST);

    // the non-zero eob keeps the type
    g_s6_eob_out = 2;
    S6Fixture f3;
    f3.blk.tx_type[0] = entropy::ADST_ADST;
    cl::EncodeLoopCarrier c3 = f3.MakeCarrier();
    cl::encodeLoop(c3, 12, 20, eob);
    CHECK(f3.blk.tx_type[0] == entropy::ADST_ADST);
}

TEST_CASE("l6 cl encodeLoop: the CFL dispatch gate and the tune branches") {
    // intra + UV_CFL_PRED -> the cfl callable fires
    S6Fixture f;
    f.blk.block_mi.uv_mode = entropy::UV_CFL_PRED;
    cl::EncodeLoopCarrier c = f.MakeCarrier();
    std::uint16_t eob[3] = {0, 0, 0};
    cl::encodeLoop(c, 12, 20, eob);
    CHECK(g_s6.cfl_calls == 1);

    // the inter block with UV_CFL_PRED: no cfl
    S6Fixture f2;
    f2.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f2.blk.block_mi.uv_mode = entropy::UV_CFL_PRED;
    cl::EncodeLoopCarrier c2 = f2.MakeCarrier();
    const int cfl_before = g_s6.cfl_calls;
    cl::encodeLoop(c2, 12, 20, eob);
    CHECK(g_s6.cfl_calls == cfl_before);  // unchanged (no second call)

    // the lambda-tune branch
    S6Fixture f3;
    f3.ed.blk_org_x = 40;
    f3.ed.blk_org_y = 24;
    cl::EncodeLoopCarrier c3 = f3.MakeCarrier();
    c3.blk_lambda_tuning = 1;
    cl::encodeLoop(c3, 12, 20, eob);
    CHECK(g_s6.tune_calls == 1);
    CHECK(g_s6.ssim_calls == 0);

    // the ssim branch (tune == TUNE_SSIM): the mi fold
    S6Fixture f4;
    f4.ed.blk_org_x = 40;
    f4.ed.blk_org_y = 24;
    cl::EncodeLoopCarrier c4 = f4.MakeCarrier();
    c4.tune = cl::kTuneSsim;
    cl::encodeLoop(c4, 12, 20, eob);
    CHECK(g_s6.ssim_calls == 1);
    CHECK(g_s6.ssim_mi_row == 6);
    CHECK(g_s6.ssim_mi_col == 10);
}

// ---------------------------------------------------------------------------
// S7: perform_intra_coding_loop (coding_loop.c:722-:1034) - the txb
// walk with the neighbour gathers, the predict wall and the landed
// encode/recon twins.
// ---------------------------------------------------------------------------

namespace {
struct S7Rec {
    // the predict calls (up to 3: luma + the two chroma planes)
    cl::PredictIntraBlockArgs pi[3];
    int pi_calls = 0;
    // the encode-loop chain (via the estimate/quantize recorders)
    const std::int16_t* est_residual[3] = {nullptr, nullptr, nullptr};
    entropy::TxSize est_tx[3] = {};
    int est_calls = 0;
    int q_calls = 0;
    std::uint16_t* q_eob[3] = {nullptr, nullptr, nullptr};
};
S7Rec g_s7;

std::uint8_t g_s7_top[3][131] = {};
std::uint8_t g_s7_left[3][131] = {};

void recPredict(const cl::ClEdCtx&, const cl::PredictIntraBlockArgs& a, std::uint8_t*, std::uint32_t, std::uint8_t*,
                std::uint32_t, std::uint8_t*, std::uint32_t) {
    if (g_s7.pi_calls < 3) {
        g_s7.pi[g_s7.pi_calls] = a;
        // the gather buffers are walk-iteration locals: snapshot them
        // (the [0] slot is the topleft corner at top_neigh[-1])
        std::memcpy(g_s7_top[g_s7.pi_calls], a.top_neigh - 1, 131);
        std::memcpy(g_s7_left[g_s7.pi_calls], a.left_neigh - 1, 131);
    }
    ++g_s7.pi_calls;
}
void recEstimate7(const cl::ClPcs&, const cl::ClEdCtx&, const cl::EstimateTransformArgs& a) {
    if (g_s7.est_calls < 3) {
        g_s7.est_residual[g_s7.est_calls] = a.residual;
        g_s7.est_tx[g_s7.est_calls] = a.tx_size;
    }
    ++g_s7.est_calls;
    *a.three_quad_energy = 7;
}
std::uint8_t recQuantize7(const cl::ClPcs&, const cl::ClEdCtx&, const cl::QuantizeInvQuantizeArgs& a) {
    if (g_s7.q_calls < 3) g_s7.q_eob[g_s7.q_calls] = a.eob;
    ++g_s7.q_calls;
    *a.eob = 3;
    return 4;
}

struct S7Fixture {
    cl::ClBlk blk{};
    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    cl::PaletteInfo pal{};
    std::uint8_t pal_map[cl::kMaxPaletteSquare] = {};
    cl::NeighborArrayUnit luma_recon{}, cb_recon{}, cr_recon{};
    cl::NeighborArrayUnit luma_dcs{}, cb_dcs{}, cr_dcs{};
    std::vector<std::uint8_t> luma_recon_buf = std::vector<std::uint8_t>(4096, 0);
    std::vector<std::uint8_t> cb_recon_buf = std::vector<std::uint8_t>(2048, 0);
    std::vector<std::uint8_t> cr_recon_buf = std::vector<std::uint8_t>(2048, 0);
    std::vector<std::uint8_t> luma_dcs_buf = std::vector<std::uint8_t>(1024, 0x10);
    std::vector<std::uint8_t> cb_dcs_buf = std::vector<std::uint8_t>(512, 0x80);
    std::vector<std::uint8_t> cr_dcs_buf = std::vector<std::uint8_t>(512, 0x80);
    std::vector<std::uint8_t> recon = std::vector<std::uint8_t>(64 * 64, 64);
    std::vector<std::uint8_t> recon_uv = std::vector<std::uint8_t>(64 * 64, 64);
    std::vector<std::uint8_t> input = std::vector<std::uint8_t>(64 * 64, 200);
    std::vector<std::int16_t> residual = std::vector<std::int16_t>(64 * 64, 0);
    std::vector<std::int32_t> transform = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> inverse_quant = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> coeff_sb = std::vector<std::int32_t>(64 * 64, 0);

    S7Fixture() {
        pipeline::buildTxOrg();  // the txOrg table is built at init (the A6C convention)
        pal.color_idx_map = pal_map;
        g_s7 = S7Rec{};
        luma_recon.top_array = luma_recon_buf.data();
        luma_recon.left_array = luma_recon_buf.data() + 1024;
        luma_recon.top_left_array = luma_recon_buf.data() + 2048;
        luma_recon.granularity_log2 = 1;  // the sample NA
        luma_recon.unit_size = 1;
        luma_recon.left_array_size = 64;  // the SB-height left extent
        cb_recon.top_array = cb_recon_buf.data();
        cb_recon.left_array = cb_recon_buf.data() + 512;
        cb_recon.top_left_array = cb_recon_buf.data() + 1024;
        cb_recon.granularity_log2 = 1;
        cb_recon.unit_size = 1;
        cb_recon.left_array_size = 32;
        cr_recon.top_array = cr_recon_buf.data();
        cr_recon.left_array = cr_recon_buf.data() + 512;
        cr_recon.top_left_array = cr_recon_buf.data() + 1024;
        cr_recon.granularity_log2 = 1;
        cr_recon.unit_size = 1;
        cr_recon.left_array_size = 32;
        luma_dcs.top_array = luma_dcs_buf.data();
        luma_dcs.left_array = luma_dcs_buf.data() + 256;
        luma_dcs.granularity_log2 = 2;
        cb_dcs.top_array = cb_dcs_buf.data();
        cb_dcs.left_array = cb_dcs_buf.data() + 128;
        cb_dcs.granularity_log2 = 2;
        cr_dcs.top_array = cr_dcs_buf.data();
        cr_dcs.left_array = cr_dcs_buf.data() + 128;
        cr_dcs.granularity_log2 = 2;
        // seed the recon NA: the top row bytes 0x5A..., the left column
        // 0xA5..., the topleft at [left_size + 32 - 16] = 0x33 (the
        // gather positions are the PIXEL indexes: the txb origin
        // (32, 16))
        for (int i = 0; i < 64; ++i) luma_recon_buf[i] = static_cast<std::uint8_t>(0x5A + (i % 16));
        for (int i = 0; i < 64; ++i) luma_recon_buf[1024 + i] = static_cast<std::uint8_t>(0xA5 + (i % 16));
        luma_recon_buf[2048 + 72] = 0x33;  // the gather's topleft slot
        pcs.aligned_width = 64;
        pcs.aligned_height = 64;
        blk.block_mi.mode = l16_rdo::DC_PRED;
        blk.block_mi.uv_mode = entropy::UV_DC_PRED;
        blk.block_mi.tx_depth = 0;
        blk.qindex = 60;
        ed.bit_depth = 0;
    }

    cl::IntraCodingLoopCarrier MakeCarrier() {
        cl::IntraCodingLoopCarrier c{};
        c.pcs = &pcs;
        c.ed = &ed;
        c.blk = &blk;
        c.bsize = entropy::BLOCK_16X16;
        c.blk_org_x = 32;
        c.blk_org_y = 16;
        c.bwidth_uv = 8;
        c.bheight_uv = 8;
        c.is_16bit = 0;
        c.bit_depth = 0;
        c.has_uv = 1;
        c.shape = 0;
        c.txb_itr = 0;
        c.coded_area_sb = 64;
        c.coded_area_sb_uv = 16;
        c.ep_luma_recon_na = &luma_recon;
        c.ep_cb_recon_na = &cb_recon;
        c.ep_cr_recon_na = &cr_recon;
        c.ep_luma_dc_sign_na = &luma_dcs;
        c.ep_cb_dc_sign_na = &cb_dcs;
        c.ep_cr_dc_sign_na = &cr_dcs;
        c.coeff_sb_y = coeff_sb.data();
        c.coeff_sb_u = coeff_sb.data() + 1024;
        c.coeff_sb_v = coeff_sb.data() + 2048;
        c.recon_y = recon.data();
        c.recon_y_stride = 64;
        c.recon_u = recon_uv.data();
        c.recon_u_stride = 32;
        c.recon_v = recon_uv.data() + 512;
        c.recon_v_stride = 32;
        c.input_y = input.data();
        c.input_y_stride = 64;
        c.input_u = input.data();
        c.input_u_stride = 64;
        c.input_v = input.data();
        c.input_v_stride = 64;
        c.residual_y = residual.data();
        c.residual_y_stride = 64;
        c.residual_u = residual.data() + 1024;
        c.residual_u_stride = 64;
        c.residual_v = residual.data() + 2048;
        c.residual_v_stride = 64;
        c.transform_y = transform.data();
        c.transform_u = transform.data() + 1024;
        c.transform_v = transform.data() + 2048;
        c.inverse_quant_y = inverse_quant.data();
        c.inverse_quant_u = inverse_quant.data() + 1024;
        c.inverse_quant_v = inverse_quant.data() + 2048;
        c.sb_origin_x = 0;
        c.sb_origin_y = 0;
        c.full_lambda_md[0] = 500;
        c.full_lambda_md[1] = 600;
        c.sb_size = 64;
        c.predictIntraBlockFn = &recPredict;
        c.estimateTransformFn = &recEstimate7;
        c.quantizeInvQuantizeFn = &recQuantize7;
        return c;
    }

    // the inter-carrier twin (the S8 walk's window over the same buffers)
    cl::InterCodingLoopCarrier MakeInterCarrier() {
        cl::InterCodingLoopCarrier c{};
        c.pcs = &pcs;
        c.ed = &ed;
        c.blk = &blk;
        c.bsize = entropy::BLOCK_16X16;
        c.blk_org_x = 32;
        c.blk_org_y = 16;
        c.bwidth = 16;
        c.bheight = 16;
        c.bwidth_uv = 8;
        c.bheight_uv = 8;
        c.is_16bit = 0;
        c.bit_depth = 0;
        c.has_uv = 1;
        c.shape = 0;
        c.coded_area_sb = 64;
        c.coded_area_sb_uv = 16;
        c.ep_luma_recon_na = &luma_recon;
        c.ep_cb_recon_na = &cb_recon;
        c.ep_cr_recon_na = &cr_recon;
        c.ep_luma_dc_sign_na = &luma_dcs;
        c.ep_cb_dc_sign_na = &cb_dcs;
        c.ep_cr_dc_sign_na = &cr_dcs;
        c.coeff_sb_y = coeff_sb.data();
        c.coeff_sb_u = coeff_sb.data() + 1024;
        c.coeff_sb_v = coeff_sb.data() + 2048;
        c.recon_y = recon.data();
        c.recon_y_stride = 64;
        c.recon_u = recon_uv.data();
        c.recon_u_stride = 32;
        c.recon_v = recon_uv.data() + 512;
        c.recon_v_stride = 32;
        c.input_y = input.data();
        c.input_y_stride = 64;
        c.input_u = input.data();
        c.input_u_stride = 64;
        c.input_v = input.data();
        c.input_v_stride = 64;
        c.residual_y = residual.data();
        c.residual_y_stride = 64;
        c.residual_u = residual.data() + 1024;
        c.residual_u_stride = 64;
        c.residual_v = residual.data() + 2048;
        c.residual_v_stride = 64;
        c.transform_y = transform.data();
        c.transform_u = transform.data() + 1024;
        c.transform_v = transform.data() + 2048;
        c.inverse_quant_y = inverse_quant.data();
        c.inverse_quant_u = inverse_quant.data() + 1024;
        c.inverse_quant_v = inverse_quant.data() + 2048;
        c.sb_origin_x = 0;
        c.sb_origin_y = 0;
        c.full_lambda_md[0] = 500;
        c.sb_size = 64;
        c.ref_pic_l0 = input.data();
        c.ref_l0_stride = 64;
        c.ref_pic_l1 = nullptr;
        c.ref_l1_stride = 0;
        c.encoder_bit_depth = 8;
        return c;
    }
};
}  // namespace

TEST_CASE("l6 cl performIntraCodingLoop: the luma txb walk, the gathers and the chain") {
    S7Fixture f;
    cl::IntraCodingLoopCarrier c = f.MakeCarrier();
    cl::performIntraCodingLoop(c);

    // one txb (16x16 depth 0) at (32, 16): the top gather copies 16
    // bytes from top_array + 32 (the PIXEL index - the sample NA), the
    // left 16 bytes from left_array + 16, the topleft corner lands at
    // left_array_size + (32>>1) - (16>>1) = 64 + 16 - 8 = 72 in the
    // top_left array. The seeded values: top 0x5A + ((32+i) % 16) -
    // the seeded left column at [16..31] is 0xA5 + ((16+i) % 16) = the
    // wrap pattern (the recon-NA left region the WALK later overwrites
    // is asserted only through the snapshot)
    for (int i = 0; i < 16; ++i) {
        CHECK(g_s7_top[0][1 + i] == f.luma_recon_buf[32 + i]);
        CHECK(g_s7_left[0][1 + i] == static_cast<std::uint8_t>(0xA5 + ((16 + i) % 16)));
    }
    CHECK(g_s7_top[0][0] == 0x33);
    CHECK(g_s7_left[0][0] == 0x33);
    CHECK(g_s7.pi[0].plane == 0);
    CHECK(g_s7.pi[0].mode == l16_rdo::DC_PRED);
    CHECK(g_s7.pi[0].dst_offset_x == 0);
    CHECK(g_s7.pi_calls == 3);  // luma + 2 chroma planes
    // the luma chain: one estimate + one quantize; the residual at the
    // tx origin
    CHECK(g_s7.est_calls == 3);
    CHECK(g_s7.q_calls == 3);
    CHECK(g_s7.est_tx[0] == entropy::TX_16X16);
    CHECK(g_s7.est_residual[0] == f.residual.data() + (32 + 16 * 64));
    // the dc-sign writes: luma quant_dc 4 at (32, 16): top[8..11]
    for (int i = 0; i < 4; ++i) {
        CHECK(f.luma_dcs_buf[8 + i] == 4);
        CHECK(f.luma_dcs_buf[256 + 4 + i] == 4);
    }
    // the coded-area folds
    CHECK(c.coded_area_sb == 64 + 256);
    CHECK(c.coded_area_sb_uv == 16 + 64);
    // block_has_coeff folded
    CHECK(f.blk.block_has_coeff == 1);
    CHECK(f.blk.eob.y[0] == 3);
    CHECK(f.blk.quant_dc.y[0] == 4);
}

TEST_CASE("l6 cl performIntraCodingLoop: the chroma arm origins and the plane pairs") {
    S7Fixture f;
    cl::IntraCodingLoopCarrier c = f.MakeCarrier();
    cl::performIntraCodingLoop(c);

    // the chroma predicts: plane 1 (U) then 2 (V), the UV mode folded,
    // the origins at the ROUND_UV halves (16, 8)
    CHECK(g_s7.pi[1].plane == 1);
    CHECK(g_s7.pi[2].plane == 2);
    CHECK(g_s7.pi[1].tx_size == entropy::TX_8X8);
    CHECK(g_s7.pi[1].dst_offset_x == 0);
    CHECK(g_s7.pi[1].txb_origin_x == 16);
    CHECK(g_s7.pi[1].txb_origin_y == 8);
    CHECK(g_s7.pi[1].use_palette == 0);
    // the chroma DC-sign writes at the uv origins
    for (int i = 0; i < 2; ++i) {
        CHECK(f.cb_dcs_buf[(16 >> 2) + i] == 4);
        CHECK(f.cr_dcs_buf[(16 >> 2) + i] == 4);
    }
    // the txb contexts ran: the seeded 0x80 carry sign 2 (=+1, bits 7-6)
    // in every byte -> dc_sign > 0 -> ctx 2
    CHECK(c.cb_dc_sign_context == 2);
    CHECK(c.cr_dc_sign_context == 2);
}

TEST_CASE("l6 cl performIntraCodingLoop: the has_uv gate and the intra_size rule") {
    // has_uv 0: no chroma predicts, no UV chain
    S7Fixture f;
    cl::IntraCodingLoopCarrier c = f.MakeCarrier();
    c.has_uv = 0;
    cl::performIntraCodingLoop(c);
    CHECK(g_s7.pi_calls == 1);
    CHECK(g_s7.est_calls == 1);
    CHECK(g_s7.q_calls == 1);
    CHECK(c.coded_area_sb_uv == 16);

    // the D203_PRED intra_size {1, 2}: the left copy doubles
    S7Fixture f2;
    f2.blk.block_mi.mode = l16_rdo::D203_PRED;
    cl::IntraCodingLoopCarrier c2 = f2.MakeCarrier();
    cl::performIntraCodingLoop(c2);
    // the top copy stays 16 bytes (top 1): snapshot [1+i] = buf[32+i]
    CHECK(g_s7_top[0][1 + 15] == f2.luma_recon_buf[32 + 15]);
    // the left copy is 32 bytes (left 2): snapshot [1+31] = buf[1024+16+31]
    CHECK(g_s7_left[0][1 + 31] == f2.luma_recon_buf[1024 + 16 + 31]);

    // THE BOUNDARY: blk_org_y = 32, tx_height 16, left 2 -> the sum hits
    // sb_size exactly (32 % 64 + 32 = 64): the reference's strict > keeps
    // the doubling (32 left bytes); >= would clip to 1 (16 bytes)
    S7Fixture f3;
    f3.blk.block_mi.mode = l16_rdo::D203_PRED;
    cl::IntraCodingLoopCarrier c3 = f3.MakeCarrier();
    c3.blk_org_y = 32;
    cl::performIntraCodingLoop(c3);
    CHECK(g_s7_left[0][1 + 31] == f3.luma_recon_buf[1024 + 16 + 31]);  // the 32-byte copy
}

TEST_CASE("l6 cl intraUnit mirrors the reference table") {
    CHECK(cl::intraUnit[0].top == 1);
    CHECK(cl::intraUnit[0].left == 1);
    CHECK(cl::intraUnit[3].top == 2);
    CHECK(cl::intraUnit[3].left == 1);
    CHECK(cl::intraUnit[7].top == 1);
    CHECK(cl::intraUnit[7].left == 2);
    CHECK(cl::intraUnit[8].top == 2);
    CHECK(cl::intraUnit[8].left == 1);
    CHECK(cl::intraUnit[12].top == 2);
    CHECK(cl::intraUnit[12].left == 2);
}

// ---------------------------------------------------------------------------
// S8: perform_inter_coding_loop (coding_loop.c:1129-:1342).
// ---------------------------------------------------------------------------

namespace {
struct S8Rec {
    const void* ref_l0 = nullptr;
    const void* ref_l1 = nullptr;
    const void* ref_u = nullptr;
    const void* ref_v = nullptr;
    std::uint32_t ref_u_stride = 0;
    std::uint32_t ref_v_stride = 0;
    std::uint16_t frame_w = 0;
    std::uint16_t frame_h = 0;
    std::uint32_t sb_size = 0;
    std::int32_t mb_left = 0;
    std::int32_t mb_right = 0;
    std::int32_t mb_top = 0;
    std::int32_t mb_bottom = 0;
    std::uint8_t ss_x = 0xFF;
    std::uint8_t ss_y = 0xFF;
    std::uint32_t comp_mask = 0;
    int inter_calls = 0;
};
S8Rec g_s8;

void recInter(const cl::ClEdCtx&, const cl::InterPredictionArgs& a, cl::NeighborArrayUnit*, cl::NeighborArrayUnit*,
              cl::NeighborArrayUnit*, std::uint8_t*, std::uint32_t, std::uint8_t*, std::uint32_t, std::uint8_t*,
              std::uint32_t) {
    g_s8.ref_l0 = a.ref_pic_l0;
    g_s8.ref_l1 = a.ref_pic_l1;
    g_s8.ref_u = a.ref_pic_u;
    g_s8.ref_v = a.ref_pic_v;
    g_s8.ref_u_stride = a.ref_u_stride;
    g_s8.ref_v_stride = a.ref_v_stride;
    g_s8.frame_w = a.frame_width;
    g_s8.frame_h = a.frame_height;
    g_s8.sb_size = a.super_block_size;
    g_s8.mb_left = a.mb_to_left_edge;
    g_s8.mb_right = a.mb_to_right_edge;
    g_s8.mb_top = a.mb_to_top_edge;
    g_s8.mb_bottom = a.mb_to_bottom_edge;
    g_s8.ss_x = a.subsampling_x;
    g_s8.ss_y = a.subsampling_y;
    g_s8.comp_mask = a.component_mask;
    ++g_s8.inter_calls;
}
}  // namespace

TEST_CASE("l6 cl performInterCodingLoop: the txb walk, the skip arm and the single NA update") {
    S7Fixture f;  // the same NA/scratch scaffold
    cl::InterCodingLoopCarrier c{};
    c.pcs = &f.pcs;
    c.ed = &f.ed;
    c.blk = &f.blk;
    c.bsize = entropy::BLOCK_16X16;
    c.blk_org_x = 32;
    c.blk_org_y = 16;
    c.bwidth = 16;
    c.bheight = 16;
    c.bwidth_uv = 8;
    c.bheight_uv = 8;
    c.is_16bit = 0;
    c.bit_depth = 0;
    c.has_uv = 1;
    c.shape = 0;
    c.coded_area_sb = 64;
    c.coded_area_sb_uv = 16;
    c.ep_luma_recon_na = &f.luma_recon;
    c.ep_cb_recon_na = &f.cb_recon;
    c.ep_cr_recon_na = &f.cr_recon;
    c.ep_luma_dc_sign_na = &f.luma_dcs;
    c.ep_cb_dc_sign_na = &f.cb_dcs;
    c.ep_cr_dc_sign_na = &f.cr_dcs;
    c.coeff_sb_y = f.coeff_sb.data();
    c.coeff_sb_u = f.coeff_sb.data() + 1024;
    c.coeff_sb_v = f.coeff_sb.data() + 2048;
    c.recon_y = f.recon.data();
    c.recon_y_stride = 64;
    c.recon_u = f.recon_uv.data();
    c.recon_u_stride = 32;
    c.recon_v = f.recon_uv.data() + 512;
    c.recon_v_stride = 32;
    c.input_y = f.input.data();
    c.input_y_stride = 64;
    c.input_u = f.input.data();
    c.input_u_stride = 64;
    c.input_v = f.input.data();
    c.input_v_stride = 64;
    c.residual_y = f.residual.data();
    c.residual_y_stride = 64;
    c.residual_u = f.residual.data() + 1024;
    c.residual_u_stride = 64;
    c.residual_v = f.residual.data() + 2048;
    c.residual_v_stride = 64;
    c.transform_y = f.transform.data();
    c.transform_u = f.transform.data() + 1024;
    c.transform_v = f.transform.data() + 2048;
    c.inverse_quant_y = f.inverse_quant.data();
    c.inverse_quant_u = f.inverse_quant.data() + 1024;
    c.inverse_quant_v = f.inverse_quant.data() + 2048;
    c.sb_origin_x = 0;
    c.sb_origin_y = 0;
    c.full_lambda_md[0] = 500;
    c.sb_size = 64;
    c.ref_pic_l0 = f.input.data();
    c.ref_l0_stride = 64;
    c.ref_pic_l1 = nullptr;
    c.ref_l1_stride = 0;
    // a3c1: the 4:2:0 reference planes the wall must receive (distinct addresses)
    const std::uint8_t* const u_ref = f.input.data() + 1024;
    const std::uint8_t* const v_ref = f.input.data() + 2048;
    c.ref_pic_u = u_ref;
    c.ref_u_stride = 32;
    c.ref_pic_v = v_ref;
    c.ref_v_stride = 32;
    c.encoder_bit_depth = 8;
    c.interPredictionFn = &recInter;
    c.estimateTransformFn = &recEstimate7;
    c.quantizeInvQuantizeFn = &recQuantize7;

    f.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f.blk.block_mi.ref_frame[0] = 1;
    f.blk.block_mi.ref_frame[1] = 0;
    f.blk.block_mi.tx_depth = 0;

    cl::performInterCodingLoop(c);

    // the inter prediction wall received the pre-resolved refs + the
    // full mask (has_uv)
    CHECK(g_s8.inter_calls == 1);
    CHECK(g_s8.ref_l0 == f.input.data());
    CHECK(g_s8.comp_mask == cl::kPictureBufferDescFullMask);
    // a3c1 geometry contract forwarded to the inter wall. Block (32,16) 16x16 in
    // a 64x64 frame: mb edges = (-32*8, (64-32-16)*8, -16*8, (64-16-16)*8) =
    // (-256, 128, -128, 256) (entropy_coding.c:4677-4681); frame dims from
    // pcs.aligned_width/height; sb from c.sb_size; 4:2:0 ss = (1,1); U/V refs
    // and strides from the carrier.
    CHECK(g_s8.ref_u == u_ref);
    CHECK(g_s8.ref_v == v_ref);
    CHECK_EQ((int)g_s8.ref_u_stride, 32);
    CHECK_EQ((int)g_s8.ref_v_stride, 32);
    CHECK_EQ((int)g_s8.frame_w, 64);
    CHECK_EQ((int)g_s8.frame_h, 64);
    CHECK_EQ((int)g_s8.sb_size, 64);
    CHECK_EQ((int)g_s8.mb_left, -256);
    CHECK_EQ((int)g_s8.mb_right, 128);
    CHECK_EQ((int)g_s8.mb_top, -128);
    CHECK_EQ((int)g_s8.mb_bottom, 256);
    CHECK_EQ((int)g_s8.ss_x, 1);
    CHECK_EQ((int)g_s8.ss_y, 1);
    // the walk: one txb - the chain ran for luma + uv
    CHECK(g_s7.est_calls == 3);
    CHECK(g_s7.q_calls == 3);
    CHECK(c.coded_area_sb == 64 + 256);
    CHECK(c.coded_area_sb_uv == 16 + 64);
    CHECK(f.blk.block_has_coeff == 1);
    // the dc-sign writes landed
    for (int i = 0; i < 4; ++i) {
        CHECK(f.luma_dcs_buf[8 + i] == 4);
    }
}

TEST_CASE("l6 cl performInterCodingLoop: the skip_mode arm and the intrabc ref pick") {
    // skip_mode: the chain never runs, the quant_dcs zero
    S7Fixture f;
    cl::InterCodingLoopCarrier c{};
    c.pcs = &f.pcs;
    c.ed = &f.ed;
    c.blk = &f.blk;
    c.bsize = entropy::BLOCK_16X16;
    c.blk_org_x = 32;
    c.blk_org_y = 16;
    c.bwidth = 16;
    c.bheight = 16;
    c.bwidth_uv = 8;
    c.bheight_uv = 8;
    c.is_16bit = 0;
    c.bit_depth = 0;
    c.has_uv = 1;
    c.shape = 0;
    c.ep_luma_recon_na = &f.luma_recon;
    c.ep_cb_recon_na = &f.cb_recon;
    c.ep_cr_recon_na = &f.cr_recon;
    c.ep_luma_dc_sign_na = &f.luma_dcs;
    c.ep_cb_dc_sign_na = &f.cb_dcs;
    c.ep_cr_dc_sign_na = &f.cr_dcs;
    c.coeff_sb_y = f.coeff_sb.data();
    c.coeff_sb_u = f.coeff_sb.data() + 1024;
    c.coeff_sb_v = f.coeff_sb.data() + 2048;
    c.recon_y = f.recon.data();
    c.recon_y_stride = 64;
    c.recon_u = f.recon_uv.data();
    c.recon_u_stride = 32;
    c.recon_v = f.recon_uv.data() + 512;
    c.recon_v_stride = 32;
    c.input_y = f.input.data();
    c.input_y_stride = 64;
    c.input_u = f.input.data();
    c.input_u_stride = 64;
    c.input_v = f.input.data();
    c.input_v_stride = 64;
    c.residual_y = f.residual.data();
    c.residual_y_stride = 64;
    c.residual_u = f.residual.data() + 1024;
    c.residual_u_stride = 64;
    c.residual_v = f.residual.data() + 2048;
    c.residual_v_stride = 64;
    c.transform_y = f.transform.data();
    c.transform_u = f.transform.data() + 1024;
    c.transform_v = f.transform.data() + 2048;
    c.inverse_quant_y = f.inverse_quant.data();
    c.inverse_quant_u = f.inverse_quant.data() + 1024;
    c.inverse_quant_v = f.inverse_quant.data() + 2048;
    c.sb_size = 64;
    c.ref_pic_l0 = f.input.data();
    c.ref_l0_stride = 64;
    c.ref_pic_l1 = nullptr;
    c.ref_l1_stride = 0;
    c.encoder_bit_depth = 8;
    c.interPredictionFn = &recInter;
    c.estimateTransformFn = &recEstimate7;
    c.quantizeInvQuantizeFn = &recQuantize7;

    f.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f.blk.block_mi.ref_frame[0] = 1;
    f.blk.block_mi.tx_depth = 0;
    f.blk.block_mi.skip_mode = 1;

    cl::performInterCodingLoop(c);
    CHECK(g_s7.est_calls == 0);
    CHECK(g_s7.q_calls == 0);
    CHECK(f.blk.quant_dc.y[0] == 0);
    CHECK(f.blk.block_has_coeff == 0);

    // the intrabc arm: the ref l0 = the recon picture
    S7Fixture f2;
    cl::InterCodingLoopCarrier c2{};
    c2.pcs = &f2.pcs;
    c2.ed = &f2.ed;
    c2.blk = &f2.blk;
    c2.bsize = entropy::BLOCK_16X16;
    c2.blk_org_x = 32;
    c2.blk_org_y = 16;
    c2.bwidth = 16;
    c2.bheight = 16;
    c2.bwidth_uv = 8;
    c2.bheight_uv = 8;
    c2.is_16bit = 0;
    c2.bit_depth = 0;
    c2.has_uv = 0;
    c2.shape = 0;
    c2.ep_luma_recon_na = &f2.luma_recon;
    c2.ep_cb_recon_na = &f2.cb_recon;
    c2.ep_cr_recon_na = &f2.cr_recon;
    c2.ep_luma_dc_sign_na = &f2.luma_dcs;
    c2.ep_cb_dc_sign_na = &f2.cb_dcs;
    c2.ep_cr_dc_sign_na = &f2.cr_dcs;
    c2.coeff_sb_y = f2.coeff_sb.data();
    c2.coeff_sb_u = f2.coeff_sb.data() + 1024;
    c2.coeff_sb_v = f2.coeff_sb.data() + 2048;
    c2.recon_y = f2.recon.data();
    c2.recon_y_stride = 64;
    c2.recon_u = f2.recon_uv.data();
    c2.recon_u_stride = 32;
    c2.recon_v = f2.recon_uv.data() + 512;
    c2.recon_v_stride = 32;
    c2.input_y = f2.input.data();
    c2.input_y_stride = 64;
    c2.input_u = f2.input.data();
    c2.input_u_stride = 64;
    c2.input_v = f2.input.data();
    c2.input_v_stride = 64;
    c2.residual_y = f2.residual.data();
    c2.residual_y_stride = 64;
    c2.residual_u = f2.residual.data() + 1024;
    c2.residual_u_stride = 64;
    c2.residual_v = f2.residual.data() + 2048;
    c2.residual_v_stride = 64;
    c2.transform_y = f2.transform.data();
    c2.transform_u = f2.transform.data() + 1024;
    c2.transform_v = f2.transform.data() + 2048;
    c2.inverse_quant_y = f2.inverse_quant.data();
    c2.inverse_quant_u = f2.inverse_quant.data() + 1024;
    c2.inverse_quant_v = f2.inverse_quant.data() + 2048;
    c2.sb_size = 64;
    c2.ref_pic_l0 = f2.input.data();
    c2.ref_l0_stride = 64;
    c2.ref_pic_l1 = nullptr;
    c2.ref_l1_stride = 0;
    c2.encoder_bit_depth = 8;
    c2.interPredictionFn = &recInter;
    c2.estimateTransformFn = &recEstimate7;
    c2.quantizeInvQuantizeFn = &recQuantize7;

    f2.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f2.blk.block_mi.ref_frame[0] = 1;
    f2.blk.block_mi.use_intrabc = 1;
    f2.blk.block_mi.tx_depth = 0;
    const void* recon_base = f2.recon.data();
    cl::performInterCodingLoop(c2);
    CHECK(g_s8.ref_l0 == recon_base);
    CHECK(g_s8.ref_l1 == nullptr);
    CHECK(g_s8.comp_mask == cl::kPictureBufferDescLumaMask);  // !has_uv
    CHECK(g_s7.est_calls == 1);  // luma only
}

// the depth-1 walk: four 4x4 txbs at an 8x8 block; the chroma chain runs
// only at txb 0 (the uv_pass 128x128 exception rule)
TEST_CASE("l6 cl performInterCodingLoop: the depth-1 walk and the uv_pass rule") {
    S7Fixture f;
    cl::InterCodingLoopCarrier c{};
    c.pcs = &f.pcs;
    c.ed = &f.ed;
    c.blk = &f.blk;
    c.bsize = entropy::BLOCK_8X8;
    c.blk_org_x = 8;
    c.blk_org_y = 8;
    c.bwidth = 8;
    c.bheight = 8;
    c.bwidth_uv = 4;
    c.bheight_uv = 4;
    c.is_16bit = 0;
    c.bit_depth = 0;
    c.has_uv = 1;
    c.shape = 0;
    c.ep_luma_recon_na = &f.luma_recon;
    c.ep_cb_recon_na = &f.cb_recon;
    c.ep_cr_recon_na = &f.cr_recon;
    c.ep_luma_dc_sign_na = &f.luma_dcs;
    c.ep_cb_dc_sign_na = &f.cb_dcs;
    c.ep_cr_dc_sign_na = &f.cr_dcs;
    c.coeff_sb_y = f.coeff_sb.data();
    c.coeff_sb_u = f.coeff_sb.data() + 1024;
    c.coeff_sb_v = f.coeff_sb.data() + 2048;
    c.recon_y = f.recon.data();
    c.recon_y_stride = 64;
    c.recon_u = f.recon_uv.data();
    c.recon_u_stride = 32;
    c.recon_v = f.recon_uv.data() + 512;
    c.recon_v_stride = 32;
    c.input_y = f.input.data();
    c.input_y_stride = 64;
    c.input_u = f.input.data();
    c.input_u_stride = 64;
    c.input_v = f.input.data();
    c.input_v_stride = 64;
    c.residual_y = f.residual.data();
    c.residual_y_stride = 64;
    c.residual_u = f.residual.data() + 1024;
    c.residual_u_stride = 64;
    c.residual_v = f.residual.data() + 2048;
    c.residual_v_stride = 64;
    c.transform_y = f.transform.data();
    c.transform_u = f.transform.data() + 1024;
    c.transform_v = f.transform.data() + 2048;
    c.inverse_quant_y = f.inverse_quant.data();
    c.inverse_quant_u = f.inverse_quant.data() + 1024;
    c.inverse_quant_v = f.inverse_quant.data() + 2048;
    c.sb_size = 64;
    c.ref_pic_l0 = f.input.data();
    c.ref_l0_stride = 64;
    c.ref_pic_l1 = nullptr;
    c.ref_l1_stride = 0;
    c.encoder_bit_depth = 8;
    c.interPredictionFn = &recInter;
    c.estimateTransformFn = &recEstimate7;
    c.quantizeInvQuantizeFn = &recQuantize7;

    f.blk.block_mi.mode = l16_rdo::NEARESTMV;
    f.blk.block_mi.ref_frame[0] = 1;
    f.blk.block_mi.tx_depth = 1;

    cl::performInterCodingLoop(c);
    // 4 txbs: luma at each; the chroma chain only at txb 0:
    // 4 luma + 1 cb + 1 cr = 6 estimate calls
    CHECK(g_s7.est_calls == 6);
    CHECK(c.coded_area_sb == 4 * 16);
    CHECK(c.coded_area_sb_uv == 16);
    // the chroma dc-sign write ONCE (txb 0 at the uv origin (4, 4))
    CHECK(f.cb_dcs_buf[(4 >> 2)] == 4);
    CHECK(f.cb_dcs_buf[(4 >> 2) + 1] == 0x80);  // only 1 unit written (4x4 uv); the 0x80 seed stays
}


// ---------------------------------------------------------------------------
// S9: encode_b (coding_loop.c:1785-:1830) - the geometry/origin
// resolution, the dispatch and the palette-color scaling.
// ---------------------------------------------------------------------------

namespace {
struct S9Rec {
    int intra_calls = 0;
    int inter_calls = 0;
    int update_calls = 0;
    int convert_calls = 0;
};
S9Rec g_s9;

// thin rec-wrappers over the landed walks
void recPredict9(const cl::ClEdCtx&, const cl::PredictIntraBlockArgs&, std::uint8_t*, std::uint32_t, std::uint8_t*,
                 std::uint32_t, std::uint8_t*, std::uint32_t) {
    ++g_s9.intra_calls;
}
}  // namespace

TEST_CASE("l6 cl encodeB: the geometry resolution and the bypass short-circuit") {
    S7Fixture f;
    std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
    std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
    f.pcs.sb_intra = sb_intra;
    f.pcs.sb_skip = sb_skip;
    f.pcs.sb_64x64_mvp = sb_mvp;
    f.pcs.sb_min_sq_size = sb_min;
    f.pcs.sb_max_sq_size = sb_max;
    f.pcs.sb_size = 64;
    f.pcs.allow_high_precision_mv = 0;
    l14_utility::BlockGeom geoms[85];
    l14_utility::buildBlkGeom(l14_utility::GEOM_2, geoms);
    // the GEOM_2 table's first 16x16 square leaf (the walk's mds_idx)
    int mds16 = -1;
    for (int i = 0; i < 85; ++i) {
        if (geoms[i].bsize == l14_utility::BLOCK_16X16 && geoms[i].sq_size == 16) {
            mds16 = i;
            break;
        }
    }
    REQUIRE(mds16 >= 0);

    cl::IntraCodingLoopCarrier intra = f.MakeCarrier();
    cl::InterCodingLoopCarrier inter{};
    cl::ClSb sb = MakeDummySb();
    cl::EncodeBCarrier c{};
    c.pcs = &f.pcs;
    c.ed = &f.ed;
    c.sb = &sb;
    c.blk = &f.blk;
    c.geom_table = geoms;
    c.rtc_build = 0;
    f.ed.bypass_encdec = 1;   // the short-circuit arm
    f.ed.fixed_partition = 1; // blocks the S4b walk (the S7 pcs carries no recon buffers)
    f.blk.mds_idx = static_cast<std::uint16_t>(mds16);
    cl::EcBlk* out = nullptr;

    // the intra carrier's predict = the recorder
    intra.predictIntraBlockFn = &recPredict9;
    c.intra = &intra;
    c.inter = &inter;

    const bool gate = cl::encodeB(c, 4, 8, &out);
    // the geometry/origin writes landed on the ed
    CHECK(f.ed.bsize == entropy::BLOCK_16X16);
    CHECK(f.ed.blk_org_x == 32);
    CHECK(f.ed.blk_org_y == 16);
    CHECK(f.ed.bwidth == 16);
    CHECK(f.ed.bwidth_uv == 8);
    CHECK(f.ed.has_uv == 1);
    CHECK(gate == false);          // bypass_encdec -> the parked gate is false
    CHECK(out == sb.final_blk_arr + 0);  // the tail wrote the first slot
    CHECK(sb.final_blk_cnt == 1);  // the final-blk copy ran
    CHECK(g_s9.intra_calls == 0);  // the bypass arm never reached the walks
}

// the live-dispatch arms: the intra walk + the palette-color scaling,
// the inter dispatch, and the convert-recon gate
TEST_CASE("l6 cl encodeB: the intra/inter dispatch, the palette scaling and the convert gate") {
    {
        S7Fixture f;
        std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
        std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
        f.pcs.sb_intra = sb_intra;
        f.pcs.sb_skip = sb_skip;
        f.pcs.sb_64x64_mvp = sb_mvp;
        f.pcs.sb_min_sq_size = sb_min;
        f.pcs.sb_max_sq_size = sb_max;
        f.pcs.sb_size = 64;
        l14_utility::BlockGeom geoms[85];
        l14_utility::buildBlkGeom(l14_utility::GEOM_2, geoms);
        int mds16 = -1;
        for (int i = 0; i < 85; ++i) {
            if (geoms[i].bsize == l14_utility::BLOCK_16X16 && geoms[i].sq_size == 16) {
                mds16 = i;
                break;
            }
        }
        cl::IntraCodingLoopCarrier intra = f.MakeCarrier();
        intra.predictIntraBlockFn = &recPredict9;
        intra.estimateTransformFn = &recEstimate7;
        intra.quantizeInvQuantizeFn = &recQuantize7;
        cl::InterCodingLoopCarrier inter{};
        cl::ClSb sb = MakeDummySb();
        cl::EncodeBCarrier c{};
        c.pcs = &f.pcs;
        c.ed = &f.ed;
        c.sb = &sb;
        c.blk = &f.blk;
        c.geom_table = geoms;
        c.rtc_build = 0;
        f.ed.bypass_encdec = 0;
        f.blk.mds_idx = static_cast<std::uint16_t>(mds16);
        f.blk.palette_size[0] = 3;
        f.blk.palette_info = &f.pal;
        f.pal.pmi.palette_colors[0] = 10;
        f.pal.pmi.palette_colors[1] = 20;
        f.pal.pmi.palette_colors[2] = 30;
        c.encoder_bit_depth = 10;  // the MD-was-8bit scale arm
        c.hbd_md = 0;
        c.intra = &intra;
        c.inter = &inter;
        cl::EcBlk* out = nullptr;
        const int intra_before = g_s9.intra_calls;
        const int inter_before = g_s8.inter_calls;

        cl::encodeB(c, 4, 8, &out);
        CHECK(g_s9.intra_calls - intra_before == 3);  // the intra walk ran (1 luma + 2 chroma predicts)
        CHECK(g_s8.inter_calls - inter_before == 0);
        // the palette colors scaled *4
        CHECK(f.pal.pmi.palette_colors[0] == 40);
        CHECK(f.pal.pmi.palette_colors[1] == 80);
        CHECK(f.pal.pmi.palette_colors[2] == 120);
        CHECK(sb.final_blk_cnt == 1);
    }    // the inter dispatch + the convert gate
    {
        S7Fixture f;
        std::uint8_t sb_intra[4] = {}, sb_skip[4] = {}, sb_mvp[4] = {};
        std::uint32_t sb_min[4] = {255, 255, 255, 255}, sb_max[4] = {};
        f.pcs.sb_intra = sb_intra;
        f.pcs.sb_skip = sb_skip;
        f.pcs.sb_64x64_mvp = sb_mvp;
        f.pcs.sb_min_sq_size = sb_min;
        f.pcs.sb_max_sq_size = sb_max;
        f.pcs.sb_size = 64;
        l14_utility::BlockGeom geoms[85];
        l14_utility::buildBlkGeom(l14_utility::GEOM_2, geoms);
        int mds16 = -1;
        for (int i = 0; i < 85; ++i) {
            if (geoms[i].bsize == l14_utility::BLOCK_16X16 && geoms[i].sq_size == 16) {
                mds16 = i;
                break;
            }
        }
        cl::IntraCodingLoopCarrier intra = f.MakeCarrier();
        intra.predictIntraBlockFn = &recPredict9;
        intra.estimateTransformFn = &recEstimate7;
        intra.quantizeInvQuantizeFn = &recQuantize7;
        cl::InterCodingLoopCarrier inter = f.MakeInterCarrier();
        inter.interPredictionFn = &recInter;
        inter.estimateTransformFn = &recEstimate7;
        inter.quantizeInvQuantizeFn = &recQuantize7;
        cl::ClSb sb = MakeDummySb();
        cl::EncodeBCarrier c{};
        c.pcs = &f.pcs;
        c.ed = &f.ed;
        c.sb = &sb;
        c.blk = &f.blk;
        c.geom_table = geoms;
        c.rtc_build = 0;
        f.ed.bypass_encdec = 0;
        f.blk.mds_idx = static_cast<std::uint16_t>(mds16);
        f.blk.block_mi.mode = l16_rdo::NEARESTMV;
        f.blk.block_mi.ref_frame[0] = 1;
        c.encoder_bit_depth = 8;
        c.allow_intrabc = 1;
        // the convert-recon buffers: the 16bit recon with a known pattern.
        // Full 4:2:0 planes: y 64x64, u/v 32x32 (the earlier 8,192/4,096-byte
        // vectors left u/v past the end - heap OOB read/write, flaky SIGSEGV).
        std::vector<std::uint8_t> recon16 = std::vector<std::uint8_t>(64 * 64 * 2 + 2 * 32 * 32 * 2, 0);
        std::vector<std::uint8_t> recon8 = std::vector<std::uint8_t>(64 * 64 + 2 * 32 * 32, 0);
        for (int i = 0; i < 16; ++i) {
            for (int j = 0; j < 16; ++j) {
                reinterpret_cast<std::uint16_t*>(recon16.data())[32 + 16 * 64 + i * 64 + j] =
                    static_cast<std::uint16_t>(1000 + i * 16 + j);
            }
        }
        c.recon16_y = recon16.data();
        c.recon16_y_stride = 64;
        c.recon16_u = recon16.data() + 8192;
        c.recon16_u_stride = 32;
        c.recon16_v = recon16.data() + 8192 + 2 * 32 * 32;
        c.recon16_v_stride = 32;
        c.recon8_y = recon8.data();
        c.recon8_y_stride = 64;
        c.recon8_u = recon8.data() + 4096;
        c.recon8_u_stride = 32;
        c.recon8_v = recon8.data() + 5120;
        c.recon8_v_stride = 32;
        f.ed.is_16bit = 1;
        f.ed.bit_depth = 0;
        c.intra = &intra;
        c.inter = &inter;
        cl::EcBlk* out = nullptr;
        const int intra_before2 = g_s9.intra_calls;
        const int inter_before2 = g_s8.inter_calls;

        cl::encodeB(c, 4, 8, &out);
        CHECK(g_s8.inter_calls - inter_before2 == 1);  // the inter walk ran
        CHECK(g_s9.intra_calls - intra_before2 == 0);
        // the convert-recon: the 16bit values truncated to the 8bit recon
        CHECK(recon8[32 + 16 * 64 + 0] == static_cast<std::uint8_t>(1000));
        CHECK(recon8[32 + 16 * 64 + 15] == static_cast<std::uint8_t>(1000 + 15));
        CHECK(sb.final_blk_cnt == 1);
    }
}
