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
// P4-12d-2: minQpAllowed/maxQpAllowed are the resolved QP bounds (the
// reference's min_qp_allowed/max_qp_allowed); the defaults 4/63 are the
// reference's MIN_QP_AUTO resolution in rate-control mode (enc_handle.c:4532-
// 4534) and keep the F1-3 floor byte-identical.
// P4-12i: the trailing underShootPct/overShootPct/maxIntraBitratePct/
// maxInterBitratePct are the reference CBR tuning knobs (rc_cfg under_shoot_pct
// / over_shoot_pct / max_intra_bitrate_pct / max_inter_bitrate_pct,
// enc_settings.c:975-979); their defaults are the reference-resolved values
// (25 / 25 / 300 / 0). They override the builder's defaults on the pick path.
int pickKeyframeQindexCbr(std::int64_t bandwidthBps, int width, int height,
                          int bitDepth, double frameRate, int frameNumber,
                          int minQpAllowed = 4, int maxQpAllowed = 63,
                          int underShootPct = 25, int overShootPct = 25,
                          int maxIntraBitratePct = 300, int maxInterBitratePct = 0);

// P4-12c F1-1: the P-frame (INTER) carrier builder. Mirrors
// buildKeyframeRcCarriers for an inter frame: the config-derived PcsCarrier
// fields + the buffer model (setRcBufferSizes from the bitrate target), with
// the P-frame one-pass CBR target (calcPframeTargetSizeOnePassCbr, the
// verbatim twin of rc_vbr_cbr.c:71-95). The stateful fields the reference's
// per-frame pick consumes (frameOffset / temporalLayerIndex / updateType /
// sliceType / the ref views) are left to the F1-2 pick entry, exactly as
// buildKeyframeRcCarriers leaves them to pickKeyframeQindexCbr. This slice
// changes no committed byte.
void buildPframeRcCarriers(RcControl& rc, RcConfig& cfg, PcsCarrier& pcs,
                           std::int64_t bandwidthBps, int width, int height,
                           int bitDepth, int frameNumber, double frameRate);

// P4-12c F1-1: the P-frame (INTER) pick entry. Mirrors pickKeyframeQindexCbr
// for an inter frame: buildPframeRcCarriers wires the carriers, the reference
// rc_init completes the state, and rcPickQAndBoundsNoStatsCbr runs over a
// single-LAST reference view (the LD-CQP chain; refList0 = the previous frame
// at temporal layer 0, ref0BaseQIdx = its base_q_idx). The SliceType enum has
// no P_SLICE, so the inter frame uses kBslice. At temporal layer 0 the
// reference's ref-base-q limit is a no-op, so the returned qindex is the
// regulate_q result; the per-GOP buffer update + the ref-base-q limit are F1-2.
int pickPframeQindexCbr(std::int64_t bandwidthBps, int width, int height, int bitDepth,
                        double frameRate, int frameNumber, int refBaseQIdx,
                        int minQpAllowed = 4, int maxQpAllowed = 63,
                        int underShootPct = 25, int overShootPct = 25,
                        int maxIntraBitratePct = 300, int maxInterBitratePct = 0);

// P4-12c F1-2: the P-frame pick that also returns the MD lambda. Mirrors
// pickPframeQindexCbr for the qindex, then runs svt_aom_lambda_assign over the
// same completed carrier state to emit the full lambda the inter full-RD
// decision consumes (in.fullLambda). The keyframe surface needs no lambda (the
// keyframe walk takes only the qindex), so this is the P-frame entry only.
// Returns the picked qindex; fullLambda receives the assigned full lambda.
// P4-12d-2: minQpAllowed/maxQpAllowed are the resolved QP bounds; the
// defaults 4/63 keep the F1-3 floor byte-identical (as pickKeyframeQindexCbr).
// P4-12i: the trailing CBR tuning knobs as in pickKeyframeQindexCbr.
int pickPframeQindexAndLambdaCbr(std::int64_t bandwidthBps, int width, int height, int bitDepth,
                                 double frameRate, int frameNumber, int refBaseQIdx,
                                 std::uint32_t& fullLambda,
                                 int minQpAllowed = 4, int maxQpAllowed = 63,
                                 int underShootPct = 25, int overShootPct = 25,
                                 int maxIntraBitratePct = 300, int maxInterBitratePct = 0);

// P4-12h: stateful one-pass CBR session for low-delay P. The per-call pick
// entries above rebuild the RC state every frame (a named deviation: the
// buffer level never sees the bits the previous frames actually spent). The
// reference keeps one RATE_CONTROL / rc_cfg / ppcs state for the stream:
// svt_av1_rc_init seeds it once (rc_process.c:498-536), every frame's target
// reads the carried buffer level, and after each coded frame
// svt_av1_rc_postencode_update + svt_aom_update_rc_counts fold the actual
// bits into the buffer level, rate-correction factors, q history and
// rolling/total monitors (rc_vbr_cbr.c:1563-1629, rc_process.c:568-590).
// This struct carries that state; the functions below run the same reference
// arithmetic over it:
//   cbrSessionInit      - one-time rc_init + the reference's resolved CBR
//                         config defaults (enc_handle.c:4539-4549: under/over
//                         shoot pct 25; enc_settings.c:981-983: buffer 600/600/
//                         1000 ms), keyframe target and carrier state.
//   cbrSessionPickKeyframe - keyframe qindex pick over the carried state.
//   cbrSessionPickPframe   - P-frame qindex + MD lambda pick over the carried
//                         state (the P-frame target reads rc.bufferLevel).
//   cbrSessionPostEncode   - post-encode update after a frame of
//                         actualFrameBits bits was emitted.
struct CbrSession {
    RcControl rc;
    RcConfig cfg;
    PcsCarrier pcs;
    RcIntervalParamCarrier rcParam;
    int frameUpdated;
    int width;
    int height;
    int bitDepth;
    double frameRate;
    std::int64_t bandwidthBps;
    int b64TotalCount;
    bool initialized;
};

// P4-12i: the trailing CBR tuning knobs as in pickKeyframeQindexCbr; the
// carried session stores them in its RcConfig for every later pick.
void cbrSessionInit(CbrSession& s, std::int64_t bandwidthBps, int width, int height, int bitDepth,
                    double frameRate, int minQpAllowed = 4, int maxQpAllowed = 63,
                    int underShootPct = 25, int overShootPct = 25,
                    int maxIntraBitratePct = 300, int maxInterBitratePct = 0);

int cbrSessionPickKeyframe(CbrSession& s, int frameNumber);

int cbrSessionPickPframe(CbrSession& s, int frameNumber, int refBaseQIdx, std::uint32_t& fullLambda);

// frameType is the reference FrameType (0 = KEY_FRAME, 1 = INTER_FRAME).
void cbrSessionPostEncode(CbrSession& s, int frameType, int qIndex, int actualFrameBits);

}  // namespace l15_rc
