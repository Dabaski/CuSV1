// l16_rdo P2-7b - the inter fast-cost family (rd_cost.c) + its supporting
// predicates. Reference spans: third_party/SVT-AV1/Source/Lib/Codec/
//   rd_cost.c :643-:779 estimate_ref_frame_type_bits
//             :783-:847 get_compound_mode_rate
//             :849-:866 svt_aom_get_switchable_rate
//             :870-:1003 av1_inter_fast_cost_light
//             :1005-:1202 svt_aom_inter_fast_cost
//   product_coding_loop.c :7947-:7978 estimate_ref_frames_num_bits
//   entropy_coding.c :1575-:1596 svt_aom_is_nontrans_global_motion
//                    :1159-:1195 svt_aom_motion_mode_allowed
//   rd_cost.h :71-:83 av1_is_interp_needed_md; :85-:89 av1_drl_ctx
//
// Carrier design (struct-free, reference field names): InterCostCtx is the
// ModeDecisionContext/blk_ptr/BlockGeom surface; InterCostPcs is the
// PictureControlSet/PictureParentControlSet/SequenceControlSet/FrameHeader
// surface; InterCostCand/InterCostCandBuf are ModeDecisionCandidate and
// ModeDecisionCandidateBuffer. The nmv cost tables arrive through the landed
// l16 NmvRateCtx carrier fields (md_rate_est_ctx->nmv_vec_cost and
// nmvcoststack in the reference). full_lambda_md / fast_lambda_md arrive as
// the lambda argument (the reference fast-cost signature).
//
// Oracle: compiled-SVT G2 section 11 rows (tools/golden_gen/main_rdo.c
// emit_inter_cost over svt_rdo_gen.c), replayed in test_rdo_golden.cpp.
#pragma once

#include <cstdint>

#include "inter_ctx.h"
#include "md_slices2.h"
#include "rate_est.h"

