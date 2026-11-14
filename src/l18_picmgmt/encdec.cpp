// l18_picmgmt - the enc_dec_segments.c spans (A10Q).
#include "encdec.h"

#include <cstdlib>
#include <cstring>

namespace l18_picmgmt {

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

} // namespace l18_picmgmt
