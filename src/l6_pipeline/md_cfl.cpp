// P3-8a: CFL kernels + cost/alpha. See md_cfl.h for the function map.
#include "md_cfl.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>

#include "src_ops.h"

namespace pipeline {
namespace mdc {

namespace {

constexpr int kCflChroma = 1;    // COMPONENT_CHROMA
constexpr int kCflChromaCb = 2;  // COMPONENT_CHROMA_CB
constexpr int kCflChromaCr = 3;  // COMPONENT_CHROMA_CR
constexpr int kCflAll = 4;       // COMPONENT_ALL

// ROUND_POWER_OF_TWO_SIGNED (cfl_c.c:17-18).
std::int32_t roundPowerOfTwoSigned(std::int32_t value, int n) {
    return value < 0 ? -(((static_cast<std::int32_t>(-value) + ((1 << n) >> 1))) >> n)
                     : ((value + ((1 << n) >> 1)) >> n);
}

// get_scaled_luma_q0 (cfl_c.c:16-20).
std::int32_t getScaledLumaQ0(std::int32_t alpha_q3, std::int16_t pred_buf_q3) {
    const std::int32_t scaled_luma_q6 = alpha_q3 * pred_buf_q3;
    return roundPowerOfTwoSigned(scaled_luma_q6, 6);
}

// clip_pixel_highbd (definitions.h:704-712).
std::int32_t clipPixelHighbd(std::int32_t val, std::int32_t bd) {
    switch (bd) {
    case 8:
    default:
        return std::clamp(val, 0, 255);
    case 10:
        return std::clamp(val, 0, 1023);
    case 12:
        return std::clamp(val, 0, 4095);
    }
}

// ROUND_UV (definitions.h:319-321).
inline std::uint32_t roundUv(std::uint32_t x) { return (x >> 3) << 3; }

}  // namespace

std::int32_t cflIdxToAlpha(std::int32_t alpha_idx, std::int32_t joint_sign, int pred_type) {
    // CFL_SIGN_U/V + CFL_SIGN_ZERO/NEG/POS (definitions.h:1124-1135).
    const std::int32_t alpha_sign = (pred_type == 0 /* CFL_PRED_U */) ? (((joint_sign + 1) * 11) >> 5)
                                                                      : ((joint_sign + 1) - 3 * (((joint_sign + 1) * 11) >> 5));
    if (alpha_sign == 0 /* CFL_SIGN_ZERO */) {
        return 0;
    }
    const std::int32_t abs_alpha_q3 = (pred_type == 0 /* CFL_PRED_U */) ? (alpha_idx >> kCflAlphabetSizeLog2)
                                                                        : (alpha_idx & (kCflAlphabetSize - 1));
    return (alpha_sign == 2 /* CFL_SIGN_POS */) ? abs_alpha_q3 + 1 : -abs_alpha_q3 - 1;
}

void cflPredictLbd(const std::int16_t* pred_buf_q3, std::uint8_t* pred, std::int32_t pred_stride,
                   std::uint8_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth,
                   std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            dst[i] = static_cast<std::uint8_t>(
                clipPixelHighbd(getScaledLumaQ0(alpha_q3, pred_buf_q3[i]) + static_cast<std::int16_t>(pred[i]),
                                bit_depth));
        }
        dst += dst_stride;
        pred += pred_stride;
        pred_buf_q3 += kCflBufLine;
    }
}

void cflLumaSubsampling420Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j += 2) {
        for (std::int32_t i = 0; i < width; i += 2) {
            const std::int32_t bot = i + input_stride;
            output_q3[i >> 1] = static_cast<std::int16_t>((input[i] + input[i + 1] + input[bot] + input[bot + 1]) << 1);
        }
        input += input_stride << 1;
        output_q3 += kCflBufLine;
    }
}

