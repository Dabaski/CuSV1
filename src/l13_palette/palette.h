// l13_palette - the palette + k-means kernel family (A12, PAL1).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/palette.c (837 physical,
// 752 non-blank) + k_means_template.h (114 physical, 99 non-blank).
// LANDED (every struct-free function of palette.c plus both template
// instantiations):
//   int_comparer :62-:66, av1_remove_duplicates :66-:78,
//   delta_encode_cost :80-:109 (with the av1_ceil_log2 helper twin,
//   cabac_context_model.h:366-371, svt_log2f = get_msb definitions.h:592,
//   portable get_msb body definitions.h:628-643),
//   svt_av1_index_color_cache :111-:141,
//   svt_av1_palette_color_cost_y :143-:152 (av1_cost_literal,
//   md_rate_estimation.h:31, AV1_PROB_COST_SHIFT :29 = 9),
//   palette_add_to_cache :154-:161, optimize_palette_colors :250-:270,
//   extend_palette_color_map :275-:294,
//   cache_based_centroid_refinement :330-:386,
//   svt_aom_palette_color_index_context_lookup :639-:641,
//   av1_fast_palette_color_index_context_on_edge :645-:676,
//   av1_fast_palette_color_index_context :680-:776, and
//   svt_av1_count_colors (pic_analysis_process.c:892-909, declared for
//   palette.c use at palette.c:327).
//   k_means_template.h as explicit instantiations: calc_dist :25-:31,
//   svt_av1_calc_indices :33-:45, calc_centroids :47-:74 (the
//   empty-cluster lcg_rand16 refill, random.h:23-31),
//   calc_total_dist :76-:84, svt_av1_k_means :86-111 - exported as
//   calcIndicesDim1/Dim2 + kMeansDim1/Dim2 with the palette.c dispatchers
//   av1_calc_indices :31-:39 and av1_k_means :45-53 as calcIndices/kMeans.
// PARKED (named, port nothing):
//   svt_get_palette_cache_y palette.c:164-:210 (MacroBlockD / MbModeInfo),
//   svt_aom_get_block_dimensions :217-:246 (MacroBlockD + block tables),
//   palette_rd_y :296-:325 (PaletteInfo / ModeDecisionContext),
//   search_palette_luma :388-:563 (PictureControlSet / MdContext),
//   Av1ColorMapParam + get_palette_params / get_color_map_params /
//   get_palette_params_rate / get_color_map_params_rate :565-:627
//   (FRAME_CONTEXT / EcBlkStruct / ModeDecisionCandidate /
//   MdRateEstimationContext),
//   cost_and_tokenize_map :781-:815, svt_av1_tokenize_color_map :817-:828,
//   svt_av1_cost_color_map :830-:837 (the Av1ColorMapParam wall), and
//   svt_av1_count_colors_highbd (pic_analysis_process.c:868-890, a
//   separate highbd body; the project's 8-bit discipline parks highbd,
//   l10_filters precedent).
// Deviations (all named): statics exported as plain functions
// (LR1/LR2 precedent); PaletteModeInfo walled, palette_colors threaded as
// a parameter; the lookup table pinned const (read-only in the
// reference); explicit narrowing casts where MSVC /WX flags the
// reference's implicit int->uint8_t conversions (k <= 8, no value loss);
// getMsb/ceilLog2 are per-module locals (l7/l10 precedent).
#pragma once

#include <cstdint>

#include "segmentation.h"

