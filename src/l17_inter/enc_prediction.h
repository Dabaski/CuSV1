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
#include "warped_motion.h"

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

// ---------- A3G3: the masked-compound chain ----------

// mi_size_wide_log2 / mi_size_high_log2, common_utils.c:211-:212.
extern const std::uint8_t miSizeWideLog2[22];
extern const std::uint8_t miSizeHighLog2[22];

// diffwtd_mask_d16 + svt_av1_build_compound_diffwtd_mask_d16_c,
// C_DEFAULT/inter_prediction_c.c:15-:43. LOCAL TWIN (the l9 cdefault_extra
// buildCompoundDiffwtdMaskD16 threads round_0/round_1 as parameters and l17
// cannot link l9 - the SYM1 duplication precedent); this twin takes the
// ConvolveParams the reference's caller holds. The mask stride is COMPACT
// (w).
void buildCompoundDiffwtdMaskD16(std::uint8_t* mask, int maskType, const ConvBufType* src0, int src0Stride,
                                 const ConvBufType* src1, int src1Stride, int h, int w, const ConvolveParams* convParams,
                                 int bd);

// av1_get_compound_type_mask, inter_prediction.c:2343-:2356 (file-local
// static in the reference; exported for testability, the DF1 precedent).
// WEDGE -> the contiguous soft mask; DIFFWTD -> seg_mask.
const std::uint8_t* getCompoundTypeMask(const InterInterCompoundData* compData, std::uint8_t* segMask, int bsize);

// svt_aom_build_masked_compound_no_round, inter_prediction.c:2358-:2399.
// is16bit selects the highbd d16 blend; subw/subh derive from the log2 mi
// tables vs (h, w) per the reference's own derivation.
void buildMaskedCompoundNoRound(std::uint8_t* dst, int dstStride, const ConvBufType* src0, int src0Stride,
                                const ConvBufType* src1, int src1Stride, const InterInterCompoundData* compData,
                                std::uint8_t* segMask, int bsize, int h, int w, const ConvolveParams* convParams,
                                std::uint8_t bitDepth, bool is16bit);

// av1_make_masked_scaled_inter_predictor, enc_inter_prediction.c:77-:195.
// srcPtr is the ALREADY OFFSET source pointer (the reference's src_mod);
// the Pack2dFn is the PO1-parked svt_aom_pack2d_src threaded as an
// injectable callee (the A3E packBlock precedent).
void makeMaskedScaledInterPredictor(const std::uint8_t* srcPtr, const std::uint8_t* srcPtr2b, std::uint32_t srcStride,
                                    std::uint8_t* dstPtr, std::uint32_t dstStride, int bsize, std::uint8_t bwidth,
                                    std::uint8_t bheight, std::uint32_t interpFilters, const SubpelParams* subpelParams,
                                    const ScaleFactors* sf, ConvolveParams* convParams,
                                    const InterInterCompoundData* compData, std::uint8_t* segMask,
                                    std::uint8_t bitdepth, std::uint8_t plane, std::uint8_t useIntrabc,
                                    std::uint8_t is16bit, Pack2dFn pack2d);

// av1_make_masked_warp_inter_predictor, enc_inter_prediction.c:1638-:1713.
// The use_hbd arm of the in-body svt_av1_warp_plane call ASSERT-PARKS (the
// hbd warp twin is parked in the landed warp port); the 8-bit arm is live.
void makeMaskedWarpInterPredictor(const std::uint8_t* srcPtr, const std::uint8_t* src2bPtr, std::uint32_t srcStride,
                                  std::uint16_t bufWidth, std::uint16_t bufHeight, std::uint8_t* dstPtr,
                                  std::uint32_t dstStride, int bsize, std::uint8_t bwidth, std::uint8_t bheight,
                                  ConvolveParams* convParams, const InterInterCompoundData* compData,
                                  std::uint8_t* segMask, std::uint8_t bitdepth, std::uint8_t plane,
                                  std::uint16_t puOriginX, std::uint16_t puOriginY,
                                  l17_inter::WarpedMotionParams* wmParamsL1, bool is16bit);

// svt_aom_enc_make_inter_predictor, enc_inter_prediction.c:2509-:2680. The
// scs wall threads as superBlockSize; the av1xd wall as the four mb_to_*_
// edge parameters (the landed computeSubpelParams carrier shape).
void encMakeInterPredictor(int superBlockSize, const std::uint8_t* srcPtr, const std::uint8_t* srcPtr2b,
                           std::uint8_t* dstPtr, std::int16_t preY, std::int16_t preX, Mv mv, const ScaleFactors* sf,
                           ConvolveParams* convParams, std::uint32_t interpFilters,
                           const InterInterCompoundData* interinterComp, std::uint8_t* segMask,
                           std::uint16_t frameWidth, std::uint16_t frameHeight, std::uint8_t blkWidth,
                           std::uint8_t blkHeight, int bsize, int mbToLeftEdge, int mbToRightEdge, int mbToTopEdge,
                           int mbToBottomEdge, std::int32_t srcStride, std::int32_t dstStride, std::uint8_t plane,
                           std::uint32_t ssY, std::uint32_t ssX, std::uint8_t bitDepth, std::uint8_t useIntrabc,
                           std::uint8_t isMaskedCompound, std::uint8_t is16bit, bool isWm,
                           l17_inter::WarpedMotionParams* wmParams, Pack2dFn pack2d);

// enc_make_inter_predictor_pd0, enc_inter_prediction.c:2503-:2507: the pd0
// facade over the landed interPredictorPd0.
void encMakeInterPredictorPd0(const std::uint8_t* src, std::uint8_t* dst, SubpelParams* subpelParams,
                              ConvolveParams* convParams, std::uint8_t blkWidth, std::uint8_t blkHeight,
                              std::int32_t srcStride, std::int32_t dstStride);

} // namespace inter
