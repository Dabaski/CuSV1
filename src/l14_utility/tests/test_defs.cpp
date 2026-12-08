// W20/A13 S1 - the definitions.h constants batch + the frame-type enum.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/definitions.h.
// Independent oracles: every value is the literal the reference carries at
// the cited line (grep-verified before writing). Coverage-only (W20/A13).
#include <doctest.h>
#include <defs.h>

using namespace l14_utility;

// definitions.h:53-54 - the HME search-area shape limits.
TEST_CASE("S1 HME search area constants") {
    CHECK(kEbHmeSearchAreaColumnMaxCount == 2);
    CHECK(kEbHmeSearchAreaRowMaxCount == 2);
}

// definitions.h:56-60 - the task-kind ids and the TPL group ceiling.
TEST_CASE("S1 task constants") {
    CHECK(kTaskPame == 0);
    CHECK(kTaskTfme == 1);
    CHECK(kTaskSuperresReMe == 3);
    CHECK(kTaskDgDetectorHme == 4);
    CHECK(kMaxTplGroupSize == 512);
}

// definitions.h:62-65 - the TPL extension alias, the lookahead advance,
// and the two minigop lookahead defaults.
TEST_CASE("S1 TPL/lookahead constants") {
    CHECK(kMaxTplExtGroupSize == 512);
    CHECK(outQAdvance(2, 4) == 3);
    CHECK(outQAdvance(3, 4) == 0);  // (h == size-1) wraps to 0
    CHECK(outQAdvance(0, 1) == 0);
    CHECK(kMinLadMg == 1);
    CHECK(kRcDefaultLadMg == 2);
}

// definitions.h:68-72 - the TPL cost scale, the tx weight ceiling, the
// TPL sliding window, the dep-count cleanup link cap, the tile count.
TEST_CASE("S1 TPL/RC/tile constants") {
    CHECK(kTplDepCostScaleLog2 == 4);
    CHECK(kMaxTxWeight == 500);
    CHECK(kMaxTplLaSw == 512);
    CHECK(kUpdatedLinks == 100);
    CHECK(kMaxTileCnts == 128);
}

// definitions.h:74-78 - the alt-ref QP threshold and the high-precision MV
// Q thresholds / reference percentage.
TEST_CASE("S1 alt-ref / high-precision MV constants") {
    CHECK(kAltRefQpThresh == 20);
    CHECK(kHighPrecisionMvQthresh0 == 128);
    CHECK(kHighPrecisionMvQthresh1 == 196);
    CHECK(kHighPrecisionRefPercTh == 50);
}

// definitions.h:84 - the downsampling sharpness factor.
TEST_CASE("S1 DS_SC_FACT") {
    CHECK(kDsScFact == 23);
}

// definitions.h:86-88 - the VQ (video quality) thresholds.
TEST_CASE("S1 VQ thresholds") {
    CHECK(kVqNoiseLvlTh == 15000);
    CHECK(kVqStabilityMeVarTh == 750);
    CHECK(kVqPicAvgVarianceTh == 1000);
}

// definitions.h:89-91 - the MV histogram geometry. MAX_MV_HIST_SIZE folds
// REF_LIST_MAX_DEPTH = 4 (EbSvtAv1Enc.h:35), so 2*4*2*2 = 32.
TEST_CASE("S1 MV histogram constants") {
    CHECK(kNumMvComponents == 2);
    CHECK(kNumMvHist == 2);
    CHECK(kMaxMvHistSize == 32);
}

// definitions.h:93 - the invalid luma sentinel.
TEST_CASE("S1 INVALID_LUMA") {
    CHECK(kInvalidLuma == 256);
}

// definitions.h:95 - the nearest/near MV candidate count.
TEST_CASE("S1 NEAREST_NEAR_MV_CNT") {
    CHECK(kNearestNearMvCnt == 4);
}

// definitions.h:1357-1386 - the frame-type enum, verbatim order. The
// derived counts are the reference's own arithmetic.
TEST_CASE("S1 frame-type enum") {
    CHECK(NONE_FRAME == -1);
    CHECK(INTRA_FRAME == 0);
    CHECK(LAST_FRAME == 1);
    CHECK(LAST2_FRAME == 2);
    CHECK(LAST3_FRAME == 3);
    CHECK(GOLDEN_FRAME == 4);
    CHECK(BWDREF_FRAME == 5);
    CHECK(ALTREF2_FRAME == 6);
    CHECK(ALTREF_FRAME == 7);
    CHECK(REF_FRAMES == 8);
    CHECK(EXTREF_FRAME == REF_FRAMES);
    CHECK(INTER_REFS_PER_FRAME == 7);   // ALTREF - LAST + 1
    CHECK(TOTAL_REFS_PER_FRAME == 8);   // ALTREF - INTRA + 1
    CHECK(FWD_REFS == 4);               // GOLDEN - LAST + 1
    CHECK(BWD_REFS == 3);               // ALTREF - BWDREF + 1
    CHECK(SINGLE_REFS == 7);            // FWD + BWD
}

