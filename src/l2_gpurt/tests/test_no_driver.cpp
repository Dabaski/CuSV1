// No-driver behavior of av1_gpurt. This executable is launched by
// tools/ci/run_without_nvcuda.ps1 in a private directory containing an invalid
// nvcuda.dll, so the real GPU driver is not used.
#include <cstdio>
#include <exception>
#include <string>

#include "gpurt.h"

int main() {
    const int count = gpurt::deviceCount();
    std::printf("deviceCount=%d\n", count);
    if (count != 0) {
        std::printf("FAIL: deviceCount() returned %d without a loadable nvcuda.dll\n", count);
        return 1;
    }

    const std::string documented = "CUDA driver nvcuda.dll is not available";
    bool contextOk = false;
    try {
        (void)gpurt::context();
    } catch (const std::exception& e) {
        std::printf("context_error=%s\n", e.what());
        contextOk = (documented == e.what());
    }
    if (!contextOk) {
        std::printf("FAIL: gpurt::context() did not fail with the documented error\n");
        return 2;
    }

    bool gpuContextOk = false;
    try {
        gpurt::GpuContext context;
        (void)context;
    } catch (const std::exception& e) {
        std::printf("gpucontext_error=%s\n", e.what());
        gpuContextOk = (documented == e.what());
    }
    if (!gpuContextOk) {
        std::printf("FAIL: default gpurt::GpuContext did not fail with the documented error\n");
        return 3;
    }

    std::printf("PASS: deviceCount()=0 and context creation reports the documented error without nvcuda.dll\n");
    return 0;
}
