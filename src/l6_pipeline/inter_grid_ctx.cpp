// l6_pipeline P2-11 - shared 2x2 searched-grid context helpers (see the header).
#include "inter_grid_ctx.h"

#include <cstring>

namespace pipeline {
namespace gridctx {

void gridAmvp(const GridAmvpInput& in, GridAmvpOutput* out) {
    if (out == nullptr) return;
    *out = GridAmvpOutput{};

    motion::amvp::Av1Common cm{};
    cm.mi_rows = in.miRows;
    cm.mi_cols = in.miCols;
    cm.mi_stride = in.miStride;
    for (int i = 0; i < motion::amvp::kRefFrames; ++i) cm.ref_frame_sign_bias[i] = 0;

    motion::amvp::MacroBlockD xd{};
    xd.tile.mi_row_start = 0;
    xd.tile.mi_row_end = in.miRows;
    xd.tile.mi_col_start = 0;
    xd.tile.mi_col_end = in.miCols;
    xd.mi = &in.grid[in.miRow * in.miStride + in.miCol];
    xd.mi_stride = in.miStride;
    xd.mi_row = in.miRow;
    xd.mi_col = in.miCol;
    xd.n4_w = in.leafMi;
    xd.n4_h = in.leafMi;
    xd.n8_w = in.leafMi;
    xd.n8_h = in.leafMi;
    xd.up_available = (in.miRow > 0) ? 1 : 0;
    xd.left_available = (in.miCol > 0) ? 1 : 0;
    xd.is_sec_rect = 0;
    // true mb edges in 1/8 pel (set_mi_row_col av1_common_int.h:1361-1364):
    // left -px*8, right (64 - px - bwidth)*8, top -py*8, bottom
    // (64 - py - bheight)*8 on the 64x64 P2 cell; bwidth = bheight = leafMi*4.
    const int bwidth = in.leafMi * 4;
    xd.mb_to_left_edge = -in.blkOrgX * 8;
    xd.mb_to_right_edge = (64 - in.blkOrgX - bwidth) * 8;
    xd.mb_to_top_edge = -in.blkOrgY * 8;
    xd.mb_to_bottom_edge = (64 - in.blkOrgY - bwidth) * 8;
    xd.above_mbmi = (in.miRow > 0) ? in.grid[(in.miRow - 1) * in.miStride + in.miCol] : nullptr;
    xd.left_mbmi = (in.miCol > 0) ? in.grid[in.miRow * in.miStride + in.miCol - 1] : nullptr;
    std::memset(xd.ref_mv_count, 0, sizeof(xd.ref_mv_count));

    motion::amvp::WarpedMotionParams gmParams[8];
    for (int i = 0; i < 8; ++i) {
        gmParams[i] = motion::amvp::WarpedMotionParams{};
        gmParams[i].wmtype = motion::amvp::IDENTITY;
        for (int k = 0; k < 6; ++k) gmParams[i].wmmat[k] = 0;
    }
    // P4-12m: the frame-level model for LAST_FRAME (slot 1). The reference
    // encoder fills empty ref-MV stack slots with the global MV
    // (adaptive_mv_pred.c lines 644-646); without it a fresh tile's NEARESTMV
    // candidate carries (0,0) while the decoder predicts at the global MV.
    if (in.gmWmtype != 0) {
        gmParams[motion::amvp::kLastFrame].wmtype =
            (motion::amvp::TransformationType)in.gmWmtype;
        for (int k = 0; k < 6; ++k)
            gmParams[motion::amvp::kLastFrame].wmmat[k] = in.gmWmmat[k];
    }

    motion::amvp::MvRefSetup setup{};
    setup.sbSize = in.sbSize;
    setup.useRefFrameMvs = 0;
    setup.allowHighPrecisionMv = in.allowHighPrecisionMv;
    setup.sb64SqNo4xnGeom = 0;
    setup.tplMvs = nullptr;
    setup.curOrderHint = 0;
    for (int l = 0; l < 2; ++l)
        for (int i = 0; i < 4; ++i) setup.refOrderHints[l][i] = 0;
    setup.orderHintInfo.enable_order_hint = 0;
    setup.orderHintInfo.enable_jnt_comp = 0;
    setup.orderHintInfo.enable_ref_frame_mvs = 0;
    setup.orderHintInfo.order_hint_bits = 0;

    const int refFrames[1] = {motion::amvp::kLastFrame};
    motion::amvp::generateAv1MvpTable(xd, cm, setup, gmParams, in.allowHighPrecisionMv, 0, in.bsize,
                                      (std::uint16_t)in.blkOrgX, (std::uint16_t)in.blkOrgY, refFrames, 1, 0,
                                      false, out->stack, out->modeCtx, out->count);
}

std::uint8_t drlCtx(const motion::amvp::CandidateMv* stack, int refIdx) {
    return stack[refIdx].weight >= kRefCatLevel
        ? (stack[refIdx + 1].weight >= kRefCatLevel ? 0 : 1)
        : (stack[refIdx + 1].weight < kRefCatLevel ? 2 : 0);
}

void drlContexts(const GridAmvpOutput& mvp, int refFrame, int mode, std::int8_t drlCtxOut[2],
                 std::int8_t drlCtxNearOut[2]) {
    drlCtxOut[0] = -1;
    drlCtxOut[1] = -1;
    drlCtxNearOut[0] = -1;
    drlCtxNearOut[1] = -1;
    const motion::amvp::CandidateMv* const stack = &mvp.stack[refFrame][0];
    const int count = (int)mvp.count[refFrame];
    const bool newMv =
        mode == (int)motion::amvp::NEWMV || mode == (int)motion::amvp::NEW_NEWMV;
    const bool nearMv = mode == (int)motion::amvp::NEARMV || mode == (int)motion::amvp::NEAR_NEARMV ||
                        mode == (int)motion::amvp::NEAR_NEWMV || mode == (int)motion::amvp::NEW_NEARMV;
    if (newMv) {
        for (int idx = 0; idx < 2; ++idx) {
            if (count > idx + 1) drlCtxOut[idx] = (std::int8_t)drlCtx(stack, idx);
        }
    }
    if (nearMv) {
        for (int idx = 1; idx < 3; ++idx) {
            if (count > idx + 1) drlCtxNearOut[idx - 1] = (std::int8_t)drlCtx(stack, idx);
        }
    }
}

}  // namespace gridctx
}  // namespace pipeline
