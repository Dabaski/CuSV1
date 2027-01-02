// P5-3a/P5-3d: the deblock-application glue for the keyframe recon. The l10
// filter kernels and the level pick are landed and oracle-tested (l10);
// this file is the encode-loop wiring the reference runs at
// enc_dec_process.c:3116-3147: pick the levels by Q, fill the frame-header
// + context surface from the keyframe partition tree, run the frame walk in
// place, and hand the picked levels back for the frame header.
#pragma once

#include <cstdint>
#include <vector>

namespace l10_filters {
namespace deblock {
struct DlfWalls;
}
}  // namespace l10_filters

namespace pipeline {

// Optional per-64x64-block coding info for low-delay P frames (one entry per
// 64x64 tile in raster order, mirroring the deblock mi-grid fields).
struct DeblockBlockInfo {
    int mode;
    int refFrame0;
    int txDepth;
    bool skip;
};

// P5-3d: the forced keyframe partition tree (encodeKeyframeGridNode,
// pipeline.cpp:3079-3116: "64 -> NONE iff (px+half)<W && (py+half)<H with
// half=size/2; 32 -> SPLIT; 16 -> NONE") recomputed into a per-MI luma
// block-size grid (l14 BlockSize order: BLOCK_16X16=6, BLOCK_32X32=9,
// BLOCK_64X64=12), row-major (miRow * miCols + miCol), miCols = width/4.
// A partial right/bottom 64x64 whose MIDPOINT is in frame is a 64x64 NONE
// leaf (clipped to the visible frame), NOT a split - the exact condition the
// emitted partition tree (and so the decoder) uses. Exposed for the
// regression test that pins the partial-edge leaf condition.
void keyframeTreeMiBsize(int width, int height, std::vector<int>& out);

// Apply loop deblocking in place to a reconstructed 4:2:0 frame (8-bit).
//
// Levels: pickFilterLevelByQ over q = acQuantQtx(qindex, 0, 8) (the
// reference's svt_aom_ac_quant_qtx input, deblocking_filter.c:1016-1104),
// single-frame keyframe with no reference rows (the zero-ref quirk keeps
// the min at its MAX_LOOP_FILTER init, so the guess path survives).
// Grid: keyframeTreeMiBsize(width, height) - the forced partition tree's
// per-MI block size, txDepth 0, DC_PRED, no segmentation, no skip. For a
// 64x64 frame that is a single BLOCK_64X64 leaf (the P5-3a uniform grid);
// for partial-edge geometries it carries the 64x64 / 16x16 leaf boundaries
// the walk filters. Sharpness 0, delta-lf and segmentation off (the header
// surface does not carry them yet).
// levelsOut receives filterLevel[4] = {Y0, Y1, U, V} for the frame header.
// Returns false on a null/out-of-range argument. 4:2:0, 4:4:4 (trailing
// chroma444 = 1: full-size U/V planes, chroma subsampling 0/0), 4:2:2
// (trailing chroma422 = 1: half-width/full-height U/V planes, subsampling
// 1/0) or monochrome (dummy chroma scratch may be supplied for monochrome,
// whose output is ignored).
// P3-9b: optional per-leaf chosen luma tx depth (keyframeGridLeafCount entries
// in leaf raster/DFS order) fills each leaf's MI cells' txDepth for the
// keyframe tree; nullptr keeps every cell at txDepth 0. When blocks is
// non-null the per-64x64-tile low-delay P override still wins.
bool applyDeblockToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width,
                          int height, int yStride, int cStride, int qindex,
                          std::int32_t levelsOut[4],
                          const l10_filters::deblock::DlfWalls* meSkipWalls = nullptr,
                          const DeblockBlockInfo* blocks = nullptr, int blockCols = 0,
                          int blockRows = 0, int chroma444 = 0, int chroma422 = 0,
                          const int* leafTxDepth = nullptr, int leafTxCount = 0);

// 10-bit twin of applyDeblockToRecon8 (uint16_t planes, strides in samples).
// The optional per-64x64-tile DeblockBlockInfo override supplies the decided
// P-frame mode/ref/txDepth/skip on the low-delay P surface; nullptr keeps the
// keyframe tree mi-grid.
bool applyDeblockToRecon10(std::uint16_t* y, std::uint16_t* u, std::uint16_t* v, int width,
                           int height, int yStride, int cStride, int qindex,
                           std::int32_t levelsOut[4],
                           const DeblockBlockInfo* blocks = nullptr, int blockCols = 0,
                           int blockRows = 0, int chroma444 = 0, int chroma422 = 0,
                           int bitDepth = 10);

}  // namespace pipeline
