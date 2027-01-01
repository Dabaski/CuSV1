# Documentation guide

Plain-language map of everything in `docs/`, plus the root `README.md` and
`AGENTS.md`. Every file gets a one-line description and a "read it if..."
pointer. Nothing here is required reading except the first two files.

## Start here

1. [README.md](../README.md) (repository root) - what CuSV1 is, why it exists,
   where it stands, and how to build it.
2. [project_status.md](project_status.md) - the status page: verified
   milestones, scope boundaries, and the current measured numbers. Read its
   "At a glance" section first.

## Suggested reading paths

- **"What is this project?"** -> the README, then
  [project_status.md](project_status.md) ("At a glance").
- **"I want to build and test it."** -> [development.md](development.md).
- **"I want to find where the encoder is slow."** ->
  [benchmark_tool.md](benchmark_tool.md).
- **"I want to understand how it works."** -> [layers.md](layers.md) (module
  by module), then [bitstream.md](bitstream.md), [emission.md](emission.md)
  and [color.md](color.md) for the bitstream side.
- **"I want to see proof it works."** -> [decode_conformance.md](decode_conformance.md)
  and the [conformance matrix](conformance_matrix_2026-12-18.md).
- **"I want to help, or see what is next."** -> [todo.md](todo.md) (task
  register), [production_program_2026-12-17.md](production_program_2026-12-17.md)
  (the current plan), and [provenance.md](provenance.md) (where every ported
  function came from).

## Every doc, one line each

### Status and plans

