# Production program: full-parity, bit-exact encoder (started 2026-12-17)

Direction: the user directed on 2026-12-17: "Do what you need to do to get us
full-parity bit-exact encoder ready ... If 75% is wrong it needs to be updated
as well as the todo list. FFMPEG is a priority but we cannot get there if we
cannot be production ready."

This file is the durable program: goal, truthful baseline, phase plan, gates,
and the immediate slice queue. It supersedes the 2026-12-10 "GOAL ACHIEVED
under interpretation (a)" framing as a completion claim (that was the coverage
campaign at its ratified wall ceiling, not a working encoder). The live
slice register remains `docs/todo.md`; the architecture boundary remains
`AGENTS.md`; the FFmpeg target remains `docs/ffmpeg_integration.md`.

## 1. Goal and definition of done

Goal: a full-parity, bit-exact, production-ready AV1 encoder.

- Full parity: every mode, tool and setting of the pinned vendored SVT-AV1
  reference, bit-exact where the reference defines the output (decisions and
  bitstream).
- Production-ready: the six-checkpoint Definition of Done in `docs/todo.md`
  section 8 is met (keyframes complete incl. multi-frame and CLI, conformance
  matrix, honest end-to-end performance, suite/GATE green with no unresolved
  deviation, robustness, packaging/CI), plus the full-parity conformance matrix
  of section 4 below.
- FFmpeg: the `docs/ffmpeg_integration.md` blueprint (C ABI, `av1_gpuenc.c`,
  CUDA context adoption, validation, perf) starts only after production
  readiness. FFmpeg is the priority after that gate, not a substitute for it.

## 2. Truthful baseline at program start (measured 2026-12-17, HEAD b702e2e)

| Measure | Value | Meaning |
|---|---|---|
| Reference-line coverage | 75.4% = 112,913 / 149,812 (pre-ruler 71.6%) | wall-inclusive reference-line coverage at the ratified wall ceiling; NOT a completion measure |
| WIRED SHARE | 44.9% (50,735 / 112,913) | covered lines in areas wired into the emission |
| INDEPENDENCE | 19 / 114 test files | tests with a golden/committed oracle; 114/114 mutation-audited as of 2026-11-15 |
| Gap classification | 36,899 uncovered: 18,658 (50.6%) itemized wall/park story; 18,241 (49.4%) asserted not itemized | see `docs/coverage_rebaseline_2026-12-17.md` |
| ctest | 20/20 passed, 399.2 s | target #20 = l19_encoder |
| GATE | 885,347 B, 427 lines, diff 0 | `tools/golden_gen/expected_primitives.txt` |
| Decoder conformance | 9 `.obu` keyframe fixtures, content-1:1 | 5 grayscale geometries + 4 color 4:2:0, all q100, single frame, one tile |
| End-to-end encode path | ABSENT | no top-level driver is called by production; no CLI/y4m/IVF/C ABI; no frame emitted through the l19 seam |

What is actually built: the algorithm library (11 layers, ~144k production
lines) with per-layer tests and goldens; a single-frame intra keyframe
emission path (fixed square <= 64, uniform grid, project RD-lite decision
policy) that produces the nine decoder-verified fixtures; and the first four
M1 slices of the encoder seam (`src/l19_encoder`) which are not yet wired into
any encode path.

What is NOT built: a running encoder (no driver takes a frame and emits a
stream), full-RD mode decision, rate-control integration, inter/GOP
end-to-end, in-loop filter application, multi-frame/reference management,
partition search, the production CLI/ABI and packaging.

## 3. Phase plan

The phase order follows the approved sequence: forced-decision inter frame
(M1) -> searched ME -> RD decision parity, one artifact at a time, each
decoder-gated. Phases 4-6 interleave where they unblock the decode/stream
surface, because a 2-frame decode gate (M1-a4) needs the non-key header and
TU assembly from phase 4. FFmpeg is phase 7.

### P0 - Truthful baseline and plan (THIS ENTRY, 2026-12-17)

- A2 pass-3 reset: A2 0.9195 -> 0.80017 (2,783/3,478); TOTAL 113,328 ->
  112,913 = 75.4%; WIRED 44.9%; areas file 97,849 B sha 44E1E5CD9010CCD9.
