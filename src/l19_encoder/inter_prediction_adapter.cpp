// l19_encoder - inter-prediction wall backend (M1-a; luma origin contract in M1
// driver-integration slice 1; geometry contract + fractional-MV luma oracle in
// a3c1; 4:2:0 chroma contract in a3c4). GREEN.
// The thin bridge satisfying cl::InterPredictionFn: forced-MV single-reference LUMA
// prediction into recon_y at the block origin of the frame-base recon buffer, plus
// the 4:2:0 chroma pair at the ROUND_UV origin, via l17_inter::encMakeInterPredictor
// (the plain arm).
//
// Include order is load-bearing: l17 FIRST (enc_prediction.h pulls inter_prediction.h
// -> convolve.h) so convolve.h parses BEFORE the l6 coding-loop headers. The l6<->l12
// headers do not coexist in the reverse order in one TU (found in the a1 RED). Downward
// seam: this uses the l6 contract + the l17 impl; neither l6 nor l17 includes this.
#include "enc_prediction.h"            // l17: encMakeInterPredictor, getConvParamsNoRound, ScaleFactors, kRefNoScale, Mv, ConvolveParams
#include "inter_prediction_adapter.h"  // l6 contract types (coding_loop_driver.h) + this adapter's declaration
#include <cassert>
#include <cstddef>
#include <cstdint>

namespace l19_encoder {

void interPredictAdapter(const pipeline::cl::ClEdCtx& ed,
                         const pipeline::cl::InterPredictionArgs& a,
                         pipeline::cl::NeighborArrayUnit* ep_luma_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cb_recon_na,
                         pipeline::cl::NeighborArrayUnit* ep_cr_recon_na,
                         std::uint8_t* recon_y, std::uint32_t recon_y_stride,
                         std::uint8_t* recon_u, std::uint32_t recon_u_stride,
                         std::uint8_t* recon_v, std::uint32_t recon_v_stride) {
    // luma NF N pointers are unused by the forced-MV single-ref path; chroma strides
    // are consumed by the a3 chroma dispatch below.
    (void)ep_luma_recon_na; (void)ep_cb_recon_na; (void)ep_cr_recon_na;

    const std::uint32_t kLumaMask = (1u << 0);  // kPictureBufferDescLumaMask
    if ((a.component_mask & kLumaMask) == 0 || recon_y == nullptr || a.ref_pic_l0 == nullptr) {
        return;
    }

    // the forced MV rides block_mi (idx 0 = unipred), exactly where the walk reads it
    inter::Mv mv{};
    mv.x = static_cast<std::int16_t>(a.blk->block_mi.mv[0][0]);
    mv.y = static_cast<std::int16_t>(a.blk->block_mi.mv[0][1]);

    // no scaling (single same-size ref): the reference's sf_identity
    inter::ScaleFactors sf{};
    sf.xScaleFp = inter::kRefNoScale;
    sf.yScaleFp = inter::kRefNoScale;

    // doAverage=0 (single ref), no round, bd from the args
    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, (int)a.encoder_bit_depth);

    // block_mi carries the interp-filter pack; makeInterpFilters packs y|(x<<16) and
    // EIGHTTAP_REGULAR==0, so the forced-decision path's default 0 IS the proven copy
    // filter. a3 wires the real mode-decision pack.
    const std::uint32_t interpFilters = a.blk->block_mi.interp_filters;

    const std::uint8_t blkW = static_cast<std::uint8_t>(ed.bwidth);
    const std::uint8_t blkH = static_cast<std::uint8_t>(ed.bheight);

    // Luma destination placement (M1 driver-integration slice 1): recon_y is the FRAME
    // ORIGIN, the same pointer cl::performInterCodingLoop passes to the wall
    // (coding_loop_driver.cpp:1218-1219), and its transform/recon loops read the
    // prediction back at org_x + org_y * stride (:567-569, :1322-1327, :1369-1370).
    // The destination is therefore the block origin inside the frame; preX/preY below
    // stay the REFERENCE origin (blk_org_x/blk_org_y). 8-bit convention: dstPtr is a
    // uint8_t* byte offset; the is_16bit (uint16 element) placement is a named deferral.
    std::uint8_t* const dst_y = recon_y + a.blk_org_x + static_cast<std::size_t>(a.blk_org_y) * recon_y_stride;

