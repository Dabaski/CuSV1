# CuSV1 native FFmpeg encoder adapter

This directory carries our FFmpeg-side adapter source. It is not vendored FFmpeg;
the FFmpeg source checkout stays in a sibling directory.

Pinned source used for the build:

- FFmpeg commit `adcf20da26a0ef6a2cfe1b735d933d8ac10a7562`
- Tarball measured by the research pass: 15,941,756 bytes, SHA-256
  `04F35C25FFED19445BCF9A907CB15EC7E32ADF327D63D61B32C8C734A622F5C0`
- Sibling checkout used here: `../ffmpeg-cusv1`

## FFmpeg tree changes

Run the idempotent helper from the CuSV1 repository root:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass `
  -File tools\ffmpeg_plugin\apply_to_ffmpeg.ps1 `
  -FfmpegDir "C:\Users\Dabaski\Documents\Programming Projects\ffmpeg-cusv1"
```

It applies these changes to the sibling FFmpeg 7.1 source tree:

1. Copies `tools/ffmpeg_plugin/av1_gpuenc.c` to `libavcodec/av1_gpuenc.c`.
2. Adds `extern const FFCodec ff_av1_gpu_encoder;` to
   `libavcodec/allcodecs.c`.
3. Adds `OBJS-$(CONFIG_AV1_GPU_ENCODER) += av1_gpuenc.o` to
   `libavcodec/Makefile`.
4. Adds `--enable-av1-gpu` / `--disable-av1-gpu` handling to `configure` and
   disables `av1_gpu_encoder` by default. The encoder is opt-in.

No extra configure dependency is needed for the software-frame path. The
adapter defines `const FFCodec ff_av1_gpu_encoder`; FFmpeg 7.1 uses `FFCodec`
from `libavcodec/codec_internal.h` and does not have the old
`.encode2`/`.hw_configs` public shape.

## Build used

CuSV1 libraries were installed to `build/install_ffmpeg` and the FFmpeg source
was configured with MSVC and dynamic CRT `/MD` (the CuSV1 Release static
libraries use `/MD`; FFmpeg's default was `/MT`):

```bash
./configure --toolchain=msvc --disable-x86asm --disable-doc \
  --disable-ffplay --disable-ffprobe --enable-av1-gpu \
  --enable-ffnvcodec \
  --extra-cflags="-MD -IC:/.../build/install_ffmpeg/include -IC:/.../CUDA/v12.2/include" \
  --extra-ldflags="-libpath:C:/.../build/install_ffmpeg/lib -libpath:C:/.../CUDA/v12.2/lib/x64"
make -j8 all
```

The adapter uses `#pragma comment(lib, ...)` for the 19 CuSV1 static libraries
and CUDA import libraries under `_MSC_VER`.
The CUDA-enabled configure needs nv-codec-headers `sdk/12.2` (commit
`f8339c06648fb6642aac1261d76e4158dc0b5401`) visible through `PKG_CONFIG_PATH`.

The opt-in behavior was measured on 2026-12-27: configure without
`--enable-av1-gpu` wrote `#define CONFIG_AV1_GPU_ENCODER 0`; configure with
`--enable-av1-gpu` wrote `#define CONFIG_AV1_GPU_ENCODER 1` and the encoder
list includes `av1_gpu`.

## Measured verification

The built executable is `../ffmpeg-cusv1/ffmpeg.exe`.

```text
$ ffmpeg.exe -hide_banner -encoders
 V....D av1_gpu              CuSV1 AV1 GPU encoder (codec av1)

$ ffmpeg.exe -hide_banner -h encoder=av1_gpu
Encoder av1_gpu [CuSV1 AV1 GPU encoder]:
    General capabilities: dr1 delay 
    Threading capabilities: none
    Supported hardware devices: cuda cuda
    Supported pixel formats: yuv420p yuv420p10le gray cuda
av1_gpu AVOptions:
  -qp                <int>        Constant QP (qindex 0..255) (from 0 to 255) (default 100)
  -crf               <int>        Not supported: reserved (unset = -1) (from -1 to 255) (default -1)
  -preset            <int>        Not supported: reserved (unset = -1) (from -1 to 255) (default -1)
  -deblock           <boolean>     Enable deblocking (default false)
  -cdef              <boolean>     Enable CDEF (default false)
  -restoration       <boolean>     Enable loop restoration (default false)
```

Option mapping (measured 2026-12-27):

| FFmpeg option | Mapping | Status |
|---|---|---|
| `-qp N` | `Av1GpuCfg.qp` | supported 0..255, default 100 |
| `-g N` | `AVCodecContext.gop_size` -> `Av1GpuCfg.gop_size` | `0` all-intra multi-frame; `1` single still; `>1` low-delay P (power-of-two 64x64 tile grids, 8-bit 4:2:0 or monochrome, qp 0..255, any positive fps) |
| `-b:v N` | `AVCodecContext.bit_rate` -> `Av1GpuCfg.bitrate` | supported where the C ABI one-pass CBR surface applies; default 0 = fixed QP |
| `-crf N` | `Av1GpuCfg.crf` | not supported; values >= 0 are refused |
| `-preset N` | `Av1GpuCfg.preset` | reserved; values >= 0 are refused |
| `-gpu` | `Av1GpuCfg.use_gpu_64x64` | experimental 64x64 monochrome all-intra GPU path when compiled with `AV1_ENABLE_GPU_64X64`; default false. Measured slower than host on 2026-12-27 (-72.7% median) and therefore rejected for the first wave |
| `-deblock` / `-cdef` / `-restoration` | matching `Av1GpuCfg` flags | pass-through |

