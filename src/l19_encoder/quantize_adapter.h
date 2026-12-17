// l19_encoder - quantize/inverse-quantize wall backend (M1 a2b).
// Thin production adapter satisfying cl::QuantizeInvQuantizeFn. Per Mr. K's corrected
// (b) (2026-12-10): it goes directly through the l3 ported quantizer - the same FP
// quantizer primitive the intra emission path already calls (pipeline.cpp:648,
// quantize_fp_helper_c at log_scale 0) - driven by the frame's qindex via the ported
// buildQuantTables (transform.h:684). It does NOT touch l16's quantizeInvQuantize /
// QuantInvQuantCarrier / QuantTableBases: no faithful production builder for those
// exists, and constructing them (svt_av1_build_quantizer across planes/qindex/txsize)
// is a named RD-parity follow-up, not M1. Downward seam: l6 contract + l3 quantizer.
//
// Deviations (named for the commit, per Mr. K): single-qindex (buildQuantTables for
// a.qindex; no per-qindex QuantTableBases base), usingQmatrix=false (matches emission),
// rdoq/shave off, me=nullptr (no l16 carrier), TX_4X4 / TX_8X8 / TX_16X16 dispatch only
// (a3c2; TX_32X32 is a3c5, TX_64X64 is a3c6). Full SVT-faithful quantization + per-qindex
// tables at RD parity.
#pragma once

#include <cstdint>

#include "coding_loop_driver.h"  // pipeline::cl::{ClPcs, ClEdCtx, QuantizeInvQuantizeArgs}

namespace l19_encoder {

// Signature mirrors cl::QuantizeInvQuantizeFn exactly (pointer-assignable; the test
// asserts that assignment). Returns cul_level.
std::uint8_t quantizeInvQuantizeAdapter(const pipeline::cl::ClPcs& pcs, const pipeline::cl::ClEdCtx& ed,
                                        const pipeline::cl::QuantizeInvQuantizeArgs& a);

}  // namespace l19_encoder