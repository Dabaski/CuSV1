#include <pd_driver.h>

#include <cstring>

#include <motion.h>

#include <mathutil.h>
#include <utility.h>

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

// initialize_mini_gop_activity_array (pd_process.c:761-:852), verbatim
// over the carrier span (the pre_assignment_buffer EbObjectWrapper
// dereference is the caller's).
void initializeMiniGopActivityArray(PdCtx* ctx, const EarlyHmePcs* pre_assignment_buffer,
                                    std::uint32_t pre_assignment_buffer_count, std::uint32_t hierarchical_levels,
                                    bool idr_flag, bool enable_dg, bool list0_only_base,
                                    const MgActivityEnc& enc) {
    // Loop over all mini GOPs to initialize the activity
    for (std::uint32_t gopindex = 0; gopindex < kMiniGopMaxCount; ++gopindex) {
        ctx->mini_gop_activity_array[gopindex] =
            l14_utility::getMiniGopStats(gopindex)->hierarchical_levels > kMinHierarchicalLevel;
    }

    // Assign the MGs to be used; if the MG is incomplete, the
    // pre-assignment buffer will hold fewer than
    // (1 << scs->static_config.hierarchical_levels) pics
    if (pre_assignment_buffer_count >= 32 && !(pre_assignment_buffer_count == 32 && idr_flag)) {
        ctx->mini_gop_activity_array[kL6Index] = false;
    } else if (pre_assignment_buffer_count >= 16 && !(pre_assignment_buffer_count == 16 && idr_flag)) {
        ctx->mini_gop_activity_array[kL5_0Index] = false;

        if ((pre_assignment_buffer_count - 16) >= 8 && !((pre_assignment_buffer_count - 16) == 8 && idr_flag)) {
            ctx->mini_gop_activity_array[kL4_2Index] = false;

            if ((pre_assignment_buffer_count - 16 - 8) >= 4 &&
                !((pre_assignment_buffer_count - 16 - 8) == 4 && idr_flag)) {
                ctx->mini_gop_activity_array[kL3_6Index] = false;

                if ((pre_assignment_buffer_count - 16 - 8 - 4) >= 2 &&
                    !((pre_assignment_buffer_count - 16 - 8 - 4) == 2 && idr_flag)) {
                    ctx->mini_gop_activity_array[kL2_14Index] = false;
                }
            } else if ((pre_assignment_buffer_count - 16 - 8) >= 2 &&
                       !((pre_assignment_buffer_count - 16 - 8) == 2 && idr_flag)) {
                ctx->mini_gop_activity_array[kL2_12Index] = false;
            }
        } else if ((pre_assignment_buffer_count - 16) >= 4 &&
                   !((pre_assignment_buffer_count - 16) == 4 && idr_flag)) {
            ctx->mini_gop_activity_array[kL3_4Index] = false;

            if ((pre_assignment_buffer_count - 16 - 4) >= 2 &&
                !((pre_assignment_buffer_count - 16 - 4) == 2 && idr_flag)) {
                ctx->mini_gop_activity_array[kL2_10Index] = false;
            }
        } else if ((pre_assignment_buffer_count - 16) >= 2 &&
                   !((pre_assignment_buffer_count - 16) == 2 && idr_flag)) {
            ctx->mini_gop_activity_array[kL2_8Index] = false;
        }
    } else if (pre_assignment_buffer_count >= 8 && !(pre_assignment_buffer_count == 8 && idr_flag)) {
        ctx->mini_gop_activity_array[kL4_0Index] = false;

        if ((pre_assignment_buffer_count - 8) >= 4 && !((pre_assignment_buffer_count - 8) == 4 && idr_flag)) {
            ctx->mini_gop_activity_array[kL3_2Index] = false;

            if ((pre_assignment_buffer_count - 8 - 4) >= 2 &&
                !((pre_assignment_buffer_count - 8 - 4) == 2 && idr_flag)) {
                ctx->mini_gop_activity_array[kL2_6Index] = false;
            }
        } else if ((pre_assignment_buffer_count - 8) >= 2 &&
                   !((pre_assignment_buffer_count - 8) == 2 && idr_flag)) {
            ctx->mini_gop_activity_array[kL2_4Index] = false;
        }
    } else if (pre_assignment_buffer_count >= 4 && !(pre_assignment_buffer_count == 4 && idr_flag)) {
        ctx->mini_gop_activity_array[kL3_0Index] = false;

        if ((pre_assignment_buffer_count - 4) >= 2 && !((pre_assignment_buffer_count - 4) == 2 && idr_flag)) {
            ctx->mini_gop_activity_array[kL2_2Index] = false;
        }
    } else if ((pre_assignment_buffer_count) >= 2 && !((pre_assignment_buffer_count) == 2 && idr_flag)) {
        ctx->mini_gop_activity_array[kL2_0Index] = false;
    }

    // 6L vs. 5L
    if (enable_dg && ctx->mini_gop_activity_array[kL6Index] == false) {
        const EarlyHmePcs& start_pcs = pre_assignment_buffer[0];
        const EarlyHmePcs& mid_pcs = pre_assignment_buffer[((1u << hierarchical_levels) >> 1) - 1];
        const EarlyHmePcs& end_pcs = pre_assignment_buffer[pre_assignment_buffer_count - 1];
        evalSubMiniGop(ctx, enc, kL6Index, kL5_0Index, kL5_1Index, start_pcs, mid_pcs, end_pcs);
    }
    ctx->list0_only = false;
    if (list0_only_base) {
        ctx->list0_only = true;
    }
}

// generate_picture_window_split (pd_process.c:859-:887), verbatim.
void generatePictureWindowSplit(PdCtx* ctx, std::uint32_t pre_assignment_buffer_count,
                                std::uint32_t pre_assignment_buffer_intra_count,
                                std::uint32_t pre_assignment_buffer_idr_count) {
    ctx->total_number_of_mini_gops = 0;
    // Loop over all mini GOPs
    for (std::uint32_t gopindex = 0; gopindex < kMiniGopMaxCount;
         gopindex += ctx->mini_gop_activity_array[gopindex]
             ? 1u
             : l14_utility::miniGopOffset[l14_utility::getMiniGopStats(gopindex)->hierarchical_levels -
                                          kMinHierarchicalLevel]) {
        // Only for a valid mini GOP
        if (l14_utility::getMiniGopStats(gopindex)->end_index < pre_assignment_buffer_count &&
            !ctx->mini_gop_activity_array[gopindex]) {
            ctx->mini_gop_start_index[ctx->total_number_of_mini_gops] =
                l14_utility::getMiniGopStats(gopindex)->start_index;
            ctx->mini_gop_end_index[ctx->total_number_of_mini_gops] =
                l14_utility::getMiniGopStats(gopindex)->end_index;
            ctx->mini_gop_length[ctx->total_number_of_mini_gops] = l14_utility::getMiniGopStats(gopindex)->length;
            ctx->mini_gop_hierarchical_levels[ctx->total_number_of_mini_gops] =
                l14_utility::getMiniGopStats(gopindex)->hierarchical_levels;
            ctx->mini_gop_intra_count[ctx->total_number_of_mini_gops] = 0;
            ctx->mini_gop_idr_count[ctx->total_number_of_mini_gops] = 0;
            ctx->total_number_of_mini_gops++;
        }
    }
    // Only in presence of at least 1 valid mini GOP
    if (ctx->total_number_of_mini_gops != 0) {
        ctx->mini_gop_intra_count[ctx->total_number_of_mini_gops - 1] = pre_assignment_buffer_intra_count;
        ctx->mini_gop_idr_count[ctx->total_number_of_mini_gops - 1] = pre_assignment_buffer_idr_count;
    }
}

// handle_incomplete_picture_window_map (pd_process.c:894-:924), verbatim.
void handleIncompletePictureWindowMap(PdCtx* ctx, std::uint32_t hierarchical_level,
                                      std::uint32_t pre_assignment_buffer_count,
                                      std::uint32_t pre_assignment_buffer_intra_count,
                                      std::uint32_t pre_assignment_buffer_idr_count) {
    if (ctx->total_number_of_mini_gops == 0) {
        hierarchical_level = hierarchical_level < kMinHierarchicalLevel ? hierarchical_level : kMinHierarchicalLevel;
        ctx->mini_gop_start_index[ctx->total_number_of_mini_gops] = 0;
        ctx->mini_gop_end_index[ctx->total_number_of_mini_gops] = pre_assignment_buffer_count - 1;
        ctx->mini_gop_length[ctx->total_number_of_mini_gops] =
            pre_assignment_buffer_count - ctx->mini_gop_start_index[ctx->total_number_of_mini_gops];
        ctx->mini_gop_hierarchical_levels[ctx->total_number_of_mini_gops] = hierarchical_level;

        ctx->total_number_of_mini_gops++;
    } else if (ctx->mini_gop_end_index[ctx->total_number_of_mini_gops - 1] < pre_assignment_buffer_count - 1) {
        ctx->mini_gop_start_index[ctx->total_number_of_mini_gops] =
            ctx->mini_gop_end_index[ctx->total_number_of_mini_gops - 1] + 1;
        ctx->mini_gop_end_index[ctx->total_number_of_mini_gops] = pre_assignment_buffer_count - 1;
        ctx->mini_gop_length[ctx->total_number_of_mini_gops] =
            pre_assignment_buffer_count - ctx->mini_gop_start_index[ctx->total_number_of_mini_gops];
        ctx->mini_gop_hierarchical_levels[ctx->total_number_of_mini_gops] = kMinHierarchicalLevel;
        ctx->mini_gop_intra_count[ctx->total_number_of_mini_gops - 1] = 0;
        ctx->mini_gop_idr_count[ctx->total_number_of_mini_gops - 1] = 0;

        ctx->total_number_of_mini_gops++;
    }

    ctx->mini_gop_intra_count[ctx->total_number_of_mini_gops - 1] = pre_assignment_buffer_intra_count;
    ctx->mini_gop_idr_count[ctx->total_number_of_mini_gops - 1] = pre_assignment_buffer_idr_count;
}

// is_pic_cutting_short_ra_mg (pd_process.c:930-:939), verbatim.
std::uint8_t isPicCuttingShortRaMg(const PdCtx& ctx, const CutShortPcs& pcs, std::uint32_t mg_idx) {
    // if the size < complete MG or if there is usage of closed GOP
    if ((ctx.mini_gop_length[mg_idx] < pcs.pred_struct_entry_count || ctx.mini_gop_idr_count[mg_idx] > 0) &&
        pcs.pred_type == kPredRandomAccess && pcs.idr_flag == false && pcs.cra_flag == false) {
        return 1;
    } else {
        return 0;
    }
}

// prune_refs (pd_process.c:1102-:1129), verbatim.
void pruneRefs(Av1RpsNode& av1_rps, std::uint32_t ref_list0_count, std::uint32_t ref_list1_count) {
    if (ref_list0_count < 4) {
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_poc_array[3] = av1_rps.ref_poc_array[0];
    }
    if (ref_list0_count < 3) {
        av1_rps.ref_dpb_index[2] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_poc_array[2] = av1_rps.ref_poc_array[0];
    }
    if (ref_list0_count < 2) {
        av1_rps.ref_dpb_index[1] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_poc_array[1] = av1_rps.ref_poc_array[0];
    }

    // If not list 1 refs are used, set the refs to the list 0 ref
    if (ref_list1_count < 1) {
        av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_poc_array[4] = av1_rps.ref_poc_array[0];
    }
    if (ref_list1_count < 3) {
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        av1_rps.ref_poc_array[6] = av1_rps.ref_poc_array[4];
    }
    if (ref_list1_count < 2) {
        av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
        av1_rps.ref_poc_array[5] = av1_rps.ref_poc_array[4];
    }
}

