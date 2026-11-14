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

// dg_detector_hme_level0 (pd_process.c:534-:630), verbatim over the
// carrier; the mutex pairs and the frame_done_sem post are no-ops (the
// named deviation in the header).
void dgDetectorHmeLevel0(const DgPcs& pcs, std::uint32_t seg_idx) {
    const SixtPic& src_sixt_ds_pic = pcs.src_sixt;
    const SixtPic& ref_sixt_ds_pic = pcs.dg_ref_sixt;

    const std::int16_t sa_width = pcs.input_resolution <= kInputSize360pRange ? 16
        : pcs.input_resolution <= kInputSize480pRange                         ? 64
                                                                              : 128;
    const std::int16_t sa_height = pcs.input_resolution <= kInputSize360pRange ? 16
        : pcs.input_resolution <= kInputSize480pRange                          ? 64
                                                                               : 128;

    std::uint64_t hme_level0_sad = (std::uint64_t)~0;
    PdMv sr_center{};  // {.as_int = 0}

    const std::uint8_t hme_search_method = kFullSadSearch;

    // determine the starting and ending block for each segment
    const std::uint32_t pic_width_in_b64 = (pcs.aligned_width + pcs.b64_size - 1) / pcs.b64_size;
    const std::uint32_t pic_height_in_b64 = (pcs.aligned_height + pcs.b64_size - 1) / pcs.b64_size;
    const std::uint32_t y_seg_idx = seg_idx / pcs.me_segments_column_count;
    const std::uint32_t x_seg_idx = seg_idx - y_seg_idx * pcs.me_segments_column_count;
    const std::uint32_t x_b64_start_idx = (x_seg_idx * pic_width_in_b64) / pcs.me_segments_column_count;
    const std::uint32_t x_b64_end_idx = ((x_seg_idx + 1) * pic_width_in_b64) / pcs.me_segments_column_count;
    const std::uint32_t y_b64_start_idx = (y_seg_idx * pic_height_in_b64) / pcs.me_segments_row_count;
    const std::uint32_t y_b64_end_idx = ((y_seg_idx + 1) * pic_height_in_b64) / pcs.me_segments_row_count;

    for (std::uint32_t y_b64_idx = y_b64_start_idx; y_b64_idx < y_b64_end_idx; ++y_b64_idx) {
        for (std::uint32_t x_b64_idx = x_b64_start_idx; x_b64_idx < x_b64_end_idx; ++x_b64_idx) {
            const std::uint32_t b64_origin_x = x_b64_idx * 64;
            const std::uint32_t b64_origin_y = y_b64_idx * 64;

            const std::uint32_t buffer_index = (b64_origin_y >> 2) * src_sixt_ds_pic.y_stride + (b64_origin_x >> 2);

            hme_level0_sad = (std::uint64_t)~0;
            earlyHmeB64(src_sixt_ds_pic.y_buffer + buffer_index,
                        src_sixt_ds_pic.y_stride,
                        hme_search_method,
                        static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_x)) >> 2),
                        static_cast<std::int16_t>((static_cast<std::int16_t>(b64_origin_y)) >> 2),
                        16,
                        16,
                        sa_width,
                        sa_height,
                        ref_sixt_ds_pic,
                        &hme_level0_sad,
                        &sr_center);

            // lock the dg metrics calculation using a mutex, only one
            // segment can modify the data at a time (the port's no-op)
            pcs.dg->metrics.tot_dist += hme_level0_sad;

            pcs.dg->metrics.tot_cplx += (hme_level0_sad > (16 * 16 * 30));
            pcs.dg->metrics.tot_active += ((sr_center.x < 0 ? -sr_center.x : sr_center.x) > 0 ||
                                           (sr_center.y < 0 ? -sr_center.y : sr_center.y) > 0);
            if (y_b64_idx < pic_height_in_b64 / 2) {
                if (sr_center.y > 0) {
                    --pcs.dg->metrics.sum_in_vectors;
                } else if (sr_center.y < 0) {
                    ++pcs.dg->metrics.sum_in_vectors;
                }
            } else if (y_b64_idx > pic_height_in_b64 / 2) {
                if (sr_center.y > 0) {
                    ++pcs.dg->metrics.sum_in_vectors;
                } else if (sr_center.y < 0) {
                    --pcs.dg->metrics.sum_in_vectors;
                }
            }

            // Does the col vector point inwards or outwards?
            if (x_b64_idx < pic_width_in_b64 / 2) {
                if (sr_center.x > 0) {
                    --pcs.dg->metrics.sum_in_vectors;
                } else if (sr_center.x < 0) {
                    ++pcs.dg->metrics.sum_in_vectors;
                }
            } else if (x_b64_idx > pic_width_in_b64 / 2) {
                if (sr_center.x > 0) {
                    ++pcs.dg->metrics.sum_in_vectors;
                } else if (sr_center.x < 0) {
                    --pcs.dg->metrics.sum_in_vectors;
                }
            }
        }
    }
    ++pcs.dg->metrics.seg_completed;
    // The frame_done_sem post when seg_completed reaches the segment
    // total is the caller's (named deviation).
}

