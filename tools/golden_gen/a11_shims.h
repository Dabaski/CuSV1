// a11_shims.h - plumbing-only shims for the A11 analysis golden generator
// (main_a11.c + svt_a11_gen.c). Same discipline as rc_shims.h: typedefs,
// enum/macro resolutions and MINIMAL carrier structs carrying exactly the
// fields the extracted SVT functions reference. NO ARITHMETIC lives here -
// every computation under test is extracted verbatim into svt_a11_gen.c
// (the only textual substitutions are the RTCD pointer resolutions, each
// flagged inline in svt_a11_gen.c, and the shim macros below, each cited).
//
// Provenance: every shim cites its SVT header (pinned snapshot
// fd116158a00986d923db8a1fdddd0dbd5fd0e240).
#ifndef A11_SHIMS_H
#define A11_SHIMS_H

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define inline __inline
#endif
#define INLINE inline

// ---------------------------------------------------------------------------
// Macros (verbatim values, cited headers)
// ---------------------------------------------------------------------------
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))  // definitions.h:915
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))  // definitions.h:916
#define MIN(x, y) ((x) < (y) ? (x) : (y))
#define MAX(x, y) ((x) > (y) ? (x) : (y))
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))  // definitions.h:457
#define ROUND_POWER_OF_TWO_SIGNED(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO(-(value), (n)) : ROUND_POWER_OF_TWO((value), (n)))
#define SQR(x) ((x) * (x))  // utility.h:107
#define ASSERT(x) assert(x)
#define SVT_MEMCPY memcpy
// svt_malloc.h:212-224/299-319 (alignment dropped to plain malloc: the
// extracted consumers read the buffers pointwise only).
#define EB_FREE_ARRAY(pa)  \
    do { free(pa); pa = NULL; } while (0)
#define EB_MALLOC_ARRAY(pa, count) \
    pa = malloc(sizeof(*(pa)) * (count))
#define EB_MALLOC_ALIGNED(pointer, size) pointer = malloc(size)
#define EB_FREE_ALIGNED(pointer)         \
    do { free(pointer); pointer = NULL; } while (0)
#define av1_zero(dest) memset(&(dest), 0, sizeof(dest))  // definitions.h:1634
#define svt_log2f_safe(x) get_msb((x) | 1)               // definitions.h:591-592
#define svt_log2f get_msb
#define SVT_ERROR(...) ((void)0)  // svt_log.h (logging dropped)
#define SVT_INFO(...) ((void)0)
#define FP_ASSERT(x) ((void)0)  // temporal_filtering.h (assert-on-debug)
#define UNUSED(x) ((void)(x))   // utility.h
#define DECLARE_ALIGNED(n, typ, var) typ var  // alignment dropped: scalar paths (named deviation, the port's own)
#define CONVERT_TO_BYTEPTR(x) ((uint8_t*)(((uintptr_t)(x)) >> 1))  // definitions.h (hbd staging; not exercised at 8 bit)
#define TF_BW 64                // temporal_filtering.h:23
#define TF_BH 64                // temporal_filtering.h:24
#define TF_WEIGHT_SCALE 1000    // temporal_filtering.h:33
#define TF_WINDOW_BLOCK_BALANCE_WEIGHT 5  // temporal_filtering.h:37
#define LOW_ERROR_THRESHOLD 200           // temporal_filtering.h:65
#define MED_ERROR_THRESHOLD 2000          // temporal_filtering.h:66
#define RS_SUBPEL_BITS 6                  // super_res.h:20
#define RS_SUBPEL_MASK ((1 << RS_SUBPEL_BITS) - 1)
#define RS_SCALE_SUBPEL_BITS 14
#define RS_SCALE_SUBPEL_MASK ((1 << RS_SCALE_SUBPEL_BITS) - 1)
#define RS_SCALE_EXTRA_BITS (RS_SCALE_SUBPEL_BITS - RS_SUBPEL_BITS)
#define RS_SCALE_EXTRA_OFF (1 << (RS_SCALE_EXTRA_BITS - 1))
#define UPSCALE_NORMATIVE_TAPS 8
#define FILTER_BITS 7   // filter.h:22
#define SUBPEL_TAPS 8   // filter.h:27
#define filteredinterp_filters1000 svt_av1_resize_filter_normative  // resize.h:75
#define VARIANCE_PRECISION 16  // pic_analysis_process.c:36
#define BLOCK_MEAN_PREC_FULL 0  // definitions.h:2043
#define BLOCK_MEAN_PREC_SUB 1   // definitions.h:2044
#define MAX_TXFM_STAGE_NUM 12   // inv_transforms.h:25
#define MAX_TXWH_IDX 5          // inv_transforms.h:26
#define new_sqrt2_bits ((int32_t)12)  // inv_transforms.h:253
#define SCALE_NUMERATOR 8             // definitions.h:1430
#define SCALE_DENOMINATOR_MAX 16      // definitions.h:1435
#define SCALE_THREE_QUATER 17         // definitions.h:1436
#define NUM_SR_SCALES 8               // definitions.h:1433
#define MAX_SB_SIZE 128               // definitions.h (max superblock size)
#define MINQ 0                        // definitions.h:1641
#define MAXQ 255                      // definitions.h:1642
#define QINDEX_RANGE 256              // definitions.h:1643
#define kLowPolyNumParams 3           // noise_util.h:19
// bitstream_unit.h:43-54 (OD_DIVU_DMAX + the two macros; the consts table is
// extracted verbatim from noise_util.c and svt_log2f resolves to get_msb).
#define OD_DIVU_DMAX (1024)
#define OD_DIVU_SMALL(_x, _d)                                                 \
    ((uint32_t)((svt_aom_od_divu_small_consts[(_d) - 1][0] * (uint64_t)(_x) + \
                 svt_aom_od_divu_small_consts[(_d) - 1][1]) >>                \
                32) >>                                                        \
     (svt_log2f(_d)))
