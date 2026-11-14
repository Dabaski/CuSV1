// l18_picmgmt - the enc_dec_segments.c spans (A10Q).
#include "encdec.h"

#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace l18_picmgmt {

// SQR (utility.h:107): ((x) * (x)); get_sse_10bit's diff promotes to int64
// at the accumulator (the A6 picops shift-free int64 SQR convention).
inline std::int64_t SQR(std::int32_t x) {
    return static_cast<std::int64_t>(x) * static_cast<std::int64_t>(x);
}

// enc_dec_segments_dctor (enc_dec_segments.c:17-34). EB_FREE_ARRAY nulls the
// pointer after free (svt_malloc.h:205-:212), so the reference's duplicated
// EB_FREE_ARRAY lines (:27-:33 free x_start/y_start/valid_sb/dependency_map
// TWICE) are safe no-ops the second time; the port's freeAndNull reproduces
// exactly that.
namespace {
void freeAndNull(void** p) {
    std::free(*p);
    *p = nullptr;
}
} // namespace

void segmentsDctor(EncDecSegments* obj) {
    for (std::uint32_t row_index = 0; row_index < obj->segment_max_row_count; ++row_index) {
        destroyMutex(obj->row_array[row_index].assignment_mutex);
    }
    destroyMutex(obj->dep_map.update_mutex);
    freeAndNull(reinterpret_cast<void**>(&obj->x_start_array));
    freeAndNull(reinterpret_cast<void**>(&obj->y_start_array));
    freeAndNull(reinterpret_cast<void**>(&obj->valid_sb_count_array));
    freeAndNull(reinterpret_cast<void**>(&obj->dep_map.dependency_map));
    freeAndNull(reinterpret_cast<void**>(&obj->row_array));

    freeAndNull(reinterpret_cast<void**>(&obj->dep_map.dependency_map));
    freeAndNull(reinterpret_cast<void**>(&obj->valid_sb_count_array));
    freeAndNull(reinterpret_cast<void**>(&obj->y_start_array));
    freeAndNull(reinterpret_cast<void**>(&obj->x_start_array));
}

// svt_aom_enc_dec_segments_ctor (enc_dec_segments.c:36-69).
EbErrorType segmentsCtor(EncDecSegments* segments_ptr, std::uint32_t segment_col_count,
                         std::uint32_t segment_row_count) {
    segments_ptr->segment_max_row_count   = segment_row_count;
    segments_ptr->segment_max_band_count  = segment_row_count + segment_col_count;
    segments_ptr->segment_max_total_count = segments_ptr->segment_max_row_count * segments_ptr->segment_max_band_count;

    // Start Arrays
    segments_ptr->x_start_array = static_cast<std::uint16_t*>(
        std::malloc(sizeof(std::uint16_t) * segments_ptr->segment_max_total_count));

    segments_ptr->y_start_array = static_cast<std::uint16_t*>(
        std::malloc(sizeof(std::uint16_t) * segments_ptr->segment_max_total_count));

    segments_ptr->valid_sb_count_array = static_cast<std::uint16_t*>(
        std::malloc(sizeof(std::uint16_t) * segments_ptr->segment_max_total_count));

    // Dependency map
    segments_ptr->dep_map.dependency_map = static_cast<std::uint8_t*>(
        std::malloc(sizeof(std::uint8_t) * segments_ptr->segment_max_total_count));

    segments_ptr->dep_map.update_mutex = createMutex();

    // Segment rows
    segments_ptr->row_array = static_cast<EncDecSegSegmentRow*>(
        std::malloc(sizeof(EncDecSegSegmentRow) * segments_ptr->segment_max_row_count));
    for (std::uint32_t row_index = 0; row_index < segments_ptr->segment_max_row_count; ++row_index) {
        segments_ptr->row_array[row_index].assignment_mutex = nullptr;
    }

    for (std::uint32_t row_index = 0; row_index < segments_ptr->segment_max_row_count; ++row_index) {
        segments_ptr->row_array[row_index].assignment_mutex = createMutex();
    }

    return EB_ErrorNone;
}


// svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-148). The count
// derivation head first; the array walks land with their tests.
void segmentsInit(EncDecSegments* segments_ptr, std::uint32_t segColCount, std::uint32_t segRowCount,
                  std::uint32_t pic_width_sb, std::uint32_t pic_height_sb) {
    segColCount = (segColCount < pic_width_sb) ? segColCount : pic_width_sb;
    segRowCount = (segRowCount < pic_height_sb) ? segRowCount : pic_height_sb;
    segRowCount = (segRowCount < segments_ptr->segment_max_row_count) ? segRowCount
                                                                      : segments_ptr->segment_max_row_count;

    segments_ptr->sb_row_count       = pic_height_sb;
    segments_ptr->sb_band_count      = bandTotalCount(pic_height_sb, pic_width_sb);
    segments_ptr->segment_row_count  = segRowCount;
    segments_ptr->segment_band_count = bandTotalCount(segRowCount, segColCount);
    segments_ptr->segment_ttl_count  = segments_ptr->segment_row_count * segments_ptr->segment_band_count;

    //EB_MEMSET(segments_ptr->inputMap.inputDependencyMap, 0, sizeof(uint16_t) * segments_ptr->segment_ttl_count);
    std::memset(segments_ptr->valid_sb_count_array, 0, sizeof(std::uint16_t) * segments_ptr->segment_ttl_count);
    std::memset(segments_ptr->x_start_array, -1, sizeof(std::uint16_t) * segments_ptr->segment_ttl_count);
    std::memset(segments_ptr->y_start_array, -1, sizeof(std::uint16_t) * segments_ptr->segment_ttl_count);

    // Initialize the per-SB input availability map & Start Arrays
    for (unsigned y = 0; y < pic_height_sb; ++y) {
        for (unsigned x = 0; x < pic_width_sb; ++x) {
            unsigned band_index    = bandIndex(x, y, segments_ptr->segment_band_count, segments_ptr->sb_band_count);
            unsigned row_index     = rowIndex(y, segments_ptr->segment_row_count, segments_ptr->sb_row_count);
            unsigned segment_index = segmentIndex(row_index, band_index, segments_ptr->segment_band_count);

            //++segments_ptr->inputMap.inputDependencyMap[segment_index];
            ++segments_ptr->valid_sb_count_array[segment_index];
            segments_ptr->x_start_array[segment_index] = (segments_ptr->x_start_array[segment_index] == (std::uint16_t)-1)
                ? (std::uint16_t)x
                : segments_ptr->x_start_array[segment_index];
            segments_ptr->y_start_array[segment_index] = (segments_ptr->y_start_array[segment_index] == (std::uint16_t)-1)
                ? (std::uint16_t)y
                : segments_ptr->y_start_array[segment_index];
        }
    }

    // Initialize the row-based controls
    for (unsigned row_index = 0; row_index < segments_ptr->segment_row_count; ++row_index) {
        unsigned y = ((row_index * segments_ptr->sb_row_count) + (segments_ptr->segment_row_count - 1)) /
            segments_ptr->segment_row_count;
        unsigned y_last = ((((row_index + 1) * segments_ptr->sb_row_count) + (segments_ptr->segment_row_count - 1)) /
                           segments_ptr->segment_row_count) -
            1;
        unsigned band_index = bandIndex(0, y, segments_ptr->segment_band_count, segments_ptr->sb_band_count);

        segments_ptr->row_array[row_index].starting_seg_index = static_cast<std::uint16_t>(
            segmentIndex(row_index, band_index, segments_ptr->segment_band_count));
        band_index = bandIndex(pic_width_sb - 1, y_last, segments_ptr->segment_band_count, segments_ptr->sb_band_count);
        segments_ptr->row_array[row_index].ending_seg_index = static_cast<std::uint16_t>(
            segmentIndex(row_index, band_index, segments_ptr->segment_band_count));
        segments_ptr->row_array[row_index].current_seg_index =
            segments_ptr->row_array[row_index].starting_seg_index;
    }

    // Initialize the per-segment dependency map
    std::memset(segments_ptr->dep_map.dependency_map, 0, sizeof(std::uint8_t) * segments_ptr->segment_ttl_count);
    for (unsigned row_index = 0; row_index < segments_ptr->segment_row_count; ++row_index) {
        for (unsigned segment_index = segments_ptr->row_array[row_index].starting_seg_index;
             segment_index <= segments_ptr->row_array[row_index].ending_seg_index;
             ++segment_index) {
            // Check that segment is valid
            if (segments_ptr->valid_sb_count_array[segment_index]) {
                // Right Neighbor
                if (segment_index < segments_ptr->row_array[row_index].ending_seg_index) {
                    ++segments_ptr->dep_map.dependency_map[segment_index + 1];
                }
                // Bottom Neighbor
                if (row_index < segments_ptr->segment_row_count - 1 &&
                    segment_index + segments_ptr->segment_band_count >=
                        segments_ptr->row_array[row_index + 1].starting_seg_index) {
                    ++segments_ptr->dep_map.dependency_map[segment_index + segments_ptr->segment_band_count];
                }
            }
        }
    }
}

