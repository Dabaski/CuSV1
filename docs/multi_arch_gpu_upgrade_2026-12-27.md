# Multi-architecture GPU upgrade: Volta, Turing and Ampere

**Class:** design / upgrade plan (record doc).
**Date:** 2026-12-27.
**Status:** proposed. This document describes upgrades only; no `src/` or
`tools/` code was changed for it.
**Goal:** let CuSV1 run its CUDA kernel corpus natively on NVIDIA Volta
(`sm_70`), Turing (`sm_75`) and Ampere (`sm_80`, `sm_86`, `sm_87`) cards -
while keeping Pascal (`sm_61`) as the baseline - instead of compiling every
kernel for `compute_61` and relying on the driver's PTX forward-compatibility
JIT.

Everything in the "Current state" section was measured on 2026-12-27 in this
working directory; the commands and raw outputs are in section 9.

---

## 1. What "encode/decode" means for this project

Two facts come first, because they determine what an upgrade can and cannot
do:

1. **CuSV1 is an encoder. There is no GPU-accelerated AV1 decoder in this
   tree.** The shipped end-to-end encode path (`av1_gpu_cli` and the
   `Av1GpuEnc` C ABI) is host compute; the GPU layer is present as kernels,
   the NVRTC runtime, the tests and the benchmark, but it is not yet in the
   encode walk. That is recorded in
   [p4_p5_p6_design_2026-12-17.md](p4_p5_p6_design_2026-12-17.md):3962-3964
   and was re-confirmed by search on 2026-12-27: the only non-test,
   non-benchmark call into `gpurt::compileToPtx` is
   `quantDequant64x64Token` in `src/l3_transforms/transform.cpp:9906`, and its
   only caller is `src/l3_transforms/tests/test_transform.cpp:2244`.
2. **"Decode" in this project is host-side.** It has two forms:
   - the in-tree entropy/bitstream reader twins (for example `OdEcDec` and
     `AomReader`, declared in `src/l7_entropy/entropy.h:71-73`), plain C++ on
     the CPU, used by roundtrip tests;
   - independent external decoders (ffmpeg with libdav1d/libaom) driven by
     `tools/verify_decode4.ps1` and `tools/conformance_matrix.ps1`. Those are
     CPU programs; a Volta, Turing or Ampere GPU is not used by them at all.

So the deliverable for "Volta, Turing and Ampere can encode/decode" is:

- **Encode side (GPU work):** detect the installed GPU's compute capability
  at runtime, compile each embedded CUDA kernel for that native target, and
  prove every kernel remains bit-exact against the host reference on each
  architecture. Bit-exact kernels keep the encoded bytes identical, so the
  decoded pictures stay identical.
- **Decode side (verification work):** run the existing decoder verification
  (`verify_decode4.ps1`, `conformance_matrix.ps1`) on the streams produced on
  each card and record the results per architecture. No decoder kernel needs a
  new architecture target because no decoder kernel exists.
- **Not in scope:** a GPU-accelerated AV1 decoder. Adding one would be a
  separate porting project, not an architecture upgrade of this encoder.

---

## 2. Current state (measured 2026-12-27)

### 2.1 Machine and toolchain

Measured with `nvidia-smi`, `nvcc --version`, a driver-API probe against
`nvcuda.dll`, and the NVRTC 12.2 API:

| Item | Measured value |
|---|---|
| GPU (device 0) | NVIDIA GeForce RTX 3090 |
| Compute capability | 8.6 (`sm_86`, Ampere GA102) |
| Driver | 591.86; `cuDriverGetVersion` = 13010 |
| Device memory | 25,769,279,488 bytes (24,576 MiB) |
| CUDA Toolkit | 12.2, V12.2.91 (`Build cuda_12.2.r12.2/compiler.32965470_0`) |
| NVRTC | `nvrtcVersion` 12.2 (`nvrtc64_120_0.dll`, `nvrtc-builtins64_122.dll`) |
| Build configuration | Visual Studio 17 2022 generator; `CUDAToolkit_ROOT` = `C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v12.2` |
| `ctest --test-dir build -C Release -N` | 23 tests registered |

Driver-API attributes of the RTX 3090 (`cuDeviceGetAttribute`, raw values):

| Attribute | Value |
|---|---|
| `COMPUTE_CAPABILITY_MAJOR` / `MINOR` | 8 / 6 |
| `WARP_SIZE` | 32 |
| `MAX_THREADS_PER_BLOCK` | 1024 |
| `MAX_THREADS_PER_MULTIPROCESSOR` | 1536 |
| `MULTIPROCESSOR_COUNT` | 82 |
| `MAX_BLOCKS_PER_MULTIPROCESSOR` | 16 |
| `MAX_SHARED_MEMORY_PER_BLOCK` | 49,152 B (48 KiB) |
| `MAX_SHARED_MEMORY_PER_BLOCK_OPTIN` | 101,376 B (99 KiB) |
| `MAX_SHARED_MEMORY_PER_MULTIPROCESSOR` | 102,400 B (100 KiB) |
| `MAX_REGISTERS_PER_BLOCK` | 65,536 |
| `MAX_REGISTERS_PER_MULTIPROCESSOR` | 65,536 |
| `CLOCK_RATE` | 1,695,000 kHz |
| `MEMORY_CLOCK_RATE` / `GLOBAL_MEMORY_BUS_WIDTH` | 9,751,000 kHz / 384 bits |

