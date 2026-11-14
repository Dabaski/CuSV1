#include <pd_driver.h>

#include <motion.h>

namespace pipeline {
namespace pd {

// early_hme_b64 (pd_process.c:405-:490), verbatim over the carrier.
void earlyHmeB64(const std::uint8_t* sixteenth_b64_buffer, std::uint32_t sixteenth_b64_buffer_stride,
                 std::uint8_t hme_search_method, std::int16_t org_x, std::int16_t org_y,
                 std::uint32_t block_width, std::uint32_t block_height, std::int16_t sa_width,
                 std::int16_t sa_height, const SixtPic& sixteenth_ref_pic, std::uint64_t* best_sad,
                 PdMv* sr_center) {
    // round up the search region width to nearest multiple of 8 because
    // the SAD calculation performance (for intrinsic functions) is the
    // same for search region width from 1 to 8
    sa_width = static_cast<std::int16_t>((sa_width + 7) & ~0x07);
    const std::int16_t pad_width = static_cast<std::int16_t>(sixteenth_ref_pic.border) - 1;
    const std::int16_t pad_height = static_cast<std::int16_t>(sixteenth_ref_pic.border) - 1;

    std::int16_t sa_origin_x = static_cast<std::int16_t>(-(sa_width >> 1));
    std::int16_t sa_origin_y = static_cast<std::int16_t>(-(sa_height >> 1));

    // Correct the left edge of the Search Area if it is not on the
    // reference picture. The sa_width shrink term is 0 after the
    // origin correction (the reference's own no-op quirk, kept).
    if (org_x + sa_origin_x < -pad_width) {
        sa_origin_x = static_cast<std::int16_t>(-pad_width - org_x);
        sa_width = static_cast<std::int16_t>(sa_width - (-pad_width - (org_x + sa_origin_x)));
    }

    // Correct the right edge of the Search Area if its not on the
    // reference picture.
    if (org_x + sa_origin_x > static_cast<std::int16_t>(sixteenth_ref_pic.width) - 1) {
        sa_origin_x = static_cast<std::int16_t>(
            sa_origin_x - ((org_x + sa_origin_x) - (static_cast<std::int16_t>(sixteenth_ref_pic.width) - 1)));
    }

    if (org_x + sa_origin_x + sa_width > static_cast<std::int16_t>(sixteenth_ref_pic.width)) {
        sa_width = static_cast<std::int16_t>(
            sa_width - ((org_x + sa_origin_x + sa_width) - sixteenth_ref_pic.width) < 1
                ? 1
                : sa_width - ((org_x + sa_origin_x + sa_width) - sixteenth_ref_pic.width));
    }
    // Constrain x_HME_L1 to be a multiple of 8 (round down as cropping
    // already performed).
    sa_width = static_cast<std::int16_t>(sa_width < 8 ? sa_width : sa_width & ~0x07);
    // Correct the top edge of the Search Area if it is not on the
    // reference picture.
    if (org_y + sa_origin_y < -pad_height) {
        sa_origin_y = static_cast<std::int16_t>(-pad_height - org_y);
        sa_height = static_cast<std::int16_t>(sa_height - (-pad_height - (org_y + sa_origin_y)));
    }

    // Correct the bottom edge of the Search Area if its not on the
    // reference picture.
    if (org_y + sa_origin_y > static_cast<std::int16_t>(sixteenth_ref_pic.height) - 1) {
        sa_origin_y = static_cast<std::int16_t>(
            sa_origin_y - ((org_y + sa_origin_y) - (static_cast<std::int16_t>(sixteenth_ref_pic.height) - 1)));
    }

    if (org_y + sa_origin_y + sa_height > static_cast<std::int16_t>(sixteenth_ref_pic.height)) {
        sa_height = static_cast<std::int16_t>(
            sa_height - ((org_y + sa_origin_y + sa_height) - sixteenth_ref_pic.height) < 1
                ? 1
                : sa_height - ((org_y + sa_origin_y + sa_height) - sixteenth_ref_pic.height));
    }

    // Move to the top left of the search region.
    const std::int16_t x_top_left_search_region = static_cast<std::int16_t>(org_x + sa_origin_x);
    const std::int16_t y_top_left_search_region = static_cast<std::int16_t>(org_y + sa_origin_y);
    const std::int32_t search_region_index =
        x_top_left_search_region + y_top_left_search_region * static_cast<std::int32_t>(sixteenth_ref_pic.y_stride);

    // Put the first search location into level0 results.
    motion::sadLoopKernel(
        sixteenth_b64_buffer,
        (hme_search_method == kFullSadSearch) ? sixteenth_b64_buffer_stride : sixteenth_b64_buffer_stride * 2,
        sixteenth_ref_pic.y_buffer + search_region_index,
        (hme_search_method == kFullSadSearch) ? sixteenth_ref_pic.y_stride : sixteenth_ref_pic.y_stride * 2,
        (hme_search_method == kFullSadSearch) ? block_height : block_height >> 1,
        block_width,
        /* results */
        best_sad,
        &sr_center->x,
        &sr_center->y,
        /* range */
        sixteenth_ref_pic.y_stride,
        0,  // skip search line
        sa_width,
        sa_height);

    *best_sad = (hme_search_method == kFullSadSearch) ? *best_sad
                                                      : *best_sad * 2;  // Multiply by 2 because considered
                                                                        // only ever other line

    sr_center->x = static_cast<std::int16_t>(sr_center->x + sa_origin_x);
    sr_center->x = static_cast<std::int16_t>(sr_center->x * 4);  // Multiply by 4 because operating
                                                                 // on 1/4 resolution
    sr_center->y = static_cast<std::int16_t>(sr_center->y + sa_origin_y);
    sr_center->y = static_cast<std::int16_t>(sr_center->y * 4);  // Multiply by 4 because operating
                                                                 // on 1/4 resolution
}

// mrp_detector_hme_level0 (pd_process.c:494-:532), verbatim over the
// carrier. sr_center persists across the b64 blocks exactly as the
// reference's loop-scoped Mv.
std::uint64_t mrpDetectorHmeLevel0(const MrpDetectorCarrier& c) {
    std::int16_t sa_width = 8;
    std::int16_t sa_height = 8;
    PdMv sr_center{};  // {.as_int = 0}
    const std::uint8_t hme_search_method = kFullSadSearch;
    const std::uint32_t pic_width_in_b64 = (c.aligned_width + c.b64_size - 1) / c.b64_size;
    const std::uint32_t pic_height_in_b64 = (c.aligned_height + c.b64_size - 1) / c.b64_size;
    std::uint64_t tot_dist = 0;

    for (std::uint32_t y_b64_idx = 0; y_b64_idx < pic_height_in_b64; ++y_b64_idx) {
        for (std::uint32_t x_b64_idx = 0; x_b64_idx < pic_width_in_b64; ++x_b64_idx) {
            std::uint64_t hme_level0_sad = (std::uint64_t)~0;
            const std::uint32_t b64_origin_x = x_b64_idx * 64;
            const std::uint32_t b64_origin_y = y_b64_idx * 64;

            const std::uint32_t buffer_index = (b64_origin_y >> 2) * c.src_sixt.y_stride + (b64_origin_x >> 2);

            earlyHmeB64(c.src_sixt.y_buffer + buffer_index,
                        c.src_sixt.y_stride,
                        hme_search_method,
                        static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_x)) >> 2),
                        static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_y)) >> 2),
                        16,
                        16,
                        sa_width,
                        sa_height,
                        c.ref_sixt,
                        &hme_level0_sad,
                        &sr_center);

            tot_dist += hme_level0_sad;
        }
    }

    return tot_dist;
}

}  // namespace pd
}  // namespace pipeline
