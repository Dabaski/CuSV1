// l18_picmgmt - resource_coordination_process.c port. See rccoord.h.
#include "rccoord.h"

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

} // namespace l18_picmgmt
