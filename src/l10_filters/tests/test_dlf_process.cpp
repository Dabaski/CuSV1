#include <doctest.h>
#include <cstdint>

#include <dlf_process.h>
// W23/A8 Slice D: the dlf_process.c kernel surface -
// svt_aom_dlf_kernel_iter (:51-:169) and svt_aom_dlf_kernel (:171-:180).
// Coverage-only (W23/A8): nothing wires into the emission path.
//
// The DLF search surface itself (picture_sse_calculations,
// svt_av1_pick_filter_level, svt_av1_loop_filter_init/frame) is landed in
// deblock_driver.h; this file exercises the kernel orchestration around
// them. The FIFO/mutex machinery stays parked per the restKernelIter
// precedent (cdef_driver.cpp:985-:1104); the EB_GET_FULL_OBJECT shutdown
// detection threads as the inputFifoShutdown flag (named deviation). The
// ctor/dctor (:25-:46) are entirely threading/FIFO plumbing with no alloc
// walls - parked named (dlf_process.h).

namespace {

using l10_filters::dlf_process::DlfKernelWalls;
using l10_filters::dlf_process::DlfReconPic;

int g_dummyEnhancedPic = 0;
int g_dummyInputFrame16bit = 0;
int g_dummyPcsCtx = 0;

// counting stand-in for svt_aom_convert_pic_8bit_to_16bit
// (dlf_process.c:74-:77, :84-:85): records the src/dst pair + ssX.
int g_convertCalls = 0;
void* g_lastConvertSrc = nullptr;
void* g_lastConvertDst = nullptr;
int g_lastConvertSsX = 0;

void testConvertPic8bitTo16bit(void* src8, void* dst16, int subsamplingX, int subsamplingY) {
    (void)subsamplingY;
    g_convertCalls++;
    g_lastConvertSrc = src8;
    g_lastConvertDst = dst16;
    g_lastConvertSsX = subsamplingX;
}

// counting stand-in for svt_aom_get_recon_pic (dlf_process.c:82-:83, :100,
// :128): hands out the two recon descriptors by bit depth, records is16bit.
int g_getReconPicCalls = 0;
bool g_lastReconIs16bit = false;
DlfReconPic g_reconPic8{};
DlfReconPic g_reconPic16{};

void testGetReconPic(void* pcsCtx, bool is16bit, DlfReconPic** reconOut) {
    (void)pcsCtx;
    g_getReconPicCalls++;
    g_lastReconIs16bit = is16bit;
    *reconOut = is16bit ? &g_reconPic16 : &g_reconPic8;
}

// counting stand-ins for the DLF-branch callees (dlf_process.c:100-:118):
// the landed deblock_driver functions take carrier params, not pcs - the
// kernel threads them as callbacks, so the tests count the dispatch.
int g_loopFilterInitCalls = 0;
int g_pickFilterLevelCalls = 0;
void* g_lastPickEnhanced = nullptr;
int g_pictureSseCalls = 0;
int g_lastSsePlane = -1;
std::int64_t g_sseResults[4] = {0, 0, 0, 0};  // per-call results
int g_loopFilterFrameCalls = 0;
int g_lastFramePlaneStart = -1;
int g_lastFramePlaneEnd = -1;

void testLoopFilterInit(void* pcsCtx) {
    (void)pcsCtx;
    g_loopFilterInitCalls++;
}

void testPickFilterLevel(void* enhancedPic, void* pcsCtx) {
    (void)pcsCtx;
    g_pickFilterLevelCalls++;
    g_lastPickEnhanced = enhancedPic;
}

std::int64_t testPictureSse(void* pcsCtx, void* reconBuffer, int plane) {
    (void)pcsCtx;
    (void)reconBuffer;
    const int idx = g_pictureSseCalls;
    g_pictureSseCalls++;
    g_lastSsePlane = plane;
    return idx < 4 ? g_sseResults[idx] : 0;
}

void testLoopFilterFrame(void* reconBuffer, void* pcsCtx, int planeStart, int planeEnd) {
    (void)reconBuffer;
    (void)pcsCtx;
    g_loopFilterFrameCalls++;
    g_lastFramePlaneStart = planeStart;
    g_lastFramePlaneEnd = planeEnd;
}

// counting stand-ins for the pre-cdef prep callees (dlf_process.c:132-:134)
int g_linkEbToAomCalls = 0;
void* g_lastLinkRecon = nullptr;
void* g_lastLinkFrameToShow = nullptr;
int g_lastLinkPadRight = 0;
int g_lastLinkPadBottom = 0;
bool g_lastLinkIs16bit = false;
int g_saveBoundaryLinesCalls = 0;
int g_lastSaveFlags = -1;
void* g_lastSaveFrame = nullptr;

void testLinkEbToAom(void* reconPic, void* frameToShow, int padRight, int padBottom, bool is16bit) {
    g_linkEbToAomCalls++;
    g_lastLinkRecon = reconPic;
    g_lastLinkFrameToShow = frameToShow;
    g_lastLinkPadRight = padRight;
    g_lastLinkPadBottom = padBottom;
    g_lastLinkIs16bit = is16bit;
}

void testSaveBoundaryLines(void* frameToShow, void* cm, int flags) {
    (void)cm;
    g_saveBoundaryLinesCalls++;
    g_lastSaveFrame = frameToShow;
    g_lastSaveFlags = flags;
}

// counting stand-in for the DLF result post loop (dlf_process.c:155-:163):
// the FIFO handoff parks; the walk + segment index thread through.
int g_dlfResultPostCalls = 0;
std::uint32_t g_lastDlfSegmentIndex = 0;

void testDlfResultPost(void* pcsCtx, std::uint32_t segmentIndex) {
    (void)pcsCtx;
    g_dlfResultPostCalls++;
    g_lastDlfSegmentIndex = segmentIndex;
}

// stateful stand-in for the kernel-thread wrapper (dlf_process.c:171-:180):
// returns EB_ErrorNone until the sentinel call count, then
// EB_NoErrorFifoShutdown.
int g_loopIterCalls = 0;
std::int32_t g_loopSentinelOnCall = 3;

l10_filters::dlf_process::EbErrorType testDlfLoopIter(l10_filters::dlf_process::DlfKernelWalls& walls) {
    (void)walls;
    g_loopIterCalls++;
    return g_loopIterCalls < g_loopSentinelOnCall ? l10_filters::dlf_process::EB_ErrorNone
                                                  : l10_filters::dlf_process::EB_NoErrorFifoShutdown;
}

// dummy planes for the cdef prep input pics (dlf_process.c:142-:145)
int g_dummyEnhancedY = 0;
int g_dummyEnhancedU = 0;
int g_dummyEnhancedV = 0;
int g_dummyInput16Y = 0;
int g_dummyInput16U = 0;
int g_dummyInput16V = 0;
int g_dummyFrameToShow = 0;
int g_dummyCm = 0;

}  // namespace

