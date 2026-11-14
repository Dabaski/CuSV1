#include "enc_prediction.h"

#include <cassert>

namespace inter {

namespace {

// ref_type_to_list_idx, inter_prediction.h:505 (REFS_PER_FRAME + 1 = 8 rows).
const std::uint8_t kRefTypeToListIdx[8] = {0, 0, 0, 0, 0, 1, 1, 1};

// ref_type_to_ref_idx, inter_prediction.h:511.
const std::uint8_t kRefTypeToRefIdx[8] = {0, 0, 1, 2, 3, 0, 1, 2};

// convolve.h:22-:23.
constexpr int kRound0Bits = 3;
constexpr int kCompoundRound1Bits = 7;

} // namespace

// get_list_idx, inter_prediction.h:507-:509.
std::uint8_t getListIdx(std::uint8_t refType) {
    return kRefTypeToListIdx[refType];
}

// get_ref_frame_idx, inter_prediction.h:513-:515.
std::uint8_t getRefFrameIdx(std::uint8_t refType) {
    return kRefTypeToRefIdx[refType];
}

// svt_aom_get_recon_pic, enc_inter_prediction.c:25-:44.
PictureBufferDesc* getReconPic(const PictureControlSetGetPicCarrier& pcs, bool isHighbd) {
    PictureBufferDesc* reconPtr;
    if (!isHighbd) {
        if (pcs.ppcs->isRef) {
            reconPtr = pcs.ppcs->refPicWrapper->objectPtr->referencePicture;
        } else {
            reconPtr = pcs.ppcs->encDecPtr->reconPic; // OMK
        }
    } else {
        reconPtr = pcs.ppcs->encDecPtr->reconPic16bit;
    }

    // recon buffer is created in full resolution, it is resized to difference size
    // when reference scaling enabled. recon width and height should be adjusted to
    // upscaled render size
    if (reconPtr && (pcs.ppcs->renderWidth != reconPtr->width || pcs.ppcs->renderHeight != reconPtr->height)) {
        reconPtr->width = pcs.ppcs->renderWidth;
        reconPtr->height = pcs.ppcs->renderHeight;
    }
    return reconPtr;
}

// svt_aom_get_ref_pic_buffer, enc_inter_prediction.c:46-:53.
PictureBufferDesc* getRefPicBuffer(const PictureControlSetGetPicCarrier& pcs, int rf) {
    if (rf <= 0 /*INTRA_FRAME*/ || rf >= 8 /*REF_FRAMES*/) {
        return nullptr;
    }
    const std::uint8_t listIdx = getListIdx((std::uint8_t)rf);
    const std::uint8_t refIdx = getRefFrameIdx((std::uint8_t)rf);
    return pcs.refPicPtrArray[listIdx][refIdx]->objectPtr->referencePicture;
}

// get_conv_params_no_round, convolve.h:41-:66.
ConvolveParams getConvParamsNoRound(int doAverage, ConvBufType* dst, int dstStride, int isCompound, int bd) {
    ConvolveParams convParams;

    convParams.doAverage = doAverage;
    assert(!(doAverage && !isCompound));
    convParams.isCompound = isCompound;
    convParams.round0 = kRound0Bits;
    convParams.round1 = isCompound ? kCompoundRound1Bits : 2 * convolve::filterBits - convParams.round0;
    const int intbufrange = bd + convolve::filterBits - convParams.round0 + 2;
    if (intbufrange > 16) {
        convParams.round0 += intbufrange - 16;
        if (!isCompound) {
            convParams.round1 -= intbufrange - 16;
        }
    }
    convParams.dst = dst;
    convParams.dstStride = dstStride;
    convParams.useJntCompAvg = 0;
    convParams.fwdOffset = 0;
    convParams.bckOffset = 0;
    convParams.useDistWtdCompAvg = 0;

    return convParams;
}

} // namespace inter
