// tools/golden_gen/main_p4lvl.c
// G-P4LVL: the P4-2 level-derivation oracle. #includes svt_p4lvl_gen.c (the
// verbatim SVT entropy_coding.c does_level_match + set_bitstream_level_tier
// extracts); stdout = expected_p4lvl.txt, replayed against the l7_entropy port
// by src/l7_entropy/tests/test_p4_2_level.cpp and against the l8 generic
// writer's SPS level bits by src/l8_bitstream/tests/test_p4_2_level.cpp.
//
// Row shape: <id> <maxW> <maxH> <fps> <explicitLevel> <major> <minor> <tier> <op>
//   explicitLevel is the reference static_config.level encoding (0 = derive,
//   20..63 = major*10+minor); fps is scs->frame_rate; major/minor/tier are
//   level[0]/operating_point[0].seq_tier; op is the count of the 32 operating
//   points that received the identical {level, tier} (32 = the reference loop
//   wrote all MAX_NUM_OPERATING_POINTS; a negative count would mean drift).
//
// Deliberately a separate oracle (expected_p4lvl.txt): the existing
// expected_p4hdr.txt stays 12 rows and the main GATE stays 442 lines.
#include <stdio.h>
#include <string.h>

#include "svt_p4lvl_gen.c"

typedef struct Row {
    const char* id;
    int w;
    int h;
    double fps;
    int level;
} Row;

static const Row kRows[] = {
    // Auto derivation: the ordered does_level_match chain (2.0 .. 6.2).
    {"auto_64x64_30", 64, 64, 30.0, 0},
    {"auto_512x288_30_edge_2_0", 512, 288, 30.0, 0},
    {"auto_512x288_30p001_over_fps_2_1", 512, 288, 30.001, 0},
    {"auto_512x289_30_over_pels_2_1", 512, 289, 30.0, 0},
    {"auto_513x288_30_over_pels_2_1", 513, 288, 30.0, 0},
    {"auto_704x396_30_2_1", 704, 396, 30.0, 0},
    {"auto_704x397_30_3_0", 704, 397, 30.0, 0},
    {"auto_1088x612_30_3_0", 1088, 612, 30.0, 0},
    {"auto_1088x613_30_3_1", 1088, 613, 30.0, 0},
    {"auto_1376x774_30_3_1", 1376, 774, 30.0, 0},
    {"auto_1377x774_30_4_0", 1377, 774, 30.0, 0},
    {"auto_1280x720_30_3_1", 1280, 720, 30.0, 0},
    {"auto_1280x720_60_4_0", 1280, 720, 60.0, 0},
    {"auto_1280x720_153_4_0", 1280, 720, 153.0, 0},
    {"auto_1280x720_154_5_0", 1280, 720, 154.0, 0},
    {"auto_1920x1080_30_4_0", 1920, 1080, 30.0, 0},
    {"auto_1920x1080_60_4_1", 1920, 1080, 60.0, 0},
    {"auto_1920x1080_68_4_1", 1920, 1080, 68.0, 0},
    {"auto_1920x1080_69_5_0", 1920, 1080, 69.0, 0},
    {"auto_2048x1152_30_4_0", 2048, 1152, 30.0, 0},
    {"auto_2049x1152_30_5_0", 2049, 1152, 30.0, 0},
    {"auto_2048x1153_30_5_0", 2048, 1153, 30.0, 0},
    {"auto_3072x768_30_4_0", 3072, 768, 30.0, 0},
    {"auto_6144x384_30_4_0_dim_mult_edge", 6144, 384, 30.0, 0},
    {"auto_6145x300_30_5_0_over_dim_mult", 6145, 300, 30.0, 0},
    {"auto_4096x2176_30_5_0", 4096, 2176, 30.0, 0},
    {"auto_4096x2176_60_5_1", 4096, 2176, 60.0, 0},
    {"auto_4096x2176_120_5_2", 4096, 2176, 120.0, 0},
    {"auto_4096x2177_30_6_0", 4096, 2177, 30.0, 0},
    {"auto_8192x1088_30_5_0_dim_mult_edge", 8192, 1088, 30.0, 0},
    {"auto_8193x1087_30_6_0_over_dim_mult", 8193, 1087, 30.0, 0},
    {"auto_8192x4352_30_6_0", 8192, 4352, 30.0, 0},
    {"auto_8192x4352_60_6_1", 8192, 4352, 60.0, 0},
    {"auto_8192x4352_120_6_2", 8192, 4352, 120.0, 0},
    {"auto_8192x4352_121_default_9_3", 8192, 4352, 121.0, 0},
    {"auto_64x64_1080_2_0", 64, 64, 1080.0, 0},
    {"auto_64x64_1081_2_1", 64, 64, 1081.0, 0},
    {"auto_6144x3456_30_6_0", 6144, 3456, 30.0, 0},
    {"auto_6150x3456_30_6_0", 6150, 3456, 30.0, 0},
    // Explicit static_config.level override (wins over dims/fps).
    {"explicit_64x64_lvl20", 64, 64, 30.0, 20},
    {"explicit_1280x720_lvl20", 1280, 720, 30.0, 20},
    {"explicit_1280x720_lvl23", 1280, 720, 30.0, 23},
    {"explicit_1280x720_lvl30", 1280, 720, 30.0, 30},
    {"explicit_1280x720_lvl33", 1280, 720, 30.0, 33},
    {"explicit_1280x720_lvl40", 1280, 720, 30.0, 40},
    {"explicit_1280x720_lvl41", 1280, 720, 30.0, 41},
    {"explicit_1280x720_lvl43", 1280, 720, 30.0, 43},
    {"explicit_1280x720_lvl50", 1280, 720, 30.0, 50},
    {"explicit_1280x720_lvl53", 1280, 720, 30.0, 53},
    {"explicit_1280x720_lvl60", 1280, 720, 30.0, 60},
    {"explicit_1280x720_lvl62", 1280, 720, 30.0, 62},
    {"explicit_1280x720_lvl63", 1280, 720, 30.0, 63},
};

int main(void) {
    const int n = (int)(sizeof(kRows) / sizeof(kRows[0]));
    for (int r = 0; r < n; ++r) {
        const Row* row = &kRows[r];
        SequenceControlSet scs;
        memset(&scs, 0, sizeof(scs));
        scs.static_config.level = row->level;
        scs.seq_header.max_frame_width = row->w;
        scs.seq_header.max_frame_height = row->h;
        scs.frame_rate = row->fps;
        set_bitstream_level_tier(&scs);
        const int major = scs.level[0].major;
        const int minor = scs.level[0].minor;
        const int tier = scs.seq_header.operating_point[0].seq_tier;
        int op = 0;
        int homogeneous = 1;
        for (int i = 0; i < MAX_NUM_OPERATING_POINTS; ++i) {
            if (scs.level[i].major == scs.level[0].major && scs.level[i].minor == scs.level[0].minor &&
                scs.seq_header.operating_point[i].seq_tier == tier) {
                ++op;
            } else {
                homogeneous = 0;
            }
        }
        if (!homogeneous) op = -op;
        printf("%s %d %d %.6g %d %d %d %d %d\n", row->id, row->w, row->h, row->fps, row->level, major,
               minor, tier, op);
    }
    return 0;
}
