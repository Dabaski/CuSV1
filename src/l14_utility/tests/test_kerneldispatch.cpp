// kernel_dispatch surface (KD1). Independent oracles.
#include <doctest.h>
#include <kerneldispatch.h>

#include <cstring>
#include <string>

using l14_utility::EbErrorType;
using l14_utility::EB_ErrorNone;
using l14_utility::EB_NoErrorFifoShutdown;
using l14_utility::svtMaxKernels;
using l14_utility::SvtKernelDesc;
using l14_utility::SvtKernelDispatcher;
using l14_utility::SvtKernelIterFn;
using l14_utility::svtKernelDispatcherInit;
using l14_utility::svtKernelDispatcherRegister;

// SVT_MAX_KERNELS is 32 (kernel_dispatch.h:39).
TEST_CASE("svtMaxKernels is 32") {
    CHECK(svtMaxKernels == 32);
    // The dispatcher table has exactly 32 slots.
    CHECK(sizeof(SvtKernelDispatcher::kernels) / sizeof(SvtKernelDesc) == 32);
}

// The dispatch contract values (kernel_dispatch.h:30-:32) mirror
// EbSvtAv1.h:122-:141.
TEST_CASE("EbErrorType mirror values") {
    CHECK(EB_ErrorNone == 0);
    CHECK(EB_NoErrorFifoShutdown == static_cast<int>(0x80002034));
}

// The typedef shape: a real one-iteration function assigns to
// SvtKernelIterFn and dispatches through the stored pointer.
static EbErrorType realIterFn(void* context) {
    (void)context;
    return EB_ErrorNone;
}

static EbErrorType shutdownIterFn(void* context) {
    (void)context;
    return EB_NoErrorFifoShutdown;
}

TEST_CASE("SvtKernelIterFn dispatches through the stored pointer") {
    SvtKernelIterFn fn = realIterFn;
    CHECK(fn(nullptr) == EB_ErrorNone);
    fn = shutdownIterFn;
    CHECK(fn(nullptr) == EB_NoErrorFifoShutdown);
}

// init zeroes everything (kernel_dispatch.c:19-:21): num_kernels == 0,
// active == false, and ALL 32 slots' fields are zeroed.
TEST_CASE("svtKernelDispatcherInit zeroes all 32 slots") {
    SvtKernelDispatcher d;
    // Poison the dispatcher with 0xFF first so a no-op init is caught.
    std::memset(&d, 0xFF, sizeof(d));
    svtKernelDispatcherInit(&d);
    CHECK(d.num_kernels == 0);
    CHECK(d.active == false);
    for (std::uint32_t i = 0; i < svtMaxKernels; ++i) {
        CHECK(d.kernels[i].iter_fn == nullptr);
        CHECK(d.kernels[i].context == nullptr);
        CHECK(d.kernels[i].input_fifo == nullptr);
        CHECK(d.kernels[i].name == nullptr);
    }
}

// register fills slots in pipeline order (stage 0 first) and increments
// num_kernels (kernel_dispatch.c:23-:31).
TEST_CASE("svtKernelDispatcherRegister fills slots in order") {
    SvtKernelDispatcher d;
    svtKernelDispatcherInit(&d);
    // EbFifo is incomplete (the sys_resource_manager wall): the port
    // stores the pointer only, so the test uses dummy buffers cast to
    // EbFifo*.
    int ctxA = 0, ctxB = 0, ctxC = 0;
    static char fifoBufA = 0, fifoBufB = 0, fifoBufC = 0;
    auto* fifoA = reinterpret_cast<l14_utility::EbFifo*>(&fifoBufA);
    auto* fifoB = reinterpret_cast<l14_utility::EbFifo*>(&fifoBufB);
    auto* fifoC = reinterpret_cast<l14_utility::EbFifo*>(&fifoBufC);
    svtKernelDispatcherRegister(&d, realIterFn, &ctxA, fifoA, "stage0");
    svtKernelDispatcherRegister(&d, shutdownIterFn, &ctxB, fifoB, "stage1");
    svtKernelDispatcherRegister(&d, realIterFn, &ctxC, fifoC, "stage2");
    CHECK(d.num_kernels == 3);
    CHECK(d.kernels[0].iter_fn == realIterFn);
    CHECK(d.kernels[0].context == &ctxA);
    CHECK(d.kernels[0].input_fifo == fifoA);
    CHECK(d.kernels[0].name == std::string("stage0"));
    CHECK(d.kernels[1].iter_fn == shutdownIterFn);
    CHECK(d.kernels[1].context == &ctxB);
    CHECK(d.kernels[1].input_fifo == fifoB);
    CHECK(d.kernels[1].name == std::string("stage1"));
    CHECK(d.kernels[2].iter_fn == realIterFn);
    CHECK(d.kernels[2].context == &ctxC);
    CHECK(d.kernels[2].input_fifo == fifoC);
    CHECK(d.kernels[2].name == std::string("stage2"));
}

// Boundary band: exactly 32 registrations fill every slot (the register
// assert guards num_kernels < SVT_MAX_KERNELS; in Release NDEBUG it is a
// no-op, so the 33rd registration is out of contract and untested).
TEST_CASE("svtKernelDispatcherRegister fills the full 32-slot table") {
    SvtKernelDispatcher d;
    svtKernelDispatcherInit(&d);
    int ctx[32];
    static char fifoBufs[32];
    for (std::uint32_t i = 0; i < svtMaxKernels; ++i) {
        svtKernelDispatcherRegister(&d, realIterFn, &ctx[i],
                                    reinterpret_cast<l14_utility::EbFifo*>(&fifoBufs[i]), "stage");
    }
    CHECK(d.num_kernels == 32);
    for (std::uint32_t i = 0; i < svtMaxKernels; ++i) {
        CHECK(d.kernels[i].iter_fn == realIterFn);
        CHECK(d.kernels[i].context == &ctx[i]);
        CHECK(d.kernels[i].input_fifo == reinterpret_cast<l14_utility::EbFifo*>(&fifoBufs[i]));
        CHECK(d.kernels[i].name == std::string("stage"));
    }
}