// scene_transition_detector (pd_process.c:258-:376), verbatim over the
// carriers; the histogram flattening is [(w*4+h)*256 + bin].
bool sceneTransitionDetector(PdCtx* pd_ctx, const SceneScs& scs, const ScenePcs& current, const ScenePcs& future) {
    std::uint32_t region_threshold;

    bool is_abrupt_change;  // this variable signals an abrupt change (scene change or flash)
    bool is_scene_change;   // this variable signals a frame representing a scene change

    std::uint32_t is_abrupt_change_count = 0;
    std::uint32_t is_scene_change_count = 0;

    const std::uint32_t region_count_threshold =
        static_cast<std::uint32_t>(
            (static_cast<float>((scs.regions_per_width * scs.regions_per_height) * 50) / 100) + 0.5);

    std::uint32_t region_width = current.enhanced_width / scs.regions_per_width;
    std::uint32_t region_height = current.enhanced_height / scs.regions_per_height;

    // Loop over regions inside the picture
    for (std::uint32_t region_in_picture_width_index = 0;
         region_in_picture_width_index < scs.regions_per_width;
         region_in_picture_width_index++) {  // loop over horizontal regions
        for (std::uint32_t region_in_picture_height_index = 0;
             region_in_picture_height_index < scs.regions_per_height;
             region_in_picture_height_index++) {  // loop over vertical regions

            is_abrupt_change = false;
            is_scene_change = false;

            // accumulative histogram (absolute) differences between the
            // past and current frame
            std::uint32_t ahd = 0;


            const std::uint32_t region_width_offset =
                (region_in_picture_width_index == scs.regions_per_width - 1)
                ? current.enhanced_width - (scs.regions_per_width * region_width)
                : 0;

            const std::uint32_t region_height_offset =
                (region_in_picture_height_index == scs.regions_per_height - 1)
                ? current.enhanced_height - (scs.regions_per_height * region_height)
                : 0;

            region_width += region_width_offset;
            region_height += region_height_offset;

            // NUM64x64INPIC(w, h) = (w * h) >> (svt_log2f(BLOCK_SIZE_64)
            // << 1) with BLOCK_SIZE_64 = 64u (definitions.h:2017).
            region_threshold = kSceneTh * ((region_width * region_height) >> 12);

            const std::uint32_t region_base =
                ((region_in_picture_width_index * kMaxRegionsInHeight) + region_in_picture_height_index) *
                kHistogramNumberOfBins;
            for (std::uint32_t bin = 0; bin < kHistogramNumberOfBins; ++bin) {
                const std::int32_t d =                 static_cast<std::int32_t>(current.picture_histogram[region_base + bin]) -
                    static_cast<std::int32_t>(
                        pd_ctx->prev_picture_histogram_flat[region_base + bin]);
                ahd += d < 0 ? static_cast<std::uint32_t>(-d) : static_cast<std::uint32_t>(d);
            }

            if (pd_ctx->reset_running_avg) {
                pd_ctx->ahd_running_avg[region_in_picture_width_index][region_in_picture_height_index] = ahd;
            }

            const std::uint32_t run =
                pd_ctx->ahd_running_avg[region_in_picture_width_index][region_in_picture_height_index];
            const std::uint32_t ahd_error = run > ahd ? run - ahd : ahd - run;

            if (ahd_error > region_threshold && ahd >= ahd_error) {
                is_abrupt_change = true;
            }
            if (is_abrupt_change) {
                // this variable denotes the average intensity difference
                // between the next and the past frames; the uint64
                // intensities truncate through (int16_t) and the ABS
                // result truncates through (uint8_t) (the reference's
                // own cast chain).
                const std::int32_t d_future_past = static_cast<std::int32_t>(static_cast<std::int16_t>(
                    future.average_intensity_per_region[region_in_picture_width_index]
                                                       [region_in_picture_height_index])) -
                    static_cast<std::int16_t>(pd_ctx->prev_average_intensity_per_region
                                                  [region_in_picture_width_index]
                                                  [region_in_picture_height_index]);
                const std::int32_t d_future_present = static_cast<std::int32_t>(static_cast<std::int16_t>(
                    future.average_intensity_per_region[region_in_picture_width_index]
                                                       [region_in_picture_height_index])) -
                    static_cast<std::int16_t>(current.average_intensity_per_region
                                                  [region_in_picture_width_index]
                                                  [region_in_picture_height_index]);
                const std::int32_t d_present_past = static_cast<std::int32_t>(static_cast<std::int16_t>(
                    current.average_intensity_per_region[region_in_picture_width_index]
                                                        [region_in_picture_height_index])) -
                    static_cast<std::int16_t>(pd_ctx->prev_average_intensity_per_region
                                                  [region_in_picture_width_index]
                                                  [region_in_picture_height_index]);

                const std::uint8_t aid_future_past = static_cast<std::uint8_t>(d_future_past < 0 ? -d_future_past
                                                                                                 : d_future_past);
                const std::uint8_t aid_future_present =
                    static_cast<std::uint8_t>(d_future_present < 0 ? -d_future_present : d_future_present);
                const std::uint8_t aid_present_past =
                    static_cast<std::uint8_t>(d_present_past < 0 ? -d_present_past : d_present_past);

                if (aid_future_past < kFlashTh && aid_future_present >= kFlashTh && aid_present_past >= kFlashTh) {
                    // flash: neither branch
                } else if (aid_future_present < kFadeTh && aid_present_past < kFadeTh) {
                    // fade: neither branch
                } else {
                    is_scene_change = true;
                }
            } else {
                pd_ctx->ahd_running_avg[region_in_picture_width_index][region_in_picture_height_index] =
                    (3 * pd_ctx->ahd_running_avg[region_in_picture_width_index][region_in_picture_height_index] +
                     ahd) /
                    4;
            }
            is_abrupt_change_count += is_abrupt_change;
            is_scene_change_count += is_scene_change;
        }
    }

    pd_ctx->reset_running_avg = is_abrupt_change_count >= region_count_threshold;
    return is_scene_change_count >= region_count_threshold;
}

// svt_aom_picture_decision_context_ctor (pd_process.c:208-:256), the
// field-init arithmetic minus the walls (named in the header).
void initPdContextDefaults(PdCtx* pd_ctx) {
    pd_ctx->tf_pic_arr_cnt = 0;
    pd_ctx->reset_running_avg = true;

    pd_ctx->mg_progress_id = 0;
    pd_ctx->last_i_noise_levels_log1p_fp16 = 0;
    pd_ctx->transition_detected = -1;
    pd_ctx->sframe_poc = 0;
    pd_ctx->sframe_due = 0;
    pd_ctx->last_long_base_pic = 0;
    pd_ctx->enable_startup_mg = false;
    pd_ctx->is_startup_gop = false;
    pd_ctx->sframe_hier_lvls = 0;
    pd_ctx->sframe_last_arf = 0;
    pd_ctx->next_arf_is_s = false;
    pd_ctx->current_input_poc = -1;
}

// ---------------------------------------------------------------------------
// PD12: the sframe type/qp/mg/rps decisions.
// ---------------------------------------------------------------------------

// setup_sframe_qp (pd_process.c:1543-:1560), verbatim.
void setupSframeQp(SframePcs* pcs, const SframeScs& scs) {
    const std::uint64_t pic_num =
        scs.sframe_mode == kSframeDecPosiBase ? pcs->decode_order : pcs->picture_number;
    const std::uint8_t sframe_qp =
        scs.sframe_qp > 0 ? static_cast<std::uint8_t>(scs.sframe_qp) : getSframeQp(pcs->sframe_posi, pic_num);
    if (sframe_qp > 0) {
        const std::int8_t lo = static_cast<std::int8_t>(scs.min_qp_allowed);
        const std::int8_t hi = static_cast<std::int8_t>(scs.max_qp_allowed);
        std::int8_t v = static_cast<std::int8_t>(sframe_qp);
        v = static_cast<std::int8_t>(v < lo ? lo : (v > hi ? hi : v));
        pcs->picture_qp = static_cast<std::uint8_t>(v);
        pcs->qp_on_the_fly = true;
    }
    const std::int8_t sframe_qp_offset = scs.sframe_qp_offset != 0
        ? scs.sframe_qp_offset
        : getSframeQpOffset(pcs->sframe_posi, pic_num);
    if (sframe_qp_offset != 0) {
        pcs->sframe_qp_offset = sframe_qp_offset;
    }
}

// set_sframe_type (pd_process.c:1573-:1688), verbatim over the
// carriers; the DEBUG_SFRAME fprintf block is dead (defined 0).
void setSframeType(SframePcs* pcs, const SframeCfg& cfg, PdCtx* ctx) {
    const bool is_arf = pcs->temporal_layer_index == 0;
    const std::uint64_t frames_since_key = pcs->picture_number - ctx->key_poc;
    if (cfg.sframe_mode == kSframeStrictBase) {
        // SFRAME_STRICT_ARF: insert sframe if it matches altref frame.
        if (is_arf && (frames_since_key % cfg.sframe_dist) == 0) {
            pcs->frame_type = kSFrame;
        }
    } else if (cfg.sframe_mode == kSframeNearestBase) {
        // SFRAME_NEAREST_ARF: insert sframe at the next available
        // altref frame.
        if (pcs->pred_structure == kPredRandomAccess) {
            // frames in PD are in decode order, when ARF position is in
            // this miniGop range, the ARF should be the next S-Frame
            if (is_arf && (frames_since_key % cfg.sframe_dist) < ctx->mg_size) {
                pcs->frame_type = kSFrame;
            }
        } else {
            if ((frames_since_key % cfg.sframe_dist) == 0) {
                ctx->sframe_due = 1;
            }
            if (ctx->sframe_due && is_arf) {
                pcs->frame_type = kSFrame;
                ctx->sframe_due = 0;
            }
        }
    } else {
        // SFRAME_FLEXIBLE_ARF: if the considered frame is not an
        // altref frame, modify the mini-GOP structure to promote it to
        // an altref frame.
        if (is_arf) {
            // SFRAME_DEC_POSI_BASE: adjust the frame before insert
            // position to be ARF, and set the next ARF as S-Frame.
            // sframe_position_offset (pd_process.c:1565-:1570 inlined
            // over the carrier fields).
            const std::int32_t sframe_offset =
                (cfg.sframe_mode == kSframeDecPosiBase && pcs->pred_structure == kPredRandomAccess) ? 1 : 0;
            // set this ARF to S-Frame if it is decided by previous
            // processing
            if (ctx->next_arf_is_s) {
                pcs->frame_type = kSFrame;
                ctx->next_arf_is_s = false;  // reset flag of next ARF setting to S-Frame
            }

            std::uint32_t next_mg_size = 1u << ctx->sframe_hier_lvls;
            if (pcs->sframe_posi.sframe_posis) {
                // When the user specifies the positions of S-Frames,
                // the encoder retrieves the distances to the next two
                // S-Frames to assist in deciding the mini-GOP structure.
                std::int32_t dist_to_next_s = 0;
                std::int32_t dist_to_s =
                    getDistToS(pcs->sframe_posi, pcs->picture_number + sframe_offset, &dist_to_next_s);
                if (dist_to_s == 0) {
                    if (sframe_offset) {
                        ctx->next_arf_is_s = true;  // delay setting SFRAME
                    } else {
                        pcs->frame_type = kSFrame;
                    }

                    // After inserting a new S-Frame, reset
                    // sframe_hier_lvls and use it for the next mini-GOP
                    // evaluation.
                    ctx->sframe_hier_lvls = static_cast<std::int32_t>(pcs->hierarchical_levels);
                    next_mg_size = 1u << ctx->sframe_hier_lvls;
                    dist_to_s = dist_to_next_s;
                }
                if (dist_to_s > 0 && dist_to_s < static_cast<std::int32_t>(next_mg_size)) {
                    for (std::int32_t lvl = 0; lvl < ctx->sframe_hier_lvls; lvl++) {
                        if (dist_to_s < (1 << (lvl + 1))) {
                            ctx->sframe_hier_lvls = lvl;
                            break;
                        }
                    }
                }
            } else {
                if (((frames_since_key + sframe_offset) % cfg.sframe_dist) == 0) {
                    if (sframe_offset) {
                        ctx->next_arf_is_s = true;  // delay setting SFRAME
                    } else {
                        pcs->frame_type = kSFrame;
                    }

                    // After inserting a new S-Frame, reset
                    // sframe_hier_lvls and use it for the next mini-GOP
                    // evaluation.
                    ctx->sframe_hier_lvls = static_cast<std::int32_t>(pcs->hierarchical_levels);
                    next_mg_size = 1u << ctx->sframe_hier_lvls;
                }
                // check the next key frame position for if the distance
                // of next sframe being available
                if (cfg.sframe_mode != kSframeDecPosiBase || pcs->intra_period_length <= 0 ||
                    (frames_since_key + next_mg_size <= static_cast<std::uint64_t>(pcs->intra_period_length))) {
                    // modify hierarchical level of next miniGOP
                    const std::uint32_t gap_arf = static_cast<std::uint32_t>(
                        (frames_since_key + sframe_offset + next_mg_size) % cfg.sframe_dist);
                    if (gap_arf != 0 && gap_arf < next_mg_size) {
                        // Downgrade the next mini-GOP if it contains
                        // the upcoming S-Frame.
                        const std::int32_t arf_dist = static_cast<std::int32_t>(next_mg_size - gap_arf);
                        for (std::int32_t lvl = 0; lvl < ctx->sframe_hier_lvls; lvl++) {
                            if (arf_dist < (1 << (lvl + 1))) {
                                ctx->sframe_hier_lvls = lvl;
                                break;
                            }
                        }
                    }
                }
            }
            ctx->sframe_last_arf = frames_since_key;
        }
    }

    if (pcs->frame_type == kSFrame) {
        SframeScs scs{};
        scs.sframe_mode = cfg.sframe_mode;
        scs.sframe_qp = pcs->sframe_qp;
        scs.sframe_qp_offset = pcs->sframe_qp_offset_cfg;
        scs.min_qp_allowed = pcs->min_qp_allowed;
        scs.max_qp_allowed = pcs->max_qp_allowed;
        setupSframeQp(pcs, scs);
    }

    pcs->sframe_ref_pruned = false;
}

