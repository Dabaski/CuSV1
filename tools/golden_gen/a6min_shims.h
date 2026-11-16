// a6min_shims.h - plumbing-only shims for the A6 minimal golden generator
// (main_a6min.c + svt_a6min_gen.c). Same discipline as a8_shims.h: typedefs,
// macro resolutions and the minimal carrier structs the extracted SVT
// functions reference. NO ARITHMETIC lives here - every computation under
// test is extracted verbatim into svt_a6min_gen.c.
//
// Scope: block_structures.c/.h only (the tile setters, tile_log2 and the
// four block-mode predicates). Provenance cited per symbol below.
#ifndef A6MIN_SHIMS_H
#define A6MIN_SHIMS_H

#include <assert.h>
#include <stdint.h>

// definitions.h:26-34 (the inline shim family; inlining is a hint only).
#define INLINE inline
// definitions.h:535-539 (AOM_INLINE flattened for the generator host).
#define AOM_INLINE inline

// definitions.h:1001-1002 (AOMMIN; consumed by both tile setters).
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))

// definitions.h:1358-1375 (the MvReferenceFrame ordinals the predicates
// compare against; the full range is enumerated by the drive).
#define INTRA_FRAME 0
#define LAST_FRAME 1
#define LAST2_FRAME 2
#define LAST3_FRAME 3
#define GOLDEN_FRAME 4
#define BWDREF_FRAME 5
#define ALTREF2_FRAME 6
#define ALTREF_FRAME 7
#define NONE_FRAME (-1)

// EbConfigMacros.h:186-:188 / :213-:215 (the pinned build: neither
// RTC_BUILD nor MINIMAL_BUILD, so both gates are live at 1).
#define CONFIG_ENABLE_INTER_COMPOUND 1
#define CONFIG_ENABLE_INTRA_BC 1

// block_structures.h:27-34 (verbatim field set).
typedef struct TileInfo {
    int32_t mi_row_start;
    int32_t mi_row_end;
    int32_t mi_col_start;
    int32_t mi_col_end;
    int32_t tg_horz_boundary;
    int32_t tile_row;
    int32_t tile_col;
    int32_t tile_rs_index;
} TileInfo;

// av1_structs.h:287-:337 (the consumed window: the setters read tile_cols /
// tile_rows and the two start-mi arrays).
typedef struct TilesInfo {
    uint8_t tile_cols;
    uint8_t tile_rows;
    const uint16_t* tile_col_start_mi;
    const uint16_t* tile_row_start_mi;
} TilesInfo;

// block_structures.h:36-95 (the consumed window: the four predicates read
// ref_frame[0..1] and use_intrabc only).
typedef struct BlockModeInfo {
    int32_t ref_frame[2];
    unsigned use_intrabc : 1;
} BlockModeInfo;

#endif
