// l16_rdo A4 full-RD parity slice 4 - the md_config_process.c port.
#include <transform_hbd.h>   // the l3 landed helpers - BEFORE md_config.h
#include <transform.h>       // (the rate_est.h TX_4X4/TX_16X16 macros)
#include <qm_matrices.h>     // the l3 landed wt/iwt matrix tables
#include "md_config.h"
#include "amvp.h"   // motion::amvp::getMvProjection

#include <algorithm>
#include <cstdlib>
#include <cstdint>

namespace l16_rdo {

// get_block_position (md_config_process.c:400-424, verbatim).
int getBlockPosition(int miRows, int miCols, int blkRow, int blkCol,
                     std::int16_t mvX, std::int16_t mvY, int signBias,
                     int* miR, int* miC) {
    const int baseBlkRow = (blkRow >> 3) << 3;                            // :401
    const int baseBlkCol = (blkCol >> 3) << 3;                            // :402

    const int rowOffset = (mvY >= 0) ? (mvY >> (4 + kMiSizeLog2))          // :404
                                     : -((-mvY) >> (4 + kMiSizeLog2));

    const int colOffset = (mvX >= 0) ? (mvX >> (4 + kMiSizeLog2))          // :406
                                     : -((-mvX) >> (4 + kMiSizeLog2));

    const int row = (signBias == 1) ? blkRow - rowOffset : blkRow + rowOffset;  // :408
    const int col = (signBias == 1) ? blkCol - colOffset : blkCol + colOffset;  // :409

    if (row < 0 || row >= (miRows >> 1) || col < 0 || col >= (miCols >> 1)) {   // :411
        return 0;
    }

    if (row < baseBlkRow - (kMaxOffsetHeight >> 3) || row >= baseBlkRow + 8 + (kMaxOffsetHeight >> 3) ||
        col < baseBlkCol - (kMaxOffsetWidth >> 3) || col >= baseBlkCol + 8 + (kMaxOffsetWidth >> 3)) {
        return 0;
    }

    *miR = row;   // :420
    *miC = col;   // :421

    return 1;     // :423
}

// motion_field_projection (md_config_process.c:432-502, verbatim).
int motionFieldProjection(int miRows, int miCols, int miStride,
                          const RefObjectMd* startFrameBuf,
                          const OrderHintInfoMd* orderHintInfo,
                          int curOrderHint, int dir,
                          TplMvRefMd* tplMvsBase) {
    int refOffset[kRefFrames] = {0};                                          // :434

    if (startFrameBuf == NULL) {                                              // :441
        return 0;
    }

    if (startFrameBuf->frameType == kFrameTypeKey ||
        startFrameBuf->frameType == kFrameTypeIntraOnly) {                   // :445
        return 0;
    }

    if (startFrameBuf->miRows != miRows || startFrameBuf->miCols != miCols) { // :451
        return 0;
    }

    const int startFrameOrderHint = startFrameBuf->orderHint;                 // :455
    const std::uint32_t* const refOrderHints = &startFrameBuf->refOrderHint[0];  // :456
    int startToCurrentFrameOffset = getRelativeDistMd(orderHintInfo, startFrameOrderHint, curOrderHint);  // :457

    for (int i = kLastFrame; i <= kInterRefsPerFrame; ++i) {                  // :460
        refOffset[i] = getRelativeDistMd(orderHintInfo, startFrameOrderHint, refOrderHints[i - kLastFrame]);
    }

    if (dir == 2) {                                                           // :465
        startToCurrentFrameOffset = -startToCurrentFrameOffset;
    }

    const MvRefMd* const mvRefBase = startFrameBuf->mvs;                      // :469
    const int mvsRows = (miRows + 1) >> 1;                                    // :470
    const int mvsCols = (miCols + 1) >> 1;                                    // :471

    for (int blkRow = 0; blkRow < mvsRows; ++blkRow) {                        // :473
        for (int blkCol = 0; blkCol < mvsCols; ++blkCol) {                    // :474
            const MvRefMd* const mvRef = &mvRefBase[blkRow * mvsCols + blkCol];  // :475
            const std::int16_t fwdMvX = mvRef->mvX;                           // :476
            const std::int16_t fwdMvY = mvRef->mvY;                           // :476

            if (mvRef->refFrame > kIntraFrame) {                              // :478
                motion::amvp::Mv thisMv;
                motion::amvp::Mv fwdMv;
                fwdMv.x = fwdMvX;
                fwdMv.y = fwdMvY;
                int miR = 0, miC = 0;   // reference leaves these uninitialized; the port initializes defensively
                const int refFrameOffset = refOffset[mvRef->refFrame];        // :481

                int posValid = std::abs(refFrameOffset) <= kMaxFrameDistance && refFrameOffset > 0 &&
                    std::abs(startToCurrentFrameOffset) <= kMaxFrameDistance;  // :483

                if (posValid) {                                               // :486
                    motion::amvp::getMvProjection(&thisMv, fwdMv, startToCurrentFrameOffset, refFrameOffset);
                    posValid = getBlockPosition(miRows, miCols, blkRow, blkCol, thisMv.x, thisMv.y, dir >> 1, &miR, &miC);
                }

                if (posValid) {                                               // :491
                    const int miOffset = miR * (miStride >> 1) + miC;         // :492

                    tplMvsBase[miOffset].mfmv0AsInt =
                        (std::uint32_t)(fwdMvX & 0xffff) | ((std::uint32_t)(fwdMvY & 0xffff) << 16);  // :494
                    tplMvsBase[miOffset].refFrameOffset = (std::uint8_t)refFrameOffset;              // :495
                }
            }
        }
    }

    return 1;                                                                 // :501
}

// av1_setup_motion_field (md_config_process.c:504-584, verbatim).
void av1SetupMotionField(int miRows, int miCols, int miStride, int curOrderHint,
                         bool useRefFrameMvs,
                         const OrderHintInfoMd* orderHintInfo,
                         const RefObjectMd* refBufs[kInterRefsPerFrame],
                         std::int8_t refFrameSide[kRefFrames],
                         TplMvRefMd* tplMvsBase) {
    for (int i = 0; i < kRefFrames; ++i) {                                   // :506
        refFrameSide[i] = 0;
    }
    if (!orderHintInfo->enableOrderHint) {                                  // :507
        return;
    }

    const int size = ((miRows + kMaxMibSize) >> 1) * (miStride >> 1);        // :512

    auto orderHintOf = [](const RefObjectMd* buf) -> int {
        return buf != NULL ? (int)buf->orderHint : 0;
    };

    for (int refFrame = kLastFrame; refFrame <= kAltrefFrame; ++refFrame) {  // :518
        const int refIdx = refFrame - kLastFrame;                           // :519
        const int orderHint = orderHintOf(refBufs[refIdx]);                 // :520-:528

        if (getRelativeDistMd(orderHintInfo, orderHint, curOrderHint) > 0) { // :533
            refFrameSide[refFrame] = 1;
        } else if (orderHint == curOrderHint) {                             // :535
            refFrameSide[refFrame] = -1;
        }
    }

    if (!useRefFrameMvs) {                                                   // :541
        return;
    }

    for (int idx = 0; idx < size; ++idx) {                                   // :545
        tplMvsBase[idx].mfmv0AsInt = kInvalidMv;
        tplMvsBase[idx].refFrameOffset = 0;
    }

    int refStamp = kMfmvStackSize - 1;                                       // :550
    if (refBufs[0] != NULL) {                                                // :551
        const int altOfLstOrderHint = refBufs[0]->refOrderHint[kAltrefFrame - kLastFrame];  // :552
        const int goldenOrderHint = orderHintOf(refBufs[kGoldenFrame - kLastFrame]);        // :554
        const int isLstOverlay = (altOfLstOrderHint == goldenOrderHint);                    // :554
        if (!isLstOverlay) {                                                                // :555
            motionFieldProjection(miRows, miCols, miStride, refBufs[0], orderHintInfo, curOrderHint, 2, tplMvsBase);  // :556
        }

        --refStamp;                                                          // :559
    }

    if (getRelativeDistMd(orderHintInfo, orderHintOf(refBufs[kBwdrefFrame - kLastFrame]), curOrderHint) > 0) {  // :562
        if (motionFieldProjection(miRows, miCols, miStride, refBufs[kBwdrefFrame - kLastFrame], orderHintInfo, curOrderHint, 0, tplMvsBase)) {  // :563
            --refStamp;                                                      // :564
        }
    }

    if (getRelativeDistMd(orderHintInfo, orderHintOf(refBufs[kAltref2Frame - kLastFrame]), curOrderHint) > 0) {  // :568
        if (motionFieldProjection(miRows, miCols, miStride, refBufs[kAltref2Frame - kLastFrame], orderHintInfo, curOrderHint, 0, tplMvsBase)) {  // :569
            --refStamp;                                                      // :570
        }
    }

    if (getRelativeDistMd(orderHintInfo, orderHintOf(refBufs[kAltrefFrame - kLastFrame]), curOrderHint) > 0 && refStamp >= 0) {  // :574
        if (motionFieldProjection(miRows, miCols, miStride, refBufs[kAltrefFrame - kLastFrame], orderHintInfo, curOrderHint, 0, tplMvsBase)) {  // :576
            --refStamp;                                                      // :577
        }
    }

    if (refStamp >= 0) {                                                     // :581
        motionFieldProjection(miRows, miCols, miStride, refBufs[kLast2Frame - kLastFrame], orderHintInfo, curOrderHint, 2, tplMvsBase);  // :582
    }
}

// svt_av1_build_quantizer (md_config_process.c:101-179, verbatim). The
// pcs walls (base_q_idx, sharpness) thread as parameters; the deltas fold
// into the l3 twin's call argument (the l3 helpers clamp qindex to
// [0,255] exactly as the reference's clamp(qindex + delta, 0, MAXQ)).
void buildQuantizer(std::int32_t baseQIdx, std::int32_t sharpness, int bitDepth,
                    std::int32_t yDcDeltaQ, std::int32_t uDcDeltaQ, std::int32_t uAcDeltaQ,
                    std::int32_t vDcDeltaQ, std::int32_t vAcDeltaQ,
                    QuantsMd& quants, DequantsMd& deq) {
    int32_t i, q, quantQtx;

    for (q = 0; q < kQuantizerQIndexRange; q++) {                                  // :106
        int32_t qzbinFactor     = transforms::qzbinFactorBd(q, bitDepth);          // :107
        int32_t qroundingFactor = q == 0 ? 64 : 48;                                // :108
        // diff: q-range diff based on current quantizer
        int           diff          = q - baseQIdx;                                // :110
        const int32_t sharpnessVal = sharpness;                                    // :111

        if ((sharpnessVal > 0 && diff < 0) || (sharpnessVal < 0 && diff > 0)) {    // :117
            int32_t offset = sharpnessVal > 0 ? std::max(sharpnessVal << 1, std::abs(diff))
                                              : std::min(std::abs(sharpnessVal) << 1, diff);  // :118-:119
            qzbinFactor += (sharpnessVal > 0) ? -offset : offset;                  // :120                  // :120
            qroundingFactor += (sharpnessVal > 0) ? offset : -offset;              // :121
            qzbinFactor     = clip3(1, 256, qzbinFactor);                          // :122
            qroundingFactor = clip3(1, 256, qroundingFactor);                      // :123
        }

        for (i = 0; i < 2; ++i) {                                                  // :126
            int32_t qroundingFactorFp = 64;                                        // :127
            quantQtx = i == 0 ? transforms::dcQuantQtxBd(q + yDcDeltaQ, bitDepth)   // :128
                              : transforms::acQuantQtxBd(q, bitDepth);             // :129
            transforms::invertQuant(&quants.yQuant[q][i], &quants.yQuantShift[q][i], quantQtx);  // :130
            quants.yQuantFp[q][i] = (std::int16_t)((1 << 16) / quantQtx);           // :131
            quants.yRoundFp[q][i] = (std::int16_t)((qroundingFactorFp * quantQtx) >> 7);  // :132
            quants.yZbin[q][i]     = (std::int16_t)roundPowerOfTwo(qzbinFactor * quantQtx, 7);  // :133
            quants.yRound[q][i]    = (std::int16_t)((qroundingFactor * quantQtx) >> 7);  // :134
            deq.yDequantQtx[q][i]  = (std::int16_t)quantQtx;                        // :135
            quantQtx = i == 0 ? transforms::dcQuantQtxBd(q + uDcDeltaQ, bitDepth)   // :136
                              : transforms::acQuantQtxBd(q + uAcDeltaQ, bitDepth); // :137
            transforms::invertQuant(&quants.uQuant[q][i], &quants.uQuantShift[q][i], quantQtx);  // :138
            quants.uQuantFp[q][i]  = (std::int16_t)((1 << 16) / quantQtx);           // :139
            quants.uRoundFp[q][i]  = (std::int16_t)((qroundingFactorFp * quantQtx) >> 7);  // :140
            quants.uZbin[q][i]     = (std::int16_t)roundPowerOfTwo(qzbinFactor * quantQtx, 7);  // :141
            quants.uRound[q][i]    = (std::int16_t)((qroundingFactor * quantQtx) >> 7);  // :142
            deq.uDequantQtx[q][i]  = (std::int16_t)quantQtx;                        // :143
            quantQtx = i == 0 ? transforms::dcQuantQtxBd(q + vDcDeltaQ, bitDepth)   // :144
                              : transforms::acQuantQtxBd(q + vAcDeltaQ, bitDepth); // :145
            transforms::invertQuant(&quants.vQuant[q][i], &quants.vQuantShift[q][i], quantQtx);  // :146
            quants.vQuantFp[q][i]  = (std::int16_t)((1 << 16) / quantQtx);           // :147
            quants.vRoundFp[q][i]  = (std::int16_t)((qroundingFactorFp * quantQtx) >> 7);  // :148
            quants.vZbin[q][i]     = (std::int16_t)roundPowerOfTwo(qzbinFactor * quantQtx, 7);  // :149
            quants.vRound[q][i]    = (std::int16_t)((qroundingFactor * quantQtx) >> 7);  // :150
            deq.vDequantQtx[q][i]  = (std::int16_t)quantQtx;                        // :151
        }

        for (i = 2; i < 8; i++) {                                                  // :154
            quants.yQuant[q][i]       = quants.yQuant[q][1];                        // :155
            quants.yQuantFp[q][i]     = quants.yQuantFp[q][1];                      // :156
            quants.yRoundFp[q][i]     = quants.yRoundFp[q][1];                      // :157
            quants.yQuantShift[q][i]  = quants.yQuantShift[q][1];                   // :158
            quants.yZbin[q][i]        = quants.yZbin[q][1];                         // :159
            quants.yRound[q][i]       = quants.yRound[q][1];                        // :160
            deq.yDequantQtx[q][i]     = deq.yDequantQtx[q][1];                      // :161

            quants.uQuant[q][i]       = quants.uQuant[q][1];                        // :163
            quants.uQuantFp[q][i]     = quants.uQuantFp[q][1];                      // :164
            quants.uRoundFp[q][i]     = quants.uRoundFp[q][1];                      // :165
            quants.uQuantShift[q][i]  = quants.uQuantShift[q][1];                   // :166
            quants.uZbin[q][i]        = quants.uZbin[q][1];                         // :167
            quants.uRound[q][i]       = quants.uRound[q][1];                        // :168
            deq.uDequantQtx[q][i]     = deq.uDequantQtx[q][1];                      // :169

            quants.vQuant[q][i]       = quants.uQuant[q][1];                        // :170                        // :170                        // :170
            quants.vQuantFp[q][i]     = quants.vQuantFp[q][1];                      // :171
            quants.vRoundFp[q][i]     = quants.vRoundFp[q][1];                      // :172
            quants.vQuantShift[q][i]  = quants.vQuantShift[q][1];                   // :173
            quants.vZbin[q][i]        = quants.vZbin[q][1];                         // :174
            quants.vRound[q][i]       = quants.vRound[q][1];                        // :175
            deq.vDequantQtx[q][i]     = deq.vDequantQtx[q][1];                      // :176
        }
    }
}

// tx_size_2d (coefficients.h:44-49, verbatim): the pels per tx-size row.
static const std::int32_t kTxSize2d[kTxSizesAll] = {16, 64, 256, 1024, 4096, 32, 32, 128, 128, 512, 512, 2048, 2048, 64, 64, 256, 256, 1024, 1024};

// svt_av1_qm_init (md_config_process.c:215-294, verbatim).
void qmInit(bool enableQuantMatrix, bool usingQmatrix, std::uint8_t tune,
            std::int32_t minQmLevel, std::int32_t maxQmLevel,
            std::int32_t minChromaQmLevel, std::int32_t maxChromaQmLevel,
            std::int32_t baseQIdx, std::int32_t deltaQAcU, std::int32_t deltaQAcV,
            QmInitOut& out) {
    const uint8_t numPlanes = 3;   // :216
    uint8_t       q, c, t;
    if (enableQuantMatrix) {        // :218 (CONFIG_ENABLE_QUANT_MATRIX)
        int32_t current;
        for (q = 0; q < kNumQmLevels; ++q) {
            for (c = 0; c < numPlanes; ++c) {
                current = 0;
                for (t = 0; t < kTxSizesAll; ++t) {
                    const int32_t size       = kTxSize2d[t];                     // :224
                    const int qmTxSize        = aomGetAdjustedTxSize(t);          // :225
                    if (q == kNumQmLevels - 1) {                                  // :226
                        out.gqmatrix[q][c][t]  = NULL;
                        out.giqmatrix[q][c][t] = NULL;
                    } else if (t != qmTxSize) {                                   // :229
                        out.gqmatrix[q][c][t]  = out.gqmatrix[q][c][qmTxSize];
                        out.giqmatrix[q][c][t] = out.giqmatrix[q][c][qmTxSize];
                    } else {                                                       // :232
                        out.gqmatrix[q][c][t]  = &transforms::qm::wtMatrixRef[q][c >= 1][current];
                        out.giqmatrix[q][c][t] = &transforms::qm::iwtMatrixRef[q][c >= 1][current];
                        current += size;
                    }
                }
            }
        }
    } else {                                                                       // :242 (CONFIG=0)
        for (q = 0; q < kNumQmLevels; ++q) {
            for (c = 0; c < numPlanes; ++c) {
                for (t = 0; t < kTxSizesAll; ++t) {
                    out.gqmatrix[q][c][t]  = NULL;
                    out.giqmatrix[q][c][t] = NULL;
                }
            }
        }
    }

    if (usingQmatrix) {                                             // :252
        const int32_t minQm = minQmLevel;                                           // :253
        const int32_t maxQm = maxQmLevel;                                           // :254
        const int32_t minChromaQm = minChromaQmLevel;                               // :255
        const int32_t maxChromaQm = maxChromaQmLevel;                               // :256
        const int32_t baseQIndex = baseQIdx;                                        // :257

        switch (tune) {                                                             // :259
        case kTuneIq:
        case kTuneMsSsim:
            out.qm[0] = stillGetQmlevel(baseQIndex, minQm, maxQm);                 // :262
            out.qm[1] = stillGetQmlevel(baseQIndex + deltaQAcU, minChromaQm, maxChromaQm);  // :264
            out.qm[2] = stillGetQmlevel(baseQIndex + deltaQAcV, minChromaQm, maxChromaQm);  // :268
            break;
        default:
            out.qm[0] = aomGetQmlevel(baseQIndex, minQm, maxQm);                    // :274
            out.qm[1] = aomGetQmlevel(baseQIndex + deltaQAcU, minChromaQm, maxChromaQm);  // :275
            out.qm[2] = aomGetQmlevel(baseQIndex + deltaQAcV, minChromaQm, maxChromaQm);  // :279
            break;
        }
    }
}

// set_cdef_search_controls (enc_mode_config.c:899-:1206, verbatim). The
// isBoosted/isLeaf walls thread as parameters (the RE8A precedent); the
// reference's default arm is assert(0) (debug guard) - dropped here, named
// deviation. The is_base/is_not_highest_layer derivation is verbatim.
void setCdefSearchControls(CdefSearchCtrlsMd& ctrls, std::uint8_t cdefSearchLevel,
                           bool isBoosted, bool isLeaf) {
    const bool isBase              = isBoosted;                                 // :901
    const bool isNotHighestLayer   = !isLeaf;                                   // :902
    int i, j, sfIdx, secondPassFsNum;                                           // :903
    switch (cdefSearchLevel) {
    // OFF
    case 0:
        ctrls.enabled             = 0;                                         // :907
        ctrls.useReferenceCdefFs  = 0;                                         // :908
        ctrls.skipTh              = 0;                                         // :909
        ctrls.uvFromY             = false;                                     // :910
        break;
    case 1:
        // pf_set {0,1,..,15}
        // sf_set {0,1,2,3}
        ctrls.enabled                    = 1;                                   // :915
        ctrls.firstPassFsNum             = 16;                                  // :916
        secondPassFsNum                  = 3;                                   // :917
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :918
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :919
        ctrls.defaultFirstPassFs[1]      = kPfGi[1];                            // :920
        ctrls.defaultFirstPassFs[2]      = kPfGi[2];                            // :921
        ctrls.defaultFirstPassFs[3]      = kPfGi[3];                            // :922
        ctrls.defaultFirstPassFs[4]      = kPfGi[4];                            // :923
        ctrls.defaultFirstPassFs[5]      = kPfGi[5];                            // :924
        ctrls.defaultFirstPassFs[6]      = kPfGi[6];                            // :925
        ctrls.defaultFirstPassFs[7]      = kPfGi[7];                            // :926
        ctrls.defaultFirstPassFs[8]      = kPfGi[8];                            // :927
        ctrls.defaultFirstPassFs[9]      = kPfGi[9];                            // :928
        ctrls.defaultFirstPassFs[10]     = kPfGi[10];                           // :929
        ctrls.defaultFirstPassFs[11]     = kPfGi[11];                           // :930
        ctrls.defaultFirstPassFs[12]     = kPfGi[12];                           // :931
        ctrls.defaultFirstPassFs[13]     = kPfGi[13];                           // :932
        ctrls.defaultFirstPassFs[14]     = kPfGi[14];                           // :933
        ctrls.defaultFirstPassFs[15]     = kPfGi[15];                           // :934
        sfIdx                            = 0;                                   // :935
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :936
            int pfIdx = ctrls.defaultFirstPassFs[i];                            // :937
            for (j = 1; j < 4; j++) {                                           // :938
                ctrls.defaultSecondPassFs[sfIdx] = (std::uint8_t)(pfIdx + j);                   // :939
                sfIdx++;                                                        // :940
            }
        }
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :943
            ctrls.defaultFirstPassFsUv[i] = (std::int8_t)ctrls.defaultFirstPassFs[i];        // :944
        }
        for (i = 0; i < ctrls.defaultSecondPassFsNum; i++) {                    // :946
            ctrls.defaultSecondPassFsUv[i] = ctrls.defaultSecondPassFs[i];      // :947
        }
        ctrls.useReferenceCdefFs = 0;                                           // :949
        ctrls.searchBestRefFs    = 0;                                           // :950
        ctrls.subsamplingFactor  = 1;                                           // :951
        ctrls.skipTh             = 0;                                           // :952
        ctrls.uvFromY             = false;                                      // :953
        ctrls.useQpStrength       = false;                                      // :954
        break;
    case 2:
        // pf_set {0,1,2,4,5,6,8,9,10,12,13,14}
        // sf_set {0,1,..,3}
        ctrls.enabled                    = 1;                                   // :959
        ctrls.firstPassFsNum             = 12;                                  // :960
        secondPassFsNum                  = 3;                                   // :961
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :962
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :963
        ctrls.defaultFirstPassFs[1]      = kPfGi[1];                            // :964
        ctrls.defaultFirstPassFs[2]      = kPfGi[2];                            // :965
        ctrls.defaultFirstPassFs[3]      = kPfGi[4];                            // :966
        ctrls.defaultFirstPassFs[4]      = kPfGi[5];                            // :967
        ctrls.defaultFirstPassFs[5]      = kPfGi[6];                            // :968
        ctrls.defaultFirstPassFs[6]      = kPfGi[8];                            // :969
        ctrls.defaultFirstPassFs[7]      = kPfGi[9];                            // :970
        ctrls.defaultFirstPassFs[8]      = kPfGi[10];                           // :971
        ctrls.defaultFirstPassFs[9]      = kPfGi[12];                           // :972
        ctrls.defaultFirstPassFs[10]     = kPfGi[13];                           // :973
        ctrls.defaultFirstPassFs[11]     = kPfGi[14];                           // :974
        sfIdx                            = 0;                                   // :975
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :976
            int pfIdx = ctrls.defaultFirstPassFs[i];                            // :977
            for (j = 1; j < 4; j++) {                                           // :978
                ctrls.defaultSecondPassFs[sfIdx] = (std::uint8_t)(pfIdx + j);                   // :979
                sfIdx++;                                                        // :980
            }
        }
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :983
            ctrls.defaultFirstPassFsUv[i] = (std::int8_t)ctrls.defaultFirstPassFs[i];        // :984
        }
        for (i = 0; i < ctrls.defaultSecondPassFsNum; i++) {                    // :986
            ctrls.defaultSecondPassFsUv[i] = -1;                                // :987
        }
        ctrls.useReferenceCdefFs = 0;                                           // :989
        ctrls.searchBestRefFs    = 0;                                           // :990
        ctrls.subsamplingFactor  = 1;                                           // :991
        ctrls.skipTh             = 0;                                           // :992
        ctrls.uvFromY             = false;                                      // :993
        ctrls.useQpStrength       = false;                                      // :994
        break;
    case 3:
        // pf_set {0,4,8,12,15}
        // sf_set {0,1,..,3}
        ctrls.enabled                    = 1;                                   // :999
        ctrls.firstPassFsNum             = 5;                                   // :1000
        secondPassFsNum                  = 3;                                   // :1001
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1002
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1003
        ctrls.defaultFirstPassFs[1]      = kPfGi[4];                            // :1004
        ctrls.defaultFirstPassFs[2]      = kPfGi[8];                            // :1005
        ctrls.defaultFirstPassFs[3]      = kPfGi[12];                           // :1006
        ctrls.defaultFirstPassFs[4]      = kPfGi[15];                           // :1007
        sfIdx                            = 0;                                   // :1008
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :1009
            int pfIdx = ctrls.defaultFirstPassFs[i];                            // :1010
            for (j = 1; j < 4; j++) {                                           // :1011
                ctrls.defaultSecondPassFs[sfIdx] = (std::uint8_t)(pfIdx + j);                   // :1012
                sfIdx++;                                                        // :1013
            }
        }
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :1016
            ctrls.defaultFirstPassFsUv[i] = (std::int8_t)ctrls.defaultFirstPassFs[i];        // :1017
        }
        for (i = 0; i < ctrls.defaultSecondPassFsNum; i++) {                    // :1019
            ctrls.defaultSecondPassFsUv[i] = -1;                                // :1020
        }
        ctrls.useReferenceCdefFs = 0;                                           // :1022
        ctrls.searchBestRefFs    = 0;                                           // :1023
        ctrls.subsamplingFactor  = 1;                                           // :1024
        ctrls.skipTh             = 0;                                           // :1025
        ctrls.uvFromY             = false;                                      // :1026
        ctrls.useQpStrength       = false;                                      // :1027
        break;
    case 4:
        // pf_set {0,7,15}
        // sf_set {0,1,..,3}
        ctrls.enabled                    = 1;                                   // :1032
        ctrls.firstPassFsNum             = 3;                                   // :1033
        secondPassFsNum                  = 3;                                   // :1034
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1035
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1036
        ctrls.defaultFirstPassFs[1]      = kPfGi[7];                            // :1037
        ctrls.defaultFirstPassFs[2]      = kPfGi[15];                           // :1038
        sfIdx                            = 0;                                   // :1039
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :1040
            int pfIdx = ctrls.defaultFirstPassFs[i];                            // :1041
            for (j = 1; j < 4; j++) {                                           // :1042
                ctrls.defaultSecondPassFs[sfIdx] = (std::uint8_t)(pfIdx + j);                   // :1043
                sfIdx++;                                                        // :1044
            }
        }
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :1047
            ctrls.defaultFirstPassFsUv[i] = (std::int8_t)ctrls.defaultFirstPassFs[i];        // :1048
        }
        for (i = 0; i < ctrls.defaultSecondPassFsNum; i++) {                    // :1050
            ctrls.defaultSecondPassFsUv[i] = -1;                                // :1051
        }
        ctrls.useReferenceCdefFs = 0;                                           // :1053
        ctrls.searchBestRefFs    = 0;                                           // :1054
        ctrls.subsamplingFactor  = 1;                                           // :1055
        ctrls.skipTh             = 0;                                           // :1056
        ctrls.uvFromY             = false;                                      // :1057
        ctrls.useQpStrength       = false;                                      // :1058
        break;
    case 5:
        // pf_set {0,7,15}
        // sf_set {0,2}
        ctrls.enabled                    = 1;                                   // :1063
        ctrls.firstPassFsNum             = 3;                                   // :1064
        secondPassFsNum                  = 1;                                   // :1065
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1066
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1067
        ctrls.defaultFirstPassFs[1]      = kPfGi[7];                            // :1068
        ctrls.defaultFirstPassFs[2]      = kPfGi[15];                           // :1069
        ctrls.defaultSecondPassFs[0]     = kPfGi[0] + 2;                        // :1071
        ctrls.defaultSecondPassFs[1]     = kPfGi[7] + 2;                        // :1072
        ctrls.defaultSecondPassFs[2]     = kPfGi[15] + 2;                       // :1073
        for (i = 0; i < ctrls.firstPassFsNum; i++) {                            // :1074
            ctrls.defaultFirstPassFsUv[i] = (std::int8_t)ctrls.defaultFirstPassFs[i];        // :1075
        }
        for (i = 0; i < ctrls.defaultSecondPassFsNum; i++) {                    // :1077
            ctrls.defaultSecondPassFsUv[i] = -1;                                // :1078
        }
        ctrls.useReferenceCdefFs = 0;                                           // :1080
        ctrls.searchBestRefFs    = isNotHighestLayer ? 0 : 1;                   // :1081
        ctrls.subsamplingFactor  = 1;                                           // :1082
        ctrls.skipTh             = 0;                                           // :1083
        ctrls.uvFromY             = false;                                      // :1084
        ctrls.useQpStrength       = false;                                      // :1085
        break;
    case 6:
        // pf_set {0,15}
        // sf_set {0,2}
        ctrls.enabled                    = 1;                                   // :1090
        ctrls.firstPassFsNum             = 2;                                   // :1091
        secondPassFsNum                  = 1;                                   // :1092
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1093
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1094
        ctrls.defaultFirstPassFs[1]      = kPfGi[15];                           // :1095
        ctrls.defaultSecondPassFs[0]     = kPfGi[0] + 2;                        // :1097
        ctrls.defaultSecondPassFs[1]     = kPfGi[15] + 2;                       // :1098
        ctrls.defaultFirstPassFsUv[0]    = ctrls.defaultFirstPassFs[0];         // :1100
        ctrls.defaultFirstPassFsUv[1]    = ctrls.defaultFirstPassFs[1];         // :1101
        ctrls.defaultFirstPassFsUv[2]    = -1;                                  // :1102
        ctrls.defaultSecondPassFsUv[0]   = -1;                                  // :1103
        ctrls.defaultSecondPassFsUv[1]   = -1;                                  // :1104
        ctrls.useReferenceCdefFs = 0;                                           // :1106
        ctrls.searchBestRefFs    = isNotHighestLayer ? 0 : 1;                   // :1107
        ctrls.subsamplingFactor  = 4;                                           // :1108
        ctrls.skipTh             = 0;                                           // :1109
        ctrls.uvFromY             = false;                                      // :1110
        ctrls.useQpStrength       = false;                                      // :1111
        break;
    case 7:
        // pf_set {0,15}
        // sf_set {0,2}
        ctrls.enabled                    = 1;                                   // :1116
        ctrls.firstPassFsNum             = 2;                                   // :1117
        secondPassFsNum                  = 1;                                   // :1118
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1119
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1120
        ctrls.defaultFirstPassFs[1]      = kPfGi[15];                           // :1121
        ctrls.defaultSecondPassFs[0]     = kPfGi[0] + 2;                        // :1123
        ctrls.defaultSecondPassFs[1]     = kPfGi[15] + 2;                       // :1124
        ctrls.defaultFirstPassFsUv[0]    = ctrls.defaultFirstPassFs[0];         // :1125
        ctrls.defaultFirstPassFsUv[1]    = ctrls.defaultFirstPassFs[1];         // :1126
        ctrls.defaultFirstPassFsUv[2]    = -1;                                  // :1127
        ctrls.defaultSecondPassFsUv[0]   = -1;                                  // :1128
        ctrls.defaultSecondPassFsUv[1]   = -1;                                  // :1129
        ctrls.useReferenceCdefFs = isNotHighestLayer ? 0 : 1;                   // :1131
        ctrls.searchBestRefFs    = isBase ? 0 : 1;                              // :1132
        ctrls.subsamplingFactor  = 4;                                           // :1133
        ctrls.skipTh             = isBase ? 0 : 80;                             // :1134
        ctrls.uvFromY             = false;                                      // :1135
        ctrls.useQpStrength       = false;                                      // :1136
        break;
    case 8:
        // pf_set {0,15}
        // sf_set {0,2}
        ctrls.enabled                    = 1;                                   // :1141
        ctrls.firstPassFsNum             = 2;                                   // :1142
        secondPassFsNum                  = 1;                                   // :1143
        ctrls.defaultSecondPassFsNum     = (std::uint8_t)(ctrls.firstPassFsNum * secondPassFsNum);  // :1144
        ctrls.defaultFirstPassFs[0]      = kPfGi[0];                            // :1145
        ctrls.defaultFirstPassFs[1]      = kPfGi[15];                           // :1146
        ctrls.defaultSecondPassFs[0]     = kPfGi[0] + 2;                        // :1148
        ctrls.defaultSecondPassFs[1]     = kPfGi[15] + 2;                       // :1149
        ctrls.defaultFirstPassFsUv[0]    = -1;                                  // :1150
        ctrls.defaultFirstPassFsUv[1]    = -1;                                  // :1151
        ctrls.defaultFirstPassFsUv[2]    = -1;                                  // :1152
        ctrls.defaultSecondPassFsUv[0]   = -1;                                  // :1153
        ctrls.defaultSecondPassFsUv[1]   = -1;                                  // :1154
        ctrls.useReferenceCdefFs = isBase ? 0 : 1;                              // :1156
        ctrls.searchBestRefFs    = isBase ? 0 : 1;                              // :1157
        ctrls.subsamplingFactor  = 4;                                           // :1158
        ctrls.skipTh             = isBase ? 0 : 80;                             // :1159
        ctrls.uvFromY             = true;                                       // :1160
        ctrls.useQpStrength       = false;                                      // :1161
        break;
    case 9:
        // Primary-only: no secondary strength candidates
        ctrls.enabled                      = 1;                                 // :1166
        ctrls.firstPassFsNum               = 2;                                 // :1167
        secondPassFsNum                    = 0;                                 // :1168
        ctrls.defaultSecondPassFsNum       = 0;                                 // :1169
        ctrls.defaultFirstPassFs[0]        = kPfGi[0];                          // :1170
        ctrls.defaultFirstPassFs[1]        = kPfGi[15];                         // :1171
        ctrls.defaultFirstPassFsUv[0]      = -1;                                // :1172
        ctrls.defaultFirstPassFsUv[1]      = -1;                                // :1173
        ctrls.defaultFirstPassFsUv[2]      = -1;                                // :1174
        ctrls.defaultSecondPassFsUv[0]     = -1;                                // :1175
        ctrls.defaultSecondPassFsUv[1]     = -1;                                // :1176
        ctrls.useReferenceCdefFs = isBase ? 0 : 1;                              // :1178
        ctrls.searchBestRefFs    = isBase ? 0 : 1;                              // :1179
        ctrls.subsamplingFactor  = 4;                                           // :1180
        ctrls.skipTh             = isBase ? 0 : 80;                             // :1181
        ctrls.uvFromY             = true;                                       // :1182
        ctrls.useQpStrength       = false;                                      // :1183
        break;
    case 10:
        ctrls.enabled               = 1;                                        // :1187
        ctrls.useReferenceCdefFs    = 0;                                        // :1188
        ctrls.useQpStrength         = true;                                     // :1189
        ctrls.skipTh                = isBase ? 0 : 80;                          // :1190
        break;
    default:
        // The reference asserts (debug guard); the port keeps the historical
        // semantics of a no-op on unsupported levels (the caller is expected to
        // gate on 0..10). Named deviation.
        break;
    }
    // If chroma filters will be copied from luma, set chroma filters to -1 to avoid testing
    if (ctrls.uvFromY && !ctrls.useQpStrength) {                                // :1197
        int fsIdx;
        for (fsIdx = 0; fsIdx < ctrls.firstPassFsNum; fsIdx++) {                // :1199
            ctrls.defaultFirstPassFsUv[fsIdx] = -1;                             // :1200
        }
        for (fsIdx = 0; fsIdx < ctrls.defaultSecondPassFsNum; fsIdx++) {        // :1202
            ctrls.defaultSecondPassFsUv[fsIdx] = -1;                            // :1203
        }
    }
}

