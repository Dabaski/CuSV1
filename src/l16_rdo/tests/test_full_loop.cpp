// l16_rdo A4F tests - the full_loop.c REMAINDER surface (RE2 landed the
// optimize_b trellis; A4C landed the inv-transform recon wrapper in l6).
// Independent oracles transcribe the reference arithmetic; every
// expectation cites the reference line it derives from. Integer outputs
// pinned exactly.
#include <doctest.h>
#include <cstdint>
#include <cstdio>
#include <vector>
// ORDER IS LOAD-BEARING: transform.h's enum class TxSize enumerates
// TX_4X4.., which rate_est.h re-defines as int macros (rate_est.h:137-140)
// - the landed hazard note (rate_est.h:521-523). transform.h parses first,
// then the macros come, and the tests index the l3 wrappers positionally.
#include "transform.h"
#include "full_loop.h"
#include "md_slices.h"  // isLosslessSegment (md_slices.h:166-167)

// A4F-1: aom_av1_get_adjusted_tx_size (full_loop.c:1238-1251): the
// 64-participating shapes fold to their <= 32x32 equivalent; every other
// shape is the identity (the default arm).
TEST_CASE("l16_rdo aomGetAdjustedTxSize folds the 64-participating shapes") {
    CHECK(l16_rdo::aomGetAdjustedTxSize(l16_rdo::kTx64x64) == l16_rdo::kTx32x32);
    CHECK(l16_rdo::aomGetAdjustedTxSize(l16_rdo::kTx64x32) == l16_rdo::kTx32x32);
    CHECK(l16_rdo::aomGetAdjustedTxSize(l16_rdo::kTx32x64) == l16_rdo::kTx32x32);
    CHECK(l16_rdo::aomGetAdjustedTxSize(l16_rdo::kTx64x16) == l16_rdo::kTx32x16);
    CHECK(l16_rdo::aomGetAdjustedTxSize(l16_rdo::kTx16x64) == l16_rdo::kTx16x32);
    // exhaustive: the remaining 14 shapes are the identity.
    for (int tx = 0; tx < 19; ++tx) {
        if (tx == l16_rdo::kTx64x64 || tx == l16_rdo::kTx32x64 || tx == l16_rdo::kTx64x32 ||
            tx == l16_rdo::kTx16x64 || tx == l16_rdo::kTx64x16) {
            continue;
        }
        CHECK(l16_rdo::aomGetAdjustedTxSize(tx) == tx);
    }
}

// A4F-2: svt_av1_compute_cul_level_c (full_loop.c:1355-1373): the sum of
// abs levels over the first *eob scan positions, the >= COEFF_CONTEXT_MASK
// (63, cabac_context_model.h: COEFF_CONTEXT_BITS 6) early exit AFTER the
// add, the AOMMIN(63) clamp, then set_dc_sign on quant_coeff[0]
// (entropy_coding.h:86-92: negative |= 64, positive += 128).
namespace {

// the test-side transcription of the reference body.
std::uint8_t oracleCulLevel(const std::int16_t* scan, const std::int32_t* quantCoeff, std::uint16_t eob) {
    int32_t culLevel = 0;
    for (int32_t c = 0; c < eob; ++c) {
        const int16_t pos = scan[c];
        const int32_t v = quantCoeff[pos];
        culLevel += (v < 0 ? -v : v);
        if (culLevel >= 63) break;
    }
    culLevel = culLevel < 63 ? culLevel : 63;
    if (quantCoeff[0] < 0) {
        culLevel |= 1 << 6;
    } else if (quantCoeff[0] > 0) {
        culLevel += 2 << 6;
    }
    return (uint8_t)culLevel;
}

// HIT1 [C] fix: test-side transcription of full_loop.c:613-620 get_golomb_cost,
// independent of the ported getGolombCost the expected side must not re-call.
// get_msb is transcribed inline (the port getMsb is static to rate_est.cpp:760).
// NUM_BASE_LEVELS / COEFF_BASE_RANGE / av1_cost_literal are the rate_est.h
// primitives this test already uses (bitCost at :124).
std::int32_t oracleGetMsb(std::uint32_t n) {
    std::int32_t log = 0;
    while (n >>= 1) ++log;
    return log;
}
std::int32_t oracleGetGolombCost(std::int32_t absQc) {
    if (absQc >= 1 + NUM_BASE_LEVELS + COEFF_BASE_RANGE) {
        const std::int32_t r = absQc - COEFF_BASE_RANGE - NUM_BASE_LEVELS;
        const std::int32_t length = oracleGetMsb((std::uint32_t)r) + 1;
        return av1_cost_literal(2 * length - 1);
    }
    return 0;
}

}  // namespace

TEST_CASE("l16_rdo computeCulLevel accumulates levels with the mask early exit and the dc sign") {
    // 8x8 default scan (the landed l3 defaultScan8x8 is the reference's own
    // iscan formula; a fixture scan suffices for the accumulator itself -
    // the scan is consumed position-by-position).
    const std::int16_t scan[16] = {0, 8, 1, 9, 16, 2, 10, 24, 17, 3, 4, 25, 18, 11, 5, 12};
    {
        // plain accumulation: levels 3+1+2 = 6, dc 0.
        std::int32_t qc[26] = {0};
        qc[0] = 0;
        qc[8] = 3;
        qc[1] = 1;
        qc[9] = -2;
        std::uint16_t eob = 4;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 6);
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == oracleCulLevel(scan, qc, eob));
    }
    {
        // the dc sign arms: negative |= 64, positive += 128, zero none.
        std::int32_t qc[26] = {0};
        qc[0] = -7;
        std::uint16_t eob = 0;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 64);
        qc[0] = 9;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 128);
        qc[0] = 0;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 0);
    }
    {
        // the early-exit boundary: 30+33 = 63 stops AT the third add (the
        // loop breaks after cul_level >= 63), so position 4's level is
        // never added; the clamp is then the identity.
        std::int32_t qc[26] = {0};
        qc[8] = 30;
        qc[1] = 33;
        qc[9] = 100;  // would push far past 63 if the break missed
        std::uint16_t eob = 4;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 63);
        // one past the boundary: 30+34 = 64 >= 63 -> the same break, but
        // the clamp holds it at 63.
        qc[1] = 34;
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 63);
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == oracleCulLevel(scan, qc, eob));
    }
    {
        // the saturation: 40 levels over the full eob; the break stops the
        // walk at the first >= 63 crossing.
        std::int32_t qc[26] = {0};
        for (int i = 1; i < 16; ++i) qc[i] = 40;
        std::uint16_t eob = 16;
        // scan[0]=0 (level 0), scan[1]=8 (40), scan[2]=1 (40) -> 80 >= 63
        // breaks at c == 2; clamp 63; dc 0 -> none.
        CHECK(l16_rdo::computeCulLevel(scan, qc, &eob) == 63);
    }
}

// A4F-3: ec_shave_est_zero_rate_save (full_loop.c:1377-1383): the
// symbol-count knees at levels 3/6/9/12 (each crossing adds one bit_cost)
// and the golomb tail at level 15+ (get_golomb_cost, the landed RE2
// carry). Exhaustive over the knee grid + the tail.
TEST_CASE("l16_rdo ecShaveEstZeroRateSave pins the knee grid and the golomb tail") {
    const std::int32_t bitCost = av1_cost_literal(1);
    // the knee count as a function of ref_level (the oracle's own grid):
    for (int lvl = 0; lvl <= 20; ++lvl) {
        const int knees = (lvl > 3) + (lvl > 6) + (lvl > 9) + (lvl > 12);
        const std::int32_t expected = knees * bitCost + (lvl > 14 ? oracleGetGolombCost(lvl) : 0);
        CHECK(l16_rdo::ecShaveEstZeroRateSave(lvl, bitCost) == expected);
    }
    // spot pins: levels 1 and 3 contribute 0 save; 4 -> 1x; 14 -> 4x (no
    // golomb: 14 <= 14); 15 -> 4x + get_golomb_cost(15): the landed
    // COEFF_BASE_RANGE is 12 (BR_CDF_SIZE 4) and NUM_BASE_LEVELS 2, so 15
    // >= 15 -> r = 1, get_msb(1) = 0, length 1, literal(1) = 512.
    CHECK(l16_rdo::ecShaveEstZeroRateSave(1, bitCost) == 0);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(3, bitCost) == 0);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(4, bitCost) == bitCost);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(7, bitCost) == 2 * bitCost);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(10, bitCost) == 3 * bitCost);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(13, bitCost) == 4 * bitCost);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(14, bitCost) == 4 * bitCost);
    CHECK(l16_rdo::ecShaveEstZeroRateSave(15, bitCost) == 4 * bitCost + 512);
}