// assign_enc_dec_segments (enc_dec_process.c:248-346).
bool assignEncDecSegments(EncDecSegments* segmentPtr, std::uint16_t* segmentInOutIndex, EncDecTasks* taskPtr,
                          const EncDecFeedbackSink& srmFifo) {
    bool continue_processing_flag = false;
    uint32_t row_segment_index    = 0;
    uint32_t segment_index;
    uint32_t right_segment_index;
    uint32_t bottom_left_segment_index;

    int16_t feedback_row_index = -1;

    uint32_t self_assigned = false;

    switch (taskPtr->input_type) {
    case ENCDEC_TASKS_MDC_INPUT:

        // The entire picture is provided by the MDC process, so
        // no logic is necessary to clear input dependencies.
        // Reset enc_dec segments
        for (uint32_t row_index = 0; row_index < segmentPtr->segment_row_count; ++row_index) {
            segmentPtr->row_array[row_index].current_seg_index =
                segmentPtr->row_array[row_index].starting_seg_index;
        }

        // Start on Segment 0 immediately
        *segmentInOutIndex  = segmentPtr->row_array[0].current_seg_index;
        taskPtr->input_type = ENCDEC_TASKS_CONTINUE;
        ++segmentPtr->row_array[0].current_seg_index;
        continue_processing_flag = true;
        break;

    case ENCDEC_TASKS_ENCDEC_INPUT:
        // Start on the assigned row immediately
        *segmentInOutIndex  = segmentPtr->row_array[taskPtr->enc_dec_segment_row].current_seg_index;
        taskPtr->input_type = ENCDEC_TASKS_CONTINUE;
        ++segmentPtr->row_array[taskPtr->enc_dec_segment_row].current_seg_index;
        continue_processing_flag = true;
        break;

    case ENCDEC_TASKS_CONTINUE:
        // Update the Dependency List for Right and Bottom Neighbors
        segment_index     = *segmentInOutIndex;
        row_segment_index = segment_index / segmentPtr->segment_band_count;

        right_segment_index       = segment_index + 1;
        bottom_left_segment_index = segment_index + segmentPtr->segment_band_count;

        // Right Neighbor
        if (segment_index < segmentPtr->row_array[row_segment_index].ending_seg_index) {
            blockOnMutex(segmentPtr->row_array[row_segment_index].assignment_mutex);

            --segmentPtr->dep_map.dependency_map[right_segment_index];

            if (segmentPtr->dep_map.dependency_map[right_segment_index] == 0) {
                *segmentInOutIndex = segmentPtr->row_array[row_segment_index].current_seg_index;
                ++segmentPtr->row_array[row_segment_index].current_seg_index;
                self_assigned            = true;
                continue_processing_flag = true;
            }

            releaseMutex(segmentPtr->row_array[row_segment_index].assignment_mutex);
        }

        // Bottom-left Neighbor
        if (row_segment_index < segmentPtr->segment_row_count - 1 &&
            bottom_left_segment_index >= segmentPtr->row_array[row_segment_index + 1].starting_seg_index) {
            blockOnMutex(segmentPtr->row_array[row_segment_index + 1].assignment_mutex);

            --segmentPtr->dep_map.dependency_map[bottom_left_segment_index];

            if (segmentPtr->dep_map.dependency_map[bottom_left_segment_index] == 0) {
                if (self_assigned) { // reference: `self_assigned == true`
                    feedback_row_index = (int16_t)row_segment_index + 1;
                } else {
                    *segmentInOutIndex = segmentPtr->row_array[row_segment_index + 1].current_seg_index;
                    ++segmentPtr->row_array[row_segment_index + 1].current_seg_index;
                    continue_processing_flag = true;
                }
            }
            releaseMutex(segmentPtr->row_array[row_segment_index + 1].assignment_mutex);
        }

        if (feedback_row_index > 0) {
            EncDecTasks feedback_task;
            feedback_task.input_type          = ENCDEC_TASKS_ENCDEC_INPUT;
            feedback_task.enc_dec_segment_row = feedback_row_index;
            feedback_task.pcs_wrapper         = taskPtr->pcs_wrapper;
            feedback_task.tile_group_index    = taskPtr->tile_group_index;
            srmFifo.post(srmFifo.userData, feedback_task);
        }

        break;

    default:
        break;
    }

    return continue_processing_flag;
}

// The kernel_iter segment-walk head (enc_dec_process.c:2812-:2821).
void segmentWalkRange(const EncDecSegments* segments_ptr, std::uint32_t segment_index,
                      std::uint32_t tile_group_width_in_sb, SegWalkRange* out) {
    const std::uint32_t x_sb_start_index = segments_ptr->x_start_array[segment_index];
    const std::uint32_t y_sb_start_index = segments_ptr->y_start_array[segment_index];
    const std::uint32_t sb_start_index   = y_sb_start_index * tile_group_width_in_sb + x_sb_start_index;
    const std::uint32_t sb_segment_count = segments_ptr->valid_sb_count_array[segment_index];

    const std::uint32_t segment_row_index  = segment_index / segments_ptr->segment_band_count;
    const std::uint32_t segment_band_index = segment_index - segment_row_index * segments_ptr->segment_band_count;
    const std::uint32_t segment_band_size  = (segments_ptr->sb_band_count * (segment_band_index + 1) +
                                           segments_ptr->segment_band_count - 1) /
        segments_ptr->segment_band_count;

    out->xSbStart = x_sb_start_index;
    out->ySbStart = y_sb_start_index;
    out->sbStartIndex = sb_start_index;
    out->sbSegmentCount = sb_segment_count;
    out->segmentBandSize = segment_band_size;
}

// copy_mv_rate (enc_dec_process.c:36-56).
void copyMvRate(const MdRateEstCtxCarrier* src, const FhdrCarrier* frm_hdr, MdRateEstCtxCarrier* dst) {
    std::memcpy(dst->nmv_vec_cost, src->nmv_vec_cost, MV_JOINTS * sizeof(std::int32_t));

    if (frm_hdr->allow_high_precision_mv) {
        std::memcpy(dst->nmv_costs_hp, src->nmv_costs_hp, 2 * MV_VALS * sizeof(std::int32_t));
    } else {
        std::memcpy(dst->nmv_costs, src->nmv_costs, 2 * MV_VALS * sizeof(std::int32_t));
    }

    dst->nmvcoststack[0] = frm_hdr->allow_high_precision_mv ? &dst->nmv_costs_hp[0][MV_MAX]
                                                            : &dst->nmv_costs[0][MV_MAX];
    dst->nmvcoststack[1] = frm_hdr->allow_high_precision_mv ? &dst->nmv_costs_hp[1][MV_MAX]
                                                            : &dst->nmv_costs[1][MV_MAX];

    if (frm_hdr->allow_intrabc) {
        std::memcpy(dst->dv_cost, src->dv_cost, 2 * MV_VALS * sizeof(std::int32_t));
        std::memcpy(dst->dv_joint_cost, src->dv_joint_cost, MV_JOINTS * sizeof(std::int32_t));
    }
}

// reset_segmentation_map (enc_dec_process.c:132-136).
void resetSegmentationMap(SegmentationNeighborMap* segmentation_map) {
    if (segmentation_map->data != nullptr) {
        std::memset(segmentation_map->data, ~0, segmentation_map->mapSize);
    }
}

// svt_aom_neighbor_array_unit_reset (neighbor_arrays.c:54-68). The
// NEIGHBOR_ARRAY_INVALID constant is ~0 (neighbor_arrays.h:30).
void neighborArrayUnitReset(NeighborArrayUnit* na_unit_ptr) {
    if (na_unit_ptr->left_array) {
        std::memset(na_unit_ptr->left_array, NEIGHBOR_ARRAY_INVALID,
                    na_unit_ptr->unit_size * na_unit_ptr->left_array_size);
    }
    if (na_unit_ptr->top_array) {
        std::memset(na_unit_ptr->top_array, NEIGHBOR_ARRAY_INVALID,
                    na_unit_ptr->unit_size * na_unit_ptr->top_array_size);
    }
    if (na_unit_ptr->top_left_array) {
        std::memset(na_unit_ptr->top_left_array, NEIGHBOR_ARRAY_INVALID,
                    na_unit_ptr->unit_size * na_unit_ptr->top_left_array_size);
    }
}

