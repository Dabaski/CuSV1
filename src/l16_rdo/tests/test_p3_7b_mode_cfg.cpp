// P3-7b: the OQ default mode-decision-config composition.
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 15:
//   mode_cfg <case> <42 inputs> <61 outputs> (118 rows; emitted by
//     golden_p3rd's emit_mode_cfg through the verbatim reference
//     svt_aom_sig_deriv_mode_decision_config_default and the helper
//     getters/setters extracted into svt_p3rd_gen.c from enc_mode_config.c);
//   coeff_lvl <case> <isIntra> <normMeDist> <picAvgVariance> <qp>
//     <inputResolution> <coeffLvl> (36 rows; derive_intra_coeff_level /
//     derive_inter_coeff_level, md_config_process.c:623-683).
//
// Replay path: l16_rdo::mode_config::deriveMdCfgDefault /
// deriveIntraCoeffLevel / deriveInterCoeffLevel over the landed mode_config
// carriers. The input columns above are the fixture, the output columns are
// the pinned reference values; every output is compared.
#include <doctest.h>

#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "mode_config.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

Rows gRows;
bool gLoaded = [] {
    gRows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt");
    return true;
}();

// mode_cfg column layout (1 + 42 inputs + 61 outputs = 104 values): the same
// order as main_p3rd.c emit_mode_cfg / the case-table comment.
constexpr int kCase = 0;
constexpr int kIn = 1;
constexpr int kOut = 1 + 42;

enum InCol {
    I_ENCMODE = 0, I_SLICETYPE, I_TEMPORALLAYER, I_INPUTRES, I_PICTUREQP,
    I_SCCLASS5, I_HIERLEVELS, I_TRANSITION, I_ISHIGHEST, I_ISREF,
    I_FRAMETYPE, I_ERRORRESILIENT, I_BASEQIDX, I_REFHP, I_REFINTRA,
    I_REFSKIP, I_COEFFLVL, I_FASTDECODE, I_STATICQP, I_BITDEPTH,
    I_RESIZEMODE, I_TUNE, I_EXTENDEDCRF, I_ENABLEDLF, I_MFMVENABLED,
    I_RCSTATGEN, I_SEQQPMOD, I_SB, I_TPL, I_ENABLEIIC,
    I_REFL0TRY, I_REFL1TRY, I_R0GEN, I_R0BP, I_SUPERRES,
    I_RESIZEEN, I_SBW, I_SBH, I_REFL0MFMV, I_REFL1MFMV,
    I_SEGENABLED, I_ALLOWINTRABC,
};

enum OutCol {
    O_RDOQ = 0, O_COEFFSHAVING, O_RATEEST, O_CDFMV, O_CDFSE, O_CDFCOEF,
    O_CDFEN, O_FILTINTRA, O_ALLOWHP, O_WM, O_ALLOWWARP, O_SWITCHABLE,
    O_OBMC, O_APPROX, O_SKIPINTRA, O_INTRA, O_DISTANG, O_CANDRED,
    O_TXT, O_TXSHORTCUT, O_PD0BIAS, O_INTERPSEARCH, O_INTERPFILTER,
    O_CHROMA, O_CFL, O_NEWNEAREST, O_UNIPRED, O_BIPRED, O_INTERCOMP,
    O_DISTPRUNE, O_SPATIALSSE, O_NSQGEOM, O_NSQSEARCH, O_INTERINTRA,
    O_TXS, O_TXMODE, O_NIC, O_MDSQ, O_MDNSQ, O_MDPME, O_MESUBPEL,
    O_PMESUBPEL, O_MDS0, O_DIS4, O_BYPASS, O_PD0, O_DEPTH, O_BREF,
    O_LPD1, O_LAMBDA, O_MFMV, O_DLFEN, O_DLFSB, O_DLFPICK, O_DLF_AVG,
    O_DLF_REFY, O_DLF_REFUV, O_DLF_CONV, O_DLF_ZERO, O_DLF_PREV,
    O_ACCURATEPART,
};

long long mcIn(const std::vector<long long>& r, int col) { return r.at(kIn + col); }

}  // namespace

