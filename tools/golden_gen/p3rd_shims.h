// tools/golden_gen/p3rd_shims.h
// Plumbing-only shims for the verbatim SVT extracts in svt_p3rd_gen.c (the
// G-P3RD full-RD cost oracle: rd_cost.c full-cost + tx-size-bits surface).
// Every shim cites its SVT header. No arithmetic beyond what the cited SVT
// text itself carries; all structs are the MINIMAL field sets the extracted
// function bodies touch, with VERBATIM reference field names so the extracted
// bodies compile unmodified.
//
// Why a separate golden tool instead of the G2 world (rdo_shims.h)?
// G2's TX domain is reduced for the P2-6 rows: rdo_shims.h sets TX_SIZES = 4,
// MAX_TX_CATS = 3, TXFM_PARTITION_CONTEXTS = 15. The reference enum is
// TX_4X4=0..TX_64X64=4, TX_4X8=5 so TX_SIZES = 5, MAX_TX_CATS = 4,
// TXFM_PARTITION_CONTEXTS = 21 (definitions.h:955-983, :407, :1353). The
// tx-size-bits bodies read (TX_SIZES - 1 - max_tx_size) and index the 4th tx
// category and contexts 15..20; running them in the G2 world would either
// read out of bounds or pin a non-reference formula. Changing G2's constants
// would re-baseline the committed expected_rdo prefix, which P3 additive
// slices must not do. This tool therefore carries its own reference-correct
// domain; the port's rate_est.h/rdo_test split (legacy G2 span vs reference
// tables) is documented in the P3-1 commit.
#ifndef SVTD_P3RD_SHIMS_H
#define SVTD_P3RD_SHIMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <math.h>

#define INLINE inline
#define AOM_FORCE_INLINE inline
#define AOM_INLINE inline
#define NOINLINE
#define UNUSED(x) ((void)(x))
#define ABS(x) (((x) < 0) ? -(x) : (x))                    // aom_dsp/aom_dsp_common.h ABS
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))            // definitions.h:1001
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))            // definitions.h:1002
#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))               // utility.h MAX
#endif
#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))               // utility.h MIN
#endif
#define CLIP3(min_val, max_val, a) (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))
#define IMPLIES(a, b) (!(a) || (b))                       // definitions.h:484
#define SQR(x) ((x) * (x))                                // utility.h:107
#define SVT_EFFECTIVE_HBD_MD(v) (0 ? (v) : 0)             // pinned CONFIG_ENABLE_HIGH_BIT_DEPTH 0 (EbConfigMacros.h:55-57)
#define RDDIV_BITS 7                                      // rd_cost.h:34
#define AV1_PROB_COST_SHIFT 9                             // md_rate_estimation.h:29
#define DIVIDE_AND_ROUND(x, y) (((x) + ((y) >> 1)) / (y)) // utility.h:96
#define MAX_QP_VALUE 63                                   // definitions.h:1646
#define MAX_MODE_COST (13754408443200LL * 8)              // coding_unit.h:37
#define CONFIG_ENABLE_INTER_COMPOUND 1                    // EbConfigMacros.h:186-187 (non-RTC default)
#define CONFIG_ENABLE_INTRA_BC 1                          // EbConfigMacros.h:213-214 (non-RTC default)
#define I_SLICE 1                                         // definitions.h:1876 (SliceType)
#define B_SLICE 0                                         // definitions.h:1875 (SliceType)
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))  // definitions.h:457
#define ROUND_UV(x) (((x) >> 3) << 3)                     // definitions.h:327
#define RIGHT_SIGNED_SHIFT(value, n) ((n) < 0 ? ((value) << (-(n))) : ((value) >> (n)))  // definitions.h:547
#define MAX_TX_SCALE 1                                    // inv_transforms.h:28
#define SEG_LVL_ALT_Q 0                                   // segmentation_params.h:18
#define MAX_SEGMENTS 8                                    // segmentation_params.h
#define SEG_LVL_MAX 2                                     // segmentation_params.h
#define EB_8_BIT_MD 0                                     // definitions.h:1857
#define EB_10_BIT_MD 1                                    // definitions.h:1858
#define NOT_USED_VALUE 0                                  // utility.h:95
#define EB_ALIGN(n)                                       // definitions.h:499 (MSVC arm is alignas; alignment is not observed)
#define PD_PASS_0 0                                       // definitions.h:1845-1848
#define PD_PASS_1 1
// P3-5: pinned non-RTC folds for the reference inlines extracted with
// svt_aom_product_full_mode_decision (palette/intrabc/compound on; the oracle
// rows keep use_intrabc=0 and palette_level=0, so the palette/intrabc arms are
// gated, not exercised).
#define CONFIG_ENABLE_INTER_COMPOUND 1
#define CONFIG_ENABLE_PALETTE 1
#define CONFIG_ENABLE_INTRA_BC 1
#define AOM_INLINE inline
#define SWITCHABLE 4                                      // definitions.h:818-827 (SWITCHABLE_FILTERS+1)
#define MAX_PALETTE_SQUARE (64 * 64)                      // definitions.h:378
#define MAX_REF_MV_STACK_SIZE 8                           // definitions.h:1343
#define REF_CAT_LEVEL 640                                 // definitions.h:1344
#define TOTAL_COMP_REFS 21                                // definitions.h:1406-1417
#define MODE_CTX_REF_FRAMES (TOTAL_REFS_PER_FRAME + TOTAL_COMP_REFS)  // definitions.h:1419 = 29
#define MAX_PARAMDIM 6                                    // definitions.h:1748
#define WARPED_CAUSAL 2                                   // definitions.h:1229-1234 MotionMode
#define INPUT_SIZE_1080p_RANGE 4                          // definitions.h:1813 (EbInputResolution)
#define RDCOST(RM, R, D)                                                         \
    (ROUND_POWER_OF_TWO(((int64_t)(R)) * ((int64_t)(RM)), AV1_PROB_COST_SHIFT) + \
     ((int64_t)(D) * ((int64_t)1 << RDDIV_BITS)))  // rd_cost.h:36-38
#define MI_SIZE_LOG2 2                                    // definitions.h:353
#define MI_SIZE (1 << MI_SIZE_LOG2)                       // definitions.h:354
#define MAX_VARTX_DEPTH 2                                 // definitions.h:375
#define MAX_TX_DEPTH 2                                    // definitions.h:408
#define MAX_TXB_COUNT 16                                  // definitions.h:324
#define MAX_TXB_COUNT_UV 4                                // definitions.h:325
#define SKIP_CONTEXTS 3                                   // definitions.h:1313
#define TX_SIZE_CONTEXTS 3                                // cabac_context_model.h:229
#define MAX_TX_CATS 4                                     // definitions.h:407 = TX_SIZES 5 - TX_SIZE_CTX_MIN 1

// P3-9b: NSQ skip family constants (definitions.h:248-251).
#define CONSERVATIVE_OFFSET_0 5
#define AGGRESSIVE_OFFSET_1 (-10)
#define TXFM_PARTITION_CONTEXTS ((TX_SIZES - TX_8X8) * 6 - 3)  // definitions.h:1353 = 21

// Non-RTC build defaults (EbConfigMacros.h:89/:214/:191).
#define CONFIG_ENABLE_LOSSLESS 0
#define CONFIG_ENABLE_INTRA_BC 1

// ---------------------------------------------------------------------
// P3-7b: the mode-decision-config composition (enc_mode_config.c:8981-9557)
// constants, enums and helpers. Every value is verbatim from its cited
// reference header.
// ---------------------------------------------------------------------
#define SVT_EFFECTIVE_BIT_DEPTH(bit_depth) (bit_depth)  // EbConfigMacros.h:293
// P3-9a: the allintra / rtc tune selectors (EbConfigMacros.h:313-314; the
// pinned build is not RTC_BUILD so RTC_BUILD folds to 0).
#define SVT_RTC_TUNE(scs) ((scs)->static_config.rtc)
#define SVT_ALLINTRA(scs) ((scs)->allintra)
// Non-RTC build default (EbConfigMacros.h:249-250): the MD-side CDF/stats
// adaptation is live (the pinned build is neither RTC_BUILD nor MINIMAL_BUILD;
// the RTC-minimal 0 default is EbConfigMacros.h:112-113).
#define CONFIG_ENABLE_MD_CDF_UPDATE 1
#define HIGH_PRECISION_MV_QTHRESH_0 128        // definitions.h:76
#define HIGH_PRECISION_MV_QTHRESH_1 196        // definitions.h:77
#define HIGH_PRECISION_REF_PERC_TH 50          // definitions.h:78
#define LAMBDA_WEIGHT_NEUTRAL 128              // definitions.h:1647
#define MAX_INTRA_LEVEL 10                     // enc_mode_config.c:22
#define MAX_WARP_LVL 4                         // enc_mode_config.c:4465
#define MAX_PD0_LVL 8                          // enc_mode_config.c:20
#define MAX_TEMPORAL_LAYERS 6                  // EbSvtAv1.h:59
#define COEFF_LVL_INTRA_TH_0 25                // definitions.h:254
#define COEFF_LVL_INTRA_TH_1 50                // definitions.h:255
#define COEFF_LVL_INTRA_TH_2 150               // definitions.h:256
#define COEFF_LVL_INTER_TH_0 (5833 / 96)       // definitions.h:258
#define COEFF_LVL_INTER_TH_1 (5833 / 48)       // definitions.h:259
#define COEFF_LVL_INTER_TH_2 (16666 / 48)      // definitions.h:260
#define EIGHTTAP_REGULAR 0                     // definitions.h:818-827 InterpFilter
#define ENC_MR (-1)                            // EbSvtAv1Enc.h:44-61
#define ENC_M0 0
#define ENC_M1 1
#define ENC_M2 2
#define ENC_M3 3
#define ENC_M4 4
#define ENC_M5 5
#define ENC_M6 6
#define ENC_M7 7
#define ENC_M8 8
#define ENC_M9 9
#define ENC_M10 10
#define ENC_M11 11
#define ENC_M12 12
#define ENC_M13 13
#define TUNE_VQ 0                              // definitions.h:1863-1869 Tune
#define TUNE_PSNR 1
#define TUNE_SSIM 2
#define TUNE_IQ 3
#define TUNE_MS_SSIM 4
#define TUNE_VMAF 5
#define RESIZE_NONE 0                          // EbSvtAv1Enc.h:124-131 RESIZE_MODE
#define REF_LIST_0 0                           // definitions.h:1882-1886 RefList
#define REF_LIST_1 1
#define INPUT_SIZE_240p_RANGE 0                // definitions.h:1808-1817 ResolutionRange
#define INPUT_SIZE_360p_RANGE 1
#define INPUT_SIZE_480p_RANGE 2
#define INPUT_SIZE_720p_RANGE 3
// INPUT_SIZE_1080p_RANGE (4) is defined above (P3-5 block).
#define INPUT_SIZE_4K_RANGE 5
#define INPUT_SIZE_8K_RANGE 6
#define INPUT_SIZE_COUNT 7
#define KEY_FRAME 0                            // definitions.h:1585-1591 FrameType
#define INTER_FRAME 1
#define INTRA_ONLY_FRAME 2
#define S_FRAME 3
#define VLOW_LVL 0                             // definitions.h:262-269 InputCoeffLvl
#define LOW_LVL 1
#define NORMAL_LVL 2
#define HIGH_LVL 3
#define LPF_PICK_FROM_FULL_IMAGE 0             // deblocking_filter.h:24-33 LpfPickMethod
#define LPF_PICK_FROM_SUBIMAGE 1
#define LPF_PICK_FROM_Q 2
#define LPF_PICK_MINIMAL_LPF 3
// The extracted config code names these as types (the values are the macros
// above; the port's mode_config carries them as typed enums).
typedef int EncMode;
typedef int InputCoeffLvl;
typedef int ResolutionRange;
typedef int SliceType;