// reset_encode_pass_neighbor_arrays (enc_dec_process.c:141-166).
void resetEncodePassNeighborArrays(const EpNaCarrier& pcs, std::uint16_t tile_idx) {
    if (!pcs.pic_bypass_encdec) {
        // 8-bit recon + 8-bit DC-sign coeff NAs are only consumed by
        // perform_intra/inter_coding_loop, which is skipped when
        // bypass_encdec=1 (early-return in encode_b). Skip the dead reset.
        neighborArrayUnitReset(pcs.ep_luma_recon_na[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cb_recon_na[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cr_recon_na[tile_idx]);
        neighborArrayUnitReset(pcs.ep_luma_dc_sign_level_coeff_na[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cb_dc_sign_level_coeff_na[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cr_dc_sign_level_coeff_na[tile_idx]);
    }
    // _update / partition / txfm NAs are consumed under cdf_ctrl
    // .update_coef/update_se independent of bypass_encdec; keep these resets
    // unconditional.
    neighborArrayUnitReset(pcs.ep_luma_dc_sign_level_coeff_na_update[tile_idx]);
    neighborArrayUnitReset(pcs.ep_cb_dc_sign_level_coeff_na_update[tile_idx]);
    neighborArrayUnitReset(pcs.ep_cr_dc_sign_level_coeff_na_update[tile_idx]);
    neighborArrayUnitReset(pcs.ep_partition_context_na[tile_idx]);
    neighborArrayUnitReset(pcs.ep_txfm_context_na[tile_idx]);
    // TODO(Joel): 8-bit ep_luma_recon_na (Cb,Cr) when is_16bit==0?
    if (pcs.is16bitPipeline && !pcs.pic_bypass_encdec) {
        neighborArrayUnitReset(pcs.ep_luma_recon_na_16bit[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cb_recon_na_16bit[tile_idx]);
        neighborArrayUnitReset(pcs.ep_cr_recon_na_16bit[tile_idx]);
    }
}

// reset_enc_dec (enc_dec_process.c:171-207). The lambda call sites are
// EB_8_BIT_MD (definitions.h:1857, = 0) with EB_EIGHT_BIT and
// EB_10_BIT_MD (= 1) with EB_TEN_BIT - the array index is the MD enum, the
// bit-depth argument is the EbBitDepth.
void resetEncDec(ResetEncDecCarrier* c, std::uint32_t segment_index) {
    *c->ed_is16bit  = c->scs_is16bitPipeline;
    *c->ed_bit_depth = c->scs_encoder_bit_depth;
    const std::uint16_t tile_group_idx = c->ed_tile_group_index;
    c->lambda.assign(c->lambda.userData, &c->ed_pic_fast_lambda[0], &c->ed_pic_full_lambda[0], 8, c->base_q_idx);

    c->lambda.assign(c->lambda.userData, &c->ed_pic_fast_lambda[1], &c->ed_pic_full_lambda[1], 10, c->base_q_idx);
    if (segment_index == 0) {
        if (c->ed_tile_group_index == 0) {
            resetSegmentationMap(c->segmentation_neighbor_map);
        }

        for (std::uint16_t r = c->tile_group_info[tile_group_idx].tile_group_tile_start_y;
             r < c->tile_group_info[tile_group_idx].tile_group_tile_end_y;
             r++) {
            for (std::uint16_t cx = c->tile_group_info[tile_group_idx].tile_group_tile_start_x;
                 cx < c->tile_group_info[tile_group_idx].tile_group_tile_end_x;
                 cx++) {
                std::uint16_t tile_idx = static_cast<std::uint16_t>(cx + r * c->tile_cols);
                resetEncodePassNeighborArrays(*c->ep_na, tile_idx);
            }
        }
    }
}

// svt_aom_ssim_parms_8x8_c (enc_dec_process.c:607-619).
void ssimParms8x8(const std::uint8_t* s, int sp, const std::uint8_t* r, int rp, std::uint32_t* sum_s,
                  std::uint32_t* sum_r, std::uint32_t* sum_sq_s, std::uint32_t* sum_sq_r,
                  std::uint32_t* sum_sxr) {
    int i, j;
    for (i = 0; i < 8; i++, s += sp, r += rp) {
        for (j = 0; j < 8; j++) {
            *sum_s += s[j];
            *sum_r += r[j];
            *sum_sq_s += s[j] * s[j];
            *sum_sq_r += r[j] * r[j];
            *sum_sxr += s[j] * r[j];
        }
    }
}

// svt_aom_highbd_ssim_parms_8x8_c (enc_dec_process.c:621-:636).
void ssimParms8x8Highbd(const std::uint8_t* s, int sp, const std::uint8_t* sinc, int spinc, const std::uint16_t* r,
                        int rp, std::uint32_t* sum_s, std::uint32_t* sum_r, std::uint32_t* sum_sq_s,
                        std::uint32_t* sum_sq_r, std::uint32_t* sum_sxr) {
    int i, j;
    uint32_t ss;
    for (i = 0; i < 8; i++, s += sp, sinc += spinc, r += rp) {
        for (j = 0; j < 8; j++) {
            ss = (int64_t)(s[j] << 2) + ((sinc[j] >> 6) & 0x3);
            *sum_s += ss;
            *sum_r += r[j];
            *sum_sq_s += ss * ss;
            *sum_sq_r += r[j] * r[j];
            *sum_sxr += ss * r[j];
        }
    }
}

// svt_aom_similarity (enc_dec_process.c:638-:671), the cc ladder verbatim.
double similarity(std::uint32_t sum_s, std::uint32_t sum_r, std::uint32_t sum_sq_s, std::uint32_t sum_sq_r,
                  std::uint32_t sum_sxr, int count, std::uint32_t bd) {
    double  ssim_n, ssim_d;
    int64_t c1, c2;

    if (bd == 8) {
        // scale the constants by number of pixels
        c1 = (26634LL * count * count) >> 12;
        c2 = (239708LL * count * count) >> 12;
    } else if (bd == 10) {
        c1 = (428658LL * count * count) >> 12;
        c2 = (3857925LL * count * count) >> 12;
    } else if (bd == 12) {
        c1 = (6868593LL * count * count) >> 12;
        c2 = (61817334LL * count * count) >> 12;
    } else {
        c1 = c2 = 0;
        assert(0);
    }

    ssim_n = (2.0 * sum_s * sum_r + c1) * (2.0 * count * sum_sxr - 2.0 * sum_s * sum_r + c2);

    ssim_d = ((double)sum_s * sum_s + (double)sum_r * sum_r + c1) *
        ((double)count * sum_sq_s - (double)sum_s * sum_s + (double)count * sum_sq_r - (double)sum_r * sum_r + c2);

    return ssim_n / ssim_d;
}

// ssim_8x8 (enc_dec_process.c:673-:677).
double ssim8x8(const std::uint8_t* s, int sp, const std::uint8_t* r, int rp) {
    uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
    ssimParms8x8(s, sp, r, rp, &sum_s, &sum_r, &sum_sq_s, &sum_sq_r, &sum_sxr);
    return similarity(sum_s, sum_r, sum_sq_s, sum_sq_r, sum_sxr, 64, 8);
}

// highbd_ssim_8x8 (enc_dec_process.c:679-:690).
double highbdSsim8x8(const std::uint8_t* s, int sp, const std::uint8_t* sinc, int spinc, const std::uint16_t* r,
                     int rp, uint32_t bd, uint32_t shift) {
    uint32_t sum_s = 0, sum_r = 0, sum_sq_s = 0, sum_sq_r = 0, sum_sxr = 0;
    ssimParms8x8Highbd(s, sp, sinc, spinc, r, rp, &sum_s, &sum_r, &sum_sq_s, &sum_sq_r, &sum_sxr);
    return similarity(sum_s >> shift,
                      sum_r >> shift,
                      sum_sq_s >> (2 * shift),
                      sum_sq_r >> (2 * shift),
                      sum_sxr >> (2 * shift),
                      64,
                      bd);
}

// aom_ssim2 (enc_dec_process.c:692-:717): the 8x8 moving window with starting
// locations on the 4x4 pixel grid.
double aomSsim2(const std::uint8_t* img1, int stride_img1, const std::uint8_t* img2, int stride_img2, int width,
                int height) {
    int    i, j;
    int    samples    = 0;
    double ssim_total = 0;

    // region too small to compute meaningful SSIM score
    if (width <= 8 || height <= 8) {
        return NAN;
    }

    // sample point start with each 4x4 location
    for (i = 0; i <= height - 8; i += 4, img1 += stride_img1 * 4, img2 += stride_img2 * 4) {
        for (j = 0; j <= width - 8; j += 4) {
            double v = ssim8x8(img1 + j, stride_img1, img2 + j, stride_img2);
            ssim_total += v;
            samples++;
        }
    }
    assert(samples > 0);
    ssim_total /= samples;
    return ssim_total;
}

// aom_highbd_ssim2 (enc_dec_process.c:719-:744).
double aomHighbdSsim2(const std::uint8_t* img1, int stride_img1, const std::uint8_t* img1inc, int stride_img1inc,
                      const std::uint16_t* img2, int stride_img2, int width, int height, uint32_t bd,
                      uint32_t shift) {
    int    i, j;
    int    samples    = 0;
    double ssim_total = 0;

    // region too small to compute meaningful SSIM score
    if (width <= 8 || height <= 8) {
        return NAN;
    }

    // sample point start with each 4x4 location
    for (i = 0; i <= height - 8;
         i += 4, img1 += stride_img1 * 4, img1inc += stride_img1inc * 4, img2 += stride_img2 * 4) {
        for (j = 0; j <= width - 8; j += 4) {
            double v = highbdSsim8x8(
                (img1 + j), stride_img1, (img1inc + j), stride_img1inc, (img2 + j), stride_img2, bd, shift);
            ssim_total += v;
            samples++;
        }
    }
    assert(samples > 0);
    ssim_total /= samples;
    return ssim_total;
}

// get_sse_10bit (enc_dec_process.c:909-:924).
std::int64_t getSse10bit(const std::uint8_t* a_hi, std::int32_t a_hi_stride, const std::uint8_t* a_lo,
                         std::int32_t a_lo_stride, const std::uint16_t* b, std::int32_t b_stride, std::int32_t width,
                         std::int32_t height) {
    int64_t sse = 0;

    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            sse += SQR(((a_hi[i] << 2) | (a_lo[i] >> 6)) - b[i]);
        }

        a_hi += a_hi_stride;
        a_lo += a_lo_stride;
        b += b_stride;
    }

    return sse;
}

// block_size_wide / mi_size_wide (common_utils.c:286/:292, verbatim rows).
const std::uint8_t block_size_wide[BLOCK_SIZES_ALL] = {4,  4,  8,  8,   8,   16, 16, 16, 32, 32, 32,
                                                       64, 64, 64, 128, 128, 4,  16, 8,  32, 16, 64};
const std::uint8_t mi_size_wide[BLOCK_SIZES_ALL] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
// block_size_high (common_utils.c:289-:290, verbatim row).
const std::uint8_t block_size_high[BLOCK_SIZES_ALL] = {4,  8,  4,   8,  16,  8,  16, 32, 16, 32, 64,
                                                       32, 64, 128, 64, 128, 16, 4,  32, 8,  64, 16};


// set_blocks_to_test (enc_dec_process.c:1394-:1438). The shapes/tot_shapes
// outputs land in the caller's arrays (the reference writes mds->shapes via
// the mds carrier; the port threads them as parameters, the A10P carrier
// pattern).
void setBlocksToTest(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, const MdScanCarrier* mds, int mi_row,
                     int mi_col, Part shapes[9], std::uint8_t* tot_shapes) {
    const int sq_size  = block_size_wide[mds->bsize];
    const int hbs      = mi_size_wide[mds->bsize] >> 1;
    const int has_rows = mi_row + hbs < pcs->mi_rows;
    const int has_cols = mi_col + hbs < pcs->mi_cols;
    const std::uint32_t min_nsq = (ctx->pd_pass == PD_PASS_1 && ctx->pd1_level != REGULAR_PD1) ? 8 : 4;

    // If block has no valid partitions (i.e. must be SPLIT) exit immediately.
    // For an incomplete block if SQ shape is not allowed, H or V may still be
    // allowed, but only if the NSQ geom allows for it.
    if ((!has_cols && !has_rows) ||
        ((!has_cols || !has_rows) &&
         (!ctx->nsq_geom_ctrls.enabled ||
          sq_size <= (int)((min_nsq > ctx->nsq_geom_ctrls.min_nsq_block_size) ? min_nsq
                                                                            : ctx->nsq_geom_ctrls.min_nsq_block_size)))) {
        *tot_shapes = 0;
        return;
    }

    const bool inj_hv_incomp = (!has_cols || !has_rows);
    uint8_t    shapes_idx    = 0;
    const Part max_part      = (!ctx->nsq_geom_ctrls.enabled || (sq_size <= (int)ctx->nsq_geom_ctrls.min_nsq_block_size) ||
                            sq_size == 4 || (ctx->md_disallow_nsq_search && !inj_hv_incomp))
             ? PART_N
             : (sq_size == 8 || inj_hv_incomp) ? PART_V
                                               : (Part)(PART_S - 1);
    for (Part part = PART_N; part <= max_part; part = (Part)(part + 1)) {
        if (inj_hv_incomp) {
            if ((has_cols && part != PART_H) || (has_rows && part != PART_V)) {
                continue;
            }
        }
        if ((part == PART_H4 || part == PART_V4) && sq_size == 128) {
            continue;
        }
        if (!ctx->nsq_geom_ctrls.allow_HVA_HVB &&
            (part == PART_HA || part == PART_HB || part == PART_VA || part == PART_VB)) {
            continue;
        }
        if (!ctx->nsq_geom_ctrls.allow_HV4 && (part == PART_H4 || part == PART_V4)) {
            continue;
        }
        shapes[shapes_idx++] = part;
    }
    *tot_shapes = shapes_idx;
}

// init_md_scan (enc_dec_process.c:1441-:1480). The reference writes
// mds->shapes / mds->tot_shapes through set_blocks_to_test's out-params; the
// port passes the carrier's own arrays.
void initMdScan(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, MdScanCarrier* mds, int mi_row, int mi_col,
                int min_sq_size, int max_sq_size, bool use_predetermined_depths) {
    const int sq_size = block_size_wide[mds->bsize];
    if (mi_col >= pcs->mi_cols || mi_row >= pcs->mi_rows) {
        mds->split_flag = false;
        mds->tot_shapes = 0;
        return;
    }

    // SQ/NSQ block(s) filter based on the SQ size
    const bool test_depth = (sq_size < min_sq_size) || (sq_size > max_sq_size) ? 0
        : use_predetermined_depths                                             ? mds->tot_shapes
                                                                               : 1;

    if (!use_predetermined_depths) {
        mds->split_flag = (sq_size > min_sq_size);
    }
    if (test_depth) {
        setBlocksToTest(pcs, ctx, mds, mi_row, mi_col, mds->shapes, &mds->tot_shapes);
    } else {
        mds->tot_shapes = 0;
    }

    if (mds->split_flag) {
        const int mi_step = mi_size_wide[mds->bsize] / 2;
        for (int i = 0; i < SUB_PARTITIONS_SPLIT; ++i) {
            const int x_idx = (i & 1) * mi_step;
            const int y_idx = (i >> 1) * mi_step;
            initMdScan(pcs,
                       ctx,
                       mds->split[i],
                       mi_row + y_idx,
                       mi_col + x_idx,
                       min_sq_size,
                       max_sq_size,
                       use_predetermined_depths);
        }
    }
}

// set_blocks_to_be_tested (enc_dec_process.c:1482-:1511).
void setBlocksToBeTested(const void* scs, const MdScanPcsCarrier* pcs, MdScanCtxCarrier* ctx, MdScanCarrier* mds,
                         bool use_predetermined_depths) {
    (void)scs; // the max_tx_size is threaded on the ctx carrier
    std::memset(ctx->testedBlk, false, sizeof(*(ctx->testedBlk)) * ctx->blocks_to_alloc);
    int min_sq_size = (ctx->depth_removal_ctrls.enabled && ctx->depth_removal_ctrls.disallow_below_64x64) ? 64
        : (ctx->depth_removal_ctrls.enabled && ctx->depth_removal_ctrls.disallow_below_32x32)             ? 32
        : (ctx->disallow_8x8 || (ctx->depth_removal_ctrls.enabled && ctx->depth_removal_ctrls.disallow_below_16x16))
        ? 16
        : ctx->disallow_4x4 ? 8
                            : 4;
    int max_sq_size = (int)ctx->max_block_size;
    if (pcs->mimic_only_tx_4x4) {
        max_sq_size = (max_sq_size < 8) ? max_sq_size : 8;
    } else if (ctx->max_tx_size == 32) {
        max_sq_size = (max_sq_size < 32) ? max_sq_size : 32;
    } else if (pcs->slice_type == I_SLICE) {
        max_sq_size = (max_sq_size < 64) ? max_sq_size : 64;
    }
    // Safety check: Restrict min sq size so mode decision can always find at
    // least one valid partition scheme
    min_sq_size = (min_sq_size < (int)ctx->max_tx_size) ? min_sq_size : (int)ctx->max_tx_size;
    assert(min_sq_size <= max_sq_size);

    initMdScan(pcs,
               ctx,
               mds,
               (int)(ctx->sb_origin_y >> 2),
               (int)(ctx->sb_origin_x >> 2),
               min_sq_size,
               max_sq_size,
               use_predetermined_depths);
}

// set_child_to_be_tested (enc_dec_process.c:1513-:1534).
void setChildToBeTested(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, MdScanCarrier* mds, int e_depth,
                        const int mi_row, const int mi_col) {
    const int sq_size = block_size_wide[mds->bsize];
    if (sq_size <= 4 || // 4x4 blocks have no children
        (sq_size == 8 && ctx->disallow_4x4) || (sq_size == 16 && ctx->disallow_8x8)) {
        return;
    }
    mds->split_flag   = true;
    const int mi_step = mi_size_wide[mds->bsize] / 2;
    for (int i = 0; i < SUB_PARTITIONS_SPLIT; ++i) {
        const int x_idx           = (i & 1) * mi_step;
        const int y_idx           = (i >> 1) * mi_step;
        mds->split[i]->is_child   = true;
        mds->split[i]->split_flag = false;
        // Set tot_shapes to 1 because the actual number of shapes must be set
        // later in set_blocks_to_be_tested once the proper NSQ settings are
        // applied.
        mds->split[i]->tot_shapes = 1;
        if (e_depth > 1) {
            setChildToBeTested(pcs, ctx, mds->split[i], e_depth - 1, mi_row + y_idx, mi_col + x_idx);
        }
    }
}

// mi_size_wide_log2 (common_utils.c:211, verbatim row).
const std::uint8_t mi_size_wide_log2[BLOCK_SIZES_ALL] = {0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 0, 2, 1, 3, 2, 4};

// svt_aom_partition_rate_cost (rd_cost.c:1822-:1866).
std::int64_t partitionRateCost(const PartRateEstCtx* md_rate_est_ctx, BlockSize bsize, int mi_row, int mi_col,
                               int mi_rows, int mi_cols, PartitionType p, std::int8_t left_ctx,
                               std::int8_t above_ctx) {
    if (bsize < BLOCK_8X8) {
        return 0;
    }

    const int hbs      = mi_size_wide[bsize] >> 1;
    const int has_rows = (mi_row + hbs) < mi_rows;
    const int has_cols = (mi_col + hbs) < mi_cols;
    // Don't consider invalid partitions or blocks outside the picture
    if (!has_rows && !has_cols) {
        return 0;
    }

    const int bsl = mi_size_wide_log2[bsize] - mi_size_wide_log2[BLOCK_8X8];

    const int      above = (above_ctx >> bsl) & 1, left = (left_ctx >> bsl) & 1;
    const std::uint32_t context_index = (std::uint32_t)((left * 2 + above) + bsl * PARTITION_PLOFFSET);

    std::uint64_t split_rate = 0;

    if (has_rows && has_cols) {
        split_rate = (std::uint64_t)md_rate_est_ctx->partition_fac_bits[context_index][p];
    } else if (!has_rows && has_cols) {
        split_rate = bsize == BLOCK_128X128
            ? (std::uint64_t)md_rate_est_ctx->partition_vert_alike_128x128_fac_bits[context_index][p == PARTITION_SPLIT]
            : (std::uint64_t)md_rate_est_ctx->partition_vert_alike_fac_bits[context_index][p == PARTITION_SPLIT];
    } else {
        split_rate = bsize == BLOCK_128X128
            ? (std::uint64_t)md_rate_est_ctx->partition_horz_alike_128x128_fac_bits[context_index][p == PARTITION_SPLIT]
            : (std::uint64_t)md_rate_est_ctx->partition_horz_alike_fac_bits[context_index][p == PARTITION_SPLIT];
    }

    return (std::int64_t)split_rate;
}

// svt_aom_get_qp_based_th_scaling_factors (enc_mode_config.c:26-:54).
void qpBasedThScalingFactors(bool enable_qp_based_th_scaling, std::uint32_t* ret_q_weight,
                             std::uint32_t* ret_q_weight_denom, std::uint32_t qp) {
    if (enable_qp_based_th_scaling) {
        // limit scaling for low QPs to 10/63 to avoid extreme actions. 10
        // chosen arbitrarily.
        std::uint32_t q_weight       = (10 > (int)qp) ? 10 : qp;
        std::uint32_t q_weight_denom = MAX_QP_VALUE;
        // The QP boundary where we change from exponential to linear scaling
        // was chosen so that the scaling will be more aggressive for lower QP
        // and so there would not be a large jump between the two methods.
        if (qp >= 46) {
            // The reference casts qp to double before the MAX and the /10
            // (enc_mode_config.c:39): the division is real, not integer.
            double ex           = -((40 > (double)qp ? 40 : (double)qp) - 35) / 10;
            double q_weight_int = std::exp(ex);
            q_weight_int        = 1.05 - q_weight_int;
            q_weight_int *= 10000;

            q_weight       = (std::uint32_t)q_weight_int;
            q_weight_denom = 10000;
        }
        *ret_q_weight       = q_weight;
        *ret_q_weight_denom = q_weight_denom;
    } else {
        *ret_q_weight       = 1;
        *ret_q_weight_denom = 1;
        return;
    }
}

// svt_aom_is_ref_same_size (enc_mode_config.c:2925-:2941).
bool isRefSameSize(const RefSameSizePcs& pcs, std::uint8_t list_idx, std::uint8_t ref_idx) {
    if (!pcs.isBSlice) {
        return false;
    }
    const std::uint8_t ref_count = (list_idx == 0) ? pcs.refListCountTry[0] : pcs.refListCountTry[1];
    if (ref_count == 0 || !pcs.refPresent[list_idx][ref_idx]) {
        return false;
    }

    return pcs.refPicWidth[list_idx][ref_idx] == pcs.frameWidth &&
        pcs.refPicHeight[list_idx][ref_idx] == pcs.frameHeight;
}

// MAX_SIGNED_VALUE (utility.h:165) lives in the header
// (MAX_SIGNED_VALUE_CONST); MIN_SIGNED_VALUE is the header's
// (utility.h:164, INT32_MIN).

// DIVIDE_AND_ROUND (utility.h:96): ((x) + ((y) >> 1)) / (y).
inline std::int64_t divideAndRound(std::int64_t x, std::int64_t y) {
    return (x + (y >> 1)) / y;
}
// MAX/MIN on int64/uint64 scalars (the macro's arithmetic form).
inline std::int64_t maxi64(std::int64_t a, std::int64_t b) { return a > b ? a : b; }
inline std::int64_t mini64(std::int64_t a, std::int64_t b) { return a < b ? a : b; }
inline std::uint64_t maxu64(std::uint64_t a, std::uint64_t b) { return a > b ? a : b; }
inline std::uint64_t minu64(std::uint64_t a, std::uint64_t b) { return a < b ? a : b; }
inline int maxi32(int a, int b) { return a > b ? a : b; }
inline int mini32(int a, int b) { return a < b ? a : b; }


// update_pred_th_offset (enc_dec_process.c:1536-:1633).
void updatePredThOffset(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, int* s_depth,
                        int* e_depth, std::int64_t* s_th_offset, std::int64_t* e_th_offset) {
    const int bwidth  = block_size_wide[pc_tree->bsize];
    const int bheight = block_size_high[pc_tree->bsize];
    const int sq_size = bwidth;

    if (ctx->depth_refinement_ctrls.cost_band_based_modulation) {
        std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];

        // cost-band-based modulation
        std::uint64_t max_cost = (std::uint64_t)RDCOST(full_lambda, 16,
                                                       (std::int64_t)ctx->depth_refinement_ctrls.max_cost_multiplier *
                                                           bwidth * bheight);

        // For incomplete blocks, H/V partitions may be allowed, while square
        // is not. In those cases, the selected depth may not have a valid SQ
        // cost, so we need to check that the SQ block is available before
        // using the cost
        if (pc_tree->tested_blk[PART_N][0] && pc_tree->block_data[PART_N][0]->cost <= max_cost) {
            std::uint64_t band_size = max_cost / ctx->depth_refinement_ctrls.max_band_cnt;
            std::uint64_t band_idx  = pc_tree->block_data[PART_N][0]->cost / band_size;
            if (ctx->depth_refinement_ctrls.decrement_per_band[band_idx] == MAX_SIGNED_VALUE_CONST) {
                *s_depth = 0;
                *e_depth = 0;
            } else {
                *s_th_offset = -ctx->depth_refinement_ctrls.decrement_per_band[band_idx];
                *e_th_offset = -ctx->depth_refinement_ctrls.decrement_per_band[band_idx];
            }
        }
    }

    if (*s_depth) {
        const std::uint32_t lower_depth_split_cost_th = ctx->depth_refinement_ctrls.lower_depth_split_cost_th;
        // Skip testing NSQ shapes at parent depth if the rate cost of
        // splitting is very low
        if (lower_depth_split_cost_th && pc_tree->parent->tested_blk[PART_N][0]) {
            const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_sb_lambda_md[1] : ctx->full_sb_lambda_md[0];
            const std::uint64_t split_rate  = (std::uint64_t)partitionRateCost(ctx->md_rate_est_ctx,
                                                                              pc_tree->parent->bsize,
                                                                              pc_tree->parent->mi_row,
                                                                              pc_tree->parent->mi_col,
                                                                              pcs->mi_rows,
                                                                              pcs->mi_cols,
                                                                              PARTITION_SPLIT,
                                                                              0,
                                                                              0);
            const std::uint64_t split_cost  = (std::uint64_t)RDCOST(full_lambda, (std::int64_t)split_rate, 0);
            if (split_cost * 10000 < pc_tree->parent->block_data[PART_N][0]->cost * lower_depth_split_cost_th) {
                *s_depth = 0;
            }
        }
    }

    std::uint32_t split_cost_th = ctx->depth_refinement_ctrls.split_rate_th;
    // Skip testing child depth if the rate cost of splitting is high
    if (split_cost_th && pc_tree->tested_blk[PART_N][0]) {
        split_cost_th += 20;
        const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_sb_lambda_md[1] : ctx->full_sb_lambda_md[0];
        const std::uint64_t split_rate  = (std::uint64_t)partitionRateCost(ctx->md_rate_est_ctx,
                                                                          pc_tree->bsize,
                                                                          pc_tree->mi_row,
                                                                          pc_tree->mi_col,
                                                                          pcs->mi_rows,
                                                                          pcs->mi_cols,
                                                                          PARTITION_SPLIT,
                                                                          0, // partition ctxs not updated in PD0
                                                                          0);
        const std::uint64_t split_cost  = (std::uint64_t)RDCOST(full_lambda, (std::int64_t)split_rate, 0);

        if (split_cost * 1000 > pc_tree->block_data[PART_N][0]->cost * split_cost_th) {
            *e_depth = 0;
        }
    }

    // Use info from ref. frames (if available)
    if (ctx->depth_refinement_ctrls.use_ref_info) {
        const bool is_ref_l0_avail = isRefSameSize(pcs->ref_same_size, 0 /* REF_LIST_0 */, 0);
        const bool is_ref_l1_avail = isRefSameSize(pcs->ref_same_size, 1 /* REF_LIST_1 */, 0);

        if (pcs->slice_type != I_SLICE && is_ref_l0_avail) {
            std::uint8_t sb_min_sq_size = pcs->ref_obj_l0->sb_min_sq_size[ctx->sb_index];
            std::uint8_t sb_max_sq_size = pcs->ref_obj_l0->sb_max_sq_size[ctx->sb_index];

            if (pcs->slice_type == B_SLICE && is_ref_l1_avail && pcs->ref_list1_count_try) {
                sb_min_sq_size = (sb_min_sq_size < pcs->ref_obj_l1->sb_min_sq_size[ctx->sb_index])
                    ? sb_min_sq_size
                    : pcs->ref_obj_l1->sb_min_sq_size[ctx->sb_index];
                sb_max_sq_size = (sb_max_sq_size > pcs->ref_obj_l1->sb_max_sq_size[ctx->sb_index])
                    ? sb_max_sq_size
                    : pcs->ref_obj_l1->sb_max_sq_size[ctx->sb_index];
            }

            if ((sq_size == 128 && pcs->super_block_size == 128) ||
                (sq_size == 64 && pcs->super_block_size == 64)) {
                if (sq_size == sb_min_sq_size && sq_size == sb_max_sq_size) {
                    *s_depth = 0;
                    *e_depth = 0;
                }
            }
        }
    }
}

// is_parent_to_current_deviation_small (enc_dec_process.c:1635-:1693).
void isParentToCurrentDeviationSmall(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                     std::int64_t th_offset, int* s_depth) {
    if (pc_tree->parent->tested_blk[PART_N][0]) {
        int64_t s1_parent_to_current_th = (int64_t)ctx->depth_refinement_ctrls.s1_parent_to_current_th;
        int64_t s2_parent_to_current_th = (int64_t)ctx->depth_refinement_ctrls.s2_parent_to_current_th;

        if (ctx->depth_refinement_ctrls.q_weight) {
            uint32_t q_weight, q_weight_denom;
            qpBasedThScalingFactors(pcs->depths_qp_based_th_scaling,
                                    &q_weight,
                                    &q_weight_denom,
                                    pcs->qp);
            s1_parent_to_current_th = s1_parent_to_current_th == (uint8_t)~0
                ? MIN_SIGNED_VALUE
                : divideAndRound(s1_parent_to_current_th * q_weight, q_weight_denom);
            s2_parent_to_current_th = s2_parent_to_current_th == (uint8_t)~0
                ? MIN_SIGNED_VALUE
                : divideAndRound(s2_parent_to_current_th * q_weight, q_weight_denom);
        }

        s1_parent_to_current_th = s1_parent_to_current_th == MIN_SIGNED_VALUE
            ? MIN_SIGNED_VALUE
            : ctx->depth_refinement_ctrls.s1_parent_to_current_th + th_offset;
        s2_parent_to_current_th = s2_parent_to_current_th == MIN_SIGNED_VALUE
            ? MIN_SIGNED_VALUE
            : ctx->depth_refinement_ctrls.s2_parent_to_current_th + th_offset;

        const int      bwidth      = block_size_wide[pc_tree->bsize];
        const int      bheight     = block_size_high[pc_tree->bsize];
        const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_lambda_md[1] : ctx->full_lambda_md[0];

        std::uint64_t max_cost = ctx->depth_refinement_ctrls.parent_max_cost_th_mult
            ? (std::uint64_t)RDCOST(full_lambda,
                                    18000 * ctx->depth_refinement_ctrls.parent_max_cost_th_mult,
                                    (std::int64_t)60 * ctx->depth_refinement_ctrls.parent_max_cost_th_mult * bwidth *
                                        bheight * 4)
            : 0;

        int64_t parent_to_current_deviation =
            (int64_t)(((int64_t)maxu64(pc_tree->parent->block_data[PART_N][0]->cost, 1) -
                       (int64_t)maxu64(pc_tree->block_data[PART_N][0]->cost * 4, 1)) *
                      100) /
            (int64_t)maxu64(pc_tree->block_data[PART_N][0]->cost * 4, 1);

        if (parent_to_current_deviation >= s1_parent_to_current_th &&
            pc_tree->parent->block_data[PART_N][0]->cost >= max_cost) {
            *s_depth = 0;
        } else if (parent_to_current_deviation >= s2_parent_to_current_th) {
            *s_depth = -1;
        } else {
            *s_depth = maxi32(*s_depth, -2);
        }
    } else {
        if (ctx->depth_refinement_ctrls.pd0_unavail_mode_depth == 0) {
            *s_depth = 0;
        } else if (ctx->depth_refinement_ctrls.pd0_unavail_mode_depth == 1) {
            *s_depth = maxi32(*s_depth, -1);
        }
    }
}

// is_child_to_current_deviation_small (enc_dec_process.c:1695-:1771).
void isChildToCurrentDeviationSmall(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                    std::int64_t th_offset, int* e_depth) {
    uint64_t child_cost = 0;
    uint8_t  child_cnt  = 0;
    if (pc_tree->split[0]->tested_blk[PART_N][0]) {
        child_cost += pc_tree->split[0]->block_data[PART_N][0]->cost;
        child_cnt++;
    }
    if (pc_tree->split[1]->tested_blk[PART_N][0]) {
        child_cost += pc_tree->split[1]->block_data[PART_N][0]->cost;
        child_cnt++;
    }
    if (pc_tree->split[2]->tested_blk[PART_N][0]) {
        child_cost += pc_tree->split[2]->block_data[PART_N][0]->cost;
        child_cnt++;
    }
    if (pc_tree->split[3]->tested_blk[PART_N][0]) {
        child_cost += pc_tree->split[3]->block_data[PART_N][0]->cost;
        child_cnt++;
    }

    if (child_cnt) {
        int64_t e1_sub_to_current_th = (int64_t)ctx->depth_refinement_ctrls.e1_sub_to_current_th;
        int64_t e2_sub_to_current_th = (int64_t)ctx->depth_refinement_ctrls.e2_sub_to_current_th;

        if (ctx->depth_refinement_ctrls.q_weight) {
            uint32_t q_weight, q_weight_denom;
            qpBasedThScalingFactors(pcs->depths_qp_based_th_scaling, &q_weight, &q_weight_denom, pcs->qp);
            e1_sub_to_current_th = e1_sub_to_current_th == (uint8_t)~0
                ? MIN_SIGNED_VALUE
                : divideAndRound(e1_sub_to_current_th * q_weight, q_weight_denom);
            e2_sub_to_current_th = e2_sub_to_current_th == (uint8_t)~0
                ? MIN_SIGNED_VALUE
                : divideAndRound(e2_sub_to_current_th * q_weight, q_weight_denom);
        }

        e1_sub_to_current_th = e1_sub_to_current_th == MIN_SIGNED_VALUE ? MIN_SIGNED_VALUE
                                                                        : e1_sub_to_current_th + th_offset;

        e2_sub_to_current_th = e2_sub_to_current_th == MIN_SIGNED_VALUE ? MIN_SIGNED_VALUE
                                                                        : e2_sub_to_current_th + th_offset;

        int64_t child_to_current_deviation;
        child_cost                      = (child_cost / child_cnt) * 4;
        const std::uint32_t full_lambda = ctx->hbd_md ? ctx->full_sb_lambda_md[1] : ctx->full_sb_lambda_md[0];
        const std::uint64_t child_split_rate = (std::uint64_t)partitionRateCost(ctx->md_rate_est_ctx,
                                                                                pc_tree->bsize,
                                                                                pc_tree->mi_row,
                                                                                pc_tree->mi_col,
                                                                                pcs->mi_rows,
                                                                                pcs->mi_cols,
                                                                                PARTITION_SPLIT,
                                                                                0, // partition ctxs not updated in pd0
                                                                                0);
        child_cost += (std::uint64_t)RDCOST(full_lambda, (std::int64_t)child_split_rate, 0);
        child_to_current_deviation =
            (int64_t)(((int64_t)maxu64(child_cost, 1) - (int64_t)maxu64(pc_tree->block_data[PART_N][0]->cost, 1)) * 100) /
            (int64_t)(maxu64(pc_tree->block_data[PART_N][0]->cost, 1));

        if (child_to_current_deviation >= e1_sub_to_current_th) {
            *e_depth = 0;
        } else if (child_to_current_deviation >= e2_sub_to_current_th) {
            *e_depth = 1;
        } else {
            *e_depth = mini32(*e_depth, 2);
        }
    } else {
        if (ctx->depth_refinement_ctrls.pd0_unavail_mode_depth == 0) {
            *e_depth = 0;
        } else if (ctx->depth_refinement_ctrls.pd0_unavail_mode_depth == 1) {
            *e_depth = mini32(*e_depth, 1);
        }
    }
}

// set_start_end_depth (enc_dec_process.c:1773-:1883).
void setStartEndDepth(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, const int max_pd0_size,
                      const int min_pd0_size, int* s_depth_ret, int* e_depth_ret) {
    const int sq_size = block_size_wide[pc_tree->bsize];

    int s_depth = ctx->depth_refinement_ctrls.mode == PD0_DEPTH_PRED_PART_ONLY ? 0 : -2;
    int e_depth = ctx->depth_refinement_ctrls.mode == PD0_DEPTH_PRED_PART_ONLY ? 0 : 2;
    if (s_depth == 0 && e_depth == 0) {
        *s_depth_ret = 0;
        *e_depth_ret = 0;
        return;
    }

    // 4x4 blocks have no children
    if (sq_size == 4) {
        e_depth = 0;
    }
    // Check that the start and end depth are in allowed range, given other
    // features which restrict allowable depths
    if (ctx->disallow_8x8) {
        e_depth = (sq_size <= 16) ? 0
            : (sq_size == 32)     ? mini32(1, e_depth)
            : (sq_size == 64)     ? mini32(2, e_depth)
            : (sq_size == 128)    ? mini32(3, e_depth)
                                  : e_depth;
    } else if (ctx->disallow_4x4) {
        e_depth = (sq_size == 8) ? 0 : (sq_size == 16) ? mini32(1, e_depth) : (sq_size == 32) ? mini32(2, e_depth) : e_depth;
    }
    if (ctx->depth_removal_ctrls.enabled) {
        if (ctx->depth_removal_ctrls.disallow_below_64x64) {
            e_depth = (sq_size <= 64) ? 0 : (sq_size == 128) ? mini32(1, e_depth) : e_depth;
        } else if (ctx->depth_removal_ctrls.disallow_below_32x32) {
            e_depth = (sq_size <= 32) ? 0
                : (sq_size == 64)     ? mini32(1, e_depth)
                : (sq_size == 128)    ? mini32(2, e_depth)
                                      : e_depth;
        } else if (ctx->depth_removal_ctrls.disallow_below_16x16) {
            e_depth = (sq_size <= 16) ? 0
                : (sq_size == 32)     ? mini32(1, e_depth)
                : (sq_size == 64)     ? mini32(2, e_depth)
                : (sq_size == 128)    ? mini32(3, e_depth)
                                      : e_depth;
        }
    }
    int32_t max_sq_size = (int32_t)ctx->max_block_size;
    if (ctx->max_tx_size == 32) {
        max_sq_size = (max_sq_size < 32) ? max_sq_size : 32;
    }

    if (sq_size == max_sq_size) {
        s_depth = 0;
    } else if (s_depth == -2 && sq_size << 1 == max_sq_size) {
        s_depth = -1;
    }
    uint8_t add_parent_depth = 1;
    uint8_t add_sub_depth    = 1;
    if (ctx->depth_refinement_ctrls.mode == PD0_DEPTH_ADAPTIVE && (s_depth != 0 || e_depth != 0)) {
        add_parent_depth = 0;
        add_sub_depth    = 0;

        if (ctx->depth_refinement_ctrls.limit_max_min_to_pd0 &&
            (max_pd0_size / min_pd0_size) > (int)ctx->depth_refinement_ctrls.limit_max_min_to_pd0) {
            // If PD0 selected multiple depths, don't test depths above the
            // largest or below the smallest block sizes
            if (sq_size == max_pd0_size) {
                s_depth = 0;
            }
            if (sq_size == min_pd0_size) {
                e_depth = 0;
            }

            if (s_depth == -2 && sq_size << 1 == max_pd0_size) {
                s_depth = -1;
            }

            if (e_depth == 2 && sq_size >> 1 == min_pd0_size) {
                e_depth = 1;
            }
        }

        if (ctx->depth_refinement_ctrls.coeff_lvl_modulation) {
            if (pcs->slice_type != I_SLICE && pcs->coeff_lvl != pcs->LOW_LVL && pcs->coeff_lvl != pcs->VLOW_LVL) {
                s_depth = maxi32(s_depth, -1);
                e_depth = mini32(e_depth, 1);
            }
        }

        int64_t s_th_offset = 0;
        int64_t e_th_offset = 0;

        updatePredThOffset(pcs, ctx, pc_tree, &s_depth, &e_depth, &s_th_offset, &e_th_offset);
        if (s_depth &&
            // Check tested_blk b/c use block's cost inside
            pc_tree->tested_blk[PART_N][0] &&
            sq_size < (pcs->block128SeqHeader ? 128 : 64)) {
            isParentToCurrentDeviationSmall(pcs, ctx, pc_tree, s_th_offset, &s_depth);
            if (s_depth) {
                add_parent_depth = 1;
            }
        }

        if (e_depth &&
            // Check tested_blk b/c use block's cost inside
            pc_tree->tested_blk[PART_N][0] && sq_size > 4) {
            isChildToCurrentDeviationSmall(pcs, ctx, pc_tree, e_th_offset, &e_depth);
            if (e_depth) {
                add_sub_depth = 1;
            }
        }
    }

    *s_depth_ret = add_parent_depth ? s_depth : 0;
    *e_depth_ret = add_sub_depth ? e_depth : 0;
}

// refine_depth (enc_dec_process.c:1887-:1943).
int refineDepth(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, MdScanCarrier* mds,
                const int mi_row, const int mi_col, const int max_pd0_size, const int min_pd0_size) {
    // add check that blocks are in bounds
    if (mi_col >= pcs->mi_cols || mi_row >= pcs->mi_rows) {
        mds->split_flag = false;
        mds->is_child   = false;
        mds->tot_shapes = 0;
        return 0;
    }

    int s_depth = 0;
    if (pc_tree->partition != PARTITION_SPLIT) {
        // Add current pred depth to be tested. tot_shapes = 1 signals to test
        // this depth; the blocks to be tested will be updated in
        // set_blocks_to_be_tested after proper PD1 settings (esp. for NSQ)
        // have been updated.
        mds->split_flag = false;
        mds->is_child   = false;
        mds->tot_shapes = 1;

        int e_depth = 0;
        setStartEndDepth(pcs, ctx, pc_tree, max_pd0_size, min_pd0_size, &s_depth, &e_depth);

        if (e_depth || s_depth) {
            ctx->pred_depth_only = false;
        }

        if (e_depth) {
            // The reference passes pcs/ctx; set_child_to_be_tested reads
            // only the mi bounds and the disallow flags off them.
            MdScanPcsCarrier scanPcs;
            scanPcs.mi_rows = pcs->mi_rows;
            scanPcs.mi_cols = pcs->mi_cols;
            MdScanCtxCarrier scanCtx;
            scanCtx.disallow_4x4 = ctx->disallow_4x4;
            scanCtx.disallow_8x8 = ctx->disallow_8x8;
            setChildToBeTested(&scanPcs, &scanCtx, mds, e_depth, mi_row, mi_col);
        }
    } else {
        // Set flags to signal this depth shouldn't be tested (unless later
        // updated via depth refinement)
        mds->split_flag = true;
        mds->tot_shapes = 0;
        mds->is_child   = false;

        const int mi_step = mi_size_wide[mds->bsize] / 2;
        for (int i = 0; i < SUB_PARTITIONS_SPLIT; ++i) {
            const int x_idx        = (i & 1) * mi_step;
            const int y_idx        = (i >> 1) * mi_step;
            int       s_depth_temp = refineDepth(pcs,
                                       ctx,
                                       pc_tree->split[i],
                                       mds->split[i],
                                       mi_row + y_idx,
                                       mi_col + x_idx,
                                       max_pd0_size,
                                       min_pd0_size);
            s_depth = mini32(s_depth, s_depth_temp);
        }

        const int sq_size        = block_size_wide[mds->bsize];
        uint8_t   is_blk_allowed = pcs->slice_type != I_SLICE ? 1 : (sq_size < 128) ? 1 : 0;
        if (s_depth && is_blk_allowed) {
            // Add current pred depth to be tested. tot_shapes = 1 signals to
            // test this depth; the blocks to be tested will be updated in
            // set_blocks_to_be_tested after proper PD1 settings (esp. for
            // NSQ) have been updated.
            mds->tot_shapes = 1;
            s_depth++;
        }
    }

    return s_depth;
}

// get_max_min_pd0_depths (enc_dec_process.c:1945-:1969).
void getMaxMinPd0Depths(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, const int mi_row,
                        const int mi_col, int* max_pd0_size_out, int* min_pd0_size_out) {
    // check that blocks are in bounds
    if (mi_col >= pcs->mi_cols || mi_row >= pcs->mi_rows) {
        return;
    }

    if (pc_tree->partition != PARTITION_SPLIT) {
        const int sq_size = block_size_wide[pc_tree->bsize];
        if (sq_size > *max_pd0_size_out) {
            *max_pd0_size_out = sq_size;
        }
        if (sq_size < *min_pd0_size_out) {
            *min_pd0_size_out = sq_size;
        }
    } else {
        const int mi_step = mi_size_wide[pc_tree->bsize] / 2;
        for (int i = 0; i < SUB_PARTITIONS_SPLIT; ++i) {
            const int x_idx = (i & 1) * mi_step;
            const int y_idx = (i >> 1) * mi_step;
            getMaxMinPd0Depths(pcs, ctx, pc_tree->split[i], mi_row + y_idx, mi_col + x_idx, max_pd0_size_out,
                               min_pd0_size_out);
        }
    }
}

// perform_pred_depth_refinement (enc_dec_process.c:1971-:1983).
void performPredDepthRefinement(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                MdScanCarrier* mds, const int mi_row, const int mi_col) {
    // Get max/min PD0 selected block sizes
    int max_pd0_size = 0;
    int min_pd0_size = 255;
    if (ctx->depth_refinement_ctrls.limit_max_min_to_pd0) {
        getMaxMinPd0Depths(pcs, ctx, pc_tree, mi_row, mi_col, &max_pd0_size, &min_pd0_size);
    }

    ctx->pred_depth_only = true;

    refineDepth(pcs, ctx, pc_tree, mds, mi_row, mi_col, max_pd0_size, min_pd0_size);
}

// DIVIDE_AND_ROUND for the allintra detector (utility.h:96 on ints).
inline std::int32_t divideAndRound32(std::int32_t x, std::int32_t y) {
    return (x + (y >> 1)) / y;
}

// pd0_detector_allintra (enc_dec_process.c:2345-:2392).
void pd0DetectorAllintra(const DetectorPcs* pcs, DetectorCtx* ctx) {
    Pd0CtrlsCarrier* pd0_ctrls = ctx->pd0_ctrls;
    if (pd0_ctrls->pd0_level < PD0_LVL_6) {
        return;
    }

    const std::uint16_t* sb_var = pcs->sb_var;

    // Variance accumulation
    std::int32_t var64 = sb_var[ME_TIER_ZERO_PU_64x64];

    std::int32_t var32 = 0;
    for (int i = ME_TIER_ZERO_PU_32x32_0; i <= ME_TIER_ZERO_PU_32x32_3; ++i) {
        var32 += sb_var[i];
    }

    std::int32_t var16 = 0;
    for (int i = ME_TIER_ZERO_PU_16x16_0; i <= ME_TIER_ZERO_PU_16x16_15; ++i) {
        var16 += sb_var[i];
    }

    // Normalize per block
    var32 >>= 2; // 4 x 32x32
    var16 >>= 4; // 16 x 16x16

    // Normalize per pixel
    const std::int32_t scale_32 = (64 * 64) / (32 * 32); // 4
    const std::int32_t scale_16 = (64 * 64) / (16 * 16); // 16

    std::int32_t norm_v64 = var64;
    std::int32_t norm_v32 = var32 * scale_32;
    std::int32_t norm_v16 = var16 * scale_16;

    // QP-scaled thresholds
    std::uint32_t q_weight, q_weight_denom;
    qpBasedThScalingFactors(pcs->qp_scaling_enabled, &q_weight, &q_weight_denom, pcs->qp);

    // Threshold for detecting lack of a dominant depth
    std::int32_t delta_var_th = 7500;

    delta_var_th = divideAndRound32(delta_var_th * (std::int32_t)q_weight, (std::int32_t)q_weight_denom);

    const std::int32_t a32 = norm_v32 > norm_v64 ? norm_v32 - norm_v64 : norm_v64 - norm_v32;
    const std::int32_t a16 = norm_v16 > norm_v32 ? norm_v16 - norm_v32 : norm_v32 - norm_v16;
    if (a32 < delta_var_th && a16 < delta_var_th) {
        pd0_ctrls->pd0_level--;
    }
}

// pd0_detector (enc_dec_process.c:2395-:2508).
void pd0Detector(const DetectorPcs* pcs, DetectorCtx* ctx, std::uint32_t pic_width_in_sb) {
    Pd0CtrlsCarrier* pd0_ctrls = ctx->pd0_ctrls;

    for (int pd0_lvl = PD0_LEVELS - 1; pd0_lvl > PD0_LVL_0; pd0_lvl--) {
        if (pd0_ctrls->pd0_level == pd0_lvl) {
            // VERY_LIGHT_PD0 is not supported for I_SLICE or when
            // transition_present because VERY_LIGHT_PD0 only supports INTER
            // compensation
            if ((pcs->slice_type == I_SLICE || pcs->transition_present == 1) && pd0_lvl == PD0_LVL_6) {
                pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                continue;
            }

            if (pd0_ctrls->use_pd0_detector[pd0_lvl]) {
                if (pd0_ctrls->use_ref_info[pd0_lvl] && pcs->slice_type != I_SLICE) {
                    // Get list 0 refs' info
                    uint8_t l0_was_intra = 0;
                    uint8_t l0_refs      = 0;
                    // the frame size of reference pics are different if
                    // enable reference scaling. sb info can not be reused
                    // because super blocks are mismatched, so we set the
                    // reference pic unavailable to avoid using wrong info
                    const bool is_ref_l0_avail = isRefSameSize(pcs->ref_same_size, 0, 0);
                    if (pcs->ref_list0_count_try && is_ref_l0_avail) {
                        if (pcs->ref_obj_l0->tmp_layer_idx <= pcs->temporal_layer_index) {
                            l0_was_intra += pcs->ref_obj_l0->sb_intra;
                            l0_refs++;
                        }
                    }

                    // Get list 1 refs' info
                    uint8_t    l1_was_intra    = 0;
                    uint8_t    l1_refs         = 0;
                    const bool is_ref_l1_avail = isRefSameSize(pcs->ref_same_size, 1, 0);
                    if (pcs->ref_list1_count_try && is_ref_l1_avail) {
                        if (pcs->ref_obj_l1->tmp_layer_idx <= pcs->temporal_layer_index) {
                            l1_was_intra += pcs->ref_obj_l1->sb_intra;
                            l1_refs++;
                        }
                    }

                    // use_ref_info level 1 (safest)
                    if (pd0_ctrls->use_ref_info[pd0_lvl] == 1) {
                        if ((l0_refs && l0_was_intra) || (l1_refs && l1_was_intra)) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                            continue;
                        }
                    }
                    // use_ref_info level 2
                    else if (pd0_ctrls->use_ref_info[pd0_lvl] == 2) {
                        if ((l0_refs || l1_refs) && (!l0_refs || l0_was_intra) && (!l1_refs || l1_was_intra)) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                            continue;
                        }
                    }
                    // use_ref_info level 3 (most aggressive)
                    else {
                        if ((l0_refs || l1_refs) && (!l0_refs || l0_was_intra) && (!l1_refs || l1_was_intra) &&
                            pcs->ref_intra_percentage > (std::uint32_t)((50 - (pcs->picture_qp >> 1)) > 1 ? (50 - (pcs->picture_qp >> 1)) : 1)) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                            continue;
                        }
                    }
                }

                // I_SLICE doesn't have ME info
                if (pcs->slice_type != I_SLICE) {
                    const std::uint32_t sb_index             = ctx->sb_index;
                    const std::uint32_t me_8x8_cost_variance = pcs->me_8x8_cost_variance[sb_index];
                    const std::uint32_t me_64x64_distortion  = pcs->me_64x64_distortion[sb_index];
                    /* me_8x8_cost_variance_th is shifted by 5 then
                       mulitplied by the pic QP (max 63).  Therefore, the TH
                       must be less than (((uint32_t)~0) >> 1) to avoid
                       overflow issues from the multiplication. */
                    if (pd0_ctrls->me_8x8_cost_variance_th[pd0_lvl] < (((std::uint32_t)~0) >> 1) &&
                        me_8x8_cost_variance >
                            (pd0_ctrls->me_8x8_cost_variance_th[pd0_lvl] >> 5) * pcs->picture_qp) {
                        pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                        continue;
                    }
                    // If the SB origin of one dimension is zero, then this
                    // SB is the first block in a row/column, so won't have
                    // neighbours
                    const std::uint32_t left_sb_index  = sb_index - 1;
                    const std::uint32_t top_sb_index   = sb_index - pic_width_in_sb;
                    if (ctx->sb_origin_x == 0 || ctx->sb_origin_y == 0) {
                        if (me_64x64_distortion > pd0_ctrls->edge_dist_th[pd0_lvl]) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                        }
                    } else {
                        if (pd0_ctrls->neigh_me_dist_shift[pd0_lvl] != (std::uint16_t)~0 &&
                            me_64x64_distortion >
                                ((pcs->me_64x64_distortion[left_sb_index] +
                                  pcs->me_64x64_distortion[top_sb_index])
                                 << pd0_ctrls->neigh_me_dist_shift[pd0_lvl])) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                        } else if (pd0_ctrls->neigh_me_dist_shift[pd0_lvl] != (std::uint16_t)~0 &&
                                   me_8x8_cost_variance >
                                       ((pcs->me_8x8_cost_variance[left_sb_index] +
                                         pcs->me_8x8_cost_variance[top_sb_index])
                                        << pd0_ctrls->neigh_me_dist_shift[pd0_lvl])) {
                            pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                        } else if (pd0_ctrls->use_ref_info[pd0_lvl]) {
                            // Use info from neighbouring SBs
                            if (pcs->sb_intra[left_sb_index] && pcs->sb_intra[top_sb_index]) {
                                pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                            } else if (!pcs->sb_skip[left_sb_index] && !pcs->sb_skip[top_sb_index] &&
                                       (pcs->sb_intra[left_sb_index] || pcs->sb_intra[top_sb_index])) {
                                pd0_ctrls->pd0_level = (std::uint8_t)(pd0_lvl - 1);
                            }
                        }
                    }
                }
            }
        }
    }
}

