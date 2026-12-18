// tools/golden_gen/p4lvl_shims.h
// Minimal carriers for the verbatim P4-2 level-derivation extracts in
// svt_p4lvl_gen.c (entropy_coding.c does_level_match +
// set_bitstream_level_tier). Every field name is the reference's:
//   SequenceControlSet.static_config.level            (EbSvtAv1EncConfiguration)
//   SequenceControlSet.seq_header.max_frame_width/height, operating_point[i].seq_tier
//   SequenceControlSet.frame_rate                     (double; resource_coordination_process.c:808)
//   SequenceControlSet.level[i]                       (BitstreamLevel)
// MAX_NUM_OPERATING_POINTS = MAX_NUM_TEMPORAL_LAYERS (8) * MAX_NUM_SPATIAL_LAYERS (4)
// = 32 (definitions.h:1453-1455). No arithmetic lives here.
#ifndef SVTD_P4LVL_SHIMS_H
#define SVTD_P4LVL_SHIMS_H

#include <stdint.h>

#ifndef INLINE
#define INLINE inline
#endif

#define MAX_NUM_TEMPORAL_LAYERS 8
#define MAX_NUM_SPATIAL_LAYERS 4
#define MAX_NUM_OPERATING_POINTS (MAX_NUM_TEMPORAL_LAYERS * MAX_NUM_SPATIAL_LAYERS)

// sequence_control_set.h:32-35 (verbatim shape).
typedef struct BitstreamLevel {
    uint8_t major;
    uint8_t minor;
} BitstreamLevel;

// av1_structs.h:150-155 (the consumed SeqHeader fields only).
typedef struct SvtdP4LvlSeqHeader {
    int32_t max_frame_width;
    int32_t max_frame_height;
    struct {
        int32_t seq_tier;
    } operating_point[MAX_NUM_OPERATING_POINTS];
} SvtdP4LvlSeqHeader;

// sequence_control_set.h:63-75 (the consumed SequenceControlSet fields only).
typedef struct SequenceControlSet {
    struct {
        int32_t level;
    } static_config;
    BitstreamLevel level[MAX_NUM_OPERATING_POINTS];
    SvtdP4LvlSeqHeader seq_header;
    double frame_rate;
} SequenceControlSet;

#endif  // SVTD_P4LVL_SHIMS_H
