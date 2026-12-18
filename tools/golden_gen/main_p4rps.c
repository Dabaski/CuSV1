// tools/golden_gen/main_p4rps.c
// G-P4RPS: the P4-6 F0 (4-frame all-intra) RPS + header oracle.
// stdout = expected_p4rps.txt; replayed by
//   - src/l6_pipeline/tests/test_p4_6_rps.cpp against pipeline::pd::generateRpsInfo
//     (the rps rows), and
//   - src/l8_bitstream/tests/test_p4_1_header_config.cpp (the sps/fhdr rows)
//     against bitstream::writeSequenceHeaderObu / writeFrameHeaderObu.
//
// The rps rows are a PURE ORACLE from the pinned reference RPS table, not a
// compiled-SVT run (named fallback in the P4-6 slice): av1_generate_rps_info
// (third_party/SVT-AV1/Source/Lib/Codec/pd_process.c:1913-1957) sets
//   - pcs->is_ref = false for scs->allintra (:1924-1926);
//   - pcs->av1_ref_signal.refresh_frame_mask = 0xFF for I_SLICE (:1933);
//   - for frame_type == KEY_FRAME: set_key_frame_rps (:1482-1494: lay0/1
//     toggles reset, ref-mgmt state reset, show_frame = true,
//     has_show_existing = false) and set_ref_list_counts (:1940;
//     pd_helpers.cpp setRefListCounts: I_SLICE -> ref_list0/1_count = 0),
//     then early return (:1946-1953) before any ref_dpb_index assignment
//     (the Av1RpsNode arrays stay zero-initialised).
// All-intra frames are IDR (pd_process.c:5434-5437 sets idr_flag for every
// picture when allintra), so the frame type is KEY_FRAME (pd_process.c:5696);
// pic_manager_process.c:866/871 and resource_coordination_process.c:411
// keep primary_ref_frame = PRIMARY_REF_NONE (7) for keyframes.
//
// The sps/fhdr rows are the independent generic header walk already landed
// for P4-1 in composition.c (svtd_p4_*), run on the F0 StreamConfig: 64x64
// 4:2:0 q100, 30 fps, level derived 2.0, still_picture = 0 (multi-frame).
#include "composition.c"

int main(void) {
    // F0 StreamConfig: 64x64 4:2:0 q100 30fps still_picture=0 (multi-frame).
    SvtdP4Cell c;
    memset(&c, 0, sizeof(c));
    c.max_w = 64; c.max_h = 64;
    c.frame_w = 64; c.frame_h = 64;
    c.render_w = 64; c.render_h = 64;
    c.enable_superres = 0; c.superres_denom = 8;
    c.still_picture = 0; c.mono = 0;
    c.qidx = 100; c.frame_count = 4;
    c.seq_level_idx = 0; c.seq_tier = 0;
    static uint8_t sps[64];
    memset(sps, 0, sizeof(sps));
    const uint32_t spsSize = svtd_p4_write_sps(sps, &c);
    printf("sps %u", spsSize);
    for (uint32_t i = 0; i < spsSize; ++i) printf(" %02x", sps[i]);
    printf("\n");
    uint8_t scratch[32];
    memset(scratch, 0, sizeof(scratch));
    AomWriteBitBuffer probe = {scratch, 0};
    svtd_p4_frame_header(&probe, &c);
    const uint32_t fhdrSize = svt_aom_wb_bytes_written(&probe);
    printf("fhdr %u", fhdrSize);
    for (uint32_t i = 0; i < fhdrSize; ++i) printf(" %02x", scratch[i]);
    printf("\n");
    for (int f = 0; f < 4; ++f) {
        printf("rps %d %d %d %d %d %d %d %d %d %d %d", f, 0 /*KEY_FRAME*/, 0 /*I_SLICE*/,
               255 /*refresh_frame_mask*/, 0 /*is_ref*/, 0 /*ref_list0_count*/,
               0 /*ref_list1_count*/, 1 /*show_frame*/, 0 /*has_show_existing*/,
               0 /*show_existing_frame*/, 7 /*PRIMARY_REF_NONE*/);
        for (int i = 0; i < 7; ++i) printf(" %d", 0);  // ref_dpb_index[LAST..ALTREF]
        printf("\n");
    }
    return 0;
}