// update_cdef_filters_on_ref_info (md_config_process.c:685-777, verbatim).
void updateCdefFiltersOnRefInfo(CdefSearchCtrlsMd& ctrls, int sliceType,
                                bool refList1CountTry,
                                const RefObjectMd* refObjL0,
                                const RefObjectMd* refObjL1,
                                int& cdefLevel) {
    if (ctrls.useReferenceCdefFs) {                                              // :687
        if (sliceType != kIntraSlice) {                                         // :688
            uint8_t lowestSg  = kCdefTotalStrengths - 1;                        // :689
            uint8_t highestSg = 0;                                              // :690
            // Determine luma pred filter
            // Add filter from list0
            for (uint8_t fs = 0; fs < refObjL0->refCdefStrengthsNum; fs++) {     // :694
                if (refObjL0->refCdefStrengths[0][fs] < lowestSg) {
                    lowestSg = refObjL0->refCdefStrengths[0][fs];
                }
                if (refObjL0->refCdefStrengths[0][fs] > highestSg) {
                    highestSg = refObjL0->refCdefStrengths[0][fs];
                }
            }
            if (sliceType == kBSlice && refList1CountTry) {                     // :702
                // Add filter from list1
                for (uint8_t fs = 0; fs < refObjL1->refCdefStrengthsNum; fs++) { // :705
                    if (refObjL1->refCdefStrengths[0][fs] < lowestSg) {
                        lowestSg = refObjL1->refCdefStrengths[0][fs];
                    }
                    if (refObjL1->refCdefStrengths[0][fs] > highestSg) {
                        highestSg = refObjL1->refCdefStrengths[0][fs];
                    }
                }
            }
            int8_t midFilter                      = (int8_t)std::min(63, (lowestSg + highestSg) / 2);  // :714
            ctrls.predYF                          = (int8_t)midFilter;                                // :715
            ctrls.predUvF                         = 0;                                       // :716
            ctrls.firstPassFsNum                  = 0;                                       // :717
            ctrls.defaultSecondPassFsNum          = 0;                                       // :718
            // Set cdef to off if pred is.
            if ((ctrls.predYF == 0) && (ctrls.predUvF == 0)) {                                 // :720
                cdefLevel = 0;
            }
        }
    } else if (ctrls.searchBestRefFs) {                                                     // :724
        if (sliceType != kIntraSlice) {                                                      // :725
            ctrls.firstPassFsNum          = 1;                                              // :726
            ctrls.defaultSecondPassFsNum  = 0;                                              // :727

            // Add filter from list0, if not the same as the default
            if (refObjL0->refCdefStrengths[0][0] != ctrls.defaultFirstPassFs[0]) {           // :731
                ctrls.defaultFirstPassFs[1] = refObjL0->refCdefStrengths[0][0];              // :732
                (ctrls.firstPassFsNum)++;                                                    // :733
            }

            if (sliceType == kBSlice && refList1CountTry) {                                  // :736
                // Add filter from list1, if different from default filter and list0 filter
                if (refObjL1->refCdefStrengths[0][0] != ctrls.defaultFirstPassFs[0] &&
                    refObjL1->refCdefStrengths[0][0] != ctrls.defaultFirstPassFs[ctrls.firstPassFsNum - 1]) {  // :739
                    ctrls.defaultFirstPassFs[ctrls.firstPassFsNum] = refObjL1->refCdefStrengths[0][0];  // :742
                    (ctrls.firstPassFsNum)++;                                                // :744

                    // Chroma
                    if (refObjL0->refCdefStrengths[1][0] == ctrls.defaultFirstPassFsUv[0] &&  // :747
                        refObjL1->refCdefStrengths[1][0] == ctrls.defaultFirstPassFsUv[0]) {
                        ctrls.defaultFirstPassFsUv[0] = -1;                                  // :749
                        ctrls.defaultFirstPassFsUv[1] = -1;                                  // :750
                    }
                }
                // if list0/list1 filters are the same, skip CDEF search, and use the filter selected by the ref frames
                else if (ctrls.firstPassFsNum == 2 &&
                         refObjL0->refCdefStrengths[0][0] == refObjL1->refCdefStrengths[0][0]) {  // :754
                    ctrls.useReferenceCdefFs = 1;                                            // :756

                    ctrls.predYF  = (int8_t)refObjL0->refCdefStrengths[0][0];                         // :758
                    ctrls.predUvF = (int8_t)std::min(
                        63, std::max(0, (refObjL0->refCdefStrengths[1][0] + refObjL1->refCdefStrengths[1][0]) / 2));  // :759
                    ctrls.firstPassFsNum          = 0;                                       // :761
                    ctrls.defaultSecondPassFsNum = 0;                                       // :762
                }
            }
            // Chroma
            else if (refObjL0->refCdefStrengths[1][0] == ctrls.defaultFirstPassFsUv[0]) {     // :766
                ctrls.defaultFirstPassFsUv[0] = -1;                                          // :767
                ctrls.defaultFirstPassFsUv[1] = -1;                                          // :768
            }

            // Set cdef to off if pred luma is.
            if (ctrls.firstPassFsNum == 1) {                                                 // :772
                cdefLevel = 0;
            }
        }
    }
}