// svt_memcpy is an RTCD function pointer (common_dsp_rtcd.h:1084); the
// extracted body only needs copy semantics.
static INLINE void svt_memcpy(void* dst, const void* src, size_t n) { memcpy(dst, src, n); }

typedef enum {
    EB_ErrorNone = 0,
    EB_ErrorBadParameter,
} EbErrorType;  // definitions.h (EB_ErrorNone = 0)

// SsimLevel (definitions.h:2174-2180).
typedef enum {
    SSIM_LVL_0 = 0,
    SSIM_LVL_1 = 1,
    SSIM_LVL_2 = 2,
    SSIM_LVL_3 = 3,
} SsimLevel;

// ---------------------------------------------------------------------
// Enums, verbatim orders and reference values.
// ---------------------------------------------------------------------
// BlockSize (definitions.h:883-905).
typedef enum {
    BLOCK_4X4, BLOCK_4X8, BLOCK_8X4, BLOCK_8X8, BLOCK_8X16, BLOCK_16X8,
    BLOCK_16X16, BLOCK_16X32, BLOCK_32X16, BLOCK_32X32, BLOCK_32X64,
    BLOCK_64X32, BLOCK_64X64, BLOCK_64X128, BLOCK_128X64, BLOCK_128X128,
    BLOCK_4X16, BLOCK_16X4, BLOCK_8X32, BLOCK_32X8, BLOCK_16X64, BLOCK_64X16,
    BLOCK_SIZES_ALL,
    BLOCK_SIZES = BLOCK_4X16,
    BLOCK_INVALID = 255,
    BLOCK_LARGEST = (BLOCK_SIZES - 1),
} BlockSize;

// TxSize (definitions.h:955-983): TX_SIZES = TX_4X8 = 5, TX_SIZES_ALL = 19.
typedef enum {
    TX_4X4, TX_8X8, TX_16X16, TX_32X32, TX_64X64,
    TX_4X8, TX_8X4, TX_8X16, TX_16X8, TX_16X32, TX_32X16, TX_32X64, TX_64X32,
    TX_4X16, TX_16X4, TX_8X32, TX_32X8, TX_16X64, TX_64X16,
    TX_SIZES_ALL,
    TX_SIZES = TX_4X8,
    TX_SIZES_LARGEST = TX_64X64,
    TX_INVALID = 255,
} TxSize;

// TxMode (definitions.h:1008-1013).
typedef enum { TX_MODE_LARGEST, TX_MODE_SELECT, TX_MODES } TxMode;

// TxType (definitions.h:1030-1047): only DCT_DCT is read in the P3-1 rows
// (the skip-adoption clears to DCT_DCT; the row fixture seeds a few non-zero
// values to observe the clear).
typedef enum {
    DCT_DCT = 0, ADST_DCT = 1, DCT_ADST = 2, ADST_ADST = 3,
    FLIPADST_DCT = 4, DCT_FLIPADST = 5, FLIPADST_FLIPADST = 6,
    ADST_FLIPADST = 7, FLIPADST_ADST = 8, IDTX = 9,
    V_DCT = 10, H_DCT = 11, V_ADST = 12, H_ADST = 13, V_FLIPADST = 14, H_FLIPADST = 15,
    TX_TYPES = 16, INVALID_TX_TYPE = 17,
} TxType;
#define MAX_TX_TYPE_GROUP 6
typedef uint8_t* EbByte;  // definitions.h:1845

// PredictionMode (definitions.h:1167-1206).
typedef enum {
    DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED,
    D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED,
    NEARESTMV, NEARMV, GLOBALMV, NEWMV,
    NEAREST_NEARESTMV, NEAR_NEARMV, NEAREST_NEWMV, NEW_NEARESTMV, NEAR_NEWMV,
    NEW_NEARMV, GLOBAL_GLOBALMV, NEW_NEWMV,
    MB_MODE_COUNT,
    INTRA_INVALID = MB_MODE_COUNT,
    INTRA_MODE_START = DC_PRED,
    INTRA_MODE_END = NEARESTMV,
    SINGLE_INTER_MODE_START = NEARESTMV,
    SINGLE_INTER_MODE_END = NEAREST_NEARESTMV,
    COMP_INTER_MODE_START = NEAREST_NEARESTMV,
    COMP_INTER_MODE_END = MB_MODE_COUNT,
} PredictionMode;

// MvReferenceFrame (definitions.h:1357-1385).
enum {
    NONE_FRAME = -1, INTRA_FRAME, LAST_FRAME, LAST2_FRAME, LAST3_FRAME,
    GOLDEN_FRAME, BWDREF_FRAME, ALTREF2_FRAME, ALTREF_FRAME,
    REF_FRAMES,
    TOTAL_REFS_PER_FRAME = 8,
};
typedef int MvReferenceFrame;

// DistType / DistCalcType (definitions.h): the [DIST_TOTAL][DIST_CALC_TOTAL]
// distortion arrays svt_aom_full_cost consumes.
typedef enum DistType { DIST_SSD = 0, DIST_SSIM = 1, DIST_TOTAL = 2 } DistType;
typedef enum DistCalcType { DIST_CALC_RESIDUAL = 0, DIST_CALC_PREDICTION = 1, DIST_CALC_TOTAL = 2 } DistCalcType;

// PartitionType (definitions.h:911-925): only PARTITION_NONE is read by the
// full_cost_pd0 approximation.
typedef enum {
    PARTITION_NONE, PARTITION_HORZ, PARTITION_VERT, PARTITION_SPLIT,
    PARTITION_HORZ_A, PARTITION_HORZ_B, PARTITION_VERT_A, PARTITION_VERT_B,
    PARTITION_HORZ_4, PARTITION_VERT_4, EXT_PARTITION_TYPES,
    PARTITION_TYPES = PARTITION_SPLIT + 1,
    PARTITION_INVALID = 255,
} PartitionType;
#define PARTITION_CONTEXTS 20
#define SQR_BLOCK_SIZES 6  // definitions.h (BLOCK_4X4..BLOCK_128X128)
// P3-9a: partition search constants (definitions.h:334, :942; entropy.h:440;
// product_coding_loop.c:10826/:10952; pcs.h:40-45).
#define PARTITION_PLOFFSET 4
#define SUB_PARTITIONS_SPLIT 4
#define INVALID_NEIGHBOR_DATA 0xFFu
#define NSQ_NEIGHBOR_ARRAY_INDEX 0
#define MD_NEIGHBOR_ARRAY_INDEX 1
typedef char PartitionContextType;

// Spatial full-distortion RTCD signature (common_dsp_rtcd.h:160-168) and the
// C bodies mapped to it (C_DEFAULT/picture_operators_c.c:53-71 and its 16-bit
// twin). SVT_EFFECTIVE_HBD_MD is pinned 0 (8-bit MD), so only the _c body is
// reachable; the 16-bit twin is a declared stub (unreachable).
typedef uint64_t (*EbSpatialFullDistType)(uint8_t* input, uint32_t input_offset, uint32_t input_stride,
                                          uint8_t* recon, int32_t recon_offset, uint32_t recon_stride,
                                          uint32_t area_width, uint32_t area_height);
#define svt_spatial_full_distortion_kernel svt_spatial_full_distortion_kernel_c
#define svt_full_distortion_kernel16_bits svt_full_distortion_kernel16_bits_c
static INLINE uint64_t svt_full_distortion_kernel16_bits_c(uint8_t* input, uint32_t input_offset,
                                                           uint32_t input_stride, uint8_t* recon,
                                                           int32_t recon_offset, uint32_t recon_stride,
                                                           uint32_t area_width, uint32_t area_height) {
    (void)input; (void)input_offset; (void)input_stride; (void)recon; (void)recon_offset;
    (void)recon_stride; (void)area_width; (void)area_height;
    return 0;
}

// ---------------------------------------------------------------------
// P3-2b: coefficient-cost chain constants, enums and entropy plumbing.
// ---------------------------------------------------------------------
// definitions.h:405-429 (TX pad / levels geometry).
#define MAX_TX_SIZE_LOG2 6
#define MAX_TX_SIZE (1 << MAX_TX_SIZE_LOG2)
#define MIN_TX_SIZE_LOG2 2
#define MIN_TX_SIZE (1 << MIN_TX_SIZE_LOG2)
#define MAX_TX_SQUARE (MAX_TX_SIZE * MAX_TX_SIZE)
#define TX_PAD_HOR 4
#define TX_PAD_HOR_LOG2 2
#define TX_PAD_TOP 0
#define TX_PAD_BOTTOM 4
#define TX_PAD_VER (TX_PAD_TOP + TX_PAD_BOTTOM)
#define TX_PAD_END 16
#define TX_PAD_2D ((MAX_TX_SIZE + TX_PAD_HOR) * (MAX_TX_SIZE + TX_PAD_VER) + TX_PAD_END)
#define LEVELS_TAIL_OFFSET ((MAX_TX_SIZE + TX_PAD_HOR) * MAX_TX_SIZE)

// definitions.h:1102-1104 (ext-tx set domain).
#define EXT_TX_SIZES 4
#define EXT_TX_SETS_INTER 4
#define EXT_TX_SETS_INTRA 3

// definitions.h:1167-1295 (prediction mode counts).
#define INTRA_MODES 13
#define FILTER_INTRA_MODES 5
#define UV_INTRA_MODES 14

// definitions.h:674-685 (COMPONENT_TYPE + PlaneType, verbatim order).
typedef enum {
    COMPONENT_LUMA      = 0,
    COMPONENT_CHROMA    = 1,
    COMPONENT_CHROMA_CB = 2,
    COMPONENT_CHROMA_CR = 3,
    COMPONENT_ALL       = 4,
    COMPONENT_NONE      = 15
} COMPONENT_TYPE;
typedef enum { PLANE_TYPE_Y, PLANE_TYPE_UV, PLANE_TYPES } PlaneType;

// definitions.h:1071-1085 (TxSetType, verbatim order).
typedef enum {
    EXT_TX_SET_DCTONLY,
    EXT_TX_SET_DCT_IDTX,
    EXT_TX_SET_DTT4_IDTX,
    EXT_TX_SET_DTT4_IDTX_1DDCT,
    EXT_TX_SET_DTT9_IDTX_1DDCT,
    EXT_TX_SET_ALL16,
    EXT_TX_SET_TYPES
} TxSetType;

// definitions.h:986 (TranLow) + coefficients.h:22-24 (ScanOrder).
typedef int32_t TranLow;
// definitions.h:989-994 (TX_CLASS, verbatim order).
typedef enum TxClass { TX_CLASS_2D = 0, TX_CLASS_HORIZ = 1, TX_CLASS_VERT = 2 } TxClass;
typedef struct {
    const int16_t* scan;
    const int16_t* iscan;
} ScanOrder;

