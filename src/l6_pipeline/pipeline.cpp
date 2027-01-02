#include "pipeline.h"
#include "gm_warp_window.h"

#include <analysis.h>
#include <cassert>
#include <cstring>
#include <memory>
#include <string>
#include <temporal_filter.h>
#include <transform_hbd.h>

#include "coding_loop_helpers.h"
#include "md_cfl.h"
#include "gpu_intra64.h"
#include "inter_rate_bridge.h"
#include "inter_emission.h"
#include "rc_arith.h"

namespace pipeline {

namespace {

void predictResidualTxfm(const pixels::Plane& plane, int px, int py, const std::uint8_t* aboveRef, int nTopPx,
                         int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                         std::uint8_t aboveLeft, intra::PredictionMode mode, int angleDelta,
                         transforms::TxType txType, std::int32_t coeffs[16], std::uint8_t pred[16]) {
    intra::buildIntraPredictors(pred, 4, mode, angleDelta, 4, 4, aboveLeft, aboveRef, nTopPx, nTopRightPx,
                                leftRef, nLeftPx, nBottomLeftPx);

    std::int16_t residual[16] = {0};
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            residual[y * 4 + x] = static_cast<std::int16_t>(plane.at(px + x, py + y) - pred[y * 4 + x]);
        }
    }

    transforms::fwdTxfm2d4x4(residual, coeffs, 4, txType);
}

}  // namespace

std::string subtractCuSource() {
    return R"CUDA(
extern "C" __global__ void subtract_4x4_plane(const unsigned char* src, const int* srcStride, const int* px,
                                              const int* py, const unsigned char* pred, short* residual) {
    const int idx = threadIdx.x;
    const int r = idx >> 2;
    const int c = idx & 3;
    residual[idx] = (short)(src[(*py + r) * (*srcStride) + (*px + c)] - pred[idx]);
}

extern "C" __global__ void subtract_8x8_plane(const unsigned char* src, const int* srcStride, const int* px,
                                              const int* py, const unsigned char* pred, short* residual) {
    const int idx = threadIdx.x;
    const int r = idx >> 3;
    const int c = idx & 7;
    residual[idx] = (short)(src[(*py + r) * (*srcStride) + (*px + c)] - pred[idx]);
}

extern "C" __global__ void subtract_16x16_plane(const unsigned char* src, const int* srcStride, const int* px,
                                                const int* py, const unsigned char* pred, short* residual) {
    const int idx = threadIdx.x;
    const int r = idx >> 4;
    const int c = idx & 15;
    residual[idx] = (short)(src[(*py + r) * (*srcStride) + (*px + c)] - pred[idx]);
}

extern "C" __global__ void subtract_32x32_plane(const unsigned char* src, const int* srcStride, const int* px,
                                                const int* py, const unsigned char* pred, short* residual) {
    const int idx = threadIdx.x;
    const int r = idx >> 5;
    const int c = idx & 31;
    residual[idx] = (short)(src[(*py + r) * (*srcStride) + (*px + c)] - pred[idx]);
}

// L9: 4096 pixels > 1024-thread max -> 4 pixels per thread (p = idx + 1024k)
extern "C" __global__ void subtract_64x64_plane(const unsigned char* src, const int* srcStride, const int* px,
                                                const int* py, const unsigned char* pred, short* residual) {
    const int idx = threadIdx.x;
    for (int k = 0; k < 4; ++k) {
        const int p = idx + 1024 * k;
        const int r = p >> 6;
        const int c = p & 63;
        residual[p] = (short)(src[(*py + r) * (*srcStride) + (*px + c)] - pred[p]);
    }
}
)CUDA";
}

void encodeBlock4x4(const pixels::Plane& plane, int px, int py, const std::uint8_t* aboveRef, int nTopPx,
                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                    std::uint8_t aboveLeft, intra::PredictionMode mode, int angleDelta,
                    transforms::TxType txType, std::int32_t coeffs[16]) {
    std::uint8_t pred[16] = {0};
    predictResidualTxfm(plane, px, py, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx, nBottomLeftPx,
                        aboveLeft, mode, angleDelta, txType, coeffs, pred);
}

void encodeRecon4x4(const pixels::Plane& plane, int px, int py, const std::uint8_t* aboveRef, int nTopPx,
                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                    std::uint8_t aboveLeft, intra::PredictionMode mode, int angleDelta,
                    transforms::TxType txType, std::int32_t coeffs[16], std::uint8_t recon[16],
                    const intra::NeighborContext& neighbors, bool disableEdgeFilter) {
    std::uint8_t pred[16] = {0};
    intra::buildIntraPredictors(pred, 4, mode, angleDelta, 4, 4, aboveLeft, aboveRef, nTopPx, nTopRightPx,
                                leftRef, nLeftPx, nBottomLeftPx, neighbors, -1, disableEdgeFilter);

    std::int16_t residual[16] = {0};
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            residual[y * 4 + x] = static_cast<std::int16_t>(plane.at(px + x, py + y) - pred[y * 4 + x]);
        }
    }

    transforms::fwdTxfm2d4x4(residual, coeffs, 4, txType);
    for (int i = 0; i < 16; ++i) {
        recon[i] = pred[i];
    }
    transforms::invTxfm2dAdd4x4(coeffs, recon, 4, txType);
}

void encodeFrameRecon4x4(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         intra::PredictionMode mode, int angleDelta) {
    const int gridW = src.width() / 4;
    const int gridH = src.height() / 4;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4;
            const int py = by * 4;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 4 : 0;
            const int nLeftPx = hasLeft ? 4 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 4 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[8] = {0};  // 2*B: above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[4] = {0};
            if (hasTop) {
                for (int i = 0; i < 4 + nTopRightPx; ++i) {
                    above[i] = recon.at(px + i, py - 1);
                }
            }
            if (hasLeft) {
                for (int i = 0; i < 4; ++i) {
                    left[i] = recon.at(px - 1, py + i);
                }
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[16] = {0};
            intra::buildIntraPredictors(pred, 4, mode, angleDelta, 4, 4, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[16] = {0};
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    residual[y * 4 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 4 + x]);
                }
            }
            std::int32_t cb[16] = {0};
            transforms::fwdTxfm2d4x4(residual, cb, 4, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int i = 0; i < 16; ++i) {
                coeffs[(by * gridW + bx) * 16 + i] = cb[i];
            }

            std::uint8_t tmp[16] = {0};
            for (int i = 0; i < 16; ++i) {
                tmp[i] = pred[i];
            }
            transforms::invTxfm2dAdd4x4(cb, tmp, 4, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    recon.at(px + x, py + y) = tmp[y * 4 + x];
                }
            }
        }
    }
}

std::int64_t frameMse8(const pixels::Plane& a, const pixels::Plane& b) {
    std::int64_t sse = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const std::int64_t d = static_cast<std::int64_t>(a.at(x, y)) - static_cast<std::int64_t>(b.at(x, y));
            sse += d * d;
        }
    }
    return sse;
}

// D2 policy (ours): all 13 PredictionModes, SAD-scored, lowest wins,
// tie-break = lowest mode index. Primitives are 1:1 SVT.
//
// RE5 (the RD-lite wiring rung): the ranking is now RD-lite, composed from
// the landed 1:1 cost surfaces, in the reference's own fast-path shape:
//   rd = RDCOST(lambda, intraFastRate, variance << 4)
// - DISTORTION: the variance kernel, NOT psyDistortion. Cited:
//   product_coding_loop.c:1008-:1016 - cand_bf->luma_fast_dist =
//   fn_ptr->vf(...); luma_fast_dist <<= 4. The psy family only enters the
//   reference's fast path when ac_bias is enabled (psy_adjust_rate_light /
//   psy_full_dist at product_coding_loop.c:4386/:4778-:4810) and our
//   ac_bias config is 0. The kernel consumed is l9's varianceCore
//   (C_DEFAULT/variance.c:141-158, the VAR(W,H) core) + the :189
//   mean-correction (variance = sse - (sum*sum)/(w*h)), via the court-
//   ordered av1_pipeline -> av1_analysis link.
// - RATE: the landed l16 intraFastCost (rd_cost.c:526-:640) with the walls
//   threaded from the frame configuration: isISlice=true, skipModeCtx=0
//   (our named skip=0 emission convention), FI/palette/intrabc off (the
//   pinned CONFIG), the kf ctx pair from the DECIDED neighbor modes via
//   l7 getKfYModeCtx, the CHOSEN angle delta (RE6: the 7-delta enumeration
//   at 8x8+ directional candidates, 0 elsewhere - see rdliteDecide), hasUv
//   FALSE for the luma ranking (the chroma D2 stays SAD this rung - the
//   ratified rung boundary).
// - LAMBDA: rdliteLambda, now the reference-equivalent 8-bit KEY_FRAME
//   compute_rd_mult / update_lambda value from l15_rc::computeRdMult.
// - TIE-BREAK: strict < on rd - the reference's candidate preference rule
//   (product_coding_loop.c:1458: if (*cand_bf->fast_cost <
//   ctx->mds0_best_cost)), first candidate in the enumeration order wins
//   ties, which is our lowest-mode-index order.
// The SAD stays computed as bookkeeping (the ModeDecision::sad field).
namespace {

// RE5: a valid uniform n-symbol cdf row (the named-deviation fill for the
// seven syntax families the minimal l7 slice does not carry - see the
// initRdliteFrameCtx comment).
void fillUniformCdfRow(l16_rdo::AomCdfProb* row, int n) {
    // An n-symbol CDF has its terminal row[n-1] = AOM_ICDF(CDF_PROB_TOP) = 0
    // and the count/adaptation slot at row[n] (CDF_SIZE(n) = n + 1,
    // cabac_context_model.h:38, update_cdf reads cdf[nsymbs]).
    // getSyntaxRateFromCdf stops at row[n-1] after using invMap[n-1].
    // The old loop filled n non-terminal values (row[n-1] = TOP) and put
    // the terminal at row[n], so the ALL16 rate walk read av1ExtTxInv[16]
    // past its 16-entry row (ASan global-buffer-overflow, 2026-12-25).
    for (int i = 0; i < n - 1; ++i) {
        row[i] = (l16_rdo::AomCdfProb)(CDF_PROB_TOP - (CDF_PROB_TOP * (i + 1)) / n);
    }
    row[n - 1] = (l16_rdo::AomCdfProb)AOM_ICDF(CDF_PROB_TOP);
    row[n] = 0;  // count/adaptation slot
}

int rdliteBsizeEnum(int B) {
    return B == 4   ? entropy::BLOCK_4X4
           : B == 8 ? entropy::BLOCK_8X8
           : B == 16 ? entropy::BLOCK_16X16
           : B == 32 ? entropy::BLOCK_32X32
                     : entropy::BLOCK_64X64;
}

// RE7: the per-candidate luma tx-type derivation the emission composes and
// signals at. The rule is the DECODER's (the artifact contract):
//   q0: DCT_DCT implicit (dav1d recon_tmpl.c:363-365 - the luma branch
//   `!qidx -> DCT_DCT`; aom decodemv.c av1_read_tx_type:638-640);
//   q > 0: lumaIntraTxType (l16 rate_est.cpp - intra_mode_to_tx_type
//   mode_decision.c:2975-2979 + the ext-tx-used fold) at the block's whole-
//   TU tx size with the frame's reduced_tx_set = 1 (the ratified config).
// The derived set is {DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST} (the 13-row
// g_intra_mode_to_tx_type table, mode_decision.c:2959-2973); the 32x32/64x64
// shapes fold to DCT_DCT in the helper (the DCTONLY set row) and the TX2
// type_ls INVALID folds agree (inv_transforms.h:191-196).
// NAMED NON-REPRODUCTION: the brief predicted the fast cost consumes the
// derived type for the rate side; the reference's svt_aom_intra_fast_cost
// (rd_cost.c:526-640) carries NO tx-type symbol cost and neither does the
// landed twin - the ranking is unchanged this rung; the type only feeds the
// emission.
transforms::TxType rdliteTxType(const RdliteFrameCtx& rctx, int B, intra::PredictionMode m) {
    if (rctx.qindex <= 0) return transforms::TxType::DCT_DCT;
    const int ts = B == 4   ? (int)entropy::TX_4X4
                   : B == 8 ? (int)entropy::TX_8X8
                   : B == 16 ? (int)entropy::TX_16X16
                   : B == 32 ? (int)entropy::TX_32X32
                             : (int)entropy::TX_64X64;
    return static_cast<transforms::TxType>(l16_rdo::lumaIntraTxType((int)m, ts, 1));
}

// RE7: the FIXED-mode derivation for the recon walks (the same rule as
// rdliteTxType with the walk's own qindex param threaded): q0 -> DCT_DCT
// (the decoder's rule), else lumaIntraTxType at the walk's whole-TU size.
transforms::TxType reconQTxType(intra::PredictionMode mode, std::int32_t qindex, int ts) {
    if (qindex <= 0) return transforms::TxType::DCT_DCT;
    return static_cast<transforms::TxType>(l16_rdo::lumaIntraTxType((int)mode, ts, 1));
}

// RE6: the reference's angle_delta_count walk (mode_decision.c:3250-:3253):
// av1_is_directional_mode(intra_mode) && angular_pred_level <= 2 &&
// use_angle_delta ? 7 : 1. OUR RUNG'S angular-pred-level policy: 1 (the full
// {-3..+3} set; the reference's level-2/3 delta skips at :3259-:3261 never
// fire at level 1 - named, ours). The bsize gate is av1_use_angle_delta
// (intra_prediction.h:214-216) = bsize >= BLOCK_8X8: at 4x4 NO delta variants
// (deltaCount = 1, delta = 0). Per-delta cost: the SAME composition -
// buildIntraPredictors at the delta -> varianceCore -> <<4 -> intraFastCost
// with cand.angleDelta[0] = the delta (rate_est.cpp:1629-:1632 consumes it
// through angleDeltaFacBits).
ModeDecision rdliteDecide(const RdliteFrameCtx& rctx, int B, const std::uint8_t* src,
                          const std::uint8_t* aboveRef, int nTopPx, int nTopRightPx,
                          const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                          std::uint8_t aboveLeft, const intra::NeighborContext& neighbors) {
    ModeDecision best{intra::DC_PRED, 0, 0, 0};
    bool haveBest = false;
    const int bsize = rdliteBsizeEnum(B);
    const bool useAngleDelta = B >= 8;  // av1_use_angle_delta (intra_prediction.h:214-216)
    for (int m = intra::DC_PRED; m <= intra::PAETH_PRED; ++m) {
        const bool directional = m >= intra::V_PRED && m <= intra::D67_PRED;
        const int deltaCount = (directional && useAngleDelta) ? 7 : 1;
        for (int deltaCtr = 0; deltaCtr < deltaCount; ++deltaCtr) {
            const int delta =
                deltaCount == 1 ? 0 : deltaCtr - MAX_ANGLE_DELTA;  // the :3256-:3258 walk
            std::uint8_t pred[64 * 64];
            intra::buildIntraPredictors(pred, B, m, delta, B, B, aboveLeft, aboveRef, nTopPx,
                                        nTopRightPx, leftRef, nLeftPx, nBottomLeftPx, neighbors);
            std::uint32_t sad = 0;
            switch (B) {
            case 4: sad = motion::sad4x4(src, 4, pred, 4); break;
            case 8: sad = motion::sad8x8(src, 8, pred, 8); break;
            case 16: sad = motion::sad16x16(src, 16, pred, 16); break;
            case 32: sad = motion::sad32x32(src, 32, pred, 32); break;
            default: sad = motion::sad64x64(src, 64, pred, 64); break;
            }

            std::uint32_t sse = 0;
            int sum = 0;
            analysis::varianceCore(src, B, pred, B, B, B, &sse, &sum);
            const std::uint64_t variance = sse - (std::uint32_t)(((std::int64_t)sum * sum) / (B * B));
            const std::uint64_t lumaFastDist = variance << 4;

            l16_rdo::IntraFastCandidate cand{};
            cand.mode = m;
            cand.uvMode = intra::DC_PRED;
            cand.angleDelta[0] = delta;
            cand.angleDelta[1] = 0;
            cand.filterIntraMode = l6_rdlite::kFilterIntraModes;
            cand.paletteSize[0] = -1;
            cand.paletteSize[1] = -1;

            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(nLeftPx > 0 ? 1 : 0, (int)neighbors.leftMode,
                                   nTopPx > 0 ? 1 : 0, (int)neighbors.aboveMode, &topCtx, &leftCtx);

            std::uint32_t lumaRate = 0, chromaRate = 0;
            l16_rdo::IntraFastCostArgs args{};
            args.me = &rctx.me;
            args.cand = &cand;
            args.bsize = bsize;
            args.bwidth = B;
            args.bheight = B;
            args.lambda = rctx.lambda;
            args.lumaDistortion = lumaFastDist;
            args.fastLumaRate = &lumaRate;
            args.fastChromaRate = &chromaRate;
            args.skipModeCtx = 0;
            args.intraLumaTopCtx = topCtx;
            args.intraLumaLeftCtx = leftCtx;
            args.isInterCtx = 0;
            args.hasUv = false;
            args.paletteModeCtx = 0;
            args.isISlice = true;
            args.skipModeFlag = false;
            args.filterIntraLevel = 0;
            args.allowScreenContentTools = 0;
            args.frameAllowIntrabc = false;
            args.enablePalette = 0;
            args.dvJointCost = nullptr;
            args.dvCostRow[0] = nullptr;
            args.dvCostRow[1] = nullptr;
            args.blkOrgX = 0;
            args.blkOrgY = 0;
            const std::int64_t rd = l16_rdo::intraFastCost(args);

            if (!haveBest || rd < (std::int64_t)best.rd) {
                best = ModeDecision{static_cast<intra::PredictionMode>(m), sad,
                                    static_cast<std::uint64_t>(rd), delta,
                                    rdliteTxType(rctx, B, static_cast<intra::PredictionMode>(m))};
                haveBest = true;
            }
        }
    }
    return best;
}

}  // namespace

void initRdliteFrameCtx(RdliteFrameCtx* ctx, std::int32_t qindex) {
    *ctx = RdliteFrameCtx{};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, qindex);

    // The token families (estimateCoefficientsRate, the S7 span): every
    // family the l7 EcFrameContext carries.
    l16_rdo::FcTokenCdfs token;
    std::memcpy(token.eobFlagCdf16, fc.eob_flag_cdf16, sizeof(token.eobFlagCdf16));
    std::memcpy(token.eobFlagCdf32, fc.eob_flag_cdf32, sizeof(token.eobFlagCdf32));
    std::memcpy(token.eobFlagCdf64, fc.eob_flag_cdf64, sizeof(token.eobFlagCdf64));
    std::memcpy(token.eobFlagCdf128, fc.eob_flag_cdf128, sizeof(token.eobFlagCdf128));
    std::memcpy(token.eobFlagCdf256, fc.eob_flag_cdf256, sizeof(token.eobFlagCdf256));
    std::memcpy(token.eobFlagCdf512, fc.eob_flag_cdf512, sizeof(token.eobFlagCdf512));
    std::memcpy(token.eobFlagCdf1024, fc.eob_flag_cdf1024, sizeof(token.eobFlagCdf1024));
    std::memcpy(token.txbSkipCdf, fc.txb_skip_cdf, sizeof(token.txbSkipCdf));
    std::memcpy(token.coeffBaseEobCdf, fc.coeff_base_eob_cdf, sizeof(token.coeffBaseEobCdf));
    std::memcpy(token.coeffBaseCdf, fc.coeff_base_cdf, sizeof(token.coeffBaseCdf));
    std::memcpy(token.eobExtraCdf, fc.eob_extra_cdf, sizeof(token.eobExtraCdf));
    std::memcpy(token.dcSignCdf, fc.dc_sign_cdf, sizeof(token.dcSignCdf));
    std::memcpy(token.coeffBrCdf, fc.coeff_br_cdf, sizeof(token.coeffBrCdf));
    l16_rdo::estimateCoefficientsRate(&ctx->me, &token);

    // The syntax families (estimateSyntaxRate, the S8 span, the is_i_slice
    // path at flags 0): the carried families bridged, the seven
    // non-carried families uniform (the named deviation above).
    l16_rdo::FcSyntaxCdfs syn;
    std::memcpy(syn.partition_cdf, fc.partition_cdf, sizeof(syn.partition_cdf));
    std::memcpy(syn.skip_cdfs, fc.skip_cdfs, sizeof(syn.skip_cdfs));
    std::memcpy(syn.kf_y_cdf, fc.kf_y_cdf, sizeof(syn.kf_y_cdf));
    std::memcpy(syn.uv_mode_cdf, fc.uv_mode_cdf, sizeof(syn.uv_mode_cdf));
    std::memcpy(syn.angle_delta_cdf, fc.angle_delta_cdf, sizeof(syn.angle_delta_cdf));
    std::memcpy(syn.intra_ext_tx_cdf, fc.intra_ext_tx_cdf, sizeof(syn.intra_ext_tx_cdf));
    for (int i = 0; i < SKIP_CONTEXTS; ++i) {
        fillUniformCdfRow(syn.skip_mode_cdfs[i], 2);
    }
    for (int i = 0; i < BlockSize_GROUPS; ++i) {
        fillUniformCdfRow(syn.y_mode_cdf[i], entropy::INTRA_MODES);
    }
    for (int i = 0; i < SWITCHABLE_FILTER_CONTEXTS; ++i) {
        fillUniformCdfRow(syn.switchable_interp_cdf[i], SWITCHABLE_FILTERS);
    }
    fillUniformCdfRow(syn.cfl_sign_cdf, CFL_JOINT_SIGNS);
    for (int i = 0; i < CFL_ALPHA_CONTEXTS; ++i) {
        fillUniformCdfRow(syn.cfl_alpha_cdf[i], CFL_ALPHABET_SIZE);
    }
    for (int i = 0; i < MAX_TX_CATS; ++i) {
        for (int j = 0; j < TX_SIZE_CONTEXTS; ++j) {
            fillUniformCdfRow(syn.tx_size_cdf[i][j], MAX_TX_DEPTH + 1);
        }
    }
    for (int i = 0; i < TXFM_PARTITION_CONTEXTS; ++i) {
        fillUniformCdfRow(syn.txfm_partition_cdf[i], 2);
    }
    for (int s = 0; s < EXT_TX_SETS_INTER; ++s) {
        for (int t = 0; t < EXT_TX_SIZES; ++t) {
            fillUniformCdfRow(syn.inter_ext_tx_cdf[s][t], TX_TYPES);
        }
    }
    for (int i = 0; i < INTRA_INTER_CONTEXTS; ++i) {
        fillUniformCdfRow(syn.intra_inter_cdf[i], 2);
    }
    // P2-6: is_i_slice = true - the intra-frame path; the intra/inter flag
    // family is filled by estimateIntraInterRate below (the reference's
    // !is_i_slice block does the same fill for inter frames).
    l16_rdo::estimateSyntaxRate(&ctx->me, true, 0, 0, 0, 0, &syn);
    l16_rdo::estimateIntraInterRate(&ctx->me, &syn);
    ctx->lambda = rdliteLambda(qindex);
    ctx->qindex = qindex;
}

std::uint32_t rdliteLambda(std::int32_t qindex) {
    // Reference-equivalent keyframe RD multiplier; see the declaration note.
    const int q = qindex < 0 ? 0 : (qindex > 255 ? 255 : qindex);
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = l15_rc::kKeyFrame;
    pcs.updateType = l15_rc::kSvtAv1KfUpdate;
    pcs.temporalLayerIndex = 0;
    pcs.hierarchicalLevels = 0;
    pcs.baseQIdx = q;
    pcs.deltaQPresent = false;
    pcs.r0DeltaQpMd = false;
    return l15_rc::computeRdMult(pcs, static_cast<std::uint8_t>(q),
                                  static_cast<std::uint8_t>(q), l15_rc::kEbEightBit,
                                  false, false);
}

// P3-7b: the HBD keyframe full lambda, av1_lambda_assign_md full_lambda_md[1]
// (md_process.c:730-765): compute_rd_mult at EB_TEN_BIT for the KEY_FRAME
// update type (the 10-bit rd_frame_type_factor row and qtx table), then *16
// for the HBD MD convention. Allintra ENC_MR has lambda_weight 0 (tune 0) and
// lambda_scale_factor[KF] 128; temporal_layer_index is 0 so the stats-based
// modulation does not scale it. This is the lambda tx_type_search selects for
// SVT_EFFECTIVE_HBD_MD.
static std::uint32_t keyframeHbdLambda(std::int32_t qindex) {
    const int q = qindex < 0 ? 0 : (qindex > 255 ? 255 : qindex);
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = l15_rc::kKeyFrame;
    pcs.updateType = l15_rc::kSvtAv1KfUpdate;
    pcs.temporalLayerIndex = 0;
    pcs.hierarchicalLevels = 0;
    pcs.baseQIdx = static_cast<std::uint8_t>(q);
    pcs.deltaQPresent = false;
    pcs.r0DeltaQpMd = false;
    return l15_rc::computeRdMult(pcs, static_cast<std::uint8_t>(q),
                                  static_cast<std::uint8_t>(q), l15_rc::kEbTenBit,
                                  false, false) *
           16u;
}

ModeDecision decideBlockMode4x4(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite) {
    return rdliteDecide(rdlite, 4, src, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                        nBottomLeftPx, aboveLeft, neighbors);
}

void encodeFrameAuto4x4(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                        std::uint8_t* modes) {
    const int gridW = src.width() / 4;
    const int gridH = src.height() / 4;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, 0);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4;
            const int py = by * 4;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 4 : 0;
            const int nLeftPx = hasLeft ? 4 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 4 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[8] = {0};  // 2*B: above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[4] = {0};
            if (hasTop) {
                for (int i = 0; i < 4 + nTopRightPx; ++i) {
                    above[i] = recon.at(px + i, py - 1);
                }
            }
            if (hasLeft) {
                for (int i = 0; i < 4; ++i) {
                    left[i] = recon.at(px - 1, py + i);
                }
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            // chosen neighbor modes feed filt_type (live at frame level);
            // unknown neighbors default to DC_PRED
            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[16] = {0};
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    srcBlk[y * 4 + x] = src.at(px + x, py + y);
                }
            }

            const ModeDecision d = decideBlockMode4x4(srcBlk, above, nTopPx, nTopRightPx, left,
                                                      nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::int32_t cb[16] = {0};
            std::uint8_t blkRecon[16] = {0};
            encodeRecon4x4(src, px, py, above, nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                           aboveLeft, d.mode, d.angleDelta, transforms::TxType::DCT_DCT, cb, blkRecon, nctx);
            for (int i = 0; i < 16; ++i) {
                coeffs[(by * gridW + bx) * 16 + i] = cb[i];
                recon.at(px + (i & 3), py + (i >> 2)) = blkRecon[i];
            }
        }
    }
}

// D2 policy generalized to 8x8: all 13 PredictionModes, sad8x8-scored
// (bit-exact with svt_nxm_sad_kernel_helper_c at 8x8), lowest wins,
// tie-break = lowest mode index. Primitives are 1:1 SVT.
ModeDecision decideBlockMode8x8(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite) {
    return rdliteDecide(rdlite, 8, src, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                        nBottomLeftPx, aboveLeft, neighbors);
}

void encodeFrameRecon8x8(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         intra::PredictionMode mode, int angleDelta) {
    const int gridW = src.width() / 8;
    const int gridH = src.height() / 8;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 8;
            const int py = by * 8;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 8 : 0;
            const int nLeftPx = hasLeft ? 8 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 8 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[16] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[16] = {0};
            if (hasTop) {
                for (int i = 0; i < 8 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 8; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[64] = {0};
            intra::buildIntraPredictors(pred, 8, mode, angleDelta, 8, 8, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    residual[y * 8 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 8 + x]);

            std::int32_t cb[64] = {0};
            transforms::fwdTxfm2d8x8(residual, cb, 8, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = cb[i];

            std::uint8_t tmp[64] = {0};
            for (int i = 0; i < 64; ++i) tmp[i] = pred[i];
            transforms::invTxfm2dAdd8x8(cb, tmp, 8, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) recon.at(px + x, py + y) = tmp[y * 8 + x];
        }
    }
}

void encodeFrameAuto8x8(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                        std::uint8_t* modes) {
    const int gridW = src.width() / 8;
    const int gridH = src.height() / 8;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, 0);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 8;
            const int py = by * 8;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 8 : 0;
            const int nLeftPx = hasLeft ? 8 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 8 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[16] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[16] = {0};
            if (hasTop) {
                for (int i = 0; i < 8 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 8; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) srcBlk[y * 8 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode8x8(srcBlk, above, nTopPx, nTopRightPx, left,
                                                      nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[64] = {0};
            intra::buildIntraPredictors(pred, 8, d.mode, d.angleDelta, 8, 8, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);

            std::int16_t residual[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    residual[y * 8 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 8 + x]);

            std::int32_t cb[64] = {0};
            transforms::fwdTxfm2d8x8(residual, cb, 8, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = cb[i];

            std::uint8_t reconBlk[64] = {0};
            for (int i = 0; i < 64; ++i) reconBlk[i] = pred[i];
            transforms::invTxfm2dAdd8x8(cb, reconBlk, 8, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) recon.at(px + x, py + y) = reconBlk[y * 8 + x];
        }
    }
}

// Q2: D3 loop with the FP quantizer wired at a fixed qindex
// (quantize_fp_helper_c at log_scale 0). qcoeff = coded coeffs; dqcoeff
// feeds the inverse, so recon carries real quantization loss.
// SCAN POLICY IS OURS: this run uses the fixed default scan (defaultScan4x4,
// the svt_aom_init_iscan up-right diagonal) for every block; SVT selects the
// scan per mode/tx type via get_scan_order (coefficients.h:40). Fixing the
// scan is a scope decision, attributed to no one else.
void encodeFrameAuto4x4Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         std::uint8_t* modes, std::int32_t qindex,
                         entropy::AomWriter* w, entropy::EcFrameContext* fc,
                         entropy::DcSignLevelCoeffNa* na) {
    const int gridW = src.width() / 4;
    const int gridH = src.height() / 4;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    // FS3: the bucket follows the frame's base_q_idx (spec init_coeff_cdfs).
    if (w && fc) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): see encodeFrameAuto16x16Q.
        w->pos = 0;
    }
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4;
            const int py = by * 4;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 4 : 0;
            const int nLeftPx = hasLeft ? 4 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 4 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[8] = {0};  // 2*B: above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[4] = {0};
            if (hasTop) {
                for (int i = 0; i < 4 + nTopRightPx; ++i) {
                    above[i] = recon.at(px + i, py - 1);
                }
            }
            if (hasLeft) {
                for (int i = 0; i < 4; ++i) {
                    left[i] = recon.at(px - 1, py + i);
                }
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[16] = {0};
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    srcBlk[y * 4 + x] = src.at(px + x, py + y);
                }
            }

            const ModeDecision d = decideBlockMode4x4(srcBlk, above, nTopPx, nTopRightPx, left,
                                                      nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            // predict -> residual -> fwd -> quantize fp -> inverse on dqcoeff
            std::uint8_t pred[16] = {0};
            intra::buildIntraPredictors(pred, 4, d.mode, d.angleDelta, 4, 4, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[16] = {0};
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    residual[y * 4 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 4 + x]);
                }
            }
            // RE7: the walk composes and signals at the winner's DERIVED type
            // (d.txType, the rdliteTxType rule) - the frame-level txType
            // parameter is retired for the deciding walks.
            const transforms::TxType dTx = d.txType;
            std::int32_t cb[16] = {0};
            transforms::fwdTxfm2d4x4(residual, cb, 4, dTx);
            std::int32_t qc[16] = {0};
            std::int32_t dq[16] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp4x4(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 16; ++i) {
                coeffs[(by * gridW + bx) * 16 + i] = qc[i];
            }

            // FS3: the token chain. A 4x4 frame emits NO partition symbol
            // (the 8x8-level walk in a 1x1-mi frame is forced-split; the 4x4
            // quadrant is coded directly) - the skip/kf/FI symbols only.
            if (w && fc && na) {
                entropy::writeSkip(w, fc, 0, 0);
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode),
                                       &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_4X4,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx,
                                         leftCtx, d.angleDelta);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_4X4, 0,
                                                static_cast<std::uint32_t>(d.mode))) {
                    // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052
                    // writes through frame_context->filter_intra_cdfs[bsize]):
                    // every conforming decoder adapts its cdf after each read,
                    // so a local default cdf diverges on the SECOND FI symbol
                    // of a frame (the d4/d32 decode-gate failure root cause).
                    // Default row: cabac_context_model.c:618 AOM_CDF2(4621)
                    // -> ICDF = 32768 - 4621 = 28147.
                    entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[entropy::BLOCK_4X4], 2);
                }
                entropy::writeBlockCoeffs(w, fc, na, qc, scan, entropy::TX_4X4,
                                          entropy::BLOCK_4X4, eob, by, bx, 1,
                                          static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx), qindex);
            }

            std::uint8_t blk[16] = {0};
            for (int i = 0; i < 16; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd4x4(dq, blk, 4, dTx);
            for (int i = 0; i < 16; ++i) {
                recon.at(px + (i & 3), py + (i >> 2)) = blk[i];
            }
        }
    }
    if (w) entropy::odEcStopEncode(w);
}

// QW2: 8x8 quantized compositions. Both wire quantizeFp8x8 (n_coeffs=64,
// log_scale 0) after fwdTxfm2d8x8; qcoeff = coded coeffs; dqcoeff feeds
// invTxfm2dAdd8x8 onto the raw predictor, so recon carries real
// quantization loss. SCAN POLICY IS OURS: fixed defaultScan8x8 for every
// block; SVT selects per mode/tx type via get_scan_order (coefficients.h:40).
void encodeFrameRecon8x8Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          intra::PredictionMode mode, int angleDelta, std::int32_t qindex) {
    const int gridW = src.width() / 8;
    const int gridH = src.height() / 8;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 8;
            const int py = by * 8;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 8 : 0;
            const int nLeftPx = hasLeft ? 8 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 8 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[16] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[16] = {0};
            if (hasTop) {
                for (int i = 0; i < 8 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 8; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[64] = {0};
            intra::buildIntraPredictors(pred, 8, mode, angleDelta, 8, 8, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    residual[y * 8 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 8 + x]);

            // RE7: the walk composes at the FIXED mode's DERIVED type, q-gated
            // (reconQTxType; the same rule as the deciding walks).
            const transforms::TxType dTx = reconQTxType(mode, qindex, (int)entropy::TX_8X8);
            std::int32_t cb[64] = {0};
            transforms::fwdTxfm2d8x8(residual, cb, 8, dTx);
            std::int32_t qc[64] = {0};
            std::int32_t dq[64] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp8x8(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = qc[i];

            std::uint8_t blk[64] = {0};
            for (int i = 0; i < 64; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd8x8(dq, blk, 8, dTx);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) recon.at(px + x, py + y) = blk[y * 8 + x];
        }
    }
}

void encodeFrameAuto8x8Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         std::uint8_t* modes, std::int32_t qindex,
                         entropy::AomWriter* w, entropy::EcFrameContext* fc,
                         entropy::DcSignLevelCoeffNa* na) {
    const int gridW = src.width() / 8;
    const int gridH = src.height() / 8;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    // FS3: the bucket follows the frame's base_q_idx (spec init_coeff_cdfs).
    if (w && fc) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): see encodeFrameAuto16x16Q.
        w->pos = 0;
    }
    // FS5: the running partition contexts (coding_loop.c:1700-1713) across
    // the grid - above indexed by mi column, left by (mi_row & 15). For the
    // uniform PARTITION_NONE grids these coincide with fresh INVALID cells
    // (the lookup bit at the leaf's own bsl is 0 for every square size:
    // lookupLeft[32X32]=24 bit2=0, [16X16]=28 bit1=0, [8X8]=30 bit0=0), but
    // the wiring is the aom-faithful contract and pins the mixed-tree
    // surface.
    std::uint8_t pAboveRun[64];
    std::uint8_t pLeftRun[16];
    memset(pAboveRun, INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 8;
            const int py = by * 8;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 8 : 0;
            const int nLeftPx = hasLeft ? 8 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 8 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[16] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[16] = {0};
            if (hasTop) {
                for (int i = 0; i < 8 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 8; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) srcBlk[y * 8 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode8x8(srcBlk, above, nTopPx, nTopRightPx, left,
                                                      nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[64] = {0};
            intra::buildIntraPredictors(pred, 8, d.mode, d.angleDelta, 8, 8, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    residual[y * 8 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 8 + x]);

            // RE7: the walk composes and signals at the winner's DERIVED type
            // (d.txType, the rdliteTxType rule).
            const transforms::TxType dTx = d.txType;
            std::int32_t cb[64] = {0};
            transforms::fwdTxfm2d8x8(residual, cb, 8, dTx);
            std::int32_t qc[64] = {0};
            std::int32_t dq[64] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp8x8(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = qc[i];

            // FS3: the per-block symbol walk. An 8x8 frame reads its
            // partition symbol from the 4-symbol BLOCK_8X8 row
            // (svt_aom_partition_cdf_length, entropy_coding.c:922-930);
            // every block of the grid codes one.
            if (w && fc && na) {
                entropy::writePartition(w, fc, entropy::BLOCK_8X8, 1, 1, pAboveRun[bx],
                                        pLeftRun[by & 15], entropy::PARTITION_NONE);
                entropy::updatePartitionContext(pAboveRun, pLeftRun, by, bx, entropy::BLOCK_8X8);
                entropy::writeSkip(w, fc, 0, 0);
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode),
                                       &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_8X8,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx,
                                         leftCtx, d.angleDelta);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                                static_cast<std::uint32_t>(d.mode))) {
                    // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052;
                    // see the 4x4 site note). Default:
                    // cabac_context_model.c:618 AOM_CDF2(7866)
                    // -> ICDF = 32768 - 7866 = 24902.
                    entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[entropy::BLOCK_8X8], 2);
                }
                entropy::writeBlockCoeffs(w, fc, na, qc, scan, entropy::TX_8X8,
                                          entropy::BLOCK_8X8, eob, by * 2, bx * 2, 1,
                                          static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx), qindex);
            }

            std::uint8_t blk[64] = {0};
            for (int i = 0; i < 64; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd8x8(dq, blk, 8, dTx);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) recon.at(px + x, py + y) = blk[y * 8 + x];
        }
    }
    if (w) entropy::odEcStopEncode(w);
}

// C7 policy (16x16): all 13 PredictionModes, sad16x16-scored
// (bit-exact with svt_nxm_sad_kernel_helper_c at 16x16), lowest wins,
// tie-break = lowest mode index. Primitives are 1:1 SVT.
ModeDecision decideBlockMode16x16(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite) {
    return rdliteDecide(rdlite, 16, src, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                        nBottomLeftPx, aboveLeft, neighbors);
}

// L5 policy (32x32): all 13 PredictionModes, sad32x32-scored
// (bit-exact with svt_nxm_sad_kernel_helper_c at 32x32), lowest wins,
// tie-break = lowest mode index. Primitives are 1:1 SVT.
ModeDecision decideBlockMode32x32(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite) {
    return rdliteDecide(rdlite, 32, src, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                        nBottomLeftPx, aboveLeft, neighbors);
}

// L9 policy (64x64): all 13 PredictionModes, sad64x64-scored
// (bit-exact with svt_nxm_sad_kernel_helper_c at 64x64), lowest wins,
// tie-break = lowest mode index. Primitives are 1:1 SVT.
ModeDecision decideBlockMode64x64(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite) {
    return rdliteDecide(rdlite, 64, src, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                        nBottomLeftPx, aboveLeft, neighbors);
}

// ---- C7: 16x16 frame compositions. M1 availability + REAL recon top-right
// gather (FR-series); 16x16 roundtrip is exact so recon == source.
void encodeFrameRecon16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictors(pred, 16, mode, angleDelta, 16, 16, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];

            std::uint8_t tmp[256] = {0};
            for (int i = 0; i < 256; ++i) tmp[i] = pred[i];
            transforms::invTxfm2dAdd16x16(cb, tmp, 16, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = tmp[y * 16 + x];
        }
    }
}

void encodeFrameAuto16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes, entropy::AomWriter* w,
                          entropy::EcFrameContext* fc) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, 0);
    // BSF1 symbol emission (D5): kf y mode + angle delta + FI flag=0 only.
    if (w && fc) {
        // TD5b: the lossless variant carries q0 (CodedLossless) - bucket 0.
        entropy::initDefaultEcFrameContext(fc, 0);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): SVT sets ec_writer.allow_update_cdf = !disable_cdf_update (ec_process.c:101). This 1 is only correct because the ratified structural config carries disable_cdf_update = 0 (resource_coordination_process.c:360). ANY future config with disable_cdf_update = 1 (should_disable_cdf_update, enc_mode_config.c:9559 - future work) must flip this emission with it, or the stream is unspecifiable: the writer adapts CDFs a conformant decoder (allow_update_cdf = 0) will not replay.
        w->pos = 0;
    }
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) srcBlk[y * 16 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode16x16(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            if (w && fc) {
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode), &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_16X16,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx, leftCtx, d.angleDelta);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                                static_cast<std::uint32_t>(d.mode))) {
                    // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052;
                    // see the 4x4 site note). Default:
                    // cabac_context_model.c:618 AOM_CDF2(12408)
                    // -> ICDF = 32768 - 12408 = 20360.
                    entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[entropy::BLOCK_16X16], 2);
                }
            }

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictors(pred, 16, d.mode, d.angleDelta, 16, 16, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);

            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];

            std::uint8_t reconBlk[256] = {0};
            for (int i = 0; i < 256; ++i) reconBlk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(cb, reconBlk, 16, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = reconBlk[y * 16 + x];
        }
    }
    if (w) entropy::odEcStopEncode(w);
}

void encodeFrameRecon16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[256];
    transforms::defaultScan16x16(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictors(pred, 16, mode, angleDelta, 16, 16, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            // RE7: the walk composes at the FIXED mode's DERIVED type, q-gated.
            const transforms::TxType dTx = reconQTxType(mode, qindex, (int)entropy::TX_16X16);
            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, dTx);
            std::int32_t qc[256] = {0};
            std::int32_t dq[256] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp16x16(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(dq, blk, 16, dTx);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
}

// C7: D2 policy loop at 16x16 with the FP quantizer wired at a fixed qindex.
// SCAN POLICY IS OURS: fixed defaultScan16x16 for every block (see
// encodeFrameAuto4x4Q); SVT selects per mode/tx type via get_scan_order.
void encodeFrameAuto16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w, entropy::EcFrameContext* fc,
                           entropy::DcSignLevelCoeffNa* na) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    // BSF1 symbol emission (D5): identical surface to the lossless variant.
    if (w && fc) {
        // TD5b: the bucket follows the frame's base_q_idx (spec init_coeff_cdfs).
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): SVT sets ec_writer.allow_update_cdf = !disable_cdf_update (ec_process.c:101). This 1 is only correct because the ratified structural config carries disable_cdf_update = 0 (resource_coordination_process.c:360). ANY future config with disable_cdf_update = 1 (should_disable_cdf_update, enc_mode_config.c:9559 - future work) must flip this emission with it, or the stream is unspecifiable: the writer adapts CDFs a conformant decoder (allow_update_cdf = 0) will not replay.
        w->pos = 0;
    }
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[256];
    transforms::defaultScan16x16(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) srcBlk[y * 16 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode16x16(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            if (w && fc) {
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode), &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_16X16,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx, leftCtx, d.angleDelta);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                                static_cast<std::uint32_t>(d.mode))) {
                    // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052;
                    // see the 4x4 site note). Default:
                    // cabac_context_model.c:618 AOM_CDF2(12408)
                    // -> ICDF = 32768 - 12408 = 20360.
                    entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[entropy::BLOCK_16X16], 2);
                }
            }

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictors(pred, 16, d.mode, d.angleDelta, 16, 16, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            // RE7: the walk composes and signals at the winner's DERIVED type
            // (d.txType, the rdliteTxType rule) - the frame-level txType
            // parameter is retired for the deciding walks.
            const transforms::TxType dTx = d.txType;
            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, dTx);
            std::int32_t qc[256] = {0};
            std::int32_t dq[256] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp16x16(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];

            // TS3: token emission (skip = 0 for all blocks - no skip decision
            // logic; the residual is coded for every block). reduced_tx_set=1,
            // decided intra_dir = d.mode.
            if (w && fc && na) {
                entropy::writeBlockCoeffs(w, fc, na, qc, scan, entropy::TX_16X16,
                                          entropy::BLOCK_16X16, eob, by * 4, bx * 4,
                                          1, static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx), qindex);
            }

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(dq, blk, 16, dTx);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
    if (w) entropy::odEcStopEncode(w);
}

// ---- L6: 32x32 frame compositions. M1 availability + REAL recon top-right
// gather (FR-series); 32x32 roundtrip is exact so recon == source.
void encodeFrameRecon32x32(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta) {
    const int gridW = src.width() / 32;
    const int gridH = src.height() / 32;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 32;
            const int py = by * 32;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 32 : 0;
            const int nLeftPx = hasLeft ? 32 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 32 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[64] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[64] = {0};
            if (hasTop) {
                for (int i = 0; i < 32 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 32; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[1024] = {0};
            intra::buildIntraPredictors(pred, 32, mode, angleDelta, 32, 32, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    residual[y * 32 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 32 + x]);

            std::int32_t cb[1024] = {0};
            transforms::fwdTxfm2d32x32(residual, cb, 32, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = cb[i];

            std::uint8_t tmp[1024] = {0};
            for (int i = 0; i < 1024; ++i) tmp[i] = pred[i];
            transforms::invTxfm2dAdd32x32(cb, tmp, 32, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) recon.at(px + x, py + y) = tmp[y * 32 + x];
        }
    }
}

void encodeFrameAuto32x32(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes) {
    const int gridW = src.width() / 32;
    const int gridH = src.height() / 32;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, 0);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 32;
            const int py = by * 32;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 32 : 0;
            const int nLeftPx = hasLeft ? 32 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 32 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[64] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[64] = {0};
            if (hasTop) {
                for (int i = 0; i < 32 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 32; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) srcBlk[y * 32 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode32x32(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[1024] = {0};
            intra::buildIntraPredictors(pred, 32, d.mode, d.angleDelta, 32, 32, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);

            std::int16_t residual[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    residual[y * 32 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 32 + x]);

            std::int32_t cb[1024] = {0};
            transforms::fwdTxfm2d32x32(residual, cb, 32, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = cb[i];

            std::uint8_t reconBlk[1024] = {0};
            for (int i = 0; i < 1024; ++i) reconBlk[i] = pred[i];
            transforms::invTxfm2dAdd32x32(cb, reconBlk, 32, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) recon.at(px + x, py + y) = reconBlk[y * 32 + x];
        }
    }
}

void encodeFrameRecon32x32Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex) {
    const int gridW = src.width() / 32;
    const int gridH = src.height() / 32;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[1024];
    transforms::defaultScan32x32(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 32;
            const int py = by * 32;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 32 : 0;
            const int nLeftPx = hasLeft ? 32 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 32 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[64] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[64] = {0};
            if (hasTop) {
                for (int i = 0; i < 32 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 32; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[1024] = {0};
            intra::buildIntraPredictors(pred, 32, mode, angleDelta, 32, 32, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    residual[y * 32 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 32 + x]);

            // RE7: the walk composes at the FIXED mode's DERIVED type, q-gated
            // (folds to DCT_DCT at TX_32X32 - the DCTONLY set row).
            const transforms::TxType dTx = reconQTxType(mode, qindex, (int)entropy::TX_32X32);
            std::int32_t cb[1024] = {0};
            transforms::fwdTxfm2d32x32(residual, cb, 32, dTx);
            std::int32_t qc[1024] = {0};
            std::int32_t dq[1024] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp32x32(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = qc[i];

            std::uint8_t blk[1024] = {0};
            for (int i = 0; i < 1024; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd32x32(dq, blk, 32, dTx);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) recon.at(px + x, py + y) = blk[y * 32 + x];
        }
    }
}

// L6: D2 policy loop at 32x32 with the FP quantizer wired at a fixed qindex
// (log_scale 1). SCAN POLICY IS OURS: fixed defaultScan32x32 for every block
// (see encodeFrameAuto4x4Q); SVT selects per mode/tx type via get_scan_order.
void encodeFrameAuto32x32Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w, entropy::EcFrameContext* fc,
                           entropy::DcSignLevelCoeffNa* na) {
    const int gridW = src.width() / 32;
    const int gridH = src.height() / 32;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    // FS3: the bucket follows the frame's base_q_idx (spec init_coeff_cdfs).
    if (w && fc) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): see encodeFrameAuto16x16Q.
        w->pos = 0;
    }
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[1024];
    transforms::defaultScan32x32(scan);
    // FS5: the running partition contexts (coding_loop.c:1700-1713) across
    // the grid - above indexed by mi column, left by (mi_row & 15).
    std::uint8_t pAboveRun[64];
    std::uint8_t pLeftRun[16];
    memset(pAboveRun, INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 32;
            const int py = by * 32;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 32 : 0;
            const int nLeftPx = hasLeft ? 32 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 32 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[64] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[64] = {0};
            if (hasTop) {
                for (int i = 0; i < 32 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 32; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) srcBlk[y * 32 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode32x32(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[1024] = {0};
            intra::buildIntraPredictors(pred, 32, d.mode, d.angleDelta, 32, 32, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[1024] = {0};
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    residual[y * 32 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 32 + x]);

            // RE7: the walk composes and signals at the winner's DERIVED type
            // (d.txType; folds to DCT_DCT at TX_32X32 - the DCTONLY set row).
            const transforms::TxType dTx = d.txType;
            std::int32_t cb[1024] = {0};
            transforms::fwdTxfm2d32x32(residual, cb, 32, dTx);
            std::int32_t qc[1024] = {0};
            std::int32_t dq[1024] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp32x32(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = qc[i];

            // FS3: the per-block symbol walk. A 32x32 frame reads its
            // partition symbol from the 10-symbol BLOCK_32X32 row; every
            // block of the grid codes one. The tx-type symbol is NOT
            // written (DCTONLY at 32x32 intra: 1 type, entropy_coding.c:321-322
            // via the FS3-prep gate inside writeBlockCoeffs).
            if (w && fc && na) {
                entropy::writePartition(w, fc, entropy::BLOCK_32X32, 1, 1, pAboveRun[bx],
                                        pLeftRun[by & 15], entropy::PARTITION_NONE);
                entropy::updatePartitionContext(pAboveRun, pLeftRun, by, bx, entropy::BLOCK_32X32);
                entropy::writeSkip(w, fc, 0, 0);
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode),
                                       &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_32X32,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx,
                                         leftCtx, d.angleDelta);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_32X32, 0,
                                                static_cast<std::uint32_t>(d.mode))) {
                    // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052;
                    // see the 4x4 site note). Default:
                    // cabac_context_model.c:618-623 BLOCK_32X32 row
                    // AOM_CDF2(22343) -> ICDF = 32768 - 22343 = 10425.
                    entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[entropy::BLOCK_32X32], 2);
                }
                entropy::writeBlockCoeffs(w, fc, na, qc, scan, entropy::TX_32X32,
                                          entropy::BLOCK_32X32, eob, by * 8, bx * 8, 1,
                                          static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx), qindex);
            }

            std::uint8_t blk[1024] = {0};
            for (int i = 0; i < 1024; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd32x32(dq, blk, 32, dTx);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) recon.at(px + x, py + y) = blk[y * 32 + x];
        }
    }
    if (w) entropy::odEcStopEncode(w);
}

// ---- L9: 64x64 frame compositions. M1 availability + REAL recon top-right
// gather (FR-series); the 64x64 fwd has net shift 0 - (2-2-2) and the inverse
// -(2+4): roundtrip is lossy like 8x8/32x32 (recon != source).
void encodeFrameRecon64x64(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta) {
    const int gridW = src.width() / 64;
    const int gridH = src.height() / 64;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64;
            const int py = by * 64;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 64 : 0;
            const int nLeftPx = hasLeft ? 64 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 64 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[128] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[128] = {0};
            if (hasTop) {
                for (int i = 0; i < 64 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 64; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, 64, mode, angleDelta, 64, 64, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    residual[y * 64 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 64 + x]);

            std::int32_t cb[4096] = {0};
            transforms::fwdTxfm2d64x64(residual, cb, 64, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = cb[i];

            std::uint8_t tmp[4096] = {0};
            for (int i = 0; i < 4096; ++i) tmp[i] = pred[i];
            transforms::invTxfm2dAdd64x64(cb, tmp, 64, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) recon.at(px + x, py + y) = tmp[y * 64 + x];
        }
    }
}

void encodeFrameAuto64x64(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes) {
    const int gridW = src.width() / 64;
    const int gridH = src.height() / 64;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, 0);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64;
            const int py = by * 64;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 64 : 0;
            const int nLeftPx = hasLeft ? 64 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 64 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[128] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[128] = {0};
            if (hasTop) {
                for (int i = 0; i < 64 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 64; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) srcBlk[y * 64 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode64x64(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, 64, d.mode, d.angleDelta, 64, 64, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);

            std::int16_t residual[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    residual[y * 64 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 64 + x]);

            std::int32_t cb[4096] = {0};
            transforms::fwdTxfm2d64x64(residual, cb, 64, transforms::TxType::DCT_DCT);  // the q0 derivation fold (rdliteTxType at qindex 0)
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = cb[i];

            std::uint8_t reconBlk[4096] = {0};
            for (int i = 0; i < 4096; ++i) reconBlk[i] = pred[i];
            transforms::invTxfm2dAdd64x64(cb, reconBlk, 64, transforms::TxType::DCT_DCT);  // the q0 derivation fold
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) recon.at(px + x, py + y) = reconBlk[y * 64 + x];
        }
    }
}

void encodeFrameRecon64x64Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex) {
    const int gridW = src.width() / 64;
    const int gridH = src.height() / 64;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    // FS5d: the TX_64X64 token domain (the FS2 scan contract) - the fwd64
    // output's top-left 32x32 is compacted into a 32-wide buffer, quantized
    // at n_coeffs=1024 with the 1024-position token scan, and the inverse
    // consumes the compacted dqcoeff expanded back into the 64-wide zeroed
    // array (inv_transforms.c:2615-2628).
    std::int16_t scan[1024];
    transforms::defaultScan32x32(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64;
            const int py = by * 64;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 64 : 0;
            const int nLeftPx = hasLeft ? 64 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 64 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[128] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[128] = {0};
            if (hasTop) {
                for (int i = 0; i < 64 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 64; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, 64, mode, angleDelta, 64, 64, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    residual[y * 64 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 64 + x]);

            // RE7: the walk composes at the FIXED mode's DERIVED type, q-gated
            // (folds to DCT_DCT at TX_64X64 - the DCTONLY set row).
            const transforms::TxType dTx = reconQTxType(mode, qindex, (int)entropy::TX_64X64);
            std::int32_t cb[4096] = {0};
            transforms::fwdTxfm2d64x64(residual, cb, 64, dTx);
            std::int32_t cbTok[1024] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) cbTok[r * 32 + c] = cb[r * 64 + c];
            std::int32_t qcTok[1024] = {0};
            std::int32_t dqTok[1024] = {0};
            std::uint16_t eobTok = 0;
            transforms::quantizeFp64x64Token(cbTok, qt, scan, qcTok, dqTok, &eobTok);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 4096 + i] = qcTok[i];
            for (int i = 1024; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = 0;

            std::uint8_t blk[4096] = {0};
            for (int i = 0; i < 4096; ++i) blk[i] = pred[i];
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dqTok[r * 32 + c];
            transforms::invTxfm2dAdd64x64(dq64, blk, 64, dTx);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) recon.at(px + x, py + y) = blk[y * 64 + x];
        }
    }
}

// L9: D2 policy loop at 64x64 with the FP quantizer wired at a fixed qindex
// (log_scale 2). SCAN POLICY IS OURS: the TX_64X64 token scan (defaultScan32x32 over the
// compacted 32-wide quadrant) for every block (see encodeFrameAuto4x4Q); SVT
// selects per mode/tx type via get_scan_order.
void encodeFrameAuto64x64Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w, entropy::EcFrameContext* fc,
                           entropy::DcSignLevelCoeffNa* na) {
    encodeFrameAuto64x64QEx(src, recon, coeffs, modes, qindex, false, w, fc, na);
}

void encodeFrameAuto64x64QEx(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                             std::uint8_t* modes, std::int32_t qindex, bool useGpu,
                             entropy::AomWriter* w, entropy::EcFrameContext* fc,
                             entropy::DcSignLevelCoeffNa* na) {
    if (useGpu && src.width() == 64 && src.height() == 64) {
        GpuIntra64Info gpu{};
        if (encodeFrameAuto64x64Gpu(src, recon, coeffs, modes, qindex, &gpu)) {
            if (w && fc) {
                entropy::initDefaultEcFrameContext(fc, qindex);
                entropy::odEcEncReset(&w->ec);
                w->allow_update_cdf = 1;
                w->pos = 0;
            }
            if (w && fc && na) {
                std::uint8_t pAboveRun[64];
                std::uint8_t pLeftRun[16];
                std::memset(pAboveRun, INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
                std::memset(pLeftRun, INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
                std::int16_t scan[1024];
                transforms::defaultScan32x32(scan);
                entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, pAboveRun[0],
                                         pLeftRun[0], entropy::PARTITION_NONE);
                entropy::updatePartitionContext(pAboveRun, pLeftRun, 0, 0,
                                                 entropy::BLOCK_64X64);
                entropy::writeSkip(w, fc, 0, 0);
                int topCtx = 0;
                int leftCtx = 0;
                entropy::getKfYModeCtx(0, static_cast<int>(intra::DC_PRED), 0,
                                        static_cast<int>(intra::DC_PRED), &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_64X64,
                                          static_cast<entropy::PredictionMode>(gpu.mode),
                                          topCtx, leftCtx, gpu.angleDelta);
                entropy::writeBlockCoeffs(
                    w, fc, na, coeffs, scan, entropy::TX_64X64, entropy::BLOCK_64X64,
                    gpu.eob, 0, 0, 1, static_cast<entropy::PredictionMode>(gpu.mode),
                    entropy::COMPONENT_LUMA, static_cast<entropy::TxType>(gpu.txType),
                    qindex);
            }
            if (w) entropy::odEcStopEncode(w);
            return;
        }
    }
    const int gridW = src.width() / 64;
    const int gridH = src.height() / 64;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    // FS4: the bucket follows the frame's base_q_idx (spec init_coeff_cdfs).
    if (w && fc) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix): see encodeFrameAuto16x16Q.
        w->pos = 0;
    }
    // FS5: the running partition contexts (coding_loop.c:1700-1713) across
    // the grid - above indexed by mi column, left by (mi_row & 15).
    std::uint8_t pAboveRun[64];
    std::uint8_t pLeftRun[16];
    memset(pAboveRun, INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    // FS5d: the TX_64X64 token domain (the FS2 scan contract) - the fwd64
    // output's top-left 32x32 is compacted into a 32-wide buffer, quantized
    // at n_coeffs=1024 with the 1024-position token scan, and the inverse
    // consumes the compacted dqcoeff expanded back into the 64-wide zeroed
    // array (inv_transforms.c:2615-2628).
    std::int16_t scan[1024];
    transforms::defaultScan32x32(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64;
            const int py = by * 64;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 64 : 0;
            const int nLeftPx = hasLeft ? 64 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 64 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[128] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[128] = {0};
            if (hasTop) {
                for (int i = 0; i < 64 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 64; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) srcBlk[y * 64 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockMode64x64(srcBlk, above, nTopPx, nTopRightPx, left,
                                                        nLeftPx, nBottomLeftPx, aboveLeft, nctx, rctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, 64, d.mode, d.angleDelta, 64, 64, aboveLeft, above, nTopPx,
                                        nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    residual[y * 64 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 64 + x]);

            // RE7: the walk composes and signals at the winner's DERIVED type
            // (d.txType; folds to DCT_DCT at TX_64X64 - the DCTONLY set row).
            const transforms::TxType dTx = d.txType;
            std::int32_t cb[4096] = {0};
            transforms::fwdTxfm2d64x64(residual, cb, 64, dTx);
            std::int32_t cbTok[1024] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) cbTok[r * 32 + c] = cb[r * 64 + c];
            std::int32_t qcTok[1024] = {0};
            std::int32_t dqTok[1024] = {0};
            std::uint16_t eobTok = 0;
            transforms::quantizeFp64x64Token(cbTok, qt, scan, qcTok, dqTok, &eobTok);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 4096 + i] = qcTok[i];
            for (int i = 1024; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = 0;

            std::uint8_t blk[4096] = {0};
            for (int i = 0; i < 4096; ++i) blk[i] = pred[i];
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dqTok[r * 32 + c];
            transforms::invTxfm2dAdd64x64(dq64, blk, 64, dTx);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) recon.at(px + x, py + y) = blk[y * 64 + x];

            // FS4: the per-block symbol walk. A 64x64 frame reads its
            // partition symbol from the 10-symbol BLOCK_64X64 row. DCTONLY at
            // 64x64 intra -> NO tx-type symbol (entropy_coding.c:321-322 via
            // the FS3-prep gate); FI is dead at 64x64 (bsize > 32x32,
            // mode_decision.c:108-120).
            if (w && fc && na) {
                entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, pAboveRun[bx],
                                        pLeftRun[by & 15], entropy::PARTITION_NONE);
                entropy::updatePartitionContext(pAboveRun, pLeftRun, by, bx, entropy::BLOCK_64X64);
                entropy::writeSkip(w, fc, 0, 0);
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode),
                                       &topCtx, &leftCtx);
                entropy::writeKfLumaMode(w, fc, entropy::BLOCK_64X64,
                                         static_cast<entropy::PredictionMode>(d.mode), topCtx,
                                         leftCtx, d.angleDelta);
                entropy::writeBlockCoeffs(w, fc, na, qcTok, scan, entropy::TX_64X64,
                                          entropy::BLOCK_64X64, eobTok, by * 16, bx * 16, 1,
                                          static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)dTx), qindex);
            }
        }
    }
    if (w) entropy::odEcStopEncode(w);
}
// The UV plane is its own plane; per-plane availability (the chroma
// above/left mbmi of enc_intra_prediction.c:28-33 maps to the same
// hasTop/hasLeft raster logic on the UV grid). Dispatch: uv_mode folds via
// intra::uv2y (get_uv_mode, common_utils.h:130-133); the builder never sees
// FI (enc_intra_prediction.c:641). The D2 policy scores the 13 folded UV
// candidates (uv modes 0..12; UV_CFL_PRED is NOT a candidate - policy
// named; its prediction-surface fold is DC and DC_PRED is a candidate).
ModeDecision decideBlockModeUv16x16(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                    int nBottomLeftPx, std::uint8_t aboveLeft,
                                    const intra::NeighborContext& neighbors) {
    ModeDecision best{intra::DC_PRED, 0};
    bool haveBest = false;
    for (int m = 0; m < intra::UV_CFL_PRED; ++m) {
        std::uint8_t pred[256] = {0};
        intra::buildIntraPredictorsUv(pred, 16, static_cast<intra::UvPredictionMode>(m), 0, 16, 16,
                                      aboveLeft, aboveRef, nTopPx, nTopRightPx, leftRef, nLeftPx,
                                      nBottomLeftPx, neighbors);
        const std::uint32_t sad = motion::sad16x16(src, 16, pred, 16);
        if (!haveBest || sad < best.sad) {
            best = ModeDecision{static_cast<intra::PredictionMode>(m), sad};
            haveBest = true;
        }
    }
    return best;
}

// CS4: the size-generic UV D2 decision (the same CH3 policy; SAD at the UV
// size).
ModeDecision decideBlockModeUv(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                               int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                               int nBottomLeftPx, std::uint8_t aboveLeft, int uvB,
                               const intra::NeighborContext& neighbors) {
    ModeDecision best{intra::DC_PRED, 0};
    bool haveBest = false;
    for (int m = 0; m < intra::UV_CFL_PRED; ++m) {
        std::uint8_t pred[1024] = {0};
        intra::buildIntraPredictorsUv(pred, uvB, static_cast<intra::UvPredictionMode>(m), 0, uvB,
                                      uvB, aboveLeft, aboveRef, nTopPx, nTopRightPx, leftRef,
                                      nLeftPx, nBottomLeftPx, neighbors);
        std::uint32_t sad = 0;
        if (uvB == 4) sad = motion::sad4x4(src, uvB, pred, uvB);
        else if (uvB == 8) sad = motion::sad8x8(src, uvB, pred, uvB);
        else if (uvB == 16) sad = motion::sad16x16(src, uvB, pred, uvB);
        else sad = motion::sad32x32(src, uvB, pred, uvB);
        if (!haveBest || sad < best.sad) {
            best = ModeDecision{static_cast<intra::PredictionMode>(m), sad};
            haveBest = true;
        }
    }
    return best;
}

// The decode_partition leaf order (aom decodeframe.c:1392-1397): the DFS
// visits the four quadrants TL, TR, BL, BR at every level, so the leaf
// sequence of a single-64x64-SB walk = the Z-order curve of the leaf grid.
// The SPLIT nodes themselves emit their partition symbol at the FIRST leaf
// visited inside them (the TL leaf), which is where the origin guards
// (miRow % 8 == 0 / miRow % 4 == 0) fire in this order.
static void zorderLeaves(int size, int x0, int y0, int grid, int* out, int* n) {
    if (size == 1) {
        out[(*n)++] = y0 * grid + x0;
        return;
    }
    const int h = size / 2;
    zorderLeaves(h, x0, y0, grid, out, n);
    zorderLeaves(h, x0 + h, y0, grid, out, n);
    zorderLeaves(h, x0, y0 + h, grid, out, n);
    zorderLeaves(h, x0 + h, y0 + h, grid, out, n);
}

// CS4: the chroma-emitting Q loop (the signature comment in pipeline.h).
void encodeFrameChromaQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                        const pixels::Plane& srcV, pixels::Plane& reconY, pixels::Plane& reconU,
                        pixels::Plane& reconV, std::int32_t* coeffsY, std::int32_t* coeffsU,
                        std::int32_t* coeffsV, std::uint8_t* modesY, std::uint8_t* modesU,
                        std::uint8_t* modesV, std::uint16_t* eobsY, std::uint16_t* eobsU,
                        std::uint16_t* eobsV, std::int32_t qindex, int lumaB,
                        entropy::AomWriter* w,
                        entropy::EcFrameContext* fc, entropy::DcSignLevelCoeffNa* naY,
                        entropy::DcSignLevelCoeffNa* naU, entropy::DcSignLevelCoeffNa* naV,
                        const KeyframeRestorationState* rst) {
    const int uvB = lumaB / 2;
    const int grid = srcY.width() / lumaB;
    // RE5: one RD-lite decision context per frame, initialized from the
    // frame's own l7 context (the emission cdfs).
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    const entropy::TxSize ltxs = (lumaB == 8) ? entropy::TX_8X8
                               : (lumaB == 16) ? entropy::TX_16X16
                               : (lumaB == 32) ? entropy::TX_32X32 : entropy::TX_64X64;
    const entropy::TxSize utxs = (uvB == 4) ? entropy::TX_4X4
                               : (uvB == 8) ? entropy::TX_8X8
                               : (uvB == 16) ? entropy::TX_16X16 : entropy::TX_32X32;
    const entropy::BlockSize lbs = (lumaB == 8) ? entropy::BLOCK_8X8
                                 : (lumaB == 16) ? entropy::BLOCK_16X16
                                 : (lumaB == 32) ? entropy::BLOCK_32X32 : entropy::BLOCK_64X64;
    const entropy::BlockSize leafBs = lbs;  // the leaf coding block's bsize
    const entropy::BlockSize ubs = (uvB == 4) ? entropy::BLOCK_4X4
                                 : (uvB == 8) ? entropy::BLOCK_8X8
                                 : (uvB == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_32X32;
    const int ltxW = lumaB / 4, utxW = uvB / 4;
    const int cfl = (lumaB <= 32) ? 1 : 0;
    if (w && fc) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix)
        w->pos = 0;
    }
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t lscan[1024], uscan[1024];
    if (lumaB == 8) transforms::defaultScan8x8(lscan);
    else if (lumaB == 16) transforms::defaultScan16x16(lscan);
    else if (lumaB == 32) transforms::defaultScan32x32(lscan);
    else transforms::defaultScan32x32(lscan);  // the TX_64X64 token scan (1024 positions)
    if (uvB == 4) transforms::defaultScan4x4(uscan);
    else if (uvB == 8) transforms::defaultScan8x8(uscan);
    else if (uvB == 16) transforms::defaultScan16x16(uscan);
    else transforms::defaultScan32x32(uscan);
    // FS5a: the running partition contexts (the FS-series machinery; the
    // chroma loop REUSES the luma loops' writePartition/writeSkip/
    // updatePartitionContext, the decode-verified ECP1/ECP2 surfaces)
    std::uint8_t pAboveRun[64];
    std::uint8_t pLeftRun[16];
    memset(pAboveRun, INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    // the SB root partition symbol (the 64x64 tree root; SPLIT when the
    // grid descends below 64, NONE when the root IS the block)
    // CDEF-4d R8: the restoration block of svt_aom_write_modes_sb
    // (entropy_coding.c:5440-:5463) runs per top-level SB before the
    // partition symbol. The pinned keyframe walk is a single 64x64 SB, so the
    // hook fires once per call (grid == 1); rst == nullptr keeps the walk
    // byte-identical to the baseline.
    if (rst != nullptr && w && fc && lumaB == 64 && grid == 1) {
        emitKeyframeRestorationSb(rst, fc, rst->miRow, rst->miCol,
                                  static_cast<int>(entropy::BLOCK_64X64),
                                  static_cast<int>(entropy::BLOCK_64X64), w);
    }
    if (w && fc) {
        entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, pAboveRun[0], pLeftRun[0],
                                lumaB < 64 ? entropy::PARTITION_SPLIT : entropy::PARTITION_NONE);
    }
    // the tree-order leaf iteration (the RT6 fix): the leaves are visited in
    // the decode_partition DFS order (the same iteration the l7 read twin and
    // the generator's svtd_cs4_uv_q_drive use) - the interior partition
    // symbols then land at the node entries (the first leaf of each node =
    // the TL leaf in this order), matching the decoder's recursive walk
    static int zord[64];
    int zn = 0;
    zorderLeaves(grid, 0, 0, grid, zord, &zn);
    // RT10b: the inverse map, leaf index -> Z-order visit position, for the
    // bottom-left availability gate (decode-order dependent on that axis).
    int zPos[64];
    for (int i = 0; i < zn; ++i) zPos[zord[i]] = i;
    for (int t = 0; t < grid * grid; ++t) {
        const int bidx = zord[t];
        const int by = bidx / grid, bx = bidx % grid;
            const int px = bx * lumaB, py = by * lumaB;
            const int miRow = py / 4, miCol = px / 4;
            const int bwMi = lumaB / 4;
            // is_chroma_reference (common_utils.h:315-320), 4:2:0
            const bool chromaRef =
                ((miRow & 0x01) || !(bwMi & 0x01)) && ((miCol & 0x01) || !(bwMi & 0x01));
            const int uvX = ((px >> 3) << 3) >> 1;  // ROUND_UV >> 1 (definitions.h:327)
            const int uvY = ((py >> 3) << 3) >> 1;
            const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
            // ---- luma: edges (M1 + the REAL recon top-right gather) ----
            const bool hasTop = by > 0, hasLeft = bx > 0;
            const int nTopPx = hasTop ? lumaB : 0;
            const int nLeftPx = hasLeft ? lumaB : 0;
            const int nTopRightPx = (hasTop && bx + 1 < grid) ? lumaB : 0;
            // RT10b: the BOTTOM-LEFT extension, previously a literal 0 at both
            // the decide* and buildIntraPredictors call sites. The caller
            // supplies AVAILABILITY; whether the extension is USED is derived
            // inside the builder, which mutates ONE variable in sequence
            // (enc_intra_prediction.c build_intra_predictors: seed from
            // extend_modes & NEED_BOTTOMLEFT, force 0 for filter-intra, then
            // OVERWRITE with is_dr_mode && p_angle > 180) - so the predicate is
            // deliberately NOT duplicated here. Measured in 7fb280d: with 0 the
            // gather never runs and the extension is memset repetition, where
            // dav1d held a real 11-value ramp at all 16 positions.
            //
            // Unlike the top-right (structural, per de5321a) this axis IS
            // decode-order dependent: the below-left leaf is (by+1, bx-1),
            // available exactly when its Z-order position precedes this leaf's.
            const int nBottomLeftPx = bottomLeftPx(bidx, by, bx, grid, zPos, lumaB);
            std::uint8_t above[129] = {0};
            std::uint8_t left[129] = {0};
            if (hasTop)
                for (int i = 0; i < lumaB + nTopRightPx; ++i) above[i] = reconY.at(px + i, py - 1);
            if (hasLeft)
                for (int i = 0; i < lumaB; ++i) left[i] = reconY.at(px - 1, py + i);
            // the extension continues the left column downward
            if (nBottomLeftPx)
                for (int j = 0; j < nBottomLeftPx; ++j)
                    left[lumaB + j] = reconY.at(px - 1, py + lumaB + j);
            const std::uint8_t aboveLeft = (hasTop && hasLeft) ? reconY.at(px - 1, py - 1) : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modesY[(by - 1) * grid + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modesY[by * grid + bx - 1])
                                : intra::DC_PRED;
            std::uint8_t srcBlk[4096] = {0};
            for (int y = 0; y < lumaB; ++y)
                for (int x = 0; x < lumaB; ++x) srcBlk[y * lumaB + x] = srcY.at(px + x, py + y);
            ModeDecision d{intra::DC_PRED, 0};
            if (lumaB == 8)
                d = decideBlockMode8x8(srcBlk, above, nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                                       aboveLeft, nctx, rctx);
            else if (lumaB == 16)
                d = decideBlockMode16x16(srcBlk, above, nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                                         aboveLeft, nctx, rctx);
            else if (lumaB == 32)
                d = decideBlockMode32x32(srcBlk, above, nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                                         aboveLeft, nctx, rctx);
            else
                d = decideBlockMode64x64(srcBlk, above, nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx,
                                         aboveLeft, nctx, rctx);
            modesY[bidx] = static_cast<std::uint8_t>(d.mode);
            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, lumaB, d.mode, d.angleDelta, lumaB, lumaB, aboveLeft, above,
                                        nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[4096];
            for (int i = 0; i < lumaB * lumaB; ++i) {
                const int x = i % lumaB, y = i / lumaB;
                residual[i] = static_cast<std::int16_t>(srcY.at(px + x, py + y) - pred[i]);
            }
            // RE7: the luma chain composes at the decided mode's DERIVED type
            // (the rdliteTxType rule at lumaB's whole-TU size; folds DCT at
            // lumaB 32/64 - the DCTONLY set row).
            const transforms::TxType lTx = rdliteTxType(rctx, lumaB, static_cast<intra::PredictionMode>(d.mode));
            std::int32_t cb[4096] = {0};
            std::int32_t qc[4096] = {0}, dq[4096] = {0};
            std::uint16_t eob = 0;
            if (lumaB == 8) {
                transforms::fwdTxfm2d8x8(residual, cb, lumaB, lTx);
                transforms::quantizeFp8x8(cb, qt, lscan, qc, dq, &eob);
            } else if (lumaB == 16) {
                transforms::fwdTxfm2d16x16(residual, cb, lumaB, lTx);
                transforms::quantizeFp16x16(cb, qt, lscan, qc, dq, &eob);
            } else if (lumaB == 32) {
                transforms::fwdTxfm2d32x32(residual, cb, lumaB, lTx);
                transforms::quantizeFp32x32(cb, qt, lscan, qc, dq, &eob);
            } else {
                transforms::fwdTxfm2d64x64(residual, cb, lumaB, lTx);
            }
            if (lumaB == 64) {
                // FS5d: the TX_64X64 token domain (the FS2 scan contract) -
                // the fwd64 output's top-left 32x32 is compacted into a
                // 32-wide buffer, quantized at n_coeffs=1024 with the
                // 1024-position token scan (lscan = defaultScan32x32).
                std::int32_t cbTok[1024] = {0};
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) cbTok[r * 32 + c] = cb[r * 64 + c];
                transforms::quantizeFp64x64Token(cbTok, qt, lscan, qc, dq, &eob);
            }
            for (int i = 0; i < lumaB * lumaB; ++i) coeffsY[bidx * lumaB * lumaB + i] = qc[i];
            eobsY[bidx] = eob;
            // symbols: the partition surfaces (the SB tree + the leaf NONE)
            // + the skip flag, THEN the luma kf mode (+ the angle delta when
            // gated), then uv_mode + the uv angle-delta (chroma-referenced
            // only) - the aom decode order (decodemv.c:787 the skip read is
            // unconditional for intra blocks)
            if (w && fc) {
                // the interior partition symbols (the SB tree levels between
                // the root and the leaf; only for the deeper geometries)
                if (lumaB < 32 && (miRow % 8) == 0 && (miCol % 8) == 0) {
                    entropy::writePartition(w, fc, entropy::BLOCK_32X32, 1, 1, pAboveRun[miCol],
                                            pLeftRun[miRow & 15], entropy::PARTITION_SPLIT);
                }
                if (lumaB < 16 && (miRow % 4) == 0 && (miCol % 4) == 0) {
                    entropy::writePartition(w, fc, entropy::BLOCK_16X16, 1, 1, pAboveRun[miCol],
                                            pLeftRun[miRow & 15], entropy::PARTITION_SPLIT);
                }
                // the leaf partition symbol (NONE at the coding block's bsize;
                // skipped for lumaB == 64 where the SB root IS the leaf)
                if (lumaB < 64) {
                    entropy::writePartition(w, fc, leafBs, 1, 1, pAboveRun[miCol],
                                            pLeftRun[miRow & 15], entropy::PARTITION_NONE);
                }
                entropy::updatePartitionContext(pAboveRun, pLeftRun, miRow, miCol, leafBs);
                // the skip symbol (ECP2; skip=0, the ctx from the above/left
                // skip flags - all coded skip=0 -> ctx 0 for every block)
                entropy::writeSkip(w, fc, 0, 0);
            }
            if (w && fc) {
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(hasLeft ? 1 : 0, static_cast<int>(nctx.leftMode),
                                       hasTop ? 1 : 0, static_cast<int>(nctx.aboveMode), &topCtx,
                                       &leftCtx);
                entropy::writeKfLumaMode(w, fc, lbs, static_cast<entropy::PredictionMode>(d.mode),
                                         topCtx, leftCtx, d.angleDelta);
            }
            std::uint8_t uvMode = 0xFF;
            if (chromaRef) {
                // the UV decision on the U plane (the CH3 D2 policy); the V
                // TU shares the decided mode (ONE uv_mode symbol per block)
                std::uint8_t uvAbove[65] = {0};
                std::uint8_t uvLeft[65] = {0};
                const bool uvHasTop = uvY > 0, uvHasLeft = uvX > 0;
                const int uvGrid = 32 / uvB;
                const int uRow = uvY / uvB, uCol = uvX / uvB;
                const int nTopUv = uvHasTop ? uvB : 0;
                const int nLeftUv = uvHasLeft ? uvB : 0;
                const int nTrUv = (uvHasTop && uCol + 1 < uvGrid) ? uvB : 0;
                if (uvHasTop)
                    for (int i = 0; i < uvB + nTrUv; ++i) uvAbove[i] = reconU.at(uvX + i, uvY - 1);
                if (uvHasLeft)
                    for (int i = 0; i < uvB; ++i) uvLeft[i] = reconU.at(uvX - 1, uvY + i);
                const std::uint8_t uvAl = (uvHasTop && uvHasLeft) ? reconU.at(uvX - 1, uvY - 1) : 0;
                intra::NeighborContext uvNctx;
                uvNctx.aboveMode =
                    uvHasTop
                        ? static_cast<intra::PredictionMode>(modesU[(uRow - 1) * uvGrid + uCol])
                        : intra::DC_PRED;
                uvNctx.leftMode =
                    uvHasLeft ? static_cast<intra::PredictionMode>(modesU[uRow * uvGrid + uCol - 1])
                              : intra::DC_PRED;
                std::uint8_t uvSrc[1024] = {0};
                for (int y = 0; y < uvB; ++y)
                    for (int x = 0; x < uvB; ++x) uvSrc[y * uvB + x] = srcU.at(uvX + x, uvY + y);
                const ModeDecision dUv =
                    decideBlockModeUv(uvSrc, uvAbove, nTopUv, nTrUv, uvLeft, nLeftUv, 0, uvAl, uvB,
                                      uvNctx);
                uvMode = static_cast<std::uint8_t>(dUv.mode);
                modesU[uRow * uvGrid + uCol] = uvMode;
                modesV[uRow * uvGrid + uCol] = uvMode;  // ONE uv_mode per block
                if (w && fc) {
                    entropy::writeUvMode(w, fc, cfl, static_cast<entropy::PredictionMode>(d.mode),
                                         static_cast<entropy::UvPredictionMode>(dUv.mode));
                    entropy::writeUvAngleDelta(w, fc, lbs,
                                               static_cast<entropy::UvPredictionMode>(dUv.mode), 0);
                }
            } else {
                eobsU[bidx] = 0xFFFF;
                eobsV[bidx] = 0xFFFF;
                modesU[bidx] = 0xFF;
                modesV[bidx] = 0xFF;
            }
            // the filter-intra flag surface (the RT7-b fix): the decoder
            // reads it after the uv surface for every DC-decided luma block
            // at bsize <= 32x32 (aom decodemv.c:843, dav1d decode.c:1144) -
            // the CS4 walk omitted it and c8/c4 desynced at the first
            // DC-decided leaf (c8 b12 = mi(12,0), c4 b5 = mi(0,10), the
            // measured divergence sites). The FS-series semantic: the D2
            // never picks FI, the flag is 0 (the FILTER_INTRA_MODES
            // sentinel).
            if (w && fc &&
                entropy::filterIntraAllowed(1, lbs, 0,
                                            static_cast<std::uint32_t>(d.mode))) {
                // The ADAPTING frame-context cdf (SVT entropy_coding.c:5052;
                // see the 4x4 site note). Default rows (cabac_context_model.c:618-623):
                // BLOCK_4X4(28147) BLOCK_8X8(24902) BLOCK_16X16(20360)
                // BLOCK_32X32(10425).
                entropy::odEcWriteSymbol(w, 0, fc->filter_intra_cdfs[lbs], 2);
            }
            // ---- the LUMA chain (U BEFORE V: the luma chain first, the
            // ratified CS4 walk order) ----
            if (w && fc) {
                entropy::writeBlockCoeffs(w, fc, naY, qc, lscan, ltxs, lbs, eob, miRow, miCol, 1,
                                          static_cast<entropy::PredictionMode>(d.mode),
                                          entropy::COMPONENT_LUMA, static_cast<entropy::TxType>((int)lTx), qindex);
            }
            // ---- the U chain then the V chain (U BEFORE V) ----
            if (chromaRef) {
                const int uRow = uvY / uvB, uCol = uvX / uvB;
                const int uvGrid = 32 / uvB;
                const bool uvHasTop = uvY > 0, uvHasLeft = uvX > 0;
                const int nTopUv = uvHasTop ? uvB : 0;
                const int nLeftUv = uvHasLeft ? uvB : 0;
                // RT21: the ABOVE-RIGHT count, previously structural-only
                // (uvHasTop && uCol + 1 < uvGrid). The owner leaf (by-1, bx+1)
                // may walk LATER in Z-order than this leaf; gathering its
                // samples then read the zero-initialised recon, and the D45
                // leaf 41 (c4) predicted 0 where the reference reconstructs
                // 255. topRightPx is the SAME named rule the luma bottom-left
                // call site uses at :1884 - not a second transcription - with
                // uvB as the block size; the uRow == by / uCol == bx /
                // uvGrid == grid identity is the CS7 one commented below, so
                // the (by-1, bx+1) owner index IS the UV-grid owner index.
                const int nTrUv = topRightPx(bidx, by, bx, grid, zPos, uvB);
                // CS7: the CHROMA BOTTOM-LEFT extension, previously a literal 0
                // in the nBottomLeftPx position of the builder call below. The
                // SAME named rule the luma call site uses at :1884 - not a
                // second transcription of the expression - with uvB as the block
                // size. UV leaf indices ARE the luma leaf indices: uvB =
                // lumaB/2 and the UV origin is (px & ~7) >> 1, so uRow == by
                // and uCol == bx and uvGrid == grid, which is why no second
                // Z-order map is needed and none is built.
                //
                // The builder still owns the USE predicate: buildIntraPredictors
                // mutates one variable in sequence (intra.cpp:541-547 - seed
                // from kExtendModes & kNeedBottomLeft, force 0 for filter-intra,
                // then OVERWRITE with isDrMode && pAngle > 180). A second copy
                // of that in this walk would be reference logic free to drift.
                // This call site supplies AVAILABILITY and the gathered bytes;
                // nothing here mentions D203.
                //
                // NO y + th >= h TERM, and its absence is not an omission. dav1d
                // adds that to have_bottomleft (ipred_prepare_tmpl.c:145-149),
                // but for a whole-leaf block in a leaf-aligned frame "touches
                // the plane bottom" is exactly "is on the last row", which is
                // exactly bottomLeftPx's own by + 1 >= grid early return. The
                // one assumption that would make the term live is a frame whose
                // dimensions are not leaf-aligned, or a partial block; this walk
                // produces neither (every geometry is width / lumaB blocks
                // exactly), so the equivalence is structural rather than a
                // fixture coincidence. A hypothetical overrun would be a padded
                // READ - pixels::Plane allocates height + 2*padding rows - never
                // a memory-safety issue, and no artifact was ever at risk.
                const int nBottomLeftUv = bottomLeftPx(bidx, by, bx, grid, zPos, uvB);
                for (int comp = 0; comp < 2; ++comp) {
                    const pixels::Plane& csrc = comp ? srcV : srcU;
                    pixels::Plane& crecon = comp ? reconV : reconU;
                    std::int32_t* ccoeffs = comp ? coeffsV : coeffsU;
                    std::uint16_t* ceobs = comp ? eobsV : eobsU;
                    entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
                    std::uint8_t cAbove[65] = {0};
                    std::uint8_t cLeft[65] = {0};
                    if (uvHasTop)
                        for (int i = 0; i < uvB + nTrUv; ++i)
                            cAbove[i] = crecon.at(uvX + i, uvY - 1);
                    if (uvHasLeft)
                        for (int i = 0; i < uvB; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
                    // CS7: the extension continues the left column downward
                    // (svt_gen.c:9230-9234), per plane - U and V are separate
                    // recon buffers, so the gather is inside the comp loop and
                    // is not hoisted with the other edge counts. cLeft[65] holds
                    // 2*uvB <= 64, which is what the builder indexes: with
                    // nLeftPx = uvB it reads leftRef[uvB .. uvB+nBottomLeftPx).
                    if (nBottomLeftUv)
                        for (int j = 0; j < nBottomLeftUv; ++j)
                            cLeft[uvB + j] = crecon.at(uvX - 1, uvY + uvB + j);
                    const std::uint8_t cAl = (uvHasTop && uvHasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
                    intra::NeighborContext cNctx;
                    // the shared uv_mode history (the U-plane neighbor
                    // modes: ONE uv_mode per block, the V TU shares it)
                    cNctx.aboveMode =
                        uvHasTop
                            ? static_cast<intra::PredictionMode>(modesU[(uRow - 1) * uvGrid + uCol])
                            : intra::DC_PRED;
                    cNctx.leftMode =
                        uvHasLeft
                            ? static_cast<intra::PredictionMode>(modesU[uRow * uvGrid + uCol - 1])
                            : intra::DC_PRED;
                    std::uint8_t cPred[1024] = {0};
                    intra::buildIntraPredictorsUv(
                        cPred, uvB,
                        static_cast<intra::UvPredictionMode>(modesU[uRow * uvGrid + uCol]), 0, uvB,
                        uvB, cAl, cAbove, nTopUv, nTrUv, cLeft, nLeftUv, nBottomLeftUv, cNctx);
                    std::int16_t cRes[1024];
                    for (int i = 0; i < uvB * uvB; ++i) {
                        const int x = i % uvB, y = i / uvB;
                        cRes[i] = static_cast<std::int16_t>(csrc.at(uvX + x, uvY + y) - cPred[i]);
                    }
                    std::int32_t cCb[1024] = {0};
                    std::int32_t cQc[1024] = {0}, cDq[1024] = {0};
                    std::uint16_t cEob = 0;
                    // The intra-chroma tx type is DERIVED from the decided UV
                    // mode, never transmitted (decodetxb.c:156-159 reads the
                    // tx_type for AOM_PLANE_Y only). The same decided UV mode
                    // feeds the U and V chains - the shared-mode walk policy.
                    const transforms::TxType cTxType = transforms::intraUvTxType(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(modesU[uRow * uvGrid + uCol])),
                        uvB == 4    ? transforms::TxSizeSqUp::TX_4X4
                        : uvB == 8  ? transforms::TxSizeSqUp::TX_8X8
                        : uvB == 16 ? transforms::TxSizeSqUp::TX_16X16
                                    : transforms::TxSizeSqUp::TX_32X32);
                    if (uvB == 4) {
                        transforms::fwdTxfm2d4x4(cRes, cCb, uvB, cTxType);
                        transforms::quantizeFp4x4(cCb, qt, uscan, cQc, cDq, &cEob);
                    } else if (uvB == 8) {
                        transforms::fwdTxfm2d8x8(cRes, cCb, uvB, cTxType);
                        transforms::quantizeFp8x8(cCb, qt, uscan, cQc, cDq, &cEob);
                    } else if (uvB == 16) {
                        transforms::fwdTxfm2d16x16(cRes, cCb, uvB, cTxType);
                        transforms::quantizeFp16x16(cCb, qt, uscan, cQc, cDq, &cEob);
                    } else {
                        transforms::fwdTxfm2d32x32(cRes, cCb, uvB, cTxType);
                        transforms::quantizeFp32x32(cCb, qt, uscan, cQc, cDq, &cEob);
                    }
                    for (int i = 0; i < uvB * uvB; ++i) ccoeffs[bidx * uvB * uvB + i] = cQc[i];
                    ceobs[bidx] = cEob;
                    if (w && fc) {
                        entropy::writeBlockCoeffs(w, fc, cna, cQc, uscan, utxs, ubs, cEob,
                                                  uvmiRow, uvmiCol, 1, entropy::DC_PRED,
                                                  entropy::COMPONENT_CHROMA, static_cast<entropy::TxType>((int)cTxType), qindex);
                    }
                    if (uvB == 4) transforms::invTxfm2dAdd4x4(cDq, cPred, uvB, cTxType);
                    else if (uvB == 8) transforms::invTxfm2dAdd8x8(cDq, cPred, uvB, cTxType);
                    else if (uvB == 16) transforms::invTxfm2dAdd16x16(cDq, cPred, uvB, cTxType);
                    else transforms::invTxfm2dAdd32x32(cDq, cPred, uvB, cTxType);
                    for (int y = 0; y < uvB; ++y)
                        for (int x = 0; x < uvB; ++x)
                            crecon.at(uvX + x, uvY + y) = cPred[y * uvB + x];
                }
            }
            if (lumaB == 64) {
                // FS5d: the emission-domain dq expansion before inv64 (the
                // FS2/FS5d contract)
                std::int32_t dq64[4096] = {0};
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dq[r * 32 + c];
                std::uint8_t blk[4096] = {0};
                for (int i = 0; i < 4096; ++i) blk[i] = pred[i];
                transforms::invTxfm2dAdd64x64(dq64, blk, 64, lTx);
                for (int y = 0; y < 64; ++y)
                    for (int x = 0; x < 64; ++x) reconY.at(px + x, py + y) = blk[y * 64 + x];
            } else {
                std::uint8_t blk[4096] = {0};
                for (int i = 0; i < lumaB * lumaB; ++i) blk[i] = pred[i];
                if (lumaB == 8) transforms::invTxfm2dAdd8x8(dq, blk, lumaB, lTx);
                else if (lumaB == 16) transforms::invTxfm2dAdd16x16(dq, blk, lumaB, lTx);
                else if (lumaB == 32) transforms::invTxfm2dAdd32x32(dq, blk, lumaB, lTx);
                for (int y = 0; y < lumaB; ++y)
                    for (int x = 0; x < lumaB; ++x) reconY.at(px + x, py + y) = blk[y * lumaB + x];
            }
            (void)ltxW;
            (void)utxW;
    }
    if (w) entropy::odEcStopEncode(w);
}

// P4-3 tail: the forced recursive keyframe partition tree (reference
// svt_aom_write_modes_sb :5423-5551 + encode_partition_av1 :932-981):
//   BLOCK_64X64: PARTITION_NONE iff has_rows && has_cols; else PARTITION_SPLIT
//                (one flag false -> the gathered 2-symbol alias writes symbol 1;
//                both false -> the symbol-less forced split :962-965);
//   BLOCK_32X32: PARTITION_SPLIT always (full CDF when both flags, alias
//                otherwise; only reached inside a partial SB);
//   BLOCK_16X16: PARTITION_NONE (full 10-symbol CDF; only valid where both
//                has_rows and has_cols hold).
// Child order is reference SPLIT order: TL, TR, BL, BR; children outside the
// frame (x >= W or y >= H) are skipped (:5497-5499).
static bool keyframeGridValidNode(int px, int py, int size, int W, int H,
                                  std::string* reason) {
    if (px >= W || py >= H) return true;
    const int half = size / 2;
    const bool hasRows = (py + half) < H;
    const bool hasCols = (px + half) < W;
    if (size == 8) {
        if (hasRows && hasCols) return true;
        if (reason) {
            *reason = "keyframe geometry needs a full 8x8 leaf at (" +
                      std::to_string(px) + "," + std::to_string(py) + ") for " +
                      std::to_string(W) + "x" + std::to_string(H);
        }
        return false;
    }
    if (size == 16) {
        if (hasRows && hasCols) return true;
    }
    const bool leafHere = (size == 64) && hasRows && hasCols;
    if (!leafHere) {
        for (int i = 0; i < 4; ++i) {
            const int cx = px + (i & 1) * half;
            const int cy = py + (i >> 1) * half;
            if (cx >= W || cy >= H) continue;
            if (!keyframeGridValidNode(cx, cy, half, W, H, reason)) return false;
        }
    }
    return true;
}

static bool keyframeGridGeometryValidInner(int w, int h, std::string* reason) {
    if (w <= 0 || h <= 0 || (w % 8) != 0 || (h % 8) != 0) {
        if (reason)
            *reason = "keyframe geometry must be positive multiples of 8 (got " +
                      std::to_string(w) + "x" + std::to_string(h) + ")";
        return false;
    }
    if (w > 4096 || h > 4096) {
        if (reason)
            *reason = "keyframe geometry max dim is 4096 (DcSignLevelCoeffNa / partition "
                      "context arrays hold 1024 mi units); got " +
                      std::to_string(w) + "x" + std::to_string(h);
        return false;
    }
    const int sbCols = (w + 63) / 64;
    const int sbRows = (h + 63) / 64;
    for (int r = 0; r < sbRows; ++r)
        for (int c = 0; c < sbCols; ++c) {
            if (!keyframeGridValidNode(c * 64, r * 64, 64, w, h, reason))
                return false;
        }
    return true;
}

bool keyframeGridGeometryValid(int w, int h, std::string* reason) {
    return keyframeGridGeometryValidInner(w, h, reason);
}

static int keyframeGridCountNode(int px, int py, int size, int W, int H) {
    if (px >= W || py >= H) return 0;
    const int half = size / 2;
    const bool hasRows = (py + half) < H;
    const bool hasCols = (px + half) < W;
    if (size == 8) return 1;
    if (size == 16 && hasRows && hasCols) return 1;
    if (size == 64 && hasRows && hasCols) return 1;
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        const int cx = px + (i & 1) * half;
        const int cy = py + (i >> 1) * half;
        if (cx >= W || cy >= H) continue;
        n += keyframeGridCountNode(cx, cy, half, W, H);
    }
    return n;
}

int keyframeGridLeafCount(int w, int h) {
    if (!keyframeGridGeometryValidInner(w, h, nullptr)) return 0;
    int n = 0;
    const int sbCols = (w + 63) / 64;
    const int sbRows = (h + 63) / 64;
    for (int r = 0; r < sbRows; ++r)
        for (int c = 0; c < sbCols; ++c) n += keyframeGridCountNode(c * 64, r * 64, 64, w, h);
    return n;
}

// P4-9: lossless keyframes use the generic keyframe grid surface, including
// partial-edge 64x64 and 16x16 leaves, bounded by the 4096-px walk limit.
bool keyframeLosslessGeometryValid(int w, int h) {
    return keyframeGridGeometryValidInner(w, h, nullptr);
}

// P4-3 / P4-3 tail: the generic keyframe SB-grid walk (forced recursive
// partition tree; DC_PRED luma + UV, skip=0, real qindex residual). This is
// the composed equivalent of write_modes_b's keyframe arm over the landed l7
// writers for the forced tree above:
//   64x64 leaf: [partition NONE][skip=0][kf DC luma][uv DC, cfl=0]
//     [luma TX_64X64 chain on the compacted 32x32 token domain]
//     [U then V TX_32X32 chains]
//   16x16 leaf: [partition NONE][skip=0][kf DC luma][uv DC, cfl=1]
//     [filter_intra flag 0][luma TX_16X16 chain][U then V TX_8X8 chains]
// Prediction: buildIntraPredictors / buildIntraPredictorsUv (DC) with the
// reference edge counts nTopPx = hasTop ? min(B, W-px) : 0, nLeftPx = hasLeft
// ? min(B, H-py) : 0 and chroma min(B/2, cw-uvX)/(ch-uvY)
// (enc_intra_prediction.c:559-562 / :489-492). Residual pixels outside the
// visible frame area are 0 (source = prediction there), so the coded
// coefficients reproduce the visible recon exactly; the decoder still
// reconstructs the full block and clips display. Reconstruction is the
// decoder-side inv tx on the real prediction. The partition-context state is
// the reference full-frame per-mi top/left array (partition_context_na, direct
// mi indexing: a 64x64 SPLIT below a split row reads the left byte written by
// the preceding 16x16 leaf), NOT the SB-masked ring the all-NONE walk could
// get away with. monochrome != 0: luma only (no uv symbols, no chroma
// residual; srcU/srcV, reconU/reconV, coeffsU/V, eobsU/V, naU/naV may be null).
// Outputs are indexed per leaf in DFS tree order (see pipeline.h).
struct KeyframeGridCtx {
    int W, H, cw, ch;
    int lumaMiCols, lumaMiRows, chromaMiCols, chromaMiRows;
    int monochrome;
    int chroma444 = 0;  // Checkpoint 1: 8-bit 4:4:4 keyframes
    int chroma422 = 0;  // Checkpoint 1: 8-bit 4:2:2 keyframes
    bool emit;
    entropy::AomWriter* w;
    entropy::EcFrameContext* fc;
    entropy::DcSignLevelCoeffNaWide* naY;
    entropy::DcSignLevelCoeffNaWide* naU;
    entropy::DcSignLevelCoeffNaWide* naV;
    const pixels::Plane* srcY;
    const pixels::Plane* srcU;
    const pixels::Plane* srcV;
    pixels::Plane* reconY;
    pixels::Plane* reconU;
    pixels::Plane* reconV;
    std::int32_t* coeffsY;
    std::int32_t* coeffsU;
    std::int32_t* coeffsV;
    std::uint16_t* eobsY;
    std::uint16_t* eobsU;
    std::uint16_t* eobsV;
    std::int32_t qindex;
    int lossless;
    transforms::QuantTables qt;
    std::int16_t lscan32[1024];  // TX_64X64 token domain (32x32 scan)
    std::int16_t lscan16[256];   // TX_16X16 luma scan
    std::int16_t uscan32[1024];  // TX_32X32 chroma scan
    std::int16_t uscan8[64];     // TX_8X8 chroma scan
    std::int16_t uscan8x16[128]; // TX_8X16 4:2:2 chroma scan
    std::int16_t uscan4x8[32];   // TX_4X8 4:2:2 8x8-leaf chroma scan
    std::int16_t lscan4[16];     // TX_4X4 default scan (lossless WHT TUs)
    std::uint8_t pAbove[1024];   // reference top_array: one entry per mi column
    std::uint8_t pLeft[1024];    // reference left_array: one entry per mi row
    // P3-8a: per-mi decided luma modes for the keyframe mode context and
    // predictor neighbour context (above/left of each leaf).
    std::uint8_t modeAbove[1024];
    std::uint8_t modeLeft[1024];
    // P3-8i: per-chroma-mi decided UV modes for the chroma neighbour filt-type
    // context of the directional chroma predictors (UV_DC_PRED default).
    std::uint8_t uvModeAbove[1024];
    std::uint8_t uvModeLeft[1024];
    int leafIdx;
    // P4-4: tile origin in pixels. Prediction availability is tile-relative
    // (reference set_mi_row_col / adaptive_mv_pred: up_available =
    // mi_row > tile.mi_row_start, left_available = mi_col > tile.mi_col_start);
    // single-tile callers keep (0, 0) so the pinned walk is unchanged.
    int tileX0;
    int tileY0;
    // P3-8b: tile right/bottom bounds in pixels for the reference above-right
    // and bottom-left availability checks (single tile: W/H).
    int tileX1 = 0;
    int tileY1 = 0;
    // CDEF-4c-4c: restoration state threaded from the caller (nullptr = no
    // restoration emission).
    const KeyframeRestorationState* rst;
    // P3-7a: keyframe intra TXT rate tables (frame-start default CDFs) and
    // the keyframe full lambda for the 16x16/8x8 lossy luma leaves.
    std::unique_ptr<InterRateTables> txtTables;
    std::uint32_t txtLambda = 0;
    std::int32_t filterIntraCost8 = 0;  // filter_intra flag 0 cost (DC, 8x8)
    std::int32_t filterIntraCost16 = 0; // filter_intra flag 0 cost (DC, 16x16)
    // P3-8g: filter_intra level 1 costs for the FI candidates: flag=1 plus the
    // five filter_intra_mode symbols (filter_intra_level = 1 in the SPS).
    std::int32_t filterIntraOnCost8 = 0;
    std::int32_t filterIntraOnCost16 = 0;
    std::int32_t filterIntraModeCost[5] = {0, 0, 0, 0, 0};
    // P3-9a: keyframe TX_MODE_SELECT state. 0 = TX_MODE_LARGEST (the legacy
    // tile syntax, no tx_size symbol); 1 = emit the per-leaf luma tx_size
    // depth symbol after the filter-intra symbols and track the per-mi
    // transform context (above/left bytes, NEIGHBOR_ARRAY_INVALID at tile
    // start).
    int txModeSelect = 0;
    std::uint8_t txfmAbove[1024];
    std::uint8_t txfmLeft[1024];
    // P3-9b: 1 = run the 64x64-leaf luma transform-depth search (requires
    // txModeSelect; partial edge leaves stay at depth 0). Optional per-TU luma
    // eob diagnostics: leafCount * 16 entries in leaf order.
    int txDepthSearch = 0;
    std::uint16_t* tuEobsY = nullptr;
    // P3-9b: optional per-leaf chosen luma tx depth (leafCount entries): the
    // 64x64 leaf search result (0/1/2); 16x16/8x8 leaves stay 0.
    int* txDepthOut = nullptr;
};

// P3-9a: emit one keyframe leaf's luma tx_size depth symbol (TX_MODE_SELECT)
// and update the per-mi transform-context bytes (write_selected_tx_size +
// set_txfm_ctxs, entropy_coding.c:4626-4672). The caller calls this after the
// luma mode/UV mode/filter-intra symbols and before the luma coefficients.
void emitKeyframeTxSize(KeyframeGridCtx& g, int miRow, int miCol, int size,
                        entropy::TxSize txSize, entropy::BlockSize bs, bool hasTop,
                        bool hasLeft) {
    const int n8 = size / 4;
    const int ctx = entropy::kfTxSizeContext(g.txfmAbove + miCol, g.txfmLeft + miRow,
                                             hasTop ? 1 : 0, hasLeft ? 1 : 0, bs);
    entropy::writeKfTxSize(g.w, g.fc, bs, txSize, ctx);
    entropy::setKfTxfmCtxs(txSize, n8, n8, g.txfmAbove + miCol, g.txfmLeft + miRow);
}

// P3-8b: above-right / bottom-left reference pixel counts the reference passes
// to build_intra_predictors for a leaf coded as PARTITION_NONE with one BxB
// transform (enc_intra_prediction.c:501-524 and 540-563). They mirror
// svt_aom_intra_has_top_right / svt_aom_intra_has_bottom_left
// (intra_prediction.c:705-761 and 967-1035) for sb_size 64, row_off =
// col_off = 0, ss_x = ss_y = 0. MAX_MIB_SIZE_LOG2 is 5 (definitions.h:357), so
// the has_tr/has_bl tables are indexed with a shift of 5 - bw_log2. The
// availability gates are tile-relative; the tables encode the reference Z-order
// (top-right/bottom-left pixels inside the current SB are available only when
// their block was coded earlier in the quadtree walk; pixels from the left SB
// are always already coded). The returned count is the number of reference
// pixels the predictor may read past the block edge.
int keyframeGridTopRightPx(int px, int py, int B, int tileX0, int tileY0, int tileX1,
                           int tileY1) {
    (void)tileX0;
    (void)tileY1;
    if (py <= tileY0) return 0;
    const int limit = tileX1;
    if (px + B >= limit) return 0;
    static const std::uint8_t kTr16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
    static const std::uint8_t kTr8[32] = {
        255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
        255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
    const int bwLog2 = (B == 16) ? 2 : 1;
    const int r = ((py / 4) & 15) >> bwLog2;
    const int c = ((px / 4) & 15) >> bwLog2;
    bool ok;
    if (r == 0) {
        ok = true;
    } else if (((c + 1) << bwLog2) >= 16) {
        ok = false;  // rightmost column of the superblock
    } else {
        const int idx = (r << (5 - bwLog2)) + c;
        const std::uint8_t* table = (B == 16) ? kTr16 : kTr8;
        ok = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
    }
    if (!ok) return 0;
    int avail = limit - (px + B);
    return avail > B ? B : avail;
}

int keyframeGridBottomLeftPx(int px, int py, int B, int tileX0, int tileY0, int tileX1,
                             int tileY1) {
    (void)tileY0;
    (void)tileX1;
    if (px <= tileX0) return 0;
    const int limit = tileY1;
    if (py + B >= limit) return 0;
    static const std::uint8_t kBl16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
    static const std::uint8_t kBl8[32] = {
        84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
        84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};
    const int bwLog2 = (B == 16) ? 2 : 1;
    const int r = ((py / 4) & 15) >> bwLog2;
    const int c = ((px / 4) & 15) >> bwLog2;
    bool ok;
    if (c == 0) {
        // Leftmost column of the SB (not the tile): bottom-left pixels fall in
        // the already-coded left SB when the block is not on the SB bottom row.
        ok = (((r << bwLog2) + (B / 4)) < 16);
    } else if (((r + 1) << bwLog2) >= 16) {
        ok = false;  // bottom row of the superblock and not its left column
    } else {
        const int idx = (r << (5 - bwLog2)) + c;
        const std::uint8_t* table = (B == 16) ? kBl16 : kBl8;
        ok = ((table[idx / 8] >> (idx % 8)) & 1) != 0;
    }
    if (!ok) return 0;
    int avail = limit - (py + B);
    return avail > B ? B : avail;
}

// P3-7a: keyframe intra TXT setup. Allintra ENC_MR selects txt_level = 2
// (enc_mode_config.c:10058-10069; ENC_MR = -1 <= ENC_M3: txt enabled, all
// intra groups MAX_TX_TYPE_GROUP, satd_early_exit_th_intra 20,
// satd_th_q_weight 1, txt_rate_cost_th 250). The qp-based threshold scaling
// is off at ENC_MR (enc_handle.c:3768-3781), so the intra SATD early exit is
// the fixed 20%. The keyframe full lambda is rdliteLambda (the reference
// 8-bit KEY_FRAME RD multiplier: 29,748 at qindex 100). reduced_tx_set = 1
// and is_inter = 0 give the DTT4_IDTX set {DCT_DCT, ADST_DCT, DCT_ADST,
// ADST_ADST, IDTX}. qindex == 0 emits no tx-type symbol (av1_write_tx_type
// gate), so q0/lossless leaves stay DCT_DCT.
void initKeyframeTxt(KeyframeGridCtx& g) {
    if (g.qindex <= 0) return;
    g.txtTables = std::make_unique<InterRateTables>();
    buildDefaultInterRateTables(g.txtTables.get(), g.qindex, 0);
    g.txtLambda = rdliteLambda(g.qindex);
    auto fcTmp = std::make_unique<entropy::EcFrameContext>();
    entropy::initDefaultEcFrameContext(fcTmp.get(), g.qindex);
    std::int32_t costs[2] = {0, 0};
    l16_rdo::getSyntaxRateFromCdf(costs, fcTmp->filter_intra_cdfs[entropy::BLOCK_8X8], nullptr);
    g.filterIntraCost8 = costs[0];
    g.filterIntraOnCost8 = costs[1];
    std::int32_t costs16[2] = {0, 0};
    l16_rdo::getSyntaxRateFromCdf(costs16, fcTmp->filter_intra_cdfs[entropy::BLOCK_16X16],
                                  nullptr);
    g.filterIntraCost16 = costs16[0];
    g.filterIntraOnCost16 = costs16[1];
    std::int32_t modeCosts[5] = {0, 0, 0, 0, 0};
    l16_rdo::getSyntaxRateFromCdf(modeCosts, fcTmp->filter_intra_mode_cdf, nullptr);
    for (int i = 0; i < 5; ++i) g.filterIntraModeCost[i] = modeCosts[i];
}

template <int B>
void intraTxtTransform(const std::int16_t* residual, std::int32_t* coeff,
                       std::int32_t* qc, std::int32_t* dq, std::uint16_t* eob,
                       const transforms::QuantTables& qt, const std::int16_t* scan,
                       transforms::TxType tt) {
    if constexpr (B == 16) {
        transforms::fwdTxfm2d16x16(residual, coeff, 16, tt);
        transforms::quantizeFp16x16(coeff, qt, scan, qc, dq, eob);
    } else if constexpr (B == 8) {
        transforms::fwdTxfm2d8x8(residual, coeff, 8, tt);
        transforms::quantizeFp8x8(coeff, qt, scan, qc, dq, eob);
    } else {
        // P3-9c: TX_4X4 (16x16 depth 2 / 8x8 depth 1 TUs).
        transforms::fwdTxfm2d4x4(residual, coeff, 4, tt);
        transforms::quantizeFp4x4(coeff, qt, scan, qc, dq, eob);
    }
}

// P3-7a: the reference tx_type_search (product_coding_loop.c:4534-5037) for
// one keyframe-intra luma TU at tx_depth 0. Under reduced_tx_set = 1 the
// intra DTT4_IDTX set is walked in the reference group order: DCT_DCT, then
// ADST_ADST (group 2), ADST_DCT and DCT_ADST (group 3), then IDTX (group 4;
// FLIPADST_FLIPADST is filtered out by av1_ext_tx_used). The pinned build's
// allintra ENC_MR settings are txt_level 2: rate gate 250 against dct_dct_cost,
// 20% intra SATD early exit (satd_th_q_weight 1, qp scaling off), no
// non-DCT type with eob 0, strict RDCOST. MD stage 3 has spatial SSE enabled
// (spatial_sse_full_loop_level 3, enc_mode_config.c:10108), so the reference
// takes the reconstruction-SSE arm: distance = spatial SSE << 4, and the rate
// is txb_estimate_coeff_bits (which includes the tx-type symbol estimate;
// av1_txt_rate_est is the separate pre-transform gate). The coefficient-bit
// estimate uses the frame-start default rate tables (mds_fast_coeff_est_level
// 1, subres step 0) and the keyframe full lambda. The tx-type table is the
// reference's: for TX_8X8 with reduced_tx_set = 1 the DTT4_IDTX row is not
// populated by estimate_syntax_rate (use_intra_ext_tx_for_txsize[2][TX_8X8]
// is 0, md_rate_estimation.h:145-149), so its tx-type estimate is 0 exactly
// as in the reference. Chroma has no TXT and no tx-type symbol (UV_DC_PRED
// derives DCT_DCT).
template <int B>
transforms::TxType chooseIntraLumaTxt(const KeyframeGridCtx& g, int px, int py,
                                      const std::int16_t* residual, const std::uint8_t* pred,
                                      std::int32_t* qcOut, std::int32_t* dqOut,
                                      std::uint16_t* eobOut, int lumaMode = 0,
                                      int filterIntraMode = 5,
                                      std::uint64_t* coeffBitsOut = nullptr,
                                      std::uint64_t* sseOut = nullptr) {
    constexpr int N = B * B;
    const entropy::TxSize txSize = (B == 16)   ? entropy::TX_16X16
                                   : (B == 8)  ? entropy::TX_8X8
                                               : entropy::TX_4X4;
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const int txSet = entropy::getExtTxSet(txSize, 0, 1);
    const int sqr = static_cast<int>(entropy::txsizeSqrMap[txSize]);
    // P3-8g: a filter-intra candidate's tx-type CDF row is the mapped intra
    // direction (common_utils.c:33), while its luma mode symbol stays DC_PRED.
    const int intraDir = (filterIntraMode != 5)
                             ? static_cast<int>(l16_rdo::fimodeToIntradir[filterIntraMode])
                             : lumaMode;
    const std::int32_t* txRates = me.intraTxTypeFacBits[txSet][sqr][intraDir];
    const std::uint32_t lambda = g.txtLambda;
    const std::int16_t* scan = (B == 16) ? g.lscan16 : (B == 8) ? g.uscan8 : g.lscan4;
    // tx_type_group order for DTT4_IDTX: DCT_DCT, ADST_ADST, ADST_DCT,
    // DCT_ADST, IDTX (definitions.h:1056-1069 minus the unused groups).
    static const int kCand[5] = {0, 3, 1, 2, 9};
    std::uint64_t bestCost = ~0ULL;
    std::uint64_t dctCost = ~0ULL;
    int bestSatd = 2147483647;
    std::uint16_t bestEob = 0;
    transforms::TxType bestType = transforms::TxType::DCT_DCT;
    std::uint64_t bestCoeffBits = 0;
    std::uint64_t bestSse = 0;
    std::int32_t bestQc[256] = {0};
    std::int32_t bestDq[256] = {0};
    std::uint8_t levels[TX_PAD_2D];
    std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
    for (int ci = 0; ci < 5; ++ci) {
        const int tti = kCand[ci];
        const transforms::TxType tt = static_cast<transforms::TxType>(tti);
        if (tti != 0) {
            const std::uint64_t gate =
                static_cast<std::uint64_t>(
                    RDCOST(static_cast<std::int64_t>(lambda),
                           static_cast<std::int64_t>(txRates[tti]), 0)) *
                1000u;
            if (gate > dctCost * 250u) continue;
        }
        std::int32_t cb[256] = {0}, qc[256] = {0}, dq[256] = {0};
        std::uint16_t eob = 0;
        intraTxtTransform<B>(residual, cb, qc, dq, &eob, g.qt, scan, tt);
        const std::int32_t satd = l16_rdo::satd(cb, N);
        if (satd < bestSatd) {
            bestSatd = satd;
        } else if ((satd - bestSatd) * 100 > bestSatd * 20) {
            continue;
        }
        if (eob == 0 && tti != 0) continue;
        std::uint64_t sse = 0;
        if (eob > 0) {
            std::uint8_t blk[256] = {0};
            for (int i = 0; i < N; ++i) blk[i] = pred[i];
            if constexpr (B == 16)
                transforms::invTxfm2dAdd16x16(dq, blk, 16, tt);
            else if constexpr (B == 8)
                transforms::invTxfm2dAdd8x8(dq, blk, 8, tt);
            else
                transforms::invTxfm2dAdd4x4(dq, blk, 4, tt);
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x) {
                    const int d = static_cast<int>(blk[y * B + x]) -
                                  static_cast<int>(g.srcY->at(px + x, py + y));
                    sse += static_cast<std::uint64_t>(d * d);
                }
        } else {
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x) {
                    const int d = static_cast<int>(pred[y * B + x]) -
                                  static_cast<int>(g.srcY->at(px + x, py + y));
                    sse += static_cast<std::uint64_t>(d * d);
                }
        }
        const std::uint64_t dist = sse << 4;
        const std::uint64_t earlyCost = static_cast<std::uint64_t>(
            RDCOST(static_cast<std::int64_t>(lambda), 0, static_cast<std::int64_t>(dist)));
        if (earlyCost > bestCost) continue;
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = static_cast<std::int32_t>(lumaMode);
        tc.filterIntraMode = filterIntraMode;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            reinterpret_cast<const std::uint8_t*>(qc), nullptr, nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = eob;
        tin.cbEob = 0;
        tin.crEob = 0;
        tin.txSize = static_cast<std::int32_t>(txSize);
        tin.txSizeUv = 0;
        tin.txType = tti;
        tin.txTypeUv = 0;
        tin.componentType = l16_rdo::kComponentLuma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(tout.y),
            static_cast<std::int64_t>(dist)));
        if (cost < bestCost) {
            bestCost = cost;
            bestType = tt;
            bestEob = eob;
            bestCoeffBits = tout.y;
            bestSse = sse;
            std::memcpy(bestQc, qc, static_cast<std::size_t>(N) * sizeof(std::int32_t));
            std::memcpy(bestDq, dq, static_cast<std::size_t>(N) * sizeof(std::int32_t));
            if (tti == 0) dctCost = cost;
        }
    }
    std::memcpy(qcOut, bestQc, static_cast<std::size_t>(N) * sizeof(std::int32_t));
    std::memcpy(dqOut, bestDq, static_cast<std::size_t>(N) * sizeof(std::int32_t));
    *eobOut = bestEob;
    if (coeffBitsOut) *coeffBitsOut = bestCoeffBits;
    if (sseOut) *sseOut = bestSse;
    return bestType;
}

// P3-8a/P3-8b: intra luma mode search for the 8-bit keyframe 8x8 and 16x16
// lossy leaves. The
// reference keyframe mode decision walks the 13 luma modes, with the seven
// angle deltas for the directional modes (V_PRED..D67_PRED) because the
// block is at least 8x8 (writeKfLumaMode emits the angle symbol for
// directional modes at BLOCK_8X8+), then injects the filter-intra candidates
// (inject_filter_intra_candidates: FILTER_DC..FILTER_PAETH, luma mode DC_PRED,
// angle 0). Each candidate builds the predictor from the reconstructed
// neighbours and their modes, then runs the P3-7a TXT search for the luma TU.
// The RD cost is the reference-shaped luma cost: RDCOST(keyframe lambda, mode
// symbol + angle-delta symbol + filter-intra flag/mode symbols + coefficient/
// tx-type bits, reconstruction SSE << 4). Chroma (UV_DC_PRED) and its rate are
// identical for every luma candidate, so they do not affect the luma choice.
// Ties keep the first candidate in reference order (regular modes, then
// filter-intra modes 0..4; strict <).
template <int B>
struct IntraModeChoice {
    int mode = 0;
    int angle = 0;
    int filterIntra = 5;  // 0..4 = filter-intra mode, 5 = FILTER_INTRA_MODES
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    std::int32_t qc[B * B] = {0};
    std::int32_t dq[B * B] = {0};
    std::uint16_t eob = 0;
    // P3-9c: the chosen candidate's coefficient/tx-type bits and reconstruction
    // SSE (depth-0 whole-block transform), reused as the depth-0 arm.
    std::uint64_t coeffBits = 0;
    std::uint64_t sse = 0;
    std::uint8_t pred[B * B] = {0};
};

template <int B>
void chooseIntraLumaMode(const KeyframeGridCtx& g, int px, int py, bool hasTop, bool hasLeft,
                         const std::uint8_t* above, int nTopPx, const std::uint8_t* left,
                         int nLeftPx, std::uint8_t aboveLeft, int aboveMode, int leftMode,
                         IntraModeChoice<B>* out) {
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const std::uint32_t lambda = g.txtLambda;
    int topCtx = 0, leftCtx = 0;
    entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                           &leftCtx);
    const int kDirFirst = static_cast<int>(intra::V_PRED);
    const int kDirLast = static_cast<int>(intra::D67_PRED);
    const int kMaxDelta = 3;
    const int topRightPx =
        keyframeGridTopRightPx(px, py, B, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    const int bottomLeftPx =
        keyframeGridBottomLeftPx(px, py, B, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    std::uint64_t bestCost = ~0ULL;
    IntraModeChoice<B> best;
    bool haveBest = false;
    for (int mode = static_cast<int>(intra::DC_PRED);
         mode <= static_cast<int>(intra::PAETH_PRED); ++mode) {
        const bool directional = (mode >= kDirFirst && mode <= kDirLast);
        const int deltaCount = directional ? (2 * kMaxDelta + 1) : 1;
        for (int dc = 0; dc < deltaCount; ++dc) {
            const int delta = directional ? (dc - kMaxDelta) : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint8_t pred[B * B] = {0};
            intra::buildIntraPredictors(pred, B, mode, delta, B, B, aboveLeft, above, nTopPx,
                                        topRightPx, left, nLeftPx, bottomLeftPx, nctx);
            std::int16_t residual[B * B] = {0};
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    residual[y * B + x] = static_cast<std::int16_t>(
                        g.srcY->at(px + x, py + y) - pred[y * B + x]);
            std::int32_t qc[B * B] = {0}, dq[B * B] = {0};
            std::uint16_t eob = 0;
            std::uint64_t coeffBits = 0, sse = 0;
            const transforms::TxType tt = chooseIntraLumaTxt<B>(
                g, px, py, residual, pred, qc, dq, &eob, mode, 5, &coeffBits, &sse);
            std::uint64_t rate = static_cast<std::uint64_t>(me.yModeFacBits[topCtx][leftCtx][mode]) +
                                 coeffBits;
            if (directional) {
                rate += static_cast<std::uint64_t>(
                    me.angleDeltaFacBits[mode - kDirFirst][delta + kMaxDelta]);
            }
            if (mode == static_cast<int>(intra::DC_PRED)) {
                rate += static_cast<std::uint64_t>(B == 16 ? g.filterIntraCost16
                                                           : g.filterIntraCost8);
            }
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = mode;
                best.angle = delta;
                best.txType = tt;
                best.eob = eob;
                best.coeffBits = coeffBits;
                best.sse = sse;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    // P3-8g: filter-intra candidates (inject_filter_intra_candidates,
    // mode_decision.c:3298-3345). allintra ENC_MR sets filter_intra_level = 1
    // (enc_mode_config.c:8871-8882), so set_filter_intra_ctrls (:6305-6324)
    // admits FILTER_DC..FILTER_PAETH and the SPS carries filter_intra_level = 1.
    // Each candidate keeps luma mode DC_PRED / angle 0, uses the FI predictor
    // from the same reconstructed edges, and runs the same TXT search with the
    // mapped tx-type row (fimode_to_intradir, common_utils.c:33). Its rate is
    // the DC luma-mode symbol plus the flag=1 symbol and the filter-mode
    // symbol; the flag=0 cost already paid by regular DC is not charged.
    const entropy::BlockSize fiBsize =
        (B == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
    if (entropy::filterIntraAllowed(1, fiBsize, 0,
                                    static_cast<std::uint32_t>(intra::DC_PRED))) {
        for (int fi = 0; fi < 5; ++fi) {
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint8_t pred[B * B] = {0};
            intra::buildIntraPredictors(pred, B, intra::DC_PRED, 0, B, B, aboveLeft, above,
                                        nTopPx, topRightPx, left, nLeftPx, bottomLeftPx, nctx,
                                        fi);
            std::int16_t residual[B * B] = {0};
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    residual[y * B + x] = static_cast<std::int16_t>(
                        g.srcY->at(px + x, py + y) - pred[y * B + x]);
            std::int32_t qc[B * B] = {0}, dq[B * B] = {0};
            std::uint16_t eob = 0;
            std::uint64_t coeffBits = 0, sse = 0;
            const transforms::TxType tt = chooseIntraLumaTxt<B>(
                g, px, py, residual, pred, qc, dq, &eob,
                static_cast<int>(intra::DC_PRED), fi, &coeffBits, &sse);
            const std::uint64_t rate =
                static_cast<std::uint64_t>(
                    me.yModeFacBits[topCtx][leftCtx][static_cast<int>(intra::DC_PRED)]) +
                coeffBits +
                static_cast<std::uint64_t>(B == 16 ? g.filterIntraOnCost16
                                                   : g.filterIntraOnCost8) +
                static_cast<std::uint64_t>(g.filterIntraModeCost[fi]);
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = static_cast<int>(intra::DC_PRED);
                best.angle = 0;
                best.filterIntra = fi;
                best.txType = tt;
                best.eob = eob;
                best.coeffBits = coeffBits;
                best.sse = sse;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    *out = best;
}

// P3-9c: 16x16 / 8x8 keyframe leaf luma transform-depth search.
// Reference shape: perform_tx_partitioning (product_coding_loop.c:5222-5371)
// for a full 16x16 block (depths 0..2: TX_16X16 / four TX_8X8 / sixteen
// TX_4X4) or 8x8 block (depths 0..1: TX_8X8 / four TX_4X4), get_end_tx_depth
// (product_coding_loop.c:4059-4071: 2 for 16x16, 1 for 8x8; every 16x16/8x8
// keyframe leaf is fully inside the frame by the geometry rule). Per-TU intra
// prediction for depth > 0 uses the reconstructed samples of earlier TUs and
// block-level above/left neighbour modes for the intra edge-filter type. TXT
// per TU: TX_16X16/TX_8X8/TX_4X4 all use the DTT4_IDTX intra set under
// reduced_tx_set = 1; for TX_8X8 and TX_4X4 the estimate_syntax_rate tx-type
// row is zero in the pinned reference (use_intra_ext_tx_for_txsize), exactly
// as P3-7a documents for TX_8X8. RD cost: RDCOST(lambda, coeffBits +
// me.txSizeFacBits[cat][ctx][depth], sse << 4), prev_depth_coeff_exit_th = 1,
// strict <.
static const std::uint8_t kKfHasTr16x16[8] = {255, 85, 119, 85, 127, 85, 119, 85};
static const std::uint8_t kKfHasBl16x16[8] = {84, 16, 84, 0, 84, 16, 84, 0};
static const std::uint8_t kKfHasTr8x8[32] = {
    255, 255, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85,
    255, 127, 85, 85, 119, 119, 85, 85, 127, 127, 85, 85, 119, 119, 85, 85};
static const std::uint8_t kKfHasBl8x8[32] = {
    84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0,
    84, 85, 16, 17, 84, 85, 0, 1, 84, 85, 16, 17, 84, 85, 0, 0};

// libaom has_top_right (reconintra.c:196-250) for sb_size 64, bsize 16x16 or
// 8x8, PARTITION_NONE, luma. Returns the top-right pixel count (0 or clamped
// to the frame right edge).
template <int B>
int keyframeTuTopRightPx(int T, int tx, int ty, int px, int py, bool hasTop, int W,
                         int tileX1) {
    const int x0 = px + tx;
    const bool haveTop = (ty > 0) || hasTop;
    const bool rightAvailable = (x0 + T) < tileX1;
    if (!haveTop || !rightAvailable) return 0;
    const int colOff = tx / 4;
    const int txw = T / 4;
    constexpr int kUnit = B / 4;
    constexpr int kBwLog2 = (B == 16) ? 2 : 1;
    bool hasTr = false;
    if (ty > 0) {
        hasTr = (colOff + txw) < kUnit;
    } else if ((colOff + txw) < kUnit) {
        hasTr = true;
    } else {
        const int blkRow = ((py / 4) & 15) >> kBwLog2;
        const int blkCol = ((px / 4) & 15) >> kBwLog2;
        if (blkRow == 0) {
            hasTr = true;
        } else if (((blkCol + 1) << kBwLog2) >= 16) {
            hasTr = false;
        } else {
            const int idx = (blkRow << (5 - kBwLog2)) + blkCol;
            const std::uint8_t* tab = (B == 16) ? kKfHasTr16x16 : kKfHasTr8x8;
            hasTr = ((tab[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    if (!hasTr) return 0;
    int xr = W - (x0 + T);
    if (xr < 0) xr = 0;
    if (xr > T) xr = T;
    return xr;
}

// libaom has_bottom_left (reconintra.c:381-448) for the same configuration.
template <int B>
int keyframeTuBottomLeftPx(int T, int tx, int ty, int px, int py, bool hasLeft, int H,
                           int tileY1) {
    const int y0 = py + ty;
    const bool haveLeft = (tx > 0) || hasLeft;
    const bool bottomAvailable = ((y0 + T) < H) && ((y0 + T) < tileY1);
    if (!bottomAvailable || !haveLeft) return 0;
    if (tx > 0) return 0;
    const int rowOff = ty / 4;
    const int txh = T / 4;
    constexpr int kUnit = B / 4;
    constexpr int kBwLog2 = (B == 16) ? 2 : 1;
    bool hasBl = false;
    if (rowOff + txh < kUnit) {
        hasBl = true;
    } else {
        const int blkRow = ((py / 4) & 15) >> kBwLog2;
        const int blkCol = ((px / 4) & 15) >> kBwLog2;
        if (blkCol == 0) {
            const int rowOffInSb = (blkRow << kBwLog2) + rowOff;
            hasBl = (rowOffInSb + txh) < 16;
        } else if (((blkRow + 1) << kBwLog2) >= 16) {
            hasBl = false;
        } else {
            const int idx = (blkRow << (5 - kBwLog2)) + blkCol;
            const std::uint8_t* tab = (B == 16) ? kKfHasBl16x16 : kKfHasBl8x8;
            hasBl = ((tab[idx / 8] >> (idx % 8)) & 1) != 0;
        }
    }
    if (!hasBl) return 0;
    int yd = H - (y0 + T);
    if (yd < 0) yd = 0;
    if (yd > T) yd = T;
    return yd;
}

template <int B>
struct LumaTxChoiceT {
    int txDepth = 0;
    int tuCount = 1;
    int tuSize = B;
    transforms::TxType txType[16] = {};
    // qc/dq: depth 0 = the whole block (tu 0, T = B); depth 1/2 = per-TU
    // compact arrays in raster order at tu * T * T. All depths fit in B * B.
    std::int32_t qc[B * B] = {0};
    std::int32_t dq[B * B] = {0};
    std::uint16_t eob[16] = {};
    std::uint8_t recon[B * B] = {0};
};

template <int B>
void buildLumaTxDepth0(const IntraModeChoice<B>& c, LumaTxChoiceT<B>* out) {
    LumaTxChoiceT<B> r;
    r.txDepth = 0;
    r.tuCount = 1;
    r.tuSize = B;
    r.txType[0] = c.txType;
    r.eob[0] = c.eob;
    std::memcpy(r.qc, c.qc, sizeof(c.qc));
    std::memcpy(r.dq, c.dq, sizeof(c.dq));
    std::uint8_t blk[B * B] = {0};
    for (int i = 0; i < B * B; ++i) blk[i] = c.pred[i];
    if (c.eob > 0) {
        if constexpr (B == 16)
            transforms::invTxfm2dAdd16x16(c.dq, blk, 16, c.txType);
        else
            transforms::invTxfm2dAdd8x8(c.dq, blk, 8, c.txType);
    }
    std::memcpy(r.recon, blk, sizeof(blk));
    *out = r;
}

template <int B>
void keyframeLumaTxSearchT(const KeyframeGridCtx& g, int px, int py, bool hasTop,
                           bool hasLeft, int aboveMode, int leftMode, int txCtx,
                           const IntraModeChoice<B>& luma, LumaTxChoiceT<B>* out) {
    constexpr int kMaxDepth = (B == 16) ? 2 : 1;
    constexpr int kCat = (B == 16) ? 1 : 0;
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const std::uint32_t lambda = g.txtLambda;
    const int mode = luma.mode;
    const int angle = luma.angle;
    const int fi = luma.filterIntra;  // 0..4, or 5 = FILTER_INTRA_MODES
    LumaTxChoiceT<B> best;
    buildLumaTxDepth0<B>(luma, &best);
    const std::uint64_t txBits0 =
        static_cast<std::uint64_t>(me.txSizeFacBits[kCat][txCtx][0]);
    std::uint64_t bestCost = static_cast<std::uint64_t>(RDCOST(
        static_cast<std::int64_t>(lambda),
        static_cast<std::int64_t>(luma.coeffBits + txBits0),
        static_cast<std::int64_t>(luma.sse << 4)));
    int bestCoeffCount = static_cast<int>(best.eob[0]);
    for (int depth = 1; depth <= kMaxDepth; ++depth) {
        if (bestCoeffCount < 1) continue;  // prev_depth_coeff_exit_th = 1
        const int T = B >> depth;
        const int per = T * T;
        const int nT = B / T;
        const int tuCount = nT * nT;
        std::int32_t qc[B * B] = {0};
        std::int32_t dq[B * B] = {0};
        std::uint8_t recon[B * B] = {0};
        std::uint16_t eob[16] = {0};
        transforms::TxType tts[16] = {};
        std::uint64_t coeffBitsTotal = 0;
        std::uint64_t sseTotal = 0;
        int tu = 0;
        for (int ty = 0; ty < B; ty += T) {
            for (int tx = 0; tx < B; tx += T, ++tu) {
                const int x0 = px + tx;
                const int y0 = py + ty;
                const bool up = (ty > 0) || hasTop;
                const bool lf = (tx > 0) || hasLeft;
                const int nTop = up ? T : 0;
                const int nLeft = lf ? T : 0;
                const int nTR =
                    keyframeTuTopRightPx<B>(T, tx, ty, px, py, hasTop, g.W, g.tileX1);
                const int nBL =
                    keyframeTuBottomLeftPx<B>(T, tx, ty, px, py, hasLeft, g.H, g.tileY1);
                std::uint8_t aboveT[16] = {0};
                std::uint8_t leftT[16] = {0};
                auto pixAt = [&](int X, int Y) -> std::uint8_t {
                    if (X >= px && X < px + B && Y >= py && Y < py + B)
                        return recon[static_cast<std::size_t>(Y - py) * B + (X - px)];
                    return g.reconY->at(X, Y);
                };
                for (int i = 0; i < nTop; ++i) aboveT[i] = pixAt(x0 + i, y0 - 1);
                for (int i = 0; i < nTR; ++i)
                    aboveT[T + i] = pixAt(x0 + T + i, y0 - 1);
                for (int i = 0; i < nLeft; ++i) leftT[i] = pixAt(x0 - 1, y0 + i);
                for (int i = 0; i < nBL; ++i)
                    leftT[T + i] = pixAt(x0 - 1, y0 + T + i);
                const std::uint8_t al = (nTop > 0 && nLeft > 0) ? pixAt(x0 - 1, y0 - 1) : 0;
                // Edge-filter type uses the block-level above/left neighbour
                // modes for every TU (libaom get_intra_edge_filter_type).
                intra::NeighborContext nctx;
                nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
                nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
                std::uint8_t predT[64] = {0};
                intra::buildIntraPredictors(predT, T, mode, angle, T, T, al, aboveT, nTop,
                                            nTR, leftT, nLeft, nBL, nctx,
                                            (fi != 5) ? fi : -1);
                std::int16_t resT[64] = {0};
                for (int yy = 0; yy < T; ++yy)
                    for (int xx = 0; xx < T; ++xx)
                        resT[yy * T + xx] = static_cast<std::int16_t>(
                            static_cast<int>(g.srcY->at(x0 + xx, y0 + yy)) -
                            static_cast<int>(predT[yy * T + xx]));
                std::int32_t tqc[64] = {0};
                std::int32_t tdq[64] = {0};
                std::uint16_t teob = 0;
                transforms::TxType ttype = transforms::TxType::DCT_DCT;
                std::uint64_t cbits = 0, tsse = 0;
                if (T == 8)
                    ttype = chooseIntraLumaTxt<8>(g, x0, y0, resT, predT, tqc, tdq, &teob,
                                                  mode, fi, &cbits, &tsse);
                else
                    ttype = chooseIntraLumaTxt<4>(g, x0, y0, resT, predT, tqc, tdq, &teob,
                                                  mode, fi, &cbits, &tsse);
                std::uint8_t blk[64] = {0};
                for (int i = 0; i < per; ++i) blk[i] = predT[i];
                if (teob > 0) {
                    if (T == 8)
                        transforms::invTxfm2dAdd8x8(tdq, blk, 8, ttype);
                    else
                        transforms::invTxfm2dAdd4x4(tdq, blk, 4, ttype);
                }
                for (int i = 0; i < per; ++i) {
                    qc[static_cast<std::size_t>(tu) * per + i] = tqc[i];
                    dq[static_cast<std::size_t>(tu) * per + i] = tdq[i];
                }
                for (int yy = 0; yy < T; ++yy)
                    std::memcpy(&recon[static_cast<std::size_t>(ty + yy) * B + tx],
                                &blk[yy * T], static_cast<std::size_t>(T));
                eob[tu] = teob;
                tts[tu] = ttype;
                coeffBitsTotal += cbits;
                sseTotal += tsse;
            }
        }
        const std::uint64_t txBits =
            static_cast<std::uint64_t>(me.txSizeFacBits[kCat][txCtx][depth]);
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(coeffBitsTotal + txBits),
            static_cast<std::int64_t>(sseTotal << 4)));
        if (cost < bestCost) {
            bestCost = cost;
            LumaTxChoiceT<B> cand;
            cand.txDepth = depth;
            cand.tuCount = tuCount;
            cand.tuSize = T;
            for (int t = 0; t < tuCount; ++t) cand.txType[t] = tts[t];
            std::memcpy(cand.qc, qc, sizeof(qc));
            std::memcpy(cand.dq, dq, sizeof(dq));
            std::memcpy(cand.eob, eob, sizeof(eob));
            std::memcpy(cand.recon, recon, sizeof(recon));
            best = cand;
            bestCoeffCount = 0;
            for (int t = 0; t < tuCount; ++t)
                bestCoeffCount += static_cast<int>(eob[t]);
        }
    }
    *out = best;
}

// P3-7b: HBD keyframe intra TXT. Same reference controls as P3-7a (allintra
// ENC_MR txt_level 2, DTT4_IDTX set and group order, rate gate 250, fixed 20%
// intra SATD early exit, non-DCT eob 0 rejected, early distortion prune,
// strict RDCOST), but on the high-bit-depth chain: highbdFwdTxfmHb with the
// chosen tx type, quantizeFpHb, invTxfm2dAddHb for the HBD reconstruction SSE
// (<< 4), and the HBD full lambda full_lambda_md[1] (the 10-bit KEY_FRAME RD
// multiplier times 16; see keyframeHbdLambda). The rate tables are the same
// frame-start default keyframe tables, and the reference TX_8X8 reduced
// DTT4_IDTX rate row is still 0.
template <int B>
void intraTxtTransformHb(std::int16_t* residual, std::int32_t* coeff,
                         std::int32_t* qc, std::int32_t* dq, std::uint16_t* eob,
                         const transforms::QuantTables& qt, const std::int16_t* scan,
                         transforms::TxType tt, int bd) {
    transforms::TxfmParamHb tp{};
    tp.txType = tt;
    tp.txSize = (B == 16) ? transforms::TxSize::TX_16X16 : transforms::TxSize::TX_8X8;
    tp.lossless = 0;
    tp.bd = bd;
    tp.isHbd = 1;
    tp.eob = 0;
    transforms::highbdFwdTxfmHb(residual, coeff, B, tp);
    transforms::quantizeFpHb(coeff, qt, scan, B * B, 0, qc, dq, eob);
}

template <int B>
std::uint64_t intraTxtReconHb(const std::int32_t* dq, const std::uint16_t* pred,
                              const std::uint16_t* srcY, int srcStride, int px, int py,
                              transforms::TxType tt, int bd) {
    constexpr int N = B * B;
    std::uint16_t blk[256] = {0};
    for (int i = 0; i < N; ++i) blk[i] = pred[i];
    transforms::invTxfm2dAddHb(dq, blk, B,
                               (B == 16) ? transforms::TxSize::TX_16X16
                                         : transforms::TxSize::TX_8X8,
                               tt, bd);
    std::uint64_t sse = 0;
    for (int y = 0; y < B; ++y)
        for (int x = 0; x < B; ++x) {
            const int d = static_cast<int>(blk[y * B + x]) -
                          static_cast<int>(srcY[(std::size_t)(py + y) * srcStride + px + x]);
            sse += static_cast<std::uint64_t>(d * d);
        }
    return sse;
}

template <int B>
transforms::TxType chooseIntraLumaTxtHb(const l16_rdo::MdRateEstimationContext& me,
                                        std::uint32_t lambda,
                                        const transforms::QuantTables& qt,
                                        const std::int16_t* scan,
                                        std::int16_t* residual,
                                        const std::uint16_t* pred,
                                        const std::uint16_t* srcY, int srcStride,
                                        int px, int py, int bd,
                                        std::int32_t* qcOut, std::int32_t* dqOut,
                                        std::uint16_t* eobOut, int lumaMode = 0,
                                        int filterIntraMode = 5,
                                        std::uint64_t* coeffBitsOut = nullptr,
                                        std::uint64_t* sseOut = nullptr) {
    constexpr int N = B * B;
    const entropy::TxSize txSize = (B == 16) ? entropy::TX_16X16 : entropy::TX_8X8;
    const int txSet = entropy::getExtTxSet(txSize, 0, 1);
    const int sqr = static_cast<int>(entropy::txsizeSqrMap[txSize]);
    // P3-8h: FI candidates use the mapped intra direction for the tx-type CDF
    // row while the luma mode symbol stays DC_PRED (common_utils.c:33).
    const int intraDir = (filterIntraMode != 5)
                             ? static_cast<int>(l16_rdo::fimodeToIntradir[filterIntraMode])
                             : lumaMode;
    const std::int32_t* txRates = me.intraTxTypeFacBits[txSet][sqr][intraDir];
    static const int kCand[5] = {0, 3, 1, 2, 9};
    std::uint64_t bestCost = ~0ULL;
    std::uint64_t dctCost = ~0ULL;
    int bestSatd = 2147483647;
    std::uint16_t bestEob = 0;
    transforms::TxType bestType = transforms::TxType::DCT_DCT;
    std::uint64_t bestCoeffBits = 0;
    std::uint64_t bestSse = 0;
    std::int32_t bestQc[256] = {0};
    std::int32_t bestDq[256] = {0};
    std::uint8_t levels[TX_PAD_2D];
    std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
    for (int ci = 0; ci < 5; ++ci) {
        const int tti = kCand[ci];
        const transforms::TxType tt = static_cast<transforms::TxType>(tti);
        if (tti != 0) {
            const std::uint64_t gate =
                static_cast<std::uint64_t>(
                    RDCOST(static_cast<std::int64_t>(lambda),
                           static_cast<std::int64_t>(txRates[tti]), 0)) *
                1000u;
            if (gate > dctCost * 250u) continue;
        }
        std::int32_t cb[256] = {0}, qc[256] = {0}, dq[256] = {0};
        std::uint16_t eob = 0;
        intraTxtTransformHb<B>(residual, cb, qc, dq, &eob, qt, scan, tt, bd);
        const std::int32_t satd = l16_rdo::satd(cb, N);
        if (satd < bestSatd) {
            bestSatd = satd;
        } else if ((satd - bestSatd) * 100 > bestSatd * 20) {
            continue;
        }
        if (eob == 0 && tti != 0) continue;
        std::uint64_t sse = 0;
        if (eob > 0) {
            sse = intraTxtReconHb<B>(dq, pred, srcY, srcStride, px, py, tt, bd);
        } else {
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x) {
                    const int d = static_cast<int>(pred[y * B + x]) -
                                  static_cast<int>(
                                      srcY[(std::size_t)(py + y) * srcStride + px + x]);
                    sse += static_cast<std::uint64_t>(d * d);
                }
        }
        const std::uint64_t dist = sse << 4;
        const std::uint64_t earlyCost = static_cast<std::uint64_t>(
            RDCOST(static_cast<std::int64_t>(lambda), 0, static_cast<std::int64_t>(dist)));
        if (earlyCost > bestCost) continue;
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = static_cast<std::int32_t>(lumaMode);
        tc.filterIntraMode = filterIntraMode;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            reinterpret_cast<const std::uint8_t*>(qc), nullptr, nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = eob;
        tin.cbEob = 0;
        tin.crEob = 0;
        tin.txSize = static_cast<std::int32_t>(txSize);
        tin.txSizeUv = 0;
        tin.txType = tti;
        tin.txTypeUv = 0;
        tin.componentType = l16_rdo::kComponentLuma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(tout.y),
            static_cast<std::int64_t>(dist)));
        if (cost < bestCost) {
            bestCost = cost;
            bestType = tt;
            bestEob = eob;
            bestCoeffBits = tout.y;
            bestSse = sse;
            std::memcpy(bestQc, qc, static_cast<std::size_t>(N) * sizeof(std::int32_t));
            std::memcpy(bestDq, dq, static_cast<std::size_t>(N) * sizeof(std::int32_t));
            if (tti == 0) dctCost = cost;
        }
    }
    std::memcpy(qcOut, bestQc, static_cast<std::size_t>(N) * sizeof(std::int32_t));
    std::memcpy(dqOut, bestDq, static_cast<std::size_t>(N) * sizeof(std::int32_t));
    *eobOut = bestEob;
    if (coeffBitsOut) *coeffBitsOut = bestCoeffBits;
    if (sseOut) *sseOut = bestSse;
    return bestType;
}

// P3-8c/P3-8h: intra luma mode search for the HBD keyframe 8x8 and 16x16 lossy
// leaves. Mirrors chooseIntraLumaMode<B> on the high-bit-depth chain: the 13
// luma modes and the 7 angle deltas for the directional modes (V_PRED..D67_PRED
// at BLOCK_8X8+), then the five filter-intra candidates (inject_filter_intra_
// candidates, mode_decision.c:3298-3345: luma mode DC_PRED, angle 0, HBD FI
// predictor from the same reconstructed edges, same TXT search with the mapped
// tx-type row). HBD predictor from the reconstructed edges and decided
// neighbour modes (with the reference above-right / bottom-left availability
// counts), the mode-aware HBD TXT search, and the HBD keyframe RD cost: mode
// symbol + angle-delta symbol + filter-intra flag/mode symbols + coefficient/
// tx-type bits over reconstruction SSE << 4 with the HBD keyframe full lambda.
// Ties keep the first candidate in reference order (strict <).
template <int B>
struct IntraModeChoiceHb {
    int mode = 0;
    int angle = 0;
    int filterIntra = 5;  // 0..4 = filter-intra mode, 5 = FILTER_INTRA_MODES
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    std::int32_t qc[B * B] = {0};
    std::int32_t dq[B * B] = {0};
    std::uint16_t eob = 0;
    std::uint16_t pred[B * B] = {0};
};

template <int B>
void chooseIntraLumaModeHb(const l16_rdo::MdRateEstimationContext& me, std::uint32_t lambda,
                           const transforms::QuantTables& qt, const std::int16_t* scan,
                           const std::uint16_t* srcY, const std::uint16_t* reconY,
                           int srcStride, int px, int py, int bd, bool hasTop, bool hasLeft,
                           int aboveMode, int leftMode, int topRightPx, int bottomLeftPx,
                           std::int32_t filterIntraCost, std::int32_t filterIntraOnCost,
                           const std::int32_t* filterIntraModeCost,
                           IntraModeChoiceHb<B>* out) {
    const int kDirFirst = static_cast<int>(intra::V_PRED);
    const int kDirLast = static_cast<int>(intra::D67_PRED);
    const int kMaxDelta = 3;
    std::uint16_t above[32] = {0}, left[32] = {0};
    if (hasTop)
        for (int i = 0; i < B + topRightPx; ++i)
            above[i] = reconY[(std::size_t)(py - 1) * srcStride + px + i];
    if (hasLeft)
        for (int i = 0; i < B + bottomLeftPx; ++i)
            left[i] = reconY[(std::size_t)(py + i) * srcStride + px - 1];
    const std::uint16_t aboveLeft =
        (hasTop && hasLeft) ? reconY[(std::size_t)(py - 1) * srcStride + px - 1] : 0;
    int topCtx = 0, leftCtx = 0;
    entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                           &leftCtx);
    std::uint64_t bestCost = ~0ULL;
    IntraModeChoiceHb<B> best;
    bool haveBest = false;
    for (int mode = static_cast<int>(intra::DC_PRED);
         mode <= static_cast<int>(intra::PAETH_PRED); ++mode) {
        const bool directional = (mode >= kDirFirst && mode <= kDirLast);
        const int deltaCount = directional ? (2 * kMaxDelta + 1) : 1;
        for (int dc = 0; dc < deltaCount; ++dc) {
            const int delta = directional ? (dc - kMaxDelta) : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint16_t pred[B * B] = {0};
            intra::buildIntraPredictorsHigh(pred, B, mode, delta, B, B, aboveLeft, above,
                                            hasTop ? B : 0, topRightPx, left,
                                            hasLeft ? B : 0, bottomLeftPx, nctx, -1, false, bd);
            std::int16_t residual[B * B] = {0};
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    residual[y * B + x] = static_cast<std::int16_t>(
                        srcY[(std::size_t)(py + y) * srcStride + px + x] - pred[y * B + x]);
            std::int32_t qc[B * B] = {0}, dq[B * B] = {0};
            std::uint16_t eob = 0;
            std::uint64_t coeffBits = 0, sse = 0;
            const transforms::TxType tt = chooseIntraLumaTxtHb<B>(
                me, lambda, qt, scan, residual, pred, srcY, srcStride, px, py, bd, qc, dq, &eob,
                mode, 5, &coeffBits, &sse);
            std::uint64_t rate =
                static_cast<std::uint64_t>(me.yModeFacBits[topCtx][leftCtx][mode]) + coeffBits;
            if (directional) {
                rate += static_cast<std::uint64_t>(
                    me.angleDeltaFacBits[mode - kDirFirst][delta + kMaxDelta]);
            }
            if (mode == static_cast<int>(intra::DC_PRED)) {
                rate += static_cast<std::uint64_t>(filterIntraCost);
            }
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = mode;
                best.angle = delta;
                best.txType = tt;
                best.eob = eob;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    // P3-8h: filter-intra candidates for the HBD 8x8/16x16 leaves. allintra
    // ENC_MR sets filter_intra_level = 1, so all five modes are admitted; the
    // HBD predictor dispatches through hbdFilterIntraPredictor at bit depth bd.
    // Rate = DC luma mode symbol + coefficient/tx-type bits + flag=1 + mode
    // symbol; regular DC keeps its flag=0 cost.
    const entropy::BlockSize fiBsize =
        (B == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
    if (entropy::filterIntraAllowed(1, fiBsize, 0,
                                    static_cast<std::uint32_t>(intra::DC_PRED))) {
        for (int fi = 0; fi < 5; ++fi) {
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint16_t pred[B * B] = {0};
            intra::buildIntraPredictorsHigh(pred, B, intra::DC_PRED, 0, B, B, aboveLeft,
                                            above, hasTop ? B : 0, topRightPx, left,
                                            hasLeft ? B : 0, bottomLeftPx, nctx, fi, false, bd);
            std::int16_t residual[B * B] = {0};
            for (int y = 0; y < B; ++y)
                for (int x = 0; x < B; ++x)
                    residual[y * B + x] = static_cast<std::int16_t>(
                        srcY[(std::size_t)(py + y) * srcStride + px + x] - pred[y * B + x]);
            std::int32_t qc[B * B] = {0}, dq[B * B] = {0};
            std::uint16_t eob = 0;
            std::uint64_t coeffBits = 0, sse = 0;
            const transforms::TxType tt = chooseIntraLumaTxtHb<B>(
                me, lambda, qt, scan, residual, pred, srcY, srcStride, px, py, bd, qc, dq,
                &eob, static_cast<int>(intra::DC_PRED), fi, &coeffBits, &sse);
            const std::uint64_t rate =
                static_cast<std::uint64_t>(
                    me.yModeFacBits[topCtx][leftCtx][static_cast<int>(intra::DC_PRED)]) +
                coeffBits + static_cast<std::uint64_t>(filterIntraOnCost) +
                static_cast<std::uint64_t>(filterIntraModeCost[fi]);
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = static_cast<int>(intra::DC_PRED);
                best.angle = 0;
                best.filterIntra = fi;
                best.txType = tt;
                best.eob = eob;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    *out = best;
}

// P3-8e: intra luma mode search for the HBD keyframe 64x64 lossy leaves. Same
// reference-shaped model as the P3-8c/P3-8d leaves at B = 64: the 13 luma
// modes and the 7 angle deltas for the directional modes (V_PRED..D67_PRED at
// BLOCK_64X64), the HBD predictor from the reconstructed above/left edges,
// aboveLeft and the decided neighbour modes, and the keyframe RD cost
// RDCOST(HBD keyframe full lambda, mode symbol + angle-delta symbol +
// coefficient bits, reconstruction SSE << 4). At 64x64 the luma transform is
// the single TX_64X64 DCT_DCT (DCTONLY tx set -> no tx-type symbol and no TXT
// search), filter-intra is not allowed (filter_intra_allowed_bsize is <=
// 32x32), bottom-left reference pixels are never available (sb 64, the 64x64
// leaf is the whole SB: has_bottom_left row_off 0 / blk_col_in_sb 0 falls out
// of the sb_height_unit bound), and above-right reference pixels are available
// only when the leaf is not on the tile's top row and has pixels to its right
// inside the tile (svt_aom_intra_has_top_right at sb 64: row_off 0,
// blk_row_in_sb 0 -> have_top && right_available). Ties keep the first
// candidate (strict <).
struct IntraModeChoiceHb64 {
    int mode = 0;
    int angle = 0;
    std::int32_t qc[1024] = {0};
    std::int32_t dq[1024] = {0};
    std::uint16_t eob = 0;
    std::uint16_t pred[4096] = {0};
};

void chooseIntraLumaModeHb64(const l16_rdo::MdRateEstimationContext& me, std::uint32_t lambda,
                             const transforms::QuantTables& qt, const std::int16_t* scan32,
                             const std::uint16_t* srcY, const std::uint16_t* reconY,
                             int srcStride, int px, int py, int bd, int vw, int vh,
                             bool hasTop, bool hasLeft, int aboveMode, int leftMode,
                             int topRightPx, IntraModeChoiceHb64* out) {
    const int kDirFirst = static_cast<int>(intra::V_PRED);
    const int kDirLast = static_cast<int>(intra::D67_PRED);
    const int kMaxDelta = 3;
    std::uint16_t above[128] = {0}, left[64] = {0};
    if (hasTop)
        for (int i = 0; i < vw + topRightPx; ++i)
            above[i] = reconY[(std::size_t)(py - 1) * srcStride + px + i];
    if (hasLeft)
        for (int i = 0; i < vh; ++i)
            left[i] = reconY[(std::size_t)(py + i) * srcStride + px - 1];
    const std::uint16_t aboveLeft =
        (hasTop && hasLeft) ? reconY[(std::size_t)(py - 1) * srcStride + px - 1] : 0;
    int topCtx = 0, leftCtx = 0;
    entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                           &leftCtx);
    std::uint64_t bestCost = ~0ULL;
    IntraModeChoiceHb64 best;
    bool haveBest = false;
    for (int mode = static_cast<int>(intra::DC_PRED);
         mode <= static_cast<int>(intra::PAETH_PRED); ++mode) {
        const bool directional = (mode >= kDirFirst && mode <= kDirLast);
        const int deltaCount = directional ? (2 * kMaxDelta + 1) : 1;
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        for (int dc = 0; dc < deltaCount; ++dc) {
            const int delta = directional ? (dc - kMaxDelta) : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint16_t pred[4096] = {0};
            intra::buildIntraPredictorsHigh(pred, 64, mode, delta, 64, 64, aboveLeft, above,
                                            hasTop ? vw : 0, topRightPx, left,
                                            hasLeft ? vh : 0, 0, nctx, -1, false, bd);
            std::int16_t res[4096] = {0};
            for (int y = 0; y < vh; ++y)
                for (int x = 0; x < vw; ++x)
                    res[y * 64 + x] = static_cast<std::int16_t>(
                        srcY[(std::size_t)(py + y) * srcStride + px + x] - pred[y * 64 + x]);
            transforms::TxfmParamHb tp{};
            tp.txType = transforms::TxType::DCT_DCT;
            tp.txSize = transforms::TxSize::TX_64X64;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            std::int32_t coeff64[4096] = {0};
            transforms::highbdFwdTxfmHb(res, coeff64, 64, tp);
            std::int32_t coeffTok[1024] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) coeffTok[r * 32 + c] = coeff64[r * 64 + c];
            std::int32_t qc[1024] = {0}, dq[1024] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFpHb(coeffTok, qt, scan32, 1024, 2, qc, dq, &eob);
            std::uint64_t sse = 0;
            if (eob > 0) {
                std::uint16_t blk[4096];
                std::memcpy(blk, pred, sizeof(pred));
                std::int32_t dq64[4096] = {0};
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dq[r * 32 + c];
                transforms::invTxfm2dAddHb64x64(dq64, blk, 64, blk, 64,
                                                transforms::TxType::DCT_DCT, bd);
                for (int y = 0; y < vh; ++y)
                    for (int x = 0; x < vw; ++x) {
                        const int d =
                            static_cast<int>(blk[y * 64 + x]) -
                            static_cast<int>(
                                srcY[(std::size_t)(py + y) * srcStride + px + x]);
                        sse += static_cast<std::uint64_t>(d * d);
                    }
            } else {
                for (int y = 0; y < vh; ++y)
                    for (int x = 0; x < vw; ++x) {
                        const int d =
                            static_cast<int>(pred[y * 64 + x]) -
                            static_cast<int>(
                                srcY[(std::size_t)(py + y) * srcStride + px + x]);
                        sse += static_cast<std::uint64_t>(d * d);
                    }
            }
            // Coefficient bits: the reference txb_estimate_coeff_bits on the
            // compacted TX_64X64 token domain (rate_est maps TX_64X64 to the
            // 32x32 entropy geometry: 1024 coeffs, 32x32 diagonal scan,
            // DCTONLY tx set).
            std::memset(levels, 0, sizeof(levels));
            std::memset(coeffCtx, 0, sizeof(coeffCtx));
            l16_rdo::TxbEstimateCtx tc{};
            tc.me = &me;
            tc.mdsSubresStep = 0;
            tc.mdsFastCoeffEstLevel = 1;
            tc.levelsBuf = levels;
            tc.coeffContexts = coeffCtx;
            tc.lumaMode = static_cast<std::int32_t>(mode);
            tc.filterIntraMode = 5;
            tc.isInter = false;
            tc.reducedTxSet = true;
            tc.lumaTxbSkipCtx = 0;
            tc.cbTxbSkipCtx = 0;
            tc.crTxbSkipCtx = 0;
            tc.lumaDcSignCtx = 0;
            tc.cbDcSignCtx = 0;
            tc.crDcSignCtx = 0;
            tc.allowUpdateCdf = 0;
            tc.fc = nullptr;
            tc.fcSyntax = nullptr;
            l16_rdo::TxbCoeffBufs bufs{
                reinterpret_cast<const std::uint8_t*>(qc), nullptr, nullptr};
            l16_rdo::TxbEstimateIn tin{};
            tin.ctx = &tc;
            tin.bufs = &bufs;
            tin.yOrigin = 0;
            tin.cbOrigin = 0;
            tin.yEob = eob;
            tin.cbEob = 0;
            tin.crEob = 0;
            tin.txSize = static_cast<std::int32_t>(entropy::TX_64X64);
            tin.txSizeUv = 0;
            tin.txType = 0;  // DCT_DCT
            tin.txTypeUv = 0;
            tin.componentType = l16_rdo::kComponentLuma;
            l16_rdo::TxbEstimateOut tout{};
            l16_rdo::txbEstimateCoeffBits(tin, &tout);
            std::uint64_t rate =
                static_cast<std::uint64_t>(me.yModeFacBits[topCtx][leftCtx][mode]) + tout.y;
            if (directional) {
                rate += static_cast<std::uint64_t>(
                    me.angleDeltaFacBits[mode - kDirFirst][delta + kMaxDelta]);
            }
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = mode;
                best.angle = delta;
                best.eob = eob;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    *out = best;
}

// P4-9: lossless 4x4 WHT TU helper (reference svt_aom_estimate_transform
// lossless branch, transforms.c:3440-3451; fwht4x4 transforms.c:3369-3421;
// full_loop.c:31-82 quantize_b at qindex 0: dc/ac qtx 4 -> qcoeff =
// floor((4*H + 2) / 4) = H; inverse pair inv_transforms.c:2783-2873 with
// the eob > 1 dispatch :2884-2899 and dequant 4*H).
int losslessTx4x4(const std::int16_t residual[16], std::int32_t levels[16]) {
    std::int32_t fwd[16];
    transforms::fwdFwht4x4(residual, fwd, 4);
    // reference transpose: coeff_buffer[(j << 2) + i] = dst[(i << 2) + j];
    // fwht output is 4*H and the qindex-0 qcoeff is H (exact /4).
    std::int32_t buf[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) buf[(j << 2) + i] = fwd[(i << 2) + j];
    for (int k = 0; k < 16; ++k) levels[k] = buf[k] / 4;
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);
    int eob = 0;
    for (int k = 0; k < 16; ++k)
        if (levels[scan[k]] != 0) eob = k + 1;
    return eob;
}

void losslessRecon4x4(const std::int32_t levels[16], int eob, const std::uint8_t pred[16],
                      std::uint8_t recon[16]) {
    if (eob <= 0) {
        for (int k = 0; k < 16; ++k) recon[k] = pred[k];
        return;
    }
    std::int32_t dq[16];
    for (int k = 0; k < 16; ++k) dq[k] = levels[k] * 4;  // qindex-0 dequant: 4
    std::uint16_t dstR[16], dstW[16];
    for (int k = 0; k < 16; ++k) dstR[k] = pred[k];
    if (eob > 1)
        transforms::iwht4x4_16AddHb(dq, dstR, 4, dstW, 4, 8);
    else
        transforms::iwht4x4_1AddHb(dq, dstR, 4, dstW, 4, 8);
    for (int k = 0; k < 16; ++k) recon[k] = static_cast<std::uint8_t>(dstW[k]);
}

// Emit and reconstruct one lossless 4x4 TU at (sx, sy) of src/recon.
// P4-9: intra prediction runs PER TRANSFORM BLOCK under ONLY_4X4 (dav1d
// recon_b_intra predicts each luma/chroma TU with dav1d_prepare_intra_edges
// at the TU position and reads the reconstructed neighbours, including TUs
// reconstructed earlier in the same 64x64 block; the mode is the block's
// DC_PRED / UV_DC_PRED). Availability is TU-relative: above exists when
// sy > tileY0 (for chroma, the tile origin is passed in chroma pixels),
// left when sx > tileX0. The prediction is built from the CURRENT recon
// samples, so the raster TU walk reconstructs the block in place.
// The decoder expects no txfm_partition/tx-size/tx-type symbols under
// ONLY_4X4; writeBlockCoeffs with TX_4X4 + base_q_idx 0 folds the tx-type
// symbol (l7 writeTxbCoeffs gate) and updates the per-plane NA over the
// 4x4 extent.
static void emitLossless4x4TU(KeyframeGridCtx& g, const pixels::Plane& src,
                              pixels::Plane& recon, int sx, int sy, int miRow, int miCol,
                              entropy::BlockSize bsize, entropy::ComponentType comp,
                              entropy::DcSignLevelCoeffNaWide* na, int planeMiCols,
                              int planeMiRows, int tileX0, int tileY0, bool chroma) {
    const bool haveTop = sy > tileY0;
    const bool haveLeft = sx > tileX0;
    std::uint8_t above[4] = {0}, left[4] = {0}, pred4[16] = {0}, recon4[16] = {0};
    if (haveTop)
        for (int i = 0; i < 4; ++i) above[i] = recon.at(sx + i, sy - 1);
    if (haveLeft)
        for (int i = 0; i < 4; ++i) left[i] = recon.at(sx - 1, sy + i);
    const std::uint8_t aboveLeft = (haveTop && haveLeft) ? recon.at(sx - 1, sy - 1) : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    if (chroma) {
        intra::buildIntraPredictorsUv(pred4, 4, intra::UV_DC_PRED, 0, 4, 4, aboveLeft, above,
                                      haveTop ? 4 : 0, 0, left, haveLeft ? 4 : 0, 0, nctx);
    } else {
        intra::buildIntraPredictors(pred4, 4, intra::DC_PRED, 0, 4, 4, aboveLeft, above,
                                    haveTop ? 4 : 0, 0, left, haveLeft ? 4 : 0, 0, nctx);
    }
    std::int16_t res[16];
    std::uint8_t pred8[16];
    for (int k = 0; k < 16; ++k) {
        pred8[k] = pred4[k];
        res[k] = static_cast<std::int16_t>(src.at(sx + (k & 3), sy + (k >> 2)) - pred8[k]);
    }
    std::int32_t levels[16];
    const int eob = losslessTx4x4(res, levels);
    if (g.emit) {
        entropy::writeBlockCoeffs(g.w, g.fc, na, levels, g.lscan4, entropy::TX_4X4, bsize,
                                  eob, miRow, miCol, 1, entropy::DC_PRED, comp,
                                  entropy::DCT_DCT, g.qindex, 0, planeMiCols, planeMiRows);
    }
    losslessRecon4x4(levels, eob, pred8, recon4);
    for (int iy = 0; iy < 4; ++iy)
        for (int ix = 0; ix < 4; ++ix) recon.at(sx + ix, sy + iy) = recon4[iy * 4 + ix];
}

// Lossless 4x4 inter TU emission (inter prediction already in recon).
static void emitLosslessInter4x4TU(const pixels::Plane& src, pixels::Plane& recon,
                                   int sx, int sy, int miRow, int miCol,
                                   entropy::BlockSize bsize, entropy::ComponentType comp,
                                   entropy::DcSignLevelCoeffNa* na, int planeMiCols,
                                   int planeMiRows, entropy::AomWriter* w,
                                   entropy::EcFrameContext* fc, int qindex,
                                   const std::int16_t scan4[16]) {
    std::uint8_t pred[16];
    std::int16_t res[16];
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            const int i = y * 4 + x;
            pred[i] = recon.at(sx + x, sy + y);
            res[i] = static_cast<std::int16_t>(src.at(sx + x, sy + y) - pred[i]);
        }
    std::int32_t levels[16];
    const int eob = losslessTx4x4(res, levels);
    if (w && fc) {
        entropy::writeBlockCoeffs(w, fc, na, levels, scan4, entropy::TX_4X4, bsize, eob, miRow,
                                    miCol, 1, entropy::DC_PRED, comp, entropy::DCT_DCT, qindex, 0,
                                    planeMiCols, planeMiRows);
    }
    std::uint8_t rec[16];
    losslessRecon4x4(levels, eob, pred, rec);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) recon.at(sx + x, sy + y) = rec[y * 4 + x];
}

// Lossless 4x4 HBD intra TU emission at (sx, sy) of uint16 src/recon planes.
static void emitHbdLossless4x4TU(const std::uint16_t* src, int srcStride,
                                  std::uint16_t* recon, int reconStride,
                                  int sx, int sy, int miRow, int miCol,
                                  entropy::BlockSize bsize, entropy::ComponentType comp,
                                  entropy::DcSignLevelCoeffNaWide* na, int planeMiCols,
                                  int planeMiRows, entropy::AomWriter* w,
                                  entropy::EcFrameContext* fc,
                                  const std::int16_t scan4[16], int bd) {
    const bool haveTop = sy > 0;
    const bool haveLeft = sx > 0;
    std::uint16_t above[4] = {0}, left[4] = {0};
    if (haveTop)
        for (int i = 0; i < 4; ++i) above[i] = recon[(sy - 1) * reconStride + sx + i];
    if (haveLeft)
        for (int i = 0; i < 4; ++i) left[i] = recon[(sy + i) * reconStride + sx - 1];
    const std::uint16_t aboveLeft =
        (haveTop && haveLeft) ? recon[(sy - 1) * reconStride + sx - 1] : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;
    std::uint16_t pred[16] = {0};
    intra::buildIntraPredictorsHigh(pred, 4, intra::DC_PRED, 0, 4, 4, aboveLeft, above,
                                    haveTop ? 4 : 0, 0, left, haveLeft ? 4 : 0, 0, nctx, -1,
                                    false, bd);
    std::int16_t res[16];
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            const int i = y * 4 + x;
            res[i] = static_cast<std::int16_t>(
                src[(sy + y) * srcStride + sx + x] - pred[i]);
        }
    std::int32_t levels[16];
    const int eob = losslessTx4x4(res, levels);
    if (w && fc) {
        entropy::writeBlockCoeffs(w, fc, na, levels, scan4, entropy::TX_4X4, bsize, eob, miRow,
                                    miCol, 1, entropy::DC_PRED, comp, entropy::DCT_DCT, 0, 0,
                                    planeMiCols, planeMiRows);
    }
    if (eob <= 0) {
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) recon[(sy + y) * reconStride + sx + x] = pred[y * 4 + x];
        return;
    }
    std::int32_t dq[16];
    for (int k = 0; k < 16; ++k) dq[k] = levels[k] * 4;
    std::uint16_t dstR[16], dstW[16];
    for (int k = 0; k < 16; ++k) dstR[k] = pred[k];
    if (eob > 1)
        transforms::iwht4x4_16AddHb(dq, dstR, 4, dstW, 4, bd);
    else
        transforms::iwht4x4_1AddHb(dq, dstR, 4, dstW, 4, bd);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) recon[(sy + y) * reconStride + sx + x] = dstW[y * 4 + x];
}

// P3-8f: intra luma mode search for the 8-bit keyframe 64x64 lossy leaves.
// Same reference-shaped model as the P3-8a/P3-8b leaves at B = 64: the 13 luma
// modes and the 7 angle deltas for the directional modes (V_PRED..D67_PRED at
// BLOCK_64X64), the 8-bit predictor from the reconstructed above/left edges,
// aboveLeft and the decided neighbour modes, and the keyframe RD cost
// RDCOST(keyframe full lambda, mode symbol + angle-delta symbol + coefficient
// bits, reconstruction SSE << 4). At 64x64 the luma transform is the single
// TX_64X64 DCT_DCT (DCTONLY tx set -> no tx-type symbol and no TXT search),
// filter-intra is not allowed (filter_intra_allowed_bsize is <= 32x32), and
// bottom-left reference pixels are never available (sb 64, the 64x64 leaf is
// the whole SB). Above-right reference pixels are available only when the leaf
// is not on the tile's top row and has pixels to its right inside the tile
// (svt_aom_intra_has_top_right at sb 64: row_off 0, blk_row_in_sb 0 ->
// have_top && right_available). Ties keep the first candidate (strict <).
struct IntraModeChoice64 {
    int mode = 0;
    int angle = 0;
    std::int32_t qc[1024] = {0};
    std::int32_t dq[1024] = {0};
    std::uint16_t eob = 0;
    // P3-9b: the chosen candidate's coefficient/tx-type bits and reconstruction
    // SSE (TX_64X64 DCT_DCT), reused as the depth-0 arm of the tx-depth search.
    std::uint64_t coeffBits = 0;
    std::uint64_t sse = 0;
    std::uint8_t pred[4096] = {0};
};

void chooseIntraLumaMode64(const KeyframeGridCtx& g, int px, int py, bool hasTop,
                           bool hasLeft, int nTopPx, int nLeftPx, std::uint8_t aboveLeft,
                           int aboveMode, int leftMode, int topRightPx,
                           IntraModeChoice64* out) {
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const std::uint32_t lambda = g.txtLambda;
    const int kDirFirst = static_cast<int>(intra::V_PRED);
    const int kDirLast = static_cast<int>(intra::D67_PRED);
    const int kMaxDelta = 3;
    const int vw = (g.W - px) < 64 ? (g.W - px) : 64;
    const int vh = (g.H - py) < 64 ? (g.H - py) : 64;
    std::uint8_t above[128] = {0}, left[64] = {0};
    if (hasTop)
        for (int i = 0; i < nTopPx + topRightPx; ++i)
            above[i] = g.reconY->at(px + i, py - 1);
    if (hasLeft)
        for (int i = 0; i < nLeftPx; ++i) left[i] = g.reconY->at(px - 1, py + i);
    int topCtx = 0, leftCtx = 0;
    entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                           &leftCtx);
    std::uint64_t bestCost = ~0ULL;
    IntraModeChoice64 best;
    bool haveBest = false;
    for (int mode = static_cast<int>(intra::DC_PRED);
         mode <= static_cast<int>(intra::PAETH_PRED); ++mode) {
        const bool directional = (mode >= kDirFirst && mode <= kDirLast);
        const int deltaCount = directional ? (2 * kMaxDelta + 1) : 1;
        for (int dc = 0; dc < deltaCount; ++dc) {
            const int delta = directional ? (dc - kMaxDelta) : 0;
            intra::NeighborContext nctx;
            nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            std::uint8_t pred[4096] = {0};
            intra::buildIntraPredictors(pred, 64, mode, delta, 64, 64, aboveLeft, above,
                                        nTopPx, topRightPx, left, nLeftPx, 0, nctx);
            std::int16_t residual[4096] = {0};
            for (int y = 0; y < vh; ++y)
                for (int x = 0; x < vw; ++x)
                    residual[y * 64 + x] = static_cast<std::int16_t>(
                        static_cast<int>(g.srcY->at(px + x, py + y)) -
                        static_cast<int>(pred[y * 64 + x]));
            std::int32_t cb[4096] = {0};
            transforms::fwdTxfm2d64x64(residual, cb, 64, transforms::TxType::DCT_DCT);
            std::int32_t cbTok[1024] = {0};
            for (int r32 = 0; r32 < 32; ++r32)
                for (int c32 = 0; c32 < 32; ++c32)
                    cbTok[r32 * 32 + c32] = cb[r32 * 64 + c32];
            std::int32_t qc[1024] = {0}, dq[1024] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp64x64Token(cbTok, g.qt, g.lscan32, qc, dq, &eob);
            std::uint64_t sse = 0;
            if (eob > 0) {
                std::int32_t dq64[4096] = {0};
                for (int r32 = 0; r32 < 32; ++r32)
                    for (int c32 = 0; c32 < 32; ++c32)
                        dq64[r32 * 64 + c32] = dq[r32 * 32 + c32];
                std::uint8_t blk[4096] = {0};
                for (int i = 0; i < 4096; ++i) blk[i] = pred[i];
                transforms::invTxfm2dAdd64x64(dq64, blk, 64, transforms::TxType::DCT_DCT);
                for (int y = 0; y < vh; ++y)
                    for (int x = 0; x < vw; ++x) {
                        const int d =
                            static_cast<int>(blk[y * 64 + x]) -
                            static_cast<int>(g.srcY->at(px + x, py + y));
                        sse += static_cast<std::uint64_t>(d * d);
                    }
            } else {
                for (int y = 0; y < vh; ++y)
                    for (int x = 0; x < vw; ++x) {
                        const int d =
                            static_cast<int>(pred[y * 64 + x]) -
                            static_cast<int>(g.srcY->at(px + x, py + y));
                        sse += static_cast<std::uint64_t>(d * d);
                    }
            }
            // Coefficient bits: the reference txb_estimate_coeff_bits on the
            // compacted TX_64X64 token domain (rate_est maps TX_64X64 to the
            // 32x32 entropy geometry: 1024 coeffs, 32x32 diagonal scan,
            // DCTONLY tx set).
            std::uint8_t levels[TX_PAD_2D];
            std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
            std::memset(levels, 0, sizeof(levels));
            std::memset(coeffCtx, 0, sizeof(coeffCtx));
            l16_rdo::TxbEstimateCtx tc{};
            tc.me = &me;
            tc.mdsSubresStep = 0;
            tc.mdsFastCoeffEstLevel = 1;
            tc.levelsBuf = levels;
            tc.coeffContexts = coeffCtx;
            tc.lumaMode = static_cast<std::int32_t>(mode);
            tc.filterIntraMode = 5;
            tc.isInter = false;
            tc.reducedTxSet = true;
            tc.lumaTxbSkipCtx = 0;
            tc.cbTxbSkipCtx = 0;
            tc.crTxbSkipCtx = 0;
            tc.lumaDcSignCtx = 0;
            tc.cbDcSignCtx = 0;
            tc.crDcSignCtx = 0;
            tc.allowUpdateCdf = 0;
            tc.fc = nullptr;
            tc.fcSyntax = nullptr;
            l16_rdo::TxbCoeffBufs bufs{
                reinterpret_cast<const std::uint8_t*>(qc), nullptr, nullptr};
            l16_rdo::TxbEstimateIn tin{};
            tin.ctx = &tc;
            tin.bufs = &bufs;
            tin.yOrigin = 0;
            tin.cbOrigin = 0;
            tin.yEob = eob;
            tin.cbEob = 0;
            tin.crEob = 0;
            tin.txSize = static_cast<std::int32_t>(entropy::TX_64X64);
            tin.txSizeUv = 0;
            tin.txType = 0;  // DCT_DCT
            tin.txTypeUv = 0;
            tin.componentType = l16_rdo::kComponentLuma;
            l16_rdo::TxbEstimateOut tout{};
            l16_rdo::txbEstimateCoeffBits(tin, &tout);
            std::uint64_t rate =
                static_cast<std::uint64_t>(me.yModeFacBits[topCtx][leftCtx][mode]) + tout.y;
            if (directional) {
                rate += static_cast<std::uint64_t>(
                    me.angleDeltaFacBits[mode - kDirFirst][delta + kMaxDelta]);
            }
            const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
                static_cast<std::int64_t>(lambda), static_cast<std::int64_t>(rate),
                static_cast<std::int64_t>(sse << 4)));
            if (!haveBest || cost < bestCost) {
                haveBest = true;
                bestCost = cost;
                best.mode = mode;
                best.angle = delta;
                best.eob = eob;
                best.coeffBits = static_cast<std::uint64_t>(tout.y);
                best.sse = sse;
                std::memcpy(best.qc, qc, sizeof(best.qc));
                std::memcpy(best.dq, dq, sizeof(best.dq));
                std::memcpy(best.pred, pred, sizeof(best.pred));
            }
        }
    }
    *out = best;
}

// P3-9b: 64x64 leaf luma transform-depth search (TX_MODE_SELECT).
// Reference shape: perform_tx_partitioning (product_coding_loop.c:5222-5371)
// for a full 64x64 intra block, start depth 0, end depth 2
// (get_start_end_tx_depth: partial edge blocks stay at depth 0); depth tables
// TX_64X64 / four TX_32X32 / sixteen TX_16X16 in raster order (tx_org intra),
// per-TU intra prediction for depth > 0 (av1_intra_luma_prediction predicts
// each TU from the reconstructed samples of earlier TUs), per-TU
// tx_type_search (TX_64X64 and TX_32X32 are DCTONLY under reduced_tx_set = 1,
// so DCT_DCT only; TX_16X16 uses the P3-7a DTT4_IDTX intra TXT search),
// spatial SSE << 4 distortion, and the tx_size symbol estimate
// me.txSizeFacBits[3][ctx][depth] added to the luma coefficient bits before
// RDCOST. prev_depth_coeff_exit_th = 1 skips deeper depths when the best depth
// so far has no coefficients. The luma mode/angle is fixed by the caller's
// depth-0 mode search; strict < keeps the lower depth on ties.
struct LumaTxChoice64 {
    int txDepth = 0;  // 0 TX_64X64, 1 four TX_32X32, 2 sixteen TX_16X16
    int tuCount = 1;
    int tuSize = 64;
    transforms::TxType txType[16] = {};
    // qc: depth 0 = the compacted 1024-slot TX_64X64 token domain; depth 1/2 =
    // per-TU coefficient arrays in raster order, T*T entries per TU.
    std::int32_t qc[4096] = {0};
    // dq: depth 0 = expanded 64x64 dequantized coefficients; depth 1/2 =
    // per-TU compact arrays in the same layout as qc.
    std::int32_t dq[4096] = {0};
    std::uint16_t eob[16] = {0};
    std::uint8_t recon[4096] = {0};  // full 64x64 reconstructed luma
};

void buildLumaTxDepth0_64(const IntraModeChoice64& c, LumaTxChoice64* out) {
    LumaTxChoice64 r;
    r.txDepth = 0;
    r.tuCount = 1;
    r.tuSize = 64;
    r.txType[0] = transforms::TxType::DCT_DCT;
    r.eob[0] = c.eob;
    std::memcpy(r.qc, c.qc, sizeof(c.qc));
    std::int32_t dq64[4096] = {0};
    for (int r32 = 0; r32 < 32; ++r32)
        for (int c32 = 0; c32 < 32; ++c32)
            dq64[r32 * 64 + c32] = c.dq[r32 * 32 + c32];
    std::memcpy(r.dq, dq64, sizeof(dq64));
    std::uint8_t blk[4096] = {0};
    for (int i = 0; i < 4096; ++i) blk[i] = c.pred[i];
    if (c.eob > 0) transforms::invTxfm2dAdd64x64(dq64, blk, 64, transforms::TxType::DCT_DCT);
    std::memcpy(r.recon, blk, sizeof(blk));
    *out = r;
}

void keyframeLumaTxSearch64(const KeyframeGridCtx& g, int px, int py, int W, int H,
                            bool hasTop, bool hasLeft, int aboveMode, int leftMode,
                            int txCtx, const IntraModeChoice64& luma,
                            LumaTxChoice64* out) {
    (void)W;
    (void)H;
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const std::uint32_t lambda = g.txtLambda;
    const int mode = luma.mode;
    const int angle = luma.angle;
    LumaTxChoice64 best;
    buildLumaTxDepth0_64(luma, &best);
    const std::uint64_t txBits0 = static_cast<std::uint64_t>(me.txSizeFacBits[3][txCtx][0]);
    std::uint64_t bestCost = static_cast<std::uint64_t>(RDCOST(
        static_cast<std::int64_t>(lambda),
        static_cast<std::int64_t>(luma.coeffBits + txBits0),
        static_cast<std::int64_t>(luma.sse << 4)));
    int bestCoeffCount = static_cast<int>(best.eob[0]);
    auto coeffBitsEstimate = [&](const std::int32_t* qcPtr, std::uint16_t yEob,
                                 entropy::TxSize txSize, int txType) -> std::uint64_t {
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = static_cast<std::int32_t>(mode);
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            reinterpret_cast<const std::uint8_t*>(qcPtr), nullptr, nullptr};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = yEob;
        tin.cbEob = 0;
        tin.crEob = 0;
        tin.txSize = static_cast<std::int32_t>(txSize);
        tin.txSizeUv = 0;
        tin.txType = txType;
        tin.txTypeUv = 0;
        tin.componentType = l16_rdo::kComponentLuma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        return static_cast<std::uint64_t>(tout.y);
    };
    for (int depth = 1; depth <= 2; ++depth) {
        if (bestCoeffCount < 1) continue;  // prev_depth_coeff_exit_th = 1
        const int T = (depth == 1) ? 32 : 16;
        const int per = T * T;
        const int nT = 64 / T;
        const int tuCount = nT * nT;
        std::int32_t qc[4096] = {0};
        std::int32_t dq[4096] = {0};
        std::uint8_t recon[4096] = {0};
        std::uint16_t eob[16] = {0};
        transforms::TxType tts[16] = {};
        std::uint64_t coeffBitsTotal = 0;
        std::uint64_t sseTotal = 0;
        int tu = 0;
        for (int ty = 0; ty < 64; ty += T) {
            for (int tx = 0; tx < 64; tx += T, ++tu) {
                const int x0 = px + tx;
                const int y0 = py + ty;
                // Availability for a full leaf inside the frame and tile: the
                // above row exists for ty > 0 (inside the leaf) or when the
                // leaf has a top neighbour; the left column exists for tx > 0
                // or when the leaf has a left neighbour. For ty > 0 the
                // top-right row is the previous (fully reconstructed) TU row
                // inside the leaf; bottom-left pixels exist only at the leaf's
                // left edge, within the leaf rows.
                const bool up = (ty > 0) || hasTop;
                const bool lf = (tx > 0) || hasLeft;
                const int nTop = up ? T : 0;
                const int nLeft = lf ? T : 0;
                int nTopRight = 0;
                if (up) {
                    if (ty == 0) {
                        const int rem = g.tileX1 - (x0 + T);
                        nTopRight = rem > 0 ? (rem < T ? rem : T) : 0;
                    } else {
                        nTopRight = (tx + T < 64) ? T : 0;
                    }
                }
                int nBottomLeft = 0;
                if (tx == 0 && hasLeft) {
                    const int rem = 64 - (ty + T);
                    if (rem > 0) nBottomLeft = rem < T ? rem : T;
                }
                std::uint8_t aboveT[64] = {0};
                std::uint8_t leftT[64] = {0};
                auto pixAt = [&](int X, int Y) -> std::uint8_t {
                    if (X >= px && X < px + 64 && Y >= py && Y < py + 64)
                        return recon[static_cast<std::size_t>(Y - py) * 64 + (X - px)];
                    return g.reconY->at(X, Y);
                };
                for (int i = 0; i < nTop; ++i) aboveT[i] = pixAt(x0 + i, y0 - 1);
                for (int i = 0; i < nTopRight; ++i)
                    aboveT[T + i] = pixAt(x0 + T + i, y0 - 1);
                for (int i = 0; i < nLeft; ++i) leftT[i] = pixAt(x0 - 1, y0 + i);
                for (int i = 0; i < nBottomLeft; ++i)
                    leftT[T + i] = pixAt(x0 - 1, y0 + T + i);
                const std::uint8_t al = (nTop > 0 && nLeft > 0) ? pixAt(x0 - 1, y0 - 1) : 0;
                // The intra edge-filter type uses the block-level above/left
                // neighbour modes (xd->above_mbmi / left_mbmi, fixed for the
                // whole 64x64 block), not the current block's own mode, so the
                // same leaf-neighbour modes apply to every TU.
                intra::NeighborContext nctx;
                nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
                nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
                std::uint8_t predT[1024] = {0};
                intra::buildIntraPredictors(predT, T, mode, angle, T, T, al, aboveT, nTop,
                                            nTopRight, leftT, nLeft, nBottomLeft, nctx);
                std::int16_t resT[1024] = {0};
                for (int yy = 0; yy < T; ++yy)
                    for (int xx = 0; xx < T; ++xx)
                        resT[yy * T + xx] = static_cast<std::int16_t>(
                            static_cast<int>(g.srcY->at(x0 + xx, y0 + yy)) -
                            static_cast<int>(predT[yy * T + xx]));
                std::int32_t tqc[1024] = {0};
                std::int32_t tdq[1024] = {0};
                std::uint16_t teob = 0;
                transforms::TxType ttype = transforms::TxType::DCT_DCT;
                std::uint64_t cbits = 0, tsse = 0;
                std::uint8_t blk[1024] = {0};
                if (depth == 1) {
                    std::int32_t cb[1024] = {0};
                    transforms::fwdTxfm2d32x32(resT, cb, 32, transforms::TxType::DCT_DCT);
                    transforms::quantizeFp32x32(cb, g.qt, g.lscan32, tqc, tdq, &teob);
                    for (int i = 0; i < 1024; ++i) blk[i] = predT[i];
                    if (teob > 0)
                        transforms::invTxfm2dAdd32x32(tdq, blk, 32, transforms::TxType::DCT_DCT);
                    for (int yy = 0; yy < 32; ++yy)
                        for (int xx = 0; xx < 32; ++xx) {
                            const int d = static_cast<int>(blk[yy * 32 + xx]) -
                                          static_cast<int>(g.srcY->at(x0 + xx, y0 + yy));
                            tsse += static_cast<std::uint64_t>(d * d);
                        }
                    cbits = coeffBitsEstimate(tqc, teob, entropy::TX_32X32, 0);
                } else {
                    ttype = chooseIntraLumaTxt<16>(g, x0, y0, resT, predT, tqc, tdq, &teob, mode,
                                                   5, &cbits, &tsse);
                    for (int i = 0; i < 256; ++i) blk[i] = predT[i];
                    if (teob > 0) transforms::invTxfm2dAdd16x16(tdq, blk, 16, ttype);
                }
                for (int i = 0; i < per; ++i) {
                    qc[static_cast<std::size_t>(tu) * per + i] = tqc[i];
                    dq[static_cast<std::size_t>(tu) * per + i] = tdq[i];
                }
                for (int yy = 0; yy < T; ++yy)
                    std::memcpy(&recon[static_cast<std::size_t>(ty + yy) * 64 + tx],
                                &blk[yy * T], static_cast<std::size_t>(T));
                eob[tu] = teob;
                tts[tu] = ttype;
                coeffBitsTotal += cbits;
                sseTotal += tsse;
            }
        }
        const std::uint64_t txBits =
            static_cast<std::uint64_t>(me.txSizeFacBits[3][txCtx][depth]);
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(coeffBitsTotal + txBits),
            static_cast<std::int64_t>(sseTotal << 4)));
        if (cost < bestCost) {
            bestCost = cost;
            LumaTxChoice64 cand;
            cand.txDepth = depth;
            cand.tuCount = tuCount;
            cand.tuSize = T;
            for (int t = 0; t < tuCount; ++t) cand.txType[t] = tts[t];
            std::memcpy(cand.qc, qc, sizeof(qc));
            std::memcpy(cand.dq, dq, sizeof(dq));
            std::memcpy(cand.eob, eob, sizeof(eob));
            std::memcpy(cand.recon, recon, sizeof(recon));
            best = cand;
            bestCoeffCount = 0;
            for (int t = 0; t < tuCount; ++t)
                bestCoeffCount += static_cast<int>(eob[t]);
        }
    }
    *out = best;
}

// P3-8j/P3-8k: independent chroma UV mode search for the 8-bit 4:2:0 keyframe
// 8x8, 16x16 and 64x64 lossy leaves. Mirrors search_best_independent_uv_mode
// (product_coding_loop.c:7466-7734) on the surface these leaves reach:
//   - lumaB 8 -> chroma bsize BLOCK_4X4, tx TX_4X4; lumaB 16 -> chroma bsize
//     BLOCK_8X8, tx TX_8X8; lumaB 64 -> chroma bsize BLOCK_32X32, tx
//     TX_32X32; ss_x = ss_y = 1; the reference call site admits every
//     sq_size < 128 block (product_coding_loop.c:9326, :9547) and
//     av1_get_max_uv_txsize(BLOCK_64X64, 1, 1) = TX_32X32;
//   - candidate set: the 13 UV modes (UV_DC_PRED..UV_PAETH_PRED) with the 7
//     angle deltas for the directional ones (allintra ENC_MR angular_pred_level
//     = 1, av1_use_angle_delta(BLOCK_8X8) = true): 8 * 7 + 5 = 61 candidates;
//   - fast loop: chroma variance (svt_aom_mefn_ptr[bsize_uv].vf: VAR(4,4),
//     VAR(8,8) or VAR(32,32)) summed over Cb and Cr, then the reference stable
//     selection sort (strict <); a partial edge 64x64 leaf scores only its
//     visible chroma region, matching the P3-8f luma-64 visible-region cost;
//   - full loop: the 16 lowest-SAD candidates plus UV_DC_PRED when it is not
//     among them (allintra highest layer uv_mode_nfl_count = 16 at uv_level 1,
//     uv_nic_scaling_num = 16; the reference appends DC and re-clamps);
//   - per candidate: predictor from the reconstructed chroma edges, the
//     decided chroma neighbour modes and the reference top-right/bottom-left
//     availability; UV-derived tx type (svt_aom_get_intra_uv_tx_type at
//     TX_4X4/TX_8X8/TX_32X32 under reduced_tx_set = 1; TX_32X32 folds to
//     DCT_DCT); forward transform, quantize, inverse add, reconstruction
//     chroma SSE << 4, cb/cr coefficient bits from txbEstimateCoeffBits
//     (frame-start default rate tables, zero skip/dc-sign contexts as in the
//     luma search) and the UV fast rate (uv_mode symbol at
//     [cfl_allowed][lumaRow], UV angle symbol, no palette, no CFL);
//   - lumaRow is the reference best_uv_mode row: the emitted luma mode for a
//     regular candidate, or fimode_to_intramode[fi] (definitions.h:1304) for a
//     filter-intra candidate (mode_decision.c:3323-3327);
//   - RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4), strict < in
//     full-loop order (ties keep the lower-SAD candidate).
// P3-8l: on the 8x8 and 16x16 leaves (DB 4/8, cfl_allowed = 1) the reference
// also runs CFL in the full loop and competes UV_CFL_PRED against the
// independent winner. When CFL does not win, the final UV mode is the
// independent best_uv_mode[luma row]; the 64x64 leaf (DB 32) has cfl_allowed
// = 0, so no CFL candidate is searched there.
template <int DB>
struct KeyframeChromaChoiceT {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    // P3-8l: CFL parameters (joint sign and (u << 4) | v magnitude index);
    // written as the writeCflAlphas pair right after the UV mode symbol when
    // uvMode == UV_CFL_PRED.
    int cflAlphaIdx = 0;
    int cflAlphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[DB * DB] = {}, dqU[DB * DB] = {}, qcV[DB * DB] = {},
                 dqV[DB * DB] = {};
    std::uint8_t predU[DB * DB] = {}, predV[DB * DB] = {};
};

// P3-8x: independent chroma UV mode search result for the 8-bit 4:2:2 keyframe
// 8x8/16x16 lossy leaves. The chroma block is CW x CH at half-width /
// full-height coordinates; eobU/eobV are the TX_8X16 (16x16 leaf, 128
// coefficients) or TX_4X8 (8x8 leaf, 32 coefficients) end-of-block positions.
template <int CW, int CH>
struct KeyframeChromaChoiceRectT {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    // P3-8y: CFL parameters (joint sign and (u << 4) | v magnitude index);
    // written as the writeCflAlphas pair right after the UV mode symbol when
    // uvMode == UV_CFL_PRED.
    int cflAlphaIdx = 0;
    int cflAlphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[CW * CH] = {}, dqU[CW * CH] = {}, qcV[CW * CH] = {}, dqV[CW * CH] = {};
    std::uint8_t predU[CW * CH] = {}, predV[CW * CH] = {};
};

// P3-8j: the two-buffer VAR(8, 8) variance (C_DEFAULT/variance.c:141-158
// variance_c through the VAR macro :184-190), the BLOCK_8X8 fast-loop metric.
std::uint32_t variancePair8x8(const std::uint8_t* a, const std::uint8_t* b,
                              std::uint32_t* sse) {
    int sum = 0;
    analysis::varianceCore(a, 8, b, 8, 8, 8, sse, &sum);
    return *sse -
           static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (8 * 8));
}

// P3-8s: the two-buffer VAR(16, 16) variance, the BLOCK_16X16 fast-loop
// metric (same accumulation and rounding as variancePair8x8 at 16x16).
std::uint32_t variancePair16x16(const std::uint8_t* a, const std::uint8_t* b,
                                std::uint32_t* sse) {
    int sum = 0;
    analysis::varianceCore(a, 16, b, 16, 16, 16, sse, &sum);
    return *sse -
           static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (16 * 16));
}

// P3-8k: the two-buffer VAR(32, 32) / VAR(32, 32) visible-region variance, the
// BLOCK_32X32 fast-loop metric. Both buffers are 32x32 rasters (row stride 32);
// only the top-left w x h window is scored, which is the whole block for a
// complete 64x64 leaf and the visible chroma region for a partial edge leaf.
std::uint32_t variancePair32x32Rect(const std::uint8_t* a, const std::uint8_t* b, int w, int h,
                                    std::uint32_t* sse) {
    int sum = 0;
    analysis::varianceCore(a, 32, b, 32, w, h, sse, &sum);
    return *sse -
           static_cast<std::uint32_t>((static_cast<std::int64_t>(sum) * sum) / (w * h));
}

template <int DB>
KeyframeChromaChoiceT<DB> chooseKeyframeChroma420(const KeyframeGridCtx& g, int px, int py,
                                                  int lumaRow, int lumaB, bool hasTop,
                                                  bool hasLeft,
                                                  const std::uint8_t* lumaRecon = nullptr,
                                                  int lumaStride = 0,
                                                  bool chroma444 = false) {
    KeyframeChromaChoiceT<DB> out;
    constexpr int kN = DB * DB;
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    // P3-8q/P3-8s: the same independent UV mode search mapped to the AV1-spec
    // 4:4:4 geometry. The pinned SVT reference hardcodes 4:2:0 chroma
    // subsampling (ss_x = ss_y = 1 in enc_intra_prediction.c:442-443 and
    // product_coding_loop.c:7466-7734), so this is a mapped extension, not a
    // verbatim SVT 4:4:4 path: for 4:4:4 (ss_x = ss_y = 0) an 8x8 luma leaf
    // has an 8x8 chroma block at luma coordinates (uvX = px, uvY = py), TX_8X8
    // (DB = 8, P3-8q), and a 16x16 luma leaf has a 16x16 chroma block at luma
    // coordinates, TX_16X16 (DB = 16, P3-8s); the reference availability is the
    // matching luma 8x8/16x16 table with the same frame-edge clamp on nTR/nBL
    // (g.cw/g.ch are W/H for 4:4:4). CFL is not searched here (no 4:4:4 CFL
    // path yet; the caller passes lumaRecon = nullptr and the CFL block is
    // gated off), while the emitted UV mode row is cfl_allowed = 1 for an
    // 8x8/16x16 block (rd_cost.c:483). getIntraUvFastRate's
    // hardcoded ss_x/ss_y only feeds its palette branch, which is disabled at
    // this call site, so its independent-mode + angle-delta rate is unchanged.
    const int uvX = chroma444 ? px : px / 2;
    const int uvY = chroma444 ? py : py / 2;
    // P3-8j: reference svt_av1_predict_intra_block scales the luma bsize with
    // svt_aom_scale_chroma_bsize (intra_prediction.c:2492-2544); BLOCK_8X8 and
    // BLOCK_16X16 hit the default arm, so the chroma availability tables are
    // has_tr_8x8/has_tr_16x16 and has_bl_8x8/has_bl_16x16 indexed with the
    // luma mi coordinates and ss_x = ss_y = 1. That is the same availability
    // the luma 8x8/16x16 predictors use (the plane_bw_unit/top_right_count_unit
    // comparisons reduce to the same table rows), so reuse those helpers.
    // (The P3-8i 4x4-chroma-bsize port was wrong here; 72x72 never exercised a
    // non-trivial table index because every 8x8 leaf sat on the edge. Fix-
    // forward: 8x8-leaf chroma availability is the luma 8x8 availability.)
    // P3-8k: a 64x64 leaf scales to BLOCK_32X32 with TX_32X32
    // (av1_get_max_uv_txsize(BLOCK_64X64, 1, 1)) and every 64x64 leaf origin is
    // 64-aligned, so blk_row_in_sb == 0 in the reference availability helpers:
    // have_top_right = have_top && right_available (px + 64 < tile right edge)
    // and have_bottom_left = 0 (intra_prediction.c:705-761, :967-1035). The
    // reference top-right count min(txwpx, xr) is limited to the tile edge by
    // the port's luma-64 rule; tileX1 - (px + 64) luma pixels are half as many
    // chroma pixels.
    const int chromaVisW = (g.cw - uvX) < DB ? (g.cw - uvX) : DB;
    const int chromaVisH = (g.ch - uvY) < DB ? (g.ch - uvY) : DB;
    int nTR = 0, nBL = 0;
    if constexpr (DB == 32) {
        if (hasTop && (px + 64) < g.tileX1) {
            const int availChroma = (g.tileX1 - (px + 64)) / 2;
            nTR = availChroma < DB ? availChroma : DB;
        }
    } else {
        const bool haveTR =
            keyframeGridTopRightPx(px, py, lumaB, g.tileX0, g.tileY0, g.tileX1, g.tileY1) > 0;
        const bool haveBL =
            keyframeGridBottomLeftPx(px, py, lumaB, g.tileX0, g.tileY0, g.tileX1, g.tileY1) > 0;
        // P3-8o: the reference limits the top-right and bottom-left chroma
        // reference counts to the frame edge: n_topright_px = clamp(xr, 0,
        // txwpx), n_bottomleft_px = clamp(yd, 0, txhpx) with
        // xr = cw - (uvX + DB) and yd = ch - (uvY + DB) (reconintra.c:1739-1754,
        // :1804-1820). The luma availability table can say have_tr/have_bl
        // while a partial right/bottom superblock column has fewer than DB
        // chroma pixels left (for example 88x72 or 72x88); P3-8i..P3-8l passed
        // DB and read zero plane padding.
        nTR = haveTR ? ((g.cw - (uvX + DB)) < DB ? (g.cw - (uvX + DB)) : DB) : 0;
        nBL = haveBL ? ((g.ch - (uvY + DB)) < DB ? (g.ch - (uvY + DB)) : DB) : 0;
    }
    const int nTop = hasTop ? chromaVisW : 0;
    const int nLeft = hasLeft ? chromaVisH : 0;
    std::uint8_t above[2][2 * DB] = {}, left[2][2 * DB] = {}, al[2] = {},
                srcBuf[2][kN] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& cs = comp ? *g.srcV : *g.srcU;
        const pixels::Plane& cr = comp ? *g.reconV : *g.reconU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr.at(uvX + i, uvY - 1);
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr.at(uvX - 1, uvY + i);
        al[comp] = (hasTop && hasLeft) ? cr.at(uvX - 1, uvY - 1) : 0;
        for (int y = 0; y < DB; ++y)
            for (int x = 0; x < DB; ++x)
                srcBuf[comp][y * DB + x] =
                    (x < chromaVisW && y < chromaVisH) ? cs.at(uvX + x, uvY + y) : 0;
    }
    const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
    const int aboveUv =
        hasTop ? g.uvModeAbove[uvmiCol] : static_cast<int>(intra::UV_DC_PRED);
    const int leftUv =
        hasLeft ? g.uvModeLeft[uvmiRow] : static_cast<int>(intra::UV_DC_PRED);
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint8_t pred[2][kN]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsUv(
                pred[comp], DB, static_cast<intra::UvPredictionMode>(c.uv), c.angle, DB, DB,
                al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx);
        }
    };
    // Fast loop: distortion only (chroma variance), then the reference sort.
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint8_t pred[2][kN] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        if constexpr (DB == 4) {
            fastCost[i] = analysis::variance4x4(pred[0], 4, srcBuf[0], 4, &sse) +
                          analysis::variance4x4(pred[1], 4, srcBuf[1], 4, &sse);
        } else if constexpr (DB == 8) {
            fastCost[i] = variancePair8x8(pred[0], srcBuf[0], &sse) +
                          variancePair8x8(pred[1], srcBuf[1], &sse);
        } else if constexpr (DB == 16) {
            fastCost[i] = variancePair16x16(pred[0], srcBuf[0], &sse) +
                          variancePair16x16(pred[1], srcBuf[1], &sse);
        } else {
            fastCost[i] = variancePair32x32Rect(pred[0], srcBuf[0], chromaVisW, chromaVisH,
                                                &sse) +
                          variancePair32x32Rect(pred[1], srcBuf[1], chromaVisW, chromaVisH,
                                                &sse);
        }
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i) {
        for (int j = i + 1; j < nCand; ++j) {
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
    // Full-loop candidate count: 16 lowest SAD, with UV_DC_PRED always tested.
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt = (DB == 4)   ? static_cast<int>(entropy::TX_4X4)
                          : (DB == 8) ? static_cast<int>(entropy::TX_8X8)
                          : (DB == 16) ? static_cast<int>(entropy::TX_16X16)
                                      : static_cast<int>(entropy::TX_32X32);
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint8_t pred[2][kN] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][kN] = {}, dq[2][kN] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint8_t rec[2][kN] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[kN];
            if constexpr (DB == 32) {
                // Partial edge leaf: zero residual outside the visible chroma
                // region, matching the P3-8f luma-64 cost and the emitter.
                for (int i = 0; i < kN; ++i) {
                    const int x = i % DB, y = i / DB;
                    res[i] = (x < chromaVisW && y < chromaVisH)
                                 ? static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i])
                                 : static_cast<std::int16_t>(0);
                }
            } else {
                for (int i = 0; i < kN; ++i) {
                    res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
                }
            }
            std::int32_t cb[kN] = {0};
            std::uint8_t blk[kN];
            std::memcpy(blk, pred[comp], sizeof(blk));
            if constexpr (DB == 4) {
                transforms::fwdTxfm2d4x4(res, cb, 4, tt);
                transforms::quantizeFp4x4(cb, g.qt, g.lscan4, qc[comp], dq[comp],
                                          &eob[comp]);
                transforms::invTxfm2dAdd4x4(dq[comp], blk, 4, tt);
            } else if constexpr (DB == 8) {
                transforms::fwdTxfm2d8x8(res, cb, 8, tt);
                transforms::quantizeFp8x8(cb, g.qt, g.uscan8, qc[comp], dq[comp],
                                          &eob[comp]);
                transforms::invTxfm2dAdd8x8(dq[comp], blk, 8, tt);
            } else if constexpr (DB == 16) {
                transforms::fwdTxfm2d16x16(res, cb, 16, tt);
                transforms::quantizeFp16x16(cb, g.qt, g.lscan16, qc[comp], dq[comp],
                                            &eob[comp]);
                transforms::invTxfm2dAdd16x16(dq[comp], blk, 16, tt);
            } else {
                transforms::fwdTxfm2d32x32(res, cb, 32, tt);
                transforms::quantizeFp32x32(cb, g.qt, g.uscan32, qc[comp], dq[comp],
                                            &eob[comp]);
                transforms::invTxfm2dAdd32x32(dq[comp], blk, 32, tt);
            }
            for (int i = 0; i < kN; ++i) {
                if constexpr (DB == 32) {
                    const int x = i % DB, y = i / DB;
                    if (x < chromaVisW && y < chromaVisH) {
                        const int d =
                            static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                        sse += static_cast<std::uint64_t>(d * d);
                    }
                } else {
                    const int d =
                        static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                    sse += static_cast<std::uint64_t>(d * d);
                }
                rec[comp][i] = blk[i];
            }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const std::int32_t lumaBsize = static_cast<std::int32_t>(
            lumaB == 64 ? entropy::BLOCK_64X64
                        : (lumaB == 16 ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8));
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, lumaBsize, lumaB, lumaB, px, py, false, 0, 0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(g.txtLambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out.uvMode = c.uv;
            out.angle = c.angle;
            out.txType = tt;
            out.eobU = eob[0];
            out.eobV = eob[1];
            std::memcpy(out.qcU, qc[0], sizeof(out.qcU));
            std::memcpy(out.dqU, dq[0], sizeof(out.dqU));
            std::memcpy(out.qcV, qc[1], sizeof(out.qcV));
            std::memcpy(out.dqV, dq[1], sizeof(out.dqV));
            std::memcpy(out.predU, rec[0], sizeof(out.predU));
            std::memcpy(out.predV, rec[1], sizeof(out.predV));
        }
    }
    // P3-8l: CFL chroma search for the 8-bit 4:2:0 keyframe 8x8/16x16 lossy
    // leaves (cfl_allowed = 1; allintra ENC_MR cfl_level = 1 -> itr_th = 2,
    // enc_mode_config.c:6469-6472). Mirrors the reference full-loop CFL path:
    // compute_cfl_ac_components (product_coding_loop.c:3633-3676) from the
    // leaf's luma reconstruction, md_cfl_rd_pick_alpha (:3500-3631) with
    // av1_cost_calc_cfl (:3327-3488), then the full-loop chroma result for the
    // chosen alphas and check_best_indepedant_cfl (:3850-3958): the
    // independent winner keeps the leaf only when it is strictly cheaper than
    // CFL, ties select CFL. The 64x64 leaf (DB == 32) has cfl_allowed = 0 and
    // never runs this block; P3-8u enables the same candidate on the 8-bit
    // 4:4:4 8x8/16x16 leaves (DB = 8/16, cfl_allowed = 1) with the mapped
    // full-resolution luma AC input (no 4:2:0 subsampling) and the leaf's
    // transform size (TX_8X8 / TX_16X16).
    if constexpr (DB == 4 || DB == 8 || DB == 16) {
        if (lumaRecon != nullptr) {
            // AC component of the CFL prediction: 4:2:0 luma subsampling then
            // average subtraction (intra_prediction.c:421-477). P3-8u maps the
            // 4:4:4 chroma leaves to full-resolution luma (luma << 3, no
            // subsampling; mapped extension, the pinned reference hardcodes
            // 4:2:0).
            std::int16_t acQ3[mdc::kCflBufSquare] = {0};
            if (chroma444) {
                mdc::cflLuma444Lbd(lumaRecon, lumaStride, acQ3, DB, DB);
            } else {
                mdc::cflLumaSubsampling420Lbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB);
            }
            const int log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4);
            mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db);
            // Base for the CFL prediction is the leaf's DC predictor.
            std::uint8_t dcPred[2][kN] = {};
            predict(cands[0], dcPred);
            struct CflPlane {
                std::uint16_t eob = 0;
                std::uint64_t sse = 0;
                std::uint64_t bits = 0;
                std::int32_t qc[kN] = {};
                std::int32_t dq[kN] = {};
                std::uint8_t rec[kN] = {};
            };
            std::uint8_t cflLevels[TX_PAD_2D];
            std::int8_t cflCoeffCtx[l16_rdo::kMaxTxSquare];
            l16_rdo::TxbEstimateCtx cflTc{};
            cflTc.me = &me;
            cflTc.mdsSubresStep = 0;
            cflTc.mdsFastCoeffEstLevel = 1;
            cflTc.levelsBuf = cflLevels;
            cflTc.coeffContexts = cflCoeffCtx;
            cflTc.lumaMode = 0;
            cflTc.filterIntraMode = 5;
            cflTc.isInter = false;
            cflTc.reducedTxSet = true;
            cflTc.lumaTxbSkipCtx = 0;
            cflTc.cbTxbSkipCtx = 0;
            cflTc.crTxbSkipCtx = 0;
            cflTc.lumaDcSignCtx = 0;
            cflTc.cbDcSignCtx = 0;
            cflTc.crDcSignCtx = 0;
            cflTc.allowUpdateCdf = 0;
            cflTc.fc = nullptr;
            cflTc.fcSyntax = nullptr;
            // One plane of av1_cost_calc_cfl / the final CFL full loop: predict
            // with the candidate alpha over the DC base, transform/quantize/
            // inverse with DCT_DCT at TX_4X4 or TX_8X8, and estimate the
            // plane's coefficient bits with the same context settings as the
            // independent loop.
            auto evalCflPlane = [&](int comp, std::int32_t alphaQ3, CflPlane* ev) {
                std::uint8_t cflPred[kN] = {};
                mdc::cflPredictLbd(acQ3, dcPred[comp], DB, cflPred, DB, alphaQ3, 8, DB, DB);
                std::int16_t res[kN];
                for (int i = 0; i < kN; ++i)
                    res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - cflPred[i]);
                std::int32_t cb[kN] = {};
                *ev = CflPlane{};
                const transforms::TxType tt = transforms::TxType::DCT_DCT;
                std::uint8_t blk[kN];
                std::memcpy(blk, cflPred, sizeof(blk));
                if constexpr (DB == 4) {
                    transforms::fwdTxfm2d4x4(res, cb, 4, tt);
                    transforms::quantizeFp4x4(cb, g.qt, g.lscan4, ev->qc, ev->dq, &ev->eob);
                    transforms::invTxfm2dAdd4x4(ev->dq, blk, 4, tt);
                } else if constexpr (DB == 8) {
                    transforms::fwdTxfm2d8x8(res, cb, 8, tt);
                    transforms::quantizeFp8x8(cb, g.qt, g.uscan8, ev->qc, ev->dq, &ev->eob);
                    transforms::invTxfm2dAdd8x8(ev->dq, blk, 8, tt);
                } else {
                    transforms::fwdTxfm2d16x16(res, cb, 16, tt);
                    transforms::quantizeFp16x16(cb, g.qt, g.lscan16, ev->qc, ev->dq, &ev->eob);
                    transforms::invTxfm2dAdd16x16(ev->dq, blk, 16, tt);
                }
                std::uint64_t sse = 0;
                for (int i = 0; i < kN; ++i) {
                    const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                    sse += static_cast<std::uint64_t>(d * d);
                    ev->rec[i] = blk[i];
                }
                ev->sse = sse;
                std::memset(cflLevels, 0, sizeof(cflLevels));
                std::memset(cflCoeffCtx, 0, sizeof(cflCoeffCtx));
                l16_rdo::TxbCoeffBufs bufs{};
                bufs.yBuffer = nullptr;
                bufs.uBuffer = (comp == 0) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
                bufs.vBuffer = (comp == 1) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
                l16_rdo::TxbEstimateIn tin{};
                tin.ctx = &cflTc;
                tin.bufs = &bufs;
                tin.yOrigin = 0;
                tin.cbOrigin = 0;
                tin.yEob = 0;
                tin.cbEob = (comp == 0) ? ev->eob : 0;
                tin.crEob = (comp == 1) ? ev->eob : 0;
                tin.txSize = txSizeInt;
                tin.txSizeUv = txSizeInt;
                tin.txType = 0;
                tin.txTypeUv = 0;  // DCT_DCT
                tin.componentType =
                    (comp == 0) ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
                l16_rdo::TxbEstimateOut tout{};
                l16_rdo::txbEstimateCoeffBits(tin, &tout);
                ev->bits = static_cast<std::uint64_t>(comp == 0 ? tout.cb : tout.cr);
            };
            const std::int64_t lambda = static_cast<std::int64_t>(g.txtLambda);
            const std::int64_t modeRd = RDCOST(
                lambda,
                static_cast<std::int64_t>(
                    me.intraUvModeFacBits[1][lumaRow][static_cast<int>(intra::UV_CFL_PRED)]),
                0);
            // md_cfl_rd_pick_alpha: per-plane zero-alpha initialization over
            // both joint signs of the other plane (CFL_SIGN_NEG = 1,
            // CFL_SIGN_POS = 2; PLANE_SIGN_TO_JOINT_SIGN :3494).
            std::uint64_t bestRdUv[CFL_JOINT_SIGNS][2];
            std::uint8_t bestC[CFL_JOINT_SIGNS][2];
            for (int plane = 0; plane < 2; ++plane) {
                CflPlane ev;
                evalCflPlane(plane, 0, &ev);
                for (int js = 0; js < CFL_JOINT_SIGNS; ++js) {
                    bestRdUv[js][plane] = ~0ULL;
                    bestC[js][plane] = 0;
                }
                const int jsNeg = (plane == 0) ? (0 * 3 + 1 - 1) : (1 * 3 + 0 - 1);
                const int jsPos = (plane == 0) ? (0 * 3 + 2 - 1) : (2 * 3 + 0 - 1);
                for (int js : {jsNeg, jsPos}) {
                    bestRdUv[js][plane] = static_cast<std::uint64_t>(RDCOST(
                        lambda,
                        static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][0]),
                        static_cast<std::int64_t>(ev.sse << 4)));
                }
            }
            // Alpha search: both planes, both nonzero signs, alphabet c = 0..15
            // with alpha = +-(c + 1); early exit at itr_th (2) as in
            // product_coding_loop.c:3542-3610.
            std::uint64_t bestRd = ~0ULL;
            int bestJointSign = 0;
            bool bestJointSignFound = false;
            constexpr std::uint8_t kCflItrTh = 2;
            for (int plane = 0; plane < 2; ++plane) {
                for (int pnSign = 1; pnSign < 3; ++pnSign) {
                    std::uint8_t progress = 0;
                    for (std::uint8_t c = 0; c < CFL_ALPHABET_SIZE; ++c) {
                        std::uint8_t flag = 0;
                        if (c > kCflItrTh && progress < c) break;
                        CflPlane ev;
                        evalCflPlane(plane, (pnSign == 2 ? 1 : -1) * (static_cast<int>(c) + 1), &ev);
                        for (std::uint8_t i = 0; i < 3; ++i) {
                            const int js =
                                (plane == 0) ? (pnSign * 3 + i - 1) : (i * 3 + pnSign - 1);
                            const std::uint64_t thisRd = static_cast<std::uint64_t>(RDCOST(
                                lambda,
                                static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][c]),
                                static_cast<std::int64_t>(ev.sse << 4)));
                            if (thisRd >= bestRdUv[js][plane]) continue;
                            bestRdUv[js][plane] = thisRd;
                            bestC[js][plane] = c;
                            flag = kCflItrTh;
                            if (bestRdUv[js][1 - plane] == ~0ULL) continue;
                            const std::uint64_t totalRd =
                                thisRd + static_cast<std::uint64_t>(modeRd) +
                                bestRdUv[js][1 - plane];
                            if (totalRd >= bestRd) continue;
                            bestRd = totalRd;
                            bestJointSign = js;
                            bestJointSignFound = true;
                        }
                        progress = static_cast<std::uint8_t>(progress + flag);
                    }
                }
            }
            std::uint8_t alphaIdx = 0;
            if (bestJointSignFound) {
                alphaIdx = static_cast<std::uint8_t>(
                    (bestC[bestJointSign][0] << CFL_ALPHABET_SIZE_LOG2) +
                    bestC[bestJointSign][1]);
            }
            const std::int32_t alphaU = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 0);
            const std::int32_t alphaV = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 1);
            // Final CFL full loop for both planes with the chosen alphas.
            CflPlane evU, evV;
            evalCflPlane(0, alphaU, &evU);
            evalCflPlane(1, alphaV, &evV);
            const std::uint64_t cflDist = evU.sse + evV.sse;
            const std::uint64_t cflBits = evU.bits + evV.bits;
            l16_rdo::IntraFastCandidate f{};
            f.mode = lumaRow;
            f.uvMode = static_cast<int>(intra::UV_CFL_PRED);
            f.angleDelta[0] = 0;
            f.angleDelta[1] = 0;
            f.filterIntraMode = 5;
            f.cflAlphaSigns = static_cast<std::int8_t>(bestJointSign);
            f.cflAlphaIdx = alphaIdx;
            f.useIntrabc = false;
            f.paletteSize[0] = -1;
            f.paletteSize[1] = -1;
            const std::int32_t lumaBsize = static_cast<std::int32_t>(
                lumaB == 64 ? entropy::BLOCK_64X64
                            : (lumaB == 16 ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8));
            const std::uint64_t uvRateCfl =
                static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
                    &me, f, lumaBsize, lumaB, lumaB, px, py, true, 0, 0));
            const std::uint64_t cflCost = static_cast<std::uint64_t>(RDCOST(
                lambda, static_cast<std::int64_t>(cflBits + uvRateCfl),
                static_cast<std::int64_t>(cflDist << 4)));
            // check_best_indepedant_cfl (:3885-3886): independent keeps the
            // leaf only when strictly cheaper; equal cost selects CFL.
            if (!haveBest || cflCost <= bestCost) {
                out.uvMode = static_cast<int>(intra::UV_CFL_PRED);
                out.angle = 0;
                out.txType = transforms::TxType::DCT_DCT;
                out.cflAlphaIdx = static_cast<int>(alphaIdx);
                out.cflAlphaSigns = bestJointSign;
                out.eobU = evU.eob;
                out.eobV = evV.eob;
                std::memcpy(out.qcU, evU.qc, sizeof(out.qcU));
                std::memcpy(out.dqU, evU.dq, sizeof(out.dqU));
                std::memcpy(out.qcV, evV.qc, sizeof(out.qcV));
                std::memcpy(out.dqV, evV.dq, sizeof(out.dqV));
                std::memcpy(out.predU, evU.rec, sizeof(out.predU));
                std::memcpy(out.predV, evV.rec, sizeof(out.predV));
            }
        }
    }
    return out;
}

// P3-8x: independent chroma UV mode search for the 8-bit 4:2:2 keyframe 8x8 and
// 16x16 lossy leaves. Mapped extension of the reference independent UV search
// (search_best_independent_uv_mode, product_coding_loop.c:7466-7734), which
// hardcodes 4:2:0 chroma subsampling (ss_x = ss_y = 1 in
// enc_intra_prediction.c:442-443). For 4:2:2 (ss_x = 1, ss_y = 0) a 16x16 luma
// leaf (LB = 16) has an 8x16 chroma block at (uvX = px / 2, uvY = py), bsize
// BLOCK_8X16, tx TX_8X16; an 8x8 leaf (LB = 8) has a 4x8 chroma block,
// BLOCK_4X8, tx TX_4X8. The mapped chroma availability is the luma 8x8/16x16
// have_tr / have_bl decision: svt_aom_intra_has_top_right and
// svt_aom_intra_has_bottom_left with ss_x = 1, ss_y = 0 have the same
// plane_bw_unit/top_right_count_unit and plane_bh_unit/bottom_left_count_unit
// ratios as the 4:2:0 case (intra_prediction.c:705-761, :967-1035), so the
// table lookup is the luma leaf's and the counts clamp to the chroma block
// size and frame edge. Candidate set, fast loop (VAR(8,16) / VAR(4,8) summed
// over Cb and Cr), stable selection sort, nfl = 16 + UV_DC_PRED, UV fast rate
// (cfl_allowed = 1 row, luma bsize BLOCK_16X16 / BLOCK_8X8), UV-derived tx
// type, TX_8X16/TX_4X8 forward/quantize/inverse and the coefficient-bit
// estimate mirror the 4:2:0 search above. P3-8y adds the CFL candidate when
// lumaRecon is non-null: mapped 4:2:2 AC input (horizontal luma pair average
// at Q3, cflLumaSubsampling422Lbd, then subtractAverage over CW x CH), the
// md_cfl_rd_pick_alpha search and the CFL full loop at DCT_DCT TX_8X16/TX_4X8
// compete UV_CFL_PRED against the independent winner (ties select CFL, as in
// check_best_indepedant_cfl :3850-3958).
template <int CW, int CH, int LB>
KeyframeChromaChoiceRectT<CW, CH> chooseKeyframeChroma422(const KeyframeGridCtx& g, int px,
                                                          int py, int lumaRow, bool hasTop,
                                                          bool hasLeft,
                                                          const std::uint8_t* lumaRecon = nullptr,
                                                          int lumaStride = 0) {
    KeyframeChromaChoiceRectT<CW, CH> out;
    constexpr int kN = CW * CH;
    const l16_rdo::MdRateEstimationContext& me = g.txtTables->me;
    const int uvX = px / 2, uvY = py;
    const int haveTRPx =
        keyframeGridTopRightPx(px, py, LB, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    const int haveBLPx =
        keyframeGridBottomLeftPx(px, py, LB, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    const int availRight = g.cw - (uvX + CW);
    const int availBottom = g.ch - (uvY + CH);
    const int nTR = (haveTRPx > 0 && availRight > 0) ? (availRight < CW ? availRight : CW) : 0;
    const int nBL = (haveBLPx > 0 && availBottom > 0) ? (availBottom < CH ? availBottom : CH) : 0;
    const int nTop = hasTop ? CW : 0;
    const int nLeft = hasLeft ? CH : 0;
    std::uint8_t above[2][2 * CW] = {}, left[2][2 * CH] = {}, al[2] = {}, srcBuf[2][kN] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& cs = comp ? *g.srcV : *g.srcU;
        const pixels::Plane& cr = comp ? *g.reconV : *g.reconU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr.at(uvX + i, uvY - 1);
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr.at(uvX - 1, uvY + i);
        al[comp] = (hasTop && hasLeft) ? cr.at(uvX - 1, uvY - 1) : 0;
        for (int y = 0; y < CH; ++y)
            for (int x = 0; x < CW; ++x)
                srcBuf[comp][y * CW + x] = cs.at(uvX + x, uvY + y);
    }
    const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
    const int aboveUv =
        hasTop ? g.uvModeAbove[uvmiCol] : static_cast<int>(intra::UV_DC_PRED);
    const int leftUv =
        hasLeft ? g.uvModeLeft[uvmiRow] : static_cast<int>(intra::UV_DC_PRED);
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint8_t pred[2][kN]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsUv(
                pred[comp], CW, static_cast<intra::UvPredictionMode>(c.uv), c.angle, CW, CH,
                al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx);
        }
    };
    // Fast loop: distortion only (chroma variance), then the reference sort.
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint8_t pred[2][kN] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        if constexpr (LB == 16) {
            fastCost[i] = analysis::variance8x16(pred[0], CW, srcBuf[0], CW, &sse) +
                          analysis::variance8x16(pred[1], CW, srcBuf[1], CW, &sse);
        } else {
            fastCost[i] = analysis::variance4x8(pred[0], CW, srcBuf[0], CW, &sse) +
                          analysis::variance4x8(pred[1], CW, srcBuf[1], CW, &sse);
        }
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i) {
        for (int j = i + 1; j < nCand; ++j) {
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
    // Full-loop candidate count: 16 lowest SAD, with UV_DC_PRED always tested.
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt = (LB == 16) ? static_cast<int>(entropy::TX_8X16)
                                     : static_cast<int>(entropy::TX_4X8);
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint8_t pred[2][kN] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][kN] = {}, dq[2][kN] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint8_t rec[2][kN] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[kN];
            for (int i = 0; i < kN; ++i) {
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
            }
            std::int32_t cb[kN] = {0};
            std::uint8_t blk[kN];
            std::memcpy(blk, pred[comp], sizeof(blk));
            if constexpr (LB == 16) {
                transforms::fwdTxfm2d8x16(res, cb, CW, tt);
                transforms::quantizeFp8x16(cb, g.qt, g.uscan8x16, qc[comp], dq[comp],
                                           &eob[comp]);
                transforms::invTxfm2dAdd8x16(dq[comp], blk, CW, tt);
            } else {
                transforms::fwdTxfm2d4x8(res, cb, CW, tt);
                transforms::quantizeFp4x8(cb, g.qt, g.uscan4x8, qc[comp], dq[comp],
                                          &eob[comp]);
                transforms::invTxfm2dAdd4x8(dq[comp], blk, CW, tt);
            }
            for (int i = 0; i < kN; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                rec[comp][i] = blk[i];
            }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const std::int32_t lumaBsize = static_cast<std::int32_t>(
            LB == 16 ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8);
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, lumaBsize, LB, LB, px, py, false, 0, 0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(g.txtLambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out.uvMode = c.uv;
            out.angle = c.angle;
            out.txType = tt;
            out.eobU = eob[0];
            out.eobV = eob[1];
            std::memcpy(out.qcU, qc[0], sizeof(out.qcU));
            std::memcpy(out.dqU, dq[0], sizeof(out.dqU));
            std::memcpy(out.qcV, qc[1], sizeof(out.qcV));
            std::memcpy(out.dqV, dq[1], sizeof(out.dqV));
            std::memcpy(out.predU, rec[0], sizeof(out.predU));
            std::memcpy(out.predV, rec[1], sizeof(out.predV));
        }
    }
    // P3-8y: CFL chroma search on the 8-bit 4:2:2 keyframe 8x8/16x16 lossy
    // leaves (cfl_allowed = 1; allintra ENC_MR cfl_level = 1 -> itr_th = 2,
    // enc_mode_config.c:6469-6472). Mapped extension: the pinned reference
    // only carries the 4:2:0 luma subsampling (intra_prediction.c:421-443),
    // so the AC input uses the horizontal-only 4:2:2 mapping
    // (cflLumaSubsampling422Lbd) followed by subtractAverage over the CW x CH
    // chroma block. The alpha search (md_cfl_rd_pick_alpha,
    // product_coding_loop.c:3500-3631), the per-plane full loop at DCT_DCT
    // TX_8X16/TX_4X8 (the CFL tx type, product_coding_loop.c:3750) and the
    // final compare with check_best_indepedant_cfl (:3850-3958; ties select
    // CFL) mirror the 4:2:0 CFL block in chooseKeyframeChroma420.
    if (lumaRecon != nullptr) {
        std::int16_t acQ3[mdc::kCflBufSquare] = {0};
        mdc::cflLumaSubsampling422Lbd(lumaRecon, lumaStride, acQ3, CW, CH);
        mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, (LB == 16) ? 7 : 5);
        std::uint8_t dcPred[2][kN] = {};
        predict(cands[0], dcPred);
        struct CflPlane {
            std::uint16_t eob = 0;
            std::uint64_t sse = 0;
            std::uint64_t bits = 0;
            std::int32_t qc[kN] = {};
            std::int32_t dq[kN] = {};
            std::uint8_t rec[kN] = {};
        };
        std::uint8_t cflLevels[TX_PAD_2D];
        std::int8_t cflCoeffCtx[l16_rdo::kMaxTxSquare];
        l16_rdo::TxbEstimateCtx cflTc{};
        cflTc.me = &me;
        cflTc.mdsSubresStep = 0;
        cflTc.mdsFastCoeffEstLevel = 1;
        cflTc.levelsBuf = cflLevels;
        cflTc.coeffContexts = cflCoeffCtx;
        cflTc.lumaMode = 0;
        cflTc.filterIntraMode = 5;
        cflTc.isInter = false;
        cflTc.reducedTxSet = true;
        cflTc.lumaTxbSkipCtx = 0;
        cflTc.cbTxbSkipCtx = 0;
        cflTc.crTxbSkipCtx = 0;
        cflTc.lumaDcSignCtx = 0;
        cflTc.cbDcSignCtx = 0;
        cflTc.crDcSignCtx = 0;
        cflTc.allowUpdateCdf = 0;
        cflTc.fc = nullptr;
        cflTc.fcSyntax = nullptr;
        auto evalCflPlane = [&](int comp, std::int32_t alphaQ3, CflPlane* ev) {
            std::uint8_t cflPred[kN] = {};
            mdc::cflPredictLbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, 8, CW, CH);
            std::int16_t res[kN];
            for (int i = 0; i < kN; ++i)
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - cflPred[i]);
            std::int32_t cb[kN] = {};
            *ev = CflPlane{};
            const transforms::TxType tt = transforms::TxType::DCT_DCT;
            std::uint8_t blk[kN];
            std::memcpy(blk, cflPred, sizeof(blk));
            if constexpr (LB == 16) {
                transforms::fwdTxfm2d8x16(res, cb, CW, tt);
                transforms::quantizeFp8x16(cb, g.qt, g.uscan8x16, ev->qc, ev->dq, &ev->eob);
                transforms::invTxfm2dAdd8x16(ev->dq, blk, CW, tt);
            } else {
                transforms::fwdTxfm2d4x8(res, cb, CW, tt);
                transforms::quantizeFp4x8(cb, g.qt, g.uscan4x8, ev->qc, ev->dq, &ev->eob);
                transforms::invTxfm2dAdd4x8(ev->dq, blk, CW, tt);
            }
            std::uint64_t sse = 0;
            for (int i = 0; i < kN; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                ev->rec[i] = blk[i];
            }
            ev->sse = sse;
            std::memset(cflLevels, 0, sizeof(cflLevels));
            std::memset(cflCoeffCtx, 0, sizeof(cflCoeffCtx));
            l16_rdo::TxbCoeffBufs bufs{};
            bufs.yBuffer = nullptr;
            bufs.uBuffer = (comp == 0) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
            bufs.vBuffer = (comp == 1) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
            l16_rdo::TxbEstimateIn tin{};
            tin.ctx = &cflTc;
            tin.bufs = &bufs;
            tin.yOrigin = 0;
            tin.cbOrigin = 0;
            tin.yEob = 0;
            tin.cbEob = (comp == 0) ? ev->eob : 0;
            tin.crEob = (comp == 1) ? ev->eob : 0;
            tin.txSize = txSizeInt;
            tin.txSizeUv = txSizeInt;
            tin.txType = 0;
            tin.txTypeUv = 0;  // DCT_DCT
            tin.componentType =
                (comp == 0) ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
            l16_rdo::TxbEstimateOut tout{};
            l16_rdo::txbEstimateCoeffBits(tin, &tout);
            ev->bits = static_cast<std::uint64_t>(comp == 0 ? tout.cb : tout.cr);
        };
        const std::int64_t lambda = static_cast<std::int64_t>(g.txtLambda);
        const std::int64_t modeRd = RDCOST(
            lambda,
            static_cast<std::int64_t>(
                me.intraUvModeFacBits[1][lumaRow][static_cast<int>(intra::UV_CFL_PRED)]),
            0);
        std::uint64_t bestRdUv[CFL_JOINT_SIGNS][2];
        std::uint8_t bestC[CFL_JOINT_SIGNS][2];
        for (int plane = 0; plane < 2; ++plane) {
            CflPlane ev;
            evalCflPlane(plane, 0, &ev);
            for (int js = 0; js < CFL_JOINT_SIGNS; ++js) {
                bestRdUv[js][plane] = ~0ULL;
                bestC[js][plane] = 0;
            }
            const int jsNeg = (plane == 0) ? (0 * 3 + 1 - 1) : (1 * 3 + 0 - 1);
            const int jsPos = (plane == 0) ? (0 * 3 + 2 - 1) : (2 * 3 + 0 - 1);
            for (int js : {jsNeg, jsPos}) {
                bestRdUv[js][plane] = static_cast<std::uint64_t>(RDCOST(
                    lambda,
                    static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][0]),
                    static_cast<std::int64_t>(ev.sse << 4)));
            }
        }
        std::uint64_t bestRd = ~0ULL;
        int bestJointSign = 0;
        bool bestJointSignFound = false;
        constexpr std::uint8_t kCflItrTh = 2;
        for (int plane = 0; plane < 2; ++plane) {
            for (int pnSign = 1; pnSign < 3; ++pnSign) {
                std::uint8_t progress = 0;
                for (std::uint8_t c = 0; c < CFL_ALPHABET_SIZE; ++c) {
                    std::uint8_t flag = 0;
                    if (c > kCflItrTh && progress < c) break;
                    CflPlane ev;
                    evalCflPlane(plane, (pnSign == 2 ? 1 : -1) * (static_cast<int>(c) + 1), &ev);
                    for (std::uint8_t i = 0; i < 3; ++i) {
                        const int js = (plane == 0) ? (pnSign * 3 + i - 1) : (i * 3 + pnSign - 1);
                        const std::uint64_t thisRd = static_cast<std::uint64_t>(RDCOST(
                            lambda,
                            static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][c]),
                            static_cast<std::int64_t>(ev.sse << 4)));
                        if (thisRd >= bestRdUv[js][plane]) continue;
                        bestRdUv[js][plane] = thisRd;
                        bestC[js][plane] = c;
                        flag = kCflItrTh;
                        if (bestRdUv[js][1 - plane] == ~0ULL) continue;
                        const std::uint64_t totalRd =
                            thisRd + static_cast<std::uint64_t>(modeRd) + bestRdUv[js][1 - plane];
                        if (totalRd >= bestRd) continue;
                        bestRd = totalRd;
                        bestJointSign = js;
                        bestJointSignFound = true;
                    }
                    progress = static_cast<std::uint8_t>(progress + flag);
                }
            }
        }
        std::uint8_t alphaIdx = 0;
        if (bestJointSignFound) {
            alphaIdx = static_cast<std::uint8_t>(
                (bestC[bestJointSign][0] << CFL_ALPHABET_SIZE_LOG2) + bestC[bestJointSign][1]);
        }
        const std::int32_t alphaU = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 0);
        const std::int32_t alphaV = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 1);
        CflPlane evU, evV;
        evalCflPlane(0, alphaU, &evU);
        evalCflPlane(1, alphaV, &evV);
        const std::uint64_t cflDist = evU.sse + evV.sse;
        const std::uint64_t cflBits = evU.bits + evV.bits;
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = static_cast<int>(intra::UV_CFL_PRED);
        f.angleDelta[0] = 0;
        f.angleDelta[1] = 0;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = static_cast<std::int8_t>(bestJointSign);
        f.cflAlphaIdx = alphaIdx;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const std::int32_t lumaBsize =
            static_cast<std::int32_t>(LB == 16 ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8);
        const std::uint64_t uvRateCfl = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, lumaBsize, LB, LB, px, py, true, 0, 0));
        const std::uint64_t cflCost = static_cast<std::uint64_t>(RDCOST(
            lambda, static_cast<std::int64_t>(cflBits + uvRateCfl),
            static_cast<std::int64_t>(cflDist << 4)));
        if (!haveBest || cflCost <= bestCost) {
            out.uvMode = static_cast<int>(intra::UV_CFL_PRED);
            out.angle = 0;
            out.txType = transforms::TxType::DCT_DCT;
            out.cflAlphaIdx = static_cast<int>(alphaIdx);
            out.cflAlphaSigns = bestJointSign;
            out.eobU = evU.eob;
            out.eobV = evV.eob;
            std::memcpy(out.qcU, evU.qc, sizeof(out.qcU));
            std::memcpy(out.dqU, evU.dq, sizeof(out.dqU));
            std::memcpy(out.qcV, evV.qc, sizeof(out.qcV));
            std::memcpy(out.dqV, evV.dq, sizeof(out.dqV));
            std::memcpy(out.predU, evU.rec, sizeof(out.predU));
            std::memcpy(out.predV, evV.rec, sizeof(out.predV));
        }
    }
    return out;
}

static void encodeKeyframeGridLeaf64(KeyframeGridCtx& g, int px, int py) {
    const int W = g.W, H = g.H;
    const int miRow = py / 4, miCol = px / 4;
    const int idx = g.leafIdx++;
    const bool hasTop = py > g.tileY0;
    const bool hasLeft = px > g.tileX0;
    const int aboveMode = hasTop ? g.modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
    const int leftMode = hasLeft ? g.modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
            g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
        }
    const int nTopPx = hasTop ? ((W - px) < 64 ? (W - px) : 64) : 0;
    const int nLeftPx = hasLeft ? ((H - py) < 64 ? (H - py) : 64) : 0;
    std::uint8_t above[65] = {0};
    std::uint8_t left[65] = {0};
    if (hasTop)
        for (int i = 0; i < nTopPx; ++i) above[i] = g.reconY->at(px + i, py - 1);
    if (hasLeft)
        for (int i = 0; i < nLeftPx; ++i) left[i] = g.reconY->at(px - 1, py + i);
    const std::uint8_t aboveLeft = (hasTop && hasLeft) ? g.reconY->at(px - 1, py - 1) : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
    nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
    std::uint8_t pred[4096] = {0};
    intra::buildIntraPredictors(pred, 64, intra::DC_PRED, 0, 64, 64, aboveLeft, above, nTopPx, 0,
                                left, nLeftPx, 0, nctx);
    const int vw = (W - px) < 64 ? (W - px) : 64;
    const int vh = (H - py) < 64 ? (H - py) : 64;
    if (g.lossless) {
        // P4-9: ONLY_4X4 lossless leaf. Mode symbols first (same keyframe
        // block modes as the lossy path), then luma 4x4 WHT TUs in raster
        // order, then chroma: all U 4x4 TUs in raster order, then all V TUs
        // (dav1d recon_b_intra: pl = 0 then pl = 1). Each 4x4 TU is
        // intra-predicted from the current reconstructed neighbours (per-TU
        // prediction, see emitLossless4x4TU); no txfm_partition/tx-size/
        // tx-type symbols under ONLY_4X4 (coded_lossless header skips the
        // tx_mode bit).
        if (g.emit) {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode,
                                   hasTop ? 1 : 0, aboveMode, &topCtx,
                                   &leftCtx);
            entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_64X64, entropy::DC_PRED, topCtx,
                                     leftCtx, 0);
            if (!g.monochrome) {
                entropy::writeUvMode(g.w, g.fc, 0, entropy::DC_PRED, entropy::UV_DC_PRED);
            }
        }
        if (g.eobsY) g.eobsY[idx] = 0xFFFF;
        for (int ty = 0; ty < vh; ty += 4)
            for (int tx = 0; tx < vw; tx += 4)
                emitLossless4x4TU(g, *g.srcY, *g.reconY, px + tx, py + ty,
                                  miRow + ty / 4, miCol + tx / 4, entropy::BLOCK_64X64,
                                  entropy::COMPONENT_LUMA, g.naY, g.lumaMiCols,
                                  g.lumaMiRows, g.tileX0, g.tileY0, false);
        if (g.monochrome) {
            if (g.eobsU) g.eobsU[idx] = 0xFFFF;
            if (g.eobsV) g.eobsV[idx] = 0xFFFF;
            return;
        }
        const int uvX = g.chroma444 ? px : px / 2;
        const int uvY = (g.chroma444 || g.chroma422) ? py : py / 2;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const int uvW = g.chroma444 ? vw : vw / 2;
        const int uvH = (g.chroma444 || g.chroma422) ? vh : vh / 2;
        const entropy::BlockSize cbs = g.chroma444
                                           ? entropy::BLOCK_64X64
                                           : (g.chroma422 ? entropy::BLOCK_32X64
                                                          : entropy::BLOCK_32X32);
        const int tileX0c = g.chroma444 ? g.tileX0 : g.tileX0 / 2;
        const int tileY0c = (g.chroma444 || g.chroma422) ? g.tileY0 : g.tileY0 / 2;
        // dav1d recon_b_intra: chroma pl = 0 then pl = 1 (all U 4x4 TUs in
        // raster order, then all V TUs), after the luma TUs; each chroma TU
        // is predicted from the current chroma recon with TU-relative
        // availability (tile origin in chroma pixels).
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            for (int ty = 0; ty < uvH; ty += 4)
                for (int tx = 0; tx < uvW; tx += 4)
                    emitLossless4x4TU(g, csrc, crecon, uvX + tx, uvY + ty,
                                      uvmiRow + ty / 4, uvmiCol + tx / 4,
                                      cbs,
                                      entropy::COMPONENT_CHROMA, cna, g.chromaMiCols,
                                      g.chromaMiRows, tileX0c, tileY0c, true);
        }
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    // P3-8f: the 13-mode intra luma search at BLOCK_64X64. The 64x64 luma
    // transform is the single TX_64X64 DCT_DCT (DCTONLY: no TXT search and no
    // tx-type symbol); filter-intra is not allowed at 64x64.
    const int topRightPx = (hasTop && (px + 64) < g.tileX1)
                               ? (((g.tileX1 - (px + 64)) < 64) ? (g.tileX1 - (px + 64)) : 64)
                               : 0;
    IntraModeChoice64 choice;
    if (g.qindex > 0 && g.txtTables) {
        chooseIntraLumaMode64(g, px, py, hasTop, hasLeft, nTopPx, nLeftPx, aboveLeft,
                              aboveMode, leftMode, topRightPx, &choice);
    } else {
        // q0 / no TXT tables: fixed DC predictor + DCT_DCT.
        std::memset(pred, 0, sizeof(pred));
        intra::buildIntraPredictors(pred, 64, intra::DC_PRED, 0, 64, 64, aboveLeft, above,
                                    nTopPx, 0, left, nLeftPx, 0, nctx);
        std::int16_t residual[4096] = {0};
        for (int y = 0; y < vh; ++y)
            for (int x = 0; x < vw; ++x)
                residual[y * 64 + x] = static_cast<std::int16_t>(
                    g.srcY->at(px + x, py + y) - pred[y * 64 + x]);
        std::int32_t cb[4096] = {0};
        transforms::fwdTxfm2d64x64(residual, cb, 64, transforms::TxType::DCT_DCT);
        std::int32_t cbTok[1024] = {0};
        for (int r32 = 0; r32 < 32; ++r32)
            for (int c32 = 0; c32 < 32; ++c32) cbTok[r32 * 32 + c32] = cb[r32 * 64 + c32];
        transforms::quantizeFp64x64Token(cbTok, g.qt, g.lscan32, choice.qc, choice.dq,
                                         &choice.eob);
        choice.mode = static_cast<int>(intra::DC_PRED);
        choice.angle = 0;
        std::memcpy(choice.pred, pred, sizeof(pred));
    }
    // P3-8k: independent chroma UV mode search on the 4:2:0 64x64 lossy leaf
    // (32x32 chroma block, TX_32X32). The UV fast-rate luma row is the emitted
    // luma mode; filter-intra is not allowed at 64x64 (mode_decision.c:3298).
    KeyframeChromaChoiceT<32> chroma;
    bool chromaChosen = false;
    if (!g.monochrome && !g.chroma444 && !g.chroma422 && g.txtTables != nullptr) {
        chroma = chooseKeyframeChroma420<32>(g, px, py, choice.mode, 64, hasTop, hasLeft);
        chromaChosen = true;
        const int uvmiColC = (px / 2) / 4, uvmiRowC = (py / 2) / 4;
        for (int rr = 0; rr < 8; ++rr)
            for (int cc = 0; cc < 8; ++cc) {
                g.uvModeAbove[uvmiColC + cc] = static_cast<std::uint8_t>(chroma.uvMode);
                g.uvModeLeft[uvmiRowC + rr] = static_cast<std::uint8_t>(chroma.uvMode);
            }
    }
    // P3-9b: luma transform-depth search (TX_MODE_SELECT). Full 64x64 leaves
    // inside the frame/tile search depths 0..2; partial edge blocks stay at
    // depth 0 (get_start_end_tx_depth end = 0). The luma mode/angle is the
    // depth-0 mode search winner; chroma is independent of the luma depth.
    LumaTxChoice64 ltx;
    buildLumaTxDepth0_64(choice, &ltx);
    {
        const bool lumaFullLeaf = (px + 64 <= W) && (py + 64 <= H);
        if (lumaFullLeaf && g.txDepthSearch && g.txModeSelect && !g.lossless &&
            g.qindex > 0 && g.txtTables != nullptr) {
            const int txCtx = entropy::kfTxSizeContext(
                g.txfmAbove + miCol, g.txfmLeft + miRow, hasTop ? 1 : 0, hasLeft ? 1 : 0,
                entropy::BLOCK_64X64);
            keyframeLumaTxSearch64(g, px, py, W, H, hasTop, hasLeft, aboveMode, leftMode,
                                   txCtx, choice, &ltx);
        }
    }
    for (int rr = 0; rr < 16; ++rr)
        for (int cc = 0; cc < 16; ++cc) {
            g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
            g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
        }
    {
        // P3-9b: luma coefficient storage is 4096 int32 per leaf: depth 0
        // writes the compacted 1024-slot TX_64X64 token domain at offset 0;
        // depth 1 writes four 1024-slot TX_32X32 TUs; depth 2 writes sixteen
        // 256-slot TX_16X16 TUs, both in raster order at tu * T * T.
        const int coeffN =
            (ltx.txDepth == 0) ? 1024 : (ltx.tuSize * ltx.tuSize);
        if (g.coeffsY)
            for (int t = 0; t < ltx.tuCount; ++t)
                for (int i = 0; i < coeffN; ++i)
                    g.coeffsY[(std::size_t)idx * 4096 + (std::size_t)t * coeffN + i] =
                        ltx.qc[(std::size_t)t * coeffN + i];
        if (g.eobsY) g.eobsY[idx] = ltx.eob[ltx.tuCount - 1];
        if (g.tuEobsY) {
            for (int t = 0; t < 16; ++t)
                g.tuEobsY[(std::size_t)idx * 16 + (std::size_t)t] =
                    (t < ltx.tuCount) ? ltx.eob[t] : static_cast<std::uint16_t>(0);
        }
        if (g.txDepthOut) g.txDepthOut[idx] = ltx.txDepth;
    }
    if (g.emit) {
        int topCtx = 0, leftCtx = 0;
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode,
                               hasTop ? 1 : 0, aboveMode, &topCtx,
                               &leftCtx);
        entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_64X64,
                                 static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                 leftCtx, choice.angle);
        if (!g.monochrome) {
            entropy::writeUvMode(g.w, g.fc, 0,
                                 static_cast<entropy::PredictionMode>(choice.mode),
                                 chromaChosen
                                     ? static_cast<entropy::UvPredictionMode>(chroma.uvMode)
                                     : entropy::UV_DC_PRED);
            if (chromaChosen) {
                entropy::writeUvAngleDelta(
                    g.w, g.fc, entropy::BLOCK_64X64,
                    static_cast<entropy::UvPredictionMode>(chroma.uvMode), chroma.angle);
            }
        }
        // P3-9a/P3-9b: TX_MODE_SELECT luma tx_size depth symbol after the mode
        // info and before the luma coefficients.
        if (g.txModeSelect && !g.lossless) {
            const entropy::TxSize lumaTx = (ltx.txDepth == 0)
                                               ? entropy::TX_64X64
                                               : (ltx.txDepth == 1 ? entropy::TX_32X32
                                                                   : entropy::TX_16X16);
            emitKeyframeTxSize(g, miRow, miCol, 64, lumaTx, entropy::BLOCK_64X64, hasTop,
                               hasLeft);
        }
        const entropy::PredictionMode lumaDir =
            static_cast<entropy::PredictionMode>(choice.mode);
        if (ltx.txDepth == 0) {
            entropy::writeBlockCoeffs(g.w, g.fc, g.naY, ltx.qc, g.lscan32,
                                      entropy::TX_64X64, entropy::BLOCK_64X64, ltx.eob[0],
                                      miRow, miCol, 1, lumaDir, entropy::COMPONENT_LUMA,
                                      entropy::DCT_DCT, g.qindex, 0, g.lumaMiCols,
                                      g.lumaMiRows);
        } else if (ltx.txDepth == 1) {
            int t = 0;
            for (int ty = 0; ty < 64; ty += 32)
                for (int tx = 0; tx < 64; tx += 32, ++t)
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, g.naY, ltx.qc + (std::size_t)t * 1024, g.lscan32,
                        entropy::TX_32X32, entropy::BLOCK_64X64, ltx.eob[t], miRow + ty / 4,
                        miCol + tx / 4, 1, lumaDir, entropy::COMPONENT_LUMA,
                        entropy::DCT_DCT, g.qindex, 0, g.lumaMiCols, g.lumaMiRows);
        } else {
            int t = 0;
            for (int ty = 0; ty < 64; ty += 16)
                for (int tx = 0; tx < 64; tx += 16, ++t)
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, g.naY, ltx.qc + (std::size_t)t * 256, g.lscan16,
                        entropy::TX_16X16, entropy::BLOCK_64X64, ltx.eob[t], miRow + ty / 4,
                        miCol + tx / 4, 1, lumaDir, entropy::COMPONENT_LUMA,
                        static_cast<entropy::TxType>(static_cast<int>(ltx.txType[t])),
                        g.qindex, 0, g.lumaMiCols, g.lumaMiRows);
        }
    }
    {
        for (int y = 0; y < vh; ++y)
            for (int x = 0; x < vw; ++x)
                g.reconY->at(px + x, py + y) = ltx.recon[y * 64 + x];
    }
    if (g.monochrome) {
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    if (g.chroma444) {
        // 4:4:4 lossy chroma: a 64x64 DC_PRED block at luma coordinates,
        // coded as four TX_32X32 DCT_DCT TUs per plane (AV1 caps chroma
        // transforms at 32x32). The decoder predicts each 32x32 chroma TU
        // from the current reconstruction (av1_predict_intra_block_facade
        // runs per TU), so each TU builds its own DC predictor from the
        // recon neighbours already written in raster order.
        const int uvX = px, uvY = py;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const int cwAvail = g.cw - uvX;
        const int chAvail = g.ch - uvY;
        const int uvw = cwAvail < 64 ? cwAvail : 64;
        const int uvh = chAvail < 64 ? chAvail : 64;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            int tuIdx = 0;
            for (int ty = 0; ty < uvh; ty += 32)
                for (int tx = 0; tx < uvw; tx += 32, ++tuIdx) {
                    const int tuW = (uvw - tx) < 32 ? (uvw - tx) : 32;
                    const int tuH = (uvh - ty) < 32 ? (uvh - ty) : 32;
                    const int txX = uvX + tx, txY = uvY + ty;
                    const bool tTop = txY > g.tileY0;
                    const bool tLeft = txX > g.tileX0;
                    const int nTop = tTop ? ((g.cw - txX) < 32 ? (g.cw - txX) : 32) : 0;
                    const int nLeft = tLeft ? ((g.ch - txY) < 32 ? (g.ch - txY) : 32) : 0;
                    std::uint8_t cAbove[32] = {0};
                    std::uint8_t cLeft[32] = {0};
                    if (tTop)
                        for (int i = 0; i < nTop; ++i) cAbove[i] = crecon.at(txX + i, txY - 1);
                    if (tLeft)
                        for (int i = 0; i < nLeft; ++i) cLeft[i] = crecon.at(txX - 1, txY + i);
                    const std::uint8_t cAl =
                        (tTop && tLeft) ? crecon.at(txX - 1, txY - 1) : 0;
                    intra::NeighborContext cNctx;
                    cNctx.aboveMode = intra::DC_PRED;
                    cNctx.leftMode = intra::DC_PRED;
                    std::uint8_t cPred[1024] = {0};
                    intra::buildIntraPredictorsUv(cPred, 32, intra::UV_DC_PRED, 0, 32, 32, cAl,
                                                  cAbove, nTop, 0, cLeft, nLeft, 0, cNctx);
                    std::int16_t cRes[1024] = {0};
                    for (int y = 0; y < tuH; ++y)
                        for (int x = 0; x < tuW; ++x)
                            cRes[y * 32 + x] = static_cast<std::int16_t>(
                                csrc.at(txX + x, txY + y) - cPred[y * 32 + x]);
                std::int32_t cCb[1024] = {0};
                transforms::fwdTxfm2d32x32(cRes, cCb, 32, transforms::TxType::DCT_DCT);
                std::int32_t cQc[1024] = {0}, cDq[1024] = {0};
                std::uint16_t cEob = 0;
                transforms::quantizeFp32x32(cCb, g.qt, g.uscan32, cQc, cDq, &cEob);
                if (ccoeffs)
                    for (int i = 0; i < 1024; ++i)
                        ccoeffs[((std::size_t)idx * 4 + (std::size_t)tuIdx) * 1024 + i] =
                            cQc[i];
                if (ceobs) ceobs[idx] = cEob;
                if (g.emit) {
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, cna, cQc, g.uscan32, entropy::TX_32X32,
                        entropy::BLOCK_64X64, cEob, uvmiRow + ty / 4, uvmiCol + tx / 4,
                        1, entropy::DC_PRED, entropy::COMPONENT_CHROMA, entropy::DCT_DCT,
                        g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
                    }
                    transforms::invTxfm2dAdd32x32(cDq, cPred, 32, transforms::TxType::DCT_DCT);
                    for (int y = 0; y < tuH; ++y)
                        for (int x = 0; x < tuW; ++x)
                            crecon.at(txX + x, txY + y) = cPred[y * 32 + x];
                }
        }
        return;
    }
    if (g.chroma422) {
        // 4:2:2 lossy chroma: a 64x64 luma leaf maps to a 32x64 chroma
        // block at luma coordinates (half width, full height). AV1's chroma
        // transform for a 64x64 luma block at 4:2:2 is TX_32X32, so each
        // plane is coded as two TX_32X32 DCT_DCT TUs stacked vertically.
        // Each TU predicts from the current chroma recon (the lower TU sees
        // the upper TU's reconstruction as its top edge).
        const int uvX = px / 2, uvY = py;
        const int cwAvail = g.cw - uvX;
        const int chAvail = g.ch - uvY;
        const int uvw = cwAvail < 32 ? cwAvail : 32;
        const int uvh = chAvail < 64 ? chAvail : 64;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            int tuIdx = 0;
            for (int ty = 0; ty < uvh; ty += 32, ++tuIdx) {
                const int tuW = uvw < 32 ? uvw : 32;
                const int tuH = (uvh - ty) < 32 ? (uvh - ty) : 32;
                const int txX = uvX, txY = uvY + ty;
                const bool tTop = txY > g.tileY0;
                const bool tLeft = txX > g.tileX0 / 2;
                const int nTop = tTop ? ((g.cw - txX) < 32 ? (g.cw - txX) : 32) : 0;
                const int nLeft = tLeft ? ((g.ch - txY) < 32 ? (g.ch - txY) : 32) : 0;
                std::uint8_t cAbove[33] = {0};
                std::uint8_t cLeft[33] = {0};
                if (tTop)
                    for (int i = 0; i < nTop; ++i) cAbove[i] = crecon.at(txX + i, txY - 1);
                if (tLeft)
                    for (int i = 0; i < nLeft; ++i) cLeft[i] = crecon.at(txX - 1, txY + i);
                const std::uint8_t cAl =
                    (tTop && tLeft) ? crecon.at(txX - 1, txY - 1) : 0;
                intra::NeighborContext cNctx;
                cNctx.aboveMode = intra::DC_PRED;
                cNctx.leftMode = intra::DC_PRED;
                std::uint8_t cPred[1024] = {0};
                intra::buildIntraPredictorsUv(cPred, 32, intra::UV_DC_PRED, 0, 32, 32, cAl,
                                              cAbove, nTop, 0, cLeft, nLeft, 0, cNctx);
                std::int16_t cRes[1024] = {0};
                for (int y = 0; y < tuH; ++y)
                    for (int x = 0; x < tuW; ++x)
                        cRes[y * 32 + x] = static_cast<std::int16_t>(
                            csrc.at(txX + x, txY + y) - cPred[y * 32 + x]);
                std::int32_t cCb[1024] = {0};
                std::int32_t cQc[1024] = {0}, cDq[1024] = {0};
                std::uint16_t cEob = 0;
                transforms::fwdTxfm2d32x32(cRes, cCb, 32, transforms::TxType::DCT_DCT);
                transforms::quantizeFp32x32(cCb, g.qt, g.uscan32, cQc, cDq, &cEob);
                if (ccoeffs)
                    for (int i = 0; i < 1024; ++i)
                        ccoeffs[((std::size_t)idx * 2 + (std::size_t)tuIdx) * 1024 + i] = cQc[i];
                if (ceobs) ceobs[idx] = cEob;
                if (g.emit) {
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, cna, cQc, g.uscan32, entropy::TX_32X32,
                        entropy::BLOCK_32X64, cEob, (uvY + ty) / 4, uvX / 4, 1,
                        entropy::DC_PRED, entropy::COMPONENT_CHROMA, entropy::DCT_DCT,
                        g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
                }
                transforms::invTxfm2dAdd32x32(cDq, cPred, 32, transforms::TxType::DCT_DCT);
                for (int y = 0; y < tuH; ++y)
                    for (int x = 0; x < tuW; ++x)
                        crecon.at(txX + x, txY + y) = cPred[y * 32 + x];
            }
        }
        return;
    }

    // ---- chroma (U then V, one 32x32 TU each) ----
    const int uvX = px / 2, uvY = py / 2;
    const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
    const int nTopUv = hasTop ? ((g.cw - uvX) < 32 ? (g.cw - uvX) : 32) : 0;
    const int nLeftUv = hasLeft ? ((g.ch - uvY) < 32 ? (g.ch - uvY) : 32) : 0;
    const int uvw = (g.cw - uvX) < 32 ? (g.cw - uvX) : 32;
    const int uvh = (g.ch - uvY) < 32 ? (g.ch - uvY) : 32;
    if (chromaChosen) {
        // P3-8k: searched UV mode. The search result carries the UV-derived
        // tx type (TX_32X32 -> DCT_DCT), the quantized coefficients, end-of-
        // block positions and the reconstructed chroma prediction (visible
        // region written back below).
        const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode)));
        const entropy::TxType uvTx =
            static_cast<entropy::TxType>(static_cast<int>(chroma.txType));
        for (int comp = 0; comp < 2; ++comp) {
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
            const std::uint8_t* crec = comp ? chroma.predV : chroma.predU;
            const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
            if (ccoeffs)
                for (int i = 0; i < 1024; ++i) ccoeffs[idx * 1024 + i] = cqc[i];
            if (ceobs) ceobs[idx] = ceob;
            if (g.emit) {
                entropy::writeBlockCoeffs(
                    g.w, g.fc, cna, cqc, g.uscan32, entropy::TX_32X32,
                    entropy::BLOCK_32X32, ceob, uvmiRow, uvmiCol, 1, uvDir,
                    entropy::COMPONENT_CHROMA, uvTx, g.qindex, 0, g.chromaMiCols,
                    g.chromaMiRows);
            }
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x) crecon.at(uvX + x, uvY + y) = crec[y * 32 + x];
        }
        return;
    }
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
        pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
        std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
        std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
        entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
        std::uint8_t cAbove[65] = {0};
        std::uint8_t cLeft[65] = {0};
        if (hasTop)
            for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
        if (hasLeft)
            for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
        const std::uint8_t cAl = (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
        intra::NeighborContext cNctx;
        cNctx.aboveMode = intra::DC_PRED;
        cNctx.leftMode = intra::DC_PRED;
        std::uint8_t cPred[1024] = {0};
        intra::buildIntraPredictorsUv(cPred, 32, intra::UV_DC_PRED, 0, 32, 32, cAl, cAbove,
                                      nTopUv, 0, cLeft, nLeftUv, 0, cNctx);
        std::int16_t cRes[1024] = {0};
        for (int y = 0; y < uvh; ++y)
            for (int x = 0; x < uvw; ++x)
                cRes[y * 32 + x] = static_cast<std::int16_t>(
                    csrc.at(uvX + x, uvY + y) - cPred[y * 32 + x]);
        std::int32_t cCb[1024] = {0};
        std::int32_t cQc[1024] = {0}, cDq[1024] = {0};
        std::uint16_t cEob = 0;
        transforms::fwdTxfm2d32x32(cRes, cCb, 32, transforms::TxType::DCT_DCT);
        transforms::quantizeFp32x32(cCb, g.qt, g.uscan32, cQc, cDq, &cEob);
        if (ccoeffs)
            for (int i = 0; i < 1024; ++i) ccoeffs[idx * 1024 + i] = cQc[i];
        if (ceobs) ceobs[idx] = cEob;
        if (g.emit) {
            entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.uscan32, entropy::TX_32X32,
                                      entropy::BLOCK_32X32, cEob, uvmiRow, uvmiCol, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, g.qindex, 0, g.chromaMiCols,
                                      g.chromaMiRows);
        }
        transforms::invTxfm2dAdd32x32(cDq, cPred, 32, transforms::TxType::DCT_DCT);
        for (int y = 0; y < uvh; ++y)
            for (int x = 0; x < uvw; ++x) crecon.at(uvX + x, uvY + y) = cPred[y * 32 + x];
    }
}

static void encodeKeyframeGridLeaf16(KeyframeGridCtx& g, int px, int py) {
    const int miRow = py / 4, miCol = px / 4;
    const int idx = g.leafIdx++;
    const bool hasTop = py > g.tileY0;
    const bool hasLeft = px > g.tileX0;
    const int aboveMode = hasTop ? g.modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
    const int leftMode = hasLeft ? g.modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
    // The geometry rule guarantees a full 16x16 block inside the frame, so the
    // reference edge counts nTopPx/nLeftPx reduce to B when the edge exists.
    const int nTopPx = hasTop ? 16 : 0;
    const int nLeftPx = hasLeft ? 16 : 0;
    std::uint8_t above[33] = {0};
    std::uint8_t left[33] = {0};
    if (hasTop)
        for (int i = 0; i < nTopPx; ++i) above[i] = g.reconY->at(px + i, py - 1);
    if (hasLeft)
        for (int i = 0; i < nLeftPx; ++i) left[i] = g.reconY->at(px - 1, py + i);
    const std::uint8_t aboveLeft = (hasTop && hasLeft) ? g.reconY->at(px - 1, py - 1) : 0;
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
    nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
    std::uint8_t pred[256] = {0};
    intra::buildIntraPredictors(pred, 16, intra::DC_PRED, 0, 16, 16, aboveLeft, above, nTopPx, 0,
                                left, nLeftPx, 0, nctx);
    if (g.lossless) {
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
            g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
        }
        if (g.emit) {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode,
                                   hasTop ? 1 : 0, aboveMode, &topCtx,
                                   &leftCtx);
            entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_16X16, entropy::DC_PRED, topCtx,
                                     leftCtx, 0);
            if (!g.monochrome) {
                // dav1d decode.c:1074-1075 / libaom: lossless CFL is allowed
                // only for 4x4 chroma blocks (luma 8x8); a 16x16 leaf has
                // 8x8 chroma, so cfl_allowed is 0 in lossless mode.
                entropy::writeUvMode(g.w, g.fc, 0, entropy::DC_PRED, entropy::UV_DC_PRED);
            }
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                            static_cast<std::uint32_t>(entropy::DC_PRED))) {
                entropy::odEcWriteSymbol(g.w, 0, g.fc->filter_intra_cdfs[entropy::BLOCK_16X16], 2);
            }
        }
        if (g.eobsY) g.eobsY[idx] = 0xFFFF;
        for (int ty = 0; ty < 16; ty += 4)
            for (int tx = 0; tx < 16; tx += 4)
                emitLossless4x4TU(g, *g.srcY, *g.reconY, px + tx, py + ty,
                                  miRow + ty / 4, miCol + tx / 4, entropy::BLOCK_16X16,
                                  entropy::COMPONENT_LUMA, g.naY, g.lumaMiCols,
                                  g.lumaMiRows, g.tileX0, g.tileY0, false);
        if (g.monochrome) {
            if (g.eobsU) g.eobsU[idx] = 0xFFFF;
            if (g.eobsV) g.eobsV[idx] = 0xFFFF;
            return;
        }
        const int uvX = g.chroma444 ? px : px / 2;
        const int uvY = (g.chroma444 || g.chroma422) ? py : py / 2;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const int uvW = g.chroma444 ? 16 : 8;
        const int uvH = (g.chroma444 || g.chroma422) ? 16 : 8;
        const entropy::BlockSize cbs =
            g.chroma444 ? entropy::BLOCK_16X16
                        : (g.chroma422 ? entropy::BLOCK_8X16 : entropy::BLOCK_8X8);
        const int tileX0c = g.chroma444 ? g.tileX0 : g.tileX0 / 2;
        const int tileY0c = (g.chroma444 || g.chroma422) ? g.tileY0 : g.tileY0 / 2;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            for (int ty = 0; ty < uvH; ty += 4)
                for (int tx = 0; tx < uvW; tx += 4)
                    emitLossless4x4TU(g, csrc, crecon, uvX + tx, uvY + ty,
                                      uvmiRow + ty / 4, uvmiCol + tx / 4,
                                      cbs,
                                      entropy::COMPONENT_CHROMA, cna, g.chromaMiCols,
                                      g.chromaMiRows, tileX0c, tileY0c, true);
        }
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    // ---- lossy luma: 16x16 intra mode search + P3-7a intra TXT on TX_16X16 ----
    // P3-8b: gather the above-right / bottom-left reference pixels the
    // directional predictors may use (reference availability tables).
    const int nTopRight =
        keyframeGridTopRightPx(px, py, 16, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    for (int i = 0; i < nTopRight; ++i)
        above[16 + i] = g.reconY->at(px + 16 + i, py - 1);
    const int nBottomLeft =
        keyframeGridBottomLeftPx(px, py, 16, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    for (int i = 0; i < nBottomLeft; ++i)
        left[16 + i] = g.reconY->at(px - 1, py + 16 + i);
    IntraModeChoice<16> choice;
    if (g.qindex > 0 && g.txtTables) {
        chooseIntraLumaMode<16>(g, px, py, hasTop, hasLeft, above, nTopPx, left, nLeftPx,
                                aboveLeft, aboveMode, leftMode, &choice);
    } else {
        intra::buildIntraPredictors(choice.pred, 16, intra::DC_PRED, 0, 16, 16, aboveLeft, above,
                                    nTopPx, 0, left, nLeftPx, 0, nctx);
        std::int16_t residual[256] = {0};
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                residual[y * 16 + x] = static_cast<std::int16_t>(
                    g.srcY->at(px + x, py + y) - choice.pred[y * 16 + x]);
        std::int32_t lb[256] = {0};
        transforms::fwdTxfm2d16x16(residual, lb, 16, transforms::TxType::DCT_DCT);
        transforms::quantizeFp16x16(lb, g.qt, g.lscan16, choice.qc, choice.dq, &choice.eob);
        choice.mode = static_cast<int>(intra::DC_PRED);
        choice.angle = 0;
        choice.txType = transforms::TxType::DCT_DCT;
    }
    // P3-8j: independent chroma UV mode search on the 4:2:0 16x16 lossy leaf
    // (8x8 chroma block, TX_8X8). Every 16x16 leaf is a complete block inside
    // the frame and its tile (an incomplete 16x16 node splits into 8x8 leaves).
    // P3-9c: 16x16 leaf luma transform-depth search (before chroma: the CFL
    // candidate derives its AC component from the winning luma reconstruction;
    // every 16x16 leaf is a full block inside the frame and tile).
    LumaTxChoiceT<16> ltx;
    buildLumaTxDepth0<16>(choice, &ltx);
    if (g.txDepthSearch && g.txModeSelect && g.qindex > 0 && g.txtTables != nullptr &&
        px + 16 <= g.W && py + 16 <= g.H) {
        const int txCtx = entropy::kfTxSizeContext(
            g.txfmAbove + miCol, g.txfmLeft + miRow, hasTop ? 1 : 0, hasLeft ? 1 : 0,
            entropy::BLOCK_16X16);
        keyframeLumaTxSearchT<16>(g, px, py, hasTop, hasLeft, aboveMode, leftMode, txCtx,
                                  choice, &ltx);
    }
    std::uint8_t lumaRec[256] = {0};
    for (int i = 0; i < 256; ++i) lumaRec[i] = ltx.recon[i];
    KeyframeChromaChoiceT<8> chroma;
    bool chromaChosen = false;
    // P3-8s: independent chroma UV mode search on the 16x16 4:4:4 lossy leaf
    // (16x16 chroma block at luma coordinates, TX_16X16). P3-8u adds the CFL
    // candidate on the same leaf (cfl_allowed = 1) from the leaf's luma
    // reconstruction (full-resolution 4:4:4 AC, DB = 16 / TX_16X16).
    KeyframeChromaChoiceT<16> chroma444Choice;
    bool chroma444Chosen = false;
    if (!g.monochrome && g.chroma444 && g.txtTables != nullptr) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma444Choice =
            chooseKeyframeChroma420<16>(g, px, py, uvRow, 16, hasTop, hasLeft, lumaRec, 16, true);
        chroma444Chosen = true;
    }
    // P3-8x: independent chroma UV mode search on the 16x16 4:2:2 lossy leaf
    // (8x16 chroma block at half-width/full-height coordinates, TX_8X16).
    // P3-8y adds the CFL candidate on the same leaf from the leaf's luma
    // reconstruction (mapped 4:2:2 horizontal-pair AC, CW = 8 / CH = 16).
    KeyframeChromaChoiceRectT<8, 16> chroma422Choice;
    bool chroma422Chosen = false;
    if (!g.monochrome && g.chroma422 && g.txtTables != nullptr) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma422Choice =
            chooseKeyframeChroma422<8, 16, 16>(g, px, py, uvRow, hasTop, hasLeft, lumaRec, 16);
        chroma422Chosen = true;
    }
    if (!g.monochrome && !g.chroma444 && !g.chroma422 && g.txtTables != nullptr &&
        px + 16 <= g.tileX1 && py + 16 <= g.tileY1) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma = chooseKeyframeChroma420<8>(g, px, py, uvRow, 16, hasTop, hasLeft, lumaRec, 16);
        chromaChosen = true;
    }
    for (int rr = 0; rr < 4; ++rr)
        for (int cc = 0; cc < 4; ++cc) {
            g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
            g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
        }
    {
        // P3-9c: 16x16 leaf luma storage is 256 int32 at the leaf slot:
        // depth 0 = one 256-entry TX_16X16; depth 1 = four 64-entry TX_8X8 TUs;
        // depth 2 = sixteen 16-entry TX_4X4 TUs, at tu * T * T.
        const int per = ltx.tuSize * ltx.tuSize;
        if (g.coeffsY)
            for (int t = 0; t < ltx.tuCount; ++t)
                for (int i = 0; i < per; ++i)
                    g.coeffsY[(std::size_t)idx * 4096 + (std::size_t)t * per + i] =
                        ltx.qc[(std::size_t)t * per + i];
        if (g.eobsY) g.eobsY[idx] = ltx.eob[ltx.tuCount - 1];
        if (g.tuEobsY) {
            for (int t = 0; t < 16; ++t)
                g.tuEobsY[(std::size_t)idx * 16 + (std::size_t)t] =
                    (t < ltx.tuCount) ? ltx.eob[t] : static_cast<std::uint16_t>(0);
        }
        if (g.txDepthOut) g.txDepthOut[idx] = ltx.txDepth;
    }
    if (g.emit) {
        int topCtx = 0, leftCtx = 0;
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode,
                               hasTop ? 1 : 0, aboveMode, &topCtx,
                               &leftCtx);
        entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_16X16,
                                 static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                 leftCtx, choice.angle);
        if (!g.monochrome) {
            // cfl_allowed = (bwidth <= 32 && bheight <= 32) = 1 (:5032)
            const int cflAllowed = 1;
            const int chosenUv =
                chromaChosen
                    ? chroma.uvMode
                    : (chroma444Chosen ? chroma444Choice.uvMode
                                       : (chroma422Chosen ? chroma422Choice.uvMode
                                                          : static_cast<int>(entropy::UV_DC_PRED)));
            const int chosenAngle = chromaChosen
                                        ? chroma.angle
                                        : (chroma444Chosen
                                               ? chroma444Choice.angle
                                               : (chroma422Chosen ? chroma422Choice.angle : 0));
            entropy::writeUvMode(g.w, g.fc, cflAllowed,
                                 static_cast<entropy::PredictionMode>(choice.mode),
                                 static_cast<entropy::UvPredictionMode>(chosenUv));
            if (chromaChosen || chroma444Chosen || chroma422Chosen) {
                if (chosenUv == static_cast<int>(entropy::UV_CFL_PRED)) {
                    const int cflIdx =
                        chromaChosen
                            ? chroma.cflAlphaIdx
                            : (chroma444Chosen ? chroma444Choice.cflAlphaIdx
                                               : chroma422Choice.cflAlphaIdx);
                    const int cflSigns =
                        chromaChosen
                            ? chroma.cflAlphaSigns
                            : (chroma444Chosen ? chroma444Choice.cflAlphaSigns
                                               : chroma422Choice.cflAlphaSigns);
                    entropy::writeCflAlphas(g.w, g.fc, cflIdx, cflSigns);
                }
                entropy::writeUvAngleDelta(
                    g.w, g.fc, entropy::BLOCK_16X16,
                    static_cast<entropy::UvPredictionMode>(chosenUv), chosenAngle);
            }
        }
        // filter_intra pair (entropy_coding.c:5047-5059): allowed for DC_PRED
        // at bsize <= 32x32 with the SPS filter_intra_level = 1. The flag and,
        // when set, the filter mode are written as a pair; regular candidates
        // carry the sentinel and emit flag 0.
        if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                        static_cast<std::uint32_t>(choice.mode))) {
            entropy::writeFilterIntra(
                g.w, g.fc, entropy::BLOCK_16X16,
                static_cast<entropy::FilterIntraMode>(choice.filterIntra));
        }
        // P3-9a/P3-9c: TX_MODE_SELECT luma tx_size depth symbol after the mode
        // info (filter-intra pair) and before the luma coefficients.
        if (g.txModeSelect && !g.lossless) {
            const entropy::TxSize lumaTx = (ltx.txDepth == 0) ? entropy::TX_16X16
                                          : (ltx.txDepth == 1) ? entropy::TX_8X8
                                                               : entropy::TX_4X4;
            emitKeyframeTxSize(g, miRow, miCol, 16, lumaTx, entropy::BLOCK_16X16,
                               hasTop, hasLeft);
        }
        // P3-8g: the luma TXT/coefficient tx-type context uses the mapped
        // filter-intra direction for FI candidates (common_utils.c:33).
        const int intraDir =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? static_cast<int>(l16_rdo::fimodeToIntradir[choice.filterIntra])
                : choice.mode;
        if (ltx.txDepth == 0) {
            entropy::writeBlockCoeffs(
                g.w, g.fc, g.naY, ltx.qc, g.lscan16, entropy::TX_16X16,
                entropy::BLOCK_16X16, ltx.eob[0], miRow, miCol, 1,
                static_cast<entropy::PredictionMode>(intraDir), entropy::COMPONENT_LUMA,
                static_cast<entropy::TxType>(static_cast<int>(ltx.txType[0])), g.qindex, 0,
                g.lumaMiCols, g.lumaMiRows);
        } else if (ltx.txDepth == 1) {
            int t = 0;
            for (int ty = 0; ty < 16; ty += 8)
                for (int tx = 0; tx < 16; tx += 8, ++t)
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, g.naY, ltx.qc + (std::size_t)t * 64, g.uscan8,
                        entropy::TX_8X8, entropy::BLOCK_16X16, ltx.eob[t], miRow + ty / 4,
                        miCol + tx / 4, 1, static_cast<entropy::PredictionMode>(intraDir),
                        entropy::COMPONENT_LUMA,
                        static_cast<entropy::TxType>(static_cast<int>(ltx.txType[t])),
                        g.qindex, 0, g.lumaMiCols, g.lumaMiRows);
        } else {
            int t = 0;
            for (int ty = 0; ty < 16; ty += 4)
                for (int tx = 0; tx < 16; tx += 4, ++t)
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, g.naY, ltx.qc + (std::size_t)t * 16, g.lscan4,
                        entropy::TX_4X4, entropy::BLOCK_16X16, ltx.eob[t], miRow + ty / 4,
                        miCol + tx / 4, 1, static_cast<entropy::PredictionMode>(intraDir),
                        entropy::COMPONENT_LUMA,
                        static_cast<entropy::TxType>(static_cast<int>(ltx.txType[t])),
                        g.qindex, 0, g.lumaMiCols, g.lumaMiRows);
        }
    }
    {
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) g.reconY->at(px + x, py + y) = lumaRec[y * 16 + x];
    }
    if (g.monochrome) {
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    if (g.chroma444) {
        const int uvX = px, uvY = py;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        if (chroma444Chosen) {
            // P3-8s: searched UV mode on a 16x16 4:4:4 leaf. TX_16X16, the
            // UV-derived tx type, the searched angle delta and the
            // reconstructed chroma prediction all come from the choice; the
            // chroma mi mode arrays carry the mode for the neighbour filt-type
            // context of later leaves (4x4 chroma mi for a 16x16 block).
            for (int rr = 0; rr < 4; ++rr)
                for (int cc = 0; cc < 4; ++cc) {
                    g.uvModeAbove[uvmiCol + cc] =
                        static_cast<std::uint8_t>(chroma444Choice.uvMode);
                    g.uvModeLeft[uvmiRow + rr] =
                        static_cast<std::uint8_t>(chroma444Choice.uvMode);
                }
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(chroma444Choice.uvMode)));
            for (int comp = 0; comp < 2; ++comp) {
                pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
                std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
                std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
                const std::int32_t* cqc = comp ? chroma444Choice.qcV : chroma444Choice.qcU;
                const std::uint8_t* crec = comp ? chroma444Choice.predV : chroma444Choice.predU;
                const std::uint16_t ceob = comp ? chroma444Choice.eobV : chroma444Choice.eobU;
                if (ccoeffs)
                    for (int i = 0; i < 256; ++i)
                        ccoeffs[(std::size_t)idx * 4096 + i] = cqc[i];
                if (ceobs) ceobs[idx] = ceob;
                if (g.emit) {
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, cna, cqc, g.lscan16, entropy::TX_16X16,
                        entropy::BLOCK_16X16, ceob, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(static_cast<int>(chroma444Choice.txType)),
                        g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
                }
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x)
                        crecon.at(uvX + x, uvY + y) = crec[y * 16 + x];
            }
            return;
        }
        // 4:4:4 lossy chroma fallback when the search did not run (no text
        // tables): a 16x16 DC_PRED block at luma coordinates coded as one
        // TX_16X16 DCT_DCT TU per plane (AV1 chroma max tx for a 16x16 4:4:4
        // block is TX_16X16).
        const int nTopUv = hasTop ? 16 : 0;
        const int nLeftUv = hasLeft ? 16 : 0;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            std::uint8_t cAbove[17] = {0};
            std::uint8_t cLeft[17] = {0};
            if (hasTop)
                for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
            if (hasLeft)
                for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
            const std::uint8_t cAl = (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
            intra::NeighborContext cNctx;
            cNctx.aboveMode = intra::DC_PRED;
            cNctx.leftMode = intra::DC_PRED;
            std::uint8_t cPred[256] = {0};
            intra::buildIntraPredictorsUv(cPred, 16, intra::UV_DC_PRED, 0, 16, 16, cAl, cAbove,
                                          nTopUv, 0, cLeft, nLeftUv, 0, cNctx);
            std::int16_t cRes[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    cRes[y * 16 + x] = static_cast<std::int16_t>(
                        csrc.at(uvX + x, uvY + y) - cPred[y * 16 + x]);
            std::int32_t cCb[256] = {0}, cQc[256] = {0}, cDq[256] = {0};
            std::uint16_t cEob = 0;
            transforms::fwdTxfm2d16x16(cRes, cCb, 16, transforms::TxType::DCT_DCT);
            transforms::quantizeFp16x16(cCb, g.qt, g.lscan16, cQc, cDq, &cEob);
            if (ccoeffs)
                for (int i = 0; i < 256; ++i)
                    ccoeffs[(std::size_t)idx * 4096 + i] = cQc[i];
            if (ceobs) ceobs[idx] = cEob;
            if (g.emit) {
                entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.lscan16, entropy::TX_16X16,
                                          entropy::BLOCK_16X16, cEob, uvmiRow, uvmiCol, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          entropy::DCT_DCT, g.qindex, 0, g.chromaMiCols,
                                          g.chromaMiRows);
            }
            transforms::invTxfm2dAdd16x16(cDq, cPred, 16, transforms::TxType::DCT_DCT);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) crecon.at(uvX + x, uvY + y) = cPred[y * 16 + x];
        }
        return;
    }
    if (g.chroma422) {
        if (chroma422Chosen) {
            // P3-8x: searched independent UV mode on a 16x16 4:2:2 leaf.
            // TX_8X16, the UV-derived tx type, the searched angle delta and
            // the reconstructed chroma prediction all come from the choice;
            // the chroma mi mode arrays carry the mode for the neighbour
            // filt-type context of later leaves (2x4 chroma mi units for an
            // 8x16 chroma block).
            const int uvX = px / 2, uvY = py;
            const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
            for (int rr = 0; rr < 4; ++rr)
                for (int cc = 0; cc < 2; ++cc) {
                    g.uvModeAbove[uvmiCol + cc] =
                        static_cast<std::uint8_t>(chroma422Choice.uvMode);
                    g.uvModeLeft[uvmiRow + rr] =
                        static_cast<std::uint8_t>(chroma422Choice.uvMode);
                }
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(chroma422Choice.uvMode)));
            for (int comp = 0; comp < 2; ++comp) {
                pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
                std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
                std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
                const std::int32_t* cqc = comp ? chroma422Choice.qcV : chroma422Choice.qcU;
                const std::uint8_t* crec = comp ? chroma422Choice.predV : chroma422Choice.predU;
                const std::uint16_t ceob = comp ? chroma422Choice.eobV : chroma422Choice.eobU;
                if (ccoeffs)
                    for (int i = 0; i < 128; ++i) ccoeffs[idx * 2048 + i] = cqc[i];
                if (ceobs) ceobs[idx] = ceob;
                if (g.emit) {
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, cna, cqc, g.uscan8x16, entropy::TX_8X16,
                        entropy::BLOCK_8X16, ceob, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(static_cast<int>(chroma422Choice.txType)),
                        g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
                }
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 8; ++x) crecon.at(uvX + x, uvY + y) = crec[y * 8 + x];
            }
            return;
        }
        // 4:2:2 lossy chroma at a 16x16 leaf: an 8x16 chroma block at
        // half-width/full-height coordinates, coded as one TX_8X16 DCT_DCT
        // TU per plane (AV1 chroma tx for BS_16X16 at 4:2:2 is TX_8X16).
        const int uvX = px / 2, uvY = py;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const int nTopUv = hasTop ? ((g.cw - uvX) < 8 ? (g.cw - uvX) : 8) : 0;
        const int nLeftUv = hasLeft ? ((g.ch - uvY) < 16 ? (g.ch - uvY) : 16) : 0;
        const int uvw = (g.cw - uvX) < 8 ? (g.cw - uvX) : 8;
        const int uvh = (g.ch - uvY) < 16 ? (g.ch - uvY) : 16;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            std::uint8_t cAbove[9] = {0};
            std::uint8_t cLeft[17] = {0};
            if (hasTop)
                for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
            if (hasLeft)
                for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
            const std::uint8_t cAl = (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
            intra::NeighborContext cNctx;
            cNctx.aboveMode = intra::DC_PRED;
            cNctx.leftMode = intra::DC_PRED;
            std::uint8_t cPred[128] = {0};
            intra::buildIntraPredictorsUv(cPred, 8, intra::UV_DC_PRED, 0, 8, 16, cAl, cAbove,
                                          nTopUv, 0, cLeft, nLeftUv, 0, cNctx);
            std::int16_t cRes[128] = {0};
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x)
                    cRes[y * 8 + x] = static_cast<std::int16_t>(
                        csrc.at(uvX + x, uvY + y) - cPred[y * 8 + x]);
            std::int32_t cCb[128] = {0}, cQc[128] = {0}, cDq[128] = {0};
            std::uint16_t cEob = 0;
            transforms::fwdTxfm2d8x16(cRes, cCb, 8, transforms::TxType::DCT_DCT);
            transforms::quantizeFp8x16(cCb, g.qt, g.uscan8x16, cQc, cDq, &cEob);
            if (ccoeffs)
                for (int i = 0; i < 128; ++i) ccoeffs[idx * 2048 + i] = cQc[i];
            if (ceobs) ceobs[idx] = cEob;
            if (g.emit) {
                entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.uscan8x16,
                                          entropy::TX_8X16, entropy::BLOCK_8X16, cEob,
                                          uvmiRow, uvmiCol, 1, entropy::DC_PRED,
                                          entropy::COMPONENT_CHROMA, entropy::DCT_DCT,
                                          g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
            }
            transforms::invTxfm2dAdd8x16(cDq, cPred, 8, transforms::TxType::DCT_DCT);
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x) crecon.at(uvX + x, uvY + y) = cPred[y * 8 + x];
        }
        return;
    }
    // ---- chroma 8x8 at 4:2:0: searched UV mode, or UV_DC_PRED fallback ----
    const int uvX = px / 2, uvY = py / 2;
    const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
    if (chromaChosen) {
        // P3-8j: 4:2:0 lossy chroma uses the searched UV mode (8x8 TX_8X8) and
        // its UV-derived tx type; the chroma mi mode arrays carry the mode for
        // the neighbour filt-type context of later leaves.
        for (int rr = 0; rr < 2; ++rr)
            for (int cc = 0; cc < 2; ++cc) {
                g.uvModeAbove[uvmiCol + cc] = static_cast<std::uint8_t>(chroma.uvMode);
                g.uvModeLeft[uvmiRow + rr] = static_cast<std::uint8_t>(chroma.uvMode);
            }
        for (int comp = 0; comp < 2; ++comp) {
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
            const std::uint8_t* crec = comp ? chroma.predV : chroma.predU;
            const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
            if (ccoeffs)
                for (int i = 0; i < 64; ++i) ccoeffs[idx * 1024 + i] = cqc[i];
            if (ceobs) ceobs[idx] = ceob;
            if (g.emit) {
                entropy::writeBlockCoeffs(
                    g.w, g.fc, cna, cqc, g.uscan8, entropy::TX_8X8, entropy::BLOCK_8X8, ceob,
                    uvmiRow, uvmiCol, 1,
                    static_cast<entropy::PredictionMode>(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode))),
                    entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma.txType)), g.qindex,
                    0, g.chromaMiCols, g.chromaMiRows);
            }
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) crecon.at(uvX + x, uvY + y) = crec[y * 8 + x];
        }
        return;
    }
    const int nTopUv = hasTop ? ((g.cw - uvX) < 8 ? (g.cw - uvX) : 8) : 0;
    const int nLeftUv = hasLeft ? ((g.ch - uvY) < 8 ? (g.ch - uvY) : 8) : 0;
    const int uvw = (g.cw - uvX) < 8 ? (g.cw - uvX) : 8;
    const int uvh = (g.ch - uvY) < 8 ? (g.ch - uvY) : 8;
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
        pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
        std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
        std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
        entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
        std::uint8_t cAbove[17] = {0};
        std::uint8_t cLeft[17] = {0};
        if (hasTop)
            for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
        if (hasLeft)
            for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
        const std::uint8_t cAl = (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
        intra::NeighborContext cNctx;
        cNctx.aboveMode = intra::DC_PRED;
        cNctx.leftMode = intra::DC_PRED;
        std::uint8_t cPred[64] = {0};
        intra::buildIntraPredictorsUv(cPred, 8, intra::UV_DC_PRED, 0, 8, 8, cAl, cAbove, nTopUv,
                                      0, cLeft, nLeftUv, 0, cNctx);
        std::int16_t cRes[64] = {0};
        for (int y = 0; y < uvh; ++y)
            for (int x = 0; x < uvw; ++x)
                cRes[y * 8 + x] = static_cast<std::int16_t>(
                    csrc.at(uvX + x, uvY + y) - cPred[y * 8 + x]);
        std::int32_t cCb[64] = {0}, cQc[64] = {0}, cDq[64] = {0};
        std::uint16_t cEob = 0;
        transforms::fwdTxfm2d8x8(cRes, cCb, 8, transforms::TxType::DCT_DCT);
        transforms::quantizeFp8x8(cCb, g.qt, g.uscan8, cQc, cDq, &cEob);
        if (ccoeffs)
            for (int i = 0; i < 64; ++i) ccoeffs[idx * 1024 + i] = cQc[i];
        if (ceobs) ceobs[idx] = cEob;
        if (g.emit) {
            entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.uscan8, entropy::TX_8X8,
                                      entropy::BLOCK_8X8, cEob, uvmiRow, uvmiCol, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, g.qindex, 0, g.chromaMiCols,
                                      g.chromaMiRows);
        }
        transforms::invTxfm2dAdd8x8(cDq, cPred, 8, transforms::TxType::DCT_DCT);
    for (int y = 0; y < uvh; ++y)
        for (int x = 0; x < uvw; ++x) crecon.at(uvX + x, uvY + y) = cPred[y * 8 + x];
}
}

// Checkpoint 1: 8x8 leaf at the partial edge (width/height residues 8 or 24
// mod 64). Lossless: luma four 4x4 WHT TUs, chroma 4x4 (4:2:0), 8x8 (4:4:4)
// or 4x8 (4:2:2) covered by 4x4 WHT TUs. Lossy: luma TX_8X8 DCT_DCT, chroma
// TX_4X4 (4:2:0), TX_8X8 (4:4:4) or TX_4X8 (4:2:2) DCT_DCT. Lossless CFL is
// allowed only for a 4x4 chroma block (cbw4 == 1 && cbh4 == 1), i.e. the
// 4:2:0 8x8 luma leaf; non-lossless CFL is allowed for every 8x8-leaf chroma
// block.
static void encodeKeyframeGridLeaf8(KeyframeGridCtx& g, int px, int py) {
    const int miRow = py / 4, miCol = px / 4;
    const int idx = g.leafIdx++;
    const bool hasTop = py > g.tileY0;
    const bool hasLeft = px > g.tileX0;
    const int aboveMode = hasTop ? g.modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
    const int leftMode = hasLeft ? g.modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
    if (g.lossless) {
        for (int rr = 0; rr < 2; ++rr)
            for (int cc = 0; cc < 2; ++cc) {
                g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
                g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
            }
        if (g.emit) {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                                   &leftCtx);
            entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_8X8, entropy::DC_PRED, topCtx,
                                     leftCtx, 0);
            if (!g.monochrome) {
                const int cflAllowed =
                    g.lossless ? ((!g.chroma444 && !g.chroma422) ? 1 : 0) : 1;
                entropy::writeUvMode(g.w, g.fc, cflAllowed, entropy::DC_PRED,
                                     entropy::UV_DC_PRED);
            }
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                            static_cast<std::uint32_t>(entropy::DC_PRED))) {
                entropy::odEcWriteSymbol(g.w, 0, g.fc->filter_intra_cdfs[entropy::BLOCK_8X8], 2);
            }
        }
        if (g.eobsY) g.eobsY[idx] = 0xFFFF;
        for (int ty = 0; ty < 8; ty += 4)
            for (int tx = 0; tx < 8; tx += 4)
                emitLossless4x4TU(g, *g.srcY, *g.reconY, px + tx, py + ty, miRow + ty / 4,
                                  miCol + tx / 4, entropy::BLOCK_8X8,
                                  entropy::COMPONENT_LUMA, g.naY, g.lumaMiCols, g.lumaMiRows,
                                  g.tileX0, g.tileY0, false);
        if (g.monochrome) {
            if (g.eobsU) g.eobsU[idx] = 0xFFFF;
            if (g.eobsV) g.eobsV[idx] = 0xFFFF;
            return;
        }
        const int uvX = g.chroma444 ? px : px / 2;
        const int uvY = (g.chroma444 || g.chroma422) ? py : py / 2;
        const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
        const int uvW = g.chroma444 ? 8 : 4;
        const int uvH = (g.chroma444 || g.chroma422) ? 8 : 4;
        const entropy::BlockSize cbs = g.chroma444 ? entropy::BLOCK_8X8
                                                 : (g.chroma422 ? entropy::BLOCK_4X8
                                                                : entropy::BLOCK_4X4);
        const int tileX0c = g.chroma444 ? g.tileX0 : g.tileX0 / 2;
        const int tileY0c = (g.chroma444 || g.chroma422) ? g.tileY0 : g.tileY0 / 2;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            for (int ty = 0; ty < uvH; ty += 4)
                for (int tx = 0; tx < uvW; tx += 4)
                    emitLossless4x4TU(g, csrc, crecon, uvX + tx, uvY + ty,
                                      uvmiRow + ty / 4, uvmiCol + tx / 4, cbs,
                                      entropy::COMPONENT_CHROMA, cna, g.chromaMiCols,
                                      g.chromaMiRows, tileX0c, tileY0c, true);
        }
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    // ---- lossy luma: 8x8 intra mode search + P3-7a intra TXT on TX_8X8 ----
    std::uint8_t above[17] = {0}, left[17] = {0};
    if (hasTop)
        for (int i = 0; i < 8; ++i) above[i] = g.reconY->at(px + i, py - 1);
    if (hasLeft)
        for (int i = 0; i < 8; ++i) left[i] = g.reconY->at(px - 1, py + i);
    const std::uint8_t aboveLeft =
        (hasTop && hasLeft) ? g.reconY->at(px - 1, py - 1) : 0;
    const int nTopRight =
        keyframeGridTopRightPx(px, py, 8, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    for (int i = 0; i < nTopRight; ++i)
        above[8 + i] = g.reconY->at(px + 8 + i, py - 1);
    const int nBottomLeft =
        keyframeGridBottomLeftPx(px, py, 8, g.tileX0, g.tileY0, g.tileX1, g.tileY1);
    for (int i = 0; i < nBottomLeft; ++i)
        left[8 + i] = g.reconY->at(px - 1, py + 8 + i);
    IntraModeChoice<8> choice;
    if (g.qindex > 0 && g.txtTables) {
        chooseIntraLumaMode<8>(g, px, py, hasTop, hasLeft, above, hasTop ? 8 : 0, left,
                               hasLeft ? 8 : 0, aboveLeft, aboveMode, leftMode, &choice);
    } else {
        intra::NeighborContext nctx;
        nctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
        nctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
        intra::buildIntraPredictors(choice.pred, 8, intra::DC_PRED, 0, 8, 8, aboveLeft, above,
                                    hasTop ? 8 : 0, 0, left, hasLeft ? 8 : 0, 0, nctx);
        std::int16_t residual[64] = {0};
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                residual[y * 8 + x] = static_cast<std::int16_t>(
                    g.srcY->at(px + x, py + y) - choice.pred[y * 8 + x]);
        std::int32_t lb[64] = {0};
        transforms::fwdTxfm2d8x8(residual, lb, 8, transforms::TxType::DCT_DCT);
        transforms::quantizeFp8x8(lb, g.qt, g.uscan8, choice.qc, choice.dq, &choice.eob);
        choice.mode = static_cast<int>(intra::DC_PRED);
        choice.angle = 0;
        choice.txType = transforms::TxType::DCT_DCT;
    }
    // P3-8i/P3-8j: independent chroma UV mode search on the 4:2:0 8x8 lossy
    // leaf. The luma mode row of the UV fast rate is the reference best_uv_mode
    // row: the emitted luma mode for a regular candidate, or
    // fimode_to_intramode[fi] for a filter-intra candidate (mode_decision.c:
    // 3323-3327; definitions.h:1304). Fix-forward for P3-8i, which used the FI
    // symbol DC_PRED as the row.
    // P3-8l: reconstruct the leaf's luma first; the CFL candidate derives its
    // AC component from this reconstruction.
    // P3-9c: 8x8 leaf luma transform-depth search (TX_8X8 / four TX_4X4),
    // before chroma so the CFL candidate derives its AC input from the winning
    // luma reconstruction. Every 8x8 leaf is a full block in frame and tile.
    LumaTxChoiceT<8> ltx;
    buildLumaTxDepth0<8>(choice, &ltx);
    if (g.txDepthSearch && g.txModeSelect && g.qindex > 0 && g.txtTables != nullptr &&
        px + 8 <= g.W && py + 8 <= g.H) {
        const int txCtx = entropy::kfTxSizeContext(
            g.txfmAbove + miCol, g.txfmLeft + miRow, hasTop ? 1 : 0, hasLeft ? 1 : 0,
            entropy::BLOCK_8X8);
        keyframeLumaTxSearchT<8>(g, px, py, hasTop, hasLeft, aboveMode, leftMode, txCtx,
                                 choice, &ltx);
    }
    std::uint8_t lumaRec[64] = {0};
    for (int i = 0; i < 64; ++i) lumaRec[i] = ltx.recon[i];
    KeyframeChromaChoiceT<4> chroma;
    bool chromaChosen = false;
    // P3-8q: independent chroma UV mode search on the 8x8 4:4:4 lossy leaf
    // (8x8 chroma block at luma coordinates, TX_8X8). P3-8u adds the CFL
    // candidate on the same leaf (cfl_allowed = 1) from the leaf's luma
    // reconstruction (full-resolution 4:4:4 AC, DB = 8 / TX_8X8).
    KeyframeChromaChoiceT<8> chroma444Choice;
    bool chroma444Chosen = false;
    if (!g.monochrome && g.chroma444 && g.txtTables != nullptr) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma444Choice =
            chooseKeyframeChroma420<8>(g, px, py, uvRow, 8, hasTop, hasLeft, lumaRec, 8, true);
        chroma444Chosen = true;
    }
    // P3-8x: independent chroma UV mode search on the 8x8 4:2:2 lossy leaf
    // (4x8 chroma block at half-width/full-height coordinates, TX_4X8).
    // P3-8y adds the CFL candidate on the same leaf from the leaf's luma
    // reconstruction (mapped 4:2:2 horizontal-pair AC, CW = 4 / CH = 8).
    KeyframeChromaChoiceRectT<4, 8> chroma422Choice;
    bool chroma422Chosen = false;
    if (!g.monochrome && g.chroma422 && g.txtTables != nullptr) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma422Choice =
            chooseKeyframeChroma422<4, 8, 8>(g, px, py, uvRow, hasTop, hasLeft, lumaRec, 8);
        chroma422Chosen = true;
    }
    if (!g.monochrome && !g.chroma444 && !g.chroma422 && g.txtTables != nullptr) {
        const int uvRow =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                : choice.mode;
        chroma = chooseKeyframeChroma420<4>(g, px, py, uvRow, 8, hasTop, hasLeft, lumaRec, 8);
        chromaChosen = true;
    }
    for (int rr = 0; rr < 2; ++rr)
        for (int cc = 0; cc < 2; ++cc) {
            g.modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
            g.modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
        }
    {
        // P3-9c: 8x8 leaf luma storage is 64 int32 at the leaf slot: depth 0
        // = one 64-entry TX_8X8; depth 1 = four 16-entry TX_4X4 TUs at tu * 16.
        const int per = ltx.tuSize * ltx.tuSize;
        if (g.coeffsY)
            for (int t = 0; t < ltx.tuCount; ++t)
                for (int i = 0; i < per; ++i)
                    g.coeffsY[(std::size_t)idx * 4096 + (std::size_t)t * per + i] =
                        ltx.qc[(std::size_t)t * per + i];
        if (g.eobsY) g.eobsY[idx] = ltx.eob[ltx.tuCount - 1];
        if (g.tuEobsY) {
            for (int t = 0; t < 16; ++t)
                g.tuEobsY[(std::size_t)idx * 16 + (std::size_t)t] =
                    (t < ltx.tuCount) ? ltx.eob[t] : static_cast<std::uint16_t>(0);
        }
        if (g.txDepthOut) g.txDepthOut[idx] = ltx.txDepth;
    }
    if (g.emit) {
        int topCtx = 0, leftCtx = 0;
        entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode, &topCtx,
                               &leftCtx);
        entropy::writeKfLumaMode(g.w, g.fc, entropy::BLOCK_8X8,
                                 static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                 leftCtx, choice.angle);
        if (!g.monochrome) {
            const int cflAllowed = 1;
            const int chosenUv =
                chromaChosen
                    ? chroma.uvMode
                    : (chroma444Chosen ? chroma444Choice.uvMode
                                       : (chroma422Chosen ? chroma422Choice.uvMode
                                                          : static_cast<int>(entropy::UV_DC_PRED)));
            const int chosenAngle =
                chromaChosen
                    ? chroma.angle
                    : (chroma444Chosen
                           ? chroma444Choice.angle
                           : (chroma422Chosen ? chroma422Choice.angle : 0));
            entropy::writeUvMode(g.w, g.fc, cflAllowed,
                                 static_cast<entropy::PredictionMode>(choice.mode),
                                 static_cast<entropy::UvPredictionMode>(chosenUv));
            if (chosenUv == static_cast<int>(entropy::UV_CFL_PRED) &&
                (chromaChosen || chroma444Chosen || chroma422Chosen)) {
                const int cflIdx =
                    chromaChosen
                        ? chroma.cflAlphaIdx
                        : (chroma444Chosen ? chroma444Choice.cflAlphaIdx
                                           : chroma422Choice.cflAlphaIdx);
                const int cflSigns =
                    chromaChosen
                        ? chroma.cflAlphaSigns
                        : (chroma444Chosen ? chroma444Choice.cflAlphaSigns
                                           : chroma422Choice.cflAlphaSigns);
                entropy::writeCflAlphas(g.w, g.fc, cflIdx, cflSigns);
            }
            if (chromaChosen || chroma444Chosen || chroma422Chosen) {
                entropy::writeUvAngleDelta(
                    g.w, g.fc, entropy::BLOCK_8X8,
                    static_cast<entropy::UvPredictionMode>(chosenUv), chosenAngle);
            }
        }
        if (entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                        static_cast<std::uint32_t>(choice.mode))) {
            entropy::writeFilterIntra(
                g.w, g.fc, entropy::BLOCK_8X8,
                static_cast<entropy::FilterIntraMode>(choice.filterIntra));
        }
        // P3-9a/P3-9c: TX_MODE_SELECT luma tx_size depth symbol after the mode
        // info (filter-intra pair) and before the luma coefficients.
        if (g.txModeSelect && !g.lossless) {
            const entropy::TxSize lumaTx =
                (ltx.txDepth == 0) ? entropy::TX_8X8 : entropy::TX_4X4;
            emitKeyframeTxSize(g, miRow, miCol, 8, lumaTx, entropy::BLOCK_8X8, hasTop,
                               hasLeft);
        }
        const int intraDir =
            (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                ? static_cast<int>(l16_rdo::fimodeToIntradir[choice.filterIntra])
                : choice.mode;
        if (ltx.txDepth == 0) {
            entropy::writeBlockCoeffs(
                g.w, g.fc, g.naY, ltx.qc, g.uscan8, entropy::TX_8X8, entropy::BLOCK_8X8,
                ltx.eob[0], miRow, miCol, 1,
                static_cast<entropy::PredictionMode>(intraDir), entropy::COMPONENT_LUMA,
                static_cast<entropy::TxType>(static_cast<int>(ltx.txType[0])), g.qindex, 0,
                g.lumaMiCols, g.lumaMiRows);
        } else {
            int t = 0;
            for (int ty = 0; ty < 8; ty += 4)
                for (int tx = 0; tx < 8; tx += 4, ++t)
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, g.naY, ltx.qc + (std::size_t)t * 16, g.lscan4,
                        entropy::TX_4X4, entropy::BLOCK_8X8, ltx.eob[t], miRow + ty / 4,
                        miCol + tx / 4, 1, static_cast<entropy::PredictionMode>(intraDir),
                        entropy::COMPONENT_LUMA,
                        static_cast<entropy::TxType>(static_cast<int>(ltx.txType[t])),
                        g.qindex, 0, g.lumaMiCols, g.lumaMiRows);
        }
    }
    {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) g.reconY->at(px + x, py + y) = lumaRec[y * 8 + x];
    }
    if (g.monochrome) {
        if (g.eobsU) g.eobsU[idx] = 0xFFFF;
        if (g.eobsV) g.eobsV[idx] = 0xFFFF;
        return;
    }
    const int uvX = g.chroma444 ? px : px / 2;
    const int uvY = (g.chroma444 || g.chroma422) ? py : py / 2;
    const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
    if (chromaChosen) {
        // P3-8i: 4:2:0 lossy chroma uses the searched UV mode (4x4 TX_4X4) and
        // its UV-derived tx type; the chroma mi mode arrays carry the mode for
        // the neighbour filt-type context of later leaves.
        g.uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma.uvMode);
        g.uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma.uvMode);
        for (int comp = 0; comp < 2; ++comp) {
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
            const std::uint8_t* crec = comp ? chroma.predV : chroma.predU;
            const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
            if (ccoeffs)
                for (int i = 0; i < 16; ++i) ccoeffs[idx * 1024 + i] = cqc[i];
            if (ceobs) ceobs[idx] = ceob;
            if (g.emit) {
                entropy::writeBlockCoeffs(
                    g.w, g.fc, cna, cqc, g.lscan4, entropy::TX_4X4, entropy::BLOCK_4X4, ceob,
                    uvmiRow, uvmiCol, 1,
                    static_cast<entropy::PredictionMode>(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode))),
                    entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma.txType)), g.qindex,
                    0, g.chromaMiCols, g.chromaMiRows);
            }
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) crecon.at(uvX + x, uvY + y) = crec[y * 4 + x];
        }
        return;
    }
    if (chroma444Chosen) {
        // P3-8q: searched UV mode on an 8x8 4:4:4 leaf. TX_8X8, the UV-derived
        // tx type, the searched angle delta and the reconstructed chroma
        // prediction all come from the choice; the chroma mi mode arrays carry
        // the mode for the neighbour filt-type context of later leaves.
        g.uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma444Choice.uvMode);
        g.uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma444Choice.uvMode);
        const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(chroma444Choice.uvMode)));
        for (int comp = 0; comp < 2; ++comp) {
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            const std::int32_t* cqc = comp ? chroma444Choice.qcV : chroma444Choice.qcU;
            const std::uint8_t* crec = comp ? chroma444Choice.predV : chroma444Choice.predU;
            const std::uint16_t ceob = comp ? chroma444Choice.eobV : chroma444Choice.eobU;
            if (ccoeffs)
                for (int i = 0; i < 64; ++i)
                    ccoeffs[(std::size_t)idx * 4096 + i] = cqc[i];
            if (ceobs) ceobs[idx] = ceob;
            if (g.emit) {
                entropy::writeBlockCoeffs(
                    g.w, g.fc, cna, cqc, g.uscan8, entropy::TX_8X8, entropy::BLOCK_8X8,
                    ceob, uvmiRow, uvmiCol, 1, uvDir, entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma444Choice.txType)),
                    g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
            }
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    crecon.at(uvX + x, uvY + y) = crec[y * 8 + x];
        }
        return;
    }
    if (g.chroma444) {
        // 4:4:4 lossy chroma fallback when the search did not run (no text
        // tables): 8x8 DC_PRED block, one TX_8X8 DCT_DCT TU per plane.
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            std::uint8_t cAbove[9] = {0}, cLeft[9] = {0}, cPred[64] = {0};
            if (hasTop)
                for (int i = 0; i < 8; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
            if (hasLeft)
                for (int i = 0; i < 8; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
            const std::uint8_t cAl =
                (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
            intra::NeighborContext cNctx;
            cNctx.aboveMode = intra::DC_PRED;
            cNctx.leftMode = intra::DC_PRED;
            intra::buildIntraPredictorsUv(cPred, 8, intra::UV_DC_PRED, 0, 8, 8, cAl,
                                          cAbove, hasTop ? 8 : 0, 0, cLeft,
                                          hasLeft ? 8 : 0, 0, cNctx);
            std::int16_t cRes[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    cRes[y * 8 + x] = static_cast<std::int16_t>(
                        csrc.at(uvX + x, uvY + y) - cPred[y * 8 + x]);
            std::int32_t cCb[64] = {0}, cQc[64] = {0}, cDq[64] = {0};
            std::uint16_t cEob = 0;
            transforms::fwdTxfm2d8x8(cRes, cCb, 8, transforms::TxType::DCT_DCT);
            transforms::quantizeFp8x8(cCb, g.qt, g.uscan8, cQc, cDq, &cEob);
            if (ccoeffs)
                for (int i = 0; i < 64; ++i)
                    ccoeffs[(std::size_t)idx * 4096 + i] = cQc[i];
            if (ceobs) ceobs[idx] = cEob;
            if (g.emit) {
                entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.uscan8, entropy::TX_8X8,
                                          entropy::BLOCK_8X8, cEob, uvmiRow, uvmiCol, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          entropy::DCT_DCT, g.qindex, 0, g.chromaMiCols,
                                          g.chromaMiRows);
            }
            transforms::invTxfm2dAdd8x8(cDq, cPred, 8, transforms::TxType::DCT_DCT);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    crecon.at(uvX + x, uvY + y) = cPred[y * 8 + x];
        }
        return;
    }
    if (g.chroma422) {
        if (chroma422Chosen) {
            // P3-8x: searched independent UV mode on an 8x8 4:2:2 leaf.
            // TX_4X8, the UV-derived tx type, the searched angle delta and the
            // reconstructed chroma prediction come from the choice; the chroma
            // mi mode arrays carry the mode (1x2 chroma mi units for a 4x8
            // chroma block).
            g.uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
            g.uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
            g.uvModeLeft[uvmiRow + 1] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
            const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                intra::uv2y(static_cast<intra::UvPredictionMode>(chroma422Choice.uvMode)));
            for (int comp = 0; comp < 2; ++comp) {
                pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
                std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
                std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
                const std::int32_t* cqc = comp ? chroma422Choice.qcV : chroma422Choice.qcU;
                const std::uint8_t* crec = comp ? chroma422Choice.predV : chroma422Choice.predU;
                const std::uint16_t ceob = comp ? chroma422Choice.eobV : chroma422Choice.eobU;
                if (ccoeffs)
                    for (int i = 0; i < 32; ++i) ccoeffs[idx * 2048 + i] = cqc[i];
                if (ceobs) ceobs[idx] = ceob;
                if (g.emit) {
                    entropy::writeBlockCoeffs(
                        g.w, g.fc, cna, cqc, g.uscan4x8, entropy::TX_4X8, entropy::BLOCK_4X8,
                        ceob, uvmiRow, uvmiCol, 1, uvDir, entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(static_cast<int>(chroma422Choice.txType)),
                        g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
                }
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 4; ++x) crecon.at(uvX + x, uvY + y) = crec[y * 4 + x];
            }
            return;
        }
        // 4:2:2 lossy chroma: 4x8 DC_PRED block, one TX_4X8 DCT_DCT TU per plane.
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
            pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
            std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
            std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
            const int nTopUv = hasTop ? ((g.cw - uvX) < 4 ? (g.cw - uvX) : 4) : 0;
            const int nLeftUv =
                hasLeft ? ((g.ch - uvY) < 8 ? (g.ch - uvY) : 8) : 0;
            std::uint8_t cAbove[5] = {0}, cLeft[9] = {0}, cPred[32] = {0};
            if (hasTop)
                for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
            if (hasLeft)
                for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
            const std::uint8_t cAl =
                (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
            intra::NeighborContext cNctx;
            cNctx.aboveMode = intra::DC_PRED;
            cNctx.leftMode = intra::DC_PRED;
            intra::buildIntraPredictorsUv(cPred, 4, intra::UV_DC_PRED, 0, 4, 8, cAl,
                                          cAbove, nTopUv, 0, cLeft, nLeftUv, 0, cNctx);
            std::int16_t cRes[32] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 4; ++x)
                    cRes[y * 4 + x] = static_cast<std::int16_t>(
                        csrc.at(uvX + x, uvY + y) - cPred[y * 4 + x]);
            std::int32_t cCb[32] = {0}, cQc[32] = {0}, cDq[32] = {0};
            std::uint16_t cEob = 0;
            transforms::fwdTxfm2d4x8(cRes, cCb, 4, transforms::TxType::DCT_DCT);
            transforms::quantizeFp4x8(cCb, g.qt, g.uscan4x8, cQc, cDq, &cEob);
            if (ccoeffs)
                for (int i = 0; i < 32; ++i) ccoeffs[idx * 2048 + i] = cQc[i];
            if (ceobs) ceobs[idx] = cEob;
            if (g.emit) {
                entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.uscan4x8,
                                          entropy::TX_4X8, entropy::BLOCK_4X8, cEob,
                                          uvmiRow, uvmiCol, 1, entropy::DC_PRED,
                                          entropy::COMPONENT_CHROMA, entropy::DCT_DCT,
                                          g.qindex, 0, g.chromaMiCols, g.chromaMiRows);
            }
            transforms::invTxfm2dAdd4x8(cDq, cPred, 4, transforms::TxType::DCT_DCT);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 4; ++x)
                    crecon.at(uvX + x, uvY + y) = cPred[y * 4 + x];
        }
        return;
    }
    // 4:2:0 lossy chroma: 4x4 DC_PRED block, one TX_4X4 DCT_DCT TU per plane.
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& csrc = comp ? *g.srcV : *g.srcU;
        pixels::Plane& crecon = comp ? *g.reconV : *g.reconU;
        std::int32_t* ccoeffs = comp ? g.coeffsV : g.coeffsU;
        std::uint16_t* ceobs = comp ? g.eobsV : g.eobsU;
        entropy::DcSignLevelCoeffNaWide* cna = comp ? g.naV : g.naU;
        const int nTopUv = hasTop ? ((g.cw - uvX) < 4 ? (g.cw - uvX) : 4) : 0;
        const int nLeftUv = hasLeft ? ((g.ch - uvY) < 4 ? (g.ch - uvY) : 4) : 0;
        std::uint8_t cAbove[5] = {0}, cLeft[5] = {0}, cPred[16] = {0};
        if (hasTop)
            for (int i = 0; i < nTopUv; ++i) cAbove[i] = crecon.at(uvX + i, uvY - 1);
        if (hasLeft)
            for (int i = 0; i < nLeftUv; ++i) cLeft[i] = crecon.at(uvX - 1, uvY + i);
        const std::uint8_t cAl =
            (hasTop && hasLeft) ? crecon.at(uvX - 1, uvY - 1) : 0;
        intra::NeighborContext cNctx;
        cNctx.aboveMode = intra::DC_PRED;
        cNctx.leftMode = intra::DC_PRED;
        intra::buildIntraPredictorsUv(cPred, 4, intra::UV_DC_PRED, 0, 4, 4, cAl, cAbove,
                                      nTopUv, 0, cLeft, nLeftUv, 0, cNctx);
        std::int16_t cRes[16] = {0};
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                cRes[y * 4 + x] = static_cast<std::int16_t>(
                    csrc.at(uvX + x, uvY + y) - cPred[y * 4 + x]);
        std::int32_t cCb[16] = {0}, cQc[16] = {0}, cDq[16] = {0};
        std::uint16_t cEob = 0;
        transforms::fwdTxfm2d4x4(cRes, cCb, 4, transforms::TxType::DCT_DCT);
        transforms::quantizeFp4x4(cCb, g.qt, g.lscan4, cQc, cDq, &cEob);
        if (ccoeffs)
            for (int i = 0; i < 16; ++i) ccoeffs[idx * 1024 + i] = cQc[i];
        if (ceobs) ceobs[idx] = cEob;
        if (g.emit) {
            entropy::writeBlockCoeffs(g.w, g.fc, cna, cQc, g.lscan4, entropy::TX_4X4,
                                      entropy::BLOCK_4X4, cEob, uvmiRow, uvmiCol, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, g.qindex, 0, g.chromaMiCols,
                                      g.chromaMiRows);
        }
        transforms::invTxfm2dAdd4x4(cDq, cPred, 4, transforms::TxType::DCT_DCT);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) crecon.at(uvX + x, uvY + y) = cPred[y * 4 + x];
    }
}

static void encodeKeyframeGridNode(KeyframeGridCtx& g, int px, int py, int size) {
    const int W = g.W, H = g.H;
    if (px >= W || py >= H) return;
    const int half = size / 2;
    const bool hasRows = (py + half) < H;
    const bool hasCols = (px + half) < W;
    const int miRow = py / 4, miCol = px / 4;
    const entropy::BlockSize bs = (size == 64)   ? entropy::BLOCK_64X64
                                    : (size == 32) ? entropy::BLOCK_32X32
                                    : (size == 16) ? entropy::BLOCK_16X16
                                                   : entropy::BLOCK_8X8;
    // Forced tree: 64/16 -> NONE iff both halves in frame; 32 -> SPLIT; an
    // incomplete 16 splits into 8x8 leaves (lossless geometry only: strict
    // lossy geometry keeps every 16x16 leaf complete).
    const bool leafHere = (size == 64 && hasRows && hasCols) ||
                          (size == 16 && hasRows && hasCols) || size == 8;
    const entropy::PartitionType part =
        leafHere ? entropy::PARTITION_NONE : entropy::PARTITION_SPLIT;
    // CDEF-4c-4c: the restoration block of svt_aom_write_modes_sb
    // (entropy_coding.c:5440-:5463) runs per top-level SB before
    // encode_partition_av1 (writePartition). emitKeyframeRestorationSb no-ops
    // on a RESTORE_NONE plane; rst == nullptr skips it entirely.
    if (size == 64 && g.rst != nullptr && g.emit) {
        const int rstMiRow = miRow + g.rst->miRow;
        const int rstMiCol = miCol + g.rst->miCol;
        emitKeyframeRestorationSb(g.rst, g.fc, rstMiRow, rstMiCol, static_cast<int>(bs),
                                   static_cast<int>(bs), g.w);
    }
    if (g.emit) {
        entropy::writePartition(g.w, g.fc, bs, hasRows ? 1 : 0, hasCols ? 1 : 0,
                                g.pAbove[miCol], g.pLeft[miRow], part);
    }
    if (leafHere) {
        // reference ec_update_neighbors (:4156-4179 / :5407) runs at the leaf:
        // the partition context is written over the leaf extent, on the
        // full-frame per-mi top/left arrays.
        entropy::updatePartitionContextFull(g.pAbove, g.pLeft, miRow, miCol, bs);
        if (g.emit) entropy::writeSkip(g.w, g.fc, 0, 0);
        if (size == 64)
            encodeKeyframeGridLeaf64(g, px, py);
        else if (size == 16)
            encodeKeyframeGridLeaf16(g, px, py);
        else
            encodeKeyframeGridLeaf8(g, px, py);
    } else {
        // reference write_modes_sb SPLIT child order: TL, TR, BL, BR (:5494-5502).
        for (int i = 0; i < 4; ++i) {
            const int cx = px + (i & 1) * half;
            const int cy = py + (i >> 1) * half;
            if (cx >= W || cy >= H) continue;
            encodeKeyframeGridNode(g, cx, cy, half);
        }
    }
}

// P4-10a: 10-bit 4:2:0 keyframe surface: full-SB multiple-of-64 geometries,
// all-NONE 64x64 leaves (luma DC_PRED TX_64X64 DCT_DCT, chroma UV_DC_PRED
// TX_32X32 DCT_DCT), HBD prediction / fwd+inv transform / qtx quant-dequant
// and the same l7 mode/coeff symbol sequence as the 8-bit all-NONE walk.
// Reference anchors: highbd intra build_intra_predictors_high
// (enc_intra_prediction.c:227-431), svt_aom_estimate_transform /
// highbd_quantize_fp (full_loop.c:329-397, transforms.c:3726 / :3730 /
// :4037), inv_transforms.c 10/12-bit qtx tables (:3375-3464), and the HBD
// inverse facades invTxfm2dAddHb64x64 / 32x32 (inv_transforms.c:2591-2764).
// The 64x64 fwd writes the natural 64x64 raster then the caller compacts the
// top-left 32x32 (svt_handle_transform64x64, transforms.c:2525-2540); quant
// runs on the compact 1024-position token domain (logScale 2) and the inverse
// expands the compact dq back to a 64x64 raster (the FS5d convention).
bool keyframeHbdGeometryValid(int w, int h) {
    return keyframeGridGeometryValid(w, h, nullptr);
}

// P3-8m: independent chroma UV mode search on the HBD 4:2:0 keyframe 16x16
// lossy leaf (8x8 chroma block at uvX = px/2, uvY = py/2, TX_8X8). Mirrors
// the 8-bit chooseKeyframeChroma420 fast/full loop: fn_ptr->vf_hbd_10
// (svt_aom_highbd_10_variance8x8_c, svt_psnr.c:146-163) distortion on Cb and
// Cr, ascending stable sort, the 16 lowest candidates plus UV_DC_PRED when it
// is absent, then the reference full loop (product_coding_loop.c:7617-7731):
// cb/cr coefficient bits from txbEstimateCoeffBits plus
// get_intra_uv_fast_rate under the leaf's luma mode, RDCOST with the HBD
// keyframe lambda and chroma SSE << 4. Strict '<' keeps the earliest winner.
// P3-8v adds the CFL candidate (shared cflSearchHbd<DB>) after the loop within
// the same function; P3-8w extends that candidate to the 4:4:4 leaves.
// P3-8r/P3-8t: DB = 8 (8x8 chroma, 8x8 4:4:4 leaf) or DB = 16 (16x16 chroma,
// 16x16 4:4:4 leaf); the arrays hold the largest supported block.
struct KeyframeChromaChoiceHb {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    int cflAlphaIdx = 0;
    int cflAlphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[256] = {}, dqU[256] = {}, qcV[256] = {}, dqV[256] = {};
    std::uint16_t predU[256] = {}, predV[256] = {};
};

// P3-8v/P3-8w: shared HBD CFL search for the HBD keyframe lossy leaves. On the
// 4:2:0 path (chroma444 = false) it covers the 16x16 (DB = 8, TX_8X8) and 8x8
// (DB = 4, TX_4X4) leaves. Mirrors the reference HBD path:
// compute_cfl_ac_components uses svt_cfl_luma_subsampling_420_hbd
// (product_coding_loop.c:3656-3661) + svt_subtract_average, av1_cost_calc_cfl
// takes the SVT_EFFECTIVE_HBD_MD arm with svt_cfl_predict_hbd (:3375-3385,
// :3449-3459), md_cfl_rd_pick_alpha (:3500-3631) runs the same alphabet
// search under the HBD full lambda, and check_best_indepedant_cfl (:3850-
// 3958) compares CFL with the independent winner (ties select CFL). The
// 8-bit P3-8l block in chooseKeyframeChroma420 is the structural twin; the
// HBD TX_4X4 forward uses the N2 core (fwdTxfm2d4x4N2) like the HBD 8x8
// independent search. P3-8w adds the mapped 4:4:4 path (chroma444 = true,
// DB = 16 TX_16X16 for the 16x16 leaf and DB = 8 TX_8X8 for the 8x8 leaf):
// the pinned reference hardcodes 4:2:0 luma subsampling, so the AC input is
// the full-resolution uint16 luma reconstruction at Q3 (cflLuma444Hbd, the
// HBD twin of the P3-8u mapped 8-bit input) with the same average subtraction.
struct CflHbdResult {
    int alphaIdx = 0;
    int alphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::uint64_t bitsU = 0, bitsV = 0;
    std::uint64_t sseU = 0, sseV = 0;
    std::uint64_t cost = ~0ULL;
    // 256 entries: DB = 16 (16x16 4:4:4 chroma block, P3-8w) needs 256
    // coefficients/pixels per plane; DB = 8 (64) and DB = 4 (16) use a prefix.
    std::int32_t qcU[256] = {}, dqU[256] = {}, qcV[256] = {}, dqV[256] = {};
    std::uint16_t predU[256] = {}, predV[256] = {};
};

template <int DB>
void cflSearchHbd(const l16_rdo::MdRateEstimationContext& me, std::uint32_t lambda,
                  const transforms::QuantTables& qt, const std::int16_t* scan,
                  const std::uint16_t* srcBufU, const std::uint16_t* srcBufV,
                  const std::uint16_t* dcPredU, const std::uint16_t* dcPredV,
                  const std::uint16_t* lumaRecon, int lumaStride, int lumaB, int bd,
                  int px, int py, int lumaRow, std::int32_t uvRateBs, int uvRatePx,
                  bool chroma444, CflHbdResult* res) {
    constexpr int kN = DB * DB;
    std::int16_t acQ3[mdc::kCflBufSquare] = {0};
    if (chroma444) {
        mdc::cflLuma444Hbd(lumaRecon, lumaStride, acQ3, DB, DB);
    } else {
        mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB);
    }
    constexpr int log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4);
    mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db);
    constexpr int txSizeInt = (DB == 4)   ? static_cast<int>(entropy::TX_4X4)
                              : (DB == 8) ? static_cast<int>(entropy::TX_8X8)
                                          : static_cast<int>(entropy::TX_16X16);
    struct CflPlane {
        std::uint16_t eob = 0;
        std::uint64_t sse = 0;
        std::uint64_t bits = 0;
        std::int32_t qc[kN] = {};
        std::int32_t dq[kN] = {};
        std::uint16_t rec[kN] = {};
    };
    std::uint8_t cflLevels[TX_PAD_2D];
    std::int8_t cflCoeffCtx[l16_rdo::kMaxTxSquare];
    l16_rdo::TxbEstimateCtx cflTc{};
    cflTc.me = &me;
    cflTc.mdsSubresStep = 0;
    cflTc.mdsFastCoeffEstLevel = 1;
    cflTc.levelsBuf = cflLevels;
    cflTc.coeffContexts = cflCoeffCtx;
    cflTc.lumaMode = 0;
    cflTc.filterIntraMode = 5;
    cflTc.isInter = false;
    cflTc.reducedTxSet = true;
    cflTc.lumaTxbSkipCtx = 0;
    cflTc.cbTxbSkipCtx = 0;
    cflTc.crTxbSkipCtx = 0;
    cflTc.lumaDcSignCtx = 0;
    cflTc.cbDcSignCtx = 0;
    cflTc.crDcSignCtx = 0;
    cflTc.allowUpdateCdf = 0;
    cflTc.fc = nullptr;
    cflTc.fcSyntax = nullptr;
    // One plane of av1_cost_calc_cfl / the final CFL full loop: predict with
    // the candidate alpha over the DC base, transform/quantize/inverse with
    // DCT_DCT at TX_4X4, TX_8X8 or TX_16X16, and estimate the plane's
    // coefficient bits with the same context settings as the independent loop.
    auto evalCflPlane = [&](int comp, std::int32_t alphaQ3, CflPlane* ev) {
        std::uint16_t base[kN];
        std::memcpy(base, comp == 0 ? dcPredU : dcPredV, sizeof(base));
        const std::uint16_t* srcBuf = comp == 0 ? srcBufU : srcBufV;
        std::uint16_t cflPred[kN] = {};
        mdc::cflPredictHbd(acQ3, base, DB, cflPred, DB, alphaQ3, bd, DB, DB);
        std::int16_t res[kN];
        for (int i = 0; i < kN; ++i)
            res[i] = static_cast<std::int16_t>(srcBuf[i] - cflPred[i]);
        std::int32_t cb[kN] = {};
        *ev = CflPlane{};
        const transforms::TxType tt = transforms::TxType::DCT_DCT;
        std::uint16_t blk[kN];
        std::memcpy(blk, cflPred, sizeof(blk));
        transforms::TxfmParamHb tp{};
        tp.txType = tt;
        tp.txSize = (DB == 4)   ? transforms::TxSize::TX_4X4
                    : (DB == 8) ? transforms::TxSize::TX_8X8
                                : transforms::TxSize::TX_16X16;
        tp.lossless = 0;
        tp.bd = bd;
        tp.isHbd = 1;
        tp.eob = 0;
        if constexpr (DB == 4) {
            transforms::fwdTxfm2d4x4N2(res, cb, 4, tt, bd);
        } else {
            transforms::highbdFwdTxfmHb(res, cb, DB, tp);
        }
        transforms::quantizeFpHb(cb, qt, scan, kN, 0, ev->qc, ev->dq, &ev->eob);
        transforms::invTxfm2dAddHb(ev->dq, blk, DB, tp.txSize, tt, bd);
        std::uint64_t sse = 0;
        for (int i = 0; i < kN; ++i) {
            const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[i]);
            sse += static_cast<std::uint64_t>(d * d);
            ev->rec[i] = blk[i];
        }
        ev->sse = sse;
        std::memset(cflLevels, 0, sizeof(cflLevels));
        std::memset(cflCoeffCtx, 0, sizeof(cflCoeffCtx));
        l16_rdo::TxbCoeffBufs bufs{};
        bufs.yBuffer = nullptr;
        bufs.uBuffer = (comp == 0) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
        bufs.vBuffer = (comp == 1) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &cflTc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = (comp == 0) ? ev->eob : 0;
        tin.crEob = (comp == 1) ? ev->eob : 0;
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = 0;  // DCT_DCT
        tin.componentType =
            (comp == 0) ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        ev->bits = static_cast<std::uint64_t>(comp == 0 ? tout.cb : tout.cr);
    };
    const std::int64_t lam = static_cast<std::int64_t>(lambda);
    const std::int64_t modeRd = RDCOST(
        lam,
        static_cast<std::int64_t>(
            me.intraUvModeFacBits[1][lumaRow][static_cast<int>(intra::UV_CFL_PRED)]),
        0);
    // md_cfl_rd_pick_alpha: per-plane zero-alpha initialization over both
    // joint signs of the other plane (CFL_SIGN_NEG = 1, CFL_SIGN_POS = 2;
    // PLANE_SIGN_TO_JOINT_SIGN :3494).
    std::uint64_t bestRdUv[CFL_JOINT_SIGNS][2];
    std::uint8_t bestC[CFL_JOINT_SIGNS][2];
    for (int plane = 0; plane < 2; ++plane) {
        CflPlane ev;
        evalCflPlane(plane, 0, &ev);
        for (int js = 0; js < CFL_JOINT_SIGNS; ++js) {
            bestRdUv[js][plane] = ~0ULL;
            bestC[js][plane] = 0;
        }
        const int jsNeg = (plane == 0) ? (0 * 3 + 1 - 1) : (1 * 3 + 0 - 1);
        const int jsPos = (plane == 0) ? (0 * 3 + 2 - 1) : (2 * 3 + 0 - 1);
        for (int js : {jsNeg, jsPos}) {
            bestRdUv[js][plane] = static_cast<std::uint64_t>(RDCOST(
                lam,
                static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][0]),
                static_cast<std::int64_t>(ev.sse << 4)));
        }
    }
    // Alpha search: both planes, both nonzero signs, alphabet c = 0..15 with
    // alpha = +-(c + 1); early exit at itr_th (2) as in
    // product_coding_loop.c:3542-3610.
    std::uint64_t bestRd = ~0ULL;
    int bestJointSign = 0;
    bool bestJointSignFound = false;
    constexpr std::uint8_t kCflItrTh = 2;
    for (int plane = 0; plane < 2; ++plane) {
        for (int pnSign = 1; pnSign < 3; ++pnSign) {
            std::uint8_t progress = 0;
            for (std::uint8_t c = 0; c < CFL_ALPHABET_SIZE; ++c) {
                std::uint8_t flag = 0;
                if (c > kCflItrTh && progress < c) break;
                CflPlane ev;
                evalCflPlane(plane, (pnSign == 2 ? 1 : -1) * (static_cast<int>(c) + 1), &ev);
                for (std::uint8_t i = 0; i < 3; ++i) {
                    const int js =
                        (plane == 0) ? (pnSign * 3 + i - 1) : (i * 3 + pnSign - 1);
                    const std::uint64_t thisRd = static_cast<std::uint64_t>(RDCOST(
                        lam,
                        static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][c]),
                        static_cast<std::int64_t>(ev.sse << 4)));
                    if (thisRd >= bestRdUv[js][plane]) continue;
                    bestRdUv[js][plane] = thisRd;
                    bestC[js][plane] = c;
                    flag = kCflItrTh;
                    if (bestRdUv[js][1 - plane] == ~0ULL) continue;
                    const std::uint64_t totalRd =
                        thisRd + static_cast<std::uint64_t>(modeRd) +
                        bestRdUv[js][1 - plane];
                    if (totalRd >= bestRd) continue;
                    bestRd = totalRd;
                    bestJointSign = js;
                    bestJointSignFound = true;
                }
                progress = static_cast<std::uint8_t>(progress + flag);
            }
        }
    }
    std::uint8_t alphaIdx = 0;
    if (bestJointSignFound) {
        alphaIdx = static_cast<std::uint8_t>(
            (bestC[bestJointSign][0] << CFL_ALPHABET_SIZE_LOG2) + bestC[bestJointSign][1]);
    }
    const std::int32_t alphaU = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 0);
    const std::int32_t alphaV = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 1);
    // Final CFL full loop for both planes with the chosen alphas.
    CflPlane evU, evV;
    evalCflPlane(0, alphaU, &evU);
    evalCflPlane(1, alphaV, &evV);
    const std::uint64_t cflDist = evU.sse + evV.sse;
    const std::uint64_t cflBits = evU.bits + evV.bits;
    l16_rdo::IntraFastCandidate f{};
    f.mode = lumaRow;
    f.uvMode = static_cast<int>(intra::UV_CFL_PRED);
    f.angleDelta[0] = 0;
    f.angleDelta[1] = 0;
    f.filterIntraMode = 5;
    f.cflAlphaSigns = static_cast<std::int8_t>(bestJointSign);
    f.cflAlphaIdx = alphaIdx;
    f.useIntrabc = false;
    f.paletteSize[0] = -1;
    f.paletteSize[1] = -1;
    const std::uint64_t uvRateCfl = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
        &me, f, uvRateBs, uvRatePx, uvRatePx, px, py, true, 0, 0));
    res->alphaIdx = static_cast<int>(alphaIdx);
    res->alphaSigns = bestJointSign;
    res->eobU = evU.eob;
    res->eobV = evV.eob;
    res->bitsU = evU.bits;
    res->bitsV = evV.bits;
    res->sseU = evU.sse;
    res->sseV = evV.sse;
    for (int i = 0; i < kN; ++i) {
        res->qcU[i] = evU.qc[i];
        res->dqU[i] = evU.dq[i];
        res->qcV[i] = evV.qc[i];
        res->dqV[i] = evV.dq[i];
        res->predU[i] = evU.rec[i];
        res->predV[i] = evV.rec[i];
    }
    res->cost = static_cast<std::uint64_t>(RDCOST(
        lam, static_cast<std::int64_t>(cflBits + uvRateCfl),
        static_cast<std::int64_t>(cflDist << 4)));
}

template <int DB>
void chooseKeyframeChroma420Hb(const l16_rdo::MdRateEstimationContext& me,
                               std::uint32_t lambda, const transforms::QuantTables& qt,
                               const std::int16_t* scan, const std::uint16_t* srcU,
                               const std::uint16_t* srcV, const std::uint16_t* reconU,
                               const std::uint16_t* reconV, int cw, int ch, int width,
                               int height, int px, int py, int lumaRow, int bd,
                               int aboveUv, int leftUv, KeyframeChromaChoiceHb* out,
                               bool chroma444 = false,
                               const std::uint16_t* lumaRecon = nullptr, int lumaStride = 0) {
    constexpr int kN = DB * DB;
    (void)ch;
    // P3-8r/P3-8t: the same independent UV mode search mapped to the AV1-spec
    // 4:4:4 geometry on the HBD chain. The pinned SVT reference hardcodes
    // 4:2:0 chroma subsampling (ss_x = ss_y = 1 in enc_intra_prediction.c:442-
    // 443 and product_coding_loop.c:7466-7734), so this is a mapped extension,
    // not a verbatim SVT 4:4:4 path: for 4:4:4 (ss_x = ss_y = 0) an 8x8 luma
    // leaf has an 8x8 chroma block at luma coordinates (uvX = px, uvY = py),
    // TX_8X8 (DB = 8, P3-8r), and a 16x16 luma leaf has a 16x16 chroma block at
    // luma coordinates, TX_16X16 (DB = 16, P3-8t); the reference availability
    // is the matching luma 8x8/16x16 table with the same frame-edge clamp on
    // nTR/nBL (cw/ch are W/H for 4:4:4). P3-8v added the HBD 4:2:0 CFL
    // candidate and P3-8w the mapped HBD 4:4:4 CFL candidate (mapped
    // full-resolution luma AC at Q3, the HBD twin of P3-8u).
    // getIntraUvFastRate's hardcoded ss_x/ss_y only feeds its palette branch,
    // which is disabled at this call site.
    const int uvX = chroma444 ? px : px / 2, uvY = chroma444 ? py : py / 2;
    const bool hasTop = uvY > 0;
    const bool hasLeft = uvX > 0;
    const int lumaB = chroma444 ? DB : 16;
    const bool haveTR = keyframeGridTopRightPx(px, py, lumaB, 0, 0, width, height) > 0;
    const bool haveBL = keyframeGridBottomLeftPx(px, py, lumaB, 0, 0, width, height) > 0;
    const int nTop = hasTop ? DB : 0;
    // P3-8n fix-forward for P3-8m: the reference limits the top-right and
    // bottom-left reference pixels to the frame edge:
    // n_topright_px = clamp(xr, 0, txwpx), n_bottomleft_px = clamp(yd, 0,
    // txhpx) with xr = cw - (uvX + DB) and yd = ch - (uvY + DB)
    // (reconintra.c:1739-1754, :1804-1820). The availability table can say
    // have_tr/have_bl while a partial right/bottom superblock column has
    // fewer than DB chroma pixels left (for example 88x72 or 72x88).
    const int nTR =
        haveTR ? ((cw - (uvX + DB)) < DB ? (cw - (uvX + DB)) : DB) : 0;
    const int nLeft = hasLeft ? DB : 0;
    const int nBL =
        haveBL ? ((ch - (uvY + DB)) < DB ? (ch - (uvY + DB)) : DB) : 0;
    std::uint16_t above[2][32] = {}, left[2][32] = {}, al[2] = {}, srcBuf[2][256] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::uint16_t* cr = comp ? reconV : reconU;
        const std::uint16_t* cs = comp ? srcV : srcU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr[(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr[(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? cr[(uvY - 1) * cw + uvX - 1] : 0;
        for (int y = 0; y < DB; ++y)
            for (int x = 0; x < DB; ++x)
                srcBuf[comp][y * DB + x] = cs[(uvY + y) * cw + uvX + x];
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint16_t pred[2][256]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsHigh(
                pred[comp], DB, intra::uv2y(static_cast<intra::UvPredictionMode>(c.uv)),
                c.angle, DB, DB, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL,
                nctx, -1, false, bd);
        }
    };
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint16_t pred[2][256] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        if constexpr (DB == 8) {
            fastCost[i] = analysis::temporal::highbd10Var8x8(pred[0], 8, srcBuf[0], 8, &sse) +
                          analysis::temporal::highbd10Var8x8(pred[1], 8, srcBuf[1], 8, &sse);
        } else {
            fastCost[i] = analysis::temporal::highbd10Var16x16(pred[0], 16, srcBuf[0], 16, &sse) +
                          analysis::temporal::highbd10Var16x16(pred[1], 16, srcBuf[1], 16, &sse);
        }
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i)
        for (int j = i + 1; j < nCand; ++j)
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt =
        (DB == 8) ? static_cast<int>(entropy::TX_8X8) : static_cast<int>(entropy::TX_16X16);
    const transforms::TxSize kTxSize =
        (DB == 8) ? transforms::TxSize::TX_8X8 : transforms::TxSize::TX_16X16;
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint16_t pred[2][256] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][256] = {}, dq[2][256] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint16_t rec[2][256] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[kN];
            for (int i = 0; i < kN; ++i)
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
            std::int32_t cb[kN] = {0};
            std::uint16_t blk[kN];
            std::memcpy(blk, pred[comp], sizeof(blk));
            transforms::TxfmParamHb tp{};
            tp.txType = tt;
            tp.txSize = kTxSize;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            transforms::highbdFwdTxfmHb(res, cb, DB, tp);
            transforms::quantizeFpHb(cb, qt, scan, kN, 0, qc[comp], dq[comp], &eob[comp]);
            transforms::invTxfm2dAddHb(dq[comp], blk, DB, kTxSize, tt, bd);
            for (int i = 0; i < kN; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                rec[comp][i] = blk[i];
            }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const entropy::BlockSize uvRateBs =
            (DB == 16 || !chroma444) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
        const int uvRatePx = (DB == 16 || !chroma444) ? 16 : 8;
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, static_cast<std::int32_t>(uvRateBs), uvRatePx, uvRatePx, px, py, false,
            0, 0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out->uvMode = c.uv;
            out->angle = c.angle;
            out->txType = tt;
            out->eobU = eob[0];
            out->eobV = eob[1];
            std::memcpy(out->qcU, qc[0], sizeof(out->qcU));
            std::memcpy(out->dqU, dq[0], sizeof(out->dqU));
            std::memcpy(out->qcV, qc[1], sizeof(out->qcV));
            std::memcpy(out->dqV, dq[1], sizeof(out->dqV));
            std::memcpy(out->predU, rec[0], sizeof(out->predU));
            std::memcpy(out->predV, rec[1], sizeof(out->predV));
        }
    }
    // P3-8v: CFL candidate on the HBD 4:2:0 16x16 leaf (DB = 8, 8x8 chroma
    // block at uvX = px/2, uvY = py/2, TX_8X8, cfl_allowed = 1) and P3-8w: CFL
    // candidate on the HBD 4:4:4 16x16 leaf (DB = 16, 16x16 chroma block at
    // luma coordinates, TX_16X16) and 8x8 leaf (DB = 8, 8x8 chroma block at
    // luma coordinates, TX_8X8). Both cfl_allowed = 1. Runs only when the
    // caller passes the leaf's luma reconstruction. The uv rate block size is
    // the reference luma-leaf-derived shape: BLOCK_16X16/16 for the 16x16 leaf
    // and the 4:4:4 16x16 chroma block, BLOCK_8X8/8 for the 4:4:4 8x8 leaf.
    if constexpr (DB == 8 || DB == 16) {
        if (lumaRecon != nullptr) {
            std::uint16_t dcPred[2][256] = {};
            predict(cands[0], dcPred);
            CflHbdResult cfl;
            const bool rateAs16 = (DB == 16) || !chroma444;
            cflSearchHbd<DB>(me, lambda, qt, scan, srcBuf[0], srcBuf[1], dcPred[0],
                             dcPred[1], lumaRecon, lumaStride, lumaB, bd, px, py, lumaRow,
                             static_cast<std::int32_t>(rateAs16 ? entropy::BLOCK_16X16
                                                                : entropy::BLOCK_8X8),
                             rateAs16 ? 16 : 8, chroma444, &cfl);
            if (!haveBest || cfl.cost <= bestCost) {
                out->uvMode = static_cast<int>(intra::UV_CFL_PRED);
                out->angle = 0;
                out->txType = transforms::TxType::DCT_DCT;
                out->cflAlphaIdx = cfl.alphaIdx;
                out->cflAlphaSigns = cfl.alphaSigns;
                out->eobU = cfl.eobU;
                out->eobV = cfl.eobV;
                for (int i = 0; i < kN; ++i) {
                    out->qcU[i] = cfl.qcU[i];
                    out->dqU[i] = cfl.dqU[i];
                    out->qcV[i] = cfl.qcV[i];
                    out->dqV[i] = cfl.dqV[i];
                    out->predU[i] = cfl.predU[i];
                    out->predV[i] = cfl.predV[i];
                }
            }
        }
    }
}

// P3-8z: mapped independent chroma UV mode search on the HBD (10/12-bit) 4:2:2
// keyframe 8x8 and 16x16 lossy leaves. HBD analog of the 8-bit chooseKeyframeChroma422
// (P3-8x): the pinned SVT reference hardcodes 4:2:0 chroma subsampling
// (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so the same
// 61-candidate search is mapped to AV1-spec 4:2:2 geometry. A 16x16 luma leaf
// (LB = 16) has an 8x16 chroma block at (uvX = px / 2, uvY = py), bsize
// BLOCK_8X16, tx TX_8X16; an 8x8 leaf (LB = 8) has a 4x8 chroma block,
// BLOCK_4X8, TX_4X8. The mapped chroma availability is the luma 8x8/16x16
// have_tr/have_bl table (same plane ratios as 4:2:0), with the counts clamped
// to the chroma block and frame edge. Fast loop uses the reference
// highbd_10 variance instances HIGHBD_VAR(8, 16) / HIGHBD_VAR(4, 8)
// (svt_psnr.c:176, :179) summed over Cb and Cr with the reference stable
// selection sort; the 16+DC full loop uses buildIntraPredictorsHigh, the
// HBD forward/quantize/inverse transform at TX_8X16 / TX_4X8 (scan8x16 /
// scan4x8), the UV-derived tx type, txbEstimateCoeffBits and
// getIntraUvFastRate at the mapped luma row (BLOCK_16X16 / BLOCK_8X8). P3-8aa
// adds the CFL candidate when lumaRecon is non-null: mapped 4:2:2 HBD AC
// input (horizontal luma pair average at Q3, cflLumaSubsampling422Hbd, then
// subtractAverage over CW x CH), the md_cfl_rd_pick_alpha search and the CFL
// full loop at DCT_DCT TX_8X16/TX_4X8 compete UV_CFL_PRED against the
// independent winner (ties select CFL, as in check_best_indepedant_cfl
// :3850-3958).
template <int CW, int CH>
struct KeyframeChromaChoiceRectHb {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    // P3-8aa: CFL parameters (joint sign and (u << 4) | v magnitude index);
    // written as the writeCflAlphas pair right after the UV mode symbol when
    // uvMode == UV_CFL_PRED.
    int cflAlphaIdx = 0;
    int cflAlphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[CW * CH] = {}, dqU[CW * CH] = {}, qcV[CW * CH] = {},
                 dqV[CW * CH] = {};
    std::uint16_t predU[CW * CH] = {}, predV[CW * CH] = {};
};

template <int CW, int CH, int LB>
void chooseKeyframeChroma422Hb(const l16_rdo::MdRateEstimationContext& me,
                               std::uint32_t lambda, const transforms::QuantTables& qt,
                               const std::int16_t* scan, const std::uint16_t* srcU,
                               const std::uint16_t* srcV, const std::uint16_t* reconU,
                               const std::uint16_t* reconV, int cw, int ch, int width,
                               int height, int px, int py, int lumaRow, int bd,
                               int aboveUv, int leftUv,
                               KeyframeChromaChoiceRectHb<CW, CH>* out,
                               const std::uint16_t* lumaRecon = nullptr,
                               int lumaStride = 0) {
    constexpr int kN = CW * CH;
    const int uvX = px / 2, uvY = py;
    const bool hasTop = uvY > 0;
    const bool hasLeft = uvX > 0;
    const bool haveTR = keyframeGridTopRightPx(px, py, LB, 0, 0, width, height) > 0;
    const bool haveBL = keyframeGridBottomLeftPx(px, py, LB, 0, 0, width, height) > 0;
    const int nTop = hasTop ? CW : 0;
    const int nTR = haveTR ? ((cw - (uvX + CW)) < CW ? (cw - (uvX + CW)) : CW) : 0;
    const int nLeft = hasLeft ? CH : 0;
    const int nBL = haveBL ? ((ch - (uvY + CH)) < CH ? (ch - (uvY + CH)) : CH) : 0;
    std::uint16_t above[2][2 * CW] = {}, left[2][2 * CH] = {}, al[2] = {},
                 srcBuf[2][kN] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::uint16_t* cr = comp ? reconV : reconU;
        const std::uint16_t* cs = comp ? srcV : srcU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr[(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr[(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? cr[(uvY - 1) * cw + uvX - 1] : 0;
        for (int y = 0; y < CH; ++y)
            for (int x = 0; x < CW; ++x) srcBuf[comp][y * CW + x] = cs[(uvY + y) * cw + uvX + x];
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint16_t pred[2][kN]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsHigh(
                pred[comp], CW, intra::uv2y(static_cast<intra::UvPredictionMode>(c.uv)), c.angle,
                CW, CH, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx, -1,
                false, bd);
        }
    };
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint16_t pred[2][kN] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        if constexpr (LB == 16) {
            fastCost[i] = analysis::temporal::highbd10Var8x16(pred[0], CW, srcBuf[0], CW, &sse) +
                          analysis::temporal::highbd10Var8x16(pred[1], CW, srcBuf[1], CW, &sse);
        } else {
            fastCost[i] = analysis::temporal::highbd10Var4x8(pred[0], CW, srcBuf[0], CW, &sse) +
                          analysis::temporal::highbd10Var4x8(pred[1], CW, srcBuf[1], CW, &sse);
        }
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i)
        for (int j = i + 1; j < nCand; ++j)
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt = (LB == 16) ? static_cast<int>(entropy::TX_8X16)
                                     : static_cast<int>(entropy::TX_4X8);
    const transforms::TxSize kTxSize =
        (LB == 16) ? transforms::TxSize::TX_8X16 : transforms::TxSize::TX_4X8;
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint16_t pred[2][kN] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][kN] = {}, dq[2][kN] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint16_t rec[2][kN] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[kN];
            for (int i = 0; i < kN; ++i)
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
            std::int32_t cb[kN] = {0};
            std::uint16_t blk[kN];
            std::memcpy(blk, pred[comp], sizeof(blk));
            transforms::TxfmParamHb tp{};
            tp.txType = tt;
            tp.txSize = kTxSize;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            transforms::highbdFwdTxfmHb(res, cb, CW, tp);
            transforms::quantizeFpHb(cb, qt, scan, kN, 0, qc[comp], dq[comp], &eob[comp]);
            if constexpr (LB == 16) {
                transforms::invTxfm2dAddHb8x16(dq[comp], blk, CW, blk, CW, tt, bd);
            } else {
                transforms::invTxfm2dAddHb(dq[comp], blk, CW, kTxSize, tt, bd);
            }
            for (int i = 0; i < kN; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                rec[comp][i] = blk[i];
            }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const entropy::BlockSize uvRateBs =
            (LB == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, static_cast<std::int32_t>(uvRateBs), LB, LB, px, py, false, 0, 0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out->uvMode = c.uv;
            out->angle = c.angle;
            out->txType = tt;
            out->eobU = eob[0];
            out->eobV = eob[1];
            std::memcpy(out->qcU, qc[0], sizeof(out->qcU));
            std::memcpy(out->dqU, dq[0], sizeof(out->dqU));
            std::memcpy(out->qcV, qc[1], sizeof(out->qcV));
            std::memcpy(out->dqV, dq[1], sizeof(out->dqV));
            std::memcpy(out->predU, rec[0], sizeof(out->predU));
            std::memcpy(out->predV, rec[1], sizeof(out->predV));
        }
    }
    // P3-8aa: mapped CFL chroma search on the HBD (10/12-bit) 4:2:2 keyframe
    // 8x8/16x16 lossy leaves (cfl_allowed = 1; allintra ENC_MR cfl_level = 1 ->
    // itr_th = 2, enc_mode_config.c:6469-6472). Mapped extension: the pinned
    // reference only carries the 4:2:0 HBD luma subsampling
    // (intra_prediction.c:437-445), so the AC input uses the horizontal-only
    // 4:2:2 mapping (cflLumaSubsampling422Hbd) followed by subtractAverage
    // over the CW x CH chroma block. The alpha search (md_cfl_rd_pick_alpha),
    // per-plane full loop at DCT_DCT TX_8X16/TX_4X8 (the CFL tx type,
    // product_coding_loop.c:3750) and the final cflCost <= bestCost compare
    // mirror cflSearchHbd and the HBD 4:2:0/4:4:4 CFL path; ties select CFL
    // (check_best_indepedant_cfl :3850-3958).
    if (lumaRecon != nullptr) {
        std::int16_t acQ3[mdc::kCflBufSquare] = {0};
        mdc::cflLumaSubsampling422Hbd(lumaRecon, lumaStride, acQ3, CW, CH);
        mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, (LB == 16) ? 7 : 5);
        std::uint16_t dcPred[2][kN] = {};
        predict(cands[0], dcPred);
        struct CflPlane {
            std::uint16_t eob = 0;
            std::uint64_t sse = 0;
            std::uint64_t bits = 0;
            std::int32_t qc[kN] = {};
            std::int32_t dq[kN] = {};
            std::uint16_t rec[kN] = {};
        };
        std::uint8_t cflLevels[TX_PAD_2D];
        std::int8_t cflCoeffCtx[l16_rdo::kMaxTxSquare];
        l16_rdo::TxbEstimateCtx cflTc{};
        cflTc.me = &me;
        cflTc.mdsSubresStep = 0;
        cflTc.mdsFastCoeffEstLevel = 1;
        cflTc.levelsBuf = cflLevels;
        cflTc.coeffContexts = cflCoeffCtx;
        cflTc.lumaMode = 0;
        cflTc.filterIntraMode = 5;
        cflTc.isInter = false;
        cflTc.reducedTxSet = true;
        cflTc.lumaTxbSkipCtx = 0;
        cflTc.cbTxbSkipCtx = 0;
        cflTc.crTxbSkipCtx = 0;
        cflTc.lumaDcSignCtx = 0;
        cflTc.cbDcSignCtx = 0;
        cflTc.crDcSignCtx = 0;
        cflTc.allowUpdateCdf = 0;
        cflTc.fc = nullptr;
        cflTc.fcSyntax = nullptr;
        auto evalCflPlane = [&](int comp, std::int32_t alphaQ3, CflPlane* ev) {
            std::uint16_t cflPred[kN] = {};
            mdc::cflPredictHbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, bd, CW, CH);
            std::int16_t res[kN];
            for (int i = 0; i < kN; ++i)
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - cflPred[i]);
            std::int32_t cb[kN] = {};
            *ev = CflPlane{};
            const transforms::TxType tt = transforms::TxType::DCT_DCT;
            std::uint16_t blk[kN];
            std::memcpy(blk, cflPred, sizeof(blk));
            transforms::TxfmParamHb tp{};
            tp.txType = tt;
            tp.txSize = kTxSize;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            transforms::highbdFwdTxfmHb(res, cb, CW, tp);
            transforms::quantizeFpHb(cb, qt, scan, kN, 0, ev->qc, ev->dq, &ev->eob);
            if constexpr (LB == 16) {
                transforms::invTxfm2dAddHb8x16(ev->dq, blk, CW, blk, CW, tt, bd);
            } else {
                transforms::invTxfm2dAddHb(ev->dq, blk, CW, kTxSize, tt, bd);
            }
            std::uint64_t sse = 0;
            for (int i = 0; i < kN; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                ev->rec[i] = blk[i];
            }
            ev->sse = sse;
            std::memset(cflLevels, 0, sizeof(cflLevels));
            std::memset(cflCoeffCtx, 0, sizeof(cflCoeffCtx));
            l16_rdo::TxbCoeffBufs bufs{};
            bufs.yBuffer = nullptr;
            bufs.uBuffer = (comp == 0) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
            bufs.vBuffer = (comp == 1) ? reinterpret_cast<const std::uint8_t*>(ev->qc) : nullptr;
            l16_rdo::TxbEstimateIn tin{};
            tin.ctx = &cflTc;
            tin.bufs = &bufs;
            tin.yOrigin = 0;
            tin.cbOrigin = 0;
            tin.yEob = 0;
            tin.cbEob = (comp == 0) ? ev->eob : 0;
            tin.crEob = (comp == 1) ? ev->eob : 0;
            tin.txSize = txSizeInt;
            tin.txSizeUv = txSizeInt;
            tin.txType = 0;
            tin.txTypeUv = 0;  // DCT_DCT
            tin.componentType =
                (comp == 0) ? l16_rdo::kComponentChromaCb : l16_rdo::kComponentChromaCr;
            l16_rdo::TxbEstimateOut tout{};
            l16_rdo::txbEstimateCoeffBits(tin, &tout);
            ev->bits = static_cast<std::uint64_t>(comp == 0 ? tout.cb : tout.cr);
        };
        const std::int64_t lam = static_cast<std::int64_t>(lambda);
        const std::int64_t modeRd = RDCOST(
            lam,
            static_cast<std::int64_t>(
                me.intraUvModeFacBits[1][lumaRow][static_cast<int>(intra::UV_CFL_PRED)]),
            0);
        std::uint64_t bestRdUv[CFL_JOINT_SIGNS][2];
        std::uint8_t bestC[CFL_JOINT_SIGNS][2];
        for (int plane = 0; plane < 2; ++plane) {
            CflPlane ev;
            evalCflPlane(plane, 0, &ev);
            for (int js = 0; js < CFL_JOINT_SIGNS; ++js) {
                bestRdUv[js][plane] = ~0ULL;
                bestC[js][plane] = 0;
            }
            const int jsNeg = (plane == 0) ? (0 * 3 + 1 - 1) : (1 * 3 + 0 - 1);
            const int jsPos = (plane == 0) ? (0 * 3 + 2 - 1) : (2 * 3 + 0 - 1);
            for (int js : {jsNeg, jsPos}) {
                bestRdUv[js][plane] = static_cast<std::uint64_t>(RDCOST(
                    lam,
                    static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][0]),
                    static_cast<std::int64_t>(ev.sse << 4)));
            }
        }
        std::uint64_t bestRd = ~0ULL;
        int bestJointSign = 0;
        bool bestJointSignFound = false;
        constexpr std::uint8_t kCflItrTh = 2;
        for (int plane = 0; plane < 2; ++plane) {
            for (int pnSign = 1; pnSign < 3; ++pnSign) {
                std::uint8_t progress = 0;
                for (std::uint8_t c = 0; c < CFL_ALPHABET_SIZE; ++c) {
                    std::uint8_t flag = 0;
                    if (c > kCflItrTh && progress < c) break;
                    CflPlane ev;
                    evalCflPlane(plane, (pnSign == 2 ? 1 : -1) * (static_cast<int>(c) + 1), &ev);
                    for (std::uint8_t i = 0; i < 3; ++i) {
                        const int js = (plane == 0) ? (pnSign * 3 + i - 1) : (i * 3 + pnSign - 1);
                        const std::uint64_t thisRd = static_cast<std::uint64_t>(RDCOST(
                            lam,
                            static_cast<std::int64_t>(ev.bits + me.cflAlphaFacBits[js][plane][c]),
                            static_cast<std::int64_t>(ev.sse << 4)));
                        if (thisRd >= bestRdUv[js][plane]) continue;
                        bestRdUv[js][plane] = thisRd;
                        bestC[js][plane] = c;
                        flag = kCflItrTh;
                        if (bestRdUv[js][1 - plane] == ~0ULL) continue;
                        const std::uint64_t totalRd =
                            thisRd + static_cast<std::uint64_t>(modeRd) + bestRdUv[js][1 - plane];
                        if (totalRd >= bestRd) continue;
                        bestRd = totalRd;
                        bestJointSign = js;
                        bestJointSignFound = true;
                    }
                    progress = static_cast<std::uint8_t>(progress + flag);
                }
            }
        }
        std::uint8_t alphaIdx = 0;
        if (bestJointSignFound) {
            alphaIdx = static_cast<std::uint8_t>(
                (bestC[bestJointSign][0] << CFL_ALPHABET_SIZE_LOG2) + bestC[bestJointSign][1]);
        }
        const std::int32_t alphaU = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 0);
        const std::int32_t alphaV = mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 1);
        CflPlane evU, evV;
        evalCflPlane(0, alphaU, &evU);
        evalCflPlane(1, alphaV, &evV);
        const std::uint64_t cflDist = evU.sse + evV.sse;
        const std::uint64_t cflBits = evU.bits + evV.bits;
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = static_cast<int>(intra::UV_CFL_PRED);
        f.angleDelta[0] = 0;
        f.angleDelta[1] = 0;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = static_cast<std::int8_t>(bestJointSign);
        f.cflAlphaIdx = alphaIdx;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const entropy::BlockSize uvRateBs =
            (LB == 16) ? entropy::BLOCK_16X16 : entropy::BLOCK_8X8;
        const std::uint64_t uvRateCfl = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, static_cast<std::int32_t>(uvRateBs), LB, LB, px, py, true, 0, 0));
        const std::uint64_t cflCost = static_cast<std::uint64_t>(RDCOST(
            lam, static_cast<std::int64_t>(cflBits + uvRateCfl),
            static_cast<std::int64_t>(cflDist << 4)));
        if (!haveBest || cflCost <= bestCost) {
            out->uvMode = static_cast<int>(intra::UV_CFL_PRED);
            out->angle = 0;
            out->txType = transforms::TxType::DCT_DCT;
            out->cflAlphaIdx = static_cast<int>(alphaIdx);
            out->cflAlphaSigns = bestJointSign;
            out->eobU = evU.eob;
            out->eobV = evV.eob;
            std::memcpy(out->qcU, evU.qc, sizeof(out->qcU));
            std::memcpy(out->dqU, evU.dq, sizeof(out->dqU));
            std::memcpy(out->qcV, evV.qc, sizeof(out->qcV));
            std::memcpy(out->dqV, evV.dq, sizeof(out->dqV));
            std::memcpy(out->predU, evU.rec, sizeof(out->predU));
            std::memcpy(out->predV, evV.rec, sizeof(out->predV));
        }
    }
}

// P3-8n: independent chroma UV mode search on the HBD 4:2:0 keyframe 8x8
// lossy leaf (4x4 chroma block at uvX = px/2, uvY = py/2, TX_4X4), the HBD
// analog of P3-8i on the 8-bit chain. Same candidate list/loop as
// chooseKeyframeChroma420Hb at DB = 4: 13 UV modes with the 7 angle deltas for
// the directional ones (61 candidates), fn_ptr->vf_hbd_10 distortion
// (svt_aom_highbd_10_variance4x4_c, svt_psnr.c:146-180) summed over Cb/Cr with
// the reference stable selection sort, the 16 lowest candidates plus
// UV_DC_PRED when absent, then the reference full loop (product_coding_loop.c:
// 7617-7731) with TX_4X4 (getIntraUvTxType), HBD forward/quantizeFpHb/inverse,
// txbEstimateCoeffBits and get_intra_uv_fast_rate at BLOCK_8X8 under the leaf
// luma row. Chroma SSE << 4, HBD keyframe lambda, strict '<'. P3-8v adds the
// CFL candidate (cflSearchHbd<4>) after the loop, mirroring
// chooseKeyframeChroma420Hb.
struct KeyframeChromaChoiceHb4 {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    int cflAlphaIdx = 0;
    int cflAlphaSigns = 0;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[16] = {}, dqU[16] = {}, qcV[16] = {}, dqV[16] = {};
    std::uint16_t predU[16] = {}, predV[16] = {};
};

void chooseKeyframeChroma420Hb4(const l16_rdo::MdRateEstimationContext& me,
                                std::uint32_t lambda, const transforms::QuantTables& qt,
                                const std::int16_t* scan4, const std::uint16_t* srcU,
                                const std::uint16_t* srcV, const std::uint16_t* reconU,
                                const std::uint16_t* reconV, int cw, int ch, int width,
                                int height, int px, int py, int lumaRow, int bd,
                                int aboveUv, int leftUv, KeyframeChromaChoiceHb4* out,
                                const std::uint16_t* lumaRecon = nullptr, int lumaStride = 0,
                                int lumaB = 0) {
    (void)ch;
    const int uvX = px / 2, uvY = py / 2;
    const bool hasTop = uvY > 0;
    const bool hasLeft = uvX > 0;
    const bool haveTR = keyframeGridTopRightPx(px, py, 8, 0, 0, width, height) > 0;
    const bool haveBL = keyframeGridBottomLeftPx(px, py, 8, 0, 0, width, height) > 0;
    const int nTop = hasTop ? 4 : 0;
    // P3-8n: same frame-edge clamp as the 16x16-leaf helper (reconintra.c:
    // 1739-1754, :1804-1820); with 8x8-aligned partial superblocks a
    // 4-aligned chroma leaf has either a full 4-pixel reference or none, so
    // this is defensive for the 8x8 leaves.
    const int nTR =
        haveTR ? ((cw - (uvX + 4)) < 4 ? (cw - (uvX + 4)) : 4) : 0;
    const int nLeft = hasLeft ? 4 : 0;
    const int nBL =
        haveBL ? ((ch - (uvY + 4)) < 4 ? (ch - (uvY + 4)) : 4) : 0;
    std::uint16_t above[2][8] = {}, left[2][8] = {}, al[2] = {}, srcBuf[2][16] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::uint16_t* cr = comp ? reconV : reconU;
        const std::uint16_t* cs = comp ? srcV : srcU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr[(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr[(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? cr[(uvY - 1) * cw + uvX - 1] : 0;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                srcBuf[comp][y * 4 + x] = cs[(uvY + y) * cw + uvX + x];
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint16_t pred[2][16]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsHigh(
                pred[comp], 4, intra::uv2y(static_cast<intra::UvPredictionMode>(c.uv)),
                c.angle, 4, 4, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx,
                -1, false, bd);
        }
    };
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint16_t pred[2][16] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        fastCost[i] = analysis::temporal::highbd10Var4x4(pred[0], 4, srcBuf[0], 4, &sse) +
                      analysis::temporal::highbd10Var4x4(pred[1], 4, srcBuf[1], 4, &sse);
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i)
        for (int j = i + 1; j < nCand; ++j)
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt = static_cast<int>(entropy::TX_4X4);
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint16_t pred[2][16] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][16] = {}, dq[2][16] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint16_t rec[2][16] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[16];
            for (int i = 0; i < 16; ++i)
                res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
            std::int32_t cb[16] = {0};
            std::uint16_t blk[16];
            std::memcpy(blk, pred[comp], sizeof(blk));
            transforms::fwdTxfm2d4x4N2(res, cb, 4, tt, bd);
            transforms::quantizeFpHb(cb, qt, scan4, 16, 0, qc[comp], dq[comp], &eob[comp]);
            transforms::invTxfm2dAddHb(dq[comp], blk, 4, transforms::TxSize::TX_4X4, tt, bd);
            for (int i = 0; i < 16; ++i) {
                const int d = static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                sse += static_cast<std::uint64_t>(d * d);
                rec[comp][i] = blk[i];
            }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, static_cast<std::int32_t>(entropy::BLOCK_8X8), 8, 8, px, py, false, 0, 0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out->uvMode = c.uv;
            out->angle = c.angle;
            out->txType = tt;
            out->eobU = eob[0];
            out->eobV = eob[1];
            std::memcpy(out->qcU, qc[0], sizeof(out->qcU));
            std::memcpy(out->dqU, dq[0], sizeof(out->dqU));
            std::memcpy(out->qcV, qc[1], sizeof(out->qcV));
            std::memcpy(out->dqV, dq[1], sizeof(out->dqV));
            std::memcpy(out->predU, rec[0], sizeof(out->predU));
            std::memcpy(out->predV, rec[1], sizeof(out->predV));
        }
    }
    // P3-8v: CFL candidate on the HBD 4:2:0 8x8 leaf (DB = 4, 4x4 chroma
    // block at uvX = px/2, uvY = py/2, TX_4X4, cfl_allowed = 1). Runs only
    // when the caller passes the leaf's luma reconstruction.
    if (lumaRecon != nullptr) {
        std::uint16_t dcPred[2][16] = {};
        predict(cands[0], dcPred);
        CflHbdResult cfl;
        cflSearchHbd<4>(me, lambda, qt, scan4, srcBuf[0], srcBuf[1], dcPred[0], dcPred[1],
                        lumaRecon, lumaStride, lumaB, bd, px, py, lumaRow,
                        static_cast<std::int32_t>(entropy::BLOCK_8X8), 8, false, &cfl);
        if (!haveBest || cfl.cost <= bestCost) {
            out->uvMode = static_cast<int>(intra::UV_CFL_PRED);
            out->angle = 0;
            out->txType = transforms::TxType::DCT_DCT;
            out->cflAlphaIdx = cfl.alphaIdx;
            out->cflAlphaSigns = cfl.alphaSigns;
            out->eobU = cfl.eobU;
            out->eobV = cfl.eobV;
            for (int i = 0; i < 16; ++i) {
                out->qcU[i] = cfl.qcU[i];
                out->dqU[i] = cfl.dqU[i];
                out->qcV[i] = cfl.qcV[i];
                out->dqV[i] = cfl.dqV[i];
                out->predU[i] = cfl.predU[i];
                out->predV[i] = cfl.predV[i];
            }
        }
    }
}

// P3-8p: visible-region VAR(32, 32) for the HBD 64x64-leaf chroma fast loop.
// Same accumulation and rounding as analysis::temporal::highbd10Var32x32
// (svt_psnr.c:125-163: *sse = (sse_long + 8) >> 4, *sum = (sum_long + 2) >> 2,
// var = sse - sum*sum/(w*h), clamped at 0), scored over the top-left w x h
// window so a partial right/bottom edge leaf follows the P3-8k visible-region
// rule (the 8-bit variancePair32x32Rect analog).
std::uint32_t highbd10Var32x32Rect(const std::uint16_t* a, int aStride,
                                   const std::uint16_t* b, int bStride, int w, int h,
                                   std::uint32_t* sse) {
    std::int64_t tsum = 0;
    std::uint64_t tsse = 0;
    for (int i = 0; i < h; ++i) {
        std::int32_t lsum = 0;
        for (int j = 0; j < w; ++j) {
            const int diff = a[j] - b[j];
            lsum += diff;
            tsse += (std::uint32_t)(diff * diff);
        }
        tsum += lsum;
        a += aStride;
        b += bStride;
    }
    *sse = (std::uint32_t)((tsse + 8) >> 4);
    const std::int32_t sum = (std::int32_t)((tsum + 2) >> 2);
    const std::int64_t var = (std::int64_t)(*sse) - ((std::int64_t)sum * sum) / (w * h);
    return (var >= 0) ? (std::uint32_t)var : 0;
}

// P3-8p: independent chroma UV mode search on the HBD (10/12-bit) 4:2:0
// keyframe 64x64 lossy leaf (32x32 chroma block at uvX = px/2, uvY = py/2,
// TX_32X32), the HBD analog of P3-8k. 61 candidates (13 UV modes; 7 angle
// deltas for UV_V_PRED..UV_D67_PRED), fn_ptr->vf_hbd_10 distortion
// (highbd10Var32x32Rect: full 32x32 for a complete leaf, visible chroma region
// for a partial edge leaf) on Cb and Cr with the reference stable selection
// sort, the 16 lowest candidates plus UV_DC_PRED when absent, then the
// reference full loop (product_coding_loop.c:7617-7731) with TX_32X32
// (getIntraUvTxType = DCT_DCT), HBD forward/quantizeFpHb/inverse,
// txbEstimateCoeffBits and get_intra_uv_fast_rate at BLOCK_64X64 under the
// leaf's luma mode, RDCOST with the HBD keyframe lambda and chroma SSE << 4.
// cfl_allowed is 0 for a 64x64 leaf, so no CFL candidate runs.
// Availability: every 64x64 leaf origin is 64-aligned, so haveTR = hasTop &&
// (px + 64) < width with nTR = min(32, (width - (px + 64)) / 2), and
// haveBL = 0 (the P3-8k luma-64 rule on the HBD single-tile grid).
struct KeyframeChromaChoiceHb32 {
    int uvMode = static_cast<int>(intra::UV_DC_PRED);
    int angle = 0;
    transforms::TxType txType = transforms::TxType::DCT_DCT;
    std::uint16_t eobU = 0, eobV = 0;
    std::int32_t qcU[1024] = {}, dqU[1024] = {}, qcV[1024] = {}, dqV[1024] = {};
    std::uint16_t predU[1024] = {}, predV[1024] = {};
};

void chooseKeyframeChroma420Hb32(const l16_rdo::MdRateEstimationContext& me,
                                 std::uint32_t lambda, const transforms::QuantTables& qt,
                                 const std::int16_t* scan32, const std::uint16_t* srcU,
                                 const std::uint16_t* srcV, const std::uint16_t* reconU,
                                 const std::uint16_t* reconV, int cw, int ch, int width,
                                 int height, int px, int py, int lumaRow, int bd,
                                 int aboveUv, int leftUv, KeyframeChromaChoiceHb32* out) {
    (void)height;
    const int uvX = px / 2, uvY = py / 2;
    const bool hasTop = uvY > 0;
    const bool hasLeft = uvX > 0;
    const int chromaVisW = (cw - uvX) < 32 ? (cw - uvX) : 32;
    const int chromaVisH = (ch - uvY) < 32 ? (ch - uvY) : 32;
    const int nTop = hasTop ? chromaVisW : 0;
    const int nLeft = hasLeft ? chromaVisH : 0;
    const int nTR = (hasTop && (px + 64) < width)
                        ? (((width - (px + 64)) / 2) < 32 ? ((width - (px + 64)) / 2) : 32)
                        : 0;
    const int nBL = 0;
    std::uint16_t above[2][64] = {}, left[2][64] = {}, al[2] = {}, srcBuf[2][1024] = {};
    for (int comp = 0; comp < 2; ++comp) {
        const std::uint16_t* cr = comp ? reconV : reconU;
        const std::uint16_t* cs = comp ? srcV : srcU;
        for (int i = 0; i < nTop + nTR; ++i) above[comp][i] = cr[(uvY - 1) * cw + uvX + i];
        for (int i = 0; i < nLeft + nBL; ++i) left[comp][i] = cr[(uvY + i) * cw + uvX - 1];
        al[comp] = (hasTop && hasLeft) ? cr[(uvY - 1) * cw + uvX - 1] : 0;
        for (int y = 0; y < chromaVisH; ++y)
            for (int x = 0; x < chromaVisW; ++x)
                srcBuf[comp][y * 32 + x] = cs[(uvY + y) * cw + uvX + x];
    }
    intra::NeighborContext nctx;
    nctx.aboveMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(aboveUv)));
    nctx.leftMode = static_cast<intra::PredictionMode>(
        intra::uv2y(static_cast<intra::UvPredictionMode>(leftUv)));
    struct UvCand {
        int uv;
        int angle;
    };
    UvCand cands[64];
    int nCand = 0;
    for (int uv = 0; uv <= static_cast<int>(intra::UV_PAETH_PRED); ++uv) {
        const bool directional = uv >= static_cast<int>(intra::UV_V_PRED) &&
                                 uv <= static_cast<int>(intra::UV_D67_PRED);
        const int count = directional ? 7 : 1;
        for (int c = 0; c < count; ++c) {
            cands[nCand].uv = uv;
            cands[nCand].angle = directional ? (c - 3) : 0;
            ++nCand;
        }
    }
    auto predict = [&](const UvCand& c, std::uint16_t pred[2][1024]) {
        for (int comp = 0; comp < 2; ++comp) {
            intra::buildIntraPredictorsHigh(
                pred[comp], 32, intra::uv2y(static_cast<intra::UvPredictionMode>(c.uv)),
                c.angle, 32, 32, al[comp], above[comp], nTop, nTR, left[comp], nLeft, nBL, nctx,
                -1, false, bd);
        }
    };
    std::uint32_t fastCost[64] = {0};
    for (int i = 0; i < nCand; ++i) {
        std::uint16_t pred[2][1024] = {};
        predict(cands[i], pred);
        std::uint32_t sse = 0;
        fastCost[i] = highbd10Var32x32Rect(pred[0], 32, srcBuf[0], 32, chromaVisW, chromaVisH,
                                           &sse) +
                      highbd10Var32x32Rect(pred[1], 32, srcBuf[1], 32, chromaVisW, chromaVisH,
                                           &sse);
    }
    int order[64];
    for (int i = 0; i < nCand; ++i) order[i] = i;
    for (int i = 0; i < nCand - 1; ++i)
        for (int j = i + 1; j < nCand; ++j)
            if (fastCost[order[j]] < fastCost[order[i]]) {
                const int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
    int nfl = 16;
    bool dcFound = false;
    for (int k = 0; k < (nCand < nfl ? nCand : nfl); ++k) {
        if (cands[order[k]].uv == static_cast<int>(intra::UV_DC_PRED)) {
            dcFound = true;
            break;
        }
    }
    if (!dcFound) {
        order[nfl] = 0;  // UV_DC_PRED is candidate 0 (first injected)
        ++nfl;
        nfl = nCand < nfl ? nCand : nfl;
    }
    const int txSizeInt = static_cast<int>(entropy::TX_32X32);
    std::uint64_t bestCost = ~0ULL;
    bool haveBest = false;
    for (int k = 0; k < nfl; ++k) {
        const UvCand c = cands[order[k]];
        std::uint16_t pred[2][1024] = {};
        predict(c, pred);
        const int txTypeInt = l16_rdo::getIntraUvTxType(c.uv, txSizeInt, 1);
        const transforms::TxType tt = static_cast<transforms::TxType>(txTypeInt);
        std::int32_t qc[2][1024] = {}, dq[2][1024] = {};
        std::uint16_t eob[2] = {0, 0};
        std::uint64_t sse = 0;
        std::uint16_t rec[2][1024] = {};
        for (int comp = 0; comp < 2; ++comp) {
            std::int16_t res[1024] = {0};
            for (int y = 0; y < chromaVisH; ++y)
                for (int x = 0; x < chromaVisW; ++x) {
                    const int i = y * 32 + x;
                    res[i] = static_cast<std::int16_t>(srcBuf[comp][i] - pred[comp][i]);
                }
            std::int32_t cb[1024] = {0};
            std::uint16_t blk[1024];
            std::memcpy(blk, pred[comp], sizeof(blk));
            transforms::TxfmParamHb tp{};
            tp.txType = tt;
            tp.txSize = transforms::TxSize::TX_32X32;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            transforms::highbdFwdTxfmHb(res, cb, 32, tp);
            // TX_32X32 uses log_scale 1 (av1_get_tx_scale_tab[TX_32X32] = 1;
            // quantizeFp32x32 and the existing HBD TX_32X32 chroma paths).
            transforms::quantizeFpHb(cb, qt, scan32, 1024, 1, qc[comp], dq[comp], &eob[comp]);
            transforms::invTxfm2dAddHb(dq[comp], blk, 32, transforms::TxSize::TX_32X32, tt, bd);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    const int i = y * 32 + x;
                    if (x < chromaVisW && y < chromaVisH) {
                        const int d =
                            static_cast<int>(blk[i]) - static_cast<int>(srcBuf[comp][i]);
                        sse += static_cast<std::uint64_t>(d * d);
                    }
                    rec[comp][i] = blk[i];
                }
        }
        std::uint8_t levels[TX_PAD_2D];
        std::int8_t coeffCtx[l16_rdo::kMaxTxSquare];
        std::memset(levels, 0, sizeof(levels));
        std::memset(coeffCtx, 0, sizeof(coeffCtx));
        l16_rdo::TxbEstimateCtx tc{};
        tc.me = &me;
        tc.mdsSubresStep = 0;
        tc.mdsFastCoeffEstLevel = 1;
        tc.levelsBuf = levels;
        tc.coeffContexts = coeffCtx;
        tc.lumaMode = 0;
        tc.filterIntraMode = 5;
        tc.isInter = false;
        tc.reducedTxSet = true;
        tc.lumaTxbSkipCtx = 0;
        tc.cbTxbSkipCtx = 0;
        tc.crTxbSkipCtx = 0;
        tc.lumaDcSignCtx = 0;
        tc.cbDcSignCtx = 0;
        tc.crDcSignCtx = 0;
        tc.allowUpdateCdf = 0;
        tc.fc = nullptr;
        tc.fcSyntax = nullptr;
        l16_rdo::TxbCoeffBufs bufs{
            nullptr, reinterpret_cast<const std::uint8_t*>(qc[0]),
            reinterpret_cast<const std::uint8_t*>(qc[1])};
        l16_rdo::TxbEstimateIn tin{};
        tin.ctx = &tc;
        tin.bufs = &bufs;
        tin.yOrigin = 0;
        tin.cbOrigin = 0;
        tin.yEob = 0;
        tin.cbEob = eob[0];
        tin.crEob = eob[1];
        tin.txSize = txSizeInt;
        tin.txSizeUv = txSizeInt;
        tin.txType = 0;
        tin.txTypeUv = txTypeInt;
        tin.componentType = l16_rdo::kComponentChroma;
        l16_rdo::TxbEstimateOut tout{};
        l16_rdo::txbEstimateCoeffBits(tin, &tout);
        l16_rdo::IntraFastCandidate f{};
        f.mode = lumaRow;
        f.uvMode = c.uv;
        f.angleDelta[0] = 0;
        f.angleDelta[1] = c.angle;
        f.filterIntraMode = 5;
        f.cflAlphaSigns = 0;
        f.cflAlphaIdx = 0;
        f.useIntrabc = false;
        f.paletteSize[0] = -1;
        f.paletteSize[1] = -1;
        const std::uint64_t uvRate = static_cast<std::uint64_t>(l16_rdo::getIntraUvFastRate(
            &me, f, static_cast<std::int32_t>(entropy::BLOCK_64X64), 64, 64, px, py, false, 0,
            0));
        const std::uint64_t cost = static_cast<std::uint64_t>(RDCOST(
            static_cast<std::int64_t>(lambda),
            static_cast<std::int64_t>(tout.cb + tout.cr + uvRate),
            static_cast<std::int64_t>(sse << 4)));
        if (!haveBest || cost < bestCost) {
            haveBest = true;
            bestCost = cost;
            out->uvMode = c.uv;
            out->angle = c.angle;
            out->txType = tt;
            out->eobU = eob[0];
            out->eobV = eob[1];
            std::memcpy(out->qcU, qc[0], sizeof(out->qcU));
            std::memcpy(out->dqU, dq[0], sizeof(out->dqU));
            std::memcpy(out->qcV, qc[1], sizeof(out->qcV));
            std::memcpy(out->dqV, dq[1], sizeof(out->dqV));
            std::memcpy(out->predU, rec[0], sizeof(out->predU));
            std::memcpy(out->predV, rec[1], sizeof(out->predV));
        }
    }
}

void encodeFrameKeyframeGridHbd10Q(const std::uint16_t* srcY, std::uint16_t* reconY,
                                   const std::uint16_t* srcU, const std::uint16_t* srcV,
                                   std::uint16_t* reconU, std::uint16_t* reconV, int width,
                                   int height, std::int32_t qindex, entropy::AomWriter* writer,
                                   entropy::EcFrameContext* fc,
                                   entropy::DcSignLevelCoeffNaWide* naY,
                                   entropy::DcSignLevelCoeffNaWide* naU,
                                   entropy::DcSignLevelCoeffNaWide* naV, int monochrome,
                                   const KeyframeRestorationState* rst, int chroma444,
                                   int chroma422, int bitDepth) {
    if (writer == nullptr || fc == nullptr || naY == nullptr || naU == nullptr ||
        naV == nullptr || srcY == nullptr || reconY == nullptr)
        return;
    if (!monochrome && (srcU == nullptr || srcV == nullptr || reconU == nullptr ||
                         reconV == nullptr))
        return;
    if (qindex < 0 || qindex > 255) return;
    const bool lossless = (qindex == 0);
    if (!(lossless ? keyframeLosslessGeometryValid(width, height)
                   : keyframeHbdGeometryValid(width, height)))
        return;
    // Checkpoint 1: 10-bit 4:4:4 keyframes use full-size chroma planes at
    // 64-multiple dimensions (lossless leaf64 x4 WHT on the chroma planes;
    // lossy four TX_32X32 DCT_DCT TUs per plane).
    if (chroma444 && monochrome)
        return;
    if (chroma422 && monochrome)
        return;
    const int bd = bitDepth;
    const int cw = chroma444 ? width : width / 2;
    const int ch = (chroma444 || chroma422) ? height : height / 2;
    const int lumaMiCols = width / 4, lumaMiRows = height / 4;
    const int chromaMiCols = cw / 4, chromaMiRows = ch / 4;
    transforms::QuantTables qt;
    transforms::buildQuantTablesBd(qindex, bd, qt);
    std::int16_t scan32[1024], scan16[256], scan8[64], scan8x16[128], scan4[16],
        scan4x8[32];
    transforms::defaultScan32x32(scan32);
    transforms::defaultScan16x16(scan16);
    transforms::defaultScan8x8(scan8);
    transforms::defaultScan8x16(scan8x16);
    transforms::defaultScan4x8(scan4x8);
    transforms::defaultScan4x4(scan4);
    // P3-7b: HBD keyframe intra TXT state (frame-start rate tables + HBD
    // keyframe full lambda); lossless/q0 leaves stay DCT_DCT.
    std::unique_ptr<InterRateTables> txtTables;
    std::uint32_t txtLambda = 0;
    if (qindex > 0) {
        txtTables = std::make_unique<InterRateTables>();
        buildDefaultInterRateTables(txtTables.get(), qindex, 0);
        txtLambda = keyframeHbdLambda(qindex);
    }
    std::uint8_t pAbove[1024], pLeft[1024];
    std::memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
    std::memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
    // P3-8c: per-mi decided luma modes for the HBD keyframe mode context and
    // predictor neighbour context (above/left of each leaf).
    std::uint8_t modeAbove[1024], modeLeft[1024];
    std::memset(modeAbove, static_cast<int>(intra::DC_PRED), sizeof(modeAbove));
    std::memset(modeLeft, static_cast<int>(intra::DC_PRED), sizeof(modeLeft));
    // P3-8m: per-chroma-mi decided UV modes for the 4:2:0 independent chroma
    // search neighbour filt-type context; frame-start default UV_DC_PRED.
    std::uint8_t uvModeAbove[1024], uvModeLeft[1024];
    std::memset(uvModeAbove, static_cast<int>(intra::UV_DC_PRED), sizeof(uvModeAbove));
    std::memset(uvModeLeft, static_cast<int>(intra::UV_DC_PRED), sizeof(uvModeLeft));
    entropy::initDefaultEcFrameContext(fc, qindex);
    entropy::odEcEncReset(&writer->ec);
    writer->allow_update_cdf = 1;
    writer->pos = 0;
    // P3-8c/P3-8d: filter-intra flag 0 costs from the frame-start default CDFs
    // (DC only: the only mode where the flag is allowed).
    std::int32_t fic8[2] = {0, 0}, fic16[2] = {0, 0};
    l16_rdo::getSyntaxRateFromCdf(fic8, fc->filter_intra_cdfs[entropy::BLOCK_8X8], nullptr);
    l16_rdo::getSyntaxRateFromCdf(fic16, fc->filter_intra_cdfs[entropy::BLOCK_16X16],
                                  nullptr);
    const std::int32_t filterIntraCost8 = fic8[0];
    const std::int32_t filterIntraCost16 = fic16[0];
    // P3-8h: FI candidate costs (flag=1 and the five filter mode symbols) from
    // the same frame-start default CDFs.
    const std::int32_t filterIntraOnCost8 = fic8[1];
    const std::int32_t filterIntraOnCost16 = fic16[1];
    std::int32_t fiModeCosts[5] = {0, 0, 0, 0, 0};
    l16_rdo::getSyntaxRateFromCdf(fiModeCosts, fc->filter_intra_mode_cdf, nullptr);
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::DC_PRED;
    nctx.leftMode = intra::DC_PRED;

    auto leaf64 = [&](int px, int py) {
        const int miRow = py / 4, miCol = px / 4;
        const bool hasTop = py > 0;
        const bool hasLeft = px > 0;
        const int aboveMode = hasTop ? modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
        const int leftMode = hasLeft ? modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
        const int vw = (width - px) < 64 ? (width - px) : 64;
        const int vh = (height - py) < 64 ? (height - py) : 64;
        if (lossless) {
            for (int rr = 0; rr < 16; ++rr)
                for (int cc = 0; cc < 16; ++cc) {
                    modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
                    modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
                }
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_64X64, entropy::DC_PRED,
                                     topCtx, leftCtx, 0);
            if (!monochrome)
                entropy::writeUvMode(writer, fc, 0, entropy::DC_PRED, entropy::UV_DC_PRED);
            for (int ty = 0; ty < vh; ty += 4)
                for (int tx = 0; tx < vw; tx += 4)
                    emitHbdLossless4x4TU(srcY, width, reconY, width, px + tx, py + ty,
                                          miRow + ty / 4, miCol + tx / 4,
                                          entropy::BLOCK_64X64, entropy::COMPONENT_LUMA, naY,
                                          lumaMiCols, lumaMiRows, writer, fc, scan4, bd);
            if (!monochrome) {
            const int uvX = chroma444 ? px : px / 2;
            const int uvY = (chroma444 || chroma422) ? py : py / 2;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
            const int uvw = chroma444
                                ? vw
                                : (chroma422 ? vw / 2
                                             : (((cw - uvX) < 32) ? (cw - uvX) : 32));
            const int uvh = (chroma444 || chroma422)
                                ? vh
                                : (((ch - uvY) < 32) ? (ch - uvY) : 32);
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ?
                    srcV
                    : srcU;
                std::uint16_t* crecon = comp ?
                    reconV
                    : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ?
                    naV
                    : naU;
                for (int ty = 0; ty < uvh; ty += 4)
                    for (int tx = 0; tx < uvw; tx += 4)
                        emitHbdLossless4x4TU(csrc, cw, crecon, cw, uvX + tx, uvY + ty,
                                              uvmiRow + ty / 4, uvmiCol + tx / 4,
                                              chroma444
                                                  ? entropy::BLOCK_64X64
                                                  : (chroma422 ? entropy::BLOCK_32X64
                                                               : entropy::BLOCK_32X32),
                                              entropy::COMPONENT_CHROMA,
                                              cna, chromaMiCols, chromaMiRows, writer, fc,
                                              scan4, bd);
            }
            }
            return;
        }
        // ---- lossy luma: 64x64 intra mode search + TX_64X64 DCT_DCT ----
        // P3-8e: the 13-mode search at BLOCK_64X64 (TX_64X64 DCT_DCT only;
        // no TXT search, no filter-intra flag).
        const int nTopRight = (hasTop && (px + 64) < width)
                                  ? (((width - px - 64) < 64) ? (width - px - 64) : 64)
                                  : 0;
        IntraModeChoiceHb64 choice;
        if (qindex > 0 && txtTables) {
            chooseIntraLumaModeHb64(txtTables->me, txtLambda, qt, scan32, srcY, reconY,
                                    width, px, py, bd, vw, vh, hasTop, hasLeft, aboveMode,
                                    leftMode, nTopRight, &choice);
        } else {
            // q0 / no TXT tables: fixed DC predictor + DCT_DCT (the decoder's q0 rule).
            std::uint16_t above[64] = {0}, left[64] = {0};
            if (hasTop)
                for (int i = 0; i < vw; ++i) above[i] = reconY[(py - 1) * width + px + i];
            if (hasLeft)
                for (int i = 0; i < vh; ++i) left[i] = reconY[(py + i) * width + px - 1];
            const std::uint16_t aboveLeft =
                (hasTop && hasLeft) ? reconY[(py - 1) * width + px - 1] : 0;
            intra::NeighborContext lnctx;
            lnctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            lnctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            intra::buildIntraPredictorsHigh(choice.pred, 64, intra::DC_PRED, 0, 64, 64,
                                            aboveLeft, above, hasTop ? vw : 0, 0, left,
                                            hasLeft ? vh : 0, 0, lnctx, -1, false, bd);
            std::int16_t res[4096] = {0};
            for (int y = 0; y < vh; ++y)
                for (int x = 0; x < vw; ++x)
                    res[y * 64 + x] = static_cast<std::int16_t>(
                        srcY[(py + y) * width + px + x] - choice.pred[y * 64 + x]);
            transforms::TxfmParamHb tp{};
            tp.txType = transforms::TxType::DCT_DCT;
            tp.txSize = transforms::TxSize::TX_64X64;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            std::int32_t coeff64[4096] = {0};
            transforms::highbdFwdTxfmHb(res, coeff64, 64, tp);
            std::int32_t coeffTok[1024] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) coeffTok[r * 32 + c] = coeff64[r * 64 + c];
            transforms::quantizeFpHb(coeffTok, qt, scan32, 1024, 2, choice.qc, choice.dq,
                                     &choice.eob);
            choice.mode = static_cast<int>(intra::DC_PRED);
            choice.angle = 0;
        }
        for (int rr = 0; rr < 16; ++rr)
            for (int cc = 0; cc < 16; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
            }
        // P3-8p: HBD 4:2:0 64x64-leaf independent chroma UV mode search. The
        // search runs before the symbols are written; it needs only the
        // reconstructed chroma edges and neighbour UV modes, not this leaf's
        // luma recon. cfl_allowed is 0 for a 64x64 leaf.
        KeyframeChromaChoiceHb32 chroma;
        bool chromaChosen = false;
        if (!monochrome && !chroma444 && !chroma422 && txtTables) {
            const int uvmiColT = (px / 2) / 4, uvmiRowT = (py / 2) / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            chooseKeyframeChroma420Hb32(txtTables->me, txtLambda, qt, scan32, srcU, srcV,
                                        reconU, reconV, cw, ch, width, height, px, py,
                                        choice.mode, bd, aboveUv, leftUv, &chroma);
            chromaChosen = true;
        }
        {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_64X64,
                                     static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                     leftCtx, choice.angle);
            if (!monochrome) {
                entropy::writeUvMode(writer, fc, 0,
                                     static_cast<entropy::PredictionMode>(choice.mode),
                                     chromaChosen
                                         ? static_cast<entropy::UvPredictionMode>(chroma.uvMode)
                                         : entropy::UV_DC_PRED);
                if (chromaChosen) {
                    entropy::writeUvAngleDelta(
                        writer, fc, entropy::BLOCK_64X64,
                        static_cast<entropy::UvPredictionMode>(chroma.uvMode), chroma.angle);
                }
            }
            entropy::writeBlockCoeffs(
                writer, fc, naY, choice.qc, scan32, entropy::TX_64X64, entropy::BLOCK_64X64,
                choice.eob, miRow, miCol, 1,
                static_cast<entropy::PredictionMode>(choice.mode), entropy::COMPONENT_LUMA,
                entropy::DCT_DCT, qindex, 0, lumaMiCols, lumaMiRows);
        }
        {
            std::uint16_t blk[4096];
            std::memcpy(blk, choice.pred, sizeof(blk));
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = choice.dq[r * 32 + c];
            transforms::invTxfm2dAddHb64x64(dq64, blk, 64, blk, 64,
                                            transforms::TxType::DCT_DCT, bd);
            for (int y = 0; y < vh; ++y)
                for (int x = 0; x < vw; ++x)
                    reconY[(py + y) * width + px + x] = blk[y * 64 + x];
        }

        if (!monochrome) {
        if (chroma444) {
            // 10-bit 4:4:4 lossy chroma: a 64x64 DC_PRED block at luma
            // coordinates coded as four TX_32X32 DCT_DCT TUs per plane. The
            // decoder predicts each 32x32 chroma TU from the current
            // reconstruction, so every TU builds its own DC predictor from
            // the recon neighbours already written in raster order.
            const int uvX = px, uvY = py;
            const int uvmiCol = uvX / 4, uvmiRow = uvY / 4;
            const int uvw = ((cw - uvX) < 64) ? (cw - uvX) : 64;
            const int uvh = ((ch - uvY) < 64) ? (ch - uvY) : 64;
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ? srcV : srcU;
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                for (int ty = 0; ty < uvh; ty += 32)
                    for (int tx = 0; tx < uvw; tx += 32) {
                        const int tuW = (uvw - tx) < 32 ? (uvw - tx) : 32;
                        const int tuH = (uvh - ty) < 32 ? (uvh - ty) : 32;
                        const int txX = uvX + tx, txY = uvY + ty;
                        const bool tTop = txY > 0;
                        const bool tLeft = txX > 0;
                        const int nTop =
                            tTop ? ((cw - txX) < 32 ? (cw - txX) : 32) : 0;
                        const int nLeft =
                            tLeft ? ((ch - txY) < 32 ? (ch - txY) : 32) : 0;
                        std::uint16_t cabove[32] = {0}, cleft[32] = {0}, cpred[1024] = {0};
                        if (tTop)
                            for (int i = 0; i < nTop; ++i)
                                cabove[i] = crecon[(txY - 1) * cw + txX + i];
                        if (tLeft)
                            for (int i = 0; i < nLeft; ++i)
                                cleft[i] = crecon[(txY + i) * cw + txX - 1];
                        const std::uint16_t cAl =
                            (tTop && tLeft) ? crecon[(txY - 1) * cw + txX - 1] : 0;
                        intra::buildIntraPredictorsHigh(cpred, 32, intra::DC_PRED, 0, 32, 32,
                                                        cAl, cabove, nTop, 0, cleft, nLeft, 0,
                                                        nctx, -1, false, bd);
                        std::int16_t cres[1024] = {0};
                        for (int y = 0; y < tuH; ++y)
                            for (int x = 0; x < tuW; ++x)
                                cres[y * 32 + x] = static_cast<std::int16_t>(
                                    csrc[(txY + y) * cw + txX + x] - cpred[y * 32 + x]);
                        transforms::TxfmParamHb ctp{};
                        ctp.txType = transforms::TxType::DCT_DCT;
                        ctp.txSize = transforms::TxSize::TX_32X32;
                        ctp.lossless = 0;
                        ctp.bd = bd;
                        ctp.isHbd = 1;
                        ctp.eob = 0;
                        std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
                        transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
                        std::uint16_t ceob = 0;
                        transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
                        entropy::writeBlockCoeffs(
                            writer, fc, cna, cqc, scan32, entropy::TX_32X32,
                            entropy::BLOCK_64X64, ceob, uvmiRow + ty / 4, uvmiCol + tx / 4,
                            1, entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                            entropy::DCT_DCT, qindex, 0, chromaMiCols, chromaMiRows);
                        std::uint16_t cblk[1024];
                        std::memcpy(cblk, cpred, sizeof(cpred));
                        transforms::invTxfm2dAddHb32x32(cdq, cblk, 32, cblk, 32,
                                                        transforms::TxType::DCT_DCT, bd);
                for (int y = 0; y < tuH; ++y)
                    for (int x = 0; x < tuW; ++x)
                        crecon[(txY + y) * cw + txX + x] = cblk[y * 32 + x];
            }
        }
        return;
    }
    if (chroma422) {
        // 10-bit 4:2:2 lossy chroma: a 64x64 luma leaf maps to a 32x64
        // chroma block at luma coordinates (half width, full height). AV1's
        // chroma transform for a 64x64 luma block at 4:2:2 is TX_32X32, so
        // each plane is coded as two TX_32X32 DCT_DCT TUs stacked
        // vertically; each TU builds its DC predictor from the current
        // chroma recon (the lower TU sees the upper TU's bottom row).
        const int uvX = px / 2, uvY = py;
        const int uvw = ((cw - uvX) < 32) ? (cw - uvX) : 32;
        const int uvh = ((ch - uvY) < 64) ? (ch - uvY) : 64;
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ? srcV : srcU;
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
            for (int ty = 0; ty < uvh; ty += 32) {
                const int tuW = uvw < 32 ? uvw : 32;
                const int tuH = (uvh - ty) < 32 ? (uvh - ty) : 32;
                const int txX = uvX, txY = uvY + ty;
                const bool tTop = txY > 0;
                const bool tLeft = txX > 0;
                const int nTop = tTop ? ((cw - txX) < 32 ? (cw - txX) : 32) : 0;
                const int nLeft = tLeft ? ((ch - txY) < 32 ? (ch - txY) : 32) : 0;
                std::uint16_t cabove[32] = {0}, cleft[32] = {0}, cpred[1024] = {0};
                if (tTop)
                    for (int i = 0; i < nTop; ++i)
                        cabove[i] = crecon[(txY - 1) * cw + txX + i];
                if (tLeft)
                    for (int i = 0; i < nLeft; ++i)
                        cleft[i] = crecon[(txY + i) * cw + txX - 1];
                const std::uint16_t cAl =
                    (tTop && tLeft) ? crecon[(txY - 1) * cw + txX - 1] : 0;
                intra::buildIntraPredictorsHigh(cpred, 32, intra::DC_PRED, 0, 32, 32,
                                                cAl, cabove, nTop, 0, cleft, nLeft, 0,
                                                nctx, -1, false, bd);
                std::int16_t cres[1024] = {0};
                for (int y = 0; y < tuH; ++y)
                    for (int x = 0; x < tuW; ++x)
                        cres[y * 32 + x] = static_cast<std::int16_t>(
                            csrc[(txY + y) * cw + txX + x] - cpred[y * 32 + x]);
                transforms::TxfmParamHb ctp{};
                ctp.txType = transforms::TxType::DCT_DCT;
                ctp.txSize = transforms::TxSize::TX_32X32;
                ctp.lossless = 0;
                ctp.bd = bd;
                ctp.isHbd = 1;
                ctp.eob = 0;
                std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
                transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
                std::uint16_t ceob = 0;
                transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
                entropy::writeBlockCoeffs(
                    writer, fc, cna, cqc, scan32, entropy::TX_32X32,
                    entropy::BLOCK_32X64, ceob, (uvY + ty) / 4, uvX / 4, 1,
                    entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                    entropy::DCT_DCT, qindex, 0, chromaMiCols, chromaMiRows);
                std::uint16_t cblk[1024];
                std::memcpy(cblk, cpred, sizeof(cpred));
                transforms::invTxfm2dAddHb32x32(cdq, cblk, 32, cblk, 32,
                                               transforms::TxType::DCT_DCT, bd);
                for (int y = 0; y < tuH; ++y)
                    for (int x = 0; x < tuW; ++x)
                        crecon[(txY + y) * cw + txX + x] = cblk[y * 32 + x];
            }
        }
        return;
    }
    const int uvX = px / 2, uvY = py / 2;
        const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
        const int uvw = ((cw - uvX) < 32) ? (cw - uvX) : 32;
        const int uvh = ((ch - uvY) < 32) ? (ch - uvY) : 32;
        if (chromaChosen) {
            // P3-8p: 4:2:0 lossy chroma uses the searched UV mode (32x32
            // TX_32X32) and its UV-derived tx type; the chroma mi mode arrays
            // carry the mode for the neighbour filt-type context of later
            // leaves. Only the visible chroma region is written (partial edge
            // leaf rule).
            for (int rr = 0; rr < 8; ++rr)
                for (int cc = 0; cc < 8; ++cc) {
                    uvModeAbove[uvmiCol + cc] = static_cast<std::uint8_t>(chroma.uvMode);
                    uvModeLeft[uvmiRow + rr] = static_cast<std::uint8_t>(chroma.uvMode);
                }
            for (int comp = 0; comp < 2; ++comp) {
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
                const std::uint16_t* crec = comp ? chroma.predV : chroma.predU;
                const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
                entropy::writeBlockCoeffs(
                    writer, fc, cna, cqc, scan32, entropy::TX_32X32, entropy::BLOCK_32X32,
                    ceob, uvmiRow, uvmiCol, 1,
                    static_cast<entropy::PredictionMode>(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode))),
                    entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma.txType)), qindex, 0,
                    chromaMiCols, chromaMiRows);
                for (int y = 0; y < uvh; ++y)
                    for (int x = 0; x < uvw; ++x)
                        crecon[(uvY + y) * cw + uvX + x] = crec[y * 32 + x];
            }
            return;
        }
        for (int rr = 0; rr < 8; ++rr)
            for (int cc = 0; cc < 8; ++cc) {
                uvModeAbove[uvmiCol + cc] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
                uvModeLeft[uvmiRow + rr] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
            }
        const bool cHasTop = uvY > 0;
        const bool cHasLeft = uvX > 0;
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ? srcV : srcU;
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
            std::uint16_t cabove[32] = {0}, cleft[32] = {0}, cpred[1024] = {0};
            if (cHasTop)
                for (int i = 0; i < uvw; ++i)
                    cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
            if (cHasLeft)
                for (int i = 0; i < uvh; ++i)
                    cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
            const std::uint16_t cAl =
                (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
            intra::buildIntraPredictorsHigh(cpred, 32, intra::DC_PRED, 0, 32, 32, cAl,
                                            cabove, cHasTop ? uvw : 0, 0, cleft,
                                            cHasLeft ? uvh : 0, 0, nctx, -1, false, bd);
            std::int16_t cres[1024] = {0};
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x)
                    cres[y * 32 + x] = static_cast<std::int16_t>(
                        csrc[(uvY + y) * cw + uvX + x] - cpred[y * 32 + x]);
            transforms::TxfmParamHb ctp{};
            ctp.txType = transforms::TxType::DCT_DCT;
            ctp.txSize = transforms::TxSize::TX_32X32;
            ctp.lossless = 0;
            ctp.bd = bd;
            ctp.isHbd = 1;
            ctp.eob = 0;
            std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
            transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
            std::uint16_t ceob = 0;
            transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
            entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan32,
                                      entropy::TX_32X32, entropy::BLOCK_32X32, ceob,
                                      uvmiRow, uvmiCol, 1, entropy::DC_PRED,
                                      entropy::COMPONENT_CHROMA, entropy::DCT_DCT,
                                      qindex, 0, chromaMiCols, chromaMiRows);
            std::uint16_t cblk[1024];
            std::memcpy(cblk, cpred, sizeof(cpred));
            transforms::invTxfm2dAddHb32x32(cdq, cblk, 32, cblk, 32,
                                            transforms::TxType::DCT_DCT, bd);
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x)
                    crecon[(uvY + y) * cw + uvX + x] = cblk[y * 32 + x];
        }
        }
    };

    auto leaf16 = [&](int px, int py) {
        const int miRow = py / 4, miCol = px / 4;
        const bool hasTop = py > 0;
        const bool hasLeft = px > 0;
        const int aboveMode = hasTop ? modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
        const int leftMode = hasLeft ? modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
        if (lossless) {
            for (int rr = 0; rr < 4; ++rr)
                for (int cc = 0; cc < 4; ++cc) {
                    modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
                    modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
                }
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_16X16, entropy::DC_PRED,
                                     topCtx, leftCtx, 0);
            if (!monochrome)
                entropy::writeUvMode(writer, fc, 0, entropy::DC_PRED, entropy::UV_DC_PRED);
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                            static_cast<std::uint32_t>(entropy::DC_PRED))) {
                entropy::odEcWriteSymbol(writer, 0,
                                         fc->filter_intra_cdfs[entropy::BLOCK_16X16], 2);
            }
            for (int ty = 0; ty < 16; ty += 4)
                for (int tx = 0; tx < 16; tx += 4)
                    emitHbdLossless4x4TU(srcY, width, reconY, width, px + tx, py + ty,
                                          miRow + ty / 4, miCol + tx / 4,
                                          entropy::BLOCK_16X16, entropy::COMPONENT_LUMA, naY,
                                          lumaMiCols, lumaMiRows, writer, fc, scan4, bd);
            if (!monochrome) {
            const int uvX = chroma444 ? px : px / 2;
            const int uvY = (chroma444 || chroma422) ? py : py / 2;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
            const int uvW = chroma444 ? 16 : 8;
            const int uvH = (chroma444 || chroma422) ? 16 : 8;
            const entropy::BlockSize cbs =
                chroma444 ? entropy::BLOCK_16X16
                          : (chroma422 ? entropy::BLOCK_8X16 : entropy::BLOCK_8X8);
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ?
                    srcV
                    : srcU;
                std::uint16_t* crecon = comp ?
                    reconV
                    : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ?
                    naV
                    : naU;
                for (int ty = 0; ty < uvH; ty += 4)
                    for (int tx = 0; tx < uvW; tx += 4)
                        emitHbdLossless4x4TU(csrc, cw, crecon, cw, uvX + tx, uvY + ty,
                                              uvmiRow + ty / 4, uvmiCol + tx / 4,
                                              cbs, entropy::COMPONENT_CHROMA,
                                              cna, chromaMiCols, chromaMiRows, writer, fc,
                                              scan4, bd);
            }
            }
            return;
        }
        // ---- lossy luma: 16x16 intra mode search + P3-7b intra TXT on TX_16X16 ----
        // P3-8d: same 13-mode search as the P3-8c 8x8 leaf, at BLOCK_16X16.
        const int nTopRight = keyframeGridTopRightPx(px, py, 16, 0, 0, width, height);
        const int nBottomLeft = keyframeGridBottomLeftPx(px, py, 16, 0, 0, width, height);
        IntraModeChoiceHb<16> choice;
        if (qindex > 0 && txtTables) {
            chooseIntraLumaModeHb<16>(txtTables->me, txtLambda, qt, scan16, srcY, reconY,
                                      width, px, py, bd, hasTop, hasLeft, aboveMode, leftMode,
                                      nTopRight, nBottomLeft, filterIntraCost16,
                                      filterIntraOnCost16, fiModeCosts, &choice);
        } else {
            // q0 / no TXT tables: fixed DC predictor + DCT_DCT (the decoder's q0 rule).
            std::uint16_t labove[16] = {0}, lleft[16] = {0};
            if (hasTop)
                for (int i = 0; i < 16; ++i) labove[i] = reconY[(py - 1) * width + px + i];
            if (hasLeft)
                for (int i = 0; i < 16; ++i) lleft[i] = reconY[(py + i) * width + px - 1];
            const std::uint16_t lal =
                (hasTop && hasLeft) ? reconY[(py - 1) * width + px - 1] : 0;
            intra::NeighborContext fnctx;
            fnctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            fnctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            intra::buildIntraPredictorsHigh(choice.pred, 16, intra::DC_PRED, 0, 16, 16, lal,
                                            labove, hasTop ? 16 : 0, 0, lleft,
                                            hasLeft ? 16 : 0, 0, fnctx, -1, false, bd);
            std::int16_t lres[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    lres[y * 16 + x] = static_cast<std::int16_t>(
                        srcY[(py + y) * width + px + x] - choice.pred[y * 16 + x]);
            std::int32_t lcoeff[256] = {0};
            transforms::TxfmParamHb ltp{};
            ltp.txType = transforms::TxType::DCT_DCT;
            ltp.txSize = transforms::TxSize::TX_16X16;
            ltp.lossless = 0;
            ltp.bd = bd;
            ltp.isHbd = 1;
            ltp.eob = 0;
            transforms::highbdFwdTxfmHb(lres, lcoeff, 16, ltp);
            transforms::quantizeFpHb(lcoeff, qt, scan16, 256, 0, choice.qc, choice.dq,
                                     &choice.eob);
            choice.mode = static_cast<int>(intra::DC_PRED);
            choice.angle = 0;
            choice.txType = transforms::TxType::DCT_DCT;
        }
        for (int rr = 0; rr < 4; ++rr)
            for (int cc = 0; cc < 4; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
            }
        // P3-8v: reconstruct the leaf's luma before the chroma search; the
        // CFL candidate derives its AC component from this reconstruction
        // (the reference compute_cfl_ac_components recons the luma first).
        std::uint16_t lumaRec[256];
        std::memcpy(lumaRec, choice.pred, sizeof(lumaRec));
        if (choice.eob > 0)
            transforms::invTxfm2dAddHb(choice.dq, lumaRec, 16, transforms::TxSize::TX_16X16,
                                       choice.txType, bd);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                reconY[(py + y) * width + px + x] = lumaRec[y * 16 + x];
        // P3-8m: HBD 4:2:0 16x16-leaf independent chroma UV mode search. The
        // search runs before the symbols are written; it needs only the
        // reconstructed chroma edges and neighbour UV modes, not this leaf's
        // luma recon. P3-8n fix-forward: the get_intra_uv_fast_rate luma row
        // is the reference best_uv_mode row - the emitted luma mode for a
        // regular candidate, or fimode_to_intramode[fi] for a filter-intra
        // candidate (mode_decision.c:3323-3327, definitions.h:1304, same as
        // the 8-bit leaf8/leaf16 search). P3-8m passed the FI symbol DC_PRED
        // row.
        KeyframeChromaChoiceHb chroma;
        bool chromaChosen = false;
        // P3-8t: independent chroma UV mode search on the 16x16 HBD 4:4:4 lossy
        // leaf (16x16 chroma block at luma coordinates, TX_16X16). P3-8v added
        // the CFL candidate on the 4:2:0 leaf; P3-8w adds it on this 4:4:4
        // leaf too (mapped full-resolution luma AC, TX_16X16).
        KeyframeChromaChoiceHb chroma444Choice;
        bool chroma444Chosen = false;
        if (!monochrome && chroma444 && txtTables) {
            const int uvmiColT = px / 4, uvmiRowT = py / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma420Hb<16>(txtTables->me, txtLambda, qt, scan16, srcU, srcV,
                                          reconU, reconV, cw, ch, width, height, px, py,
                                          uvRow, bd, aboveUv, leftUv, &chroma444Choice, true,
                                          lumaRec, 16);
            chroma444Chosen = true;
        }
        // P3-8z: mapped independent chroma UV mode search on the 16x16 HBD
        // 4:2:2 lossy leaf (8x16 chroma block at half-width/full-height
        // coordinates, TX_8X16, mapped luma 16x16 availability).
        KeyframeChromaChoiceRectHb<8, 16> chroma422Choice;
        bool chroma422Chosen = false;
        if (!monochrome && chroma422 && txtTables) {
            const int uvmiColT = (px / 2) / 4, uvmiRowT = py / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma422Hb<8, 16, 16>(
                txtTables->me, txtLambda, qt, scan8x16, srcU, srcV, reconU, reconV, cw, ch,
                width, height, px, py, uvRow, bd, aboveUv, leftUv, &chroma422Choice, lumaRec, 16);
            chroma422Chosen = true;
        }
        if (!monochrome && !chroma444 && !chroma422 && txtTables) {
            const int uvmiColT = (px / 2) / 4, uvmiRowT = (py / 2) / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma420Hb<8>(txtTables->me, txtLambda, qt, scan8, srcU, srcV,
                                         reconU, reconV, cw, ch, width, height, px, py,
                                         uvRow, bd, aboveUv, leftUv, &chroma, false, lumaRec,
                                         16);
            chromaChosen = true;
        }
        {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_16X16,
                                     static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                     leftCtx, choice.angle);
            if (!monochrome) {
                const int cflAllowed = 1;
                const int chosenUv =
                    chromaChosen
                        ? chroma.uvMode
                        : (chroma444Chosen
                               ? chroma444Choice.uvMode
                               : (chroma422Chosen ? chroma422Choice.uvMode
                                                  : static_cast<int>(entropy::UV_DC_PRED)));
                const int chosenAngle =
                    chromaChosen
                        ? chroma.angle
                        : (chroma444Chosen
                               ? chroma444Choice.angle
                               : (chroma422Chosen ? chroma422Choice.angle : 0));
                entropy::writeUvMode(writer, fc, cflAllowed,
                                     static_cast<entropy::PredictionMode>(choice.mode),
                                     static_cast<entropy::UvPredictionMode>(chosenUv));
                if (chromaChosen || chroma444Chosen || chroma422Chosen) {
                    if (chosenUv == static_cast<int>(entropy::UV_CFL_PRED)) {
                        const int cflIdx =
                            chromaChosen
                                ? chroma.cflAlphaIdx
                                : (chroma444Chosen ? chroma444Choice.cflAlphaIdx
                                                   : chroma422Choice.cflAlphaIdx);
                        const int cflSigns =
                            chromaChosen
                                ? chroma.cflAlphaSigns
                                : (chroma444Chosen ? chroma444Choice.cflAlphaSigns
                                                   : chroma422Choice.cflAlphaSigns);
                        entropy::writeCflAlphas(writer, fc, cflIdx, cflSigns);
                    }
                    entropy::writeUvAngleDelta(
                        writer, fc, entropy::BLOCK_16X16,
                        static_cast<entropy::UvPredictionMode>(chosenUv), chosenAngle);
                }
            }
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                            static_cast<std::uint32_t>(choice.mode))) {
                entropy::writeFilterIntra(
                    writer, fc, entropy::BLOCK_16X16,
                    static_cast<entropy::FilterIntraMode>(choice.filterIntra));
            }
            const int intraDir =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? static_cast<int>(l16_rdo::fimodeToIntradir[choice.filterIntra])
                    : choice.mode;
            entropy::writeBlockCoeffs(
                writer, fc, naY, choice.qc, scan16, entropy::TX_16X16, entropy::BLOCK_16X16,
                choice.eob, miRow, miCol, 1,
                static_cast<entropy::PredictionMode>(intraDir), entropy::COMPONENT_LUMA,
                static_cast<entropy::TxType>(static_cast<int>(choice.txType)), qindex, 0,
                lumaMiCols, lumaMiRows);
        }
        if (!monochrome) {
        if (chroma444) {
            const int uvX = px, uvY = py;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
            if (chroma444Chosen) {
                // P3-8t: searched UV mode on a 16x16 HBD 4:4:4 leaf. TX_16X16,
                // the UV-derived tx type, the searched angle delta and the
                // reconstructed chroma prediction come from the choice; the
                // chroma mi mode arrays carry the mode for the neighbour
                // filt-type context of later leaves (4x4 chroma mi for a 16x16
                // block).
                for (int rr = 0; rr < 4; ++rr)
                    for (int cc = 0; cc < 4; ++cc) {
                        uvModeAbove[uvmiCol + cc] =
                            static_cast<std::uint8_t>(chroma444Choice.uvMode);
                        uvModeLeft[uvmiRow + rr] =
                            static_cast<std::uint8_t>(chroma444Choice.uvMode);
                    }
                const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                    intra::uv2y(static_cast<intra::UvPredictionMode>(chroma444Choice.uvMode)));
                for (int comp = 0; comp < 2; ++comp) {
                    std::uint16_t* crecon = comp ? reconV : reconU;
                    entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                    const std::int32_t* cqc = comp ? chroma444Choice.qcV : chroma444Choice.qcU;
                    const std::uint16_t* crec = comp ? chroma444Choice.predV : chroma444Choice.predU;
                    const std::uint16_t ceob = comp ? chroma444Choice.eobV : chroma444Choice.eobU;
                    entropy::writeBlockCoeffs(
                        writer, fc, cna, cqc, scan16, entropy::TX_16X16,
                        entropy::BLOCK_16X16, ceob, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(
                            static_cast<int>(chroma444Choice.txType)),
                        qindex, 0, chromaMiCols, chromaMiRows);
                    for (int y = 0; y < 16; ++y)
                        for (int x = 0; x < 16; ++x)
                            crecon[(uvY + y) * cw + uvX + x] = crec[y * 16 + x];
                }
                return;
            }
            // 10-bit 4:4:4 lossy chroma fallback when the search did not run
            // (no text tables): one TX_16X16 DCT_DCT TU per plane at luma
            // coordinates (AV1 chroma max tx for a 16x16 4:4:4 block is
            // TX_16X16).
            const bool cHasTop = uvY > 0;
            const bool cHasLeft = uvX > 0;
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ? srcV : srcU;
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                std::uint16_t cabove[16] = {0}, cleft[16] = {0}, cpred[256] = {0};
                if (cHasTop)
                    for (int i = 0; i < 16; ++i)
                        cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
                if (cHasLeft)
                    for (int i = 0; i < 16; ++i)
                        cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
                const std::uint16_t cAl =
                    (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
                intra::buildIntraPredictorsHigh(cpred, 16, intra::DC_PRED, 0, 16, 16, cAl,
                                                cabove, cHasTop ? 16 : 0, 0, cleft,
                                                cHasLeft ? 16 : 0, 0, nctx, -1, false, bd);
                std::int16_t cres[256] = {0};
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x)
                        cres[y * 16 + x] = static_cast<std::int16_t>(
                            csrc[(uvY + y) * cw + uvX + x] - cpred[y * 16 + x]);
                transforms::TxfmParamHb ctp{};
                ctp.txType = transforms::TxType::DCT_DCT;
                ctp.txSize = transforms::TxSize::TX_16X16;
                ctp.lossless = 0;
                ctp.bd = bd;
                ctp.isHbd = 1;
                ctp.eob = 0;
                std::int32_t ccoeff[256] = {0}, cqc[256] = {0}, cdq[256] = {0};
                transforms::highbdFwdTxfmHb(cres, ccoeff, 16, ctp);
                std::uint16_t ceob = 0;
                transforms::quantizeFpHb(ccoeff, qt, scan16, 256, 0, cqc, cdq, &ceob);
                entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan16, entropy::TX_16X16,
                                          entropy::BLOCK_16X16, ceob, uvmiRow, uvmiCol, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                          chromaMiRows);
                std::uint16_t cblk[256];
                std::memcpy(cblk, cpred, sizeof(cpred));
                transforms::invTxfm2dAddHb(cdq, cblk, 16, transforms::TxSize::TX_16X16,
                                            transforms::TxType::DCT_DCT, bd);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                crecon[(uvY + y) * cw + uvX + x] = cblk[y * 16 + x];
    }
    return;
}
if (chroma422) {
    // 10-bit 4:2:2 lossy chroma at a 16x16 leaf: an 8x16 chroma block at
    // half-width/full-height coordinates, one TX_8X16 DCT_DCT TU per plane.
    const int uvX = px / 2, uvY = py;
    const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
    const bool cHasTop = uvY > 0;
    const bool cHasLeft = uvX > 0;
    if (chroma422Chosen) {
        // P3-8z: searched UV mode on a 16x16 HBD 4:2:2 leaf. TX_8X16, the
        // UV-derived tx type, the searched angle delta and the reconstructed
        // chroma prediction come from the choice; the chroma mi mode arrays
        // carry the mode for the neighbour filt-type context of later leaves
        // (2x4 chroma mi for an 8x16 block).
        for (int rr = 0; rr < 4; ++rr)
            for (int cc = 0; cc < 2; ++cc) {
                uvModeAbove[uvmiCol + cc] =
                    static_cast<std::uint8_t>(chroma422Choice.uvMode);
                uvModeLeft[uvmiRow + rr] =
                    static_cast<std::uint8_t>(chroma422Choice.uvMode);
            }
        const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
            intra::uv2y(static_cast<intra::UvPredictionMode>(chroma422Choice.uvMode)));
        for (int comp = 0; comp < 2; ++comp) {
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
            const std::int32_t* cqc = comp ? chroma422Choice.qcV : chroma422Choice.qcU;
            const std::uint16_t* crec = comp ? chroma422Choice.predV : chroma422Choice.predU;
            const std::uint16_t ceob = comp ? chroma422Choice.eobV : chroma422Choice.eobU;
            entropy::writeBlockCoeffs(
                writer, fc, cna, cqc, scan8x16, entropy::TX_8X16, entropy::BLOCK_8X16,
                ceob, uvmiRow, uvmiCol, 1, uvDir, entropy::COMPONENT_CHROMA,
                static_cast<entropy::TxType>(static_cast<int>(chroma422Choice.txType)),
                qindex, 0, chromaMiCols, chromaMiRows);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 8; ++x)
                    crecon[(uvY + y) * cw + uvX + x] = crec[y * 8 + x];
        }
        return;
    }
    const int nTop = cHasTop ? ((cw - uvX) < 8 ? (cw - uvX) : 8) : 0;
    const int nLeft = cHasLeft ? ((ch - uvY) < 16 ? (ch - uvY) : 16) : 0;
    const int uvw = (cw - uvX) < 8 ? (cw - uvX) : 8;
    const int uvh = (ch - uvY) < 16 ? (ch - uvY) : 16;
    for (int comp = 0; comp < 2; ++comp) {
        const std::uint16_t* csrc = comp ? srcV : srcU;
        std::uint16_t* crecon = comp ? reconV : reconU;
        entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
        std::uint16_t cabove[8] = {0}, cleft[16] = {0}, cpred[128] = {0};
        if (cHasTop)
            for (int i = 0; i < nTop; ++i) cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
        if (cHasLeft)
            for (int i = 0; i < nLeft; ++i) cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
        const std::uint16_t cAl =
            (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
        intra::buildIntraPredictorsHigh(cpred, 8, intra::DC_PRED, 0, 8, 16, cAl, cabove,
                                        nTop, 0, cleft, nLeft, 0, nctx, -1, false, bd);
        std::int16_t cres[128] = {0};
        for (int y = 0; y < uvh; ++y)
            for (int x = 0; x < uvw; ++x)
                cres[y * 8 + x] = static_cast<std::int16_t>(
                    csrc[(uvY + y) * cw + uvX + x] - cpred[y * 8 + x]);
        transforms::TxfmParamHb ctp{};
        ctp.txType = transforms::TxType::DCT_DCT;
        ctp.txSize = transforms::TxSize::TX_8X16;
        ctp.lossless = 0;
        ctp.bd = bd;
        ctp.isHbd = 1;
        ctp.eob = 0;
        std::int32_t ccoeff[128] = {0}, cqc[128] = {0}, cdq[128] = {0};
        transforms::highbdFwdTxfmHb(cres, ccoeff, 8, ctp);
        std::uint16_t ceob = 0;
        transforms::quantizeFpHb(ccoeff, qt, scan8x16, 128, 0, cqc, cdq, &ceob);
        entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan8x16, entropy::TX_8X16,
                                  entropy::BLOCK_8X16, ceob, uvmiRow, uvmiCol, 1,
                                  entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                  entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                  chromaMiRows);
        std::uint16_t cblk[128];
        std::memcpy(cblk, cpred, sizeof(cpred));
        transforms::invTxfm2dAddHb8x16(cdq, cblk, 8, cblk, 8,
                                       transforms::TxType::DCT_DCT, bd);
        for (int y = 0; y < uvh; ++y)
            for (int x = 0; x < uvw; ++x)
                crecon[(uvY + y) * cw + uvX + x] = cblk[y * 8 + x];
    }
    return;
}
const int uvX = px / 2, uvY = py / 2;
        const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
        if (chromaChosen) {
            // P3-8m: 4:2:0 lossy chroma uses the searched UV mode (8x8 TX_8X8)
            // and its UV-derived tx type; the chroma mi mode arrays carry the
            // mode for the neighbour filt-type context of later leaves.
            for (int rr = 0; rr < 2; ++rr)
                for (int cc = 0; cc < 2; ++cc) {
                    uvModeAbove[uvmiCol + cc] = static_cast<std::uint8_t>(chroma.uvMode);
                    uvModeLeft[uvmiRow + rr] = static_cast<std::uint8_t>(chroma.uvMode);
                }
            for (int comp = 0; comp < 2; ++comp) {
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
                const std::uint16_t* crec = comp ? chroma.predV : chroma.predU;
                const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
                entropy::writeBlockCoeffs(
                    writer, fc, cna, cqc, scan8, entropy::TX_8X8, entropy::BLOCK_8X8, ceob,
                    uvmiRow, uvmiCol, 1,
                    static_cast<entropy::PredictionMode>(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode))),
                    entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma.txType)), qindex, 0,
                    chromaMiCols, chromaMiRows);
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        crecon[(uvY + y) * cw + uvX + x] = crec[y * 8 + x];
            }
            return;
        }
        for (int rr = 0; rr < 2; ++rr)
            for (int cc = 0; cc < 2; ++cc) {
                uvModeAbove[uvmiCol + cc] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
                uvModeLeft[uvmiRow + rr] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
            }
        const bool cHasTop = uvY > 0;
        const bool cHasLeft = uvX > 0;
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ? srcV : srcU;
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
            std::uint16_t cabove[8] = {0}, cleft[8] = {0}, cpred[64] = {0};
            if (cHasTop)
                for (int i = 0; i < 8; ++i) cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
            if (cHasLeft)
                for (int i = 0; i < 8; ++i) cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
            const std::uint16_t cAl =
                (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
            intra::buildIntraPredictorsHigh(cpred, 8, intra::DC_PRED, 0, 8, 8, cAl,
                                            cabove, cHasTop ? 8 : 0, 0, cleft,
                                            cHasLeft ? 8 : 0, 0, nctx, -1, false, bd);
            std::int16_t cres[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    cres[y * 8 + x] = static_cast<std::int16_t>(
                        csrc[(uvY + y) * cw + uvX + x] - cpred[y * 8 + x]);
            transforms::TxfmParamHb ctp{};
            ctp.txType = transforms::TxType::DCT_DCT;
            ctp.txSize = transforms::TxSize::TX_8X8;
            ctp.lossless = 0;
            ctp.bd = bd;
            ctp.isHbd = 1;
            ctp.eob = 0;
            std::int32_t ccoeff[64] = {0}, cqc[64] = {0}, cdq[64] = {0};
            transforms::highbdFwdTxfmHb(cres, ccoeff, 8, ctp);
            std::uint16_t ceob = 0;
            transforms::quantizeFpHb(ccoeff, qt, scan8, 64, 0, cqc, cdq, &ceob);
            entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan8, entropy::TX_8X8,
                                      entropy::BLOCK_8X8, ceob, uvmiRow, uvmiCol, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                      chromaMiRows);
            std::uint16_t cblk[64];
            std::memcpy(cblk, cpred, sizeof(cpred));
            transforms::invTxfm2dAddHb(cdq, cblk, 8, transforms::TxSize::TX_8X8,
                                        transforms::TxType::DCT_DCT, bd);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    crecon[(uvY + y) * cw + uvX + x] = cblk[y * 8 + x];
        }
        }
    };

    // Checkpoint 1: 8x8 lossless leaf for partial-edge lossless geometries.
    // Lossless CFL is allowed only for a 4x4 chroma block, i.e. the 4:2:0
    // 8x8 luma leaf.
    auto leaf8 = [&](int px, int py) {
        const int miRow = py / 4, miCol = px / 4;
        const bool hasTop = py > 0;
        const bool hasLeft = px > 0;
        const int aboveMode = hasTop ? modeAbove[miCol] : static_cast<int>(intra::DC_PRED);
        const int leftMode = hasLeft ? modeLeft[miRow] : static_cast<int>(intra::DC_PRED);
        if (lossless) {
            for (int rr = 0; rr < 2; ++rr)
                for (int cc = 0; cc < 2; ++cc) {
                    modeAbove[miCol + cc] = static_cast<std::uint8_t>(intra::DC_PRED);
                    modeLeft[miRow + rr] = static_cast<std::uint8_t>(intra::DC_PRED);
                }
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_8X8, entropy::DC_PRED,
                                     topCtx, leftCtx, 0);
            if (!monochrome) {
                const int cflAllowed = (!chroma444 && !chroma422) ? 1 : 0;
                entropy::writeUvMode(writer, fc, cflAllowed, entropy::DC_PRED,
                                     entropy::UV_DC_PRED);
            }
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                            static_cast<std::uint32_t>(entropy::DC_PRED))) {
                entropy::odEcWriteSymbol(writer, 0, fc->filter_intra_cdfs[entropy::BLOCK_8X8], 2);
            }
            for (int ty = 0; ty < 8; ty += 4)
                for (int tx = 0; tx < 8; tx += 4)
                    emitHbdLossless4x4TU(srcY, width, reconY, width, px + tx, py + ty,
                                         miRow + ty / 4, miCol + tx / 4,
                                         entropy::BLOCK_8X8, entropy::COMPONENT_LUMA, naY,
                                         lumaMiCols, lumaMiRows, writer, fc, scan4, bd);
            if (!monochrome) {
                const int uvX = chroma444 ? px : px / 2;
                const int uvY = (chroma444 || chroma422) ? py : py / 2;
                const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
                const int uvW = chroma444 ? 8 : 4;
                const int uvH = (chroma444 || chroma422) ? 8 : 4;
                const entropy::BlockSize cbs = chroma444 ? entropy::BLOCK_8X8
                                                         : (chroma422 ? entropy::BLOCK_4X8
                                                                      : entropy::BLOCK_4X4);
                for (int comp = 0; comp < 2; ++comp) {
                    const std::uint16_t* csrc = comp ? srcV : srcU;
                    std::uint16_t* crecon = comp ? reconV : reconU;
                    entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                    for (int ty = 0; ty < uvH; ty += 4)
                        for (int tx = 0; tx < uvW; tx += 4)
                            emitHbdLossless4x4TU(csrc, cw, crecon, cw, uvX + tx, uvY + ty,
                                                 uvmiRow + ty / 4, uvmiCol + tx / 4, cbs,
                                                 entropy::COMPONENT_CHROMA, cna, chromaMiCols,
                                                 chromaMiRows, writer, fc, scan4, bd);
                }
            }
            return;
        }
        // ---- lossy luma: 8x8 intra mode search + P3-7b intra TXT on TX_8X8 ----
        const int nTopRight = keyframeGridTopRightPx(px, py, 8, 0, 0, width, height);
        const int nBottomLeft = keyframeGridBottomLeftPx(px, py, 8, 0, 0, width, height);
        IntraModeChoiceHb<8> choice;
        if (qindex > 0 && txtTables) {
            chooseIntraLumaModeHb<8>(txtTables->me, txtLambda, qt, scan8, srcY, reconY,
                                     width, px, py, bd, hasTop, hasLeft, aboveMode, leftMode,
                                     nTopRight, nBottomLeft, filterIntraCost8,
                                     filterIntraOnCost8, fiModeCosts, &choice);
        } else {
            // q0 / no TXT tables: fixed DC predictor + DCT_DCT (the decoder's q0 rule).
            std::uint16_t labove[16] = {0}, lleft[16] = {0};
            if (hasTop)
                for (int i = 0; i < 8; ++i) labove[i] = reconY[(py - 1) * width + px + i];
            if (hasLeft)
                for (int i = 0; i < 8; ++i) lleft[i] = reconY[(py + i) * width + px - 1];
            const std::uint16_t lal =
                (hasTop && hasLeft) ? reconY[(py - 1) * width + px - 1] : 0;
            intra::NeighborContext fnctx;
            fnctx.aboveMode = static_cast<intra::PredictionMode>(aboveMode);
            fnctx.leftMode = static_cast<intra::PredictionMode>(leftMode);
            intra::buildIntraPredictorsHigh(choice.pred, 8, intra::DC_PRED, 0, 8, 8, lal,
                                            labove, hasTop ? 8 : 0, 0, lleft,
                                            hasLeft ? 8 : 0, 0, fnctx, -1, false, bd);
            std::int16_t lres[64] = {0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    lres[y * 8 + x] = static_cast<std::int16_t>(
                        srcY[(py + y) * width + px + x] - choice.pred[y * 8 + x]);
            std::int32_t lcoeff[64] = {0};
            transforms::TxfmParamHb ltp{};
            ltp.txType = transforms::TxType::DCT_DCT;
            ltp.txSize = transforms::TxSize::TX_8X8;
            ltp.lossless = 0;
            ltp.bd = bd;
            ltp.isHbd = 1;
            ltp.eob = 0;
            transforms::highbdFwdTxfmHb(lres, lcoeff, 8, ltp);
            transforms::quantizeFpHb(lcoeff, qt, scan8, 64, 0, choice.qc, choice.dq,
                                     &choice.eob);
            choice.mode = static_cast<int>(intra::DC_PRED);
            choice.angle = 0;
            choice.txType = transforms::TxType::DCT_DCT;
        }
        for (int rr = 0; rr < 2; ++rr)
            for (int cc = 0; cc < 2; ++cc) {
                modeAbove[miCol + cc] = static_cast<std::uint8_t>(choice.mode);
                modeLeft[miRow + rr] = static_cast<std::uint8_t>(choice.mode);
            }
        // P3-8v: reconstruct the leaf's luma before the chroma search; the
        // CFL candidate derives its AC component from this reconstruction.
        std::uint16_t lumaRec[64];
        std::memcpy(lumaRec, choice.pred, sizeof(lumaRec));
        if (choice.eob > 0)
            transforms::invTxfm2dAddHb(choice.dq, lumaRec, 8, transforms::TxSize::TX_8X8,
                                       choice.txType, bd);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                reconY[(py + y) * width + px + x] = lumaRec[y * 8 + x];
        // P3-8n: HBD 4:2:0 8x8-leaf independent chroma UV mode search. The
        // search runs before the symbols are written; it needs only the
        // reconstructed chroma edges and neighbour UV modes, not this leaf's
        // luma recon. P3-8v adds the CFL candidate on this 4:2:0 leaf.
        KeyframeChromaChoiceHb4 chroma;
        bool chromaChosen = false;
        // P3-8r: independent chroma UV mode search on the 8x8 HBD 4:4:4 lossy
        // leaf (8x8 chroma block at luma coordinates, TX_8X8). P3-8v added the
        // CFL candidate on the 4:2:0 leaf; P3-8w adds it on this 4:4:4 leaf
        // too (mapped full-resolution luma AC, TX_8X8).
        KeyframeChromaChoiceHb chroma444Choice;
        bool chroma444Chosen = false;
        if (!monochrome && chroma444 && txtTables) {
            const int uvmiColT = px / 4, uvmiRowT = py / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma420Hb<8>(txtTables->me, txtLambda, qt, scan8, srcU, srcV,
                                         reconU, reconV, cw, ch, width, height, px, py,
                                         uvRow, bd, aboveUv, leftUv, &chroma444Choice, true,
                                         lumaRec, 8);
            chroma444Chosen = true;
        }
        // P3-8z: mapped independent chroma UV mode search on the 8x8 HBD 4:2:2
        // lossy leaf (4x8 chroma block at half-width/full-height coordinates,
        // TX_4X8, mapped luma 8x8 availability).
        KeyframeChromaChoiceRectHb<4, 8> chroma422Choice;
        bool chroma422Chosen = false;
        if (!monochrome && chroma422 && txtTables) {
            const int uvmiColT = (px / 2) / 4, uvmiRowT = py / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma422Hb<4, 8, 8>(
                txtTables->me, txtLambda, qt, scan4x8, srcU, srcV, reconU, reconV, cw, ch,
                width, height, px, py, uvRow, bd, aboveUv, leftUv, &chroma422Choice, lumaRec, 8);
            chroma422Chosen = true;
        }
        if (!monochrome && !chroma444 && !chroma422 && txtTables) {
            const int uvmiColT = (px / 2) / 4, uvmiRowT = (py / 2) / 4;
            const int aboveUv = hasTop ? uvModeAbove[uvmiColT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int leftUv = hasLeft ? uvModeLeft[uvmiRowT]
                                       : static_cast<int>(intra::UV_DC_PRED);
            const int uvRow =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? l16_rdo::fimodeToIntraMode[choice.filterIntra]
                    : choice.mode;
            chooseKeyframeChroma420Hb4(txtTables->me, txtLambda, qt, scan4, srcU, srcV,
                                       reconU, reconV, cw, ch, width, height, px, py,
                                       uvRow, bd, aboveUv, leftUv, &chroma, lumaRec, 8, 8);
            chromaChosen = true;
        }
        {
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(hasLeft ? 1 : 0, leftMode, hasTop ? 1 : 0, aboveMode,
                                   &topCtx, &leftCtx);
            entropy::writeKfLumaMode(writer, fc, entropy::BLOCK_8X8,
                                     static_cast<entropy::PredictionMode>(choice.mode), topCtx,
                                     leftCtx, choice.angle);
            if (!monochrome) {
                const int cflAllowed = 1;
                const int chosenUv =
                    chromaChosen
                        ? chroma.uvMode
                        : (chroma444Chosen
                               ? chroma444Choice.uvMode
                               : (chroma422Chosen ? chroma422Choice.uvMode
                                                  : static_cast<int>(entropy::UV_DC_PRED)));
                const int chosenAngle =
                    chromaChosen
                        ? chroma.angle
                        : (chroma444Chosen
                               ? chroma444Choice.angle
                               : (chroma422Chosen ? chroma422Choice.angle : 0));
                entropy::writeUvMode(writer, fc, cflAllowed,
                                     static_cast<entropy::PredictionMode>(choice.mode),
                                     static_cast<entropy::UvPredictionMode>(chosenUv));
                if (chromaChosen || chroma444Chosen || chroma422Chosen) {
                    if (chosenUv == static_cast<int>(entropy::UV_CFL_PRED)) {
                        const int cflIdx =
                            chromaChosen
                                ? chroma.cflAlphaIdx
                                : (chroma444Chosen ? chroma444Choice.cflAlphaIdx
                                                   : chroma422Choice.cflAlphaIdx);
                        const int cflSigns =
                            chromaChosen
                                ? chroma.cflAlphaSigns
                                : (chroma444Chosen ? chroma444Choice.cflAlphaSigns
                                                   : chroma422Choice.cflAlphaSigns);
                        entropy::writeCflAlphas(writer, fc, cflIdx, cflSigns);
                    }
                    entropy::writeUvAngleDelta(
                        writer, fc, entropy::BLOCK_8X8,
                        static_cast<entropy::UvPredictionMode>(chosenUv), chosenAngle);
                }
            }
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_8X8, 0,
                                            static_cast<std::uint32_t>(choice.mode))) {
                entropy::writeFilterIntra(
                    writer, fc, entropy::BLOCK_8X8,
                    static_cast<entropy::FilterIntraMode>(choice.filterIntra));
            }
            const int intraDir =
                (choice.filterIntra != static_cast<int>(entropy::FILTER_INTRA_MODES))
                    ? static_cast<int>(l16_rdo::fimodeToIntradir[choice.filterIntra])
                    : choice.mode;
            entropy::writeBlockCoeffs(
                writer, fc, naY, choice.qc, scan8, entropy::TX_8X8, entropy::BLOCK_8X8,
                choice.eob, miRow, miCol, 1, static_cast<entropy::PredictionMode>(intraDir),
                entropy::COMPONENT_LUMA,
                static_cast<entropy::TxType>(static_cast<int>(choice.txType)), qindex, 0,
                lumaMiCols, lumaMiRows);
        }
        if (monochrome) return;
        if (chroma444) {
            // P3-8r: searched UV mode on an 8x8 HBD 4:4:4 leaf. TX_8X8, the
            // UV-derived tx type, the searched angle delta and the
            // reconstructed chroma prediction come from the choice; the chroma
            // mi mode arrays carry the mode for the neighbour filt-type context
            // of later leaves.
            const int uvX = px, uvY = py;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
            if (chroma444Chosen) {
                uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma444Choice.uvMode);
                uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma444Choice.uvMode);
                const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                    intra::uv2y(static_cast<intra::UvPredictionMode>(
                        chroma444Choice.uvMode)));
                for (int comp = 0; comp < 2; ++comp) {
                    std::uint16_t* crecon = comp ? reconV : reconU;
                    entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                    const std::int32_t* cqc =
                        comp ? chroma444Choice.qcV : chroma444Choice.qcU;
                    const std::uint16_t* crec =
                        comp ? chroma444Choice.predV : chroma444Choice.predU;
                    const std::uint16_t ceob =
                        comp ? chroma444Choice.eobV : chroma444Choice.eobU;
                    entropy::writeBlockCoeffs(
                        writer, fc, cna, cqc, scan8, entropy::TX_8X8,
                        entropy::BLOCK_8X8, ceob, uvmiRow, uvmiCol, 1, uvDir,
                        entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(
                            static_cast<int>(chroma444Choice.txType)),
                        qindex, 0, chromaMiCols, chromaMiRows);
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 8; ++x)
                            crecon[(uvY + y) * cw + uvX + x] = crec[y * 8 + x];
                }
                return;
            }
            // 4:4:4 lossy chroma fallback when the search did not run (no
            // text tables): 8x8 DC_PRED block, one TX_8X8 DCT_DCT TU per plane.
            const bool cHasTop = uvY > 0;
            const bool cHasLeft = uvX > 0;
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ? srcV : srcU;
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                std::uint16_t cabove[8] = {0}, cleft[8] = {0}, cpred[64] = {0};
                if (cHasTop)
                    for (int i = 0; i < 8; ++i)
                        cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
                if (cHasLeft)
                    for (int i = 0; i < 8; ++i)
                        cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
                const std::uint16_t cAl =
                    (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
                intra::buildIntraPredictorsHigh(cpred, 8, intra::DC_PRED, 0, 8, 8, cAl,
                                                cabove, cHasTop ? 8 : 0, 0, cleft,
                                                cHasLeft ? 8 : 0, 0, nctx, -1, false, bd);
                std::int16_t cres[64] = {0};
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        cres[y * 8 + x] = static_cast<std::int16_t>(
                            csrc[(uvY + y) * cw + uvX + x] - cpred[y * 8 + x]);
                transforms::TxfmParamHb ctp{};
                ctp.txType = transforms::TxType::DCT_DCT;
                ctp.txSize = transforms::TxSize::TX_8X8;
                ctp.lossless = 0;
                ctp.bd = bd;
                ctp.isHbd = 1;
                ctp.eob = 0;
                std::int32_t ccoeff[64] = {0}, cqc[64] = {0}, cdq[64] = {0};
                transforms::highbdFwdTxfmHb(cres, ccoeff, 8, ctp);
                std::uint16_t ceob = 0;
                transforms::quantizeFpHb(ccoeff, qt, scan8, 64, 0, cqc, cdq, &ceob);
                entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan8, entropy::TX_8X8,
                                          entropy::BLOCK_8X8, ceob, uvmiRow, uvmiCol, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                          chromaMiRows);
                std::uint16_t cblk[64];
                std::memcpy(cblk, cpred, sizeof(cpred));
                transforms::invTxfm2dAddHb(cdq, cblk, 8, transforms::TxSize::TX_8X8,
                                            transforms::TxType::DCT_DCT, bd);
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        crecon[(uvY + y) * cw + uvX + x] = cblk[y * 8 + x];
            }
            return;
        }
        if (chroma422) {
            // 4:2:2 lossy chroma: 4x8 DC_PRED block, one TX_4X8 DCT_DCT TU per plane.
            const int uvX = px / 2, uvY = py;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
            const bool cHasTop = uvY > 0;
            const bool cHasLeft = uvX > 0;
            if (chroma422Chosen) {
                // P3-8z: searched UV mode on an 8x8 HBD 4:2:2 leaf. TX_4X8, the
                // UV-derived tx type, the searched angle delta and the
                // reconstructed chroma prediction come from the choice; the
                // chroma mi mode arrays carry the mode for the neighbour
                // filt-type context of later leaves (1x2 chroma mi).
                uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
                uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
                uvModeLeft[uvmiRow + 1] = static_cast<std::uint8_t>(chroma422Choice.uvMode);
                const entropy::PredictionMode uvDir = static_cast<entropy::PredictionMode>(
                    intra::uv2y(static_cast<intra::UvPredictionMode>(chroma422Choice.uvMode)));
                for (int comp = 0; comp < 2; ++comp) {
                    std::uint16_t* crecon = comp ? reconV : reconU;
                    entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                    const std::int32_t* cqc =
                        comp ? chroma422Choice.qcV : chroma422Choice.qcU;
                    const std::uint16_t* crec =
                        comp ? chroma422Choice.predV : chroma422Choice.predU;
                    const std::uint16_t ceob =
                        comp ? chroma422Choice.eobV : chroma422Choice.eobU;
                    entropy::writeBlockCoeffs(
                        writer, fc, cna, cqc, scan4x8, entropy::TX_4X8, entropy::BLOCK_4X8,
                        ceob, uvmiRow, uvmiCol, 1, uvDir, entropy::COMPONENT_CHROMA,
                        static_cast<entropy::TxType>(
                            static_cast<int>(chroma422Choice.txType)),
                        qindex, 0, chromaMiCols, chromaMiRows);
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 4; ++x)
                            crecon[(uvY + y) * cw + uvX + x] = crec[y * 4 + x];
                }
                return;
            }
            const int nTop = cHasTop ? ((cw - uvX) < 4 ? (cw - uvX) : 4) : 0;
            const int nLeft = cHasLeft ? ((ch - uvY) < 8 ? (ch - uvY) : 8) : 0;
            const int uvw = (cw - uvX) < 4 ? (cw - uvX) : 4;
            const int uvh = (ch - uvY) < 8 ? (ch - uvY) : 8;
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ? srcV : srcU;
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                std::uint16_t cabove[4] = {0}, cleft[8] = {0}, cpred[32] = {0};
                if (cHasTop)
                    for (int i = 0; i < nTop; ++i)
                        cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
                if (cHasLeft)
                    for (int i = 0; i < nLeft; ++i)
                        cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
                const std::uint16_t cAl =
                    (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
                intra::buildIntraPredictorsHigh(cpred, 4, intra::DC_PRED, 0, 4, 8, cAl,
                                                cabove, nTop, 0, cleft, nLeft, 0, nctx,
                                                -1, false, bd);
                std::int16_t cres[32] = {0};
                for (int y = 0; y < uvh; ++y)
                    for (int x = 0; x < uvw; ++x)
                        cres[y * 4 + x] = static_cast<std::int16_t>(
                            csrc[(uvY + y) * cw + uvX + x] - cpred[y * 4 + x]);
                transforms::TxfmParamHb ctp{};
                ctp.txType = transforms::TxType::DCT_DCT;
                ctp.txSize = transforms::TxSize::TX_4X8;
                ctp.lossless = 0;
                ctp.bd = bd;
                ctp.isHbd = 1;
                ctp.eob = 0;
                std::int32_t ccoeff[32] = {0}, cqc[32] = {0}, cdq[32] = {0};
                transforms::highbdFwdTxfmHb(cres, ccoeff, 4, ctp);
                std::uint16_t ceob = 0;
                transforms::quantizeFpHb(ccoeff, qt, scan4x8, 32, 0, cqc, cdq, &ceob);
                entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan4x8, entropy::TX_4X8,
                                          entropy::BLOCK_4X8, ceob, uvmiRow, uvmiCol, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                          chromaMiRows);
                std::uint16_t cblk[32];
                std::memcpy(cblk, cpred, sizeof(cpred));
                transforms::invTxfm2dAddHb(cdq, cblk, 4, transforms::TxSize::TX_4X8,
                                            transforms::TxType::DCT_DCT, bd);
                for (int y = 0; y < uvh; ++y)
                    for (int x = 0; x < uvw; ++x)
                        crecon[(uvY + y) * cw + uvX + x] = cblk[y * 4 + x];
            }
            return;
        }
        // 4:2:0 lossy chroma: 4x4 block, one TX_4X4 TU per plane.
        // The pinned highbd forward dispatcher no-ops TX_4X4; the reference's
        // default estimate path routes 4x4 through svt_av1_fwd_txfm2d_4x4, which
        // the N2 core models with the live bit depth.
        const int uvX = px / 2, uvY = py / 2;
        const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;
        if (chromaChosen) {
            // P3-8n: 4:2:0 lossy chroma uses the searched UV mode (4x4
            // TX_4X4) and its UV-derived tx type; the chroma mi mode arrays
            // carry the mode for the neighbour filt-type context of later
            // leaves.
            uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(chroma.uvMode);
            uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(chroma.uvMode);
            for (int comp = 0; comp < 2; ++comp) {
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
                const std::int32_t* cqc = comp ? chroma.qcV : chroma.qcU;
                const std::uint16_t* crec = comp ? chroma.predV : chroma.predU;
                const std::uint16_t ceob = comp ? chroma.eobV : chroma.eobU;
                entropy::writeBlockCoeffs(
                    writer, fc, cna, cqc, scan4, entropy::TX_4X4, entropy::BLOCK_4X4, ceob,
                    uvmiRow, uvmiCol, 1,
                    static_cast<entropy::PredictionMode>(
                        intra::uv2y(static_cast<intra::UvPredictionMode>(chroma.uvMode))),
                    entropy::COMPONENT_CHROMA,
                    static_cast<entropy::TxType>(static_cast<int>(chroma.txType)), qindex, 0,
                    chromaMiCols, chromaMiRows);
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        crecon[(uvY + y) * cw + uvX + x] = crec[y * 4 + x];
            }
            return;
        }
        uvModeAbove[uvmiCol] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
        uvModeLeft[uvmiRow] = static_cast<std::uint8_t>(intra::UV_DC_PRED);
        const bool cHasTop = uvY > 0;
        const bool cHasLeft = uvX > 0;
        const int nTop = cHasTop ? ((cw - uvX) < 4 ? (cw - uvX) : 4) : 0;
        const int nLeft = cHasLeft ? ((ch - uvY) < 4 ? (ch - uvY) : 4) : 0;
        const int uvw = (cw - uvX) < 4 ? (cw - uvX) : 4;
        const int uvh = (ch - uvY) < 4 ? (ch - uvY) : 4;
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ? srcV : srcU;
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNaWide* cna = comp ? naV : naU;
            std::uint16_t cabove[4] = {0}, cleft[4] = {0}, cpred[16] = {0};
            if (cHasTop)
                for (int i = 0; i < nTop; ++i) cabove[i] = crecon[(uvY - 1) * cw + uvX + i];
            if (cHasLeft)
                for (int i = 0; i < nLeft; ++i) cleft[i] = crecon[(uvY + i) * cw + uvX - 1];
            const std::uint16_t cAl =
                (cHasTop && cHasLeft) ? crecon[(uvY - 1) * cw + uvX - 1] : 0;
            intra::buildIntraPredictorsHigh(cpred, 4, intra::DC_PRED, 0, 4, 4, cAl,
                                            cabove, nTop, 0, cleft, nLeft, 0, nctx, -1,
                                            false, bd);
            std::int16_t cres[16] = {0};
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x)
                    cres[y * 4 + x] = static_cast<std::int16_t>(
                        csrc[(uvY + y) * cw + uvX + x] - cpred[y * 4 + x]);
            std::int32_t ccoeff[16] = {0}, cqc[16] = {0}, cdq[16] = {0};
            std::uint16_t ceob = 0;
            transforms::fwdTxfm2d4x4N2(cres, ccoeff, 4, transforms::TxType::DCT_DCT, bd);
            transforms::quantizeFpHb(ccoeff, qt, scan4, 16, 0, cqc, cdq, &ceob);
            entropy::writeBlockCoeffs(writer, fc, cna, cqc, scan4, entropy::TX_4X4,
                                      entropy::BLOCK_4X4, ceob, uvmiRow, uvmiCol, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, qindex, 0, chromaMiCols,
                                      chromaMiRows);
            std::uint16_t cblk[16];
            std::memcpy(cblk, cpred, sizeof(cpred));
            transforms::invTxfm2dAddHb(cdq, cblk, 4, transforms::TxSize::TX_4X4,
                                        transforms::TxType::DCT_DCT, bd);
            for (int y = 0; y < uvh; ++y)
                for (int x = 0; x < uvw; ++x)
                    crecon[(uvY + y) * cw + uvX + x] = cblk[y * 4 + x];
        }
    };

    auto node = [&](auto&& self, int px, int py, int size) -> void {
        if (px >= width || py >= height) return;
        const int half = size / 2;
        const bool hasRows = (py + half) < height;
        const bool hasCols = (px + half) < width;
        const entropy::BlockSize bs = (size == 64)   ? entropy::BLOCK_64X64
                                      : (size == 32) ? entropy::BLOCK_32X32
                                      : (size == 16) ? entropy::BLOCK_16X16
                                                     : entropy::BLOCK_8X8;
        const bool leafHere = (size == 64 && hasRows && hasCols) ||
                              (size == 16 && hasRows && hasCols) || size == 8;
        const entropy::PartitionType part =
            leafHere ? entropy::PARTITION_NONE : entropy::PARTITION_SPLIT;
        if (size == 64 && rst != nullptr) {
            const int rstMiRow = py / 4 + rst->miRow;
            const int rstMiCol = px / 4 + rst->miCol;
            emitKeyframeRestorationSb(rst, fc, rstMiRow, rstMiCol,
                                       static_cast<int>(bs), static_cast<int>(bs), writer);
        }
        entropy::writePartition(writer, fc, bs, hasRows ? 1 : 0, hasCols ? 1 : 0,
                                pAbove[px / 4], pLeft[py / 4], part);
        if (leafHere) {
            entropy::updatePartitionContextFull(pAbove, pLeft, py / 4, px / 4, bs);
            entropy::writeSkip(writer, fc, 0, 0);
            if (size == 64)
                leaf64(px, py);
            else if (size == 16)
                leaf16(px, py);
            else
                leaf8(px, py);
        } else {
            for (int i = 0; i < 4; ++i) {
                const int cx = px + (i & 1) * half;
                const int cy = py + (i >> 1) * half;
                if (cx >= width || cy >= height) continue;
                self(self, cx, cy, half);
            }
        }
    };
    const int sbCols = (width + 63) / 64;
    const int sbRows = (height + 63) / 64;
    for (int r = 0; r < sbRows; ++r)
        for (int c = 0; c < sbCols; ++c) node(node, c * 64, r * 64, 64);
    entropy::odEcStopEncode(writer);
}

int keyframeUniformTiles(int W, int H, int tileColsLog2, int tileRowsLog2, int* tileCols,
                         int* tileRows, int colStartPx[65], int colEndPx[65],
                         int rowStartPx[65], int rowEndPx[65]) {
    if (tileColsLog2 < 0 || tileColsLog2 > 6 || tileRowsLog2 < 0 || tileRowsLog2 > 6) return 0;
    if (W <= 0 || H <= 0 || W > 4096 || H > 4096) return 0;
    // Tile boundaries sit on 64-px SB multiples; the last tile column/row
    // may be partial (clamped to the frame edge), so a partial-edge frame
    // uses ceil SB counts and colEndPx/rowEndPx clamp at W/H below.
    if ((W % 8) != 0 || (H % 8) != 0) return 0;
    const int sbCols = (W + 63) / 64;
    const int sbRows = (H + 63) / 64;
    auto tileLog2 = [](int blkSize, int target) {
        int k = 0;
        while ((blkSize << k) < target) ++k;
        return k;
    };
    auto alignPow2 = [](int v, int n) { return (v + ((1 << n) - 1)) & ~((1 << n) - 1); };
    // svt_av1_get_tile_limits (entropy_coding.c:2450-2467), sb 64.
    const int maxTileWidthSb = 4096 >> 6;
    const int maxTileAreaSb = (4096 * 2304) >> 12;
    const int minCols = tileLog2(maxTileWidthSb, sbCols);
    const int maxCols = tileLog2(1, sbCols < 64 ? sbCols : 64);
    const int maxRows = tileLog2(1, sbRows < 64 ? sbRows : 64);
    int minTiles = tileLog2(maxTileAreaSb, sbCols * sbRows);
    if (minTiles < minCols) minTiles = minCols;
    // set_tile_info (:2537-2579): the requested pair must be effective.
    int colsLog2 = tileColsLog2;
    if (colsLog2 < minCols) colsLog2 = minCols;
    if (colsLog2 > maxCols) colsLog2 = maxCols;
    if (colsLog2 != tileColsLog2) return 0;
    const int minRows = minTiles - colsLog2 > 0 ? minTiles - colsLog2 : 0;
    int rowsLog2 = tileRowsLog2;
    if (rowsLog2 < minRows) rowsLog2 = minRows;
    if (rowsLog2 > maxRows) rowsLog2 = maxRows;
    if (rowsLog2 != tileRowsLog2) return 0;
    // calculate_tile_cols/rows (:2469-2535): uniform spacing, exact power of
    // two up to the last tile; actual count follows from the frame size.
    const int sizeSbCols = alignPow2(sbCols, colsLog2) >> colsLog2;
    const int sizeSbRows = alignPow2(sbRows, rowsLog2) >> rowsLog2;
    if (sizeSbCols <= 0 || sizeSbRows <= 0) return 0;
    int cols = 0;
    for (int s = 0; s < sbCols; s += sizeSbCols) {
        colStartPx[cols] = s * 64;
        int e = s + sizeSbCols;
        if (e > sbCols) e = sbCols;
        colEndPx[cols] = e * 64 < W ? e * 64 : W;
        ++cols;
    }
    int rows = 0;
    for (int s = 0; s < sbRows; s += sizeSbRows) {
        rowStartPx[rows] = s * 64;
        int e = s + sizeSbRows;
        if (e > sbRows) e = sbRows;
        rowEndPx[rows] = e * 64 < H ? e * 64 : H;
        ++rows;
    }
    if (cols * rows > 128) return 0;
    if (tileCols) *tileCols = cols;
    if (tileRows) *tileRows = rows;
    return cols * rows;
}

void encodeFrameKeyframeGridQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                              const pixels::Plane& srcV, pixels::Plane& reconY,
                              pixels::Plane& reconU, pixels::Plane& reconV,
                              std::int32_t* coeffsY, std::int32_t* coeffsU,
                              std::int32_t* coeffsV, std::uint16_t* eobsY,
                              std::uint16_t* eobsU, std::uint16_t* eobsV,
                              std::int32_t qindex, entropy::AomWriter* w,
                              entropy::EcFrameContext* fc,
                              entropy::DcSignLevelCoeffNaWide* naY,
                              entropy::DcSignLevelCoeffNaWide* naU,
                              entropy::DcSignLevelCoeffNaWide* naV, int monochrome,
                              int lossless, const KeyframeRestorationState* rst,
    int chroma444, int chroma422, int txModeSelect, int txDepthSearch,
    std::uint16_t* leafTUEobsOut, int* leafTxDepthOut) {
    KeyframeGridCtx g;
    g.W = srcY.width();
    g.H = srcY.height();
    g.cw = chroma444 ? g.W : g.W / 2;
    g.ch = (chroma444 || chroma422) ? g.H : g.H / 2;
    g.lumaMiCols = g.W / 4;
    g.lumaMiRows = g.H / 4;
    g.chromaMiCols = g.cw / 4;
    g.chromaMiRows = g.ch / 4;
    g.monochrome = monochrome;
    g.chroma444 = chroma444 ? 1 : 0;
    g.chroma422 = chroma422 ? 1 : 0;
    g.emit = (w != nullptr && fc != nullptr);
    g.w = w;
    g.fc = fc;
    g.naY = naY;
    g.naU = naU;
    g.naV = naV;
    g.srcY = &srcY;
    g.srcU = &srcU;
    g.srcV = &srcV;
    g.reconY = &reconY;
    g.reconU = &reconU;
    g.reconV = &reconV;
    g.coeffsY = coeffsY;
    g.coeffsU = coeffsU;
    g.coeffsV = coeffsV;
    g.eobsY = eobsY;
    g.eobsU = eobsU;
    g.eobsV = eobsV;
    g.qindex = qindex;
    g.lossless = lossless ? 1 : 0;
    g.txModeSelect = txModeSelect ? 1 : 0;
    g.txDepthSearch = txDepthSearch ? 1 : 0;
    g.tuEobsY = leafTUEobsOut;
    g.txDepthOut = leafTxDepthOut;
    g.leafIdx = 0;
    g.tileX0 = 0;
    g.tileY0 = 0;
    g.tileX1 = g.W;
    g.tileY1 = g.H;
    g.rst = rst;
    if (g.emit) {
        entropy::initDefaultEcFrameContext(fc, qindex);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // the BSF4-fix coupling
        w->pos = 0;
    }
    transforms::buildQuantTables(qindex, g.qt);
    transforms::defaultScan32x32(g.lscan32);
    transforms::defaultScan16x16(g.lscan16);
    transforms::defaultScan32x32(g.uscan32);
    transforms::defaultScan8x8(g.uscan8);
    transforms::defaultScan8x16(g.uscan8x16);
    transforms::defaultScan4x8(g.uscan4x8);
    transforms::defaultScan4x4(g.lscan4);
    initKeyframeTxt(g);
    if (g.lossless && (!keyframeLosslessGeometryValid(g.W, g.H) || qindex != 0)) return;
    if (g.chroma444 && g.monochrome)
        return;
    if (g.chroma422 && g.monochrome)
        return;
    memset(g.pAbove, INVALID_NEIGHBOR_DATA, sizeof(g.pAbove));
    memset(g.pLeft, INVALID_NEIGHBOR_DATA, sizeof(g.pLeft));
    memset(g.txfmAbove, INVALID_NEIGHBOR_DATA, sizeof(g.txfmAbove));
    memset(g.txfmLeft, INVALID_NEIGHBOR_DATA, sizeof(g.txfmLeft));
    memset(g.modeAbove, static_cast<int>(intra::DC_PRED), sizeof(g.modeAbove));
    memset(g.modeLeft, static_cast<int>(intra::DC_PRED), sizeof(g.modeLeft));
    memset(g.uvModeAbove, static_cast<int>(intra::UV_DC_PRED), sizeof(g.uvModeAbove));
    memset(g.uvModeLeft, static_cast<int>(intra::UV_DC_PRED), sizeof(g.uvModeLeft));
    const int sbCols = (g.W + 63) / 64;
    const int sbRows = (g.H + 63) / 64;
    for (int r = 0; r < sbRows; ++r)
        for (int c = 0; c < sbCols; ++c) encodeKeyframeGridNode(g, c * 64, r * 64, 64);
    if (w) entropy::odEcStopEncode(w);
}

int encodeFrameKeyframeTilesQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                              const pixels::Plane& srcV, pixels::Plane& reconY,
                              pixels::Plane& reconU, pixels::Plane& reconV,
                              std::int32_t* coeffsY, std::int32_t* coeffsU,
                              std::int32_t* coeffsV, std::uint16_t* eobsY,
                              std::uint16_t* eobsU, std::uint16_t* eobsV, std::int32_t qindex,
                              entropy::AomWriter* tileWriters,
                              entropy::EcFrameContext* tileCdfs,
                              entropy::DcSignLevelCoeffNaWide* naY,
                              entropy::DcSignLevelCoeffNaWide* naU,
                              entropy::DcSignLevelCoeffNaWide* naV, int monochrome,
                              int tileColsLog2, int tileRowsLog2, int lossless,
    const KeyframeRestorationState* rstBase,
    entropy::RestorationRunningRefs* const* rstRefs,
    int chroma444, int chroma422, int txModeSelect, int txDepthSearch,
    std::uint16_t* leafTUEobsOut, int* leafTxDepthOut) {
    if (tileWriters == nullptr || tileCdfs == nullptr || naY == nullptr || naU == nullptr ||
        naV == nullptr)
        return 0;
    const int W = srcY.width(), H = srcY.height();
    int cols = 0, rows = 0;
    int cs[65], ce[65], rs[65], re[65];
    const int tileCount =
        keyframeUniformTiles(W, H, tileColsLog2, tileRowsLog2, &cols, &rows, cs, ce, rs, re);
    if (tileCount <= 0) return 0;
    // Plane geometry must match the frame dims (4:2:0 chroma at half size,
    // 4:4:4 chroma at full size; mono allows null chroma like the single-tile
    // walk).
    if (chroma444 && monochrome) return 0;
    if (chroma422 && monochrome) return 0;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    if (reconY.width() != W || reconY.height() != H) return 0;
    if (!monochrome) {
        if (srcU.width() != cw || srcU.height() != ch || srcV.width() != cw ||
            srcV.height() != ch || reconU.width() != cw || reconU.height() != ch ||
            reconV.width() != cw || reconV.height() != ch)
            return 0;
    }
    KeyframeGridCtx g;
    g.rst = nullptr;  // Set per tile when restoration state is supplied.
    g.W = W;
    g.H = H;
    g.cw = cw;
    g.ch = ch;
    g.lumaMiCols = W / 4;
    g.lumaMiRows = H / 4;
    g.chromaMiCols = cw / 4;
    g.chromaMiRows = ch / 4;
    g.monochrome = monochrome;
    g.chroma444 = chroma444 ? 1 : 0;
    g.chroma422 = chroma422 ? 1 : 0;
    g.emit = true;
    g.w = nullptr;
    g.fc = nullptr;
    g.naY = naY;
    g.naU = naU;
    g.naV = naV;
    g.srcY = &srcY;
    g.srcU = &srcU;
    g.srcV = &srcV;
    g.reconY = &reconY;
    g.reconU = &reconU;
    g.reconV = &reconV;
    g.coeffsY = coeffsY;
    g.coeffsU = coeffsU;
    g.coeffsV = coeffsV;
    g.eobsY = eobsY;
    g.eobsU = eobsU;
    g.eobsV = eobsV;
    g.qindex = qindex;
    g.lossless = lossless ? 1 : 0;
    g.txModeSelect = txModeSelect ? 1 : 0;
    g.txDepthSearch = txDepthSearch ? 1 : 0;
    g.tuEobsY = leafTUEobsOut;
    g.txDepthOut = leafTxDepthOut;
    g.leafIdx = 0;
    g.tileX0 = 0;
    g.tileY0 = 0;
    g.tileX1 = g.W;
    g.tileY1 = g.H;
    transforms::buildQuantTables(qindex, g.qt);
    transforms::defaultScan32x32(g.lscan32);
    transforms::defaultScan16x16(g.lscan16);
    transforms::defaultScan32x32(g.uscan32);
    transforms::defaultScan8x8(g.uscan8);
    transforms::defaultScan8x16(g.uscan8x16);
    transforms::defaultScan4x8(g.uscan4x8);
    transforms::defaultScan4x4(g.lscan4);
    initKeyframeTxt(g);
    int t = 0;
    for (int tr = 0; tr < rows; ++tr) {
        for (int tc = 0; tc < cols; ++tc, ++t) {
            g.w = &tileWriters[t];
            g.fc = &tileCdfs[t];
            g.rst = nullptr;
            KeyframeRestorationState tileRst{};
            if (rstBase != nullptr && rstRefs != nullptr) {
                tileRst = *rstBase;
                tileRst.refs = rstRefs[t];
                g.rst = &tileRst;
            }
            // Fresh default CDFs per tile (keyframe primary_ref = NONE;
            // reference reset_entropy_coding_picture resets each tile's
            // frame context).
            entropy::initDefaultEcFrameContext(g.fc, qindex);
            entropy::odEcEncReset(&g.w->ec);
            g.w->allow_update_cdf = 1;
            g.w->pos = 0;
            // Tile-local partition context and coefficient NA arrays.
            memset(g.pAbove, INVALID_NEIGHBOR_DATA, sizeof(g.pAbove));
            memset(g.pLeft, INVALID_NEIGHBOR_DATA, sizeof(g.pLeft));
            memset(g.txfmAbove, INVALID_NEIGHBOR_DATA, sizeof(g.txfmAbove));
            memset(g.txfmLeft, INVALID_NEIGHBOR_DATA, sizeof(g.txfmLeft));
    memset(g.modeAbove, static_cast<int>(intra::DC_PRED), sizeof(g.modeAbove));
    memset(g.modeLeft, static_cast<int>(intra::DC_PRED), sizeof(g.modeLeft));
    memset(g.uvModeAbove, static_cast<int>(intra::UV_DC_PRED), sizeof(g.uvModeAbove));
    memset(g.uvModeLeft, static_cast<int>(intra::UV_DC_PRED), sizeof(g.uvModeLeft));
            memset(naY, 0xFF, sizeof(*naY));
            memset(naU, 0xFF, sizeof(*naU));
            memset(naV, 0xFF, sizeof(*naV));
            g.tileX0 = cs[tc];
            g.tileY0 = rs[tr];
            g.tileX1 = ce[tc];
            g.tileY1 = re[tr];
    const int r0 = rs[tr] / 64, r1 = (re[tr] + 63) / 64;
    const int c0 = cs[tc] / 64, c1 = (ce[tc] + 63) / 64;
            for (int r = r0; r < r1; ++r)
                for (int c = c0; c < c1; ++c) encodeKeyframeGridNode(g, c * 64, r * 64, 64);
            entropy::odEcStopEncode(g.w);
        }
    }
    return g.leafIdx;
}

// M1-a4b: the forced-decision inter emission walk (single 64x64 4:2:0 leaf;
// docs/m1_a4_design_2026-12-17.md sections 0, 1.1, 1.2, 5-a4b). Kept as its
// own function (encodeFrameChromaQ is NOT refactored - its bytes are pinned by
// the committed color artifacts). The skeleton mirrors encodeFrameChromaQ;
// the intra predictor/decision is replaced by the cl::InterPredictionFn call
// and the intra symbol block by the forced inter symbol block (inter_emission.h).
// Lossless 4x4 HBD inter TU emission (inter prediction already in recon).
static void emitHbdLosslessInter4x4TU(const std::uint16_t* src, int srcStride,
                                       std::uint16_t* recon, int reconStride, int sx, int sy,
                                       int miRow, int miCol, entropy::BlockSize bsize,
                                       entropy::ComponentType comp,
                                       entropy::DcSignLevelCoeffNa* na, int planeMiCols,
                                       int planeMiRows, entropy::AomWriter* w,
                                       entropy::EcFrameContext* fc,
                                       const std::int16_t scan4[16], int bd = 10) {
    std::uint16_t pred[16];
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) pred[y * 4 + x] = recon[(sy + y) * reconStride + sx + x];
    std::int16_t res[16];
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            const int i = y * 4 + x;
            res[i] = static_cast<std::int16_t>(
                src[(sy + y) * srcStride + sx + x] - pred[i]);
        }
    std::int32_t levels[16];
    const int eob = losslessTx4x4(res, levels);
    if (w && fc) {
        entropy::writeBlockCoeffs(w, fc, na, levels, scan4, entropy::TX_4X4, bsize, eob, miRow,
                                    miCol, 1, entropy::DC_PRED, comp, entropy::DCT_DCT, 0, 0,
                                    planeMiCols, planeMiRows);
    }
    if (eob <= 0) {
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                recon[(sy + y) * reconStride + sx + x] = pred[y * 4 + x];
        return;
    }
    std::int32_t dq[16];
    for (int k = 0; k < 16; ++k) dq[k] = levels[k] * 4;
    std::uint16_t dstR[16], dstW[16];
    for (int k = 0; k < 16; ++k) dstR[k] = pred[k];
    if (eob > 1)
        transforms::iwht4x4_16AddHb(dq, dstR, 4, dstW, 4, bd);
    else
        transforms::iwht4x4_1AddHb(dq, dstR, 4, dstW, 4, bd);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            recon[(sy + y) * reconStride + sx + x] = dstW[y * 4 + x];
}

// 10-bit single-64x64 inter leaf: HBD prediction, searched inter symbols,
// TX_64X64 luma and TX_32X32 chroma HBD residual/recon.
static bool encodeHbd10InterLeaf(
    const std::uint16_t* srcY, const std::uint16_t* srcU, const std::uint16_t* srcV,
    const std::uint16_t* refY, std::uint32_t refStrideY,
    const std::uint16_t* refU, std::uint32_t refStrideU,
    const std::uint16_t* refV, std::uint32_t refStrideV,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, cl::InterPredictionFn interPredictionFn,
    const cl::ClBlk* searchedDecision, bool keepCdfState, bool monochrome,
    const KeyframeRestorationState* rst, int bitDepth, int gmBorder,
    int switchableInterp, int frameGmWmtype) {
    const int bd = bitDepth;
    if (srcY == nullptr || refY == nullptr || reconY == nullptr ||
        interPredictionFn == nullptr || searchedDecision == nullptr || w == nullptr ||
        fc == nullptr) {
        return false;
    }
    if (!monochrome && (srcU == nullptr || srcV == nullptr || reconU == nullptr ||
                         reconV == nullptr)) {
        return false;
    }
    if (!keepCdfState) entropy::initDefaultEcFrameContext(fc, qindex);
    interCdfBeginFrame(keepCdfState ?
1 : 0);
    entropy::odEcEncReset(&w->ec);
    w->allow_update_cdf = 1;
    w->pos = 0;

    cl::ClPcs pcs{};
    pcs.aligned_width = 64;
    pcs.aligned_height = 64;
    pcs.sb_size = 64;
    cl::ClEdCtx ed{};
    ed.bsize = entropy::BLOCK_64X64;
    ed.bwidth = 64;
    ed.bheight = 64;
    ed.bwidth_uv = 32;
    ed.bheight_uv = 32;
    ed.sq_size = 64;
    ed.blk_org_x = 0;
    ed.blk_org_y = 0;
    cl::ClBlk blk = *searchedDecision;
    // Steering item 1: the 4:2:0/mono HBD low-delay P leaf honors the HBD
    // skip and TX-depth decisions (chooseInterHbdCandidate with skipSearch /
    // txSearch): skip=1 blocks (lossy or the lossless fullCost no-coeff arm)
    // write no coefficients and recon stays the prediction; a coded residual
    // emits skip=0 with a TX_64X64 (depth 0) / four TX_32X32 (depth 1) luma
    // residual, and lossless qindex == 0 keeps tx_depth=0 (4x4 WHT TUs).
    const bool skip = searchedDecision->block_mi.skip != 0;
    const int txDepth =
        (!skip && qindex != 0 && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0;
    blk.block_mi.skip = skip ? 1 : 0;
    blk.block_mi.tx_depth = static_cast<std::uint8_t>(txDepth);

    if (gmBorder > 0 && searchedDecision->wm[0].wmtype > 1 /* ROTZOOM/AFFINE */ &&
        (int)searchedDecision->block_mi.mode == 15 /* GLOBALMV */) {
        // P4-12r: HBD ROTZOOM GLOBALMV leaf on the real 4:2:0/mono planes:
        // native 16-bit windowed warp on Y (and U/V when present); the adapter
        // warp arm is 8-bit only.
        if (!predictGmWarpWindowHbd(
                refY, refStrideY, refU, refStrideU, refV, refStrideV, gmBorder,
                (int)searchedDecision->wm[0].wmtype, searchedDecision->wm[0].wmmat,
                0, 0, bd, monochrome ? 1 : 0, reconY, 64u, reconU, 32u, reconV, 32u))
            return false;
    } else {
    cl::InterCodingLoopCarrier carrier{};
    carrier.pcs = &pcs;
    carrier.ed = &ed;
    carrier.blk = &blk;
    carrier.bsize = entropy::BLOCK_64X64;
    carrier.blk_org_x = 0;
    carrier.blk_org_y = 0;
    carrier.bwidth = 64;
    carrier.bheight = 64;
    carrier.bwidth_uv = 32;
    carrier.bheight_uv = 32;
    carrier.shape = 0;
    carrier.txb_itr = 0;
    carrier.coded_area_sb = 64;
    carrier.coded_area_sb_uv = 16;
    carrier.is_16bit = 1;
    carrier.bit_depth = static_cast<std::uint8_t>(bd);
    carrier.encoder_bit_depth = static_cast<std::uint8_t>(bd);
    carrier.has_uv = monochrome ?
0 : 1;
    carrier.sb_size = 64;
    carrier.ref_pic_l0 = reinterpret_cast<const std::uint8_t*>(refY);
    carrier.ref_l0_stride = refStrideY;
    carrier.ref_pic_l1 = nullptr;
    carrier.ref_l1_stride = 0;
    carrier.ref_pic_u1 = nullptr;
    carrier.ref_u1_stride = 0;
    carrier.ref_pic_v1 = nullptr;
    carrier.ref_v1_stride = 0;
    carrier.ref_pic_u = reinterpret_cast<const std::uint8_t*>(refU);
    carrier.ref_u_stride = refStrideU;
    carrier.ref_pic_v = reinterpret_cast<const std::uint8_t*>(refV);
    carrier.ref_v_stride = refStrideV;
    carrier.recon_y = reinterpret_cast<std::uint8_t*>(reconY);
    carrier.recon_y_stride = 64;
    carrier.recon_u = reinterpret_cast<std::uint8_t*>(reconU);
    carrier.recon_u_stride = 32;
    carrier.recon_v = reinterpret_cast<std::uint8_t*>(reconV);
    carrier.recon_v_stride = 32;
    carrier.interPredictionFn = interPredictionFn;
    cl::InterPredictionArgs ia{};
    cl::buildInterPredictionArgs(carrier, ia);
    interPredictionFn(ed, ia, nullptr, nullptr, nullptr,
                       reinterpret_cast<std::uint8_t*>(reconY), 64,
                       reinterpret_cast<std::uint8_t*>(reconU), 32,
                       reinterpret_cast<std::uint8_t*>(reconV), 32);
    }

    if (rst != nullptr) {
        emitKeyframeRestorationSb(rst, fc, rst->miRow, rst->miCol,
                                   static_cast<int>(entropy::BLOCK_64X64),
                                   static_cast<int>(entropy::BLOCK_64X64), w);
    }
    // P4-12w: switchable interpolation filters on the HBD 4:2:0/mono leaf.
    // write_mb_interp_filter sits after the mode/MV suffix and before the
    // tx-size/coefficient symbols; the LAST-slot GM model decides whether a
    // GLOBALMV leaf still needs the symbol.
    int gmWmtypeLeaf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    gmWmtypeLeaf[1] = frameGmWmtype;
    const int interpMode = switchableInterp != 0 ? 4 /* SWITCHABLE */ : 0;
    writeSearchedInterLeafSymbols(
        w, fc, (int)blk.block_mi.mode, blk.block_mi.mv[0][0], blk.block_mi.mv[0][1],
        (std::int32_t)blk.predmv[0].x, (std::int32_t)blk.predmv[0].y, blk.drl_index, 1,
        skip ? 1 : 0, interpMode, (std::uint32_t)blk.block_mi.interp_filters,
        gmWmtypeLeaf);
    if (qindex == 0) {
        if (!skip) {
            std::int16_t scan4[16];
            transforms::defaultScan4x4(scan4);
            for (int ty = 0; ty < 64; ty += 4)
                for (int tx = 0; tx < 64; tx += 4)
                    emitHbdLosslessInter4x4TU(srcY, 64, reconY, 64, tx, ty, ty / 4, tx / 4,
                                               entropy::BLOCK_64X64, entropy::COMPONENT_LUMA,
                                               naY, 16, 16, w, fc, scan4, bd);
            if (!monochrome) {
                for (int comp = 0; comp < 2; ++comp) {
                    const std::uint16_t* csrc = comp ?
srcV : srcU;
                    std::uint16_t* crecon = comp ?
reconV : reconU;
                    entropy::DcSignLevelCoeffNa* cna = comp ?
naV : naU;
                    for (int ty = 0; ty < 32; ty += 4)
                        for (int tx = 0; tx < 32; tx += 4)
                            emitHbdLosslessInter4x4TU(csrc, 32, crecon, 32, tx, ty, ty / 4,
                                                       tx / 4, entropy::BLOCK_32X32,
                                                       entropy::COMPONENT_CHROMA, cna, 8, 8, w, fc,
                                                       scan4, bd);
                }
            }
        }
        entropy::odEcStopEncode(w);
        if (keepCdfState) interCdfEndCarryFrame();
        return true;
    }
    writeSearchedInterLeafTxSize(w, entropy::BLOCK_64X64, txDepth, skip ? 1 : 0, 16, 16);

    if (!skip) {
    transforms::QuantTables qt;
    transforms::buildQuantTablesBd(qindex, bd, qt);
    std::int16_t scan32[1024];
    transforms::defaultScan32x32(scan32);

    if (txDepth == 0) {
        std::int16_t lres[4096];
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                lres[y * 64 + x] = static_cast<std::int16_t>(
                    srcY[y * 64 + x] - reconY[y * 64 + x]);
        transforms::TxfmParamHb tp{};
        tp.txType = transforms::TxType::DCT_DCT;
        tp.txSize = transforms::TxSize::TX_64X64;
        tp.lossless = 0;
        tp.bd = bd;
        tp.isHbd = 1;
        tp.eob = 0;
        std::int32_t coeff64[4096] = {0};
        transforms::highbdFwdTxfmHb(lres, coeff64, 64, tp);
        std::int32_t coeffTok[1024] = {0}, qc[1024] = {0}, dq[1024] = {0};
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) coeffTok[r * 32 + c] = coeff64[r * 64 + c];
        std::uint16_t eob = 0;
        transforms::quantizeFpHb(coeffTok, qt, scan32, 1024, 2, qc, dq, &eob);
        entropy::writeBlockCoeffs(w, fc, naY, qc, scan32, entropy::TX_64X64,
                                   entropy::BLOCK_64X64, eob, 0, 0, 1, entropy::DC_PRED,
                                   entropy::COMPONENT_LUMA, entropy::DCT_DCT, qindex, 0, 16, 16);
        std::uint16_t blkOut[4096];
        std::memcpy(blkOut, reconY, sizeof(blkOut));
        std::int32_t dq64[4096] = {0};
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dq[r * 32 + c];
        transforms::invTxfm2dAddHb64x64(dq64, blkOut, 64, blkOut, 64,
                                         transforms::TxType::DCT_DCT, bd);
        std::memcpy(reconY, blkOut, sizeof(blkOut));
    } else {
        // TX depth 1: four TX_32X32 luma TUs in txOrg[64x64][inter] order, each
        // transformed/quantized/reconstructed per TU (log_scale 1). P3-6f: the
        // searched leaf carries the chosen transform type per TU (IDTX under
        // multi-type TXT, DCT_DCT otherwise).
        buildTxOrg();
        const entropy::TxSize txSize = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
        const int tuCount = entropy::txBlocksPerDepth[entropy::BLOCK_64X64][1];
        for (int ti = 0; ti < tuCount; ++ti) {
            const int ox = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].x);
            const int oy = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].y);
            const transforms::TxType lumaTxType =
                static_cast<transforms::TxType>(blk.tx_type[ti]);
            std::int16_t lres[1024];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    lres[y * 32 + x] = static_cast<std::int16_t>(
                        srcY[(oy + y) * 64 + ox + x] - reconY[(oy + y) * 64 + ox + x]);
            transforms::TxfmParamHb tp{};
            tp.txType = lumaTxType;
            tp.txSize = transforms::TxSize::TX_32X32;
            tp.lossless = 0;
            tp.bd = bd;
            tp.isHbd = 1;
            tp.eob = 0;
            std::int32_t coeff[1024] = {0}, qc[1024] = {0}, dq[1024] = {0};
            transforms::highbdFwdTxfmHb(lres, coeff, 32, tp);
            std::uint16_t eob = 0;
            transforms::quantizeFpHb(coeff, qt, scan32, 1024, 1, qc, dq, &eob);
            entropy::writeBlockCoeffs(w, fc, naY, qc, scan32, txSize,
                                      entropy::BLOCK_64X64, eob, oy / 4, ox / 4, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                      static_cast<entropy::TxType>(lumaTxType), qindex, 1);
            std::uint16_t blkOut[1024];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    blkOut[y * 32 + x] = reconY[(oy + y) * 64 + ox + x];
            transforms::invTxfm2dAddHb32x32(dq, blkOut, 32, blkOut, 32,
                                            lumaTxType, bd);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    reconY[(oy + y) * 64 + ox + x] = blkOut[y * 32 + x];
        }
    }

    if (!monochrome) {
        // P3-6f: the single 4:2:0 chroma TU at (0,0) follows luma TU0
        // (blk.tx_type_uv = the mapped luma type). Mono has no chroma.
        const transforms::TxType uvTxType =
            static_cast<transforms::TxType>(blk.tx_type_uv);
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ?
srcV : srcU;
            std::uint16_t* crecon = comp ?
reconV : reconU;
            entropy::DcSignLevelCoeffNa* cna = comp ?
naV : naU;
            std::int16_t cres[1024];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    cres[y * 32 + x] = static_cast<std::int16_t>(
                        csrc[y * 32 + x] - crecon[y * 32 + x]);
            transforms::TxfmParamHb ctp{};
            ctp.txType = uvTxType;
            ctp.txSize = transforms::TxSize::TX_32X32;
            ctp.lossless = 0;
            ctp.bd = bd;
            ctp.isHbd = 1;
            ctp.eob = 0;
            std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
            transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
            std::uint16_t ceob = 0;
            transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
            entropy::writeBlockCoeffs(w, fc, cna, cqc, scan32, entropy::TX_32X32,
                                       entropy::BLOCK_32X32, ceob, 0, 0, 1, entropy::DC_PRED,
                                       entropy::COMPONENT_CHROMA,
                                       static_cast<entropy::TxType>(uvTxType), qindex, 0,
                                       8, 8);
            std::uint16_t cblk[1024];
            std::memcpy(cblk, crecon, sizeof(cblk));
            transforms::invTxfm2dAddHb32x32(cdq, cblk, 32, cblk, 32,
                                            uvTxType, bd);
            std::memcpy(crecon, cblk, sizeof(cblk));
        }
    }
    }
    entropy::odEcStopEncode(w);
    if (keepCdfState) interCdfEndCarryFrame();
    return true;
}

namespace {

// Searched 4:4:4 / 4:2:2 inter prediction through the l19 prediction wall:
// block origin (0,0), luma 64x64, chroma 64x64 (4:4:4) or 32x64 (4:2:2),
// single reference LAST at the searched MV with the format's real subsampling.
bool predictInterSearchedChroma(
    const cl::ClBlk& decision, cl::InterPredictionFn fn,
    const std::uint8_t* refY, std::uint32_t refStrideY,
    const std::uint8_t* refU, std::uint32_t refStrideU,
    const std::uint8_t* refV, std::uint32_t refStrideV,
    std::uint8_t* reconY, std::uint32_t reconStrideY,
    std::uint8_t* reconU, std::uint32_t reconStrideU,
    std::uint8_t* reconV, std::uint32_t reconStrideV,
    int chroma444, int chroma422, int bitDepth, int is16bit, int gmBorder = 0) {
    if (fn == nullptr) return false;
    cl::ClEdCtx ed{};
    ed.bsize = entropy::BLOCK_64X64;
    ed.bwidth = 64;
    ed.bheight = 64;
    ed.bwidth_uv = static_cast<std::uint16_t>(chroma444 ? 64 : 32);
    ed.bheight_uv = static_cast<std::uint16_t>((chroma444 || chroma422) ? 64 : 32);
    ed.sq_size = 64;
    ed.blk_org_x = 0;
    ed.blk_org_y = 0;
    cl::ClBlk blk = decision;
    blk.block_mi.skip = 0;
    blk.block_mi.tx_depth = 0;
    cl::InterPredictionArgs ia{};
    ia.blk = &blk;
    ia.bsize = entropy::BLOCK_64X64;
    ia.shape = 0;
    // P4-12q: GM warp window for the 4:4:4/4:2:2 leaf (8-bit only). The caller
    // passes the tile-origin plane pointers; the reference window starts
    // gmBorder luma pixels before the tile, with chroma borders scaled by the
    // real subsampling (4:4:4 128/128, 4:2:2 64/128, 4:2:0 64/64). The block
    // origin inside the window is gmBorder, frame dims are 64 + 2*gmBorder,
    // and the destination origin stays (0, 0) at the caller's recon planes.
    const std::uint32_t gmB = (gmBorder > 0) ? static_cast<std::uint32_t>(gmBorder) : 0u;
    const int ssXW = chroma444 ? 0 : 1;
    const int ssYW = (chroma444 || chroma422) ? 0 : 1;
    ia.blk_org_x = gmB;
    ia.blk_org_y = gmB;
    ia.component_mask = cl::kPictureBufferDescFullMask;
    ia.encoder_bit_depth = static_cast<std::uint8_t>(bitDepth);
    ia.is_16bit = static_cast<std::uint8_t>(is16bit ? 1 : 0);
    ia.ref_pic_l0 = (gmB > 0) ? refY - gmB - gmB * refStrideY : refY;
    ia.ref_l0_stride = refStrideY;
    ia.ref_pic_l1 = nullptr;
    ia.ref_l1_stride = 0;
    ia.ref_pic_u = (gmB > 0) ? refU - (gmB >> ssXW) - (gmB >> ssYW) * refStrideU : refU;
    ia.ref_u_stride = refStrideU;
    ia.ref_pic_v = (gmB > 0) ? refV - (gmB >> ssXW) - (gmB >> ssYW) * refStrideV : refV;
    ia.ref_v_stride = refStrideV;
    ia.ref_pic_u1 = nullptr;
    ia.ref_u1_stride = 0;
    ia.ref_pic_v1 = nullptr;
    ia.ref_v1_stride = 0;
    ia.frame_width = static_cast<std::uint16_t>(64 + 2 * gmB);
    ia.frame_height = static_cast<std::uint16_t>(64 + 2 * gmB);
    ia.super_block_size = 64;
    ia.mb_to_left_edge = -(std::int32_t)gmB * 8;
    ia.mb_to_right_edge = (std::int32_t)gmB * 8;
    ia.mb_to_top_edge = -(std::int32_t)gmB * 8;
    ia.mb_to_bottom_edge = (std::int32_t)gmB * 8;
    ia.dst_origin_x = 0;
    ia.dst_origin_y = 0;
    ia.dst_origin_set = (gmB > 0) ? 1 : 0;
    ia.subsampling_x = static_cast<std::uint8_t>(chroma444 ? 0 : 1);
    ia.subsampling_y = static_cast<std::uint8_t>((chroma444 || chroma422) ? 0 : 1);
    fn(ed, ia, nullptr, nullptr, nullptr, reconY, reconStrideY, reconU, reconStrideU, reconV,
       reconStrideV);
    return true;
}

}  // namespace

void encodeFrameInterZeroMvChromaQ(
    const pixels::Plane& srcY, const pixels::Plane& srcU, const pixels::Plane& srcV,
    const pixels::Plane& refY, const pixels::Plane& refU, const pixels::Plane& refV,
    pixels::Plane& reconY, pixels::Plane& reconU, pixels::Plane& reconV,
    std::int32_t* coeffsY, std::int32_t* coeffsU, std::int32_t* coeffsV,
    std::uint16_t* eobsY, std::uint16_t* eobsU, std::uint16_t* eobsV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, int chroma444, int chroma422,
    const KeyframeRestorationState* rst, const cl::ClBlk* searchedDecision,
    cl::InterPredictionFn interPredictionFn, int gmBorder, int switchableInterp,
    int frameGmWmtype) {
    if (w == nullptr || fc == nullptr) return;
    if (srcY.width() != 64 || srcY.height() != 64) return;
    const int cw = chroma444 ? 64 : 32;
    const int ch = (chroma444 || chroma422) ? 64 : 32;
    if (srcU.width() != cw || srcU.height() != ch || srcV.width() != cw ||
        srcV.height() != ch || refY.width() != 64 || refY.height() != 64 ||
        refU.width() != cw || refU.height() != ch || refV.width() != cw ||
        refV.height() != ch || reconY.width() != 64 || reconY.height() != 64 ||
        reconU.width() != cw || reconU.height() != ch || reconV.width() != cw ||
        reconV.height() != ch)
        return;
    (void)coeffsY;
    (void)coeffsU;
    (void)coeffsV;
    (void)eobsY;
    (void)eobsU;
    (void)eobsV;
    interCdfBeginFrame(1);
    entropy::odEcEncReset(&w->ec);
    w->allow_update_cdf = 1;
    w->pos = 0;
    const bool searched = searchedDecision != nullptr && interPredictionFn != nullptr;
    // Steering item 3: the 8-bit 4:4:4/4:2:2 leaf honors the skip decision
    // (chooseInterCandidate with skipSearch / the lossless fullCost no-coeff
    // arm); a lossless skip=1 block writes no WHT coefficients and recon stays
    // the prediction.
    const bool skip = searched && searchedDecision->block_mi.skip != 0;
    // TX depth 0 (one TX_64X64 luma TU) or depth 1 (four TX_32X32 luma TUs), the
    // depths chooseInterCandidate's txSearch evaluates for this leaf.
    const int txDepth =
        (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0;
    if (searched) {
        bool predOk;
        if (gmBorder > 0 && (chroma444 || chroma422)) {
            // P4-12q: ROTZOOM GLOBALMV leaf on the real 4:4:4/4:2:2 planes:
            // windowed warp on Y/U/V with the leaf's window model.
            predOk = predictGmWarpWindowQ8(refY, refU, refV, gmBorder,
                                           (int)searchedDecision->wm[0].wmtype,
                                           searchedDecision->wm[0].wmmat, chroma444, chroma422,
                                           reconY, reconU, reconV);
        } else {
            predOk = predictInterSearchedChroma(
                *searchedDecision, interPredictionFn, &refY.at(0, 0),
                static_cast<std::uint32_t>(refY.stride()), &refU.at(0, 0),
                static_cast<std::uint32_t>(refU.stride()), &refV.at(0, 0),
                static_cast<std::uint32_t>(refV.stride()), &reconY.at(0, 0),
                static_cast<std::uint32_t>(reconY.stride()), &reconU.at(0, 0),
                static_cast<std::uint32_t>(reconU.stride()), &reconV.at(0, 0),
                static_cast<std::uint32_t>(reconV.stride()), chroma444, chroma422, 8, 0,
                gmBorder);
        }
        if (!predOk) return;
    } else {
        // Zero-MV single-reference LAST prediction: the reference tile is copied
        // into the reconstruction planes; the residual then adds the source.
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) reconY.at(x, y) = refY.at(x, y);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                reconU.at(x, y) = refU.at(x, y);
                reconV.at(x, y) = refV.at(x, y);
            }
    }
    if (rst != nullptr) {
        emitKeyframeRestorationSb(rst, fc, rst->miRow, rst->miCol,
                                  static_cast<int>(entropy::BLOCK_64X64),
                                  static_cast<int>(entropy::BLOCK_64X64), w);
    }
    // The searched/forced leaf writers carry the same [partition NONE][skip=0]
    // [is_inter=1][single ref LAST][NEARESTMV] block; use the searched form
    // with the zero-MV carrier so the bitstream matches the low-delay P path's
    // TX_MODE_SELECT leaf plan.
    // P4-12v: switchable interpolation filters on the real 4:4:4/4:2:2 leaf.
    // write_mb_interp_filter sits after the mode/MV suffix and before the
    // tx-size/coefficient symbols; the frame-level GM model of the LAST slot
    // decides whether a GLOBALMV leaf still needs the symbol.
    int gmWmtypeLeaf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    gmWmtypeLeaf[1] = frameGmWmtype;
    const int interpMode = switchableInterp != 0 ? 4 /* SWITCHABLE */ : 0;
    if (searched) {
        writeSearchedInterLeafSymbols(
            w, fc, static_cast<int>(searchedDecision->block_mi.mode),
            searchedDecision->block_mi.mv[0][0], searchedDecision->block_mi.mv[0][1],
            static_cast<std::int32_t>(searchedDecision->predmv[0].x),
            static_cast<std::int32_t>(searchedDecision->predmv[0].y),
            searchedDecision->drl_index, 1, skip ? 1 : 0, interpMode,
            static_cast<std::uint32_t>(searchedDecision->block_mi.interp_filters),
            gmWmtypeLeaf);
    } else {
        writeSearchedInterLeafSymbols(w, fc, 13 /* NEARESTMV */, 0, 0, 0, 0, 0, 1, 0,
                                      interpMode, 0, gmWmtypeLeaf);
    }
    if (qindex != 0)
        writeSearchedInterLeafTxSize(w, entropy::BLOCK_64X64, txDepth, skip ? 1 : 0, 16, 16);
    std::int16_t lscan[1024], scan4[16];
    transforms::defaultScan32x32(lscan);
    transforms::defaultScan4x4(scan4);
    if (qindex == 0) {
        if (!skip) {
            for (int ty = 0; ty < 64; ty += 4)
                for (int tx = 0; tx < 64; tx += 4)
                    emitLosslessInter4x4TU(srcY, reconY, tx, ty, ty / 4, tx / 4,
                                           entropy::BLOCK_64X64, entropy::COMPONENT_LUMA, naY,
                                           16, 16, w, fc, qindex, scan4);
            const entropy::BlockSize cbs =
                chroma444 ? entropy::BLOCK_64X64 : entropy::BLOCK_32X64;
            const int planeMiCols = cw / 4, planeMiRows = ch / 4;
            for (int comp = 0; comp < 2; ++comp) {
                const pixels::Plane& csrc = comp ? srcV : srcU;
                pixels::Plane& crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
                for (int ty = 0; ty < ch; ty += 4)
                    for (int tx = 0; tx < cw; tx += 4)
                        emitLosslessInter4x4TU(csrc, crecon, tx, ty, ty / 4, tx / 4, cbs,
                                               entropy::COMPONENT_CHROMA, cna, planeMiCols,
                                               planeMiRows, w, fc, qindex, scan4);
            }
        }
    } else if (!skip) {
        transforms::QuantTables qt;
        transforms::buildQuantTables(qindex, qt);
        if (txDepth == 0) {
            // Luma: TX_64X64 DCT_DCT on the compacted 32x32 token domain.
            std::int16_t lres[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    lres[y * 64 + x] =
                        static_cast<std::int16_t>(srcY.at(x, y) - reconY.at(x, y));
            std::int32_t cb[4096] = {0}, cbTok[1024] = {0};
            transforms::fwdTxfm2d64x64(lres, cb, 64, transforms::TxType::DCT_DCT);
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) cbTok[r * 32 + c] = cb[r * 64 + c];
            std::int32_t qcTok[1024] = {0}, dqTok[1024] = {0};
            std::uint16_t eobTok = 0;
            transforms::quantizeFp64x64Token(cbTok, qt, lscan, qcTok, dqTok, &eobTok);
            entropy::writeBlockCoeffs(w, fc, naY, qcTok, lscan, entropy::TX_64X64,
                                      entropy::BLOCK_64X64, eobTok, 0, 0, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                      entropy::DCT_DCT, qindex, 0, 16, 16);
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dqTok[r * 32 + c];
            std::uint8_t lblk[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) lblk[y * 64 + x] = reconY.at(x, y);
            transforms::invTxfm2dAdd64x64(dq64, lblk, 64, transforms::TxType::DCT_DCT);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) reconY.at(x, y) = lblk[y * 64 + x];
        } else {
            // Luma TX depth 1: four TX_32X32 TUs in txOrg[64x64][inter] order,
            // each transformed/quantized/reconstructed per TU. P3-6e: the
            // searched leaf carries the chosen transform type per TU (IDTX
            // under multi-type TXT, DCT_DCT otherwise).
            buildTxOrg();
            const entropy::TxSize txSize = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
            const int tuCount = entropy::txBlocksPerDepth[entropy::BLOCK_64X64][1];
            for (int ti = 0; ti < tuCount; ++ti) {
                const int ox = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].x);
                const int oy = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].y);
                const transforms::TxType lumaTxType =
                    searched ? static_cast<transforms::TxType>(searchedDecision->tx_type[ti])
                             : transforms::TxType::DCT_DCT;
                std::int16_t lres[1024];
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        lres[y * 32 + x] = static_cast<std::int16_t>(
                            srcY.at(ox + x, oy + y) - reconY.at(ox + x, oy + y));
                std::int32_t lcb[1024] = {0}, lqc[1024] = {0}, ldq[1024] = {0};
                transforms::fwdTxfm2d32x32(lres, lcb, 32, lumaTxType);
                std::uint16_t leob = 0;
                transforms::quantizeFp32x32(lcb, qt, lscan, lqc, ldq, &leob);
                entropy::writeBlockCoeffs(w, fc, naY, lqc, lscan, txSize,
                                          entropy::BLOCK_64X64, leob, oy / 4, ox / 4, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                          static_cast<entropy::TxType>(lumaTxType), qindex, 1);
                std::uint8_t lblk[1024];
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        lblk[y * 32 + x] = reconY.at(ox + x, oy + y);
                transforms::invTxfm2dAdd32x32(ldq, lblk, 32, lumaTxType);
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        reconY.at(ox + x, oy + y) = lblk[y * 32 + x];
            }
        }
        // Chroma: TX_32X32 TUs (four per 64x64 4:4:4 plane, two per 32x64
        // 4:2:2 plane). The zero-MV prediction is already in recon; the
        // residual is transformed directly with no intra DC prediction. P3-6e:
        // the inter chroma transform type follows the luma transform type at
        // the chroma TU's origin (av1_get_tx_type: the luma TU at
        // (tx << ss_x, ty << ss_y) in luma pixels): 4:4:4 TUs map 1:1 to luma
        // TU0..TU3; the 4:2:2 chroma TU at (0,32) maps to luma TU2 at (0,32).
        const entropy::BlockSize cbs =
            chroma444 ? entropy::BLOCK_64X64 : entropy::BLOCK_32X64;
        const int planeMiCols = cw / 4, planeMiRows = ch / 4;
        const int ssx = chroma444 ? 0 : 1;
        const int ssy = (chroma444 || chroma422) ? 0 : 1;
        for (int comp = 0; comp < 2; ++comp) {
            const pixels::Plane& csrc = comp ? srcV : srcU;
            pixels::Plane& crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
            for (int ty = 0; ty < ch; ty += 32)
                for (int tx = 0; tx < cw; tx += 32) {
                    const int lx = tx << ssx;
                    const int ly = ty << ssy;
                    const int lumaTi = (ly / 32) * 2 + (lx / 32);
                    const transforms::TxType uvTxType =
                        searched ? static_cast<transforms::TxType>(
                                       searchedDecision->tx_type[lumaTi])
                                 : transforms::TxType::DCT_DCT;
                    std::int16_t cres[1024] = {0};
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            cres[y * 32 + x] = static_cast<std::int16_t>(
                                csrc.at(tx + x, ty + y) - crecon.at(tx + x, ty + y));
                    std::int32_t cCb[1024] = {0}, cQc[1024] = {0}, cDq[1024] = {0};
                    std::uint16_t cEob = 0;
                    transforms::fwdTxfm2d32x32(cres, cCb, 32, uvTxType);
                    transforms::quantizeFp32x32(cCb, qt, lscan, cQc, cDq, &cEob);
                    entropy::writeBlockCoeffs(w, fc, cna, cQc, lscan, entropy::TX_32X32,
                                              cbs, cEob, ty / 4, tx / 4, 1,
                                              entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                              static_cast<entropy::TxType>(uvTxType), qindex, 0,
                                              planeMiCols,
                                              planeMiRows);
                    std::uint8_t cblk[1024] = {0};
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            cblk[y * 32 + x] = crecon.at(tx + x, ty + y);
                    transforms::invTxfm2dAdd32x32(cDq, cblk, 32, uvTxType);
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            crecon.at(tx + x, ty + y) = cblk[y * 32 + x];
                }
        }
    }
    entropy::odEcStopEncode(w);
    interCdfEndCarryFrame();
}

void encodeFrameInterZeroMvChromaHbd10Q(
    const std::uint16_t* srcY, const std::uint16_t* srcU, const std::uint16_t* srcV,
    const std::uint16_t* refY, const std::uint16_t* refU, const std::uint16_t* refV,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, int chroma444, int chroma422,
    const KeyframeRestorationState* rst, int bitDepth,
    const cl::ClBlk* searchedDecision, cl::InterPredictionFn interPredictionFn,
    std::uint32_t refStrideY, std::uint32_t refStrideU, std::uint32_t refStrideV,
    int gmBorder, int switchableInterp, int frameGmWmtype) {
    if (w == nullptr || fc == nullptr || srcY == nullptr || refY == nullptr ||
        reconY == nullptr)
        return;
    if (!chroma444 && !chroma422) return;
    const int cw = chroma444 ? 64 : 32;
    const int ch = 64;
    if (srcU == nullptr || srcV == nullptr || refU == nullptr || refV == nullptr ||
        reconU == nullptr || reconV == nullptr)
        return;
    const int bd = bitDepth;
    const int uvW = cw, uvH = ch;
    const std::uint32_t rSY = refStrideY != 0 ? refStrideY : 64u;
    const std::uint32_t rSU = refStrideU != 0 ? refStrideU : static_cast<std::uint32_t>(uvW);
    const std::uint32_t rSV = refStrideV != 0 ? refStrideV : static_cast<std::uint32_t>(uvW);
    const bool searched = searchedDecision != nullptr && interPredictionFn != nullptr;
    // Steering item 1/3: the HBD 4:4:4/4:2:2 leaf honors the HBD skip decision
    // (chooseInterHbdCandidate with skipSearch / the lossless fullCost
    // no-coeff arm); a lossless skip=1 block writes no WHT coefficients and
    // recon stays the prediction.
    const bool skip = searched && searchedDecision->block_mi.skip != 0;
    // TX depth 0 (one TX_64X64 luma TU) or depth 1 (four TX_32X32 luma TUs), the
    // depths chooseInterHbdCandidate's txSearch evaluates for this leaf.
    const int txDepth =
        (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0;
    interCdfBeginFrame(1);
    entropy::odEcEncReset(&w->ec);
    w->allow_update_cdf = 1;
    w->pos = 0;
    if (searched) {
        bool predOk;
        if (gmBorder > 0 && (chroma444 || chroma422) &&
            searchedDecision->wm[0].wmtype > 1 /* ROTZOOM/AFFINE */ &&
            (int)searchedDecision->block_mi.mode == 15 /* GLOBALMV */) {
            // P4-12r: HBD ROTZOOM GLOBALMV leaf on the real 4:4:4/4:2:2
            // planes: native 16-bit windowed warp on Y/U/V.
            predOk = predictGmWarpWindowHbd(
                refY, rSY, refU, rSU, refV, rSV, gmBorder,
                (int)searchedDecision->wm[0].wmtype, searchedDecision->wm[0].wmmat,
                chroma444, chroma422, bd, 0 /* monochrome */, reconY, 64u, reconU,
                static_cast<std::uint32_t>(uvW), reconV, static_cast<std::uint32_t>(uvW));
        } else {
            predOk = predictInterSearchedChroma(
                *searchedDecision, interPredictionFn,
                reinterpret_cast<const std::uint8_t*>(refY), rSY,
                reinterpret_cast<const std::uint8_t*>(refU), rSU,
                reinterpret_cast<const std::uint8_t*>(refV), rSV,
                reinterpret_cast<std::uint8_t*>(reconY), 64u,
                reinterpret_cast<std::uint8_t*>(reconU), static_cast<std::uint32_t>(uvW),
                reinterpret_cast<std::uint8_t*>(reconV), static_cast<std::uint32_t>(uvW),
                chroma444, chroma422, bd, 1);
        }
        if (!predOk) return;
    } else {
        // Zero-MV single-reference LAST prediction: copy the reference tile.
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) reconY[y * 64 + x] = refY[(std::size_t)y * rSY + x];
        for (int y = 0; y < uvH; ++y)
            for (int x = 0; x < uvW; ++x) {
                reconU[y * uvW + x] = refU[(std::size_t)y * rSU + x];
                reconV[y * uvW + x] = refV[(std::size_t)y * rSV + x];
            }
    }
    if (rst != nullptr) {
        emitKeyframeRestorationSb(rst, fc, rst->miRow, rst->miCol,
                                  static_cast<int>(entropy::BLOCK_64X64),
                                  static_cast<int>(entropy::BLOCK_64X64), w);
    }
    // P4-12w: switchable interpolation filters on the HBD 4:4:4/4:2:2 leaf.
    // write_mb_interp_filter sits after the mode/MV suffix and before the
    // tx-size/coefficient symbols; the LAST-slot GM model decides whether a
    // GLOBALMV leaf still needs the symbol.
    int gmWmtypeLeaf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    gmWmtypeLeaf[1] = frameGmWmtype;
    const int interpMode = switchableInterp != 0 ? 4 /* SWITCHABLE */ : 0;
    if (searched) {
        writeSearchedInterLeafSymbols(
            w, fc, static_cast<int>(searchedDecision->block_mi.mode),
            searchedDecision->block_mi.mv[0][0], searchedDecision->block_mi.mv[0][1],
            static_cast<std::int32_t>(searchedDecision->predmv[0].x),
            static_cast<std::int32_t>(searchedDecision->predmv[0].y),
            searchedDecision->drl_index, 1, skip ? 1 : 0, interpMode,
            static_cast<std::uint32_t>(searchedDecision->block_mi.interp_filters),
            gmWmtypeLeaf);
    } else {
        writeSearchedInterLeafSymbols(w, fc, 13 /* NEARESTMV */, 0, 0, 0, 0, 0, 1, 0,
                                      interpMode, 0, gmWmtypeLeaf);
    }
    if (qindex != 0)
        writeSearchedInterLeafTxSize(w, entropy::BLOCK_64X64, txDepth, skip ? 1 : 0, 16, 16);
    std::int16_t scan32[1024], scan4[16];
    transforms::defaultScan32x32(scan32);
    transforms::defaultScan4x4(scan4);
    transforms::QuantTables qt;
    transforms::buildQuantTablesBd(qindex, bd, qt);
    if (qindex == 0) {
        if (!skip) {
            for (int ty = 0; ty < 64; ty += 4)
                for (int tx = 0; tx < 64; tx += 4)
                    emitHbdLosslessInter4x4TU(srcY, 64, reconY, 64, tx, ty, ty / 4, tx / 4,
                                               entropy::BLOCK_64X64,
                                               entropy::COMPONENT_LUMA, naY, 16, 16, w, fc,
                                               scan4, bd);
            const entropy::BlockSize cbs =
                chroma444 ? entropy::BLOCK_64X64 : entropy::BLOCK_32X64;
            const int planeMiCols = cw / 4, planeMiRows = ch / 4;
            for (int comp = 0; comp < 2; ++comp) {
                const std::uint16_t* csrc = comp ? srcV : srcU;
                std::uint16_t* crecon = comp ? reconV : reconU;
                entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
                for (int ty = 0; ty < ch; ty += 4)
                    for (int tx = 0; tx < cw; tx += 4)
                        emitHbdLosslessInter4x4TU(csrc, cw, crecon, cw, tx, ty, ty / 4,
                                                   tx / 4, cbs, entropy::COMPONENT_CHROMA,
                                                   cna, planeMiCols, planeMiRows, w, fc,
                                                   scan4, bd);
            }
        }
    } else if (!skip) {
        if (txDepth == 0) {
            // Luma TX_64X64 DCT_DCT on the compacted 32x32 token domain.
            std::int16_t lres[4096] = {0};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    lres[y * 64 + x] = static_cast<std::int16_t>(
                        srcY[y * 64 + x] - reconY[y * 64 + x]);
            transforms::TxfmParamHb ltp{};
            ltp.txType = transforms::TxType::DCT_DCT;
            ltp.txSize = transforms::TxSize::TX_64X64;
            ltp.lossless = 0;
            ltp.bd = bd;
            ltp.isHbd = 1;
            ltp.eob = 0;
            std::int32_t lcoeff[4096] = {0}, lcoeffTok[1024] = {0};
            transforms::highbdFwdTxfmHb(lres, lcoeff, 64, ltp);
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) lcoeffTok[r * 32 + c] = lcoeff[r * 64 + c];
            std::int32_t lqc[1024] = {0}, ldq[1024] = {0};
            std::uint16_t leob = 0;
            transforms::quantizeFpHb(lcoeffTok, qt, scan32, 1024, 2, lqc, ldq, &leob);
            entropy::writeBlockCoeffs(w, fc, naY, lqc, scan32, entropy::TX_64X64,
                                      entropy::BLOCK_64X64, leob, 0, 0, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                      entropy::DCT_DCT, qindex, 0, 16, 16);
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = ldq[r * 32 + c];
            std::uint16_t lblk[4096];
            std::memcpy(lblk, reconY, sizeof(lblk));
            transforms::invTxfm2dAddHb64x64(dq64, lblk, 64, lblk, 64,
                                            transforms::TxType::DCT_DCT, bd);
            std::memcpy(reconY, lblk, sizeof(lblk));
        } else {
            // Luma TX depth 1: four TX_32X32 TUs in txOrg[64x64][inter] order,
            // each transformed/quantized/reconstructed per TU. P3-6g: the
            // searched leaf carries the chosen transform type per TU (IDTX
            // under multi-type TXT, DCT_DCT otherwise).
            buildTxOrg();
            const entropy::TxSize txSize = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
            const int tuCount = entropy::txBlocksPerDepth[entropy::BLOCK_64X64][1];
            for (int ti = 0; ti < tuCount; ++ti) {
                const int ox = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].x);
                const int oy = static_cast<int>(txOrg[entropy::BLOCK_64X64][1][1][ti].y);
                const transforms::TxType lumaTxType =
                    searched
                        ? static_cast<transforms::TxType>(searchedDecision->tx_type[ti])
                        : transforms::TxType::DCT_DCT;
                std::int16_t lres[1024];
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        lres[y * 32 + x] = static_cast<std::int16_t>(
                            srcY[(oy + y) * 64 + ox + x] - reconY[(oy + y) * 64 + ox + x]);
                transforms::TxfmParamHb ltp{};
                ltp.txType = lumaTxType;
                ltp.txSize = transforms::TxSize::TX_32X32;
                ltp.lossless = 0;
                ltp.bd = bd;
                ltp.isHbd = 1;
                ltp.eob = 0;
                std::int32_t lcoeff[1024] = {0}, lqc[1024] = {0}, ldq[1024] = {0};
                transforms::highbdFwdTxfmHb(lres, lcoeff, 32, ltp);
                std::uint16_t leob = 0;
                transforms::quantizeFpHb(lcoeff, qt, scan32, 1024, 1, lqc, ldq, &leob);
                entropy::writeBlockCoeffs(w, fc, naY, lqc, scan32, txSize,
                                          entropy::BLOCK_64X64, leob, oy / 4, ox / 4, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                          static_cast<entropy::TxType>(lumaTxType), qindex, 1);
                std::uint16_t lblk[1024];
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        lblk[y * 32 + x] = reconY[(oy + y) * 64 + ox + x];
                transforms::invTxfm2dAddHb32x32(ldq, lblk, 32, lblk, 32,
                                                lumaTxType, bd);
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        reconY[(oy + y) * 64 + ox + x] = lblk[y * 32 + x];
            }
        }
        // Chroma TX_32X32 TUs (four per 64x64 4:4:4 plane, two per 32x64
        // 4:2:2 plane), zero-MV prediction already in recon. P3-6g: the inter
        // chroma transform type follows the luma transform type at the chroma
        // TU's origin (av1_get_tx_type: the luma TU at (tx << ss_x, ty <<
        // ss_y)): 4:4:4 TUs map 1:1 to luma TU0..TU3; the 4:2:2 chroma TU at
        // (0,32) maps to luma TU2 at (0,32).
        const entropy::BlockSize cbs =
            chroma444 ? entropy::BLOCK_64X64 : entropy::BLOCK_32X64;
        const int planeMiCols = cw / 4, planeMiRows = ch / 4;
        const int ssx = chroma444 ? 0 : 1;
        for (int comp = 0; comp < 2; ++comp) {
            const std::uint16_t* csrc = comp ? srcV : srcU;
            std::uint16_t* crecon = comp ? reconV : reconU;
            entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
            for (int ty = 0; ty < ch; ty += 32)
                for (int tx = 0; tx < cw; tx += 32) {
                    const int lx = tx << ssx;
                    const int lumaTi = (ty / 32) * 2 + (lx / 32);
                    const transforms::TxType uvTxType =
                        searched ? static_cast<transforms::TxType>(
                                       searchedDecision->tx_type[lumaTi])
                                 : transforms::TxType::DCT_DCT;
                    std::int16_t cres[1024] = {0};
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            cres[y * 32 + x] = static_cast<std::int16_t>(
                                csrc[(ty + y) * cw + tx + x] -
                                crecon[(ty + y) * cw + tx + x]);
                    transforms::TxfmParamHb ctp{};
                    ctp.txType = uvTxType;
                    ctp.txSize = transforms::TxSize::TX_32X32;
                    ctp.lossless = 0;
                    ctp.bd = bd;
                    ctp.isHbd = 1;
                    ctp.eob = 0;
                    std::int32_t ccoeff[1024] = {0}, cqc[1024] = {0}, cdq[1024] = {0};
                    transforms::highbdFwdTxfmHb(cres, ccoeff, 32, ctp);
                    std::uint16_t ceob = 0;
                    transforms::quantizeFpHb(ccoeff, qt, scan32, 1024, 1, cqc, cdq, &ceob);
                    entropy::writeBlockCoeffs(w, fc, cna, cqc, scan32,
                                              entropy::TX_32X32, cbs, ceob, ty / 4,
                                              tx / 4, 1, entropy::DC_PRED,
                                              entropy::COMPONENT_CHROMA,
                                              static_cast<entropy::TxType>(uvTxType), qindex,
                                              0, planeMiCols, planeMiRows);
                    std::uint16_t cblk[1024];
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            cblk[y * 32 + x] = crecon[(ty + y) * cw + tx + x];
                    transforms::invTxfm2dAddHb32x32(cdq, cblk, 32, cblk, 32,
                                                    uvTxType, bd);
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x)
                            crecon[(ty + y) * cw + tx + x] = cblk[y * 32 + x];
                }
        }
    }
    entropy::odEcStopEncode(w);
    interCdfEndCarryFrame();
}

void encodeFrameInterHbd10Q(
    const std::uint16_t* srcY, const std::uint16_t* srcU, const std::uint16_t* srcV,
    const std::uint16_t* refY, std::uint32_t refStrideY,
    const std::uint16_t* refU, std::uint32_t refStrideU,
    const std::uint16_t* refV, std::uint32_t refStrideV,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, cl::InterPredictionFn interPredictionFn,
    const cl::ClBlk* searchedDecision, bool keepCdfState, bool monochrome,
    const KeyframeRestorationState* rst, int bitDepth, int gmBorder,
    int switchableInterp, int frameGmWmtype) {
    (void)encodeHbd10InterLeaf(srcY, srcU, srcV, refY, refStrideY, refU, refStrideU,
                                refV, refStrideV, reconY, reconU, reconV, qindex, w, fc,
                                naY, naU, naV, interPredictionFn, searchedDecision,
                                keepCdfState, monochrome, rst, bitDepth, gmBorder,
                                switchableInterp, frameGmWmtype);
}

void encodeFrameInterQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                       const pixels::Plane& srcV, const pixels::Plane& refY,
                       const pixels::Plane& refU, const pixels::Plane& refV,
                       pixels::Plane& reconY, pixels::Plane& reconU, pixels::Plane& reconV,
                       std::int32_t* coeffsY, std::int32_t* coeffsU, std::int32_t* coeffsV,
                       std::uint16_t* eobsY, std::uint16_t* eobsU, std::uint16_t* eobsV,
                       std::int32_t qindex, entropy::AomWriter* w,
                       entropy::EcFrameContext* fc, entropy::DcSignLevelCoeffNa* naY,
                       entropy::DcSignLevelCoeffNa* naU, entropy::DcSignLevelCoeffNa* naV,
                       cl::InterPredictionFn interPredictionFn, int lumaB,
                       const cl::ClBlk* searchedDecision, const cl::ClBlk* searchedGrid,
                       std::uint8_t searchedAllowHighPrecisionMv,
                       const pixels::Plane* ref1Y, const pixels::Plane* ref1U,
                       const pixels::Plane* ref1V,
                       const InterSearchedMultiRefPlan* searchedMultiRef, int motionModeLevel,
                      int ifsLevel, int interintraLevel, bool keepCdfState,
                       const KeyframeRestorationState* rst, bool monochrome, int gmBorder,
                       int switchableInterp, int frameGmWmtype) {
    // a4b/a4c scope: 64x64 4:2:0 8-bit; lumaB 64 = the single 64x64 leaf
    // (a4b), lumaB 32 = the 2x2 grid of 32x32 leaves (a4c). The 4:4:4 carrier
    // remains out of scope.
    assert(lumaB == 64 || lumaB == 32);
    // P2-10b: the searched-decision form is the single 64x64 leaf only.
    // P2-11b: the searched grid form is the 2x2 32x32 cell only.
    assert(searchedDecision == nullptr || lumaB == 64);
    assert(searchedGrid == nullptr || lumaB == 32);
    assert(searchedMultiRef == nullptr || lumaB == 64);
    assert(searchedMultiRef == nullptr || searchedDecision == nullptr);
    // P2-13: the motion-mode emission wall is the searched 2x2 grid cell only.
    assert(motionModeLevel == 0 || (lumaB == 32 && searchedGrid != nullptr));
    // P2-15: IFS emission is the searched 2x2 grid cell only (the switchable
    // frame-header field + the per-leaf write_mb_interp_filter symbols).
    assert(ifsLevel == 0 || (lumaB == 32 && searchedGrid != nullptr && motionModeLevel == 0));
    // P2-15b: inter-intra emission is the searched 2x2 grid cell only; the
    // enabled cell carries the per-leaf writeInterIntraBlock symbols.
    assert(interintraLevel == 0 || (lumaB == 32 && searchedGrid != nullptr && motionModeLevel == 0));
    // P4-12p: the GM warp-window form (gmBorder > 0) is the single 64x64
    // searched leaf only. The caller passes the tile planes padded by at least
    // gmBorder: refY/refU/refV and reconY/reconU/reconV point at the tile
    // origin, and the prediction runs against the padded window starting
    // gmBorder pixels before the tile (luma units), with the block placed at
    // window origin (gmBorder, gmBorder) and the chroma window origin at
    // (gmBorder/2, gmBorder/2). The decided leaf's wm[0] then carries the GM
    // model in window coordinates so a ROTZOOM/AFFINE GLOBALMV block predicts
    // through the warp; translational blocks read the same pixels as before.
    assert(gmBorder == 0 || (lumaB == 64 && searchedDecision != nullptr && motionModeLevel == 0 &&
                             ifsLevel == 0 && interintraLevel == 0 && (gmBorder % 2) == 0));
    assert(srcY.width() == 64 && srcY.height() == 64);
    assert(srcU.width() == 32 && srcU.height() == 32);
    assert(srcV.width() == 32 && srcV.height() == 32);
    assert(refY.width() == 64 && refY.height() == 64);
    assert(refU.width() == 32 && refU.height() == 32);
    assert(refV.width() == 32 && refV.height() == 32);
    assert(reconY.width() == 64 && reconY.height() == 64);
    assert(reconU.width() == 32 && reconU.height() == 32);
    assert(reconV.width() == 32 && reconV.height() == 32);
    assert(interPredictionFn != nullptr);

    if (w && fc) {
        // frame 1 starts from the default CDFs: primary_ref_frame = NONE,
        // refresh_frame_context = DISABLED (design section 2.2; decoder
        // aom decodeframe.c:5138, :5326). Same init shape as encodeFrameChromaQ.
        // P4-6 F1: keepCdfState keeps the caller's carried CDF state (the
        // primary-ref slot's saved context: primary_ref_frame = 0 selects
        // LAST, which the previous frame refreshed with refresh_frame_context
        // = BACKWARD); the tile then adapts from and updates that state in
        // place. false keeps the pre-F1 default-init shape byte-identical.
        if (!keepCdfState) entropy::initDefaultEcFrameContext(fc, qindex);
        // P4-6 F1: the inter families (InterFc, own carrier in
        // inter_emission.cpp) follow the same carried-CDF contract.
        interCdfBeginFrame(keepCdfState ? 1 : 0);
        entropy::odEcEncReset(&w->ec);
        w->allow_update_cdf = 1;  // THE COUPLING (BSF4-fix)
        w->pos = 0;
    }
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t lscan[1024], uscan[1024];
    transforms::defaultScan32x32(lscan);  // TX_64X64 token scan / TX_32X32 scan = 32x32 grid
    if (lumaB == 64) transforms::defaultScan32x32(uscan);
    else transforms::defaultScan16x16(uscan);
    std::int16_t lscan4[16];
    transforms::defaultScan4x4(lscan4);

    if (lumaB == 64) {
    // ---- the forced inter prediction through the wall callable ----
    // The wall args are built by cl::buildInterPredictionArgs (a3c1 contract):
    // true frame dims 64x64, sb 64, U/V refs at their own strides, 4:2:0, mb
    // edges for the 64x64 leaf at (0,0) = (0,0,0,0). The forced decision rides
    // the block-mode carrier: LAST, NEARESTMV, MV=(0,0), EIGHTTAP_REGULAR,
    // skip=0, SIMPLE_TRANSLATION, use_intrabc=0, tx_depth=0.
    cl::ClPcs pcs{};
    pcs.aligned_width = 64 + 2 * gmBorder;
    pcs.aligned_height = 64 + 2 * gmBorder;
    pcs.sb_size = 64;
    cl::ClEdCtx ed{};
    ed.bsize = entropy::BLOCK_64X64;
    ed.bwidth = 64;
    ed.bheight = 64;
    ed.bwidth_uv = 32;
    ed.bheight_uv = 32;
    ed.sq_size = 64;
    ed.blk_org_x = 0;
    ed.blk_org_y = 0;
    cl::ClBlk blk{};
    blk.block_mi.mode = l16_rdo::NEARESTMV;
    blk.block_mi.ref_frame[0] = 1;   // LAST_FRAME (definitions.h:1360)
    blk.block_mi.ref_frame[1] = -1;  // NONE_FRAME (definitions.h:1358)
    blk.block_mi.mv[0][0] = 0;
    blk.block_mi.mv[0][1] = 0;
    blk.block_mi.interp_filters = 0;  // EIGHTTAP_REGULAR pack
    blk.block_mi.motion_mode = 0;     // SIMPLE_TRANSLATION
    blk.block_mi.skip = 0;
    blk.block_mi.skip_mode = 0;
    blk.block_mi.use_intrabc = 0;
    blk.block_mi.tx_depth = 0;
    blk.qindex = static_cast<std::uint8_t>(qindex);
    // P2-10b: the searched decision replaces the forced leaf plan (mode, MV,
    // predmv, DRL, inter_mode_ctx); the prediction wall below reads the MV
    // back from blk.block_mi.mv[0], so the same carrier threads it.
    if (searchedDecision != nullptr) {
        blk = *searchedDecision;
        blk.qindex = static_cast<std::uint8_t>(qindex);
    }
    // P2-12b: the multi-reference searched plan replaces the forced / single-ref
    // leaf plan on the carrier (refs, both MVs, predmvs, DRL, compound fields).
    if (searchedMultiRef != nullptr) {
        const InterSearchedMultiRefPlan& p = *searchedMultiRef;
        blk = cl::ClBlk{};
        blk.block_mi.mode = (l16_rdo::PredictionMode)p.mode;
        blk.block_mi.ref_frame[0] = p.refFrame[0];
        blk.block_mi.ref_frame[1] = p.refFrame[1] > 0 ? p.refFrame[1] : -1;
        blk.block_mi.mv[0][0] = p.mv[0][0];
        blk.block_mi.mv[0][1] = p.mv[0][1];
        blk.block_mi.mv[1][0] = p.mv[1][0];
        blk.block_mi.mv[1][1] = p.mv[1][1];
        blk.predmv[0].x = p.predMv[0][0];
        blk.predmv[0].y = p.predMv[0][1];
        blk.predmv[1].x = p.predMv[1][0];
        blk.predmv[1].y = p.predMv[1][1];
        blk.drl_index = p.drlIndex;
        blk.block_mi.comp_group_idx = p.compGroupIdx;
        blk.block_mi.compound_idx = p.compoundIdx;
        blk.block_mi.interinter_type = p.interinterType;
        blk.block_mi.wedge_index = p.wedgeIndex;
        blk.block_mi.wedge_sign = p.wedgeSign;
        blk.block_mi.mask_type = p.maskType;
        blk.block_mi.interp_filters = 0;
        blk.block_mi.motion_mode = 0;
        blk.block_mi.skip = 0;
        blk.block_mi.skip_mode = 0;
        blk.block_mi.use_intrabc = 0;
        blk.block_mi.tx_depth = 0;
        blk.qindex = static_cast<std::uint8_t>(qindex);
    }
    // P4-3b: carried full-RD state for the single 64x64 leaf (A and C/C2
    // frame 1 through searchedDecision's ClBlk pointers; C/C2 frame 2 through
    // the multi-ref plan, whose carriers were copied from its decided blk).
    // All-null = the pre-P4-3b fixed recomputation chain.
    const std::int32_t* carryQY = nullptr;
    const std::int32_t* carryQU = nullptr;
    const std::int32_t* carryQV = nullptr;
    const std::int32_t* carryDY = nullptr;
    const std::int32_t* carryDU = nullptr;
    const std::int32_t* carryDV = nullptr;
    int carryEobY = 0, carryEobU = 0, carryEobV = 0, carrySkip = 0, carryTxDepth = 0;
    if (searchedDecision != nullptr && blk.coeff_tmp_y != nullptr &&
        blk.dq_tmp_y != nullptr) {
        carryQY = blk.coeff_tmp_y;
        carryQU = blk.coeff_tmp_u;
        carryQV = blk.coeff_tmp_v;
        carryDY = blk.dq_tmp_y;
        carryDU = blk.dq_tmp_u;
        carryDV = blk.dq_tmp_v;
        carryEobY = (int)blk.eob.y[0];
        carryEobU = (int)blk.eob.u[0];
        carryEobV = (int)blk.eob.v[0];
        carrySkip = blk.block_mi.skip ? 1 : 0;
        carryTxDepth = (int)blk.block_mi.tx_depth;
    }
    if (searchedMultiRef != nullptr && searchedMultiRef->carriedQuantY != nullptr &&
        searchedMultiRef->carriedDqY != nullptr) {
        carryQY = searchedMultiRef->carriedQuantY;
        carryQU = searchedMultiRef->carriedQuantU;
        carryQV = searchedMultiRef->carriedQuantV;
        carryDY = searchedMultiRef->carriedDqY;
        carryDU = searchedMultiRef->carriedDqU;
        carryDV = searchedMultiRef->carriedDqV;
        carryEobY = searchedMultiRef->carriedEobY;
        carryEobU = searchedMultiRef->carriedEobU;
        carryEobV = searchedMultiRef->carriedEobV;
        carrySkip = searchedMultiRef->carriedSkip;
        carryTxDepth = searchedMultiRef->carriedTxDepth;
    }
    const bool carriedState = carryQY != nullptr && carryDY != nullptr;
    // P4-6 F1: the single 64x64 leaf now also emits carried TX_32X32 (depth 1)
    // and TX_16X16 (depth 2) TU chains (the F1 full-RD search chose txDepth 1
    // for frame 2); pre-F1 single-leaf artifacts stay depth 0.
    assert(!carriedState || (carryTxDepth >= 0 && carryTxDepth <= 2));
    cl::InterCodingLoopCarrier carrier{};
    carrier.pcs = &pcs;
    carrier.ed = &ed;
    carrier.blk = &blk;
    carrier.bsize = entropy::BLOCK_64X64;
    carrier.blk_org_x = gmBorder;
    carrier.blk_org_y = gmBorder;
    // P4-12p: the tile recon planes keep their own padding (8 px); the
    // prediction is written at the recon tile origin while blk_org stays the
    // reference origin inside the padded window.
    carrier.dst_origin_x = 0;
    carrier.dst_origin_y = 0;
    carrier.dst_origin_set = (gmBorder > 0) ? 1 : 0;
    carrier.bwidth = 64;
    carrier.bheight = 64;
    carrier.bwidth_uv = 32;
    carrier.bheight_uv = 32;
    carrier.shape = 0;
    carrier.txb_itr = 0;
    carrier.coded_area_sb = 64;
    carrier.coded_area_sb_uv = 16;
    carrier.is_16bit = 0;
    carrier.bit_depth = 0;
    carrier.encoder_bit_depth = 8;
    carrier.has_uv = 1;
    carrier.sb_size = 64;
    carrier.ref_pic_l0 = (gmBorder > 0) ? &refY.at(-gmBorder, -gmBorder) : &refY.at(0, 0);
    carrier.ref_l0_stride = static_cast<std::uint32_t>(refY.stride());
    carrier.ref_pic_l1 = nullptr;
    carrier.ref_l1_stride = 0;
    carrier.ref_pic_u1 = nullptr;
    carrier.ref_u1_stride = 0;
    carrier.ref_pic_v1 = nullptr;
    carrier.ref_v1_stride = 0;
    if (ref1Y != nullptr) {
        carrier.ref_pic_l1 = &ref1Y->at(0, 0);
        carrier.ref_l1_stride = static_cast<std::uint32_t>(ref1Y->stride());
    }
    if (ref1U != nullptr) {
        carrier.ref_pic_u1 = &ref1U->at(0, 0);
        carrier.ref_u1_stride = static_cast<std::uint32_t>(ref1U->stride());
    }
    if (ref1V != nullptr) {
        carrier.ref_pic_v1 = &ref1V->at(0, 0);
        carrier.ref_v1_stride = static_cast<std::uint32_t>(ref1V->stride());
    }
    carrier.ref_pic_u = (gmBorder > 0) ? &refU.at(-(gmBorder >> 1), -(gmBorder >> 1)) : &refU.at(0, 0);
    carrier.ref_u_stride = static_cast<std::uint32_t>(refU.stride());
    carrier.ref_pic_v = (gmBorder > 0) ? &refV.at(-(gmBorder >> 1), -(gmBorder >> 1)) : &refV.at(0, 0);
    carrier.ref_v_stride = static_cast<std::uint32_t>(refV.stride());
    carrier.recon_y = &reconY.at(0, 0);
    carrier.recon_y_stride = static_cast<std::uint32_t>(reconY.stride());
    carrier.recon_u = &reconU.at(0, 0);
    carrier.recon_u_stride = static_cast<std::uint32_t>(reconU.stride());
    carrier.recon_v = &reconV.at(0, 0);
    carrier.recon_v_stride = static_cast<std::uint32_t>(reconV.stride());
    carrier.interPredictionFn = interPredictionFn;
    cl::InterPredictionArgs ia{};
    cl::buildInterPredictionArgs(carrier, ia);
    // the prediction writes frame-origin-relative dest: recon_* is the frame
    // base, the adapter/walk places the block at blk_org (0,0) and the 4:2:0
    // chroma at the ROUND_UV origin. The wall ignores the three NAs here.
    interPredictionFn(ed, ia, nullptr, nullptr, nullptr, &reconY.at(0, 0),
                      static_cast<std::uint32_t>(reconY.stride()), &reconU.at(0, 0),
                      static_cast<std::uint32_t>(reconU.stride()), &reconV.at(0, 0),
                      static_cast<std::uint32_t>(reconV.stride()));

    // ---- luma TX_64X64 chain (the compacted emission domain) ----
    // pred = the recon planes' current content (written by the prediction);
    // residual = src - pred; fwd64 -> top-left 32x32 compaction -> token
    // quantize (1024 positions) -> dq expanded to 64x64 for inv64 (FS2/FS5d).
    std::int32_t qcTok[1024] = {0};
    std::int32_t dqTok[1024] = {0};
    std::uint16_t eobTok = 0;
    if (qindex != 0) {
    if (carriedState) {
        // P4-3b: the full-RD TX_64X64 quant/dq are already in the compacted
        // 32x32 token domain (estimateTransformN2 repacks rows 1..31, the
        // scan is the 32x32 default, dq is the 32x32 raster); emit them as-is.
        if (carrySkip == 0) {
            eobTok = (std::uint16_t)carryEobY;
            for (int i = 0; i < 1024; ++i) {
                qcTok[i] = carryQY[i];
                dqTok[i] = carryDY[i];
            }
        }
    } else {
        std::int16_t lres[4096];
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                lres[y * 64 + x] =
                    static_cast<std::int16_t>(srcY.at(x, y) - reconY.at(x, y));
        std::int32_t cb[4096] = {0};
        transforms::fwdTxfm2d64x64(lres, cb, 64, transforms::TxType::DCT_DCT);
        std::int32_t cbTok[1024] = {0};
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) cbTok[r * 32 + c] = cb[r * 64 + c];
        transforms::quantizeFp64x64Token(cbTok, qt, lscan, qcTok, dqTok, &eobTok);
    }
    for (int i = 0; i < 1024; ++i) coeffsY[i] = qcTok[i];
    for (int i = 1024; i < 4096; ++i) coeffsY[i] = 0;
    eobsY[0] = eobTok;
    }

    // ---- U chain then V chain, TX_32X32 each (U BEFORE V) ----
    std::int32_t cQc[2][1024] = {{0}};
    std::int32_t cDq[2][1024] = {{0}};
    std::uint16_t cEob[2] = {0, 0};
    if (qindex != 0) {
    if (carriedState) {
        if (carrySkip == 0) {
            cEob[0] = (std::uint16_t)carryEobU;
            cEob[1] = (std::uint16_t)carryEobV;
            for (int i = 0; i < 1024; ++i) {
                cQc[0][i] = carryQU[i];
                cQc[1][i] = carryQV[i];
                cDq[0][i] = carryDU[i];
                cDq[1][i] = carryDV[i];
            }
        }
    } else
    for (int comp = 0; comp < 2; ++comp) {
        const pixels::Plane& csrc = comp ? srcV : srcU;
        pixels::Plane& crecon = comp ? reconV : reconU;
        std::int16_t cRes[1024];
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x)
                cRes[y * 32 + x] =
                    static_cast<std::int16_t>(csrc.at(x, y) - crecon.at(x, y));
        std::int32_t cCb[1024] = {0};
        transforms::fwdTxfm2d32x32(cRes, cCb, 32, transforms::TxType::DCT_DCT);
        transforms::quantizeFp32x32(cCb, qt, uscan, cQc[comp], cDq[comp], &cEob[comp]);
        std::int32_t* ccoeffs = comp ? coeffsV : coeffsU;
        for (int i = 0; i < 1024; ++i) ccoeffs[i] = cQc[comp][i];
        (comp ? eobsV : eobsU)[0] = cEob[comp];
    }
    }

    // ---- the decoder-order symbol block, then the three coefficient chains ----
    // Lossless blocks follow the same reference skip rule as lossy blocks
    // (mode_decision.c:3819: block_mi.skip = !block_has_coeff; the lossless
    // gate only forbids skipping a coded residual): carrySkip rides the symbol
    // writer and a lossless skip=1 block writes no WHT coefficients.
    if (w && fc) {
        // CDEF-4d R9: the restoration block of svt_aom_write_modes_sb
        // (entropy_coding.c:5440-:5463) runs per top-level SB BEFORE the
        // partition symbol. The single 64x64 leaf is one top-level SB, so the
        // hook fires once here. rst == nullptr keeps the walk byte-identical.
        if (rst != nullptr && lumaB == 64) {
            emitKeyframeRestorationSb(rst, fc, rst->miRow, rst->miCol,
                                      static_cast<int>(entropy::BLOCK_64X64),
                                      static_cast<int>(entropy::BLOCK_64X64), w);
        }
        // [partition NONE][skip=0][is_inter=1][single ref LAST][NEARESTMV]
        // through the landed l7 inter writers; no tx-type symbol at TX_64X64
        // (DCTONLY set) and none for chroma.
        // P2-10b: a searched decision emits the same block with its mode / DRL
        // / MV symbol (allow_high_precision_mv 1: the v4 header) instead.
        if (searchedMultiRef != nullptr) {
            // P4-3b: the carried skip flag rides the writer (0 for the
            // pre-P4-3b direct walk that builds the plan without carriers).
            writeSearchedInterMultiRefLeafSymbols(
                w, fc, *searchedMultiRef, carriedState ? carrySkip : 0);
        } else if (searchedDecision != nullptr) {
            // P4-12u: the single 64x64 searched leaf emits the per-leaf
            // write_mb_interp_filter symbol when the frame header signals
            // switchable interpolation filters; gmWmtype carries the frame
            // model of the LAST slot (1 = TRANSLATION, so a GLOBALMV leaf still
            // signals its filter; 0 = identity, where isInterpNeeded drops the
            // symbol for GLOBALMV leaves; 2 = ROTZOOM, warp leaves never signal).
            int gmWmtypeLeaf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
            gmWmtypeLeaf[1] = frameGmWmtype;
            writeSearchedInterLeafSymbols(
                w, fc, (int)blk.block_mi.mode, blk.block_mi.mv[0][0], blk.block_mi.mv[0][1],
                (std::int32_t)blk.predmv[0].x, (std::int32_t)blk.predmv[0].y, blk.drl_index,
                1 /* allow_high_precision_mv (v4 header) */, carriedState ? carrySkip : 0,
                switchableInterp != 0 ? 4 /* SWITCHABLE */ : 0,
                (std::uint32_t)blk.block_mi.interp_filters, gmWmtypeLeaf);
        } else {
            writeForcedInterLeafSymbols(w, fc);
        }
        if (qindex == 0) {
            if (carrySkip == 0) {
                for (int ty = 0; ty < 64; ty += 4)
                    for (int tx = 0; tx < 64; tx += 4)
                        emitLosslessInter4x4TU(srcY, reconY, tx, ty, ty / 4, tx / 4,
                                               entropy::BLOCK_64X64, entropy::COMPONENT_LUMA,
                                               naY, 16, 16, w, fc, qindex, lscan4);
                if (!monochrome) {
                    for (int comp = 0; comp < 2; ++comp) {
                        const pixels::Plane& csrc = comp ? srcV : srcU;
                        pixels::Plane& crecon = comp ? reconV : reconU;
                        entropy::DcSignLevelCoeffNa* cna = comp ? naV : naU;
                        for (int ty = 0; ty < 32; ty += 4)
                            for (int tx = 0; tx < 32; tx += 4)
                                emitLosslessInter4x4TU(csrc, crecon, tx, ty, ty / 4, tx / 4,
                                                       entropy::BLOCK_32X32,
                                                       entropy::COMPONENT_CHROMA, cna, 8, 8, w,
                                                       fc, qindex, lscan4);
                    }
                }
            }
            if (w) entropy::odEcStopEncode(w);
            if (keepCdfState) interCdfEndCarryFrame();
            return;
        }
        if (carriedState) {
            // P4-3b TX_MODE_SELECT block: tx-size symbol(s) on the single
            // 64x64 leaf (one txfm_partition symbol 0 for d0/skip=0; context
            // only for skip=1), then the carried chains (none when skip).
            writeSearchedInterLeafTxSize(w, entropy::BLOCK_64X64, carryTxDepth, carrySkip, 16,
                                         16);
            if (carrySkip == 0) {
                if (carryTxDepth == 0) {
                    entropy::writeBlockCoeffs(w, fc, naY, qcTok, lscan, entropy::TX_64X64,
                                              entropy::BLOCK_64X64, eobTok, 0, 0, 1,
                                              entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                              entropy::DCT_DCT, qindex);
                } else {
                    buildTxOrg();
                    const entropy::TxSize txSize =
                        entropy::txDepthToTxSize[carryTxDepth][entropy::BLOCK_64X64];
                    const int tuCount =
                        entropy::txBlocksPerDepth[entropy::BLOCK_64X64][carryTxDepth];
                    const int tuW = entropy::txSizeWide[txSize];
                    const int tuH = entropy::txSizeHigh[txSize];
                    std::int16_t lscanTu[1024];
                    if (txSize == entropy::TX_32X32)
                        transforms::defaultScan32x32(lscanTu);
                    else
                        transforms::defaultScan16x16(lscanTu);
                    int tuOffset = 0;
                    for (int ti = 0; ti < tuCount; ++ti) {
                        const int ox =
                            (int)txOrg[entropy::BLOCK_64X64][1][carryTxDepth][ti].x;
                        const int oy =
                            (int)txOrg[entropy::BLOCK_64X64][1][carryTxDepth][ti].y;
                        entropy::writeBlockCoeffs(
                            w, fc, naY, carryQY + tuOffset, lscanTu, txSize,
                            entropy::BLOCK_64X64, (int)blk.eob.y[ti], oy / 4, ox / 4, 1,
                            entropy::DC_PRED, entropy::COMPONENT_LUMA,
                            (entropy::TxType)blk.tx_type[ti], qindex, 1);
                        tuOffset += tuW * tuH;
                    }
                }
                if (!monochrome) {
                // P3-6d: for inter blocks the decoder derives the chroma
                // transform type from the luma tx type at the chroma TU's
                // origin (av1_get_tx_type: the luma TU0 type); the decision
                // carries it as blk.tx_type_uv (DCT_DCT for the DCT-only
                // paths). No chroma tx-type symbol is written (LUMA-only).
                const entropy::TxType uvTxType = (entropy::TxType)blk.tx_type_uv;
                entropy::writeBlockCoeffs(w, fc, naU, cQc[0], uscan, entropy::TX_32X32,
                                          entropy::BLOCK_32X32, cEob[0], 0, 0, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          uvTxType, qindex);
                entropy::writeBlockCoeffs(w, fc, naV, cQc[1], uscan, entropy::TX_32X32,
                                          entropy::BLOCK_32X32, cEob[1], 0, 0, 1,
                                          entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                          uvTxType, qindex);
                }
            }
        } else {
            entropy::writeBlockCoeffs(w, fc, naY, qcTok, lscan, entropy::TX_64X64,
                                      entropy::BLOCK_64X64, eobTok, 0, 0, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                      entropy::DCT_DCT, qindex);
            if (!monochrome) {
            entropy::writeBlockCoeffs(w, fc, naU, cQc[0], uscan, entropy::TX_32X32,
                                      entropy::BLOCK_32X32, cEob[0], 0, 0, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, qindex);
            entropy::writeBlockCoeffs(w, fc, naV, cQc[1], uscan, entropy::TX_32X32,
                                      entropy::BLOCK_32X32, cEob[1], 0, 0, 1,
                                      entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                      entropy::DCT_DCT, qindex);
            }
        }
    }

    // ---- inverse transform onto the prediction (recon = pred + inv(dq)) ----
    // P4-3b: a carried skip leaf leaves recon = prediction; otherwise the
    // carried dq is expanded 32x32 -> 64-stride for the luma TX_64X64 inverse
    // and added per chroma plane only when its EOB is non-zero.
    if (!(carriedState && carrySkip != 0)) {
        if (carriedState && carryTxDepth > 0) {
            buildTxOrg();
            const entropy::TxSize txSize =
                entropy::txDepthToTxSize[carryTxDepth][entropy::BLOCK_64X64];
            const int tuCount = entropy::txBlocksPerDepth[entropy::BLOCK_64X64][carryTxDepth];
            const int tuW = entropy::txSizeWide[txSize];
            const int tuH = entropy::txSizeHigh[txSize];
            int tuOffset = 0;
            for (int ti = 0; ti < tuCount; ++ti) {
                const int ox = (int)txOrg[entropy::BLOCK_64X64][1][carryTxDepth][ti].x;
                const int oy = (int)txOrg[entropy::BLOCK_64X64][1][carryTxDepth][ti].y;
                if (blk.eob.y[ti] > 0) {
                    if (txSize == entropy::TX_32X32)
                        transforms::invTxfm2dAdd32x32(
                            carryDY + tuOffset, &reconY.at(ox, oy),
                            static_cast<std::uint32_t>(reconY.stride()),
                            (transforms::TxType)blk.tx_type[ti]);
                    else
                        transforms::invTxfm2dAdd16x16(
                            carryDY + tuOffset, &reconY.at(ox, oy),
                            static_cast<std::uint32_t>(reconY.stride()),
                            (transforms::TxType)blk.tx_type[ti]);
                }
                tuOffset += tuW * tuH;
            }
        } else {
            std::int32_t dq64[4096] = {0};
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dqTok[r * 32 + c];
            transforms::invTxfm2dAdd64x64(dq64, &reconY.at(0, 0),
                                          static_cast<std::uint32_t>(reconY.stride()),
                                          transforms::TxType::DCT_DCT);
        }
        if (!monochrome) {
        for (int comp = 0; comp < 2; ++comp) {
            if (carriedState && cEob[comp] == 0) continue;
            pixels::Plane& crecon = comp ? reconV : reconU;
            // P3-6d: the chroma inverse transform follows blk.tx_type_uv
            // (the decoder's av1_get_tx_type derivation; IDTX when luma TU0
            // chose it, DCT_DCT otherwise).
            transforms::invTxfm2dAdd32x32(cDq[comp], &crecon.at(0, 0),
                                          static_cast<std::uint32_t>(crecon.stride()),
                                          (transforms::TxType)blk.tx_type_uv);
        }
        }
    }
    } else {
        // ---- M1-a4c: 2x2 of 32x32 inter leaves ---------------------------
        // docs/m1_a4c_design_2026-12-17.md sec 0-3. Decode-partition Z-order
        // TL, TR, BL, BR; root PARTITION_SPLIT at the 64x64 node + four
        // PARTITION_NONE at BLOCK_32X32 (ctx 8); extent-filled neighbor grid
        // -> mode_ctx 0/51/51/85 and single-ref ctx 1/2/2/2 (inter_emission
        // owns the running InterFc + partition state + carrier grids). Per
        // leaf the prediction is written through the wall callable at the
        // leaf origin (true mb edges for the 32x32 leaf at (px,py), UV 16x16
        // at the ROUND_UV origin), then luma TX_32X32 (inter tx-type symbol
        // is_inter=1; eset 3, AOM_CDF2(748)) and U then V TX_16X16 DCT_DCT.
        // Outputs are per raster leaf bidx: coeffsY[bidx*1024 + i],
        // coeffsU/V[bidx*256 + i], eobsY/U/V[bidx].
        for (int zi = 0; zi < 4; ++zi) {
            const int by = zi / 2, bx = zi % 2;  // Z-order of a 2x2 leaf grid
            const int bidx = by * 2 + bx;        // raster leaf index for outputs
            const int px = bx * 32, py = by * 32;
            const int miRow = py / 4, miCol = px / 4;
            const int uvX = ((px >> 3) << 3) >> 1;  // ROUND_UV >> 1 (4:2:0)
            const int uvY = ((py >> 3) << 3) >> 1;
            const int uvmiRow = uvY / 4, uvmiCol = uvX / 4;

            // 1. the forced inter prediction for this leaf through the wall
            // callable: true frame dims 64x64, sb 64, 4:2:0, per-leaf mb edges
            // (left -px*8, right (64-px-32)*8, top -py*8, bottom (64-py-32)*8),
            // block origin (px,py), 32x32 luma + 16x16 UV.
            cl::ClPcs pcs{};
            pcs.aligned_width = 64;
            pcs.aligned_height = 64;
            pcs.sb_size = 64;
            cl::ClEdCtx ed{};
            ed.bsize = entropy::BLOCK_32X32;
            ed.bwidth = 32;
            ed.bheight = 32;
            ed.bwidth_uv = 16;
            ed.bheight_uv = 16;
            ed.sq_size = 32;
            ed.blk_org_x = static_cast<std::uint16_t>(px);
            ed.blk_org_y = static_cast<std::uint16_t>(py);
            cl::ClBlk blk{};
            blk.block_mi.mode = l16_rdo::NEARESTMV;
            blk.block_mi.ref_frame[0] = 1;   // LAST_FRAME
            blk.block_mi.ref_frame[1] = -1;  // NONE_FRAME
            blk.block_mi.mv[0][0] = 0;
            blk.block_mi.mv[0][1] = 0;
            blk.block_mi.interp_filters = 0;  // EIGHTTAP_REGULAR pack
            blk.block_mi.motion_mode = 0;     // SIMPLE_TRANSLATION
            blk.block_mi.skip = 0;
            blk.block_mi.skip_mode = 0;
            blk.block_mi.use_intrabc = 0;
            blk.block_mi.tx_depth = 0;
            // P2-11b: the searched grid form replaces the forced defaults with
            // the decided leaf (mode, MV, predmv, DRL, mode ctx).
            if (searchedGrid != nullptr) blk = searchedGrid[zi];
            // P4-3b: a full-RD carried leaf (quant/dq pointers populated by
            // decideInterGrid2x2 with a caller-owned InterCarriedState) emits
            // the carried TX/skip/txType/EOB/coeff state and reconstructs from
            // the carried dequantized coefficients + this walk's prediction.
            const bool carriedState =
                searchedGrid != nullptr && blk.coeff_tmp_y != nullptr &&
                blk.dq_tmp_y != nullptr &&
                ((int)blk.block_mi.tx_depth == 0 || (int)blk.block_mi.tx_depth == 1);
            blk.qindex = static_cast<std::uint8_t>(qindex);
            cl::InterCodingLoopCarrier carrier{};
            carrier.pcs = &pcs;
            carrier.ed = &ed;
            carrier.blk = &blk;
            carrier.bsize = entropy::BLOCK_32X32;
            carrier.blk_org_x = static_cast<std::uint16_t>(px);
            carrier.blk_org_y = static_cast<std::uint16_t>(py);
            carrier.bwidth = 32;
            carrier.bheight = 32;
            carrier.bwidth_uv = 16;
            carrier.bheight_uv = 16;
            carrier.shape = 0;
            carrier.txb_itr = 0;
            carrier.coded_area_sb = 64;  // not consumed by the prediction wall
            carrier.coded_area_sb_uv = 16;
            carrier.is_16bit = 0;
            carrier.bit_depth = 0;
            carrier.encoder_bit_depth = 8;
            carrier.has_uv = 1;
            carrier.sb_size = 64;
            carrier.ref_pic_l0 = &refY.at(0, 0);
            carrier.ref_l0_stride = static_cast<std::uint32_t>(refY.stride());
            carrier.ref_pic_l1 = nullptr;
            carrier.ref_l1_stride = 0;
            carrier.ref_pic_u = &refU.at(0, 0);
            carrier.ref_u_stride = static_cast<std::uint32_t>(refU.stride());
            carrier.ref_pic_v = &refV.at(0, 0);
            carrier.ref_v_stride = static_cast<std::uint32_t>(refV.stride());
            carrier.recon_y = &reconY.at(0, 0);
            carrier.recon_y_stride = static_cast<std::uint32_t>(reconY.stride());
            carrier.recon_u = &reconU.at(0, 0);
            carrier.recon_u_stride = static_cast<std::uint32_t>(reconU.stride());
            carrier.recon_v = &reconV.at(0, 0);
            carrier.recon_v_stride = static_cast<std::uint32_t>(reconV.stride());
            carrier.interPredictionFn = interPredictionFn;
            cl::InterPredictionArgs ia{};
            cl::buildInterPredictionArgs(carrier, ia);
            // P2-13: the motion-mode emission wall (OBMC): the decided leaves
            // (searchedGrid) + the current Z-order index let the adapter fill
            // the neighbour grid exactly as the decoder's decoded leaves do.
            if (motionModeLevel != 0) {
                ia.motion_leaves = searchedGrid;
                ia.motion_leaf_index = zi;
                ia.motion_leaf_grid_side = 2;
                ia.motion_leaf_mi = 8;
                ia.motion_is_switchable = 1;
                ia.motion_allow_warped = (motionModeLevel == 2) ? 1 : 0;
            }
            // recon_* is the frame base; the adapter writes luma at blk_org
            // and chroma at the ROUND_UV origin (a3c4 contract).
            interPredictionFn(ed, ia, nullptr, nullptr, nullptr, &reconY.at(0, 0),
                              static_cast<std::uint32_t>(reconY.stride()), &reconU.at(0, 0),
                              static_cast<std::uint32_t>(reconU.stride()), &reconV.at(0, 0),
                              static_cast<std::uint32_t>(reconV.stride()));

            // 2. luma TX_32X32 chain: residual = src - prediction (the recon
            // plane's current content at this leaf).
            std::int16_t lres[1024];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    lres[y * 32 + x] = static_cast<std::int16_t>(
                        srcY.at(px + x, py + y) - reconY.at(px + x, py + y));
            std::int32_t lcb[1024] = {0};
            transforms::fwdTxfm2d32x32(lres, lcb, 32, transforms::TxType::DCT_DCT);
            std::int32_t lqc[1024] = {0}, ldq[1024] = {0};
            std::uint16_t leob = 0;
            transforms::quantizeFp32x32(lcb, qt, lscan, lqc, ldq, &leob);
            for (int i = 0; i < 1024; ++i) coeffsY[bidx * 1024 + i] = lqc[i];
            eobsY[bidx] = leob;

            // 3. U then V TX_16X16 chains (DCT_DCT derived; U BEFORE V)
            std::int32_t cQc[2][256] = {{0}};
            std::int32_t cDq[2][256] = {{0}};
            std::uint16_t cEob[2] = {0, 0};
            for (int comp = 0; comp < 2; ++comp) {
                const pixels::Plane& csrc = comp ? srcV : srcU;
                pixels::Plane& crecon = comp ? reconV : reconU;
                std::int16_t cRes[256];
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x)
                        cRes[y * 16 + x] = static_cast<std::int16_t>(
                            csrc.at(uvX + x, uvY + y) - crecon.at(uvX + x, uvY + y));
                std::int32_t cCb[256] = {0};
                transforms::fwdTxfm2d16x16(cRes, cCb, 16, transforms::TxType::DCT_DCT);
                transforms::quantizeFp16x16(cCb, qt, uscan, cQc[comp], cDq[comp], &cEob[comp]);
                std::int32_t* ccoeffs = comp ? coeffsV : coeffsU;
                for (int i = 0; i < 256; ++i) ccoeffs[bidx * 256 + i] = cQc[comp][i];
                (comp ? eobsV : eobsU)[bidx] = cEob[comp];
            }

            // P4-3b: the carried full-RD winner's quantized coefficients (flat
            // per-TU natural order: 1024 int32 luma, 256 per chroma plane) are
            // the outputs and the token source. eobsY[bidx] keeps the first
            // TU's EOB (the per-TU EOBs ride on the ClBlk).
            if (carriedState) {
                for (int i = 0; i < 1024; ++i) coeffsY[bidx * 1024 + i] = blk.coeff_tmp_y[i];
                eobsY[bidx] = (std::uint16_t)blk.eob.y[0];
                for (int comp = 0; comp < 2; ++comp) {
                    const std::int32_t* q = comp ? blk.coeff_tmp_v : blk.coeff_tmp_u;
                    std::int32_t* ccoeffs = comp ? coeffsV : coeffsU;
                    for (int i = 0; i < 256; ++i) ccoeffs[bidx * 256 + i] = q[i];
                    (comp ? eobsV : eobsU)[bidx] =
                        (std::uint16_t)(comp ? blk.eob.v[0] : blk.eob.u[0]);
                }
            }

            // 4. the decoder-order symbols: mode block (running InterFc +
            // partition state + neighbor grids in inter_emission), then the
            // three chains; is_inter=1 reaches the luma tx-type call so
            // TX_32X32 emits symbol 1 on inter_ext_tx_cdf[3][TX_32X32].
            if (w && fc) {
                if (searchedGrid != nullptr) {
                    // P2-11b: the decided mode/MV/DRL block.
                    InterSearchedLeafPlan plan{};
                    plan.mode = (int)blk.block_mi.mode;
                    plan.mvx = static_cast<std::int16_t>(blk.block_mi.mv[0][0]);
                    plan.mvy = static_cast<std::int16_t>(blk.block_mi.mv[0][1]);
                    plan.predMvx = blk.predmv[0].x;
                    plan.predMvy = blk.predmv[0].y;
                    plan.drlIndex = blk.drl_index;
                    // P4-3b: the full-RD skip flag is honored only on the
                    // carried path; the pre-P4-3b fixed-emission drivers keep
                    // skip=0 (their committed artifacts stay byte-identical).
                    plan.skip = (std::uint8_t)((carriedState && blk.block_mi.skip) ? 1 : 0);
                    plan.allowHighPrecisionMv = searchedAllowHighPrecisionMv;
                    plan.motionMode = (std::uint8_t)blk.block_mi.motion_mode;
                    plan.numProjRef = (std::uint8_t)blk.numProjRef;
                    plan.isMotionModeSwitchable = (motionModeLevel != 0) ? 1 : 0;
                    plan.allowWarpedMotion = (motionModeLevel == 2) ? 1 : 0;
                    // P2-15: IFS plan fields. interpolationFilter is the
                    // frame-header value (4 SWITCHABLE when ifsLevel != 0);
                    // the decided filter pack rides block_mi.interp_filters;
                    // the IFS cell has no global motion (identity gmWmtype).
                    plan.interpFilters = (std::uint32_t)blk.block_mi.interp_filters;
                    plan.interpolationFilter = (ifsLevel != 0)
                        ? (std::uint8_t)4  // InterpFilter SWITCHABLE (l7 inter_symbols.h)
                        : (std::uint8_t)0;  // EIGHTTAP_REGULAR
                    plan.enableDualFilter = 0;
                    for (int k = 0; k < 8; ++k) plan.gmWmtype[k] = 0;
                    // P2-15b: the inter-intra plan (TL cell: is_interintra_used on
                    // the decided block; other leaves carry 0); the SPS bit is
                    // the emission switch.
                    plan.isInterintraUsed = (std::uint8_t)(blk.block_mi.is_interintra_used ? 1 : 0);
                    plan.interintraMode = (std::uint8_t)blk.block_mi.interintra_mode;
                    plan.useWedgeInterintra = (std::uint8_t)(blk.block_mi.use_wedge_interintra ? 1 : 0);
                    plan.interintraWedgeIndex = (std::uint8_t)blk.block_mi.interintra_wedge_index;
                    plan.enableInterintraCompound = (interintraLevel != 0) ? 1 : 0;
                    writeSearchedInterGridLeaf(w, fc, zi, plan);
                } else {
                    writeForcedInterGridLeaf(w, fc, zi);
                }
                if (carriedState) {
                    // P4-3b: TX_MODE_SELECT tx-size/txfm-partition symbols,
                    // then the carried per-TU luma chains and the U/V chains.
                    // skip=1 leaves emit the context-only arm (no symbols) and
                    // no coefficient chains (write_modes_b :5382).
                    const int txDepth = (int)blk.block_mi.tx_depth;
                    writeSearchedInterGridLeafTxSize(w, zi, entropy::BLOCK_32X32, txDepth,
                                                     (int)blk.block_mi.skip);
                    if (blk.block_mi.skip == 0) {
                    buildTxOrg();
                    const entropy::TxSize txSize =
                        entropy::txDepthToTxSize[txDepth][entropy::BLOCK_32X32];
                    const int tuCount =
                        entropy::txBlocksPerDepth[entropy::BLOCK_32X32][txDepth];
                    const int tuW = entropy::txSizeWide[txSize];
                    const int tuH = entropy::txSizeHigh[txSize];
                    std::int16_t lscanTu[1024];
                    if (txSize == entropy::TX_32X32)
                        transforms::defaultScan32x32(lscanTu);
                    else
                        transforms::defaultScan16x16(lscanTu);
                    int tuOffset = 0;
                    for (int ti = 0; ti < tuCount; ++ti) {
                        const int ox = (int)txOrg[entropy::BLOCK_32X32][1][txDepth][ti].x;
                        const int oy = (int)txOrg[entropy::BLOCK_32X32][1][txDepth][ti].y;
                        entropy::writeBlockCoeffs(
                            w, fc, naY, blk.coeff_tmp_y + tuOffset, lscanTu, txSize,
                            entropy::BLOCK_32X32, (int)blk.eob.y[ti], miRow + oy / 4,
                            miCol + ox / 4, 1, entropy::DC_PRED, entropy::COMPONENT_LUMA,
                            (entropy::TxType)blk.tx_type[ti], qindex, 1);
                        tuOffset += tuW * tuH;
                    }
                    entropy::writeBlockCoeffs(
                        w, fc, naU, blk.coeff_tmp_u, uscan, entropy::TX_16X16,
                        entropy::BLOCK_16X16, (int)blk.eob.u[0], uvmiRow, uvmiCol, 1,
                        entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                        (entropy::TxType)blk.tx_type_uv, qindex, 1);
                    entropy::writeBlockCoeffs(
                        w, fc, naV, blk.coeff_tmp_v, uscan, entropy::TX_16X16,
                        entropy::BLOCK_16X16, (int)blk.eob.v[0], uvmiRow, uvmiCol, 1,
                        entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                        (entropy::TxType)blk.tx_type_uv, qindex, 1);
                    }
                } else {
                    entropy::writeBlockCoeffs(w, fc, naY, lqc, lscan, entropy::TX_32X32,
                                              entropy::BLOCK_32X32, leob, miRow, miCol, 1,
                                              entropy::DC_PRED, entropy::COMPONENT_LUMA,
                                              entropy::DCT_DCT, qindex, 1);
                    entropy::writeBlockCoeffs(w, fc, naU, cQc[0], uscan, entropy::TX_16X16,
                                              entropy::BLOCK_16X16, cEob[0], uvmiRow, uvmiCol, 1,
                                              entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                              entropy::DCT_DCT, qindex, 1);
                    entropy::writeBlockCoeffs(w, fc, naV, cQc[1], uscan, entropy::TX_16X16,
                                              entropy::BLOCK_16X16, cEob[1], uvmiRow, uvmiCol, 1,
                                              entropy::DC_PRED, entropy::COMPONENT_CHROMA,
                                              entropy::DCT_DCT, qindex, 1);
                }
            }

            // 5. inverse transforms onto the prediction at the leaf origin.
            if (carriedState) {
                // P4-3b: recon = the walk's decoder-conformant prediction +
                // the carried dequantized coefficients (the decoder's path).
                // skip leaves add nothing (recon = prediction).
                if (blk.block_mi.skip == 0) {
                    const int txDepth = (int)blk.block_mi.tx_depth;
                    const entropy::TxSize txSize =
                        entropy::txDepthToTxSize[txDepth][entropy::BLOCK_32X32];
                    const int tuCount =
                        entropy::txBlocksPerDepth[entropy::BLOCK_32X32][txDepth];
                    const int tuW = entropy::txSizeWide[txSize];
                    const int tuH = entropy::txSizeHigh[txSize];
                    int tuOffset = 0;
                    for (int ti = 0; ti < tuCount; ++ti) {
                        const int ox = (int)txOrg[entropy::BLOCK_32X32][1][txDepth][ti].x;
                        const int oy = (int)txOrg[entropy::BLOCK_32X32][1][txDepth][ti].y;
                        if (blk.eob.y[ti] > 0) {
                            if (txSize == entropy::TX_32X32)
                                transforms::invTxfm2dAdd32x32(
                                    blk.dq_tmp_y + tuOffset, &reconY.at(px + ox, py + oy),
                                    static_cast<std::uint32_t>(reconY.stride()),
                                    transforms::TxType::DCT_DCT);
                            else
                                transforms::invTxfm2dAdd16x16(
                                    blk.dq_tmp_y + tuOffset, &reconY.at(px + ox, py + oy),
                                    static_cast<std::uint32_t>(reconY.stride()),
                                    transforms::TxType::DCT_DCT);
                        }
                        tuOffset += tuW * tuH;
                    }
                    for (int comp = 0; comp < 2; ++comp) {
                        pixels::Plane& crecon = comp ? reconV : reconU;
                        const std::int32_t* dq = comp ? blk.dq_tmp_v : blk.dq_tmp_u;
                        const int eob = comp ? (int)blk.eob.v[0] : (int)blk.eob.u[0];
                        if (eob > 0)
                            transforms::invTxfm2dAdd16x16(
                                dq, &crecon.at(uvX, uvY),
                                static_cast<std::uint32_t>(crecon.stride()),
                                transforms::TxType::DCT_DCT);
                    }
                }
            } else {
                transforms::invTxfm2dAdd32x32(ldq, &reconY.at(px, py),
                                              static_cast<std::uint32_t>(reconY.stride()),
                                              transforms::TxType::DCT_DCT);
                for (int comp = 0; comp < 2; ++comp) {
                    pixels::Plane& crecon = comp ? reconV : reconU;
                    transforms::invTxfm2dAdd16x16(cDq[comp], &crecon.at(uvX, uvY),
                                                  static_cast<std::uint32_t>(crecon.stride()),
                                                  transforms::TxType::DCT_DCT);
                }
            }
        }
    }
    if (w) entropy::odEcStopEncode(w);
    if (w && keepCdfState) interCdfEndCarryFrame();
}

void encodeFrameReconChroma16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                 intra::UvPredictionMode mode, int angleDelta, transforms::TxType txType) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};  // above[B..2B-1] = REAL recon top-right (M1: row above fully reconstructed)
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictorsUv(pred, 16, mode, angleDelta, 16, 16, aboveLeft, above,
                                          nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx);

            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, txType);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(cb, blk, 16, txType);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
}

void encodeFrameAutoChroma16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                std::uint8_t* modes, transforms::TxType txType) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            // neighbor modes are UV modes (numerically the folded luma
            // values); the chroma smooth check (svt_aom_is_smooth on
            // uv_mode, intra_prediction.c:139-140) is numerically the luma
            // smooth set because UV_SMOOTH_* folds to SMOOTH_*.
            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) srcBlk[y * 16 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockModeUv16x16(srcBlk, above, nTopPx, nTopRightPx, left,
                                                          nLeftPx, nBottomLeftPx, aboveLeft, nctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictorsUv(pred, 16, static_cast<intra::UvPredictionMode>(d.mode), 0,
                                          16, 16, aboveLeft, above, nTopPx, nTopRightPx, left,
                                          nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, txType);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(cb, blk, 16, txType);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
}

void encodeFrameReconChroma16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                  intra::UvPredictionMode mode, int angleDelta, std::int32_t qindex,
                                  transforms::TxType txType) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[256];
    transforms::defaultScan16x16(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictorsUv(pred, 16, mode, angleDelta, 16, 16, aboveLeft, above,
                                          nTopPx, nTopRightPx, left, nLeftPx, nBottomLeftPx);
            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, txType);
            std::int32_t qc[256] = {0};
            std::int32_t dq[256] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp16x16(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(dq, blk, 16, txType);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
}

void encodeFrameAutoChroma16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                 std::uint8_t* modes, std::int32_t qindex, transforms::TxType txType) {
    const int gridW = src.width() / 16;
    const int gridH = src.height() / 16;
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    std::int16_t scan[256];
    transforms::defaultScan16x16(scan);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16;
            const int py = by * 16;
            const bool hasTop = by > 0;
            const bool hasLeft = bx > 0;
            const bool hasAboveLeft = hasTop && hasLeft;
            const int nTopPx = hasTop ? 16 : 0;
            const int nLeftPx = hasLeft ? 16 : 0;
            const int nTopRightPx = (hasTop && bx + 1 < gridW) ? 16 : 0;
            const int nBottomLeftPx = 0;

            std::uint8_t above[32] = {0};
            std::uint8_t left[32] = {0};
            if (hasTop) {
                for (int i = 0; i < 16 + nTopRightPx; ++i) above[i] = recon.at(px + i, py - 1);
            }
            if (hasLeft) {
                for (int i = 0; i < 16; ++i) left[i] = recon.at(px - 1, py + i);
            }
            const std::uint8_t aboveLeft =
                hasAboveLeft ? recon.at(px - 1, py - 1) : static_cast<std::uint8_t>(0);

            intra::NeighborContext nctx;
            nctx.aboveMode = hasTop
                                 ? static_cast<intra::PredictionMode>(modes[(by - 1) * gridW + bx])
                                 : intra::DC_PRED;
            nctx.leftMode = hasLeft
                                ? static_cast<intra::PredictionMode>(modes[by * gridW + bx - 1])
                                : intra::DC_PRED;

            std::uint8_t srcBlk[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) srcBlk[y * 16 + x] = src.at(px + x, py + y);

            const ModeDecision d = decideBlockModeUv16x16(srcBlk, above, nTopPx, nTopRightPx, left,
                                                          nLeftPx, nBottomLeftPx, aboveLeft, nctx);
            modes[by * gridW + bx] = static_cast<std::uint8_t>(d.mode);

            std::uint8_t pred[256] = {0};
            intra::buildIntraPredictorsUv(pred, 16, static_cast<intra::UvPredictionMode>(d.mode), 0,
                                          16, 16, aboveLeft, above, nTopPx, nTopRightPx, left,
                                          nLeftPx, nBottomLeftPx, nctx);
            std::int16_t residual[256] = {0};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    residual[y * 16 + x] =
                        static_cast<std::int16_t>(src.at(px + x, py + y) - pred[y * 16 + x]);

            std::int32_t cb[256] = {0};
            transforms::fwdTxfm2d16x16(residual, cb, 16, txType);
            std::int32_t qc[256] = {0};
            std::int32_t dq[256] = {0};
            std::uint16_t eob = 0;
            transforms::quantizeFp16x16(cb, qt, scan, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];

            std::uint8_t blk[256] = {0};
            for (int i = 0; i < 256; ++i) blk[i] = pred[i];
            transforms::invTxfm2dAdd16x16(dq, blk, 16, txType);
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) recon.at(px + x, py + y) = blk[y * 16 + x];
        }
    }
}

int bottomLeftPx(int bIdx, int by, int bx, int grid, const int* zPos, int blockPx) {
    if (bx <= 0 || by + 1 >= grid) return 0;
    const int blIdx = (by + 1) * grid + (bx - 1);
    return zPos[blIdx] < zPos[bIdx] ? blockPx : 0;
}

// RT21: the above-right twin, the mirror of the rule above. The structural
// conjuncts live in the guards exactly as in bottomLeftPx; the Z-order
// comparison is the availability fact the structural-only gather at
// encodeFrameChromaQ's builder site was missing (the gather read the
// zero-initialised recon whenever the owner leaf walked later).
int topRightPx(int bIdx, int by, int bx, int grid, const int* zPos, int blockPx) {
    if (bx + 1 >= grid || by <= 0) return 0;
    const int trIdx = (by - 1) * grid + (bx + 1);
    return zPos[trIdx] < zPos[bIdx] ? blockPx : 0;
}

}  // namespace pipeline