// lpd1_detector_post_pd0 (enc_dec_process.c:2109-:2209).
void lpd1DetectorPostPd0(const DetectorPcs* pcs, DetectorCtx* ctx, const PcTreeCarrier* pc_tree) {
    Lpd1CtrlsCarrier* md_ctx_ctrls = ctx->lpd1_ctrls;
    for (int pd1_lvl = LPD1_LEVELS - 1; pd1_lvl > REGULAR_PD1; pd1_lvl--) {
        if (pd1_lvl <= (ctx->pd1_lvl_refinement - 1)) {
            break;
        }
        if (md_ctx_ctrls->pd1_level == pd1_lvl) {
            if (md_ctx_ctrls->use_lpd1_detector[pd1_lvl]) {
                // Use info from ref frames (if available)
                if (md_ctx_ctrls->use_ref_info[pd1_lvl] && pcs->slice_type != I_SLICE) {
                    // Get list 0 refs' info
                    uint8_t l0_was_intra = 0;
                    uint8_t l0_refs      = 0;
                    const bool is_ref_l0_avail = isRefSameSize(pcs->ref_same_size, 0, 0);
                    if (pcs->ref_list0_count_try && is_ref_l0_avail) {
                        // flat ipp should not use hierarchical concept
                        if (pcs->ref_obj_l0->tmp_layer_idx <= pcs->temporal_layer_index) {
                            l0_was_intra += pcs->ref_obj_l0->sb_intra;
                            l0_refs++;
                        }
                    }

                    // Get list 1 refs' info
                    uint8_t    l1_was_intra    = 0;
                    uint8_t    l1_refs         = 0;
                    const bool is_ref_l1_avail = isRefSameSize(pcs->ref_same_size, 1, 0);
                    if (pcs->ref_list1_count_try && is_ref_l1_avail) {
                        if (pcs->ref_obj_l1->tmp_layer_idx <= pcs->temporal_layer_index) {
                            l1_was_intra += pcs->ref_obj_l1->sb_intra;
                            l1_refs++;
                        }
                    }

                    if ((l0_refs || l1_refs) && (!l0_refs || l0_was_intra) && (!l1_refs || l1_was_intra)) {
                        md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        continue;
                    } else if ((l0_refs && l0_was_intra) || (l1_refs && l1_was_intra)) {
                        md_ctx_ctrls->cost_th_dist[pd1_lvl] >>= 2;
                        md_ctx_ctrls->cost_th_rate[pd1_lvl] >>= 2;
                        md_ctx_ctrls->me_8x8_cost_variance_th[pd1_lvl] >>= 1;
                        md_ctx_ctrls->nz_coeff_th[pd1_lvl] >>= 1;
                    }
                }

                /* Use the cost and coeffs of the 64x64 block to avoid looping
                over all tested blocks to find the selected partitioning. */
                const std::uint64_t pd0_cost = (std::uint64_t)pc_tree->rd_cost;
                // If block was not tested in PD0, won't have coeff info, so
                // set to max and base detection on cost only (which is set
                // even if 64x64 block is not tested)
                const std::uint32_t nz_coeffs = pc_tree->tested_blk[PART_N][0]
                    ? pc_tree->block_data[PART_N][0]->cnt_nz_coeff
                    : (std::uint32_t)~0;

                const std::uint32_t lambda = ctx->full_sb_lambda_md0; // light-PD1 assumes 8-bit MD
                const std::uint32_t rate   = md_ctx_ctrls->cost_th_rate[pd1_lvl];
                const std::uint32_t dist   = md_ctx_ctrls->cost_th_dist[pd1_lvl];
                /* dist << 14 is equivalent to 64 * 64 * 4 * dist (64 * 64 so
                the distortion is the per-pixel SSD) and 4 because the
                distortion of the 64x64 block is shifted by 2 (same as
                multiplying by 4) in perform_tx_pd0. */
                const std::uint64_t low_th = (std::uint64_t)RDCOST(lambda, rate, (std::uint64_t)dist << 14);
                const std::uint32_t nz_coeff_th = md_ctx_ctrls->nz_coeff_th[pd1_lvl];
                // If the PD0 cost is very high and the number of non-zero
                // coeffs is high, the block is difficult, so should use
                // regular PD1
                if (pd0_cost > low_th && nz_coeffs >= nz_coeff_th) {
                    md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                }

                // If the best PD0 mode was INTER, check the MV length
                if (pc_tree->tested_blk[PART_N][0] &&
                    isInterMode(pc_tree->block_data[PART_N][0]->mode) &&
                    md_ctx_ctrls->max_mv_length[pd1_lvl] != (std::uint16_t)~0) {
                    const BlkDataCarrier* blk_ptr = pc_tree->block_data[PART_N][0];
                    const std::uint16_t max_mv_length = md_ctx_ctrls->max_mv_length[pd1_lvl];

                    // unipred MVs always stored in idx0
                    if (blk_ptr->mv[0][0] > (std::int16_t)max_mv_length ||
                        blk_ptr->mv[0][1] > (std::int16_t)max_mv_length) {
                        md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                    }
                    if (blk_ptr->ref_frame[1] > 0) { // has_second_ref: ref_frame[1] > INTRA_FRAME
                        if (blk_ptr->mv[1][0] > (std::int16_t)max_mv_length ||
                            blk_ptr->mv[1][1] > (std::int16_t)max_mv_length) {
                            md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        }
                    }
                }

                if (pcs->slice_type != I_SLICE) {
                    /* me_8x8_cost_variance_th is shifted by 5 then mulitplied
                    by 73 minus pic_qp.  Therefore, the TH must be less than
                    (((uint32_t)~0) >> 2) to avoid overflow issues from the
                    multiplication. */
                    if (md_ctx_ctrls->me_8x8_cost_variance_th[pd1_lvl] < (((std::uint32_t)~0) >> 2) &&
                        pcs->me_8x8_cost_variance[ctx->sb_index] >
                            (md_ctx_ctrls->me_8x8_cost_variance_th[pd1_lvl] >> 5) * (73 - pcs->picture_qp)) {
                        md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                    }
                }
            }
        }
    }
}

