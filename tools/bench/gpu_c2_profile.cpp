// C2 profiling instrument: launch amortization (E1), transfer sweep (E2) and
// host-decision measurement (E4). No encoder behavior is changed.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <gpurt.h>
#include <intra.h>
#include <pipeline.h>
#include <transform.h>

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point a) {
    return std::chrono::duration<double, std::milli>(Clock::now() - a).count();
}
template <class T>
double median(std::vector<T> v) {
    std::sort(v.begin(), v.end());
    return static_cast<double>(v[v.size() / 2]);
}
}  // namespace

int main() {
    std::printf("compiled_deviceCount=%d\n", gpurt::deviceCount());
    if (gpurt::deviceCount() == 0) {
        std::printf("SKIP: no CUDA device\n");
        return 0;
    }
    gpurt::GpuContext gpuContext;
    // E1: launch amortization on the existing 64x64 subtract kernel.
    {
        const auto ptxOpt = gpurt::compileToPtx(pipeline::subtractCuSource(), "compute_61");
        if (!ptxOpt.has_value()) {
            std::printf("FAIL: subtract NVRTC compile failed\n");
            return 2;
        }
        const auto names = gpurt::ptxEntryNames(*ptxOpt);
        const auto it = std::find(names.begin(), names.end(), "subtract_64x64_plane");
        if (it == names.end()) {
            std::printf("FAIL: subtract_64x64_plane missing\n");
            return 3;
        }
        gpurt::Kernel kernel(*ptxOpt, *it);
        gpurt::DeviceBuffer dPlane(64 * 64), dPred(64 * 64), dResidual(64 * 64 * sizeof(int16_t));
        gpurt::DeviceBuffer dStride(sizeof(int)), dPx(sizeof(int)), dPy(sizeof(int));
        std::vector<std::uint8_t> src(64 * 64), pred(64 * 64);
        for (int i = 0; i < 64 * 64; ++i) {
            src[i] = static_cast<std::uint8_t>((i * 37 + 11) & 255);
            pred[i] = static_cast<std::uint8_t>((i * 13 + 7) & 255);
        }
        dPlane.uploadFrom(src.data(), src.size());
        dPred.uploadFrom(pred.data(), pred.size());
        int strideArg = 64, pxArg = 0, pyArg = 0;
        dStride.uploadFrom(&strideArg, sizeof(strideArg));
        dPx.uploadFrom(&pxArg, sizeof(pxArg));
        dPy.uploadFrom(&pyArg, sizeof(pyArg));
        CUdeviceptr pPlane = dPlane.get(), pPred = dPred.get(), pResidual = dResidual.get();
        CUdeviceptr pStride = dStride.get(), pPx = dPx.get(), pPy = dPy.get();
        void* args[] = {&pPlane, &pStride, &pPx, &pPy, &pPred, &pResidual};
        for (int n : {1, 4, 16, 64, 256}) {
            for (int warm = 0; warm < 2; ++warm) {
                for (int i = 0; i < n; ++i) kernel.launchAsync(1, 1, 1024, 1, args);
                gpurt::synchronize();
            }
            std::vector<double> asyncMs, syncMs;
            for (int run = 0; run < 7; ++run) {
                auto t0 = Clock::now();
                for (int i = 0; i < n; ++i) kernel.launchAsync(1, 1, 1024, 1, args);
                gpurt::synchronize();
                asyncMs.push_back(msSince(t0));
            }
            for (int run = 0; run < 3; ++run) {
                auto t0 = Clock::now();
                for (int i = 0; i < n; ++i) kernel.launch(1, 1, 1024, 1, args);
                syncMs.push_back(msSince(t0));
            }
            const double am = median(asyncMs), sm = median(syncMs);
            std::printf("E1 n=%d async_batch_median_ms=%.6f async_per_launch_us=%.3f sync_batch_median_ms=%.6f sync_per_launch_us=%.3f\n",
                        n, am, am * 1000.0 / n, sm, sm * 1000.0 / n);
        }
    }

    // E3: batched five-kernel 64x64 chain (no per-block transfers, one sync
    // after N blocks). This is the Candidate B compute/launch floor.
    {
        auto compileKernel = [](const std::string& source, const char* entry) {
            const auto ptx = gpurt::compileToPtx(source, "compute_61");
            if (!ptx.has_value()) throw std::runtime_error("NVRTC compile failed");
            const auto names = gpurt::ptxEntryNames(*ptx);
            const auto it = std::find(names.begin(), names.end(), entry);
            if (it == names.end()) throw std::runtime_error(std::string("missing entry ") + entry);
            return std::make_unique<gpurt::Kernel>(*ptx, *it);
        };
        auto kPred = compileKernel(intra::predictBlock64x64CuSource(), "predict_block_64x64");
        auto kSub = compileKernel(pipeline::subtractCuSource(), "subtract_64x64_plane");
        auto kTx = compileKernel(transforms::fwdTxfmCuSource(), "fwd_txfm_2d_64x64");
        auto kQuant = compileKernel(transforms::quantCuSource(), "quant_dequant_64x64_token");
        auto kInv = compileKernel(transforms::invTxfmCuSource(), "inv_txfm_2d_add_64x64");
        gpurt::DeviceBuffer dPlane(4096), dPred(4096), dResidual(4096 * sizeof(int16_t));
        gpurt::DeviceBuffer dBlkCoeffs(4096 * sizeof(int32_t)), dQcoeffs(1024 * sizeof(int32_t));
        gpurt::DeviceBuffer dDqcoeffs(1024 * sizeof(int32_t)), dEob(sizeof(uint16_t));
        gpurt::DeviceBuffer dDq64(4096 * sizeof(int32_t));
        transforms::QuantTables qt;
        transforms::buildQuantTables(100, qt);
        gpurt::DeviceBuffer dQuantFp(sizeof(qt.quantFp)), dDequant(sizeof(qt.dequant));
        gpurt::DeviceBuffer dRoundFp(sizeof(qt.roundFp)), dScan(1024 * sizeof(int16_t));
        std::int16_t scan[1024] = {0};
        transforms::defaultScan32x32(scan);
        dQuantFp.uploadFrom(qt.quantFp, sizeof(qt.quantFp));
        dDequant.uploadFrom(qt.dequant, sizeof(qt.dequant));
        dRoundFp.uploadFrom(qt.roundFp, sizeof(qt.roundFp));
        dScan.uploadFrom(scan, sizeof(scan));
        std::vector<std::uint8_t> src(4096), zero(4096, 0);
        for (int i = 0; i < 4096; ++i) src[i] = static_cast<std::uint8_t>((i * 37 + 11) & 255);
        dPlane.uploadFrom(src.data(), src.size());
        dPred.uploadFrom(zero.data(), zero.size());
        const int args[17] = {4, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 64, 64, -1, 0};
        gpurt::DeviceBuffer dArgs(sizeof(args));
        dArgs.uploadFrom(args, sizeof(args));
        gpurt::DeviceBuffer dAbove(128), dLeft(128);
        std::vector<std::uint8_t> zeros(128, 0);
        dAbove.uploadFrom(zeros.data(), zeros.size());
        dLeft.uploadFrom(zeros.data(), zeros.size());
        const CUdeviceptr base = dArgs.get();
        CUdeviceptr pMode = base + 0 * sizeof(int), pDelta = base + 1 * sizeof(int);
        CUdeviceptr pAm = base + 2 * sizeof(int), pLm = base + 3 * sizeof(int);
        CUdeviceptr pNTop = base + 4 * sizeof(int), pNTr = base + 5 * sizeof(int);
        CUdeviceptr pNLeft = base + 6 * sizeof(int), pNBl = base + 7 * sizeof(int);
        CUdeviceptr pAl = base + 8 * sizeof(int), pPx = base + 9 * sizeof(int);
        CUdeviceptr pPy = base + 10 * sizeof(int), pType = base + 11 * sizeof(int);
        CUdeviceptr pPlaneStride = base + 12 * sizeof(int), pFwdStride = base + 13 * sizeof(int);
        CUdeviceptr pInvStride = base + 14 * sizeof(int), pFi = base + 15 * sizeof(int);
        CUdeviceptr pDef = base + 16 * sizeof(int);
        CUdeviceptr pPlane = dPlane.get(), pAbove = dAbove.get(), pLeft = dLeft.get();
        CUdeviceptr pPred = dPred.get(), pResidual = dResidual.get(), pBlkCoeffs = dBlkCoeffs.get();
        CUdeviceptr pQcoeffs = dQcoeffs.get(), pDqcoeffs = dDqcoeffs.get(), pEob = dEob.get();
        CUdeviceptr pQuantFp = dQuantFp.get(), pDequant = dDequant.get();
        CUdeviceptr pRoundFp = dRoundFp.get(), pScan = dScan.get(), pDq64 = dDq64.get();
        void* argsPred[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft,
                             &pNLeft, &pNBl, &pAl, &pFi, &pDef, &pPred};
        void* argsSub[] = {&pPlane, &pPlaneStride, &pPx, &pPy, &pPred, &pResidual};
        void* argsTx[] = {&pResidual, &pFwdStride, &pType, &pBlkCoeffs};
        void* argsQuant[] = {&pBlkCoeffs, &pQuantFp, &pDequant, &pRoundFp, &pScan,
                              &pQcoeffs, &pDqcoeffs, &pEob};
        void* argsInv[] = {&pDq64, &pType, &pPred, &pInvStride};
        auto runChain = [&]() {
            kPred->launchAsync(1, 1, 1024, 1, argsPred);
            kSub->launchAsync(1, 1, 1024, 1, argsSub);
            kTx->launchAsync(1, 1, 64, 1, argsTx);
            kQuant->launchAsync(1, 1, 1024, 1, argsQuant);
            kInv->launchAsync(1, 1, 64, 1, argsInv);
        };
        for (int n : {1, 4, 16, 64}) {
            for (int warm = 0; warm < 2; ++warm) {
                for (int i = 0; i < n; ++i) runChain();
                gpurt::synchronize();
            }
            std::vector<double> times;
            for (int run = 0; run < 7; ++run) {
                auto t0 = Clock::now();
                for (int i = 0; i < n; ++i) runChain();
                gpurt::synchronize();
                times.push_back(msSince(t0));
            }
            const double med = median(times);
            std::printf("E3 n=%d batch_median_ms=%.6f per_block_us=%.3f\n", n, med, med * 1000.0 / n);
        }
    }

    // E2: synchronous device transfer sweep.
    {
        for (int size : {4096, 16384, 65536, 262144, 1048576}) {
            gpurt::DeviceBuffer d(static_cast<std::size_t>(size));
            std::vector<std::uint8_t> h(static_cast<std::size_t>(size), 0x5A);
            for (int warm = 0; warm < 2; ++warm) {
                d.uploadFrom(h.data(), h.size());
                d.downloadTo(h.data(), h.size());
            }
            std::vector<double> up, down;
            for (int run = 0; run < 10; ++run) {
                auto t0 = Clock::now();
                d.uploadFrom(h.data(), h.size());
                up.push_back(msSince(t0));
                t0 = Clock::now();
                d.downloadTo(h.data(), h.size());
                down.push_back(msSince(t0));
            }
            std::printf("E2 size=%d upload_median_ms=%.6f download_median_ms=%.6f\n",
                        size, median(up), median(down));
        }
        // Sixteen 4 KiB uploads versus one 64 KiB upload.
        gpurt::DeviceBuffer dSmall(4096), dBig(65536);
        std::vector<std::uint8_t> hSmall(4096, 0x33), hBig(65536, 0x44);
        std::vector<double> s16, b1;
        for (int run = 0; run < 10; ++run) {
            auto t0 = Clock::now();
            for (int i = 0; i < 16; ++i) dSmall.uploadFrom(hSmall.data(), hSmall.size());
            s16.push_back(msSince(t0));
            t0 = Clock::now();
            dBig.uploadFrom(hBig.data(), hBig.size());
            b1.push_back(msSince(t0));
        }
        std::printf("E2 16x4096_upload_median_ms=%.6f 1x65536_upload_median_ms=%.6f\n",
                    median(s16), median(b1));
    }

    // E4: host frame-context init and mode decision per block size (qindex 100).
    {
        std::uint8_t src[64 * 64];
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) src[y * 64 + x] = static_cast<std::uint8_t>((x * 37 + y * 19 + (x * y) % 67) % 256);
        for (int b : {4, 8, 16, 32, 64}) {
            std::vector<double> initMs, decideMs;
            for (int run = 0; run < 10; ++run) {
                pipeline::RdliteFrameCtx rctx;
                auto t0 = Clock::now();
                pipeline::initRdliteFrameCtx(&rctx, 100);
                initMs.push_back(msSince(t0));
                std::uint8_t blk[64 * 64] = {0};
                for (int y = 0; y < b; ++y)
                    for (int x = 0; x < b; ++x) blk[y * b + x] = src[y * 64 + x];
                std::uint8_t above[128] = {0}, left[128] = {0};
                intra::NeighborContext nctx;
                t0 = Clock::now();
                if (b == 4) (void)pipeline::decideBlockMode4x4(blk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
                else if (b == 8) (void)pipeline::decideBlockMode8x8(blk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
                else if (b == 16) (void)pipeline::decideBlockMode16x16(blk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
                else if (b == 32) (void)pipeline::decideBlockMode32x32(blk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
                else (void)pipeline::decideBlockMode64x64(blk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
                decideMs.push_back(msSince(t0));
            }
            std::printf("E4 B=%d init_median_ms=%.6f decide_median_ms=%.6f\n", b, median(initMs), median(decideMs));
        }
    }
    return 0;
}
