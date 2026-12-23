// l16_rdo A4M-14..17 - the mode_decision.c small shells + the two big drivers.
// Reference spans: third_party/SVT-AV1/Source/Lib/Codec/mode_decision.c
//   :647-:651 mode_decision_cand_bf_dctor        (3 nb)
//   :653-:659 mode_decision_scratch_cand_bf_dctor (8 nb)
//   :665-:686 svt_aom_mode_decision_cand_bf_ctor (13 nb)
//   :689-:735 svt_aom_mode_decision_scratch_cand_bf_ctor (37 nb)
//   :3005-:3009 assert_release               (5 nb)
//   :3011-:3161 intra_bc_search             (119 nb)
//   :3752-:3870 svt_aom_product_full_mode_decision_light_pd1 (95 nb)
//
// Carrier design (the RE8A DeblockContext / A4M-1 precedent): the consumed
// reference structs travel as lean carriers with the reference field names;
// bodies verbatim. The cand_bf ctor/dctor pair mirrors the reference's
// EB_NEW/EB_DELETE allocation chain with plain heap allocations on the
// scratch path only (the cand path borrows, exactly as the reference's
// borrowed pred/rec_coeff/quant/residual/recon).
#pragma once

#include <cstdint>

#include "md_slices2.h"   // Mv, MvLimits, CandidateMv, InterBlockMi helpers
#include "inter_ctx.h"    // InterBlockMi, hasSecondRef, isInterBlock, haveNearmvInInterMode
#include "rate_est.h"     // BlockSize, PredictionMode, txSizeWide/High, isInterMode, maxUvTxsize
#include "amvp.h"         // l5 MacroBlockD (the DV-validity + ref-mv-count window)
#include "motion_search.h"// SearchCtx, SearchSiteConfig, MeshPattern, setMvSearchRange,
                          // fullPixelSearch, intrabcHashSearch, hashTable types
#include "hash_motion.h"  // HashTable

