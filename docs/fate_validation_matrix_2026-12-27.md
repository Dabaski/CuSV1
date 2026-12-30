# Proposed FATE regression matrix for CuSV1 native `av1_gpu`

Date: 2026-12-27

The matrix is implemented in `tools/fate/fate_matrix.json` and driven by
`tools/fate/run_fate_matrix.ps1` (explicit run; not added to the default CTest
suite).

## Boundary: FATE regression is not AV1 specification conformance

FATE samples are real-world or codec-specific input files used for FFmpeg
regression testing. They are not a certification that CuSV1 produces
AV1-conformant streams. This matrix will be reported as a **FATE regression**
instrument, separate from:

- the AV1 specification/conformance tests and the existing
  `docs/conformance_matrix_2026-12-18.md` run;
- the primitive GATE and `tools/golden_gen` compiled-vendor goldens.

A passing FATE row means: FFmpeg decoded a source sample, CuSV1's native
`av1_gpu` encoder accepted the normalized raw input, and an independent FFmpeg
AV1 decoder accepted the produced stream with the expected dimensions, frame
count, pixel format and timestamps. It does not mean the CuSV1 AV1 stream is
bit-identical to SVT-AV1 or any other encoder, and it does not prove AV1
conformance.

## Sources and provenance

Official collection root: <https://fate-suite.ffmpeg.org/>

FFmpeg's own way to mirror the collection:
`rsync://fate-suite.ffmpeg.org/fate-suite/` (see
`tests/Makefile` in the pinned FFmpeg source). The collection has no single
blanket license: individual samples originate from different upstreams. The
CuSV1 repository will therefore:

- never commit FATE samples;
- download only the selected files into a gitignored scratch/cache directory
  (proposed default: `build/fate_cache/`, overridable with `-CacheDir`);
- record the official relative path, byte size and SHA-256 of each sample;
- record the FFmpeg command used to transform it;
- avoid redistributing the sample or its decoded frame data in any committed
  artifact.

The FFmpeg source used for the native adapter is the sibling checkout
`../ffmpeg-cusv1` at FFmpeg commit
`adcf20da26a0ef6a2cfe1b735d933d8ac10a7562`, matching the premade FFmpeg 7.1
build lineage already recorded in `docs/ffmpeg_phase0_toolchain_license.md`.

## Probe method (measured 2026-12-27)

Downloaded into `build/fate_samples/` from the official URL template:

```text
https://fate-suite.ffmpeg.org/<relative path>
```

Metadata probe command, using the premade static FFmpeg 7.1 `ffprobe.exe`:

```powershell
ffprobe.exe -v error -select_streams v:0 -count_frames `
  -show_entries stream=codec_name,profile,pix_fmt,width,height,chroma_location,color_range,color_space,field_order,r_frame_rate,avg_frame_rate,nb_read_frames,duration,sample_aspect_ratio `
  -of json <sample>
```

All 18 selected rows below were probed successfully. Decode-cleanliness was also
checked with:

```powershell
ffmpeg.exe -hide_banner -v error -i <sample> -map 0:v:0 -f null -
```

All 18 selected rows exited 0 with empty stderr. Rejected during investigation
(not in the matrix): `h264-444/444_8bit_cabac.h264` and
`h264-444/444_10bit_cabac.h264` (H.264 decode errors/warnings),
`mjpeg/ajpg_sample.avi` and `mov/uncv-gray8.mp4` (no decoder detected by this
FFprobe build).

## Table A - selected official FATE source samples (measured)

"Frames" is `nb_read_frames` from `ffprobe -count_frames`. "FPS" is
`avg_frame_rate`, falling back to `r_frame_rate` only for the proposed raw feed
when avg is `0/0` (noted in Table B).

