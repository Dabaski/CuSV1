// l16_rdo A4M-14..17 - the mode_decision.c small shells + the two big drivers.
// Bodies verbatim over the landed twins (md_slices2 / inter_ctx / rate_est);
// the cand_bf pair mirrors the reference's EB_NEW/EB_DELETE allocation chain
// with plain heap allocations on the scratch path only.
#include "md_shells.h"

#include <cassert>
#include <cstring>

namespace l16_rdo {

// ---------------------------------------------------------------------------
// A4M-14: the cand_bf pair (mode_decision.c:647-:735).
// ---------------------------------------------------------------------------

void modeDecisionCandBfDctor(CandBf* p) {
    // mode_decision.c:647-651: pred/rec_coeff/quant are borrowed from the
    // MD-context pools; residual/recon are shared (temp_*). Nothing is owned
    // by the candidate buffer itself.
    (void)p;
}

void modeDecisionScratchCandBfDctor(CandBf* p) {
    // mode_decision.c:653-659: deletes the five children the scratch ctor
    // allocated (the EB_DELETE chain; the port's owned children are raw new).
    delete p->pred;
    delete p->residual;
    delete p->recCoeff;
    delete p->recon;
    delete p->quant;
    p->pred = nullptr;
    p->residual = nullptr;
    p->recCoeff = nullptr;
    p->recon = nullptr;
    p->quant = nullptr;
}

std::int32_t modeDecisionCandBfCtor(CandBf* buffer_ptr, CandPictureDesc* pred,
                                    CandPictureDesc* rec_coeff, CandPictureDesc* quant,
                                    CandPictureDesc* temp_residual, CandPictureDesc* temp_recon_ptr,
                                    std::uint64_t* fast_cost, std::uint64_t* full_cost,
                                    std::uint64_t* full_cost_ssim) {
    // mode_decision.c:665-686.
    buffer_ptr->dctor = modeDecisionCandBfDctor;

    // Candidate Ptr
    buffer_ptr->cand = nullptr;

    // Video Buffers - pred/rec_coeff/quant borrowed from MD-context pools;
    // residual/recon shared with the MD context.
    buffer_ptr->pred      = pred;
    buffer_ptr->residual  = temp_residual;
    buffer_ptr->recCoeff  = rec_coeff;
    buffer_ptr->quant     = quant;
    buffer_ptr->recon     = temp_recon_ptr;

    // Costs
    buffer_ptr->fastCost      = fast_cost;
    buffer_ptr->fullCost      = full_cost;
    buffer_ptr->fullCostSsim  = full_cost_ssim;
    return kCandBfErrorNone;
}

std::int32_t modeDecisionScratchCandBfCtor(CandBf* buffer_ptr, std::uint8_t sb_size,
                                           std::int32_t max_bitdepth) {
    // mode_decision.c:689-735.
    CandPictureDescInitData picture_buffer_desc_init_data;
    CandPictureDescInitData double_width_picture_buffer_desc_init_data;
    CandPictureDescInitData thirty_two_width_picture_buffer_desc_init_data;

    buffer_ptr->dctor = modeDecisionScratchCandBfDctor;

    // Init Picture Data
    picture_buffer_desc_init_data.maxWidth                           = sb_size;
    picture_buffer_desc_init_data.maxHeight                          = sb_size;
    picture_buffer_desc_init_data.bitDepth                           = max_bitdepth;
    picture_buffer_desc_init_data.colorFormat                        = kEbYuv420;
    picture_buffer_desc_init_data.bufferEnableMask                   = kPictureBufferDescFullMask;
    picture_buffer_desc_init_data.border                              = 0;
    picture_buffer_desc_init_data.splitMode                           = false;
    picture_buffer_desc_init_data.is16bitPipeline                    = max_bitdepth > kEbEightBit;
    double_width_picture_buffer_desc_init_data.maxWidth              = sb_size;
    double_width_picture_buffer_desc_init_data.maxHeight             = sb_size;
    double_width_picture_buffer_desc_init_data.bitDepth              = kEbSixteenBit;
    double_width_picture_buffer_desc_init_data.colorFormat           = kEbYuv420;
    double_width_picture_buffer_desc_init_data.bufferEnableMask     = kPictureBufferDescFullMask;
    double_width_picture_buffer_desc_init_data.border                = 0;
    double_width_picture_buffer_desc_init_data.splitMode             = false;
    double_width_picture_buffer_desc_init_data.is16bitPipeline      = true;
    thirty_two_width_picture_buffer_desc_init_data.maxWidth          = sb_size;
    thirty_two_width_picture_buffer_desc_init_data.maxHeight         = sb_size;
    thirty_two_width_picture_buffer_desc_init_data.bitDepth          = kEbThirtyTwoBit;
    thirty_two_width_picture_buffer_desc_init_data.colorFormat       = kEbYuv420;
    thirty_two_width_picture_buffer_desc_init_data.bufferEnableMask  = kPictureBufferDescFullMask;
    thirty_two_width_picture_buffer_desc_init_data.border            = 0;
    thirty_two_width_picture_buffer_desc_init_data.splitMode         = false;
    thirty_two_width_picture_buffer_desc_init_data.is16bitPipeline   = true;

    // Candidate Ptr
    buffer_ptr->cand = nullptr;

    // Video Buffers
    buffer_ptr->pred = new CandPictureDesc{picture_buffer_desc_init_data, true};
    buffer_ptr->residual = new CandPictureDesc{double_width_picture_buffer_desc_init_data, true};
    buffer_ptr->recCoeff = new CandPictureDesc{thirty_two_width_picture_buffer_desc_init_data, true};
    buffer_ptr->quant = new CandPictureDesc{thirty_two_width_picture_buffer_desc_init_data, true};
    buffer_ptr->recon = new CandPictureDesc{picture_buffer_desc_init_data, true};
    return kCandBfErrorNone;
}

// ---------------------------------------------------------------------------
// A4M-15: assert_release (mode_decision.c:3005-3009).
// ---------------------------------------------------------------------------

void assertRelease(std::int32_t statement, void (*logFn)(const char* msg)) {
    // mode_decision.c:3005-3009. SVT_LOG is a no-op under the pinned build
    // (CONFIG_LOG_QUIET = 1); the log wall threads as the injectable callback.
    if (statement == 0) {
        if (logFn != nullptr) {
            logFn("ASSERT_ERRRR\n");
        }
    }
}

// ---------------------------------------------------------------------------
// A4M-16: intra_bc_search (mode_decision.c:3011-3161).
// ---------------------------------------------------------------------------

// mv_check_bounds (mode_decision.c:3000-3003, the static INLINE helper): the
// full-pel bounds check over the MvLimits window. Ported inline (the landed
// l16_rdo twin takes l16_rdo MvLimits; the l5 twins take motion::MvLimits -
// the two shapes are identical, the reference body is 4 lines).
static std::int32_t mvCheckBoundsInline(const motion::MvLimits* mv_limits, const motion::Mv* mv) {
    return (mv->y >> 3) < mv_limits->row_min || (mv->y >> 3) > mv_limits->row_max ||
        (mv->x >> 3) < mv_limits->col_min || (mv->x >> 3) > mv_limits->col_max;
}

// svt_aom_find_ref_dv (inter_prediction.c:2401-2412): the ref-DV derivation.
// INTRABC_DELAY_PIXELS = 256 (inter_prediction.h:36). MI_SIZE = 4.
static void findRefDvInline(motion::Mv* ref_dv, const motion::amvp::TileInfo* tile,
                           int mib_size, int mi_row, int mi_col) {
    (void)mi_col;
    if (mi_row - mib_size < tile->mi_row_start) {
        ref_dv->y = 0;
        ref_dv->x = (std::int16_t)(-kMiSize * mib_size - 256);
    } else {
        ref_dv->y = (std::int16_t)(-kMiSize * mib_size);
        ref_dv->x = 0;
    }
    ref_dv->y = (std::int16_t)(ref_dv->y * 8);
    ref_dv->x = (std::int16_t)(ref_dv->x * 8);
}

void intraBcSearch(IntraBcSearchCtx& c, motion::Mv* dv_cand, std::uint8_t* num_dv_cand) {
    // mode_decision.c:3011-3161.
    const std::uint8_t hbdMd = c.hbdMd;  // SVT_EFFECTIVE_HBD_MD = identity
    const std::uint32_t full_lambda = hbdMd ? c.fullLambdaMd[1] : c.fullLambdaMd[0];

    const int bsize = (int)c.bsize;
    const int w = blockSizeWide[c.bsize];
    const int h = blockSizeHigh[c.bsize];
    const motion::amvp::MacroBlockD* xd = c.xd;
    const int mi_row = -xd->mb_to_top_edge / (8 * kMiSize);
    const int mi_col = -xd->mb_to_left_edge / (8 * kMiSize);
    const int sb_row = mi_row >> c.sbSizeLog2;
    const int sb_col = mi_col >> c.sbSizeLog2;

    // Set up limit values for MV components.
    const int mi_width  = miSizeWide[c.bsize];
    const int mi_height = miSizeHigh[c.bsize];
    motion::MvLimits mv_limits;
    mv_limits.row_min = -(((mi_row + mi_height) * kMiSize) + kAomInterpExtend);
    mv_limits.col_min = -(((mi_col + mi_width) * kMiSize) + kAomInterpExtend);
    mv_limits.row_max = (c.miRows - mi_row) * kMiSize + kAomInterpExtend;
    mv_limits.col_max = (c.miCols - mi_col) * kMiSize + kAomInterpExtend;

    // set search parameters
    const int sadperbit16 = c.sadPerBit;
    int errorperbit = (int)(full_lambda >> kRdEpbShift);
    errorperbit += (errorperbit == 0);

    // Ref MVs from the stack (the l5 twin; the xd wall threads through).
    motion::Mv nearestmv, nearmv;
    motion::amvp::findBestRefMvsFromStack(c.refMvStack, *xd, 0 /* INTRA_FRAME */, &nearestmv, &nearmv);
    if (nearestmv.as_int == (std::uint32_t)kInvalidMv) {
        nearestmv.as_int = 0;
    }
    if (nearmv.as_int == (std::uint32_t)kInvalidMv) {
        nearmv.as_int = 0;
    }
    motion::Mv dv_ref = nearestmv.as_int == 0 ? nearmv : nearestmv;
    if (dv_ref.as_int == 0) {
        findRefDvInline(&dv_ref, &xd->tile, c.sbMiSize, mi_row, mi_col);
    }
    // Ref DV should not have sub-pel.
    assert((dv_ref.x & 7) == 0);
    assert((dv_ref.y & 7) == 0);
    c.refMvStack[0][0].this_mv = dv_ref;

    // Pointer to the current frame (the linked 8-bit yv12 config; the
    // xdplane/plane arrays collapse to the luma plane the l5 twins consume).
    Buf2D yv12_mb[kMaxPlanes];
    setupPredBlock(c.bsize, yv12_mb, c.curBuf, mi_row, mi_col);

    // The src/ref plane: the reference sets x->plane[0].src = x->xdplane[0].pre[0].
    motion::SearchCtx x{};
    x.srcBuf = yv12_mb[0].buf;
    x.srcStride = yv12_mb[0].stride;
    x.refBuf = yv12_mb[0].buf;
    x.refStride = yv12_mb[0].stride;
    x.mvLimits = mv_limits;
    x.secondBestMv = nullptr;
    x.approxInterRate = c.approxInterRate;
    x.nmvVecCost = c.nmvVecCost;
    x.mvCostStack = c.mvCostStack;
    x.errorperbit = errorperbit;

    const IntrabcMotionDirection max_dir =
        c.searchDir ? IBC_MOTION_LEFT : IBC_MOTION_DIRECTIONS;

    for (std::int32_t dir = (std::int32_t)IBC_MOTION_ABOVE; dir < (std::int32_t)max_dir; ++dir) {
        const motion::MvLimits tmp_mv_limits = x.mvLimits;

        switch (dir) {
        case IBC_MOTION_ABOVE:
            x.mvLimits.col_min = (xd->tile.mi_col_start - mi_col) * kMiSize;
            x.mvLimits.col_max = (xd->tile.mi_col_end - mi_col) * kMiSize - w;
            x.mvLimits.row_min = (xd->tile.mi_row_start - mi_row) * kMiSize;
            x.mvLimits.row_max = (sb_row * c.sbMiSize - mi_row) * kMiSize - h;
            break;
        case IBC_MOTION_LEFT: {
            x.mvLimits.col_min = (xd->tile.mi_col_start - mi_col) * kMiSize;
            x.mvLimits.col_max = (sb_col * c.sbMiSize - mi_col) * kMiSize - w;
            // TODO: Minimize the overlap between above and left areas.
            x.mvLimits.row_min = (xd->tile.mi_row_start - mi_row) * kMiSize;
            const int bottom_coded_mi_edge =
                (sb_row + 1) * c.sbMiSize < xd->tile.mi_row_end
                    ? (sb_row + 1) * c.sbMiSize
                    : xd->tile.mi_row_end;
            x.mvLimits.row_max = (bottom_coded_mi_edge - mi_row) * kMiSize - h;
            break;
        }
        default:
            assert(0);
        }
        assertRelease(x.mvLimits.col_min >= tmp_mv_limits.col_min, c.logFn);
        assertRelease(x.mvLimits.col_max <= tmp_mv_limits.col_max, c.logFn);
        assertRelease(x.mvLimits.row_min >= tmp_mv_limits.row_min, c.logFn);
        assertRelease(x.mvLimits.row_max <= tmp_mv_limits.row_max, c.logFn);

        motion::setMvSearchRange(&x.mvLimits, &dv_ref);

        if (x.mvLimits.col_max < x.mvLimits.col_min || x.mvLimits.row_max < x.mvLimits.row_min) {
            x.mvLimits = tmp_mv_limits;
            continue;
        }
        motion::Mv mvp_full = dv_ref;
        mvp_full.x >>= 3;
        mvp_full.y >>= 3;
        motion::Mv best_mv{};
        best_mv.as_int = 0;

        // Hash Search
        int best_hash_cost = INT_MAX;
        motion::Mv best_hash_mv{};
        best_hash_mv.as_int = 0;

        motion::intrabcHashSearch(x, (motion::amvp::BlockSize)bsize, mi_col * kMiSize, mi_row * kMiSize,
                                  &dv_ref, 1, c.vf, &best_hash_cost, &best_hash_mv,
                                  c.hashTable, (int)c.maxBlockSizeHash, *xd, c.sbSizeLog2);

        // Hash produced a candidate
        if (best_hash_cost < INT_MAX) {
            motion::Mv dv;
            dv.x = (std::int16_t)(best_hash_mv.x * 8);
            dv.y = (std::int16_t)(best_hash_mv.y * 8);

            dv_cand[*num_dv_cand] = dv;
            (*num_dv_cand)++;

            best_mv = best_hash_mv;
        }
        // Full-pixel fallback if hash didn't produce a candidate
        else {
            motion::fullPixelSearch(x, *c.ssCfg, (motion::amvp::BlockSize)bsize, &mvp_full, 0,
                                    sadperbit16, nullptr, &dv_ref, &best_mv,
                                    c.meshPatterns, c.exhaustiveMeshThresh, c.meshSearchMvDiffThreshold,
                                    c.sdf, c.sdx4df, c.vf);

            motion::Mv dv;
            dv.x = (std::int16_t)(best_mv.x * 8);
            dv.y = (std::int16_t)(best_mv.y * 8);

            if (!mvCheckBoundsInline(&x.mvLimits, &dv) &&
                motion::amvp::isDvValid(dv, *xd, mi_row, mi_col, bsize, c.sbSizeLog2)) {
                dv_cand[*num_dv_cand] = dv;
                (*num_dv_cand)++;
            }
        }

        x.mvLimits = tmp_mv_limits;
    }
    // The reference EB_FREE_ARRAY's the two hash_value_buffer allocations; the
    // l5 getBlockHashValue twin uses a local buffer (named deviation).
}

// ---------------------------------------------------------------------------
// A4M-17: svt_aom_product_full_mode_decision_light_pd1
// (mode_decision.c:3752-3870).
// ---------------------------------------------------------------------------

// The reference's IMPLIES (definitions.h:484); debug-assert-only in the port.
#define IMPLIES_L16(a, b) (!(a) || (b))

// COMPOUND_AVERAGE (definitions.h:1238-1245, verbatim order).
constexpr std::int32_t kCompoundAverage = 0;
// SWITCHABLE (definitions.h:824-825: SWITCHABLE_FILTERS + 1 = BILINEAR + 1).
constexpr std::int32_t kSwitchableFilter = 4;

// tx_depth_to_tx_size (common_utils.c:95-114, verbatim table; the landed
// rd_cost.cpp carries the same table file-locally - the SYM1 module-boundary
// carry).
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

void productFullModeDecisionLightPd1(LightPd1Ctx* ctx, LightPd1CandBf* cand_bf, LightPd1Blk* out) {
    // mode_decision.c:3752-3870.
    LightPd1Cand* cand = cand_bf->cand;
    out->totalRate = cand_bf->totalRate;

    // Set common signals (INTER/INTRA): the reference memcpy's cand->block_mi.
    out->blockMi = cand->blockMi;
    out->txDepth = cand->txDepth;
    out->paletteSize[0] = out->paletteSize[1] = 0;

    // Set INTER mode signals
    if (isInterMode(cand->blockMi.mode)) {
        out->drlIndex = cand->drlIndex;
        assert(IMPLIES_L16(
            isInterCompoundMode(cand->blockMi.mode) &&
                out->blockMi.interinter_comp.type == kCompoundAverage,
            (out->blockMi.compGroupIdx == 0 && out->blockMi.compoundIdx == 1)));

        // Set MVs
        out->predmv[0] = static_cast<std::int32_t>(cand->predMv[0].as_int);
        if (hasSecondRef(&out->blockMi)) {
            out->predmv[1] = static_cast<std::int32_t>(cand->predMv[1].as_int);
        }

        const std::int32_t rf[2] = {out->blockMi.refFrame[0], out->blockMi.refFrame[1]};
        const std::int8_t ref_frame_type = av1RefFrameType(rf);
        // Store winning inter_mode_ctx in blk to avoid storing for all ref frames for EC
        out->interModeCtx = ctx->interModeCtx[ref_frame_type];
        // Store drl_ctx in blk to avoid storing final_ref_mv_stack for EC
        if (out->blockMi.mode == NEWMV || out->blockMi.mode == NEW_NEWMV) {
            for (std::uint8_t idx = 0; idx < 2; ++idx) {
                if (ctx->refMvCount[ref_frame_type] > idx + 1) {
                    out->drlCtx[idx] = static_cast<std::int8_t>(
                        av1DrlCtx(ctx->refMvStack[ref_frame_type], idx));
                } else {
                    out->drlCtx[idx] = -1;
                }
            }
        }

        if (haveNearmvInInterMode(out->blockMi.mode)) {
            // TODO(jingning): Temporary solution to compensate the NEARESTMV offset.
            for (std::uint8_t idx = 1; idx < 3; ++idx) {
                if (ctx->refMvCount[ref_frame_type] > idx + 1) {
                    out->drlCtxNear[idx - 1] = static_cast<std::int8_t>(
                        av1DrlCtx(ctx->refMvStack[ref_frame_type], idx));
                } else {
                    out->drlCtxNear[idx - 1] = -1;
                }
            }
        }
    } else { // Set INTRA mode signals
        cand->skipModeAllowed = false;
    }
    // Set TX and coeff-related data
    out->blockHasCoeff = (cand_bf->blockHasCoeff > 0) ? 1 : 0;
    out->cntNzCoeff = cand_bf->cntNzCoeff;

    // If skip_mode is allowed, and block has no coeffs, use skip_mode
    if (cand->skipModeAllowed) {
        out->blockMi.skipMode = static_cast<std::uint8_t>(out->blockMi.skipMode | !out->blockHasCoeff);
    }

    assert(IMPLIES_L16(ctx->interpolationFilter == kSwitchableFilter && out->blockMi.skipMode,
                       cand->blockMi.interpFilters == 0));
    if (out->blockMi.skipMode) {
        out->blockHasCoeff = 0;
        cand_bf->yHasCoeff = 0;
        cand_bf->uHasCoeff = 0;
        cand_bf->vHasCoeff = 0;
    }
    out->blockMi.skip = !out->blockHasCoeff;

    out->yHasCoeff = cand_bf->yHasCoeff;
    out->uHasCoeff = cand_bf->uHasCoeff;
    out->vHasCoeff = cand_bf->vHasCoeff;
    out->txType = cand->transformType;
    out->txTypeUv = cand->transformTypeUv;
    out->quantDcY = cand_bf->quantDcY;
    out->quantDcU = cand_bf->quantDcU;
    out->quantDcV = cand_bf->quantDcV;

    if (ctx->bypassEncdec) {
        out->eobY = cand_bf->eobY;
        out->eobU = cand_bf->eobU;
        out->eobV = cand_bf->eobV;

        const std::int32_t tx_size = kTxDepthToTxSize[out->txDepth][ctx->bsize];
        const int tx_width  = txSizeWide[tx_size];
        const int tx_height = txSizeHigh[tx_size];

        // only one TX unit, so no need to bitmask
        if (out->yHasCoeff) {
            std::int32_t* src_ptr = &cand_bf->quantYBuffer[0];
            std::int32_t* dst_ptr = ctx->quantizedCoeffY + ctx->codedAreaSb;
            std::memcpy(dst_ptr, src_ptr, tx_width * tx_height * sizeof(std::int32_t));
        }
        ctx->codedAreaSb += tx_width * tx_height;

        const std::int32_t tx_size_uv   = maxUvTxsize(ctx->bsize, 1, 1);
        const int tx_width_uv  = txSizeWide[tx_size_uv];
        const int tx_height_uv = txSizeHigh[tx_size_uv];
        // Cb
        if (out->uHasCoeff) {
            std::int32_t* src_ptr = &cand_bf->quantUBuffer[0];
            std::int32_t* dst_ptr = ctx->quantizedCoeffU + ctx->codedAreaSbUv;
            std::memcpy(dst_ptr, src_ptr, tx_width_uv * tx_height_uv * sizeof(std::int32_t));
        }

        // Cr
        if (out->vHasCoeff) {
            std::int32_t* src_ptr = &cand_bf->quantVBuffer[0];
            std::int32_t* dst_ptr = ctx->quantizedCoeffV + ctx->codedAreaSbUv;
            std::memcpy(dst_ptr, src_ptr, tx_width_uv * tx_height_uv * sizeof(std::int32_t));
        }
        ctx->codedAreaSbUv += tx_width_uv * tx_height_uv;
    }
}

}  // namespace l16_rdo