// decide_sframe_mg (pd_process.c:1691-:1725), verbatim; the sframe
// position offset is inlined over the carrier fields
// (pd_process.c:1565-:1570).
void decideSframeMg(SframePcs* pcs, const SframeCfg& cfg, PdCtx* ctx) {
    std::int32_t sframe_dist = cfg.sframe_dist;
    const std::int32_t sframe_offset =
        (cfg.sframe_mode == kSframeDecPosiBase && pcs->pred_structure == kPredRandomAccess) ? 1 : 0;
    // reset next_arf_sframe when key frame inserted
    ctx->next_arf_is_s = false;
    // reset sframe_hier_lvls when key frame inserted
    ctx->sframe_hier_lvls = static_cast<std::int32_t>(pcs->hierarchical_levels);

    const std::int32_t next_mg_size = 1 << ctx->sframe_hier_lvls;
    if (pcs->sframe_posi.sframe_posis) {
        std::int32_t dist_to_next_s = 0;
        std::int32_t dist_to_s = getDistToS(pcs->sframe_posi, pcs->picture_number + sframe_offset, &dist_to_next_s);
        if (dist_to_s > 0) {
            sframe_dist = static_cast<std::int32_t>(dist_to_s);
        } else if (dist_to_s == 0 && dist_to_next_s > 0) {
            sframe_dist = static_cast<std::int32_t>(dist_to_next_s);
        } else {
            return;
        }
    }
    if (sframe_dist < next_mg_size) {
        // If the S-Frame falls within the next mini-GOP, downgrade the
        // next mini-GOP.
        for (std::int32_t lvl = 0; lvl < ctx->sframe_hier_lvls; lvl++) {
            if (sframe_dist < (1 << (lvl + 1))) {
                ctx->sframe_hier_lvls = lvl;
                break;
            }
        }
    }
}

// set_sframe_rps (pd_process.c:1728-:1739), verbatim.
void setSframeRps(SframePcs* pcs, SframeEnc* enc, PdCtx* ctx) {
    pcs->error_resilient_mode = 1;
    pcs->av1_ref_signal.refresh_frame_mask = 0xFF;

    ctx->lay0_toggle = 0;
    ctx->lay1_toggle = 0;
    // Bookmark latest switch frame poc to prevent following frames
    // referencing frames before the switch frame
    ctx->sframe_poc = pcs->picture_number;
    // Reset pred_struct_position
    enc->elapsed_non_cra_count = 0;
}

// ---------------------------------------------------------------------------
// PD13+: av1_generate_rps_info.
// ---------------------------------------------------------------------------

namespace {

// The set_ref_list_counts bridge body (shared by the arms).
void rpsSetRefListCountsImpl(RpsPcs& pcs, const PdCtx& ctx) {
    PdPcsRefCounts rc{};
    rc.slice_type = pcs.slice_type;
    for (int i = 0; i < 7; ++i) {
        rc.ref_poc_array[i] = pcs.av1_ref_signal.ref_poc_array[i];
    }
    rc.base_ref_list0_count = pcs.mrp.base_ref_list0_count;
    rc.base_ref_list1_count = pcs.mrp.base_ref_list1_count;
    rc.non_base_ref_list0_count = pcs.mrp.non_base_ref_list0_count;
    rc.non_base_ref_list1_count = pcs.mrp.non_base_ref_list1_count;
    // frame_is_boosted (enc_mode_config.h:108-:110): intra-only or an
    // ARF/GF update.
    const bool intra_only =
        pcs.frame_type == kKeyFrame || pcs.frame_type == kIntraOnlyFrame;
    rc.is_base = (intra_only || pcs.update_type == kArfUpdate || pcs.update_type == kGfUpdate) ? 1 : 0;
    rc.is_incomp_mg = isIncompMgFrame(pcs.pred_type, pcs.pred_structure) ? 1 : 0;
    rc.is_overlay = pcs.is_overlay;
    rc.pred_structure = pcs.pred_structure;
    rc.picture_number = pcs.picture_number;
    rc.sframe_poc = ctx.sframe_poc;
    setRefListCounts(rc);
    pcs.ref_list0_count = rc.ref_list0_count;
    pcs.ref_list1_count = rc.ref_list1_count;
}

// The set_frame_display_params bridge (the landed PD3 carrier built
// from the RpsPcs window; the PdDisplayCtx mini_gop_length pointer is
// threaded by the caller of the arms).
PdPcsDisplay rpsDisplayCarrier(const RpsPcs& pcs) {
    PdPcsDisplay d{};
    d.pred_type = pcs.pred_type;
    d.is_overlay = pcs.is_overlay;
    d.slice_type = pcs.slice_type;
    d.pred_struct_entry_count = pcs.pred_struct_entry_count;
    d.show_frame = pcs.show_frame;
    d.has_show_existing = pcs.has_show_existing;
    return d;
}

}  // namespace

// The set_ref_list_counts bridge (declared in the header).
void rpsSetRefListCounts(RpsPcs& pcs, const PdCtx& ctx) {
    rpsSetRefListCountsImpl(pcs, ctx);
}

// The RTC-flat arm (pd_process.c:1958-:1990), verbatim over the
// carriers.
void rpsInfoRtcFlat(RpsPcs& pcs, PdCtx& ctx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    const std::uint8_t max_refs = pcs.mrp.flat_max_refs;
    const std::uint8_t lay0_toggle = ctx.lay0_toggle;

    // Use up to 4 previous frames as refs
    const std::uint8_t pic0_idx = lay0_toggle;  // newest pic
    const std::uint8_t pic1_idx = circDec(pic0_idx, 0, max_refs - 1);
    const std::uint8_t pic2_idx = circDec(pic1_idx, 0, max_refs - 1);
    const std::uint8_t pic3_idx = circDec(pic2_idx, 0, max_refs - 1);

    // Only use the previous frames as ref
    av1_rps.ref_dpb_index[0] = pic0_idx;
    av1_rps.ref_dpb_index[1] = pic1_idx;
    av1_rps.ref_dpb_index[2] = pic2_idx;
    av1_rps.ref_dpb_index[3] = pic3_idx;

    av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
    av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
    av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

    // Layer0 toggle 0->1->2->3
    ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, max_refs - 1);
    // Only max_refs DPB entries should be used, so fill in remaining
    // entries to remove old pics (free up ref buffers)
    av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xf0);
    for (int i = 3; i >= max_refs; i--) {
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(av1_rps.refresh_frame_mask | (1 << i));
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);
    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);
    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
}

// The LD-CBR arm (pd_process.c:2069-:2242), verbatim over the
// carriers; the SVT_ERROR/SVT_LOG default arms are silent no-ops (the
// named deviation - no error channel).
void rpsInfoLdCbr(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    const std::uint8_t lay0_toggle = ctx.lay0_toggle;
    const std::uint8_t lay1_toggle = ctx.lay1_toggle;

    const std::uint8_t base2_idx = lay0_toggle;                // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);   // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);   // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = pcs.mrp.ld_reduce_ref_buffs == 2
        ? static_cast<std::uint8_t>(!lay0_toggle)
        : (pcs.mrp.ld_reduce_ref_buffs == 1 ? kLay1Off
                                            : static_cast<std::uint8_t>(kLay1Off + lay1_toggle));
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);  // the oldest L1 picture
    const std::uint8_t lay2_idx = kLay2Off;  // the newest L2 picture in the DPB
    const std::uint8_t long_base_idx = 7;
    const std::uint16_t long_base_pic = 128;

    if (pcs.hierarchical_levels == 1) {
        switch (pcs.temporal_layer_index) {
        case 0:
            av1_rps.ref_dpb_index[0] = base2_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = long_base_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;

            av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

            if (pcs.mrp.ld_reduce_ref_buffs == 2) {
                // Only 2 DPB entries should be used, so fill in
                // remaining entries to remove old pics (free up ref
                // buffers)
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xfc);
            } else if (pcs.mrp.ld_reduce_ref_buffs == 1) {
                // Layer0 toggle 0->1->2
                ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
                // Only 5 DPB entries should be used, so fill in
                // remaining entries to remove old pics (free up ref
                // buffers)
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xf0);
            } else {
                // Layer0 toggle 0->1->2
                ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
            }
            break;
        case 1:
            av1_rps.ref_dpb_index[0] = base2_idx;
            av1_rps.ref_dpb_index[1] =
                pcs.mrp.referencing_scheme == 0 ? base1_idx : lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

            av1_rps.refresh_frame_mask = 0;
            if (pcs.is_ref) {
                if (pcs.mrp.ld_reduce_ref_buffs == 2) {
                    // Only 2 DPB entries should be used, so fill in
                    // remaining entries to remove old pics (free up ref
                    // buffers)
                    av1_rps.refresh_frame_mask =
                        static_cast<std::uint8_t>((1 << static_cast<std::uint8_t>(!ctx.lay0_toggle)) | 0xfc);
                } else if (pcs.mrp.ld_reduce_ref_buffs == 1) {
                    // Only 5 DPB entries should be used, so fill in
                    // remaining entries to remove old pics (free up ref
                    // buffers)
                    av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << kLay1Off) | 0xf0);
                } else {
                    // Layer1 toggle 0->1
                    ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
                    av1_rps.refresh_frame_mask =
                        static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
                }
            }
            break;
        default:
            // SVT_ERROR("Unexpected temporal_layer - RPS for LD CBR HL1")
            break;
        }
    } else {
        // LD CBR only supports flat/1L/2L
        switch (pcs.temporal_layer_index) {
        case 0:
            av1_rps.ref_dpb_index[0] = base2_idx;
            av1_rps.ref_dpb_index[1] = base0_idx;
            av1_rps.ref_dpb_index[2] = long_base_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

            if (pcs.mrp.ld_reduce_ref_buffs == 2) {
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xfc);
            } else if (pcs.mrp.ld_reduce_ref_buffs == 1) {
                ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xf0);
            } else {
                ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
            }
            break;

        case 1:  // Phoenix
            av1_rps.ref_dpb_index[0] = base2_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

            if (pcs.mrp.ld_reduce_ref_buffs == 2) {
                av1_rps.refresh_frame_mask =
                    static_cast<std::uint8_t>((1 << static_cast<std::uint8_t>(!ctx.lay0_toggle)) | 0xfc);
            } else if (pcs.mrp.ld_reduce_ref_buffs == 1) {
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << kLay1Off) | 0xf0);
            } else {
                // Layer1 toggle 0->1
                ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
            }
            break;

        case 2:
            if (pic_idx == 0) {
                av1_rps.ref_dpb_index[0] = base2_idx;
                av1_rps.ref_dpb_index[1] = lay1_1_idx;
                av1_rps.ref_dpb_index[2] = base1_idx;
                av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            } else if (pic_idx == 2) {
                av1_rps.ref_dpb_index[0] = lay1_1_idx;
                av1_rps.ref_dpb_index[1] = base2_idx;
                av1_rps.ref_dpb_index[2] = lay1_0_idx;
                av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            } else {
                // SVT_LOG("Error in MG indexing - LD CBR HL2")
            }

            av1_rps.ref_dpb_index[4] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[0];

            av1_rps.refresh_frame_mask = pcs.is_ref ? static_cast<std::uint8_t>(1 << lay2_idx) : 0;
            // This check should be redundant, but is added to avoid
            // hangs if settings are not set correctly
            if (pcs.mrp.ld_reduce_ref_buffs) {
                av1_rps.refresh_frame_mask = 0;
            }
            break;
        default:
            // SVT_ERROR("Unexpected temporal_layer - RPS for LD CBR HL2")
            break;
        }
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    // to make sure the long base reference is in base layer
    if (pcs.pred_structure == kPredLowDelay &&
        (pcs.picture_number - ctx.last_long_base_pic) >= long_base_pic && pcs.temporal_layer_index == 0) {
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(av1_rps.refresh_frame_mask | (1 << long_base_idx));
        ctx.last_long_base_pic = pcs.picture_number;
    }
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);
    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
}

// The LD-CQP arm (pd_process.c:1991-:2068), verbatim over the
// carriers.
void rpsInfoLdCqp(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    const std::uint8_t lay0_toggle = ctx.lay0_toggle;
    const std::uint8_t lay1_toggle = ctx.lay1_toggle;  // lay1 toggle is for all non-base pics in LD

    // For LD, the prediction structure is generally the previous 3
    // non-base frames + the previous 3 base frames + 1 long-term ref
    const std::uint8_t base2_idx = lay0_toggle;              // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_offset = pcs.mrp.ld_reduce_ref_buffs == 0 ? kLay1Off : 1;
    const std::uint8_t lay1_2_idx =
        pcs.mrp.ld_reduce_ref_buffs == 2 ? 1 : static_cast<std::uint8_t>(lay1_offset + lay1_toggle);
    const std::uint8_t lay1_1_idx = circDec(lay1_2_idx, lay1_offset, lay1_offset + 2);
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, lay1_offset, lay1_offset + 2);
    const std::uint8_t long_base_idx = 7;
    const std::uint16_t long_base_pic = 128;

    const bool is_base = pcs.temporal_layer_index == 0;
    const std::uint8_t ref_list1_count =
        is_base ? pcs.mrp.base_ref_list1_count : pcs.mrp.non_base_ref_list1_count;

    const std::uint8_t lay1_pic_idx =
        (pcs.hierarchical_levels == 0) ? 0 : static_cast<std::uint8_t>((1 << (pcs.hierarchical_levels - 1)) - 1);
    // When list1 is not used, the pics after the layer 1 pic should use
    // the layer 1 pic as ref instead of previous base
    av1_rps.ref_dpb_index[0] =
        ((pic_idx > lay1_pic_idx) && !is_base && ref_list1_count == 0) ? lay1_2_idx : base2_idx;
    av1_rps.ref_dpb_index[1] = lay1_1_idx;
    av1_rps.ref_dpb_index[2] = long_base_idx;
    av1_rps.ref_dpb_index[3] = base0_idx;

    av1_rps.ref_dpb_index[4] = lay1_2_idx;
    av1_rps.ref_dpb_index[5] = lay1_0_idx;
    av1_rps.ref_dpb_index[6] = base1_idx;

    if (pcs.temporal_layer_index == 0) {
        if (pcs.mrp.ld_reduce_ref_buffs == 2) {
            // Only 2 DPB entries should be used, so fill in remaining
            // entries to remove old pics (free up ref buffers)
            av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xfc);
        } else if (pcs.mrp.ld_reduce_ref_buffs == 1) {
            // Only 4 DPB entries should be used, so fill in remaining
            // entries to remove old pics (free up ref buffers)
            av1_rps.refresh_frame_mask = static_cast<std::uint8_t>((1 << ctx.lay0_toggle) | 0xf0);
        } else {
            // Layer0 toggle 0->1->2
            ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
            av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        }
    } else {
        if (pcs.is_ref) {
            if (pcs.mrp.ld_reduce_ref_buffs == 2) {
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << 1);
            } else {
                // Layer1 toggle 0->1->2
                ctx.lay1_toggle = circInc(ctx.lay1_toggle, 0, 2);
                av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (lay1_offset + ctx.lay1_toggle));
            }
        } else {
            av1_rps.refresh_frame_mask = 0;
        }
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    // to make sure the long base reference is in base layer
    if ((pcs.picture_number - ctx.last_long_base_pic) >= long_base_pic && pcs.temporal_layer_index == 0) {
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(av1_rps.refresh_frame_mask | (1 << long_base_idx));
        ctx.last_long_base_pic = pcs.picture_number;
    }
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);
    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
}