    inter::encMakeInterPredictor(
        a.super_block_size,                      // superBlockSize (carrier sb_size, a3c1)
        a.ref_pic_l0,                            // srcPtr
        nullptr,                                 // srcPtr2b (single ref, no compound)
        dst_y,                                   // dstPtr (frame base + block origin)
        static_cast<std::int16_t>(a.blk_org_y),  // preY
        static_cast<std::int16_t>(a.blk_org_x),  // preX
        mv,                                      // mv
        &sf,                                     // sf
        &cp,                                     // convParams
        interpFilters,                           // interpFilters
        nullptr,                                 // interinterComp
        nullptr,                                 // segMask
        a.frame_width, a.frame_height,           // frameWidth, frameHeight (luma dims, a3c1)
        blkW, blkH,                              // blkWidth, blkHeight (from ed)
        (int)a.bsize,                            // bsize
        a.mb_to_left_edge, a.mb_to_right_edge,   // mb-to-edge distances (1/8-pel, carrier, a3c1)
        a.mb_to_top_edge, a.mb_to_bottom_edge,   //   - the clamp box uses the true block edges
        (std::int32_t)a.ref_l0_stride,           // srcStride
        (std::int32_t)recon_y_stride,            // dstStride
        0,                                       // plane (luma)
        0, 0,                                    // ssY, ssX
        a.encoder_bit_depth,                     // bitDepth
        static_cast<std::uint8_t>(a.blk->block_mi.use_intrabc ? 1 : 0),  // useIntrabc
        0,                                       // isMaskedCompound
        a.is_16bit,                              // is16bit
        false,                                   // isWm
        nullptr,                                 // wmParams
        nullptr);                                // pack2d

