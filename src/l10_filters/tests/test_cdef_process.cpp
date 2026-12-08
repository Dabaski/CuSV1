#include <doctest.h>
#include <cstdint>

#include <cdef_driver.h>
// W23/A8 Slice C: the cdef_process.c kernel surface -
// svt_aom_cdef_kernel_iter (:671-:800), svt_aom_cdef_kernel (:802-:811)
// and the CdefContext ctor/dctor (:224-:262). Coverage-only (W23/A8):
// nothing wires into the emission path.
//
// The FIFO/mutex machinery (EB_GET_FULL_OBJECT / svt_block_on_mutex /
// svt_get_empty_object / svt_post_full_object / svt_release_object) stays
// parked per the restKernelIter precedent (cdef_driver.cpp:985-:1104);
// the tot_seg_searched_cdef counter + the completion block are the
// kernel's real structure. The parked EB_GET_FULL_OBJECT shutdown
// detection threads as the inputFifoShutdown flag (named deviation).
// svt_sb_compute_cdef_list stays PARKED (named, cdef.h:268, mi_grid
// coupled) per the lead ruling - it is already a seam (ComputeCdefListFn,
// cdef_driver.h:228) inside the landed cdef_seg_search.
//
// The three core cdef operations (cdef_seg_search / finish_cdef_search /
// svt_av1_cdef_frame) are threaded as callbacks with their landed carrier
// signatures (the ComputeCdefListFn seam pattern) so the kernel-iter tests
// count the dispatch without re-executing the heavy search; the landed
// functions themselves are exercised directly in test_cdef_driver.cpp.