// ---------------------------------------------------------------------------
// PD15: the RA HL0/HL1/HL2 arms (pd_process.c:2244-:2515).
// ---------------------------------------------------------------------------

// The RA HL0 flat arm (pd_process.c:2244-:2275), verbatim.
void rpsInfoRaHl0(RpsPcs& pcs, PdCtx& ctx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    const std::uint8_t base0_idx = ctx.lay0_toggle;           // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base0_idx, 0, 7);  // the 2nd-newest L0 picture in the DPB
    const std::uint8_t base2_idx = circDec(base1_idx, 0, 7);  // the 3rd-newest L0 picture in the DPB
    const std::uint8_t base3_idx = circDec(base2_idx, 0, 7);  // the 4th-newest L0 picture in the DPB
    const std::uint8_t base4_idx = circDec(base3_idx, 0, 7);  // the 5th-newest L0 picture in the DPB
    const std::uint8_t base5_idx = circDec(base4_idx, 0, 7);  // the 6th-newest L0 picture in the DPB
    const std::uint8_t base7_idx = circDec(base5_idx, 0, 7);  // the oldest L0 picture in the DPB

    // {1, 3, 5, 7},   // GOP Index 0 - Ref List 0
    // { 2, 4, 6, 0 }  // GOP Index 0 - Ref List 1
    av1_rps.ref_dpb_index[0] = base0_idx;
    av1_rps.ref_dpb_index[1] = base2_idx;
    av1_rps.ref_dpb_index[2] = base4_idx;
    av1_rps.ref_dpb_index[3] = base7_idx;

    av1_rps.ref_dpb_index[4] = base1_idx;
    av1_rps.ref_dpb_index[5] = base3_idx;
    av1_rps.ref_dpb_index[6] = base5_idx;

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 7);
    av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);

    // Flat mode, output all frames
    {
        PdDisplayCtx disp_ctx{};
        disp_ctx.mini_gop_length = ctx.mini_gop_length;
        PdPcsDisplay disp = rpsDisplayCarrier(pcs);
        setFrameDisplayParams(disp, disp_ctx, mg_idx);
        pcs.show_frame = disp.show_frame;
        pcs.has_show_existing = disp.has_show_existing;
    }
    pcs.show_frame = 1;
    pcs.has_show_existing = 0;
}

// The RA HL1 arm (pd_process.c:2276-:2373), verbatim.
void rpsInfoRaHl1(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    std::uint8_t lay0_toggle = ctx.lay0_toggle;
    std::uint8_t lay1_toggle = ctx.lay1_toggle;
    /* The default toggling assumes that the toggle is updated in decode
    order for an RA configuration. For low-delay configurations, the
    decode order is the display order, so instead of having the base
    toggle updated before all other pictures, it is now updated last.
    Lay 1 pics in RA will typically be decoded second (right after base)
    so all higher level pics will assume that layer 1 was toggled before
    them. For low-delay, the first half of the higher level pics will be
    before the layer 1 toggle, while the second half will come after the
    toggle. Hence, the layer 1 toggle only needs to be updated for the
    first half of the pictures. */
    if (pcs.pred_type != kPredRandomAccess && pcs.temporal_layer_index) {
        lay0_toggle = circInc(lay0_toggle, 0, 2);
        // No layer 1 toggling needed because there's only one non-base
        // frame
    }

    const std::uint8_t base2_idx = lay0_toggle;               // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = static_cast<std::uint8_t>(kLay1Off + lay1_toggle);  // the newest L1 picture
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);        // the oldest L1 picture

    switch (pcs.temporal_layer_index) {
    case 0:
        //{ 2, 6, 0, 0},  // GOP Index 0 - Ref List 0
        //{ 2, 4, 0, 0 } // GOP Index 0 - Ref List 1
        av1_rps.ref_dpb_index[0] = base2_idx;
        av1_rps.ref_dpb_index[1] = base0_idx;
        av1_rps.ref_dpb_index[2] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = base1_idx;
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer0 toggle 0->1->2
        ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        break;
    case 1:
        if (pcs.is_overlay) {
            // update RPS for the overlay frame.
            //{ 0, 0, 0, 0}         // GOP Index 1 - Ref List 0
            //{ 0, 0, 0, 0 }       // GOP Index 1 - Ref List 1
            for (int i = 0; i < 7; ++i) {
                av1_rps.ref_dpb_index[i] = base2_idx;
            }
            av1_rps.refresh_frame_mask = 0;
        } else {
            //{ 1, 2, 3,  0},   // GOP Index 4 - Ref List 0
            //{-1,  0, 0,  0}     // GOP Index 4 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = pcs.mrp.referencing_scheme == 0 ? base0_idx : lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base0_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = pcs.mrp.referencing_scheme == 0 ? av1_rps.ref_dpb_index[4] : lay1_0_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

            // Layer1 toggle 0->1
            ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
            av1_rps.refresh_frame_mask =
                pcs.is_ref ? static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle)) : 0;
        }
        break;
    default:
        // SVT_ERROR("Unexpected temporal_layer - RPS for HL1")
        break;
    }
    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    const bool display_ok = setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
    if (!display_ok) {
        if (pcs.temporal_layer_index < pcs.hierarchical_levels) {
            pcs.show_frame = 0;
            pcs.has_show_existing = 0;
        } else {
            pcs.show_frame = 1;
            pcs.has_show_existing = 1;

            if (pic_idx == 0) {
                pcs.show_existing_frame = base2_idx;
            } else {
                // SVT_LOG("Error in GOP indexing for hierarchical level")
            }
        }
    }
}

// The RA HL2 arm (pd_process.c:2374-:2515), verbatim.
void rpsInfoRaHl2(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    std::uint8_t lay0_toggle = ctx.lay0_toggle;
    std::uint8_t lay1_toggle = ctx.lay1_toggle;
    /* The default toggling assumes that the toggle is updated in decode
    order for an RA configuration. For low-delay configurations, the
    decode order is the display order, so instead of having the base
    toggle updated before all other pictures, it is now updated last.
    Lay 1 pics in RA will typically be decoded second (right after base)
    so all higher level pics will assume that layer 1 was toggled before
    them. For low-delay, the first half of the higher level pics will be
    before the layer 1 toggle, while the second half will come after the
    toggle. Hence, the layer 1 toggle only needs to be updated for the
    first half of the pictures. */
    if (pcs.pred_type != kPredRandomAccess && pcs.temporal_layer_index) {
        lay0_toggle = circInc(lay0_toggle, 0, 2);
        if (pic_idx == 0) {
            lay1_toggle = static_cast<std::uint8_t>(1 - lay1_toggle);
        }
    }

    const std::uint8_t base2_idx = lay0_toggle;               // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = static_cast<std::uint8_t>(kLay1Off + lay1_toggle);  // the newest L1 picture
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);        // the oldest L1 picture
    const std::uint8_t lay2_idx = kLay2Off;  // the newest L2 picture in the DPB
    const std::uint8_t long_base_idx = 7;
    const std::uint16_t long_base_pic = 128;

    switch (pcs.temporal_layer_index) {
    case 0:
        //{4, 12, 0, 0}, // GOP Index 0 - Ref List 0
        //{ 4, 8, 0, 0 } // GOP Index 0 - Ref List 1
        av1_rps.ref_dpb_index[0] = base2_idx;
        av1_rps.ref_dpb_index[1] = base0_idx;
        if (pcs.pred_structure == kPredLowDelay) {
            av1_rps.ref_dpb_index[2] = long_base_idx;
        } else {
            av1_rps.ref_dpb_index[2] = av1_rps.ref_dpb_index[0];
        }
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = base1_idx;
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer0 toggle 0->1->2
        ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        break;

    case 1:  // Phoenix
        //{ 2, 4, 6, 0}   // GOP Index 2 - Ref List 0
        //{-2, 0, 0, 0}   // GOP Index 2 - Ref List 1
        av1_rps.ref_dpb_index[0] = base1_idx;
        av1_rps.ref_dpb_index[1] = lay1_1_idx;
        av1_rps.ref_dpb_index[2] = base0_idx;
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer1 toggle 0->1
        ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
        break;

    case 2:
        if (pcs.is_overlay) {
            // update RPS for the overlay frame.
            //{ 0, 0, 0, 0}         // GOP Index 1 - Ref List 0
            //{ 0, 0, 0, 0 }       // GOP Index 1 - Ref List 1
            for (int i = 0; i < 7; ++i) {
                av1_rps.ref_dpb_index[i] = base2_idx;
            }
        } else if (pic_idx == 0) {
            //{ 1, 3, 5, 0}      // GOP Index 1 - Ref List 0
            //{ -1, -3, 0, 0}    // GOP Index 1 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay1_0_idx;
            av1_rps.ref_dpb_index[2] = base0_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 2) {
            // { 1, 3, 2, 0},     // GOP Index 3 - Ref List 0
            // { -1,0, 0, 0}      // GOP Index 3 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay2_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL2, temporal layer 2")
        }

        av1_rps.refresh_frame_mask = pcs.is_ref ? static_cast<std::uint8_t>(1 << lay2_idx) : 0;
        break;
    default:
        // SVT_ERROR("Unexpected temporal_layer - RPS for HL2")
        break;
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    // to make sure the long base reference is in base layer
    if (pcs.pred_structure == kPredLowDelay &&
        (pcs.picture_number - ctx.last_long_base_pic) >= long_base_pic && pcs.temporal_layer_index == 0) {
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(av1_rps.refresh_frame_mask | (1 << long_base_idx));
        ctx.last_long_base_pic = pcs.picture_number;
    }
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    const bool display_ok = setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
    if (!display_ok) {
        if (pcs.temporal_layer_index < pcs.hierarchical_levels) {
            pcs.show_frame = 0;
            pcs.has_show_existing = 0;
        } else {
            pcs.show_frame = 1;
            pcs.has_show_existing = 1;

            if (pic_idx == 0) {
                pcs.show_existing_frame = lay1_1_idx;
            } else if (pic_idx == 2) {
                pcs.show_existing_frame = base2_idx;
            } else {
                // SVT_LOG("Error in GOP indexing for hierarchical level")
            }
        }
    }
}

