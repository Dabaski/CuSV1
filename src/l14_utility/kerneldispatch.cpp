// l14_utility - kernel_dispatch.c pure data ops (A13, KD1).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/kernel_dispatch.c.
#include "kerneldispatch.h"

#include <cassert>
#include <cstring>

namespace l14_utility {

// svt_kernel_dispatcher_init - kernel_dispatch.c:19-:21 verbatim.
void svtKernelDispatcherInit(SvtKernelDispatcher* dispatcher) {
    std::memset(dispatcher, 0, sizeof(*dispatcher));
}

// svt_kernel_dispatcher_register - kernel_dispatch.c:23-:31 verbatim.
void svtKernelDispatcherRegister(SvtKernelDispatcher* dispatcher, SvtKernelIterFn iter_fn, void* context,
                                 EbFifo* input_fifo, const char* name) {
    assert(dispatcher->num_kernels < svtMaxKernels);
    SvtKernelDesc* desc = &dispatcher->kernels[dispatcher->num_kernels++];
    desc->iter_fn    = iter_fn;
    desc->context    = context;
    desc->input_fifo = input_fifo;
    desc->name       = name;
}

}  // namespace l14_utility
