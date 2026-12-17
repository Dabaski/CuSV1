// tools/golden_gen/rdo_shims.h
// Plumbing-only shims for the verbatim SVT extracts in svt_rdo_gen.c (the
// G2 RDO-golden world: md_rate_estimation.c + enc_mode_config.c). Every
// shim cites its SVT header. No arithmetic beyond what the cited SVT text
// itself carries; all structs are the MINIMAL field sets the extracted
// function bodies touch, with VERBATIM reference field names so the
// extracted bodies compile unmodified.
#ifndef SVTD_RDO_SHIMS_H
#define SVTD_RDO_SHIMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>

// SVT macros (EbConfigMacros / definitions.h), same treatment as shims.h.
#define INLINE inline
#define AOM_FORCE_INLINE inline
#define AOM_INLINE inline          // block_structures.h / inter_prediction.h inline style
#define NOINLINE
#define ATTRIBUTE_PACKED
#define UNUSED(x) ((void)(x))
#ifdef _MSC_VER
#include <intrin.h>  // _BitScanReverse for the extracted get_msb MSVC branch (definitions.h:605)
#endif
#define av1_zero(dest) memset(&(dest), 0, sizeof(dest))    // definitions.h:1634
#define COMPOUND_TYPE CompoundType                         // definitions.h:1263
#define ABS(x) (((x) < 0) ? -(x) : (x))                    // aom_dsp/aom_dsp_common.h ABS
#define MV_COST_WEIGHT 108                                 // rd_cost.c:26
#define RDDIV_BITS 7                                       // rd_cost.h:34
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))  // definitions.h:457
#define RDCOST(RM, R, D)                                                         \
    (ROUND_POWER_OF_TWO(((int64_t)(R)) * ((int64_t)(RM)), AV1_PROB_COST_SHIFT) + \
     ((int64_t)(D) * ((int64_t)1 << RDDIV_BITS)))  // rd_cost.h:36-38
#define CLIP3(min_val, max_val, a) (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))  // utility.h:101
#define SQR(x) ((x) * (x))                         // utility.h:107
#define DECLARE_ALIGNED(n, t, v) t v               // memalign/alignment is not consumed by the G2 bodies
// P2-12c2: constants the extracted DIFFWTD mask_type pick reads:
// MAX_SB_SIZE / MAX_SB_SQUARE (definitions.h:338-340; temp_mask bound),
// AOM_BLEND_A64_* (definitions.h:1247-1248), DIFF_FACTOR_LOG2 / DIFF_FACTOR
// (definitions.h:1252-1253), WEDGE_WEIGHT_BITS (definitions.h:1260),
// MAX_MASK_VALUE (inter_prediction.c:2438), and the RTCD pointer name
// svt_av1_wedge_sse_from_residuals (common_dsp_rtcd.h:228) resolved to its C
// body. Values verbatim from the pinned reference.
#define MAX_SB_SIZE 128
#define MAX_SB_SQUARE (MAX_SB_SIZE * MAX_SB_SIZE)
#define AOM_BLEND_A64_ROUND_BITS 6
#define AOM_BLEND_A64_MAX_ALPHA (1 << AOM_BLEND_A64_ROUND_BITS)
#define DIFF_FACTOR_LOG2 4
#define DIFF_FACTOR (1 << DIFF_FACTOR_LOG2)
#define WEDGE_WEIGHT_BITS 6
#define MAX_MASK_VALUE (1 << WEDGE_WEIGHT_BITS)
#define svt_av1_wedge_sse_from_residuals svt_av1_wedge_sse_from_residuals_c
// common_dsp_rtcd.h:224/:226 RTCD pointers resolved to their C bodies.
#define svt_av1_build_compound_diffwtd_mask svt_av1_build_compound_diffwtd_mask_c
#define svt_av1_build_compound_diffwtd_mask_highbd svt_av1_build_compound_diffwtd_mask_highbd_c
#define MV_IN_USE_BITS 14                          // cabac_context_model.h:197
#define MV_UPP (1 << MV_IN_USE_BITS)               // cabac_context_model.h:198
#define MV_LOW (-(1 << MV_IN_USE_BITS))            // cabac_context_model.h:199
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))            // definitions.h:1001
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))            // definitions.h:1002
#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))               // utility.h MAX
#endif
#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))               // utility.h MIN
#endif
#define AOM_FORCE_INLINE_DEAD AOM_FORCE_INLINE

// ---------------------------------------------------------------------
// Entropy probability plumbing.
// CDF_SIZE(x) = (x) + 1 (cabac_context_model.h:38); AomCdfProb
// (cabac_context_model.h:31); CDF_PROB_BITS/CDF_PROB_TOP/AOM_ICDF
// (cabac_context_model.h:39-41); EC_MIN_PROB (bitstream_unit.h:87-88).
// ---------------------------------------------------------------------
#define CDF_PROB_BITS 15
#define CDF_PROB_TOP (1 << CDF_PROB_BITS)
#define AOM_ICDF(x) (CDF_PROB_TOP - (x))
#define CDF_SIZE(x) ((x) + 1)
// cabac_context_model.h:50-65 (the default-table initializers; A5E/P2-10).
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
typedef uint16_t AomCdfProb;
// EC_MIN_PROB + OD_BITRES come from bitstream_unit.h:87-88/:85 via the
// entropy headers; av1_cost_symbol needs only EC_MIN_PROB = 4.
#define EC_MIN_PROB 4
// md_rate_estimation.h:29-31, verbatim.
#define AV1_PROB_COST_SHIFT 9
#define av1_cost_literal(n) ((n) * (1 << AV1_PROB_COST_SHIFT))

// ---------------------------------------------------------------------
// The single-coder CONFIG values. The generator builds with neither
// RTC_BUILD nor MINIMAL_BUILD (see extract_rdo.ps1 header note), so the
// non-RTC defaults apply (EbConfigMacros.h:166-230): the FI/palette/
// restoration forks below are LIVE at 1 and the runtime guard parameters
// pass through unchanged. P2-6: the four inter forks are now ALSO at 1
// (their pinned non-RTC values, EbConfigMacros.h:166-230) - the inter
// arm of svt_aom_estimate_syntax_rate (md_rate_estimation.c:270-363) is
// live for every non-I slice (md_config_process.c:318-319 passes
// is_i_slice = (slice_type == I_SLICE)); the generator drives
// is_i_slice = false in its appended sr_inter rows. The wedge gate
// get_interinter_wedge_bits (:24-27) pulls svt_aom_get_wedge_params_bits,
// which the shim below backs with the wedge_params_lookup bits column
// (inter_prediction.c:2001-2024) - the codebook/masks web is not needed.
// The svt_aom_is_interintra_allowed_* helpers keep threading the
// build-time CONFIG_ENABLE_INTER_INTRA through the
// svtd_inter_intra_enabled shim global (the get_filt_type substitution
// precedent, flagged inline in svt_rdo_gen.c); the golden drives it at
// the pinned-build value 1.
// ---------------------------------------------------------------------
#define CONFIG_ENABLE_FILTER_INTRA 1   // EbConfigMacros.h:203 (non-RTC default)
#define CONFIG_ENABLE_PALETTE 1        // EbConfigMacros.h:211 (non-RTC default)
#define CONFIG_ENABLE_RESTORATION 1    // EbConfigMacros.h:179 (non-RTC default)
#define CONFIG_ENABLE_INTER_INTRA 1    // EbConfigMacros.h:191 (non-RTC default)
#define CONFIG_ENABLE_INTER_COMPOUND 1 // EbConfigMacros.h:187 (non-RTC default)
#define CONFIG_ENABLE_OBMC 1           // EbConfigMacros.h:167 (non-RTC default)
#define CONFIG_ENABLE_WARP 1           // EbConfigMacros.h:226 (non-RTC default)
#define CONFIG_ENABLE_GLOBAL_MOTION 1  // EbConfigMacros.h:183 (non-RTC default)
#define CONFIG_ENABLE_INTRA_BC 1       // EbConfigMacros.h:214 (non-RTC default)