// me_based_cdef_skip (md_config_process.c:785-839, verbatim).
bool meBasedCdefSkip(int sliceType, std::uint8_t inRes, bool hierarchicalLevels,
                     std::uint8_t temporalLayerIndex, bool isBoosted, bool isLeaf,
                     const CdefReconCtrlsMd& reconCtrls,
                     const std::uint32_t* rcMeDistortion, std::uint16_t b64TotalCount,
                     int totRefFrameTypes, const std::int8_t* refFrameTypeArr,
                     RefObjResolver resolveRefObj) {
    if (sliceType == kIntraSlice) {                                             // :786
        return false;
    }

    const uint8_t inResU8 = inRes;                                               // :790
    // For flat, mult should be based on update_type since all pics are temporal layer 0
    const int mult = hierarchicalLevels ? (temporalLayerIndex + 1)  // :792
            : isBoosted ? 1
            : isLeaf ? 3
                          : 2;
    const uint32_t useZeroStrengthTh =
        kDisableCdefTh[reconCtrls.zeroFilterStrengthLvl][inResU8] * mult;       // :796-:797
    if (!useZeroStrengthTh) {                                                    // :798
        return false;
    }

    uint32_t totalMeSad = 0;                                                     // :802
    for (uint16_t b64Index = 0; b64Index < b64TotalCount; ++b64Index) {          // :803
        totalMeSad += rcMeDistortion[b64Index];
    }
    const uint32_t averageMeSad = totalMeSad / b64TotalCount;                    // :806

    const uint16_t prevCdefDistTh = reconCtrls.prevCdefDistTh;                   // :808
    int32_t prevCdefDist = 0;                                                    // :809
    if (prevCdefDistTh) {                                                        // :810
        int32_t totRefs = 0;                                                     // :811
        for (uint32_t refIt = 0; refIt < (uint32_t)totRefFrameTypes; ++refIt) {   // :812
            std::int8_t refPair = refFrameTypeArr[refIt];                        // :813
            MvReferenceFrame rf[2];
            av1SetRefFrame(rf, refPair);                                         // :815

            if (rf[1] == kNoneFrame) {                                           // :817
                uint8_t listIdx = getListIdx(rf[0]);                             // :818
                uint8_t refIdx = getRefFrameIdx(rf[0]);                          // :819
                const RefObjectMd* refObj = resolveRefObj(listIdx, refIdx);      // :820

                if (refObj != NULL && refObj->cdefDistDev >= 0 && refObj->tmpLayerIdx <= temporalLayerIndex) {  // :822
                    prevCdefDist += refObj->cdefDistDev;                         // :823
                    totRefs++;                                                   // :824
                }
            }
        }
        if (totRefs) {                                                           // :828
            prevCdefDist /= totRefs;
        }
    }

    if (!prevCdefDistTh || (prevCdefDist < (prevCdefDistTh * mult))) {            // :833
        if (averageMeSad < useZeroStrengthTh) {                                  // :834
            return true;
        }
    }
    return false;                                                                // :838
}

