#include "enc_prediction.h"

#include <cassert>
#include <cmath>
#include <cstring>

#include "blend.h"

namespace inter {

namespace {

// ref_type_to_list_idx, inter_prediction.h:505 (REFS_PER_FRAME + 1 = 8 rows).
const std::uint8_t kRefTypeToListIdx[8] = {0, 0, 0, 0, 0, 1, 1, 1};

// ref_type_to_ref_idx, inter_prediction.h:511.
const std::uint8_t kRefTypeToRefIdx[8] = {0, 0, 1, 2, 3, 0, 1, 2};

// convolve.h:22-:23.
constexpr int kRound0Bits = 3;
constexpr int kCompoundRound1Bits = 7;

// definitions.h:338-:346.
constexpr int kMaxSbSize = 128;               // MAX_SB_SIZE
constexpr int kMaxSbSquare = kMaxSbSize * kMaxSbSize; // MAX_SB_SQUARE
constexpr int kInterpolationOffset = 8;       // INTERPOLATION_OFFSET
constexpr int kPackedBufferSize =
    (kMaxSbSize + (kInterpolationOffset << 1)) * (kMaxSbSize + (kInterpolationOffset << 1));

// ALIGN_POWER_OF_TWO, definitions.h:996.
inline int alignPowerOfTwo(int value, int n) {
    return (value + ((1 << n) - 1)) & ~((1 << n) - 1);
}

// av1_is_valid_scale / av1_is_scaled, inter_prediction.h:161-:167 (the landed
// inter_prediction.cpp twins are TU-local; this 3-line replica is the SYM1
// precedent).
inline bool av1IsValidScale(const ScaleFactors* sf) {
    return sf->xScaleFp != kRefInvalidScale && sf->yScaleFp != kRefInvalidScale;
}

inline bool av1IsScaled(const ScaleFactors* sf) {
    return av1IsValidScale(sf) && (sf->xScaleFp != kRefNoScale || sf->yScaleFp != kRefNoScale);
}

// round helper, definitions.h:457-:468 (file-local, the SYM1 precedent).
inline std::int32_t roundPowerOfTwo(std::int64_t value, int n) {
    return (std::int32_t)((value + (((std::int64_t)1 << n) >> 1)) >> n);
}

// clamp, utility.h (the three-argument clamp).
inline int clampInt(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

// clip_pixel, definitions.h (the 8-bit clamp).
inline std::uint8_t clipPixel8(int value) {
    return (std::uint8_t)(value < 0 ? 0 : (value > 255 ? 255 : value));
}

} // namespace

// get_list_idx, inter_prediction.h:507-:509.
std::uint8_t getListIdx(std::uint8_t refType) {
    return kRefTypeToListIdx[refType];
}

// get_ref_frame_idx, inter_prediction.h:513-:515.
std::uint8_t getRefFrameIdx(std::uint8_t refType) {
    return kRefTypeToRefIdx[refType];
}

// svt_aom_get_recon_pic, enc_inter_prediction.c:25-:44.
PictureBufferDesc* getReconPic(const PictureControlSetGetPicCarrier& pcs, bool isHighbd) {
    PictureBufferDesc* reconPtr;
    if (!isHighbd) {
        if (pcs.ppcs->isRef) {
            reconPtr = pcs.ppcs->refPicWrapper->objectPtr->referencePicture;
        } else {
            reconPtr = pcs.ppcs->encDecPtr->reconPic; // OMK
        }
    } else {
        reconPtr = pcs.ppcs->encDecPtr->reconPic16bit;
    }

    // recon buffer is created in full resolution, it is resized to difference size
    // when reference scaling enabled. recon width and height should be adjusted to
    // upscaled render size
    if (reconPtr && (pcs.ppcs->renderWidth != reconPtr->width || pcs.ppcs->renderHeight != reconPtr->height)) {
        reconPtr->width = pcs.ppcs->renderWidth;
        reconPtr->height = pcs.ppcs->renderHeight;
    }
    return reconPtr;
}

// svt_aom_get_ref_pic_buffer, enc_inter_prediction.c:46-:53.
PictureBufferDesc* getRefPicBuffer(const PictureControlSetGetPicCarrier& pcs, int rf) {
    if (rf <= 0 /*INTRA_FRAME*/ || rf >= 8 /*REF_FRAMES*/) {
        return nullptr;
    }
    const std::uint8_t listIdx = getListIdx((std::uint8_t)rf);
    const std::uint8_t refIdx = getRefFrameIdx((std::uint8_t)rf);
    return pcs.refPicPtrArray[listIdx][refIdx]->objectPtr->referencePicture;
}

// get_conv_params_no_round, convolve.h:41-:66.
ConvolveParams getConvParamsNoRound(int doAverage, ConvBufType* dst, int dstStride, int isCompound, int bd) {
    ConvolveParams convParams;

    convParams.doAverage = doAverage;
    assert(!(doAverage && !isCompound));
    convParams.isCompound = isCompound;
    convParams.round0 = kRound0Bits;
    convParams.round1 = isCompound ? kCompoundRound1Bits : 2 * convolve::filterBits - convParams.round0;
    const int intbufrange = bd + convolve::filterBits - convParams.round0 + 2;
    if (intbufrange > 16) {
        convParams.round0 += intbufrange - 16;
        if (!isCompound) {
            convParams.round1 -= intbufrange - 16;
        }
    }
    convParams.dst = dst;
    convParams.dstStride = dstStride;
    convParams.useJntCompAvg = 0;
    convParams.fwdOffset = 0;
    convParams.bckOffset = 0;
    convParams.useDistWtdCompAvg = 0;

    return convParams;
}

// ---------- A3G3: the masked-compound chain ----------

// mi_size_wide_log2 / mi_size_high_log2, common_utils.c:211-:212.
const std::uint8_t miSizeWideLog2[22] = {0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 0, 2, 1, 3, 2, 4};
const std::uint8_t miSizeHighLog2[22] = {0, 1, 0, 1, 2, 1, 2, 3, 2, 3, 4, 3, 4, 5, 4, 5, 2, 0, 3, 1, 4, 2};

// diffwtd_mask_d16, C_DEFAULT/inter_prediction_c.c:15-:28.
static void diffwtdMaskD16(std::uint8_t* mask, int whichInverse, int maskBase, const ConvBufType* src0,
                           int src0Stride, const ConvBufType* src1, int src1Stride, int h, int w,
                           const ConvolveParams* convParams, int bd) {
    const int round = 2 * convolve::filterBits - convParams->round0 - convParams->round1 + (bd - 8);
    int i, j, m, diff;
    for (i = 0; i < h; ++i) {
        for (j = 0; j < w; ++j) {
            diff = std::abs((int)src0[i * src0Stride + j] - (int)src1[i * src1Stride + j]);
            diff = roundPowerOfTwo(diff, round);
            m = maskBase + (diff / (1 << kDiffFactorLog2) /* DIFF_FACTOR */);
            m = m < 0 ? 0 : (m > kAomBlendA64MaxAlpha ? kAomBlendA64MaxAlpha : m);
            mask[i * w + j] = (std::uint8_t)(whichInverse ? kAomBlendA64MaxAlpha - m : m);
        }
    }
}

// svt_av1_build_compound_diffwtd_mask_d16_c, C_DEFAULT/inter_prediction_c.c
// :30-:43.
void buildCompoundDiffwtdMaskD16(std::uint8_t* mask, int maskType, const ConvBufType* src0, int src0Stride,
                                 const ConvBufType* src1, int src1Stride, int h, int w,
                                 const ConvolveParams* convParams, int bd) {
    switch (maskType) {
    case Diffwtd38:
        diffwtdMaskD16(mask, 0, 38, src0, src0Stride, src1, src1Stride, h, w, convParams, bd);
        break;
    case Diffwtd38Inv:
        diffwtdMaskD16(mask, 1, 38, src0, src0Stride, src1, src1Stride, h, w, convParams, bd);
        break;
    default:
        assert(0);
    }
}

// av1_get_compound_type_mask, inter_prediction.c:2343-:2356.
const std::uint8_t* getCompoundTypeMask(const InterInterCompoundData* compData, std::uint8_t* segMask, int bsize) {
    assert(isMaskedCompoundType(compData->type));
    (void)bsize;
    switch (compData->type) {
    case CompoundWedge:
        return getContiguousSoftMask(compData->wedgeIndex, compData->wedgeSign, bsize);
    case CompoundDiffwtd:
        return segMask;
    default:
        assert(0);
        return nullptr;
    }
}

// svt_aom_build_masked_compound_no_round, inter_prediction.c:2358-:2399.
void buildMaskedCompoundNoRound(std::uint8_t* dst, int dstStride, const ConvBufType* src0, int src0Stride,
                                const ConvBufType* src1, int src1Stride, const InterInterCompoundData* compData,
                                std::uint8_t* segMask, int bsize, int h, int w, const ConvolveParams* convParams,
                                std::uint8_t bitDepth, bool is16bit) {
    // Derive subsampling from h and w passed in. May be refactored to
    // pass in subsampling factors directly.
    const int subh = (2 << miSizeHighLog2[bsize]) == h;
    const int subw = (2 << miSizeWideLog2[bsize]) == w;
    const std::uint8_t* mask = getCompoundTypeMask(compData, segMask, bsize);

    if (is16bit) {
        blendA64D16MaskHighbd((std::uint16_t*)dst, dstStride, src0, src0Stride, src1, src1Stride, mask,
                              kBlockSizeWide[bsize], w, h, subw, subh, convParams, bitDepth);
    } else {
        blendA64D16MaskLowbd(dst, dstStride, src0, src0Stride, src1, src1Stride, mask, kBlockSizeWide[bsize], w, h,
                             subw, subh, convParams);
    }
}

// av1_make_masked_scaled_inter_predictor, enc_inter_prediction.c:77-:195.
void makeMaskedScaledInterPredictor(const std::uint8_t* srcPtr, const std::uint8_t* srcPtr2b, std::uint32_t srcStride,
                                    std::uint8_t* dstPtr, std::uint32_t dstStride, int bsize, std::uint8_t bwidth,
                                    std::uint8_t bheight, std::uint32_t interpFilters, const SubpelParams* subpelParams,
                                    const ScaleFactors* sf, ConvolveParams* convParams,
                                    const InterInterCompoundData* compData, std::uint8_t* segMask,
                                    std::uint8_t bitdepth, std::uint8_t plane, std::uint8_t useIntrabc,
                                    std::uint8_t is16bit, Pack2dFn pack2d) {
    //We come here when we have a prediction done using regular path for the ref0 stored in conv_param.dst.
    //use regular path to generate a prediction for ref1 into  a temporary buffer,
    //then  blend that temporary buffer with that from the first reference.
    alignas(32) std::uint8_t tmpBuf[2 * kMaxSbSquare];
    const int tmpBufStride = kMaxSbSize;

    ConvBufType* orgDst = convParams->dst; //save the ref0 prediction pointer
    int orgDstStride = convParams->dstStride;
    ConvBufType* tmpBuf16 = (ConvBufType*)tmpBuf;
    convParams->dst = tmpBuf16;
    convParams->dstStride = tmpBufStride;
    assert(convParams->doAverage == 0);

    if (bitdepth > 8 || is16bit) {
        // for super-res, the reference frame block might be 2x than predictor in maximum
        // for reference scaling, it might be 4x since both width and height is scaled 2x
        // should pack enough buffer for scaled reference
        alignas(16) std::uint16_t src16[kPackedBufferSize * 4];
        const std::uint16_t* srcPtr10b;
        std::int32_t srcStride16;
        if (srcPtr2b) {
            // pack the reference into temp 16bit buffer
            std::uint8_t offset = kInterpolationOffset;
            std::uint32_t widthScale = 1;
            std::uint32_t heightScale = 1;
            if (av1IsScaled(sf)) {
                widthScale = sf->xScaleFp != kRefNoScale ? 2 : 1;
                heightScale = sf->yScaleFp != kRefNoScale ? 2 : 1;
            }
            // optimize stride from MAX_SB_SIZE to bwidth to minimum the block buffer size
            srcStride16 = bwidth * widthScale + (offset << 1);
            // 16-byte align of src16
            if (srcStride16 % 8) {
                srcStride16 = alignPowerOfTwo(srcStride16, 3);
            }

            packBlock(srcPtr - offset - (offset * (std::int32_t)srcStride), (std::uint32_t)srcStride,
                      srcPtr2b - offset - (offset * (std::int32_t)srcStride), (std::uint32_t)srcStride, src16,
                      (std::uint32_t)srcStride16, bwidth * widthScale + (offset << 1),
                      bheight * heightScale + (offset << 1), pack2d);
            srcPtr10b = src16 + offset + (offset * srcStride16);
        } else {
            srcPtr10b = (const std::uint16_t*)srcPtr;
            srcStride16 = (std::int32_t)srcStride;
        }
        highbdInterPredictor(srcPtr10b, srcStride16, (std::uint16_t*)dstPtr, (std::int32_t)dstStride, subpelParams, sf,
                             bwidth, bheight, convParams, interpFilters, useIntrabc, bitdepth);
    } else {
        interPredictor(srcPtr, (std::int32_t)srcStride, dstPtr, (std::int32_t)dstStride, subpelParams, sf, bwidth,
                       bheight, convParams, interpFilters, useIntrabc);
    }

    if (!plane && compData->type == CompoundDiffwtd) {
        //CHKN  for DIFF: need to compute the mask  comp_data->seg_mask is the output computed from the two preds org_dst and tmp_buf16
        //for WEDGE the mask is fixed from the table based on wedge_sign/index
        buildCompoundDiffwtdMaskD16(segMask, compData->maskType, orgDst, orgDstStride, tmpBuf16, tmpBufStride, bheight,
                                    bwidth, convParams, bitdepth);
    }

    buildMaskedCompoundNoRound(dstPtr, (int)dstStride, orgDst, orgDstStride, tmpBuf16, tmpBufStride, compData, segMask,
                               bsize, bheight, bwidth, convParams, bitdepth, is16bit != 0);
}

// av1_make_masked_warp_inter_predictor, enc_inter_prediction.c:1638-:1713.
void makeMaskedWarpInterPredictor(const std::uint8_t* srcPtr, const std::uint8_t* src2bPtr, std::uint32_t srcStride,
                                  std::uint16_t bufWidth, std::uint16_t bufHeight, std::uint8_t* dstPtr,
                                  std::uint32_t dstStride, int bsize, std::uint8_t bwidth, std::uint8_t bheight,
                                  ConvolveParams* convParams, const InterInterCompoundData* compData,
                                  std::uint8_t* segMask, std::uint8_t bitdepth, std::uint8_t plane,
                                  std::uint16_t puOriginX, std::uint16_t puOriginY,
                                  l17_inter::WarpedMotionParams* wmParamsL1, bool is16bit) {
    //We come here when we have a prediction done using regular path for the ref0 stored in conv_param.dst.
    //use regular path to generate a prediction for ref1 into  a temporary buffer,
    //then  blend that temporary buffer with that from the first reference.
    alignas(32) std::uint8_t tmpBuf[2 * kMaxSbSquare];
    std::uint8_t* tmpDst = tmpBuf;
    const int tmpBufStride = kMaxSbSize;

    ConvBufType* orgDst = convParams->dst; //save the ref0 prediction pointer
    int orgDstStride = convParams->dstStride;
    ConvBufType* tmpBuf16 = (ConvBufType*)tmpBuf;
    convParams->dst = tmpBuf16;
    convParams->dstStride = tmpBufStride;
    assert(convParams->doAverage == 0);

    std::uint8_t ssX = plane == 0 ? 0 : 1; // subsamplings
    std::uint8_t ssY = plane == 0 ? 0 : 1;

    // svt_av1_warp_plane dispatch (warped_motion.c:868-:904): the use_hbd arm
    // runs highbdWarpPlane over the packed 8-bit/2-bit reference planes; the
    // 8-bit arm runs the landed warpPlane.
    if (is16bit) {
        assert(src2bPtr != nullptr);
        l17_inter::av1WarpPlane(wmParamsL1, 1, bitdepth, srcPtr, src2bPtr, (int)bufWidth,
                                      (int)bufHeight, (int)srcStride, tmpDst, puOriginX, puOriginY, bwidth,
                                      bheight, kMaxSbSquare, ssX, ssY, convParams);
    } else {
        l17_inter::av1WarpPlane(wmParamsL1, 0, 8, srcPtr, nullptr, (int)bufWidth, (int)bufHeight,
                                      (int)srcStride, tmpDst, puOriginX, puOriginY, bwidth, bheight,
                                      kMaxSbSquare, ssX, ssY, convParams);
    }

    if (!plane && compData->type == CompoundDiffwtd) {
        //CHKN  for DIFF: need to compute the mask  comp_data->seg_mask is the output computed from the two preds org_dst and tmp_buf16
        //for WEDGE the mask is fixed from the table based on wedge_sign/index
        buildCompoundDiffwtdMaskD16(segMask, compData->maskType, orgDst, orgDstStride, tmpBuf16, tmpBufStride, bheight,
                                    bwidth, convParams, bitdepth);
    }

    buildMaskedCompoundNoRound(dstPtr, (int)dstStride, orgDst, orgDstStride, tmpBuf16, tmpBufStride, compData, segMask,
                               bsize, bheight, bwidth, convParams, bitdepth, is16bit);
    convParams->dst = nullptr; // null out the pointer to avoid misuse
}

// svt_aom_enc_make_inter_predictor, enc_inter_prediction.c:2509-:2680.
void encMakeInterPredictor(int superBlockSize, const std::uint8_t* srcPtr, const std::uint8_t* srcPtr2b,
                           std::uint8_t* dstPtr, std::int16_t preY, std::int16_t preX, Mv mv, const ScaleFactors* sf,
                           ConvolveParams* convParams, std::uint32_t interpFilters,
                           const InterInterCompoundData* interinterComp, std::uint8_t* segMask,
                           std::uint16_t frameWidth, std::uint16_t frameHeight, std::uint8_t blkWidth,
                           std::uint8_t blkHeight, int bsize, int mbToLeftEdge, int mbToRightEdge, int mbToTopEdge,
                           int mbToBottomEdge, std::int32_t srcStride, std::int32_t dstStride, std::uint8_t plane,
                           std::uint32_t ssY, std::uint32_t ssX, std::uint8_t bitDepth, std::uint8_t useIntrabc,
                           std::uint8_t isMaskedCompound, std::uint8_t is16bit, bool isWm,
                           l17_inter::WarpedMotionParams* wmParams, Pack2dFn pack2d) {
    if (isWm) {
        if (isMaskedCompound) {
            convParams->doAverage = 0;
            makeMaskedWarpInterPredictor(srcPtr, srcPtr2b, (std::uint32_t)srcStride, frameWidth >> ssX,
                                         frameHeight >> ssY, dstPtr, (std::uint32_t)dstStride, bsize, blkWidth,
                                         blkHeight, convParams, interinterComp, segMask, bitDepth, plane,
                                         (std::uint16_t)preX, (std::uint16_t)preY, wmParams, is16bit != 0);
            return;
        }
        // svt_av1_warp_plane dispatch (warped_motion.c:868-:904).
        if (is16bit) {
            assert(srcPtr2b != nullptr);
            l17_inter::av1WarpPlane(wmParams, 1, bitDepth, srcPtr, srcPtr2b, (int)(frameWidth >> ssX),
                                         (int)(frameHeight >> ssY), srcStride, dstPtr, preX, preY, blkWidth,
                                         blkHeight, dstStride, (int)ssX, (int)ssY, convParams);
        } else {
            l17_inter::av1WarpPlane(wmParams, 0, 8, srcPtr, nullptr, (int)(frameWidth >> ssX),
                                         (int)(frameHeight >> ssY), srcStride, dstPtr, preX, preY, blkWidth,
                                         blkHeight, dstStride, (int)ssX, (int)ssY, convParams);
        }
    } else {
        SubpelParams subpelParams;
        std::int32_t posY, posX;

        computeSubpelParams(superBlockSize, preY, preX, mv, sf, frameWidth, frameHeight, blkWidth, blkHeight,
                            mbToLeftEdge, mbToRightEdge, mbToTopEdge, mbToBottomEdge, ssY, ssX, &subpelParams, &posY,
                            &posX);

        const std::uint8_t* srcMod;
        const std::uint8_t* srcMod2b = nullptr;
        if (srcPtr2b) {
            srcMod = srcPtr + (posX + (posY * srcStride));
            srcMod2b = srcPtr2b + (posX + (posY * srcStride));
        } else {
            srcMod = srcPtr + ((posX + (posY * srcStride)) * (1 << is16bit));
        }
        if (isMaskedCompound) {
            convParams->doAverage = 0;
            makeMaskedScaledInterPredictor(srcMod, srcMod2b, (std::uint32_t)srcStride, dstPtr, (std::uint32_t)dstStride,
                                           bsize, blkWidth, blkHeight, interpFilters, &subpelParams, sf, convParams,
                                           interinterComp, segMask, bitDepth, plane ? 1 : 0, useIntrabc, is16bit,
                                           pack2d);
            return;
        }
        if (is16bit) {
            // for super-res, the reference frame block might be 2x than predictor in maximum
            // for reference scaling, it might be 4x since both width and height is scaled 2x
            // should pack enough buffer for scaled reference
            alignas(16) std::uint16_t src16[kPackedBufferSize * 4];
            const std::uint16_t* src16Ptr;
            std::int32_t srcStride16;
            if (srcPtr2b) {
                // pack the reference into temp 16bit buffer
                std::uint8_t offset = kInterpolationOffset;
                std::uint32_t widthScale = 1;
                std::uint32_t heightScale = 1;
                if (av1IsScaled(sf)) {
                    widthScale = sf->xScaleFp != kRefNoScale ? 2 : 1;
                    heightScale = sf->yScaleFp != kRefNoScale ? 2 : 1;
                }
                // optimize stride from MAX_SB_SIZE to blk_width to minimum the block buffer size
                srcStride16 = blkWidth * widthScale + (offset << 1);
                // 16-byte align of src16
                if (srcStride16 % 8) {
                    srcStride16 = alignPowerOfTwo(srcStride16, 3);
                }

                packBlock(srcMod - offset - (offset * srcStride), (std::uint32_t)srcStride,
                          srcMod2b - offset - (offset * srcStride), (std::uint32_t)srcStride, src16,
                          (std::uint32_t)srcStride16, blkWidth * widthScale + (offset << 1),
                          blkHeight * heightScale + (offset << 1), pack2d);
                src16Ptr = src16 + offset + (offset * srcStride16);
            } else {
                src16Ptr = (const std::uint16_t*)srcMod;
                srcStride16 = srcStride;
            }
            highbdInterPredictor(src16Ptr, srcStride16, (std::uint16_t*)dstPtr, dstStride, &subpelParams, sf, blkWidth,
                                 blkHeight, convParams, interpFilters, useIntrabc, bitDepth);
        } else {
            interPredictor(srcMod, srcStride, dstPtr, dstStride, &subpelParams, sf, blkWidth, blkHeight, convParams,
                           interpFilters, useIntrabc);
        }
    }
}

// enc_make_inter_predictor_pd0, enc_inter_prediction.c:2503-:2507.
void encMakeInterPredictorPd0(const std::uint8_t* src, std::uint8_t* dst, SubpelParams* subpelParams,
                              ConvolveParams* convParams, std::uint8_t blkWidth, std::uint8_t blkHeight,
                              std::int32_t srcStride, std::int32_t dstStride) {
    interPredictorPd0(src, srcStride, dst, dstStride, blkWidth, blkHeight, subpelParams, convParams);
}

// ---------- A3G4: the OBMC chain ----------

// max_neighbor_obmc, enc_inter_prediction.c:707.
const int kMaxNeighborObmc[6] = {0, 1, 2, 3, 4, 4};

// av1_setup_build_prediction_by_above_pred, enc:773-:783.
void obmcSetupBuildPredictionByAbovePred(ObmcXd* xd, int relMiCol, std::uint8_t aboveMiWidth, const ObmcNbMi* aboveMbmi,
                                         BuildPredictionCtxt* ctxt) {
    const int aboveMiCol = ctxt->miCol + relMiCol;

    //use above mbmi  to set up the reference object from where to read
    ctxt->mv = aboveMbmi->mv0;
    ctxt->refPicList0 = getRefPicBuffer(*ctxt->pcs, aboveMbmi->refFrame0);
    xd->mbToLeftEdge = 8 * kMiSize * (-aboveMiCol);
    xd->mbToRightEdge = ctxt->mbToFarEdge + (xd->n4W - relMiCol - aboveMiWidth) * kMiSize * 8;
}

// av1_setup_build_prediction_by_left_pred, enc:785-:793.
void obmcSetupBuildPredictionByLeftPred(ObmcXd* xd, int relMiRow, std::uint8_t leftMiHeight, const ObmcNbMi* leftMbmi,
                                        BuildPredictionCtxt* ctxt) {
    const int leftMiRow = ctxt->miRow + relMiRow;

    ctxt->mv = leftMbmi->mv0;
    ctxt->refPicList0 = getRefPicBuffer(*ctxt->pcs, leftMbmi->refFrame0);
    xd->mbToTopEdge = 8 * kMiSize * (-leftMiRow);
    xd->mbToBottomEdge = ctxt->mbToFarEdge + (xd->n4H - relMiRow - leftMiHeight) * kMiSize * 8;
}

// get_single_prediction_for_obmc_luma_hbd, enc:795-:855 /
// get_single_prediction_for_obmc_luma, enc:962-:1020.
void getSinglePredictionForObmcLuma(int superBlockSize, std::uint32_t interpFilters, const ObmcXd& xd, Mv mv,
                                    std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth,
                                    std::uint8_t bheight, PictureBufferDesc* refPicList0,
                                    PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                                    std::uint16_t dstOriginY, std::uint16_t* obmcConvBuf, bool is16bit) {
    const std::uint8_t isCompound = 0;
    const std::uint8_t bitDepth = is16bit ? (std::uint8_t)refPicList0->bitDepth : 8;

    //List0-Y
    assert(refPicList0 != nullptr);
    const std::int32_t srcStride = refPicList0->yStride;
    const std::int32_t dstStride = predictionPtr->yStride;
    ConvolveParams convParams = getConvParamsNoRound(0, obmcConvBuf, superBlockSize, isCompound, bitDepth);

    ScaleFactors sf;
    setupScaleFactorsForFrame(&sf, refPicList0->width, refPicList0->height, predictionPtr->width, predictionPtr->height);
    const std::uint8_t* srcPtr8b = refPicList0->yBuffer;
    const std::uint8_t* srcPtr2b = refPicList0->yBufferBitInc;
    std::uint8_t* dstPtr = predictionPtr->yBuffer + dstOriginX + (dstOriginY)*predictionPtr->yStride;

    encMakeInterPredictor(superBlockSize, srcPtr8b, srcPtr2b, dstPtr, (std::int16_t)puOriginY,
                          (std::int16_t)puOriginX, mv, &sf, &convParams, interpFilters, nullptr, nullptr,
                          (std::uint16_t)refPicList0->width, (std::uint16_t)refPicList0->height, bwidth, bheight, xd.bsize, xd.mbToLeftEdge,
                          xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, srcStride, dstStride,
                          0, // plane
                          0, // ss_y
                          0, // ss_x
                          bitDepth, 0, // use_intrabc
                          0, // is_masked_compound
                          is16bit ? 1 : 0, false, nullptr, nullptr /* pack2d */);
}

// get_single_prediction_for_obmc_chroma_hbd, enc:857-:960 /
// get_single_prediction_for_obmc_chroma, enc:1022-:1122.
void getSinglePredictionForObmcChroma(int superBlockSize, std::uint32_t interpFilters, const ObmcXd& xd, Mv mv,
                                      std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth,
                                      std::uint8_t bheight, PictureBufferDesc* refPicList0,
                                      PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                                      std::uint16_t dstOriginY, int ssX, int ssY, std::uint16_t* obmcConvBuf,
                                      bool is16bit) {
    const std::uint8_t isCompound = 0;
    const std::uint8_t bitDepth = is16bit ? (std::uint8_t)refPicList0->bitDepth : 8;

    assert(refPicList0 != nullptr);
    //List0-Cb
    std::int32_t srcStride = refPicList0->uStride;
    std::int32_t dstStride = predictionPtr->uStride;
    ConvolveParams convParams = getConvParamsNoRound(0, obmcConvBuf, superBlockSize >> ssX, isCompound, bitDepth);

    ScaleFactors sf;
    setupScaleFactorsForFrame(&sf, refPicList0->width, refPicList0->height, predictionPtr->width, predictionPtr->height);
    const int puOriginYChroma = roundUv(puOriginY) >> ssY;
    const int puOriginXChroma = roundUv(puOriginX) >> ssX;

    const std::uint8_t* srcPtr8b = refPicList0->uBuffer;
    const std::uint8_t* srcPtr2b = refPicList0->uBufferBitInc;
    std::uint8_t* dstPtr = predictionPtr->uBuffer + (roundUv(dstOriginX) >> ssX) +
        (roundUv(dstOriginY) >> ssY) * predictionPtr->uStride;

    encMakeInterPredictor(superBlockSize, srcPtr8b, srcPtr2b, dstPtr, (std::int16_t)puOriginYChroma,
                          (std::int16_t)puOriginXChroma, mv, &sf, &convParams, interpFilters, nullptr, nullptr,
                          (std::uint16_t)refPicList0->width, (std::uint16_t)refPicList0->height, bwidth, bheight, xd.bsize, xd.mbToLeftEdge,
                          xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, srcStride, dstStride,
                          1, // plane
                          (std::uint32_t)ssY, (std::uint32_t)ssX, bitDepth, 0, 0, is16bit ? 1 : 0, false, nullptr,
                          nullptr /* pack2d */);

    //List0-Cr
    srcStride = refPicList0->vStride;
    dstStride = predictionPtr->vStride;
    convParams = getConvParamsNoRound(0, obmcConvBuf, superBlockSize >> ssX, isCompound, bitDepth);

    srcPtr8b = refPicList0->vBuffer;
    srcPtr2b = refPicList0->vBufferBitInc;
    dstPtr = predictionPtr->vBuffer + (roundUv(dstOriginX) >> ssX) + (roundUv(dstOriginY) >> ssY) * predictionPtr->vStride;
    encMakeInterPredictor(superBlockSize, srcPtr8b, srcPtr2b, dstPtr, (std::int16_t)puOriginYChroma,
                          (std::int16_t)puOriginXChroma, mv, &sf, &convParams, interpFilters, nullptr, nullptr,
                          (std::uint16_t)refPicList0->width, (std::uint16_t)refPicList0->height, bwidth, bheight, xd.bsize, xd.mbToLeftEdge,
                          xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, srcStride, dstStride,
                          2, // plane
                          (std::uint32_t)ssY, (std::uint32_t)ssX, bitDepth, 0, 0, is16bit ? 1 : 0, false, nullptr,
                          nullptr /* pack2d */);
}

namespace {

// build_prediction_by_above_pred, enc:1124-:1230 (the foreach visitor).
void buildPredictionByAbovePred(std::uint8_t is16bit, void* xdVoid, int relMiCol, std::uint8_t aboveMiWidth,
                                const ObmcNbMi* aboveMbmi, void* funCtxt) {
    BuildPredictionCtxt* ctxt = (BuildPredictionCtxt*)funCtxt;
    ObmcXd* xd = (ObmcXd*)xdVoid;
    const int aboveMiCol = ctxt->miCol + relMiCol;
    obmcSetupBuildPredictionByAbovePred(xd, relMiCol, aboveMiWidth, aboveMbmi, ctxt);

    ctxt->predictionPtr.yBuffer = ctxt->tmpBuf[0];
    ctxt->predictionPtr.uBuffer = ctxt->tmpBuf[1];
    ctxt->predictionPtr.vBuffer = ctxt->tmpBuf[2];
    ctxt->predictionPtr.yStride = ctxt->tmpStride[0];
    ctxt->predictionPtr.uStride = ctxt->tmpStride[1];
    ctxt->predictionPtr.vStride = ctxt->tmpStride[2];
    ctxt->predictionPtr.width = (std::uint16_t)ctxt->tmpWidth;
    ctxt->predictionPtr.height = (std::uint16_t)ctxt->tmpHeight;

    ctxt->dstOriginX = (std::uint16_t)(relMiCol << kMiSizeLog2);
    ctxt->dstOriginY = 0;

    const int miX = aboveMiCol << kMiSizeLog2;
    const int miY = ctxt->miRow << kMiSizeLog2;

    const int bsize = xd->bsize;
    const int startPlane = (ctxt->componentMask & kPicBufDescLumaMask) ? 0 : 1;
    const int endPlane = (ctxt->componentMask & kPicBufDescChromaMask) ? 2 : 1;
    for (int j = startPlane; j < endPlane; ++j) {
        const int subsamplingX = j > 0 ? ctxt->ssX : 0;
        const int subsamplingY = j > 0 ? ctxt->ssY : 0;

        const int bw = (aboveMiWidth * kMiSize) >> subsamplingX;
        const int bh = clampInt(kBlockSizeHigh[bsize] >> (subsamplingY + 1), 4,
                                kBlockSizeHigh[12 /*BLOCK_64X64*/] >> (subsamplingY + 1));

        if (skipU4x4PredInObmc(bsize, 0, subsamplingX, subsamplingY)) {
            continue;
        }

        if (j == 0) {
            getSinglePredictionForObmcLuma(ctxt->superBlockSize, aboveMbmi->interpFilters, *xd, ctxt->mv,
                                           (std::uint16_t)miX, (std::uint16_t)miY, (std::uint8_t)bw,
                                           (std::uint8_t)bh, ctxt->refPicList0, &ctxt->predictionPtr,
                                           ctxt->dstOriginX, ctxt->dstOriginY, ctxt->obmcConvBuf, is16bit != 0);
        } else {
            getSinglePredictionForObmcChroma(ctxt->superBlockSize, aboveMbmi->interpFilters, *xd, ctxt->mv, (std::uint16_t)miX,
                                             (std::uint16_t)miY, (std::uint8_t)bw, (std::uint8_t)bh,
                                             ctxt->refPicList0, &ctxt->predictionPtr, ctxt->dstOriginX,
                                             ctxt->dstOriginY, ctxt->ssX, ctxt->ssY, ctxt->obmcConvBuf, is16bit != 0);
        }
    }
}

// build_prediction_by_left_pred, enc:1232-:1337 (the foreach visitor).
void buildPredictionByLeftPred(std::uint8_t is16bit, void* xdVoid, int relMiRow, std::uint8_t leftMiHeight,
                               const ObmcNbMi* leftMbmi, void* funCtxt) {
    BuildPredictionCtxt* ctxt = (BuildPredictionCtxt*)funCtxt;
    ObmcXd* xd = (ObmcXd*)xdVoid;
    const int leftMiRow = ctxt->miRow + relMiRow;
    obmcSetupBuildPredictionByLeftPred(xd, relMiRow, leftMiHeight, leftMbmi, ctxt);

    const int miX = ctxt->miCol << kMiSizeLog2;
    const int miY = leftMiRow << kMiSizeLog2;

    ctxt->predictionPtr.yBuffer = ctxt->tmpBuf[0];
    ctxt->predictionPtr.uBuffer = ctxt->tmpBuf[1];
    ctxt->predictionPtr.vBuffer = ctxt->tmpBuf[2];
    ctxt->predictionPtr.yStride = ctxt->tmpStride[0];
    ctxt->predictionPtr.uStride = ctxt->tmpStride[1];
    ctxt->predictionPtr.vStride = ctxt->tmpStride[2];
    ctxt->predictionPtr.width = (std::uint16_t)ctxt->tmpWidth;
    ctxt->predictionPtr.height = (std::uint16_t)ctxt->tmpHeight;

    ctxt->dstOriginX = 0;
    ctxt->dstOriginY = (std::uint16_t)(relMiRow << kMiSizeLog2);

    const int bsize = xd->bsize;
    const int startPlane = (ctxt->componentMask & kPicBufDescLumaMask) ? 0 : 1;
    const int endPlane = (ctxt->componentMask & kPicBufDescChromaMask) ? 2 : 1;
    for (int j = startPlane; j < endPlane; ++j) {
        const int subsamplingX = j > 0 ? ctxt->ssX : 0;
        const int subsamplingY = j > 0 ? ctxt->ssY : 0;

        const int bw = clampInt(kBlockSizeWide[bsize] >> (subsamplingX + 1), 4,
                                kBlockSizeWide[12 /*BLOCK_64X64*/] >> (subsamplingX + 1));
        const int bh = (leftMiHeight << kMiSizeLog2) >> subsamplingY;

        if (skipU4x4PredInObmc(bsize, 1, subsamplingX, subsamplingY)) {
            continue;
        }

        if (j == 0) {
            getSinglePredictionForObmcLuma(ctxt->superBlockSize, leftMbmi->interpFilters, *xd, ctxt->mv, (std::uint16_t)miX,
                                           (std::uint16_t)miY, (std::uint8_t)bw, (std::uint8_t)bh, ctxt->refPicList0,
                                           &ctxt->predictionPtr, ctxt->dstOriginX, ctxt->dstOriginY,
                                           ctxt->obmcConvBuf, is16bit != 0);
        } else {
            getSinglePredictionForObmcChroma(ctxt->superBlockSize, leftMbmi->interpFilters, *xd, ctxt->mv, (std::uint16_t)miX,
                                             (std::uint16_t)miY, (std::uint8_t)bw, (std::uint8_t)bh,
                                             ctxt->refPicList0, &ctxt->predictionPtr, ctxt->dstOriginX,
                                             ctxt->dstOriginY, ctxt->ssX, ctxt->ssY, ctxt->obmcConvBuf, is16bit != 0);
        }
    }
}

} // namespace

// build_prediction_by_above_preds, enc:1339-:1382.
void buildPredictionByAbovePreds(std::uint32_t componentMask, int bsize, const PictureControlSetGetPicCarrier* pcs,
                                 int superBlockSize, int tmpWidth, int tmpHeight, ObmcXd* xd, int miRow, int miCol,
                                 std::uint8_t* tmpBuf[3], int tmpStride[3], std::uint8_t is16bit,
                                 std::uint16_t* obmcConvBuf, int miCols, int miRows, int ssX, int ssY) {
    if (!xd->upAvailable) {
        return;
    }

    // Adjust mb_to_bottom_edge to have the correct value for the OBMC
    // prediction block. This is half the height of the original block,
    // except for 128-wide blocks, where we only use a height of 32.
    const int thisHeight = xd->n4H * kMiSize;
    const int predHeight = clampInt(thisHeight / 2, 0, 32);
    xd->mbToBottomEdge += (thisHeight - predHeight) * 8;

    BuildPredictionCtxt ctxt{};

    ctxt.superBlockSize = superBlockSize;
    ctxt.miCols = miCols;
    ctxt.miRows = miRows;
    ctxt.miRow = miRow;
    ctxt.miCol = miCol;
    ctxt.tmpBuf[0] = tmpBuf[0];
    ctxt.tmpBuf[1] = tmpBuf[1];
    ctxt.tmpBuf[2] = tmpBuf[2];
    ctxt.tmpWidth = tmpWidth;
    ctxt.tmpHeight = tmpHeight;
    ctxt.tmpStride[0] = tmpStride[0];
    ctxt.tmpStride[1] = tmpStride[1];
    ctxt.tmpStride[2] = tmpStride[2];
    ctxt.mbToFarEdge = xd->mbToRightEdge;
    ctxt.ssX = ssX;
    ctxt.ssY = ssY;

    ctxt.pcs = pcs;
    ctxt.componentMask = componentMask;
    ctxt.obmcConvBuf = obmcConvBuf;
    xd->bsize = bsize;

    foreachOverlappableNbAbove(is16bit, miCols, xd, miCol, kMaxNeighborObmc[miSizeWideLog2[bsize]],
                               buildPredictionByAbovePred, &ctxt);

    xd->mbToLeftEdge = -((miCol * kMiSize) * 8);
    xd->mbToRightEdge = ctxt.mbToFarEdge;
    xd->mbToBottomEdge -= (thisHeight - predHeight) * 8;
}

// build_prediction_by_left_preds, enc:1384-:1428.
void buildPredictionByLeftPreds(std::uint32_t componentMask, int bsize, const PictureControlSetGetPicCarrier* pcs,
                                int superBlockSize, int tmpWidth, int tmpHeight, ObmcXd* xd, int miRow, int miCol,
                                std::uint8_t* tmpBuf[3], int tmpStride[3], std::uint8_t is16bit,
                                std::uint16_t* obmcConvBuf, int miCols, int miRows, int ssX, int ssY) {
    if (!xd->leftAvailable) {
        return;
    }

    // Adjust mb_to_right_edge to have the correct value for the OBMC
    // prediction block. This is half the width of the original block,
    // except for 128-wide blocks, where we only use a width of 32.
    const int thisWidth = xd->n4W * kMiSize;
    const int predWidth = clampInt(thisWidth / 2, 0, 32);
    xd->mbToRightEdge += (thisWidth - predWidth) * 8;

    BuildPredictionCtxt ctxt{};

    ctxt.superBlockSize = superBlockSize;
    ctxt.miCols = miCols;
    ctxt.miRows = miRows;
    ctxt.miRow = miRow;
    ctxt.miCol = miCol;
    ctxt.tmpBuf[0] = tmpBuf[0];
    ctxt.tmpBuf[1] = tmpBuf[1];
    ctxt.tmpBuf[2] = tmpBuf[2];
    ctxt.tmpWidth = tmpWidth;
    ctxt.tmpHeight = tmpHeight;
    ctxt.tmpStride[0] = tmpStride[0];
    ctxt.tmpStride[1] = tmpStride[1];
    ctxt.tmpStride[2] = tmpStride[2];
    ctxt.mbToFarEdge = xd->mbToBottomEdge;
    ctxt.ssX = ssX;
    ctxt.ssY = ssY;

    ctxt.pcs = pcs;
    ctxt.componentMask = componentMask;
    ctxt.obmcConvBuf = obmcConvBuf;

    xd->bsize = bsize;

    foreachOverlappableNbLeft(is16bit, miRows, xd, miRow, kMaxNeighborObmc[miSizeHighLog2[bsize]],
                              buildPredictionByLeftPred, &ctxt);

    xd->mbToTopEdge = -((miRow * kMiSize) * 8);
    xd->mbToRightEdge -= (thisWidth - predWidth) * 8;
    xd->mbToBottomEdge = ctxt.mbToFarEdge;
}

// svt_aom_highbd_blend_a64_vmask_16bit_c, inter_prediction.c (the OBMC 16-bit
// overlap twin; the 8-bit twins are the A3G1 blendA64Vmask/Hmask). The
// AOM_BLEND_A64 core is identical; the planes are uint16.
void highbdBlendA64Vmask16bit(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                              std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                              const std::uint8_t* mask, int w, int h, int bd) {
    (void)bd;
    assert(h >= 1);
    assert(w >= 1);
    for (int i = 0; i < h; ++i) {
        const int m = mask[i];
        for (int j = 0; j < w; ++j) {
            dst[i * dstStride + j] = (std::uint16_t)roundPowerOfTwo(
                m * src0[i * src0Stride + j] + (kAomBlendA64MaxAlpha - m) * src1[i * src1Stride + j],
                kAomBlendA64RoundBits);
        }
    }
}

void highbdBlendA64Hmask16bit(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                              std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                              const std::uint8_t* mask, int w, int h, int bd) {
    (void)bd;
    assert(h >= 1);
    assert(w >= 1);
    for (int i = 0; i < h; ++i) {
        for (int j = 0; j < w; ++j) {
            dst[i * dstStride + j] = (std::uint16_t)roundPowerOfTwo(
                mask[j] * src0[i * src0Stride + j] + (kAomBlendA64MaxAlpha - mask[j]) * src1[i * src1Stride + j],
                kAomBlendA64RoundBits);
        }
    }
}

namespace {

// build_obmc_inter_pred_above, enc:1442-:1482 (the foreach visitor).
void buildObmcInterPredAboveVisitor(std::uint8_t is16bit, void* xdVoid, int relMiCol, std::uint8_t aboveMiWidth,
                                    const ObmcNbMi* aboveMi, void* funCtxt) {
    (void)aboveMi;
    ObmcInterPredCtxt* ctxt = (ObmcInterPredCtxt*)funCtxt;
    ObmcXd* xd = (ObmcXd*)xdVoid;
    const int bsize = xd->bsize;

    const int overlap = clampInt(kBlockSizeHigh[bsize], 0, kBlockSizeHigh[12 /*BLOCK_64X64*/]) >> 1;
    const int startPlane = (ctxt->componentMask & kPicBufDescLumaMask) ? 0 : 1;
    const int endPlane = (ctxt->componentMask & kPicBufDescChromaMask) ? 3 : 1;
    for (int plane = startPlane; plane < endPlane; ++plane) {
        const int subsamplingX = plane > 0 ? 1 : 0;
        const int subsamplingY = plane > 0 ? 1 : 0;

        const int bw = (aboveMiWidth * kMiSize) >> subsamplingX;
        const int bh = overlap >> subsamplingY;
        const int planeCol = (relMiCol * kMiSize) >> subsamplingX;
        const int planeColPos = planeCol << is16bit;

        if (skipU4x4PredInObmc(bsize, 0, subsamplingX, subsamplingY)) {
            continue;
        }

        const int dstStride = plane == 0 ? ctxt->finalDstStrideY
                              : plane == 1 ? ctxt->finalDstStrideU
                                           : ctxt->finalDstStrideV;
        std::uint8_t* const dst = plane == 0 ? &ctxt->finalDstPtrY[planeColPos]
                                  : plane == 1 ? &ctxt->finalDstPtrU[planeColPos]
                                               : &ctxt->finalDstPtrV[planeColPos];

        const int tmpStride = ctxt->adjacentStride[plane];
        const std::uint8_t* tmp = &ctxt->adjacent[plane][planeColPos];
        const std::uint8_t* mask = getObmcMask(bh);

        if (is16bit) {
            highbdBlendA64Vmask16bit((std::uint16_t*)dst, dstStride, (const std::uint16_t*)dst, dstStride,
                                     (const std::uint16_t*)tmp, tmpStride, mask, bw, bh, 10);
        } else {
            blendA64Vmask(dst, dstStride, dst, dstStride, tmp, tmpStride, mask, bw, bh);
        }
    }
}

// build_obmc_inter_pred_left, enc:1484-:1523 (the foreach visitor).
void buildObmcInterPredLeftVisitor(std::uint8_t is16bit, void* xdVoid, int relMiRow, std::uint8_t leftMiHeight,
                                   const ObmcNbMi* leftMi, void* funCtxt) {
    (void)leftMi;
    ObmcInterPredCtxt* ctxt = (ObmcInterPredCtxt*)funCtxt;
    ObmcXd* xd = (ObmcXd*)xdVoid;
    const int bsize = xd->bsize;
    const int overlap = clampInt(kBlockSizeWide[bsize], 0, kBlockSizeWide[12 /*BLOCK_64X64*/]) >> 1;
    const int startPlane = (ctxt->componentMask & kPicBufDescLumaMask) ? 0 : 1;
    const int endPlane = (ctxt->componentMask & kPicBufDescChromaMask) ? 3 : 1;
    for (int plane = startPlane; plane < endPlane; ++plane) {
        const int subsamplingX = plane > 0 ? 1 : 0;
        const int subsamplingY = plane > 0 ? 1 : 0;

        const int bw = overlap >> subsamplingX;
        const int bh = (leftMiHeight * kMiSize) >> subsamplingY;
        const int planeRow = (relMiRow * kMiSize) >> subsamplingY;
        const int planeRowPos = planeRow << is16bit;

        if (skipU4x4PredInObmc(bsize, 1, subsamplingX, subsamplingY)) {
            continue;
        }

        const int dstStride = plane == 0 ? ctxt->finalDstStrideY
                              : plane == 1 ? ctxt->finalDstStrideU
                                           : ctxt->finalDstStrideV;
        std::uint8_t* const dst = plane == 0 ? &ctxt->finalDstPtrY[planeRowPos * dstStride]
                                  : plane == 1 ? &ctxt->finalDstPtrU[planeRowPos * dstStride]
                                               : &ctxt->finalDstPtrV[planeRowPos * dstStride];

        const int tmpStride = ctxt->adjacentStride[plane];
        const std::uint8_t* tmp = &ctxt->adjacent[plane][planeRowPos * tmpStride];
        const std::uint8_t* mask = getObmcMask(bw);

        if (is16bit) {
            highbdBlendA64Hmask16bit((std::uint16_t*)dst, dstStride, (const std::uint16_t*)dst, dstStride,
                                     (const std::uint16_t*)tmp, tmpStride, mask, bw, bh, 10);
        } else {
            blendA64Hmask(dst, dstStride, dst, dstStride, tmp, tmpStride, mask, bw, bh);
        }
    }
}

} // namespace

// build_obmc_inter_pred_above / build_obmc_inter_pred_left exports (the DF1
// testability precedent; the tests bind the visitors directly).
void buildObmcInterPredAbove(std::uint8_t is16bit, ObmcXd* xd, int relMiCol, std::uint8_t aboveMiWidth,
                             const ObmcNbMi* aboveMi, void* funCtxt) {
    buildObmcInterPredAboveVisitor(is16bit, xd, relMiCol, aboveMiWidth, aboveMi, funCtxt);
}

void buildObmcInterPredLeft(std::uint8_t is16bit, ObmcXd* xd, int relMiRow, std::uint8_t leftMiHeight,
                            const ObmcNbMi* leftMi, void* funCtxt) {
    buildObmcInterPredLeftVisitor(is16bit, xd, relMiRow, leftMiHeight, leftMi, funCtxt);
}

// av1_build_obmc_inter_prediction, enc:1529-:1579.
void buildObmcInterPrediction(std::uint8_t* finalDstPtrY, std::uint16_t finalDstStrideY, std::uint8_t* finalDstPtrU,
                              std::uint16_t finalDstStrideU, std::uint8_t* finalDstPtrV,
                              std::uint16_t finalDstStrideV, std::uint32_t componentMask, int bsize,
                              const PictureControlSetGetPicCarrier* pcs, ObmcXd* xd, int miRow, int miCol,
                              std::uint8_t* above[3], int aboveStride[3], std::uint8_t* left[3], int leftStride[3],
                              std::uint8_t is16bit, int miCols, int miRows) {
    // pcs threads only its ppcs->av1_cm read (mi_cols/mi_rows), carried by
    // (miCols, miRows); the carrier itself is unused here.
    (void)pcs;
    // handle above row
    ObmcInterPredCtxt ctxtAbove{};

    ctxtAbove.adjacent = above;
    ctxtAbove.adjacentStride = aboveStride;

    ctxtAbove.finalDstPtrY = finalDstPtrY;
    ctxtAbove.finalDstStrideY = finalDstStrideY;
    ctxtAbove.finalDstPtrU = finalDstPtrU;
    ctxtAbove.finalDstStrideU = finalDstStrideU;
    ctxtAbove.finalDstPtrV = finalDstPtrV;
    ctxtAbove.finalDstStrideV = finalDstStrideV;
    ctxtAbove.componentMask = componentMask;

    foreachOverlappableNbAbove(is16bit, miCols, xd, miCol, kMaxNeighborObmc[miSizeWideLog2[bsize]],
                               buildObmcInterPredAboveVisitor, &ctxtAbove);

    // handle left column
    ObmcInterPredCtxt ctxtLeft{};

    ctxtLeft.adjacent = left;
    ctxtLeft.adjacentStride = leftStride;

    ctxtLeft.finalDstPtrY = finalDstPtrY;
    ctxtLeft.finalDstStrideY = finalDstStrideY;
    ctxtLeft.finalDstPtrU = finalDstPtrU;
    ctxtLeft.finalDstStrideU = finalDstStrideU;
    ctxtLeft.finalDstPtrV = finalDstPtrV;
    ctxtLeft.finalDstStrideV = finalDstStrideV;
    ctxtLeft.componentMask = componentMask;

    foreachOverlappableNbLeft(is16bit, miRows, xd, miRow, kMaxNeighborObmc[miSizeHighLog2[bsize]],
                              buildObmcInterPredLeftVisitor, &ctxtLeft);
}

// svt_aom_precompute_obmc_data, enc:1822-:1880.
void precomputeObmcData(PrecomputeObmcCtx& ctx, std::uint32_t componentMask) {
    // cppcheck-suppress unassignedVariable
    std::uint8_t* tmpObmcBufs[2] = {
        ctx.obmcBuff0,
        ctx.obmcBuff1,
    };
    std::uint8_t* dstBuf1[3];
    std::uint8_t* dstBuf2[3];
    int dstStride1[3] = {(int)ctx.bwidth, (int)ctx.bwidth, (int)ctx.bwidth};
    int dstStride2[3] = {(int)ctx.bwidth, (int)ctx.bwidth, (int)ctx.bwidth};

    if (ctx.hbdMd) {
        if (componentMask & kPicBufDescLumaMask) {
            ctx.obmcIsLumaNeigh10bit = 1;
        }
        dstBuf1[0] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[0]);
        dstBuf1[1] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[0] + (ctx.bwidth * ctx.bheight));
        dstBuf1[2] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[0] + (ctx.bwidth * ctx.bheight) * 2);
        dstBuf2[0] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[1]);
        dstBuf2[1] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[1] + (ctx.bwidth * ctx.bheight));
        dstBuf2[2] = (std::uint8_t*)((std::uint16_t*)tmpObmcBufs[1] + (ctx.bwidth * ctx.bheight) * 2);
    } else {
        dstBuf1[0] = tmpObmcBufs[0];
        dstBuf1[1] = tmpObmcBufs[0] + (ctx.bwidth * ctx.bheight);
        dstBuf1[2] = tmpObmcBufs[0] + (ctx.bwidth * ctx.bheight) * 2;
        dstBuf2[0] = tmpObmcBufs[1];
        dstBuf2[1] = tmpObmcBufs[1] + (ctx.bwidth * ctx.bheight);
        dstBuf2[2] = tmpObmcBufs[1] + (ctx.bwidth * ctx.bheight) * 2;
    }
    const int miRow = ctx.blkOrgY >> 2;
    const int miCol = ctx.blkOrgX >> 2;
    buildPredictionByAbovePreds(componentMask, ctx.bsize, ctx.pcs, ctx.superBlockSize, ctx.pcs->ppcs->enhancedPic->width,
                                ctx.pcs->ppcs->enhancedPic->height, ctx.xd, miRow, miCol, dstBuf1, dstStride1,
                                ctx.hbdMd, ctx.obmcConvBuf, ctx.miCols, ctx.miRows, ctx.ssX, ctx.ssY);
    buildPredictionByLeftPreds(componentMask, ctx.bsize, ctx.pcs, ctx.superBlockSize, ctx.pcs->ppcs->enhancedPic->width,
                               ctx.pcs->ppcs->enhancedPic->height, ctx.xd, miRow, miCol, dstBuf2, dstStride2,
                               ctx.hbdMd, ctx.obmcConvBuf, ctx.miCols, ctx.miRows, ctx.ssX, ctx.ssY);
    ctx.obmcNeighborLumaPredReady = componentMask == kPicBufDescFullMask || componentMask == kPicBufDescLumaMask
        ? 1
        : ctx.obmcNeighborLumaPredReady;
    ctx.obmcNeighborChromaPredReady = componentMask == kPicBufDescFullMask || componentMask == kPicBufDescChromaMask
        ? 1
        : ctx.obmcNeighborChromaPredReady;
}

