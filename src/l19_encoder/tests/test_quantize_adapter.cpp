// a2b (M1): quantizeInvQuantizeAdapter goes directly through the l3 ported quantizer
// (the FP quantizer primitive the intra emission path calls, pipeline.cpp:648), qindex-
// driven, faithful - no l16 carrier. Identity per Mr. K's a2 gate (a): zero coeffs ->
// eob=0 + cul_level=0 (+ zero quant/recon). Non-circular (the M3 lesson): the expected
// zeros are hand-derived (quantize(0)=0, dequant(0)=0, eob(zeros)=0, cul(zeros)=0), NOT
// computed by calling the quantizer. Non-identity (exact quantized values at a lossy
// qindex) defers to a3/a4 golden-backed oracles - hand-deriving SVT's quantizer tables
// is not cleanly derivable the way a1's recon==ref copy identity was.
//
// Deviations named per Mr. K (carried into the commit): single-qindex (buildQuantTables
// for a.qindex), usingQmatrix=false, rdoq/shave off, me=nullptr (no l16 carrier). Full
// SVT-faithful quantization + per-qindex QuantTableBases at RD parity (named follow-up).
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "quantize_adapter.h"
#include <coding_loop_driver.h>   // pipeline::cl types + entropy::TxSize/TxType

namespace cl = pipeline::cl;

TEST_CASE("quantizeInvQuantizeAdapter maps zero coeffs to zero eob/cul/quant/recon") {
    // contract compatibility: assignable to the driver's quantize wall type
    cl::QuantizeInvQuantizeFn wall = &l19_encoder::quantizeInvQuantizeAdapter;

    const int n = 256;  // TX_16X16 coeff count
    std::vector<std::int32_t> coeff(n, 0);                        // all-zero coefficients
    std::vector<std::int32_t> quant(n, (std::int32_t)0x5A5A5A5A); // sentinel
    std::vector<std::int32_t> recon(n, (std::int32_t)0x5A5A5A5A); // sentinel
    std::uint16_t eob = 0xFFFF;                                   // sentinel

    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    cl::QuantizeInvQuantizeArgs qa{};
    qa.coeff = coeff.data();
    qa.quant_coeff = quant.data();
    qa.recon_coeff = recon.data();
    qa.qindex = 100;                  // lossy qindex (M1 is lossy per the qindex inspection)
    qa.segmentation_qp_offset = 0;
    qa.txsize = entropy::TX_16X16;
    qa.eob = &eob;
    qa.component_type = 0;            // COMPONENT_LUMA
    qa.bit_depth = 8;
    qa.tx_type = entropy::DCT_DCT;
    qa.txb_skip_context = 0;
    qa.dc_sign_context = 0;
    // pred_mode left at default (zero coeffs -> zero output regardless of mode)
    qa.lambda = 0;

    std::uint8_t cul = wall(pcs, ed, qa);

    // zero coeffs -> eob=0 + cul=0 (Mr. K's a2-gate identity), quant/recon zeroed.
    // The sentinels becoming zero proves the adapter ran the l3 quantizer with the args
    // wired (a no-op adapter leaves eob/quant/recon at their sentinels).
    CHECK_EQ((int)eob, 0);
    CHECK_EQ((int)cul, 0);
    for (int i = 0; i < n; ++i) {
        CHECK_EQ(quant[i], 0);
        CHECK_EQ(recon[i], 0);
    }
}

namespace {

// Run the adapter on a sparse coefficient vector. Sentinel seed: quant/recon
// 0x5A5A5A5A, eob 0 (a nonzero eob sentinel is unsafe at HEAD: the inline cul
// loop would index scan[] from the uninitialized scan).
struct QuantRun {
    std::vector<std::int32_t> q;
    std::vector<std::int32_t> dq;
    std::uint16_t eob = 0xFFFF;
    std::uint8_t cul = 0xFF;
};

QuantRun runQuant(entropy::TxSize txsize, int n, int qindex,
                  std::initializer_list<std::pair<int, std::int32_t>> nz) {
    std::vector<std::int32_t> coeff(static_cast<std::size_t>(n), 0);
    for (const auto& kv : nz) coeff[static_cast<std::size_t>(kv.first)] = kv.second;
    std::vector<std::int32_t> quant(static_cast<std::size_t>(n), (std::int32_t)0x5A5A5A5A);
    std::vector<std::int32_t> recon(static_cast<std::size_t>(n), (std::int32_t)0x5A5A5A5A);
    std::uint16_t eob = 0;

    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    cl::QuantizeInvQuantizeArgs qa{};
    qa.coeff = coeff.data();
    qa.quant_coeff = quant.data();
    qa.recon_coeff = recon.data();
    qa.qindex = static_cast<std::uint32_t>(qindex);
    qa.segmentation_qp_offset = 0;
    qa.txsize = txsize;
    qa.eob = &eob;
    qa.component_type = 0;
    qa.bit_depth = 8;
    qa.tx_type = entropy::DCT_DCT;
    qa.txb_skip_context = 0;
    qa.dc_sign_context = 0;
    qa.lambda = 0;

    QuantRun r;
    r.cul = l19_encoder::quantizeInvQuantizeAdapter(pcs, ed, qa);
    r.q = std::move(quant);
    r.dq = std::move(recon);
    r.eob = eob;
    return r;
}

// Compare the full quant/recon planes against a sparse expected set (every
// unlisted index must be zero - the sentinel seed proves the plane was written).
void checkSparse(const QuantRun& r, int n, std::initializer_list<std::pair<int, std::int32_t>> expQ,
                 std::initializer_list<std::pair<int, std::int32_t>> expDq) {
    std::vector<std::int32_t> q(static_cast<std::size_t>(n), 0);
    std::vector<std::int32_t> dq(static_cast<std::size_t>(n), 0);
    for (const auto& kv : expQ) q[static_cast<std::size_t>(kv.first)] = kv.second;
    for (const auto& kv : expDq) dq[static_cast<std::size_t>(kv.first)] = kv.second;
    for (int i = 0; i < n; ++i) {
        CHECK_EQ(r.q[static_cast<std::size_t>(i)], q[static_cast<std::size_t>(i)]);
        CHECK_EQ(r.dq[static_cast<std::size_t>(i)], dq[static_cast<std::size_t>(i)]);
    }
}

}  // namespace

