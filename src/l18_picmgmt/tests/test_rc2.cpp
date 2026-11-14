// RC2: reset_pcs_av1 (resource_coordination_process.c:344-:473) port.
// The whole field-reset surface over a poison-filled carrier; the svt_create_
// cond_var call is PARKED (the OS cond-var wall) and svt_aom_atomic_set_u32
// routes to the landed svt_threads atomic.
#include <doctest.h>

#include <cstring>
#include <windows.h>

#include "picmgmt.h"
#include "rccoord.h"

namespace {

// The expected-value table, transcribed test-side from
// resource_coordination_process.c:344-:473 as the independent oracle.
struct Expect {
    std::uint32_t filtToUnfiltDiff = 0xFFFFFFFFu;
    bool gmPpDetected = false;
    bool gmPpEnabled = false;
    int isGmOn = -1;
    std::uint32_t gfInterval = 0;
    int referenceReleased = 0;
    int skipModeAllowed = 0;
    int skipModeFlag = 0;
    int frameType = 0; // KEY_FRAME
    int showFrame = 1;
    int showableFrame = 1;
    int disableCdfUpdate = 0;
    int allowHighPrecisionMv = 0;
    int forceIntegerMv = 0;
    int allowWarpedMotion = 0;
    int baseQIdx = 31;
    int qm[3] = {5, 5, 5};
    int usingQmatrix; // = enable_qm
    int isMotionModeSwitchable = 0;
    int refreshFrameContext = 0; // REFRESH_FRAME_CONTEXT_DISABLED
    int filterLevel[2] = {0, 0};
    int filterLevelU = 0;
    int filterLevelV = 0;
    int sharpnessLevel = 0;
    int modeRefDeltaEnabled = 0;
    int modeRefDeltaUpdate = 0;
    int modeDeltas[2] = {0, 0};
    int refDeltas[8] = {1, 0, 0, 0, -1, 0, -1, -1};
    int allLossless = 0;
    int codedLossless = 0;
    int reducedTxSet = 0;
    int referenceMode = 0; // SINGLE_REFERENCE
    int frameContextIdx = 0;
    int primaryRefFrame = 7; // PRIMARY_REF_NONE
    int errorResilientMode = 0;
    int uniformTileSpacingFlag = 1;
    int largeScaleTile = 0;
    int cdefDamping = 0;
    int nbCdefStrengths = 1;
    int cdefBits = 0;
    int deltaQPresent = 1;
    int deltaLfPresent = 0;
    int deltaLfRes = 0;
    int deltaLfMulti = 0;
    std::int64_t currentFrameId = 0;
    int frameRefsShortSignaling = 0;
    int allowCompInterInter = 0;
    int maxNumberOfPusPerSb = 85; // SQUARE_PU_COUNT (me_sb_results.h:25)
    int meSegmentsCompletionCount = 0;
    std::uint16_t meSegmentsTotalCount;
    int tplDispCodedSbCount = 0;
    int tplSrcDataReady = 0;
    int tfMotionDirection = -1;
};

} // namespace

