// l16_rdo P3-1: the rd_cost.c full-RD cost surface.
//
// First additive P3 slice (docs/p3_full_rd_design_2026-12-17.md): the tx-size
// bits family (rd_cost.c:1591-1816) and the full-RD cost composition
// (svt_aom_full_cost_pd0 :1330-1343, svt_aom_full_cost :1349-1470), ported
// verbatim through the landed rate_est.h primitives (blocksizeToTxsize,
// ebSubTxSizeMap, maxBlockWide/High, txfmPartitionUpdate/Context,
// setTxfmCtxs, blockSignalsTxsize, getVartxMaxTxsize, getSqrTxSize,
// txSizeToDepth, the KF/QTX tables).
//
// The compiled-SVT oracle for this surface is tools/golden_gen/golden_p3rd
// (expected_p3rd.txt), replayed by tests/test_p3_1_full_cost.cpp. The oracle
// is a separate generator from G2 because the P3-1 bodies need the reference
// TX domain (TX_SIZES 5, MAX_TX_CATS 4, TXFM_PARTITION_CONTEXTS 21); see
// p3rd_shims.h and the P3-1 commit message.
//
// What is deliberately NOT here yet (named follow-ups in the design doc):
//   - svt_aom_product_full_mode_decision (P3-5),
//   - full_loop_core and the TX search (P3-4/P3-6),
//   - the real default tx_size_cdf / txfm_partition_cdf fill for the TX
//     update path (l7 owns no such tables yet; allowUpdateCdf = 0 on the
//     full-cost path, the update cells are P3-7).
#pragma once

#include <cstdint>

#include "inter_ctx.h"
#include "rate_est.h"
// P3-4: the COMPONENT_TYPE constants and the quantize/inverse-quantize driver
// live in full_loop.h (full_loop.c:674-681 / :1519); include it here so both
// headers can be consumed in one translation unit without redefinition.
#include "full_loop.h"

