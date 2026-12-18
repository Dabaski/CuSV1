// l6_pipeline - P3-2: the full-RD per-quadrant source-to-recon distortion.
//
// 1:1 port of calc_scr_to_recon_dist_per_quadrant
// (third_party/SVT-AV1/Source/Lib/Codec/product_coding_loop.c:7980-8033, 50
// non-blank reference lines) through the landed picops::spatialFullDistortion
// (the port of svt_spatial_full_distortion_kernel_c,
// C_DEFAULT/picture_operators_c.c:53-71).
//
// The reference reads ModeDecisionContext (hbd_md, blk_geom->sq_size, has_uv,
// uv_ctrls.uv_mode, rec_dist_per_quadrant[4]) and ModeDecisionCandidateBuffer
// (recon) and EbPictureBufferDesc (three planes + strides). The pinned build's
// SVT_EFFECTIVE_HBD_MD is 0 (CONFIG_ENABLE_HIGH_BIT_DEPTH 0,
// EbConfigMacros.h:55-57), so only the 8-bit svt_spatial_full_distortion_kernel
// arm is reachable; the 16-bit twin is named but dead.
//
// Oracle: tools/golden_gen/golden_p3rd Section 5 (expected_p3rd.txt tag
// rd_quad, 12 rows); replay test: tests/test_p3_2_rd_dist.cpp.
#pragma once

#include <cstdint>

namespace pipeline {

// The consumed windows of ModeDecisionContext / ModeDecisionCandidateBuffer /
// EbPictureBufferDesc / BlockGeom.
struct QuadDistInput {
    const std::uint8_t* srcY;
    const std::uint8_t* srcU;
    const std::uint8_t* srcV;
    std::uint32_t srcYStride;
    std::uint32_t srcUStride;
    std::uint32_t srcVStride;
    const std::uint8_t* recY;
    const std::uint8_t* recU;
    const std::uint8_t* recV;
    std::uint32_t recYStride;
    std::uint32_t recUStride;
    std::uint32_t recVStride;
    std::uint32_t inputOrigin;      // input_origin_index (luma)
    std::uint32_t inputCbOrigin;    // input_cb_origin_in_index (chroma)
    std::uint32_t blkOrigin;        // blk_origin_index (luma)
    std::uint32_t blkChromaOrigin;  // blk_chroma_origin_index (chroma)
    std::int32_t sqSize;            // ctx->blk_geom->sq_size
    bool hasUv;                     // ctx->has_uv
    std::uint8_t uvMode;            // ctx->uv_ctrls.uv_mode (CHROMA_MODE_0..2)
};

// calc_scr_to_recon_dist_per_quadrant (product_coding_loop.c:7980-8033):
// writes the four quadrant distances in c + (r << 1) order: [0] = (0,0),
// [1] = (1,0), [2] = (0,1), [3] = (1,1). Chroma (4:2:0, quadrant_size >> 1
// per side) is added only when has_uv && uv_mode <= CHROMA_MODE_1 &&
// quadrant_size > 4 (quadrant_size == 4 is luma-only).
void calcScrToReconDistPerQuadrant(const QuadDistInput& in, std::uint64_t recDistPerQuadrant[4]);

}  // namespace pipeline
