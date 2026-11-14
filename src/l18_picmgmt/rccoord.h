// l18_picmgmt - resource_coordination_process.c spans (RCCOORD).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/
// resource_coordination_process.c. The pure arithmetic is 1:1 over
// carriers; the mutex blocks (sc_buffer_mutex, total_number_of_shown_
// frames_mutex), the svt_av1_get_time wall-clock reads and the fifo
// posting inside the kernel driver are PARKED.
#pragma once

#include <cstdint>

#include "picmgmt.h" // AtomicVarU32, EbErrorType, PicBufferDesc, FrameScaleEvts
#include "srm.h" // EbError (the assert-mapping error codes)

namespace l18_picmgmt {

// The quantizer_to_qindex table (md_process.c:20-:23), duplicated from l15
// (l18 cannot link l15; the SYM1 precedent); diff-verified against the
// reference file by the test oracle.
extern const std::uint8_t kQuantizerToQindex[64];

// PictureParentControlSet + its scs, minimal carry for the film-grain seed
// walk: the scs's running seed and the frame header's consumed seed.
struct RcCoordCarrier {
    std::uint16_t scsFilmGrainRandomSeed; // scs->film_grain_random_seed
    std::uint16_t frameHdrRandomSeed;     // frm_hdr.film_grain_params.random_seed
};

// assign_film_grain_random_seed (resource_coordination_process.c:310-:317).
void assignFilmGrainRandomSeed(RcCoordCarrier* pcs);

// The two-pointer form the reset_pcs_av1 carrier consumes (:470); the
// RcCoordCarrier form delegates to it.
void assignFilmGrainRandomSeedPtr(std::uint16_t* scsSeed, std::uint16_t* hdrSeed);

// get_delta_q_res (:319-:342): the qindex ladder, gated on
// enable_variance_boost; DEFAULT_DELTA_Q_RES = 1 (definitions.h:1336).
std::uint8_t deltaQRes(std::uint8_t qp, bool enableVarianceBoost);

// ---------------------------------------------------------------------------
// RC2: reset_pcs_av1 (resource_coordination_process.c:344-:473).
// ---------------------------------------------------------------------------

// FrameHeader, minimal carry: exactly the fields reset_pcs_av1 writes
// (frm_hdr.h surface). Enum identity values cited per field.
struct ResetFrmHdr {
    int skipModeAllowed;  // skip_mode_params.skip_mode_allowed
    int skipModeFlag;     // skip_mode_params.skip_mode_flag
    int frameType;        // KEY_FRAME = 0 (definitions.h:1586)
    int showFrame;
    int showableFrame;
    int disableCdfUpdate;
    int allowHighPrecisionMv;
    int forceIntegerMv;
    int allowWarpedMotion;
    int baseQIdx;
    int deltaQAc[3]; // [PLANE_Y, PLANE_U, PLANE_V]
    int deltaQDc[3];
    int usingQmatrix;
    int qm[3];
    int isMotionModeSwitchable;
    int filterLevel[2];
    int filterLevelU;
    int filterLevelV;
    int sharpnessLevel;
    int modeRefDeltaEnabled;
    int modeRefDeltaUpdate;
    int modeDeltas[2];
    int refDeltas[8];
    int allLossless;
    int codedLossless;
    int reducedTxSet;
    int referenceMode; // SINGLE_REFERENCE = 0 (definitions.h:1472)
    int primaryRefFrame;
    int errorResilientMode;
    int cdefDamping;
    std::uint8_t cdefYStrength[16];  // CDEF_MAX_STRENGTHS (definitions.h:1440)
    std::uint8_t cdefUvStrength[16];
    int cdefBits;
    int deltaQPresent;
    int deltaQRes;
    int deltaLfPresent;
    int deltaLfRes;
    int deltaLfMulti;
    std::int64_t currentFrameId;
    int frameRefsShortSignaling;
};

// The scs->static_config reads, flattened onto the carrier (the A10P
// carrier precedent).
struct ResetScsConfig {
    int lumaYDcQindexOffset;
    int chromaUAcQindexOffset;
    int chromaUDcQindexOffset;
    int chromaVAcQindexOffset;
    int chromaVDcQindexOffset;
    int enableQm;
    std::uint32_t qp;
    bool enableVarianceBoost;
    int rateControlMode; // SVT_AV1_RC_MODE_CBR = 2 (EbSvtAv1Enc.h:178)
    int intraPeriodLength;
    std::uint32_t meSegmentColCountArray;
    std::uint32_t meSegmentRowCountArray;
};

// PictureParentControlSet, minimal carry: the fields reset_pcs_av1 writes
// plus the frm_hdr it drives. The me_ready cond-var create and the
// me_data_wrapper / downscaled_pic_wrapper / ds_pics pointer NULLs are
// carried as their pointer fields; svt_create_cond_var is PARKED.
struct PcsAv1Carrier {
    ResetFrmHdr frmHdr;

