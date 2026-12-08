// l15_rc - the rate-control arithmetic surface (A9, RC2).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/rc_vbr_cbr.c,
// rc_rtc_cbr.c, rc_crf_cqp.c, rc_aq.c (the four portable arithmetic files;
// rc_process.c / rc_results.c / rc_tasks.c are the named pipeline park).
// STRUCT-PARKING (the RE8A DeblockContext precedent): every wall
// (RATE_CONTROL / RateControlCfg / Picture(Parent)ControlSet /
// SequenceControlSet / EncodeContext / EbReferenceObject) is threaded as a
// carrier struct or a parameter; bodies are ported verbatim with the
// reference operation order preserved (these bodies are double arithmetic -
// pin INTEGER-valued outputs exactly, compare doubles with the epsilon
// stated in tests/test_rc_arith.cpp).
// The minq/quant tables come from the LANDED rc_tables.h registry
// (findTable); the small consumed tables and rc_process.c dependency
// helpers are carried here with their reference spans cited - not
// duplicated from rc_tables.h.
// PARKED (named): see the per-span parks in rc_arith.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace l15_rc {

// aom_rc_mode (encoder.h:32-36): AOM_VBR = 0, AOM_CBR = 1, AOM_Q = 2.
constexpr int kRcVbr = 0;
constexpr int kRcCbr = 1;
constexpr int kRcQ = 2;

// rc_process.h:59-62.
constexpr int kBoostGfHighTplLa = 2400;
constexpr int kBoostGfLowTplLa = 300;
constexpr int kBoostKfHigh = 5000;
constexpr int kBoostKfLow = 400;

// MAX_HIERARCHICAL_LEVEL (EbSvtAv1Enc.h:34) / MAX_TEMPORAL_LAYERS
// (definitions.h:2030) / MAX_MINIGOP_SIZE (definitions.h:2031) - declared
// before the carriers that size arrays by them.
constexpr int kMaxHierarchicalLevel = 6;
constexpr int kMaxTemporalLayers = 6;
constexpr int kMaxMinigopSize = 1 << (kMaxTemporalLayers - 1);

// MAX_ARF_LAYERS (rc_process.h:35) - hoisted above RATE_CONTROL, which
// sizes active_best_quality by it (the A9D postencode pyramid).
constexpr int kMaxArfLayers = 6;

// RATE_CONTROL carrier (rc_process.h:108-202): mirrors of the consumed
// fields only; grows with the slices that consume them.
struct RcControl {
    int kfBoost;   // rc->kf_boost
    int gfuBoost;  // rc->gfu_boost

    // the buffer model (all int64 in the reference)
    std::int64_t startingBufferLevel;   // rc->starting_buffer_level
    std::int64_t optimalBufferLevel;    // rc->optimal_buffer_level
    std::int64_t maximumBufferSize;     // rc->maximum_buffer_size
    std::int64_t bufferLevel;           // rc->buffer_level
    std::int64_t bitsOffTarget;         // rc->bits_off_target
    int avgFrameBandwidth;              // rc->avg_frame_bandwidth
    int maxFrameBandwidth;              // rc->max_frame_bandwidth
    int framesSinceKey;                 // rc->frames_since_key

    // the quality window and per-frame q history (RC2c Wave B)
    int worstQuality;             // rc->worst_quality
    int bestQuality;              // rc->best_quality
    int activeWorstQuality;       // rc->active_worst_quality
    int avgFrameQindex[2];        // rc->avg_frame_qindex[FRAME_TYPES] (0=KEY, 1=INTER)
    int lastQ[2];                 // rc->last_q[FRAME_TYPES] (0=KEY, 1=INTER)
    int q1Frame;                  // rc->q_1_frame
    int prevAvgFrameBandwidth;    // rc->prev_avg_frame_bandwidth
    std::uint32_t prevAvgBaseMeDist;  // rc->prev_avg_base_me_dist
    std::uint32_t curAvgBaseMeDist;   // rc->cur_avg_base_me_dist
    double rateCorrectionFactors[kMaxTemporalLayers + 1];  // rc->rate_correction_factors
    int baselineGfInterval;       // rc->baseline_gf_interval
    int framesToKey;              // rc->frames_to_key
    int constrainedGfGroup;       // rc->constrained_gf_group
    int thisKeyFrameForced;       // rc->this_key_frame_forced
    int resizeState;              // rc->resize_state (RESIZE_STATE)
    int resizeAvgQp;              // rc->resize_avg_qp
    int resizeCount;              // rc->resize_count
    int resizeBufferUnderflow;    // rc->resize_buffer_underflow

    // the Wave D3 rate-factor updater / postencode state
    int arfQ;                     // rc->arf_q (A9E: the pick-q family write)
    int q2Frame;                  // rc->q_2_frame
    int rc1Frame;                 // rc->rc_1_frame
    int rc2Frame;                 // rc->rc_2_frame
    int lastBoostedQindex;        // rc->last_boosted_qindex
    int percentRefreshAdjustment; // rc->percent_refresh_adjustment
    double rateRatioQdeltaAdjustment;  // rc->rate_ratio_qdelta_adjustment

    // the RTC-CBR virtual mini-GoP state (RC2c Wave C)
    int avgFrameLowMotion;        // rc->avg_frame_low_motion
    double targetSizeFactors[kMaxTemporalLayers + 1];  // rc->target_size_factors
    double rcfValues[1 + kMaxMinigopSize];             // rc->rcf_values
    double rcfKalmanP[1 + kMaxMinigopSize];            // rc->rcf_kalman_P
    double rcfKalmanR[1 + kMaxMinigopSize];            // rc->rcf_kalman_R
    int miniQopSize;              // rc->mini_qop_size
    int rcMiniGopPos;             // rc->rc_mini_gop_pos
    int rcNumLayers;              // rc->rc_num_layers
    int minRefBaseQIdx;           // rc->min_ref_base_q_idx
    int rollingTargetBits;        // rc->rolling_target_bits
    int rollingActualBits;        // rc->rolling_actual_bits
    std::int64_t totalActualBits;  // rc->total_actual_bits
    std::int64_t totalTargetBits;  // rc->total_target_bits
    int framesSinceCdfUpdate;     // rc->frames_since_cdf_update

    // the A9R calculate_active_worst_quality consumes
    // (pass2_strategy.c:392-455; rc_process.h:124, :167).
    std::int64_t gfGroupBits;       // rc->gf_group_bits
    std::int64_t vbrBitsOffTarget;  // rc->vbr_bits_off_target

    // the A9D pass-init walls (pass2_strategy.c:971-1058).
    std::int64_t vbrBitsOffTargetFast;  // rc->vbr_bits_off_target_fast
    int rateErrorEstimate;              // rc->rate_error_estimate

    // the A9D twopass-postencode wall (pass2_strategy.c:1063-1269): the
    // active-best-quality pyramid + MINQ_ADJ_LIMIT (rc_process.h:22).
    int activeBestQuality[kMaxArfLayers + 1];  // rc->active_best_quality

    // the A9D rc_init_frame_stats rate-averaging period
    // (rc->rate_average_periodin_frames, uint64 in the reference).
    std::uint64_t rateAveragePeriod;
};

// RateControlCfg carrier (the enc_ctx->rc_cfg mirrors the bodies consume;
// the reference struct lives in enc_ctx.h - fields threaded per use).
struct RcConfig {
    int mode;  // aom_rc_mode (encoder.h:32-36): 0=VBR 1=CBR 2=Q
    int underShootPct;
    int overShootPct;
    int maxInterBitratePct;
    int maxIntraBitratePct;
    std::int64_t startingBufferLevelMs;
    std::int64_t optimalBufferLevelMs;
    std::int64_t maximumBufferSizeMs;
    int minQpAllowed;  // static_config.min_qp_allowed (0..63)
    int maxQpAllowed;  // static_config.max_qp_allowed (0..63)
    int worstAllowedQ;  // rc_cfg->worst_allowed_q
    int bestAllowedQ;   // rc_cfg->best_allowed_q
    int minCr;          // rc_cfg->min_cr (the compression-ratio floor, percent)
};

// TplControls (pcs.h:459-486): the fields the tpl-group pieces consume and
// write. The enum values are the reference's own ordinals: DC_PRED = 0,
// PAETH_PRED = 12 (definitions.h:1295-1302, the RE4 errata pin);
// DEFAULT_SHAPE = 0 / N2_SHAPE = 1 / N4_SHAPE = 2 (definitions.h:2046-2048);
// EIGHTH_PEL = 0 / QUARTER_PEL = 1 / HALF_PEL = 2 / FULL_PEL = 3
// (definitions.h:847). Hoisted above PcsCarrier (A9E: the pcs's own
// tpl_ctrls read surface joined it).
struct TplControlsCarrier {
    int enable;                 // uint8
    int computeRate;            // uint8
    int enableTplQps;           // uint8
    int disableIntraPredNref;   // uint8
    int intraModeEnd;           // PredictionMode
    int pfShape;                // TxCoeffShape
    int useSadInSrcSearch;      // uint8
    int reducedTplGroup;        // int8 (-1 sentinel)
    double r0AdjustFactor;      // double
    int dispenserSearchLevel;   // uint8
    int subsampleTx;            // uint8
    int synthBlkSize;           // uint8
    int subpelDepth;            // SUBPEL_FORCE_STOP
    int subpelDiagRefinement;   // uint8
};

// PictureParentControlSet mirrors the one-pass target arithmetic consumes.
struct PcsCarrier {
    int frameType;  // frm_hdr.frame_type (FrameType, definitions.h:1585-1591)
    bool showableFrame;  // frm_hdr.showable_frame
    std::int64_t pictureNumber;  // picture_number
    int thisFrameTarget;         // this_frame_target
    int baseFrameTarget;         // base_frame_target
    int updateType;  // update_type (SvtAv1FrameUpdateType, EbSvtAv1Enc.h:181-190)

    // the RC2c Wave B fields
    int temporalLayerIndex;      // temporal_layer_index
    int hierarchicalLevels;      // hierarchical_levels (indexes kMaxDeltaPerLayer)
    int frameOffset;             // frame_offset
    bool sceneChangeFlag;        // scene_change_flag
    bool scClass1;               // sc_class1
    bool isOverlay;              // is_overlay
    bool rcResetFlag;            // rc_reset_flag
    int renderWidth;             // render_width
    int renderHeight;            // render_height
    int frameWidth;              // av1_cm->frm_size.frame_width
    int frameHeight;             // av1_cm->frm_size.frame_height
    int encoderBitDepth;         // scs->static_config.encoder_bit_depth (threaded
                                 // here because get_bits_per_mb / adjust_q_cbr
                                 // read it through ppcs->scs)

    // the RC2c Wave C fields (the ref-object / slice walls threaded)
    int sliceType;               // ppcs->slice_type (SliceType, definitions.h:1874-1878)
    int ref0BaseQIdx;            // pcs->ref_base_q_idx[REF_LIST_0][0]
    int ref1BaseQIdx;            // pcs->ref_base_q_idx[REF_LIST_1][0]
    int refList0CountTry;        // ppcs->ref_list0_count_try (A9E)
    int refList1CountTry;        // ppcs->ref_list1_count_try
    int ref0SliceType;           // pcs->ref_slice_type[REF_LIST_0][0]
    int ref0TmpLayer;            // get_ref_obj(pcs, REF_LIST_0, 0)->tmp_layer_idx

    // the RC2c Wave C2 fields (the driver-family walls threaded)
    std::int64_t targetBitRate;      // ppcs->target_bit_rate
    int numMbs;                      // scs->frame_info->num_mbs
    int vbrmaxSection;               // scs->twopass_cfg.vbrmax_section
    bool seqParamChanged;            // ppcs->seq_param_changed
    bool bitrateChanged;             // ppcs->bitrate_changed
    bool frameRateChanged;           // ppcs->frame_rate_changed
    int frameRateNumerator;          // static_config.frame_rate_numerator
    int frameRateDenominator;        // static_config.frame_rate_denominator
    int projectedFrameSize;          // ppcs->projected_frame_size
    std::uint64_t pcsTotalRate;      // ppcs->pcs_total_rate
    int loopCount;                   // ppcs->loop_count
    std::uint64_t totalNumBits;      // ppcs->total_num_bits
    int avgCntZeromv;                // ppcs->child_pcs->avg_cnt_zeromv
    int baseQIdx;                    // frm_hdr.quantization_params.base_q_idx
                                     // (definitions.h:1604-1606, the AV1 spec
                                     // quantization_params struct)

    // the RC2 Wave D2 walls (recode_loop_update_q's consumes)
    int superresUpscaledWidth;       // av1_cm->frm_size.superres_upscaled_width
    int seqProfile;                  // scs->seq_header.seq_profile (EbAv1SeqProfile)
    int maxFrameSize;                // ppcs->max_frame_size (the Q-mode bounds)

    // the A9R update_lambda consumes (rc_process.c:398-441): the frm_hdr
    // delta-q gate and the r0-delta-qp-md flag ride the ppcs wall.
    bool deltaQPresent;              // ppcs->frm_hdr.delta_q_params.delta_q_present
    bool r0DeltaQpMd;                // ppcs->r0_delta_qp_md

    // the A9R calculate_gf_stats consumes (pass2_strategy.c:341-390).
    int gfInterval;                  // pcs->gf_interval
    bool idrFlag;                    // pcs->idr_flag

    // the A9D kf-rate-assignment walls (pass2_strategy.c:594-742).
    bool endOfSequenceRegion;        // pcs->end_of_sequence_region
    int framesInSw;                  // pcs->frames_in_sw

    // the A9D is_new_gf_group / process_first_pass_stats walls
    // (pass2_strategy.c:761-845).
    int isNewGfGroup;                // pcs->is_new_gf_group
    bool gfUpdateDue;                // pcs->gf_update_due

    // the A9E adjust-org / get-q walls.
    int transitionPresent;           // ppcs->transition_present
    bool isRef;                      // ppcs->is_ref

    // the A9E crf_qindex_calc wall.
    bool isHighestLayer;             // ppcs->is_highest_layer
    bool r0Qps;                      // ppcs->r0_qps
    std::uint32_t tplGroupSize;      // ppcs->tpl_group_size
    std::uint32_t usedTplFrameNum;   // ppcs->used_tpl_frame_num
    int refIntraPercentage;          // pcs->ref_intra_percentage

    // the A9D twopass-postencode wall (pass2_strategy.c:1063-1269).
    int layerDepth;                  // ppcs->layer_depth

    // the A9E pick-q bounds (the top/bottom indices the pickers write).
    int topIndex;                    // ppcs->top_index
    int bottomIndex;                 // ppcs->bottom_index

    // the A9D rc-process walls (rc_process.c:568-605).
    bool disableCdfUpdate;           // frm_hdr.disable_cdf_update
    int overshootSeen;               // ppcs->overshoot_seen
    int undershootSeen;              // ppcs->undershoot_seen

    // the A9E pick-q family walls: the TPL r0 state (the
    // process_tpl_stats / crf_qindex_calc mutations) and the pcs's own
    // tpl_ctrls read surface.
    double r0;                       // ppcs->r0
    TplControlsCarrier tplCtrls;     // ppcs->tpl_ctrls (the read fields)

    // the A9E restore/store-param walls (rc_vbr_cbr.c:689-778).
    std::uint64_t statsInOffset;     // ppcs->stats_in_offset
    std::uint64_t statsInEndOffset;  // ppcs->stats_in_end_offset
    std::int64_t lastIdrPicture;     // ppcs->last_idr_picture
    std::uint64_t decodeOrder;       // ppcs->decode_order

    // the A9E capped_crf_reencode wall.
    int qHigh;                       // ppcs->q_high

    // the A9E sb_setup_lambda wall.
    bool blkLambdaTuning;            // ppcs->blk_lambda_tuning
};

// ASSIGN_MINQ_TABLE (rc_tables.h:36-39, the CONFIG_ENABLE_HIGH_BIT_DEPTH=0
// branch): bit_depth is consumed and ignored - the 8-bit table is always
// selected. baseName is the table stem (e.g. "kf_low_motion_minq_cqp");
// returns the 256-entry QINDEX_RANGE table from the landed registry.
const std::int32_t* minqTable(const char* baseName, int bitDepth);

// get_active_quality (rc_vbr_cbr.c:31-45): verbatim.
int getActiveQuality(int q, int boost, int low, int high, const std::int32_t* lowMotionMinq,
                     const std::int32_t* highMotionMinq);

