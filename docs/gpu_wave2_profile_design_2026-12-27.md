# C2 GPU profiling and architecture design (2026-12-27)

Status: profiling and design only. The owner accepted C1's quantified performance
gap on 2026-12-27 and directed C2 profiling/architectural design without
committing to a larger GPU rewrite. C1 stays bit-exact, compiled only with
`AV1_ENABLE_GPU_64X64=ON` (default OFF), and selected at run time only with
`Av1GpuCfg.use_gpu_64x64=1` / FFmpeg `-gpu` (default false).

## 1. Clean C0 baseline (measured)

Command:
```powershell
$env:PATH = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin;' + $env:PATH
build\tools\bench\Release\av1_bench.exe > build\n2_ref_probe\av1_bench_c2.log 2>&1
```
Exit code: `0`. GPU: `NVIDIA GeForce RTX 3090, 591.86, 1695 MHz, 9751 MHz`.
All 10 GPU composite cases passed verification.

| Case | Blocks | Host median ms | GPU median ms | GPU/host | Host us/block | GPU us/block |
|---|---:|---:|---:|---:|---:|---:|
| 4x4 lossless | 256 | 0.566 | 300.978 | 531.8x | 2.21 | 1175.7 |
| 4x4 q100 | 256 | 0.631 | 359.229 | 569.3x | 2.46 | 1403.2 |
| 8x8 lossless | 64 | 1.305 | 87.509 | 67.1x | 20.39 | 1367.3 |
| 8x8 q100 | 64 | 1.325 | 97.614 | 73.7x | 20.70 | 1525.2 |
| 16x16 lossless | 16 | 0.908 | 15.046 | 16.6x | 56.75 | 940.4 |
| 16x16 q100 | 16 | 0.921 | 19.252 | 20.9x | 57.56 | 1203.3 |
| 32x32 lossless | 16 | 3.270 | 27.284 | 8.3x | 204.38 | 1705.3 |
| 32x32 q100 | 16 | 3.299 | 35.179 | 10.7x | 206.19 | 2198.7 |
| 64x64 lossless | 16 | 12.269 | 35.806 | 2.9x | 766.81 | 2237.9 |
| 64x64 q100 | 16 | 12.255 | 40.290 | 3.3x | 765.94 | 2518.1 |

The synchronous per-block GPU path is slower than host for every geometry.
Small blocks are dominated by launch/sync and transfer overhead; even64x64 is
about3x slower than host.

## 2. Per-stage single-block GPU cost (measured, same run)

Each value is a separate synchronous launch (`Kernel::launch` includes
`cuCtxSynchronize`) on a mid-frame block with both edges available, median ms:

| Stage | 4x4 | 8x8 | 16x16 | 32x32 | 64x64 |
|---|---:|---:|---:|---:|---:|
| predict_block | 0.083 | 0.083 | 0.083 | 0.083 | 0.084 |
| subtract_plane | 0.059 | 0.058 | 0.058 | 0.059 | 0.061 |
| fwd_txfm_2d | 0.058 | 0.058 | 0.060 | 0.093 | 0.134 |
| quant_dequant | 0.058 | 0.065 | 0.058 | 0.101 | 0.153 |
| inv_txfm_2d_add | 0.059 | 0.062 | 0.089 | 0.125 | 0.216 |

The flat ~0.058 ms floor for small stages is launch/synchronization overhead,
not measured kernel compute. Only the 64x64 transform stages rise clearly above
that floor.

## 3. C1 single-64x64 mono measurement (measured, 5 runs)

Command: `build\tools\bench\Release\av1_gpu64_bench.exe` (3 warm-up + 10
measured encode iterations per invocation, qindex100):

| Run | Host full ms | GPU full ms | Upload ms | Download ms | Kernel+sync ms | GPU stage total ms | Host decision ms |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0.728100 | 1.208500 | 0.199200 | 0.177500 | 0.167700 | 1.071500 | 0.527700 |
| 2 | 0.772500 | 1.309400 | 0.194200 | 0.213000 | 0.237800 | 1.213600 | 0.534600 |
| 3 | 0.744500 | 1.292800 | 0.252000 | 0.217400 | 0.212600 | 1.323800 | 0.531100 |
| 4 | 0.750100 | 1.311200 | 0.191400 | 0.208600 | 0.189600 | 1.205800 | 0.529000 |
| 5 | 0.748500 | 1.245100 | 0.200600 | 0.193600 | 0.228700 | 1.157500 | 0.539900 |
| Median | 0.748500 | 1.292800 | 0.199200 | 0.208600 | 0.212600 | 1.205800 | 0.531100 |

