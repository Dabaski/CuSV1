# GPU first-wave investigation and implementation plan (2026-12-27)

Status: **PLAN ONLY - no GPU first-wave encoder code has been changed by this
document.**

Owner request: authorize GPU-first-wave investigation and implementation, but do
not begin a broad CUDA rewrite. First produce a written kernel-selection plan,
dependency analysis, correctness strategy, and measurable benchmark criteria.

## 1. Measured starting point

### Production behavior
- The production encode walk in `src/l6_pipeline/*`, `src/l20_api/av1_gpu_enc.cpp`
  and `tools/cli/*` performs host compute.
- The only production `.launch(` call in `src/` is in
  `transforms::quantDequant64x64Token` (`src/l3_transforms/transform.cpp`);
  its only current call site is a unit test, so the normal encode path launches
  no CUDA kernel.
- `src/l2_gpurt/gpurt.cpp` has both:
  - `Kernel::launch` = `cuLaunchKernel` + `cuCtxSynchronize` per call;
  - `Kernel::launchAsync` = `cuLaunchKernel` on the adopted stream with no
    per-launch context sync (currently exercised by l2 tests only).
- `DeviceBuffer::uploadFrom` / `downloadTo` use synchronous
  `cuMemcpyHtoD` / `cuMemcpyDtoH`.
- External `CUcontext` / `CUstream` adoption is implemented per encoder
  operation on the calling thread; the process-level NVRTC PTX cache is
  implemented in `gpurt::compileToPtx`.
- The production encoder has no B-frame / reorder queue; output is single
  keyframe, all-intra multi-frame, or low-delay P.

### Current `av1_bench` measurements (2026-12-27, RTX 3090, driver 591.86)

The no-cache diagnostic log `build/n2_ref_probe/av1_bench_nocache.log`
recorded host composite times and single-block GPU stage times. The GPU
composite verification is **not clean**: `gpu 4x4 lossless` verified, while all
other composite cases reported `VERIFY FAILED; timings withheld`. A rerun with
the PTX cache enabled exited 0 but showed the same verification pattern.

Current host composite medians (ms):
- 4x4 lossless: 0.565; 4x4 q100: 0.618
- 8x8 lossless: 1.296; 8x8 q100: 1.317
- 16x16 lossless: 0.989; 16x16 q100: 0.987
- 32x32 lossless: 3.443; 32x32 q100: 3.515
- 64x64 lossless: 12.426; 64x64 q100: 12.372

Current per-stage GPU single-block medians (ms, one synchronous launch per
stage; 4x4 / 8x8 / 16x16 / 32x32 / 64x64):
- `predict_block`: 0.084 / 0.086 / 0.064 / 0.090 / 0.055
- `subtract_plane`: 0.060 / 0.059 / 0.062 / 0.064 / 0.058
- `fwd_txfm_2d`: 0.059 / 0.059 / 0.059 / 0.102 / 0.096
- `quant_dequant`: 0.059 / 0.059 / 0.061 / 0.105 / 0.105
- `inv_txfm_2d_add`: 0.059 / 0.060 / 0.086 / 0.175 / 0.135

Interpretation: a synchronous per-block launch sequence is overhead-dominated
for small blocks and is not competitive with the host for 4x4/8x8/16x16.
Batching launches per stage/frame and/or fusing stage work is required before
GPU can plausibly beat the host. This matches the earlier benchmark record in
AGENTS.md (host 4x4L ~0.374 ms vs GPU ~227 ms) and the documented finding that
end-to-end encode is host compute.

Native FFmpeg host-compute benchmarks (`docs/ffmpeg_benchmarks_2026-12-27.md`)
are recorded separately: 33-frame 176x144 all-intra rtime 0.074 s, 32-frame
800x192 rtime 0.308 s, 20-frame 1280x720 rtime 1.170 s, 20-frame 64x64
low-delay P rtime 0.061 s. They are not GPU-first-wave results.

## 2. Kernel selection plan

### Selection criteria (all must hold for the first wave)
1. The kernel/stage is on the production encode path, not only a test helper.
2. Its GPU output is bit-exact to the host reference on repeated seeded,
   boundary and real FATE inputs, or it is rejected from the first wave.
3. It can be batched across independent blocks/subblocks so launch and sync
   overhead is amortized, or it is large enough (64x64) to matter alone.
4. It does not require moving the whole host mode-decision/RDO policy to GPU.
5. It has a clear before/after benchmark and correctness oracle.

### Existing GPU kernel inventory (source of truth)
- `src/l3_transforms/transform.cpp`:
  - `fwdTxfmCuSource()` embedded forward 1D/2D kernels;
  - `invTxfmCuSource()` embedded inverse kernels;
  - `quantCuSource()` including `quant_dequant_64x64_token`.
