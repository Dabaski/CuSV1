#include "rc_wiring.h"

#include "rc_arith.h"

namespace l15_rc {

void buildKeyframeRcCarriers(RcControl& rc, RcConfig& cfg, PcsCarrier& pcs,
                             std::int64_t bandwidthBps, int width, int height,
                             int bitDepth, int frameNumber, double frameRate) {
    // RcConfig: one-pass CBR. The buffer-level (ms) constants are initial CBR
    // seeds; P4-12b sources/validates them against the reference static_config.
    cfg = RcConfig{};
    cfg.mode = kRcCbr;
    // P4-12c F1-3: the reference resolves the default MIN_QP_AUTO to
    // min_qp_allowed = 4 in rate-control mode (enc_handle.c:4532-4534; CBR is
    // SVT_AV1_RC_MODE_CBR = 2, EbSvtAv1Enc.h:178), so the CBR pick floors at
    // quantizer_to_qindex[4] = 16 (pass2_strategy.c:929, md_process.c:20-23).
    // minQpAllowed = 0 let the pick floor at q0, the lossy-q0 keyframe stream
    // libdav1d/libaom reject; the reference's CBR never reaches it.
    cfg.minQpAllowed = 4;
    cfg.maxQpAllowed = 63;
    cfg.startingBufferLevelMs = 500;
    cfg.optimalBufferLevelMs = 1000;
    cfg.maximumBufferSizeMs = 2000;

    // RcControl: zero-init, then the buffer model from the bandwidth target.
    rc = RcControl{};
    setRcBufferSizes(rc, cfg, bandwidthBps);
    // Quality-window + bandwidth seeds (initial values; P4-12b validates them
    // against the reference rc_init before the pick consumes them).
    rc.bestQuality = 1;
    rc.worstQuality = 255;
    rc.avgFrameBandwidth =
        frameRate > 0.0 ? static_cast<int>(static_cast<double>(bandwidthBps) / frameRate) : 0;
    rc.maxFrameBandwidth = rc.avgFrameBandwidth > 0 ? rc.avgFrameBandwidth * 2 : 0;
    rc.framesSinceKey = 0;

    // PcsCarrier: a keyframe. The config-derived fields are the unambiguous
    // wiring; thisFrameTarget is seeded via the landed target arithmetic.
    pcs = PcsCarrier{};
    pcs.frameType = 0;  // KEY_FRAME
    pcs.pictureNumber = frameNumber;
    pcs.frameWidth = width;
    pcs.frameHeight = height;
    pcs.encoderBitDepth = bitDepth;
    pcs.thisFrameTarget = calcIframeTargetSizeOnePassCbr(rc, cfg, pcs, frameRate);
}

int pickKeyframeQindexCbr(std::int64_t bandwidthBps, int width, int height, int bitDepth,
                          double frameRate, int frameNumber, int minQpAllowed, int maxQpAllowed) {
    RcControl rc;
    RcConfig cfg;
    PcsCarrier pcs;
    buildKeyframeRcCarriers(rc, cfg, pcs, bandwidthBps, width, height, bitDepth, frameNumber, frameRate);

    // P4-12d-2: the resolved user QP bounds override the builder's default
    // 4/63 (the reference's MIN_QP_AUTO resolution in rate-control mode).
    // The defaults keep the F1-3 floor byte-identical.
    cfg.minQpAllowed = minQpAllowed;
    cfg.maxQpAllowed = maxQpAllowed;

    // The reference's quantizer -> qindex qp-bound mapping (pass2_strategy.c
    // :929-930; the landed twin is setRcParam, rc_arith.cpp:5203-5204).
    cfg.bestAllowedQ = kQuantizerToQindex[cfg.minQpAllowed];
    cfg.worstAllowedQ = kQuantizerToQindex[cfg.maxQpAllowed];
    // SVT default max_intra_bitrate_pct = 300 (enc_settings.c:978); the
    // iframe-target clamp reads it (rcClampIframeTargetSize).
    cfg.maxIntraBitratePct = 300;

    // The reference rc_init (svt_av1_rc_init, rc_process.c:498-536; the landed
    // verbatim twin is rcInit): the CBR quality window [bestAllowedQ,
    // worstAllowedQ], rcf 0.7 (CBR keeps KF_STD at 0.7), avgFrameBandwidth =
    // targetBitRate / newFramerate, maxFrameBandwidth. hierarchicalLevels 0
    // (the single-layer forced surface); numMbs is the 16x16 MB grid;
    // vbrmaxSection = the SVT default 2000 (enc_settings.c:974). Frame-rate
    // pair: the integer approximation of frameRate (the reference reads the
    // static_config numerator/denominator pair; a named deviation).
    double newFramerate = 0.0;
    const int frNum = frameRate >= 1.0 ? static_cast<int>(frameRate + 0.5) : 1;
    rcInit(rc, cfg, newFramerate, frNum, 1, /*hierarchicalLevels*/ 0, bandwidthBps,
           ((width + 15) / 16) * ((height + 15) / 16), /*vbrmaxSection*/ 2000);

    // Recompute the target with the reference bandwidth values (build's seeds
    // were the initial values): the clamp depends on avgFrameBandwidth /
    // maxFrameBandwidth. The reference reads scs->new_framerate here
    // (rc_vbr_cbr.c:543).
    pcs.thisFrameTarget = calcIframeTargetSizeOnePassCbr(rc, cfg, pcs, newFramerate);

    // First-keyframe state: the intra-only branch of svt_aom_one_pass_rt_rate_alloc
    // (rc_vbr_cbr.c:558-563) + set_gf_interval_update_onepass_rt (:363-380):
    // kf/gfu boost = the real-time defaults; the first frame is frameOffset 0
    // (the KEY qdelta arm stays skipped), not forced, no refs, base temporal
    // layer. updateType LF / I-slice / no scene-change class.
    rc.kfBoost = kDefaultKfBoostRt;
    rc.gfuBoost = kDefaultGfBoostRt;
    pcs.frameOffset = 0;
    pcs.temporalLayerIndex = 0;
    pcs.refList0CountTry = 0;
    pcs.refList1CountTry = 0;
    pcs.updateType = kSvtAv1LfUpdate;
    pcs.scClass1 = false;
    pcs.sliceType = kIslice;

    // No reference pictures (single-frame keyframe surface); ip = -1 keeps the
    // intra-refresh blend out.
    return rcPickQAndBoundsNoStatsCbr(rc, cfg, pcs, nullptr, nullptr, nullptr, nullptr,
                                      /*frameUpdated*/ 0, /*intraPeriodLength*/ -1);
}

void buildPframeRcCarriers(RcControl& rc, RcConfig& cfg, PcsCarrier& pcs,
                           std::int64_t bandwidthBps, int width, int height, int bitDepth,
                           int frameNumber, double frameRate) {
    // RcConfig: one-pass CBR. The buffer-level (ms) constants are the same CBR
    // seeds buildKeyframeRcCarriers uses (the reference's rc_cfg is per-stream,
    // not per-frame-type).
    cfg = RcConfig{};
    cfg.mode = kRcCbr;
    // P4-12c F1-3: same reference CBR floor as the keyframe - min_qp_allowed = 4
    // in rate-control mode (enc_handle.c:4532-4534; CBR is SVT_AV1_RC_MODE_CBR = 2,
    // EbSvtAv1Enc.h:178), so the P-frame pick floors at quantizer_to_qindex[4] = 16
    // (pass2_strategy.c:929). minQpAllowed = 0 let a chained refBaseQIdx of 0 drive
    // the pick to q0, the corrupt lossy-q0 stream the reference's CBR never emits.
    cfg.minQpAllowed = 4;
    cfg.maxQpAllowed = 63;
    cfg.startingBufferLevelMs = 500;
    cfg.optimalBufferLevelMs = 1000;
    cfg.maximumBufferSizeMs = 2000;

    // RcControl: zero-init, then the buffer model from the bandwidth target.
    rc = RcControl{};
    setRcBufferSizes(rc, cfg, bandwidthBps);
    rc.bestQuality = 1;
    rc.worstQuality = 255;
    rc.avgFrameBandwidth =
        frameRate > 0.0 ? static_cast<int>(static_cast<double>(bandwidthBps) / frameRate) : 0;
    rc.maxFrameBandwidth = rc.avgFrameBandwidth > 0 ? rc.avgFrameBandwidth * 2 : 0;
    rc.framesSinceKey = 0;

    // PcsCarrier: an INTER frame. The config-derived fields mirror the
    // keyframe carrier; the target is the P-frame one-pass CBR target
    // (calcPframeTargetSizeOnePassCbr reads the buffer level + avg bandwidth).
    pcs = PcsCarrier{};
    pcs.frameType = 1;  // INTER_FRAME (definitions.h:1587)
    pcs.pictureNumber = frameNumber;
    pcs.frameWidth = width;
    pcs.frameHeight = height;
    pcs.encoderBitDepth = bitDepth;
    pcs.thisFrameTarget = calcPframeTargetSizeOnePassCbr(rc, cfg);
}

int pickPframeQindexCbr(std::int64_t bandwidthBps, int width, int height, int bitDepth,
                        double frameRate, int frameNumber, int refBaseQIdx) {
    RcControl rc;
    RcConfig cfg;
    PcsCarrier pcs;
    buildPframeRcCarriers(rc, cfg, pcs, bandwidthBps, width, height, bitDepth, frameNumber, frameRate);

    // The reference's quantizer -> qindex qp-bound mapping + the rc_init state
    // (the same rc_cfg the keyframe pick uses; the rc_cfg is per-stream).
    cfg.bestAllowedQ = kQuantizerToQindex[cfg.minQpAllowed];
    cfg.worstAllowedQ = kQuantizerToQindex[cfg.maxQpAllowed];
    cfg.maxIntraBitratePct = 300;

    double newFramerate = 0.0;
    const int frNum = frameRate >= 1.0 ? static_cast<int>(frameRate + 0.5) : 1;
    rcInit(rc, cfg, newFramerate, frNum, 1, /*hierarchicalLevels*/ 0, bandwidthBps,
           ((width + 15) / 16) * ((height + 15) / 16), /*vbrmaxSection*/ 2000);

    // Recompute the P-frame target with the reference bandwidth values (the
    // build's seed was the initial value; the target reads avgFrameBandwidth).
    pcs.thisFrameTarget = calcPframeTargetSizeOnePassCbr(rc, cfg);

    // P-frame state: the LD-CQP single-reference chain. temporal layer 0
    // (single layer), one LAST reference, LF update, inter slice. The
    // SliceType enum has no P_SLICE (definitions.h:1874-1878), so the inter
    // frame uses kBslice (the landed INTER pick tests do the same).
    rc.kfBoost = kDefaultKfBoostRt;
    rc.gfuBoost = kDefaultGfBoostRt;
    pcs.frameOffset = 0;
    pcs.temporalLayerIndex = 0;
    pcs.refList0CountTry = 1;
    pcs.refList1CountTry = 0;
    pcs.updateType = kSvtAv1LfUpdate;
    pcs.scClass1 = false;
    pcs.sliceType = kBslice;

    // The single-LAST reference view: the previous frame (refPoc =
    // frameNumber - 1) at temporal layer 0, with its base_q_idx. At tl 0 the
    // reference's ref-base-q limit is a no-op (find_min_ref_base_q_idx never
    // marks a ref used), so the pick below is the final regulate_q result.
    CbrRefView refList0[1];
    refList0[0] = CbrRefView{kBslice, /*tmpLayerIdx*/ 0, frameNumber - 1};
    const std::uint8_t ref0BaseQIdx[1] = {static_cast<std::uint8_t>(refBaseQIdx)};

    return rcPickQAndBoundsNoStatsCbr(rc, cfg, pcs, refList0, ref0BaseQIdx, nullptr, nullptr,
                                      /*frameUpdated*/ 0, /*intraPeriodLength*/ -1);
}

int pickPframeQindexAndLambdaCbr(std::int64_t bandwidthBps, int width, int height, int bitDepth,
                                 double frameRate, int frameNumber, int refBaseQIdx,
                                 std::uint32_t& fullLambda, int minQpAllowed, int maxQpAllowed) {
    RcControl rc;
    RcConfig cfg;
    PcsCarrier pcs;
    buildPframeRcCarriers(rc, cfg, pcs, bandwidthBps, width, height, bitDepth, frameNumber, frameRate);

    // P4-12d-2: the resolved user QP bounds override the builder's default
    // 4/63 (as pickKeyframeQindexCbr); the defaults keep the F1-3 floor.
    cfg.minQpAllowed = minQpAllowed;
    cfg.maxQpAllowed = maxQpAllowed;

    cfg.bestAllowedQ = kQuantizerToQindex[cfg.minQpAllowed];
    cfg.worstAllowedQ = kQuantizerToQindex[cfg.maxQpAllowed];
    cfg.maxIntraBitratePct = 300;

    double newFramerate = 0.0;
    const int frNum = frameRate >= 1.0 ? static_cast<int>(frameRate + 0.5) : 1;
    rcInit(rc, cfg, newFramerate, frNum, 1, /*hierarchicalLevels*/ 0, bandwidthBps,
           ((width + 15) / 16) * ((height + 15) / 16), /*vbrmaxSection*/ 2000);

    pcs.thisFrameTarget = calcPframeTargetSizeOnePassCbr(rc, cfg);

    rc.kfBoost = kDefaultKfBoostRt;
    rc.gfuBoost = kDefaultGfBoostRt;
    pcs.frameOffset = 0;
    pcs.temporalLayerIndex = 0;
    pcs.refList0CountTry = 1;
    pcs.refList1CountTry = 0;
    pcs.updateType = kSvtAv1LfUpdate;
    pcs.scClass1 = false;
    pcs.sliceType = kBslice;

    CbrRefView refList0[1];
    refList0[0] = CbrRefView{kBslice, /*tmpLayerIdx*/ 0, frameNumber - 1};
    const std::uint8_t ref0BaseQIdx[1] = {static_cast<std::uint8_t>(refBaseQIdx)};

    const int q = rcPickQAndBoundsNoStatsCbr(rc, cfg, pcs, refList0, ref0BaseQIdx, nullptr, nullptr,
                                             /*frameUpdated*/ 0, /*intraPeriodLength*/ -1);

    // Store the picked qindex on the carrier (the pick does not write it), then
    // assign the MD lambda over the same completed state. multiplyLambda is dead
    // in the 8-bit build; lambdaScaleFactor is the enc_settings default 128; no
    // rtc / stats-based SB modulation on this surface.
    pcs.baseQIdx = static_cast<std::uint8_t>(q);
    std::uint32_t fastLambda = 0;
    fullLambda = 0;
    lambdaAssign(pcs, fastLambda, fullLambda, bitDepth, static_cast<std::uint8_t>(q),
                 /*multiplyLambda*/ false, /*lambdaScaleFactor*/ 128, /*rtc*/ false,
                 /*statsBasedSbLambdaModulation*/ false);
    return q;
}

}  // namespace l15_rc