// The full reset over a poison-filled carrier (0xAA everywhere), with the
// qp/boost inputs chosen so delta_q_res lands on 2.
TEST_CASE("resetPcsAv1 writes every reset field over a poisoned carrier") {
    l18_picmgmt::PcsAv1Carrier pcs;
    std::memset(&pcs, 0xAA, sizeof(pcs));
    pcs.scsConfig.lumaYDcQindexOffset = 11;
    pcs.scsConfig.chromaUAcQindexOffset = 22;
    pcs.scsConfig.chromaUDcQindexOffset = 33;
    pcs.scsConfig.chromaVAcQindexOffset = 44;
    pcs.scsConfig.chromaVDcQindexOffset = 55;
    pcs.scsConfig.enableQm = 1;
    pcs.scsConfig.qp = 24;             // qindex 96 -> res 2
    pcs.scsConfig.enableVarianceBoost = true;
    pcs.scsConfig.rateControlMode = 0; // not CBR
    pcs.scsConfig.intraPeriodLength = 5;
    pcs.scsConfig.meSegmentColCountArray = 6;
    pcs.scsConfig.meSegmentRowCountArray = 3;
    pcs.pictureNumber = 123;
    pcs.frmHdr.deltaQRes = 0; // will be overwritten

    l18_picmgmt::AtomicVarU32 paMeDone;
    paMeDone.obj = 77;
    paMeDone.mutex = l18_picmgmt::createMutex();
    pcs.paMeDone = &paMeDone;

    l18_picmgmt::EbErrorType err = l18_picmgmt::resetPcsAv1(&pcs);
    CHECK(err == l18_picmgmt::EB_ErrorNone);

    Expect e;
    e.usingQmatrix = 1;
    e.meSegmentsTotalCount = 6 * 3;

    CHECK(pcs.filtToUnfiltDiff == e.filtToUnfiltDiff);
    CHECK(pcs.gmPpDetected == e.gmPpDetected);
    CHECK(pcs.gmPpEnabled == e.gmPpEnabled);
    CHECK(pcs.isGmOn == e.isGmOn);
    CHECK(pcs.gfInterval == e.gfInterval);
    CHECK(pcs.referenceReleased == e.referenceReleased);
    CHECK(pcs.frmHdr.skipModeAllowed == e.skipModeAllowed);
    CHECK(pcs.frmHdr.skipModeFlag == e.skipModeFlag);
    CHECK(pcs.frmHdr.frameType == e.frameType);
    CHECK(pcs.frmHdr.showFrame == e.showFrame);
    CHECK(pcs.frmHdr.showableFrame == e.showableFrame);
    CHECK(pcs.frmHdr.disableCdfUpdate == e.disableCdfUpdate);
    CHECK(pcs.frmHdr.allowHighPrecisionMv == e.allowHighPrecisionMv);
    CHECK(pcs.frmHdr.forceIntegerMv == e.forceIntegerMv);
    CHECK(pcs.frmHdr.allowWarpedMotion == e.allowWarpedMotion);
    CHECK(pcs.frmHdr.baseQIdx == e.baseQIdx);
    CHECK(pcs.frmHdr.deltaQAc[0] == 0);  // PLANE_Y ac forced 0
    CHECK(pcs.frmHdr.deltaQDc[0] == 11); // luma_y_dc_qindex_offset
    CHECK(pcs.frmHdr.deltaQAc[1] == 22); // chroma_u_ac
    CHECK(pcs.frmHdr.deltaQDc[1] == 33); // chroma_u_dc
    CHECK(pcs.frmHdr.deltaQAc[2] == 44); // chroma_v_ac
    CHECK(pcs.frmHdr.deltaQDc[2] == 55); // chroma_v_dc
    CHECK(pcs.frmHdr.usingQmatrix == e.usingQmatrix);
    for (int i = 0; i < 3; ++i) {
        CHECK(pcs.frmHdr.qm[i] == e.qm[i]);
    }
    CHECK(pcs.frmHdr.isMotionModeSwitchable == e.isMotionModeSwitchable);
    CHECK(pcs.refreshFrameContext == e.refreshFrameContext);
    CHECK(pcs.frmHdr.filterLevel[0] == 0);
    CHECK(pcs.frmHdr.filterLevel[1] == 0);
    CHECK(pcs.frmHdr.filterLevelU == 0);
    CHECK(pcs.frmHdr.filterLevelV == 0);
    CHECK(pcs.frmHdr.sharpnessLevel == 0);
    CHECK(pcs.frmHdr.modeRefDeltaEnabled == 0);
    CHECK(pcs.frmHdr.modeRefDeltaUpdate == 0);
    CHECK(pcs.frmHdr.modeDeltas[0] == 0);
    CHECK(pcs.frmHdr.modeDeltas[1] == 0);
    for (int i = 0; i < 8; ++i) {
        CHECK(pcs.frmHdr.refDeltas[i] == e.refDeltas[i]);
    }
    CHECK(pcs.frmHdr.allLossless == 0);
    CHECK(pcs.frmHdr.codedLossless == 0);
    CHECK(pcs.frmHdr.reducedTxSet == 0);
    CHECK(pcs.frmHdr.referenceMode == 0);
    CHECK(pcs.frameContextIdx == 0);
    for (int i = 0; i < 8; ++i) {
        CHECK(pcs.fbOfContextType[i] == 0);
    }
    CHECK(pcs.frmHdr.primaryRefFrame == 7);
    CHECK(pcs.frmHdr.errorResilientMode == 0);
    CHECK(pcs.uniformTileSpacingFlag == 1);
    CHECK(pcs.largeScaleTile == 0);
    CHECK(pcs.frmHdr.cdefDamping == 0);
    CHECK(pcs.nbCdefStrengths == 1);
    for (int i = 0; i < 16; ++i) {
        CHECK(pcs.frmHdr.cdefYStrength[i] == 0);
        CHECK(pcs.frmHdr.cdefUvStrength[i] == 0);
    }
    CHECK(pcs.frmHdr.cdefBits == 0);
    CHECK(pcs.frmHdr.deltaQPresent == 1);
    CHECK(pcs.frmHdr.deltaLfPresent == 0);
    // delta_q_res from the landed ladder: qp 24 -> qindex 96 -> res 2.
    CHECK(pcs.frmHdr.deltaQRes == 2);
    CHECK(pcs.frmHdr.deltaLfRes == 0);
    CHECK(pcs.frmHdr.deltaLfMulti == 0);
    CHECK(pcs.frmHdr.currentFrameId == 0);
    CHECK(pcs.frmHdr.frameRefsShortSignaling == 0);
    CHECK(pcs.allowCompInterInter == false);
    CHECK(pcs.maxNumberOfPusPerSb == 85);
    // The atomic was set to 0 through the landed svt_threads atomic.
    CHECK(paMeDone.obj == 0);
    l18_picmgmt::releaseMutex(paMeDone.mutex);
    l18_picmgmt::destroyMutex(paMeDone.mutex);
    // NOT CBR: frame_offset = picture_number.
    CHECK(pcs.frameOffset == 123);
    CHECK(pcs.meSegmentsColumnCount == 6);
    CHECK(pcs.meSegmentsRowCount == 3);
    CHECK(pcs.meSegmentsTotalCount == 18);
    CHECK(pcs.meSegmentsCompletionCount == 0);
    CHECK(pcs.tplDispCodedSbCount == 0);
    CHECK(pcs.tplSrcDataReady == 0);
    CHECK(pcs.tfMotionDirection == -1);
}