// get_kf_active_quality_tpl (rc_vbr_cbr.c:47-54): verbatim.
int getKfActiveQualityTpl(const RcControl& rc, int q, int bitDepth);

// get_gf_active_quality_tpl_la (rc_vbr_cbr.c:56-63): verbatim.
int getGfActiveQualityTplLa(const RcControl& rc, int q, int bitDepth);

// get_gf_high_motion_quality (rc_vbr_cbr.c:65-69): verbatim.
int getGfHighMotionQuality(int q, int bitDepth);

// ---- R2: the one-pass CBR target-size family ----

// rc_process.h:28.
constexpr int kFrameOverheadBits = 200;

// av1_calc_pframe_target_size_one_pass_cbr (rc_vbr_cbr.c:71-95): verbatim;
// the ppcs->scs->enc_ctx walk collapses to (rc, rcCfg).
int calcPframeTargetSizeOnePassCbr(const RcControl& rc, const RcConfig& rcCfg);

// svt_aom_reset_update_frame_target (rc_vbr_cbr.c:97-104): verbatim.
void resetUpdateFrameTarget(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs);

// av1_rc_clamp_iframe_target_size (rc_vbr_cbr.c:518-531): verbatim.
int rcClampIframeTargetSize(const RcControl& rc, const RcConfig& rcCfg, int target);

// av1_calc_iframe_target_size_one_pass_cbr (rc_vbr_cbr.c:534-551):
// verbatim; scs->new_framerate threaded as frameRate.
int calcIframeTargetSizeOnePassCbr(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& pcs,
                                   double frameRate);

// set_rc_buffer_sizes (rc_vbr_cbr.c:591-603): verbatim;
// scs->static_config.target_bit_rate threaded as bandwidth.
void setRcBufferSizes(RcControl& rc, const RcConfig& rcCfg, std::int64_t bandwidth);

// update_buffer_level (rc_vbr_cbr.c:1475-1490): verbatim.
void updateBufferLevel(RcControl& rc, const PcsCarrier& ppcs, int encodedFrameSize);

// ---- RC2c Wave A (D-series): the quant-index arithmetic every RC body
// consumes, carried from rc_process.c / inv_transforms.c / md_process.c with
// their reference spans cited ----

// EbBitDepth (EbSvtAv1Formats.h:101-107): EB_EIGHT_BIT = 8, EB_TEN_BIT = 10,
// EB_TWELVE_BIT = 12. The 10/12-bit table branches are the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 park (assert + return -1, release -1).
constexpr int kEbEightBit = 8;
constexpr int kEbTenBit = 10;
constexpr int kEbTwelveBit = 12;

// FrameType (definitions.h:1575-1583).
constexpr int kKeyFrame = 0;
constexpr int kInterFrame = 1;
constexpr int kIntraOnlyFrame = 2;
constexpr int kSFrame = 3;

// rate_factor_level (rc_process.h:38-46).
constexpr int kInterNormal = 0;
constexpr int kInterLow = 1;
constexpr int kInterHigh = 2;
constexpr int kGfArfLow = 3;
constexpr int kGfArfStd = 4;
constexpr int kKfStd = 5;

// SvtAv1FrameUpdateType (EbSvtAv1Enc.h:181-190).
constexpr int kSvtAv1KfUpdate = 0;
constexpr int kSvtAv1LfUpdate = 1;
constexpr int kSvtAv1GfUpdate = 2;
constexpr int kSvtAv1ArfUpdate = 3;
constexpr int kSvtAv1IntnlArfUpdate = 6;

// ResolutionRange (definitions.h:1808-1818).
constexpr int kInputSize720pRange = 3;
constexpr int kInputSize480pRange = 2;
constexpr int kInputSize4KRange = 5;

// EncMode (EbSvtAv1Enc.h:44-61): the band boundaries the tpl level pair
// consumes (ENC_MR is the research mode).
constexpr int kEncMr = -1;
constexpr int kEncM2 = 2;
constexpr int kEncM5 = 5;
constexpr int kEncM7 = 7;
constexpr int kEncM8 = 8;
constexpr int kEncM13 = 13;

// SliceType (definitions.h:1874-1878).
constexpr int kBslice = 0;
constexpr int kIslice = 1;

// definitions.h:1641-1643, :1646.
constexpr int kMinQ = 0;
constexpr int kMaxQ = 255;
constexpr int kQindexRange = 256;
constexpr int kMaxQpValue = 63;

// rc_process.h:26, :33, :35, :36, :51, :52, :54, :56, :57.
constexpr int kBperMbNormbits = 9;
constexpr int kStaticKfGroupThresh = 99;
constexpr int kMaxGfInterval = 32;
constexpr int kCriticalBufferLevel = 15;
constexpr int kOptimalBufferLevel = 70;
constexpr double kMaxGfuBoostFactor = 10.0;
constexpr double kMinBpbFactor = 0.005;
constexpr double kMaxBpbFactor = 50.0;

// quantizer_to_qindex (md_process.c:20-23).
extern const std::uint8_t kQuantizerToQindex[64];

// percents (md_process.c:25-27; FIXED_QP_OFFSET_COUNT = 6, md_process.h:1320).
extern const int kPercents[2][6];

// max_delta_per_layer (rc_vbr_cbr.c:165-166).
extern const int kMaxDeltaPerLayer[kMaxHierarchicalLevel][kMaxTemporalLayers];

// The 8-bit quantizer lookup tables (inv_transforms.c:3412-3427 and
// :3357-3372). The 10/12-bit rows are the CONFIG_ENABLE_HIGH_BIT_DEPTH=0
// park; l3_transforms carries its own file-static copy for the transform
// layer (not linkable, not duplicated here by name - this module owns ONE
// registry copy).
extern const std::int16_t kDcQLookupQtx[kQindexRange];
extern const std::int16_t kAcQLookupQtx[kQindexRange];

// svt_aom_dc_quant_qtx (inv_transforms.c:3467-3482): verbatim.
std::int16_t dcQuantQtx(int qindex, int delta, int bitDepth);

// svt_aom_ac_quant_qtx (inv_transforms.c:3484-3499): verbatim.
std::int16_t acQuantQtx(int qindex, int delta, int bitDepth);

// svt_av1_convert_qindex_to_q (rc_process.c:185-198): verbatim.
double convertQindexToQ(int qindex, int bitDepth);

// svt_av1_compute_qdelta (rc_process.c:200-222): verbatim.
int computeQdelta(double qstart, double qtarget, int bitDepth);

// svt_av1_rc_bits_per_mb (rc_process.c:254-267): verbatim.
int rcBitsPerMb(int frameType, int qindex, double correctionFactor, int bitDepth, int isScreenContent);

// find_qindex_by_rate (rc_process.c:269-287): static in the reference;
// exported for testability (the DF1 signedCharClamp precedent).
int findQindexByRate(int desiredBitsPerMb, int bitDepth, int frameType, int isScreenContent, int bestQindex,
                     int worstQindex);

// svt_av1_compute_qdelta_by_rate (rc_process.c:289-300): verbatim; the
// RATE_CONTROL* consumes best/worst_quality only - threaded as the pair.
int computeQdeltaByRate(int bestQuality, int worstQuality, int frameType, int qindex, double rateTargetRatio,
                        int bitDepth, int isScreenContent);

// svt_av1_rate_factor_deltas (rc_process.c:302-309) and
// svt_av1_rate_factor_levels (:311-319), indexed by rate_factor_level and
// SvtAv1FrameUpdateType respectively.
extern const double kRateFactorDeltas[6];
extern const int kRateFactorLevelsMap[7];

// svt_av1_get_q_index_from_qstep_ratio (rc_process.c:321-341): verbatim.
int getQIndexFromQstepRatio(int leafQindex, double qstepRatio, int bitDepth);

// svt_av1_get_cqp_kf_boost_from_r0 (rc_process.c:229-243): verbatim;
// input_resolution threaded (ResolutionRange).
int getCqpKfBoostFromR0(double r0, int framesToKey, int inputResolution);

// svt_av1_get_gfu_boost_from_r0_lap (rc_process.c:245-252): verbatim.
int getGfuBoostFromR0Lap(double minFactor, double maxFactor, double r0, int framesToKey);

// svt_av1_calculate_boost_bits (rc_process.c:641-667): verbatim.
int calculateBoostBits(int frameCount, int boost, std::int64_t totalGroupBits);

// layer_fraction (pass2_strategy.c:238): the ARF-layer weight table
// {1.0, 0.80, 0.7, 0.60, 0.60, 1.0, 1.0}.
extern const double kLayerFraction[kMaxArfLayers + 1];

// SvtAv1FrameUpdateType (EbSvtAv1Enc.h:181-190): the two overlay arms the
// allocator zeroes.
constexpr int kSvtAv1IntnlOverlayUpdate = 4;
constexpr int kSvtAv1OverlayUpdate = 5;

// GfGroupMemberView: the gf_group[idx] member surface the allocator
// reads (update_type, layer_depth) and writes (base_frame_target).
// A9E: stat_struct.total_num_bits joins it (the same_pred distribution's
// read), the stat_struct's other fields stay parked.
struct GfGroupMemberView {
    int updateType;       // gf_group[idx]->update_type
    int layerDepth;       // gf_group[idx]->layer_depth
    int baseFrameTarget;  // gf_group[idx]->base_frame_target (OUT)
    std::uint64_t totalNumBits;  // gf_group[idx]->stat_struct.total_num_bits
};

// allocate_gf_group_bits (pass2_strategy.c:240-307): verbatim; the pcs wall
// threads (gf_interval drives the loops, hierarchical_levels is
// max_arf_layer); the gf_interval PARAMETER (the reference's own argument)
// only feeds the baseline < gf_interval>>1 doubling gate. gfGroup needs
// >= pcs.gfInterval entries.
void allocateGfGroupBits(const PcsCarrier& pcs, RcControl& rc, GfGroupMemberView* gfGroup,
                         std::int64_t gfGroupBits, int gfArfBits, int gfInterval, bool keyFrame, bool useArf);

// av1_gop_bit_allocation (pass2_strategy.c:457-463): the composition - the
// landed calculateBoostBits over rc->baseline_gf_interval / rc->gfu_boost,
// then allocate_gf_group_bits.
void av1GopBitAllocation(const PcsCarrier& pcs, RcControl& rc, GfGroupMemberView* gfGroup, int gfInterval,
                         bool isKeyFrame, bool useArf, std::int64_t gfGroupBits);

// ---- A9E: the pass2_strategy.c tails ----

// EncPass (sequence_control_set.h:26-30): ENC_SINGLE_PASS = 0,
// ENC_FIRST_PASS = 1, ENC_SECOND_PASS = 2.
constexpr int kEncSinglePass = 0;
constexpr int kEncFirstPass = 1;
constexpr int kEncSecondPass = 2;

// av1_gop_bit_allocation_same_pred (pass2_strategy.c:226-237): verbatim;
// the I_SLICE start index (frame_index) skips member 0.
void av1GopBitAllocationSamePred(const PcsCarrier& pcs, GfGroupMemberView* gfGroup, std::int64_t gfGroupBits,
                                 double gfGroupErr);

// ---- A9R (the remaining pure arithmetic): rc_process.c rd-multiplier
// family ----

// def_inter_rd_multiplier (rc_process.c:346-348): static in the reference;
// exported for testability (the DF1 signedCharClamp precedent).
double defInterRdMultiplier(int qindex);

// def_arf_rd_multiplier (rc_process.c:353-355): static in the reference.
double defArfRdMultiplier(int qindex);

// def_kf_rd_multiplier (rc_process.c:360-362): static in the reference.
double defKfRdMultiplier(int qindex);

// svt_aom_compute_rd_mult_based_on_qindex (rc_process.c:364-392): verbatim;
// the 10/12-bit branches ride on the dcQuantQtx HBD park (see its note).
int computeRdMultBasedOnQindex(int bitDepth, int updateType, int qindex);

// rd_frame_type_factor (rc_process.c:394-395), row [0] = 8-bit, row [1] =
// the 10/12-bit rows.
extern const int kRdFrameTypeFactor[2][7];

// RTC_KF_LAMBDA_BOOST (rc_process.c:396).
constexpr int kRtcKfLambdaBoost = 100;

// update_lambda (rc_process.c:398-441): static in the reference; exported
// for testability. The pcs walls thread: the ppcs frame fields ride on
// PcsCarrier (frameType, temporalLayerIndex, hierarchicalLevels, baseQIdx,
// deltaQPresent, r0DeltaQpMd); the scs->static_config.rtc /
// stats_based_sb_lambda_modulation gates thread as booleans.
std::uint32_t updateLambda(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                           std::int64_t rdmult, bool rtc, bool statsBasedSbLambdaModulation);

// svt_aom_compute_rd_mult (rc_process.c:446-451): verbatim; the walls thread
// as for updateLambda (the reference reads pcs->ppcs->update_type off the
// carrier).
std::uint32_t computeRdMult(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                            bool rtc, bool statsBasedSbLambdaModulation);

// svt_aom_compute_fast_lambda (rc_process.c:453-464): verbatim; the
// CONFIG_ENABLE_HIGH_BIT_DEPTH branch is the named park (the 10/12-bit SAD
// tables are dead in the pinned RTC 8-bit build), so every depth reads
// kLambdaModeDecision8BitSad.
std::uint32_t computeFastLambda(const PcsCarrier& pcs, std::uint8_t qIndex, std::uint8_t meQIndex, int bitDepth,
                                bool rtc, bool statsBasedSbLambdaModulation);

// svt_aom_lambda_assign (rc_process.c:466-496): verbatim; lambdaScaleFactor
// threads static_config.lambda_scale_factors[update_type] (the enc_settings
// default is 128 per entry); multiply_lambda is dead in the 8-bit build
// ((void)'d in the reference). For bit depths 10/12 the assert-removed else
// leaves the caller's values in place and only the scale shift applies.
void lambdaAssign(const PcsCarrier& pcs, std::uint32_t& fastLambda, std::uint32_t& fullLambda, int bitDepth,
                  std::uint8_t qpIndex, bool multiplyLambda, std::uint64_t lambdaScaleFactor, bool rtc,
                  bool statsBasedSbLambdaModulation);

// ---- A9R: initial_rc_process.c ----

// svt_aom_get_tpl_group_level (initial_rc_process.c:190-202): verbatim.
std::uint8_t getTplGroupLevel(std::uint8_t tpl, std::int8_t encMode);

// get_tpl_params_level (initial_rc_process.c:307-317): static in the
// reference; exported for testability (the DF1 signedCharClamp precedent).
std::uint8_t getTplParamsLevel(std::int8_t encMode);

// initial_rc_process.c:631-633.
constexpr int kHigh8x8DistVarTh = 50000;
constexpr int kMinAvgMeDist = 1000;
constexpr int kVbrCodedErrorFactor = 30;

// StatStruct (definitions.h:2155-2162).
struct StatStructCarrier {
    std::uint64_t poc;
    std::uint64_t totalNumBits;
    std::uint8_t qindex;
    std::uint8_t worstQindex;
    std::uint8_t temporalLayerIndex;
};

// FIRSTPASS_STATS (firstpass.h:29-55): the fields the two-pass arithmetic
// consumes (the StatStruct rides inside, definitions.h StatStruct).
struct FirstpassStatsCarrier {
    double frame;
    double codedError;
    double duration;
    double count;
    StatStructCarrier statStruct;
};

// set_1pvbr_param's consumed walls threaded (initial_rc_process.c:638-666):
// the pcs fields it reads, the pcs->stat_struct mirror it copies BEFORE the
// entry rewrite, and the ONE stats_in_start[picture_number] entry it
// rewrites (the carrier owns it as `entry` - a self-referential pointer
// would dangle across the struct's copy). The
// svt_block_on_mutex/svt_release_mutex pair (:639, :667) is the named park.
struct P1vbrCarrier {
    int sliceType;                    // pcs->slice_type
    std::uint64_t pictureNumber;      // pcs->picture_number
    std::uint16_t b64TotalCount;      // pcs->b64_total_count
    const std::uint32_t* rcMeDistortion;      // pcs->rc_me_distortion
    const std::uint32_t* me8x8CostVariance;   // pcs->me_8x8_cost_variance
    int inputResolution;              // scs->input_resolution (ResolutionRange)
    StatStructCarrier statStruct;     // pcs->stat_struct (the mirror)
    FirstpassStatsCarrier entry;      // stats_in_start[picture_number]
};

