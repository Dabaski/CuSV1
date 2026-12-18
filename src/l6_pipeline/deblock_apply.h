// P5-3a: the deblock-application glue for the keyframe recon. The l10
// filter kernels and the level pick are landed and oracle-tested (l10);
// this file is the encode-loop wiring the reference runs at
// enc_dec_process.c:3116-3147: pick the levels by Q, fill the frame-header
// + context surface from a uniform 64x64 NONE-leaf grid, run the frame
// walk in place, and hand the picked levels back for the frame header.
#pragma once

#include <cstdint>

namespace pipeline {

// Apply loop deblocking in place to a reconstructed 4:2:0 frame (8-bit).
//
// Levels: pickFilterLevelByQ over q = acQuantQtx(qindex, 0, 8) (the
// reference's svt_aom_ac_quant_qtx input, deblocking_filter.c:1016-1104),
// single-frame keyframe with no reference rows (the zero-ref quirk keeps
// the min at its MAX_LOOP_FILTER init, so the guess path survives).
// Grid: every MI is BLOCK_64X64 (l14 definitions.h:883-905 order), txDepth
// 0 (TX_64X64 luma / TX_32X32 chroma), DC_PRED, no segmentation, no skip -
// the uniform 64x64 NONE-leaf keyframe walk. Sharpness 0, delta-lf and
// segmentation off (the header surface does not carry them yet).
// levelsOut receives filterLevel[4] = {Y0, Y1, U, V} for the frame header.
// Returns false on a null/out-of-range argument. 4:2:0 only; mono and the
// non-uniform generic-grid walk are named follow-ups (P5-3b+).
bool applyDeblockToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width,
                          int height, int yStride, int cStride, int qindex,
                          std::int32_t levelsOut[4]);

}  // namespace pipeline