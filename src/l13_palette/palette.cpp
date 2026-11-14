#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>

#include "palette.h"

namespace l13_palette {

namespace {

// get_msb, portable #else body (definitions.h:628-643): floor(log2(n)),
// n != 0. l7_entropy.cpp:23 / l10_filters cdef.cpp:12 precedent (the
// per-module local copy).
std::int32_t getMsb(std::uint32_t n) {
    std::int32_t log = 0;
    std::uint32_t value = n;
    assert(n != 0);
    for (std::int32_t i = 4; i >= 0; --i) {
        const std::int32_t shift = (1 << i);
        const std::uint32_t x = value >> shift;
        if (x != 0) {
            value = x;
            log += shift;
        }
    }
    return log;
}

// av1_ceil_log2 (cabac_context_model.h:366-371) with svt_log2f = get_msb
// (definitions.h:592).
std::int32_t ceilLog2(std::int32_t n) {
    if (n < 2) {
        return 0;
    }
    return getMsb(static_cast<std::uint32_t>(n - 1)) + 1;
}

} // namespace

// int_comparer (palette.c:62-66).
int intComparer(const void* a, const void* b) {
    return (*(int*)a - *(int*)b);
}

// av1_remove_duplicates (palette.c:66-78).
int removeDuplicates(int* centroids, int numCentroids) {
    int num_unique; // number of unique centroids
    int i;
    qsort(centroids, numCentroids, sizeof(*centroids), intComparer);
    // Remove duplicates.
    num_unique = 1;
    for (i = 1; i < numCentroids; ++i) {
        if (centroids[i] != centroids[i - 1]) { // found a new unique centroid
            centroids[num_unique++] = centroids[i];
        }
    }
    return num_unique;
}

// delta_encode_cost (palette.c:80-109).
int deltaEncodeCost(const int* colors, int num, int bitDepth, int minVal) {
    if (num <= 0) {
        return 0;
    }
    int bits_cost = bitDepth;
    if (num == 1) {
        return bits_cost;
    }
    bits_cost += 2;
    int max_delta = 0;
    int deltas[paletteMaxSize];
    const int min_bits = bitDepth - 3;
    for (int i = 1; i < num; ++i) {
        const int delta = colors[i] - colors[i - 1];
        deltas[i - 1] = delta;
        assert(delta >= minVal);
        if (delta > max_delta) {
            max_delta = delta;
        }
    }
    int bits_per_delta = std::max(ceilLog2(max_delta + 1 - minVal), min_bits);
    assert(bits_per_delta <= bitDepth);
    int range = (1 << bitDepth) - colors[0] - minVal;
    for (int i = 0; i < num - 1; ++i) {
        bits_cost += bits_per_delta;
        range -= deltas[i];
        bits_per_delta = std::min(bits_per_delta, ceilLog2(range));
    }
    return bits_cost;
}

// svt_av1_index_color_cache (palette.c:111-141).
int indexColorCache(const std::uint16_t* colorCache, int nCache, const std::uint16_t* colors, int nColors,
                    std::uint8_t* cacheColorFound, int* outCacheColors) {
    if (nCache <= 0) {
        for (int i = 0; i < nColors; ++i) {
            outCacheColors[i] = colors[i];
        }
        return nColors;
    }
    std::memset(cacheColorFound, 0, nCache * sizeof(*cacheColorFound));
    int n_in_cache = 0;
    int in_cache_flags[paletteMaxSize];
    std::memset(in_cache_flags, 0, sizeof(in_cache_flags));
    for (int i = 0; i < nCache && n_in_cache < nColors; ++i) {
        for (int j = 0; j < nColors; ++j) {
            if (colors[j] == colorCache[i]) {
                in_cache_flags[j] = 1;
                cacheColorFound[i] = 1;
                ++n_in_cache;
                break;
            }
        }
    }
    int j = 0;
    for (int i = 0; i < nColors; ++i) {
        if (!in_cache_flags[i]) {
            outCacheColors[j++] = colors[i];
        }
    }
    assert(j == nColors - n_in_cache);
    return j;
}

// palette_add_to_cache (palette.c:154-161).
void paletteAddToCache(std::uint16_t* cache, int* n, std::uint16_t val) {
    // Do not add an already existing value
    if (*n > 0 && val == cache[*n - 1]) {
        return;
    }
    cache[(*n)++] = val;
}

// svt_av1_palette_color_cost_y (palette.c:143-152). The PaletteModeInfo
// struct wall is threaded as the paletteColors parameter (named deviation).
int paletteColorCostY(const std::uint16_t* paletteColors, std::uint16_t* colorCache, int paletteSize, int nCache,
                      int bitDepth) {
    const int n = paletteSize;
    int out_cache_colors[paletteMaxSize];
    std::uint8_t cache_color_found[2 * paletteMaxSize];
    const int n_out_cache =
        indexColorCache(colorCache, nCache, paletteColors, n, cache_color_found, out_cache_colors);
    const int total_bits = nCache + deltaEncodeCost(out_cache_colors, n_out_cache, bitDepth, 1);
    return av1CostLiteral(total_bits);
}

// svt_av1_count_colors (pic_analysis_process.c:892-909).
int countColors(const std::uint8_t* src, int stride, int rows, int cols, int* valCount) {
    const int max_pix_val = 1 << 8;
    std::memset(valCount, 0, max_pix_val * sizeof(valCount[0]));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int this_val = src[r * stride + c];
            assert(this_val < max_pix_val);
            ++valCount[this_val];
        }
    }
    int n = 0;
    for (int i = 0; i < max_pix_val; ++i) {
        if (valCount[i]) {
            ++n;
        }
    }
    return n;
}