// set_1pvbr_param (initial_rc_process.c:638-666): verbatim.
void set1pVbrParam(P1vbrCarrier& pcs);

// ---- A9R: pass2_strategy.c (the two-pass stats arithmetic) ----

// calculate_modified_err (pass2_strategy.c:23-31): verbatim; the
// twopass->stats_buf_ctx->total_stats NULL gate threads as hasTotalStats
// (the body reads this_frame->stat_struct.total_num_bits only).
double calculateModifiedErr(bool hasTotalStats, std::uint64_t thisFrameTotalNumBits);

// subtract_stats (pass2_strategy.c:47-53): verbatim.
void subtractStats(FirstpassStatsCarrier& section, const FirstpassStatsCarrier& frame);

// q_pow_term (pass2_strategy.c:60) + ERR_DIVISOR (:61).
extern const double kQpowTerm[(kQindexRange >> 5) + 1];
extern const double kErrDivisor;

// calc_correction_factor (pass2_strategy.c:63-70): static in the reference;
// exported for testability (the DF1 precedent). The assert(error_term >= 0)
// gate is removed under NDEBUG - negative inputs are the named NDEBUG park.
double calcCorrectionFactor(double errPerMb, int q);

// qbpm_enumerator (pass2_strategy.c:72-74): static in the reference.
int qbpmEnumerator(int rateErrTol);

// find_qindex_by_rate_with_correction (pass2_strategy.c:78-99): static in
// the reference; exported for testability (the DF1 precedent). The
// assert(best <= worst) gate is removed under NDEBUG.
int findQindexByRateWithCorrection(int desiredBitsPerMb, int bitDepth, double errorPerMb,
                                   double groupWeightFactor, int rateErrTol, int bestQindex,
                                   int worstQindex);

// GF_GROUP_STATS (pass2_strategy.h:26-33).
struct GfGroupStatsCarrier {
    double gfGroupErr;
    StatStructCarrier gfStatStruct;
    double gfGroupRawError;
    double gfGroupSkipPct;
    double gfGroupInactiveZoneRows;
};

// The TWO_PASS stats walk (firstpass.h:80-118): the FIRSTPASS_STATS read
// window (twopass->stats_in .. stats_buf_ctx->stats_in_end) threaded as a
// base pointer + count + walk position (input_stats pass2_strategy.c:37-45
// and reset_fpf_position :33-35 ride it), grown with the A9D group-bit
// state fields.
struct TwoPassCarrier {
    const FirstpassStatsCarrier* statsIn;  // twopass->stats_in (walk base)
    int statsInCount;                      // stats_in_end - stats_in_start
    int statsInPos;                        // the walk position
    bool hasTotalStats;                    // stats_buf_ctx->total_stats != NULL
    std::int64_t bitsLeft;                 // twopass->bits_left
    std::int64_t kfGroupBits;              // twopass->kf_group_bits
    std::int64_t kfGroupErrorLeft;         // twopass->kf_group_error_left
    double modifiedErrorMin;               // twopass->modified_error_min
    double modifiedErrorMax;               // twopass->modified_error_max
    double modifiedErrorLeft;              // twopass->modified_error_left
    int kfZeroMotionPct;                   // twopass->kf_zeromotion_pct
    int extendMinq;                        // twopass->extend_minq
    int extendMaxq;                        // twopass->extend_maxq
    int extendMinqFast;                    // twopass->extend_minq_fast
};

// lap_rc_init (pass2_strategy.c:512-555): verbatim; the walls thread (the
// two_pass_cfg vbrmin/vbrmax sections, the static_config target_bit_rate +
// the scs new_framerate). The `stats_in <= stats_in_end` guard is preserved
// (stats_in_end is the exclusive one-past pointer): the body runs one final
// time before input_stats EOFs, so num_stats = window length + 1 and the
// arg frame's coded_error joins the sum. MUTATES the carrier's
// modifiedErrorMin/Max/Left and bitsLeft; the walk position rewinds.
void lapRcInit(TwoPassCarrier& twopass, FirstpassStatsCarrier thisFrame, std::int64_t vbrminSection,
               std::int64_t vbrmaxSection, std::int64_t targetBitRate, double newFramerate);

// lap_rc_group_error_calc (pass2_strategy.c:562-581): verbatim; the walk cap
// is rc->frames_to_key. Returns modified_error_total; the position rewinds.
double lapRcGroupErrorCalc(TwoPassCarrier& twopass, FirstpassStatsCarrier thisFrame, int framesToKey);

// forward declaration: the full carrier is declared with the postencode
// family below (the reference's rate_control_param_ptr wall).
struct RcIntervalParamCarrier;

// set_kf_interval_variables (pass2_strategy.c:594-627): verbatim; the walls
// thread (lap_rc, pcs->end_of_sequence_region, static_config.
// intra_period_length, the rate_control_param_ptr->end_of_seq_seen on the
// RcIntervalParamCarrier). kfGroupErr may be NULL (the reference's own
// guard). The <= end quirk applies (see lapRcInit).
void setKfIntervalVariables(TwoPassCarrier& twopass, FirstpassStatsCarrier& thisFrame, double* kfGroupErr,
                            int numFramesToDetectScenecut, bool lapRc, bool endOfSequenceRegion,
                            int intraPeriodLength, RcControl& rc, RcIntervalParamCarrier& rcParam);

// get_kf_group_bits (pass2_strategy.c:629-642): verbatim; the walls thread
// (lap_rc, pcs->frames_in_sw, intra_period_length,
// pcs->end_of_sequence_region).
std::int64_t getKfGroupBits(bool lapRc, int framesInSw, int intraPeriodLength, bool endOfSequenceRegion,
                            const RcControl& rc, const TwoPassCarrier& twopass, double kfGroupErr);

// MAX_KF_BITS_INTERVAL_SINGLE_PASS (pass2_strategy.c:644).
constexpr int kMaxKfBitsIntervalSinglePass = 5;

// kf_group_rate_assingment (pass2_strategy.c:651-742): verbatim; the walls
// thread (lap_rc, intra_period_length, static_config target_bit_rate +
// new_framerate, the two_pass_cfg.vbrmax_section, twopass->passes, the
// pcs->rate_control_param_ptr on RcIntervalParamCarrier).
// The caller-advanced walk convention holds: (twopass->stats_in - 1) after
// the rewind reads the CALLER'S this_frame element (statsInPos >= 1).
void kfGroupRateAssignment(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier thisFrame, RcIntervalParamCarrier& rcParam, bool lapRc,
                           int intraPeriodLength, std::int64_t targetBitRate, double newFramerate,
                           int vbrmaxSection, std::uint8_t passes);

// DEFAULT_GRP_WEIGHT (pass2_strategy.c:744).
constexpr double kDefaultGrpWeight = 1.0;

// process_first_pass_stats (pass2_strategy.c:761-819): verbatim; the walls
// thread: the stats_buf_ctx pointers (total_stats / total_left_stats /
// stats_in_start, all nullable like the reference's own gates), the
// two_pass_cfg.vbrmin/vbrmax ride getSectionTargetBandwidth +
// getTwopassWorstQuality through the rc_cfg under/over_shoot_pct, scs->
// lap_rc + passes, scs->encoder_bit_depth, scs first_pass_downsample +
// max_input_luma_* (into the one-pass worst-quality call), rc_cfg->
// best_allowed_q. MUTATES the two left/total stats and the walk position.
void processFirstPassStats(const PcsCarrier& pcs, RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier& thisFrame, FirstpassStatsCarrier* totalStats,
                           FirstpassStatsCarrier* totalLeftStats, const FirstpassStatsCarrier* statsInStart,
                           bool lapRc, std::uint8_t passes, int encoderBitDepth, int underShootPct,
                           int overShootPct, bool firstPassDownsample, int maxInputLumaWidth,
                           int maxInputLumaHeight);

// GfGroupPocView: the gf_group[pic_i] member surface is_new_gf_group reads
// and writes (the NULL check threads as hasPcs; the is_incomp_mg_frame twin
// threads as incompMgFrame).
struct GfGroupPocView {
    bool hasPcs;               // gf_group[pic_i] != NULL
    std::uint64_t pictureNumber;  // gf_group[pic_i]->picture_number
    bool gfUpdateDue;          // read AND cleared
    bool incompMgFrame;        // svt_aom_is_incomp_mg_frame twin
};

// is_new_gf_group (pass2_strategy.c:823-845): verbatim; the pcs head wall
// threads (is_new_gf_group OUT, gf_update_due, gf_interval,
// picture_number); the head's own is_incomp_mg_frame twin is the
// incompMgFrame argument. The member loop bound is pcs.gfInterval (the
// reference's own); gfGroup needs >= gfInterval entries. MUTATES the
// members' gf_update_due.
void isNewGfGroup(PcsCarrier& pcs, GfGroupPocView* gfGroup, bool incompMgFrame);

// ---- A9E: the pass2_strategy.c compositions (after the pass2 carriers) ----

// gf_group_rate_assingment (pass2_strategy.c:475-510): the composition -
// the landed calculate_gf_stats + calculate_total_gf_group_bits +
// calculate_active_worst_quality, the kf_group_error_left decrement, the
// reset_fpf_position rewind (the walk position, folded) and the routing:
// passes == 2 && static_config.pass == ENC_SECOND_PASS (encSecondPass) ->
// av1_gop_bit_allocation_same_pred, else av1_gop_bit_allocation.
// gfStats/useAltRef are the composition's own locals, exported (the DF1
// static-export precedent).
void gfGroupRateAssignment(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                           FirstpassStatsCarrier thisFrame, GfGroupMemberView* gfGroup,
                           GfGroupStatsCarrier& gfStats, int& useAltRef, std::uint8_t passes,
                           bool encSecondPass, bool lapRc, int vbrmaxSection, int hierarchicalLevels,
                           int intraPeriodLength, int framesInSw, int ladMg, std::int64_t targetBitRate,
                           int mbRows, int encoderBitDepth, bool firstPassDownsample, int maxInputLumaWidth,
                           int maxInputLumaHeight, int underShootPct, int overShootPct, bool gopConstraintRc);

// ---- A9E S3: rc_process.c get_ref_intra/skip/hp_percentage (:65-142) ----

// The EbReferenceObject stat fields the three percentage walks read (the
// ref-object wall threaded as a view; slice_type is SliceType,
// definitions.h:1873-1878: B_SLICE = 0, I_SLICE = 1).
struct RefStatsView {
    int sliceType;                 // ref_obj->slice_type
    std::uint8_t intraCodedArea;   // ref_obj->intra_coded_area
    std::uint8_t skipCodedArea;    // ref_obj->skip_coded_area
    std::int8_t hpCodedArea;       // ref_obj->hp_coded_area
};

// get_ref_intra_percentage (rc_process.c:65-94): static in the reference;
// exported for testability (the DF1 precedent). The B_SLICE list-1 gate is
// slice_type == B_SLICE && ref_list1_count_try. The uint8 += truncation
// quirk is the reference's own (pinned by test). This resolves the A9D
// rc_init_frame_stats park note (:616-:618).
void getRefIntraPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                           const RefStatsView& refL1, std::uint8_t& intraPerc);

// get_ref_skip_percentage (rc_process.c:95-116): static in the reference.
void getRefSkipPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                          const RefStatsView& refL1, std::uint8_t& skipArea);

// get_ref_hp_percentage (rc_process.c:117-142): static in the reference.
void getRefHpPercentage(int sliceType, bool refList1CountTry, const RefStatsView& refL0,
                        const RefStatsView& refL1, std::int16_t& hpArea);

// ---- A9E S4: rc_vbr_cbr.c process_tpl_stats_frame_kf_gfu_boost
// (:611-648) + the rc_process.c weight tables (:39-47) ----

// svt_av1_tpl_hl_islice_div_factor / svt_av1_tpl_hl_base_frame_div_factor
// (rc_process.c:43-44), svt_av1_r0_weight (:46) and
// svt_av1_qp_scale_compress_weight (:47), the non-base qindex weights
// (:39-41) - the pick-q family's consumed tables, mechanically carried
// with a runtime diff-verify test against the reference text (the RC1
// pattern).
extern const double kTplHlIsliceDivFactor[kMaxTemporalLayers];
extern const double kTplHlBaseFrameDivFactor[kMaxTemporalLayers];
extern const double kR0Weight[3];
extern const double kQpScaleCompressWeight[4];
extern const int kNonBaseQindexWeightRef[kMaxTemporalLayers];
extern const int kNonBaseQindexWeightWq[kMaxTemporalLayers];

// MIN_BOOST_COMBINE_FACTOR (rc_vbr_cbr.c:605).
constexpr double kMinBoostCombineFactor = 4.0;

// VBR_PCT_ADJUSTMENT_LIMIT (rc_vbr_cbr.c:650).
constexpr int kVbrPctAdjustmentLimit = 50;

// vbr_rate_correction (rc_vbr_cbr.c:649-677): static in the reference;
// exported for testability. MUTATES thisFrameTarget and the
// rc->vbr_bits_off_target_fast pool (the fast redistribution drain).
// The twopass->stats_buf_ctx->total_stats->count wall threads as
// totalStatsCount (nullable -> 0, the reference's own ternary).
void vbrRateCorrection(RcControl& rc, const PcsCarrier& pcs, std::int64_t totalStatsCount,
                       int& thisFrameTarget);

// av1_set_target_rate (rc_vbr_cbr.c:678-688): verbatim; the composition -
// base_frame_target -> the correction -> this_frame_target.
void av1SetTargetRate(RcControl& rc, PcsCarrier& pcs, std::int64_t totalStatsCount);

// ---- A9E S6: rc_vbr_cbr.c restore/store params (:689-778) ----

// store_param (rc_vbr_cbr.c:766-778): verbatim; RcIntervalParamCarrier
// gains kfGroupBits/kfGroupErrorLeft (the interval-param context's own
// kf-group mirror).
void storeParam(const TwoPassCarrier& twopass, RcIntervalParamCarrier& rcParam);

// restore_two_pass_param (rc_vbr_cbr.c:689-724): verbatim. The stats-
// buffer walls thread (stats_in_start as statsInStart, total_stats as
// totalStats - nullable like the reference's accumulate walk; the
// accumulate gate last_frame_accumulated threads as the out-param). The
// walk rewire: stats_in = start + stats_in_offset and
// stats_buf_ctx->stats_in_end = start + stats_in_end_offset model as the
// base-relative window (statsIn = base + offset, count = end - offset,
// pos 0). The dec-order accumulate arm gates on enable_dec_order (1) &&
// lap_rc && temporal_layer_index == 0; the gop-constraint arm copies the
// extend fields + the seven rc counters.
void restoreTwoPassParam(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                         const FirstpassStatsCarrier* statsInStart, FirstpassStatsCarrier* totalStats,
                         std::int64_t& lastFrameAccumulated, RcIntervalParamCarrier& rcParam,
                         bool enableDecOrder, bool lapRc, bool gopConstraintRc);

// restore_param (rc_vbr_cbr.c:725-765): the composition - the rolling
// reset (gop_constraint_rc && first_poc == picture_number), the
// restore_two_pass_param call, the key_max derivation (the lap gate and
// the hierarchical-mismatch / end-of-sequence-region clamp against
// last_frame_diff), the frames_since_key / frames_to_key derivation and
// the lap kf_group_bits rescale (end_of_seq_seen set). The scs walls
// thread (scsHierarchicalLevels, intraPeriodLength, ladMg).
void restoreParam(PcsCarrier& pcs, RcControl& rc, TwoPassCarrier& twopass,
                  const FirstpassStatsCarrier* statsInStart, FirstpassStatsCarrier* totalStats,
                  std::int64_t& lastFrameAccumulated, RcIntervalParamCarrier& rcParam,
                  bool enableDecOrder, bool lapRc, bool gopConstraintRc, int scsHierarchicalLevels,
                  int intraPeriodLength, int ladMg);

// ---- A9E S7: rc_vbr_cbr.c calc_active_best_quality_no_stats_cbr
// (:807-894) + find_min_ref_base_q_idx (:1263-1281) ----

// A9E S12: the S12 driver consumes CrRefreshCarrier / MeStatCarrier -
// forward-declared here (the full carriers live with the AQ-series
// below).
struct CrRefreshCarrier;
struct MeStatCarrier;