// P3-8v: HBD twins of the reference CFL kernels (cfl_c.c:45-58,
// intra_prediction.c:437-445). The uint16 prediction path clips at the live
// bit depth (10 or 12 in the port; clip_pixel_highbd, definitions.h:704-712).
void cflPredictHbd(const std::int16_t* pred_buf_q3, std::uint16_t* pred, std::int32_t pred_stride,
                   std::uint16_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth,
                   std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            dst[i] = static_cast<std::uint16_t>(
                clipPixelHighbd(getScaledLumaQ0(alpha_q3, pred_buf_q3[i]) + static_cast<std::int16_t>(pred[i]),
                                bit_depth));
        }
        dst += dst_stride;
        pred += pred_stride;
        pred_buf_q3 += kCflBufLine;
    }
}

void cflLumaSubsampling420Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j += 2) {
        for (std::int32_t i = 0; i < width; i += 2) {
            const std::int32_t bot = i + input_stride;
            output_q3[i >> 1] = static_cast<std::int16_t>((input[i] + input[i + 1] + input[bot] + input[bot + 1]) << 1);
        }
        input += input_stride << 1;
        output_q3 += kCflBufLine;
    }
}

// P3-8u: mapped 4:4:4 CFL AC input. The pinned SVT reference only carries the
// 4:2:0 luma subsampling (intra_prediction.c:421-431); at 4:4:4 the chroma
// block has the luma block's dimensions, so every luma reconstruction sample
// enters the AC buffer at Q3 (luma << 3, no subsampling), then subtractAverage
// removes the block average (same averaging as the 4:2:0 path).
void cflLuma444Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                   std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            output_q3[i] = static_cast<std::int16_t>(input[i] << 3);
        }
        input += input_stride;
        output_q3 += kCflBufLine;
    }
}

// P3-8w: HBD twin of the mapped 4:4:4 AC input (the reference only carries the
// 4:2:0 luma subsampling). Every uint16 luma sample enters at Q3 (luma << 3;
// 4095 << 3 = 32760 fits int16), then subtractAverage removes the block
// average. This is the mapped extension P3-8u documented for 8-bit.
void cflLuma444Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                   std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            output_q3[i] = static_cast<std::int16_t>(input[i] << 3);
        }
        input += input_stride;
        output_q3 += kCflBufLine;
    }
}

// P3-8y: mapped 4:2:2 CFL AC input. Horizontal-only subsampling (ss_x = 1,
// ss_y = 0): each chroma sample is the average of its horizontal luma pair at
// Q3 ((a + b) << 2). Same mapped-extension status as the 4:4:4 AC input above
// (the pinned reference only carries 4:2:0 subsampling).
void cflLumaSubsampling422Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3,
                              std::int32_t width, std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            output_q3[i] = static_cast<std::int16_t>((input[2 * i] + input[2 * i + 1]) << 2);
        }
        input += input_stride;
        output_q3 += kCflBufLine;
    }
}

// P3-8aa: HBD twin of the mapped 4:2:2 CFL AC input (ss_x = 1, ss_y = 0):
// each chroma sample is the average of its horizontal uint16 luma pair at Q3
// ((a + b) << 2). Same mapped-extension status as the LBD 4:2:2 and the 4:4:4
// AC inputs (the pinned reference only carries 4:2:0 subsampling).
void cflLumaSubsampling422Hbd(const std::uint16_t* input, std::int32_t input_stride,
                              std::int16_t* output_q3, std::int32_t width,
                              std::int32_t height) {
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            output_q3[i] = static_cast<std::int16_t>(
                (static_cast<std::int32_t>(input[2 * i]) +
                 static_cast<std::int32_t>(input[2 * i + 1]))
                << 2);
        }
        input += input_stride;
        output_q3 += kCflBufLine;
    }
}

void subtractAverage(std::int16_t* pred_buf_q3, std::int32_t width, std::int32_t height,
                     std::int32_t round_offset, std::int32_t num_pel_log2) {
    std::int32_t sum_q3 = 0;
    std::int16_t* pred_buf = pred_buf_q3;
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            sum_q3 += pred_buf[i];
        }
        pred_buf += kCflBufLine;
    }
    const std::int32_t avg_q3 = (sum_q3 + round_offset) >> num_pel_log2;
    for (std::int32_t j = 0; j < height; j++) {
        for (std::int32_t i = 0; i < width; i++) {
            pred_buf_q3[i] -= static_cast<std::int16_t>(avg_q3);
        }
        pred_buf_q3 += kCflBufLine;
    }
}

