// l19_encoder - inter-prediction wall backend (M1-a; luma origin contract landed in
// M1 driver-integration slice 1). GREEN.
// The thin bridge satisfying cl::InterPredictionFn: forced-MV single-reference LUMA
// prediction into recon_y at the block origin of the frame-base recon buffer, via
// l17_inter::encMakeInterPredictor (the plain arm).
//
// Include order is load-bearing: l17 FIRST (enc_prediction.h pulls inter_prediction.h
// -> convolve.h) so convolve.h parses BEFORE the l6 coding-loop headers. The l6<->l12
// headers do not coexist in the reverse order in one TU (found in the a1 RED). Downward
// seam: this uses the l6 contract + the l17 impl; neither l6 nor l17 includes this.
#include "enc_prediction.h"            // l17: encMakeInterPredictor, getConvParamsNoRound, ScaleFactors, kRefNoScale, Mv, ConvolveParams
#include "inter_prediction_adapter.h"  // l6 contract types (coding_loop_driver.h) + this adapter's declaration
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

    // a3: dispatch the chroma pair when the component mask asks for it and the
    // chroma planes are present. Both Cb (plane=1) and Cr (plane=2) read the SAME
    // ref_pic_l0, with the SAME forced MV/convolve/filter params and blk dims from
    // ed.bwidth_uv/ed.bheight_uv, placed at the luma origin (the a3 documented
    // limitation: no ROUND_UV subsampling -- the full carrier-context plumbing
    // lands past a3). ssY/ssX=1 mark the subsampled chroma path.
    if ((a.component_mask & (1u << 1)) != 0) {  // kPictureBufferDescChromaMask
        const std::uint8_t blkWuv = static_cast<std::uint8_t>(ed.bwidth_uv);
        const std::uint8_t blkHuv = static_cast<std::uint8_t>(ed.bheight_uv);

        if (recon_u != nullptr) {
            inter::encMakeInterPredictor(
                64,                                      // superBlockSize [a3 constant]
                a.ref_pic_l0,                            // srcPtr (same ref as luma; full plumbing deferred)
                nullptr,                                 // srcPtr2b (single ref, no compound)
                recon_u,                                 // dstPtr
                static_cast<std::int16_t>(a.blk_org_y),  // preY (luma origin; no ROUND_UV -- a3 limitation)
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
                0, 0, 0, 0,                              // mb-to-edge distances [a1: MV=0 -> subpel pos = origin]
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
    }
    // compound/warp/masked arms + full chroma origin/stride plumbing land past a3.
}

}  // namespace l19_encoder