// generate_ibc_data (md_config_process.c:589-621, verbatim). The l5 twins
// carry the Yv12BufferConfig struct as the picture (named deviation: raw pic).
void generateIbcData(const std::uint8_t* pic, int picWidth, int picHeight, int stride,
                     int maxBlockSizeHash, bool picDisallow4x4,
                     std::uint16_t maxCandPerBucket,
                     std::uint32_t* blockHashValues[2],
                     motion::HashTable* hashTable) {
    // :597
    motion::hashTableCreate(hashTable);                                     // :599
    motion::generateBlock2x2HashValue(pic, picWidth, picHeight, stride, blockHashValues[0]);  // :602
    uint8_t       srcIdx     = 0;                                            // :603
    const uint8_t maxSbSize  = (uint8_t)maxBlockSizeHash;                    // :604
    for (int size = 4; size <= maxSbSize; size <<= 1, srcIdx = !srcIdx) {     // :605
        const uint8_t dstIdx = !srcIdx;                                      // :606
        motion::generateBlockHashValue(picWidth, picHeight, size, blockHashValues[srcIdx], blockHashValues[dstIdx]);  // :607
        if (size != 4 || !picDisallow4x4) {                                  // :608                                  // :608
            motion::hashWalkAddToHashMap(picWidth, picHeight, size, blockHashValues[dstIdx],
                                         [&](int x, int y, std::uint32_t hashValue1, std::uint32_t hashValue2) -> bool {
                                             motion::BlockHash bh;
                                             bh.x = (std::int16_t)x;
                                             bh.y = (std::int16_t)y;
                                             bh.hashValue2 = hashValue2;
                                             motion::hashTableAddToTable(hashTable, hashValue1, bh, maxCandPerBucket);
                                             return true;
                                         });                                                          // :609
        }
    }
}

