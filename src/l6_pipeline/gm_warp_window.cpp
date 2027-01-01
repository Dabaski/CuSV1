// P4-12q: 8-bit 4:4:4/4:2:2 ROTZOOM leaf prediction (windowed warp on Y/U/V).
// See gm_warp_window.h.
#include "gm_warp_window.h"

#include <enc_prediction.h>
#include <warped_motion.h>

namespace pipeline {

bool predictGmWarpWindowQ8(const pixels::Plane& refY, const pixels::Plane& refU,
                           const pixels::Plane& refV, int gmBorder, int wmtype,
                           const int wmmat[6], int chroma444, int chroma422,
                           pixels::Plane& reconY, pixels::Plane& reconU,
                           pixels::Plane& reconV) {
    if (gmBorder <= 0) return false;
    const int ssX = chroma444 ? 0 : 1;
    const int ssY = (chroma444 || chroma422) ? 0 : 1;
    const int cw = chroma444 ? 64 : 32;
    const int ch = (chroma444 || chroma422) ? 64 : 32;
    const int frameW = 64 + 2 * gmBorder;
    const int frameH = 64 + 2 * gmBorder;
    l17_inter::WarpedMotionParams wm{};
    wm.wmtype = (l17_inter::TransformationType)wmtype;
    for (int k = 0; k < 6; ++k) wm.wmmat[k] = wmmat[k];
    wm.alpha = 0;
    wm.beta = 0;
    wm.gamma = 0;
    wm.delta = 0;
    wm.invalid = 0;
    if (wm.wmtype > l17_inter::Translation && !l17_inter::getShearParams(&wm)) return false;
    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
    const std::uint8_t* refYw = &refY.at(-gmBorder, -gmBorder);
    const std::uint8_t* refUw = &refU.at(-(gmBorder >> ssX), -(gmBorder >> ssY));
    const std::uint8_t* refVw = &refV.at(-(gmBorder >> ssX), -(gmBorder >> ssY));
    l17_inter::av1WarpPlane(&wm, 0, 8, refYw, nullptr, frameW, frameH,
                            (int)refY.stride(), &reconY.at(0, 0), gmBorder, gmBorder, 64, 64,
                            (int)reconY.stride(), 0, 0, &cp);
    l17_inter::av1WarpPlane(&wm, 0, 8, refUw, nullptr, frameW >> ssX, frameH >> ssY,
                            (int)refU.stride(), &reconU.at(0, 0), gmBorder >> ssX,
                            gmBorder >> ssY, cw, ch, (int)reconU.stride(), ssX, ssY, &cp);
    l17_inter::av1WarpPlane(&wm, 0, 8, refVw, nullptr, frameW >> ssX, frameH >> ssY,
                            (int)refV.stride(), &reconV.at(0, 0), gmBorder >> ssX,
                            gmBorder >> ssY, cw, ch, (int)reconV.stride(), ssX, ssY, &cp);
    return true;
}

}  // namespace pipeline