- `src/l4_intra/intra.cpp`:
  - `predictBlockCuSource()`, `predictBlock8x8CuSource()`,
    `predictBlock16x16CuSource()`, `predictBlock32x32CuSource()`,
    `predictBlock64x64CuSource()`;
  - `drZ1CuSource()`, `drZ2CuSource()`, `drZ3CuSource()`,
    `drPredictCuSource()`.
- `src/l5_motion/motion.cpp`: `sad8x8CuSource()`, `sad4x4CuSource()`.
- `src/l6_pipeline/pipeline.cpp`: `subtractCuSource()`.
- `tools/bench/bench.cpp` `GpuFrame<B>` is the existing per-block composition
  reference: predict, subtract, forward transform, optional quant/dequant,
  inverse transform+add.

### Ranked first-wave candidates
**Candidate 0 (prerequisite, not performance): repair `av1_bench` GPU
verification.** The bench verifies modes, reconstruction and coefficients
against the host frame functions. Until every geometry passes, no GPU kernel
timing is trustworthy as a parity baseline. First find the first divergent
stage for 8x8/lossless (the modes-first compare is implemented but verbose
output could not be captured before the diagnostic process crashed).

Diagnostic evidence gathered after this plan was first written:
- The bench has no verbose CLI switch; all verification calls pass
  `verbose = false`.
- A temporary build with `verbose = true` and unbuffered stdout exited
  `-1073740940` before emitting any mismatch detail. The temporary edits were
  reverted.
- A rerun with the PTX cache bypassed still reported `VERIFY FAILED` for the
  same composite cases, so the mismatch is not caused by the new NVRTC cache.
- A normal cache-enabled rerun exited 0 while still reporting the same
  `VERIFY FAILED` cases. Candidate 0 therefore remains unresolved.
- Found and fixed two benchmark-only omissions in `GpuFrame::runFrame`:
  the chosen intra angle delta was never uploaded to `dDelta_`, and the
  winner's derived luma `TxType` was never uploaded to `dType_` (the bench
  always executed DCT_DCT at angle 0). Both are now uploaded per block.
- ASan in `build-asan-dbg` localized the remaining heap corruption to a
  benchmark-only buffer size: `modes64L` and `modes64Q` were allocated with
  4 entries, while `encodeFrameAuto64x64` writes the 4x4 block grid (16
  entries). Fixed in `tools/bench/bench.cpp`.
- The 64x64 q100 bench path was also still using the retired 4096-position
  quant kernel; it now uses the production 1024-position token-domain kernel
  (`quant_dequant_64x64_token`) with compaction/expansion, matching the
  existing bit-exact GPU 64x64 q100 test.
- **C0 CLOSED (2026-12-27):** Release `av1_bench.exe` exits 0 and all 10 GPU
  composite cases (`4x4`/`8x8`/`16x16`/`32x32`/`64x64`, lossless and q100)
  verify and report timings. Debug ASan `av1_bench.exe` also exits 0 without
  an ASan report. Added CTest `av1_bench_verify`
  (`tools/bench/verify_bench.ps1`): `1/1 Test #25: av1_bench_verify ...
  Passed 73.10 sec`.
- Current clean baseline shows the synchronous per-block GPU path is still
  slower than host: 64x64 q100 host median 12.445 ms vs GPU composite
  median 44.334 ms (RTX 3090, driver 591.86, clocks 210/405 MHz). This is a
  correctness baseline, not a GPU speedup claim.

**Candidate 1: batched stage pipeline for 64x64 all-intra blocks.** The 64x64
host composite is the most expensive (about 12.2-12.4 ms/frame). The existing
64x64 GPU kernels (`predict_block_64x64`, `subtract_64x64_plane`,
`fwd_txfm_2d_64x64`, `quant_dequant_64x64_token`,
`inv_txfm_2d_add_64x64`) are already present in test/bench code. Start with
one 64x64 block per frame: remove per-launch `cuCtxSynchronize`, stage all
kernels on one explicit non-NULL `CUstream`, issue one stream synchronization
at the frame boundary, and use the existing PTX cache. Acceptance requires
bit-exact recon/coeffs against host for seeded and FATE inputs and a measured
median below the host 64x64 baseline on the same machine.

**Candidate 2: batched small-block stage launches (32x32, 16x16, 8x8, 4x4).**
Once stage output is proven correct, batch independent blocks into one launch
per stage (or a persistent/fused kernel) instead of one launch per block. The
existing GPU kernel sources are per-block/per-stage; they need grid/thread
expressions over multiple blocks and device buffers for whole planes. Reject a
geometry from the first wave if its measured GPU median does not beat host.