// mdc_init_qp_update (md_config_process.c:334-346, verbatim).
void mdcInitQpUpdate(int& intraCodedArea, int& skipCodedArea, int& hpCodedArea, int& avgCntZeromv,
                     bool enableQuantMatrix, bool usingQmatrix, std::uint8_t tune,
                     std::int32_t minQmLevel, std::int32_t maxQmLevel,
                     std::int32_t minChromaQmLevel, std::int32_t maxChromaQmLevel,
                     std::int32_t baseQIdx, std::int32_t deltaQAcU, std::int32_t deltaQAcV,
                     QmInitOut& qmOut,
                     void (*setGlobalMotionField)(),
                     void (*initFrameRateTables)()) {
    intraCodedArea = 0;                                                          // :335
    skipCodedArea  = 0;                                                          // :336
    hpCodedArea    = 0;                                                          // :337
    avgCntZeromv   = 0;                                                          // :338
    // TODO: do we need to update the GM fields?
    setGlobalMotionField();                                                       // :340

    qmInit(enableQuantMatrix, usingQmatrix, tune, minQmLevel, maxQmLevel,
           minChromaQmLevel, maxChromaQmLevel, baseQIdx, deltaQAcU, deltaQAcV, qmOut);  // :342

    // Initialize the frame rate estimation tables
    initFrameRateTables();                                                        // :345
}