#define OD_DIVU(_x, _d) (((_d) < OD_DIVU_DMAX) ? (OD_DIVU_SMALL((_x), (_d))) : ((_x) / (_d)))

typedef int16_t InterpKernel[SUBPEL_TAPS];  // definitions.h:451
typedef uint8_t* EbByte;                    // definitions.h (EbByte)
typedef enum { PLANE_Y = 0, PLANE_U, PLANE_V, MAX_PLANES } Plane;  // definitions.h (Plane)
// API/EbSvtAv1.h (the two members the resize-plane extracts return).
typedef enum EbErrorType { EB_ErrorNone = 0, EB_ErrorInsufficientResources } EbErrorType;
// EbSvtAv1Formats.h:101-107
typedef enum EbBitDepth { EB_EIGHT_BIT = 8, EB_TEN_BIT = 10, EB_TWELVE_BIT = 12 } EbBitDepth;
// pic_buffer_desc.h (only the members the extracted guards read).
typedef enum EbColorFormat { EB_YUV400 = 0, EB_YUV420 = 1, EB_YUV422 = 2, EB_YUV444 = 3 } EbColorFormat;
// blockd.h (definitions.h:1585-1591)
typedef enum FrameType { KEY_FRAME = 0, INTER_FRAME = 1, INTRA_ONLY_FRAME = 2, S_FRAME = 3, FRAME_TYPES } FrameType;
// EbSvtAv1Enc.h:180-189 (KF 0 .. INTNL_ARF 6)
typedef enum SvtAv1FrameUpdateType {
    SVT_AV1_KF_UPDATE,
    SVT_AV1_LF_UPDATE,
    SVT_AV1_GF_UPDATE,
    SVT_AV1_ARF_UPDATE,
    SVT_AV1_OVERLAY_UPDATE,
    SVT_AV1_INTNL_OVERLAY_UPDATE,
    SVT_AV1_INTNL_ARF_UPDATE,
    SVT_AV1_FRAME_UPDATE_TYPES
} SvtAv1FrameUpdateType;
// EbSvtAv1Enc.h pass enum (firstpass path)
typedef enum EncPass { ENC_SINGLE_PASS, ENC_FIRST_PASS, ENC_SECOND_PASS, MAX_ENCODE_PASS = 2 } EncPass;
// EbSvtAv1Enc.h:105-118 (the superres enums the decision reads; constants
// only - the config fields are plain ints in the carrier).
typedef enum {
    SUPERRES_NONE = 0,
    SUPERRES_FIXED = 1,
    SUPERRES_RANDOM = 2,
    SUPERRES_QTHRESH = 3,
    SUPERRES_AUTO = 4,
} SuperresModeValues;
typedef enum {
    SUPERRES_AUTO_ALL = 0,
    SUPERRES_AUTO_DUAL = 1,
    SUPERRES_AUTO_SOLO = 2,
} SuperresAutoSearchTypeValues;
// definitions.h MSVC branch: TxType/TxSize are uint8_t typedefs + anonymous
// enums for the constants (mirrors definitions.h:1019-1051/:956-982).
typedef uint8_t TxType;
typedef enum {
    DCT_DCT,
    ADST_DCT,
    DCT_ADST,
    ADST_ADST,
    FLIPADST_DCT,
    DCT_FLIPADST,
    FLIPADST_FLIPADST,
    ADST_FLIPADST,
    FLIPADST_ADST,
    IDTX,
    V_DCT,
    H_DCT,
    V_ADST,
    H_ADST,
    V_FLIPADST,
    H_FLIPADST,
    TX_TYPES,
    INVALID_TX_TYPE,
} TxTypeValues;
typedef uint8_t TxSize;
typedef enum {
    TX_4X4,
    TX_8X8,
    TX_16X16,
    TX_32X32,
    TX_64X64,
    TX_4X8,
    TX_8X4,
    TX_8X16,
    TX_16X8,
    TX_16X32,
    TX_32X16,
    TX_32X64,
    TX_64X32,
    TX_4X16,
    TX_16X4,
    TX_8X32,
    TX_32X8,
    TX_16X64,
    TX_64X16,
    TX_SIZES_ALL,
    TX_SIZES = TX_4X8,
    TX_SIZES_LARGEST = TX_64X64,
    TX_INVALID = 255
} TxSizeValues;
typedef enum { DCT_1D, ADST_1D, FLIPADST_1D, IDTX_1D, TX_TYPES_1D } TxType1D;  // definitions.h:1021-1027

