// P3-8a: CFL kernels + cost/alpha (chroma-from-luma).
//
// Ports the CFL kernel and cost/alpha surface the reference full-loop CFL
// path is built from:
//   cfl_idx_to_alpha            intra_prediction.h:134-142
//   get_scaled_luma_q0          cfl_c.c:16-20
//   svt_cfl_predict_lbd_c       cfl_c.c:26-41
//   svt_cfl_luma_subsampling_420_lbd_c  intra_prediction.c:421-443
//   svt_subtract_average_c      intra_prediction.c:451-477
//   compute_cfl_ac_components   product_coding_loop.c:3633-3676
//   av1_cost_calc_cfl           product_coding_loop.c:3327-3488
//   md_cfl_rd_pick_alpha        product_coding_loop.c:3500-3631
// svt_aom_get_intra_uv_fast_rate (rd_cost.c:476-530) is already ported in
// l16_rdo/rate_est.{h,cpp} (getIntraUvFastRate); the Section 16 cfl_uvrate
// rows replay against that landed function.
//
// The driver functions cfl_prediction / check_best_indepedant_cfl are wired into
// md_core.cpp fullLoopCore (the P3-4 named gates were replaced by the landed P3-8b
// calls). The chroma_detector assert at the pre-CFL chromaComplexity block stays P3-4.
// Named deviations: the hbd twins fold off (SVT_EFFECTIVE_HBD_MD == 0), and
// the CFL alpha / intra-uv rate families are fixture fillers in the Section 16
// oracle rows (the real default-derived tables are the l16_rdo bridge's).
#ifndef PIPELINE_MD_CFL_H
#define PIPELINE_MD_CFL_H

#include <cstdint>

#include "md_core.h"

namespace pipeline {
namespace mdc {

// CFL constants (definitions.h:329-332, :1112-1136).
constexpr int kCflBufLine = 32;
constexpr int kCflBufSquare = kCflBufLine * kCflBufLine;
constexpr int kCflAlphabetSizeLog2 = 4;
constexpr int kCflAlphabetSize = 1 << kCflAlphabetSizeLog2;

// cfl_idx_to_alpha (intra_prediction.h:134-142). pred_type: 0 = U, 1 = V.
std::int32_t cflIdxToAlpha(std::int32_t alpha_idx, std::int32_t joint_sign, int pred_type);

// svt_cfl_predict_lbd_c (cfl_c.c:26-41) over get_scaled_luma_q0 (:16-20).
void cflPredictLbd(const std::int16_t* pred_buf_q3, std::uint8_t* pred, std::int32_t pred_stride,
                   std::uint8_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth,
                   std::int32_t width, std::int32_t height);

// svt_cfl_luma_subsampling_420_lbd_c (intra_prediction.c:421-443).
void cflLumaSubsampling420Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height);

// P3-8v: HBD twins for the reference HBD CFL path (SVT_EFFECTIVE_HBD_MD).
// svt_cfl_predict_hbd_c (cfl_c.c:45-58) over get_scaled_luma_q0 (:16-20).
void cflPredictHbd(const std::int16_t* pred_buf_q3, std::uint16_t* pred, std::int32_t pred_stride,
                   std::uint16_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth,
                   std::int32_t width, std::int32_t height);

// svt_cfl_luma_subsampling_420_hbd_c (intra_prediction.c:437-445).
void cflLumaSubsampling420Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height);

// P3-8u: mapped 4:4:4 CFL AC input. The pinned SVT reference only carries the
// 4:2:0 luma subsampling; at 4:4:4 the chroma block has the luma block's
// dimensions, so every luma reconstruction sample enters the AC buffer at Q3
// (luma << 3, no subsampling) and subtractAverage removes the block average.
void cflLuma444Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                   std::int32_t width, std::int32_t height);