// early_hme (pd_process.c:632-:685), verbatim over the carrier; the
// CONFIG_SINGLE_THREAD_KERNEL fork is the pinned build's live branch
// and the FIFO dispatch + semaphore are the named walls.
void earlyHme(EarlyHmeCtx* ctx, const EarlyHmePcs& src_pcs, const SixtPic& ref_sixt) {
    // store the ref pic so it can be used by dg detector when the src
    // picture is sent to the motion estimation kernel
    src_pcs.dg->ref_sixt = ref_sixt;

    const std::uint16_t dg_detector_seg_total_count =
        static_cast<std::uint16_t>(src_pcs.me_segments_column_count) *
        static_cast<std::uint16_t>(src_pcs.me_segments_row_count);
    // reset all metrics for the frame, must be performed here since the
    // frame can be used again in a future comparison
    src_pcs.dg->metrics.seg_completed = 0;
    src_pcs.dg->metrics.sum_in_vectors = 0;
    src_pcs.dg->metrics.tot_dist = 0;
    src_pcs.dg->metrics.tot_cplx = 0;
    src_pcs.dg->metrics.tot_active = 0;

    // ST mode: run DG detector segments inline (the pinned build's
    // CONFIG_SINGLE_THREAD_KERNEL branch at scs->lp == 1; the MT FIFO
    // dispatch of TASK_DG_DETECTOR_HME is the parked wall - the metric
    // outcome is identical, the integer accumulation is
    // order-independent). The frame_done_sem block is implicit.
    {
        DgPcs pcs{};
        pcs.input_resolution = src_pcs.input_resolution;
        pcs.aligned_width = src_pcs.aligned_width;
        pcs.aligned_height = src_pcs.aligned_height;
        pcs.b64_size = src_pcs.b64_size;
        pcs.me_segments_column_count = src_pcs.me_segments_column_count;
        pcs.me_segments_row_count = src_pcs.me_segments_row_count;
        pcs.src_sixt = src_pcs.src_sixt;
        pcs.dg_ref_sixt = ref_sixt;
        pcs.dg = src_pcs.dg;
        for (std::uint16_t seg_idx = 0; seg_idx < dg_detector_seg_total_count; ++seg_idx) {
            dgDetectorHmeLevel0(pcs, seg_idx);
        }
    }

    // 64x64 Block Loop
    const std::uint32_t pic_width_in_b64 = (src_pcs.aligned_width + 63) / 64;
    const std::uint32_t pic_height_in_b64 = (src_pcs.aligned_height + 63) / 64;

    ctx->mv_in_out_count = static_cast<std::int16_t>(src_pcs.dg->metrics.sum_in_vectors * 100 /
                                                     static_cast<int>(pic_height_in_b64 * pic_width_in_b64));
    ctx->norm_dist = src_pcs.dg->metrics.tot_dist / (pic_height_in_b64 * pic_width_in_b64);
    ctx->perc_cplx =
        static_cast<std::uint8_t>((src_pcs.dg->metrics.tot_cplx * 100) / (pic_height_in_b64 * pic_width_in_b64));
    ctx->perc_active =
        static_cast<std::uint8_t>((src_pcs.dg->metrics.tot_active * 100) / (pic_height_in_b64 * pic_width_in_b64));
}

