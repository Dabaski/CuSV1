// l19_encoder - the inter-prediction wall backend (M1-a).
// Thin production adapter satisfying cl::InterPredictionFn: it bridges the coding-loop
// inter-prediction wall (coding_loop_driver.h:844, the parked svt_aom_inter_prediction
// callable) to l17_inter's encMakeInterPredictor (enc_prediction.h:161 ==
// svt_aom_enc_make_inter_predictor, enc_inter_prediction.c:2509-2680). Downward seam:
// this includes the l6 contract + the l17 impl; l6/l17 never include this.
#pragma once

#include <cstdint>

#include "coding_loop_driver.h"  // pipeline::cl::{ClEdCtx, InterPredictionArgs, NeighborArrayUnit}

namespace l19_encoder {

// The signature mirrors cl::InterPredictionFn exactly (pointer-assignable; the test
// asserts that assignment). a3 scope: forced-MV single-reference LUMA prediction into
// recon_y, PLUS the chroma pair (recon_u/recon_v) when the component mask asks for it.
//
// GEOMETRY CONTRACT (a3c1): the luma arm forwards the carrier-derived
// superBlockSize, frameWidth/Height and mb-to-edge distances from the
// InterPredictionArgs (filled by cl::buildInterPredictionArgs in
// coding_loop_driver.cpp, from the carrier's sb_size, pcs->aligned_width/height
// and the set_mi_row_col formula entropy_coding.c:4677-4681). Zero-initialized
// args (a1/a3 direct calls) still pass sb 0 / frame 0 / edges 0, which the
// unscaled l17 arm reduces to the pre-a3c constants.
//
// ORIGIN CONTRACT (M1 driver-integration slice 1): recon_y is the FRAME ORIGIN (the
// pointer cl::performInterCodingLoop passes at coding_loop_driver.cpp:1218-1219) and
// the luma prediction is written at the block origin inside it:
// recon_y + blk_org_x + blk_org_y * recon_y_stride. The reference origin stays
// preX/preY = blk_org_x/blk_org_y. 8-bit convention (the byte offset above); the
// is_16bit (uint16 element) destination is a named deferral.
//
// The chroma planes are STILL dispatched at the SAME luma origin (no ROUND_UV
// subsampling) with the SAME ref_pic_l0 and the same forced MV / convolve / filter
// params; the chroma-origin placement and the full carrier-context plumbing
// (subsampled origin, per-plane ref selection) are named deferrals past this slice
// (they land in a3c4). Named limitation, not silent.
void interPredictAdapter(const pipeline::cl::ClEdCtx& ed,
                         const pipeline::cl::InterPredictionArgs& a,
                         pipeline::cl::NeighborArrayUnit* ep_luma_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cb_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cr_recon_na,
                         std::uint8_t* recon_y, std::uint32_t recon_y_stride,
                         std::uint8_t* recon_u, std::uint32_t recon_u_stride,
                         std::uint8_t* recon_v, std::uint32_t recon_v_stride);

}  // namespace l19_encoder