**Explicitly out of the first wave:** moving the full mode decision, RDO
search, rate-control/TPL, entropy coding, loop filters, film grain, or the
complete encoder walk to CUDA. Those are broad rewrites and must not be
presented as incremental adapter work. Also out of scope until a device-buffer
C ABI exists: zero-copy `AV_PIX_FMT_CUDA` input.

## 3. Dependency analysis

```
production encode (host decisions)
  -> src/l6_pipeline/pipeline.cpp encodeFrameAuto4x4/8x8/16x16/32x32/64x64(+Q)
     -> host intra prediction / residual / transforms / quant / recon
        (no production kernel launch today)
  -> src/l20_api/av1_gpu_enc.cpp
     -> Av1GpuEnc session (external CUcontext/CUstream per operation)
     -> optional quantDequant64x64Token wrapper (currently only a test calls it)
```

To introduce the first GPU wave, the following dependencies must be resolved:
1.
**Runtime primitives:** `gpurt::Kernel::launchAsync` is now used by the GPU64
   encode path (2026-12-29) with explicit `gpurt::synchronize()`; at the time of
   this 2026-12-27 plan it was unused by production.
`DeviceBuffer` still needs
   asynchronous/pinned staging or batched transfers if per-block H2D/D2H is not
   amortized.
A persistent GPU session stream is adopted per operation on the
   calling thread via `Av1GpuCfg.cuda_stream`.
2. **Per-frame buffers:** currently each host call uses stack/pipeline buffers.
   GPU needs device buffers for source/reference/pred/residual/coeff/recon and
   transfer points at frame boundaries, not per block.
3. **Kernel parameter/indexing:** current kernels are single-block kernels
   (grid/block for one block). Batched execution requires whole-plane indexing,
   block coordinates, strides, and tile/edge availability.
4. **Mode decision remains host:** if host still decides each block's mode,
   batched GPU stages can process independent blocks only after their
   references are reconstructed. First wave must preserve the exact host
   raster/availability dependencies or process only independent stages.
5. **Correctness oracle:** host frame functions (`encodeFrameAuto*` in
   `pipeline.cpp`) and `av1_bench` `GpuFrame::verify` provide the reference
   comparisons. FATE rows and committed OBU artifacts provide integration
   oracles.

## 4. Correctness strategy

1. **Do not change decisions or emitted bytes.** For every wave step, compare
   GPU output against host for:
   - mode maps, reconstruction pixels, and coefficients on all bench geometries;
   - existing GPU unit tests and full CTest;
   - committed bitstream artifacts (packet bytes must remain identical when GPU
     acceleration is enabled);
   - FATE single/multi-frame rows (including 10-bit where applicable).
2. **Gate the new path behind an explicit runtime/build switch during bring-up**
   so host and GPU can run on identical inputs. Remove or default-on only after
   parity and performance evidence exists.
3. **RED/GREEN TDD per kernel:** write a failing GPU-vs-host stage test first;
   capture RED output; implement the kernel/batching; rerun the full suite.
4. **Boundary inputs:** all benchmark geometries (4x4, 8x8, 16x16, 32x32,
   64x64), lossless and q100, edge blocks and non-square SAR/FATE normalizations.
5. **Bench verification is a hard gate for timing:** if GPU vs host differs,
   print and fail; never report timings with withheld/failed verification.
6. **No-driver behavior:** keep `gpurt::deviceCount()==0` skip path intact; do
   not weaken existing GPU-machine tests.

## 5. Measurable benchmark criteria

For every kernel or batching change, run `tools/bench` (`av1_bench.exe`) on the
same machine/config with the CUDA 12.2 bin directory on PATH, and record:
- `nvidia-smi` GPU/driver/clocks output printed by the benchmark;
- verification result (must be PASS, not `VERIFY FAILED`);
- host median/min and GPU median/min for each geometry/mode;
- number of launches, synchronization points, and bytes transferred per frame;
- `ptxas -v` register/spill output for any new/modified kernel;
- end-to-end `av1_gpu_cli --bench` or FFmpeg `-benchmark` fps/runtime on a
  complete clip.

Proposed first-wave acceptance criteria:
- **C0:** `av1_bench` GPU verification PASS for all benchmark geometries
  (currently only 4x4 lossless passes).
- **C1:** At least one production-relevant configuration (64x64 in first wave,
  then 32x32/16x16/8x8/4x4) has GPU median strictly below the paired host
  median on the same run, with bit-exact recon/coeffs/modes and no regression
  in other verified cases; otherwise the measured gap is reported and the
  owner decides whether to accept it.
