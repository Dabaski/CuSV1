// tools/golden_gen/main_p4rps_f1.c
// G-P4RPS-F1: the P4-6 F1 (4-frame low-delay P) RPS + header oracle.
// stdout = expected_p4rps_f1.txt; replayed by
//   - src/l6_pipeline/tests/test_p4_6_f1_rps.cpp against
//     pipeline::pd::generateRpsInfo + rpsHeaderState (the rps rows), and
//   - src/l8_bitstream/tests/test_p4_1_header_config.cpp against
//     bitstream::writeFrameHeaderObu (the sps/khdr/khdr_f0/ihdr/ihdr_a rows).
//
// Named fallback (P4-6 brief): the RPS rows are a PURE ORACLE transcribed from
// the pinned reference LD-CQP table/model, not a compiled-SVT run.
// Reference model:
//   - frame 0: KEY_FRAME / I_SLICE, scs->allintra = 0 -> is_ref = true for
//     hierarchical_levels 0 (pd_process.c:1772-1785); refresh_frame_mask =
//     0xFF (pd_process.c:1933); set_key_frame_rps (:1482-1494) resets
//     lay0/lay1 toggles and ref-mgmt state; set_ref_list_counts I_SLICE arm
//     returns 0/0.
//   - frames 1..3: INTER_FRAME / P_SLICE, temporal_layer 0, hierarchical_levels
//     0, pred_structure LOW_DELAY, rate_control_mode CQP_OR_CRF, mrp defaults
//     from set_mrp_ctrl_with_level level 0 (enc_handle.c:3332-3353):
//     referencing_scheme 0, base/non_base ref_list0_count 1, ref_list1_count
//     0, ld_reduce_ref_buffs 0.
//     LD-CQP arm (pd_process.c:1991-2068, port rpsInfoLdCqp):
//       base2_idx = lay0_toggle; refresh = 1 << (circInc(lay0_toggle,0,2));
//       lay0 toggles 0 -> 1 -> 2 -> 0, so masks are 0x02, 0x04, 0x01;
//       ref_dpb_index is pruned for ref_list0_count 1 / ref_list1_count 0
//       (prune_refs pd_process.c:1102-1129): every ref entry becomes LAST;
//       LAST = base2_idx = 0, 1, 2; ref lists 1/0; is_ref true.
//   - primary_ref_frame / refresh_frame_context: reference default
//     frame_end_cdf_update_mode = 1 (enc_mode_config.c:2162/2357/2507) ->
//     pic_manager_process.c:862-868: I_SLICE primary_ref = PRIMARY_REF_NONE
//     (7); non-I primary_ref = ref_index (0 for P_SLICE:
//     pic_manager_process.c:803 initialises ref_index = 0 and only B_SLICE
//     updates it); refresh_frame_context = REFRESH_FRAME_CONTEXT_BACKWARD
//     (value 1 -> header bit 0, entropy_coding.c:3548-3554).
//   - The header rows are the independent spec/reference bit-order walk for
//     the 64x64 4:2:0 q100 30fps F1 stream (SPS still_picture = 0, single
//     tile, no order hint / warped / masked / interintra / dual filter):
//     keyframe header (42 bits + pad: entropy_coding.c:3294-3637) and the
//     88-bit inter header (v4-style: allow_high_precision_mv = 1,
//     tx_mode_select = 1, single reference, primary_ref, refresh_frame_mask,
//     refresh_frame_context). ihdr_a is the same walk configured as artifact
//     A (primary_ref 7, refresh 1, backward 0); it is replayed against the
//     committed structural_inter_search64.obu header bytes as a cross-check.
#include "composition.c"

static uint32_t f1_write_sps(uint8_t* dst) {
    SvtdP4Cell c;
    memset(&c, 0, sizeof(c));
    c.max_w = 64; c.max_h = 64;
    c.frame_w = 64; c.frame_h = 64;
    c.render_w = 64; c.render_h = 64;
    c.enable_superres = 0; c.superres_denom = 8;
    c.still_picture = 0; c.mono = 0;
    c.qidx = 100; c.frame_count = 4;
    c.seq_level_idx = 0; c.seq_tier = 0;
    return svtd_p4_write_sps(dst, &c);
}

