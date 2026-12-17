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
// Frame geometry the InterPredictionFn contract does not expose
// (superBlockSize, frameWidth/Height, mb-edge distances, subsampling, plane) is held
// at constants valid for the MV=0 interior-copy identity a3 proves.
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
// (subsampled origin, per-plane ref selection) are named deferrals past this slice.
// Named limitation, not silent.
void interPredictAdapter(const pipeline::cl::ClEdCtx& ed,
                         const pipeline::cl::InterPredictionArgs& a,
                         pipeline::cl::NeighborArrayUnit* ep_luma_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cb_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cr_recon_na,
                         std::uint8_t* recon_y, std::uint32_t recon_y_stride,
                         std::uint8_t* recon_u, std::uint32_t recon_u_stride,
                         std::uint8_t* recon_v, std::uint32_t recon_v_stride);

}  // namespace l19_encoder