// Test-only compiled-vendor oracle for deblocking_filter.c me_based_dlf_skip.
// Pinned reference: third_party/SVT-AV1 commit
// fd116158a00986d923db8a1fdddd0dbd5fd0e240.
#include <stdint.h>
#include <stdio.h>

void cusv1_deblock_me_skip_vendor(int slice_type, int input_res, int zero_strength_lvl,
                                   int hierarchical_levels, int temporal_layer_index,
                                   int frame_type, int update_type, int b64_total_count,
                                   const uint32_t* rc_me_distortion, int prev_dlf_dist_th,
                                   int ref_count, const int32_t* ref_dlf_dist,
                                   const uint8_t* ref_tmp_layer, int* do_y, int* do_uv);

static void emit(int slice_type, int input_res, int zero_lvl, int hierarchical, int temporal,
                  int frame_type, int update_type, int b64_count, int prev_th, int ref_count,
                  uint32_t s0, uint32_t s1, uint32_t s2, uint32_t s3, int32_t rd0, int32_t rd1,
                  uint8_t rl0, uint8_t rl1) {
    const uint32_t sad[4] = {s0, s1, s2, s3};
    const int32_t rdist[2] = {rd0, rd1};
    const uint8_t rlayer[2] = {rl0, rl1};
    int doY = -1, doUv = -1;
    cusv1_deblock_me_skip_vendor(slice_type, input_res, zero_lvl, hierarchical, temporal, frame_type,
                                  update_type, b64_count, sad, prev_th, ref_count, rdist, rlayer,
                                  &doY, &doUv);
    printf("row %d %d %d %d %d %d %d %d %d %d %u %u %u %u %d %d %u %u %d %d\n", slice_type,
           input_res, zero_lvl, hierarchical, temporal, frame_type, update_type, b64_count,
           prev_th, ref_count, s0, s1, s2, s3, rd0, rd1, (unsigned)rl0, (unsigned)rl1, doY,
           doUv);
}

int main(void) {
    printf("deblock_me_skip_vendor_v1\n");
    // 0: I_SLICE early return.
emit(1, 0, 1, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    // 1: non-intra leaf (mult=3, threshold=300); avg=100 -> both skipped.
emit(0, 0, 1, 0, 0, 1, 1, 4, 0, 0, 100, 100, 100, 100, 0, 0, 0, 0);
    // 2: avg=300 exactly on luma threshold -> luma kept, chroma skipped (strict <).
emit(0, 0, 1, 0, 0, 1, 1, 4, 0, 0, 300, 300, 300, 300, 0, 0, 0, 0);
    // 3: avg=600 -> both kept (control output filter run).
emit(0, 0, 1, 0, 0, 1, 1, 4, 0, 0, 600, 600, 600, 600, 0, 0, 0, 0);
    // 4: prev_dlf_dist_th gate open; mult=4, threshold=400, prev=3500<4000 -> both skipped.
emit(0, 0, 1, 1, 3, 1, 1, 4, 1000, 1, 0, 0, 0, 0, 3500, 0, 0, 9);
    // 5: prev_dlf_dist_th gate closed; prev=4000 not < 4000 -> both kept.
emit(0, 0, 1, 1, 3, 1, 1, 4, 1000, 1, 0, 0, 0, 0, 4000, 0, 0, 9);
    return 0;
}
