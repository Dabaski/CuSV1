#include <doctest.h>
#include <gpurt.h>

TEST_CASE("nvrtc compiles a trivial kernel to ptx for pascal") {
    const std::string src =
        "extern \"C\" __global__ void add(const int* a, int* b, int n) {\n"
        "  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
        "  if (i < n) b[i] = a[i] + 1;\n"
        "}\n";
    std::optional<std::string> ptx = gpurt::compileToPtx(src, "compute_61");
    REQUIRE(ptx.has_value());
}

TEST_CASE("ptx exposes one entry point for the add kernel") {
    const std::string src =
        "extern \"C\" __global__ void add(const int* a, int* b, int n) {\n"
        "  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
        "  if (i < n) b[i] = a[i] + 1;\n"
        "}\n";
    const std::optional<std::string> ptx = gpurt::compileToPtx(src, "compute_61");
    REQUIRE(ptx.has_value());
    CHECK(gpurt::ptxEntryNames(*ptx).size() == 1);
}

TEST_CASE("compileToPtx caches identical source and architecture") {
    const std::string src =
        "extern \"C\" __global__ void cache_probe(int* out) { out[0] = 7; }\n";
    const std::size_t before = gpurt::ptxCacheSize();
    const auto first = gpurt::compileToPtx(src, "compute_61");
    REQUIRE(first.has_value());
    const std::size_t afterFirst = gpurt::ptxCacheSize();
    CHECK(afterFirst == before + 1);
    const auto second = gpurt::compileToPtx(src, "compute_61");
    REQUIRE(second.has_value());
    CHECK(*first == *second);
    CHECK(gpurt::ptxCacheSize() == afterFirst);
}

TEST_CASE("add kernel executes on the gpu") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    const int n = 4;
    const int inData[4] = {1, 2, 3, 4};
    int outData[4] = {0, 0, 0, 0};
    gpurt::DeviceBuffer inBuf(sizeof(inData));
    gpurt::DeviceBuffer outBuf(sizeof(outData));
    inBuf.uploadFrom(inData, sizeof(inData));

    const std::string src =
        "extern \"C\" __global__ void add(const int* a, int* b, int n) {\n"
        "  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
        "  if (i < n) b[i] = a[i] + 1;\n"
        "}\n";
    const std::string ptx = *gpurt::compileToPtx(src, "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    CUdeviceptr din = inBuf.get();
    CUdeviceptr dout = outBuf.get();
    int dn = n;
    void* args[] = {&din, &dout, &dn};
    k.launch(1, 1, 4, 1, args);

    outBuf.downloadTo(outData, sizeof(outData));
    CHECK(outData[3] == 5);
}

TEST_CASE("external context mode: gpurt::context() adopts and restores the static context") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    const CUcontext selfCtx = gpurt::context();
    CUdevice dev = 0;
    cuDeviceGet(&dev, 0);
    CUcontext extCtx = nullptr;
    REQUIRE(cuCtxCreate(&extCtx, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, 0) == CUDA_SUCCESS);
    // Undo cuCtxCreate's side effect so the adoption scope records the static context.
    cuCtxSetCurrent(selfCtx);

    CUcontext cur = nullptr;
    {
        gpurt::GpuContext adopt(extCtx, extStream);
        cuCtxGetCurrent(&cur);
        CHECK(cur == extCtx);
        CHECK(gpurt::context() == extCtx);
    }

    cuCtxGetCurrent(&cur);
    CHECK(cur == selfCtx);
    CHECK(gpurt::context() == selfCtx);

    cuStreamDestroy(extStream);
    cuCtxDestroy(extCtx);
}
TEST_CASE("launchAsync: launches through the adopted stream without a per-launch sync") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    const CUcontext selfCtx = gpurt::context();
    CUdevice dev = 0;
    cuDeviceGet(&dev, 0);
    CUcontext extCtx = nullptr;
    REQUIRE(cuCtxCreate(&extCtx, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, 0) == CUDA_SUCCESS);
    cuCtxSetCurrent(selfCtx);

    {
        gpurt::GpuContext adopt(extCtx, extStream);
        const int n = 4;
        const int inData[4] = {1, 2, 3, 4};
        int outData[4] = {0, 0, 0, 0};
        const std::string src =
            "extern \"C\" __global__ void add(const int* a, int* b, int n) {\n"
            "  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
            "  if (i < n) b[i] = a[i] + 1;\n"
            "}\n";
        const std::string ptx = *gpurt::compileToPtx(src, "compute_61");
        const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
        gpurt::Kernel k(ptx, entry);

        gpurt::DeviceBuffer inBuf(sizeof(inData));
        gpurt::DeviceBuffer outBuf(sizeof(outData));
        inBuf.uploadFrom(inData, sizeof(inData));

        CUdeviceptr din = inBuf.get();
        CUdeviceptr dout = outBuf.get();
        int dn = n;
        void* args[] = {&din, &dout, &dn};
        k.launchAsync(1, 1, 4, 1, args);

        // Contract: the caller syncs the launch stream before observing results.
        REQUIRE(cuStreamSynchronize(extStream) == CUDA_SUCCESS);
        outBuf.downloadTo(outData, sizeof(outData));
        CHECK(outData[3] == 5);
    }

    cuStreamDestroy(extStream);
    cuCtxDestroy(extCtx);
}