// EbSvtAv1Enc.h REF_LIST_MAX_DEPTH = 4 (the ref-list arrays are
// [MAX_NUM_OF_REF_PIC_LIST][REF_LIST_MAX_DEPTH], pcs.h:176-180).
constexpr int kRefListMaxDepth = 4;

// CbrRefView: the EbReferenceObject fields the CBR best-quality walk and
// find_min_ref_base_q_idx consume (reference_object.h: ref_poc uint64,
// tmp_layer_idx uint8; slice_type is SliceType).
struct CbrRefView {
    int sliceType;         // ref_obj->slice_type
    std::uint8_t tmpLayerIdx;  // ref_obj->tmp_layer_idx
    std::int64_t refPoc;   // ref_obj->ref_poc
};

// find_min_ref_base_q_idx (rc_vbr_cbr.c:1263-1281): static in the
// reference; exported for testability. The list is threaded (the pcs->
// ref_slice_type[k][i] / ref_base_q_idx[k][i] / get_ref_obj(k, i)
// triple); pic_used = ref->tmp_layer_idx < pcs->temporal_layer_index;
// the all-skipped result is the reference's own -1.
int findMinRefBaseQIdx(const PcsCarrier& pcs, const CbrRefView* refObjs, const int* refSliceTypes,
                       const std::uint8_t* refBaseQIdx, int cnt);

// calc_active_best_quality_no_stats_cbr (rc_vbr_cbr.c:807-894): static in
// the reference; exported for testability. The one-pass CBR active-best
// walk: the KEY arm (kf_active_quality_tpl + the 352x288 small-format
// adjustment) and the INTER arm (the two ref-list best-q walk, the arf_q
// write, the rtc_minq table and the tmp-layer halving loop). The
// pcs->ref_base_q_idx[list][i] arrays thread as parameters.
int calcActiveBestQualityNoStatsCbr(const PcsCarrier& pcs, RcControl& rc, int activeWorstQuality, int width,
                                    int height, const CbrRefView* refList0, const std::uint8_t* ref0BaseQIdx,
                                    const CbrRefView* refList1, const std::uint8_t* ref1BaseQIdx, int bitDepth);

// ---- A9E S8: rc_vbr_cbr.c rc_pick_q_and_bounds_no_stats_cbr
// (:1002-1065) ----

// QFACTOR (rc_vbr_cbr.c:1000).
constexpr double kQfactor = 1.1;

// rc_pick_q_and_bounds_no_stats_cbr (:1002-1065): verbatim; the
// composition - calc_active_worst/best, the two clamps (top/bottom
// written to the carrier), the KEY top_index qdelta arm (the non-forced
// key with frame_offset != 0), the forced-key q = last_boosted_qindex
// arm, the regulate_q + the max-rate special case, the ARF arf_q write
// and the intra-refresh blend (ip in (-1, 256): the I_SLICE q1 halving
// at picture 0 / the tl-0 QFACTOR delta). The scs walls thread
// (intraPeriodLength); the width/height + bit depth read off the
// carrier.
int rcPickQAndBoundsNoStatsCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                               const CbrRefView* refList0, const std::uint8_t* ref0BaseQIdx,
                               const CbrRefView* refList1, const std::uint8_t* ref1BaseQIdx,
                               int frameUpdated, int intraPeriodLength);

// ---- A9E S9: rc_vbr_cbr.c av1_frame_type_qdelta_org (:1066-1080) +
// get_active_best_quality (:1081-1126) ----

// av1_frame_type_qdelta_org (:1066-1080): static in the reference;
// exported for testability. The rate_factor_levels lookup by update_type
// (kRateFactorLevelsMap), the GF_ARF_LOW layer-depth adjustment with the
// 1.0 floor, and the landed computeQdeltaByRate.
int av1FrameTypeQdeltaOrg(const PcsCarrier& ppcs, const RcControl& rc, int q, int bitDepth);

// get_active_best_quality (:1081-1126): static in the reference; the
// two-pass VBR active-best walk - the leaf/overlay arm (the inter_minq
// table), the GF/ARF arm (the gfu-boost tables + the 1.3 arf_boost_factor
// when the ref is intra and ref_pic_r0[0] - r0 >= 0.08) and the
// intrl-arf pyramid halvings. refSlice0 = pcs->ref_slice_type[0][0],
// ref0R0 = pcs->ref_pic_r0[0][0] (the ref walls threaded).
int getActiveBestQuality(const PcsCarrier& pcs, const RcControl& rc, int activeWorstQuality, double ref0R0,
                         double r0, int bitDepth);

// ---- A9E S10: rc_vbr_cbr.c adjust_active_best_and_worst_quality_org
// (:1127-1157) + get_q (:1158-1186) ----
// STATIC_KF_GROUP_THRESH (rc_process.h:33) is the landed
// kStaticKfGroupThresh (line 375).

// adjust_active_best_and_worst_quality_org (:1127-1157): static in the
// reference; the extend arms (the intra / gop-const-and-is_ref /
// short-clip / is_ref shapes take the FULL minq extension + half the
// maxq extension, the else the half minq + FULL maxq) gated on
// transition_present != 1, then the av1_frame_type_qdelta_org arm and
// the two clamps. The scs/static_config walls thread (isShortClip,
// gopConstraintRc); transition_present + is_ref ride the carrier.
void adjustActiveBestAndWorstQualityOrg(const PcsCarrier& pcs, RcControl& rc, const TwoPassCarrier& twopass,
                                        int* activeWorst, int* activeBest, int bitDepth, bool gopConstraintRc,
                                        bool isShortClip);

// get_q (:1158-1186): static in the reference; the zeromotion shortcut
// (KEY + kf_zeromotion_pct >= 99 + frames_to_key > 1 -> active_best)
// else the regulate_q path with the max-rate cap and the active_best
// floor.
int getQ(const PcsCarrier& pcs, const RcControl& rc, const TwoPassCarrier& twopass, const RcConfig& rcCfg,
         int activeWorstQuality, int activeBestQuality);

// ---- A9E S11: rc_vbr_cbr.c rc_pick_q_and_bounds (:1187-1262) ----

// rc_pick_q_and_bounds (:1187-1262): verbatim; the two-pass VBR picker -
// the base-layer r0-qstep arm (kR0Weight, kQpScaleCompressWeight, the
// landed getQIndexFromQstepRatio, the sc_class1 half, the arf_q write)
// or the non-base arm (the pyramid level's active_best_quality weights
// or the S9 getActiveBestQuality, then the gf/arf worst pull), the S10
// adjust-org + get_q composition and the max-rate worst rewrite. The
// scs walls thread (qpScaleCompressStrength, scsPasses); ref0R0 = the
// pcs->ref_pic_r0[0][0] wall for the S9 walk.
int rcPickQAndBounds(RcControl& rc, PcsCarrier& ppcs, const RcConfig& rcCfg, const TwoPassCarrier& twopass,
                     double ref0R0, int qpScaleCompressStrength, std::uint8_t scsPasses);

// ---- A9E S12: rc_vbr_cbr.c svt_av1_rc_calc_qindex_rate_control
// (:1282-1348) ----

// svt_av1_rc_calc_qindex_rate_control (:1282-1348): verbatim; the
// mode router (CBR -> the S8 picker, else the S11 picker), the two
// clamp_qindex passes, the ref-q bound arms (tl != 0: the two
// find_min_ref_base_q_idx mins with the gop-const limit 2 : 0; the CBR
// tl-0 arm with limit 4; the transition arm with the sb-me distortion
// content gate - limit 25 : 6 - and the list1 ref fold) and the CBR CR
// tail (cyclic_refresh_init + the landed setup + the cr-qdeltas). The
// ref walls thread (the two lists as CbrRefView + slice-type + base-q
// arrays, the list-0 sb_me_64x64_dist + r0, the pcs me_64x64_distortion,
// b64_total_count). The CR walls thread (superBlockSize, sbTotalCount,
// crSbEnd - the persistent cycling index); the VBR picker's twopass
// carrier threads for the S10 get_q walk.
int rcCalcQindexRateControl(RcControl& rc, RcConfig& rcCfg, PcsCarrier& pcs, const TwoPassCarrier& twopass,
                            CrRefreshCarrier& cr, const CbrRefView* refList0, const int* ref0SliceTypes,
                            const std::uint8_t* ref0BaseQIdx, const CbrRefView* refList1,
                            const int* ref1SliceTypes, const std::uint8_t* ref1BaseQIdx,
                            const std::uint64_t* ref0SbMeDist, const std::uint32_t* me64x64Distortion,
                            std::uint16_t b64TotalCount, double ref0R0, int intraPeriodLength,
                            int scsHierarchicalLevels, std::uint16_t sbTotalCount, std::uint32_t superBlockSize,
                            bool gopConstraintRc);

// ---- A9E S13: rc_crf_cqp.c svt_aom_crf_assign_max_rate (:44-156) ----

// CODED_FRAMES_STAT_QUEUE_MAX_DEPTH (rc_process.h:48).
constexpr int kCodedFramesStatQueueMaxDepth = 2000;

// coded_frames_stats_entry (encode_context.h): the consumed fields.
struct CodedFramesStatsEntryView {
    std::int64_t frameTotalBitActual;  // -1 = the empty sentinel
    std::uint64_t pictureNumber;
    bool endOfSequenceFlag;
};

// The coded_frames_stat_queue wall (encode_context.h): the
// frame_total_bit_actual slots the sliding-window walks consume. A9E
// S18: the full entry view joins (the picture_number / eos slots the
// stat-calc walk consumes); the flat view stays for the bits-only
// walkers.
struct CodedFramesQueueCarrier {
    std::int64_t* frameTotalBitActual;  // [kCodedFramesStatQueueMaxDepth]
    CodedFramesStatsEntryView* entries;  // [kCodedFramesStatQueueMaxDepth] (S18)
};

// svt_aom_crf_assign_max_rate (:44-156): static in the reference;
// exported for testability. The sliding-window walk (the wrap-mod
// start, the two-pass count clamp), the max_bits derivation (the
// mbr_over_shoot_pct bump), the I-frame / tl0 gf-group size arms (the
// landed calculateBoostBits + the kf/gfu low-thr bumps), the
// buffer-level adjustment arm (the OPTIMAL/CRITICAL bands) and the
// active_worst / max_frame_size / this_frame_target writes. The scs
// walls thread: maxBitRate, frameRate, mbrOverShootPct,
// intraPeriodLength, qp, scsPasses, totalStatsCount.
int crfAssignMaxRate(RcControl& rc, PcsCarrier& pcs, const CodedFramesQueueCarrier& queue, std::int64_t maxBitRate,
                     double frameRate, int mbrOverShootPct, int intraPeriodLength, int qp, int maxQpAllowed,
                     std::uint8_t scsPasses, double totalStatsCount);

// ---- A9E S14: rc_crf_cqp.c svt_av1_frame_type_qdelta (:157-167) +
// adjust_active_best_and_worst_quality (:168-192) ----

// svt_av1_frame_type_qdelta (:157-167): static in the reference;
// exported for testability. FINDING: the crf twin's GF_ARF_LOW arm
// hardcodes the reference's own (0 - 2) * 0.1 -> +0.2 (factor 1.7) -
// NOT the org twin's (layer_depth - 2) form.
int crfFrameTypeQdelta(const RcControl& rc, int rfLvl, int q, int bitDepth, int scContent);

// adjust_active_best_and_worst_quality (:168-192): static in the
// reference; the crf twin - the qdelta gated on !frame_is_intra_only
// (no extend arms, unlike the org twin), then the two clamps.
void crfAdjustActiveBestAndWorstQuality(const PcsCarrier& ppcs, RcControl& rc, int rfLevel, int* activeWorst,
                                        int* activeBest, int bitDepth);

// ---- A9E S15: rc_crf_cqp.c crf_qindex_calc (:193-370) ----

// KB (rc_crf_cqp.c:20).
constexpr int kCrfKb = 400;

// crf_qindex_calc (:193-370): static in the reference; exported for
// testability. The one-pass CRF qindex: the r0 scaling arms (the KEY
// islice-div arm with the used_tpl_frame_num * KB clamp; the qstep-gated
// base-frame arm), the gfu boost (the CONST_SQRT2 min_boost_factor
// quirk), the qstep arm (the r0 weight, the lad_mg bump, the compress
// clamp, the landed getQIndexFromQstepRatio) or the ref-based arm (the
// arf_q seed, the GF_ARF_LOW weight walk with the hl==5
// ref_intra_percentage bump), the tl arf_q floor, the S14 adjust and
// the top/bottom writes. The r0 walls thread (r0Qps, tplGroupSize,
// usedTplFrameNum, inputResolution, ladMg, refIntraPercentage, the two
// list-[0] base qs + tmp layers, qpScaleCompressStrength);
// is_highest_layer rides the carrier.
int crfQindexCalc(RcControl& rc, PcsCarrier& pcs, int qindex, int bitDepth, bool r0Qps, int tplGroupSize,
                  std::uint32_t usedTplFrameNum, int inputResolution, bool ladMg, int refIntraPercentage,
                  int ref0BaseQIdx, int ref1BaseQIdx, int ref0TmpLayer, int ref1TmpLayer,
                  int qpScaleCompressStrength);

// ---- A9E S16: rc_crf_cqp.c non_base_boost (:371-391) +
// cqp_qindex_calc (:392-462) ----

// non_base_boost (:371-391): static in the reference; exported for
// testability. The ref's sb_intra map + sb_total_count thread; the
// intra-ref walk is skipped (the 0 return).
std::int8_t nonBaseBoost(int ref0SliceType, const std::uint8_t* sbIntra, std::uint32_t sbTotalCount);

// cqp_qindex_calc (:392-462): static in the reference; exported for
// testability. The TUNE_CQP_CHROMA_SSIM = 0 branch (EbDebugMacros.h):
// the allintra / hl-0-INTER passthroughs, the is_ref offset ladder
// (-1 / idr 0 / min(tl + 1, FIXED_QP_OFFSET_COUNT - 1)) over the
// landed kPercents table, the LOW_DELAY non_base_boost arm and the
// qdelta. predStructure threads (PredStructure: ALL_INTRA = 0,
// LOW_DELAY = 1, RANDOM_ACCESS = 2); the boost arm's ref walls thread
// (sbIntra nullable = the non-LOW_DELAY shape).
int cqpQindexCalc(const PcsCarrier& pcs, int qindex, int bitDepth, bool allIntra, int predStructure,
                  const std::uint8_t* sbIntra = nullptr, std::uint32_t sbTotalCount = 0);

// ---- A9E S17: rc_crf_cqp.c svt_av1_rc_calc_qindex_crf_cqp (:463-581) ----

// The scs->static_config consumed fields the CRF/CQP driver reads
// (the walls thread as one carrier; qindexOffsets / chromaQindexOffsets
// index by temporal_layer_index, FIXED_QP_OFFSET_COUNT = 6). Tune
// (definitions.h:1862-1869): TUNE_IQ = 3, TUNE_VMAF = 5.
struct CrfCqpCfgCarrier {
    int qp;                       // static_config.qp
    int startupQpOffset;          // static_config.startup_qp_offset
    int extendedCrfQindexOffset;  // static_config.extended_crf_qindex_offset
    int useFixedQindexOffsets;    // static_config.use_fixed_qindex_offsets (0/1)
    int qindexOffsets[6];         // static_config.qindex_offsets[tl]
    int keyFrameQindexOffset;     // static_config.key_frame_qindex_offset
    int luminanceQpBias;          // static_config.luminance_qp_bias
    std::int64_t maxBitRate;      // static_config.max_bit_rate
    int keyFrameChromaQindexOffset;  // static_config.key_frame_chroma_qindex_offset
    int chromaQindexOffsets[6];   // static_config.chroma_qindex_offsets
    int tune;                     // static_config.tune
};

// The ppcs walls the CRF/CQP driver reads/writes (the frm_hdr
// quantization_params mirror + the qp-state flags).
struct CrfCqpPcsCarrier {
    bool seqParamChanged;      // ppcs->seq_param_changed
    bool qpOnTheFly;           // ppcs->qp_on_the_fly
    bool isStartupGop;         // ppcs->is_startup_gop
    std::uint8_t pictureQp;    // ppcs->picture_qp
    std::uint64_t avgLuma;     // ppcs->avg_luma
    int sframeQpOffset;        // ppcs->sframe_qp_offset
    int vmafSharpeningAmount;  // ppcs->vmaf_sharpening_amount
    // the frm_hdr.quantization_params writes (definitions.h:1604-1620):
    // base_q_idx and the Cb/Cr dc/ac deltas.
    int baseQIdx;
    int deltaQDc[3];  // [1] = Cb, [2] = Cr ([0] luma untouched)
    int deltaQAc[3];
};