TEST_CASE("P3-7b coeff_lvl derivation replays compiled-SVT derive_*_coeff_level") {
    REQUIRE(gLoaded);
    REQUIRE(gRows.byTag.count("coeff_lvl") == 1);
    const auto& rows = gRows.byTag["coeff_lvl"];
    REQUIRE(rows.size() == 36);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        REQUIRE(r.size() == 8);
        CHECK(r[0] == static_cast<long long>(i));
        INFO("coeff_lvl case " << i);
        const int isIntra = static_cast<int>(r[1]);
        const long long normMe = r[2];
        const long long picVar = r[3];
        const long long qp = r[4];
        const long long res = r[5];
        const long long refLvl = r[6];
        const long long want = r[7];
        CHECK(refLvl == want);
        const std::uint8_t got = isIntra
            ? l16_rdo::mode_config::deriveIntraCoeffLevel(
                  static_cast<std::uint32_t>(picVar), static_cast<std::uint32_t>(qp),
                  static_cast<std::uint8_t>(res))
            : l16_rdo::mode_config::deriveInterCoeffLevel(
                  static_cast<std::uint64_t>(normMe), static_cast<std::uint32_t>(qp),
                  static_cast<std::uint8_t>(res));
        CHECK(static_cast<long long>(got) == refLvl);
    }
}