// definitions.h:1388-1391 - the frame-count log2, the per-frame ref count,
// and the last-backward-frame id.
TEST_CASE("S1 frame-count constants") {
    CHECK(kRefFramesLog2 == 3);
    CHECK(kRefsPerFrame == 7);
    CHECK(kLastBwdFrame == 8);
}

// definitions.h:317-326 - the alt-ref frame ceiling, the padding value, the
// temporal-filter extension limits, the tx-block counts, the lookahead cap.
TEST_CASE("S1 alt-ref / TF / tx-block / lookahead constants") {
    CHECK(kAltrefMaxNframes == 33);
    CHECK(kPadValue == 160);  // 128 + 32
    CHECK(kTfMaxExtension == 6);
    CHECK(kTfMaxBaseRefPics == 7);
    CHECK(kTfMaxL1RefPics6l == 2);
    CHECK(kTfMaxL1RefPicsSub6l == 1);
    CHECK(kMaxTxbCount == 16);
    CHECK(kMaxTxbCountUv == 4);
    CHECK(kMaxLad == 120);
}

// definitions.h:729-731 - the MI widths of the three reference block sizes.
TEST_CASE("S1 MI_SIZE_W constants") {
    CHECK(kMiSizeW8x8 == 2);
    CHECK(kMiSizeW16x16 == 4);
    CHECK(kMiSizeW64x64 == 16);
}

// definitions.h:1208 - the intra-edge upsample ceiling.
TEST_CASE("S1 MAX_UPSAMPLE_SZ") {
    CHECK(kMaxUpsampleSz == 16);
}

// definitions.h:1440-1453 - the CDEF strength count, the undispatched queue
// size (REF_FRAMES = 8), the frame-id lengths, the primary-ref bits/none,
// and the temporal-layer ceiling.
TEST_CASE("S1 CDEF/undisp/frame-id/primary-ref/temporal constants") {
    CHECK(kCdefMaxStrengths == 16);
    CHECK(kUndispQueueSize == 8);  // REF_FRAMES
    CHECK(kFrameIdLength == 15);
    CHECK(kDeltaFrameIdLength == 14);
    CHECK(kPrimaryRefBits == 3);
    CHECK(kPrimaryRefNone == 7);
    CHECK(kMaxNumTemporalLayers == 8);
}

// definitions.h:1641-1653 - the quantizer-index range and the QP/loop-filter
// /SIMD ceilings.
TEST_CASE("S1 quantizer/QP/loop-filter constants") {
    CHECK(kMinQ == 0);
    CHECK(kMaxQ == 255);
    CHECK(kQindexRange == 256);  // MAXQ - MINQ + 1
    CHECK(kQindexBits == 8);
    CHECK(kMinQpValue == 0);
    CHECK(kMaxQpValue == 63);
    CHECK(kLambdaWeightNeutral == 128);
    CHECK(kQmLevelBits == 4);
    CHECK(kNumQmLevels == 16);  // 1 << 4
    CHECK(kMaxLoopFilter == 63);
    CHECK(kSimdWidth == 16);
}

// definitions.h:1674 - the segmentation ceiling.
TEST_CASE("S1 MAX_SEGMENTS") {
    CHECK(kMaxSegments == 8);
}

// definitions.h:1689-1690 - the CDEF primary/secondary strength counts.
TEST_CASE("S1 CDEF strength counts") {
    CHECK(kCdefPriStrengths == 16);
    CHECK(kCdefSecStrengths == 4);
}

// definitions.h:2017-2019 - the 64-block size, the min block log2, the min
// block size.
TEST_CASE("S1 block-size encoding constants") {
    CHECK(kBlockSize64 == 64);
    CHECK(kLogMinBlockSize == 3);
    CHECK(kMinBlockSize == 8);  // 1 << 3
}

// definitions.h:2022-2027 - the super-resolution and reference-scaling
// denominator bounds.
TEST_CASE("S1 superres/resize denominator constants") {
    CHECK(kMinSuperresDenom == 8);
    CHECK(kMaxSuperresDenom == 16);
    CHECK(kMinResizeDenom == 8);
    CHECK(kMaxResizeDenom == 16);
}

// definitions.h:2032-2034 - the ref-pic-list count, the ref index ceiling,
// the elapsed-Idr count.
TEST_CASE("S1 ref-pic-list / ref-idx / Idr constants") {
    CHECK(kMaxNumOfRefPicList == 2);
    CHECK(kMaxRefIdx == 4);
    CHECK(kMaxElapsedIdrCount == 1024);
}

// definitions.h:2039-2040 - the higher-than-class-1 region split.
TEST_CASE("S1 HIGHER_THAN_CLASS_1 region split") {
    CHECK(kHigherThanClass1RegionSplitPerWidth == 4);
    CHECK(kHigherThanClass1RegionSplitPerHeight == 4);
}

// definitions.h:1828 - the bitstream buffer sizing: pixels * 3 / 2 * 2.
TEST_CASE("S1 BITSTREAM_BUFFER_SIZE") {
    CHECK(bitstreamBufferSize(100) == 300);   // 100*3/2*2
    CHECK(bitstreamBufferSize(2) == 6);
    CHECK(bitstreamBufferSize(0) == 0);
}