// svt_av1_count_colors_highbd (pic_analysis_process.c:868-890).
int countColorsHighbd(const std::uint16_t* src, int stride, int rows, int cols, int bitDepth, int* valCount) {
    assert(bitDepth <= 12);
    const int max_pix_val = 1 << bitDepth;
    std::memset(valCount, 0, max_pix_val * sizeof(valCount[0]));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int this_val = src[r * stride + c];
            assert(this_val < max_pix_val);
            if (this_val >= max_pix_val) {
                return 0;
            }
            ++valCount[this_val];
        }
    }
    int n = 0;
    for (int i = 0; i < max_pix_val; ++i) {
        if (valCount[i]) {
            ++n;
        }
    }
    return n;
}

// block_size_wide / block_size_high (common_utils.c:286-290).
const std::uint8_t kBlockSizeWide[22] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                         64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
const std::uint8_t kBlockSizeHigh[22] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                         32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};

// svt_aom_get_block_dimensions (palette.c:217-246). The xd wall is
// threaded: mb_to_bottom_edge / mb_to_right_edge arrive as parameters
// (1/8-pel units); subsampling is the reference's own 4:2:0 ternary.
void getBlockDimensions(segmentation::BlockSize bsize, int plane, int mbToBottomEdge, int mbToRightEdge, int* width,
                        int* height, int* rowsWithinBounds, int* colsWithinBounds) {
    const int block_height = kBlockSizeHigh[static_cast<int>(bsize)];
    const int block_width = kBlockSizeWide[static_cast<int>(bsize)];
    const int block_rows = (mbToBottomEdge >= 0) ? block_height : (mbToBottomEdge >> 3) + block_height;
    const int block_cols = (mbToRightEdge >= 0) ? block_width : (mbToRightEdge >> 3) + block_width;

    const std::uint8_t subsampling_x = plane == 0 ? 0 : 1;
    const std::uint8_t subsampling_y = plane == 0 ? 0 : 1;

    assert(block_width >= block_cols);
    assert(block_height >= block_rows);
    const int plane_block_width = block_width >> subsampling_x;
    const int plane_block_height = block_height >> subsampling_y;
    // Special handling for chroma sub8x8.
    const int is_chroma_sub8_x = plane > 0 && plane_block_width < 4;
    const int is_chroma_sub8_y = plane > 0 && plane_block_height < 4;
    if (width) {
        *width = plane_block_width + 2 * is_chroma_sub8_x;
    }
    if (height) {
        *height = plane_block_height + 2 * is_chroma_sub8_y;
    }
    if (rowsWithinBounds) {
        *rowsWithinBounds = (block_rows >> subsampling_y) + 2 * is_chroma_sub8_y;
    }
    if (colsWithinBounds) {
        *colsWithinBounds = (block_cols >> subsampling_x) + 2 * is_chroma_sub8_x;
    }
}

// svt_get_palette_cache_y (palette.c:164-210). Definitions.h:350:
// MIN_SB_SIZE_LOG2 = 6 -> the 64-row boundary modulus.
int getPaletteCacheY(int mbToTopEdge, const PaletteNeighborInfo* above, const PaletteNeighborInfo* left,
                     std::uint16_t* cache) {
    constexpr int kMinSbSizeLog2 = 6;
    const int row = -mbToTopEdge >> 3;
    (void)row;
    // Do not refer to above SB row when on SB boundary.
    // Do not refer to above SB row when on SB boundary.
    const PaletteNeighborInfo* above_mi = (row % (1 << kMinSbSizeLog2)) ? above : nullptr;
    const PaletteNeighborInfo* left_mi = left;
    int above_n = 0, left_n = 0;
    if (above_mi) {
        above_n = above_mi->paletteSize;
    }
    if (left_mi) {
        left_n = left_mi->paletteSize;
    }
    if (above_n == 0 && left_n == 0) {
        return 0;
    }
    int above_idx = 0;
    int left_idx = 0;
    int n = 0;
    const std::uint16_t* above_colors = above_mi ? above_mi->paletteColors : nullptr;
    const std::uint16_t* left_colors = left_mi ? left_mi->paletteColors : nullptr;
    // Merge the sorted lists of base colors from above and left to get
    // combined sorted color cache.
    while (above_n > 0 && left_n > 0) {
        const std::uint16_t v_above = above_colors[above_idx];
        const std::uint16_t v_left = left_colors[left_idx];
        if (v_left < v_above) {
            paletteAddToCache(cache, &n, v_left);
            ++left_idx, --left_n;
        } else {
            paletteAddToCache(cache, &n, v_above);
            ++above_idx, --above_n;
            if (v_left == v_above) {
                ++left_idx, --left_n;
            }
        }
    }
    while (above_n-- > 0) {
        const std::uint16_t val = above_colors[above_idx++];
        paletteAddToCache(cache, &n, val);
    }
    while (left_n-- > 0) {
        const std::uint16_t val = left_colors[left_idx++];
        paletteAddToCache(cache, &n, val);
    }
    assert(n <= 2 * paletteMaxSize);
    return n;
}

// clip_pixel / clip_pixel_highbd (definitions.h:245-247 SVT forms).
namespace {
std::uint8_t clipPixel(int value) {
    if (value > 255) {
        return 255;
    }
    if (value < 0) {
        return 0;
    }
    return static_cast<std::uint8_t>(value);
}
std::uint16_t clipPixelHighbd(int value, int bd) {
    const int max = (1 << bd) - 1;
    if (value > max) {
        return static_cast<std::uint16_t>(max);
    }
    if (value < 0) {
        return 0;
    }
    return static_cast<std::uint16_t>(value);
}
} // namespace

