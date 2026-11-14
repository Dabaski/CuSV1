#include <algorithm>
#include <cassert>

#include "palette.h"
#include "segmentation.h"

namespace l13_palette {
namespace segmentation {

// svt_aom_segmentation_feature_signed (segmentation_params.c:16).
const std::int32_t kSegFeatureSigned[segLvlMax] = {1, 1, 1, 1, 1, 0, 0, 0};

// svt_aom_segmentation_feature_bits (segmentation_params.c:18).
const std::int32_t kSegFeatureBits[segLvlMax] = {8, 6, 6, 6, 6, 3, 0, 0};

// svt_aom_segmentation_feature_max (segmentation_params.c:20-21).
const std::int32_t kSegFeatureMax[segLvlMax] = {255, 63, 63, 63, 63, 7, 0, 0};

// calculate_segmentation_data (segmentation.c:260-271).
void calculateSegmentationData(SegmentationParams* segmentation_params) {
    for (int i = 0; i < maxSegments; i++) {
        for (int j = 0; j < segLvlMax; j++) {
            if (segmentation_params->feature_enabled[i][j]) {
                segmentation_params->last_active_seg_id = static_cast<std::uint8_t>(i);
                if (j >= segLvlRefFrame) {
                    segmentation_params->seg_id_pre_skip = 1;
                }
            }
        }
    }
}

namespace {

// The EbMeTierZeroPu bases consumed by the switch (me_context.h:48/:52/:68).
constexpr int kMeTierZeroPu32x32_0 = 1;
constexpr int kMeTierZeroPu16x16_0 = 5;
constexpr int kMeTierZeroPu8x8_0 = 21;

// get_msb, portable #else body (definitions.h:628-643): floor(log2(n)),
// n != 0. l7/l10/l13-palette precedent (the per-module local copy).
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

// svt_log2f_safe (definitions.h:591): get_msb((x) | 1).
std::uint16_t log2Safe(std::uint32_t x) {
    return static_cast<std::uint16_t>(getMsb(x | 1));
}

} // namespace

// aqSegmentId (segmentation.c:144-157, the extracted walk).
std::uint8_t aqSegmentId(std::uint16_t variance, const SegmentationParams* segmentation_params,
                         std::int32_t baseQIdx) {
    std::uint8_t segmentId = 0;
    for (int i = maxSegments - 1; i >= 0; i--) {
        // uint16 <= int16: both promote to int in the reference (signed).
        if (variance <= segmentation_params->variance_bin_edge[i]) {
            const std::int32_t qIndex = baseQIdx + segmentation_params->feature_data[i][segLvlAltQ];
            // Avoid lossless since SVT-AV1 doesn't support it.
            if (qIndex > 0) {
                segmentId = static_cast<std::uint8_t>(i);
                break;
            }
        }
    }
    return segmentId;
}

// find_segment_qps (segmentation.c:273-326), the pcs walls threaded as
// parameters (see the header note).
void findSegmentQps(SegmentationParams* segmentation_params, std::uint32_t b64TotalCount,
                    const std::uint16_t* const* variance) {
    std::uint16_t minVar = 0xFFFFu /*UINT16_MAX*/, maxVar = 0u /*MIN_UNSIGNED_VALUE*/, avgVar = 0;
    const float strength = 2; // to tune

    // get range of variance
    for (std::uint32_t sbIdx = 0; sbIdx < b64TotalCount; ++sbIdx) {
        const std::uint16_t* variancePtr = variance[sbIdx];
        std::uint32_t varIndex, localAvg = 0;
        // Loop over all 8x8s in a 64x64
        for (varIndex = kMeTierZeroPu8x8_0; varIndex <= 84u /*ME_TIER_ZERO_PU_8x8_63*/; varIndex++) {
            maxVar = static_cast<std::uint16_t>(std::max<std::uint16_t>(maxVar, variancePtr[varIndex]));
            minVar = static_cast<std::uint16_t>(std::min<std::uint16_t>(minVar, variancePtr[varIndex]));
            localAvg += variancePtr[varIndex];
        }
        avgVar = static_cast<std::uint16_t>(avgVar + (localAvg >> 6));
    }
    avgVar = static_cast<std::uint16_t>(avgVar / b64TotalCount);
    avgVar = log2Safe(avgVar);

    // get variance bin edges & QPs
    const std::uint16_t minVarLog = log2Safe(minVar);
    const std::uint16_t maxVarLog = log2Safe(maxVar);
    // ROUND is the identity on integers (utility.h:110 expands with 1/2 = 0),
    // so the false branch is the plain integer division.
    const std::uint16_t diff = static_cast<std::uint16_t>(maxVarLog - minVarLog);
    const std::uint16_t stepSize = diff <= maxSegments ? 1 : static_cast<std::uint16_t>(diff / maxSegments);
    std::uint16_t binEdge = static_cast<std::uint16_t>(minVarLog + stepSize);
    std::uint16_t binCenter = static_cast<std::uint16_t>(binEdge >> 1);

    for (int i = maxSegments - 1; i >= 0; i--) {
        // POW2(bin_edge) = 1 << bin_edge, narrowed to int16_t (wraps at
        // bin_edge >= 16 - the reference's own narrowing).
        segmentation_params->variance_bin_edge[i] = static_cast<std::int16_t>(1 << binEdge);
        segmentation_params->feature_data[i][segLvlAltQ] = static_cast<std::int16_t>(
            static_cast<int>(static_cast<std::uint16_t>(strength)) *
            (std::max(1, static_cast<int>(binCenter)) - static_cast<int>(avgVar)));
        binEdge = static_cast<std::uint16_t>(binEdge + stepSize);
        binCenter = static_cast<std::uint16_t>(binCenter + stepSize);
    }
    if (segmentation_params->feature_data[0][segLvlAltQ] < 0) {
        // avoid lossless block
        segmentation_params->feature_data[0][segLvlAltQ] = 0;
    }
}

// get_variance_for_cu (segmentation.c:23-84).
std::uint16_t getVarianceForCu(BlockSize bsize, int orgX, int orgY, const std::uint16_t* variancePtr) {
    int index0, index1;
    switch (bsize) {
    case BlockSize::BLOCK_4X4:
    case BlockSize::BLOCK_4X8:
    case BlockSize::BLOCK_8X4:
    case BlockSize::BLOCK_8X8:
        index0 = index1 = kMeTierZeroPu8x8_0 + ((orgX >> 3) + orgY);
        break;

    case BlockSize::BLOCK_8X16:
        index0 = kMeTierZeroPu8x8_0 + ((orgX >> 3) + orgY);
        index1 = index0 + 1;
        break;

    case BlockSize::BLOCK_16X8:
        index0 = kMeTierZeroPu8x8_0 + ((orgX >> 3) + orgY);
        index1 = index0 + orgY;
        break;

    case BlockSize::BLOCK_4X16:
    case BlockSize::BLOCK_16X4:
    case BlockSize::BLOCK_16X16:
        index0 = index1 = kMeTierZeroPu16x16_0 + ((orgX >> 4) + (orgY >> 2));
        break;

    case BlockSize::BLOCK_16X32:
        index0 = kMeTierZeroPu16x16_0 + ((orgX >> 4) + (orgY >> 2));
        index1 = index0 + 1;
        break;

    case BlockSize::BLOCK_32X16:
        index0 = kMeTierZeroPu16x16_0 + ((orgX >> 4) + (orgY >> 2));
        index1 = index0 + (orgY >> 2);
        break;

    case BlockSize::BLOCK_8X32:
    case BlockSize::BLOCK_32X8:
    case BlockSize::BLOCK_32X32:
        index0 = index1 = kMeTierZeroPu32x32_0 + ((orgX >> 5) + (orgY >> 4));
        break;

    case BlockSize::BLOCK_32X64:
        index0 = kMeTierZeroPu32x32_0 + ((orgX >> 5) + (orgY >> 4));
        index1 = index0 + 1;
        break;

    case BlockSize::BLOCK_64X32:
        index0 = kMeTierZeroPu32x32_0 + ((orgX >> 5) + (orgY >> 4));
        index1 = index0 + (orgY >> 4);
        break;
    default:
        index0 = index1 = 0;
        break;
    }
    return static_cast<std::uint16_t>((variancePtr[index0] + variancePtr[index1]) >> 1);
}

// ---- A12P: the ROI-map apply path (segmentation.c:87-158) ----

// roi_map_apply_segmentation_based_quantization (:87-120), the map read.
std::uint8_t roiMapSegmentId(int sbSize128, std::int32_t maxInputLumaWidth, std::int32_t sbOrgX,
                             std::int32_t sbOrgY, const std::uint8_t* b64SegMap, BlockSize bsize, int orgX,
                             int orgY) {
    const int stride_b64 = (maxInputLumaWidth + 63) / 64;
    std::uint8_t segment_id = maxSegments;
    if (!sbSize128) {
        const int column_b64 = sbOrgX >> 6;
        const int row_b64 = sbOrgY >> 6;
        segment_id = b64SegMap[row_b64 * stride_b64 + column_b64];
    } else { // sb128
        // 4 b64 blocks to check intersection
        const int b64_seg_columns[4] = {sbOrgX, sbOrgX + 64, sbOrgX, sbOrgX + 64};
        const int b64_seg_rows[4] = {sbOrgY, sbOrgY, sbOrgY + 64, sbOrgY + 64};
        const int blk_org_x = sbOrgX + orgX;
        const int blk_org_y = sbOrgY + orgY;
        const int bwidth = l13_palette::kBlockSizeWide[static_cast<int>(bsize)];
        const int bheight = l13_palette::kBlockSizeHigh[static_cast<int>(bsize)];
        for (int i = 0; i < 4; ++i) {
            if (blk_org_x < b64_seg_columns[i] + 64 && blk_org_x + bwidth > b64_seg_columns[i] &&
                blk_org_y < b64_seg_rows[i] + 64 && blk_org_y + bheight > b64_seg_rows[i]) {
                const int column_b64 = b64_seg_columns[i] >> 6;
                const int row_b64 = b64_seg_rows[i] >> 6;
                segment_id =
                    segment_id < b64SegMap[row_b64 * stride_b64 + column_b64]
                        ? segment_id
                        : b64SegMap[row_b64 * stride_b64 + column_b64];
            }
        }
    }
    assert(segment_id != maxSegments);
    if (segment_id == maxSegments) {
        // No intersection with any segment, assign to segment 0
        segment_id = 0;
    }
    return segment_id;
}

// svt_aom_apply_segmentation_based_quantization (:136-158).
std::uint8_t applySegmentationBasedQuantization(const RoiSegApply& c) {
    if (c.hasRoiMap) {
        const std::uint8_t roi_id =
            roiMapSegmentId(c.sbSize128, c.maxInputLumaWidth, c.sbOrgX, c.sbOrgY, c.b64SegMap, c.bsize, c.orgX,
                            c.orgY);
        // The descending q > 0 walk (:122-130). The fall-through is dead
        // for setup data (the CLIP3 keeps base + delta >= 1 per segment);
        // the port returns the roi id there (named).
        std::uint8_t segment_id = roi_id;
        for (int i = segment_id; i >= 0; i--) {
            const std::int32_t q_index = c.baseQIdx + c.segmentationParams->feature_data[i][segLvlAltQ];
            // Avoid lossless since SVT-AV1 doesn't support it.
            if (q_index > 0) {
                segment_id = static_cast<std::uint8_t>(i);
                break;
            }
            if (i == 0) {
                return roi_id;
            }
        }
        return segment_id;
    }
    const std::uint16_t variance = getVarianceForCu(c.bsize, c.orgX, c.orgY, c.variancePtr);
    return aqSegmentId(variance, c.segmentationParams, c.baseQIdx);
}

// ---- A12P: the setup path (segmentation.c:160-258) ----

namespace {
// CLIP3 (utility.h).
inline std::int32_t clip3(std::int32_t minVal, std::int32_t maxVal, std::int32_t value) {
    if (value < minVal) {
        return minVal;
    }
    if (value > maxVal) {
        return maxVal;
    }
    return value;
}
} // namespace

// roi_map_setup_segmentation (:160-237).
void roiMapSetupSegmentation(SegmentationParams* segmentation_params, const RoiMapSetup& c) {
    segmentation_params->segmentation_enabled = 1;
    segmentation_params->segmentation_update_data = 1;
    segmentation_params->segmentation_update_map = 1;
    segmentation_params->segmentation_temporal_update = 0;

    // A per-segment qindex of 0 is lossless, which SVT-AV1 does not support, and
    // base_q_idx + delta > 255 overflows the qindex range. Clamp the user's ROI
    // delta so the resulting segment qindex stays in [1, MAXQ].
    const int base_q_idx = c.baseQIdx;
    for (int i = 0; i <= c.maxSegId; i++) {
        segmentation_params->feature_enabled[i][segLvlAltQ] = 1;
        segmentation_params->feature_data[i][segLvlAltQ] =
            static_cast<std::int16_t>(clip3(1 - base_q_idx, 255 - base_q_idx, c.segQp[i]));
        segmentation_params->feature_enabled[i][segLvlAltLfYV] = 1;
        segmentation_params->feature_enabled[i][segLvlAltLfYH] = 1;
        segmentation_params->feature_enabled[i][segLvlAltLfU] = 1;
        segmentation_params->feature_enabled[i][segLvlAltLfV] = 1;
    }

    // setup loop filter data
    std::int32_t filter_level[4];
    const std::uint8_t qindex = static_cast<std::uint8_t>(base_q_idx);
    c.pickQ(c.pickQCtx, qindex, filter_level);
    for (int i = 0; i <= c.maxSegId; i++) {
        const std::uint8_t qindex_seg =
            static_cast<std::uint8_t>(clip3(0, 255, qindex + segmentation_params->feature_data[i][segLvlAltQ]));
        std::int32_t filter_level_seg[4];
        c.pickQ(c.pickQCtx, qindex_seg, filter_level_seg);
        if (segmentation_params->feature_enabled[i][segLvlAltLfYV]) {
            segmentation_params->feature_data[i][segLvlAltLfYV] =
                static_cast<std::int16_t>(filter_level_seg[0] - filter_level[0]);
        }
        if (segmentation_params->feature_enabled[i][segLvlAltLfYH]) {
            segmentation_params->feature_data[i][segLvlAltLfYH] =
                static_cast<std::int16_t>(filter_level_seg[1] - filter_level[1]);
        }
        if (segmentation_params->feature_enabled[i][segLvlAltLfU]) {
            segmentation_params->feature_data[i][segLvlAltLfU] =
                static_cast<std::int16_t>(filter_level_seg[2] - filter_level[2]);
        }
        if (segmentation_params->feature_enabled[i][segLvlAltLfV]) {
            segmentation_params->feature_data[i][segLvlAltLfV] =
                static_cast<std::int16_t>(filter_level_seg[3] - filter_level[3]);
        }
    }
    calculateSegmentationData(segmentation_params);
}

// svt_aom_setup_segmentation (:239-258).
void setupSegmentation(SegmentationParams* segmentation_params, const SegSetupCarrier& c) {
    if (c.hasRoiMap) {
        RoiMapSetup roi{};
        roi.segQp = c.segQp;
        roi.maxSegId = c.maxSegId;
        roi.baseQIdx = c.baseQIdx;
        roi.pickQ = c.pickQ;
        roi.pickQCtx = c.pickQCtx;
        roiMapSetupSegmentation(segmentation_params, roi);
        return;
    }
    segmentation_params->segmentation_enabled = c.aqMode == 1 ? 1 : 0;
    if (segmentation_params->segmentation_enabled) {
        segmentation_params->segmentation_update_data =
            1; //always updating for now. Need to set this based on actual deltas
        segmentation_params->segmentation_update_map = 1;
        segmentation_params->segmentation_temporal_update = 0; //!frame_is_intra_only(pcs->ppcs);
        findSegmentQps(segmentation_params, c.b64TotalCount, c.variance);
        for (int i = 0; i < maxSegments; i++) {
            segmentation_params->feature_enabled[i][segLvlAltQ] = 1;
        }

        calculateSegmentationData(segmentation_params);
    }
}

} // namespace segmentation
} // namespace l13_palette