// ---------- A3G5: the pd0 / light-PD1 drivers ----------

namespace {

// ADD_OFFSET_OR_NULL, definitions.h.
inline std::uint8_t* addOffsetOrNull(std::uint8_t* base, std::int32_t offset) {
    return base ? base + offset : nullptr;
}

} // namespace

// svt_aom_simple_luma_unipred, enc:2682-:2726.
void simpleLumaUnipred(int superBlockSize, const ScaleFactors& sfIdentity, std::uint32_t interpFilters, Mv mv,
                       std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth, std::uint8_t bheight,
                       PictureBufferDesc* refPicList0, PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                       std::uint16_t dstOriginY, std::uint8_t bitDepth, std::uint8_t subsamplingShift,
                       std::int32_t mbToLeftEdge, std::int32_t mbToRightEdge, std::int32_t mbToTopEdge,
                       std::int32_t mbToBottomEdge) {
    const std::uint8_t is16bit = bitDepth > 8;
    alignas(32) std::uint16_t tmpDstY[128 * 128]; //move this to context if stack does not hold.

    const std::uint8_t isCompound = 0;

    const std::uint8_t* srcPtr = refPicList0->yBuffer;
    std::uint8_t* dstPtr =
        predictionPtr->yBuffer + ((dstOriginX + (dstOriginY)*predictionPtr->yStride) << is16bit);

    const std::int32_t dstStride = predictionPtr->yStride;
    /*ScaleFactor*/
    const ScaleFactors* const sf = &sfIdentity;
    ConvolveParams convParams = getConvParamsNoRound(0, tmpDstY, 128, isCompound, bitDepth);

    tfInterPredictor(superBlockSize, srcPtr, dstPtr, (std::int16_t)puOriginY, (std::int16_t)puOriginX, mv, sf,
                     &convParams, interpFilters, (std::uint16_t)refPicList0->width, (std::uint16_t)refPicList0->height, bwidth, bheight,
                     mbToLeftEdge, mbToRightEdge, mbToTopEdge, mbToBottomEdge, refPicList0->yStride, dstStride,
                     bitDepth, subsamplingShift);
}