// palette_rd_y (palette.c:296-325).
void paletteRdY(PaletteCandInfo* cand, std::uint8_t* paletteSizeArray, int qpIndex, bool optColors,
                segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge, const int* data, int* centroids,
                int n, std::uint16_t* colorCache, int nCache, int bitDepth) {
    if (optColors) {
        optimizePaletteColors(colorCache, nCache, n, 1, centroids, bitDepth,
                              static_cast<std::uint8_t>(qpIndex));
    }
    const int k = removeDuplicates(centroids, n);
    if (k < paletteMinSize) {
        // Too few unique colors to create a palette. And DC_PRED will work
        // well for that case anyway. So skip.
        paletteSizeArray[0] = 0;
        return;
    }

    if (bitDepth > 8 /* EB_EIGHT_BIT */) {
        for (int i = 0; i < k; ++i) {
            cand->paletteColors[i] = clipPixelHighbd(centroids[i], bitDepth);
        }
    } else {
        for (int i = 0; i < k; ++i) {
            cand->paletteColors[i] = clipPixel(centroids[i]);
        }
    }
    paletteSizeArray[0] = static_cast<std::uint8_t>(k);
    std::uint8_t* const color_map = cand->colorIdxMap;
    int block_width, block_height, rows, cols;
    getBlockDimensions(bsize, 0, mbToBottomEdge, mbToRightEdge, &block_width, &block_height, &rows, &cols);
    calcIndices(data, centroids, color_map, rows * cols, k, 1);
    extendPaletteColorMap(color_map, cols, rows, block_width, block_height);
}

// update_cdf (cabac_context_model.h:76-106), duplicated from l7 (l13
// cannot link l7 without a CMake edit; the SYM1 wb-trio precedent).
namespace {
void updateCdfTwin(AomCdfProb* cdf, int val, int nsymbs) {
    assert(nsymbs < 17);
    const int count = cdf[nsymbs];
    cdf[nsymbs] += (count < 32);
    const int rate = 4 + (count >> 4) + (nsymbs > 3);
    int i = 0;
    for (; i < val; i++) {
        cdf[i] += static_cast<AomCdfProb>((32768 /* CDF_PROB_TOP */ - cdf[i]) >> rate);
    }
    for (; i < nsymbs - 1; i++) {
        cdf[i] = static_cast<AomCdfProb>(cdf[i] - (cdf[i] >> rate));
    }
}
} // namespace

// get_palette_params (palette.c:578-586).
void getPaletteParams(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                      AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                      const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                      int mbToBottomEdge, int mbToRightEdge, Av1ColorMapParam* params) {
    params->colorMap = colorMap;
    params->mapCdf = plane ? mapCdfUv : mapCdfY;
    params->colorCost = nullptr;
    params->nColors = paletteSizePlane;
    getBlockDimensions(bsize, plane, mbToBottomEdge, mbToRightEdge, &params->planeWidth, nullptr, &params->rows,
                       &params->cols);
}

// get_color_map_params (palette.c:588-600). The tx_size wall is dropped
// (the reference `(void)tx_size`).
void getColorMapParams(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                       AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                       const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                       int mbToBottomEdge, int mbToRightEdge, ColorMapType type, Av1ColorMapParam* params) {
    std::memset(params, 0, sizeof(*params));
    switch (type) {
    case ColorMapType::paletteMap:
        getPaletteParams(mapCdfY, mapCdfUv, colorMap, paletteSizePlane, plane, bsize, mbToBottomEdge, mbToRightEdge,
                         params);
        break;
    default:
        assert(0 && "Invalid color map type");
        return;
    }
}

// get_palette_params_rate (palette.c:602-613).
void getPaletteParamsRate(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                          const std::uint8_t* colorMap, int paletteSizePlane, int plane,
                          segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge,
                          Av1ColorMapParam* params) {
    params->colorMap = colorMap;
    params->mapCdf = nullptr;
    params->colorCost = plane ? nullptr : colorCostTable;
    params->nColors = paletteSizePlane;
    getBlockDimensions(bsize, plane, mbToBottomEdge, mbToRightEdge, &params->planeWidth, nullptr, &params->rows,
                       &params->cols);
}

// get_color_map_params_rate (palette.c:615-627).
void getColorMapParamsRate(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                           const std::uint8_t* colorMap, int paletteSizePlane, int plane,
                           segmentation::BlockSize bsize, int mbToBottomEdge, int mbToRightEdge, ColorMapType type,
                           Av1ColorMapParam* params) {
    std::memset(params, 0, sizeof(*params));
    switch (type) {
    case ColorMapType::paletteMap:
        getPaletteParamsRate(colorCostTable, colorMap, paletteSizePlane, plane, bsize, mbToBottomEdge, mbToRightEdge,
                             params);
        break;
    default:
        assert(0 && "Invalid color map type");
        return;
    }
}

// cost_and_tokenize_map (palette.c:781-815).
int costAndTokenizeMap(const Av1ColorMapParam* param, TokenExtra* tokens, int calcRate, int allowUpdateCdf,
                       AomCdfProb (*mapPbCdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)]) {
    const std::uint8_t* const color_map = param->colorMap;
    AomCdfProb (*map_cdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)] = param->mapCdf;
    const int (*color_cost)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors] = param->colorCost;
    const int plane_block_width = param->planeWidth;
    const int rows = param->rows;
    const int cols = param->cols;
    const int n = param->nColors;
    const int palette_size_idx = n - paletteMinSize;
    int this_rate = 0;
    TokenExtra* t = tokens;

    for (int k = 1; k < rows + cols - 1; ++k) {
        for (int j = (k < cols - 1 ? k : cols - 1); j >= (0 > k - rows + 1 ? 0 : k - rows + 1); --j) {
            const int i = k - j;
            int color_new_idx;
            const int color_ctx = fastPaletteColorIndexContext(color_map, plane_block_width, i, j, &color_new_idx);
            assert(color_new_idx >= 0 && color_new_idx < n);
            if (calcRate) {
                this_rate += (*color_cost)[palette_size_idx][color_ctx][color_new_idx];
            } else {
                t->token = static_cast<std::uint8_t>(color_new_idx);
                t->colorMapCdf = &mapPbCdf[palette_size_idx][color_ctx][0];
                ++t;
                if (allowUpdateCdf) {
                    updateCdfTwin(&map_cdf[palette_size_idx][color_ctx][0], color_new_idx, n);
                }
            }
        }
    }
    return this_rate;
}

