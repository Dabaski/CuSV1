// l6_pipeline - the pd_process.c carrier-able drivers (A6, PD6+).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/pd_process.c (the spans
// cited per function below). The struct-free convention (PO1/SRC1/A6C and
// the RE8A DeblockContext / EMC1 carrier precedents): every wall the
// ported spans consume travels as a carrier struct with the reference
// field names; the bodies are verbatim.
//
// The pure helpers already landed in pd_helpers (PD1-PD5) are NOT
// re-ported here; the drivers below are the composition/arithmetic spans
// the A6P park list deferred.
#pragma once

#include <cstdint>

#include <pd_helpers.h>

namespace pipeline {
namespace pd {

// definitions.h:1805-:1806 the HME search-method scalars.
constexpr std::uint8_t kSubSadSearch = 0;
constexpr std::uint8_t kFullSadSearch = 1;

// The EbPictureBufferDesc window early_hme_b64 consumes on a downsampled
// picture: the luma plane pointer + stride + dimensions + border. The
// "sixteenth" DS picture is at max_input_luma >> 2 with border
// b64_size >> 2 (reference_object.c:270-:275).
struct SixtPic {
    const std::uint8_t* y_buffer;
    std::uint32_t y_stride;
    std::int32_t width;
    std::int32_t height;
    std::int32_t border;
};

// The Mv fields early_hme_b64 consumes (the A3M Mv x/y, duplicated - the
// as_int machinery is not consumed here).
struct PdMv {
    std::int16_t x;
    std::int16_t y;
};

// early_hme_b64 (pd_process.c:405-:490): the search-area clamp arithmetic
// + the svt_sad_loop_kernel call (the landed l5 sadLoopKernel) + the
// 1/4-resolution MV fold. best_sad is the kernel's in/out minimum;
// sr_center accumulates exactly as the reference's caller-owned Mv.
void earlyHmeB64(const std::uint8_t* sixteenth_b64_buffer, std::uint32_t sixteenth_b64_buffer_stride,
                 std::uint8_t hme_search_method, std::int16_t org_x, std::int16_t org_y,
                 std::uint32_t block_width, std::uint32_t block_height, std::int16_t sa_width,
                 std::int16_t sa_height, const SixtPic& sixteenth_ref_pic, std::uint64_t* best_sad,
                 PdMv* sr_center);

// The ppcs/scs window mrp_detector_hme_level0 (:494-:532) consumes:
// aligned_width/height + scs b64_size + the two 1/4-DS pictures (the
// ppcs pa-ref object's and the ref's).
struct MrpDetectorCarrier {
    std::uint32_t aligned_width;
    std::uint32_t aligned_height;
    std::uint32_t b64_size;
    SixtPic src_sixt;
    SixtPic ref_sixt;
};

// mrp_detector_hme_level0 (pd_process.c:494-:532): the total HME-L0 SAD
// between the current frame's 1/4-DS picture and the reference's.
std::uint64_t mrpDetectorHmeLevel0(const MrpDetectorCarrier& c);

}  // namespace pd
}  // namespace pipeline
