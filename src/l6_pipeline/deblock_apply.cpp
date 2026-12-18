// P5-3a: the deblock-application glue implementation. See deblock_apply.h
// for the contract. The l10 surface (pickFilterLevelByQ, loopFilterInit,
// loopFilterFrame) is the 1:1 port of deblocking_filter.c:1016-1104, :82-97
// and :684-710; loopFilterFrame runs loopFilterFrameInit FIRST (:690), so
// the lvl tables refresh before any walk.
#include "deblock_apply.h"

#include <utility.h>

#include <deblock_driver.h>
#include <rc_arith.h>

#include <cstddef>
#include <vector>

namespace pipeline {

bool applyDeblockToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width,
                          int height, int yStride, int cStride, int qindex,
                          std::int32_t levelsOut[4]) {
    if (y == nullptr || u == nullptr || v == nullptr || levelsOut == nullptr) return false;
    if (width <= 0 || height <= 0 || (width & 3) || (height & 3)) return false;
    if (yStride < width || cStride < width / 2) return false;

    // The reference level pick: q = svt_aom_ac_quant_qtx(qindex, 0, bd)
    // threaded as `q`; no reference rows (single-frame keyframe).
    l10_filters::deblock::PickQParams pq{};
    pq.isKeyFrame = true;
    pq.inputResolution = 0;  // the key guess is resolution-independent
    pq.boosted = false;
    pq.doY = true;           // me_based_dlf_skip parked -> no skip
    pq.doUv = true;
    pq.bitDepth = 8;
    pq.refs = nullptr;
    pq.refCount = 0;
    const std::int32_t q = l15_rc::acQuantQtx(qindex, 0, 8);
    l10_filters::deblock::pickFilterLevelByQ(pq, q, levelsOut);

    // The uniform 64x64 NONE-leaf grid: every MI BLOCK_64X64, txDepth 0,
    // DC_PRED, no segmentation, no skip (the pinned keyframe walk's coding
    // state; the generic-grid walk's per-leaf state is the P5-3b+ wiring).
    // The driver reads miGrid as a FLAT pointer array indexed
    // [miRow * miStride + miCol] (deblock_driver.cpp:593-595, the
    // SbFixture gPtrs[i] = &gCells[i] contract), so the pointer rows are
    // laid out flat with stride miCols.
    const int miCols = width / 4;
    const int miRows = height / 4;
    const std::size_t cellCount = static_cast<std::size_t>(miCols) * miRows;
    std::vector<l10_filters::deblock::DeblockMi> cells(cellCount);
    for (l10_filters::deblock::DeblockMi& c : cells) {
        c.bsize = l14_utility::BLOCK_64X64;
        c.mode = 0;  // DC_PRED
        c.refFrame0 = 0;
        c.txDepth = 0;
        c.segmentId = 0;
        c.skip = false;
    }
    std::vector<const l10_filters::deblock::DeblockMi*> ptrs(cellCount);
    for (std::size_t i = 0; i < cellCount; ++i) ptrs[i] = &cells[i];

    l10_filters::deblock::LfFrameParams hdr{};
    l10_filters::deblock::LfInfoN lfi{};
    l10_filters::deblock::loopFilterInit(hdr, lfi);
    hdr.filterLevel[0] = levelsOut[0];
    hdr.filterLevel[1] = levelsOut[1];
    hdr.filterLevelU = levelsOut[2];
    hdr.filterLevelV = levelsOut[3];
    hdr.sharpnessLevel = 0;  // scs->static_config.sharpness default
    // deltaLfPresent/deltaLfMulti/segmentationEnabled stay false (the
    // pre-P5 header surface carries none of them).

    l10_filters::deblock::DeblockContext ctx{};
    ctx.hdr = hdr;
    ctx.lfi = lfi;
    ctx.miGrid = ptrs.data();
    ctx.miStride = miCols;
    ctx.currDeltaLf = nullptr;
    ctx.sbSizePx = 64;
    ctx.is16bit = false;
    ctx.superresOrResize = false;
    ctx.frameWidth = width;
    ctx.frameHeight = height;
    ctx.encoderBitDepth = 8;

    std::uint8_t* bufs[3] = {y, u, v};
    int strides[3] = {yStride, cStride, cStride};
    l10_filters::deblock::loopFilterFrame(bufs, strides, 8, ctx, width, height, 0, 3, true);
    return true;
}

}  // namespace pipeline