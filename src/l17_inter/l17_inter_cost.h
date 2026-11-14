#pragma once

#include <cstdint>
#include <cstdlib>

#include "inter_prediction.h"
#include "enc_prediction.h"
#include "warped_motion.h"

namespace l17_inter {

// --- Ported from global_me.c / global_me_cost.c / enc_warped_motion.c / enc_inter_prediction.c ---

// Upscale the translation parameters by 2 or 4, because the search is done
// on a down-sampled version of the source picture.
// Reference: global_me.c:305
void upscaleWmParams(WarpedMotionParams* wmParams, uint8_t scaleFactor);

// Compute cost of GM parameters.
// Reference: global_me_cost.c:24
int32_t gmGetParamsCost(const WarpedMotionParams* gm, const WarpedMotionParams* refGm, int allowHp);

// Compute warp error between the reference and the current frame.
// Reference: enc_warped_motion.c:77
int64_t warpError(WarpedMotionParams* wm, const uint8_t* ref, int width, int height, int stride, uint8_t* dst,
                  int pCol, int pRow, int pWidth, int pHeight, int pStride, int subsamplingX, int subsamplingY,
                  uint8_t chessRefn, int64_t bestError);

} // namespace l17_inter