Improvement: **-72.7%** (GPU slower); target was **+10%**.
The preserved host decision is0.5311 ms of the0.7485 ms host full encode, so
the remaining budget for all GPU work to reach +10% is about0.056 ms, versus
0.6204 ms of measured upload+download+kernel/sync.

## 4. Per-block work in the existing synchronous GpuFrame

From `tools/bench/bench.cpp` `GpuFrame::runFrame`:

- Per block: 4 launches (lossless) or 5 launches (q100), each with
  `cuCtxSynchronize` in `Kernel::launch`.
- Per block: 12 small argument uploads (mode, delta, above/left mode, edge
  counts, above-left, x/y, TxType, stride-related values), plus conditional
  above/left uploads.
- Per block: a full-frame `dRecon_` download and a full-frame `dRecon_` upload
  (4 KiB for the 64x64 test frame, 64 KiB for the 256x256 test frame).
- Per block: coefficient download(s), and a prediction/reconstruction download.
- For 4x4 there are 256 blocks/frame and 4-5 launches/block; for
  32x32/64x64 there are 16 blocks/frame on their larger test frames.

These are integration costs, not missing SVT-C algorithms.

## 5. What the measurements already rule out

1. **Synchronous per-block execution at any current geometry:** rejected; GPU
   is 2.9x to 569x slower than host.
2. **Single 64x64 mono block with host decision preserved:** cannot meet +10%
   without cutting GPU work far below the measured floors; the host decision
   plus emission/glue leaves only ~0.056 ms, while one measured GPU operation
   pass costs ~0.62 ms.
3. **Naively moving every small block to CUDA because a kernel exists:** not
   justified; small-block host time is 2-57 us/block, while the current GPU
   per-block time is ~1-2 ms and even a synchronous single stage costs ~58 us.

## 6. C2 architecture candidates to measure next

### Candidate A - optimize the single 64x64 path further
Options: cache quant tables per qindex, fuse several small kernels, and reduce
downloads. The measured theoretical ceiling is still bounded by the host
decision floor and the required +10% threshold; this candidate cannot win for a
single 64x64 frame unless the GPU work is nearly free. Priority: **low** for a
single frame; keep bit-exact C1 code as the reference and runtime fallback.

### Candidate B - batched 64x64 stage/frame pipeline with GPU-resident planes
Process multiple 64x64 blocks in one stage batch (or a diagonal wavefront that
respects top/left reconstruction dependencies) with:
- device-resident source and reconstruction for the whole frame;
- one argument upload per batched kernel (or per stage), not per block;
- one synchronization per stage or per frame, not per block;
- no full-frame download/upload between adjacent blocks;
- host mode decisions still preserved (unless a later owner decision changes
that).
This is the only candidate that changes the launch/transfer amortization
arithmetic without moving the host decision policy. It is a larger architectural
change than C1 and requires measurement before approval.

### Candidate C - fused/persistent 64x64 kernel(s)
Fuse prediction, subtraction, transform, quant and inverse over one block into
fewer kernels, or a persistent frame kernel. This reduces launches but retains
host mode decisions only if the host can supply all modes before execution;
with raster-dependent intra reconstruction, host cannot decide later blocks
until earlier recon is available. Priority: **study after Candidate B**.

### Candidate D - move mode decision to GPU / broad rewrite
Would remove the measured 0.531 ms host decision floor, but is explicitly
outside the current authorization and would change behavior/policy. Priority:
**not authorized; not proposed for this wave**.

## 7. Required C2 experiments before choosing an architecture

All experiments must first be green on correctness and report separate
transfer, kernel, total stage and host times.

### E1 - launch amortization microbenchmark
Using `gpurt::Kernel::launchAsync` and one explicit synchronization:
- launch the same existing kernel N = 1, 4, 16, 64, 256 times back-to-back;
- measure wall time per launch and per kernel using CUDA events where possible;
- record whether the per-launch cost approaches the ~0.058 ms floor or drops
  below it as N grows.
