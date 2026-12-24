// A4 slice 5: the sig_deriv family - the genuinely-absent two mode-decision-config
// dispatchers (rtc / allintra) + should_disable_cdf_update.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_mode_config.c
//   should_disable_cdf_update (:9559-9576)
//   svt_aom_sig_deriv_mode_decision_config_rtc   (:9578-:9991)
//   svt_aom_sig_deriv_mode_decision_config_allintra (:9993-:10230)
// Carrier pattern: lean carrier structs threaded as parameters (the mode_config.h
// precedent), helpers called from mode_config (landed, camelCase).
#include <doctest.h>
#include <algorithm>
#include <cstdint>

#include "sig_deriv.h"

using namespace l16_rdo::mode_config;
using namespace l16_rdo::sig_deriv;

// Independent transcription of should_disable_cdf_update (:9559-:9576).
static bool oracleShouldDisableCdfUpdate(int encMode, bool isISlice, int framesSinceKey,
                                         int framesSinceCdfUpdate) {
    if (isISlice) return false;
    if (encMode <= 10 /* ENC_M10 */) return false;
    const int warmup = 30;
    const int refresh = 8;
    return (framesSinceKey >= warmup && framesSinceCdfUpdate < refresh);
}

TEST_CASE("should_disable_cdf_update - every wall cell, vs the oracle") {
    for (int encMode = -1; encMode <= 13; ++encMode) {
        for (int isISlice = 0; isISlice <= 1; ++isISlice) {
            for (int framesSinceKey = 0; framesSinceKey <= 40; framesSinceKey += 10) {
                for (int framesSinceCdfUpdate = 0; framesSinceCdfUpdate <= 12; framesSinceCdfUpdate += 4) {
                    const bool want = oracleShouldDisableCdfUpdate(
                        encMode, isISlice != 0, framesSinceKey, framesSinceCdfUpdate);
                    const bool got = l16_rdo::sig_deriv::shouldDisableCdfUpdate(
                        static_cast<EncMode>(encMode), isISlice != 0, framesSinceKey, framesSinceCdfUpdate);
                    CHECK(got == want);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Independent oracle for deriveMdCfgRtc - test-side transcription of the
// composition ladders (enc_mode_config.c:9578-:9991). The inner helpers
// (landed camelCase fns, independently tested in test_mode_config.cpp)
// are called directly; the composition-specific ladders are transcribed
// here.
// ---------------------------------------------------------------------------

static constexpr std::uint8_t kStyleSwitchableFilter = 4;   // definitions.h:818-827 (SWITCHABLE)
static constexpr std::uint8_t kStyleEighttapRegular = 0;  // definitions.h:818-827 (EIGHTTAP_REGULAR)
static constexpr std::uint8_t kStyleTxModeSelect = 1;     // definitions.h:1008-1013 (TX_MODE_SELECT)
static constexpr std::uint8_t kStyleTxModeLargest = 0;    // definitions.h:1008-1013 (TX_MODE_LARGEST)
static constexpr std::uint16_t kStyleLambdaWeightNeutral = 128;  // definitions.h:1647

static void oracleRtc(const MdCfgRtcPcs& in, MdCfgRtcOut& out) {
    const EncMode encMode = in.encMode;
    const bool isBase = in.isBase;
    const bool isISlice = in.isISlice;
    const bool transitionPresent = in.transitionPresent;
    const bool useFlatIpp = in.hierarchicalLevels == 0;
    const uint32_t sqQp = in.sqQp;
    const ResolutionRange inputResolution = in.inputResolution;

    // FTR_RTC_INTER_PALETTE gate (:9596-:9600)
    out.paletteLevel = static_cast<std::uint8_t>(in.paletteLevel);
    out.allowScreenContentTools = in.allowScreenContentTools;
    if (in.ftrRtcInterPalette && !isISlice && in.paletteLevel && in.normMeDist == 0) {
        out.paletteLevel = 0;
        l16_rdo::mode_config::PaletteCtrls paletteCtrls{};
        l16_rdo::mode_config::setPaletteLevel(paletteCtrls, 0);
        out.allowScreenContentTools = in.allowIntrabc ? true : false;
    }

    // MFMV (:9602-:9617)
    std::uint8_t mfmvLevel = 0;
    if (isISlice || !in.mfmvEnabled || in.errorResilientMode) {
        mfmvLevel = 0;
    } else {
        if (in.fastDecode == 0 || static_cast<int>(inputResolution) <= 1 /* INPUT_SIZE_360p_RANGE */) {
            if (encMode <= ENC_M8) {
                mfmvLevel = (static_cast<int>(inputResolution) <= 1) ? 1 : 2;
            } else {
                mfmvLevel = (static_cast<int>(inputResolution) <= 1) ? 1 : 4;
            }
        } else {
            mfmvLevel = 4;
        }
    }
    l16_rdo::mode_config::MfmvPcs mfmv{};
    mfmv.isBase = isBase;
    mfmv.scsTpl = in.tpl;
    mfmv.r0Gen = in.r0Gen;
    mfmv.r0 = in.r0;
    mfmv.isISlice = isISlice;
    mfmv.isBSlice = !isISlice;
    mfmv.refList1CountTry = in.refList1CountTry;
    mfmv.refL0MfmvUsed = in.refL0MfmvUsed;
    mfmv.refL1MfmvUsed = in.refL1MfmvUsed;
    l16_rdo::mode_config::mfmvCtrls(mfmv, mfmvLevel);
    out.useRefFrameMvs = mfmv.useRefFrameMvs;

    // RDOQ (:9618-:9635)
    if (useFlatIpp) {
        if (encMode <= ENC_M7)       out.rdoqLevel = 1;
        else if (encMode <= ENC_M10) out.rdoqLevel = isISlice ? 1 : 0;
        else                        out.rdoqLevel = 0;
    } else {
        if (encMode <= ENC_M8)       out.rdoqLevel = 1;
        else if (encMode <= ENC_M10) out.rdoqLevel = isISlice ? 1 : 0;
        else                        out.rdoqLevel = 0;
    }
    out.coeffShavingLevel = out.rdoqLevel ? 0 : 1;  // :9637-:9641
    // rate_est_level (:9642-:9646)
    if (encMode <= ENC_M10) {
        out.rateEstLevel = (in.hierarchicalLevels == 1 && encMode == ENC_M10) ? 0 : 1;
    } else {
        out.rateEstLevel = 0;
    }
    // CDF controls (:9647-:9654)
    const std::uint8_t updateCdfLevel = l16_rdo::mode_config::getUpdateCdfLevelRtc(encMode, isISlice);
    l16_rdo::mode_config::CdfSetPcs cdfPcs{};
    cdfPcs.isISlice = isISlice;
    cdfPcs.rateEstLevel = out.rateEstLevel;
    cdfPcs.rdoqLevel = out.rdoqLevel;
    out.cdfCtrls = l16_rdo::mode_config::CdfCtrls{};
    l16_rdo::mode_config::setCdfCtrls(out.cdfCtrls, cdfPcs, updateCdfLevel);

    out.picFilterIntraLevel = l16_rdo::mode_config::getFilterIntraLevelRtc();  // :9656
    out.useAccuratePartCtx = encMode <= ENC_M7;                                  // :9657-:9661

    // disable_cdf_update (:9663-:9666) - the reference: if (!already) {}
    out.disableCdfUpdate = in.disableCdfUpdateAlreadySet
        ? true
        : l16_rdo::sig_deriv::shouldDisableCdfUpdate(encMode, isISlice, in.framesSinceKey, in.framesSinceCdfUpdate);

    // allow_high_precision_mv (:9667-:9672)
    out.allowHighPrecisionMv =
        (in.baseQIdx < 128 /* HIGH_PRECISION_MV_QTHRESH_0 */ ||
         (in.refHpPercentage > 50 /* HIGH_PRECISION_REF_PERC_TH */ &&
          in.baseQIdx < 196 /* HIGH_PRECISION_MV_QTHRESH_1 */)) &&
        static_cast<int>(in.scsInputResolution) <= 2 /* INPUT_SIZE_480p_RANGE */;

    // wm / allow_warped_motion (:9673-:9681) - wm_level = 0 always
    out.allowWarpedMotion = false;
    out.isMotionModeSwitchable = false;  // frm_hdr->is_motion_mode_switchable (:9683)
    out.picObmcLevel = l16_rdo::mode_config::getObmcLevel(encMode, sqQp, in.seqQpMod);  // :9684
    out.isMotionModeSwitchable = (out.isMotionModeSwitchable || out.picObmcLevel != 0);   // :9686

    // approx_inter_rate (:9687-:9691)
    out.approxInterRate = encMode <= ENC_M8 ? 0 : 2;

    // skip_intra (:9692-:9700)
    if (isISlice || transitionPresent) {
        out.skipIntra = false;
    } else {
        if (encMode <= ENC_M8) {
            out.skipIntra = false;
        } else {
            out.skipIntra = in.normMeDist > 5000 ? false : true;
        }
    }

    // intra levels (:9704-:9708)
    std::uint32_t intraLevel = 0;
    std::uint32_t distBasedAngIntraLevel = 0;
    l16_rdo::mode_config::getIntraModeLevelsRtc(encMode, isISlice, transitionPresent ? 1 : 0, useFlatIpp,
                                                 &intraLevel, &distBasedAngIntraLevel);
    out.intraLevel = static_cast<std::uint8_t>(intraLevel);
    out.distBasedAngIntraLevel = static_cast<std::uint8_t>(distBasedAngIntraLevel);

    // cand_reduction_level (:9709-:9718)
    out.candReductionLevel = 0;
    if (isISlice) {
        out.candReductionLevel = 0;
    } else {
        out.candReductionLevel = 1;
    }
    if (in.rcStatGenPassMode) {
        out.candReductionLevel = 6;
    }

    // txt_level (:9720-:9728)
    out.txtLevel = 0;
    if (encMode <= ENC_M8) {
        out.txtLevel = isBase ? 7 : 9;
    } else if (encMode <= ENC_M11) {
        out.txtLevel = 9;
    } else {
        out.txtLevel = 0;
    }

    // tx_shortcut_level (:9730-:9738)
    out.txShortcutLevel = 0;
    if (encMode <= ENC_M7) {
        out.txShortcutLevel = 0;
    } else if (encMode <= ENC_M9) {
        out.txShortcutLevel = isISlice ? 0 : 3;
    } else {
        out.txShortcutLevel = 3;
    }

    // pd0_cost_bias_weight (:9741-:9745)
    out.pd0CostBiasWeight = encMode <= ENC_M12 ? 0 : 600;

    // interpolation_search_level (:9747-:9761)
    out.interpolationSearchLevel = 0;
    if (encMode <= ENC_M7) {
        out.interpolationSearchLevel = 2;
    } else if (encMode <= ENC_M10) {
        out.interpolationSearchLevel = 4;
        if (!isBase) {
            static const std::uint8_t th[7] = {100, 100, 85, 50, 30, 30, 30};
            const std::uint8_t skipArea = in.refSkipPercentage;
            if (skipArea > th[static_cast<int>(inputResolution)]) {
                out.interpolationSearchLevel = 0;
            }
        }
    } else {
        out.interpolationSearchLevel = 0;
    }
    out.interpolationFilter = out.interpolationSearchLevel ? kStyleSwitchableFilter : kStyleEighttapRegular;

    out.chromaLevel = l16_rdo::mode_config::getChromaLevelRtc(encMode);  // :9764

    // cfl_level (:9766-:9781)
    out.cflLevel = 0;
    if (useFlatIpp) {
        if (encMode <= ENC_M7) {
            out.cflLevel = isBase ? 1 : 2;
        } else if (encMode <= ENC_M12) {
            out.cflLevel = isISlice ? 2 : 0;
        } else {
            out.cflLevel = 0;
        }
    } else {
        if (encMode <= ENC_M12) {
            out.cflLevel = isISlice ? 2 : 0;
        } else {
            out.cflLevel = 0;
        }
    }

    // new/uni/bih (:9784-:9789)
    out.newNearestNearCombInjection = 0;
    out.unipred3x3Injection = 0;
    out.bipred3x3Injection = 0;

    out.interCompoundMode = l16_rdo::mode_config::getInterCompoundLevel(encMode);  // :9791

    // dist_based_ref_pruning (:9794-:9806)
    if (in.refList0CountTry > 1 || in.refList1CountTry > 1) {
        if (encMode <= ENC_M9) {
            out.distBasedRefPruning = isBase ? 2 : 5;
        } else {
            if (in.coeffLvl == 0 /* VLOW_LVL */ || in.coeffLvl == 1 /* LOW_LVL */) {
                out.distBasedRefPruning = isBase ? 2 : 6;
            } else {
                out.distBasedRefPruning = isBase ? 3 : 6;
            }
        }
    } else {
        out.distBasedRefPruning = 0;
    }

    out.spatialSseFullLoopLevel = 3;  // :9809
    out.nsqGeomLevel = l16_rdo::mode_config::getNsqGeomLevelRtc();  // :9812
    {
        l16_rdo::mode_config::NsqSearchLvlPcs nsq{};
        nsq.isBase = isBase;
        nsq.r0Gen = in.r0Gen;
        nsq.isISlice = isISlice;
        nsq.r0 = in.r0;
        nsq.temporalLayerIndex = in.temporalLayerIndex;
        nsq.seqQpMod = in.seqQpMod;
        out.nsqSearchLevel = l16_rdo::mode_config::getNsqSearchLevelRtc(nsq, in.coeffLvl, sqQp);  // :9813
    }

    // inter_intra_level (:9816-:9820)
    if (!isISlice && in.enableInterintraCompound) {
        out.interIntraLevel = l16_rdo::mode_config::getInterIntraLevel(encMode, transitionPresent ? 1 : 0);
    } else {
        out.interIntraLevel = 0;
    }

    // txs_level (:9822-:9828)
    out.txsLevel = 0;
    if (encMode <= ENC_M7) {
        out.txsLevel = isBase ? 2 : 0;
    } else if (encMode <= ENC_M11) {
        out.txsLevel = isISlice ? 4 : 0;
    } else {
        out.txsLevel = 0;
    }
    // QP-banding (:9830-:9834)
    if (out.txsLevel && in.seqQpMod) {
        if (sqQp > 58 && (in.seqQpMod == 1 || in.seqQpMod == 2)) {
            out.txsLevel = out.txsLevel == 1 ? out.txsLevel : (std::uint8_t)(out.txsLevel - 1);
        }
    }
    out.txMode = out.txsLevel ? kStyleTxModeSelect : kStyleTxModeLargest;  // :9836

    out.nicLevel = l16_rdo::mode_config::getNicLevelRtc(encMode);  // :9838

    // SQ me-search / NSQ me-search / PME (:9840-:9858)
    out.mdSqMvSearchLevel = 0;
    out.mdNsqMvSearchLevel = 2;
    if (useFlatIpp) {
        out.mdPmeLevel = encMode <= ENC_M7 ? 4 : 0;
    } else {
        out.mdPmeLevel = encMode <= ENC_M8 ? 4 : 0;
    }
    // me_subpel_level (:9859-:9865)
    if (encMode <= ENC_M9) {
        out.meSubpelLevel = 4;
    } else if (encMode <= ENC_M12) {
        out.meSubpelLevel = 6;
    } else {
        out.meSubpelLevel = 9;
    }
    out.pmeSubpelLevel = 2;  // :9866
    // mds0_level (:9868-:9872)
    if (encMode <= ENC_M9) {
        out.mds0Level = isISlice ? 0 : 2;
    } else {
        out.mds0Level = 2;
    }
    out.picDisallow4x4 = l16_rdo::mode_config::getDisallow4x4Rtc();  // :9876
    // bypass_encdec (:9882-:9886)
    if (!in.segmentationEnabled) {
        out.picBypassEncdec = l16_rdo::mode_config::getBypassEncdecRtc(encMode, in.encoderBitDepth) != 0;
    } else {
        out.picBypassEncdec = false;
    }

    // set_pic_pd0_lvl_rtc (:9891-:9893)
    l16_rdo::mode_config::PicPd0Pcs pd0{};
    pd0.temporalLayerIndex = in.temporalLayerIndex;
    pd0.isISlice = isISlice;
    pd0.transitionPresent = transitionPresent ? 1 : 0;
    pd0.coeffLvl = in.coeffLvl;
    pd0.inputResolution = inputResolution;
    pd0.seqQpMod = in.seqQpMod;
    pd0.qp = sqQp;
    pd0.superBlockSize = in.superBlockSize;
    pd0.isBase = isBase;
    pd0.picPd0Lvl = 0;
    l16_rdo::mode_config::setPicPd0LvlRtc(pd0, encMode);
    out.picPd0Lvl = pd0.picPd0Lvl;

    // pic_depth_removal_level (:9894-:9908)
    if (transitionPresent) {
        out.picDepthRemovalLevel = 0;
    } else if (encMode <= ENC_M8) {
        out.picDepthRemovalLevel = 0;
    } else if (encMode <= ENC_M9) {
        out.picDepthRemovalLevel = 4;
    } else if (encMode <= ENC_M10) {
        out.picDepthRemovalLevel = 5;
    } else if (encMode <= ENC_M11) {
        out.picDepthRemovalLevel = 6;
    } else if (encMode <= ENC_M12) {
        out.picDepthRemovalLevel = in.picAvgVariance < 350 /* kRtcUltraLowVarianceTh */ ? 6 : 7;
    } else {
        out.picDepthRemovalLevel = 7;
    }

    // pic_block_based_depth_refinement_level (:9909-:9925)
    if (in.scClass5) {
        if (encMode <= ENC_M7) {
            out.picBlockBasedDepthRefinementLevel = isISlice ? 6 : 9;
        } else if (encMode <= ENC_M8) {
            out.picBlockBasedDepthRefinementLevel = isISlice ? 7 : 10;
        } else if (encMode <= ENC_M9) {
            out.picBlockBasedDepthRefinementLevel = isISlice ? 8 : 10;
        } else {
            out.picBlockBasedDepthRefinementLevel = isISlice ? 9 : 10;
        }
    } else {
        if (encMode <= ENC_M7) {
            out.picBlockBasedDepthRefinementLevel = 8;
        } else {
            out.picBlockBasedDepthRefinementLevel = 10;
        }
    }

    // pic_lpd1_lvl (:9927-:9957)
    const bool lpd1LowVar = in.picAvgVariance < 1000 /* kRtcLowVarianceTh */;
    const bool lpd1UltraLowVar = in.picAvgVariance < 350 /* kRtcUltraLowVarianceTh */;
    if (isISlice) {
        out.picLpd1Lvl = 0;
    } else if (encMode <= ENC_M7) {
        out.picLpd1Lvl = useFlatIpp ? 1 : 0;
    } else if (encMode <= ENC_M9) {
        out.picLpd1Lvl = 2;
    } else if (encMode <= ENC_M10) {
        out.picLpd1Lvl = isBase ? 0 : (lpd1LowVar ? 3 : 4);
    } else if (encMode <= ENC_M11) {
        out.picLpd1Lvl = isBase ? 2 : (lpd1LowVar ? 3 : 5);
    } else if (encMode <= ENC_M12) {
        out.picLpd1Lvl = isBase ? 4 : (lpd1LowVar ? 5 : 8);
        if (isBase && in.hierarchicalLevels == 1) {
            out.picLpd1Lvl = 5;
        }
    } else {
        out.picLpd1Lvl = isBase ? (lpd1LowVar ? 4 : 6) : (lpd1UltraLowVar ? 5 : (lpd1LowVar ? 6 : 8));
        if (isBase && in.hierarchicalLevels == 1) {
            out.picLpd1Lvl = 6;
        }
    }
    // lpd1 gate (:9954-:9957)
    if (out.picLpd1Lvl && !(in.hbdMd == 0 && out.picDisallow4x4 && in.superBlockSize == 64)) {
        out.picLpd1Lvl = 0;
    }

    // lambda_weight (:9959-:9976)
    out.lambdaWeight = 0;
    if (in.tune == 3 /* TUNE_IQ */) {
        const std::uint32_t a = in.pictureQp * 4;
        const std::uint32_t b = (63u - in.pictureQp) * 3;
        std::uint32_t m = a < b ? a : b;
        if (m > 72) m = 72;
        out.lambdaWeight = static_cast<std::uint16_t>(m + 128);
    }
    // extended CRF (:9971-:9976)
    if (sqQp == 63 /* kMaxQpValue */ && in.extendedCrfQindexOffset) {
        if (out.lambdaWeight == 0) {
            out.lambdaWeight = kStyleLambdaWeightNeutral;
        }
        out.lambdaWeight = static_cast<std::uint16_t>(out.lambdaWeight + in.extendedCrfQindexOffset * 28);
    }

    // DLF (:9978-:9990)
    std::uint8_t dlfLevel = 0;
    if (in.enableDlfFlag && !in.allowIntrabc) {
        l16_rdo::mode_config::EncMode dlfEncMode = encMode;
        if (in.enableDlfFlag == 2) {
            dlfEncMode = static_cast<l16_rdo::mode_config::EncMode>(std::max(-1 /* ENC_MR */, static_cast<int>(encMode) - 3));
        }
        l16_rdo::mode_config::DlfPcs dlf{};
        dlf.refSkipPercentage = in.refSkipPercentage;
        dlf.coeffLvl = in.coeffLvl;
        dlfLevel = l16_rdo::mode_config::getDlfLevelRtc(dlf, dlfEncMode, isBase ? 1 : 0);
    }
    out.dlfCtrls = l16_rdo::mode_config::DlfCtrls{};
    l16_rdo::mode_config::setDlfCtrls(out.dlfCtrls, dlfLevel);
}

static l16_rdo::sig_deriv::MdCfgRtcPcs RtcFixture(l16_rdo::mode_config::EncMode encMode,
                                                  bool isBase, bool isISlice, bool useFlatIpp,
                                                  bool transitionPresent, bool segEnabled,
                                                  std::uint32_t qp, std::uint8_t seqQpMod,
                                                  std::uint32_t picAvgVariance,
                                                  bool enableDlf,
                                                  l16_rdo::mode_config::ResolutionRange inputRes,
                                                  bool allowIntrabc) {
    l16_rdo::sig_deriv::MdCfgRtcPcs in{};
    in.encMode = encMode;
    in.isBase = isBase;
    in.inputResolution = inputRes;
    in.scsInputResolution = inputRes;
    in.isISlice = isISlice;
    in.scClass5 = 0;
    in.fastDecode = 0;
    in.transitionPresent = transitionPresent;
    in.sqQp = qp;
    in.hierarchicalLevels = useFlatIpp ? 0 : 1;
    in.paletteLevel = 0;
    in.normMeDist = 0;
    in.ftrRtcInterPalette = 1;
    in.mfmvEnabled = 1;
    in.errorResilientMode = false;
    in.frameType = l16_rdo::mode_config::INTER_FRAME;
    in.allowScreenContentTools = false;
    in.allowIntrabc = allowIntrabc;
    in.frameSuperresEnabled = false;
    in.resizeMode = 0;
    in.tune = 0;
    in.pictureQp = 24;
    in.extendedCrfQindexOffset = 0;
    in.enableDlfFlag = enableDlf ? 1 : 0;
    in.segmentationEnabled = segEnabled;
    in.encoderBitDepth = 8;
    in.seqQpMod = seqQpMod;
    in.rcStatGenPassMode = 0;
    in.refSkipPercentage = 50;
    in.coeffLvl = 2;
    in.baseQIdx = 85;
    in.refHpPercentage = 20;
    in.picAvgVariance = picAvgVariance;
    in.picSbWidth = 8;
    in.picSbHeight = 8;
    in.hbdMd = 0;
    in.superBlockSize = 64;
    in.temporalLayerIndex = 0;
    in.r0Gen = false;
    in.r0 = 0.0;
    in.refList0CountTry = 1;
    in.refList1CountTry = 1;
    in.refL0MfmvUsed = false;
    in.refL1MfmvUsed = false;
    in.tpl = false;
    in.enableInterintraCompound = true;
    in.framesSinceKey = 0;
    in.framesSinceCdfUpdate = 0;
    in.disableCdfUpdateAlreadySet = false;
    return in;
}

TEST_CASE("deriveMdCfgRtc - the distinguishing arms, vs the oracle") {
    // A focused discriminating grid: the arms that differ from the default
    // composition (flat-ipp forks, skip_intra via norm_me_dist, the no-else
    // lambda_weight, the palette gate, the disable_cdf_update gate, the lpd1
    // gate, the flat-ipp cfl/md_pme/lpd1 forks).
    for (int encMode = -1; encMode <= 13; ++encMode) {
        for (int useFlatIpp = 0; useFlatIpp <= 1; ++useFlatIpp) {
            for (int isBase = 0; isBase <= 1; ++isBase) {
                for (int isISlice = 0; isISlice <= 1; ++isISlice) {
                    for (int transitionPresent = 0; transitionPresent <= 1; ++transitionPresent) {
                        for (int segEnabled = 0; segEnabled <= 1; ++segEnabled) {
                            for (int refListTry = 1; refListTry <= 2; ++refListTry) {
                                for (int enableDlf = 0; enableDlf <= 1; ++enableDlf) {
                                    for (int picAvgVariance = 200; picAvgVariance <= 1200; picAvgVariance += 500) {
                                        const auto in = RtcFixture(
                                            static_cast<l16_rdo::mode_config::EncMode>(encMode),
                                            isBase != 0, isISlice != 0, useFlatIpp != 0,
                                            transitionPresent != 0, segEnabled != 0,
                                            35u, 0, picAvgVariance, enableDlf != 0,
                                            l16_rdo::mode_config::INPUT_SIZE_480p_RANGE, false);
                                        l16_rdo::sig_deriv::MdCfgRtcPcs in2 = in;
                                        in2.refList0CountTry = static_cast<std::uint8_t>(refListTry);
                                        in2.refList1CountTry = 1;
                                        l16_rdo::sig_deriv::MdCfgRtcOut want{};
                                        oracleRtc(in2, want);
                                        l16_rdo::sig_deriv::MdCfgRtcOut got{};
                                        l16_rdo::sig_deriv::deriveMdCfgRtc(in2, got);
                                        INFO("encMode=" << encMode << " flatIpp=" << useFlatIpp
                                             << " isBase=" << isBase << " isISlice=" << isISlice
                                             << " transition=" << transitionPresent << " seg=" << segEnabled
                                             << " refListTry=" << refListTry << " dlf=" << enableDlf
                                             << " picAvgVar=" << picAvgVariance);
                                        CHECK(got.rdoqLevel == want.rdoqLevel);
                                        CHECK(got.coeffShavingLevel == want.coeffShavingLevel);
                                        CHECK(got.rateEstLevel == want.rateEstLevel);
                                        CHECK(got.picFilterIntraLevel == want.picFilterIntraLevel);
                                        CHECK(got.useAccuratePartCtx == want.useAccuratePartCtx);
                                        CHECK(got.disableCdfUpdate == want.disableCdfUpdate);
                                        CHECK(got.allowHighPrecisionMv == want.allowHighPrecisionMv);
                                        CHECK(got.allowWarpedMotion == want.allowWarpedMotion);
                                        CHECK(got.isMotionModeSwitchable == want.isMotionModeSwitchable);
                                        CHECK(got.approxInterRate == want.approxInterRate);
                                        CHECK(got.skipIntra == want.skipIntra);
                                        CHECK(got.intraLevel == want.intraLevel);
                                        CHECK(got.distBasedAngIntraLevel == want.distBasedAngIntraLevel);
                                        CHECK(got.candReductionLevel == want.candReductionLevel);
                                        CHECK(got.txtLevel == want.txtLevel);
                                        CHECK(got.txShortcutLevel == want.txShortcutLevel);
                                        CHECK(got.pd0CostBiasWeight == want.pd0CostBiasWeight);
                                        CHECK(got.interpolationSearchLevel == want.interpolationSearchLevel);
                                        CHECK(got.interpolationFilter == want.interpolationFilter);
                                        CHECK(got.chromaLevel == want.chromaLevel);
                                        CHECK(got.cflLevel == want.cflLevel);
                                        CHECK(got.newNearestNearCombInjection == want.newNearestNearCombInjection);
                                        CHECK(got.unipred3x3Injection == want.unipred3x3Injection);
                                        CHECK(got.bipred3x3Injection == want.bipred3x3Injection);
                                        CHECK(got.interCompoundMode == want.interCompoundMode);
                                        CHECK(got.distBasedRefPruning == want.distBasedRefPruning);
                                        CHECK(got.spatialSseFullLoopLevel == want.spatialSseFullLoopLevel);
                                        CHECK(got.nsqGeomLevel == want.nsqGeomLevel);
                                        CHECK(got.nsqSearchLevel == want.nsqSearchLevel);
                                        CHECK(got.interIntraLevel == want.interIntraLevel);
                                        CHECK(got.txsLevel == want.txsLevel);
                                        CHECK(got.txMode == want.txMode);
                                        CHECK(got.nicLevel == want.nicLevel);
                                        CHECK(got.mdSqMvSearchLevel == want.mdSqMvSearchLevel);
                                        CHECK(got.mdNsqMvSearchLevel == want.mdNsqMvSearchLevel);
                                        CHECK(got.mdPmeLevel == want.mdPmeLevel);
                                        CHECK(got.meSubpelLevel == want.meSubpelLevel);
                                        CHECK(got.pmeSubpelLevel == want.pmeSubpelLevel);
                                        CHECK(got.mds0Level == want.mds0Level);
                                        CHECK(got.picDisallow4x4 == want.picDisallow4x4);
                                        CHECK(got.picBypassEncdec == want.picBypassEncdec);
                                        CHECK(got.picPd0Lvl == want.picPd0Lvl);
                                        CHECK(got.picDepthRemovalLevel == want.picDepthRemovalLevel);
                                        CHECK(got.picBlockBasedDepthRefinementLevel == want.picBlockBasedDepthRefinementLevel);
                                        CHECK(got.picLpd1Lvl == want.picLpd1Lvl);
                                        CHECK(got.lambdaWeight == want.lambdaWeight);
                                        CHECK(got.paletteLevel == want.paletteLevel);
                                        CHECK(got.allowScreenContentTools == want.allowScreenContentTools);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("deriveMdCfgRtc - lambda_weight: TUNE_IQ vs the no-else rtc arm + extended CRF, vs the oracle") {
    // The rtc composition has NO Tune 0-2 else branch (the default variant does;
    // this is the distinguishing arm). Check tune=0 and tune=3 over the QP grid.
    for (int tune = 0; tune <= 3; ++tune) {
        for (std::uint16_t pictureQp = 8; pictureQp <= 63; pictureQp += 11) {
            for (int extCrf = 0; extCrf <= 4; ++extCrf) {
                auto in = RtcFixture(ENC_M8, false, false, false, false, false,
                                     extCrf > 0 ? 63u /* kMaxQpValue */ : 35u, 0,
                                     200, true, INPUT_SIZE_480p_RANGE, false);
                in.tune = static_cast<std::uint8_t>(tune);
                in.pictureQp = pictureQp;
                in.extendedCrfQindexOffset = static_cast<std::uint8_t>(extCrf);
                l16_rdo::sig_deriv::MdCfgRtcOut want{};
                oracleRtc(in, want);
                l16_rdo::sig_deriv::MdCfgRtcOut got{};
                l16_rdo::sig_deriv::deriveMdCfgRtc(in, got);
                INFO("tune=" << tune << " pictureQp=" << pictureQp << " extCrf=" << extCrf);
                CHECK(got.lambdaWeight == want.lambdaWeight);
                // Extended CRF bump, independently: qp == MAX_QP_VALUE && offset != 0
                // -> (base == 0 ? 128 : base) + offset*28, where base is the
                // pre-extended lambda (no rtc Tune 0-2 else branch).
                if (extCrf > 0) {
                    std::uint16_t base = 0;
                    if (tune == 3 /* TUNE_IQ */) {
                        const std::uint32_t a = in.pictureQp * 4;
                        const std::uint32_t b = (63u - in.pictureQp) * 3;
                        std::uint32_t m = a < b ? a : b;
                        if (m > 72) m = 72;
                        base = static_cast<std::uint16_t>(m + 128);
                    }
                    const std::uint16_t wantExt = (base == 0 ? 128 : base) + static_cast<std::uint16_t>(extCrf * 28);
                    CHECK(got.lambdaWeight == wantExt);
                }
            }
        }
    }
}

TEST_CASE("deriveMdCfgRtc - the FTR_RTC_INTER_PALETTE frame-idle gate, vs the oracle") {
    // The gate (:9596-:9600): !is_islice && palette_level && norm_me_dist == 0
    // -> palette_level = 0, set_palette_level(ppcs, 0), allow_screen_content_tools =
    // allow_intrabc ? 1 : 0. Discriminates the rtc composition from the default.
    for (int paletteLevel = 0; paletteLevel <= 1; ++paletteLevel) {
        for (int isISlice = 0; isISlice <= 1; ++isISlice) {
            for (int normMeDist = 0; normMeDist <= 1; ++normMeDist) {
                for (int allowIntrabc = 0; allowIntrabc <= 1; ++allowIntrabc) {
                    for (int ftrPalette = 0; ftrPalette <= 1; ++ftrPalette) {
                        auto in = RtcFixture(ENC_M7, false, isISlice != 0, false, false, false,
                                             35u, 0, 200, false, INPUT_SIZE_480p_RANGE, allowIntrabc != 0);
                        in.paletteLevel = paletteLevel != 0;
                        in.normMeDist = static_cast<std::uint16_t>(normMeDist);
                        in.ftrRtcInterPalette = ftrPalette != 0;
                        l16_rdo::sig_deriv::MdCfgRtcOut want{};
                        oracleRtc(in, want);
                        l16_rdo::sig_deriv::MdCfgRtcOut got{};
                        l16_rdo::sig_deriv::deriveMdCfgRtc(in, got);
                        INFO("palette=" << paletteLevel << " isISlice=" << isISlice
                             << " meDist=" << normMeDist << " intrabc=" << allowIntrabc
                             << " ftrPalette=" << ftrPalette);
                        CHECK(got.paletteLevel == want.paletteLevel);
                        CHECK(got.allowScreenContentTools == want.allowScreenContentTools);
                        if (ftrPalette && !isISlice && paletteLevel && normMeDist == 0) {
                            // the gate fired
                            CHECK(got.paletteLevel == 0);
                            CHECK(got.allowScreenContentTools == (allowIntrabc != 0));
                        }
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Independent oracle for deriveMdCfgAllIntra - test-side transcription of the
// composition ladders (enc_mode_config.c:9993-:10230). Inner helpers (landed,
// independently tested) are called directly.
// ---------------------------------------------------------------------------

static void oracleAllIntra(const MdCfgAllIntraPcs& in, MdCfgAllIntraOut& out) {
    const EncMode encMode = in.encMode;
    const ResolutionRange inputResolution = in.inputResolution;
    const bool isBase = in.isBase;
    const bool isISlice = in.isISlice;
    const uint32_t sqQp = in.qp;

    // MFMV = 0 (:10001)
    MfmvPcs mfmv{};
    mfmv.isBase = isBase;
    mfmv.scsTpl = in.tpl;
    mfmv.r0Gen = in.r0Gen;
    mfmv.r0 = in.r0;
    mfmv.isISlice = isISlice;
    mfmv.isBSlice = !isISlice;
    mfmv.refList1CountTry = in.refList1CountTry;
    mfmv.refL0MfmvUsed = in.refL0MfmvUsed;
    mfmv.refL1MfmvUsed = in.refL1MfmvUsed;
    l16_rdo::mode_config::mfmvCtrls(mfmv, 0);
    out.useRefFrameMvs = mfmv.useRefFrameMvs;

    // RDOQ (:10003-:10011)
    if (encMode <= ENC_M5) {
        out.rdoqLevel = 1;
    } else if (in.coeffLvl == HIGH_LVL) {
        out.rdoqLevel = 0;
    } else if (in.coeffLvl == NORMAL_LVL) {
        out.rdoqLevel = 3;
    } else {
        out.rdoqLevel = 2;
    }
    out.coeffShavingLevel = 0;  // :10013

    // rate_est_level (:10016-:10022)
    if (encMode <= ENC_M6) {
        out.rateEstLevel = 1;
    } else if (encMode <= ENC_M8) {
        out.rateEstLevel = 4;
    } else {
        out.rateEstLevel = 0;
    }

    // CDF controls (:10024-:10031)
    const std::uint8_t updateCdfLevel = l16_rdo::mode_config::getUpdateCdfLevelAllIntra(encMode);
    l16_rdo::mode_config::CdfSetPcs cdfPcs{};
    cdfPcs.isISlice = isISlice;
    cdfPcs.rateEstLevel = out.rateEstLevel;
    cdfPcs.rdoqLevel = out.rdoqLevel;
    out.cdfCtrls = l16_rdo::mode_config::CdfCtrls{};
    l16_rdo::mode_config::setCdfCtrls(out.cdfCtrls, cdfPcs, updateCdfLevel);

    out.picFilterIntraLevel = l16_rdo::mode_config::getFilterIntraLevelAllIntra(encMode);  // :10033
    out.useAccuratePartCtx = encMode <= ENC_M8;  // :10034-:10038

    // skip_intra / wm / approx_inter_rate (:10040-:10044) - all 0
    // intra levels (:10047-:10053)
    std::uint32_t intraLevel = 0;
    std::uint32_t distBasedAngIntraLevel = 0;
    l16_rdo::mode_config::getIntraModeLevelsAllIntra(encMode, &intraLevel, &distBasedAngIntraLevel);
    out.intraLevel = static_cast<std::uint8_t>(intraLevel);
    out.distBasedAngIntraLevel = static_cast<std::uint8_t>(distBasedAngIntraLevel);

    // txt_level (:10059-:10069)
    out.txtLevel = 0;
    if (encMode <= ENC_M3) {
        out.txtLevel = 2;
    } else if (encMode <= ENC_M5) {
        out.txtLevel = 3;
    } else if (encMode <= ENC_M6) {
        out.txtLevel = 8;
    } else if (encMode <= ENC_M8) {
        out.txtLevel = 10;
    } else {
        out.txtLevel = 0;
    }

    out.chromaLevel = l16_rdo::mode_config::getChromaLevelAllIntra(encMode);  // :10081

    // cfl_level (:10084-:10090)
    if (encMode <= ENC_M0) {
        out.cflLevel = 1;
    } else if (encMode <= ENC_M6) {
        out.cflLevel = 4;
    } else {
        out.cflLevel = 0;
    }

    out.newNearestNearCombInjection = 0;  // :10093
    out.unipred3x3Injection = 0;          // :10096
    out.bipred3x3Injection = 0;           // :10099
    out.interCompoundMode = 0;            // :10102
    out.distBasedRefPruning = 0;          // :10105
    out.spatialSseFullLoopLevel = 3;      // :10108

    out.nsqGeomLevel = l16_rdo::mode_config::getNsqGeomLevelAllIntra(encMode);  // :10111
    {
        l16_rdo::mode_config::NsqSearchLvlPcs nsq{};
        nsq.isBase = isBase;
        nsq.r0Gen = in.r0Gen;
        nsq.isISlice = isISlice;
        nsq.r0 = in.r0;
        nsq.temporalLayerIndex = in.temporalLayerIndex;
        nsq.seqQpMod = in.seqQpMod;
        out.nsqSearchLevel = l16_rdo::mode_config::getNsqSearchLevelAllIntra(nsq, encMode, in.coeffLvl, sqQp);  // :10112
    }

    // txs_level (:10115-:10121)
    if (encMode <= ENC_M3) {
        out.txsLevel = 2;
    } else if (encMode <= ENC_M7) {
        out.txsLevel = 3;
    } else {
        out.txsLevel = 0;
    }
    out.txMode = 1;  // TX_MODE_SELECT always (:10125)

    out.nicLevel = l16_rdo::mode_config::getNicLevelAllIntra(encMode);  // :10128

    out.mdSqMvSearchLevel = 0;   // :10131
    out.mdNsqMvSearchLevel = 0;  // :10134
    out.mdPmeLevel = 0;          // :10137
    out.mds0Level = 0;           // :10140
    out.picDisallow4x4 = l16_rdo::mode_config::getDisallow4x4AllIntra(encMode);  // :10145

    // bypass_encdec (:10151-:10155)
    if (!in.segmentationEnabled) {
        out.picBypassEncdec = l16_rdo::mode_config::getBypassEncdecAllIntra(encMode) != 0;
    } else {
        out.picBypassEncdec = false;
    }

    // set_pic_pd0_lvl_allintra (:10161)
    l16_rdo::mode_config::PicPd0Pcs pd0{};
    pd0.temporalLayerIndex = in.temporalLayerIndex;
    pd0.isISlice = isISlice;
    pd0.transitionPresent = 0;
    pd0.coeffLvl = in.coeffLvl;
    pd0.inputResolution = inputResolution;
    pd0.seqQpMod = in.seqQpMod;
    pd0.qp = sqQp;
    pd0.superBlockSize = in.superBlockSize;
    pd0.isBase = isBase;
    pd0.picPd0Lvl = 0;
    l16_rdo::mode_config::setPicPd0LvlAllIntra(pd0, encMode);
    out.picPd0Lvl = pd0.picPd0Lvl;

    // block_based_depth_refinement_level (:10166-:10188)
    if (in.scClass5) {
        if (encMode <= ENC_M1) {
            out.picBlockBasedDepthRefinementLevel = 1;
        } else if (encMode <= ENC_M2) {
            out.picBlockBasedDepthRefinementLevel = 5;
        } else if (encMode <= ENC_M4) {
            out.picBlockBasedDepthRefinementLevel = 6;
        } else if (encMode <= ENC_M5) {
            out.picBlockBasedDepthRefinementLevel = 9;
        } else {
            out.picBlockBasedDepthRefinementLevel = 10;
        }
    } else {
        if (encMode <= ENC_MR) {
            out.picBlockBasedDepthRefinementLevel = 3;
        } else if (encMode <= ENC_M4) {
            out.picBlockBasedDepthRefinementLevel = 6;
        } else if (encMode <= ENC_M5) {
            out.picBlockBasedDepthRefinementLevel = 9;
        } else {
            out.picBlockBasedDepthRefinementLevel = 10;
        }
    }

    // lambda_weight (:10192-:10206)
    out.lambdaWeight = 0;
    if (in.tune == 3 /* TUNE_IQ */) {
        const std::uint32_t a = in.pictureQp * 4;
        const std::uint32_t b = (63u - in.pictureQp) * 3;
        std::uint32_t m = a < b ? a : b;
        if (m > 72) m = 72;
        out.lambdaWeight = static_cast<std::uint16_t>(m + 128);
    } else {  // Tune 0 to 2
        if (!(encMode <= ENC_MR)) {
            if (in.pictureQp >= 56) {
                out.lambdaWeight = 175;
            } else if (in.pictureQp >= 16) {
                out.lambdaWeight = 150;
            }
        }
    }
    // extended CRF (:10211-:10216)
    if (sqQp == 63 /* kMaxQpValue */ && in.extendedCrfQindexOffset) {
        if (out.lambdaWeight == 0) {
            out.lambdaWeight = 128;
        }
        out.lambdaWeight = static_cast<std::uint16_t>(out.lambdaWeight + in.extendedCrfQindexOffset * 28);
    }

    // DLF (:10218-:10229)
    std::uint8_t dlfLevel = 0;
    if (in.enableDlfFlag && !in.allowIntrabc) {
        EncMode dlfEncMode = encMode;
        if (in.enableDlfFlag == 2) {
            dlfEncMode = static_cast<EncMode>(std::max(-1 /* ENC_MR */, static_cast<int>(encMode) - 3));
        }
        dlfLevel = l16_rdo::mode_config::getDlfLevelAllIntra(dlfEncMode, in.fastDecode, inputResolution);
    }
    out.dlfCtrls = l16_rdo::mode_config::DlfCtrls{};
    l16_rdo::mode_config::setDlfCtrls(out.dlfCtrls, dlfLevel);
}

static l16_rdo::sig_deriv::MdCfgAllIntraPcs AllIntraFixture(l16_rdo::mode_config::EncMode encMode,
                                                            bool isBase, bool isISlice,
                                                            bool scClass5, std::uint32_t qp,
                                                            std::uint8_t seqQpMod,
                                                            bool enableDlf, bool allowIntrabc,
                                                            l16_rdo::mode_config::ResolutionRange inputRes) {
    l16_rdo::sig_deriv::MdCfgAllIntraPcs in{};
    in.encMode = encMode;
    in.isBase = isBase;
    in.inputResolution = inputRes;
    in.fastDecode = 0;
    in.isISlice = isISlice;
    in.scClass5 = scClass5 ? 1 : 0;
    in.tune = 0;
    in.pictureQp = 24;
    in.extendedCrfQindexOffset = 0;
    in.enableDlfFlag = enableDlf ? 1 : 0;
    in.allowIntrabc = allowIntrabc;
    in.segmentationEnabled = false;
    in.coeffLvl = 2;
    in.refSkipPercentage = 50;
    in.temporalLayerIndex = 0;
    in.r0Gen = false;
    in.r0 = 0.0;
    in.seqQpMod = seqQpMod;
    in.qp = qp;
    in.superBlockSize = 64;
    in.tpl = false;
    in.refL0MfmvUsed = false;
    in.refL1MfmvUsed = false;
    in.refList1CountTry = 1;
    return in;
}

TEST_CASE("deriveMdCfgAllIntra - the distinguishing arms, vs the oracle") {
    for (int encMode = -1; encMode <= 13; ++encMode) {
        for (int isBase = 0; isBase <= 1; ++isBase) {
            for (int scClass5 = 0; scClass5 <= 1; ++scClass5) {
                for (int coeffLvl = 0; coeffLvl <= 3; coeffLvl += 2) {
                    for (int enableDlf = 0; enableDlf <= 1; ++enableDlf) {
                        for (int allowIntrabc = 0; allowIntrabc <= 1; ++allowIntrabc) {
                            const auto in = AllIntraFixture(
                                static_cast<l16_rdo::mode_config::EncMode>(encMode),
                                isBase != 0, false, scClass5 != 0,
                                35u, 0, enableDlf != 0, allowIntrabc != 0,
                                l16_rdo::mode_config::INPUT_SIZE_480p_RANGE);
                            l16_rdo::sig_deriv::MdCfgAllIntraPcs in2 = in;
                            in2.coeffLvl = static_cast<std::uint8_t>(coeffLvl);
                            l16_rdo::sig_deriv::MdCfgAllIntraOut want{};
                            oracleAllIntra(in2, want);
                            l16_rdo::sig_deriv::MdCfgAllIntraOut got{};
                            l16_rdo::sig_deriv::deriveMdCfgAllIntra(in2, got);
                            INFO("encMode=" << encMode << " isBase=" << isBase
                                 << " scClass5=" << scClass5 << " coeffLvl=" << coeffLvl
                                 << " dlf=" << enableDlf << " intrabc=" << allowIntrabc);
                            CHECK(got.rdoqLevel == want.rdoqLevel);
                            CHECK(got.coeffShavingLevel == want.coeffShavingLevel);
                            CHECK(got.rateEstLevel == want.rateEstLevel);
                            CHECK(got.picFilterIntraLevel == want.picFilterIntraLevel);
                            CHECK(got.useAccuratePartCtx == want.useAccuratePartCtx);
                            CHECK(got.intraLevel == want.intraLevel);
                            CHECK(got.distBasedAngIntraLevel == want.distBasedAngIntraLevel);
                            CHECK(got.txtLevel == want.txtLevel);
                            CHECK(got.chromaLevel == want.chromaLevel);
                            CHECK(got.cflLevel == want.cflLevel);
                            CHECK(got.newNearestNearCombInjection == want.newNearestNearCombInjection);
                            CHECK(got.unipred3x3Injection == want.unipred3x3Injection);
                            CHECK(got.bipred3x3Injection == want.bipred3x3Injection);
                            CHECK(got.interCompoundMode == want.interCompoundMode);
                            CHECK(got.distBasedRefPruning == want.distBasedRefPruning);
                            CHECK(got.spatialSseFullLoopLevel == want.spatialSseFullLoopLevel);
                            CHECK(got.nsqGeomLevel == want.nsqGeomLevel);
                            CHECK(got.nsqSearchLevel == want.nsqSearchLevel);
                            CHECK(got.txsLevel == want.txsLevel);
                            CHECK(got.txMode == want.txMode);
                            CHECK(got.nicLevel == want.nicLevel);
                            CHECK(got.mdSqMvSearchLevel == want.mdSqMvSearchLevel);
                            CHECK(got.mdNsqMvSearchLevel == want.mdNsqMvSearchLevel);
                            CHECK(got.mdPmeLevel == want.mdPmeLevel);
                            CHECK(got.mds0Level == want.mds0Level);
                            CHECK(got.picDisallow4x4 == want.picDisallow4x4);
                            CHECK(got.picBypassEncdec == want.picBypassEncdec);
                            CHECK(got.picPd0Lvl == want.picPd0Lvl);
                            CHECK(got.picBlockBasedDepthRefinementLevel == want.picBlockBasedDepthRefinementLevel);
                            CHECK(got.lambdaWeight == want.lambdaWeight);
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("deriveMdCfgAllIntra - lambda_weight: TUNE_IQ vs the 175/150 else + extended CRF, vs the oracle") {
    for (int tune = 0; tune <= 3; ++tune) {
        for (std::uint16_t pictureQp = 8; pictureQp <= 70; pictureQp += 10) {
            for (int extCrf = 0; extCrf <= 2; ++extCrf) {
                auto in = AllIntraFixture(ENC_M2, false, false, false,
                                          extCrf > 0 ? 63u : 35u, 0, false, false,
                                          INPUT_SIZE_480p_RANGE);
                in.tune = static_cast<std::uint8_t>(tune);
                in.pictureQp = pictureQp;
                in.extendedCrfQindexOffset = static_cast<std::uint8_t>(extCrf);
                l16_rdo::sig_deriv::MdCfgAllIntraOut want{};
                oracleAllIntra(in, want);
                l16_rdo::sig_deriv::MdCfgAllIntraOut got{};
                l16_rdo::sig_deriv::deriveMdCfgAllIntra(in, got);
                INFO("tune=" << tune << " pictureQp=" << pictureQp << " extCrf=" << extCrf);
                CHECK(got.lambdaWeight == want.lambdaWeight);
                if (extCrf > 0) {
                    std::uint16_t base = 0;
                    if (tune == 3 /* TUNE_IQ */) {
                        const std::uint32_t a = in.pictureQp * 4;
                        const std::uint32_t b = (63u - in.pictureQp) * 3;
                        std::uint32_t m = a < b ? a : b;
                        if (m > 72) m = 72;
                        base = static_cast<std::uint16_t>(m + 128);
                    } else {
                        if (!(in.encMode <= ENC_MR)) {
                            if (in.pictureQp >= 56) base = 175;
                            else if (in.pictureQp >= 16) base = 150;
                        }
                    }
                    const std::uint16_t wantExt = (base == 0 ? 128 : base) + static_cast<std::uint16_t>(extCrf * 28);
                    CHECK(got.lambdaWeight == wantExt);
                }
            }
        }
    }
}

TEST_CASE("deriveMdCfgRtc - the light-PD1 gate (lpd1 == 0 when the light-PD1 condition is not met)") {
    // The reference: if (pic_lpd1_lvl && !(hbd_md == 0 && pic_disallow_4x4 && super_block_size == 64))
    //   -> pic_lpd1_lvl = 0  (:9954-:9957).
    // Discriminating: cells with superBlockSize != 64 (or hbdMd != 0) zero the level.
    for (int encMode = 8; encMode <= 13; ++encMode) {
        for (int useFlatIpp = 0; useFlatIpp <= 1; ++useFlatIpp) {
            for (int superBlockSize = 64; superBlockSize <= 128; superBlockSize += 64) {
                for (int hbdMd = 0; hbdMd <= 2; ++hbdMd) {
                    auto in = RtcFixture(static_cast<l16_rdo::mode_config::EncMode>(encMode),
                                         true /* isBase */, false, useFlatIpp != 0, false, false,
                                         35u, 0, 200, true, INPUT_SIZE_480p_RANGE, false);
                    in.superBlockSize = static_cast<std::uint32_t>(superBlockSize);
                    in.hbdMd = static_cast<std::uint8_t>(hbdMd);
                    l16_rdo::sig_deriv::MdCfgRtcOut want{};
                    oracleRtc(in, want);
                    l16_rdo::sig_deriv::MdCfgRtcOut got{};
                    l16_rdo::sig_deriv::deriveMdCfgRtc(in, got);
                    INFO("encMode=" << encMode << " flatIpp=" << useFlatIpp
                         << " sbSize=" << superBlockSize << " hbdMd=" << hbdMd);
                    CHECK(got.picLpd1Lvl == want.picLpd1Lvl);
                    // with hbdMd != 0 or sbSize != 64, the gate ALWAYS fires when lpd1 > 0
                    // (picDisallow4x4 is always true in the rtc composition).
                    const bool conditionNotMet = !(in.hbdMd == 0 && in.superBlockSize == 64);
                    if (conditionNotMet && want.picLpd1Lvl > 0) {
                        CHECK(want.picLpd1Lvl == 0);
                    }
                }
            }
        }
    }
}
