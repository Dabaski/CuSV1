// l16_rdo A4 slice 5: the genuinely-absent sig_deriv family.
#include "sig_deriv.h"

#include <algorithm>
#include <cstdint>

namespace l16_rdo {
namespace sig_deriv {

// svt_aom_should_disable_cdf_update (:9559-:9576, verbatim).
bool shouldDisableCdfUpdate(l16_rdo::mode_config::EncMode encMode, bool isISlice,
                            int framesSinceKey, int framesSinceCdfUpdate) {
    if (isISlice) return false;                       // :9564-:9566
    if (encMode <= l16_rdo::mode_config::ENC_M10) return false;  // :9568-:9570
    constexpr int kCdfUpdateWarmupPeriod = 30;        // :9571
    constexpr int kCdfUpdateRefreshPeriod = 8;        // :9572
    return (framesSinceKey >= kCdfUpdateWarmupPeriod &&
            framesSinceCdfUpdate < kCdfUpdateRefreshPeriod);  // :9574-:9575
}

// ---------------------------------------------------------------------------
// svt_aom_sig_deriv_mode_decision_config_rtc (enc_mode_config.c:9578-:9991)
// over the landed helpers. The composition logic below is transcribed from
// the reference; the helpers are the landed camelCase fns.
// ---------------------------------------------------------------------------

namespace {

constexpr std::uint8_t kSwitchableFilter = 4;   // definitions.h:818-827 (SWITCHABLE)
constexpr std::uint8_t kEighttapRegular = 0;   // definitions.h:818-827 (EIGHTTAP_REGULAR)
constexpr std::uint8_t kTxModeSelect = 1;      // definitions.h:1008-1013 (TX_MODE_SELECT)
constexpr std::uint8_t kTxModeLargest = 0;     // definitions.h:1008-1013 (TX_MODE_LARGEST)
constexpr std::uint16_t kLambdaWeightNeutral = 128;  // definitions.h:1647
constexpr std::uint8_t kHighPrecisionMvQthresh0 = 128;  // definitions.h:76
constexpr std::uint8_t kHighPrecisionMvQthresh1 = 196;  // definitions.h:77
constexpr std::int16_t kHighPrecisionRefPercTh = 50;    // definitions.h:78
constexpr std::uint8_t kMaxQp = 63;                      // definitions.h:1646
constexpr std::uint8_t kTuneIq = 3;                      // definitions.h:1863-1866

}  // namespace

void deriveMdCfgRtc(const MdCfgRtcPcs& in, MdCfgRtcOut& out) {
    using namespace l16_rdo::mode_config;
    const EncMode encMode = in.encMode;
    const bool isBase = in.isBase;
    const bool isISlice = in.isISlice;
    const bool transitionPresent = in.transitionPresent;
    const bool useFlatIpp = in.hierarchicalLevels == 0;
    const uint32_t sqQp = in.sqQp;
    const ResolutionRange inputResolution = in.inputResolution;

    // FTR_RTC_INTER_PALETTE gate (:9596-:9600)
    out.paletteLevel = static_cast<std::uint8_t>(in.paletteLevel ? 1 : 0);
    out.allowScreenContentTools = in.allowScreenContentTools;
    out.paletteCtrls = PaletteCtrls{};
    if (in.ftrRtcInterPalette && !isISlice && in.paletteLevel && in.normMeDist == 0) {
        out.paletteLevel = 0;
        setPaletteLevel(out.paletteCtrls, 0);
        out.allowScreenContentTools = in.allowIntrabc;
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
    mfmvCtrls(mfmv, mfmvLevel);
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
    const std::uint8_t updateCdfLevel = getUpdateCdfLevelRtc(encMode, isISlice);
    CdfSetPcs cdfPcs{};
    cdfPcs.isISlice = isISlice;
    cdfPcs.rateEstLevel = out.rateEstLevel;
    cdfPcs.rdoqLevel = out.rdoqLevel;
    out.cdfCtrls = CdfCtrls{};
    setCdfCtrls(out.cdfCtrls, cdfPcs, updateCdfLevel);

    out.picFilterIntraLevel = getFilterIntraLevelRtc();  // :9656
    out.useAccuratePartCtx = encMode <= ENC_M7;  // :9657-:9661

    // disable_cdf_update (:9663-:9666) - the reference recomputes only if not already set
    if (in.disableCdfUpdateAlreadySet) {
        out.disableCdfUpdate = true;
    } else {
        out.disableCdfUpdate = shouldDisableCdfUpdate(encMode, isISlice, in.framesSinceKey, in.framesSinceCdfUpdate);
    }

    // allow_high_precision_mv (:9667-:9672)
    out.allowHighPrecisionMv =
        (in.baseQIdx < kHighPrecisionMvQthresh0 ||
         (in.refHpPercentage > kHighPrecisionRefPercTh &&
          in.baseQIdx < kHighPrecisionMvQthresh1)) &&
        static_cast<int>(in.scsInputResolution) <= 2 /* INPUT_SIZE_480p_RANGE */;

    // allow_warped_motion + is_motion_mode_switchable (:9673-:9686)
    // wm_level is always 0 in the rtc composition -> enable_wm is false
    out.allowWarpedMotion = false;
    out.isMotionModeSwitchable = false;  // :9683
    out.picObmcLevel = getObmcLevel(encMode, sqQp, in.seqQpMod);  // :9684
    out.isMotionModeSwitchable = (out.isMotionModeSwitchable || out.picObmcLevel != 0);  // :9686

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
    getIntraModeLevelsRtc(encMode, isISlice, transitionPresent ? 1 : 0, useFlatIpp,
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
    out.interpolationFilter = out.interpolationSearchLevel ? kSwitchableFilter : kEighttapRegular;

    out.chromaLevel = getChromaLevelRtc(encMode);  // :9764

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

    out.interCompoundMode = getInterCompoundLevel(encMode);  // :9791

    // dist_based_ref_pruning (:9794-:9806)
    if (in.refList0CountTry > 1 || in.refList1CountTry > 1) {
        if (encMode <= ENC_M9) {
            out.distBasedRefPruning = isBase ? 2 : 5;
        } else {
            if (in.coeffLvl == VLOW_LVL || in.coeffLvl == LOW_LVL) {
                out.distBasedRefPruning = isBase ? 2 : 6;
            } else {
                out.distBasedRefPruning = isBase ? 3 : 6;
            }
        }
    } else {
        out.distBasedRefPruning = 0;
    }

    out.spatialSseFullLoopLevel = 3;  // :9809
    out.nsqGeomLevel = getNsqGeomLevelRtc();  // :9812
    {
        NsqSearchLvlPcs nsq{};
        nsq.isBase = isBase;
        nsq.r0Gen = in.r0Gen;
        nsq.isISlice = isISlice;
        nsq.r0 = in.r0;
        nsq.temporalLayerIndex = in.temporalLayerIndex;
        nsq.seqQpMod = in.seqQpMod;
        out.nsqSearchLevel = getNsqSearchLevelRtc(nsq, in.coeffLvl, sqQp);  // :9813
    }

    // inter_intra_level (:9816-:9820)
    if (!isISlice && in.enableInterintraCompound) {
        out.interIntraLevel = getInterIntraLevel(encMode, transitionPresent ? 1 : 0);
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
    out.txMode = out.txsLevel ? kTxModeSelect : kTxModeLargest;  // :9836

    out.nicLevel = getNicLevelRtc(encMode);  // :9838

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

    out.picDisallow4x4 = getDisallow4x4Rtc();  // :9876

    // bypass_encdec (:9882-:9886)
    if (!in.segmentationEnabled) {
        out.picBypassEncdec = getBypassEncdecRtc(encMode, in.encoderBitDepth) != 0;
    } else {
        out.picBypassEncdec = false;
    }

    // set_pic_pd0_lvl_rtc (:9891-:9893)
    PicPd0Pcs pd0{};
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
    setPicPd0LvlRtc(pd0, encMode);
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
    if (in.tune == kTuneIq) {
        const std::uint32_t a = in.pictureQp * 4;
        const std::uint32_t b = (63u - in.pictureQp) * 3;
        std::uint32_t m = a < b ? a : b;
        if (m > 72) m = 72;
        out.lambdaWeight = static_cast<std::uint16_t>(m + 128);
    }
    // extended CRF (:9971-:9976)
    if (sqQp == kMaxQp && in.extendedCrfQindexOffset) {
        if (out.lambdaWeight == 0) {
            out.lambdaWeight = kLambdaWeightNeutral;
        }
        out.lambdaWeight = static_cast<std::uint16_t>(out.lambdaWeight + in.extendedCrfQindexOffset * 28);
    }

    // DLF (:9978-:9990)
    std::uint8_t dlfLevel = 0;
    if (in.enableDlfFlag && !in.allowIntrabc) {
        EncMode dlfEncMode = encMode;
        if (in.enableDlfFlag == 2) {
            dlfEncMode = static_cast<EncMode>(std::max(-1 /* ENC_MR */, static_cast<int>(encMode) - 3));
        }
        DlfPcs dlf{};
        dlf.refSkipPercentage = in.refSkipPercentage;
        dlf.coeffLvl = in.coeffLvl;
        dlfLevel = getDlfLevelRtc(dlf, dlfEncMode, isBase ? 1 : 0);
    }
    out.dlfCtrls = DlfCtrls{};
    setDlfCtrls(out.dlfCtrls, dlfLevel);
}

// ---------------------------------------------------------------------------
// svt_aom_sig_deriv_mode_decision_config_allintra (enc_mode_config.c:9993-:10230)
// over the landed helpers. The composition logic below is transcribed from
// the reference; the helpers are the landed camelCase fns.
// ---------------------------------------------------------------------------

void deriveMdCfgAllIntra(const MdCfgAllIntraPcs& in, MdCfgAllIntraOut& out) {
    using namespace l16_rdo::mode_config;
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
    mfmvCtrls(mfmv, 0);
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
    const std::uint8_t updateCdfLevel = getUpdateCdfLevelAllIntra(encMode);
    CdfSetPcs cdfPcs{};
    cdfPcs.isISlice = isISlice;
    cdfPcs.rateEstLevel = out.rateEstLevel;
    cdfPcs.rdoqLevel = out.rdoqLevel;
    out.cdfCtrls = CdfCtrls{};
    setCdfCtrls(out.cdfCtrls, cdfPcs, updateCdfLevel);

    out.picFilterIntraLevel = getFilterIntraLevelAllIntra(encMode);  // :10033
    out.useAccuratePartCtx = encMode <= ENC_M8;  // :10034-:10038

    // intra levels (:10047-:10053)
    std::uint32_t intraLevel = 0;
    std::uint32_t distBasedAngIntraLevel = 0;
    getIntraModeLevelsAllIntra(encMode, &intraLevel, &distBasedAngIntraLevel);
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

    out.chromaLevel = getChromaLevelAllIntra(encMode);  // :10081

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

    out.nsqGeomLevel = getNsqGeomLevelAllIntra(encMode);  // :10111
    {
        NsqSearchLvlPcs nsq{};
        nsq.isBase = isBase;
        nsq.r0Gen = in.r0Gen;
        nsq.isISlice = isISlice;
        nsq.r0 = in.r0;
        nsq.temporalLayerIndex = in.temporalLayerIndex;
        nsq.seqQpMod = in.seqQpMod;
        out.nsqSearchLevel = getNsqSearchLevelAllIntra(nsq, encMode, in.coeffLvl, sqQp);  // :10112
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

    out.nicLevel = getNicLevelAllIntra(encMode);  // :10128

    out.mdSqMvSearchLevel = 0;   // :10131
    out.mdNsqMvSearchLevel = 0;  // :10134
    out.mdPmeLevel = 0;          // :10137
    out.mds0Level = 0;           // :10140
    out.picDisallow4x4 = getDisallow4x4AllIntra(encMode);  // :10145

    // bypass_encdec (:10151-:10155)
    if (!in.segmentationEnabled) {
        out.picBypassEncdec = getBypassEncdecAllIntra(encMode) != 0;
    } else {
        out.picBypassEncdec = false;
    }

    // set_pic_pd0_lvl_allintra (:10161)
    PicPd0Pcs pd0{};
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
    setPicPd0LvlAllIntra(pd0, encMode);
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
    if (in.tune == kTuneIq) {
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
    if (sqQp == kMaxQp && in.extendedCrfQindexOffset) {
        if (out.lambdaWeight == 0) {
            out.lambdaWeight = kLambdaWeightNeutral;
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
        dlfLevel = getDlfLevelAllIntra(dlfEncMode, in.fastDecode, inputResolution);
    }
    out.dlfCtrls = DlfCtrls{};
    setDlfCtrls(out.dlfCtrls, dlfLevel);
}

}  // namespace sig_deriv
}  // namespace l16_rdo
