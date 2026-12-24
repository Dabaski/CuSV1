// l16_rdo A4 slice 5: the genuinely-absent sig_deriv family.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_mode_config.c
//   should_disable_cdf_update            (:9559-:9576)
//   svt_aom_sig_deriv_mode_decision_config_rtc   (:9578-:9991)
//   svt_aom_sig_deriv_mode_decision_config_allintra (:9993-:10230)
//
// Carrier pattern (the lean-carrier pattern used by the landed deriveMdCfgDefault
// in mode_config.h/.cpp, and slice 4's md_config.h lean-carrier pattern): each
// composition takes a lean INPUT carrier by const-ref (exactly the fields the
// reference reads, with the reference field names and reference-path comments)
// and writes a lean OUTPUT carrier by ref (the reference's written surface).
// The helpers are the landed camelCase fns from l16_rdo::mode_config (never
// re-implemented here), following the slice-4 precedent of folding the reference's
// struct walls into a small carrier rather than carrying the reference's
// PictureControlSet/PictureParentControlSet/FrameHeader pointers.
//
// On the task's "struct-free ruling" question: a full 1:1 port of the two
// mode-decision-config dispatchers was FEASIBLE (every inner helper is landed and
// tested), so the struct-free ruling was NOT needed. The carrier pattern used
// here is the lean-carrier pattern below (matching the already-landed
// deriveMdCfgDefault), documented in the executor report - not the md_config.h
// struct-free parameter-threaded form. The output carrier mirrors the reference's
// written-and-read surface; the default composition (deriveMdCfgDefault) stays
// untouched.
//
// Named deviations:
//   - rtime_alloc_ec_ctx_array (:9653/:10030): the memory allocation for the
//     EC-ctx array is NOT ported (the landed deriveMdCfgDefault folds the
//     equivalent allocation out); enabled is carried so the caller can see
//     the gate fires.
//   - SVT_EFFECTIVE_HBD_MD (:9955): the pinned build's hbd_md is a plain
//     uint8_t (the landed deriveMdCfgDefault folds the same check to 0 on a
//     boolean); the lpd1 gate reads hbdMd only for the != 0 arm.
//   - FTR_RTC_INTER_PALETTE is #if'd 1 in the pinned build
//     (EbDebugMacros.h:37); the port threads the gate as a runtime parameter
//     (the palette precedent), so both arms stay testable.
#pragma once

#include <cstdint>

#include "mode_config.h"