// cabac_context_model.h:109-129 (token context counts, verbatim values).
#define TOKEN_CDF_Q_CTXS 4
#define TXB_SKIP_CONTEXTS 13
#define EOB_COEF_CONTEXTS 9
#define SIG_COEF_CONTEXTS_2D 26
#define SIG_COEF_CONTEXTS_1D 16
#define SIG_COEF_CONTEXTS_EOB 4
#define SIG_COEF_CONTEXTS (SIG_COEF_CONTEXTS_2D + SIG_COEF_CONTEXTS_1D)
#define DC_SIGN_CONTEXTS 3
#define LEVEL_CONTEXTS 21
#define NUM_BASE_LEVELS 2
#define BR_CDF_SIZE 4
#define COEFF_BASE_RANGE (4 * (BR_CDF_SIZE - 1))

// coefficients.h:24-26 (nz-map context offsets).
#define NZ_MAP_CTX_0 SIG_COEF_CONTEXTS_2D
#define NZ_MAP_CTX_5 (NZ_MAP_CTX_0 + 5)
#define NZ_MAP_CTX_10 (NZ_MAP_CTX_0 + 10)

// cabac_context_model.h:38-65 (CDF representation + initializers).
#define CDF_PROB_BITS 15
#define CDF_PROB_TOP (1 << CDF_PROB_BITS)
#define AOM_ICDF(x) (CDF_PROB_TOP - (x))
#define AOM_EXPAND_LIST(x) x
#define AOM_CDF2(a0)  AOM_ICDF(a0), 0
#define AOM_CDF3(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF2(__VA_ARGS__))
#define AOM_CDF4(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF3(__VA_ARGS__))
#define AOM_CDF5(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF4(__VA_ARGS__))
#define AOM_CDF6(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF5(__VA_ARGS__))
#define AOM_CDF7(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF6(__VA_ARGS__))
#define AOM_CDF8(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF7(__VA_ARGS__))
#define AOM_CDF9(a0,  ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF8(__VA_ARGS__))
#define AOM_CDF10(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF9(__VA_ARGS__))
#define AOM_CDF11(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF10(__VA_ARGS__))
#define AOM_CDF12(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF11(__VA_ARGS__))
#define AOM_CDF13(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF12(__VA_ARGS__))
#define AOM_CDF14(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF13(__VA_ARGS__))
#define AOM_CDF15(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF14(__VA_ARGS__))
#define AOM_CDF16(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF15(__VA_ARGS__))
// bitstream_unit.h:87-88 (EC_MIN_PROB) + md_rate_estimation.h:31.
#define EC_MIN_PROB 4
#define av1_cost_literal(n) ((n) * (1 << AV1_PROB_COST_SHIFT))
// definitions.h:512-516 (EB_ASSUME; MSVC has no builtin assume).
#define EB_ASSUME(x) ((void)0)
// definitions.h:1634.
#define av1_zero(dest) memset(&(dest), 0, sizeof(dest))
// common.c SVT_MEMCPY: memcpy semantics.
#define SVT_MEMCPY(dst, src, n) memcpy((dst), (src), (n))

// coefficients.h / coefficients.c extern tables (defined in svt_p3rd_gen.c,
// in emission order before their consumers where the reference requires it).
extern const TxSize  txsize_sqr_map[TX_SIZES_ALL];
extern const int32_t av1_num_ext_tx_set[EXT_TX_SET_TYPES];
extern const int32_t ext_tx_set_index[2][EXT_TX_SET_TYPES];
extern const PredictionMode fimode_to_intradir[FILTER_INTRA_MODES];
extern ScanOrder     eb_av1_scan_orders[TX_SIZES_ALL][3];
extern const int     tx_type_to_scan_index[TX_TYPES];
extern const int8_t* eb_av1_nz_map_ctx_offset[19];
// common_utils.c:134-148: the KF luma-mode context table (P3-3).
extern const uint8_t intra_mode_context[INTRA_MODES];
// RTCD single-coder dispatch macros (aom_dsp_rtcd.c SET_ONLY_C): the C bodies
// emitted in svt_p3rd_gen.c are the only implementations in this oracle.
#define svt_av1_txb_init_levels svt_av1_txb_init_levels_c
#define svt_av1_get_nz_map_contexts svt_av1_get_nz_map_contexts_c

// ---------------------------------------------------------------------
// Struct windows, VERBATIM field names.
// ---------------------------------------------------------------------
typedef uint8_t TXFM_CONTEXT;  // definitions.h:1355

typedef struct Mv {
    union {
        struct { int16_t y; int16_t x; };
        int32_t as_int;
    };
} Mv;

// CandidateMv (mv.h / mode_decision.h: candidate_mv): av1_drl_ctx reads weight.
typedef struct CandidateMv {
    Mv           this_mv;
    Mv           comp_mv;
    int32_t      weight;
} CandidateMv;

// TransformationType / WarpedMotionParams (definitions.h:1755-1762). wmtype is
// an enum ordinal; the oracle rows carry INT32 values.
typedef int32_t TransformationType;
typedef struct WarpedMotionParams {
    TransformationType wmtype;
    int32_t            wmmat[MAX_PARAMDIM];
    int16_t            alpha, beta, gamma, delta;
    int8_t             invalid;
} WarpedMotionParams;

// PaletteModeInfo / PaletteInfo (block_structures.h): the palette branch of
// product_full_mode_decision copies pmi + color_idx_map; the oracle rows set
// palette_info = NULL (palette landscape is P4).
typedef struct PaletteModeInfo {
    int32_t  palette_size[2];
    uint16_t palette_colors[3 * 16];
} PaletteModeInfo;
typedef struct PaletteInfo {
    PaletteModeInfo pmi;
    uint8_t         color_idx_map[MAX_PALETTE_SQUARE];
} PaletteInfo;
typedef struct InterInterCompoundData {
    uint8_t type;
    uint8_t wedge_index;
    uint8_t wedge_sign;
    uint8_t mask_type;
} InterInterCompoundData;
#define COMPOUND_AVERAGE 0  // definitions.h:1239 (first InterInterCompoundType)

// BlockModeInfo (block_structures.h:36-95), the consumed fields.
typedef struct BlockModeInfo {
    PredictionMode   mode;
    MvReferenceFrame ref_frame[2];
    Mv               mv[2];
    uint8_t          uv_mode;
    uint32_t         interp_filters;
    uint8_t          motion_mode;
    uint8_t          interintra_mode;
    int8_t           interintra_wedge_index;
    int8_t           angle_delta[2];
    uint8_t          use_intrabc : 1;
    uint8_t          skip : 1;
    uint8_t          skip_mode : 1;
    uint8_t          tx_depth;
    uint8_t          filter_intra_mode;  // P3-2b: tx-type rate estimation
    uint8_t          cfl_alpha_signs;
    uint8_t          cfl_alpha_idx;
    uint8_t          is_interintra_used : 1;
    uint8_t          use_wedge_interintra : 1;
    uint8_t          comp_group_idx : 1;
    uint8_t          compound_idx : 1;
    InterInterCompoundData interinter_comp;
} BlockModeInfo;

// MbModeInfo (block_structures.h:97-104).
typedef struct MbModeInfo {
    BlockModeInfo block_mi;
    BlockSize     bsize;
} MbModeInfo;

// MacroBlockD (coding_unit.h:81-111), the consumed fields.
typedef struct MacroBlockD {
    int8_t      up_available;
    int8_t      left_available;
    int32_t     mi_stride;
    MbModeInfo** mi;
    MbModeInfo* above_mbmi;
    MbModeInfo* left_mbmi;
    int32_t     mb_to_right_edge;
    int32_t     mb_to_bottom_edge;
    uint8_t*    above_txfm_context;
    uint8_t*    left_txfm_context;
    uint8_t     n8_w;
    uint8_t     n8_h;
    uint8_t     neighbors_ref_counts[REF_FRAMES];  // P3-3: collect_neighbors_ref_counts_new
    uint8_t     ref_mv_count[MODE_CTX_REF_FRAMES];  // P3-5: product_full_mode_decision drl ctx gate
} MacroBlockD;

// NeighborArrayUnit (neighbor_arrays.h:43-53): only the two pointer fields the
// extracted svt_aom_na_*_ptr_pu helpers read.
typedef struct NeighborArrayUnit {
    uint8_t* left_array;
    uint8_t* top_array;
} NeighborArrayUnit;

// BlockGeom (utility.h:45-62), the consumed fields.
typedef struct BlockGeom {
    uint8_t   sq_size;   // size of parent square (P3-2 quadrant split)
    uint8_t   bwidth;
    uint8_t   bheight;
    uint8_t   bwidth_uv;   // P3-4: full_loop_core / full_loop_uv chroma residual
    uint8_t   bheight_uv;
    BlockSize bsize;
    BlockSize bsize_uv;    // P3-4: get_txb_ctx gate carrier
} BlockGeom;

// EbPictureBufferDesc (enc_defs.h): the three plane pointers/strides the
// quadrant distortion reads.
typedef struct EbPictureBufferDesc {
    uint8_t* y_buffer;
    uint8_t* u_buffer;
    uint8_t* v_buffer;
    uint32_t y_stride;
    uint32_t u_stride;
    uint32_t v_stride;
} EbPictureBufferDesc;

// EncDecContext (enc_dec.h): only the quantized_coeff plane wall the reference
// bypass_encdec branch of product_full_mode_decision indexes (gated off; rows
// run bypass_encdec = 0).
typedef struct EncDecContext {
    EbPictureBufferDesc* quantized_coeff[8];
} EncDecContext;

// ChromaLevel (definitions.h:2052-2056): the chroma-mode gate of the
// quadrant distortion (uv_mode <= CHROMA_MODE_1).
typedef enum ChromaLevel {
    CHROMA_MODE_0 = 0,
    CHROMA_MODE_1 = 1,
    CHROMA_MODE_2 = 2,
} ChromaLevel;

// UvCtrls (md_process.h:639-...).
typedef struct UvCtrls {
    uint8_t enabled;
    uint8_t uv_mode;
} UvCtrls;

// QuantDcData / EobData (coding_unit.h:147-157).
typedef struct EobData {
    uint16_t y[MAX_TXB_COUNT];
    uint16_t u[MAX_TXB_COUNT_UV];
    uint16_t v[MAX_TXB_COUNT_UV];
} EobData;
typedef struct QuantDcData {
    uint8_t y[MAX_TXB_COUNT];
    uint8_t u[MAX_TXB_COUNT_UV];
    uint8_t v[MAX_TXB_COUNT_UV];
} QuantDcData;

// BlkStruct (coding_unit.h:159-212), the consumed fields.
typedef struct BlkStruct {
    MacroBlockD* av1xd;
    BlockModeInfo block_mi;  // P3-3: product_coding_loop_init_fast_loop zeroes tx_depth
    EbPictureBufferDesc* recon_tmp;  // P3-4: the bypass_encdec recon branch (unreachable, gated off)
    EbPictureBufferDesc* coeff_tmp;  // P3-5: the bypass_encdec quantized-coeff branch (gated off)
    uint16_t     y_has_coeff;  // P3-4: av1_perform_inverse_transform_recon gate
    uint8_t      u_has_coeff;
    uint8_t      v_has_coeff;
    uint32_t     qindex;       // P3-4: perform_dct_dct_tx qindex
    uint8_t      segment_id;
    uint16_t     mds_idx;      // P3-9a: init_block_data sets blk_ptr->mds_idx
    // P3-5: the window svt_aom_product_full_mode_decision writes (coding_unit.h
    // :159-212 + the inter/intra/tx signal copies).
    uint64_t     total_rate;
    uint64_t     cost;
    uint64_t     full_dist;
    Mv           predmv[2];
    PaletteInfo* palette_info;
    int32_t      palette_size[2];
    WarpedMotionParams wm_params_l0;
    WarpedMotionParams wm_params_l1;
    uint8_t      drl_index;
    int8_t       drl_ctx[2];
    int8_t       drl_ctx_near[2];
    int16_t      inter_mode_ctx;
    uint8_t      block_has_coeff;
    uint16_t     cnt_nz_coeff;
    TxType       tx_type[MAX_TXB_COUNT];
    TxType       tx_type_uv;
    QuantDcData  quant_dc;
    EobData      eob;
} BlkStruct;