// svt_av1_tokenize_color_map (palette.c:817-828).
int tokenizeColorMap(AomCdfProb (*mapCdfY)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                     AomCdfProb (*mapCdfUv)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)],
                     const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                     int mbToBottomEdge, int mbToRightEdge, ColorMapType type, int allowUpdateCdf, TokenExtra* tokens) {
    assert(plane == 0 || plane == 1);
    Av1ColorMapParam color_map_params;
    getColorMapParams(mapCdfY, mapCdfUv, colorMap, paletteSizePlane, plane, bsize, mbToBottomEdge, mbToRightEdge,
                      type, &color_map_params);
    // The first color index does not use context or entropy.
    tokens[0].token = color_map_params.colorMap[0];
    tokens[0].colorMapCdf = nullptr;
    AomCdfProb (*map_pb_cdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)] =
        plane ? mapCdfUv : mapCdfY;
    costAndTokenizeMap(&color_map_params, tokens + 1, 0, allowUpdateCdf, map_pb_cdf);
    return 1 + color_map_params.rows * color_map_params.cols - 1;
}

// svt_av1_cost_color_map (palette.c:830-837).
int costColorMap(const int (*colorCostTable)[kPaletteSizes][kPaletteColorIndexContexts][kPaletteColors],
                 const std::uint8_t* colorMap, int paletteSizePlane, int plane, segmentation::BlockSize bsize,
                 int mbToBottomEdge, int mbToRightEdge, ColorMapType type) {
    assert(plane == 0 || plane == 1);
    Av1ColorMapParam color_map_params;
    getColorMapParamsRate(colorCostTable, colorMap, paletteSizePlane, plane, bsize, mbToBottomEdge, mbToRightEdge,
                          type, &color_map_params);
    AomCdfProb (*map_pb_cdf)[kPaletteColorIndexContexts][cdfSize(kPaletteColors)] = nullptr;
    return costAndTokenizeMap(&color_map_params, nullptr, 1, 0, map_pb_cdf);
}

// search_palette_luma (palette.c:388-563).
void searchPaletteLuma(PaletteSearchCtx& c) {
    int colors;
    const bool is16bit = c.is16bit > 0;
    const unsigned palette_bit_depth = is16bit ? 10 /* EB_TEN_BIT */ : 8 /* EB_EIGHT_BIT */;

    const std::uint8_t* const src =
        c.src8 + ((c.blkOrgX + c.blkOrgY * c.srcStride) << (is16bit ? 1 : 0));

    int block_width, block_height, rows, cols;
    getBlockDimensions(c.bsize, 0, c.mbToBottomEdge, c.mbToRightEdge, &block_width, &block_height, &rows, &cols);

    int count_buf[1 << 12];
    const unsigned bit_depth = c.encoderBitDepth;

    if (is16bit) {
        colors = countColorsHighbd(c.src16 + c.blkOrgX + c.blkOrgY * c.srcStride, c.srcStride, rows, cols,
                                   static_cast<int>(bit_depth), count_buf);
    } else {
        colors = countColors(src, c.srcStride, rows, cols, count_buf);
    }

    if (colors <= 1 || colors > 64) {
        return;
    }
    // FTR_RTC_INTER_PALETTE (live): the top-8-coverage gate, inter
    // frames only (palette.c:417-449).
    if (c.sliceInter && colors > paletteMaxSize) {
        constexpr int kRtcInterPaletteCovTh = 55;
        const int nvals = is16bit ? (1 << bit_depth) : 256;
        int top[paletteMaxSize] = {0}; // PALETTE_MAX_SIZE largest per-value counts, descending
        for (int v = 0; v < nvals; v++) {
            const int cnt = count_buf[v];
            if (cnt > top[paletteMaxSize - 1]) {
                int j = paletteMaxSize - 1;
                while (j > 0 && top[j - 1] < cnt) {
                    top[j] = top[j - 1];
                    j--;
                }
                top[j] = cnt;
            }
        }
        int top8 = 0;
        for (int i = 0; i < paletteMaxSize; i++) {
            top8 += top[i];
        }
        if (top8 * 100 < rows * cols * kRtcInterPaletteCovTh) {
            return;
        }
    }

    const int max_n = colors < paletteMaxSize ? colors : paletteMaxSize;
    const int min_n = paletteMinSize;

    int* data = c.kmeansData;
    int centroids[paletteMaxSize];
    int lb, ub;

    lb = ub = is16bit ? static_cast<int>(c.src16[c.blkOrgX + c.blkOrgY * c.srcStride]) : static_cast<int>(src[0]);

    for (int r = 0; r < rows; ++r) {
        for (int col = 0; col < cols; ++col) {
            const int val = is16bit ? static_cast<int>(c.src16[r * c.srcStride + col])
                                    : static_cast<int>(src[r * c.srcStride + col]);

            data[r * cols + col] = val;
            if (val < lb) {
                lb = val;
            }
            if (val > ub) {
                ub = val;
            }
        }
    }
    //  Dominant-color search
    const std::uint8_t dominant_color_step = c.dominantColorStep;
    if (dominant_color_step != static_cast<std::uint8_t>(~0)) {
        //  Extract dominant colors
        int top_colors[paletteMaxSize] = {0};
        for (int i = 0; i < max_n; ++i) {
            int max_count = 0;
            for (int j = 0; j < (1 << palette_bit_depth); ++j) {
                if (count_buf[j] > max_count) {
                    max_count = count_buf[j];
                    top_colors[i] = j;
                }
            }
            count_buf[top_colors[i]] = 0;
        }
        for (int n = max_n; n >= min_n; n -= dominant_color_step) {
            for (int i = 0; i < n; ++i) {
                centroids[i] = top_colors[i];
            }

            const std::uint32_t cand_index = *c.totPaletteCands;

            paletteRdY(&c.paletteCand[cand_index], &c.paletteSizeArray[cand_index], c.qpIndex, false, c.bsize,
                       c.mbToBottomEdge, c.mbToRightEdge, data, centroids, n, nullptr, 0,
                       static_cast<int>(palette_bit_depth));

            if (c.paletteSizeArray[cand_index] >= paletteMinSize) {
                (*c.totPaletteCands)++;
            }
        }
    }

    // K-means search
    const std::uint8_t kmean_color_step = c.kmeanColorStep;
    if (kmean_color_step != static_cast<std::uint8_t>(~0)) {
        std::uint16_t color_cache[2 * paletteMaxSize];
        const int n_cache = getPaletteCacheY(c.mbToTopEdge, &c.above, &c.left, color_cache);
        for (int n = max_n; n >= min_n; n -= kmean_color_step) {
            if (colors == paletteMinSize) {
                centroids[0] = lb;
                centroids[1] = ub;
            } else {
                for (int i = 0; i < n; ++i) {
                    centroids[i] = lb + (2 * i + 1) * (ub - lb) / n / 2;
                }
                kMeans(data, centroids, c.paletteCand[*c.totPaletteCands].colorIdxMap, rows * cols, n, 1,
                       c.kMeansMaxItr);
            }
            if (c.centroidRefinement) {
                cacheBasedCentroidRefinement(data, rows, cols, n, centroids,
                                             c.paletteCand[*c.totPaletteCands].colorIdxMap, color_cache, n_cache);
            }
            const std::uint32_t cand_index = *c.totPaletteCands;

            paletteRdY(&c.paletteCand[cand_index], &c.paletteSizeArray[cand_index], c.qpIndex, true, c.bsize,
                       c.mbToBottomEdge, c.mbToRightEdge, data, centroids, n, color_cache, n_cache,
                       static_cast<int>(palette_bit_depth));

            if (c.paletteSizeArray[cand_index] >= paletteMinSize) {
                (*c.totPaletteCands)++;
            }
        }
    }
}

