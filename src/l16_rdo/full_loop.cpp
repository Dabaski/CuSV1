#include "full_loop.h"
#include "md_slices.h"  // isLosslessSegment (md_slices.h:166-167)

namespace l16_rdo {

// aom_av1_get_adjusted_tx_size (full_loop.c:1238-1251): verbatim.
int aomGetAdjustedTxSize(int txSize) {
    switch (txSize) {
    case kTx64x64:
    case kTx64x32:
    case kTx32x64:
        return kTx32x32;
    case kTx64x16:
        return kTx32x16;
    case kTx16x64:
        return kTx16x32;
    default:
        return txSize;
    }
}

// set_dc_sign (entropy_coding.h:86-92): carried (l16_rdo cannot link
// l7_entropy; the landed l7 twin is file-local).
static void setDcSign(std::int32_t* culLevel, std::int32_t dcVal) {
    if (dcVal < 0) {
        *culLevel |= 1 << 6;  // COEFF_CONTEXT_BITS (cabac_context_model.h)
    } else if (dcVal > 0) {
        *culLevel += 2 << 6;
    }
}

// svt_av1_compute_cul_level_c (full_loop.c:1355-1373): verbatim. COEFF_
// CONTEXT_MASK = (1 << 6) - 1 (cabac_context_model.h).
std::uint8_t computeCulLevel(const std::int16_t* scan, const std::int32_t* quantCoeff, std::uint16_t* eob) {
    std::int32_t culLevel = 0;
    for (std::int32_t c = 0; c < *eob; ++c) {
        const std::int16_t pos = scan[c];
        const std::int32_t v = quantCoeff[pos];
        const std::int32_t level = v < 0 ? -v : v;  // ABS
        culLevel += level;
        // Early exit the loop if cul_level reaches COEFF_CONTEXT_MASK
        if (culLevel >= 63) {
            break;
        }
    }

    culLevel = culLevel < 63 ? culLevel : 63;  // AOMMIN(COEFF_CONTEXT_MASK, cul_level)
    // DC value
    setDcSign(&culLevel, quantCoeff[0]);
    return (std::uint8_t)culLevel;
}

// ec_shave_est_zero_rate_save (full_loop.c:1377-1383): verbatim.
std::int32_t ecShaveEstZeroRateSave(std::int32_t refLevel, std::int32_t bitCost) {
    std::int32_t save = ((refLevel > 3) + (refLevel > 6) + (refLevel > 9) + (refLevel > 12)) * bitCost;
    if (refLevel > 14) {
        save += getGolombCost(refLevel);
    }
    return save;
}

// shave_coeff (full_loop.c:1385-1517): verbatim. TranLow = int32_t
// (definitions.h:986), so the casts are identities; RDDIV_BITS 7 and
// AV1_PROB_COST_SHIFT 9 ride the rate_est.h defines.
std::uint16_t shaveCoeff(std::int32_t* quantBuf, std::int32_t* reconBuf, const std::int32_t* tcoeff,
                         std::uint16_t eob, int txSize, int txType, std::uint32_t lambda,
                         const CoeffShavingCtrls& ctrls) {
    const std::int16_t* const scan = getScanOrder(txSize, txType).scan;
    const int levelTh = ctrls.levelThreshold;
    const int gapTh = ctrls.zeroGapThreshold;
    int updatedEob = (int)eob;
    int prevNzScanIdx = updatedEob - 2;

    // Phase 1: trailing coeff zeroing by zero-gap criterion.
    while (updatedEob > 1) {
        const int lastScanIdx = updatedEob - 1;
        const int lastPos = scan[lastScanIdx];
        const std::int32_t val = quantBuf[lastPos];
        const std::int32_t absVal = (val < 0) ? -val : val;

        // Current trailing coeff is not eligible for shaving.
        // Since phase 2 obeys the same level-threshold rule, we are done.
        if (absVal > levelTh) {
            return (std::uint16_t)updatedEob;
        }

        while (prevNzScanIdx >= 0) {
            const int pos = scan[prevNzScanIdx];
            if (quantBuf[pos] != 0) {
                break;
            }
            --prevNzScanIdx;
        }

        if (prevNzScanIdx < 0) {
            break;
        }

        const int gap = lastScanIdx - prevNzScanIdx - 1;
        if (gap < gapTh) {
            break;
        }

        quantBuf[lastPos] = 0;
        reconBuf[lastPos] = 0;

        updatedEob = prevNzScanIdx + 1;
        --prevNzScanIdx;
    }

    // Nothing more to do if RD shaving is disabled or no trailing coeff remains.
    if (ctrls.rdZeroStrength <= 0 || updatedEob <= 1) {
        return (std::uint16_t)updatedEob;
    }

    const int shift = av1GetTxScaleTab[txSize];
    const std::int32_t bitCost = av1_cost_literal(1);
    const std::int64_t rdRateScale = (std::int64_t)ctrls.rdZeroStrength;

    // Fast path: only |level| == 1 is eligible.
    if (levelTh == 1) {
        while (updatedEob > 1) {
            const int lastScanIdx = updatedEob - 1;
            const int lastPos = scan[lastScanIdx];
            const std::int32_t val = quantBuf[lastPos];
            const std::int32_t absVal = (val >= 0) ? val : -val;

            if (absVal > 1) {
                break;
            }

            const std::int64_t distCur = getCoeffDist(tcoeff[lastPos], reconBuf[lastPos], shift);
            const std::int64_t distNew = getCoeffDist(tcoeff[lastPos], 0, shift);

            // For |level| == 1, ec_shave_est_zero_rate_save() contributes 0.
            const std::int64_t rateSave = (std::int64_t)bitCost * rdRateScale;

            const std::int64_t distTerm = (distNew - distCur) * ((std::int64_t)1 << RDDIV_BITS);
            const std::int64_t rateTerm = ROUND_POWER_OF_TWO(rateSave * lambda, AV1_PROB_COST_SHIFT);
            if (distTerm >= rateTerm) {
                break;
            }

            quantBuf[lastPos] = 0;
            reconBuf[lastPos] = 0;

            int nextEob = lastScanIdx;
            while (nextEob > 0 && quantBuf[scan[nextEob - 1]] == 0) {
                --nextEob;
            }
            updatedEob = nextEob;
        }

        return (std::uint16_t)updatedEob;
    }

    // Generic phase 2 for level_threshold > 1.
    while (updatedEob > 1) {
        const int lastScanIdx = updatedEob - 1;
        const int lastPos = scan[lastScanIdx];
        const std::int32_t val = quantBuf[lastPos];
        const std::int32_t absVal = (val >= 0) ? val : -val;

        if (absVal > levelTh) {
            break;
        }

        const std::int64_t rateSave =
            (std::int64_t)(ecShaveEstZeroRateSave(absVal, bitCost) + bitCost) * rdRateScale;

        const std::int64_t distCur = getCoeffDist(tcoeff[lastPos], reconBuf[lastPos], shift);
        const std::int64_t distNew = getCoeffDist(tcoeff[lastPos], 0, shift);

        const std::int64_t distTerm = (distNew - distCur) * ((std::int64_t)1 << RDDIV_BITS);
        const std::int64_t rateTerm = ROUND_POWER_OF_TWO(rateSave * lambda, AV1_PROB_COST_SHIFT);
        if (distTerm >= rateTerm) {
            break;
        }

        quantBuf[lastPos] = 0;
        reconBuf[lastPos] = 0;

        int nextEob = lastScanIdx;
        while (nextEob > 0 && quantBuf[scan[nextEob - 1]] == 0) {
            --nextEob;
        }
        updatedEob = nextEob;
    }

    return (std::uint16_t)updatedEob;
}

// skip_chroma_rate_est (full_loop.c:1793-1820): verbatim.
bool skipChromaRateEst(int coeffRateEstLvl, const SkipChromaEobView& eob, int componentType,
                       std::uint32_t txWidthUv, std::uint32_t txHeightUv, std::uint64_t* cbCoeffBits,
                       std::uint64_t* crCoeffBits) {
    // lvl=1 always uses full estimation; lvl=0 and lvl>=2 use approximation
    if (!(coeffRateEstLvl >= 2 || coeffRateEstLvl == 0)) {
        return false;
    }
    const std::uint64_t th = ((std::uint64_t)txWidthUv * txHeightUv) >> 6;
    if (componentType == kComponentChroma || componentType == kComponentChromaCb) {
        if (eob.u < th) {
            *cbCoeffBits = eob.u ? (3000 + (std::uint64_t)eob.u * 500) : 0;
        } else if (coeffRateEstLvl == 0) {
            *cbCoeffBits = eob.u ? (1500 + (std::uint64_t)eob.u * 50) : 0;
        } else {
            return false;
        }
    }
    if (componentType == kComponentChroma || componentType == kComponentChromaCr) {
        if (eob.v < th) {
            *crCoeffBits = eob.v ? (3000 + (std::uint64_t)eob.v * 500) : 0;
        } else if (coeffRateEstLvl == 0) {
            *crCoeffBits = eob.v ? (1500 + (std::uint64_t)eob.v * 50) : 0;
        } else {
            return false;
        }
    }
    return true;
}

// svt_aom_do_md_recon (full_loop.c:2544-2567): verbatim; the walls thread
// as scalars (pd_pass is the PdPass enum, PD_PASS_1 = 1).
std::uint8_t doMdRecon(bool skipIntra, bool isRef, bool dlfEnabled, unsigned pdPass, bool bypassEncdec,
                       bool interIntraEnabled, bool cdefEnabled, bool useQpStrength, bool useReferenceCdefFs,
                       bool restorationEnabled, bool computePsnr, bool computeSsim, bool reconEnabled) {
    const std::uint8_t encdecBypass = (bypassEncdec && (pdPass == 1)) ? 1 : 0;  // if enc dec is bypassed MD has to produce the final recon
    const std::uint8_t needMdRecForIntraPred = (!skipIntra || interIntraEnabled) ? 1 : 0;  // for intra prediction of current frame
    const std::uint8_t needMdRecForRef = ((isRef || reconEnabled) && encdecBypass) ? 1 : 0;  // for inter prediction of future frame or if recon is being output
    const std::uint8_t needMdRecForDlfSearch = dlfEnabled ? 1 : 0;  // for DLF levels
    const std::uint8_t needMdRecForCdefSearch =
        (cdefEnabled && !useQpStrength && !useReferenceCdefFs) ? 1 : 0;  // CDEF search levels needing the recon samples
    const std::uint8_t needMdRecForRestorationSearch = restorationEnabled ? 1 : 0;  // any resoration search level
    const std::uint8_t needMdRecForQuality =
        ((computePsnr || computeSsim) && (pdPass == 1)) ? 1 : 0;  // stat report needs recon samples for metrics
    std::uint8_t doRecon;
    if (needMdRecForIntraPred || needMdRecForRef || needMdRecForDlfSearch || needMdRecForCdefSearch ||
        needMdRecForRestorationSearch || needMdRecForQuality) {
        doRecon = 1;
    } else {
        doRecon = 0;
    }

    return doRecon;
}

// ---------------------------------------------------------------------------
// The quantize facade family (full_loop.c:31-83, :85-136, :222-284,
// :139-221, :462-595). clamp64 (utility.h) inlines; AOM_QM_BITS 5.
// ---------------------------------------------------------------------------

// av1_get_max_eob (inv_transforms.h:129-137): verbatim; tx_size_2d
// (coefficients.h:44-46).
std::int32_t getMaxEob(int txSize) {
    static const std::int32_t txSize2d[19] = {16,  64,  256, 1024, 4096, 32,   32,   128,  128,
                                              512, 512, 2048, 2048, 64,  64,  256, 256, 1024, 1024};
    if (txSize == kTx64x64 || txSize == kTx64x32 || txSize == kTx32x64) {
        return 1024;
    }
    if (txSize == kTx16x64 || txSize == kTx64x16) {
        return 512;
    }
    return txSize2d[txSize];
}

// svt_aom_quantize_b_c (full_loop.c:31-83): verbatim.
void quantizeBFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                       const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                       const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr,
                       const std::int16_t* dequantPtr, std::uint16_t* eobPtr, const std::int16_t* scan,
                       const QmVal* qmPtr, const QmVal* iqmPtr, int logScale) {
    const std::int32_t zbins[2] = {
        (std::int32_t)((zbinPtr[0] + ((1 << logScale) >> 1)) >> logScale),   // ROUND_POWER_OF_TWO
        (std::int32_t)((zbinPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
    const std::int32_t nzbins[2] = {zbins[0] * -1, zbins[1] * -1};
    int nonZeroCount = nCoeffs;
    int eob = -1;
    for (int i = 0; i < nCoeffs; ++i) {
        qcoeffPtr[i] = 0;
        dqcoeffPtr[i] = 0;
    }

    // Pre-scan pass
    for (int i = nCoeffs - 1; i >= 0; i--) {
        const std::int32_t rc = scan[i];
        const std::int32_t wt = qmPtr != nullptr ? qmPtr[rc] : (1 << kAomQmBitsL16);
        const std::int32_t coeff = coeffPtr[rc] * wt;

        if (coeff < (zbins[rc != 0] * (1 << kAomQmBitsL16)) && coeff > (nzbins[rc != 0] * (1 << kAomQmBitsL16))) {
            nonZeroCount--;
        } else {
            break;
        }
    }

    // Quantization pass: All coefficients with index >= zero_flag are
    // skippable. Note: zero_flag can be zero.
    for (int i = 0; i < nonZeroCount; i++) {
        const std::int32_t rc = scan[i];
        const std::int32_t coeff = coeffPtr[rc];
        const int coeffSign = coeff < 0 ? -1 : 0;
        const std::int32_t absCoeff = (coeff ^ coeffSign) - coeffSign;

        const std::int32_t wt = qmPtr != nullptr ? qmPtr[rc] : (1 << kAomQmBitsL16);
        if (absCoeff * wt >= (zbins[rc != 0] << kAomQmBitsL16)) {
            std::int64_t tmp =
                absCoeff + (std::int64_t)((roundPtr[rc != 0] + ((1 << logScale) >> 1)) >> logScale);
            if (tmp < INT16_MIN) tmp = INT16_MIN;  // clamp(..., INT16_MIN, INT16_MAX)
            if (tmp > INT16_MAX) tmp = INT16_MAX;
            tmp *= wt;
            std::int32_t tmp32 = (std::int32_t)(((((tmp * quantPtr[rc != 0]) >> 16) + tmp) *
                                                quantShiftPtr[rc != 0]) >>
                                               (16 - logScale + kAomQmBitsL16));  // quantization
            qcoeffPtr[rc] = (tmp32 ^ coeffSign) - coeffSign;
            const std::int32_t iwt = iqmPtr != nullptr ? iqmPtr[rc] : (1 << kAomQmBitsL16);
            const std::int32_t dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBitsL16 - 1))) >>
                                         kAomQmBitsL16;
            const std::int32_t absDqcoeff = (std::int32_t)((tmp32 * dequant) >> logScale);
            dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;

            if (tmp32) {
                eob = i;
            }
        }
    }
    *eobPtr = (std::uint16_t)(eob + 1);
}