void computeCflAcComponents(FlCtx* ctx, MdCandBf* cand_bf) {
    const MdGeom& blk_geom = ctx->geom;
    // 1: recon the luma (av1_perform_inverse_transform_recon_luma).
    av1PerformInverseTransformReconLuma(ctx, cand_bf);
    // 2: form the pred_buf_q3 (block origin offset in the cfl_temp recon).
    const std::int32_t org_x = ctx->blk_org_x - static_cast<std::int32_t>(ctx->sb_origin_x);
    const std::int32_t org_y = ctx->blk_org_y - static_cast<std::int32_t>(ctx->sb_origin_y);
    const std::uint32_t rec_luma_offset =
        (roundUv(static_cast<std::uint32_t>(org_y)) * cand_bf->recon.stride) +
        roundUv(static_cast<std::uint32_t>(org_x));
    const std::uint32_t chroma_width = blk_geom.bwidth_uv;
    const std::uint32_t chroma_height = blk_geom.bheight_uv;
    cflLumaSubsampling420Lbd(&ctx->cfl_temp_luma_recon[rec_luma_offset], static_cast<std::int32_t>(cand_bf->recon.stride),
                             ctx->predBufQ3,
                             blk_geom.bwidth_uv == blk_geom.bwidth ? static_cast<std::int32_t>(blk_geom.bwidth_uv << 1)
                                                                   : static_cast<std::int32_t>(blk_geom.bwidth),
                             blk_geom.bheight_uv == blk_geom.bheight
                                 ? static_cast<std::int32_t>(blk_geom.bheight_uv << 1)
                                 : static_cast<std::int32_t>(blk_geom.bheight));
    const std::int32_t round_offset = static_cast<std::int32_t>((chroma_width * chroma_height) >> 1);
    subtractAverage(ctx->predBufQ3, static_cast<std::int32_t>(chroma_width),
                    static_cast<std::int32_t>(chroma_height), round_offset,
                    srcops::svtLog2f(static_cast<std::int32_t>(chroma_width)) +
                        srcops::svtLog2f(static_cast<std::int32_t>(chroma_height)));
}