// The keyframe header walk (64x64 q100, still_picture=0, fso 0, one tile):
// refreshBackward 0 = F0's DISABLED bit 1; 1 = F1's BACKWARD bit 0.
static uint32_t f1_key_header(uint8_t* dst, int refreshBackward) {
    uint8_t scratch[32];
    memset(scratch, 0, sizeof(scratch));
    AomWriteBitBuffer wb = {scratch, 0};
    svt_aom_wb_write_bit(&wb, 0);        // show_existing_frame
    svt_aom_wb_write_literal(&wb, 0, 2); // frame_type KEY_FRAME
    svt_aom_wb_write_bit(&wb, 1);        // show_frame
    svt_aom_wb_write_bit(&wb, 0);        // disable_cdf_update
    svt_aom_wb_write_bit(&wb, 0);        // allow_screen_content_tools
    svt_aom_wb_write_bit(&wb, 0);        // frame_size_override_flag (64 == max)
    svt_aom_wb_write_bit(&wb, 0);        // render_and_frame_size_different
    svt_aom_wb_write_bit(&wb, refreshBackward ? 0 : 1);  // refresh_frame_context
    svt_aom_wb_write_bit(&wb, 1);        // uniform_tile_spacing_flag (one 1x1 SB tile)
    svt_aom_wb_write_literal(&wb, 100, 8);  // base_q_idx
    svt_aom_wb_write_bit(&wb, 0);        // delta_q Y dc
    svt_aom_wb_write_bit(&wb, 0);        // delta_q U dc
    svt_aom_wb_write_bit(&wb, 0);        // delta_q U ac
    svt_aom_wb_write_bit(&wb, 0);        // using_qmatrix
    svt_aom_wb_write_bit(&wb, 0);        // segmentation_enabled
    svt_aom_wb_write_bit(&wb, 0);        // delta_q_present
    svt_aom_wb_write_literal(&wb, 0, 6); // loop_filter_level[0]
    svt_aom_wb_write_literal(&wb, 0, 6); // loop_filter_level[1]
    svt_aom_wb_write_literal(&wb, 0, 3); // loop_filter_sharpness
    svt_aom_wb_write_bit(&wb, 0);        // mode_ref_delta_enabled
    svt_aom_wb_write_bit(&wb, 0);        // tx_mode_select = 0 (LARGEST)
    svt_aom_wb_write_bit(&wb, 1);        // reduced_tx_set
    const uint32_t n = svt_aom_wb_bytes_written(&wb);
    memcpy(dst, scratch, n);
    return n;
}

// The 88-bit inter header walk (single reference, single 1x1-SB tile).
static uint32_t f1_inter_header(uint8_t* dst, int primaryRef, int refreshMask, int lastSlot,
                                int refreshBackward, int allowHp, int txModeSelect) {
    uint8_t scratch[32];
    memset(scratch, 0, sizeof(scratch));
    AomWriteBitBuffer wb = {scratch, 0};
    svt_aom_wb_write_bit(&wb, 0);        // show_existing_frame
    svt_aom_wb_write_literal(&wb, 1, 2); // frame_type INTER_FRAME
    svt_aom_wb_write_bit(&wb, 1);        // show_frame
    svt_aom_wb_write_bit(&wb, 0);        // error_resilient_mode
    svt_aom_wb_write_bit(&wb, 0);        // disable_cdf_update
    svt_aom_wb_write_bit(&wb, 0);        // allow_screen_content_tools
    svt_aom_wb_write_bit(&wb, 0);        // frame_size_override_flag
    svt_aom_wb_write_literal(&wb, primaryRef, 3);  // primary_ref_frame
    svt_aom_wb_write_literal(&wb, refreshMask, 8); // refresh_frame_mask
    for (int i = 0; i < 7; ++i)          // ref_frame_idx LAST..ALTREF
        svt_aom_wb_write_literal(&wb, lastSlot, 3);
    svt_aom_wb_write_bit(&wb, 0);        // render_and_frame_size_different (superres off)
    svt_aom_wb_write_bit(&wb, allowHp);  // allow_high_precision_mv
    svt_aom_wb_write_bit(&wb, 0);        // interpolation_filter == SWITCHABLE? 0
    svt_aom_wb_write_literal(&wb, 0, 2); // EIGHTTAP_REGULAR
    svt_aom_wb_write_bit(&wb, 0);        // is_motion_mode_switchable
    svt_aom_wb_write_bit(&wb, refreshBackward ? 0 : 1);  // refresh_frame_context
    svt_aom_wb_write_bit(&wb, 1);        // uniform_tile_spacing_flag
    svt_aom_wb_write_literal(&wb, 100, 8);  // base_q_idx
    svt_aom_wb_write_bit(&wb, 0);        // delta_q Y dc
    svt_aom_wb_write_bit(&wb, 0);        // delta_q U dc
    svt_aom_wb_write_bit(&wb, 0);        // delta_q U ac
    svt_aom_wb_write_bit(&wb, 0);        // using_qmatrix
    svt_aom_wb_write_bit(&wb, 0);        // segmentation_enabled
    svt_aom_wb_write_bit(&wb, 0);        // delta_q_present
    svt_aom_wb_write_literal(&wb, 0, 6); // loop_filter_level[0]
    svt_aom_wb_write_literal(&wb, 0, 6); // loop_filter_level[1]
    svt_aom_wb_write_literal(&wb, 0, 3); // loop_filter_sharpness
    svt_aom_wb_write_bit(&wb, 0);        // mode_ref_delta_enabled
    svt_aom_wb_write_bit(&wb, txModeSelect);  // tx_mode_select
    svt_aom_wb_write_bit(&wb, 0);        // use_hybrid_pred (reference_mode SINGLE)
    svt_aom_wb_write_bit(&wb, 1);        // reduced_tx_set
    for (int i = 0; i < 7; ++i)          // global_motion LAST..ALTREF identity bits
        svt_aom_wb_write_bit(&wb, 0);
    const uint32_t n = svt_aom_wb_bytes_written(&wb);
    memcpy(dst, scratch, n);
    return n;
}

