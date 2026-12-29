#pragma once

#include <cuda.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gpurt {

std::optional<std::string> compileToPtx(const std::string& source, const std::string& arch);

// Number of distinct successfully compiled (source, architecture) entries
// currently retained in the process-level NVRTC PTX cache.
std::size_t ptxCacheSize();

std::vector<std::string> ptxEntryNames(const std::string& ptx);

int deviceCount();

// Synchronize the active work: the adopted external stream when one is in
// scope, otherwise the process-wide self-owned context. Used at explicit
// batch/frame boundaries by async launch callers.
void synchronize();

// The CUcontext the buffer/kernel/launch API operates on. Returns the
// externally-adopted context when a GpuContext(externalCtx) is in scope,
// otherwise the process-wide static self-created context (created once on
// first use). The static self-created context is used only when no external
// context is installed.
CUcontext context();

class GpuContext {
public:
    // Default (self-owned) constructor: binds the process-wide static
    // self-created CUDA context used by DeviceBuffer, Kernel and the launch
    // paths. No ownership is transferred: the static context is intentionally
    // process-wide and is never destroyed. No behavior change vs. the
    // pre-adoption implementation.
    GpuContext();

    // External-context (non-owning) constructor: adopts an externally-owned
    // CUcontext. This object owns nothing - it does NOT call cuCtxCreate or
    // cuCtxDestroy for the adopted context, and it must never destroy it:
    // the caller owns the adopted context (and the stream) for the caller's
    // own lifetime. During the scope the calling thread's current context is
    // switched to externalCtx (so DeviceBuffer, Kernel and launch paths
    // observe it) and is restored to the previous current context on
    // destruction. externalStream, when non-null, is the CUstream that
    // Kernel::launchAsync launches on; when null, launchAsync uses the
    // default (legacy) stream.
    explicit GpuContext(CUcontext externalCtx, CUstream externalStream = nullptr);

    ~GpuContext();
    GpuContext(const GpuContext&) = delete;
    GpuContext& operator=(const GpuContext&) = delete;

private:
    // True only when this object pushed an adoption frame (external ctor).
    // The default ctor leaves this false and performs no stack push/restore.
    bool ownsAdoption_ = false;
};

class DeviceBuffer {
public:
    explicit DeviceBuffer(std::size_t bytes);
    ~DeviceBuffer();
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;

    void uploadFrom(const void* host, std::size_t bytes);
    void downloadTo(void* host, std::size_t bytes);
    CUdeviceptr get() const { return ptr_; }

private:
    CUdeviceptr ptr_ = 0;
};

class Kernel {
public:
    Kernel(const std::string& ptx, const std::string& entryName);
    ~Kernel();
    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    // Default synchronous launch: launches on the default (legacy) stream and
    // calls cuCtxSynchronize before returning. Unchanged from the
    // pre-adoption implementation.
    void launch(unsigned gridX, unsigned gridY, unsigned blockX, unsigned blockY,
                void** args);

    // Asynchronous launch: launches on the stream of the active context
    // (the adopted external stream, or the default (legacy) stream when no
    // external context is installed) and does NOT call cuCtxSynchronize. The
    // per-launch sync lives only on the default synchronous launch path.
    // Contract: the caller owns the launch's completion. After launchAsync
    // returns, the kernel may still be in flight; the caller must ensure
    // completion (e.g. cuStreamSynchronize on the launch stream, or the
    // default-path launch/download) before observing results.
    void launchAsync(unsigned gridX, unsigned gridY, unsigned blockX, unsigned blockY,
                     void** args);

private:
    CUmodule module_ = nullptr;
    CUfunction fn_ = nullptr;
};

}  // namespace gpurt