| ID | Official FATE relative path | Codec / profile | Source pix_fmt | Source WxH | Frames | Avg FPS | SAR |
|---|---|---|---|---:|---:|---|---|
| h264-b-reorder | `h264/reference-b-reorder.h264` | h264 / High | yuv420p | 128x96 | 20 | 25/1 | 1:1 |
| h264-ba3 | `h264-conformance/BA3_SVA_C.264` | h264 / Extended | yuv420p | 176x144 | 33 | 25/1 | n/a |
| h264-high10 | `h264-high-depth/normal-10.h264` | h264 / High 10 | yuv420p10le | 352x288 | 10 | 25/1 | 128:117 |
| hevc-multislice | `hevc/tile_row_order_multislice.hevc` | hevc / Main | yuv420p | 800x192 | 32 | 25/1 | 1:1 |
| hevc-hdr10 | `hevc/hdr10_plus_h265_sample.hevc` | hevc / Main 10 | yuv420p10le | 1280x720 | 1 | 25/1 | n/a |
| hevc-mono | `hevc/hevc-monochrome.hevc` | hevc / Rext | gray | 384x240 | 1 | 25/1 | n/a |
| hevc-12b444 | `hevc/12bit-444-qp75.hevc` | hevc / Rext | yuv444p12le | 128x64 | 1 | 25/1 | n/a |
| vp9-66x66 | `vp9-test-vectors/vp90-2-02-size-66x66.webm` | vp9 / Profile 0 | yuv420p | 66x66 | 10 | 30000/1001 | 1:1 |
| vp9-422 | `vp9-test-vectors/vp91-2-04-yuv422.webm` | vp9 / Profile 1 | yuv422p | 160x90 | 10 | 50/1 | 1:1 |
| vp9-444 | `vp9-test-vectors/vp91-2-04-yuv444.webm` | vp9 / Profile 1 | yuv444p | 352x288 | 10 | 25/1 | 1:1 |
| vp9-10b420 | `vp9-test-vectors/vp92-2-20-10bit-yuv420.webm` | vp9 / Profile 2 | yuv420p10le | 160x90 | 10 | 50/1 | 1:1 |
| vp9-12b420 | `vp9-test-vectors/vp92-2-20-12bit-yuv420.webm` | vp9 / Profile 2 | yuv420p12le | 160x90 | 10 | 50/1 | 1:1 |
| vp9-10b440 | `vp9-test-vectors/vp93-2-20-10bit-yuv440.webm` | vp9 / Profile 3 | yuv440p10le | 160x90 | 20 | 50/1 | 1:1 |
| prores-422 | `prores/Sequence_1-Apple_ProRes_422.mov` | prores / Standard | yuv422p10le | 1920x1080 | 2 | 2997/100 | n/a |
| prores-4444 | `prores/prores4444_with_transparency.mov` | prores / 4444 | yuva444p12le | 1920x1080 | 1 | 25/1 | 1:1 |
| mpeg2-dvd | `mpeg2/dvd_single_frame.vob` | mpeg2video / Main | yuv420p | 720x576 | 1 | 0/0 (r=50/1) | 64:45 |
| av1-8bit | `av1-test-vectors/av1-1-b8-03-sizedown.ivf` | av1 / Main | yuv420p | 1280x720 | 20 | 0/0 (r=30000/1001) | 1:1 |
| av1-10bit | `av1-test-vectors/av1-1-b10-23-film_grain-50.ivf` | av1 / Main | yuv420p10le | 352x288 | 10 | 0/0 (r=30/1) | 1:1 |

Coverage of this set: source codecs h264, hevc, vp9, prores, mpeg2video and
av1; 8/10/12-bit sources; 4:2:0, 4:2:2, 4:4:4, 4:4:0 and monochrome; odd
source dimensions (66x66), non-square SAR, single-frame and multi-frame
samples, B-frame reorder, film grain, alpha, and SD/HD/4K-class resolutions.

## Why the first 18 smoke outputs contained exactly one frame

This was intentional for the initial feasibility smoke, not a property of the
samples:

1. The FFmpeg decode template explicitly used `-frames:v 1`, so each
   normalized raw file contained exactly one frame, even for the 20/33-frame
   and B-frame-reorder source samples.
2. The native adapter mapped `avctx->gop_size` to `1` unless it was greater
   than `1`, so the default `-g 1` path opened a CuSV1 single-frame
   (`still_picture=1`) session. Sending a second frame on such a session is a
   state error in the C ABI.
3. Therefore the initial 18 outputs each correctly contained one packet / one
   decoded frame with PTS 0. They did not exercise cross-frame reordering,
   multi-packet queues, or flush/drain behavior.

