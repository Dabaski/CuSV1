// tools/golden_gen/a3w_shims.h
// Plumbing-only shims for the verbatim SVT extracts in svt_a3w_gen.c (the
// A3 golden world: warped_motion.c + ransac.c + the inter_prediction.c
// scale/wedge pure spans + the enc_inter_prediction.c model_rd spans).
// Same discipline as a3m_shims.h: every shim cites its SVT header, all
// structs are the MINIMAL field sets the extracted function bodies touch,
// with VERBATIM reference field names. No arithmetic beyond what the cited
// SVT text itself carries.
#ifndef SVTD_A3W_SHIMS_H
#define SVTD_A3W_SHIMS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <assert.h>
#include <limits.h>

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

// definitions.h:491-499 - the EB_ALIGN dispatch collapses to the MSVC branch
// on this build.
#define EB_ALIGN(n) __declspec(align(n))

// ROUND_POWER_OF_TWO family (definitions.h:457-468, verbatim).
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO(-(value), (n)) : ROUND_POWER_OF_TWO((value), (n)))
#define ROUND_POWER_OF_TWO_64(value, n) (((value) + ((((int64_t)1 << (n)) >> 1))) >> (n))
#define ROUND_POWER_OF_TWO_SIGNED_64(value, n) \
    (((value) < 0) ? -ROUND_POWER_OF_TWO_64(-(value), (n)) : ROUND_POWER_OF_TWO_64((value), (n)))

// utility.h:101 (verbatim).
#define CLIP3(min_val, max_val, a) (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))

// filter.h:22-32 + inter_prediction.h:27-29 + definitions.h:435/:430 - the
// scaling/interpolation constants the extracted spans consume.
#define FILTER_BITS 7
#define SUBPEL_BITS 4
#define SUBPEL_SHIFTS (1 << SUBPEL_BITS)
#define SCALE_SUBPEL_BITS 10
#define SCALE_SUBPEL_SHIFTS (1 << SCALE_SUBPEL_BITS)
#define SCALE_EXTRA_BITS (SCALE_SUBPEL_BITS - SUBPEL_BITS)
#define SCALE_SUBPEL_SHIFTS2 SCALE_SUBPEL_SHIFTS  // (unused alias; keeps the name set explicit)
#define REF_SCALE_SHIFT 14
#define REF_NO_SCALE (1 << REF_SCALE_SHIFT)
#define REF_INVALID_SCALE -1
#define DIST_PRECISION_BITS 4
#define MAX_FRAME_DISTANCE ((1 << 5) - 1)  // definitions.h:383-384

// AV1_PROB_COST_SHIFT (md_rate_estimation.h:29) - consumed by the model_rd
// spans.
#define AV1_PROB_COST_SHIFT 9

// warped_motion.h:22-35 (verbatim) - the warp model precision constants.
#define WARPEDMODEL_PREC_BITS 16
#define WARPEDMODEL_TRANS_CLAMP (128 << WARPEDMODEL_PREC_BITS)
#define WARPEDMODEL_NONDIAGAFFINE_CLAMP (1 << (WARPEDMODEL_PREC_BITS - 3))
#define WARPEDPIXEL_PREC_BITS 6
#define WARPEDPIXEL_PREC_SHIFTS (1 << WARPEDPIXEL_PREC_BITS)
#define WARP_PARAM_REDUCE_BITS 6
#define WARPEDDIFF_PREC_BITS (WARPEDMODEL_PREC_BITS - WARPEDPIXEL_PREC_BITS)

// warped_motion.c:291-293 (verbatim) - the div_lut precision constants.
#define DIV_LUT_PREC_BITS 14
#define DIV_LUT_BITS 8
#define DIV_LUT_NUM (1 << DIV_LUT_BITS)

// definitions.h:338/:353-354/:447 - MAX_SB_SIZE_LOG2 / MI_SIZE /
// LEAST_SQUARES_SAMPLES_MAX_BITS (verbatim).
#define MAX_SB_SIZE_LOG2 7
#define MI_SIZE_LOG2 2
#define MI_SIZE (1 << MI_SIZE_LOG2)
#define LEAST_SQUARES_SAMPLES_MAX_BITS 3

// definitions.h:1260 / inter_prediction.c constants - the wedge weights.
#define WEDGE_WEIGHT_BITS 6
#define MAX_MASK_VALUE (1 << WEDGE_WEIGHT_BITS)

// ---------------------------------------------------------------------
// Enums + structs, verbatim orders.
// ---------------------------------------------------------------------

// definitions.h:883-905 (verbatim order).
typedef enum {
    BLOCK_4X4, BLOCK_4X8, BLOCK_8X4, BLOCK_8X8, BLOCK_8X16, BLOCK_16X8,
    BLOCK_16X16, BLOCK_16X32, BLOCK_32X16, BLOCK_32X32, BLOCK_32X64,
    BLOCK_64X32, BLOCK_64X64, BLOCK_64X128, BLOCK_128X64, BLOCK_128X128,
    BLOCK_4X16, BLOCK_16X4, BLOCK_8X32, BLOCK_32X8, BLOCK_16X64, BLOCK_64X16,
    BLOCK_SIZES_ALL,
} BlockSize;

