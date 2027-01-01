// P4-12q: 8-bit 4:4:4/4:2:2 ROTZOOM leaf prediction through the windowed
// warp. Kept in its own translation unit so pipeline.cpp does not have to
// include the l17 warp headers before pipeline.h (the l12 InterpFilter enum
// collides with rate_est.h's SWITCHABLE_FILTERS macro in the other order, and
// the larger include set changed the Release stack frame of the emission).
#pragma once

#include <cstdint>

#include <pixels.h>

namespace pipeline {

// The model is in the tile window's luma coordinates (window origin
// px-gmBorder, py-gmBorder in the frame), the reference pointers start at the
// window base, and the block origin inside the window is gmBorder luma pixels
// (chroma origin gmBorder >> subsampling). The destination planes are written
// at their tile origin. ROTZOOM GLOBALMV only (warp prediction for Y/U/V at
// the real 4:4:4/4:2:2 subsampling).
bool predictGmWarpWindowQ8(const pixels::Plane& refY, const pixels::Plane& refU,
                           const pixels::Plane& refV, int gmBorder, int wmtype,
                           const int wmmat[6], int chroma444, int chroma422,
                           pixels::Plane& reconY, pixels::Plane& reconU,
                           pixels::Plane& reconV);

}  // namespace pipeline