### 2.2 Architecture is hardcoded at every call site

The runtime API passes the architecture straight through to NVRTC:

- `gpurt::compileToPtx(const std::string& source, const std::string& arch)`
  is declared at `src/l2_gpurt/gpurt.h:12` and defined at
  `src/l2_gpurt/gpurt.cpp:199`.
- It builds `--gpu-architecture=<arch>` at `src/l2_gpurt/gpurt.cpp:206`,
  calls `nvrtcCompileProgram` at `src/l2_gpurt/gpurt.cpp:208`, and always
  reads PTX with `nvrtcGetPTXSize` / `nvrtcGetPTX` at
  `src/l2_gpurt/gpurt.cpp:223` and `src/l2_gpurt/gpurt.cpp:225`.
- There is **no default architecture** and **no device query**. A search for
  `cuDeviceGetAttribute`, `cuDeviceComputeCapability` and
  `CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY` across `src/` and `tools/` found
  zero matches. The only device calls in `src/l2_gpurt/gpurt.cpp` are
  `cuDeviceGet(&dev, 0)` at `src/l2_gpurt/gpurt.cpp:61` (device 0 is always
  chosen) and `cuDeviceGetCount` inside `deviceCount()` at
  `src/l2_gpurt/gpurt.cpp:72`.

The literal string `compute_61` appears **106 times in 7 files** (counted
with `Select-String -Pattern 'compute_61' -SimpleMatch` over `src/` and
`tools/` `.cpp`/`.h` files):

| File | Count | Role |
|---|---|---|
| `src/l3_transforms/transform.cpp` | 1 | line 9906, the only non-test production call, inside `quantDequant64x64Token` (`src/l3_transforms/transform.cpp:9902`) |
| `src/l2_gpurt/tests/test_gpurt.cpp` | 5 | GPU runtime tests |
| `src/l3_transforms/tests/test_transform.cpp` | 10 | GPU transform/quant tests |
| `src/l4_intra/tests/test_intra.cpp` | 15 | GPU intra prediction tests |
| `src/l5_motion/tests/test_motion.cpp` | 2 | GPU SAD tests |
| `src/l6_pipeline/tests/test_pipeline.cpp` | 63 | GPU pipeline tests |
| `tools/bench/bench.cpp` | 10 | lines 160, 162, 164, 166, 205, 560, 562, 564, 566, 568 |
| **Total** | **106** | |