// set_cdef_recon_controls (enc_mode_config.c:1208-:1238, verbatim).
// The reference's default arm is assert(0) (debug guard) - dropped here,
// named deviation. The struct is lean-carried; the reference fields are
// not declared on the reference struct.
void setCdefReconCtrls(CdefReconCtrlsMd& ctrls, std::uint8_t cdefReconLevel) {
    switch (cdefReconLevel) {
    case 0:  // OFF
        ctrls.zeroFsCostBias = 0;
        ctrls.zeroFilterStrengthLvl = 0;
        ctrls.prevCdefDistTh = 0;
        break;
    case 1:
        ctrls.zeroFsCostBias = 61;
        ctrls.zeroFilterStrengthLvl = 2;
        ctrls.prevCdefDistTh = 10;
        break;
    case 2:
        ctrls.zeroFsCostBias = 61;
        ctrls.zeroFilterStrengthLvl = 3;
        ctrls.prevCdefDistTh = 10;
        break;
    case 3:  // old level 4
        ctrls.zeroFsCostBias = 60;
        ctrls.zeroFilterStrengthLvl = 3;
        ctrls.prevCdefDistTh = 10;
        break;
    case 4:  // old level 5
        ctrls.zeroFsCostBias = 58;
        ctrls.zeroFilterStrengthLvl = 3;
        ctrls.prevCdefDistTh = 10;
        break;
    default:
        // The reference asserts (debug guard); the port keeps the
        // historical semantics of a no-op on unsupported levels (the
        // caller is expected to gate on 0..4). Named deviation.
        break;
    }
}

// ---------------------------------------------------------------------------
// l16_rdo partition family (product_coding_loop.c pd0/lpd1 slices).
// The recursive partition-tree search over the lean carriers; the walls
// (partition_rate_cost / init_block_data / encode_block / the neighbor-NA
// write / update_mi_map) travel through the PartWalls function table. All
// bodies are verbatim transcriptions; the subsize_lookup, from_shape_to_part,
// from_part_to_shape, ns_blk_offset_md, num_ns_per_shape and the square-index
// helper come from the ported tables in md_config.h.
// ----------------------------------------------------------------------------

