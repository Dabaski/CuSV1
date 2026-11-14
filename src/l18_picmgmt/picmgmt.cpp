// l18_picmgmt - pcs.c spans (picture-parent-control-set layout helpers).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/pcs.c.
#include "picmgmt.h"

#include <cassert>
#include <cstdlib>
#include <cstring>

namespace l18_picmgmt {


// svt_aom_get_out_buffer_size (pcs.c:374-379): the raw 4:2:0 frame size / 4
// as the starting bitstream capacity; the entropy writer grows on demand.
std::uint32_t getOutBufferSize(std::uint32_t pictureWidth, std::uint32_t pictureHeight) {
    return pictureWidth * pictureHeight * 3 / 2 / 4; // raw 4:2:0 frame size / 4
}

// svt_aom_get_max_allocated_me_refs (pcs.c:88-93): verbatim arithmetic. The
// uint8_t params promote to int, so ref_count_used_list0 - 1 can go -1 and
// the final uint8_t store truncates (pinned by the 0,0 fixture).
void getMaxAllocatedMeRefs(std::uint8_t refCountUsedList0, std::uint8_t refCountUsedList1,
                           std::uint8_t* maxRefToAlloc, std::uint8_t* maxCandToAlloc) {
    *maxRefToAlloc = static_cast<std::uint8_t>(refCountUsedList0 + refCountUsedList1);
    *maxCandToAlloc = static_cast<std::uint8_t>(refCountUsedList0 + refCountUsedList1 +
                                                (refCountUsedList0 * refCountUsedList1) +
                                                (refCountUsedList0 - 1) + (refCountUsedList1 == 3 ? 1 : 0));
}

// set_restoration_unit_size (pcs.c:29-41): the (void) parameter casts are
// the reference's own lines :30-:33.
void setRestorationUnitSize(std::int32_t width, std::int32_t height, std::int32_t sx, std::int32_t sy,
                            RestorationInfo* rst) {
    (void)width;
    (void)height;
    (void)sx;
    (void)sy;

    std::int32_t s = 0;

    rst[0].restorationUnitSize = restorationUnitSizeMax;

    rst[1].restorationUnitSize = rst[0].restorationUnitSize >> s;
    rst[2].restorationUnitSize = rst[1].restorationUnitSize;
}

// segmentation_map_ctor (pcs.c:69-77) + segmentation_map_dctor (pcs.c:58-61).
EbErrorType segmentationMapCtor(SegmentationNeighborMap* segNeighborMap, std::uint16_t picWidth,
                                std::uint16_t picHeight) {
    const std::uint32_t numElements = static_cast<std::uint32_t>(picWidth >> miSizeLog2) *
        static_cast<std::uint32_t>(picHeight >> miSizeLog2);

    segNeighborMap->mapSize = numElements;
    segNeighborMap->data = static_cast<std::uint8_t*>(std::calloc(numElements, 1));
    return EB_ErrorNone;
}

void segmentationMapDctor(SegmentationNeighborMap* segNeighborMap) {
    std::free(segNeighborMap->data);
}

// SVT_EFFECTIVE_BIT_DEPTH / SVT_EFFECTIVE_IS_16BIT_PIPELINE
// (EbConfigMacros.h:292-294): both are the identity macro in the pinned
// build (CONFIG_ENABLE_HIGH_BIT_DEPTH 1), folded to constexpr helpers.
constexpr std::uint32_t effectiveBitDepth(std::uint32_t bitDepth) {
    return bitDepth;
}
constexpr bool effectiveIs16bitPipeline(std::uint32_t v) {
    return v != 0;
}

// recon_coef_update_param (pcs.c:261-293). The reference's
// svt_recon_picture_buffer_desc_update calls route to the landed
// reconPictureBufferDescUpdate (pic_buffer_desc.c:417-:442).
EbErrorType reconCoefUpdateParam(EncDecSetLite* encDecSet, const Scs* scs) {
    PicBufferDescInitData inputPicBufDescInitData;
    const bool is16bit = effectiveBitDepth(scs->encoderBitDepth) > EB_EIGHT_BIT ? true : false;
    // Init Picture Init data
    inputPicBufDescInitData.maxWidth = scs->maxInputLumaWidth;
    inputPicBufDescInitData.maxHeight = scs->maxInputLumaHeight;
    inputPicBufDescInitData.bitDepth = static_cast<EbBitDepth>(scs->encoderBitDepth);
    inputPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_FULL_MASK;
    inputPicBufDescInitData.colorFormat = scs->staticConfig.encoderColorFormat;
    std::uint16_t padding = static_cast<std::uint16_t>(scs->sbSize + 32);
    if (scs->staticConfig.superresMode > superresNone || scs->staticConfig.resizeMode > resizeNone) {
        padding = static_cast<std::uint16_t>(padding + scs->sbSize);
    }
    inputPicBufDescInitData.border = padding;
    inputPicBufDescInitData.splitMode = false;

    //  Reconstructed Picture Buffer
    if (is16bit) {
        reconPictureBufferDescUpdate(encDecSet->reconPic16bit, &inputPicBufDescInitData);
        reconPictureBufferDescUpdate(encDecSet->reconPic, &inputPicBufDescInitData);
    } else {
        reconPictureBufferDescUpdate(encDecSet->reconPic, &inputPicBufDescInitData);
        if (effectiveIs16bitPipeline(scs->is16bitPipeline)) {
            inputPicBufDescInitData.bitDepth = EB_SIXTEEN_BIT;
            reconPictureBufferDescUpdate(encDecSet->reconPic16bit, &inputPicBufDescInitData);
        }
    }

    // SB Array
    encDecSet->b64TotalCount = scs->b64TotalCount;

    return EB_ErrorNone;
}

// pcs_update_param (pcs.c:384-456). The reference's
// svt_picture_buffer_desc_update routes to the landed
// pictureBufferDescUpdate (pic_buffer_desc.c:192-:219) and
// set_restoration_unit_size to the landed setRestorationUnitSize.
EbErrorType pcsUpdateParam(PcsCarrier* pcs, std::int8_t encMode, bool enableRestoration) {
    (void)encMode; // consumed only by the threaded restoration decision (named deviation)
    const Scs* scs = pcs->scs;
    // Max/Min CU Sizes
    const std::uint32_t maxBlkSize = scs->superBlockSize;

    const bool is16bit = effectiveBitDepth(scs->encoderBitDepth) > EB_EIGHT_BIT ? true : false;
    // Init Picture Init data
    PicBufferDescInitData coeffBufferDescInitData;
    const std::uint16_t padding = static_cast<std::uint16_t>(scs->superBlockSize + 32);

    coeffBufferDescInitData.maxWidth = scs->maxInputLumaWidth;
    coeffBufferDescInitData.maxHeight = scs->maxInputLumaHeight;
    coeffBufferDescInitData.bitDepth = EB_SIXTEEN_BIT;
    coeffBufferDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_FULL_MASK;
    coeffBufferDescInitData.colorFormat = scs->staticConfig.encoderColorFormat;

    coeffBufferDescInitData.border = padding;
    coeffBufferDescInitData.splitMode = false;
    coeffBufferDescInitData.is16bitPipeline = effectiveIs16bitPipeline(scs->is16bitPipeline);
    if ((is16bit) || (effectiveIs16bitPipeline(scs->is16bitPipeline))) {
        pictureBufferDescUpdate(pcs->inputFrame16bit, &coeffBufferDescInitData);
    }
    if (enableRestoration) {
        setRestorationUnitSize(scs->maxInputLumaWidth, scs->maxInputLumaHeight, 1, 1, pcs->rstInfo);
    }
    pcs->frameWidth = scs->maxInputLumaWidth;
    pcs->frameHeight = scs->maxInputLumaHeight;
    // SB Array
    pcs->b64TotalCount = scs->b64TotalCount;
    std::uint16_t sbOriginX = 0;
    std::uint16_t sbOriginY = 0;

    const std::uint16_t pictureSbW =
        static_cast<std::uint16_t>(divideAndCeil(scs->maxInputLumaWidth, scs->sbSize));
    const std::uint16_t pictureSbH =
        static_cast<std::uint16_t>(divideAndCeil(scs->maxInputLumaHeight, scs->sbSize));
    const std::uint16_t allSb = static_cast<std::uint16_t>(pictureSbW * pictureSbH);
    pcs->sbTotalCount = scs->sbTotalCount;

    for (std::uint16_t sbIndex = 0; sbIndex < allSb; ++sbIndex) {
        pcs->sbPtrArray[sbIndex]->orgX = static_cast<std::uint32_t>(sbOriginX * maxBlkSize);
        pcs->sbPtrArray[sbIndex]->orgY = static_cast<std::uint32_t>(sbOriginY * maxBlkSize);

        pcs->sbPtrArray[sbIndex]->index = sbIndex;
        // Increment the Order in coding order (Raster Scan Order)
        sbOriginY = (sbOriginX == pictureSbW - 1) ? static_cast<std::uint16_t>(sbOriginY + 1) : sbOriginY;
        sbOriginX = (sbOriginX == pictureSbW - 1) ? 0 : static_cast<std::uint16_t>(sbOriginX + 1);
    }

    const std::uint32_t miStride = pictureSbW * (scs->sbSize >> miSizeLog2);
    for (std::uint16_t miH = 0; miH < pictureSbH * (scs->sbSize >> miSizeLog2); miH++) {
        for (std::uint16_t miW = 0; miW < pictureSbW * (scs->sbSize >> miSizeLog2); miW++) {
            const std::uint16_t miGridIdx = static_cast<std::uint16_t>(miH * miStride + miW);
            const std::uint32_t d =
                static_cast<std::uint32_t>(pcs->disallow4x4AllFrames + pcs->disallow8x8AllFrames);
            const std::uint16_t mipIdx = static_cast<std::uint16_t>(
                (miH >> d) * (miStride >> d) + (miW >> d));
            pcs->miGridBase[miGridIdx] = static_cast<std::uint8_t*>(pcs->mip) + mipIdx * pcs->mipElemSize;
        }
    }
    pcs->miStride = static_cast<std::int32_t>(pictureSbW * (scs->sbSize >> miSizeLog2));
    return EB_ErrorNone;
}

// ppcs_update_param (pcs.c:1186-1221). The reference's
// svt_picture_buffer_desc_update routes to the landed pictureBufferDescUpdate.
EbErrorType ppcsUpdateParam(PpcsCarrier* ppcs) {
    const Scs* scs = ppcs->scs;

    if (ppcs->av1Cm->colorFormat >= EB_YUV422) {
        PicBufferDescInitData inputPicBufDescInitData;
        inputPicBufDescInitData.maxWidth = scs->maxInputLumaWidth;
        inputPicBufDescInitData.maxHeight = scs->maxInputLumaHeight;
        inputPicBufDescInitData.bitDepth = EB_EIGHT_BIT; // Should be 8bit
        inputPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_CHROMA_MASK;
        inputPicBufDescInitData.border = scs->border;
        inputPicBufDescInitData.colorFormat = EB_YUV420; // set to 420 for MD
        inputPicBufDescInitData.splitMode = false;
        pictureBufferDescUpdate(ppcs->chromaDownsampledPic, &inputPicBufDescInitData);
    }
    // GOP
    ppcs->b64TotalCount = scs->b64TotalCount;
    ppcs->av1Cm->miStride = static_cast<std::int32_t>(scs->picWidthInB64 * (64u / 4));

    ppcs->av1Cm->frmSize.frameWidth =
        static_cast<std::uint16_t>(scs->maxInputLumaWidth - scs->maxInputPadRight);
    ppcs->av1Cm->frmSize.frameHeight =
        static_cast<std::uint16_t>(scs->maxInputLumaHeight - scs->maxInputPadBottom);
    ppcs->av1Cm->frmSize.superresUpscaledWidth =
        static_cast<std::uint16_t>(scs->maxInputLumaWidth - scs->maxInputPadRight);
    ppcs->av1Cm->frmSize.superresUpscaledHeight =
        static_cast<std::uint16_t>(scs->maxInputLumaHeight - scs->maxInputPadBottom);
    ppcs->av1Cm->frmSize.superresDenominator = static_cast<std::uint8_t>(scaleNumerator);
    ppcs->av1Cm->miCols = scs->maxInputLumaWidth >> miSizeLog2;
    ppcs->av1Cm->miRows = scs->maxInputLumaHeight >> miSizeLog2;

    ppcs->alignedWidth = scs->maxInputLumaWidth;
    ppcs->alignedHeight = scs->maxInputLumaHeight;
    ppcs->frameWidth = scs->maxInputLumaWidth;
    ppcs->frameHeight = scs->maxInputLumaHeight;
    ppcs->renderWidth = scs->maxInputLumaWidth;
    ppcs->renderHeight = scs->maxInputLumaHeight;

    return EB_ErrorNone;
}

// svt_aom_get_enable_me_8x8 (enc_mode_config.c:146-173), duplicated - l18
// cannot link l16 (the SYM1 duplication precedent).
std::uint8_t enableMe8x8(EncMode encMode, ResolutionRange inputResolution, bool rtcTune) {
    std::uint8_t enableMe8x8Out = 0;
    if (rtcTune) {
        if (encMode <= ENC_M8) {
            if (inputResolution <= INPUT_SIZE_720p_RANGE) {
                enableMe8x8Out = 1;
            } else {
                enableMe8x8Out = 0;
            }
        } else {
            enableMe8x8Out = 0;
        }
    } else {
        if (encMode <= ENC_M5) {
            enableMe8x8Out = 1;
        } else if (encMode <= ENC_M8) {
            if (inputResolution <= INPUT_SIZE_720p_RANGE) {
                enableMe8x8Out = 1;
            } else {
                enableMe8x8Out = 0;
            }
        } else {
            enableMe8x8Out = 0;
        }
    }

    return enableMe8x8Out;
}

// svt_aom_get_enable_me_16x16 (enc_mode_config.c:175-179), duplicated.
std::uint8_t enableMe16x16(EncMode encMode) {
    (void)encMode;
    std::uint8_t enableMe16x16Out = 1;
    return enableMe16x16Out;
}

// me_update_param (pcs.c:1414-1419).
EbErrorType meUpdateParam(MeDataLite* meData, const Scs* scs) {
    meData->b64TotalCount = scs->b64TotalCount;
    return EB_ErrorNone;
}

// The number_of_pus ladder of svt_aom_me_sb_results_ctor (pcs.c:104-110),
// carved out of the allocation shell (named carve).
std::uint32_t meSbResultsPuCount(EncMode encMode, ResolutionRange resolution, bool rtcTune) {
    return enableMe16x16(encMode)
        ? enableMe8x8(encMode, resolution, rtcTune) ? squarePuCount : maxSb64PuCountNo8x8
        : maxSb64PuCountWo16x16;
}

// get_stats_buf_size (encoder.h:119-122).
int getStatsBufSize(int numLapBuffer, int numLagBuffer) {
    /* if lookahead is enabled return num_lap_buffers else num_lag_buffers */
    return (numLapBuffer > 0 ? numLapBuffer + 1 : numLagBuffer);
}

// svt_av1_twopass_zero_stats (firstpass.c:133-139), duplicated.
void twopassZeroStats(FirstpassStatsLite* section) {
    section->frame = 0.0;
    section->codedError = 0.0;
    section->count = 0.0;
    section->duration = 1.0;
    std::memset(&section->statStruct, 0, sizeof(StatStructLite));
}

// create_stats_buffer (encode_context.c:18-49). The EB_MALLOC_ARRAY
// allocations are the standard heap here (named deviation) - new[] for the
// ring and the two totals; the EB_CREATE_MUTEX OS wall is parked
// (stats_in_write_mutex left untouched, named deviation).
EbErrorType createStatsBuffer(FirstpassStatsLite** frameStatsBuffer, StatsBufferCtxLite* statsBufContext,
                              int numLapBuffers) {
    const int size = getStatsBufSize(numLapBuffers, maxLagBuffers);
    *frameStatsBuffer = new FirstpassStatsLite[size];
    if (*frameStatsBuffer == nullptr) {
        return EB_ErrorInsufficientResources;
    }

    statsBufContext->statsInStart = *frameStatsBuffer;
    statsBufContext->statsInEndWrite = statsBufContext->statsInStart;
    statsBufContext->statsInEnd = statsBufContext->statsInStart;
    statsBufContext->statsInBufEnd = statsBufContext->statsInStart + size;

    statsBufContext->totalLeftStats = new FirstpassStatsLite[1];
    if (statsBufContext->totalLeftStats == nullptr) {
        return EB_ErrorInsufficientResources;
    }
    twopassZeroStats(statsBufContext->totalLeftStats);
    statsBufContext->totalStats = new FirstpassStatsLite[1];
    if (statsBufContext->totalStats == nullptr) {
        return EB_ErrorInsufficientResources;
    }
    twopassZeroStats(statsBufContext->totalStats);
    statsBufContext->lastFrameAccumulated = -1;

    return EB_ErrorNone;
}

// The svt_aom_encode_context_ctor field-init span (encode_context.c:101-166),
// carved from the allocation shell (named carve).
EbErrorType encodeContextFieldInit(EncCtxLite* encCtx) {
    encCtx->pictureDecisionReorderQueueSize = 0;
    // input pic list allocated in svt_av1_enc_init based on number of ppcs
    encCtx->picMgrInputPicListSize = 0;

    encCtx->initialPicture = true;

    // Sequence Termination Flags
    encCtx->terminatingPictureNumber = ~0u;
    encCtx->encMode = ENC_M5; // SPEED_CONTROL_INIT_MOD (definitions.h:1880)
    encCtx->recodeTolerance = 25;
    encCtx->rcCfgMinCr = 0;
    encCtx->numLapBuffers = 0; // lap not supported for now

    encCtx->rcParamQueueHeadIndex = 0;
    encCtx->crSbEnd = 0;
    encCtx->crSbIndex = 0;
    encCtx->framesSinceLastCdfUpdate = 0;

    return EB_ErrorNone;
}

// The ctor's coded-frames ring-slot seed (encode_context.c:134-135).
void codedFramesStatEntryInit(CodedFramesStatEntryLite* entry, std::uint64_t pictureIndex) {
    entry->pictureNumber = pictureIndex;
    entry->frameTotalBitActual = -1;
}

// The ctor's interval-param entry init (encode_context.c:144-157).
void rcParamQueueEntryInit(RcParamQueueEntryLite* entry, int avgFrameBandwidth) {
    entry->firstPoc = 0;
    entry->processedFrameNumber = 0;
    entry->size = -1;
    entry->endOfSeqSeen = 0;
    entry->vbrBitsOffTarget = 0;
    entry->vbrBitsOffTargetFast = 0;
    entry->rollingTargetBits = avgFrameBandwidth;
    entry->rollingActualBits = avgFrameBandwidth;
    entry->rateErrorEstimate = 0;
    entry->totalActualBits = 0;
    entry->totalTargetBits = 0;
    entry->extendMinq = 0;
    entry->extendMaxq = 0;
    entry->extendMinqFast = 0;
}

// b64_geom_init (pcs.c:1488-1510): verbatim walk. MIN(width - org_x,
// b64_size) at :1504-:1505; is_complete at :1506.
EbErrorType b64GeomInit(Scs* scs, std::uint16_t width, std::uint16_t height, B64Geom** b64Geoms) {
    const std::uint8_t b64Size = scs->b64Size;
    const std::uint16_t pictureB64Width = static_cast<std::uint16_t>(divideAndCeil(width, b64Size));
    const std::uint16_t pictureB64Height = static_cast<std::uint16_t>(divideAndCeil(height, b64Size));

    std::free(*b64Geoms);
    *b64Geoms = static_cast<B64Geom*>(
        std::malloc(static_cast<std::size_t>(pictureB64Width) * pictureB64Height * sizeof(B64Geom)));

    for (int b64Idx = 0; b64Idx < pictureB64Width * pictureB64Height; ++b64Idx) {
        B64Geom* b64Geom = &(*b64Geoms)[b64Idx];
        const std::uint16_t horizontalIndex = static_cast<std::uint16_t>(b64Idx % pictureB64Width);
        const std::uint16_t verticalIndex = static_cast<std::uint16_t>(b64Idx / pictureB64Width);
        b64Geom->orgX = static_cast<std::uint16_t>(horizontalIndex * b64Size);
        b64Geom->orgY = static_cast<std::uint16_t>(verticalIndex * b64Size);
        b64Geom->width =
            static_cast<std::uint8_t>(width - b64Geom->orgX < b64Size ? width - b64Geom->orgX : b64Size);
        b64Geom->height =
            static_cast<std::uint8_t>(height - b64Geom->orgY < b64Size ? height - b64Geom->orgY : b64Size);
        b64Geom->isCompleteB64 =
            (b64Geom->width == b64Size && b64Geom->height == b64Size) ? 1 : 0;
    }

    return EB_ErrorNone;
}

// alloc_sb_geoms (pcs.c:1512-1518) / free_sb_geoms (:1520-1524) /
// copy_sb_geoms (:1526-1530, the per-element loop verbatim) /
// sb_geom_init (:1532-1552).
EbErrorType allocSbGeoms(SbGeom** geom, int width, int height) {
    SbGeom* tmp;
    tmp = static_cast<SbGeom*>(std::malloc(sizeof(SbGeom) * static_cast<std::size_t>(width) * height));
    *geom = tmp;

    return EB_ErrorNone;
}

void freeSbGeoms(SbGeom* geom) {
    if (geom) {
        std::free(geom);
    }
}

void copySbGeoms(SbGeom* dstGeom, const SbGeom* srcGeom, std::uint16_t width, std::uint16_t height) {
    for (int i = 0; i < width * height; i++) {
        dstGeom[i] = srcGeom[i];
    }
}

EbErrorType sbGeomInit(Scs* scs, std::uint16_t width, std::uint16_t height, SbGeom** sbGeoms) {
    const std::uint16_t pictureSbWidth = static_cast<std::uint16_t>(divideAndCeil(width, scs->sbSize));
    const std::uint16_t pictureSbHeight = static_cast<std::uint16_t>(divideAndCeil(height, scs->sbSize));
    freeSbGeoms(*sbGeoms);
    const EbErrorType ret = allocSbGeoms(sbGeoms, pictureSbWidth, pictureSbHeight);
    if (ret != EB_ErrorNone) {
        return ret;
    }

    for (int sbIndex = 0; sbIndex < pictureSbWidth * pictureSbHeight; ++sbIndex) {
        SbGeom* sbGeom = &(*sbGeoms)[sbIndex];
        const std::uint16_t horIndex = static_cast<std::uint16_t>(sbIndex % pictureSbWidth);
        const std::uint16_t verIndex = static_cast<std::uint16_t>(sbIndex / pictureSbWidth);
        sbGeom->orgX = static_cast<std::uint16_t>(horIndex * scs->sbSize);
        sbGeom->orgY = static_cast<std::uint16_t>(verIndex * scs->sbSize);
        sbGeom->width = static_cast<std::uint8_t>(width - sbGeom->orgX < scs->sbSize ? width - sbGeom->orgX : scs->sbSize);
        sbGeom->height =
            static_cast<std::uint8_t>(height - sbGeom->orgY < scs->sbSize ? height - sbGeom->orgY : scs->sbSize);
    }

    return EB_ErrorNone;
}

// ---------------------------------------------------------------------------
// sequence_control_set.c spans.
// ---------------------------------------------------------------------------

// svt_aom_derive_input_resolution (sequence_control_set.c:120-139): the
// strict-< band ladder over the INPUT_SIZE_*_TH thresholds.
EbErrorType deriveInputResolution(ResolutionRange* inputResolution, std::uint32_t inputSize) {
    EbErrorType returnError = EB_ErrorNone;
    if (inputSize < inputSize240pTh) {
        *inputResolution = INPUT_SIZE_240p_RANGE;
    } else if (inputSize < inputSize360pTh) {
        *inputResolution = INPUT_SIZE_360p_RANGE;
    } else if (inputSize < inputSize480pTh) {
        *inputResolution = INPUT_SIZE_480p_RANGE;
    } else if (inputSize < inputSize720pTh) {
        *inputResolution = INPUT_SIZE_720p_RANGE;
    } else if (inputSize < inputSize1080pTh) {
        *inputResolution = INPUT_SIZE_1080p_RANGE;
    } else if (inputSize < inputSize4kTh) {
        *inputResolution = INPUT_SIZE_4K_RANGE;
    } else {
        *inputResolution = INPUT_SIZE_8K_RANGE;
    }

    return returnError;
}

// copy_sequence_control_set (sequence_control_set.c:163-:228): the carrier
// carries the deep-copied members; the reference's *dst = *src (:171)
// becomes the whole-carrier assignment.
EbErrorType copySequenceControlSet(Scs* dst, const Scs* src) {
    if (dst->sbGeom != nullptr) {
        freeSbGeoms(dst->sbGeom);
    }
    if (dst->b64Geom != nullptr) {
        std::free(dst->b64Geom);
    }
    // Copy the non-pointer members
    *dst = *src;

    dst->b64Geom = static_cast<B64Geom*>(
        std::malloc(sizeof(B64Geom) * static_cast<std::size_t>(dst->b64TotalCount)));
    std::memcpy(dst->b64Geom, src->b64Geom, sizeof(B64Geom) * dst->b64TotalCount);

    // allocate buffers and copy data preserving dst pointers
    allocSbGeoms(&dst->sbGeom, dst->pictureWidthInSb, dst->pictureHeightInSb);
    copySbGeoms(dst->sbGeom, src->sbGeom, dst->pictureWidthInSb, dst->pictureHeightInSb);

    if (src->frameScaleEvts.startFrameNums) {
        dst->frameScaleEvts.startFrameNums =
            static_cast<std::int64_t*>(std::malloc(sizeof(std::int64_t) * src->frameScaleEvts.evtNum));
        std::memcpy(dst->frameScaleEvts.startFrameNums,
                    src->frameScaleEvts.startFrameNums,
                    sizeof(std::int64_t) * src->frameScaleEvts.evtNum);
    }
    if (src->frameScaleEvts.resizeKfDenoms) {
        dst->frameScaleEvts.resizeKfDenoms =
            static_cast<std::uint32_t*>(std::malloc(sizeof(std::uint32_t) * src->frameScaleEvts.evtNum));
        std::memcpy(dst->frameScaleEvts.resizeKfDenoms,
                    src->frameScaleEvts.resizeKfDenoms,
                    sizeof(std::uint32_t) * src->frameScaleEvts.evtNum);
    }
    if (src->frameScaleEvts.resizeDenoms) {
        dst->frameScaleEvts.resizeDenoms =
            static_cast<std::uint32_t*>(std::malloc(sizeof(std::uint32_t) * src->frameScaleEvts.evtNum));
        std::memcpy(dst->frameScaleEvts.resizeDenoms,
                    src->frameScaleEvts.resizeDenoms,
                    sizeof(std::uint32_t) * src->frameScaleEvts.evtNum);
    }
    if (src->sframePosi.sframePosis) {
        dst->sframePosi.sframePosis =
            static_cast<std::uint64_t*>(std::malloc(sizeof(std::uint64_t) * src->sframePosi.sframeNum));
        std::memcpy(dst->sframePosi.sframePosis,
                    src->sframePosi.sframePosis,
                    sizeof(std::uint64_t) * src->sframePosi.sframeNum);
    }
    if (src->sframePosi.sframeQps) {
        dst->sframePosi.sframeQps = static_cast<std::uint8_t*>(std::malloc(sizeof(src->sframePosi.sframeQps[0]) *
                                                                          src->sframePosi.sframeQpNum));
        std::memcpy(dst->sframePosi.sframeQps,
                    src->sframePosi.sframeQps,
                    sizeof(src->sframePosi.sframeQps[0]) * src->sframePosi.sframeQpNum);
    }
    if (src->sframePosi.sframeQpOffsets) {
        dst->sframePosi.sframeQpOffsets = static_cast<std::int8_t*>(
            std::malloc(sizeof(src->sframePosi.sframeQpOffsets[0]) * src->sframePosi.sframeQpNum));
        std::memcpy(dst->sframePosi.sframeQpOffsets,
                    src->sframePosi.sframeQpOffsets,
                    sizeof(src->sframePosi.sframeQpOffsets[0]) * src->sframePosi.sframeQpNum);
    }

    // Continue this process for all other pointers within the struct...
    // (the reference's own comment :225 - the remaining SCS pointer members
    // are the named-parked full-field surface)

    return EB_ErrorNone;
}

// svt_sequence_control_set_ctor (sequence_control_set.c:69-107) minus the
// dctor hook (the lifecycle shell is parked, named).
EbErrorType scsCtorDefaults(Scs* scs) {
    // Allocation will happen in resource-coordination
    scs->b64Geom = nullptr;

    scs->filmGrainRandomSeed = 7391;

    // Initialize certain sequence header variables here for write_sequence_header(),
    // which may be called before the first picture hits resource coordination thread
    // (e.g. when ffmpeg is used it may be called first to construct mkv/mp4 container headers).
    // Whenever possible, it is recommended to initialize all sequence header info here
    // instead of in resource coordination.
    scs->seqHeader.frameWidthBits = 16;
    scs->seqHeader.frameHeightBits = 16;
    scs->seqHeader.frameIdNumbersPresentFlag = 0;
    scs->seqHeader.frameIdLength = 15; // FRAME_ID_LENGTH
    scs->seqHeader.deltaFrameIdLength = 14; // DELTA_FRAME_ID_LENGTH

    // 0 - disable dual interpolation filter
    // 1 - enable vertical and horiz filter selection
    scs->seqHeader.enableDualFilter = 0;

    // 0 - force off
    // 1 - force on
    // 2 - adaptive
    scs->seqHeader.seqForceScreenContentTools = 2;

    // 0 - Not to force. MV can be in 1/4 or 1/8
    // 1 - force to integer
    // 2 - adaptive
    scs->seqHeader.seqForceIntegerMv = 2;

    scs->seqHeader.enableRefFrameMvs = 1;
    scs->seqHeader.enableOrderHint = 1;
    scs->seqHeader.orderHintBits = 7;

    return EB_ErrorNone;
}

// ---------------------------------------------------------------------------
// pic_buffer_desc.c spans: the layout math.
// ---------------------------------------------------------------------------

// svt_pic_buf_desc_calc (pic_buffer_desc.c:224-278): verbatim arithmetic.
std::uint32_t picBufDescCalc(PicBufferDesc* picBuf, const PicBufferDescInitData* d, std::uint32_t bufferSize[3],
                             std::uint32_t bufferBitIncSize[3], std::uint32_t* bytesPerPixelOut) {
    std::uint32_t bytesPerPixel =
        (d->bitDepth == EB_EIGHT_BIT) ? 1 : (d->bitDepth <= EB_SIXTEEN_BIT) ? 2 : 4;
    if (d->bitDepth > EB_EIGHT_BIT && d->bitDepth <= EB_SIXTEEN_BIT && d->splitMode) {
        bytesPerPixel = 1;
    }
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->bitDepth = d->bitDepth;
    picBuf->colorFormat = d->colorFormat;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + 2 * d->border /*left + right border*/);
    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;
    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);
    picBuf->packedFlag = bytesPerPixel > 1 ? true : false;
    if (d->splitMode) {
        picBuf->yStrideBitInc = picBuf->yStride;
        picBuf->uStrideBitInc = picBuf->uStride;
        picBuf->vStrideBitInc = picBuf->vStride;
    }
    picBuf->bufferEnableMask = d->bufferEnableMask;

    std::uint32_t allocSz = 0;
    bufferSize[0] = bufferSize[1] = bufferSize[2] = 0;
    bufferBitIncSize[0] = bufferBitIncSize[1] = bufferBitIncSize[2] = 0;
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        allocSz += bufferSize[0] = picBuf->lumaSize * bytesPerPixel;
        if (d->splitMode) {
            allocSz += bufferBitIncSize[0] = picBuf->lumaSize * bytesPerPixel;
        }
    }
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        allocSz += bufferSize[1] = picBuf->chromaSize * bytesPerPixel;
        if (d->splitMode) {
            allocSz += bufferBitIncSize[1] = picBuf->chromaSize * bytesPerPixel;
        }
    }
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        allocSz += bufferSize[2] = picBuf->chromaSize * bytesPerPixel;
        if (d->splitMode) {
            allocSz += bufferBitIncSize[2] = picBuf->chromaSize * bytesPerPixel;
        }
    }
    *bytesPerPixelOut = bytesPerPixel;
    return allocSz;
}