TEST_CASE("launchAsync does NOT call cuCtxSynchronize (spin kernel still in flight)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    const CUcontext selfCtx = gpurt::context();
    CUdevice dev = 0;
    cuDeviceGet(&dev, 0);
    CUcontext extCtx = nullptr;
    REQUIRE(cuCtxCreate(&extCtx, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, 0) == CUDA_SUCCESS);
    cuCtxSetCurrent(selfCtx);

    {
        gpurt::GpuContext adopt(extCtx, extStream);
        const std::string src =
            "extern \"C\" __global__ void spin(unsigned long long cycles) {\n"
            "  unsigned long long t0 = clock64();\n"
            "  while (clock64() - t0 < cycles) {}\n"
            "}\n";
        const std::string ptx = *gpurt::compileToPtx(src, "compute_61");
        const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
        gpurt::Kernel k(ptx, entry);

        unsigned long long cycles = 600000000ULL;  // ~0.3 s at 1.8 GHz
        void* args[] = {&cycles};
        k.launchAsync(1, 1, 1, 1, args);

        // If launchAsync called cuCtxSynchronize internally, the spin kernel
        // would have completed before this query ran and the result would be
        // CUDA_SUCCESS. A non-syncing launchAsync leaves the stream busy.
        const CUresult q = cuStreamQuery(extStream);
        CHECK(q != CUDA_SUCCESS);

        REQUIRE(cuStreamSynchronize(extStream) == CUDA_SUCCESS);
    }

    cuStreamDestroy(extStream);
    cuCtxDestroy(extCtx);
}

TEST_CASE("synchronize waits for an async launch on the adopted external stream") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    const CUcontext selfCtx = gpurt::context();
    CUdevice dev = 0;
    cuDeviceGet(&dev, 0);
    CUcontext extCtx = nullptr;
    REQUIRE(cuCtxCreate(&extCtx, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, 0) == CUDA_SUCCESS);
    cuCtxSetCurrent(selfCtx);

    {
        gpurt::GpuContext adopt(extCtx, extStream);
        const int n = 4;
        const int inData[4] = {1, 2, 3, 4};
        int outData[4] = {0, 0, 0, 0};
        const std::string src =
            "extern \"C\" __global__ void add(const int* a, int* b, int n) {\n"
            "  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
            "  if (i < n) b[i] = a[i] + 1;\n"
            "}\n";
        const std::string ptx = *gpurt::compileToPtx(src, "compute_61");
        const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
        gpurt::Kernel k(ptx, entry);
        gpurt::DeviceBuffer inBuf(sizeof(inData));
        gpurt::DeviceBuffer outBuf(sizeof(outData));
        inBuf.uploadFrom(inData, sizeof(inData));
        CUdeviceptr din = inBuf.get();
        CUdeviceptr dout = outBuf.get();
        int dn = n;
        void* args[] = {&din, &dout, &dn};
        k.launchAsync(1, 1, 4, 1, args);
        // The explicit boundary sync must drain the adopted stream.
        gpurt::synchronize();
        CHECK(cuStreamQuery(extStream) == CUDA_SUCCESS);
        outBuf.downloadTo(outData, sizeof(outData));
        CHECK(outData[0] == 2);
        CHECK(outData[3] == 5);
    }

    cuStreamDestroy(extStream);
    cuCtxDestroy(extCtx);
}