- **C2:** Full CTest 24/24, GATE byte-identical, and FFmpeg native encode
  packets unchanged/verified.
- **C3:** If a kernel is rejected on performance, record its measured numbers
  and leave the host path; do not claim a GPU speedup.

Pairs must be recorded before/after in the same commit message per AGENTS.md
section 10. Historical numbers are context only, not current measurements.

## 6. Proposed execution order
1. Fix and document the `av1_bench` GPU composite verification failure (mode,
   recon, or coefficient stage; first divergent stage and geometry).
2. Add the asynchronous/stream-batched 64x64 stage path and verify bit-exactness.
3. Measure; if profitable, extend to 32x32, 16x16, 8x8, 4x4 batching.
4. Only after GPU compute is profitable and verified, evaluate zero-copy
   `AV_PIX_FMT_CUDA` through a device-pointer/device-buffer C ABI.
5. If no configuration wins after honest batching, present the quantified gap
   for explicit owner acceptance instead of forcing a rewrite.

## C1 implementation result (2026-12-27): bit-exact, performance rejected

Implemented a narrow 64x64 monochrome all-intra GPU path behind both switches:
- Compile-time: CMake `AV1_ENABLE_GPU_64X64` (default `OFF`), defining
  `AV1_ENABLE_GPU_64X64=1`; source `src/l6_pipeline/gpu_intra64.cpp`.
- Runtime: `Av1GpuCfg.use_gpu_64x64` (default 0) and FFmpeg AVOption `-gpu`
  (default false) mapped to it.
- Host mode decision is preserved; the GPU runs prediction, subtraction,
  forward transform, 1024-position token-domain quant/dequant, and inverse
  transform+add. Workspace and kernels are cached per thread/context; one
  packed argument upload is used; launches use `launchAsync` and explicit
  `gpurt::synchronize()` at batch boundaries (3 synchronizations).
- `src/l6_pipeline/tests/test_pipeline.cpp` new case
  `gpu 64x64 mono all-intra experimental path matches host bit-exactly`:
  qindex 0, 50 and 100; modes, all 4096 coefficients, all 4096 recon samples
  and emitted tile bytes identical: **27,472/27,472 assertions passed**.
- `AV1_ENABLE_GPU_64X64=OFF` build: 1 case passed with explicit
  `SKIP: AV1_ENABLE_GPU_64X64 not compiled`.

Measured with `build/tools/bench/Release/av1_gpu64_bench.exe` (3 warm-up + 10
measured runs per invocation, five independent invocations; ms):

| Run | host full | GPU full | upload | download | kernel/sync | GPU stage total | host decision |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0.728100 | 1.208500 | 0.199200 | 0.177500 | 0.167700 | 1.071500 | 0.527700 |
| 2 | 0.772500 | 1.309400 | 0.194200 | 0.213000 | 0.237800 | 1.213600 | 0.534600 |
| 3 | 0.744500 | 1.292800 | 0.252000 | 0.217400 | 0.212600 | 1.323800 | 0.531100 |
| 4 | 0.750100 | 1.311200 | 0.191400 | 0.208600 | 0.189600 | 1.205800 | 0.529000 |
| 5 | 0.748500 | 1.245100 | 0.200600 | 0.193600 | 0.228700 | 1.157500 | 0.539900 |
| Median | **0.748500** | **1.292800** | **0.199200** | **0.208600** | **0.212600** | **1.205800** | **0.531100** |

Measured GPU-full improvement: **-72.7%** (slower), far below the required
+10% median improvement. The host decision alone is 0.5311 ms median of the
0.7485 ms host full encode; after also allowing for measured emission/glue
overhead, the available budget for all GPU transfer and kernel work is only
about 0.056 ms, while the measured upload+download+kernel/sync median is
0.6204 ms. Candidate C1 is therefore **REJECTED on performance**, while its
bit-exact correctness test and switch plumbing are retained (default OFF/false).
It must not be described as a landed GPU speedup.

## 7. Decisions requested before implementation (recorded 2026-12-27)
- Plan approved as the scope of the GPU-first-wave work.
- Switch decision: both a compile-time option (`AV1_ENABLE_GPU_64X64`, default
  OFF) and a runtime switch (`Av1GpuCfg.use_gpu_64x64` / FFmpeg `-gpu`,
  default false).
- Acceptance threshold: at least a repeatable +10% median improvement on at
  least one production-relevant geometry, with at least five measured runs per
  configuration excluding warm-up, and separate transfer/kernel/total/host
  reporting.
- C1 measured -72.7% (slower) and was rejected as a speedup; on 2026-12-27 the
  owner accepted the quantified C1 performance gap, directed C2 profiling and
  architectural design, and did not authorize a larger GPU rewrite yet.