| File | What it is |
|---|---|
| [project_status.md](project_status.md) | The status page: verified milestones, implemented areas, scope boundaries, current numbers. |
| [dod_tally_2026-12-27.md](dod_tally_2026-12-27.md) | Fresh six-checkpoint Definition-of-Done and FFmpeg work-item tally with measured evidence and explicit remaining gaps. |
| [named_deviation_ledger_2026-12-27.md](named_deviation_ledger_2026-12-27.md) | Read-only inventory of the 28 explicit uppercase NAMED DEVIATION markers plus known resolved deviations; remaining inventory owner-ratified or retired on 2026-12-29, Checkpoint 4 MET. |
| [gpu_first_wave_plan_2026-12-27.md](gpu_first_wave_plan_2026-12-27.md) | Proposed GPU first-wave kernel-selection, dependency, correctness, and benchmark-criteria plan; no implementation authorized yet beyond investigation. |
| [gpu_wave2_profile_design_2026-12-27.md](gpu_wave2_profile_design_2026-12-27.md) | C2 profiling data and architecture candidates from the clean GPU/host bench baseline; owner accepted C1 gap, no larger rewrite yet authorized. |
| [production_program_2026-12-17.md](production_program_2026-12-17.md) | The current plan: a full-parity, bit-exact, production-ready encoder; the phase plan and the FFmpeg gate. |
| [todo.md](todo.md) | The roadmap and task register: every planned, in-progress and done slice. Very large; search it. |
| [gap_itemization_2026-12-17.md](gap_itemization_2026-12-17.md) | Itemizes every uncovered reference line: why it is uncovered (wall, parked, or still to port). |
| [p4_p5_p6_design_2026-12-17.md](p4_p5_p6_design_2026-12-17.md) | Design and ordered slice register for P4 (stream surface/CLI), P5 (in-loop filters) and P6 (the FFmpeg gate). |
| [ffmpeg_integration.md](ffmpeg_integration.md) | Blueprint for importing CuSV1 as a native FFmpeg encoder; gated on production readiness. |
| [ffmpeg_phase0_toolchain_license.md](ffmpeg_phase0_toolchain_license.md) | Phase 0 record: FFmpeg 7.1 premade LGPL CUDA-12.2-API build (2026-12-26), earlier n6.1/MSVC pin, CUDA 12.2/NVRTC reachability, LGPL + AOMedia patent license gate. |
| [obs_custom_ffmpeg.md](obs_custom_ffmpeg.md) | OBS 32.1.2 delivery plan and custom FFmpeg 7.1.4 guide: Windows 10/11 x64, shared-DLL build, deployment, validation phases, AV1 streaming path. Windows 7 and OBS 27.x are out of scope. |
| [ci_github_actions_2026-12-27.md](ci_github_actions_2026-12-27.md) | CI audit record: CPU-only Windows workflow, no-driver gpurt behavior, explicit GPU skips, and actual GitHub Actions run `52136694814` success. |
| [fate_validation_matrix_2026-12-27.md](fate_validation_matrix_2026-12-27.md) | Proposed official FATE sample regression matrix for native `av1_gpu`; separate from AV1 specification conformance, with provenance/hashes and feasibility smoke results. |
| [ffmpeg_benchmarks_2026-12-27.md](ffmpeg_benchmarks_2026-12-27.md) | `-benchmark` fps/runtime measurements for the native FFmpeg `av1_gpu` adapter on complete multi-frame FATE clips. |
| [ffmpeg_b5_b6_2026-12-29.md](ffmpeg_b5_b6_2026-12-29.md) | B5/B6 closure evidence: full FATE run and no-GPU-CI finding, ptxas -v resource report for all 16 kernel sources, and 33 real-clip FFmpeg benchmark rows. |
| [checkpoint1_evidence_2026-12-29.md](checkpoint1_evidence_2026-12-29.md) | Consolidated Checkpoint 1 evidence summary for 8-bit and 10-bit keyframes, lossless/lossy, multi-tile, multi-frame, generalized low-delay P, the in-loop filters, 8-bit 4:4:4 keyframes, 10-bit 4:4:4 lossless/lossy keyframes and 8/10-bit 4:2:2 lossless/lossy keyframes with the full in-loop filter chain (deblock/CDEF/restoration) on 64-multiple and partial-edge keyframes, single-tile and multi-tile, including partial-edge 4:2:2 (lossless and lossy with TX_8X16 chroma) and 8x8 partial-edge leaves for every multiple-of-8 dimension (lossless WHT and lossy TX_8X8/TX_4X8 with the full filter chain), 8-bit and 10-bit lossless/lossy low-delay P for 4:4:4/4:2:2 (zero-MV LAST; WHT4x4 or TX_64X64/TX_32X32 residual), 12-bit 4:2:0/4:4:4/4:2:2/monochrome keyframes and low-delay P (lossless/lossy, deblock, CDEF and restoration wired; 4:2:0/mono P decisions are evaluated on the real high-bit-depth planes by the candidate re-rank (lossy qindex > 0 scored on HBD reconstruction distortion and coefficient bits; lossless scores real-plane WHT coefficient bits with exact recon) while the candidate set/ME and trace-producing full-RD stage remain 8-bit), the searched 4:4:4/4:2:2 low-delay P leaf (zero-MV leaf replaced; 8-bit decision on luma + a 4:2:0 chroma proxy and HBD 8-bit-downshifted proxy candidate set, each followed by a real-plane re-rank - lossless scores exact recon (SSE 0) and real-plane 4x4 WHT coefficient bits, lossy scores per-TX_32X32-TU reconstruction/coefficient bits (8-bit or HBD with HBD prediction for 10/12-bit); real-format prediction/symbols/residual at the winning MV), plus the bounded size-matrix proof (16,200 decoder-verified cases across all 12 format/depth combinations: filtered keyframes, multi-tile, 8-frame P, shapes 8..256 for keyframes, the part-3 searched low-delay P surface up to 384x384 with qp 50/100/180, gop 3/4/8, multi-tile 2x2/3x2/4x4 and checker/noise content patterns, and the part-4 exhaustive low-delay P shape grid 64..384, single-filter P chains, qp 20/220 extremes and 16-frame P); 8-bit low-delay P CDEF now excludes skipped 64x64 blocks from the encoder's CDEF list and uses the reference inter strength pick for P frames; the HBD low-delay P 4:2:0/mono re-rank now decides skip on the HBD planes and the HBD inter leaf emits skip=1 blocks, with the 10-bit deblock/CDEF skip grids following the signalled skip; slice 2 adds the HBD TX-depth 0/1 decision (TX_64X64 vs four TX_32X32 luma TUs) and depth-1 HBD leaf emission, with the 10-bit deblock mi-grid carrying the signalled txDepth; slice 3 aligns the lossy HBD re-rank rate to svt_aom_full_cost (fastLuma/fastChroma, coefficient bits, TX-size symbol bits, skipFacBits, strict-< skip, no-coeff arm); slice 4 extends the HBD skip decision (skipSearch + skip-aware zero-MV chroma HBD leaf emission) to the HBD 4:4:4/4:2:2 low-delay P leaf; slice 5 aligns the 8-bit 4:4:4/4:2:2 re-rank rate to svt_aom_full_cost and adds the skip decision plus skip-aware 8-bit zero-MV chroma leaf emission; slice 6 adds the HBD TX-depth 0/1 decision (TX_64X64 vs four TX_32X32 luma TUs) and depth-1 emission to the HBD 4:4:4/4:2:2 low-delay P leaf; slice 7 mirrors the TX-depth 0/1 search and depth-1 luma emission on the 8-bit 4:4:4/4:2:2 low-delay P leaf; slice 8 adds the lossless qindex == 0 skip decision (fullCost fastChromaRate and skip-factor bits, zero-coefficient blocks emitted as skip=1 with no WHT coefficients) to the low-delay P leaves; slice 9 (P4-12g) removes the high-bit-depth CBR refusal and wires one-pass CBR for 10/12-bit keyframes, all-intra multi-frame and low-delay P (HBD low-delay P keeps the fixed-qp proxy lambda, so the CBR stream equals the fixed-qp stream at the picked qindex); slice 10 (P4-12h) replaces the stateless per-frame CBR picks on low-delay P with a carried session that folds each frame's actual coded bits into the buffer level, restores the CRF refusal label to P4-12e and corrects the CLI help text; slice 11 (P4-12i) exposes the reference CBR tuning knobs (undershoot/overshoot percent, max intra/inter bitrate percent) through the C ABI and CLI; slice 12 (P4-12j) wires the reference ENC_MR frame-level CORNERS global motion into the 8-bit 4:2:0/mono low-delay P multi-tile path on the 128x128/256x256 grids (GLOBALMV injection, wm carrier, header GM delta against the reference picture's model); slice 13 (P4-12k) fixes it forward: TRANSLATION models only on the verified 2x2/4x4/4x2/2x1 tile grids (128x128, 256x256, 256x128, 128x64), with ROTZOOM/AFFINE and other grids kept identity; slice 14 (P4-12l) makes the restoration pass-2 low-delay P re-decision use the same frame-level GM preset as pass 1, slice 15 (P4-12m) enables frame-level TRANSLATION GM for the 8-bit 4:4:4/4:2:2 low-delay P searched leaf on the verified tile grids and fills the encoder ref-MV stack's empty slots with the global MV (gridAmvp), slice 16 (P4-12n) adds frame-level TRANSLATION GM to HBD (10/12-bit) low-delay P on the verified grids for 4:2:0/mono and 4:4:4/4:2:2, slice 17 (P4-12o) removes the tile-grid restriction for TRANSLATION GM across all 8-bit and HBD low-delay P leaves (non-power-of-two 3x2/2x4/1x2/5x3/6x4 grids verified with both decoders), slice 18 (P4-12p) accepts frame-level ROTZOOM GM on the 8-bit 4:2:0/mono low-delay P multi-tile path through the tile's 128-px padded reference window (rotated 2x2/3x2/2x4/4x4/2x1 grids, mono, textured chroma and restoration verified with both decoders), slice 19 (P4-12q) extends frame-level ROTZOOM GM to the 8-bit 4:4:4/4:2:2 low-delay P leaf (rotated 2x2/3x2/2x4 grids and restoration verified with both decoders; streams about 4x smaller than identity GM), slice 20 (P4-12r) extends frame-level ROTZOOM GM to the 10/12-bit low-delay P leaf on 4:2:0, mono, 4:4:4 and 4:2:2 through a native 16-bit windowed warp (10-bit and 12-bit rotated frames, restoration and 3x2/2x4 grids verified with both decoders), and slice 21 (P4-12s) makes ROTZOOM leaves decide skip and luma TX depth on the real planes through the windowed warp (8-bit 4:4:4/4:2:2 and HBD 4:2:0/4:4:4/4:2:2; rotated streams verified with both decoders), the full high-bit-depth restoration search for 10/12-bit, and the remaining gaps (full HBD full-RD decision for 4:2:0/mono low-delay P, full-resolution 4:4:4/4:2:2 decision geometry - the re-rank candidate set still comes from the 4:2:0-proxy decision, exhaustive proof beyond the bounded matrices), slice 22 (P4-12u) wires switchable interpolation filter search (IFS_MDS0) on the 8-bit 4:2:0/mono low-delay P multi-tile leaf, slice 23 (P4-12v) extends it to the real 8-bit 4:4:4/4:2:2 low-delay P leaf, and slice 24 (P4-12w) extends it to the HBD (10/12-bit) low-delay P leaf for 4:2:0/mono and 4:4:4/4:2:2 (pass-1 and restoration pass-2; P-frame header SWITCHABLE and per-block filter symbol; ROTZOOM frames and the legacy 64x64 plain path keep EIGHTTAP_REGULAR), and slice 25 (P3-6d) wires the multi-type TXT search (DCT_DCT/IDTX per TX_32X32 TU under reduced_tx_set = 1) into the 8-bit 4:2:0/mono low-delay P leaf on pass-1 and restoration pass-2 (TX_64X64, keyframes/intra, 4:4:4/4:2:2, HBD and the legacy 64x64 path keep DCT_DCT only), and slice 26 (P3-6e) extends the multi-type TXT search to the 8-bit 4:4:4/4:2:2 low-delay P leaf in its real-plane re-rank (DCT_DCT/IDTX per depth-1 luma TX_32X32 TU; per-TU types carried to the emitter; inter chroma follows the luma TU at its origin; restoration pass-2 emits the same types), and slice 27 (P3-6f) extends the multi-type TXT search to the HBD (10/12-bit) 4:2:0/mono low-delay P leaf in its HBD real-plane re-rank (DCT_DCT/IDTX per depth-1 luma TX_32X32 TU; per-TU types carried to encodeHbd10InterLeaf; the single 4:2:0 chroma TU follows luma TU0; restoration pass-2 emits the same types; HBD 4:4:4/4:2:2 stays DCT_DCT only), and slice 28 (P3-6g) extends the multi-type TXT search to the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P leaf in its HBD real-plane re-rank (DCT_DCT/IDTX per depth-1 luma TX_32X32 TU; per-TU types carried to encodeFrameInterZeroMvChromaHbd10Q; inter chroma follows the luma TU at its origin: 4:4:4 1:1, 4:2:2 chroma (0,32) -> luma TU2; restoration pass-2 emits the same types), and slice 29 (P3-7a) adds intra multi-type TXT on the 8-bit keyframe 16x16/8x8 lossy luma leaves (DTT4_IDTX: DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST or IDTX per luma TU under allintra ENC_MR txt_level 2 with reconstruction-SSE RD and the keyframe full lambda; single-tile and multi-tile, all-intra; chosen type emitted and reconstructed; keyframe 64x64 leaves, HBD keyframe leaves, keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 30 (P3-7b) extends intra multi-type TXT to the HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves (DTT4_IDTX: DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST or IDTX per luma TU under allintra ENC_MR txt_level 2 on the HBD chain: highbdFwdTxfmHb/quantizeFpHb/invTxfm2dAddHb, HBD recon SSE << 4, HBD full lambda full_lambda_md[1]; single-tile and multi-tile, all-intra; chosen type emitted and reconstructed; keyframe 64x64 leaves (HBD included), keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 31 (P3-8a) adds intra luma mode search on the 8-bit keyframe 8x8 lossy leaves (13 modes + 7 angle deltas for directional modes, neighbour-mode contexts, TXT with the candidate luma mode, mode/angle/filter-intra/coefficient RD cost with reconstruction SSE << 4 and the keyframe lambda; mode/angle emitted and reconstructed; only geometries with 8x8 leaves change; keyframe 16x16/64x64 leaves and HBD keyframe leaves stay DC_PRED; keyframe 64x64 leaves, keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 32 (P3-8b) adds intra luma mode search on the 8-bit keyframe 16x16 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability shared with the 8x8 leaves, neighbour-mode contexts, TXT with the candidate luma mode, mode/angle/filter-intra/coefficient RD cost with reconstruction SSE << 4 and the keyframe lambda; mode/angle emitted and reconstructed; the two 16x16-leaf keyframe artifacts 176x144 and 1280x720 re-baselined; keyframe 64x64 leaves and HBD keyframe leaves stay DC_PRED; keyframe 64x64 leaves, keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 33 (P3-8c) extends intra luma mode search to the HBD (10/12-bit) keyframe 8x8 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability, HBD predictor, mode-aware HBD TXT search with the candidate luma mode, mode/angle/filter-intra/coefficient RD cost with reconstruction SSE << 4 and the HBD keyframe full lambda; mode/angle emitted and reconstructed via invTxfm2dAddHb; no committed artifact has HBD 8x8 leaves; HBD 16x16 leaves and keyframe 64x64 leaves stay DC_PRED; keyframe 64x64 leaves, keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 34 (P3-8d) extends intra luma mode search to the HBD (10/12-bit) keyframe 16x16 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability, HBD predictor, mode-aware HBD TXT search with the candidate luma mode, mode/angle/filter-intra/coefficient RD cost with reconstruction SSE << 4 and the HBD keyframe full lambda, filter_intra_cdfs[BLOCK_16X16]; mode/angle emitted and reconstructed via invTxfm2dAddHb TX_16X16; no committed artifact has HBD 16x16 leaves; keyframe 64x64 leaves stay DC_PRED; keyframe 64x64 leaves, keyframe chroma and legacy 64x64 stay DCT_DCT only), and slice 35 (P3-8e) extends intra luma mode search to the HBD (10/12-bit) keyframe 64x64 lossy leaves (13 modes + 7 angle deltas for directional modes; HBD predictor with above-right only when not on the tile's top row and no bottom-left; single TX_64X64 DCT_DCT, no TXT search/tx-type symbol/filter-intra; rate = mode + angle-delta + txbEstimateCoeffBits coefficient bits; RDCOST with the HBD keyframe full lambda over reconstruction SSE << 4; mode/angle emitted and reconstructed via invTxfm2dAddHb64x64; the single committed HBD artifact re-baselined 2,973 -> 2,898 B; 8-bit keyframe 64x64 leaves stay DC_PRED; keyframe 64x64 leaves stay DCT_DCT only). |
| [cuport_design_2026-12-22.md](cuport_design_2026-12-22.md) | Design for CuPort, the automated source-to-source porting generator for CuSV1; see the expansion record for what exists now. |
| [cuport_m1_2026-12-22.md](cuport_m1_2026-12-22.md) | M1 record: the CuPort reference-function inventory + classification engine as implemented. |
| [cuport_expansion_2026-12-25.md](cuport_expansion_2026-12-25.md) | Record: M4 CUDA candidates, M5 hybrid candidates, M6 ledger audit, parity pipeline (working-tree slice, not committed). |
| [multi_arch_gpu_upgrade_2026-12-27.md](multi_arch_gpu_upgrade_2026-12-27.md) | Upgrade design to let Volta, Turing and Ampere GPUs run the CUDA kernels natively: runtime architecture detection, per-architecture NVRTC targets, compile matrix, validation plan. |

