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

// P5-3d: recompute the forced keyframe partition tree into a per-MI luma
// block-size grid. The tree is the keyframe walk's deterministic contract
// (encodeKeyframeGridNode: "64/16 -> NONE iff both halves in frame; 32 ->
// SPLIT; an incomplete 16 splits into 8x8 leaves"). For a 64x64 frame this
// yields a single BLOCK_64X64 leaf (the P5-3a uniform grid, unchanged); for
// partial-edge geometries (e.g. 176x144) the 16x16 leaves at the frame
// boundary give the deblock walk filterable 16-px coding-block edges, and
// incomplete 16x16 nodes split into BLOCK_8X8 leaves.
// l14 BlockSize order (definitions.h:883-905): BLOCK_8X8=3, BLOCK_16X16=6,
// BLOCK_32X32=9, BLOCK_64X64=12.
static void keyframeTreeWalk(int width, int height, int miCols, int miRows, std::vector<int>& out,
                             int px, int py, int size, const int* leafTxDepth = nullptr,
                             int leafTxCount = 0, int* leafCounter = nullptr,
                             std::vector<int>* txOut = nullptr) {
    if (px >= width || py >= height) return;  // the node's own walk guard
    // The walk's leaf rule (encodeKeyframeGridNode, pipeline.cpp:3083-3090):
    // hasRows = (py + half) < H, hasCols = (px + half) < W with half = size/2;
    // leafHere = (size == 64 && hasRows && hasCols) ||
    // (size == 16 && hasRows && hasCols) || size == 8. A partial right/bottom
    // 64x64 whose MIDPOINT is in frame is still a 64x64 NONE leaf (clipped to
    // the visible frame), NOT a split - this is the exact condition the emitted
    // partition tree (and so the decoder) uses.
    const int half = size / 2;
    const bool leaf = (size == 64 && (px + half) < width && (py + half) < height) ||
                      (size == 16 && (px + half) < width && (py + half) < height) ||
                      size == 8;
    if (leaf) {
        const int bs = (size == 64) ? 12 : (size == 32) ? 9 : (size == 16) ? 6 : 3;
        int depth = 0;
        if (leafTxDepth != nullptr && leafCounter != nullptr) {
            const int idx = (*leafCounter)++;
            depth = (idx < leafTxCount) ? leafTxDepth[idx] : 0;
        }
        const int mr1 = (py + size) / 4, mc1 = (px + size) / 4;
        for (int mr = py / 4; mr < mr1 && mr < miRows; ++mr)
            for (int mc = px / 4; mc < mc1 && mc < miCols; ++mc) {
                out[static_cast<std::size_t>(mr) * miCols + mc] = bs;
                if (txOut != nullptr)
                    (*txOut)[static_cast<std::size_t>(mr) * miCols + mc] = depth;
            }
        return;
    }
    keyframeTreeWalk(width, height, miCols, miRows, out, px, py, half, leafTxDepth,
                     leafTxCount, leafCounter, txOut);
    keyframeTreeWalk(width, height, miCols, miRows, out, px + half, py, half, leafTxDepth,
                     leafTxCount, leafCounter, txOut);
    keyframeTreeWalk(width, height, miCols, miRows, out, px, py + half, half, leafTxDepth,
                     leafTxCount, leafCounter, txOut);
    keyframeTreeWalk(width, height, miCols, miRows, out, px + half, py + half, half, leafTxDepth,
                     leafTxCount, leafCounter, txOut);
}

void keyframeTreeMiBsize(int width, int height, std::vector<int>& out) {
    const int miRows = height / 4;
    const int miCols = width / 4;
    out.assign(static_cast<std::size_t>(miCols) * miRows, 6);
    const int sbCols = (width + 63) / 64, sbRows = (height + 63) / 64;
    for (int r = 0; r < sbRows; ++r)
        for (int c = 0; c < sbCols; ++c)
            keyframeTreeWalk(width, height, miCols, miRows, out, c * 64, r * 64, 64);
}