// svt_aom_highbd_quantize_b_c (full_loop.c:85-136): verbatim.
void highbdQuantizeBFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                             const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                             const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                             std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr, std::uint16_t* eobPtr,
                             const std::int16_t* scan, const QmVal* qmPtr, const QmVal* iqmPtr, int logScale) {
    int eob = -1;

    for (int i = 0; i < nCoeffs; ++i) {
        qcoeffPtr[i] = 0;
        dqcoeffPtr[i] = 0;
    }

    const std::int32_t zbins[2] = {
        (std::int32_t)((zbinPtr[0] + ((1 << logScale) >> 1)) >> logScale),
        (std::int32_t)((zbinPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
    const std::int32_t nzbins[2] = {zbins[0] * -1, zbins[1] * -1};
    int idxArr[4096];
    int idx = 0;
    // Pre-scan pass
    for (int i = 0; i < nCoeffs; i++) {
        const std::int32_t rc = scan[i];
        const std::int32_t wt = qmPtr != nullptr ? qmPtr[rc] : (1 << kAomQmBitsL16);
        const std::int32_t coeff = coeffPtr[rc] * wt;

        // If the coefficient is out of the base ZBIN range, keep it for
        // quantization.
        if (coeff >= (zbins[rc != 0] * (1 << kAomQmBitsL16)) ||
            coeff <= (nzbins[rc != 0] * (1 << kAomQmBitsL16))) {
            idxArr[idx++] = i;
        }
    }

    // Quantization pass: only process the coefficients selected in
    // pre-scan pass. Note: idx can be zero.
    for (int i = 0; i < idx; i++) {
        const std::int32_t rc = scan[idxArr[i]];
        const std::int32_t coeff = coeffPtr[rc];
        const int coeffSign = coeff < 0 ? -1 : 0;
        const std::int32_t wt = qmPtr != nullptr ? qmPtr[rc] : (1 << kAomQmBitsL16);
        const std::int32_t iwt = iqmPtr != nullptr ? iqmPtr[rc] : (1 << kAomQmBitsL16);
        const std::int32_t absCoeff = (coeff ^ coeffSign) - coeffSign;
        const std::int64_t tmp1 = absCoeff + (std::int64_t)((roundPtr[rc != 0] + ((1 << logScale) >> 1)) >> logScale);
        const std::int64_t tmpw = tmp1 * wt;
        const std::int64_t tmp2 = ((tmpw * quantPtr[rc != 0]) >> 16) + tmpw;
        const std::int32_t absQcoeff =
            (std::int32_t)((tmp2 * quantShiftPtr[rc != 0]) >> (16 - logScale + kAomQmBitsL16));
        qcoeffPtr[rc] = (absQcoeff ^ coeffSign) - coeffSign;
        std::int32_t dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBitsL16 - 1))) >> kAomQmBitsL16;
        const std::int32_t absDqcoeff = (std::int32_t)((absQcoeff * dequant) >> logScale);
        dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
        if (absQcoeff) {
            eob = idxArr[i];
        }
    }

    *eobPtr = (std::uint16_t)(eob + 1);
}

