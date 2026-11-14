// RC4: the resource_coordination_process.c on-the-fly event walks port.
// 1:1 targets: update_input_pic_def (:753-:774), update_rate_info
// (:777-:795), update_frame_rate_info (:798-:816), update_mg_size_info
// (:819-:830), update_preset_info (:840-:855), update_new_param
// (:713-:750) and update_frame_event (:857-:920). The
// svt_aom_assert_err guards map to error returns (named deviation); the
// SVT_ERROR logs are dropped with the skip behavior kept; the mrp clamp
// and the segment/mfmv derivations are PARKED.
#include <doctest.h>

#include <cstdint>

#include "rccoord.h"

namespace {

l18_picmgmt::PrivNode chain2(l18_picmgmt::PrivNode& second, l18_picmgmt::PrivNode& first) {
    first.next = &second;
    second.next = nullptr;
    return first;
}

} // namespace

// update_input_pic_def (:753-:774): RES_CHANGE_EVENT nodes on a key
// picture overwrite the scs dims and raise both change flags.
TEST_CASE("updateInputPicDef applies resolution-change events on key pictures") {
    l18_picmgmt::RcCtxCarrier ctx{};
    l18_picmgmt::RcScs scs{};
    l18_picmgmt::InputPicDef def{};
    def.inputLumaWidth = 640;
    def.inputLumaHeight = 480;
    def.inputPadRight = 8;
    def.inputPadBottom = 16;
    l18_picmgmt::PrivNode node{l18_picmgmt::RES_CHANGE_EVENT_, &def, sizeof(def), nullptr};

    CHECK(l18_picmgmt::updateInputPicDef(&ctx, &node, &scs, true) == l18_picmgmt::EbError::None);
    // The event writes the pads, then updateNewParam recomputes them: 640
    // and 480 are multiples of 8, so both pads round to 0 and the dims
    // stay.
    CHECK(scs.maxInputLumaWidth == 640);
    CHECK(scs.maxInputLumaHeight == 480);
    CHECK(scs.maxInputPadRight == 0);
    CHECK(scs.maxInputPadBottom == 0);
    CHECK(ctx.seqParamChange == true);
    CHECK(ctx.videoResChange == true);

    // Non-key picture: the event is ignored.
    ctx.seqParamChange = false;
    ctx.videoResChange = false;
    l18_picmgmt::RcScs scs2{};
    CHECK(l18_picmgmt::updateInputPicDef(&ctx, &node, &scs2, false) == l18_picmgmt::EbError::None);
    CHECK(scs2.maxInputLumaWidth == 0);
    CHECK(ctx.seqParamChange == false);

    // Wrong size: the assert path.
    l18_picmgmt::PrivNode bad{l18_picmgmt::RES_CHANGE_EVENT_, &def, 3, nullptr};
    CHECK(l18_picmgmt::updateInputPicDef(&ctx, &bad, &scs, true) != l18_picmgmt::EbError::None);

    // Other node types are skipped.
    l18_picmgmt::PrivNode other{l18_picmgmt::RATE_CHANGE_EVENT_, &def, sizeof(def), nullptr};
    CHECK(l18_picmgmt::updateInputPicDef(&ctx, &other, &scs, true) == l18_picmgmt::EbError::None);
}

// update_rate_info (:777-:795): a non-zero seq_qp overwrites the qp, a
// non-zero target_bit_rate overwrites both scs and ctx, and every
// RATE_CHANGE_EVENT raises bitrate_changed.
TEST_CASE("updateRateInfo applies the rate events with the zero-guards") {
    l18_picmgmt::RcCtxCarrier ctx{};
    l18_picmgmt::RcScs scs{};
    l18_picmgmt::RateInfo info{};
    info.seqQp = 0;          // zero: NOT applied
    info.targetBitRate = 0;  // zero: NOT applied
    l18_picmgmt::PrivNode n1{l18_picmgmt::RATE_CHANGE_EVENT_, &info, sizeof(info), nullptr};

    CHECK(l18_picmgmt::updateRateInfo(&ctx, &n1, &scs) == l18_picmgmt::EbError::None);
    CHECK(scs.qp == 0); // unchanged (was 0)
    CHECK(scs.targetBitRate == 0);
    CHECK(ctx.bitrateChanged == true);
    CHECK(ctx.runtimeTargetBitRate == 0);

    // Non-zero: both applied.
    info.seqQp = 42;
    info.targetBitRate = 1500000;
    ctx.bitrateChanged = false;
    CHECK(l18_picmgmt::updateRateInfo(&ctx, &n1, &scs) == l18_picmgmt::EbError::None);
    CHECK(scs.qp == 42);
    CHECK(scs.targetBitRate == 1500000);
    CHECK(ctx.runtimeTargetBitRate == 1500000);
    CHECK(ctx.bitrateChanged == true);

    // Zero qp with non-zero bitrate: only the bitrate moves.
    info.seqQp = 0;
    scs.qp = 42;
    CHECK(l18_picmgmt::updateRateInfo(&ctx, &n1, &scs) == l18_picmgmt::EbError::None);
    CHECK(scs.qp == 42);

    // Wrong size: assert.
    l18_picmgmt::PrivNode bad{l18_picmgmt::RATE_CHANGE_EVENT_, &info, 2, nullptr};
    CHECK(l18_picmgmt::updateRateInfo(&ctx, &bad, &scs) != l18_picmgmt::EbError::None);
}