void av1CostCalcCfl(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t component_mask,
                    std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                    std::uint64_t full_dist[2][2], std::uint64_t* coeff_bits, bool check_dc) {
    MdCand* cand = cand_bf->cand;
    std::uint64_t cb_full_distortion[2][2] = {};
    std::uint64_t cr_full_distortion[2][2] = {};
    const std::uint32_t chroma_width = ctx->geom.bwidth_uv;
    const std::uint32_t chroma_height = ctx->geom.bheight_uv;
    const std::uint16_t cb_qindex = ctx->qp_index;

    full_dist[0][0] = 0;
    full_dist[0][1] = 0;
    full_dist[1][0] = 0;
    full_dist[1][1] = 0;
    *coeff_bits = 0;

    // Cb arm.
    if (component_mask == kCflChromaCb || component_mask == kCflChroma || component_mask == kCflAll) {
        for (int d = 0; d < 2; ++d)
            for (int c = 0; c < 2; ++c) cb_full_distortion[d][c] = cr_full_distortion[d][c] = 0;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        const std::int32_t alpha_q3 =
            check_dc ? 0 : cflIdxToAlpha(cand->cfl_alpha_idx, cand->cfl_alpha_signs, 0 /* CFL_PRED_U */);
        assert(chroma_width * kCflBufLine + chroma_height <= kCflBufSquare);
        cflPredictLbd(ctx->predBufQ3, &cand_bf->pred.u_buf[blk_chroma_origin_index], cand_bf->pred.u_stride,
                      &ctx->scratchPrediction.u_buf[blk_chroma_origin_index], ctx->scratchPrediction.u_stride,
                      alpha_q3, 8, static_cast<std::int32_t>(chroma_width), static_cast<std::int32_t>(chroma_height));
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride, ctx->scratchPrediction.u_buf,
                       blk_chroma_origin_index, ctx->scratchPrediction.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), blk_chroma_origin_index,
                       cand_bf->residual.u_stride, false, chroma_width, chroma_height);
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, kCflChromaCb, cb_qindex,
                         cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits, false);
        full_dist[0][0] += cb_full_distortion[0][0];
        full_dist[0][1] += cb_full_distortion[0][1];
        full_dist[1][0] += cb_full_distortion[1][0];
        full_dist[1][1] += cb_full_distortion[1][1];
        *coeff_bits += cb_coeff_bits;
    }

    // Cr arm.
    if (component_mask == kCflChromaCr || component_mask == kCflChroma || component_mask == kCflAll) {
        for (int d = 0; d < 2; ++d)
            for (int c = 0; c < 2; ++c) cb_full_distortion[d][c] = cr_full_distortion[d][c] = 0;
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        const std::int32_t alpha_q3 =
            check_dc ? 0 : cflIdxToAlpha(cand->cfl_alpha_idx, cand->cfl_alpha_signs, 1 /* CFL_PRED_V */);
        assert(chroma_width * kCflBufLine + chroma_height <= kCflBufSquare);
        cflPredictLbd(ctx->predBufQ3, &cand_bf->pred.v_buf[blk_chroma_origin_index], cand_bf->pred.v_stride,
                      &ctx->scratchPrediction.v_buf[blk_chroma_origin_index], ctx->scratchPrediction.v_stride,
                      alpha_q3, 8, static_cast<std::int32_t>(chroma_width), static_cast<std::int32_t>(chroma_height));
        residualKernel(input_pic.v_buf, input_cb_origin_in_index, input_pic.v_stride, ctx->scratchPrediction.v_buf,
                       blk_chroma_origin_index, ctx->scratchPrediction.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), blk_chroma_origin_index,
                       cand_bf->residual.v_stride, false, chroma_width, chroma_height);
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, kCflChromaCr, cb_qindex,
                         cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits, false);
        full_dist[0][0] += cr_full_distortion[0][0];
        full_dist[0][1] += cr_full_distortion[0][1];
        full_dist[1][0] += cr_full_distortion[1][0];
        full_dist[1][1] += cr_full_distortion[1][1];
        *coeff_bits += cr_coeff_bits;
    }
}

