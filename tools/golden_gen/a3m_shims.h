// tools/golden_gen/a3m_shims.h
// Plumbing-only shims for the verbatim SVT extracts in svt_a3m_gen.c (the
// A3 golden world: av1me.c + mcomp.c + motion_estimation.c + the C_DEFAULT
// 16x16 SAD surface). Same discipline as rc_shims.h / rdo_shims.h: every
// shim cites its SVT header, all structs are the MINIMAL field sets the
// extracted function bodies touch, with VERBATIM reference field names so
// the extracted bodies compile unmodified. No arithmetic beyond what the
// cited SVT text itself carries.
#ifndef SVTD_A3M_SHIMS_H
#define SVTD_A3M_SHIMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <limits.h>

// SVT macros (definitions.h / utility.h / EbConfigMacros), same treatment as
// the existing shim headers.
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

// utility.h:101 (verbatim).
#define CLIP3(min_val, max_val, a) (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))

// ROUND_POWER_OF_TWO family (definitions.h:457-468, verbatim).
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO(-(value), (n)) : ROUND_POWER_OF_TWO((value), (n)))
#define ROUND_POWER_OF_TWO_64(value, n) (((value) + ((((int64_t)1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED_64(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO_64(-(value), (n)) : ROUND_POWER_OF_TWO_64((value), (n)))

// The mv cost-scaling constants. rd_cost.h:34 (RDDIV_BITS), restoration.h:342
// (RD_EPB_SHIFT), md_rate_estimation.h:29 (AV1_PROB_COST_SHIFT). Both
// av1me.c:124 and mcomp.c:40 define PIXEL_TRANSFORM_ERROR_SCALE as 4 in
// their own translation units in the reference; the generator is ONE TU, so
// the macro is defined once here (NOT extracted from either file - same
// treatment as rdo_shims.h's once-per-tree defines).
#define RDDIV_BITS 7
#define RD_EPB_SHIFT 6
#define AV1_PROB_COST_SHIFT 9
#define PIXEL_TRANSFORM_ERROR_SCALE 4
// mcomp.c:32-36 (verbatim values; defined once here for the same reason).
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

// utility.h:97 (verbatim).
#define DIVIDE_AND_CEIL(x, y) (((x) + ((y) - 1)) / (y))

// utility.h:105 (verbatim).
#define EB_ABS_DIFF(a, b) ((a) > (b) ? ((a) - (b)) : ((b) - (a)))

// definitions.h:2036-2037 (verbatim) - the packed-MV unpack macros the
// ext-SAD family consumes.
#define _MVXT(mv) ((int16_t)((mv) & 0xFFFF))
#define _MVYT(mv) ((int16_t)((mv) >> 16))

// definitions.h:291-293 (verbatim) - the enum attribute macro (empty on this
// build; defined before first use).
#define ATTRIBUTE_PACKED

// definitions.h:683 - the Plane enum tail that defines MAX_PLANES = 3
// (verbatim; only the MAX_PLANES constant is consumed by the IntraBcContext
// shim below).
typedef enum ATTRIBUTE_PACKED { PLANE_Y, PLANE_U, PLANE_V, MAX_PLANES } Plane;

// ---------------------------------------------------------------------
// Types, verbatim field sets.
// ---------------------------------------------------------------------

// mv.h:42-49 (verbatim) - the Mv union. ATTRIBUTE_PACKED is defined above
// only if the reference header used it (it does not for Mv); the union text
// is copied as-is.
typedef union Mv {
    struct {
        int16_t x;
        int16_t y;
    };

    uint32_t as_int; /* facilitates faster equality tests and copies */
} Mv;

// definitions.h:278-283 (verbatim).
typedef struct MvLimits {
    int col_min;
    int col_max;
    int row_min;
    int row_max;
} MvLimits;

// definitions.h:270-276 (verbatim).
typedef struct Buf2D {
    uint8_t* buf;
    uint8_t* buf0;
    int      width;
    int      height;
    int      stride;
} Buf2D;

