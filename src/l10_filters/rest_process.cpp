#include <rest_process.h>

namespace l10_filters {
namespace rest_process {

// svt_aom_rest_context_ctor (rest_process.c:71-:135).
EbErrorType restContextCtor(RestContextWalls& w) {
    // :78 EB_CALLOC_ARRAY(context_ptr, 1) parks - the port's context is the
    // caller-owned RestContextWalls carrier; the null-init below mirrors the
    // calloc zeroing (the slice-C CdefContext-ctor precedent)
    w.trialFrameRst = nullptr;
    w.orgRecFrame = nullptr;
    w.rstTmpbuf = nullptr;
    // :79-:88 the thread_ctx->priv/dctor wiring + the three svt_system_resource
    // FIFO getters park (FIFO/threading plumbing, the slice-D dlf ctor precedent)
    // :91-:101 the enable_restoration/enable_sg derivation threads as value
    // fields (l16_rdo/mode_config.cpp:2643-:2781; l10 does not link l16, the
    // SYM1 wb-trio precedent)
    if (w.enableRestoration) {
        // :104-:113 the init data (the mask/border/split_mode constants do not
        // ride the carrier)
        RestPicInitData init{};
        init.maxWidth = w.maxInputLumaWidth;
        init.maxHeight = w.maxInputLumaHeight;
        init.bitDepth = w.is16bit ? kEbSixteenBit : kEbEightBit;
        init.colorFormat = w.encoderColorFormat;
        init.is16bitPipeline = w.is16bit;
        // :115 EB_NEW trial_frame_rst
        w.trialFrameRst = w.picBufferCtor(&init);
        // :116-:120 org_rec_frame only if boundaries are used in rest search
        if (w.useBoundariesInRestSearch) {
            w.orgRecFrame = w.picBufferCtor(&init);
        } else {
            w.orgRecFrame = nullptr;
        }
        // :121-:126 the 8-bit bit_depth override
        if (!w.is16bit) {
            w.setBitDepth(w.trialFrameRst, kEbEightBit);
            if (w.useBoundariesInRestSearch) {
                w.setBitDepth(w.orgRecFrame, kEbEightBit);
            }
        }
        // :127 rst_tmpbuf = NULL; :129-:131 the aligned alloc if enable_sg
        w.rstTmpbuf = nullptr;
        if (w.enableSg) {
            w.rstTmpbuf = w.allocAligned(kRestorationTmpbufSize);
        }
    }
    // :134 - the reference never checks the alloc walls for failure
    return EB_ErrorNone;
}

// rest_context_dctor (rest_process.c:55-:66).
void restContextDctor(RestContextWalls& w) {
    // :58 EB_DELETE(obj->trial_frame_rst) - EB_DELETE's null guard
    // (object.h:82-:86)
    if (w.trialFrameRst) {
        w.picBufferDtor(w.trialFrameRst);
    }
    // :59-:63 buffer only malloc'd if boundaries are used in rest. search.
    if (w.orgRecFrame) {
        w.picBufferDtor(w.orgRecFrame);
    }
    // :64 EB_FREE_ALIGNED(obj->rst_tmpbuf) - unconditional; _aligned_free(NULL)
    // is a no-op (svt_malloc.h:305-:308)
    w.freeAligned(w.rstTmpbuf);
    // :65 EB_FREE_ARRAY(obj) parks - the caller owns the carrier
}

// svt_aom_rest_kernel (rest_process.c:505-:514).
void restKernelLoop(RestKernelIterFn iterFn, void* priv) {
    for (;;) {
        if (iterFn(priv) == EB_NoErrorFifoShutdown) {
            return;
        }
    }
}

} // namespace rest_process
} // namespace l10_filters