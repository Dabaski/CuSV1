// l14_utility - the kernel_dispatch surface (A13, KD1): the single-thread
// kernel dispatcher's function-pointer table shapes and the pure data ops.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/kernel_dispatch.{h,cpp};
// CONFIG_SINGLE_THREAD_KERNEL = 1 is the vendored default (EbConfigMacros.h
// :74-:76), so the whole file is live surface.
// PARKED named (the dispatch glue): svt_kernel_dispatcher_run
// (kernel_dispatch.c:33-:49) - reads fifo->first_ptr via
// svt_fifo_has_items_st (sys_resource_manager.c:956-:959), the
// sys_resource_manager EbFifo wall (A10); and svt_create_kernel_or_thread
// (kernel_dispatch.c:51-:67) - the OS thread wall (svt_create_thread,
// svt_threads.c:181) + EB_ADD_MEM + EbThreadContext; and the 16
// svt_*_kernel_iter declarations (kernel_dispatch.h:98-:113) - the
// pipeline kernel bodies.
#pragma once

#include <cstdint>

namespace l14_utility {

// EbErrorType mirror (API/EbSvtAv1.h:122-:141): the values the dispatch
// contract names (kernel_dispatch.h:30-:32).
enum EbErrorType {
    EB_ErrorNone = 0,
    EB_NoErrorFifoShutdown = static_cast<int>(0x80002034),
};

// EbFifo - the sys_resource_manager wall (A10): forward-declared, the
// dispatcher stores the pointer only.
struct EbFifo;

// SvtKernelIterFn - kernel_dispatch.h:34 verbatim: executes exactly one
// iteration of a kernel's main loop.
//   EB_ErrorNone           - processed one item successfully
//   EB_NoErrorFifoShutdown - shutdown signal received, kernel should exit
typedef EbErrorType (*SvtKernelIterFn)(void* context);

// SVT_MAX_KERNELS - kernel_dispatch.h:39.
constexpr std::uint32_t svtMaxKernels = 32;

// SvtKernelDesc - kernel_dispatch.h:41-:46 verbatim fields.
struct SvtKernelDesc {
    SvtKernelIterFn iter_fn;    // single-iteration function
    void*           context;    // kernel-specific context (EbThreadContext->priv)
    EbFifo*         input_fifo; // primary input FIFO - dispatcher checks this for pending items
    const char*     name;       // debug name
};

// SvtKernelDispatcher - kernel_dispatch.h:52-:56 verbatim fields.
struct SvtKernelDispatcher {
    SvtKernelDesc kernels[svtMaxKernels];
    std::uint32_t num_kernels;
    bool          active; // true when single-thread dispatch mode is enabled
};

// svt_kernel_dispatcher_init - kernel_dispatch.c:19-:21 verbatim: zeroes
// everything, sets active=false.
void svtKernelDispatcherInit(SvtKernelDispatcher* dispatcher);

// svt_kernel_dispatcher_register - kernel_dispatch.c:23-:31 verbatim.
// Call in pipeline order (stage 0 first, stage 15 last).
void svtKernelDispatcherRegister(SvtKernelDispatcher* dispatcher, SvtKernelIterFn iter_fn, void* context,
                                 EbFifo* input_fifo, const char* name);

}  // namespace l14_utility
