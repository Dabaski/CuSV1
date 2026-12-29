#pragma once

#include <cstdint>

#include "pixels.h"

namespace pipeline {

// Details of one GPU-executed 64x64 all-intra block, needed by the host
// entropy writer.
struct GpuIntra64Info {
    int mode = 0;
    int angleDelta = 0;
    int txType = 0;
    std::uint16_t eob = 0;
    double uploadMs = 0.0;
    double downloadMs = 0.0;
    double kernelMs = 0.0;
    double totalMs = 0.0;
};

// True when this build was compiled with AV1_ENABLE_GPU_64X64.
bool gpuIntra64x64Compiled();

// Warm the process NVRTC PTX cache with the five GPU64 kernel sources.
// Returns false if not compiled in or a kernel fails to compile/appear.
bool precompileGpuIntra64();

// Experimental 64x64 all-intra (monochrome luma) GPU path. Host mode decision
// is preserved. Returns false when the compile-time option is absent or no
// CUDA device is available; the caller then uses the host path.
bool encodeFrameAuto64x64Gpu(const pixels::Plane& src, pixels::Plane& recon,
                               std::int32_t* coeffs, std::uint8_t* modes,
                               std::int32_t qindex, GpuIntra64Info* info);

}  // namespace pipeline