// update_frame_rate_info (:798-:816): unconditional overwrite + the
// double frame_rate + the runtime stamping.
TEST_CASE("updateFrameRateInfo overwrites and derives the double rate") {
    l18_picmgmt::RcCtxCarrier ctx{};
    l18_picmgmt::RcScs scs{};
    l18_picmgmt::FrameRateInfo info{30, 1};
    l18_picmgmt::PrivNode n{l18_picmgmt::FRAME_RATE_CHANGE_EVENT_, &info, sizeof(info), nullptr};

    CHECK(l18_picmgmt::updateFrameRateInfo(&ctx, &n, &scs) == l18_picmgmt::EbError::None);
    CHECK(scs.frameRateNumerator == 30);
    CHECK(scs.frameRateDenominator == 1);
    CHECK(scs.frameRate == doctest::Approx(30.0));
    CHECK(ctx.runtimeFrameRateNumerator == 30);
    CHECK(ctx.runtimeFrameRateDenominator == 1);
    CHECK(ctx.frameRateChanged == true);

    // 30000/1001.
    info.frameRateNumerator = 30000;
    info.frameRateDenominator = 1001;
    CHECK(l18_picmgmt::updateFrameRateInfo(&ctx, &n, &scs) == l18_picmgmt::EbError::None);
    CHECK(scs.frameRate == doctest::Approx(30000.0 / 1001.0));

    // Wrong size: assert.
    l18_picmgmt::PrivNode bad{l18_picmgmt::FRAME_RATE_CHANGE_EVENT_, &info, 4, nullptr};
    CHECK(l18_picmgmt::updateFrameRateInfo(&ctx, &bad, &scs) != l18_picmgmt::EbError::None);
}

// update_mg_size_info (:819-:830): the hierarchical levels.
TEST_CASE("updateMgSizeInfo records the new hierarchical layers") {
    l18_picmgmt::RcCtxCarrier ctx{};
    l18_picmgmt::MgSizeInfo info{3};
    l18_picmgmt::PrivNode n{l18_picmgmt::MG_SIZE_CHANGE_EVENT_, &info, sizeof(info), nullptr};
    CHECK(l18_picmgmt::updateMgSizeInfo(&ctx, &n) == l18_picmgmt::EbError::None);
    CHECK(ctx.newHierarchicalLayers == 3);

    l18_picmgmt::PrivNode bad{l18_picmgmt::MG_SIZE_CHANGE_EVENT_, &info, 1, nullptr};
    CHECK(l18_picmgmt::updateMgSizeInfo(&ctx, &bad) != l18_picmgmt::EbError::None);
}

// update_preset_info (:840-:855): a DIFFERENT mode updates the runtime
// preset; the same mode is a no-op (the mrp clamp inside is PARKED).
TEST_CASE("updatePresetInfo applies only a changed preset") {
    l18_picmgmt::RcCtxCarrier ctx{};
    ctx.runtimeEncMode = 7;
    l18_picmgmt::RcScs scs{};
    l18_picmgmt::PresetInfo info{5};
    l18_picmgmt::PrivNode n{l18_picmgmt::PRESET_CHANGE_EVENT_, &info, sizeof(info), nullptr};

    CHECK(l18_picmgmt::updatePresetInfo(&ctx, &n, &scs) == l18_picmgmt::EbError::None);
    CHECK(ctx.runtimeEncMode == 5);

    // Same mode: no change (and no clamp call in the port - parked).
    CHECK(l18_picmgmt::updatePresetInfo(&ctx, &n, &scs) == l18_picmgmt::EbError::None);
    CHECK(ctx.runtimeEncMode == 5);

    l18_picmgmt::PrivNode bad{l18_picmgmt::PRESET_CHANGE_EVENT_, &info, 9, nullptr};
    CHECK(l18_picmgmt::updatePresetInfo(&ctx, &bad, &scs) != l18_picmgmt::EbError::None);
}