namespace {

// get_sqr_bsize_idx (common_utils.h:194-204): square-bsize index 0..5.
inline int getSqrBsizeIdx(BlockSize bsize) {
    switch (bsize) {
    case BLOCK_4X4: return 0;
    case BLOCK_8X8: return 1;
    case BLOCK_16X16: return 2;
    case BLOCK_32X32: return 3;
    case BLOCK_64X64: return 4;
    case BLOCK_128X128: return 5;
    default: return 6;  // SQR_BLOCK_SIZES
    }
}

// svt_aom_subsize_lookup (common_utils.c:313-336, verbatim, square-only
// window - BLOCK_INVALID = 255 for non-representable entries).
constexpr int kInvalidBlockSize = 255;  // definitions.h:907
constexpr BlockSize kSubsizeLookup[10][6] = {
    {BLOCK_4X4, BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64, BLOCK_128X128},  // NONE
    {static_cast<BlockSize>(kInvalidBlockSize), BLOCK_8X4, BLOCK_16X8, BLOCK_32X16, BLOCK_64X32, BLOCK_128X64},  // HORZ
    {static_cast<BlockSize>(kInvalidBlockSize), BLOCK_4X8, BLOCK_8X16, BLOCK_16X32, BLOCK_32X64, BLOCK_64X128},  // VERT
    {static_cast<BlockSize>(kInvalidBlockSize), BLOCK_4X4, BLOCK_8X8, BLOCK_16X16, BLOCK_32X32, BLOCK_64X64},  // SPLIT
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_16X8, BLOCK_32X16, BLOCK_64X32, BLOCK_128X64},  // HORZ_A
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_16X8, BLOCK_32X16, BLOCK_64X32, BLOCK_128X64},  // HORZ_B
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_8X16, BLOCK_16X32, BLOCK_32X64, BLOCK_64X128},  // VERT_A
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_8X16, BLOCK_16X32, BLOCK_32X64, BLOCK_64X128},  // VERT_B
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_16X4, BLOCK_32X8, BLOCK_64X16, static_cast<BlockSize>(kInvalidBlockSize)},  // HORZ_4
    {static_cast<BlockSize>(kInvalidBlockSize), static_cast<BlockSize>(kInvalidBlockSize), BLOCK_4X16, BLOCK_8X32, BLOCK_16X64, static_cast<BlockSize>(kInvalidBlockSize)},  // VERT_4
};
constexpr int kSquareBlockSizes = 6;

inline BlockSize getPartitionSubsize(BlockSize bsize, PartitionType partition) {
     if (static_cast<int>(partition) == 255 /* PARTITION_INVALID */) return static_cast<BlockSize>(kInvalidBlockSize);
    const int sqrIdx = getSqrBsizeIdx(bsize);
    return sqrIdx >= kSquareBlockSizes ? static_cast<BlockSize>(kInvalidBlockSize)
                                       : kSubsizeLookup[static_cast<int>(partition)][sqrIdx];
}

// tx_depth_to_tx_size (common_utils.c:95-114, verbatim). The lpd1 txfm arm
// needs it; the landed l16 twin is a file-local static in rd_cost.cpp/
// md_shells.cpp, so the port carries a file-local copy (the landed-l16
// duplication precedent).
constexpr std::int32_t kTxDepthToTxSize[3][BLOCK_SIZES_ALL] = {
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

inline std::int32_t txDepthToTxSizeL16(std::uint8_t txDepth, BlockSize bsize) {
    if (txDepth > 2) txDepth = 2;
    return kTxDepthToTxSize[txDepth][bsize];
}

}  // namespace

// partition_mi_offset (common_utils.h:239-266, verbatim).
BlockSize partitionMiOffset(BlockSize bsize, PartShape shape, unsigned int nsi, int* miRow, int* miCol) {
    const int hbs = miSizeWide[bsize] >> 1;
    const int quarterStep = miSizeWide[bsize] >> 2;
    PartitionType subBsizePart = static_cast<PartitionType>(255);  // PARTITION_INVALID
    switch (shape) {
    case PART_N:
        return bsize;
    case PART_H:
        if (nsi) *miRow += hbs;
        subBsizePart = PARTITION_HORZ;
        break;
    case PART_V:
        if (nsi) *miCol += hbs;
        subBsizePart = PARTITION_VERT;
        break;
    case PART_HA:
        if (nsi) {
            *miCol += (nsi == 1) ? hbs : 0;
            *miRow += (nsi == 1) ? 0 : hbs;
        }
        subBsizePart = (nsi < 2) ? PARTITION_SPLIT : PARTITION_HORZ_A;
        break;
    case PART_HB:
        if (nsi) {
            *miCol += (nsi == 1) ? 0 : hbs;
            *miRow += hbs;
        }
        subBsizePart = (nsi == 0) ? PARTITION_HORZ_B : PARTITION_SPLIT;
        break;
    case PART_VA:
        if (nsi) {
            *miCol += (nsi == 1) ? 0 : hbs;
            *miRow += (nsi == 1) ? hbs : 0;
        }
        subBsizePart = (nsi < 2) ? PARTITION_SPLIT : PARTITION_VERT_A;
        break;
    case PART_VB:
        if (nsi) {
            *miCol += hbs;
            *miRow += (nsi == 1) ? 0 : hbs;
        }
        subBsizePart = (nsi == 0) ? PARTITION_VERT_B : PARTITION_SPLIT;
        break;
    case PART_H4:
        *miRow += nsi * quarterStep;
        subBsizePart = PARTITION_HORZ_4;
        break;
    case PART_V4:
        *miCol += nsi * quarterStep;
        subBsizePart = PARTITION_VERT_4;
        break;
    case PART_S:
        *miCol += (nsi & 1) * hbs;
        *miRow += (nsi >> 1) * hbs;
        subBsizePart = PARTITION_SPLIT;
        break;
    default:
        return static_cast<BlockSize>(kInvalidBlockSize);
    }
    return getPartitionSubsize(bsize, subBsizePart);
}

// test_split_partition_pd0 (product_coding_loop.c:10351-:10445, verbatim).
bool testSplitPartitionPd0(PartCtx* ctx, PartScan* mds, PartPoint* pcTree, int miRow, int miCol,
                            const PartWalls* walls) {
    const int miRows = ctx->miRows;
    const int miCols = ctx->miCols;
    // if block fully outside pic, don't process
    if (miRow >= miRows || miCol >= miCols) {
        return false;
    }

    const std::uint32_t fullLambda = ctx->fullSbLambdaMd[0];  // EB_8_BIT_MD = 0
    std::int64_t aboveSplitRate = (ctx->allintra && ctx->pd0Level == 6)
        ? 0
        : walls->partitionRateCost(walls->user, pcTree->bsize, miRow, miCol,
                                    miRows, miCols, ctx->mdRateEstCtx,
                                    PARTITION_SPLIT, 0, 0);
    // If not using accurate partition rate, bias against splitting
    if (!ctx->useAccuratePartCtx) {
        aboveSplitRate *= 2;
    }
    std::int64_t splitCost = RDCOST(fullLambda, aboveSplitRate, 0);

    bool lastQuadValid = true;
    const int miStep = miSizeWide[pcTree->bsize] / 2;
    for (int i = 0; i < kSubPartitionsSplit; ++i) {
        const int xIdx = (i & 1) * miStep;
        const int yIdx = (i >> 1) * miStep;
        // if block fully outside pic, don't process
        if (miRow + yIdx >= miRows || miCol + xIdx >= miCols) {
            lastQuadValid = false;
            continue;
        }

        // Check current depth cost; if larger than parent, exit early
        if (!ctx->allintra || ctx->pd0Level < 6) {
            if (pcTree->rdcValid) {
                const std::uint32_t th = (i == 0)
                    ? (ctx->splitCostTh == 0 ? 1000 : ctx->splitCostTh)
                    : (ctx->earlyExitTh == 0 ? 1000 : ctx->earlyExitTh);
                if ((pcTree->rdcRdCost * th * ctx->parentCostBias) <= (splitCost * 1000 * 1000)) {
                    return false;
                }
            }
        }
        const bool validSplitPartition = pickPartitionPd0(ctx, mds->split[i], pcTree->split[i],
                                                          miRow + yIdx, miCol + xIdx, walls);
        if (!validSplitPartition) {
            // If split is invalid, then exit (all split quadrants must be valid)
            return false;
        }
        splitCost += pcTree->split[i]->rdcRdCost;
    }

    // Only get here if all partitions are valid (and/or out of bounds).
    PartPoint* arrayUpdatePart = pcTree;
    if (pcTree->rdcValid && (ctx->parentCostBias * pcTree->rdcRdCost <= splitCost * 1000)) {
        pcTree->rdcValid = 1;
    } else {
        pcTree->rdcRdCost = splitCost;
        pcTree->rdcValid = 1;
        pcTree->partition = PARTITION_SPLIT;
        arrayUpdatePart = lastQuadValid ? pcTree->split[3] : nullptr;
    }

    // When current depth is selected, this array update is for the 3rd quadrant
    // (which is not updated in svt_aom_pick_partition to avoid redundant copies).
    if (arrayUpdatePart && arrayUpdatePart->partition != PARTITION_SPLIT) {
        const PartShape shape = kFromPartToShape[arrayUpdatePart->partition];
        walls->updateNeighborArraysPd0(walls->user, ctx, arrayUpdatePart, shape);
    }

    return true;
}

