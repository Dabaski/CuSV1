# Project status

## At a glance

CuSV1 is an experimental, correctness-first port of selected SVT-AV1 encoder
building blocks to CUDA 12.2 for NVIDIA Pascal (`sm_61`). Host reference
implementations are ported from the pinned SVT-AV1 snapshot in
`third_party/SVT-AV1/` (upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15); CUDA kernels are
JIT-compiled with NVRTC.

**Portable-C coverage: 75.6%**, re-measured 2026-12-09 by
`powershell -File tools\coverage.ps1` (113,328 of 149,812 non-blank
reference lines). Both-denominator disclosure per the Phase-2 ruler rule:
against the original 157,718-line reference surface the same covered total
reads 71.9%; the denominators differ by the four generated `*_rtcd.*`
dispatch files (7,906 lines) the tool always declared excluded - the
2026-12-09 ruler aligned its arithmetic with that declaration (a ruler
change, not new coverage). This is a source-coverage progress measure, not
an overall completion or production-readiness claim. The denominator,
exclusions, per-area judgements, and paired conformance measure are
documented by the coverage instrument and `AGENTS.md`. The number is
reported with two second numbers: **WIRED SHARE 45.1%** (51,150 covered
lines sit in areas wired into the emission) and **INDEPENDENCE 19 of 114
test files** with a golden/committed oracle (mutation-audited 114/114;
estimated line-share independence 52.5% as of the 2026-11-15 remediation).
The coverage campaign (waves W19-W28 toward the classified-surface
ceiling) completed Phase 1 on 2026-12-09; wave W29/A2 landed all seven
slices (its reference region fully ported). On 2026-12-10 the user ratified
the struct-free walls as non-portable and the bounded A2 re-audit confirmed
A2 portable parity - under that ratified definition the campaign's parity
goal stands achieved, with one bounded ledger-reset act (the A2 pass-3
charge) deferred pending three bookkeeping rulings. It is planned
in
[campaign decomposition](campaign_100_decomposition.md), registered in
[todo](todo.md), and handed off in
[campaign handoff](campaign_handoff_2026-12-09.md). The 2026-11-15
external review and the remediation are recorded in
[external review](external_review_2026-11-15.md) and
[remediation](remediation_2026-11-15.md).

## Verified milestones

- The project has 19 CTest targets. The full Release suite last measured
  19/19 passing on 2026-12-10 (383.05 s, re-verified at the current tree
  per the user-direction record; the last code commit d419801 recorded
  385.26 s and the post-Phase-1 sync on f0fd303 recorded 397.83 s).
- The golden primitive gate last measured 427/427 lines with a zero diff on
  2026-12-10 (885,347 B; the RE7 tx-type regen, re-verified at the current
  tree; unchanged by the conformance-free coverage waves - no artifact or
  gate-input churn across them).
- Nine committed structural AV1 artifacts cover five grayscale geometries and
  four 4:2:0 color geometries. Their decoder acceptance and reconstruction
  comparisons are recorded per artifact and plane in
  [decoder conformance](decode_conformance.md).
- The host and GPU frame paths are verified against each other at the five
  square geometries for the configurations recorded in the layer and
  conformance docs.

These fixtures establish the behavior they exercise. They do not establish
full SVT-AV1 encoder behavior or conformance for every possible input.

## Implemented areas

The current stack includes shared types and pixel planes, a CUDA driver/NVRTC
runtime, transforms and quantization, intra prediction, motion primitives,
adaptive-MV-prediction candidates, the motion-search surface including the
OBMC / full-pixel / intrabc-hash drivers and the mi-grid utilities, the
warped-motion/RANSAC surfaces, inter-prediction compound/dist-weighted/
scaled prediction, frame composition, entropy coding, structural bitstream
assembly, content analysis, post-filter kernels, resize and convolution
kernels, palette and segmentation utilities, general utilities, rate-control
tables and arithmetic, the coding-loop helpers, the inter symbol and
frame-header writer surfaces, the packetizer helpers, the picture-management
layout/thread/resource-coordination primitives, the temporal-filtering
drivers, and the mode-config, mode-decision and rd_cost tx-size surfaces of
the RDO layer.

The detailed layer-by-layer inventory and boundaries are in
[the layer stack](layers.md). Emission order is in [emission walks](emission.md),
the bitstream path in [bitstream](bitstream.md), and the 4:2:0 implementation
in [color and chroma](color.md).

## Important scope boundaries

- CuSV1 is not a production-ready encoder. Full inter prediction and motion
  compensation, broader partition decisions, rate control integration,
  multi-frame sequencing, and a stable public encoder API remain incomplete.
- Many analysis, filtering, and utility ports are host-only and are not yet
  connected to frame encoding. In-loop filter enable bits remain disabled.
- The frame mode-decision policy is project-defined; the port does not claim
  end-to-end equivalence with SVT-AV1's encoder decisions.
- The current GPU frame path makes decisions and gathers edges on the host and
  performs per-block GPU work synchronously. See [development and tools](development.md)
  for benchmark details.

The [FFmpeg integration blueprint](ffmpeg_integration.md) describes a future
integration target and assumes the encoder core is completed separately.
