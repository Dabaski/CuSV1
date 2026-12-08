#include "dlf_process.h"

namespace l10_filters {
namespace dlf_process {

// dlf_process.c:51-:169: the DLF kernel iter. The EB_GET_FULL_OBJECT
// shutdown detection (:65) threads as the inputFifoShutdown flag (named
// deviation); the object unpack (:67-:70) carries flat; the parked callees
// thread as callbacks.
EbErrorType dlfKernelIter(DlfKernelWalls& w) {
    if (w.inputFifoShutdown) {
        return EB_NoErrorFifoShutdown;
    }
    // dlf_process.c:72-:87: the 8-to-16-bit conversion block
    if (w.is16bit && w.encoderBitDepth == kEbEightBit) {
        w.convertPic8bitTo16bit(w.enhancedPic, w.inputFrame16bit, w.subsamplingX, w.subsamplingY);
        // convert 8-bit recon to 16-bit for it bypass encdec process (:78)
        if (w.picBypassEncdec) {
            DlfReconPic* reconPic = nullptr;
            DlfReconPic* reconPicture16bit = nullptr;
            w.getReconPic(w.pcsCtx, false, &reconPic);
            w.getReconPic(w.pcsCtx, true, &reconPicture16bit);
            w.convertPic8bitTo16bit(reconPic, reconPicture16bit, w.subsamplingX, w.subsamplingY);
        }
    }
    // dlf_process.c:90-:92: initialize dev to negative - SB-based DLF does
    // not compute the distortion
    w.zeroFiltSse = -1;
    w.bestFiltSse = -1;
    w.dlfDistDev = -1;
    // dlf_process.c:95: the tile-group count truncates through uint16
    const std::uint16_t tgCount = static_cast<std::uint16_t>(w.tileGroupCols * w.tileGroupRows);
    // dlf_process.c:97-:98: the frame-filter gate
    if ((w.dlfEnableFlag && !w.sbBasedDlf) || (w.dlfEnableFlag && w.sbBasedDlf && tgCount > 1)) {
        DlfReconPic* reconBuffer = nullptr;
        w.getReconPic(w.pcsCtx, w.is16bit, &reconBuffer);
        w.loopFilterInit(w.pcsCtx);
        w.pickFilterLevel(w.enhancedPic, w.pcsCtx);
        // dlf_process.c:103-:112: the zero-filter SSE. The level-zeroing
        // gate (:106-:111) needs the pick search's plane-0 side effect to
        // have left a best sse behind (search_filter_level writes
        // DlfSearchState, deblock_driver.h:540-:541) - the callback seam
        // cannot reproduce that side effect, so the branch is unreachable
        // through the seam (named limitation, test_dlf_process.cpp).
        if (w.zeroFiltSse == -1 && (w.filterLevel[0] || w.filterLevel[1])) {
            w.zeroFiltSse = w.pictureSse(w.pcsCtx, reconBuffer, 0);
            if (w.bestFiltSse != -1 && w.zeroFiltSse <= w.bestFiltSse) {
                w.filterLevel[0] = 0;
                w.filterLevel[1] = 0;
                w.filterLevel[2] = 0;
                w.filterLevel[3] = 0;
            }
        }
        // dlf_process.c:114: the frame filter
        w.loopFilterFrame(reconBuffer, w.pcsCtx, 0, 3);
        // dlf_process.c:115-:118: the best-filter SSE
        if (w.bestFiltSse == -1 && (w.filterLevel[0] || w.filterLevel[1])) {
            w.bestFiltSse = w.pictureSse(w.pcsCtx, reconBuffer, 0);
        }
        // dlf_process.c:119-:122: the DLF distortion deviation
        w.dlfDistDev = (w.zeroFiltSse == 0 || !(w.filterLevel[0] || w.filterLevel[1]))
                           ? 0
                           : static_cast<std::int32_t>(1000 - ((1000 * w.bestFiltSse) / w.zeroFiltSse));
    }
    // dlf_process.c:125-:147: the pre-cdef prep
    {
        DlfReconPic* reconPic = nullptr;
        w.getReconPic(w.pcsCtx, w.is16bit, &reconPic);
        if (w.enableRestoration) {
            w.linkEbToAom(reconPic, w.frameToShow, w.maxInputPadRight, w.maxInputPadBottom, w.is16bit);
            w.saveBoundaryLines(w.frameToShow, w.cm, 0);
        }
        if (w.cdefLevelSeq && w.cdefLevelPpc) {
            w.cdefInputRecon[0] = reconPic->yBuffer;
            w.cdefInputRecon[1] = reconPic->uBuffer;
            w.cdefInputRecon[2] = reconPic->vBuffer;
            // dlf_process.c:142: is_16bit selects the input pic
            w.cdefInputSource[0] = w.is16bit ? w.inputFrame16bitY : w.enhancedPicY;
            w.cdefInputSource[1] = w.is16bit ? w.inputFrame16bitU : w.enhancedPicU;
            w.cdefInputSource[2] = w.is16bit ? w.inputFrame16bitV : w.enhancedPicV;
        }
    }
    // dlf_process.c:149-:152: the cdef segment counter init - the total
    // truncates through uint16, the searched counter resets
    w.cdefSegmentsColumnCount = w.cdefSegmentColumnCount;
    w.cdefSegmentsRowCount = w.cdefSegmentRowCount;
    w.cdefSegmentsTotalCount =
        static_cast<std::int32_t>(static_cast<std::uint16_t>(w.cdefSegmentColumnCount * w.cdefSegmentRowCount));
    w.totSegSearchedCdef = 0;
    // dlf_process.c:155-:163: the DLF result post loop - the FIFO handoff
    // stays parked (restKernelIter precedent); the 0..total-1 walk with the
    // segment index threads through the callback
    for (std::uint32_t segmentIndex = 0; segmentIndex < static_cast<std::uint32_t>(w.cdefSegmentsTotalCount);
         ++segmentIndex) {
        w.dlfResultPost(w.pcsCtx, segmentIndex);
    }
    return EB_ErrorNone;
}

// dlf_process.c:171-:180: the kernel-thread wrapper - call iter until the
// EB_NoErrorFifoShutdown sentinel. The EbThreadContext plumbing stays parked.
void dlfKernelLoop(DlfKernelIterFn iterFn, DlfKernelWalls& walls) {
    for (;;) {
        if (iterFn(walls) == EB_NoErrorFifoShutdown) {
            return;
        }
    }
}

} // namespace dlf_process
} // namespace l10_filters