TEST_CASE("P3-7b deriveMdCfgDefault replays the compiled-SVT mode_cfg rows") {
    REQUIRE(gLoaded);
    REQUIRE(gRows.byTag.count("mode_cfg") == 1);
    const auto& rows = gRows.byTag["mode_cfg"];
    REQUIRE(rows.size() == 118);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        REQUIRE(r.size() == 104);
        CHECK(r[kCase] == static_cast<long long>(i));
        INFO("mode_cfg case " << r[kCase]);

        l16_rdo::mode_config::MdCfgPcs in{};
        in.encMode = static_cast<l16_rdo::mode_config::EncMode>(mcIn(r, I_ENCMODE));
        in.isISlice = mcIn(r, I_SLICETYPE) == 1;
        in.temporalLayerIndex = static_cast<std::uint8_t>(mcIn(r, I_TEMPORALLAYER));
        in.inputResolution = static_cast<l16_rdo::mode_config::ResolutionRange>(mcIn(r, I_INPUTRES));
        in.scsInputResolution = in.inputResolution;
        in.pictureQp = static_cast<std::uint32_t>(mcIn(r, I_PICTUREQP));
        in.scClass5 = static_cast<std::uint8_t>(mcIn(r, I_SCCLASS5));
        in.hierarchicalLevels = static_cast<std::uint8_t>(mcIn(r, I_HIERLEVELS));
        in.transitionPresent = mcIn(r, I_TRANSITION) != 0;
        in.isHighestLayer = mcIn(r, I_ISHIGHEST) != 0;
        in.isRef = mcIn(r, I_ISREF) != 0;
        in.frameType = static_cast<l16_rdo::mode_config::FrameType>(mcIn(r, I_FRAMETYPE));
        in.errorResilientMode = mcIn(r, I_ERRORRESILIENT) != 0;
        in.segmentationEnabled = mcIn(r, I_SEGENABLED) != 0;
        in.allowIntrabc = mcIn(r, I_ALLOWINTRABC) != 0;
        in.baseQIdx = static_cast<std::uint8_t>(mcIn(r, I_BASEQIDX));
        in.refHpPercentage = static_cast<std::int16_t>(mcIn(r, I_REFHP));
        in.refIntraPercentage = static_cast<std::uint8_t>(mcIn(r, I_REFINTRA));
        in.refSkipPercentage = static_cast<std::uint8_t>(mcIn(r, I_REFSKIP));
        in.coeffLvl = static_cast<std::uint8_t>(mcIn(r, I_COEFFLVL));
        in.fastDecode = static_cast<std::uint8_t>(mcIn(r, I_FASTDECODE));
        in.qp = static_cast<std::uint32_t>(mcIn(r, I_STATICQP));
        in.encoderBitDepth = static_cast<std::uint8_t>(mcIn(r, I_BITDEPTH));
        in.resizeMode = static_cast<std::uint8_t>(mcIn(r, I_RESIZEMODE));
        in.tune = static_cast<std::uint8_t>(mcIn(r, I_TUNE));
        in.extendedCrfQindexOffset = static_cast<std::uint8_t>(mcIn(r, I_EXTENDEDCRF));
        in.enableDlfFlag = static_cast<std::uint8_t>(mcIn(r, I_ENABLEDLF));
        in.mfmvEnabled = mcIn(r, I_MFMVENABLED) != 0;
        in.rcStatGenPassMode = static_cast<std::uint8_t>(mcIn(r, I_RCSTATGEN));
        in.seqQpMod = static_cast<std::uint8_t>(mcIn(r, I_SEQQPMOD));
        in.superBlockSize = static_cast<std::uint32_t>(mcIn(r, I_SB));
        in.tpl = mcIn(r, I_TPL) != 0;
        in.enableInterintraCompound = mcIn(r, I_ENABLEIIC) != 0;
        in.refList0CountTry = static_cast<std::uint8_t>(mcIn(r, I_REFL0TRY));
        in.refList1CountTry = static_cast<std::uint8_t>(mcIn(r, I_REFL1TRY));
        in.r0Gen = mcIn(r, I_R0GEN) != 0;
        in.r0 = static_cast<double>(mcIn(r, I_R0BP)) / 100.0;
        in.frameSuperresEnabled = mcIn(r, I_SUPERRES) != 0;
        in.frameResizeEnabled = mcIn(r, I_RESIZEEN) != 0;
        in.pictureSbWidth = static_cast<std::uint16_t>(mcIn(r, I_SBW));
        in.pictureSbHeight = static_cast<std::uint16_t>(mcIn(r, I_SBH));
        in.refL0MfmvUsed = mcIn(r, I_REFL0MFMV) != 0;
        in.refL1MfmvUsed = mcIn(r, I_REFL1MFMV) != 0;

        l16_rdo::mode_config::MdCfgOut out{};
        l16_rdo::mode_config::deriveMdCfgDefault(in, &out);

        const long long* o = &r[kOut];
        CHECK(out.rdoqLevel == o[O_RDOQ]);
        CHECK(out.coeffShavingLevel == o[O_COEFFSHAVING]);
        CHECK(out.rateEstLevel == o[O_RATEEST]);
        CHECK(out.cdfCtrl.updateMv == o[O_CDFMV]);
        CHECK(out.cdfCtrl.updateSe == o[O_CDFSE]);
        CHECK(out.cdfCtrl.updateCoef == o[O_CDFCOEF]);
        CHECK(out.cdfCtrl.enabled == o[O_CDFEN]);
        CHECK(out.picFilterIntraLevel == o[O_FILTINTRA]);
        CHECK(out.allowHighPrecisionMv == (o[O_ALLOWHP] != 0));
        CHECK(out.wmLevel == o[O_WM]);
        CHECK(out.allowWarpedMotion == (o[O_ALLOWWARP] != 0));
        CHECK(out.isMotionModeSwitchable == (o[O_SWITCHABLE] != 0));
        CHECK(out.picObmcLevel == o[O_OBMC]);
        CHECK(out.approxInterRate == o[O_APPROX]);
        CHECK(out.skipIntra == (o[O_SKIPINTRA] != 0));
        CHECK(out.intraLevel == o[O_INTRA]);
        CHECK(out.distBasedAngIntraLevel == o[O_DISTANG]);
        CHECK(out.candReductionLevel == o[O_CANDRED]);
        CHECK(out.txtLevel == o[O_TXT]);
        CHECK(out.txShortcutLevel == o[O_TXSHORTCUT]);
        CHECK(out.pd0CostBiasWeight == o[O_PD0BIAS]);
        CHECK(out.interpolationSearchLevel == o[O_INTERPSEARCH]);
        CHECK(out.interpolationFilter == o[O_INTERPFILTER]);
        CHECK(out.chromaLevel == o[O_CHROMA]);
        CHECK(out.cflLevel == o[O_CFL]);
        CHECK(out.newNearestNearCombInjection == o[O_NEWNEAREST]);
        CHECK(out.unipred3x3Injection == o[O_UNIPRED]);
        CHECK(out.bipred3x3Injection == o[O_BIPRED]);
        CHECK(out.interCompoundMode == o[O_INTERCOMP]);
        CHECK(out.distBasedRefPruning == o[O_DISTPRUNE]);
        CHECK(out.spatialSseFullLoopLevel == o[O_SPATIALSSE]);
        CHECK(out.nsqGeomLevel == o[O_NSQGEOM]);
        CHECK(out.nsqSearchLevel == o[O_NSQSEARCH]);
        CHECK(out.interIntraLevel == o[O_INTERINTRA]);
        CHECK(out.txsLevel == o[O_TXS]);
        CHECK(out.txMode == o[O_TXMODE]);
        CHECK(out.nicLevel == o[O_NIC]);
        CHECK(out.mdSqMvSearchLevel == o[O_MDSQ]);
        CHECK(out.mdNsqMvSearchLevel == o[O_MDNSQ]);
        CHECK(out.mdPmeLevel == o[O_MDPME]);
        CHECK(out.meSubpelLevel == o[O_MESUBPEL]);
        CHECK(out.pmeSubpelLevel == o[O_PMESUBPEL]);
        CHECK(out.mds0Level == o[O_MDS0]);
        CHECK(out.picDisallow4x4 == (o[O_DIS4] != 0));
        CHECK(out.picBypassEncdec == (o[O_BYPASS] != 0));
        CHECK(out.picPd0Lvl == o[O_PD0]);
        CHECK(out.picDepthRemovalLevel == o[O_DEPTH]);
        CHECK(out.picBlockBasedDepthRefinementLevel == o[O_BREF]);
        CHECK(out.picLpd1Lvl == o[O_LPD1]);
        CHECK(out.lambdaWeight == o[O_LAMBDA]);
        CHECK(out.useRefFrameMvs == (o[O_MFMV] != 0));
        CHECK(out.dlfCtrls.enabled == o[O_DLFEN]);
        CHECK(out.dlfCtrls.sbBasedDlf == o[O_DLFSB]);
        CHECK(out.dlfCtrls.pickMethod == o[O_DLFPICK]);
        CHECK(out.dlfCtrls.dlfAvg == (o[O_DLF_AVG] != 0));
        CHECK(out.dlfCtrls.useRefAvgY == (o[O_DLF_REFY] != 0));
        CHECK(out.dlfCtrls.useRefAvgUv == (o[O_DLF_REFUV] != 0));
        CHECK(out.dlfCtrls.earlyExitConvergence == o[O_DLF_CONV]);
        CHECK(out.dlfCtrls.zeroFilterStrengthLvl == o[O_DLF_ZERO]);
        CHECK(out.dlfCtrls.prevDlfDistTh == o[O_DLF_PREV]);
        CHECK(out.useAccuratePartCtx == (o[O_ACCURATEPART] != 0));
    }
}