TEST_CASE("dlfKernelIter: the shutdown short-circuit, the 8-to-16-bit conversion block and the SSE seed") {
    // shutdown: the sentinel returns before any work (dlf_process.c:65)
    {
        g_convertCalls = 0;
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.inputFifoShutdown = true;
        w.is16bit = true;
        w.encoderBitDepth = 8;
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_NoErrorFifoShutdown);
        CHECK(g_convertCalls == 0);
        CHECK(g_getReconPicCalls == 0);
    }
    // the 8-bit pipeline: no conversion, the SSE state seeds to -1
    {
        g_convertCalls = 0;
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = false;
        w.encoderBitDepth = 8;
        w.zeroFiltSse = 42;   // stale, must be overwritten
        w.bestFiltSse = 42;   // stale, must be overwritten
        w.dlfDistDev = 42;    // stale, must be overwritten
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_convertCalls == 0);
        CHECK(w.zeroFiltSse == -1);
        CHECK(w.bestFiltSse == -1);
        CHECK(w.dlfDistDev == -1);
    }
    // the 16-bit pipeline with a non-8-bit config: no conversion
    {
        g_convertCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.encoderBitDepth = 10;  // EB_EIGHT_BIT is 8 (EbSvtAv1Formats.h:102)
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_convertCalls == 0);
    }
    // the 16-bit + 8-bit-config pipeline, no bypass: one conversion
    // (enhanced_pic -> input_frame16bit, dlf_process.c:74-:77)
    {
        g_convertCalls = 0;
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.encoderBitDepth = 8;
        w.picBypassEncdec = false;
        w.subsamplingX = 1;
        w.subsamplingY = 1;
        w.enhancedPic = &g_dummyEnhancedPic;
        w.inputFrame16bit = &g_dummyInputFrame16bit;
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_convertCalls == 1);
        CHECK(g_lastConvertSrc == &g_dummyEnhancedPic);
        CHECK(g_lastConvertDst == &g_dummyInputFrame16bit);
        CHECK(g_lastConvertSsX == 1);
        // 1 from the pre-cdef prep fetch (:128, unconditional); the bypass
        // pair (:82-:83) did not run
        CHECK(g_getReconPicCalls == 1);
    }
    // the bypass path: the recon pair converts too (dlf_process.c:79-:86)
    {
        g_convertCalls = 0;
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.encoderBitDepth = 8;
        w.picBypassEncdec = true;
        w.subsamplingX = 0;
        w.subsamplingY = 0;
        w.enhancedPic = &g_dummyEnhancedPic;
        w.inputFrame16bit = &g_dummyInputFrame16bit;
        w.pcsCtx = &g_dummyPcsCtx;
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_convertCalls == 2);
        CHECK(g_lastConvertSrc == &g_reconPic8);
        CHECK(g_lastConvertDst == &g_reconPic16);
        CHECK(g_lastConvertSsX == 0);
        // 2 from the conversion block (:82-:83) + 1 from the pre-cdef prep
        // fetch (:128, unconditional)
        CHECK(g_getReconPicCalls == 3);
    }
}