// P2-8: the G2 8-bit cells are built with HIGH_BIT_DEPTH compiled out (the
// reference's non-RTC default is 1; the extracted 8-bit runtime arms are
// identical and the hbd rows are P4). Named deviation, mirrored in
// extract_rdo.ps1. SVT_EFFECTIVE_* fold to the 8-bit constant exactly as the
// reference's own #else arm (EbConfigMacros.h:301-305) does.
#define CONFIG_ENABLE_HIGH_BIT_DEPTH 0
#define SVT_EFFECTIVE_BIT_DEPTH(bit_depth) (0 ? (bit_depth) : EB_EIGHT_BIT)
#define SVT_EFFECTIVE_IS_16BIT_PIPELINE(v) (0 ? (v) : 0)
#define SVT_EFFECTIVE_HBD_MD(v)            (0 ? (v) : 0)
#define QINDEX_RANGE 256               // definitions.h:1643 (MAXQ - MINQ + 1)

// P2-8: the rtcd function pointer svt_aom_sse (common_dsp_rtcd.h) resolves to
// the extracted C body svt_aom_sse_c (enc_inter_prediction.c:615-627); the
// golden's 8-bit cells use the C reference only.
#define svt_aom_sse svt_aom_sse_c

// P2-9: the C reference bodies behind the psi/full-dist rtcd pointers
// (C_DEFAULT/picture_operators_c.c, common_dsp_rtcd.c, Codec/pic_operators.c).
#define svt_aom_satd svt_aom_satd_c
#define svt_aom_hadamard_4x4 svt_aom_hadamard_4x4_c
#define svt_aom_hadamard_8x8 svt_aom_hadamard_8x8_c
#define svt_spatial_full_distortion_kernel svt_spatial_full_distortion_kernel_c
#define svt_full_distortion_kernel16_bits svt_full_distortion_kernel16_bits_c
#define MAX_PLANES 3
typedef int32_t TranLow;

// The threaded CONFIG_ENABLE_INTER_INTRA shim (svt_rdo_gen.c substitution;
// defined in main_rdo.c).
extern int svtd_inter_intra_enabled;

// ---------------------------------------------------------------------
// Enums, verbatim orders.
// ---------------------------------------------------------------------

// BlockSize (definitions.h:883-905, verbatim order).
typedef enum {
    BLOCK_4X4, BLOCK_4X8, BLOCK_8X4, BLOCK_8X8, BLOCK_8X16, BLOCK_16X8,
    BLOCK_16X16, BLOCK_16X32, BLOCK_32X16, BLOCK_32X32, BLOCK_32X64,
    BLOCK_64X32, BLOCK_64X64, BLOCK_64X128, BLOCK_128X64, BLOCK_128X128,
    BLOCK_4X16, BLOCK_16X4, BLOCK_8X32, BLOCK_32X8, BLOCK_16X64, BLOCK_64X16,
    BLOCK_SIZES_ALL,
    BLOCK_SIZES   = BLOCK_4X16,
    BLOCK_INVALID = 255,
    BLOCK_LARGEST = (BLOCK_SIZES - 1),
} BlockSize;

// EbBitDepth (EbSvtAv1Formats.h:102-104) + MD_BIT_DEPTH_MODE
// (definitions.h:1855-1860), verbatim ordinals.
typedef enum { EB_EIGHT_BIT = 8, EB_TEN_BIT = 10, EB_TWELVE_BIT = 12 } EbBitDepth;
enum { EB_8_BIT_MD = 0, EB_10_BIT_MD = 1, EB_DUAL_BIT_MD = 2 };

// PredictionMode (definitions.h:1167-1206, verbatim order; INTRA_MODES =
// PAETH_PRED + 1 = 13; the single-inter block NEARESTMV..NEWMV = 13..16;
// the compound block NEAREST_NEARESTMV..NEW_NEWMV = 17..24).
typedef enum {
    DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED,
    D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED,
    NEARESTMV, NEARMV, GLOBALMV, NEWMV,
    NEAREST_NEARESTMV, NEAR_NEARMV, NEAREST_NEWMV, NEW_NEARESTMV, NEAR_NEWMV,
    NEW_NEARMV, GLOBAL_GLOBALMV, NEW_NEWMV,
    MB_MODE_COUNT,
    INTRA_MODES = PAETH_PRED + 1,
    SINGLE_INTER_MODE_START = NEARESTMV,   // definitions.h:1198
    SINGLE_INTER_MODE_END = NEAREST_NEARESTMV,  // definitions.h:1199
} PredictionMode;

// PartitionType (definitions.h:911-925, verbatim order).
typedef enum {
    PARTITION_NONE, PARTITION_HORZ, PARTITION_VERT, PARTITION_SPLIT,
    PARTITION_HORZ_A, PARTITION_HORZ_B, PARTITION_VERT_A, PARTITION_VERT_B,
    PARTITION_HORZ_4, PARTITION_VERT_4, EXT_PARTITION_TYPES,
    PARTITION_TYPES = PARTITION_SPLIT + 1,
} PartitionType;
#define PARTITION_CONTEXTS 20  // definitions.h:943 (PARTITION_BLOCK_SIZES * PARTITION_PLOFFSET, :943-944)

// MvReferenceFrame (definitions.h:1357-1385, verbatim order).
enum {
    NONE_FRAME = -1,
    INTRA_FRAME,
    LAST_FRAME,
    LAST2_FRAME,
    LAST3_FRAME,
    GOLDEN_FRAME,
    BWDREF_FRAME,
    ALTREF2_FRAME,
    ALTREF_FRAME,
    FWD_REFS = GOLDEN_FRAME - LAST_FRAME + 1,        // = 4
    BWD_REFS = ALTREF_FRAME - BWDREF_FRAME + 1,      // = 3
    SINGLE_REFS = FWD_REFS + BWD_REFS,               // = 7 (definitions.h:1385)
};
typedef int MvReferenceFrame;

// TxSize square-prefix (definitions.h:951-983; the rate tables index the
// square column only). TX_SIZES = 4 (definitions.h:975, TX_SIZES = TX_4X8,
// the 5th enumerator = 4).
enum { TX_4X4 = 0, TX_8X8 = 1, TX_16X16 = 2, TX_32X32 = 3, TX_64X64 = 4, TX_SIZES = 4 };

// TxSetType (definitions.h:1071-1085, verbatim order; consumed by the
// extracted av1_ext_tx_set_idx_to_type + av1_ext_tx_inv arrays).
typedef enum {
    EXT_TX_SET_DCTONLY,
    EXT_TX_SET_DCT_IDTX,
    EXT_TX_SET_DTT4_IDTX,
    EXT_TX_SET_DTT4_IDTX_1DDCT,
    EXT_TX_SET_DTT9_IDTX_1DDCT,
    EXT_TX_SET_ALL16,
    EXT_TX_SET_TYPES,
} TxSetType;

// MvClassType (cabac_context_model.h:173-185, verbatim order).
typedef enum {
    MV_CLASS_0, MV_CLASS_1, MV_CLASS_2, MV_CLASS_3, MV_CLASS_4, MV_CLASS_5,
    MV_CLASS_6, MV_CLASS_7, MV_CLASS_8, MV_CLASS_9, MV_CLASS_10,
} MvClassType;

// MvSubpelPrecision (cabac_context_model.h:219-223, verbatim order).
enum {
    MV_SUBPEL_NONE = -1,
    MV_SUBPEL_LOW_PRECISION = 0,
    MV_SUBPEL_HIGH_PRECISION,
};
typedef int MvSubpelPrecision;