// av1_inter_prediction_pd0, enc:2728-:2782.
void av1InterPredictionPd0(int superBlockSize, const InterPdCtxCarrier& ctx, const BlockMiCarrier& blockMi,
                           PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, PictureBufferDesc* pred,
                           const ScaleFactors* sf0, const ScaleFactors* sf1) {
    const std::uint16_t refOriginX = (std::uint16_t)ctx.blkOrgX;
    const std::uint16_t refOriginY = (std::uint16_t)ctx.blkOrgY;
    const std::uint16_t dstOriginX = 0;
    const std::uint16_t dstOriginY = 0;
    const std::uint8_t bwidth = (std::uint8_t)ctx.bwidth;
    const std::uint8_t bheight = (std::uint8_t)ctx.bheight;
    const std::uint8_t isCompound = blockMi.refFrame[1] > 0; // has_second_ref
    std::uint16_t* tmpDstY = ctx.tmpConvBuf;
    const std::int32_t convBufStride = superBlockSize == 128 ? 128 : 64;
    std::uint8_t* dstPtr = pred->yBuffer + ((dstOriginX + (dstOriginY)*pred->yStride));
    const std::int32_t dstStride = pred->yStride;

    ConvolveParams convParams = getConvParamsNoRound(0, tmpDstY, convBufStride, isCompound, 8);
    for (int refItr = 0; refItr < 1 + isCompound; refItr++) {
        SubpelParams subpelParams{kScaleSubpelShifts, kScaleSubpelShifts, 0, 0};
        std::int32_t posX = refOriginX + (blockMi.mv[refItr].x >> 3);
        std::int32_t posY = refOriginY + (blockMi.mv[refItr].y >> 3);

        PictureBufferDesc* refPic = refItr ? refPic1 : refPic0;
        const ScaleFactors* sf = refItr ? sf1 : sf0;
        assert(refPic != nullptr);
        if (av1IsScaled(sf)) {
            computeSubpelParams(superBlockSize, (std::int16_t)refOriginY, (std::int16_t)refOriginX, blockMi.mv[refItr],
                                sf, (std::uint16_t)refPic->width, (std::uint16_t)refPic->height, bwidth, bheight, ctx.xd->mbToLeftEdge,
                                ctx.xd->mbToRightEdge, ctx.xd->mbToTopEdge, ctx.xd->mbToBottomEdge, 0, 0,
                                &subpelParams, &posY, &posX);
        }

        const std::uint8_t* srcPtr = refPic->yBuffer + ((posX + (posY)*refPic->yStride));

        if (refItr /*&& is_compound*/) {
            convParams.doAverage = 1;
            convParams.useDistWtdCompAvg = 0;
        }

        assert(!(convParams.doAverage && !isCompound));
        encMakeInterPredictorPd0(srcPtr, dstPtr, &subpelParams, &convParams, bwidth, bheight, refPic->yStride,
                                 dstStride);
    }
}