// quantize_fp_helper_c (full_loop.c:222-284): verbatim.
void quantizeFpHelperFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                              const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                              const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                              std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr, std::uint16_t* eobPtr,
                              const std::int16_t* scan, const QmVal* qmPtr, const QmVal* iqmPtr, int logScale) {
    int eob = -1;
    const int rounding[2] = {(int)((roundPtr[0] + ((1 << logScale) >> 1)) >> logScale),
                             (int)((roundPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
    (void)zbinPtr;
    (void)quantShiftPtr;

    for (int i = 0; i < nCoeffs; ++i) {
        qcoeffPtr[i] = 0;
        dqcoeffPtr[i] = 0;
    }

    if (qmPtr == nullptr && iqmPtr == nullptr) {
        for (int i = 0; i < nCoeffs; i++) {
            const int rc = scan[i];
            const std::int32_t thresh = dequantPtr[rc != 0];
            const int coeff = coeffPtr[rc];
            const int coeffSign = coeff < 0 ? -1 : 0;
            std::int64_t absCoeff = (coeff ^ coeffSign) - coeffSign;
            int tmp32 = 0;
            if ((absCoeff << (1 + logScale)) >= thresh) {
                std::int64_t clamped = absCoeff + rounding[rc != 0];  // clamp64
                if (clamped < INT16_MIN) clamped = INT16_MIN;
                if (clamped > INT16_MAX) clamped = INT16_MAX;
                absCoeff = clamped;
                tmp32 = (int)((absCoeff * quantPtr[rc != 0]) >> (16 - logScale));
                if (tmp32) {
                    qcoeffPtr[rc] = (tmp32 ^ coeffSign) - coeffSign;
                    const std::int32_t absDqcoeff = (std::int32_t)((tmp32 * dequantPtr[rc != 0]) >> logScale);
                    dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
                }
            }
            if (tmp32) {
                eob = i;
            }
        }
    } else {
        // Quantization pass: All coefficients with index >= zero_flag are
        // skippable. Note: zero_flag can be zero.
        for (int i = 0; i < nCoeffs; i++) {
            const int rc = scan[i];
            const int coeff = coeffPtr[rc];
            const std::int32_t wt = qmPtr ? qmPtr[rc] : (1 << kAomQmBitsL16);
            const std::int32_t iwt = iqmPtr ? iqmPtr[rc] : (1 << kAomQmBitsL16);
            const int dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBitsL16 - 1))) >> kAomQmBitsL16;
            const int coeffSign = coeff < 0 ? -1 : 0;
            std::int64_t absCoeff = (coeff ^ coeffSign) - coeffSign;
            int tmp32 = 0;
            if (absCoeff * wt >= (dequantPtr[rc != 0] << (kAomQmBitsL16 - (1 + logScale)))) {
                absCoeff += rounding[rc != 0];
                std::int64_t clamped = absCoeff;  // clamp64
                if (clamped < INT16_MIN) clamped = INT16_MIN;
                if (clamped > INT16_MAX) clamped = INT16_MAX;
                absCoeff = clamped;
                tmp32 = (int)((absCoeff * wt * quantPtr[rc != 0]) >> (16 - logScale + kAomQmBitsL16));
                qcoeffPtr[rc] = (tmp32 ^ coeffSign) - coeffSign;
                const std::int32_t absDqcoeff = (std::int32_t)((tmp32 * dequant) >> logScale);
                dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
            }

            if (tmp32) {
                eob = i;
            }
        }
    }
    *eobPtr = (std::uint16_t)(eob + 1);
}