TEST_CASE("P3-7b mode_cfg readable pins: the P3-10 inter full-RD cell levels") {
    REQUIRE(gLoaded);
    REQUIRE(gRows.byTag.count("mode_cfg") == 1);
    const auto& rows = gRows.byTag["mode_cfg"];
    auto outOf = [&](std::size_t caseIdx) {
        const auto& r = rows.at(caseIdx);
        l16_rdo::mode_config::MdCfgPcs in{};
        in.encMode = static_cast<l16_rdo::mode_config::EncMode>(mcIn(r, I_ENCMODE));
        in.isISlice = mcIn(r, I_SLICETYPE) == 1;
        in.temporalLayerIndex = static_cast<std::uint8_t>(mcIn(r, I_TEMPORALLAYER));
        in.inputResolution = static_cast<l16_rdo::mode_config::ResolutionRange>(mcIn(r, I_INPUTRES));
        in.scsInputResolution = in.inputResolution;
        in.pictureQp = static_cast<std::uint32_t>(mcIn(r, I_PICTUREQP));
        in.scClass5 = static_cast<std::uint8_t>(mcIn(r, I_SCCLASS5));
        in.hierarchicalLevels = static_cast<std::uint8_t>(mcIn(r, I_HIERLEVELS));
        in.transitionPresent = mcIn(r, I_TRANSITION) != 0;
        in.isHighestLayer = mcIn(r, I_ISHIGHEST) != 0;
        in.isRef = mcIn(r, I_ISREF) != 0;
        in.frameType = static_cast<l16_rdo::mode_config::FrameType>(mcIn(r, I_FRAMETYPE));
        in.errorResilientMode = mcIn(r, I_ERRORRESILIENT) != 0;
        in.segmentationEnabled = mcIn(r, I_SEGENABLED) != 0;
        in.allowIntrabc = mcIn(r, I_ALLOWINTRABC) != 0;
        in.baseQIdx = static_cast<std::uint8_t>(mcIn(r, I_BASEQIDX));
        in.refHpPercentage = static_cast<std::int16_t>(mcIn(r, I_REFHP));
        in.refIntraPercentage = static_cast<std::uint8_t>(mcIn(r, I_REFINTRA));
        in.refSkipPercentage = static_cast<std::uint8_t>(mcIn(r, I_REFSKIP));
        in.coeffLvl = static_cast<std::uint8_t>(mcIn(r, I_COEFFLVL));
        in.fastDecode = static_cast<std::uint8_t>(mcIn(r, I_FASTDECODE));
        in.qp = static_cast<std::uint32_t>(mcIn(r, I_STATICQP));
        in.encoderBitDepth = static_cast<std::uint8_t>(mcIn(r, I_BITDEPTH));
        in.resizeMode = static_cast<std::uint8_t>(mcIn(r, I_RESIZEMODE));
        in.tune = static_cast<std::uint8_t>(mcIn(r, I_TUNE));
        in.extendedCrfQindexOffset = static_cast<std::uint8_t>(mcIn(r, I_EXTENDEDCRF));
        in.enableDlfFlag = static_cast<std::uint8_t>(mcIn(r, I_ENABLEDLF));
        in.mfmvEnabled = mcIn(r, I_MFMVENABLED) != 0;
        in.rcStatGenPassMode = static_cast<std::uint8_t>(mcIn(r, I_RCSTATGEN));
        in.seqQpMod = static_cast<std::uint8_t>(mcIn(r, I_SEQQPMOD));
        in.superBlockSize = static_cast<std::uint32_t>(mcIn(r, I_SB));
        in.tpl = mcIn(r, I_TPL) != 0;
        in.enableInterintraCompound = mcIn(r, I_ENABLEIIC) != 0;
        in.refList0CountTry = static_cast<std::uint8_t>(mcIn(r, I_REFL0TRY));
        in.refList1CountTry = static_cast<std::uint8_t>(mcIn(r, I_REFL1TRY));
        in.r0Gen = mcIn(r, I_R0GEN) != 0;
        in.r0 = static_cast<double>(mcIn(r, I_R0BP)) / 100.0;
        in.frameSuperresEnabled = mcIn(r, I_SUPERRES) != 0;
        in.frameResizeEnabled = mcIn(r, I_RESIZEEN) != 0;
        in.pictureSbWidth = static_cast<std::uint16_t>(mcIn(r, I_SBW));
        in.pictureSbHeight = static_cast<std::uint16_t>(mcIn(r, I_SBH));
        in.refL0MfmvUsed = mcIn(r, I_REFL0MFMV) != 0;
        in.refL1MfmvUsed = mcIn(r, I_REFL1MFMV) != 0;
        l16_rdo::mode_config::MdCfgOut out{};
        l16_rdo::mode_config::deriveMdCfgDefault(in, &out);
        return out;
    };
    // case 0 = ENC_MR base inter cell: cdf adaptation live, wm1, txs2/SELECT,
    // lambda_weight 0 (no weight for research mode), bypass off, mfmv on.
    {
        const auto o = outOf(0);
        CHECK(o.rdoqLevel == 1);
        CHECK(o.cdfCtrl.enabled == 1);
        CHECK(o.cdfCtrl.updateMv == 1);
        CHECK(o.cdfCtrl.updateCoef == 1);
        CHECK(o.wmLevel == 1);
        CHECK(o.allowWarpedMotion == true);
        CHECK(o.isMotionModeSwitchable == true);
        CHECK(o.txsLevel == 2);
        CHECK(o.txMode == 1);
        CHECK(o.lambdaWeight == 0);
        CHECK(o.picBypassEncdec == false);
        CHECK(o.useRefFrameMvs == true);
        CHECK(o.dlfCtrls.enabled == 1);
    }
    // case 1 = ENC_M0: update_cdf_level 1 (coef on), lambda 150, bypass off.
    {
        const auto o = outOf(1);
        CHECK(o.cdfCtrl.updateMv == 1);
        CHECK(o.cdfCtrl.updateSe == 1);
        CHECK(o.cdfCtrl.updateCoef == 1);
        CHECK(o.cdfCtrl.enabled == 1);
        CHECK(o.lambdaWeight == 150);
        CHECK(o.picBypassEncdec == false);
        CHECK(o.picObmcLevel == 3);
        CHECK(o.wmLevel == 1);
        CHECK(o.txsLevel == 2);
    }
    // case 2 = ENC_M1: update_cdf_level 2 (mv off, se/coef on); txs still 2;
    // mds0_level 0, pic_pd0_lvl 0, wm 1.
    {
        const auto o = outOf(2);
        CHECK(o.cdfCtrl.updateMv == 0);
        CHECK(o.cdfCtrl.updateSe == 1);
        CHECK(o.cdfCtrl.updateCoef == 1);
        CHECK(o.cdfCtrl.enabled == 1);
        CHECK(o.txsLevel == 2);
        CHECK(o.mds0Level == 0);
        CHECK(o.picPd0Lvl == 0);
        CHECK(o.wmLevel == 1);
        CHECK(o.lambdaWeight == 150);
    }
    // case 3 = ENC_M2: txs off -> TX_MODE_LARGEST; wm 3; bypass still 0.
    {
        const auto o = outOf(3);
        CHECK(o.txsLevel == 0);
        CHECK(o.txMode == 0);
        CHECK(o.wmLevel == 3);
        CHECK(o.picObmcLevel == 5);
        CHECK(o.picBypassEncdec == false);
        CHECK(o.picDisallow4x4 == false);
    }
    // case 4 = ENC_M3: bypass on, disallow4x4, mds0 1, pd0 1, lambda 150.
    {
        const auto o = outOf(4);
        CHECK(o.picBypassEncdec == true);
        CHECK(o.picDisallow4x4 == true);
        CHECK(o.mds0Level == 1);
        CHECK(o.picPd0Lvl == 1);
        CHECK(o.cdfCtrl.updateMv == 0);
        CHECK(o.cdfCtrl.updateSe == 1);
        CHECK(o.cdfCtrl.updateCoef == 1);
        CHECK(o.cdfCtrl.enabled == 1);
    }
    // case 12 = ENC_M11: rdoq 2, wm/obmc/skip_intra off, txt 10, tx_shortcut 3.
    {
        const auto o = outOf(12);
        CHECK(o.rdoqLevel == 2);
        CHECK(o.wmLevel == 0);
        CHECK(o.allowWarpedMotion == false);
        CHECK(o.isMotionModeSwitchable == false);
        CHECK(o.picObmcLevel == 0);
        CHECK(o.skipIntra == false);
        CHECK(o.txtLevel == 10);
        CHECK(o.txShortcutLevel == 3);
        CHECK(o.distBasedRefPruning == 5);
    }
    // case 13 = ENC_M12: intra_level MAX_INTRA_LEVEL-1 = 9, txt/txs 0.
    {
        const auto o = outOf(13);
        CHECK(o.intraLevel == 9);
        CHECK(o.distBasedAngIntraLevel == 0);
        CHECK(o.txtLevel == 0);
        CHECK(o.txsLevel == 0);
        CHECK(o.rdoqLevel == 2);
    }
    // case 14 = ENC_M13: bypass on, txs 0.
    {
        const auto o = outOf(14);
        CHECK(o.picBypassEncdec == true);
        CHECK(o.txsLevel == 0);
    }
    // DLF rows: case 10 (ENC_M9, tl2, not last layer) derives dlf level 6 ->
    // sb_based DLF with LPF_PICK_FROM_Q (2), enabled 1.
    {
        const auto o = outOf(10);
        CHECK(o.dlfCtrls.enabled == 1);
        CHECK(o.dlfCtrls.sbBasedDlf == 1);
        CHECK(o.dlfCtrls.pickMethod == 2);
    }
}

