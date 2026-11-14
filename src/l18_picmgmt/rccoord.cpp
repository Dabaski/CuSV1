// l18_picmgmt - resource_coordination_process.c port. See rccoord.h.
#include "rccoord.h"

#include <cstring>

namespace l18_picmgmt {

// quantizer_to_qindex (md_process.c:20-:23), mechanically transcribed; the
// test oracle diff-verifies against the reference file.
const std::uint8_t kQuantizerToQindex[64] = {
    0,   4,   8,   12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  60,  64,  68,  72,  76,  80,  84,
    88,  92,  96,  100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 148, 152, 156, 160, 164, 168, 172,
    176, 180, 184, 188, 192, 196, 200, 204, 208, 212, 216, 220, 224, 228, 232, 236, 240, 244, 249, 255};

// DEFAULT_DELTA_Q_RES (definitions.h:1336).
static constexpr std::uint8_t kDefaultDeltaQRes = 1;

// assign_film_grain_random_seed (resource_coordination_process.c:310-:317).
void assignFilmGrainRandomSeed(RcCoordCarrier* pcs) {
    assignFilmGrainRandomSeedPtr(&pcs->scsFilmGrainRandomSeed, &pcs->frameHdrRandomSeed);
}

// The two-pointer form (:310-:317 with pcs->scs->film_grain_random_seed
// threaded as a parameter - the carrier-threading deviation).
void assignFilmGrainRandomSeedPtr(std::uint16_t* scsSeed, std::uint16_t* hdrSeed) {
    std::uint16_t* fgnRandomSeedPtr = scsSeed;
    *hdrSeed = *fgnRandomSeedPtr;
    *fgnRandomSeedPtr += 3381; // Changing random seed for film grain
    if (!(*fgnRandomSeedPtr)) { // Random seed should not be zero
        *fgnRandomSeedPtr += 7391;
    }
}

// get_delta_q_res (:319-:342).
std::uint8_t deltaQRes(std::uint8_t qp, bool enableVarianceBoost) {
    std::uint8_t res = kDefaultDeltaQRes;

    if (enableVarianceBoost) {
        // use the (sequence) qp value to determine delta_q_res
        std::uint8_t qindex = kQuantizerToQindex[qp];

        // determine delta_q_res based on qindex
        if (qindex >= 160) {
            res = 8;
        } else if (qindex >= 120) {
            res = 4;
        } else if (qindex >= 80) {
            res = 2;
        } else {
            res = kDefaultDeltaQRes;
        }
    }

    return res;
}

// ---------------------------------------------------------------------------
// RC2: reset_pcs_av1 (resource_coordination_process.c:344-:473).
// ---------------------------------------------------------------------------

EbErrorType resetPcsAv1(PcsAv1Carrier* pcs) {
    ResetFrmHdr* frmHdr = &pcs->frmHdr;
    pcs->filtToUnfiltDiff = (std::uint32_t)~0;
    pcs->gmPpDetected = false;
    pcs->gmPpEnabled = false;
    pcs->isGmOn = -1;
    pcs->gfInterval = 0;

    pcs->referenceReleased = 0;
    frmHdr->skipModeAllowed = 0;
    frmHdr->skipModeFlag = 0;
    frmHdr->frameType = 0; // KEY_FRAME
    frmHdr->showFrame = 1;
    frmHdr->showableFrame = 1; // frame can be used as show existing frame in future

    frmHdr->disableCdfUpdate = 0;
    frmHdr->allowHighPrecisionMv = 0;
    frmHdr->forceIntegerMv = 0; // 0 the default in AOM, 1 only integer
    frmHdr->allowWarpedMotion = 0;

    frmHdr->baseQIdx = 31;
    frmHdr->deltaQAc[0] = 0;
    frmHdr->deltaQDc[0] = pcs->scsConfig.lumaYDcQindexOffset;
    frmHdr->deltaQAc[1] = pcs->scsConfig.chromaUAcQindexOffset;
    frmHdr->deltaQDc[1] = pcs->scsConfig.chromaUDcQindexOffset;
    frmHdr->deltaQAc[2] = pcs->scsConfig.chromaVAcQindexOffset;
    frmHdr->deltaQDc[2] = pcs->scsConfig.chromaVDcQindexOffset;

    // Encoder
    frmHdr->usingQmatrix = pcs->scsConfig.enableQm;
    frmHdr->qm[0] = 5;
    frmHdr->qm[1] = 5;
    frmHdr->qm[2] = 5;
    frmHdr->isMotionModeSwitchable = 0;
    // Flag signaling how frame contexts should be updated at the end of
    // a frame decode
    pcs->refreshFrameContext = 0; // REFRESH_FRAME_CONTEXT_DISABLED

    frmHdr->filterLevel[0] = 0;
    frmHdr->filterLevel[1] = 0;
    frmHdr->filterLevelU = 0;
    frmHdr->filterLevelV = 0;
    frmHdr->sharpnessLevel = 0;

    frmHdr->modeRefDeltaEnabled = 0;
    frmHdr->modeRefDeltaUpdate = 0;
    frmHdr->modeDeltas[0] = 0;
    frmHdr->modeDeltas[1] = 0;

    frmHdr->refDeltas[0] = 1;
    frmHdr->refDeltas[1] = 0;
    frmHdr->refDeltas[2] = 0;
    frmHdr->refDeltas[3] = 0;
    frmHdr->refDeltas[4] = -1;
    frmHdr->refDeltas[5] = 0;
    frmHdr->refDeltas[6] = -1;
    frmHdr->refDeltas[7] = -1;

    frmHdr->allLossless = 0;
    frmHdr->codedLossless = 0;
    frmHdr->reducedTxSet = 0;
    frmHdr->referenceMode = 0; // SINGLE_REFERENCE
    pcs->frameContextIdx = 0;  /* Context to use/update */
    for (int i = 0; i < 8; i++) { // REF_FRAMES
        pcs->fbOfContextType[i] = 0;
    }
    frmHdr->primaryRefFrame = 7; // PRIMARY_REF_NONE
    if (pcs->scsConfig.rateControlMode == 2 /* SVT_AV1_RC_MODE_CBR */ &&
        pcs->scsConfig.intraPeriodLength != -1) {
        pcs->frameOffset = pcs->pictureNumber % (std::uint64_t)(pcs->scsConfig.intraPeriodLength + 1);
    } else {
        pcs->frameOffset = pcs->pictureNumber;
    }
    frmHdr->errorResilientMode = 0;
    pcs->uniformTileSpacingFlag = 1; // cm->tiles_info.uniform_tile_spacing_flag
    pcs->largeScaleTile = 0;

    //cdef_pri_damping & cdef_sec_damping are consolidated to cdef_damping
    frmHdr->cdefDamping = 0;

    pcs->nbCdefStrengths = 1;
    for (int i = 0; i < 16; i++) { // CDEF_MAX_STRENGTHS
        frmHdr->cdefYStrength[i] = 0;
        frmHdr->cdefUvStrength[i] = 0;
    }
    frmHdr->cdefBits = 0;
    frmHdr->deltaQPresent = 1;
    frmHdr->deltaLfPresent = 0;

    frmHdr->deltaQRes = deltaQRes((std::uint8_t)pcs->scsConfig.qp, pcs->scsConfig.enableVarianceBoost);

    frmHdr->deltaLfPresent = 0;
    frmHdr->deltaLfRes = 0;
    frmHdr->deltaLfMulti = 0;

    frmHdr->currentFrameId = 0;
    frmHdr->frameRefsShortSignaling = 0;
    pcs->allowCompInterInter = 0;
    pcs->meDataWrapper = nullptr;
    pcs->downscaledPicWrapper = nullptr;
    pcs->dsPicsPicturePtr = nullptr;
    pcs->dsPicsQuarterPicturePtr = nullptr;
    pcs->dsPicsSixteenthPicturePtr = nullptr;
    pcs->maxNumberOfPusPerSb = 85; // SQUARE_PU_COUNT (me_sb_results.h:25)

    if (pcs->paMeDone) {
        atomicSetU32(pcs->paMeDone, 0);
    }

    // svt_create_cond_var(&pcs->me_ready) - PARKED (the OS cond-var wall).

    pcs->meSegmentsCompletionCount = 0;

    pcs->meSegmentsColumnCount = (std::uint8_t)(pcs->scsConfig.meSegmentColCountArray);
    pcs->meSegmentsRowCount = (std::uint8_t)(pcs->scsConfig.meSegmentRowCountArray);

    pcs->meSegmentsTotalCount = (std::uint16_t)(pcs->meSegmentsColumnCount * pcs->meSegmentsRowCount);
    pcs->tplDispCodedSbCount = 0;

    pcs->tplSrcDataReady = 0;
    pcs->tfMotionDirection = -1;

    // Assign the film-grain random-seed
    assignFilmGrainRandomSeedPtr(&pcs->scsFilmGrainRandomSeed, &pcs->frmHdrRandomSeed);

    return EB_ErrorNone;
}

// ---------------------------------------------------------------------------
// RC3: the overlay/resize spans.
// ---------------------------------------------------------------------------

// copy_frame_buffer_overlay (:479-:560).
void copyFrameBufferOverlay(RcScs* scs, PicBufferDesc* dst, const PicBufferDesc* src, bool is16bitInput) {
    if (!is16bitInput) {
        const int shift = is16bitInput ? 1 : 0;
        std::uint16_t lumaStride = (std::uint16_t)(dst->yStride << shift);
        std::uint16_t chromaStride = (std::uint16_t)(dst->uStride << shift);
        std::uint16_t lumaWidth = (std::uint16_t)(dst->width - scs->maxInputPadRight) << shift;
        std::uint16_t chromaWidth = (lumaWidth >> 1) << shift;
        std::uint16_t lumaHeight = (std::uint16_t)(dst->height - scs->maxInputPadBottom);

        // Y
        for (std::uint16_t inputRowIndex = 0; inputRowIndex < lumaHeight; inputRowIndex++) {
            std::memcpy(dst->yBuffer + lumaStride * inputRowIndex, src->yBuffer + lumaStride * inputRowIndex,
                        lumaWidth);
        }

        // U
        for (std::uint16_t inputRowIndex = 0; inputRowIndex < (lumaHeight >> 1); inputRowIndex++) {
            std::memcpy(dst->uBuffer + chromaStride * inputRowIndex, src->uBuffer + chromaStride * inputRowIndex,
                        chromaWidth);
        }

        // V
        for (std::uint16_t inputRowIndex = 0; inputRowIndex < (lumaHeight >> 1); inputRowIndex++) {
            std::memcpy(dst->vBuffer + chromaStride * inputRowIndex, src->vBuffer + chromaStride * inputRowIndex,
                        chromaWidth);
        }
    } else { // 10bit packed
        // buffer_y and the other buffers may not point to the same memory
        // area, so don't copy with buffer_alloc
        std::memcpy(dst->yBuffer - (dst->border + dst->border * dst->yStride),
                    src->yBuffer - (src->border + src->border * src->yStride), src->lumaSize);

        std::memcpy(dst->uBuffer - ((dst->border >> 1) + (dst->border >> 1) * dst->uStride),
                    src->uBuffer - ((src->border >> 1) + (src->border >> 1) * src->uStride), src->chromaSize);

        std::memcpy(dst->vBuffer - ((dst->border >> 1) + (dst->border >> 1) * dst->vStride),
                    src->vBuffer - ((src->border >> 1) + (src->border >> 1) * src->vStride), src->chromaSize);

        std::memcpy(dst->yBufferBitInc - ((dst->border + dst->border * dst->yStrideBitInc) >> 2),
                    src->yBufferBitInc - ((src->border + src->border * src->yStrideBitInc) >> 2),
                    src->lumaSize >> 2);

        std::memcpy(dst->uBufferBitInc - (((dst->border >> 1) + (dst->border >> 1) * dst->uStrideBitInc) >> 2),
                    src->uBufferBitInc - (((src->border >> 1) + (src->border >> 1) * src->uStrideBitInc) >> 2),
                    src->chromaSize >> 2);

        std::memcpy(dst->vBufferBitInc - (((dst->border >> 1) + (dst->border >> 1) * dst->vStrideBitInc) >> 2),
                    src->vBufferBitInc - (((src->border >> 1) + (src->border >> 1) * src->vStrideBitInc) >> 2),
                    src->chromaSize >> 2);
    }
}

// buffer_update_needed (:656-:669).
bool bufferUpdateNeeded(const PicBufferDesc* inputBuffer, const RcScs* scs) {
    std::uint32_t maxWidth = !(scs->maxInputLumaWidth % 8)
        ? scs->maxInputLumaWidth
        : scs->maxInputLumaWidth + (scs->maxInputLumaWidth % 8);

    std::uint32_t maxHeight = !(scs->maxInputLumaHeight % 8)
        ? scs->maxInputLumaHeight
        : scs->maxInputLumaHeight + (scs->maxInputLumaHeight % 8);
    if (inputBuffer->maxWidth != maxWidth || inputBuffer->maxHeight != maxHeight) {
        return true;
    } else {
        return false;
    }
}

// svt_overlay_buffer_header_update (:674-:708).
void overlayBufferHeaderUpdate(RcScs* scs, PicBufferDesc* inputBuffer, bool noy8b) {
    PicBufferDescInitData inputPicBufDescInitData;
    std::uint8_t is16bit = svtEffectiveBitDepth(scs->encoderBitDepth) > 8 ? 1 : 0;

    inputPicBufDescInitData.maxWidth = !(scs->maxInputLumaWidth % 8)
        ? scs->maxInputLumaWidth
        : scs->maxInputLumaWidth + (scs->maxInputLumaWidth % 8);

    inputPicBufDescInitData.maxHeight = !(scs->maxInputLumaHeight % 8)
        ? scs->maxInputLumaHeight
        : scs->maxInputLumaHeight + (scs->maxInputLumaHeight % 8);

    inputPicBufDescInitData.bitDepth = (EbBitDepth)scs->encoderBitDepth;
    inputPicBufDescInitData.colorFormat = (EbColorFormat)scs->encoderColorFormat;

    inputPicBufDescInitData.border = scs->border;

    inputPicBufDescInitData.splitMode = is16bit ? true : false;

    inputPicBufDescInitData.bufferEnableMask = PICTURE_BUFFER_DESC_FULL_MASK;
    inputPicBufDescInitData.is16bitPipeline = 0;

    // Enhanced Picture Buffer
    if (!noy8b) {
        pictureBufferDescUpdate(inputBuffer, &inputPicBufDescInitData);
    } else {
        pictureBufferDescNoy8bUpdate(inputBuffer, &inputPicBufDescInitData);
    }
}

// retrieve_resize_event (:634-:651).
void retrieveResizeEvent(RcScs* scs, std::uint64_t picNum, bool* rcResetFlag, ResizeEvtCarrier* resizeEvt) {
    if (scs->resizeMode != RESIZE_RANDOM_ACCESS_) {
        return;
    }
    const FrameScaleEvts* events = &scs->frameScaleEvts;
    for (std::uint32_t i = 0; i < events->evtNum; i++) {
        if (!events->startFrameNums || picNum != (std::uint64_t)events->startFrameNums[i]) {
            continue;
        }
        // update scaling event for future pictures
        resizeEvt->scaleMode = RESIZE_FIXED_;
        resizeEvt->scaleDenom = events->resizeDenoms ? events->resizeDenoms[i] : 8;
        resizeEvt->scaleKfDenom = events->resizeKfDenoms ? events->resizeKfDenoms[i] : 8;
        // set reset flag of rate control
        *rcResetFlag = true;
    }
}

// ---------------------------------------------------------------------------
// RC4: the on-the-fly event walks.
// ---------------------------------------------------------------------------

// The shared assert mapping: the reference's svt_aom_assert_err exits the
// process (named deviation: the port returns EbError::Assert).
static EbError privNodeAssert(bool ok) {
    return ok ? EbError::None : EbError::Assert;
}

// update_input_pic_def (:753-:774).
EbError updateInputPicDef(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs, bool isKeyPicture) {
    PrivNode* node = nodes;
    while (node) {
        if (node->nodeType == RES_CHANGE_EVENT_) {
            if (isKeyPicture) {
                EbError a = privNodeAssert(node->size == sizeof(InputPicDef) && node->data != nullptr);
                if (a != EbError::None) {
                    return a; // "invalid private data of type RES_CHANGE_EVENT"
                }
                InputPicDef* inputPicDef = (InputPicDef*)node->data;
                // Check if a resolution change occurred
                scs->maxInputLumaWidth = inputPicDef->inputLumaWidth;
                scs->maxInputLumaHeight = inputPicDef->inputLumaHeight;
                scs->maxInputPadRight = inputPicDef->inputPadRight;
                scs->maxInputPadBottom = inputPicDef->inputPadBottom;
                ctx->seqParamChange = true;
                ctx->videoResChange = true;
                updateNewParam(scs, ctx->runtimeEncMode);
            }
        }
        node = node->next;
    }
    return EbError::None;
}

// update_rate_info (:777-:795).
EbError updateRateInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs) {
    PrivNode* node = nodes;
    while (node) {
        if (node->nodeType == RATE_CHANGE_EVENT_) {
            EbError a = privNodeAssert(node->size == sizeof(RateInfo) && node->data != nullptr);
            if (a != EbError::None) {
                return a; // "invalid private data of type RATE_CHANGE_EVENT"
            }
            RateInfo* info = (RateInfo*)node->data;
            if (info->seqQp != 0) {
                scs->qp = info->seqQp;
            }
            if (info->targetBitRate != 0) {
                scs->targetBitRate = info->targetBitRate;
                ctx->runtimeTargetBitRate = info->targetBitRate;
            }
            ctx->bitrateChanged = true;
        }
        node = node->next;
    }
    return EbError::None;
}

