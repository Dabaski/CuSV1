// tools/golden_gen/p2search_shims.h
// Plumbing-only shims for the verbatim SVT extracts in svt_p2search_gen.c
// (the G4c/G4d golden world: mcomp.c subpel helpers + the two subpel trees,
// and av1me.c OBMC subpel + search_step_table). Same discipline as
// a3m_shims.h: every shim cites its SVT header, all structs are the MINIMAL
// field sets the extracted function bodies touch, with VERBATIM reference
// field names so the extracted bodies compile unmodified. No arithmetic
// beyond what the cited SVT text itself carries.
#ifndef SVTD_P2SEARCH_SHIMS_H
#define SVTD_P2SEARCH_SHIMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <limits.h>

// SVT macros (definitions.h / utility.h / EbConfigMacros), same treatment as
// a3m_shims.h.
#define INLINE inline
#define AOM_FORCE_INLINE inline
#define NOINLINE
#define UNUSED(x) ((void)(x))
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))  // definitions.h:1001
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))  // definitions.h:1002
#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))  // utility.h MAX
#endif
#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))  // utility.h MIN
#endif
#define ABS(x) ((x) >= 0 ? (x) : -(x))  // utility.h ABS
#define CLIP3(min_val, max_val, a) (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))

// ROUND_POWER_OF_TWO family (definitions.h:457-468, verbatim).
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO(-(value), (n)) : ROUND_POWER_OF_TWO((value), (n)))
#define ROUND_POWER_OF_TWO_64(value, n) (((value) + ((((int64_t)1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED_64(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO_64(-(value), (n)) : ROUND_POWER_OF_TWO_64((value), (n)))

// definitions.h DECLARE_ALIGNED: the extracted bodies declare stack pred
// buffers through it; the alignment attribute is immaterial to the arithmetic.
#define DECLARE_ALIGNED(n, type, var) type var

// MV cost-scaling constants (same treatment as a3m_shims.h: each reference TU
// defines these in its own; the generator is ONE TU, so the macros are defined
// once here).
#define RDDIV_BITS 7
#define RD_EPB_SHIFT 6
#define AV1_PROB_COST_SHIFT 9
#define PIXEL_TRANSFORM_ERROR_SCALE 4
// mcomp.c:32-36 (verbatim values).
#define SSE_LAMBDA_LOWRES 2
#define SSE_LAMBDA_MIDRES 0
#define SSE_LAMBDA_HDRES 1

// cabac_context_model.h:197-199 (verbatim).
#define MV_IN_USE_BITS 14
#define MV_UPP (1 << MV_IN_USE_BITS)
#define MV_LOW (-(1 << MV_IN_USE_BITS))

// av1me.h:24-29 (verbatim).
#define MAX_MVSEARCH_STEPS 11
#define MAX_FULL_PEL_VAL ((1 << (MAX_MVSEARCH_STEPS - 1)) - 1)
#define MAX_FIRST_STEP (1 << (MAX_MVSEARCH_STEPS - 1))
// mcomp.c:86 (verbatim).
#define INIT_SUBPEL_STEP_SIZE (4)

// mv.h:22 / :55-56 (verbatim).
#define CHECK_MV_EQUAL(mv1, mv2) (((mv1).y == (mv2).y) && ((mv1).x == (mv2).x))
#define GET_MV_RAWPEL(x) (((x) + 3 + ((x) >= 0)) >> 3)
#define GET_MV_SUBPEL(x) ((x) * 8)

// definitions.h:338-340 MAX_SB_SIZE_LOG2 / MAX_SB_SIZE / MAX_SB_SQUARE
// (verbatim values).
#define MAX_SB_SIZE_LOG2 7
#define MAX_SB_SIZE (1 << MAX_SB_SIZE_LOG2)
#define MAX_SB_SQUARE (MAX_SB_SIZE * MAX_SB_SIZE)

