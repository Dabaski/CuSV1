// l18_picmgmt - resource_coordination_process.c spans (RCCOORD).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/
// resource_coordination_process.c. The pure arithmetic is 1:1 over
// carriers; the mutex blocks (sc_buffer_mutex, total_number_of_shown_
// frames_mutex), the svt_av1_get_time wall-clock reads and the fifo
// posting inside the kernel driver are PARKED.
#pragma once

#include <cstdint>

#include "picmgmt.h" // AtomicVarU32, EbErrorType, PicBufferDesc, FrameScaleEvts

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

} // namespace l18_picmgmt
