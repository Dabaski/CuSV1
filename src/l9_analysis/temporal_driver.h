// l9_analysis - the temporal_filtering.c DRIVER surface (A11E). The
// carrier-able drivers of the TF pipeline that the landed TF1/TF2 planewise
// kernels and the A11D central/final/split/convert/hme-params surface do
// not cover.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/temporal_filtering.c.
// Carrier pattern (the RE8A DeblockContext / AM1 carrier precedent): the
// consumed MeContext / PictureParentControlSet / SequenceControlSet fields
// are carried in the TfCtx / TfPcs structs below; the live pcs/me/queue
// walls are parked named at each driver.
#pragma once

#include <cstdint>

namespace analysis {
namespace temporal {

// temporal_filtering.h:23-25: the TF block geometry.
constexpr int kTfBw = 64;
constexpr int kTfBh = 64;
constexpr int kBlkPels = 4096;  // pixels in the block

// temporal_filtering.c:46-61 (N_16X16_BLOCKS = 16, temporal_filtering.h:63):
// subblock_xy_16x16[i] = (row, col) of 16x16 block i inside the 64x64 TF
// block, raster order.
extern const std::uint32_t subblockXy16x16[16][2];

// temporal_filtering.c:62-63: the 16x16 pu index of quadrant j inside
// 32x32 block i.
extern const std::uint32_t idx32x32ToIdx16x16[4][4];

// temporal_filtering.c:65-74 (N_8X8_BLOCKS = 64, temporal_filtering.h:62):
// subblock_xy_8x8[i] = (row, col) of 8x8 block i inside the 64x64 TF
// block, raster order.
extern const std::uint32_t subblockXy8x8[64][2];

// temporal_filtering.c:76-81: the 8x8 pu index of quadrant k inside the
// 16x16 subblock j of 32x32 block i.
extern const std::uint32_t idx32x32ToIdx8x8[4][4][4];

// motion_estimation.h:81-85 CARRY (l9 cannot link l5; the SYM1 wb-trio
// precedent): the 16x16 Z-order MV index of 16x16 pu.
extern const std::uint32_t tab16x16[16];

// motion_estimation.h:87-94 CARRY: the 8x8 Z-order MV index of 8x8 pu.
extern const std::uint32_t tab8x8[64];

}  // namespace temporal
}  // namespace analysis
