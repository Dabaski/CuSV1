// W20/A13 S1 - the definitions.h constants batch + the frame-type enum.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/definitions.h. Every value
// is the literal the reference carries at the cited line (grep-verified).
// Coverage-only (W20/A13): nothing here wires into the emission path.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mathutil.h>  // MAX_PLANES (Plane enum, definitions.h:683, landed D1c)

namespace l14_utility {

// definitions.h:53-54 - HME search-area shape limits.
constexpr int kEbHmeSearchAreaColumnMaxCount = 2;
constexpr int kEbHmeSearchAreaRowMaxCount = 2;

// definitions.h:56-60 - task-kind ids + the TPL group ceiling.
constexpr int kTaskPame = 0;
constexpr int kTaskTfme = 1;
constexpr int kTaskSuperresReMe = 3;
constexpr int kTaskDgDetectorHme = 4;
constexpr int kMaxTplGroupSize = 512;

// definitions.h:62 - MAX_TPL_EXT_GROUP_SIZE aliases MAX_TPL_GROUP_SIZE.
constexpr int kMaxTplExtGroupSize = kMaxTplGroupSize;

// definitions.h:63 - OUT_Q_ADVANCE(h, size) = ((h)==(size)-1) ? 0 : (h)+1.
constexpr int outQAdvance(int h, int size) {
    return (h == size - 1) ? 0 : h + 1;
}

// definitions.h:64-65 - the two minigop lookahead defaults.
constexpr int kMinLadMg = 1;
constexpr int kRcDefaultLadMg = 2;

// definitions.h:68-72 - TPL cost scale, tx weight ceiling, TPL sliding
// window (aliases MAX_TPL_GROUP_SIZE), dep-count cleanup link cap, tile count.
constexpr int kTplDepCostScaleLog2 = 4;
constexpr int kMaxTxWeight = 500;
constexpr int kMaxTplLaSw = kMaxTplGroupSize;
constexpr int kUpdatedLinks = 100;
constexpr int kMaxTileCnts = 128;

// definitions.h:74-78 - alt-ref QP threshold + high-precision MV thresholds.
constexpr int kAltRefQpThresh = 20;
constexpr int kHighPrecisionMvQthresh0 = 128;
constexpr int kHighPrecisionMvQthresh1 = 196;
constexpr int kHighPrecisionRefPercTh = 50;

// definitions.h:84 - the downsampling sharpness factor.
constexpr int kDsScFact = 23;

// definitions.h:86-88 - the VQ thresholds.
constexpr int kVqNoiseLvlTh = 15000;
constexpr int kVqStabilityMeVarTh = 750;
constexpr int kVqPicAvgVarianceTh = 1000;

// definitions.h:89-91 - MV histogram geometry. MAX_MV_HIST_SIZE folds
// REF_LIST_MAX_DEPTH = 4 (EbSvtAv1Enc.h:35): 2*4*2*2 = 32.
constexpr int kNumMvComponents = 2;
constexpr int kNumMvHist = 2;
constexpr int kMaxMvHistSize = 2 * 4 * kNumMvComponents * kNumMvHist;

// definitions.h:93 - the invalid luma sentinel.
constexpr int kInvalidLuma = 256;

// definitions.h:95 - the nearest/near MV candidate count.
constexpr int kNearestNearMvCnt = 4;

// definitions.h:1357-1386 - the frame-type enum, verbatim order. The derived
// counts are the reference's own arithmetic.
enum FrameType {
    NONE_FRAME = -1,
    INTRA_FRAME,
    LAST_FRAME,
    LAST2_FRAME,
    LAST3_FRAME,
    GOLDEN_FRAME,
    BWDREF_FRAME,
    ALTREF2_FRAME,
    ALTREF_FRAME,
    REF_FRAMES,
    EXTREF_FRAME = REF_FRAMES,
    INTER_REFS_PER_FRAME = ALTREF_FRAME - LAST_FRAME + 1,
    TOTAL_REFS_PER_FRAME = ALTREF_FRAME - INTRA_FRAME + 1,
    FWD_REFS = GOLDEN_FRAME - LAST_FRAME + 1,
    BWD_REFS = ALTREF_FRAME - BWDREF_FRAME + 1,
    SINGLE_REFS = FWD_REFS + BWD_REFS,
};

// definitions.h:1388-1391 - the frame-count log2, the per-frame ref count,
// the last-backward-frame id.
constexpr int kRefFramesLog2 = 3;
constexpr int kRefsPerFrame = 7;
constexpr int kLastBwdFrame = 8;

// definitions.h:1888-1894 - the full PredDirection enum. FINDING: l16
// md_inject.h:72 carries only BI_PRED as the carrier constant BI_PRED_MD = 2;
// the other four members are NOT landed (grep-verified 0 hits for
// UNI_PRED_LIST_0). The BI_PRED value duplicates the l16 carrier with
// citation (the AMVP1/SYM1 precedent).
enum PredDirection {
    UNI_PRED_LIST_0 = 0,
    UNI_PRED_LIST_1 = 1,
    BI_PRED = 2,
    EB_PREDDIRECTION_TOTAL = 3,
    INVALID_PRED_DIRECTION = 0xFF,
};

// definitions.h:2166-2171 - the intrabc motion-direction enum. Grep-verified
// 0 hits for IntrabcMotionDirection / IBC_MOTION_ABOVE before this slice.
enum IntrabcMotionDirection {
    IBC_MOTION_ABOVE,
    IBC_MOTION_LEFT,
    IBC_MOTION_DIRECTIONS,
};

// definitions.h:317-326 - alt-ref ceiling, padding value, temporal-filter
// extension limits, tx-block counts, lookahead cap.
constexpr int kAltrefMaxNframes = 33;
constexpr int kPadValue = 160;  // 128 + 32
constexpr int kTfMaxExtension = 6;
constexpr int kTfMaxBaseRefPics = 7;
constexpr int kTfMaxL1RefPics6l = 2;
constexpr int kTfMaxL1RefPicsSub6l = 1;
constexpr int kMaxTxbCount = 16;
constexpr int kMaxTxbCountUv = 4;
constexpr int kMaxLad = 120;

// definitions.h:729-731 - the MI widths of the three reference block sizes.
constexpr int kMiSizeW8x8 = 2;
constexpr int kMiSizeW16x16 = 4;
constexpr int kMiSizeW64x64 = 16;

// definitions.h:1208 - the intra-edge upsample ceiling.
constexpr int kMaxUpsampleSz = 16;

// definitions.h:1440-1453 - CDEF strength count, undispatched queue size
// (REF_FRAMES = 8), frame-id lengths, primary-ref bits/none, temporal layers.
constexpr int kCdefMaxStrengths = 16;
constexpr int kUndispQueueSize = REF_FRAMES;
constexpr int kFrameIdLength = 15;
constexpr int kDeltaFrameIdLength = 14;
constexpr int kPrimaryRefBits = 3;
constexpr int kPrimaryRefNone = 7;
constexpr int kMaxNumTemporalLayers = 8;

// definitions.h:1641-1653 - the quantizer-index range and the QP/loop-filter/
// SIMD ceilings.
constexpr int kMinQ = 0;
constexpr int kMaxQ = 255;
constexpr int kQindexRange = kMaxQ - kMinQ + 1;
constexpr int kQindexBits = 8;
constexpr int kMinQpValue = 0;
constexpr int kMaxQpValue = 63;
constexpr int kLambdaWeightNeutral = 128;
constexpr int kQmLevelBits = 4;
constexpr int kNumQmLevels = 1 << kQmLevelBits;
constexpr int kMaxLoopFilter = 63;
constexpr int kSimdWidth = 16;

// definitions.h:1674 - the segmentation ceiling.
constexpr int kMaxSegments = 8;

// definitions.h:1689-1690 - the CDEF primary/secondary strength counts.
constexpr int kCdefPriStrengths = 16;
constexpr int kCdefSecStrengths = 4;

// definitions.h:2017-2019 - the 64-block size, the min block log2, the min
// block size.
constexpr int kBlockSize64 = 64;
constexpr int kLogMinBlockSize = 3;
constexpr int kMinBlockSize = 1 << kLogMinBlockSize;

// definitions.h:2022-2027 - the super-resolution and reference-scaling
// denominator bounds.
constexpr int kMinSuperresDenom = 8;
constexpr int kMaxSuperresDenom = 16;
constexpr int kMinResizeDenom = 8;
constexpr int kMaxResizeDenom = 16;

// definitions.h:2032-2034 - the ref-pic-list count, the ref index ceiling,
// the elapsed-Idr count.
constexpr int kMaxNumOfRefPicList = 2;
constexpr int kMaxRefIdx = 4;
constexpr int kMaxElapsedIdrCount = 1024;

// definitions.h:2039-2040 - the higher-than-class-1 region split.
constexpr int kHigherThanClass1RegionSplitPerWidth = 4;
constexpr int kHigherThanClass1RegionSplitPerHeight = 4;

// definitions.h:1828 - BITSTREAM_BUFFER_SIZE(pixels) = ((pixels)*3/2*2),
// integer arithmetic left-to-right.
constexpr int bitstreamBufferSize(int pixels) {
    return pixels * 3 / 2 * 2;
}

// definitions.h:389 - MAX_MODE_LF_DELTAS. Grep-verified not landed in l14 (it
// lives in l10 deblock_driver.h:47, which l14 cannot link); carried here with
// citation for the LoopFilter family below.
constexpr int kMaxModeLfDeltas = 2;

// ---------------------------------------------------------------------------
// definitions.h data-carrier structs (W20/A13 S3). Plain-struct ports follow
// the l14 CodedBlockStats/MiniGopStats precedent (utility.h:142-162).
// ---------------------------------------------------------------------------

// definitions.h:97-105 - the seven VQ sharpness control fields, in order.
struct SharpnessCtrls {
    uint8_t scene_transition;
    uint8_t tf;
    uint8_t unipred_bias;
    uint8_t ifs;
    uint8_t cdef;
    uint8_t restoration;
    uint8_t rdoq;
};

// definitions.h:107-109 - VqCtrls wraps a single SharpnessCtrls.
struct VqCtrls {
    SharpnessCtrls sharpness_ctrls;
};

// definitions.h:1655-1672 - the LoopFilter deblock carrier. REF_FRAMES = 8
// (FrameType, definitions.h:1367), MAX_MODE_LF_DELTAS = 2 (above).
struct LoopFilter {
    int32_t filter_level[2];
    int32_t filter_level_u;
    int32_t filter_level_v;
    int32_t sharpness_level;
    uint8_t mode_ref_delta_enabled;
    uint8_t mode_ref_delta_update;
    int8_t ref_deltas[REF_FRAMES];
    int8_t mode_deltas[kMaxModeLfDeltas];
    int32_t combine_vert_horz_lf;
};

// definitions.h:1678-1682 - the SIMD-aligned LoopFilterThresh. The three
// 16-byte arrays are DECLARE_ALIGNED(SIMD_WIDTH=16) in the reference.
struct LoopFilterThresh {
    alignas(kSimdWidth) uint8_t mblim[kSimdWidth];
    alignas(kSimdWidth) uint8_t lim[kSimdWidth];
    alignas(kSimdWidth) uint8_t hev_thr[kSimdWidth];
};

// definitions.h:1684-1687 - LoopFilterInfoN. Extents: lfthr[MAX_LOOP_FILTER+1
// = 64], lvl[MAX_PLANES=3][MAX_SEGMENTS=8][2][REF_FRAMES=8][MAX_MODE_LF_DELTAS
// = 2]. MAX_PLANES from the Plane enum (mathutil.h, definitions.h:683).
struct LoopFilterInfoN {
    LoopFilterThresh lfthr[kMaxLoopFilter + 1];
    uint8_t lvl[MAX_PLANES][kMaxSegments][2][REF_FRAMES][kMaxModeLfDeltas];
};

// definitions.h:2155-2161 - the StatStruct statistics carrier.
struct StatStruct {
    uint64_t poc;
    uint64_t total_num_bits;
    uint8_t qindex;
    uint8_t worst_qindex;
    uint8_t temporal_layer_index;
};

// definitions.h:2066-2153 - the full 85-enumerator raster-scan index domain
// (2Nx2N partitions: one 64x64, four 32x32, sixteen 16x16, sixty-four 8x8 =
// 85 entries, 0..84). The port consumes the positions as literal indices
// with citations (the 85-entry variance row at l9 analysis.h:1130
// kSbVarRowEntries; the 64x64 read at l9 analysis.cpp:1777; the ME sad
// fills at l5 me_drivers.cpp:856); the named domain lands here verbatim so
// the surface is complete (W20/A13 S5). Reference consumers:
// motion_estimation.c:2862-2875 and pic_analysis_process.c:611.
enum RasterScanCuIndex {
    // 2Nx2N [85 partitions]
    RASTER_SCAN_CU_INDEX_64x64    = 0,
    RASTER_SCAN_CU_INDEX_32x32_0  = 1,
    RASTER_SCAN_CU_INDEX_32x32_1  = 2,
    RASTER_SCAN_CU_INDEX_32x32_2  = 3,
    RASTER_SCAN_CU_INDEX_32x32_3  = 4,
    RASTER_SCAN_CU_INDEX_16x16_0  = 5,
    RASTER_SCAN_CU_INDEX_16x16_1  = 6,
    RASTER_SCAN_CU_INDEX_16x16_2  = 7,
    RASTER_SCAN_CU_INDEX_16x16_3  = 8,
    RASTER_SCAN_CU_INDEX_16x16_4  = 9,
    RASTER_SCAN_CU_INDEX_16x16_5  = 10,
    RASTER_SCAN_CU_INDEX_16x16_6  = 11,
    RASTER_SCAN_CU_INDEX_16x16_7  = 12,
    RASTER_SCAN_CU_INDEX_16x16_8  = 13,
    RASTER_SCAN_CU_INDEX_16x16_9  = 14,
    RASTER_SCAN_CU_INDEX_16x16_10 = 15,
    RASTER_SCAN_CU_INDEX_16x16_11 = 16,
    RASTER_SCAN_CU_INDEX_16x16_12 = 17,
    RASTER_SCAN_CU_INDEX_16x16_13 = 18,
    RASTER_SCAN_CU_INDEX_16x16_14 = 19,
    RASTER_SCAN_CU_INDEX_16x16_15 = 20,
    RASTER_SCAN_CU_INDEX_8x8_0    = 21,
    RASTER_SCAN_CU_INDEX_8x8_1    = 22,
    RASTER_SCAN_CU_INDEX_8x8_2    = 23,
    RASTER_SCAN_CU_INDEX_8x8_3    = 24,
    RASTER_SCAN_CU_INDEX_8x8_4    = 25,
    RASTER_SCAN_CU_INDEX_8x8_5    = 26,
    RASTER_SCAN_CU_INDEX_8x8_6    = 27,
    RASTER_SCAN_CU_INDEX_8x8_7    = 28,
    RASTER_SCAN_CU_INDEX_8x8_8    = 29,
    RASTER_SCAN_CU_INDEX_8x8_9    = 30,
    RASTER_SCAN_CU_INDEX_8x8_10   = 31,
    RASTER_SCAN_CU_INDEX_8x8_11   = 32,
    RASTER_SCAN_CU_INDEX_8x8_12   = 33,
    RASTER_SCAN_CU_INDEX_8x8_13   = 34,
    RASTER_SCAN_CU_INDEX_8x8_14   = 35,
    RASTER_SCAN_CU_INDEX_8x8_15   = 36,
    RASTER_SCAN_CU_INDEX_8x8_16   = 37,
    RASTER_SCAN_CU_INDEX_8x8_17   = 38,
    RASTER_SCAN_CU_INDEX_8x8_18   = 39,
    RASTER_SCAN_CU_INDEX_8x8_19   = 40,
    RASTER_SCAN_CU_INDEX_8x8_20   = 41,
    RASTER_SCAN_CU_INDEX_8x8_21   = 42,
    RASTER_SCAN_CU_INDEX_8x8_22   = 43,
    RASTER_SCAN_CU_INDEX_8x8_23   = 44,
    RASTER_SCAN_CU_INDEX_8x8_24   = 45,
    RASTER_SCAN_CU_INDEX_8x8_25   = 46,
    RASTER_SCAN_CU_INDEX_8x8_26   = 47,
    RASTER_SCAN_CU_INDEX_8x8_27   = 48,
    RASTER_SCAN_CU_INDEX_8x8_28   = 49,
    RASTER_SCAN_CU_INDEX_8x8_29   = 50,
    RASTER_SCAN_CU_INDEX_8x8_30   = 51,
    RASTER_SCAN_CU_INDEX_8x8_31   = 52,
    RASTER_SCAN_CU_INDEX_8x8_32   = 53,
    RASTER_SCAN_CU_INDEX_8x8_33   = 54,
    RASTER_SCAN_CU_INDEX_8x8_34   = 55,
    RASTER_SCAN_CU_INDEX_8x8_35   = 56,
    RASTER_SCAN_CU_INDEX_8x8_36   = 57,
    RASTER_SCAN_CU_INDEX_8x8_37   = 58,
    RASTER_SCAN_CU_INDEX_8x8_38   = 59,
    RASTER_SCAN_CU_INDEX_8x8_39   = 60,
    RASTER_SCAN_CU_INDEX_8x8_40   = 61,
    RASTER_SCAN_CU_INDEX_8x8_41   = 62,
    RASTER_SCAN_CU_INDEX_8x8_42   = 63,
    RASTER_SCAN_CU_INDEX_8x8_43   = 64,
    RASTER_SCAN_CU_INDEX_8x8_44   = 65,
    RASTER_SCAN_CU_INDEX_8x8_45   = 66,
    RASTER_SCAN_CU_INDEX_8x8_46   = 67,
    RASTER_SCAN_CU_INDEX_8x8_47   = 68,
    RASTER_SCAN_CU_INDEX_8x8_48   = 69,
    RASTER_SCAN_CU_INDEX_8x8_49   = 70,
    RASTER_SCAN_CU_INDEX_8x8_50   = 71,
    RASTER_SCAN_CU_INDEX_8x8_51   = 72,
    RASTER_SCAN_CU_INDEX_8x8_52   = 73,
    RASTER_SCAN_CU_INDEX_8x8_53   = 74,
    RASTER_SCAN_CU_INDEX_8x8_54   = 75,
    RASTER_SCAN_CU_INDEX_8x8_55   = 76,
    RASTER_SCAN_CU_INDEX_8x8_56   = 77,
    RASTER_SCAN_CU_INDEX_8x8_57   = 78,
    RASTER_SCAN_CU_INDEX_8x8_58   = 79,
    RASTER_SCAN_CU_INDEX_8x8_59   = 80,
    RASTER_SCAN_CU_INDEX_8x8_60   = 81,
    RASTER_SCAN_CU_INDEX_8x8_61   = 82,
    RASTER_SCAN_CU_INDEX_8x8_62   = 83,
    RASTER_SCAN_CU_INDEX_8x8_63   = 84
};

// definitions.h:1354 - typedef uint8_t TXFM_CONTEXT (the txfm-partition
// context element type; the port carries the context count as l18
// cdfavg.h:65 TXFM_PARTITION_CONTEXTS and the arrays as plain uint8/int).
using TxfmContext = uint8_t;

}  // namespace l14_utility