namespace l13_palette {

// definitions.h:380 PALETTE_MAX_SIZE / :382 PALETTE_MIN_SIZE.
constexpr std::int32_t paletteMaxSize = 8;
constexpr std::int32_t paletteMinSize = 2;
// definitions.h:338-340: MAX_SB_SIZE_LOG2 7, MAX_SB_SIZE 128,
// MAX_SB_SQUARE 128*128.
constexpr std::int32_t maxSbSize = 1 << 7;
constexpr std::int32_t maxSbSquare = maxSbSize * maxSbSize;

// int_comparer (palette.c:62-66): qsort's int comparer, the subtraction
// verbatim (may overflow on extreme inputs - kept 1:1; palette callers
// pass pixel-range values).
int intComparer(const void* a, const void* b);

// av1_remove_duplicates (palette.c:66-78): qsort ascending via intComparer,
// then the compacting walk. Returns the unique count; centroids[0..count-1]
// hold the uniques. num_centroids == 0 returns 1 (the reference's
// unconditional num_unique = 1 seed - kept 1:1).
int removeDuplicates(int* centroids, int numCentroids);

// delta_encode_cost (palette.c:80-109): the delta-chain bit cost. num <= 0
// -> 0; num == 1 -> bit_depth; otherwise bit_depth + 2 + the shrinking
// bits-per-delta chain (see the reference loop). min_val is the smallest
// legal delta (the palette caller passes 1).
int deltaEncodeCost(const int* colors, int num, int bitDepth, int minVal);

// svt_av1_index_color_cache (palette.c:111-141): splits `colors` into the
// cache-hit flags (cacheColorFound[i] = 1 iff colorCache[i] equals some
// color, first match wins via the inner break) and the not-in-cache
// remainder (outCacheColors). Returns the remainder count. Caller
// contracts pinned by the reference arrays: n_colors <= paletteMaxSize
// (in_cache_flags[PALETTE_MAX_SIZE] stack array) and
// n_cache <= 2 * paletteMaxSize (cache_color_found[2 * PALETTE_MAX_SIZE]).
int indexColorCache(const std::uint16_t* colorCache, int nCache, const std::uint16_t* colors, int nColors,
                    std::uint8_t* cacheColorFound, int* outCacheColors);

// palette_add_to_cache (palette.c:154-161): appends val unless it equals
// the current tail cache[*n - 1].
void paletteAddToCache(std::uint16_t* cache, int* n, std::uint16_t val);

// av1_cost_literal (md_rate_estimation.h:31) with AV1_PROB_COST_SHIFT = 9
// (md_rate_estimation.h:29).
constexpr std::int32_t av1ProbCostShift = 9;
constexpr std::int32_t av1CostLiteral(std::int32_t n) {
    return n << av1ProbCostShift;
}

// svt_av1_palette_color_cost_y (palette.c:143-152). DEVIATION (named): the
// reference takes const PaletteModeInfo* and reads pmi->palette_colors
// (definitions.h:1905-1909); the struct is walled, so the colors pointer
// is threaded as a parameter (the caller passes the palette_colors base).
int paletteColorCostY(const std::uint16_t* paletteColors, std::uint16_t* colorCache, int paletteSize, int nCache,
                      int bitDepth);

// svt_av1_count_colors (pic_analysis_process.c:892-909; declared for
// palette.c use at palette.c:327): the 8-bit per-value histogram over
// rows*cols pixels (max_pix_val = 256); returns the distinct-value count.
// valCount needs >= 256 entries (the search_palette_luma caller passes
// 1 << 12, palette.c:405).
int countColors(const std::uint8_t* src, int stride, int rows, int cols, int* valCount);

// svt_av1_count_colors_highbd (pic_analysis_process.c:868-890; declared
// at palette.c:328): the bit_depth-parameterized twin. QUIRK pinned 1:1:
// a pixel >= (1 << bit_depth) returns 0 IMMEDIATELY (the 8-bit twin has
// no such branch - uint8_t is always in range), leaving val_count
// partially filled.
int countColorsHighbd(const std::uint16_t* src, int stride, int rows, int cols, int bitDepth, int* valCount);

// block_size_wide / block_size_high (common_utils.c:286-290), the
// BLOCK_SIZES_ALL (22) order matching segmentation::BlockSize.
extern const std::uint8_t kBlockSizeWide[22];
extern const std::uint8_t kBlockSizeHigh[22];

// svt_aom_get_block_dimensions (palette.c:217-246). DEVIATION (named):
// xd->mb_to_bottom_edge / mb_to_right_edge are threaded as int parameters
// (the reference's 1/8-pel units); the subsampling is the reference's own
// hardwired 4:2:0 ternary (plane == 0 ? 0 : 1, palette.c:224-225). The
// chroma sub8x8 quirk: a plane dim < 4 gets +2 (palette.c:232-233), on
// both the padded dim and the within-bounds dim. Every out pointer is
// optional (the reference's `if (width)` guards).
void getBlockDimensions(segmentation::BlockSize bsize, int plane, int mbToBottomEdge, int mbToRightEdge, int* width,
                        int* height, int* rowsWithinBounds, int* colsWithinBounds);

// The MbModeInfo::palette_mode_info (definitions.h:1898-1909) fields
// svt_get_palette_cache_y consumes, threaded as a carrier. A size of 0
// plays the xd->above_mbmi == NULL / empty-palette role.
struct PaletteNeighborInfo {
    int paletteSize;
    const std::uint16_t* paletteColors;
};

// svt_get_palette_cache_y (palette.c:164-210), luma only. DEVIATION
// (named): xd is threaded - mbToTopEdge (1/8-pel, negative inside the
// frame) drives the SB-boundary rule row = -mbToTopEdge >> 3,
// row % (1 << MIN_SB_SIZE_LOG2) != 0 (definitions.h:350 -> 64); the
// above/left MbModeInfo pairs become PaletteNeighborInfo carriers
// (NULL -> zero size). The merge walk + palette_add_to_cache dedupe are
// verbatim; cache needs >= 2 * paletteMaxSize slots.
int getPaletteCacheY(int mbToTopEdge, const PaletteNeighborInfo* above, const PaletteNeighborInfo* left,
                     std::uint16_t* cache);

// The PaletteInfo (definitions.h:1911-1914) fields palette_rd_y writes,
// threaded as a carrier: the Y palette_colors + the color_idx_map buffer
// (MAX_SB_SQUARE bytes, caller-owned).
struct PaletteCandInfo {
    std::uint16_t paletteColors[paletteMaxSize];
    std::uint8_t* colorIdxMap;
};

void paletteRdY(PaletteCandInfo* cand, std::uint8_t* paletteSizeArray, int qpIndex, bool optColors,
                segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge, const int* data, int* centroids,
                int n, std::uint16_t* colorCache, int nCache, int bitDepth);

// palette_rd_y (palette.c:296-325). DEVIATION (named): the
// ModeDecisionContext wall is threaded - qp_index (the optimize_palette_
//_colors argument) and the luma block edges (mb_to_bottom/right_edge,
// consumed by the landed getBlockDimensions) as parameters. The
// palette_info wall becomes PaletteCandInfo. opt_colors gates the cache
// snap; the bit_depth > 8 branch uses clip_pixel_highbd, else clip_pixel.
void paletteRdY(PaletteCandInfo* cand, std::uint8_t* paletteSizeArray, int qpIndex, bool optColors,
                segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge, const int* data, int* centroids,
                int n, std::uint16_t* colorCache, int nCache, int bitDepth);

// The palette token-chain constants: PALETTE_SIZES (definitions.h:1150),
// PALETTE_COLORS (definitions.h:1162), PALETTE_COLOR_INDEX_CONTEXTS
// (cabac_context_model.h:238), CDF_SIZE (cabac_context_model.h:38).
constexpr std::int32_t kPaletteSizes = 7;
constexpr std::int32_t kPaletteColors = 8;
constexpr std::int32_t kPaletteColorIndexContexts = 5;
constexpr std::int32_t cdfSize(std::int32_t n) {
    return n + 1;
}

// AomCdfProb (cabac_context_model.h:31) - duplicated from l7 (l13 cannot
// link l7 without a CMake edit; the SYM1 wb-trio precedent in reverse).
using AomCdfProb = std::uint16_t;

// COLOR_MAP_TYPE (entropy_coding.h) - only PALETTE_MAP is reachable in
// the reference (the default arm asserts); kept for the dispatcher shape.
enum class ColorMapType {
    paletteMap,
};

// The test-visible table aliases behind MapCdf/ColorCost.
using MapCdfTable = AomCdfProb[kPaletteColorIndexContexts][cdfSize(kPaletteColors)];
using ColorCostTable = int[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors];

// The TOKENEXTRA element (cabac_context_model.h:31-36 via l7's twin):
// the cdf row pointer plus the symbol.
struct TokenExtra {
    AomCdfProb* colorMapCdf;
    std::uint8_t token;
};

// Av1ColorMapParam (palette.c:568-576), verbatim field set. DEVIATION
// (named): MapCdf/ColorCost (palette.c:565-566) keep the reference
// pointer-to-row types.
struct Av1ColorMapParam {
    int rows;
    int cols;
    int nColors;
    int planeWidth;
    const std::uint8_t* colorMap;
    AomCdfProb (*mapCdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)];
    const int (*colorCost)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors];
};