// The RA HL3 arm (pd_process.c:2516-:2717), verbatim.
void rpsInfoRaHl3(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    std::uint8_t lay0_toggle = ctx.lay0_toggle;
    std::uint8_t lay1_toggle = ctx.lay1_toggle;
    /* The default toggling assumes that the toggle is updated in decode
    order for an RA configuration. For low-delay configurations, the
    decode order is the display order, so instead of having the base
    toggle updated before all other pictures, it is now updated last.
    Lay 1 pics in RA will typically be decoded second (right after base)
    so all higher level pics will assume that layer 1 was toggled before
    them. For low-delay, the first half of the higher level pics will be
    before the layer 1 toggle, while the second half will come after the
    toggle. Hence, the layer 1 toggle only needs to be updated for the
    first half of the pictures. */
    if (pcs.pred_type != kPredRandomAccess && pcs.temporal_layer_index) {
        lay0_toggle = circInc(lay0_toggle, 0, 2);
        if (pic_idx < 3) {
            lay1_toggle = static_cast<std::uint8_t>(1 - lay1_toggle);
        }
    }

    //pic_idx has this order:
    //         0     2    4      6
    //            1          5
    //                 3
    //                              7(could be an I)

    //DPB: Loc7|Loc6|Loc5|Loc4|Loc3|Loc2|Loc1|Loc0
    //Layer 0 : circular move 0-1-2
    //Layer 1 : circular move 3-4
    //Layer 2 : circular move 5-6
    //Layer 3 : 7
    const std::uint8_t base2_idx = lay0_toggle;               // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = static_cast<std::uint8_t>(kLay1Off + lay1_toggle);  // the newest L1 picture
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);        // the oldest L1 picture
    const std::uint8_t lay2_idx = kLay2Off;  // the newest L2 picture in the DPB
    const std::uint8_t lay3_idx = kLay3Off;  // the newest L3 picture in the DPB

    switch (pcs.temporal_layer_index) {
    case 0:
        //{8, 24, 0, 0},  // GOP Index 0 - Ref List 0
        //{ 8, 16, 0, 0 } // GOP Index 0 - Ref List 1
        av1_rps.ref_dpb_index[0] = base2_idx;
        av1_rps.ref_dpb_index[1] = base0_idx;
        av1_rps.ref_dpb_index[2] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = base1_idx;
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer0 toggle 0->1->2
        ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        break;
    case 1:
        //{ 4, 8, 12,  0},   // GOP Index 4 - Ref List 0
        //{-4,  0, 0,  0}     // GOP Index 4 - Ref List 1
        av1_rps.ref_dpb_index[0] = base1_idx;
        av1_rps.ref_dpb_index[1] = lay1_1_idx;
        av1_rps.ref_dpb_index[2] = base0_idx;
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer1 toggle 0->1
        ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
        break;
    case 2:
        if (pic_idx == 1) {
            //{  2,  4,  6,  10}    // GOP Index 2 - Ref List 0
            //{ -2, -6,  0,   0}    // GOP Index 2 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;

            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 5) {
            //{ 2, 4, 6, 10}    // GOP Index 6 - Ref List 0
            //{ -2,  0, 0,  0 } // GOP Index 6 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL3, temporal layer 2")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << lay2_idx);
        break;
    case 3:
        if (pcs.is_overlay) {
            // update RPS for the overlay frame.
            //{ 0, 0, 0, 0}        // GOP Index 1 - Ref List 0
            //{ 0, 0, 0, 0 }       // GOP Index 1 - Ref List 1
            for (int i = 0; i < 7; ++i) {
                av1_rps.ref_dpb_index[i] = base2_idx;
            }
        } else if (pic_idx == 0) {
            //{1, 5, 8, 0},     // GOP Index 1 - Ref List 0
            //{ -1, -3, -7, 0 } // GOP Index 1 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay1_0_idx;
            av1_rps.ref_dpb_index[2] = lay3_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 2) {
            //{1, 3, 2, 0}, // GOP Index 3 - Ref List 0
            //{ -1,  -5, 0,  0 } // GOP Index 3 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay3_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 4) {
            //{1, 5, 4, 0},    // GOP Index 5 - Ref List 0
            //{ -1, -3, 0, 0 } // GOP Index 5 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay3_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 6) {
            //{1, 3, 6, 0},   // GOP Index 7 - Ref List 0
            //{ -1, 0, 0, 0 } // GOP Index 7 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = lay3_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = av1_rps.ref_dpb_index[4];
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL3, temporal layer 3")
        }

        av1_rps.refresh_frame_mask = pcs.is_ref ? static_cast<std::uint8_t>(1 << lay3_idx) : 0;
        break;

    default:
        // SVT_ERROR("Unexpected temporal_layer - RPS for HL3")
        break;
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    const bool display_ok = setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
    if (!display_ok) {
        if (pcs.temporal_layer_index < pcs.hierarchical_levels) {
            pcs.show_frame = 0;
            pcs.has_show_existing = 0;
        } else {
            pcs.show_frame = 1;
            pcs.has_show_existing = 1;

            if (pic_idx == 0) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 2) {
                pcs.show_existing_frame = lay1_1_idx;
            } else if (pic_idx == 4) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 6) {
                pcs.show_existing_frame = base2_idx;
            } else {
                // SVT_LOG("Error in GOP indexing for hierarchical level")
            }
        }
    }
}

// The RA HL4 arm (pd_process.c:2718-:3018), verbatim.
void rpsInfoRaHl4(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    const std::uint8_t more_5L_refs = pcs.mrp.more_5L_refs;
    std::uint8_t lay0_toggle = ctx.lay0_toggle;
    std::uint8_t lay1_toggle = ctx.lay1_toggle;
    /* The default toggling assumes that the toggle is updated in decode
    order for an RA configuration. For low-delay configurations, the
    decode order is the display order, so instead of having the base
    toggle updated before all other pictures, it is now updated last.
    Lay 1 pics in RA will typically be decoded second (right after base)
    so all higher level pics will assume that layer 1 was toggled before
    them. For low-delay, the first half of the higher level pics will be
    before the layer 1 toggle, while the second half will come after the
    toggle. Hence, the layer 1 toggle only needs to be updated for the
    first half of the pictures. */
    if (pcs.pred_type != kPredRandomAccess && pcs.temporal_layer_index) {
        lay0_toggle = circInc(lay0_toggle, 0, 2);
        if (pic_idx < 7) {
            lay1_toggle = static_cast<std::uint8_t>(1 - lay1_toggle);
        }
    }
    //pic_idx has this order:
    //         0     2    4      6    8     10     12      14
    //            1          5           9            13
    //                 3                        11
    //                              7
    //                                                          15(could be an I)

    //DPB: Loc7|Loc6|Loc5|Loc4|Loc3|Loc2|Loc1|Loc0
    //Layer 0 : circular move 0-1-2
    //Layer 1 : circular move 3-4
    //Layer 2 : DPB Location 5
    //Layer 3 : DPB Location 6
    //Layer 4 : DPB Location 7
    const std::uint8_t base2_idx = lay0_toggle;               // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = static_cast<std::uint8_t>(kLay1Off + lay1_toggle);  // the newest L1 picture
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);        // the oldest L1 picture
    const std::uint8_t lay2_idx = kLay2Off;  // the newest L2 picture in the DPB
    const std::uint8_t lay3_idx = kLay3Off;  // the newest L3 picture in the DPB
    const std::uint8_t lay4_idx = kLay4Off;  // the newest L4 picture in the DPB

    switch (pcs.temporal_layer_index) {
    case 0:
        //{16, 48, 0, 0},      // GOP Index 0 - Ref List 0
        //{16, 32, 0, 0}       // GOP Index 0 - Ref List 1
        av1_rps.ref_dpb_index[0] = base2_idx;
        av1_rps.ref_dpb_index[1] = base0_idx;
        av1_rps.ref_dpb_index[2] = more_5L_refs ? lay1_1_idx : av1_rps.ref_dpb_index[0];  // 48:p24
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = base1_idx;
        av1_rps.ref_dpb_index[6] = more_5L_refs ? lay1_0_idx : av1_rps.ref_dpb_index[4];  // 48:p8

        // Layer0 toggle 0->1->2
        ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        break;

    case 1:
        //{  8, 16, 24, 0},   // GOP Index 8 - Ref List 0
        //{ -8, 0, 0, 0}      // GOP Index 8 - Ref List 1
        av1_rps.ref_dpb_index[0] = base1_idx;
        av1_rps.ref_dpb_index[1] = lay1_1_idx;
        av1_rps.ref_dpb_index[2] = base0_idx;
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = lay2_idx;
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];  // 40:-30

        // Layer1 toggle 0->1
        ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
        break;

    case 2:
        if (pic_idx == 3) {
            //{  4,   8,  12,  20 },  // GOP Index 4 - Ref List 0
            //{ -4, -12,  0,  0 }     // GOP Index 4 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;

            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = more_5L_refs ? lay3_idx : av1_rps.ref_dpb_index[4];  // 36:+30
        } else if (pic_idx == 11) {
            //{ 4, 8, 12, 0},       // GOP Index 12 - Ref List 0
            //{ -4,  0, 0,  0 }     // GOP Index 12 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay3_idx;

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = lay4_idx;
            av1_rps.ref_dpb_index[6] = more_5L_refs ? lay1_0_idx : av1_rps.ref_dpb_index[4];  // 44:+24
        } else {
            // SVT_LOG("Error in MG indexing - HL4, temporal layer 2")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << kLay2Off);
        break;

    case 3:
        if (pic_idx == 1) {
            //{ 2, 4, 10, 18},        // GOP Index 2 - Ref List 0
            //{ -2, -6, -14,  0 }   // GOP Index 2 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 5) {
            //{ 2, 4, 6, 14},        // GOP Index 6 - Ref List 0
            //{ -2, -10,  0,  0 }   // GOP Index 6 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = more_5L_refs ? lay4_idx : av1_rps.ref_dpb_index[4];  // 38:p35
        } else if (pic_idx == 9) {
            //{ 2, 4, 10, 18},       // GOP Index 10 - Ref List 0
            //{ -2, -6,  0,  0 }    // GOP Index 10 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 13) {
            //{ 2, 4, 6, 14},    // GOP Index 14 - Ref List 0
            //{ -2, 0,  0, 0 }   // GOP Index 14 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = lay4_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL4, temporal layer 3")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << lay3_idx);
        break;

    case 4:
        if (pcs.is_overlay) {
            // update RPS for the overlay frame.
            //{ 0, 0, 0, 0}  // GOP Index 1 - Ref List 0
            //{ 0, 0, 0, 0 } // GOP Index 1 - Ref List 1
            for (int i = 0; i < 7; ++i) {
                av1_rps.ref_dpb_index[i] = base2_idx;
            }
        } else if (pic_idx == 0) {
            //{ 1, 9, 8, 17},   // GOP Index 1 - Ref List 0
            //{ -1, -3, -7, 0 } // GOP Index 1 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay1_0_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = lay1_1_idx;
        } else if (pic_idx == 2) {
            //{ 1, 3, 2, 11},  // GOP Index 3 - Ref List 0
            //{ -1, -5, -13, 0 }   // GOP Index 3 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 4) {
            //{ 1, 5, 4, 13},  // GOP Index 5 - Ref List 0
            //{ -1, -3, -11, 0 }   // GOP Index 5 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 6) {
            //{ 1, 3, 6, 7},  // GOP Index 7 - Ref List 0
            //{ -1, -9, 0, 0 }   // GOP Index 7 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = more_5L_refs ? lay1_0_idx : av1_rps.ref_dpb_index[4];  // 39:p24
        } else if (pic_idx == 8) {
            //{ 1, 9, 8, 17},  // GOP Index 9 - Ref List 0
            //{ -1, -3, -7, 0 }   // GOP Index 9 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 10) {
            //{ 1, 3, 2, 11},  // GOP Index 11 - Ref List 0
            //{ -1, -5, 0, 0 }   // GOP Index 11 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 12) {
            //{ 1, 5, 4, 13},  // GOP Index 13 - Ref List 0
            //{ -1, -3, 0, 0 }   // GOP Index 13 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 14) {
            //{ 1, 3, 6, 7},  // GOP Index 15 - Ref List 0
            //{ -1, 0, 0, 0 }   // GOP Index 15 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay4_idx;
            av1_rps.ref_dpb_index[3] = lay1_1_idx;
            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = base1_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL4, temporal layer 4")
        }

        av1_rps.refresh_frame_mask = pcs.is_ref ? static_cast<std::uint8_t>(1 << lay4_idx) : 0;
        break;

    default:
        // SVT_ERROR("Unexpected temporal_layer - RPS for HL4")
        break;
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    const bool display_ok = setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
    if (!display_ok) {
        if (pcs.temporal_layer_index < pcs.hierarchical_levels) {
            pcs.show_frame = 0;
            pcs.has_show_existing = 0;
        } else {
            pcs.show_frame = 1;
            pcs.has_show_existing = 1;

            if (pic_idx == 0) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 2) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 4) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 6) {
                pcs.show_existing_frame = lay1_1_idx;
            } else if (pic_idx == 8) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 10) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 12) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 14) {
                pcs.show_existing_frame = base2_idx;
            } else {
                // SVT_LOG("Error in GOP indexing for hierarchical level")
            }
        }
    }
}