namespace {

// calc_dist, the AV1_K_MEANS_DIM = 1 instantiation (k_means_template.h:
// 25-31): the single squared difference.
int calcDist1(const int* p1, const int* p2) {
    int dist = 0;
    dist += (p1[0] - p2[0]) * (p1[0] - p2[0]); // SQR (utility.h:107)
    return dist;
}

} // namespace

// svt_av1_calc_indices_dim1 (k_means_template.h:33-45, DIM=1).
void calcIndicesDim1(const int* data, const int* centroids, std::uint8_t* indices, int n, int k) {
    for (int i = 0; i < n; ++i) {
        int min_dist = calcDist1(data + i, centroids);
        indices[i] = 0;
        for (int j = 1; j < k; ++j) {
            const int this_dist = calcDist1(data + i, centroids + j);
            if (this_dist < min_dist) {
                min_dist = this_dist;
                indices[i] = static_cast<std::uint8_t>(j); // k <= 8, no loss
            }
        }
    }
}

namespace {

// calc_dist, the AV1_K_MEANS_DIM = 2 instantiation (k_means_template.h:
// 25-31): the two squared differences summed.
int calcDist2(const int* p1, const int* p2) {
    int dist = 0;
    dist += (p1[0] - p2[0]) * (p1[0] - p2[0]); // SQR (utility.h:107)
    dist += (p1[1] - p2[1]) * (p1[1] - p2[1]);
    return dist;
}

} // namespace

// svt_av1_calc_indices_dim2 (k_means_template.h:33-45, DIM=2).
void calcIndicesDim2(const int* data, const int* centroids, std::uint8_t* indices, int n, int k) {
    for (int i = 0; i < n; ++i) {
        int min_dist = calcDist2(data + i * 2, centroids);
        indices[i] = 0;
        for (int j = 1; j < k; ++j) {
            const int this_dist = calcDist2(data + i * 2, centroids + j * 2);
            if (this_dist < min_dist) {
                min_dist = this_dist;
                indices[i] = static_cast<std::uint8_t>(j); // k <= 8, no loss
            }
        }
    }
}