- `docs/coverage_rebaseline_2026-12-17.md`: span arithmetic, rulings, gap
  classification, stale-prose list.
- `docs/todo.md` USER DIRECTION (2026-12-17) entry + top banner + A0 updates;
  README/project_status/AGENTS refreshed; M1 plan recorded.
- `docs/m1_a4_design_2026-12-17.md`: a4 slice decomposition.
Exit: docs agree with a fresh `coverage.ps1` run and the measured suite/GATE.

### P1 - M1: forced-decision inter frame (the spine proof)

Decisions are supplied, not searched. Prove the non-key path, inter
prediction/transform/quantize/recon through the real coding-loop driver and
the l19 wall adapters, inter entropy symbols, non-key frame header and TU
assembly produce a decoder-accepted `.obu` whose decoded content is 1:1
against our own recon.
Slices: M1-a1/a2a/a2b/a3 LANDED; M1-a3b LANDED d30b405 (driver integration +
predictor origin contract, luma MV=0, block at a non-zero origin through
performInterCodingLoop + the three real adapters); M1-a4a LANDED fb556f1
(88-bit inter header, multi-frame SPS with still_picture=0, and
assembleTwoFrameTUv3, against an independent generator gate; l7's previously
unexercised inter header branches matched byte-for-byte with no defect;
GATE 885,347 -> 886,881 B / 427 -> 430 lines, +1,534 B = the 3 new lines
only); M1-a3c (fractional-MV
non-identity oracle; chroma ref-plane/subsampling contract; TX_8X8+ quantize
coverage; mb-edge/frame-dim/superblock plumbing); M1-a4 (inter emission walk,
non-key header, TU assembly, 2-frame decode gate); M1-a5 (committed artifact +
conformance row).
Exit: keyframe + forced inter frame decode in ffmpeg/libdav1d; content 1:1
vs encoder recon per plane; fixture committed; suite/GATE green.

### P2 - M2: searched motion estimation and inter modes

Turn the forced decision into a searched one over the reference's inter tool
surface: full-pel and subpel ME, reference selection, inter modes
(NEARESTMV/NEARMV/ZEROMV/NEWMV/GLOBALMV and the rest as settings require),
OBMC, warped motion, compound and masked prediction, the matching inter
symbol surface and contexts, and reference frame selection.
Exit: decoder-verified inter frames with searched decisions; mode/setting
matrix recorded; artifacts committed; decisions traceable to the reference
primitives.

### P3 - M3: RD decision parity (the product re-scope, delegated 2026-12-17)