// highbd_quantize_fp_helper_c (full_loop.c:329-397): verbatim.
void highbdQuantizeFpHelperFullLoop(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                                    const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                                    const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr,
                                    std::int32_t* dqcoeffPtr, const std::int16_t* dequantPtr,
                                    std::uint16_t* eobPtr, const std::int16_t* scan, const QmVal* qmPtr,
                                    const QmVal* iqmPtr, int logScale) {
    int eob = -1;
    const int shift = 16 - logScale;
    (void)zbinPtr;
    (void)quantShiftPtr;

    if (qmPtr || iqmPtr) {
        // Quantization pass: All coefficients with index >= zero_flag are
        // skippable. Note: zero_flag can be zero.
        for (int i = 0; i < nCoeffs; i++) {
            const int rc = scan[i];
            const int coeff = coeffPtr[rc];
            const std::int32_t wt = qmPtr != nullptr ? qmPtr[rc] : (1 << kAomQmBitsL16);
            const std::int32_t iwt = iqmPtr != nullptr ? iqmPtr[rc] : (1 << kAomQmBitsL16);
            const int dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBitsL16 - 1))) >> kAomQmBitsL16;
            const int coeffSign = coeff < 0 ? -1 : 0;
            const std::int64_t absCoeff = (coeff ^ coeffSign) - coeffSign;
            if (absCoeff * wt >= (dequantPtr[rc != 0] << (kAomQmBitsL16 - (1 + logScale)))) {
                const std::int64_t tmp =
                    absCoeff + (std::int64_t)((roundPtr[rc != 0] + ((1 << logScale) >> 1)) >> logScale);
                const int absQcoeff = (int)((tmp * quantPtr[rc != 0] * wt) >> (shift + kAomQmBitsL16));
                qcoeffPtr[rc] = (absQcoeff ^ coeffSign) - coeffSign;
                const std::int32_t absDqcoeff = (std::int32_t)((absQcoeff * dequant) >> logScale);
                dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
                if (absQcoeff) {
                    eob = i;
                }
            } else {
                qcoeffPtr[rc] = 0;
                dqcoeffPtr[rc] = 0;
            }
        }
    } else {
        const int logScaledRoundArr[2] = {(int)((roundPtr[0] + ((1 << logScale) >> 1)) >> logScale),
                                          (int)((roundPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
        for (int i = 0; i < nCoeffs; i++) {
            const int rc = scan[i];
            const int coeff = coeffPtr[rc];
            const int rc01 = (rc != 0);
            const int coeffSign = coeff < 0 ? -1 : 0;
            const int absCoeff = (coeff ^ coeffSign) - coeffSign;
            const int logScaledRound = logScaledRoundArr[rc01];
            if ((absCoeff << (1 + logScale)) >= dequantPtr[rc01]) {
                const int quant = quantPtr[rc01];
                const int dequant = dequantPtr[rc01];
                const std::int64_t tmp = (std::int64_t)absCoeff + logScaledRound;
                const int absQcoeff = (int)((tmp * quant) >> shift);
                qcoeffPtr[rc] = (absQcoeff ^ coeffSign) - coeffSign;
                const std::int32_t absDqcoeff = (std::int32_t)((absQcoeff * dequant) >> logScale);
                if (absQcoeff) {
                    eob = i;
                }
                dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
            } else {
                qcoeffPtr[rc] = 0;
                dqcoeffPtr[rc] = 0;
            }
        }
    }
    *eobPtr = (std::uint16_t)(eob + 1);
}

// svt_av1_quantize_fp_facade (full_loop.c:462-532): verbatim.
void quantizeFpFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                      std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                      const ScanOrder& sc, const QuantParam& qparam) {
    const QmVal* qmPtr = qparam.qmatrix;
    const QmVal* iqmPtr = qparam.iqmatrix;

    if (qmPtr || iqmPtr) {
        quantizeFpHelperFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundFpQtx, p.quantFpQtx, p.quantShiftQtx,
                                 qcoeffPtr, dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, qmPtr, iqmPtr,
                                 qparam.logScale);
    } else {
        switch (qparam.logScale) {
        case 0:
        case 1:
        case 2:
            quantizeFpHelperFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundFpQtx, p.quantFpQtx, p.quantShiftQtx,
                                     qcoeffPtr, dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, nullptr, nullptr,
                                     qparam.logScale);
            break;
        default:
            break;  // assert(0) in the reference (the NDEBUG park)
        }
    }
}

