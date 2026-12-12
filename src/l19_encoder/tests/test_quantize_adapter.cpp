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