### How the encoder works (deep technical)

| File | What it is |
|---|---|
| [layers.md](layers.md) | The full layer stack, module by module (l0 through l20), the frame encode flow, and the test suite map. The big reference. |
| [bitstream.md](bitstream.md) | How a frame's decisions become AV1 bytes: the range coder, symbol surfaces, and the OBU container. |
| [emission.md](emission.md) | How each geometry becomes a decodable tile: the symbol walk order for each artifact family. |
| [color.md](color.md) | How 4:2:0 color/chroma prediction, transforms, entropy and containers fit together. |

### Evidence and verification

| File | What it is |
|---|---|
| [decode_conformance.md](decode_conformance.md) | Per-artifact decoder results and the investigation record: what is proven, what is open. |
| [conformance_matrix_2026-12-18.md](conformance_matrix_2026-12-18.md) | The latest automated conformance run (generated by `tools/conformance_matrix.ps1`; do not hand-edit). |
| [decoder_evidence_2026-12-27.md](decoder_evidence_2026-12-27.md) | Standalone `aomdec` and `dav1d` 1.5.3 evidence: matrix PASS 72/FAIL 0/SKIP 0 with aomdec present; dav1d 37/37 OBU artifacts byte-identical to FFmpeg libdav1d. |
| [svt_tests.md](svt_tests.md) | Inventory of SVT-AV1's own tests, what data they use, and the plan for reusing that data here. |
| [provenance.md](provenance.md) | Function-by-function table: where each ported function came from in the reference. The largest doc. |
| [cs5c_deltas.md](cs5c_deltas.md) | Audit table of every place the quantizer/entropy port differs in semantics from SVT. |