namespace l16_rdo {
namespace sig_deriv {

// svt_aom_should_disable_cdf_update (:9559-:9576). The rc walls thread as
// parameters (the RE8A precedent); the is_islice gate is the slice flag.
bool shouldDisableCdfUpdate(l16_rdo::mode_config::EncMode encMode, bool isISlice,
                            int framesSinceKey, int framesSinceCdfUpdate);

// ---------------------------------------------------------------------------
// svt_aom_sig_deriv_mode_decision_config_rtc (:9578-:9991).
// ----------------------------------------------------------------------------

// Carrier: the pcs/ppcs/frm_hdr/scs fields the rtc dispatcher reads. isBase is
// frame_is_boosted(ppcs) (:100-:110) threaded as a parameter (the RE8A precedent).
struct MdCfgRtcPcs {
    l16_rdo::mode_config::EncMode encMode;          // pcs->enc_mode
    bool isBase;                                    // frame_is_boosted(ppcs)
    l16_rdo::mode_config::ResolutionRange inputResolution;    // ppcs->input_resolution
    l16_rdo::mode_config::ResolutionRange scsInputResolution;  // scs->input_resolution
    bool isISlice;                                  // pcs->slice_type == I_SLICE
    std::uint8_t scClass5;                         // ppcs->sc_class5
    std::uint8_t fastDecode;                        // scs->static_config.fast_decode
    bool transitionPresent;                         // ppcs->transition_present == 1
    std::uint32_t sqQp;                             // scs->static_config.qp
    std::uint8_t hierarchicalLevels;                // ppcs->hierarchical_levels
    bool paletteLevel;                              // ppcs->palette_level (pre-gate)
    std::uint16_t normMeDist;                       // ppcs->norm_me_dist (frame-idle gate)
    bool ftrRtcInterPalette;                        // FTR_RTC_INTER_PALETTE (:9596)
    bool mfmvEnabled;                               // scs->mfmv_enabled
    bool errorResilientMode;                        // frm_hdr->error_resilient_mode
    l16_rdo::mode_config::FrameType frameType;      // frm_hdr->frame_type
    bool allowScreenContentTools;                   // frm_hdr->allow_screen_content_tools (pre-gate)
    bool allowIntrabc;                              // frm_hdr->allow_intrabc
    bool frameSuperresEnabled;                      // ppcs->frame_superres_enabled
    std::uint8_t resizeMode;                        // scs->static_config.resize_mode
    std::uint8_t tune;                              // scs->static_config.tune
    std::uint16_t pictureQp;                        // ppcs->picture_qp
    std::uint8_t extendedCrfQindexOffset;           // scs->static_config.extended_crf_qindex_offset
    std::uint8_t enableDlfFlag;                     // scs->static_config.enable_dlf_flag
    bool segmentationEnabled;                       // frm_hdr->segmentation_params.segmentation_enabled
    std::uint8_t encoderBitDepth;                   // scs->static_config.encoder_bit_depth
    std::uint8_t seqQpMod;                          // scs->seq_qp_mod
    std::uint8_t rcStatGenPassMode;                 // scs->rc_stat_gen_pass_mode
    std::uint8_t refSkipPercentage;                 // pcs->ref_skip_percentage
    std::uint8_t coeffLvl;                          // pcs->coeff_lvl
    std::uint16_t baseQIdx;                         // frm_hdr->quantization_params.base_q_idx
    std::int16_t refHpPercentage;                   // pcs->ref_hp_percentage
    std::uint32_t picAvgVariance;                   // ppcs->pic_avg_variance
    std::uint16_t picSbWidth;                       // ppcs->picture_sb_width
    std::uint16_t picSbHeight;                      // ppcs->picture_sb_height
    std::uint8_t hbdMd;                             // ppcs->hbd_md
    std::uint32_t superBlockSize;                   // scs->super_block_size
    std::uint8_t temporalLayerIndex;                // ppcs->temporal_layer_index
    bool r0Gen;                                     // ppcs->r0_gen
    double r0;                                      // ppcs->r0
    std::uint8_t refList0CountTry;                  // ppcs->ref_list0_count_try
    std::uint8_t refList1CountTry;                  // ppcs->ref_list1_count_try
    bool refL0MfmvUsed;                             // ref_obj_l0->is_mfmv_used
    bool refL1MfmvUsed;                             // ref_obj_l1->is_mfmv_used
    bool tpl;                                       // scs->tpl
    bool enableInterintraCompound;                  // scs->seq_header.enable_interintra_compound
    // the should_disable_cdf_update context walls:
    int framesSinceKey;                             // enc_ctx->rc.frames_since_key
    int framesSinceCdfUpdate;                       // enc_ctx->rc.frames_since_cdf_update
    bool disableCdfUpdateAlreadySet;                // frm_hdr->disable_cdf_update (pre-gate)
};

// The wrapper struct for the set_pic_pd0_lvl and set_cdf_controls walls is
// rebuilt per call site (mirroring the landed deriveMdCfgDefault precedent).

// The written wall surface.
struct MdCfgRtcOut {
    bool useRefFrameMvs;                 // ppcs->frm_hdr.use_ref_frame_mvs (via mfmv_controls)
    std::uint8_t rdoqLevel;
    std::uint8_t coeffShavingLevel;
    std::uint8_t rateEstLevel;
    l16_rdo::mode_config::CdfCtrls cdfCtrls;
    std::uint8_t picFilterIntraLevel;
    bool useAccuratePartCtx;             // ppcs->use_accurate_part_ctx
    bool disableCdfUpdate;               // frm_hdr->disable_cdf_update
    bool allowHighPrecisionMv;           // frm_hdr->allow_high_precision_mv
    bool allowWarpedMotion;              // frm_hdr->allow_warped_motion
    bool isMotionModeSwitchable;         // frm_hdr->is_motion_mode_switchable
    std::uint8_t picObmcLevel;           // ppcs->pic_obmc_level
    std::uint8_t approxInterRate;
    bool skipIntra;
    std::uint8_t intraLevel;
    std::uint8_t distBasedAngIntraLevel;
    std::uint8_t candReductionLevel;
    std::uint8_t txtLevel;
    std::uint8_t txShortcutLevel;
    std::uint16_t pd0CostBiasWeight;   // uint16_t in the reference (pcs.h:338)
    std::uint8_t interpolationSearchLevel;
    std::uint8_t interpolationFilter;    // frm_hdr->interpolation_filter
    std::uint8_t chromaLevel;
    std::uint8_t cflLevel;
    std::uint8_t newNearestNearCombInjection;
    std::uint8_t unipred3x3Injection;
    std::uint8_t bipred3x3Injection;
    std::uint8_t interCompoundMode;
    std::uint8_t distBasedRefPruning;
    std::uint8_t spatialSseFullLoopLevel;
    std::uint8_t nsqGeomLevel;
    std::uint8_t nsqSearchLevel;
    std::uint8_t interIntraLevel;
    std::uint8_t txsLevel;
    std::uint8_t txMode;                 // frm_hdr->tx_mode
    std::uint8_t nicLevel;
    std::uint8_t mdSqMvSearchLevel;
    std::uint8_t mdNsqMvSearchLevel;
    std::uint8_t mdPmeLevel;
    std::uint8_t meSubpelLevel;
    std::uint8_t pmeSubpelLevel;
    std::uint8_t mds0Level;
    bool picDisallow4x4;
    bool picBypassEncdec;
    std::uint8_t picPd0Lvl;
    std::uint8_t picDepthRemovalLevel;
    std::uint8_t picBlockBasedDepthRefinementLevel;
    std::uint8_t picLpd1Lvl;
    std::uint16_t lambdaWeight;
    l16_rdo::mode_config::DlfCtrls dlfCtrls;
    std::uint8_t paletteLevel;           // ppcs->palette_level (gate-modified)
    l16_rdo::mode_config::PaletteCtrls paletteCtrls;  // set by the gate's set_palette_level(ppcs, 0)
    bool allowScreenContentTools;        // frm_hdr->allow_screen_content_tools (gate-modified)
};

void deriveMdCfgRtc(const MdCfgRtcPcs& in, MdCfgRtcOut& out);

// ---------------------------------------------------------------------------
// svt_aom_sig_deriv_mode_decision_config_allintra (:9993-:10230).
// ----------------------------------------------------------------------------

struct MdCfgAllIntraPcs {
    l16_rdo::mode_config::EncMode encMode;          // pcs->enc_mode
    bool isBase;                                    // frame_is_boosted(ppcs)
    l16_rdo::mode_config::ResolutionRange inputResolution;    // ppcs->input_resolution
    std::uint8_t fastDecode;                        // scs->static_config.fast_decode
    bool isISlice;                                  // pcs->slice_type == I_SLICE
    std::uint8_t scClass5;                          // ppcs->sc_class5
    std::uint8_t tune;                              // scs->static_config.tune
    std::uint16_t pictureQp;                        // ppcs->picture_qp
    std::uint8_t extendedCrfQindexOffset;           // scs->static_config.extended_crf_qindex_offset
    std::uint8_t enableDlfFlag;                     // scs->static_config.enable_dlf_flag
    bool allowIntrabc;                              // frm_hdr->allow_intrabc
    bool segmentationEnabled;                       // frm_hdr->segmentation_params.segmentation_enabled
    std::uint8_t coeffLvl;                          // pcs->coeff_lvl
    std::uint8_t refSkipPercentage;                 // pcs->ref_skip_percentage
    std::uint8_t temporalLayerIndex;                // ppcs->temporal_layer_index
    bool r0Gen;                                     // ppcs->r0_gen
    double r0;                                      // ppcs->r0
    std::uint8_t seqQpMod;                          // scs->seq_qp_mod
    std::uint32_t qp;                               // scs->static_config.qp
    std::uint32_t superBlockSize;                   // scs->super_block_size
    bool tpl;                                       // scs->tpl
    bool refL0MfmvUsed;                             // ref_obj_l0->is_mfmv_used
    bool refL1MfmvUsed;                             // ref_obj_l1->is_mfmv_used
    std::uint8_t refList1CountTry;                  // ppcs->ref_list1_count_try
};

struct MdCfgAllIntraOut {
    bool useRefFrameMvs;                 // ppcs->frm_hdr.use_ref_frame_mvs (via mfmv_controls)
    std::uint8_t rdoqLevel;
    std::uint8_t coeffShavingLevel;
    std::uint8_t rateEstLevel;
    l16_rdo::mode_config::CdfCtrls cdfCtrls;
    std::uint8_t picFilterIntraLevel;
    bool useAccuratePartCtx;
    std::uint8_t intraLevel;
    std::uint8_t distBasedAngIntraLevel;
    std::uint8_t txtLevel;
    std::uint8_t chromaLevel;
    std::uint8_t cflLevel;
    std::uint8_t newNearestNearCombInjection;
    std::uint8_t unipred3x3Injection;
    std::uint8_t bipred3x3Injection;
    std::uint8_t interCompoundMode;
    std::uint8_t distBasedRefPruning;
    std::uint8_t spatialSseFullLoopLevel;
    std::uint8_t nsqGeomLevel;
    std::uint8_t nsqSearchLevel;
    std::uint8_t txsLevel;
    std::uint8_t txMode;                 // frm_hdr->tx_mode
    std::uint8_t nicLevel;
    std::uint8_t mdSqMvSearchLevel;
    std::uint8_t mdNsqMvSearchLevel;
    std::uint8_t mdPmeLevel;
    std::uint8_t mds0Level;
    bool picDisallow4x4;
    bool picBypassEncdec;
    std::uint8_t picPd0Lvl;
    std::uint8_t picBlockBasedDepthRefinementLevel;
    std::uint16_t lambdaWeight;
    l16_rdo::mode_config::DlfCtrls dlfCtrls;
};

void deriveMdCfgAllIntra(const MdCfgAllIntraPcs& in, MdCfgAllIntraOut& out);

}  // namespace sig_deriv
}  // namespace l16_rdo