// BlockSize enum (definitions.h:883-905 verbatim shape).
typedef enum {
    BLOCK_4X4,
    BLOCK_4X8,
    BLOCK_8X4,
    BLOCK_8X8,
    BLOCK_8X16,
    BLOCK_16X8,
    BLOCK_16X16,
    BLOCK_16X32,
    BLOCK_32X16,
    BLOCK_32X32,
    BLOCK_32X64,
    BLOCK_64X32,
    BLOCK_64X64,
    BLOCK_64X128,
    BLOCK_128X64,
    BLOCK_128X128,
    BLOCK_4X16,
    BLOCK_16X4,
    BLOCK_8X32,
    BLOCK_32X8,
    BLOCK_16X64,
    BLOCK_64X16,
    BLOCK_SIZES_ALL,
} BlockSize;

// EbMeTierZeroPu members the b64-variance writes consume
// (me_context.h:45-70, values verbatim).
typedef enum {
    ME_TIER_ZERO_PU_64x64 = 0,
    ME_TIER_ZERO_PU_32x32_0 = 1,
    ME_TIER_ZERO_PU_16x16_0 = 5,
    ME_TIER_ZERO_PU_8x8_0 = 21,
} EbMeTierZeroPu;

// TxfmFunc (inv_transforms.h:259); TranHigh (inv_transforms.h:264).
typedef void (*TxfmFunc)(const int32_t* input, int32_t* output, int8_t cos_bit, const int8_t* stage_range);
typedef int64_t TranHigh;

// ---------------------------------------------------------------------------
// Carrier structs - the consumed-field walls. Plumbing only.
// ---------------------------------------------------------------------------

// EbPictureBufferDesc (pic_buffer_desc.h): the fields the extracted
// analysis functions consume.
typedef struct EbPictureBufferDesc {
    uint32_t width;
    uint32_t height;
    uint32_t y_stride;
    uint32_t u_stride;
    uint32_t v_stride;
    uint8_t* y_buffer;
    uint8_t* u_buffer;
    uint8_t* v_buffer;
    EbColorFormat color_format;
} EbPictureBufferDesc;

// frm_hdr (pcs.h): the fields the superres decision reads.
typedef struct FrameHeader {
    FrameType frame_type;
    int allow_intrabc;
    int allow_screen_content_tools;
} FrameHeader;

// static_config (EbSvtAv1Enc.h): the fields the extracted scs consumers read.
typedef struct SvtdA11StaticCfg {
    int aq_mode;
    int variance_octile;
    int superres_mode;
    int superres_denom;
    int superres_kf_denom;
    int superres_qthres;
    int superres_kf_qthres;
    int superres_auto_search_type;
    EncPass pass;
} SvtdA11StaticCfg;
typedef SvtdA11StaticCfg EbSvtAv1EncConfiguration;  // the reference's own type name (EbSvtAv1Enc.h)

// RATE_CONTROL (rc_process.h): frames_to_key for the superres threshold.
typedef struct RATE_CONTROL {
    int frames_to_key;
} RATE_CONTROL;