// svt_pic_buf_desc_assign (pic_buffer_desc.c:280-:323): verbatim walk.
void picBufDescAssign(PicBufferDesc* picBuf, const PicBufferDescInitData* d, std::uint8_t* base,
                      const std::uint32_t bufferSize[3], const std::uint32_t bufferBitIncSize[3],
                      std::uint32_t bytesPerPixel) {
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    picBuf->bufferAlloc = base;
    std::uint32_t assignedSpace = 0;
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        picBuf->yBuffer =
            base + (picBuf->border + (picBuf->yStride * picBuf->border)) * bytesPerPixel;
        assignedSpace += bufferSize[0];
        picBuf->yBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->yBufferBitInc =
                base + assignedSpace +
                (picBuf->border + (picBuf->yStrideBitInc * picBuf->border)) * bytesPerPixel;
            assignedSpace += bufferBitIncSize[0];
        }
    }
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        picBuf->uBuffer =
            base + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->uStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[1];
        picBuf->uBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->uBufferBitInc =
                base + assignedSpace +
                ((picBuf->border >> ssX) +
                 (picBuf->uStrideBitInc * (picBuf->border >> ssY))) * bytesPerPixel;
            assignedSpace += bufferBitIncSize[1];
        }
    }
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        picBuf->vBuffer =
            base + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->vStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[2];
        picBuf->vBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->vBufferBitInc =
                base + assignedSpace +
                ((picBuf->border >> ssX) +
                 (picBuf->vStrideBitInc * (picBuf->border >> ssY))) * bytesPerPixel;
            assignedSpace += bufferBitIncSize[2];
        }
    }
}

