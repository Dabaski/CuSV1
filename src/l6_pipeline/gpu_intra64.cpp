// Experimental 64x64 monochrome all-intra GPU execution for the narrow C1
// first wave. Compile-time guarded by AV1_ENABLE_GPU_64X64; selected at run
// time by Av1GpuCfg.use_gpu_64x64. Host mode decision is preserved.
#include "gpu_intra64.h"

#if defined(AV1_ENABLE_GPU_64X64)
#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include "gpurt.h"
#include "intra.h"
#include "pipeline.h"
#include "transform.h"

namespace pipeline {
namespace {

struct KernelDesc {
    std::string (*source)();
    const char* entry;
};

const KernelDesc kKernels[5] = {
    {&intra::predictBlock64x64CuSource, "predict_block_64x64"},
    {&pipeline::subtractCuSource, "subtract_64x64_plane"},
    {&transforms::fwdTxfmCuSource, "fwd_txfm_2d_64x64"},
    {&transforms::invTxfmCuSource, "inv_txfm_2d_add_64x64"},
    {&transforms::quantCuSource, "quant_dequant_64x64_token"},
};

std::unique_ptr<gpurt::Kernel> makeKernel(const KernelDesc& desc) {
    const auto ptx = gpurt::compileToPtx(desc.source(), "compute_61");
    if (!ptx.has_value()) {
        throw std::runtime_error(std::string("NVRTC compile failed for ") + desc.entry);
    }
    const std::vector<std::string> names = gpurt::ptxEntryNames(*ptx);
    const auto it = std::find(names.begin(), names.end(), desc.entry);
    if (it == names.end()) {
        throw std::runtime_error(std::string("missing PTX entry: ") + desc.entry);
    }
    return std::make_unique<gpurt::Kernel>(*ptx, *it);
}

struct Workspace {
    CUcontext owner = nullptr;
    std::unique_ptr<gpurt::Kernel> pred;
    std::unique_ptr<gpurt::Kernel> sub;
    std::unique_ptr<gpurt::Kernel> tx;
    std::unique_ptr<gpurt::Kernel> inv;
    std::unique_ptr<gpurt::Kernel> quant;

    gpurt::DeviceBuffer dPlane{64 * 64};
    gpurt::DeviceBuffer dPred{64 * 64};
    gpurt::DeviceBuffer dResidual{64 * 64 * sizeof(std::int16_t)};
    gpurt::DeviceBuffer dBlkCoeffs{64 * 64 * sizeof(std::int32_t)};
    gpurt::DeviceBuffer dQcoeffs{32 * 32 * sizeof(std::int32_t)};
    gpurt::DeviceBuffer dDqcoeffs{32 * 32 * sizeof(std::int32_t)};
    gpurt::DeviceBuffer dDq64{64 * 64 * sizeof(std::int32_t)};
    gpurt::DeviceBuffer dEob{sizeof(std::uint16_t)};
    gpurt::DeviceBuffer dQuantFp{sizeof(transforms::QuantTables::quantFp)};
    gpurt::DeviceBuffer dDequant{sizeof(transforms::QuantTables::dequant)};
    gpurt::DeviceBuffer dRoundFp{sizeof(transforms::QuantTables::roundFp)};
    gpurt::DeviceBuffer dScan{32 * 32 * sizeof(std::int16_t)};
    gpurt::DeviceBuffer dArgs{17 * sizeof(int)};
    gpurt::DeviceBuffer dAbove{128};
    gpurt::DeviceBuffer dLeft{128};

