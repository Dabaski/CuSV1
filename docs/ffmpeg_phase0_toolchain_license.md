# FFmpeg integration Phase 0 - toolchain & license record

Record doc. Phase 0 of the FFmpeg integration blueprint
(`docs/ffmpeg_integration.md`, "Phase 0 - Environment & FFmpeg checkout").
Nothing in this doc authorizes building `libavcodec/av1_gpuenc.c` yet - that
remains a separate gate; this is the environment/license record only.

**2026-12-26 update:** The FFmpeg pin and MSVC toolchain decision in sections
(a) and (b) are superseded by the premade LGPL build recorded in "Premade
FFmpeg 7.1 build (2026-12-26)" below. The 2026-12-23 measurements are kept as
history.

Measured 2026-12-23 on this machine (Windows 11 / x64, VS 2022 + MSVC 14.44,
CUDA Toolkit 12.2 in the repo's vendored layout). Commands shown next to each
value.

## (a) FFmpeg pin

**Decision (2026-12-23; superseded 2026-12-26): pin FFmpeg to `n6.1` (the tag
named in the Phase 0 brief). Do NOT track master.**

- The Phase 1/2 integration (native `av1_gpuenc.c`) must be reproducible: a
  moving master can change `AVCodec`/hwcontext signatures mid-integration and
  invalidate the C ABI boundary assumptions (`av1_gpu_enc_*`) while the port is
  in flight. A tagged release pins the API surface for the integration branch.
- Chosen over master because the gate order is fix-then-verify: the acceptance
  line (`encode -> decode`) and the toolchain build must be green on a known
  FFmpeg before any FFmpeg-side wiring begins. Bumping the tag is a separate,
  named slice (record the new tag and re-run the acceptance line at the same
  time).
- 2026-12-23 plan (superseded 2026-12-26): FFmpeg is NOT vendored into this
  repo. It is cloned into a sibling directory at build time, e.g. `../ffmpeg`,
  and is pinned there. Re-verify at build time that the checkout's tag is
  `n6.1` (or the named replacement) before building. On 2026-12-26 the user
  directed that the strict premade CUDA-12.2-API build be placed in the
  repository working directory; see the 2026-12-26 section below.

Measured evidence on this machine (observer tools, not the build):

| Check | Result |
|---|---|
| `ffmpeg -version` | `ffmpeg version 8.0.1-full_build-www.gyan.dev ... --enable-gpl ...` (full build, GPL-enabled) |
| `ffmpeg -hide_banner -encoders` | `libaom-av1`, `librav1e`, `libsvtav1`, `av1_nvenc`, `av1_qsv`, `av1_amf`, `av1_mf`, `av1_vaapi`, `av1_vulkan` (all listed) |

## (b) Toolchain decision

**Decision (2026-12-23; superseded 2026-12-26): build the native FFmpeg with
MSVC (Visual Studio 2022 / MSVC 14.44 toolchain), not MinGW.**

- 2026-12-26 update: superseded by the premade MinGW-w64 GCC 15.2.0 build
  described in "Premade FFmpeg 7.1 build (2026-12-26)" below; the MSVC
  rationale is retained as history.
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
2. 2026-12-23 position, updated 2026-12-26: we do NOT commit or vendor a copy
   of FFmpeg into this repo's git history. On 2026-12-26 the user directed that
   the strict premade LGPL build be placed in the repository working directory;
   the two extracted build directories, the two ZIPs, and `checksums.sha256`
   are therefore present there as untracked files, not committed/vendored. The
   GPL observer on PATH is acceptable for the Phase 0.5 acceptance decode (it
   is an observer, not a linked dependency).
3. The AOMedia patent license (`third_party/SVT-AV1/PATENTS.md`, AOMedia Patent
   License 1.0) is reproduced and kept in distribution materials alongside
   CuSV1 - this is the license gate for the encoder output side.

## Premade FFmpeg 7.1 build (2026-12-26)

The user selected the strict premade CUDA-12.2-API build: an FFmpeg 7.1-branch
archive from FFmpeg-Builds. This supersedes (a)'s `n6.1` pin and (b)'s MSVC
build decision for the FFmpeg artifact now in the working directory. No FFmpeg
compilation was performed.

### Pin and API evidence

- Release: FFmpeg-Builds `autobuild-2026-05-31-13-22`, published
  2026-05-31T13:23:51Z,
  https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/tag/autobuild-2026-05-31-13-22
- `ffmpeg -hide_banner -version`: `ffmpeg version
  n7.1.4-7-gadcf20da26-20260531 Copyright (c) 2000-2026 the FFmpeg
  developers`, `built with gcc 15.2.0 (crosstool-NG 1.28.0.23_185f348)`.
- Library versions from the same command: `libavutil 59. 39.100`,
  `libavcodec 61. 19.101`, `libavformat 61.  7.103`, `libavdevice 61.
  3.100`, `libavfilter 10.  5.100`, `libswscale 8.  3.100`,
  `libswresample 5.  3.100`.
- CUDA-12.2-API evidence: FFmpeg-Builds `scripts.d/50-ffnvcodec.sh` at commit
  `0172cb7d5489ba45e93b73d28003947ad6803aa3` (the script in the build tree at
  2026-06-01) sets
  `SCRIPT_COMMIT4="f8339c06648fb6642aac1261d76e4158dc0b5401"`,
  `SCRIPT_BRANCH4="sdk/12.2"`, and selects `ffnvcodec4` for `FFVER` 701
  (`elif (( $FFVER < 800 ))` after the `< 700` and `< 701` cases). That
  nv-codec-headers tree reports version `12.2.72.1.1` and NVENC API major 12,
  minor 2. This is Video Codec SDK 12.2, the 12.2 CUDA API line.
- Latest retained 12.2-line 7.1 archive: FFmpeg-Builds commit `a9410e4be2`
  (2026-06-10) later changed the `< 800` mapping to `sdk/11.1`, so the
  2026-05-31 release is the newest currently retained n7.1 asset built while
  `sdk/12.2` was selected.
- Configuration lines reported by `ffmpeg -hide_banner -version`: includes
  `--enable-ffnvcodec --enable-cuda-llvm`, `--enable-version3`,
  `--disable-libx264 --disable-libx265 --disable-libxvid`; no
  `--enable-gpl`, no `--enable-nonfree`. `-hwaccels` lists `cuda`; `-encoders`
  lists `av1_nvenc`, `h264_nvenc`, `hevc_nvenc`; `-filters` lists
  `hwupload_cuda`, `scale_cuda`, `overlay_cuda`, `bilateral_cuda`,
  `bwdif_cuda`, `chromakey_cuda`, `colorspace_cuda`, `thumbnail_cuda`,
  `yadif_cuda`.

### Working-directory artifacts

Both archives were verified against the release's `checksums.sha256` with
`Get-FileHash` on 2026-12-26.

| Archive (repo root) | Bytes | SHA-256 |
|---|---:|---|
| `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1.zip` | 138,346,270 | `b3b704bc404fe2588d250472d0f89f4c98d9b6f2ce38e06a66aa5156b5d1938e` |
| `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-shared-7.1.zip` | 62,024,053 | `5aac08b02110e2b3f0bcd015fbc535b254aab543d51887ccc1db7178d2c58b06` |

Extracted directories in the working directory:

- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1/`: static `bin/ffmpeg.exe`,
  `bin/ffprobe.exe`, `bin/ffplay.exe`, plus `doc/`, `presets/`, `LICENSE.txt`.
- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-shared-7.1/`: shared `bin/` (the
  executables and `avcodec-61.dll`, `avdevice-61.dll`, `avfilter-10.dll`,
  `avformat-61.dll`, `avutil-59.dll`, `swresample-5.dll`, `swscale-8.dll`),
  `include/`, `lib/` (`*.lib` import libraries and `pkgconfig/*.pc`), `doc/`,
  `presets/`, `LICENSE.txt`. `lib/pkgconfig/libavcodec.pc` reports version
  `61.19.101`.

These files are untracked working-directory artifacts; they are not committed
to the CuSV1 repository.

### Runtime verification (2026-12-26)

Run on this machine: Windows 11 x64, NVIDIA GeForce RTX 3090 (compute SM 8.6),
driver 591.86 reporting CUDA 13.1. Commands used the static
`ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1\bin\ffmpeg.exe` unless noted.

| Check | Command | Measured result |
|---|---|---|
| CUDA hwaccel advertised | `ffmpeg -hide_banner -hwaccels` | exit 0; `cuda` listed |
| CUDA device init | `ffmpeg -hide_banner -init_hw_device cuda=cu:0 -f lavfi -i nullsrc=s=64x64:d=0.1 -frames:v 1 -f null -` | exit 0; `frame= 1`; no CUDA error |
| CUDA hwupload | `ffmpeg -hide_banner -init_hw_device cuda=cu:0 -f lavfi -i nullsrc=s=256x256:d=0.1 -vf format=nv12,hwupload_cuda -frames:v 1 -f null -` | exit 0; `frame= 1`; output `cuda(progressive), 256x256` |
| NVENC encode (static) | `ffmpeg -hide_banner -f lavfi -i color=c=black:s=256x256:r=30:d=0.2 -frames:v 5 -c:v h264_nvenc -f null -` | exit 0; 5 frames; verbose log includes `[ GPU #0 - < NVIDIA GeForce RTX 3090 > has Compute SM 8.6 ]` and `supports NVENC` |
| NVENC encode (shared) | same command with `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-shared-7.1\bin\ffmpeg.exe` | exit 0 |

Debug/verbose logs show `Loaded lib: nvcuda.dll` and `Loaded lib:
nvEncodeAPI64.dll`, confirming dynamic loading. `Loaded Nvenc version 13.0` is
the driver's `NvEncodeAPIGetMaxSupportedVersion` result (FFmpeg
`libavcodec/nvenc.c` logs it at verbose level), not the header version this
binary was built against; the build's NVENC API version is 12.2 as pinned
above. Because this machine has a newer driver (CUDA 13.1), the runtime smoke
test proves the 12.2-API-built binary runs here; it does not exercise a
CUDA-12.2-era driver.

