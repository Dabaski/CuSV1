// Test-only compiled-vendor bridge for deblocking_filter.c me_based_dlf_skip.
// Pinned reference: third_party/SVT-AV1 commit
// fd116158a00986d923db8a1fdddd0dbd5fd0e240.
#include <stdint.h>
#include <string.h>

#include "../../third_party/SVT-AV1/Source/Lib/Codec/deblocking_filter.c"

void cusv1_deblock_me_skip_vendor(int slice_type, int input_res, int zero_strength_lvl,
                                   int hierarchical_levels, int temporal_layer_index,
                                   int frame_type, int update_type, int b64_total_count,
                                   const uint32_t* rc_me_distortion, int prev_dlf_dist_th,
                                   int ref_count, const int32_t* ref_dlf_dist,
                                   const uint8_t* ref_tmp_layer, int* do_y, int* do_uv) {
    PictureControlSet pcs;
    PictureParentControlSet ppcs;
    SequenceControlSet scs;
    memset(&pcs, 0, sizeof(pcs));
    memset(&ppcs, 0, sizeof(ppcs));
    memset(&scs, 0, sizeof(scs));
    pcs.ppcs = &ppcs;
    pcs.scs = &scs;
    ppcs.scs = &scs;
    pcs.slice_type = (SliceType)slice_type;
    pcs.temporal_layer_index = (uint8_t)temporal_layer_index;
    pcs.b64_total_count = (uint16_t)b64_total_count;
    ppcs.input_resolution = (uint8_t)input_res;
    ppcs.hierarchical_levels = (uint8_t)hierarchical_levels;
    ppcs.frm_hdr.frame_type = (FrameType)frame_type;
    ppcs.update_type = (SvtAv1FrameUpdateType)update_type;
    ppcs.dlf_ctrls.zero_filter_strength_lvl = (uint8_t)zero_strength_lvl;
    ppcs.rc_me_distortion = (uint32_t*)rc_me_distortion;
    ppcs.tot_ref_frame_types = (uint8_t)ref_count;
    EbObjectWrapper wraps[4];
    EbReferenceObject objs[4];
    memset(wraps, 0, sizeof(wraps));
    memset(objs, 0, sizeof(objs));
    for (int i = 0; i < ref_count && i < 4; ++i) {
        ppcs.ref_frame_type_arr[i] = LAST_FRAME;
        wraps[i].object_ptr = &objs[i];
        objs[i].dlf_dist_dev = ref_dlf_dist ? ref_dlf_dist[i] : 0;
        objs[i].tmp_layer_idx = ref_tmp_layer ? ref_tmp_layer[i] : 0;
        pcs.ref_pic_ptr_array[0][i] = &wraps[i];
    }
    bool dy = true, duv = true;
    me_based_dlf_skip(&pcs, (uint16_t)prev_dlf_dist_th, &dy, &duv);
    *do_y = dy ? 1 : 0;
    *do_uv = duv ? 1 : 0;
}