TEST_CASE("P3-7b expected_p3rd prefix chain is intact") {
    // expected_p3rd.txt before P3-7b was 44,628 B / 412 rows; P3-7b appends
    // Section 15 only, and P3-8a appends Section 16 (the 7 cfl_* tags). The
    // 412-row prefix is pinned by the other P3 replay cases; this case pins
    // the appended tag sizes and the section order. P3-9a appends Section 17
    // (part_ctx, part_rate, part_depth); P3-9b appends Section 18 (part_tree).
    REQUIRE(gLoaded);
    CHECK(gRows.byTag.size() == 33);
    CHECK(gRows.byTag["mode_cfg"].size() == 118);
    CHECK(gRows.byTag["coeff_lvl"].size() == 36);
    CHECK(gRows.byTag["cfl_alpha"].size() == 256);
    CHECK(gRows.byTag["cfl_predict"].size() == 126);
    CHECK(gRows.byTag["cfl_ac"].size() == 7);
    CHECK(gRows.byTag["cfl_ac_comp"].size() == 7);
    CHECK(gRows.byTag["cfl_cost"].size() == 33);
    CHECK(gRows.byTag["cfl_pick"].size() == 6);
    CHECK(gRows.byTag["cfl_uvrate"].size() == 20);
    CHECK(gRows.byTag["part_ctx"].size() == 10);
    CHECK(gRows.byTag["part_rate"].size() == 47);
    CHECK(gRows.byTag["part_depth"].size() == 34);
    CHECK(gRows.byTag["part_tree"].size() == 42);
    CHECK(gRows.byTag["tx_cdf"].size() == 4);
    CHECK(gRows.byTag["full_tx"].size() == 27);
}