// get_palette_params (palette.c:578-586): the FRAME_CONTEXT + EcBlkStruct
// walls thread as the two plane cdf tables, the color map and the plane
// palette size; the block dims come from the landed getBlockDimensions.
void getPaletteParams(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                      AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                      const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                      int mbToBottomEdge, int mbToRightEdge, Av1ColorMapParam* params);

// get_color_map_params (palette.c:588-600): the dispatcher (tx_size is
// consumed as `(void)tx_size` in the reference - dropped, named); the
// non-PALETTE_MAP arm zeroes the params and returns.
void getColorMapParams(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                       AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                       const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                       int mbToBottomEdge, int mbToRightEdge, ColorMapType type, Av1ColorMapParam* params);

// get_palette_params_rate (palette.c:602-613): the
// MdRateEstimationContext wall threads as the palette_ycolor_fac_bitss
// table pointer (NULL when the uv table would be selected - the
// reference's `plane ? NULL : (ColorCost)&rate_table->...`).
void getPaletteParamsRate(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                          const std::uint8_t* colorMap, int paletteSizePlane, int plane,
                          segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge,
                          Av1ColorMapParam* params);

// get_color_map_params_rate (palette.c:615-627): the dispatcher.
void getColorMapParamsRate(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                           const std::uint8_t* colorMap, int paletteSizePlane, int plane,
                           segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge, ColorMapType type,
                           Av1ColorMapParam* params);