TEST_CASE("dlfKernelIter: the DLF gate and the frame-filter branch") {
    // the gate matrix (dlf_process.c:97-:98): (enabled && !sb) ||
    // (enabled && sb && tg > 1)
    {
        // disabled: no branch
        g_loopFilterInitCalls = 0;
        g_pickFilterLevelCalls = 0;
        g_pictureSseCalls = 0;
        g_loopFilterFrameCalls = 0;
        DlfKernelWalls w{};
        w.dlfEnableFlag = false;
        w.sbBasedDlf = false;
        w.tileGroupCols = 1;
        w.tileGroupRows = 1;
        w.getReconPic = +testGetReconPic;  // the pre-cdef prep fetch (:128)
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_loopFilterInitCalls == 0);
        CHECK(w.dlfDistDev == -1);  // the seed, untouched
    }
    {
        // enabled, not sb-based: the branch runs regardless of tg count
        g_loopFilterInitCalls = 0;
        g_pickFilterLevelCalls = 0;
        g_pictureSseCalls = 0;
        g_loopFilterFrameCalls = 0;
        DlfKernelWalls w{};
        w.dlfEnableFlag = true;
        w.sbBasedDlf = false;
        w.tileGroupCols = 1;
        w.tileGroupRows = 1;
        w.filterLevel[0] = 5;
        w.filterLevel[1] = 3;
        w.getReconPic = +testGetReconPic;
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_loopFilterInitCalls == 1);
        CHECK(g_pickFilterLevelCalls == 1);
        CHECK(g_lastPickEnhanced == w.enhancedPic);
        CHECK(g_loopFilterFrameCalls == 1);
        CHECK(g_lastFramePlaneStart == 0);
        CHECK(g_lastFramePlaneEnd == 3);
    }
    {
        // sb-based with tg > 1: the branch runs
        g_loopFilterInitCalls = 0;
        DlfKernelWalls w{};
        w.dlfEnableFlag = true;
        w.sbBasedDlf = true;
        w.tileGroupCols = 2;
        w.tileGroupRows = 1;
        w.getReconPic = +testGetReconPic;
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_loopFilterInitCalls == 1);
    }
    {
        // sb-based with tg == 1: the branch stays closed
        g_loopFilterInitCalls = 0;
        DlfKernelWalls w{};
        w.dlfEnableFlag = true;
        w.sbBasedDlf = true;
        w.tileGroupCols = 1;
        w.tileGroupRows = 1;
        w.getReconPic = +testGetReconPic;  // the pre-cdef prep fetch (:128)
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_loopFilterInitCalls == 0);
    }
    // the branch body: zero sse + best sse + the deviation (dlf_process.c:103-:122)
    {
        g_loopFilterInitCalls = 0;
        g_pickFilterLevelCalls = 0;
        g_getReconPicCalls = 0;
        g_pictureSseCalls = 0;
        g_loopFilterFrameCalls = 0;
        g_sseResults[0] = 100;  // the zero-filter sse
        g_sseResults[1] = 50;   // the best-filter sse
        g_lastSsePlane = -1;
        DlfKernelWalls w{};
        w.dlfEnableFlag = true;
        w.sbBasedDlf = false;
        w.tileGroupCols = 1;
        w.tileGroupRows = 1;
        w.is16bit = true;
        w.filterLevel[0] = 5;
        w.filterLevel[1] = 3;
        w.pcsCtx = &g_dummyPcsCtx;
        w.getReconPic = +testGetReconPic;
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        // 1 from the branch fetch (:100) + 1 from the pre-cdef prep fetch
        // (:128, unconditional)
        CHECK(g_getReconPicCalls == 2);
        CHECK(g_lastReconIs16bit == true);
        CHECK(g_pictureSseCalls == 2);
        CHECK(g_lastSsePlane == 0);
        CHECK(w.zeroFiltSse == 100);
        CHECK(w.bestFiltSse == 50);
        // 1000 - (1000 * 50) / 100 = 500
        CHECK(w.dlfDistDev == 500);
    }
    // the deviation with a zero-filter sse of 0 (dlf_process.c:119-:122):
    // zero_filt_sse == 0 short-circuits the deviation to 0
    {
        g_pictureSseCalls = 0;
        g_sseResults[0] = 0;
        g_sseResults[1] = 50;
        DlfKernelWalls w{};
        w.dlfEnableFlag = true;
        w.filterLevel[0] = 5;
        w.filterLevel[1] = 3;
        w.getReconPic = +testGetReconPic;
        w.loopFilterInit = +testLoopFilterInit;
        w.pickFilterLevel = +testPickFilterLevel;
        w.pictureSse = +testPictureSse;
        w.loopFilterFrame = +testLoopFilterFrame;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.zeroFiltSse == 0);
        CHECK(w.bestFiltSse == 50);
        CHECK(w.dlfDistDev == 0);
    }
    // SEAM LIMITATION (named): the level-zeroing gate (dlf_process.c:106-:111)
    // needs the pick search's plane-0 side effect to have left a best sse
    // behind (search_filter_level writes DlfSearchState,
    // deblock_driver.h:540-:541), but the iter re-seeds bestFiltSse to -1
    // at :91 before the gate and the pickFilterLevel callback cannot write
    // the carrier - so the zeroing branch is unreachable through this seam.
    // The implementation mirrors the reference structure; the reachable
    // best == -1 state is pinned by the scopes above (no zeroing).
}