// EncodeContext (enc_ctx.h): rc.
typedef struct SvtdA11EncCtx {
    RATE_CONTROL rc;
} SvtdA11EncCtx;

// SequenceControlSet (sequence_control_set.h): the consumed walls.
typedef struct SequenceControlSet {
    SvtdA11StaticCfg static_config;
    SvtdA11EncCtx* enc_ctx;
    int allintra;
    int block_mean_calc_prec;
    int fast_aa_aware_screen_detection_mode;
} SequenceControlSet;

// tf_ctrls (pcs.h): sub_sampling_shift for the 32x32 conversion.
typedef struct SvtdTfCtrls {
    uint8_t sub_sampling_shift;
} SvtdTfCtrls;

// PictureParentControlSet (pcs.h): the consumed walls for the screen-content
// detectors + the b64 variance + the superres decision + frame_is_intra_only.
typedef struct PictureParentControlSet {
    SequenceControlSet* scs;
    EbPictureBufferDesc* enhanced_pic;
    uint8_t sc_class0;
    uint8_t sc_class1;
    uint8_t sc_class2;
    uint8_t sc_class3;
    uint8_t sc_class4;
    uint8_t sc_class5;
    uint16_t** variance;  // pcs->variance[b64_idx] rows (caller-owned)
    FrameHeader frm_hdr;
    uint8_t picture_qp;
    uint8_t superres_denom_array[NUM_SR_SCALES + 1];
    int superres_total_recode_loop;
    int superres_recode_loop;
    SvtdTfCtrls tf_ctrls;
    int hierarchical_levels;
    int temporal_layer_index;
} PictureParentControlSet;

// SearchArea + SearchAreaMinMax (me_context.h:306-314).
typedef struct SearchArea {
    uint16_t width;
    uint16_t height;
} SearchArea;
typedef struct SearchAreaMinMax {
    SearchArea sa_min;
    SearchArea sa_max;
} SearchAreaMinMax;

// MeContext (me_context.h): the fields the extracted temporal-filter kernels
// consume (:355, :406-407, :445-472) + the 64x64-pred fields.
typedef struct MeContext {
    uint32_t tf_decay_factor_fp16[3];
    SearchAreaMinMax hme_l0_sa;
    SearchAreaMinMax hme_l0_sa_default_tf;
    uint8_t tf_chroma;
    uint64_t tf_64x64_block_error;
    int16_t tf_16x16_mv_x[16];
    int16_t tf_16x16_mv_y[16];
    uint64_t tf_16x16_block_error[16];
    int16_t tf_32x32_mv_x[4];
    int16_t tf_32x32_mv_y[4];
    uint64_t tf_32x32_block_error[4];
    int tf_32x32_block_split_flag[4];
    int tf_16x16_block_split_flag[4][4];
    int tf_block_row;
    int tf_block_col;
    uint16_t tf_mv_dist_th;
    uint8_t tf_use_pred_64x64_only_th;
    uint32_t p_best_sad_32x32[4];
    uint32_t p_best_sad_64x64[1];
    int16_t tf_64x64_mv_x;
    int16_t tf_64x64_mv_y;
    int idx_32x32;
} MeContext;

// AomVarianceFnPtr (av1me.h:57-67): only the members the extracted analysis
// + TF functions consume (vf, vf_hbd_10).
typedef struct AomVarianceFnPtr {
    uint32_t (*vf)(const uint8_t* a, int a_stride, const uint8_t* b, int b_stride, uint32_t* sse);
    uint32_t (*vf_hbd_10)(const uint8_t* a, int a_stride, const uint8_t* b, int b_stride, uint32_t* sse);
} AomVarianceFnPtr;

// AomFft1dFunc + AomFftTransposeFunc + AomFftUnpackFunc
// (fft_common.h:28, :41, :54).
typedef void (*AomFft1dFunc)(const float* input, float* output, int32_t stride);
typedef void (*AomFftTransposeFunc)(const float* input, float* output, int32_t n);
typedef void (*AomFftUnpackFunc)(const float* input, float* output, int32_t n);

// superres_params_type (resize.h:34-38).
typedef struct superres_params_type {
    uint16_t encoding_width;
    uint16_t encoding_height;
    uint8_t superres_denom;
} superres_params_type;

// bitstream_unit.h:45 (the OD_DIVU table the final-filter kernel divides by;
// the definition is the verbatim noise_util.c extract).
extern uint32_t svt_aom_od_divu_small_consts[OD_DIVU_DMAX][2];

#endif  // A11_SHIMS_H