// cost_and_tokenize_map (palette.c:781-815). calcRate 1: sums
// (*color_cost)[size_idx][ctx][idx] and returns the rate. calcRate 0:
// emits tokens into the indexed arena (DEVIATION: the reference advances
// TOKENEXTRA**), optionally updating the cdf rows via the update_cdf
// twin, and returns 0 (this_rate) - the token count is the caller's
// rows * cols.
int costAndTokenizeMap(const Av1ColorMapParam* param, TokenExtra* tokens, int calcRate, int allowUpdateCdf,
                       AomCdfProb (*mapPbCdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)]);

// svt_av1_tokenize_color_map (palette.c:817-828): the cdf-path wrapper -
// first token (color_map[0], NULL cdf), then the diagonal walk.
// DEVIATION (named): returns the token count (1 + the walk), the
// reference advances the caller's TOKENEXTRA*.
int tokenizeColorMap(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                     AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                     const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                     int mbToBottomEdge, int mbToRightEdge, ColorMapType type, int allowUpdateCdf, TokenExtra* tokens);

// svt_av1_cost_color_map (palette.c:830-837): the rate-path wrapper.
int costColorMap(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                 const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                 int mbToBottomEdge, int mbToRightEdge, ColorMapType type);

// MAX_PAL_CAND (definitions.h:1896): the palette candidate array bound.
constexpr std::int32_t maxPalCand = 14;

// The walls of search_palette_luma (palette.c:388-563) threaded as one
// carrier (the AMVP1/EMC1 mirror-carrier precedent): the PCS side (the
// selected source plane + stride, the 16-bit flag = SVT_EFFECTIVE_HBD_MD
// > 0 with CONFIG_ENABLE_HIGH_BIT_DEPTH 1, the inter-frame flag for the
// FTR_RTC_INTER_PALETTE gate, scs->encoder_bit_depth, the palette
// controls), the ModeDecisionContext side (qp_index, block origin,
// bsize, the three mb_to_*_edge values, the av1xd palette neighbors,
// the kmeans_data_buf) and the candidate array out.
struct PaletteSearchCtx {
    const std::uint8_t* src8;
    const std::uint16_t* src16;
    int srcStride;
    int is16bit;
    int sliceInter; // pcs->slice_type != I_SLICE
    unsigned encoderBitDepth;
    int qpIndex;
    int blkOrgX;
    int blkOrgY;
    segmentation::BlockSize bsize;
    int mbToBottomEdge;
    int mbToRightEdge;
    int mbToTopEdge;
    PaletteNeighborInfo above;
    PaletteNeighborInfo left;
    int* kmeansData;
    PaletteCandInfo* paletteCand; // maxPalCand entries
    std::uint8_t* paletteSizeArray;
    std::uint32_t* totPaletteCands;
    std::uint8_t dominantColorStep;
    std::uint8_t kmeanColorStep;
    std::uint8_t kMeansMaxItr;
    std::uint8_t centroidRefinement;
};

// search_palette_luma (palette.c:388-563): the palette candidate-search
// driver. count_colors (lbd/hbd), the FTR_RTC_INTER_PALETTE top-8
// coverage gate (RTC_INTER_PALETTE_COV_TH 55, live in the pinned TU via
// rc_process.h -> EbDebugMacros.h define 1), the dominant-color search
// and the k-means search (the colors == 2 lb/ub branch), each candidate
// finished through paletteRdY.
void searchPaletteLuma(PaletteSearchCtx& c);

