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

// P4-12s: raw-pointer form of the 8-bit windowed ROTZOOM leaf warp, used by
// the real-plane re-rank (predictGmWarpWindowQ8 forwards to it). refY/refU/
// refV are the tile-origin reference pointers (strides in bytes) with
// gmBorder pixels of valid padding before/after the tile; reconY/U/V are the
// tile-local reconstruction planes at their tile origin. Same window
// geometry and model convention as predictGmWarpWindowQ8.
bool predictGmWarpWindowQ8Raw(const std::uint8_t* refY, std::uint32_t refStrideY,
                              const std::uint8_t* refU, std::uint32_t refStrideU,
                              const std::uint8_t* refV, std::uint32_t refStrideV,
                              int gmBorder, int wmtype, const int wmmat[6], int chroma444,
                              int chroma422, std::uint8_t* reconY, std::uint32_t reconStrideY,
                              std::uint8_t* reconU, std::uint32_t reconStrideU,
                              std::uint8_t* reconV, std::uint32_t reconStrideV);

// P4-12r: HBD (10/12-bit) twin of the windowed ROTZOOM leaf warp. refY/refU/
// refV are the tile-origin uint16 reference pointers (strides in elements,
// kF1Border = 128 px of padding available before/after the tile in every
// direction); reconY/U/V are the tile-local uint16 reconstruction planes at
// their tile origin. The model is in the tile window's luma coordinates
// (window origin px-gmBorder, py-gmBorder), the block origin inside the window
// is gmBorder luma pixels (chroma origin gmBorder >> real subsampling), and
// the prediction is written at the recon tile origin. The warp runs on a
// native 16-bit twin of the l17 highbd warp (l17 highbdWarpPlane16) so 10-bit
// and 12-bit planes share one path. monochrome skips U/V.
bool predictGmWarpWindowHbd(const std::uint16_t* refY, std::uint32_t refStrideY,
                            const std::uint16_t* refU, std::uint32_t refStrideU,
                            const std::uint16_t* refV, std::uint32_t refStrideV,
                            int gmBorder, int wmtype, const int wmmat[6], int chroma444,
                            int chroma422, int bitDepth, int monochrome,
                            std::uint16_t* reconY, std::uint32_t reconStrideY,
                            std::uint16_t* reconU, std::uint32_t reconStrideU,
                            std::uint16_t* reconV, std::uint32_t reconStrideV);

}  // namespace pipeline