// MV plumbing (cabac_context_model.h:149-195, verbatim).
#define MV_JOINTS 4
#define MV_CLASSES 11
#define CLASS0_BITS 1
#define CLASS0_SIZE (1 << CLASS0_BITS)
#define MV_OFFSET_BITS (MV_CLASSES + CLASS0_BITS - 2)
#define MV_FP_SIZE 4
#define MV_MAX_BITS (MV_CLASSES + CLASS0_BITS + 2)
#define MV_MAX ((1 << MV_MAX_BITS) - 1)
#define MV_VALS ((MV_MAX << 1) + 1)

// NmvComponent (cabac_context_model.h:201-210, verbatim layout).
typedef struct NmvComponent {
    AomCdfProb classes_cdf[CDF_SIZE(MV_CLASSES)];
    AomCdfProb class0_fp_cdf[CLASS0_SIZE][CDF_SIZE(MV_FP_SIZE)];
    AomCdfProb fp_cdf[CDF_SIZE(MV_FP_SIZE)];
    AomCdfProb sign_cdf[CDF_SIZE(2)];
    AomCdfProb class0_hp_cdf[CDF_SIZE(2)];
    AomCdfProb hp_cdf[CDF_SIZE(2)];
    AomCdfProb class0_cdf[CDF_SIZE(CLASS0_SIZE)];
    AomCdfProb bits_cdf[MV_OFFSET_BITS][CDF_SIZE(2)];
} NmvComponent;

// NmvContext (cabac_context_model.h:212-215, verbatim layout).
typedef struct NmvContext {
    AomCdfProb joints_cdf[CDF_SIZE(MV_JOINTS)];
    NmvComponent comps[2];
} NmvContext;

// Token-chain constants (cabac_context_model.h:109-129, verbatim).
#define TXB_SKIP_CONTEXTS 13
#define EOB_COEF_CONTEXTS 9
#define SIG_COEF_CONTEXTS_2D 26
#define SIG_COEF_CONTEXTS_1D 16
#define SIG_COEF_CONTEXTS_EOB 4
#define SIG_COEF_CONTEXTS (SIG_COEF_CONTEXTS_2D + SIG_COEF_CONTEXTS_1D)
#define DC_SIGN_CONTEXTS 3
#define LEVEL_CONTEXTS 21
#define BR_CDF_SIZE (4)
#define COEFF_BASE_RANGE (4 * (BR_CDF_SIZE - 1))
typedef enum { PLANE_TYPE_Y, PLANE_TYPE_UV, PLANE_TYPES } PlaneType;

// Syntax-surface constants (verbatim; cabac_context_model.h:226-262 +
// definitions.h:328/:1117-1135/:1102-1104/:1225/:1295-1306/:1313/:1346-
// :1353/:1426).
#define KF_MODE_CONTEXTS 5
#define BlockSize_GROUPS 4
#define SWITCHABLE_FILTERS 3                 // definitions.h:824
#define SWITCHABLE_FILTER_CONTEXTS ((SWITCHABLE_FILTERS + 1) * 4)  // definitions.h:328
#define CFL_ALPHABET_SIZE 16                 // definitions.h:1113
#define CFL_PRED_U 0                         // definitions.h:1117
#define CFL_PRED_V 1
#define CFL_PRED_PLANES 2                    // definitions.h:1117 enum
#define CFL_SIGNS 3                          // definitions.h:1119
#define CFL_JOINT_SIGNS (CFL_SIGNS * CFL_SIGNS - 1)  // definitions.h:1124
#define CFL_SIGN_U(js) ((((js) + 1) * 11) >> 5)      // definitions.h:1126
#define CFL_SIGN_V(js) (((js) + 1) - CFL_SIGNS * CFL_SIGN_U(js))  // definitions.h:1128
#define CFL_SIGN_ZERO 0                      // definitions.h:1119 enum order
#define CFL_CONTEXT_U(js) (((js) + 1) - CFL_SIGNS)  // definitions.h:1133
#define CFL_CONTEXT_V(js) (CFL_SIGN_V(js) * CFL_SIGNS + CFL_SIGN_U(js) - CFL_SIGNS)  // definitions.h:1135
#define CFL_ALPHA_CONTEXTS (CFL_JOINT_SIGNS + 1 - CFL_SIGNS)  // definitions.h:1132
#define CFL_ALLOWED_TYPES 2                  // definitions.h:1121 enum
#define MAX_TX_CATS (TX_SIZES - 1)           // definitions.h:407 (TX_SIZE_CTX_MIN = TX_4X4 + 1 = 1)
#define TX_SIZE_CONTEXTS 3                   // cabac_context_model.h:229
#define MAX_TX_DEPTH 2                       // definitions.h:408
#define TXFM_PARTITION_CONTEXTS ((TX_SIZES - TX_8X8) * 6 - 3)  // definitions.h:1353 = 15
#define EXT_TX_SIZES 4                       // definitions.h:1102
#define EXT_TX_SETS_INTER 4                  // definitions.h:1103
#define EXT_TX_SETS_INTRA 3                  // definitions.h:1104
#define TX_TYPES 16                          // definitions.h:1046 (the 16-type list)
#define UV_INTRA_MODES 14                    // definitions.h:1225 (13 UV modes + UV_CFL_PRED)
#define FILTER_INTRA_MODES 5                 // definitions.h:1301 enum
#define PALETTE_SIZES 7                      // definitions.h:1137-1147
#define PALETTE_COLOR_INDEX_CONTEXTS 5       // cabac_context_model.h:238
#define PALETTE_Y_MODE_CONTEXTS 3            // cabac_context_model.h:246
#define PALETTE_UV_MODE_CONTEXTS 2           // cabac_context_model.h:252
#define PALETTE_COLORS 8                     // definitions.h:1146
#define PALATTE_BSIZE_CTXS 7                 // cabac_context_model.h:260 (sic, reference spelling)
#define DIRECTIONAL_MODES 8                  // definitions.h:1305
#define MAX_ANGLE_DELTA 3                    // definitions.h:1306
#define SKIP_CONTEXTS 3                      // definitions.h:1313
#define SKIP_MODE_CONTEXTS 3                 // definitions.h:1314
#define INTRA_INTER_CONTEXTS 4               // definitions.h:1346
// The !is_i_slice block's compile-only families (never executed; the
// struct fields + dims below exist only so the extracted body compiles
// under the CONFIG choices above).
#define NEWMV_MODE_CONTEXTS 6                // definitions.h:1319
#define GLOBALMV_MODE_CONTEXTS 2             // definitions.h:1320
#define REFMV_MODE_CONTEXTS 6                // definitions.h:1321
#define DRL_MODE_CONTEXTS 3                  // definitions.h:1322
#define REF_CONTEXTS 3                       // definitions.h:1348
#define COMP_INTER_CONTEXTS 5                // definitions.h:1347
#define COMP_REF_TYPE_CONTEXTS 5             // definitions.h:1350
#define UNI_COMP_REF_CONTEXTS 3              // definitions.h:1351
// P2-12c: reference definitions.h:1409: UNIDIR_COMP_REFS =
// BWDREF_ALTREF_FRAMES + 1 = 4 (the oracle inherited the port's wrong 2,
// which made the extracted default_uni_comp_ref_cdf 3-column initializer not
// compile and aliased the [1]/[2] rate reads into comp_ref_fac_bits).
#define UNIDIR_COMP_REFS 4                   // definitions.h:1409 (BWDREF_ALTREF_FRAMES + 1)
#define COMP_INDEX_CONTEXTS 6                // definitions.h:1316
#define COMP_GROUP_IDX_CONTEXTS 6            // definitions.h:1317
#define INTER_MODE_CONTEXTS 8                // definitions.h:1332
#define INTER_COMPOUND_MODES (1 + NEW_NEWMV - NEAREST_NEARESTMV)  // definitions.h:1311 = 8
#define MASKED_COMPOUND_TYPES 2              // definitions.h:1244
#define MOTION_MODES 3                       // definitions.h:1233 enum
#define INTERINTRA_MODES 4                   // definitions.h:1236 enum
#define RESTORE_SWITCHABLE_TYPES 3           // definitions.h:1426 enum

