// l6_pipeline - P3-2: calc_scr_to_recon_dist_per_quadrant (see rd_dist.h).
#include "rd_dist.h"

#include "picops.h"

namespace pipeline {

void calcScrToReconDistPerQuadrant(const QuadDistInput& in, std::uint64_t recDistPerQuadrant[4]) {
    // product_coding_loop.c:7980-8033.
    // The reference selects svt_spatial_full_distortion_kernel vs its 16-bit
    // twin on SVT_EFFECTIVE_HBD_MD(ctx->hbd_md), pinned 0 (8-bit).
    const std::int32_t quadrantSize = in.sqSize >> 1;
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 2; ++c) {
            recDistPerQuadrant[c + (r << 1)] = picops::spatialFullDistortion(
                in.srcY,
                in.inputOrigin + (std::uint32_t)(c * quadrantSize + (r * quadrantSize) * (int)in.srcYStride),
                in.srcYStride, in.recY,
                in.blkOrigin + (std::uint32_t)(c * quadrantSize + (r * quadrantSize) * (int)in.recYStride),
                in.recYStride, (std::uint32_t)quadrantSize, (std::uint32_t)quadrantSize);
            // If quadrant_size == 4 then rec_dist_per_quadrant will have luma
            // only because spatial_full_dist_type_fun does not support smaller
            // than 4x4.
            if (in.hasUv && in.uvMode <= 1 /* CHROMA_MODE_1 */ && quadrantSize > 4) {
                recDistPerQuadrant[c + (r << 1)] += picops::spatialFullDistortion(
                    in.srcU,
                    in.inputCbOrigin +
                        (std::uint32_t)(c * (quadrantSize >> 1) + (r * (quadrantSize >> 1)) * (int)in.srcUStride),
                    in.srcUStride, in.recU,
                    in.blkChromaOrigin +
                        (std::uint32_t)(c * (quadrantSize >> 1) + (r * (quadrantSize >> 1)) * (int)in.recUStride),
                    in.recUStride, (std::uint32_t)(quadrantSize >> 1), (std::uint32_t)(quadrantSize >> 1));
                recDistPerQuadrant[c + (r << 1)] += picops::spatialFullDistortion(
                    in.srcV,
                    in.inputCbOrigin +
                        (std::uint32_t)(c * (quadrantSize >> 1) + (r * (quadrantSize >> 1)) * (int)in.srcVStride),
                    in.srcVStride, in.recV,
                    in.blkChromaOrigin +
                        (std::uint32_t)(c * (quadrantSize >> 1) + (r * (quadrantSize >> 1)) * (int)in.recVStride),
                    in.recVStride, (std::uint32_t)(quadrantSize >> 1), (std::uint32_t)(quadrantSize >> 1));
            }
        }
    }
}

}  // namespace pipeline