// definitions.h:1740-1748 (verbatim).
typedef enum TransformationType {
    IDENTITY    = 0, // identity transformation, 0-parameter
    TRANSLATION = 1, // translational motion 2-parameter
    ROTZOOM     = 2, // simplified affine with rotation + zoom only, 4-parameter
    AFFINE      = 3, // affine, 6-parameter
    TRANS_TYPES,
} TransformationType;

#define MAX_PARAMDIM 6

// definitions.h:1755-1760 (verbatim).
typedef struct WarpedMotionParams {
    TransformationType wmtype;
    int32_t            wmmat[MAX_PARAMDIM];
    int16_t            alpha, beta, gamma, delta;
    int8_t             invalid;
} WarpedMotionParams;

// definitions.h:291-293 (verbatim; empty on this build).
#define ATTRIBUTE_PACKED

// definitions.h:1238-1245 (verbatim).
typedef enum ATTRIBUTE_PACKED {
    COMPOUND_AVERAGE,
    COMPOUND_DISTWTD,
    COMPOUND_WEDGE,
    COMPOUND_DIFFWTD,
    COMPOUND_TYPES,
    MASKED_COMPOUND_TYPES = 2,
} CompoundType;
// definitions.h:1272 (verbatim).
#define COMPOUND_TYPE CompoundType

// definitions.h:658 + the ConvolveParams field set (definitions.h:660-671):
// the fields the extracted warp body touches, verbatim names. ConvBufType is
// uint16_t in this tree (definitions.h:658).
typedef uint16_t ConvBufType;
typedef struct ConvolveParams {
    ConvBufType* dst;  // scratch/compound buffer
    int32_t      dst_stride;
    int32_t      round_0;
    int32_t      round_1;
    int32_t      is_compound;
    int32_t      do_average;
    int32_t      use_jnt_comp_avg;
    int32_t      fwd_offset;
    int32_t      bck_offset;
} ConvolveParams;

// mv.h:42-49 (verbatim) - the Mv union (the l17 Mv twin's reference form).
typedef union Mv {
    struct {
        int16_t x;
        int16_t y;
    };

    uint32_t as_int; /* facilitates faster equality tests and copies */
} Mv;

// global_motion.h:26-29 / :38-42 (verbatim).
typedef struct {
    int x, y;
    int rx, ry;
} Correspondence;

typedef struct {
    double params[MAX_PARAMDIM];
    int*   inliers;
    int    num_inliers;
} MotionModel;

// ransac.h:22-34 (verbatim) + the RansacModelInfo vtable (:32-:60 minus the
// comment block - the comment is part of the reference text and is kept in
// the extract below instead).
#define MIN_INLIER_PROB 0.1

typedef struct {
    int    num_inliers;
    double sse;
    int*   inlier_indices;
} RANSAC_MOTION;

typedef bool (*FindTransformationFunc)(const Correspondence* points, const int* indices, int num_indices,
                                       double* params);
typedef void (*ScoreModelFunc)(const double* mat, const Correspondence* points, int numPoints, RANSAC_MOTION* model);

// ransac.h:38-60 (verbatim struct; the reference's comment block is part of
// the ransac_model_info extract context, not the struct).
typedef struct {
    FindTransformationFunc find_transformation;
    ScoreModelFunc         score_model;

    // The minimum number of points which can be passed to find_transformation
    // to generate a model.
    int minpts;
} RansacModelInfo;

// inter_prediction.h:50-55 - the SubpelParams field set (revert_scale_extra_bits).
typedef struct SubpelParams {
    int32_t subpel_x;
    int32_t subpel_y;
    int32_t xs;
    int32_t ys;
} SubpelParams;

// The svt_malloc.h allocator macros the extracted ransac body uses, shimmed
// as their plain libc forms (svt_malloc.h:219+; the NO_CHECK variants skip
// the accounting wrapper - the shim keeps exactly that behavior).
#define EB_MALLOC_ARRAY_NO_CHECK(pa, count) (pa = malloc((count) * sizeof(*(pa))))
#define EB_CALLOC_ARRAY_NO_CHECK(pa, count) (pa = calloc((count), sizeof(*(pa))))
#define EB_FREE_ARRAY(pa) free(pa)

// ransac.c:22-33 (verbatim values; defined once here - the reference file
// defines them in its own TU).
#define MAX_MINPTS 4
#define MAX_DEGENERATE_ITER 10
#define MINPTS_MULTIPLIER 5
#define INLIER_THRESHOLD_SQUARED 1.5625 /*(1.25 * 1.25)*/
#define NUM_TRIALS 20
#define NUM_REFINES 5
#define MIN_TRIALS 20

// RTCD name resolution (common_dsp_rtcd.h:1049): the reference's
// svt_warp_plane calls through the svt_av1_warp_affine function POINTER;
// the generator resolves it to the extracted C body (the shims.h precedent).
#define svt_av1_warp_affine svt_av1_warp_affine_c
#define svt_av1_highbd_warp_affine svt_av1_highbd_warp_affine_c

// inter_prediction.c:276-285 takes SeqHeader*; the extracted body reads only
// the two order_hint_info fields - the minimal carrier.
typedef struct SeqHeader {
    struct {
        int enable_order_hint;
        int order_hint_bits;
    } order_hint_info;
} SeqHeader;

// The ScaleFactors struct is extracted verbatim from definitions.h:1763-1771
// by extract_a3w.ps1 (it needs to be before the scale spans).

#endif  // SVTD_A3W_SHIMS_H
