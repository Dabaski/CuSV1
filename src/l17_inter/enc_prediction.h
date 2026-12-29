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
    std::int32_t yStrideBitInc; // A3G5: the light-pd1 ADD_OFFSET_OR_NULL reads
    std::int32_t uStrideBitInc;
    std::int32_t vStrideBitInc;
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
// (pcs.h): is_ref, ref_pic_wrapper, enc_dec_ptr, render size. A3G4 adds the
// enhanced_pic read (the OBMC tmp staging dims come from
// pcs->ppcs->enhanced_pic).
struct PictureParentControlSetGetPicCarrier {
    std::uint8_t isRef;                      // ->is_ref
    EbObjectWrapperCarrier* refPicWrapper;   // ->ref_pic_wrapper
    EncDecContextCarrier* encDecPtr;         // ->enc_dec_ptr
    std::uint32_t renderWidth;               // ->render_width
    std::uint32_t renderHeight;              // ->render_height
    PictureBufferDesc* enhancedPic;          // ->enhanced_pic
    std::uint8_t isNotScaled;                // ->is_not_scaled (A3G5)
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
// The in-body svt_av1_warp_plane call routes through av1WarpPlane: the
// 8-bit arm uses warpPlane and the use_hbd arm uses highbdWarpPlane over the
// packed 8-bit/2-bit reference planes.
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

// ---------- A3G4: the OBMC chain ----------

// pic_buffer_desc.h:23-:29 component-mask flags.
constexpr std::uint32_t kPicBufDescYFlag = 1;
constexpr std::uint32_t kPicBufDescCbFlag = 2;
constexpr std::uint32_t kPicBufDescCrFlag = 4;
constexpr std::uint32_t kPicBufDescLumaMask = kPicBufDescYFlag;
constexpr std::uint32_t kPicBufDescChromaMask = kPicBufDescCbFlag | kPicBufDescCrFlag;
constexpr std::uint32_t kPicBufDescFullMask = kPicBufDescYFlag | kPicBufDescCbFlag | kPicBufDescCrFlag;

// definitions.h:353-:354.
constexpr int kMiSizeLog2 = 2;
constexpr int kMiSize = 1 << kMiSizeLog2;

// ROUND_UV, definitions.h:327 - floor to a multiple of 8.
inline std::uint16_t roundUv(std::uint16_t x) {
    return (std::uint16_t)((x >> 3) << 3);
}

// max_neighbor_obmc, enc_inter_prediction.c:707 (input: log2 of length).
extern const int kMaxNeighborObmc[6];

// The build_prediction_ctxt read surface (enc:681-:703). The cm wall
// threads as miCols/miRows/ssX/ssY; enhanced_pic dims as tmpWidth/tmpHeight.
struct BuildPredictionCtxt {
    int superBlockSize; // the scs wall (scs->sb_size)
    int miCols;
    int miRows;
    int miRow;
    int miCol;
    std::uint8_t* tmpBuf[3];
    int tmpWidth;
    int tmpHeight;
    int tmpStride[3];
    int mbToFarEdge;
    int ssX;
    int ssY;
    const PictureControlSetGetPicCarrier* pcs;
    Mv mv;
    std::uint16_t puOriginX;
    std::uint16_t puOriginY;
    PictureBufferDesc* refPicList0;
    PictureBufferDesc predictionPtr; // by value, as in the reference
    std::uint16_t dstOriginX;
    std::uint16_t dstOriginY;
    std::uint32_t componentMask;
    std::uint16_t* obmcConvBuf;
};

// av1_setup_build_prediction_by_above_pred, enc:773-:783. NAMED DEVIATION:
// the reference copies *above_mbmi into a local backup first; the reads are
// identical on the original, so the copy is dropped.
void obmcSetupBuildPredictionByAbovePred(ObmcXd* xd, int relMiCol, std::uint8_t aboveMiWidth, const ObmcNbMi* aboveMbmi,
                                         BuildPredictionCtxt* ctxt);

// av1_setup_build_prediction_by_left_pred, enc:785-:793.
void obmcSetupBuildPredictionByLeftPred(ObmcXd* xd, int relMiRow, std::uint8_t leftMiHeight, const ObmcNbMi* leftMbmi,
                                        BuildPredictionCtxt* ctxt);

// get_single_prediction_for_obmc_luma, enc:962-:1020 (8-bit) /
// get_single_prediction_for_obmc_luma_hbd, enc:795-:855 (is16bit). The scs
// wall threads as superBlockSize; the xd wall as the ObmcXd carrier.
void getSinglePredictionForObmcLuma(int superBlockSize, std::uint32_t interpFilters, const ObmcXd& xd, Mv mv,
                                    std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth,
                                    std::uint8_t bheight, PictureBufferDesc* refPicList0,
                                    PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                                    std::uint16_t dstOriginY, std::uint16_t* obmcConvBuf, bool is16bit);

// get_single_prediction_for_obmc_chroma (+_hbd), enc:1022-:1122 / :857-:960.
void getSinglePredictionForObmcChroma(int superBlockSize, std::uint32_t interpFilters, const ObmcXd& xd, Mv mv,
                                      std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth,
                                      std::uint8_t bheight, PictureBufferDesc* refPicList0,
                                      PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                                      std::uint16_t dstOriginY, int ssX, int ssY, std::uint16_t* obmcConvBuf,
                                      bool is16bit);

// build_prediction_by_above_preds, enc:1339-:1382. The cm wall threads as
// (miCols, miRows, ssX, ssY); enhanced_pic dims as (tmpWidth, tmpHeight).
void buildPredictionByAbovePreds(std::uint32_t componentMask, int bsize, const PictureControlSetGetPicCarrier* pcs,
                                 int superBlockSize, int tmpWidth, int tmpHeight, ObmcXd* xd, int miRow, int miCol,
                                 std::uint8_t* tmpBuf[3], int tmpStride[3], std::uint8_t is16bit,
                                 std::uint16_t* obmcConvBuf, int miCols, int miRows, int ssX, int ssY);

// build_prediction_by_left_preds, enc:1384-:1428.
void buildPredictionByLeftPreds(std::uint32_t componentMask, int bsize, const PictureControlSetGetPicCarrier* pcs,
                                int superBlockSize, int tmpWidth, int tmpHeight, ObmcXd* xd, int miRow, int miCol,
                                std::uint8_t* tmpBuf[3], int tmpStride[3], std::uint8_t is16bit,
                                std::uint16_t* obmcConvBuf, int miCols, int miRows, int ssX, int ssY);

// obmc_inter_pred_ctxt, enc:1430-:1440.
struct ObmcInterPredCtxt {
    std::uint8_t** adjacent;
    int* adjacentStride;
    std::uint8_t* finalDstPtrY;
    std::uint16_t finalDstStrideY;
    std::uint8_t* finalDstPtrU;
    std::uint16_t finalDstStrideU;
    std::uint8_t* finalDstPtrV;
    std::uint16_t finalDstStrideV;
    std::uint32_t componentMask;
};

// build_obmc_inter_pred_above, enc:1442-:1482 (file-local static in the
// reference; exported for testability, the DF1 precedent).
void buildObmcInterPredAbove(std::uint8_t is16bit, ObmcXd* xd, int relMiCol, std::uint8_t aboveMiWidth,
                             const ObmcNbMi* aboveMi, void* funCtxt);

// build_obmc_inter_pred_left, enc:1484-:1523.
void buildObmcInterPredLeft(std::uint8_t is16bit, ObmcXd* xd, int relMiRow, std::uint8_t leftMiHeight,
                            const ObmcNbMi* leftMi, void* funCtxt);

// svt_aom_highbd_blend_a64_vmask_16bit / hmask_16bit, inter_prediction.c
// :2511-:2554 region (the OBMC 16-bit overlap blends; the 8-bit twins are
// the A3G1 blendA64Vmask/Hmask). NAMED DEVIATION: uint16 planes directly.
void highbdBlendA64Vmask16bit(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                              std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                              const std::uint8_t* mask, int w, int h, int bd);
void highbdBlendA64Hmask16bit(std::uint16_t* dst, std::uint32_t dstStride, const std::uint16_t* src0,
                              std::uint32_t src0Stride, const std::uint16_t* src1, std::uint32_t src1Stride,
                              const std::uint8_t* mask, int w, int h, int bd);

// av1_build_obmc_inter_prediction, enc:1529-:1579.
void buildObmcInterPrediction(std::uint8_t* finalDstPtrY, std::uint16_t finalDstStrideY, std::uint8_t* finalDstPtrU,
                              std::uint16_t finalDstStrideU, std::uint8_t* finalDstPtrV,
                              std::uint16_t finalDstStrideV, std::uint32_t componentMask, int bsize,
                              const PictureControlSetGetPicCarrier* pcs, ObmcXd* xd, int miRow, int miCol,
                              std::uint8_t* above[3], int aboveStride[3], std::uint8_t* left[3], int leftStride[3],
                              std::uint8_t is16bit, int miCols, int miRows);

// The svt_aom_precompute_obmc_data read surface of ModeDecisionContext
// (+ BlkGeom + BlkStruct->av1xd) (enc:1822-:1880). The three ready flags are
// in/out.
struct PrecomputeObmcCtx {
    std::uint8_t* obmcBuff0;
    std::uint8_t* obmcBuff1;
    std::uint32_t bwidth; // blk_geom->bwidth
    std::uint32_t bheight;
    int bsize;
    std::uint8_t hbdMd; // SVT_EFFECTIVE_HBD_MD(ctx->hbd_md)
    std::int32_t blkOrgX;
    std::int32_t blkOrgY;
    std::uint8_t obmcIsLumaNeigh10bit;
    std::uint8_t obmcNeighborLumaPredReady;
    std::uint8_t obmcNeighborChromaPredReady;
    const PictureControlSetGetPicCarrier* pcs;
    int superBlockSize; // pcs->scs->super_block_size
    ObmcXd* xd; // blk_ptr->av1xd
    std::uint16_t* obmcConvBuf;
    int miCols; // ppcs->av1_cm->mi_cols
    int miRows;
    int ssX;
    int ssY;
};

// svt_aom_precompute_obmc_data, enc:1822-:1880.
void precomputeObmcData(PrecomputeObmcCtx& ctx, std::uint32_t componentMask);

// ---------- A3G5: the pd0 / light-PD1 drivers ----------

// COMPONENT_TYPE, definitions.h (the values the light-pd1 wrapper maps).
constexpr int kComponentLuma = 0;
constexpr int kComponentChroma = 1;
constexpr int kComponentChromaCb = 2;
constexpr int kComponentChromaCr = 3;

// The ModeDecisionContext read surface the pd0/light drivers consume
// (mode_decision.h blk_geom + blk_org + tmp_conv_buf; blk_ptr->av1xd as the
// ObmcXd carrier).
struct InterPdCtxCarrier {
    std::uint32_t bwidth;   // blk_geom->bwidth
    std::uint32_t bheight;  // blk_geom->bheight
    std::uint32_t bwidthUv; // blk_geom->bwidth_uv
    std::uint32_t bheightUv;
    int bsize;              // blk_geom->bsize
    std::int32_t blkOrgX;   // ctx->blk_org_x
    std::int32_t blkOrgY;
    std::uint16_t* tmpConvBuf; // ctx->tmp_conv_buf
    const ObmcXd* xd;          // blk_ptr->av1xd (the clamp edges; may be null
                               // when the caller guarantees an unscaled sf)
    // P2-9: getSwitchableRate's read surface (rd_cost.c:851, :858-:863).
    // interpolationFilter carries pcs->ppcs->frm_hdr.interpolation_filter
    // (SWITCHABLE == 4); switchableInterpFacBits carries
    // ctx->md_rate_est_ctx->switchable_interp_fac_bits.
    std::int32_t interpolationFilter;                  // frm_hdr->interpolation_filter
    const std::int32_t (*switchableInterpFacBits)[3];  // [SWITCHABLE_FILTER_CONTEXTS][3]
    int bsizeUv;                                       // blk_geom->bsize_uv (P2-9b)
    int shape;                                         // ctx->shape (Part, P2-9b)
};

// The BlockModeInfo read surface the drivers consume (block_structures.h).
struct BlockMiCarrier {
    Mv mv[2];
    std::uint32_t interpFilters;
    std::uint8_t refFrame[2]; // block_mi.ref_frame; NONE_FRAME threads as 0
                              // (INTRA_FRAME) - has_second_ref is rf[1] > 0
    // A3G7 additions (the dispatcher's reads):
    std::uint8_t useIntrabc;  // block_mi.use_intrabc
    int mode;                 // block_mi.mode (PredictionMode)
    int motionMode;           // block_mi.motion_mode (MotionMode)
    std::uint8_t compoundIdx; // block_mi.compound_idx
    InterInterCompoundData interinterComp; // block_mi.interinter_comp
    std::uint8_t isInterintraUsed;         // block_mi.is_interintra_used
    int interintraMode;                    // block_mi.interintra_mode
    std::uint8_t useWedgeInterintra;       // block_mi.use_wedge_interintra
    int interintraWedgeIndex;              // block_mi.interintra_wedge_index
};

// svt_aom_simple_luma_unipred, enc:2682-:2726. The blk_ptr->av1xd wall
// threads as the four mb_to_*_edge parameters.
void simpleLumaUnipred(int superBlockSize, const ScaleFactors& sfIdentity, std::uint32_t interpFilters, Mv mv,
                       std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint8_t bwidth, std::uint8_t bheight,
                       PictureBufferDesc* refPicList0, PictureBufferDesc* predictionPtr, std::uint16_t dstOriginX,
                       std::uint16_t dstOriginY, std::uint8_t bitDepth, std::uint8_t subsamplingShift,
                       std::int32_t mbToLeftEdge, std::int32_t mbToRightEdge, std::int32_t mbToTopEdge,
                       std::int32_t mbToBottomEdge);

// av1_inter_prediction_pd0, enc:2728-:2782. NAMED DEVIATION: the reference's
// EB_UNLIKELY(av1_is_scaled(sf)) guard reads the sf unconditionally in the
// port (the predicate is total).
void av1InterPredictionPd0(int superBlockSize, const InterPdCtxCarrier& ctx, const BlockMiCarrier& blockMi,
                           PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, PictureBufferDesc* pred,
                           const ScaleFactors* sf0, const ScaleFactors* sf1);

// av1_inter_prediction_light_pd1, enc:2787-:2929. hbdMd is the FOLDED
// SVT_EFFECTIVE_HBD_MD; the PO1-parked pack2d threads as the injectable
// callee.
void av1InterPredictionLightPd1(int superBlockSize, const InterPdCtxCarrier& ctx, const BlockMiCarrier& blockMi,
                                PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, PictureBufferDesc* predPic,
                                std::uint32_t componentMask, std::uint8_t hbdMd, const ScaleFactors* sf0,
                                const ScaleFactors* sf1, Pack2dFn pack2d);

// svt_aom_inter_pu_prediction_av1_pd0, enc:3731-:3767. The scs->sf_identity
// default threads as sfIdentity.
void interPuPredictionAv1Pd0(std::uint8_t hbdMd, const InterPdCtxCarrier& ctx,
                             const PictureControlSetGetPicCarrier& pcs, int superBlockSize, const ScaleFactors& sfIdentity,
                             const BlockMiCarrier& blockMi, PictureBufferDesc* pred);

// svt_aom_inter_pu_prediction_av1_light_pd1, enc:3772-:3814.
void interPuPredictionAv1LightPd1(std::uint8_t hbdMd, const InterPdCtxCarrier& ctx,
                                  const PictureControlSetGetPicCarrier& pcs, int superBlockSize,
                                  const ScaleFactors& sfIdentity, const BlockMiCarrier& blockMi,
                                  PictureBufferDesc* pred, int mdStage, int lpd1ChromaComp);

// ---------- A3G6: the inter-intra chain ----------

// INTERINTRA_WEDGE_SIGN / MAX_INTERINTRA_SB_SQUARE, inter_prediction.h:64-:65.
constexpr int kInterintraWedgeSign = 0;
constexpr int kMaxInterintraSbSquare = 32 * 32;
constexpr int kInterintraModes = 4; // INTERINTRA_MODES, definitions.h:1241

// InterIntraMode, definitions.h:1236-:1241.
enum InterIntraMode {
    IiDcPred = 0,
    IiVPred,
    IiHPred,
    IiSmoothPred,
};

// TxSize, definitions.h (the TX_SIZES_ALL order; the port threads TxSize as
// this int enum). TX_INVALID threads as 255.
enum TxSize {
    Tx4x4 = 0,
    Tx8x8,
    Tx16x16,
    Tx32x32,
    Tx64x64,
    Tx4x8,
    Tx8x4,
    Tx8x16,
    Tx16x8,
    Tx16x32,
    Tx32x16,
    Tx32x64,
    Tx64x32,
    Tx4x16,
    Tx16x4,
    Tx8x32,
    Tx32x8,
    Tx16x64,
    Tx64x16,
    TxSizesAll,
};
constexpr int kTxInvalid = 255;

// The PredictionMode values interintra_to_intra_mode maps to
// (definitions.h:1168-:1177).
constexpr int kPredDcPred = 0;
constexpr int kPredVPred = 1;
constexpr int kPredHPred = 2;
constexpr int kPredSmoothPred = 9;

// interintra_to_intra_mode, inter_prediction.h:148.
extern const int kInterintraToIntraMode[kInterintraModes];

// ii_weights1d / ii_size_scales, inter_prediction.c:2228-:2241 (file-local
// statics in the reference; pointer accessors per the DF1 testability
// precedent).
const std::uint8_t* iiWeights1d();
const std::uint8_t* iiSizeScales();

// build_smooth_interintra_mask, inter_prediction.c:2244-:2283 (file-local
// static; exported for the test oracle).
void buildSmoothInterintraMask(std::uint8_t* mask, int stride, int planeBsize, int mode);

// init_ii_masks / get_ii_mask, inter_prediction.c:2293-:2307. The masks are
// runtime-built (the wedge-mask precedent); bsize > BLOCK_32X32 yields
// nullptr.
void initIiMasks();
const std::uint8_t* getIiMask(int bsize, int iiMode);

// svt_aom_combine_interintra, inter_prediction.c:2479-:2509.
void combineInterintra(int mode, int useWedgeInterintra, int wedgeIndex, int wedgeSign, int bsize, int planeBsize,
                       std::uint8_t* comppred, int compStride, const std::uint8_t* interpred, int interStride,
                       const std::uint8_t* intrapred, int intraStride);

// svt_aom_combine_interintra_highbd, inter_prediction.c:2309-:2341. NAMED
// DEVIATION: uint16 planes directly.
void combineInterintraHighbd(int mode, std::uint8_t useWedgeInterintra, std::uint8_t wedgeIndex,
                             std::uint8_t wedgeSign, int bsize, int planeBsize, std::uint8_t* comppred8,
                             int compStride, const std::uint8_t* interpred8, int interStride,
                             const std::uint8_t* intrapred8, int intraStride, int bd);

// The NeighborArrayUnit read surface inter_intra_prediction consumes
// (neighbor_arrays.h): the three ring arrays + left_array_size for the
// top-left offset helper (:74-:76).
struct NaUnitCarrier {
    const std::uint8_t* topArray;
    const std::uint8_t* leftArray;
    const std::uint8_t* topLeftArray;
    std::uint32_t leftArraySize;
};

// svt_av1_predict_intra_block, enc_intra_prediction.h:58-:63, threaded as an
// INJECTABLE callee (the Pack2dFn precedent): the intra driver is the A2
// partition's surface. The seq_header wall is caller-side (named deviation).
using PredictIntraFn = void (*)(void* xd, int bsize, int txSize, int mode, int angleDelta, int usePalette,
                                void* paletteInfo, int filterIntraMode, const std::uint8_t* topNeighArray,
                                const std::uint8_t* leftNeighArray, PictureBufferDesc* reconBuffer, int colOff,
                                int rowOff, int plane, int shape, std::uint32_t dstOffsetX, std::uint32_t dstOffsetY,
                                int bitDepth);

// inter_intra_prediction, enc:2211-:2392. The pcs wall threads as sbSize
// (pcs->scs->sb_size); the ctx walls as hasUv + intrapredBuf (the
// ctx->intrapred_buf[INTERINTRA_MODES] read for the precomputed luma path).
void interIntraPrediction(int sbSize, std::uint8_t hasUv, const std::uint8_t* const* intrapredBuf,
                          bool usePrecomputedIntra, PictureBufferDesc* predPic, int interintraMode,
                          std::uint8_t useWedgeInterintra, int interintraWedgeIndex, const NaUnitCarrier* naY,
                          const NaUnitCarrier* naCb, const NaUnitCarrier* naCr, void* xd, int bsize, int shape,
                          std::uint16_t puOriginX, std::uint16_t puOriginY, std::uint16_t dstOriginX,
                          std::uint16_t dstOriginY, std::uint32_t componentMask, std::uint8_t bitDepth,
                          std::uint8_t is16bit, PredictIntraFn predictIntra);

// ---------- A3G7: the dispatcher ----------

// MotionMode (definitions.h:1230-:1233) and the PredictionMode values
// is_global_mv_block reads (definitions.h:1168-:1192).
constexpr int kSimpleTranslation = 0;
constexpr int kObmcCausal = 1;
constexpr int kWarpedCausal = 2;
constexpr int kPredGlobalMv = 15;
constexpr int kPredGlobalGlobalMv = 23;
constexpr int kTransformationTranslation = 1; // TransformationType, definitions.h:1742

// is_global_mv_block, inter_prediction.h:382-:388 (file-local in the
// reference; exported for testability, the DF1 precedent).
int isGlobalMvBlock(int mode, int bsize, int type);

// The svt_aom_inter_prediction read/write surface: the pcs/ppcs/cm/scs walls
// (the AMVP1 carrier precedent). The OBMC ready flags are in/out.
struct InterPredictionCarrier {
    const PictureControlSetGetPicCarrier* pcs; // for getRefPicBuffer (4xn)
    int superBlockSize;                        // scs->super_block_size
    ScaleFactors sfIdentity;                   // scs->sf_identity (by value)
    bool enableOrderHint;                      // seq_header.enable_order_hint
    int orderHintBits;                         // seq_header.order_hint_info bits
    std::uint8_t isNotScaled;                  // ppcs->is_not_scaled
    PictureBufferDesc* enhancedPic;            // ppcs->enhanced_pic (dims)
    std::uint32_t curOrderHint;                // ppcs->cur_order_hint
    std::uint32_t refOrderHint[6];             // ppcs->ref_order_hint[INTER_REFS_PER_FRAME]
    std::uint8_t refFrameTypeArr[20];          // ppcs->ref_frame_type_arr[MODE_CTX_REF_FRAMES]
    std::uint8_t totRefFrameTypes;
    int miCols; // ppcs->av1_cm->mi_cols
    int miRows;
    int ssX; // ppcs->av1_cm->subsampling_x
    int ssY;
    // the ModeDecisionContext read/write surface:
    std::uint16_t* tmpConvBuf; // ctx->tmp_conv_buf
    std::uint8_t* segMaskBuf;  // ctx->seg_mask_buf
    std::uint8_t hasUv;        // ctx->has_uv
    const std::uint8_t* const* intrapredBuf; // ctx->intrapred_buf[INTERINTRA_MODES]
    std::uint32_t blkGeomBwidth;  // ctx->blk_geom->bwidth (the OBMC precompute)
    std::uint32_t blkGeomBheight; // ctx->blk_geom->bheight
    std::uint8_t* obmcBuff0;   // ctx->obmc_buff_0
    std::uint8_t* obmcBuff1;
    std::uint16_t* obmcConvBuf;
    std::uint8_t obmcIsLumaNeigh10bit;
    std::uint8_t obmcNeighborLumaPredReady;
    std::uint8_t obmcNeighborChromaPredReady;
    // P2-9b: the IFS/dispatcher read surface (enc:2064-2205, :3816-3880).
    double acBias;                 // scs->static_config.ac_bias
    std::uint8_t isISlice;         // pcs->slice_type == I_SLICE
    std::uint8_t temporalLayerIndex;
    const std::int16_t (*yDequantQtx)[8]; // scs->enc_ctx->deq_8bit.y_dequant_qtx
    std::uint8_t baseQIdx;         // ppcs->frm_hdr.quantization_params.base_q_idx
    std::uint8_t bitDepth;         // 8 for the P2-9 cells
    std::uint8_t encoderBitDepth;  // scs->static_config.encoder_bit_depth
    std::uint32_t fullLambdaMd[2]; // ctx->full_lambda_md[EB_8_BIT_MD/EB_10_BIT_MD]
    std::uint8_t mdStage;          // ctx->md_stage
    std::uint8_t mdsDoIfs;         // ctx->mds_do_ifs
    std::uint8_t mdsDoChroma;      // ctx->mds_do_chroma
    std::uint8_t needHbdCompMds3;  // ctx->need_hbd_comp_mds3
    std::uint8_t shape;            // ctx->shape (Part)
    std::int32_t blkOrgX;          // ctx->blk_org_x
    std::int32_t blkOrgY;          // ctx->blk_org_y
    PictureBufferDesc* scratchPredictionPtr; // ctx->scratch_prediction_ptr
    PictureBufferDesc* inputFrame16bit;      // pcs->input_frame16bit (hbd cells)
    const NaUnitCarrier* reconNeighY;        // ctx->recon_neigh_y
    const NaUnitCarrier* reconNeighCb;       // ctx->recon_neigh_cb
    const NaUnitCarrier* reconNeighCr;       // ctx->recon_neigh_cr
    std::int32_t gmWmtype[8];                // ppcs->global_motion[rf].wmtype
    std::uint8_t enableDualFilter;           // scs->seq_header.enable_dual_filter
    std::int32_t interpolationFilter;        // ppcs->frm_hdr.interpolation_filter
    std::uint8_t isNoiseLevel;               // ppcs->is_noise_level
    std::uint8_t pictureQp;                  // ppcs->picture_qp
    std::uint8_t vqIfs;                      // scs->vq_ctrls.sharpness_ctrls.ifs
    PredictIntraFn predictIntra;             // svt_av1_predict_intra_block
    Pack2dFn pack2d;                         // svt_aom_pack2d_src
};

// The ModeDecisionCandidateBuffer surface interpolationFilterSearch /
// interPuPredictionAv1 read and write (ModeDecisionCandidate::block_mi,
// valid_luma_pred, skip_mode_allowed, fast_luma_rate, cand->wm_params_l0/l1,
// cand_bf->pred).
struct InterpCand {
    BlockMiCarrier blockMi;
    std::uint8_t validLumaPred;
    std::uint8_t skipModeAllowed;
    std::uint64_t fastLumaRate;
    PictureBufferDesc* pred;
    l17_inter::WarpedMotionParams wmParams0;
    l17_inter::WarpedMotionParams wmParams1;
};

// The inter_chroma_4xn_pred xd read/write surface (the MacroBlockD mi grid,
// MUTABLE - the function writes the current mbmi at mi[0] - plus the clamp
// edges the enc_make calls consume).
struct Chroma4xnXd {
    ObmcNbMi* mi;
    int miStride;
    int bsize;
    std::int32_t mbToLeftEdge;
    std::int32_t mbToRightEdge;
    std::int32_t mbToTopEdge;
    std::int32_t mbToBottomEdge;
};

// inter_chroma_4xn_pred, enc:3030-:3208 (file-local static in the reference;
// exported per the DF1 precedent). Returns whether the sub8x8 prediction ran.
std::uint8_t interChroma4xnPred(const InterPredictionCarrier& c, Chroma4xnXd& xd, const BlockMiCarrier& blockMi,
                                PictureBufferDesc* predPic, std::uint16_t dstOriginX, std::uint16_t dstOriginY,
                                std::uint16_t puOriginXChroma, std::uint16_t puOriginYChroma, std::uint8_t ssX,
                                std::uint8_t ssY, int bsize, ConvolveParams* convParamsCb,
                                ConvolveParams* convParamsCr, std::uint8_t* segMask, std::uint8_t bitDepth,
                                Pack2dFn pack2d);

// av1_inter_prediction_obmc, enc:2932-:3023. The ModeDecisionContext wall
// threads as the InterPredictionCarrier (the OBMC slice of it).
void av1InterPredictionObmc(InterPredictionCarrier& c, const ObmcXd& xd, int bsize, std::uint8_t usePrecomputedObmc,
                            std::uint16_t puOriginX, std::uint16_t puOriginY, PictureBufferDesc* predPic,
                            std::uint16_t dstOriginX, std::uint16_t dstOriginY, std::uint32_t componentMask,
                            std::uint8_t bitDepth, std::uint8_t is16bitPipeline);

// svt_aom_inter_pu_prediction_av1_obmc, enc:3882-:3912. The
// ctx->mds_do_chroma wall threads as mdsDoChroma.
void interPuPredictionAv1Obmc(InterPredictionCarrier& c, const ObmcXd& xd, int bsize, std::uint8_t usePrecomputedObmc,
                              std::uint16_t puOriginX, std::uint16_t puOriginY, PictureBufferDesc* predPic,
                              std::uint8_t mdsDoChroma, std::uint8_t bitDepth);

// svt_aom_inter_prediction, enc:3211-:3543. NAMED DEVIATION: the
// CONFIG_ENABLE_INTER_INTRA guard is live (= 1, the non-RTC build), so the
// inter-intra hook is kept; the context-generation for the precomputed-ii
// path is the caller's wall (the intrapredBuf read threads as nullptr in
// this slice - the precomputed luma ii path is parked named until wired).
void interPrediction(InterPredictionCarrier& c, const BlockMiCarrier& blockMi,
                     l17_inter::WarpedMotionParams* wmParams0, l17_inter::WarpedMotionParams* wmParams1,
                     const ObmcXd& xd, int bsize, int shape, bool usePrecomputedObmc, bool usePrecomputedIi,
                     const NaUnitCarrier* naY, const NaUnitCarrier* naCb, const NaUnitCarrier* naCr,
                     PictureBufferDesc* refPic0, PictureBufferDesc* refPic1, std::uint16_t refOriginX,
                     std::uint16_t refOriginY, PictureBufferDesc* predPic, std::uint16_t dstOriginX,
                     std::uint16_t dstOriginY, std::uint32_t componentMask, std::uint8_t bitDepth,
                     std::uint8_t is16bitPipeline, PredictIntraFn predictIntra, Pack2dFn pack2d);

// ---------- P2-8: refinement helpers ----------

// model_rd_for_sb_with_curvfit, enc_inter_prediction.c:629-679. NAMED
// DEVIATION: the quantizer (dequants->y_dequant_qtx[base_q_idx][1]) arrives
// caller-side (the landed modelRdWithCurvfit precedent), and the 8-bit cells
// are the golden'd rows; hbdMd != 0 selects the hbd lambda/SSE arm (P4).
// out_rate_sum / out_dist_sum are written unconditionally; the plane_* arrays
// are written only when non-null and only for planes in [planeFrom, planeTo].
struct CurvfitSbCtx {
    int bsize;                    // ctx->blk_geom->bsize (0..21)
    int bw;                       // plane width used for both planes (verbatim)
    int bh;
    const std::uint8_t* srcBuf;   // pcs input plane origin
    std::uint32_t srcStride;
    const std::uint8_t* predBuf;
    std::uint32_t predStride;
    int planeFrom;                // PLANE_Y
    int planeTo;
    std::uint8_t hbdMd;           // ctx->hbd_md (8-bit rows: 0)
    std::uint32_t fullLambdaMd[2];// ctx->full_lambda_md[EB_8_BIT_MD/EB_10_BIT_MD]
    std::uint16_t quantizer;      // dequants->y_dequant_qtx[base_q_idx][1]
};
void modelRdForSbWithCurvfit(const CurvfitSbCtx& c, int* outRateSum, std::int64_t* outDistSum,
                             int* planeRate, std::int64_t* planeSse, std::int64_t* planeDist);

// calc_target_weighted_pred, enc_inter_prediction.c:1755-1819 (A3 unlisted;
// called by svt_aom_obmc_motion_refinement). The MacroBlockD/ctx/pcs walls
// thread through TargetWeightedPredCtx + the landed ObmcXd carrier. The
// reference's pcs/ctx reads are: ctx->blk_geom->bsize,
// ctx->obmc_ctrls.max_blk_size_to_refine, ctx->blk_org_x/y, ctx->mask_buf,
// ctx->wsrc_buf, ppcs->enhanced_pic->y_buffer / y_stride, cm->mi_cols/mi_rows.
// aboves/lefts are the caller's obmc_buff_0/1 neighbor predictions with the
// caller's bwidth stride. miRow/miCol are the current block's mi origin.
struct TargetWeightedPredCtx {
    int bsize;                    // ctx->blk_geom->bsize (0..21)
    int maxBlkSizeToRefine;       // ctx->obmc_ctrls.max_blk_size_to_refine
    int blkOrgX;                  // ctx->blk_org_x
    int blkOrgY;                  // ctx->blk_org_y
    const std::uint8_t* srcBuf;   // ppcs->enhanced_pic->y_buffer
    int srcStride;                // ppcs->enhanced_pic->y_stride
    std::int32_t* maskBuf;        // ctx->mask_buf
    std::int32_t* wsrcBuf;        // ctx->wsrc_buf
    int miCols;                   // cm->mi_cols
    int miRows;                   // cm->mi_rows
};
void calcTargetWeightedPred(const TargetWeightedPredCtx& c, ObmcXd* xd, int miRow, int miCol,
                            const std::uint8_t* above, int aboveStride, const std::uint8_t* left,
                            int leftStride);

// ---------- P2-9: model_rd_for_sb, the psy/full-dist chain, switchable rate ----------

// get_effective_ac_bias, ac_bias.c:197-211.
double getEffectiveAcBias(double acBias, bool isIslice, std::uint8_t temporalLayerIndex);

// svt_aom_satd_c, common_dsp_rtcd.c:48-55 (the ac_bias.c callee).
std::int32_t satd(const std::int32_t* coeff, std::int32_t length);

// svt_aom_hadamard_4x4_c / _8x8_c, C_DEFAULT/picture_operators_c.c:85-115 /
// :150-174 (the ac_bias.c callees).
void hadamard4x4(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int32_t* coeff);
void hadamard8x8(const std::int16_t* srcDiff, std::ptrdiff_t srcStride, std::int32_t* coeff);

// svt_psy_distortion, ac_bias.c:22-99 (the 8-bit AC-bias energy gap).
std::uint64_t psyDistortion(const std::uint8_t* input, std::uint32_t inputStride, const std::uint8_t* recon,
                            std::uint32_t reconStride, std::uint32_t width, std::uint32_t height);

// get_svt_psy_full_dist, ac_bias.c:147-162. NAMED DEVIATION: the hbd branch
// returns 0 under the pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=0 (the l16
// rate_est.cpp RE4 precedent; hbd psy is P4).
std::uint64_t getSvtPsyFullDist(const void* s, std::uint32_t so, std::uint32_t sp, const void* r,
                                std::uint32_t ro, std::uint32_t rp, std::uint32_t w, std::uint32_t h,
                                std::uint8_t isHbd, double acBias);

// svt_spatial_full_distortion_kernel_c, C_DEFAULT/picture_operators_c.c:53-71.
std::uint64_t spatialFullDistortionKernel(const std::uint8_t* input, std::uint32_t inputOffset,
                                          std::uint32_t inputStride, const std::uint8_t* recon,
                                          std::int32_t reconOffset, std::uint32_t reconStride,
                                          std::uint32_t areaWidth, std::uint32_t areaHeight);

// svt_full_distortion_kernel16_bits_c, Codec/pic_operators.c:100-123.
std::uint64_t fullDistortionKernel16Bits(const std::uint8_t* input, std::uint32_t inputOffset,
                                         std::uint32_t inputStride, const std::uint8_t* pred,
                                         std::int32_t predOffset, std::uint32_t predStride,
                                         std::uint32_t areaWidth, std::uint32_t areaHeight);

// model_rd_for_sb, enc_inter_prediction.c:1983-2045. The 8-bit cells:
// inputBuf[p] is pcs->ppcs->enhanced_pic->buffer[p] (or the 16-bit frame's
// planes when bitDepth > 8, cast to uint8_t*); predBuf[p] is
// prediction_ptr->buffer[p] (stride prediction_ptr->stride[p]); the dequant
// table is dequants->y_dequant_qtx (8-bit: enc_ctx->deq_8bit; the table row
// base_q_idx is read with [1], the reference's y_dequant_qtx[base_q_idx][1]).
// NAMED DEVIATION: the dequant table pointer is caller-side (the P2-8a
// CurvfitSbCtx precedent), so the 8-bit arm is pinned without an EncodeContext.
struct ModelRdSbCtx {
    const std::uint8_t* inputBuf[3];
    std::uint32_t inputStride[3];
    const std::uint8_t* predBuf[3];
    std::uint32_t predStride[3];
    std::int32_t blkOrgX;
    std::int32_t blkOrgY;
    std::uint32_t bwidth;
    std::uint32_t bheight;
    std::uint32_t bwidthUv;
    std::uint32_t bheightUv;
    int bsize;   // blk_geom->bsize
    int bsizeUv; // blk_geom->bsize_uv
    std::uint32_t ssX;
    std::uint32_t ssY;
    double acBias;                 // scs->static_config.ac_bias
    std::uint8_t isISlice;         // pcs->slice_type == I_SLICE
    std::uint8_t temporalLayerIndex;
    const std::int16_t (*yDequantQtx)[8]; // dequants->y_dequant_qtx
    std::uint8_t baseQIdx;         // frm_hdr.quantization_params.base_q_idx
    std::uint8_t bitDepth;         // 8 (hbd arms are P4)
};
void modelRdForSb(const ModelRdSbCtx& c, int planeFrom, int planeTo, std::int32_t* outRateSum,
                  std::int64_t* outDistSum);

// svt_aom_is_nontrans_global_motion (entropy_coding.c:1575-1596) and
// av1_is_interp_needed_md (rd_cost.h:71-83), over the l17 BlockMiCarrier.
bool isNontransGlobalMotion(const BlockMiCarrier* blockMi, int bsize, const std::int32_t* gmWmtype);
bool isInterpNeededMd(const BlockMiCarrier* blockMi, int bsize, const std::int32_t* gmWmtype);

// svt_aom_get_switchable_rate (rd_cost.c:849-866): the l17 BlockMiCarrier /
// InterPdCtxCarrier form. ctx.interpolationFilter carries
// frm_hdr->interpolation_filter; ctx.switchableInterpFacBits carries
// md_rate_est_ctx->switchable_interp_fac_bits; ctx.xd carries blk_ptr->av1xd.
std::int32_t getSwitchableRate(const BlockMiCarrier& blockMi, const InterPdCtxCarrier& ctx, bool enableDualFilter);

// interpolation_filter_search, enc_inter_prediction.c:2064-2205 (file-local
// static in the reference; exported for the IFS oracle). Iterates the nine
// (y,x) filter pairs (dual-filter off keeps the matched pairs only), takes
// the rate-only RD arm for fullpel MVs (mv%8==0 for every used ref, plus
// ppcs->is_not_scaled) and the prediction-dependent arm otherwise, applies
// ifs_smooth_bias when vq_ctrls.sharpness_ctrls.ifs && ppcs->is_noise_level,
// and updates cand.blockMi.interp_filters, valid_luma_pred, skip_mode_allowed
// and fast_luma_rate. NAMED DEVIATION: the frame's interpolation filter is
// carried as c.interpolationFilter and the switchable-rate row as
// ctx.switchableInterpFacBits (the l16 carrier precedent).
void interpolationFilterSearch(InterPredictionCarrier& c, InterPdCtxCarrier& ctx, InterpCand& cand,
                               PictureBufferDesc* refPicList0, PictureBufferDesc* refPicList1,
                               std::uint8_t hbdMd, std::uint8_t bitDepth);

// svt_aom_inter_pu_prediction_av1, enc_inter_prediction.c:3816-3880: the
// full inter-prediction dispatcher. getRefPicBuffer for ref_frame[0/1],
// use_intrabc -> getReconPic + null ref1, the IFS gate
// (mds_do_ifs && frm_hdr.interpolation_filter == SWITCHABLE && !use_intrabc
// && isInterpNeededMd), the component-mask/chroma-skip rule for
// md_stage >= MD_STAGE_1 && valid_luma_pred (DIFFWTD keeps luma), then the
// interPrediction call with the blk_org ref origins and pred buffer origins
// (0,0). 8-bit cells (hbd_md = 0); the hbd bit depth threads as in the
// reference.
void interPuPredictionAv1(std::uint8_t hbdMd, InterPredictionCarrier& c, InterPdCtxCarrier& ctx, InterpCand& cand);

// pick_interintra_wedge, mode_decision.c:314-341. The reference's
// pcs/ctx walls thread through the landed WedgePickCtx plus the wedge cost
// row (ctx->md_rate_est_ctx->wedge_idx_fac_bits[bsize]); the sign is the
// reference's fixed 0 (INTERINTRA_WEDGE_SIGN). p0/p1 are the intra and inter
// predictors (stride bw); srcBuf is the input origin (stride srcStride). The
// reference's hbd arm (SVT_EFFECTIVE_HBD_MD(ctx->hbd_md), uint16 planes) is
// selected by ctx.hbdMd; the 8-bit cells are the golden'd rows (P4 hbd).
std::int64_t pickInterintraWedge(WedgePickCtx& ctx, int bsize, const std::uint8_t* const p0,
                                 const std::uint8_t* const p1, const std::uint8_t* srcBuf,
                                 std::uint32_t srcStride, const int* wedgeIdxCost, std::int8_t* wedgeIndexOut);

} // namespace inter