// update_frame_rate_info (:798-:816).
EbError updateFrameRateInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs) {
    PrivNode* node = nodes;
    while (node) {
        if (node->nodeType == FRAME_RATE_CHANGE_EVENT_) {
            EbError a = privNodeAssert(node->size == sizeof(FrameRateInfo) && node->data != nullptr);
            if (a != EbError::None) {
                return a; // "invalid private data of type FRAME_RATE_CHANGE_EVENT"
            }
            FrameRateInfo* info = (FrameRateInfo*)node->data;
            scs->frameRateNumerator = info->frameRateNumerator;
            scs->frameRateDenominator = info->frameRateDenominator;
            scs->frameRate = (double)scs->frameRateNumerator / (double)scs->frameRateDenominator;
            ctx->runtimeFrameRateNumerator = info->frameRateNumerator;
            ctx->runtimeFrameRateDenominator = info->frameRateDenominator;
            ctx->frameRateChanged = true;
        }
        node = node->next;
    }
    return EbError::None;
}

// update_mg_size_info (:819-:830).
EbError updateMgSizeInfo(RcCtxCarrier* ctx, PrivNode* nodes) {
    PrivNode* node = nodes;
    while (node) {
        if (node->nodeType == MG_SIZE_CHANGE_EVENT_) {
            EbError a = privNodeAssert(node->size == sizeof(MgSizeInfo) && node->data != nullptr);
            if (a != EbError::None) {
                return a; // "invalid private data of type MG_SIZE_CHANGE_EVENT"
            }
            MgSizeInfo* info = (MgSizeInfo*)node->data;
            ctx->newHierarchicalLayers = info->hierarchicalLevels;
        }
        node = node->next;
    }
    return EbError::None;
}