namespace {

// lcg_next (random.h:23-26).
std::uint32_t lcgNext(std::uint32_t* state) {
    *state = static_cast<std::uint32_t>(*state * 1103515245ULL + 12345);
    return *state;
}

// lcg_rand16 (random.h:29-31).
std::uint32_t lcgRand16(std::uint32_t* state) {
    return (lcgNext(state) / 65536) % 32768;
}

// calc_centroids, the AV1_K_MEANS_DIM = 1 instantiation (k_means_template.h:
// 47-74). Empty clusters take data[lcg_rand16(&rand_state) % n] with
// rand_state seeded from data[0] EVERY call (:50).
void calcCentroidsDim1(const int* data, int* centroids, const std::uint8_t* indices, int n, int k) {
    int count[paletteMaxSize] = {0};
    std::uint32_t rand_state = static_cast<std::uint32_t>(data[0]);
    assert(n <= 32768);
    std::memset(centroids, 0, sizeof(centroids[0]) * k);
    for (int i = 0; i < n; ++i) {
        const int index = indices[i];
        assert(index < k);
        ++count[index];
        centroids[index] += data[i];
    }
    for (int i = 0; i < k; ++i) {
        if (count[i] == 0) {
            centroids[i] = data[lcgRand16(&rand_state) % n];
        } else {
            centroids[i] = (centroids[i] + (count[i] >> 1)) / count[i]; // DIVIDE_AND_ROUND (palette.c:18)
        }
    }
}

// calc_total_dist, the AV1_K_MEANS_DIM = 1 instantiation (k_means_template.h:
// 76-84).
std::int64_t calcTotalDistDim1(const int* data, const int* centroids, const std::uint8_t* indices, int n, int k) {
    std::int64_t dist = 0;
    (void)k;
    for (int i = 0; i < n; ++i) {
        dist += calcDist1(data + i, centroids + indices[i]);
    }
    return dist;
}

} // namespace

// svt_av1_k_means_dim1 (k_means_template.h:86-111, DIM=1).
void kMeansDim1(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int maxItr) {
    int pre_centroids[2 * paletteMaxSize];
    std::uint8_t pre_indices[maxSbSquare];

    calcIndicesDim1(data, centroids, indices, n, k);
    std::int64_t this_dist = calcTotalDistDim1(data, centroids, indices, n, k);

    for (int i = 0; i < maxItr; ++i) {
        const std::int64_t pre_dist = this_dist;
        std::memcpy(pre_centroids, centroids, sizeof(pre_centroids[0]) * k);
        std::memcpy(pre_indices, indices, sizeof(pre_indices[0]) * n);

        calcCentroidsDim1(data, centroids, indices, n, k);
        calcIndicesDim1(data, centroids, indices, n, k);
        this_dist = calcTotalDistDim1(data, centroids, indices, n, k);

        if (this_dist > pre_dist) {
            std::memcpy(centroids, pre_centroids, sizeof(pre_centroids[0]) * k);
            std::memcpy(indices, pre_indices, sizeof(pre_indices[0]) * n);
            break;
        }
        if (!std::memcmp(centroids, pre_centroids, sizeof(pre_centroids[0]) * k)) {
            break;
        }
    }
}

namespace {

// calc_centroids, the AV1_K_MEANS_DIM = 2 instantiation (k_means_template.h:
// 47-74).
void calcCentroidsDim2(const int* data, int* centroids, const std::uint8_t* indices, int n, int k) {
    int count[paletteMaxSize] = {0};
    std::uint32_t rand_state = static_cast<std::uint32_t>(data[0]);
    assert(n <= 32768);
    std::memset(centroids, 0, sizeof(centroids[0]) * k * 2);
    for (int i = 0; i < n; ++i) {
        const int index = indices[i];
        assert(index < k);
        ++count[index];
        centroids[index * 2] += data[i * 2];
        centroids[index * 2 + 1] += data[i * 2 + 1];
    }
    for (int i = 0; i < k; ++i) {
        if (count[i] == 0) {
            std::memcpy(centroids + i * 2, data + (lcgRand16(&rand_state) % n) * 2, sizeof(centroids[0]) * 2);
        } else {
            for (int j = 0; j < 2; ++j) {
                centroids[i * 2 + j] = (centroids[i * 2 + j] + (count[i] >> 1)) / count[i];
            }
        }
    }
}

// calc_total_dist, the AV1_K_MEANS_DIM = 2 instantiation (k_means_template.h:
// 76-84).
std::int64_t calcTotalDistDim2(const int* data, const int* centroids, const std::uint8_t* indices, int n, int k) {
    std::int64_t dist = 0;
    (void)k;
    for (int i = 0; i < n; ++i) {
        dist += calcDist2(data + i * 2, centroids + indices[i] * 2);
    }
    return dist;
}

} // namespace

// svt_av1_k_means_dim2 (k_means_template.h:86-111, DIM=2).
void kMeansDim2(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int maxItr) {
    int pre_centroids[2 * paletteMaxSize];
    std::uint8_t pre_indices[maxSbSquare];

    calcIndicesDim2(data, centroids, indices, n, k);
    std::int64_t this_dist = calcTotalDistDim2(data, centroids, indices, n, k);

    for (int i = 0; i < maxItr; ++i) {
        const std::int64_t pre_dist = this_dist;
        std::memcpy(pre_centroids, centroids, sizeof(pre_centroids[0]) * k * 2);
        std::memcpy(pre_indices, indices, sizeof(pre_indices[0]) * n);

        calcCentroidsDim2(data, centroids, indices, n, k);
        calcIndicesDim2(data, centroids, indices, n, k);
        this_dist = calcTotalDistDim2(data, centroids, indices, n, k);

        if (this_dist > pre_dist) {
            std::memcpy(centroids, pre_centroids, sizeof(pre_centroids[0]) * k * 2);
            std::memcpy(indices, pre_indices, sizeof(pre_indices[0]) * n);
            break;
        }
        if (!std::memcmp(centroids, pre_centroids, sizeof(pre_centroids[0]) * k * 2)) {
            break;
        }
    }
}

// av1_calc_indices (palette.c:31-39).
void calcIndices(const int* data, const int* centroids, std::uint8_t* indices, int n, int k, int dim) {
    if (dim == 1) {
        calcIndicesDim1(data, centroids, indices, n, k);
    } else if (dim == 2) {
        calcIndicesDim2(data, centroids, indices, n, k);
    } else {
        assert(0 && "Untemplated k means dimension");
    }
}

