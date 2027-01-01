// l6_pipeline::cl - the coding-loop drivers (A6, A6R): the coding_loop.c
// walk helpers (av1_encode_loop, av1_encode_generate_recon,
// perform_intra_coding_loop, perform_inter_coding_loop, update_b,
// encode_b, svt_aom_encode_sb), the block-structure predicates
// (block_structures.h/.c) and the prediction-structure arithmetic
// (pred_structure.c). The struct-free carrier convention (PO1/SRC1/A6C/
// A6P/A4C): every wall the ported spans consume travels as a carrier
// struct with the reference field names; the bodies are verbatim.
//
// PARKED (named, not faked):
//   svt_aom_estimate_transform (transforms.c:3428-:3502) +
//     av1_estimate_transform_default (:3174-:3427) - the A1 fwd-txfm
//     dispatch surface (A1's file); threads as the EstimateTransformFn
//     callable.
//   svt_aom_quantize_inv_quantize (full_loop.c:1519-:1753) - the A4
//     quantize/rdoq/shave dispatcher surface; threads as the
//     QuantizeInvQuantizeFn callable.
//   svt_av1_predict_intra_block (enc_intra_prediction.c:436+) - the A2
//     prediction wall; threads as the PredictIntraBlockFn callable.
//   svt_aom_inter_prediction (enc_inter_prediction.c:3211+) - the A3
//     inter-prediction wall; threads as the InterPredictionFn callable.
//   svt_aom_update_mi_map_enc_dec (coding_loop.c:720) - the AMVP1
//     mi-map quartet wall (update_mi_map_enc_dec / copy_mi_map_grid_c /
//     get_mbmi / update_mi_map); the ported span reports the gate.
//   svt_aom_update_stats (md_rate_estimation.c:823-:1041) + svt_aom_
//     update_part_stats (:1043+) + svt_aom_tx_size_bits (rd_cost.c:1749+)
//     - the RE1-named BlkStruct/pcs walls; the update_se walk threads
//     them as callables.
//   ec_rtime_alloc_palette_info (coding_loop.c:34-:49) - the EB_ALLOC
//     wall; the ported form returns the would-be allocation state.
//   move_blk_data_redund (product_coding_loop.c:7174-:7236) - the A4
//     MD-buffer twin (A4C's file), not the EC walk's callee.
#pragma once

#include <cstdint>
#include <cstddef>

#include <entropy.h>
#include <coding_loop_helpers.h>
#include <pd_helpers.h>
#include <md_core.h>
#include <utility.h>  // the l14 BlockGeom (get_blk_geom_mds's table row)

