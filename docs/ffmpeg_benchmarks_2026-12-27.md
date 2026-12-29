# Native FFmpeg av1_gpu benchmarks (2026-12-27)

Record of `-benchmark` runs of the rebuilt sibling FFmpeg executable
`../ffmpeg-cusv1/ffmpeg.exe` with the CuSV1 `av1_gpu` FFCodec adapter.

These are host-compute encode measurements of the current adapter. They are
not a GPU-first-wave result and are not a performance comparison against
SVT-AV1 or libaom. No new GPU kernel was added in this slice, so a
`ptxas -v` register/spill report is not applicable.

## Command template

```powershell
$env:PATH = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin;' + $env:PATH
ffmpeg.exe -benchmark -hide_banner -loglevel info -y `
  -f rawvideo -pix_fmt yuv420p -s <WxH> -r <fps> -i <normalized.raw> `
  -c:v av1_gpu -qp 100 -g <gop> -f null -
```

The normalized raw inputs are the complete multi-frame sequences produced by
`tools/fate/run_fate_matrix.ps1` from official FATE samples (see
`docs/fate_validation_matrix_2026-12-27.md`).

## Measured results

| Case | FFmpeg input | frames | mode | FFmpeg frame line | `bench` line | Derived frames / rtime |
|---|---|---:|---|---|---|---:|
| h264-ba3 | 176x144 yuv420p, 25/1 fps | 33 | `-g 0` all-intra | `frame=   33 fps=0.0 q=-0.0 Lsize=N/A time=00:00:01.28 bitrate=N/A speed=17.3x` | `bench: utime=0.078s stime=0.000s rtime=0.074s` | 445.9 fps |
| hevc-multislice | 800x192 yuv420p, 25/1 fps | 32 | `-g 0` all-intra | `frame=   32 fps=0.0 q=-0.0 Lsize=N/A time=00:00:01.24 bitrate=N/A speed=4.03x` | `bench: utime=0.312s stime=0.000s rtime=0.308s` | 103.9 fps |
| av1-8bit | 1280x720 yuv420p, 30000/1001 fps | 20 | `-g 0` all-intra | `frame=   20 fps= 17 q=-0.0 Lsize=N/A time=00:00:00.63 bitrate=N/A speed=0.542x` | `bench: utime=1.078s stime=0.094s rtime=1.170s` | 17.1 fps |
| h264-b-reorder-64x64-gop4 | 64x64 yuv420p, 30/1 fps | 20 | `-g 4` low-delay P | `frame=   20 fps=0.0 q=-0.0 Lsize=N/A time=00:00:00.63 bitrate=N/A speed=10.5x` | `bench: utime=0.047s stime=0.000s rtime=0.061s` | 327.9 fps |

All four commands exited 0. FFmpeg printed `fps=0.0` on the very short clips
where it did not report a non-zero aggregate; the last column is derived as
`frames / rtime` from the recorded `bench` line.

Raw logs:
- `build/n2_ref_probe/bench_ffmpeg_h264-ba3.log`
- `build/n2_ref_probe/bench_ffmpeg_hevc-multislice.log`
- `build/n2_ref_probe/bench_ffmpeg_av1-8bit.log`
- `build/n2_ref_probe/bench_ffmpeg_h264-b-reorder-64x64-gop4.log`
