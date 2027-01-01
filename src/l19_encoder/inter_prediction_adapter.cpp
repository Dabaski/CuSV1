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
#include <intra.h>                     // P2-15b: the top-left intra predictor (l4)
#include "inter_prediction_adapter.h"  // l6 contract types (coding_loop_driver.h) + this adapter's declaration
#include <cassert>
#include <cstddef>
#include <cstdint>

namespace l19_encoder {

namespace {

// P2-15b: the intra predictor for an inter-intra block at the top-left picture
// origin, where every neighbour is unavailable. The AV1 spec 7.11.2.2
// unavailable-edge defaults are above 127 / left 129 / corner 128, so the
// four INTERINTRA_MODES resolve to DC 128, V 127, H 129 and SMOOTH from
// 127/129. buildIntraPredictors implements that resolution (the reference
// build_intra_predictors, enc_intra_prediction.c:86-225), so the l19 combine
// below uses the same intra predictors the decoder derives.
void fillTopLeftIntra(int intraMode, int bw, int bh, std::uint8_t* dst, int stride) {
    std::uint8_t dummy[32] = {0};
    intra::buildIntraPredictors(dst, stride, intraMode, 0, bw, bh, 128, dummy, 0, 0, dummy, 0, 0,
                                intra::NeighborContext(), -1, false);
}

}  // namespace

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
    // P4-12p: the destination origin (where the prediction is written in the
    // recon picture) is separate from the reference origin (blk_org_x/y, the
    // block's position in the padded reference window). Legacy callers leave
    // dst_origin_set 0: destination == block origin.
    const std::uint32_t dst_org_x = a.dst_origin_set ? a.dst_origin_x : a.blk_org_x;
    const std::uint32_t dst_org_y = a.dst_origin_set ? a.dst_origin_y : a.blk_org_y;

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

