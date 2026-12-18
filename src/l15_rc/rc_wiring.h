#pragma once

#include <cstdint>

#include "rc_arith.h"

namespace l15_rc {

// CuSV1 glue (NOT a reference port): builds the one-pass CBR RC carriers for a
// single keyframe from the encoder params, mirroring the reference's
// rc_vbr_cbr carrier setup sourced from these params instead of a StreamConfig.
//
// P4-12a (the foundation slice): this wires the unambiguous parts - the
// config-derived PcsCarrier fields + the buffer model (setRcBufferSizes from
// the bitrate target). The quality-window / boost / bandwidth fields are seeded
// with initial values here; P4-12b (the encode wiring) validates them against
// the reference's rc_init before the pick (rcPickQAndBoundsNoStatsCbr) consumes
// them. See docs/p4_p5_p6_design_2026-12-17.md (the P4-12 assessment).
void buildKeyframeRcCarriers(RcControl& rc, RcConfig& cfg, PcsCarrier& pcs,
                             std::int64_t bandwidthBps, int width, int height,
                             int bitDepth, int frameNumber, double frameRate);

// P4-12b-1: the one-pass CBR keyframe pick entry. Builds the carriers via
// buildKeyframeRcCarriers, completes the state with the reference's rc_init
// AOM_CBR values (svt_av1_rc_init, rc_process.c:503-535: best/worst quality
// from the quantizer-mapped qp bounds, 0.7 rate-correction factors, avg
// qindex / buffer-level / frames-since-key seeds) + the first-keyframe
// carrier state, then runs rcPickQAndBoundsNoStatsCbr with null refs (no
// reference pictures) and returns the picked qindex. Single-frame keyframe
// surface: frameNumber is carried for the target arithmetic; frameOffset is
// the first-frame 0 (the KEY qdelta arm stays skipped).
int pickKeyframeQindexCbr(std::int64_t bandwidthBps, int width, int height,
                          int bitDepth, double frameRate, int frameNumber);

}  // namespace l15_rc