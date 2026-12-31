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
// CHROMA CONTRACT (a3c4): two arms selected before any l17 call. The legacy arm
// serves pre-a3c direct callers only (args zero-initialized: subsampling 0/0 AND
// both U/V refs null) and keeps the a3 dispatch (ref_pic_l0 at the luma origin,
// a3 constants). The searched arm requires BOTH U/V refs non-null (assert; never
// silently predict chroma from luma), accepts 4:2:0 ss=(1,1), 4:2:2 ss=(1,0) and
// 4:4:4 ss=(0,0), and dispatches per plane: dst = recon_u/v + cx + cy*stride
// with cx/cy = ROUND_UV(blk_org_x/y) >> ssX/ssY; preY/preX = cy/cx; per-plane
// refs/strides; UV dims from ed.bwidth_uv/ed.bheight_uv; luma frame dims; true
// mb edges; plane 1/2; ssY/ssX from the args. The 4:2:0 driver fill keeps
// ss=1,1. Compound/warp/masked arms and a 4:4:4 carrier source through the l17
// dispatcher remain named deferrals; the searched 4:4:4/4:2:2 low-delay P leaf
// calls this adapter's simple path directly.
void interPredictAdapter(const pipeline::cl::ClEdCtx& ed,
                         const pipeline::cl::InterPredictionArgs& a,
                         pipeline::cl::NeighborArrayUnit* ep_luma_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cb_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cr_recon_na,
                         std::uint8_t* recon_y, std::uint32_t recon_y_stride,
                         std::uint8_t* recon_u, std::uint32_t recon_u_stride,
                         std::uint8_t* recon_v, std::uint32_t recon_v_stride);

}  // namespace l19_encoder
