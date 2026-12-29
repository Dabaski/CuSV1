#include "gpurt.h"

#include <nvrtc.h>

#include <stdexcept>
#include <mutex>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace gpurt {

namespace {

std::mutex g_ptxCacheMutex;
std::unordered_map<std::string, std::string> g_ptxCache;

[[noreturn]] void throwCuda(const char* what, CUresult rc) {
    throw std::runtime_error(std::string(what) + " (CUresult " +
                             std::to_string(static_cast<int>(rc)) + ")");
}

[[noreturn]] void throwNvrtc(const char* what, nvrtcResult rc) {
    throw std::runtime_error(std::string(what) + " (NVRTC " +
                             std::to_string(static_cast<int>(rc)) + ")");
}

// One adopted external-context scope. The stack is thread-local: one scope
// per calling thread, restored LIFO.
struct ExternalFrame {
    CUcontext prevCurrent = nullptr;
    CUcontext external = nullptr;
    CUstream externalStream = nullptr;
};

thread_local std::vector<ExternalFrame> g_externalScopes;

#ifdef _WIN32
// On a CPU-only CI runner nvcuda.dll (the NVIDIA driver) is absent.
// av1_gpurt is delay-loaded against it (see CMakeLists.txt); probe with
// LoadLibrary before any CUDA entry point is touched so deviceCount() can
// report 0 and tests can print their SKIP lines instead of failing at load.
bool cudaDriverAvailable() {
    static const HMODULE handle = LoadLibraryW(L"nvcuda.dll");
    return handle != nullptr;
}
#endif

// Returns the top adopted external context (nullptr when none is installed).
CUcontext currentExternal() {
    if (g_externalScopes.empty()) {
        return nullptr;
    }
    return g_externalScopes.back().external;
}

// Returns the stream of the top adopted external scope (nullptr when none is
// installed or when the adopted context carries no stream).
CUstream currentExternalStream() {
    if (g_externalScopes.empty()) {
        return nullptr;
    }
    return g_externalScopes.back().externalStream;
}

}  // namespace

CUcontext context() {
    if (CUcontext ext = currentExternal(); ext != nullptr) {
        return ext;
    }
#ifdef _WIN32
    if (!cudaDriverAvailable()) {
        throw std::runtime_error("CUDA driver nvcuda.dll is not available");
    }
#endif
    static const CUcontext ctx = []() {
        CUdevice dev = 0;
        CUcontext c = nullptr;
        if (cuInit(0) != CUDA_SUCCESS) {
            throw std::runtime_error("cuInit failed");
        }
        if (cuDeviceGet(&dev, 0) != CUDA_SUCCESS) {
            throw std::runtime_error("cuDeviceGet failed");
        }
        if (cuCtxCreate(&c, CU_CTX_SCHED_AUTO, dev) != CUDA_SUCCESS) {
            throw std::runtime_error("cuCtxCreate failed");
        }
        return c;
    }();
    return ctx;
}

int deviceCount() {
#ifdef _WIN32
    if (!cudaDriverAvailable()) {
        return 0;
    }
#endif
    if (cuInit(0) != CUDA_SUCCESS) {
        return 0;
    }
    int count = 0;
    if (cuDeviceGetCount(&count) != CUDA_SUCCESS) {
        return 0;
    }
    return count;
}

void synchronize() {
#ifdef _WIN32
    if (!cudaDriverAvailable()) {
        throw std::runtime_error("CUDA driver nvcuda.dll is not available");
    }
#endif
    CUstream stream = currentExternalStream();
    if (stream != nullptr) {
        const CUresult rc = cuStreamSynchronize(stream);
        if (rc != CUDA_SUCCESS) {
            throwCuda("cuStreamSynchronize failed", rc);
        }
    } else {
        const CUresult rc = cuCtxSynchronize();
        if (rc != CUDA_SUCCESS) {
            throwCuda("cuCtxSynchronize failed", rc);
        }
    }
}

GpuContext::GpuContext() {
    (void)context();
}

GpuContext::GpuContext(CUcontext externalCtx, CUstream externalStream) {
    if (externalCtx == nullptr) {
        throw std::invalid_argument("GpuContext: external context must not be null");
    }
    CUcontext prev = nullptr;
    if (cuCtxGetCurrent(&prev) != CUDA_SUCCESS) {
        prev = nullptr;
    }
    g_externalScopes.push_back({prev, externalCtx, externalStream});
    ownsAdoption_ = true;
    // Make the adopted context the calling thread's current context so
    // DeviceBuffer, Kernel and launch paths observe it.
    if (cuCtxSetCurrent(externalCtx) != CUDA_SUCCESS) {
        g_externalScopes.pop_back();
        ownsAdoption_ = false;
        throw std::runtime_error("cuCtxSetCurrent failed for the adopted external context");
    }
}