// update_preset_info (:840-:855).
EbError updatePresetInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs) {
    (void)scs;
    PrivNode* node = nodes;
    while (node) {
        if (node->nodeType == PRESET_CHANGE_EVENT_) {
            EbError a = privNodeAssert(node->size == sizeof(PresetInfo) && node->data != nullptr);
            if (a != EbError::None) {
                return a; // "invalid private data of type PRESET_CHANGE_EVENT"
            }
            PresetInfo* presetInfo = (PresetInfo*)node->data;
            if (presetInfo->encMode != ctx->runtimeEncMode) {
                ctx->runtimeEncMode = presetInfo->encMode;
                // svt_aom_clamp_mrp_ctrls_to_runtime_preset(scs, ...) -
                // PARKED (the l16 mode-config wall).
            }
        }
        node = node->next;
    }
    return EbError::None;
}

// update_new_param (:713-:750). MIN_BLOCK_SIZE = 8 (definitions.h:2019).
void updateNewParam(RcScs* scs, std::int8_t encMode) {
    std::uint16_t subsamplingX = scs->subsamplingX;
    std::uint16_t subsamplingY = scs->subsamplingY;
    constexpr std::uint32_t kMinBlockSize = 8;
    // Update picture width, and picture height
    if (scs->maxInputLumaWidth % kMinBlockSize) {
        scs->maxInputPadRight = (std::uint16_t)(kMinBlockSize - (scs->maxInputLumaWidth % kMinBlockSize));
        scs->maxInputLumaWidth = (std::uint16_t)(scs->maxInputLumaWidth + scs->maxInputPadRight);
    } else {
        scs->maxInputPadRight = 0;
    }

    if (scs->maxInputLumaHeight % kMinBlockSize) {
        scs->maxInputPadBottom = (std::uint16_t)(kMinBlockSize - (scs->maxInputLumaHeight % kMinBlockSize));
        scs->maxInputLumaHeight = (std::uint16_t)(scs->maxInputLumaHeight + scs->maxInputPadBottom);
    } else {
        scs->maxInputPadBottom = 0;
    }
    scs->chromaWidth = scs->maxInputLumaWidth >> subsamplingX;
    scs->chromaHeight = scs->maxInputLumaHeight >> subsamplingY;
    scs->sourceWidth = scs->maxInputLumaWidth;
    scs->sourceHeight = scs->maxInputLumaHeight;
    scs->seqHeaderMaxFrameWidth = scs->forcedMaxFrameWidth > 0
        ? scs->forcedMaxFrameWidth
        : (scs->sframeDist > 0 || scs->sframePosis) ? 16384 : scs->maxInputLumaWidth;
    scs->seqHeaderMaxFrameHeight = scs->forcedMaxFrameHeight > 0
        ? scs->forcedMaxFrameHeight
        : (scs->sframeDist > 0 || scs->sframePosis) ? 8704 : scs->maxInputLumaHeight;

    deriveInputResolution(&scs->inputResolution, scs->maxInputLumaWidth * scs->maxInputLumaHeight);

    // svt_aom_set_mfmv_config(scs, enc_mode) - PARKED (the mode-config
    // wall); enc_mode stays in the signature 1:1.
    (void)encMode;

    // Update the number of segments based on the new resolution
    // set_segments_numbers(scs) - PARKED (the mode-config wall).
}

