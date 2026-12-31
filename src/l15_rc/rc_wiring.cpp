#include "rc_wiring.h"

#include "rc_arith.h"

namespace l15_rc {

void buildKeyframeRcCarriers(RcControl& rc, RcConfig& cfg, PcsCarrier& pcs,
                             std::int64_t bandwidthBps, int width, int height,
                             int bitDepth, int frameNumber, double frameRate) {
    // RcConfig: one-pass CBR with the reference's resolved default config.
    // P4-12h: under/over_shoot_pct resolve to 25 for CBR (enc_handle.c:4539-
    // 4549) and the buffer sizes to 600/600/1000 ms (enc_settings.c:981-983).
    // The earlier 500/1000/2000 ms seeds and zero shoot pcts left the P-frame
    // target independent of the carried buffer level.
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
    cfg.underShootPct = 25;
    cfg.overShootPct = 25;
    cfg.maxIntraBitratePct = 300;
    cfg.maxInterBitratePct = 0;
    cfg.startingBufferLevelMs = 600;
    cfg.optimalBufferLevelMs = 600;
    cfg.maximumBufferSizeMs = 1000;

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
                          double frameRate, int frameNumber, int minQpAllowed, int maxQpAllowed,
                          int underShootPct, int overShootPct, int maxIntraBitratePct,
                          int maxInterBitratePct) {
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
    // P4-12i: the reference CBR tuning knobs (enc_settings.c:975-979; the
    // defaults are the resolved 25 / 25 / 300 / 0). max_intra_bitrate_pct is
    // read by the iframe-target clamp (rcClampIframeTargetSize), max_inter by
    // the pframe-target clamp, under/over by the carry-over target adjust.
    cfg.underShootPct = underShootPct;
    cfg.overShootPct = overShootPct;
    cfg.maxIntraBitratePct = maxIntraBitratePct;
    cfg.maxInterBitratePct = maxInterBitratePct;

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
    // RcConfig: one-pass CBR with the same reference-resolved defaults as
    // buildKeyframeRcCarriers (the reference's rc_cfg is per-stream, not
    // per-frame-type): under/over_shoot_pct 25 (enc_handle.c:4539-4549), buffer
    // 600/600/1000 ms (enc_settings.c:981-983).
    cfg = RcConfig{};
    cfg.mode = kRcCbr;
    // P4-12c F1-3: same reference CBR floor as the keyframe - min_qp_allowed = 4
    // in rate-control mode (enc_handle.c:4532-4534; CBR is SVT_AV1_RC_MODE_CBR = 2,
    // EbSvtAv1Enc.h:178), so the P-frame pick floors at quantizer_to_qindex[4] = 16
    // (pass2_strategy.c:929). minQpAllowed = 0 let a chained refBaseQIdx of 0 drive
    // the pick to q0, the corrupt lossy-q0 stream the reference's CBR never emits.
    cfg.minQpAllowed = 4;
    cfg.maxQpAllowed = 63;
    cfg.underShootPct = 25;
    cfg.overShootPct = 25;
    cfg.maxIntraBitratePct = 300;
    cfg.maxInterBitratePct = 0;
    cfg.startingBufferLevelMs = 600;
    cfg.optimalBufferLevelMs = 600;
    cfg.maximumBufferSizeMs = 1000;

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
                        double frameRate, int frameNumber, int refBaseQIdx, int minQpAllowed,
                        int maxQpAllowed, int underShootPct, int overShootPct,
                        int maxIntraBitratePct, int maxInterBitratePct) {
    RcControl rc;
    RcConfig cfg;
    PcsCarrier pcs;
    buildPframeRcCarriers(rc, cfg, pcs, bandwidthBps, width, height, bitDepth, frameNumber, frameRate);

    // P4-12i: the resolved user QP bounds + tuning knobs override the builder
    // defaults (the reference rc_cfg is per-stream).
    cfg.minQpAllowed = minQpAllowed;
    cfg.maxQpAllowed = maxQpAllowed;
    cfg.bestAllowedQ = kQuantizerToQindex[cfg.minQpAllowed];
    cfg.worstAllowedQ = kQuantizerToQindex[cfg.maxQpAllowed];
    cfg.underShootPct = underShootPct;
    cfg.overShootPct = overShootPct;
    cfg.maxIntraBitratePct = maxIntraBitratePct;
    cfg.maxInterBitratePct = maxInterBitratePct;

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
                                 std::uint32_t& fullLambda, int minQpAllowed, int maxQpAllowed,
                                 int underShootPct, int overShootPct, int maxIntraBitratePct,
                                 int maxInterBitratePct) {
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
    // P4-12i: the reference CBR tuning knobs (defaults 25 / 25 / 300 / 0).
    cfg.underShootPct = underShootPct;
    cfg.overShootPct = overShootPct;
    cfg.maxIntraBitratePct = maxIntraBitratePct;
    cfg.maxInterBitratePct = maxInterBitratePct;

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

// ---- P4-12h: stateful one-pass CBR session (low-delay P) -------------------

namespace {

constexpr int kCbrKeyFrame = 0;    // KEY_FRAME (definitions.h:1585)
constexpr int kCbrInterFrame = 1;  // INTER_FRAME
constexpr int kCbrIntraPeriodLength = -1;  // the reference's kf_interval auto
constexpr int kCbrVbrmaxSection = 2000;    // enc_settings.c:974 default

// One-time rc_init equivalent over the carried carriers: the config-derived
// fields + the buffer model + the reference CBR state (rc_process.c:498-536).
void cbrSessionInitState(CbrSession& s) {
    double newFramerate = 0.0;
    const int frNum = s.frameRate >= 1.0 ? static_cast<int>(s.frameRate + 0.5) : 1;
    rcInit(s.rc, s.cfg, newFramerate, frNum, 1, /*hierarchicalLevels*/ 0, s.bandwidthBps,
           ((s.width + 15) / 16) * ((s.height + 15) / 16), /*vbrmaxSection*/ kCbrVbrmaxSection);
    s.rc.kfBoost = kDefaultKfBoostRt;
    s.rc.gfuBoost = kDefaultGfBoostRt;
    s.pcs.frameType = kCbrKeyFrame;
    s.pcs.pictureNumber = 0;
    s.pcs.frameWidth = s.width;
    s.pcs.frameHeight = s.height;
    s.pcs.encoderBitDepth = s.bitDepth;
    s.pcs.frameOffset = 0;
    s.pcs.temporalLayerIndex = 0;
    s.pcs.hierarchicalLevels = 0;
    s.pcs.refList0CountTry = 0;
    s.pcs.refList1CountTry = 0;
    s.pcs.updateType = kSvtAv1LfUpdate;
    s.pcs.scClass1 = false;
    s.pcs.isOverlay = false;
    s.pcs.showableFrame = true;
    s.pcs.disableCdfUpdate = false;
    s.pcs.sliceType = kIslice;
    s.pcs.baseQIdx = 0;
    s.pcs.baseFrameTarget = 0;
    s.frameUpdated = 0;
    s.initialized = true;
}

}  // namespace

void cbrSessionInit(CbrSession& s, std::int64_t bandwidthBps, int width, int height, int bitDepth,
                    double frameRate, int minQpAllowed, int maxQpAllowed, int underShootPct,
                    int overShootPct, int maxIntraBitratePct, int maxInterBitratePct) {
    s = CbrSession{};
    buildKeyframeRcCarriers(s.rc, s.cfg, s.pcs, bandwidthBps, width, height, bitDepth, 0, frameRate);
    s.bandwidthBps = bandwidthBps;
    s.width = width;
    s.height = height;
    s.bitDepth = bitDepth;
    s.frameRate = frameRate;
    s.b64TotalCount = ((width + 15) / 16) * ((height + 15) / 16);
    // P4-12d-2: the resolved user QP bounds override the builder's default
    // 4/63, then the quantizer->qindex mapping + the SVT intra clamp.
    s.cfg.minQpAllowed = minQpAllowed;
    s.cfg.maxQpAllowed = maxQpAllowed;
    s.cfg.bestAllowedQ = kQuantizerToQindex[s.cfg.minQpAllowed];
    s.cfg.worstAllowedQ = kQuantizerToQindex[s.cfg.maxQpAllowed];
    // P4-12i: the carried session's RcConfig takes the resolved tuning knobs.
    s.cfg.underShootPct = underShootPct;
    s.cfg.overShootPct = overShootPct;
    s.cfg.maxIntraBitratePct = maxIntraBitratePct;
    s.cfg.maxInterBitratePct = maxInterBitratePct;
    cbrSessionInitState(s);
}

int cbrSessionPickKeyframe(CbrSession& s, int frameNumber) {
    s.pcs.pictureNumber = frameNumber;
    s.pcs.frameType = kCbrKeyFrame;
    s.pcs.sliceType = kIslice;
    s.pcs.refList0CountTry = 0;
    s.pcs.refList1CountTry = 0;
    s.pcs.thisFrameTarget = calcIframeTargetSizeOnePassCbr(s.rc, s.cfg, s.pcs, 0.0);
    s.pcs.baseFrameTarget = s.pcs.thisFrameTarget;
    return rcPickQAndBoundsNoStatsCbr(s.rc, s.cfg, s.pcs, nullptr, nullptr, nullptr, nullptr,
                                      /*frameUpdated*/ 0, /*intraPeriodLength*/ kCbrIntraPeriodLength);
}

int cbrSessionPickPframe(CbrSession& s, int frameNumber, int refBaseQIdx, std::uint32_t& fullLambda) {
    s.pcs.frameType = kCbrInterFrame;
    s.pcs.pictureNumber = frameNumber;
    s.pcs.showableFrame = true;
    s.pcs.isOverlay = false;
    s.pcs.scClass1 = false;
    s.pcs.updateType = kSvtAv1LfUpdate;
    s.pcs.sliceType = kBslice;
    s.pcs.temporalLayerIndex = 0;
    s.pcs.hierarchicalLevels = 0;
    s.pcs.frameOffset = 0;
    s.pcs.refList0CountTry = 1;
    s.pcs.refList1CountTry = 0;
    // P-frame target from the carried buffer level (rc_vbr_cbr.c:71-95).
    s.pcs.thisFrameTarget = calcPframeTargetSizeOnePassCbr(s.rc, s.cfg);
    s.pcs.baseFrameTarget = s.pcs.thisFrameTarget;

    CbrRefView refList0[1];
    refList0[0] = CbrRefView{kBslice, /*tmpLayerIdx*/ 0, frameNumber - 1};
    const std::uint8_t ref0BaseQIdx[1] = {static_cast<std::uint8_t>(refBaseQIdx)};
    const int q = rcPickQAndBoundsNoStatsCbr(s.rc, s.cfg, s.pcs, refList0, ref0BaseQIdx, nullptr,
                                             nullptr, /*frameUpdated*/ 0,
                                             /*intraPeriodLength*/ kCbrIntraPeriodLength);
    s.pcs.baseQIdx = static_cast<std::uint8_t>(q);
    std::uint32_t fastLambda = 0;
    fullLambda = 0;
    lambdaAssign(s.pcs, fastLambda, fullLambda, s.bitDepth, static_cast<std::uint8_t>(q),
                 /*multiplyLambda*/ false, /*lambdaScaleFactor*/ 128, /*rtc*/ false,
                 /*statsBasedSbLambdaModulation*/ false);
    return q;
}

void cbrSessionPostEncode(CbrSession& s, int frameType, int qIndex, int actualFrameBits) {
    s.pcs.frameType = frameType;
    s.pcs.baseQIdx = qIndex;
    s.pcs.totalNumBits = static_cast<std::uint64_t>(actualFrameBits);
    s.pcs.showableFrame = true;
    s.pcs.disableCdfUpdate = false;
    s.pcs.isOverlay = false;
    s.pcs.scClass1 = false;
    s.pcs.updateType = kSvtAv1LfUpdate;
    s.pcs.sliceType = (frameType == kCbrKeyFrame) ? kIslice : kBslice;
    s.pcs.refList0CountTry = (frameType == kCbrKeyFrame) ? 0 : 1;
    s.pcs.refList1CountTry = 0;
    s.pcs.temporalLayerIndex = 0;
    s.pcs.frameOffset = 0;
    s.pcs.avgCntZeromv = 0;
    const CrRefreshCarrier cr{};
    postencodeUpdate(s.rc, s.cfg, s.pcs, cr, static_cast<std::uint16_t>(s.b64TotalCount), s.bitDepth,
                     s.frameUpdated);
    updateRcCounts(s.rc, s.pcs);
}

}  // namespace l15_rc
