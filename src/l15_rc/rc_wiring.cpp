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
    cfg.minQpAllowed = 0;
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

}  // namespace l15_rc