Replace the project's RD-lite/SAD decision policy with SVT's full-RD decision
loop (the l16_rdo library, already ported) and integrate rate control
(l15_rc: lambda, qindex/rate targeting, pass structure) into the decisions;
land the search surfaces the reference uses (partition search, angle-delta,
tx-type, adaptive scan, CFL, palette/screen-content as settings require).
This changes emission behavior and re-baselines the goldens and the nine
`.obu` artifacts; the re-baseline is part of this phase, not a regression.
Exit: decisions match the SVT reference for the enumerated settings (bit-exact
where the reference's decisions define the output); decoder-verified streams;
goldens/artifacts re-baselined and the GATE diff explained line by line.

### P4 - Keyframe completeness, multi-frame, stream surface

Parameterized SPS/frame header (still_picture=0, dims, qindex, lossless and
lossy cells, multi-tile, segmentation enabled path, delta-q, QMatrix,
superres, film grain, 10/12-bit), multi-SB/rectangular/NSQ walks, reference
frame management and refresh flags, multi-frame all-intra then GOP structure
(GF/ARF/BWD/overlay), IVF/OBU stream, CLI y4m -> .obu/.ivf, C ABI
(`av1_gpu_enc_create/send_frame/receive_packet/destroy`), settings matrix.
Exit: settings-matrix encode/decode verification in ffmpeg/libdav1d/aomdec
with per-plane content comparison; multi-frame streams; CLI works.

### P5 - In-loop filters

Deblocking, CDEF, loop restoration and film grain applied in the encode loop
with filter search and header enable bits (currently syntax is written as
zeros, enable bits off, filters not applied). Every filter surface gets a
real-decoder content gate (header + pixels).
Exit: decoder-verified filtered recon for each filter cell.

### P6 - Production readiness (the six-checkpoint DoD)

Performance measured end to end (batching/streams/memory pooling or the gap
formally accepted; CUDA context adoption in l2_gpurt), robustness/fuzz/ASan,
error handling, packaging/version/CI/license/docs, conformance matrix, and the
final suite/GATE/coverage truth pass. Exit: all six checkpoints in
`docs/todo.md` section 8 met, plus the full-parity matrix of P3/P4/P5.

### P7 - FFmpeg integration

Execute `docs/ffmpeg_integration.md` phases 0-6: env, in-repo CLI shim (can be
pulled earlier with P4), CUDA instance/stream reconciliation, `av1_gpuenc.c`,
build integration, pixel formats, validation harness, perf.

## 4. Gates and truthful progress reporting

- The coverage % is reference-line coverage, wall-inclusive, and is NOT the
  program progress bar. Report it with WIRED SHARE, INDEPENDENCE and the gap
  classification, or do not report it.
- The program progress bar is the phase/slice gates above plus the
  decoder-verified conformance matrix: each setting cell decoded by
  ffmpeg/libdav1d (and aomdec where available), per-plane content compared to
  the encoder recon; committed artifacts carry their own hash/size rows.
- Every slice: TDD RED evidence in the commit message, full suite + GATE green
  at commit, measured values only, named deviations, citation rule.
- Any change to the decision policy or the emission behavior names its
  artifact/golden re-baseline in the same commit/entry.

## 5. Immediate slice queue (next 5-10 slices)

1. M1-a3b: LANDED d30b405 - driver integration + predictor origin contract
   (l19 test drives `performInterCodingLoop` with the three real adapters;
   luma 16x16 at (16,16), MV=0, zero residual; RED 1019 assertions; GREEN =
   offset the adapter dst; a1 test updated to the frame-base contract; l19
   5/5 / 8901 assertions; ctest 20/20 @ 380.36 s; GATE diff 0).
2. M1-a3c (next): fractional-MV non-identity prediction through the driver against
   an independent eight-tap transcription; chroma ref U/V planes + ROUND_UV
   origin + subsampling in `InterPredictionArgs`/carrier; TX_8X8 (+ needed
   sizes) in the quantize adapter; mb-edge/frame-dim/superblock geometry.
3. M1-a4b: per `docs/m1_a4_design_2026-12-17.md` - inter emission walk (l7
   symbols + contexts; encodeFrameInterQ single 64x64), l19 2-frame driver,
   keyframe+inter 2-frame artifact, decode gate vs recon (a4a's header +
   multi SPS + TU assembly already landed in fb556f1). Then a4c (2x2 32x32
   neighbor contexts + inter tx-type).
4. M1-a5: close M1 (artifact + conformance row + register).
5. M2: searched ME/inter modes; then M3 RD decision parity (re-baseline).
6. P4 stream surface (multi-frame all-intra, CLI, C ABI, IVF) can be pulled
   forward once a2-frame stream exists; it is the bridge to the FFmpeg gate.

## 6. Risks and open items

- The 18,241-line asserted gap (A3/A4/A5/A7/A12) is not itemized; a wall-excluded
  parity number cannot be claimed until it is. This is bookkeeping, not a
  blocker for P1-P3, but it must be closed before any "parity achieved" claim.
- Full RD parity is the largest phase and will invalidate the current goldens
  and nine artifacts; the user delegated the RD replacement on 2026-12-17, so
  the campaign proceeds on that basis and re-baselines in P3.
- The l19 seam is new architecture; its adapter contracts (origin, chroma ref
  planes, tx sizes, geometry) are being corrected slice by slice. Do not build
  on a2b's TX_16X16-only or the a3 chroma origin as if final.
- The coverage tool has no wall-excluded denominator; add a walls ledger and a
  second metric line when the 18,241 gap is itemized.
- Historical session-only decisions: the M1 plan and the RD decision are now
  recorded here and in `docs/todo.md`; future gates must land in the repo first.