// svt_log2f_safe (definitions.h:591): defined as get_msb(x | 1); get_msb
// is extracted verbatim into svt_rdo_gen.c.
#define svt_log2f_safe(x) get_msb((x) | 1)

// MdStage / MdStagingMode (definitions.h:775-782, verbatim ordinals).
typedef enum { MD_STAGE_0, MD_STAGE_1, MD_STAGE_2, MD_STAGE_3, MD_STAGE_TOTAL, INVALID_MD_STAGE } MdStage;
typedef enum { MD_STAGING_MODE_0, MD_STAGING_MODE_1, MD_STAGING_MODE_2 } MdStagingMode;
#define NICS_SCALING_LEVELS 16               // definitions.h:789

// Pd1Level head (definitions.h:752-757, verbatim ordinals; only the
// REGULAR_PD1 comparison is consumed by set_cand_reduction_ctrls).
typedef enum {
    REGULAR_PD1 = -1,
    LPD1_LVL_0 = 0,
    LPD1_LVL_1 = 1,
    LPD1_LVL_2 = 2,
    LPD1_LVL_3 = 3,
    LPD1_LVL_4 = 4,
} Pd1Level;

// EncMode (EbSvtAv1Enc.h:44-61, verbatim order).
typedef enum {
    ENC_MR = -1,
    ENC_M0 = 0, ENC_M1, ENC_M2, ENC_M3, ENC_M4, ENC_M5, ENC_M6, ENC_M7,
    ENC_M8, ENC_M9, ENC_M10, ENC_M11, ENC_M12, ENC_M13,
    MAX_ENC_PRESET = ENC_M13,
} EncMode;

// ResolutionRange (definitions.h:1808-1817, verbatim order).
typedef enum {
    INPUT_SIZE_240p_RANGE = 0,
    INPUT_SIZE_360p_RANGE = 1,
    INPUT_SIZE_480p_RANGE = 2,
    INPUT_SIZE_720p_RANGE = 3,
    INPUT_SIZE_1080p_RANGE = 4,
    INPUT_SIZE_4K_RANGE = 5,
    INPUT_SIZE_8K_RANGE = 6,
    INPUT_SIZE_COUNT = 7,
} ResolutionRange;

// InputCoeffLvl (definitions.h:262-267, verbatim order).
typedef enum { VLOW_LVL = 0, LOW_LVL = 1, NORMAL_LVL = 2, HIGH_LVL = 3, INPUT_COEFF_LVLS } InputCoeffLvl;

// SvtAv1FrameUpdateType head (EbSvtAv1Enc.h:181-190, verbatim order;
// frame_is_leaf (enc_mode_config.h:113-116) compares against
// SVT_AV1_LF_UPDATE only).
typedef enum {
    SVT_AV1_KF_UPDATE,
    SVT_AV1_LF_UPDATE,
    SVT_AV1_GF_UPDATE,
    SVT_AV1_ARF_UPDATE,
    SVT_AV1_OVERLAY_UPDATE,
    SVT_AV1_INTNL_OVERLAY_UPDATE,
    SVT_AV1_INTNL_ARF_UPDATE,
    SVT_AV1_FRAME_UPDATE_TYPES
} SvtAv1FrameUpdateType;

#define MAX_QP_VALUE 63                      // definitions.h:1646

// ---------------------------------------------------------------------
// P2-7: the inter-reference pred-context / fast-cost carrier shims.
// Every enum order, macro value, field name and helper body below is the
// reference's (cited per line in the extraction script). The structs are
// the MINIMAL field sets the extracted entropy_coding.c / rd_cost.c /
// product_coding_loop.c bodies touch.
// ---------------------------------------------------------------------

// Reference-frame set plumbing (definitions.h:1376-1419).
#define REFS_PER_FRAME 7              // definitions.h:1389
#define TOTAL_REFS_PER_FRAME 8        // definitions.h:1377 (INTRA_FRAME..ALTREF_FRAME)
#define INTER_REFS_PER_FRAME 7        // definitions.h:1390
#define REF_FRAMES 8                  // definitions.h:1384
#define FWD_RF_OFFSET(ref) ((ref) - LAST_FRAME)    // definitions.h:1393
#define BWD_RF_OFFSET(ref) ((ref) - BWDREF_FRAME)  // definitions.h:1394
#define TOTAL_UNIDIR_COMP_REFS 9      // definitions.h:1367
#define TOTAL_COMP_REFS 21            // definitions.h:1382 = FWD_REFS * BWD_REFS + 9
#define MODE_CTX_REF_FRAMES 29        // definitions.h:1419 = TOTAL_REFS_PER_FRAME + TOTAL_COMP_REFS
#define COMP_NEWMV_CTXS 5             // definitions.h:1331
#define MAX_REF_MV_STACK_SIZE 8       // definitions.h:1343
#define REF_CAT_LEVEL 640             // definitions.h:1344
// RefList (definitions.h:1879-1885).
typedef enum { REF_LIST_0 = 0, REF_LIST_1 = 1, TOTAL_NUM_OF_REF_LISTS = 2, INVALID_LIST = 0xFF } RefList;

// MotionMode (definitions.h:1229-1234; MOTION_MODES = 3 is the macro above).
typedef enum { SIMPLE_TRANSLATION = 0, OBMC_CAUSAL, WARPED_CAUSAL } MotionMode;
// InterIntraMode (definitions.h:1236; INTERINTRA_MODES = 4 is the macro above).
typedef enum { II_DC_PRED = 0, II_V_PRED, II_H_PRED, II_SMOOTH_PRED } InterIntraMode;
// CompoundType (definitions.h:1238-1245; MASKED_COMPOUND_TYPES = 2 is above).
typedef enum { COMPOUND_AVERAGE, COMPOUND_DISTWTD, COMPOUND_WEDGE, COMPOUND_DIFFWTD, COMPOUND_TYPES } CompoundType;
// TransformationType (definitions.h:1740-1747).
typedef enum { IDENTITY = 0, TRANSLATION, ROTZOOM, AFFINE } TransformationType;
// InterpFilter (definitions.h:818-827; SWITCHABLE_FILTERS = 3 above).
typedef enum { EIGHTTAP_REGULAR = 0, EIGHTTAP_SMOOTH, MULTITAP_SHARP, BILINEAR, INTERP_FILTERS_ALL } InterpFilter;
#define SWITCHABLE (SWITCHABLE_FILTERS + 1)  // definitions.h:826
#define INTER_FILTER_COMP_OFFSET (SWITCHABLE_FILTERS + 1)  // filter.h:77
#define INTER_FILTER_DIR_OFFSET ((SWITCHABLE_FILTERS + 1) * 2)  // filter.h:78
typedef uint32_t InterpFilters;  // filter.h:58

// DIFFWTD_MASK_TYPE (definitions.h:1270-1274) + InterInterCompoundData
// (definitions.h:1277-1293), verbatim layout.
typedef enum { DIFFWTD_38 = 0, DIFFWTD_38_INV, DIFFWTD_MASK_TYPES } DIFFWTD_MASK_TYPE;
typedef struct {
    CompoundType       type;
    uint8_t            wedge_index;
    uint8_t            wedge_sign;
    DIFFWTD_MASK_TYPE  mask_type;
} InterInterCompoundData;

