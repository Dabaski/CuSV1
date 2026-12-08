// l9_analysis - the temporal_filtering.c DRIVER surface (A11E). The
// carrier-able drivers of the TF pipeline that the landed TF1/TF2 planewise
// kernels and the A11D central/final/split/convert/hme-params surface do
// not cover.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/temporal_filtering.c.
// Carrier pattern (the RE8A DeblockContext / AM1 carrier precedent): the
// consumed MeContext / PictureParentControlSet / SequenceControlSet fields
// are carried in the TfCtx / TfPcs structs below; the live pcs/me/queue
// walls are parked named at each driver.
#pragma once

#include <cstdint>

#include "temporal_filter.h"

namespace analysis {
namespace temporal {

// PLANE_Y/U/V = 0/1/2, MAX_PLANES = 3 (definitions.h:683, the Plane enum).
constexpr std::uint32_t kMaxPlanes = 3;

// The SequenceControlSet walls flattened onto the pcs carrier: the AV1
// common mi grid (pcs->av1_cm->mi_rows/mi_cols) the mb-edge setup reads.
// TfControls (definitions.h:158-233), the fields the TF drivers consume.
// Field order below is the reference's order; the numeric types are the
// reference's types.
struct TfCtrls {
    std::uint8_t use2tap;               // definitions.h:207
    std::uint8_t chromaLvl;             // definitions.h:163
    std::uint8_t useZzBasedFilter;      // :166
    std::uint8_t halfPelMode;           // :190
    std::uint8_t quarterPelMode;        // :195
    std::uint8_t eightPelMode;          // :198
    std::uint8_t use8bitSubpel;         // :201
    std::uint8_t subSamplingShift;      // :210
    std::uint64_t predError32x32Th;     // :213
    bool enable8x8Pred;                 // :215
    std::uint32_t meExitTh;             // :220
    std::uint8_t usePred64x64OnlyTh;    // :225
    std::uint8_t subpelEarlyExitTh;     // :228
    std::uint8_t refFrameFactor;        // :230
};

// MeContext tf_* state (me_context.h:355-:479): the fields the TF drivers
// read and write. The p_best_mv* pointer array (me_context.h:371-374, the
// ME wall's output) is carried BY VALUE: the parked ME step
// (svt_aom_motion_estimation_b64) would fill it in the live encoder.
struct TfCtx {
    TfCtrls ctrls;                   // me_ctx->tf_ctrls
    std::uint32_t tfDecayFactorFp16[3];  // me_context.h:355
    std::uint8_t tfChroma;           // :445
    int tfFrameIndex;                // :446
    int tfIndexCenter;               // :447
    std::int16_t tf64x64MvX;         // :448
    std::int16_t tf64x64MvY;         // :449
    std::uint64_t tf64x64BlockError; // :450
    std::int16_t tf16x16MvX[16];     // :451
    std::int16_t tf16x16MvY[16];     // :452
    std::uint64_t tf16x16BlockError[16];  // :453
    std::int16_t tf8x8MvX[64];       // :454
    std::int16_t tf8x8MvY[64];       // :455
    std::uint64_t tf8x8BlockError[64];    // :456
    int tf16x16BlockSplitFlag[4][4]; // :457
    std::int16_t tf32x32MvX[4];      // :458
    std::int16_t tf32x32MvY[4];      // :459
    std::uint64_t tf32x32BlockError[4];   // :460
    int tf32x32BlockSplitFlag[4];    // :461
    int tfBlockRow;                  // :462
    int tfBlockCol;                  // :463
    std::uint32_t idx32x32;          // :464
    std::uint16_t tfMvDistTh;        // :465
    std::uint32_t tfMeExitTh;        // :471
    std::uint8_t tfUsePred64x64OnlyTh;    // :472
    std::uint8_t tfSubpelEarlyExitTh;     // :473
    std::uint32_t tfTotVertBlks;     // :478
    std::uint32_t tfTotHorzBlks;     // :479
    // search_results[0][0].hme_sc_x/y (me_context.h:333-334) and the
    // p_best_mv* arrays (me_context.h:371-374) as value carriers.
    std::int16_t hmeScX, hmeScY;
    std::uint32_t pBestMv64x64;
    std::uint32_t pBestMv32x32[4];
    std::uint32_t pBestMv16x16[16];
    std::uint32_t pBestMv8x8[64];
    // p_best_sad_32x32[4] / p_best_sad_64x64 (me_context.h:377-:378), the
    // ME wall's outputs tf_use_64x64_pred reads.
    std::uint32_t pBestSad32x32[4];
    std::uint32_t pBestSad64x64;
};


// temporal_filtering.h:23-25: the TF block geometry.
constexpr int kTfBw = 64;
constexpr int kTfBh = 64;
constexpr int kBlkPels = 4096;  // pixels in the block

// temporal_filtering.c:46-61 (N_16X16_BLOCKS = 16, temporal_filtering.h:63):
// subblock_xy_16x16[i] = (row, col) of 16x16 block i inside the 64x64 TF
// block, raster order.
extern const std::uint32_t subblockXy16x16[16][2];

// temporal_filtering.c:62-63: the 16x16 pu index of quadrant j inside
// 32x32 block i.
extern const std::uint32_t idx32x32ToIdx16x16[4][4];

// temporal_filtering.c:65-74 (N_8X8_BLOCKS = 64, temporal_filtering.h:62):
// subblock_xy_8x8[i] = (row, col) of 8x8 block i inside the 64x64 TF
// block, raster order.
extern const std::uint32_t subblockXy8x8[64][2];

// temporal_filtering.c:76-81: the 8x8 pu index of quadrant k inside the
// 16x16 subblock j of 32x32 block i.
extern const std::uint32_t idx32x32ToIdx8x8[4][4][4];

// motion_estimation.h:81-85 CARRY (l9 cannot link l5; the SYM1 wb-trio
// precedent): the 16x16 Z-order MV index of 16x16 pu.
extern const std::uint32_t tab16x16[16];

// motion_estimation.h:87-94 CARRY: the 8x8 Z-order MV index of 8x8 pu.
extern const std::uint32_t tab8x8[64];

// TF_SUBPEL_SEARCH_PARAMS (temporal_filtering.h:102-119), verbatim fields.
struct TfSubpelSearchParams {
    std::uint8_t subpelPelMode;       // :103
    std::int16_t xd;                  // :104
    std::int16_t yd;                  // :105
    std::int16_t mvX;                 // :106
    std::int16_t mvY;                 // :107
    std::uint32_t interpFilters;      // :108
    std::uint16_t puOriginX;          // :109
    std::uint16_t puOriginY;          // :110
    std::uint16_t localOriginX;       // :111
    std::uint16_t localOriginY;       // :112
    std::uint32_t bsize;              // :113
    std::uint8_t isHighbd;            // :114
    std::uint8_t encoderBitDepth;     // :115
    std::uint8_t subsamplingShift;    // :116
    std::uint32_t idxX;               // :117
    std::uint32_t idxY;               // :118
};

// The PARKED WALL behind check_position's prediction step:
// svt_aom_simple_luma_unipred (enc_inter_prediction.c:2682,
// enc_inter_prediction.h:35 - the A3 inter-prediction surface, not landed).
// The injection seam carries exactly the reference call's resolved inputs;
// the reference's scs/sf_identity walls stay in the caller's closure.
struct TfUnipredCall {
    const TfSubpelSearchParams* sp;  // interp filters / origins / bsize / bit depth
    std::int16_t mvX;                // mv.x = tf_sp_param->mv_x + xd (:1456)
    std::int16_t mvY;                // mv.y = tf_sp_param->mv_y + yd (:1457)
    std::uint8_t subsamplingClip;    // xd == 0 && yd == 0 ? subsampling_shift : 0 (:1473)
    // BlkStruct->av1xd->mb_to_*_edge (motion_estimation.h:38-41), built by
    // the subpel drivers per block.
    std::int32_t mbToTopEdge;
    std::int32_t mbToBottomEdge;
    std::int32_t mbToLeftEdge;
    std::int32_t mbToRightEdge;
    // the picture descriptors the wall consumes: !is_highbd ? pic_ptr_ref
    // : the driver-built reference_ptr, and the driver-built
    // prediction_ptr (the hbd descriptor carries uint16 buffers through
    // the uint8 fields - the CS1/LR1 CONVERT_TO_SHORTPTR precedent).
    const struct TfPicDesc* picRef;
    const struct TfPicDesc* prediction;
};
using TfUnipredFn = void (*)(const TfUnipredCall& call, void* unipredCtx);

// EbPictureBufferDesc (pic_buffer_desc.h:34-103), the fields the TF
// drivers read or build: the three plane buffers, strides, dims, border.
struct TfPicDesc {
    std::uint8_t* yBuffer;  // :41
    std::uint8_t* uBuffer;  // :42
    std::uint8_t* vBuffer;  // :43
    std::uint16_t yStride;  // :64
    std::uint16_t uStride;  // :65
    std::uint16_t vStride;  // :66
    std::uint16_t width;    // :95
    std::uint16_t height;   // :96
    std::uint16_t border;   // :92
    // the 16-bit compressed planes (save_src_pic_buffers unpacks them)
    std::uint8_t* yBufferBitInc;   // :53
    std::uint8_t* uBufferBitInc;   // :54
    std::uint8_t* vBufferBitInc;   // :55
    std::uint16_t yStrideBitInc;   // :75
    std::uint16_t uStrideBitInc;   // :76
    std::uint16_t vStrideBitInc;   // :77
};

// The PictureParentControlSet carrier (pcs.h): the fields the subpel and
// inter-prediction drivers read.
struct TfPcs {
    std::int32_t miRows;  // pcs->av1_cm->mi_rows
    std::int32_t miCols;  // pcs->av1_cm->mi_cols
    // pcs_ref->altref_buffer_highbd[3] (pcs.h:1018) - the hbd reference
    // planes the subpel drivers' reference_ptr setup offsets.
    std::uint16_t* altrefBufferHighbd[3];
    // filt_unfilt_dist (temporal_filtering.c:3910-3923).
    std::uint16_t alignedWidth;   // pcs.h:1032
    std::uint16_t alignedHeight;  // :1033
    std::uint8_t b64Size;         // scs->b64_size (sequence_control_set.h:131)
    // init_temporal_filtering (temporal_filtering.c:3967/:4013).
    std::int32_t noiseLevelsLog1pFp16[3];  // centre_pcs->noise_levels_log1p_fp16[0..2]
    TfPicDesc* enhancedUnscaledPic;        // pcs_list[i]->enhanced_unscaled_pic
    // the TF controls + fields the init prelude / producers read
    TfCtrls ctrls;                     // pcs.h:1084 (copied to me_ctx->tf_ctrls at :3941)
    std::uint8_t pastAltrefNframes;    // pcs.h:1014
    std::uint8_t futureAltrefNframes;  // :1015
    std::int16_t tfSegmentsTotalCount;  // :1011
    // the produce_temporally_filtered_pic ahd/bright-change gates
    // (pcs.h:1153-:1156, :853, avg_luma).
    std::uint32_t tfAhdErrorToCentral;  // :1153
    std::uint32_t tfAvgAhdError;        // :1155
    std::uint64_t tfAvgLuma;            // :1156
    std::uint64_t avgLuma;              // pcs.h (avg_luma)
    std::uint64_t averageIntensityPerRegion[4][4];  // :853 (MAX_NUMBER_OF_REGIONS = 4)
    // the produce_pic segment math + slice gate
    std::uint8_t tfSegmentsColumnCount;  // pcs.h:1012
    std::uint8_t tfSegmentsRowCount;     // :1013
    int sliceType;                       // I_SLICE = 1 (definitions.h:1876)
    // the tf-strength chain inputs (the scs walls flattened; pcs.h fields)
    std::int32_t isNoiseLevel;           // pcs.h:1143
    std::uint16_t picAvgVariance;        // pcs.h:850
    bool isRef;                          // centre_pcs->is_ref
    bool idrFlag;                        // pcs.h:782
    std::uint8_t temporalLayerIndex;     // pcs.h:796
    std::uint8_t hierarchicalLevels;     // pcs.h:884
    std::uint32_t filtToUnfiltDiff;      // pcs.h:1151
    // the downsample-filtering flags (pcs.h) pad_and_decimate threads
    bool enableHmeFlag;
    bool tfEnableHmeFlag;
    bool enableHmeLevel1Flag;
    bool tfEnableHmeLevel1Flag;
    bool enableHmeLevel0Flag;
    bool tfEnableHmeLevel0Flag;
};

// BlkStruct->av1xd->mb_to_*_edge (motion_estimation.h:38-41), the four
// int32 edge bounds the drivers build per block.
struct TfBlkEdges {
    std::int32_t mbToTopEdge;
    std::int32_t mbToBottomEdge;
    std::int32_t mbToLeftEdge;
    std::int32_t mbToRightEdge;
};

// temporal_filtering.c:1431-1529: 1:1 port of svt_check_position over the
// carrier. The early gates (:1436-1452), the candidate mv (:1455-1457), the
// unipred wall call, the bsize->variance-geometry mapping (:1475-1491, the
// fn_ptr->vf dispatch as direct calls - the MC1 convention; l9 cannot link
// l6's mefnVf so the 8-bit table is the landed analysis:: VAR instances and
// the hbd table the landed svt_psnr.c HIGHBD_VAR instances), the doubled
// strides at subsampling (:1501-1505), and the strict-< best update
// (:1524-1528).
void checkPosition(TfCtx& ctx, TfSubpelSearchParams* sp, TfUnipredFn unipred, void* unipredCtx,
                   const TfBlkEdges& blkEdges, const TfPicDesc* picRef, const TfPicDesc* prediction,
                   const std::uint8_t* const* pred, const std::uint16_t* const* pred16bit,
                   const std::uint32_t* stridePred, const std::uint8_t* const* src,
                   const std::uint16_t* const* src16bit, const std::uint32_t* strideSrc, std::uint64_t* bestDist,
                   std::int16_t* bestMvX, std::int16_t* bestMvY);

// The second parked wall: svt_aom_inter_prediction
// (enc_inter_prediction.c - the A3 MC driver). The seam carries the
// reference call's resolved inputs (the BlockModeInfo fields the TF
// drivers set, the geometry, the descriptors); scs/wm/obmc/ii walls stay
// in the caller's closure (the reference passes NULL for all of them).
struct TfInterpredCall {
    // BlockModeInfo (block structure): the single mv pair, the packed
    // interp filters, NEWMV/SIMPLE_TRANSLATION/last-frame wiring implied.
    std::int16_t mvX, mvY;
    std::uint32_t interpFilters;
    // the block geometry: BLOCK_64X64 = 0, BLOCK_8X8 = 1, BLOCK_16X16 = 2,
    // BLOCK_32X32 = 3 (the port's local tag; the reference passes the AV1
    // BlockSize enum).
    std::uint32_t bsizeGeom;
    std::uint16_t puOriginX, puOriginY;
    std::uint16_t localOriginX, localOriginY;
    bool tfChroma;  // me_ctx->tf_chroma ? PICTURE_BUFFER_DESC_FULL_MASK : LUMA_MASK
    std::uint8_t encoderBitDepth;
    bool isHighbd;
    const TfBlkEdges* blkEdges;
    const TfPicDesc* picRef;       // !is_highbd ? pic_ptr_ref : &reference_ptr
    const TfPicDesc* prediction;   // &prediction_ptr
};
using TfInterpredFn = void (*)(const TfInterpredCall& call, void* interpredCtx);

// C_DEFAULT/picture_operators_c.c:53-71 CARRY (l9 cannot link the landed
// l6/l10 copies - the SYM1 dup precedent): the 64-bit SSE kernel
// filt_unfilt_dist composes.
std::uint64_t spatialFullDistortionKernel(const std::uint8_t* input, std::uint32_t inputOffset,
                                          std::uint32_t inputStride, const std::uint8_t* recon,
                                          std::int32_t reconOffset, std::uint32_t reconStride,
                                          std::uint32_t areaWidth, std::uint32_t areaHeight);

// temporal_filtering.c:3908-3934: 1:1 port of filt_unfilt_dist over the
// carriers: the per-64x64 spatial distortion between the filtered and the
// saved source picture, averaged over the b64 grid (integer division at the
// end).
std::uint32_t filtUnfiltDist(const TfPcs& ppcs, const TfPicDesc& filt, const TfPicDesc& unfilt);

// temporal_filtering.c:3937-4104, the PURE-SETUP pieces of
// svt_av1_init_temporal_filtering (the mutex/semaphore/EB_MALLOC/pack/
// unpack/DEBUG_TF walls are PARKED named; the produce_* dispatch runs in
// S11/S12). The prelude: the tf_ctrls copy (:3941), the
// high_chroma_noise_lvl + tf_chroma derivation (:3943-3949), the
// tf_tot_*_blks reset and index_center (:3951-3953), the tf_mv_dist_th
// CLIP3 (:4006-4007) and the list_input_picture_ptr build (:4011-4014).
struct TfInitPrelude {
    std::uint8_t indexCenter;  // centre_pcs->past_altref_nframes
    bool isHighbd;             // SVT_EFFECTIVE_BIT_DEPTH(encoder_bit_depth) != 8
};
TfInitPrelude initTemporalFilteringPrelude(TfCtx& meCtx, const TfPcs& centrePcs, int encoderBitDepth,
                                           TfPicDesc** listInputPicturePtr, const TfPcs* pcsList,
                                           std::uint32_t pcsListCount);

// rc_aq.c:24-37/:39-61 CARRIES (l9 cannot link l15 - the SYM1 dup
// precedent): the fp8 quantizer conversion and the qdelta the tf-strength
// chain composes. 8-bit row live; the 10/12-bit rows are the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch (the RC2 pin).
std::int32_t tfConvertQindexToQFp8(int qindex, int bitDepth);
std::int32_t tfComputeQdeltaFp(std::int32_t qStartFp8, std::int32_t qTargetFp8, int bitDepth);

// temporal_filtering.c:2665-2815, the tf-strength calculation carrier (the
// decay_control derivation, the q/q_decay_fp8 chain, the enable_tf branch
// and the KF-zeroing) - the frame_update_type wall
// (svt_aom_get_frame_update_type, pcs.c) threaded as the carrier value.
struct TfStrengthIn {
    std::uint8_t vqSharpnessTf;      // scs->vq_ctrls.sharpness_ctrls.tf
    std::uint8_t calculateVariance;  // scs->calculate_variance
    std::uint32_t qp;                // scs->static_config.qp
    std::uint32_t enableTf;          // scs->static_config.enable_tf
    std::uint32_t tfStrength;        // scs->static_config.tf_strength
    std::int32_t isNoiseLevel;       // centre_pcs->is_noise_level
    std::uint16_t picAvgVariance;    // centre_pcs->pic_avg_variance
    int sliceType;                   // I_SLICE = 1
    bool isRef;                      // centre_pcs->is_ref
    bool idrFlag;                    // centre_pcs->idr_flag
    std::uint8_t temporalLayerIndex;
    std::uint8_t hierarchicalLevels;
    std::uint32_t filtToUnfiltDiff;
    std::uint32_t frameUpdateType;  // the pcs wall, carried
};
// Writes ctx.tfDecayFactorFp16[3]; nDecayFp10 is the reference's in/out
// (temporal_filtering.c:2732-2733 consumed by calculate_decay_factor).
void tfStrengthCalculation(TfCtx& ctx, const TfStrengthIn& in, const std::int32_t* noiseLevelsLog1pFp16,
                           std::int32_t* nDecayFp10Out);

// temporal_filtering.c:3992-4003, the save-buffers dispatch decision:
// 0 = none, 1 = save_src_pic_buffers (psnr/ssim needed or superres recode),
// 2 = save_y_src_pic_buffers (I-slice otherwise). superresMode: 4 =
// SUPERRES_AUTO; superresSearchType: 0 = ALL, 1 = DUAL; frameUpdateType:
// 0 = KF_UPDATE, 3 = ARF_UPDATE.
int tfSaveBuffersDecision(bool computePsnr, bool computeSsim, int superresMode, int superresSearchType,
                          std::uint32_t frameUpdateType, int sliceType);

// temporal_filtering.c:4034-4040, the segment-accumulation tail: the
// counter + the two tf_tot_* accumulations; returns whether the last
// segment finished (the mutex-walled epilogue's gate).
bool tfSegAccStep(std::uint16_t& tempFiltSegAcc, std::int16_t tfSegmentsTotalCount, std::uint32_t& centreTotHorzBlks,
                  std::uint32_t& centreTotVertBlks, std::uint32_t meTotHorzBlks, std::uint32_t meTotVertBlks);

// temporal_filtering.c:2594-3166, the produce_temporally_filtered_pic
// carrier. The parked walls: the ME step (:2915-2948 - the
// create_me_context_and_picture_control setup, the me_ds_ref_array
// plumbing, svt_aom_motion_estimation_b64) threaded as the TfMeStepFn
// seam; the EB_MALLOC predictor allocation (the buffers are
// caller-owned); svt_aom_get_frame_update_type (S11a's carrier input).
// The accumulator/counter arrays are caller-owned (BLK_PELS * MAX_PLANES
// each, the reference's stack DECLARE_ALIGNED layout); the predictor
// buffer is caller-owned (BLK_PELS * MAX_PLANES bytes or uint16s).
struct TfProduceIn {
    const TfPcs* pcsList;              // [index] per frame
    std::uint32_t pcsListCount;
    TfPicDesc* const* listInputPicturePtr;  // the S10-built list
    std::uint32_t listCount;
    std::uint8_t indexCenter;
    const std::int32_t* noiseLevelsLog1pFp16;
    std::int32_t segmentIndex;
    bool isHighbd;
    std::uint32_t ssX, ssY;            // scs->subsampling_x/y
    std::uint32_t regionsPerWidth;     // scs->picture_analysis_number_of_regions_per_width
    std::uint32_t regionsPerHeight;
    int encoderBitDepth;               // scs->static_config.encoder_bit_depth
    // the tf-strength chain's scs-wall inputs (both producers)
    std::uint8_t vqSharpnessTf;        // scs->vq_ctrls.sharpness_ctrls.tf
    std::uint8_t calculateVariance;    // scs->calculate_variance
    std::uint32_t qp;                  // scs->static_config.qp
    std::uint32_t enableTf;            // scs->static_config.enable_tf
    std::uint32_t tfStrength;          // scs->static_config.tf_strength
    std::uint32_t frameUpdateType;     // svt_aom_get_frame_update_type, the pcs wall carried
};
struct TfMeStepCall {
    int frameIndex;
    std::uint32_t blkRow, blkCol;
};
using TfMeStepFn = void (*)(TfCtx& ctx, const TfMeStepCall& call, void* meStepCtx);
void produceTemporallyFilteredPic(TfCtx& ctx, const TfProduceIn& in, TfMeStepFn meStep, void* meStepCtx,
                                  TfUnipredFn unipred, void* unipredCtx, TfInterpredFn interpred,
                                  void* interpredCtx, std::uint8_t* predictor, std::uint16_t* predictor16bit,
                                  std::uint32_t* accumulator, std::uint16_t* counter);

// temporal_filtering.c:3170-3545, the LOW-DELAY variant carrier. Same
// parked walls as produceTemporallyFilteredPic (the ME step covers
// :3394-3412; the carrier writes after it - the tf_*_th sets, the hme_sc
// reset and the tf_64x64_mv zeroing (:3413-3420) - are ported). The LD
// walk skips the subpel searches entirely: one 64x64 inter prediction at
// the zeroed mv, the 32x32 mv/flag fanout, the four 32x32 mefn distortions
// and the planewise apply.
void produceTemporallyFilteredPicLd(TfCtx& ctx, const TfProduceIn& in, TfMeStepFn meStep, void* meStepCtx,
                                    TfInterpredFn interpred, void* interpredCtx, std::uint8_t* predictor,
                                    std::uint16_t* predictor16bit, std::uint32_t* accumulator,
                                    std::uint16_t* counter);

// temporal_filtering.c:3735-3774: 1:1 port of pad_and_decimate_filtered_pic
// over the carriers: the non-8-aligned min-blk pad gate, the luma (and
// chroma at chroma_lvl) border regeneration, and the quarter/sixteenth
// downsample via the landed analysis::downsampleFilteringInputPicture.
// The scs pad fields and the EbPaReferenceObject quarter/sixteenth
// descriptors are threaded (the pa_ref_pic_wrapper wall stays with the
// caller).
void padAndDecimateFilteredPic(const TfPcs& centrePcs, TfPicDesc& inputPic, std::uint32_t padRight,
                               std::uint32_t padBottom, TfPicDesc& quarterPic, TfPicDesc& sixteenthPic);

// temporal_filtering.c:3776-3858 / :3860-3906: 1:1 ports of
// save_src_pic_buffers and save_y_src_pic_buffers over the carriers. The
// EB_NEW svt_picture_buffer_desc_ctor walls are PARKED named: the saved
// picture descriptor is CALLER-PROVIDED (buffers + strides preset); the
// port does the init-data-derived ss_x/ss_y derivation, the three
// copy_wxh_8bit row copies (the C_DEFAULT carry) and, at 16-bit, the
// three unpack-compressed-10bit copies off the enhanced_pic bit-inc
// planes. saveYSrcPicBuffers is the luma-only twin (PICTURE_BUFFER_DESC_
// LUMA_MASK).
std::uint32_t copyWxh8bit(const std::uint8_t* src, std::uint32_t srcStride, std::uint8_t* dst,
                          std::uint32_t dstStride, std::uint32_t height, std::uint32_t width);
void saveSrcPicBuffers(const TfPicDesc& srcPic, TfPicDesc& savedPic, const TfPicDesc& enhancedPic, bool is16bit,
                       std::uint32_t colorFormat);
void saveYSrcPicBuffers(const TfPicDesc& srcPic, TfPicDesc& savedPic, const TfPicDesc& enhancedPic, bool is16bit,
                        std::uint32_t colorFormat);

// temporal_filtering.c:2102-2197: 1:1 port of tf_64x64_inter_prediction.
// MULTITAP_SHARP both axes, the 64x64 edges from the sb origin, and one
// wall call with the tf_64x64 mv pair.
void tf64x64InterPrediction(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                            TfInterpredFn interpred, void* interpredCtx, const std::uint8_t* const* pred,
                            const std::uint16_t* const* pred16bit, std::uint32_t sbOriginX,
                            std::uint32_t sbOriginY, std::uint32_t ssX, int encoderBitDepth);

// temporal_filtering.c:2199-2424: 1:1 port of tf_32x32_inter_prediction -
// the split recursion: split -> per 16x16 (further split -> 4x 8x8, else
// one 16x16); unsplit -> one 32x32. The mv pair comes from the tf_*_mv
// slots at each level; pu origins from subblock_xy_8x8 /
// idx_32x32_to_idx_16x16 / the idx quadrant.
void tf32x32InterPrediction(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                            TfInterpredFn interpred, void* interpredCtx, const std::uint8_t* const* pred,
                            const std::uint16_t* const* pred16bit, std::uint32_t sbOriginX,
                            std::uint32_t sbOriginY, std::uint32_t ssX, int encoderBitDepth);

// temporal_filtering.c:1660-2100: 1:1 ports of the four per-geometry subpel
// drivers. Each builds the local BlkStruct/MacroBlockD edge carrier
// (mirow/micol from the pu origin, the MI_SIZE edges), the prediction
// descriptor (border 0, y_stride TF_BW, chroma TF_BW>>ss_x) and - at hbd -
// the reference descriptor (altref_buffer_highbd + the border offsets), then
// seeds the starting MV/INT_MAX distortion from the p_best_mv*/hme carriers
// and runs tfSubpelSearch. 64x64: the use_pred_64x64_only_th == ~0 special
// case seeds from search_results[0][0].hme_sc_*8 (:1732-1737); 32x32: the
// me_ctx->idx_32x32 quadrant (:1826-1830); 16x16: the 4-quadrant
// idx_32x32_to_idx_16x16/subblock_xy_16x16/tab16x16 walk (:1934-1987);
// 8x8: the 16-quadrant idx_32x32_to_idx_8x8/subblock_xy_8x8/tab8x8 walk
// (:2044-2098). The interp filter: use_2tap selects BILINEAR else
// EIGHTTAP_REGULAR at 64/32 (both axes); 16/16 and 8x8 use EIGHTTAP_REGULAR
// unconditionally (:1884, :1994).
void tf64x64SubPelSearch(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth);
void tf32x32SubPelSearch(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth);
void tf16x16SubPelSearch(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth);
void tf8x8SubPelSearch(TfCtx& ctx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                       TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                       const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                       const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                       const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                       std::uint32_t ssX, int encoderBitDepth);

// C_DEFAULT/variance.c:184-190 VAR(W, H) carries at the two geometries the
// landed analysis:: surface covers only in the offs-folded single-buffer
// shape (variance16x16(src, stride, sse)); the checkPosition dispatch needs
// the GENERAL two-buffer form. Same macro body as the PU1 instances.
std::uint32_t variance16x16TwoBuf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                  std::uint32_t* sse);
std::uint32_t variance8x8TwoBuf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                std::uint32_t* sse);