    std::uint32_t filtToUnfiltDiff;
    bool gmPpDetected;
    bool gmPpEnabled;
    int isGmOn;
    std::uint32_t gfInterval;
    int referenceReleased;
    int refreshFrameContext; // REFRESH_FRAME_CONTEXT_DISABLED = 0
    int frameContextIdx;
    int fbOfContextType[8]; // REF_FRAMES
    std::uint64_t frameOffset;
    int largeScaleTile;
    int uniformTileSpacingFlag; // cm->tiles_info.uniform_tile_spacing_flag
    int nbCdefStrengths;
    bool allowCompInterInter;
    void* meDataWrapper;
    void* downscaledPicWrapper;
    void* dsPicsPicturePtr;
    void* dsPicsQuarterPicturePtr;
    void* dsPicsSixteenthPicturePtr;
    int maxNumberOfPusPerSb;
    AtomicVarU32* paMeDone;
    int meSegmentsCompletionCount;
    std::uint8_t meSegmentsColumnCount;
    std::uint8_t meSegmentsRowCount;
    std::uint16_t meSegmentsTotalCount;
    int tplDispCodedSbCount;
    int tplSrcDataReady;
    int tfMotionDirection;
    std::uint64_t pictureNumber;
    ResetScsConfig scsConfig;

    // The film-grain seed walk (:470 -> :310-:317): the scs's running seed
    // and the frame header's consumed seed.
    std::uint16_t scsFilmGrainRandomSeed;
    std::uint16_t frmHdrRandomSeed;
};

// reset_pcs_av1 (:344-:473): the field reset plus the CBR frame_offset
// modulo, the me-segment arithmetic and the film-grain seed assignment.
// The svt_create_cond_var(&pcs->me_ready) call is PARKED (the OS cond-var
// wall); the atomic routes to the landed svt_threads atomicSetU32.
EbErrorType resetPcsAv1(PcsAv1Carrier* pcs);

// ---------------------------------------------------------------------------
// RC3: the overlay/resize spans (:479-:560, :634-:651, :656-:669,
// :674-:708).
// ---------------------------------------------------------------------------

// The RESIZE_MODE enum (EbSvtAv1Enc.h:123-:129), verbatim order:
// NONE, FIXED, RANDOM, DYNAMIC, RANDOM_ACCESS, MODES.
enum RcResizeMode { RESIZE_NONE_ = 0, RESIZE_FIXED_ = 1, RESIZE_RANDOM_ = 2, RESIZE_DYNAMIC_ = 3,
                    RESIZE_RANDOM_ACCESS_ = 4 };

// EbRefFrameScale (EbSvtAv1Enc.h), minimal carry: the event the resize
// scan writes.
struct ResizeEvtCarrier {
    std::int32_t scaleMode;    // RESIZE_FIXED
    std::uint32_t scaleDenom;
    std::uint32_t scaleKfDenom;
};

// The SequenceControlSet carrier for the RC3/RC4/RC5 spans: the input dims
// and pads, the flattened static_config fields the spans read, and the
// frame_scale_evts member.
struct RcScs {
    std::uint16_t maxInputLumaWidth;
    std::uint16_t maxInputLumaHeight;
    std::uint16_t maxInputPadRight;
    std::uint16_t maxInputPadBottom;
    std::uint16_t border;
    std::uint16_t subsamplingX;
    std::uint16_t subsamplingY;
    std::uint32_t chromaWidth;
    std::uint32_t chromaHeight;
    ResolutionRange inputResolution;

    // static_config (flattened, the A10P carrier precedent).
    std::uint32_t encoderBitDepth;
    EbColorFormat encoderColorFormat;
    std::int32_t superresMode;
    std::int32_t resizeMode;
    std::int32_t forcedMaxFrameWidth;
    std::int32_t forcedMaxFrameHeight;
    std::int32_t sframeDist;
    bool sframePosis; // sframe_posi.sframe_posis != NULL
    std::uint32_t qp;
    std::uint32_t targetBitRate;
    std::uint32_t frameRateNumerator;
    std::uint32_t frameRateDenominator;
    double frameRate;

    // update_new_param's derived outputs.
    std::uint32_t sourceWidth;
    std::uint32_t sourceHeight;
    std::int32_t seqHeaderMaxFrameWidth;
    std::int32_t seqHeaderMaxFrameHeight;