namespace {

using l10_filters::cdef_driver::CdefKernelWalls;
using l10_filters::cdef_driver::CdefPic;
using l10_filters::cdef_driver::CdefSegCtx;

// counting stand-in for cdef_seg_search (cdef_process.c:292-:666): records
// the call + the segment index it was handed.
int g_segSearchCalls = 0;
std::uint32_t g_lastSegmentIndex = 0;

void testSegSearch(CdefSegCtx& ctx, std::uint32_t segmentIndex) {
    (void)ctx;
    g_segSearchCalls++;
    g_lastSegmentIndex = segmentIndex;
}

// counting stand-ins for finish_cdef_search (cdef_process.c:600-:668) and
// svt_av1_cdef_frame (enc_cdef.c): the completion block dispatches them via
// their landed carrier signatures.
int g_finishSearchCalls = 0;
int g_cdefFrameCalls = 0;

void testFinishSearch(l10_filters::cdef_driver::CdefFinishCtx& ctx) {
    (void)ctx;
    g_finishSearchCalls++;
}

void testCdefFrame(l10_filters::cdef_driver::CdefFrameCtx& ctx) {
    (void)ctx;
    g_cdefFrameCalls++;
}

// counting stand-ins for the completion-block restoration-prep + superres
// callees (cdef_process.c:734, :736, :742), threaded with the opaque
// pointer signatures the RestKernelWalls convention uses.
int g_saveBoundaryLinesCalls = 0;
int g_setUnscaledInput16bitCalls = 0;
int g_superresUpscaleFrameCalls = 0;
// opaque stand-in addresses for the reference's cm / frame_to_show / pcs / scs
int g_dummyFrameToShow = 0;
int g_dummyCm = 0;
int g_dummyPcsCtx = 0;
int g_dummyScsCtx = 0;

void testSaveBoundaryLines(void* frameToShow, void* cm, int flags) {
    (void)frameToShow;
    (void)cm;
    (void)flags;
    g_saveBoundaryLinesCalls++;
}

void testSetUnscaledInput16bit(void* pcsCtx) {
    (void)pcsCtx;
    g_setUnscaledInput16bitCalls++;
}

void testSuperresUpscaleFrame(void* cm, void* pcsCtx, void* scsCtx) {
    (void)cm;
    (void)pcsCtx;
    (void)scsCtx;
    g_superresUpscaleFrameCalls++;
}

// counting stand-ins for the resize-pass callees (cdef_process.c:746, :758,
// :759), threaded with the carrier signatures.
int g_getReconPicCalls = 0;
int g_downscaledCtorCalls = 0;
int g_resizeFrameCalls = 0;
CdefPic g_reconPic{};
CdefPic g_scaledInputPic{};
std::uint32_t g_lastResizeMask = 0;
std::int32_t g_lastIs2bcompress = 0;

void testGetReconPic(void* pcsCtx, bool is16bit, CdefPic** reconOut) {
    (void)pcsCtx;
    (void)is16bit;
    *reconOut = &g_reconPic;
    g_getReconPicCalls++;
}

void testDownscaledCtor(CdefPic** scaledInputPicOut, const CdefPic& inputPic, std::int32_t width,
                        std::int32_t height) {
    (void)inputPic;
    (void)width;
    (void)height;
    *scaledInputPicOut = &g_scaledInputPic;
    g_downscaledCtorCalls++;
}

void testResizeFrame(const CdefPic& input, const CdefPic& scaled, std::int32_t encoderBitDepth,
                     std::int32_t numPlanes, std::int32_t subsamplingX, std::int32_t subsamplingY, bool packedFlag,
                     std::uint32_t bufferMask, std::int32_t is2bcompress) {
    (void)input;
    (void)scaled;
    (void)encoderBitDepth;
    (void)numPlanes;
    (void)subsamplingX;
    (void)subsamplingY;
    (void)packedFlag;
    g_lastResizeMask = bufferMask;
    g_lastIs2bcompress = is2bcompress;
    g_resizeFrameCalls++;
}

// counting stand-in for the rest-segment post loop (cdef_process.c:783-:792):
// the FIFO handoff (svt_get_empty_object / svt_post_full_object + the
// pcs_wrapper copy) stays parked per the restKernelIter precedent; the loop's
// real structure is the 0..total-1 walk with the segment index threaded.
int g_restSegmentPostCalls = 0;
std::uint32_t g_lastRestSegmentIndex = 0;

void testRestSegmentPost(void* pcsCtx, std::uint32_t segmentIndex) {
    (void)pcsCtx;
    g_lastRestSegmentIndex = segmentIndex;
    g_restSegmentPostCalls++;
}

// stateful stand-in for the kernel-thread wrapper (cdef_process.c:802-:811):
// returns EB_ErrorNone until the sentinel call count, then
// EB_NoErrorFifoShutdown.
int g_loopIterCalls = 0;
std::int32_t g_loopSentinelOnCall = 3;

l10_filters::cdef_driver::EbErrorType testLoopIter(l10_filters::cdef_driver::CdefKernelWalls& walls) {
    (void)walls;
    g_loopIterCalls++;
    return g_loopIterCalls < g_loopSentinelOnCall ? l10_filters::cdef_driver::EB_ErrorNone
                                                  : l10_filters::cdef_driver::EB_NoErrorFifoShutdown;
}

// counting stand-ins for the context aligned-alloc/free walls
// (cdef_process.c:253-:259, :227-:233)
int g_ctxAllocCalls = 0;
int g_ctxFreeCalls = 0;
std::int32_t g_firstAllocSize = 0;
int g_staticScratchBuf = 0;

void* testCtxAlloc(std::int32_t size) {
    if (g_ctxAllocCalls == 0) {
        g_firstAllocSize = size;
    }
    g_ctxAllocCalls++;
    return &g_staticScratchBuf;
}

void testCtxFree(void* ptr) {
    (void)ptr;
    g_ctxFreeCalls++;
}

}  // namespace

TEST_CASE("cdefKernelIter: the parked EB_GET_FULL_OBJECT shutdown flag short-circuits before any segment work") {
    CdefKernelWalls w{};
    w.inputFifoShutdown = true;
    // the early return must precede the seg-search call, so a null
    // segCtx / null callbacks are never dereferenced on this path
    CHECK(l10_filters::cdef_driver::cdefKernelIter(w) == l10_filters::cdef_driver::EB_NoErrorFifoShutdown);
}

