// l6_pipeline P2-11 - shared 2x2 searched-grid context helpers.
//
// The per-leaf AMVP table / mode context and the DRL context helper shared by
// the searched decision driver (inter_decision.cpp) and the searched emission
// walk (inter_emission.cpp). The bodies are the landed l5/l16 spans:
//   - gridAmvp: svt_aom_generate_av1_mvp_table (adaptive_mv_pred.c:1329-1405)
//     over the extent-filled l5 MbModeInfo owner grid, single reference LAST
//     (the same rule the decoder applies to its decoded neighbour grid);
//     produces the ref-MV stack, ref_mv_count and inter_mode_ctx that the
//     l16 fast cost and the l7 writers read.
//   - drlCtx: av1_drl_ctx (rd_cost.h:85-89), the DRL context the encoder
//     stores in blk->drl_ctx (:3779-3798) and write_drl_idx consumes.
// The header includes only l5's amvp.h (no l7/l16 headers) so both the
// l16-aware driver TU and the l7-aware emission TU can include it.
#pragma once

#include <cstdint>

#include <amvp.h>

namespace pipeline {
namespace gridctx {

// REF_CAT_LEVEL (definitions.h:1345; the l16 twin REF_CAT_LEVEL_MD).
constexpr int kRefCatLevel = 640;

struct GridAmvpInput {
    motion::amvp::MbModeInfo** grid;  // 16x16 owner-pointer grid (frame mi grid)
    std::int32_t miRows;              // 16
    std::int32_t miCols;              // 16
    std::int32_t miStride;            // 16
    std::int32_t miRow;               // leaf origin mi row
    std::int32_t miCol;               // leaf origin mi col
    std::int32_t leafMi;              // leaf width/height in mi units (8 / 16)
    int bsize;                        // reference BlockSize enum (BLOCK_32X32 / BLOCK_64X64)
    std::int32_t blkOrgX;             // leaf origin in pixels
    std::int32_t blkOrgY;
    int sbSize;                       // seq_header.sb_size (BLOCK_64X64)
    std::uint8_t allowHighPrecisionMv;
    // P4-12m: frame-level global-motion model for LAST_FRAME (ref slot 1);
    // wmtype 0 = identity. gridAmvp seeds gmParams[1] with it so the reference
    // MV stack fills unused nearest/near slots with the global MV, matching
    // the decoder's setup_ref_mv_list (aom mvref_common.c lines 776-784).
    std::int32_t gmWmtype;
    std::int32_t gmWmmat[6];
};

struct GridAmvpOutput {
    motion::amvp::CandidateMv stack[motion::amvp::kModeCtxRefFrames][motion::amvp::kMaxRefMvStackSize];
    std::uint8_t count[motion::amvp::kModeCtxRefFrames];
    std::int16_t modeCtx[motion::amvp::kModeCtxRefFrames];
};

// svt_aom_generate_av1_mvp_table for the single reference LAST_FRAME over the
// owner-pointer grid: fills stack/count/modeCtx for every ref-frame type (the
// single-ref entry is index LAST_FRAME = 1).
void gridAmvp(const GridAmvpInput& in, GridAmvpOutput* out);

// av1_drl_ctx (rd_cost.h:85-89): stack[idx] / stack[idx+1] weights against
// REF_CAT_LEVEL. idx + 1 must be within the stack extent (callers bound by
// ref_mv_count > idx + 1 and the 8-entry stack has a zeroed tail).
std::uint8_t drlCtx(const motion::amvp::CandidateMv* stack, int refIdx);

// The blk->drl_ctx[2] / blk->drl_ctx_near[2] the encoder stores for the
// winning candidate (mode_decision.c:3779-3798): for NEWMV (single ref) idx
// 0/1 -> av1_drl_ctx(stack, idx) when ref_mv_count > idx + 1 else -1; for the
// near modes (have_nearmv_in_inter_mode) idx 1/2 -> av1_drl_ctx(stack, idx)
// when ref_mv_count > idx + 1 else -1, stored at [idx-1]. Both arrays start
// as -1 (write_drl_idx skips the -1 slots).
void drlContexts(const GridAmvpOutput& mvp, int refFrame, int mode, std::int8_t drlCtxOut[2],
                 std::int8_t drlCtxNearOut[2]);

}  // namespace gridctx
}  // namespace pipeline