There is no environment variable, CLI flag or CMake variable to select an
architecture (searches for `CUSV1_CUDA`, `CUDA_ARCH`, `cuda_arch` and
`CUDA_ARCHITECTURES` found nothing in this project's files).

The GPU tests skip only when no device exists. The pattern is
`if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }`
(for example `src/l2_gpurt/tests/test_gpurt.cpp:26-29`). There is no compute
capability check, so on a Volta/Turing/Ampere machine every GPU test would run
the `compute_61` PTX through the driver's JIT, without checking whether that
is the intended target.

CMake does not compile CUDA offline at all:

- `CMakeLists.txt:2`: `project(av1_gpu_pascal LANGUAGES CXX)` - the project
  name still says Pascal; CUDA is not a CMake language here.
- `CMakeLists.txt:30`: `find_package(CUDAToolkit QUIET)`.
- `src/l2_gpurt/CMakeLists.txt:6-8`: links `CUDA::nvrtc`, `CUDA::cudart`
  and `CUDA::cuda_driver`.
- There are zero `.cu` / `.cuh` files under `src/` or `tools/`; every kernel
  is a C++ raw string literal compiled at runtime
  (`docs/layers.md:214-218`).

### 2.3 The embedded kernel corpus

There are **16 kernel-source functions** and **35 `extern "C" __global__`
entry points**:

| Source function | Location | `__global__` entries |
|---|---|---|
| `transforms::fwdTxfmCuSource` | `src/l3_transforms/transform.cpp:5881` | 5 |
| `transforms::invTxfmCuSource` | `src/l3_transforms/transform.cpp:7748` | 5 |
| `transforms::quantCuSource` | `src/l3_transforms/transform.cpp:10028` | 6 |
| `intra::drZ1CuSource` | `src/l4_intra/intra.cpp:1558` | 1 |
| `intra::drZ3CuSource` | `src/l4_intra/intra.cpp:1583` | 1 |
| `intra::drZ2CuSource` | `src/l4_intra/intra.cpp:1608` | 1 |
| `intra::drPredictCuSource` | `src/l4_intra/intra.cpp:1642` | 1 |
| `intra::smoothPredictCuSourceRef` | `src/l4_intra/intra.cpp:1713` | 3 |
| `intra::predictBlockCuSource` | `src/l4_intra/intra.cpp:1771` | 1 |
| `intra::predictBlock8x8CuSource` | `src/l4_intra/intra.cpp:2355` | 1 |
| `intra::predictBlock16x16CuSource` | `src/l4_intra/intra.cpp:2837` | 1 |
| `intra::predictBlock32x32CuSource` | `src/l4_intra/intra.cpp:3296` | 1 |
| `intra::predictBlock64x64CuSource` | `src/l4_intra/intra.cpp:3763` | 1 |
| `motion::sad8x8CuSource` | `src/l5_motion/motion.cpp:21` | 1 |
| `motion::sad4x4CuSource` | `src/l5_motion/motion.cpp:111` | 1 |
| `pipeline::subtractCuSource` | `src/l6_pipeline/pipeline.cpp:35` | 5 |
| **Total** | | **35** |

A text audit of the 16 source strings (probe `build/_kernel_text_audit.cpp`)
measured:

| Property | Count |
|---|---|
| `__shared__` declarations | 44 |
| `__syncthreads()` calls | 21 (a 22nd raw match is a comment at `src/l4_intra/intra.cpp:3774`) |
| `__shfl*`, `__syncwarp`, `__ballot*`, `__activemask`, `warpSize`, `laneid`, `__any(`, `__all(` | 0 |
| `float` / `double` tokens | 0 / 0 |
| `__launch_bounds__(1024)` | 2 (`src/l4_intra/intra.cpp:3489` and `src/l4_intra/intra.cpp:3903`) |

Largest shared-memory objects are `__shared__ int sbuf[4096]` = 16,384 B in
`src/l3_transforms/transform.cpp:7722` and `src/l3_transforms/transform.cpp:9564`
and `__shared__ int eobPos[1024]` = 4,096 B in the quant kernels (for example
`src/l3_transforms/transform.cpp:10160`). All are far below the 48 KiB default
per-block limit that every target supports. The largest block dimension
launched is 1024 threads (`src/l3_transforms/transform.cpp:9937`; tests also
launch 1024). `predict_block_32x32` carries `__launch_bounds__(1024)` because
of the register budget described at `src/l4_intra/intra.cpp:3311-3316`.

### 2.4 NVRTC and execution evidence

Measured on this machine with CUDA 12.2 NVRTC (probe
`build/_arch_probe.py`, `build/_kernel_arch_matrix.cpp`,
`build/_native_arch_exec.cpp`, `build/_native_quant86_exec.cpp`):

- **Accepted targets.** NVRTC 12.2 compiled a trivial kernel for
  `compute_50`, `compute_52`, `compute_53`, `compute_60`, `compute_61`,
  `compute_62`, `compute_70`, `compute_72`, `compute_75`, `compute_80`,
  `compute_86`, `compute_87`, `compute_89` and `compute_90`. It rejected
  `compute_99` with NVRTC error 5 ("invalid value for --gpu-architecture
  (-arch)").
- **Emitted PTX.** For `compute_61`, `compute_70`, `compute_72`,
  `compute_75`, `compute_80`, `compute_86` and `compute_87` the PTX header is
  `.version 8.2` with `.target sm_61` / `sm_70` / `sm_72` / `sm_75` /
  `sm_80` / `sm_86` / `sm_87` respectively.
- **Real targets also work but are not what the runtime reads.** NVRTC
  accepted `sm_61`, `sm_70`, `sm_75`, `sm_86`, `sm_87`, `sm_89`, `sm_90`
  and produced both PTX and CUBIN (for the trivial kernel: `sm_61` CUBIN
  5,544 B, `sm_86` CUBIN 6,216 B). `gpurt` currently only calls
  `nvrtcGetPTX`, so only the `compute_*` virtual-target path is usable
  without changing the loader.
- **Compile matrix:** all 16 embedded kernel sources compile with NVRTC 12.2
  for every one of `compute_61`, `compute_70`, `compute_72`, `compute_75`,
  `compute_80`, `compute_86`, `compute_87`, `compute_89` and `compute_90`:
  `16/16 pass` on each target, 0 failures (144 compilations, 61.3 s
  wall-clock, about 0.43 s per compilation on this host).
- **Native execution on the RTX 3090 (`sm_86`):** a trivial `add` kernel
  compiled for `compute_61`, `compute_70`, `compute_75`, `compute_80` and
  `compute_86` each loaded and returned `2,3,4,5` (expected `{1,2,3,4} + 1`).
  The real `quant_dequant_64x64_token` kernel compiled for `compute_86`
  matched the host `quantizeFp64x64Token` bit-for-bit at q=100 and q=0
  (`bit_exact=yes`, `eob=1024`); the same kernel compiled for `compute_61`
  also matched.
- **Existing tests with `compute_61` PTX on the RTX 3090:**
  `build/src/l2_gpurt/Release/av1_l2_gpurt_tests.exe` reported 7 test cases /
  7 passed, 19 assertions / 19 passed; the l3 test filter `gpu
  quant_dequant_64x64_token matches host quantizeFp64x64Token` reported 1
  passed (2 assertions) and 251 skipped.

Conclusion from the measurements: **the 16 kernel sources are already
portable at NVRTC compile time for all requested targets**. The missing
upgrade is not a kernel rewrite; it is runtime target selection, migration of
the 106 hardcoded call sites, a per-target compile matrix and per-card
hardware validation.

### 2.5 Existing documents and stale items found

- `README.md:10-17`, `docs/development.md:10-14` and
  `docs/project_status.md:5-12` describe the target as Pascal (`sm_61`) and
  say kernels are compiled for `compute_61`.
- `docs/cuport_design_2026-12-22.md:200-201` lists CuPort's GPU targets as
  Pascal (`sm_61`), Volta (`sm_70`) and Turing (`sm_75`) - Ampere is absent.
  `docs/cuport_design_2026-12-22.md:270-272` records the cross-arch
  divergence risk.
- `tools/cuport/gencuda.ps1:411` and `tools/cuport/genhybrid.ps1:411` emit
  candidate comments naming `sm_61`, `sm_70`, `sm_75` only, and their compile
  check uses `-arch=sm_61` at `tools/cuport/gencuda.ps1:516` and
  `tools/cuport/genhybrid.ps1:516`. CuPort is not a gate, but if its output is
  meant for Ampere the list needs `sm_80`/`sm_86`/`sm_87`.
- **Stale mutation record:** `tools/mutation_l0_l5.txt:20` says the
  `compileToPtx` arch mutation was killed by adding a `compute_99` rejection
  fixture to `test_gpurt.cpp`. The current
  `src/l2_gpurt/tests/test_gpurt.cpp` has no `compute_99` (or any invalid-arch)
  test; all 5 `compute_` literals in it are `compute_61`. That regression test
  should be restored in slice 1 below.
- `docs/index.md` is updated in the same edit as this document, as required.

---

## 3. Architecture target matrix and selection policy

### 3.1 Targets

The proposed supported target set is **`compute_61`, `compute_70`,
`compute_72`, `compute_75`, `compute_80`, `compute_86`, `compute_87`**:

| Family | Compute capability | NVRTC target | Example hardware | Status |
|---|---|---|---|---|
| Pascal | 6.1 | `compute_61` | GTX 1060/1070/1080/1080 Ti, P4/P6/P40, GTX 10xx | Existing baseline |
| Volta | 7.0 | `compute_70` | V100, Titan V, Quadro GV100 | New target |
| Volta | 7.2 | `compute_72` | Jetson AGX Xavier / Xavier NX | New target (optional hardware) |
| Turing | 7.5 | `compute_75` | RTX 2060/2070/2080 (Super/Ti), GTX 16xx, T4, Quadro RTX | New target |
| Ampere | 8.0 | `compute_80` | A100, A30 | New target |
| Ampere | 8.6 | `compute_86` | RTX 30xx, RTX A4000/A5000/A6000, A10, A40 | New target; this machine is 8.6 |
| Ampere | 8.7 | `compute_87` | Jetson AGX Orin / Orin NX | New target (optional hardware) |

Out of scope for this upgrade (not requested): Pascal `sm_60` (P100), Ada
`sm_89` (RTX 40xx), Hopper `sm_90`. NVRTC 12.2 can compile for `compute_60`,
`compute_89` and `compute_90` (measured above), so adding them later is a
table entry plus hardware validation, not a redesign. On `sm_60`, the
existing `compute_61` PTX cannot run at all (PTX requires device capability
>= its target).

### 3.2 Runtime selection policy

Add one resolver in `l2_gpurt`; every runtime call uses it:

1. If the environment variable `CUSV1_CUDA_ARCH` is set, parse it as
   `compute_<major><minor>` and require it to be in the supported list.
   Any other value is a hard error that names the value and the supported
   list. This override exists for tests and for forcing a target during
   benchmarking; it is never silently ignored.
2. Otherwise query the compute capability of the active device:
   `CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR` and `_MINOR`
   (attributes 75 and 76 in `cuda.h`).
3. The active device is the device of the current CUDA context when an
   external context is adopted (the FFmpeg context path in
   `src/l20_api/av1_gpu_enc.cpp:1237-1242`), otherwise device 0 (the same
   device `gpurt::context()` selects at `src/l2_gpurt/gpurt.cpp:61`).
4. Map exactly: 6.1 -> `compute_61`; 7.0 -> `compute_70`; 7.2 ->
   `compute_72`; 7.5 -> `compute_75`; 8.0 -> `compute_80`; 8.6 ->
   `compute_86`; 8.7 -> `compute_87`. Any other capability is a hard error
   naming the device, its capability and the supported list (fail closed; no
   silent fallback to `compute_61`, because a fallback for an untested
   architecture would look like support without being validated).

### 3.3 Virtual target vs real target

Use `compute_XX` (virtual architecture), not `sm_XX` (real architecture),
for the runtime path:

- `compute_XX` makes NVRTC emit PTX. The existing code reads PTX with
  `nvrtcGetPTXSize` / `nvrtcGetPTX` (`src/l2_gpurt/gpurt.cpp:223-225`) and
  loads it with `cuModuleLoadData` (`src/l2_gpurt/gpurt.cpp:147`); the driver
  JIT-compiles that PTX for the actual device.
- `sm_XX` makes NVRTC emit CUBIN, which must be read with `nvrtcGetCUBIN`.
  It would require a second output path in `gpurt`, would lose PTX forward
  compatibility, and is unnecessary for this upgrade. (Measured: NVRTC 12.2
  does accept both forms.)

---

## 4. Required upgrades

### 4.1 `l2_gpurt`: architecture resolver and safe compile API

Add to `src/l2_gpurt/gpurt.h` / `src/l2_gpurt/gpurt.cpp` (names are
recommended, not yet implemented):

```cpp
namespace gpurt {

struct DeviceInfo {
    int device = 0;
    int major = 0;
    int minor = 0;
    std::string name;
};

// The supported NVRTC virtual targets, in ascending order:
// {"compute_61", "compute_70", "compute_72", "compute_75",
//  "compute_80", "compute_86", "compute_87"}.
std::vector<std::string> supportedArchs();

// Pure mapping, no CUDA call: (8, 6) -> "compute_86"; unknown -> error.
std::string archStringForComputeCapability(int major, int minor);

// Driver query. device < 0 means the current context's device when a context is
// adopted, otherwise device 0.
DeviceInfo deviceInfo(int device = -1);

// Returns the resolved target: CUSV1_CUDA_ARCH if set (validated), else the
// exact target for the active device's compute capability.
std::string targetArch();

// Existing explicit-target entry point (kept for compile matrices and negative tests).
std::optional<std::string> compileToPtx(const std::string& source, const std::string& arch);

// New convenience overload: resolves targetArch().
std::optional<std::string> compileToPtx(const std::string& source);

// New fail-loud entry point: never returns an empty optional; the exception text
// contains the selected arch, source name if available, and the NVRTC log.
std::string compileToPtxOrThrow(const std::string& source, const std::string& arch);

}  // namespace gpurt
```

Why each piece is needed:

- **`targetArch()` is the single source of truth.** Every runtime call site
  must stop passing a literal. `supportedArchs()` is the allowlist used by
  `targetArch()`, the env override and the compile-only matrix; it should be
  defined in exactly one place in `gpurt.cpp`.
- **`deviceInfo(-1)` respects adopted contexts.** `Av1GpuEnc` can adopt an
  external `CUcontext` on an arbitrary device
  (`src/l20_api/av1_gpu_enc.cpp:1237-1242`); resolving target from device 0
  would be wrong in a multi-GPU FFmpeg process. `cuCtxGetDevice` on the
  currently-bound context gives the right device.
- **Fail closed on unknown capability.** Devices outside the table get an
  explicit error, not a guessed target.
- **`compileToPtxOrThrow` fixes a latent crash.** Today every caller writes
  `*gpurt::compileToPtx(...)`; if NVRTC ever returns `nullopt` that
  dereferences an empty `std::optional` (undefined behavior). Once the target
  varies by machine, an architecture-specific compile failure must produce a
  clear error instead. The existing `compileToPtx` keeps its `std::optional`
  return for tests.
- **Error text must carry diagnostics.** On `cuModuleLoadData` failure
  include the device name, compute capability, selected arch and driver
  version. A too-old driver returns `CUDA_ERROR_UNSUPPORTED_PTX_VERSION`
  (value 222 in `cuda.h`) because NVRTC 12.2 emits PTX ISA 8.2.

Optional (not required for correctness): cache compiled PTX per
`(source content, arch)` so repeated calls such as
`quantDequant64x64Token` do not recompile through NVRTC on every call
(`src/l3_transforms/transform.cpp:9906` recompiles per call today).

### 4.2 Migrate every hardcoded call site

Replace the 106 `"compute_61"` literals from section 2.2:

| File | Count | Required change |
|---|---|---|
| `src/l3_transforms/transform.cpp` | 1 | line 9906: `compileToPtxOrThrow(quantCuSource(), gpurt::targetArch())` |
| `src/l2_gpurt/tests/test_gpurt.cpp` | 5 | Execution tests use resolved target; keep explicit `compute_61` for the Pascal-target compile-only test; add invalid-arch test |
| `src/l3_transforms/tests/test_transform.cpp` | 10 | Use resolved target; add PTX `.target` assertion |
| `src/l4_intra/tests/test_intra.cpp` | 15 | Use resolved target; add PTX `.target` assertion |
| `src/l5_motion/tests/test_motion.cpp` | 2 | Use resolved target; add PTX `.target` assertion |
| `src/l6_pipeline/tests/test_pipeline.cpp` | 63 | Use resolved target; add PTX `.target` assertion |
| `tools/bench/bench.cpp` | 10 | Use resolved target; print the selected target and device in the bench report |

The execution tests should assert that the PTX they received really targets the
resolved architecture: add a small helper that reads the `.target sm_XX` line
from the PTX and check it equals `sm_` + the device's `major.minor` digits.
Without that assertion a stale hardcoded literal would silently pass on a
Pascal card and silently use forward-compat PTX on every other card.

After migration, a source search for `compute_61` should find it only in
`gpurt.cpp`'s target table and in explicit-target compile/negative tests.

### 4.3 Compile-only architecture matrix test

Add one CTest executable (for example `av1_kernel_arch_matrix_tests`,
registered as `kernel_arch_matrix`) that:

1. Calls all 16 `*CuSource()` functions.
2. For each of the 7 supported targets (`supportedArchs()`) compiles all 16
   with `gpurt::compileToPtx(source, arch)` and requires a value:
   7 x 16 = 112 compilations.
3. Asserts that `compute_99` fails (this is the restored discriminating check
   from the stale mutation record; it proves the `--gpu-architecture` option
   is actually forwarded and the matrix is not a rubber stamp).
4. Does not require a GPU: NVRTC compilation is host-side, so this runs on
   every machine and catches architecture-specific compile regressions
   without hardware.

Measured budget: 61.3 s for 144 compilations (0.43 s each), so 112
compilations cost about 48 s on this host. That is a real cost next to the
current ~404 s suite and should be accounted for when choosing the target
list; a reduced list must still include at least `compute_61`, `compute_70`,
`compute_75`, `compute_80`, `compute_86` and `compute_87`.

### 4.4 Execution-test guards and logging

In every GPU test that currently checks only `gpurt::deviceCount() == 0`:

- After the existing no-device skip, call `gpurt::targetArch()` inside a
  guard: if the device's compute capability is unsupported, print
  `SKIP: unsupported GPU compute capability <major>.<minor>` and return.
- On a supported device, print one line naming the GPU, its compute
  capability and the selected target (for example `GPU target: compute_86
  (NVIDIA GeForce RTX 3090, cc 8.6)`) so the CTest log is itself evidence of
  which architecture ran.
- Keep the existing `SKIP:` prefix semantics from `AGENTS.md` section 8.

The GPU-skipped tests are currently in: `src/l2_gpurt/tests/test_gpurt.cpp`
(4 skip sites), `src/l3_transforms/tests/test_transform.cpp` (11),
`src/l4_intra/tests/test_intra.cpp` (51),
`src/l5_motion/tests/test_motion.cpp` (2),
`src/l6_pipeline/tests/test_pipeline.cpp` (17),
`tools/cli/tests/test_cli.cpp` (1), plus `tools/bench/bench.cpp` and
`tools/bench_matrix/bench_matrix.cpp`.

### 4.5 CMake / build-system changes

- Rename `project(av1_gpu_pascal LANGUAGES CXX)` at `CMakeLists.txt:2` to a
  neutral name (for example `cusv1`); the target names (`av1_gpu_cli`,
  `av1_gpurt`, ...) do not change.
- Keep CUDA as a runtime NVRTC dependency only: do **not** add
  `enable_language(CUDA)` or `CMAKE_CUDA_ARCHITECTURES`. One binary must run
  on all supported cards; the architecture is data selected at runtime.
- Add an explicit configure-time check that CUDAToolkit >= 12.2 is found
  (`find_package(CUDAToolkit 12.2 REQUIRED)` or an equivalent message in
  `src/l2_gpurt/CMakeLists.txt`), because the target allowlist and PTX
  version are tied to NVRTC 12.2. Today `CMakeLists.txt:30` uses `QUIET` and
  the tests silently rely on `CUDAToolkit_BIN_DIR` for the NVRTC builtins DLL.
- Note for deployment: the NVRTC probe on this machine failed with NVRTC error
  7 until `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin` was
  on `PATH`, because `nvrtc64_120_0.dll` needs
  `nvrtc-builtins64_122.dll`. The CTest helper prepends
  `CUDAToolkit_BIN_DIR` (`CMakeLists.txt:31-37`); the CLI/FFmpeg deployment
  must keep the CUDA `bin` directory on `PATH` or ship those DLLs.

### 4.6 CuPort (optional, not a gate)

Update the CuPort CUDA/hybrid candidate generator's target list and comments
to include Ampere `sm_80` / `sm_86` / `sm_87` alongside `sm_61` / `sm_70` /
`sm_75` (`tools/cuport/gencuda.ps1:411`, `tools/cuport/genhybrid.ps1:411`
and the `-arch=sm_61` compile checks at `tools/cuport/gencuda.ps1:516`,
`tools/cuport/genhybrid.ps1:516`). CuPort candidates are never promoted
without differential parity and are not an input to CTest or the golden gate;
this is a consistency item.

---

## 5. Cross-architecture correctness analysis

| Risk | Evidence from this tree | Required handling |
|---|---|---|
| Volta+ Independent Thread Scheduling breaks warp-synchronous assumptions | A search of all 16 embedded kernel source strings found 0 `__shfl*`, `__syncwarp`, `__ballot*`, `__activemask`, `warpSize`, `laneid`, `__any(`, `__all(`; synchronization is block-wide `__syncthreads()` (21 calls) plus 44 `__shared__` declarations | Keep the audit as a guard; any future kernel that uses warp intrinsics or assumes lockstep must use `__syncwarp()` and be run on real Volta+ hardware. Static absence of intrinsics does not prove absence of a shared-memory race, so per-card execution is the acceptance test |
| Shared-memory limits differ (Pascal 48 KiB/block; Volta 96 KiB; Turing 64 KiB; Ampere GA100 163 KiB, GA10x 99 KiB opt-in) | Largest kernel shared object is 16,384 B (`sbuf[4096]` int, `src/l3_transforms/transform.cpp:7722` and `:9564`); default per-block limit on the measured RTX 3090 is 49,152 B and opt-in is 101,376 B; `gpurt::Kernel` sets no function attributes | No opt-in needed today. If a future kernel exceeds 48 KiB of shared memory, extend `gpurt::Kernel` with `cuFuncSetAttribute(CU_FUNC_ATTRIBUTE_MAX_DYNAMIC_SHARED_SIZE_BYTES, ...)` and test per target |
| Block-size / register-file limits | Max launched block is 1024 threads; measured RTX 3090 limits: 1024 threads/block, 65,536 registers/block. `predict_block_32x32` and `predict_block_64x64` carry `__launch_bounds__(1024)` (`src/l4_intra/intra.cpp:3489`, `src/l4_intra/intra.cpp:3903`); the 32x32 note is at `src/l4_intra/intra.cpp:3311-3316` | All targets allow 1024 threads and 65,536 registers per block; re-run `ptxas -v` register/spill review per target (AGENTS.md section 9 checklist). Occupancy differs by SM and must not be relied on for correctness |
| Floating-point contraction / rounding differences between architectures | Text audit of the 16 embedded kernel sources: 0 `float`, 0 `double` tokens. All embedded GPU kernels are integer-only; the FP code in `src/l10_filters` and `src/l11_resize` is host C++ | No GPU FP tolerance is needed today. Any future GPU kernel with floating point follows the AGENTS.md section 9 rule: tolerance decided and documented before the first RED test |
| Driver/PTX version mismatch | NVRTC 12.2 emits PTX `.version 8.2`; driver on this machine is 591.86 (`cuDriverGetVersion` 13010). `cuda.h` defines `CUDA_ERROR_UNSUPPORTED_PTX_VERSION = 222` | Keep CUDA 12.2 pinned; include driver version and selected arch in load errors; document that a CUDA 12.2-capable driver is required. Newer toolkits may drop older architectures, so a toolkit upgrade requires re-probing the allowlist |
| Unsupported or future GPU | No device query exists today; a `compute_61` PTX module is forward-compatible only to devices with capability >= 6.1 | Fail closed on unknown compute capability; env override `CUSV1_CUDA_ARCH` for deliberate experiments |
| Multi-GPU / external context | `Av1GpuEnc` adopts an external context at `src/l20_api/av1_gpu_enc.cpp:1237-1242`; `gpurt::context()` always picks device 0 when self-created (`src/l2_gpurt/gpurt.cpp:61`) | Resolve target from the adopted/current context's device (`cuCtxGetDevice`) when one is active |
| Stale hardcoded target in future code | 106 literal occurrences today | After migration, only `gpurt.cpp`'s target table and explicit-target tests may name `compute_61`; verify with a source search in review |

---

## 6. Ordered implementation slices (TDD)

Each slice follows the AGENTS.md three-laws discipline: a failing test first,
the minimum code to pass, then the full suite. Only slices 0-7 are code
changes; slice 8 needs hardware.

| Slice | Behavior | RED test | GREEN change | Acceptance |
|---|---|---|---|---|
| 0 | This document | - | `docs/multi_arch_gpu_upgrade_2026-12-27.md`; one row in `docs/index.md` | ASCII-only; `tools/cite_check.ps1 -Doc` reports no unresolved/out-of-range citations |
| 1 | Pure capability-to-target mapping and allowlist | `test_gpurt.cpp`: `archStringForComputeCapability(6,1) == "compute_61"`, `(7,0) == "compute_70"`, `(7,2) == "compute_72"`, `(7,5) == "compute_75"`, `(8,0) == "compute_80"`, `(8,6) == "compute_86"`, `(8,7) == "compute_87"`; `(6,0)` and `(9,9)` throw; `supportedArchs()` has 7 entries. Also restore `compileToPtx(src, "compute_99") == nullopt` | Mapping and allowlist in `gpurt.cpp` | Build fails before implementation; test output becomes green |
| 2 | Device discovery and target resolution | On the RTX 3090: `deviceInfo().name == "NVIDIA GeForce RTX 3090"`, major 8, minor 6, `targetArch() == "compute_86"`; env override valid changes target and invalid throws; skip if no device | `deviceInfo`, `targetArch`, env parsing (`cuCtxGetDevice` when adopted) | RED then green on this machine; skip path tested when deviceCount == 0 |
| 3 | Safe compile helper | Compile a trivial kernel for every `supportedArchs()` entry; `compileToPtxOrThrow(src, "compute_99")` throws and the message contains `compute_99`; PTX `.target` for `targetArch()` equals `sm_86` on this machine | `compileToPtx(source)` overload, `compileToPtxOrThrow`, `.target` helper | Full suite green |
| 4 | Compile-only matrix | New CTest target runs 16 sources x 7 targets and the `compute_99` negative check | `av1_kernel_arch_matrix_tests` and `av1_cuda_test(kernel_arch_matrix ...)` | 112/112 compile passes; `compute_99` fails; CTest target count 23 -> 24 |
| 5 | Production quant wrapper uses the resolved target | `quantDequant64x64Token` passes bit-exact on the RTX 3090 and its PTX `.target` equals the device target | `src/l3_transforms/transform.cpp:9906` uses `gpurt::targetArch()` | l3 GPU test green, full suite green |
| 6 | Migrate all test and bench call sites | Each layer's GPU tests receive PTX whose `.target` matches `targetArch()`; on a non-Pascal card a hardcoded `compute_61` would fail the `.target` assertion | 5 + 10 + 15 + 2 + 63 + 10 call sites replaced | Full CTest green; `tools/bench` prints selected target |
| 7 | CMake/toolkit cleanup | Configure error when CUDAToolkit < 12.2 (or missing) | Rename project; version check; docs updated (README/development/project_status Pascal statements) | Full suite green |
| 8 | Real-hardware validation | Run the section 7 matrix on a Volta, a Turing and an Ampere card (plus Pascal regression) | No code change unless a card exposes a failure | Dated evidence per card; only measured cards are marked validated |

The key RED for slices 5-6 is the PTX `.target` assertion: on the RTX 3090 a
hardcoded `compute_61` fails it (`sm_61` != `sm_86`), so the test proves the
resolved target is actually used rather than merely compiled.

---

## 7. Validation and acceptance per GPU family

For each card, record: GPU name, compute capability, driver version, CUDA
toolkit version, date, exact command and result.

| Check | Command | Required result |
|---|---|---|
| Build | `cmake -S . -B build -DCUDAToolkit_ROOT=<CUDA 12.2>` then `cmake --build build --config Release` | exit 0 |
| Full suite | `ctest --test-dir build -C Release` | 23/23 (24/24 after the matrix target); GPU tests must run, not print `SKIP: no CUDA device`, and must print the selected target |
| Compile matrix | `ctest --test-dir build -C Release -R kernel_arch_matrix` | 16/16 on each of the 7 targets; `compute_99` rejected |
| Golden gate | `cmake --build build --config Release --target golden_primitives`, then the byte-safe write and hash comparison in AGENTS.md section 6 | diff 0; expected file is 442 lines / 920,805 B at the recorded commit |
| Conformance matrix | `powershell -NoProfile -ExecutionPolicy Bypass -File tools\conformance_matrix.ps1` | recorded baseline at 9c6e05e was PASS 72 / FAIL 0 / SKIP 0; re-run and record per card |
| Decode verification | `powershell -NoProfile -ExecutionPolicy Bypass -File tools\verify_decode4.ps1` (and geometry/color variants) | every artifact content 1:1 against encoder reconstruction under libdav1d and libaom |
| Bitstream identity | Encode the committed fixtures with `av1_gpu_cli` on each card and compare against the committed `.obu` artifacts | byte-identical (the encode path is host compute today, so any difference is a bug to report) |
| Benchmark (Phase 2 only) | `tools/bench/av1_bench` | before/after lines with GPU name, driver and clocks recorded; no perf claim without paired lines |

Hardware status as measured on 2026-12-27:

| Family / target | Hardware present in this session? | Compile (NVRTC 12.2) | Execution |
|---|---|---|---|
| Pascal `compute_61` | No (dev box is RTX 3090) | 16/16 PASS | Not re-measured in this session |
| Volta `compute_70` | No | 16/16 PASS | NOT MEASURED |
| Volta `compute_72` | No | 16/16 PASS | NOT MEASURED |
| Turing `compute_75` | No | 16/16 PASS | NOT MEASURED |
| Ampere `compute_80` | No | 16/16 PASS | NOT MEASURED |
| Ampere `compute_86` | Yes: RTX 3090 | 16/16 PASS | Trivial `add` native run OK; `quant_dequant_64x64_token` native bit-exact at q=100 and q=0; existing `compute_61` tests pass (7/7 l2, 1/1 l3 quant) |
| Ampere `compute_87` | No | 16/16 PASS | NOT MEASURED |

---

## 8. What is proven and what is not

**Proven by measurement on 2026-12-27:**

- NVRTC 12.2 accepts every requested virtual target (`compute_70`,
  `compute_72`, `compute_75`, `compute_80`, `compute_86`, `compute_87`) and
  emits PTX `.version 8.2` with the matching `.target sm_XX`; `compute_99`
  is rejected with NVRTC error 5.
- All 16 embedded kernel source functions compile for all requested targets
  (and for `compute_61`, `compute_89`, `compute_90`): 16/16 each, 144
  compilations in 61.3 s.
- On the RTX 3090 (`sm_86`): native `compute_86` PTX loads and runs; the
  real quant kernel is bit-exact against the host; the existing `compute_61`
  PTX paths pass their tests.
- Static kernel audit: integer-only (0 `float`/0 `double`), no warp-shuffle
  or warp-vote intrinsics, 21 `__syncthreads()` calls, max shared usage
  16,384 B, max block 1024 threads.

**Not proven yet (must not be claimed as working):**

- Any execution on real Volta (`sm_70`/`sm_72`), Turing (`sm_75`), Ampere
  `sm_80` or `sm_87`, or Pascal `sm_61` hardware in this session - no such
  cards were attached.
- Full CTest / golden gate / conformance matrix / decode verification on a
  native per-card target: the code still hardcodes `compute_61`; this
  document is the plan to change that.
- Performance of native targets versus `compute_61` PTX JIT on each card.
  Performance is Phase 2 in this project and requires paired bench lines.

---

## 9. Exact measurement commands (2026-12-27)

Environment and device:

```powershell
nvidia-smi --query-gpu=name,compute_cap,driver_version,memory.total --format=csv
& "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin\nvcc.exe" --version
ctest --test-dir build -C Release -N
```

Hardcoded call-site inventory:

```powershell
Select-String -Path (Get-ChildItem src,tools -Recurse -Include *.cpp,*.h -File) -Pattern 'compute_61' -SimpleMatch
```

Existing GPU tests on this machine (PATH includes the CUDA 12.2 `bin`):

```powershell
& build\src\l2_gpurt\Release\av1_l2_gpurt_tests.exe
& build\src\l3_transforms\Release\av1_l3_transforms_tests.exe -tc="gpu quant_dequant_64x64_token matches host quantizeFp64x64Token"
```

Throwaway probes written under the gitignored `build/` directory for this
document (kept so the numbers can be re-derived; they are not part of the
build):

- `build/_arch_probe.py` - NVRTC accepted/rejected target list, PTX/CUBIN
  sizes.
- `build/_ptx_header_probe.py` - PTX `.version` / `.target` per target.
- `build/_kernel_arch_matrix.cpp` - the 16 x 9 NVRTC compile matrix.
- `build/_kernel_text_audit.cpp` - the text audit (float/double, barriers,
  shared memory, entries).
- `build/_native_arch_exec.cpp` - trivial `add` kernel compiled for
  `compute_61`/`70`/`75`/`80`/`86` and executed on the RTX 3090.
- `build/_native_quant86_exec.cpp` - real `quant_dequant_64x64_token`
  kernel compiled for `compute_61` and `compute_86` and compared with the
  host at q=100 and q=0.

Raw outputs of those probes are quoted verbatim in sections 2.1, 2.3 and 2.4.