// temporal_filtering.c:1536-1658: 1:1 port of tf_subpel_search. The centre
// position always searched (:1541-1561, subpel_pel_mode = half_pel_mode even
// when 0), then the half (:1568, +-4 step 4), quarter (:1600, +-2 step 2)
// and eight (:1632, +-1) refinements, each gated on its tf_ctrls mode, each
// refreshing mv_x/y from the running best and skipping (0, 0).
void tfSubpelSearch(TfCtx& ctx, TfSubpelSearchParams* sp, TfUnipredFn unipred, void* unipredCtx,
                    const TfBlkEdges& blkEdges, const TfPicDesc* picRef, const TfPicDesc* prediction,
                    const std::uint8_t* const* pred, const std::uint16_t* const* pred16bit,
                    const std::uint32_t* stridePred, const std::uint8_t* const* src,
                    const std::uint16_t* const* src16bit, const std::uint32_t* strideSrc, std::uint64_t* bestDist,
                    std::int16_t* bestMvX, std::int16_t* bestMvY);

// temporal_filtering.c:3589-3619: 1:1 port of
// svt_estimate_noise_highbd_fp16_c (the uint16 twin of the landed
// vmafEstimateNoiseFp16; bd is threaded; the edge/smooth gating constants
// are temporal_filtering.h:19-21). ROUND_POWER_OF_TWO(x, bd - 8)
// (definitions.h:457) on the gradients and the Laplacian.
std::int32_t estimateNoiseHighbdFp16(const std::uint16_t* src, int width, int height, int stride, int bd);

