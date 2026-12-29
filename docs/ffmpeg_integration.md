# Blueprint: Import CuSV1 as a native FFmpeg encoder

> **Start gate:** this blueprint does not begin until the six-checkpoint
> Definition-of-Done in `docs/todo.md` section 8 is satisfied. Inter, loop
> filters and screen content MAY trail it as long as the stream surface stays
> spec-valid for the shipped feature set (mono/color intra streams).

## Context & assumptions

- **End goal:** a new AV1 encoder in FFmpeg (`-c:v av1_gpu`) that runs the CuSV1
  CUDA pipeline and emits a **decodable AV1 bitstream**.
- **Mechanism:** native FFmpeg CUDA encoder - implement the `AVCodec` inside
  `libavcodec`, using `libavutil/hwcontext_cuda` for device management (the
  `av1_nvenc` model), not an external-library wrapper.
- **Scope:** FFmpeg-integration focused. It **assumes the encoder core is
  completed separately** (quantization, chroma, inter/motion-comp, partition
  tree, entropy coding, OBU/bitstream writer). That core is a hard prerequisite
  and is the bulk of the remaining work.
- **Perf:** correctness-first. Throughput is tracked in a separate benchmark
  pass (AGENTS.md rule), never gating the RED/GREEN loop.
- **Repo reality (re-measured 2026-12-22; earlier text said "no bitstream, no quantizer, no chroma, no entropy coder", which was all four false and was the CS6 currency fix, refreshed again here):** the port DOES have a quantizer (`transforms::quantizeFpN`/`quantizeBN` at all five sizes), DOES have chroma (a 4:2:0 chroma-emitting SB-tree walk, `encodeFrameChromaQ`, plus the uv_mode / uv angle-delta entropy surfaces), DOES have an entropy coder (the od_ec writer and reader, the full intra token chain with neighbour-derived contexts), DOES emit a bitstream (37 committed `.obu` artifacts, every plane/frame content-1:1 on real decoders - grayscale + color keyframes at many sizes incl. 128x64/128x128/192x128/176x168/176x144/1280x720 grids (single-frame grayscale + color, 176x144 + 1280x720 full-frame, 10-bit, lossless, all-intra multi-frame (F0), low-delay P (F1), multi-tile keyframes), searched inter-decision streams (single 64x64 + 2x2 grid + OBMC + WARPED + GLOBALMV + IFS + inter-intra), one-pass CBR streams (all-intra + low-delay P) - see `docs/conformance_matrix_2026-12-18.md` for the authoritative matrix), DOES have landed host-side kernels for the in-loop filters (DF/CDEF/restoration in `src/l10_filters`) plus rate-control tables/arithmetic, inter-symbol and frame-header writer surfaces and packetizer helpers. Portable-C coverage stands at 74.4% (111,418 of 149,812 non-blank reference lines; pre-ruler 70.6%; measured 2026-12-17 post A2/A5/A7 reset and re-measured 2026-12-23 by tools/coverage.ps1, identical; the coverage tool is still on that hand-audited areas file, so treat the figure as a 2026-12-17/2026-12-23 measurement, not a fresh clip-level number) - but that metric counts PORTED LINES: WIRED SHARE is 44.2% (49,240 / 111,418; covered lines wired into the emission) and many filtered/analysis ports are not yet connected to an encode loop. What is still missing is full-parity RD/ME parity for the wider surface (partition search, rate-control loop beyond the one-pass CBR pick, film-grain, multi-frame beyond the low-delay P surface, 10-bit inter, full reference looped filters), and the FFmpeg `av1_gpuenc.c` wrapper itself. The current surface IS a create/send/receive C ABI (`Av1GpuEnc`, P4-8) consumed by the `av1_gpu_cli` CLI - the blueprint sketch below is broadly matched by that ABI today; the remaining work is the native-FFmpeg-side wiring, not the shape of the core.

## Prerequisite: the encoder-core C contract FFmpeg will consume

Before any FFmpeg work, CuSV1 must expose a stable C ABI (this is the
"library ABI" boundary). FFmpeg's native encoder calls this, not the C++
`pipeline::*`/`gpurt::*` directly.