### Conformance decode with the premade FFmpeg 7.1 build (2026-12-26)

The premade static `ffmpeg.exe` was placed first on `PATH` and the full
`tools/conformance_matrix.ps1` surface was run against the current committed
artifacts and CLI streams. The run used a workspace scratch directory for
`TEMP`/`TMP` because this environment denied the static executable writes
under the user profile's temporary directory.

- Result: **PASS 72 / FAIL 0 / SKIP 0** (`matrix: PASS 72 FAIL 0 SKIP 0`,
  exit 0).
- Covered Section A committed artifacts, Section B CLI/inter/IVF/10-bit/
  lossless/restoration streams, and Section C known-bad self-tests.
- This verifies the selected FFmpeg 7.1 build as a decoder/validator of the
  current CuSV1 streams; it does not add `av1_gpuenc.c` or a native FFmpeg
  encoder (the installed FFmpeg 7.1 public headers make `AVCodec` opaque and
  do not include the internal codec definition needed for a native encoder).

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
- Vendoring or committing FFmpeg into this repo. The 2026-12-26 premade build
  is in the working directory as untracked files, not committed to git.
- The Phase 1 CUcontext-adoption / stream-route design change.
- The libaom/libaom AV1 patent claims beyond what the SVT-AV1 patent license
  already covers; re-verify the current AOMedia patent posture at build time
  if the pin moves.