// svt_av1_rc_calc_qindex_crf_cqp (:463-581): verbatim; the CRF/CQP
// driver - the qp ladder (the startup offset, the extended-crf offset),
// the qp_on_the_fly arm, the qp-scaling gate (CRF -> the S15
// crfQindexCalc with the picture-0 rcInit arm; CQP -> the S16
// cqpQindexCalc), the fixed-offset / extended-range / luminance-bias /
// sframe-offset ladders, the max-bit-rate crf assignment (the S13
// arm), the chroma offsets + the TUNE_IQ boost + the TUNE_VMAF
// sharpening and the quantization-params writes. The scs walls thread
// (qpScaling = enable_qp_scaling_flag, twoPassMaxBitRate = the
// max-bit-rate gate, intraPeriodLength, bitDepth, maxQpAllowed).
int rcCalcQindexCrfCqp(RcControl& rc, PcsCarrier& pcs, CrfCqpPcsCarrier& ppcs, const CrfCqpCfgCarrier& cfg,
                       const CodedFramesQueueCarrier& queue, bool qpScaling, bool tpl, bool twoPassMaxBitRate,
                       int inputResolution, bool ladMg, int minQpAllowed, int bitDepth, int maxQpAllowed,
                       const std::function<void()>& reinitRc);

// ---- A9E S18: rc_crf_cqp.c capped_crf_reencode (:582-671) +
// svt_av1_coded_frames_stat_calc (:672-781) ----

// capped_crf_reencode (:582-671): verbatim; the re-encode q adjuster -
// the same sliding-window walk as crfAssignMaxRate, then the overshoot
// binary-search arm (q < worst && projected > max && tl == 0: the
// active_worst/top_index/q_high rewrite) and the undershoot drain arms
// (the /5, /8, /12 ladders gated on tl == 0 && loop_count == 0 && the
// available ratios). This RESOLVES the recodeLoopUpdateQ park (the
// capped_crf_reencode call at the AOM_Q + max_bit_rate + tl==0 branch).
void cappedCrfReencode(RcControl& rc, PcsCarrier& pcs, const CodedFramesQueueCarrier& queue, int* q,
                       std::int64_t maxBitRate, double frameRate, int mbrOverShootPct, int qp, int minQpAllowed,
                       int maxQpAllowed, std::uint8_t scsPasses, double totalStatsCount);

// svt_av1_coded_frames_stat_calc (:672-781): verbatim; the entry write
// (total_num_bits / picture_number / the eos flag at the
// (picture - head_entry_poc + head) % depth slot), the slide walk (the
// -1 sentinels + the period bound) and the reset (poc += depth, bits =
// -1) + the head advance. PARKED (named): the max/min_bit_actual_per_
// gop block - the reference's own #if DEBUG_RC_CAP_LOG (dead in the
// reference build).
void codedFramesStatCalc(RcControl& rc, PcsCarrier& pcs, CodedFramesQueueCarrier& queue,
                         std::uint32_t& queueHeadIndex, double frameRate, double maxBitRate,
                         bool endOfSequenceFlag);
// process_tpl_stats_frame_kf_gfu_boost (rc_vbr_cbr.c:611-648): verbatim;
// MUTATES the ppcs r0 mirror (the non-intra arm divides by the adjust
// factor + the base-frame div factor; the KEY arm divides AGAIN by the
// adjust factor + the islice div factor) and writes rc->kf_boost (with
// the 10000 clamp) / rc->gfu_boost. The scs->input_resolution wall
// threads as a parameter (the P1vbrCarrier precedent).
void processTplStatsFrameKfGfuBoost(PcsCarrier& pcs, RcControl& rc, int inputResolution);

// svt_aom_process_rc_stat (pass2_strategy.c:847-879): the pass2 driver -
// the landed process_first_pass_stats, the intra+idr kf path (lap_rc_init +
// kf_group_rate_assingment), is_new_gf_group and the gated
// kf_group_error_left rewrite + gf_group_rate_assingment (its own local
// group stats). The walls thread like gfGroupRateAssignment's.
void processRcStat(PcsCarrier& pcs, RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                   FirstpassStatsCarrier* totalStats, FirstpassStatsCarrier* totalLeftStats,
                   const FirstpassStatsCarrier* statsInStart, GfGroupMemberView* gfGroup,
                   GfGroupPocView* gfGroupPoc, bool headIncompMgFrame, bool lapRc, std::uint8_t passes,
                   int encoderBitDepth, int underShootPct, int overShootPct, bool firstPassDownsample,
                   int maxInputLumaWidth, int maxInputLumaHeight, int intraPeriodLength,
                   RcIntervalParamCarrier& rcParam, std::int64_t targetBitRate, double newFramerate,
                   int vbrmaxSection, int vbrminSection, int mbRows, int ladMg, int framesInSw,
                   bool encSecondPass, bool gopConstraintRc);

// FrameInfo (enc_ctx->frame_info): the set_rc_param writes.
struct FrameInfoCarrier {
    int frameWidth;   // frame_info->frame_width
    int frameHeight;  // frame_info->frame_height
    int mbCols;       // frame_info->mb_cols
    int mbRows;       // frame_info->mb_rows
    int numMbs;       // frame_info->num_mbs
    int bitDepth;     // frame_info->bit_depth
};

// SvtAv1RcMode (EbSvtAv1Enc.h:175-179): CQP_OR_CRF = 0, VBR = 1, CBR = 2.
constexpr int kSvtAv1RcModeCqp = 0;
constexpr int kSvtAv1RcModeVbr = 1;
constexpr int kSvtAv1RcModeCbr = 2;

// svt_aom_set_rc_param (pass2_strategy.c:906-949): verbatim; the scs
// static_config walls thread as scalars; the two_pass_cfg vbr sections and
// the sf_cfg.sframe_dist/sframe_mode writes are out-params (the reference
// writes enc_ctx fields).
void setRcParam(bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight, int encoderBitDepth,
                int vbrMinSectionPct, int vbrMaxSectionPct, int rateControlMode, int minQpAllowed,
                int maxQpAllowed, bool gopConstraintRc, int staticOverShootPct, int staticUnderShootPct,
                int staticMaximumBufferMs, int staticStartingBufferMs, int staticOptimalBufferMs,
                int staticMaxIntraBitratePct, int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo,
                RcConfig& rcCfg, int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode);

// svt_av1_init_single_pass_lap (pass2_strategy.c:971-995): verbatim
// including the svt_aom_set_rc_param composition (the landed setRcParam,
// same walls) and the !stats_in_end gate (the empty buffer returns before
// ANY write).
void initSinglePassLap(TwoPassCarrier& twopass, RcControl& rc, bool firstPassDownsample, int maxInputLumaWidth,
                       int maxInputLumaHeight, int encoderBitDepth, int vbrMinSectionPct, int vbrMaxSectionPct,
                       int rateControlMode, int minQpAllowed, int maxQpAllowed, bool gopConstraintRc,
                       int staticOverShootPct, int staticUnderShootPct, int staticMaximumBufferMs,
                       int staticStartingBufferMs, int staticOptimalBufferMs, int staticMaxIntraBitratePct,
                       int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo, RcConfig& rcCfg,
                       int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode);

// read_stat_from_file (pass2_strategy.c:955-969): verbatim - the NAME says
// file, the body walks the in-memory stats buffer. NAMED DEVIATION: the
// reference casts away const on twopass->stats_in to fill zero-tnb entries
// in place; the port takes the mutable buffer directly. The per-layer
// previous_num_bits[MAX_TEMPORAL_LAYERS] walk and the total_stats->
// stat_struct.total_num_bits write are 1:1.
void readStatFromFile(TwoPassCarrier& twopass, FirstpassStatsCarrier* statsBuf,
                      FirstpassStatsCarrier* totalStats);

// svt_av1_init_second_pass (pass2_strategy.c:997-1058): verbatim including
// the svt_aom_set_rc_param composition and the svt_av1_new_framerate call
// (both landed). The stats_in_end cell doubles as the accumulate target
// (the reference zeroes it and accumulates the whole window into it);
// the caller owns that cell.
void initSecondPass(TwoPassCarrier& twopass, FirstpassStatsCarrier* statsBuf, FirstpassStatsCarrier* statsInEnd,
                    FirstpassStatsCarrier* totalStats, FirstpassStatsCarrier* totalLeftStats, RcControl& rc,
                    double& scsNewFramerate, std::int64_t targetBitRate, int numMbs, bool firstPassDownsample,
                    int maxInputLumaWidth, int maxInputLumaHeight, int encoderBitDepth, int vbrMinSectionPct,
                    int vbrMaxSectionPct, int rateControlMode, int minQpAllowed, int maxQpAllowed,
                    bool gopConstraintRc, int staticOverShootPct, int staticUnderShootPct,
                    int staticMaximumBufferMs, int staticStartingBufferMs, int staticOptimalBufferMs,
                    int staticMaxIntraBitratePct, int staticMaxInterBitratePct, FrameInfoCarrier& frameInfo,
                    RcConfig& rcCfg, int& vbrminSection, int& vbrmaxSection, int& sframeDist, int& sframeMode);

// svt_av1_twopass_zero_stats (firstpass.c:133-139) and
// svt_av1_accumulate_stats (firstpass.c:141-146): DUPLICATED from the l9
// AN20 twins (this layer cannot link l9 - the SYM1 wb-trio precedent);
// duration starts at 1.0 and the stat_struct is NOT accumulated.
void twopassZeroStats(FirstpassStatsCarrier* section);
void accumulateStats(FirstpassStatsCarrier* section, const FirstpassStatsCarrier* frame);

// ---- A9D: initial_rc_process.c (the tpl-group pieces) ----

// TplGroupPicView: the tpl_group[i] member surface the tpl-group pieces
// consume (the is_pic_skipped twin pd_process.c:998-1003 threads as
// picSkipped).
struct TplGroupPicView {
    std::uint64_t pictureNumber;  // tpl_group[i]->picture_number
    int temporalLayerIndex;       // tpl_group[i]->temporal_layer_index
    bool picSkipped;              // svt_aom_is_pic_skipped twin threaded
};

// is_frame_already_exists (initial_rc_process.c:161-168): verbatim; the
// walk is over the first endIndex members only (a pointer array - the
// reference dereferences pcs->tpl_group[i]). TEMPLATED on the member view
// type: the same body serves TplGroupPicView and LadPcsView (which extends
// it) - the reference passes the same pcs pointers to both.
template <typename View>
bool isFrameAlreadyExists(const View* const* tplGroup, int endIndex, std::uint64_t picNum) {
    for (int i = 0; i < endIndex; i++) {
        if (tplGroup[i]->pictureNumber == picNum) {
            return true;
        }
    }
    return false;
}

// validate_pic_for_tpl (initial_rc_process.c:171-188): verbatim (the same
// template note as isFrameAlreadyExists). The head pcs walls thread:
// tpl_ctrls.reduced_tpl_group (the carrier), the tpl_valid_pic[] byte array
// and used_tpl_frame_num (both head-pcs state the reference mutates). NOTE
// the reference indexes tpl_valid_pic by the EXTEND-group index
// (pic_index), not by the tpl-group index - the caller
// (store_extended_group) passes the ext-group index i.
template <typename View>
void validatePicForTpl(const TplControlsCarrier& tplCtrls, const View* const* tplGroup,
                       std::uint8_t* tplValidPic, std::uint32_t& usedTplFrameNum, int picIndex) {
    // Check whether the i-th pic already exists in the tpl group
    if (!isFrameAlreadyExists(tplGroup, picIndex, tplGroup[picIndex]->pictureNumber) &&
        // In the middle pass when rc_stat_gen_pass_mode is set, pictures in
        // the highest temporal layer are skipped, except the first one. The
        // condition is added to prevent validating these frames for tpl
        !tplGroup[picIndex]->picSkipped) {
        // Discard low important pictures from tpl group
        if (tplCtrls.reducedTplGroup >= 0) {
            if (tplGroup[picIndex]->temporalLayerIndex <= tplCtrls.reducedTplGroup) {
                tplValidPic[picIndex] = 1;
                usedTplFrameNum++;
            }
        } else {
            tplValidPic[picIndex] = 1;
            usedTplFrameNum++;
        }
    }
}

// set_tpl_params (initial_rc_process.c:319-401): verbatim; the scs->
// input_resolution wall threads. Writes every TplControlsCarrier field per
// level 0..5 (the default assert(0) arm is removed under NDEBUG).
void setTplParams(TplControlsCarrier& tplCtrls, int tplLevel, int inputResolution);

// svt_aom_set_tpl_group (initial_rc_process.c:204-305): verbatim; the
// pcs == NULL path threads as hasPcs (the early synth_blk_size return);
// the consumed pcs fields (slice_type, hierarchical_levels) and the scs
// walls (input_resolution, tpl_lad_mg, static_config.rate_control_mode)
// thread. The carrier is ZEROED first (the reference's local
// TplControls = {0}). Returns synth_blk_size.
int setTplGroup(TplControlsCarrier& tplCtrls, bool hasPcs, int sliceType, int hierarchicalLevels,
                int inputResolution, int tplGroupLevel, int sourceWidth, int sourceHeight, bool tplLadMg,
                int rateControlMode);

// ---- A9D: initial_rc_process.c (the LAD queue) ----

// LadPcsView: the PictureParentControlSet surface the LAD walk consumes and
// writes. It EXTENDS TplGroupPicView (the S11 member view) so the landed
// isFrameAlreadyExists / validatePicForTpl consume it directly - the
// reference passes the same pcs pointers to both. The cross-file predicate
// twins (pd_process.c) thread as booleans.
struct LadPcsView : TplGroupPicView {
    std::int64_t extMgId;         // pcs->ext_mg_id
    std::uint32_t extMgSize;      // pcs->ext_mg_size
    bool endOfSequenceFlag;       // pcs->end_of_sequence_flag
    int sliceType;                // pcs->slice_type (I_SLICE = 1)
    int hierarchicalLevels;       // pcs->hierarchical_levels
    bool delayedIntra;            // svt_aom_is_delayed_intra twin threaded
    bool tplParamsReady;          // pcs->tpl_params_ready (written)
    bool endOfSequenceRegion;     // pcs->end_of_sequence_region (written)
    std::uint32_t decodeOrder;    // pcs->decode_order (A9E: the LAD push key)
    TplControlsCarrier tplCtrls;  // the member's own tpl_ctrls (written)
};

// LadQueue (initial_rc_process.c:36-40): the ring of entries; entry->pcs
// threads as the LadPcsView pointer (NULL = the empty slot). The walk
// contract is the reference's own: the filled region ends at a NULL entry.
struct LadQueueCarrier {
    LadPcsView** cirBuf;       // cir_buf (an array of nullable pcs pointers)
    std::uint32_t cirBufSize;  // cir_buf_size
    // K3b observability (additive; the K2b rc_kernel.h:84-94 precedent): the
    // initial-RC dctor's EB_FREE(lad_queue) (initial_rc_process.c:66) lands on
    // the standard heap and is invisible from the reference-shaped 1-param
    // dctor signature, so the class-specific operator new/delete count every
    // construction/destruction and forward to the global operators. The A9E
    // surfaces are unaffected (they never read the counters); test plumbing.
    static inline std::int32_t g_allocCalls = 0;
    static inline std::int32_t g_freeCalls = 0;
    static void* operator new(std::size_t s) {
        void* p = ::operator new(s);
        ++g_allocCalls;
        return p;
    }
    static void operator delete(void* p) noexcept {
        ++g_freeCalls;
        ::operator delete(p);
    }
};

// ---- A9E: initial_rc_process.c (the LAD queue tails) ----

// get_lad_q_size (initial_rc_process.c:103-116): verbatim INCLUDING the
// walk's own quirk - idx starts at the head and the while loop
// PRE-increments, so the head entry itself is never counted and the reads
// run head+1, head+2, ... with NO OUT_Q_ADVANCE wrap, stopping at the
// first NULL (the fixture-pinned observation). PARKED (named):
// print_lad_queue (:117-136, the SVT_LOG debug dump).
std::uint32_t getLadQSize(const LadQueueCarrier& queue, std::uint32_t head);