std::uint64_t mdCflRdPickAlpha(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                               std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                               std::uint8_t* cfl_alpha_idx, std::uint8_t* cfl_alpha_signs) {
    MdCand* cand = cand_bf->cand;
    const l16_rdo::MdRateEstimationContext* me = ctx->mdRateEstCtx;
    std::uint64_t best_rd = kMaxModeCost;
    std::uint64_t full_dist[2][2];
    std::uint64_t coeff_bits;
    const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
    const std::int64_t mode_rd =
        RDCOST(full_lambda, static_cast<std::uint64_t>(me->intraUvModeFacBits[1 /* CFL_ALLOWED */][static_cast<int>(cand->mode)][l16_rdo::UV_CFL_PRED]), 0);
    std::uint64_t best_rd_uv[8 /* CFL_JOINT_SIGNS */][2 /* CFL_PRED_PLANES */];
    std::uint8_t best_c[8][2];

    for (std::uint8_t plane = 0; plane < 2; plane++) {
        coeff_bits = 0;
        full_dist[0][0] = 0;
        full_dist[1][0] = 0;
        for (std::uint8_t joint_sign = 0; joint_sign < 8; joint_sign++) {
            best_rd_uv[joint_sign][plane] = kMaxModeCost;
            best_c[joint_sign][plane] = 0;
        }
        // Collect RD stats for an alpha value of zero in this plane.
        const std::uint8_t joint_sign_neg = (plane == 0) ? (0 * 3 + 1 /* CFL_SIGN_NEG */ - 1)
                                                         : (1 /* CFL_SIGN_NEG */ * 3 + 0 - 1);
        cand->cfl_alpha_idx = 0;
        cand->cfl_alpha_signs = joint_sign_neg;
        av1CostCalcCfl(ctx, cand_bf, input_pic, (plane == 0) ? kCflChromaCb : kCflChromaCr, input_cb_origin_in_index,
                       blk_chroma_origin_index, full_dist, &coeff_bits, false);
        if (coeff_bits != std::numeric_limits<std::uint64_t>::max()) {
            const std::int32_t alpha_rate_neg = me->cflAlphaFacBits[joint_sign_neg][plane][0];
            best_rd_uv[joint_sign_neg][plane] =
                RDCOST(full_lambda, coeff_bits + static_cast<std::uint64_t>(alpha_rate_neg), full_dist[0][0]);
            const std::uint8_t joint_sign_pos = (plane == 0) ? (0 * 3 + 2 /* CFL_SIGN_POS */ - 1)
                                                             : (2 /* CFL_SIGN_POS */ * 3 + 0 - 1);
            const std::int32_t alpha_rate_pos = me->cflAlphaFacBits[joint_sign_pos][plane][0];
            best_rd_uv[joint_sign_pos][plane] =
                RDCOST(full_lambda, coeff_bits + static_cast<std::uint64_t>(alpha_rate_pos), full_dist[0][0]);
        }
    }

    std::uint8_t best_joint_sign = 0;
    bool best_joint_sign_found = false;

    for (std::uint8_t plane = 0; plane < 2; plane++) {
        for (std::uint8_t pn_sign = 1 /* CFL_SIGN_NEG */; pn_sign < 3 /* CFL_SIGNS */; pn_sign++) {
            std::uint8_t progress = 0;
            for (std::uint8_t c = 0; c < kCflAlphabetSize; c++) {
                std::uint8_t flag = 0;
                if (c > ctx->cflItrTh && progress < c) {
                    break;
                }
                coeff_bits = 0;
                full_dist[0][0] = 0;
                full_dist[1][0] = 0;
                for (std::uint8_t i = 0; i < 3 /* CFL_SIGNS */; i++) {
                    const std::uint8_t joint_sign =
                        (plane == 0) ? (pn_sign * 3 + i - 1) : (i * 3 + pn_sign - 1);
                    if (i == 0) {
                        cand->cfl_alpha_idx = static_cast<std::uint8_t>((c << kCflAlphabetSizeLog2) + c);
                        cand->cfl_alpha_signs = joint_sign;
                        av1CostCalcCfl(ctx, cand_bf, input_pic, (plane == 0) ? kCflChromaCb : kCflChromaCr,
                                       input_cb_origin_in_index, blk_chroma_origin_index, full_dist, &coeff_bits,
                                       false);
                        if (coeff_bits == std::numeric_limits<std::uint64_t>::max()) {
                            break;
                        }
                    }
                    const std::int32_t alpha_rate = me->cflAlphaFacBits[joint_sign][plane][c];
                    std::uint64_t this_rd = RDCOST(full_lambda, coeff_bits + static_cast<std::uint64_t>(alpha_rate),
                                                   full_dist[0][0]);
                    if (this_rd >= best_rd_uv[joint_sign][plane]) {
                        continue;
                    }
                    best_rd_uv[joint_sign][plane] = this_rd;
                    best_c[joint_sign][plane] = c;
                    flag = ctx->cflItrTh;
                    if (best_rd_uv[joint_sign][1 - plane] == kMaxModeCost) {
                        continue;
                    }
                    this_rd += static_cast<std::uint64_t>(mode_rd) + best_rd_uv[joint_sign][1 - plane];
                    if (this_rd >= best_rd) {
                        continue;
                    }
                    best_rd = this_rd;
                    best_joint_sign = joint_sign;
                    best_joint_sign_found = true;
                }
                progress += flag;
            }
        }
    }

    if (best_rd != kMaxModeCost) {
        std::uint8_t ind = 0;
        if (best_joint_sign_found) {
            const std::uint8_t u = best_c[best_joint_sign][0];
            const std::uint8_t v = best_c[best_joint_sign][1];
            ind = static_cast<std::uint8_t>((u << kCflAlphabetSizeLog2) + v);
        }
        *cfl_alpha_idx = ind;
        *cfl_alpha_signs = best_joint_sign;
    }
    return best_rd;
}