    explicit Workspace(CUcontext ctx) : owner(ctx) {
        pred = makeKernel(kKernels[0]);
        sub = makeKernel(kKernels[1]);
        tx = makeKernel(kKernels[2]);
        inv = makeKernel(kKernels[3]);
        quant = makeKernel(kKernels[4]);
        std::int16_t scan[32 * 32] = {0};
        transforms::defaultScan32x32(scan);
        dScan.uploadFrom(scan, sizeof(scan));
        std::uint8_t zeros[128] = {0};
        dAbove.uploadFrom(zeros, sizeof(zeros));
        dLeft.uploadFrom(zeros, sizeof(zeros));
    }
};

Workspace& getWorkspace() {
    static thread_local std::unique_ptr<Workspace> workspace;
    const CUcontext ctx = gpurt::context();
    if (!workspace || workspace->owner != ctx) {
        workspace.reset();
        workspace = std::make_unique<Workspace>(ctx);
    }
    return *workspace;
}

}  // namespace

bool gpuIntra64x64Compiled() { return true; }

bool precompileGpuIntra64() {
    for (const KernelDesc& desc : kKernels) {
        const auto ptx = gpurt::compileToPtx(desc.source(), "compute_61");
        if (!ptx.has_value()) return false;
        const std::vector<std::string> names = gpurt::ptxEntryNames(*ptx);
        if (std::find(names.begin(), names.end(), desc.entry) == names.end()) return false;
    }
    return true;
}

bool encodeFrameAuto64x64Gpu(const pixels::Plane& src, pixels::Plane& recon,
                               std::int32_t* coeffs, std::uint8_t* modes,
                               std::int32_t qindex, GpuIntra64Info* info) {
    if (src.width() != 64 || src.height() != 64 || coeffs == nullptr || modes == nullptr ||
        info == nullptr) {
        return false;
    }
    if (gpurt::deviceCount() == 0) {
        return false;
    }

    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point a, Clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    const auto totalStart = Clock::now();
    double uploadMs = 0.0;
    double downloadMs = 0.0;
    double kernelMs = 0.0;
    Workspace& ws = getWorkspace();
    std::uint8_t srcBlk[64 * 64];
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            srcBlk[y * 64 + x] = src.at(x, y);
        }
    }
    std::uint8_t above[128] = {0};
    std::uint8_t left[128] = {0};
    intra::NeighborContext nctx;
    RdliteFrameCtx rctx;
    initRdliteFrameCtx(&rctx, qindex);
    const ModeDecision d = decideBlockMode64x64(srcBlk, above, 0, 0, left, 0, 0, 0, nctx, rctx);

    const auto upStart = Clock::now();
    ws.dPlane.uploadFrom(srcBlk, sizeof(srcBlk));
    transforms::QuantTables qt;
    transforms::buildQuantTables(qindex, qt);
    ws.dQuantFp.uploadFrom(qt.quantFp, sizeof(qt.quantFp));
    ws.dDequant.uploadFrom(qt.dequant, sizeof(qt.dequant));
    ws.dRoundFp.uploadFrom(qt.roundFp, sizeof(qt.roundFp));
    uploadMs += ms(upStart, Clock::now());

    const int modeArg = static_cast<int>(d.mode);
    const int deltaArg = d.angleDelta;
    const int aboveModeArg = static_cast<int>(intra::DC_PRED);
    const int leftModeArg = static_cast<int>(intra::DC_PRED);
    const int zeroArg = 0;
    const int pxArg = 0;
    const int pyArg = 0;
    const int typeArg = static_cast<int>(d.txType);
    const int planeStrideArg = 64;
    const int fwdStrideArg = 64;
    const int invStrideArg = 64;
    const int fiArg = -1;
    const int defArg = 0;
    const int args[17] = {modeArg,
                           deltaArg,
                           aboveModeArg,
                           leftModeArg,
                           zeroArg,  // nTop
                           zeroArg,  // nTopRight
                           zeroArg,  // nLeft
                           zeroArg,  // nBottomLeft
                           zeroArg,  // aboveLeft
                           pxArg,
                           pyArg,
                           typeArg,
                           planeStrideArg,
                           fwdStrideArg,
                           invStrideArg,
                           fiArg,
                           defArg};
    const auto argsStart = Clock::now();
    ws.dArgs.uploadFrom(args, sizeof(args));

    const CUdeviceptr base = ws.dArgs.get();
    CUdeviceptr pMode = base + 0 * sizeof(int);
    CUdeviceptr pDelta = base + 1 * sizeof(int);
    CUdeviceptr pAm = base + 2 * sizeof(int);
    CUdeviceptr pLm = base + 3 * sizeof(int);
    CUdeviceptr pNTop = base + 4 * sizeof(int);
    CUdeviceptr pNTr = base + 5 * sizeof(int);
    CUdeviceptr pNLeft = base + 6 * sizeof(int);
    CUdeviceptr pNBl = base + 7 * sizeof(int);
    CUdeviceptr pAl = base + 8 * sizeof(int);
    CUdeviceptr pPx = base + 9 * sizeof(int);
    CUdeviceptr pPy = base + 10 * sizeof(int);
    CUdeviceptr pType = base + 11 * sizeof(int);
    CUdeviceptr pPlaneStride = base + 12 * sizeof(int);
    CUdeviceptr pFwdStride = base + 13 * sizeof(int);
    CUdeviceptr pInvStride = base + 14 * sizeof(int);
    CUdeviceptr pFi = base + 15 * sizeof(int);
    CUdeviceptr pDef = base + 16 * sizeof(int);

    CUdeviceptr pPlane = ws.dPlane.get();
    CUdeviceptr pAbove = ws.dAbove.get();
    CUdeviceptr pLeft = ws.dLeft.get();
    CUdeviceptr pPred = ws.dPred.get();
    CUdeviceptr pResidual = ws.dResidual.get();
    CUdeviceptr pBlkCoeffs = ws.dBlkCoeffs.get();
    uploadMs += ms(argsStart, Clock::now());

    const auto k1Start = Clock::now();
    void* argsPred[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft,
                         &pNLeft, &pNBl, &pAl, &pFi, &pDef, &pPred};
    ws.pred->launchAsync(1, 1, 1024, 1, argsPred);

    void* argsSub[] = {&pPlane, &pPlaneStride, &pPx, &pPy, &pPred, &pResidual};
    ws.sub->launchAsync(1, 1, 1024, 1, argsSub);

    void* argsTx[] = {&pResidual, &pFwdStride, &pType, &pBlkCoeffs};
    ws.tx->launchAsync(1, 1, 64, 1, argsTx);
    gpurt::synchronize();
    kernelMs += ms(k1Start, Clock::now());

    // FS5d token domain: compact the top-left 32x32 of fwd64, quantize at
    // 1024 positions, then expand the dequantized coefficients for inv64.
    std::int32_t full[64 * 64];
    const auto down1Start = Clock::now();
    ws.dBlkCoeffs.downloadTo(full, sizeof(full));
    downloadMs += ms(down1Start, Clock::now());
    std::int32_t tok[32 * 32];
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            tok[r * 32 + c] = full[r * 64 + c];
        }
    }
    const auto upTokStart = Clock::now();
    ws.dBlkCoeffs.uploadFrom(tok, sizeof(tok));
    uploadMs += ms(upTokStart, Clock::now());

    CUdeviceptr pQcoeffs = ws.dQcoeffs.get();
    CUdeviceptr pDqcoeffs = ws.dDqcoeffs.get();
    CUdeviceptr pEob = ws.dEob.get();
    CUdeviceptr pQuantFp = ws.dQuantFp.get();
    CUdeviceptr pDequant = ws.dDequant.get();
    CUdeviceptr pRoundFp = ws.dRoundFp.get();
    CUdeviceptr pScan = ws.dScan.get();
    void* argsQuant[] = {&pBlkCoeffs, &pQuantFp, &pDequant, &pRoundFp, &pScan,
                           &pQcoeffs, &pDqcoeffs, &pEob};
    const auto k2Start = Clock::now();
    ws.quant->launchAsync(1, 1, 1024, 1, argsQuant);
    gpurt::synchronize();
    kernelMs += ms(k2Start, Clock::now());

    std::int32_t qc[32 * 32];
    std::int32_t dq[32 * 32];
    std::uint16_t eob = 0;
    const auto down2Start = Clock::now();
    ws.dQcoeffs.downloadTo(qc, sizeof(qc));
    ws.dDqcoeffs.downloadTo(dq, sizeof(dq));
    ws.dEob.downloadTo(&eob, sizeof(eob));
    downloadMs += ms(down2Start, Clock::now());
    for (int i = 0; i < 1024; ++i) {
        coeffs[i] = qc[i];
    }
    for (int i = 1024; i < 4096; ++i) {
        coeffs[i] = 0;
    }

    std::int32_t dq64[64 * 64] = {0};
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            dq64[r * 64 + c] = dq[r * 32 + c];
        }
    }
    const auto upDqStart = Clock::now();
    ws.dDq64.uploadFrom(dq64, sizeof(dq64));
    uploadMs += ms(upDqStart, Clock::now());
    CUdeviceptr pDq64 = ws.dDq64.get();
    void* argsInv[] = {&pDq64, &pType, &pPred, &pInvStride};
    const auto k3Start = Clock::now();
    ws.inv->launchAsync(1, 1, 64, 1, argsInv);
    gpurt::synchronize();
    kernelMs += ms(k3Start, Clock::now());

    std::uint8_t reconBlk[64 * 64];
    const auto down3Start = Clock::now();
    ws.dPred.downloadTo(reconBlk, sizeof(reconBlk));
    downloadMs += ms(down3Start, Clock::now());
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            recon.at(x, y) = reconBlk[y * 64 + x];
        }
    }
    modes[0] = static_cast<std::uint8_t>(d.mode);
    info->mode = static_cast<int>(d.mode);
    info->angleDelta = d.angleDelta;
    info->txType = static_cast<int>(d.txType);
    info->eob = eob;
    info->uploadMs = uploadMs;
    info->downloadMs = downloadMs;
    info->kernelMs = kernelMs;
    info->totalMs = ms(totalStart, Clock::now());
    return true;
}

}  // namespace pipeline

#else

namespace pipeline {

bool gpuIntra64x64Compiled() { return false; }

bool precompileGpuIntra64() { return false; }

bool encodeFrameAuto64x64Gpu(const pixels::Plane& src, pixels::Plane& recon,
                               std::int32_t* coeffs, std::uint8_t* modes,
                               std::int32_t qindex, GpuIntra64Info* info) {
    (void)src;
    (void)recon;
    (void)coeffs;
    (void)modes;
    (void)qindex;
    (void)info;
    return false;
}

}  // namespace pipeline

#endif