// ReferenceMode (definitions.h:1472-1477).
typedef enum { SINGLE_REFERENCE = 0, COMPOUND_REFERENCE = 1, REFERENCE_MODE_SELECT = 2, REFERENCE_MODES = 3 } ReferenceMode;
// CompReferenceType (definitions.h:1105-1109).
typedef enum { UNIDIR_COMP_REFERENCE = 0, BIDIR_COMP_REFERENCE = 1, COMP_REFERENCE_TYPES = 2 } CompReferenceType;

// MvJointType (cabac_context_model.h:155-160).
typedef enum MvJointType { MV_JOINT_ZERO = 0, MV_JOINT_HNZVZ, MV_JOINT_HZVNZ, MV_JOINT_HNZVNZ } MvJointType;

// Mode-context bit packing (definitions.h:1324-1326; the CONTEXTS counts
// are the RDO-table dimensions defined further below).
#define GLOBALMV_OFFSET 3
#define REFMV_OFFSET 4
#define NEWMV_CTX_MASK ((1 << GLOBALMV_OFFSET) - 1)
#define GLOBALMV_CTX_MASK ((1 << (REFMV_OFFSET - GLOBALMV_OFFSET)) - 1)
#define REFMV_CTX_MASK ((1 << (8 - REFMV_OFFSET)) - 1)
#define INTER_COMPOUND_OFFSET(mode) ((uint8_t)((mode) - NEAREST_NEARESTMV))  // cabac_context_model.h:232

// IfsLevel (definitions.h:856-863) + InterpolationSearchCtrls (md_process.h:660-665).
typedef enum IfsLevel { IFS_OFF = 0, IFS_MDS0, IFS_MDS1, IFS_MDS2, IFS_MDS3 } IfsLevel;
typedef struct InterpolationSearchCtrls {
    IfsLevel level;
} InterpolationSearchCtrls;

// SkipModeInfo (av1_structs.h:402-416): the skip_mode_flag the fast cost reads.
typedef struct SkipModeInfo {
    int skip_mode_allowed;
    int skip_mode_flag;
    int ref_frame_idx_0;
    int ref_frame_idx_1;
} SkipModeInfo;

// OrderHintInfo (av1_structs.h:79-96) + SeqHeader tail fields the context
// family reads (av1_structs.h:215/:220/:231/:234).
typedef struct OrderHintInfo {
    uint8_t enable_order_hint;
    uint8_t enable_jnt_comp;
    uint8_t enable_ref_frame_mvs;
    uint8_t order_hint_bits;
} OrderHintInfo;
typedef struct SeqHeader {
    OrderHintInfo order_hint_info;
    uint8_t       enable_interintra_compound;
    uint8_t       enable_masked_compound;
    uint8_t       enable_dual_filter;
} SeqHeader;

// WarpedMotionParams (definitions.h:1755-1760), verbatim layout.
typedef struct WarpedMotionParams {
    TransformationType wmtype;
    int32_t            wmmat[6];
    int16_t            alpha, beta, gamma, delta;
    int8_t             invalid;
} WarpedMotionParams;

// Mv (mv.h:42-49, verbatim layout: the anonymous union arm the extracted
// svt_av1_mv_bit_cost initializer `Mv temp_diff = {{x, y}}` needs).
#pragma warning(push)
#pragma warning(disable : 4201)
typedef union Mv {
    struct {
        int16_t x;
        int16_t y;
    };
    uint32_t as_int;
} Mv;
#pragma warning(pop)

// CandidateMv (mv.h:51-55, verbatim layout).
typedef struct CandidateMv {
    Mv      this_mv;
    Mv      comp_mv;
    int32_t weight;
} CandidateMv;

// BlockModeInfo (block_structures.h:36-95) + MbModeInfo (:97-104), the
// consumed fields (verbatim names/types).
typedef struct BlockModeInfo {
    PredictionMode      mode;
    Mv                  mv[2];
    MvReferenceFrame    ref_frame[2];
    uint32_t            interp_filters;
    InterInterCompoundData interinter_comp;
    MotionMode          motion_mode;
    uint8_t             num_proj_ref;
    InterIntraMode      interintra_mode;
    int8_t              interintra_wedge_index;
    uint8_t             is_interintra_used : 1;
    uint8_t             use_wedge_interintra : 1;
    uint8_t             comp_group_idx : 1;
    uint8_t             compound_idx : 1;
    uint8_t             skip : 1;
    uint8_t             skip_mode : 1;
    uint8_t             use_intrabc : 1;
} BlockModeInfo;
typedef struct MbModeInfo {
    BlockModeInfo block_mi;
    BlockSize     bsize;
} MbModeInfo;

// MacroBlockD (coding_unit.h:81-111), the consumed fields (verbatim
// names/types; mi is MbModeInfo** exactly as the reference).
typedef struct MacroBlockD {
    uint8_t     ref_mv_count[MODE_CTX_REF_FRAMES];
    int8_t      up_available;
    int8_t      left_available;
    int32_t     mi_stride;
    MbModeInfo** mi;
    uint8_t     neighbors_ref_counts[TOTAL_REFS_PER_FRAME];
    MbModeInfo* above_mbmi;
    MbModeInfo* left_mbmi;
} MacroBlockD;

// BlockGeom (utility.h:45-62), the consumed fields.
typedef struct BlockGeom {
    uint8_t   bwidth;
    uint8_t   bheight;
    uint8_t   bwidth_uv;   // P2-9: model_rd_for_sb chroma reads
    uint8_t   bheight_uv;
    BlockSize bsize;
    BlockSize bsize_uv;
} BlockGeom;

// BlkStruct (coding_unit.h:159-212), the consumed fields.
typedef struct BlkStruct {
    MacroBlockD* av1xd;
    uint32_t     overlappable_neighbors;
} BlkStruct;

// ModeDecisionCandidate (mode_decision.h:45-60) + ModeDecisionCandidateBuffer
// (:63-90), the consumed fields.
typedef struct ModeDecisionCandidate {
    BlockModeInfo block_mi;
    Mv            pred_mv[2];
    bool          skip_mode_allowed;
    uint8_t       drl_index;
} ModeDecisionCandidate;
typedef struct ModeDecisionCandidateBuffer {
    ModeDecisionCandidate* cand;
    uint64_t               fast_luma_rate;
    uint64_t               fast_chroma_rate;
    uint64_t               luma_fast_dist;
} ModeDecisionCandidateBuffer;

// ---------------------------------------------------------------------
// Struct shims (the walls threaded per the port's carrier pattern).
// Field names/types are VERBATIM from the cited headers so the extracted
// bodies compile unmodified.
// ---------------------------------------------------------------------

// QuantizationParams (av1_structs.h:339-...): the base_q_idx read of
// model_rd_with_curvfit / model_rd_for_sb. P2-8.
typedef struct QuantizationParams {
    uint8_t base_q_idx;
} QuantizationParams;

// FrameHeader wall (av1_structs.h): exactly the fields
// svt_aom_estimate_mv_rate reads (md_rate_estimation.c:465/:475) plus the
// P2-7 inter fields the reference fast-cost / context bodies read
// (av1_structs.h:489/:581/:584/:588 + the reference_mode / interpolation /
// motion-mode gates). P2-8 adds quantization_params.
typedef struct FrameHeader {
    uint8_t allow_high_precision_mv;
    uint8_t allow_intrabc;
    uint8_t allow_screen_content_tools;
    uint8_t force_integer_mv;
    InterpFilter interpolation_filter;
    uint8_t is_motion_mode_switchable;
    uint8_t allow_warped_motion;
    ReferenceMode reference_mode;
    SkipModeInfo skip_mode_params;
    QuantizationParams quantization_params;  // P2-8
} FrameHeader;

// SliceType (definitions.h:1874-1878, verbatim order/value).
typedef enum SliceType {
    B_SLICE = 0,
    I_SLICE = 1,
    INVALID_SLICE = 0xFF,
} SliceType;

