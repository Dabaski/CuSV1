// l6_pipeline::mdc - the A4 md fast-loop + ME-search + recon surface
// (the product_coding_loop.c remainder + the md_process.c tail). The
// struct-free carrier convention (PO1/SRC1/RE8A/EMC1/A6C): every wall the
// ported spans consume travels as a carrier struct with the reference field
// names; the bodies are verbatim.
//
// PARKED (named, not faked):
//   (to be extended per slice)
#pragma once

#include <cstdint>
#include <cstddef>

#include <analysis.h>
#include <coding_loop_helpers.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include <md_slices.h>
#include <md_slices2.h>
#include <mode_config.h>
#pragma warning(pop)

namespace pipeline {
// P3-10: the full-mode-decision window forward declarations (full_mode_decision.h owns the definitions).
struct FullMdEnv;
struct FullMdBlk;
namespace mdc {

// ---------------------------------------------------------------------------
// Shared constants + enums (each cited)
// ---------------------------------------------------------------------------

// definitions.h:871 DistortionType.
enum DistortionType { DIST_SAD = 0, DIST_VAR = 1, DIST_SSD = 2 };
// definitions.h:818-827 InterpFilter. The k-prefixed members dodge the
// landed rate_est.h macros (SWITCHABLE_FILTERS = 3) that shadow the bare
// names in any TU seeing both headers.
enum InterpFilter {
    kEighttapRegular = 0,
    kEighttapSmooth = 1,
    kMultitapSharp = 2,
    kBilinear = 3,
    kInterpFiltersAll = 4,
    kSwitchableFilters = kBilinear,
    kSwitchable = kSwitchableFilters + 1,
};
// definitions.h:829-832 SUBPEL_STAGE.
enum SubpelStage { kSpelMe = 0, kSpelPme = 1 };
// definitions.h:834-839 SUBPEL_SEARCH_TYPE.
enum SubpelSearchType { kUse2TapsOrig = 0, kUse2Taps, kUse4Taps, kUse8Taps };
// definitions.h:841-845 SUBPEL_SEARCH_METHODS.
enum SubpelSearchMethods {
    kSubpelTree = 0,
    kSubpelTreePruned = 1,
    kSubpelFixedStageSearch = 2,
};
// definitions.h:847 SUBPEL_FORCE_STOP.
enum SubpelForceStop { kEighthPel = 0, kQuarterPel, kHalfPel, kFullPel };
// definitions.h:1890-1894 MotionMode (mode_decision.h reads the two).
enum MotionMode { kSimpleTranslation = 0, kObmcCausal = 1, kWarpedCausal = 2 };

// me_sb_results.h:25 SQUARE_PU_COUNT + motion_estimation.h:97-:130: the
// three PU tables the NSQ MVC derivation walks (mechanically extracted;
// the RC1 runtime diff-verify test is the authority).
constexpr std::uint32_t kSquarePuCount = 85;
extern const std::uint32_t partitionWidth[kSquarePuCount];
extern const std::uint32_t partitionHeight[kSquarePuCount];
extern const std::uint32_t puSearchIndexMap[kSquarePuCount][2];

// definitions.h:1419 MODE_CTX_REF_FRAMES = TOTAL_REFS_PER_FRAME (8) + TOTAL_COMP_REFS (21) = 29.
constexpr int MODE_CTX_REF_FRAMES = 29;

// definitions.h:748-:762: the PD0/LPD1 level tables (PD0_LEVELS = 7, REGULAR_PD1 = -1, LPD1_LEVELS = 7).
constexpr int kPd0Levels = 7;
constexpr int kLpd1Levels = 7;
constexpr int kRegularPd1 = -1;
constexpr int kPd0Lvl6 = 6;  // PD0_LVL_6 = lightest PD0 path, no TX

// ---------------------------------------------------------------------------
// Carriers (the RE8A DeblockContext / A6C MdCtx precedent)
// ---------------------------------------------------------------------------

// The EbPictureBufferDesc window the spans read (y plane focus; the u/v
// planes arrive as their own PicBuf where a span needs them).
struct PicBuf {
    std::uint8_t* buf;        // the y_buffer (uint8; hbd paths reinterpret uint16)
    std::uint32_t stride;     // y_stride
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t max_width;  // :1875/:2197 the border-clamp bound
    std::uint32_t max_height;
    std::int32_t border;      // the reference border the clamps use
    // The chroma planes when the carrier models a full picture (0/null
    // when absent - the inverse-recon chain reads them).
    std::uint8_t* u_buf;
    std::uint8_t* v_buf;
    std::uint32_t u_stride;
    std::uint32_t v_stride;
    // The compressed 2-bit planes + strides (convert_md_recon_16bit_to_8bit
    // reads them; null/0 when the pic has none - the reference's
    // buffer_bit_inc ternary).
    std::uint8_t* y_bit_inc;
    std::uint8_t* u_bit_inc;
    std::uint8_t* v_bit_inc;
    std::uint32_t y_stride_bit_inc;
    std::uint32_t u_stride_bit_inc;
    std::uint32_t v_stride_bit_inc;
};

// The BlockGeom window (blk_geom) the spans consume.
struct MdGeom {
    entropy::BlockSize bsize;
    std::uint32_t bwidth;
    std::uint32_t bheight;
    std::uint32_t bwidth_uv;
    std::uint32_t bheight_uv;
    std::uint32_t sq_size;
    entropy::BlockSize bsize_uv;  // blk_geom->bsize_uv (chroma 4:2:0)
};

// The ModeDecisionCandidate window (block_mi + the cand fields the spans
// read/write). The mv halves travel as their packed as_int pairs (the RE3
// precedent).
// P3-5: the candidate's warped-motion parameters (coding_unit.h / definitions.h
// :1755-1762 WarpedMotionParams), copied by product_full_mode_decision when
// motion_mode == WARPED_CAUSAL or mode is GLOBALMV / GLOBAL_GLOBALMV.
struct MdcWmParams {
    std::int32_t wmtype;
    std::int32_t wmmat[6];
    std::int16_t alpha, beta, gamma, delta;
    std::int8_t invalid;
};
struct MdCand {
    l16_rdo::PredictionMode mode;   // block_mi.mode
    std::uint8_t use_intrabc;       // block_mi.use_intrabc
    std::uint8_t cand_class;        // cand->cand_class
    std::int8_t angle_delta_y;      // block_mi.angle_delta[PLANE_TYPE_Y]
    std::int8_t angle_delta_uv;     // block_mi.angle_delta[PLANE_TYPE_UV]
    std::uint8_t uv_mode;           // block_mi.uv_mode (UvPredictionMode)
    std::uint8_t filter_intra_mode; // block_mi.filter_intra_mode (FILTER_INTRA_MODES sentinel = 5)
    std::uint8_t motion_mode;       // block_mi.motion_mode (MotionMode)
    std::uint8_t is_interintra_used;
    std::uint8_t num_proj_ref;      // block_mi.num_proj_ref
    std::int32_t ref_frame[2];      // block_mi.ref_frame[2]
    std::uint8_t tx_depth;          // block_mi.tx_depth
    std::uint32_t interp_filters;   // block_mi.interp_filters (InterpFilters)
    std::uint32_t mv_as_int[2];     // block_mi.mv[0/1].as_int
    std::uint32_t pred_mv_as_int[2];
    std::uint8_t transform_type_uv; // cand->transform_type_uv
    std::uint8_t palette_size[2];   // cand->palette_size (int32 in the ref; the
                                    // 0/non-0 tests are the only reads here)
    std::uint16_t* palette_colors;  // cand->palette_info->pmi.palette_colors (uint16[3*PALETTE_MAX_SIZE])
                                    // (the A4D md_stage_3 scale walk; null = no palette_info)
    // P2-12b: the candidate's InterInterCompoundData fields (the mdStage0
    // predTable / fastCostTable callables project them onto the compound
    // prediction and compound-rate surfaces).
    std::uint8_t interinter_type;
    std::uint8_t wedge_index;
    std::uint8_t wedge_sign;
    std::uint8_t mask_type;
    std::uint8_t comp_group_idx;
    std::uint8_t compound_idx;
    // P2-15b: the candidate's inter-intra fields (block_mi.is_interintra_used /
    // interintra_mode / use_wedge_interintra / interintra_wedge_index); the
    // fastCost callable projects them onto the inter-fast-cost II rate block.
    std::uint8_t interintra_mode;
    std::uint8_t use_wedge_interintra;
    std::uint8_t interintra_wedge_index;
    // P3-4: full_loop_core clears block_mi.skip_mode at entry and fullCost may
    // adopt skip / skip_mode (rd_cost.c:1349-1470); the admitted state is
    // carried on the candidate.
    std::uint8_t skip_mode;         // block_mi.skip_mode
    std::uint8_t skip_mode_allowed; // cand->skip_mode_allowed
    std::uint8_t drl_index;         // P3-5: cand->drl_index (product_full_mode_decision commit)
    // P3-8: CFL alpha signalling (block_mi.cfl_alpha_idx / cfl_alpha_signs).
    std::uint8_t cfl_alpha_idx;
    std::uint8_t cfl_alpha_signs;
    // P3-5: cand->wm_params_l0 / wm_params_l1.
    MdcWmParams wm_params[2];
};

// The full-loop leaf seam (P3-4): the three stages whose reference bodies live
// in the transform / quantizer modules (svt_aom_estimate_transform,
// svt_aom_quantize_inv_quantize, svt_aom_inv_transform_recon_wrapper). Those
// bodies pull the l3 transform / l16 quantizer stacks, which are already
// pinned by their own oracles; P3-4's compiled-SVT full_loop rows pin the
// orchestration around them (gates, offsets/strides, eob/transform-type
// propagation, coefficient-bit and full-cost composition). Production binds
// the landed l3/l16 primitives through bindRealFullLoopLeaves; the
// golden_p3rd replay binds the fixture leaves the oracle rows use. A null
// functor falls back to the real leaf.
struct FullLoopLeaves {
    // svt_aom_estimate_transform (transforms.c:3428): residual -> coeff.
    using EstimateTransformFn = void (*)(void* user, const std::int16_t* residual, std::uint32_t residual_stride,
                                         std::int32_t* coeff, int tx_size, int bit_depth, int tx_type,
                                         int plane_type, int pf_shape, std::uint64_t* three_quad_energy);
    // svt_aom_quantize_inv_quantize (full_loop.c:1519): the coeff -> quant ->
    // recon-coeff driver, returning the cul level (0 when the update flag is
    // off, which is the full-loop path's update_skip_ctx_dc_sign_ctx = 0 fold).
    using QuantizeInvQuantizeFn = std::uint8_t (*)(void* user, const std::int32_t* coeff, std::int32_t* quant_coeff,
                                                   std::int32_t* recon_coeff, std::uint32_t qindex,
                                                   std::int32_t seg_qp, int tx_size, std::uint16_t* eob,
                                                   int component_type, int bit_depth, int tx_type,
                                                   std::int16_t txb_skip_context, std::int16_t dc_sign_context,
                                                   int pred_mode, std::uint32_t lambda, bool is_encode_pass);
    // svt_aom_inv_transform_recon_wrapper (full_loop.c:1755).
    using InvTransformReconFn = void (*)(void* user, const std::int32_t* rec_coeff, std::uint32_t coeff_offset,
                                         std::uint8_t* pred_buffer, std::uint32_t pred_offset,
                                         std::uint32_t pred_stride, std::uint8_t* rec_buffer,
                                         std::uint32_t rec_offset, std::uint32_t rec_stride, bool hbd,
                                         int tx_size, int tx_type, int plane_type, std::uint32_t eob);
    EstimateTransformFn estimateTransformFn;
    QuantizeInvQuantizeFn quantizeInvQuantizeFn;
    InvTransformReconFn invTransformReconFn;
};

// The ModeDecisionCandidateBuffer window. fast_cost/full_cost are the
// shared cost-array slots (the reference's uint64_t* members).
struct MdCandBf {
    MdCand* cand;
    PicBuf pred;
    PicBuf residual;   // cand_bf->residual (the hadamard path)
    PicBuf recon;      // cand_bf->recon (the inverse-recon chain)
    PicBuf rec_coeff;  // cand_bf->rec_coeff (int32 through the byte-pointer convention)
    std::uint64_t* fast_cost;
    std::uint64_t* full_cost;
    std::uint64_t* full_cost_ssim;
    std::uint64_t fast_luma_rate;
    std::uint64_t fast_chroma_rate;
    std::uint64_t luma_fast_dist;
    std::uint64_t full_dist;
    std::uint64_t total_rate;
    std::uint8_t valid_luma_pred;
    std::uint16_t y_has_coeff;   // cand_bf->y_has_coeff (the TU bitmask)
    std::uint8_t u_has_coeff;
    std::uint8_t v_has_coeff;
    std::uint16_t eob_y[16];
    std::uint16_t eob_u[16];
    std::uint16_t eob_v[16];
    std::uint8_t transform_type[16];   // cand->transform_type[txb_itr]
    std::uint8_t transform_type_uv;    // cand->transform_type_uv
    // P3-4: the full-loop per-candidate quantized-coefficient buffer and the
    // carried coefficient state (cand_bf->quant is int32 through the
    // byte-pointer convention; block_has_coeff/cnt_nz_coeff/quant_dc are the
    // cand_bf fields the full loop writes and fullCost reads/adopts).
    PicBuf quant;
    std::uint8_t block_has_coeff;
    std::uint16_t cnt_nz_coeff;
    std::uint8_t quant_dc_y[16];
    std::uint8_t quant_dc_u[4];
    std::uint8_t quant_dc_v[4];
};

// P3-6b: the pcs-owned TXS neighbor arrays (the tx_reset/update/initialize
// spans' read/write targets). The tile dimension is flattened (the A6C
// carrier convention); slot 0 is MD_NEIGHBOR_ARRAY_INDEX. The depth-0
// recon NA is md_luma_recon_na; the dc-sign NA is the tx_depth_1
// luma_dc_sign_level_coeff_na (the reference's
// md_tx_depth_1_luma_dc_sign_level_coeff_na, even at tx_depth == 2).
struct TxsPcsNas {
    NeighborArrayUnit* md_luma_recon_na;
    NeighborArrayUnit* md_tx_depth_1_luma_recon_na;
    NeighborArrayUnit* md_tx_depth_2_luma_recon_na;
    NeighborArrayUnit* md_luma_recon_na_16bit;
    NeighborArrayUnit* md_tx_depth_1_luma_recon_na_16bit;
    NeighborArrayUnit* md_tx_depth_2_luma_recon_na_16bit;
    NeighborArrayUnit* md_y_dcs_na;
    NeighborArrayUnit* md_tx_depth_1_luma_dc_sign_level_coeff_na;
};

// The prediction / fast-cost callables: the landed-prediction walls
// threaded (the rate_est choose_best_av1_mv_pred precedent). The body
// keeps the WHICH-slot selection 1:1 (the two-entry tables).
// P3-10: the md_encode_block wall table + the block/scan windows.
// The heavy walls the three spans call that are not yet landed thread through
// EncodeBlockWalls; the landed A4 functions (stage functions, inverse recon,
// recon-copy, pruning, uv-search, product_full_mode_decision) are called
// directly. A null callback is the no-op.
// ---------------------------------------------------------------------------

// The BlkStruct window the three encode-block spans read/write
// (coding_unit.h:159-:223, the consumed fields).
struct FlCtx;
struct NicPruningCtrls;
struct MdMeSbResults;   // the me_results window (forward decl; defined below)

// P3-6b: the intra sub-TU prediction seam (svt_av1_predict_intra_block).
// The reference passes the corner-removed arrays (the first (1 << is_16bit)
// bytes are the corner, never read by the prediction) + the scalar args.
struct IntraLumaPredictionArgs {
    entropy::BlockSize bsize;
    entropy::TxSize tx_size;
    l16_rdo::PredictionMode mode;
    std::int8_t angle_delta;
    std::uint8_t use_palette;
    std::uint8_t filter_intra_mode;
    const std::uint8_t* top_neigh;   // top_neigh_array + (1 << is_16bit)
    const std::uint8_t* left_neigh;  // left_neigh_array + (1 << is_16bit)
    std::uint32_t top_neigh_bytes;   // (tx_width * intra_size.top) << is_16bit
    std::uint32_t left_neigh_bytes;  // (tx_height * multipler) << is_16bit
    std::uint8_t* pred;
    std::uint32_t predStride;
    std::uint32_t dstOffsetX;
    std::uint32_t dstOffsetY;
    std::uint8_t shape;
    std::uint32_t txbOriginX;        // the raw tx_org x (not the absolute origin)
    std::uint32_t txbOriginY;        // the raw tx_org y
    std::uint8_t bitDepth;
    std::uint16_t cornerByte;        // the corner byte (uint8 for 8-bit, uint16 for hbd)
};
using IntraLumaPredictionFn = void (*)(const FlCtx& ctx, MdCandBf& cand_bf,
                                       const IntraLumaPredictionArgs& args);

struct EncodeBlockBlk {
    std::uint64_t cost;                     // blk_ptr->cost
    std::uint64_t total_rate;               // blk_ptr->total_rate
    std::uint64_t full_dist;                // blk_ptr->full_dist
    std::uint16_t mds_idx;                  // blk_ptr->mds_idx
    l16_rdo::PredictionMode mode;            // blk_ptr->block_mi.mode
    std::int32_t ref_frame[2];              // blk_ptr->block_mi.ref_frame[0/1]
    std::uint32_t mv_as_int[2];             // blk_ptr->block_mi.mv[0/1].as_int
    std::uint16_t cnt_nz_coeff;             // blk_ptr->cnt_nz_coeff
    std::uint16_t y_has_coeff;              // blk_ptr->y_has_coeff
    std::uint32_t qindex;                    // blk_ptr->qindex (the lpd0/non-normative-txs qindex)
    std::uint8_t block_has_coeff;           // blk_ptr->block_has_coeff
    std::uint8_t* neigh_top_recon;          // blk_ptr->neigh_top_recon[0]
    std::uint8_t* neigh_left_recon;         // blk_ptr->neigh_left_recon[0]
};

// The MdScan window the md_encode_block body reads (md_process.h:857-:873):
// the shape-scan flag the NSQ-skip arm reads.
struct EncodeBlockMds {
    std::uint8_t split_flag;                // mds->split_flag
};

struct EncodeBlockWalls {
    void* user;
    // svt_aom_apply_segmentation_based_quantization (product_coding_loop.c:9278-:9281)
    void (*applySegQuant)(void* user, FlCtx* ctx);
    // svt_aom_set_tuned_blk_lambda (:9284-:9285)
    void (*setTunedBlkLambda)(void* user, FlCtx* ctx);
    // aom_av1_set_ssim_rdmult (:9286-:9290)
    void (*setSsimRdmult)(void* user, FlCtx* ctx, int mi_row, int mi_col);
    // derive_me_offsets (:9295): writes geom_offset_x/y, me_sb_addr, me_block_offset, me_cand_offset
    void (*deriveMeOffsets)(void* user, FlCtx* ctx);
    // get_enable_use_best_me (:9300)
    bool (*getEnableUseBestMe)(void* user, const FlCtx* ctx);
    // determine_best_references (:9301): writes ref_frame_type_arr + tot_ref_frame_types
    void (*determineBestReferences)(void* user, FlCtx* ctx);
    // svt_aom_init_xd (:9303)
    void (*initXd)(void* user, FlCtx* ctx);
    // svt_aom_generate_av1_mvp_table (:9309/:9312) - ref_count: 1 entry (intrabc) or tot_ref_frame_types
    void (*generateMvpTable)(void* user, FlCtx* ctx, std::uint8_t ref_count);
    // product_coding_loop_init_fast_loop (:9322)
    void (*initFastLoop)(void* user, FlCtx* ctx);
    // is_intra_bordered (:9339)
    std::uint8_t (*isIntraBordered)(void* user, const FlCtx* ctx);
    // svt_aom_precompute_intra_pred_for_inter_intra (:9370-:9371)
    void (*precomputeInterIntra)(void* user, FlCtx* ctx);
    // build_single_ref_mvp_array (:9351) - wraps the landed buildSingleRefMvpArray
    void (*buildSingleRefMvpArray)(void* user, FlCtx* ctx);
    // read_refine_me_mvs (:9354) - wraps the landed readRefineMeMvs / readRefineMeMvsLightPd1
    void (*readRefineMeMvs)(void* user, FlCtx* ctx, const PicBuf& input_pic);
    // perform_md_reference_pruning (:9364) - wraps the landed performMdReferencePruning
    void (*performMdReferencePruning)(void* user, FlCtx* ctx);
    // pme_search (:9368) - wraps the landed pmeSearch
    void (*pmeSearch)(void* user, FlCtx* ctx, const PicBuf& input_pic);
    // generate_md_stage_0_cand (:9376): injects fast candidates + md_stage_0_count; returns the count
    std::uint32_t (*generateStage0Cand)(void* user, FlCtx* ctx);
    // estimate_ref_frames_num_bits (:9379)
    void (*estimateRefFramesNumBits)(void* user, FlCtx* ctx);
    // set_md_stage_counts (:9390): writes md_stage_{1,2,3}_count + bypass_md_stage_{1,2}
    void (*setMdStageCounts)(void* user, FlCtx* ctx);
    // non_normative_txs (:9628)
    void (*nonNormativeTxs)(void* user, FlCtx* ctx, const MdCandBf* cand_bf);
    // lpd1_try_mds0_bypass (:8998): injects the synthetic GLOBALMV candidate; returns true to skip the full path
    bool (*lpd1TryMds0Bypass)(void* user, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t* fast_candidate_total_count);
    // svt_aom_product_full_mode_decision_light_pd1 (:9080)
    void (*productFullModeDecisionLightPd1)(void* user, FlCtx* ctx, MdCandBf* cand_bf);
    // compute_lpd0_cost_allintra (:8265): returns the cost
    std::uint64_t (*computeLpd0CostAllintra)(void* user, FlCtx* ctx);
    // compute_lpd0_cost_inter (:8269)
    void (*computeLpd0CostInter)(void* user, FlCtx* ctx, const PicBuf& input_pic);
    // generate_md_stage_0_cand_pd0 (:8284) / generate_md_stage_0_cand_light_pd1 (:9019)
    std::uint32_t (*generateStage0CandPd0)(void* user, FlCtx* ctx);
    std::uint32_t (*generateStage0CandLightPd1)(void* user, FlCtx* ctx);
    // svt_aom_get_me_block_offset (:8978): writes ctx->me_block_offset
    void (*getMeBlockOffset)(void* user, FlCtx* ctx);
    // svt_aom_do_md_recon (:8997/:9568): returns the do_md_recon flag
    std::uint8_t (*doMdRecon)(void* user, const FlCtx* ctx);
    // copy_recon_md (:9624): the 8/10-bit recon copy to the neighbour arrays
    void (*copyReconMd)(void* user, FlCtx* ctx, MdCandBf* cand_bf);
    // convert_md_recon_16bit_to_8bit (:9617/:9090): the 16bit -> 8bit recon conversion
    void (*convertMdRecon16bitTo8bit)(void* user, FlCtx* ctx);
};

using PredictionFn = void (*)(FlCtx& ctx, MdCandBf& cand_bf);
using FastCostFn = std::uint64_t (*)(FlCtx& ctx, MdCandBf& cand_bf, std::uint64_t full_lambda,
                                     std::uint64_t luma_fast_dist);
// The light-PD1 TX-execution seam (perform_dct_dct_tx_light_pd1,
// product_coding_loop.c:5376-:5517): the residual -> transform -> quantize ->
// recon-coeff -> distortion -> coefficient-bit chain for the light-PD1 TX path.
// Null = the unported named gate (assert(0)); tests inject the fixture.
using LightPd1TxFn = void (*)(void* user, FlCtx* ctx, MdCandBf* cand_bf, std::uint32_t input_origin_index,
                             std::uint64_t* y_coeff_bits, std::uint64_t* y_dist_ssd);

// The ModeDecisionContext window the fast loops read/write (md_process.h
// :1127-:1193 + the ctrl structs).
struct FlCtx {
    MdGeom geom;                                   // ctx->blk_geom window
    std::int32_t blk_org_x;                        // ctx->blk_org_x
    std::int32_t blk_org_y;
    std::uint32_t sb_origin_x;                     // ctx->sb_origin_x
    std::uint32_t sb_origin_y;
    std::uint8_t hbd_md;                           // SVT_EFFECTIVE_HBD_MD input
    std::uint8_t encoder_bit_depth_gt_8;           // SVT_EFFECTIVE_BIT_DEPTH > EB_EIGHT_BIT
    std::uint8_t shut_fast_rate;                   // ctx->shut_fast_rate
    std::uint8_t pd_pass;                          // PD_PASS_0 = 0 / PD_PASS_1 = 1
    std::uint8_t has_uv;                           // ctx->has_uv
    std::uint8_t bypass_encdec;                    // ctx->bypass_encdec
    std::uint8_t mds_subres_step;                  // ctx->mds_subres_step
    std::uint8_t uv_intra_comp_only;               // ctx->uv_intra_comp_only (written)
    std::uint8_t enable_psad;                      // ctx->enable_psad (written)
    std::uint8_t mds_do_chroma;                    // ctx->mds_do_chroma (written)
    std::uint8_t mds_do_ifs;                       // ctx->mds_do_ifs (written)
    std::uint8_t target_class;                     // ctx->target_class (CandClass)
    std::uint8_t ifs_level;                        // ctx->ifs_ctrls.level
    std::uint32_t md_stage_1_count[kCandClassTotal];  // ctx->md_stage_1_count
    // The ME-search window (md_full_pel_search / nsq / sq / pme).
    Mv2 ref_mv;                                    // ctx->ref_mv
    std::uint8_t md_subpel_skip_diag_refinement;   // md_subpel_me_ctrls.skip_diag_refinement
    const std::int32_t* nmv_vec_cost;              // md_rate_est_ctx->nmv_vec_cost
    const std::int32_t* nmvcoststack0;             // md_rate_est_ctx->nmvcoststack[0]
    const std::int32_t* nmvcoststack1;
    std::int16_t sprs_lev0_start_x;                // ctx->sprs_lev0_* (the sparse box)
    std::int16_t sprs_lev0_end_x;
    std::int16_t sprs_lev0_start_y;
    std::int16_t sprs_lev0_end_y;
    std::uint32_t geom_offset_x;                   // ctx->geom_offset_x/y (derive_me_offsets)
    std::uint32_t geom_offset_y;
    std::uint32_t sb_ptr_index;                    // ctx->sb_ptr->index
    // ctx->mvp_array[list][ref] / ctx->mvp_count[list][ref] (mutable - the
    // build_single_ref_mvp_array writer; check_spatial_mv_size reads).
    Mv2* mvpArr[2][4];
    std::uint8_t mvpCnt[2][4];
    // The ME-MV bookkeeping the read_refine_me_mvs pair reads/writes
    // (mode_decision.h / md_process.h windows).
    Mv2 sbMeMv[2][4];                              // ctx->sb_me_mv
    Mv2 subMeMv[2][4];                             // ctx->sub_me_mv
    Mv2 fpMeMv[2][4];                              // ctx->fp_me_mv
    Mv2 sqSbMeMv[2][4];                            // ctx->sq_sb_me_mv
    std::int32_t postSubpelMeMvCost[2][4];         // ctx->post_subpel_me_mv_cost
    std::uint32_t fpMeDist[2][4];                  // ctx->fp_me_dist
    std::int32_t refFrameTypeArr[29];         // ctx->ref_frame_type_arr (MODE_CTX_REF_FRAMES = TOTAL_REFS_PER_FRAME + TOTAL_COMP_REFS = 29)
    std::uint8_t totRefFrameTypes;                 // ctx->tot_ref_frame_types
    std::uint8_t isIntraBordered;                  // ctx->is_intra_bordered
    std::uint8_t useNeighboringModeEnabled;        // cand_reduction_ctrls.use_neighbouring_mode_ctrls.enabled
    std::uint8_t updatedEnablePme;                 // ctx->updated_enable_pme
    std::uint8_t shape;                            // ctx->shape (Part)
    std::uint32_t meSbAddr;                        // ctx->me_sb_addr (derive_me_offsets)
    std::uint32_t meBlockOffset;                   // ctx->me_block_offset
    std::uint32_t meCandOffset;                    // ctx->me_cand_offset
    std::uint32_t mdSubpelMinBlkSz;                // md_subpel_me_ctrls.min_blk_sz
    std::uint8_t mdSubpelEnabled;                  // md_subpel_me_ctrls.enabled
    std::uint8_t mdSubpelSearchMethod;             // md_subpel_me_ctrls.subpel_search_method
    // The per-(list,ref) resolved ref PicBufs (the get_ref_pic_buffer +
    // scaled-refs wall, pre-resolved by the caller - the S4/S5 park).
    const PicBuf* refPicArr[2][4];
    std::uint8_t refPruningEnabled;                // ref_pruning_ctrls.enabled
    // The md_sq_motion_search pcs walls threaded as scalars.
    std::int64_t sqPictureNumber;                  // pcs->picture_number
    std::int64_t sqRefPicPoc;                      // ppcs->ref_pic_poc_array[list][ref]
    std::uint8_t sqRefIsIntra;                     // the EbReferenceObject frame-type wall
    std::uint32_t sqMfmv0AsInt;                    // the TPL_MV_REF mfmv0 triple
    std::int16_t sqMfmv0X;
    std::int16_t sqMfmv0Y;
    std::uint8_t enableMe8x8;                      // ppcs->enable_me_8x8
    std::uint8_t enableMe16x16;                    // ppcs->enable_me_16x16
    // The ref-pruning state (perform_md_reference_pruning).
    std::uint32_t bestFpMvpDist[2][4];             // ctx->best_fp_mvp_dist
    std::uint8_t refFilteringRes[TOT_INTER_GROUP][2][4];  // ctx->ref_filtering_res .do_ref
    std::uint8_t bestFpMvpIdx[2][4];               // ctx->best_fp_mvp_idx
    // The PME state (pme_search).
    std::uint8_t validPmeMv[2][4];                 // ctx->valid_pme_mv
    Mv2 bestPmeMv[2][4];                           // ctx->best_pme_mv
    std::uint32_t pmeResDist[2][4];                // ctx->pme_res[list][ref].dist
    // The inverse-recon window (av1_perform_inverse_transform_recon*).
    std::uint8_t* cfl_temp_luma_recon;             // ctx->cfl_temp_luma_recon
    std::uint16_t* cfl_temp_luma_recon_16bit;      // ctx->cfl_temp_luma_recon16bit
    // P3-8: the CFL AC buffer + scratch prediction (av1_cost_calc_cfl /
    // compute_cfl_ac_components); scratchPrediction carries u/v planes only.
    std::int16_t* predBufQ3;                       // ctx->pred_buf_q3 (CFL_BUF_SQUARE)
    PicBuf scratchPrediction;                      // ctx->scratch_prediction_ptr
    std::uint8_t cflItrTh;                         // ctx->cfl_ctrls.itr_th
    std::uint8_t allowScreenContentTools;          // pcs->ppcs->frm_hdr.allow_screen_content_tools
    std::uint8_t allowIntrabcFrame;                // pcs->ppcs->frm_hdr.allow_intrabc
    std::uint8_t uv_mode;                          // ctx->uv_ctrls.uv_mode (ChromaSearchMode)
    std::uint8_t fixed_partition;                  // ctx->fixed_partition
    std::uint16_t blk_y_has_coeff;                 // ctx->blk_ptr->y_has_coeff (uint16: 16 TUs at 64x64 depth 2)
    std::uint8_t blk_u_has_coeff;
    std::uint8_t blk_v_has_coeff;
    PicBuf bypass_recon_pic;                       // svt_aom_get_recon_pic (the wall, pre-resolved)
    PicBuf recon_tmp;                              // ctx->blk_ptr->recon_tmp
    std::uint32_t full_lambda_md[2];               // ctx->full_lambda_md[EB_8_BIT_MD / EB_10_BIT_MD]
    std::uint32_t fast_lambda_md[2];
    std::uint32_t full_sb_lambda_md[2];            // ctx->full_sb_lambda_md
    std::uint8_t qp_index;                         // ctx->qp_index
    std::uint8_t me_q_index;                       // ctx->me_q_index
    std::uint8_t hbd_pack_done;                    // ctx->hbd_pack_done (written)
    // mds0 state (md_process.h:1191-:1200 window).
    std::uint64_t mds0_best_cost;
    std::uint32_t mds0_best_idx;
    std::uint8_t mds0_best_class;
    std::uint64_t mds0_best_class0_cost;
    std::uint64_t mds0_best_cost_per_class[kCandClassTotal];
    std::uint32_t md_me_dist;                      // ctx->md_me_dist
    std::uint32_t md_pme_dist;                     // ctx->md_pme_dist
    // mds0_ctrls (md_process.h:804-:810).
    std::uint8_t pruning_method_th;                // mds0_ctrls.pruning_method_th
    std::uint16_t per_class_dist_to_cost_th[kCandClassTotal];
    std::uint16_t dist_to_cost_th;                 // mds0_ctrls.dist_to_cost_th
    std::uint8_t mds0_use_hadamard_blk;            // ctx->mds0_use_hadamard_blk
    // cand_reduction_ctrls.cand_elimination_ctrls (md_process.h:523-:533).
    std::uint32_t cand_elim_enabled;
    std::uint16_t dc_only_th;
    std::uint16_t skip_dc_th;
    // cand_reduction_ctrls.reduce_filter_intra (:820).
    std::uint8_t reduce_filter_intra;
    // intra_ctrls (md_process.h:778-:789).
    std::uint8_t intra_mode_end;
    std::uint8_t prune_using_best_mode;
    std::int8_t skip_angular_delta1_th;
    std::int8_t skip_angular_delta2_th;
    std::int8_t skip_angular_delta3_th;
    // obmc_ctrls (md_process.h:123-:138) - the consumed window.
    std::uint8_t obmc_enabled;
    std::uint8_t obmc_trans_face_off;
    std::uint8_t obmc_max_blk_size;
    // The candidate-buffer walk state (md_stage_0).
    MdCandBf** cand_bf_ptr_array;                  // ctx->cand_bf_ptr_array
    std::uint64_t* fast_cost_array;                // ctx->fast_cost_array
    std::int32_t* txCoeffBuf;                      // ctx->tx_coeffs->y_buffer (the hadamard coeffs)
    // The uv-mode search window (product_coding_loop.c:7248-:7430 + :7466-:7734).
    // fast_cand_array + max_can_count (ppcs->max_can_count) + max_nics (ctx->max_nics)
    // back the injected candidates and the full-loop buffers.
    MdCand* fast_cand_array;                       // ctx->fast_cand_array
    std::uint32_t max_cand;              // ppcs->pa_me_data->max_cand
    std::uint32_t max_can_count;                   // ppcs->max_can_count
    std::uint32_t max_nics;                        // ctx->max_nics
    // The independent-uv search window (search_best_independent_uv_mode).
    std::uint32_t max_nics_uv;                     // ctx->max_nics_uv
    std::uint32_t* uv_cand_buff_indices;           // ctx->uv_cand_buff_indices
    std::uint8_t skip_ind_uv_if_only_dc;  // uv_ctrls.skip_ind_uv_if_only_dc
    std::uint8_t inter_vs_intra_cost_th;  // uv_ctrls.inter_vs_intra_cost_th
    std::uint8_t angular_pred_level;               // ctx->intra_ctrls.angular_pred_level
    std::uint8_t uv_nic_scaling_num;               // ctx->uv_ctrls.uv_nic_scaling_num
    std::uint8_t allintra;                         // pcs->scs->allintra
    // compute_lpd0_cost_allintra (product_coding_loop.c:8107-8158): the
    // variance window. sbVar points at the current SB's variance row
    // (pcs->ppcs->variance[sb_index]); sbIndex is the SB index (documentation).
    // staticConfigQp is scs->static_config.qp; lpd0QpBasedThScaling is the
    // qp_based_th_scaling_ctrls.lpd0_qp_based_th_scaling enable flag.
    const std::uint16_t* sbVar;
    std::uint32_t sbIndex;
    std::uint32_t staticConfigQp;
    std::uint8_t lpd0QpBasedThScaling;
    // compute_lpd0_cost_inter (product_coding_loop.c:8183-8256): the me window.
    // meResults is the current SB's me_results (pa_me_data->me_results[me_sb_addr]);
    // maxRefs / maxL0 are pa_me_data->max_refs / max_l0 (the strides).
    const MdMeSbResults* meResults;
    std::uint8_t maxRefs;
    std::uint8_t maxL0;
    std::uint8_t is_highest_layer;                 // ppcs->is_highest_layer
    std::uint8_t is_i_slice;                       // pcs->slice_type == I_SLICE
    // The two dispatch tables (product_coding_loop.c:53-:62) - the callees
    // are the threaded prediction/fast-cost walls.
    PredictionFn predTable[2];
    FastCostFn fastCostTable[2];
    // The light-PD1 TX-execution seam (perform_dct_dct_tx_light_pd1). Null =
    // the unported named gate (assert(0)).
    LightPd1TxFn fullLoopLightPd1TxFn;
    void* fullLoopLightPd1TxFnUser;
    // The obmc_trans_face_off wall set: svt_aom_obmc_motion_mode_allowed
    // (mode_decision.c:228-:270) + svt_aom_inter_pu_prediction_av1_obmc
    // thread as callables; svt_aom_motion_mode_allowed (:1159-:1195) is the
    // LANDED l7 inter_symbols::motionModeAllowed - the carrier carries its
    // frame-header window so the ported body calls the landed function.
    using ObmcAllowedFn = bool (*)(const FlCtx& ctx, const MdCand& cand);
    using MotionModeAllowedFn = int (*)(const FlCtx& ctx, const MdCand& cand);
    ObmcAllowedFn obmcAllowedFn;
    MotionModeAllowedFn motionModeAllowedFn;
    PredictionFn obmcPredFn;
    // The rate-estimation motion-mode fac bits (md_rate_estimation.h: the
    // two [BLOCK_SIZES_ALL][...] tables, flat, bsize-row-major).
    const std::int32_t* motionModeFacBits1;   // [bsize][2]
    const std::int32_t* motionModeFacBits;    // [bsize][MOTION_MODES]
    // The svt_aom_motion_mode_allowed frame-header window (md_process.h:
    // the frm_hdr bits + the blk_ptr/window scalars the l7 helper reads).
    std::uint8_t is_motion_mode_switchable;
    std::uint8_t force_integer_mv;
    std::uint8_t allow_warped_motion;
    std::uint8_t gm_type_rf0;
    std::uint32_t overlappable_neighbors;
    // ---------------------------------------------------------------------------
    // The A4D stage-walk window (md_process.h, the consumed fields).
    // ---------------------------------------------------------------------------
    std::uint8_t mds_do_txs;               // ctx->mds_do_txs (written)
    std::uint8_t mds_do_txt;               // ctx->mds_do_txt (written)
    std::uint8_t mds_do_spatial_sse;       // ctx->mds_do_spatial_sse (written)
    std::uint8_t mds_do_rdoq;              // ctx->mds_do_rdoq (written)
    std::uint8_t mds_fast_coeff_est_level; // ctx->mds_fast_coeff_est_level (written)
    std::uint8_t spatialSseLevel;          // ctx->spatial_sse_ctrls.level (SpatialSseLevel)
    std::uint8_t txtEnabled;               // ctx->txt_ctrls.enabled
    std::uint8_t txsEnabled;               // ctx->txs_ctrls.enabled
    std::uint8_t performMds1;              // ctx->perform_mds1
    std::uint8_t bypassMdStage1;           // ctx->bypass_md_stage_1
    std::uint8_t bypassMdStage2;           // ctx->bypass_md_stage_2
    std::uint8_t subresStep;               // ctx->subres_ctrls.step
    std::uint8_t rateEstPd0FastCoeffEstLevel;  // ctx->rate_est_ctrls.pd0_fast_coeff_est_level
    std::uint32_t* candBuffIndices[kCandClassTotal];  // ctx->cand_buff_indices[class]
    std::uint32_t* bestCandidateIndexArray;           // ctx->best_candidate_index_array
    std::uint32_t mdStage2Count[kCandClassTotal];     // ctx->md_stage_2_count
    std::uint32_t mdStage3Count[kCandClassTotal];     // ctx->md_stage_3_count
    std::uint8_t indUvAvail;               // ctx->ind_uv_avail
    std::uint8_t indUvLastMds;             // ctx->uv_ctrls.ind_uv_last_mds
    std::uint8_t bestUvMode[l16_rdo::MB_MODE_COUNT];  // ctx->best_uv_mode (UvPredictionMode)
    std::int32_t bestUvAngle[l16_rdo::MB_MODE_COUNT]; // ctx->best_uv_angle
    std::uint64_t bestUvCost[l16_rdo::MB_MODE_COUNT]; // ctx->best_uv_cost
    std::uint8_t rdoqSkipUv;               // ctx->rdoq_ctrls.skip_uv
    std::uint8_t rdoqDctDctOnly;           // ctx->rdoq_ctrls.dct_dct_only
    std::uint8_t pfShape;                  // ctx->pf_ctrls.pf_shape
    std::uint8_t scalePalette;             // ctx->scale_palette
    std::uint8_t reducedTxSet;             // ppcs->frm_hdr.reduced_tx_set
    // The full-loop entries (the A4D walls threaded as callables - the
    // predTable/fastCostTable convention). full_loop_core takes the
    // BlockLocation* flattened to input_origin_index (the A4C fold).
    using FullLoopFn = void (*)(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                                std::uint32_t input_origin_index);
    using FullLoopPd0Fn = void (*)(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                                   std::uint32_t input_origin_index, std::uint32_t blk_origin_index);
    using IntraUvFastRateFn = std::uint64_t (*)(FlCtx& ctx, MdCandBf& cand_bf, bool use_accurate_cfl);
    FullLoopFn fullLoopFn;
    FullLoopPd0Fn fullLoopPd0Fn;
    FullLoopFn fullLoopLightPd1Fn;   // full_loop_core_light_pd1 has the same flattened shape
    IntraUvFastRateFn intraUvFastRateFn;
    // The A4D recon-copy window.
    std::uint8_t cflEnabled;         // ctx->cfl_ctrls.enabled
    std::uint32_t round_origin_x;    // ctx->round_origin_x
    std::uint32_t round_origin_y;
    NeighborArrayUnit* reconNeighY;  // ctx->recon_neigh_y
    NeighborArrayUnit* reconNeighCb;
    NeighborArrayUnit* reconNeighCr;
    NeighborArrayUnit* lumaReconNa16bit;  // ctx->luma_recon_na_16bit
    NeighborArrayUnit* cbReconNa16bit;
    NeighborArrayUnit* crReconNa16bit;
    // The A4D block-init window (update_neighbour_arrays' write targets +
    // the init writes).
    std::uint16_t tile_index;             // ctx->tile_index
    NeighborArrayUnit* leafPartitionNa;   // ctx->leaf_partition_na
    NeighborArrayUnit* lumaDcSignLevelCoeffNa;   // ctx->luma_dc_sign_level_coeff_na
    NeighborArrayUnit* cbDcSignLevelCoeffNa;
    NeighborArrayUnit* crDcSignLevelCoeffNa;
    NeighborArrayUnit* txfmContextArray;  // ctx->txfm_context_array
    std::uint8_t sb64SbSizeIs64;          // scs->super_block_size == 64
    std::uint8_t sb64_sq_no4xn_geom;      // ctx->sb64_sq_no4xn_geom (written)
    std::uint8_t redundant_blk;           // ctx->redundant_blk
    // P3-9c: the SB-init window (svt_aom_init_sb_data :10652-:10699).
    std::uint8_t skip_intra;              // ctx->skip_intra
    std::int8_t lpd1_pd1_level;           // ctx->lpd1_ctrls.pd1_level (REGULAR_PD1 = -1)
    std::uint32_t coded_area_sb;          // ctx->coded_area_sb
    std::uint32_t coded_area_sb_uv;       // ctx->coded_area_sb_uv
    std::uint8_t params_status;           // ctx->params_status
    std::uint8_t copied_neigh_arrays;     // ctx->copied_neigh_arrays
    // ---------------------------------------------------------------------------
    // P3-4: the full-loop single-DCT window (full_loop_core
    // product_coding_loop.c:6772-6962, perform_dct_dct_tx :5520-5845,
    // svt_aom_full_loop_uv full_loop.c:2033). Each field is the reference
    // carrier read by those bodies; the row fixture fills them explicitly.
    // ---------------------------------------------------------------------------
    FullLoopLeaves fullLoopLeaves;          // transform/quant/inv-recon seams (null = real leaves)
    void* fullLoopLeafUser;                 // the quant leaf's QuantInvQuantCarrier (bindRealFullLoopLeaves)
    std::uint8_t mdStage;                   // ctx->md_stage (MdStage: 0..3)
    std::uint8_t tuneSsimLevel;             // ctx->tune_ssim_level (SsimLevel)
    std::uint8_t coeffRateEstLvl;           // ctx->rate_est_ctrls.coeff_rate_est_lvl
    std::uint8_t updateSkipCtxDcSignCtx;    // ctx->rate_est_ctrls.update_skip_ctx_dc_sign_ctx
    std::uint32_t txShortcutBypassTxTh;     // ctx->tx_shortcut_ctrls.bypass_tx_th
    std::uint8_t txShortcutApplyPfOnCoeffs; // ctx->tx_shortcut_ctrls.apply_pf_on_coeffs
    std::uint8_t txShortcutChromaDetectorLevel;  // ctx->tx_shortcut_ctrls.chroma_detector_level
    std::uint8_t useTxShortcutsMds3;        // ctx->use_tx_shortcuts_mds3
    // P3-6: the txs_ctrls window the TX search reads (get_start_end_tx_depth
    // arms + perform_tx_partitioning's per-depth skip / quadrant gates) and the
    // depth-1/2 candidate buffers tx_type_search/update_tx_cand_bf commit from.
    std::uint8_t txsPrevDepthCoeffExitTh;   // ctx->txs_ctrls.prev_depth_coeff_exit_th
    std::uint8_t txsIntraClassMaxDepthSq;   // ctx->txs_ctrls.intra_class_max_depth_sq
    std::uint8_t txsIntraClassMaxDepthNsq;  // ctx->txs_ctrls.intra_class_max_depth_nsq
    std::uint8_t txsInterClassMaxDepthSq;   // ctx->txs_ctrls.inter_class_max_depth_sq
    std::uint8_t txsInterClassMaxDepthNsq;  // ctx->txs_ctrls.inter_class_max_depth_nsq
    std::uint32_t txsQuadrantThSf;          // ctx->txs_ctrls.quadrant_th_sf
    // P3-6d: the txt_ctrls window the multi-type tx_type_search reads
    // (product_coding_loop.c:4600-:4672, :4895-:4907) plus the TXS
    // depth1/depth2 txt group offsets (get_tx_type_group :4246-:4266).
    std::uint8_t txtGroupInterLt16x16;      // ctx->txt_ctrls.txt_group_inter_lt_16x16
    std::uint8_t txtGroupInterGtEq16x16;    // ctx->txt_ctrls.txt_group_inter_gt_eq_16x16
    std::uint8_t txtGroupIntraLt16x16;      // ctx->txt_ctrls.txt_group_intra_lt_16x16
    std::uint8_t txtGroupIntraGtEq16x16;    // ctx->txt_ctrls.txt_group_intra_gt_eq_16x16
    std::uint32_t txtEarlyExitDistTh;       // ctx->txt_ctrls.early_exit_dist_th
    std::uint32_t txtEarlyExitCoeffTh;      // ctx->txt_ctrls.early_exit_coeff_th
    std::uint16_t txtSatdEarlyExitThIntra;  // ctx->txt_ctrls.satd_early_exit_th_intra
    std::uint16_t txtSatdEarlyExitThInter;  // ctx->txt_ctrls.satd_early_exit_th_inter
    std::uint16_t txtSatdThQWeight;         // ctx->txt_ctrls.satd_th_q_weight
    std::uint16_t txtRateCostTh;            // ctx->txt_ctrls.txt_rate_cost_th
    std::uint8_t txtQpBasedThScaling;       // scs->qp_based_th_scaling_ctrls.txt_qp_based_th_scaling
    std::uint32_t txtQp;                    // scs->static_config.qp
    std::uint8_t txsDepth1TxtGroupOffset;   // ctx->txs_ctrls.depth1_txt_group_offset
    std::uint8_t txsDepth2TxtGroupOffset;   // ctx->txs_ctrls.depth2_txt_group_offset
    // P3-6d: the TXT per-tx-type scratch planes (the reference's
    // recon_ptr[tx_type] / quant_coeff_ptr[tx_type] / recon_coeff_ptr[tx_type]
    // for tx_type != DCT_DCT; index 0 is unused - DCT_DCT uses cand_bf's own
    // planes). Bound by the caller (DecisionState owns the storage; these are
    // pointers to the 16-entry PicBuf view arrays, keeping FlCtx small enough
    // for the value-embedded test fixtures).
    const PicBuf* txtQuant;
    const PicBuf* txtRecCoeff;
    const PicBuf* txtRecon;
    MdCandBf* cand_bf_tx_depth_1;           // ctx->cand_bf_tx_depth_1
    MdCandBf* cand_bf_tx_depth_2;           // ctx->cand_bf_tx_depth_2
    // P3-6: the tx-depth / TU-iteration cursors perform_tx_partitioning and
    // tx_type_search carry on the context (the reference ctx->tx_depth /
    // txb_itr / txb_1d_offset).
    std::uint8_t tx_depth;
    std::uint32_t txb_itr;
    std::uint32_t txb_1d_offset;
    // non_normative_txs (product_coding_loop.c:9099-9227): the min eob over
    // each half-Tx (h = tx_size_high / 2, v = tx_size_wide / 2). The sentinel
    // is (uint16)~0 (the reference initialises to ~0 and never reads it
    // before non_normative_txs runs).
    std::uint16_t min_nz_h;
    std::uint16_t min_nz_v;
    // P3-6b: the TXS neighbor-array window (the reference ctx->tx_search_luma_recon_na /
    // tx_search_luma_recon_na_16bit / full_loop_luma_dc_sign_level_coeff_na).
    // txSearchReconNa is set only for intra (the reference sets it under
    // !is_inter); fullLoopLumaDcSignNa is set unconditionally.
    NeighborArrayUnit* txSearchReconNa;        // ctx->tx_search_luma_recon_na
    NeighborArrayUnit* txSearchReconNa16bit;   // ctx->tx_search_luma_recon_na_16bit
    NeighborArrayUnit* fullLoopLumaDcSignNa;   // ctx->full_loop_luma_dc_sign_level_coeff_na
    // P3-6b: scs->sb_size (the left-multipler and the reset copy bound).
    std::uint32_t sbSizeLuma;
    // P3-6b: the pcs-owned TXS neighbor arrays (the tx_reset/update/initialize
    // spans' read/write targets). Null = not bound (the default RowState
    // path never reaches the intra TXS arms).
    const TxsPcsNas* txsNas;
    // P3-6b: the intra sub-TU prediction seam (svt_av1_predict_intra_block).
    // Null = no-op (the test injects the recording seam; the default rows
    // never reach the intra TXS path).
    IntraLumaPredictionFn intraLumaPredictionFn;
    std::uint8_t cflCplxTh;                 // ctx->cfl_ctrls.cplx_th
    std::uint8_t cfl_prediction_fired;      // P3-8b wiring sentinel: fullLoopCore sets true each time cfl_prediction is called
    std::uint8_t needHbdCompMds3;           // ctx->need_hbd_comp_mds3
    std::uint8_t isSubresSafe;              // ctx->is_subres_safe
    std::uint8_t mimicOnlyTx4x4;            // pcs->mimic_only_tx_4x4
    std::uint8_t segmentId;                 // ctx->blk_ptr->segment_id
    std::int32_t segQpOffset;               // frm_hdr.segmentation_params alt-q offset (0 = off)
    std::uint8_t skipCoeffCtx;              // ctx->skip_coeff_ctx
    std::uint8_t skipModeCtx;               // ctx->skip_mode_ctx
    std::uint8_t blkSkipDecision;           // ctx->blk_skip_decision
    std::uint8_t txMode;                    // pcs->ppcs->frm_hdr.tx_mode
    std::uint32_t alignedWidth;             // pcs->ppcs->aligned_width
    std::uint32_t alignedHeight;            // pcs->ppcs->aligned_height
    double acBias;                          // pcs->scs->static_config.ac_bias
    std::uint8_t acBiasIsISlice;            // pcs->slice_type == I_SLICE
    std::uint8_t acBiasTemporalLayerIndex;  // pcs->temporal_layer_index
    std::uint64_t threeQuadEnergy;          // ctx->three_quad_energy
    std::uint8_t chromaComplexity;          // ctx->chroma_complexity (written by the full loop)
    std::uint8_t cflComplexity;             // ctx->cfl_complexity (written by the full loop)
    PicBuf txCoeffs;                        // ctx->tx_coeffs (int32 planes through the byte convention)
    const l16_rdo::MdRateEstimationContext* mdRateEstCtx;  // ctx->md_rate_est_ctx
    std::uint8_t* mdLevelsBuf;              // ctx->md_levels_buf (TX_PAD_2D scratch)
    std::int8_t* mdCoeffContexts;           // ctx->md_coeff_contexts (MAX_TX_SQUARE scratch)
    std::int16_t lumaTxbSkipContext;        // ctx->luma_txb_skip_context
    std::int16_t lumaDcSignContext;         // ctx->luma_dc_sign_context
    std::int16_t cbTxbSkipContext;          // ctx->cb_txb_skip_context
    std::int16_t cbDcSignContext;           // ctx->cb_dc_sign_context
    std::int16_t crTxbSkipContext;          // ctx->cr_txb_skip_context
    std::int16_t crDcSignContext;           // ctx->cr_dc_sign_context
    // The tx-size-bits wall (fullCost's TX_MODE_SELECT arm; unused at
    // TX_MODE_LARGEST): xd->up_available/left_available/above_mbmi/left_mbmi/
    // mb_to_right_edge/mb_to_bottom_edge and the txfm-context neighbour arrays.
    std::uint8_t xdUpAvailable;
    std::uint8_t xdLeftAvailable;
    std::int32_t xdAboveBsize;
    std::int32_t xdLeftBsize;
    std::int32_t xdAboveInter;
    std::int32_t xdLeftInter;
    std::int32_t xdMbToRightEdge;
    std::int32_t xdMbToBottomEdge;
    std::uint8_t* aboveTxfmContext;         // ctx->above_txfm_context
    std::uint8_t* leftTxfmContext;          // ctx->left_txfm_context
    // P2-10: opaque driver state for the predTable / fastCostTable callables
    // (the l6 inter decision driver binds its predicate/cost carriers here).
    void* driverCtx;
    // ---------------------------------------------------------------------------
    // P3-10: the md_encode_block driver window (product_coding_loop.c:8261-:9630).
    // The fields the three encode-block spans read/write beyond the stage-walk
    // window above.
    // ---------------------------------------------------------------------------
    std::uint8_t segmentation_enabled;         // frm_hdr.segmentation_params.segmentation_enabled
    std::uint8_t blk_lambda_tuning;            // ppcs->blk_lambda_tuning
    std::uint8_t tune;                         // scs->static_config.tune (TUNE_SSIM / TUNE_IQ / TUNE_MS_SSIM)
    std::uint8_t sframe_ref_pruned;            // ppcs->sframe_ref_pruned
    std::uint8_t md_pme_enabled;               // ctx->md_pme_ctrls.enabled
    std::int32_t approx_inter_rate;            // ctx->approx_inter_rate
    std::uint8_t mds0_use_hadamard_sb;         // ctx->mds0_use_hadamard_sb
    std::uint32_t tx_shortcut_use_mds3_shortcuts_th;  // ctx->tx_shortcut_ctrls.use_mds3_shortcuts_th
    std::uint8_t inter_intra_comp_enabled;     // ctx->inter_intra_comp_ctrls.enabled
    std::uint8_t slice_type;                   // pcs->slice_type (B_SLICE 0 / I_SLICE 1)
    std::uint8_t md_subpel_mvp_th;             // ctx->md_subpel_me_ctrls.mvp_th
    std::uint8_t md_sq_me_enabled;             // ctx->md_sq_me_ctrls.enabled
    std::uint8_t md_disallow_nsq_search;       // ctx->md_disallow_nsq_search
    std::uint32_t nsq_max_part0_to_part1_dev;  // ctx->nsq_search_ctrls.max_part0_to_part1_dev
    std::uint8_t nsq_min_nsq_block_size;       // ctx->nsq_geom_ctrls.min_nsq_block_size
    std::uint8_t skip_sub_depth_enabled;       // ctx->skip_sub_depth_ctrls.enabled
    std::uint8_t skip_sub_depth_max_size;      // ctx->skip_sub_depth_ctrls.max_size
    std::uint8_t disallow_4x4;                 // ctx->disallow_4x4
    std::uint8_t nsq_psq_txs_enabled;          // ctx->nsq_psq_txs_ctrls.enabled
    std::uint32_t md_stage_0_count[kCandClassTotal];  // ctx->md_stage_0_count (set by generate_md_stage_0_cand)
    std::uint32_t md_stage_1_total_count;      // ctx->md_stage_1_total_count (written by post_mds0_nic_pruning)
    std::uint32_t md_stage_2_total_count;      // ctx->md_stage_2_total_count (written by post_mds1_nic_pruning)
    std::uint32_t md_stage_3_total_count;      // ctx->md_stage_3_total_count (written by post_mds2_nic_pruning)
    std::uint8_t mds0_best_class_it;           // ctx->mds0_best_class_it
    std::uint8_t mds1_best_idx;                // ctx->mds1_best_idx
    std::uint8_t mds1_best_class_it;           // ctx->mds1_best_class_it
    // PD0 window (product_coding_loop.c:8261-:8372).
    std::uint8_t pd0_level;                    // ctx->pd0_ctrls.pd0_level (PD0_LVL_6 = lightest)
    std::uint8_t pd0_use_src_samples;          // ctx->pd0_use_src_samples
    std::uint32_t* pd0_mds0_best_cost;          // ctx->pd0_mds0_best_cost[mds_idx] (caller-owned)
    std::uint8_t use_lpd1_detector[kLpd1Levels];      // ctx->lpd1_ctrls.use_lpd1_detector
    // Light-PD1 window (product_coding_loop.c:8945-:9099).
    std::uint8_t lpd1_globalmv_bypass_th;      // ctx->lpd1_globalmv_bypass_th
    std::int32_t lpd1_skip_tx_score_th;        // ctx->lpd1_tx_skip_decision_ctrls.skip_tx_score_th
    std::uint32_t lpd1_use_mds3_shortcuts_th;  // ctx->lpd1_tx_ctrls.use_mds3_shortcuts_th
    // The lpd1_try_mds0_bypass window (product_coding_loop.c:8857-:8998). The
    // bypass reads the synthetic GLOBALMV gates; the neighbor-scan job
    // (svt_aom_compute_inter_mode_ctx_light) is NOT threaded in the lpd1 full
    // loop (no xd/cm), so the inter_mode_ctx value rides on the carrier - the
    // caller (or the test fixture) provides it. is_inter_ctx is read as-is
    // (the reference sets it in init_fast_loop, AFTER this span - stale at
    // bypass time; the port carries the same caller-provided value).
    std::uint8_t use_ref_frame_mvs;            // pcs->ppcs->frm_hdr.use_ref_frame_mvs
    MdcWmParams gmParams;                      // pcs->ppcs->global_motion[LAST_FRAME]
    std::int16_t interModeCtx;                // ctx->inter_mode_ctx[gmv_ref] (caller-provided)
    std::uint8_t is_inter_ctx;                // ctx->is_inter_ctx (as-is)
    // Light-PD1 TX-skip decision window (product_coding_loop.c:6260-:6468).
    std::uint8_t do_md_recon;              // svt_aom_do_md_recon result (caller-threaded)
    std::uint16_t lpd1_dist_energy_th;         // ctx->lpd1_tx_skip_decision_ctrls.dist_energy_th
    std::uint16_t lpd1_rd_skip_th;             // ctx->lpd1_tx_skip_decision_ctrls.rd_skip_th
    std::uint16_t lpd1_blk_skip_luma_rd_pct;   // ctx->lpd1_blk_skip_luma_rd_pct
    std::uint16_t lpd1_chroma_skip_energy_th;  // ctx->lpd1_chroma_skip_energy_th
    std::uint8_t lpd1_zero_y_coeff_exit;       // ctx->lpd1_tx_ctrls.zero_y_coeff_exit
    std::uint8_t lpd1_chroma_detector_level;   // ctx->lpd1_tx_ctrls.chroma_detector_level
    std::uint8_t lpd1_use_uv_shortcuts_on_y_coeffs;  // ctx->lpd1_tx_ctrls.use_uv_shortcuts_on_y_coeffs
    std::uint8_t lpd1_chroma_comp;             // ctx->lpd1_chroma_comp (written by fullLoopCoreLightPd1)
    std::uint8_t is_luma_dominant_input;       // pcs->ppcs->is_luma_dominant_input
    // The xd neighbor-mode window the lpd1_should_perform_tx dist-skip arm reads
    // (xd->left_mbmi->block_mi / xd->above_mbmi->block_mi: mode + skip).
    l16_rdo::PredictionMode xdLeftMode;        // xd->left_mbmi->block_mi.mode
    l16_rdo::PredictionMode xdAboveMode;       // xd->above_mbmi->block_mi.mode
    std::uint8_t xdLeftSkip;                   // xd->left_mbmi->block_mi.skip
    std::uint8_t xdAboveSkip;                  // xd->above_mbmi->block_mi.skip
    std::uint8_t unipred_bias;           // pcs->scs->vq_ctrls.sharpness_ctrls.unipred_bias && pcs->ppcs->is_noise_level
    std::uint8_t picture_qp;               // pcs->ppcs->picture_qp
    std::uint32_t frame_interp_filter;     // pcs->ppcs->frm_hdr.interpolation_filter
    std::uint8_t pcs_tot_ref_frame_types;        // pcs->ppcs->tot_ref_frame_types
    std::uint8_t use_best_references;      // pcs->ppcs->scs->mrp_ctrls.use_best_references
    std::uint8_t temporal_layer_index;       // pcs->temporal_layer_index
    // get_enable_use_best_me (product_coding_loop.c:9229-:9260): the b64 / me
    // distortion window. b64Size is scs->b64_size, b64TotalCount is
    // pcs->b64_total_count, me8x8Distortion is ppcs->me_8x8_distortion, tplEnable
    // is ppcs->tpl_ctrls.enable (the RA warp stats gate).
    std::uint32_t b64Size;                  // scs->b64_size
    std::uint32_t b64TotalCount;            // pcs->b64_total_count
    const std::uint32_t* me8x8Distortion;   // ppcs->me_8x8_distortion
    std::uint8_t tplEnable;                 // ppcs->tpl_ctrls.enable
    PicBuf input_frame16bit;                 // pcs->input_frame16bit (the 10-bit input pic)
    PicBuf recon_8bit_pic;                   // the 8-bit recon pic (the convert wall's source)
    const std::int32_t* pcs_ref_frame_type_arr;  // the pcs->ref_frame_type_arr source (memcpy'd into refFrameTypeArr)
    NicPruningCtrls* pruning_ctrls;          // the pruning ctrls the post_mds*_nic_pruning walls read
    std::uint32_t qp_config;                      // scs->static_config.qp (the nic-pruning qp-fold)
    std::uint8_t qp_scaling_enable;               // the qp-fold enable
    std::uint64_t rec_dist_per_quadrant[4];  // ctx->rec_dist_per_quadrant (the quadrant walk writes it)
    std::uint8_t obmc_weighted_pred_ready;
    std::uint8_t obmc_neighbor_luma_pred_ready;
    std::uint8_t obmc_neighbor_chroma_pred_ready;
    std::uint8_t obmc_is_luma_neigh_10bit;
    EncodeBlockBlk* blk_ptr;             // ctx->blk_ptr (the BlkStruct window the pd0/light_pd1 bodies write)
};

// av1me.h:50-51 AomVarianceFn: (a, a_stride, b, b_stride, sse) with a =
// pred, b = src at the fast-loop call sites. The dispatch is the
// svt_aom_mefn_ptr table (av1me.h:69) folded to a function - the C kernels
// are the landed analysis:: VAR instances (the fn_ptr-dispatch-as-direct-
// calls deviation, MC1's convention).
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
using VarianceFn = std::uint32_t (*)(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                     std::uint32_t* sse);

VarianceFn mefnVf(entropy::BlockSize bsize);

// product_coding_loop.c:966-:979 fast_loop_core_pd0.
void fastLoopCorePd0(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index,
                     std::uint32_t cu_origin_index);

// product_coding_loop.c:981-:1038 fast_loop_core_light_pd1 (the loc->
// input_origin_index flattens to the parameter).
void fastLoopCoreLightPd1(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:1040-:1136 obmc_trans_face_off.
void obmcTransFaceOff(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:1209-:1293 fast_loop_core (the BlockLocation*
// flattens to input_origin_index).
void fastLoopCore(MdCandBf* cand_bf, FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:1500-:1580 process_cand_itr (the PAETH_PRED + 1
// = 13-entry regular_intra_cost array).
bool processCandItr(const FlCtx& ctx, const MdCand& cand, std::uint8_t itr, l16_rdo::PredictionMode best_reg_intra_mode,
                    std::uint64_t best_reg_intra_cost, const std::uint64_t* regular_intra_cost);

// product_coding_loop.c:1448-:1464 md_stage_0_pd0 (the ctx->fast_cand_array
// + its count travel as parameters).
void mdStage0Pd0(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, std::uint32_t blk_origin_index,
                 MdCand* fast_cand_array, std::uint32_t fast_cand_count);

// filter.h:60-72 av1_make_interp_filters / av1_broadcast_interp_filter.
std::uint32_t av1MakeInterpFilters(std::uint32_t y_filter, std::uint32_t x_filter);
std::uint32_t av1BroadcastInterpFilter(std::uint32_t filter);

// product_coding_loop.c:1466-:1498 md_stage_0_light_pd1 (the frame-header
// interpolation_filter threads as frame_interp_filter).
void mdStage0LightPd1(FlCtx* ctx, MdCandBf** cand_bf_ptr_array_base, MdCand* fast_cand_array,
                      std::uint32_t fast_cand_count, const PicBuf& input_pic, std::uint32_t input_origin_index,
                      std::uint32_t frame_interp_filter);

// md_process.c:29-:33 uni_psy_bias.
extern const std::uint8_t uniPsyBias[64];

// product_coding_loop.c:1855-:1990 md_full_pel_search. The pcs walls
// thread: frm_hdr base_q_idx -> base_q_idx; the ref-pic buffer travels as
// the PicBuf carrier (the scaled-ref machinery svt_aom_use_scaled_rec_
// refs_if_needed is the caller's concern - named park).
void mdFullPelSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                     DistortionType dist_type, std::int16_t mvx, std::int16_t mvy,
                     std::int16_t search_position_start_x, std::int16_t search_position_end_x,
                     std::int16_t search_position_start_y, std::int16_t search_position_end_y,
                     std::int16_t sparse_search_step, std::uint8_t is_sprs_lev0_performed, std::int16_t* best_mvx,
                     std::int16_t* best_mvy, std::uint32_t* best_cost, std::uint8_t hbd_md, std::uint8_t base_q_idx);

// product_coding_loop.c:1771-:1840 md_full_pel_search_large_lbd.
void mdFullPelSearchLargeLbd(const pipeline::SvtMvCostParam& mv_cost_params, FlCtx* ctx, const PicBuf& input_pic,
                             const PicBuf& ref_pic, std::uint32_t input_origin_index, std::int16_t mvx,
                             std::int16_t mvy, std::int16_t search_position_start_x,
                             std::int16_t search_position_end_x, std::int16_t search_position_start_y,
                             std::int16_t search_position_end_y, std::int16_t sparse_search_step,
                             std::int16_t* best_mvx, std::int16_t* best_mvy, std::uint32_t* best_cost);

// The MeSbResults carrier with the ME-MV array (me_sb_results.h:38-46; the
// l16 md_slices twin lacks me_mv_array - the NSQ/SQ spans read it).
struct MdMeSbResults {
    std::uint8_t* total_me_candidate_index;
    Mv2* me_mv_array;                       // [PU * max_refs + ref] (list-0) / + max_l0 + ref (list-1)
    l16_rdo::MeCandidate* me_candidate_array;
};

// MdNsqMotionSearchCtrls (md_process.h:291-:302, the consumed fields).
struct MdNsqCtrls {
    std::uint8_t enabled;
    DistortionType dist_type;
    std::uint8_t full_pel_search_width;
    std::uint8_t full_pel_search_height;
    std::uint8_t enable_psad;
};

// MdSqMotionSearchCtrls (md_process.h:304-:352, the consumed fields).
struct MdSqCtrls {
    std::uint8_t enabled;
    DistortionType dist_type;
    std::uint16_t pame_distortion_th;
    std::uint8_t sprs_lev0_enabled;
    std::uint8_t sprs_lev0_step;
    std::uint16_t sprs_lev0_w;
    std::uint16_t sprs_lev0_h;
    std::uint16_t max_sprs_lev0_w;
    std::uint16_t max_sprs_lev0_h;
    std::int16_t sprs_lev0_multiplier;
    std::uint8_t sprs_lev1_enabled;
    std::uint8_t sprs_lev1_step;
    std::uint16_t sprs_lev1_w;
    std::uint16_t sprs_lev1_h;
    std::uint16_t max_sprs_lev1_w;
    std::uint16_t max_sprs_lev1_h;
    std::int16_t sprs_lev1_multiplier;
    std::uint8_t sprs_lev2_enabled;
    std::uint8_t sprs_lev2_step;
    std::uint16_t sprs_lev2_w;
    std::uint16_t sprs_lev2_h;
    std::uint8_t enable_psad;
};

// MdSubPelSearchCtrls (md_process.h:384-:418, the consumed fields).
struct MdSubPelCtrls {
    std::uint8_t enabled;
    SubpelSearchType subpel_search_type;
    SubpelForceStop max_precision;
    SubpelSearchMethods subpel_search_method;
    int subpel_iters_per_step;
    int pred_variance_th;
    std::uint8_t abs_th_mult;
    int round_dev_th;
    std::uint8_t skip_diag_refinement;
    std::uint8_t min_blk_sz;
    std::uint8_t mvp_th;
    int hp_mv_th;
    std::int32_t bias_fp;
};

// product_coding_loop.c:2582-:2681 md_subpel_search_fixed_stage (the ref
// PicBuf + the src block travel as parameters).
std::uint32_t mdSubpelSearchFixedStage(FlCtx* ctx, const PicBuf& ref_pic, const std::uint8_t* src,
                                       const int src_stride, Mv2* me_mv, const MdSubPelCtrls& sub_ctrls);

// The mcomp subpel-tree wall (svt_av1_find_best_sub_pixel_tree_pruned,
// mcomp.c - PARKED in A3M) threads as the callable; MdSubpelParams
// (mcomp.h:70-100 SUBPEL_MOTION_SEARCH_PARAMS) carries the consumed
// window. buf2d is the reference's struct svt_buf_2d.
struct MdBuf2d {
    const std::uint8_t* buf;
    int width;
    int height;
    int stride;
};
struct MdSubpelParams {
    SubpelStage search_stage;        // :96
    std::uint8_t list_idx;           // :80
    std::uint8_t ref_idx;            // :81
    std::uint8_t allow_hp;           // :82 frm_hdr.allow_high_precision_mv
    SubpelForceStop forced_stop;     // :90
    int iters_per_step;              // :92
    int col_min, col_max, row_min, row_max;  // :100 the subpel range outs
    pipeline::SvtMvCostParam mv_cost_params;  // :75
    SubpelSearchType subpel_search_type;      // :93 var_params
    int var_w;                                // :94 block_size_wide
    int var_h;                                // :95 block_size_high
    MdBuf2d ref_buf;                          // ms_buffers->ref
    MdBuf2d src_buf;                          // ms_buffers->src
    int pred_variance_th;                     // :97
    int abs_th_mult;                          // :98
    int round_dev_th;                         // :99
    std::uint8_t skip_diag_refinement;        // :100-ish
    std::int32_t bias_fp;                     // var_params.bias_fp
    int          bsize;                       // ctx->blk_geom->bsize (P2-3: the tree's block-size LUT index)
};

// product_coding_loop.c:2462-:2578 md_subpel_search. The walls thread:
// the subpel tree as subpelSearchFn (the A3M park), xd->mi_row/mi_col as
// parameters, cm->mi_rows/mi_cols as cm_mi_rows/cm_mi_cols, the ref PicBuf
// pre-resolved (the scaled-ref park), frm_hdr base_q_idx as a parameter.
using MdSubpelSearchFn = int (*)(FlCtx& ctx, const MdSubpelParams& params, Mv2 subpel_start_mv, Mv2* best_mv);
int mdSubpelSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, SubpelStage search_stage,
                   const MdSubPelCtrls& md_subpel_ctrls, std::uint8_t rf, Mv2* me_mv, std::uint8_t allow_hp,
                   int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols, std::uint8_t base_q_idx,
                   MdSubpelSearchFn subpel_search_fn);

// The read_refine_me_mvs walls: choose_best_av1_mv_pred (the l16 threaded
// wall) writes the two best_pred_mv slots; the subpel TREE (fixed-stage vs
// the threaded pruned tree) routes through subpelTreeFn.
using ChooseBestMvPredFn = void (*)(FlCtx& ctx, std::int32_t ref_pair, Mv2 me_mv, Mv2* best_pred_mv);
using SubpelTreeFn = MdSubpelSearchFn;

// product_coding_loop.c:2685-:2760 read_refine_me_mvs_light_pd1. The pcs
// walls thread: me_results + max_l0/max_refs (the me_mv_array read), the
// per-ref resolved PicBufs on the carrier, me_block_offset/me_cand_offset
// as parameters (the caller's derive_me_offsets), frm_hdr base_q_idx.
void readRefineMeMvsLightPd1(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results,
                             std::uint32_t me_block_offset, std::uint32_t me_cand_offset, std::uint8_t max_l0,
                             std::uint8_t max_refs, std::uint8_t base_q_idx, ChooseBestMvPredFn choose_best_mv_pred,
                             SubpelTreeFn subpel_tree, const MdSubPelCtrls& sub_ctrls, int mi_row, int mi_col,
                             int cm_mi_rows, int cm_mi_cols);

// product_coding_loop.c:2764-:2887 read_refine_me_mvs. The pc_tree walls
// thread: tested_blk[PART_N][0] as blk_avail_sqi, the parent's
// tested_blk[PART_N][0] as parent_tested_n0 (the 4x4 branch).
void readRefineMeMvs(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results, std::uint8_t max_l0,
                     std::uint8_t max_refs, std::uint8_t max_cand, std::uint8_t base_q_idx,
                     ChooseBestMvPredFn choose_best_mv_pred, SubpelTreeFn subpel_tree,
                     const MdSubPelCtrls& sub_ctrls, const MdNsqCtrls& nsq_ctrls, const MdSqCtrls& sq_ctrls,
                     int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols, bool blk_avail_sqi,
                     bool parent_tested_n0);

// The TplSrcStats window (coding_unit.h:250-:258) - the consumed fields.
struct TplSrcStatsWindow {
    std::uint8_t best_mode;   // PredictionMode
    std::int32_t best_rf_idx;
};

// The ppcs window get_sb_tpl_inter_stats consumes (md_process.h /
// product_coding_loop.c:2895-:2955). The tpl_src_stats_buffer is the
// caller's flat [aligned16_height * aligned16_width] array; the walk
// indexes it with the SB origin.
struct TplPcsWindow {
    std::uint8_t tpl_enable;                  // ppcs->tpl_ctrls.enable
    std::uint8_t tpl_src_data_ready;          // ppcs->tpl_src_data_ready
    std::uint8_t disable_intra_pred_nref;     // ppcs->tpl_ctrls.disable_intra_pred_nref
    std::uint8_t temporal_layer_index;
    std::uint8_t hierarchical_levels;
    std::int32_t aligned_width;               // (ppcs->aligned_width + 15) >> 4 happens in the body
    std::uint8_t dispenser_search_level;      // tpl_ctrls.dispenser_search_level
    std::int32_t sb_width;                    // sb_geom[ctx->sb_index].width
    std::int32_t sb_height;
    const TplSrcStatsWindow* tpl_src_stats;   // the flat array base
    std::int32_t tpl_src_stride;              // aligned16_width
};

// product_coding_loop.c:2895-:2955 get_sb_tpl_inter_stats. The
// CONFIG_ENABLE_TPL=0 stub (product_coding_loop.c:2897-:2900) is dead
// under the pinned default build (EbConfigMacros.h:229-:231 CONFIG=1) -
// the body is the live code.
bool getSbTplInterStats(const TplPcsWindow& ppcs, std::uint32_t sb_origin_x, std::uint32_t sb_origin_y,
                        std::uint8_t* sb_inter_selection, std::uint8_t* sb_max_list0_ref_idx,
                        std::uint8_t* sb_max_list1_ref_idx);

// product_coding_loop.c:2957-:3045 perform_md_reference_pruning. The
// pcs walls thread: ppcs->picture_qp, the tpl window (the
// get_sb_tpl_inter_stats input), me_results + the me offsets.
void performMdReferencePruning(FlCtx* ctx, const l16_rdo::RefPruningCtrls& pruning, const MdMeSbResults* me_results,
                               const TplPcsWindow* tpl_window, std::uint8_t picture_qp);

// The ref_mv_stack window (mode_decision.h CandidateMv this_mv column):
// one pointer per frame_type (0..8), each pointing at the [0..3] this_mv
// array the NEAREST/NEAR walk reads.
struct MdRefMvStack {
    const Mv2* thisMv[9];  // [frame_type] -> the [0..3] array
};

// md_process.h:65-:80 InterCandGroup - the PRED_ME_GROUP ordinal only
// (the isValidUnipredRef input).
constexpr std::uint8_t kPredMeGroup = 5;

// MdPmeCtrls (md_process.h:354-:382, the consumed fields).
struct MdPmeCtrls {
    std::uint8_t enabled;
    DistortionType dist_type;
    int early_check_mv_th_multiplier;
    std::uint8_t full_pel_search_width;
    std::uint8_t full_pel_search_height;
    int pre_fp_pme_to_me_cost_th;
    int pre_fp_pme_to_me_mv_th;
    int post_fp_pme_to_me_cost_th;
    int post_fp_pme_to_me_mv_th;
    std::uint8_t enable_psad;
    std::uint8_t sa_q_weight;
};

// product_coding_loop.c:3050-:3141 build_single_ref_mvp_array.
void buildSingleRefMvpArray(FlCtx* ctx, const PicBuf& input_pic, std::uint8_t base_q_idx,
                            const MdRefMvStack& ref_mv_stack);

// product_coding_loop.c:3150-:3325 pme_search. The walls thread: the qp
// scaling inputs (pme_qp_based_th_scaling enable + static_config.qp),
// mrp_ctrls.pme_ref0_only + pcs->temporal_layer_index, the subpel TREE
// via SubpelTreeFn, the choose_best_av1_mv_pred wall, the l16
// isValidUnipredRef carriers and the av1xd/cm mi windows.
void pmeSearch(FlCtx* ctx, const PicBuf& input_pic, const MdMeSbResults* me_results, const MdPmeCtrls& pme_ctrls,
               const MdSubPelCtrls& subpel_pme_ctrls, std::uint8_t base_q_idx, std::uint8_t qp,
               std::uint8_t pme_qp_th_scaling, std::uint8_t pme_ref0_only, std::uint8_t pcs_temporal_layer_index,
               const l16_rdo::RefPruningCtrls& pruning, const l16_rdo::RefFilteringRes filtering,
               SubpelTreeFn subpel_tree, const MdSubPelCtrls& subpel_me_ctrls, ChooseBestMvPredFn choose_best_mv_pred,
               int mi_row, int mi_col, int cm_mi_rows, int cm_mi_cols);

// md_process.c:767-:791 svt_aom_reset_mode_decision. The tile-group walk
// resets the neighbour arrays; the hbd_md/bypass_encdec writes land on
// the carrier; the pcs-owned [slot][tile] NA arrays travel as the
// per-slot views (the tile dimension is flattened, the A6C carrier
// convention).
struct MdTileGroupInfo {
    std::uint16_t tile_group_tile_start_y;
    std::uint16_t tile_group_tile_end_y;
    std::uint16_t tile_group_tile_start_x;
    std::uint16_t tile_group_tile_end_x;
};
struct MdPcsNa {
    NeighborArrayUnit* mdleaf_partition_na[kNaTotCnt];
    NeighborArrayUnit* md_luma_recon_na[kNaTotCnt];
    NeighborArrayUnit* md_tx_depth_1_luma_recon_na[kNaTotCnt];
    NeighborArrayUnit* md_tx_depth_2_luma_recon_na[kNaTotCnt];
    NeighborArrayUnit* md_cb_recon_na[kNaTotCnt];
    NeighborArrayUnit* md_cr_recon_na[kNaTotCnt];
    NeighborArrayUnit* md_luma_recon_na_16bit[kNaTotCnt];
    NeighborArrayUnit* md_tx_depth_1_luma_recon_na_16bit[kNaTotCnt];
    NeighborArrayUnit* md_tx_depth_2_luma_recon_na_16bit[kNaTotCnt];
    NeighborArrayUnit* md_cb_recon_na_16bit[kNaTotCnt];
    NeighborArrayUnit* md_cr_recon_na_16bit[kNaTotCnt];
    NeighborArrayUnit* md_y_dcs_na[kNaTotCnt];
    NeighborArrayUnit* md_tx_depth_1_luma_dc_sign_level_coeff_na[kNaTotCnt];
    NeighborArrayUnit* md_cb_dc_sign_level_coeff_na[kNaTotCnt];
    NeighborArrayUnit* md_cr_dc_sign_level_coeff_na[kNaTotCnt];
    NeighborArrayUnit* md_txfm_context_array[kNaTotCnt];
};
void resetModeDecision(FlCtx* ctx, const MdTileGroupInfo& tile_group, int tile_cols, std::uint8_t pcs_hbd_md,
                       std::uint8_t pic_bypass_encdec, const MdPcsNa& nas, std::uint32_t segment_index);

// md_process.c:796-:812 svt_aom_mode_decision_configure_sb: the qp
// selection (delta_q_present || r0_delta_qp_md -> sb_qp else base_q_idx),
// me_q_index, the landed av1LambdaAssignMd and the hbd_pack_done clear.
void modeDecisionConfigureSb(FlCtx* ctx, std::uint8_t sb_qp, std::uint8_t me_sb_qp, const LambdaAssignPcs& pcs);

// ---------------------------------------------------------------------------
// The inverse-transform recon chain (full_loop.c:1755-:1789 wrapper +
// inv_transforms.c:3139-:3165 recon8bit + product_coding_loop.c:695-:953).
// ---------------------------------------------------------------------------

// inv_transforms.h:129-:137 av1_get_max_eob (txSize2d is the landed l6
// extern).
int av1GetMaxEob(entropy::TxSize tx_size);

// svt_aom_inv_transform_recon_wrapper (full_loop.c:1755-:1789): the 8-bit
// branch builds the TxfmParamHb and routes through the landed
// invTxfmAddStagingHb (the recon_r != recon_w eob forcing from
// inv_transforms.c:3154-:3159 folded in); the hbd branch routes through
// the landed invTransformReconHb at EB_TEN_BIT.
void invTransformReconWrapper(const std::int32_t* rec_coeff_buffer, std::uint32_t coeff_offset, std::uint8_t* pred_buffer,
                              std::uint32_t pred_offset, std::uint32_t pred_stride, std::uint8_t* rec_buffer,
                              std::uint32_t rec_offset, std::uint32_t rec_stride, bool hbd, entropy::TxSize txsize,
                              entropy::TxType transform_type, std::uint32_t eob, bool lossless);

// pic_operators.h:103-:160 svt_av1_picture_copy_y / _cb / _cr (the
// copyWxh inline wrappers; the 16-bit casts through the byte buffers).
void pictureCopyY(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                  std::uint32_t width, std::uint32_t height, bool hbd);
void pictureCopyCb(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                   std::uint32_t width, std::uint32_t height, bool hbd);
void pictureCopyCr(const PicBuf& src, std::uint32_t src_origin_index, const PicBuf& dst, std::uint32_t dst_origin_index,
                   std::uint32_t width, std::uint32_t height, bool hbd);

// product_coding_loop.c:695-:752 av1_perform_inverse_transform_recon_luma.
void av1PerformInverseTransformReconLuma(FlCtx* ctx, MdCandBf* cand_bf);

// product_coding_loop.c:754-:953 av1_perform_inverse_transform_recon.
void av1PerformInverseTransformRecon(FlCtx* ctx, MdCandBf* cand_bf, const MdGeom& blk_geom);

// ---------------------------------------------------------------------------
// P3-4: the full_loop_core single-DCT path.
// ---------------------------------------------------------------------------

// bindRealFullLoopLeaves: bind the landed l3 forward transform (estimateTransformN2),
// the l16 quantize/inverse-quantize driver (quantizeInvQuantize) and
// invTransformReconWrapper onto ctx->fullLoopLeaves. A null functor in the
// full loop falls back to the same real leaf.
void bindRealFullLoopLeaves(FlCtx* ctx, const void* quantCarrier = nullptr);

// product_coding_loop.c:4059-:4071 get_end_tx_depth (the per-bsize maximum
// tx depth: 2 from 16x16/16x8/... up through 64x64, 1 for 8x8, 0 for 4x4 and
// the 128x* superblocks).
std::uint8_t getEndTxDepth(entropy::BlockSize bsize);

// product_coding_loop.c:6635-:6674 get_start_end_tx_depth. All arms are live:
// txsEnabled == 0 -> 0/0; mds_do_txs == 0 -> cand tx_depth/depth; TXS on ->
// 0 .. MIN(get_end_tx_depth(bsize), the intra/inter class max depth for
// PART_N/N), the in-bounds gate (0 for blocks past aligned_width/height), the
// bypass_tx_th shortcut (0/0) and mimic_only_tx_4x4's force TX_4X4 for 8x8.
void getStartEndTxDepth(FlCtx* ctx, MdCandBf* cand_bf, std::uint8_t* start_tx_depth, std::uint8_t* end_tx_depth);

// product_coding_loop.c:4475-:4503 search_dct_dct_only: true when TXT is off
// (mds_do_txt == 0), when the MDS3 shortcuts force DCT-only (mdStage == 3 and
// useTxShortcutsMds3, or the bypass_tx_th luma-fast-dist shortcut), or when
// the tx size is > 32 / the ext-tx set is DCT-only. Reads ctx->reducedTxSet
// (the frm_hdr.reduced_tx_set carrier), geom.bsize/bwidth/bheight and
// qp_index.
bool searchDctDctOnly(const FlCtx& ctx, const MdCandBf& cand_bf, std::uint8_t tx_depth, std::uint8_t is_inter);

// product_coding_loop.c:5039-:5146 init_tx_cand_bf: seeds the depth-1/2
// candidate buffer from the base candidate (cand + block_has_coeff, and for
// inter the pred/residual block planes).
void initTxCandBf(MdCandBf* cand_bf, FlCtx* ctx, std::uint8_t tx_depth, std::uint8_t is_inter);

// product_coding_loop.c:5148-:5220 update_tx_cand_bf: commits the winning
// depth-1/2 candidate's cand/eob/quant_dc/y_has_coeff, pred, quant and
// rec_coeff luma planes back onto the base candidate buffer.
void updateTxCandBf(MdCandBf* cand_bf, FlCtx* ctx, std::uint8_t best_tx_depth);

// product_coding_loop.c:4027-:4050 tx_search_update_recon_sample_neighbor_array:
// the intra-TXS recon neighbour-array write (the sample write's hbd twin).
// The recon buffer travels as (buf, stride); stride is in buffer elements
// (bytes for 8-bit, uint16 for hbd).
void txSearchUpdateReconSampleNeighborArray(NeighborArrayUnit* na, const std::uint8_t* recon,
                                            std::uint32_t reconStride, std::uint32_t txbOriginX,
                                            std::uint32_t txbOriginY, std::uint32_t inputOriginX,
                                            std::uint32_t inputOriginY, std::uint32_t width,
                                            std::uint32_t height, bool hbd);

// product_coding_loop.c:4073-:4090 tx_initialize_neighbor_arrays: sets the
// recon NA (8-bit / 16-bit) for the intra path from the tx_depth-matched pcs
// array (2/1/0), and the full_loop_luma_dc_sign_level_coeff_na (tx_depth ?
// depth-1 NA : y_dcs NA). The recon NA is set only for intra; the dc-sign NA
// is set unconditionally.
void txInitializeNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, bool is_inter);

// product_coding_loop.c:4095-:4121 tx_update_neighbor_arrays: the intra-TXS
// recon NA write (only for !is_inter) + the dc-sign mode write (the PU-grained
// TOP_AND_LEFT_ONLY write to the tx_depth_1 luma_dc_sign_level_coeff_na,
// regardless of tx_depth).
void txUpdateNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, MdCandBf* cand_bf, bool is_inter);

// product_coding_loop.c:4126-:4210 tx_reset_neighbor_arrays: the intra-TXS
// recon-NA reset copies (topleft mask then top_and_left_only with bwidth*2 /
// MIN(bheight*2, sb_size - org_y)) + the y_dcs PU copy (runs for inter too).
void txResetNeighborArrays(const TxsPcsNas& nas, FlCtx* ctx, bool is_inter, std::uint8_t tx_depth);

// product_coding_loop.c:4214-:4246 copy_txt_data: copies the winning
// tx-type's rec_coeff / quant / recon scratch planes back onto the base
// candidate buffer (the TXT multi-type arm; dead in the DCT-only port).
// The scratch buffers travel as caller-provided arrays (the reference
// allocates them per tx type in the TXT arm; the DCT-only arm never
// reaches the copy).
void copyTxtData(FlCtx* ctx, MdCandBf* cand_bf, std::uint32_t txb_origin_index, std::uint8_t best_tx_type,
                 const PicBuf* txtScratchRecCoeff, const PicBuf* txtScratchQuant,
                 const PicBuf* txtScratchRecon);

// product_coding_loop.c:3960-:4027 av1_intra_luma_prediction: the intra
// sub-TU neighbor-array assembly (top/left/corner, 8-bit / 16-bit) + the
// prediction seam call. The prediction seam (svt_av1_predict_intra_block)
// threads through ctx->intraLumaPredictionFn; the assembled arrays are the
// corner-removed ones (the corner at index 0 is never read by the
// prediction).
void av1IntraLumaPrediction(FlCtx* ctx, MdCandBf* cand_bf);

// product_coding_loop.c:5222-:5371 perform_tx_partitioning: the tx-depth loop
// over [start, end], DCT-only per-TU tx_type_search (TXT gated), the
// prev_depth_coeff_exit_th skip, the per-TU cost break, quadrant_th_sf early
// exit, the tx-size-bits final cost (TX_MODE_SELECT) and the best-depth
// commit. INTER-only rows; the intra sub-TU prediction / TXS dc-sign neighbour
// array arms are gated off by assert.
void performTxPartitioning(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint8_t start_tx_depth,
                           std::uint8_t end_tx_depth, std::uint32_t qindex, std::uint64_t* y_coeff_bits,
                           std::uint64_t y_full_distortion[2][2]);

// product_coding_loop.c:5520-:5845 perform_dct_dct_tx (TXS/TXT off path:
// fixed DCT_DCT at the max tx size, spatial-SSE and TX-domain distortion
// arms, coefficient-bit estimate, transform-type/has-coeff write-back).
void performDctDctTx(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint8_t tx_search_skip_flag,
                     std::uint32_t qindex, std::uint64_t* y_coeff_bits, std::uint64_t y_full_distortion[2][2]);

// product_coding_loop.c:5376-:5517 perform_dct_dct_tx_light_pd1 (the light-PD1
// TX execution: residual -> transform -> quantize -> eob/transform-type
// write-back -> distortion -> coefficient-bits; single TU, depth 0, no
// depth/TU loop). The reference's loc->input_origin_index is the caller's
// input_origin_index; pcs->ppcs->enhanced_pic is the passed input_pic.
// NAMING DEVIATION (named): the brief's prescribed signature
// (uint8_t tx_search_skip_flag) does not match the vendored reference's
// signature, which takes neither a skip flag nor a qindex argument; the
// port follows the reference (citation rule: port 1:1).
void performDctDctTxLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                             std::uint32_t input_origin_index, std::uint64_t* y_coeff_bits,
                             std::uint64_t y_full_distortion[2][2]);

// full_loop.c:2033-:2497 svt_aom_full_loop_uv (COMPONENT_CHROMA arm: Cb then Cr
// residual -> transform -> quantize/inv-quantize -> recon -> distortion ->
// coefficient-bit estimate).
void svtAomFullLoopUv(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                      int component_type, std::uint32_t chroma_qindex,
                      std::uint64_t cb_full_distortion[2][2], std::uint64_t cr_full_distortion[2][2],
                      std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits, bool is_full_loop);

// full_loop.c:1825-:2028 svt_aom_full_loop_chroma_light_pd1 (the light-PD1
// chroma full-loop arm: single-TU residual -> estimate_transform ->
// quantize_inv_quantize -> full-distortion -> distortion shift -> has-coeff
// write-back, then the chroma-only rate-est gate / coefficient-bit estimate).
// The single TU has no depth/TU loop; blk_chroma_origin_index is the residual
// origin (the reference passes 0, the light-PD1 single TU).
void svtAomFullLoopChromaLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                                  std::uint32_t input_cb_origin_in_index,
                                  std::uint32_t blk_chroma_origin_index,
                                  std::uint8_t component_type, std::uint32_t chroma_qindex,
                                  std::uint64_t cb_full_distortion[2][2],
                                  std::uint64_t cr_full_distortion[2][2],
                                  std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits);

// product_coding_loop.c:6772-:6962 full_loop_core (the single-DCT arm: TXS/TXT
// off, no CFL, no chroma detector, no WM/OBMC refinement; the prediction
// callables are ctx->predTable[0/1]).
void fullLoopCore(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:5941-:6260 chroma_complexity_check_pred (the chroma
// detector: sets ctx->chroma_complexity / cfl_complexity from SAD+variance).
// The BlockLocation*'s input_origin_index (luma) folds to the same
// blk_org_x + blk_org_y * y_stride derivation fullLoopCore uses for its
// input_origin_index; the input_cb_origin_in_index rides as the parameter.
// use_var == 1 selects the SAD+variance path (the full_loop_core call site);
// use_var == 0 selects SAD only (the light_pd1 call site).
void chromaComplexityCheckPred(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic,
                               std::uint32_t input_cb_origin_in_index, std::uint8_t use_var);

// product_coding_loop.c:6071-:6260 chroma_complexity_check (the LPD1 chroma
// detector: returns COMPONENT_TYPE, SAD + variance arms; use_var is not a
// parameter - the light_pd1 detector always computes both). The inter arm
// needs a ref_pic pre-resolved in ctx->refPicArr[list][ref] (the same
// scaled-refs convention as the full-loop spans). The BlockLocation's
// input_origin_index (luma) folds to the same blk_org_x + blk_org_y * y_stride
// derivation; input_cb_origin_in_index rides as the parameter.
int chromaComplexityCheckLightPd1(FlCtx* ctx, MdCand* cand, const PicBuf& input_pic,
                                  std::uint32_t input_cb_origin_in_index);

// product_coding_loop.c:2021-:2190 md_nsq_motion_search. The pcs walls
// thread: pa_me_data max_refs/max_l0/max_cand, enable_me_8x8/16x16,
// max_number_of_pus_per_sb (= SQUARE_PU_COUNT, resource_coordination_
// process.c); the ref pic travels pre-resolved (the scaled-ref park).
void mdNsqMotionSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                       std::uint8_t rf, const MdMeSbResults* me_results, std::int16_t* me_mv_x, std::int16_t* me_mv_y,
                       const MdNsqCtrls& nsq_ctrls, std::uint8_t max_refs, std::uint8_t max_l0,
                       std::uint8_t enable_me_8x8, std::uint8_t enable_me_16x16,
                       std::uint8_t max_number_of_pus_per_sb, std::uint8_t max_cand, std::uint8_t base_q_idx);

// product_coding_loop.c:2270-:2457 md_sq_motion_search. The pcs walls
// thread: picture_number - ref_pic_poc dist (the two int64s), the ref
// frame-type gate as ref_is_intra (the EbReferenceObject frame-type wall),
// the TPL mfmv0 triple (the check_temporal_mv_size input) and the pre-
// resolved ref PicBuf.
void mdSqMotionSearch(FlCtx* ctx, const PicBuf& input_pic, const PicBuf& ref_pic, std::uint32_t input_origin_index,
                      std::uint8_t rf, std::int16_t* me_mv_x, std::int16_t* me_mv_y, const MdSqCtrls& sq_ctrls,
                      std::int64_t picture_number, std::int64_t ref_pic_poc, std::uint8_t ref_is_intra,
                      std::uint32_t mfmv0_as_int, std::int16_t mfmv0_x, std::int16_t mfmv0_y, std::uint8_t base_q_idx);

// product_coding_loop.c:1582-:1714 md_stage_0. The pcs walls thread:
// scs->vq_ctrls.sharpness_ctrls.unipred_bias && pcs->ppcs->is_noise_level
// fold into unipred_bias; pcs->ppcs->picture_qp into picture_qp; the
// frm_hdr interpolation_filter into frame_interp_filter.
void mdStage0(FlCtx* ctx, MdCandBf** cand_bf_ptr_array_base, MdCand* fast_candidate_array,
              std::uint32_t fast_cand_count, const PicBuf& input_pic, std::uint32_t input_origin_index,
              std::uint32_t cand_bf_start_index, std::uint32_t max_buffers, std::uint8_t unipred_bias,
              std::uint8_t picture_qp, std::uint32_t frame_interp_filter);

// coding_unit.h:37 MAX_MODE_COST (the A6C constant) re-exported at the
// mdc surface for the test spans.
using pipeline::kMaxModeCost;
using pipeline::kMaxCuCost;

// rd_cost.c:1822-:1867 svt_aom_partition_rate_cost. The ppcs->av1_cm
// mi_rows/mi_cols windows thread as parameters; mi_size_wide is the landed
// l16 table; PARTITION_PLOFFSET = 4 (entropy.h:440).
std::int64_t partitionRateCost(const l16_rdo::MdRateEstimationContext& me, entropy::BlockSize bsize, int mi_row,
                               int mi_col, int cm_mi_rows, int cm_mi_cols, std::uint8_t left_ctx,
                               std::uint8_t above_ctx, l16_rdo::PartitionType p);

// ---------------------------------------------------------------------------
// The md_stage_1/2/3 family (product_coding_loop.c:6964-:7129).
// ---------------------------------------------------------------------------

// definitions.h:856-862 IfsLevel + :864-869 SpatialSseLevel.
enum IfsLevel { IFS_OFF = 0, IFS_MDS0 = 1, IFS_MDS1 = 2, IFS_MDS2 = 3, IFS_MDS3 = 4 };
enum SpatialSseLevel { SSSE_MDS1 = 0, SSSE_MDS2 = 1, SSSE_MDS3 = 2, SSSE_OFF = 3 };

// The svt_av1_is_lossless_segment inputs (the landed l16 twin threads the
// CONFIG + frame-header windows as scalars).
struct MdLosslessSeg {
    std::uint8_t lossless_cfg;    // CONFIG_ENABLE_LOSSLESS (pinned 0)
    const std::uint8_t* lossless; // scs->lossless
    std::uint8_t seg_enabled;     // frm_hdr.segmentation_params.enabled
};

// product_coding_loop.c:6964-:6983 md_stage_1. The full-loop entry
// (full_loop_core, :6772) threads as ctx->fullLoopFn (the A4D wall - the
// TX-search machinery is the named park).
void mdStage1(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:6985-:7018 md_stage_2.
void mdStage2(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, const MdLosslessSeg& lossless,
              std::int8_t segment_id);

// product_coding_loop.c:7047-:7061 md_stage_3_pd0. The
// full_loop_core_pd0 (:5891) entry threads as ctx->fullLoopPd0Fn.
void mdStage3Pd0(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index,
                 std::uint32_t blk_origin_index);

// product_coding_loop.c:7066-:7082 md_stage_3_light_pd1. The
// full_loop_core_light_pd1 (:6473) entry threads as ctx->fullLoopLightPd1Fn.
void mdStage3LightPd1(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:8857-:8998 lpd1_try_mds0_bypass (the light-PD1 MDS0
// synthetic GLOBALMV bypass: injects a synthetic GLOBALMV candidate when the
// block is a global-motion-only case, skips the MDS0 fast loop entirely). The
// reference signature is (pcs, ctx, input_pic, loc, cand_bf_ptr_array_base,
// fast_cand_array, fast_candidate_total_count); the port flattens loc to
// input_origin_index (the A4C fold) and takes the carrier directly (the same
// pattern as the other lpd1 spans). The neighbor-scan inter_mode_ctx
// computation is NOT threaded (no xd/cm in the lpd1 full loop - the carrier
// rides on interModeCtx); is_inter_ctx is read as-is (stale at bypass time,
// same as the reference).
bool lpd1TryMds0Bypass(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t* fast_candidate_total_count);

// product_coding_loop.c:6260-:6341 lpd1_should_perform_tx (the lpd1 perform_tx
// decision: the skip-vs-TX gate for the light-PD1 TX path; the reference passes
// cand == cand_bf->cand, so the lean port passes only cand_bf).
bool lpd1ShouldPerformTx(FlCtx* ctx, MdCandBf* cand_bf);

// product_coding_loop.c:6348-:6373 lpd1_blk_skip_luma_rd (the luma-cost-vs-SKIP
// decision: commits to SKIP when skip wins by lpd1_blk_skip_luma_rd_pct; the
// reference passes y_dist == y_full_distortion[DIST_SSD]).
bool lpd1BlkSkipLumaRd(FlCtx* ctx, MdCandBf* cand_bf, std::uint64_t y_coeff_bits, std::uint64_t* y_dist);

// product_coding_loop.c:6385-:6468 lpd1_chroma_energy_skip (the chroma-energy-
// skip decision: per-plane absolute chroma-residual SAD gate; the outcome is
// encoded in *chroma_component; returns true when the caller should return
// immediately (full block SKIP committed)).
bool lpd1ChromaEnergySkip(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t cb_origin_in_index,
                          std::uint8_t* chroma_component, std::uint64_t* cb_dist, std::uint64_t* cr_dist,
                          std::uint64_t* cb_coeff_bits, std::uint64_t* cr_coeff_bits);

// product_coding_loop.c:6473-:6632 full_loop_core_light_pd1 (the light-PD1 full
// loop). The three lpd1 TX-skip decision spans above are real 1:1 ports wired
// here; the TX execution (perform_dct_dct_tx_light_pd1 :5376-:5517) is a real
// port (performDctDctTxLightPd1) wired through the test seam when set
// (ctx->fullLoopLightPd1TxFn), else the real call. The
// !perform_chroma chroma_complexity_check (:6071-:6260) and the chroma execution
// (svt_aom_full_loop_chroma_light_pd1 :2033-:2497) thread through named walls
// (not landed). The hbd luma-compensation arm and the pred / fullCost / skip-arm
// pieces are real. The test seam (ctx->fullLoopLightPd1Fn) is honored when set.
void fullLoopCoreLightPd1(FlCtx* ctx, MdCandBf* cand_bf, const PicBuf& input_pic, std::uint32_t input_origin_index);

// product_coding_loop.c:7084-:7129 md_stage_3.
void mdStage3(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_origin_index, std::uint32_t cand_total_cnt,
              const MdLosslessSeg& lossless, std::int8_t segment_id);

// product_coding_loop.c:7020-:7045 update_intra_chroma_mode.
void updateIntraChromaMode(FlCtx* ctx, MdCandBf* cand_bf);

// ---------------------------------------------------------------------------
// The uv-mode search spans (product_coding_loop.c:7248-:7734).
// ---------------------------------------------------------------------------

// product_coding_loop.c:7248-:7430 search_best_mds3_uv_mode. The injected
// candidates live at ctx->fast_cand_array[ppcs->max_can_count + i]; the
// full-loop buffers at ctx->cand_bf_ptr_array[ctx->max_nics + i].
void searchBestMds3UvMode(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                          std::uint32_t input_cr_origin_in_index, std::uint32_t cu_chroma_origin_index,
                          std::uint32_t full_cand_count, const MdLosslessSeg& lossless);

// product_coding_loop.c:7466-:7734 search_best_independent_uv_mode. The fast
// loop + sort + nfl-count + DC-injection + full loop + best-mode selection.
void searchBestIndependentUvMode(FlCtx* ctx, const PicBuf& input_pic, std::uint32_t input_cb_origin_in_index,
                                 std::uint32_t input_cr_origin_in_index, std::uint32_t cu_chroma_origin_index,
                                 const MdLosslessSeg& lossless);

// ---------------------------------------------------------------------------
// The move_blk_data pair (product_coding_loop.c:7131-:7236).
// ---------------------------------------------------------------------------

// definitions.h:378 MAX_PALETTE_SQUARE.
constexpr std::uint32_t kMaxPaletteSquare = 64 * 64;
constexpr std::uint32_t kPaletteMaxSize = 8;  // definitions.h:380 PALETTE_MAX_SIZE
constexpr std::uint32_t kPmiColorCount = 3 * kPaletteMaxSize;  // pmi.palette_colors

// The BlkStruct window (coding_unit.h:159-:223): the scalars the two move
// helpers read/write + the byte windows for the blind-copied composites
// (block_mi, av1xd) and the six recon pointers the redund tail copies.
struct BlkMove {
    std::uint8_t segment_id;
    std::uint8_t palette_mem;       // blk_ptr->palette_mem (the alloc gate)
    std::uint8_t palette_size[2];
    std::uint16_t* palette_colors;  // palette_info->pmi.palette_colors (uint16[3*PALETTE_MAX_SIZE])
    std::uint8_t* palette_idx_map;  // palette_info->color_idx_map
    std::uint16_t eob_y[kMaxTxbCount];
    std::uint16_t eob_u[kMaxTxbCountUv];
    std::uint16_t eob_v[kMaxTxbCountUv];
    std::uint8_t tx_type[kMaxTxbCount];   // TxType
    std::uint8_t tx_type_uv;
    std::uint8_t quant_dc_y[kMaxTxbCount];
    std::uint8_t quant_dc_u[kMaxTxbCountUv];
    std::uint8_t quant_dc_v[kMaxTxbCountUv];
    std::uint16_t y_has_coeff;
    std::uint8_t u_has_coeff;
    std::uint8_t v_has_coeff;
    std::uint32_t overlappable_neighbors;
    std::uint8_t block_has_coeff;
    std::uint8_t qindex;
    std::int16_t inter_mode_ctx;
    std::uint16_t mds_idx;
    std::uint8_t drl_index;
    std::int8_t drl_ctx[2];
    std::int8_t drl_ctx_near[2];
    std::uint32_t predmv_as_int[2];   // predmv[0/1].as_int
    std::uint16_t cnt_nz_coeff;
    std::uint64_t full_dist;
    std::uint64_t cost;
    motion::amvp::WarpedMotionParams wm0;   // wm_params_l0
    motion::amvp::WarpedMotionParams wm1;   // wm_params_l1
    // The blind memcpy windows: block_mi (redund) and MacroBlockD.
    std::uint8_t* block_mi_bytes;
    std::uint32_t block_mi_size;
    std::uint8_t* av1xd_bytes;   // moveBlkData reads the SOURCE bytes through
                                 // this window; moveBlkDataRedund copies
                                 // dst<-src through the two windows.
    std::uint32_t av1xd_size;
    std::uint8_t* neigh_left_recon[3];
    std::uint8_t* neigh_top_recon[3];
    std::uint16_t* neigh_left_recon_16bit[3];
    std::uint16_t* neigh_top_recon_16bit[3];
    // The update_redundant windows: the recon_tmp pic + the coeff_tmp
    // int32 arrays (the reference's int32 casts of the byte buffers).
    PicBuf reconTmp;
    std::int32_t* coeffY;
    std::int32_t* coeffU;
    std::int32_t* coeffV;
};

// The EcBlkStruct window (coding_unit.h) - svt_aom_move_blk_data's dst.
struct EcBlkMove {
    std::uint16_t eob_y[kMaxTxbCount];
    std::uint16_t eob_u[kMaxTxbCountUv];
    std::uint16_t eob_v[kMaxTxbCountUv];
    std::uint8_t tx_type[kMaxTxbCount];
    std::uint8_t tx_type_uv;
    std::uint8_t palette_size[2];
    std::uint16_t* palette_colors;
    std::uint8_t* palette_idx_map;
    std::uint32_t overlappable_neighbors;
    std::uint8_t qindex;
    std::int16_t inter_mode_ctx;
    std::uint16_t mds_idx;
    std::uint8_t drl_index;
    std::int8_t drl_ctx[2];
    std::int8_t drl_ctx_near[2];
    std::uint32_t predmv_as_int[2];
    // The null-guarded MacroBlockD copy.
    std::uint8_t* av1xd;
    std::uint32_t av1xd_size;
};

// product_coding_loop.c:7131-:7172 svt_aom_move_blk_data. The pcs->ppcs->
// palette_level and the CONFIG_ENABLE_PALETTE thread as palette_level /
// palette_cfg (the EMC1 runtime-parameter convention; the pinned build's
// CONFIG_ENABLE_PALETTE = 0 selects the always-false arm).
void moveBlkData(FlCtx* ctx, const BlkMove& src, EcBlkMove* dst, std::uint8_t palette_cfg,
                 std::uint8_t palette_level);

// product_coding_loop.c:7174-:7236 move_blk_data_redund.
void moveBlkDataRedund(FlCtx* ctx, const BlkMove& src, BlkMove* dst, std::uint8_t palette_cfg,
                       std::uint8_t palette_level);

// ---------------------------------------------------------------------------
// The recon-copy trio (product_coding_loop.c:8375-:8853).
// ---------------------------------------------------------------------------

// product_coding_loop.c:8375-:8598 copy_recon_md. The blk_ptr window
// (the six recon pointers + the 16-bit twins) travels as BlkMove; the
// svt_aom_get_recon_pic walls thread as bypass_recon_pic/recon_tmp on the
// carrier.
void copyReconMd(FlCtx* ctx, MdCandBf* cand_bf, BlkMove* blk);

// product_coding_loop.c:8602-:8748 copy_recon_light_pd1. The
// ctx->recon_neigh_y/cb/cr + the 16-bit NAs travel on the carrier; the
// bypass arm's ref-pic/recon-pic wall pre-resolves into bypass_recon_pic.
void copyReconLightPd1(FlCtx* ctx, MdCandBf* cand_bf);

// product_coding_loop.c:8753-:8853 convert_md_recon_16bit_to_8bit. The
// two svt_aom_get_recon_pic / recon_tmp walls thread as the two PicBufs
// (the 8-bit pic carries the bit-inc planes).
void convertMdRecon16bitTo8bit(FlCtx* ctx, const PicBuf& recon_8bit, const PicBuf& recon_16bit);

// ---------------------------------------------------------------------------
// The post_mds0/1/2_nic_pruning trio (product_coding_loop.c:7734-:7938).
// ---------------------------------------------------------------------------

// NicPruningCtrls (md_process.h:459-:514). The bool travels as uint8 (the
// A6C carrier convention).
struct NicPruningCtrls {
    std::uint64_t mds1_class_th;
    std::uint8_t mds1_band_cnt;
    std::uint64_t mds2_class_th;
    std::uint8_t mds2_band_cnt;
    std::uint64_t mds3_class_th;
    std::uint8_t i_mds3_class_th_mult;
    std::uint8_t mds3_band_cnt;
    std::uint64_t mds1_cand_base_th_intra;
    std::uint64_t mds1_cand_base_th_inter;
    std::uint16_t mds1_cand_th_rank_factor;
    std::uint64_t mds2_cand_base_th;
    std::uint16_t mds2_cand_th_rank_factor;
    std::uint16_t mds2_relative_dev_th;
    std::uint64_t mds3_cand_base_th;
    std::uint8_t enable_skipping_mds1;
    std::uint8_t merge_inter_cands_mult;
};

// The pruning-walk window (the ModeDecisionContext counts + the pcs slice
// gate; the pcs->scs->qp_based_th_scaling_ctrls.
// nic_pruning_qp_based_th_scaling enable + static_config.qp thread as
// qp_scaling_enable/qp).
struct NicPruneCtx {
    std::uint8_t slice_type_is_i;                     // pcs->slice_type == I_SLICE
    std::uint8_t qp_scaling_enable;                   // the qp-fold enable
    std::uint32_t qp;                                 // scs->static_config.qp
    std::uint32_t md_stage_0_count[kCandClassTotal];
    std::uint32_t md_stage_1_count[kCandClassTotal];
    std::uint32_t md_stage_2_count[kCandClassTotal];
    std::uint32_t md_stage_3_count[kCandClassTotal];
    std::uint32_t md_stage_1_total_count;             // +=
    std::uint32_t md_stage_2_total_count;
    std::uint32_t md_stage_3_total_count;
    std::uint32_t* cand_buff_indices[kCandClassTotal]; // ctx->cand_buff_indices[class]
    std::uint8_t perform_mds1;                        // ctx->perform_mds1
    std::uint8_t mds0_best_idx;                       // ctx->mds0_best_idx
    std::uint8_t mds1_best_idx;                       // ctx->mds1_best_idx
    std::uint8_t mds1_best_class_it;                  // ctx->mds1_best_class_it
    MdCandBf** cand_bf_ptr_array;
};

// product_coding_loop.c:7734-:7798 post_mds0_nic_pruning.
void postMds0NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost);

// product_coding_loop.c:7800-:7876 post_mds1_nic_pruning.
void postMds1NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost);

// product_coding_loop.c:7878-:7938 post_mds2_nic_pruning.
void postMds2NicPruning(NicPruneCtx* ctx, const NicPruningCtrls& ctrl, std::uint64_t best_md_stage_cost);

// ---------------------------------------------------------------------------
// The update_skip_nsq family (product_coding_loop.c:9632-:10024 +
// get_skip_processing_nsq_block :10279-:10295).
// ---------------------------------------------------------------------------

// definitions.h:247-252 SqWeightOffsets.
constexpr std::int32_t kConservativeOffset0 = 5;
constexpr std::int32_t kAggressiveOffset1 = -10;

// The pc_tree block_data window the skip family reads (coding_unit.h
// BlkStruct, the consumed fields).
struct NsqSqBlk {
    l16_rdo::PredictionMode mode;   // block_mi.mode
    std::uint64_t cost;
    std::uint64_t full_dist;
    std::uint64_t total_rate;
    std::uint16_t cnt_nz_coeff;     // cnt_nz_coeff
    std::uint8_t blockHasCoeff;     // block_has_coeff
};

// The PC_TREE window (md_process.h) for the skip family: the tested-blk
// flags + the per-shape block windows the walks read. PART_HB's first
// block is [PART_H][1] (the reference's shape indexing), PART_VB's [V][1].
struct NsqTree {
    entropy::BlockSize bsize;
    int mi_row;
    int mi_col;
    l16_rdo::PartitionType partition;      // the tested parent partition
    std::uint8_t left_part_ctx;            // PartitionContextType
    std::uint8_t above_part_ctx;
    bool testedN0;
    bool testedH0;
    bool testedH1;
    bool testedV0;
    bool testedV1;
    bool testedHA0;
    bool testedHB1;
    NsqSqBlk n0, h0, h1, v0, v1, ha0, hb1;
};

// NsqSearchCtrls (md_process.h:546-:584, the consumed fields).
struct NsqCtrls {
    std::uint8_t enabled;
    std::uint32_t sq_weight;
    std::uint32_t hv_weight;
    std::uint32_t max_part0_to_part1_dev;
    std::uint32_t nsq_split_cost_th;
    std::uint32_t lower_depth_split_cost_th;
    std::uint32_t H_vs_V_split_rate_th;
    std::uint32_t non_HV_split_rate_th;
    std::uint32_t rate_th_offset_lte16;
    std::uint32_t component_multiple_th;
    std::uint8_t sub_depth_block_lvl;
};

// NsqPsqTxsCtrls (md_process.h:420-:427).
struct NsqPsqTxsCtrls {
    std::uint8_t enabled;
    std::uint32_t hv_to_sq_th;
    std::uint32_t h_to_v_th;
};

// The ModeDecisionContext window the skip family reads (the SVT_EFFECTIVE
// folds land as their input bits; rec_dist_per_quadrant is the ctx-owned
// array calc_scr_to_recon_dist_per_quadrant writes).
struct NsqSkipCtx {
    pipeline::Part shape;                        // ctx->shape
    std::uint32_t sq_size;                       // blk_geom->sq_size
    std::uint8_t encoder_bit_depth_gt_8;         // SVT_EFFECTIVE_BIT_DEPTH > EB_EIGHT_BIT
    std::uint8_t bypass_encdec;
    std::uint8_t pd_pass;                        // PD_PASS_1 = 1
    std::uint8_t hbd_md;                         // SVT_EFFECTIVE_HBD_MD
    std::uint32_t full_sb_lambda_md[2];          // [EB_8_BIT_MD / EB_10_BIT_MD]
    std::uint32_t full_lambda_md[2];
    std::uint64_t rec_dist_per_quadrant[4];
    std::uint16_t min_nz_h;                      // (uint16)~0 = sentinel off
    std::uint16_t min_nz_v;
};

// product_coding_loop.c:9632-:9769 update_skip_nsq_based_on_split_rate.
// The svt_aom_do_md_recon result (full_loop.c:2544, the ppcs wall) threads
// as do_md_recon; the partition rate lookups run through the S1
// partitionRateCost (the MdRateEstimationContext window travels on the
// me carrier here instead of the ctx's).
bool updateSkipNsqBasedOnSplitRate(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls, bool split_flag,
                                   bool do_md_recon, int cm_mi_rows, int cm_mi_cols,
                                   const l16_rdo::MdRateEstimationContext& me);

// product_coding_loop.c:9771-:9895 update_skip_nsq_based_on_sq_recon_dist.
bool updateSkipNsqBasedOnSqReconDist(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls);

// product_coding_loop.c:9909-:9986 update_skip_nsq_shapes.
bool updateSkipNsqShapes(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls);

// product_coding_loop.c:9988-:10024 update_skip_nsq_based_on_sq_txs.
bool updateSkipNsqBasedOnSqTxs(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqPsqTxsCtrls& txs);

// product_coding_loop.c:10279-:10295 get_skip_processing_nsq_block.
bool getSkipProcessingNsqBlock(const NsqSkipCtx& ctx, const NsqTree& tree, const NsqCtrls& ctrls,
                               const NsqPsqTxsCtrls& txs, bool split_flag, bool do_md_recon, int cm_mi_rows,
                               int cm_mi_cols, const l16_rdo::MdRateEstimationContext& me);

// ---------------------------------------------------------------------------
// The block-init / neighbour-NA select / redundant / skip-cond family
// (product_coding_loop.c:10112-:10349).
// ---------------------------------------------------------------------------

// SkipSubDepthCtrls (md_process.h:823-:833).
struct SkipSubDepthCtrls {
    std::uint8_t enabled;
    std::uint8_t max_size;
    int quad_deviation_th;
    std::uint8_t coeff_perc;
};

// product_coding_loop.c:10112-:10115 update_neighbour_arrays_pd0.
void updateNeighbourArraysPd0(FlCtx* ctx, const pipeline::MdPcs& pcs);

// product_coding_loop.c:10120-:10145 update_neighbour_arrays. The
// three-arm select (save-both / !hbd / hbd) over the [slot] pcs arrays
// (the tile dimension flattened on the carrier, the A6C convention).
void updateNeighbourArrays(FlCtx* ctx, const pipeline::MdPcs& pcs);

// P3-9c: product_coding_loop.c:10652-:10699 svt_aom_init_sb_data. The
// pd_pass / skip_intra / lpd1_level ladder over the landed
// updateNeighbourArrays(Pd0) walls; the pad_hbd_pictures arm is parked
// (hbd surface is P4-10; the 8-bit fold never pads).
void initSbData(FlCtx* ctx, const pipeline::MdPcs& pcs);

// product_coding_loop.c:10158-:10187 init_block_data. The palette alloc
// (md_rtime_alloc_palette_info :10147-:10152) is the caller-owned bind
// behind the palette_mem gate (the A6C EB_MALLOC deviation): the two
// buffers arrive pre-allocated; the gate binds them once.
void initBlockData(FlCtx* ctx, BlkMove* blk, int mi_row, int mi_col, pipeline::Part shape, std::uint32_t blk_idx_mds,
                   std::uint8_t palette_cfg, std::uint8_t palette_level, std::uint16_t* palette_colors_buf,
                   std::uint8_t* palette_idx_map_buf);

// product_coding_loop.c:10193-:10277 update_redundant. The match tree is
// the NsqTree window; the recon_tmp/coeff_tmp windows travel on BlkMove.
bool updateRedundant(FlCtx* ctx, const NsqTree& tree, const BlkMove& src, BlkMove* dst, unsigned nsi,
                     std::uint8_t palette_cfg, std::uint8_t palette_level);

// product_coding_loop.c:10297-:10325 eval_sub_depth_skip_cond1. The
// sq_size + rec_dist_per_quadrant window travels on NsqSkipCtx.
bool evalSubDepthSkipCond1(const NsqSkipCtx& ctx, const NsqTree& tree, const SkipSubDepthCtrls& ctrls);

// product_coding_loop.c:10328-:10349 faster_md_settings_nsq. The
// ppcs->gm_ctrls pair + the ctx writes (params_status/global_mv_injection)
// thread as scalars/outs; the NsqSearchCtrls folds run in place.
void fasterMdSettingsNsq(FlCtx* ctx, const NsqTree& tree, NsqCtrls& ctrls, bool is_child, std::uint8_t gm_enabled,
                         std::uint8_t inj_psq_glb, std::uint8_t* params_status, std::uint8_t* gm_injection);

// product_coding_loop.c:9229-:9260 get_enable_use_best_me: the RA-frame
// best-me-references gate (the determine_best_references call site at :9300).
// The 2-arm (use_best_references == 2) threads get_sb_tpl_inter_stats through
// the caller-provided tplSeam (the RA warp stats callbacks); a null seam is the
// default-false. The 1-arm (use_best_references == 1) is self-contained: the
// b64_idx read over ppcs->me_8x8_distortion with the > 45000 gate.
// product_coding_loop.c:2895-:2955 is already landed as getSbTplInterStats.
using TplInterStatsFn = bool (*)(const FlCtx& ctx, std::uint8_t* sb_inter_selection,
                                std::uint8_t* sb_max_list0_ref_idx,
                                std::uint8_t* sb_max_list1_ref_idx);
bool getEnableUseBestMe(const FlCtx& ctx, TplInterStatsFn tpl_stats_fn);

// ---------------------------------------------------------------------------
// P3-10: the md_encode_block family (product_coding_loop.c:8261-:9632).
// The three spans are 1:1 ports; the heavy walls they call thread through
// the EncodeBlockWalls table. The stage functions / inverse recon / recon-copy
// / move_blk_data walls are the landed A4 functions (called directly).
// ---------------------------------------------------------------------------

// product_coding_loop.c:1356-:1377 sort_fast_cost_based_candidates:
// bubble-sort the [start, start + count) candidate-buffer indices by fast_cost
// (ascending). The caller keeps the original index values in cand_buff_indices.
void sortFastCostBasedCandidates(FlCtx* ctx, std::uint32_t start_idx, std::uint32_t count, std::uint32_t* cand_buff_indices);

// product_coding_loop.c:1379-:1393 sort_full_cost_based_candidates.
void sortFullCostBasedCandidates(FlCtx* ctx, std::uint32_t num_of_cand_to_sort, std::uint32_t* cand_buff_indices);

// product_coding_loop.c:1395-:1407 construct_best_sorted_arrays_md_stage_3.
void constructBestSortedArraysMdStage3(FlCtx* ctx, std::uint32_t* best_candidate_index_array);

// product_coding_loop.c:1413-:1446 perform_ind_uv_search_last_mds: the
// intra-count / cost-deviation gate for the last-MD-stage independent-uv search.
bool performIndUvSearchLastMds(FlCtx* ctx, MdCandBf** buffer_ptr_array, std::uint32_t* best_cand_idx_array);

// product_coding_loop.c:9099-:9227 non_normative_txs (the non-conformant
// 2x2 half-Tx path): the h_part/v_part loops over tx_depth_to_tx_size[0][bsize]
// (single TU), each part calling estimateTransformFn + quantizeInvQuantizeFn,
// updating min_nz_h / min_nz_v and advancing txb_1d_offset. Reuses the
// full-loop leaf seams (estimate_transform / quantize_inv_quantize); the wall
// (walls.nonNormativeTxs) stays an opt-in test seam. The block_has_coeff == 0
// gate is a no-op. The 8/10-bit bit_depth fold follows the reference's
// SVT_EFFECTIVE_HBD_MD(ctx->hbd_md) ? EB_TEN_BIT : EB_EIGHT_BIT.
void nonNormativeTxs(FlCtx* ctx, const MdCandBf* cand_bf);

// product_coding_loop.c:8163-:8175 compute_lpd0_cost_from_variance: the
// variance -> RD-cost fold (the VLPD0/allintra path's cost). Pure: reads the
// carrier (geom + mdRateEstCtx + full_sb_lambda_md).
std::uint64_t computeLpd0CostFromVariance(FlCtx* ctx, std::uint32_t variance);

// product_coding_loop.c:8107-:8158 compute_lpd0_cost_allintra: the QP-adaptive
// absolute-variance + sub-block spread bias fold, normalized by block area.
// Reads the variance window (sbVar / sbIndex / staticConfigQp / lpd0QpBasedThScaling).
std::uint32_t computeLpd0CostAllintra(FlCtx* ctx);

// product_coding_loop.c:8183-:8256 compute_lpd0_cost_inter: the per-candidate
// ME-variance fold over the current SB's me_results (the zero-MV LAST fallback
// when no candidate is found). The scaling no-op (width-match arm) is the
// pinned build's behavior.
void computeLpd0CostInter(FlCtx* ctx, const PicBuf& input_pic);

// product_coding_loop.c:8261-:8372 md_encode_block_pd0. The blk_ptr / cand_bf_ptr_array / fast_cand_array / max_nics /
// pd0_mds0_best_cost / lpd1 detector gates travel on the carrier (ctx->blk_ptr etc.).
void mdEncodeBlockPd0(FlCtx* ctx, const EncodeBlockWalls& walls, const PicBuf& input_pic);

// product_coding_loop.c:8945-:9099 md_encode_block_light_pd1.
void mdEncodeBlockLightPd1(FlCtx* ctx, const EncodeBlockWalls& walls, const PicBuf& input_pic);

// product_coding_loop.c:9262-:9632 md_encode_block. blk_avail_sqi / parent_tested_n0 / mds->split_flag are
// the pc_tree/mds reads the span performs (the generate_md_stage_0_cand wall carries the rest).
void mdEncodeBlock(FlCtx* ctx, const EncodeBlockWalls& walls, const EncodeBlockMds* mds, const PicBuf& input_pic,
                   std::uint8_t blk_avail_sqi, std::uint8_t parent_tested_n0, const FullMdEnv& full_md_env,
                   FullMdBlk* full_md_out, const MdLosslessSeg& lossless, std::int8_t segment_id);

}  // namespace mdc
}  // namespace pipeline
