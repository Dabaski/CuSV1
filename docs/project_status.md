# Project status

## At a glance

CuSV1 is an experimental, correctness-first port of selected SVT-AV1 encoder
building blocks to CUDA 12.2 for NVIDIA Pascal (`sm_61`). Host reference
implementations are ported from the pinned SVT-AV1 snapshot in
`third_party/SVT-AV1/` (upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15); CUDA kernels are
JIT-compiled with NVRTC.

**Active goal (direction of 2026-12-17):** a full-parity, bit-exact,
production-ready encoder (every mode, tool and setting); FFmpeg integration
after production readiness. The plan and truthful baseline are in the
[production program](production_program_2026-12-17.md). The earlier 2026-12-10
"goal achieved under interpretation (a)" statement described the coverage
campaign at its ratified wall ceiling; it is withdrawn as a completion claim.

**Reference-line coverage: 74.4%**, re-measured 2026-12-17 by
`powershell -NoProfile -ExecutionPolicy Bypass -File tools\coverage.ps1`
(111,418 of 149,812 non-blank reference lines; pre-ruler equivalent
111,418/157,718 = 70.6%). This followed the A2 pass-3 reset (A2 0.9195 ->
0.80017; covered 3,198 -> 2,783; total -415) and the A5/A7 pass-4 reset
(A5 0.9239 -> 0.77411, 7,816 -> 6,549; A7 0.6929 -> 0.53412, 995 -> 767;
total -1,495; over-credit that the live tree does not support);
see [coverage rebaseline](coverage_rebaseline_2026-12-17.md) and
[coverage reset 2](coverage_reset2_2026-12-17.md). The number is WALL-INCLUSIVE
reference-line coverage: 38,394 lines remain uncovered = 14,399 identified
unported (2,164 non-portable wall + **12,235 portable, parity-required**) +
5,337 accounting/header residual + 18,658 other itemized wall/park story
([gap itemization](gap_itemization_2026-12-17.md)). It is **not** a completion
or production-readiness measure, and the "all portable C ported 1:1" parity
claim is not independently reproducible (no wall-excluded denominator exists
in the tool). It is reported with **WIRED SHARE 44.2%**
(49,240 / 111,418 covered lines in areas wired into the emission) and
**INDEPENDENCE 19 of 114 test files** with a golden/committed oracle
(mutation-audited 114/114; estimated line-share independence 52.5% as of the
2026-11-15 remediation).

The 2026-11-15 external review and the remediation are recorded in
[external review](external_review_2026-11-15.md) and
[remediation](remediation_2026-11-15.md); the historical coverage campaign is
recorded in [campaign decomposition](campaign_100_decomposition.md),
[todo](todo.md), and [campaign handoff](campaign_handoff_2026-12-09.md).

## Verified milestones

- The project has 20 CTest targets. The full Release suite last measured
  **20/20 passing on 2026-12-17** at 1a8579e (398.47 s; earlier runs that day
  399.2 s at b702e2e, 380.36 s at d30b405, 386.81 s at fb556f1, 387.69 s at
  0759629; l4_intra 273-284 s, pipeline
  ~73 s, l5_motion ~23 s, l3_transforms ~15 s; the rest <= 1.2 s). The 20th target,
  `l19_encoder`, was added by the 2026-12-10..14 M1 seam commits; docs quoting
  19/19 are pre-M1 and stale.
- The golden primitive gate last measured **435/435 lines with a zero diff on
  2026-12-17** (903,164 B; M1-a4b 1a8579e added the real forced-inter walk:
  +16,283 B / +5 lines = five new gate lines (inter64_tile 18 B, inter64_eobs,
  inter64_recon_y/u/v) and two rewritten placeholder lines (frame_obu_v3_inter
  157 -> 31 B, tu_inter64 324 -> 198 B); the a4a placeholder file was 886,881 B
  / 430 lines, and 885,347 B / 427 lines before that).
- Ten committed structural AV1 artifacts: nine single-frame q100 keyframes
  (five grayscale geometries + four 4:2:0 color geometries) and one two-frame
  forced-decision inter stream (`structural_inter_64.obu`, 198 B, 64x64 4:2:0
  q100, frame 1 = LAST/NEARESTMV/MV=0/skip=0, TX_64X64 luma + TX_32X32
  chroma; ffmpeg 8.1.2 decodes 12,288 B and all 6 planes are content-1:1
  against `ecs432_recon_y/u/v` and `inter64_recon_y/u/v`; new
  `tools/verify_decode4.ps1 -Inter 64`). Their decoder acceptance and
  reconstruction comparisons are recorded per artifact and plane in
  [decoder conformance](decode_conformance.md). Lossless artifacts do not
  exist; all are one tile.
- The host and GPU frame paths are verified against each other at the five
  square geometries for the configurations recorded in the layer and
  conformance docs.