    FrameScaleEvts frameScaleEvts;
};

// SVT_EFFECTIVE_BIT_DEPTH (EbConfigMacros.h:293) is the identity under the
// pinned high-bit-depth build (grep-verified; the :301 branch is the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 fork).
inline std::uint32_t svtEffectiveBitDepth(std::uint32_t bitDepth) {
    return bitDepth;
}

// copy_frame_buffer_overlay (:479-:560): the 8-bit row walk or the 16-bit
// packed whole-buffer copies. is16bitInput comes from
// SVT_EFFECTIVE_BIT_DEPTH(config->encoder_bit_depth) > 8 (the config is
// carried in scs->encoderBitDepth).
void copyFrameBufferOverlay(RcScs* scs, PicBufferDesc* dst, const PicBufferDesc* src, bool is16bitInput);

// buffer_update_needed (:656-:669): the %8 round-up vs the desc's max dims.
bool bufferUpdateNeeded(const PicBufferDesc* inputBuffer, const RcScs* scs);

// svt_overlay_buffer_header_update (:674-:708): derive the init data from
// the scs + config and dispatch to the landed update twins.
void overlayBufferHeaderUpdate(RcScs* scs, PicBufferDesc* inputBuffer, bool noy8b);

// retrieve_resize_event (:634-:651): the RESIZE_RANDOM_ACCESS scan.
void retrieveResizeEvent(RcScs* scs, std::uint64_t picNum, bool* rcResetFlag, ResizeEvtCarrier* resizeEvt);

// ---------------------------------------------------------------------------
// RC4: the on-the-fly event walks (:713-:920).
// ---------------------------------------------------------------------------

// PrivDataType (EbSvtAv1.h:241-:252), verbatim order.
enum PrivDataType {
    PRIVATE_DATA_ = 0,
    REF_FRAME_SCALING_EVENT_ = 1,
    ROI_MAP_EVENT_ = 2,
    RES_CHANGE_EVENT_ = 3,
    RATE_CHANGE_EVENT_ = 4,
    FRAME_RATE_CHANGE_EVENT_ = 5,
    COMPUTE_QUALITY_EVENT_ = 6,
    PRESET_CHANGE_EVENT_ = 7,
    REF_STORE_EVENT_ = 8,
    REF_CLEAR_EVENT_ = 9,
    REF_USE_EVENT_ = 10,
    MG_SIZE_CHANGE_EVENT_ = 11,
};

// EbPrivDataNode (EbSvtAv1.h:255-:261), verbatim fields.
struct PrivNode {
    int nodeType;
    void* data;
    std::uint32_t size;
    PrivNode* next;
};

// The payloads (EbSvtAv1.h:284-:338), verbatim fields.
struct InputPicDef {
    std::uint16_t inputLumaWidth;
    std::uint16_t inputLumaHeight;
    std::uint16_t inputPadBottom;
    std::uint16_t inputPadRight;
};
struct RateInfo {
    std::uint32_t seqQp;
    std::uint32_t targetBitRate;
};
struct FrameRateInfo {
    std::uint32_t frameRateNumerator;
    std::uint32_t frameRateDenominator;
};
struct PresetInfo {
    std::int8_t encMode;
};
struct MgSizeInfo {
    std::uint32_t hierarchicalLevels;
};
struct ComputeQualityInfo {
    bool computePsnr;
    bool computeSsim;
};
struct RefFrameCmd {
    std::uint32_t picId; // 0 is the "no event" sentinel
};

// EbRefFrameScale (EbSvtAv1.h:262-:266).
struct RefFrameScale {
    std::uint8_t scaleMode;
    std::uint32_t scaleDenom;
    std::uint32_t scaleKfDenom;
};

// ResourceCoordinationContext, minimal carry: the change flags + the
// runtime values the walks read/write.
struct RcCtxCarrier {
    bool seqParamChange;
    bool videoResChange;
    bool bitrateChanged;
    bool frameRateChanged;
    std::uint32_t runtimeTargetBitRate;
    std::uint32_t runtimeFrameRateNumerator;
    std::uint32_t runtimeFrameRateDenominator;
    std::uint32_t newHierarchicalLayers;
    std::int8_t runtimeEncMode;
    ResizeEvtCarrier encCtxResizeEvt; // scs->enc_ctx->resize_evt
    void* encCtxRoiMapEvt;            // scs->enc_ctx->roi_map_evt
};

// RcScs carries the RC4 targets directly (flattened static_config): qp,
// target_bit_rate, the frame-rate pair + double, the forced max dims and
// the seq-header outputs.

// PictureParentControlSet, minimal carry for update_frame_event.
struct PpcsEventCarrier {
    std::uint32_t refMgmtStoreId;
    std::uint32_t refMgmtClearId;
    std::uint32_t refMgmtUseId;
    bool rcResetFlag;
    bool computePsnr;
    bool computeSsim;
    PrivNode* inputNodes;
    ResizeEvtCarrier resizeEvtLocal; // the pcs's own resize_evt storage
    ResizeEvtCarrier* resizeEvtOut;  // pcs->resize_evt (copied from the enc_ctx)
    void* roiMapEvtOut;              // pcs->roi_map_evt
    bool enableRoiMap;               // scs->static_config.enable_roi_map
};

// update_input_pic_def (:753-:774): isKeyPicture threads
// input_ptr->pic_type == EB_AV1_KEY_PICTURE. The assert maps to EbError::
// Assert (named deviation).
EbError updateInputPicDef(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs, bool isKeyPicture);

// update_rate_info (:777-:795).
EbError updateRateInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs);