// lpd1_detector_skip_pd0 (enc_dec_process.c:2213-:2343).
void lpd1DetectorSkipPd0(const DetectorPcs* pcs, DetectorCtx* ctx, std::uint32_t pic_width_in_sb) {
    const std::uint16_t left_sb_index = (std::uint16_t)(ctx->sb_index - 1);
    const std::uint16_t top_sb_index  = (std::uint16_t)(ctx->sb_index - pic_width_in_sb);

    Lpd1CtrlsCarrier* md_ctx_ctrls = ctx->lpd1_ctrls;
    for (int pd1_lvl = LPD1_LEVELS - 1; pd1_lvl > REGULAR_PD1; pd1_lvl--) {
        if (pd1_lvl <= (ctx->pd1_lvl_refinement - 1)) {
            break;
        }
        if (md_ctx_ctrls->pd1_level == pd1_lvl) {
            if (md_ctx_ctrls->use_lpd1_detector[pd1_lvl]) {
                // Use info from ref. frames (if available)
                if (md_ctx_ctrls->use_ref_info[pd1_lvl] && pcs->slice_type != I_SLICE) {
                    // Keep a complexity score for the SB, based on available
                    // information. If the score is high, then reduce the
                    // lpd1_level to be used
                    int16_t score = 0;
                    uint8_t refs  = 0;

                    // Get list 0 refs' info
                    const bool is_ref_l0_avail = isRefSameSize(pcs->ref_same_size, 0, 0);
                    if (pcs->ref_list0_count_try && is_ref_l0_avail) {
                        // flat ipp should not use hierarchical concept
                        if (pcs->ref_obj_l0->tmp_layer_idx <= pcs->temporal_layer_index) {
                            if (pcs->ref_obj_l0->slice_type != I_SLICE) {
                                if (pcs->ref_obj_l0->sb_intra) {
                                    score += 5;
                                }
                                if (!pcs->ref_obj_l0->sb_skip) {
                                    score += 5;
                                }
                                if (pcs->me_64x64_distortion[ctx->sb_index] >
                                    (pcs->ref_obj_l0->sb_me_64x64_dist * 3)) {
                                    score += 5;
                                }
                                if (pcs->me_8x8_cost_variance[ctx->sb_index] >
                                    (pcs->ref_obj_l0->sb_me_8x8_cost_var * 3)) {
                                    score += 5;
                                }
                            } else {
                                score += 10;
                            }

                            refs++;
                        }
                    }

                    // Get list 1 refs' info
                    const bool is_ref_l1_avail = isRefSameSize(pcs->ref_same_size, 1, 0);
                    if (pcs->ref_list1_count_try && is_ref_l1_avail) {
                        if (pcs->ref_obj_l1->tmp_layer_idx <= pcs->temporal_layer_index) {
                            if (pcs->ref_obj_l1->slice_type != I_SLICE) {
                                if (pcs->ref_obj_l1->sb_intra) {
                                    score += 5;
                                }
                                if (!pcs->ref_obj_l1->sb_skip) {
                                    score += 5;
                                }
                                if (pcs->me_64x64_distortion[ctx->sb_index] >
                                    (pcs->ref_obj_l1->sb_me_64x64_dist * 3)) {
                                    score += 5;
                                }
                                if (pcs->me_8x8_cost_variance[ctx->sb_index] >
                                    (pcs->ref_obj_l1->sb_me_8x8_cost_var * 3)) {
                                    score += 5;
                                }
                            } else {
                                score += 10;
                            }

                            refs++;
                        }
                    }

                    if (refs && score >= 10 * refs) {
                        md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        continue;
                    }
                }

                // I_SLICE doesn't have ME info
                if (pcs->slice_type != I_SLICE) {
                    // If the SB origin of one dimension is zero, then this SB
                    // is the first block in a row/column, so won't have
                    // neighbours
                    if (ctx->sb_origin_x == 0 || ctx->sb_origin_y == 0) {
                        if (pcs->me_64x64_distortion[ctx->sb_index] >
                            md_ctx_ctrls->skip_pd0_edge_dist_th[pd1_lvl]) {
                            md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        }

                        /* me_8x8_cost_variance_th is shifted by 5 then
                            mulitplied by 73 minus pic_qp.  Therefore, the TH
                            must be less than (((uint32_t)~0) >> 2) to avoid
                            overflow issues from the multiplication. */
                        if (md_ctx_ctrls->me_8x8_cost_variance_th[pd1_lvl] < (((std::uint32_t)~0) >> 2) &&
                            pcs->me_8x8_cost_variance[ctx->sb_index] >
                                (md_ctx_ctrls->me_8x8_cost_variance_th[pd1_lvl] >> 5) * (73 - pcs->picture_qp)) {
                            md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        }
                    } else {
                        if (md_ctx_ctrls->skip_pd0_me_shift[pd1_lvl] != (std::uint16_t)~0 &&
                            pcs->me_64x64_distortion[ctx->sb_index] >
                                ((pcs->me_64x64_distortion[left_sb_index] +
                                  pcs->me_64x64_distortion[top_sb_index])
                                 << md_ctx_ctrls->skip_pd0_me_shift[pd1_lvl])) {
                            md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        } else if (md_ctx_ctrls->skip_pd0_me_shift[pd1_lvl] != (std::uint16_t)~0 &&
                                   pcs->me_8x8_cost_variance[ctx->sb_index] >
                                       ((pcs->me_8x8_cost_variance[left_sb_index] +
                                         pcs->me_8x8_cost_variance[top_sb_index])
                                        << md_ctx_ctrls->skip_pd0_me_shift[pd1_lvl])) {
                            md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                        } else if (md_ctx_ctrls->use_ref_info[pd1_lvl]) {
                            // Use info from neighbouring SBs
                            if (pcs->sb_intra[left_sb_index] && pcs->sb_intra[top_sb_index]) {
                                md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                            } else if (!pcs->sb_skip[left_sb_index] && !pcs->sb_skip[top_sb_index] &&
                                       (pcs->sb_intra[left_sb_index] || pcs->sb_intra[top_sb_index])) {
                                md_ctx_ctrls->pd1_level = pd1_lvl - 1;
                            }
                        }
                    }
                }
            }
        }
    }
}