// ---------------------------------------------------------------------------
// pic_buffer_desc.c spans: the ctor/update family and the aom link.
// ---------------------------------------------------------------------------

// svt_picture_buffer_desc_ctor_noy8b (pic_buffer_desc.c:35-:145): verbatim
// arithmetic. The svt_aom_assert_err stride-8 check (:55) is kept as a
// plain assert - dead under NDEBUG exactly as the reference's Release.
EbErrorType pictureBufferDescCtorNoy8b(PicBufferDesc* picBuf, const PicBufferDescInitData* d) {
    //for 10bit we force split mode + 2b-compressed
    std::uint32_t bytesPerPixel = 1;
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    // Set the Picture Buffer Static variables
    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->bitDepth = d->bitDepth;
    picBuf->colorFormat = d->colorFormat;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + (2 * d->border) /*left + right border*/);

    assert(picBuf->yStride % 8 == 0);

    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;

    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);
    picBuf->packedFlag = false;

    if (d->splitMode) {
        picBuf->yStrideBitInc = picBuf->yStride;
        picBuf->uStrideBitInc = picBuf->uStride;
        picBuf->vStrideBitInc = picBuf->vStride;
    }
    picBuf->bufferEnableMask = d->bufferEnableMask;

    picBuf->yBuffer = nullptr;
    // Get frame size to alloc
    std::uint32_t allocSz = 0;
    std::uint32_t bufferSize[3] = {0};
    std::uint32_t bufferBitIncSize[3] = {0};
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        if (d->splitMode) {
            allocSz += bufferBitIncSize[0] = picBuf->lumaSize * bytesPerPixel / 4;
        }
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        allocSz += bufferSize[1] = picBuf->chromaSize * bytesPerPixel;
        if (d->splitMode) {
            allocSz += bufferBitIncSize[1] = picBuf->chromaSize * bytesPerPixel / 4;
        }
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        allocSz += bufferSize[2] = picBuf->chromaSize * bytesPerPixel;
        if (d->splitMode) {
            allocSz += bufferBitIncSize[2] = picBuf->chromaSize * bytesPerPixel / 4;
        }
    }

    // Allocate the Picture Buffers (luma & chroma)
    if (allocSz) {
        picBuf->bufferAlloc = static_cast<std::uint8_t*>(std::malloc(allocSz));
    } else {
        picBuf->bufferAlloc = nullptr;
    }
    picBuf->bufferAllocSz = allocSz;
    std::uint32_t assignedSpace = 0;
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        picBuf->yBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->yBufferBitInc = picBuf->bufferAlloc + assignedSpace +
                ((picBuf->border + (picBuf->yStrideBitInc * picBuf->border)) / 4) * bytesPerPixel;
            assignedSpace += bufferBitIncSize[0];
        }
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        picBuf->uBuffer = picBuf->bufferAlloc + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->uStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[1];
        picBuf->uBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->uBufferBitInc = picBuf->bufferAlloc + assignedSpace +
                (((picBuf->border >> ssX) + (picBuf->uStrideBitInc * (picBuf->border >> ssY))) / 4) *
                    bytesPerPixel;
            assignedSpace += bufferBitIncSize[1];
        }
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        picBuf->vBuffer = picBuf->bufferAlloc + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->vStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[2];
        picBuf->vBufferBitInc = nullptr;
        if (d->splitMode) {
            picBuf->vBufferBitInc = picBuf->bufferAlloc + assignedSpace +
                (((picBuf->border >> ssX) + (picBuf->vStrideBitInc * (picBuf->border >> ssY))) / 4) *
                    bytesPerPixel;
            assignedSpace += bufferBitIncSize[2];
        }
    }

    return EB_ErrorNone;
}