// av1_inter_prediction_light_pd1, enc:2787-:2929.
void av1InterPredictionLightPd1(int superBlockSize, const InterPdCtxCarrier& ctx, const BlockMiCarrier& blockMi,
                                PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, PictureBufferDesc* predPic,
                                std::uint32_t componentMask, std::uint8_t hbdMd, const ScaleFactors* sf0,
                                const ScaleFactors* sf1, Pack2dFn pack2d) {
    const std::uint8_t hbd = hbdMd; // SVT_FOLD_HBD_MD: the carrier is pre-folded
    const std::uint16_t refOriginX = (std::uint16_t)ctx.blkOrgX;
    const std::uint16_t refOriginY = (std::uint16_t)ctx.blkOrgY;
    const std::uint16_t dstOriginX = 0;
    const std::uint16_t dstOriginY = 0;
    const std::uint8_t bwidth = (std::uint8_t)ctx.bwidth;
    const std::uint8_t bheight = (std::uint8_t)ctx.bheight;
    const std::int32_t bitDepth = hbd ? 10 : 8;
    const std::uint8_t is16bit = hbd ? 1 : 0;
    const std::uint8_t isCompound = blockMi.refFrame[1] > 0;
    std::uint16_t* tmpDstY = ctx.tmpConvBuf;
    const std::uint8_t* srcMod;
    const std::uint8_t* srcMod2b;

    // Luma prediction
    if (componentMask & kPicBufDescLumaMask) {
        ConvolveParams convParamsY = getConvParamsNoRound(0, tmpDstY, 64, isCompound, bitDepth);
        std::uint8_t* dstPtrY = predPic->yBuffer + ((dstOriginX + (dstOriginY)*predPic->yStride) << is16bit);

        for (int i = 0; i < 1 + isCompound; i++) {
            PictureBufferDesc* refPic = i ? refPic1 : refPic0;
            const ScaleFactors* sf = i ? sf1 : sf0;
            assert(refPic != nullptr);
            SubpelParams subpelParams;
            std::int32_t posY, posX;
            computeSubpelParams(superBlockSize, (std::int16_t)refOriginY, (std::int16_t)refOriginX, blockMi.mv[i], sf,
                                (std::uint16_t)refPic->width, (std::uint16_t)refPic->height, bwidth, bheight, ctx.xd->mbToLeftEdge,
                                ctx.xd->mbToRightEdge, ctx.xd->mbToTopEdge, ctx.xd->mbToBottomEdge, 0, 0,
                                &subpelParams, &posY, &posX);

            if (i /*&& is_compound*/) {
                convParamsY.doAverage = 1;
                convParamsY.useDistWtdCompAvg = 0;
            }

            assert(!(convParamsY.doAverage && !isCompound));
            srcMod = refPic->yBuffer + ((posX + (posY)*refPic->yStride));
            srcMod2b = addOffsetOrNull(refPic->yBufferBitInc, posX + (posY)*refPic->yStrideBitInc);
            interPredictorLightPd1(srcMod, srcMod2b, refPic->yStride, dstPtrY, predPic->yStride, bwidth, bheight,
                                   blockMi.interpFilters, &subpelParams, &convParamsY, bitDepth, pack2d);
        }
    }

    // Chroma prediction
    if (componentMask & kPicBufDescChromaMask) {
        std::uint16_t* tmpDstCb = tmpDstY;
        std::uint16_t* tmpDstCr = &tmpDstY[32 * 32];
        std::uint8_t* dstPtrCb =
            predPic->uBuffer + (((dstOriginX) / 2 + (dstOriginY) / 2 * predPic->uStride) << is16bit);
        std::uint8_t* dstPtrCr =
            predPic->vBuffer + (((dstOriginX) / 2 + (dstOriginY) / 2 * predPic->vStride) << is16bit);
        ConvolveParams convParamsCb = getConvParamsNoRound(0, tmpDstCb, 32, isCompound, bitDepth);
        ConvolveParams convParamsCr = getConvParamsNoRound(0, tmpDstCr, 32, isCompound, bitDepth);
        const std::int16_t refOriginYChroma = (std::int16_t)(refOriginY / 2);
        const std::int16_t refOriginXChroma = (std::int16_t)(refOriginX / 2);

        for (int i = 0; i < 1 + isCompound; i++) {
            PictureBufferDesc* refPic = i ? refPic1 : refPic0;
            const ScaleFactors* sf = i ? sf1 : sf0;
            assert(refPic != nullptr);

            if (i /*&& is_compound*/) {
                convParamsCb.doAverage = 1;
                convParamsCr.doAverage = 1;
                convParamsCb.useDistWtdCompAvg = 0;
                convParamsCr.useDistWtdCompAvg = 0;
            }
            SubpelParams subpelParams;
            std::int32_t posY, posX;
            computeSubpelParams(superBlockSize, refOriginYChroma, refOriginXChroma, blockMi.mv[i], sf,
                                (std::uint16_t)refPic->width, (std::uint16_t)refPic->height, bwidth, bheight,
                                ctx.xd->mbToLeftEdge, ctx.xd->mbToRightEdge,
                                ctx.xd->mbToTopEdge, ctx.xd->mbToBottomEdge, 1, 1, &subpelParams, &posY, &posX);
            if (componentMask & kPicBufDescCbFlag) {
                srcMod = refPic->uBuffer + (posX + posY * refPic->uStride);
                srcMod2b = addOffsetOrNull(refPic->uBufferBitInc, posX + posY * refPic->uStrideBitInc);
                interPredictorLightPd1(srcMod, srcMod2b, refPic->uStride, dstPtrCb, predPic->uStride,
                                       (std::uint8_t)ctx.bwidthUv, (std::uint8_t)ctx.bheightUv,
                                       blockMi.interpFilters, &subpelParams, &convParamsCb, bitDepth, pack2d);
            }

            if (componentMask & kPicBufDescCrFlag) {
                srcMod = refPic->vBuffer + ((posX + (posY)*refPic->vStride));
                srcMod2b = addOffsetOrNull(refPic->vBufferBitInc, posX + (posY)*refPic->vStrideBitInc);
                interPredictorLightPd1(srcMod, srcMod2b, refPic->vStride, dstPtrCr, predPic->vStride,
                                       (std::uint8_t)ctx.bwidthUv, (std::uint8_t)ctx.bheightUv,
                                       blockMi.interpFilters, &subpelParams, &convParamsCr, bitDepth, pack2d);
            }
        }
    }
}

// svt_aom_inter_pu_prediction_av1_pd0, enc:3731-:3767.
void interPuPredictionAv1Pd0(std::uint8_t hbdMd, const InterPdCtxCarrier& ctx,
                             const PictureControlSetGetPicCarrier& pcs, int superBlockSize, const ScaleFactors& sfIdentity,
                             const BlockMiCarrier& blockMi, PictureBufferDesc* pred) {
    (void)hbdMd;
    PictureBufferDesc* refPicList0 = getRefPicBuffer(pcs, blockMi.refFrame[0]);
    PictureBufferDesc* refPicList1 = getRefPicBuffer(pcs, blockMi.refFrame[1]);
    ScaleFactors ref0ScaleFactors = sfIdentity;
    if (!pcs.ppcs->isNotScaled && refPicList0 != nullptr) {
        setupScaleFactorsForFrame(&ref0ScaleFactors, refPicList0->width, refPicList0->height,
                                  pcs.ppcs->enhancedPic->width, pcs.ppcs->enhancedPic->height);
    }

    ScaleFactors ref1ScaleFactors = sfIdentity;
    if (!pcs.ppcs->isNotScaled && refPicList1 != nullptr) {
        setupScaleFactorsForFrame(&ref1ScaleFactors, refPicList1->width, refPicList1->height,
                                  pcs.ppcs->enhancedPic->width, pcs.ppcs->enhancedPic->height);
    }

    av1InterPredictionPd0(superBlockSize, ctx, blockMi, refPicList0, refPicList1, pred, &ref0ScaleFactors,
                          &ref1ScaleFactors);
}

// svt_aom_inter_pu_prediction_av1_light_pd1, enc:3772-:3814.
void interPuPredictionAv1LightPd1(std::uint8_t hbdMd, const InterPdCtxCarrier& ctx,
                                  const PictureControlSetGetPicCarrier& pcs, int superBlockSize, const ScaleFactors& sfIdentity,
                                  const BlockMiCarrier& blockMi, PictureBufferDesc* pred, int mdStage,
                                  int lpd1ChromaComp) {
    PictureBufferDesc* refPicList0 = getRefPicBuffer(pcs, blockMi.refFrame[0]);
    PictureBufferDesc* refPicList1 = getRefPicBuffer(pcs, blockMi.refFrame[1]);
    //for light PD1 inter prediction is Luma only for MDS0 and Chroma only for MDS3
    std::uint32_t componentMask = mdStage == 0 /*MD_STAGE_0*/ ? kPicBufDescLumaMask
        : lpd1ChromaComp == kComponentChroma ? kPicBufDescChromaMask
        : lpd1ChromaComp == kComponentChromaCb ? kPicBufDescCbFlag
                                               : kPicBufDescCrFlag;
    ScaleFactors ref0ScaleFactors = sfIdentity;
    if (!pcs.ppcs->isNotScaled && refPicList0 != nullptr) {
        setupScaleFactorsForFrame(&ref0ScaleFactors, refPicList0->width, refPicList0->height,
                                  pcs.ppcs->enhancedPic->width, pcs.ppcs->enhancedPic->height);
    }

    ScaleFactors ref1ScaleFactors = sfIdentity;
    if (!pcs.ppcs->isNotScaled && refPicList1 != nullptr) {
        setupScaleFactorsForFrame(&ref1ScaleFactors, refPicList1->width, refPicList1->height,
                                  pcs.ppcs->enhancedPic->width, pcs.ppcs->enhancedPic->height);
    }

    av1InterPredictionLightPd1(superBlockSize, ctx, blockMi, refPicList0, refPicList1, pred, componentMask, hbdMd,
                               &ref0ScaleFactors, &ref1ScaleFactors, nullptr /* pack2d */);
}

// ---------- A3G6: the inter-intra chain ----------

// ii_weights1d, inter_prediction.c:2228-:2236.
namespace {
const std::uint8_t kIiWeights1d[128] = {
    60, 58, 56, 54, 52, 50, 48, 47, 45, 44, 42, 41, 39, 38, 37, 35, 34, 33, 32,
    31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 22, 21, 20, 19, 19, 18, 18, 17, 16,
    16, 15, 15, 14, 14, 13, 13, 12, 12, 12, 11, 11, 10, 10, 10,  9,  9,  9,  8,
    8,  8,  8,  7,  7,  7,  7,  6,  6,  6,  6,  6,  5,  5,  5,  5,  5,  4,  4,
    4,  4,  4,  4,  4,  4,  3,  3,  3,  3,  3,  3,  3,  3,  3,  2,  2,  2,  2,
    2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  1,  1,  1,  1,  1,  1,  1,  1,
    1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1
};
} // namespace

const std::uint8_t* iiWeights1d() {
    return kIiWeights1d;
}

// ii_size_scales, inter_prediction.c:2237-:2241.
const std::uint8_t kIiSizeScales[22] = {
    32, 16, 16, 16, 8, 8, 8, 4,
    4,  4,  2,  2,  2, 1, 1, 1,
    8,  8,  4,  4,  2, 2
};

const std::uint8_t* iiSizeScales() {
    return kIiSizeScales;
}

// interintra_to_intra_mode, inter_prediction.h:148.
const int kInterintraToIntraMode[kInterintraModes] = {kPredDcPred, kPredVPred, kPredHPred, kPredSmoothPred};

// build_smooth_interintra_mask, inter_prediction.c:2244-:2283.
void buildSmoothInterintraMask(std::uint8_t* mask, int stride, int planeBsize, int mode) {
    const int bw = kBlockSizeWide[planeBsize];
    const int bh = kBlockSizeHigh[planeBsize];
    const int sizeScale = kIiSizeScales[planeBsize];

    switch (mode) {
    case IiVPred:
        for (int i = 0; i < bh; ++i) {
            std::memset(mask, kIiWeights1d[i * sizeScale], bw * sizeof(mask[0]));
            mask += stride;
        }
        break;

    case IiHPred:
        for (int i = 0; i < bh; ++i) {
            for (int j = 0; j < bw; ++j) {
                mask[j] = kIiWeights1d[j * sizeScale];
            }
            mask += stride;
        }
        break;

    case IiSmoothPred:
        for (int i = 0; i < bh; ++i) {
            for (int j = 0; j < bw; ++j) {
                mask[j] = kIiWeights1d[(i < j ? i : j) * sizeScale];
            }
            mask += stride;
        }
        break;

    case IiDcPred:
    default:
        for (int i = 0; i < bh; ++i) {
            std::memset(mask, 32, bw * sizeof(mask[0]));
            mask += stride;
        }
        break;
    }
}

namespace {

// ii_masks + smooth_ii_masks, inter_prediction.c:2288-:2289. The masks
// storage for BLOCK_4X4..BLOCK_32X32 (9 rows) x 4 modes x 32x32.
std::uint8_t kIiMasksStorage[(32 - 4 + 1)][kInterintraModes][kMaxInterintraSbSquare];
std::uint8_t* kSmoothIiMasks[22][kInterintraModes];

// svt_aom_ss_size_lookup, common_utils.c:239-:263.
const int kSsSizeLookup[22][2][2] = {
    {{0, 0}, {0, 0}},          {{1, 0}, {-1 /*BLOCK_INVALID*/, 0}}, {{2, -1}, {0, 0}},
    {{3, 2}, {1, 0}},          {{4, 3}, {-1, 1}},                   {{5, -1}, {3, 2}},
    {{6, 5}, {4, 3}},          {{7, 6}, {-1, 4}},                   {{8, -1}, {6, 5}},
    {{9, 8}, {7, 6}},          {{10, 9}, {-1, 7}},                  {{11, -1}, {9, 8}},
    {{12, 11}, {10, 9}},       {{13, 12}, {-1, 10}},                {{14, -1}, {12, 11}},
    {{15, 14}, {13, 12}},      {{16, 1}, {-1, 1}},                  {{17, -1}, {2, 2}},
    {{18, 4}, {-1, 16}},       {{19, -1}, {5, 2}},                  {{20, 7}, {-1, 18}},
    {{21, -1}, {8, 19}},
};

// get_plane_block_size, common_utils.h:130-:140.
inline int getPlaneBlockSize(int bsize, int subsamplingX, int subsamplingY) {
    return kSsSizeLookup[bsize][subsamplingX][subsamplingY];
}

// tx_depth_to_tx_size, common_utils.c:95-:113.
const int kTxDepthToTxSize[3][22] = {
    {Tx4x4, Tx4x8, Tx8x4, Tx8x8, Tx8x16, Tx16x8, Tx16x16, Tx16x32, Tx32x16, Tx32x32, Tx32x64, Tx64x32, Tx64x64,
     Tx64x64, Tx64x64, Tx64x64, Tx4x16, Tx16x4, Tx8x32, Tx32x8, Tx16x64, Tx64x16},
    {Tx4x4, Tx4x8, Tx8x4, Tx4x4, Tx8x8, Tx8x8, Tx8x8, Tx16x16, Tx16x16, Tx16x16, Tx32x32, Tx32x32, Tx32x32, Tx64x64,
     Tx64x64, Tx64x64, Tx4x8, Tx8x4, Tx8x16, Tx16x8, Tx16x32, Tx32x16},
    {Tx4x4, Tx4x8, Tx8x4, Tx8x8, Tx4x4, Tx4x4, Tx4x4, Tx8x8, Tx8x8, Tx8x8, Tx16x16, Tx16x16, Tx16x16, Tx64x64,
     Tx64x64, Tx64x64, Tx4x4, Tx4x4, Tx8x8, Tx8x8, Tx16x16, Tx16x16},
};

// blocksize_to_txsize, common_utils.c:214-:236.
const int kBlocksizeToTxsize[22] = {Tx4x4, Tx4x8, Tx8x4, Tx8x8, Tx8x16, Tx16x8, Tx16x16, Tx16x32, Tx32x16, Tx32x32,
                                    Tx32x64, Tx64x32, Tx64x64, Tx64x64, Tx64x64, Tx64x64, Tx4x16, Tx16x4, Tx8x32,
                                    Tx32x8, Tx16x64, Tx64x16};

// av1_get_adjusted_tx_size, common_utils.h:100-:113.
inline int av1GetAdjustedTxSize(int txSize) {
    switch (txSize) {
    case Tx64x64:
    case Tx64x32:
    case Tx32x64:
        return Tx32x32;
    case Tx64x16:
        return Tx32x16;
    case Tx16x64:
        return Tx16x32;
    default:
        return txSize;
    }
}

// av1_get_max_uv_txsize, common_utils.h:142-:149.
inline int av1GetMaxUvTxsize(int bsize, int subsamplingX, int subsamplingY) {
    const int planeBsize = getPlaneBlockSize(bsize, subsamplingX, subsamplingY);
    int uvTx = kTxInvalid;
    if (planeBsize >= 0 && planeBsize < 22) {
        uvTx = kBlocksizeToTxsize[planeBsize];
    }
    return av1GetAdjustedTxSize(uvTx);
}

} // namespace