Measured option refusals:
- `-crf 30`: exit -22, log `av1_gpu: crf is not supported by this C ABI; use qp or bitrate`
- `-preset 5`: exit -22, log `av1_gpu: preset is reserved and not supported by this C ABI`
- `-b:v 1000000`: exit 0, produced a 6,070-byte IVF for the normalized `h264-ba3` frame

8-bit encode:

```text
ffmpeg.exe -hide_banner -loglevel error -y -f yuv4mpegpipe \
  -i native_input.y4m -c:v av1_gpu -b:v 0 -g 1 -f ivf native_out.ivf
```
- Exit 0; IVF 110 bytes; IVF frame payload 66 bytes.
- Payload is byte-identical to `av1_gpu_cli -i native_input.y4m -o native_ref.obu --qp 100`.
- Premade FFmpeg 7.1 static decoder exit 0; decoded 6,144 bytes; SHA-256
  `F1077E428CB788BE2AA73887CFA49C3FB8574A3AB958005F456582154B1AB419`,
  equal to the CuSV1 reference recon raw.

10-bit encode:

```text
ffmpeg.exe -hide_banner -loglevel error -y -f yuv4mpegpipe \
  -i ten128.y4m -c:v av1_gpu -b:v 0 -g 1 -f ivf native10_out.ivf
```
- Exit 0; IVF 137 bytes; IVF frame payload 93 bytes.
- Payload is byte-identical to `av1_gpu_cli --qp 100`.
- Premade FFmpeg 7.1 static decoder exit 0; decoded 49,152 bytes; SHA-256
  `514CA84F21C3589A9BA16038808BFD93E9BB99A3DE5BE11C0235CB1409C07A6F`,
  equal to the CuSV1 reference recon raw.

CUDA hardware-frame encode (8-bit):

```text
ffmpeg.exe -hide_banner -loglevel error -y -init_hw_device cuda=cu:0 \
  -f yuv4mpegpipe -i native_input.y4m \
  -vf "format=yuv420p,hwupload_cuda" -c:v av1_gpu -b:v 0 -g 1 \
  -f ivf native_cuda_out.ivf
```
- Exit 0; IVF 110 bytes; payload 66 bytes, byte-identical to the software
  native output and to `av1_gpu_cli --qp 100`.
- Premade FFmpeg 7.1 decode: exit 0, 6,144 bytes, equal to the CuSV1 recon
  raw (SHA-256 `F1077E428CB788BE2AA73887CFA49C3FB8574A3AB958005F456582154B1AB419`).

Multi-frame all-intra (`-g 0`):
- `avctx->gop_size == 0` maps to CuSV1 `Av1GpuCfg.gop_size == 0`.
- The adapter advertises `AV_CODEC_CAP_DELAY`; at EOF its `frame == NULL`
  callback calls `av1_gpu_enc_send_frame(..., NULL, ...)` and drains
  `av1_gpu_enc_receive_packet` until `AV1_GPU_ENC_EOF`.
- Verified on complete FATE sequences (raw decode without `-frames:v 1`):
  `h264-b-reorder` 20 frames, `h264-ba3` 33, `hevc-multislice` 32,
  `vp9-66x66` 10, `vp9-422` 10, `vp9-444` 10, `av1-8bit` 20.
  Every row exited 0, had IVF header/packet counts and FFprobe frame count equal
  to N, PTS `0..N-1`, and both independent decoders identical.
- A derived 64x64 `-g 4` low-delay P sequence of 20 frames at `-r 30/1`
  also exited 0 with 20 packets, PTS `0..19`, and matching decoders.

## Explicit adapter verification script

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\ffmpeg_plugin\verify_adapter.ps1
```

It checks encoder listing, help options/pixel formats, reserved option
refusals, bitrate acceptance, software color/mono/10-bit packet and recon
equality against the native C ABI CLI, CUDA-frame/software IVF equality, and
all-intra multi-frame frame count/PTS/flush/decoder agreement. Measured
2026-12-28: `adapter_verify: PASS 15 FAIL 0`, exit 0. Output is confined to
the gitignored `build/ffmpeg_adapter_verify/` directory.

## Current limits

- Software pixel formats: `yuv420p`, `yuv420p10le`, `gray`; CUDA hardware
  frames: `AV_PIX_FMT_CUDA` using `FFCodec.hw_configs` and
  `av_hwframe_transfer_data` (copy to host, not zero-copy).
- External CUcontext/CUstream adoption through `Av1GpuCfg` is per encoder
  operation on the calling thread because FFmpeg may init, encode, and close
  on different threads.
- 10-bit CuSV1 encoding supports single keyframes and all-intra multi-frame
  (`-g 0`); 10-bit low-delay P is supported on 64x64 tile grids up to 128 tiles (2026-12-30); P decision uses 8-bit downshifted planes.
- Low-delay P supports grids of 64x64 tiles up to 128 tiles
  (8-bit 4:2:0 or monochrome), level 0..63, SPS max within single-tile limits; qp 0..255 and any positive fps are accepted.
- The optional 64x64 mono all-intra GPU path
  (`AV1_ENABLE_GPU_64X64`, `-gpu`) is bit-exact in tests but measured
  1.2928 ms full median vs 0.7485 ms host median across five runs; it is
  default off and the candidate was rejected on performance.
- `AVOption` surface is currently `qp`, `deblock`, `cdef`, `restoration`;
  generic FFmpeg options such as `-g` and `-b` map to `gop_size` and `bit_rate`.
- Per-session NVRTC precompile (2026-12-29): `av1_gpu_enc_create` warms the five GPU64 kernel sources when `-gpu` is eligible (Release build with `AV1_ENABLE_GPU_64X64=ON`), backed by the process-level `gpurt::compileToPtx` cache; module/workspace creation remains per thread/context at first encode.
- The encoder is not registered into the premade FFmpeg executable; it exists
  only in the rebuilt sibling checkout.
