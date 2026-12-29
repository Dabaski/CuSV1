// Narrow C1 benchmark: host vs experimental GPU 64x64 monochrome all-intra.
// Reports separate upload, download, kernel/sync and total stage medians.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <gpurt.h>
#include <pipeline.h>
#include "gpu_intra64.h"

namespace {
template <class T>
double median(std::vector<T> values) {
    std::sort(values.begin(), values.end());
    return static_cast<double>(values[values.size() / 2]);
}
}  // namespace

int main() {
    const int qindex = 100;
    const int kWarmup = 3;
    const int kRuns = 10;
    pixels::Plane src(64, 64, 8);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            src.at(x, y) = static_cast<std::uint8_t>((x * 37 + y * 19 + (x * y) % 67) % 256);
        }
    }
    std::printf("compiled=%d device_count=%d qindex=%d warmup=%d measured=%d\n",
                pipeline::gpuIntra64x64Compiled() ? 1 : 0, gpurt::deviceCount(), qindex,
                kWarmup, kRuns);
    if (!pipeline::gpuIntra64x64Compiled() || gpurt::deviceCount() == 0) {
        std::printf("SKIP: experimental GPU 64x64 path unavailable\n");
        return 0;
    }

    pixels::Plane reconH(64, 64, 8), reconG(64, 64, 8);
    std::int32_t coeffH[4096] = {0}, coeffG[4096] = {0};
    std::uint8_t modeH[1] = {0}, modeG[1] = {0};
    entropy::AomWriter wH{}, wG{};
    entropy::EcFrameContext fcH{}, fcG{};
    entropy::DcSignLevelCoeffNa naH, naG;
    std::memset(&naH, 0xFF, sizeof(naH));
    std::memset(&naG, 0xFF, sizeof(naG));
    std::vector<std::uint8_t> bufH(1u << 16), bufG(1u << 16);
    wH.ec.buf = bufH.data();
    wG.ec.buf = bufG.data();

    // One bit-exactness check before timing.
    pipeline::encodeFrameAuto64x64Q(src, reconH, coeffH, modeH, qindex, &wH, &fcH, &naH);
    pipeline::encodeFrameAuto64x64QEx(src, reconG, coeffG, modeG, qindex, true, &wG, &fcG, &naG);
    bool exact = (modeH[0] == modeG[0]) && (wH.pos == wG.pos);
    for (int i = 0; i < 4096 && exact; ++i) exact = (coeffH[i] == coeffG[i]);
    for (int y = 0; y < 64 && exact; ++y)
        for (int x = 0; x < 64 && exact; ++x) exact = (reconH.at(x, y) == reconG.at(x, y));
    for (std::size_t i = 0; i < wH.pos && exact; ++i) exact = (bufH[i] == bufG[i]);
    std::printf("bitexact=%s\n", exact ? "PASS" : "FAIL");
    if (!exact) return 2;

    std::vector<double> hostMs, gpuFullMs, uploadMs, downloadMs, kernelMs, stageMs, decisionMs;
    using Clock = std::chrono::steady_clock;
    auto elapsedMs = [](Clock::time_point a, Clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    for (int run = 0; run < kWarmup + kRuns; ++run) {
        std::uint8_t srcBlk[4096];
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) srcBlk[y * 64 + x] = src.at(x, y);
        std::uint8_t above[128] = {0};
        std::uint8_t left[128] = {0};
        intra::NeighborContext nctx;
        pipeline::RdliteFrameCtx rctx;
        auto td0 = Clock::now();
        pipeline::initRdliteFrameCtx(&rctx, qindex);
        pipeline::ModeDecision dDecision =
            pipeline::decideBlockMode64x64(srcBlk, above, 0, 0, left, 0, 0, 0, nctx, rctx);
        auto td1 = Clock::now();
        (void)dDecision;
        auto t0 = Clock::now();
        pipeline::encodeFrameAuto64x64Q(src, reconH, coeffH, modeH, qindex, &wH, &fcH, &naH);
        auto t1 = Clock::now();
        pipeline::encodeFrameAuto64x64QEx(src, reconG, coeffG, modeG, qindex, true, &wG, &fcG, &naG);
        auto t2 = Clock::now();
        pipeline::GpuIntra64Info info{};
        pipeline::encodeFrameAuto64x64Gpu(src, reconG, coeffG, modeG, qindex, &info);
        auto t3 = Clock::now();
        if (run >= kWarmup) {
            hostMs.push_back(elapsedMs(t0, t1));
            gpuFullMs.push_back(elapsedMs(t1, t2));
            uploadMs.push_back(info.uploadMs);
            downloadMs.push_back(info.downloadMs);
            kernelMs.push_back(info.kernelMs);
            stageMs.push_back(info.totalMs);
            decisionMs.push_back(elapsedMs(td0, td1));
        }
        (void)t3;
    }
    const double h = median(hostMs);
    const double g = median(gpuFullMs);
    std::printf("host_full_median_ms=%.6f\n", h);
    std::printf("gpu_full_median_ms=%.6f\n", g);
    std::printf("gpu_upload_median_ms=%.6f\n", median(uploadMs));
    std::printf("gpu_download_median_ms=%.6f\n", median(downloadMs));
    std::printf("gpu_kernel_sync_median_ms=%.6f\n", median(kernelMs));
    std::printf("gpu_stage_total_median_ms=%.6f\n", median(stageMs));
    std::printf("host_decision_median_ms=%.6f\n", median(decisionMs));
    std::printf("gpu_full_improvement_percent=%.3f\n", (h - g) / h * 100.0);
    return 0;
}