TEST_CASE("cdefKernelIter: the segment search runs iff both cdef_level gates pass and neither ctrl gate is set") {
    g_segSearchCalls = 0;
    g_lastSegmentIndex = 0;

    // the pass case: both cdef_level gates set, neither ctrl gate set
    {
        CdefKernelWalls w{};
        w.useReferenceCdefFs = false;
        w.useQpStrength = false;
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        w.segmentIndex = 3;
        CdefSegCtx segCtx{};
        w.segCtx = &segCtx;
        w.segSearch = +testSegSearch;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_segSearchCalls == 1);
        CHECK(g_lastSegmentIndex == 3);
    }

    // each of the four gate conditions blocks the search on its own
    const int blockers[4][2] = {{1, 0}, {0, 1}, {0, 0}, {0, 0}};  // useRef, useQp
    for (int b = 0; b < 2; ++b) {
        g_segSearchCalls = 0;
        CdefKernelWalls w{};
        w.useReferenceCdefFs = blockers[b][0] != 0;
        w.useQpStrength = blockers[b][1] != 0;
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        CdefSegCtx segCtx{};
        w.segCtx = &segCtx;
        w.segSearch = +testSegSearch;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_segSearchCalls == 0);
    }
    // a zero cdef_level on either side blocks the search
    for (int side = 0; side < 2; ++side) {
        g_segSearchCalls = 0;
        CdefKernelWalls w{};
        w.useReferenceCdefFs = false;
        w.useQpStrength = false;
        w.seqCdefLevel = side == 0 ? 0 : 1;
        w.ppcCdefLevel = side == 0 ? 1 : 0;
        CdefSegCtx segCtx{};
        w.segCtx = &segCtx;
        w.segSearch = +testSegSearch;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_segSearchCalls == 0);
    }
}

TEST_CASE("cdefKernelIter: the segment counter increments by one on each iteration") {
    CdefKernelWalls w{};
    w.seqCdefLevel = 0;  // gate the seg search off to isolate the counter
    w.totSegSearchedCdef = 5;
    l10_filters::cdef_driver::cdefKernelIter(w);
    CHECK(w.totSegSearchedCdef == 6);
}

TEST_CASE("cdefKernelIter: the CDEF-disabled completion path resets cdef params and clears cdef_dist_dev") {
    CdefKernelWalls w{};
    w.seqCdefLevel = 0;  // the CDEF-disabled completion path (:719-:723)
    w.ppcCdefLevel = 0;
    w.totSegSearchedCdef = 9;
    w.cdefSegmentsTotalCount = 10;  // this iteration completes the search
    w.cdefDistDev = 42;  // a stale value the completion must overwrite
    w.cdefBits = 7;
    w.cdefYStrength0 = 3;
    w.cdefUvStrength0 = 2;
    w.nbCdefStrengths = 5;
    l10_filters::cdef_driver::cdefKernelIter(w);
    CHECK(w.totSegSearchedCdef == 10);
    CHECK(w.cdefBits == 0);
    CHECK(w.cdefYStrength0 == 0);
    CHECK(w.cdefUvStrength0 == 0);
    CHECK(w.nbCdefStrengths == 1);
    // the :726-:729 gate clears the -1 seed once the params are back to default
    CHECK(w.cdefDistDev == 0);
}

