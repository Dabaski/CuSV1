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
filtering and utility modules. Twenty-one committed `.obu` artifacts - nine
grayscale and 4:2:0 color keyframes, plus two forced-decision two-frame inter
streams (`structural_inter_64.obu`, 198 B, single 64x64 leaf;
`structural_inter_64_g32.obu`, 167 B, 2x2 of 32x32 leaves with neighbor
contexts and the luma inter tx-type symbol), the first searched-decision
two-frame stream (`structural_inter_search64.obu`, 201 B: ME + AMVP/injections
+ `mdStage0` + `fastLoopCore` + strict-`<` argmin, v4 headers; frame 1 NEWMV
with subpel MV (4,-32), its committed recon `inter_search64_recon.raw`),
the first searched 2x2 grid stream (`structural_inter_search64_g32.obu`,
236 B: four searched 32x32 leaves with neighbour-derived AMVP/DRL/mode/ref
contexts, its committed recon `inter_search64_g32_recon.raw`), and the first
3-frame multi-reference + compound stream
(`structural_inter_search64_compound.obu`, 218 B: v5 header, frame 2
NEAREST_NEARESTMV compound AVERAGE LAST+BWDREF, its committed recon
`inter_search64_compound_recon.raw`), and the decoded group-1 masked-compound
stream (`structural_inter_search64_masked.obu`, 219 B: frame 2
COMPOUND_DIFFWTD LAST+BWDREF, comp_group_idx=1, mask_type 0, its committed
recon `inter_search64_masked_recon.raw`), and the decoded OBMC motion-mode
stream (`structural_inter_search64_obmc.obu`, 272 B: frame 1 split-36/18
searched with OBMC selected for BL/BR, v6 header
is_motion_mode_switchable=1, its committed recon
`inter_search64_obmc_recon.raw`), the decoded WARPED stream
(`structural_inter_search64_warped.obu`, 301 B: WARPED leaves TR/BL, OBMC
BR, 89-bit/12-byte v6 header allow_warped_motion=1, its committed recon
`inter_search64_warped_recon.raw`), and the decoded GLOBALMV stream
(`structural_inter_search64_gm.obu`, 1,630 B: hash keyframe + shifted
frame, GM LAST TRANSLATION header, TL GLOBALMV, its committed recon
`inter_search64_gm_recon.raw`, 12,288 B), and the decoded ROTZOOM GM +
shear-quad GLOBALMV stream (`structural_inter_search64_gm_rot.obu`, 1,724 B:
hash keyframe + rotated F1, four GLOBALMV leaves with shear prediction,
19-byte V6 GM header, its committed recon `inter_search64_gm_rot_recon.raw`),
and the decoded IFS switchable-filter stream
(`structural_inter_search64_ifs.obu`, 234 B: CS4 keyframe + CS4-shift F1,
switchable filter header, chosen EIGHTTAP_SMOOTH packs, its committed recon
`inter_search64_ifs_recon.raw`) -
and the decoded inter-intra stream
(`structural_inter_search64_interintra.obu`, 323 B at P3-10 `8a5fcc3`: CS4
keyframe + `(shift+128+1)>>1` F1, top-left 32x32 inter-intra leaf, DC mode,
non-wedge, BL/BR NEWMV (16,-28) drl 0/1 under the full-RD decision; its
committed recon `inter_search64_interintra_recon.raw`) -
have decoder conformance results recorded in the
[conformance matrix](docs/decode_conformance.md).

There is **no end-to-end encoder path yet**: the "M1" work stood up an encoder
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
the P3 full-RD phase has started (design `docs/p3_full_rd_design_2026-12-17.md`;
P3-1 full-RD cost surface and P3-2 quadrant distortion landed at 8ffa80f,
oracle `golden_p3rd` 71 rows / 10,701 B; no switch-over or artifact
re-baseline yet); the remaining phases have a measured plan
(`docs/p4_p5_p6_design_2026-12-17.md`: P4 stream surface/CLI/C ABI/IVF
slices P4-1..P4-12, P5 in-loop filters P5-1..P5-8, P6 six-checkpoint DoD gate
measured 0/6, P7 FFmpeg phases). It is still a fixed single
decision cell with no full-RD policy, no CLI/ABI/stream output and no
general encode loop. The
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