namespace pipeline {
namespace cl {

// The MvReferenceFrame ordinals (definitions.h:1358-:1375) live on the
// pd_helpers surface (the PD-series); the CL spans reuse them - same
// library, sibling namespace, no duplication.
using pd::kIntraFrame;
using pd::kBwdrefFrame;
using pd::kPredRandomAccess;
// the partition-context lookup pair + the Mv alias re-exported at the cl
// surface for the update_se walk and the test spans.
using pipeline::partitionContextLookupAbove;
using pipeline::partitionContextLookupLeft;
using pipeline::Mv2;

// ---------------------------------------------------------------------------
// block_structures.h / block_structures.c
// ---------------------------------------------------------------------------

// block_structures.h:24-25.
constexpr std::int32_t kMaxTileWidth = 4096;          // Max Tile width in pixels
constexpr std::int32_t kMaxTileArea = 4096 * 2304;    // Maximum tile area in pixels

// EbConfigMacros.h:186-:188/:213-:215 - the pinned build (neither
// RTC_BUILD nor MINIMAL_BUILD) folds both gates live; the predicates
// carry the values as constexpr so the ported bodies stay verbatim.
constexpr int kEnableInterCompound = 1;  // CONFIG_ENABLE_INTER_COMPOUND
constexpr int kEnableIntraBc = 1;        // CONFIG_ENABLE_INTRA_BC

// block_structures.h:27-34, verbatim field set.
struct TileInfo {
    std::int32_t mi_row_start;
    std::int32_t mi_row_end;
    std::int32_t mi_col_start;
    std::int32_t mi_col_end;
    std::int32_t tg_horz_boundary;
    std::int32_t tile_row;
    std::int32_t tile_col;
    std::int32_t tile_rs_index;  // tile index in raster order
};

// av1_structs.h:287-:337 TilesInfo, the consumed window (the two setters
// read tile_cols/tile_rows + the start-mi arrays). The arrays are
// caller-owned flats sized [MAX_TILE_COLS + 1] / [MAX_TILE_ROWS + 1]
// (the EbPictureBufferDescriptor/PCS allocation-wall convention).
struct TilesInfo {
    std::uint8_t tile_cols;
    std::uint8_t tile_rows;
    const std::uint16_t* tile_col_start_mi;
    const std::uint16_t* tile_row_start_mi;
};

// block_structures.h:36-95 BlockModeInfo, the consumed window (the CL
// walk's fields; the AMVP1 l5 carrier holds the amvp spans' slice).
// mode is the l16 PredictionMode - the full intra+inter surface the CL
// walk reads (NEWMV/NEW_NEWMV at update_b; the intra ordinals are the
// l7 subset's).
struct BlockModeInfo {
    l16_rdo::PredictionMode mode;
    entropy::UvPredictionMode uv_mode;  // Only for INTRA blocks
    std::int32_t mv[2][2];              // block_mi.mv[idx].x/.y (the packed
                                        // as_int halves live on the callers
                                        // that need them)
    std::int32_t ref_frame[2];
    std::uint32_t interp_filters;
    std::uint8_t motion_mode;
    std::uint8_t interintra_mode;
    std::int8_t interintra_wedge_index;
    std::int8_t angle_delta[2];  // PLANE_TYPES (rate_est.h:141 = 2, the
                                 // macro shadows the enum; see the A6C
                                 // header note)
    std::uint8_t filter_intra_mode;
    std::uint8_t cfl_alpha_signs;
    std::uint8_t cfl_alpha_idx;
    std::uint8_t tx_depth;
    unsigned is_interintra_used : 1;
    unsigned use_wedge_interintra : 1;
    unsigned comp_group_idx : 1;
    unsigned compound_idx : 1;
    unsigned skip : 1;
    unsigned skip_mode : 1;
    unsigned use_intrabc : 1;
    // P2-12b: the compound block's interinter_comp fields (block_structures.h
    // InterInterCompoundData: type/wedge_index/wedge_sign/mask_type). Additive;
    // single-ref cells keep the zero defaults.
    std::uint8_t interinter_type;
    std::uint8_t wedge_index;
    std::uint8_t wedge_sign;
    std::uint8_t mask_type;
};

// block_structures.h:97-104 MbModeInfo.
struct MbModeInfo {
    BlockModeInfo block_mi;
    entropy::BlockSize bsize;
    entropy::PartitionType partition;
    std::uint8_t segment_id;
    std::int8_t cdef_strength;
};

// block_structures.h:106-:111 has_second_ref.
int hasSecondRef(const BlockModeInfo* block_mi);

// block_structures.h:113-:116 has_uni_comp_refs.
int hasUniCompRefs(const BlockModeInfo* block_mi);

// block_structures.h:118-:122 is_intrabc_block.
int isIntrabcBlock(const BlockModeInfo* block_mi);

// block_structures.h:124-:126 is_inter_block.
int isInterBlock(const BlockModeInfo* block_mi);

// block_structures.h:131-:135 tile_log2.
std::int32_t tileLog2(std::int32_t blk_size, std::int32_t target);

// block_structures.c:14-:23 svt_av1_tile_set_row.
void tileSetRow(TileInfo* tile, TilesInfo* tiles_info, std::int32_t mi_rows, int row);

// block_structures.c:25-:32 svt_av1_tile_set_col.
void tileSetCol(TileInfo* tile, const TilesInfo* tiles_info, std::int32_t mi_cols, int col);

// ---------------------------------------------------------------------------
// pred_structure.h / pred_structure.c
// ---------------------------------------------------------------------------

// EbSvtAv1Enc.h:134 PredStructure (ALL_INTRA = 0, LOW_DELAY = 1,
// RANDOM_ACCESS = 2, PRED_TOTAL_COUNT = 3, PRED_INVALID = 0xFF); the
// pd::kPred* constants carry the ordinals (the pd_helpers PD-series).
// pred_structure.h:27-30, verbatim.
struct PredictionStructureEntry {
    std::uint32_t temporal_layer_index;
    std::uint32_t decode_order;
};

// pred_structure.c:21 PRED_STRUCT_INDEX.
std::uint32_t predStructIndex(std::uint32_t hierarchical_levels, std::uint32_t pred_type);

// definitions.h:2030 MAX_TEMPORAL_LAYERS; PRED_TOTAL_COUNT = 3.
constexpr std::uint32_t kMaxTemporalLayers = 6;
constexpr std::uint32_t kPredTotalCount = 3;
// pred_structure.c:729 prediction_structure_count.
constexpr std::uint32_t kPredictionStructureGroupCount = kMaxTemporalLayers * kPredTotalCount;

// pred_structure.c:456-:459 PredictionStructureConfig + the config
// array :464-:472 (six rows + the terminating zero/null row :471).
struct PredictionStructureConfig {
    std::uint32_t entry_count;
    const PredictionStructureEntry* entry_array;
};

// The six steady-state tables (pred_structure.c:77-:448) + the config
// array; predictionStructureConfig(i) is the row accessor (row 6 = the
// terminating {0, NULL}).
const PredictionStructureConfig& predictionStructureConfig(std::uint32_t levels_of_hierarchy);

// pred_structure.h:37-:44 PredictionStructure, the consumed window (the
// EbDctor dctor and the EB_FREE_2D'd ptr-array allocation travel as the
// caller's storage - the named allocation-wall deviation).
struct PredictionStructure {
    std::uint32_t pred_struct_entry_count;
    PredictionStructureEntry* pred_struct_entry_ptr_array;  // caller-owned flat
    std::uint32_t pred_type;                                // PredStructure
    std::uint32_t init_pic_index;
};

// prediction_structure_ctor (pred_structure.c:668-:700) minus
// EB_CALLOC_2D: the entry storage arrives caller-owned (the same shape
// the reference's 2D array holds - [entry_count][1]); the ported body
// is the two per-entry writes. pred_type is the PredStructure ordinal
// (RANDOM_ACCESS = 2 selects the cfg decode-order branch).
void predictionStructureCtor(PredictionStructure* pred_struct, const PredictionStructureConfig* pred_struct_cfg,
                             std::uint32_t pred_type, PredictionStructureEntry* entry_storage);

// pred_structure.c:477-:483 svt_aom_get_prediction_structure; the
// group's pointer array is the caller's flat [18] array (the EB_ALLOC
// wall is the group ctor's named park). pred_struct is the PredStructure
// ordinal.
PredictionStructure* getPredictionStructure(PredictionStructure** pred_struct_group_array,
                                            std::uint32_t pred_struct, std::uint32_t levels_of_hierarchy);

// ---------------------------------------------------------------------------
// The BlkStruct / EcBlkStruct carriers + svt_aom_move_blk_data
// ---------------------------------------------------------------------------

// The token-table counts (definitions.h:324/:325) re-exported at the cl
// surface for the carriers and the test spans.
using pipeline::kMaxTxbCount;
using pipeline::kMaxTxbCountUv;
using pipeline::NeighborArrayUnit;

// definitions.h:380 PALETTE_MAX_SIZE; :378 MAX_PALETTE_SQUARE.
constexpr std::uint32_t kPaletteMaxSize = 8;
constexpr std::uint32_t kMaxPaletteSquare = 64 * 64;

// definitions.h:1905-:1909 PaletteModeInfo, verbatim.
struct PaletteModeInfo {
    std::uint16_t palette_colors[3 * kPaletteMaxSize];
};

// definitions.h:1911-:1914 PaletteInfo; color_idx_map is the
// caller-owned [MAX_PALETTE_SQUARE] flat (the ec_rtime_alloc_palette_info
// allocation wall threads here).
struct PaletteInfo {
    PaletteModeInfo pmi;
    std::uint8_t* color_idx_map;
};

// coding_unit.h:147-:151 EobData, verbatim.
struct EobData {
    std::uint16_t y[kMaxTxbCount];
    std::uint16_t u[kMaxTxbCountUv];
    std::uint16_t v[kMaxTxbCountUv];
};

// coding_unit.h:153-:157 QuantDcData, verbatim.
struct QuantDcData {
    std::uint8_t y[kMaxTxbCount];
    std::uint8_t u[kMaxTxbCountUv];
    std::uint8_t v[kMaxTxbCountUv];
};

// coding_unit.h:159-:212 BlkStruct, the CL consumed window (the MD
// neighbour-recon pointers stay on the A4 carriers; cost/full_dist stay
// on the MdCandBf costs). The av1xd points at the l5 window carrier
// (the amvp convention); coeff_tmp/recon_tmp are the EncDec-bypass
// buffers (coding_unit.h:166-:171), planes caller-owned.
struct ClBlk {
    motion::amvp::MacroBlockD* av1xd;
    std::uint64_t total_rate;
    QuantDcData quant_dc;
    EobData eob;
    entropy::TxType tx_type[kMaxTxbCount];
    entropy::TxType tx_type_uv;
    std::uint16_t y_has_coeff;
    std::uint8_t u_has_coeff;
    std::uint8_t v_has_coeff;
    PaletteInfo* palette_info;
    std::uint8_t palette_size[2];
    BlockModeInfo block_mi;
    // P2-13b: the decided warped-motion parameters (wmtype + wmmat[6], the
    // l5 amvp warp shape) and the projection sample count. The decoder
    // re-derives the same model from the decoded neighbour grid and the coded
    // MV; the emitter carries the decided values so its prediction matches.
    // Zero/IDENTITY for all non-warped cells.
    motion::amvp::WarpedMotionParams wm[2];
    std::int32_t numProjRef;
    Mv2 predmv[2];  // unipred MV stored in idx 0
    std::uint32_t overlappable_neighbors;
    std::int16_t inter_mode_ctx;
    std::uint16_t mds_idx;
    std::uint8_t qindex;
    std::uint8_t drl_index;
    std::int8_t drl_ctx[2];
    std::int8_t drl_ctx_near[2];
    std::uint8_t segment_id;
    unsigned cnt_nz_coeff : 12;
    unsigned block_has_coeff : 1;  // ec; skip coeff only (spec 6.10.11)
    // coeff_tmp (the MD quantized coeffs; int32 through the byte-pointer
    // convention) + recon_tmp (the MD recon), the plane bases.
    std::int32_t* coeff_tmp_y;
    std::int32_t* coeff_tmp_u;
    std::int32_t* coeff_tmp_v;
    const std::uint8_t* recon_tmp_y;
    std::uint32_t recon_tmp_y_stride;
    const std::uint8_t* recon_tmp_u;
    std::uint32_t recon_tmp_u_stride;
    const std::uint8_t* recon_tmp_v;
    std::uint32_t recon_tmp_v_stride;
    // P4-3b: the full-RD winner's dequantized coefficients (flat per-TU
    // natural order, same layout as coeff_tmp_y/u/v); the emitter rebuilds
    // the recon from these + its decoder-conformant prediction.
    std::int32_t* dq_tmp_y;
    std::int32_t* dq_tmp_u;
    std::int32_t* dq_tmp_v;
    // the xd ctx-window fields the update_se walk writes
    // (blk_ptr->av1xd->tile_ctx / above_txfm_context / left_txfm_context;
    // the xd struct wall is the amvp window's sibling) + the mi[0] row.
    void* tile_ctx;
    std::uint8_t* above_txfm_context;
    std::uint8_t* left_txfm_context;
    const MbModeInfo* mi0;
};

// coding_unit.h:214-:237 EcBlkStruct (the SB final_blk_arr element),
// verbatim field set.
struct EcBlk {
    motion::amvp::MacroBlockD* av1xd;
    EobData eob;
    entropy::TxType tx_type[kMaxTxbCount];
    entropy::TxType tx_type_uv;
    PaletteInfo* palette_info;
    std::uint8_t palette_size[2];
    Mv2 predmv[2];
    std::uint32_t overlappable_neighbors;
    std::int16_t inter_mode_ctx;
    std::uint16_t mds_idx;
    std::uint8_t qindex;
    std::uint8_t drl_index;
    std::int8_t drl_ctx[2];
    std::int8_t drl_ctx_near[2];
};

// svt_aom_move_blk_data (product_coding_loop.c:7131-:7172). palette_level
// is pcs->ppcs->palette_level; bsize is ctx->blk_geom->bsize (the
// svt_av1_allow_palette gate reads); the landed l7 allowPalette is the
// twin. DEVIATION (named): the dst->av1xd != NULL full-MacroBlockD
// memcpy copies the l5 window carrier (the port's MacroBlockD
// representation); the SVT_ERROR on a null color_idx_map is the silent
// no-op deviation (no error channel).
// neighbor_arrays.h:194-:200 svt_aom_na_top/left_ptr_pu (the ring
// pointer hoists; the A3 file - the update_se walk is their consumer).
std::uint8_t* naTopPtrPu(const NeighborArrayUnit* na, std::uint32_t loc_x);
std::uint8_t* naLeftPtrPu(const NeighborArrayUnit* na, std::uint32_t loc_y);

// ec_rtime_alloc_palette_info (coding_loop.c:34-:39) minus the
// EB_MALLOC_ARRAY wall: the PaletteInfo + the [MAX_PALETTE_SQUARE] map
// arrive caller-owned; the ported body is the two pointer assignments.
void ecRtimeAllocPaletteInfo(EcBlk* blk, PaletteInfo* palette_storage, std::uint8_t* map_storage);

// svt_aom_move_blk_data (product_coding_loop.c:7131-:7172). palette_level
// is pcs->ppcs->palette_level; bsize is ctx->blk_geom->bsize (the
// svt_av1_allow_palette gate reads); the landed l7 allowPalette is the
// twin. DEVIATION (named): the dst->av1xd != NULL full-MacroBlockD
// memcpy copies the l5 window carrier (the port's MacroBlockD
// representation); the SVT_ERROR on a null color_idx_map is the silent
// no-op deviation (no error channel).
void moveBlkData(std::int32_t palette_level, entropy::BlockSize bsize, const ClBlk& src, EcBlk& dst);

// ---------------------------------------------------------------------------
// The coding-loop walk carriers (the EncDecContext / PictureControlSet
// windows) + update_b
// ---------------------------------------------------------------------------

// enc_dec_process.h:58-:62, the tot_* counters.
// The SuperBlock window (the final_blk_arr walk update_b drives) -
// declared ahead of the EdCtx carrier's sb_ptr.
struct ClSb;

// The update_se tail's threaded walls (svt_aom_tx_size_bits, rd_cost.c:
// 1749+; svt_aom_update_stats, md_rate_estimation.c:823-:1041 - the
// RE1-named BlkStruct/pcs walls). The pcs wall travels as the ClPcs
// carrier; mi[0] as the cl MbModeInfo; the ec ctx as the l7 frame
// context.
struct ClPcs;
using TxSizeBitsFn = std::uint64_t (*)(const ClPcs& pcs, std::uint8_t segment_id,
                                       l16_rdo::MdRateEstimationContext* md_rate_est_ctx,
                                       motion::amvp::MacroBlockD* xd, const MbModeInfo* mi,
                                       entropy::TxSize tx_size, std::uint32_t tx_mode,
                                       entropy::BlockSize bsize, std::uint8_t skip,
                                       entropy::EcFrameContext* ec_ctx, std::uint8_t allow_update_cdf);
using UpdateStatsFn = void (*)(const ClPcs& pcs, const ClBlk* blk, std::int32_t mi_row, std::int32_t mi_col);

// enc_dec_process.h:58-:62, the tot_* counters.
struct ClTot {    std::uint64_t tot_intra_coded_area;
    std::uint64_t tot_skip_coded_area;
    std::uint64_t tot_hp_coded_area;
    std::uint64_t tot_cnt_zero_mv;
    std::uint64_t tot_total_rate;
};

// The EncDecContext + ModeDecisionContext window (enc_dec_process.h +
// md_process.h) the CL walk reads/writes. The two blk_org pairs are the
// ed_ctx's and md_ctx's (update_b copies ed -> md at :1691-:1693).
struct ClEdCtx {
    // the blk_geom window (ctx->blk_geom)
    entropy::BlockSize bsize;
    std::uint32_t bwidth;
    std::uint32_t bheight;
    std::uint32_t bwidth_uv;
    std::uint32_t bheight_uv;
    std::uint32_t sq_size;
    std::uint32_t blk_org_x;
    std::uint32_t blk_org_y;
    std::uint32_t sb_index;
    std::uint16_t tile_index;
    std::uint8_t txb_itr;
    std::uint32_t coded_area_sb;
    std::uint32_t coded_area_sb_uv;
    std::uint32_t coded_area_sb_update;
    std::uint32_t coded_area_sb_uv_update;
    std::uint64_t three_quad_energy;
    std::uint8_t is_16bit;
    std::uint8_t bit_depth;  // EB_EIGHT_BIT = 0, EB_TEN_BIT = 1
    std::uint8_t md_skip_blk;
    // the md_ctx window
    std::uint8_t has_uv;
    std::uint8_t bypass_encdec;
    std::uint8_t fixed_partition;
    std::uint8_t blk_skip_decision;
    std::uint8_t shape;  // md_ctx->shape (Part)
    std::uint32_t md_blk_org_x;
    std::uint32_t md_blk_org_y;
    entropy::BlockSize md_bsize;
    ClSb* sb_ptr;      // md_ctx->sb_ptr
    ClBlk* blk_ptr;
    ClTot tot;
};

// The PictureControlSet window (pcs.h) the CL walk reads. The five per-SB
// stat arrays (:246-:250) are caller-owned flats indexed by sb_index; the
// mi-grid entry is pre-resolved (the pcs mi-grid wall - the carrier holds
// the row the MFMV walk reads); the frame-mvs flats are the landed
// av1CopyFrameMvs arrays. The recon picture is the svt_aom_get_recon_pic
// resolution (the enc_inter_prediction.c:25 wall, pre-resolved); the
// quantized_coeff SB slice is pre-resolved; the ep coeff-CDF window is
// the update_ NA set at the walk's tile + the l16 rate-est pointers the
// landed updateCoeffCdf carrier assembly consumes.
struct ClPcs {
    std::uint8_t allintra;                  // pcs->scs->allintra
    std::uint32_t sb_size;                  // pcs->scs->sb_size
    std::uint8_t slice_type;                // I_SLICE = 0
    std::uint8_t is_ref;                    // ppcs->is_ref
    std::uint8_t mfmv_enabled;              // pcs->scs->mfmv_enabled
    std::uint8_t allow_high_precision_mv;   // ppcs->frm_hdr...
    std::int32_t palette_level;             // ppcs->palette_level
    std::int32_t mi_stride;                 // pcs->mi_stride
    std::int32_t cm_mi_rows;                // ppcs->av1_cm->mi_rows
    std::int32_t cm_mi_cols;                // ppcs->av1_cm->mi_cols
    std::uint8_t update_coef;               // pcs->cdf_ctrl.update_coef
    std::uint8_t update_se;                 // pcs->cdf_ctrl.update_se
    std::int32_t aligned_width;             // ppcs->aligned_width
    std::int32_t aligned_height;            // ppcs->aligned_height
    std::uint8_t encoder_bit_depth;         // scs->static_config.encoder_bit_depth
    std::uint8_t* sb_intra;
    std::uint8_t* sb_skip;
    std::uint8_t* sb_64x64_mvp;
    std::uint32_t* sb_min_sq_size;
    std::uint32_t* sb_max_sq_size;
    const MbModeInfo* mi_grid_entry;  // pcs->mi_grid_base[offset]
    const std::int8_t* ref_frame_side;      // pcs->ref_frame_side
    std::int32_t* frame_mvs_ref_frame;      // the EbReferenceObject mvs flats
    std::uint32_t* frame_mvs_mv;
    std::int32_t frame_mvs_stride;
    // the update_se walk's arrays (pcs->ep_partition_context_na /
    // ep_txfm_context_na at the walk's tile) + the frm_hdr tx_mode
    NeighborArrayUnit* ep_partition_context_na;
    NeighborArrayUnit* ep_txfm_context_na;
    std::uint32_t tx_mode;                  // ppcs->frm_hdr.tx_mode