// a3c2 (TX_8X8/TX_4X4 dispatch). Hand-derived at qindex 0 (independent of the
// quantizer): dc_qlookup_QTX[0] = ac_qlookup_QTX[0] = 4, qzbinFactor(0) = 64,
// qroundingFactor(0) = 64 -> quantFp = (1<<16)/4 = 16384, roundFp = (64*4)>>7
// = 2, dequant = 4. quantizeFpN (log_scale 0): threshold 4; tmp32 = ((abs +
// roundFp) * 16384) >> 16; qcoeff = sign * tmp32; dqcoeff = sign * (tmp32*4).
// abs 3 -> (5*16384)>>16 = 1; abs 6 -> (8*16384)>>16 = 2.
TEST_CASE("quantizeInvQuantizeAdapter zero-coeff identity at TX_8X8 and TX_4X4") {
    // eob sentinel 0: HEAD's default branch leaves quant/recon at 0x5A5A5A5A
    const entropy::TxSize sizes[2] = {entropy::TX_8X8, entropy::TX_4X4};
    const int counts[2] = {64, 16};
    for (int s = 0; s < 2; ++s) {
        const QuantRun r = runQuant(sizes[s], counts[s], 100, {});
        CHECK_EQ((int)r.eob, 0);
        CHECK_EQ((int)r.cul, 0);
        for (int i = 0; i < counts[s]; ++i) {
            CHECK_EQ(r.q[static_cast<std::size_t>(i)], 0);
            CHECK_EQ(r.dq[static_cast<std::size_t>(i)], 0);
        }
    }
}

TEST_CASE("quantizeInvQuantizeAdapter TX_4X4 hand-derived vectors at qindex 0") {
    // scan4x4 [0,1,4,8,5,2,...].
    // DC-0 vector [1]=-6, [4]=-3 -> q 1:-2, 4:-1; dq 1:-8, 4:-4; eob=3; cul=3.
    {
        const QuantRun r = runQuant(entropy::TX_4X4, 16, 0, {{1, -6}, {4, -3}});
        checkSparse(r, 16, {{1, -2}, {4, -1}}, {{1, -8}, {4, -4}});
        CHECK_EQ((int)r.eob, 3);
        CHECK_EQ((int)r.cul, 3);
    }
    // nonzero DC [0]=3, [1]=-6, [4]=-3 -> q 0:1, 1:-2, 4:-1; dq 0:4, 1:-8, 4:-4;
    // eob=3. cul: sum |q| = 1+2+1 = 4, then the DC>0 sign adds 2<<6 = 128 -> 132.
    {
        const QuantRun r = runQuant(entropy::TX_4X4, 16, 0, {{0, 3}, {1, -6}, {4, -3}});
        checkSparse(r, 16, {{0, 1}, {1, -2}, {4, -1}}, {{0, 4}, {1, -8}, {4, -4}});
        CHECK_EQ((int)r.eob, 3);
        CHECK_EQ((int)r.cul, 132);
    }
}

TEST_CASE("quantizeInvQuantizeAdapter TX_8X8 hand-derived vectors at qindex 0") {
    // scan8x8 [0,1,8,16,9,2,...].
    // DC-0 vector [1]=-6, [8]=-3 -> q 1:-2, 8:-1; dq 1:-8, 8:-4; eob=3; cul=3.
    {
        const QuantRun r = runQuant(entropy::TX_8X8, 64, 0, {{1, -6}, {8, -3}});
        checkSparse(r, 64, {{1, -2}, {8, -1}}, {{1, -8}, {8, -4}});
        CHECK_EQ((int)r.eob, 3);
        CHECK_EQ((int)r.cul, 3);
    }
    // nonzero DC [0]=3, [1]=-6, [8]=-3 -> q 0:1, 1:-2, 8:-1; dq 0:4, 1:-8, 8:-4;
    // eob=3. cul: sum |q| = 1+2+1 = 4, then the DC>0 sign adds 2<<6 = 128 -> 132.
    {
        const QuantRun r = runQuant(entropy::TX_8X8, 64, 0, {{0, 3}, {1, -6}, {8, -3}});
        checkSparse(r, 64, {{0, 1}, {1, -2}, {8, -1}}, {{0, 4}, {1, -8}, {8, -4}});
        CHECK_EQ((int)r.eob, 3);
        CHECK_EQ((int)r.cul, 132);
    }
}

