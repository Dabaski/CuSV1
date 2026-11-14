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
#include <string>
#include <vector>

#include <coding_loop_driver.h>

#include <fstream>
#include <sstream>

namespace cl = pipeline::cl;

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