namespace l16_rdo {

// TxMode (definitions.h:1008-1013): the reference enum order.
constexpr std::int32_t kTxModeLargest = 0;
constexpr std::int32_t kTxModeSelect = 1;

// DIST_TOTAL / DIST_CALC_TOTAL (definitions.h): the full-cost distortion
// arrays are y/cb/cr_distortion[2][2], [DIST_SSD|DIST_SSIM][0|1] where the
// second index is the non-skip (0) / skip-style (1) prediction.
constexpr std::int32_t kDistSsd = 0;
constexpr std::int32_t kDistSsim = 1;

// ModeDecisionCandidate + ModeDecisionCandidateBuffer window: exactly the
// fields the P3-1 cost bodies read or write. The full-cost skip/skip_mode
// adoption clears transform types, quant_dc and eob, so those are carried.
struct FullCostCand {
    std::int32_t mode;              // block_mi.mode (PredictionMode)
    std::int32_t txDepth;           // block_mi.tx_depth
    std::int32_t refFrame[2];       // block_mi.ref_frame[]
    std::uint8_t useIntrabc;        // block_mi.use_intrabc
    std::uint8_t skipMode;          // block_mi.skip_mode
    std::uint8_t skipModeAllowed;   // cand->skip_mode_allowed
    std::int32_t transformType[16]; // cand->transform_type[MAX_TXB_COUNT]
    std::int32_t transformTypeUv;   // cand->transform_type_uv
    std::uint64_t fastLumaRate;
    std::uint64_t fastChromaRate;
    std::uint8_t blockHasCoeff;
    std::uint16_t yHasCoeff;
    std::uint8_t uHasCoeff;
    std::uint8_t vHasCoeff;
    std::uint16_t cntNzCoeff;
    std::uint8_t quantDcY[16];
    std::uint8_t quantDcU[4];
    std::uint8_t quantDcV[4];
    std::uint16_t eobY[16];
    std::uint16_t eobU[4];
    std::uint16_t eobV[4];
};

// The ModeDecisionContext / PictureControlSet / BlkStruct / BlockGeom /
// MacroBlockD walls of the cost surface, threaded as one carrier.
struct FullCostCtx {
    const MdRateEstimationContext* me;  // ctx->md_rate_est_ctx
    std::int32_t txMode;                // pcs->ppcs->frm_hdr.tx_mode
    std::int32_t skipCoeffCtx;          // ctx->skip_coeff_ctx
    std::int32_t skipModeCtx;           // ctx->skip_mode_ctx
    std::int32_t tuneSsimLevel;         // ctx->tune_ssim_level
    std::uint8_t shutFastRate;          // ctx->shut_fast_rate
    std::uint8_t blkSkipDecision;       // ctx->blk_skip_decision
    // The tx-size context carrier (read only when txMode == kTxModeSelect and
    // !shutFastRate, i.e. from getTxSizeBits).
    std::int32_t bsize;                 // ctx->blk_geom->bsize
    std::int32_t bwidth;                // ctx->blk_geom->bwidth
    std::int32_t bheight;               // ctx->blk_geom->bheight
    std::int32_t blkOrgX;               // ctx->blk_org_x
    std::int32_t blkOrgY;               // ctx->blk_org_y
    std::int32_t upAvailable;           // xd->up_available
    std::int32_t leftAvailable;         // xd->left_available
    std::int32_t aboveBsize;            // xd->above_mbmi->bsize
    std::int32_t leftBsize;             // xd->left_mbmi->bsize
    std::int32_t aboveInter;            // is_inter_block(xd->above_mbmi)
    std::int32_t leftInter;             // is_inter_block(xd->left_mbmi)
    std::int32_t mbToRightEdge;         // xd->mb_to_right_edge
    std::int32_t mbToBottomEdge;        // xd->mb_to_bottom_edge
    // svt_aom_get_tx_size_bits: svt_aom_na_top_ptr_pu(txfm_context_array,
    // blk_org_x) / svt_aom_na_left_ptr_pu(txfm_context_array, blk_org_y).
    const std::uint8_t* txfmAbovePtr;
    const std::uint8_t* txfmLeftPtr;
    // ctx->above_txfm_context / ctx->left_txfm_context (the wrapper copies
    // into these and the tx-size bits update them; caller owns >= 16 bytes).
    std::uint8_t* aboveTxfmCtx;
    std::uint8_t* leftTxfmCtx;
};

// The full-cost outputs (cand_bf->full_cost / total_rate / full_dist /
// full_cost_ssim in the reference).
struct FullCostOut {
    std::uint64_t fullCost;
    std::uint64_t totalRate;
    std::uint32_t fullDist;
    std::uint64_t fullCostSsim;
};

// Input window for svt_aom_tx_size_bits (rd_cost.c:1749-1778) and the
// standalone tx-size helpers. txSize is the TxShape order.
struct TxSizeBitsInput {
    std::int32_t bsize;
    std::int32_t txMode;
    std::int32_t txSize;
    std::int32_t txDepth;      // mbmi->block_mi.tx_depth
    std::uint8_t skip;
    std::int32_t refFrame0;    // mbmi->block_mi.ref_frame[0]
    std::uint8_t useIntrabc;
    std::int32_t upAvailable;
    std::int32_t leftAvailable;
    std::int32_t aboveBsize;
    std::int32_t leftBsize;
    std::int32_t aboveInter;
    std::int32_t leftInter;
    std::int32_t mbToRightEdge;
    std::int32_t mbToBottomEdge;
    std::uint8_t* aboveTxfmCtx;
    std::uint8_t* leftTxfmCtx;
};

// get_tx_size_context (rd_cost.c:1686-1720). Flat-threaded MacroBlockD wall.
std::int32_t getTxSizeContext(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx,
                              BlockSize bsize, BlockSize aboveBsize, bool aboveInter, BlockSize leftBsize,
                              bool leftInter, bool upAvailable, bool leftAvailable);

// cost_tx_size_vartx (rd_cost.c:1591-1649).
std::uint64_t costTxSizeVartx(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx, BlockSize bsize,
                              std::int32_t txDepth, std::int32_t txSize, std::int32_t depth,
                              std::int32_t blkRow, std::int32_t blkCol, std::int32_t mbToRightEdge,
                              std::int32_t mbToBottomEdge, const MdRateEstimationContext* me,
                              FcSyntaxCdfs* fcSyntax = nullptr, std::uint8_t allowUpdateCdf = 0);

// cost_selected_tx_size (rd_cost.c:1722-1745).
std::uint64_t costSelectedTxSize(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx,
                                 BlockSize bsize, BlockSize aboveBsize, bool aboveInter, BlockSize leftBsize,
                                 bool leftInter, bool upAvailable, bool leftAvailable, std::int32_t txSize,
                                 const MdRateEstimationContext* me, FcSyntaxCdfs* fcSyntax = nullptr,
                                 std::uint8_t allowUpdateCdf = 0);

// svt_aom_tx_size_bits (rd_cost.c:1749-1778). The pinned build's
// svt_av1_is_lossless_segment is false (CONFIG_ENABLE_LOSSLESS 0,
// EbConfigMacros.h:89), so the lossless gate folds to false; the CDF update
// arm is live through fcSyntax/allowUpdateCdf (the full-cost path passes 0).
std::uint64_t txSizeBits(const TxSizeBitsInput& in, const MdRateEstimationContext* me,
                         FcSyntaxCdfs* fcSyntax = nullptr, std::uint8_t allowUpdateCdf = 0);

// svt_aom_get_tx_size_bits (rd_cost.c:1782-1816): the candidate-buffer
// wrapper that copies the neighbour arrays, sets xd/mbmi, and calls
// tx_size_bits with allow_update_cdf = 0.
std::uint64_t getTxSizeBits(const FullCostCtx& ctx, const FullCostCand& cand, std::uint8_t txDepth,
                            bool blockHasCoeff);

// svt_aom_full_cost_pd0 (rd_cost.c:1330-1343): y-coeff-bits + skip_fac_bits
// [0][0] + partition_fac_bits[0][PARTITION_NONE].
std::uint64_t fullCostPd0(const FullCostCtx& ctx, std::uint64_t yDistortion, std::uint64_t lambda,
                          std::uint64_t yCoeffBits);

// svt_aom_full_cost (rd_cost.c:1349-1470): the full-RD cost composition.
// Mutates *cand (skip / skip_mode adoption clears transform types, quant_dc,
// eob, block_has_coeff, y/u/v_has_coeff, cnt_nz_coeff and tx_depth) and the
// y/cb/cr distortion arrays (slot [0] is overwritten from [1] on adoption),
// mirroring the reference.
void fullCost(const FullCostCtx& ctx, FullCostCand* cand, std::uint64_t lambda,
              std::uint64_t yDistortion[2][2], std::uint64_t cbDistortion[2][2],
              std::uint64_t crDistortion[2][2], std::uint64_t yCoeffBits, std::uint64_t cbCoeffBits,
              std::uint64_t crCoeffBits, FullCostOut* out);

// ---------------------------------------------------------------------------
// P3-2b: the coefficient-cost chain (rd_cost.c:84-474 + :1206-1328).
//   svt_aom_txb_estimate_coeff_bits_pd0 -> txbEstimateCoeffBitsPd0
//   svt_aom_txb_estimate_coeff_bits     -> txbEstimateCoeffBits
// over the landed rate_est.h chain (costCoeffsTxb, costSkipTxb,
// getEobCost, updateEobContext, transformTypeRateEstimation, txbInitLevels,
// getNzMapContexts, the scan orders and the levels/context scratches).
// ---------------------------------------------------------------------------
// COMPONENT_TYPE values (definitions.h:674-681), verbatim, are the
// full_loop.h kComponent* constants (included above).
// PlaneType values (definitions.h:685), verbatim.
constexpr std::int32_t kPlaneTypeY = 0;
constexpr std::int32_t kPlaneTypeUv = 1;
// MAX_TX_SQUARE (definitions.h:414) = 64*64; md_coeff_contexts bytes.
constexpr std::int32_t kMaxTxSquare = 4096;

// The ModeDecisionContext + candidate walls of the coefficient-cost chain,
// threaded as one carrier. levelsBuf is ctx->md_levels_buf (TX_PAD_2D bytes,
// zeroed by the caller as md_process.c:238 does); coeffContexts is
// ctx->md_coeff_contexts (kMaxTxSquare bytes).
struct TxbEstimateCtx {
    const MdRateEstimationContext* me;  // ctx->md_rate_est_ctx
    std::int32_t mdsSubresStep;         // ctx->mds_subres_step
    std::int32_t mdsFastCoeffEstLevel;  // ctx->mds_fast_coeff_est_level
    std::uint8_t* levelsBuf;            // ctx->md_levels_buf
    std::int8_t* coeffContexts;         // ctx->md_coeff_contexts
    std::int32_t lumaMode;              // cand->block_mi.mode
    std::int32_t filterIntraMode;       // cand->block_mi.filter_intra_mode
    bool isInter;                       // is_inter_mode(cand->block_mi.mode)
    bool reducedTxSet;                  // pcs->ppcs->frm_hdr.reduced_tx_set
    std::int16_t lumaTxbSkipCtx;        // ctx->luma_txb_skip_context
    std::int16_t cbTxbSkipCtx;          // ctx->cb_txb_skip_context
    std::int16_t crTxbSkipCtx;          // ctx->cr_txb_skip_context
    std::int16_t lumaDcSignCtx;         // ctx->luma_dc_sign_context
    std::int16_t cbDcSignCtx;           // ctx->cb_dc_sign_context
    std::int16_t crDcSignCtx;           // ctx->cr_dc_sign_context
    std::uint8_t allowUpdateCdf;        // allow_update_cdf
    FcTokenCdfs* fc;                    // token cdf update target (allowUpdateCdf)
    FcSyntaxCdfs* fcSyntax;             // tx-type cdf update target (allowUpdateCdf)
};

// EbPictureBufferDesc's three coefficient planes. The reference addresses a
// plane as (int32_t*)&buffer[origin * sizeof(int32_t)]; the same byte-buffer
// + int32-origin pair is carried here.
struct TxbCoeffBufs {
    const std::uint8_t* yBuffer;
    const std::uint8_t* uBuffer;
    const std::uint8_t* vBuffer;
};

// Inputs of svt_aom_txb_estimate_coeff_bits (rd_cost.c:1233-1328). origin
// indexes are the reference's txb_origin_index / txb_chroma_origin_index
// (the chroma origin is shared by Cb and Cr, as in the reference).
struct TxbEstimateIn {
    const TxbEstimateCtx* ctx;
    const TxbCoeffBufs* bufs;
    std::uint32_t yOrigin;
    std::uint32_t cbOrigin;
    std::uint32_t yEob;
    std::uint32_t cbEob;
    std::uint32_t crEob;
    std::int32_t txSize;
    std::int32_t txSizeUv;
    std::int32_t txType;
    std::int32_t txTypeUv;
    std::int32_t componentType;
};

// Outputs written through the reference's pointer arguments. Only the
// planes selected by componentType are written; the caller initialises the
// rest (and the replay compares them against the untouched sentinel).
struct TxbEstimateOut {
    std::uint64_t y;
    std::uint64_t cb;
    std::uint64_t cr;
};

// svt_aom_txb_estimate_coeff_bits_pd0 (rd_cost.c:1206-1231): luma only,
// DCT_DCT, contexts 0, allow_update_cdf 0; the eob>0 arm shifts the cost by
// ctx->mds_subres_step, the eob==0 arm returns av1_cost_skip_txb unshifted.
std::uint64_t txbEstimateCoeffBitsPd0(const TxbEstimateCtx& ctx, const TxbCoeffBufs& bufs, std::uint32_t yOrigin,
                                      std::uint32_t yEob, std::int32_t txSize, std::uint64_t* yTxbCoeffBits);

// svt_aom_txb_estimate_coeff_bits (rd_cost.c:1233-1328): the per-component
// dispatch (LUMA / CHROMA / CHROMA_CB / CHROMA_CR / ALL), luma shifted by
// mds_subres_step, chroma not shifted, eob==0 -> av1_cost_skip_txb.
void txbEstimateCoeffBits(const TxbEstimateIn& in, TxbEstimateOut* out);

// ---------------------------------------------------------------------------
// P3-3: coding-loop context generation (rd_cost.c:1475-1494), the mode
// contexts svt_aom_full_cost and the fast costs consume.
// ---------------------------------------------------------------------------

// SliceType value compared against I_SLICE (definitions.h:1875-1876; B_SLICE
// = 0, I_SLICE = 1). Only the equality test is observed.
constexpr std::int32_t kSliceISlice = 1;

// The consumed (pcs, ctx, blk_ptr->av1xd) window of
// svt_aom_coding_loop_context_generation (rd_cost.c:1475-1494). `xd` is the
// blk_ptr->av1xd carrier: its neighborsRefCounts is zeroed/counted in place by
// collect_neighbors_ref_counts_new (inter_ctx.cpp), exactly as the reference
// mutates xd->neighbors_ref_counts.
struct CodingLoopContextIn {
    InterCtxXd* xd;
    std::int32_t sliceType;           // pcs->slice_type
    std::uint8_t allowIntrabc;        // pcs->ppcs->frm_hdr.allow_intrabc
    std::uint8_t shutFastRate;        // ctx->shut_fast_rate
    std::uint8_t approxInterRate;     // ctx->approx_inter_rate
    std::uint8_t updateSkipCoeffCtx;  // ctx->rate_est_ctrls.update_skip_coeff_ctx
};

// The ModeDecisionContext fields the function writes. `intraLumaTopCtx`,
// `intraLumaLeftCtx`, `isInterCtx` and `skipModeCtx` are written only when
// !shutFastRate (kf-Y also only on I_SLICE), and `skipCoeffCtx` is 0 when
// updateSkipCoeffCtx is false; the caller's prior values survive otherwise.
struct CodingLoopContextState {
    std::uint8_t intraLumaTopCtx;
    std::uint8_t intraLumaLeftCtx;
    std::uint8_t isInterCtx;
    std::uint8_t skipModeCtx;
    std::uint8_t skipCoeffCtx;
};

// svt_aom_coding_loop_context_generation (rd_cost.c:1475-1494): under
// !shut_fast_rate fills the kf-Y contexts (I_SLICE only), is_inter_ctx and
// skip_mode_ctx; collects the neighbour ref counts when the slice is inter (or
// allow_intrabc) and approx_inter_rate < 2; and sets skip_coeff_ctx from the
// skip contexts when update_skip_coeff_ctx is set (else 0).
void codingLoopContextGeneration(const CodingLoopContextIn& in, CodingLoopContextState* state);

}  // namespace l16_rdo