// k_means_template.h, the AV1_K_MEANS_DIM = 1 instantiation (included at
// palette.c:55-57). calc_indices (:33-45): indices[i] = argmin over the k
// centroids of the dim-1 squared distance; the update is STRICTLY
// this_dist < min_dist, so ties keep the lower index.
void calcIndicesDim1(const int* data, const int* centroids, std::uint8_t* indices, int n, int k);

// k_means_template.h, the AV1_K_MEANS_DIM = 2 instantiation (included at
// palette.c:58-60). Same argmin contract as dim 1 over 2-D squared
// distance; data/centroids are interleaved {c0, c1} pairs.
void calcIndicesDim2(const int* data, const int* centroids, std::uint8_t* indices, int n, int k);

// k_means_template.h svt_av1_k_means, the DIM = 1 instantiation (:86-111):
// the iteration loop with the pre_centroids/pre_indices rollback
// (this_dist > pre_dist -> restore + break) and the memcmp convergence
// break. Centroids are rounded to nearest integers via DIVIDE_AND_ROUND.
void kMeansDim1(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int maxItr);

// k_means_template.h svt_av1_k_means, the DIM = 2 instantiation. Same
// loop contract; the empty-cluster refill seeds rand_state from data[0]'s
// FIRST component (k_means_template.h:50 reads data[0]).
void kMeansDim2(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int maxItr);

// av1_calc_indices (palette.c:31-39): the dim dispatcher. dim 3+ asserts
// ("Untemplated k means dimension") and - as in the reference's Release
// build - leaves the outputs untouched.
void calcIndices(const int* data, const int* centroids, std::uint8_t* indices, int n, int k, int dim);

// av1_k_means (palette.c:45-53): the dim dispatcher over kMeansDim1/2.
void kMeans(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int dim, int maxItr);

// optimize_palette_colors (palette.c:250-270): snaps each stride-stepped
// centroid to its nearest cache color when the difference is within
// (6 + (qp_index >> 6)) << (bit_depth - 8). n_cache <= 0 returns early.
void optimizePaletteColors(std::uint16_t* colorCache, int nCache, int nColors, int stride, int* centroids,
                           int bitDepth, std::uint8_t qpIndex);

// extend_palette_color_map (palette.c:275-294): grows an orig_width x
// orig_height color-index map to new_width x new_height in place; extra
// columns repeat the row's last valid index, extra rows repeat the last
// valid row. Equal dims return untouched.
void extendPaletteColorMap(std::uint8_t* colorMap, int origWidth, int origHeight, int newWidth, int newHeight);

// cache_based_centroid_refinement (palette.c:330-386): trials every cache
// color as a replacement for each centroid; a candidate wins on STRICT
// sse < best_sse and overwrites color_idx_map with the trial assignment.
void cacheBasedCentroidRefinement(int* data, int rows, int cols, int n, int* centroids, std::uint8_t* colorIdxMap,
                                  std::uint16_t* colorCache, int nCache);

// MAX_COLOR_CONTEXT_HASH (palette.c:639) = 8; the lookup table
// (palette.c:641) has MAX_COLOR_CONTEXT_HASH + 1 = 9 entries. DEVIATION
// (named): the reference declares a mutable global; the port pins it
// const (it is only ever read - palette.c:672/:772).
constexpr std::int32_t maxColorContextHash = 8;
extern const std::int32_t paletteColorIndexContextLookup[maxColorContextHash + 1];

// av1_fast_palette_color_index_context_on_edge (palette.c:645-676): the
// single-neighbor edge case of the fast color-index context. Writes
// *colorIdx (unchanged / +1 on a greater neighbor / 0 on an equal one)
// and ALWAYS returns context 0.
int fastPaletteColorIndexContextOnEdge(const std::uint8_t* colorMap, int stride, int r, int c, int* colorIdx);

// av1_fast_palette_color_index_context (palette.c:680-776): the encoder's
// fast color-index context over the left/top/top-left neighbors - scores
// {2,2,1}, duplicate aggregation into INVALID_COLOR_IDX (255), the
// score-desc / color-asc sort, the *colorIdx walk, and the context
// 9 - hash with hash = sum score_rank[idx] * {1,2,2}[idx]. Edge positions
// delegate to the on_edge twin.
int fastPaletteColorIndexContext(const std::uint8_t* colorMap, int stride, int r, int c, int* colorIdx);

} // namespace l13_palette
