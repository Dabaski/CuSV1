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

} // namespace l18_picmgmt
