#pragma once

// AMVP1 (A3 campaign): the AMVP candidate machinery of
// third_party/SVT-AV1/Source/Lib/Codec/adaptive_mv_pred.c (2,038 physical /
// 1,807 non-blank lines). Struct-free port: every wall the ported spans
// consume (PictureControlSet / Av1Common / MacroBlockD / MbModeInfo /
// FrameHeader / ModeDecisionContext / EbReferenceObject) is mirrored as a
// carrier struct holding ONLY the consumed fields (the RE8A DeblockContext
// precedent); the function bodies are verbatim.
//
// PORTED (spans + nb, span-measured 2026-11-12):
//   :40-:47    get_block_mv + is_inside                    7 nb
//   :49-:55    clamp_mv_ref                                7 nb
//   :57-:128   add_ref_mv_candidate                       70 nb
//   :130-:184  scan_row_mbmi                              51 nb
//   :186-:239  scan_col_mbmi                              50 nb
//   :241-:264  scan_blk_mbmi                              22 nb
//   :266-:325  has_top_right                              52 nb
//   :327-:333  find_valid_row/col_offset                   6 nb
//   :335-:350  get_relative_dist                          13 nb
//   :352-:447  add_tpl_ref_mv                             87 nb
//   :450-:465  sort_mvp_table                             16 nb
//   :469-:648  scan_row_col_light                        162 nb
//   :651-:971  setup_ref_mv_list                         282 nb
//   :973-:981  block_center_x/y                            8 nb
//   :983-:1036 svt_aom_gm_get_motion_vector_enc           48 nb
//   :1128-:1136 count_ref_match                            9 nb
//   :1138-:1327 svt_aom_compute_inter_mode_ctx_light     178 nb
//   :1329-:1405 svt_aom_generate_av1_mvp_table           70 nb
//   :1407-:1457 svt_aom_get_av1_mv_pred_drl              45 nb
//   :1594-:1750 record_samples + av1_find_samples         135 nb
//   :1830-:1906 overlappable counters                     64 nb
//   :1908-:2000 svt_aom_is_dv_valid                       85 nb
//   :2002-:2038 ref-mv-from-stack + find-best             35 nb
//   (= 1,523 nb ported)
// RESOLVED in A3 (the mi-map mutation quartet): the two walled functions of the
// quartet, threaded as lean carriers + dispatch function pointers (the S4b
// precedent - l5 cannot link l7/l9 for the segmentation/palette deps):
//   :1459-:1490 svt_aom_update_mi_map_enc_dec         29 nb - A3 (the
//     BlkStruct/MiMapCtx/PpcsWindow carriers; segmentation via GetSpatial
//     *SegPredictionFn + UpdateSegmentationMapFn dispatch).
//   :1541-:1592 svt_aom_update_mi_map                 46 nb - A3 (the MiGrid /
//     PpcsWindow / BlkStructWindow / MiMapCtx carriers; palette allow via
//     AllowPaletteFn dispatch; the grid write composed via copyMiMapGrid).
//   (= 75 nb landed; the two clean utilities copy_mi_map_grid_c / get_mbmi
//   landed in W24 as copyMiMapGrid / getMbmi and are not re-ported.)
// RESOLVED in W24 (was AMVP1-parked, now landed):
//   :1038-:1123 svt_aom_init_xd                       74 nb - S2 (W24), the
//     MiGrid carrier: the port writes through the caller-owned grid, does not
//     own it.
//   :1492-:1520 svt_copy_mi_map_grid_c                29 nb - S3 (W24), pure.
//   :1522-:1539 get_mbmi                              14 nb - S3 (W24), MiGrid.
//   :1752-:1774 svt_aom_init_wm_samples               23 nb - S4a (W24), the
//     WmSampleInfo carrier; every dep (av1FindSamples/av1SetRefFrame/
//     isMotionVariationAllowedBsize/hasOverlappableCandidates) is in-layer.
//   :1776-:1827 svt_aom_warped_motion_parameters      47 nb - S4b (W24), the
//     dispatch-threaded seam: its deps svt_aom_select_samples + svt_find_projection
//     are ported in l17_inter (warped_motion.cpp:446/:292) but l5 cannot link
//     l17, so they thread as caller-supplied SelectSamplesFn/FindProjectionFn
//     params (the S1/MeFnDispatch precedent). The production caller bridges the
//     l5-typed dispatch to the l17_inter implementations via an adapter - named
//     integration follow-up (lead-owned), NOT a W24 blocker; the l5 function is
//     coverage-complete with the dispatch mechanism in place.
//   (= 187 nb landed; 1,523 + 187 = 1,710 nb ported; 1,710 + 75 = 1,785, the
//   AMVP1 accounted total; the file's true non-blank count is 1,807 - the 22 nb
//   delta is the forward declarations :25-:28 + in-span non-blank outside the
//   charged spans, reconciled with the lead 2026-12-08.)
//
// The build config is the DEFAULT (non-RTC) tree: RTC_BUILD=0 =>
// CONFIG_ENABLE_GLOBAL_MOTION / CONFIG_ENABLE_INTER_COMPOUND /
// CONFIG_ENABLE_INTRA_BC / CONFIG_ENABLE_TPL are all 1
// (third_party/SVT-AV1/Source/API/EbConfigMacros.h:182-230), so the
// is_global_mv_block gate and the is_intrabc_block term are LIVE here.
// The lookup tables the ported spans consume are carried locally with the
// same citation discipline as the RE8A driver.

#include <cstdint>