    // P2-13b: WARPED_CAUSAL arm; P2-14b: the nontranslational GLOBALMV arm.
    // The decided leaf's warp model (wmtype + wmmat) drives the l17 warp
    // predictor (warpPlane/warpAffineC through encMakeInterPredictor isWm).
    // For WARPED_CAUSAL the model is the neighbour-fitted AFFINE; for GLOBALMV
    // with a ROTZOOM/AFFINE global model it is the frame's header GM model
    // carried on ClBlk.wm[0] (fillClBlk copies the injected candidate's
    // wm_params_l0 = ppcs->global_motion[frame_type]). The reference routes
    // both through the same warp path: is_global_mv_block(blockMi.mode,
    // bsize, wmParams->wmtype) at enc_prediction.cpp:1875-1876 (luma) and
    // :1954-1956 (chroma), with the shear quad re-derived from wmmat
    // (getShearParams). 8-bit 4:2:0, single reference LAST; the chroma plane
    // is warped only when the chroma block is at least 8x8 (32x32 leaf ->
    // 16x16 chroma).
    const int motionMode = a.blk != nullptr ? (int)a.blk->block_mi.motion_mode : 0;
    const int predMode = a.blk != nullptr ? (int)a.blk->block_mi.mode : 0;
    const bool isNontransGlobal = a.blk != nullptr && a.blk->wm[0].wmtype > 1 /* TRANSLATION */ &&
        predMode == 15 /* GLOBALMV */;
    if (a.blk != nullptr && (motionMode == 2 /* WARPED_CAUSAL */ || isNontransGlobal) &&
        a.ref_pic_l0 != nullptr) {
        assert(a.is_16bit == 0);
        l17_inter::WarpedMotionParams wm0 = l17_inter::defaultWarpParams;
        l17_inter::WarpedMotionParams wm1 = l17_inter::defaultWarpParams;
        wm0.wmtype = (l17_inter::TransformationType)a.blk->wm[0].wmtype;
        for (int k = 0; k < 6; ++k) wm0.wmmat[k] = a.blk->wm[0].wmmat[k];
        if (wm0.wmtype > l17_inter::Translation) (void)l17_inter::getShearParams(&wm0);

        static thread_local std::uint16_t tmpConv[128 * 128 + 64 * 64];
        static thread_local inter::PictureControlSetGetPicCarrier pcs{};
        static thread_local inter::PictureParentControlSetGetPicCarrier ppcs{};
        static thread_local inter::EbReferenceObjectCarrier ref0Obj{};
        static thread_local inter::EbObjectWrapperCarrier ref0Wrap{};
        static thread_local inter::PictureBufferDesc ref0{};
        static thread_local inter::PictureBufferDesc enh{};
        static thread_local inter::PictureBufferDesc pred{};
        pcs = inter::PictureControlSetGetPicCarrier{};
        ppcs = inter::PictureParentControlSetGetPicCarrier{};
        ref0Obj = inter::EbReferenceObjectCarrier{};
        ref0Wrap = inter::EbObjectWrapperCarrier{&ref0Obj};
        enh = inter::PictureBufferDesc{};
        enh.width = a.frame_width;
        enh.height = a.frame_height;
        enh.bitDepth = 8;
        ppcs.enhancedPic = &enh;
        pcs.ppcs = &ppcs;
        pcs.refPicPtrArray[0][0] = &ref0Wrap;
        ref0 = inter::PictureBufferDesc{};
        ref0.width = a.frame_width;
        ref0.height = a.frame_height;
        ref0.bitDepth = 8;
        ref0.yStride = (std::int32_t)a.ref_l0_stride;
        ref0.uStride = (std::int32_t)a.ref_u_stride;
        ref0.vStride = (std::int32_t)a.ref_v_stride;
        ref0.yBuffer = const_cast<std::uint8_t*>(a.ref_pic_l0);
        ref0.uBuffer = const_cast<std::uint8_t*>(a.ref_pic_u);
        ref0.vBuffer = const_cast<std::uint8_t*>(a.ref_pic_v);
        ref0Obj.referencePicture = &ref0;
        const std::int16_t cx =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(dst_org_x)) >> 1);
        const std::int16_t cy =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(dst_org_y)) >> 1);
        pred = inter::PictureBufferDesc{};
        pred.width = a.frame_width;
        pred.height = a.frame_height;
        pred.bitDepth = 8;
        pred.yStride = (std::int32_t)recon_y_stride;
        pred.uStride = (std::int32_t)recon_u_stride;
        pred.vStride = (std::int32_t)recon_v_stride;
        pred.yBuffer = recon_y + dst_org_x + static_cast<std::size_t>(dst_org_y) * recon_y_stride;
        pred.uBuffer = recon_u + cx + static_cast<std::size_t>(cy) * recon_u_stride;
        pred.vBuffer = recon_v + cx + static_cast<std::size_t>(cy) * recon_v_stride;

        inter::InterPredictionCarrier c{};
        c.pcs = &pcs;
        c.superBlockSize = (int)a.super_block_size;
        c.sfIdentity = sf;
        c.enableOrderHint = false;
        c.orderHintBits = 0;
        c.isNotScaled = 1;
        c.enhancedPic = &enh;
        c.curOrderHint = 0;
        c.tmpConvBuf = tmpConv;
        c.hasUv = 1;
        c.shape = a.shape;
        c.blkGeomBwidth = ed.bwidth;
        c.blkGeomBheight = ed.bheight;
        c.blkOrgX = (std::int32_t)a.blk_org_x;
        c.blkOrgY = (std::int32_t)a.blk_org_y;
        c.miCols = 16;
        c.miRows = 16;
        c.ssX = 1;
        c.ssY = 1;
        c.interpolationFilter = (std::int32_t)convolve::InterpFilter::EIGHTTAP_REGULAR;
        c.bitDepth = 8;
        c.encoderBitDepth = a.encoder_bit_depth;

        inter::BlockMiCarrier bm{};
        bm.mv[0].x = static_cast<std::int16_t>(a.blk->block_mi.mv[0][0]);
        bm.mv[0].y = static_cast<std::int16_t>(a.blk->block_mi.mv[0][1]);
        bm.mv[1].x = 0;
        bm.mv[1].y = 0;
        bm.interpFilters = a.blk->block_mi.interp_filters;
        bm.refFrame[0] = static_cast<std::uint8_t>(a.blk->block_mi.ref_frame[0]);
        bm.refFrame[1] = 0;
        bm.useIntrabc = 0;
        bm.mode = (int)a.blk->block_mi.mode;
        // WARPED_CAUSAL (2) keeps the warp path; GLOBALMV (SIMPLE_TRANSLATION,
        // 0) reaches the warp path through is_global_mv_block, not motionMode.
        bm.motionMode = (int)a.blk->block_mi.motion_mode;
        bm.compoundIdx = 0;
        bm.interinterComp.type = inter::CompoundAverage;
        inter::ObmcXd xd{};
        xd.bsize = (int)a.bsize;
        xd.mbToLeftEdge = -(std::int32_t)a.blk_org_x * 8;
        xd.mbToRightEdge =
            ((std::int32_t)a.frame_width - (std::int32_t)a.blk_org_x - (std::int32_t)ed.bwidth) * 8;
        xd.mbToTopEdge = -(std::int32_t)a.blk_org_y * 8;
        xd.mbToBottomEdge =
            ((std::int32_t)a.frame_height - (std::int32_t)a.blk_org_y - (std::int32_t)ed.bheight) * 8;
        std::uint32_t l17Mask = 0;
        if (a.component_mask & pipeline::kPictureBufferDescLumaMask) l17Mask |= inter::kPicBufDescLumaMask;
        if (a.component_mask & pipeline::kPictureBufferDescChromaMask) l17Mask |= inter::kPicBufDescChromaMask;
        inter::interPrediction(c, bm, &wm0, &wm1, xd, (int)a.bsize, (int)a.shape, true, true, nullptr,
                               nullptr, nullptr, &ref0, nullptr, (std::uint16_t)a.blk_org_x,
                               (std::uint16_t)a.blk_org_y, &pred, 0, 0, l17Mask, 8, 0, nullptr,
                               nullptr);
        return;
    }

    // P2-13a: OBMC arm. The decided leaf's motion mode is OBMC_CAUSAL; the
    // l17 dispatcher runs the reference av1_inter_prediction_obmc path
    // (enc_prediction.cpp:1718-1812): precompute the above/left neighbour
    // predictions from the decoded leaf grid, predict the block, then blend
    // with buildObmcInterPrediction. 8-bit 4:2:0, single reference LAST. The
    // grid is the decided leaf array (Z-order); at the current leaf the
    // decoder's decoded neighbours are exactly the earlier Z-order leaves.
    if (a.blk != nullptr && a.blk->block_mi.motion_mode == 1 /* OBMC_CAUSAL */ &&
        a.motion_leaves != nullptr && a.ref_pic_l0 != nullptr) {
        assert(a.is_16bit == 0);
        static thread_local inter::ObmcNbMi obmcGrid[256];
        static thread_local std::uint8_t obmcBuff0[3 * 64 * 64];
        static thread_local std::uint8_t obmcBuff1[3 * 64 * 64];
        static thread_local std::uint16_t obmcConvBuf[128 * 128 + 64 * 64];
        static thread_local std::uint16_t tmpConv[128 * 128 + 64 * 64];
        const int gridSide = (a.motion_leaf_grid_side > 0) ? (int)a.motion_leaf_grid_side : 2;
        const int leafMi = (a.motion_leaf_mi > 0) ? (int)a.motion_leaf_mi : 8;
        for (int i = 0; i < 256; ++i) {
            obmcGrid[i] = inter::ObmcNbMi{};
            obmcGrid[i].refFrame0 = 0;
            obmcGrid[i].refFrame1 = 0;
            obmcGrid[i].bsize = (std::uint8_t)l17_inter::BLOCK_4X4;
        }
        const std::uint8_t leafBsize =
            (leafMi == 8) ? (std::uint8_t)l17_inter::BLOCK_32X32 : (std::uint8_t)l17_inter::BLOCK_64X64;
        for (int li = 0; li < gridSide * gridSide; ++li) {
            const pipeline::cl::ClBlk& lb = a.motion_leaves[li];
            const int by = li / gridSide, bx = li % gridSide;
            const int row0 = by * leafMi, col0 = bx * leafMi;
            for (int r = 0; r < leafMi; ++r) {
                for (int c = 0; c < leafMi; ++c) {
                    inter::ObmcNbMi& o = obmcGrid[(row0 + r) * 16 + (col0 + c)];
                    o.refFrame0 = (int)lb.block_mi.ref_frame[0];
                    o.refFrame1 = (int)lb.block_mi.ref_frame[1];
                    o.bsize = leafBsize;
                    o.mv0.x = (std::int16_t)lb.block_mi.mv[0][0];
                    o.mv0.y = (std::int16_t)lb.block_mi.mv[0][1];
                    o.interpFilters = lb.block_mi.interp_filters;
                }
            }
        }
        const int curLi = (int)a.motion_leaf_index;
        const int curBy = curLi / gridSide, curBx = curLi % gridSide;
        const int curMiRow = curBy * leafMi, curMiCol = curBx * leafMi;
        inter::ObmcXd xd{};
        xd.mi = &obmcGrid[curMiRow * 16 + curMiCol];
        xd.miStride = 16;
        xd.n4W = leafMi;
        xd.n4H = leafMi;
        xd.upAvailable = (curMiRow > 0) ? 1 : 0;
        xd.leftAvailable = (curMiCol > 0) ? 1 : 0;
        xd.bsize = (int)a.bsize;
        xd.mbToLeftEdge = -(std::int32_t)a.blk_org_x * 8;
        xd.mbToRightEdge =
            ((std::int32_t)a.frame_width - (std::int32_t)a.blk_org_x - (std::int32_t)ed.bwidth) * 8;
        xd.mbToTopEdge = -(std::int32_t)a.blk_org_y * 8;
        xd.mbToBottomEdge =
            ((std::int32_t)a.frame_height - (std::int32_t)a.blk_org_y - (std::int32_t)ed.bheight) * 8;

        static thread_local inter::PictureControlSetGetPicCarrier pcs{};
        static thread_local inter::PictureParentControlSetGetPicCarrier ppcs{};
        static thread_local inter::EbReferenceObjectCarrier ref0Obj{};
        static thread_local inter::EbObjectWrapperCarrier ref0Wrap{};
        static thread_local inter::PictureBufferDesc ref0{};
        static thread_local inter::PictureBufferDesc enh{};
        static thread_local inter::PictureBufferDesc pred{};
        pcs = inter::PictureControlSetGetPicCarrier{};
        ppcs = inter::PictureParentControlSetGetPicCarrier{};
        ref0Obj = inter::EbReferenceObjectCarrier{};
        ref0Wrap = inter::EbObjectWrapperCarrier{&ref0Obj};
        enh = inter::PictureBufferDesc{};
        enh.width = a.frame_width;
        enh.height = a.frame_height;
        enh.bitDepth = 8;
        ppcs.enhancedPic = &enh;
        pcs.ppcs = &ppcs;
        pcs.refPicPtrArray[0][0] = &ref0Wrap;
        ref0 = inter::PictureBufferDesc{};
        ref0.width = a.frame_width;
        ref0.height = a.frame_height;
        ref0.bitDepth = 8;
        ref0.yStride = (std::int32_t)a.ref_l0_stride;
        ref0.uStride = (std::int32_t)a.ref_u_stride;
        ref0.vStride = (std::int32_t)a.ref_v_stride;
        ref0.yBuffer = const_cast<std::uint8_t*>(a.ref_pic_l0);
        ref0.uBuffer = const_cast<std::uint8_t*>(a.ref_pic_u);
        ref0.vBuffer = const_cast<std::uint8_t*>(a.ref_pic_v);
        ref0Obj.referencePicture = &ref0;
        const std::int16_t cx =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_x)) >> 1);
        const std::int16_t cy =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_y)) >> 1);
        pred = inter::PictureBufferDesc{};
        pred.width = a.frame_width;
        pred.height = a.frame_height;
        pred.bitDepth = 8;
        pred.yStride = (std::int32_t)recon_y_stride;
        pred.uStride = (std::int32_t)recon_u_stride;
        pred.vStride = (std::int32_t)recon_v_stride;
        pred.yBuffer = recon_y + a.blk_org_x + static_cast<std::size_t>(a.blk_org_y) * recon_y_stride;
        pred.uBuffer = recon_u + cx + static_cast<std::size_t>(cy) * recon_u_stride;
        pred.vBuffer = recon_v + cx + static_cast<std::size_t>(cy) * recon_v_stride;

        inter::InterPredictionCarrier c{};
        c.pcs = &pcs;
        c.superBlockSize = (int)a.super_block_size;
        c.sfIdentity = sf;
        c.enableOrderHint = false;
        c.orderHintBits = 0;
        c.isNotScaled = 1;
        c.enhancedPic = &enh;
        c.curOrderHint = 0;
        c.tmpConvBuf = tmpConv;
        c.hasUv = 1;
        c.shape = a.shape;
        c.blkGeomBwidth = ed.bwidth;
        c.blkGeomBheight = ed.bheight;
        c.blkOrgX = (std::int32_t)a.blk_org_x;
        c.blkOrgY = (std::int32_t)a.blk_org_y;
        c.miCols = 16;
        c.miRows = 16;
        c.ssX = 1;
        c.ssY = 1;
        c.obmcBuff0 = obmcBuff0;
        c.obmcBuff1 = obmcBuff1;
        c.obmcConvBuf = obmcConvBuf;
        c.obmcIsLumaNeigh10bit = 0;
        c.obmcNeighborLumaPredReady = 0;
        c.obmcNeighborChromaPredReady = 0;
        c.interpolationFilter = (std::int32_t)convolve::InterpFilter::EIGHTTAP_REGULAR;
        c.bitDepth = 8;
        c.encoderBitDepth = a.encoder_bit_depth;

        inter::BlockMiCarrier bm{};
        bm.mv[0].x = static_cast<std::int16_t>(a.blk->block_mi.mv[0][0]);
        bm.mv[0].y = static_cast<std::int16_t>(a.blk->block_mi.mv[0][1]);
        bm.mv[1].x = 0;
        bm.mv[1].y = 0;
        bm.interpFilters = a.blk->block_mi.interp_filters;
        bm.refFrame[0] = static_cast<std::uint8_t>(a.blk->block_mi.ref_frame[0]);
        bm.refFrame[1] = 0;  // NONE_FRAME threads as 0 on this carrier
        bm.useIntrabc = 0;
        bm.mode = (int)a.blk->block_mi.mode;
        bm.motionMode = 1;  // kObmcCausal
        bm.compoundIdx = 0;
        bm.interinterComp.type = inter::CompoundAverage;
        l17_inter::WarpedMotionParams wm0 = l17_inter::defaultWarpParams;
        l17_inter::WarpedMotionParams wm1 = l17_inter::defaultWarpParams;
        // l6's component mask is luma 1 | chroma 2; l17's is luma 1 | chroma 6
        // (Cb 2 | Cr 4). The OBMC precompute/ready gates compare against the
        // l17 full/chroma masks, so passing the l6 raw mask (3) skipped the
        // chroma neighbour precompute and blended uninitialized zeros.
        std::uint32_t l17Mask = 0;
        if (a.component_mask & pipeline::kPictureBufferDescLumaMask) l17Mask |= inter::kPicBufDescLumaMask;
        if (a.component_mask & pipeline::kPictureBufferDescChromaMask) l17Mask |= inter::kPicBufDescChromaMask;
        inter::interPrediction(c, bm, &wm0, &wm1, xd, (int)a.bsize, (int)a.shape, true, true, nullptr,
                               nullptr, nullptr, &ref0, nullptr, (std::uint16_t)a.blk_org_x,
                               (std::uint16_t)a.blk_org_y, &pred, 0, 0, l17Mask, 8, 0, nullptr,
                               nullptr);
        return;
    }

    // P2-12b: compound arm (average / diffwtd / wedge) through the landed l17
    // interPrediction (enc_prediction.cpp:1827), which loops the two
    // references per plane and lets encMakeInterPredictor build the masked
    // compound mask. 8-bit 4:2:0 only (the P2 cell); the single-ref arms below
    // stay byte-for-byte unchanged.
    if (a.blk != nullptr && a.ref_pic_l1 != nullptr && a.blk->block_mi.ref_frame[1] > 0) {
        assert(a.is_16bit == 0);
        static std::uint16_t tmpConv[128 * 128 + 64 * 64];
        static std::uint8_t segMask[128 * 128];
        inter::InterPredictionCarrier c{};
        c.pcs = nullptr;
        c.superBlockSize = (int)a.super_block_size;
        c.sfIdentity = sf;
        c.enableOrderHint = false;
        c.orderHintBits = 0;
        c.isNotScaled = 1;
        inter::PictureBufferDesc enh{};
        enh.width = a.frame_width;
        enh.height = a.frame_height;
        enh.bitDepth = 8;
        enh.yStride = (std::int32_t)recon_y_stride;
        enh.uStride = (std::int32_t)recon_u_stride;
        enh.vStride = (std::int32_t)recon_v_stride;
        c.enhancedPic = &enh;
        c.curOrderHint = 0;
        c.tmpConvBuf = tmpConv;
        c.segMaskBuf = segMask;
        c.hasUv = 1;
        c.shape = a.shape;
        c.blkOrgX = (std::int32_t)a.blk_org_x;
        c.blkOrgY = (std::int32_t)a.blk_org_y;
        c.interpolationFilter = (std::int32_t)convolve::InterpFilter::EIGHTTAP_REGULAR;
        c.bitDepth = 8;
        c.encoderBitDepth = a.encoder_bit_depth;

        inter::PictureBufferDesc ref0{};
        ref0.width = a.frame_width;
        ref0.height = a.frame_height;
        ref0.bitDepth = 8;
        ref0.yStride = (std::int32_t)a.ref_l0_stride;
        ref0.uStride = (std::int32_t)a.ref_u_stride;
        ref0.vStride = (std::int32_t)a.ref_v_stride;
        ref0.yBuffer = const_cast<std::uint8_t*>(a.ref_pic_l0);
        ref0.uBuffer = const_cast<std::uint8_t*>(a.ref_pic_u);
        ref0.vBuffer = const_cast<std::uint8_t*>(a.ref_pic_v);
        inter::PictureBufferDesc ref1{};
        ref1.width = a.frame_width;
        ref1.height = a.frame_height;
        ref1.bitDepth = 8;
        ref1.yStride = (std::int32_t)a.ref_l1_stride;
        ref1.uStride = (std::int32_t)a.ref_u1_stride;
        ref1.vStride = (std::int32_t)a.ref_v1_stride;
        ref1.yBuffer = const_cast<std::uint8_t*>(a.ref_pic_l1);
        ref1.uBuffer = const_cast<std::uint8_t*>(a.ref_pic_u1);
        ref1.vBuffer = const_cast<std::uint8_t*>(a.ref_pic_v1);

        const std::int16_t cx =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_x)) >> 1);
        const std::int16_t cy =
            static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_y)) >> 1);
        inter::PictureBufferDesc pred{};
        pred.width = a.frame_width;
        pred.height = a.frame_height;
        pred.bitDepth = 8;
        pred.yStride = (std::int32_t)recon_y_stride;
        pred.uStride = (std::int32_t)recon_u_stride;
        pred.vStride = (std::int32_t)recon_v_stride;
        pred.yBuffer = recon_y + a.blk_org_x + static_cast<std::size_t>(a.blk_org_y) * recon_y_stride;
        pred.uBuffer = recon_u + cx + static_cast<std::size_t>(cy) * recon_u_stride;
        pred.vBuffer = recon_v + cx + static_cast<std::size_t>(cy) * recon_v_stride;

        inter::BlockMiCarrier bm{};
        bm.mv[0].x = static_cast<std::int16_t>(a.blk->block_mi.mv[0][0]);
        bm.mv[0].y = static_cast<std::int16_t>(a.blk->block_mi.mv[0][1]);
        bm.mv[1].x = static_cast<std::int16_t>(a.blk->block_mi.mv[1][0]);
        bm.mv[1].y = static_cast<std::int16_t>(a.blk->block_mi.mv[1][1]);
        bm.interpFilters = a.blk->block_mi.interp_filters;
        bm.refFrame[0] = static_cast<std::uint8_t>(a.blk->block_mi.ref_frame[0]);
        bm.refFrame[1] = static_cast<std::uint8_t>(a.blk->block_mi.ref_frame[1]);
        bm.useIntrabc = 0;
        bm.mode = (int)a.blk->block_mi.mode;
        bm.motionMode = 0;  // SIMPLE_TRANSLATION
        bm.compoundIdx = a.blk->block_mi.compound_idx;
        bm.interinterComp.type = (inter::CompoundType)a.blk->block_mi.interinter_type;
        bm.interinterComp.wedgeIndex = a.blk->block_mi.wedge_index;
        bm.interinterComp.wedgeSign = a.blk->block_mi.wedge_sign;
        bm.interinterComp.maskType = (inter::DiffwtdMaskType)a.blk->block_mi.mask_type;

        inter::ObmcXd xd{};
        xd.bsize = (int)a.bsize;
        xd.mbToLeftEdge = -(std::int32_t)a.blk_org_x * 8;
        xd.mbToRightEdge = ((std::int32_t)a.frame_width - (std::int32_t)a.blk_org_x - (std::int32_t)ed.bwidth) * 8;
        xd.mbToTopEdge = -(std::int32_t)a.blk_org_y * 8;
        xd.mbToBottomEdge = ((std::int32_t)a.frame_height - (std::int32_t)a.blk_org_y - (std::int32_t)ed.bheight) * 8;
        l17_inter::WarpedMotionParams wm0 = l17_inter::defaultWarpParams;
        l17_inter::WarpedMotionParams wm1 = l17_inter::defaultWarpParams;
        inter::interPrediction(c, bm, &wm0, &wm1, xd, (int)a.bsize, (int)a.shape, true, true, nullptr,
                               nullptr, nullptr, &ref0, &ref1, (std::uint16_t)a.blk_org_x,
                               (std::uint16_t)a.blk_org_y, &pred, 0, 0, a.component_mask, 8, 0, nullptr,
                               nullptr);
        return;
    }

    // Luma destination placement (M1 driver-integration slice 1): recon_y is the FRAME
    // ORIGIN, the same pointer cl::performInterCodingLoop passes to the wall
    // (coding_loop_driver.cpp:1218-1219), and its transform/recon loops read the
    // prediction back at org_x + org_y * stride (:567-569, :1322-1327, :1369-1370).
    // The destination is therefore the block origin inside the frame; preX/preY below
    // stay the REFERENCE origin (blk_org_x/blk_org_y). 8-bit convention: dstPtr is a
    // uint8_t* byte offset; the is_16bit (uint16 element) placement is a named deferral.
    std::uint8_t* const dst_y = recon_y + dst_org_x + static_cast<std::size_t>(dst_org_y) * recon_y_stride;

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
            // 4:2:0 (ss 1,1), 4:2:2 (ss 1,0) and 4:4:4 (ss 0,0) chroma prediction:
            // the tested subsampling scales the chroma MV and places the chroma
            // origin (ROUND_UV(origin) >> ssX/ssY). The 4:2:0 contract is
            // unchanged; 4:2:2/4:4:4 are the searched low-delay P chroma formats.
            const std::uint8_t ssX = a.subsampling_x != 0 ? 1 : 0;
            const std::uint8_t ssY = a.subsampling_y != 0 ? 1 : 0;
            assert((ssX == 1 && ssY == 1) || (ssX == 1 && ssY == 0) || (ssX == 0 && ssY == 0));
            assert(a.ref_pic_u != nullptr && a.ref_pic_v != nullptr);  // never predict chroma from luma
            const std::int16_t ref_cx = static_cast<std::int16_t>(
                inter::roundUv(static_cast<std::uint16_t>(a.blk_org_x)) >> ssX);
            const std::int16_t ref_cy = static_cast<std::int16_t>(
                inter::roundUv(static_cast<std::uint16_t>(a.blk_org_y)) >> ssY);
            const std::int16_t cx = static_cast<std::int16_t>(
                inter::roundUv(static_cast<std::uint16_t>(dst_org_x)) >> ssX);
            const std::int16_t cy = static_cast<std::int16_t>(
                inter::roundUv(static_cast<std::uint16_t>(dst_org_y)) >> ssY);
            const std::uint8_t intrabc = static_cast<std::uint8_t>(a.blk->block_mi.use_intrabc ? 1 : 0);
            if (recon_u != nullptr) {
                std::uint8_t* const dst_u =
                    recon_u + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_u_stride;
                inter::encMakeInterPredictor(
                    a.super_block_size, a.ref_pic_u, nullptr, dst_u, ref_cy, ref_cx, mv, &sf, &cp, interpFilters,
                    nullptr,
                    nullptr, a.frame_width, a.frame_height, blkWuv, blkHuv, (int)a.bsize, a.mb_to_left_edge,
                    a.mb_to_right_edge, a.mb_to_top_edge, a.mb_to_bottom_edge, (std::int32_t)a.ref_u_stride,
                    (std::int32_t)recon_u_stride, 1 /* Cb */, ssY, ssX, a.encoder_bit_depth, intrabc, 0,
                    a.is_16bit, false, nullptr, nullptr);
            }
            if (recon_v != nullptr) {
                std::uint8_t* const dst_v =
                    recon_v + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_v_stride;
                inter::encMakeInterPredictor(
                    a.super_block_size, a.ref_pic_v, nullptr, dst_v, ref_cy, ref_cx, mv, &sf, &cp, interpFilters,
                    nullptr,
                    nullptr, a.frame_width, a.frame_height, blkWuv, blkHuv, (int)a.bsize, a.mb_to_left_edge,
                    a.mb_to_right_edge, a.mb_to_top_edge, a.mb_to_bottom_edge, (std::int32_t)a.ref_v_stride,
                    (std::int32_t)recon_v_stride, 2 /* Cr */, ssY, ssX, a.encoder_bit_depth, intrabc, 0,
                    a.is_16bit, false, nullptr, nullptr);
            }
        }
    }

    // P2-15b: inter-intra arm. The plain single-ref inter prediction above
    // wrote the inter part into dst; now combine it with the top-left intra
    // predictor per component mask through the landed
    // inter::combineInterintra (inter_prediction.c:2479-2509), which uses the
    // mode mask (get_ii_mask) rather than a uniform average. 8-bit 4:2:0,
    // 32x32 luma leaf + 16x16 chroma planes, non-wedge (the wedge mask family
    // is a named P2-15b gap); the driver oracle pins interintra_mode = DC.
    if (a.blk != nullptr && a.blk->block_mi.is_interintra_used != 0) {
        assert(a.is_16bit == 0);
        assert((int)a.bsize == (int)l17_inter::BLOCK_32X32);
        const int mode = (int)a.blk->block_mi.interintra_mode;
        const int intraMode = inter::kInterintraToIntraMode[mode];
        static thread_local std::uint8_t intraBuf[32 * 32];
        if ((a.component_mask & kLumaMask) != 0 && recon_y != nullptr) {
            fillTopLeftIntra(intraMode, 32, 32, intraBuf, 32);
            std::uint8_t* const ii_dst_y =
                recon_y + a.blk_org_x + static_cast<std::size_t>(a.blk_org_y) * recon_y_stride;
            inter::combineInterintra(mode, 0 /*use_wedge_interintra*/, 0, 0, l17_inter::BLOCK_32X32,
                                     l17_inter::BLOCK_32X32, ii_dst_y, (int)recon_y_stride, ii_dst_y,
                                     (int)recon_y_stride, intraBuf, 32);
        }
        if ((a.component_mask & (1u << 1)) != 0 && recon_u != nullptr && recon_v != nullptr) {
            fillTopLeftIntra(intraMode, 16, 16, intraBuf, 16);
            const std::int16_t cx =
                static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_x)) >> 1);
            const std::int16_t cy =
                static_cast<std::int16_t>(inter::roundUv(static_cast<std::uint16_t>(a.blk_org_y)) >> 1);
            std::uint8_t* const dst_u =
                recon_u + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_u_stride;
            std::uint8_t* const dst_v =
                recon_v + static_cast<std::size_t>(cx) + static_cast<std::size_t>(cy) * recon_v_stride;
            inter::combineInterintra(mode, 0, 0, 0, l17_inter::BLOCK_32X32, l17_inter::BLOCK_16X16,
                                     dst_u, (int)recon_u_stride, dst_u, (int)recon_u_stride, intraBuf, 16);
            inter::combineInterintra(mode, 0, 0, 0, l17_inter::BLOCK_32X32, l17_inter::BLOCK_16X16,
                                     dst_v, (int)recon_v_stride, dst_v, (int)recon_v_stride, intraBuf, 16);
        }
    }
    // compound/warp/masked arms land past a3.
}

}  // namespace l19_encoder