- **M1 encoder seam (2026-12-10..14, four commits):** `src/l19_encoder`
  (target #20) holds `interPredictAdapter` (0be4bd0, forced-MV single-ref
  prediction via `encMakeInterPredictor`), `estimateTransformAdapter`
  (213a890, zero-residual TX_64X64 tested), `quantizeInvQuantizeAdapter`
  (92c20d6, l3 quantizer, TX_16X16 only, single qindex, no QM/rdoq/shave) and
  the a3 chroma ref-copy dispatch at MV=0 (b702e2e, same ref plane, luma
  origin, no ROUND_UV). These adapters are referenced only from
  `src/l19_encoder` and its tests: no production encode path calls them yet.
- **M1-a3b (d30b405, 2026-12-17):** the predictor origin contract is fixed
  and a driver-level test now drives `performInterCodingLoop` through the
  three real adapters: a luma 16x16 block at (16,16) in a 64x64 frame at
  MV=0 lands at its block coordinates (ref-copy) while the frame origin and
  outside cells stay sentinel; RED was 1019 failing assertions (the adapter
  wrote the prediction at the recon origin); l19_encoder 5/5 cases / 8901
  assertions; full ctest 20/20 @ 380.36 s; GATE diff 0. Deferrals named:
  zero-residual only, chroma origin, 16-bit, 64x64/SB-64 constants, MV=0
  single reference.
- **M1-a4a (fb556f1, 2026-12-17):** inter frame header + multi-frame SPS +
  2-frame TU assembly against an independent generator gate. The 88-bit
  (11-byte) forced inter header is `30 e0 20 00 00 03 64 00 00 00 80`;
  `sps_obu_v3_multi` = 11 B with `still_picture=0`; `frame_obu_v3_inter` =
  157 B; `tu_inter64` = 324 B. l8 gained `writeSequenceHeaderObuV3(dst,
  maxDim, stillPicture=1)`, `writeInterFrameHeaderV3` and
  `assembleTwoFrameTUv3`; keyframe v3 bytes are unchanged. The previously
  unexercised l7 inter header branches matched the independent walk
  byte-for-byte (no l7 defect). New test 820 assertions; l8 35/35 cases /
  5717 assertions; ctest 20/20 @ 386.81 s; GATE 886,881 B / 430 lines /
  diff 0. The a4a inter OBU carries the CS4 keyframe tile for the assembly
  gate; the inter emission walk and 2-frame decode gate are a4b.