// P3-8w: HBD twin of the mapped 4:4:4 AC input. The uint16 luma sample enters
// the AC buffer at Q3 (luma << 3, no subsampling; 4095 << 3 = 32760 fits
// int16); subtractAverage then removes the block average with the same
// num_pel_log2 = 2 * log2(db) as the 4:2:0 path.
void cflLuma444Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                   std::int32_t width, std::int32_t height);

// P3-8y: mapped 4:2:2 CFL AC input. The pinned SVT reference only carries the
// 4:2:0 luma subsampling; at 4:2:2 (ss_x = 1, ss_y = 0) the chroma block is
// half the luma width and the full luma height, so each chroma sample is the
// average of its two horizontal luma samples at Q3 ((a + b) << 2) and
// subtractAverage then removes the block average over the CW x CH block.
void cflLumaSubsampling422Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height);

// P3-8aa: HBD twin of the mapped 4:2:2 CFL AC input. At 4:2:2 (ss_x = 1,
// ss_y = 0) each chroma sample is the average of its two horizontal uint16
// luma samples at Q3 ((a + b) << 2; 12-bit ceiling 4095 + 4095 = 8190, << 2
// = 32760 fits int16); subtractAverage then removes the CW x CH block average.
void cflLumaSubsampling422Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height);

// svt_subtract_average_c (intra_prediction.c:451-477).
void subtractAverage(std::int16_t* pred_buf_q3, std::int32_t width, std::int32_t height,
                     std::int32_t round_offset, std::int32_t num_pel_log2);

// compute_cfl_ac_components (product_coding_loop.c:3633-3676): luma recon
// (av1PerformInverseTransformReconLuma) -> 4:2:0 subsample -> AC average.
void computeCflAcComponents(FlCtx* ctx, MdCandBf* cand_bf);

// av1_cost_calc_cfl (product_coding_loop.c:3327-3488): CFL prediction into
// ctx->scratchPrediction, chroma residual + full_loop_uv (CB/CR arms), full
// distortion and coefficient bits. component_mask: 1 CHROMA, 2 CHROMA_CB,
// 3 CHROMA_CR, 4 ALL. full_dist is [DIST_TOTAL][DIST_CALC_TOTAL].
void av1CostCalcCfl(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t component_mask,
                    std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                    std::uint64_t full_dist[2][2], std::uint64_t* coeff_bits, bool check_dc);

// md_cfl_rd_pick_alpha (product_coding_loop.c:3500-3631): the alpha search
// over the CFL alphabet; writes the chosen (idx, signs), returns best_rd.
std::uint64_t mdCflRdPickAlpha(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                               std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                               std::uint8_t* cfl_alpha_idx, std::uint8_t* cfl_alpha_signs);

// cfl_prediction (product_coding_loop.c:3678-3848) - the CFL loop: if independent
// chroma data is available, compute CFL and compare to the best non-CFL chroma mode;
// otherwise fall back to the cfl_prediction_from_luma path. Uses the landed P3-8a
// kernels (compute_cfl_ac_components / md_cfl_rd_pick_alpha / av1_cost_calc_cfl) and
// the 2-entry intra/inter prediction table threaded on the context. The hbd twin
// (svt_cfl_predict_hbd / the hbd prediction path) folds off under the pinned
// 8-bit build (SVT_EFFECTIVE_HBD_MD == 0).
void cflPrediction(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                   std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index);

// check_best_indepedant_cfl (product_coding_loop.c:3850-3960) - the independent-chroma
// CFL check: compare CFL cost vs the best non-CFL independent chroma mode and select
// the best. Called only when ind_uv_avail (the caller gates it). Threads the same
// prediction / full-loop walls.
void checkBestIndependentCfl(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                             std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                             std::uint8_t cb_qindex,
                             std::uint64_t cb_full_distortion[2][2], std::uint64_t cr_full_distortion[2][2],
                             std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits);

}  // namespace mdc
}  // namespace pipeline

#endif  // PIPELINE_MD_CFL_H
