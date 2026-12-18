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
#define CONFIG_ENABLE_INTER_COMPOUND 1                    // EbConfigMacros.h:186-187 (non-RTC default)
#define CONFIG_ENABLE_INTRA_BC 1                          // EbConfigMacros.h:213-214 (non-RTC default)
#define I_SLICE 1                                         // definitions.h:1876 (SliceType)
#define B_SLICE 0                                         // definitions.h:1875 (SliceType)
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))  // definitions.h:457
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
#define TXFM_PARTITION_CONTEXTS ((TX_SIZES - TX_8X8) * 6 - 3)  // definitions.h:1353 = 21

// Non-RTC build defaults (EbConfigMacros.h:89/:214/:191).
#define CONFIG_ENABLE_LOSSLESS 0
#define CONFIG_ENABLE_INTRA_BC 1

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
    TX_TYPES = 16,
} TxType;

// PredictionMode (definitions.h:1167-1206).
typedef enum {
    DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED,
    D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED,
    NEARESTMV, NEARMV, GLOBALMV, NEWMV,
    NEAREST_NEARESTMV, NEAR_NEARMV, NEAREST_NEWMV, NEW_NEARESTMV, NEAR_NEWMV,
    NEW_NEARMV, GLOBAL_GLOBALMV, NEW_NEWMV,
    MB_MODE_COUNT,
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
typedef enum DistCalcType { DIST_CALC_NONE = 0, DIST_CALC_PREDICTION = 1, DIST_CALC_TOTAL = 2 } DistCalcType;

// PartitionType (definitions.h:911-925): only PARTITION_NONE is read by the
// full_cost_pd0 approximation.
typedef enum {
    PARTITION_NONE, PARTITION_HORZ, PARTITION_VERT, PARTITION_SPLIT,
    PARTITION_HORZ_A, PARTITION_HORZ_B, PARTITION_VERT_A, PARTITION_VERT_B,
    PARTITION_HORZ_4, PARTITION_VERT_4, EXT_PARTITION_TYPES,
    PARTITION_TYPES = PARTITION_SPLIT + 1,
} PartitionType;
#define PARTITION_CONTEXTS 20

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

// BlockModeInfo (block_structures.h:36-95), the consumed fields.
typedef struct BlockModeInfo {
    PredictionMode   mode;
    MvReferenceFrame ref_frame[2];
    uint8_t          use_intrabc : 1;
    uint8_t          skip : 1;
    uint8_t          skip_mode : 1;
    uint8_t          tx_depth;
    uint8_t          filter_intra_mode;  // P3-2b: tx-type rate estimation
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
    BlockSize bsize;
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

// BlkStruct (coding_unit.h:159-212), the consumed fields.
typedef struct BlkStruct {
    MacroBlockD* av1xd;
    BlockModeInfo block_mi;  // P3-3: product_coding_loop_init_fast_loop zeroes tx_depth
    uint8_t      segment_id;
} BlkStruct;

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

// ModeDecisionCandidate (mode_decision.h:45-60), the consumed fields.
typedef struct ModeDecisionCandidate {
    BlockModeInfo block_mi;
    Mv            pred_mv[2];
    TxType        transform_type[MAX_TXB_COUNT];
    TxType        transform_type_uv;
    bool          skip_mode_allowed;
    uint8_t       drl_index;
} ModeDecisionCandidate;

// ModeDecisionCandidateBuffer (mode_decision.h:63-95), the consumed fields.
typedef struct ModeDecisionCandidateBuffer {
    ModeDecisionCandidate* cand;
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
typedef struct MdRateEstimationContext {
    int32_t partition_fac_bits[PARTITION_CONTEXTS][EXT_PARTITION_TYPES];
    int32_t skip_fac_bits[SKIP_CONTEXTS][2];
    int32_t skip_mode_fac_bits[SKIP_CONTEXTS][2];
    int32_t tx_size_fac_bits[4][3][MAX_TX_DEPTH + 1];      // MAX_TX_CATS = 4
    int32_t txfm_partition_fac_bits[21][2];                // TXFM_PARTITION_CONTEXTS = 21
    LvMapCoeffCost coeff_fac_bits[TX_SIZES][PLANE_TYPES];
    LvMapEobCost   eob_frac_bits[7][2];
    int32_t intra_tx_type_fac_bits[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][TX_TYPES];
    int32_t inter_tx_type_fac_bits[EXT_TX_SETS_INTER][EXT_TX_SIZES][TX_TYPES];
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
typedef struct FrameHeader {
    TxMode tx_mode;
    uint8_t reduced_tx_set;   // P3-2b: reduced_transform_set_flag
    uint8_t allow_intrabc;    // P3-3: frame-level intrabc gate
    struct {
        uint8_t segmentation_enabled;
    } segmentation_params;
} FrameHeader;

typedef struct PictureParentControlSet {
    FrameHeader frm_hdr;
} PictureParentControlSet;

typedef struct PictureControlSet {
    PictureParentControlSet* ppcs;
    const uint8_t*           lossless;
    int32_t                  slice_type;  // P3-3: I_SLICE vs inter frames
} PictureControlSet;

// MdRateEstCtrls (md_process.h:763-770), the consumed field.
typedef struct MdRateEstCtrls {
    bool update_skip_coeff_ctx;
} MdRateEstCtrls;

// ModeDecisionContext (md_process.h), the consumed fields for the P3-1 rows.
typedef struct ModeDecisionContext {
    MdRateEstimationContext* md_rate_est_ctx;
    BlkStruct*               blk_ptr;
    BlockGeom*               blk_geom;
    uint16_t                 blk_org_x;
    uint16_t                 blk_org_y;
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
} ModeDecisionContext;

#endif  // SVTD_P3RD_SHIMS_H