// temporal_filtering.c:152-202: 1:1 port of
// derive_tf_32x32_block_split_flag. The consumed MeContext fields are the
// TfCtx carrier (idx_32x32, tf_32x32_block_error/split_flag,
// tf_16x16_block_error/split_flag, tf_8x8_block_error, tf_ctrls.
// enable_8x8_pred). The INT_MAX seed means no split (the reference's
// :160-166 early return); with 8x8 prediction on, a 16x16 whose error does
// not satisfy err16*8 < sum8*16 splits, its tf_16x16_block_error entry is
// OVERWRITTEN with the 8x8 sum, and the 32x32 split decision is
// err32*14 < sum16*16.
void deriveTf32x32BlockSplitFlag(TfCtx& ctx);

// temporal_filtering.c:1289-1424: 1:1 port of apply_filtering_block_plane_wise
// over the TfCtx carrier. The caller sets ctx.tfBlockRow/tfBlockCol (the
// reference's produce_temporally_filtered_pic :3118-3119/:3498-3499); the
// 32x32-slice resolution idx = tfBlockCol + tfBlockRow*2 is the port's job
// (the reference resolves it inside the me_ctx-taking kernels, e.g. :1112).
// Dispatches to the landed TF1/TF2 planewise kernels with the resolved
// slices; the four branches are use_zz_based_filter x 8-bit vs hbd.
void applyFilteringBlockPlaneWise(TfCtx& ctx, int blockRow, int blockCol,
                                  const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                                  const std::uint8_t* const* pred, const std::uint16_t* const* pred16bit,
                                  std::uint32_t** accum, std::uint16_t** count, const std::uint32_t* stride,
                                  const std::uint32_t* stridePred, int blockWidth, int blockHeight,
                                  std::uint32_t ssX, std::uint32_t ssY, std::uint32_t encoderBitDepth);