// init_ii_masks, inter_prediction.c:2293-:2302.
void initIiMasks() {
    std::memset(kSmoothIiMasks, 0 /*NULL*/, sizeof(kSmoothIiMasks));
    for (int bsize = 0; bsize <= 9; ++bsize) { // BLOCK_4X4..BLOCK_32X32
        const int bw = kBlockSizeWide[bsize];
        for (int iiMode = 0; iiMode < kInterintraModes; ++iiMode) {
            buildSmoothInterintraMask(kIiMasksStorage[bsize][iiMode], bw, bsize, iiMode);
            kSmoothIiMasks[bsize][iiMode] = kIiMasksStorage[bsize][iiMode];
        }
    }
}

// get_ii_mask, inter_prediction.c:2305-:2307.
const std::uint8_t* getIiMask(int bsize, int iiMode) {
    return kSmoothIiMasks[bsize][iiMode];
}

// svt_aom_combine_interintra_highbd, inter_prediction.c:2309-:2341.
void combineInterintraHighbd(int mode, std::uint8_t useWedgeInterintra, std::uint8_t wedgeIndex,
                             std::uint8_t wedgeSign, int bsize, int planeBsize, std::uint8_t* comppred8,
                             int compStride, const std::uint8_t* interpred8, int interStride,
                             const std::uint8_t* intrapred8, int intraStride, int bd) {
    const int bw = kBlockSizeWide[planeBsize];
    const int bh = kBlockSizeHigh[planeBsize];

    if (useWedgeInterintra) {
        if (isInterIntraWedgeUsed(bsize)) {
            const std::uint8_t* mask = getContiguousSoftMask(wedgeIndex, wedgeSign, bsize);
            const int subh = 2 * miSizeHigh[bsize] == bh;
            const int subw = 2 * miSizeWide[bsize] == bw;
            highbdBlendA64Mask((std::uint16_t*)comppred8, compStride, (const std::uint16_t*)intrapred8, intraStride,
                               (const std::uint16_t*)interpred8, interStride, mask, kBlockSizeWide[bsize], bw, bh,
                               subw, subh, bd);
        }
        return;
    }

    const std::uint8_t* mask = getIiMask(planeBsize, mode);
    highbdBlendA64Mask((std::uint16_t*)comppred8, compStride, (const std::uint16_t*)intrapred8, intraStride,
                       (const std::uint16_t*)interpred8, interStride, mask, bw, bw, bh, 0, 0, bd);
}

// svt_aom_combine_interintra, inter_prediction.c:2479-:2509.
void combineInterintra(int mode, int useWedgeInterintra, int wedgeIndex, int wedgeSign, int bsize, int planeBsize,
                       std::uint8_t* comppred, int compStride, const std::uint8_t* interpred, int interStride,
                       const std::uint8_t* intrapred, int intraStride) {
    const int bw = kBlockSizeWide[planeBsize];
    const int bh = kBlockSizeHigh[planeBsize];

    if (useWedgeInterintra) {
        if (isInterIntraWedgeUsed(bsize)) {
            const std::uint8_t* mask = getContiguousSoftMask(wedgeIndex, wedgeSign, bsize);
            const int subw = 2 * miSizeWide[bsize] == bw;
            const int subh = 2 * miSizeHigh[bsize] == bh;
            blendA64Mask(comppred, compStride, intrapred, intraStride, interpred, interStride, mask,
                         kBlockSizeWide[bsize], bw, bh, subw, subh);
        }
        return;
    } else {
        const std::uint8_t* mask = getIiMask(planeBsize, mode);
        blendA64Mask(comppred, compStride, intrapred, intraStride, interpred, interStride, mask, bw, bw, bh, 0, 0);
    }
}

// inter_intra_prediction, enc:2211-:2392.
void interIntraPrediction(int sbSize, std::uint8_t hasUv, const std::uint8_t* const* intrapredBuf,
                          bool usePrecomputedIntra, PictureBufferDesc* predPic, int interintraMode,
                          std::uint8_t useWedgeInterintra, int interintraWedgeIndex, const NaUnitCarrier* naY,
                          const NaUnitCarrier* naCb, const NaUnitCarrier* naCr, void* xd, int bsize, int shape,
                          std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint16_t dstOriginX,
                          std::uint16_t dstOriginY, std::uint32_t componentMask, std::uint8_t bitDepth,
                          std::uint8_t is16bit, PredictIntraFn predictIntra) {
    const std::size_t is16 = is16bit; // the shift width for the pointer math
    (void)hasUv; // the ctx->has_uv wall: the IMPLIES assert is debug-only
    const std::int32_t startPlane = (componentMask & kPicBufDescLumaMask) ? 0 : 1;
    const std::int32_t endPlane = (componentMask & kPicBufDescChromaMask) ? 3 : 1;
    assert(!(endPlane == 3 && !hasUv));

    // temp buffer for intra pred (luma/chroma computed separately, so can re-use buffer)
    alignas(16) std::uint8_t intraPred[kMaxSbSquare];

    std::uint8_t* dst;
    std::int32_t dstStride, intraStride;
    std::uint32_t sbSizeLuma = (std::uint32_t)sbSize;
    std::uint32_t sbSizeChroma = (std::uint32_t)sbSize >> 1;
    const int bwidth = kBlockSizeWide[bsize];
    const int bheight = kBlockSizeHigh[bsize];

    PictureBufferDesc intraPredDesc{};
    intraPredDesc.yStride = bwidth;
    intraPredDesc.uStride = bwidth >> 1;
    intraPredDesc.vStride = bwidth >> 1;
    intraPredDesc.yBuffer = intraPred;
    intraPredDesc.uBuffer = intraPred;
    intraPredDesc.vBuffer = intraPred;

    for (std::int32_t plane = startPlane; plane < endPlane; ++plane) {
        const int ssx = plane ? 1 : 0;
        const int ssy = plane ? 1 : 0;
        const int planeBsize = getPlaneBlockSize(bsize, ssx, ssy);
        const int bwidthUv = kBlockSizeWide[planeBsize];
        const int bheightUv = kBlockSizeHigh[planeBsize];
        //av1_build_interintra_predictors_sbp
        std::uint8_t topNeighArray[(64 * 2 + 1) << 1];
        std::uint8_t leftNeighArray[(64 * 2 + 1) << 1];

        const std::uint32_t blkOriginxUv = roundUv(puOriginX) >> 1;
        const std::uint32_t blkOriginyUv = roundUv(puOriginY) >> 1;

        if (plane == 0) {
            dst = predPic->yBuffer + ((dstOriginX + (dstOriginY)*predPic->yStride) << is16bit);
            dstStride = predPic->yStride;
            intraStride = intraPredDesc.yStride;

            if (!usePrecomputedIntra) {
                if (puOriginY != 0) {
                    std::memcpy(topNeighArray + ((std::size_t)1 << is16), naY->topArray + ((std::size_t)puOriginX << is16),
                                (std::size_t)(bwidth * 2) << is16);
                }

                if (puOriginX != 0) {
                    std::uint16_t multipler = ((puOriginY % sbSizeLuma + bheight * 2) > sbSizeLuma) ? 1 : 2;
                    std::memcpy(leftNeighArray + ((std::size_t)1 << is16), naY->leftArray + ((std::size_t)puOriginY << is16),
                                (std::size_t)(bheight * multipler) << is16);
                }

                if (puOriginY != 0 && puOriginX != 0) {
                    topNeighArray[0] = leftNeighArray[0] =
                        naY->topLeftArray[((std::size_t)(naY->leftArraySize + puOriginX - puOriginY)) << is16];
                }
            }
        }

        else if (plane == 1) {
            dst = predPic->uBuffer +
                ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->uStride) << is16bit);
            dstStride = predPic->uStride;
            intraStride = intraPredDesc.uStride;

            if (blkOriginyUv != 0) {
                std::memcpy(topNeighArray + ((std::size_t)1 << is16), naCb->topArray + ((std::size_t)blkOriginxUv << is16),
                            (std::size_t)(bwidthUv * 2) << is16);
            }

            if (blkOriginxUv != 0) {
                std::uint16_t multipler = ((blkOriginyUv % sbSizeChroma + bheightUv * 2) > sbSizeChroma) ? 1 : 2;
                std::memcpy(leftNeighArray + ((std::size_t)1 << is16), naCb->leftArray + ((std::size_t)blkOriginyUv << is16),
                            (std::size_t)(bheightUv * multipler) << is16);
            }

            if (blkOriginyUv != 0 && blkOriginxUv != 0) {
                topNeighArray[0] = leftNeighArray[0] =
                    naCb->topLeftArray[((std::size_t)(naCb->leftArraySize + blkOriginxUv - blkOriginyUv / 2)) << is16];
            }
        } else {
            dst = predPic->vBuffer +
                ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->vStride) << is16bit);
            dstStride = predPic->vStride;
            intraStride = intraPredDesc.vStride;

            if (blkOriginyUv != 0) {
                std::memcpy(topNeighArray + ((std::size_t)1 << is16), naCr->topArray + ((std::size_t)blkOriginxUv << is16),
                            (std::size_t)(bwidthUv * 2) << is16);
            }

            if (blkOriginxUv != 0) {
                std::uint16_t multipler = ((blkOriginyUv % sbSizeChroma + bheightUv * 2) > sbSizeChroma) ? 1 : 2;
                std::memcpy(leftNeighArray + ((std::size_t)1 << is16), naCr->leftArray + ((std::size_t)blkOriginyUv << is16),
                            (std::size_t)(bheightUv * multipler) << is16);
            }

            if (blkOriginyUv != 0 && blkOriginxUv != 0) {
                topNeighArray[0] = leftNeighArray[0] =
                    naCr->topLeftArray[((std::size_t)(naCr->leftArraySize + blkOriginxUv - blkOriginyUv / 2)) << is16];
            }
        }
        const int txSize = kTxDepthToTxSize[0][bsize];
        const int txSizeUv = av1GetMaxUvTxsize(bsize, 1, 1);

        if (!usePrecomputedIntra || plane) {
            predictIntra(xd, bsize, plane ? txSizeUv : txSize, kInterintraToIntraMode[interintraMode], 0, 0, nullptr,
                         5 /*FILTER_INTRA_MODES*/, topNeighArray + ((std::size_t)1 << is16),
                         leftNeighArray + ((std::size_t)1 << is16), &intraPredDesc, 0, 0, plane, shape, 0, 0, bitDepth);
        }

        if (is16bit) {
            combineInterintraHighbd(interintraMode, useWedgeInterintra, (std::uint8_t)interintraWedgeIndex,
                                    kInterintraWedgeSign, bsize, planeBsize, dst, dstStride, dst, dstStride,
                                    usePrecomputedIntra && !plane ? intrapredBuf[interintraMode] : intraPred,
                                    usePrecomputedIntra && !plane ? bwidth : intraStride, bitDepth);
        } else {
            combineInterintra(interintraMode, useWedgeInterintra, interintraWedgeIndex, kInterintraWedgeSign, bsize,
                              planeBsize, dst, dstStride, dst, dstStride,
                              usePrecomputedIntra && !plane ? intrapredBuf[interintraMode] : intraPred,
                              usePrecomputedIntra && !plane ? bwidth : intraStride);
        }
    }
}

// ---------- A3G7: the dispatcher ----------

namespace {

// ref_frame_map, inter_prediction.h:461-:473 (TOTAL_COMP_REFS = 12; the
// MvReferenceFrame values LAST_FRAME=1 .. ALTREF_FRAME=7).
const std::uint8_t kRefFrameMap[12][2] = {
    {1, 5}, {2, 5}, {3, 5}, {4, 5}, // + BWDREF_FRAME
    {1, 6}, {2, 6}, {3, 6}, {4, 6}, // + ALTREF2_FRAME
    {1, 7}, {2, 7}, {3, 7}, {4, 7}, // + ALTREF_FRAME
};

// av1_set_ref_frame, inter_prediction.h:487-:496.
void av1SetRefFrame(std::int8_t refFrameType, int rf[2]) {
    if (refFrameType >= 8 /*TOTAL_REFS_PER_FRAME*/) {
        rf[0] = kRefFrameMap[refFrameType - 8][0];
        rf[1] = kRefFrameMap[refFrameType - 8][1];
    } else {
        rf[0] = refFrameType;
        rf[1] = -1 /*NONE_FRAME*/;
    }
}

// is_motion_variation_allowed_bsize, inter_prediction.h:378-:380.
inline bool isMotionVariationAllowedBsize(int bsize) {
    return kBlockSizeWide[bsize] >= 8 && kBlockSizeHigh[bsize] >= 8;
}

// is_inter_block, block_structures.h:124-:127. NAMED DEVIATION: the grid
// ObmcNbMi carrier carries no use_intrabc flag, so is_intrabc_block folds
// away for the GRID neighbors (the current block's own flag is carried in
// BlockMiCarrier); intrabc neighbors are not representable.
inline int isInterBlock(const ObmcNbMi& mi) {
    return mi.refFrame0 > 0;
}

} // namespace

// is_global_mv_block, inter_prediction.h:382-:388 (the CONFIG_ENABLE_GLOBAL_
// MOTION guard is live at 1 - the non-RTC build).
int isGlobalMvBlock(int mode, int bsize, int type) {
    return (mode == kPredGlobalMv || mode == kPredGlobalGlobalMv) && type > kTransformationTranslation &&
        isMotionVariationAllowedBsize(bsize);
}

// inter_chroma_4xn_pred, enc:3030-:3208.
std::uint8_t interChroma4xnPred(const InterPredictionCarrier& c, Chroma4xnXd& xd, const BlockMiCarrier& blockMi,
                                PictureBufferDesc* predPic, std::uint16_t dstOriginX, std::uint16_t dstOriginY,
                                std::uint16_t puOriginXChroma, std::uint16_t puOriginYChroma, std::uint8_t ssX,
                                std::uint8_t ssY, int bsize, ConvolveParams* convParamsCb,
                                ConvolveParams* convParamsCr, std::uint8_t* segMask, std::uint8_t bitDepth,
                                Pack2dFn pack2d) {
    assert(bsize < 22);
    assert(c.pcs != nullptr);

    const std::uint8_t is16bit = bitDepth > 8;

    // CHKN fill current mi from current block
    // only need to update top left mbmi for partition b/c all other MI blocks will reference the top left
    ObmcNbMi* mbmi = xd.mi;
    mbmi->refFrame0 = blockMi.refFrame[0];
    mbmi->refFrame1 = blockMi.refFrame[1];
    mbmi->interpFilters = blockMi.interpFilters;
    mbmi->mv0 = blockMi.mv[0];

    const std::uint8_t sub8x8Inter =
        (kBlockSizeWide[bsize] < 8 && ssX) || (kBlockSizeHigh[bsize] < 8 && ssY);

    if (!sub8x8Inter || blockMi.useIntrabc) {
        return 0;
    }

    // For sub8x8 chroma blocks, we may be covering more than one luma block's
    // worth of pixels. Thus (mi_x, mi_y) may not be the correct coordinates for
    // the top-left corner of the prediction source - the correct top-left corner
    // is at (pre_x, pre_y).
    const std::int32_t rowStart = (kBlockSizeHigh[bsize] == 4 && ssY) ? -1 : 0;
    const std::int32_t colStart = (kBlockSizeWide[bsize] == 4 && ssX) ? -1 : 0;

    for (std::int32_t row = rowStart; row <= 0; ++row) {
        for (std::int32_t col = colStart; col <= 0; ++col) {
            const ObmcNbMi* thisMbmi = &xd.mi[row * xd.miStride + col];
            if (!isInterBlock(*thisMbmi)) {
                return 0;
            }
        }
    }

    assert(sub8x8Inter);
    // block size
    const std::int32_t b4W = kBlockSizeWide[bsize] >> ssX;
    const std::int32_t b4H = kBlockSizeHigh[bsize] >> ssY;
    const int planeBsize = scaleChromaBsize(bsize, ssX, ssY);
    assert(planeBsize < 22);
    const std::int32_t b8W = kBlockSizeWide[planeBsize] >> ssX;
    const std::int32_t b8H = kBlockSizeHigh[planeBsize] >> ssY;

    ScaleFactors scaleFactors[8];
    if (!blockMi.useIntrabc && !c.isNotScaled) {
        // Generate all possible scale factors since we will loop over the neighbours, which could use any of the ref pics
        for (std::uint32_t refIt = 0; refIt < c.totRefFrameTypes; ++refIt) {
            int rf[2];
            av1SetRefFrame((std::int8_t)c.refFrameTypeArr[refIt], rf);
            //single ref/list
            if (rf[1] != -1 /*NONE_FRAME*/) {
                continue;
            }
            PictureBufferDesc* refPicPtr = getRefPicBuffer(*c.pcs, rf[0]);

            setupScaleFactorsForFrame(&(scaleFactors[rf[0]]), refPicPtr->width, refPicPtr->height,
                                      c.enhancedPic->width, c.enhancedPic->height);
        }
    }

    std::int32_t row = rowStart;
    for (std::int32_t y = 0; y < b8H; y += b4H) {
        std::int32_t col = colStart;
        for (std::int32_t x = 0; x < b8W; x += b4W) {
            const ObmcNbMi* thisMbmi = &xd.mi[row * xd.miStride + col];
            // bipred disallowed when a block dimension is <8, so rf[1] is NONE_FRAME
            PictureBufferDesc* refPic = getRefPicBuffer(*c.pcs, thisMbmi->refFrame0);

            const ScaleFactors* const sf =
                (blockMi.useIntrabc || c.isNotScaled) ? &c.sfIdentity : &(scaleFactors[thisMbmi->refFrame0]);

            // Cb
            const std::uint8_t* srcPtr = refPic->uBuffer;

            const std::uint8_t* srcPtr2b = nullptr;
            if (refPic->uBufferBitInc) {
                srcPtr2b = refPic->uBufferBitInc;
            }
            std::uint8_t* dstPtr = predPic->uBuffer +
                (((((dstOriginX >> 3) << 3)) / 2 + (((dstOriginY >> 3) << 3)) / 2 * predPic->uStride) << is16bit);
            dstPtr += (x + y * predPic->uStride) << is16bit;
            std::int32_t dstStride = predPic->uStride;

            encMakeInterPredictor(c.superBlockSize, srcPtr, srcPtr2b, dstPtr, (std::int16_t)(puOriginYChroma + y),
                                  (std::int16_t)(puOriginXChroma + x), thisMbmi->mv0, sf, convParamsCb,
                                  thisMbmi->interpFilters, nullptr /*interinter_comp*/, segMask, (std::uint16_t)refPic->width,
                                  (std::uint16_t)refPic->height, (std::uint8_t)b4W, (std::uint8_t)b4H, bsize, xd.mbToLeftEdge,
                                  xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, refPic->uStride, dstStride, 1,
                                  ssY, ssX, bitDepth,
                                  0, //block_mi->use_intrabc, // if was intrabc, exit earlier in the function
                                  0, is16bit,
                                  0, // is_wm
                                  nullptr, pack2d);

            //Cr
            srcPtr = refPic->vBuffer;
            srcPtr2b = nullptr;
            if (refPic->vBufferBitInc) {
                srcPtr2b = refPic->vBufferBitInc;
            }
            dstPtr = predPic->vBuffer +
                (((((dstOriginX >> 3) << 3)) / 2 + (((dstOriginY >> 3) << 3)) / 2 * predPic->vStride) << is16bit);
            dstPtr += (x + y * predPic->vStride) << is16bit;
            dstStride = predPic->vStride;

            encMakeInterPredictor(c.superBlockSize, srcPtr, srcPtr2b, dstPtr, (std::int16_t)(puOriginYChroma + y),
                                  (std::int16_t)(puOriginXChroma + x), thisMbmi->mv0, sf, convParamsCr,
                                  thisMbmi->interpFilters, nullptr /*interinter_comp*/, segMask, (std::uint16_t)refPic->width,
                                  (std::uint16_t)refPic->height, (std::uint8_t)b4W, (std::uint8_t)b4H, bsize, xd.mbToLeftEdge,
                                  xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, refPic->vStride, dstStride, 2,
                                  ssY, ssX, bitDepth, 0, 0, is16bit, 0, nullptr, pack2d);

            ++col;
        }
        ++row;
    }

    return sub8x8Inter;
}