TEST_CASE("dlfKernelIter: the pre-cdef prep, the segment counters and the DLF result post loop") {
    // restoration off + cdef levels off: only the unconditional recon fetch
    // (dlf_process.c:127-:128); the counters zero, no posts
    {
        g_getReconPicCalls = 0;
        g_linkEbToAomCalls = 0;
        g_saveBoundaryLinesCalls = 0;
        g_dlfResultPostCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.enableRestoration = false;
        w.cdefLevelSeq = false;
        w.cdefLevelPpc = false;
        w.getReconPic = +testGetReconPic;
        w.linkEbToAom = +testLinkEbToAom;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_getReconPicCalls == 1);
        CHECK(g_linkEbToAomCalls == 0);
        CHECK(g_saveBoundaryLinesCalls == 0);
        CHECK(w.cdefSegmentsTotalCount == 0);
        CHECK(g_dlfResultPostCalls == 0);
    }
    // restoration on: the link + the boundary-line save fire (dlf_process.c:131-:135)
    {
        g_getReconPicCalls = 0;
        g_linkEbToAomCalls = 0;
        g_saveBoundaryLinesCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.enableRestoration = true;
        w.maxInputPadRight = 16;
        w.maxInputPadBottom = 8;
        w.frameToShow = &g_dummyFrameToShow;
        w.cm = &g_dummyCm;
        w.getReconPic = +testGetReconPic;
        w.linkEbToAom = +testLinkEbToAom;
        w.saveBoundaryLines = +testSaveBoundaryLines;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(g_linkEbToAomCalls == 1);
        CHECK(g_lastLinkRecon == &g_reconPic16);
        CHECK(g_lastLinkFrameToShow == &g_dummyFrameToShow);
        CHECK(g_lastLinkPadRight == 16);
        CHECK(g_lastLinkPadBottom == 8);
        CHECK(g_lastLinkIs16bit == true);
        CHECK(g_saveBoundaryLinesCalls == 1);
        CHECK(g_lastSaveFrame == &g_dummyFrameToShow);
        CHECK(g_lastSaveFlags == 0);
    }
    // cdef levels on, 16-bit: the recon + the 16-bit input planes assign
    // (dlf_process.c:137-:145)
    {
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.is16bit = true;
        w.cdefLevelSeq = true;
        w.cdefLevelPpc = true;
        w.enhancedPicY = &g_dummyEnhancedY;
        w.enhancedPicU = &g_dummyEnhancedU;
        w.enhancedPicV = &g_dummyEnhancedV;
        w.inputFrame16bitY = &g_dummyInput16Y;
        w.inputFrame16bitU = &g_dummyInput16U;
        w.inputFrame16bitV = &g_dummyInput16V;
        int dummyReconY = 0;
        int dummyReconU = 0;
        int dummyReconV = 0;
        g_reconPic16.yBuffer = &dummyReconY;
        g_reconPic16.uBuffer = &dummyReconU;
        g_reconPic16.vBuffer = &dummyReconV;
        w.getReconPic = +testGetReconPic;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.cdefInputRecon[0] == &dummyReconY);
        CHECK(w.cdefInputRecon[1] == &dummyReconU);
        CHECK(w.cdefInputRecon[2] == &dummyReconV);
        CHECK(w.cdefInputSource[0] == &g_dummyInput16Y);
        CHECK(w.cdefInputSource[1] == &g_dummyInput16U);
        CHECK(w.cdefInputSource[2] == &g_dummyInput16V);
    }
    // cdef levels on, 8-bit: the enhanced planes assign (dlf_process.c:142)
    {
        DlfKernelWalls w{};
        w.is16bit = false;
        w.cdefLevelSeq = true;
        w.cdefLevelPpc = true;
        w.enhancedPicY = &g_dummyEnhancedY;
        w.enhancedPicU = &g_dummyEnhancedU;
        w.enhancedPicV = &g_dummyEnhancedV;
        w.getReconPic = +testGetReconPic;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.cdefInputSource[0] == &g_dummyEnhancedY);
        CHECK(w.cdefInputSource[1] == &g_dummyEnhancedU);
        CHECK(w.cdefInputSource[2] == &g_dummyEnhancedV);
    }
    // cdef levels off: the arrays stay untouched
    {
        DlfKernelWalls w{};
        w.cdefLevelSeq = true;
        w.cdefLevelPpc = false;
        w.getReconPic = +testGetReconPic;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.cdefInputRecon[0] == nullptr);
        CHECK(w.cdefInputSource[0] == nullptr);
    }
    // the counters: a 3x2 grid posts segments 0..5 (dlf_process.c:149-:163)
    {
        g_dlfResultPostCalls = 0;
        g_lastDlfSegmentIndex = 99;
        DlfKernelWalls w{};
        w.cdefSegmentColumnCount = 3;
        w.cdefSegmentRowCount = 2;
        w.cdefSegmentsTotalCount = 999;  // stale, must be overwritten
        w.totSegSearchedCdef = 42;       // stale, must reset
        w.getReconPic = +testGetReconPic;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.cdefSegmentsColumnCount == 3);
        CHECK(w.cdefSegmentsRowCount == 2);
        CHECK(w.cdefSegmentsTotalCount == 6);
        CHECK(w.totSegSearchedCdef == 0);
        CHECK(g_dlfResultPostCalls == 6);
        CHECK(g_lastDlfSegmentIndex == 5);
    }
    // a zero grid: no posts
    {
        g_dlfResultPostCalls = 0;
        DlfKernelWalls w{};
        w.cdefSegmentColumnCount = 0;
        w.cdefSegmentRowCount = 2;
        w.getReconPic = +testGetReconPic;
        w.dlfResultPost = +testDlfResultPost;
        CHECK(l10_filters::dlf_process::dlfKernelIter(w) == l10_filters::dlf_process::EB_ErrorNone);
        CHECK(w.cdefSegmentsTotalCount == 0);
        CHECK(g_dlfResultPostCalls == 0);
    }
}

