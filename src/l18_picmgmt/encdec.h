// l18_picmgmt - the enc_dec_segments.c + enc_dec_tasks.c/.h +
// enc_dec_results.c/.h families (A10Q).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_dec_segments.c,
// enc_dec_segments.h, enc_dec_tasks.c, enc_dec_results.c. Struct-free carrier
// pattern (the A10P picmgmt.h precedent): the reference pokes EncDecSegments /
// EncDecTasks / EncDecResults directly; the carriers below hold the verbatim
// field sets. No reference headers.
#pragma once

#include <cstddef>
#include <cstdint>

#include "picmgmt.h"

namespace l18_picmgmt {

// ---------------------------------------------------------------------------
// enc_dec_segments.h defines + index macros (verbatim).
// ---------------------------------------------------------------------------

// ENCDEC_SEGMENTS_MAX_COL_COUNT / _MAX_ROW_COUNT (enc_dec_segments.h:24-25).
constexpr std::uint32_t encdecSegmentsMaxColCount = 60;
constexpr std::uint32_t encdecSegmentsMaxRowCount = 37;
// _MAX_BAND_COUNT (:26) = 60 + 37 (unparenthesized macro; kept verbatim
// semantics - addition binds left of the surrounding arithmetic the same way
// the reference's users spell it).
constexpr std::uint32_t encdecSegmentsMaxBandCount = 60 + 37;

// BAND_TOTAL_COUNT (enc_dec_segments.h:31) = rows + cols - 1.
constexpr std::uint32_t bandTotalCount(std::uint32_t sb_row_total_count, std::uint32_t sb_col_total_count) {
    return (sb_row_total_count) + (sb_col_total_count) - 1;
}
// ROW_INDEX (enc_dec_segments.h:32-33).
constexpr std::uint32_t rowIndex(std::uint32_t y_sb_index, std::uint32_t segment_row_count,
                                 std::uint32_t sb_row_total_count) {
    return (((y_sb_index) * (segment_row_count)) / (sb_row_total_count));
}
// BAND_INDEX (enc_dec_segments.h:34-35).
constexpr std::uint32_t bandIndex(std::uint32_t x_sb_index, std::uint32_t y_sb_index,
                                  std::uint32_t segment_band_count, std::uint32_t sb_band_total_count) {
    return ((((x_sb_index) + (y_sb_index)) * (segment_band_count)) / (sb_band_total_count));
}
// SEGMENT_INDEX (enc_dec_segments.h:36).
constexpr std::uint32_t segmentIndex(std::uint32_t row_index, std::uint32_t band_index,
                                     std::uint32_t segment_band_count) {
    return (((row_index) * (segment_band_count)) + (band_index));
}

// EncDecSegDependencyMap (enc_dec_segments.h:41-44), verbatim fields.
struct EncDecSegDependencyMap {
    std::uint8_t* dependency_map;
    EbHandle update_mutex;
};

// EncDecSegSegmentRow (enc_dec_segments.h:46-51), verbatim fields.
struct EncDecSegSegmentRow {
    std::uint16_t starting_seg_index;
    std::uint16_t ending_seg_index;
    std::uint16_t current_seg_index;
    EbHandle assignment_mutex;
};

// EncDecSegments (enc_dec_segments.h:56-74), verbatim fields. The dctor
// pointer is not carried (the object-lifecycle shell is parked, the A10P
// precedent).
struct EncDecSegments {
    EncDecSegDependencyMap dep_map;
    EncDecSegSegmentRow* row_array;

    std::uint16_t* x_start_array;
    std::uint16_t* y_start_array;
    std::uint16_t* valid_sb_count_array;

    std::uint32_t segment_band_count;
    std::uint32_t segment_row_count;
    std::uint32_t segment_ttl_count;
    std::uint32_t sb_band_count;
    std::uint32_t sb_row_count;