// ModeDecisionCandidate (mode_decision.h:45-60), the consumed fields.
typedef struct ModeDecisionCandidate {
    BlockModeInfo block_mi;
    Mv            pred_mv[2];
    TxType        transform_type[MAX_TXB_COUNT];
    TxType        transform_type_uv;
    bool          skip_mode_allowed;
    uint8_t       drl_index;
    PaletteInfo*  palette_info;   // P3-5: NULL in the oracle rows (palette P4)
    int32_t       palette_size[2];
    WarpedMotionParams wm_params_l0;  // P3-5: copied for WARPED_CAUSAL / GLOBALMV
    WarpedMotionParams wm_params_l1;
} ModeDecisionCandidate;

// ModeDecisionCandidateBuffer (mode_decision.h:63-95), the consumed fields.
typedef struct ModeDecisionCandidateBuffer {
    ModeDecisionCandidate* cand;
    EbPictureBufferDesc*   pred;     // P3-4: prediction buffer
    EbPictureBufferDesc*   residual; // P3-4: residual (int16 through the byte buffer)
    EbPictureBufferDesc*   quant;    // P3-4: quantized coeffs (int32 through the byte buffer)
    EbPictureBufferDesc*   rec_coeff;// P3-4: inverse-quantized coeffs (int32)
    EbPictureBufferDesc*   recon;   // P3-2: calc_scr_to_recon_dist reader
    uint64_t*              full_cost;
    uint64_t*              full_cost_ssim;
    uint64_t               fast_luma_rate;
    uint64_t               fast_chroma_rate;
    uint64_t               total_rate;
    uint64_t               full_dist;
    uint16_t               cnt_nz_coeff;
    QuantDcData            quant_dc;
    EobData                eob;
    uint8_t                block_has_coeff;
    uint8_t                u_has_coeff;
    uint8_t                v_has_coeff;
    uint16_t               y_has_coeff;
    uint8_t                valid_luma_pred;  // P3-4: full_loop_core prediction gate
    uint64_t               luma_fast_dist;   // P3-4: tx_search_skip_flag gate
} ModeDecisionCandidateBuffer;

// Quantization / rate-table windows.
#define CDF_SIZE(x) ((x) + 1)
typedef uint16_t AomCdfProb;
// update_cdf (cabac_context_model.h:76-105) is emitted verbatim in
// svt_p3rd_gen.c after the P3-1 cost blocks that call it; forward declaration.
static INLINE void update_cdf(AomCdfProb* cdf, int val, int nsymbs);

// LvMapEobCost / LvMapCoeffCost (md_rate_estimation.h:33-44, verbatim layout).
typedef struct LvMapEobCost {
    int32_t eob_cost[2][11];
} LvMapEobCost;
typedef struct LvMapCoeffCost {
    int32_t txb_skip_cost[TXB_SKIP_CONTEXTS][2];
    int32_t base_eob_cost[SIG_COEF_CONTEXTS_EOB][3];
    int32_t base_cost[SIG_COEF_CONTEXTS][8];
    int32_t eob_extra_cost[EOB_COEF_CONTEXTS][2];
    int32_t dc_sign_cost[DC_SIGN_CONTEXTS][2];
    int32_t lps_cost[LEVEL_CONTEXTS][COEFF_BASE_RANGE + 1 + COEFF_BASE_RANGE + 1];
} LvMapCoeffCost;

// MdRateEstimationContext (md_rate_estimation.h:49-125), the consumed fields.
// P3-2b adds the two token-cost families svt_aom_estimate_coefficients_rate
// fills and the coefficient-cost chain reads (coeff_fac_bits[TX_SIZES=5] /
// eob_frac_bits[7][PLANE_TYPES]).
// P3-8 adds the CFL / intra-uv rate families (intra_uv_mode, cfl_alpha,
// angle_delta, palette_uv_mode) svt_aom_get_intra_uv_fast_rate and
// md_cfl_rd_pick_alpha read; filled by deterministic fixture values in
// main_p3rd.c Section 16 (the real default-derived bridge is P3-7a).
// ---------------------------------------------------------------------
// P3-8: CFL kernels + cost/alpha constants and rtcd shims.
// ---------------------------------------------------------------------
#define ROUND_POWER_OF_TWO_SIGNED(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO(-(value), (n)) : ROUND_POWER_OF_TWO((value), (n)))
#define CFL_BUF_LINE (32)                          // definitions.h:329
#define CFL_BUF_SQUARE (CFL_BUF_LINE * CFL_BUF_LINE)
#define CFL_ALPHABET_SIZE_LOG2 4                   // definitions.h:1112
#define CFL_ALPHABET_SIZE (1 << CFL_ALPHABET_SIZE_LOG2)
#define CFL_IDX_U(idx) (idx >> CFL_ALPHABET_SIZE_LOG2)
#define CFL_IDX_V(idx) (idx & (CFL_ALPHABET_SIZE - 1))
typedef enum CflPredType {
    CFL_PRED_U = 0,  // definitions.h:1117-1119
    CFL_PRED_V = 1,
    CFL_PRED_PLANES = 2,
} CflPredType;
typedef enum CflSignType {
    CFL_SIGN_ZERO = 0,  // definitions.h:1121
    CFL_SIGN_NEG = 1,
    CFL_SIGN_POS = 2,
    CFL_SIGNS = 3,
} CflSignType;
typedef enum CflAllowedType {
    CFL_DISALLOWED = 0,  // definitions.h:1123
    CFL_ALLOWED = 1,
    CFL_ALLOWED_TYPES = 2,
} CflAllowedType;
// definitions.h:1126-1136.
#define CFL_JOINT_SIGNS (CFL_SIGNS * CFL_SIGNS - 1)
#define CFL_SIGN_U(js) (((js + 1) * 11) >> 5)
#define CFL_SIGN_V(js) ((js + 1) - CFL_SIGNS * CFL_SIGN_U(js))
#define CFL_ALPHA_CONTEXTS (CFL_JOINT_SIGNS + 1 - CFL_SIGNS)
#define CFL_CONTEXT_U(js) (js + 1 - CFL_SIGNS)
#define CFL_CONTEXT_V(js) (CFL_SIGN_V(js) * CFL_SIGNS + CFL_SIGN_U(js) - CFL_SIGNS)
#define PALETTE_UV_MODE_CONTEXTS 2                 // cabac_context_model.h:252
#define DIRECTIONAL_MODES 8                        // definitions.h:1305
#define MAX_ANGLE_DELTA 3                          // definitions.h:1306
// UvPredictionMode (definitions.h:1210-1228, verbatim order).
// UV_INTRA_MODES is already a macro (14) in the p3rd world; UV_MODE_INVALID
// keeps the reference ordinal 15.
typedef enum UvPredictionMode {
    UV_DC_PRED = 0,
    UV_V_PRED,
    UV_H_PRED,
    UV_D45_PRED,
    UV_D135_PRED,
    UV_D113_PRED,
    UV_D157_PRED,
    UV_D203_PRED,
    UV_D67_PRED,
    UV_SMOOTH_PRED,
    UV_SMOOTH_V_PRED,
    UV_SMOOTH_H_PRED,
    UV_PAETH_PRED,
    UV_CFL_PRED,
    UV_MODE_INVALID = 15,
} UvPredictionMode;
// The reference CFL kernels compile through the rtcd C tables.
#define svt_cfl_predict_lbd svt_cfl_predict_lbd_c
#define svt_cfl_predict_hbd svt_cfl_predict_hbd_c
#define svt_cfl_luma_subsampling_420_lbd svt_cfl_luma_subsampling_420_lbd_c
#define svt_cfl_luma_subsampling_420_hbd svt_cfl_luma_subsampling_420_hbd_c
#define svt_subtract_average svt_subtract_average_c
#define PLANE_SIGN_TO_JOINT_SIGN(plane, a, b) \
    (plane == CFL_PRED_U ? a * CFL_SIGNS + b - 1 : b * CFL_SIGNS + a - 1)  // product_coding_loop.c:3489
#define svt_log2f get_msb  // definitions.h:592 (consumed by compute_cfl_ac_components)
// P3-8: the hbd CFL twins are the pinned 0 fold (SVT_EFFECTIVE_HBD_MD == 0);
// fail closed if an hbd row ever reaches them.
static void svt_cfl_predict_hbd_c(const int16_t* pred_buf_q3, uint16_t* pred, int32_t pred_stride, uint16_t* dst,
                                  int32_t dst_stride, int32_t alpha_q3, int32_t bit_depth, int32_t width,
                                  int32_t height) {
    (void)pred_buf_q3; (void)pred; (void)pred_stride; (void)dst; (void)dst_stride; (void)alpha_q3; (void)bit_depth;
    (void)width; (void)height;
    assert(0 && "P3-8 oracle: hbd CFL prediction is gated off (8-bit fold)");
}
static void svt_cfl_luma_subsampling_420_hbd_c(const uint16_t* input, int32_t input_stride, int16_t* output_q3,
                                              int32_t width, int32_t height) {
    (void)input; (void)input_stride; (void)output_q3; (void)width; (void)height;
    assert(0 && "P3-8 oracle: hbd CFL subsampling is gated off (8-bit fold)");
}
typedef struct MdRateEstimationContext {
    int32_t partition_fac_bits[PARTITION_CONTEXTS][EXT_PARTITION_TYPES];
    // P3-9a: the four neighbour-derived partition rate families
    // svt_aom_partition_rate_cost reads for the boundary arms
    // (md_rate_estimation.h:50-56).
    int32_t partition_vert_alike_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_horz_alike_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_vert_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_horz_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
    int32_t skip_fac_bits[SKIP_CONTEXTS][2];
    int32_t skip_mode_fac_bits[SKIP_CONTEXTS][2];
    int32_t tx_size_fac_bits[4][3][MAX_TX_DEPTH + 1];      // MAX_TX_CATS = 4
    int32_t txfm_partition_fac_bits[21][2];                // TXFM_PARTITION_CONTEXTS = 21
    LvMapCoeffCost coeff_fac_bits[TX_SIZES][PLANE_TYPES];
    LvMapEobCost   eob_frac_bits[7][2];
    int32_t intra_tx_type_fac_bits[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][TX_TYPES];
    int32_t inter_tx_type_fac_bits[EXT_TX_SETS_INTER][EXT_TX_SIZES][TX_TYPES];
    int32_t intra_uv_mode_fac_bits[CFL_ALLOWED_TYPES][INTRA_MODES][UV_INTRA_MODES];
    int32_t cfl_alpha_fac_bits[CFL_JOINT_SIGNS][CFL_PRED_PLANES][CFL_ALPHABET_SIZE];
    int32_t angle_delta_fac_bits[DIRECTIONAL_MODES][2 * MAX_ANGLE_DELTA + 1];
    int32_t palette_uv_mode_fac_bits[PALETTE_UV_MODE_CONTEXTS][2];
} MdRateEstimationContext;