// svt_av1_highbd_quantize_fp_facade (full_loop.c:535-571): verbatim.
void highbdQuantizeFpFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                            std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                            const ScanOrder& sc, const QuantParam& qparam) {
    const QmVal* qmPtr = qparam.qmatrix;
    const QmVal* iqmPtr = qparam.iqmatrix;
    if (qmPtr != nullptr && iqmPtr != nullptr) {
        highbdQuantizeFpHelperFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundFpQtx, p.quantFpQtx, p.quantShiftQtx,
                                       qcoeffPtr, dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, qmPtr, iqmPtr,
                                       qparam.logScale);
    } else {
        highbdQuantizeFpHelperFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundFpQtx, p.quantFpQtx, p.quantShiftQtx,
                                       qcoeffPtr, dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, nullptr, nullptr,
                                       qparam.logScale);
    }
}

// svt_av1_highbd_quantize_b_facade (full_loop.c:139-179): verbatim.
void highbdQuantizeBFacade(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                           std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                           const ScanOrder& sc, const QuantParam& qparam) {
    const QmVal* qmPtr = qparam.qmatrix;
    const QmVal* iqmPtr = qparam.iqmatrix;
    if (qmPtr || iqmPtr) {
        highbdQuantizeBFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundQtx, p.quantQtx, p.quantShiftQtx, qcoeffPtr,
                                dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, qmPtr, iqmPtr, qparam.logScale);
    } else {
        highbdQuantizeBFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundQtx, p.quantQtx, p.quantShiftQtx, qcoeffPtr,
                                dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, nullptr, nullptr, qparam.logScale);
    }
}