// calc_mini_gop_activity (pd_process.c:687-:713), verbatim.
void calcMiniGopActivity(PdCtx* ctx, const MgActivityEnc& enc, std::uint64_t top_layer_idx,
                         std::uint64_t top_layer_dist, std::uint8_t top_layer_perc_active,
                         std::uint8_t top_layer_perc_cplx, std::uint64_t sub_layer_idx0,
                         std::uint64_t sub_layer_dist0, std::uint8_t sub_layer0_perc_active,
                         std::uint8_t sub_layer0_perc_cplx, std::uint64_t sub_layer_idx1,
                         std::uint64_t sub_layer_dist1, std::uint8_t sub_layer1_perc_active,
                         std::uint8_t sub_layer1_perc_cplx, std::int16_t top_layer_mv_in_out_count,
                         std::int16_t sub_layer_mv_in_out_count1, std::int16_t sub_layer_mv_in_out_count2) {
    (void)top_layer_mv_in_out_count;
    // The bias is function of the previous mini-gop structure towards
    // less switch(es) within the same gop.
    const int bias =
        (enc.mini_gop_cnt_per_gop > 1 && enc.previous_mini_gop_hierarchical_levels == 5) ? 25 : 75;
    const bool cond1 = top_layer_perc_active >= 95 && !(sub_layer0_perc_active >= 95 && sub_layer1_perc_active < 75) &&
        !(sub_layer0_perc_active < 75 && sub_layer1_perc_active >= 95);
    const bool cond2 = top_layer_dist > kLowDistTh && sub_layer_dist0 < kHighDistTh &&
        sub_layer_dist1 < kHighDistTh && top_layer_perc_cplx > 0 && sub_layer0_perc_cplx < 25 &&
        sub_layer1_perc_cplx < 25 &&
        (((sub_layer_dist0 + sub_layer_dist1) / 2) < (static_cast<std::uint64_t>(bias) * top_layer_dist) / 100);

    const bool cond3 = (sub_layer_mv_in_out_count1 < sub_layer_mv_in_out_count2
                            ? sub_layer_mv_in_out_count1
                            : sub_layer_mv_in_out_count2) > 40 &&
        (sub_layer_mv_in_out_count1 > sub_layer_mv_in_out_count2 ? sub_layer_mv_in_out_count1
                                                                 : sub_layer_mv_in_out_count2) > 55;

    if (cond1 && (cond2 || cond3)) {
        ctx->mini_gop_activity_array[top_layer_idx] = true;
        ctx->mini_gop_activity_array[sub_layer_idx0] = false;
        ctx->mini_gop_activity_array[sub_layer_idx1] = false;
    }
}

// eval_sub_mini_gop (pd_process.c:715-:755), verbatim; the EarlyHmeCtx
// is the four-field window of PdCtx and the reference writes the ctx
// fields directly, so each call's fold is synced back.
void evalSubMiniGop(PdCtx* ctx, const MgActivityEnc& enc, std::uint64_t top_layer_idx, std::uint64_t sub_layer_idx0,
                    std::uint64_t sub_layer_idx1, const EarlyHmePcs& start_pcs, const EarlyHmePcs& mid_pcs,
                    const EarlyHmePcs& end_pcs) {
    EarlyHmeCtx hme{};
    earlyHme(&hme, end_pcs, start_pcs.src_sixt);
    ctx->norm_dist = hme.norm_dist;
    ctx->perc_cplx = hme.perc_cplx;
    ctx->perc_active = hme.perc_active;
    ctx->mv_in_out_count = hme.mv_in_out_count;

    const std::uint64_t dist_end_start = hme.norm_dist;
    const std::uint8_t perc_cplx_end_start = hme.perc_cplx;
    const std::uint8_t perc_active_end_start = hme.perc_active;
    const std::int16_t mv_in_out_count_end_start = hme.mv_in_out_count;
    earlyHme(&hme, end_pcs, mid_pcs.src_sixt);
    ctx->norm_dist = hme.norm_dist;
    ctx->perc_cplx = hme.perc_cplx;
    ctx->perc_active = hme.perc_active;
    ctx->mv_in_out_count = hme.mv_in_out_count;

    const std::uint64_t dist_end_mid = hme.norm_dist;
    const std::uint8_t perc_cplx_end_mid = hme.perc_cplx;
    const std::uint8_t perc_active_end_mid = hme.perc_active;
    const std::int16_t mv_in_out_count_end_mid = hme.mv_in_out_count;

    earlyHme(&hme, mid_pcs, start_pcs.src_sixt);
    ctx->norm_dist = hme.norm_dist;
    ctx->perc_cplx = hme.perc_cplx;
    ctx->perc_active = hme.perc_active;
    ctx->mv_in_out_count = hme.mv_in_out_count;

    const std::uint64_t dist_mid_start = hme.norm_dist;
    const std::uint8_t perc_cplx_mid_start = hme.perc_cplx;
    const std::uint8_t perc_active_mid_start = hme.perc_active;
    const std::int16_t mv_in_out_count_mid_start = hme.mv_in_out_count;

    calcMiniGopActivity(ctx,
                        enc,
                        top_layer_idx,
                        dist_end_start,
                        perc_active_end_start,
                        perc_cplx_end_start,
                        sub_layer_idx0,
                        dist_mid_start,
                        perc_active_mid_start,
                        perc_cplx_mid_start,
                        sub_layer_idx1,
                        dist_end_mid,
                        perc_active_end_mid,
                        perc_cplx_end_mid,
                        mv_in_out_count_end_start,
                        mv_in_out_count_end_mid,
                        mv_in_out_count_mid_start);
}

}  // namespace pd
}  // namespace pipeline