// EbPictureBufferDesc (pic_buffer_desc.h:34-...): the P2-9 model_rd_for_sb
// read surface (plane buffers + strides). The reference's union aliases are
// flattened to the array fields the bodies use.
typedef struct EbPictureBufferDesc {
    uint8_t* buffer[MAX_PLANES];
    uint16_t stride[MAX_PLANES];
    uint16_t width;
    uint16_t height;
    EbBitDepth bit_depth;
} EbPictureBufferDesc;

// EbSpatialFullDistType (common_dsp_rtcd.h:160-163).
typedef uint64_t (*EbSpatialFullDistType)(uint8_t* input, uint32_t input_offset, uint32_t input_stride,
                                          uint8_t* recon, int32_t recon_offset, uint32_t recon_stride,
                                          uint32_t area_width, uint32_t area_height);

// PictureParentControlSet wall (pcs.h): the fields the RDO surface reads
// (frm_hdr for estimate_mv_rate; update_type/hierarchical_levels for
// frame_is_leaf + use_flat_ipp; the ref-list tail gate
// enc_mode_config.c:4390-4391) plus the P2-7 inter fields (scs, global
// motion wmtype, the order hints of get_comp_index_context_enc).
struct SequenceControlSet;
typedef struct PictureParentControlSet {
    FrameHeader frm_hdr;
    SvtAv1FrameUpdateType update_type;
    uint8_t hierarchical_levels;
    uint8_t ref_list0_count_try;
    uint8_t ref_list1_count_try;
    uint8_t use_best_me_unipred_cand_only;
    struct SequenceControlSet* scs;              // pcs.h:792-scope owner
    WarpedMotionParams         global_motion[TOTAL_REFS_PER_FRAME];  // pcs.h:963
    uint32_t                   cur_order_hint;   // pcs.h:792
    uint32_t                   ref_order_hint[INTER_REFS_PER_FRAME];  // pcs.h:793
    EbPictureBufferDesc*       enhanced_pic;     // pcs.h-scope (model_rd_for_sb)
} PictureParentControlSet;

// SvtAv1EncConfig / SequenceControlSet wall (scs.h): the
// static_config.rtc read (enc_mode_config.c:4171) + the P2-7 seq_header.
// P2-8 adds the dequant surface (the y_dequant_qtx[base_q_idx][1] read of
// model_rd_with_curvfit) and the encoder_bit_depth / ac_bias reads.
typedef struct SvtAv1EncConfig {
    uint8_t rtc;
    uint8_t encoder_bit_depth;
    double  ac_bias;
} SvtAv1EncConfig;
// Dequants (pcs.h:105-109, verbatim shape) + EncodeContext (encode_context.h).
typedef struct Dequants {
    int16_t y_dequant_qtx[QINDEX_RANGE][8];
    int16_t u_dequant_qtx[QINDEX_RANGE][8];
    int16_t v_dequant_qtx[QINDEX_RANGE][8];
} Dequants;
typedef struct EncodeContext {
    Dequants deq_bd;    // encode_context.h:188
    Dequants deq_8bit;  // encode_context.h:190
} EncodeContext;
typedef struct SequenceControlSet {
    SvtAv1EncConfig static_config;
    SeqHeader       seq_header;
    EncodeContext*  enc_ctx;        // sequence_control_set.h:63
    uint16_t        subsampling_x;  // sequence_control_set.h:111
    uint16_t        subsampling_y;  // sequence_control_set.h:112
} SequenceControlSet;

// PictureControlSet wall (pcs.h): approx_inter_rate (estimate_mv_rate
// early-out, md_rate_estimation.c:450), the ppcs/scs pointers, and the
// dlf reads coeff_lvl (pcs.h:351) + ref_skip_percentage (pcs.h:381).
typedef struct PictureControlSet {
    int approx_inter_rate;
    PictureParentControlSet* ppcs;
    SequenceControlSet* scs;
    uint8_t coeff_lvl;
    uint8_t ref_skip_percentage;
    // P2-9 model_rd_for_sb read surface (pcs.h:166, :232, :183).
    EbPictureBufferDesc* input_frame16bit;
    SliceType            slice_type;
    uint8_t              temporal_layer_index;
} PictureControlSet;

// The ctrl-struct walls (md_process.h, verbatim layouts).
typedef struct RedundantCandCtrls {     // md_process.h:675-678
    int score_th;
    int mag_th;
} RedundantCandCtrls;
typedef struct NearCountCtrls {         // md_process.h:181-188
    uint8_t enabled;
    uint8_t near_count;
    uint8_t near_near_count;
} NearCountCtrls;
typedef struct UseNeighbouringModeCtrls {  // md_process.h:680-682
    uint8_t enabled;
} UseNeighbouringModeCtrls;
typedef struct CandEliminationCtlrs {   // md_process.h:523-533 (sic, reference spelling)
    uint32_t enabled;
    uint16_t dc_only_th;
    uint16_t skip_dc_th;
} CandEliminationCtlrs;
typedef struct CandReductionCtrls {     // md_process.h:812-821, verbatim order
    RedundantCandCtrls redundant_cand_ctrls;
    NearCountCtrls near_count_ctrls;
    uint8_t lpd1_mvp_best_me_list;
    UseNeighbouringModeCtrls use_neighbouring_mode_ctrls;
    CandEliminationCtlrs cand_elimination_ctrls;
    uint8_t reduce_unipred_candidates;
    uint8_t reduce_filter_intra;
} CandReductionCtrls;
typedef struct Lpd1Ctrls {              // md_process.h:706-708 (pd1_level only)
    Pd1Level pd1_level;
} Lpd1Ctrls;
typedef struct NicScalingCtrls {        // md_process.h:450-457
    uint8_t stage1_scaling_num;
    uint8_t stage2_scaling_num;
    uint8_t stage3_scaling_num;
} NicScalingCtrls;
typedef struct NicPruningCtrls {        // md_process.h:459-514, verbatim order
    uint64_t mds1_class_th;
    uint8_t mds1_band_cnt;
    uint64_t mds2_class_th;
    uint8_t mds2_band_cnt;
    uint64_t mds3_class_th;
    uint8_t i_mds3_class_th_mult;
    uint8_t mds3_band_cnt;
    uint64_t mds1_cand_base_th_intra;
    uint64_t mds1_cand_base_th_inter;
    uint16_t mds1_cand_th_rank_factor;
    uint64_t mds2_cand_base_th;
    uint16_t mds2_cand_th_rank_factor;
    uint16_t mds2_relative_dev_th;
    uint64_t mds3_cand_base_th;
    bool enable_skipping_mds1;
    uint8_t merge_inter_cands_mult;
} NicPruningCtrls;
typedef struct NicCtrls {               // md_process.h:516-521
    NicPruningCtrls pruning_ctrls;
    NicScalingCtrls scaling_ctrls;
    uint8_t md_staging_mode;
} NicCtrls;

// InterCompCtrls (md_process.h:82-111): minimal field set the P2-12c2
// extracted pick_interinter_seg reads (inter_comp_ctrls.use_rate).
typedef struct InterCompCtrls {
    uint8_t use_rate;
} InterCompCtrls;

