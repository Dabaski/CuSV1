// M1-a: the inter-prediction wall backend produces a real recon from a ref plane at
// forced MV=0, wired through the driver's InterPredictionFn contract. Acceptance
// (Mr. K, 2026-12-10): recon == ref copy - the identity test_enc_prediction.cpp:510-519
// proves at the primitive level, now driven through the contract the coding loop uses.
// Scope discipline: this is the prediction-stage recon==ref identity at forced MV=0.
// It is NOT decode-side content round-trip (that is a4) and NOT recon==src fidelity.
//
// This test deliberately does NOT include convolve.h: the l12 convolve.h and the l6
// coding-loop headers do not coexist in one TU in that order (the a1 RED surfaced it);
// the interp-filter pack is a prediction detail the adapter owns (block_mi.interp_filters,
// whose default 0 IS the EIGHTTAP_REGULAR/EIGHTTAP_REGULAR pack), so the fixture stays
// free of l12. Geometry: a 64x64 ref plane with the 16x16 block inset at (16,16) keeps
// the sub-pel filter support reads in bounds at MV=0.
//
// Frame-base contract (M1 driver-integration slice 1): recon_y is the FRAME ORIGIN, the
// same pointer cl::performInterCodingLoop passes (coding_loop_driver.cpp:1218-1219); the
// adapter writes the prediction at the block origin (16,16), and nothing at the frame
// origin or outside the block touches the buffer.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "inter_prediction_adapter.h"
#include <coding_loop_driver.h>   // pipeline::cl driver types (via the l19 seam's public include)

namespace cl = pipeline::cl;

TEST_CASE("interPredictAdapter yields ref-copy recon at forced MV=0 (luma)") {
    // contract compatibility: the backend must be assignable to the driver's wall type
    cl::InterPredictionFn wall = &l19_encoder::interPredictAdapter;

    // 64x64 luma ref plane (stride 64), full distinguishing pattern; block inset at (16,16)
    const int FW = 64, FH = 64, refStride = 64;
    const int w = 16, h = 16, ox = 16, oy = 16, recStride = 64;
    std::vector<std::uint8_t> ref((size_t)refStride * FH, 0);
    for (int r = 0; r < FH; ++r)
        for (int c = 0; c < FW; ++c) ref[(size_t)r * refStride + c] = (std::uint8_t)(r * 7 + c * 3 + 1);
    // frame-base recon (64x64, stride 64), sentinel seed: the block lands at (ox, oy)
    std::vector<std::uint8_t> recon((size_t)recStride * FH, 0xAB);

    // the forced decision lives in block_mi (MV=0, single ref); the adapter reads it there
    cl::ClEdCtx ed{};
    ed.bwidth = static_cast<std::uint32_t>(w);
    ed.bheight = static_cast<std::uint32_t>(h);
    cl::ClBlk blk{};
    blk.block_mi.mv[0][0] = 0;          // forced MV x = 0 (fullpel)
    blk.block_mi.mv[0][1] = 0;          // forced MV y = 0
    blk.block_mi.ref_frame[0] = 1;      // single reference L0
    // interp_filters left at default (0) == EIGHTTAP_REGULAR/EIGHTTAP_REGULAR pack

    cl::InterPredictionArgs ia{};
    ia.blk = &blk;
    ia.bsize = entropy::BLOCK_16X16;    // 16x16 square
    ia.shape = 0;                       // square; a1 derives dims from ed.bwidth/bheight
    ia.ref_pic_l0 = ref.data();
    ia.ref_l0_stride = static_cast<std::uint32_t>(refStride);
    ia.ref_pic_l1 = nullptr;
    ia.ref_l1_stride = 0;
    ia.blk_org_x = static_cast<std::uint32_t>(ox);
    ia.blk_org_y = static_cast<std::uint32_t>(oy);
    ia.component_mask = (1u << 0);      // kPictureBufferDescLumaMask (luma-only)
    ia.encoder_bit_depth = 8;
    ia.is_16bit = 0;

    // drive through the contract (function pointer, exactly as the coding loop calls it)
    wall(ed, ia, nullptr, nullptr, nullptr,
         recon.data(), static_cast<std::uint32_t>(recStride), nullptr, 0, nullptr, 0);

    // MV=0 fullpel => the prediction is the straight ref copy of the block's region,
    // written at the block origin in the frame-base recon buffer.
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            CHECK_EQ((int)recon[(size_t)(r + oy) * recStride + (c + ox)],
                     (int)ref[(size_t)(r + oy) * refStride + (c + ox)]);

    // The frame origin and cells outside the block keep the 0xAB sentinel.
    for (int r = 0; r < FH; ++r) {
        for (int c = 0; c < FW; ++c) {
            const bool in_block = r >= oy && r < oy + h && c >= ox && c < ox + w;
            if (!in_block) CHECK_EQ((int)recon[(size_t)r * recStride + c], 0xAB);
        }
    }
    CHECK_EQ((int)recon[0], 0xAB);
}