// temporal_filtering.c:205-259: 1:1 port of
// create_me_context_and_picture_control. NOT an allocator - pure field-init
// writing the six me_ctx field pairs the parked ME step (:2915/:3394) needs
// (carry-on-demand: no live consumer yet). The MotionEstimationContext
// wrapper wall stays with the caller (the carrier IS the me_ctx window);
// the pa_ref_pic_wrapper reads (:211-212 the frame's alt-ref, :216-220 the
// centre's three source buffers) are resolved by the caller and threaded as
// scalars/opaque pointers (the l9 precedent above: the pa_ref_pic_wrapper
// wall stays with the caller). The #ifdef ARCH_X86_64 _mm_prefetch block
// (:230-244) is a stateless cache hint with no observable effect - omitted,
// named deviation (input_picture_ptr_central's height, its only reader at
// :233-234, is therefore not threaded).
struct TfMeSetupCarrier {
    void* altRefReferencePtr = nullptr;       // me_ctx->alt_ref_reference_ptr (void*, me_context.h:434)
    std::uint8_t meType = 0;                  // me_ctx->me_type (EbMeType, me_context.h:436); ME_MCTF = 1 (:38)
    std::uint8_t hmeSearchMethod = 0;         // me_ctx->hme_search_method (uint8_t, me_context.h:388);
                                              // FULL_SAD_SEARCH = 1 (definitions.h:1806)
    std::uint8_t* b64SrcPtr = nullptr;        // me_ctx->b64_src_ptr (uint8_t*, me_context.h:359)
    std::uint32_t b64SrcStride = 0;           // me_ctx->b64_src_stride (uint32_t, me_context.h:360)
    std::uint8_t* quarterB64Buffer = nullptr; // me_context.h:362
    std::uint32_t quarterB64BufferStride = 0; // me_context.h:363
    std::uint8_t* sixteenthB64Buffer = nullptr;  // me_context.h:364
    std::uint32_t sixteenthB64BufferStride = 0;  // me_context.h:365
};

void createMeContextAndPictureControl(TfMeSetupCarrier& meCtx, void* altRefReferencePtr,
                                      std::uint8_t* paddedYBuffer, std::uint16_t paddedYStride,
                                      std::uint8_t* quarterYBuffer, std::uint16_t quarterYStride,
                                      std::uint8_t* sixteenthYBuffer, std::uint16_t sixteenthYStride,
                                      std::uint16_t inputPicCentralYStride,
                                      std::int32_t blkRow, std::int32_t blkCol,
                                      std::uint32_t ssX, std::uint32_t ssY);

}  // namespace temporal
}  // namespace analysis
