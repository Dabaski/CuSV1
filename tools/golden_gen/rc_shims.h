// rc_shims.h - plumbing-only shims for the RC golden generator (main_rc.c +
// svt_rc_gen.c). Same discipline as shims.h: typedefs, enum/macro
// resolutions and MINIMAL carrier structs carrying exactly the fields the
// extracted SVT functions reference. NO ARITHMETIC lives here - every
// computation under test is extracted verbatim into svt_rc_gen.c.
//
// Provenance: every shim cites its SVT header. The carrier structs mirror
// the consumed fields of RATE_CONTROL (rc_process.h:108-202), StatStruct
// (definitions.h:2155-2162), GF_GROUP_STATS (pass2_strategy.h:26-33),
// FrameInfo, EncodeContext / RateControlCfg (enc_ctx.h),
// SequenceControlSet / PictureParentControlSet / PictureControlSet /
// static_config / frm_hdr (sequence_control_set.h, pcs.h,
// EbSvtAv1Enc.h:783).
#ifndef RC_SHIMS_H
#define RC_SHIMS_H

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

// definitions.h:26-34: the inline shim family (the shims.h precedent -
// `static INLINE` extracts need the expansion; inlining is a hint only).
#ifdef _WIN32
#define inline __inline
#endif
#define INLINE inline

// ---------------------------------------------------------------------------
// Macros (verbatim values, cited headers)
// ---------------------------------------------------------------------------
#define AOMMIN(x, y) (((x) < (y)) ? (x) : (y))
#define AOMMAX(x, y) (((x) > (y)) ? (x) : (y))
#define MIN(x, y) ((x) < (y) ? (x) : (y))
#define MAX(x, y) ((x) > (y) ? (x) : (y))
// utility.h:101
#define CLIP3(min_val, max_val, a) \
    (((a) < (min_val)) ? (min_val) : (((a) > (max_val)) ? (max_val) : (a)))
// definitions.h:457
#define ROUND_POWER_OF_TWO(value, n) (((value) + (((1 << (n)) >> 1))) >> (n))
// definitions.h:1641-1643
#define MINQ 0
#define MAXQ 255
#define QINDEX_RANGE 256
// rc_process.h:28 (BPER_MB_NORMBITS: "Bits Per MB ... Multiplied by 512")
#define BPER_MB_NORMBITS 9

// ---------------------------------------------------------------------------
// Enums (verbatim shapes, cited headers)
// ---------------------------------------------------------------------------
// EbSvtAv1Formats.h:101-107 (the shims.h precedent: full enum so the
// switch default stays dead).
typedef enum EbBitDepth {
    EB_EIGHT_BIT = 8,
    EB_TEN_BIT = 10,
    EB_TWELVE_BIT = 12
} EbBitDepth;

// blockd.h (definitions.h:1585-1591).
typedef enum FrameType {
    KEY_FRAME = 0,
    INTER_FRAME = 1,
    INTRA_ONLY_FRAME = 2,
    S_FRAME = 3,
    FRAME_TYPES,
} FrameType;

// definitions.h:1808-1818.
typedef enum ResolutionRange {
    INPUT_SIZE_240p_RANGE = 0,
    INPUT_SIZE_360p_RANGE = 1,
    INPUT_SIZE_480p_RANGE = 2,
    INPUT_SIZE_720p_RANGE = 3,
    INPUT_SIZE_1080p_RANGE = 4,
    INPUT_SIZE_4K_RANGE = 5,
    INPUT_SIZE_8K_RANGE = 6,
    INPUT_SIZE_COUNT = 7
} ResolutionRange;

// EbSvtAv1Enc.h:180-189.
typedef enum SvtAv1FrameUpdateType {
    SVT_AV1_KF_UPDATE,
    SVT_AV1_LF_UPDATE,
    SVT_AV1_GF_UPDATE,
    SVT_AV1_ARF_UPDATE,
    SVT_AV1_OVERLAY_UPDATE,
    SVT_AV1_INTNL_OVERLAY_UPDATE,
    SVT_AV1_INTNL_ARF_UPDATE,
    SVT_AV1_FRAME_UPDATE_TYPES
} SvtAv1FrameUpdateType;

// sequence_control_set.h:25-30.
typedef enum EncPass {
    ENC_SINGLE_PASS,
    ENC_FIRST_PASS,
    ENC_SECOND_PASS,
    MAX_ENCODE_PASS = 2,
} EncPass;