// av1_inter_prediction_obmc, enc:2932-:3023.
void av1InterPredictionObmc(InterPredictionCarrier& c, const ObmcXd& xd, int bsize, std::uint8_t usePrecomputedObmc,
                            std::uint16_t puOriginX, std::uint16_t puOriginY, PictureBufferDesc* predPic,
                            std::uint16_t dstOriginX, std::uint16_t dstOriginY, std::uint32_t componentMask,
                            std::uint8_t bitDepth, std::uint8_t is16bitPipeline) {
    const std::uint8_t is16bit = bitDepth > 8 || is16bitPipeline;
    const int bwidth = kBlockSizeWide[bsize];
    const int bheight = kBlockSizeHigh[bsize];

    std::uint8_t* dstBuf1[3];
    std::uint8_t* dstBuf2[3];
    int dstStride1[3] = {bwidth, bwidth, bwidth};
    int dstStride2[3] = {bwidth, bwidth, bwidth};

    const int miRow = puOriginY >> 2;
    const int miCol = puOriginX >> 2;

    if (usePrecomputedObmc) {
        // the reference's precompute call: the luma gate runs it twice (the
        // ready-gate pass then the unconditional pass) - 1:1.
        PrecomputeObmcCtx p{};
        p.obmcBuff0 = c.obmcBuff0;
        p.obmcBuff1 = c.obmcBuff1;
        p.bwidth = c.blkGeomBwidth;
        p.bheight = c.blkGeomBheight;
        p.bsize = bsize;
        // SVT_EFFECTIVE_HBD_MD(ctx->hbd_md) folds to the is16bit the
        // caller computed (the carrier carries the effective fold)
        p.hbdMd = is16bit;
        p.blkOrgX = (std::int32_t)puOriginX;
        p.blkOrgY = (std::int32_t)puOriginY;
        p.obmcIsLumaNeigh10bit = c.obmcIsLumaNeigh10bit;
        p.obmcNeighborLumaPredReady = c.obmcNeighborLumaPredReady;
        p.obmcNeighborChromaPredReady = c.obmcNeighborChromaPredReady;
        p.pcs = c.pcs;
        p.superBlockSize = c.superBlockSize;
        p.xd = const_cast<ObmcXd*>(&xd);
        p.obmcConvBuf = c.obmcConvBuf;
        p.miCols = c.miCols;
        p.miRows = c.miRows;
        p.ssX = c.ssX;
        p.ssY = c.ssY;
        if ((!c.obmcNeighborLumaPredReady || (!c.obmcIsLumaNeigh10bit && is16bit)) &&
            (componentMask == kPicBufDescFullMask || componentMask == kPicBufDescLumaMask)) {
            precomputeObmcData(p, kPicBufDescLumaMask);
            c.obmcIsLumaNeigh10bit = p.obmcIsLumaNeigh10bit;
            c.obmcNeighborLumaPredReady = p.obmcNeighborLumaPredReady;
            c.obmcNeighborChromaPredReady = p.obmcNeighborChromaPredReady;
        }
        precomputeObmcData(p, kPicBufDescLumaMask);
        c.obmcIsLumaNeigh10bit = p.obmcIsLumaNeigh10bit;
        c.obmcNeighborLumaPredReady = p.obmcNeighborLumaPredReady;
        c.obmcNeighborChromaPredReady = p.obmcNeighborChromaPredReady;

        if (!c.obmcNeighborChromaPredReady &&
            (componentMask == kPicBufDescFullMask || componentMask == kPicBufDescChromaMask)) {
            precomputeObmcData(p, kPicBufDescChromaMask);
            c.obmcIsLumaNeigh10bit = p.obmcIsLumaNeigh10bit;
            c.obmcNeighborLumaPredReady = p.obmcNeighborLumaPredReady;
            c.obmcNeighborChromaPredReady = p.obmcNeighborChromaPredReady;
        }
        dstBuf1[0] = c.obmcBuff0;
        dstBuf1[1] = c.obmcBuff0 + ((bwidth * bheight) << is16bit);
        dstBuf1[2] = c.obmcBuff0 + ((bwidth * bheight * 2) << is16bit);
        dstBuf2[0] = c.obmcBuff1;
        dstBuf2[1] = c.obmcBuff1 + ((bwidth * bheight) << is16bit);
        dstBuf2[2] = c.obmcBuff1 + ((bwidth * bheight * 2) << is16bit);
    } else {
        dstBuf1[0] = c.obmcBuff0;
        dstBuf1[1] = c.obmcBuff0 + ((bwidth * bheight) << is16bit);
        dstBuf1[2] = c.obmcBuff0 + ((bwidth * bheight * 2) << is16bit);
        dstBuf2[0] = c.obmcBuff1;
        dstBuf2[1] = c.obmcBuff1 + ((bwidth * bheight) << is16bit);
        dstBuf2[2] = c.obmcBuff1 + ((bwidth * bheight * 2) << is16bit);
        buildPredictionByAbovePreds(componentMask, bsize, c.pcs, c.superBlockSize, c.enhancedPic->width,
                                    c.enhancedPic->height, const_cast<ObmcXd*>(&xd), miRow, miCol, dstBuf1,
                                    dstStride1, is16bit, c.obmcConvBuf, c.miCols, c.miRows, c.ssX, c.ssY);
        buildPredictionByLeftPreds(componentMask, bsize, c.pcs, c.superBlockSize, c.enhancedPic->width,
                                   c.enhancedPic->height, const_cast<ObmcXd*>(&xd), miRow, miCol, dstBuf2,
                                   dstStride2, is16bit, c.obmcConvBuf, c.miCols, c.miRows, c.ssX, c.ssY);
    }

    std::uint8_t* finalDstPtrY = predPic->yBuffer + ((dstOriginX + (dstOriginY)*predPic->yStride) << is16bit);
    std::uint16_t finalDstStrideY = (std::uint16_t)predPic->yStride;

    std::uint8_t* finalDstPtrU = predPic->uBuffer +
        ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->uStride) << is16bit);
    std::uint16_t finalDstStrideU = (std::uint16_t)predPic->uStride;

    std::uint8_t* finalDstPtrV = predPic->vBuffer +
        ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->vStride) << is16bit);
    std::uint16_t finalDstStrideV = (std::uint16_t)predPic->vStride;

    buildObmcInterPrediction(finalDstPtrY, finalDstStrideY, finalDstPtrU, finalDstStrideU, finalDstPtrV,
                             finalDstStrideV, componentMask, bsize, c.pcs, const_cast<ObmcXd*>(&xd), miRow, miCol,
                             dstBuf1, dstStride1, dstBuf2, dstStride2, is16bit, c.miCols, c.miRows);
}

// svt_aom_inter_pu_prediction_av1_obmc, enc:3882-:3912.
void interPuPredictionAv1Obmc(InterPredictionCarrier& c, const ObmcXd& xd, int bsize, std::uint8_t usePrecomputedObmc,
                              std::uint16_t puOriginX, std::uint16_t puOriginY, PictureBufferDesc* predPic,
                              std::uint8_t mdsDoChroma, std::uint8_t bitDepth) {
    const std::uint32_t componentMask = mdsDoChroma ? kPicBufDescFullMask : kPicBufDescLumaMask;

    // If using 8bit MD for HBD content, can't use pre-computed OBMC to
    // generate conformant recon
    av1InterPredictionObmc(c, xd, bsize, usePrecomputedObmc ? 0 : 1, puOriginX, puOriginY, predPic, 0, 0,
                           componentMask, bitDepth, 0);
}

// The offset for the ref pic block is (ref_origin_x, ref_origin_y)
// svt_aom_inter_prediction, enc:3211-:3543.
void interPrediction(InterPredictionCarrier& c, const BlockMiCarrier& blockMi,
                     l17_inter::WarpedMotionParams* wmParams0, l17_inter::WarpedMotionParams* wmParams1,
                     const ObmcXd& xd, int bsize, int shape, bool usePrecomputedObmc, bool usePrecomputedIi,
                     const NaUnitCarrier* naY, const NaUnitCarrier* naCb, const NaUnitCarrier* naCr,
                     PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, std::uint16_t refOriginX,
                     std::uint16_t refOriginY, PictureBufferDesc* predPic, std::uint16_t dstOriginX,
                     std::uint16_t dstOriginY, std::uint32_t componentMask, std::uint8_t bitDepth,
                     std::uint8_t is16bitPipeline, PredictIntraFn predictIntra, Pack2dFn pack2d) {
    const std::uint8_t is16bit = (std::uint8_t)(bitDepth > 8) || is16bitPipeline;
    const std::uint8_t isCompound = blockMi.refFrame[1] > 0; // has_second_ref

    const std::uint8_t* srcPtr;
    const std::uint8_t* srcPtr2b = nullptr;

    std::int32_t fwdOffset = 0, bckOffset = 0, useDistWtdCompAvg = 0;

    const std::uint8_t bwidth = kBlockSizeWide[bsize];
    const std::uint8_t bheight = kBlockSizeHigh[bsize];

    ScaleFactors ref0ScaleFactors = c.sfIdentity;
    if (!c.isNotScaled && refPic0 != nullptr) {
        setupScaleFactorsForFrame(&ref0ScaleFactors, refPic0->width, refPic0->height, c.enhancedPic->width,
                                  c.enhancedPic->height);
    }

    ScaleFactors ref1ScaleFactors = c.sfIdentity;
    if (!c.isNotScaled && refPic1 != nullptr) {
        setupScaleFactorsForFrame(&ref1ScaleFactors, refPic1->width, refPic1->height, c.enhancedPic->width,
                                  c.enhancedPic->height);
    }

    // Get compound info; computed once at beginning as the data is the same for luma/chroma
    if (isCompound) {
        distWtdCompWeightAssign(c.enableOrderHint, c.orderHintBits, (int)c.curOrderHint,
                                (int)c.refOrderHint[blockMi.refFrame[0] - 1], (int)c.refOrderHint[blockMi.refFrame[1] - 1],
                                blockMi.compoundIdx, 0, &fwdOffset, &bckOffset, &useDistWtdCompAvg, isCompound);
    }

    // Perform luma prediction
    if (componentMask & kPicBufDescLumaMask) {
        const std::uint8_t ssX = 0;
        const std::uint8_t ssY = 0;
        ConvolveParams convParamsY = getConvParamsNoRound(0, c.tmpConvBuf, 128, isCompound, bitDepth);
        std::uint8_t* dstPtrY = predPic->yBuffer + ((dstOriginX + (dstOriginY)*predPic->yStride) << is16bit);

        for (int refItr = 0; refItr < 1 + isCompound; refItr++) {
            PictureBufferDesc* refPic = refItr ? refPic1 : refPic0;
            l17_inter::WarpedMotionParams* wmParams = refItr ? wmParams1 : wmParams0;
            const bool isWm = blockMi.motionMode == kWarpedCausal ||
                isGlobalMvBlock(blockMi.mode, bsize, wmParams ? wmParams->wmtype : 0 /*IDENTITY*/);
            // for 4xN blocks, useWarp will be set to 0 (see section 7.11.3.1 of the AV1 spec)
            assert(!(isWm && (bwidth < 8 || bheight < 8)));
            if (refItr /*&& is_compound*/) {
                convParamsY.doAverage = 1;
                convParamsY.fwdOffset = fwdOffset;
                convParamsY.bckOffset = bckOffset;
                convParamsY.useDistWtdCompAvg = useDistWtdCompAvg;
                convParamsY.useJntCompAvg = convParamsY.useDistWtdCompAvg;
            }

            if (refPic->yBufferBitInc) {
                srcPtr = refPic->yBuffer;
                srcPtr2b = refPic->yBufferBitInc;
            } else {
                srcPtr = refPic->yBuffer;
                srcPtr2b = nullptr;
            }
            // ScaleFactor
            const ScaleFactors* const sf = (blockMi.useIntrabc || c.isNotScaled) ? &c.sfIdentity
                : refItr ? &ref1ScaleFactors
                         : &ref0ScaleFactors;

            encMakeInterPredictor(c.superBlockSize, srcPtr, srcPtr2b, dstPtrY, (std::int16_t)refOriginY,
                                  (std::int16_t)refOriginX, blockMi.mv[refItr], sf, &convParamsY,
                                  blockMi.interpFilters, &blockMi.interinterComp, c.segMaskBuf, (std::uint16_t)refPic->width,
                                  (std::uint16_t)refPic->height, bwidth, bheight, bsize, xd.mbToLeftEdge, xd.mbToRightEdge,
                                  xd.mbToTopEdge, xd.mbToBottomEdge, refPic->yStride, predPic->yStride, 0, ssY, ssX,
                                  bitDepth, blockMi.useIntrabc,
                                  refItr && isMaskedCompoundType(blockMi.interinterComp.type), is16bit, isWm,
                                  wmParams, pack2d);
        }
    }

    // Perform chroma prediction
    if ((componentMask & kPicBufDescChromaMask)) {
        assert(c.hasUv);
        std::uint8_t* dstPtrCb = predPic->uBuffer +
            ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->uStride) << is16bit);
        std::uint8_t* dstPtrCr = predPic->vBuffer +
            ((roundUv(dstOriginX) / 2 + roundUv(dstOriginY) / 2 * predPic->vStride) << is16bit);
        ConvolveParams convParamsCb = getConvParamsNoRound(0, c.tmpConvBuf, 64, isCompound, bitDepth);
        ConvolveParams convParamsCr =
            getConvParamsNoRound(0, c.tmpConvBuf ? &c.tmpConvBuf[64 * 64] : nullptr, 64, isCompound, bitDepth);
        const std::uint8_t ssX = 1;
        const std::uint8_t ssY = 1;
        const int bsizeUv = getPlaneBlockSize(bsize, ssX, ssY);
        const int bwidthUv = kBlockSizeWide[bsizeUv];
        const int bheightUv = kBlockSizeHigh[bsizeUv];
        const std::int16_t puOriginYChroma = (std::int16_t)(roundUv(refOriginY) / 2);
        const std::int16_t puOriginXChroma = (std::int16_t)(roundUv(refOriginX) / 2);
        std::uint8_t sub8x8Inter = 0;

        // special treatment for chroma in 4XN/NX4 blocks if one of the neighbour blocks of the parent square is
        // intra the chroma prediction will follow the normal path using the luma MV of the current nsq block which
        // is the latest sub8x8. for this case: only uniPred is allowed.
        if ((bwidth == 4 || bheight == 4) && c.pcs) {
            assert(!isCompound);
            Chroma4xnXd c4xd{};
            c4xd.mi = const_cast<ObmcNbMi*>(xd.mi);
            c4xd.miStride = xd.miStride;
            c4xd.bsize = bsize;
            c4xd.mbToLeftEdge = xd.mbToLeftEdge;
            c4xd.mbToRightEdge = xd.mbToRightEdge;
            c4xd.mbToTopEdge = xd.mbToTopEdge;
            c4xd.mbToBottomEdge = xd.mbToBottomEdge;
            sub8x8Inter = interChroma4xnPred(c, c4xd, blockMi, predPic, dstOriginX, dstOriginY,
                                             (std::uint16_t)puOriginXChroma, (std::uint16_t)puOriginYChroma, ssX, ssY,
                                             bsize, &convParamsCb, &convParamsCr, c.segMaskBuf, bitDepth, pack2d);
        }

        if (!sub8x8Inter) {
            for (int refItr = 0; refItr < 1 + isCompound; refItr++) {
                PictureBufferDesc* refPic = refItr ? refPic1 : refPic0;
                assert(refPic != nullptr);
                l17_inter::WarpedMotionParams* wmParams = refItr ? wmParams1 : wmParams0;
                // for block dimensions where chroma would be 4, useWarp will be set to 0 (see section 7.11.3.1 of the AV1 spec),
                // so use translation prediction for chroma
                const bool isWm = (blockMi.motionMode == kWarpedCausal ||
                                   isGlobalMvBlock(blockMi.mode, bsizeUv, wmParams ? wmParams->wmtype : 0)) &&
                    bwidthUv >= 8 && bheightUv >= 8;
                if (refItr /*&& is_compound*/) {
                    convParamsCb.doAverage = 1;
                    convParamsCb.fwdOffset = fwdOffset;
                    convParamsCb.bckOffset = bckOffset;
                    convParamsCb.useDistWtdCompAvg = useDistWtdCompAvg;
                    convParamsCb.useJntCompAvg = convParamsCb.useDistWtdCompAvg;

                    convParamsCr.doAverage = 1;
                    convParamsCr.fwdOffset = fwdOffset;
                    convParamsCr.bckOffset = bckOffset;
                    convParamsCr.useDistWtdCompAvg = useDistWtdCompAvg;
                    convParamsCr.useJntCompAvg = convParamsCr.useDistWtdCompAvg;
                }
                // ScaleFactor
                const ScaleFactors* const sf = (blockMi.useIntrabc || c.isNotScaled) ? &c.sfIdentity
                    : refItr ? &ref1ScaleFactors
                             : &ref0ScaleFactors;

                // Cb pred
                if (refPic->uBufferBitInc) {
                    srcPtr = refPic->uBuffer;
                    srcPtr2b = refPic->uBufferBitInc;
                } else {
                    srcPtr = refPic->uBuffer;
                    srcPtr2b = nullptr;
                }

                encMakeInterPredictor(c.superBlockSize, srcPtr, srcPtr2b, dstPtrCb, puOriginYChroma,
                                      puOriginXChroma, blockMi.mv[refItr], sf, &convParamsCb, blockMi.interpFilters,
                                      &blockMi.interinterComp, c.segMaskBuf, (std::uint16_t)refPic->width, (std::uint16_t)refPic->height,
                                      (std::uint8_t)bwidthUv, (std::uint8_t)bheightUv, bsize, xd.mbToLeftEdge,
                                      xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, refPic->uStride,
                                      predPic->uStride, 1, ssY, ssX, bitDepth, blockMi.useIntrabc,
                                      refItr && isMaskedCompoundType(blockMi.interinterComp.type), is16bit, isWm,
                                      wmParams, pack2d);

                // Pred Cr
                if (refPic->vBufferBitInc) {
                    srcPtr = refPic->vBuffer;
                    srcPtr2b = refPic->vBufferBitInc;
                } else {
                    srcPtr = refPic->vBuffer;
                    srcPtr2b = nullptr;
                }
                encMakeInterPredictor(c.superBlockSize, srcPtr, srcPtr2b, dstPtrCr, puOriginYChroma,
                                      puOriginXChroma, blockMi.mv[refItr], sf, &convParamsCr, blockMi.interpFilters,
                                      &blockMi.interinterComp, c.segMaskBuf, (std::uint16_t)refPic->width, (std::uint16_t)refPic->height,
                                      (std::uint8_t)bwidthUv, (std::uint8_t)bheightUv, bsize, xd.mbToLeftEdge,
                                      xd.mbToRightEdge, xd.mbToTopEdge, xd.mbToBottomEdge, refPic->vStride,
                                      predPic->vStride, 2, ssY, ssX, bitDepth, blockMi.useIntrabc,
                                      refItr && isMaskedCompoundType(blockMi.interinterComp.type), is16bit, isWm,
                                      wmParams, pack2d);
            }
        }
    }

    if (blockMi.isInterintraUsed) { // CONFIG_ENABLE_INTER_INTRA live: the hook is kept
        interIntraPrediction(c.superBlockSize, c.hasUv, c.intrapredBuf, usePrecomputedIi, predPic,
                             blockMi.interintraMode, blockMi.useWedgeInterintra, blockMi.interintraWedgeIndex, naY,
                             naCb, naCr, const_cast<ObmcXd*>(&xd), bsize, shape, refOriginX, refOriginY, dstOriginX,
                             dstOriginY, componentMask, bitDepth, is16bit, predictIntra);
    }

    if (blockMi.motionMode == kObmcCausal) {
        assert(isCompound == 0);
        assert(bwidth > 4 && bheight > 4);
        av1InterPredictionObmc(c, xd, bsize, usePrecomputedObmc, refOriginX, refOriginY, predPic, dstOriginX,
                               dstOriginY, componentMask, bitDepth, 0 /*is_16bit_pipeline*/);
    }

}