namespace l16_rdo {

// ---------------------------------------------------------------------------
// A4M-14: the cand_bf pair (mode_decision.c:647-:735).
// ---------------------------------------------------------------------------

// EB_EIGHT_BIT / EB_TEN_BIT / EB_SIXTEEN_BIT / EB_THIRTYTWO_BIT (EbSvtAv1Formats.h:102-106).
constexpr std::int32_t kEbEightBit = 8;
constexpr std::int32_t kEbTenBit = 10;
constexpr std::int32_t kEbSixteenBit = 16;
constexpr std::int32_t kEbThirtyTwoBit = 32;

// EB_YUV420 (EbSvtAv1Formats.h:110, the enum's second value).
constexpr std::int32_t kEbYuv420 = 1;

// PICTURE_BUFFER_DESC_FULL_MASK (pic_buffer_desc.h:28-31): Y | Cb | Cr.
constexpr std::uint32_t kPictureBufferDescFullMask = 7;

// EbPictureBufferDescInitData (pic_buffer_desc.h:234-249), the consumed fields.
struct CandPictureDescInitData {
    std::uint32_t maxWidth;         // :236
    std::uint32_t maxHeight;        // :237
    std::int32_t bitDepth;          // :238
    std::int32_t colorFormat;       // :239
    std::uint32_t bufferEnableMask; // :240
    std::int32_t border;            // :241
    bool splitMode;                 // :242
    bool is16bitPipeline;           // :243
};

// EbPictureBufferDesc mirror (pic_buffer_desc.h:33-...): the consumed surface
// is the init data + the liveness flag the scratch dctor clears.
struct CandPictureDesc {
    CandPictureDescInitData init;
    bool alive;                     // false once the scratch dctor runs
};

// ModeDecisionCandidateBuffer mirror (mode_decision.h:63-95), the consumed
// surface (the ctor/dctor fields; the fast_cost/full_cost/full_cost_ssim
// pointers are the shared cost-array slots).
struct CandBf {
    void (*dctor)(CandBf*);
    void* cand;                             // ModeDecisionCandidate* (NULL at ctor)
    CandPictureDesc* pred;
    CandPictureDesc* residual;
    CandPictureDesc* recCoeff;
    CandPictureDesc* quant;
    CandPictureDesc* recon;
    std::uint64_t* fastCost;
    std::uint64_t* fullCost;
    std::uint64_t* fullCostSsim;
};

// EB_ErrorNone (object.h:18, = 0).
constexpr std::int32_t kCandBfErrorNone = 0;

// mode_decision_cand_bf_dctor (mode_decision.c:647-:651): the candidate
// buffer owns nothing (pred/rec_coeff/quant are borrowed; residual/recon are
// shared with the MD context).
void modeDecisionCandBfDctor(CandBf* p);

// mode_decision_scratch_cand_bf_dctor (mode_decision.c:653-:659): deletes the
// five children the scratch ctor allocated.
void modeDecisionScratchCandBfDctor(CandBf* p);

// svt_aom_mode_decision_cand_bf_ctor (mode_decision.c:665-:686): wires the
// borrowed children + the shared cost-array slots; dctor = the no-op dctor.
std::int32_t modeDecisionCandBfCtor(CandBf* buffer_ptr, CandPictureDesc* pred,
                                    CandPictureDesc* rec_coeff, CandPictureDesc* quant,
                                    CandPictureDesc* temp_residual, CandPictureDesc* temp_recon_ptr,
                                    std::uint64_t* fast_cost, std::uint64_t* full_cost,
                                    std::uint64_t* full_cost_ssim);

// svt_aom_mode_decision_scratch_cand_bf_ctor (mode_decision.c:689-:735):
// allocates the five children (pred/residual/rec_coeff/quant/recon) with the
// per-role init data.
std::int32_t modeDecisionScratchCandBfCtor(CandBf* buffer_ptr, std::uint8_t sb_size,
                                           std::int32_t max_bitdepth);

// ---------------------------------------------------------------------------
// A4M-15: assert_release (mode_decision.c:3005-:3009).
// ---------------------------------------------------------------------------

// The reference's SVT_LOG is a no-op under the pinned build (CONFIG_LOG_QUIET
// = 1, EbConfigMacros.h:39-40); the port threads the log wall as an
// injectable callback so the statement predicate is testable (the l15_rc
// log-wall precedent).
void assertRelease(std::int32_t statement, void (*logFn)(const char* msg));

// ---------------------------------------------------------------------------
// A4M-16: intra_bc_search (mode_decision.c:3011-:3161).
// ---------------------------------------------------------------------------

// MI_SIZE (definitions.h:354) / AOM_INTERP_EXTEND (definitions.h:355).
constexpr std::int32_t kMiSize = 4;
constexpr std::int32_t kAomInterpExtend = 4;
// RD_EPB_SHIFT (definitions.h:463-464, = 6).
constexpr std::int32_t kRdEpbShift = 6;
// INVALID_MV (mv.h:60, = 0x7fffffff).
constexpr std::uint32_t kInvalidMv = 0x80008000;

// IntrabcMotionDirection (definitions.h:2166-2171, verbatim order).
enum IntrabcMotionDirection {
    IBC_MOTION_ABOVE = 0,
    IBC_MOTION_LEFT,
    IBC_MOTION_DIRECTIONS,
};

// MAX_PLANES (definitions.h:246).
constexpr std::int32_t kMaxPlanes = 3;

// The hash-value buffer size (hash_motion.h:50: AOM_BUFFER_SIZE_FOR_BLOCK_HASH
// = 64). Not carried - the l5 getBlockHashValue twin uses a local buffer.
constexpr std::int32_t kAomBufferSizeForBlockHash = 64;

// The scs/pcs/ctx walls intra_bc_search reads. The xd wall is the l5
// motion::amvp::MacroBlockD carrier (the isDvValid DV-validity gate + the ref-mv-count
// reads), threaded through by reference.
struct IntraBcSearchCtx {
    // ModeDecisionContext walls
    std::uint8_t hbdMd;                        // ctx->hbd_md (SVT_EFFECTIVE_HBD_MD = identity)
    std::uint32_t fullLambdaMd[2];             // ctx->full_lambda_md[EB_8_BIT_MD / EB_10_BIT_MD]
    std::uint8_t approxInterRate;              // ctx->approx_inter_rate
    const std::int32_t* nmvVecCost;            // md_rate_est_ctx->nmv_vec_cost
    const std::int32_t* const* mvCostStack;    // md_rate_est_ctx->nmvcoststack
    BlockSize bsize;                           // ctx->blk_geom->bsize
    motion::amvp::CandidateMv refMvStack[motion::amvp::kModeCtxRefFrames][motion::amvp::kMaxRefMvStackSize];  // ctx->ref_mv_stack
    // pcs walls
    const Yv12Lite* curBuf;                    // the linked 8-bit yv12 config
    std::int32_t miRows;                       // ppcs->av1_cm->mi_rows
    std::int32_t miCols;                       // ppcs->av1_cm->mi_cols
    std::uint8_t searchDir;                    // ppcs->intrabc_ctrls.search_dir
    std::uint32_t exhaustiveMeshThresh;        // ppcs->intrabc_ctrls.exhaustive_mesh_thresh
    std::int32_t meshSearchMvDiffThreshold;    // ppcs->intrabc_ctrls.mesh_search_mv_diff_threshold
    const motion::MeshPattern* meshPatterns;   // ppcs->intrabc_ctrls.mesh_patterns
    std::uint8_t maxBlockSizeHash;             // ppcs->intrabc_ctrls.max_block_size_hash
    const motion::HashTable* hashTable;        // pcs->hash_table
    std::int32_t baseQIdx;                     // frm_hdr->quantization_params.base_q_idx
    int sadPerBit;                             // svt_aom_get_sad_per_bit(base_q_idx, 0) - threaded scalar
    // scs walls
    std::int32_t sbSizeLog2;                   // scs->seq_header.sb_size_log2
    std::int32_t sbMiSize;                     // scs->seq_header.sb_mi_size
    // the xd wall
    const motion::amvp::MacroBlockD* xd;               // blk_ptr->av1xd
    // the search-site config for the diamond search
    const motion::SearchSiteConfig* ssCfg;     // pcs->ss_cfg
    // the search-function walls (AomVarianceFnPtr -> the l5 consumed members)
    motion::SadFn sdf;                         // fn_ptr->sdf
    motion::SadMultiDFn sdx4df;                // fn_ptr->sdx4df
    motion::VarianceFn vf;                     // fn_ptr->vf
    // the assert_release log wall
    void (*logFn)(const char* msg);
};

// intra_bc_search (mode_decision.c:3011-:3161). The dv candidates are appended
// to dv_cand[*num_dv_cand..] and *num_dv_cand is incremented; the caller owns
// the output array. The ref_mv_stack write lands on c.refMvStack[INTRA_FRAME][0].
void intraBcSearch(IntraBcSearchCtx& c, motion::Mv* dv_cand, std::uint8_t* num_dv_cand);

// ---------------------------------------------------------------------------
// A4M-17: svt_aom_product_full_mode_decision_light_pd1
// (mode_decision.c:3752-:3870).
// ---------------------------------------------------------------------------

// The TxSize ordinals (definitions.h:955-974, the 19-shape order; the landed
// l16_rdo TXS_* constants live in rate_est.h).
constexpr std::int32_t kLightPd1Tx4x4 = 0;

// BlkStruct window (the consumed fields; reference field names).
struct LightPd1Blk {
    InterBlockMi blockMi;           // blk_ptr->block_mi (the BlkStruct copy)
    std::uint8_t txDepth;           // blk_ptr->block_mi.tx_depth
    std::uint64_t totalRate;        // blk_ptr->total_rate
    std::uint8_t drlIndex;          // blk_ptr->drl_index
    std::int32_t predmv[2];         // blk_ptr->predmv[0/1].as_int
    std::int16_t interModeCtx;      // blk_ptr->inter_mode_ctx
    std::int8_t drlCtx[2];          // blk_ptr->drl_ctx[0/1]
    std::int8_t drlCtxNear[2];      // blk_ptr->drl_ctx_near[0/1]
    std::uint8_t paletteSize[2];    // blk_ptr->palette_size[0/1]
    std::uint8_t blockHasCoeff;     // blk_ptr->block_has_coeff
    std::uint16_t cntNzCoeff;       // blk_ptr->cnt_nz_coeff
    std::uint16_t yHasCoeff;        // blk_ptr->y_has_coeff
    std::uint8_t uHasCoeff;         // blk_ptr->u_has_coeff
    std::uint8_t vHasCoeff;         // blk_ptr->v_has_coeff
    std::int32_t txType;            // blk_ptr->tx_type[0]
    std::int32_t txTypeUv;          // blk_ptr->tx_type_uv
    std::uint8_t quantDcY;          // blk_ptr->quant_dc.y[0]
    std::uint8_t quantDcU;          // blk_ptr->quant_dc.u[0]
    std::uint8_t quantDcV;          // blk_ptr->quant_dc.v[0]
    std::uint16_t eobY;             // blk_ptr->eob.y[0]
    std::uint16_t eobU;             // blk_ptr->eob.u[0]
    std::uint16_t eobV;             // blk_ptr->eob.v[0]
};

// The ModeDecisionCandidate window the body reads.
struct LightPd1Cand {
    InterBlockMi blockMi;           // cand->block_mi
    std::uint8_t txDepth;           // cand->block_mi.tx_depth
    Mv predMv[2];                   // cand->pred_mv[0/1]
    std::uint8_t drlIndex;          // cand->drl_index
    bool skipModeAllowed;           // cand->skip_mode_allowed
    std::int32_t transformType;     // cand->transform_type[0]
    std::int32_t transformTypeUv;   // cand->transform_type_uv
};

// The ModeDecisionCandidateBuffer window the body reads/writes.
struct LightPd1CandBf {
    LightPd1Cand* cand;
    std::uint64_t totalRate;        // cand_bf->total_rate
    std::uint8_t blockHasCoeff;     // cand_bf->block_has_coeff
    std::uint16_t cntNzCoeff;       // cand_bf->cnt_nz_coeff
    std::uint16_t yHasCoeff;        // cand_bf->y_has_coeff
    std::uint8_t uHasCoeff;         // cand_bf->u_has_coeff
    std::uint8_t vHasCoeff;         // cand_bf->v_has_coeff
    std::uint8_t quantDcY;          // cand_bf->quant_dc.y[0]
    std::uint8_t quantDcU;          // cand_bf->quant_dc.u[0]
    std::uint8_t quantDcV;          // cand_bf->quant_dc.v[0]
    std::uint16_t eobY;             // cand_bf->eob.y[0]
    std::uint16_t eobU;             // cand_bf->eob.u[0]
    std::uint16_t eobV;             // cand_bf->eob.v[0]
    // the bypass-encdec arm's quantized-coeff buffers (quant->y/u/v_buffer)
    std::int32_t* quantYBuffer;     // cand_bf->quant->y_buffer
    std::int32_t* quantUBuffer;     // cand_bf->quant->u_buffer
    std::int32_t* quantVBuffer;     // cand_bf->quant->v_buffer
};

// The ModeDecisionContext + pcs window the body reads/writes.
struct LightPd1Ctx {
    // ctx walls
    std::uint8_t bypassEncdec;      // ctx->bypass_encdec
    BlockSize bsize;                // ctx->blk_geom->bsize
    const std::int16_t* interModeCtx;   // ctx->inter_mode_ctx[av1_ref_frame_type]
    const CandidateMv** refMvStack;   // ctx->ref_mv_stack[29] (a pointer to the 29-entry slot array)
    const std::uint8_t* refMvCount;     // blk_ptr->av1xd->ref_mv_count[av1_ref_frame_type]
    // the pcs walls
    std::int32_t interpolationFilter;  // pcs->ppcs->frm_hdr.interpolation_filter (the assert gate)
    // the bypass-encdec arm: the quantized-coeff target planes for sb_index.
    std::int32_t codedAreaSb;       // ctx->coded_area_sb (mutated)
    std::int32_t codedAreaSbUv;     // ctx->coded_area_sb_uv (mutated)
    std::int32_t* quantizedCoeffY;  // enc_dec_ptr->quantized_coeff[sb_index]->y_buffer
    std::int32_t* quantizedCoeffU;  // ...->u_buffer
    std::int32_t* quantizedCoeffV;  // ...->v_buffer
};

// svt_aom_product_full_mode_decision_light_pd1 (mode_decision.c:3752-:3870).
// Writes the BlkStruct window out and mutates cand_bf->y/u/v_has_coeff and
// ctx->coded_area_sb/coded_area_sb_uv in place.
void productFullModeDecisionLightPd1(LightPd1Ctx* ctx, LightPd1CandBf* cand_bf, LightPd1Blk* out);

}  // namespace l16_rdo