// The RA HL5 arm (pd_process.c:3019-:3489), verbatim.
void rpsInfoRaHl5(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    Av1RpsNode& av1_rps = pcs.av1_ref_signal;
    std::uint8_t lay0_toggle = ctx.lay0_toggle;
    std::uint8_t lay1_toggle = ctx.lay1_toggle;
    /* The default toggling assumes that the toggle is updated in decode
    order for an RA configuration. For low-delay configurations, the
    decode order is the display order, so instead of having the base
    toggle updated before all other pictures, it is now updated last.
    Lay 1 pics in RA will typically be decoded second (right after base)
    so all higher level pics will assume that layer 1 was toggled before
    them. For low-delay, the first half of the higher level pics will be
    before the layer 1 toggle, while the second half will come after the
    toggle. Hence, the layer 1 toggle only needs to be updated for the
    first half of the pictures. */
    if (pcs.pred_type != kPredRandomAccess && pcs.temporal_layer_index) {
        lay0_toggle = circInc(lay0_toggle, 0, 2);
        if (pic_idx < 15) {
            lay1_toggle = static_cast<std::uint8_t>(1 - lay1_toggle);
        }
    }

    //DPB: Loc7|Loc6|Loc5|Loc4|Loc3|Loc2|Loc1|Loc0
    //Layer 0 : circular move 0-1-2
    //Layer 1 : circular move 3-4
    //Layer 2 : DPB Location 5
    //Layer 3 : DPB Location 6
    //Layer 4 : DPB Location 7
    const std::uint8_t base2_idx = lay0_toggle;               // the newest L0 picture in the DPB
    const std::uint8_t base1_idx = circDec(base2_idx, 0, 2);  // the middle L0 picture in the DPB
    const std::uint8_t base0_idx = circDec(base1_idx, 0, 2);  // the oldest L0 picture in the DPB

    const std::uint8_t lay1_1_idx = static_cast<std::uint8_t>(kLay1Off + lay1_toggle);  // the newest L1 picture
    const std::uint8_t lay1_0_idx = circDec(lay1_1_idx, kLay1Off, kLay1Off + 1);        // the oldest L1 picture
    const std::uint8_t lay2_idx = kLay2Off;  // the newest L2 picture in the DPB
    const std::uint8_t lay3_idx = kLay3Off;  // the newest L3 picture in the DPB
    const std::uint8_t lay4_idx = kLay4Off;  // the newest L4 picture in the DPB

    switch (pcs.temporal_layer_index) {
    case 0:
        //{32, 64, 96, 0}, // GOP Index 0 - Ref List 0
        //{ 32, 48, 0, 0 } // GOP Index 0 - Ref List 1
        av1_rps.ref_dpb_index[0] = base2_idx;
        av1_rps.ref_dpb_index[1] = base1_idx;
        av1_rps.ref_dpb_index[2] = base0_idx;
        av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = lay1_1_idx;
        av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];

        // Layer0 toggle 0->1->2
        ctx.lay0_toggle = circInc(ctx.lay0_toggle, 0, 2);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << ctx.lay0_toggle);
        break;

    case 1:
        //{16, 32, 48, 64}, // GOP Index 16 - Ref List 0
        //{-16, 24, 20, 0} // GOP Index 16 - Ref List 1
        av1_rps.ref_dpb_index[0] = base1_idx;
        av1_rps.ref_dpb_index[1] = lay1_1_idx;
        av1_rps.ref_dpb_index[2] = base0_idx;
        av1_rps.ref_dpb_index[3] = lay1_0_idx;

        av1_rps.ref_dpb_index[4] = base2_idx;
        av1_rps.ref_dpb_index[5] = lay2_idx;
        av1_rps.ref_dpb_index[6] = lay3_idx;

        // Layer1 toggle 0->1
        ctx.lay1_toggle = static_cast<std::uint8_t>(1 - ctx.lay1_toggle);
        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << (kLay1Off + ctx.lay1_toggle));
        break;
    case 2:
        if (pic_idx == 7) {
            //{8, 16, 24, 0}, // GOP Index 8 - Ref List 0
            //{-8, -24, 12, 0 } // GOP Index 8 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = lay3_idx;
        } else if (pic_idx == 23) {
            //{8, 16, 24, 0}    // GOP Index 24 - Ref List 0
            //{-8, 10, 40, 0} // GOP Index 24 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = lay4_idx;
            av1_rps.ref_dpb_index[6] = lay1_0_idx;
        } else {
            // SVT_LOG("Error in MG indexing - HL5, temporal layer 2")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << kLay2Off);
        break;

    case 3:
        if (pic_idx == 3) {
            //{4, 8, 20, 36}, // GOP Index 4 - Ref List 0
            //{-4, -12, -28, 0} // GOP Index 4 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base0_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 11) {
            //{1, 3, 11, 27}, // GOP Index 12 - Ref List 0
            //{-4, -20, 5, 0} // GOP Index 12 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 19) {
            //{4, 8, 20, 0}, // GOP Index 20 - Ref List 0
            //{-4, -12, 0, 0} // GOP Index 20 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 27) {
            //{4, 8, 12, 28}, // GOP Index 28 - Ref List 0
            //{-4, 60, 0, 0} // GOP Index 28 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;

            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = base0_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else {
            // SVT_LOG("Error in MG indexing - HL5, temporal layer 3")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << kLay3Off);
        break;

    case 4:
        if (pic_idx == 1) {
            //{2, 4, 18, -30}, // GOP Index 2 - Ref List 0
            //{-2, -6, -14, 0} // GOP Index 2 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base2_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = lay1_1_idx;
        } else if (pic_idx == 5) {
            //{2, 4, 6, 22}, // GOP Index 6 - Ref List 0
            //{-2, -10, -26, 0} // GOP Index 6 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 9) {
            //{2, 4, 10, 26}, // GOP Index 10 - Ref List 0
            //{-2, -6, -22, 0} // GOP Index 10 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 13) {
            //{2, 4, 6, 14}, // GOP Index 14 - Ref List 0
            //{-2, -18, 0, 0} // GOP Index 14 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = lay2_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 17) {
            //{2, 4, 18,  34}, // GOP Index 18 - Ref List 0
            //{-2, -6, -14, 0} // GOP Index 18 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 21) {
            //{2, 4, 6, 22}, // GOP Index 22 - Ref List 0
            //{-2, -10, 0, 0} // GOP Index 22 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 25) {
            //{2, 4, 10, 26}, // GOP Index 26 - Ref List 0
            //{-2, -6, 0, 0} // GOP Index 26 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = av1_rps.ref_dpb_index[4];
        } else if (pic_idx == 29) {
            //{2, 4, 6, 14}, // GOP Index 30 - Ref List 0
            //{-2, 30, 62, 0} // GOP Index 30 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay4_idx;
            av1_rps.ref_dpb_index[2] = lay2_idx;
            av1_rps.ref_dpb_index[3] = lay1_1_idx;
            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = base1_idx;
            av1_rps.ref_dpb_index[6] = base0_idx;
        } else {
            // SVT_LOG("Error in MG indexing - HL5, temporal layer 4")
        }

        av1_rps.refresh_frame_mask = static_cast<std::uint8_t>(1 << kLay4Off);
        break;

    case 5:
        if (pcs.is_overlay) {
            // update RPS for the overlay frame.
            //{ 0, 0, 0, 0}  // GOP Index 1 - Ref List 0
            //{ 0, 0, 0, 0 } // GOP Index 1 - Ref List 1
            for (int i = 0; i < 7; ++i) {
                av1_rps.ref_dpb_index[i] = base2_idx;
            }
        } else if (pic_idx == 0) {
            //{1, 17, -15, -31}, // GOP Index 1 - Ref List 0
            //{-1, -3, -7, 0} // GOP Index 1 - Ref List 1
            av1_rps.ref_dpb_index[0] = base1_idx;
            av1_rps.ref_dpb_index[1] = lay1_0_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base2_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay3_idx;
            av1_rps.ref_dpb_index[6] = lay2_idx;
        } else if (pic_idx == 2) {
            //{1, 3, 19, -29}, // GOP Index 3 - Ref List 0
            //{-1, -5, -13, 0} // GOP Index 3 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base2_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = lay1_1_idx;
        } else if (pic_idx == 4) {
            //{1, 5, 21, 0}, // GOP Index 5 - Ref List 0
            //{-1, -3, -11, 0} // GOP Index 5 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = lay1_1_idx;
        } else if (pic_idx == 6) {
            //{1, 3, 7, 0}, // GOP Index 7 - Ref List 0
            //{-1, -9, -25, 0} // GOP Index 7 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 8) {
            //{1, 9, 25, 0}, // GOP Index 9 - Ref List 0
            //{-1, -3, -7, 0} // GOP Index 9 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = av1_rps.ref_dpb_index[0];
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay3_idx;
            av1_rps.ref_dpb_index[6] = lay1_1_idx;
        } else if (pic_idx == 10) {
            //{1, 3, 11, 27}, // GOP Index 11 - Ref List 0
            //{-1, -5, -21, 0} // GOP Index 11 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 12) {
            //{1, 5, 13, 29}, // GOP Index 13 - Ref List 0
            //{-1, -3, -19, 0} // GOP Index 13 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 14) {
            //{1, 3, 7, 31}, // GOP Index 15 - Ref List 0
            //{ -1, -17, 15, 0 } // GOP Index 15 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay2_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay1_1_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = base1_idx;
        } else if (pic_idx == 16) {
            //{1, 17, 33, -15}, // GOP Index 17 - Ref List 0
            //{-1, -3, -7, 0} // GOP Index 17 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay1_1_idx;
            av1_rps.ref_dpb_index[1] = base1_idx;
            av1_rps.ref_dpb_index[2] = lay1_0_idx;
            av1_rps.ref_dpb_index[3] = base2_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay3_idx;
            av1_rps.ref_dpb_index[6] = lay2_idx;
        } else if (pic_idx == 18) {
            //{1, 3, 19, 35}, // GOP Index 19 - Ref List 0
            //{-1, -5, -13, 0} // GOP Index 19 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 20) {
            //{1, 5, 21, 37}, // GOP Index 21 - Ref List 0
            //{-1, -3, -11, 0} // GOP Index 21 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay2_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 22) {
            //{1, 3, 7, 23}, // GOP Index 23 - Ref List 0
            //{-1, -9, 55, 0} // GOP Index 23 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay2_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = base0_idx;
        } else if (pic_idx == 24) {
            //{1, 9, 25, 41}, // GOP Index 25 - Ref List 0
            //{-1, -3, -7, 0} // GOP Index 25 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay2_idx;
            av1_rps.ref_dpb_index[1] = lay1_1_idx;
            av1_rps.ref_dpb_index[2] = base1_idx;
            av1_rps.ref_dpb_index[3] = lay1_0_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = lay3_idx;
            av1_rps.ref_dpb_index[6] = base2_idx;
        } else if (pic_idx == 26) {
            //{1, 3, 11, 27}, // GOP Index 27 - Ref List 0
            //{-1, -5, 59, 0} // GOP Index 27 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay3_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = base0_idx;
        } else if (pic_idx == 28) {
            //{1, 5, 13, 29}, // GOP Index 29 - Ref List 0
            //{-1, -3, 61, 0} // GOP Index 29 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay3_idx;
            av1_rps.ref_dpb_index[1] = lay2_idx;
            av1_rps.ref_dpb_index[2] = lay1_1_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = lay4_idx;
            av1_rps.ref_dpb_index[5] = base2_idx;
            av1_rps.ref_dpb_index[6] = base0_idx;
        } else if (pic_idx == 30) {
            //{1, 3, 7, 31}, // GOP Index 31 - Ref List 0
            //{ -1, 15, 63, 0 } // GOP Index 31 - Ref List 1
            av1_rps.ref_dpb_index[0] = lay4_idx;
            av1_rps.ref_dpb_index[1] = lay3_idx;
            av1_rps.ref_dpb_index[2] = lay2_idx;
            av1_rps.ref_dpb_index[3] = base1_idx;
            av1_rps.ref_dpb_index[4] = base2_idx;
            av1_rps.ref_dpb_index[5] = lay1_1_idx;
            av1_rps.ref_dpb_index[6] = base0_idx;
        } else {
            // SVT_LOG("Error in MG indexing - HL5, temporal layer 5")
        }

        av1_rps.refresh_frame_mask = 0;
        break;

    default:
        // SVT_ERROR("Unexpected temporal_layer - RPS for HL5")
        break;
    }

    updateRefPocArray(av1_rps.ref_dpb_index, av1_rps.ref_poc_array, ctx.dpb_picture_number);

    rpsSetRefListCountsImpl(pcs, ctx);
    pruneRefs(av1_rps, pcs.ref_list0_count, pcs.ref_list1_count);

    PdDisplayCtx disp_ctx{};
    disp_ctx.mini_gop_length = ctx.mini_gop_length;
    PdPcsDisplay disp = rpsDisplayCarrier(pcs);
    const bool display_ok = setFrameDisplayParams(disp, disp_ctx, mg_idx);
    pcs.show_frame = disp.show_frame;
    pcs.has_show_existing = disp.has_show_existing;
    if (!display_ok) {
        if (pcs.temporal_layer_index < pcs.hierarchical_levels) {
            pcs.show_frame = 0;
            pcs.has_show_existing = 0;
        } else {
            pcs.show_frame = 1;
            pcs.has_show_existing = 1;

            if (pic_idx == 0) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 2) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 4) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 6) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 8) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 10) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 12) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 14) {
                pcs.show_existing_frame = lay1_1_idx;
            } else if (pic_idx == 16) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 18) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 20) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 22) {
                pcs.show_existing_frame = lay2_idx;
            } else if (pic_idx == 24) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 26) {
                pcs.show_existing_frame = lay3_idx;
            } else if (pic_idx == 28) {
                pcs.show_existing_frame = lay4_idx;
            } else if (pic_idx == 30) {
                pcs.show_existing_frame = base2_idx;
            } else {
                // SVT_LOG("Error in MG indexing for hierarchical level")
            }
        }
    }
}