The adapter now maps FFmpeg `-g 0` to CuSV1 `gop_size == 0` (all-intra
multi-frame), keeps `-g > 1` for the 64x64 low-delay-P session, advertises
`AV_CODEC_CAP_DELAY`, and implements the `frame == NULL` flush path by calling
`av1_gpu_enc_send_frame(..., NULL, ...)` and draining with
`av1_gpu_enc_receive_packet`.

## Table B - initial single-frame CuSV1 validation matrix

This table is the one-frame-per-sample smoke matrix. Complete-sequence
coverage is the separate measured subset below.

All normalized inputs are written to **one raw frame** first (`-frames:v 1`) so
that the initial matrix stays within the current encoder surface: 8-bit
`yuv420p`/`gray` software frames and single-frame 10-bit `yuv420p10le` (10-bit
CuSV1 requires dimensions that are multiples of 64). All 10-bit normalized
inputs are therefore 128x128. Other normalized dimensions are multiples of 8
and have shown to be accepted by the native adapter in the smoke run below.

Decode template (the filter string selects the row's raw target):

```powershell
ffmpeg.exe -hide_banner -v error -y -i <sample> -map 0:v:0 -frames:v 1 `
  -vf "<scale=W:H:flags=bicubic,>format=<pixfmt>" -pix_fmt <pixfmt> -f rawvideo <id>.raw
```

| ID | Normalized CuSV1 raw input | Verified raw bytes | Proposed native encode | Independent decode assertions |
|---|---|---:|---|---|
| h264-b-reorder | yuv420p 128x96, 1 frame, 25 fps | 18,432 | `-c:v av1_gpu -qp 100 -frames:v 1` | codec av1, yuv420p, 128x96, 1 frame, pts 0 |
| h264-ba3 | yuv420p 176x144, 1 frame, 25 fps | 38,016 | same | codec av1, yuv420p, 176x144, 1 frame, pts 0 |
| h264-high10 | yuv420p10le 128x128 (scaled), 1 frame, 25 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| hevc-multislice | yuv420p 800x192, 1 frame, 25 fps | 230,400 | same | codec av1, yuv420p, 800x192, 1 frame, pts 0 |
| hevc-hdr10 | yuv420p10le 128x128 (scaled), 1 frame, 25 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| hevc-mono | gray 128x128 (scaled), 1 frame, 25 fps | 16,384 | same | codec av1, gray, 128x128, 1 frame, pts 0 |
| hevc-12b444 | yuv420p10le 128x128 (scaled), 1 frame, 25 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| vp9-66x66 | yuv420p 128x128 (scaled from 66x66), 1 frame, 30000/1001 fps | 24,576 | same | codec av1, yuv420p, 128x128, 1 frame, pts 0 |
| vp9-422 | yuv420p 128x128 (scaled), 1 frame, 50 fps | 24,576 | same | codec av1, yuv420p, 128x128, 1 frame, pts 0 |
| vp9-444 | yuv420p 128x128 (scaled), 1 frame, 25 fps | 24,576 | same | codec av1, yuv420p, 128x128, 1 frame, pts 0 |
| vp9-10b420 | yuv420p10le 128x128 (scaled), 1 frame, 50 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| vp9-12b420 | yuv420p10le 128x128 (scaled), 1 frame, 50 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| vp9-10b440 | yuv420p10le 128x128 (scaled), 1 frame, 50 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| prores-422 | yuv420p10le 128x128 (scaled), 1 frame, 2997/100 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| prores-4444 | yuv420p10le 128x128 (scaled, alpha dropped), 1 frame, 25 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |
| mpeg2-dvd | yuv420p 720x576, 1 frame, 50 fps | 622,080 | same | codec av1, yuv420p, 720x576, 1 frame, pts 0 |
| av1-8bit | yuv420p 1280x720, 1 frame, 30000/1001 fps | 1,382,400 | same | codec av1, yuv420p, 1280x720, 1 frame, pts 0 |
| av1-10bit | yuv420p10le 128x128 (scaled), 1 frame, 30 fps | 49,152 | same | codec av1, yuv420p10le, 128x128, 1 frame, pts 0 |

`-qp 100` is the native adapter default and matches the C ABI fixed-QP path.
The symbol `-frames:v 1` is on the raw decode; the raw file contains exactly one
frame.

### Multi-frame validation subset - complete sequences, measured

The source sequences below were decoded without `-frames:v 1` into raw files,
then encoded as complete sequences with the rebuilt native FFmpeg adapter and
`-g 0` (all-intra multi-frame). Raw decode used:

```powershell
ffmpeg.exe -hide_banner -v error -y -i <sample> -map 0:v:0 \
  -vf "<scale=W:H:flags=bicubic,>format=<pixfmt>" -pix_fmt <pixfmt> -f rawvideo <id>.raw
```

Native encode command:

```powershell
ffmpeg.exe -hide_banner -loglevel debug -y -f rawvideo -pix_fmt <pixfmt> \
  -s WxH -r <fps> -i <id>.raw -c:v av1_gpu -qp 100 -g 0 -f ivf <id>.ivf
```

| ID | Source frames | Raw input bytes | Native mode | IVF header frames | IVF packets | Packet/FFprobe PTS | Flush log | Default/libaom decode |
|---|---:|---:|---|---:|---:|---|---|---|
| h264-b-reorder | 20 | 368,640 | `-g 0` all-intra | 20 | 20 | 0..19 | `20 packets so far` | both exit 0; raw identical to each other |
| h264-ba3 | 33 | 1,254,528 | `-g 0` all-intra | 33 | 33 | 0..32 | `33 packets so far` | both exit 0; raw identical to each other |
| hevc-multislice | 32 | 7,372,800 | `-g 0` all-intra | 32 | 32 | 0..31 | `32 packets so far` | both exit 0; raw identical to each other |
| vp9-66x66 | 10 | 245,760 | `-g 0` all-intra | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| vp9-422 | 10 | 245,760 | `-g 0` all-intra | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| vp9-444 | 10 | 245,760 | `-g 0` all-intra | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| av1-8bit | 20 | 27,648,000 | `-g 0` all-intra | 20 | 20 | 0..19 | `20 packets so far` | both exit 0; raw identical to each other |
| h264-b-reorder-64x64-gop4 | 20 | 122,880 | `-g 4` low-delay P, `-r 30/1` | 20 | 20 | 0..19 | `20 packets so far` | both exit 0; raw identical to each other |
| h264-high10 | 10 | 491,520 | `-g 0` all-intra, yuv420p10le | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| vp9-10b420 | 10 | 491,520 | `-g 0` all-intra, yuv420p10le | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| vp9-12b420 | 10 | 491,520 | `-g 0` all-intra, yuv420p10le | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |
| vp9-10b440 | 20 | 983,040 | `-g 0` all-intra, yuv420p10le | 20 | 20 | 0..19 | `20 packets so far` | both exit 0; raw identical to each other |
| prores-422 | 2 | 98,304 | `-g 0` all-intra, yuv420p10le | 2 | 2 | 0..1 | `2 packets so far` | both exit 0; raw identical to each other |
| av1-10bit | 10 | 491,520 | `-g 0` all-intra, yuv420p10le | 10 | 10 | 0..9 | `10 packets so far` | both exit 0; raw identical to each other |

Every row above:

- encoded with exit 0;
- produced an IVF whose header frame count and actual packet count both equal
  the number of source frames;
- preserved output packet PTS as `0..N-1`;
- logged `av1_gpu: flushing multi-frame session (<N> packets so far)`, so the
  adapter's `frame == NULL` flush path executed and the C ABI flush marker was
  accepted;
- decoded with both the premade FFmpeg 7.1 default AV1 decoder and
  `libaom-av1` with exit 0, matching the expected frame count, dimensions, and
  pixel format, and both decoders produced identical decoded bytes.

The decoded lossy frames are intentionally not equal to the normalized source
raw (`source_equal=False` in the smoke record); this is not a bit-exact
encoder-parity check. 10-bit all-intra multi-frame is now included for the
six 10-bit sources with more than one frame; 10-bit low-delay P is supported
on 64x64 tile grids up to 128 tiles (2026-12-30), including deblock, CDEF and
restoration (CDEF-4d R4b-10), while the FATE rows themselves exercise the
keyframe/all-intra rows.
Low-delay P supports grids of 64x64 tiles up to 128 tiles (8-bit 4:2:0 or monochrome; e.g.
128x128) with level 0..63 and SPS max within single-tile limits; as of
2026-12-29 qp 1..255 and any positive fps are accepted, while the FATE row continues to use the committed `-g 4` and `-r 30/1` qp100 fixture.

The C ABI multi-frame tests `P4-6 F0: C ABI multi-frame all-intra session`
and `P4-6 F1: C ABI low-delay P session` also verify per-frame
`av1_gpu_enc_send_frame` / `av1_gpu_enc_receive_packet`, PTS 0-based or custom
offsets, `AGAIN` before a frame, one packet per frame, flush state, `EOF`
after flush, and state errors after flush. The full Release CTest suite passes
with these tests.

## Source-format coverage versus native CuSV1 encoder pixel formats

The source pixel formats in Table A describe what FFmpeg decoded. They are
**not** native CuSV1 encoder input formats.

Native CuSV1 `av1_gpu` software inputs, as implemented in
`tools/ffmpeg_plugin/av1_gpuenc.c` and the C ABI:

| CuSV1 native input | Status |
|---|---|
| `yuv420p` | supported (8-bit software frames) |
| `yuv420p10le` | supported for single-frame keyframes, all-intra multi-frame (`-g 0`) and low-delay P on 64x64 tile grids up to 128 tiles (multi-tile; 2026-12-30); P decision uses 8-bit downshifted planes |
| `gray` | supported (8-bit monochrome software frames) |
| `AV_PIX_FMT_CUDA` | accepted by the adapter via FFmpeg `hwupload_cuda`; current adapter transfers to host with `av_hwframe_transfer_data` (not zero-copy) |

Source formats that are **only** normalized by FFmpeg before CuSV1 sees them:
`yuv420p12le`, `yuv422p`, `yuv444p`, `yuv444p12le`, `yuv422p10le`,
`yuva444p12le`, `yuv440p10le`, and alpha-bearing frames. A successful FATE row
using one of those sources proves the FFmpeg decode/normalize plus CuSV1
encode/decode workflow, not native CuSV1 support for that source pixel format.

## Scrutiny answers (measured 2026-12-27)

1. **B-frame reordering:** The source sample
   `h264/reference-b-reorder.h264` really contains B frames (FFprobe reports
   I=1, P=17, B=2 of 20 output frames). FFmpeg's H.264 decoder outputs those
   frames in presentation order before CuSV1 ever sees them. CuSV1's output is
   sequential: `av1_gpu` emits keyframes (all-intra or single-frame) or
   low-delay P frames, with no B-frame reordering and no separate output DTS.
   The adapter therefore verifies sequential output and arbitrary packet PTS
   pass-through, not genuine encoder reordering; a future RA/B-frame encoder
   would need an explicit DTS/reorder design and tests.
2. **GOP behavior:** `-g 0` maps to CuSV1 `gop_size == 0` at
   `av1_gpu_init`; all frames in that session are all-intra. The adapter sets
   `AV_PKT_FLAG_KEY` on every `gop_size == 0` packet, advertises
   `AV_CODEC_CAP_DELAY`, and flushes/drains the session at EOF. Seven complete
   all-intra sequences (20/33/32/10/10/10/20 frames) passed with exact IVF
   header/packet/frame counts, PTS `0..N-1`, and the measured flush log. Low
   delay P (`-g 4`) also passed with 20 frames. IVF does not carry per-packet
   key flags, so key-flag correctness is enforced in the adapter code path and
   by the structural/flush checks rather than by IVF flag inspection.
3. **Backpressure:** At the CuSV1 C ABI, multi-frame `send_frame` appends one
   packet per frame to `Av1GpuEnc::pending` and returns `OK`; `receive_packet`
   drains FIFO with stored PTS. The new test
   `FFmpeg Phase 1: multi-frame C ABI queues sends before receives in PTS order`
   sends four frames without receiving, then receives four packets with PTS
   100..103 and byte content equal to `structural_f0_4frame.obu`. A
   single-frame session refuses a second send with `AV1_GPU_ENC_ERR_STATE`.
   At the FFmpeg generic layer, `avcodec_send_frame` returns `AVERROR(EAGAIN)`
   when its internal `buffer_frame` already holds an unsent frame; the adapter
   does not override that rule. The adapter itself drains one C ABI packet per
   callback, so the C ABI queue does not grow during normal FFmpeg use.
4. **Timestamp semantics:** The adapter assigns `pkt->pts = srcFrame->pts` and
   `pkt->dts = srcFrame->pts`; it does not generate `0..N-1` itself. The
   initial FATE harness rawvideo inputs generated `0..N-1` because rawvideo has
   no source timestamps. Explicit tests with FFmpeg `setpts` and `-r 30`
   produced output PTS `100,101,102,103`; with `settb=1/1000`,
   `setpts=250+N*40`, `-fps_mode passthrough`, and `-enc_time_base 1/1000`,
   the output timebase was `1/1000` and both IVF and FFprobe packet PTS were
   `250,290,330,370`. FFmpeg's own output synchronization/options can still
   transform timestamps before they reach the adapter (for example default CFR
   vs `-fps_mode passthrough`).
5. **Hardware frames:** `AV_PIX_FMT_CUDA` input is accepted through
   `hwupload_cuda`, but the adapter calls
   `av_hwframe_transfer_data(swFrame, frame, 0)`, copying device frames to
   host memory before calling the host C ABI. The current C ABI accepts only
   host pointers; avoiding that transfer requires a future device-pointer/
   device-buffer ABI and GPU encode path. Zero-copy is not implemented.
   Measured with harness `-CudaFrames`: all 16 `yuv420p` rows (8 single-frame
   + 8 multi-frame) encoded through `hwupload_cuda` with exit 0 and produced
   IVF files byte-identical to the corresponding software-frame encodes. The
   10-bit and gray `hwupload_cuda` probes exited -22 with
   `av1_gpu: unsupported pixel format 117`; CUDA-frame coverage is therefore
   only the 8-bit 4:2:0 rows.

## Independent decode assertions (implemented in the harness)

For every encoded IVF, the proposed harness will run Two independent decoders:
Using the premade static FFmpeg 7.1 build (its default AV1 decoder is
libdav1d):
1. `ffmpeg.exe -hide_banner -loglevel error -y -i <id>.ivf -f rawvideo -pix_fmt <expected> <id>.dec.raw`
2. `ffmpeg.exe -hide_banner -loglevel error -y -c:v libaom-av1 -i <id>.ivf -f rawvideo -pix_fmt <expected> <id>.aomdec.raw`
3. Compare decoded bytes from both decoders (must be identical) and check
   decoded byte count equals the expected normalized plane bytes.
4. `ffprobe.exe -count_frames` on the IVF: codec `av1`, expected width,
   height, pix_fmt, `nb_read_frames` equal to the expected count (1 for
   Table B; N for a multi-frame row), and frame PTS sequence
   `0..N-1` (single frame: `pts == 0`).
5. Verify source raw -> encoder input byte count and output packet count/
   timestamps in the JSON report.

## Reference encoder comparisons (`-ReferenceEncoders`, separate report)

Reference encoders available in the premade FFmpeg 7.1 build (verified):
`libaom-av1`, `libsvtav1`, `librav1e`. For each normalized raw input, the
implemented optional comparison runs `libaom-av1` and `libsvtav1` with their
normalized software inputs, decodes their outputs with the same independent
decoder, and records:

- decode success and frame count/dimensions/pixel format;
- encoded bytes and bits per pixel;
- PSNR and SSIM against the normalized source raw (FFmpeg `psnr`/`ssim`
  filters);
- the exact encoder options and versions.

The fixed reference options are `libaom-av1 -usage realtime -cpu-used 8 -crf
35` and `libsvtav1 -preset 10 -crf 35`. CuSV1 uses its native fixed `-qp 100`
setting. These are not matched-rate or matched-quality settings, so the
PSNR/SSIM and encoded-byte columns are informational comparisons, never a
parity verdict.

Measured with `-CudaFrames -ReferenceEncoders`: **32/32 rows PASS**, **16/16
CUDA-frame probes byte-identical to software**, **96/96 reference-comparison
records PASS** (26 CuSV1 + 26 `libaom-av1` + 26 `libsvtav1`). Example for
`h264-ba3` single-frame:

| Encoder | Options | Encoded bytes | PSNR | SSIM |
|---|---|---:|---:|---:|
| CuSV1 `av1_gpu` | `-qp 100 -g 1` | 2,726 | 34.825504 | 0.954202 |
| `libaom-av1` | `-usage realtime -cpu-used 8 -crf 35` | 4,724 | 46.613050 | 0.994005 |
| `libsvtav1` | `-preset 10 -crf 35` | 2,936 | 41.497383 | 0.985386 |

This is a quality/robustness comparison only. It will **not** assert
bit-exactness against libaom, libsvtav1, or any reference encoder because their
mode-decision and rate-control policies differ from CuSV1. No bit-exact parity
claim will be attached to a FATE row.

## Feasibility smoke already measured (2026-12-27)

These are pre-integration checks, not the proposed harness yet:

Initial one-frame smoke (all 18 Table B rows):
- All 18 rows decoded from the official FATE samples to their Table B raw
  formats with exit 0 and the exact expected byte counts (these commands had
  `-frames:v 1`).
- Using the rebuilt native `../ffmpeg-cusv1/ffmpeg.exe` (`av1_gpu` registered),
  all 18 normalized raw rows encoded with exit 0 using the default single-frame
  session.
- Premade static FFmpeg 7.1 decoded all 18 outputs with exit 0; every output
  reported `codec_name=av1`, the expected width/height/pix_fmt, one frame, and
  `pts=0`.
- `libaom-av1` decoder also decoded all 18 outputs with exit 0, and its raw
  output was byte-identical to the default decoder's raw output for every row.

Complete-sequence multi-frame smoke (the measured subset above):
- All 7 all-intra rows and the derived 64x64 low-delay-P row encoded with exit
  0, produced exactly N packets for N input frames, preserved PTS `0..N-1`,
  logged the C ABI flush marker, and decoded with both FFmpeg decoders;
  decoders agreed byte-for-byte. Lossy decoded frames differ from the source
  raw, so there is no bit-exact-source claim.
- Two reference-encoder smoke encodes of the normalized `h264-ba3` raw
  succeeded with `libaom-av1` and `libsvtav1` (exit 0). Full reference
  comparison is not yet run.

## Implemented harness layout

- `tools/fate/fate_matrix.json` - the 18 selected source rows plus the
  multi-frame subset: official relative path, source size/SHA-256,
  normalization filter, expected raw bytes, expected frame count, and
  expected decode metadata.
- `tools/fate/run_fate_matrix.ps1` - optional downloader into a scratch cache
  (checks size/SHA-256), FFmpeg decode, native `av1_gpu` encode, independent
  decode with both decoders, ffprobe/frame/PTS checks, and JSON result output.
  Default cache: `build/fate_cache/`; `-CacheDir` and `-OutDir` override.
  `-SingleOnly`, `-MultiOnly`, `-CudaFrames`, `-ReferenceEncoders`, and
  `-NoDownload` are available.
- Separate output/report label: `fate_regression` (never written into the
  AV1 conformance matrix).
- No FATE files are added to the repository or to CMake's default CTest suite.

Measured harness runs:

```text
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\fate\run_fate_matrix.ps1 `
  -CacheDir build\fate_samples -OutDir build\fate_results -NoDownload
[PASS] timestamp_probe arbitrary_pts_offset: pts=100,101,102,103
[PASS] timestamp_probe arbitrary_pts_timebase: time_base=1/1000 pts=250,290,330,370
fate_matrix: PASS 32 FAIL 0
```

- Single-frame suite alone: PASS 18 FAIL 0.
- Multi-frame suite alone: PASS 8 FAIL 0.
- Fresh-cache download test (multi-frame subset, default cache download path):
  PASS 14 FAIL 0, 13 unique sample files downloaded and hash-checked.
- CUDA-frame probe run (`-CudaFrames`, 8-bit `yuv420p` rows):
  - 16/16 CUDA-frame encodes exited 0 and were byte-identical to the
    corresponding software-frame IVF outputs;
  - timestamp probes passed;
- `fate_matrix: PASS 32 FAIL 0`.
- Full probe run (`-CudaFrames -ReferenceEncoders`):
- 32/32 core rows PASS;
- 16/16 CUDA-frame rows equal to software;
- 96/96 reference-comparison records PASS;
  - both timestamp probes PASS.

## Appendix - selected sample provenance

All sizes are bytes; hashes are SHA-256 of the unmodified downloaded files.

| ID | Path | Bytes | SHA-256 |
|---|---|---:|---|
| h264-b-reorder | `h264/reference-b-reorder.h264` | 10,272 | `76de7d5e49820449d222f4f265ea15e58e036aeb6e0a42fc4ad3ba38aa3c88f7` |
| h264-ba3 | `h264-conformance/BA3_SVA_C.264` | 10,611 | `f21e84fb480d24d1d912cc61d6487afd4f05b9a4956536313715a5741e3b695b` |
| h264-high10 | `h264-high-depth/normal-10.h264` | 44,299 | `a3dcf03cb29bcad7962913a2d128ee1f8f9d04ee6ea9434c80efb4d9cfd9fd8e` |
| hevc-multislice | `hevc/tile_row_order_multislice.hevc` | 7,655 | `b614099677c2bebb16455df88df1a72883dfa33db4ae353aeeb3923373538bda` |
| hevc-hdr10 | `hevc/hdr10_plus_h265_sample.hevc` | 77,718 | `663bd5179571133660a1e8ac260aa1f5bf8ce61d33dedb828a1cd7188771abcc` |
| hevc-mono | `hevc/hevc-monochrome.hevc` | 19,241 | `6bc712d48be38cbc3a6b7ed18e995c4e1b30249e45c6fd438948465f416f9c84` |
| hevc-12b444 | `hevc/12bit-444-qp75.hevc` | 6,781 | `e899332464fcec03f84a54cbfda5fbb70001f7d846123000914d69a1dd89d3f7` |
| vp9-66x66 | `vp9-test-vectors/vp90-2-02-size-66x66.webm` | 1,273 | `749e4260de357b2704117389cd0a620f73f8229043d214528d1cc7d81524faaa` |
| vp9-422 | `vp9-test-vectors/vp91-2-04-yuv422.webm` | 13,749 | `b5b1c12f6a828715bcdc15e7485c2c43a0afb53488093ed4fadbc02f9bed78bb` |
| vp9-444 | `vp9-test-vectors/vp91-2-04-yuv444.webm` | 16,114 | `00cfe11797b6b76e3217862d0a3bc7ef1244aa8481e635d8781160e84c6321a1` |
| vp9-10b420 | `vp9-test-vectors/vp92-2-20-10bit-yuv420.webm` | 12,690 | `c4b56b148d5039aa824fde3d4877dbd2604d0de7f77af96f4ba1ade537396a38` |
| vp9-12b420 | `vp9-test-vectors/vp92-2-20-12bit-yuv420.webm` | 12,683 | `89a9601f4e13c0de213968d54b6cf97fdb91698ada7d2d7a827025b05174de91` |
| vp9-10b440 | `vp9-test-vectors/vp93-2-20-10bit-yuv440.webm` | 78,567 | `2285f78197e1cd44a67381061839aa5ebb6cd2191c99b493c14f691fd1d3787e` |
| prores-422 | `prores/Sequence_1-Apple_ProRes_422.mov` | 165,179 | `2806dc524e74955cd93f06ac10707462739127e003c80721a49f6278e34b4393` |
| prores-4444 | `prores/prores4444_with_transparency.mov` | 217,309 | `26fae0c55c1f8065224c8ece5dea84d3464e5afd9804dfb73ea08eb193177043` |
| mpeg2-dvd | `mpeg2/dvd_single_frame.vob` | 122,880 | `3054d653e9e575ba0592de2ce223c813d9b8bc593981a1fc184ff6f49790942b` |
| av1-8bit | `av1-test-vectors/av1-1-b8-03-sizedown.ivf` | 35,317 | `64ede6740ca1192b2a84daf9e11e6e8f1dbc77752125cd7804f6d2fd92e9f784` |
| av1-10bit | `av1-test-vectors/av1-1-b10-23-film_grain-50.ivf` | 28,906 | `c36cf5ab6a2e9e27c212c06863759b60791e3fa681a0800b5d57fd4192ef29cb` |