// update_frame_rate_info (:798-:816).
EbError updateFrameRateInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs);

// update_mg_size_info (:819-:830).
EbError updateMgSizeInfo(RcCtxCarrier* ctx, PrivNode* nodes);

// update_preset_info (:840-:855): the svt_aom_clamp_mrp_ctrls_to_runtime_
// preset call inside the changed branch is PARKED (the l16 mode-config
// wall).
EbError updatePresetInfo(RcCtxCarrier* ctx, PrivNode* nodes, RcScs* scs);

// update_new_param (:713-:750): the pad arithmetic (MIN_BLOCK_SIZE = 8),
// the chroma dims, the seq-header max-dims ladder, the landed
// deriveInputResolution. svt_aom_set_mfmv_config and set_segments_numbers
// are PARKED named.
void updateNewParam(RcScs* scs, std::int8_t encMode);

// update_frame_event (:857-:920): the node walk + the resize stamping
// through the landed retrieveResizeEvent. The SVT_ERROR logs are dropped
// with the skip/keep-first behavior kept (named deviation).
void updateFrameEvent(PpcsEventCarrier* pcs, RcCtxCarrier* ctx, RcScs* scs, std::uint64_t picNum);

// ---------------------------------------------------------------------------
// RC5: speed_buffer_control (:153-:307), time-threaded.
// ---------------------------------------------------------------------------

// svt_av1_compute_overall_elapsed_time_ms (svt_time.c:31-:36), ported for
// the speed control's two durations.
double elapsedMs(std::uint64_t startSeconds, std::uint64_t startUseconds, std::uint64_t finishSeconds,
                 std::uint64_t finishUseconds);

// The speed-control constants (definitions.h:1788-:1792).
constexpr std::int64_t kScFramesToIgnore = 1000;
constexpr std::int64_t kScFramesIntervalSpeed = 60;
constexpr std::int64_t kScFramesIntervalT1 = 60;
constexpr std::int64_t kScFramesIntervalT2 = 180;
constexpr std::int64_t kScFramesIntervalT3 = 120;

// ResourceCoordinationContext, minimal carry: the speed-control state
// (resource_coordination_process.c:32-:82).
struct RcSpeedCtx {
    std::int8_t prevEncModeDelta;
    std::uint8_t prevChangeCond;
    std::int64_t previousModeChangeBuffer;
    std::int64_t previousModeChangeFrameIn;
    std::int64_t previousBufferCheck1;
    std::int64_t previousFrameInCheck1;
    std::int64_t previousFrameInCheck2;
    std::int64_t previousFrameInCheck3;
    std::uint64_t curSpeed; // speed x 1000
    std::uint64_t prevsTimeSeconds;
    std::uint64_t prevsTimeUseconds;
    std::int64_t prevFrameOut;
    std::uint64_t firstInPicArrivedTimeSeconds;
    std::uint64_t firstInPicArrivedTimeUseconds;
    bool startFlag;
    std::uint64_t averageEncMod;
    std::uint8_t prevEncMod;
};

// scs->enc_ctx, minimal carry: the speed-control fields.
struct RcEncCtxCarrier {
    std::int64_t scFrameIn;
    std::int64_t scFrameOut;
    std::int64_t scBuffer;
    std::int8_t encMode;
};

// speed_buffer_control (:153-:307): the three-gated ladder. The wall-clock
// reads (svt_av1_get_time) are threaded as the curs time parameters and
// the sc_buffer_mutex block is PARKED (both named deviations). pcs->enc_
// mode is written through pcsEncMode.
void speedBufferControl(RcSpeedCtx* ctx, RcEncCtxCarrier* encCtx, std::uint8_t* pcsEncMode,
                        std::uint64_t cursTimeSeconds, std::uint64_t cursTimeUseconds);

} // namespace l18_picmgmt
