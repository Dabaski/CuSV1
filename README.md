# CuSV1

[![Dabaski/CuSV1 repository activity](https://gitstock.org/Dabaski/CuSV1/badge.webp)](https://gitstock.org/Dabaski/CuSV1)

An experimental port of selected [SVT-AV1](https://gitlab.com/AOMediaCodec/SVT-AV1)
encoder building blocks to CUDA 12.2, targeting NVIDIA Pascal (`sm_61`). Host
reference code follows the project's pinned SVT-AV1 snapshot, and CUDA kernels
are compiled at runtime with NVRTC.

> **Reference-line coverage: 74.4%** (111,418 of 149,812 non-blank reference
> lines; 70.6% of the original 157,718-line surface - the two denominators
> differ by the four generated `*_rtcd.*` dispatch files the Phase-2 ruler
> excludes per the tool's standing declaration), measured 2026-12-17 after
> the A2 pass-3 and A5/A7 pass-4 resets. This is wall-inclusive line coverage
> and is **not** a completion measure: 12,235 uncovered lines are portable
> parity-required code still unported (A4 full-RD 8,595, A3 searched-ME 2,003,
> A5 emission drivers 1,637), the encoder has no end-to-end encode path yet
> and is not production-ready. See
> [project status](docs/project_status.md) and the
> [production program](docs/production_program_2026-12-17.md); gap itemization
> in [gap itemization](docs/gap_itemization_2026-12-17.md).

## Current state

The project includes transforms and quantization (including the highbd twin,
highbd quantizer and lossless WHT), intra prediction, inter-prediction and
motion-estimation primitives, frame composition with a project-defined RD-lite
mode decision, entropy coding with inter-symbol and frame-header/tile writer
surfaces, structural AV1 bitstream output with packetizer helpers,
picture-management layout/threading surfaces, rate-control tables and drivers,
temporal filtering, the palette/segmentation remainder, and analysis,
filtering and utility modules. Thirty-six committed `.obu` artifacts - nine
grayscale and 4:2:0 color keyframes, plus two forced-decision two-frame inter
streams (`structural_inter_64.obu`, 198 B, single 64x64 leaf;
`structural_inter_64_g32.obu`, 167 B, 2x2 of 32x32 leaves with neighbor
contexts and the luma inter tx-type symbol), the first searched-decision
two-frame stream (`structural_inter_search64.obu`, 194 B at P4-3b 63f6f4f - was 201 B, sha 32FA4A99...: ME + AMVP/injections
+ `mdStage0` + `fastLoopCore` + strict-`<` argmin, v4 headers; frame 1 NEWMV
with subpel MV (4,-32), its committed recon `inter_search64_recon.raw`),
the first searched 2x2 grid stream (`structural_inter_search64_g32.obu`,
209 B at P4-3b 03c417d - re-baselined from 236 B when it became the first
stream carrying TX_MODE_SELECT + the full-RD winner's carried skip/txDepth/
txType/EOB/coeff state; four searched 32x32 leaves with neighbour-derived
AMVP/DRL/mode/ref contexts, its committed recon `inter_search64_g32_recon.raw`,
sha 30ABD04D...561DD7), and the first
3-frame multi-reference + compound stream
(`structural_inter_search64_compound.obu`, 211 B at P4-3b 63f6f4f - was 218 B, sha 9C2EE299...: v5 header, frame 2
NEAREST_NEARESTMV compound AVERAGE LAST+BWDREF, its committed recon
`inter_search64_compound_recon.raw`), and the decoded group-1 masked-compound
stream (`structural_inter_search64_masked.obu`, 212 B at P4-3b 63f6f4f - was 219 B, sha 9A80DB6A...: frame 2
COMPOUND_DIFFWTD LAST+BWDREF, comp_group_idx=1, mask_type 0, its committed
recon `inter_search64_masked_recon.raw`), and the decoded OBMC motion-mode
stream (`structural_inter_search64_obmc.obu`, 225 B at P4-3b 68a919d - was 272 B; now a carried-state stream, sha 477738F3...: frame 1 split-36/18
searched with OBMC selected for BL/BR, v6 header
is_motion_mode_switchable=1, its committed recon
`inter_search64_obmc_recon.raw`), the decoded WARPED stream
(`structural_inter_search64_warped.obu`, 261 B at P4-3b 68a919d - was 301 B, sha DE381FFA...: WARPED leaves TR/BL, OBMC
BR, 89-bit/12-byte v6 header allow_warped_motion=1, its committed recon
`inter_search64_warped_recon.raw`), and the decoded GLOBALMV stream
(`structural_inter_search64_gm.obu`, 962 B at P4-3b 68a919d - was 1,630 B, sha 05F29FE3...: hash keyframe + shifted
frame, GM LAST TRANSLATION header, TL GLOBALMV, its committed recon
`inter_search64_gm_recon.raw`, 12,288 B), and the decoded ROTZOOM GM +
shear-quad GLOBALMV stream (`structural_inter_search64_gm_rot.obu`, 1,165 B at P4-3b 68a919d - was 1,724 B, sha 93282BCB...:
hash keyframe + rotated F1, four GLOBALMV leaves with shear prediction,
19-byte V6 GM header, its committed recon `inter_search64_gm_rot_recon.raw`),
and the decoded IFS switchable-filter stream
(`structural_inter_search64_ifs.obu`, 209 B at P4-3b 68a919d - was 234 B, sha 4221EFCC...: CS4 keyframe + CS4-shift F1,
switchable filter header, chosen EIGHTTAP_SMOOTH packs, its committed recon
`inter_search64_ifs_recon.raw`) -
and the decoded inter-intra stream
(`structural_inter_search64_interintra.obu`, 307 B at P4-3b 68a919d - was 323 B at P3-10 `8a5fcc3`, sha DCE37900...: CS4
keyframe + `(shift+128+1)>>1` F1, top-left 32x32 inter-intra leaf, DC mode,
non-wedge, BL/BR NEWMV (16,-28) drl 0/1 under the full-RD decision; its
committed recon `inter_search64_interintra_recon.raw`) -
have decoder conformance results recorded in the
[conformance matrix](docs/decode_conformance.md).

**P4-8 (2026-12-18) landed the first end-to-end encode path**: `Av1GpuEnc`
(`src/l20_api`, C ABI) and `av1_gpu_cli` (`tools/cli`: y4m in -> `.obu` or
`.ivf` out, `--qp`, `--recon`, `--bench`, `--version`) encode the 64x64
8-bit 4:2:0/mono single-frame keyframe through the existing keyframe walk;
the CLI output for the 64x64 q100 fixture equals the committed
`structural_keyframe_color32.obu` (165 B; mono `structural_keyframe_d64.obu`,
440 B), `--recon` equals the committed CS4 F0 raw, and ffmpeg 8.0.1 decodes
the `.obu`/`.ivf` with both libdav1d and libaom-av1 to the recon byte-for-byte.
P4-2 added level derivation (`does_level_match`/`set_bitstream_level_tier`,
`--level`/`--sps-max`, oracle `golden_p4lvl` 52 rows) and a 1280x720 SPS
level-4.0 artifact; P4-3 added a generic keyframe SB-grid walk for 128x64,
128x128, 192x128, 176x168 and 128x64 mono (5 artifacts + recons), and the
**P4-3 tail** added a recursive forced keyframe partition tree (64x64 NONE iff
`has_rows && has_cols`, else SPLIT to 32x32/16x16 leaves; gathered 2-symbol
partition aliases; TX_16X16 luma / TX_8X8 chroma at 16x16; filter-intra flag)
with the full-frame partition context (`updatePartitionContextFull`), a
`DcSignLevelCoeffNaT<64>/<1024>` NA template and geometry admission
(multiples of 8, up to 4096; 32x32/48x48/64x80/80x64/64x96/176x144/1280x720).
That unlocked **176x144** (7,315 B, 17 leaves) and **1280x720** (241,216 B,
300 leaves), both decoded byte-exactly by ffmpeg 8.0.1 libdav1d and
libaom-av1; **P4-6 F0** (8e85786) added the first multi-frame stream
`structural_f0_4frame.obu` (658 B, 4 all-intra KEY_FRAME TUs, SPS at
every KEY_FRAME, `f0_4frame_recon.raw` 24,576 B, decoded as 4 frames
12/12 planes 1:1 by ffmpeg 8.0.1 libdav1d and libaom-av1), the
`golden_p4rps` RPS oracle (233 B / 6 rows), multi-frame session/CLI
support (`gop_size 0` all-intra; `gop_size 1` legacy single-frame
byte-identical) and matrix rows A-22/B-04/B-05 (matrix **42/42 PASS**);
**P4-6 F1** (4c8d63b) then added low-delay P: `structural_f1_4frame.obu`
(267 B, keyframe + 3 searched full-RD inter frames NEWMV f1 (4,-32) / f2
(-30,32) txDepth 1 / f3 (2,-32), `f1_4frame_recon.raw` 24,576 B, decoded 4
frames 12/12 planes 1:1 by libdav1d and libaom-av1), `golden_p4rps_f1`
(435 B / 11 rows), `--gop N` session/CLI, mandatory CDF counter reset on
reference-frame save, and matrix rows A-23/B-06/B-07 (matrix **45/45 PASS**);
**P4-4** (5649b5a) added uniform multi-tile keyframes:`structural_keyframe_128x128_tiles2.obu` (4,278 B, 128x128 2 tile columns = two
64x128 tiles, `keyframe_128x128_tiles2_recon.raw` 24,576 B) and
`structural_keyframe_256x128_tiles4.obu` (8,643 B, 256x128 2x2 tiles,
`keyframe_256x128_tiles4_recon.raw` 49,152 B), the `golden_p4tile` oracle
(8 rows / 9,934 B; tile_info bits + 1/2-byte size prefixes + 255/256
boundary + last-tile exclusion), `--tiles CxR` / `tileColsLog2`/
`tileRowsLog2` config + validateTileConfig, per-tile CDF/context walks and
matrix rows A-24/A-25 + 5 B rows (F1 45 -> 52).
**P4-9** (7f88cd6, generator fixup e0c4edc) added keyframe lossless: qp 0 /
`--lossless` -> `coded_lossless`/`all_lossless` q0 header + `ONLY_4X4` 4x4
WHT walk over the forced tree, with intra prediction per 4x4 TU from current
reconstructed neighbours; artifacts `structural_keyframe_lossless_64.obu` (601 B,
recon 6,144 B), `structural_keyframe_lossless_128.obu` (9,884 B, recon
24,576 B) and `structural_f0_lossless_2frame.obu` (3,134 B, recon 12,288 B;
F0 2-frame all-intra), recon == source byte-exact under libdav1d and libaom,
the `golden_p4lossless` oracle (14 rows / 2,428 B: 6 q0 header cells + 8 WHT
rows), `--lossless`/qp 0 CLI, and matrix rows A-26..A-28 + B-25..B-30
(matrix **61/61 PASS**); total committed
artifacts are now **36 .obu + 24 raw**. It is
still a **single-frame-keyframe / multi-frame all-intra / low-delay-P /
uniform-multi-tile-keyframe / lossless-keyframe path**
(F1 surface bounded to 64x64 4:2:0 8-bit qp100 30fps): tree shapes are forced (no
searched partition, vartx beyond 16x16 edges, tx-size or filter-intra
selection), and multi-frame, full-RD carried-state emission, tile config,
10-bit and rate control are not yet wired (P4-10/P4-12). P4-1 also landed generic
header/stream parameterization with a zero-invention oracle reproducing all
21 artifacts' headers byte-for-byte, and P4-11 the decode conformance matrix
harness (**61/61 rows PASS**, `docs/conformance_matrix_2026-12-18.md`). The
"M1" work stood up the encoder
seam (`src/l19_encoder`) with three wall-backend adapters, a driver
integration slice (a3b), the inter frame header + 2-frame TU assembly (a4a,
l8), the forced 64x64 inter emission walk + l19 two-frame driver +
ffmpeg-verified artifact (a4b: `-Inter 64` gate 6/6 planes), the 2x2
32x32 inter walk with neighbor contexts + luma inter tx-type + l19 driver +
artifact (a4c: `structural_inter_64_g32.obu`, `-Inter2 64` gate 6/6 planes),
the P2-10 searched decision driver (ME + AMVP + injections + `mdStage0` +
`fastLoopCore` + real dispatcher + inter fast cost) with its searched
emission + v4 header + l19 driver + artifact A
(`structural_inter_search64.obu`, `-InterSearch 64` gate 6/6 planes), and the
P2-11 per-leaf grid driver (neighbour-derived AMVP/DRL/mode/ref contexts) +
searched 2x2 emission + artifact B (`structural_inter_search64_g32.obu`,
`-InterSearch2 64` gate 6/6 planes, libaom cross-decode), and the P2-12
multi-reference + compound path (l7 compound writers/CDFs, v5 header,
3-frame TU assembler) + artifact C (`structural_inter_search64_compound.obu`,
`-InterSearchC 64` gate 9/9 planes, libaom cross-decode), the decoded
group-1 masked-compound artifact C2 (`structural_inter_search64_masked.obu`,
`-InterSearchM 64` gate 9/9 planes, libaom cross-decode), the decoded OBMC
motion-mode artifact D (`structural_inter_search64_obmc.obu`,
`-InterSearchO 64` gate 6/6 planes, libaom cross-decode), and the
WARPED artifact D2 (`-InterSearchW 64` gate 6/6 planes), GLOBALMV artifact E
(`-InterSearchG 64` gate 6/6 planes, libaom cross-decode) and ROTZOOM GM
artifact E2 (`-InterSearchG2 64` gate 6/6 planes, libaom cross-decode), and
the IFS artifact F1 (`-InterSearchF 64` gate 6/6 planes, libaom
cross-decode), and the compiled-SVT DIFFWTD mask_type oracle. The
forced-decision M1 spine is closed and P2/M2 searched-ME parity is in
progress (P2-1..P2-16 landed: P2 CLOSED 2026-12-17 at e75d75b; see
docs/p2_close_2026-12-17.md for the mode/setting matrix and the P3 handoff);
the P3 full-RD phase has landed through P3-10 (full-RD inter switch-over at
8a5fcc3 with the deliberate re-baseline: `golden_p3rd` 118,071 B / 1,154 rows
at 016b5d7 and `golden_rdo` 672,981 B / 6,615 lines) and P3-9b (recursive
partition tree at 016b5d7; P3 partition-search arm closed; P3-6b/P3-7c/P3-8b
remain named follow-ups); P4 is in progress (P4-1/P4-8/P4-11 landed at
56afbc2/58afb59/4ccbca6; next P4-2 level derivation and P4-3 generic SB walk +
emitters); the remaining phases have a measured plan
(`docs/p4_p5_p6_design_2026-12-17.md`: P4 stream surface/CLI/C ABI/IVF
slices P4-1..P4-12, P5 in-loop filters P5-1..P5-8, P6 six-checkpoint DoD gate
measured 0/6, P7 FFmpeg phases). The encode loop is still 64x64 keyframe-only
with fixed emission syntax; full-RD skip/TX/EOB/coeff emission and the
general multi-SB/multi-frame loop are P4-3/P4-6. The
2026-12-17 direction resets the goal to a full-parity, bit-exact,
production-ready encoder, with FFmpeg integration after production readiness;
the phase plan and truthful baseline are in the
[production program](docs/production_program_2026-12-17.md). The
[project status](docs/project_status.md) summarizes verified milestones and
important boundaries. See [the layer stack](docs/layers.md) for implementation
details.

## Build and test

Prerequisites: Windows, Visual Studio 2022 with MSVC, CMake 3.22+, and CUDA
Toolkit 12.2. GPU execution tests require a compatible NVIDIA device.

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

For setup, individual test targets, the golden gate, decoder verification, and
benchmarks, see [development and verification](docs/development.md).

## Documentation

- [Project status](docs/project_status.md) - progress, verified milestones,
  and remaining scope
- [Development and verification](docs/development.md) - build, tests, decoders,
  benchmarks, and reference notes
- [Layer stack](docs/layers.md) - implementation details by module
- [Bitstream](docs/bitstream.md), [emission walks](docs/emission.md), and
  [color/chroma](docs/color.md)
- [Decoder conformance](docs/decode_conformance.md) - per-artifact results
- [SVT test inventory](docs/svt_tests.md) - SVT's unit/API/E2E tests, their
  data sources, and the fixture-import plan
- [Provenance](docs/provenance.md) - reference sources for ported code
- [Roadmap and task register](docs/todo.md)
- [FFmpeg integration blueprint](docs/ffmpeg_integration.md)

## Reference and licenses

The pinned SVT-AV1 snapshot in `third_party/SVT-AV1/` is the 1:1 reference for
this port. It is upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240` (2026-08-15), a post-v4.2.0 master
snapshot that is not byte-identical to the official v4.2.0 tag. See its
`LICENSE` and `NOTICE` files. This project is not
affiliated with or endorsed by SVT-AV1's authors or the Alliance for Open Media.

Other third-party components and their license locations are described in
[development and verification](docs/development.md).