// update_new_param (:713-:750): the pad rounding (MIN_BLOCK_SIZE = 8, the
// w + (w % 8)-style literal form is NOT used here - the pad is
// MIN_BLOCK_SIZE - (w % 8)), the chroma dims, the seq-header max dims
// ladder and the landed deriveInputResolution. The set_mfmv_config and
// set_segments_numbers calls are PARKED.
TEST_CASE("updateNewParam pads, derives the chroma dims and the max frame dims") {
    l18_picmgmt::RcScs scs{};
    scs.maxInputLumaWidth = 100;  // %8 = 4 -> pad_right 4, width 104
    scs.maxInputLumaHeight = 33;  // %8 = 1 -> pad_bottom 7, height 40
    scs.subsamplingX = 1;
    scs.subsamplingY = 1;
    scs.forcedMaxFrameWidth = 0;
    scs.forcedMaxFrameHeight = 0;
    scs.sframeDist = 0;
    scs.sframePosis = false;

    l18_picmgmt::updateNewParam(&scs, 7);

    CHECK(scs.maxInputPadRight == 4);
    CHECK(scs.maxInputLumaWidth == 104);
    CHECK(scs.maxInputPadBottom == 7);
    CHECK(scs.maxInputLumaHeight == 40);
    CHECK(scs.chromaWidth == 52);
    CHECK(scs.chromaHeight == 20);
    CHECK(scs.sourceWidth == 104);
    CHECK(scs.sourceHeight == 40);
    // No forced dims, no sframes: the max dims are the input dims.
    CHECK(scs.seqHeaderMaxFrameWidth == 104);
    CHECK(scs.seqHeaderMaxFrameHeight == 40);
    // deriveInputResolution over 104*40 = 4160 pixels -> 360p range
    // (4160 < 0x4CE00=315k? yes, and > 0x28500=165k -> 360p? 4160 < 165k ->
    // 240p).
    CHECK(scs.inputResolution == l18_picmgmt::INPUT_SIZE_240p_RANGE);

    // An sframe config with no forced dims bumps the max to 16384/8704.
    l18_picmgmt::RcScs scs2{};
    scs2.maxInputLumaWidth = 1920;
    scs2.maxInputLumaHeight = 1080;
    scs2.subsamplingX = 1;
    scs2.subsamplingY = 1;
    scs2.sframeDist = 32;
    l18_picmgmt::updateNewParam(&scs2, 7);
    CHECK(scs2.seqHeaderMaxFrameWidth == 16384);
    CHECK(scs2.seqHeaderMaxFrameHeight == 8704);

    // Forced dims win over the sframe bump.
    l18_picmgmt::RcScs scs3{};
    scs3.maxInputLumaWidth = 1920;
    scs3.maxInputLumaHeight = 1080;
    scs3.subsamplingX = 1;
    scs3.subsamplingY = 1;
    scs3.forcedMaxFrameWidth = 1000;
    scs3.forcedMaxFrameHeight = 500;
    scs3.sframeDist = 32;
    l18_picmgmt::updateNewParam(&scs3, 7);
    CHECK(scs3.seqHeaderMaxFrameWidth == 1000);
    CHECK(scs3.seqHeaderMaxFrameHeight == 500);
}

