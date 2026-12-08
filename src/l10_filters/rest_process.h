#pragma once

#include <restoration.h>

#include <cstdint>

// W23/A8 Slice E2: the rest_process.c rest_context ctor/dctor (:55-:135) +
// the kernel-thread loop wrapper (:505-:514). coverage-only: nothing wires
// into the emission path.
//
// The ctor HAS aligned-alloc walls to thread (the CdefContext-ctor class -
// unlike the slice-D dlf ctor, which is entirely threading/FIFO plumbing):
// EB_NEW trial_frame_rst (:115) + EB_NEW org_rec_frame (:117) +
// EB_MALLOC_ALIGNED rst_tmpbuf (:130). The alloc/free walls thread as
// callbacks; the parked surface (named): the EB_CALLOC_ARRAY(context_ptr, 1)
// (:78) - the port's context is the caller-owned RestContextWalls carrier
// (the slice-D dlf ctor precedent); the thread_ctx->priv/dctor wiring
// (:79-:80) + the three svt_system_resource FIFO getters (:83-:88) -
// FIFO/threading plumbing; the enable_restoration/enable_sg derivation
// (:91-:101) - landed in l16_rdo/mode_config.cpp:2643-:2781, l10 does not
// link l16 (the SYM1 wb-trio precedent), so the derived gates thread as value
// fields; EB_FREE_ARRAY(obj) (dctor :65) - the caller owns the carrier.

namespace l10_filters {
namespace rest_process {

// EbErrorType mirror (API/EbSvtAv1.h:122-:141; the cdef_driver.h/dlf_process.h
// precedent): the values the kernel-dispatch contract names.
enum EbErrorType {
    EB_ErrorNone = 0,
    EB_NoErrorFifoShutdown = static_cast<int>(0x80002034),
};

// EB_EIGHT_BIT (EbSvtAv1Formats.h:102) / EB_SIXTEEN_BIT (:105).
constexpr std::int32_t kEbEightBit = 8;
constexpr std::int32_t kEbSixteenBit = 16;

// RESTORATION_TMPBUF_SIZE (restoration.h:154) = SGRPROJ_TMPBUF_SIZE (:87) =
// RESTORATION_UNITPELS_MAX * 2 * sizeof(int32_t) = 406 * 398 * 8.
constexpr std::int32_t kRestorationTmpbufSize =
    restoration::restorationUnitpelsMax * 2 * static_cast<std::int32_t>(sizeof(std::int32_t));

// The init-data surface of the picture-buffer ctor (rest_process.c:104-:113).
// buffer_enable_mask (PICTURE_BUFFER_DESC_FULL_MASK, pic_buffer_desc.h:28),
// border (AOM_RESTORATION_FRAME_BORDER 32, restoration.h:29) and split_mode
// (false, :112) are constants and do not ride the carrier.
struct RestPicInitData {
    std::uint16_t maxWidth;   // (uint16_t)scs->max_input_luma_width (:107)
    std::uint16_t maxHeight;  // :108
    std::int32_t bitDepth;    // is_16bit ? EB_SIXTEEN_BIT : EB_EIGHT_BIT (:109)
    std::int32_t colorFormat; // config->encoder_color_format (:110)
    bool is16bitPipeline;     // :113
};

// PicBufferCtorFn: the EB_NEW svt_picture_buffer_desc_ctor wall (:115, :117).
using PicBufferCtorFn = void* (*)(const RestPicInitData* init);
// SetBitDepthFn: the :122/:124 bit_depth override.
using SetBitDepthFn = void (*)(void* pic, std::int32_t bitDepth);
// AllocAlignedFn: the EB_MALLOC_ALIGNED wall (:130).
using AllocAlignedFn = void* (*)(std::int32_t size);
// PicBufferDtorFn / FreeAlignedFn: the EB_DELETE (:58, :62) /
// EB_FREE_ALIGNED (:64) walls.
using PicBufferDtorFn = void (*)(void* pic);
using FreeAlignedFn = void (*)(void* ptr);

// RestContextWalls: the rest_context ctor/dctor walls (rest_process.c:55-:135).
struct RestContextWalls {
    // the ctor inputs
    bool is16bit;                   // SVT_EFFECTIVE_IS_16BIT_PIPELINE (:90)
    bool useBoundariesInRestSearch; // scs->use_boundaries_in_rest_search (:116)
    std::uint16_t maxInputLumaWidth;  // :107
    std::uint16_t maxInputLumaHeight; // :108
    std::int32_t encoderColorFormat;  // :110
    bool enableRestoration;         // the :91-:97 derivation, threaded as a value
    bool enableSg;                  // the :99-:101 derivation, threaded as a value
    // the written context surface
    void* trialFrameRst; // :115 (rw)
    void* orgRecFrame;   // :117/:119 (rw)
    void* rstTmpbuf;     // :127/:130 (rw)
    // the walls
    PicBufferCtorFn picBufferCtor; // EB_NEW (:115, :117)
    SetBitDepthFn setBitDepth;     // the :122/:124 override
    AllocAlignedFn allocAligned;   // EB_MALLOC_ALIGNED (:130)
    PicBufferDtorFn picBufferDtor; // EB_DELETE (:58, :62)
    FreeAlignedFn freeAligned;     // EB_FREE_ALIGNED (:64)
};

// svt_aom_rest_context_ctor (rest_process.c:71-:135). The reference never
// checks the alloc walls for failure (it returns EB_ErrorNone unconditionally,
// :134); the port mirrors that.
EbErrorType restContextCtor(RestContextWalls& w);

// rest_context_dctor (rest_process.c:55-:66). EB_DELETE's null guard
// (object.h:82-:86) keeps the picture dtor away on a null pointer;
// EB_FREE_ALIGNED/_aligned_free(NULL) is a no-op (svt_malloc.h:305-:308), so
// the tmpbuf free runs unconditionally. EB_DELETE does not null the pointer
// (object.h:48-:53), so the port does not either.
void restContextDctor(RestContextWalls& w);

// svt_aom_rest_kernel (rest_process.c:505-:514): the kernel-thread wrapper.
// The EbThreadContext plumbing parks; the loop body - call the iter until
// EB_NoErrorFifoShutdown - is the structure (the cdefKernelLoop/dlfKernelLoop
// precedent). svt_aom_rest_kernel_iter itself (the FIFO/mutex/pcs unpack) is
// a separate parked surface; the priv it takes is opaque to this span.
using RestKernelIterFn = EbErrorType (*)(void* priv);
void restKernelLoop(RestKernelIterFn iterFn, void* priv);

} // namespace rest_process
} // namespace l10_filters