// definitions.h:2032 / md_process.h:32 / EbSvtAv1Enc.h:35.
#define MAX_NUM_OF_REF_PIC_LIST 2
#define REF_LIST_MAX_DEPTH 4
#define MAX_MVP_CANIDATES 4

// definitions.h:291-293 (verbatim) - the enum attribute macro.
#define ATTRIBUTE_PACKED
#define UENUM1BYTE(enumvar) \
    ;                       \
    typedef uint8_t enumvar

// definitions.h:735-739 PdPass (verbatim).
typedef enum PdPass {
    PD_PASS_0,
    PD_PASS_1,
    PD_PASS_TOTAL,
} PdPass;

// definitions.h:825-848: the subpel enums the trees consume (verbatim).
enum {
    SPEL_ME,  // ME
    SPEL_PME, // PME
} UENUM1BYTE(SUBPEL_STAGE);

enum {
    USE_2_TAPS_ORIG = 0,
    USE_2_TAPS,
    USE_4_TAPS,
    USE_8_TAPS,
} UENUM1BYTE(SUBPEL_SEARCH_TYPE);

enum { EIGHTH_PEL, QUARTER_PEL, HALF_PEL, FULL_PEL } UENUM1BYTE(SUBPEL_FORCE_STOP);

// definitions.h:44-68 (the 22-size BlockSize enumeration, verbatim order and
// names; the trees index eb_num_pels_log2_lookup / block_size_wide / high).
typedef enum BlockSize {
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

// common_utils.c:39 (verbatim), :286-291 (verbatim); the four LUTs the
// reference build links from common_utils.c and the extracted bodies index.
// Data tables, not arithmetic: copied here because the generator is one TU.
static const uint8_t eb_num_pels_log2_lookup[BLOCK_SIZES_ALL] = {4,  5,  5,  6,  7,  7, 8, 9, 9, 10, 11,
                                                                 11, 12, 13, 13, 14, 6, 6, 8, 8, 10, 10};
static const uint8_t block_size_wide[BLOCK_SIZES_ALL] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                                         64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
static const uint8_t block_size_high[BLOCK_SIZES_ALL] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                                         32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};
static const uint8_t mi_size_wide[BLOCK_SIZES_ALL] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
static const uint8_t mi_size_high[BLOCK_SIZES_ALL] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};

// pic_analysis_process.c:936-947 (verbatim): the reference-activity offset
// vector the pred_variance_th check compares the fullpel prediction against.
static const uint8_t svt_aom_eb_av1_var_offs[MAX_SB_SIZE] = {
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
    128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128};

// ---------------------------------------------------------------------
// Types, verbatim field sets.
// ---------------------------------------------------------------------

// mv.h:42-49 (verbatim) - the Mv union.
typedef union Mv {
    struct {
        int16_t x;
        int16_t y;
    };

    uint32_t as_int; /* facilitates faster equality tests and copies */
} Mv;

// definitions.h:277-283 (verbatim).
typedef struct MvLimits {
    int col_min;
    int col_max;
    int row_min;
    int row_max;
} MvLimits;

// mv.h:33-38 (verbatim).
typedef struct {
    int col_min;
    int col_max;
    int row_min;
    int row_max;
} SubpelMvLimits;

// definitions.h:270-276 (verbatim).
typedef struct Buf2D {
    uint8_t* buf;
    uint8_t* buf0;
    int      width;
    int      height;
    int      stride;
} Buf2D;

// coding_unit.h:49-56 (verbatim) - the OBMC tree reads pre[is_second].
typedef struct MacroBlockDPlane {
    int   subsampling_x;
    int   subsampling_y;
    Buf2D dst;
    Buf2D pre[2];
    // block size in pixels
    uint8_t width, height;
} MacroBlockDPlane;

// definitions.h:683 - Plane enum tail (verbatim).
typedef enum ATTRIBUTE_PACKED { PLANE_Y, PLANE_U, PLANE_V, MAX_PLANES } Plane;