// svt_picture_buffer_desc_noy8b_update (pic_buffer_desc.c:152-:186).
EbErrorType pictureBufferDescNoy8bUpdate(PicBufferDesc* picBuf, const PicBufferDescInitData* d) {
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->bitDepth = d->bitDepth;
    picBuf->colorFormat = d->colorFormat;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + (2 * d->border) /*left + right border*/);

    assert(picBuf->yStride % 8 == 0);

    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;

    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);
    picBuf->packedFlag = false;

    if (d->splitMode == true) {
        picBuf->yStrideBitInc = picBuf->yStride;
        picBuf->uStrideBitInc = picBuf->uStride;
        picBuf->vStrideBitInc = picBuf->vStride;
    }
    picBuf->bufferEnableMask = d->bufferEnableMask;

    return EB_ErrorNone;
}

// svt_picture_buffer_desc_update (pic_buffer_desc.c:192-:219): note what is
// NOT written - bit_depth, color_format, packed_flag, buffer_enable_mask.
EbErrorType pictureBufferDescUpdate(PicBufferDesc* picBuf, const PicBufferDescInitData* d) {
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + (2 * d->border) /*left + right border*/);
    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;

    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);

    if (d->splitMode) {
        picBuf->yStrideBitInc = picBuf->yStride;
        picBuf->uStrideBitInc = picBuf->uStride;
        picBuf->vStrideBitInc = picBuf->vStride;
    }

    return EB_ErrorNone;
}