TEST_CASE("cdefKernelIter: the CDEF-enabled completion path runs finish_cdef_search and enumerates the cdef_frame gates") {
    // The seg-search gate (cdef_process.c:698) is blocked via useReferenceCdefFs
    // so these scopes isolate the completion block; the gate itself is covered
    // by the seg-search test above. finish_cdef_search runs whenever both
    // cdef_level gates pass; with the stage gate shut and default strengths,
    // cdef_frame stays gated off.
    {
        g_finishSearchCalls = 0;
        g_cdefFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        w.useReferenceCdefFs = true;   // block the seg search (isolate completion)
        w.allowIntrabc = true;         // block the C5 restoration prep + superres
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        l10_filters::cdef_driver::CdefFinishCtx finishCtx{};
        l10_filters::cdef_driver::CdefFrameCtx frameCtx{};
        w.finishCtx = &finishCtx;
        w.frameCtx = &frameCtx;
        w.finishSearch = +testFinishSearch;
        w.cdefFrame = +testCdefFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_finishSearchCalls == 1);
        CHECK(g_cdefFrameCalls == 0);
    }
    // each of the four stage gates opens cdef_frame (given a non-default strength)
    for (int g = 0; g < 4; ++g) {
        g_cdefFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        w.useReferenceCdefFs = true;   // block the seg search (isolate completion)
        w.allowIntrabc = true;         // block the C5 restoration prep + superres
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = g == 0;
        w.isRef = g == 1;
        w.reconEnabled = g == 2;
        w.statReport = g == 3;
        w.cdefYStrength0 = 1;  // a non-default strength opens the strength gate
        l10_filters::cdef_driver::CdefFinishCtx finishCtx{};
        l10_filters::cdef_driver::CdefFrameCtx frameCtx{};
        w.finishCtx = &finishCtx;
        w.frameCtx = &frameCtx;
        w.finishSearch = +testFinishSearch;
        w.cdefFrame = +testCdefFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_cdefFrameCalls == 1);
    }
    // each of the three strength conditions opens cdef_frame (given an open stage gate)
    for (int s = 0; s < 3; ++s) {
        g_cdefFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        w.useReferenceCdefFs = true;   // block the seg search (isolate completion)
        w.allowIntrabc = true;         // block the C5 restoration prep + superres
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = 1;  // the stage gate is open
        w.cdefYStrength0 = s == 0 ? 1 : 0;
        w.cdefUvStrength0 = s == 1 ? 1 : 0;
        w.nbCdefStrengths = s == 2 ? 2 : 1;
        l10_filters::cdef_driver::CdefFinishCtx finishCtx{};
        l10_filters::cdef_driver::CdefFrameCtx frameCtx{};
        w.finishCtx = &finishCtx;
        w.frameCtx = &frameCtx;
        w.finishSearch = +testFinishSearch;
        w.cdefFrame = +testCdefFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_cdefFrameCalls == 1);
    }
}

TEST_CASE("cdefKernelIter: the completion-block restoration prep + superres gates thread their callees") {
    // is_lr = enableRestoration && !allowIntrabc (:732); when set, the boundary
    // lines save runs and (at 16-bit) the unscaled input is set (:733-:738)
    {
        g_saveBoundaryLinesCalls = 0;
        g_setUnscaledInput16bitCalls = 0;
        g_superresUpscaleFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;  // the else branch, so no finish_cdef_search
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = true;
        w.allowIntrabc = false;  // is_lr = true
        w.is16bit = true;
        w.frameSuperresEnabled = false;  // superres gated off
        w.frameToShow = &g_dummyFrameToShow;
        w.cm = &g_dummyCm;
        w.pcsCtx = &g_dummyPcsCtx;
        w.scsCtx = &g_dummyScsCtx;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.setUnscaledInput16bit = +testSetUnscaledInput16bit;
        w.superresUpscaleFrame = +testSuperresUpscaleFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_saveBoundaryLinesCalls == 1);
        CHECK(g_setUnscaledInput16bitCalls == 1);
        CHECK(g_superresUpscaleFrameCalls == 0);
    }
    // allowIntrabc blocks the restoration prep (:732)
    {
        g_saveBoundaryLinesCalls = 0;
        g_setUnscaledInput16bitCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = true;
        w.allowIntrabc = true;  // is_lr = false
        w.is16bit = true;
        w.frameToShow = &g_dummyFrameToShow;
        w.cm = &g_dummyCm;
        w.pcsCtx = &g_dummyPcsCtx;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.setUnscaledInput16bit = +testSetUnscaledInput16bit;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_saveBoundaryLinesCalls == 0);
        CHECK(g_setUnscaledInput16bitCalls == 0);
    }
    // the 8-bit path skips set_unscaled_input_16bit (:735)
    {
        g_setUnscaledInput16bitCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = true;
        w.allowIntrabc = false;
        w.is16bit = false;  // the 8-bit path
        w.frameToShow = &g_dummyFrameToShow;
        w.cm = &g_dummyCm;
        w.pcsCtx = &g_dummyPcsCtx;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.setUnscaledInput16bit = +testSetUnscaledInput16bit;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_setUnscaledInput16bitCalls == 0);
    }
    // superres runs iff !allowIntrabc && frame_superres_enabled (:741)
    {
        g_superresUpscaleFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.allowIntrabc = false;
        w.frameSuperresEnabled = true;
        w.cm = &g_dummyCm;
        w.pcsCtx = &g_dummyPcsCtx;
        w.scsCtx = &g_dummyScsCtx;
        w.superresUpscaleFrame = +testSuperresUpscaleFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_superresUpscaleFrameCalls == 1);
    }
    // allowIntrabc blocks the superres upscale too (:741)
    {
        g_superresUpscaleFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.allowIntrabc = true;
        w.frameSuperresEnabled = true;
        w.cm = &g_dummyCm;
        w.pcsCtx = &g_dummyPcsCtx;
        w.scsCtx = &g_dummyScsCtx;
        w.superresUpscaleFrame = +testSuperresUpscaleFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_superresUpscaleFrameCalls == 0);
    }
}