static void emit_hex(const char* tag, const uint8_t* bytes, uint32_t n) {
    printf("%s %u", tag, n);
    for (uint32_t i = 0; i < n; ++i) printf(" %02x", bytes[i]);
    printf("\n");
}

int main(void) {
    uint8_t sps[64];
    memset(sps, 0, sizeof(sps));
    const uint32_t spsSize = f1_write_sps(sps);
    emit_hex("sps", sps, spsSize);

    uint8_t khdrF0[32], khdr[32], ihdr[32];
    memset(khdrF0, 0, sizeof(khdrF0));
    const uint32_t kf0 = f1_key_header(khdrF0, 0);
    emit_hex("khdr_f0", khdrF0, kf0);
    memset(khdr, 0, sizeof(khdr));
    const uint32_t kh = f1_key_header(khdr, 1);
    emit_hex("khdr", khdr, kh);

    // Artifact-A cross-check header: primary_ref 7, refresh 0x01, LAST slot 0,
    // refresh_frame_context DISABLED, allow_hp 1, tx_mode_select 1.
    memset(ihdr, 0, sizeof(ihdr));
    emit_hex("ihdr_a", ihdr, f1_inter_header(ihdr, 7, 0x01, 0, 0, 1, 1));

    // F1 P frames: primary_ref 0, refresh masks 0x02 / 0x04 / 0x01,
    // LAST slot 0 / 1 / 2, refresh_frame_context BACKWARD, allow_hp 1,
    // tx_mode_select 1. Masks/LAST slots follow the LD-CQP toggle model.
    uint8_t lay0 = 0;
    uint8_t dpb[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t masks[4] = {0xFF, 0x02, 0x04, 0x01};
    const uint8_t lasts[4] = {0, 0, 1, 2};
    for (int f = 0; f < 4; ++f) {
        int refreshMask, last, primary, isRef, rl0, rl1, frameType, sliceType;
        if (f == 0) {
            refreshMask = 0xFF;
            last = 0;
            primary = 7;
            isRef = 1;
            rl0 = 0;
            rl1 = 0;
            frameType = 0;  // KEY_FRAME
            sliceType = 0;  // I_SLICE
            lay0 = 0;       // set_key_frame_rps resets the toggles
            (void)masks; (void)lasts;
            for (int s = 0; s < 8; ++s) dpb[s] = 0;
        } else {
            last = lay0;
            lay0 = (uint8_t)((lay0 + 1) % 3);
            refreshMask = 1 << lay0;
            primary = 0;    // P_SLICE ref_index = 0 with frame_end_cdf_update_mode 1
            isRef = 1;      // hierarchical_levels 0
            rl0 = 1;        // base/non_base_ref_list0_count = 1, ref_list0 pruned
            rl1 = 0;        // ref_list1_count = 0
            frameType = 1;  // INTER_FRAME
            sliceType = 1;  // P_SLICE
            for (int s = 0; s < 8; ++s)
                if (refreshMask & (1 << s)) dpb[s] = (uint8_t)f;
        }
        printf("rps %d %d %d %d %d %d %d %d %d %d %d %d", f, frameType, sliceType,
               refreshMask, isRef, rl0, rl1, 1 /*show_frame*/, 0 /*has_show_existing*/,
               0 /*show_existing_frame*/, primary, 1 /*refresh_frame_context BACKWARD*/);
        for (int i = 0; i < 7; ++i) printf(" %d", last);
        printf("\n");
        if (f > 0) {
            memset(ihdr, 0, sizeof(ihdr));
            const uint32_t n = f1_inter_header(ihdr, primary, refreshMask, last, 1, 1, 1);
            printf("ihdr %d %u", f, n);
            for (uint32_t i = 0; i < n; ++i) printf(" %02x", ihdr[i]);
            printf("\n");
        }
    }
    return 0;
}
