// l16_rdo P3-1: rd_cost.c full-RD cost surface (see rd_cost.h).
#include "rd_cost.h"

#include <cstring>

namespace l16_rdo {

// ---------------------------------------------------------------------------
// Reference tables carried locally (verbatim; the landed rate_est.h exports
// blocksizeToTxsize / ebSubTxSizeMap / txSizeWide / txSizeHigh /
// txsizeToBsize / miSizeWide / miSizeHigh / txsizeSqrUpMap, but not these).
// ---------------------------------------------------------------------------

// tx_depth_to_tx_size (common_utils.c:95-114, verbatim).
static const std::int32_t kTxDepthToTxSize[3][BLOCK_SIZES_ALL] = {
    // tx_depth 0
    {TXS_4X4, TXS_4X8, TXS_8X4, TXS_8X8, TXS_8X16, TXS_16X8, TXS_16X16,
     TXS_16X32, TXS_32X16, TXS_32X32, TXS_32X64, TXS_64X32, TXS_64X64,
     TXS_64X64, TXS_64X64, TXS_64X64,
     TXS_4X16, TXS_16X4, TXS_8X32, TXS_32X8, TXS_16X64, TXS_64X16},
    // tx_depth 1
    {TXS_4X4, TXS_4X8, TXS_8X4, TXS_4X4, TXS_8X8, TXS_8X8, TXS_8X8,
     TXS_16X16, TXS_16X16, TXS_16X16, TXS_32X32, TXS_32X32, TXS_32X32,
     TXS_64X64, TXS_64X64, TXS_64X64,
     TXS_4X8, TXS_8X4, TXS_8X16, TXS_16X8, TXS_16X32, TXS_32X16},
    // tx_depth 2
    {TXS_4X4, TXS_4X8, TXS_8X4, TXS_8X8, TXS_4X4, TXS_4X4, TXS_4X4,
     TXS_8X8, TXS_8X8, TXS_8X8, TXS_16X16, TXS_16X16, TXS_16X16,
     TXS_64X64, TXS_64X64, TXS_64X64,
     TXS_4X4, TXS_4X4, TXS_8X8, TXS_8X8, TXS_16X16, TXS_16X16}};

// eb_tx_size_wide_unit / eb_tx_size_high_unit (common_utils.c:65-71).
static const std::int32_t kEbTxSizeWideUnit[19] = {1, 2, 4, 8, 16, 1, 2, 2, 4, 4, 8, 8, 16, 1, 4, 2, 8, 4, 16};
static const std::int32_t kEbTxSizeHighUnit[19] = {1, 2, 4, 8, 16, 2, 1, 4, 2, 8, 4, 16, 8, 4, 1, 8, 2, 16, 4};

// tx_size_wide_log2 / tx_size_high_log2 (common_utils.c:125-133).
static const std::int32_t kTxSizeWideLog2[19] = {2, 3, 4, 5, 6, 2, 3, 3, 4, 4, 5, 5, 6, 2, 4, 3, 5, 4, 6};
static const std::int32_t kTxSizeHighLog2[19] = {2, 3, 4, 5, 6, 3, 2, 4, 3, 5, 4, 6, 5, 4, 2, 5, 3, 6, 4};

static const std::int32_t kMiSizeLog2 = 2;  // MI_SIZE_LOG2 (definitions.h:353)

// RDCOST (rd_cost.h:36-38): ROUND_POWER_OF_TWO(R * lambda, AV1_PROB_COST_SHIFT)
// + D * (1 << RDDIV_BITS), AV1_PROB_COST_SHIFT = 9, RDDIV_BITS = 7.
static inline std::uint64_t rdCost(std::uint64_t lambda, std::uint64_t rate, std::uint64_t dist) {
    return ((rate * lambda + 256) >> 9) + (dist << 7);
}

// is_inter_block (block_structures.h:118-126): CONFIG_ENABLE_INTRA_BC = 1 in
// the pinned non-RTC build; INTRA_FRAME = 0.
static inline bool isInterBlock(const FullCostCand& c) {
    return (c.useIntrabc != 0) || (c.refFrame[0] > INTRA_FRAME);
}

// is_inter_mode (definitions.h:1599-1601) is the landed rate_est.h
// isInterMode (mode >= SINGLE_INTER_MODE_START && mode < COMP_INTER_MODE_END).

// bsize_to_tx_size_cat (inter_prediction.h:289-300): depth of the block's
// max tx size above TX_4X4, minus 1 (TX_SIZE_CTX_MIN = TX_4X4 + 1).
static inline std::int32_t bsizeToTxSizeCat(BlockSize bsize) {
    std::int32_t txSize = blocksizeToTxsize[bsize];
    std::int32_t depth = 0;
    while (txSize != TXS_4X4) {
        ++depth;
        txSize = ebSubTxSizeMap[txSize];
    }
    return depth - 1;
}

// bsize_to_max_depth (inter_prediction.h:302-310).
static inline std::int32_t bsizeToMaxDepth(BlockSize bsize) {
    std::int32_t txSize = blocksizeToTxsize[bsize];
    std::int32_t depth = 0;
    while (depth < MAX_TX_DEPTH && txSize != TXS_4X4) {
        ++depth;
        txSize = ebSubTxSizeMap[txSize];
    }
    return depth;
}

// ---------------------------------------------------------------------------
// get_tx_size_context (rd_cost.c:1686-1720).
// ---------------------------------------------------------------------------
std::int32_t getTxSizeContext(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx,
                              BlockSize bsize, BlockSize aboveBsize, bool aboveInter, BlockSize leftBsize,
                              bool leftInter, bool upAvailable, bool leftAvailable) {
    const std::int32_t maxTxSize = blocksizeToTxsize[bsize];
    const std::int32_t maxTxWide = txSizeWide[maxTxSize];
    const std::int32_t maxTxHigh = txSizeHigh[maxTxSize];
    const int hasAbove = upAvailable ? 1 : 0;
    const int hasLeft = leftAvailable ? 1 : 0;
    int above = aboveTxfmCtx[0] >= maxTxWide;
    int left = leftTxfmCtx[0] >= maxTxHigh;
    if (hasAbove) {
        if (aboveInter) above = blockSizeWide[aboveBsize] >= maxTxWide;
    }
    if (hasLeft) {
        if (leftInter) left = blockSizeHigh[leftBsize] >= maxTxHigh;
    }
    if (hasAbove && hasLeft) return above + left;
    if (hasAbove) return above;
    if (hasLeft) return left;
    return 0;
}

// ---------------------------------------------------------------------------
// cost_tx_size_vartx (rd_cost.c:1591-1649).
// ---------------------------------------------------------------------------
std::uint64_t costTxSizeVartx(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx,
                              BlockSize bsize, std::int32_t txDepth, std::int32_t txSize, std::int32_t depth,
                              std::int32_t blkRow, std::int32_t blkCol, std::int32_t mbToRightEdge,
                              std::int32_t mbToBottomEdge, const MdRateEstimationContext* me,
                              FcSyntaxCdfs* fcSyntax, std::uint8_t allowUpdateCdf) {
    std::uint64_t bits = 0;
    const std::int32_t maxBlocksHigh = maxBlockHigh(blockSizeHigh[bsize], mbToBottomEdge, 0);
    const std::int32_t maxBlocksWide = maxBlockWide(blockSizeWide[bsize], mbToRightEdge, 0);
    if (blkRow >= maxBlocksHigh || blkCol >= maxBlocksWide) {
        return bits;
    }
    if (depth == MAX_VARTX_DEPTH) {
        txfmPartitionUpdate(const_cast<std::uint8_t*>(aboveTxfmCtx) + blkCol,
                            const_cast<std::uint8_t*>(leftTxfmCtx) + blkRow, txSize, txSize);
        return bits;
    }
    const std::int32_t ctx = txfmPartitionContext(aboveTxfmCtx + blkCol, leftTxfmCtx + blkRow, bsize, txSize);
    const int writeTxfmPartition = (txSize == kTxDepthToTxSize[txDepth][bsize]);
    if (writeTxfmPartition) {
        bits += me->txfmPartitionFacBits[ctx][0];
        if (allowUpdateCdf && fcSyntax != nullptr) {
            updateCdf(fcSyntax->txfm_partition_cdf[ctx], 0, 2);
        }
        txfmPartitionUpdate(const_cast<std::uint8_t*>(aboveTxfmCtx) + blkCol,
                            const_cast<std::uint8_t*>(leftTxfmCtx) + blkRow, txSize, txSize);
    } else {
        const std::int32_t subTxs = ebSubTxSizeMap[txSize];
        const std::int32_t bsw = kEbTxSizeWideUnit[subTxs];
        const std::int32_t bsh = kEbTxSizeHighUnit[subTxs];
        bits += me->txfmPartitionFacBits[ctx][1];
        if (allowUpdateCdf && fcSyntax != nullptr) {
            updateCdf(fcSyntax->txfm_partition_cdf[ctx], 1, 2);
        }
        if (subTxs == TXS_4X4) {
            txfmPartitionUpdate(const_cast<std::uint8_t*>(aboveTxfmCtx) + blkCol,
                                const_cast<std::uint8_t*>(leftTxfmCtx) + blkRow, subTxs, txSize);
            return bits;
        }
        for (std::int32_t row = 0; row < kEbTxSizeHighUnit[txSize]; row += bsh) {
            for (std::int32_t col = 0; col < kEbTxSizeWideUnit[txSize]; col += bsw) {
                bits += costTxSizeVartx(aboveTxfmCtx, leftTxfmCtx, bsize, txDepth, subTxs, depth + 1,
                                        blkRow + row, blkCol + col, mbToRightEdge, mbToBottomEdge, me,
                                        fcSyntax, allowUpdateCdf);
            }
        }
    }
    return bits;
}

// ---------------------------------------------------------------------------
// cost_selected_tx_size (rd_cost.c:1722-1745).
// ---------------------------------------------------------------------------
std::uint64_t costSelectedTxSize(const std::uint8_t* aboveTxfmCtx, const std::uint8_t* leftTxfmCtx,
                                 BlockSize bsize, BlockSize aboveBsize, bool aboveInter, BlockSize leftBsize,
                                 bool leftInter, bool upAvailable, bool leftAvailable, std::int32_t txSize,
                                 const MdRateEstimationContext* me, FcSyntaxCdfs* fcSyntax,
                                 std::uint8_t allowUpdateCdf) {
    std::uint64_t bits = 0;
    if (blockSignalsTxsize(bsize)) {
        const std::int32_t txSizeCtx = getTxSizeContext(aboveTxfmCtx, leftTxfmCtx, bsize, aboveBsize, aboveInter,
                                                        leftBsize, leftInter, upAvailable, leftAvailable);
        const std::int32_t depth = txSizeToDepth(txSize, bsize);
        const std::int32_t txSizeCat = bsizeToTxSizeCat(bsize);
        bits += me->txSizeFacBits[txSizeCat][txSizeCtx][depth];
        if (allowUpdateCdf && fcSyntax != nullptr) {
            const std::int32_t maxDepths = bsizeToMaxDepth(bsize);
            updateCdf(fcSyntax->tx_size_cdf[txSizeCat][txSizeCtx], depth, maxDepths + 1);
        }
    }
    return bits;
}

// ---------------------------------------------------------------------------
// svt_aom_tx_size_bits (rd_cost.c:1749-1778).
// ---------------------------------------------------------------------------
std::uint64_t txSizeBits(const TxSizeBitsInput& in, const MdRateEstimationContext* me,
                         FcSyntaxCdfs* fcSyntax, std::uint8_t allowUpdateCdf) {
    std::uint64_t bits = 0;
    const bool isInterTx = (in.useIntrabc != 0) || (in.refFrame0 > INTRA_FRAME);
    const bool skip = in.skip != 0;
    // Reference xd->n8_w/n8_h are MI units: mi_size_wide/high[bsize] =
    // block size >> 2 (adaptive_mv_pred.c:1061-1062,
    // entropy_coding.c:4704-4705). P3-1 used >> 3 (half); fixed forward at the
    // P3-10 re-baseline of the tx_size_bits rows.
    const std::int32_t n8W = blockSizeWide[in.bsize] >> 2;
    const std::int32_t n8H = blockSizeHigh[in.bsize] >> 2;
    // svt_av1_is_lossless_segment folds to false: CONFIG_ENABLE_LOSSLESS = 0 in
    // the pinned non-RTC build (EbConfigMacros.h:89).
    if (in.txMode == kTxModeSelect && blockSignalsTxsize((BlockSize)in.bsize) && !(isInterTx && skip)) {
        if (isInterTx) {  // This implies skip flag is 0.
            const std::int32_t maxTxSize = getVartxMaxTxsize((BlockSize)in.bsize, 0);
            const std::int32_t txbh = kEbTxSizeHighUnit[maxTxSize];
            const std::int32_t txbw = kEbTxSizeWideUnit[maxTxSize];
            const std::int32_t width = blockSizeWide[in.bsize] >> kTxSizeWideLog2[0];
            const std::int32_t height = blockSizeHigh[in.bsize] >> kTxSizeHighLog2[0];
            for (std::int32_t idy = 0; idy < height; idy += txbh) {
                for (std::int32_t idx = 0; idx < width; idx += txbw) {
                    bits += costTxSizeVartx(in.aboveTxfmCtx, in.leftTxfmCtx, (BlockSize)in.bsize, in.txDepth,
                                            maxTxSize, 0, idy, idx, in.mbToRightEdge, in.mbToBottomEdge, me,
                                            fcSyntax, allowUpdateCdf);
                }
            }
        } else {
            bits += costSelectedTxSize(in.aboveTxfmCtx, in.leftTxfmCtx, (BlockSize)in.bsize,
                                       (BlockSize)in.aboveBsize, in.aboveInter != 0,
                                       (BlockSize)in.leftBsize, in.leftInter != 0, in.upAvailable != 0,
                                       in.leftAvailable != 0, in.txSize, me, fcSyntax, allowUpdateCdf);
            setTxfmCtxs(in.txSize, n8W, n8H, 0, in.aboveTxfmCtx, in.leftTxfmCtx);
        }
    } else {
        setTxfmCtxs(in.txSize, n8W, n8H, (skip && isInterTx) ? 1 : 0, in.aboveTxfmCtx, in.leftTxfmCtx);
    }
    return bits;
}

// ---------------------------------------------------------------------------
// svt_aom_get_tx_size_bits (rd_cost.c:1782-1816).
// ---------------------------------------------------------------------------
std::uint64_t getTxSizeBits(const FullCostCtx& ctx, const FullCostCand& cand, std::uint8_t txDepth,
                            bool blockHasCoeff) {
    // svt_memcpy(ctx->above_txfm_context, txfm_above_ptr, (bwidth >> MI_SIZE_LOG2)
    //            * sizeof(TXFM_CONTEXT)); left likewise (bheight >> MI_SIZE_LOG2).
    const std::int32_t aboveCount = ctx.bwidth >> kMiSizeLog2;
    const std::int32_t leftCount = ctx.bheight >> kMiSizeLog2;
    if (aboveCount > 0) std::memcpy(ctx.aboveTxfmCtx, ctx.txfmAbovePtr, (std::size_t)aboveCount);
    if (leftCount > 0) std::memcpy(ctx.leftTxfmCtx, ctx.txfmLeftPtr, (std::size_t)leftCount);
    TxSizeBitsInput in{};
    in.bsize = ctx.bsize;
    in.txMode = ctx.txMode;
    in.txSize = kTxDepthToTxSize[txDepth][ctx.bsize];
    in.txDepth = txDepth;
    in.skip = blockHasCoeff ? 0 : 1;
    in.refFrame0 = cand.refFrame[0];
    in.useIntrabc = cand.useIntrabc;
    in.upAvailable = ctx.upAvailable;
    in.leftAvailable = ctx.leftAvailable;
    in.aboveBsize = ctx.aboveBsize;
    in.leftBsize = ctx.leftBsize;
    in.aboveInter = ctx.aboveInter;
    in.leftInter = ctx.leftInter;
    in.mbToRightEdge = ctx.mbToRightEdge;
    in.mbToBottomEdge = ctx.mbToBottomEdge;
    in.aboveTxfmCtx = ctx.aboveTxfmCtx;
    in.leftTxfmCtx = ctx.leftTxfmCtx;
    return txSizeBits(in, ctx.me, nullptr, 0);
}

// ---------------------------------------------------------------------------
// svt_aom_full_cost_pd0 (rd_cost.c:1330-1343).
// ---------------------------------------------------------------------------
std::uint64_t fullCostPd0(const FullCostCtx& ctx, std::uint64_t yDistortion, std::uint64_t lambda,
                          std::uint64_t yCoeffBits) {
    const std::uint64_t coeffRate = yCoeffBits + (std::uint64_t)ctx.me->skipFacBits[0][0];
    return rdCost(lambda, coeffRate + (std::uint64_t)ctx.me->partitionFacBits[0][PARTITION_NONE],
                  yDistortion);
}

// ---------------------------------------------------------------------------
// svt_aom_full_cost (rd_cost.c:1349-1470).
// ---------------------------------------------------------------------------
void fullCost(const FullCostCtx& ctx, FullCostCand* cand, std::uint64_t lambda,
              std::uint64_t yDistortion[2][2], std::uint64_t cbDistortion[2][2],
              std::uint64_t crDistortion[2][2], std::uint64_t yCoeffBits, std::uint64_t cbCoeffBits,
              std::uint64_t crCoeffBits, FullCostOut* out) {
    const std::int32_t skipCoeffCtx = ctx.skipCoeffCtx;
    const bool updateFullCostSsim = ctx.tuneSsimLevel > 0;
    const MdRateEstimationContext* me = ctx.me;

    // Get the TX size rate for skip and non-skip block.
    std::uint64_t nonSkipTxSizeBits = 0, skipTxSizeBits = 0;
    if (!ctx.shutFastRate && ctx.txMode == kTxModeSelect) {
        if (cand->blockHasCoeff) {
            nonSkipTxSizeBits = getTxSizeBits(ctx, *cand, (std::uint8_t)cand->txDepth, true);
        }
        skipTxSizeBits = getTxSizeBits(ctx, *cand, (std::uint8_t)cand->txDepth, false);
    }

    // Decide if block should be signalled as skip (send no coeffs). The
    // lossless-segment gate folds to false in the pinned build.
    if (ctx.blkSkipDecision && cand->blockHasCoeff && isInterMode(cand->mode)) {
        const std::uint64_t nonSkipCost = rdCost(
            lambda,
            yCoeffBits + cbCoeffBits + crCoeffBits + nonSkipTxSizeBits + (std::uint64_t)me->skipFacBits[skipCoeffCtx][0],
            yDistortion[kDistSsd][0] + cbDistortion[kDistSsd][0] + crDistortion[kDistSsd][0]);
        const std::uint64_t skipCost = rdCost(
            lambda, (std::uint64_t)me->skipFacBits[skipCoeffCtx][1] + skipTxSizeBits,
            yDistortion[kDistSsd][1] + cbDistortion[kDistSsd][1] + crDistortion[kDistSsd][1]);
        if (skipCost < nonSkipCost) {
            yDistortion[kDistSsd][0] = yDistortion[kDistSsd][1];
            cbDistortion[kDistSsd][0] = cbDistortion[kDistSsd][1];
            crDistortion[kDistSsd][0] = crDistortion[kDistSsd][1];
            yDistortion[kDistSsim][0] = yDistortion[kDistSsim][1];
            cbDistortion[kDistSsim][0] = cbDistortion[kDistSsim][1];
            crDistortion[kDistSsim][0] = crDistortion[kDistSsim][1];
            cand->blockHasCoeff = 0;
            cand->yHasCoeff = 0;
            cand->uHasCoeff = 0;
            cand->vHasCoeff = 0;
            cand->cntNzCoeff = 0;
            // For inter modes, signalling skip means no TX depth is used and
            // the TX type will be DCT_DCT.
            cand->txDepth = 0;
            cand->transformTypeUv = 0;  // DCT_DCT
            for (int i = 0; i < 16; ++i) cand->transformType[i] = 0;
            std::memset(cand->quantDcY, 0, sizeof(cand->quantDcY));
            std::memset(cand->quantDcU, 0, sizeof(cand->quantDcU));
            std::memset(cand->quantDcV, 0, sizeof(cand->quantDcV));
            std::memset(cand->eobY, 0, sizeof(cand->eobY));
            std::memset(cand->eobU, 0, sizeof(cand->eobU));
            std::memset(cand->eobV, 0, sizeof(cand->eobV));
        }
    }

    std::uint64_t coeffRate = 0;
    if (cand->blockHasCoeff) {
        coeffRate = yCoeffBits + cbCoeffBits + crCoeffBits + nonSkipTxSizeBits +
                    (std::uint64_t)me->skipFacBits[skipCoeffCtx][0];
    } else {
        coeffRate = (std::uint64_t)me->skipFacBits[skipCoeffCtx][1] + skipTxSizeBits;
    }

    std::uint64_t modeRate = cand->fastLumaRate + cand->fastChromaRate + coeffRate;
    std::uint64_t modeDistortion =
        yDistortion[kDistSsd][0] + cbDistortion[kDistSsd][0] + crDistortion[kDistSsd][0];
    std::uint64_t modeSsimDistortion =
        updateFullCostSsim ? (yDistortion[kDistSsim][0] + cbDistortion[kDistSsim][0] + crDistortion[kDistSsim][0]) : 0;
    std::uint64_t modeCost = rdCost(lambda, modeRate, modeDistortion);

    // If skip_mode is allowed for this candidate, check cost of skip mode
    // compared to regular cost.
    if (cand->skipModeAllowed) {
        const std::int32_t skipModeCtx = ctx.skipModeCtx;
        const std::uint64_t skipModeRate = (std::uint64_t)me->skipModeFacBits[skipModeCtx][1];
        const std::uint64_t skipModeDistortion =
            yDistortion[kDistSsd][1] + cbDistortion[kDistSsd][1] + crDistortion[kDistSsd][1];
        const std::uint64_t skipModeSsimDistortion =
            updateFullCostSsim
                ? (yDistortion[kDistSsim][1] + cbDistortion[kDistSsim][1] + crDistortion[kDistSsim][1])
                : 0;
        const std::uint64_t skipModeCost = rdCost(lambda, skipModeRate, skipModeDistortion);
        cand->skipMode = 0;
        if (skipModeCost <= modeCost) {
            modeCost = skipModeCost;
            modeRate = skipModeRate;
            modeDistortion = skipModeDistortion;
            modeSsimDistortion = skipModeSsimDistortion;
            cand->skipMode = 1;
            cand->blockHasCoeff = 0;
            cand->yHasCoeff = 0;
            cand->uHasCoeff = 0;
            cand->vHasCoeff = 0;
            cand->cntNzCoeff = 0;
            cand->txDepth = 0;
            for (int i = 0; i < 16; ++i) cand->transformType[i] = 0;
            cand->transformTypeUv = 0;
            std::memset(cand->quantDcY, 0, sizeof(cand->quantDcY));
            std::memset(cand->quantDcU, 0, sizeof(cand->quantDcU));
            std::memset(cand->quantDcV, 0, sizeof(cand->quantDcV));
            std::memset(cand->eobY, 0, sizeof(cand->eobY));
            std::memset(cand->eobU, 0, sizeof(cand->eobU));
            std::memset(cand->eobV, 0, sizeof(cand->eobV));
        }
    }

    out->fullCost = modeCost;
    out->totalRate = modeRate;
    out->fullDist = (std::uint32_t)modeDistortion;
    out->fullCostSsim = updateFullCostSsim ? rdCost(lambda, modeRate, modeSsimDistortion) : 0;
}

// ---------------------------------------------------------------------------
// P3-2b: the coefficient-cost chain (rd_cost.c:84-474 + :1206-1328).
// ---------------------------------------------------------------------------
namespace {

// (int32_t*)&buffer[origin * sizeof(int32_t)] (rd_cost.c:1215/:1258/:1283/:1307).
inline const std::int32_t* txbCoeffPtr(const std::uint8_t* buffer, std::uint32_t origin) {
    return reinterpret_cast<const std::int32_t*>(buffer + origin * sizeof(std::int32_t));
}

// svt_av1_cost_coeffs_txb (or av1_cost_skip_txb when eob == 0) for one plane,
// without the luma subres shift (the caller applies it).
std::uint64_t txbPlaneCost(const TxbEstimateCtx& ctx, const std::uint8_t* buffer, std::uint32_t origin,
                           std::uint32_t eob, std::int32_t planeType, std::int32_t txSize, std::int32_t txType,
                           std::int16_t txbSkipCtx, std::int16_t dcSignCtx, bool reducedTxSet) {
    if (eob != 0) {
        CostCoeffsTxbArgs a{};
        a.me = ctx.me;
        a.allowUpdateCdf = ctx.allowUpdateCdf;
        a.fc = ctx.fc;
        a.fcSyntax = ctx.fcSyntax;
        a.isInter = ctx.isInter;
        a.lumaMode = ctx.lumaMode;
        a.filterIntraMode = ctx.filterIntraMode;
        a.qcoeff = txbCoeffPtr(buffer, origin);
        a.eob = (std::uint16_t)eob;
        a.planeType = planeType;
        a.transformSize = txSize;
        a.transformType = txType;
        a.txbSkipCtx = txbSkipCtx;
        a.dcSignCtx = dcSignCtx;
        a.reducedTxSet = reducedTxSet;
        a.levelsBuf = ctx.levelsBuf;
        a.coeffContexts = ctx.coeffContexts;
        a.fastCoeffEstLevel = ctx.mdsFastCoeffEstLevel;
        a.subresStep = ctx.mdsSubresStep;
        return (std::uint64_t)(std::int64_t)costCoeffsTxb(a);
    }
    return (std::uint64_t)costSkipTxb(ctx.me, ctx.allowUpdateCdf, ctx.fc, txSize, planeType, txbSkipCtx);
}

}  // namespace

// ---------------------------------------------------------------------------
// svt_aom_txb_estimate_coeff_bits_pd0 (rd_cost.c:1206-1231).
// ---------------------------------------------------------------------------
std::uint64_t txbEstimateCoeffBitsPd0(const TxbEstimateCtx& ctx, const TxbCoeffBufs& bufs, std::uint32_t yOrigin,
                                      std::uint32_t yEob, std::int32_t txSize, std::uint64_t* yTxbCoeffBits) {
    if (yEob != 0) {
        // svt_av1_cost_coeffs_txb(ctx, 0, 0, cand_bf, qcoeff, eob, PLANE_TYPE_Y,
        // txsize, DCT_DCT, 0, 0, 0): the reduced_transform_set_flag argument is
        // the literal 0 in the pd0 wrapper (rd_cost.c:1222), independent of
        // pcs->ppcs->frm_hdr.reduced_tx_set.
        *yTxbCoeffBits = txbPlaneCost(ctx, bufs.yBuffer, yOrigin, yEob, kPlaneTypeY, txSize, 0 /* DCT_DCT */, 0, 0,
                                      false);
        *yTxbCoeffBits = (*yTxbCoeffBits) << ctx.mdsSubresStep;
    } else {
        *yTxbCoeffBits = txbPlaneCost(ctx, bufs.yBuffer, yOrigin, 0, kPlaneTypeY, txSize, 0, 0, 0, false);
    }
    return *yTxbCoeffBits;
}

// ---------------------------------------------------------------------------
// svt_aom_txb_estimate_coeff_bits (rd_cost.c:1233-1328).
// ---------------------------------------------------------------------------
void txbEstimateCoeffBits(const TxbEstimateIn& in, TxbEstimateOut* out) {
    const TxbEstimateCtx& ctx = *in.ctx;
    if (in.componentType == kComponentLuma || in.componentType == kComponentAll) {
        if (in.yEob != 0) {
            std::uint64_t bits = txbPlaneCost(ctx, in.bufs->yBuffer, in.yOrigin, in.yEob, kPlaneTypeY, in.txSize,
                                              in.txType, ctx.lumaTxbSkipCtx, ctx.lumaDcSignCtx, ctx.reducedTxSet);
            bits = bits << ctx.mdsSubresStep;
            out->y = bits;
        } else {
            out->y = txbPlaneCost(ctx, in.bufs->yBuffer, in.yOrigin, 0, kPlaneTypeY, in.txSize, in.txType,
                                  ctx.lumaTxbSkipCtx, ctx.lumaDcSignCtx, ctx.reducedTxSet);
        }
    }
    if (in.componentType == kComponentChromaCb || in.componentType == kComponentChroma ||
        in.componentType == kComponentAll) {
        if (in.cbEob != 0) {
            out->cb = txbPlaneCost(ctx, in.bufs->uBuffer, in.cbOrigin, in.cbEob, kPlaneTypeUv, in.txSizeUv,
                                   in.txTypeUv, ctx.cbTxbSkipCtx, ctx.cbDcSignCtx, ctx.reducedTxSet);
        } else {
            out->cb = txbPlaneCost(ctx, in.bufs->uBuffer, in.cbOrigin, 0, kPlaneTypeUv, in.txSizeUv, in.txTypeUv,
                                   ctx.cbTxbSkipCtx, ctx.cbDcSignCtx, ctx.reducedTxSet);
        }
    }
    if (in.componentType == kComponentChromaCr || in.componentType == kComponentChroma ||
        in.componentType == kComponentAll) {
        if (in.crEob != 0) {
            out->cr = txbPlaneCost(ctx, in.bufs->vBuffer, in.cbOrigin, in.crEob, kPlaneTypeUv, in.txSizeUv,
                                   in.txTypeUv, ctx.crTxbSkipCtx, ctx.crDcSignCtx, ctx.reducedTxSet);
        } else {
            out->cr = txbPlaneCost(ctx, in.bufs->vBuffer, in.cbOrigin, 0, kPlaneTypeUv, in.txSizeUv, in.txTypeUv,
                                   ctx.crTxbSkipCtx, ctx.crDcSignCtx, ctx.reducedTxSet);
        }
    }
}

// svt_aom_coding_loop_context_generation (rd_cost.c:1475-1494, verbatim over
// the CodingLoopContextIn/State carriers).
void codingLoopContextGeneration(const CodingLoopContextIn& in, CodingLoopContextState* state) {
    InterCtxXd* const xd = in.xd;
    if (!in.shutFastRate) {
        if (in.sliceType == kSliceISlice) {
            getKfYModeCtx(xd, &state->intraLumaTopCtx, &state->intraLumaLeftCtx);
        }
        state->isInterCtx = static_cast<std::uint8_t>(getIntraInterContext(xd));
        state->skipModeCtx = static_cast<std::uint8_t>(getSkipModeContext(xd));
    }
    // Collect Neighbor ref cout
    // At approx_inter_rate>=2, estimate_ref_frames_num_bits is skipped so ref
    // counts are not consumed in MD. EC has its own call to
    // collect_neighbors_ref_counts_new.
    if ((in.sliceType != kSliceISlice || in.allowIntrabc != 0) && in.approxInterRate < 2) {
        collectNeighborsRefCounts(xd);
    }

    // Skip Coeff Context
    state->skipCoeffCtx =
        in.updateSkipCoeffCtx ? static_cast<std::uint8_t>(getSkipContext(xd)) : 0;
}

}  // namespace l16_rdo