TEST_CASE("dlfKernelLoop: the wrapper iterates until the EB_NoErrorFifoShutdown sentinel") {
    // sentinel on call 3: the wrapper stops there (3 total calls)
    {
        g_loopIterCalls = 0;
        g_loopSentinelOnCall = 3;
        DlfKernelWalls w{};
        l10_filters::dlf_process::dlfKernelLoop(+testDlfLoopIter, w);
        CHECK(g_loopIterCalls == 3);
    }
    // sentinel on call 1: the wrapper stops immediately
    {
        g_loopIterCalls = 0;
        g_loopSentinelOnCall = 1;
        DlfKernelWalls w{};
        l10_filters::dlf_process::dlfKernelLoop(+testDlfLoopIter, w);
        CHECK(g_loopIterCalls == 1);
    }
    // the real iter composes with the wrapper: inputFifoShutdown set -> the
    // sentinel exits on the first call, before any work
    {
        g_convertCalls = 0;
        g_getReconPicCalls = 0;
        DlfKernelWalls w{};
        w.inputFifoShutdown = true;
        w.is16bit = true;
        w.encoderBitDepth = 8;
        w.convertPic8bitTo16bit = +testConvertPic8bitTo16bit;
        w.getReconPic = +testGetReconPic;
        l10_filters::dlf_process::dlfKernelLoop(l10_filters::dlf_process::dlfKernelIter, w);
        CHECK(g_convertCalls == 0);
        CHECK(g_getReconPicCalls == 0);
    }
}