// svt_recon_picture_buffer_desc_update (pic_buffer_desc.c:417-:442).
EbErrorType reconPictureBufferDescUpdate(PicBufferDesc* picBuf, const PicBufferDescInitData* d) {
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->bitDepth = d->bitDepth;
    picBuf->colorFormat = d->colorFormat;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + (2 * d->border) /*left + right borders*/);
    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;

    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);
    picBuf->packedFlag = (d->bitDepth > EB_EIGHT_BIT) ? true : false;

    picBuf->bufferEnableMask = d->bufferEnableMask;

    return EB_ErrorNone;
}

// svt_recon_picture_buffer_desc_ctor (pic_buffer_desc.c:450-:516).
EbErrorType reconPictureBufferDescCtor(PicBufferDesc* picBuf, const PicBufferDescInitData* d) {
    const std::uint16_t ssX = (d->colorFormat == EB_YUV444) ? 0 : 1;
    const std::uint16_t ssY = ((d->colorFormat == EB_YUV444 || d->colorFormat == EB_YUV422) ? 0 : 1);

    std::uint32_t bytesPerPixel = (d->bitDepth == EB_EIGHT_BIT) ? 1 : 2;

    // Set the Picture Buffer Static variables
    picBuf->width = d->maxWidth;
    picBuf->height = d->maxHeight;
    picBuf->maxWidth = d->maxWidth;
    picBuf->maxHeight = d->maxHeight;
    picBuf->bitDepth = d->bitDepth;
    picBuf->colorFormat = d->colorFormat;
    picBuf->yStride = static_cast<std::uint16_t>(d->maxWidth + (2 * d->border) /*left + right border*/);
    picBuf->uStride = picBuf->vStride = static_cast<std::uint16_t>((picBuf->yStride + ssX) >> ssX);
    picBuf->border = d->border;

    picBuf->lumaSize = static_cast<std::uint32_t>(picBuf->yStride) * (d->maxHeight + (2 * d->border));
    picBuf->chromaSize =
        static_cast<std::uint32_t>(picBuf->uStride) * ((d->maxHeight + ssY + (2 * d->border)) >> ssY);
    picBuf->packedFlag = (d->bitDepth > EB_EIGHT_BIT) ? true : false;

    picBuf->bufferEnableMask = d->bufferEnableMask;

    // Get frame size to alloc
    std::uint32_t allocSz = 0;
    std::uint32_t bufferSize[3] = {0};
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        allocSz += bufferSize[0] = picBuf->lumaSize * bytesPerPixel;
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        allocSz += bufferSize[1] = picBuf->chromaSize * bytesPerPixel;
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        allocSz += bufferSize[2] = picBuf->chromaSize * bytesPerPixel;
    }

    // Allocate the Picture Buffers (luma & chroma) - the zero-fill is part
    // of the reference contract (EB_CALLOC_ALIGNED_ARRAY, :493).
    picBuf->bufferAlloc = static_cast<std::uint8_t*>(std::calloc(allocSz, 1));
    picBuf->bufferAllocSz = allocSz;
    std::uint32_t assignedSpace = 0;
    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Y_FLAG) {
        picBuf->yBuffer = picBuf->bufferAlloc +
            (picBuf->border + (picBuf->yStride * picBuf->border)) * bytesPerPixel;
        assignedSpace += bufferSize[0];
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cb_FLAG) {
        picBuf->uBuffer = picBuf->bufferAlloc + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->uStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[1];
    }

    if (d->bufferEnableMask & PICTURE_BUFFER_DESC_Cr_FLAG) {
        picBuf->vBuffer = picBuf->bufferAlloc + assignedSpace +
            ((picBuf->border >> ssX) + (picBuf->vStride * (picBuf->border >> ssY))) * bytesPerPixel;
        assignedSpace += bufferSize[2];
    }

    return EB_ErrorNone;
}