// update_frame_event (:857-:920): the ref-mgmt ids, the quality ORs, the
// resize stamping through the landed retrieveResizeEvent and the roi gate.
TEST_CASE("updateFrameEvent walks the node chain and stamps the pcs") {
    l18_picmgmt::RcCtxCarrier ctx{};
    ctx.encCtxResizeEvt.scaleDenom = 12;
    ctx.encCtxResizeEvt.scaleKfDenom = 4;
    l18_picmgmt::RcScs scs{};
    scs.resizeMode = l18_picmgmt::RESIZE_RANDOM_ACCESS_;
    std::int64_t starts[1] = {9};
    scs.frameScaleEvts.evtNum = 1;
    scs.frameScaleEvts.startFrameNums = starts;
    scs.frameScaleEvts.resizeDenoms = nullptr;
    scs.frameScaleEvts.resizeKfDenoms = nullptr;

    l18_picmgmt::RefFrameScale scaling{1, 6, 6};
    l18_picmgmt::ComputeQualityInfo quality{true, false};
    l18_picmgmt::RefFrameCmd storeCmd{5};
    l18_picmgmt::RefFrameCmd useCmd{7};
    l18_picmgmt::PrivNode nScaling{l18_picmgmt::REF_FRAME_SCALING_EVENT_, &scaling, sizeof(scaling), nullptr};
    l18_picmgmt::PrivNode nQuality{l18_picmgmt::COMPUTE_QUALITY_EVENT_, &quality, sizeof(quality), nullptr};
    l18_picmgmt::PrivNode nStore{l18_picmgmt::REF_STORE_EVENT_, &storeCmd, sizeof(storeCmd), nullptr};
    l18_picmgmt::PrivNode nUse{l18_picmgmt::REF_USE_EVENT_, &useCmd, sizeof(useCmd), nullptr};
    nScaling.next = &nQuality;
    nQuality.next = &nStore;
    nStore.next = &nUse;

    l18_picmgmt::PpcsEventCarrier pcs{};
    pcs.inputNodes = &nScaling;
    pcs.computePsnr = true; // stays true through the OR
    pcs.computeSsim = false;
    pcs.resizeEvtOut = &pcs.resizeEvtLocal;
    pcs.enableRoiMap = false;

    l18_picmgmt::updateFrameEvent(&pcs, &ctx, &scs, 9);

    CHECK(pcs.refMgmtStoreId == 5);
    CHECK(pcs.refMgmtUseId == 7);
    CHECK(pcs.refMgmtClearId == 0);
    CHECK(pcs.rcResetFlag == true); // from BOTH the scaling event and the resize scan
    CHECK(pcs.computePsnr == true);
    CHECK(pcs.computeSsim == false);
    // Order fact: the scaling node overwrote the enc_ctx event, then the
    // resize scan (pic 9 matches) rewrote it with the null-array default
    // denoms of 8 - the scan wins.
    CHECK(ctx.encCtxResizeEvt.scaleDenom == 8);
    CHECK(ctx.encCtxResizeEvt.scaleKfDenom == 8);
    CHECK(ctx.encCtxResizeEvt.scaleMode == l18_picmgmt::RESIZE_FIXED_);
    CHECK(pcs.resizeEvtLocal.scaleDenom == 8);
    CHECK(pcs.resizeEvtLocal.scaleKfDenom == 8);
}

// The duplicate ref-mgmt event keeps the FIRST id (the defensive
// keep-first branch, :897-:909).
TEST_CASE("updateFrameEvent keeps the first duplicate ref-mgmt id") {
    l18_picmgmt::RcCtxCarrier ctx{};
    l18_picmgmt::RcScs scs{};
    l18_picmgmt::RefFrameCmd c1{3};
    l18_picmgmt::RefFrameCmd c2{4};
    l18_picmgmt::PrivNode n1{l18_picmgmt::REF_STORE_EVENT_, &c1, sizeof(c1), nullptr};
    l18_picmgmt::PrivNode n2{l18_picmgmt::REF_STORE_EVENT_, &c2, sizeof(c2), nullptr};
    n1.next = &n2;

    l18_picmgmt::PpcsEventCarrier pcs{};
    pcs.inputNodes = &n1;
    pcs.resizeEvtOut = &pcs.resizeEvtLocal;

    l18_picmgmt::updateFrameEvent(&pcs, &ctx, &scs, 0);
    CHECK(pcs.refMgmtStoreId == 3); // first kept

    // A malformed node (bad size) is skipped silently (the SVT_ERROR path).
    l18_picmgmt::RefFrameCmd c3{8};
    l18_picmgmt::PrivNode bad{l18_picmgmt::REF_USE_EVENT_, &c3, 2, nullptr};
    l18_picmgmt::PrivNode good{l18_picmgmt::REF_USE_EVENT_, &c3, sizeof(c3), nullptr};
    l18_picmgmt::PpcsEventCarrier pcs2{};
    pcs2.inputNodes = &bad;
    bad.next = &good;
    pcs2.resizeEvtOut = &pcs2.resizeEvtLocal;
    l18_picmgmt::updateFrameEvent(&pcs2, &ctx, &scs, 0);
    CHECK(pcs2.refMgmtUseId == 8); // from the good node
}
