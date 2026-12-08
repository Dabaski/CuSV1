// l11_resize - the resize.c superres/resize decision surface (A11, A11F).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/resize.c (the
// CONFIG_ENABLE_RESIZE=1 non-RTC build, EbConfigMacros.h:237-:239) and
// resize.h.
#pragma once

#include <cassert>
#include <cstdint>

namespace resize {

// The reference enums live in Source/API/EbSvtAv1Enc.h:105-:130 (outside the
// coverage denominator); values verbatim.
enum SuperresMode {
    SUPERRES_NONE = 0,     // :106
    SUPERRES_FIXED = 1,    // :107
    SUPERRES_RANDOM = 2,   // :108
    SUPERRES_QTHRESH = 3,  // :109
    SUPERRES_AUTO = 4,     // :110
};

enum SuperresAutoSearchType {
    SUPERRES_AUTO_ALL = 0,   // :116
    SUPERRES_AUTO_DUAL = 1,  // :117
    SUPERRES_AUTO_SOLO = 2,  // :118
};

enum ResizeMode {
    RESIZE_NONE = 0,          // :124
    RESIZE_FIXED = 1,         // :125
    RESIZE_RANDOM = 2,        // :126
    RESIZE_DYNAMIC = 3,       // :127
    RESIZE_RANDOM_ACCESS = 4, // :128
};

// SCALE_NUMERATOR (definitions.h:1430) and friends.
constexpr std::uint8_t kScaleNumerator = 8;
constexpr std::uint8_t kScaleDenominatorMax = 16;  // definitions.h:1435
constexpr std::uint8_t kScaleThreeQuater = 17;     // definitions.h:1436
constexpr std::uint32_t kNumSrScales = 8;          // definitions.h:1433

// superres_params_type (resize.h:34-38).
struct SuperresParams {
    std::uint16_t encodingWidth;
    std::uint16_t encodingHeight;
    std::uint8_t superresDenom;
};

// svt_aom_get_denom_idx (resize.c:1444-:1447).
std::uint8_t getDenomIdx(std::uint8_t scaleDenom);

// coded_to_superres_mi (resize.h:71-73).
std::int32_t codedToSuperresMi(std::int32_t miCol, std::int32_t denom);

// A11F R2a: the 1D forward DCT kernels and rounding helpers, duplicated from
// transforms.c / inv_transforms.{c,h} into l11 (l11 cannot link l3 - the
// SYM1 wb-trio precedent). Exposed for the tests; consumed by
// analyzeHorFreq.
void fdct4(const std::int32_t* input, std::int32_t* output, std::int8_t cosBit,
           const std::int8_t* stageRange);
void fdct16(const std::int32_t* input, std::int32_t* output, std::int8_t cosBit,
            const std::int8_t* stageRange);
std::int32_t roundShift(std::int64_t value, std::int32_t bit);
void roundShiftArray(std::int32_t* arr, std::int32_t size, std::int32_t bit);
// cospi_row: svt_aom_eb_av1_cospi_arr_data rows at cos_bit 12 (row 2) and 13
// (row 3), mechanically extracted (cospi_tables.inc); the cos_bit_min is 10
// (inv_transforms.h:243-:246).
const std::int32_t* cospiRow(std::int32_t bit);
std::int32_t halfBtf(std::int32_t w0, std::int32_t in0, std::int32_t w1, std::int32_t in1,
                     std::int32_t bit);

// A11F R2b: the TX_16X4 DCT_DCT specialization of av1_tranform_two_d_core_c
// (transforms.c:2398-:2469) configured by svt_aom_transform_config
// (:2494-:2510): no flips, shift {2,-1,0}, cos_bit_col 13 / cos_bit_row 12,
// rect_type 2 (the sqrt2 stage is dead). Consumed by analyzeHorFreq.
void fwdDct2d16x4(const std::int16_t* input, std::uint32_t inputStride, std::int32_t* output);

// A11F R2c: 1:1 port of analyze_hor_freq (resize.c:1165-:1210). The
// pcs->enhanced_pic wall is threaded as scalars (the AMVP1 pattern): in =
// pcs->enhanced_pic->y_buffer, yStride = ->y_stride. The transform call is
// svt_av1_fwd_txfm2d_16x4(src16, coeff, 16, H_DCT, EB_EIGHT_BIT)
// (resize.c:1186) - H_DCT = DCT_DCT, the specialization landed as
// fwdDct2d16x4. DECLARE_ALIGNED(64) stacks become plain arrays (named
// deviation - scalar paths, no alignment requirement).
void analyzeHorFreq(const std::uint8_t* in, std::int32_t width, std::int32_t height,
                    std::int32_t yStride, double* energy);

// A11F R3: the qindex/energy threshold family. The consumed
// pcs/scs/rc fields are threaded as scalars. FrameType values are
// definitions.h:1585-:1590; SvtAv1FrameUpdateType values are
// EbSvtAv1Enc.h:181-:190 (KF 0, LF 1, GF 2, ARF 3, OVERLAY 4,
// INTNL_OVERLAY 5, INTNL_ARF 6).
std::int32_t getFrameUpdateType(std::int32_t frameType, std::int32_t hierarchicalLevels,
                                std::int32_t temporalLayerIndex);
// get_energy_by_q2_thresh (resize.c:1218-:1234): framesToKey = rc->
// frames_to_key; other update types hit assert(0) (dead under NDEBUG) and
// return 0 - the reference's own fallthrough.
double getEnergyByQ2Thresh(std::int32_t framesToKey, std::int32_t frameUpdateType);
// av1_superres_in_recode_allowed (resize.c:1235-:1243).
std::int32_t superresInRecodeAllowed(std::uint8_t superresMode,
                                     std::uint8_t superresAutoSearchType);
// svt_aom_ac_quant_qtx at 8 bit (inv_transforms.c:3484-:3499, the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 build) over the mechanically extracted
// ac_qlookup row; convert_qindex_to_q's 8-bit branch is
// acQuantQtx(qindex, 0, 8) / 4.0 (rc_process.c:185-:189).
std::int16_t acQuantQtx(std::int32_t qindex, std::int32_t delta, std::int32_t bitDepth);
double convertQindexToQ(std::int32_t qindex, std::int32_t bitDepth);
// get_superres_denom_from_qindex_energy (resize.c:1246-:1259).
std::uint8_t getSuperresDenomFromQindexEnergy(std::int32_t qindex, const double* energy,
                                              double threshq, double threshp);

// A11F R4: the calc_superres_params family. The pcs walls are threaded as
// carriers: SuperresPcsCarrier holds the pcs.h:787/:1059-:1062 fields plus
// the frm_hdr gates and the enhanced-picture fields analyze_hor_freq
// consumes; SuperresCfgCarrier holds the EbSvtAv1Enc.h:659-:664
// static_config fields; SuperresOutCarrier is superres_params_type
// (resize.h:34-:38) plus the recode-loop outputs calc_superres_params
// writes into pcs.
struct SuperresPcsCarrier {
    std::int32_t frameType = 0;                 // frm_hdr.frame_type
    std::int32_t allowIntrabc = 0;              // frm_hdr.allow_intrabc
    std::int32_t allowScreenContentTools = 0;   // frm_hdr.allow_screen_content_tools
    std::int32_t hierarchicalLevels = 0;
    std::int32_t temporalLayerIndex = 0;
    std::uint8_t pictureQp = 0;                 // pcs->picture_qp (pcs.h:787)
    std::uint8_t superresDenomArray[9] = {0};   // pcs.h:1062 (NUM_SR_SCALES + 1)
    std::int32_t superresTotalRecodeLoop = 0;   // pcs.h:1061
    std::int32_t superresRecodeLoop = 0;        // pcs.h:1060
    // the enhanced_pic fields analyze_hor_freq consumes
    const std::uint8_t* enhancedY = nullptr;
    std::int32_t enhancedWidth = 0;
    std::int32_t enhancedHeight = 0;
    std::int32_t enhancedYStride = 0;
};

struct SuperresCfgCarrier {
    std::uint8_t superresMode = 0;
    std::uint8_t superresDenom = 0;
    std::uint8_t superresKfDenom = 0;
    std::uint8_t superresQthres = 0;
    std::uint8_t superresKfQthres = 0;
    std::uint8_t superresAutoSearchType = 0;
};

struct SuperresOutCarrier {
    std::uint16_t encodingWidth = 0;
    std::uint16_t encodingHeight = 0;
    std::uint8_t superresDenom = 0;
};

// quantizer_to_qindex (md_process.c:20-:23), mechanically extracted.
extern const std::uint8_t kQuantizerToQindex[64];

// lcg_rand16 (random.h:23-:31) - the reference's own static INLINE header
// copy, duplicated into l11.
std::uint32_t lcgRand16(std::uint32_t* state);

// frame_is_intra_only (entropy_coding.h:61-:63).
std::int32_t frameIsIntraOnly(std::int32_t frameType);

// get_superres_denom_for_qindex (resize.c:1283-:1322).
std::uint8_t getSuperresDenomForQindex(const SuperresPcsCarrier* pcs, const SuperresCfgCarrier* cfg,
                                       std::int32_t qindex, std::int32_t srKf, std::int32_t srArf);

// calc_superres_params (resize.c:1329-:1417). The static seed (34567,
// resize.c:1334) is threaded as an explicit caller-owned cell (named
// deviation); seed == nullptr falls back to a function-local static holding
// the reference's value (superres.cpp:532-535). The
// recode-loop counts and the denom array are written into the pcs carrier
// (the reference writes pcs->superres_total_recode_loop /
// superres_recode_loop / superres_denom_array).
void calcSuperresParams(SuperresPcsCarrier* pcs, const SuperresCfgCarrier& cfg,
                        SuperresOutCarrier* sprParams, std::uint32_t* seed);

// SR4a-1: dimension_is_ok (resize.c:1930-1932) - the innermost pure predicate
// of the validate_size_scales chain. Returns
// (resizedDim * SCALE_NUMERATOR >= origDim * denom / 2), integer
// left-to-right (multiply, then truncating divide). SCALE_NUMERATOR = 8
// (kScaleNumerator).
std::int32_t dimensionIsOk(std::int32_t origDim, std::int32_t resizedDim, std::int32_t denom);

// SR4a-2: dimensions_are_ok (resize.c:1936-1940) - the width-only check that
// consumes dimension_is_ok. oheight is ignored ("Only need to check the
// width, as scaling is horizontal only", resize.c:1937); returns
// dimensionIsOk(owidth, rsz.encodingWidth, rsz.superresDenom).
std::int32_t dimensionsAreOk(std::int32_t owidth, std::int32_t oheight, const SuperresParams& rsz);

// SR4a-3: the scaled-size helper seam. The reference calls
// calculate_scaled_size_helper (super_res.c:51-70) directly at resize.c:1967-
// 1968, :1974-1975 and :1988-1989; l11 cannot link l10_filters (the
// av1_core-only design at CMakeLists.txt:3), so validate_size_scales threads
// the helper as a function parameter - a NAMED signature deviation. The
// production caller (svt_aom_init_resize_picture, resize.c:2052) binds
// l10_filters::super_res::calculateScaledSizeHelper (landed on master 234bdfa);
// until then the seam is unwired (expected, coverage-only).
using ScaledSizeHelperFn = void (*)(std::uint16_t*, std::uint8_t);

// SR4a-3: validate_size_scales (resize.c:1944-1997). Verifies (and if needed
// coerces) the resize/superres scales so dimensions_are_ok holds. rsz is
// mutable (the reference writes encoding_width/encoding_height/
// superres_denom); resizeDenom is the out-scaled-size. dimensionsAreOk is a
// same-layer l11 call (SR4a-2) and is invoked directly; only the cross-layer
// calculate_scaled_size_helper crosses the seam.
std::int32_t validateSizeScales(ResizeMode resizeMode, SuperresMode superresMode,
                                std::int32_t owidth, std::int32_t oheight,
                                SuperresParams* rsz, std::uint8_t* resizeDenom,
                                ScaledSizeHelperFn calcScaledSize);

// SR4b: calculate_next_resize_scale (resize.c:1877-1926) - the next resize
// denominator for the frame. The scs/pcs walls are threaded as a flat carrier:
// the static_config resize triple (EbSvtAv1Enc.h:732 resize_mode, :738
// resize_denom, :744 resize_kf_denom), the resize_pending_params denom
// (rc_process.h:103-106), the frm_hdr frame type (KEY_FRAME = 0,
// definitions.h:1586) and the resize_evt triple (EbSvtAv1.h:262-266 -
// scale_denom/scale_kf_denom are uint32 there and narrow to uint8 on
// assignment). The reference's function-static seed (56789, resize.c:1879) is
// threaded as an explicit caller-owned cell (named deviation, the
// calcSuperresParams precedent); seed == nullptr falls back to a
// function-local static holding the reference's value (superres.cpp:532-535).
struct ResizeScaleCarrier {
    std::uint8_t resizeMode = 0;         // static_config.resize_mode
    std::uint8_t resizeKfDenom = 0;      // static_config.resize_kf_denom
    std::uint8_t resizeDenom = 0;        // static_config.resize_denom
    std::uint8_t pendingResizeDenom = 0; // resize_pending_params.resize_denom
    std::int32_t frameType = 0;          // frm_hdr.frame_type
    std::uint8_t scaleMode = 0;          // resize_evt.scale_mode
    std::uint32_t scaleDenom = 0;        // resize_evt.scale_denom (uint32)
    std::uint32_t scaleKfDenom = 0;      // resize_evt.scale_kf_denom (uint32)
};

std::uint8_t calculateNextResizeScale(const ResizeScaleCarrier& in, std::uint32_t* seed);

// SR6a: the caller-owned downscaled-reference slot arrays. The reference
// members are EbPictureBufferDesc*[NUM_SR_SCALES + 1][NUM_RESIZE_SCALES + 1]
// (reference_object.h:24 rec, :78-80 source trio; definitions.h:1433-1434:
// NUM_SR_SCALES 8, NUM_RESIZE_SCALES 9 - the resize index 9 is the 3/4
// dynamic scale, getDenomIdx(17) = 9). Opaque void* slots: the port reads
// slots and swaps pointers, never desc fields (the CALLER-PROVIDED
// contract, the l9 temporal_driver.h:421-429 precedent).
using ScaledRefSlots = void* (*)[10];

// SR6a: svt_aom_use_scaled_rec_refs_if_needed (resize.c:1822-1834) - the
// open-loop rec-ref width-match swap: when the ref and input widths differ
// (:1824), swap *ref_pic to the caller array slot
// [getDenomIdx(superresDenom)][getDenomIdx(resizeDenom)] (:1825-1830). The
// pcs/ppcs walls thread as the two denom scalars; the desc widths thread as
// uint16 scalars (the reference field is uint16_t, pic_buffer_desc.h:95).
// hbd_md is UNUSED in the reference (:1827) - threaded + (void). The NULL
// assert (:1829) ports as a plain assert; the trailing width assert (:1833)
// is dead under NDEBUG and cannot read the swapped desc's width through the
// opaque contract - omitted, named deviation.
void useScaledRecRefsIfNeeded(std::uint16_t refPicWidth, std::uint16_t inputPicWidth,
                              std::uint8_t superresDenom, std::uint8_t resizeDenom,
                              void** refPic, ScaledRefSlots downscaledReferencePicture,
                              std::uint8_t hbdMd);

// SR6a: svt_aom_use_scaled_source_refs_if_needed (resize.c:1841-1856) - the
// source (input) mirror: the same width-match gate (:1845), then the trio
// swap (full / quarter / sixteenth, :1851-1853) from the three caller-owned
// EbPaReferenceObject arrays. The NULL assert checks the padded slot only
// (:1849) - faithful. No hbd_md parameter (the reference has none here).
// The trailing width assert (:1855) is omitted, same named deviation.
void useScaledSourceRefsIfNeeded(std::uint16_t refPicWidth, std::uint16_t inputPicWidth,
                                 std::uint8_t superresDenom, std::uint8_t resizeDenom,
                                 void** refPic, void** quarterRefPic, void** sixteenthRefPic,
                                 ScaledRefSlots downscaledInputPaddedPicture,
                                 ScaledRefSlots downscaledQuarterDownsampledPicture,
                                 ScaledRefSlots downscaledSixteenthDownsampledPicture);

} // namespace resize
