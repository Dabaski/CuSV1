# Decoder evidence - aomdec and standalone dav1d (2026-12-27)

This record closes the "aomdec + dav1d + ffmpeg" evidence gap for the
conformance matrix without treating a SKIP as a PASS.

## Tools staged outside git

MSYS2 packages were downloaded (not installed system-wide) with `pacman -Sw`
and extracted into the gitignored `build/ucrt64/` directory:

- `mingw-w64-ucrt-x86_64-dav1d` 1.5.3-1
  - `build/ucrt64/dav1d.exe --version` -> `1.5.3`
- `mingw-w64-ucrt-x86_64-aom` 3.14.1-1
  - `build/ucrt64/aomdec.exe --help` exits 0
- runtime dependencies from `mingw-w64-ucrt-x86_64-gcc-libs` 16.1.0-5 and
  `mingw-w64-ucrt-x86_64-libwinpthread` 14.0.0.r92.g818fa6510-1

The extracted directory is scratch only and is not committed. The official
package cache is under `build/msys_pkgcache/`.

## Conformance matrix rerun with aomdec present

Command environment:
- premade static FFmpeg 7.1 (`ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1`)
- `build/ucrt64` on `PATH` so `aomdec.exe` resolves
- `TEMP`/`TMP` pointed at a workspace scratch directory (the premade static
  decoder otherwise cannot write under the user-profile temp directory in this
  environment)
- matrix generator: `tools/conformance_matrix.ps1` (scratch runner
  `build/n2_ref_probe/conformance_matrix_winps2.ps1` for Windows PowerShell
  5.1 native-error handling)

Measured result:
```text
matrix written: build\n2_ref_probe\conformance_matrix_ffmpeg71_aomdec.md
matrix: PASS 72 FAIL 0 SKIP 0
```
Exit code: `0`.

Evidence:
- `aomdec: present at C:\Users\Dabaski\Documents\Programming Projects\Av1_cuda 12.2\build\ucrt64\aomdec.exe`
- 29 Section A artifact rows all include `aomdec --summary exit 0`
- No matrix row contains `aomdec: SKIP`.
- Example rows:
  - A-01: `verify_decode4 -Geometry 32 exit 0 (1 CONTENT 1:1 checks); libaom-av1 null decode exit 0; aomdec --summary exit 0 | PASS`
  - A-23: `verify_decode4 -F1LowDelay 64 exit 0 (13 CONTENT 1:1 checks); libaom-av1 null decode exit 0; aomdec --summary exit 0 | PASS`
- Raw generated matrix: `build/n2_ref_probe/conformance_matrix_ffmpeg71_aomdec.md`
- Raw run log: `build/n2_ref_probe/conformance_matrix_ffmpeg71_aomdec.log`

Note: the conformance matrix's dav1d check uses FFmpeg's linked libdav1d. The
standalone `dav1d.exe` check below is a separate direct invocation.

## Standalone dav1d over all committed OBU artifacts

For every `*.obu` under `src/l8_bitstream/tests/goldens/` (37 files), the
following were run:

1. `build/ucrt64/dav1d.exe -i <artifact.obu> -o <scratch.dav1d.yuv>`
2. premade static FFmpeg 7.1 decode to raw video using the FFprobe pixel format
3. byte comparison of the two decoded outputs

Measured result:
- Artifacts tested: **37**
- standalone `dav1d.exe` exit 0: **37/37**
- decoded output byte-identical to FFmpeg libdav1d: **37/37**
- JSON detail: `build/fate_index/standalone_dav1d_results.json`
- line log: `build/n2_ref_probe/standalone_dav1d.log`

Examples:
```text
structural_f0_4frame.obu: dav1d_exit=0 bytes=24576 ffmpeg_exit=0 equal_ffmpeg_libdav1d=True
structural_keyframe_10bit_128.obu: dav1d_exit=0 bytes=49152 ffmpeg_exit=0 equal_ffmpeg_libdav1d=True
structural_f1_4frame.obu: dav1d_exit=0 bytes=24576 ffmpeg_exit=0 equal_ffmpeg_libdav1d=True
structural_keyframe_sps720p.obu: dav1d_exit=0 bytes=6144 ffmpeg_exit=0 equal_ffmpeg_libdav1d=True
```

## Interpretation

At this point the decoder evidence includes:
- FFmpeg libdav1d (content 1:1 vs recon for the matrix);
- FFmpeg libaom-av1 (null decode and content checks where used);
- standalone `aomdec` (Section A, no SKIP);
- standalone `dav1d.exe` 1.5.3 (37/37 committed OBU artifacts, byte-identical
  to libdav1d).

This evidence still does not turn FATE regression or successful decoding into
a claim of complete AV1 conformance or SVT-AV1 bit-exact encoder parity.