TEST_CASE("cdefKernelIter: the resize pass downscales the input only when the recon is resized") {
    // resize_mode == RESIZE_NONE gates the whole block off (:744)
    {
        g_getReconPicCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.allowIntrabc = true;  // block the C5 prep (isolate the resize path)
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.resizeMode = 0;  // RESIZE_NONE (EbSvtAv1Enc.h:124)
        w.pcsCtx = &g_dummyPcsCtx;
        w.getReconPic = +testGetReconPic;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_getReconPicCalls == 0);
    }
    // resize on, is_lr off: recon is fetched + re-dimensioned, no downscale (:747-:749)
    {
        g_getReconPicCalls = 0;
        g_downscaledCtorCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.allowIntrabc = true;  // is_lr = false
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.resizeMode = 1;
        w.renderWidth = 640;
        w.renderHeight = 360;
        w.pcsCtx = &g_dummyPcsCtx;
        w.getReconPic = +testGetReconPic;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_getReconPicCalls == 1);
        CHECK(g_reconPic.width == 640);
        CHECK(g_reconPic.height == 360);
        CHECK(g_downscaledCtorCalls == 0);
    }
    // is_lr on, dims equal: is_resized false, no downscale (:755-:756)
    {
        g_getReconPicCalls = 0;
        g_downscaledCtorCalls = 0;
        g_resizeFrameCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = true;
        w.allowIntrabc = false;  // is_lr = true
        w.is16bit = true;
        w.resizeMode = 1;
        w.renderWidth = 640;
        w.renderHeight = 360;
        CdefPic input16{};
        input16.width = 640;
        input16.height = 360;
        w.inputFrame16bit = &input16;
        w.pcsCtx = &g_dummyPcsCtx;
        w.saveBoundaryLines = +testSaveBoundaryLines;  // the C5 prep runs too
        w.setUnscaledInput16bit = +testSetUnscaledInput16bit;
        w.getReconPic = +testGetReconPic;
        w.downscaledSourceBufferDescCtor = +testDownscaledCtor;
        w.resizeFrame = +testResizeFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_getReconPicCalls == 1);
        CHECK(g_downscaledCtorCalls == 0);
        CHECK(g_resizeFrameCalls == 0);
    }
    // is_lr on, 8-bit path, dims differ: ctor + resize + scaled_input_pic written (:756-:769)
    {
        g_getReconPicCalls = 0;
        g_downscaledCtorCalls = 0;
        g_resizeFrameCalls = 0;
        g_lastResizeMask = 0;
        g_lastIs2bcompress = -1;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.enableRestoration = true;
        w.allowIntrabc = false;  // is_lr = true
        w.is16bit = false;
        w.resizeMode = 1;
        w.renderWidth = 640;
        w.renderHeight = 360;
        CdefPic enhanced{};
        enhanced.width = 320;
        enhanced.height = 180;
        enhanced.packedFlag = true;
        w.enhancedUnscaledPic = &enhanced;
        w.encoderBitDepth = 10;
        w.numPlanes = 3;
        w.subsamplingX = 1;
        w.subsamplingY = 1;
        w.pcsCtx = &g_dummyPcsCtx;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.getReconPic = +testGetReconPic;
        w.downscaledSourceBufferDescCtor = +testDownscaledCtor;
        w.resizeFrame = +testResizeFrame;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(g_getReconPicCalls == 1);
        CHECK(g_reconPic.width == 640);  // re-dimensioned from render_width/height
        CHECK(g_downscaledCtorCalls == 1);
        CHECK(g_resizeFrameCalls == 1);
        CHECK(g_lastResizeMask == l10_filters::cdef_driver::kPicBufFullMask);
        CHECK(g_lastIs2bcompress == 0);
        CHECK(w.scaledInputPic == &g_scaledInputPic);
    }
}

