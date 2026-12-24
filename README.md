# CuSV1

[![Dabaski/CuSV1 repository activity](https://gitstock.org/Dabaski/CuSV1/badge.webp)](https://gitstock.org/Dabaski/CuSV1)

An experimental AV1 video encoder that runs on NVIDIA graphics cards -
including older cards that were never given official software-encode support.

## What is this?

**AV1** is a modern, royalty-free video format. Services like YouTube use it
to send video over the internet efficiently. **SVT-AV1** is the open-source
reference encoder for AV1, maintained by the Alliance for Open Media.

CuSV1 re-implements the building blocks of the SVT-AV1 encoder so they run on
**CUDA**, NVIDIA's platform for programs that run on a graphics card. The
target hardware is the NVIDIA Pascal generation (the GTX 10-series and the
workstation cards of the same era, `sm_61`).

The point of the project is the encoder itself: a real software AV1 encoder
for CUDA hardware that the codec vendors never gave software AV1-encode
support. Any particular use for it - live streaming or otherwise - is
secondary.

## Where it stands today

Read this honestly: **CuSV1 is a long-running work in progress. It is slow by
design, and it is not production-ready.** Do not expect it to encode a movie
in real time.

- **Correctness first.** Every piece of the port is checked to produce
  bit-identical results against the reference encoder (the SVT-AV1 snapshot
  pinned in `third_party/SVT-AV1/`). Speed is a later phase; the current
  slowness is expected, not a defect.
- **Coverage: 74.4%** of the reference encoder's source lines are ported and
  verified (111,418 of 149,812 non-blank lines, re-measured 2026-12-23;
  identical to the 2026-12-17 value). This is a progress measure, not a
  completion measure: the encoder still covers only a subset of the
  reference's modes. WIRED SHARE is 44.2% (49,240 of 111,418 covered lines are
  in areas wired into the emission); INDEPENDENCE is 19 of 114 test files
  carrying a golden/committed oracle. The remaining gap is itemized in
  [gap itemization](docs/gap_itemization_2026-12-17.md); the plan for the
  remaining work is the [production program](docs/production_program_2026-12-17.md)
  and the [roadmap](docs/todo.md). See also [project status](docs/project_status.md).
- **What works end-to-end today:** a small command-line tool (`av1_gpu_cli`)
  encodes single frames and short clips - keyframes at many sizes, 8-bit and
  10-bit, grayscale and color, lossless, all-intra clips, short low-delay-P
  clips, multi-tile frames, loop-restoration/deblock/CDEF (`--restoration`,
  `--deblock`, `--cdef`), and one-pass bitrate-limited encodes. Every
  output stream is verified by real decoders.
- **Verification is the backbone:** 23 test targets are registered (l0-l19,
  pipeline, cli, and the ffmpeg acceptance line; `ctest -N` at HEAD,
  2026-12-23). The full suite at HEAD (5a9498c + in-flight WIP,
  2026-12-23) measured **22/23** in 404.08 s (l19_encoder red: the known
  P-frame restoration-descope WIP; the previous dated full-suite run was
  21/21 at 9c6e05e, 404.41 s, 2026-12-22). A 442-line "golden" gate matches
  byte-for-byte; and a 72-check conformance matrix passes with zero
  failures (see [conformance matrix](docs/conformance_matrix_2026-12-18.md)).

## Building and testing

You need:

- Windows with Visual Studio 2022 (MSVC)
- CMake 3.22 or newer
- CUDA Toolkit 12.2
- An NVIDIA Pascal (`sm_61`) GPU for the tests that execute on the device

From the repository root:

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

Tests that need a GPU you do not have report `SKIP:` instead of failing. For
the full development workflow - individual tests, the golden gate, decoder
checks and benchmarks - see
[development and verification](docs/development.md).

## Trying the encoder

The CLI reads `.y4m` video (a simple uncompressed format; ffmpeg can convert
to it with `ffmpeg -i video.mp4 -pix_fmt y4m input.y4m`) and writes `.obu`
(raw AV1) or `.ivf` (a container ffmpeg can read):

```powershell
build\tools\cli\Release\av1_gpu_cli.exe -i input.y4m -o output.obu --qp 100
```

Useful options:

| Option | What it does |
|---|---|
| `--qp N` | Quality, 1..255 (higher = better and larger); `--qp 0` or `--lossless` = lossless |
| `--gop N` | Encode a short low-delay-P clip (every Nth frame is a keyframe) |
| `--tiles CxR` | Split the frame into uniform tiles (e.g. `2x2`) |
| `--bitrate N` | One-pass bitrate-limited encode (with `--min-qp`/`--max-qp` bounds) |
| `--level N`, `--sps-max WxH` | Stream level and maximum-size signaling |
| `--cdef`, `--deblock`, `--restoration` | Apply the early in-loop filters to the keyframe |
| `--recon out.raw` | Write the encoder's own reconstruction (for verification) |
| `--bench`, `--version`, `--help` | Timing line, version, usage |

## How correctness is checked

In plain terms, three layers:

1. **Goldens.** The ported code is run against stored, pre-computed expected
   outputs taken from the reference encoder. Any deviation fails the build.
   37 committed test streams and 25 reference reconstructions live in
   `src/l8_bitstream/tests/goldens/`.
2. **Real decoders.** Every committed test stream is decoded with real-world
   decoders (ffmpeg with libdav1d and libaom), and the decoded pixels are
   compared byte-for-byte with the encoder's own reconstruction.
3. **Conformance matrix.** An automated harness runs the full set of checks
   over the committed streams and the CLI; the latest run is
   [72 PASS / 0 FAIL](docs/conformance_matrix_2026-12-18.md).

## Documentation

Start with the [documentation guide](docs/index.md) - it explains every doc
in `docs/` in plain language and suggests reading paths.

| Doc | What it is |
|---|---|
| [Documentation guide](docs/index.md) | Plain-language map of every doc - start here |
| [Project status](docs/project_status.md) | Verified milestones, scope boundaries, current numbers |
| [Development and verification](docs/development.md) | Build, tests, decoders, benchmarks, third-party notes |
| [Layer stack](docs/layers.md) | How the code is organized, module by module (deep) |
| [Bitstream](docs/bitstream.md), [emission walks](docs/emission.md), [color](docs/color.md) | How frames become decoder-readable bytes |
| [Decoder conformance](docs/decode_conformance.md) | Per-artifact decoder results and investigation record |
| [Conformance matrix](docs/conformance_matrix_2026-12-18.md) | Latest automated conformance run (generated) |
| [SVT test inventory](docs/svt_tests.md) | SVT's tests, their data, and the reuse plan |
| [Provenance](docs/provenance.md) | Function-by-function source citations |
| [Roadmap and task register](docs/todo.md) | What is planned, in progress, and done |
| [FFmpeg integration blueprint](docs/ffmpeg_integration.md) | Plan for making CuSV1 a native FFmpeg encoder |

## Reference and licenses

The pinned SVT-AV1 snapshot in `third_party/SVT-AV1/` is the 1:1 reference
for this port. It is upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240` (2026-08-15), a post-v4.2.0 master
snapshot that is not byte-identical to the official v4.2.0 tag. See its
`LICENSE` and `NOTICE` files. This project is not affiliated with or endorsed
by SVT-AV1's authors or the Alliance for Open Media.

Other third-party components and their license locations are described in
[development and verification](docs/development.md).