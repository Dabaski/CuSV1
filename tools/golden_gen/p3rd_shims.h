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
    uint8_t          skip_mode : 1;
    uint8_t          tx_depth;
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

// MdRateEstimationContext (md_rate_estimation.h:49-125), the consumed fields.
typedef struct MdRateEstimationContext {
    int32_t partition_fac_bits[PARTITION_CONTEXTS][EXT_PARTITION_TYPES];
    int32_t skip_fac_bits[SKIP_CONTEXTS][2];
    int32_t skip_mode_fac_bits[SKIP_CONTEXTS][2];
    int32_t tx_size_fac_bits[4][3][MAX_TX_DEPTH + 1];      // MAX_TX_CATS = 4
    int32_t txfm_partition_fac_bits[21][2];                // TXFM_PARTITION_CONTEXTS = 21
} MdRateEstimationContext;

// FRAME_CONTEXT (cabac_context_model.h:236-262): only the two cdf families the
// allow_update_cdf arms touch. The P3-1 rows pass allow_update_cdf = 0 and
// ec_ctx = NULL (CDF-update cells are P3-7), so update_cdf below is a
// deliberately named no-op shim.
typedef struct FRAME_CONTEXT {
    AomCdfProb tx_size_cdf[4][3][CDF_SIZE(MAX_TX_DEPTH + 1)];
    AomCdfProb txfm_partition_cdf[21][CDF_SIZE(2)];
} FRAME_CONTEXT;
static INLINE void update_cdf(AomCdfProb* cdf, int val, int nsymbs) {
    (void)cdf;
    (void)val;
    (void)nsymbs;
}

// FrameHeader / PictureParentControlSet / PictureControlSet windows.
typedef struct FrameHeader {
    TxMode tx_mode;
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
} PictureControlSet;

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
} ModeDecisionContext;

#endif  // SVTD_P3RD_SHIMS_H