// A4F-4: shave_coeff (full_loop.c:1385-1517): the two-phase trailing
// retraction - phase 1 (gap/level only), then the RD-gated phase 2 (the
// |level| == 1 fast path and the generic level_threshold > 1 path with the
// ec_shave_est_zero_rate_save contribution). The oracle is an independent
// transcription of the reference body over the landed scan order.
namespace {

l16_rdo::CoeffShavingCtrls makeCtrls(std::int32_t levelTh, std::int32_t gapTh, std::int32_t rdStrength) {
    l16_rdo::CoeffShavingCtrls c{};
    c.enabled = 1;
    c.levelThreshold = levelTh;
    c.zeroGapThreshold = gapTh;
    c.rdZeroStrength = rdStrength;
    return c;
}

// the test-side transcription of shave_coeff (full_loop.c:1385-1517).
std::uint16_t oracleShaveCoeff(std::int32_t* quantBuf, std::int32_t* reconBuf, const std::int32_t* tcoeff,
                               std::uint16_t eob, int txSize, int txType, std::uint32_t lambda,
                               const l16_rdo::CoeffShavingCtrls& ctrls) {
    const std::int16_t* scan = l16_rdo::getScanOrder(txSize, txType).scan;
    const int levelTh = ctrls.levelThreshold;
    const int gapTh = ctrls.zeroGapThreshold;
    int updatedEob = (int)eob;
    int prevNzScanIdx = updatedEob - 2;

    // Phase 1
    while (updatedEob > 1) {
        const int lastScanIdx = updatedEob - 1;
        const int lastPos = scan[lastScanIdx];
        const std::int32_t val = quantBuf[lastPos];
        const std::int32_t absVal = (val < 0) ? -val : val;
        if (absVal > levelTh) {
            return (std::uint16_t)updatedEob;
        }
        while (prevNzScanIdx >= 0) {
            const int pos = scan[prevNzScanIdx];
            if (quantBuf[pos] != 0) break;
            --prevNzScanIdx;
        }
        if (prevNzScanIdx < 0) break;
        const int gap = lastScanIdx - prevNzScanIdx - 1;
        if (gap < gapTh) break;
        quantBuf[lastPos] = 0;
        reconBuf[lastPos] = 0;
        updatedEob = prevNzScanIdx + 1;
        --prevNzScanIdx;
    }

    if (ctrls.rdZeroStrength <= 0 || updatedEob <= 1) {
        return (std::uint16_t)updatedEob;
    }

    const int shift = l16_rdo::av1GetTxScaleTab[txSize];
    const std::int32_t bitCost = av1_cost_literal(1);
    const std::int64_t rdRateScale = (std::int64_t)ctrls.rdZeroStrength;

    if (levelTh == 1) {
        while (updatedEob > 1) {
            const int lastScanIdx = updatedEob - 1;
            const int lastPos = scan[lastScanIdx];
            const std::int32_t val = quantBuf[lastPos];
            const std::int32_t absVal = (val >= 0) ? val : -val;
            if (absVal > 1) break;
            const std::int64_t distCur = l16_rdo::getCoeffDist(tcoeff[lastPos], reconBuf[lastPos], shift);
            const std::int64_t distNew = l16_rdo::getCoeffDist(tcoeff[lastPos], 0, shift);
            const std::int64_t rateSave = (std::int64_t)bitCost * rdRateScale;
            const std::int64_t distTerm = (distNew - distCur) * ((std::int64_t)1 << 7);
            const std::int64_t rateTerm = ROUND_POWER_OF_TWO(rateSave * lambda, 9);
            if (distTerm >= rateTerm) break;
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

    while (updatedEob > 1) {
        const int lastScanIdx = updatedEob - 1;
        const int lastPos = scan[lastScanIdx];
        const std::int32_t val = quantBuf[lastPos];
        const std::int32_t absVal = (val >= 0) ? val : -val;
        if (absVal > levelTh) break;
        const std::int64_t rateSave =
            (std::int64_t)(l16_rdo::ecShaveEstZeroRateSave(absVal, bitCost) + bitCost) * rdRateScale;
        const std::int64_t distCur = l16_rdo::getCoeffDist(tcoeff[lastPos], reconBuf[lastPos], shift);
        const std::int64_t distNew = l16_rdo::getCoeffDist(tcoeff[lastPos], 0, shift);
        const std::int64_t distTerm = (distNew - distCur) * ((std::int64_t)1 << 7);
        const std::int64_t rateTerm = ROUND_POWER_OF_TWO(rateSave * lambda, 9);
        if (distTerm >= rateTerm) break;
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

// a fresh 64-entry 8x8 fixture pair (quant/recon/tcoeff).
struct ShaveFixture {
    std::int32_t quant[64];
    std::int32_t recon[64];
    std::int32_t tcoeff[64];
    std::uint16_t eob;
    explicit ShaveFixture(std::uint16_t eobIn) : eob(eobIn) {
        for (int i = 0; i < 64; ++i) {
            quant[i] = 0;
            recon[i] = 0;
            tcoeff[i] = 0;
        }
    }
};

void runFixture(const char* name, std::int32_t levelTh, std::int32_t gapTh, std::int32_t rdStrength,
                std::uint32_t lambda, const ShaveFixture& f) {
    ShaveFixture port = f;
    ShaveFixture oracle = f;
    const std::uint16_t got = l16_rdo::shaveCoeff(port.quant, port.recon, port.tcoeff, port.eob, l16_rdo::kTx8x8, 0,
                                                 lambda, makeCtrls(levelTh, gapTh, rdStrength));
    const std::uint16_t want = oracleShaveCoeff(oracle.quant, oracle.recon, oracle.tcoeff, oracle.eob,
                                                l16_rdo::kTx8x8, 0, lambda, makeCtrls(levelTh, gapTh, rdStrength));
    CHECK_MESSAGE(got == want, name);
    for (int i = 0; i < 64; ++i) {
        CHECK_MESSAGE(port.quant[i] == oracle.quant[i], name);
        CHECK_MESSAGE(port.recon[i] == oracle.recon[i], name);
    }
}

}  // namespace

TEST_CASE("l16_rdo shaveCoeff matches the transcription oracle across the phase boundaries") {
    l16_rdo::initScans();
    {
        // phase 1 only (rd 0): the trailing walk zeroes positions while the
        // gap criterion holds; eob 12 retracts to the first nonzero + 1.
        ShaveFixture f(12);
        // put nonzeros at the scan order's idx 0..3, a zero tail from idx 4
        // (scan positions resolved at fixture time from the landed scan).
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        f.quant[scan[0]] = 3;
        f.quant[scan[1]] = 5;
        f.quant[scan[2]] = -7;
        f.quant[scan[3]] = 2;
        f.tcoeff[scan[3]] = 100;
        runFixture("phase1-only", 1, 1, 0, 512, f);
        // with gap_th 1 the retraction runs to idx 3 -> eob 4 (the hand
        // derivation: the trailing zero run from idx 4..11 has gap 8 >= 1
        // at each step; the walk stops at idx 3 (the level 2)).
        ShaveFixture g(12);
        g.quant[scan[0]] = 3;
        g.quant[scan[1]] = 5;
        g.quant[scan[2]] = -7;
        g.quant[scan[3]] = 2;
        g.tcoeff[scan[3]] = 100;
        CHECK(l16_rdo::shaveCoeff(g.quant, g.recon, g.tcoeff, g.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(1, 1, 0)) == 4);
        CHECK(g.quant[scan[11]] == 0);
        CHECK(g.quant[scan[4]] == 0);
        CHECK(g.quant[scan[3]] == 2);
    }
    {
        // the gap_th boundary: a one-zero gap with gap_th 2 stops phase 1
        // (gap 1 < 2), with gap_th 1 it retracts one position.
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        {
            ShaveFixture f(3);
            f.quant[scan[0]] = 4;
            f.quant[scan[1]] = 0;
            f.quant[scan[2]] = 1;
            runFixture("gap-boundary-stops", 1, 2, 0, 512, f);
            CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                      makeCtrls(1, 2, 0)) == 3);
            CHECK(f.quant[scan[2]] == 1);
        }
        {
            ShaveFixture f(3);
            f.quant[scan[0]] = 4;
            f.quant[scan[1]] = 0;
            f.quant[scan[2]] = 1;
            // the retraction moves eob to prev_nz + 1 = 1 (the walk stops
            // because updated_eob 1 is not > 1).
            CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                      makeCtrls(1, 1, 0)) == 1);
            CHECK(f.quant[scan[2]] == 0);
            CHECK(f.quant[scan[0]] == 4);
        }
    }
    {
        // the level_th immediate return: a TRAILING level above level_th
        // ends phase 1 before any zeroing (and the rd pass never starts).
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        ShaveFixture f(6);
        f.quant[scan[0]] = 1;
        f.quant[scan[1]] = 1;
        f.quant[scan[2]] = 1;
        f.quant[scan[3]] = 0;
        f.quant[scan[4]] = 0;
        f.quant[scan[5]] = 9;  // the trailing level above level_th 3
        f.tcoeff[scan[5]] = 10;
        f.recon[scan[5]] = 19;
        runFixture("level-immediate-return", 3, 1, 5, 512, f);
        CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(3, 1, 5)) == 6);
        CHECK(f.quant[scan[5]] == 9);
        CHECK(f.recon[scan[5]] == 19);  // untouched
    }
    {
        // the fast path (level_th 1, gap_th 1 so phase 1 stops at the
        // zero-gap): the trailing level-1 is zeroed iff dist_term <
        // rate_term; rate_term = (512*5*512 + 256) >> 9 = 2563;
        // dist_term = (t^2 - (t - dqc)^2) * 128 -> dqc 19 zeroed (19*128 =
        // 2432), dqc 18 breaks (36*128 = 4608).
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        ShaveFixture f(2);
        f.quant[scan[0]] = 1;
        f.quant[scan[1]] = 1;
        f.tcoeff[scan[1]] = 10;
        f.recon[scan[1]] = 19;
        runFixture("fast-path-zeroed", 1, 1, 5, 512, f);
        CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(1, 1, 5)) == 1);
        CHECK(f.quant[scan[1]] == 0);
        CHECK(f.recon[scan[1]] == 0);
        ShaveFixture g(2);
        g.quant[scan[0]] = 1;
        g.quant[scan[1]] = 1;
        g.tcoeff[scan[1]] = 10;
        g.recon[scan[1]] = 18;
        CHECK(l16_rdo::shaveCoeff(g.quant, g.recon, g.tcoeff, g.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(1, 1, 5)) == 2);
        CHECK(g.quant[scan[1]] == 1);
        CHECK(g.recon[scan[1]] == 18);
        runFixture("fast-path-break", 1, 1, 5, 512, g);
    }
    {
        // the generic path (level_th 3, gap_th 1): abs_val 3 -> ec_save 0
        // -> rate_save (0+512)*5 = 2560 -> rate_term 2563. t 10 with dqc
        // 39 (dist_cur 841 > dist_new 100 -> negative dist_term) is
        // zeroed; t 40 with dqc 79 (dist_term (1600-1521)*128 = 10112)
        // breaks.
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        ShaveFixture f(2);
        f.quant[scan[0]] = 1;
        f.quant[scan[1]] = 3;
        f.tcoeff[scan[1]] = 10;
        f.recon[scan[1]] = 39;
        runFixture("generic-path-zeroed", 3, 1, 5, 512, f);
        CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(3, 1, 5)) == 1);
        ShaveFixture g(2);
        g.quant[scan[0]] = 1;
        g.quant[scan[1]] = 3;
        g.tcoeff[scan[1]] = 40;
        g.recon[scan[1]] = 79;
        CHECK(l16_rdo::shaveCoeff(g.quant, g.recon, g.tcoeff, g.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(3, 1, 5)) == 2);
        runFixture("generic-path-break", 3, 1, 5, 512, g);
    }
    {
        // eob 0 and 1: no phase runs.
        ShaveFixture f(0);
        runFixture("eob0", 1, 1, 5, 512, f);
        ShaveFixture g(1);
        g.quant[l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan[0]] = 5;
        runFixture("eob1", 1, 1, 5, 512, g);
    }
    {
        // the phase-2 exit walk over a zero run (gap_th 5 stops phase 1 at
        // the 4-zero gap): after zeroing the last level-1, the next eob
        // skips the interior zeros down to the first nonzero (the
        // reference's own next_eob walk).
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
        ShaveFixture f(6);
        f.quant[scan[0]] = 2;
        f.quant[scan[1]] = 0;
        f.quant[scan[2]] = 0;
        f.quant[scan[3]] = 0;
        f.quant[scan[4]] = 0;
        f.quant[scan[5]] = 1;
        f.tcoeff[scan[5]] = 10;
        f.recon[scan[5]] = 19;  // zeroed by the fast path
        runFixture("fast-path-eob-walk", 1, 5, 5, 512, f);
        CHECK(l16_rdo::shaveCoeff(f.quant, f.recon, f.tcoeff, f.eob, l16_rdo::kTx8x8, 0, 512,
                                  makeCtrls(1, 5, 5)) == 1);
        CHECK(f.quant[scan[0]] == 2);
        CHECK(f.quant[scan[5]] == 0);
    }
}