// exaustive_light_pd1_features (enc_dec_process.c:2078-:2105).
void exhaustiveLightPd1Features(const Lpd1FeatureCarrier* md_ctx, const Lpd1PpcCarrier* ppcs,
                                uint8_t use_light_pd1, uint8_t debug_lpd1_features) {
    if (debug_lpd1_features) {
        uint8_t light_pd1;
        (void)use_light_pd1; // consumed by the assert below

        // Use light-PD1 path if the assumed features are off
        if (md_ctx->obmc_enabled == 0 && md_ctx->md_allow_intrabc == 0 && md_ctx->hbd_md == 0 &&
            md_ctx->ifs_level == 0 && ppcs->allow_warped_motion == 0 &&
            md_ctx->inter_intra_comp_enabled == 0 && md_ctx->rate_est_update_skip_ctx == 0 &&
            md_ctx->spatial_sse_level == 0 && md_ctx->md_sq_me_enabled == 0 &&
            md_ctx->md_pme_enabled == 0 && md_ctx->txt_enabled == 0 &&
            md_ctx->unipred3x3_injection == 0 && md_ctx->bipred3x3_enabled == 0 &&
            md_ctx->inter_comp_tot_comp_types == 1 && md_ctx->filter_intra_enabled == 0 &&
            md_ctx->new_nearest_near_injection == 0 && md_ctx->md_palette_level == 0 &&
            ppcs->gm_enabled == 0 &&
            // If TXS enabled at picture level, there are necessary context
            // updates that must be added to LPD1
            ppcs->tx_mode_not_select && md_ctx->txs_enabled == 0 && md_ctx->pred_depth_only &&
            md_ctx->md_disallow_nsq_search == true && md_ctx->disallow_4x4 == true &&
            ppcs->super_block_size == 64 && ppcs->ref_list0_count_try == 1 && ppcs->ref_list1_count_try == 1 &&
            md_ctx->cfl_enabled == 0 && md_ctx->uv_mode == 1) {
            light_pd1 = 1;
        } else {
            light_pd1 = 0;
        }

        assert(light_pd1 == use_light_pd1); // svt_aom_assert_err
    }
}

} // namespace l18_picmgmt