// push_to_lad_queue (initial_rc_process.c:137-149): verbatim minus the
// NDEBUG-dropped svt_aom_assert_err and the SVT_ERROR print (the log wall
// - the reference's own else arm stores nothing either, which is the
// behavior pinned). entry_idx = decode_order % cir_buf_size.
void pushToLadQueue(LadPcsView* pcs, const LadQueueCarrier& queue);

// OUT_Q_ADVANCE (definitions.h:63): ((h) == (size) - 1) ? 0 : (h) + 1.
std::uint32_t outQAdvance(std::uint32_t h, std::uint32_t size);

// The head-pcs container walls store_extended_group writes (ext_group,
// tpl_group and their sizes, tpl_valid_pic, used_tpl_frame_num).
struct LadGroupOutputs {
    LadPcsView** extGroup;         // pcs->ext_group
    std::uint32_t extGroupSize;    // pcs->ext_group_size
    LadPcsView** tplGroup;         // pcs->tpl_group
    std::uint32_t tplGroupSize;    // pcs->tpl_group_size
    std::uint8_t* tplValidPic;     // pcs->tpl_valid_pic
    std::uint32_t usedTplFrameNum; // pcs->used_tpl_frame_num
};

// store_extended_group (initial_rc_process.c:406-520): verbatim; the queue
// copy walk, the ext-group reset (memset + the [0] pre-set - NOT counted in
// used_tpl_frame_num), the limited-size derivation (the I_SLICE / startup
// gates), the I_SLICE / gop-end tpl walk (append-then-validate - the size
// always equals i+1 at the validate site, so tplGroup[i] == extGroup[i]) and
// the set_tpl_params walk. NAMED PARKS: the LAD_MG_PRINT debug blocks
// (:426-438, :505-519) and the svt_aom_assert_err guards (NDEBUG-dropped).
// The scs walls thread (the head's input_resolution, tpl_lad_mg, static_
// config.hierarchical_levels, static_config.startup_mg_size,
// pcs->last_idr_picture); the head's enc_mode threads for the params walk.
void storeExtendedGroup(LadPcsView& head, const LadQueueCarrier& queue, std::uint32_t startIdx,
                        std::int64_t endMg, int headEncMode, int headInputResolution, int tplLadMg,
                        int scsHierarchicalLevels, int startupMgSize, std::uint64_t lastIdrPicture,
                        LadGroupOutputs& out);

// process_lad_queue (initial_rc_process.c:527-636): the send-out decision
// walk. NAMED PARKS: the stats-in write block (:595-618, the
// stats_in_write_mutex + stats_buf_ctx + total_stats walls) and
// irc_send_picture_out (:620) - dropped; the send decision, the
// end_of_sequence_region write, the store call, the entry pop and the head
// advance port. The head's scs->lad_mg threads as headLadMg. queueHead
// threads the persistent queue->head (read + advanced).
void processLadQueue(LadQueueCarrier& queue, std::uint32_t& queueHead, bool passThru, int headLadMg,
                     int headEncMode, int headInputResolution, int tplLadMg, int scsHierarchicalLevels,
                     int startupMgSize, std::uint64_t lastIdrPicture, LadGroupOutputs& out);

// ---- A9D: rc_process.c (the sb-qindex composition + the packetization
// feedback routing) ----

// forward declarations: the carriers are declared with the AQ-series below
// (the S13 composition sits earlier in the header than they do).
struct CrRefreshCarrier;
struct MeStatCarrier;
struct FrameHdrCarrier;

// generate_sb_qindex (rc_process.c:738-753): the composition driver over
// THREE landed primitives - rcInitSbQindex (AQ8), normalizeSbDeltaQ (AQ9,
// gated on delta_q_present && delta_q_res != 1) and generateB64MeQindexMap
// (gated on the stats_based_sb_lambda_modulation wall). The walls thread
// exactly as the landed callees do.
void generateSbQindex(int rcMode, CrRefreshCarrier& cr, FrameHdrCarrier& hdr, std::uint8_t* sbQindex,
                      const std::uint16_t* const* variance, std::uint16_t pcsSbTotalCount,
                      const MeStatCarrier& me, bool enableVarianceBoost, int varianceBoostStrength,
                      int encoderBitDepth, std::uint8_t varianceOctile, std::uint8_t varianceBoostCurve,
                      int aqMode, bool tplEnable, double r0, std::uint16_t scsSbTotalCount,
                      std::uint16_t ppcsB64TotalCount, bool superresOrResize,
                      bool statsBasedSbLambdaModulation, int sliceType, int temporalLayerIndex,
                      std::uint8_t* b64MeQindex);

// rc_process_packetization_feedback (rc_process.c:756-811): the routing
// driver. NAMED PARKS: the svt_block_on_mutex/svt_release_mutex pair
// (:763, :770), the svt_av1_coded_frames_stat_calc call site (:776, the
// rc_crf_cqp coded-frames stat queue walk) and the object releases
// (:800-810) - dropped; the overlay gate, the rc_param count/reset walk
// and the FULL postencode routing port. use_rtc_cbr_path (rc_process.c,
// rc_cfg->mode == AOM_CBR && static_config.rtc) threads as useRtcCbrPath;
// the scs->is_short_clip and the resize_mode == RESIZE_DYNAMIC gates
// thread (the landed callees consume them); the VBR twopass routing
// consumes the landed S10 twins.
void rcProcessPacketizationFeedback(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                    const CrRefreshCarrier& cr, RcIntervalParamCarrier& rcParam,
                                    TwoPassCarrier& twopass, std::uint16_t b64TotalCount, int bitDepth,
                                    int& frameUpdated, bool useRtcCbrPath, bool gopConstraintRc,
                                    bool maxBitRate, bool isShortClip, bool resizeDynamic);

// MINQ_ADJ_LIMIT (rc_process.h:22) / HIGH_UNDERSHOOT_RATIO (:23).
constexpr int kMinqAdjLimit = 48;
constexpr int kHighUndershootRatio = 2;

// svt_av1_twopass_postencode_update_gop_const (pass2_strategy.c:1063-1174):
// verbatim; the state lives on the RcIntervalParamCarrier (the gop-const
// interval param), the quality pyramid on RcControl.activeBestQuality and
// the rc walls (worst/active_worst quality, avg_frame_bandwidth) on
// RcControl. The scs->is_short_clip gate threads as isShortClip; the
// ppcs->layer_depth threads (the pyramid start).
void twopassPostencodeUpdateGopConst(RcControl& rc, const RcConfig& rcCfg, RcIntervalParamCarrier& rcParam,
                                     const PcsCarrier& ppcs, bool isShortClip, int layerDepth);

// svt_av1_twopass_postencode_update (pass2_strategy.c:1176-1269): verbatim;
// the twin that keeps the rate error on rc and the extend_* state on the
// TWO_PASS carrier. NOTE: this twin has NO is_short_clip else-branch
// adjust block (the gop-const twin's :1130-1137 block is absent) and its
// extend_minq clamp is the plain (0, minq_adj_limit) form.
void twopassPostencodeUpdate(RcControl& rc, const RcConfig& rcCfg, TwoPassCarrier& twopass,
                             const PcsCarrier& ppcs, bool isShortClip, int layerDepth);

// frame_max_bits (pass2_strategy.c:55-58): verbatim; the
// enc_ctx->two_pass_cfg.vbrmax_section wall threads. CLIP3(0, max,
// value) = utility.h:101.
int frameMaxBits(const RcControl& rc, int vbrmaxSection);

// calculate_total_gf_group_bits (pass2_strategy.c:186-220): verbatim; the
// walls thread (rc frames_to_key/baseline_gf_interval/avg+max frame
// bandwidth; twopass kf_group_bits/kf_group_error_left - the carrier, and
// the walk is not consumed here; the scs lap_rc/lad_mg/hierarchical_levels/
// intra_period_length gates; pcs->frames_in_sw; the two_pass_cfg.
// vbrmax_section wall for the frame_max_bits call). MUTATES
// twopass.kfGroupBits (the -= total update). gfGroupErr is
// gf_stats.gf_group_err.
std::int64_t calculateTotalGfGroupBits(const RcControl& rc, int vbrmaxSection, TwoPassCarrier& twopass,
                                       bool lapRc, int ladMg, int hierarchicalLevels, int intraPeriodLength,
                                       int framesInSw, double gfGroupErr);

// accumulate_this_frame_stats (pass2_strategy.c:168-171): verbatim.
void accumulateThisFrameStats(const FirstpassStatsCarrier& stats, double modFrameErr,
                              GfGroupStatsCarrier& gfStats);

// set_baseline_gf_interval (pass2_strategy.c:314-324): verbatim; the
// ppcs->gf_interval / idr_flag walls thread on PcsCarrier.
void setBaselineGfInterval(const PcsCarrier& pcs, int arfPosition, RcControl& rc);

// init_gf_stats (pass2_strategy.c:326-339): verbatim.
void initGfStats(GfGroupStatsCarrier& gfStats);

// calculate_gf_stats (pass2_strategy.c:341-390): verbatim; the ppcs walls
// thread (frameType via frameIsIntraOnly, gfInterval), the rc walls ride
// RcControl (constrained_gf_group, frames_to_key, baseline_gf_interval) and
// the twopass walk rides TwoPassCarrier.
void calculateGfStats(const PcsCarrier& ppcs, RcControl& rc, GfGroupStatsCarrier& gfStats,
                      FirstpassStatsCarrier& thisFrame, int& useAltRef, TwoPassCarrier& twopass);

// RC_FACTOR_MIN_GOP_CONST / RC_FACTOR_MIN_1P_VBR / RC_FACTOR_MIN /
// RC_FACTOR_MAX (pass2_strategy.c:309-312).
constexpr double kRcFactorMinGopConst = 0.5;
constexpr double kRcFactorMin1PVbr = 1;
constexpr double kRcFactorMin = 0.75;
constexpr double kRcFactorMax = 2;

// get_twopass_worst_quality (pass2_strategy.c:125-166): static in the
// reference; exported for testability (the DF1 precedent). The scs/pcs
// walls thread (first_pass_downsample, max_input_luma_*, encoder_bit_depth,
// rc_cfg under/over_shoot_pct, rc best/worst quality).
int getTwopassWorstQuality(bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                           double sectionErr, double inactiveZone, int sectionTargetBandwidth,
                           double groupWeightFactor, int encoderBitDepth, int underShootPct, int overShootPct,
                           int bestQuality, int worstQuality);

// calculate_active_worst_quality (pass2_strategy.c:392-455): static in the
// reference; the walls thread: static_config.target_bit_rate,
// frame_info->mb_rows, encoder_bit_depth, first_pass_downsample +
// max_input_luma_* (into get_twopass_worst_quality), the rc_cfg
// under/over_shoot_pct, the static_config.gop_constraint_rc /
// pass == ENC_SINGLE_PASS / twopass.passes == 2 gates as booleans.
void calculateActiveWorstQuality(const PcsCarrier& ppcs, const GfGroupStatsCarrier& gfStats, RcControl& rc,
                                 std::int64_t targetBitRate, int mbRows, int encoderBitDepth,
                                 bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                                 int underShootPct, int overShootPct, bool gopConstraintRc, bool singlePass,
                                 bool twoPass);

// get_section_target_bandwidth (pass2_strategy.c:746-759): static in the
// reference; the walls thread (total_stats->count as totalStatsCount - the
// reference derefs it without a NULL check -, pcs->picture_number,
// scs->lap_rc, rc->avg_frame_bandwidth, twopass->bits_left).
int getSectionTargetBandwidth(const RcControl& rc, bool lapRc, double totalStatsCount, int pictureNumber,
                              std::int64_t bitsLeft);

// MAX_MB_RATE / MAXRATE_1080P (pass2_strategy.c:875-876).
constexpr int kMaxMbRate = 250;
constexpr int kMaxRate1080P = 2025000;

// av1_rc_update_framerate (pass2_strategy.c:880-898): static in the
// reference; the walls thread (scs->static_config.target_bit_rate,
// scs->new_framerate, enc_ctx->two_pass_cfg.vbrmax_section,
// frame_info->num_mbs). NOTE: rcInit folds its own copy of this walk (the
// RC2c Wave C2 landing) - this is the standalone reference shape, not a
// rewiring of rcInit.
void av1RcUpdateFramerate(RcControl& rc, double newFramerate, std::int64_t targetBitRate, int vbrmaxSection,
                          int numMbs);

// svt_av1_new_framerate (pass2_strategy.c:901-904): verbatim; the
// scs->new_framerate mirror threads as the in/out double.
void av1NewFramerate(RcControl& rc, double& scsNewFramerate, double framerate, std::int64_t targetBitRate,
                     int vbrmaxSection, int numMbs);

// frame_is_intra_only (entropy_coding.h:61-64): the frame_type argument
// threaded.
bool frameIsIntraOnly(int frameType);

// frame_is_leaf (enc_mode_config.h:113-116): the update_type argument
// threaded (SVT_AV1_LF_UPDATE).
bool frameIsLeaf(int updateType);

// svt_aom_frame_is_kf_gf_arf (rc_process.c:55-59): the ppcs carrier reads
// frameType + updateType (PcsCarrier gains both fields).
bool frameIsKfGfArf(const PcsCarrier& pcs);

// clamp_qindex (rc_vbr_cbr.c:21-25): verbatim; RcConfig gains
// minQpAllowed/maxQpAllowed.
std::uint8_t clampQindex(const RcConfig& cfg, int qindex);

// clamp_qp (rc_crf_cqp.c:22-26): verbatim.
std::uint8_t clampQp(const RcConfig& cfg, int qp);

// ---- RC2c Wave A (AQ-series): rc_aq.c ----

// ME_TIER_ZERO_PU_8x8_0 (me_context.h:68) = 21.
constexpr int kMeTierZeroPu8x8_0 = 21;

// rc_aq.c:70-74: SUPERBLOCK_SIZE 64 (the 8x8 grid), SUBBLOCK_SIZE 8,
// SUBBLOCKS_IN_SB 64, SUBBLOCKS_IN_OCTILE 8.
constexpr int kSubblocksInSb = 64;
constexpr int kSubblocksInOctile = 8;

// svt_av1_convert_qindex_to_q_fp8 (rc_aq.c:24-37): verbatim.
std::int32_t convertQindexToQFp8(int qindex, int bitDepth);

// svt_av1_compute_qdelta_fp (rc_aq.c:39-61): verbatim.
std::int32_t computeQdeltaFp(std::int32_t qstartFp8, std::int32_t qtargetFp8, int bitDepth);

// variance_comp_int (rc_aq.c:63-65): exported (non-static in the
// reference); the qsort comparator.
int varianceCompInt(const void* a, const void* b);

// av1_get_deltaq_sb_variance_boost (rc_aq.c:76-178): verbatim; the
// variances pointer is ppcs->variance[sb_addr] (the 8x8 window sits at the
// kMeTierZeroPu8x8_0 offset).
int getDeltaqSbVarianceBoost(std::uint8_t baseQIdx, const std::uint16_t* variances, std::uint8_t strength,
                             int bitDepth, std::uint8_t octile, std::uint8_t curve);

// The frm_hdr.* fields the RC bodies consume (FrameHeader wall threaded).
struct FrameHdrCarrier {
    int baseQIdx;        // quantization_params.base_q_idx
    bool deltaQPresent;  // delta_q_params.delta_q_present
    int deltaQRes;       // delta_q_params.delta_q_res
    int deltaQDc[3];     // delta_q_dc[1..2] used
    int deltaQAc[3];     // delta_q_ac[1..2] used
};

// CyclicRefresh (pcs.h:659-712): the consumed fields.
struct CrRefreshCarrier {
    int percentRefresh;
    int maxQdeltaPerc;
    std::uint32_t sbStart;
    std::uint32_t sbEnd;
    double rateRatioQdelta;
    double rateRatioQdeltaSeg2;
    int applyCyclicRefresh;
    int rateBoostFac;
    int qindexDelta[3];
    std::uint64_t meDistortion[3];
    int actualNumSeg1Sbs;
    int actualNumSeg2Sbs;
};

// The pcs ME-statistics wall threaded (pcs.h:866-870, :1168 +
// me_sb_results.h:38-46: me_mv_array[0] of the b64th MeSbResults).
struct MeStatCarrier {
    const std::uint32_t* me8x8Distortion;    // ppcs->me_8x8_distortion
    const std::uint32_t* me64x64Distortion;  // ppcs->me_64x64_distortion
    const std::uint32_t* me8x8CostVariance;  // ppcs->me_8x8_cost_variance
    const std::int16_t* mvX;                 // pa_me_data->me_results[b]->me_mv_array[0].x
    const std::int16_t* mvY;                 // .y
    std::uint64_t normMeDist;                // ppcs->norm_me_dist
    std::uint16_t b64TotalCount;             // ppcs->b64_total_count
};