// ModeDecisionContext wall (md_process.h): exactly the fields the two
// extracted setters touch (lpd1_ctrls.pd1_level :4169,
// cand_reduction_ctrls :4168, nic_ctrls :4589) plus the P2-7 inter-cost
// reads (md_process.h:1012-1013, :1061-1063, :1198, :1206, :1251).
struct MdRateEstimationContext;
typedef struct ModeDecisionContext {
    Lpd1Ctrls lpd1_ctrls;
    CandReductionCtrls cand_reduction_ctrls;
    NicCtrls nic_ctrls;
    // P2-7 inter surface.
    struct MdRateEstimationContext* md_rate_est_ctx;  // :1050-scope rate tables
    BlkStruct*         blk_ptr;                       // :1215
    BlockGeom*         blk_geom;                      // :1205
    uint8_t            is_inter_ctx;                  // :1012
    uint8_t            skip_mode_ctx;                 // :1013
    CandidateMv        ref_mv_stack[MODE_CTX_REF_FRAMES][MAX_REF_MV_STACK_SIZE];  // :1061
    int16_t            inter_mode_ctx[MODE_CTX_REF_FRAMES];  // :1063
    uint64_t           estimate_ref_frames_num_bits[MODE_CTX_REF_FRAMES];  // :1198
    InterpolationSearchCtrls ifs_ctrls;               // :1206
    uint8_t            approx_inter_rate;             // :1251
    uint8_t            tot_ref_frame_types;           // :1203
    MvReferenceFrame   ref_frame_type_arr[MODE_CTX_REF_FRAMES];  // :1204
    // P2-8: the curvfit RD model's lambda read (md_process.h:1066).
    uint8_t            hbd_md;                        // :1057
    uint32_t           full_lambda_md[2];             // :1066 (EB_8_BIT_MD / EB_10_BIT_MD)
    // P2-9: model_rd_for_sb's block origin read (md_process.h:1170-1171).
    int32_t            blk_org_x;
    int32_t            blk_org_y;
    // P2-12c2: pick_interinter_seg's use_rate read (md_process.h:1134).
    InterCompCtrls      inter_comp_ctrls;
} ModeDecisionContext;

// LvMapEobCost / LvMapCoeffCost (md_rate_estimation.h:33-44, verbatim).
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

// MdRateEstimationContext (md_rate_estimation.h:49-125, verbatim layout,
// verbatim field names including the reference's double-s spellings
// switchable_interp_fac_bitss / palette_ycolor_fac_bitss).
typedef struct MdRateEstimationContext {
    int32_t partition_fac_bits[PARTITION_CONTEXTS][EXT_PARTITION_TYPES];
    int32_t partition_vert_alike_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_horz_alike_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_vert_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
    int32_t partition_horz_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
    int32_t skip_mode_fac_bits[SKIP_CONTEXTS][2];
    int32_t new_mv_mode_fac_bits[NEWMV_MODE_CONTEXTS][2];
    int32_t zero_mv_mode_fac_bits[GLOBALMV_MODE_CONTEXTS][2];
    int32_t ref_mv_mode_fac_bits[REFMV_MODE_CONTEXTS][2];
    int32_t drl_mode_fac_bits[DRL_MODE_CONTEXTS][2];
    int32_t switchable_interp_fac_bitss[SWITCHABLE_FILTER_CONTEXTS][SWITCHABLE_FILTERS];
    int32_t motion_mode_fac_bits[BLOCK_SIZES_ALL][MOTION_MODES];
    int32_t motion_mode_fac_bits1[BLOCK_SIZES_ALL][2];
    int32_t nmv_vec_cost[MV_JOINTS];
    int32_t nmv_costs[2][MV_VALS];
    int32_t nmv_costs_hp[2][MV_VALS];
    const int32_t* nmvcoststack[2];
    int32_t dv_cost[2][MV_VALS];
    int32_t dv_joint_cost[MV_JOINTS];
    int32_t inter_compound_mode_fac_bits[INTER_MODE_CONTEXTS][INTER_COMPOUND_MODES];
    int32_t compound_type_fac_bits[BLOCK_SIZES_ALL][MASKED_COMPOUND_TYPES];
    int32_t single_ref_fac_bits[REF_CONTEXTS][SINGLE_REFS - 1][2];
    int32_t comp_ref_type_fac_bits[COMP_REF_TYPE_CONTEXTS][2];
    int32_t uni_comp_ref_fac_bits[UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1][2];
    int32_t comp_ref_fac_bits[REF_CONTEXTS][FWD_REFS - 1][2];
    int32_t comp_bwd_ref_fac_bits[REF_CONTEXTS][BWD_REFS - 1][2];
    int32_t comp_idx_fac_bits[COMP_INDEX_CONTEXTS][2];
    int32_t comp_group_idx_fac_bits[COMP_GROUP_IDX_CONTEXTS][2];
    int32_t comp_inter_fac_bits[COMP_INTER_CONTEXTS][2];
    int32_t wedge_idx_fac_bits[BLOCK_SIZES_ALL][16];
    int32_t inter_intra_fac_bits[BlockSize_GROUPS][2];
    int32_t wedge_inter_intra_fac_bits[BLOCK_SIZES_ALL][2];
    int32_t inter_intra_mode_fac_bits[BlockSize_GROUPS][INTERINTRA_MODES];
    int32_t intrabc_fac_bits[2];
    int32_t intra_inter_fac_bits[INTRA_INTER_CONTEXTS][2];
    int32_t filter_intra_fac_bits[BLOCK_SIZES_ALL][2];
    int32_t filter_intra_mode_fac_bits[FILTER_INTRA_MODES];
    int32_t y_mode_fac_bits[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][INTRA_MODES];
    int32_t mb_mode_fac_bits[BlockSize_GROUPS][INTRA_MODES];
    int32_t intra_uv_mode_fac_bits[CFL_ALLOWED_TYPES][INTRA_MODES][UV_INTRA_MODES];
    int32_t angle_delta_fac_bits[DIRECTIONAL_MODES][2 * MAX_ANGLE_DELTA + 1];
    int32_t cfl_alpha_fac_bits[CFL_JOINT_SIGNS][CFL_PRED_PLANES][CFL_ALPHABET_SIZE];
    int32_t palette_ysize_fac_bits[PALATTE_BSIZE_CTXS][PALETTE_SIZES];
    int32_t palette_uv_size_fac_bits[PALATTE_BSIZE_CTXS][PALETTE_SIZES];
    int32_t palette_ycolor_fac_bitss[PALETTE_SIZES][PALETTE_COLOR_INDEX_CONTEXTS][PALETTE_COLORS];
    int32_t palette_uv_color_fac_bits[PALETTE_SIZES][PALETTE_COLOR_INDEX_CONTEXTS][PALETTE_COLORS];
    int32_t palette_ymode_fac_bits[PALATTE_BSIZE_CTXS][PALETTE_Y_MODE_CONTEXTS][2];
    int32_t palette_uv_mode_fac_bits[PALETTE_UV_MODE_CONTEXTS][2];
    int32_t switchable_restore_fac_bits[RESTORE_SWITCHABLE_TYPES];
    int32_t wiener_restore_fac_bits[2];
    int32_t sgrproj_restore_fac_bits[2];
    LvMapCoeffCost coeff_fac_bits[TX_SIZES][PLANE_TYPES];
    LvMapEobCost eob_frac_bits[7][2];
    int32_t txfm_partition_fac_bits[TXFM_PARTITION_CONTEXTS][2];
    int32_t skip_fac_bits[SKIP_CONTEXTS][2];
    int32_t tx_size_fac_bits[MAX_TX_CATS][TX_SIZE_CONTEXTS][MAX_TX_DEPTH + 1];
    int32_t intra_tx_type_fac_bits[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][TX_TYPES];
    int32_t inter_tx_type_fac_bits[EXT_TX_SETS_INTER][EXT_TX_SIZES][TX_TYPES];
    bool initialized;
} MdRateEstimationContext;