// ---------- P2-8: calc_target_weighted_pred ----------

namespace {

// svt_av1_calc_target_weighted_pred_above_c / _left_c bound to the landed
// foreach visitor signature (the reference passes them as the vtable
// callbacks; the port's visitors take the ObmcXd carrier).
void calcTargetWeightedPredAboveVisitor(std::uint8_t is16bit, void* xdVoid, int relMiCol, std::uint8_t nbMiWidth,
                                        const ObmcNbMi* nbMi, void* funCtxt) {
    (void)is16bit;
    (void)nbMi;
    calcTargetWeightedPredAbove(*(const ObmcXd*)xdVoid, relMiCol, nbMiWidth, (CalcTargetWeightedPredCtxt*)funCtxt);
}

void calcTargetWeightedPredLeftVisitor(std::uint8_t is16bit, void* xdVoid, int relMiRow, std::uint8_t nbMiHeight,
                                       const ObmcNbMi* nbMi, void* funCtxt) {
    (void)is16bit;
    (void)nbMi;
    calcTargetWeightedPredLeft(*(const ObmcXd*)xdVoid, relMiRow, nbMiHeight, (CalcTargetWeightedPredCtxt*)funCtxt);
}

}  // namespace

// calc_target_weighted_pred, enc_inter_prediction.c:1755-1819. is16bit is the
// reference's literal 0 (8-bit only here; the hbd arm is P4). The neighbor
// walkers are the landed foreachOverlappableNbAbove/Left; the visitor bodies
// are the landed calcTargetWeightedPredAbove/Left twins.
void calcTargetWeightedPred(const TargetWeightedPredCtx& c, ObmcXd* xd, int miRow, int miCol,
                            const std::uint8_t* above, int aboveStride, const std::uint8_t* left,
                            int leftStride) {
    if (kBlockSizeWide[c.bsize] > c.maxBlkSizeToRefine || kBlockSizeHigh[c.bsize] > c.maxBlkSizeToRefine) {
        return;
    }
    const std::uint8_t is16bit = 0;
    const int bw = xd->n4W << kMiSizeLog2;
    const int bh = xd->n4H << kMiSizeLog2;
    std::int32_t* maskBuf = c.maskBuf;
    std::int32_t* wsrcBuf = c.wsrcBuf;

    const int srcScale = 64 * 64;
    std::memset(wsrcBuf, 0, sizeof(std::int32_t) * bw * bh);
    for (int i = 0; i < bw * bh; ++i) {
        maskBuf[i] = 64;
    }

    // handle above row
    if (xd->upAvailable) {
        const int overlap = (kBlockSizeHigh[c.bsize] < kBlockSizeHigh[12 /*BLOCK_64X64*/]
                                 ? kBlockSizeHigh[c.bsize]
                                 : kBlockSizeHigh[12]) >>
            1;
        CalcTargetWeightedPredCtxt ctxt{maskBuf, wsrcBuf, above, aboveStride, overlap};
        foreachOverlappableNbAbove(is16bit, c.miCols, xd, miCol, kMaxNeighborObmc[miSizeWideLog2[c.bsize]],
                                   calcTargetWeightedPredAboveVisitor, &ctxt);
    }

    for (int i = 0; i < bw * bh; ++i) {
        wsrcBuf[i] *= 64;
        maskBuf[i] *= 64;
    }

    // handle left column
    if (xd->leftAvailable) {
        const int overlap = (kBlockSizeWide[c.bsize] < kBlockSizeWide[12 /*BLOCK_64X64*/]
                                 ? kBlockSizeWide[c.bsize]
                                 : kBlockSizeWide[12]) >>
            1;
        CalcTargetWeightedPredCtxt ctxt{maskBuf, wsrcBuf, left, leftStride, overlap};
        foreachOverlappableNbLeft(is16bit, c.miRows, xd, miRow, kMaxNeighborObmc[miSizeHighLog2[c.bsize]],
                                  calcTargetWeightedPredLeftVisitor, &ctxt);
    }

    const std::uint8_t* src = c.srcBuf + c.blkOrgX + c.blkOrgY * c.srcStride;

    for (int row = 0; row < bh; ++row) {
        for (int col = 0; col < bw; ++col) {
            wsrcBuf[col] = src[col] * srcScale - wsrcBuf[col];
        }
        wsrcBuf += bw;
        src += c.srcStride;
    }
}

// ---------- P2-8: pick_interintra_wedge ----------

// pick_interintra_wedge, mode_decision.c:314-341. residual1 = src - p1 and
// diff10 = p1 - p0 feed the fixed-sign (0) wedge pick. The reference's
// assert(svt_aom_is_interintra_wedge_used(bsize)) is a caller contract.
std::int64_t pickInterintraWedge(WedgePickCtx& ctx, int bsize, const std::uint8_t* const p0,
                                 const std::uint8_t* const p1, const std::uint8_t* srcBuf,
                                 std::uint32_t srcStride, const int* wedgeIdxCost, std::int8_t* wedgeIndexOut) {
    assert(isInterIntraWedgeUsed(bsize));
    const int bw = kBlockSizeWide[bsize];
    const int bh = kBlockSizeHigh[bsize];
    alignas(32) std::int16_t residual1[32 * 32];  // src - pred1
    alignas(32) std::int16_t diff10[32 * 32];     // pred1 - pred0

    if (ctx.hbdMd) {
        highbdSubtractBlockLocal(bh, bw, residual1, bw, (const std::uint16_t*)srcBuf, srcStride,
                                 (const std::uint16_t*)p1, bw);
        highbdSubtractBlockLocal(bh, bw, diff10, bw, (const std::uint16_t*)p1, bw, (const std::uint16_t*)p0, bw);
    } else {
        subtractBlockLocal(bh, bw, residual1, bw, srcBuf, srcStride, p1, bw);
        subtractBlockLocal(bh, bw, diff10, bw, p1, bw, p0, bw);
    }

    std::int8_t wedgeIndex = -1;
    const std::int64_t rd = pickWedgeFixedSign(ctx, bsize, residual1, diff10, kInterintraWedgeSign, &wedgeIndex,
                                               wedgeIdxCost);
    *wedgeIndexOut = wedgeIndex;
    return rd;
}

// ---------- P2-8: model_rd_for_sb_with_curvfit ----------

// model_rd_for_sb_with_curvfit, enc_inter_prediction.c:629-679. The body is
// the reference's loop: per-plane get_plane_block_size(bsize, ss, ss), SSE,
// ROUND_POWER_OF_TWO(sse, bd_round=0), model_rd_with_curvfit, then the plane
// out arrays. The sse callee is sse8/sseHighbd (svt_aom_sse_c /
// svt_aom_highbd_sse_c, enc_inter_prediction.c:615-627 / :600-613); the
// quantizer threads caller-side into the landed modelRdWithCurvfit.
void modelRdForSbWithCurvfit(const CurvfitSbCtx& c, int* outRateSum, std::int64_t* outDistSum,
                             int* planeRate, std::int64_t* planeSse, std::int64_t* planeDist) {
    const int bdRound = 0;
    const std::uint32_t fullLambda = c.hbdMd ? c.fullLambdaMd[1] : c.fullLambdaMd[0];
    std::int64_t rateSum = 0;
    std::int64_t distSum = 0;

    for (int plane = c.planeFrom; plane <= c.planeTo; ++plane) {
        const std::int32_t subsampling = plane == 0 ? 0 : 1;
        const int planeBsize = getPlaneBlockSize(c.bsize, subsampling, subsampling);
        std::int64_t dist, sse;
        int rate;
        if (c.hbdMd) {
            sse = sseHighbd(c.srcBuf, (int)c.srcStride, c.predBuf, (int)c.predStride, c.bw, c.bh);
        } else {
            sse = sse8(c.srcBuf, (int)c.srcStride, c.predBuf, (int)c.predStride, c.bw, c.bh);
        }
        sse = roundPowerOfTwo(sse, bdRound);
        modelRdWithCurvfit(planeBsize, sse, c.bw * c.bh, (std::int16_t)c.quantizer, fullLambda,
                           (std::uint32_t*)&rate, (std::uint64_t*)&dist);

        rateSum += rate;
        distSum += dist;

        if (planeRate) {
            planeRate[plane] = rate;
        }
        if (planeSse) {
            planeSse[plane] = sse;
        }
        if (planeDist) {
            planeDist[plane] = dist;
        }
    }

    *outRateSum = (int)rateSum;
    *outDistSum = distSum;
}

// ---------- P2-9: model_rd_for_sb, the psy/full-dist chain, switchable rate ----------

// get_effective_ac_bias, ac_bias.c:197-211 (the l16 rate_est.cpp:2122 twin;
// duplicated here because l17 cannot link l16).
double getEffectiveAcBias(double acBias, bool isIslice, std::uint8_t temporalLayerIndex) {
    if (isIslice) {
        return acBias * 0.3;
    }
    switch (temporalLayerIndex) {
    case 0: return acBias * 0.6;
    case 1: return acBias * 0.8;
    case 2: return acBias * 0.9;
    default: return acBias;
    }
}

// svt_aom_satd_c, common_dsp_rtcd.c:48-55 (the ac_bias.c callee).
std::int32_t satd(const std::int32_t* coeff, std::int32_t length) {
    std::int32_t sum = 0;
    for (std::int32_t i = 0; i < length; ++i) sum += std::abs(coeff[i]);
    return sum;
}

namespace {

// hadamard_col4, C_DEFAULT/picture_operators_c.c:73-83.
void hadamardCol4L17(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int16_t* coeff) {
    const std::int16_t b0 = (std::int16_t)((srcDiff[0 * srcStride] + srcDiff[1 * srcStride]) >> 1);
    const std::int16_t b1 = (std::int16_t)((srcDiff[0 * srcStride] - srcDiff[1 * srcStride]) >> 1);
    const std::int16_t b2 = (std::int16_t)((srcDiff[2 * srcStride] + srcDiff[3 * srcStride]) >> 1);
    const std::int16_t b3 = (std::int16_t)((srcDiff[2 * srcStride] - srcDiff[3 * srcStride]) >> 1);
    coeff[0] = (std::int16_t)(b0 + b2);
    coeff[1] = (std::int16_t)(b1 + b3);
    coeff[2] = (std::int16_t)(b0 - b2);
    coeff[3] = (std::int16_t)(b1 - b3);
}

// hadamard_col8, C_DEFAULT/picture_operators_c.c:119-146.
void hadamardCol8L17(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int16_t* coeff) {
    const std::int16_t b0 = (std::int16_t)(srcDiff[0 * srcStride] + srcDiff[1 * srcStride]);
    const std::int16_t b1 = (std::int16_t)(srcDiff[0 * srcStride] - srcDiff[1 * srcStride]);
    const std::int16_t b2 = (std::int16_t)(srcDiff[2 * srcStride] + srcDiff[3 * srcStride]);
    const std::int16_t b3 = (std::int16_t)(srcDiff[2 * srcStride] - srcDiff[3 * srcStride]);
    const std::int16_t b4 = (std::int16_t)(srcDiff[4 * srcStride] + srcDiff[5 * srcStride]);
    const std::int16_t b5 = (std::int16_t)(srcDiff[4 * srcStride] - srcDiff[5 * srcStride]);
    const std::int16_t b6 = (std::int16_t)(srcDiff[6 * srcStride] + srcDiff[7 * srcStride]);
    const std::int16_t b7 = (std::int16_t)(srcDiff[6 * srcStride] - srcDiff[7 * srcStride]);

    const std::int16_t c0 = (std::int16_t)(b0 + b2);
    const std::int16_t c1 = (std::int16_t)(b1 + b3);
    const std::int16_t c2 = (std::int16_t)(b0 - b2);
    const std::int16_t c3 = (std::int16_t)(b1 - b3);
    const std::int16_t c4 = (std::int16_t)(b4 + b6);
    const std::int16_t c5 = (std::int16_t)(b5 + b7);
    const std::int16_t c6 = (std::int16_t)(b4 - b6);
    const std::int16_t c7 = (std::int16_t)(b5 - b7);

    coeff[0] = (std::int16_t)(c0 + c4);
    coeff[7] = (std::int16_t)(c1 + c5);
    coeff[3] = (std::int16_t)(c2 + c6);
    coeff[4] = (std::int16_t)(c3 + c7);
    coeff[2] = (std::int16_t)(c0 - c4);
    coeff[6] = (std::int16_t)(c1 - c5);
    coeff[1] = (std::int16_t)(c2 - c6);
    coeff[5] = (std::int16_t)(c3 - c7);
}

}  // namespace

// svt_aom_hadamard_4x4_c, C_DEFAULT/picture_operators_c.c:85-115.
void hadamard4x4(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int32_t* coeff) {
    std::int16_t buffer[16];
    std::int16_t buffer2[16];
    std::int16_t* tmpBuf = &buffer[0];
    for (int idx = 0; idx < 4; ++idx) {
        hadamardCol4L17(srcDiff, srcStride, tmpBuf);
        tmpBuf += 4;
        ++srcDiff;
    }
    tmpBuf = &buffer[0];
    for (int idx = 0; idx < 4; ++idx) {
        hadamardCol4L17(tmpBuf, 4, buffer2 + 4 * idx);
        ++tmpBuf;
    }
    // Extra transpose to match SSE2 behavior (i.e. svt_aom_hadamard_4x4_sse2).
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            coeff[i * 4 + j] = (std::int32_t)buffer2[j * 4 + i];
        }
    }
}

// svt_aom_hadamard_8x8_c, C_DEFAULT/picture_operators_c.c:150-174.
void hadamard8x8(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int32_t* coeff) {
    std::int16_t buffer[64];
    std::int16_t buffer2[64];
    std::int16_t* tmpBuf = &buffer[0];
    for (int idx = 0; idx < 8; ++idx) {
        hadamardCol8L17(srcDiff, srcStride, tmpBuf);
        tmpBuf += 8;
        ++srcDiff;
    }
    tmpBuf = &buffer[0];
    for (int idx = 0; idx < 8; ++idx) {
        hadamardCol8L17(tmpBuf, 8, buffer2 + 8 * idx);
        ++tmpBuf;
    }
    for (int idx = 0; idx < 64; ++idx) {
        coeff[idx] = (std::int32_t)buffer2[idx];
    }
}

// svt_psy_distortion, ac_bias.c:22-99.
std::uint64_t psyDistortion(const std::uint8_t* input, std::uint32_t inputStride, const std::uint8_t* recon,
                            std::uint32_t reconStride, std::uint32_t width, std::uint32_t height) {
    std::uint64_t energyGap = 0;
    if (width >= 8 && height >= 8) { /* >8x8 */
        for (std::uint32_t j = 0; j < height; j += 8) {
            for (std::uint32_t i = 0; i < width; i += 8) {
                std::int32_t coeffs[64];
                std::int16_t blockAs16bit[64];
                const std::uint8_t* blockInput = input + j * inputStride + i;
                const std::uint8_t* reconInput = recon + j * reconStride + i;
                for (int h = 0; h < 8; h++) {
                    for (int w = 0; w < 8; w++) {
                        blockAs16bit[h * 8 + w] = blockInput[w];
                    }
                    blockInput += inputStride;
                }
                hadamard8x8(blockAs16bit, 8, coeffs);
                const std::int32_t inputEnergy = ((satd(coeffs, 64) + 2) >> 2) - ((coeffs[0] + 2) >> 2);
                for (int h = 0; h < 8; h++) {
                    for (int w = 0; w < 8; w++) {
                        blockAs16bit[h * 8 + w] = reconInput[w];
                    }
                    reconInput += reconStride;
                }
                hadamard8x8(blockAs16bit, 8, coeffs);
                const std::int32_t reconEnergy = ((satd(coeffs, 64) + 2) >> 2) - ((coeffs[0] + 2) >> 2);
                energyGap += (std::uint64_t)std::abs(inputEnergy - reconEnergy);
            }
        }
    } else {
        for (std::uint32_t j = 0; j < height; j += 4) { /* 4x4, 4x8, 4x16, 8x4, and 16x4 */
            for (std::uint32_t i = 0; i < width; i += 4) {
                std::int32_t coeffs[16];
                std::int16_t blockAs16bit[16];
                const std::uint8_t* blockInput = input + j * inputStride + i;
                const std::uint8_t* reconInput = recon + j * reconStride + i;
                for (int h = 0; h < 4; h++) {
                    for (int w = 0; w < 4; w++) {
                        blockAs16bit[h * 4 + w] = blockInput[w];
                    }
                    blockInput += inputStride;
                }
                hadamard4x4(blockAs16bit, 4, coeffs);
                const std::int32_t inputEnergy = (satd(coeffs, 16) << 1) - coeffs[0];
                for (int h = 0; h < 4; h++) {
                    for (int w = 0; w < 4; w++) {
                        blockAs16bit[h * 4 + w] = reconInput[w];
                    }
                    reconInput += reconStride;
                }
                hadamard4x4(blockAs16bit, 4, coeffs);
                const std::int32_t reconEnergy = (satd(coeffs, 16) << 1) - coeffs[0];
                energyGap += (std::uint64_t)std::abs(inputEnergy - reconEnergy);
            }
        }
    }
    return energyGap;
}

// get_svt_psy_full_dist, ac_bias.c:147-162. The hbd branch is the pinned
// build's #else (CONFIG_ENABLE_HIGH_BIT_DEPTH=0): return 0 (named deviation;
// the svt_psy_distortion_hbd twin is a P4 cell).
std::uint64_t getSvtPsyFullDist(const void* s, std::uint32_t so, std::uint32_t sp, const void* r,
                                std::uint32_t ro, std::uint32_t rp, std::uint32_t w, std::uint32_t h,
                                std::uint8_t isHbd, double acBias) {
    if (isHbd) {
        return 0;
    }
    return (std::uint64_t)std::llrint(psyDistortion((const std::uint8_t*)s + so, sp, (const std::uint8_t*)r + ro,
                                                    rp, w, h) *
                                      acBias);
}

// svt_spatial_full_distortion_kernel_c, C_DEFAULT/picture_operators_c.c:53-71.
std::uint64_t spatialFullDistortionKernel(const std::uint8_t* input, std::uint32_t inputOffset,
                                          std::uint32_t inputStride, const std::uint8_t* recon,
                                          std::int32_t reconOffset, std::uint32_t reconStride,
                                          std::uint32_t areaWidth, std::uint32_t areaHeight) {
    std::uint64_t spatialDistortion = 0;
    input += inputOffset;
    recon += reconOffset;
    for (std::uint32_t rowIndex = 0; rowIndex < areaHeight; ++rowIndex) {
        for (std::uint32_t columnIndex = 0; columnIndex < areaWidth; ++columnIndex) {
            const std::int64_t diff = (std::int64_t)input[columnIndex] - (std::int64_t)recon[columnIndex];
            spatialDistortion += (std::uint64_t)(diff * diff);
        }
        input += inputStride;
        recon += reconStride;
    }
    return spatialDistortion;
}