### Building and testing

| File | What it is |
|---|---|
| [development.md](development.md) | Environment, build/test commands, decoder verification, benchmarks, third-party components. |
| [benchmark_tool.md](benchmark_tool.md) | The configuration-matrix benchmark tool (av1_bench_matrix): what it sweeps, how to run it, and how to read its report. |
| [parity_gap_tool.md](parity_gap_tool.md) | The function-level parity-gap locator (tools/parity_gap.ps1): what it measures, how to run it, and its limits. |
| [../tools/golden_gen/README.md](../tools/golden_gen/README.md) | The golden-gate generator's own readme (the 442-line primitive gate). |

### History, reviews and audits (point-in-time records)

These files are dated records of what was true at a moment in time. They are
not updated later; read them for provenance, not current state.

| File | What it is |
|---|---|
| [external_review_2026-11-15.md](external_review_2026-11-15.md) | An external review of the coverage campaign and what it found. |
| [remediation_2026-11-15.md](remediation_2026-11-15.md) | The project's response to that review. |
| [pre_70_gate_2026-11-15.md](pre_70_gate_2026-11-15.md) | Evidence gate: test-quality fixes must land before the 70% milestone. |
| [campaign_100_decomposition.md](campaign_100_decomposition.md) | Ordered slice list for the historical "portable-C coverage to 100%" campaign. |
| [campaign_handoff_2026-12-09.md](campaign_handoff_2026-12-09.md) | Handoff notes for that campaign (paused 2026-12-09). |
| [repo_state_2026-12-24.md](repo_state_2026-12-24.md) | Point-in-time record of the uncommitted working-tree state captured before the periodic push. |
| [repo_state_2026-12-25.md](repo_state_2026-12-25.md) | Point-in-time record of the uncommitted working-tree state captured at the 2026-12-25 periodic push (push eventually succeeded after the sandbox was raised). |
| [repo_state_2026-12-26.md](repo_state_2026-12-26.md) | Point-in-time record of the uncommitted working-tree state captured at the 2026-12-26 periodic push (heavily dirty tree; push of committed work succeeded). |
| [repo_state_2026-12-27.md](repo_state_2026-12-27.md) | Point-in-time record of the uncommitted working-tree state captured at the 2026-12-27 periodic push (branch up to date with origin; heavily dirty tree). |
| [coverage_rebaseline_2026-12-17.md](coverage_rebaseline_2026-12-17.md) | Coverage re-measurement after the A2 pass-3 reset and gap classification. |
| [coverage_reset2_2026-12-17.md](coverage_reset2_2026-12-17.md) | The A5/A7 over-credit correction that moved coverage from 75.4% to 74.4%. |
| [p2_close_2026-12-17.md](p2_close_2026-12-17.md) | Close record for the P2/M2 searched-motion-estimation phase. |
| [p2_m2_searched_me_design_2026-12-17.md](p2_m2_searched_me_design_2026-12-17.md) | Design record for searched motion estimation (P2/M2). |
| [p3_full_rd_design_2026-12-17.md](p3_full_rd_design_2026-12-17.md) | Design and slice register for the P3 full rate-distortion phase. |
| [m1_a3c_design_2026-12-17.md](m1_a3c_design_2026-12-17.md) | Design record for the M1 a3c slice (chroma contract + fractional-MV oracle). |
| [m1_a4_design_2026-12-17.md](m1_a4_design_2026-12-17.md) | Design record for M1 a4 (forced inter frame -> decoder-verified 2-frame stream). |
| [m1_a4c_design_2026-12-17.md](m1_a4c_design_2026-12-17.md) | Design record for M1 a4c (2x2 inter walk + neighbor contexts + inter tx-type). |

### Not in `docs/` but worth knowing

| File | What it is |
|---|---|
| [../AGENTS.md](../AGENTS.md) | The project's working agreement: the TDD rules, citation rules, bench rules, and the full measured history. Written for contributors and coding agents, not for casual reading. |
| [../AUTOSWARM.md](../AUTOSWARM.md) | The harness-side swarm coordination notes (session exchange record; not a project doc). |
| [../HM1_WORKLOG.md](../HM1_WORKLOG.md) | A point-in-time worklog record (2026-11-05 era; dated, do not treat as current). |
