// l14_utility - the av1_common.h pure surface (A13, AC1): the SEGMENT_*
// geometry macros and the Wiener/selfguided control-struct shapes.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/av1_common.h.
// Av1Common itself is PARKED named: it threads Yv12BufferConfig,
// PictureControlSet*, FrameSize and TilesInfo (the restoration/tile
// walls); the landed A8 restoration pick already carries its own
// carriers. The SEGMENT_* macros are LIVE in the reference
// (cdef_process.c:300-:304, me_process.c:147-:150).
#pragma once

#include <cstdint>

namespace l14_utility {

// SEGMENT_ROW_COMPLETION_TEST - av1_common.h:23-:24 verbatim: the mask
// band at [row_index*width, +width) equals the all-ones band of width
// bits.
constexpr bool segmentRowCompletionTest(std::uint64_t mask, std::uint32_t row_index, std::uint32_t width) {
    return (((mask >> (row_index * width)) & ((1ull << width) - 1)) == ((1ull << width) - 1));
}

// SEGMENT_CONVERT_IDX_TO_XY - av1_common.h:25-:28 verbatim: raster index
// to (x, y) at a segment width.
inline void segmentConvertIdxToXY(std::uint32_t index, std::uint32_t& x, std::uint32_t& y,
                                  std::uint32_t pic_width_in_sb) {
    y = index / pic_width_in_sb;
    x = index - y * pic_width_in_sb;
}

// SEGMENT_START_IDX - av1_common.h:29 verbatim.
constexpr std::uint32_t segmentStartIdx(std::uint32_t index, std::uint32_t pic_size_in_sb,
                                        std::uint32_t num_of_seg) {
    return ((index * pic_size_in_sb) / num_of_seg);
}

// SEGMENT_END_IDX - av1_common.h:30 verbatim.
constexpr std::uint32_t segmentEndIdx(std::uint32_t index, std::uint32_t pic_size_in_sb,
                                      std::uint32_t num_of_seg) {
    return (((index + 1) * pic_size_in_sb) / num_of_seg);
}

// WnFilterCtrls - av1_common.h:32-:45 verbatim (the Wiener search
// controls; the restoration pick consumes these as control scalars).
struct WnFilterCtrls {
    bool enabled;
    // [1-3], 1 is Y-7tap, UV-5tap; 2 is Y-5tap, UV-5tap; 3 is Y-3tap, UV-3tap
    std::uint8_t filter_tap_lvl;
    bool use_refinement;       // If true, perform a refinement search around initial filter coeff values
    bool max_one_refinement_step;  // Limit refinement search to one step
    // Skip coeff generation and use the filter params from the colocated
    // rest. unit on the previous frame, if available, else generate new
    bool use_prev_frame_coeffs;
    bool use_chroma;
};

// SgFilterCtrls - av1_common.h:47-:56 verbatim (the selfguided search
// controls; PLANE_TYPES = 2).
struct SgFilterCtrls {
    bool enabled;
    // There are 16 possible combinations to test indexed from 0..15
    std::int8_t start_ep[2];  // search start     index
    std::int8_t end_ep[2];    // search end       index (search stops at end-1)
    std::int8_t ep_inc[2];    // search increment index
    std::int8_t refine[2];    // refinement for alpha/beta   1:do the refinment  0:no refinement
    bool use_chroma;
};

}  // namespace l14_utility