// mcomp.h:29-36 (verbatim): MV_COST_TYPE.
enum {
    MV_COST_ENTROPY,   // Use the entropy rate of the mv as the cost
    MV_COST_L1_LOWRES, // Use the l1 norm of the mv as the cost (<480p)
    MV_COST_L1_MIDRES, // Use the l1 norm of the mv as the cost (>=480p)
    MV_COST_L1_HDRES,  // Use the l1 norm of the mv as the cost (>=720p)
    MV_COST_OPT,
    MV_COST_NONE // Use 0 as as cost irrespective of the current mv
} UENUM1BYTE(MV_COST_TYPE);

// mcomp.h:38-49 (verbatim): svt_mv_cost_param.
typedef struct svt_mv_cost_param {
    // The reference mv used to compute the mv cost
    const Mv*    ref_mv;
    Mv           full_ref_mv;
    MV_COST_TYPE mv_cost_type;
    const int*   mvjcost;
    const int*   mvcost[2];
    int          error_per_bit;
    int          early_exit_th;
    // A multiplier used to convert rate to sad cost
    int sad_per_bit;
} svt_mv_cost_param;

// The Minimal MacroBlockD the extracted spans consume: mi_row/mi_col (the
// upsampled-pred routing args passed through to the injected shim).
typedef struct MacroBlockD {
    int mi_row;
    int mi_col;
} MacroBlockD;

// Av1Common: only passed through to the injected upsampled-pred shim. The
// reference spells both `Av1Common` (av1_common.h:89 typedef struct Av1Common)
// and an incomplete `struct AV1Common` (mcomp.c); both tags exist here so the
// extracted bodies compile unmodified, and the generator passes NULL cm
// (never dereferenced: the shim ignores it).
typedef struct Av1Common {
    int unused;
} Av1Common;
struct AV1Common;  // the reference's own distinct incomplete tag (mcomp.c)

// coding_unit.h:120-145 - the MINIMAL IntraBcContext field set the extracted
// OBMC span touches (xc: xd, xdplane[0].pre[is_second], mv_limits,
// approx_inter_rate), verbatim names.
typedef struct IntraBcContext {
    MacroBlockD*            xd;
    MacroBlockDPlane        xdplane[MAX_PLANES];
    MvLimits                mv_limits;
    uint8_t                 approx_inter_rate;
} IntraBcContext;

// md_process.h:384-418 - the consumed MdSubPelSearchCtrls fields (verbatim
// names) for the non-pruned tree's mvp-skip arm.
typedef struct MdSubPelSearchCtrls {
    uint8_t mvp_th;
    int     hp_mv_th;
} MdSubPelSearchCtrls;

// md_process.h:1166-1171 - the consumed ModeDecisionContext fields (verbatim
// names and array shapes) for the two trees and the OBMC tree (wsrc/mask/
// blk_geom/approx_inter_rate).
typedef struct SvtdBlkGeomShim {
    BlockSize bsize;
} SvtdBlkGeomShim;

typedef struct ModeDecisionContext {
    const int32_t*                  wsrc_buf;
    const int32_t*                  mask_buf;
    const SvtdBlkGeomShim*          blk_geom;
    uint8_t                         approx_inter_rate;
    MdSubPelSearchCtrls             md_subpel_me_ctrls;
    PdPass                          pd_pass;
    Mv                              mvp_array[MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH][MAX_MVP_CANIDATES];
    uint16_t                        best_fp_mvp_idx[MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH];
    uint32_t                        best_fp_mvp_dist[MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH];
    uint32_t                        fp_me_dist[MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH];
} ModeDecisionContext;

// av1me.h:32-67 (verbatim) - the variance-vtable typedefs. The extracted spans
// consume vf / svf / ovf / osvf; the remaining members are part of the
// reference struct text and stay (the vtable is populated by main_p2search.c).
typedef unsigned int (*AomObmcSadFn)(const uint8_t* pred, int pred_stride, const int32_t* wsrc, const int32_t* msk);
typedef unsigned int (*AomObmcVarianceFn)(const uint8_t* pred, int pred_stride, const int32_t* wsrc,
                                          const int32_t* msk, unsigned int* sse);
