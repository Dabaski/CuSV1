// l19_encoder - the M1-a4b forced-inter 2-frame driver (the first inter stream).
//
// Composes the two l6 emission walks with the real a1 prediction adapter and
// the l8 two-frame TU assembler:
//   frame 0 = pipeline::encodeFrameChromaQ (the CS4 S=32 / c32 keyframe walk,
//             lumaB 64, qindex 100);
//   frame 1 = pipeline::encodeFrameInterQ (the forced inter walk: LAST /
//             NEARESTMV / MV=(0,0) / skip=0 / EIGHTTAP_REGULAR, luma TX_64X64
//             + U/V TX_32X32) with l19_encoder::interPredictAdapter as the
//             cl::InterPredictionFn and frame 0's recon as the reference;
//   TU      = bitstream::assembleTwoFrameTUv3(key c32 tile, inter inter64 tile).
// One tile, two shown frames, 64x64 4:2:0, q100 (docs/m1_a4_design_2026-12-17.md
// section 0). The output is the committed structural_inter_64.obu stream.
#pragma once

#include <cstdint>

#include <pixels.h>

namespace l19_encoder {

// Encode the forced-decision 2-frame stream over the CS4 fixture geometry.
// srcY is 64x64; srcU/srcV are 32x32 (4:2:0). Writes the temporal unit
// (TD + SPS(multi) + key OBU + TD + inter OBU) to dst and returns its size in
// bytes; returns 0 when dst is null, the planes are not the 64x64 / 32x32
// fixture geometry, or dst_bytes is smaller than the assembled TU. The
// reference for frame 1 is the internally reconstructed frame 0 (no external
// reference buffer, no l18 picmgmt: a4b scope).
std::uint32_t encodeForcedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                     const pixels::Plane& srcY, const pixels::Plane& srcU,
                                     const pixels::Plane& srcV);

// M1-a4c: the 2x2-of-32x32 sibling driver (docs/m1_a4c_design_2026-12-17.md
// sec 5 a4c5). Same real-adapter, two-frame structure as encodeForcedInterFrame
// but the grid is 2x2 of 32x32 leaves and frame 0 is the CS4 S=16 (ecs416)
// keyframe:
//   frame 0 = pipeline::encodeFrameChromaQ (lumaB 32, qindex 100; ecs416);
//   frame 1 = pipeline::encodeFrameInterQ (lumaB 32: root PARTITION_SPLIT +
//             four 32x32 NONE leaves, neighbor contexts, luma TX_32X32 with
//             the inter tx-type symbol, U/V TX_16X16) with
//             l19_encoder::interPredictAdapter as the cl::InterPredictionFn
//             and frame 0's recon as the reference;
//   TU      = bitstream::assembleTwoFrameTUv3(key ecs416 tile, inter2x2 tile, 64).
// The output is the committed structural_inter_64_g32.obu stream (decode gate:
// tools/verify_decode4.ps1 -Inter2 64). encodeForcedInterFrame and its artifact
// are untouched.
std::uint32_t encodeForcedInter2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                        const pixels::Plane& srcY, const pixels::Plane& srcU,
                                        const pixels::Plane& srcV);

// P2-10b: artifact A - the searched-decision two-frame stream (P2-10 driver +
// searched emission). srcY/srcU/srcV are the CS4 frame-0 source (64x64 /
// 32x32, as in encodeForcedInterFrame):
//   frame 0 = pipeline::encodeFrameChromaQ (CS4 S=32, lumaB 64, qindex 100);
//   frame 1 source = the P2-10 searched-cell fixture: the CS4 frame shifted
//             DOWN by 4 luma rows / 2 chroma rows (edge-clamped at row 0);
//             the decision is pipeline::decideInterBlock64 (ME b64 0 +
//             subpel refine + MVP table + injectors + mdStage0 with the real
//             l17 prediction + l16 fast cost) over frame 0's recon: dtrace
//             case 0 pins the decision (chosen NEWMV, mv (4,-32), predmv
//             (0,0), drl 0, single ref LAST);
//   frame 1 = pipeline::encodeFrameInterQ with that searched decision
//             (searched symbol block + MV prediction + residual chains);
//   TU      = bitstream::assembleTwoFrameTUv4(key c32 tile, searched inter
//             tile; the v4 header writes allow_high_precision_mv = 1 for the
//             fractional MV).
// Returns 0 on geometry / decision-oracle / assembly failure. The output is
// the committed structural_inter_search64.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearch 64). The forced v3 artifacts are
// untouched.
std::uint32_t encodeSearchedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                       const pixels::Plane& srcY, const pixels::Plane& srcU,
                                       const pixels::Plane& srcV);

// P2-11b: artifact B - the searched 2x2-of-32x32 two-frame stream. Same
// two-frame composition as encodeSearchedInterFrame (frame 0 = CS4 S=32
// keyframe, frame 1 source = CS4 shifted down 4 luma / 2 chroma rows, frame 0
// recon border-extended), with frame 1 = pipeline::encodeFrameInterQ lumaB 32
// over the four decided 32x32 leaves from pipeline::decideInterGrid2x2 (the
// dtrace2 rows): frame 1's neighbour-derived AMVP/DRL/mode_ctx/single-ref
// contexts, luma TX_32X32 with the inter tx-type symbol, U/V TX_16X16; TU =
// bitstream::assembleTwoFrameTUv4 (allow_high_precision_mv = 1). Returns 0 on
// geometry / decision-oracle / assembly failure. The output is the committed
// structural_inter_search64_g32.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearch2 64). Artifact A and the forced g32
// stream are untouched.
std::uint32_t encodeSearchedInterGrid2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                              const pixels::Plane& srcY, const pixels::Plane& srcU,
                                              const pixels::Plane& srcV);

}  // namespace l19_encoder