// The RpsPcs -> SframePcs bridge (the set_sframe_type family).
namespace {
SframePcs rpsToSframePcs(const RpsPcs& pcs) {
    SframePcs s{};
    s.temporal_layer_index = pcs.temporal_layer_index;
    s.picture_number = pcs.picture_number;
    s.decode_order = pcs.decode_order;
    s.frame_type = pcs.frame_type;
    s.picture_qp = 0;
    s.qp_on_the_fly = 0;
    s.sframe_qp_offset = 0;
    s.sframe_ref_pruned = 0;
    s.pred_structure = pcs.pred_structure;
    s.hierarchical_levels = pcs.scs_hierarchical_levels;
    s.intra_period_length = pcs.intra_period_length;
    s.sframe_qp = pcs.sframe_qp;
    s.sframe_qp_offset_cfg = pcs.sframe_qp_offset_cfg;
    s.min_qp_allowed = pcs.min_qp_allowed;
    s.max_qp_allowed = pcs.max_qp_allowed;
    s.sframe_posi = pcs.sframe_posi;
    s.av1_ref_signal = pcs.av1_ref_signal;
    s.error_resilient_mode = 0;
    return s;
}

// The RpsPcs -> PdPcsRefMgmt bridge (set_key_frame_rps /
// apply_ref_mgmt_events).
PdPcsRefMgmt rpsToRefMgmt(const RpsPcs& pcs) {
    PdPcsRefMgmt m{};
    m.ref_mgmt = RefMgmt{pcs.ref_mgmt_store_id, pcs.ref_mgmt_clear_id, pcs.ref_mgmt_use_id};
    m.av1_ref_signal = pcs.av1_ref_signal;
    m.picture_number = pcs.picture_number;
    m.temporal_layer_index = pcs.temporal_layer_index;
    m.is_overlay = pcs.is_overlay;
    m.ref_list0_count = pcs.ref_list0_count;
    m.ref_list1_count = pcs.ref_list1_count;
    m.show_frame = pcs.show_frame;
    m.has_show_existing = pcs.has_show_existing;
    m.scs.rtc = pcs.rtc;
    m.scs.hierarchical_levels = static_cast<std::uint8_t>(pcs.scs_hierarchical_levels);
    m.scs.pred_structure = pcs.pred_structure;
    m.scs.max_managed_refs = pcs.max_managed_refs;
    m.scs.ld_reduce_ref_buffs = pcs.mrp.ld_reduce_ref_buffs;
    return m;
}

void refMgmtCopyBack(const PdPcsRefMgmt& m, RpsPcs& pcs) {
    pcs.av1_ref_signal = m.av1_ref_signal;
    pcs.ref_list0_count = m.ref_list0_count;
    pcs.ref_list1_count = m.ref_list1_count;
    pcs.show_frame = m.show_frame;
    pcs.has_show_existing = m.has_show_existing;
    pcs.ref_mgmt_store_id = m.ref_mgmt.store_id;
    pcs.ref_mgmt_clear_id = m.ref_mgmt.clear_id;
    pcs.ref_mgmt_use_id = m.ref_mgmt.use_id;
}

void sframeCopyBack(const SframePcs& s, RpsPcs& pcs) {
    pcs.frame_type = s.frame_type;
    pcs.picture_qp = s.picture_qp;
    pcs.qp_on_the_fly = s.qp_on_the_fly;
    pcs.sframe_qp_offset = s.sframe_qp_offset;
    pcs.av1_ref_signal = s.av1_ref_signal;
}
}  // namespace

