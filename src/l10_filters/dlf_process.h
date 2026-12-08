#pragma once

#include <cstdint>

// W23/A8 Slice D: the dlf_process.c kernel surface - the DLF thread's
// iter (:51-:169) + the loop wrapper (:171-:180). The DLF search surface
// is landed in deblock_driver.h (pictureSseCalculations, pickFilterLevel,
// loopFilterInit, loopFilterFrame, DlfSearchState); this file ports the
// kernel orchestration around them, threading the parked callees as
// callbacks (the cdef_driver carrier pattern).
//
// PARKED (named): dlf_context_dctor (:25-:29) + svt_aom_dlf_context_ctor
// (:34-:46) are entirely threading/FIFO plumbing - the calloc'd context +
// the thread_ctx->priv/dctor wiring + the two svt_system_resource FIFO
// getters - with NO aligned-alloc walls to thread (unlike the CdefContext
// ctor, cdef_process.c:253-:259, landed in cdef_driver). The
// EB_GET_FULL_OBJECT / svt_get_empty_object / svt_post_full_object /
// svt_release_object FIFO machinery stays parked per the restKernelIter
// precedent; the shutdown detection threads as the inputFifoShutdown flag
// (named deviation).

namespace l10_filters {
namespace dlf_process {

// EbErrorType mirror (API/EbSvtAv1.h:122-:141; the cdef_driver.h:668-:676
// precedent): the values the kernel-dispatch contract names. The per-kernel
// loop wrapper (svt_aom_dlf_kernel :171-:180) exits on
// EB_NoErrorFifoShutdown; the generic dispatcher's glue is parked
// (kerneldispatch.h:6-:13), so this is the DLF kernel's own sentinel.
enum EbErrorType {
    EB_ErrorNone = 0,
    EB_NoErrorFifoShutdown = static_cast<int>(0x80002034),
};

// EB_EIGHT_BIT (EbSvtAv1Formats.h:102).
constexpr std::int32_t kEbEightBit = 8;

// The recon pic descriptor the get_recon_pic callback returns
// (dlf_process.c:80-:85, :99-:100, :127-:128): EbPictureBufferDesc is
// opaque in the port; the plane buffers consumed at :138-:140 carry.
struct DlfReconPic {
    void* yBuffer;
    void* uBuffer;
    void* vBuffer;
};

// svt_aom_convert_pic_8bit_to_16bit (dlf_process.c:74-:77, :84-:85):
// (src8, dst16, subsampling_x, subsampling_y).
using ConvertPic8bitTo16bitFn = void (*)(void* src8, void* dst16, int subsamplingX, int subsamplingY);

// svt_aom_get_recon_pic (dlf_process.c:82-:83, :100, :128).
using GetReconPicFn = void (*)(void* pcsCtx, bool is16bit, DlfReconPic** reconOut);

// svt_av1_loop_filter_init (dlf_process.c:101): the landed
// deblock_driver::loopFilterInit takes carrier params (LfFrameParams +
// LfInfoN), not pcs - threaded as a callback.
using LoopFilterInitFn = void (*)(void* pcsCtx);

// svt_av1_pick_filter_level (dlf_process.c:102): the landed
// deblock_driver::pickFilterLevel takes DlfWalls + DeblockContext - threaded.
using PickFilterLevelFn = void (*)(void* enhancedPic, void* pcsCtx);

// picture_sse_calculations (dlf_process.c:105, :117): the landed
// deblock_driver::pictureSseCalculations takes DlfWalls + LfSearchPic.
using PictureSseFn = std::int64_t (*)(void* pcsCtx, void* reconBuffer, int plane);

// svt_av1_loop_filter_frame (dlf_process.c:114): the landed
// deblock_driver::loopFilterFrame takes buffers + strides.
using LoopFilterFrameFn = void (*)(void* reconBuffer, void* pcsCtx, int planeStart, int planeEnd);

// svt_aom_link_eb_to_aom_buffer_desc (dlf_process.c:132-:133).
using LinkEbToAomFn = void (*)(void* reconPic, void* frameToShow, int padRight, int padBottom, bool is16bit);

// svt_av1_loop_restoration_save_boundary_lines (dlf_process.c:134): the same
// shape as the cdef_driver SaveBoundaryLinesFn (cdef_driver.h:699); the
// landed restoration::loopRestorationSaveBoundaryLines takes SaverFrame/SaverCm.
using SaveBoundaryLinesFn = void (*)(void* frameToShow, void* cm, int flags);

// The DLF result post loop (dlf_process.c:155-:163): the FIFO handoff
// (svt_get_empty_object / svt_post_full_object) parks; the 0..total-1 walk
// with the segment index threads through the callback (the C7 rest-post
// precedent, cdef_driver RestSegmentPostFn).
using DlfResultPostFn = void (*)(void* pcsCtx, std::uint32_t segmentIndex);

struct DlfKernelWalls {
    // the EB_GET_FULL_OBJECT shutdown detection (dlf_process.c:65): named
    // deviation
    bool inputFifoShutdown;
    // the opaque pcs/ppcs/scs surface the iter consumes (dlf_process.c:67-:79)
    void* pcsCtx;
    bool is16bit;                 // :72 SVT_EFFECTIVE_IS_16BIT_PIPELINE(scs->is_16bit_pipeline)
    std::int32_t encoderBitDepth; // :73 scs->static_config.encoder_bit_depth (the effective
                                  // value; SVT_EFFECTIVE_BIT_DEPTH stays wall-side)
    bool picBypassEncdec;         // :79 pcs->pic_bypass_encdec
    int subsamplingX;             // :76-:77 scs->subsampling_x
    int subsamplingY;             // :76-:77 scs->subsampling_y
    void* enhancedPic;            // :74/:102/:142 pcs->ppcs->enhanced_pic
    void* inputFrame16bit;        // :75/:142 pcs->input_frame16bit
    // the SSE state (dlf_process.c:90-:92, :105, :117): pcs.h:398-:400
    std::int64_t zeroFiltSse;
    std::int64_t bestFiltSse;
    std::int32_t dlfDistDev;
    // the gate (dlf_process.c:94-:98)
    bool dlfEnableFlag;           // :94 ppcs->dlf_ctrls.enabled
    bool sbBasedDlf;              // :98 ppcs->dlf_ctrls.sb_based_dlf
    std::int32_t tileGroupCols;   // :95 ppcs->tile_group_cols
    std::int32_t tileGroupRows;   // :95 ppcs->tile_group_rows
    // the frame-header filter levels (dlf_process.c:104, :107-:110, :116,
    // :120): frm_hdr->loop_filter_params.filter_level (rw)
    std::int32_t filterLevel[4];
    // the pre-cdef prep (dlf_process.c:125-:147)
    bool enableRestoration;        // :131 ppcs->enable_restoration
    void* frameToShow;             // :130/:133-:134 cm->frame_to_show
    void* cm;                      // :130 pcs->ppcs->av1_cm
    int maxInputPadRight;          // :133 scs->max_input_pad_right
    int maxInputPadBottom;         // :133 scs->max_input_pad_bottom
    bool cdefLevelSeq;             // :137 scs->seq_header.cdef_level
    bool cdefLevelPpc;             // :137 pcs->ppcs->cdef_level
    // the plane buffers of the two candidate input pics
    // (dlf_process.c:142-:145): is_16bit selects the inputFrame16bit planes
    void* enhancedPicY;
    void* enhancedPicU;
    void* enhancedPicV;
    void* inputFrame16bitY;
    void* inputFrame16bitU;
    void* inputFrame16bitV;
    // the written cdef input pointers (dlf_process.c:138-:140, :143-:145)
    void* cdefInputRecon[3];
    void* cdefInputSource[3];
    // the cdef segment counters (dlf_process.c:149-:152)
    std::int32_t cdefSegmentColumnCount;  // scs->cdef_segment_column_count (read)
    std::int32_t cdefSegmentRowCount;     // scs->cdef_segment_row_count (read)
    std::int32_t cdefSegmentsColumnCount; // pcs (written)
    std::int32_t cdefSegmentsRowCount;    // pcs (written)
    std::int32_t cdefSegmentsTotalCount;  // pcs (written, uint16 truncation)
    std::int32_t totSegSearchedCdef;      // pcs (written 0)
    // the parked callees
    ConvertPic8bitTo16bitFn convertPic8bitTo16bit;
    GetReconPicFn getReconPic;
    LoopFilterInitFn loopFilterInit;
    PickFilterLevelFn pickFilterLevel;
    PictureSseFn pictureSse;
    LoopFilterFrameFn loopFilterFrame;
    LinkEbToAomFn linkEbToAom;
    SaveBoundaryLinesFn saveBoundaryLines;
    DlfResultPostFn dlfResultPost;
};

EbErrorType dlfKernelIter(DlfKernelWalls& w);

// dlf_process.c:171-:180: the kernel-thread wrapper. The EbThreadContext
// plumbing stays parked (the threading wall); the loop body - call iter
// until EB_NoErrorFifoShutdown - is the structure. The reference's void*
// thread return has no port counterpart (named deviation), the same shape
// as the cdef kernel wrapper (cdef_driver.h cdefKernelLoop).
using DlfKernelIterFn = EbErrorType (*)(DlfKernelWalls& walls);
void dlfKernelLoop(DlfKernelIterFn iterFn, DlfKernelWalls& walls);

} // namespace dlf_process
} // namespace l10_filters