- **M1-a3c (five commits, 2026-12-17):** the l19/l6 inter seam is completed
  for the forced-decision slice. `d35d913` a3c2 TX_8X8+TX_4X4 quantize
  dispatch; `4797b5a` a3c3 cul_level DC-sign semantics via l3
  `computeCulLevel` (fixed the a2b inline cul that omitted DC-sign bits:
  131 vs 3 for TX_16X16 coeff[0]=3,[1]=-6); `22f6096` a3c1 geometry contract
  (additive U/V refs+strides, frame dims, superblock size, mb edges,
  subsampling; `cl::buildInterPredictionArgs` factored for a4b) + the
  fractional-MV luma oracle (clamp anchor mv (163,0): HEAD predicted the
  col-35 copy with 251/256 cells differing; independent Python oracle matched
  the port on every cell); `2f71fdc` a3c4 4:2:0 chroma U/V refs + ROUND_UV
  origin/dst with the guarded legacy arm for the a3 fixture (M4 legacy=false
  crashes the a3 chroma test - no silent luma fallback); `0759629` a3c5
  TX_32X32 dispatch. l19 16/16 cases / 39,796 assertions; l6 358/358 /
  531,450 assertions; ctest 20/20 @ 387.69 s; GATE 886,881 B / 430 lines /
  diff 0. a3c6 TX_64X64 emission-domain and a3c7 residual-MV are deferred
  (a4b's l6 emission chain does not need a3c6).
- **M1-a4b (three commits, 2026-12-17):** the first decoder-verified
  multi-frame inter stream. `98773b6` a4b-A: the golden_gen forced-inter
  drive (independent decoder-order walk, 5 inter default-CDF extracts, real
  inter64_tile replacing the a4a placeholder; GATE +5 lines and 2 rewritten
  lines); `8306e01` a4b-B: `pipeline::encodeFrameInterQ` (the forced 64x64
  inter emission walk: partition NONE, skip 0, is_inter 1, single-ref LAST
  0/0/0 ctx 1, NEARESTMV newmv 1/zeromv 1/refmv 0, luma TX_64X64 compacted,
  U then V TX_32X32, prediction via `cl::InterPredictionFn`, recon, no
  inter tx-type since TX_64X64 is DCTONLY; l6 359 cases / 537,656
  assertions; `inter_emission.cpp` is the only l6 TU including
  inter_symbols.h because l16_rdo macros collide with l7's InterpFilter
  enum); `1a8579e` a4b-C: l19 `encodeForcedInterFrame` (frame 0 =
  encodeFrameChromaQ c32, frame 1 = encodeFrameInterQ with the real a1
  adapter, `assembleTwoFrameTUv3`), committed
  `src/l8_bitstream/tests/goldens/structural_inter_64.obu` (198 B),
  three-way identity in l8/l19 tests, and `tools/verify_decode4.ps1 -Inter
  64` (ffmpeg 8.1.2, 12,288 B, all 6 planes 0 differing). GATE 903,164 B /
  435 lines / diff 0; ctest 20/20 @ 398.47 s; l8 36/36 / 5,914; l19 17/17 /
  40,197. Generator, port and ffmpeg agree on the 198-byte TU and all six
  planes. Deferrals: a4c multi-block contexts + inter tx-type, searched ME
  (P2), l18 picmgmt, CLI/ABI.
- The M1 forced-decision inter frame is the first artifact of the production
  program: driver integration + origin contract (a3b LANDED), fractional-MV
  oracle / chroma-contract / tx coverage (a3c LANDED), header + multi SPS + 2-frame
  TU assembly (a4a LANDED), inter emission walk + 2-frame decode gate (a4b
  LANDED), 2x2 32x32 neighbor contexts + inter tx-type (a4c),
  close (a5). See
  [todo](todo.md) USER DIRECTION (2026-12-17) and
  [M1 a4 design](m1_a4_design_2026-12-17.md).

These fixtures and milestones establish the behavior they exercise. They do
not establish full SVT-AV1 encoder behavior, production readiness, or
conformance for every possible input.

## Implemented areas

The current stack includes shared types and pixel planes, a CUDA driver/NVRTC
runtime, transforms and quantization, intra prediction, motion primitives,
adaptive-MV-prediction candidates, the motion-search surface including the
OBMC / full-pixel / intrabc-hash drivers and the mi-grid utilities, the
warped-motion/RANSAC surfaces, inter-prediction compound/dist-weighted/
scaled prediction, frame composition (project RD-lite mode decision; chroma
SAD), entropy coding, structural bitstream assembly (keyframe structural TUs
only), content analysis, post-filter kernels, resize and convolution kernels,
palette and segmentation utilities, general utilities, rate-control tables
and arithmetic, the coding-loop helpers, the inter symbol and frame-header
writer surfaces, the packetizer helpers, the picture-management
layout/thread/resource-coordination primitives, the temporal-filtering
drivers, the mode-config, mode-decision and rd_cost tx-size surfaces of the
RDO layer, and the `l19_encoder` wiring seam (three wall-backend adapters;
not yet wired to an encode path).

The detailed layer-by-layer inventory and boundaries are in
[the layer stack](layers.md). Emission order is in [emission walks](emission.md),
the bitstream path in [bitstream](bitstream.md), and the 4:2:0 implementation
in [color and chroma](color.md).

## Important scope boundaries

- CuSV1 is not a production-ready encoder. There is **no end-to-end encoder
  path**: no top-level driver takes frames and emits a stream; l6 emit loops
  write keyframe tile payloads only; l8 assembles keyframe structural TUs
  only (fixed `still_picture=1`, square power-of-two dims <= 64, hardcoded
  base_q_idx 0/100, one tile); l7 inter symbols and non-key header branches
  exist but are only called from tests. No CLI, y4m reader, IVF writer or C
  ABI exists.
- Inter/motion compensation is not wired end-to-end, the partition tree is a
  fixed uniform grid, rate control is not integrated into decisions, in-loop
  filters are landed host-side but not applied (enable bits off), and
  multi-frame/reference management is absent.
- The mode-decision policy is project-defined (luma RD-lite; chroma SAD;
  CFL excluded), not SVT's full RD. The 2026-12-17 direction adopts SVT's
  full-RD decision loop as the RD-parity target and accepts the golden/
  artifact re-baseline at that phase; it is not wired yet.
- Full-parity (every mode, tool and setting, bit-exact) is not achieved.
  Per-area coverage ceilings, the itemized gap (12,235 portable parity-required
  lines still unported) and the pass-4 reset are recorded in
  [coverage rebaseline](coverage_rebaseline_2026-12-17.md),
  [gap itemization](gap_itemization_2026-12-17.md) and
  [coverage reset 2](coverage_reset2_2026-12-17.md).
- The current GPU frame path makes decisions and gathers edges on the host and
  performs per-block GPU work synchronously; `l2_gpurt` still creates its own
  `CUcontext` and synchronizes per launch, so FFmpeg context adoption does
  not exist. See [development and tools](development.md) for benchmark
  details.
- The [FFmpeg integration blueprint](ffmpeg_integration.md) is a target for
  after production readiness: the six-checkpoint Definition of Done in
  [todo](todo.md) section 8 is not met (none of the six is satisfied).