```c
typedef struct Av1GpuCfg {
    int width, height;            // coded dims (must be multiples of 8/64)
    int fps_num, fps_den;         // timebase
    int bitrate;                  // or crf / qp
    int crf; int qp; int preset;  // preset maps to the D2/D3 policy + mode set
    int gop_size;                 // intra period
} Av1GpuCfg;

typedef struct Av1GpuEnc Av1GpuEnc;

Av1GpuEnc* av1_gpu_enc_create(const Av1GpuCfg* cfg);          // owns CUDA ctx/stream, JIT-compiles kernels once
int        av1_gpu_enc_send_frame(Av1GpuEnc*, const void* y, const void* u, const void* v,
                                  const int strides[3], int64_t pts);
int        av1_gpu_enc_receive_packet(Av1GpuEnc*, uint8_t** buf, size_t* size, int64_t* pts);
void       av1_gpu_enc_destroy(Av1GpuEnc*);
```

Requirements on this core:

- **Decodable AV1 output**: `av1_gpu_enc_receive_packet` must return a complete
  OBU sequence (sequence header + frame header + tile group) that
  `ffmpeg -c:v libdav1d`/`libaom-av1` and `dav1d` decode without error.
- **Low-delay, no B-frames initially** to keep `AV_CODEC_CAP_DELAY`/frame-
  reordering out of the first integration.
- **GPU frames are optional.** Either accept a host YUV plane (upload
  internally) or accept an already-uploaded CUDA buffer (see Phase 1) - FFmpeg
  decides which via pixel-format negotiation.

## Architecture

```
AVFrame (YUV420P or CUDA)                    AVPacket (AV1 OBU)
      |                                             ^
      v                                             |
libavcodec/av1_gpuenc.c  (AVCodec)
      | send_frame / receive_packet
      v
av1_gpu_enc library (C ABI)  -- owns CUcontext + stream -->
   NVRTC-compiled kernels (predict/subtract/fwd/inv/quant/entropy/...)
```

## Phase 0 - Environment & FFmpeg checkout

- Clone FFmpeg (`n6.1` or current master) into a sibling dir; **do not vendor**
  it into this repo. Pin the tag and record it.
- Decide build toolchain: the project uses MSVC; FFmpeg on Windows builds with
  MSVC or MinGW. Pick one, confirm the CUDA Toolkit 12.2 + NVRTC headers/libs
  are reachable from the FFmpeg build (`-lnvrtc -lcuda -lcudart`).
- License gate: FFmpeg is LGPL/GPL; our port is BSD-3 + AOMedia patent license.
  Document that the encoder must be built as LGPL-compatible (no GPL-only deps)
  so `--enable-av1-gpu` works on an LGPL build.

**Acceptance:** `configure --enable-cuda` builds on this machine.

## Phase 0.5 - In-repo CLI shim before any FFmpeg work

Prove the C ABI contract end-to-end INSIDE this repo first, without touching
FFmpeg's build system:

- Add a small CLI target (y4m in -> `.obu` out) over the create/send/receive
  handle defined above; this is the first real consumer of the library ABI
  boundary and doubles as the Definition-of-Done "CLI app produces valid
  .ivf/.obu from y4m" checkpoint.
- Validation reuses the existing decode tooling pattern (`tools/verify_decode4.ps1`
  style): pipe the emitted OBU through `ffmpeg -c:v libdav1d -f null -` and
  assert exit 0; cross-check with `libaom-av1`.
- Follow the nano-cycle discipline: the failing test is "the CLI reads y4m and
  emits a parseable OBU"; GREEN is the minimum writer; full suite stays green
  at every commit.

**Acceptance:** `cli_shim input.y4m output.obu && ffmpeg -i output.obu -f null -`
exits 0 on this machine; GPU-less machines `SKIP:`.

## Phase 1 - CUDA device/hwcontext reconciliation (biggest integration risk)

Today `gpurt` creates its **own** `CUcontext` (`cuCtxCreate` in a static lambda,
`src/l2_gpurt/gpurt.cpp:21`) and calls `cuCtxSynchronize` per launch
(`src/l2_gpurt/gpurt.cpp:111`). A native FFmpeg encoder gets its context from
`av_hwdevice_ctx_create(AV_HWDEVICE_TYPE_CUDA)` -> `AVCUDAContext->cuda_ctx`.
Two live contexts on the same device will clash.