namespace motion {
namespace amvp {

// ---------------------------------------------------------------------------
// Constants (each cited to its reference definition)
// ---------------------------------------------------------------------------

// definitions.h:353-354: MI_SIZE_LOG2 = 2, MI_SIZE = 4.
constexpr std::int32_t kMiSizeLog2 = 2;
constexpr std::int32_t kMiSize = 4;  // 1 << kMiSizeLog2

// inter_prediction.h:31.
constexpr std::int32_t kMvBorder = 16 << 3;

// cabac_context_model.h:197-199.
constexpr std::int32_t kMvInUseBits = 14;
constexpr std::int32_t kMvLow = -(1 << kMvInUseBits);
constexpr std::int32_t kMvUpp = 1 << kMvInUseBits;

// mv.h:21.
constexpr std::uint32_t kInvalidMv = 0x80008000;

// definitions.h:1341, :1343, :1344.
constexpr int kMaxMvRefCandidates = 2;
constexpr int kMaxRefMvStackSize = 8;
constexpr int kRefCatLevel = 640;

// definitions.h:1324-1325.
constexpr int kGlobalMvOffset = 3;
constexpr int kRefMvOffset = 4;

// definitions.h:383-384: FRAME_OFFSET_BITS = 5.
constexpr int kMaxFrameDistance = (1 << 5) - 1;

// definitions.h:447-449.
constexpr int kLeastSquaresSamplesMaxBits = 3;
constexpr int kLeastSquaresSamplesMax = 1 << kLeastSquaresSamplesMaxBits;
constexpr int kSamplesArraySize = kLeastSquaresSamplesMax * 2;

// definitions.h:729-731.
constexpr int kMiSizeW8X8 = 2;
constexpr int kMiSizeW16X16 = 4;
constexpr int kMiSizeW64X64 = 16;

// adaptive_mv_pred.c:30-31.
constexpr int kMvrefRows = 3;
constexpr int kMvrefCols = 3;

// inter_prediction.h:35-36.
constexpr int kIntrabcDelayPixels = 256;
constexpr int kIntrabcDelaySb64 = kIntrabcDelayPixels / 64;

// definitions.h:1692; :1726.
constexpr int kWarpedModelPrecBits = 16;
constexpr int kGmTransOnlyPrecDiff = kWarpedModelPrecBits - 3;

// EbSvtAv1Enc.h:134: PredStructure { ALL_INTRA, LOW_DELAY, RANDOM_ACCESS, .. }.
constexpr int kPredStructureRandomAccess = 2;

// ---------------------------------------------------------------------------
// Enum ordinals (definitions.h order; the l7/l10/l16 ports share them)
// ---------------------------------------------------------------------------

// definitions.h:882-909.
enum BlockSize {
    BLOCK_4X4 = 0,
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
    BLOCK_SIZES_ALL,
    BLOCK_INVALID = 255,
};

// definitions.h:1167-1206.
enum PredictionMode {
    DC_PRED = 0,
    V_PRED,
    H_PRED,
    D45_PRED,
    D135_PRED,
    D113_PRED,
    D157_PRED,
    D203_PRED,
    D67_PRED,
    SMOOTH_PRED,
    SMOOTH_V_PRED,
    SMOOTH_H_PRED,
    PAETH_PRED,
    NEARESTMV,
    NEARMV,
    GLOBALMV,
    NEWMV,
    NEAREST_NEARESTMV,
    NEAR_NEARMV,
    NEAREST_NEWMV,
    NEW_NEARESTMV,
    NEAR_NEWMV,
    NEW_NEARMV,
    GLOBAL_GLOBALMV,
    NEW_NEWMV,
    MB_MODE_COUNT,
};

// definitions.h:1357-1386 (frame-type enum): NONE_FRAME = -1, INTRA_FRAME = 0
// ... ALTREF_FRAME = 7, REF_FRAMES = 8 == LAST_BWD_FRAME.
constexpr int kNoneFrame = -1;
constexpr int kIntraFrame = 0;
constexpr int kLastFrame = 1;
constexpr int kLast2Frame = 2;
constexpr int kLast3Frame = 3;
constexpr int kGoldenFrame = 4;
constexpr int kBwdrefFrame = 5;
constexpr int kAltref2Frame = 6;
constexpr int kAltrefFrame = 7;
constexpr int kRefFrames = 8;
constexpr int kLastBwdFrame = 8;
constexpr int kTotalRefsPerFrame = 8;
constexpr int kFwdRefs = 4;
constexpr int kBwdRefs = 3;
constexpr int kTotalUnidirCompRefs = 9;
constexpr int kTotalCompRefs = kFwdRefs * kBwdRefs + kTotalUnidirCompRefs;
constexpr int kModeCtxRefFrames = kTotalRefsPerFrame + kTotalCompRefs;

// definitions.h:911-925.
enum PartitionType {
    PARTITION_NONE = 0,
    PARTITION_HORZ,
    PARTITION_VERT,
    PARTITION_SPLIT,
    PARTITION_HORZ_A,
    PARTITION_HORZ_B,
    PARTITION_VERT_A,
    PARTITION_VERT_B,
    PARTITION_HORZ_4,
    PARTITION_VERT_4,
    EXT_PARTITION_TYPES,
};

// definitions.h:1740-1746.
enum TransformationType { IDENTITY = 0, TRANSLATION = 1, ROTZOOM = 2, AFFINE = 3, TRANS_TYPES };

// ---------------------------------------------------------------------------
// Mv / CandidateMv (mv.h:42-55, verbatim)
// ---------------------------------------------------------------------------

// The nameless struct inside the union is the reference MV's own shape
// (mv.h:42-49); MSVC C4201 fires on it under /WX, so the extension is
// silenced at this one site. Naming the struct would change the field
// access (mv.x / mv.y) - the pragma is the faithful option.
#pragma warning(push)
#pragma warning(disable : 4201)
union Mv {
    struct {
        std::int16_t x;
        std::int16_t y;
    };
    std::uint32_t as_int;  // faster equality tests and copies
};
#pragma warning(pop)

struct CandidateMv {
    Mv this_mv;
    Mv comp_mv;
    std::int32_t weight;
};

// ---------------------------------------------------------------------------
// Carrier structs: mirrors of the consumed reference fields only
// ---------------------------------------------------------------------------

// TileInfo (block_structures.h:27-34): the four mi bounds the port reads.
struct TileInfo {
    std::int32_t mi_row_start;
    std::int32_t mi_row_end;
    std::int32_t mi_col_start;
    std::int32_t mi_col_end;
};

// BlockModeInfo (block_structures.h:36-95): the consumed surface - mode,
// mv[2], ref_frame[2], use_intrabc and the skip/skip_mode bits the mi-map
// mutation quartet (A3) reads/writes (:1462-1464/:1575-1592).
struct BlockModeInfo {
    int mode;
    Mv mv[2];
    int ref_frame[2];
    unsigned use_intrabc : 1;
    std::uint8_t skip;      // block_structures.h:87 (1-bit in the reference; plain byte here)
    std::uint8_t skip_mode; // block_structures.h:92
};

// definitions.h:380: PALETTE_MAX_SIZE = 8.
constexpr std::int32_t kPaletteMaxSize = 8;

// definitions.h:1898-1903 PaletteLumaModeInfo (Y only): the Y-part palette_colors
// (PALETTE_MAX_SIZE) + the palette_size. The port consumes exactly this window.
struct PaletteLumaModeInfo {
    std::uint16_t palette_colors[kPaletteMaxSize];
    std::uint8_t  palette_size;
};

// MbModeInfo (block_structures.h:97-104): block_mi + bsize + partition +
// segment_id + palette_mode_info. The segment_id / palette_mode_info fields are
// the A3 (mi-map mutation quartet) additions - appended after the landed
// block_mi/bsize/partition (append-only; the warped_motion append precedent), so
// the existing consumers (initXd / copyMiMapGrid / getMbmi / warped_motion) are
// unaffected. cdef_strength is NOT consumed by the quartet and stays out.
struct MbModeInfo {
    BlockModeInfo block_mi;
    int bsize;
    int partition;
    std::uint8_t segment_id;
    PaletteLumaModeInfo palette_mode_info;
};

// MacroBlockD (coding_unit.h:61-106 window): every field a ported span reads.
struct MacroBlockD {
    TileInfo tile;
    MbModeInfo** mi;
    std::int32_t mi_stride;
    std::int32_t mi_row;
    std::int32_t mi_col;
    std::int32_t n4_w;
    std::int32_t n4_h;
    std::int32_t n8_w;
    std::int32_t n8_h;
    std::int32_t up_available;
    std::int32_t left_available;
    std::int32_t is_sec_rect;
    std::int32_t mb_to_top_edge;
    std::int32_t mb_to_bottom_edge;
    std::int32_t mb_to_left_edge;
    std::int32_t mb_to_right_edge;
    // S2 (W24): the init_xd window (coding_unit.h:89-90/:103-106) - the
    // neighbor mbmi pointers + the chroma availability flags init_xd writes.
    std::int8_t chroma_up_available;   // coding_unit.h:89
    std::int8_t chroma_left_available;  // coding_unit.h:90
    MbModeInfo* above_mbmi;            // coding_unit.h:103
    MbModeInfo* left_mbmi;             // coding_unit.h:104
    MbModeInfo* chroma_above_mbmi;     // coding_unit.h:105
    MbModeInfo* chroma_left_mbmi;      // coding_unit.h:106
    std::uint8_t ref_mv_count[kModeCtxRefFrames];  // coding_unit.h:85
};

// Av1Common (av1_common.h:58-64): the consumed surface.
struct Av1Common {
    std::int32_t mi_rows;
    std::int32_t mi_cols;
    std::int32_t ref_frame_sign_bias[kRefFrames];
    std::int32_t mi_stride;
};

// WarpedMotionParams (definitions.h:1755-1760): wmtype + wmmat[6] + the int16
// alpha/beta/gamma/delta quad the warped_motion_parameters band-gate logic reads
// (:1817-1822; the l17 twin warped_motion.h:46-54 carries the same quad plus an
// `invalid` byte that span alone consumes). AMVP1 carried only wmtype+wmmat (the
// GM surface consumes those) while the span was parked; S4b appends the quad.
// Append-only - the wmtype/wmmat offsets are unchanged, so the existing gm*
// consumers are unaffected. `invalid` is NOT consumed here and stays out (the
// carrier mirrors consumed fields only).
struct WarpedMotionParams {
    TransformationType wmtype;
    std::int32_t wmmat[6];
    std::int16_t alpha;
    std::int16_t beta;
    std::int16_t gamma;
    std::int16_t delta;
};

// OrderHintInfo (av1_structs.h:79-96): the two fields get_relative_dist reads.
struct OrderHintInfo {
    std::uint8_t enable_order_hint;
    std::uint8_t enable_jnt_comp;
    std::uint8_t enable_ref_frame_mvs;
    std::uint8_t order_hint_bits;
};

// TPL_MV_REF (coding_unit.h:39-42).
struct TplMvRef {
    Mv mfmv0;
    std::uint8_t ref_frame_offset;
};

// The threaded PictureControlSet/FrameHeader/ModeDecisionContext surface
// setup_ref_mv_list + add_tpl_ref_mv + generate_av1_mvp_table consume. One
// named field per consumed reference field:
//   sbSize              <- pcs->scs->seq_header.sb_size (the has_top_right arg)
//   useRefFrameMvs      <- ppcs->frm_hdr.use_ref_frame_mvs
//   allowHighPrecisionMv <- ppcs->frm_hdr.allow_high_precision_mv
//   sb64SqNo4xnGeom     <- ctx->sb64_sq_no4xn_geom
//   tplMvs              <- pcs->tpl_mvs
//   curOrderHint        <- ppcs->cur_order_hint
//   refOrderHints       <- ((EbReferenceObject*)pcs->ref_pic_ptr_array[l][i]
//                          ->object_ptr)->order_hint, [list][ref_idx]
//   orderHintInfo       <- ppcs->scs->seq_header.order_hint_info
struct MvRefSetup {
    int sbSize;
    std::uint8_t useRefFrameMvs;
    std::uint8_t allowHighPrecisionMv;
    std::uint8_t sb64SqNo4xnGeom;
    TplMvRef* tplMvs;
    int curOrderHint;
    int refOrderHints[2][4];
    OrderHintInfo orderHintInfo;
};

// S2 (W24): the init_xd walls, flattened (the AMVP1 carrier precedent).
// XdInitCtx = the ModeDecisionContext window init_xd reads (adaptive_mv_pred
// .c:1039-1045/:1095-1122: the tile, the block origin + geometry, the two
// control flags and the partition shape - nothing else from ctx).
struct XdInitCtx {
    const TileInfo* tile;  // ctx->sb_ptr->tile_info
    std::int32_t blk_org_x;  // ctx->blk_org_x (md_process.h:992, pixels)
    std::int32_t blk_org_y;  // ctx->blk_org_y (pixels)
    int bsize;               // ctx->blk_geom->bsize (BlockSize index)
    std::int32_t bwidth;     // ctx->blk_geom->bwidth (pixels)
    std::int32_t bheight;    // ctx->blk_geom->bheight (pixels)
    std::uint8_t skip_intra;  // ctx->skip_intra
    std::uint8_t inter_intra_comp_ctrls_enabled;  // ctx->inter_intra_comp_ctrls.enabled
    int shape;  // ctx->shape (the kFromShapeToPart index)
};

// MiGrid = the PictureControlSet mi-grid window (pcs.h:304-311), the mi-grid
// flat carrier. init_xd's only pcs reads are mi_stride + the two disallow
// flags; the grid write (mi_grid_base[offset] = mip + mip_offset) goes through
// the caller-owned pointers - the grid belongs to the PCS/MD framework, the
// port writes through, it does not own (the named park at :37-40 resolved).
struct MiGrid {
    MbModeInfo** mi_grid_base;  // pcs.h:304
    MbModeInfo* mip;            // pcs.h:305
    std::int32_t mi_stride;     // pcs.h:307
    std::uint8_t disallow_4x4_all_frames;  // pcs.h:310
    std::uint8_t disallow_8x8_all_frames;  // pcs.h:311
};

// ---------------------------------------------------------------------------
// A3 (mi-map mutation quartet): the lean walls threaded for the two
// non-clean functions (the "walled two" of the quartet) -
//   svt_aom_update_mi_map_enc_dec (:1459-1490)  - BlkStruct window + MiMapCtx + PpcsWindow
//   svt_aom_update_mi_map          (:1541-1592)  - MiGrid + PpcsWindow + BlkStruct window + MiMapCtx
// No full struct ports: each wall carries only the fields the quartet consumes
// (the RE8A DeblockContext precedent). The cross-layer deps (segmentation +
// palette allow) are threaded as caller-supplied dispatch function pointers
// (the S4b precedent - the l7/l13 impl lives in another layer; the production
// caller supplies an adapter, the integration follow-up the lead owns).
// ---------------------------------------------------------------------------

// PaletteInfo (coding_unit.h:182 / definitions.h:1911-1914): the Y-part colors
// the quartet reads (PALETTE_MAX_SIZE) + the palette_size. The reference struct
// carries 3*PALETTE_MAX_SIZE colors (Y+UV) but the quartet only ever copies the
// Y part, so the carrier stays lean (Y part only).
struct PaletteInfo {
    std::uint16_t palette_colors[kPaletteMaxSize];
};

// The FrameHeader window (ppcs->frm_hdr.segmentation_params.segmentation_enabled).
struct FrameHeaderWindow {
    bool segmentation_enabled;  // pcs.h:751 FrameHeader -> segmentation_params.h
};

// The PictureParentControlSet window the quartet reads: palette_level + the
// segmentation_enabled flag. Flattened from ppcs (the L5 PSC precedent).
struct PpcsWindow {
    FrameHeaderWindow frm_hdr;
    int palette_level;          // pcs.h:970 (uint8_t in the reference)
};

// The BlockStruct window the quartet reads/writes (blk_ptr). The port does not
// own it; the caller threads it by reference and the enc_dec path writes
// segment_id through it. av1xd is the MacroBlockD the reference reads
// blk_ptr->av1xd->mi[0] from.
struct BlkStructWindow {
    MacroBlockD* av1xd;                // blk_ptr->av1xd
    bool block_has_coeff;              // blk_ptr->block_has_coeff (1 bit)
    BlockModeInfo block_mi;            // blk_ptr->block_mi
    std::uint8_t segment_id;           // blk_ptr->segment_id (written by the two quartet fns)
    std::uint8_t palette_size[2];      // blk_ptr->palette_size[2] (only [0] is consumed)
    const PaletteInfo* palette_info;   // blk_ptr->palette_info (caller-owned; read when palette_size>0)
};

// The ModeDecisionContext window the quartet reads (blk_org_x/y, blk_geom->bsize,
// encoder_bit_depth, hbd_md, bypass_encdec).
struct MiMapCtx {
    std::uint16_t blk_org_x;        // ctx->blk_org_x
    std::uint16_t blk_org_y;        // ctx->blk_org_y
    std::int32_t bsize;             // ctx->blk_geom->bsize (BlockSize index)
    std::uint8_t encoder_bit_depth; // ctx->encoder_bit_depth
    std::uint8_t hbd_md;            // ctx->hbd_md
    bool bypass_encdec;             // ctx->bypass_encdec
};

// ---------------------------------------------------------------------------
// Lookup tables (exported as data; the full 22-row domain is enumerable)
// ---------------------------------------------------------------------------

// common_utils.c:286-287.
extern const std::uint8_t kBlockSizeWide[BLOCK_SIZES_ALL];
extern const std::uint8_t kBlockSizeHigh[BLOCK_SIZES_ALL];

// common_utils.c:292-293.
extern const std::uint8_t kMiSizeWide[BLOCK_SIZES_ALL];
extern const std::uint8_t kMiSizeHigh[BLOCK_SIZES_ALL];

// inter_prediction.c:32-34.
extern const int kDivMult[32];

// common_utils.c:272-282 from_shape_to_part, the port's PartitionType enum
// values in the reference's shape-index order (S2, W24).
extern const PartitionType kFromShapeToPart[EXT_PARTITION_TYPES];

// ---------------------------------------------------------------------------
// MV primitives
// ---------------------------------------------------------------------------

// mv.h:70-73 clamp_mv.
void clampMv(Mv* mv, std::int32_t minCol, std::int32_t maxCol, std::int32_t minRow, std::int32_t maxRow);

// adaptive_mv_pred.c:49-55.
void clampMvRef(Mv* mv, std::int32_t bw, std::int32_t bh, const MacroBlockD* xd);

// inter_prediction.h:207-213.
void lowerMvPrecision(Mv* mv, int allowHp);

// inter_prediction.h:201-205.
void integerMvPrecision(Mv* mv);

// inter_prediction.h:215-224.
void getMvProjection(Mv* output, Mv ref, int num, int den);

// utility.h:217-223.
int convertToTransPrec(int allowHp, int coor);

// mv.h:40-42 get_block_mv.
Mv getBlockMv(const MbModeInfo& candidate, int whichMv);

// adaptive_mv_pred.c:44-47.
int isInside(const TileInfo& tile, std::int32_t miCol, std::int32_t miRow, std::int32_t row, std::int32_t col);

// adaptive_mv_pred.c:327-329 / :331-333.
std::int32_t findValidRowOffset(const TileInfo& tile, std::int32_t miRow, std::int32_t rowOffset);
std::int32_t findValidColOffset(const TileInfo& tile, std::int32_t miCol, std::int32_t colOffset);

// adaptive_mv_pred.c:335-350.
int getRelativeDist(const OrderHintInfo& oh, int a, int b);

// ---------------------------------------------------------------------------
// Ref-frame maps (inter_prediction.h)
// ---------------------------------------------------------------------------

// inter_prediction.h:487-496 av1_set_ref_frame. rf is the 2-slot out array.
void av1SetRefFrame(int* rf, std::int8_t refFrameType);

// inter_prediction.h:507-509 / :513-515.
std::uint8_t getListIdx(std::uint8_t refType);
std::uint8_t getRefFrameIdx(std::uint8_t refType);

// inter_prediction.h:447-459 av1_ref_frame_type.
std::int8_t av1RefFrameType(const int* rf);

// ---------------------------------------------------------------------------
// The candidate builder
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:57-128.
void addRefMvCandidate(const MbModeInfo& candidate, const int rf[2], std::uint8_t* refmvCount,
                        std::uint8_t* refMatchCount, std::uint8_t* newmvCount, CandidateMv refMvStack[kMaxRefMvStackSize],
                        std::int32_t len, const Mv* gmMvCandidates, const WarpedMotionParams* gmParams,
                        std::int32_t weight);

// adaptive_mv_pred.c:130-184.
void scanRowMbmi(const Av1Common& cm, const MacroBlockD& xd, std::int32_t miCol, const int rf[2],
                 std::int32_t rowOffset, CandidateMv refMvStack[kMaxRefMvStackSize], std::uint8_t* refmvCount,
                 std::uint8_t* refMatchCount, std::uint8_t* newmvCount, const Mv* gmMvCandidates,
                 const WarpedMotionParams* gmParams, std::int32_t maxRowOffset, std::int32_t* processedRows);

// adaptive_mv_pred.c:186-239.
void scanColMbmi(const Av1Common& cm, const MacroBlockD& xd, std::int32_t miRow, const int rf[2],
                 std::int32_t colOffset, CandidateMv refMvStack[kMaxRefMvStackSize], std::uint8_t* refmvCount,
                 std::uint8_t* refMatchCount, std::uint8_t* newmvCount, const Mv* gmMvCandidates,
                 const WarpedMotionParams* gmParams, std::int32_t maxColOffset, std::int32_t* processedCols);

// adaptive_mv_pred.c:241-264.
void scanBlkMbmi(const MacroBlockD& xd, std::int32_t miRow, std::int32_t miCol, const int rf[2],
                 std::int32_t rowOffset, std::int32_t colOffset, CandidateMv refMvStack[kMaxRefMvStackSize],
                 std::uint8_t* refMatchCount, std::uint8_t* newmvCount, const Mv* gmMvCandidates,
                 const WarpedMotionParams* gmParams, std::uint8_t* refmvCount);

// adaptive_mv_pred.c:266-325.
int hasTopRight(int sbSize, const MacroBlockD& xd, std::int32_t miRow, std::int32_t miCol, std::int32_t bs);

// adaptive_mv_pred.c:450-465.
void sortMvpTable(CandidateMv refMvStack[kMaxRefMvStackSize], std::uint8_t* refmvCount);

// adaptive_mv_pred.c:352-447.
int addTplRefMv(const Av1Common& cm, const MvRefSetup& setup, const MacroBlockD& xd, std::int32_t miRow,
                std::int32_t miCol, int refFrame, int blkRow, int blkCol, const Mv* gmMvCandidates,
                std::uint8_t* refmvCount, std::uint8_t twoSymetricRefs, Mv* mvRef0, int curOffset0, int curOffset1,
                CandidateMv refMvStack[kMaxRefMvStackSize], std::int16_t* modeContext);

// adaptive_mv_pred.c:469-648.
void scanRowColLight(const Av1Common& cm, const MacroBlockD& xd, std::int32_t miRow, std::int32_t miCol,
                     const int rf[2], CandidateMv refMvStack[kMaxRefMvStackSize], std::uint8_t* refmvCount,
                     const Mv* gmMvCandidates, std::int32_t maxRowOffset, std::int32_t maxColOffset);

// adaptive_mv_pred.c:651-971. The ModeDecisionContext/PictureControlSet walls
// arrive through MvRefSetup; symmetricRefs is the reference's symteric_refs.
void setupRefMvList(const MvRefSetup& setup, const Av1Common& cm, MacroBlockD& xd, int refFrame,
                    std::uint8_t* refmvCount, CandidateMv refMvStack[kMaxRefMvStackSize], const Mv* gmMvCandidates,
                    const WarpedMotionParams* gmParams, std::int32_t miRow, std::int32_t miCol,
                    std::uint8_t symmetricRefs, Mv* mvRef0, std::int16_t* modeContext);

// ---------------------------------------------------------------------------
// Global-motion MV evaluation
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:973-976 / :978-981.
int blockCenterX(int miCol, int bs);
int blockCenterY(int miRow, int bs);

// adaptive_mv_pred.c:983-1036.
Mv gmGetMotionVectorEnc(const WarpedMotionParams& gm, std::int32_t allowHp, int bsize, std::int32_t miCol,
                        std::int32_t miRow, std::int32_t isInteger);

// ---------------------------------------------------------------------------
// The light inter-mode context
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1128-1136 (named deviation: static INLINE in the
// reference; exported, cdefSign testability precedent).
void countRefMatch(const BlockModeInfo& bmi, int targetRf, std::uint8_t* matchCount, std::uint8_t* newmvCount);

// adaptive_mv_pred.c:1138-1327. Named deviation: the reference writes
// ctx->inter_mode_ctx[ref_frame]; the port returns the value. sbSize is
// pcs->scs->seq_header.sb_size (the has_top_right arg).
std::int16_t computeInterModeCtxLight(const MacroBlockD& xd, const Av1Common& cm, std::int32_t miRow,
                                      std::int32_t miCol, int refFrame, int sbSize);

// adaptive_mv_pred.c:1329-1405. The ref loop driver: refMvStack is the
// ctx->ref_mv_stack array [kModeCtxRefFrames][kMaxRefMvStackSize],
// interModeCtx the ctx->inter_mode_ctx array, refMvCount the xd->ref_mv_count
// array. globalMotion is ppcs->global_motion (kRefFrames entries).
void generateAv1MvpTable(MacroBlockD& xd, const Av1Common& cm, const MvRefSetup& setup,
                         const WarpedMotionParams* globalMotion, std::uint8_t allowHighPrecisionMv,
                         std::uint8_t forceIntegerMv, int bsize, std::uint16_t blkOrgX, std::uint16_t blkOrgY,
                         const int* refFrames, std::uint32_t totRefs, std::uint8_t temporalLayerIndex,
                         bool predRandomAccess, CandidateMv refMvStack[kModeCtxRefFrames][kMaxRefMvStackSize],
                         std::int16_t* interModeCtx, std::uint8_t* refMvCount);

// ---------------------------------------------------------------------------
// The DRL / nearest-near assembly
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1407-1457.
void getAv1MvPredDrl(const CandidateMv refMvStack[kModeCtxRefFrames][kMaxRefMvStackSize], MacroBlockD& xd,
                     int refFrame, std::uint8_t isCompound, int mode, std::uint8_t drlIndex, Mv nearestmv[2],
                     Mv nearmv[2], Mv refMv[2]);

// adaptive_mv_pred.c:2002-2028.
Mv getRefMvFromStack(int refIdx, const int* refFrame, int refMvIdx,
                     const CandidateMv refMvStack[kModeCtxRefFrames][kMaxRefMvStackSize], const MacroBlockD& xd);

// adaptive_mv_pred.c:2030-2038.
void findBestRefMvsFromStack(const CandidateMv refMvStack[kModeCtxRefFrames][kMaxRefMvStackSize],
                             const MacroBlockD& xd, int refFrame, Mv* nearestMv, Mv* nearMv);

// ---------------------------------------------------------------------------
// Warped-motion samples
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1594-1605 (named deviation: static in the reference).
void recordSamples(const MbModeInfo& mbmi, int* pts, int* ptsInref, int rowOffset, int signR, int colOffset,
                   int signC);

// adaptive_mv_pred.c:1610-1750.
std::uint8_t av1FindSamples(const Av1Common& cm, int sbSize, MacroBlockD& xd, int rf0, int* pts, int* ptsInref);

// ---------------------------------------------------------------------------
// Overlappable neighbors
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1830-1862 / :1864-1891 (named deviation: static in the
// reference).
std::uint32_t countOverlappableNbAbove(const Av1Common& cm, MacroBlockD& xd, std::int32_t miCol,
                                       std::uint32_t nbMax);
std::uint32_t countOverlappableNbLeft(const Av1Common& cm, MacroBlockD& xd, std::int32_t miRow,
                                      std::uint32_t nbMax);

// adaptive_mv_pred.c:1893-1906. Named deviation: the reference writes
// blk_ptr->overlappable_neighbors; the port returns the value.
std::uint32_t countOverlappableNeighbors(const Av1Common& cm, MacroBlockD& xd, int bsize, std::int32_t miRow,
                                         std::int32_t miCol);

// inter_prediction.h:242-244.
int isNeighborOverlappable(const MbModeInfo& mbmi);

// inter_prediction.h:378-380.
bool isMotionVariationAllowedBsize(int bsize);

// inter_prediction.h:382-388 (CONFIG_ENABLE_GLOBAL_MOTION=1 in the default tree).
int isGlobalMvBlock(int mode, int bsize, int type);

// adaptive_mv_pred.h:47-49.
bool hasOverlappableCandidates(std::uint32_t overlappableNeighbors);

// common_utils.h:315-320.
bool isChromaReference(int miRow, int miCol, int bsize, int ssX, int ssY);

// inter_prediction.h:226-237.
int checkSbBorder(int miRow, int miCol, int rowOffset, int colOffset);

// ---------------------------------------------------------------------------
// Intrabc DV validity
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1908-2000.
int isDvValid(Mv dv, const MacroBlockD& xd, int miRow, int miCol, int bsize, int mibSizeLog2);

// ---------------------------------------------------------------------------
// S2 (W24): the xd initialization
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1038-1123 svt_aom_init_xd, verbatim (the walls threaded:
// ctx flattened to XdInitCtx, the mi-grid to the MiGrid carrier, xd as the
// MacroBlockD carrier, cm as the Av1Common carrier). The mi-grid write goes
// through the caller-owned mi_grid_base/mip pointers - the port writes through
// the grid, it does not own it (the named park at :37-40 resolved).
void initXd(const XdInitCtx& ctx, const MiGrid& grid, const Av1Common& cm, MacroBlockD* xd);

// ---------------------------------------------------------------------------
// S3 (W24): the mi-map utilities (the clean two of the quartet)
// ---------------------------------------------------------------------------

// adaptive_mv_pred.c:1492-1520 svt_copy_mi_map_grid_c, verbatim (pure: the
// grid of MbModeInfo* pointers, target = mi_grid_ptr[0], copied in 1/2/4-wide
// column runs per num_cols). The mi_grid_ptr array is caller-owned.
void copyMiMapGrid(MbModeInfo** mi_grid_ptr, std::uint32_t mi_stride, std::uint8_t num_rows,
                   std::uint8_t num_cols);

// adaptive_mv_pred.c:1522-1539 get_mbmi, verbatim (the pcs window is the MiGrid
// carrier; the mip-offset formula mirrors init_xd :1086-1090). Writes the grid
// cell through the caller-owned mi_grid_base, returns the MbModeInfo*.
MbModeInfo* getMbmi(const MiGrid& grid, std::uint32_t blk_org_x, std::uint32_t blk_org_y);

// ---------------------------------------------------------------------------
// S4 (W24): the warped-motion sample cache (init_wm_samples)
// ---------------------------------------------------------------------------

// The per-reference-frame sample cache ctx->wm_sample_info[i] (the AMVP1 park
// "wm_sample_info wall"). SAMPLES_ARRAY_SIZE = 16 (definitions.h:447-449:
// LEAST_SQUARES_SAMPLES_MAX_BITS 3 -> MAX 8 -> *2), already landed as
// kSamplesArraySize (:105).
struct WmSampleInfo {
    std::int32_t num;
    std::int32_t pts[kSamplesArraySize];
    std::int32_t pts_inref[kSamplesArraySize];
};

// The pcs/ctx window init_wm_samples reads, flattened (the AMVP1 carrier
// precedent). av1_cm and av1xd arrive as the landed carriers (passed separately);
// the rest are flat scalars/pointers. No pcs/BlkStruct/ctx in the carrier.
struct WmInitCtx {
    std::uint8_t allow_warped_motion;      // pcs->ppcs->frm_hdr.allow_warped_motion
    int bsize;                             // ctx->blk_geom->bsize
    std::uint32_t overlappable_neighbors;  // ctx->blk_ptr->overlappable_neighbors
    std::uint32_t tot_ref_frame_types;     // ctx->tot_ref_frame_types
    const std::int8_t* ref_frame_type_arr; // ctx->ref_frame_type_arr (MvReferenceFrame)
    int sb_size;                           // pcs->scs->seq_header.sb_size
};

// adaptive_mv_pred.c:1752-1774 svt_aom_init_wm_samples, verbatim (the walls
// threaded: the pcs/ctx window to WmInitCtx, av1_cm/av1xd to the landed
// carriers, wm_sample_info to the caller-owned array). Every dep (av1FindSamples
// /av1SetRefFrame/isMotionVariationAllowedBsize/hasOverlappableCandidates) is
// landed in this layer - no cross-threading needed (the wm_sample_info wall
// resolves; the park reason at :41-42 is repaired).
void initWmSamples(const WmInitCtx& ctx, const Av1Common& cm, MacroBlockD& xd, WmSampleInfo* wm_sample_info);

// ---------------------------------------------------------------------------
// S4b (W24): warped_motion_parameters - the dispatch-threaded warped-motion seam
// ---------------------------------------------------------------------------

// The deps svt_aom_select_samples + svt_find_projection are ported in l17_inter
// (warped_motion.cpp:446 selectSamples / :292 findProjection), but l5 cannot link
// l17 (cross-layer wall), so they arrive as caller-supplied function pointers
// (the S1/MeFnDispatch precedent). The dispatch types use the l5 carriers; the
// l17 functions carry separate l17_inter types, so the production caller supplies
// an adapter bridging them (the integration follow-up the lead owns - NOT a W24
// blocker; the l5 function ports with l5-typed dispatch params and is
// coverage-complete once landed).
using SelectSamplesFn = std::uint8_t (*)(Mv, std::int32_t*, std::int32_t*, int, BlockSize);
using FindProjectionFn = bool (*)(int, const std::int32_t*, const std::int32_t*, BlockSize, Mv,
                                  WarpedMotionParams*, int, int);

// adaptive_mv_pred.c:1776-1827 svt_aom_warped_motion_parameters, verbatim (the
// walls threaded: ctx->wm_sample_info[ref_frame] -> the WmSampleInfo array +
// refFrame index, ctx->blk_ptr->av1xd -> MacroBlockD, blk_geom -> flat
// bsize/bwidth/bheight; select_samples/find_projection -> dispatch params). No
// pcs/BlkStruct/ctx in any carrier. The reference's assert(ref_frame <
// TOTAL_REFS_PER_FRAME) is a debug-only contract check; the port carries no live
// asserts (the amvp.cpp convention), so it is a comment at the call site.
bool warpedMotionParameters(const WmSampleInfo* wmSampleInfo, const MacroBlockD& xd, Mv mv, int bsize,
                            int bwidth, int bheight, int refFrame, WarpedMotionParams* wmParams,
                            std::uint8_t* numSamples, std::uint16_t lowerBandTh, std::uint16_t upperBandTh,
                            bool shutApprox, SelectSamplesFn selectSamples, FindProjectionFn findProjection);

// ---------------------------------------------------------------------------
// A3 (mi-map mutation quartet): the two walled functions of the quartet
// (svt_copy_mi_map_grid_c + get_mbmi landed in W24 as copyMiMapGrid / getMbmi
// and are NOT re-ported here). The cross-layer deps (segmentation + palette allow)
// are threaded as dispatch function pointers (the S4b precedent).
// ---------------------------------------------------------------------------

// The segmentation dispatch seam (adaptive_mv_pred.c:25 / :4843). The reference
// takes (pcs, xd, x, y, &cdf_num); the lean port threads the xd + origin + cdf_num
// (the pcs-dependence stays in the caller-side adapter that bridges to l7).
using GetSpatialSegPredictionFn = int (*)(const MacroBlockD& xd, std::uint32_t blk_org_x,
                                         std::uint32_t blk_org_y, int* cdf_num);

// The segmentation map-update dispatch seam (adaptive_mv_pred.c:27 / :4843).
using UpdateSegmentationMapFn = void (*)(BlockSize bsize, std::uint32_t blk_org_x,
                                         std::uint32_t blk_org_y, std::uint8_t segment_id);

// The palette-allow dispatch seam (mode_decision.c:3384; the port threads the
// flattened palette_level + the BlockSize the reference reads).
using AllowPaletteFn = int (*)(int allow_palette, BlockSize bsize);

// adaptive_mv_pred.c:1459-1490 svt_aom_update_mi_map_enc_dec, verbatim (the walls
// threaded: blk_ptr -> BlkStructWindow&, ctx -> MiMapCtx, pcs -> PpcsWindow, the
// segmentation deps -> dispatch params). Updates only the top-left mi block of the
// partition. The palette-colors memcpy is the only 10-bit/8-bit-MD branch.
void updateMiMapEncDec(BlkStructWindow& blk, const MiMapCtx& ctx, const PpcsWindow& ppcs,
                       GetSpatialSegPredictionFn getSpatialSegPrediction,
                       UpdateSegmentationMapFn updateSegmentationMap);

// adaptive_mv_pred.c:1541-1592 svt_aom_update_mi_map, verbatim (the walls threaded:
// pcs -> MiGrid + PpcsWindow, blk_ptr -> BlkStructWindow&, ctx -> MiMapCtx; the
// segmentation/palette deps -> dispatch params). Composes the in-layer
// copyMiMapGrid for the trailing grid write (:1591). The reference's
// assert(IMPLIES(blk_ptr->block_mi.is_interintra_used, block_mi->ref_frame[1] ==
// INTRA_FRAME)) at :1576 is a debug-only contract check (the amvp.cpp convention:
// no live asserts); it is carried as a comment at the call site.
void updateMiMap(const MiGrid& grid, const PpcsWindow& ppcs, BlkStructWindow& blk,
                 const MiMapCtx& ctx, const PartitionType part, const BlockSize bsize,
                 const int mi_row, const int mi_col,
                 GetSpatialSegPredictionFn getSpatialSegPrediction,
                 UpdateSegmentationMapFn updateSegmentationMap,
                 AllowPaletteFn allowPalette);

}  // namespace amvp
}  // namespace motion