Question answered: how many independent launches are needed to amortize the
current launch/sync overhead?

### E2 - transfer overhead sweep
Upload/download 4 KiB, 16 KiB, 64 KiB, 256 KiB, 1 MiB with:
- synchronous `DeviceBuffer::uploadFrom/downloadTo`;
- asynchronous/pinned copies on a non-NULL stream;
- one copy per batch versus one per block.
Question answered: where is the transfer crossover, and does a device-resident
recon buffer remove the dominant per-block cost?

### E3 - batched 64x64 block kernel
For N = 1, 4, 16, 64 independent 64x64 blocks (first source-only blocks with
zero neighbors to isolate compute; then a diagonal wavefront for dependent
blocks):
- compare batched GPU output bit-for-bit to the host reference;
- record median of at least5 runs after warm-up;
- report upload, download, kernel and total.

### E4 - host decision measurement per block size
Measure `decideBlockMode{4,8,16,32,64}x{B}` alone for representative fixtures.
This establishes the maximum possible speedup when decisions stay on host for
each geometry.

#### First measured pass (2026-12-27)

Command:
```powershell
cmake --build build --config Release --target av1_gpu_c2_profile
$env:PATH = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin;' + $env:PATH
build\tools\bench\Release\av1_gpu_c2_profile.exe > build\n2_ref_probe\c2_profile_run.log 2>&1
```
Exit code: `0`. Raw log: `build/n2_ref_probe/c2_profile_run.log`.

E1 launch amortization (64x64 `subtract_64x64_plane`, median ms per batch):
```text
E1 n=1 async_batch_median_ms=0.038200 async_per_launch_us=38.200 sync_batch_median_ms=0.037200 sync_per_launch_us=37.200
E1 n=4 async_batch_median_ms=0.042500 async_per_launch_us=10.625 sync_batch_median_ms=0.154500 sync_per_launch_us=38.625
E1 n=16 async_batch_median_ms=0.099100 async_per_launch_us=6.194 sync_batch_median_ms=0.681100 sync_per_launch_us=42.569
E1 n=64 async_batch_median_ms=0.324700 async_per_launch_us=5.073 sync_batch_median_ms=2.642900 sync_per_launch_us=41.295
E1 n=256 async_batch_median_ms=1.159300 async_per_launch_us=4.529 sync_batch_median_ms=10.343800 sync_per_launch_us=40.405
```
E1 conclusion: at N=256, one async batch plus one explicit sync is about 8.9x
cheaper per launch than 256 synchronous launches (4.529 us vs 40.405 us).

E2 synchronous transfer sweep:
```text
E2 size=4096 upload_median_ms=0.002000 download_median_ms=0.087900
E2 size=16384 upload_median_ms=0.024100 download_median_ms=0.072200
E2 size=65536 upload_median_ms=0.021000 download_median_ms=0.084600
E2 size=262144 upload_median_ms=0.019000 download_median_ms=0.162000
E2 size=1048576 upload_median_ms=0.060900 download_median_ms=0.236100
E2 16x4096_upload_median_ms=0.624100 1x65536_upload_median_ms=0.042800
```
E2 conclusion: per-call download latency is ~0.07-0.24 ms even for small
buffers, and 16 separate 4 KiB uploads cost 0.624 ms versus 0.043 ms for one
coalesced 64 KiB upload (~14.6x). Per-block downloads and small uploads must be
eliminated/coalesced.

E4 host decision and frame-context init:
```text
E4 B=4 init_median_ms=0.044900 decide_median_ms=0.001500
E4 B=8 init_median_ms=0.044100 decide_median_ms=0.013400
E4 B=16 init_median_ms=0.044300 decide_median_ms=0.036600
E4 B=32 init_median_ms=0.044100 decide_median_ms=0.129000
E4 B=64 init_median_ms=0.043900 decide_median_ms=0.472200
```
E4 conclusion: frame-context init is ~0.044 ms regardless of size. Decision
time scales with block size: 1.5 us (4x4), 13.4 us (8x8), 36.6 us (16x16),
129 us (32x32), 472 us (64x64). Combined with the clean bench host per-block
times, only 64x64 (and marginally 32x32) has meaningful host cost left after
the decision; 4x4/8x8 cannot plausibly win with host decisions preserved.
For C1's single 64x64 frame, ~0.044 ms init + ~0.472 ms decision explains the
measured 0.531 ms host decision component.