// a3c3: cul_level DC-sign semantics. The reference returns
// svt_av1_compute_cul_level_c (full_loop.c:1356-1373): sum |qcoeff[scan[i]]|
// for i<eob (early out at 63, clamp to 63), THEN set_dc_sign
// (entropy_coding.h:86-92): DC<0 -> |64; DC>0 -> +=128. The a2b inline cul
// returned only the 0..63 sum, so any non-zero DC was wrong (zero DC hid it).
TEST_CASE("quantizeInvQuantizeAdapter cul_level carries the DC sign bits") {
    // TX_16X16 [0]=3, [1]=-6: q 0:1, 1:-2; eob=2; cul = |1|+|-2| = 3, DC>0
    // -> 3 + 128 = 131 (HEAD inline cul returns 3).
    {
        const QuantRun r = runQuant(entropy::TX_16X16, 256, 0, {{0, 3}, {1, -6}});
        checkSparse(r, 256, {{0, 1}, {1, -2}}, {{0, 4}, {1, -8}});
        CHECK_EQ((int)r.eob, 2);
        CHECK_EQ((int)r.cul, 131);
    }
    // TX_16X16 [0]=-3, [1]=2: q 0:-1, 1:1; eob=2; cul = 1+1 = 2, DC<0
    // -> 2 | 64 = 66 (HEAD inline cul returns 2).
    {
        const QuantRun r = runQuant(entropy::TX_16X16, 256, 0, {{0, -3}, {1, 2}});
        checkSparse(r, 256, {{0, -1}, {1, 1}}, {{0, -4}, {1, 4}});
        CHECK_EQ((int)r.eob, 2);
        CHECK_EQ((int)r.cul, 66);
    }
    // zero DC: [1]=-6 -> q 1:-2; eob=2 (scan[1]=1); cul = |0|+|2| = 2, no DC
    // sign bits. (Characterization: HEAD's inline cul already agrees here.)
    {
        const QuantRun r = runQuant(entropy::TX_16X16, 256, 0, {{1, -6}});
        checkSparse(r, 256, {{1, -2}}, {{1, -8}});
        CHECK_EQ((int)r.eob, 2);
        CHECK_EQ((int)r.cul, 2);
    }
}

// a3c5: TX_32X32 dispatch. quantizeFp32x32 runs quantizeFpN at n_coeffs=1024,
// log_scale 1 (av1_get_tx_scale_tab[TX_32X32] = 1): rounding = (2 + 1) >> 1 = 1,
// threshold = abs << 2, tmp32 = ((abs + 1) * 16384) >> 15, dq = (tmp32 * 4) >> 1.
// scan32x32 [0,1,32,64,33,2,...].
TEST_CASE("quantizeInvQuantizeAdapter zero-coeff identity at TX_32X32") {
    // eob sentinel 0: HEAD's default branch leaves quant/recon at 0x5A5A5A5A
    const QuantRun r = runQuant(entropy::TX_32X32, 1024, 100, {});
    CHECK_EQ((int)r.eob, 0);
    CHECK_EQ((int)r.cul, 0);
    for (int i = 0; i < 1024; ++i) {
        CHECK_EQ(r.q[static_cast<std::size_t>(i)], 0);
        CHECK_EQ(r.dq[static_cast<std::size_t>(i)], 0);
    }
}

TEST_CASE("quantizeInvQuantizeAdapter TX_32X32 hand-derived vector at qindex 0") {
    // [0]=3 (DC) -> (4*16384)>>15 = 2, dq = 4; [1]=-6 -> (7*16384)>>15 = 3 -> -3,
    // dq = -6; [2]=1 -> (2*16384)>>15 = 1, dq = 2; [32]=-3 -> 2 -> -2, dq = -4.
    // eob = last non-zero scan index (scan[5] = 2) + 1 = 6;
    // cul = 2+3+2+1 = 8 over i < 6, DC>0 -> 8 + 128 = 136.
    const QuantRun r = runQuant(entropy::TX_32X32, 1024, 0, {{0, 3}, {1, -6}, {2, 1}, {32, -3}});
    checkSparse(r, 1024, {{0, 2}, {1, -3}, {2, 1}, {32, -2}}, {{0, 4}, {1, -6}, {2, 2}, {32, -4}});
    CHECK_EQ((int)r.eob, 6);
    CHECK_EQ((int)r.cul, 136);
}