- Add a mode to `Av1GpuEnc` to **adopt** an existing `CUcontext` (FFmpeg's)
  instead of creating one, and route launches through FFmpeg's stream
  (`AVCUDAContext->stream`). The right shape is an l2_gpurt design change
  first: make `GpuContext` accept an externally-owned CUcontext/stream up
  front (default stays self-owned), so the adoption path exists before any
  FFmpeg code does and benchmarking can use it too.
- Remove the per-launch `cuCtxSynchronize` for the async encode path (keep it
  only for correctness tests), and rely on `avcodec`'s `AVFrame` refcount + an
  explicit `cuStreamSynchronize`/`av_hwframe` sync at packet boundaries.
- NVRTC JIT compile **once per encode session** at `av1_gpu_enc_create`; cache
  the PTX/module so the first frame isn't a ~100 ms JIT stall.

**Acceptance:** an encode session uses FFmpeg's `CUcontext`/stream, no "multiple
contexts" error, no memory leak across frame submissions.

**2026-12-27 update:** the l2 `gpurt::GpuContext` external-context/stream
adoption and `Kernel::launchAsync` primitives are landed and tested, and the
public `Av1GpuCfg` exposes optional `cuda_context` / `cuda_stream` fields.
The adoption is scoped **per encoder operation on the calling thread** (FFmpeg
may call init, encode and close on different threads; a handle-lifetime
thread-local adoption crashed at close). Create validates the supplied context
with a scoped adoption, and `av1_gpu_enc_send_frame` adopts it for that call.
A stream without a context is refused at create. The `av1_cli_tests` case
"FFmpeg Phase 1: Av1GpuEnc adopts an external CUcontext and optional CUstream"
passes 181 assertions, including create on the main thread and send/receive/
destroy on a worker thread, with a keyframe byte-equal to
`structural_keyframe_color32.obu`. **2026-12-29 update:**
per-session NVRTC precompile at `av1_gpu_enc_create` is landed for
GPU64-eligible sessions (`precompileGpuIntra64` warms the five kernel sources
in the process PTX cache; a second session reuses it), and the GPU64 encode
path uses `Kernel::launchAsync` with explicit `gpurt::synchronize()` at stage
boundaries.
New tests `B2:*` in `av1_cli_tests` pass 2 cases / 457 assertions,
including a GPU64 encode through an adopted external CUstream that equals
`structural_keyframe_d64.obu`.
An optional probe (`tools/cli/tests/ffmpeg_hwctx_test.cpp`, enabled with
`-DAV1_FFMPEG_SHARED_DIR=<shared build>`) creates a CUDA device context with
the premade FFmpeg 7.1 `av_hwdevice_ctx_create(AV_HWDEVICE_TYPE_CUDA)`, passes
its `AVCUDAContext.cuda_ctx`/`stream` to `Av1GpuEnc`, and verified adoption
plus a produced keyframe packet.

## Phase 2 - `libavcodec/av1_gpuenc.c`

Implement the `AVCodec`:

```c
AVCodec ff_av1_gpu_encoder = {
    .name = "av1_gpu",
    .long_name = "AV1 (CUDA GPU encoder)",
    .type = AVMEDIA_TYPE_VIDEO,
    .id   = AV_CODEC_ID_AV1,
    .init = av1_gpu_init,
    .send_frame = av1_gpu_send_frame,
    .receive_packet = av1_gpu_receive_packet,
    .close = av1_gpu_close,
    .pix_fmts = { AV_PIX_FMT_CUDA, AV_PIX_FMT_YUV420P, AV_PIX_FMT_NONE },
    .capabilities = AV_CODEC_CAP_DR1 | AV_CODEC_CAP_HARDWARE
                    | AV_CODEC_CAP_ENCODER_FLUSH,
    .hw_configs = (const AVCodecHWConfig[]){ ... },
    .priv_data_size = sizeof(Av1GpuEncCtx),
    .priv_class = &av1_gpu_class,   // AVOption: crf, qp, preset, gop, bitrate
    .defaults = ...,
};
```

- `Av1GpuEncCtx` holds `AVHWDeviceContext*` + the `Av1GpuEnc*` handle + the
  `AVCodecContext` mapping (timebase, framerate, dimensions).
- `av1_gpu_init`: read `AVOption`s -> `Av1GpuCfg`, create the CUDA hwdevice
  context if none supplied, call `av1_gpu_enc_create`.
- `av1_gpu_send_frame`: convert frame to the expected pixel format, hand the
  data (host or `CUdeviceptr`) to `av1_gpu_enc_send_frame`.
- `av1_gpu_receive_packet`: wrap the returned OBU bytes in an `AVPacket`, set
  `pts`, `duration`, `flags` (keyframe detection for the first/intra frame).
- `av1_gpu_close`: destroy the encoder handle, release the hwdevice context.

**Acceptance:** `ffmpeg -encoders | grep av1_gpu` shows it; a trivial encode of a
tiny YUV4MPEG file runs without crash.

**2026-12-27 update:** the first `FFCodec` adapter is landed at
`tools/ffmpeg_plugin/av1_gpuenc.c` and built in the sibling
`../ffmpeg-cusv1` checkout at FFmpeg commit
`adcf20da26a0ef6a2cfe1b735d933d8ac10a7562` with MSVC `/MD` and MSVC
`--disable-x86asm` plus `--enable-ffnvcodec` (nv-codec-headers `sdk/12.2`
commit `f8339c06648fb6642aac1261d76e4158dc0b5401`). The reproducible
in-tree patch helper is `tools/ffmpeg_plugin/apply_to_ffmpeg.ps1`; the
configure switch is `--enable-av1-gpu` and the encoder is disabled by default.
`ffmpeg -encoders` lists
`av1_gpu`, and 64x64 8-bit and 128x128 10-bit keyframes encode to packets
byte-identical to the native C ABI CLI output; premade FFmpeg 7.1 decodes
them to the port recon raw 1:1. The adapter also accepts `AV_PIX_FMT_CUDA`
through `hwupload_cuda` during the initial phase; a 64x64 CUDA-frame encode
produced the same 110-byte IVF / 66-byte payload as the software path and CLI,
and independent decode matched the recon raw 1:1. The CUDA-frame path currently
uses `av_hwframe_transfer_data` (copy to host), not zero-copy.

**C1 experimental switch (2026-12-27):** CMake option
`AV1_ENABLE_GPU_64X64` (default OFF) includes a 64x64 monochrome all-intra
GPU path, selected at runtime by `Av1GpuCfg.use_gpu_64x64` or FFmpeg
`-gpu`. It is bit-exact versus host (27,472 assertions across qindex
0/50/100), but measured 1.2928 ms GPU full median versus 0.7485 ms host median
across five runs (-72.7%); the candidate is rejected on performance and the
host path remains the default.

## Phase 3 - Build integration in FFmpeg

- `libavcodec/Makefile`: add `av1_gpuenc.o` to `OBJS` (guarded by the new config
  flag).
- `libavcodec/allcodecs.c`: add `extern AVCodec ff_av1_gpu_encoder;` and
  `REGISTER_ENCODER(AV1_GPU, av1_gpu)` in the AV1 section.
- `configure`: add `--enable-av1-gpu` (and reuse `--enable-cuda`). Add a
  `check_lib`/`require` block for `nvrtc` + `cuda` + `cudart`, and set the
  include/lib dirs so the Windows CUDA 12.2 install is found (CUDA `include/`,
  `lib/x64/`).
- Keep it **disabled by default**; `--enable-av1-gpu` opt-in.

**Acceptance:** `./configure --enable-av1-gpu && make` produces a binary with the
encoder, on Windows.

## Phase 4 - Pixel format & frame-handling path

- Advertise `AV_PIX_FMT_CUDA` and `AV_PIX_FMT_YUV420P` in `pix_fmts`; set
  `hw_configs` with `AV_CODEC_HW_CONFIG_METHOD_AD_HOC`/
  `AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX`.
- If FFmpeg picks `AV_PIX_FMT_CUDA`, frames arrive as `AV_HWFRAME` and you pass
  `CUdeviceptr`s directly to the library (zero-copy). If it picks
  `AV_PIX_FMT_YUV420P`, upload in `send_frame`.
- Handle dimension alignment (SVT/AV1 require multiples of 8/64) - pad/reflect
  in the encoder library, and set `AVCodecContext->width/height` to the padded
  dims so output framing is correct.
- Threading: start single-threaded (`FF_THREAD_SLICE` disabled); the GPU is the
  bottleneck. Document that slice threading must not split a frame mid-raster
  (M1 neighbor dependency).

**Acceptance:** both `AV_PIX_FMT_CUDA` (via `-hwaccel cuda` / `-vf hwupload`) and
plain `AV_PIX_FMT_YUV420P` paths produce identical packets.

## Phase 5 - Validation harness (correctness-first)

Follow the repo's `SKIP:` convention - no GPU => skip, not fail.

- **Decode validation (the gate):** encode a known YUV, pipe to
  `ffmpeg -c:v libdav1d -f null -`, assert decode exit 0 and frame count/size
  match. Also decode with `libaom-av1` for cross-decoder confidence.
- **Signal check:** decode the same input with `libsvtav1`/`libaom-av1` and
  compare PSNR/SSIM - loose bounds only (the mode-decision policy is this
  project's, not SVT's, so **no bit-exactness vs. any reference**; that 1:1
  guarantee is at the *primitive* level).
- **Hardware-frame test:** run the CUDA-frame path (`-hwaccel cuda`) and the
  software-frame path; assert identical packets.
- **Golden where possible:** reuse the committed `tools/golden_gen` primitives
  for the GPU-block sub-stages (predict/subtract/fwd/inv), but only at the block
  level - the frame-level policy is ours.
- Add these as doctest-style integration tests in the FFmpeg wrapper or as a
  CMake/ctest target that shells out to ffmpeg, so they run in CI where a GPU
  exists.

**Acceptance:** a reproducible command that encodes a clip and decodes it
error-free; a `SKIP:` note on GPU-less machines.

## Phase 6 - Performance (correctness-first, separate pass)

- AGENTS.md rule: correctness-green != performance-acceptable, but throughput is
  **not** gated per slice.
- At slice-group boundaries, run a benchmark pass (e.g. `ffmpeg -benchmark` on a
  1080p clip): record fps, and capture `ptxas -v` register/spill for any new
  kernel.
- Known hot spots to optimize later (not in the initial wiring): per-block
  host<->device round trips in the frame paths - the GPU tests download the
  recon buffer inside every block iteration (`src/l6_pipeline/tests/test_pipeline.cpp:892`),
  the same pattern production will inherit - per-launch
  `cuCtxSynchronize`, and JIT compile at startup. Measured baseline: see
  AGENTS.md "Benchmark harness" (host 4x4L 0.374 ms median vs gpu 227.0 ms;
  composite loop is host-decides + synchronous launches, so those numbers
  include per-launch/per-copy sync overhead). Any perf slice must quote
  before/after lines from `tools/bench`.

## Risks & open questions

1. **Encoder-core completion is still the critical path.** The
   quantizer, the chroma walk, the entropy coder and the OBU writer exist
   (37 committed `.obu` artifacts, all content-1:1), the CLI app and the C
   ABI exist (P4-8; multi-frame all-intra + low-delay P + multi-tile +
   lossless + 10-bit + one-pass CBR surface, all decode-verified), and
   in-loop deblock/CDEF/restoration are applied and decode-gated (B-39/B-40) -
   film-grain remains open. What remains is full-parity RD/ME parity for the
   wider surface (partition search, the reference rate-control loop beyond
   the one-pass CBR pick, multi-frame beyond the low-delay P surface,
   10-bit inter, full reference looped filters), plus the Definition-of-Done
   gate: no decoder beyond ffmpeg/libdav1d+libaom is on PATH (aomdec is
   absent), named deviations remain open (FS5d, P5-3f), the batched-launch
   perf wave has not landed, and CI/packaging are unverified. "A month around
   the clock" realistically buys the core, not the FFmpeg layer - the wiring
   here is the *last* ~2 weeks.
2. **Context ownership.** `gpurt` creates its own `CUcontext`; it must adopt
   FFmpeg's. This touches every kernel path and is the most likely source of
   subtle breakage.
3. **Windows FFmpeg build.** MSVC+CMake FFmpeg is doable but fiddly (CUDA lib
   search, `--extra-cflags/ldflags`). Confirm the exact toolchain before Phase 2.
4. **License.** Ensure the encoder stays LGPL-compatible for an LGPL FFmpeg
   build; document the AOMedia patent license.
5. **Threading/refcount.** Frame lifecycle and `AVFrame` reuse must be reconciled
   with async GPU work; start single-threaded.
6. **The `AVOption` surface** (crf/qp/preset/bitrate/gop) needs defining -
   decide early what maps to the D2/D3 policy and what is ignored.