    // a3c4: chroma dispatch. Two arms, selected BEFORE any l17 call:
    // 1. Legacy arm - pre-a3c direct callers only (the args are zero-initialized:
    //    ss = 0/0 AND both U/V refs null). Keeps the a3 dispatch exactly: both
    //    planes read ref_pic_l0 at the luma origin with the a3 constants, so
    //    test_inter_predict_adapter_a3 stays green unmodified.
    // 2. New 4:2:0 arm - require ss = (1,1) and BOTH U/V refs non-null (assert;
    //    never silently predict chroma from luma). ROUND_UV origin/dst:
    //    cx = roundUv(blk_org_x)>>1, cy = roundUv(blk_org_y)>>1,
    //    dst_u = recon_u + cx + cy*recon_u_stride (same V); per-plane refs and
    //    strides; UV dims from ed.bwidth_uv/bheight_uv; luma frame dims; the true
    //    mb edges (the clamp scales by 1<<(1-ss) = 1 and uses the chroma dims);
    //    plane = 1 (Cb) / 2 (Cr); ssY=ssX=1. The driver fill always sets ss=1,1
    //    (buildInterPredictionArgs), so a missing U/V ref from the driver takes
    //    the new arm and trips the assert rather than falling back to luma.
    if ((a.component_mask & (1u << 1)) != 0) {  // kPictureBufferDescChromaMask
        const std::uint8_t blkWuv = static_cast<std::uint8_t>(ed.bwidth_uv);
        const std::uint8_t blkHuv = static_cast<std::uint8_t>(ed.bheight_uv);
        const bool legacy = a.subsampling_x == 0 && a.subsampling_y == 0 && a.ref_pic_u == nullptr &&
            a.ref_pic_v == nullptr;
        if (legacy) {
            if (recon_u != nullptr) {
                inter::encMakeInterPredictor(
                    64,                                      // superBlockSize [a3 legacy constant]
                    a.ref_pic_l0,                            // srcPtr (same ref as luma; a3 legacy)
                    nullptr,                                 // srcPtr2b (single ref, no compound)
                    recon_u,                                 // dstPtr
                    static_cast<std::int16_t>(a.blk_org_y),  // preY (luma origin; a3 legacy)
                    static_cast<std::int16_t>(a.blk_org_x),  // preX
                    mv,
                    &sf,
                    &cp,
                    interpFilters,
                    nullptr,                                 // interinterComp
                    nullptr,                                 // segMask
                    64, 64,                                  // frameWidth, frameHeight [a3 constants]
                    blkWuv, blkHuv,                           // blkWidth, blkHeight (from ed)
                    (int)a.bsize,                            // bsize
                    0, 0, 0, 0,                              // mb-to-edge distances [a3 legacy]
                    (std::int32_t)a.ref_l0_stride,           // srcStride
                    (std::int32_t)recon_u_stride,           // dstStride
                    1,                                       // plane (Cb)
                    1, 1,                                    // ssY, ssX
                    a.encoder_bit_depth,                     // bitDepth
                    static_cast<std::uint8_t>(a.blk->block_mi.use_intrabc ? 1 : 0),
                    0,                                       // isMaskedCompound
                    a.is_16bit,                              // is16bit
                    false,                                   // isWm
                    nullptr,                                 // wmParams
                    nullptr);                                // pack2d
            }
            if (recon_v != nullptr) {
                inter::encMakeInterPredictor(
                    64,
                    a.ref_pic_l0,
                    nullptr,
                    recon_v,
                    static_cast<std::int16_t>(a.blk_org_y),
                    static_cast<std::int16_t>(a.blk_org_x),
                    mv,
                    &sf,
                    &cp,
                    interpFilters,
                    nullptr,
                    nullptr,
                    64, 64,
                    blkWuv, blkHuv,
                    (int)a.bsize,
                    0, 0, 0, 0,
                    (std::int32_t)a.ref_l0_stride,
                    (std::int32_t)recon_v_stride,           // dstStride
                    2,                                       // plane (Cr)
                    1, 1,                                    // ssY, ssX
                    a.encoder_bit_depth,
                    static_cast<std::uint8_t>(a.blk->block_mi.use_intrabc ? 1 : 0),
                    0,
                    a.is_16bit,
                    false,
                    nullptr,
                    nullptr);                                // pack2d
            }
        } else {
            assert(a.subsampling_x == 1 && a.subsampling_y == 1);      // 4:2:0 only in M1
            assert(a.ref_pic_u != nullptr && a.ref_pic_v != nullptr);  // never predict chroma from luma
            const std::int16_t cx =
                static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_x)) >> 1);
            const std::int16_t cy =
                static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_y)) >> 1);
            const std::uint8_t intrabc = static_cast<std::uint8_t>(a.blk->block_mi.use_intrabc ? 1 : 0);
            if (recon_u != nullptr) {
                std::uint8_t* const dst_u =
                    recon_u + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_u_stride;
                inter::encMakeInterPredictor(
                    a.super_block_size, a.ref_pic_u, nullptr, dst_u, cy, cx, mv, &sf, &cp, interpFilters, nullptr,
                    nullptr, a.frame_width, a.frame_height, blkWuv, blkHuv, (int)a.bsize, a.mb_to_left_edge,
                    a.mb_to_right_edge, a.mb_to_top_edge, a.mb_to_bottom_edge, (std::int32_t)a.ref_u_stride,
                    (std::int32_t)recon_u_stride, 1 /* Cb */, 1, 1, a.encoder_bit_depth, intrabc, 0, a.is_16bit, false,
                    nullptr, nullptr);
            }
            if (recon_v != nullptr) {
                std::uint8_t* const dst_v =
                    recon_v + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_v_stride;
                inter::encMakeInterPredictor(
                    a.super_block_size, a.ref_pic_v, nullptr, dst_v, cy, cx, mv, &sf, &cp, interpFilters, nullptr,
                    nullptr, a.frame_width, a.frame_height, blkWuv, blkHuv, (int)a.bsize, a.mb_to_left_edge,
                    a.mb_to_right_edge, a.mb_to_top_edge, a.mb_to_bottom_edge, (std::int32_t)a.ref_v_stride,
                    (std::int32_t)recon_v_stride, 2 /* Cr */, 1, 1, a.encoder_bit_depth, intrabc, 0, a.is_16bit, false,
                    nullptr, nullptr);
            }
        }
    }
    // compound/warp/masked arms land past a3.
}

}  // namespace l19_encoder