First-pass architecture implication: prioritize measuring Candidate B
(batched/GPU-resident 64x64 work on multi-block frames) and drop small-block
per-block ports unless mode decisions move off the host. No larger rewrite is
started by this profile.

#### E3 measured pass - batched five-kernel 64x64 chain (2026-12-27)

E3 launches the real 64x64 chain (`predict_block_64x64`,
`subtract_64x64_plane`, `fwd_txfm_2d_64x64`, `quant_dequant_64x64_token`,
`inv_txfm_2d_add_64x64`) with `launchAsync` for N independent blocks and one
`gpurt::synchronize()` after the batch. It excludes per-block H2D/D2H
transfers and host mode decisions, so it measures the Candidate B compute and
launch floor only.

Command:
```powershell
cmake --build build --config Release --target av1_gpu_c2_profile
build\tools\bench\Release\av1_gpu_c2_profile.exe > build\n2_ref_probe\c2_profile_run2.log 2>&1
```
Exit code: `0`. Exact E3 lines:
```text
E3 n=1 batch_median_ms=0.090500 per_block_us=90.500
E3 n=4 batch_median_ms=0.278500 per_block_us=69.625
E3 n=16 batch_median_ms=0.977600 per_block_us=61.100
E3 n=64 batch_median_ms=3.801400 per_block_us=59.397
```
The same run repeated E1/E2/E4:
- E1 N=256: `4.532 us/launch` async vs `39.633 us/launch` sync
- E2: 4 KiB download `0.0885 ms`; 16x4 KiB uploads `0.536 ms` vs one 64 KiB
  upload `0.0424 ms`
- E4: B=64 init `0.0438 ms`, decision `0.4611 ms`

Architecture decision from measurements: **Candidate B is the recommended next
architecture to prototype if further GPU work is authorized.** At N=16, the
five-kernel chain costs `0.9776 ms` total (`61.1 us/block`), while the host
decision alone costs `0.4611 ms/block` and the host composite costs
`0.766 ms/block` for 64x64. This leaves potential room only when multiple
64x64 blocks are processed in a GPU-resident batch; a single 64x64 frame
C1 remains rejected (`-72.7%`). The projection still must include host
decisions, transfers, entropy emission and synchronization in a real
prototype before any speedup claim.

## 8. Decision criteria for any C2 proposal

- **Correctness first:** every accelerated stage and emitted byte must match the
host; a failed bit-exact comparison rejects the candidate regardless of speed.
- **Performance threshold:** at least a repeatable +10% median full-encode
improvement on at least one production-relevant geometry, with at least5
measured runs per configuration excluding warm-up, and separate transfer,
kernel, total stage and host baseline lines.
- **Real end-to-end evidence:** also run `av1_gpu_cli --bench` or FFmpeg
`-benchmark` on a complete clip; do not report kernel-only speed as encoder
speed.
- **Pascal compatibility:** generated PTX must remain valid for `sm_61`; no
instruction or runtime API may silently exclude Pascal. Current test machine is
RTX3090 (sm_86), so sm_61 runtime validation remains a separate hardware
constraint.
- **Default safety:** GPU code stays compile-time opt-in and runtime opt-in
until correctness and performance gates pass; host remains the fallback.
- **No broad rewrite:** do not start Candidate C/D or move RDO/entropy/RC to GPU
without a new owner approval.

## 9. Current owner decision record

On 2026-12-27 the owner accepted C1's quantified performance gap, preserved the
bit-exact C1 implementation, and directed C2 profiling/architectural design
without committing to a larger GPU rewrite. Therefore:
- C1 remains available only with `AV1_ENABLE_GPU_64X64=ON` and `-gpu`/cfg1.
- The default encoder path remains host.
- DoD checkpoint3 is satisfied only through the documented **accepted-gap**
branch, not through a measured GPU speedup.
- Any Candidate B/C implementation still requires the E1-E4 measurements and
the +10% criterion.