namespace l16_rdo {

// ---------------------------------------------------------------------------
// Carriers.
// ---------------------------------------------------------------------------

// The FrameHeader surface the cost reads (av1_structs.h:427-...; the
// consumed fields per read site).
struct InterCostFrmHdr {
    ReferenceMode reference_mode;         // get_compound_mode_rate / estimate_ref_frames_num_bits
    std::int32_t interpolation_filter;    // InterpFilter (fast cost IFS gate)
    std::uint8_t is_motion_mode_switchable;
    std::uint8_t force_integer_mv;
    std::uint8_t allow_warped_motion;
    std::uint8_t allow_screen_content_tools;
    std::uint8_t skip_mode_flag;          // skip_mode_params.skip_mode_flag
    // P3-7c: the fields svt_aom_update_stats reads (av1_structs.h:427-...; the
    // segmentation params ride the same frame-header block).
    std::uint8_t segmentationEnabled;     // segmentation_params.segmentation_enabled
    std::uint8_t segIdPreSkip;            // segmentation_params.seg_id_pre_skip
    std::uint8_t allow_high_precision_mv; // allow_high_precision_mv
    std::uint8_t allow_intrabc;           // allow_intrabc (the intrabc gate)
};

// PictureControlSet / PictureParentControlSet / SequenceControlSet surface.
struct InterCostPcs {
    const InterCostFrmHdr* frm_hdr;
    const InterSeqHeader* seq_header;                    // ppcs->scs->seq_header
    std::int32_t gm_wmtype[TOTAL_REFS_PER_FRAME_MV];     // ppcs->global_motion[rf].wmtype
    std::uint32_t cur_order_hint;                        // ppcs->cur_order_hint
    std::uint32_t ref_order_hint[REFS_PER_FRAME_MV];     // ppcs->ref_order_hint[0..6]
};

// The ModeDecisionContext / blk_ptr / BlockGeom surface the cost reads.
struct InterCostCtx {
    const MdRateEstimationContext* md_rate_est_ctx;
    const std::int32_t* nmvVecCost;            // md_rate_est_ctx->nmv_vec_cost
    const std::int32_t* const* nmvCostStack;   // md_rate_est_ctx->nmvcoststack
    InterBlockMi* mbmi;                        // blk_ptr->av1xd->mi[0]->block_mi (written by the ref helpers)
    InterCtxXd* xd;                            // blk_ptr->av1xd
    BlockSize bsize;                           // ctx->blk_geom->bsize
    std::uint32_t blkWidth;                    // ctx->blk_geom->bwidth
    std::uint32_t blkHeight;                   // ctx->blk_geom->bheight
    std::uint8_t skip_mode_ctx;
    std::int16_t inter_mode_ctx[MODE_CTX_REF_FRAMES_MV];
    std::uint8_t approx_inter_rate;
    std::uint64_t estimate_ref_frames_num_bits[MODE_CTX_REF_FRAMES_MV];
    std::int32_t ifs_level;                    // ctx->ifs_ctrls.level (IfsLevel)
    std::int32_t is_inter_ctx;
    std::uint32_t overlappable_neighbors;      // blk_ptr->overlappable_neighbors
    std::uint8_t tot_ref_frame_types;
    MvReferenceFrame ref_frame_type_arr[MODE_CTX_REF_FRAMES_MV];
    CandidateMv ref_mv_stack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
};

// ModeDecisionCandidate / ModeDecisionCandidateBuffer surface.
struct InterCostCand {
    InterBlockMi block_mi;
    Mv pred_mv[2];
    bool skip_mode_allowed;
    std::uint8_t drl_index;
};
struct InterCostCandBuf {
    const InterCostCand* cand;
    std::uint64_t fast_luma_rate;
    std::uint64_t fast_chroma_rate;
};

// ---------------------------------------------------------------------------
// The two pcs-wall predicates (entropy_coding.c :1575-1596, :1159-1195) and
// the MD interp-needed predicate (rd_cost.h :71-83).
// ---------------------------------------------------------------------------

// svt_aom_is_nontrans_global_motion (entropy_coding.c:1575-1596). The
// CONFIG_ENABLE_GLOBAL_MOTION guard is live = 1 in the pinned build. The
// reference's `MIN(mi_size_wide[bsize], mi_size_high[bsize]) < 2` is
// equivalent to MIN(block_size_wide, block_size_high) < 8 (mi_size = px/4).
bool isNontransGlobalMotion(const InterBlockMi* blockMi, BlockSize bsize, const std::int32_t* gmWmtype);

// av1_is_interp_needed_md (rd_cost.h:71-83).
bool isInterpNeededMd(const InterBlockMi* blockMi, BlockSize bsize, const std::int32_t* gmWmtype);

// svt_aom_motion_mode_allowed (entropy_coding.c:1159-1195) over the pcs
// carrier; the CONFIG_ENABLE_OBMC / CONFIG_ENABLE_WARP guards are live = 1.
MotionMode motionModeAllowed(const InterCostPcs* pcs, std::uint16_t numProjRef,
                             std::uint32_t overlappableNeighbors, BlockSize bsize, std::int32_t rf0,
                             std::int32_t rf1, PredictionMode mode);

// ---------------------------------------------------------------------------
// The fast-cost family.
// ---------------------------------------------------------------------------

// svt_aom_get_switchable_rate (rd_cost.c:849-866).
std::int32_t getSwitchableRate(const InterBlockMi* blockMi, const InterCostPcs* pcs, const InterCostCtx* ctx,
                               bool enableDualFilter);

// get_compound_mode_rate (rd_cost.c:783-847): the masked-compound / jnt-comp
// / wedge / diffwtd rate. Writes ctx->mbmi->ref_frame and returns the rate.
std::uint32_t getCompoundModeRate(const InterCostPcs* pcs, InterCostCtx* ctx, const InterCostCand* cand,
                                  BlockSize bsize);

// estimate_ref_frame_type_bits (rd_cost.c:643-779): the reference-frame
// signaling rate for one ref_frame_type (single or compound). Writes
// ctx->mbmi->ref_frame.
std::uint64_t estimateRefFrameTypeBits(InterCostCtx* ctx, std::uint8_t refFrameType, bool isCompound);

// estimate_ref_frames_num_bits (product_coding_loop.c:7947-7978): fills
// ctx->estimate_ref_frames_num_bits for every entry of
// ctx->ref_frame_type_arr (plus the compound-inter reference-mode bits when
// reference_mode == REFERENCE_MODE_SELECT and MIN(bwidth, bheight) >= 8).
void estimateRefFramesNumBits(InterCostCtx* ctx, const InterCostPcs* pcs);

// av1_inter_fast_cost_light (rd_cost.c:870-1003): the approximate arm.
std::uint64_t av1InterFastCostLight(InterCostCtx* ctx, const InterCostPcs* pcs, InterCostCandBuf* candBf,
                                    std::uint64_t lambda, std::uint64_t lumaDistortion);

// svt_aom_inter_fast_cost (rd_cost.c:1005-1202): the full fast cost; routes
// to the light arm when ctx->approx_inter_rate is nonzero.
std::uint64_t svtAomInterFastCost(InterCostCtx* ctx, const InterCostPcs* pcs, InterCostCandBuf* candBf,
                                  std::uint64_t lambda, std::uint64_t lumaDistortion);

}  // namespace l16_rdo