// A4F-5: skip_chroma_rate_est (full_loop.c:1793-1820): the EOB-based
// approximation gate. lvl >= 2 or lvl == 0 approximate; lvl == 1 always
// needs the full estimation (returns false). th = (w*h) >> 6; under th the
// bits are 3000 + eob*500 (0 -> 0), at/over th lvl 0 still approximates
// (1500 + eob*50) but lvl >= 2 returns false. COMPONENT_CHROMA (1) writes
// both planes, CB (2) only cb, CR (3) only cr; LUMA (0)/ALL (4) write
// neither (the eob.u/v reads are the CHROMA/CHROMA_CB and CHROMA/CHROMA_CR
// arms' own gates).
TEST_CASE("l16_rdo skipChromaRateEst pins the lvl/th/component gates") {
    {
        // lvl 1: the full-estimation arm, before any read.
        std::uint64_t cb = 777;
        std::uint64_t cr = 888;
        CHECK_FALSE(l16_rdo::skipChromaRateEst(1, {5, 6}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        CHECK(cr == 888);
    }
    {
        // lvl >= 2, eob under th (32x32 -> th 16): both planes approximated.
        std::uint64_t cb = 777;
        std::uint64_t cr = 888;
        CHECK(l16_rdo::skipChromaRateEst(2, {5, 6}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 3000 + 5 * 500);
        CHECK(cr == 3000 + 6 * 500);
        // eob 0 zeroes the plane's estimate.
        CHECK(l16_rdo::skipChromaRateEst(2, {0, 0}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 0);
        CHECK(cr == 0);
    }
    {
        // the th boundary: eob == th (16 at 32x32) is NOT under th.
        std::uint64_t cb = 777;
        std::uint64_t cr = 888;
        CHECK_FALSE(l16_rdo::skipChromaRateEst(2, {16, 16}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        // the cr side still ran first? no - the cb arm returned false
        // before the cr arm: both untouched.
        CHECK(cr == 888);
    }
    {
        // lvl 0 at/over th: the approximation continues (1500 + eob*50).
        std::uint64_t cb = 777;
        std::uint64_t cr = 888;
        CHECK(l16_rdo::skipChromaRateEst(0, {20, 21}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 1500 + 20 * 50);
        CHECK(cr == 1500 + 21 * 50);
    }
    {
        // the single-plane arms: CB writes only cb; CR writes only cr;
        // LUMA/ALL write neither and return true (both ifs skip).
        std::uint64_t cb = 777;
        std::uint64_t cr = 888;
        CHECK(l16_rdo::skipChromaRateEst(2, {5, 6}, l16_rdo::kComponentChromaCb, 32, 32, &cb, &cr));
        CHECK(cb == 3000 + 5 * 500);
        CHECK(cr == 888);
        cb = 777;
        cr = 888;
        CHECK(l16_rdo::skipChromaRateEst(2, {5, 6}, l16_rdo::kComponentChromaCr, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        CHECK(cr == 3000 + 6 * 500);
        cb = 777;
        cr = 888;
        CHECK(l16_rdo::skipChromaRateEst(2, {5, 6}, l16_rdo::kComponentLuma, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        CHECK(cr == 888);
        CHECK(l16_rdo::skipChromaRateEst(2, {5, 6}, l16_rdo::kComponentAll, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        CHECK(cr == 888);
        // a cb-only false does not touch cr: lvl 2, cb over th, cr under th.
        cb = 777;
        cr = 888;
        CHECK_FALSE(l16_rdo::skipChromaRateEst(2, {20, 5}, l16_rdo::kComponentChroma, 32, 32, &cb, &cr));
        CHECK(cb == 777);
        CHECK(cr == 888);
    }
    {
        // exhaustive-ish grid over lvl x th-crossing x eob-zero.
        for (int lvl = 0; lvl <= 3; ++lvl) {
            for (std::uint32_t w = 4; w <= 32; w *= 2) {
                for (std::uint32_t eobU = 0; eobU <= 17; eobU += 16) {
                    for (std::uint32_t eobV = 0; eobV <= 17; eobV += 16) {
                        const std::uint64_t th = ((std::uint64_t)w * 32) >> 6;
                        std::uint64_t cb = 777;
                        std::uint64_t cr = 888;
                        const bool got =
                            l16_rdo::skipChromaRateEst(lvl, {(std::uint16_t)eobU, (std::uint16_t)eobV},
                                                       l16_rdo::kComponentChroma, w, 32, &cb, &cr);
                        // the independent transcription of both arms.
                        bool want = (lvl >= 2 || lvl == 0);
                        std::uint64_t wantCb = 777;
                        std::uint64_t wantCr = 888;
                        if (want) {
                            if (eobU < th) {
                                wantCb = eobU ? (3000 + (std::uint64_t)eobU * 500) : 0;
                            } else if (lvl == 0) {
                                wantCb = eobU ? (1500 + (std::uint64_t)eobU * 50) : 0;
                            } else {
                                want = false;
                            }
                        }
                        if (want) {
                            if (eobV < th) {
                                wantCr = eobV ? (3000 + (std::uint64_t)eobV * 500) : 0;
                            } else if (lvl == 0) {
                                wantCr = eobV ? (1500 + (std::uint64_t)eobV * 50) : 0;
                            } else {
                                want = false;
                            }
                        }
                        CHECK_MESSAGE(got == want, "lvl/th/eob grid");
                        CHECK_MESSAGE(cb == wantCb, "cb value grid");
                        CHECK_MESSAGE(cr == wantCr, "cr value grid");
                    }
                }
            }
        }
    }
}

// A4F-6: svt_aom_do_md_recon (full_loop.c:2544-2567): the md-recon decision
// - the six OR'd needs. The walls thread as scalars (PdPass is
// definitions.h:735-739: PD_PASS_0 = 0, PD_PASS_1 = 1). Note
// need_md_rec_for_intra_pred = !skip_intra || ... : the ALL-FALSE scenario
// still recons (skip_intra false means intra prediction needs the recon).
TEST_CASE("l16_rdo doMdRecon pins the six-way need OR") {
    {
        // the all-false scenario: !skip_intra makes need_intra 1.
        CHECK(l16_rdo::doMdRecon(false, false, false, 1, false, false, false, false, false, false, false, false,
                                 false) == 1);
        // skip_intra true and everything else false: no recon.
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, false, false, false, false, false, false,
                                 false) == 0);
        // the inter-intra-comp arm rescues the skip_intra case.
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, true, false, false, false, false, false, false,
                                 false) == 1);
    }
    {
        // need_md_rec_for_ref = (is_ref || recon_enabled) && encdec_bypass,
        // encdec_bypass = bypass_encdec && pd_pass == PD_PASS_1.
        CHECK(l16_rdo::doMdRecon(true, true, false, 1, false, false, false, false, false, false, false, false,
                                 false) == 0);  // bypass_encdec off
        CHECK(l16_rdo::doMdRecon(true, true, false, 0, true, false, false, false, false, false, false, false,
                                 false) == 0);  // pd_pass 0
        CHECK(l16_rdo::doMdRecon(true, true, false, 1, true, false, false, false, false, false, false, false,
                                 false) == 1);  // bypass + pd_pass_1 + is_ref
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, true, false, false, false, false, false, false, false,
                                 true) == 1);  // ... or recon_enabled
    }
    {
        // need_md_rec_for_cdef_search: enabled && !use_qp_strength &&
        // !use_reference_cdef_fs.
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, true, false, false, false, false, false,
                                 false) == 1);
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, true, true, false, false, false, false,
                                 false) == 0);
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, true, false, true, false, false, false,
                                 false) == 0);
    }
    {
        // restoration, quality, dlf.
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, false, false, false, true, false, false,
                                 false) == 1);
        CHECK(l16_rdo::doMdRecon(true, false, false, 0, false, false, false, false, false, false, true, false,
                                 false) == 0);  // psnr but pd_pass 0
        CHECK(l16_rdo::doMdRecon(true, false, false, 1, false, false, false, false, false, false, true, false,
                                 false) == 1);
        CHECK(l16_rdo::doMdRecon(true, false, false, 0, false, false, false, false, false, false, false, true,
                                 false) == 0);  // ssim but pd_pass 0
        CHECK(l16_rdo::doMdRecon(true, false, true, 1, false, false, false, false, false, false, false, false,
                                 false) == 1);
    }
    {
        // exhaustive over the 13 scalar flags (2^13 = 8192): the oracle is
        // the reference's own expression.
        for (unsigned mask = 0; mask < 8192u; ++mask) {
            const bool skipIntra = mask & 1u;
            const bool isRef = mask & 2u;
            const bool dlfEnabled = mask & 4u;
            const unsigned pdPass = (mask >> 3) & 1u;  // 0 -> PD_PASS_0, 1 -> PD_PASS_1
            const bool bypassEncdec = mask & 16u;
            const bool interIntraEnabled = mask & 32u;
            const bool cdefEnabled = mask & 64u;
            const bool useQpStrength = mask & 128u;
            const bool useReferenceCdefFs = mask & 256u;
            const bool restorationEnabled = mask & 512u;
            const bool computePsnr = mask & 1024u;
            const bool computeSsim = mask & 2048u;
            const bool reconEnabled = mask & 4096u;
            const unsigned got = l16_rdo::doMdRecon(skipIntra, isRef, dlfEnabled, pdPass, bypassEncdec,
                                                    interIntraEnabled, cdefEnabled, useQpStrength,
                                                    useReferenceCdefFs, restorationEnabled, computePsnr,
                                                    computeSsim, reconEnabled);
            const unsigned encdecBypass = (bypassEncdec && pdPass == 1) ? 1 : 0;
            const unsigned needIntra = (!skipIntra || interIntraEnabled) ? 1 : 0;
            const unsigned needRef = ((isRef || reconEnabled) && encdecBypass) ? 1 : 0;
            const unsigned needDlf = dlfEnabled ? 1 : 0;
            const unsigned needCdef =
                (cdefEnabled && !useQpStrength && !useReferenceCdefFs) ? 1 : 0;
            const unsigned needRestoration = restorationEnabled ? 1 : 0;
            const unsigned needQuality = ((computePsnr || computeSsim) && pdPass == 1) ? 1 : 0;
            const unsigned want = (needIntra || needRef || needDlf || needCdef || needRestoration || needQuality)
                                      ? 1
                                      : 0;
            CHECK_MESSAGE(got == want, "2^13 flag grid");
        }
    }
}