// svt_full_distortion_kernel16_bits_c, Codec/pic_operators.c:100-123.
std::uint64_t fullDistortionKernel16Bits(const std::uint8_t* input, std::uint32_t inputOffset,
                                         std::uint32_t inputStride, const std::uint8_t* pred,
                                         std::int32_t predOffset, std::uint32_t predStride,
                                         std::uint32_t areaWidth, std::uint32_t areaHeight) {
    std::uint64_t sseDistortion = 0;
    const std::uint16_t* input16bit = (const std::uint16_t*)input + inputOffset;
    const std::uint16_t* pred16bit = (const std::uint16_t*)pred + predOffset;
    for (std::uint32_t rowIndex = 0; rowIndex < areaHeight; ++rowIndex) {
        for (std::uint32_t columnIndex = 0; columnIndex < areaWidth; ++columnIndex) {
            const std::int64_t diff = (std::int64_t)input16bit[columnIndex] - (std::int64_t)pred16bit[columnIndex];
            sseDistortion += (std::uint64_t)(diff * diff);
        }
        input16bit += inputStride;
        pred16bit += predStride;
    }
    return sseDistortion;
}

// model_rd_for_sb, enc_inter_prediction.c:1983-2045.
void modelRdForSb(const ModelRdSbCtx& c, int planeFrom, int planeTo, std::int32_t* outRateSum,
                  std::int64_t* outDistSum) {
    std::uint64_t rateSum = 0;
    std::uint64_t distSum = 0;

    const double effectiveAcBias = getEffectiveAcBias(c.acBias, c.isISlice != 0, c.temporalLayerIndex);
    const std::uint8_t hbd = (c.bitDepth > 8) ? 1 : 0;

    for (int plane = planeFrom; plane <= planeTo; ++plane) {
        const std::uint32_t inputOffset =
            (std::uint32_t)(plane ? (c.blkOrgY >> c.ssY) * (std::int32_t)c.inputStride[plane] + (c.blkOrgX >> c.ssX)
                                  : c.blkOrgY * (std::int32_t)c.inputStride[plane] + c.blkOrgX);
        const std::uint32_t width = plane ? c.bwidthUv : c.bwidth;
        const std::uint32_t height = plane ? c.bheightUv : c.bheight;
        std::uint64_t sse = hbd
            ? fullDistortionKernel16Bits(c.inputBuf[plane], inputOffset, c.inputStride[plane], c.predBuf[plane], 0,
                                         c.predStride[plane], width, height)
            : spatialFullDistortionKernel(c.inputBuf[plane], inputOffset, c.inputStride[plane], c.predBuf[plane], 0,
                                          c.predStride[plane], width, height);
        if (effectiveAcBias) {
            sse += getSvtPsyFullDist(c.inputBuf[plane], inputOffset, c.inputStride[plane], c.predBuf[plane], 0,
                                     c.predStride[plane], width, height, hbd,
                                     plane ? c.acBias : effectiveAcBias);
        }

        std::uint32_t rate;
        std::uint64_t dist;
        const std::int16_t quantizer = c.yDequantQtx[c.baseQIdx][1];
        const int shift = 2 * ((int)c.bitDepth - 8);
        const std::uint64_t roundedSse =
            (sse + (((std::uint64_t)1 << shift) >> 1)) >> shift;
        modelRdFromSse(ebNumPelsLog2Lookup[plane == 0 ? c.bsize : c.bsizeUv], quantizer, c.bitDepth, roundedSse, &rate,
                       &dist, 0);
        rateSum += rate;
        distSum += dist;
    }

    *outRateSum = (std::int32_t)rateSum;
    *outDistSum = (std::int64_t)distSum;
}

// svt_aom_is_nontrans_global_motion, entropy_coding.c:1575-1596. The
// CONFIG_ENABLE_GLOBAL_MOTION guard is live = 1 in the pinned build.
bool isNontransGlobalMotion(const BlockMiCarrier* blockMi, int bsize, const std::int32_t* gmWmtype) {
    // First check if all modes are GLOBALMV. GLOBALMV = 15, GLOBAL_GLOBALMV = 23
    // (definitions.h:1183/:1192); the compound range is NEAREST_NEARESTMV (17)
    // .. NEW_NEWMV (24).
    if (blockMi->mode != kPredGlobalMv && blockMi->mode != 23) {
        return false;
    }
    if (kBlockSizeWide[bsize] < 8 || kBlockSizeHigh[bsize] < 8) {
        return false;
    }
    const bool isCompound = blockMi->mode >= 17 && blockMi->mode <= 24;
    for (int ref = 0; ref < 1 + (isCompound ? 1 : 0); ++ref) {
        if ((int)gmWmtype[blockMi->refFrame[ref]] == kTransformationTranslation) {
            return false;
        }
    }
    return true;
}

// av1_is_interp_needed_md, rd_cost.h:71-83.
bool isInterpNeededMd(const BlockMiCarrier* blockMi, int bsize, const std::int32_t* gmWmtype) {
    /*Disable check on skip_mode_allowed (i.e. skip_mode).  If IFS is selected, skip_mode will be
     *disabled.*/
    if (blockMi->motionMode == kWarpedCausal) {
        return false;
    }
    if (isNontransGlobalMotion(blockMi, bsize, gmWmtype)) {
        return false;
    }
    return true;
}

namespace {

// av1_extract_interp_filter (filter.h:60-62) + svt_aom_get_ref_filter_type
// (entropy_coding.c:1522-1527) over the ObmcNbMi neighbor carrier.
inline std::int32_t extractFilterL17(std::uint32_t filters, int xFilter) {
    return (std::int32_t)((filters >> (xFilter ? 16 : 0)) & 0xffff);
}

inline std::int32_t refFilterType(const ObmcNbMi& refMbmi, int dir, std::int32_t refFrame) {
    return ((refMbmi.refFrame0 == refFrame || refMbmi.refFrame1 == refFrame)
                ? extractFilterL17(refMbmi.interpFilters, dir & 0x01)
                : (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS);
}

// svt_aom_get_pred_context_switchable_interp, entropy_coding.c:1530-1573.
std::int32_t predContextSwitchableInterp(std::int32_t rf0, std::int32_t rf1, const ObmcXd* xd, int dir) {
    const std::int32_t ctxOffset =
        (rf1 > 0 /*INTRA_FRAME*/) ? (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS + 1 : 0;
    const std::int32_t refFrame = rf0;
    std::int32_t filterTypeCtx =
        ctxOffset + (dir & 0x01) * (((std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS + 1) * 2);
    std::int32_t leftType = (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS;
    std::int32_t aboveType = (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS;
    if (xd->leftAvailable) {
        leftType = refFilterType(xd->mi[-1], dir, refFrame);
    }
    if (xd->upAvailable) {
        aboveType = refFilterType(xd->mi[-xd->miStride], dir, refFrame);
    }
    if (leftType == aboveType) {
        filterTypeCtx += leftType;
    } else if (leftType == (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS) {
        filterTypeCtx += aboveType;
    } else if (aboveType == (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS) {
        filterTypeCtx += leftType;
    } else {
        filterTypeCtx += (std::int32_t)convolve::InterpFilter::SWITCHABLE_FILTERS;
    }
    return filterTypeCtx;
}

}  // namespace

// svt_aom_get_switchable_rate, rd_cost.c:849-866 (the l17 carrier form; the
// l16 inter_cost.cpp:110 twin is over InterBlockMi/InterCostPcs/InterCostCtx).
std::int32_t getSwitchableRate(const BlockMiCarrier& blockMi, const InterPdCtxCarrier& ctx, bool enableDualFilter) {
    if (ctx.interpolationFilter != (std::int32_t)convolve::InterpFilter::SWITCHABLE) {
        return 0;
    }
    assert(ctx.xd != nullptr);
    assert(ctx.switchableInterpFacBits != nullptr);
    std::int32_t interFilterCost = 0;
    const int maxDir = enableDualFilter ? 2 : 1;
    for (int dir = 0; dir < maxDir; ++dir) {
        const std::int32_t predCtx =
            predContextSwitchableInterp(blockMi.refFrame[0], blockMi.refFrame[1], ctx.xd, dir);
        const std::int32_t filter = extractFilterL17(blockMi.interpFilters, dir);
        interFilterCost += ctx.switchableInterpFacBits[predCtx][filter];
    }
    return interFilterCost;
}

// ---------- P2-9b: interpolation_filter_search + interPuPredictionAv1 ----------

namespace {

// is_inter_compound_mode, definitions.h:1603-1608 (NEAREST_NEARESTMV=17 ..
// NEW_NEWMV=24).
inline bool isInterpCompoundModeL17(int mode) {
    return mode >= 17 && mode <= 24;
}

// Build the model_rd_for_sb carrier from the IFS/dispatcher state: the input
// picture is pcs->ppcs->enhanced_pic (or pcs->input_frame16bit for the hbd
// arm), the prediction buffer is cand.pred or ctx->scratch_prediction_ptr.
ModelRdSbCtx makeModelRdSbCtx(const InterPredictionCarrier& c, const InterPdCtxCarrier& ctx,
                              const PictureBufferDesc* pred, std::uint8_t bitDepth) {
    ModelRdSbCtx m{};
    const PictureBufferDesc* in = (bitDepth > 8 && c.inputFrame16bit)
        ? c.inputFrame16bit
        : ((c.pcs && c.pcs->ppcs) ? c.pcs->ppcs->enhancedPic : c.enhancedPic);
    if (in) {
        m.inputBuf[0] = in->yBuffer;
        m.inputBuf[1] = in->uBuffer;
        m.inputBuf[2] = in->vBuffer;
        m.inputStride[0] = (std::uint32_t)in->yStride;
        m.inputStride[1] = (std::uint32_t)in->uStride;
        m.inputStride[2] = (std::uint32_t)in->vStride;
    }
    if (pred) {
        m.predBuf[0] = pred->yBuffer;
        m.predBuf[1] = pred->uBuffer;
        m.predBuf[2] = pred->vBuffer;
        m.predStride[0] = (std::uint32_t)pred->yStride;
        m.predStride[1] = (std::uint32_t)pred->uStride;
        m.predStride[2] = (std::uint32_t)pred->vStride;
    }
    m.blkOrgX = ctx.blkOrgX;
    m.blkOrgY = ctx.blkOrgY;
    m.bwidth = (std::uint32_t)ctx.bwidth;
    m.bheight = (std::uint32_t)ctx.bheight;
    m.bwidthUv = (std::uint32_t)ctx.bwidthUv;
    m.bheightUv = (std::uint32_t)ctx.bheightUv;
    m.bsize = ctx.bsize;
    m.bsizeUv = ctx.bsizeUv;
    m.ssX = c.ssX;
    m.ssY = c.ssY;
    m.acBias = c.acBias;
    m.isISlice = c.isISlice;
    m.temporalLayerIndex = c.temporalLayerIndex;
    m.yDequantQtx = c.yDequantQtx;
    m.baseQIdx = c.baseQIdx;
    m.bitDepth = bitDepth;
    return m;
}

}  // namespace

// interpolation_filter_search, enc_inter_prediction.c:2064-2205.
void interpolationFilterSearch(InterPredictionCarrier& c, InterPdCtxCarrier& ctx, InterpCand& cand,
                               PictureBufferDesc* refPicList0, PictureBufferDesc* refPicList1,
                               std::uint8_t hbdMd, std::uint8_t bitDepth) {
    static const std::uint32_t kIfsSmoothBias[64] = {
        130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130,
        120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120,
        110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110, 110,
        100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100};
    static const int32_t kFilterSets[9][2] = {
        {0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2},
    };

    const std::uint8_t enableDualFilter = c.enableDualFilter;
    const std::uint32_t orgInterpFilters = cand.blockMi.interpFilters;
    const bool secondRef = cand.blockMi.refFrame[1] > 0;
    const bool isFp = (cand.blockMi.mv[0].x % 8 == 0) && (cand.blockMi.mv[0].y % 8 == 0) &&
        (!secondRef || ((cand.blockMi.mv[1].x % 8 == 0) && (cand.blockMi.mv[1].y % 8 == 0))) &&
        (c.isNotScaled != 0);
    const std::uint32_t fullLambdaDivided =
        hbdMd ? (c.fullLambdaMd[1] >> (2 * ((int)bitDepth - 8))) : c.fullLambdaMd[0];

    assert(c.interpolationFilter == (std::int32_t)convolve::InterpFilter::SWITCHABLE);
    assert(isInterpNeededMd(&cand.blockMi, ctx.bsize, c.gmWmtype));
    // getSwitchableRate reads the frame filter from the InterPdCtxCarrier
    // (the reference passes frm_hdr); keep the carrier's view in sync with c.
    ctx.interpolationFilter = c.interpolationFilter;

    const ObmcXd emptyXd{};
    const ObmcXd& xd = ctx.xd ? *ctx.xd : emptyXd;

    std::int32_t switchableRate = 0;
    std::uint64_t rd = ~(std::uint64_t)0;
    std::uint32_t bestFilters = 0;

    // Loop over allowable filter combinations and select the best one.
    for (unsigned int i = 0; i < 9; ++i) {
        if (enableDualFilter == 0 && kFilterSets[i][0] != kFilterSets[i][1]) {
            continue;
        }
        cand.blockMi.interpFilters = convolve::makeInterpFilters((convolve::InterpFilter)kFilterSets[i][0],
                                                                 (convolve::InterpFilter)kFilterSets[i][1]);
        const std::int32_t tmpRs = getSwitchableRate(cand.blockMi, ctx, enableDualFilter != 0);
        std::uint64_t tmpRd;

        if (isFp) {
            tmpRd = (std::uint64_t)rdCost(fullLambdaDivided, tmpRs, 0);
        } else {
            // Skip the prediction if the interp filter matches the current
            // interp filter for MDS1 or higher (previously performed at MDS0)
            // and the 8-bit cell is in use.
            const bool isPredBufferReady = (cand.validLumaPred != 0) &&
                (cand.blockMi.interpFilters == orgInterpFilters) && (c.mdStage > 0) && (bitDepth == 8);
            if (!isPredBufferReady) {
                interPrediction(c, cand.blockMi, &cand.wmParams0, &cand.wmParams1, xd, ctx.bsize, c.shape,
                                true /*use_precomputed_obmc*/,
                                c.needHbdCompMds3 ? false : true /*use_precomputed_ii*/,
                                c.reconNeighY, c.reconNeighCb, c.reconNeighCr, refPicList0, refPicList1,
                                (std::uint16_t)ctx.blkOrgX, (std::uint16_t)ctx.blkOrgY, c.scratchPredictionPtr,
                                0, 0, kPicBufDescLumaMask, (std::uint8_t)(hbdMd ? 10 : 8), 0, c.predictIntra,
                                c.pack2d);
            }
            std::int32_t tmpRate = 0;
            std::int64_t tmpDist = 0;
            ModelRdSbCtx m = makeModelRdSbCtx(c, ctx, isPredBufferReady ? cand.pred : c.scratchPredictionPtr,
                                              (std::uint8_t)(hbdMd ? 10 : 8));
            modelRdForSb(m, 0, 0, &tmpRate, &tmpDist);
            tmpRd = (std::uint64_t)rdCost(fullLambdaDivided, tmpRs + tmpRate, tmpDist);
        }

        if (c.vqIfs && c.isNoiseLevel) {
            if (kFilterSets[i][0] == 1 || kFilterSets[i][1] == 1) {
                tmpRd = (tmpRd * kIfsSmoothBias[c.pictureQp]) / 100;
            }
        }

        if (tmpRd < rd) {
            rd = tmpRd;
            switchableRate = tmpRs;
            bestFilters = cand.blockMi.interpFilters;
        }
    }

    cand.blockMi.interpFilters = bestFilters;
    // If a new interp filter was selected, the existing pred is not valid
    // (unless it is a fullpel MV, where the filter does not impact pred).
    if (!isFp && orgInterpFilters != bestFilters) {
        cand.validLumaPred = 0;
    }
    // If filters are non-zero, cannot use skip_mode: IFS wins over skip_mode.
    if (cand.skipModeAllowed && cand.blockMi.interpFilters != 0) {
        cand.skipModeAllowed = 0;
    }
    cand.fastLumaRate += (std::uint64_t)switchableRate;
}

// svt_aom_inter_pu_prediction_av1, enc_inter_prediction.c:3816-3880.
void interPuPredictionAv1(std::uint8_t hbdMd, InterPredictionCarrier& c, InterPdCtxCarrier& ctx,
                          InterpCand& cand) {
    const std::uint8_t bitDepth = hbdMd ? c.encoderBitDepth : 8;
    const bool isCompound = isInterpCompoundModeL17(cand.blockMi.mode);
    // The reference reads pcs->ppcs->is_not_scaled in both the IFS gate and
    // the predictor; keep the carrier's copy in sync with the ppcs wall.
    if (c.pcs && c.pcs->ppcs) c.isNotScaled = c.pcs->ppcs->isNotScaled;

    PictureBufferDesc* refPicList0 = c.pcs ? getRefPicBuffer(*c.pcs, cand.blockMi.refFrame[0]) : nullptr;
    PictureBufferDesc* refPicList1 = c.pcs ? getRefPicBuffer(*c.pcs, cand.blockMi.refFrame[1]) : nullptr;
    if (cand.blockMi.useIntrabc) {
        refPicList0 = c.pcs ? getReconPic(*c.pcs, hbdMd != 0) : nullptr;
        refPicList1 = nullptr;
    }

    if (c.mdsDoIfs && c.interpolationFilter == (std::int32_t)convolve::InterpFilter::SWITCHABLE &&
        !cand.blockMi.useIntrabc && isInterpNeededMd(&cand.blockMi, ctx.bsize, c.gmWmtype)) {
        interpolationFilterSearch(c, ctx, cand, refPicList0, refPicList1, hbdMd, bitDepth);
    }

    std::uint32_t componentMask = c.mdsDoChroma ? kPicBufDescFullMask : kPicBufDescLumaMask;
    // Skip luma prediction if the luma pred is already valid from an earlier
    // stage (MDS1+), except for DIFFWTD which needs the luma samples for the
    // mask generation.
    if (c.mdStage >= 1 && cand.validLumaPred) {
        if (componentMask == kPicBufDescFullMask && !c.needHbdCompMds3) {
            if (!isCompound || cand.blockMi.interinterComp.type != CompoundDiffwtd) {
                componentMask = kPicBufDescChromaMask;
            }
        }
    }

    const ObmcXd emptyXd{};
    const ObmcXd& xd = ctx.xd ? *ctx.xd : emptyXd;
    interPrediction(c, cand.blockMi, &cand.wmParams0, &cand.wmParams1, xd, ctx.bsize, c.shape,
                    c.needHbdCompMds3 ? false : true /*use_precomputed_obmc*/,
                    c.needHbdCompMds3 ? false : true /*use_precomputed_ii*/,
                    c.reconNeighY, c.reconNeighCb, c.reconNeighCr, refPicList0, refPicList1,
                    (std::uint16_t)ctx.blkOrgX, (std::uint16_t)ctx.blkOrgY, cand.pred, 0, 0, componentMask,
                    (std::uint8_t)(hbdMd ? 10 : 8), 0, c.predictIntra, c.pack2d);
}

} // namespace inter