typedef unsigned int (*AomObmcSubpixvarianceFn)(const uint8_t* pred, int pred_stride, int xoffset, int yoffset,
                                                const int32_t* wsrc, const int32_t* msk, unsigned int* sse);
typedef unsigned int (*AomSadFn)(const uint8_t* a, int a_stride, const uint8_t* b, int b_stride);
typedef unsigned int (*AomVarianceFn)(const uint8_t* a, int a_stride, const uint8_t* b, int b_stride,
                                      unsigned int* sse);
typedef unsigned int (*AomSubpixVarianceFn)(const uint8_t* a, int a_stride, int xoffset, int yoffset,
                                            const uint8_t* b, int b_stride, unsigned int* sse);
typedef void (*AomSadMultiDFn)(const uint8_t* a, int a_stride, const uint8_t* const b_array[], int b_stride,
                               unsigned int* sad_array);

typedef struct aom_variance_vtable {
    AomSadFn                sdf;
    AomVarianceFn           vf;
    AomVarianceFn           vf_hbd_10;
    AomSubpixVarianceFn     svf;
    AomSadMultiDFn          sdx4df;
    AomObmcSadFn            osdf;
    AomObmcVarianceFn       ovf;
    AomObmcSubpixvarianceFn osvf;
} AomVarianceFnPtr;

// mcomp.h:54-67 (verbatim).
typedef struct svt_buf_2d {
    uint8_t* buf;
    int      width;
    int      height;
    int      stride;
} svt_buf_2d;

typedef struct {
    // The reference buffer
    svt_buf_2d* ref;

    // The source and predictors/mask used by translational search
    svt_buf_2d* src;
} MSBuffers;

// mcomp.h:72-83 (verbatim): the full SUBPEL_SEARCH_VAR_PARAMS.
typedef struct {
    const AomVarianceFnPtr* vfp;

    SUBPEL_SEARCH_TYPE subpel_search_type;

    // Source and reference buffers
    MSBuffers ms_buffers;

    int w, h;
    int32_t
        bias_fp; // Bias towards fpel at the MD subpel-search: apply a penalty to the cost of fractional positions during the subpel-search each time we check against a full-pel MV
} SUBPEL_SEARCH_VAR_PARAMS;

// mcomp.h:87-105 (verbatim): the full SUBPEL_MOTION_SEARCH_PARAMS (the
// trees' public parameter carrier).
typedef struct {
    // High level motion search settings
    int               allow_hp;
    SUBPEL_FORCE_STOP forced_stop;
    int               iters_per_step;
    int               pred_variance_th;
    uint8_t           abs_th_mult;
    int               round_dev_th;
    uint8_t           skip_diag_refinement;
    SUBPEL_STAGE      search_stage; //0: ME  1: PME
    uint8_t           list_idx;
    uint8_t           ref_idx;
    SubpelMvLimits    mv_limits;
    // For calculating mv cost
    svt_mv_cost_param mv_cost_params;

    // Distortion calculation params
    SUBPEL_SEARCH_VAR_PARAMS var_params;
} SUBPEL_MOTION_SEARCH_PARAMS;

// aom_dsp_rtcd.h:402 (the injected upsampled predictor; main_p2search.c
// DEFINED it with a deterministic shim body - the golden pins tree
// arithmetic, not the upsampled predictor).
void svt_aom_upsampled_pred(MacroBlockD* xd, const struct AV1Common* const cm, int mi_row, int mi_col,
                            const Mv* const mv, uint8_t* comp_pred, int width, int height, int subpel_x_q3,
                            int subpel_y_q3, const uint8_t* ref, int ref_stride, int subpel_search);

#endif  // SVTD_P2SEARCH_SHIMS_H