// av1_quantize_b_facade_ii (full_loop.c:181-221): verbatim.
void quantizeBFacadeIi(const std::int32_t* coeffPtr, int nCoeffs, const MacroblockPlane& p,
                       std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr, std::uint16_t* eobPtr,
                       const ScanOrder& sc, const QuantParam& qparam) {
    const QmVal* qmPtr = qparam.qmatrix;
    const QmVal* iqmPtr = qparam.iqmatrix;
    if (qmPtr || iqmPtr) {
        quantizeBFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundQtx, p.quantQtx, p.quantShiftQtx, qcoeffPtr,
                          dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, qmPtr, iqmPtr, qparam.logScale);
    } else {
        quantizeBFullLoop(coeffPtr, nCoeffs, p.zbinQtx, p.roundQtx, p.quantQtx, p.quantShiftQtx, qcoeffPtr,
                          dqcoeffPtr, p.dequantQtx, eobPtr, sc.scan, nullptr, nullptr, qparam.logScale);
    }
}

// svt_aom_quantize_inv_quantize_light (full_loop.c:1253-1353): verbatim.
// IS_2D_TRANSFORM(tx_type) = tx_type < IDTX = 9 (definitions.h:1030-1047);
// the row quirk (v8 rows + y8 dequant at 8-bit; yBd rows + vBd dequant at
// hbd) is the reference's own.
void quantizeInvQuantizeLight(const std::int32_t* coeff, std::int32_t* quantCoeff, std::int32_t* reconCoeff,
                              std::uint32_t qindex, int txsize, std::uint16_t* eob, int bitDepth, int txType,
                              bool usingQmatrix, int qmLevelY,
                              const QmVal* const (&gqmatrixY)[kNumQmLevelsL16][kTxSizesAll],
                              const QmVal* const (&giqmatrixY)[kNumQmLevelsL16][kTxSizesAll],
                              const QuantTableBases& tables) {
    const std::uint32_t qIndex = qindex;

    const ScanOrder& scanOrder = getScanOrder(txsize, txType);

    const std::int32_t nCoeffs = getMaxEob(txsize);

    const std::int32_t qmatrixLevel =
        ((txType < kTxTypeIdtx) && usingQmatrix) ? qmLevelY : (kNumQmLevelsL16 - 1);

    const int adjustedTxSize = aomGetAdjustedTxSize(txsize);

    const QmVal* qMatrix = gqmatrixY[qmatrixLevel][adjustedTxSize];

    const QmVal* iqMatrix = giqmatrixY[qmatrixLevel][adjustedTxSize];

    const int logScale = av1GetTxScaleTab[txsize];
    if (qMatrix == nullptr && iqMatrix == nullptr) {
        if (bitDepth > 8) {  // EB_EIGHT_BIT
            highbdQuantizeBFullLoop(coeff, nCoeffs, tables.yBd.zbin + qIndex * 8, tables.yBd.round + qIndex * 8,
                                    tables.yBd.quant + qIndex * 8, tables.yBd.quantShift + qIndex * 8, quantCoeff,
                                    reconCoeff, tables.vBd.dequantQtx + qIndex * 8, eob, scanOrder.scan, qMatrix,
                                    iqMatrix, logScale);
        } else {
            quantizeBFullLoop(coeff, nCoeffs, tables.v8.zbin + qIndex * 8, tables.v8.round + qIndex * 8,
                              tables.v8.quant + qIndex * 8, tables.v8.quantShift + qIndex * 8, quantCoeff,
                              reconCoeff, tables.y8.dequantQtx + qIndex * 8, eob, scanOrder.scan, qMatrix,
                              iqMatrix, logScale);
        }
    } else {
        if (bitDepth > 8) {
            highbdQuantizeBFullLoop(coeff, nCoeffs, tables.yBd.zbin + qIndex * 8, tables.yBd.round + qIndex * 8,
                                    tables.yBd.quant + qIndex * 8, tables.yBd.quantShift + qIndex * 8, quantCoeff,
                                    reconCoeff, tables.vBd.dequantQtx + qIndex * 8, eob, scanOrder.scan, qMatrix,
                                    iqMatrix, logScale);
        } else {
            quantizeBFullLoop(coeff, nCoeffs, tables.v8.zbin + qIndex * 8, tables.v8.round + qIndex * 8,
                              tables.v8.quant + qIndex * 8, tables.v8.quantShift + qIndex * 8, quantCoeff,
                              reconCoeff, tables.y8.dequantQtx + qIndex * 8, eob, scanOrder.scan, qMatrix,
                              iqMatrix, logScale);
        }
    }
}