// svt_av1_variance_adjust_qp (rc_aq.c:180-278): verbatim; sb_cnt selects
// scs->sb_total_count or ppcs->b64_total_count under superres/resize.
void varianceAdjustQp(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, const std::uint16_t* const* variance,
                      std::uint16_t scsSbTotalCount, std::uint16_t ppcsB64TotalCount, bool superresOrResize,
                      int varianceBoostStrength, int encoderBitDepth, std::uint8_t varianceOctile,
                      std::uint8_t varianceBoostCurve);

// is_in_cr_band (rc_aq.c:284-286): verbatim.
bool isInCrBand(std::uint32_t b64Idx, std::uint32_t sbStart, std::uint32_t sbEnd);

// svt_aom_cyclic_refresh_setup (rc_aq.c:295-342): verbatim; the
// is_cr_motion_static helper (:290-293) stays inline in the body.
void cyclicRefreshSetup(CrRefreshCarrier& cr, const MeStatCarrier& me);

// cyclic_sb_qp_assignment (rc_aq.c:350-375): verbatim; sets
// delta_q_present = 1 (rc_aq.c:354), so the header carrier is mutable; the
// SB walk is ppcs->b64_total_count long (rc_aq.c:360) - the MeStatCarrier
// carries it.
void cyclicSbQpAssignment(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, const CrRefreshCarrier& cr,
                          const MeStatCarrier& me);

// svt_av1_generate_b64_me_qindex_map (rc_aq.c:380-417): verbatim; the
// pcs->slice_type / temporal_layer_index arguments threaded.
void generateB64MeQindexMap(const FrameHdrCarrier& hdr, const MeStatCarrier& me, std::uint8_t* b64MeQindex,
                            int sliceType, int temporalLayerIndex);

// svt_av1_get_deltaq_offset (rc_aq.c:419-451): verbatim.
int getDeltaqOffset(int bitDepth, int qindex, double beta, bool isIntra);

// svt_av1_normalize_sb_delta_q (rc_aq.c:554-592): verbatim.
void normalizeSbDeltaQ(FrameHdrCarrier& hdr, std::uint8_t* sbQindex, std::uint16_t scsSbTotalCount,
                       std::uint16_t ppcsB64TotalCount, bool superresOrResize);

// svt_av1_rc_init_sb_qindex (rc_aq.c:595-628): verbatim; the
// CONFIG_ENABLE_TPL svt_aom_sb_qp_derivation_tpl_la call site is the named
// park (see the AQ8/AQ9 park note in rc_arith.cpp) - aqMode/tplEnable/r0
// thread the gate so the parked call site keeps its reference shape.
void rcInitSbQindex(int rcMode, CrRefreshCarrier& cr, FrameHdrCarrier& hdr, std::uint8_t* sbQindex,
                    const std::uint16_t* const* variance, std::uint16_t pcsSbTotalCount, const MeStatCarrier& me,
                    bool enableVarianceBoost, int varianceBoostStrength, int encoderBitDepth,
                    std::uint8_t varianceOctile, std::uint8_t varianceBoostCurve, int aqMode, bool tplEnable,
                    double r0);

// ---- RC2c Wave B (V-series): the one-pass rate allocation + dynamic
// resize family (rc_vbr_cbr.c:107-:589) ----

// RESIZE_STATE (rc_process.h:94) and RESIZE_ACTION (rc_process.h:86-92).
constexpr int kResizeOrig = 0;
constexpr int kResizeThreeQuarter = 1;
constexpr int kResizeOneHalf = 2;
constexpr int kResizeNoResize = 0;       // RESIZE_ACTION NO_RESIZE
constexpr int kResizeDownThreeFour = 1;  // RESIZE_ACTION
constexpr int kResizeDownOneHalf = 2;
constexpr int kResizeUpThreeFour = -1;
constexpr int kResizeUpOrig = -2;

// SCALE_NUMERATOR 8 / SCALE_DENOMINATOR_MAX 16 / SCALE_THREE_QUATER 17
// (definitions.h:1430, :1435-1436).
constexpr int kScaleNumerator = 8;
constexpr int kScaleDenominatorMax = 16;
constexpr int kScaleThreeQuater = 17;

// DEFAULT_KF_BOOST_RT / DEFAULT_GF_BOOST_RT (rc_vbr_cbr.c:360-361).
constexpr int kDefaultKfBoostRt = 2300;
constexpr int kDefaultGfBoostRt = 2000;

// calc_active_worst_quality_no_stats_cbr (rc_vbr_cbr.c:107-163): verbatim;
// the frame_updated mutex walk (:129-131) threads the counter.
int calcActiveWorstQualityNoStatsCbr(const RcControl& rc, const PcsCarrier& ppcs, int frameUpdated);

// adjust_q_cbr (rc_vbr_cbr.c:168-205): verbatim; the encoder bit depth is
// read via ppcs (PcsCarrier.encoderBitDepth).
int adjustQcbr(const RcControl& rc, const PcsCarrier& ppcs, int q);

// get_bits_per_mb (rc_vbr_cbr.c:208-211): verbatim.
int getBitsPerMb(const PcsCarrier& ppcs, double correctionFactor, int q);

// find_closest_qindex_by_rate (rc_vbr_cbr.c:217-254): verbatim.
int findClosestQindexByRate(int desiredBitsPerMb, const PcsCarrier& ppcs, double correctionFactor,
                            int bestQindex, int worstQindex);

// get_rate_correction_factor (rc_vbr_cbr.c:256-278): verbatim; the
// rc->rc_mutex block/release is dropped (named park).
double getRateCorrectionFactor(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, int width,
                               int height);

// set_rate_correction_factor (rc_vbr_cbr.c:280-305): verbatim.
void setRateCorrectionFactor(RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, double factor,
                             int width, int height);

// av1_rc_regulate_q (rc_vbr_cbr.c:307-322): verbatim.
int av1RcRegulateQ(const RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, int activeBestQuality,
                   int activeWorstQuality, int width, int height);

// svt_av1_resize_reset_rc (rc_vbr_cbr.c:324-358): verbatim.
void resizeResetRc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, int resizeWidth, int resizeHeight,
                   int prevWidth, int prevHeight, int frameUpdated);

// set_gf_interval_update_onepass_rt (rc_vbr_cbr.c:363-380): verbatim.
bool setGfIntervalUpdateOnepassRt(RcControl& rc, const PcsCarrier& pcs);

// dynamic_resize_one_pass_cbr (rc_vbr_cbr.c:382-492): verbatim; the
// SVT_DEBUG prints are dropped (log macros); the scs walls (new_framerate,
// static_config.rtc, max_input_luma_*) thread as parameters.
void dynamicResizeOnePassCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, bool oneHalfOnly,
                             double newFramerate, bool rtc, int maxInputLumaWidth, int maxInputLumaHeight,
                             int frameUpdated);

// resize_pending_params (rc_process.h:103-106): the scs wall threaded.
struct ResizePendingCarrier {
    int resizeState;           // resize_state (RESIZE_STATE)
    std::uint8_t resizeDenom;  // resize_denom
};

// svt_aom_dynamic_resize_decision (rc_vbr_cbr.c:497-516): verbatim (the
// caller passes one_half_only = 1).
void dynamicResizeDecision(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, double newFramerate, bool rtc,
                           int maxInputLumaWidth, int maxInputLumaHeight, int frameUpdated,
                           ResizePendingCarrier& pending);

// svt_aom_one_pass_rt_rate_alloc (rc_vbr_cbr.c:553-589): verbatim; the
// scs->static_config gates (resize_mode == RESIZE_DYNAMIC, pass ==
// ENC_SINGLE_PASS, pred_structure == LOW_DELAY) thread as booleans.
void onePassRtRateAlloc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& pcs, double newFramerate, bool rtc,
                        bool resizeDynamic, bool singlePass, bool lowDelay, bool rcResetFlag,
                        int intraPeriodLength, int maxInputLumaWidth, int maxInputLumaHeight,
                        int frameUpdated, ResizePendingCarrier& pending);

// ---- RC2c Wave C (RTC-series): rc_rtc_cbr.c ----

// get_msb (definitions.h:596-605): the portable floor(log2) for n != 0
// (the reference asserts n != 0; the loop form returns 0 for 0).
int getMsb(std::uint32_t n);

// av1_estimate_bits_at_qindex (rc_rtc_cbr.c:42-58): verbatim; the
// rc->min_ref_base_q_idx / frame_type / me_dist arguments threaded.
double estimateBitsAtQindex(bool keyFrame, int minRefBaseQIdx, int qindex, double rcf, std::uint64_t meDist,
                            int bitDepth);

// find_closest_arg (rc_rtc_cbr.c:73-97): verbatim; the reference's
// arg_eval_fn + void* ctx pair threads as a callable.
int findClosestArg(double target, int minArg, int maxArg, const std::function<double(int)>& eval);

// rtc_compute_cr_deltaq (rc_rtc_cbr.c:103-121): verbatim; the rc/cfg
// walls thread (best/worst quality, min/max qp allowed); the key-frame
// flag propagates from the caller.
int rtcComputeCrDeltaq(const CrRefreshCarrier& cr, const RcControl& rc, const RcConfig& rcCfg, bool keyFrame,
                       int qindex, double rcf, std::uint64_t meDist, double rateRatio, int bitDepth);

// rtc_cyclic_refresh_compute_cr_qdeltas (rc_rtc_cbr.c:123-136): verbatim;
// the per-segment me_distortion rides on the CR carrier.
void rtcCyclicRefreshComputeCrQdeltas(CrRefreshCarrier& cr, const RcControl& rc, const RcConfig& rcCfg,
                                      bool keyFrame, int qindex, double rcf, int bitDepth);

// av1_estimate_frame_size (rc_rtc_cbr.c:138-163): verbatim; the CR
// weighting consumes the carrier's segment state.
int estimateFrameSize(const RcControl& rc, const RcConfig& rcCfg, const CrRefreshCarrier& cr, bool keyFrame,
                      int qindex, double rcf, int frameWidth, int frameHeight, std::uint16_t b64TotalCount,
                      bool calcSbQindex, int bitDepth);

// normalize_factors (rc_rtc_cbr.c:175-184): verbatim (the reference calls
// it in-place; the pointers may alias).
void normalizeFactors(double* dst, const double* src, int iStart, int iEnd);

// index2tl (rc_rtc_cbr.c:186-188): verbatim.
int index2tl(int index, int levels);

// calc_pframe_target_size (rc_rtc_cbr.c:190-269): verbatim; the
// pred_structure gate threads as randomAccess (RANDOM_ACCESS -> 0.5).
int calcPframeTargetSizeRtc(RcControl& rc, const RcConfig& rcCfg, const PcsCarrier& ppcs, bool randomAccess);

// cr_select_sbs (rc_rtc_cbr.c:272-298): verbatim; enc_ctx->cr_sb_index
// threads by reference (the persistent cycling index).
void crSelectSbs(CrRefreshCarrier& cr, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame);

// rtc_cyclic_refresh_init (rc_rtc_cbr.c:300-360): verbatim;
// super_block_size threads (the != 64 gate); frame_is_leaf consumes
// ppcs.updateType.
void rtcCyclicRefreshInit(RcControl& rc, CrRefreshCarrier& cr, const PcsCarrier& ppcs, int rcMode,
                          int superBlockSize, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                          int bitDepth);

// get_rcf_index (rc_rtc_cbr.c:362-368): verbatim.
int getRcfIndex(bool keyFrame, int rcMiniGopPos, int miniQopSize);

// rtc_get_rate_correction_factor (rc_rtc_cbr.c:370-381): verbatim (NO
// fclamp on get - unlike the vbr-path getter).
double rtcGetRateCorrectionFactor(const RcControl& rc, const PcsCarrier& ppcs, int width, int height);

// rtc_set_rate_correction_factor (rc_rtc_cbr.c:383-400): verbatim (the
// pessimistic reset loop when frames_since_key < mini_qop_size).
void rtcSetRateCorrectionFactor(RcControl& rc, const PcsCarrier& ppcs, double rcf, int width, int height);

// calculate_qindex (rc_rtc_cbr.c:402-457): verbatim; the ref-object wall
// threads through PcsCarrier; the unconditional svt_aom_cyclic_refresh_
// setup call (:447) is the landed AQ4 body and consumes the ME-statistics
// carrier; super_block_size and intra_period_length thread.
int calculateQindexRtc(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, CrRefreshCarrier& cr,
                       const MeStatCarrier& me, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                       int superBlockSize, int intraPeriodLength, bool randomAccess);

// ---- RC2c Wave C2 (RTC-series): the driver family ----

// svt_av1_rc_init (rc_process.c:498-536): verbatim; the scs walls thread
// (hierarchical_levels, target_bit_rate, frame_info->num_mbs,
// two_pass_cfg.vbrmax_section, frame_rate_numerator/denominator);
// newFramerate mirrors scs->new_framerate (read + written by
// svt_av1_new_framerate / av1_rc_update_framerate, pass2_strategy.c
// :877-904: MAX_MB_RATE 250, MAXRATE_1080P 2025000, the < 0.1 -> 30
// clamp).
void rcInit(RcControl& rc, const RcConfig& rcCfg, double& newFramerate, int frameRateNumerator,
            int frameRateDenominator, int hierarchicalLevels, std::int64_t targetBitRate, int numMbs,
            int vbrmaxSection);

// svt_av1_rc_calc_qindex_rtc_cbr (rc_rtc_cbr.c:459-549): verbatim; the
// resize gate and the pred-structure walls thread as booleans.
void calcQindexRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, CrRefreshCarrier& cr,
                      const MeStatCarrier& me, std::uint32_t& crSbIndex, std::uint16_t sbsInFrame,
                      bool resizeDynamic, bool singlePass, bool lowDelay, bool randomAccess,
                      ResizePendingCarrier& pending, double& newFramerate);

// rtc_update_rate_correction_factors (rc_rtc_cbr.c:551-609): verbatim;
// projected_frame_size threads (ppcs->projected_frame_size); the Kalman
// filter on the log-rcf state.
void rtcUpdateRateCorrectionFactors(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                    const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int bitDepth);

// rtc_update_buffer_level (rc_rtc_cbr.c:615-626): verbatim (the INVERTED
// leaky bucket - no upper clip, floored at 0).
void rtcUpdateBufferLevel(RcControl& rc, const PcsCarrier& ppcs, int encodedFrameSize);

// svt_av1_rc_recode_decision_rtc_cbr (rc_rtc_cbr.c:630-689): verbatim;
// returns true when the recode rewrites base_q_idx.
bool recodeDecisionRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, const CrRefreshCarrier& cr,
                          std::uint16_t b64TotalCount, int bitDepth);

// svt_av1_rc_postencode_update_rtc_cbr (rc_rtc_cbr.c:691-729): verbatim;
// the resize_mode == RESIZE_DYNAMIC gate threads as resizeDynamic.
void postencodeUpdateRtcCbr(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                            const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int bitDepth,
                            bool resizeDynamic);

// ---- RC2 Wave D (recode helpers): rc_vbr_cbr.c :1642-:1789 ----

// RecodeLoopType (definitions.h:295-307).
constexpr int kDisallowRecode = 0;
constexpr int kAllowRecodeKfMaxBw = 1;
constexpr int kAllowRecodeKfArfGf = 2;
constexpr int kAllowRecode = 3;

// EbAv1SeqProfile (EbSvtAv1.h:144).
constexpr int kMainProfile = 0;
constexpr int kHighProfile = 1;
constexpr int kProfessionalProfile = 2;

// av1_find_qindex (rc_vbr_cbr.c:1773-1789): verbatim; the bit-depth threads
// (the reference reads the encoder bit depth through the scs wall).
int av1FindQindex(double desiredQ, int bitDepth, int bestQindex, int worstQindex);

// av1_get_compression_ratio (rc_vbr_cbr.c:1690-1699): verbatim; the
// frm_size / seq_header walls thread (superres_upscaled_width, frame_height,
// seq_profile).
double getCompressionRatio(int superresUpscaledWidth, int height, int profile,
                           std::uint64_t encodedFrameSize);

