// M1-a3: the inter-prediction wall backend dispatches chroma (recon_u/recon_v)
// alongside luma, through the same InterPredictionFn contract the a1 test drives.
// Scope discipline (the a1 a2 split): a1 proved the LUMA ref-copy identity at
// forced MV=0; this slice adds the chroma planes (Cb/Cr), which the a1 adapter
// (void)-discarded. The honest minimal dispatch, ratified 2026-12-13: the same
// ref_pic_l0 pointer for luma AND chroma (the only ref source the contract
// exposes), plane=1 (Cb) / plane=2 (Cr), ssY=ssX=1 (4:2:0 subsampling), blk dims
// from ed.bwidth_uv/bheight_uv. The chroma origin is the LUMA origin (blk_org_x/y),
// NOT the ROUND_UV/subsampled chroma origin -- a named limitation (the adapter
// does not ROUND_UV/subsample the origin); full carrier-context plumbing is
// deferred to past a3.
//
// This test deliberately does NOT include convolve.h: the l12 convolve.h and the
// l6 coding-loop headers do not coexist in one TU in that order (the a1 RED
// surfaced it); the interp-filter pack is a prediction detail the adapter owns.
// Geometry: a 64x64 ref plane, a 16x16 luma block inset at (16,16), chroma dims
// 8x8 (4:2:0), same distinguishing pattern as a1. The sentinel 0xFE is never
// produced by the ref pattern in the checked region (161..231), so every checked
// cell distinguishes a real ref-copy from the sentinel seed.
//
// Frame-base luma (M1 driver-integration slice 1): the luma recon plane is a
// 64x64 frame (stride 64) because the adapter now writes luma at the block
// origin (16,16), matching the driver's frame-base recon contract. The chroma
// recon planes and their origin/stride are unchanged - the chroma-origin
// deferral (ROUND_UV/subsampled origin) is NOT addressed in this slice, and the
// chroma assertions below are the pre-existing ones.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "inter_prediction_adapter.h"
#include <coding_loop_driver.h>   // pipeline::cl driver types (via the l19 seam's public include)

namespace cl = pipeline::cl;

TEST_CASE("interPredictAdapter dispatches chroma ref-copy at forced MV=0 (plane=1/2, 4:2:0)") {
    // contract compatibility: the backend must be assignable to the driver's wall type
    cl::InterPredictionFn wall = &l19_encoder::interPredictAdapter;

    // 64x64 ref plane (stride 64), full distinguishing pattern; 16x16 luma block
    // inset at (16,16); chroma dims 8x8 (4:2:0)
    const int FW = 64, FH = 64, refStride = 64;
    const int w = 16, h = 16, ox = 16, oy = 16;
    const int cw = 8, ch = 8, recStride = 32;
    const int lumaStride = 64;  // frame-base luma plane: 64x64 frame, stride 64
    std::vector<std::uint8_t> ref((size_t)refStride * FH, 0);
    for (int r = 0; r < FH; ++r)
        for (int c = 0; c < FW; ++c) ref[(size_t)r * refStride + c] = (std::uint8_t)(r * 7 + c * 3 + 1);
    std::vector<std::uint8_t> reconY((size_t)lumaStride * FH, 0xFE);  // sentinel seed
    std::vector<std::uint8_t> reconU((size_t)recStride * ch, 0xFE);
    std::vector<std::uint8_t> reconV((size_t)recStride * ch, 0xFE);

    // the forced decision lives in block_mi (MV=0, single ref); the adapter reads it there
    cl::ClEdCtx ed{};
    ed.bwidth = static_cast<std::uint32_t>(w);
    ed.bheight = static_cast<std::uint32_t>(h);
    ed.bwidth_uv = static_cast<std::uint32_t>(cw);   // 8x8 chroma at a 16x16 luma block
    ed.bheight_uv = static_cast<std::uint32_t>(ch);
    cl::ClBlk blk{};
    blk.block_mi.mv[0][0] = 0;          // forced MV x = 0 (fullpel)
    blk.block_mi.mv[0][1] = 0;          // forced MV y = 0
    blk.block_mi.ref_frame[0] = 1;      // single reference L0
    // interp_filters left at default (0) == EIGHTTAP_REGULAR/EIGHTTAP_REGULAR pack

    cl::InterPredictionArgs ia{};
    ia.blk = &blk;
    ia.bsize = entropy::BLOCK_16X16;    // 16x16 square
    ia.shape = 0;                       // square; a3 derives dims from ed.bwidth/bheight
    ia.ref_pic_l0 = ref.data();
    ia.ref_l0_stride = static_cast<std::uint32_t>(refStride);
    ia.ref_pic_l1 = nullptr;
    ia.ref_l1_stride = 0;
    ia.blk_org_x = static_cast<std::uint32_t>(ox);
    ia.blk_org_y = static_cast<std::uint32_t>(oy);
    ia.component_mask = (1u << 0) | (1u << 1);  // luma | chroma
    ia.encoder_bit_depth = 8;
    ia.is_16bit = 0;

    // drive through the contract (function pointer, exactly as the coding loop calls it)
    wall(ed, ia, nullptr, nullptr, nullptr,
         reconY.data(), static_cast<std::uint32_t>(lumaStride),
         reconU.data(), static_cast<std::uint32_t>(recStride),
         reconV.data(), static_cast<std::uint32_t>(recStride));

    // MV=0, plane=1, posY=preY=blk_org_y=16, posX=preX=blk_org_x=16: the chroma
    // block copies the ref plane at the (luma) origin with the 8x8 chroma footprint.
    // The expected value is derived from the ref plane + the dispatch semantics
    // (not from the adapter's output).
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            CHECK_EQ((int)reconU[(size_t)r * recStride + c],
                     (int)ref[(size_t)(r + oy) * refStride + (c + ox)]);
            CHECK_EQ((int)reconV[(size_t)r * recStride + c],
                     (int)ref[(size_t)(r + oy) * refStride + (c + ox)]);
        }
}