// update_frame_event (:857-:920).
void updateFrameEvent(PpcsEventCarrier* pcs, RcCtxCarrier* ctx, RcScs* scs, std::uint64_t picNum) {
    PrivNode* node = pcs->inputNodes;
    // Ref-frame management: default to "no event" each frame (0 is
    // reserved).
    pcs->refMgmtStoreId = 0;
    pcs->refMgmtClearId = 0;
    pcs->refMgmtUseId = 0;
    while (node) {
        if (node->nodeType == REF_FRAME_SCALING_EVENT_) {
            // The assert (size == sizeof(EbRefFrameScale)) is dropped with
            // the process exit it guards (named deviation).
            RefFrameScale* scaling = (RefFrameScale*)node->data;
            // update scaling event for future pictures
            ctx->encCtxResizeEvt.scaleMode = (std::int32_t)scaling->scaleMode;
            ctx->encCtxResizeEvt.scaleDenom = scaling->scaleDenom;
            ctx->encCtxResizeEvt.scaleKfDenom = scaling->scaleKfDenom;
            // set reset flag of rate control
            pcs->rcResetFlag = true;
        } else if (node->nodeType == ROI_MAP_EVENT_) {
            ctx->encCtxRoiMapEvt = node->data;
        } else if (node->nodeType == COMPUTE_QUALITY_EVENT_) {
            ComputeQualityInfo* qualityInfo = (ComputeQualityInfo*)node->data;
            pcs->computePsnr = pcs->computePsnr || qualityInfo->computePsnr;
            pcs->computeSsim = pcs->computeSsim || qualityInfo->computeSsim;
        } else if (node->nodeType == REF_STORE_EVENT_ || node->nodeType == REF_CLEAR_EVENT_ ||
                   node->nodeType == REF_USE_EVENT_) {
            // Ref-frame management: STORE / CLEAR / USE all share the same
            // single-field payload. The malformed-node SVT_ERROR skip is
            // kept without the log (named deviation).
            if (node->size != sizeof(RefFrameCmd) || node->data == nullptr) {
                // skip
            } else {
                const std::uint32_t pid = ((const RefFrameCmd*)node->data)->picId;
                std::uint32_t* target = (node->nodeType == REF_STORE_EVENT_)
                    ? &pcs->refMgmtStoreId
                    : (node->nodeType == REF_CLEAR_EVENT_) ? &pcs->refMgmtClearId : &pcs->refMgmtUseId;
                if (*target != 0) {
                    // Duplicate same-type events: keep the FIRST as a
                    // defensive default (the SVT_ERROR log dropped).
                } else {
                    *target = pid;
                }
            }
        }
        node = node->next;
    }
    retrieveResizeEvent(scs, picNum, &pcs->rcResetFlag, &ctx->encCtxResizeEvt);
    // update current picture scaling event
    *pcs->resizeEvtOut = ctx->encCtxResizeEvt;
    if (pcs->enableRoiMap) {
        pcs->roiMapEvtOut = ctx->encCtxRoiMapEvt;
    }
}

