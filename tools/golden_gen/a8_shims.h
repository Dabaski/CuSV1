// a8_shims.h - plumbing-only shims for the A8 golden generator (main_a8.c +
// svt_a8_gen.c). Same discipline as rc_shims.h/shims.h: typedefs, macro
// resolutions and minimal carrier structs carrying exactly the fields the
// extracted SVT functions reference. NO ARITHMETIC lives here - every
// computation under test is extracted verbatim into svt_a8_gen.c.
//
// Provenance: every shim cites its SVT header. The carrier structs mirror
// LoopFilterThresh / LoopFilterInfoN (definitions.h:1678-1687),
// CdefList (definitions.h:286-288) and the BlockSize values the CDEF kernels
// compare (definitions.h:883-886).
#ifndef A8_SHIMS_H
#define A8_SHIMS_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// definitions.h:26-34: the inline shim family (rc_shims.h precedent -
// `static INLINE` extracts need the expansion; inlining is a hint only).
#ifdef _WIN32
#define inline __inline
#endif
#define INLINE inline

// definitions.h:535-539 (AOM_INLINE / AOM_FORCE_INLINE: the MSVC __inline
// branches flattened to plain inline; inlining is a hint only).
#define AOM_INLINE inline
#define AOM_FORCE_INLINE inline

// ---------------------------------------------------------------------------
// Macros (verbatim values, cited headers)
// ---------------------------------------------------------------------------
// definitions.h:1001-1002 (AOMMIN/AOMMAX; consumed by constrain and the CDEF
// filter kernels).
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))
// definitions.h:457 (filter4/filter8/filter14 outer-tap rounds).
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))
// definitions.h:486-491 (both compiler branches verbatim; the generator
// builds with MSVC, the #else covers non-MSVC generator hosts).
#if defined(_MSC_VER)
#define DECLARE_ALIGNED(n, typ, val) __declspec(align(n)) typ val
#else
#define DECLARE_ALIGNED(n, typ, val) typ val __attribute__((aligned(n)))
#endif
// definitions.h:1652-1653.
#define MAX_LOOP_FILTER 63
#define SIMD_WIDTH 16
// definitions.h:338 + definitions.h:996.
#define MAX_SB_SIZE_LOG2 7
#define ALIGN_POWER_OF_TWO(value, n) (((value) + ((1 << (n)) - 1)) & ~((1 << (n)) - 1))
// cdef.h:21-23/:27/:34/:37/:40 (verbatim macro bodies; CDEF_STRENGTH_BITS /
// CDEF_PRI_STRENGTHS are search-side, not kernel-side, and stay unpulled).
#define CDEF_SEC_STRENGTHS 4
#define CDEF_NBLOCKS ((1 << MAX_SB_SIZE_LOG2) / 8)
#define CDEF_VBORDER (3)
#define CDEF_HBORDER (8)
#define CDEF_BSTRIDE ALIGN_POWER_OF_TWO((1 << MAX_SB_SIZE_LOG2) + 2 * CDEF_HBORDER, 3)
// Value is chosen so that memset can be used in cdef_seg_search().  Must be a large
// int16_t value.
#define CDEF_VERY_LARGE ((uint8_t)~0 >> 1 | ((uint8_t)~0 >> 1) << 8)

// ---------------------------------------------------------------------------
// Enums / carrier structs - the consumed-field walls. Plumbing only.
// ---------------------------------------------------------------------------

// definitions.h:883-886 (BLOCK_4X4..BLOCK_8X8 - the four values the CDEF
// kernels compare bsize against; minimal enum, the kernels use equality
// against these four only).
typedef enum {
    BLOCK_4X4,
    BLOCK_4X8,
    BLOCK_8X4,
    BLOCK_8X8
} BlockSize;

// definitions.h:286-288.
typedef struct CdefList {
    uint8_t by;
    uint8_t bx;
} CdefList;

// definitions.h:1678-1687, the lfthr carrier only (the lvl member is the
// loop_filter_frame_init driver's - svt_aom_update_sharpness never reads
// it, so the minimal carrier omits it).
typedef struct LoopFilterThresh {
    DECLARE_ALIGNED(SIMD_WIDTH, uint8_t, mblim[SIMD_WIDTH]);
    DECLARE_ALIGNED(SIMD_WIDTH, uint8_t, lim[SIMD_WIDTH]);
    DECLARE_ALIGNED(SIMD_WIDTH, uint8_t, hev_thr[SIMD_WIDTH]);
} LoopFilterThresh;

typedef struct LoopFilterInfoN {
    LoopFilterThresh lfthr[MAX_LOOP_FILTER + 1];
} LoopFilterInfoN;

// RTCD name resolutions (shims.h precedent): the extracted list walkers call
// the dispatch-table names; the golden resolves them to the _c kernels
// extracted below.
#define svt_aom_cdef_find_dir svt_aom_cdef_find_dir_c
#define svt_aom_cdef_find_dir_dual svt_aom_cdef_find_dir_dual_c
#define svt_aom_cdef_find_dir_8bit svt_aom_cdef_find_dir_8bit_c
#define svt_aom_cdef_find_dir_dual_8bit svt_aom_cdef_find_dir_dual_8bit_c

#endif  // A8_SHIMS_H