GpuContext::~GpuContext() {
    if (!ownsAdoption_) {
        return;
    }
    ExternalFrame frame = g_externalScopes.back();
    g_externalScopes.pop_back();
    // Restore the thread's previous current context. The adopted context is
    // NOT destroyed here: the caller owns it.
    cuCtxSetCurrent(frame.prevCurrent);
}

DeviceBuffer::DeviceBuffer(std::size_t bytes) {
    (void)context();
    const CUresult rc = cuMemAlloc(&ptr_, bytes);
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuMemAlloc failed", rc);
    }
}

DeviceBuffer::~DeviceBuffer() {
    if (ptr_ != 0) {
        cuMemFree(ptr_);
    }
}

void DeviceBuffer::uploadFrom(const void* host, std::size_t bytes) {
    const CUresult rc = cuMemcpyHtoD(ptr_, host, bytes);
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuMemcpyHtoD failed", rc);
    }
}

void DeviceBuffer::downloadTo(void* host, std::size_t bytes) {
    const CUresult rc = cuMemcpyDtoH(host, ptr_, bytes);
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuMemcpyDtoH failed", rc);
    }
}

Kernel::Kernel(const std::string& ptx, const std::string& entryName) {
    (void)context();
    CUresult rc = cuModuleLoadData(&module_, ptx.c_str());
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuModuleLoadData failed", rc);
    }
    rc = cuModuleGetFunction(&fn_, module_, entryName.c_str());
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuModuleGetFunction failed", rc);
    }
}

Kernel::~Kernel() {
    if (module_ != nullptr) {
        cuModuleUnload(module_);
    }
}

void Kernel::launch(unsigned gridX, unsigned gridY, unsigned blockX, unsigned blockY,
                    void** args) {
    const CUresult rc = cuLaunchKernel(fn_, gridX, gridY, 1, blockX, blockY, 1, 0, nullptr,
                                       args, nullptr);
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuLaunchKernel failed", rc);
    }
    const CUresult sync = cuCtxSynchronize();
    if (sync != CUDA_SUCCESS) {
        throwCuda("cuCtxSynchronize failed", sync);
    }
}

void Kernel::launchAsync(unsigned gridX, unsigned gridY, unsigned blockX, unsigned blockY,
                         void** args) {
    const CUresult rc = cuLaunchKernel(fn_, gridX, gridY, 1, blockX, blockY, 1, 0,
                                       currentExternalStream(), args, nullptr);
    if (rc != CUDA_SUCCESS) {
        throwCuda("cuLaunchKernel failed", rc);
    }
}

std::vector<std::string> ptxEntryNames(const std::string& ptx) {
    std::vector<std::string> names;
    std::size_t pos = 0;
    const std::string marker = ".entry ";
    while ((pos = ptx.find(marker, pos)) != std::string::npos) {
        pos += marker.size();
        const std::size_t end = ptx.find('(', pos);
        if (end != std::string::npos && end > pos) {
            names.push_back(ptx.substr(pos, end - pos));
        }
    }
    return names;
}

std::optional<std::string> compileToPtx(const std::string& source, const std::string& arch) {
    const std::string cacheKey = arch + "|" + source;
    {
        std::lock_guard<std::mutex> lock(g_ptxCacheMutex);
        const auto cached = g_ptxCache.find(cacheKey);
        if (cached != g_ptxCache.end()) {
            return cached->second;
        }
    }
    nvrtcProgram prog{};
    if (nvrtcCreateProgram(&prog, source.c_str(), "kernel.cu", 0, nullptr, nullptr) !=
        NVRTC_SUCCESS) {
        return std::nullopt;
    }

    const std::string gpuArch = "--gpu-architecture=" + arch;
    const char* opts[] = {gpuArch.c_str()};
    const nvrtcResult rc = nvrtcCompileProgram(prog, 1, opts);
    if (rc != NVRTC_SUCCESS) {
        std::size_t logSize = 0;
        nvrtcGetProgramLogSize(prog, &logSize);
        std::string log(logSize, '\0');
        if (logSize > 0) {
            nvrtcGetProgramLog(prog, log.data());
        }
        nvrtcDestroyProgram(&prog);
        (void)rc;
        fprintf(stderr, "NVRTC compile failed:\n%s\n", log.c_str());
        return std::nullopt;
    }

    std::size_t ptxSize = 0;
    nvrtcGetPTXSize(prog, &ptxSize);
    std::string ptx(ptxSize, '\0');
    nvrtcGetPTX(prog, ptx.data());
    nvrtcDestroyProgram(&prog);
    {
        std::lock_guard<std::mutex> lock(g_ptxCacheMutex);
        g_ptxCache.emplace(cacheKey, ptx);
    }
    return ptx;
}

std::size_t ptxCacheSize() {
    std::lock_guard<std::mutex> lock(g_ptxCacheMutex);
    return g_ptxCache.size();
}

}  // namespace gpurt