    // the ec_rtime_alloc_palette_info storage (the EB_MALLOC wall is the
    // caller's: one PaletteInfo + one [MAX_PALETTE_SQUARE] map)
    PaletteInfo* palette_storage;
    std::uint8_t* palette_map_storage;
    // pcs->ec_ctx_array[sb_index] (pre-resolved; the update_se walk's
    // tile_ctx + tx-size-bits context)
    entropy::EcFrameContext* ec_ctx_array_slice;
    // the update_se tail's threaded walls (the RE1-named parks)
    TxSizeBitsFn txSizeBitsFn;
    UpdateStatsFn updateStatsFn;
    // the recon picture (svt_aom_get_recon_pic resolved)
    std::uint8_t* recon_y;
    std::uint32_t recon_y_stride;
    std::uint8_t* recon_u;
    std::uint32_t recon_u_stride;
    std::uint8_t* recon_v;
    std::uint32_t recon_v_stride;
    // ppcs->enc_dec_ptr->quantized_coeff[sb_index] (pre-resolved bases)
    std::int32_t* coeff_sb_y;
    std::int32_t* coeff_sb_u;
    std::int32_t* coeff_sb_v;
    // the ep coeff-CDF update window (the *_update arrays at the walk's
    // tile; pcs->ec_ctx_array[sb_index] + the MD rate-est ctx)
    NeighborArrayUnit* ep_luma_dc_sign_na_update;
    NeighborArrayUnit* ep_cb_dc_sign_na_update;
    NeighborArrayUnit* ep_cr_dc_sign_na_update;
    l16_rdo::FcTokenCdfs* ec_ctx;
    l16_rdo::FcSyntaxCdfs* ec_syntax_ctx;
    l16_rdo::MdRateEstimationContext* md_rate_est_ctx;
    std::uint8_t* levels_buf;               // md_ctx->levels_buffer
    std::int8_t* coeff_contexts;            // md_ctx->coeff_contexts
    std::int32_t fast_coeff_est_level;      // md_ctx->fast_coeff_est_level
    std::int32_t subres_step;               // md_ctx->subres_step
    std::uint8_t reduced_tx_set;            // md_ctx->reduced_tx_set
};

// definitions.h:1595-:1597 is_intra_mode (mode < INTRA_MODE_END; the
// landed l16 PredictionMode carries the inter block too).
inline bool isIntraMode(l16_rdo::PredictionMode mode) {
    return mode < l16_rdo::INTRA_MODES;
}

// The SuperBlock window (the final_blk_arr walk update_b drives).
struct ClSb {
    EcBlk* final_blk_arr;                // caller-owned
    std::uint32_t final_blk_cnt;         // read/incremented
    motion::amvp::MacroBlockD* av1xd;    // sb_ptr->av1xd
};

// update_b (coding_loop.c:1597-:1765), grown in slices. Returns whether
// the parked svt_aom_update_mi_map_enc_dec call's gate fired (!md_ctx->
// bypass_encdec, the A6C parked-call precedent); output receives the
// &final_blk_arr[cnt] the reference writes; blk is the mutable
// BlkStruct* the xd-window writes land on.
bool updateB(const ClPcs& pcs, ClEdCtx& ctx, ClBlk& blk, ClSb& sb, EcBlk** output);

// ---------------------------------------------------------------------------
// av1_encode_generate_recon (coding_loop.c:596-:679)
// ---------------------------------------------------------------------------

// picture_buffer_desc.h:43-46, the component masks (the A6C constants
// re-exported + the FULL fold).
using pipeline::kPictureBufferDescLumaMask;
using pipeline::kPictureBufferDescChromaMask;
constexpr std::uint32_t kPictureBufferDescFullMask =
    kPictureBufferDescLumaMask | kPictureBufferDescChromaMask;

// The av1_encode_generate_recon window: the pred picture planes (the
// recon destination == the pred buffer), the residual16bit int32 planes,
// and the ed/blk fields the gates read. The inv-transform callee is the
// landed mdc::invTransformReconWrapper (the full_loop.c:1755 twin).
struct EncodeReconCarrier {
    const ClBlk* blk;              // ed_ctx->blk_ptr
    entropy::BlockSize bsize;      // ed_ctx->blk_geom->bsize
    std::uint8_t txb_itr;          // ed_ctx->txb_itr
    std::uint32_t coded_area_sb;
    std::uint32_t coded_area_sb_uv;
    std::uint8_t hbd;              // ed_ctx->bit_depth == EB_TEN_BIT ? 1 : 0
    std::uint8_t lossless;         // svt_av1_is_lossless_segment(pcs, segment_id)
    std::uint8_t* pred_y;
    std::uint32_t pred_y_stride;
    std::uint8_t* pred_u;
    std::uint32_t pred_u_stride;
    std::uint8_t* pred_v;
    std::uint32_t pred_v_stride;
    std::int32_t* res_y;           // (int32_t*)residual16bit->y_buffer
    std::int32_t* res_u;
    std::int32_t* res_v;
    std::uint32_t component_mask;
    const std::uint16_t* eob;      // the per-txb triple
};

// av1_encode_generate_recon (coding_loop.c:596-:679).
void encodeGenerateRecon(const EncodeReconCarrier& c, std::uint32_t org_x, std::uint32_t org_y);

// ---------------------------------------------------------------------------
// av1_encode_loop (coding_loop.c:307-:575)
// ---------------------------------------------------------------------------

// svt_aom_estimate_transform (transforms.c:3428-:3502 + the
// av1_estimate_transform_default :3174-:3427 dispatch) - the A1 park,
// threaded. coeff_stride is NOT_USED_VALUE; the shape is DEFAULT_SHAPE.
struct EstimateTransformArgs {
    const std::int16_t* residual;
    std::uint32_t residual_stride;
    std::int32_t* coeff_buffer;
    entropy::TxSize tx_size;
    std::uint64_t* three_quad_energy;
    std::uint32_t bit_depth;
    entropy::TxType tx_type;
    int component_type;  // PLANE_TYPE_Y / PLANE_TYPE_UV
};
using EstimateTransformFn = void (*)(const ClPcs& pcs, const ClEdCtx& ed, const EstimateTransformArgs& a);

// svt_aom_quantize_inv_quantize (full_loop.c:1519-:1753) - the A4
// quantize/rdoq/shave dispatcher park, threaded. Returns the cul_level.
struct QuantizeInvQuantizeArgs {
    const std::int32_t* coeff;
    std::int32_t* quant_coeff;
    std::int32_t* recon_coeff;
    std::uint32_t qindex;
    std::int32_t segmentation_qp_offset;
    entropy::TxSize txsize;
    std::uint16_t* eob;
    std::uint32_t component_type;  // COMPONENT_LUMA 0 / CHROMA_CB 1 / CHROMA_CR 2
    std::uint32_t bit_depth;
    entropy::TxType tx_type;
    std::int16_t txb_skip_context;
    std::int16_t dc_sign_context;
    l16_rdo::PredictionMode pred_mode;
    std::uint32_t lambda;
};
using QuantizeInvQuantizeFn = std::uint8_t (*)(const ClPcs& pcs, const ClEdCtx& ed,
                                               const QuantizeInvQuantizeArgs& a);

// svt_aom_set_tuned_blk_lambda (mode_decision.c:4176+, landed l16
// setTunedBlkLambda) + aom_av1_set_ssim_rdmult (:4131-:4174, landed l16
// aomAv1SetSsimRdmult) - the lambda-tune branches thread as callables
// (the landed l16 functions are the real bindings).
using TuneLambdaFn = void (*)(const ClEdCtx& ed);
using SsimRdmultFn = void (*)(const ClEdCtx& ed, std::int32_t mi_row, std::int32_t mi_col);

// av1_encode_generate_cfl_prediction (coding_loop.c:199-:287, landed
// pd::generateCflPrediction) - the dispatch gate is encode_loop's; the
// call threads as the callable (the landed pd function is the binding).
using CflPredFn = void (*)(const ClEdCtx& ed);

// EB_8_BIT_MD = 0 / EB_10_BIT_MD = 1 (mode_decision.h:203-:204); the
// lambda pick index.
constexpr std::uint32_t kEb8BitMd = 0;
constexpr std::uint32_t kEb10BitMd = 1;

// The Tune ordinals (definitions.h:1862-:1868).
constexpr std::uint32_t kTuneSsim = 2;
constexpr std::uint32_t kTuneIq = 3;
constexpr std::uint32_t kTuneMsSsim = 4;

// The av1_encode_loop window. The residual16bit picture is the int16
// scratch; transform16bit the TranLow (int32) scratch; coeff_samples_sb
// the SB coefficient buffer; inverse_quant_buffer the int32 dqcoeff
// scratch. The md_ctx window travels inline (sb_origin, the txb
// contexts, the lambdas).
struct EncodeLoopCarrier {
    const ClPcs* pcs;                    // the callables' pcs wall view
    ClEdCtx* ed;                         // the callables' ed view
    ClBlk* blk;                          // ed_ctx->blk_ptr (the quant_dc/eob/tx_type writes)
    entropy::BlockSize bsize;            // ed_ctx->blk_geom->bsize
    std::uint32_t bwidth;                // blk_geom (the CFL dispatch)
    std::uint32_t bheight;
    std::uint32_t bwidth_uv;
    std::uint32_t bheight_uv;
    std::uint8_t txb_itr;                // ed_ctx->txb_itr
    std::uint32_t coded_area_sb;
    std::uint32_t coded_area_sb_uv;
    std::uint8_t is_16bit;
    std::uint8_t bit_depth;              // EB_EIGHT_BIT = 0 / EB_TEN_BIT = 1
    std::uint8_t md_skip_blk;
    std::uint64_t three_quad_energy;
    std::uint32_t component_mask;  // picture_buffer_desc.h:43-46
    // the md_ctx origins (the tx_org/scratch derivations)
    std::uint32_t sb_origin_x;
    std::uint32_t sb_origin_y;
    std::uint32_t md_blk_org_x;
    std::uint32_t md_blk_org_y;
    // the input picture (the 16bit variant when is_16bit)
    const std::uint8_t* input_y;
    std::uint32_t input_y_stride;
    const std::uint8_t* input_u;
    std::uint32_t input_u_stride;
    const std::uint8_t* input_v;
    std::uint32_t input_v_stride;
    // the pred picture (recon_buffer)
    std::uint8_t* pred_y;
    std::uint32_t pred_y_stride;
    std::uint8_t* pred_u;
    std::uint32_t pred_u_stride;
    std::uint8_t* pred_v;
    std::uint32_t pred_v_stride;
    // the SB scratch set
    std::int32_t* coeff_sb_y;
    std::int32_t* coeff_sb_u;
    std::int32_t* coeff_sb_v;
    std::int16_t* residual_y;            // residual16bit->y_buffer
    std::uint32_t residual_y_stride;
    std::int16_t* residual_u;
    std::uint32_t residual_u_stride;
    std::int16_t* residual_v;
    std::uint32_t residual_v_stride;
    std::int32_t* transform_y;           // (TranLow*)transform16bit->y_buffer
    std::int32_t* transform_u;
    std::int32_t* transform_v;
    std::int32_t* inverse_quant_y;
    std::int32_t* inverse_quant_u;
    std::int32_t* inverse_quant_v;
    // the quantize window
    std::uint32_t qindex;                // blk_ptr->qindex
    std::int32_t seg_qp;                 // the SEG_LVL_ALT_Q feature (0 when off)
    std::uint32_t full_lambda_md[2];
    std::int16_t luma_txb_skip_context;
    std::int16_t luma_dc_sign_context;
    std::int16_t cb_txb_skip_context;
    std::int16_t cb_dc_sign_context;
    std::int16_t cr_txb_skip_context;
    std::int16_t cr_dc_sign_context;
    // the lambda-tune branches
    std::uint8_t blk_lambda_tuning;      // ppcs->blk_lambda_tuning
    std::uint32_t tune;                  // scs->static_config.tune (TUNE_SSIM 0 / TUNE_MS_SSIM 1 / TUNE_IQ 2? the
                                         // three-way gate; see definitions.h TUNE_* ordinals)
    // the CFL dispatch inputs
    std::int16_t* pred_buf_q3;
    std::int32_t cfl_alpha_idx;
    std::int32_t cfl_alpha_signs;
    // the threaded walls
    EstimateTransformFn estimateTransformFn;
    QuantizeInvQuantizeFn quantizeInvQuantizeFn;
    TuneLambdaFn tuneLambdaFn;
    SsimRdmultFn ssimRdmultFn;
    CflPredFn cflPredFn;
};

// av1_encode_loop (coding_loop.c:307-:575). eob is the per-txb triple
// (eobs[txb] in the callers).
void encodeLoop(EncodeLoopCarrier& c, std::uint32_t org_x, std::uint32_t org_y, std::uint16_t* eob);

// ---------------------------------------------------------------------------
// perform_intra_coding_loop (coding_loop.c:722-:1034)
// ---------------------------------------------------------------------------

// enc_intra_prediction.h:21-:41 IntraSize + svt_aom_intra_unit (the
// 13 intra modes; mechanically transcribed).
struct IntraSize {
    std::uint8_t top;
    std::uint8_t left;
};
extern const IntraSize intraUnit[13];

// svt_av1_predict_intra_block (enc_intra_prediction.c:436+) - the A2
// prediction wall, threaded: the xd/palette/seq-header walls live inside
// the callable; the ported walk passes the consumed window.
struct PredictIntraBlockArgs {
    entropy::BlockSize bsize;
    entropy::TxSize tx_size;
    l16_rdo::PredictionMode mode;
    std::int8_t angle_delta;
    std::uint8_t use_palette;        // blk_ptr->palette_size[0] > 0 (0 on chroma)
    std::uint8_t filter_intra_mode;
    const std::uint8_t* top_neigh;   // + (1 << is_16bit)
    const std::uint8_t* left_neigh;
    int plane;                       // the reference's int32 plane (0 Y / 1 U / 2 V)
    std::uint8_t shape;              // md_ctx->shape (Part)
    std::uint32_t dst_offset_x;      // the tx_org>>2 / the ROUND_UV origins
    std::uint32_t dst_offset_y;
    std::uint32_t txb_origin_x;      // the walk origin (the callers'
                                     // svt_aom_get_recon_pic window)
    std::uint32_t txb_origin_y;
    std::uint8_t bit_depth;
};
using PredictIntraBlockFn = void (*)(const ClEdCtx& ed, const PredictIntraBlockArgs& a, std::uint8_t* recon_y,
                                     std::uint32_t recon_y_stride, std::uint8_t* recon_u,
                                     std::uint32_t recon_u_stride, std::uint8_t* recon_v,
                                     std::uint32_t recon_v_stride);

// The perform_intra_coding_loop window. The ep NAs are the per-tile
// pre-resolved pairs (the 16bit twin pick is the caller's - the
// A6C carrier convention); the recon picture is the
// svt_aom_get_recon_pic resolution; the md_ctx scratch set feeds the
// inner encodeLoop carrier.
struct IntraCodingLoopCarrier {
    const ClPcs* pcs;                // the txb-unit clamps + the ed view
    ClEdCtx* ed;
    ClBlk* blk;
    entropy::BlockSize bsize;        // ed_ctx->blk_geom->bsize
    std::uint32_t blk_org_x;         // ed_ctx->blk_org_x
    std::uint32_t blk_org_y;
    std::uint32_t bwidth_uv;         // blk_geom->bwidth_uv
    std::uint32_t bheight_uv;
    std::uint8_t is_16bit;
    std::uint8_t bit_depth;
    std::uint8_t has_uv;             // md_ctx->has_uv
    std::uint8_t shape;              // md_ctx->shape (Part)
    std::uint8_t txb_itr;            // ed_ctx->txb_itr (written)
    std::uint32_t coded_area_sb;     // written
    std::uint32_t coded_area_sb_uv;  // written
    // the ep neighbour arrays (per tile)
    NeighborArrayUnit* ep_luma_recon_na;
    NeighborArrayUnit* ep_cb_recon_na;
    NeighborArrayUnit* ep_cr_recon_na;
    NeighborArrayUnit* ep_luma_dc_sign_na;
    NeighborArrayUnit* ep_cb_dc_sign_na;
    NeighborArrayUnit* ep_cr_dc_sign_na;
    // the SB coeff buffer
    std::int32_t* coeff_sb_y;
    std::int32_t* coeff_sb_u;
    std::int32_t* coeff_sb_v;
    // the recon picture
    std::uint8_t* recon_y;
    std::uint32_t recon_y_stride;
    std::uint8_t* recon_u;
    std::uint32_t recon_u_stride;
    std::uint8_t* recon_v;
    std::uint32_t recon_v_stride;
    // the input picture (the encode_loop reads)
    const std::uint8_t* input_y;
    std::uint32_t input_y_stride;
    const std::uint8_t* input_u;
    std::uint32_t input_u_stride;
    const std::uint8_t* input_v;
    std::uint32_t input_v_stride;
    // the md_ctx scratch set (temp_residual / tx_coeffs / rec_coeff)
    std::int16_t* residual_y;
    std::uint32_t residual_y_stride;
    std::int16_t* residual_u;
    std::uint32_t residual_u_stride;
    std::int16_t* residual_v;
    std::uint32_t residual_v_stride;
    std::int32_t* transform_y;
    std::int32_t* transform_u;
    std::int32_t* transform_v;
    std::int32_t* inverse_quant_y;
    std::int32_t* inverse_quant_u;
    std::int32_t* inverse_quant_v;
    // the md_ctx encode-loop window
    std::uint32_t sb_origin_x;
    std::uint32_t sb_origin_y;
    std::uint32_t full_lambda_md[2];
    std::int16_t luma_txb_skip_context;   // written by the txb-ctx read
    std::int16_t luma_dc_sign_context;
    std::int16_t cb_txb_skip_context;
    std::int16_t cb_dc_sign_context;
    std::int16_t cr_txb_skip_context;
    std::int16_t cr_dc_sign_context;
    // the walls
    std::uint32_t sb_size;                // pcs->ppcs->scs->sb_size
    PredictIntraBlockFn predictIntraBlockFn;
    EstimateTransformFn estimateTransformFn;
    QuantizeInvQuantizeFn quantizeInvQuantizeFn;
};

// perform_intra_coding_loop (coding_loop.c:722-:1034).
void performIntraCodingLoop(IntraCodingLoopCarrier& c);

// ---------------------------------------------------------------------------
// perform_inter_coding_loop (coding_loop.c:1129-:1342)
// ---------------------------------------------------------------------------

// svt_aom_inter_prediction (enc_inter_prediction.c:3211+) - the A3
// inter-prediction DRIVER wall, threaded (the landed l17 primitives are
// its callees).
struct InterPredictionArgs {
    const ClBlk* blk;
    entropy::BlockSize bsize;
    std::uint8_t shape;
    const std::uint8_t* ref_pic_l0;
    std::uint32_t ref_l0_stride;
    const std::uint8_t* ref_pic_l1;
    std::uint32_t ref_l1_stride;
    std::uint32_t blk_org_x;
    std::uint32_t blk_org_y;
    std::uint32_t component_mask;
    std::uint8_t encoder_bit_depth;
    std::uint8_t is_16bit;
    // a3c1 geometry/chroma contract (additive; aggregate init stays valid).
    // The 4:2:0 reference planes at the ref frame origin: carrier ref_pic_u/v;
    // intrabc = recon_u/v (coding_loop.c:1159-1164). Chroma strides.
    const std::uint8_t* ref_pic_u;
    const std::uint8_t* ref_pic_v;
    std::uint32_t ref_u_stride;
    std::uint32_t ref_v_stride;
    // P2-12b: compound second-reference chroma planes.
    const std::uint8_t* ref_pic_u1;
    std::uint32_t ref_u1_stride;
    const std::uint8_t* ref_pic_v1;
    std::uint32_t ref_v1_stride;
    // luma ref/frame dims, forwarded as l17 frameWidth/Height; fill from
    // pcs->aligned_width/height.
    std::uint16_t frame_width;
    std::uint16_t frame_height;
    // l17 superBlockSize; fill from carrier sb_size (pcs->scs->sb_size).
    std::uint32_t super_block_size;
    // mb-to-edge distances in 1/8-pel units, set_mi_row_col
    // (entropy_coding.c:4677-4681): left -org_x*8, right (w-org_x-bw)*8, top
    // -org_y*8, bottom (h-org_y-bh)*8.
    std::int32_t mb_to_left_edge;
    std::int32_t mb_to_right_edge;
    std::int32_t mb_to_top_edge;
    std::int32_t mb_to_bottom_edge;
    // 1,1 for M1 4:2:0; fill always sets 1,1 (no carrier/pcs source yet).
    std::uint8_t subsampling_x;
    std::uint8_t subsampling_y;
    // P2-13: the motion-mode emission wall. motion_leaves is the decided
    // leaf grid (Z-order) of the searched 2x2 cell; the adapter fills the
    // OBMC neighbour grid from it and runs the l17 OBMC dispatcher when
    // blk->block_mi.motion_mode == OBMC_CAUSAL. Zero for all non-motion-mode
    // calls (the P2-10/P2-11/P2-12 paths are unchanged).
    const ClBlk* motion_leaves;
    std::int32_t motion_leaf_index;
    std::int32_t motion_leaf_grid_side;
    std::int32_t motion_leaf_mi;
    std::int32_t motion_is_switchable;
    std::int32_t motion_allow_warped;
    // P4-12p: GM warp-window destination origin. When dst_origin_set != 0 the
    // prediction writes at (dst_origin_x, dst_origin_y) in the recon picture
    // while blk_org_x/y stay the REFERENCE origin in the padded window. Zero
    // (every pre-P4-12p caller) keeps destination == block origin.
    std::uint32_t dst_origin_x;
    std::uint32_t dst_origin_y;
    std::uint8_t dst_origin_set;
};
using InterPredictionFn = void (*)(const ClEdCtx& ed, const InterPredictionArgs& a, NeighborArrayUnit* ep_luma_recon_na,
                                   NeighborArrayUnit* ep_cb_recon_na, NeighborArrayUnit* ep_cr_recon_na,
                                   std::uint8_t* recon_y, std::uint32_t recon_y_stride, std::uint8_t* recon_u,
                                   std::uint32_t recon_u_stride, std::uint8_t* recon_v,
                                   std::uint32_t recon_v_stride);

// The perform_inter_coding_loop window (the intra carrier's shape plus
// the inter-prediction window; the ref pics are the svt_aom_get_ref_
// pic_buffer resolution - the wall pre-resolved).
struct InterCodingLoopCarrier {
    const ClPcs* pcs;
    ClEdCtx* ed;
    ClBlk* blk;
    entropy::BlockSize bsize;
    std::uint32_t blk_org_x;
    std::uint32_t blk_org_y;
    // P4-12p: see InterPredictionArgs; appended so the pre-P4-12p zero-init
    // callers keep destination == block origin.
    std::uint32_t dst_origin_x;
    std::uint32_t dst_origin_y;
    std::uint8_t dst_origin_set;
    std::uint32_t bwidth;
    std::uint32_t bheight;
    std::uint32_t bwidth_uv;
    std::uint32_t bheight_uv;
    std::uint8_t is_16bit;
    std::uint8_t bit_depth;
    std::uint8_t has_uv;
    std::uint8_t shape;
    std::uint8_t txb_itr;
    std::uint32_t coded_area_sb;
    std::uint32_t coded_area_sb_uv;
    NeighborArrayUnit* ep_luma_recon_na;
    NeighborArrayUnit* ep_cb_recon_na;
    NeighborArrayUnit* ep_cr_recon_na;
    NeighborArrayUnit* ep_luma_dc_sign_na;
    NeighborArrayUnit* ep_cb_dc_sign_na;
    NeighborArrayUnit* ep_cr_dc_sign_na;
    std::int32_t* coeff_sb_y;
    std::int32_t* coeff_sb_u;
    std::int32_t* coeff_sb_v;
    std::uint8_t* recon_y;
    std::uint32_t recon_y_stride;
    std::uint8_t* recon_u;
    std::uint32_t recon_u_stride;
    std::uint8_t* recon_v;
    std::uint32_t recon_v_stride;
    const std::uint8_t* input_y;
    std::uint32_t input_y_stride;
    const std::uint8_t* input_u;
    std::uint32_t input_u_stride;
    const std::uint8_t* input_v;
    std::uint32_t input_v_stride;
    std::int16_t* residual_y;
    std::uint32_t residual_y_stride;
    std::int16_t* residual_u;
    std::uint32_t residual_u_stride;
    std::int16_t* residual_v;
    std::uint32_t residual_v_stride;
    std::int32_t* transform_y;
    std::int32_t* transform_u;
    std::int32_t* transform_v;
    std::int32_t* inverse_quant_y;
    std::int32_t* inverse_quant_u;
    std::int32_t* inverse_quant_v;
    std::uint32_t sb_origin_x;
    std::uint32_t sb_origin_y;
    std::uint32_t full_lambda_md[2];
    std::int16_t luma_txb_skip_context;
    std::int16_t luma_dc_sign_context;
    std::int16_t cb_txb_skip_context;
    std::int16_t cb_dc_sign_context;
    std::int16_t cr_txb_skip_context;
    std::int16_t cr_dc_sign_context;
    // the inter window
    std::uint32_t sb_size;  // (the chroma gathers' sb bounds)
    const std::uint8_t* ref_pic_l0;
    std::uint32_t ref_l0_stride;
    const std::uint8_t* ref_pic_l1;
    std::uint32_t ref_l1_stride;
    // a3c1: the 4:2:0 L0 Cb/Cr reference planes at the ref frame origin
    const std::uint8_t* ref_pic_u;
    std::uint32_t ref_u_stride;
    const std::uint8_t* ref_pic_v;
    std::uint32_t ref_v_stride;
    // P2-12b: the compound second-reference chroma planes (list1 ref, same
    // BWDREF/ALTREF2/ALTREF slot mapping as the luma ref_pic_l1).
    const std::uint8_t* ref_pic_u1;
    std::uint32_t ref_u1_stride;
    const std::uint8_t* ref_pic_v1;
    std::uint32_t ref_v1_stride;
    std::uint8_t encoder_bit_depth;
    InterPredictionFn interPredictionFn;
    EstimateTransformFn estimateTransformFn;
    QuantizeInvQuantizeFn quantizeInvQuantizeFn;
};

// a3c1: build the InterPredictionArgs wall args from the inter carrier - the
// single source of the geometry/chroma contract (frame dims from
// pcs->aligned_width/height, sb from c.sb_size, 1/8-pel mb edges from
// set_mi_row_col entropy_coding.c:4677-4681, ss 1,1, U/V refs; intrabc picks
// the recon picture). Shared by performInterCodingLoop and a4b's l6 walk.
void buildInterPredictionArgs(const InterCodingLoopCarrier& c, InterPredictionArgs& ia);

// perform_inter_coding_loop (coding_loop.c:1129-:1342).
void performInterCodingLoop(InterCodingLoopCarrier& c);

// ---------------------------------------------------------------------------
// encode_b (coding_loop.c:1785-:1830)
// ---------------------------------------------------------------------------

// The encode_b window: the two walk carriers pre-assembled (encode_b
// writes the geometry + origins into them), the geometry resolution
// (get_blk_geom_mds - the landed l14 table) and the convert-recon
// buffers. The CHECK_REPORT_ERROR_NC wall (the else arm's EB_ENC_CL_
// ERROR2) is the named park: the port asserts.
struct EncodeBCarrier {
    ClPcs* pcs;
    ClEdCtx* ed;
    ClSb* sb;
    ClBlk* blk;
    const l14_utility::BlockGeom* geom_table;  // scs->blk_geom_mds
    std::uint8_t rtc_build;                    // the RTC_BUILD compile constant (0 pinned)
    std::uint8_t hbd_md;                       // pcs->hbd_md
    std::uint8_t allow_intrabc;                // ppcs->frm_hdr.allow_intrabc
    std::uint8_t encoder_bit_depth;            // scs->static_config.encoder_bit_depth
    IntraCodingLoopCarrier* intra;
    InterCodingLoopCarrier* inter;
    // the convert-recon buffers (the 16bit + 8bit recon pictures)
    const std::uint8_t* recon16_y;
    std::uint32_t recon16_y_stride;
    const std::uint8_t* recon16_u;
    std::uint32_t recon16_u_stride;
    const std::uint8_t* recon16_v;
    std::uint32_t recon16_v_stride;
    std::uint8_t* recon8_y;
    std::uint32_t recon8_y_stride;
    std::uint8_t* recon8_u;
    std::uint32_t recon8_u_stride;
    std::uint8_t* recon8_v;
    std::uint32_t recon8_v_stride;
};

// encode_b (coding_loop.c:1785-:1830): the geometry/origin resolution,
// the bypass short-circuit, the md_skip derivation, the intra/inter
// dispatch, the palette-color scaling and the convert-recon gate.
bool encodeB(EncodeBCarrier& c, int mi_row, int mi_col, EcBlk** output);

}  // namespace cl
}  // namespace pipeline
