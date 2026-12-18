// l6_pipeline - the pd_process.c carrier-able drivers (A6, PD6+).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/pd_process.c (the spans
// cited per function below). The struct-free convention (PO1/SRC1/A6C and
// the RE8A DeblockContext / EMC1 carrier precedents): every wall the
// ported spans consume travels as a carrier struct with the reference
// field names; the bodies are verbatim.
//
// The pure helpers already landed in pd_helpers (PD1-PD5) are NOT
// re-ported here; the drivers below are the composition/arithmetic spans
// the A6P park list deferred.
#pragma once

#include <cstdint>

#include <pd_helpers.h>

namespace pipeline {
namespace pd {

// definitions.h:1805-:1806 the HME search-method scalars.
constexpr std::uint8_t kSubSadSearch = 0;
constexpr std::uint8_t kFullSadSearch = 1;

// The EbPictureBufferDesc window early_hme_b64 consumes on a downsampled
// picture: the luma plane pointer + stride + dimensions + border. The
// "sixteenth" DS picture is at max_input_luma >> 2 with border
// b64_size >> 2 (reference_object.c:270-:275).
struct SixtPic {
    const std::uint8_t* y_buffer;
    std::uint32_t y_stride;
    std::int32_t width;
    std::int32_t height;
    std::int32_t border;
};

// The Mv fields early_hme_b64 consumes (the A3M Mv x/y, duplicated - the
// as_int machinery is not consumed here).
struct PdMv {
    std::int16_t x;
    std::int16_t y;
};

// early_hme_b64 (pd_process.c:405-:490): the search-area clamp arithmetic
// + the svt_sad_loop_kernel call (the landed l5 sadLoopKernel) + the
// 1/4-resolution MV fold. best_sad is the kernel's in/out minimum;
// sr_center accumulates exactly as the reference's caller-owned Mv.
void earlyHmeB64(const std::uint8_t* sixteenth_b64_buffer, std::uint32_t sixteenth_b64_buffer_stride,
                 std::uint8_t hme_search_method, std::int16_t org_x, std::int16_t org_y,
                 std::uint32_t block_width, std::uint32_t block_height, std::int16_t sa_width,
                 std::int16_t sa_height, const SixtPic& sixteenth_ref_pic, std::uint64_t* best_sad,
                 PdMv* sr_center);

// The ppcs/scs window mrp_detector_hme_level0 (:494-:532) consumes:
// aligned_width/height + scs b64_size + the two 1/4-DS pictures (the
// ppcs pa-ref object's and the ref's).
struct MrpDetectorCarrier {
    std::uint32_t aligned_width;
    std::uint32_t aligned_height;
    std::uint32_t b64_size;
    SixtPic src_sixt;
    SixtPic ref_sixt;
};

// mrp_detector_hme_level0 (pd_process.c:494-:532): the total HME-L0 SAD
// between the current frame's 1/4-DS picture and the reference's.
std::uint64_t mrpDetectorHmeLevel0(const MrpDetectorCarrier& c);

// definitions.h:1809-:1816 the INPUT_SIZE_*_RANGE band ordinals.
constexpr std::uint8_t kInputSize360pRange = 1;
constexpr std::uint8_t kInputSize480pRange = 2;

// The DgDetector window (pcs.h dg_detector): the metrics fields
// dg_detector_hme_level0 accumulates + the ref pic it stores. The
// metrics_mutex / frame_done_sem walls are the port's no-ops (named in
// pd_driver.cpp) - the port runs the segments on the calling thread.
struct DgMetrics {
    std::int64_t seg_completed;
    std::int64_t sum_in_vectors;
    std::uint64_t tot_dist;
    std::uint64_t tot_cplx;
    std::uint64_t tot_active;
};

struct DgDetector {
    DgMetrics metrics;
    SixtPic ref_sixt;  // dg_detector->ref_pic (the stored ref's 1/4-DS pic)
};

// The ppcs window dg_detector_hme_level0 (:534-:630) consumes.
struct DgPcs {
    std::uint8_t input_resolution;  // the INPUT_SIZE_*_RANGE band
    std::uint32_t aligned_width;
    std::uint32_t aligned_height;
    std::uint32_t b64_size;  // scs->b64_size
    std::uint32_t me_segments_column_count;
    std::uint32_t me_segments_row_count;
    SixtPic src_sixt;     // the ppcs pa-ref object's 1/4-DS picture
    SixtPic dg_ref_sixt;  // dg_detector->ref_pic's 1/4-DS picture
    DgDetector* dg;
};

// dg_detector_hme_level0 (pd_process.c:534-:630): one segment's
// contribution to the DG metrics. DEVIATION (named): the
// svt_block_on_mutex/svt_release_mutex pairs and the frame_done_sem
// post are the port's no-ops - the metrics arithmetic and the
// seg_completed == total condition are preserved; the semaphore is the
// caller's (the ST path consumes it implicitly by completing the loop).
void dgDetectorHmeLevel0(const DgPcs& pcs, std::uint32_t seg_idx);

// The src_pcs window early_hme (:632-:685) consumes.
struct EarlyHmePcs {
    std::uint32_t aligned_width;
    std::uint32_t aligned_height;
    std::uint32_t b64_size;  // scs->b64_size (the dg segment grid)
    std::uint32_t me_segments_column_count;
    std::uint32_t me_segments_row_count;
    std::uint8_t lp;  // scs->lp (the CONFIG_SINGLE_THREAD_KERNEL fork)
    std::uint8_t input_resolution;  // ppcs->input_resolution (the dg sa fold)
    SixtPic src_sixt;
    DgDetector* dg;
};

// The PictureDecisionContext fields early_hme writes (pd_process.h:132-:135).
struct EarlyHmeCtx {
    std::uint64_t norm_dist;
    std::uint8_t perc_cplx;
    std::uint8_t perc_active;
    std::int16_t mv_in_out_count;
};

// early_hme (pd_process.c:632-:685): store the ref pic, reset the
// metrics, run the DG segments (the pinned build's
// CONFIG_SINGLE_THREAD_KERNEL inline path; the FIFO dispatch of
// TASK_DG_DETECTOR_HME to the ME kernel is the parked wall - the
// metric outcome is identical, the integer accumulation is
// order-independent), then fold the four ctx fields over the b64 grid
// (hard 64).
void earlyHme(EarlyHmeCtx* ctx, const EarlyHmePcs& src_pcs, const SixtPic& ref_sixt);

// pd_process.c:684-:685 the activity thresholds.
constexpr std::uint64_t kHighDistTh = 16ull * 16 * 18;
constexpr std::uint64_t kLowDistTh = 16ull * 16 * 2;

// The EncodeContext window calc_mini_gop_activity consumes
// (encode_context.h:150-:151).
struct MgActivityEnc {
    std::uint64_t mini_gop_cnt_per_gop;
    std::uint32_t previous_mini_gop_hierarchical_levels;
};

// calc_mini_gop_activity (pd_process.c:687-:713): the three-cond fold
// over the top/sub layer metric bands; top_layer_mv_in_out_count is
// the reference's own (void) parameter. Writes the activity array.
void calcMiniGopActivity(PdCtx* ctx, const MgActivityEnc& enc, std::uint64_t top_layer_idx,
                         std::uint64_t top_layer_dist, std::uint8_t top_layer_perc_active,
                         std::uint8_t top_layer_perc_cplx, std::uint64_t sub_layer_idx0,
                         std::uint64_t sub_layer_dist0, std::uint8_t sub_layer0_perc_active,
                         std::uint8_t sub_layer0_perc_cplx, std::uint64_t sub_layer_idx1,
                         std::uint64_t sub_layer_dist1, std::uint8_t sub_layer1_perc_active,
                         std::uint8_t sub_layer1_perc_cplx, std::int16_t top_layer_mv_in_out_count,
                         std::int16_t sub_layer_mv_in_out_count1, std::int16_t sub_layer_mv_in_out_count2);

// eval_sub_mini_gop (pd_process.c:715-:755): the three early_hme pairs
// (end,start), (end,mid), (mid,start) folded into calc_mini_gop_activity.
void evalSubMiniGop(PdCtx* ctx, const MgActivityEnc& enc, std::uint64_t top_layer_idx, std::uint64_t sub_layer_idx0,
                    std::uint64_t sub_layer_idx1, const EarlyHmePcs& start_pcs, const EarlyHmePcs& mid_pcs,
                    const EarlyHmePcs& end_pcs);

// The MinigopIndex ordinals (utility.h:183-:215), the slots the
// pre-assignment ladder clears.
constexpr std::uint32_t kL6Index = 0;
constexpr std::uint32_t kL5_0Index = 1;
constexpr std::uint32_t kL4_0Index = 2;
constexpr std::uint32_t kL3_0Index = 3;
constexpr std::uint32_t kL2_0Index = 4;
constexpr std::uint32_t kL2_2Index = 7;
constexpr std::uint32_t kL3_2Index = 10;
constexpr std::uint32_t kL2_4Index = 11;
constexpr std::uint32_t kL2_6Index = 14;
constexpr std::uint32_t kL5_1Index = 16;
constexpr std::uint32_t kL4_2Index = 17;
constexpr std::uint32_t kL3_4Index = 18;
constexpr std::uint32_t kL2_8Index = 19;
constexpr std::uint32_t kL2_10Index = 22;
constexpr std::uint32_t kL4_3Index = 24;
constexpr std::uint32_t kL3_6Index = 25;
constexpr std::uint32_t kL2_12Index = 26;
constexpr std::uint32_t kL3_7Index = 28;
constexpr std::uint32_t kL2_14Index = 29;

// initialize_mini_gop_activity_array (pd_process.c:761-:852): the base
// init from the l14 mini-GOP stats table, the pre-assignment ladder,
// the enable_dg eval_sub_mini_gop call over the three selected pcs,
// and the list0_only write. The pre_assignment_buffer is the carrier
// span; the reference's EbObjectWrapper dereference is the caller's.
void initializeMiniGopActivityArray(PdCtx* ctx, const EarlyHmePcs* pre_assignment_buffer,
                                    std::uint32_t pre_assignment_buffer_count, std::uint32_t hierarchical_levels,
                                    bool idr_flag, bool enable_dg, bool list0_only_base,
                                    const MgActivityEnc& enc);

// generate_picture_window_split (pd_process.c:859-:887): the activity-
// stepping walk over the mini-GOP stats table; the last recorded MG
// carries the buffer intra/idr counts.
void generatePictureWindowSplit(PdCtx* ctx, std::uint32_t pre_assignment_buffer_count,
                                std::uint32_t pre_assignment_buffer_intra_count,
                                std::uint32_t pre_assignment_buffer_idr_count);

// handle_incomplete_picture_window_map (pd_process.c:894-:924): the
// empty-window and gap-append branches + the final count writes.
void handleIncompletePictureWindowMap(PdCtx* ctx, std::uint32_t hierarchical_level,
                                      std::uint32_t pre_assignment_buffer_count,
                                      std::uint32_t pre_assignment_buffer_intra_count,
                                      std::uint32_t pre_assignment_buffer_idr_count);

// The pcs window is_pic_cutting_short_ra_mg (:930-:939) consumes.
struct CutShortPcs {
    std::uint32_t pred_struct_entry_count;  // pred_struct_ptr->pred_struct_entry_count
    std::uint8_t pred_type;                 // pred_struct_ptr->pred_type
    std::uint8_t idr_flag;
    std::uint8_t cra_flag;
};

// is_pic_cutting_short_ra_mg (pd_process.c:930-:939).
std::uint8_t isPicCuttingShortRaMg(const PdCtx& ctx, const CutShortPcs& pcs, std::uint32_t mg_idx);

// ---------------------------------------------------------------------------
// PD11: prune_refs + the scene-transition detector + the context init
// arithmetic.
// ---------------------------------------------------------------------------

// prune_refs (pd_process.c:1102-:1129): the list-count folds over the
// RPS node (the landed Av1RpsNode carrier).
void pruneRefs(Av1RpsNode& av1_rps, std::uint32_t ref_list0_count, std::uint32_t ref_list1_count);

// The pcs window scene_transition_detector (:258-:376) consumes. The
// reference's uint32_t*** picture_histogram travels as a flat
// [(w*4+h)*256 + bin] array (the named flattening deviation); the
// EbPtr-allocated ahd_running_avg/prev-average 2D arrays are the
// PdCtx's fixed [4][4] members.
struct ScenePcs {
    std::uint32_t picture_histogram[kMaxRegionsInWidth * kMaxRegionsInHeight * kHistogramNumberOfBins];
    std::uint64_t average_intensity_per_region[kMaxRegionsInWidth][kMaxRegionsInHeight];
    std::uint32_t enhanced_width;
    std::uint32_t enhanced_height;
};

// The scs window: picture_analysis_number_of_regions_per_width/height
// (sequence_control_set.h:145-:146).
struct SceneScs {
    std::uint32_t regions_per_width;
    std::uint32_t regions_per_height;
};

// scene_transition_detector (pd_process.c:258-:376): current =
// parent_pcs_window[1], future = parent_pcs_window[2]. Mutates the
// running average + reset_running_avg on the ctx; returns the
// scene-change decision.
bool sceneTransitionDetector(PdCtx* pd_ctx, const SceneScs& scs, const ScenePcs& current, const ScenePcs& future);

// svt_aom_picture_decision_context_ctor (pd_process.c:208-:256), the
// field-init arithmetic minus the walls: the FIFO pointer fetches and
// the prev_picture_histogram/ahd EB_ALLOCs are the EbPtr allocation
// wall (parked); the tf_pic_array memset is absent with the carrier.
void initPdContextDefaults(PdCtx* pd_ctx);

// ---------------------------------------------------------------------------
// PD12: the sframe type/qp/mg/rps decisions.
// ---------------------------------------------------------------------------

// The enc_ctx->sf_cfg window + the consumed EncodeContext field
// set_sframe_rps writes (encode_context.h:131).
struct SframeCfg {
    std::int32_t sframe_dist;
    std::uint8_t sframe_mode;
};

// The scs static_config window setup_sframe_qp consumes
// (scs->static_config.sframe_mode / sframe_qp / sframe_qp_offset /
// min_qp_allowed / max_qp_allowed).
struct SframeScs {
    std::uint8_t sframe_mode;
    std::uint32_t sframe_qp;
    std::int8_t sframe_qp_offset;
    std::uint8_t min_qp_allowed;
    std::uint8_t max_qp_allowed;
};

// The enc_ctx window set_sframe_rps consumes.
struct SframeEnc {
    std::uint32_t elapsed_non_cra_count;
};

// The ppcs window the sframe family consumes.
struct SframePcs {
    std::uint8_t temporal_layer_index;
    std::uint64_t picture_number;
    std::uint64_t decode_order;
    std::uint8_t frame_type;        // frm_hdr->frame_type (in/out)
    std::uint8_t picture_qp;        // out
    std::uint8_t qp_on_the_fly;     // out
    std::int8_t sframe_qp_offset;   // out
    std::uint8_t sframe_ref_pruned;  // out (always false here)
    // the scs static_config window
    std::uint8_t pred_structure;
    std::uint32_t hierarchical_levels;
    std::int32_t intra_period_length;
    std::uint32_t sframe_qp;        // static_config.sframe_qp
    std::int8_t sframe_qp_offset_cfg;  // static_config.sframe_qp_offset
    std::uint8_t min_qp_allowed;
    std::uint8_t max_qp_allowed;
    SFramePositions sframe_posi;
    Av1RpsNode av1_ref_signal;      // in/out (set_sframe_rps)
    std::uint8_t error_resilient_mode;  // frm_hdr->error_resilient_mode
};

// setup_sframe_qp (pd_process.c:1543-:1560): the DEC_POSI picture
// number fold, the explicit-qp clip through the (int8_t) cast chain,
// and the qp-offset picks.
void setupSframeQp(SframePcs* pcs, const SframeScs& scs);

// set_sframe_type (pd_process.c:1573-:1688): the STRICT/NEAREST/
// FLEXIBLE mode tree; the DEBUG_SFRAME fprintf is dead in the
// reference (EbDebugMacros.h defines it 0) and not ported. Calls
// setup_sframe_qp when the frame becomes an S-Frame.
void setSframeType(SframePcs* pcs, const SframeCfg& cfg, PdCtx* ctx);

// decide_sframe_mg (pd_process.c:1691-:1725): the next_arf_is_s /
// sframe_hier_lvls resets and the position/dist downgrade.
void decideSframeMg(SframePcs* pcs, const SframeCfg& cfg, PdCtx* ctx);

// set_sframe_rps (pd_process.c:1728-:1739).
void setSframeRps(SframePcs* pcs, SframeEnc* enc, PdCtx* ctx);

// ---------------------------------------------------------------------------
// PD13+: av1_generate_rps_info (pd_process.c:1913-:3510). The arms
// land as standalone 1:1 functions; the dispatching skeleton joins in
// the last slice.
// ---------------------------------------------------------------------------

// The scs->mrp_ctrls window the arms consume.
struct RpsMrpCtrls {
    std::uint8_t flat_max_refs;
    std::uint8_t more_5L_refs;
    std::uint8_t referencing_scheme;
    std::uint8_t ld_reduce_ref_buffs;
    std::uint8_t base_ref_list0_count;
    std::uint8_t base_ref_list1_count;
    std::uint8_t non_base_ref_list0_count;
    std::uint8_t non_base_ref_list1_count;
};

// The pcs/scs window av1_generate_rps_info consumes (the ppcs + scs +
// enc_ctx->sf_cfg walls flattened onto one carrier; the
// pred_struct_ptr dereference flattened to pred_type +
// pred_struct_entry_count).
struct RpsPcs {
    std::uint8_t slice_type;
    std::uint8_t frame_type;           // frm_hdr->frame_type (in/out)
    std::uint8_t temporal_layer_index;
    std::uint8_t hierarchical_levels;  // pcs->hierarchical_levels
    std::uint8_t is_overlay;
    std::uint64_t picture_number;
    std::uint8_t pred_type;            // pred_struct_ptr->pred_type
    std::uint8_t update_type;          // pcs->update_type (frame_is_boosted)
    std::uint8_t is_ref;               // in/out
    std::uint8_t ref_list0_count;      // in/out
    std::uint8_t ref_list1_count;      // in/out
    std::uint8_t show_frame;           // frm_hdr->show_frame (in/out)
    std::uint8_t has_show_existing;    // pcs->has_show_existing (in/out)
    std::uint8_t show_existing_frame;  // frm_hdr->show_existing_frame (the index, in/out)
    Av1RpsNode av1_ref_signal;         // in/out
    // the scs window
    std::uint8_t allintra;
    std::uint8_t rtc;                  // static_config.rtc
    std::uint8_t pred_structure;       // static_config.pred_structure
    std::uint8_t rate_control_mode;    // static_config.rate_control_mode
    std::uint32_t scs_hierarchical_levels;  // static_config.hierarchical_levels
    RpsMrpCtrls mrp;
    // enc_ctx->sf_cfg + the sframe static_config fields
    std::int32_t sframe_dist;
    std::uint8_t sframe_mode;
    SFramePositions sframe_posi;
    std::uint32_t sframe_qp;
    std::int8_t sframe_qp_offset_cfg;
    std::uint8_t min_qp_allowed;
    std::uint8_t max_qp_allowed;
    std::uint64_t decode_order;
    std::int32_t intra_period_length;  // static_config.intra_period_length
    // the sframe qp outputs (setup_sframe_qp writes through the bridge)
    std::uint8_t picture_qp;
    std::uint8_t qp_on_the_fly;
    std::int8_t sframe_qp_offset;
    // the ref-mgmt bookkeeping (the PdPcsRefMgmt bridge inputs)
    std::uint32_t ref_mgmt_store_id;
    std::uint32_t ref_mgmt_clear_id;
    std::uint32_t ref_mgmt_use_id;
    std::uint8_t max_managed_refs;  // scs->static_config.max_managed_refs
    // the display-params window (set_frame_display_params)
    std::uint32_t pred_struct_entry_count;
};

// pd_process.c:169-:170 CIRC_INC/CIRC_DEC, verbatim.
constexpr std::uint8_t circInc(std::uint8_t val, int start, int end) {
    return ((int)(val + 1) > end) ? static_cast<std::uint8_t>(start) : static_cast<std::uint8_t>(val + 1);
}
constexpr std::uint8_t circDec(std::uint8_t val, int start, int end) {
    return (((int)val - 1) < start) ? static_cast<std::uint8_t>(end) : static_cast<std::uint8_t>(val - 1);
}

// The set_ref_list_counts bridge: the landed PD4 carrier built from
// the RpsPcs window (frame_is_boosted = frame_is_intra_only ||
// update_type ARF/GF, enc_mode_config.h:97-:110; the incomp-mg rule
// is the landed isIncompMgFrame).
void rpsSetRefListCounts(RpsPcs& pcs, const PdCtx& ctx);

// The RTC-flat arm (pd_process.c:1958-:1990).
void rpsInfoRtcFlat(RpsPcs& pcs, PdCtx& ctx, std::uint32_t mg_idx);

// The LD-CQP arm (pd_process.c:1991-:2068); pic_idx is the function's
// own parameter (the reference reads pic_idx, not a pcs field).
void rpsInfoLdCqp(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The LD-CBR arm (pd_process.c:2069-:2242).
void rpsInfoLdCbr(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The RA HL0 flat arm (pd_process.c:2244-:2275).
void rpsInfoRaHl0(RpsPcs& pcs, PdCtx& ctx, std::uint32_t mg_idx);

// The RA HL1 arm (pd_process.c:2276-:2373).
void rpsInfoRaHl1(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The RA HL2 arm (pd_process.c:2374-:2515).
void rpsInfoRaHl2(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The RA HL3 arm (pd_process.c:2516-:2717).
void rpsInfoRaHl3(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The RA HL4 arm (pd_process.c:2718-:3018).
void rpsInfoRaHl4(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The RA HL5 arm (pd_process.c:3019-:3489).
void rpsInfoRaHl5(RpsPcs& pcs, PdCtx& ctx, std::uint32_t pic_idx, std::uint32_t mg_idx);

// The full dispatch (pd_process.c:1913-:3510): the allintra/is-ref
// head, the I-slice/KF early return, the sframe gate, the arm chain,
// the S_FRAME rps, the ref-mgmt events and the overlay mask reset.
// DEVIATION (named): the reference's final
// SVT_ERROR("Unsupported MG structure!")+exit(0) arm is a silent
// no-op - the port has no error channel.
void generateRpsInfo(RpsPcs& pcs, PdCtx& ctx, SframeEnc& enc, std::uint32_t pic_idx, std::uint32_t mg_idx);

// P4-6: the RPS output projected onto the frame-header state the l8
// StreamConfig/FrameConfig writer and the session consume (refresh mask,
// primary_ref inference, ref_dpb_index, ref list counts, show flags). For a
// KEY_FRAME or INTRA_ONLY_FRAME, primary_ref_frame is inferred as
// PRIMARY_REF_NONE (7) (spec 5.9.2; reference resource_coordination_process.c:
// 411 default + pic_manager_process.c:866/871 for inter).
//
// P4-6 F1: frameEndCdfUpdateMode models the reference's default
// pcs->frame_end_cdf_update_mode = 1 (enc_mode_config.c:2162/2357/2507):
// pic_manager_process.c:862-868 sets I_SLICE primary_ref = PRIMARY_REF_NONE
// (7), non-I primary_ref = ref_index (0 for P_SLICE: :803 initialises
// ref_index = 0 and only B_SLICE updates it; the RA P4-7 slice adds the
// B-slice max-temporal-layer rule) and refresh_frame_context =
// REFRESH_FRAME_CONTEXT_BACKWARD (1 -> header bit 0, entropy_coding.c:
// 3548-3554). mode 0 keeps the pre-F1 projection (primary_ref 7,
// refresh_frame_context DISABLED = 0, F0's still_picture/primary-ref-none
// streams unchanged). primary_ref_frame 0 selects ref_frame_idx[0] = LAST,
// i.e. the DPB slot ref_dpb_index[0] refreshed by the previous frame.
struct RpsHeaderState {
    std::uint8_t frame_type;
    std::uint8_t refresh_frame_mask;
    std::uint8_t primary_ref_frame;
    std::uint8_t refresh_frame_context;
    std::uint8_t is_ref;
    std::uint8_t show_frame;
    std::uint8_t has_show_existing;
    std::uint8_t show_existing_frame;
    std::uint8_t ref_list0_count;
    std::uint8_t ref_list1_count;
    std::uint8_t ref_dpb_index[7];
};

void rpsHeaderState(const RpsPcs& pcs, RpsHeaderState* out, int frameEndCdfUpdateMode = 0);

// ---------------------------------------------------------------------------
// PD17: the overlay analysis (pd_process.c:3515-:3594).
// ---------------------------------------------------------------------------

// The EbColorFormat ordinals (EbSvtAv1Formats.h:110).
constexpr std::uint8_t kEbYuv400 = 0;
constexpr std::uint8_t kEbYuv420 = 1;
constexpr std::uint8_t kEbYuv422 = 2;
constexpr std::uint8_t kEbYuv444 = 3;

// The pcs window the overlay family consumes. The EbPictureBufferDesc
// and pa-ref-object walls flatten to the plane windows; the
// chroma_downsampled_pic pointer swap flattens to the
// chroma_ds_is_input flag.
struct OverlayPcs {
    // enhanced_pic (input_pic)
    const std::uint8_t* input_y;
    std::uint32_t input_y_stride;
    std::uint32_t input_width;
    std::uint32_t input_height;
    std::uint8_t color_format;
    // the padded picture (the pa-ref object's input_padded_pic)
    std::uint8_t* padded_y;
    std::uint32_t padded_y_stride;
    // chroma_downsampled_pic (in/out; when the color format is 422/444
    // the reference re-points it at a DS buffer, else AT the input)
    std::uint8_t* chroma_ds_y;
    std::uint32_t chroma_ds_y_stride;
    bool chroma_ds_is_input;
    // the alt-ref ppcs window initialize_overlay_frame copies from
    std::uint64_t last_idr_picture;
    std::uint8_t pred_structure;
    std::uint32_t pred_struct_index;
    std::uint32_t pic_idx_in_mg;
    std::uint8_t hierarchical_levels;
    std::uint32_t pre_assignment_buffer_count;
    std::uint8_t alt_sc_class[5];
    // the pcs outputs
    std::uint8_t scene_change_flag;
    std::uint8_t cra_flag;
    std::uint8_t idr_flag;
    std::uint8_t hierarchical_layers_diff;
    std::uint8_t init_pred_struct_position_flag;
    std::uint8_t slice_type;
    std::uint8_t temporal_layer_index;
    std::uint8_t is_highest_layer;
    std::uint8_t ref_list0_count;
    std::uint8_t ref_list1_count;
    std::uint8_t sc_class[5];
};

// The five callee walls (svt_aom_pad_picture_to_multiple_of_min_blk_
// size_dimensions, svt_aom_picture_pre_processing_operations - the
// A11 wall pic_analysis_process.c:513, svt_aom_down_sample_chroma -
// the A11 wall :77, svt_aom_pad_picture_to_multiple_of_sb_dimensions,
// svt_aom_downsample_filtering_input_picture,
// svt_aom_gathering_picture_statistics) threaded as callables; the
// pcs/scs travel opaquely exactly as the reference passes them.
struct OverlayCallees {
    void (*padToMinBlk)(void* scs, void* input_pic);
    void (*preProcessingOperations)(void* pcs, void* scs);
    void (*downSampleChroma)(void* input_pic, void* chroma_ds_pic);
    void (*padToSb)(void* input_padded_pic);
    void (*downsampleFiltering)(void* pcs, void* input_padded_pic, void* quarter_pic, void* sixt_pic);
    void (*gatheringStatistics)(void* scs, void* pcs, void* input_padded_pic, const void* sixt_pic);
};

// perform_simple_picture_analysis_for_overlay (pd_process.c:3515-:3568):
// the composition; the R2R padded-copy loop and the sc_class copies
// are ported inline.
void performSimplePictureAnalysisForOverlay(OverlayPcs& pcs, void* scs, const OverlayCallees& callees);

// initialize_overlay_frame (pd_process.c:3573-:3594): the field
// copies + the analysis composition tail.
void initializeOverlayFrame(OverlayPcs& pcs, const OverlayPcs& alt_ref_pcs, const OverlayCallees& callees);

// ---------------------------------------------------------------------------
// PD18: the remaining carrier-able helpers.
// ---------------------------------------------------------------------------

// calc_ahd (pd_process.c:56-:84): the histogram AHD over the region
// grid; the reference's uint32_t*** histograms travel as the flat
// [(w*4+h)*256 + bin] columns (the named flattening deviation).
std::uint32_t calcAhd(const std::uint32_t* input_hist, const std::uint32_t* ref_hist,
                      std::uint32_t regions_per_width, std::uint32_t regions_per_height,
                      std::uint32_t region_width, std::uint32_t region_height, std::uint8_t* active_region_cnt);

// definitions.h:320-:322 the TF caps; INVALID_LUMA = 256 (:93).
constexpr std::uint32_t kTfMaxBaseRefPics = 7;
constexpr std::uint32_t kTfMaxL1RefPics6L = 2;
constexpr std::uint32_t kTfMaxL1RefPicsSub6L = 1;
constexpr std::int32_t kInvalidLuma = 256;

// svt_aom_tf_max_ref_per_struct (Globals/enc_handle.c:2502-:2516 - the
// named cross-area dependency of the pd TF spans; the direction param
// is the reference's own (void)).
std::uint32_t tfMaxRefPerStruct(std::uint32_t hierarchical_levels, std::uint8_t type, bool direction);

// The low-delay TF store/release windows.
struct LowDelayScs {
    std::uint8_t sframe_mode;
    std::uint32_t hierarchical_levels;   // static_config
    std::uint32_t max_num_past_pics;     // tf_params_per_type[1]
    std::uint8_t temporal_layer_index;   // pcs->temporal_layer_index
    std::uint32_t pic_idx_in_mg;         // pcs->pic_idx_in_mg
};

// The live-count wall (the svt_object_inc_live_count/svt_release_
// object calls) threaded as callables.
struct TfLiveCountWall {
    void* user;
    void (*inc)(void* user, void* pic);
    void (*releaseEntry)(void* user, void* pic);
};

// low_delay_store_tf_pictures (pd_process.c:4140-:4158): the store
// condition + the tf_pic_array append; the five live-count
// increments are the wall (one wall call per stored picture).
void lowDelayStoreTfPictures(PdCtx* ctx, void* pic, const LowDelayScs& scs, const TfLiveCountWall& wall);

// low_delay_release_tf_pictures (pd_process.c:4164-:4182): the
// releases (one wall call per entry) + the array reset.
void lowDelayReleaseTfPictures(PdCtx* ctx, const TfLiveCountWall& wall);

// The pcs window of the per-picture decision helpers.
struct TfPcsLike {
    std::uint8_t frame_type;
    std::uint8_t slice_type;
    std::uint8_t pred_structure;
    std::uint32_t hierarchical_levels;
    std::uint8_t temporal_layer_index;
    std::uint32_t frame_offset;
    std::uint8_t update_type;
    std::uint32_t layer_depth;
    std::uint64_t picture_number;
    std::uint8_t scene_change_flag;
    std::uint8_t cra_flag;
    std::uint64_t avg_luma;
};

// set_layer_depth (pd_process.c:4597-:4604).
void setLayerDepth(TfPcsLike& pcs);

// set_frame_update_type (pd_process.c:4612-:4631); kIntnlArfUpdate is
// the SVT_AV1_INTNL_ARF_UPDATE ordinal 6 (pd_helpers.h).
void setFrameUpdateType(TfPcsLike& pcs);

// set_gf_group_param (pd_process.c:4633-:4636).
void setGfGroupParam(TfPcsLike& pcs);

// The scs window get_pic_idx_in_mg consumes.
struct GetPicIdxScs {
    std::uint8_t pred_structure;
    std::uint8_t sframe_mode;
    std::uint64_t pred_struct_position;      // enc_ctx->pred_struct_position
    std::uint32_t pred_struct_entry_count;   // pcs->pred_struct_ptr->pred_struct_entry_count
    std::uint64_t last_idr_picture;          // scs->enc_ctx->last_idr_picture
};

// get_pic_idx_in_mg (pd_process.c:4893-:4913); the pcs out is
// frame_offset.
std::uint32_t getPicIdxInMg(TfPcsLike& pcs, const PdCtx& ctx, const GetPicIdxScs& scs, std::uint32_t pic_idx,
                            std::uint32_t mini_gop_index);

// The pcs window set_ref_frame_sign_bias + update_sframe_ref_order_
// hint consume.
struct SignBiasPcs {
    std::uint8_t enable_order_hint;
    std::uint8_t order_hint_bits;
    std::uint32_t cur_order_hint;
    std::uint32_t ref_order_hint[kRefFrames];
    std::int32_t ref_frame_sign_bias[kRefFrames];
    std::uint32_t dpb_order_hint[kRefFrames];
    std::uint8_t pred_structure;
    std::uint64_t picture_number;
    std::uint8_t refresh_mask;  // av1_ref_signal.refresh_frame_mask
};

// set_ref_frame_sign_bias (pd_process.c:4915-:4927).
void setRefFrameSignBias(SignBiasPcs& pcs);

// update_sframe_ref_order_hint (pd_process.c:4542-:4561).
void updateSframeRefOrderHint(SignBiasPcs& pcs, PdCtx& ctx);

// The MrpCtrls window update_count_try consumes.
struct TryMrp {
    std::uint8_t base_ref_list0_count;
    std::uint8_t base_ref_list1_count;
    std::uint8_t non_base_ref_list0_count;
    std::uint8_t non_base_ref_list1_count;
};

// The pcs window update_count_try / get_similar_ref_brightness consume.
struct TryPcs {
    std::uint8_t slice_type;
    std::uint8_t frame_type;
    std::uint8_t update_type;
    std::uint32_t hierarchical_levels;
    std::uint8_t ref_list0_count;
    std::uint8_t ref_list1_count;
    std::uint8_t ref_list0_count_try;
    std::uint8_t ref_list1_count_try;
    std::uint64_t avg_luma;
    std::uint64_t ref0_avg_luma;
    std::uint64_t ref1_avg_luma;
};

// update_count_try (pd_process.c:4528-:4537): frame_is_boosted picks
// the caps.
void updateCountTry(TryPcs& pcs, const TryMrp& mrp);

// get_similar_ref_brightness (pd_process.c:4272-:4287): the pa-ref
// avg_luma fields flattened onto the carrier.
bool getSimilarRefBrightness(const TryPcs& pcs);

// copy_histograms (pd_process.c:4724-:4738): the flat ctx columns.
void copyHistograms(const ScenePcs& pcs, PdCtx* ctx);

// The scs window perform_scene_change_detection consumes.
struct SceneScsLike {
    std::uint8_t scene_change_detection;
    std::uint8_t sharpness_scene_transition;  // vq_ctrls.sharpness_ctrls
    std::uint32_t regions_per_width;
    std::uint32_t regions_per_height;
};

// perform_scene_change_detection (pd_process.c:4703-:4721): the
// pd_window travels as the three-pcs span (past/current/future).
void performSceneChangeDetection(TfPcsLike& pcs, PdCtx& ctx, const SceneScsLike& scs, const ScenePcs* pd_window);

}  // namespace pd
}  // namespace pipeline