// tx_size_wide / tx_size_high (common_utils.c:116-122).
const std::int32_t txSizeWideL16[kTxSizesAll] = {4,  8,  16,  32, 64, 4,  8,  8,  16,
                                                 16, 32, 32,  64, 4,  16, 8,  32, 16,
                                                 64};
const std::int32_t txSizeHighL16[kTxSizesAll] = {4, 8, 16,  32, 64, 8,  4,  16, 8,
                                                 32, 16, 64, 32, 16, 4,  32, 8,  64,
                                                 16};

// svt_aom_quantize_inv_quantize (full_loop.c:1519-1753): verbatim through
// the landed pieces. NEARESTMV = 13; SEG_LVL_ALT_Q = 0 (segmentation_
// params.h); EB_EIGHT_BIT = 8; SVT_EFFECTIVE_IS_16BIT_PIPELINE(v) = (v)
// (EbConfigMacros.h:292-297, the pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=1
// fold).
std::uint8_t quantizeInvQuantize(const std::int32_t* coeff, std::int32_t* quantCoeff, std::int32_t* reconCoeff,
                                 std::uint32_t qindex, std::int32_t segmentationQpOffset, int txsize,
                                 std::uint16_t* eob, int componentType, int bitDepth, int txType,
                                 std::int16_t txbSkipContext, std::int16_t dcSignContext, int predMode,
                                 std::uint32_t lambda, bool isEncodePass, const QuantInvQuantCarrier& c) {
    const int plane =
        componentType == kComponentLuma ? 0 : (componentType == kComponentChromaCb ? 1 : 2);

    const int qmatrixLevel = ((txType < kTxTypeIdtx) && c.usingQmatrix) ? c.qmLevel[plane] : (kNumQmLevelsL16 - 1);

    const int adjustedTxSize = aomGetAdjustedTxSize(txsize);
    MacroblockPlane candidatePlane;
    const QmVal* qMatrix = c.gqmatrix[qmatrixLevel][plane][adjustedTxSize];
    const QmVal* iqMatrix = c.giqmatrix[qmatrixLevel][plane][adjustedTxSize];
    std::int32_t qIndex = c.deltaQPresent ? (std::int32_t)qindex : c.baseQIdx;
    if (segmentationQpOffset != 0) {
        qIndex = (qIndex + segmentationQpOffset) < 0 ? 0
            : ((qIndex + segmentationQpOffset) > 255 ? 255 : (qIndex + segmentationQpOffset));  // CLIP3(0, 255, ...)
    }
    if (componentType != kComponentLuma) {
        const std::int8_t offset =
            (componentType == kComponentChromaCb) ? (std::int8_t)c.deltaQDcU : (std::int8_t)c.deltaQDcV;
        qIndex += offset;
        qIndex = qIndex < 0 ? 0 : (qIndex > 255 ? 255 : qIndex);  // (uint32_t)CLIP3(0, 255, (int32_t)q_index)
    }
    const QuantPlaneRows& rows8 = plane == 0 ? c.tables->y8 : (plane == 1 ? c.tables->u8 : c.tables->v8);
    const QuantPlaneRows& rowsBd = plane == 0 ? c.tables->yBd : (plane == 1 ? c.tables->uBd : c.tables->vBd);
    if (bitDepth == 8) {
        candidatePlane.quantQtx = rows8.quant + qIndex * 8;
        candidatePlane.quantFpQtx = rows8.quantFp + qIndex * 8;
        candidatePlane.roundFpQtx = rows8.roundFp + qIndex * 8;
        candidatePlane.quantShiftQtx = rows8.quantShift + qIndex * 8;
        candidatePlane.zbinQtx = rows8.zbin + qIndex * 8;
        candidatePlane.roundQtx = rows8.round + qIndex * 8;
        candidatePlane.dequantQtx = rows8.dequantQtx + qIndex * 8;
    } else {
        candidatePlane.quantQtx = rowsBd.quant + qIndex * 8;
        candidatePlane.quantFpQtx = rowsBd.quantFp + qIndex * 8;
        candidatePlane.roundFpQtx = rowsBd.roundFp + qIndex * 8;
        candidatePlane.quantShiftQtx = rowsBd.quantShift + qIndex * 8;
        candidatePlane.zbinQtx = rowsBd.zbin + qIndex * 8;
        candidatePlane.roundQtx = rowsBd.round + qIndex * 8;
        candidatePlane.dequantQtx = rowsBd.dequantQtx + qIndex * 8;
    }

    const ScanOrder& scanOrder = getScanOrder(txsize, txType);

    const std::int32_t nCoeffs = getMaxEob(txsize);

    QuantParam qparam;

    qparam.logScale = av1GetTxScaleTab[txsize];
    qparam.txSize = txsize;
    qparam.qmatrix = qMatrix;
    qparam.iqmatrix = iqMatrix;

    const bool isInter = (predMode >= 13);  // NEARESTMV
    bool performRdoq;

    // If rdoq_level is specified in the command line instruction, set
    // perform_rdoq accordingly.
    performRdoq = !isLosslessSegment(c.losslessCfg, c.lossless, c.segEnabled ? 1 : 0, (std::int8_t)c.segmentId) &&
        ((c.mdsDoRdoq || isEncodePass) && c.rdoqCtrls.enabled);
    if (!isEncodePass) {
        if ((c.rdoqCtrls.dctDctOnly && txType != kTxTypeDctDct) ||
            (c.rdoqCtrls.skipUv && componentType != kComponentLuma)) {
            performRdoq = 0;
        }
    }
    const bool hbdArm = (bitDepth > 8) || (isEncodePass && c.is16bitPipeline);
    if (performRdoq) {
        if (hbdArm) {
            highbdQuantizeFpFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                   qparam);
        } else {
            quantizeFpFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder, qparam);
        }
    } else {
        if (hbdArm) {
            highbdQuantizeBFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder, qparam);
        } else {
            quantizeBFacadeIi(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder, qparam);
        }
    }
    if (performRdoq && *eob != 0) {
        const int width = txSizeWideL16[txsize];
        const int height = txSizeHighL16[txsize];
        const int eobPerc = (*eob) * 100 / (width * height);
        if (eobPerc >= c.rdoqCtrls.eobTh) {
            performRdoq = 0;
        }
        if (performRdoq && (eobPerc >= c.rdoqCtrls.eobFastTh)) {
            fastOptimizeB(coeff, candidatePlane.dequantQtx, quantCoeff, reconCoeff, eob, txsize, txType);
        }
        if (performRdoq == 0) {
            if (hbdArm) {
                highbdQuantizeBFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                      qparam);
            } else {
                quantizeBFacadeIi(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder, qparam);
            }
        }
    }
    if (performRdoq && *eob != 0) {
        // Perform rdoq
        OptimizeBArgs a;
        a.coeff = coeff;
        a.qcoeff = quantCoeff;
        a.dqcoeff = reconCoeff;
        a.eob = eob;
        a.txSize = txsize;
        a.txType = txType;
        a.plane = (componentType == kComponentLuma) ? 0 : 1;
        a.me = c.me;
        a.dequant = candidatePlane.dequantQtx;
        a.iqm = qMatrix;
        a.txbSkipContext = txbSkipContext;
        a.dcSignContext = dcSignContext;
        a.levelsBuf = c.mdLevelsBuf;
        a.lambda = lambda;
        a.allintraRtc = c.allintra || c.rtc;
        a.isInter = isInter;
        a.useSharpness = c.useSharpness;
        a.deltaQPresent = c.deltaQPresent;
        a.sbQindex = c.sbQindex;
        a.pictureQp = c.pictureQp;
        a.sharpnessCfg = c.sharpnessCfg;
        a.cutOffNum = c.rdoqCtrls.cutOffNum;
        a.cutOffDenum = c.rdoqCtrls.cutOffDenum;
        optimizeB(a);
    }

    // Apply coefficient shaving for luma after all quantization/RDOQ is
    // complete. This catches all luma quantize paths (light PD1, regular
    // TX, encode pass) in a single place.
    if (componentType == kComponentLuma && c.coeffShavingCtrls.enabled && *eob > 1) {
        *eob = shaveCoeff(quantCoeff, reconCoeff, coeff, *eob, txsize, txType, lambda, c.coeffShavingCtrls);
    }

    if (!c.updateSkipCtxDcSignCtx) {
        return 0;
    }

    // Derive cul_level
    return computeCulLevel(scanOrder.scan, quantCoeff, eob);
}

}  // namespace l16_rdo
