# The benchmark matrix tool (av1_bench_matrix)

Plain-language guide to `tools/bench_matrix/av1_bench_matrix`, the second
benchmark tool in this repository. Read `development.md` first for the build
and test setup this tool assumes.

## What it is for

CuSV1 is a software AV1 encoder that runs on CUDA. It is in its first
development phase: correctness first, speed later. The encoder is therefore
slow by design, and that slowness is expected, not a defect.

This tool exists to answer one question: **where does the encode time go?**
It sweeps a matrix of encode configurations, measures each one, and prints a
ranked report. The slowest configurations and the ones that miss their target
bitrate are listed first, so the places that need optimization are visible at
a glance. It is a locating instrument, not a throughput claim: the numbers it
prints are expected to be far below real-time.

## What it measures

For every configuration in the matrix:

- **Encode**: the wall time of the CuSV1 encode, driven through the
  encoder's C application binary interface (ABI) - the same interface the
  command-line tool uses. Session setup and source-frame generation are
  excluded from the timing.
- **Decode**: the wall time of the produced stream decoded with the
  machine's ffmpeg, using the libdav1d reference decoder. This is the same
  decoder family the project's decode gates use. CuSV1 has no decoder of its
  own yet, so this leg is reference-decoder context, not a CuSV1 measurement.
  The ffmpeg process start is included in the timing.

Content correctness is not this tool's job. Verifying that a stream decodes
byte-for-byte to the expected reconstruction is
`tools/verify_decode4.ps1`'s job.

## The axes it sweeps

Every axis is a list; the tool runs the product of all lists.

| Flag | Axis | Values |
|---|---|---|
| `--resolutions` | coded frame size | e.g. `64x64,128x128,256x256` |
| `--fps` | frame rate | e.g. `24,30,60` or `30000/1001` |
| `--qp` | fixed quantizer index | 0..255; higher means more compression and lower quality; 0 is lossless |
| `--bitrate` | target bitrate for the one-pass rate controller | bits per second, e.g. `1000000` |
| `--gop` | group-of-pictures (GOP) structure | `1` = single frame, `0` = all-intra, `N` = low-delay P with that GOP length |
| `--tiles` | uniform tile grid | e.g. `2x2` (columns x rows, powers of two) |
| `--filters` | in-loop filters | `off`, `deblock`, `cdef`, `both` |
| `--chroma` | chroma format | `420` or `mono` |
| `--bit-depth` | sample depth | `8` or `10` |
| `--pattern` | synthetic source content | `flat`, `gradient`, `noise`, `edges` |

Frames per encode (`--frames`), repetitions (`--reps`), warm-up passes
(`--warmup`), and whether to skip the decode leg (`--no-decode`) control the
run. Three presets (`--preset quick`, `std` or `full`) give sensible defaults;
any explicit flag overrides the matching preset axis.

## How to build and run it

```powershell
cmake --build build --config Release --target av1_bench_matrix
build\tools\bench_matrix\Release\av1_bench_matrix.exe --preset std --csv results.csv --json results.json
```

Put the CUDA Toolkit `bin` directory on `PATH` before running, and have
`ffmpeg` on `PATH` (or point `--ffmpeg` at it). `--list` expands the matrix
and exits without running. `--selftest` runs the tool's built-in logic tests.

Produced streams go to a temporary directory and are deleted after decoding.
`--out-dir DIR` keeps them in DIR. If the temporary directory cannot be
created (some sandboxed sessions), the tool falls back to `.\av1_bm_run`
under the working directory and says so.

## What the report shows

Each configuration prints one line: status, a compact tag (size, rate,
quality, GOP, tiles, filters, chroma, bit depth, pattern, frame count),
encode milliseconds per frame, encode fps, decode fps, megapixels per
second, output versus target bitrate, and the encode/decode time ratio. For
low-delay P runs, a keyframe-versus-P-frame split is appended.

The summary ranks the results:

- **Top optimization targets**: the OK configurations with the slowest
  encode fps.
- **Worst bitrate convergence**: the configurations with a bitrate target
  that are furthest from it.

Configurations the encoder refuses at setup are reported as `REJECTED` with
the encoder's own reason, never hidden. A configuration can also be
`ENCODE_ERROR` (the encoder failed mid-run) or `DECODE_FAIL` (ffmpeg could
not decode the stream). `--json` and `--csv` write the same results to files
for later analysis.

## Measured example (2026-12-21)

Machine: NVIDIA GeForce RTX 3090, driver 591.86; encoder ABI 0.4.0; ffmpeg
8.0.1-full_build with libdav1d. The `std` preset (30 configurations) ran to
completion with 30 of 30 OK. These numbers are a snapshot of one machine on
one day; they move as the encoder changes.

- Slowest encode: `640x480 q32 all-intra` at 31.2 ms/frame (32.0 fps,
  9.8 megapixels/s). Fastest: `64x64 q100 all-intra` at 1076.8 fps.
- Megapixels per second stays near 10 across frame sizes, so per-pixel work
  dominates; small frames are dominated by fixed per-encode overhead.
- Worst bitrate convergence: `640x480` at a 1000 kbps target produced
  19755 kbps (about 19.8x over). The one-pass rate controller did not reach
  the target on this synthetic content. Whether that is a rate-control gap
  or a content effect is exactly the kind of question this tool is meant to
  surface; it needs investigation before any conclusion.
- Keyframe-versus-P split (low-delay P, 64x64, noise source): keyframe
  1.6 ms, P-frame 3.9 ms.

## Limitations, stated plainly

- The encoder is slow by design in this phase. These numbers are not a
  throughput claim and must not be quoted as one. Any performance change
  needs a paired before/after measurement with the same configuration (see
  `development.md` and `AGENTS.md`).
- The source is synthetic (flat, gradient, noise, edges), not real video.
  Bitrate behavior on synthetic content can differ from real content.
- The decode leg is the reference decoder, not CuSV1.
- Encode timing excludes session setup and source generation; decode timing
  includes the ffmpeg process start. Very short runs are dominated by that
  startup.
- The tool is not a CTest target (same class as `tools/bench`). Its pure
  logic - axis parsing, matrix expansion, metrics, formatting - is covered
  by the built-in `--selftest` (72 checks, measured 2026-12-21); the runner
  is verified by live runs.

## Related tools

- `tools/bench/av1_bench` - benchmarks one fixed frame path with stage-level
  detail; use it for paired before/after performance measurements.
- `tools/verify_decode4.ps1` - decoder acceptance and content 1:1
  verification against committed reconstructions.
- `tools/cli/av1_gpu_cli --bench` - the command-line encoder's own timing
  mode for a single encode.