// svt_aom_link_eb_to_aom_buffer_desc_8bit (pic_buffer_desc.c:518-:547).
void linkEbToAomBufferDesc8bit(PicBufferDesc* picBuffDsc, Yv12BufferConfig* aomBuffDsc) {
    // Forces an 8 bit version
    // Note: Not all fields are connected. Add more connections as needed.
    aomBuffDsc->yBuffer = picBuffDsc->yBuffer;
    aomBuffDsc->uBuffer = picBuffDsc->uBuffer;
    aomBuffDsc->vBuffer = picBuffDsc->vBuffer;

    aomBuffDsc->yWidth = picBuffDsc->width;
    aomBuffDsc->uvWidth = picBuffDsc->width / 2;

    aomBuffDsc->yHeight = picBuffDsc->height;
    aomBuffDsc->uvHeight = picBuffDsc->height / 2;

    aomBuffDsc->yStride = picBuffDsc->yStride;
    aomBuffDsc->uvStride = picBuffDsc->uStride;

    aomBuffDsc->border = picBuffDsc->border;

    aomBuffDsc->subsamplingX = 1;
    aomBuffDsc->subsamplingY = 1;

    aomBuffDsc->yCropWidth = aomBuffDsc->yWidth;
    aomBuffDsc->uvCropWidth = aomBuffDsc->uvWidth;
    aomBuffDsc->yCropHeight = aomBuffDsc->yHeight;
    aomBuffDsc->uvCropHeight = aomBuffDsc->uvHeight;

    aomBuffDsc->flags = 0;
}