// The CBR frame_offset formula: picture_number mod (intra_period_length+1)
// (resource_coordination_process.c:412-:417), enumerated.
TEST_CASE("resetPcsAv1 frame_offset CBR modulo") {
    const int periods[] = {-1, 0, 5, 8};
    const std::uint64_t pics[] = {0, 1, 7, 16};
    std::uint32_t checked = 0;
    for (int mode = 0; mode <= 2; ++mode) {
        for (int period : periods) {
            for (std::uint64_t pic : pics) {
                ++checked;
                l18_picmgmt::PcsAv1Carrier pcs{};
                pcs.scsConfig.rateControlMode = mode;
                pcs.scsConfig.intraPeriodLength = period;
                pcs.pictureNumber = pic;
                pcs.paMeDone = nullptr;
                l18_picmgmt::resetPcsAv1(&pcs);
                std::uint64_t expected =
                    (mode == 2 && period != -1) ? pic % (std::uint64_t)(period + 1) : pic;
                if (pcs.frameOffset != expected) {
                    CHECK_MESSAGE(false, "frame_offset mismatch mode=" << mode << " period=" << period
                                                                       << " pic=" << pic << " got=" << pcs.frameOffset
                                                                       << " expected=" << expected);
                    return;
                }
            }
        }
    }
    CHECK_EQ(checked, 3u * 4u * 4u);
}

// The me-segment uint8 truncation: the reference casts the uint32 scs
// counts to uint8_t (resource_coordination_process.c:460-:461), so 260
// truncates to 4.
TEST_CASE("resetPcsAv1 me-segment uint8 truncation") {
    l18_picmgmt::PcsAv1Carrier pcs{};
    pcs.scsConfig.meSegmentColCountArray = 260;
    pcs.scsConfig.meSegmentRowCountArray = 3;
    pcs.paMeDone = nullptr;
    l18_picmgmt::resetPcsAv1(&pcs);
    CHECK(pcs.meSegmentsColumnCount == 4);
    CHECK(pcs.meSegmentsRowCount == 3);
    CHECK(pcs.meSegmentsTotalCount == 12); // (uint16)(4*3)
}

// The delta_q_res ladder is fed the scs qp + enable_variance_boost
// (:436-:437): boost off pins the DEFAULT (1) even at a high qp.
TEST_CASE("resetPcsAv1 delta_q_res honors the variance-boost gate") {
    l18_picmgmt::PcsAv1Carrier pcs{};
    pcs.scsConfig.qp = 50; // qindex 200 -> would be 8 with boost
    pcs.scsConfig.enableVarianceBoost = false;
    pcs.paMeDone = nullptr;
    l18_picmgmt::resetPcsAv1(&pcs);
    CHECK(pcs.frmHdr.deltaQRes == 1);
}