// av1_k_means (palette.c:45-53).
void kMeans(const int* data, int* centroids, std::uint8_t* indices, int n, int k, int dim, int maxItr) {
    if (dim == 1) {
        kMeansDim1(data, centroids, indices, n, k, maxItr);
    } else if (dim == 2) {
        kMeansDim2(data, centroids, indices, n, k, maxItr);
    } else {
        assert(0 && "Untemplated k means dimension");
    }
}

// optimize_palette_colors (palette.c:250-270).
void optimizePaletteColors(std::uint16_t* colorCache, int nCache, int nColors, int stride, int* centroids,
                           int bitDepth, std::uint8_t qpIndex) {
    if (nCache <= 0) {
        return;
    }
    for (int i = 0; i < nColors * stride; i += stride) {
        int min_diff = abs(static_cast<int>(centroids[i]) - static_cast<int>(colorCache[0]));
        int idx = 0;
        for (int j = 1; j < nCache; ++j) {
            const int this_diff = abs(static_cast<int>(centroids[i]) - static_cast<int>(colorCache[j]));
            if (this_diff < min_diff) {
                min_diff = this_diff;
                idx = j;
            }
        }
        const int min_threshold = (6 + (qpIndex >> 6)) << (bitDepth - 8);
        if (min_diff <= min_threshold) {
            centroids[i] = colorCache[idx];
        }
    }
}

// extend_palette_color_map (palette.c:275-294).
void extendPaletteColorMap(std::uint8_t* colorMap, int origWidth, int origHeight, int newWidth, int newHeight) {
    int j;
    assert(newWidth >= origWidth);
    assert(newHeight >= origHeight);
    if (newWidth == origWidth && newHeight == origHeight) {
        return;
    }
    for (j = origHeight - 1; j >= 0; --j) {
        std::memmove(colorMap + j * newWidth, colorMap + j * origWidth, origWidth);
        // Copy last column to extra columns.
        std::memset(colorMap + j * newWidth + origWidth, colorMap[j * newWidth + origWidth - 1],
                    newWidth - origWidth);
    }
    // Copy last row to extra rows.
    for (j = origHeight; j < newHeight; ++j) {
        std::memcpy(colorMap + j * newWidth, colorMap + (origHeight - 1) * newWidth, newWidth);
    }
}

// cache_based_centroid_refinement (palette.c:330-386).
void cacheBasedCentroidRefinement(int* data, int rows, int cols, int n, int* centroids, std::uint8_t* colorIdxMap,
                                  std::uint16_t* colorCache, int nCache) {
    const int total = rows * cols;
    std::uint8_t temp_map[maxSbSquare];

    // Compute baseline SSE
    std::uint64_t baseline_sse = 0;
    for (int i = 0; i < total; i++) {
        int diff = data[i] - centroids[colorIdxMap[i]];
        baseline_sse += static_cast<std::uint64_t>(diff) * diff;
    }

    for (int c = 0; c < n; c++) {
        int original = centroids[c];
        int best_val = original;
        std::uint64_t best_sse = baseline_sse;

        for (int k = 0; k < nCache; k++) {
            int candidate = colorCache[k];
            if (candidate == original) {
                continue;
            }
            centroids[c] = candidate;

            // Reassign pixels
            for (int i = 0; i < total; i++) {
                int best_idx = 0;
                int best_dist = abs(data[i] - centroids[0]);
                for (int j = 1; j < n; j++) {
                    int dist = abs(data[i] - centroids[j]);
                    if (dist < best_dist) {
                        best_dist = dist;
                        best_idx = j;
                    }
                }
                temp_map[i] = static_cast<std::uint8_t>(best_idx);
            }

            // Compute SSE
            std::uint64_t sse = 0;
            for (int i = 0; i < total; i++) {
                int diff = data[i] - centroids[temp_map[i]];
                sse += static_cast<std::uint64_t>(diff) * diff;
            }

            if (sse < best_sse) {
                best_sse = sse;
                best_val = candidate;
                std::memcpy(colorIdxMap, temp_map, total);
            }
        }

        centroids[c] = best_val;
    }
}

// svt_aom_palette_color_index_context_lookup (palette.c:641). Negative
// values are invalid (palette.c:640 comment).
const std::int32_t paletteColorIndexContextLookup[maxColorContextHash + 1] = {-1, -1, 0, -1, -1, 4, 3, 2, 1};

// av1_fast_palette_color_index_context_on_edge (palette.c:645-676).
int fastPaletteColorIndexContextOnEdge(const std::uint8_t* colorMap, int stride, int r, int c, int* colorIdx) {
    const bool has_left = (c - 1 >= 0);
    const bool has_above = (r - 1 >= 0);
    assert(r > 0 || c > 0);
    assert(has_above ^ has_left);
    assert(colorIdx);
    (void)has_left;

    const std::uint8_t color_neighbor = has_above ? colorMap[(r - 1) * stride + (c - 0)]
                                                  : colorMap[(r - 0) * stride + (c - 1)];
    // If the neighbor color has higher index than current color index, then we
    // move up by 1.
    *colorIdx = colorMap[r * stride + c];
    const std::uint8_t current_color = static_cast<std::uint8_t>(*colorIdx);
    if (color_neighbor > current_color) {
        (*colorIdx)++;
    } else if (color_neighbor == current_color) {
        *colorIdx = 0;
    }

    // Get hash value of context.
    // The non-diagonal neighbors get a weight of 2.
    const std::uint8_t color_score = 2;
    const std::uint8_t hash_multiplier = 1;
    const std::uint8_t color_index_ctx_hash =
        static_cast<std::uint8_t>(color_score * hash_multiplier);

    // Lookup context from hash.
    const int color_index_ctx = paletteColorIndexContextLookup[color_index_ctx_hash];
    assert(color_index_ctx == 0);
    (void)color_index_ctx;
    return 0;
}

