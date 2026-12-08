#pragma once

#include <cstdint>

// W23/A8 (coverage-only): 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/super_res.c:
//   calculate_scaled_size_helper :51-:70,
//   av1_get_upscale_convolve_step :73-:75,
//   get_upscale_convolve_x0 :77-:82,
//   av1_convolve_horiz_rs_c :85-:105,
//   av1_highbd_convolve_horiz_rs_c :108-:128,
//   upscale_normative_rect :131-:190,
//   highbd_upscale_normative_rect :193-:254,
//   svt_av1_upscale_normative_rows :257-:337.
// The normative filter table svt_av1_resize_filter_normative
// (super_res.c:20-:47) is NOT re-charged here: it landed via AN21
// (l11_resize/resize.cpp:17); the port threads the table as a parameter
// (named deviation).
// Named deviations: the rect tmp buffers are std::vector (the reference
// mallocs/frees per call - the grain.h:57-:61 precedent); the tile walker's
// svt_av1_tile_set_col (block_structures.c:25-:32, landed in l6_pipeline
// but not linkable from l10) is threaded as the tileColStartMi carrier and
// inlined in upscaleNormativeRows with the citation.
// The reference's CONFIG_ENABLE_RESIZE-off branch (super_res.c:259-:265)
// is not ported: the port always builds the live path.

namespace l10_filters {

namespace super_res {

// The super-res constants of the reference headers, verbatim values
// (super_res.h:20-:26).
constexpr std::int32_t rsSubpelBits = 6;
constexpr std::int32_t rsSubpelMask = (1 << rsSubpelBits) - 1;
constexpr std::int32_t rsScaleSubpelBits = 14;
constexpr std::int32_t rsScaleSubpelMask = (1 << rsScaleSubpelBits) - 1;
constexpr std::int32_t rsScaleExtraBits = rsScaleSubpelBits - rsSubpelBits;
constexpr std::int32_t rsScaleExtraOff = 1 << (rsScaleExtraBits - 1);
constexpr std::int32_t upscaleNormativeTaps = 8;
// super_res.c:18 (#define FILTER_BITS 7).
constexpr std::int32_t filterBits = 7;
// definitions.h:353 (MI_SIZE_LOG2), :1430 (SCALE_NUMERATOR),
// :1435 (SCALE_DENOMINATOR_MAX), :1436 (SCALE_THREE_QUATER).
constexpr std::int32_t miSizeLog2 = 2;
constexpr std::int32_t scaleNumerator = 8;
constexpr std::int32_t scaleDenominatorMax = 16;
constexpr std::int32_t scaleThreeQuater = 17;
// EbSvtAv1Formats.h:102 (EB_EIGHT_BIT).
constexpr std::int32_t ebEightBit = 8;

// The frame-walker carrier (super_res.c:257-:275): one named field per
// consumed reference field. The reference reads these through
// Av1Common::frm_size / tiles_info / mi_cols and calls
// svt_av1_tile_set_col per tile column; the port threads the same values.
struct UpscaleRowsWalls {
    std::int32_t frameWidth;            // cm->frm_size.frame_width (:267)
    std::int32_t superresUpscaledWidth; // cm->frm_size.superres_upscaled_width (:268)
    std::int32_t superresDenom;         // cm->frm_size.superres_denominator (:269)
    std::int32_t miCols;                // cm->mi_cols (:275)
    std::int32_t tileCols;              // cm->tiles_info.tile_cols (:274)
    const std::int32_t* tileColStartMi; // cm->tiles_info.tile_col_start_mi (:275)
};

// calculate_scaled_size_helper (super_res.c:51-:70).
void calculateScaledSizeHelper(std::uint16_t* dim, std::uint8_t denom);

// av1_get_upscale_convolve_step (super_res.c:73-:75) and
// get_upscale_convolve_x0 (super_res.c:77-:82); both static in the
// reference, exposed for direct range enumeration (named deviation).
int getUpscaleConvolveStep(int inLength, int outLength);
int getUpscaleConvolveX0(int inLength, int outLength, int xStepQn);

// av1_convolve_horiz_rs_c (super_res.c:85-:105) and the highbd twin
// av1_highbd_convolve_horiz_rs_c (super_res.c:108-:128); both static in
// the reference. The xFilters parameter carries the normative table
// (landed via AN21, not re-charged here).
void convolveHorizRs(const std::uint8_t* src, int srcStride, std::uint8_t* dst, int dstStride, int w, int h,
                     const std::int16_t* xFilters, int x0Qn, int xStepQn);
void highbdConvolveHorizRs(const std::uint16_t* src, int srcStride, std::uint16_t* dst, int dstStride, int w, int h,
                           const std::int16_t* xFilters, int x0Qn, int xStepQn, int bd);

// upscale_normative_rect (super_res.c:131-:190) and the highbd twin
// highbd_upscale_normative_rect (super_res.c:193-:254). The reference's
// input is `const uint8_t* const` and the border save/fill/restore casts
// it away (:149-:156 / :212-:219); the port keeps the same cast.
void upscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output,
                          int height2, int width2, int outStride, int xStepQn, int x0Qn, int padLeft, int padRight,
                          const std::int16_t* xFilters);
void highbdUpscaleNormativeRect(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output,
                                int height2, int width2, int outStride, int xStepQn, int x0Qn, int padLeft,
                                int padRight, int bd, const std::int16_t* xFilters);

// svt_av1_upscale_normative_rows (super_res.c:257-:337; the svt_av1_
// prefix stripped per the port convention).
void upscaleNormativeRows(const UpscaleRowsWalls& walls, const std::uint8_t* src, int srcStride, std::uint8_t* dst,
                          int dstStride, int rows, int subX, int bd, bool is16bitPipeline,
                          const std::int16_t* xFilters);

} // namespace super_res
} // namespace l10_filters