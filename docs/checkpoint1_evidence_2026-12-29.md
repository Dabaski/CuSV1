# Checkpoint 1 evidence summary (2026-12-29)

Checkpoint 1 wording (docs/todo.md section 8):
"Keyframes complete: chroma + color, all sizes, lossless+lossy,
multi-frame streams, CLI app produces valid .ivf/.obu from y4m".

Status: **PARTIAL**.
The keyframe and 8-bit low-delay P surfaces are broad.
2026-12-30 update: 10-bit low-delay P is supported on 64x64 tile grids up to 128 tiles (multi-tile); P mode/MV decision uses 8-bit downshifted planes.
The snapshot below records HEAD 1b80bc0.
Multi-tile low-delay P restoration is now wired on the
64x64 tile grid.
This record lists the measured state at HEAD
`1b80bc0f53f95527df07392a910746e8c9586986` (2026-12-29).

## Verified results

| Check | Result |
|---|---|
| Full Release CTest | 25/25 passed, 232.96 s (`ctest_release_cli_tiles.log`) |
| Full Debug ASan CTest | 25/25 passed, 848.85 s (`ctest_asan_nonpow2.log`, at production-equivalent code; subsequent CLI tile change passed acceptance under ASan 2/2) |
| Byte-safe GATE | 920,796 bytes / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, equal to expected_primitives.txt |
| FATE full run | PASS 32 / FAIL 0; timestamp probes 2/2; CUDA-frame probes 16/16; reference comparisons 96/96 |
| TD0 ladder | rungs a-g PASS byte-exact; `FIRST DIVERGENT RUNG: none` |
| `av1_cli_tests` | 53/53 cases, 949,171/949,171 assertions |
| `av1_l6_pipeline_tests` | 573/573 cases, 1,236,880/1,236,880 assertions |
| `av1_l8_bitstream_tests` | 68/68 cases, 11,585/11,585 assertions |
| FFmpeg acceptance | Release 2/2 passed; Debug ASan 2/2 passed |

## Supported surfaces implemented and measured

### 8-bit keyframes

- Generic keyframe grid geometry: 8-bit 4:2:0 and monochrome, width/height multiples of 8 up to 4096,
  with 64x64 leaves and partial-edge 16x16 leaves.
- All 28 accepted residue classes are covered by the exhaustive predicate test, the l6 walk tests,
  the C ABI test, and CLI+FFmpeg decode (minimum and multi-SB representative per class).
- Lossless keyframes on the generic grid, including partial-edge leaves (16x16/40x48/48x48/176x144 and mono).
- Multi-tile keyframes (single-frame and all-intra multi-frame).
- Lossless multi-tile keyframes (single-frame and all-intra multi-frame).
- 8-bit low-delay P:
  - qp 0..255 (q0 = lossless),
  - any positive frame rate,
  - explicit level 0..63 and SPS max within single-tile limits,
  - 64x64 tile grids up to 128 tiles, including non-power-of-two SB counts such as 192x128,
  - 4:2:0 and monochrome,
  - lossless low-delay P,
  - restoration only at 64x64.

### 10-bit keyframes

- Generic keyframe grid geometry, 4:2:0 and monochrome.
- Lossless and lossy 10-bit keyframes.
- Partial-edge 16x16 HBD leaves.
- Multi-tile 10-bit keyframes (single-frame and all-intra multi-frame).
- 10-bit lossless multi-tile keyframes.

## Remaining gaps against the owner's Checkpoint 1/FFmpeg scope

1. **10-bit low-delay P**: still refused; HBD inter decision and emission are not wired.
2. **Restoration coverage**: multi-tile low-delay P and all-intra multi-frame restoration are wired;
   restoration remains 8-bit 4:2:0 only, and mono/lossless/10-bit or explicit multi-tile keyframes
   with restoration are refused.
3. **Non-4:2:0 / 4:4:4 / 4:2:2 encoding**: not supported by the current 4:2:0/mono
stream surface.
4. **Complete every-size/all-bit-depth proof**: finite test coverage is broad but
still not a complete matrix over all dimensions, bit depths, tools, and
session combinations.
5. **Held by owner**: Candidate B and B3 zero-copy device-buffer CUDA ABI / GPU
encode are not authorized and not started.

## 2026-12-30 multi-tile 10-bit P investigation (not landed)

Attempted to generalize the verified 64x64 10-bit low-delay P path to
multi-tile grids (128x128, 128x64, 64x128). The attempt tested both tile-0
and last-tile CDF carry, forced NEARESTMV with zero MV, and a fresh default
P-frame CDF context. All multi-tile HBD P streams still failed libdav1d
decode, including identical-frame sequences. The experiment was fully
reverted; no broken code or tests were committed. The verified 64x64 10-bit
low-delay P path at commit 3ac32ec remains intact.


## Relevant verification logs

- `build/n2_ref_probe/cli_full_after_cli_tiles.log`
- `build/n2_ref_probe/l6_after_tile_update.log`
- `build/n2_ref_probe/l8_after_tile_update.log`
- `build/n2_ref_probe/ctest_release_cli_tiles.log`
- `build/n2_ref_probe/ctest_asan_nonpow2.log`
- `build/n2_ref_probe/fate_b5_full_2026_12_29.log`
- `build/n2_ref_probe/td0_ladder_final_2026_12_29.log`