// CONVERT_TO_BYTEPTR (definitions.h): (uint8_t*)(((uintptr_t)(x)) >> 1).
static std::uint8_t* convertToByteptr(const std::uint8_t* x) {
    return reinterpret_cast<std::uint8_t*>(reinterpret_cast<std::uintptr_t>(x) >> 1);
}

// svt_aom_link_eb_to_aom_buffer_desc (pic_buffer_desc.c:549-:631). The
// is_16bit parameter is consumed only by the reference's (void) cast :551 -
// the branch decision reads bit_depth directly; the parameter stays 1:1.
void linkEbToAomBufferDesc(PicBufferDesc* picBuffDsc, Yv12BufferConfig* aomBuffDsc, std::uint16_t padRight,
                           std::uint16_t padBottom, bool is16bit) {
    (void)is16bit;

    const std::int32_t ssX = 1, ssY = 1;
    //NOTe:  Not all fileds are connected. add more connections as needed.
    if (picBuffDsc->bitDepth == EB_EIGHT_BIT) {
        aomBuffDsc->yBuffer = picBuffDsc->yBuffer;
        aomBuffDsc->uBuffer = picBuffDsc->uBuffer;
        aomBuffDsc->vBuffer = picBuffDsc->vBuffer;

        aomBuffDsc->yWidth = picBuffDsc->width;
        aomBuffDsc->uvWidth = (picBuffDsc->width + ssX) >> ssX;

        aomBuffDsc->yHeight = picBuffDsc->height;
        aomBuffDsc->uvHeight = (picBuffDsc->height + ssY) >> ssY;

        aomBuffDsc->yStride = picBuffDsc->yStride;
        aomBuffDsc->uvStride = picBuffDsc->uStride;

        aomBuffDsc->border = picBuffDsc->border;

        aomBuffDsc->subsamplingX = ssX;
        aomBuffDsc->subsamplingY = ssY;

        aomBuffDsc->yCropWidth = aomBuffDsc->yWidth - padRight;
        aomBuffDsc->uvCropWidth = (aomBuffDsc->yCropWidth + ssX) >> ssX;
        aomBuffDsc->yCropHeight = aomBuffDsc->yHeight - padBottom;
        aomBuffDsc->uvCropHeight = (aomBuffDsc->yCropHeight + ssY) >> ssY;

        aomBuffDsc->flags = 0;
    } else {
        aomBuffDsc->yBuffer = convertToByteptr(picBuffDsc->yBuffer);
        aomBuffDsc->uBuffer = convertToByteptr(picBuffDsc->uBuffer);
        aomBuffDsc->vBuffer = convertToByteptr(picBuffDsc->vBuffer);

        aomBuffDsc->yWidth = picBuffDsc->width;
        aomBuffDsc->uvWidth = (picBuffDsc->width + ssX) >> ssX;

        aomBuffDsc->yHeight = picBuffDsc->height;
        aomBuffDsc->uvHeight = (picBuffDsc->height + ssY) >> ssY;

        aomBuffDsc->yStride = picBuffDsc->yStride;
        aomBuffDsc->uvStride = picBuffDsc->uStride;

        aomBuffDsc->border = picBuffDsc->border;

        aomBuffDsc->subsamplingX = ssX;
        aomBuffDsc->subsamplingY = ssY;

        aomBuffDsc->yCropWidth = aomBuffDsc->yWidth - padRight;
        aomBuffDsc->uvCropWidth = (aomBuffDsc->yCropWidth + ssX) >> ssX;
        aomBuffDsc->yCropHeight = aomBuffDsc->yHeight - padBottom;
        aomBuffDsc->uvCropHeight = (aomBuffDsc->yCropHeight + ssY) >> ssY;
        aomBuffDsc->flags = YV12_FLAG_HIGHBITDEPTH;
    }
}

// ---------------------------------------------------------------------------
// reference_object.c spans.
// ---------------------------------------------------------------------------

// initialize_samples_neighboring_reference_picture_8bit
// (reference_object.c:21-:44): verbatim walk.
void initializeSamplesNeighboringReferencePicture8bit(std::uint8_t* reconSamplesBufferPtr, std::uint16_t stride,
                                                      std::uint16_t reconWidth, std::uint16_t reconHeight) {
    std::uint8_t* reconSamplesPtr;
    std::uint16_t sampleCount;

    // 1. zero out the top row
    reconSamplesPtr = reconSamplesBufferPtr - stride - 1;
    std::memset(reconSamplesPtr, 0, sizeof(std::uint8_t) * (1 + reconWidth + 1));

    // 2. zero out the bottom row
    reconSamplesPtr = reconSamplesBufferPtr + (reconHeight)*stride - 1;
    std::memset(reconSamplesPtr, 0, sizeof(std::uint8_t) * (1 + reconWidth + 1));

    // 3. zero out the left column
    reconSamplesPtr = reconSamplesBufferPtr - 1;
    for (sampleCount = 0; sampleCount < reconHeight; sampleCount++) {
        reconSamplesPtr[sampleCount * stride] = 0;
    }
    // 4. zero out the right column
    reconSamplesPtr = reconSamplesBufferPtr + reconWidth;
    for (sampleCount = 0; sampleCount < reconHeight; sampleCount++) {
        reconSamplesPtr[sampleCount * stride] = 0;
    }
}

// initialize_samples_neighboring_reference_picture (reference_object.c
// :46-:55).
void initializeSamplesNeighboringReferencePicture(PicBufferDesc* refPic) {
    initializeSamplesNeighboringReferencePicture8bit(
        refPic->yBuffer, refPic->yStride, refPic->width, refPic->height);

    initializeSamplesNeighboringReferencePicture8bit(
        refPic->uBuffer, refPic->uStride, refPic->width >> 1, refPic->height >> 1);

    initializeSamplesNeighboringReferencePicture8bit(
        refPic->vBuffer, refPic->vStride, refPic->width >> 1, refPic->height >> 1);
}