// FRAME_CONTEXT (cabac_context_model.h:236-262): the token + ext-tx cdf
// families the P3-2b chain and the reference update_cdf arms read, plus the
// tx_size/txfm_partition families P3-1's live update paths will use.
typedef struct FRAME_CONTEXT {
    AomCdfProb tx_size_cdf[4][3][CDF_SIZE(MAX_TX_DEPTH + 1)];
    AomCdfProb txfm_partition_cdf[21][CDF_SIZE(2)];
    AomCdfProb inter_ext_tx_cdf[EXT_TX_SETS_INTER][EXT_TX_SIZES][CDF_SIZE(TX_TYPES)];
    AomCdfProb intra_ext_tx_cdf[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][CDF_SIZE(TX_TYPES)];
    AomCdfProb eob_flag_cdf16[PLANE_TYPES][2][CDF_SIZE(5)];
    AomCdfProb eob_flag_cdf32[PLANE_TYPES][2][CDF_SIZE(6)];
    AomCdfProb eob_flag_cdf64[PLANE_TYPES][2][CDF_SIZE(7)];
    AomCdfProb eob_flag_cdf128[PLANE_TYPES][2][CDF_SIZE(8)];
    AomCdfProb eob_flag_cdf256[PLANE_TYPES][2][CDF_SIZE(9)];
    AomCdfProb eob_flag_cdf512[PLANE_TYPES][2][CDF_SIZE(10)];
    AomCdfProb eob_flag_cdf1024[PLANE_TYPES][2][CDF_SIZE(11)];
    AomCdfProb txb_skip_cdf[TX_SIZES][TXB_SKIP_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb coeff_base_eob_cdf[TX_SIZES][PLANE_TYPES][SIG_COEF_CONTEXTS_EOB][CDF_SIZE(3)];
    AomCdfProb coeff_base_cdf[TX_SIZES][PLANE_TYPES][SIG_COEF_CONTEXTS][CDF_SIZE(4)];
    AomCdfProb eob_extra_cdf[TX_SIZES][PLANE_TYPES][EOB_COEF_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb dc_sign_cdf[PLANE_TYPES][DC_SIGN_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb coeff_br_cdf[TX_32X32 + 1][PLANE_TYPES][LEVEL_CONTEXTS][CDF_SIZE(BR_CDF_SIZE)];
} FRAME_CONTEXT;

// FrameHeader / PictureParentControlSet / PictureControlSet windows.
// P3-7b: DlfCtrls (pcs.h:872-894, verbatim field order/types) the extracted
// svt_aom_set_dlf_controls writes; CdfControls (pcs.h:130-135) the cdf
// controls write; EbReferenceObject/EbObjectWrapper the mfmv_controls walk
// reads; and the dispatcher's pcs/ppcs/scs/frm_hdr fields (appended to the
// existing windows).
typedef struct DlfCtrls {
    uint8_t  enabled;
    uint8_t  sb_based_dlf;
    uint8_t  pick_method;
    bool     dlf_avg;
    bool     use_ref_avg_y;
    bool     use_ref_avg_uv;
    uint8_t  early_exit_convergence;
    uint8_t  zero_filter_strength_lvl;
    uint16_t prev_dlf_dist_th;
} DlfCtrls;
typedef struct CdfControls {
    uint8_t update_mv;
    uint8_t update_se;
    uint8_t update_coef;
    uint8_t enabled;
} CdfControls;
typedef struct EbReferenceObject {
    uint8_t is_mfmv_used;
} EbReferenceObject;
typedef struct EbObjectWrapper {
    void* object_ptr;
} EbObjectWrapper;
// Av1Common (common_av1.h: the frame mi grid bounds): the ppcs->av1_cm wall
// svt_aom_partition_rate_cost / update_skip_nsq_based_on_split_rate read.
typedef struct Av1Common {
    int mi_rows;
    int mi_cols;
} Av1Common;
// rtime_alloc_ec_ctx_array's only macro; the oracle does not read the
// allocated array back (the pointer is written, never dereferenced).
#define EB_MALLOC_ARRAY(pa, count) \
    do {                           \
        (pa) = calloc((size_t)(count), 1); \
    } while (0)

typedef struct FrameHeader {
    TxMode tx_mode;
    uint8_t reduced_tx_set;   // P3-2b: reduced_transform_set_flag
    uint8_t allow_intrabc;    // P3-3: frame-level intrabc gate
    uint8_t allow_screen_content_tools;  // P3-8: svt_aom_allow_palette/allow_intrabc input
    uint8_t interpolation_filter;  // P3-5: SWITCHABLE assert only
    // P3-7b: the mode-decision-config composition fields
    // (enc_mode_config.c:8981-9557, enc_mode_config.h: FrameHeader).
    uint8_t frame_type;                 // FrameType ordinal
    uint8_t error_resilient_mode;
    uint8_t allow_warped_motion;
    uint8_t is_motion_mode_switchable;
    uint8_t allow_high_precision_mv;
    uint8_t use_ref_frame_mvs;
    struct {
        uint8_t segmentation_enabled;
        int16_t feature_data[MAX_SEGMENTS][SEG_LVL_MAX];  // P3-4: SEG_LVL_ALT_Q
    } segmentation_params;
    struct {
        uint32_t base_q_idx;
    } quantization_params;
} FrameHeader;

typedef struct PictureParentControlSet {
    FrameHeader frm_hdr;
    uint16_t            aligned_width;   // P3-4: full_loop distortion cropping
    uint16_t            aligned_height;
    EbPictureBufferDesc* enhanced_pic;   // P3-4: the 8-bit input picture
    uint8_t              is_noise_level;  // P3-5: unipred_bias gate
    int32_t              slice_type;      // P3-8: svt_aom_allow_intrabc input
    uint8_t              picture_qp;      // P3-5: uni_psy_bias index
    EncDecContext*       enc_dec_ptr;     // P3-5: bypass_encdec quantized_coeff branch (gated off)
    // P3-7b: the mode-decision-config composition wall (pcs.h / scs.h fields).
    struct SequenceControlSet* scs;
    uint8_t              temporal_layer_index;
    uint8_t              input_resolution;  // ResolutionRange ordinal
    uint8_t              sc_class5;
    uint8_t              hierarchical_levels;
    int8_t               transition_present;
    uint8_t              is_highest_layer;
    uint8_t              is_ref;
    uint8_t              frame_superres_enabled;
    uint8_t              frame_resize_enabled;
    uint16_t             picture_sb_width;
    uint16_t             picture_sb_height;
    uint8_t              ref_list0_count_try;
    uint8_t              ref_list1_count_try;
    uint8_t              r0_gen;
    double               r0;
    uint64_t             norm_me_dist;
    uint16_t             pic_avg_variance;
    uint8_t              hbd_md;
    uint8_t              pic_obmc_level;
    uint8_t              use_accurate_part_ctx;
    uint8_t              palette_level;
    // P3-9a: the partition-search walls (pcs.h / ppcs fields).
    Av1Common*           av1_cm;
    uint8_t              enable_restoration;
    uint8_t              compute_psnr;
    uint8_t              compute_ssim;
    struct {
        uint8_t enabled;
        uint8_t use_qp_strength;
        uint8_t use_reference_cdef_fs;
    } cdef_search_ctrls;
    uint32_t             cur_order_hint;
    int32_t              ref_order_hint[8];
    DlfCtrls             dlf_ctrls;
} PictureParentControlSet;

// SequenceControlSet / EbSvtAv1EncConfiguration (scs.h / EbSvtAv1Enc.h): the
// static_config.ac_bias window get_effective_ac_bias reads.
typedef struct EbSvtAv1EncConfiguration {
    double ac_bias;
    uint32_t qp;  // P3-6: svt_aom_get_qp_based_th_scaling_factors arg (gated)
    // P3-7b: the mode-decision-config composition static_config fields.
    uint8_t fast_decode;
    uint8_t encoder_bit_depth;
    uint8_t rtc;             // P3-9a: SVT_RTC_TUNE(scs) input
    uint8_t recon_enabled;   // P3-9a: svt_aom_do_md_recon is_ref wall
    uint8_t resize_mode;
    uint8_t tune;
    uint8_t extended_crf_qindex_offset;
    uint8_t enable_dlf_flag;
} EbSvtAv1EncConfiguration;
typedef struct SequenceControlSet {
    EbSvtAv1EncConfiguration static_config;
    uint8_t input_resolution;  // P3-5: derive_ssim_threshold_factor_for_full_md (gated)
    // P3-9a: SVT_ALLINTRA(scs) input + the blk_geom table get_blk_geom_mds reads.
    uint8_t allintra;
    const struct BlockGeom* blk_geom_mds;
    // P3-7b: the mode-decision-config composition scs fields.
    uint8_t mfmv_enabled;
    uint8_t rc_stat_gen_pass_mode;
    uint8_t seq_qp_mod;
    uint32_t super_block_size;
    uint8_t tpl;
    struct {
        uint8_t enable_interintra_compound;
    } seq_header;
    // P3-6: scs->qp_based_th_scaling_ctrls.txt_qp_based_th_scaling (TXT satd
    // threshold arm; gated off in the oracle rows).
    struct {
        uint8_t txt_qp_based_th_scaling;
    } qp_based_th_scaling_ctrls;
    // P3-5: scs->vq_ctrls.sharpness_ctrls.unipred_bias (the unipred bias gate).
    struct {
        struct {
            uint8_t unipred_bias;
        } sharpness_ctrls;
    } vq_ctrls;
} SequenceControlSet;

typedef struct PictureControlSet {
    PictureParentControlSet* ppcs;
    const uint8_t*           lossless;
    int32_t                  slice_type;  // P3-3: I_SLICE vs inter frames
    SequenceControlSet*      scs;         // P3-4: ac_bias
    EbPictureBufferDesc*     input_frame16bit;  // P3-4: hbd input (unused in the 8-bit fold)
    uint8_t                  temporal_layer_index;  // P3-4: ac_bias gate
    uint8_t                  mimic_only_tx_4x4;  // P3-6: get_start_end_tx_depth force-4x4 gate
    // P3-7b: the mode-decision-config composition pcs fields
    // (enc_mode_config.c:8981-9557; pcs.h:130-135, :312-355, :380-391).
    int32_t                  enc_mode;  // EncMode ordinal
    int32_t                  coeff_lvl;  // InputCoeffLvl ordinal
    uint8_t                  ref_hp_percentage;
    uint8_t                  wm_level;
    uint8_t                  rdoq_level;
    uint8_t                  coeff_shaving_level;
    uint8_t                  rate_est_level;
    uint8_t                  pic_filter_intra_level;
    uint8_t                  approx_inter_rate;
    uint8_t                  skip_intra;
    uint8_t                  ref_intra_percentage;
    uint8_t                  ref_skip_percentage;
    uint8_t                  intra_level;
    uint8_t                  dist_based_ang_intra_level;
    uint8_t                  cand_reduction_level;
    uint8_t                  txt_level;
    uint8_t                  tx_shortcut_level;
    uint16_t                 pd0_cost_bias_weight;
    uint8_t                  interpolation_search_level;
    uint8_t                  chroma_level;
    uint8_t                  cfl_level;
    uint8_t                  new_nearest_near_comb_injection;
    uint8_t                  unipred3x3_injection;
    uint8_t                  bipred3x3_injection;
    uint8_t                  inter_compound_mode;
    uint8_t                  dist_based_ref_pruning;
    uint8_t                  spatial_sse_full_loop_level;
    uint8_t                  nsq_geom_level;
    uint8_t                  nsq_search_level;
    uint8_t                  inter_intra_level;
    uint8_t                  txs_level;
    uint8_t                  nic_level;
    uint8_t                  md_sq_mv_search_level;
    uint8_t                  md_nsq_mv_search_level;
    uint8_t                  md_pme_level;
    uint8_t                  me_subpel_level;
    uint8_t                  pme_subpel_level;
    uint8_t                  mds0_level;
    uint8_t                  pic_disallow_4x4;
    uint8_t                  pic_bypass_encdec;
    uint8_t                  pic_depth_removal_level;
    uint8_t                  pic_block_based_depth_refinement_level;
    uint8_t                  pic_pd0_lvl;
    uint8_t                  pic_lpd1_lvl;
    uint16_t                 lambda_weight;
    CdfControls              cdf_ctrl;
    EbObjectWrapper*         ref_pic_ptr_array[2][1];
    void*                    ec_ctx_array;
} PictureControlSet;

// MdRateEstCtrls (md_process.h:763-770), the consumed fields.
typedef struct MdRateEstCtrls {
    bool update_skip_ctx_dc_sign_ctx;
    bool update_skip_coeff_ctx;
    uint8_t coeff_rate_est_lvl;
    int8_t lpd0_qp_offset;
    uint8_t pd0_fast_coeff_est_level;
} MdRateEstCtrls;

// PfCtrls / TxShortcutCtrls / CflCtrls / TxsControls (md_process.h:287-296,
// :791-803, :756-761, :597-620), the full-loop consumed windows.
typedef enum TxCoeffShape {
    DEFAULT_SHAPE = 0,
    N2_SHAPE      = 1,
    N4_SHAPE      = 2,
    ONLY_DC_SHAPE = 3,
} TxCoeffShape;
// definitions.h: (Part, verbatim order; P3-6 get_start_end_tx_depth reads PART_N).
typedef enum {
    PART_N,
    PART_H,
    PART_V,
    PART_H4,
    PART_V4,
    PART_HA,
    PART_HB,
    PART_VA,
    PART_VB,
    PART_S
} Part;
typedef struct PfCtrls {
    TxCoeffShape pf_shape;
} PfCtrls;
typedef struct TxShortcutCtrls {
    uint32_t bypass_tx_th;
    uint8_t  apply_pf_on_coeffs;
    uint8_t  chroma_detector_level;
    uint32_t use_mds3_shortcuts_th;
} TxShortcutCtrls;
typedef struct CflCtrls {
    bool    enabled;
    uint8_t itr_th;
    uint8_t cplx_th;
} CflCtrls;
typedef struct TxsControls {
    uint8_t enabled;
    uint8_t prev_depth_coeff_exit_th;
    uint8_t intra_class_max_depth_sq;
    uint8_t intra_class_max_depth_nsq;
    uint8_t inter_class_max_depth_sq;
    uint8_t inter_class_max_depth_nsq;
    int     depth1_txt_group_offset;
    int     depth2_txt_group_offset;
    int32_t quadrant_th_sf;
} TxsControls;
typedef struct TxtControls {
    uint8_t  enabled;
    uint8_t  txt_group_inter_lt_16x16;
    uint8_t  txt_group_inter_gt_eq_16x16;
    uint8_t  txt_group_intra_lt_16x16;
    uint8_t  txt_group_intra_gt_eq_16x16;
    uint32_t early_exit_dist_th;
    uint32_t early_exit_coeff_th;
    uint16_t satd_early_exit_th_intra;
    uint16_t satd_early_exit_th_inter;
    uint16_t txt_rate_cost_th;
    uint16_t satd_th_q_weight;
} TxtControls;

// BlockLocation (md_process.h / block_location): the two input origins
// full_loop_core reads (flattened to a parameter in the port).
typedef struct BlockLocation {
    uint32_t input_origin_index;
    uint32_t input_cb_origin_in_index;
} BlockLocation;

// P3-9a: the PC_TREE / MdScan carriers (md_process.h:857-910), verbatim field
// names for the partition-search extracts. tested_blk is the reference's
// bool (*)[4] row pointer into the fixture's [PART_S][4] array; split[4] links
// children (P3-9b).
typedef struct PC_TREE {
    BlockSize      bsize;
    PartitionType  partition;
    struct {
        int64_t rd_cost;
        bool    valid;
    } rdc;
    BlkStruct*             block_data[PART_S][4];
    struct PC_TREE*        split[4];
    int                    index;
    struct PC_TREE*        parent;
    bool (*tested_blk)[4];
    int                    mi_row;
    int                    mi_col;
    PartitionContextType   left_part_ctx;
    PartitionContextType   above_part_ctx;
} PC_TREE;
typedef struct MdScan {
    Part                 shapes[PART_S];
    uint8_t              tot_shapes;
    struct MdScan*       split[4];
    int                  index;
    BlockSize            bsize;
    uint32_t             mds_idx;
    bool                 split_flag;
    bool                 is_child;
} MdScan;

// P3-9b: the partition-search control structs (md_process.h:420-427, :546-584,
// :586-595, :823-833), verbatim field names for the extracted skip family and
// pick_partition / test_split_partition.
typedef struct NsqPsqTxsCtrls {
    uint8_t  enabled;
    uint32_t hv_to_sq_th;
    uint32_t h_to_v_th;
} NsqPsqTxsCtrls;
typedef struct NsqSearchCtrls {
    bool     enabled;
    uint32_t sq_weight;
    uint32_t hv_weight;
    uint32_t max_part0_to_part1_dev;
    uint32_t nsq_split_cost_th;
    uint32_t lower_depth_split_cost_th;
    uint32_t H_vs_V_split_rate_th;
    uint32_t non_HV_split_rate_th;
    uint32_t rate_th_offset_lte16;
    uint32_t component_multiple_th;
    uint8_t  psq_txs_lvl;
    uint8_t  sub_depth_block_lvl;
} NsqSearchCtrls;
typedef struct DepthEarlyExitCtrls {
    uint16_t split_cost_th;
    uint16_t early_exit_th;
} DepthEarlyExitCtrls;
typedef struct SkipSubDepthCtrls {
    uint8_t enabled;
    uint8_t max_size;
    int     quad_deviation_th;
    uint8_t coeff_perc;
} SkipSubDepthCtrls;

// ModeDecisionContext (md_process.h), the consumed fields for the P3-1 rows.
typedef struct ModeDecisionContext {
    MdRateEstimationContext* md_rate_est_ctx;
    BlkStruct*               blk_ptr;
    BlkStruct*               md_blk_arr_nsq;  // P3-9a: test_depth's block array
    const BlockGeom*         blk_geom;
    NeighborArrayUnit*       leaf_partition_na;  // P3-9a: update_part_neighs source
    uint8_t                  params_status;      // P3-9a: sig_deriv reset gate
    uint8_t                  copied_neigh_arrays;  // P3-9a: save-copy gate
    uint8_t                  redundant_blk;      // P3-9a: update_redundant gate
    uint8_t                  encoder_bit_depth;  // P3-9a: used_10bit_at_mds3 input
    uint8_t                  skip_intra;         // P3-9a: do_md_recon input
    // P3-9b: partition-tree search windows (md_process.h:1122, :1145-1146,
    // :1153, :1210, :1257, :1289-1290).
    SkipSubDepthCtrls        skip_sub_depth_ctrls;
    NsqSearchCtrls           nsq_search_ctrls;
    DepthEarlyExitCtrls      depth_early_exit_ctrls;
    NsqPsqTxsCtrls           nsq_psq_txs_ctrls;
    bool                     pred_depth_only;
    uint32_t                 parent_cost_bias;
    uint16_t                 min_nz_h;
    uint16_t                 min_nz_v;
    struct {
        uint8_t enabled;
    } inter_intra_comp_ctrls;                    // P3-9a: do_md_recon input
    uint16_t                 blk_org_x;
    uint16_t                 blk_org_y;
    uint32_t                 sb_origin_x;   // P3-4: recon blk_org - sb_origin
    uint32_t                 sb_origin_y;
    NeighborArrayUnit*       txfm_context_array;
    uint8_t*                 above_txfm_context;
    uint8_t*                 left_txfm_context;
    uint8_t                  skip_coeff_ctx;
    uint8_t                  skip_mode_ctx;
    uint8_t                  shut_fast_rate;
    uint8_t                  blk_skip_decision;
    uint8_t                  tune_ssim_level;
    // P3-2: calc_scr_to_recon_dist_per_quadrant windows.
    uint8_t                  hbd_md;
    uint8_t                  has_uv;
    UvCtrls                  uv_ctrls;
    uint64_t                 rec_dist_per_quadrant[4];
    // P3-2b: coefficient-cost chain windows (md_process.h:1034-1038, :1114,
    // :1116, :1302-1303).
    int16_t                  luma_txb_skip_context;
    int16_t                  luma_dc_sign_context;
    int16_t                  cb_txb_skip_context;
    int16_t                  cb_dc_sign_context;
    int16_t                  cr_txb_skip_context;
    int16_t                  cr_dc_sign_context;
    uint8_t                  mds_subres_step;
    uint8_t                  mds_fast_coeff_est_level;
    uint8_t                  md_levels_buf[TX_PAD_2D];
    int8_t                   md_coeff_contexts[MAX_TX_SQUARE];
    // P3-3: coding_loop_context_generation windows (md_process.h:1012-1017,
    // :1251).
    uint8_t                  intra_luma_top_ctx;
    uint8_t                  intra_luma_left_ctx;
    uint8_t                  is_inter_ctx;
    uint8_t                  approx_inter_rate;
    MdRateEstCtrls           rate_est_ctrls;
    uint8_t                  tx_depth;  // P3-3: init_fast_loop zeroes it
    // P3-4: the full_loop_core / perform_dct_dct_tx / svt_aom_full_loop_uv
    // windows (md_process.h:1004-1294 + the ctrl structs).
    uint8_t                  mds_do_spatial_sse;
    uint8_t                  mds_do_chroma;
    uint8_t                  mds_do_ifs;
    uint8_t                  mds_do_txs;   // P3-6: TXS depth search gate
    uint8_t                  mds_do_txt;   // P3-6: TXT search gate (search_dct_dct_only)
    uint8_t                  md_stage;
    uint32_t                 txb_itr;        // P3-4: perform_dct_dct_tx writes (0)
    uint32_t                 txb_1d_offset;  // P3-4: perform_dct_dct_tx writes (0)
    uint8_t                  ind_uv_avail;   // P3-4: full_loop_core CFL gate
    // P3-5: the product_full_mode_decision windows (md_process.h:1061-1063,
    // :1085; the full_sb_lambda_md pair).
    uint32_t                 md_stage_3_total_count;
    uint32_t                 full_sb_lambda_md[2];
    uint8_t                  md_palette_level;
    CandidateMv              ref_mv_stack[MODE_CTX_REF_FRAMES][MAX_REF_MV_STACK_SIZE];
    int16_t                  inter_mode_ctx[MODE_CTX_REF_FRAMES];
    uint32_t                 sb_index;        // P3-5: bypass_encdec quantized_coeff branch (gated off)
    uint32_t                 coded_area_sb;   // P3-5: bypass_encdec quantized_coeff branch (gated off)
    uint32_t                 coded_area_sb_uv;
    uint8_t                  use_tx_shortcuts_mds3;
    uint8_t                  bypass_encdec;
    uint8_t                  fixed_partition;
    uint8_t                  pd_pass;
    uint8_t                  perform_mds1;
    uint8_t                  is_subres_safe;
    uint8_t                  need_hbd_comp_mds3;
    uint8_t                  chroma_complexity;
    uint8_t                  cfl_complexity;
    uint8_t                  uv_intra_comp_only;
    uint8_t                  qp_index;
    uint64_t                 three_quad_energy;
    uint32_t                 full_lambda_md[2];
    PfCtrls                  pf_ctrls;
    TxShortcutCtrls          tx_shortcut_ctrls;
    CflCtrls                 cfl_ctrls;
    TxsControls              txs_ctrls;
    TxtControls              txt_ctrls;        // P3-6: tx_type_search (TXT arms gated off)
    uint8_t                  shape;            // P3-6: get_start_end_tx_depth PART_N gate
    // P3-6: the depth-1/2 candidate buffers (real structs in main_p3rd.c).
    ModeDecisionCandidateBuffer* cand_bf_tx_depth_1;
    ModeDecisionCandidateBuffer* cand_bf_tx_depth_2;
    // P3-6: the per-tx-type scratch buffer tables tx_type_search indexes in
    // its non-DCT arm (gated: only_dct_dct rows never reach them).
    EbPictureBufferDesc*     recon_coeff_ptr[16];
    EbPictureBufferDesc*     recon_ptr[16];
    EbPictureBufferDesc*     quant_coeff_ptr[16];
    EbPictureBufferDesc*     tx_coeffs;
    uint8_t*                 cfl_temp_luma_recon;
    uint16_t*                cfl_temp_luma_recon16bit;
    int16_t*                 pred_buf_q3;             // P3-8: CFL AC buffer (CFL_BUF_SQUARE)
    EbPictureBufferDesc*     scratch_prediction_ptr;  // P3-8: av1_cost_calc_cfl scratch prediction
    NeighborArrayUnit*       cb_dc_sign_level_coeff_na;
    NeighborArrayUnit*       cr_dc_sign_level_coeff_na;
    NeighborArrayUnit*       full_loop_luma_dc_sign_level_coeff_na;
} ModeDecisionContext;

uint64_t svt_aom_get_intra_uv_fast_rate(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                        ModeDecisionCandidateBuffer* cand_bf, bool use_accurate_cfl);

// ---------------------------------------------------------------------
// P3-4: the full_loop_core single-DCT path shims.
// The reference bodies (product_coding_loop.c recon/perform_dct_dct_tx/
// full_loop_core, full_loop.c full_loop_uv) are extracted verbatim in
// svt_p3rd_gen.c. Their leaf stages whose reference bodies live in the
// transform / quantizer modules (svt_aom_estimate_transform,
// svt_aom_quantize_inv_quantize, svt_aom_inv_transform_recon_wrapper) are the
// fixture leaves defined in main_p3rd.c (identical formulas in the port replay
// test test_p3_4_full_loop.cpp). The TX-search / CFL / chroma-detector / WM
// refinement arms are gated OFF by the shims below (single-DCT arm), and the
// ac_bias / SSIM distortion arms are gated off (ac_bias = 0, ssim = 0).
// ---------------------------------------------------------------------
typedef enum EbBitDepth {
    EB_EIGHT_BIT  = 8,
    EB_TEN_BIT    = 10,
    EB_TWELVE_BIT = 12,
} EbBitDepth;
typedef enum MdStage {
    MD_STAGE_0,
    MD_STAGE_1,
    MD_STAGE_2,
    MD_STAGE_3,
    MD_STAGE_TOTAL,
    INVALID_MD_STAGE
} MdStage;
typedef struct Position {
    int x;
    int y;
} Position;
extern Position      tx_org[BLOCK_SIZES_ALL][2][MAX_VARTX_DEPTH + 1][MAX_TXB_COUNT];
void                 svt_aom_build_tx_org(void);
extern const uint8_t tx_blocks_per_depth[BLOCK_SIZES_ALL][MAX_VARTX_DEPTH + 1];
extern const int     av1_get_tx_scale_tab[TX_SIZES_ALL];
extern const int32_t tx_size_wide[TX_SIZES_ALL];
extern const int32_t tx_size_high[TX_SIZES_ALL];
static inline const ScanOrder* get_scan_order(TxSize tx_size, TxType tx_type);
void svt_residual_kernel8bit_c(uint8_t* input, uint32_t input_stride, uint8_t* pred, uint32_t pred_stride,
                               int16_t* residual, uint32_t residual_stride, uint32_t area_width,
                               uint32_t area_height);
void svt_residual_kernel16bit_c(uint16_t* input, uint32_t input_stride, uint16_t* pred, uint32_t pred_stride,
                                int16_t* residual, uint32_t residual_stride, uint32_t area_width,
                                uint32_t area_height);
void svt_av1_copy_wxh_8bit_c(uint8_t* src, uint32_t src_stride, uint8_t* dst, uint32_t dst_stride,
                             uint32_t height, uint32_t width);
void svt_av1_copy_wxh_16bit_c(uint16_t* src, uint32_t src_stride, uint16_t* dst, uint32_t dst_stride,
                              uint32_t height, uint32_t width);
void svt_full_distortion_kernel32_bits_c(int32_t* coeff, int32_t* recon_coeff, uint32_t stride,
                                         uint32_t area_width, uint32_t area_height,
                                         uint64_t distortion_result[DIST_CALC_TOTAL]);
void svt_full_distortion_kernel_cbf_zero32_bits_c(int32_t* coeff, uint32_t coeff_stride,
                                                  uint64_t distortion_result[DIST_CALC_TOTAL],
                                                  uint32_t area_width, uint32_t area_height);

// RTCD C-body aliases (SET_ONLY_C).
#define svt_av1_copy_wxh_8bit svt_av1_copy_wxh_8bit_c
#define svt_av1_copy_wxh_16bit svt_av1_copy_wxh_16bit_c
#define svt_residual_kernel8bit svt_residual_kernel8bit_c
#define svt_residual_kernel16bit svt_residual_kernel16bit_c
#define svt_full_distortion_kernel32_bits svt_full_distortion_kernel32_bits_c
#define svt_full_distortion_kernel_cbf_zero32_bits svt_full_distortion_kernel_cbf_zero32_bits_c
static INLINE void svt_memcpy_c(void* dst, const void* src, size_t n) { memcpy(dst, src, n); }

// EbPredictionFunc (mode_decision.h:100-101): the fixture prediction callbacks
// (defined in main_p3rd.c; the reference table is product_coding_loop.c:57).
typedef EbErrorType (*EbPredictionFunc)(uint8_t hbd_md, ModeDecisionContext* ctx, PictureControlSet* pcs,
                                        ModeDecisionCandidateBuffer* cand_bf);
extern EbPredictionFunc product_prediction_fun_table[2];

// Gated-off arms (the single-DCT reachable arm; every one is unreachable for
// the fixture's gate settings and returns/fails closed if reached).
static void opt_non_translation_motion_mode(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                            ModeDecisionCandidateBuffer* cand_bf, ModeDecisionCandidate* cand) {
    (void)pcs; (void)ctx; (void)cand_bf; (void)cand;
}
static void chroma_complexity_check_pred(ModeDecisionContext* ctx, ModeDecisionCandidateBuffer* cand_buffer,
                                         EbPictureBufferDesc* input_pic, BlockLocation* loc, uint8_t use_var) {
    (void)ctx; (void)cand_buffer; (void)input_pic; (void)loc; (void)use_var;
    assert(0 && "P3-4 oracle: chroma_complexity_check_pred is gated off");
}
static void cfl_prediction(PictureControlSet* pcs, ModeDecisionCandidateBuffer* cand_bf, ModeDecisionContext* ctx,
                           EbPictureBufferDesc* input_pic, uint32_t input_cb_origin_in_index,
                           uint32_t blk_chroma_origin_index) {
    (void)pcs; (void)cand_bf; (void)ctx; (void)input_pic; (void)input_cb_origin_in_index;
    (void)blk_chroma_origin_index;
    assert(0 && "P3-4 oracle: cfl_prediction is gated off (cfl enabled = 0)");
}
static void check_best_indepedant_cfl(PictureControlSet* pcs, EbPictureBufferDesc* input_pic, ModeDecisionContext* ctx,
                                      uint32_t input_cb_origin_in_index, uint32_t blk_chroma_origin_index,
                                      ModeDecisionCandidateBuffer* cand_bf, uint8_t cb_qindex,
                                      uint64_t cb_full_distortion[DIST_TOTAL][DIST_CALC_TOTAL],
                                      uint64_t cr_full_distortion[DIST_TOTAL][DIST_CALC_TOTAL],
                                      uint64_t* cb_coeff_bits, uint64_t* cr_coeff_bits) {
    (void)pcs; (void)input_pic; (void)ctx; (void)input_cb_origin_in_index; (void)blk_chroma_origin_index;
    (void)cand_bf; (void)cb_qindex; (void)cb_full_distortion; (void)cr_full_distortion; (void)cb_coeff_bits;
    (void)cr_coeff_bits;
    assert(0 && "P3-4 oracle: check_best_indepedant_cfl is gated off");
}
static void tx_initialize_neighbor_arrays(PictureControlSet* pcs, ModeDecisionContext* ctx, bool is_inter) {
    (void)pcs; (void)ctx; (void)is_inter;
    assert(0 && "P3-6 oracle: tx_initialize_neighbor_arrays needs the TXS intra/dc-sign NA surface gated off");
}
// P3-6: the TXS rows are INTER + update_skip_ctx_dc_sign_ctx == 0. In that
// reachable arm tx_reset_neighbor_arrays / tx_update_neighbor_arrays only
// write the dc-sign neighbour arrays, which nothing reads (get_txb_ctx is
// gated off below and every coefficient-rate read passes the zeroed
// luma/cb/cr txb-skip + dc-sign contexts). The two reference bodies are
// therefore folded to write-free no-ops; a row that leaves the folded arm
// fails closed here.
static void tx_reset_neighbor_arrays(PictureControlSet* pcs, ModeDecisionContext* ctx, bool is_inter,
                                     uint8_t tx_depth) {
    (void)pcs; (void)ctx; (void)tx_depth;
    assert(is_inter && "P3-6 oracle: intra TXS (tx_reset_neighbor_arrays) is gated off");
    assert(!ctx->rate_est_ctrls.update_skip_ctx_dc_sign_ctx &&
           "P3-6 oracle: update_skip_ctx_dc_sign_ctx TXS arm is gated off");
}
void tx_update_neighbor_arrays(PictureControlSet* pcs, ModeDecisionContext* ctx, ModeDecisionCandidateBuffer* cand_bf,
                               bool is_inter) {
    (void)pcs; (void)ctx; (void)cand_bf;
    assert(is_inter && "P3-6 oracle: intra TXS (tx_update_neighbor_arrays) is gated off");
    assert(!ctx->rate_est_ctrls.update_skip_ctx_dc_sign_ctx &&
           "P3-6 oracle: update_skip_ctx_dc_sign_ctx TXS arm is gated off");
}
static void av1_intra_luma_prediction(ModeDecisionContext* ctx, PictureControlSet* pcs,
                                      ModeDecisionCandidateBuffer* cand_bf) {
    (void)ctx; (void)pcs; (void)cand_bf;
    assert(0 && "P3-6 oracle: intra TXS sub-TU prediction is gated off");
}
static int32_t svt_aom_satd(const TranLow* coeff, int length) {
    (void)coeff; (void)length;
    assert(0 && "P3-6 oracle: TXT satd early-exit arm is gated off");
    return 0;
}
static void svt_aom_get_qp_based_th_scaling_factors(bool enable, uint32_t* w, uint32_t* d, uint32_t qp) {
    (void)enable; (void)qp;
    assert(0 && "P3-6 oracle: txt satd_th_q_weight arm is gated off");
    *w = 1;
    *d = 1;
}
static void svt_aom_get_recon_pic(PictureControlSet* pcs, EbPictureBufferDesc** recon_buffer, bool hbd) {
    (void)pcs; (void)hbd;
    assert(0 && "P3-4 oracle: bypass_encdec recon_pic branch gated off");
    *recon_buffer = NULL;
}
static void svt_aom_get_txb_ctx(PictureControlSet* pcs, const int32_t plane,
                                NeighborArrayUnit* dc_sign_level_coeff_neighbor_array, uint32_t blk_org_x,
                                uint32_t blk_org_y, const BlockSize plane_bsize, const TxSize tx_size,
                                int16_t* const txb_skip_ctx, int16_t* const dc_sign_ctx) {
    (void)pcs; (void)plane; (void)dc_sign_level_coeff_neighbor_array; (void)blk_org_x; (void)blk_org_y;
    (void)plane_bsize; (void)tx_size; (void)txb_skip_ctx; (void)dc_sign_ctx;
    assert(0 && "P3-4 oracle: svt_aom_get_txb_ctx gated off");
}
static uint64_t svt_spatial_full_distortion_ssim_kernel(uint8_t* input, uint32_t input_offset,
                                                       uint32_t input_stride, uint8_t* recon, int32_t recon_offset,
                                                       uint32_t recon_stride, uint32_t area_width,
                                                       uint32_t area_height, bool hbd, double ac_bias) {
    (void)input; (void)input_offset; (void)input_stride; (void)recon; (void)recon_offset; (void)recon_stride;
    (void)area_width; (void)area_height; (void)hbd; (void)ac_bias;
    assert(0 && "P3-4 oracle: SSIM distortion gated off (tune_ssim_level = 0)");
    return 0;
}
static uint64_t get_svt_psy_full_dist(const void* s, const uint32_t so, const uint32_t sp, const void* r,
                                      const uint32_t ro, const uint32_t rp, const uint32_t w, const uint32_t h,
                                      const uint8_t is_hbd, const double ac_bias) {
    (void)s; (void)so; (void)sp; (void)r; (void)ro; (void)rp; (void)w; (void)h; (void)is_hbd; (void)ac_bias;
    assert(0 && "P3-4 oracle: psy distortion gated off (ac_bias = 0)");
    return 0;
}

// inter_prediction.h:447-459 av1_ref_frame_type: the single-ref arm
// (rf[1] <= INTRA_FRAME -> rf[0]) is what the P3-5 oracle rows exercise
// (single-ref inter winners at pd_pass=1); a compound winner at pd_pass=1 would
// need get_uni_comp_ref_idx and is gated (compound rows run at pd_pass=0).
static INLINE int8_t av1_ref_frame_type(const MvReferenceFrame* const rf) {
    assert(rf[1] <= INTRA_FRAME && "P3-5 oracle: compound ref_frame_type not extracted");
    return (int8_t)rf[0];
}

// ---------------------------------------------------------------------
// P3-9a: the partition-search walls (product_coding_loop.c:10638-:10933).
// The reference bodies update_part_neighs / test_depth are extracted
// verbatim; the heavy callees below are the partition-search fixture hooks
// defined in main_p3rd.c (and mirrored by the replay test):
//   - md_encode_block: deterministic child cost f(blk_idx, shape, mi_row,
//     mi_col, seed) written to ctx->blk_ptr->cost;
//   - sig_deriv_enc_dec_{default,allintra,rtc}: record the arm only (the real
//     config composition is oracled by Section 15);
//   - init_block_data: its partition-observable subset (ctx->blk_org_x/y,
//     ctx->shape, blk_ptr->mds_idx) + record;
//   - get_skip_processing_nsq_block / faster_md_settings_nsq /
//     update_redundant / md_update_all_neighbour_arrays /
//     svt_aom_copy_neighbour_arrays: record-only stubs with a row-controlled
//     return for the redundant gate. The real NSQ skip family is pinned by
//     the A4D S2 tests and wired by P3-9b;
//   - get_blk_geom_mds: the 64-entry geom table is folded to the row's one
//     BlockGeom (test_depth reads blk_geom only through the init/encode
//     hooks).
// ---------------------------------------------------------------------
extern BlockGeom p3rd_part_geom;
extern BlockGeom p3rd_part_node_geom[21];  // P3-9b: per-node geoms (flat tree)
void p3rd_part_reset_params(int arm);
void p3rd_part_init_block(int mi_row, int mi_col, int shape, int blk_idx_mds);
int  p3rd_part_skip_nsq(int shape, int nsi);
void p3rd_part_faster_nsq(int is_child);
int  p3rd_part_update_redundant(int nsi);
void p3rd_part_encode_block(ModeDecisionContext* ctx, int blk_idx, int shape, int mi_row, int mi_col,
                            int node_mds_idx);
void p3rd_part_update_neigh(int shape, int nsi);
void p3rd_part_copy_neigh(int src_idx, int dst_idx, int bsize, int mi_row, int mi_col);

// P3-9b: the extracted skip family / tree bodies are defined in
// svt_p3rd_gen.c (included after this header); declare them for the shims.
static bool update_skip_nsq_based_on_split_rate(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                                const PC_TREE* const pc_tree, const MdScan* const mds);
static bool update_skip_nsq_based_on_sq_recon_dist(ModeDecisionContext* ctx, const PC_TREE* const pc_tree);
static uint8_t update_skip_nsq_shapes(ModeDecisionContext* ctx, const PC_TREE* const pc_tree);
static bool update_skip_nsq_based_on_sq_txs(ModeDecisionContext* ctx, const PC_TREE* const pc_tree);
static bool eval_sub_depth_skip_cond1(ModeDecisionContext* ctx, const PC_TREE* const pc_tree);
static void md_update_all_neighbour_arrays_multiple(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                                    PC_TREE* pc_tree);
static bool test_split_partition(SequenceControlSet* scs, PictureControlSet* pcs, ModeDecisionContext* ctx,
                                 MdScan* mds, PC_TREE* pc_tree, int mi_row, int mi_col);
bool svt_aom_pick_partition(SequenceControlSet* scs, PictureControlSet* pcs, ModeDecisionContext* ctx, MdScan* mds,
                            PC_TREE* pc_tree, int mi_row, int mi_col);

static const BlockGeom* get_blk_geom_mds(const BlockGeom* blk_geom_table, uint32_t bidx_mds) {
    (void)blk_geom_table;
    // P3-9b: the flat tree assigns mds_idx = node * 32; the per-node geom
    // table carries the node's square size (pixel sq_size, utility.c:257).
    // Section 17 rows leave p3rd_part_node_geom zeroed -> fall back to the
    // row's single geom (p3rd_part_geom).
    const uint32_t node = bidx_mds / 32u;
    if (node < 21u && p3rd_part_node_geom[node].bsize != 0) return &p3rd_part_node_geom[node];
    return &p3rd_part_geom;
}
static void svt_aom_sig_deriv_enc_dec_default(PictureControlSet* pcs, ModeDecisionContext* ctx) {
    (void)pcs; (void)ctx;
    p3rd_part_reset_params(0);
}
static void svt_aom_sig_deriv_enc_dec_allintra(PictureControlSet* pcs, ModeDecisionContext* ctx) {
    (void)pcs; (void)ctx;
    p3rd_part_reset_params(1);
}
static void svt_aom_sig_deriv_enc_dec_rtc(PictureControlSet* pcs, ModeDecisionContext* ctx) {
    (void)pcs; (void)ctx;
    p3rd_part_reset_params(2);
}
static void init_block_data(PictureControlSet* pcs, ModeDecisionContext* ctx, const int mi_row, const int mi_col,
                            const Part shape, const uint32_t blk_idx_mds) {
    (void)pcs;
    ctx->blk_org_x = (uint16_t)(mi_col << MI_SIZE_LOG2);
    ctx->blk_org_y = (uint16_t)(mi_row << MI_SIZE_LOG2);
    ctx->shape = (uint8_t)shape;
    if (ctx->blk_ptr) ctx->blk_ptr->mds_idx = (uint16_t)blk_idx_mds;
    p3rd_part_init_block(mi_row, mi_col, (int)shape, (int)blk_idx_mds);
}
// P3-9b: get_skip_processing_nsq_block (:10279-10295) is the four-arm
// wrapper over the extracted helpers; the shim records the call (the
// Section 17/18 call-digest tag 3) and then runs the real arms. Section 17
// rows keep sq_weight = ~0 and all other controls 0, so the real arms return
// false exactly like the P3-9a record-only stub did; Section 18 rows enable
// the controls.
static bool get_skip_processing_nsq_block(PictureControlSet* pcs, ModeDecisionContext* ctx,
                                          const PC_TREE* const pc_tree, const MdScan* const mds) {
    p3rd_part_skip_nsq((int)ctx->shape, 0);
    if (update_skip_nsq_based_on_split_rate(pcs, ctx, pc_tree, mds)) return true;
    if (update_skip_nsq_based_on_sq_txs(ctx, pc_tree)) return true;
    if (update_skip_nsq_based_on_sq_recon_dist(ctx, pc_tree)) return true;
    if (update_skip_nsq_shapes(ctx, pc_tree)) return true;
    return false;
}
static void faster_md_settings_nsq(PictureControlSet* pcs, ModeDecisionContext* ctx, const PC_TREE* const pc_tree,
                                   const bool is_child) {
    (void)pcs; (void)ctx; (void)pc_tree;
    p3rd_part_faster_nsq(is_child ? 1 : 0);
}
static bool update_redundant(PictureControlSet* pcs, ModeDecisionContext* ctx, PC_TREE* pc_tree, const int nsi) {
    (void)pcs; (void)ctx; (void)pc_tree;
    return p3rd_part_update_redundant(nsi) != 0;
}
static void md_encode_block(PictureControlSet* pcs, ModeDecisionContext* ctx, const PC_TREE* const pc_tree,
                            const MdScan* const mds, EbPictureBufferDesc* input_pic) {
    (void)pcs; (void)pc_tree; (void)input_pic;
    const int      mi_row  = (int)(ctx->blk_org_y >> MI_SIZE_LOG2);
    const int      mi_col  = (int)(ctx->blk_org_x >> MI_SIZE_LOG2);
    const int      shape   = (int)ctx->shape;
    const uint32_t blk_idx = (uint32_t)(ctx->blk_ptr - ctx->md_blk_arr_nsq);
    p3rd_part_encode_block(ctx, (int)blk_idx, shape, mi_row, mi_col, (int)mds->mds_idx);
}
static void md_update_all_neighbour_arrays(PictureControlSet* pcs, ModeDecisionContext* ctx, PC_TREE* pc_tree,
                                           Part shape, int nsi) {
    (void)pcs; (void)ctx; (void)pc_tree;
    p3rd_part_update_neigh((int)shape, nsi);
}
static void svt_aom_copy_neighbour_arrays(PictureControlSet* pcs, ModeDecisionContext* ctx, uint32_t src_idx,
                                          uint32_t dst_idx, const BlockSize bsize, const int mi_row,
                                          const int mi_col) {
    (void)pcs; (void)ctx;
    p3rd_part_copy_neigh((int)src_idx, (int)dst_idx, (int)bsize, mi_row, mi_col);
}

#endif  // SVTD_P3RD_SHIMS_H