// The dispatch (pd_process.c:1913-:3510), verbatim over the carriers.
void generateRpsInfo(RpsPcs& pcs, PdCtx& ctx, SframeEnc& enc, std::uint32_t pic_idx, std::uint32_t mg_idx) {
    if (pcs.allintra) {
        pcs.is_ref = 0;
    } else {
        pcs.is_ref = isPicUsedAsRef(pcs.hierarchical_levels, pcs.temporal_layer_index, pic_idx,
                                    pcs.mrp.referencing_scheme, pcs.is_overlay != 0)
            ? 1
            : 0;
    }

    // Set frame type
    if (pcs.slice_type == kISlice) {
        pcs.av1_ref_signal.refresh_frame_mask = 0xFF;
        if (pcs.frame_type == kKeyFrame) {
            PdPcsRefMgmt m = rpsToRefMgmt(pcs);
            setKeyFrameRps(m, &ctx);
            refMgmtCopyBack(m, pcs);
            rpsSetRefListCountsImpl(pcs, ctx);
            // IS_SFRAME_FLEXIBLE_INSERT (definitions.h:2185).
            if (pcs.sframe_mode == kSframeFlexibleBase || pcs.sframe_mode == kSframeDecPosiBase) {
                SframeCfg cfg{};
                cfg.sframe_dist = pcs.sframe_dist;
                cfg.sframe_mode = pcs.sframe_mode;
                SframePcs s = rpsToSframePcs(pcs);
                decideSframeMg(&s, cfg, &ctx);
                sframeCopyBack(s, pcs);
            }
            // KF refreshes all 8 slots; set_key_frame_rps already reset
            // the managed-ref state. If the app STOREd this KF, record
            // (slot, pic_id) now.
            PdPcsRefMgmt m2 = rpsToRefMgmt(pcs);
            applyRefMgmtEvents(m2, &ctx);
            refMgmtCopyBack(m2, pcs);
            return;
        }
    } else {
        // test s-frame on base layer inter frames
        if (pcs.sframe_dist > 0 || pcs.sframe_posi.sframe_posis != nullptr) {
            SframeCfg cfg{};
            cfg.sframe_dist = pcs.sframe_dist;
            cfg.sframe_mode = pcs.sframe_mode;
            SframePcs s = rpsToSframePcs(pcs);
            setSframeType(&s, cfg, &ctx);
            sframeCopyBack(s, pcs);
        }
    }

    if (pcs.rtc && pcs.hierarchical_levels == 0) {
        rpsInfoRtcFlat(pcs, ctx, mg_idx);
    } else if (pcs.pred_structure == kPredLowDelay && pcs.rate_control_mode == 0 /* CQP_OR_CRF */) {
        rpsInfoLdCqp(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.pred_structure == kPredLowDelay && pcs.rate_control_mode == 2 /* CBR */) {
        rpsInfoLdCbr(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.hierarchical_levels == 0) {
        rpsInfoRaHl0(pcs, ctx, mg_idx);
    } else if (pcs.hierarchical_levels == 1) {
        rpsInfoRaHl1(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.hierarchical_levels == 2) {
        rpsInfoRaHl2(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.hierarchical_levels == 3) {
        rpsInfoRaHl3(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.hierarchical_levels == 4) {
        rpsInfoRaHl4(pcs, ctx, pic_idx, mg_idx);
    } else if (pcs.hierarchical_levels == 5) {
        rpsInfoRaHl5(pcs, ctx, pic_idx, mg_idx);
    } else {
        // SVT_ERROR("Unsupported MG structure!"); exit(0);
    }

    if (pcs.frame_type == kSFrame) {
        SframePcs s = rpsToSframePcs(pcs);
        setSframeRps(&s, &enc, &ctx);
        sframeCopyBack(s, pcs);
    }

    // Ref-frame management: apply STORE/USE events after any
    // branch-specific RPS computation (incl. S-FRAME) but before the
    // AV1-overlay refresh reset below.
    {
        PdPcsRefMgmt m = rpsToRefMgmt(pcs);
        applyRefMgmtEvents(m, &ctx);
        refMgmtCopyBack(m, pcs);
    }

    // This should already be the case
    if (pcs.is_overlay) {
        pcs.av1_ref_signal.refresh_frame_mask = 0;
    }
}

// P4-6: the RPS output projected onto the frame-header state the l8 writer
// and the session consume. The allintra KEY_FRAME RPS leaves refresh_frame_mask
// at 0xFF (pd_process.c:1933), is_ref 0 (:1924-1926), ref lists 0
// (setRefListCounts I_SLICE arm, pd_helpers.cpp:514-518), show_frame 1 /
// has_show_existing 0 (set_key_frame_rps, :1482-1494), and leaves the
// zero-initialised ref_dpb_index untouched (early return :1946-1953).
// primary_ref_frame does not travel in the RPS output; for intra-only frames
// it is PRIMARY_REF_NONE (7) (spec 5.9.2; resource_coordination_process.c:411
// default, pic_manager_process.c:866/871 for inter).
void rpsHeaderState(const RpsPcs& pcs, RpsHeaderState* out, int frameEndCdfUpdateMode) {
    if (out == nullptr) return;
    RpsHeaderState s{};
    const bool intraOnly = pcs.frame_type == kKeyFrame || pcs.frame_type == kIntraOnlyFrame ||
                           pcs.slice_type == kISlice;
    s.frame_type = pcs.frame_type;
    s.refresh_frame_mask = pcs.av1_ref_signal.refresh_frame_mask;
    // F1: with frame_end_cdf_update_mode = 1 a P_SLICE uses ref_index = 0
    // (pic_manager_process.c:803/:862-864), i.e. primary_ref_frame 0 selects
    // ref_frame_idx[0] = LAST; I_SLICE keeps PRIMARY_REF_NONE (7) (:866).
    // mode 0 keeps the pre-F1 inference (primary_ref always 7).
    s.primary_ref_frame =
        (frameEndCdfUpdateMode != 0 && !intraOnly) ? 0 : 7;  // PRIMARY_REF_NONE = 7
    s.refresh_frame_context = frameEndCdfUpdateMode != 0 ? 1 : 0;  // 1 BACKWARD, 0 DISABLED
    s.is_ref = pcs.is_ref;
    s.show_frame = pcs.show_frame;
    s.has_show_existing = pcs.has_show_existing;
    s.show_existing_frame = pcs.show_existing_frame;
    s.ref_list0_count = pcs.ref_list0_count;
    s.ref_list1_count = pcs.ref_list1_count;
    for (int i = 0; i < 7; ++i) s.ref_dpb_index[i] = pcs.av1_ref_signal.ref_dpb_index[i];
    *out = s;
}

// ---------------------------------------------------------------------------
// PD17: the overlay analysis.
// ---------------------------------------------------------------------------

// perform_simple_picture_analysis_for_overlay
// (pd_process.c:3515-:3568), verbatim over the carrier + the callables.
void performSimplePictureAnalysisForOverlay(OverlayPcs& pcs, void* scs, const OverlayCallees& callees) {
    // Pad pictures to multiple min cu size
    callees.padToMinBlk(scs, nullptr /* input_pic travels opaquely with the pcs window */);

    // Pre processing operations performed on the input picture
    callees.preProcessingOperations(&pcs, scs);

    if (pcs.color_format >= kEbYuv422) {
        // Jing: Do the conversion of 422/444=>420 here since it's
        // multi-threaded kernel. Reuse the Y, only add cb/cr in the
        // newly created buffer desc. NOTE: since denoise may change
        // the src, so this part is after
        // svt_aom_picture_pre_processing_operations().
        callees.downSampleChroma(nullptr, nullptr);
        pcs.chroma_ds_is_input = false;
    } else {
        pcs.chroma_ds_is_input = true;
    }

    // R2R FIX: copying input_pic to input_padded_pic for
    // motion_estimate_sb needs it
    {
        std::uint8_t* pa = pcs.padded_y;
        const std::uint8_t* in = pcs.input_y;
        for (std::uint32_t row = 0; row < pcs.input_height; row++) {
            std::memcpy(pa + row * pcs.padded_y_stride, in + row * pcs.input_y_stride,
                        sizeof(std::uint8_t) * pcs.input_width);
        }
    }

    // Pad input picture to complete border SBs
    callees.padToSb(nullptr);
    // 1/4 & 1/16 input picture downsampling through filtering
    callees.downsampleFiltering(nullptr, nullptr, nullptr, nullptr);

    // Gathering statistics of input picture, including Variance
    // Calculation, Histogram Bins
    callees.gatheringStatistics(scs, &pcs, nullptr, nullptr);

    for (int i = 0; i < 5; ++i) {
        pcs.sc_class[i] = pcs.alt_sc_class[i];
    }
}

// initialize_overlay_frame (pd_process.c:3573-:3594), verbatim.
void initializeOverlayFrame(OverlayPcs& pcs, const OverlayPcs& alt_ref_pcs, const OverlayCallees& callees) {    pcs.scene_change_flag = 0;
    pcs.cra_flag = 0;
    pcs.idr_flag = 0;
    pcs.last_idr_picture = alt_ref_pcs.last_idr_picture;
    pcs.pred_structure = alt_ref_pcs.pred_structure;
    pcs.pred_struct_index = alt_ref_pcs.pred_struct_index;
    pcs.pic_idx_in_mg = alt_ref_pcs.pic_idx_in_mg;
    pcs.hierarchical_levels = alt_ref_pcs.hierarchical_levels;
    pcs.hierarchical_layers_diff = 0;
    pcs.init_pred_struct_position_flag = 0;
    pcs.pre_assignment_buffer_count = alt_ref_pcs.pre_assignment_buffer_count;
    pcs.slice_type = kBSlice;
    // set the overlay frame as non reference frame with max temporal
    // layer index
    pcs.temporal_layer_index = pcs.hierarchical_levels;
    pcs.is_highest_layer = 1;
    pcs.ref_list0_count = 1;
    pcs.ref_list1_count = 0;

    performSimplePictureAnalysisForOverlay(pcs, nullptr, callees);
}

// ---------------------------------------------------------------------------
// PD18: the remaining carrier-able helpers.
// ---------------------------------------------------------------------------

// calc_ahd (pd_process.c:56-:84), verbatim over the flat columns.
std::uint32_t calcAhd(const std::uint32_t* input_hist, const std::uint32_t* ref_hist,
                      std::uint32_t regions_per_width, std::uint32_t regions_per_height,
                      std::uint32_t region_width, std::uint32_t region_height, std::uint8_t* active_region_cnt) {
    std::uint32_t ahd = 0;
    // Loop over regions inside the picture

    for (std::uint32_t region_in_picture_width_index = 0;
         region_in_picture_width_index < regions_per_width;
         region_in_picture_width_index++) {  // loop over horizontal regions
        for (std::uint32_t region_in_picture_height_index = 0;
             region_in_picture_height_index < regions_per_height;
             region_in_picture_height_index++) {  // loop over vertical regions
            std::uint32_t ahd_per_region = 0;
            const std::uint32_t region_base =
                ((region_in_picture_width_index * kMaxRegionsInHeight) + region_in_picture_height_index) *
                kHistogramNumberOfBins;
            for (std::uint32_t bin = 0; bin < kHistogramNumberOfBins; ++bin) {
                const std::int32_t d = static_cast<std::int32_t>(input_hist[region_base + bin]) -
                    static_cast<std::int32_t>(ref_hist[region_base + bin]);
                ahd_per_region += d < 0 ? static_cast<std::uint32_t>(-d) : static_cast<std::uint32_t>(d);
            }

            ahd += ahd_per_region;
            if (ahd_per_region > (region_width * region_height)) {
                (*active_region_cnt)++;
            }
        }
    }
    return ahd;
}

// svt_aom_tf_max_ref_per_struct (Globals/enc_handle.c:2502-:2516).
std::uint32_t tfMaxRefPerStruct(std::uint32_t hierarchical_levels, std::uint8_t type, bool direction) {
    std::uint32_t max_ref_per;
    (void)direction;
    if (type == 0) {  // I_SLICE
        max_ref_per = 1u << hierarchical_levels;
    } else if (type == 1) {  // BASE
        max_ref_per = kTfMaxBaseRefPics;
    } else {  // L1
        max_ref_per = hierarchical_levels < 5 ? kTfMaxL1RefPicsSub6L : kTfMaxL1RefPics6L;
    }

    return max_ref_per;
}

// low_delay_store_tf_pictures (pd_process.c:4140-:4158).
void lowDelayStoreTfPictures(PdCtx* ctx, void* pic, const LowDelayScs& scs, const TfLiveCountWall& wall) {
    const std::uint32_t mg_size = 1u << (scs.sframe_mode == kSframeFlexibleBase ||
                                                 scs.sframe_mode == kSframeDecPosiBase
                                             ? static_cast<std::uint32_t>(ctx->sframe_hier_lvls)
                                             : scs.hierarchical_levels);
    const std::uint32_t tot_past = scs.max_num_past_pics;
    // The pcs window: temporal_layer_index / pic_idx_in_mg travel as
    // the two scalars the caller extracted (the store condition).
    // The reference reads them from the pcs; the port threads them
    // through the LowDelayScs carrier's companion fields.
    if (scs.temporal_layer_index != 0 && scs.pic_idx_in_mg + 1 + tot_past >= mg_size) {
        // store this picture to be used for TF-ing upcoming base
        ctx->tf_pic_array[ctx->tf_pic_arr_cnt++] = pic;

        // increment live count of these ressources to be used by TF of
        // upcoming base. will be released once TF is done (the wall).
        wall.inc(wall.user, pic);
    }
}

// low_delay_release_tf_pictures (pd_process.c:4164-:4182).
void lowDelayReleaseTfPictures(PdCtx* ctx, const TfLiveCountWall& wall) {
    for (std::uint32_t pic_it = 0; pic_it < ctx->tf_pic_arr_cnt; pic_it++) {
        void* past_pcs = ctx->tf_pic_array[pic_it];

        // The reference releases input_pic, y8b (when present),
        // pa_ref_pic, scs and the pcs wrapper - one wall call per
        // stored entry here.
        wall.releaseEntry(wall.user, past_pcs);
    }

    std::memset(ctx->tf_pic_array, 0, ctx->tf_pic_arr_cnt * sizeof(void*));
    ctx->tf_pic_arr_cnt = 0;
}

// set_layer_depth (pd_process.c:4597-:4604).
void setLayerDepth(TfPcsLike& pcs) {
    if (pcs.frame_type == kKeyFrame) {
        pcs.layer_depth = 0;
    } else {
        pcs.layer_depth = pcs.temporal_layer_index + 1;
    }
}

// set_frame_update_type (pd_process.c:4612-:4631).
void setFrameUpdateType(TfPcsLike& pcs) {
    if (pcs.frame_type == kKeyFrame) {
        pcs.update_type = kKfUpdate;
    } else if (pcs.hierarchical_levels > 0) {
        if (pcs.temporal_layer_index == 0) {
            pcs.update_type = kArfUpdate;
        } else if (pcs.temporal_layer_index == pcs.hierarchical_levels) {
            pcs.update_type = kLfUpdate;
        } else {
            pcs.update_type = kIntnlArfUpdate;
        }
    } else if ((pcs.frame_offset % (4u > (1u << pcs.hierarchical_levels) ? 4u : (1u << pcs.hierarchical_levels))) ==
               0) {
        pcs.update_type = kGfUpdate;
    } else if (pcs.frame_offset & 0x1) {
        // frames with odd offset correspond to leaf layer pics in RA
        // structures
        pcs.update_type = kLfUpdate;
    } else {
        pcs.update_type = kIntnlArfUpdate;
    }
}

// set_gf_group_param (pd_process.c:4633-:4636).
void setGfGroupParam(TfPcsLike& pcs) {
    setFrameUpdateType(pcs);
    setLayerDepth(pcs);
}

// get_pic_idx_in_mg (pd_process.c:4893-:4913).
std::uint32_t getPicIdxInMg(TfPcsLike& pcs, const PdCtx& ctx, const GetPicIdxScs& scs, std::uint32_t pic_idx,
                            std::uint32_t mini_gop_index) {
    std::uint32_t pic_idx_in_mg = 0;
    if (scs.pred_structure == kPredRandomAccess) {
        pic_idx_in_mg = pic_idx - ctx.mini_gop_start_index[mini_gop_index];
    } else if (scs.pred_structure == kPredLowDelay) {
        const std::uint64_t mg_pos = scs.pred_struct_position;
        pic_idx_in_mg = (mg_pos == 0) ? 0 : static_cast<std::uint32_t>((mg_pos - 1) % scs.pred_struct_entry_count);
        const std::uint64_t distance_to_last_idr = pcs.picture_number - scs.last_idr_picture;
        // In S-Frame flexible insertion mode, hierarchical levels are
        // adjusted based on the S-Frame position. Picture indices in
        // the low-delay mini-GOP are calculated from the last saved
        // ARF.
        if (scs.sframe_mode == kSframeFlexibleBase || scs.sframe_mode == kSframeDecPosiBase) {
            pic_idx_in_mg = distance_to_last_idr > ctx.sframe_last_arf
                ? static_cast<std::uint32_t>(distance_to_last_idr - ctx.sframe_last_arf - 1)
                : 0;
        }
        pcs.frame_offset = static_cast<std::uint32_t>(distance_to_last_idr);
    }

    return pic_idx_in_mg;
}

// set_ref_frame_sign_bias (pd_process.c:4915-:4927).
void setRefFrameSignBias(SignBiasPcs& pcs) {
    for (int i = 0; i < kRefFrames; ++i) {
        pcs.ref_frame_sign_bias[i] = 0;
    }

    if (pcs.enable_order_hint) {
        for (std::int32_t ref_frame = kLastFrame; ref_frame <= kAltrefFrame; ++ref_frame) {
            OrderHintInfo oh{};
            oh.enable_order_hint = pcs.enable_order_hint;
            oh.order_hint_bits = pcs.order_hint_bits;
            pcs.ref_frame_sign_bias[ref_frame] =
                (getRelativeDist(&oh, static_cast<std::int32_t>(pcs.ref_order_hint[ref_frame - 1]),
                                 static_cast<std::int32_t>(pcs.cur_order_hint)) <= 0)
                ? 0
                : 1;
        }
    }
}

// update_sframe_ref_order_hint (pd_process.c:4542-:4561).
void updateSframeRefOrderHint(SignBiasPcs& pcs, PdCtx& ctx) {
    if (pcs.pred_structure == kPredLowDelay) {
        for (std::int32_t i = 0; i < kRefFrames; i++) {
            // dpd_order_hint should be updated with relative position
            // of key frame
            pcs.dpb_order_hint[i] = static_cast<std::uint32_t>(ctx.ref_order_hint[i] - ctx.key_poc);
        }
    } else {
        std::memcpy(pcs.dpb_order_hint, ctx.ref_order_hint, sizeof(pcs.dpb_order_hint));
    }
    if (pcs.refresh_mask != 0) {
        const std::uint32_t cur_order_hint = static_cast<std::uint32_t>(
            pcs.picture_number % ((std::uint64_t)1 << pcs.order_hint_bits));
        for (std::int32_t i = 0; i < kRefFrames; i++) {
            if ((pcs.refresh_mask >> i) & 1) {
                ctx.ref_order_hint[i] = cur_order_hint;
            }
        }
    }
}

// update_count_try (pd_process.c:4528-:4537).
void updateCountTry(TryPcs& pcs, const TryMrp& mrp) {
    // frame_is_boosted (enc_mode_config.h:108-:110).
    const bool intra_only = pcs.frame_type == kKeyFrame || pcs.frame_type == kIntraOnlyFrame;
    const bool boosted = intra_only || pcs.update_type == kArfUpdate || pcs.update_type == kGfUpdate;
    if (boosted) {
        pcs.ref_list0_count_try = pcs.ref_list0_count < mrp.base_ref_list0_count ? pcs.ref_list0_count
                                                                                 : mrp.base_ref_list0_count;
        pcs.ref_list1_count_try = pcs.ref_list1_count < mrp.base_ref_list1_count ? pcs.ref_list1_count
                                                                                 : mrp.base_ref_list1_count;
    } else {
        pcs.ref_list0_count_try = pcs.ref_list0_count < mrp.non_base_ref_list0_count ? pcs.ref_list0_count
                                                                                     : mrp.non_base_ref_list0_count;
        pcs.ref_list1_count_try = pcs.ref_list1_count < mrp.non_base_ref_list1_count ? pcs.ref_list1_count
                                                                                     : mrp.non_base_ref_list1_count;
    }
}

// get_similar_ref_brightness (pd_process.c:4272-:4287).
bool getSimilarRefBrightness(const TryPcs& pcs) {
    bool similar_brightness_refs = false;
    if (pcs.slice_type == kBSlice && pcs.hierarchical_levels > 0 && pcs.ref_list1_count_try > 0) {
        if (pcs.ref0_avg_luma != static_cast<std::uint64_t>(kInvalidLuma) &&
            pcs.ref1_avg_luma != static_cast<std::uint64_t>(kInvalidLuma)) {
            const std::int32_t luma_th = 5;
            const std::int64_t d0 = static_cast<std::int64_t>(pcs.ref0_avg_luma) -
                static_cast<std::int64_t>(pcs.avg_luma);
            const std::int64_t d1 = static_cast<std::int64_t>(pcs.ref1_avg_luma) -
                static_cast<std::int64_t>(pcs.avg_luma);
            const std::int32_t a0 = static_cast<std::int32_t>(d0 < 0 ? -d0 : d0);
            const std::int32_t a1 = static_cast<std::int32_t>(d1 < 0 ? -d1 : d1);
            if (a0 < luma_th && a1 < luma_th) {
                similar_brightness_refs = true;
            }
        }
    }

    return similar_brightness_refs;
}

// copy_histograms (pd_process.c:4724-:4738), over the flat columns.
void copyHistograms(const ScenePcs& pcs, PdCtx* ctx) {
    for (std::uint32_t region_in_picture_width_index = 0;
         region_in_picture_width_index < kMaxRegionsInWidth;
         region_in_picture_width_index++) {
        for (std::uint32_t region_in_picture_height_index = 0;
             region_in_picture_height_index < kMaxRegionsInHeight;
             region_in_picture_height_index++) {
            const std::uint32_t region_base =
                ((region_in_picture_width_index * kMaxRegionsInHeight) + region_in_picture_height_index) *
                kHistogramNumberOfBins;
            std::memcpy(&ctx->prev_picture_histogram_flat[region_base], &pcs.picture_histogram[region_base],
                        kHistogramNumberOfBins * sizeof(std::uint32_t));

            ctx->prev_average_intensity_per_region[region_in_picture_width_index]
                                                  [region_in_picture_height_index] =
                pcs.average_intensity_per_region[region_in_picture_width_index]
                                                [region_in_picture_height_index];
        }
    }
}

// perform_scene_change_detection (pd_process.c:4703-:4721).
void performSceneChangeDetection(TfPcsLike& pcs, PdCtx& ctx, const SceneScsLike& scs, const ScenePcs* pd_window) {
    SceneScs scene_scs{};
    scene_scs.regions_per_width = scs.regions_per_width;
    scene_scs.regions_per_height = scs.regions_per_height;
    if (scs.scene_change_detection) {
        pcs.scene_change_flag = sceneTransitionDetector(&ctx, scene_scs, pd_window[1], pd_window[2]) ? 1 : 0;

    } else {
        pcs.scene_change_flag = 0;

        if (scs.sharpness_scene_transition &&
            (ctx.transition_detected == -1 || ctx.transition_detected == 0)) {
            ctx.transition_detected =
                sceneTransitionDetector(&ctx, scene_scs, pd_window[1], pd_window[2]) ? 1 : 0;
        }
    }

    pcs.cra_flag = (pcs.scene_change_flag == 1) ? 1 : pcs.cra_flag;

    // Store scene change in context
    ctx.is_scene_change_detected = pcs.scene_change_flag != 0;
}

}  // namespace pd
}  // namespace pipeline