// FRAME_CONTEXT wall (cabac_context_model.h): the cdf families the
// extracted bodies read. Dim sources cited per family; the layout is a
// plain field sequence (only `fc->FIELD[i]` accessors appear in the
// bodies, so the field ORDER is load-bearing only within each family).
typedef struct FRAME_CONTEXT {
    // svt_aom_estimate_syntax_rate reads (md_rate_estimation.c:94-268).
    AomCdfProb partition_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    AomCdfProb skip_mode_cdfs[SKIP_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb skip_cdfs[SKIP_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb kf_y_cdf[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
    AomCdfProb y_mode_cdf[BlockSize_GROUPS][CDF_SIZE(INTRA_MODES)];
    AomCdfProb intra_inter_cdf[INTRA_INTER_CONTEXTS][CDF_SIZE(2)];  // :311 + compile of the parked block
    AomCdfProb uv_mode_cdf[CFL_ALLOWED_TYPES][INTRA_MODES][CDF_SIZE(UV_INTRA_MODES)];
    AomCdfProb switchable_interp_cdf[SWITCHABLE_FILTER_CONTEXTS][CDF_SIZE(SWITCHABLE_FILTERS)];
    AomCdfProb cfl_sign_cdf[CDF_SIZE(CFL_JOINT_SIGNS)];
    AomCdfProb cfl_alpha_cdf[CFL_ALPHA_CONTEXTS][CDF_SIZE(CFL_ALPHABET_SIZE)];
    AomCdfProb tx_size_cdf[MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)];
    AomCdfProb txfm_partition_cdf[TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb intra_ext_tx_cdf[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][CDF_SIZE(TX_TYPES)];
    AomCdfProb inter_ext_tx_cdf[EXT_TX_SETS_INTER][EXT_TX_SIZES][CDF_SIZE(TX_TYPES)];
    AomCdfProb angle_delta_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    AomCdfProb switchable_restore_cdf[CDF_SIZE(RESTORE_SWITCHABLE_TYPES)];
    AomCdfProb wiener_restore_cdf[CDF_SIZE(2)];
    AomCdfProb sgrproj_restore_cdf[CDF_SIZE(2)];
    AomCdfProb intrabc_cdf[CDF_SIZE(2)];
    AomCdfProb filter_intra_mode_cdf[CDF_SIZE(FILTER_INTRA_MODES)];
    AomCdfProb filter_intra_cdfs[BLOCK_SIZES_ALL][CDF_SIZE(2)];
    AomCdfProb palette_y_size_cdf[PALATTE_BSIZE_CTXS][CDF_SIZE(PALETTE_SIZES)];
    AomCdfProb palette_uv_size_cdf[PALATTE_BSIZE_CTXS][CDF_SIZE(PALETTE_SIZES)];
    AomCdfProb palette_y_color_index_cdf[PALETTE_SIZES][PALETTE_COLOR_INDEX_CONTEXTS][CDF_SIZE(PALETTE_COLORS)];
    AomCdfProb palette_uv_color_index_cdf[PALETTE_SIZES][PALETTE_COLOR_INDEX_CONTEXTS][CDF_SIZE(PALETTE_COLORS)];
    AomCdfProb palette_y_mode_cdf[PALATTE_BSIZE_CTXS][PALETTE_Y_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb palette_uv_mode_cdf[PALETTE_UV_MODE_CONTEXTS][CDF_SIZE(2)];
    // P2-6: the !is_i_slice block's inter cdf families (cabac_context_model.h
    // :298-321; live at runtime with is_i_slice = false). Dims verbatim.
    AomCdfProb single_ref_cdf[REF_CONTEXTS][SINGLE_REFS - 1][CDF_SIZE(2)];
    AomCdfProb newmv_cdf[NEWMV_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb zeromv_cdf[GLOBALMV_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb refmv_cdf[REFMV_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb drl_cdf[DRL_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb comp_inter_cdf[COMP_INTER_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb comp_ref_type_cdf[COMP_REF_TYPE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb uni_comp_ref_cdf[UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1][CDF_SIZE(2)];
    AomCdfProb comp_ref_cdf[REF_CONTEXTS][FWD_REFS - 1][CDF_SIZE(2)];
    AomCdfProb comp_bwdref_cdf[REF_CONTEXTS][BWD_REFS - 1][CDF_SIZE(2)];
    AomCdfProb inter_compound_mode_cdf[INTER_MODE_CONTEXTS][CDF_SIZE(INTER_COMPOUND_MODES)];
    AomCdfProb compound_type_cdf[BLOCK_SIZES_ALL][CDF_SIZE(MASKED_COMPOUND_TYPES)];
    AomCdfProb wedge_idx_cdf[BLOCK_SIZES_ALL][CDF_SIZE(16)];
    AomCdfProb interintra_cdf[BlockSize_GROUPS][CDF_SIZE(2)];
    AomCdfProb interintra_mode_cdf[BlockSize_GROUPS][CDF_SIZE(INTERINTRA_MODES)];
    AomCdfProb wedge_interintra_cdf[BLOCK_SIZES_ALL][CDF_SIZE(2)];
    AomCdfProb motion_mode_cdf[BLOCK_SIZES_ALL][CDF_SIZE(MOTION_MODES)];
    AomCdfProb obmc_cdf[BLOCK_SIZES_ALL][CDF_SIZE(2)];
    AomCdfProb compound_index_cdf[COMP_INDEX_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb comp_group_idx_cdf[COMP_GROUP_IDX_CONTEXTS][CDF_SIZE(2)];
    // svt_aom_estimate_coefficients_rate reads (md_rate_estimation.c:497-558).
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
    // svt_aom_estimate_mv_rate reads (md_rate_estimation.c:468/:477).
    NmvContext nmvc;
    NmvContext ndvc;
} FRAME_CONTEXT;

// P2-6: svt_aom_get_wedge_params_bits (inter_prediction.c:2064-2066) backed
// by the wedge_params_lookup[bsize].bits column (inter_prediction.c:2001-2024:
// 4 for the nine wedge-allowed sizes BLOCK_8X8..BLOCK_32X32 plus BLOCK_8X32 /
// BLOCK_32X8, 0 otherwise). The extracted get_interinter_wedge_bits
// (md_rate_estimation.c:24-27) consumes only this column; the codebook/masks
// web is not part of the RDO rate-table oracle. P2-7a: the same bits column
// backs the extracted svt_aom_is_interintra_wedge_used (inter_prediction.c
// :2026-2028); the table shape keeps the reference's `.bits` member access
// (the masks/codebook pointers are not consumed by the RDO surface).
typedef struct WedgeParamsBitsShim {
    int32_t bits;
} WedgeParamsBitsShim;
static const WedgeParamsBitsShim wedge_params_lookup[BLOCK_SIZES_ALL] = {
    {0}, {0}, {0}, {4}, {4}, {4}, {4}, {4}, {4}, {4}, {0}, {0},
    {0}, {0}, {0}, {0}, {0}, {0}, {4}, {4}, {0}, {0},
};
static INLINE int svt_aom_get_wedge_params_bits(BlockSize bsize) {
    return wedge_params_lookup[bsize].bits;
}

// P2-7: prototypes for the extracted bodies that call each other across
// translation units (all definitions are emitted verbatim into svt_rdo_gen.c
// by extract_rdo.ps1; the prototypes live here so emission order cannot
// break the C single-TU build).
int svt_aom_is_masked_compound_type(COMPOUND_TYPE type);
int svt_aom_get_relative_dist_enc(SeqHeader* seq_header, int ref_hint, int order_hint);
int svt_aom_is_interintra_wedge_used(BlockSize bsize);
int svt_is_interintra_allowed(uint8_t enable_inter_intra, BlockSize bsize, PredictionMode mode,
                              const MvReferenceFrame ref_frame[2]);
int32_t svt_av1_mv_bit_cost(const Mv* mv, const Mv* ref, const int32_t* mvjcost, const int32_t* const mvcost[2],
                            int32_t weight);
MotionMode svt_aom_motion_mode_allowed(const PictureControlSet* pcs, uint16_t num_proj_ref,
                                       uint32_t overlappable_neighbors, const BlockSize bsize, MvReferenceFrame rf0,
                                       MvReferenceFrame rf1, PredictionMode mode);

#endif  // SVTD_RDO_SHIMS_H
