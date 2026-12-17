// l19_encoder - quantize/inverse-quantize wall backend (M1 a2b). GREEN.
// Thin bridge satisfying cl::QuantizeInvQuantizeFn. Per Mr. K's corrected (b)
// (2026-12-10): goes directly through the l3 ported quantizer - the same FP quantizer
// primitive the intra emission path already calls (pipeline.cpp:648, quantize_fp_helper_c)
// - driven by the frame's qindex via buildQuantTables (transform.h:684, the ported luma
// rows of svt_av1_build_quantizer, sharpness=0). It does NOT touch l16's
// quantizeInvQuantize / QuantInvQuantCarrier / QuantTableBases: no faithful production
// builder for those exists, and constructing them (svt_av1_build_quantizer across
// planes/qindex/txsize) is a named RD-parity follow-up, not M1. Downward seam: l6
// contract + l3 quantizer; neither l6 nor l3 includes this.
//
// Include note: l3 transform.h is standalone (cstdint/string; no convolve.h), so the
// l6<->l12 TU-order constraint that shaped a1's prediction adapter does not arise here.
//
// Named deviations (per Mr. K, carried into the commit verbatim): single-qindex
// (buildQuantTables for a.qindex; no per-qindex QuantTableBases base), usingQmatrix=false
// (qm/iqm NULL branch, matches emission), rdoq/shave off + me=nullptr (no l16 carrier),
// default up-right diagonal scan (defaultScanNxN; correct for DCT_DCT - a txtype-specific
// scan is an a3/a4 concern), TX_4X4 / TX_8X8 / TX_16X16 dispatch (a3c2; TX_32X32 and
// TX_64X64 are follow-ups driven by their tests), inline cul_level (a2b shape; the
// reference DC-sign bits land in a3c3). Full SVT-faithful quantization + per-qindex
// tables at RD parity.
#include "transform.h"            // l3: buildQuantTables, defaultScanNxN, quantizeFpNxN, QuantTables
#include "quantize_adapter.h"     // l6 contract types (coding_loop_driver.h) + this declaration
#include <cstdint>
#include <cstdlib>                // std::abs

namespace l19_encoder {

std::uint8_t quantizeInvQuantizeAdapter(const pipeline::cl::ClPcs& pcs, const pipeline::cl::ClEdCtx& ed,
                                        const pipeline::cl::QuantizeInvQuantizeArgs& a) {
    (void)pcs; (void)ed;  // the l3 quantizer consumes only the args fields

    // Faithful l3 quant tables from the frame's qindex (ported svt_av1_build_quantizer luma
    // rows, sharpness=0). Single qindex - named deviation (no per-qindex QuantTableBases base).
    transforms::QuantTables tables;
    transforms::buildQuantTables(static_cast<std::int32_t>(a.qindex), tables);

    std::int16_t scan[1024];   // max scan extent (32x32); filled per txsize below

    // Dispatch the l3 FP quantizer by txsize. quantizeFpNxN is quantize_fp_helper_c at
    // log_scale 0/1 (qm/iqm NULL branch = usingQmatrix=false, matches emission). Scan =
    // defaultScanNxN (default up-right diagonal, same svt_aom_init_iscan formula) - correct
    // for DCT_DCT. This is the same primitive the intra emission path wires (pipeline.cpp:648).
    // eob is written through a.eob (the caller's output pointer): the driver reads qa.eob
    // after the call, so a local would leave the caller's eob untouched.
    switch (a.txsize) {
        case entropy::TX_4X4:
            transforms::defaultScan4x4(scan);
            transforms::quantizeFp4x4(a.coeff, tables, scan, a.quant_coeff, a.recon_coeff, a.eob);
            break;
        case entropy::TX_8X8:
            transforms::defaultScan8x8(scan);
            transforms::quantizeFp8x8(a.coeff, tables, scan, a.quant_coeff, a.recon_coeff, a.eob);
            break;
        case entropy::TX_16X16:
            transforms::defaultScan16x16(scan);
            transforms::quantizeFp16x16(a.coeff, tables, scan, a.quant_coeff, a.recon_coeff, a.eob);
            break;
        default:
            // Named limitation: a3c2 verifies TX_4X4 / TX_8X8 / TX_16X16. TX_32X32
            // (a3c5), TX_64X64 (a3c6, the emission-domain decision) and non-square TX
            // are follow-ups driven by their tests.
            break;
    }

    // cul_level (matches l16's computeCulLevel, full_loop.cpp:34): sum |quant_coeff[scan[i]]|
    // for i<eob, capped at 63. eob is read back through a.eob (what quantizeFp16x16 wrote).
    // For zero coeffs (eob=0), cul=0. Inline to keep the seam l3-only; non-zero cul faithfulness
    // is verified against golden in a3/a4.
    std::uint8_t cul = 0;
    std::uint16_t eob = a.eob ? *a.eob : 0;
    if (eob > 0) {
        int sum = 0;
        for (std::uint16_t i = 0; i < eob; ++i) {
            int v = std::abs(static_cast<int>(a.quant_coeff[scan[i]]));
            sum += v;
            if (sum > 63) { sum = 63; break; }
        }
        cul = static_cast<std::uint8_t>(sum);
    }
    return cul;
}

}  // namespace l19_encoder