// av1_rc_compute_frame_size_bounds (rc_vbr_cbr.c:1701-1717): verbatim; the
// enc_ctx->recode_tolerance / rc_cfg->mode / ppcs->max_frame_size /
// ppcs->loop_count / rc->max_frame_bandwidth walls thread; the reference's
// two out-pointers become references.
void computeFrameSizeBounds(int mode, int recodeTolerance, int maxFrameSize, int loopCount,
                            int frameTarget, int rcMaxFrameBandwidth, int& frameUnderShootLimit,
                            int& frameOverShootLimit);

// recode_loop_test (rc_vbr_cbr.c:1756-1771): verbatim; the
// enc_ctx->recode_loop wall threads as recodeLoop (RecodeLoopType); the
// kfgfarf predicate is the landed frameIsKfGfArf.
bool recodeLoopTest(const RcControl& rc, const PcsCarrier& pcs, int recodeLoop, int highLimit,
                    int lowLimit, int q, int maxq, int minq);

// get_kf_q_tpl (rc_vbr_cbr.c:1642-1661): verbatim; the rc walls thread
// (active_worst_quality, kf_boost). The search's prev_dif is the INITIAL
// difference and is NOT refreshed inside the loop (:1650-1659).
int getKfQTpl(const RcControl& rc, int targetActiveQuality, int bitDepth);

// get_gfu_q_tpl (rc_vbr_cbr.c:1667-1688): verbatim; same prev_dif quirk
// (:1677-1686).
int getGfuQTpl(const RcControl& rc, int targetActiveQuality, int bitDepth);

// ---- RC2 Wave D3 (the vbr updater + the postencode pair + the regulated
// pair): rc_vbr_cbr.c :1349-:1472 / :1495-:1629 / :1720-:1752 ----

// AV1_PROB_COST_SHIFT (definitions.h): the rate-probability fractional bit
// count; the dummy pack shifts pcs_total_rate by it.
constexpr int kAv1ProbCostShift = 9;

// av1_estimate_bits_at_q (rc_vbr_cbr.c:1349-1353): verbatim; the frame
// type / screen-content flags thread (the reference reads them off ppcs).
int estimateBitsAtQ(int frameType, int q, int mbs, double correctionFactor, int bitDepth,
                    bool isScreenContent);

// av1_rc_update_rate_correction_factors (rc_vbr_cbr.c:1355-1472): verbatim;
// the width/height thread as parameters (the reference's own signature);
// b64_total_count threads (the C2 convention - the reference reads
// ppcs->b64_total_count).
void rcUpdateRateCorrectionFactors(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                                   const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int width,
                                   int height, int bitDepth);

// RateControlIntervalParamContext (encode_context.h), consumed fields only -
// grows with the slices that consume them (the carrier-grows precedent).
struct RcIntervalParamCarrier {
    std::uint64_t firstPoc;      // first_poc
    std::int32_t size;           // size
    std::int32_t processedFrameNumber;  // processed_frame_number
    std::int64_t vbrBitsOffTarget;      // vbr_bits_off_target
    std::int64_t vbrBitsOffTargetFast;  // vbr_bits_off_target_fast
    int rollingTargetBits;       // rc_param_ptr->rolling_target_bits
    int rollingActualBits;       // rc_param_ptr->rolling_actual_bits
    int rateErrorEstimate;       // rate_error_estimate
    std::int64_t totalActualBits;  // total_actual_bits
    std::int64_t totalTargetBits;  // total_target_bits
    int extendMinq;              // extend_minq
    int extendMaxq;              // extend_maxq
    int extendMinqFast;          // extend_minq_fast
    std::uint8_t endOfSeqSeen;   // end_of_seq_seen
    std::int64_t kfGroupBits;       // kf_group_bits (A9E: the store_param write)
    std::int64_t kfGroupErrorLeft;  // kf_group_error_left (A9E)
};

// rc_param_reset (rc_process.c:555-566): verbatim; resets the interval-param
// carrier into its default values (first_poc / rolling bits untouched).
void rcParamReset(RcIntervalParamCarrier& rcParam);

// svt_aom_update_rc_counts (rc_process.c:568-590): verbatim; the
// frm_hdr.showable_frame / disable_cdf_update gates ride the PcsCarrier.
void updateRcCounts(RcControl& rc, const PcsCarrier& ppcs);

// reset_rc_param (rc_process.c:592-605): verbatim; resets the ppcs recode
// counters (loop_count, overshoot_seen, undershoot_seen).
void resetRcParam(PcsCarrier& ppcs);

// rc_init_frame_stats (rc_process.c:607-640): the portable surface is the
// rate-averaging period walk + the ME-distortion average. Named parks (the
// l6/l4 walls, unreachable from this layer): the ppcs->r0_gen
// svt_aom_generate_r0beta call site (:611-613) and the three
// get_ref_*_percentage walks (:616-618). The scs->passes > 1 &&
// static_config.max_bit_rate gate threads as twoPassWithMaxBitRate; the
// total_stats->count ride is totalStatsCount. MAX_RATE_AVG_PERIOD
// (rc_process.h:48-50) = CODED_FRAMES_STAT_QUEUE_MAX_DEPTH >> 1 = 1000.
void rcInitFrameStats(RcControl& rc, int sliceType, std::uint16_t b64TotalCount,
                      const std::uint32_t* me64x64Distortion, bool twoPassWithMaxBitRate,
                      double totalStatsCount);

// rc_handle_superres (rc_process.c:674-736): the decision surface. The
// ppcs/tpl_group member walls thread as SuperresPcsCarrier (one type - both
// are PictureParentControlSet reads). NAMED PARKS: svt_aom_init_resize_
// picture (:688, the resize machinery), the svt_aom_set_gm_controls pair
// (:692, the EMC1/l16 wall - the super_res_off derivation stays live through
// the setGmControls callable seam), the picture-decision fifo posts
// (:698-709) and every svt_release_object / svt_aom_release_pa_reference_
// objects call - the WHICH-member release decision lands in the out flags
// (release[i] / releaseHead). ENC_SINGLE_PASS = 0; SUPERRES_RANDOM = 2;
// RESIZE_NONE = 0.
struct SuperresPcsCarrier {
    bool frameSuperresEnabled;   // ppcs->frame_superres_enabled
    bool frameResizeEnabled;     // ppcs->frame_resize_enabled
    int temporalLayerIndex;      // ppcs->temporal_layer_index
    std::int64_t extMgId;        // ppcs->ext_mg_id
    bool tplEnable;              // ppcs->tpl_ctrls.enable
    bool incompMgFrame;          // member: svt_aom_is_incomp_mg_frame twin
                                 // (pd_process.c:5006-5008) threaded
};

bool rcHandleSuperres(int pass, int superresMode, int resizeMode, std::uint16_t meSegmentsTotalCount,
                      SuperresPcsCarrier& ppcs, const SuperresPcsCarrier* tplGroup, std::uint32_t tplGroupSize,
                      int& meSegmentsCompletionCount, int& meProcessedB64Count, bool* release,
                      bool& releaseHead, const std::function<void(bool)>& setGmControls);

// svt_av1_rc_postencode_update_gop_const (rc_vbr_cbr.c:1495-1561): verbatim;
// the rolling/total bits go to the interval-param carrier; NO low-motion
// EMA in this twin. The enc_ctx->frame_updated counter threads as an
// int& (the frame_updated_mutex ops are the named park).
void postencodeUpdateGopConst(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                              const CrRefreshCarrier& cr, RcIntervalParamCarrier& rcParam,
                              std::uint16_t b64TotalCount, int bitDepth, int& frameUpdated);

// svt_av1_rc_postencode_update (rc_vbr_cbr.c:1563-1629): verbatim; the
// low-motion EMA sits OUTSIDE the leaf exclusion (:1618-1620).
void postencodeUpdate(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                      const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int bitDepth,
                      int& frameUpdated);

// get_regulated_q_overshoot (rc_vbr_cbr.c:1720-1735): verbatim; the width/
// height read off the carrier (the reference reads frm_size).
int getRegulatedQOvershoot(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                           const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int qLow,
                           int qHigh, int topIndex, int bottomIndex, int bitDepth);

// get_regulated_q_undershoot (rc_vbr_cbr.c:1738-1752): verbatim.
int getRegulatedQUndershoot(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs,
                            const CrRefreshCarrier& cr, std::uint16_t b64TotalCount, int qHigh,
                            int topIndex, int bottomIndex, int bitDepth);

// ---- RC2 Wave D4: the vbr cyclic-refresh trio (rc_vbr_cbr.c :895-:998) ----

// CR_MAX_RATE_TARGET_RATIO (rc_vbr_cbr.c:987).
constexpr double kCrMaxRateTargetRatio = 4.0;

// cyclic_refresh_init (rc_vbr_cbr.c:895-972): verbatim; the scs walls
// thread (super_block_size != 64 gate, sb_total_count, static_config.
// hierarchical_levels); enc_ctx->cr_sb_end threads as the persistent
// cycling index (the crSelectSbs precedent). The I_SLICE reset writes
// percent_refresh_adjustment / rate_ratio_qdelta_adjustment.
void cyclicRefreshInit(RcControl& rc, CrRefreshCarrier& cr, const PcsCarrier& ppcs, int superBlockSize,
                       std::uint16_t sbTotalCount, std::uint32_t& crSbEnd, int hierarchicalLevels);

// compute_cr_deltaq (rc_vbr_cbr.c:978-985): static in the reference;
// exported for testability (the DF1 signedCharClamp precedent). Consumes
// the landed computeQdeltaByRate.
int computeCrDeltaq(const RcControl& rc, const CrRefreshCarrier& cr, int q, double rateRatioQdelta,
                    int bitDepth, bool scClass1);

// cyclic_refresh_compute_cr_qdeltas (rc_vbr_cbr.c:989-998): verbatim; the
// seg2 ratio clamps at kCrMaxRateTargetRatio.
void cyclicRefreshComputeCrQdeltas(const RcControl& rc, CrRefreshCarrier& cr, int baseQIdx, int bitDepth,
                                   bool scClass1);

// ---- RC2 Wave D2: the recode-loop driver (rc_vbr_cbr.c :1794-:1926) ----

// recode_loop_update_q (:1794-1926): verbatim; the enc_ctx->recode_loop /
// scs->static_config.max_bit_rate / enc_ctx->recode_tolerance walls thread
// as recodeLoop / maxBitRate / recodeTolerance; the caller-local
// out-params (loop/q/q_low/q_high/undershoot_seen/overshoot_seen/
// low_cr_seen) keep the reference's shapes. A9E S18: the
// capped_crf_reencode call (rc_crf_cqp.c) now lands at the AOM_Q +
// max_bit_rate + tl==0 branch through the S18 arm - the crfQueue
// pointer defaults to nullptr (the wall absent; the wired callers pass
// the real queue) and the remaining walls thread as trailing params.
void recodeLoopUpdateQ(RcControl& rc, const RcConfig& rcCfg, PcsCarrier& ppcs, const CrRefreshCarrier& cr,
                       std::uint16_t b64TotalCount, int recodeLoop, std::int64_t maxBitRate,
                       int recodeTolerance, int bitDepth, int topIndex, int bottomIndex, int loopCount,
                       bool& loop, int& q, int& qLow, int& qHigh, int& undershootSeen, int& overshootSeen,
                       int& lowCrSeen, const CodedFramesQueueCarrier* crfQueue = nullptr, double frameRate = 30.0,
                       int mbrOverShootPct = 0, int qp = 30, int maxQpAllowed = 63, std::uint8_t scsPasses = 1,
                       double totalStatsCount = 0.0);

// ---- A9E S19: rc_aq.c sb_setup_lambda (:453-504) +
// svt_aom_sb_qp_derivation_tpl_la (:511-548) - the TPL wall resolves ----

// The SuperBlock surface sb_setup_lambda reads and the derivation walk
// writes (org_x/org_y/index are read-only; qindex in/out).
struct SbLambdaView {
    std::int32_t orgX;
    std::int32_t orgY;
    std::uint32_t index;
    std::int16_t qindex;
};

// sb_setup_lambda (:453-504): static in the reference; exported for
// testability. The mi-geometry walk over the tpl_rdmult_scaling_factors
// grid (the SB's bcols x brows window at the superres-mapped column),
// the computeRdMult ratio and the exp(log-mean) scale_adj, the
// tpl_sb_rdmult_scaling_factors writes and the blk_lambda_tuning flag.
// The walls thread: superresDenom, the enhanced-unscaled width, mi_rows,
// synthBlkSize (0 = 16, else 32), seqSbSize (the BlockSize ordinal -
// BLOCK_64X64 = 12), hbdMd (the effective bit-depth gate).
void sbSetupLambda(PcsCarrier& ppcs, const SbLambdaView& sb, std::uint8_t meQIndex,
                   const double* tplRdmultScalingFactors, double* tplSbRdmultScalingFactors, int superresDenom,
                   int enhancedUnscaledWidth, int miRows, int synthBlkSize, int seqSbSize, bool hbdMd);

// svt_aom_sb_qp_derivation_tpl_la (:511-548): verbatim; the TPL
// per-SB qindex boost walk - the r0_delta_qp_quant delta_q_present
// set, the superres/resize sb-count switch, the r0_delta_qp_md &&
// tpl_is_valid gate, the get_deltaq_offset + the 9*4-1 clamp, the
// [1, MAXQ] clip and the sb_setup_lambda call per SB. The walls thread
// (the scs/pcs sb counts, the flags, sliceType, the pa_me_data arrays,
// the b64_me_qindex read, the geometry set as sbSetupLambda's).
void sbQpDerivationTplLa(PcsCarrier& ppcs, int bitDepth, std::uint16_t sbCntScs, std::uint16_t sbCntPcs,
                         bool frameSuperresEnabled, bool frameResizeEnabled, bool r0DeltaQpQuant,
                         bool r0DeltaQpMd, bool tplIsValid, const double* tplBeta, SbLambdaView* sbs,
                         const std::uint8_t* b64MeQindex, const double* tplRdmultScalingFactors,
                         double* tplSbRdmultScalingFactors, int superresDenom, int enhancedUnscaledWidth,
                         int miRows, int synthBlkSize, int seqSbSize, bool hbdMd);

// ---- A9E S20: rc_vbr_cbr.c svt_av1_rc_process_rate_allocation
// (:779-806) ----

// svt_av1_rc_process_rate_allocation (:779-806): verbatim; the
// composition driver - the reset gate (picture 0 || seq_param_changed
// -> set_rc_buffer_sizes + rc_init through the reinitRc callable
// seam), the tpl boost arm (tpl_ctrls.enable && r0 != 0 && the
// KF/GF/ARF update types -> the S4 arm), the CBR arm (one_pass_rt_
// rate_alloc, the landed callee) and the VBR arm (restore_param ->
// process_rc_stat -> av1_set_target_rate -> store_param, all landed).
// NAMED PARKS: the stat_file_mutex block/release pair (:792, :802).
// The walls thread like the landed callees' (the reset gate rides the
// resetGate boolean - picture 0 || seq_param_changed decided by the
// caller's own field reads).
void rcProcessRateAllocation(RcControl& rc, RcConfig& rcCfg, PcsCarrier& pcs, TwoPassCarrier& twopass,
                             RcIntervalParamCarrier& rcParam, FirstpassStatsCarrier* totalStats,
                             FirstpassStatsCarrier* totalLeftStats, const FirstpassStatsCarrier* statsInStart,
                             bool resetGate, std::int64_t bandwidth, std::int64_t targetBitRate,
                             double newFramerate, int frameRateNumerator, int frameRateDenominator,
                             int hierarchicalLevels, int vbrmaxSection, int vbrminSection, int intraPeriodLength,
                             int mbRows, int ladMg, int framesInSw, bool gopConstraintRc, int encoderBitDepth,
                             bool firstPassDownsample, int maxInputLumaWidth, int maxInputLumaHeight,
                             int inputResolution, GfGroupMemberView* gfGroup, GfGroupPocView* gfGroupPoc,
                             bool headIncompMgFrame, std::int64_t& lastFrameAccumulated, double totalStatsCount,
                             bool rtc, bool resizeDynamic, bool singlePass, bool lowDelay,
                             const std::function<void()>& reinitRc);

// ROUND_POWER_OF_TWO (definitions.h:457): the rounding shift.
std::int64_t roundPowerOfTwo(std::int64_t value, int n);

}