// pass2_strategy.c:309-312 RC_FACTOR_* and rc_process.c R0_MIN_DIVISOR /
// RTC_KF_LAMBDA_BOOST are EXTRACTED VERBATIM into svt_rc_gen.c (not
// hand-typed here).

// ---------------------------------------------------------------------------
// Static tables: dc_qlookup_QTX / ac_qlookup_QTX, the two svt_aom_*_quant_qtx
// functions and av1_lambda_mode_decision8_bit_sad are EXTRACTED VERBATIM into
// svt_rc_gen.c (single-TU discipline: main_rc.c includes svt_rc_gen.c, so no
// cross-TU declarations exist here).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Minimal carrier structs - the consumed-field walls. Plumbing only.
// ---------------------------------------------------------------------------

// StatStruct (definitions.h:2155-2162): the fields the RC extracts consume.
typedef struct StatStruct {
    uint64_t poc;
    uint64_t total_num_bits;
    uint8_t qindex;
    uint8_t worst_qindex;
    uint8_t temporal_layer_index;
} StatStruct;

// GF_GROUP_STATS (pass2_strategy.h:26-33).
typedef struct GF_GROUP_STATS {
    double gf_group_err;
    StatStruct gf_stat_struct;
    double gf_group_raw_error;
    double gf_group_skip_pct;
    double gf_group_inactive_zone_rows;
} GF_GROUP_STATS;

// FrameInfo (enc_ctx.h): the mb_rows field calculate_active_worst_quality
// reads.
typedef struct FrameInfo {
    int mb_rows;
} FrameInfo;

// RATE_CONTROL (rc_process.h:108-202): the consumed-fields mirror
// (best/worst for compute_qdelta_by_rate + get_twopass_worst_quality; the
// group/buffer state for calculate_active_worst_quality).
typedef struct RATE_CONTROL {
    int baseline_gf_interval;
    int64_t vbr_bits_off_target;
    int worst_quality;
    int best_quality;
    int active_worst_quality;
    int64_t gf_group_bits;
} RATE_CONTROL;

// RateControlCfg (enc_ctx.h): the fields the extracts read.
typedef struct RateControlCfg {
    int mode;  // aom_rc_mode
    int under_shoot_pct;
    int over_shoot_pct;
    int worst_allowed_q;
    int best_allowed_q;
} RateControlCfg;

// EncodeContext (enc_ctx.h): rc + frame_info + rc_cfg.
typedef struct EncodeContext {
    RATE_CONTROL rc;
    FrameInfo frame_info;
    RateControlCfg rc_cfg;
} EncodeContext;

// static_config (EbSvtAv1Enc.h): the fields the extracts read
// (lambda_scale_factors :783).
typedef struct SvtdStaticCfg {
    int rtc;
    int lambda_scale_factors[SVT_AV1_FRAME_UPDATE_TYPES];
    int64_t target_bit_rate;
    int gop_constraint_rc;
    EncPass pass;
    int min_qp_allowed;
    int max_qp_allowed;
} SvtdStaticCfg;

// TWO_PASS (pass2_strategy.h): the passes field calculate_active_worst_quality
// reads (scs->twopass.passes).
typedef struct SvtdTwoPass {
    int passes;
} TWO_PASS;

// SequenceControlSet (sequence_control_set.h): the consumed walls.
typedef struct SequenceControlSet {
    EncodeContext* enc_ctx;
    SvtdStaticCfg static_config;
    int stats_based_sb_lambda_modulation;
    int encoder_bit_depth;
    int first_pass_downsample;
    int max_input_luma_width;
    int max_input_luma_height;
    TWO_PASS twopass;
} SequenceControlSet;

// frm_hdr wall (pcs.h / the AV1 frame header): the fields update_lambda and
// the lambda family read.
typedef struct SvtdFrmHdr {
    FrameType frame_type;
    struct {
        int base_q_idx;
    } quantization_params;
    struct {
        int delta_q_present;
    } delta_q_params;
} SvtdFrmHdr;

// PictureParentControlSet (pcs.h): the consumed walls.
typedef struct PictureParentControlSet {
    SequenceControlSet* scs;
    SvtdFrmHdr frm_hdr;
    uint8_t temporal_layer_index;
    uint8_t hierarchical_levels;
    int r0_delta_qp_md;
    SvtAv1FrameUpdateType update_type;
} PictureParentControlSet;

// PictureControlSet (pcs.h): ppcs + scs.
typedef struct PictureControlSet {
    PictureParentControlSet* ppcs;
    SequenceControlSet* scs;
} PictureControlSet;

#endif  // RC_SHIMS_H