TEST_CASE("cdefKernelIter: the completion block initializes the rest counters and posts one rest segment per tile") {
    // 3x2 grid: total = 6, the post callback sees 0..5; the stale counter +
    // extend flags reset; use_boundaries_in_rest_search passes through
    // (:774-:792)
    {
        g_restSegmentPostCalls = 0;
        g_lastRestSegmentIndex = 99;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.allowIntrabc = true;  // block the C5 prep (isolate the rest dispatch)
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.resizeMode = 0;  // RESIZE_NONE, block the resize path
        w.restSegmentColumnCount = 3;
        w.restSegmentRowCount = 2;
        w.restSegmentsTotalCount = 999;  // stale, must be overwritten
        w.totSegSearchedRest = 42;       // stale, must reset
        w.useBoundariesInRestSearch = false;
        w.useBoundariesInRestSearchDst = true;  // stale, must be overwritten
        w.restExtendFlag[0] = true;
        w.restExtendFlag[1] = true;
        w.restExtendFlag[2] = true;
        w.pcsCtx = &g_dummyPcsCtx;
        w.restSegmentPost = +testRestSegmentPost;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(w.restSegmentsColumnCount == 3);
        CHECK(w.restSegmentsRowCount == 2);
        CHECK(w.restSegmentsTotalCount == 6);
        CHECK(w.totSegSearchedRest == 0);
        CHECK(w.useBoundariesInRestSearchDst == false);
        CHECK(w.restExtendFlag[0] == false);
        CHECK(w.restExtendFlag[1] == false);
        CHECK(w.restExtendFlag[2] == false);
        CHECK(g_restSegmentPostCalls == 6);
        CHECK(g_lastRestSegmentIndex == 5);
    }
    // zero-count grid: the loop body never runs (:784 bound)
    {
        g_restSegmentPostCalls = 0;
        CdefKernelWalls w{};
        w.seqCdefLevel = 0;
        w.allowIntrabc = true;
        w.totSegSearchedCdef = 9;
        w.cdefSegmentsTotalCount = 10;
        w.resizeMode = 0;
        w.restSegmentColumnCount = 0;
        w.restSegmentRowCount = 2;
        w.useBoundariesInRestSearch = true;
        w.useBoundariesInRestSearchDst = false;  // stale, must be overwritten
        w.pcsCtx = &g_dummyPcsCtx;
        w.restSegmentPost = +testRestSegmentPost;
        l10_filters::cdef_driver::cdefKernelIter(w);
        CHECK(w.restSegmentsTotalCount == 0);
        CHECK(w.useBoundariesInRestSearchDst == true);  // the scs value passes through
        CHECK(g_restSegmentPostCalls == 0);
    }
}

