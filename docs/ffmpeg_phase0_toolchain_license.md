# FFmpeg integration Phase 0 - toolchain & license record

Record doc. Phase 0 of the FFmpeg integration blueprint
(`docs/ffmpeg_integration.md`, "Phase 0 - Environment & FFmpeg checkout").
Nothing in this doc authorizes building `libavcodec/av1_gpuenc.c` yet - that
remains a separate gate; this is the environment/license record only.

Measured 2026-12-23 on this machine (Windows 11 / x64, VS 2022 + MSVC 14.44,
CUDA Toolkit 12.2 in the repo's vendored layout). Commands shown next to each
value.

## (a) FFmpeg pin

**Decision: pin FFmpeg to `n6.1` (the tag named in the Phase 0 brief). Do NOT
track master.**

- The Phase 1/2 integration (native `av1_gpuenc.c`) must be reproducible: a
  moving master can change `AVCodec`/hwcontext signatures mid-integration and
  invalidate the C ABI boundary assumptions (`av1_gpu_enc_*`) while the port is
  in flight. A tagged release pins the API surface for the integration branch.
- Chosen over master because the gate order is fix-then-verify: the acceptance
  line (`encode -> decode`) and the toolchain build must be green on a known
  FFmpeg before any FFmpeg-side wiring begins. Bumping the tag is a separate,
  named slice (record the new tag and re-run the acceptance line at the same
  time).
- FFmpeg is NOT vendored into this repo. It is cloned into a sibling directory
  at build time, e.g. `../ffmpeg`, and is pinned there. Re-verify at build
  time that the checkout's tag is `n6.1` (or the named replacement) before
  building.

Measured evidence on this machine (observer tools, not the build):

| Check | Result |
|---|---|
| `ffmpeg -version` | `ffmpeg version 8.0.1-full_build-www.gyan.dev ... --enable-gpl ...` (full build, GPL-enabled) |
| `ffmpeg -hide_banner -encoders` | `libaom-av1`, `librav1e`, `libsvtav1`, `av1_nvenc`, `av1_qsv`, `av1_amf`, `av1_mf`, `av1_vaapi`, `av1_vulkan` (all listed) |

## (b) Toolchain decision

**Decision: build the native FFmpeg with MSVC (Visual Studio 2022 / MSVC 14.44
toolchain), not MinGW.**

- Rationale: CuSV1 already builds entirely on MSVC (`CMakeLists.txt` sets
  `/W4 /WX /permissive- /EHsc`), its static libs and the `av1_gpu_cli` CLI are
  MSVC Release builds, and FFmpeg's native CUDA code paths must link against
  these MSVC-built libraries. MinGW would force a second toolchain, a
  second CRT/ABI, and mismatched CUDA build settings, all of which must agree
  with the project's own compiler flags. MSVC is the native path already
  exercised by the repo (the top-level build and `build/ffmpeg050` both use it).
- Practical consequence: FFmpeg is built with `configure --toolchain=msvc`
  (or equivalent) against the **CUDA Toolkit 12.2** headers/libs only (see (c)),
  without MinGW-specific hacks. Do NOT assume MinGW toolchain arguments
  (e.g. `./configure --disable-w32threads` from the gyan.dev build on PATH)
  will match this build.
- The ffmpeg on PATH in this environment (`.../WinGet/Links/ffmpeg.exe`, 8.0.1
  full build from www.gyan.dev) is a GPL-enabled MSYS2 full build and is used
  ONLY as the acceptance-line decoder observer. It is not the FFmpeg we plan
  to link against, and it is not part of the integration build.

## (c) CUDA Toolkit 12.2 + NVRTC/cuda/cudart reachability

Measured on this machine (read-only listing; no build performed):

| Check | Result |
|---|---|
| CUDA Toolkit root | `C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v12.2` |
| `nvrtc.h` | `.../v12.2/include/nvrtc.h` present |
| `nvrtc.lib` / `nvrtc_static.lib` | `.../v12.2/lib/x64/` present |
| `cuda.lib` / `cudadevrt.lib` | `.../v12.2/lib/x64/` present |
| `cudart.lib` / `cudart_static.lib` | `.../v12.2/lib/x64/` present |
| `nvcc.exe` | `.../v12.2/bin/nvcc.exe` present (v12.2/bin) |

Reachability plan for the FFmpeg build:

- Link the native `av1_gpu` branch against `nvrtc`, `cuda` and `cudart`
  (`-lnvrtc -lcuda -lcudart` on the MSVC `LIBPATH`/`.lib` set; the equivalent
  `nvrtc.lib cuda.lib cudart.lib` in the vcxproj).
- Note the existing `src/l2_gpurt` already consumes `CUDA::nvrtc`,
  `CUDA::cudart` and `CUDA::cuda_driver` via `find_package(CUDAToolkit)` - the
  FFmpeg build must resolve the same three libraries from the same v12.2
  tree, and the two builds must agree on the runtime (shared cudart) so a
  single CUDA context per process is not duplicated.
- A caveat recorded during this session: a stale v12.9 `nvcc.exe` was once
  picked by an unpinned `configure` run (CUDAToolkit_BIN_DIR resolved to
  `v12.9/bin` while `v12.2` was the intended toolkit, and the resulting include
  set failed to find `nvrtc.h`). Pin `CUDAToolkit_ROOT`/`NVCC_EXECUTABLE` to the
  v12.2 tree explicitly - the acceptance line build used
  `-DCUDAToolkit_ROOT=.../v12.2
  -DCUDAToolkit_NVCC_EXECUTABLE=.../v12.2/bin/nvcc.exe
  -DCUDAToolkit_BIN_DIR=.../v12.2/bin` - and the FFmpeg build must do the same.

## (d) License gate

**Decision: the integration build must be LGPL-compatible. No GPL-only
dependencies. The AOMedia patent license covers the AV1 codec space.**

Facts measured / recorded:

| Check | Result |
|---|---|
| FFmpeg (the tagged pin) | LGPL-2.1+ (or GPL variants). The native encoder branch must be
implemented without GPL-only dependencies / one-line GPL compliance flags so it
works on an LGPL-only FFmpeg build (`--disable-gpl`-family flags). |
| CuSV1 reference (`third_party/SVT-AV1`) | BSD 3-Clause Clear, pinned vendored commit `fd116158` (per AGENTS.md) |
| SVT-AV1 patent coverage | `third_party/SVT-AV1/PATENTS.md`: **Alliance for Open Media Patent License 1.0** - royalty-free perpetual patent license to Necessary Claims, with conditions to reproduce the license in
the distribution materials |
| ffmpeg on PATH (observer) | `8.0.1-full_build-www.gyan.dev`, built `--enable-gpl ...` - NOT LGPL-compatible; not the build we integrate against |

Decision:

1. **The FFmpeg we build for `av1_gpu` must NOT enable GPL-only features. Encode
   the new branch as LGPL-compatible (no GPL-only decoders, no `--enable-gpl`),
   and keep the cuSV1-side code (C ABI + encoder core) BSD-3-Clause-clean with
   the AOMedia patent license reproduced in the distribution (see section 3 of
   this doc).**
2. We do NOT ship a copy of FFmpeg in this repo. The GPL observer on PATH is
   acceptable for the Phase 0.5 acceptance decode (it is an observer, not a
   linked dependency).
3. The AOMedia patent license (`third_party/SVT-AV1/PATENTS.md`, AOMedia Patent
   License 1.0) is reproduced and kept in distribution materials alongside
   CuSV1 - this is the license gate for the encoder output side.

## Acceptance line (Phase 0.5, measured 2026-12-23)

The Phase 0.5 acceptance line is the in-repo pre-FFmpeg proof of the C ABI
contract: a ctest encodes a generated 64x64 4:2:0 y4m fixture with
`tools/cli/av1_gpu_cli` to `.obu` and `.ivf`, and decodes both with ffmpeg on
PATH (libdav1d via the default av1 decoder). Per the nano-cycle workflow it
ships as two ctest entries:

- `ffmpeg_acceptance_selftest` - proves the harness itself (fixture generation,
  CLI encode, output sanity); never requires ffmpeg. GREEN.
- `ffmpeg_acceptance` - the full line (fixture -> CLI -> ffmpeg decode ->
  exit 0); SKIP-prints when ffmpeg is not on PATH. GREEN on this machine
  (decodes via libdav1d, exit 0).

The two entries live in `tools/cli/CMakeLists.txt` next to the `cli` target and
run `tools/ffmpeg_acceptance.ps1`. Self-test RED evidence is captured in the
commit message, not in the tree.

## Out of scope for this doc

- Building `libavcodec/av1_gpuenc.c` or any FFmpeg-side wiring.
- Vendoring FFmpeg into this repo (sibling dir).
- The Phase 1 CUcontext-adoption / stream-route design change.
- The libaom/libaom AV1 patent claims beyond what the SVT-AV1 patent license
  already covers; re-verify the current AOMedia patent posture at build time
  if the pin moves.