// ---------------------------------------------------------------------------
// RC5: speed_buffer_control (:153-:307).
// ---------------------------------------------------------------------------

// svt_av1_compute_overall_elapsed_time_ms (svt_time.c:31-:36).
double elapsedMs(std::uint64_t startSeconds, std::uint64_t startUseconds, std::uint64_t finishSeconds,
                 std::uint64_t finishUseconds) {
    const std::int64_t sDiff = (std::int64_t)finishSeconds - (std::int64_t)startSeconds;
    const std::int64_t uDiff = (std::int64_t)finishUseconds - (std::int64_t)startUseconds;
    return (double)sDiff * 1000.0 + (double)uDiff / 1000.0 + 0.5;
}

// CLIP3 (utility.h).
static std::int64_t clip3(std::int64_t minVal, std::int64_t maxVal, std::int64_t a) {
    return (a < minVal) ? minVal : ((a > maxVal) ? maxVal : a);
}

// speed_buffer_control (:153-:307).
void speedBufferControl(RcSpeedCtx* contextPtr, RcEncCtxCarrier* encCtx, std::uint8_t* pcsEncMode,
                        std::uint64_t cursTimeSeconds, std::uint64_t cursTimeUseconds) {
    double overallDuration = 0.0;
    double instDuration = 0.0;
    std::int8_t encoderModeDelta = 0;
    std::int8_t changeCond = 0;
    std::int64_t targetFps = (60 >> 16); // the pinned quirk: 0

    std::int64_t bufferThreshold1 = kScFramesIntervalT1;
    std::int64_t bufferThreshold2 = kScFramesIntervalT2;
    std::int64_t bufferThreshold3 =
        (targetFps * 3 < kScFramesIntervalT3) ? targetFps * 3 : kScFramesIntervalT3; // MIN(target_fps*3, T3) = 0

    // svt_block_on_mutex(scs->enc_ctx->sc_buffer_mutex) - PARKED.

    if (encCtx->scFrameIn == 0) {
        contextPtr->firstInPicArrivedTimeSeconds = cursTimeSeconds;
        contextPtr->firstInPicArrivedTimeUseconds = cursTimeUseconds;
    } else if (encCtx->scFrameIn == kScFramesToIgnore) {
        contextPtr->startFlag = true;
    }
    // svt_av1_get_time(&curs_time_seconds, &curs_time_useconds) - threaded
    // as the parameters (named deviation).

    overallDuration = elapsedMs(contextPtr->firstInPicArrivedTimeSeconds,
                                contextPtr->firstInPicArrivedTimeUseconds, cursTimeSeconds, cursTimeUseconds);

    instDuration = elapsedMs(contextPtr->prevsTimeSeconds, contextPtr->prevsTimeUseconds, cursTimeSeconds,
                             cursTimeUseconds);

    std::int64_t inputFramesCount = (std::int64_t)overallDuration * (60 >> 16) / 1000;
    encCtx->scBuffer = inputFramesCount - encCtx->scFrameIn;

    encoderModeDelta = 0;

    // Check every bufferThreshold1 for the changes (previous_frame_in_
    // check1 variable) (:191-:238).
    if ((encCtx->scFrameIn > contextPtr->previousFrameInCheck1 + bufferThreshold1 &&
         encCtx->scFrameIn >= kScFramesToIgnore)) {
        // Go to a slower mode based on the fullness and changes of the buffer
        if (encCtx->scBuffer < targetFps &&
            (contextPtr->prevEncModeDelta > -1 ||
             encCtx->scFrameIn > contextPtr->previousModeChangeFrameIn + targetFps * 2)) {
            if (contextPtr->previousBufferCheck1 > encCtx->scBuffer + bufferThreshold1) {
                encoderModeDelta += -1;
                changeCond = 2;
            } else if (contextPtr->previousModeChangeBuffer > bufferThreshold1 + encCtx->scBuffer &&
                       encCtx->scBuffer < bufferThreshold1) {
                encoderModeDelta += -1;
                changeCond = 4;
            }
        }

        // Go to a faster mode based on the fullness and changes of the buffer
        if (encCtx->scBuffer > bufferThreshold1 + contextPtr->previousBufferCheck1) {
            encoderModeDelta += +1;
            changeCond = 1;
        } else if (encCtx->scBuffer > bufferThreshold1 + contextPtr->previousModeChangeBuffer) {
            encoderModeDelta += +1;
            changeCond = 3;
        }

        // Update the encode mode based on the fullness of the buffer
        // If previous ChangeCond was the same, double the threshold2
        if (encCtx->scBuffer > bufferThreshold3 &&
            (contextPtr->prevChangeCond != 7 ||
             encCtx->scFrameIn > contextPtr->previousModeChangeFrameIn + bufferThreshold2 * 2) &&
            encCtx->scBuffer > contextPtr->previousModeChangeBuffer) {
            encoderModeDelta += 1;
            changeCond = 7;
        }
        encoderModeDelta = (std::int8_t)clip3(-1, 1, encoderModeDelta);
        encCtx->encMode = (std::int8_t)clip3(1, 13 /* MAX_ENC_PRESET */, (std::int8_t)(encCtx->encMode + encoderModeDelta));

        // Update previous stats
        contextPtr->previousFrameInCheck1 = encCtx->scFrameIn;
        contextPtr->previousBufferCheck1 = encCtx->scBuffer;

        if (encoderModeDelta) {
            contextPtr->previousModeChangeBuffer = encCtx->scBuffer;
            contextPtr->previousModeChangeFrameIn = encCtx->scFrameIn;
            contextPtr->prevEncModeDelta = encoderModeDelta;
        }
    }

    // Check every buffer_threshold_2 for the changes (previous_frame_in_
    // check2 variable) (:240-:269).
    if ((encCtx->scFrameIn > contextPtr->previousFrameInCheck2 + bufferThreshold2 &&
         encCtx->scFrameIn >= kScFramesToIgnore)) {
        encoderModeDelta = 0;

        // if no change in the encoder mode and buffer is low enough and
        // level is not increasing, switch to a slower encoder mode If
        // previous ChangeCond was the same, double the threshold2
        if (encCtx->scFrameIn > contextPtr->previousModeChangeFrameIn + bufferThreshold2 &&
            (contextPtr->prevChangeCond != 8 ||
             encCtx->scFrameIn > contextPtr->previousModeChangeFrameIn + bufferThreshold2 * 2) &&
            ((encCtx->scBuffer - contextPtr->previousModeChangeBuffer < (targetFps / 3)) ||
             contextPtr->previousModeChangeBuffer == 0) &&
            encCtx->scBuffer < bufferThreshold3) {
            encoderModeDelta = -1;
            changeCond = 8;
        }

        encoderModeDelta = (std::int8_t)clip3(-1, 1, encoderModeDelta);
        encCtx->encMode = (std::int8_t)clip3(1, 13 /* MAX_ENC_PRESET */, (std::int8_t)(encCtx->encMode + encoderModeDelta));

        // Update previous stats
        contextPtr->previousFrameInCheck2 = encCtx->scFrameIn;

        if (encoderModeDelta) {
            contextPtr->previousModeChangeBuffer = encCtx->scBuffer;
            contextPtr->previousModeChangeFrameIn = encCtx->scFrameIn;
            contextPtr->prevEncModeDelta = encoderModeDelta;
        }
    }
    // Check every SC_FRAMES_INTERVAL_SPEED frames for the speed calculation
    // (previous_frame_in_check3 variable) (:270-:296).
    if (contextPtr->startFlag ||
        (encCtx->scFrameIn > contextPtr->previousFrameInCheck3 + kScFramesIntervalSpeed &&
         encCtx->scFrameIn >= kScFramesToIgnore)) {
        if (contextPtr->startFlag) {
            contextPtr->curSpeed =
                (std::uint64_t)(encCtx->scFrameOut - 0) * 1000 / (std::uint64_t)(overallDuration);
        } else {
            if (instDuration != 0) {
                contextPtr->curSpeed = (std::uint64_t)(encCtx->scFrameOut - contextPtr->prevFrameOut) * 1000 /
                    (std::uint64_t)(instDuration);
            }
        }
        contextPtr->startFlag = false;

        // Update previous stats
        contextPtr->previousFrameInCheck3 = encCtx->scFrameIn;
        contextPtr->prevsTimeSeconds = cursTimeSeconds;
        contextPtr->prevsTimeUseconds = cursTimeUseconds;
        contextPtr->prevFrameOut = encCtx->scFrameOut;
    } else if (encCtx->scFrameIn < kScFramesToIgnore && (overallDuration != 0)) {
        contextPtr->curSpeed = (std::uint64_t)(encCtx->scFrameOut - 0) * 1000 / (std::uint64_t)(overallDuration);
    }
    if (changeCond) {
        contextPtr->prevChangeCond = (std::uint8_t)changeCond;
    }
    encCtx->scFrameIn++;
    if (encCtx->scFrameIn >= kScFramesToIgnore) {
        contextPtr->averageEncMod += encCtx->encMode;
    } else {
        contextPtr->averageEncMod = 0;
    }
    // Set the encoder level
    *pcsEncMode = (std::uint8_t)encCtx->encMode;

    // svt_release_mutex(scs->enc_ctx->sc_buffer_mutex) - PARKED.
    contextPtr->prevEncMod = (std::uint8_t)encCtx->encMode;
}

} // namespace l18_picmgmt
