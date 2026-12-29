// Reports ptxas -v resource usage for every CUDA kernel source carried by the
// encoder libraries.
// Measurement-only tool; not part of CTest.
// Pinned toolchain: CUDA 12.2 ptxas (V12.2.91) at sm_61.
// Usage: av1_ptxas_report.exe [path-to-ptxas] [output-dir]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gpurt.h"
#include "intra.h"
#include "motion.h"
#include "pipeline.h"
#include "transform.h"

namespace {
struct KernelSource {
    const char* name;
    std::string (*fn)();
};

const KernelSource kSources[] = {
    {"fwdTxfmCuSource", &transforms::fwdTxfmCuSource},
    {"invTxfmCuSource", &transforms::invTxfmCuSource},
    {"quantCuSource", &transforms::quantCuSource},
    {"drZ1CuSource", &intra::drZ1CuSource},
    {"drZ2CuSource", &intra::drZ2CuSource},
    {"drZ3CuSource", &intra::drZ3CuSource},
    {"drPredictCuSource", &intra::drPredictCuSource},
    {"smoothPredictCuSourceRef", &intra::smoothPredictCuSourceRef},
    {"predictBlockCuSource", &intra::predictBlockCuSource},
    {"predictBlock8x8CuSource", &intra::predictBlock8x8CuSource},
    {"predictBlock16x16CuSource", &intra::predictBlock16x16CuSource},
    {"predictBlock32x32CuSource", &intra::predictBlock32x32CuSource},
    {"predictBlock64x64CuSource", &intra::predictBlock64x64CuSource},
    {"sad4x4CuSource", &motion::sad4x4CuSource},
    {"sad8x8CuSource", &motion::sad8x8CuSource},
    {"subtractCuSource", &pipeline::subtractCuSource},
};
}  // namespace

int main(int argc, char** argv) {
    const std::string ptxas = (argc > 1) ? argv[1] : "ptxas";
    const std::filesystem::path outDir =
        (argc > 2) ? std::filesystem::path(argv[2]) : std::filesystem::path("build/ptxas_report");
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        std::cerr << "cannot create output dir: " << ec.message() << "\n";
        return 2;
    }
    int failures = 0;
    std::size_t totalEntries = 0;
    for (const KernelSource& src : kSources) {
        const std::string source = src.fn();
        const auto ptx = gpurt::compileToPtx(source, "compute_61");
        if (!ptx.has_value()) {
            std::cout << "=== " << src.name << " (NVRTC FAILED) ===\n";
            ++failures;
            continue;
        }
        const std::vector<std::string> entries = gpurt::ptxEntryNames(*ptx);
        totalEntries += entries.size();
        const std::filesystem::path ptxPath = outDir / (std::string(src.name) + ".ptx");
        const std::filesystem::path cubinPath = outDir / (std::string(src.name) + ".cubin");
        const std::filesystem::path logPath = outDir / (std::string(src.name) + ".ptxas.log");
        {
            std::ofstream out(ptxPath, std::ios::binary);
            out.write(ptx->data(), static_cast<std::streamsize>(ptx->size()));
        }
        const std::string exe = (ptxas.find(' ') != std::string::npos)
            ? ("call \"" + ptxas + "\"")
            : ptxas;
        const std::string cmd = exe + " -v -arch=sm_61 \"" + ptxPath.string() + "\" -o \"" +
                                  cubinPath.string() + "\" > \"" + logPath.string() + "\" 2>&1";
        const int rc = std::system(cmd.c_str());
        std::ifstream log(logPath);
        std::ostringstream logText;
        logText << log.rdbuf();
        std::cout << "=== " << src.name << " entries=" << entries.size() << " ptxas_exit=" << rc
                  << " ===\n";
        std::cout << logText.str();
        if (rc != 0) ++failures;
    }
    std::cout << "ptxas_report: sources=" << (sizeof(kSources) / sizeof(kSources[0]))
              << " entries=" << totalEntries << " failures=" << failures << "\n";
    return failures == 0 ? 0 : 1;
}