// coding_unit.h:49-56 (verbatim).
typedef struct MacroBlockDPlane {
    int   subsampling_x;
    int   subsampling_y;
    Buf2D dst;
    Buf2D pre[2];
    // block size in pixels
    uint8_t width, height;
} MacroBlockDPlane;

// coding_unit.h:58-79 (verbatim; the commented-out quantizer block is part
// of the reference text and stays commented).
typedef struct MacroBlockPlane {
    Buf2D src;
    /*
        DECLARE_ALIGNED(16, int16_t, src_diff[MAX_SB_SQUARE]);
        TranLow *qcoeff;
        TranLow *coeff;
        uint16_t *eobs;
        uint8_t *txb_entropy_ctx;

        // Quantizer setings
        // These are used/accessed only in the quantization process
        // RDO does not / must not depend on any of these values
        // All values below share the coefficient scale/shift used in TX
        const int16_t *quant_fp_qtx;
        const int16_t *round_fp_qtx;
        const int16_t *quant_qtx;
        const int16_t *quant_shift_qtx;
        const int16_t *zbin_qtx;
        const int16_t *round_qtx;
        const int16_t *dequant_qtx;
*/
} MacroBlockPlane;

// coding_unit.h:120-145 - the MINIMAL IntraBcContext field set the extracted
// bodies touch (rdmult / best_mv / xd / hash_value_buffer are NOT consumed
// by any extracted span and are dropped; every remaining field keeps its
// verbatim reference name and order).
typedef struct IntraBcContext {
    struct MacroBlockDPlane xdplane[MAX_PLANES];
    struct MacroBlockPlane  plane[MAX_PLANES];
    MvLimits                mv_limits;
    int                     errorperbit;
    // Store the second best motion vector during full-pixel motion search
    Mv           second_best_mv;
    int*         nmv_vec_cost;
    const int**  mv_cost_stack;
    // use approximate rate for inter cost (set at pic-level b/c some pic-level initializations will
    // be removed)
    uint8_t approx_inter_rate;
} IntraBcContext;

// av1me.h:32-41 (verbatim).
typedef struct SearchSite {
    Mv  mv;
    int offset;
} SearchSite;

typedef struct SearchSiteConfig {
    SearchSite ss[8 * MAX_MVSEARCH_STEPS + 1];
    int        ss_count;
    int        searches_per_step;
} SearchSiteConfig;

// av1me.h:48-67 (verbatim) - the variance-vtable typedefs. The extracted
// bodies consume sdf / vf / svf / sdx4df; the OBMC members are part of the
// reference struct text and stay (the vtable is populated by the driver).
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

// mcomp.h:29-49 (verbatim) - MV_COST_TYPE + svt_mv_cost_param. UENUM1BYTE
// expands to nothing extra here (definitions.h:291-293) - the shim defines
// the macro BEFORE this text in the generated file if the enum text carries
// it; here the enum text is emitted with UENUM1BYTE(MV_COST_TYPE) intact.
#define UENUM1BYTE(enumvar) \
    ;                       \
    typedef uint8_t enumvar

// mcomp.h:54-59 (verbatim).
typedef struct svt_buf_2d {
    uint8_t* buf;
    int      width;
    int      height;
    int      stride;
} svt_buf_2d;

// mcomp.h:61-67 (verbatim).
typedef struct {
    // The reference buffer
    svt_buf_2d* ref;

    // The source and predictors/mask used by translational search
    svt_buf_2d* src;
} MSBuffers;

// mcomp.h:72-83 - the MINIMAL SUBPEL_SEARCH_VAR_PARAMS field set the
// extracted svt_estimated_pref_error body touches (vfp + ms_buffers;
// subpel_search_type / w / h / bias_fp are read only by the PARKED
// upsampled-pref-error / check_better spans - not carried).
typedef struct {
    const AomVarianceFnPtr* vfp;

    // Source and reference buffers
    MSBuffers ms_buffers;
} SUBPEL_SEARCH_VAR_PARAMS;

#endif  // SVTD_A3M_SHIMS_H