// cfl_prediction (product_coding_loop.c:3678-3848). The AC-component +
// alpha-search + cost kernels are the landed P3-8a functions; the hbd twins
// fold off (SVT_EFFECTIVE_HBD_MD == 0 under the pinned build).
void cflPrediction(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                   std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index) {
    MdCand* cand = cand_bf->cand;
    std::uint64_t non_cfl_cost = kMaxModeCost;
    const std::uint8_t non_cfl_uv_mode = (cand->uv_mode == 13 /* UV_CFL_PRED */) ? 0 /* UV_DC_PRED */
                                                                                : cand->uv_mode;
    const std::int8_t non_cfl_angle_delta = cand->angle_delta_uv;
    const std::uint8_t non_cfl_tx_type = cand->transform_type_uv;
    if (!ctx->indUvAvail) {
        const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
        cand->cfl_alpha_idx = 0;
        cand->cfl_alpha_signs = 0;
        const std::uint64_t fast_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, false);
        // Cb residual.
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                       cand_bf->pred.u_buf, blk_chroma_origin_index, cand_bf->pred.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), blk_chroma_origin_index,
                       cand_bf->residual.u_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        // Cr residual.
        residualKernel(input_pic.v_buf, input_cb_origin_in_index, input_pic.v_stride,
                       cand_bf->pred.v_buf, blk_chroma_origin_index, cand_bf->pred.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), blk_chroma_origin_index,
                       cand_bf->residual.v_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        std::uint64_t cb_full_distortion[2][2] = {};
        std::uint64_t cr_full_distortion[2][2] = {};
        std::uint64_t cb_coeff_bits = 0;
        std::uint64_t cr_coeff_bits = 0;
        const std::uint16_t cb_qindex = ctx->qp_index;
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, kCflChroma, cb_qindex,
                         cb_full_distortion, cr_full_distortion, &cb_coeff_bits, &cr_coeff_bits, false);
        non_cfl_cost = RDCOST(full_lambda, cb_coeff_bits + cr_coeff_bits + fast_rate,
                              cb_full_distortion[0][0] + cr_full_distortion[0][0]);
    }

    // Set CFL settings.
    cand->uv_mode = 13 /* UV_CFL_PRED */;
    cand->angle_delta_uv = 0;
    cand->transform_type_uv = 0 /* DCT_DCT */;

    // Need DC prediction for CFL.
    if (non_cfl_uv_mode != 0 /* UV_DC_PRED */) {
        ctx->uv_intra_comp_only = true;
        assert(ctx->mds_do_chroma);
        ctx->predTable[l16_rdo::isInterMode(static_cast<std::int32_t>(cand->mode)) ? 1 : 0](*ctx, *cand_bf);
    }

    // Compute AC component of CFL prediction.
    computeCflAcComponents(ctx, cand_bf);
    // Loop over alphas and find the best CFL params.
    std::uint8_t cfl_alpha_idx = 0, cfl_alpha_signs = 0;
    const std::uint64_t cfl_rd = mdCflRdPickAlpha(ctx, cand_bf, input_pic, input_cb_origin_in_index,
                                                 blk_chroma_origin_index, &cfl_alpha_idx, &cfl_alpha_signs);

    // If independent chroma results are available, forward CFL to be compared.
    if (ctx->indUvAvail || (cfl_rd != kMaxModeCost && cfl_rd < non_cfl_cost)) {
        cand->uv_mode = 13 /* UV_CFL_PRED */;
        cand->cfl_alpha_idx = cfl_alpha_idx;
        cand->cfl_alpha_signs = cfl_alpha_signs;
    } else {
        cand->uv_mode = non_cfl_uv_mode;
        cand->angle_delta_uv = non_cfl_angle_delta;
        cand->transform_type_uv = non_cfl_tx_type;
        cand->cfl_alpha_idx = 0;
        cand->cfl_alpha_signs = 0;
    }

    if (cand->uv_mode == 13 /* UV_CFL_PRED */) {
        // Recalculate the prediction and the residual for the full TX path.
        const std::int32_t alpha_q3_cb = cflIdxToAlpha(cand->cfl_alpha_idx, cand->cfl_alpha_signs, 0 /* CFL_PRED_U */);
        const std::int32_t alpha_q3_cr = cflIdxToAlpha(cand->cfl_alpha_idx, cand->cfl_alpha_signs, 1 /* CFL_PRED_V */);
        const std::uint32_t chroma_width = ctx->geom.bwidth_uv;
        const std::uint32_t chroma_height = ctx->geom.bheight_uv;
        assert(chroma_height * kCflBufLine + chroma_width <= kCflBufSquare);
        if (!ctx->hbd_md) {
            cflPredictLbd(ctx->predBufQ3, &cand_bf->pred.u_buf[blk_chroma_origin_index], cand_bf->pred.u_stride,
                          &cand_bf->pred.u_buf[blk_chroma_origin_index], cand_bf->pred.u_stride,
                          alpha_q3_cb, 8, static_cast<std::int32_t>(chroma_width), static_cast<std::int32_t>(chroma_height));
            cflPredictLbd(ctx->predBufQ3, &cand_bf->pred.v_buf[blk_chroma_origin_index], cand_bf->pred.v_stride,
                          &cand_bf->pred.v_buf[blk_chroma_origin_index], cand_bf->pred.v_stride,
                          alpha_q3_cr, 8, static_cast<std::int32_t>(chroma_width), static_cast<std::int32_t>(chroma_height));
        }
        // Hbd twins fold off (SVT_EFFECTIVE_HBD_MD == 0 under the pinned build) - named deviation.
    } else {
        // CFL computed DC pred, so if not using DC, need to redo the prediction.
        if (non_cfl_uv_mode != 0 /* UV_DC_PRED */) {
            ctx->uv_intra_comp_only = true;
            assert(ctx->mds_do_chroma);
            ctx->predTable[l16_rdo::isInterMode(static_cast<std::int32_t>(cand->mode)) ? 1 : 0](*ctx, *cand_bf);
        }
    }
}