// svt_aom_pick_partition_pd0 (product_coding_loop.c:10447-:10500, verbatim).
bool pickPartitionPd0(PartCtx* ctx, PartScan* mds, PartPoint* pcTree, int miRow, int miCol,
                       const PartWalls* walls) {
    pcTree->miRow = miRow;
    pcTree->miCol = miCol;
    pcTree->rdcValid = 0;
    // Neighbour partition array is not updated in PD0, so set neighbour info to invalid.
    pcTree->leftPartCtx = 0;
    pcTree->abovePartCtx = 0;

    // Check that shape is valid, and adjust tested blocks so only valid blocks are tested
    // LPD0 assumes one block per shape
    if (mds->totShapes) {
        const PartShape shape = mds->shapes[0];
        const int miRows = ctx->miRows;
        const int miCols = ctx->miCols;
        const int hbs = miSizeWide[mds->bsize] >> 1;
        const bool hasRows = miRow + hbs < miRows;
        const bool hasCols = miCol + hbs < miCols;
        if ((!hasRows && !hasCols) || (!hasCols && shape != PART_V) || (!hasRows && shape != PART_H)) {
            mds->totShapes = 0;
        }
    }

    if (mds->totShapes) {
        const PartShape shape = mds->shapes[0];
        const std::uint32_t blkIdxMds = mds->mdsIdx + kNsBlkOffsetMd[shape];

        pcTree->blockData[shape][0] = ctx->blkPtr = &ctx->mdBlkArrNsq[blkIdxMds];

        walls->initBlock(walls->user, ctx, miRow, miCol, shape, blkIdxMds);
        walls->encodeBlockPd0(walls->user, ctx);
        pcTree->testedBlk[shape][0] = 1;

        pcTree->rdcRdCost = pcTree->blockData[shape][0]->cost;
        pcTree->rdcValid = 1;
        pcTree->partition = kFromShapeToPart[shape];
    }

    if (mds->splitFlag) {
        const bool validPart = testSplitPartitionPd0(ctx, mds, pcTree, miRow, miCol, walls);
        if (!validPart && pcTree->rdcValid) {
            const PartShape shape = kFromPartToShape[pcTree->partition];
            walls->updateNeighborArraysPd0(walls->user, ctx, pcTree, shape);
        }
    } else if (pcTree->rdcValid && mds->index < 3) {
        const PartShape shape = kFromPartToShape[pcTree->partition];
        walls->updateNeighborArraysPd0(walls->user, ctx, pcTree, shape);
    }

    return pcTree->rdcValid;
}

// test_split_partition_lpd1 (product_coding_loop.c:10502-:10525, verbatim).
void testSplitPartitionLdp1(PartCtx* ctx, PartScan* mds, PartPoint* pcTree, int miRow, int miCol,
                             const PartWalls* walls) {
    const int miRows = ctx->miRows;
    const int miCols = ctx->miCols;
    const int miStep = miSizeWide[pcTree->bsize] / 2;
    for (int i = 0; i < kSubPartitionsSplit; ++i) {
        const int xIdx = (i & 1) * miStep;
        const int yIdx = (i >> 1) * miStep;

        // if block fully outside pic, don't process
        if (miRow + yIdx >= miRows || miCol + xIdx >= miCols) {
            continue;
        }
        pickPartitionLdp1(ctx, mds->split[i], pcTree->split[i], miRow + yIdx, miCol + xIdx, walls);
    }
    pcTree->partition = PARTITION_SPLIT;
}

// svt_aom_pick_partition_lpd1 (product_coding_loop.c:10529-:10631, verbatim).
void pickPartitionLdp1(PartCtx* ctx, PartScan* mds, PartPoint* pcTree, int miRow, int miCol,
                        const PartWalls* walls) {
    pcTree->miRow = miRow;
    pcTree->miCol = miCol;
    pcTree->rdcValid = 0;

    // Check that shape is valid, and adjust tested blocks so only valid blocks are tested.
    // LPD1 assumes one block per shape
    if (mds->totShapes) {
        const PartShape shape = mds->shapes[0];
        const int miRows = ctx->miRows;
        const int miCols = ctx->miCols;
        const int hbs = miSizeWide[mds->bsize] >> 1;
        const bool hasRows = miRow + hbs < miRows;
        const bool hasCols = miCol + hbs < miCols;
        if ((!hasRows && !hasCols) || (!hasCols && shape != PART_V) || (!hasRows && shape != PART_H)) {
            mds->totShapes = 0;
        }
    }

    // Test current depth if flagged to be tested
    if (mds->totShapes) {
        // LPD1 does not support NSQ shapes, except for H/V at the picture boundaries. In all cases,
        // only a single block would be tested (either SQ, or the first block in the H/V shape
        // which is allowed in the picture).
        const PartShape shape = mds->shapes[0];
        const std::uint32_t blkIdxMds = mds->mdsIdx + kNsBlkOffsetMd[shape];

        // Get the blk_geom and blk_ptr for the current block within the shape being tested
        pcTree->blockData[shape][0] = ctx->blkPtr = &ctx->mdBlkArrNsq[blkIdxMds];

        // LPD1 assumes a fixed partition structure, so partition neighbour arrays are
        // not updated, and the neighbour arrays will not be accessed.
        walls->initBlock(walls->user, ctx, miRow, miCol, shape, blkIdxMds);

        // Encode the block
        walls->encodeBlockLightPd1(walls->user, ctx);
        pcTree->testedBlk[shape][0] = 1;

        // LPD1 uses a fixed partition structure, so no need to update cost
        pcTree->partition = kFromShapeToPart[shape];

        // The current block is the last at a given d1 level (b/c fixed partition); update d2 info
        // Always update the partition context array because may be needed for other SBs
        // which have NSQ or multiple depths enabled
        walls->neighborArrayWritePu(walls->user, ctx,
                                    reinterpret_cast<const std::uint8_t*>(
                                        &kPartitionContextLookup[ctx->blkGeomBsize].above),
                                    ctx->blkOrgX, ctx->blkOrgY,
                                    ctx->blkGeomBwidth, ctx->blkGeomBheight,
                                    kNeighborArrayTopMask);
        walls->neighborArrayWritePu(walls->user, ctx,
                                    reinterpret_cast<const std::uint8_t*>(
                                        &kPartitionContextLookup[ctx->blkGeomBsize].left),
                                    ctx->blkOrgX, ctx->blkOrgY,
                                    ctx->blkGeomBwidth, ctx->blkGeomBheight,
                                    kNeighborArrayLeftMask);

        // If TXS enabled at picture level, there are necessary context updates
        if (ctx->txMode == 2) {  // TX_MODE_SELECT
            std::uint8_t txSize = static_cast<std::uint8_t>(
                txDepthToTxSizeL16(ctx->blkPtr->txDepth, ctx->blkGeomBsize));
            std::uint8_t bw = static_cast<std::uint8_t>(txSizeWideL16[txSize]);
            std::uint8_t bh = static_cast<std::uint8_t>(txSizeHighL16[txSize]);

            walls->neighborArrayWritePu(walls->user, ctx, &bw, ctx->blkOrgX, ctx->blkOrgY,
                                        ctx->blkGeomBwidth, ctx->blkGeomBheight,
                                        kNeighborArrayTopMask);
            walls->neighborArrayWritePu(walls->user, ctx, &bh, ctx->blkOrgX, ctx->blkOrgY,
                                        ctx->blkGeomBwidth, ctx->blkGeomBheight,
                                        kNeighborArrayLeftMask);
        }

        // Define temp mi_row/col to prevent overwriting the variables, which are forwarded
        // when splitting the partition
        int tempMiRow = miRow;
        int tempMiCol = miCol;
        BlockSize subBsize = partitionMiOffset(pcTree->bsize, shape, 0 /*nsi*/, &tempMiRow, &tempMiCol);
        walls->updateMiMap(walls->user, ctx, pcTree->partition, subBsize, tempMiRow, tempMiCol);
    }

    // ready for next depth
    if (mds->splitFlag) {
        testSplitPartitionLdp1(ctx, mds, pcTree, miRow, miCol, walls);
    }
}

}  // namespace l16_rdo
