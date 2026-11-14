// l17_inter - the enc_inter_prediction.c driver surface (A3G). Ported 1:1
// from third_party/SVT-AV1/Source/Lib/Codec/enc_inter_prediction.c (with the
// conv_params factory from convolve.h). Every ported function cites its
// reference span; parks and deviations are named at their declaration.
//
// The struct walls (PictureControlSet / ModeDecisionContext / SequenceControlSet
// / ModeDecisionCandidate / BlkStruct / MacroBlockD / EbPictureBufferDesc /
// Av1Common) thread as minimal carrier structs mirroring the consumed fields -
// the AMVP1 / RE8A DeblockContext precedent. The heavy driver shells whose
// callers own the walls stay parked, named, in the slice report.
//
// LANDED (A3G2):
//  - get_recon_pic / get_ref_pic_buffer (enc:25-:53) over the GetPic carriers
//  - get_list_idx / get_ref_frame_idx (inter_prediction.h:505-:515)
//  - get_conv_params_no_round (convolve.h:41-:66)
#pragma once

#include <cstdint>

#include "inter_prediction.h"

namespace inter {

// ---------- the picture-buffer carriers ----------

// The EbPictureBufferDesc read surface (picture_buffer_desc.h) the drivers
// consume. Fields are added per slice as the drivers need them; this is the
// A3G2 base set (dims, bit depth, plane strides, plane buffers, bit-inc
// planes). The allocation walls (buffer_init / dctor) stay parked in l18.
struct PictureBufferDesc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t bitDepth;
    std::int32_t yStride;
    std::int32_t uStride;
    std::int32_t vStride;
    std::uint8_t* yBuffer;
    std::uint8_t* uBuffer;
    std::uint8_t* vBuffer;
    std::uint8_t* yBufferBitInc;
    std::uint8_t* uBufferBitInc;
    std::uint8_t* vBufferBitInc;
};

// The EbReferenceObject read surface (reference_object.h): the reference
// picture pointer.
struct EbReferenceObjectCarrier {
    PictureBufferDesc* referencePicture; // ->reference_picture
};

// The EbObjectWrapper shape: object_ptr points at the object.
struct EbObjectWrapperCarrier {
    EbReferenceObjectCarrier* objectPtr; // ->object_ptr
};

// The EncDecContext read surface (enc_dec_process.h): the two recon buffers.
struct EncDecContextCarrier {
    PictureBufferDesc* reconPic;      // ->recon_pic
    PictureBufferDesc* reconPic16bit; // ->recon_pic_16bit
};

// The PictureParentControlSet read surface for get_recon_pic
// (pcs.h): is_ref, ref_pic_wrapper, enc_dec_ptr, render size.
struct PictureParentControlSetGetPicCarrier {
    std::uint8_t isRef;                      // ->is_ref
    EbObjectWrapperCarrier* refPicWrapper;   // ->ref_pic_wrapper
    EncDecContextCarrier* encDecPtr;         // ->enc_dec_ptr
    std::uint32_t renderWidth;               // ->render_width
    std::uint32_t renderHeight;              // ->render_height
};

// The PictureControlSet read surface for the two getters (pcs.h:176): the
// parent pointer and the ref wrapper array [MAX_NUM_OF_REF_PIC_LIST=2]
// [REF_LIST_MAX_DEPTH=4] (EbSvtAv1Enc.h).
struct PictureControlSetGetPicCarrier {
    PictureParentControlSetGetPicCarrier* ppcs;
    EbObjectWrapperCarrier* refPicPtrArray[2][4];
};

// ---------- A3G2: the getters + the conv-params factory ----------

// ref_type_to_list_idx / get_list_idx, inter_prediction.h:505-:509.
std::uint8_t getListIdx(std::uint8_t refType);

// ref_type_to_ref_idx / get_ref_frame_idx, inter_prediction.h:511-:515.
std::uint8_t getRefFrameIdx(std::uint8_t refType);

// svt_aom_get_recon_pic, enc_inter_prediction.c:25-:44.
PictureBufferDesc* getReconPic(const PictureControlSetGetPicCarrier& pcs, bool isHighbd);

// svt_aom_get_ref_pic_buffer, enc_inter_prediction.c:46-:53.
PictureBufferDesc* getRefPicBuffer(const PictureControlSetGetPicCarrier& pcs, int rf);

// get_conv_params_no_round, convolve.h:41-:66. ROUND0_BITS = 3 /
// COMPOUND_ROUND1_BITS = 7 (convolve.h:22-:23); FILTER_BITS = 7 (filter.h:22).
ConvolveParams getConvParamsNoRound(int doAverage, ConvBufType* dst, int dstStride, int isCompound, int bd);

} // namespace inter