bool applyDeblockToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width,
                          int height, int yStride, int cStride, int qindex,
                          std::int32_t levelsOut[4],
                          const l10_filters::deblock::DlfWalls* meSkipWalls,
                          const DeblockBlockInfo* blocks, int blockCols, int blockRows,
                          int chroma444, int chroma422, const int* leafTxDepth,
                          int leafTxCount) {
    if (y == nullptr || u == nullptr || v == nullptr || levelsOut == nullptr) return false;
    if (width <= 0 || height <= 0 || (width & 3) || (height & 3)) return false;
    const int cw = chroma444 ? width : width / 2;
    if (yStride < width || cStride < cw) return false;

    // The reference level pick: q = svt_aom_ac_quant_qtx(qindex, 0, bd)
    // threaded as `q`; no reference rows (single-frame keyframe).
    l10_filters::deblock::PickQParams pq{};
    l10_filters::deblock::DlfWalls defaultWalls{};
    defaultWalls.intraSlice = true;
    defaultWalls.isKeyFrame = true;
    const l10_filters::deblock::DlfWalls* walls = meSkipWalls ? meSkipWalls : &defaultWalls;
    bool doY = true;
    bool doUv = true;
    // svt_av1_pick_filter_level_by_q (deblocking_filter.c:1078-1087):
    // me_based_dlf_skip(pcs, 0, &do_y, &do_uv) zeroes the luma/chroma guess
    // before the clamp.
    l10_filters::deblock::meBasedDlfSkip(*walls, 0, &doY, &doUv);
    pq.isKeyFrame = walls->isKeyFrame;
    pq.inputResolution = walls->inputResolution;
    pq.boosted = walls->boosted;
    pq.doY = doY;
    pq.doUv = doUv;
    pq.refs = walls->refLevels;
    pq.refCount = walls->refLevelCount;
    pq.bitDepth = 8;
    const std::int32_t q = l15_rc::acQuantQtx(qindex, 0, 8);
    l10_filters::deblock::pickFilterLevelByQ(pq, q, levelsOut);

    // P5-3d: the mi-grid is rebuilt from the forced keyframe partition tree
    // (every MI's coding-block size), not a uniform BLOCK_64X64 fill - for a
    // 64x64 frame that reduces to the single-leaf uniform grid (P5-3a
    // unchanged), and for partial-edge geometries it carries the 16x16 leaf
    // boundaries. txDepth 0 / DC_PRED / no segmentation / no skip (the
    // keyframe walk's coding state). The driver reads miGrid as a FLAT
    // pointer array indexed [miRow * miStride + miCol]
    // (deblock_driver.cpp:593-595, the SbFixture gPtrs[i] = &gCells[i]
    // contract), so the pointer rows are laid out flat with stride miCols.
    const int miCols = width / 4;
    const int miRows = height / 4;
    const std::size_t cellCount = static_cast<std::size_t>(miCols) * miRows;
    std::vector<int> bsize;
    keyframeTreeMiBsize(width, height, bsize);
    // P3-9b: per-MI chosen luma tx depth from the keyframe walk's per-leaf
    // depths (keyframeGridLeafCount entries in tree order).
    std::vector<int> miTxDepth;
    if (leafTxDepth != nullptr) {
        if (leafTxCount <= 0) return false;
        miTxDepth.assign(cellCount, 0);
        int counter = 0;
        const int sbCols = (width + 63) / 64, sbRows = (height + 63) / 64;
        for (int r = 0; r < sbRows; ++r)
            for (int c = 0; c < sbCols; ++c)
                keyframeTreeWalk(width, height, miCols, miRows, bsize, c * 64, r * 64, 64,
                                 leafTxDepth, leafTxCount, &counter, &miTxDepth);
        if (counter != leafTxCount) return false;
    }
    std::vector<l10_filters::deblock::DeblockMi> cells(cellCount);
    for (std::size_t i = 0; i < cellCount; ++i) {
        cells[i].bsize = bsize[i];
        cells[i].mode = 0;  // DC_PRED
        cells[i].refFrame0 = 0;
        cells[i].txDepth = miTxDepth.empty() ? 0 : miTxDepth[i];
        cells[i].segmentId = 0;
        cells[i].skip = false;
    }
    if (blocks != nullptr) {
        if (blockCols <= 0 || blockRows <= 0 || blockCols * 64 != width ||
            blockRows * 64 != height)
            return false;
        for (int mr = 0; mr < miRows; ++mr)
            for (int mc = 0; mc < miCols; ++mc) {
                const int bt = (mr / 16) * blockCols + (mc / 16);
                const DeblockBlockInfo& bi = blocks[bt];
                auto& cell = cells[static_cast<std::size_t>(mr) * miCols + mc];
                cell.bsize = 12;  // BLOCK_64X64
                cell.mode = bi.mode;
                cell.refFrame0 = bi.refFrame0;
                cell.txDepth = bi.txDepth;
                cell.skip = bi.skip;
            }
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
    ctx.chromaSubsamplingX = chroma444 ? 0 : 1;
    ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1;

    std::uint8_t* bufs[3] = {y, u, v};
    int strides[3] = {yStride, cStride, cStride};
    l10_filters::deblock::loopFilterFrame(bufs, strides, 8, ctx, width, height, 0, 3, true);
    return true;
}

bool applyDeblockToRecon10(std::uint16_t* y, std::uint16_t* u, std::uint16_t* v, int width,
                           int height, int yStride, int cStride, int qindex,
                           std::int32_t levelsOut[4],
                           const DeblockBlockInfo* blocks, int blockCols, int blockRows,
                           int chroma444, int chroma422, int bitDepth) {
    if (y == nullptr || u == nullptr || v == nullptr || levelsOut == nullptr) return false;
    if (width <= 0 || height <= 0 || (width & 3) || (height & 3)) return false;
    const int cw = chroma444 ? width : width / 2;
    if (yStride < width || cStride < cw) return false;

    l10_filters::deblock::PickQParams pq{};
    l10_filters::deblock::DlfWalls defaultWalls{};
    defaultWalls.intraSlice = true;
    defaultWalls.isKeyFrame = true;
    bool doY = true;
    bool doUv = true;
    l10_filters::deblock::meBasedDlfSkip(defaultWalls, 0, &doY, &doUv);
    pq.isKeyFrame = defaultWalls.isKeyFrame;
    pq.inputResolution = defaultWalls.inputResolution;
    pq.boosted = defaultWalls.boosted;
    pq.doY = doY;
    pq.doUv = doUv;
    pq.refs = defaultWalls.refLevels;
    pq.refCount = defaultWalls.refLevelCount;
    pq.bitDepth = bitDepth;
    const std::int32_t q = l15_rc::acQuantQtx(qindex, 0, bitDepth);
    l10_filters::deblock::pickFilterLevelByQ(pq, q, levelsOut);

    const int miCols = width / 4;
    const int miRows = height / 4;
    const std::size_t cellCount = static_cast<std::size_t>(miCols) * miRows;
    std::vector<int> bsize;
    keyframeTreeMiBsize(width, height, bsize);
    std::vector<l10_filters::deblock::DeblockMi> cells(cellCount);
    for (std::size_t i = 0; i < cellCount; ++i) {
        cells[i].bsize = bsize[i];
        cells[i].mode = 0;
        cells[i].refFrame0 = 0;
        cells[i].txDepth = 0;
        cells[i].segmentId = 0;
        cells[i].skip = false;
    }
    if (blocks != nullptr) {
        if (blockCols <= 0 || blockRows <= 0 || blockCols * 64 != width ||
            blockRows * 64 != height)
            return false;
        for (int mr = 0; mr < miRows; ++mr)
            for (int mc = 0; mc < miCols; ++mc) {
                const int bt = (mr / 16) * blockCols + (mc / 16);
                const DeblockBlockInfo& bi = blocks[bt];
                auto& cell = cells[static_cast<std::size_t>(mr) * miCols + mc];
                cell.bsize = 12;  // BLOCK_64X64
                cell.mode = bi.mode;
                cell.refFrame0 = bi.refFrame0;
                cell.txDepth = bi.txDepth;
                cell.skip = bi.skip;
            }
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
    hdr.sharpnessLevel = 0;

    l10_filters::deblock::DeblockContext ctx{};
    ctx.hdr = hdr;
    ctx.lfi = lfi;
    ctx.miGrid = ptrs.data();
    ctx.miStride = miCols;
    ctx.currDeltaLf = nullptr;
    ctx.sbSizePx = 64;
    ctx.is16bit = true;
    ctx.superresOrResize = false;
    ctx.frameWidth = width;
    ctx.frameHeight = height;
    ctx.encoderBitDepth = bitDepth;
    ctx.chromaSubsamplingX = chroma444 ? 0 : 1;
    ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1;

    std::uint8_t* bufs[3] = {reinterpret_cast<std::uint8_t*>(y),
                              reinterpret_cast<std::uint8_t*>(u),
                              reinterpret_cast<std::uint8_t*>(v)};
    int strides[3] = {yStride, cStride, cStride};
    l10_filters::deblock::loopFilterFrame(bufs, strides, bitDepth, ctx, width, height, 0, 3, true);
    return true;
}

}  // namespace pipeline
