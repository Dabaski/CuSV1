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
    return predictGmWarpWindowQ8Raw(
        &refY.at(0, 0), static_cast<std::uint32_t>(refY.stride()), &refU.at(0, 0),
        static_cast<std::uint32_t>(refU.stride()), &refV.at(0, 0),
        static_cast<std::uint32_t>(refV.stride()), gmBorder, wmtype, wmmat, chroma444,
        chroma422, &reconY.at(0, 0), static_cast<std::uint32_t>(reconY.stride()),
        &reconU.at(0, 0), static_cast<std::uint32_t>(reconU.stride()), &reconV.at(0, 0),
        static_cast<std::uint32_t>(reconV.stride()));
}

bool predictGmWarpWindowQ8Raw(const std::uint8_t* refY, std::uint32_t refStrideY,
                              const std::uint8_t* refU, std::uint32_t refStrideU,
                              const std::uint8_t* refV, std::uint32_t refStrideV,
                              int gmBorder, int wmtype, const int wmmat[6], int chroma444,
                              int chroma422, std::uint8_t* reconY, std::uint32_t reconStrideY,
                              std::uint8_t* reconU, std::uint32_t reconStrideU,
                              std::uint8_t* reconV, std::uint32_t reconStrideV) {
    if (gmBorder <= 0) return false;
    if (refY == nullptr || reconY == nullptr || refU == nullptr || refV == nullptr ||
        reconU == nullptr || reconV == nullptr)
        return false;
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
    const int bx = gmBorder >> ssX;
    const int by = gmBorder >> ssY;
    const std::uint8_t* refYw = refY - gmBorder - (std::size_t)gmBorder * refStrideY;
    const std::uint8_t* refUw = refU - bx - (std::size_t)by * refStrideU;
    const std::uint8_t* refVw = refV - bx - (std::size_t)by * refStrideV;
    l17_inter::av1WarpPlane(&wm, 0, 8, refYw, nullptr, frameW, frameH, (int)refStrideY,
                            reconY, gmBorder, gmBorder, 64, 64, (int)reconStrideY, 0, 0, &cp);
    l17_inter::av1WarpPlane(&wm, 0, 8, refUw, nullptr, frameW >> ssX, frameH >> ssY,
                            (int)refStrideU, reconU, bx, by, cw, ch, (int)reconStrideU, ssX,
                            ssY, &cp);
    l17_inter::av1WarpPlane(&wm, 0, 8, refVw, nullptr, frameW >> ssX, frameH >> ssY,
                            (int)refStrideV, reconV, bx, by, cw, ch, (int)reconStrideV, ssX,
                            ssY, &cp);
    return true;
}

// P4-12r: HBD (10/12-bit) windowed ROTZOOM leaf warp. Same window geometry
// as the 8-bit helper above; the luma/chroma prediction runs through the
// native 16-bit l17 highbd warp over the real uint16 reference planes.
bool predictGmWarpWindowHbd(const std::uint16_t* refY, std::uint32_t refStrideY,
                            const std::uint16_t* refU, std::uint32_t refStrideU,
                            const std::uint16_t* refV, std::uint32_t refStrideV,
                            int gmBorder, int wmtype, const int wmmat[6], int chroma444,
                            int chroma422, int bitDepth, int monochrome,
                            std::uint16_t* reconY, std::uint32_t reconStrideY,
                            std::uint16_t* reconU, std::uint32_t reconStrideU,
                            std::uint16_t* reconV, std::uint32_t reconStrideV) {
    if (gmBorder <= 0 || refY == nullptr || reconY == nullptr) return false;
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
    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, bitDepth);
    const int bx = gmBorder >> ssX;
    const int by = gmBorder >> ssY;
    const std::uint16_t* refYw = refY - gmBorder - (std::size_t)gmBorder * refStrideY;
    l17_inter::highbdWarpPlane16(&wm, bitDepth, refYw, frameW, frameH, (int)refStrideY, reconY,
                                 gmBorder, gmBorder, 64, 64, (int)reconStrideY, 0, 0, &cp);
    if (monochrome || refU == nullptr || refV == nullptr || reconU == nullptr || reconV == nullptr)
        return true;
    const std::uint16_t* refUw = refU - bx - (std::size_t)by * refStrideU;
    const std::uint16_t* refVw = refV - bx - (std::size_t)by * refStrideV;
    l17_inter::highbdWarpPlane16(&wm, bitDepth, refUw, frameW >> ssX, frameH >> ssY,
                                 (int)refStrideU, reconU, bx, by, cw, ch, (int)reconStrideU, ssX,
                                 ssY, &cp);
    l17_inter::highbdWarpPlane16(&wm, bitDepth, refVw, frameW >> ssX, frameH >> ssY,
                                 (int)refStrideV, reconV, bx, by, cw, ch, (int)reconStrideV, ssX,
                                 ssY, &cp);
    return true;
}

}  // namespace pipeline
