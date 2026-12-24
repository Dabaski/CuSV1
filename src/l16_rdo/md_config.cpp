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

}  // namespace l16_rdo