    std::uint32_t segment_max_band_count;
    std::uint32_t segment_max_row_count;
    std::uint32_t segment_max_total_count;
};

// ---------------------------------------------------------------------------
// enc_dec_tasks.h defines + carriers.
// ---------------------------------------------------------------------------

// ENCDEC_TASKS_MDC_INPUT / _ENCDEC_INPUT / _CONTINUE / _SUPERRES_INPUT
// (enc_dec_tasks.h:21-24, verbatim values).
constexpr std::uint32_t ENCDEC_TASKS_MDC_INPUT = 0;
constexpr std::uint32_t ENCDEC_TASKS_ENCDEC_INPUT = 1;
constexpr std::uint32_t ENCDEC_TASKS_CONTINUE = 2;
constexpr std::uint32_t ENCDEC_TASKS_SUPERRES_INPUT = 3;

// EncDecTasks (enc_dec_tasks.h:29-35), verbatim fields. The dctor pointer is
// not carried (the object-lifecycle shell is parked).
struct EncDecTasks {
    void* pcs_wrapper;
    std::uint32_t input_type;
    std::int16_t enc_dec_segment_row;
    std::uint16_t tile_group_index;
};

// svt_aom_enc_dec_segments_ctor (enc_dec_segments.c:36-69). The reference's
// EB_MALLOC_ARRAY is the standard heap here (named deviation, the A10P
// segmentationMapCtor precedent); the mutexes are the real svt_threads
// createMutex (the landed :405-:470 quartet).
EbErrorType segmentsCtor(EncDecSegments* segments_ptr, std::uint32_t segment_col_count,
                         std::uint32_t segment_row_count);
void segmentsDctor(EncDecSegments* segments_ptr);

// svt_aom_enc_dec_segments_init (enc_dec_segments.c:71-148).
void segmentsInit(EncDecSegments* segments_ptr, std::uint32_t segColCount, std::uint32_t segRowCount,
                  std::uint32_t pic_width_sb, std::uint32_t pic_height_sb);

// assign_enc_dec_segments (enc_dec_process.c:248-346): the segment-assignment
// state machine. The mutexes are the real svt_threads blockOnMutex/
// releaseMutex; the feedback fifo (svt_get_empty_object + EncDecTasks fill +
// svt_post_full_object, :329-:337) is threaded as the EncDecFeedbackSink
// hook (named deviation: the EbObjectWrapper pool wall) - the port fills a
// local EncDecTasks and hands it to the sink exactly as the reference fills
// the pooled object.
struct EncDecFeedbackSink {
    void* userData;
    void (*post)(void* userData, const EncDecTasks& feedbackTask);
};
bool assignEncDecSegments(EncDecSegments* segmentPtr, std::uint16_t* segmentInOutIndex, EncDecTasks* taskPtr,
                          const EncDecFeedbackSink& srmFifo);

// The kernel_iter segment-walk head (enc_dec_process.c:2812-:2821), as a
// named out-struct.
struct SegWalkRange {
    std::uint32_t xSbStart;
    std::uint32_t ySbStart;
    std::uint32_t sbStartIndex;
    std::uint32_t sbSegmentCount;
    std::uint32_t segmentBandSize;
};
void segmentWalkRange(const EncDecSegments* segments_ptr, std::uint32_t segment_index,
                      std::uint32_t tile_group_width_in_sb, SegWalkRange* out);

// ---------------------------------------------------------------------------
// enc_dec_process.c spans (the reset family + copy_mv_rate).
// ---------------------------------------------------------------------------

// MV magnitude constants (cabac_context_model.h:189-:195, verbatim values;
// duplicated from l16_rdo/rate_est.h - l18 cannot link l16, the SYM1
// duplication precedent).
#define MV_JOINTS 4
#define MV_CLASSES 11
#define CLASS0_BITS 1
#define CLASS0_SIZE (1 << CLASS0_BITS)
#define MV_OFFSET_BITS (MV_CLASSES + CLASS0_BITS - 2)
#define MV_FP_SIZE 4
#define MV_MAX_BITS (MV_CLASSES + CLASS0_BITS + 2)
#define MV_MAX ((1 << MV_MAX_BITS) - 1)
#define MV_VALS ((MV_MAX << 1) + 1)

// MdRateEstimationContext (md_rate_estimation.h), minimal carry: exactly the
// fields copy_mv_rate consumes (the AN17 struct-carry precedent; the full
// context stays in l16 where its consumers live).
struct MdRateEstCtxCarrier {
    std::int32_t nmv_vec_cost[MV_JOINTS];
    std::int32_t nmv_costs[2][MV_VALS];
    std::int32_t nmv_costs_hp[2][MV_VALS];
    const std::int32_t* nmvcoststack[2];
    std::int32_t dv_cost[2][MV_VALS];
    std::int32_t dv_joint_cost[MV_JOINTS];
};

// FrameHeader (frame_header.h), minimal carry: the two flags copy_mv_rate
// reads.
struct FhdrCarrier {
    std::uint8_t allow_high_precision_mv;
    std::uint8_t allow_intrabc;
};

// copy_mv_rate (enc_dec_process.c:36-56).
void copyMvRate(const MdRateEstCtxCarrier* src, const FhdrCarrier* frm_hdr, MdRateEstCtxCarrier* dst);

// reset_segmentation_map (enc_dec_process.c:132-136): memset
// ~0 (i.e. 0xFF) over map_size when data is non-null.
void resetSegmentationMap(SegmentationNeighborMap* segmentation_map);

// NeighborArrayUnit (neighbor_arrays.h:41-51), the consumed field set +
// svt_aom_neighbor_array_unit_reset (neighbor_arrays.c:54-68). Duplicated
// from l6_pipeline/coding_loop_helpers.h - l18 cannot link l6 (the SYM1
// duplication precedent); NEIGHBOR_ARRAY_INVALID = ~0 (neighbor_arrays.h:30).
constexpr int NEIGHBOR_ARRAY_INVALID = ~0;
struct NeighborArrayUnit {
    std::uint8_t* left_array;
    std::uint8_t* top_array;
    std::uint8_t* top_left_array;
    std::uint32_t left_array_size;
    std::uint32_t top_array_size;
    std::uint32_t top_left_array_size;
    std::uint8_t unit_size;
    std::uint8_t granularity_log2;
};
void neighborArrayUnitReset(NeighborArrayUnit* na_unit_ptr);

// reset_encode_pass_neighbor_arrays (enc_dec_process.c:141-166): the pcs
// ep_* neighbor-array slice, indexed [tile_idx]. The SVT_EFFECTIVE_IS_16BIT_
// PIPELINE fork threads as the is16bitPipeline parameter (the CONFIG macro
// is an identity at the pinned build, EbConfigMacros.h:292-:294).
struct EpNaCarrier {
    NeighborArrayUnit* const* ep_luma_recon_na;                  // [tile]
    NeighborArrayUnit* const* ep_cb_recon_na;                    // [tile]
    NeighborArrayUnit* const* ep_cr_recon_na;                    // [tile]
    NeighborArrayUnit* const* ep_luma_dc_sign_level_coeff_na;   // [tile]
    NeighborArrayUnit* const* ep_cb_dc_sign_level_coeff_na;     // [tile]
    NeighborArrayUnit* const* ep_cr_dc_sign_level_coeff_na;     // [tile]
    NeighborArrayUnit* const* ep_luma_dc_sign_level_coeff_na_update; // [tile]
    NeighborArrayUnit* const* ep_cb_dc_sign_level_coeff_na_update;   // [tile]
    NeighborArrayUnit* const* ep_cr_dc_sign_level_coeff_na_update;   // [tile]
    NeighborArrayUnit* const* ep_partition_context_na;          // [tile]
    NeighborArrayUnit* const* ep_txfm_context_na;               // [tile]
    NeighborArrayUnit* const* ep_luma_recon_na_16bit;           // [tile]
    NeighborArrayUnit* const* ep_cb_recon_na_16bit;             // [tile]
    NeighborArrayUnit* const* ep_cr_recon_na_16bit;             // [tile]
    bool pic_bypass_encdec;
    bool is16bitPipeline;
};
void resetEncodePassNeighborArrays(const EpNaCarrier& pcs, std::uint16_t tile_idx);

// TileGroupInfo (pcs.h:421-:433), verbatim fields.
struct TileGroupInfo {
    std::uint16_t tile_group_sb_start_x;
    std::uint16_t tile_group_sb_start_y;
    std::uint16_t tile_group_sb_end_x;
    std::uint16_t tile_group_sb_end_y;
    std::uint16_t tile_group_width_in_sb;
    std::uint16_t tile_group_height_in_sb;
    std::uint16_t tile_group_tile_start_x;
    std::uint16_t tile_group_tile_start_y;
    std::uint16_t tile_group_tile_end_x;
    std::uint16_t tile_group_tile_end_y;
};

// The svt_aom_lambda_assign call (enc_dec_process.c:176-:188) threads as a
// hook (named deviation: the l15_rc link wall - the landed lambdaAssign is
// l15's, l18 cannot link l15, the SYM1 precedent).
struct EncDecLambdaHook {
    void* userData;
    void (*assign)(void* userData, std::uint32_t* fast_lambda, std::uint32_t* full_lambda, int bit_depth,
                   std::uint32_t base_q_idx);
};

// reset_enc_dec (enc_dec_process.c:171-207): the ed_ctx field writes, the
// two lambda-hook calls, the segment-0 tile-group walk resetting the
// segmentation map (tile group 0 only) and every tile's ep NA arrays
// (tile_idx = c + r * tile_cols).
struct ResetEncDecCarrier {
    bool* ed_is16bit;         // ed_ctx->is_16bit (written)
    std::uint32_t* ed_bit_depth; // ed_ctx->bit_depth (written)
    std::uint16_t ed_tile_group_index; // ed_ctx->tile_group_index (read)
    std::uint32_t* ed_pic_fast_lambda; // [2], written through the hook
    std::uint32_t* ed_pic_full_lambda; // [2], written through the hook
    EncDecLambdaHook lambda;
    bool scs_is16bitPipeline; // SVT_EFFECTIVE_IS_16BIT_PIPELINE(scs->is_16bit_pipeline)
    std::uint32_t scs_encoder_bit_depth; // scs->static_config.encoder_bit_depth
    std::uint32_t base_q_idx; // ppcs->frm_hdr.quantization_params.base_q_idx
    const TileGroupInfo* tile_group_info; // ppcs->tile_group_info, indexed [ed_tile_group_index]
    std::uint8_t tile_cols;   // ppcs->av1_cm->tiles_info.tile_cols
    SegmentationNeighborMap* segmentation_neighbor_map;
    const EpNaCarrier* ep_na;
};
void resetEncDec(ResetEncDecCarrier* c, std::uint32_t segment_index);

// ---------------------------------------------------------------------------
// enc_dec_results.h carriers. The creator (enc_dec_results.c:22-30) is the
// EB_NEW pool shell - parked named; the struct fields carry verbatim.
// ---------------------------------------------------------------------------

// EncDecResults (enc_dec_results.h:24-27), verbatim fields.
struct EncDecResults {
    void* pcs_wrapper;
};

// DlfResults (enc_dec_results.h:29-33), verbatim fields.
struct DlfResults {
    void* pcs_wrapper;
    std::uint32_t segment_index;
};

// CdefResults (enc_dec_results.h:35-39), verbatim fields.
struct CdefResults {
    void* pcs_wrapper;
    std::uint32_t segment_index;
};

// RestResults (enc_dec_results.h:41-45), verbatim fields.
struct RestResults {
    void* pcs_wrapper;
    std::uint16_t tile_index;
};

// ---------------------------------------------------------------------------
// enc_dec_process.c: the SSIM/SSE quality arithmetic (the file's own copies;
// svt_aom_similarity itself landed in l16_rdo/md_slices as MD1's charge -
// this file's span re-lands it here with the named deviation that the
// arithmetic is duplicated in-tree, the SYM1 precedent).
// ---------------------------------------------------------------------------

// svt_aom_ssim_parms_8x8_c (enc_dec_process.c:607-619): the five 8x8-window
// sums over the strided uint8 planes.
void ssimParms8x8(const std::uint8_t* s, int sp, const std::uint8_t* r, int rp, std::uint32_t* sum_s,
                  std::uint32_t* sum_r, std::uint32_t* sum_sq_s, std::uint32_t* sum_sq_r, std::uint32_t* sum_sxr);

// svt_aom_highbd_ssim_parms_8x8_c (enc_dec_process.c:621-:636): the hbd
// twins. The uint16 planes alias through the uint8-typed parameters (the
// svt_aom_ssim_calculations call sites cast at :867-:889, the l17 sseHighbd
// aliasing deviation).
void ssimParms8x8Highbd(const std::uint8_t* s, int sp, const std::uint8_t* sinc, int spinc, const std::uint16_t* r,
                        int rp, std::uint32_t* sum_s, std::uint32_t* sum_r, std::uint32_t* sum_sq_s,
                        std::uint32_t* sum_sq_r, std::uint32_t* sum_sxr);

// svt_aom_similarity (enc_dec_process.c:645-671) + the cc ladder
// (:638-:643, verbatim values). DEVIATION (named): this arithmetic landed
// in l16_rdo/md_slices as MD1's charge (enc_dec_process.c:638-:671 was
// quoted there); the l18 link wall duplicates it here (the SYM1
// precedent) so the file's own span is self-contained.
double similarity(std::uint32_t sum_s, std::uint32_t sum_r, std::uint32_t sum_sq_s, std::uint32_t sum_sq_r,
                  std::uint32_t sum_sxr, int count, std::uint32_t bd);

// ssim_8x8 (enc_dec_process.c:673-:677) + highbd_ssim_8x8 (:679-:690): the
// per-window compositions (parms + similarity, the hbd twin shifting the
// sums by shift and 2*shift).
double ssim8x8(const std::uint8_t* s, int sp, const std::uint8_t* r, int rp);
double highbdSsim8x8(const std::uint8_t* s, int sp, const std::uint8_t* sinc, int spinc, const std::uint16_t* r,
                     int rp, std::uint32_t bd, std::uint32_t shift);

// aom_ssim2 (enc_dec_process.c:692-:717) + aom_highbd_ssim2 (:719-:744):
// the 8x8 moving window on the 4x4 grid; NAN when width <= 8 or height <= 8.
double aomSsim2(const std::uint8_t* img1, int stride_img1, const std::uint8_t* img2, int stride_img2, int width,
                int height);
double aomHighbdSsim2(const std::uint8_t* img1, int stride_img1, const std::uint8_t* img1inc, int stride_img1inc,
                      const std::uint16_t* img2, int stride_img2, int width, int height, std::uint32_t bd,
                      std::uint32_t shift);

// get_sse_10bit (enc_dec_process.c:909-:924).
std::int64_t getSse10bit(const std::uint8_t* a_hi, std::int32_t a_hi_stride, const std::uint8_t* a_lo,
                         std::int32_t a_lo_stride, const std::uint16_t* b, std::int32_t b_stride, std::int32_t width,
                         std::int32_t height);

// ---------------------------------------------------------------------------
// enc_dec_process.c: the MD scan family (:1394-:1534). The BlockSize / Part
// / PdPass / Pd1Level enums and the geometry tables duplicate l7/l16 (the
// SYM1 precedent); values verbatim from common_utils.c:286-:293 and
// definitions.h:883-:940.
// ---------------------------------------------------------------------------

// BlockSize (definitions.h:883-:905), verbatim order.
enum BlockSize {
    BLOCK_4X4,
    BLOCK_4X8,
    BLOCK_8X4,
    BLOCK_8X8,
    BLOCK_8X16,
    BLOCK_16X8,
    BLOCK_16X16,
    BLOCK_16X32,
    BLOCK_32X16,
    BLOCK_32X32,
    BLOCK_32X64,
    BLOCK_64X32,
    BLOCK_64X64,
    BLOCK_64X128,
    BLOCK_128X64,
    BLOCK_128X128,
    BLOCK_4X16,
    BLOCK_16X4,
    BLOCK_8X32,
    BLOCK_32X8,
    BLOCK_16X64,
    BLOCK_64X16,
};
constexpr int BLOCK_SIZES_ALL = 22;

// Part (definitions.h:929-:940), verbatim order.
enum Part {
    PART_N,
    PART_H,
    PART_V,
    PART_H4,
    PART_V4,
    PART_HA,
    PART_HB,
    PART_VA,
    PART_VB,
    PART_S,
};

// PdPass (definitions.h:735-:737).
enum PdPass { PD_PASS_0, PD_PASS_1 };

// Pd1Level (definitions.h:752-:763): REGULAR_PD1 = -1; the light-PD1 levels
// 0..6.
constexpr int REGULAR_PD1 = -1;
constexpr int LPD1_LEVELS = 7;

// SliceType (definitions.h:1874-:1878).
enum SliceType { B_SLICE = 0, I_SLICE = 1, INVALID_SLICE = 0xFF };

// SUB_PARTITIONS_SPLIT (common_utils.c:302).
constexpr int SUB_PARTITIONS_SPLIT = 4;

// block_size_wide / mi_size_wide (common_utils.c:286/:292, verbatim rows).
extern const std::uint8_t block_size_wide[BLOCK_SIZES_ALL];
extern const std::uint8_t mi_size_wide[BLOCK_SIZES_ALL];
// block_size_high (common_utils.c:289-:290, verbatim row).
extern const std::uint8_t block_size_high[BLOCK_SIZES_ALL];


// MdScan (mode_decision.h:857-:869), the consumed field set (index/mds_idx
// are written once at setup and never read by these spans; carried anyway
// for the carrier contract).
struct MdScanCarrier {
    Part shapes[9]; // PART_S = 9
    std::uint8_t tot_shapes;
    MdScanCarrier* split[4];
    int index;
    BlockSize bsize;
    std::uint32_t mds_idx;
    bool split_flag;
    bool is_child;
};

// The pcs slice (pcs->ppcs->av1_cm->mi_rows/cols + the
// set_blocks_to_be_tested gates).
struct MdScanPcsCarrier {
    int mi_rows;
    int mi_cols;
    SliceType slice_type;
    bool mimic_only_tx_4x4;
};

// NsqGeomCtrls (mode_decision.h), the fields the ladder reads.
struct NsqGeomCtrlsCarrier {
    std::uint8_t enabled;
    std::uint32_t min_nsq_block_size;
    std::uint8_t allow_HVA_HVB;
    std::uint8_t allow_HV4;
};

// DepthRemovalCtrls (mode_decision.h:227-:276 the mode constants), the
// fields the ladder reads.
struct DepthRemovalCtrlsCarrier {
    std::uint8_t enabled;
    std::uint8_t disallow_below_64x64;
    std::uint8_t disallow_below_32x32;
    std::uint8_t disallow_below_16x16;
};

// The ModeDecisionContext slice the MD scan family reads/writes.
struct MdScanCtxCarrier {
    PdPass pd_pass;
    int pd1_level; // Lpd1Ctrls.pd1_level (a Pd1Level ordinal)
    NsqGeomCtrlsCarrier nsq_geom_ctrls;
    bool md_disallow_nsq_search;
    bool disallow_8x8;
    bool disallow_4x4;
    std::uint32_t max_block_size;
    std::uint32_t max_tx_size; // scs->static_config.max_tx_size (set_blocks_to_be_tested)
    DepthRemovalCtrlsCarrier depth_removal_ctrls;
    std::uint32_t sb_origin_x;
    std::uint32_t sb_origin_y;
    bool pred_depth_only;
    bool* testedBlk;             // ctx->tested_blk (the flat bool array)
    int blocks_to_alloc;         // the memset extent
};

// set_blocks_to_test (enc_dec_process.c:1394-:1438).
void setBlocksToTest(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, const MdScanCarrier* mds, int mi_row,
                     int mi_col, Part shapes[9], std::uint8_t* tot_shapes);

// init_md_scan (enc_dec_process.c:1441-:1480). The shapes/tot_shapes outputs
// write through the mds carrier.
void initMdScan(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, MdScanCarrier* mds, int mi_row, int mi_col,
                int min_sq_size, int max_sq_size, bool use_predetermined_depths);

// set_blocks_to_be_tested (enc_dec_process.c:1482-:1511). The scs carrier
// carries only static_config.max_tx_size (threaded as the ctx's max_tx_size;
// the scs parameter stays for the 1:1 signature).
void setBlocksToBeTested(const void* scs, const MdScanPcsCarrier* pcs, MdScanCtxCarrier* ctx, MdScanCarrier* mds,
                         bool use_predetermined_depths);

// set_child_to_be_tested (enc_dec_process.c:1513-:1534).
void setChildToBeTested(const MdScanPcsCarrier* pcs, const MdScanCtxCarrier* ctx, MdScanCarrier* mds, int e_depth,
                        int mi_row, int mi_col);

// ---------------------------------------------------------------------------
// enc_dec_process.c: the depth-refinement family (:1536-:1983). The carried
// rd_cost.c/enc_mode_config.c helpers duplicate l16 (the SYM1 precedent).
// ---------------------------------------------------------------------------

// PARTITION_PLOFFSET / PARTITION_CONTEXTS / EXT_PARTITION_TYPES
// (definitions.h:943-:945, verbatim).
constexpr int PARTITION_PLOFFSET = 4;
constexpr int PARTITION_BLOCK_SIZES = 5;
constexpr int PARTITION_CONTEXTS = PARTITION_BLOCK_SIZES * PARTITION_PLOFFSET;
constexpr int EXT_PARTITION_TYPES = 10;
// PartitionType (definitions.h:914-:925), the ordinals the rate cost reads.
enum PartitionType {
    PARTITION_NONE,
    PARTITION_HORZ,
    PARTITION_VERT,
    PARTITION_SPLIT,
    PARTITION_HORZ_A,
    PARTITION_HORZ_B,
    PARTITION_VERT_A,
    PARTITION_VERT_B,
    PARTITION_HORZ_4,
    PARTITION_VERT_4,
};

// mi_size_wide_log2 (common_utils.c:211, verbatim row).
extern const std::uint8_t mi_size_wide_log2[BLOCK_SIZES_ALL];

// MdRateEstimationContext (md_rate_estimation.h:51-:55), minimal carry: the
// five partition tables the duplicate consumes.
struct PartRateEstCtx {
    std::int32_t partition_fac_bits[PARTITION_CONTEXTS][EXT_PARTITION_TYPES];
    std::int32_t partition_vert_alike_fac_bits[PARTITION_CONTEXTS][2];
    std::int32_t partition_horz_alike_fac_bits[PARTITION_CONTEXTS][2];
    std::int32_t partition_vert_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
    std::int32_t partition_horz_alike_128x128_fac_bits[PARTITION_CONTEXTS][2];
};

// svt_aom_partition_rate_cost (rd_cost.c:1822-:1866). The ppcs slice
// (av1_cm->mi_rows/cols) threads as two ints.
std::int64_t partitionRateCost(const PartRateEstCtx* md_rate_est_ctx, BlockSize bsize, int mi_row, int mi_col,
                               int mi_rows, int mi_cols, PartitionType p, std::int8_t left_ctx,
                               std::int8_t above_ctx);

// svt_aom_get_qp_based_th_scaling_factors (enc_mode_config.c:26-:54).
void qpBasedThScalingFactors(bool enable_qp_based_th_scaling, std::uint32_t* ret_q_weight,
                             std::uint32_t* ret_q_weight_denom, std::uint32_t qp);

// svt_aom_is_ref_same_size (enc_mode_config.c:2925-:2941); the carrier
// mirrors l16's RefSameSizePcs (mode_config.h:731-:739).
struct RefSameSizePcs {
    bool isBSlice;
    std::uint8_t refListCountTry[2];
    bool refPresent[2][8];
    std::uint32_t refPicWidth[2][8];
    std::uint32_t refPicHeight[2][8];
    std::uint32_t frameWidth;
    std::uint32_t frameHeight;
};
bool isRefSameSize(const RefSameSizePcs& pcs, std::uint8_t list_idx, std::uint8_t ref_idx);

// MAX_QP_VALUE (definitions.h:1646), DIVIDE_AND_ROUND (utility.h:96),
// MIN_SIGNED_VALUE (utility.h:164), MAX_SIGNED_VALUE (utility.h:165),
// RDCOST (rd_cost.h:36-:38 with RDDIV_BITS 7 + AV1_PROB_COST_SHIFT 9).
constexpr std::uint32_t MAX_QP_VALUE = 63;
constexpr std::int32_t RDDIV_BITS = 7;
constexpr std::int32_t AV1_PROB_COST_SHIFT = 9;
constexpr std::int64_t RDCOST(std::int64_t rm, std::int64_t r, std::int64_t d) {
    return (((r)* (rm) + ((int64_t)1 << (AV1_PROB_COST_SHIFT - 1))) >> AV1_PROB_COST_SHIFT) +
        ((d) * ((int64_t)1 << RDDIV_BITS));
}
constexpr std::int64_t MIN_SIGNED_VALUE = -2147483648LL; // utility.h:164: ~0 - (signed)(~0u >> 1) = INT32_MIN
constexpr std::int64_t MAX_SIGNED_VALUE_CONST = 2147483647LL; // utility.h:165: (signed)(~0u >> 1) = INT32_MAX


// DepthRefinementCtrls (md_process.h:231-:276), verbatim fields.
struct DepthRefinementCtrlsCarrier {
    std::uint8_t mode; // PD0_DEPTH_* (0 no restriction / 1 adaptive / 2 pred-part only)
    std::uint8_t s1_parent_to_current_th;
    std::uint8_t s2_parent_to_current_th;
    std::uint8_t e1_sub_to_current_th;
    std::uint8_t e2_sub_to_current_th;
    std::uint16_t parent_max_cost_th_mult;
    std::uint8_t coeff_lvl_modulation;
    std::uint8_t cost_band_based_modulation;
    std::uint16_t max_cost_multiplier;
    std::uint8_t max_band_cnt;
    std::int64_t decrement_per_band[8]; // MAX_RANGE_CNT
    std::uint32_t lower_depth_split_cost_th;
    std::uint32_t split_rate_th;
    std::uint8_t limit_max_min_to_pd0;
    std::uint8_t use_ref_info;
    std::uint8_t q_weight;
    std::uint32_t pd0_unavail_mode_depth;
};
constexpr int MAX_RANGE_CNT = 8;
constexpr std::uint8_t PD0_DEPTH_NO_RESTRICTION = 0;
constexpr std::uint8_t PD0_DEPTH_ADAPTIVE = 1;
constexpr std::uint8_t PD0_DEPTH_PRED_PART_ONLY = 2;

// BlkStruct (block_structures.h), the fields the family reads.
struct BlkDataCarrier {
    std::uint64_t cost;        // blk_ptr->cost
    std::uint32_t cnt_nz_coeff;
    std::int16_t mv[2][2];     // block_mi.mv[ref].{x,y}
    std::uint8_t mode;         // block_mi.mode (PredictionMode ordinal; inter iff >= 13)
    std::uint8_t ref_frame[2]; // block_mi.ref_frame[0..1] (INTRA_FRAME = 0)
};


// PC_TREE (md_process.h:891-:907), the consumed slice.
struct PcTreeCarrier {
    BlockSize bsize;
    std::uint8_t partition; // PartitionType ordinal
    std::int64_t rd_cost;   // rdc.rd_cost
    BlkDataCarrier* block_data[9][4];
    PcTreeCarrier* split[4];
    PcTreeCarrier* parent;
    bool (*tested_blk)[4]; // tested_blk[PART_S][4]
    int mi_row;
    int mi_col;
};

// EbReferenceObject (reference_object.h), the fields the ref-info branch
// reads.
struct DfRefObject {
    std::uint8_t sb_min_sq_size[1024];
    std::uint8_t sb_max_sq_size[1024];
};

// The pcs slice the family reads.
struct DepthRefinePcs {
    SliceType slice_type;
    RefSameSizePcs ref_same_size;        // the svt_aom_is_ref_same_size inputs
    const DfRefObject* ref_obj_l0;       // pcs->ref_pic_ptr_array[REF_LIST_0][0]
    const DfRefObject* ref_obj_l1;       // ... [REF_LIST_1][0]
    std::uint32_t super_block_size;      // pcs->scs->super_block_size
    std::uint8_t block128SeqHeader;      // scs->seq_header.sb_size == BLOCK_128X128
    int mi_rows;                          // ppcs->av1_cm->mi_rows (the rate cost)
    int mi_cols;
    std::uint8_t ref_list1_count_try;    // ppcs->ref_list1_count_try
    std::uint8_t depths_qp_based_th_scaling; // scs->qp_based_th_scaling_ctrls.depths_qp_based_th_scaling
    std::uint32_t qp;                    // scs->static_config.qp
    std::uint8_t coeff_lvl;              // pcs->coeff_lvl (set_start_end_depth)
    std::uint8_t LOW_LVL;                // the coeff_lvl gate constants (pcs.h)
    std::uint8_t VLOW_LVL;
};



// The md-ctx slice the family reads.
struct DepthRefineCtx {
    std::uint8_t hbd_md;                          // SVT_EFFECTIVE_HBD_MD reads this
    std::uint32_t full_lambda_md[2];              // [EB_8_BIT_MD], [EB_10_BIT_MD]
    std::uint32_t full_sb_lambda_md[2];
    const PartRateEstCtx* md_rate_est_ctx;
    std::uint32_t sb_index;
    DepthRefinementCtrlsCarrier depth_refinement_ctrls;
    bool pred_depth_only;
    bool disallow_8x8;
    bool disallow_4x4;
    std::uint32_t max_block_size;
    std::uint32_t max_tx_size;
    DepthRemovalCtrlsCarrier depth_removal_ctrls;
};


// update_pred_th_offset (enc_dec_process.c:1536-:1633).
void updatePredThOffset(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, int* s_depth,
                        int* e_depth, std::int64_t* s_th_offset, std::int64_t* e_th_offset);

// is_parent_to_current_deviation_small (enc_dec_process.c:1635-:1693).
void isParentToCurrentDeviationSmall(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                     std::int64_t th_offset, int* s_depth);

// is_child_to_current_deviation_small (enc_dec_process.c:1695-:1771).
void isChildToCurrentDeviationSmall(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                    std::int64_t th_offset, int* e_depth);

// set_start_end_depth (enc_dec_process.c:1773-:1883).
void setStartEndDepth(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, int max_pd0_size,
                      int min_pd0_size, int* s_depth_ret, int* e_depth_ret);

// refine_depth (enc_dec_process.c:1887-:1943).
int refineDepth(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, MdScanCarrier* mds,
                int mi_row, int mi_col, int max_pd0_size, int min_pd0_size);

// get_max_min_pd0_depths (enc_dec_process.c:1945-:1969).
void getMaxMinPd0Depths(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree, int mi_row,
                        int mi_col, int* max_pd0_size_out, int* min_pd0_size_out);

// perform_pred_depth_refinement (enc_dec_process.c:1971-:1983).
void performPredDepthRefinement(const DepthRefinePcs* pcs, DepthRefineCtx* ctx, PcTreeCarrier* pc_tree,
                                MdScanCarrier* mds, int mi_row, int mi_col);

// ---------------------------------------------------------------------------
// enc_dec_process.c: the light-PD0/PD1 detector family (:2078-:2508).
// ---------------------------------------------------------------------------

// ME_TIER_ZERO_PU_* (me_context.h:47-:58, the consumed bases).
constexpr int ME_TIER_ZERO_PU_64x64 = 0;
constexpr int ME_TIER_ZERO_PU_32x32_0 = 1;
constexpr int ME_TIER_ZERO_PU_32x32_3 = 4;
constexpr int ME_TIER_ZERO_PU_16x16_0 = 5;
constexpr int ME_TIER_ZERO_PU_16x16_15 = 20;

// Pd0Ctrls (md_process.h:691-:704), verbatim fields; PD0_LEVELS = 7
// (definitions.h:741-:750).
constexpr int PD0_LEVELS = 7;
constexpr std::uint8_t PD0_LVL_0 = 0;
constexpr std::uint8_t PD0_LVL_6 = 6;
struct Pd0CtrlsCarrier {
    std::uint8_t pd0_level;
    bool use_pd0_detector[PD0_LEVELS];
    std::uint8_t use_ref_info[PD0_LEVELS];
    std::uint32_t me_8x8_cost_variance_th[PD0_LEVELS];
    std::uint32_t edge_dist_th[PD0_LEVELS];
    std::uint16_t neigh_me_dist_shift[PD0_LEVELS];
};

// Lpd1Ctrls (md_process.h:706-:729), verbatim fields.
struct Lpd1CtrlsCarrier {
    int pd1_level; // a Pd1Level ordinal (REGULAR_PD1 = -1)
    bool use_lpd1_detector[LPD1_LEVELS];
    std::uint8_t use_ref_info[LPD1_LEVELS];
    std::uint32_t cost_th_dist[LPD1_LEVELS];
    std::uint32_t cost_th_rate[LPD1_LEVELS];
    std::uint32_t nz_coeff_th[LPD1_LEVELS];
    std::uint16_t max_mv_length[LPD1_LEVELS];
    std::uint32_t me_8x8_cost_variance_th[LPD1_LEVELS];
    std::uint32_t skip_pd0_edge_dist_th[LPD1_LEVELS];
    std::uint16_t skip_pd0_me_shift[LPD1_LEVELS];
};

// One reference object sliced at the current sb_index (the reference reads
// ref_obj->sb_intra[md_ctx->sb_index] behind the tmp_layer_idx gate).
struct DetectorRefSlice {
    std::uint8_t tmp_layer_idx;
    SliceType slice_type;
    std::uint8_t sb_intra;
    std::uint8_t sb_skip;
    std::uint32_t sb_me_64x64_dist;
    std::uint32_t sb_me_8x8_cost_var;
};

// The detector pcs slice.
struct DetectorPcs {
    SliceType slice_type;
    RefSameSizePcs ref_same_size;
    std::uint8_t ref_list0_count_try;
    std::uint8_t ref_list1_count_try;
    const DetectorRefSlice* ref_obj_l0;
    const DetectorRefSlice* ref_obj_l1;
    std::uint32_t temporal_layer_index;
    const std::uint32_t* me_8x8_cost_variance; // ppcs->me_8x8_cost_variance
    const std::uint32_t* me_64x64_distortion;  // ppcs->me_64x64_distortion
    const std::uint8_t* sb_intra;              // pcs->sb_intra
    const std::uint8_t* sb_skip;               // pcs->sb_skip
    std::uint8_t picture_qp;
    std::uint8_t transition_present;
    std::uint32_t ref_intra_percentage;
    const std::uint16_t* sb_var;               // ppcs->variance[sb_index] (85 entries)
    std::uint8_t qp_scaling_enabled;           // scs->qp_based_th_scaling_ctrls.lpd0_...
    std::uint32_t qp;
};

// The detector md-ctx slice.
struct DetectorCtx {
    Pd0CtrlsCarrier* pd0_ctrls;
    Lpd1CtrlsCarrier* lpd1_ctrls;
    std::uint8_t pd1_lvl_refinement;
    std::uint32_t sb_index;
    std::uint32_t sb_origin_x;
    std::uint32_t sb_origin_y;
    std::uint32_t full_sb_lambda_md0; // md_ctx->full_sb_lambda_md[EB_8_BIT_MD]
    std::uint8_t hbd_md;              // SVT_EFFECTIVE_HBD_MD read (the cost-band fork)
};

// RDCOST again here (the S5 constexpr).
// svt_aom_is_ref_same_size reads the DetectorPcs.ref_same_size.

// is_inter_mode (definitions.h:1599-:1601): SINGLE_INTER_MODE_START =
// NEARESTMV = 13, COMP_INTER_MODE_END = MB_MODE_COUNT = 25.
constexpr std::uint8_t PREDICTION_MODE_NEARESTMV = 13;
constexpr std::uint8_t PREDICTION_MODE_MB_MODE_COUNT = 25;
inline bool isInterMode(std::uint8_t mode) {
    return mode >= PREDICTION_MODE_NEARESTMV && mode < PREDICTION_MODE_MB_MODE_COUNT;
}

// pd0_detector_allintra (enc_dec_process.c:2345-:2392).
void pd0DetectorAllintra(const DetectorPcs* pcs, DetectorCtx* ctx);

// pd0_detector (enc_dec_process.c:2395-:2508).
void pd0Detector(const DetectorPcs* pcs, DetectorCtx* ctx, std::uint32_t pic_width_in_sb);

// lpd1_detector_post_pd0 (enc_dec_process.c:2109-:2209).
void lpd1DetectorPostPd0(const DetectorPcs* pcs, DetectorCtx* ctx, const PcTreeCarrier* pc_tree);

// lpd1_detector_skip_pd0 (enc_dec_process.c:2213-:2343).
void lpd1DetectorSkipPd0(const DetectorPcs* pcs, DetectorCtx* ctx, std::uint32_t pic_width_in_sb);

// exaustive_light_pd1_features (enc_dec_process.c:2078-:2105): the debug
// assertion over the assumed-off feature set. The md/ppcs fields it reads
// flatten into the two carriers.
struct Lpd1FeatureCarrier {
    std::uint8_t obmc_enabled;
    std::uint8_t md_allow_intrabc;
    std::uint8_t hbd_md;               // SVT_EFFECTIVE_HBD_MD read
    std::uint8_t ifs_level;            // IFS_OFF = 0
    std::uint8_t inter_intra_comp_enabled;
    std::uint8_t rate_est_update_skip_ctx;
    std::uint8_t spatial_sse_level;    // SSSE_OFF = 0
    std::uint8_t md_sq_me_enabled;
    std::uint8_t md_pme_enabled;
    std::uint8_t txt_enabled;
    std::uint8_t unipred3x3_injection;
    std::uint8_t bipred3x3_enabled;
    std::uint32_t inter_comp_tot_comp_types;
    std::uint8_t filter_intra_enabled;
    std::uint8_t new_nearest_near_injection;
    std::uint8_t md_palette_level;
    std::uint8_t txs_enabled;
    bool pred_depth_only;
    bool md_disallow_nsq_search;
    bool disallow_4x4;
    std::uint8_t cfl_enabled;
    std::uint8_t uv_mode;              // CHROMA_MODE_1 = 1
};
struct Lpd1PpcCarrier {
    std::uint8_t allow_warped_motion;
    std::uint8_t gm_enabled;
    bool tx_mode_not_select;           // frm_hdr.tx_mode != TX_MODE_SELECT
    std::uint32_t super_block_size;
    std::uint8_t ref_list0_count_try;
    std::uint8_t ref_list1_count_try;
};
void exhaustiveLightPd1Features(const Lpd1FeatureCarrier* md_ctx, const Lpd1PpcCarrier* ppcs,
                                std::uint8_t use_light_pd1, std::uint8_t debug_lpd1_features);


// BlkStruct carry extension for the post-pd0 MV check: the S5
// BlkDataCarrier grows ref_frame[2] (has_second_ref).













} // namespace l18_picmgmt