namespace {

// NUM_PALETTE_NEIGHBORS (palette.c:642): left, top-left and top.
constexpr std::uint8_t numPaletteNeighbors = 3;
// INVALID_COLOR_IDX (palette.c:643).
constexpr std::uint8_t invalidColorIdx = 255;

} // namespace

// av1_fast_palette_color_index_context (palette.c:680-776).
int fastPaletteColorIndexContext(const std::uint8_t* colorMap, int stride, int r, int c, int* colorIdx) {
    assert(r > 0 || c > 0);

    const bool has_above = (r - 1 >= 0);
    const bool has_left = (c - 1 >= 0);
    assert(has_above || has_left);
    if (has_above ^ has_left) {
        return fastPaletteColorIndexContextOnEdge(colorMap, stride, r, c, colorIdx);
    }

    // This goes in the order of left, top, and top-left. This has the advantage
    // that unless anything here are not distinct or invalid, this will already
    // be in sorted order. Furthermore, if either of the first two is
    // invalid, we know the last one is also invalid.
    std::uint8_t color_neighbors[numPaletteNeighbors];
    color_neighbors[0] = colorMap[(r - 0) * stride + (c - 1)];
    color_neighbors[1] = colorMap[(r - 1) * stride + (c - 0)];
    color_neighbors[2] = colorMap[(r - 1) * stride + (c - 1)];

    // Aggregate duplicated values.
    // Since our array is so small, using a couple if statements is faster
    std::uint8_t scores[numPaletteNeighbors] = {2, 2, 1};
    std::uint8_t num_invalid_colors = 0;
    if (color_neighbors[0] == color_neighbors[1]) {
        scores[0] = static_cast<std::uint8_t>(scores[0] + scores[1]);
        color_neighbors[1] = invalidColorIdx;
        num_invalid_colors += 1;

        if (color_neighbors[0] == color_neighbors[2]) {
            scores[0] = static_cast<std::uint8_t>(scores[0] + scores[2]);
            num_invalid_colors += 1;
        }
    } else if (color_neighbors[0] == color_neighbors[2]) {
        scores[0] = static_cast<std::uint8_t>(scores[0] + scores[2]);
        num_invalid_colors += 1;
    } else if (color_neighbors[1] == color_neighbors[2]) {
        scores[1] = static_cast<std::uint8_t>(scores[1] + scores[2]);
        num_invalid_colors += 1;
    }

    const std::uint8_t num_valid_colors = static_cast<std::uint8_t>(numPaletteNeighbors - num_invalid_colors);

    std::uint8_t* color_rank = color_neighbors;
    std::uint8_t* score_rank = scores;

    // Sort everything
    if (num_valid_colors > 1) {
        if (color_neighbors[1] == invalidColorIdx) {
            scores[1] = scores[2];
            color_neighbors[1] = color_neighbors[2];
        }

        // We need to swap the first two elements if they have the same score but
        // the color indices are not in the right order
        if (score_rank[0] < score_rank[1] || (score_rank[0] == score_rank[1] && color_rank[0] > color_rank[1])) {
            const std::uint8_t tmp_score = score_rank[0];
            const std::uint8_t tmp_color = color_rank[0];
            score_rank[0] = score_rank[1];
            color_rank[0] = color_rank[1];
            score_rank[1] = tmp_score;
            color_rank[1] = tmp_color;
        }
        if (num_valid_colors > 2) {
            if (score_rank[0] < score_rank[2]) {
                const std::uint8_t tmp_score = score_rank[0];
                const std::uint8_t tmp_color = color_rank[0];
                score_rank[0] = score_rank[2];
                color_rank[0] = color_rank[2];
                score_rank[2] = tmp_score;
                color_rank[2] = tmp_color;
            }
            if (score_rank[1] < score_rank[2]) {
                const std::uint8_t tmp_score = score_rank[1];
                const std::uint8_t tmp_color = color_rank[1];
                score_rank[1] = score_rank[2];
                color_rank[1] = color_rank[2];
                score_rank[2] = tmp_score;
                color_rank[2] = tmp_color;
            }
        }
    }

    // If any of the neighbor colors has higher index than current color index,
    // then we move up by 1 unless the current color is the same as one of the
    // neighbors.
    *colorIdx = colorMap[r * stride + c];
    const std::uint8_t current_color = static_cast<std::uint8_t>(*colorIdx);
    for (int idx = 0; idx < num_valid_colors; idx++) {
        if (color_rank[idx] > current_color) {
            (*colorIdx)++;
        } else if (color_rank[idx] == current_color) {
            *colorIdx = idx;
            break;
        }
    }

    // Get hash value of context.
    std::uint8_t color_index_ctx_hash = 0;
    static const std::uint8_t hash_multipliers[numPaletteNeighbors] = {1, 2, 2};
    for (int idx = 0; idx < num_valid_colors; ++idx) {
        color_index_ctx_hash = static_cast<std::uint8_t>(color_index_ctx_hash + score_rank[idx] * hash_multipliers[idx]);
    }
    assert(color_index_ctx_hash > 0);
    assert(color_index_ctx_hash <= maxColorContextHash);

    // Lookup context from hash.
    const int color_index_ctx = 9 - color_index_ctx_hash;
    assert(color_index_ctx == paletteColorIndexContextLookup[color_index_ctx_hash]);
    assert(color_index_ctx >= 0);
    assert(color_index_ctx < 5); // PALETTE_COLOR_INDEX_CONTEXTS (cabac_context_model.h:238)
    return color_index_ctx;
}

} // namespace l13_palette