// check_best_indepedant_cfl (product_coding_loop.c:3850-3960): compare CFL cost
// vs the best non-CFL independent chroma mode and select the best. Called only
// under ind_uv_avail (the caller gates it). The AC-component + alpha-search +
// cost kernels are the landed P3-8a functions; the hbd twins fold off
// (SVT_EFFECTIVE_HBD_MD == 0 under the pinned build).
void checkBestIndependentCfl(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                             std::uint32_t input_cb_origin_in_index, std::uint32_t blk_chroma_origin_index,
                             std::uint8_t cb_qindex,
                             std::uint64_t cb_full_distortion[2][2], std::uint64_t cr_full_distortion[2][2],
                             std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits) {
    MdCand* cand = cand_bf->cand;
    const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];
    assert(cand->filter_intra_mode == 5 /* FILTER_INTRA_MODES */ ||
           cand->mode == l16_rdo::DC_PRED);
    const std::uint64_t chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, true);
    const int coeff_rate = static_cast<int>(*cb_coeff_bits + *cr_coeff_bits);
    const int distortion = static_cast<int>(cb_full_distortion[0][0] + cr_full_distortion[0][0]);
    const int rate = static_cast<int>(coeff_rate + chroma_rate);
    const std::uint64_t cfl_uv_cost = RDCOST(full_lambda, rate, distortion);
    // The independent chroma cost assumes luma palette is off; if luma palette is
    // on, the rate may differ, so the rate is updated.
    std::int64_t ind_palette_cost_diff = 0;
    if (ctx->indUvAvail && ctx->bestUvMode[cand->mode] == 0 /* UV_DC_PRED */ &&
        entropy::allowPalette(ctx->allowScreenContentTools, ctx->geom.bsize) &&
        l16_rdo::isChromaReference(ctx->blk_org_y >> 2, ctx->blk_org_x >> 2,
                                   static_cast<l16_rdo::BlockSize>(ctx->geom.bsize), 1, 1)) {
        const int use_palette_y = cand->palette_colors != nullptr && cand->palette_size[0] > 0;
        if (use_palette_y) {
            const int use_palette_uv = cand->palette_colors != nullptr && cand->palette_size[1] > 0;
            ind_palette_cost_diff =
                static_cast<std::int64_t>(RDCOST(full_lambda,
                                                ctx->mdRateEstCtx->paletteUvModeFacBits[use_palette_y][use_palette_uv],
                                                0)) -
                static_cast<std::int64_t>(RDCOST(full_lambda,
                                                ctx->mdRateEstCtx->paletteUvModeFacBits[0][use_palette_uv],
                                                0));
        }
    }
    // cfl vs. best independent.
    if (ctx->indUvAvail &&
        (static_cast<std::uint64_t>(ctx->bestUvCost[cand->mode] + ind_palette_cost_diff) < cfl_uv_cost)) {
        // Update the current candidate.
        cand->uv_mode = ctx->bestUvMode[cand->mode];
        cand->angle_delta_uv = static_cast<std::int8_t>(ctx->bestUvAngle[cand->mode]);
        // Re-calculate chroma rate because the rate depends on luma palette, which
        // was not known when the fast chroma rate was computed.
        cand_bf->fast_chroma_rate = ctx->intraUvFastRateFn(*ctx, *cand_bf, true);
        const entropy::TxSize tx_size_uv = pipeline::av1GetMaxUvTxsize(ctx->geom.bsize, 1, 1);
        cand->transform_type_uv = static_cast<std::uint8_t>(
            l16_rdo::getIntraUvTxType(ctx->bestUvMode[cand->mode], static_cast<int>(tx_size_uv), ctx->reducedTxSet));
        ctx->uv_intra_comp_only = true;
        std::memset(cand_bf->eob_u, 0, sizeof(cand_bf->eob_u));
        std::memset(cand_bf->eob_v, 0, sizeof(cand_bf->eob_v));
        cand_bf->u_has_coeff = 0;
        cand_bf->v_has_coeff = 0;
        for (int d = 0; d < 2; ++d)
            for (int c = 0; c < 2; ++c) {
                cb_full_distortion[d][c] = 0;
                cr_full_distortion[d][c] = 0;
            }
        *cb_coeff_bits = 0;
        *cr_coeff_bits = 0;
        assert(ctx->mds_do_chroma);
        ctx->predTable[l16_rdo::isInterMode(static_cast<std::int32_t>(cand->mode)) ? 1 : 0](*ctx, *cand_bf);
        // Cb residual.
        residualKernel(input_pic.u_buf, input_cb_origin_in_index, input_pic.u_stride,
                       cand_bf->pred.u_buf, blk_chroma_origin_index, cand_bf->pred.u_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.u_buf), blk_chroma_origin_index,
                       cand_bf->residual.u_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        // Cr residual.
        residualKernel(input_pic.v_buf, input_cb_origin_in_index, input_pic.v_stride,
                       cand_bf->pred.v_buf, blk_chroma_origin_index, cand_bf->pred.v_stride,
                       reinterpret_cast<std::int16_t*>(cand_bf->residual.v_buf), blk_chroma_origin_index,
                       cand_bf->residual.v_stride, false, ctx->geom.bwidth_uv, ctx->geom.bheight_uv);
        svtAomFullLoopUv(ctx, cand_bf, input_pic, input_cb_origin_in_index, kCflChroma, cb_qindex,
                         cb_full_distortion, cr_full_distortion, cb_coeff_bits, cr_coeff_bits, true);
    } else {
        cand_bf->fast_chroma_rate = chroma_rate;
    }
}

}  // namespace mdc
}  // namespace pipeline