// svt_reference_param_update (reference_object.c:83-:125).
EbErrorType referenceParamUpdate(RefObject* refObject, const Scs* scs) {
    PicBufferDescInitData pictureBufferDescInitData;

    const bool is16bit = scs->staticConfig.encoderBitDepth > EB_EIGHT_BIT;
    // Initialize the various Picture types
    pictureBufferDescInitData.maxWidth = scs->maxInputLumaWidth;
    pictureBufferDescInitData.maxHeight = scs->maxInputLumaHeight;
    pictureBufferDescInitData.bitDepth = static_cast<EbBitDepth>(scs->encoderBitDepth);
    pictureBufferDescInitData.colorFormat = scs->staticConfig.encoderColorFormat;
    pictureBufferDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_FULL_MASK;
    pictureBufferDescInitData.restUnitsPerTile = scs->restUnitsPerTile;
    pictureBufferDescInitData.sbTotalCount = scs->b64TotalCount;
    std::uint16_t padding = static_cast<std::uint16_t>(scs->superBlockSize + 32);
    if (scs->staticConfig.superresMode > superresNone || scs->staticConfig.resizeMode > resizeNone) {
        padding = static_cast<std::uint16_t>(padding + scs->superBlockSize);
    }

    pictureBufferDescInitData.border = padding;
    pictureBufferDescInitData.mfmv = scs->mfmvEnabled;
    pictureBufferDescInitData.is16bitPipeline = scs->is16bitPipeline;

    pictureBufferDescInitData.splitMode = false;
    if (is16bit) {
        pictureBufferDescInitData.bitDepth = EB_TEN_BIT;
    }

    PicBufferDescInitData pictureBufferDescInitData16bit = pictureBufferDescInitData;
    //TODO:12bit
    if (pictureBufferDescInitData.bitDepth == EB_TEN_BIT) {
        pictureBufferDescInitData16bit.splitMode = true;
        pictureBufferDescUpdate(refObject->referencePicture, &pictureBufferDescInitData16bit);
    } else {
        // Hsan: set split_mode to 0 to as 8BIT input
        pictureBufferDescInitData.splitMode = false;
        pictureBufferDescUpdate(refObject->referencePicture, &pictureBufferDescInitData);

        initializeSamplesNeighboringReferencePicture(refObject->referencePicture);
    }

    refObject->miRows = refObject->referencePicture->height >> miSizeLog2;
    refObject->miCols = refObject->referencePicture->width >> miSizeLog2;
    return EB_ErrorNone;
}

// svt_reference_object_reset (reference_object.c:204-:209).
EbErrorType referenceObjectReset(RefObject* refObject, const Scs* scs) {
    refObject->miRows = scs->maxInputLumaHeight >> miSizeLog2;
    refObject->miCols = scs->maxInputLumaWidth >> miSizeLog2;

    return EB_ErrorNone;
}

// svt_pa_reference_param_update (reference_object.c:239-:288).
EbErrorType paReferenceParamUpdate(PaRefObject* paRefObj, const Scs* scs) {
    PicBufferDescInitData refPicBufDescInitData;
    PicBufferDescInitData quartPicBufDescInitData;
    PicBufferDescInitData sixteenthPicBufDescInitData;
    // PA Reference Picture Buffers
    // Currently, only Luma samples are needed in the PA
    refPicBufDescInitData.maxWidth = scs->maxInputLumaWidth;
    refPicBufDescInitData.maxHeight = scs->maxInputLumaHeight;
    refPicBufDescInitData.bitDepth = EB_EIGHT_BIT;
    refPicBufDescInitData.colorFormat = EB_YUV420; //use 420 for picture analysis
    //No full-resolution pixel data is allocated for PA REF,
    // it points directly to the Luma input samples of the app data
    refPicBufDescInitData.bufferEnableMask = 0;

    refPicBufDescInitData.border = scs->border;
    refPicBufDescInitData.splitMode = false;
    refPicBufDescInitData.restUnitsPerTile = scs->restUnitsPerTile;
    refPicBufDescInitData.mfmv = 0;
    refPicBufDescInitData.is16bitPipeline = false;

    quartPicBufDescInitData.maxWidth = static_cast<std::uint16_t>(scs->maxInputLumaWidth >> 1);
    quartPicBufDescInitData.maxHeight = static_cast<std::uint16_t>(scs->maxInputLumaHeight >> 1);
    quartPicBufDescInitData.bitDepth = EB_EIGHT_BIT;
    quartPicBufDescInitData.colorFormat = EB_YUV420;
    quartPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_LUMA_MASK;
    quartPicBufDescInitData.border = static_cast<std::uint16_t>(scs->b64Size >> 1);
    quartPicBufDescInitData.splitMode = false;
    quartPicBufDescInitData.restUnitsPerTile = scs->restUnitsPerTile;
    quartPicBufDescInitData.mfmv = 0;
    quartPicBufDescInitData.is16bitPipeline = false;

    sixteenthPicBufDescInitData.maxWidth = static_cast<std::uint16_t>(scs->maxInputLumaWidth >> 2);
    sixteenthPicBufDescInitData.maxHeight = static_cast<std::uint16_t>(scs->maxInputLumaHeight >> 2);
    sixteenthPicBufDescInitData.bitDepth = EB_EIGHT_BIT;
    sixteenthPicBufDescInitData.colorFormat = EB_YUV420;
    sixteenthPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_LUMA_MASK;
    sixteenthPicBufDescInitData.border = static_cast<std::uint16_t>(scs->b64Size >> 2);
    sixteenthPicBufDescInitData.splitMode = false;
    sixteenthPicBufDescInitData.restUnitsPerTile = scs->restUnitsPerTile;
    sixteenthPicBufDescInitData.mfmv = 0;
    sixteenthPicBufDescInitData.is16bitPipeline = false;

    // Reference picture constructor
    pictureBufferDescUpdate(paRefObj->inputPaddedPic, &refPicBufDescInitData);
    // Downsampled reference picture constructor
    pictureBufferDescUpdate(paRefObj->quarterDownsampledPicturePtr, &quartPicBufDescInitData);
    pictureBufferDescUpdate(paRefObj->sixteenthDownsampledPicturePtr,
                            &sixteenthPicBufDescInitData);
    return EB_ErrorNone;
}

// svt_tpl_reference_param_update (reference_object.c:348-:372).
EbErrorType tplReferenceParamUpdate(TplRefObject* tplRefObj, const Scs* scs) {
    PicBufferDescInitData refPicBufDescInitData;
    // PA Reference Picture Buffers
    // Currently, only Luma samples are needed in the PA
    refPicBufDescInitData.maxWidth = scs->maxInputLumaWidth;
    refPicBufDescInitData.maxHeight = scs->maxInputLumaHeight;
    refPicBufDescInitData.bitDepth = EB_EIGHT_BIT;
    refPicBufDescInitData.colorFormat = EB_YUV420; //use 420 for picture analysis

    // Allocate one ref pic to be used in TPL
    refPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_Y_FLAG;

    refPicBufDescInitData.border = tplPad;
    refPicBufDescInitData.splitMode = false;
    refPicBufDescInitData.mfmv = 0;
    refPicBufDescInitData.is16bitPipeline = false;

    refPicBufDescInitData.restUnitsPerTile = 0;
    refPicBufDescInitData.sbTotalCount = scs->sbTotalCount;

    // Reference picture constructor
    pictureBufferDescUpdate(tplRefObj->refPicturePtr, &refPicBufDescInitData);

    return EB_ErrorNone;
}

} // namespace l18_picmgmt