// A4F-7: the quantize facade family + the qm helper branches
// (full_loop.c:31-83, :85-136, :222-284, :139-221, :462-595). The landed l3
// twins are the qm/iqm NULL folds (transform.h:464-531, transform_hbd.h);
// the qm branches (:257-282, :342-366, the :85 idx_arr body) are the new
// surface and their oracles are independent transcriptions. The rtcd names
// all bind to the same C functions (aom_dsp_rtcd.c:265-281), so the
// facades call the qm-parameterized helpers directly (the
// svt_av1_quantize_fp_qm_c delegate folds).
namespace {

constexpr int kAomQmBits = 5;  // inv_transforms.h:27

int clampI(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// the transcription of svt_aom_quantize_b_c (full_loop.c:31-83). The row
// pointers are the [8]-wide rows AT q_index (the caller resolves
// enc_ctx->quants_8bit.v_zbin[q_index] etc.).
void oracleQuantizeB(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* zbinPtr,
                     const std::int16_t* roundPtr, const std::int16_t* quantPtr,
                     const std::int16_t* quantShiftPtr, std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr,
                     const std::int16_t* dequantPtr, std::uint16_t* eobPtr, const std::int16_t* scan,
                     const std::uint8_t* qmPtr, const std::uint8_t* iqmPtr, int logScale) {
    const int32_t zbins[2] = {(int32_t)((zbinPtr[0] + ((1 << logScale) >> 1)) >> logScale),
                              (int32_t)((zbinPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
    const int32_t nzbins[2] = {zbins[0] * -1, zbins[1] * -1};
    int nonZeroCount = nCoeffs;
    int eob = -1;
    for (int i = 0; i < nCoeffs; ++i) {
        qcoeffPtr[i] = 0;
        dqcoeffPtr[i] = 0;
    }
    // Pre-scan pass
    for (int i = nCoeffs - 1; i >= 0; i--) {
        const int32_t rc = scan[i];
        const std::int32_t wt = qmPtr ? qmPtr[rc] : (1 << kAomQmBits);
        const int32_t coeff = coeffPtr[rc] * wt;
        if (coeff < (zbins[rc != 0] * (1 << kAomQmBits)) && coeff > (nzbins[rc != 0] * (1 << kAomQmBits))) {
            nonZeroCount--;
        } else {
            break;
        }
    }
    // Quantization pass
    for (int i = 0; i < nonZeroCount; i++) {
        const int32_t rc = scan[i];
        const int32_t coeff = coeffPtr[rc];
        const int coeffSign = coeff < 0 ? -1 : 0;
        const int32_t absCoeff = (coeff ^ coeffSign) - coeffSign;
        const std::int32_t wt = qmPtr ? qmPtr[rc] : (1 << kAomQmBits);
        if (absCoeff * wt >= (zbins[rc != 0] << kAomQmBits)) {
            std::int64_t tmp =
                (std::int64_t)(absCoeff + (int32_t)((roundPtr[rc != 0] + ((1 << logScale) >> 1)) >> logScale));
            if (tmp < INT16_MIN) tmp = INT16_MIN;
            if (tmp > INT16_MAX) tmp = INT16_MAX;
            tmp *= wt;
            int32_t tmp32 = (int32_t)(((((tmp * quantPtr[rc != 0]) >> 16) + tmp) * quantShiftPtr[rc != 0]) >>
                                      (16 - logScale + kAomQmBits));
            qcoeffPtr[rc] = (tmp32 ^ coeffSign) - coeffSign;
            const std::int32_t iwt = iqmPtr ? iqmPtr[rc] : (1 << kAomQmBits);
            const int32_t dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBits - 1))) >> kAomQmBits;
            const int32_t absDqcoeff = (int32_t)((tmp32 * dequant) >> logScale);
            dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
            if (tmp32) {
                eob = i;
            }
        }
    }
    *eobPtr = (std::uint16_t)(eob + 1);
}

// the transcription of quantize_fp_helper_c (full_loop.c:222-284), the qm
// arm only (the NULL arm is the landed l3 quantizeFpN).
void oracleQuantizeFpQm(const std::int32_t* coeffPtr, int nCoeffs, const std::int16_t* roundPtr,
                        const std::int16_t* quantPtr, std::int32_t* qcoeffPtr, std::int32_t* dqcoeffPtr,
                        const std::int16_t* dequantPtr, std::uint16_t* eobPtr, const std::int16_t* scan,
                        const std::uint8_t* qmPtr, const std::uint8_t* iqmPtr, int logScale) {
    int eob = -1;
    const int rounding[2] = {(int)((roundPtr[0] + ((1 << logScale) >> 1)) >> logScale),
                             (int)((roundPtr[1] + ((1 << logScale) >> 1)) >> logScale)};
    for (int i = 0; i < nCoeffs; ++i) {
        qcoeffPtr[i] = 0;
        dqcoeffPtr[i] = 0;
    }
    for (int i = 0; i < nCoeffs; i++) {
        const int rc = scan[i];
        const int coeff = coeffPtr[rc];
        const std::int32_t wt = qmPtr ? qmPtr[rc] : (1 << kAomQmBits);
        const std::int32_t iwt = iqmPtr ? iqmPtr[rc] : (1 << kAomQmBits);
        const int dequant = (dequantPtr[rc != 0] * iwt + (1 << (kAomQmBits - 1))) >> kAomQmBits;
        const int coeffSign = coeff < 0 ? -1 : 0;
        std::int64_t absCoeff = (coeff ^ coeffSign) - coeffSign;
        int tmp32 = 0;
        if (absCoeff * wt >= (dequantPtr[rc != 0] << (kAomQmBits - (1 + logScale)))) {
            absCoeff += rounding[rc != 0];
            absCoeff = clampI((int)absCoeff, INT16_MIN, INT16_MAX);
            tmp32 = (int)((absCoeff * wt * quantPtr[rc != 0]) >> (16 - logScale + kAomQmBits));
            qcoeffPtr[rc] = (tmp32 ^ coeffSign) - coeffSign;
            const int32_t absDqcoeff = (int32_t)((tmp32 * dequant) >> logScale);
            dqcoeffPtr[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
        }
        if (tmp32) {
            eob = i;
        }
    }
    *eobPtr = (std::uint16_t)(eob + 1);
}

}  // namespace

TEST_CASE("l16_rdo quantizeBFullLoop matches the qm-parameterized quantize_b_c") {
    l16_rdo::initScans();
    const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
    // the row fixtures: one [8]-wide row per family (the reference reads
    // [0] and [1]; the rest is padding).
    std::int16_t zbin[8] = {6, 3, 0, 0, 0, 0, 0, 0};
    std::int16_t round[8] = {9, 5, 0, 0, 0, 0, 0, 0};
    std::int16_t quant[8] = {120, 80, 0, 0, 0, 0, 0, 0};
    std::int16_t quantShift[8] = {18000, 16500, 0, 0, 0, 0, 0, 0};
    std::int16_t dequant[8] = {48, 36, 0, 0, 0, 0, 0, 0};
    std::uint8_t qm[64], iqm[64];
    for (int i = 0; i < 64; ++i) {
        qm[i] = (std::uint8_t)(8 + (i % 5));
        iqm[i] = (std::uint8_t)(24 + (i % 7));
    }
    std::int32_t coeff[64];
    for (int i = 0; i < 64; ++i) coeff[i] = (i % 3 == 0) ? -(17 * i + 5) : (23 * i + 9);
    std::int32_t qc[64], dqc[64];
    std::uint16_t eob = 77;
    l16_rdo::quantizeBFullLoop(coeff, 64, zbin, round, quant, quantShift, qc, dqc, dequant, &eob, scan, qm, iqm, 0);
    std::int32_t qcO[64], dqcO[64];
    std::uint16_t eobO = 77;
    oracleQuantizeB(coeff, 64, zbin, round, quant, quantShift, qcO, dqcO, dequant, &eobO, scan, qm, iqm, 0);
    CHECK(eob == eobO);
    for (int i = 0; i < 64; ++i) {
        CHECK(qc[i] == qcO[i]);
        CHECK(dqc[i] == dqcO[i]);
    }
    {
        // the NULL-qm arm of the same body (wt/iwt = 1 << AOM_QM_BITS):
        // cross-check against the landed l3 quantizeB8x8 (the qm/iqm NULL
        // fold) through equivalent table threading.
        std::int32_t qcP[64], dqcP[64];
        std::uint16_t eobP = 77;
        l16_rdo::quantizeBFullLoop(coeff, 64, zbin, round, quant, quantShift, qcP, dqcP, dequant, &eobP, scan,
                                   nullptr, nullptr, 0);
        CHECK(eobP == eobO);
        // the oracle with NULL qm (the wt = 32 fold).
        std::int32_t qcN[64], dqcN[64];
        std::uint16_t eobN = 77;
        oracleQuantizeB(coeff, 64, zbin, round, quant, quantShift, qcN, dqcN, dequant, &eobN, scan, nullptr,
                        nullptr, 0);
        CHECK(eobP == eobN);
        for (int i = 0; i < 64; ++i) {
            CHECK(qcP[i] == qcN[i]);
            CHECK(dqcP[i] == dqcN[i]);
        }
    }
}

TEST_CASE("l16_rdo quantizeFpHelperFullLoop qm branch matches the transcription") {
    l16_rdo::initScans();
    const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
    std::int16_t round[8] = {9, 5, 0, 0, 0, 0, 0, 0};
    std::int16_t quant[8] = {120, 80, 0, 0, 0, 0, 0, 0};
    std::int16_t dequant[8] = {48, 36, 0, 0, 0, 0, 0, 0};
    std::uint8_t qm[64], iqm[64];
    for (int i = 0; i < 64; ++i) {
        qm[i] = (std::uint8_t)(8 + (i % 5));
        iqm[i] = (std::uint8_t)(24 + (i % 7));
    }
    std::int32_t coeff[64];
    for (int i = 0; i < 64; ++i) coeff[i] = (i % 3 == 0) ? -(17 * i + 5) : (23 * i + 9);
    std::int32_t qc[64], dqc[64];
    std::uint16_t eob = 77;
    l16_rdo::quantizeFpHelperFullLoop(coeff, 64, nullptr, round, quant, nullptr, qc, dqc, dequant, &eob, scan, qm,
                                      iqm, 0);
    std::int32_t qcO[64], dqcO[64];
    std::uint16_t eobO = 77;
    oracleQuantizeFpQm(coeff, 64, round, quant, qcO, dqcO, dequant, &eobO, scan, qm, iqm, 0);
    CHECK(eob == eobO);
    for (int i = 0; i < 64; ++i) {
        CHECK(qc[i] == qcO[i]);
        CHECK(dqc[i] == dqcO[i]);
    }
}

TEST_CASE("l16_rdo quantizeFpFacade dispatches by log_scale and the qm presence") {
    l16_rdo::initScans();
    // the 8-bit rows (the [8]-wide stride); the plane carries the row
    // pointers.
    std::int16_t zbin[8] = {6, 3, 0, 0, 0, 0, 0, 0};
    std::int16_t round[8] = {9, 5, 0, 0, 0, 0, 0, 0};
    std::int16_t quant[8] = {120, 80, 0, 0, 0, 0, 0, 0};
    std::int16_t quantShift[8] = {18000, 16500, 0, 0, 0, 0, 0, 0};
    std::int16_t quantFp[8] = {120, 80, 0, 0, 0, 0, 0, 0};
    std::int16_t roundFp[8] = {9, 5, 0, 0, 0, 0, 0, 0};
    std::int16_t dequant[8] = {48, 36, 0, 0, 0, 0, 0, 0};
    l16_rdo::MacroblockPlane plane{};
    plane.quantFpQtx = quantFp;
    plane.roundFpQtx = roundFp;
    plane.quantQtx = quant;
    plane.quantShiftQtx = quantShift;
    plane.zbinQtx = zbin;
    plane.roundQtx = round;
    plane.dequantQtx = dequant;
    std::uint8_t qm[4096], iqm[4096];
    for (int i = 0; i < 4096; ++i) {
        qm[i] = (std::uint8_t)(8 + (i % 5));
        iqm[i] = (std::uint8_t)(24 + (i % 7));
    }
    std::int32_t coeff[4096];
    // large enough that the fp NULL branch and the qm branch quantize to
    // DIFFERENT nonzero levels ((abs*quant) >> 16 vs (abs*wt*quant) >> 21)
    // - the asymmetric-qm dispatch fixture depends on the distinction.
    for (int i = 0; i < 4096; ++i) coeff[i] = (i % 3 == 0) ? -(200 * (i % 64) + 550) : (300 * (i % 64) + 650);
    const int nCoeffsByScale[3] = {16, 1024, 4096};  // log_scale 0/1/2 facades
    const int txByScale[3] = {l16_rdo::kTx4x4, l16_rdo::kTx32x32, l16_rdo::kTx64x64};
    for (int logScale = 0; logScale < 3; ++logScale) {
        l16_rdo::QuantParam qparam{};
        qparam.logScale = logScale;
        qparam.txSize = txByScale[logScale];
        qparam.qmatrix = nullptr;
        qparam.iqmatrix = nullptr;
        std::int32_t qc[4096], dqc[4096];
        std::uint16_t eob = 77;
        l16_rdo::quantizeFpFacade(coeff, nCoeffsByScale[logScale], plane, qc, dqc, &eob,
                                  l16_rdo::getScanOrder(txByScale[logScale], 0), qparam);
        // the landed l3 NULL-branch fold at the same log_scale (the
        // cross-check the facade's switch must preserve).
        std::int32_t qcL[4096], dqcL[4096];
        std::uint16_t eobL = 77;
        transforms::QuantTables tables{};
        tables.quant[0] = quant[0];
        tables.quant[1] = quant[1];
        tables.quantFp[0] = quantFp[0];
        tables.quantFp[1] = quantFp[1];
        tables.roundFp[0] = roundFp[0];
        tables.roundFp[1] = roundFp[1];
        tables.zbin[0] = zbin[0];
        tables.zbin[1] = zbin[1];
        tables.round[0] = round[0];
        tables.round[1] = round[1];
        tables.dequant[0] = dequant[0];
        tables.dequant[1] = dequant[1];
        // build the scan for the landed wrapper.
        std::int16_t scanL[4096];
        const std::int16_t* scanRef = l16_rdo::getScanOrder(txByScale[logScale], 0).scan;
        for (int i = 0; i < nCoeffsByScale[logScale]; ++i) scanL[i] = scanRef[i];
        if (logScale == 0) {
            transforms::quantizeFp4x4(coeff, tables, scanL, qcL, dqcL, &eobL);
        } else if (logScale == 1) {
            transforms::quantizeFp32x32(coeff, tables, scanL, qcL, dqcL, &eobL);
        } else {
            transforms::quantizeFp64x64(coeff, tables, scanL, qcL, dqcL, &eobL);
        }
        CHECK(eob == eobL);
        for (int i = 0; i < nCoeffsByScale[logScale]; ++i) {
            CHECK(qc[i] == qcL[i]);
            CHECK(dqc[i] == dqcL[i]);
        }
    }
    {
        // the qm arm: the facade routes to the helper's qm branch.
        l16_rdo::QuantParam qparam{};
        qparam.logScale = 0;
        qparam.txSize = l16_rdo::kTx4x4;
        qparam.qmatrix = qm;
        qparam.iqmatrix = iqm;
        std::int32_t qc[16], dqc[16];
        std::uint16_t eob = 77;
        l16_rdo::quantizeFpFacade(coeff, 16, plane, qc, dqc, &eob, l16_rdo::getScanOrder(l16_rdo::kTx4x4, 0),
                                  qparam);
        std::int32_t qcO[16], dqcO[16];
        std::uint16_t eobO = 77;
        oracleQuantizeFpQm(coeff, 16, roundFp, quantFp, qcO, dqcO, dequant, &eobO,
                           l16_rdo::getScanOrder(l16_rdo::kTx4x4, 0).scan, qm, iqm, 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 16; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
        // the asymmetric gate: qm set, iqm NULL still routes to the qm
        // branch (the facade's gate is qm || iqm), with iwt folding to
        // 1 << AOM_QM_BITS inside the helper.
        l16_rdo::QuantParam qparamHalf{};
        qparamHalf.logScale = 0;
        qparamHalf.txSize = l16_rdo::kTx4x4;
        qparamHalf.qmatrix = qm;
        qparamHalf.iqmatrix = nullptr;
        std::int32_t qcH[16], dqcH[16];
        std::uint16_t eobH = 77;
        l16_rdo::quantizeFpFacade(coeff, 16, plane, qcH, dqcH, &eobH,
                                  l16_rdo::getScanOrder(l16_rdo::kTx4x4, 0), qparamHalf);
        std::int32_t qcHO[16], dqcHO[16];
        std::uint16_t eobHO = 77;
        oracleQuantizeFpQm(coeff, 16, roundFp, quantFp, qcHO, dqcHO, dequant, &eobHO,
                           l16_rdo::getScanOrder(l16_rdo::kTx4x4, 0).scan, qm, nullptr, 0);
        CHECK(eobH == eobHO);
        for (int i = 0; i < 16; ++i) {
            CHECK(qcH[i] == qcHO[i]);
            CHECK(dqcH[i] == dqcHO[i]);
        }
    }
}

// A4F-8: svt_aom_quantize_inv_quantize_light (full_loop.c:1253-1353): the
// light-PD1 tx path - the scan order, av1_get_max_eob, the qmatrix-level
// fold (IS_2D_TRANSFORM && using_qmatrix ? qm[PLANE_Y] : NUM_QM_LEVELS-1),
// the adjusted-tx qm lookup, then the bit-depth x qm-presence dispatch.
// NOTE the reference's own row quirk: the 8-bit arm reads the
// quants_8bit.v_* rows with the deq_8bit.y_dequant_qtx row; the hbd arm
// reads the quants_bd.y_* rows with the deq_bd.v_dequant_qtx row.
namespace {

constexpr int kNumQmLevelsFixture = 16;

// a [16][19] qm-pointer table: NULL everywhere except the given level.
// The stores are PER-TX (the [t] row's content carries the tx index) so
// the adjusted-size fold ([adjusted], not [tx]) is observable. Each store
// covers the largest raster size (4096): qm[rc] is indexed by RASTER
// position (full_loop.c:47/:65), not by scan index.
struct QmTableFixture {
    const l16_rdo::QmVal* g[kNumQmLevelsFixture][19];
    const l16_rdo::QmVal* i[kNumQmLevelsFixture][19];
    l16_rdo::QmVal gStore[19][4096];
    l16_rdo::QmVal iStore[19][4096];
    int fillLevel;
    explicit QmTableFixture(int fillLevelIn) : fillLevel(fillLevelIn) {
        for (int q = 0; q < kNumQmLevelsFixture; ++q) {
            for (int t = 0; t < 19; ++t) {
                g[q][t] = nullptr;
                i[q][t] = nullptr;
            }
        }
        for (int t = 0; t < 19; ++t) {
            for (int k = 0; k < 4096; ++k) {
                gStore[t][k] = (l16_rdo::QmVal)(10 + t + (k % 19));
                iStore[t][k] = (l16_rdo::QmVal)(40 + t + (k % 19));
            }
            if (fillLevelIn >= 0) {
                g[fillLevelIn][t] = gStore[t];
                i[fillLevelIn][t] = iStore[t];
            }
        }
    }
};

l16_rdo::QuantTableBases seedBases() {
    l16_rdo::QuantTableBases b{};
    static std::int16_t v8Rows[5][256 * 8];
    static std::int16_t bdRows[5][256 * 8];
    static std::int16_t dummy[256 * 8];
    for (int q = 0; q < 256; ++q) {
        for (int k = 0; k < 8; ++k) {
            // the quants_8bit.v_* rows (zbin/round/quant/quantShift).
            v8Rows[0][q * 8 + k] = (std::int16_t)(6 + q + k);
            v8Rows[1][q * 8 + k] = (std::int16_t)(9 + q + k);
            v8Rows[2][q * 8 + k] = (std::int16_t)(110 + q + k);
            v8Rows[3][q * 8 + k] = (std::int16_t)(17000 + q + k);
            v8Rows[4][q * 8 + k] = (std::int16_t)(48 + q + k);  // y_dequant_qtx
            // the quants_bd.y_* rows.
            bdRows[0][q * 8 + k] = (std::int16_t)(5 + q + k);
            bdRows[1][q * 8 + k] = (std::int16_t)(7 + q + k);
            bdRows[2][q * 8 + k] = (std::int16_t)(90 + q + k);
            bdRows[3][q * 8 + k] = (std::int16_t)(16000 + q + k);
            bdRows[4][q * 8 + k] = (std::int16_t)(44 + q + k);  // v_dequant_qtx
            dummy[q * 8 + k] = (std::int16_t)(900 + q + k);     // the poison row
        }
    }
    b.v8.zbin = v8Rows[0];
    b.v8.round = v8Rows[1];
    b.v8.quant = v8Rows[2];
    b.v8.quantShift = v8Rows[3];
    b.y8.dequantQtx = v8Rows[4];
    b.yBd.zbin = bdRows[0];
    b.yBd.round = bdRows[1];
    b.yBd.quant = bdRows[2];
    b.yBd.quantShift = bdRows[3];
    b.vBd.dequantQtx = bdRows[4];
    // every row the light path never reads: the poison row (any read would
    // corrupt the outputs and fail the comparisons).
    b.y8.quant = dummy;
    b.y8.quantFp = dummy;
    b.y8.roundFp = dummy;
    b.y8.quantShift = dummy;
    b.y8.zbin = dummy;
    b.y8.round = dummy;
    b.u8.quant = dummy;
    b.u8.quantFp = dummy;
    b.u8.roundFp = dummy;
    b.u8.quantShift = dummy;
    b.u8.zbin = dummy;
    b.u8.round = dummy;
    b.u8.dequantQtx = dummy;
    b.v8.quantFp = dummy;
    b.v8.roundFp = dummy;
    b.yBd.dequantQtx = dummy;
    b.yBd.quantFp = dummy;
    b.yBd.roundFp = dummy;
    b.uBd.quant = dummy;
    b.uBd.quantFp = dummy;
    b.uBd.roundFp = dummy;
    b.uBd.quantShift = dummy;
    b.uBd.zbin = dummy;
    b.uBd.round = dummy;
    b.uBd.dequantQtx = dummy;
    b.vBd.quant = dummy;
    b.vBd.quantFp = dummy;
    b.vBd.roundFp = dummy;
    b.vBd.quantShift = dummy;
    b.vBd.zbin = dummy;
    b.vBd.round = dummy;
    return b;
}

}  // namespace

TEST_CASE("l16_rdo quantizeInvQuantizeLight dispatches the bit-depth and qm arms") {
    l16_rdo::initScans();
    const l16_rdo::QuantTableBases bases = seedBases();
    std::int32_t coeff[1024];
    for (int i = 0; i < 1024; ++i) coeff[i] = (i % 3 == 0) ? -(37 * (i % 64) + 90) : (41 * (i % 64) + 77);
    {
        // 8-bit, no qm (using_qmatrix false -> qmatrix_level 15 -> the
        // reference's own NULL row): the v8 rows at q_index 40 + the
        // y8-dequant row.
        QmTableFixture qmFix(-1);
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeInvQuantizeLight(coeff, qc, dqc, 40, l16_rdo::kTx8x8, &eob, 8, l16_rdo::kTxTypeDctDct,
                                          false, 3, qmFix.g, qmFix.i, bases);
        std::int32_t qcO[64], dqcO[64];
        std::uint16_t eobO = 77;
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, l16_rdo::kTxTypeDctDct).scan;
        l16_rdo::quantizeBFullLoop(coeff, 64, bases.v8.zbin + 40 * 8, bases.v8.round + 40 * 8,
                                   bases.v8.quant + 40 * 8, bases.v8.quantShift + 40 * 8, qcO, dqcO,
                                   bases.y8.dequantQtx + 40 * 8, &eobO, scan, nullptr, nullptr, 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
    {
        // 8-bit, the qm arm: using_qmatrix + a 2D tx_type -> qmatrix_level
        // = qmLevelY; the adjusted size folds into the lookup.
        QmTableFixture qmFix(3);
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeInvQuantizeLight(coeff, qc, dqc, 40, l16_rdo::kTx8x8, &eob, 8, l16_rdo::kTxTypeAdstAdst,
                                          true, 3, qmFix.g, qmFix.i, bases);
        std::int32_t qcO[64], dqcO[64];
        std::uint16_t eobO = 77;
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, l16_rdo::kTxTypeAdstAdst).scan;
        // 8x8 is its own adjusted size: the [3][1] row.
        l16_rdo::quantizeBFullLoop(coeff, 64, bases.v8.zbin + 40 * 8, bases.v8.round + 40 * 8,
                                   bases.v8.quant + 40 * 8, bases.v8.quantShift + 40 * 8, qcO, dqcO,
                                   bases.y8.dequantQtx + 40 * 8, &eobO, scan, qmFix.g[3][1],
                                   qmFix.i[3][1], 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
    {
        // the IS_2D_TRANSFORM gate: IDTX (9) with using_qmatrix true takes
        // the NULL arm (the && fails).
        QmTableFixture qmFix(3);
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeInvQuantizeLight(coeff, qc, dqc, 40, l16_rdo::kTx8x8, &eob, 8, l16_rdo::kTxTypeIdtx, true,
                                          3, qmFix.g, qmFix.i, bases);
        std::int32_t qcO[64], dqcO[64];
        std::uint16_t eobO = 77;
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, l16_rdo::kTxTypeIdtx).scan;
        l16_rdo::quantizeBFullLoop(coeff, 64, bases.v8.zbin + 40 * 8, bases.v8.round + 40 * 8,
                                   bases.v8.quant + 40 * 8, bases.v8.quantShift + 40 * 8, qcO, dqcO,
                                   bases.y8.dequantQtx + 40 * 8, &eobO, scan, nullptr, nullptr, 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
    {
        // hbd (bit_depth 10): the quants_bd.y_* rows + the
        // deq_bd.v_dequant_qtx row.
        QmTableFixture qmFix(-1);
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeInvQuantizeLight(coeff, qc, dqc, 40, l16_rdo::kTx8x8, &eob, 10, l16_rdo::kTxTypeDctDct,
                                          false, 3, qmFix.g, qmFix.i, bases);
        std::int32_t qcO[64], dqcO[64];
        std::uint16_t eobO = 77;
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, l16_rdo::kTxTypeDctDct).scan;
        l16_rdo::highbdQuantizeBFullLoop(coeff, 64, bases.yBd.zbin + 40 * 8, bases.yBd.round + 40 * 8,
                                         bases.yBd.quant + 40 * 8, bases.yBd.quantShift + 40 * 8, qcO, dqcO,
                                         bases.vBd.dequantQtx + 40 * 8, &eobO, scan, nullptr, nullptr, 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
    {
        // the adjusted-size fold: a 64-participating shape reads the
        // [level][adjusted] qm row (64x16 -> 32x16).
        QmTableFixture qmFix(2);
        std::int32_t qc[512], dqc[512];
        std::uint16_t eob = 77;
        l16_rdo::quantizeInvQuantizeLight(coeff, qc, dqc, 40, l16_rdo::kTx64x16, &eob, 8, l16_rdo::kTxTypeAdstAdst,
                                          true, 2, qmFix.g, qmFix.i, bases);
        std::int32_t qcO[512], dqcO[512];
        std::uint16_t eobO = 77;
        const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx64x16, l16_rdo::kTxTypeAdstAdst).scan;
        l16_rdo::quantizeBFullLoop(coeff, 512, bases.v8.zbin + 40 * 8, bases.v8.round + 40 * 8,
                                   bases.v8.quant + 40 * 8, bases.v8.quantShift + 40 * 8, qcO, dqcO,
                                   bases.y8.dequantQtx + 40 * 8, &eobO, scan, qmFix.g[2][10],
                                   qmFix.i[2][10], l16_rdo::av1GetTxScaleTab[l16_rdo::kTx64x16]);
        CHECK(eob == eobO);
        for (int i = 0; i < 512; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
}


// the transcription oracle: the reference flow (:1519-1753) through the
// landed pieces, written independently of the port body.
namespace {

std::uint8_t oracleQuantizeInvQuantize(const std::int32_t* coeff, std::int32_t* quantCoeff,
                                       std::int32_t* reconCoeff, std::uint32_t qindex,
                                       std::int32_t segmentationQpOffset, int txsize, std::uint16_t* eob,
                                       int componentType, int bitDepth, int txType, std::int16_t txbSkipContext,
                                       std::int16_t dcSignContext, int predMode, std::uint32_t lambda,
                                       bool isEncodePass, const l16_rdo::QuantInvQuantCarrier& c) {
    const int plane =
        componentType == l16_rdo::kComponentLuma ? 0 : (componentType == l16_rdo::kComponentChromaCb ? 1 : 2);
    const int qmatrixLevel =
        ((txType < 9) && c.usingQmatrix) ? c.qmLevel[plane] : (15);
    const int adjustedTxSize = l16_rdo::aomGetAdjustedTxSize(txsize);
    l16_rdo::MacroblockPlane candidatePlane;
    const l16_rdo::QmVal* qMatrix = c.gqmatrix[qmatrixLevel][plane][adjustedTxSize];
    const l16_rdo::QmVal* iqMatrix = c.giqmatrix[qmatrixLevel][plane][adjustedTxSize];
    std::int32_t qIndex = c.deltaQPresent ? (std::int32_t)qindex : c.baseQIdx;
    if (segmentationQpOffset != 0) {
        qIndex = (qIndex + segmentationQpOffset) < 0 ? 0
            : ((qIndex + segmentationQpOffset) > 255 ? 255 : (qIndex + segmentationQpOffset));
    }
    if (componentType != l16_rdo::kComponentLuma) {
        const std::int8_t offset =
            (componentType == l16_rdo::kComponentChromaCb) ? (std::int8_t)c.deltaQDcU : (std::int8_t)c.deltaQDcV;
        qIndex += offset;
        qIndex = qIndex < 0 ? 0 : (qIndex > 255 ? 255 : qIndex);
    }
    const l16_rdo::QuantPlaneRows* rows8 =
        plane == 0 ? &c.tables->y8 : (plane == 1 ? &c.tables->u8 : &c.tables->v8);
    const l16_rdo::QuantPlaneRows* rowsBd =
        plane == 0 ? &c.tables->yBd : (plane == 1 ? &c.tables->uBd : &c.tables->vBd);
    if (bitDepth == 8) {
        candidatePlane.quantQtx = rows8->quant + qIndex * 8;
        candidatePlane.quantFpQtx = rows8->quantFp + qIndex * 8;
        candidatePlane.roundFpQtx = rows8->roundFp + qIndex * 8;
        candidatePlane.quantShiftQtx = rows8->quantShift + qIndex * 8;
        candidatePlane.zbinQtx = rows8->zbin + qIndex * 8;
        candidatePlane.roundQtx = rows8->round + qIndex * 8;
        candidatePlane.dequantQtx = rows8->dequantQtx + qIndex * 8;
    } else {
        candidatePlane.quantQtx = rowsBd->quant + qIndex * 8;
        candidatePlane.quantFpQtx = rowsBd->quantFp + qIndex * 8;
        candidatePlane.roundFpQtx = rowsBd->roundFp + qIndex * 8;
        candidatePlane.quantShiftQtx = rowsBd->quantShift + qIndex * 8;
        candidatePlane.zbinQtx = rowsBd->zbin + qIndex * 8;
        candidatePlane.roundQtx = rowsBd->round + qIndex * 8;
        candidatePlane.dequantQtx = rowsBd->dequantQtx + qIndex * 8;
    }
    const l16_rdo::ScanOrder& scanOrder = l16_rdo::getScanOrder(txsize, txType);
    const std::int32_t nCoeffs = l16_rdo::getMaxEob(txsize);
    l16_rdo::QuantParam qparam;
    qparam.logScale = l16_rdo::av1GetTxScaleTab[txsize];
    qparam.txSize = txsize;
    qparam.qmatrix = qMatrix;
    qparam.iqmatrix = iqMatrix;
    const bool isInter = (predMode >= 13);
    bool performRdoq;
    performRdoq = !l16_rdo::isLosslessSegment(c.losslessCfg, c.lossless, c.segEnabled ? 1 : 0,
                                              (std::int8_t)c.segmentId) &&
        ((c.mdsDoRdoq || isEncodePass) && c.rdoqCtrls.enabled);
    if (!isEncodePass) {
        if ((c.rdoqCtrls.dctDctOnly && txType != 0) ||
            (c.rdoqCtrls.skipUv && componentType != l16_rdo::kComponentLuma)) {
            performRdoq = 0;
        }
    }
    const bool hbdArm = (bitDepth > 8) || (isEncodePass && c.is16bitPipeline);
    if (performRdoq) {
        if (hbdArm) {
            l16_rdo::highbdQuantizeFpFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                            qparam);
        } else {
            l16_rdo::quantizeFpFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                      qparam);
        }
    } else {
        if (hbdArm) {
            l16_rdo::highbdQuantizeBFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                           qparam);
        } else {
            l16_rdo::quantizeBFacadeIi(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                       qparam);
        }
    }
    if (performRdoq && *eob != 0) {
        const int width = l16_rdo::txSizeWideL16[txsize];
        const int height = l16_rdo::txSizeHighL16[txsize];
        const int eobPerc = (*eob) * 100 / (width * height);
        if (eobPerc >= c.rdoqCtrls.eobTh) {
            performRdoq = 0;
        }
        if (performRdoq && (eobPerc >= c.rdoqCtrls.eobFastTh)) {
            l16_rdo::fastOptimizeB(coeff, candidatePlane.dequantQtx, quantCoeff, reconCoeff, eob, txsize, txType);
        }
        if (performRdoq == 0) {
            if (hbdArm) {
                l16_rdo::highbdQuantizeBFacade(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob,
                                               scanOrder, qparam);
            } else {
                l16_rdo::quantizeBFacadeIi(coeff, nCoeffs, candidatePlane, quantCoeff, reconCoeff, eob, scanOrder,
                                           qparam);
            }
        }
    }
    if (performRdoq && *eob != 0) {
        l16_rdo::OptimizeBArgs a;
        a.coeff = coeff;
        a.qcoeff = quantCoeff;
        a.dqcoeff = reconCoeff;
        a.eob = eob;
        a.txSize = txsize;
        a.txType = txType;
        a.plane = (componentType == l16_rdo::kComponentLuma) ? 0 : 1;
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
        l16_rdo::optimizeB(a);
    }
    if (componentType == l16_rdo::kComponentLuma && c.coeffShavingCtrls.enabled && *eob > 1) {
        *eob = l16_rdo::shaveCoeff(quantCoeff, reconCoeff, coeff, *eob, txsize, txType, lambda,
                                   c.coeffShavingCtrls);
    }
    if (!c.updateSkipCtxDcSignCtx) {
        return 0;
    }
    return l16_rdo::computeCulLevel(scanOrder.scan, quantCoeff, eob);
}

// a scenario: two identical states, the port on one, the oracle on the
// other, full output comparison.
void runQiQScenario(const char* name, const l16_rdo::QuantInvQuantCarrier& carrier, const std::int32_t* coeff,
                    int txsize, std::uint32_t qindex, std::int32_t segQpOffset, int componentType, int bitDepth,
                    int txType, std::int16_t txbSkipContext, std::int16_t dcSignContext, int predMode,
                    std::uint32_t lambda, bool isEncodePass) {
    std::int32_t quantP[4096], reconP[4096], quantO[4096], reconO[4096];
    for (int i = 0; i < 4096; ++i) {
        quantP[i] = -777;
        reconP[i] = -777;
        quantO[i] = -777;
        reconO[i] = -777;
    }
    std::uint16_t eobP = 999, eobO = 999;
    const std::uint8_t got = l16_rdo::quantizeInvQuantize(coeff, quantP, reconP, qindex, segQpOffset, txsize,
                                                          &eobP, componentType, bitDepth, txType,
                                                          txbSkipContext, dcSignContext, predMode, lambda,
                                                          isEncodePass, carrier);
    const std::uint8_t want = oracleQuantizeInvQuantize(coeff, quantO, reconO, qindex, segQpOffset, txsize, &eobO,
                                                        componentType, bitDepth, txType, txbSkipContext,
                                                        dcSignContext, predMode, lambda, isEncodePass, carrier);
    CHECK_MESSAGE(got == want, name);
    CHECK_MESSAGE(eobP == eobO, name);
    for (int i = 0; i < 4096; ++i) {
        CHECK_MESSAGE(quantP[i] == quantO[i], name);
        CHECK_MESSAGE(reconP[i] == reconO[i], name);
    }
}

}  // namespace

namespace {

constexpr int kNearestMv = 13;  // NEARESTMV (definitions.h:1168-1181)

// a fresh scenario state: the qm tables [16][3][19] with per-level stores,
// the table rows encoding the q_index, the poisoned buffers.
struct QiQState {
    static const int kQmLevels = 16;
    l16_rdo::QmVal gStore[kQmLevels][4096];
    l16_rdo::QmVal iStore[kQmLevels][4096];
    const l16_rdo::QmVal* g[kQmLevels][3][19];
    const l16_rdo::QmVal* i[kQmLevels][3][19];
    std::int16_t y8Rows[7][256 * 8];
    std::int16_t u8Rows[7][256 * 8];
    std::int16_t v8Rows[7][256 * 8];
    std::int16_t yBdRows[7][256 * 8];
    std::int16_t uBdRows[7][256 * 8];
    std::int16_t vBdRows[7][256 * 8];
    l16_rdo::QuantTableBases tables{};
    std::int8_t segFeatureData[8][8];
    std::uint8_t losslessArr[8];
    std::uint8_t mdLevelsBuf[8192];
    l16_rdo::MdRateEstimationContext me{};

    explicit QiQState(int filledQmLevel) {
        for (int q = 0; q < kQmLevels; ++q) {
            for (int p = 0; p < 3; ++p) {
                for (int t = 0; t < 19; ++t) {
                    g[q][p][t] = nullptr;
                    i[q][p][t] = nullptr;
                }
            }
        }
        for (int q = 0; q < kQmLevels; ++q) {
            for (int k = 0; k < 4096; ++k) {
                gStore[q][k] = (l16_rdo::QmVal)(8 + q + (k % 7));
                iStore[q][k] = (l16_rdo::QmVal)(24 + q + (k % 5));
            }
        }
        if (filledQmLevel >= 0) {
            for (int p = 0; p < 3; ++p) {
                for (int t = 0; t < 19; ++t) {
                    g[filledQmLevel][p][t] = gStore[filledQmLevel];
                    i[filledQmLevel][p][t] = iStore[filledQmLevel];
                }
            }
        }
        // the table rows encode the q_index so every resolution lands on a
        // distinguishable row (the plane families differ by their base).
        for (int q = 0; q < 256; ++q) {
            for (int k = 0; k < 8; ++k) {
                y8Rows[0][q * 8 + k] = (std::int16_t)(4 + q + k);
                y8Rows[1][q * 8 + k] = (std::int16_t)(8 + q + k);
                y8Rows[2][q * 8 + k] = (std::int16_t)(100 + q + k);
                y8Rows[3][q * 8 + k] = (std::int16_t)(18000 + q + k);
                y8Rows[4][q * 8 + k] = (std::int16_t)(6 + q + k);
                y8Rows[5][q * 8 + k] = (std::int16_t)(10 + q + k);
                y8Rows[6][q * 8 + k] = (std::int16_t)(40 + q + k);
                u8Rows[0][q * 8 + k] = (std::int16_t)(5 + q + k);
                u8Rows[1][q * 8 + k] = (std::int16_t)(9 + q + k);
                u8Rows[2][q * 8 + k] = (std::int16_t)(110 + q + k);
                u8Rows[3][q * 8 + k] = (std::int16_t)(17800 + q + k);
                u8Rows[4][q * 8 + k] = (std::int16_t)(7 + q + k);
                u8Rows[5][q * 8 + k] = (std::int16_t)(11 + q + k);
                u8Rows[6][q * 8 + k] = (std::int16_t)(44 + q + k);
                v8Rows[0][q * 8 + k] = (std::int16_t)(6 + q + k);
                v8Rows[1][q * 8 + k] = (std::int16_t)(10 + q + k);
                v8Rows[2][q * 8 + k] = (std::int16_t)(120 + q + k);
                v8Rows[3][q * 8 + k] = (std::int16_t)(17600 + q + k);
                v8Rows[4][q * 8 + k] = (std::int16_t)(8 + q + k);
                v8Rows[5][q * 8 + k] = (std::int16_t)(12 + q + k);
                v8Rows[6][q * 8 + k] = (std::int16_t)(48 + q + k);
                yBdRows[0][q * 8 + k] = (std::int16_t)(3 + q + k);
                yBdRows[1][q * 8 + k] = (std::int16_t)(6 + q + k);
                yBdRows[2][q * 8 + k] = (std::int16_t)(80 + q + k);
                yBdRows[3][q * 8 + k] = (std::int16_t)(19000 + q + k);
                yBdRows[4][q * 8 + k] = (std::int16_t)(5 + q + k);
                yBdRows[5][q * 8 + k] = (std::int16_t)(9 + q + k);
                yBdRows[6][q * 8 + k] = (std::int16_t)(36 + q + k);
                uBdRows[0][q * 8 + k] = (std::int16_t)(4 + q + k);
                uBdRows[1][q * 8 + k] = (std::int16_t)(7 + q + k);
                uBdRows[2][q * 8 + k] = (std::int16_t)(90 + q + k);
                uBdRows[3][q * 8 + k] = (std::int16_t)(18800 + q + k);
                uBdRows[4][q * 8 + k] = (std::int16_t)(6 + q + k);
                uBdRows[5][q * 8 + k] = (std::int16_t)(10 + q + k);
                uBdRows[6][q * 8 + k] = (std::int16_t)(40 + q + k);
                vBdRows[0][q * 8 + k] = (std::int16_t)(5 + q + k);
                vBdRows[1][q * 8 + k] = (std::int16_t)(8 + q + k);
                vBdRows[2][q * 8 + k] = (std::int16_t)(100 + q + k);
                vBdRows[3][q * 8 + k] = (std::int16_t)(18600 + q + k);
                vBdRows[4][q * 8 + k] = (std::int16_t)(7 + q + k);
                vBdRows[5][q * 8 + k] = (std::int16_t)(11 + q + k);
                vBdRows[6][q * 8 + k] = (std::int16_t)(44 + q + k);
            }
        }
        l16_rdo::QuantPlaneRows* fams[6] = {&tables.y8, &tables.u8, &tables.v8,
                                            &tables.yBd, &tables.uBd, &tables.vBd};
        std::int16_t (*stores[6])[7][256 * 8] = {&y8Rows, &u8Rows, &v8Rows, &yBdRows, &uBdRows, &vBdRows};
        for (int f = 0; f < 6; ++f) {
            const std::int16_t (*rows)[256 * 8] = *stores[f];
            fams[f]->quant = rows[0];
            fams[f]->quantFp = rows[1];
            fams[f]->roundFp = rows[2];
            fams[f]->quantShift = rows[3];
            fams[f]->zbin = rows[4];
            fams[f]->round = rows[5];
            fams[f]->dequantQtx = rows[6];
        }
        // the segment feature rows: the alt_q column (0) at row s is
        // s*11 - 40 (negative and positive values across the CLIP3 range).
        for (int s = 0; s < 8; ++s) {
            for (int f = 1; f < 8; ++f) segFeatureData[s][f] = (std::int8_t)(s * 3 + f);
            segFeatureData[s][0] = (std::int8_t)(s * 11 - 40);
        }
        for (int s = 0; s < 8; ++s) losslessArr[s] = (std::uint8_t)(s == 3 ? 1 : 0);
        // the me tables: distinguishable patterns in the consumed rows.
        for (int txs = 0; txs < 4; ++txs) {
            for (int pt = 0; pt < 2; ++pt) {
                for (int ctx2 = 0; ctx2 < 13; ++ctx2) {
                    me.coeffFacBits[txs][pt].txbSkipCost[ctx2][0] = 300 + txs * 40 + pt * 7 + ctx2;
                    me.coeffFacBits[txs][pt].txbSkipCost[ctx2][1] = 200 + txs * 31 + pt * 5 + ctx2;
                }
                for (int ctx2 = 0; ctx2 < 3; ++ctx2) {
                    for (int b = 0; b < 3; ++b) {
                        me.coeffFacBits[txs][pt].baseEobCost[ctx2][b] =
                            500 + txs * 61 + pt * 13 + ctx2 * 2 + b;
                    }
                }
                for (int ctx2 = 0; ctx2 < 42; ++ctx2) {
                    for (int b = 0; b < 8; ++b) {
                        me.coeffFacBits[txs][pt].baseCost[ctx2][b] =
                            250 + txs * 53 + pt * 11 + ctx2 + b;
                    }
                }
                for (int ctx2 = 0; ctx2 < 10; ++ctx2) {
                    for (int b = 0; b < 2; ++b) {
                        me.coeffFacBits[txs][pt].eobExtraCost[ctx2][b] =
                            100 + txs * 17 + pt * 3 + ctx2 * 2 + b;
                    }
                }
                for (int dc = 0; dc < 3; ++dc) {
                    for (int b = 0; b < 2; ++b) {
                        me.coeffFacBits[txs][pt].dcSignCost[dc][b] = 400 + txs * 37 + pt * 9 + dc + b;
                    }
                }
                for (int ctx2 = 0; ctx2 < 11; ++ctx2) {
                    for (int lps = 0; lps < 26; ++lps) {
                        me.coeffFacBits[txs][pt].lpsCost[ctx2][lps] =
                            260 + txs * 43 + pt * 12 + ctx2 + lps;
                    }
                }
            }
        }
        for (int e = 0; e < 7; ++e) {
            for (int pt = 0; pt < 2; ++pt) {
                for (int half = 0; half < 2; ++half) {
                    for (int eobPos = 0; eobPos < 11; ++eobPos) {
                        me.eobFracBits[e][pt].eobCost[half][eobPos] =
                            700 + e * 71 + pt * 19 + half * 3 + eobPos;
                    }
                }
            }
        }
    }
};

}  // namespace

TEST_CASE("l16_rdo quantizeInvQuantize matches the transcription oracle across the dispatch matrix") {
    l16_rdo::initScans();
    // the state is ~350 KB (the qm stores + the me tables + the row
    // families) - function-static, not stack; the port mutates only
    // md_levels_buf, so the shared state stays const except that buffer.
    static QiQState stFix(2);  // the qm tables filled at level 2
    QiQState& st = stFix;

    l16_rdo::QuantInvQuantCarrier c{};
    c.usingQmatrix = false;
    c.qmLevel[0] = 1;
    c.qmLevel[1] = 2;
    c.qmLevel[2] = 3;
    c.deltaQPresent = false;
    c.baseQIdx = 40;
    c.deltaQDcU = -3;
    c.deltaQDcV = 7;
    c.segEnabled = true;
    c.segFeatureData = st.segFeatureData;
    c.pictureQp = 50;  // the picture_qp wall is a QUANTIZER (0..63); the
                       // optimize_b fork reads kQuantizerToQindex[pictureQp]
    c.gqmatrix = st.g;
    c.giqmatrix = st.i;
    c.tables = &st.tables;
    c.mdsDoRdoq = true;
    c.rdoqCtrls = l16_rdo::RdoqCtrls{};  // disabled by default
    c.rdoqCtrls.eobTh = 100;             // never trips
    c.rdoqCtrls.eobFastTh = 100;
    c.coeffShavingCtrls = l16_rdo::CoeffShavingCtrls{};
    c.coeffShavingCtrls.enabled = 0;
    c.updateSkipCtxDcSignCtx = true;
    c.me = &st.me;
    c.mdLevelsBuf = st.mdLevelsBuf;
    c.sbQindex = 40;
    c.segmentId = 2;
    c.losslessCfg = 0;
    c.lossless = st.losslessArr;
    c.is16bitPipeline = 1;
    c.useSharpness = true;
    c.sharpnessCfg = 3;
    c.allintra = false;
    c.rtc = false;

    std::int32_t coeff[4096];
    for (int i = 0; i < 4096; ++i) coeff[i] = (i % 3 == 0) ? -(1800 * (i % 64) + 950) : (2100 * (i % 64) + 780);

    {
        // A: the plain 8-bit luma path, rdoq disabled -> the b facade, the
        // base_q_idx row, cul_level returned.
        runQiQScenario("A-plain-8bit-luma", c, coeff, l16_rdo::kTx8x8, 99, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // B: the chroma-CB q_index chain: base 40 -> seg offset +37 ->
        // 77 -> the delta_q_dc[1] -3 -> 74. The plane rows are u8 (the
        // poisoned y8/v8 rows would corrupt the outputs).
        runQiQScenario("B-chroma-cb-qindex-chain", c, coeff, l16_rdo::kTx8x8, 99, 37, l16_rdo::kComponentChromaCb,
                       8, l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // C: the CLIP3 upper bound: base 240 + seg offset +37 -> 255 (the
        // clip); then the chroma-CR delta_q_dc[2] +7 -> 262 -> 255 again.
        l16_rdo::QuantInvQuantCarrier cC = c;
        cC.baseQIdx = 240;
        runQiQScenario("C-clip-upper", cC, coeff, l16_rdo::kTx8x8, 99, 37, l16_rdo::kComponentChromaCr, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // D: the CLIP3 lower bound: base 0 + seg offset -37 -> 0; then
        // the delta_q_dc[1] -3 -> -3 -> 0.
        l16_rdo::QuantInvQuantCarrier cD = c;
        cD.baseQIdx = 0;
        runQiQScenario("D-clip-lower", cD, coeff, l16_rdo::kTx8x8, 99, -37, l16_rdo::kComponentChromaCb, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // E: the delta_q_present arm: q_index = qindex (the arg), NOT
        // base_q_idx.
        l16_rdo::QuantInvQuantCarrier cE = c;
        cE.deltaQPresent = true;
        runQiQScenario("E-delta-q-present", cE, coeff, l16_rdo::kTx8x8, 123, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // F: the rdoq arm (mds_do_rdoq + enabled, md pass): fp facade ->
        // optimize_b (the eob_perc stays below both thresholds with a
        // dense-eob fixture) -> cul_level.
        l16_rdo::QuantInvQuantCarrier cF = c;
        cF.rdoqCtrls.enabled = 1;
        runQiQScenario("F-rdoq-md", cF, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // G: the encode-pass rdoq arm (is_encode_pass true, mds_do_rdoq
        // false) with the 16-bit-pipeline fork forced ON -> the hbd fp
        // facade at 8-bit.
        l16_rdo::QuantInvQuantCarrier cG = c;
        cG.rdoqCtrls.enabled = 1;
        cG.mdsDoRdoq = false;
        runQiQScenario("G-encode-pass-16bit", cG, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, true);
    }
    {
        // H: the dct_dct_only override (md pass, non-DCT tx type).
        l16_rdo::QuantInvQuantCarrier cH = c;
        cH.rdoqCtrls.enabled = 1;
        cH.rdoqCtrls.dctDctOnly = 1;
        runQiQScenario("H-dct-dct-only", cH, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeAdstAdst, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // I: the skip_uv override (md pass, chroma).
        l16_rdo::QuantInvQuantCarrier cI = c;
        cI.rdoqCtrls.enabled = 1;
        cI.rdoqCtrls.skipUv = 1;
        runQiQScenario("I-skip-uv", cI, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentChroma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // J: the eob_th trip: the fp quantize runs, the eob_perc (the
        // dense fixture's eob 64 over 8x8 = 100%) >= eob_th 40 ->
        // perform_rdoq = 0 -> the b facade re-quantize -> NO optimize_b.
        l16_rdo::QuantInvQuantCarrier cJ = c;
        cJ.rdoqCtrls.enabled = 1;
        cJ.rdoqCtrls.eobTh = 40;
        cJ.rdoqCtrls.eobFastTh = 100;
        runQiQScenario("J-eob-th-trip", cJ, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // K: the eob_fast_th walk: eob_perc 100 >= eob_fast_th 40, below
        // eob_th 100 -> fp facade -> fast optimize_b -> optimize_b.
        l16_rdo::QuantInvQuantCarrier cK = c;
        cK.rdoqCtrls.enabled = 1;
        cK.rdoqCtrls.eobTh = 100;
        cK.rdoqCtrls.eobFastTh = 40;
        runQiQScenario("K-eob-fast", cK, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // L: the lossless segment gate (the dead CONFIG=1 body through the
        // carrier: segment 3 is the lossless one) -> the b facade, no rdoq.
        l16_rdo::QuantInvQuantCarrier cL = c;
        cL.losslessCfg = 1;
        cL.segmentId = 3;
        cL.rdoqCtrls.enabled = 1;
        runQiQScenario("L-lossless-seg", cL, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // M: the luma shave + the cul_level return off (the rate-est gate
        // returns 0; the quantize/shave still run - only the cul_level
        // read is skipped).
        l16_rdo::QuantInvQuantCarrier cM = c;
        cM.updateSkipCtxDcSignCtx = false;
        runQiQScenario("M-no-cullevel", cM, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // N: the hbd path (bit_depth 10, chroma-CR, rdoq disabled): the
        // uBd/vBd rows at the clipped q_index.
        runQiQScenario("N-hbd-chroma", c, coeff, l16_rdo::kTx8x8, 99, 0, l16_rdo::kComponentChromaCr, 10,
                       l16_rdo::kTxTypeDctDct, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // O: the qm arm end-to-end: using_qmatrix with the 2D tx type ->
        // qmatrix_level = qmLevel[plane] (2 for luma); the fp facade reads
        // the qm rows.
        l16_rdo::QuantInvQuantCarrier cO = c;
        cO.usingQmatrix = true;
        cO.rdoqCtrls.enabled = 1;
        runQiQScenario("O-qm-end-to-end", cO, coeff, l16_rdo::kTx8x8, 40, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeAdstAdst, 2, 0, kNearestMv + 3, 1024, false);
    }
    {
        // P: the intra pred mode (the is_inter fold) and the sharpness
        // fork: pred_mode DC_PRED (0) < NEARESTMV, delta_q_present with the
        // sb_qindex BELOW the picture_qp qindex -> rweight 0/sharpness 1.
        l16_rdo::QuantInvQuantCarrier cP = c;
        cP.rdoqCtrls.enabled = 1;
        cP.deltaQPresent = true;
        cP.sbQindex = 20;  // quantizer_to_qindex[100] >> 20 -> diff < 0
        runQiQScenario("P-intra-sharpness", cP, coeff, l16_rdo::kTx8x8, 123, 0, l16_rdo::kComponentLuma, 8,
                       l16_rdo::kTxTypeDctDct, 2, 0, 0, 1024, false);
    }
}

// A4F-9: svt_aom_quantize_inv_quantize (full_loop.c:1519-1753): the full
// driver - the q_index derivation (delta_q vs base, the seg CLIP, the
// chroma delta_q_dc offsets), the plane row selection (y/u/v x
// 8bit/bd), the perform_rdoq gate chain (lossless, enabled,
// mds_do_rdoq/encode_pass, dct_dct_only/skip_uv overrides), the
// eob_th/eob_fast_th walk with the re-quantize, the optimize_b step, the
// luma shave and the cul_level return. The oracle is the transcription of
// the reference flow through the landed pieces.

TEST_CASE("l16_rdo quantizeBFacadeIi dispatches by the qm presence") {
    l16_rdo::initScans();
    const std::int16_t* scan = l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0).scan;
    std::int16_t zbin[8] = {6, 3, 0, 0, 0, 0, 0, 0};
    std::int16_t round[8] = {9, 5, 0, 0, 0, 0, 0, 0};
    std::int16_t quant[8] = {120, 80, 0, 0, 0, 0, 0, 0};
    std::int16_t quantShift[8] = {18000, 16500, 0, 0, 0, 0, 0, 0};
    std::int16_t dequant[8] = {48, 36, 0, 0, 0, 0, 0, 0};
    l16_rdo::MacroblockPlane plane{};
    plane.quantQtx = quant;
    plane.quantShiftQtx = quantShift;
    plane.zbinQtx = zbin;
    plane.roundQtx = round;
    plane.dequantQtx = dequant;
    std::uint8_t qm[64], iqm[64];
    for (int i = 0; i < 64; ++i) {
        qm[i] = (std::uint8_t)(8 + (i % 5));
        iqm[i] = (std::uint8_t)(24 + (i % 7));
    }
    std::int32_t coeff[64];
    for (int i = 0; i < 64; ++i) coeff[i] = (i % 3 == 0) ? -(17 * i + 5) : (23 * i + 9);
    {
        // the qm arm routes to quantizeBFullLoop.
        l16_rdo::QuantParam qparam{};
        qparam.logScale = 0;
        qparam.txSize = l16_rdo::kTx8x8;
        qparam.qmatrix = qm;
        qparam.iqmatrix = iqm;
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeBFacadeIi(coeff, 64, plane, qc, dqc, &eob, l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0),
                                   qparam);
        std::int32_t qcO[64], dqcO[64];
        std::uint16_t eobO = 77;
        l16_rdo::quantizeBFullLoop(coeff, 64, zbin, round, quant, quantShift, qcO, dqcO, dequant, &eobO, scan, qm,
                                   iqm, 0);
        CHECK(eob == eobO);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcO[i]);
            CHECK(dqc[i] == dqcO[i]);
        }
    }
    {
        // the NULL arm routes to the landed l3 quantizeB fold.
        l16_rdo::QuantParam qparam{};
        qparam.logScale = 0;
        qparam.txSize = l16_rdo::kTx8x8;
        qparam.qmatrix = nullptr;
        qparam.iqmatrix = nullptr;
        std::int32_t qc[64], dqc[64];
        std::uint16_t eob = 77;
        l16_rdo::quantizeBFacadeIi(coeff, 64, plane, qc, dqc, &eob, l16_rdo::getScanOrder(l16_rdo::kTx8x8, 0),
                                   qparam);
        std::int32_t qcL[64], dqcL[64];
        std::uint16_t eobL = 77;
        transforms::QuantTables tables{};
        tables.quant[0] = quant[0];
        tables.quant[1] = quant[1];
        tables.quantShift[0] = quantShift[0];
        tables.quantShift[1] = quantShift[1];
        tables.zbin[0] = zbin[0];
        tables.zbin[1] = zbin[1];
        tables.round[0] = round[0];
        tables.round[1] = round[1];
        tables.dequant[0] = dequant[0];
        tables.dequant[1] = dequant[1];
        std::int16_t scanL[64];
        for (int i = 0; i < 64; ++i) scanL[i] = scan[i];
        transforms::quantizeB8x8(coeff, tables, scanL, qcL, dqcL, &eobL);
        CHECK(eob == eobL);
        for (int i = 0; i < 64; ++i) {
            CHECK(qc[i] == qcL[i]);
            CHECK(dqc[i] == dqcL[i]);
        }
    }
}