TEST_CASE("cdefKernelLoop: the wrapper iterates until the EB_NoErrorFifoShutdown sentinel") {
    // sentinel on call 3: the wrapper stops there (3 total calls)
    {
        g_loopIterCalls = 0;
        g_loopSentinelOnCall = 3;
        CdefKernelWalls w{};
        l10_filters::cdef_driver::cdefKernelLoop(+testLoopIter, w);
        CHECK(g_loopIterCalls == 3);
    }
    // sentinel on call 1: the wrapper stops immediately
    {
        g_loopIterCalls = 0;
        g_loopSentinelOnCall = 1;
        CdefKernelWalls w{};
        l10_filters::cdef_driver::cdefKernelLoop(+testLoopIter, w);
        CHECK(g_loopIterCalls == 1);
    }
    // the real iter composes with the wrapper: inputFifoShutdown set -> the
    // sentinel exits on the first call, before any segment work (the seg
    // stand-in must stay untouched; a non-exiting loop would hang the suite)
    {
        g_segSearchCalls = 0;
        CdefKernelWalls w{};
        w.inputFifoShutdown = true;
        w.seqCdefLevel = 1;
        w.ppcCdefLevel = 1;
        w.segCtx = nullptr;  // never touched: the sentinel precedes the gate
        w.segSearch = +testSegSearch;
        l10_filters::cdef_driver::cdefKernelLoop(l10_filters::cdef_driver::cdefKernelIter, w);
        CHECK(g_segSearchCalls == 0);
    }
}

TEST_CASE("cdefContextCtor/Dtor: the aligned-alloc walls fill and free the scratch per the config guards") {
    // the guard states reachable from the reference's #if guards
    // (cdef_process.c:216, :219, :254-:259): inbuf-only, both, inbuf8-only
    {
        // inbuf-only: tmp_dst + inbuf
        g_ctxAllocCalls = 0;
        g_ctxFreeCalls = 0;
        g_firstAllocSize = 0;
        l10_filters::cdef_driver::CdefSegScratch scratch{};
        l10_filters::cdef_driver::CdefContextWalls w{};
        w.scratch = &scratch;
        w.useInbuf = true;
        w.useInbuf8 = false;
        w.alloc = +testCtxAlloc;
        w.freeAligned = +testCtxFree;
        CHECK(l10_filters::cdef_driver::cdefContextCtor(w) == l10_filters::cdef_driver::EB_ErrorNone);
        CHECK(g_ctxAllocCalls == 2);
        CHECK(g_firstAllocSize == l10_filters::cdef_driver::kCdefTmpDstSize);
        CHECK(scratch.tmpDst != nullptr);
        CHECK(scratch.inbuf != nullptr);
        CHECK(scratch.inbuf8 == nullptr);
        l10_filters::cdef_driver::cdefContextDtor(w);
        CHECK(g_ctxFreeCalls == 2);
    }
    {
        // both guards on: tmp_dst + inbuf + inbuf8
        g_ctxAllocCalls = 0;
        g_ctxFreeCalls = 0;
        l10_filters::cdef_driver::CdefSegScratch scratch{};
        l10_filters::cdef_driver::CdefContextWalls w{};
        w.scratch = &scratch;
        w.useInbuf = true;
        w.useInbuf8 = true;
        w.alloc = +testCtxAlloc;
        w.freeAligned = +testCtxFree;
        CHECK(l10_filters::cdef_driver::cdefContextCtor(w) == l10_filters::cdef_driver::EB_ErrorNone);
        CHECK(g_ctxAllocCalls == 3);
        CHECK(scratch.inbuf8 != nullptr);
        l10_filters::cdef_driver::cdefContextDtor(w);
        CHECK(g_ctxFreeCalls == 3);
    }
    {
        // inbuf8-only: tmp_dst + inbuf8
        g_ctxAllocCalls = 0;
        g_ctxFreeCalls = 0;
        l10_filters::cdef_driver::CdefSegScratch scratch{};
        l10_filters::cdef_driver::CdefContextWalls w{};
        w.scratch = &scratch;
        w.useInbuf = false;
        w.useInbuf8 = true;
        w.alloc = +testCtxAlloc;
        w.freeAligned = +testCtxFree;
        CHECK(l10_filters::cdef_driver::cdefContextCtor(w) == l10_filters::cdef_driver::EB_ErrorNone);
        CHECK(g_ctxAllocCalls == 2);
        CHECK(scratch.inbuf == nullptr);
        CHECK(scratch.inbuf8 != nullptr);
        l10_filters::cdef_driver::cdefContextDtor(w);
        CHECK(g_ctxFreeCalls == 2);
    }
}