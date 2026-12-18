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

## 2. Truthful baseline at program start (measured 2026-12-17; coverage after pass-4 reset)

| Measure | Value | Meaning |
|---|---|---|
| Reference-line coverage | 74.4% = 111,418 / 149,812 (pre-ruler 70.6%) | wall-inclusive reference-line coverage; NOT a completion measure (pass-4 A5/A7 reset; was 75.4%) |
| WIRED SHARE | 44.2% (49,240 / 111,418) | covered lines in areas wired into the emission |
| INDEPENDENCE | 19 / 114 test files | tests with a golden/committed oracle; 114/114 mutation-audited as of 2026-11-15 |
| Gap classification | 38,394 uncovered = 14,399 identified unported (2,164 wall + 12,235 portable, parity-required) + 5,337 accounting/header residual + 18,658 other itemized wall/park | see `docs/coverage_reset2_2026-12-17.md` and `docs/gap_itemization_2026-12-17.md` |
| ctest | 20/20 passed, 382.98 s | target #20 = l19_encoder; measured at 8ffa80f |
| GATE | 920,805 B, 442 lines, diff 0 | `tools/golden_gen/expected_primitives.txt`; +17,641 B / +7 lines from M1-a4c (a4b +16,283 B / +5, a4a +1,534 B / +3) |
| Decoder conformance | 21 `.obu` fixtures, content-1:1 | 9 single-frame q100 keyframes (5 grayscale + 4 color 4:2:0) + `structural_inter_64.obu` (198 B, single 64x64 forced inter) + `structural_inter_64_g32.obu` (167 B, 2x2 32x32 forced inter with contexts + tx-type) + `structural_inter_search64.obu` (201 B, P2-10b searched single 64x64 leaf, NEWMV subpel MV (4,-32), v4 headers) + `structural_inter_search64_g32.obu` (236 B, P2-11b searched 2x2 grid, neighbour contexts + DRL) + `structural_inter_search64_compound.obu` (218 B, P2-12b 3-frame multi-reference + compound, NEAREST_NEARESTMV AVERAGE LAST+BWDREF, v5 headers) + `structural_inter_search64_masked.obu` (219 B, P2-12d decoded group-1 masked compound, COMPOUND_DIFFWTD mask_type 0) + `structural_inter_search64_obmc.obu` (272 B, P2-13a decoded OBMC motion-mode 2-frame stream, v6 header is_motion_mode_switchable=1) + `structural_inter_search64_warped.obu` (301 B, P2-13b decoded WARPED stream, 89-bit/12-byte v6 header allow_warped_motion=1) + `structural_inter_search64_gm.obu` (1,630 B, P2-14a decoded GLOBALMV stream, GM LAST TRANSLATION header, 12,288 B hash-keyframe raw) + `structural_inter_search64_gm_rot.obu` (1,724 B, P2-14b decoded ROTZOOM GM + shear-quad GLOBALMV stream, 19-byte V6 GM header, 12,288 B raw) + `structural_inter_search64_ifs.obu` (234 B, P2-15a decoded IFS switchable filter stream, 11-byte switchable V6 header, 12,288 B raw) + `structural_inter_search64_interintra.obu` (333 B, P2-15b decoded inter-intra stream, TL 32x32 II mode DC non-wedge, 11-byte V6 header, 12,288 B raw); 6/6 or 9/9 planes each; all one tile; ffmpeg on PATH measured 8.0.1-full_build |
| End-to-end encode path | ABSENT | no top-level driver is called by production; no CLI/y4m/IVF/C ABI; no frame emitted through the l19 seam |

### 2.1 Genuine portable gaps (gap itemization, 2026-12-17)

`docs/gap_itemization_2026-12-17.md` itemized the formerly "asserted" 18,241
uncovered lines, refined by the pass-4 A5/A7 reset
(`docs/coverage_reset2_2026-12-17.md`): **14,399 are identified unported
surface** (2,164 non-portable wall + **12,235 portable, parity-required**; the
campaign had booked most of the 12,235 as "named parks"), 5,337 are
header/non-body accounting residual, and 18,658 are other itemized wall/park
story. The 12,235 portable gap is the real remaining port work; the P2 scope
audit errata (gap doc "ERRATA 2") measured the itemization to be a FLOOR:
effective unported A3 ~2,108, A4 >= 9,619, A5 1,637 -> a portable
parity-required floor of ~13,364 nb, and P2's own reference-port budget is
~3,700 nb (band 3,500-4,000) per `docs/p2_m2_searched_me_design_2026-12-17.md`.

1. **A4 full-RD decision / RDO / pc_tree - 8,595 nb.** product_coding_loop.c
   4,736 (tx_type_search, perform_dct_dct_tx, tx-partitioning, CFL, uv-mode
   search, pc_tree/partition 534, md_encode_block); mode_decision.c 1,022
   (product_full_mode_decision, intra_bc_search, single_motion_search,
   inter_intra_search, wm/obmc refinement); rd_cost.c 766; enc_mode_config.c
   1,130 (the three sig_deriv dispatches); md_config_process.c 492;
   md_rate_estimation.c 449 (update_stats/update_part_stats etc.).
   **Correction to the P3 assumption:** "the l16_rdo library is already
   ported" holds only for the rate tables / emission / config side - the
   full-RD search loop, pc_tree and tx/CFL searches are NOT in src (all
   grep-verified absent). P3 must budget the 8,595 nb, not just wiring.
2. **A3 searched-ME / inter / GM - 2,003 nb.** mcomp subpel 571, av1me OBMC
   subpel 232, ME drivers 159, global_me drivers 351, GM correspondence 145,
   enc_inter_prediction RD/dispatcher 286, hbd warps/hash/blend 259. P2 needs
   these directly; none is in src.
3. **A5 emission-driver / multi-frame / level - 1,637 nb.** the write_modes_b
   subtree 1,397 (block emission driver, token-chain drivers,
   ec_update_neighbors, restoration/CDEF symbols, vartx/selected-tx-size,
   intrabc DV, delta-q index, non-key luma mode; incl. av1_code_tx_size 30,
   code_tx_size 29, write_inter_segment_id 34, encode_intra_luma_mode_nonkey_av1
   11), CDF reset counters 108, level derivation 132. Needed by a4b (non-key intra blocks),
   P4 (multi-frame, intrabc, palette, multi-tile) and P5 (filter symbols);
   currently name-parked.
4. A7 (669 nb unported bodies, all wall/config-dead) and A12 (complete algorithm surface) have no
   in-area portable gap.

At program start (2026-12-17 morning): the algorithm library (11 layers,
~144k production lines) with per-layer tests and goldens; a single-frame
intra keyframe emission path (fixed square <= 64, uniform grid, project
RD-lite policy) producing the nine keyframe fixtures; and the first four M1
slices of the encoder seam, not yet wired into any encode path.

**Now (2026-12-17, after M1 close and P2-1..P2-4):** 11 decoder-verified
fixtures (nine keyframes + two forced-inter 2-frame streams: single 64x64
leaf and 2x2 32x32 leaves with neighbor contexts + inter tx-type), the M1
forced-decision spine closed (l19 `encodeForcedInterFrame`,
`encodeForcedInter2x2Frame`; l6 `encodeFrameInterQ`; l8 inter header +
2-frame TU assembly; l7 inter symbols + `inter_ext_tx_cdf`), and the first
four P2 searched-ME library slices (G4c/G4d `golden_p2search` oracle, mcomp
subpel helpers, both subpel trees bound into md_core, OBMC subpel tree).
Still NOT built: a running encode loop/CLI/ABI, full-RD mode decision,
rate-control integration, searched decisions wired into the emission
(P2-10..P2-15), in-loop filter application, multi-frame/GOP, partition
search, packaging.

## 3. Phase plan

The phase order follows the approved sequence: forced-decision inter frame
(M1) -> searched ME -> RD decision parity, one artifact at a time, each
decoder-gated. Phases 4-6 interleave where they unblock the decode/stream
surface, because a 2-frame decode gate (M1-a4) needs the non-key header and
TU assembly from phase 4. FFmpeg is phase 7.

### P0 - Truthful baseline and plan (THIS ENTRY, 2026-12-17)

- A2 pass-3 reset: A2 0.9195 -> 0.80017 (2,783/3,478); TOTAL 113,328 ->
  112,913 = 75.4%; WIRED 44.9%; areas file 97,849 B sha 44E1E5CD9010CCD9.
- Pass-4 A5/A7 reset (same day, after the gap itemization): A5 0.9239 ->
  0.77411 (7,816 -> 6,549), A7 0.6929 -> 0.53412 (995 -> 767); TOTAL
  111,418 = 74.4%; WIRED 44.2%; gap 38,394; areas file 102,553 B sha
  1AAE9CAFC551A5C9. `docs/gap_itemization_2026-12-17.md` (14,399 identified
  unported: 2,164 wall + 12,235 portable) and `docs/coverage_reset2_2026-12-17.md`.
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
only); M1-a3c LANDED (d35d913 a3c2 TX_8X8+TX_4X4 quantize dispatch; 4797b5a
a3c3 cul_level DC-sign fix via l3 computeCulLevel; 22f6096 a3c1 geometry
contract + fractional-MV luma oracle, clamp anchor mv (163,0); 2f71fdc a3c4
4:2:0 chroma U/V refs + ROUND_UV origin/dst; 0759629 a3c5 TX_32X32; l19
16/16 cases / 39,796 assertions; l6 358/358; ctest 20/20 @ 387.69 s; GATE
unchanged; a3c6 TX_64X64 emission-domain and a3c7 residual-MV NOT started);
M1-a4b (inter emission walk encodeFrameInterQ single 64x64, l19 2-frame
driver, committed structural_inter_64.obu, ffmpeg -Inter 64 decode gate):
LANDED (98773b6 generator forced-inter walk, real inter64_tile 18 B replacing
the a4a placeholder; 8306e01 l6 encodeFrameInterQ; 1a8579e l19
encodeForcedInterFrame + structural_inter_64.obu 198 B + `-Inter 64` gate:
ffmpeg 8.1.2 decodes 12,288 B, F0 3/3 planes vs ecs432_recon_*, F1 3/3 planes
vs inter64_recon_*, 0 differing; GATE 903,164 B / 435 lines; ctest 20/20 @
398.47 s; l6 359/537,656, l8 36/36, l19 17/17);
M1-a4c LANDED (da45cb1 a4c1 inter_ext_tx_cdf table + init/equality;
710267f a4c2 writeTxType/readTxType inter branch; 404e668 a4c3 is_inter
through the coefficient chain; b1f3bf7 a4c4 generator 2x2 walk + neighbor
grid in l6 + GATE 435 -> 442; e4e503d a4c5 l19 2x2 driver +
structural_inter_64_g32.obu 167 B + `-Inter2 64` gate: ffmpeg 8.1.2 F0 vs
ecs416_recon_*, F1 vs inter2x2_recon_*, 6/6 planes 0 differing; 791343c a4c6
refactor + mutation sweep; decoder-confirmed contexts 0/51/51/85 and
single_ref 1/1/1 -> 2/2/2, tx-type symbol 1 on
inter_ext_tx_cdf[3][TX_32X32]; l7 98/98, l5 202/202, l6 360/360, l8 37/37,
l19 18/18; ctest 20/20 @ 397.36 s; GATE 920,805 B / 442 lines); M1-a5
CLOSE executed in the docs/register (2026-12-17) - **M1 exit criteria met**
(keyframe + forced inter decode in ffmpeg, content 1:1 per plane, fixtures
committed, suite/GATE green). Deferred beyond M1: a4d (16x16/8x8 leaves,
more luma tx types, q0 lossless), a3c6, a3c7.
Exit: keyframe + forced inter frame decode in ffmpeg/libdav1d; content 1:1
vs encoder recon per plane; fixture committed; suite/GATE green.

### P2 - M2: searched motion estimation and inter modes

Turn the forced decision into a searched one over the reference's inter tool
surface: full-pel and subpel ME, reference selection, inter modes
(NEARESTMV/NEARMV/ZEROMV/NEWMV/GLOBALMV and the rest as settings require),
OBMC, warped motion, compound and masked prediction, the matching inter
symbol surface and contexts, and reference frame selection. This includes
 porting the A3 searched-ME/inter/GM surface that is not in src (gap
 itemization + P2 scope audit errata: effective unported A3 ~2,108 nb =
 1,866 P2 + 242 hbd P4; mcomp subpel tree + pruned + check_better 571, av1me
 OBMC subpel 232, ME drivers 159, global_me 351, GM correspondence 145,
 enc_inter_prediction RD/dispatcher 286, hbd warps/hash/blend 259, unlisted
 calc_target_weighted_pred 56 and the inter-intra precompute 66) and the P2
 share of A4 (~1,750-1,850 nb: mode_decision 707, rd_cost 515,
 md_encode_block 349, estimate_ref_frames_num_bits 31, init_frame_rate_tables
 33, inter rate fill 90) plus small A5 inter fragments (~90). Budget per
 `docs/p2_m2_searched_me_design_2026-12-17.md`: P2 reference port ~3,700 nb
 (band 3,500-4,000) + 3,500-5,500 lines wiring/tests; four serialized
 generator events; 16 ordered slices P2-1..P2-16 and artifact cells A-F
 (A single searched 64x64; B 2x2 + neighbor contexts + inter tx-type;
 C multi-ref/compound; D OBMC+warped; E GM; F inter-intra+IFS).
 **Lead decision (2026-12-17):** P2 searched parity is ranked by the
 reference's own MDS0 fast-cost primitives (`svt_aom_inter_fast_cost`), not
 full RD; full-RD ranking lands in P3. IFS (~220 nb) is the last slice and
 is deferrable to P3 if the schedule tightens. Cells that change l7/l8
 headers (multi-ref/compound, OBMC/warped, GM, inter-intra/IFS) are added
 after a4c, serialized like the generator. P2 does not re-baseline GATE or
the twenty artifacts; it adds new cells; P3 re-baselines.
 P2-1..P2-4 LANDED (4b15189, 4d36ac7, bbf1b00, bd6bc12, 2026-12-17): new
 `golden_p2search` generator (G4c/G4d; 665 rows / 60,034 B; verbatim SVT
 mcomp/av1me search bodies + injected shims), mcomp subpel helpers
 (src/l5_motion/subpel_tree.*), both subpel trees + the l6 mdSubpelSearch/
 readRefineMeMvs binding through the real pruned tree, and the OBMC subpel
 tree + search_step_table; l5 217/217 cases / 100,800 assertions; pipeline
 362/362 / 551,583; ctest 20/20 @ 398.00 s; main GATE 920,805 B / 442 lines
 / diff 0; no artifact or expected_primitives re-baseline. Named residual:
 one S2 mutation (post-round org_error MIN guard) survives on current
 fixtures; mdc golden parameter derivation is a transcription (mitigated by
 219 direct tree rows).
 P2-5 + P2-6 LANDED (57d1dd9, 87ab7cf, 2026-12-17): motionEstimationB64 +
 performGmDetection (GM active-block; 13 mutations killed; transcription
 oracle, no new G4d rows) and the serialized rdo fork flip + inter rate fill
 (G2 `expected_rdo.txt` 371,537 -> 579,777 B / 5,111 -> 5,311 lines,
 +200 rows = 4 is_i_slice=false cases x 50 rows; all 5,111 pre-existing
 lines byte-identical; 4 exempt layout-terminator cells pinned divergent;
 initFrameRateTables derivation tail in md_inject). l5 220/220 / 102,074;
 l16_rdo 338/338 / 6,922,191; pipeline 362/362; ctest 20/20 @ 388.65 s;
 main GATE untouched 920,805 B / 442 lines; expected_p2search 60,034 B /
 665 rows unchanged. ERRATA 3 (P2-7 scope): the P2-7 row's ~515 nb is a
 floor - the inter-reference pred-context family (~412 nb) + carriers +
 a G2 rd_cost/entropy_coding extraction put P2-7 at ~950+ nb reference;
 P2 reference-port floor ~4,100 nb (band 4,000-4,400). P2-7 split: 7a
 pred-context family + carriers, 7b cost functions + G2 rows.
 P2-7a + P2-7b LANDED (44f9823, 5b0cf6a, 2026-12-17): src/l16_rdo/inter_ctx.{h,cpp}
 (pred-context family + carriers; G2 ic_ctx 361 cases x 29 + ic_cidx 12)
 and inter_cost.{h,cpp} (estimate_ref_frame_type_bits/estimate_ref_frames_num_bits/
 get_compound_mode_rate/svt_aom_get_switchable_rate/av1_inter_fast_cost_light/
 svt_aom_inter_fast_cost + pcs predicates; G2 icf_cost 99, icf_reftype 112,
 icf_swrate 240, icf_comprate 320). expected_rdo.txt 579,777 -> 605,734 ->
 648,468 B / 5,311 -> 5,684 -> 6,455 lines (+373/+771 rows), prefixes
 byte-identical; l16_rdo 354/354 cases / 7,066,098 assertions; 13/13
 mutations killed; ctest 20/20 @ 373.21 s at 5b0cf6a; main GATE untouched
 920,805 B / 442 lines; expected_p2search 60,034 B / 665 rows unchanged.
 Named deferrals: skip-mode strict-< chooser argmin + MAX_MODE_COST
 sentinel move to P2-10; fixed lambda/dist cost-row inputs (real RC is P3);
 3 P2-6 layout-UB cells pinned on both sides; extreme-MV clamp landing is
 reference layout UB.
 P2-8a + P2-8b LANDED (05d4f99, 35a6133, 2026-12-17): l17
 calcTargetWeightedPred, pickInterintraWedge, modelRdForSbWithCurvfit (G2
 mrc_curv 18 rows; expected_rdo 648,468 -> 650,057 B / 6,455 -> 6,473 lines,
 +18 rows, prefix identical); l16 interIntraSearch, wmMotionRefinement,
 obmcMotionRefinement, singleMotionSearch (OBMC arm wired via the landed
 findBestObmcSubPixelTreeUp) and the real InjNsDrivers set (InjNsWalls
 legacy fields kept); is_valid_mv_diff/check_mv_validity/mv_check_bounds
 were already landed and grep-verified, not re-ported; l17 180/180 cases /
 164,619 assertions; l16_rdo 361/361 / 7,066,251; 8/8 mutations killed;
 ctest 20/20 @ 374.30 s; main GATE untouched 920,805 B / 442 lines;
 expected_p2search 60,034 B / 665 rows unchanged. Deviations: 8-bit cells
 only (hbd arms P4); reference prediction inside II/wm/obmc is an injectable
 callback (full InterPredictionCarrier wiring is P2-13); inter_intra_search
 requires initIiMasks()+initWedgeMasks(). P2-9 NOT started: dependency map
 in docs/todo.md (l17 psy/full-dist chain + getSwitchableRate/
 isInterpNeededMd carriers; modelRdForSb G2 rows; interpolationFilterSearch;
 interPuPredictionAv1; IFS fixture).
 P2-9a + P2-9b LANDED (826738b, 7f1d768, 2026-12-17): l17 model_rd_for_sb +
 psy/full-dist chain + switchable rate/isInterpNeededMd (G2 mrd_sb 18 rows,
 8-bit psy off/on; expected_rdo 650,057 -> 651,517 B / 6,473 -> 6,491 lines,
 +18 rows, prefix identical) and interpolation_filter_search +
 interPuPredictionAv1 dispatcher (11 new cases: IFS fullpel/fractional/
 scale/bias/tie/compound, dispatcher IFS gate/component mask/use_intrabc,
 six-stage routing). l17_inter 197/197 cases / 165,639 assertions; ctest
 20/20 @ 373.74 s; main GATE untouched 920,805 B / 442 lines;
 expected_p2search 60,034 B / 665 rows unchanged. Flagged pre-existing
 defect (not changed in P2-9): enc_prediction.h:538 kPredGlobalGlobalMv = 24
 should be 23 (GLOBAL_GLOBALMV; 24 is NEW_NEWMV); no current cell affected;
 fix scheduled as P2-9c before P2-10, needed by P2-12/P2-14.
 P2-9c LANDED (4e82b00, 2026-12-17): kPredGlobalGlobalMv 24 -> 23 (one
 constant; only consumers are the two isGlobalMvBlock call sites);
 isGlobalMvBlock exported (declared enc_prediction.h:543, defined
 enc_prediction.cpp:1581, calls :1876/:1955) and pinned by
 tests/test_p2_9c_global_mv.cpp (15/23/24 x IDENTITY/TRANSLATION/ROTZOOM/
 AFFINE, bsize gate, constants 15/23); RED compile C2039 then 7 failing
 assertions at 24; no existing test depended on 24. l17_inter 198/198
 cases / 165,666 assertions; ctest 20/20 @ 377.10 s; main GATE untouched
 920,805 B / 442 lines; expected_rdo 651,517 B / 6,491 lines and
expected_p2search 60,034 B / 665 rows untouched; 11 artifacts untouched.
 P2-10a + P2-10b LANDED (abda317, b84c009, 2026-12-17): searched inter
 decision driver (md_encode_block inter spine, product_full_mode_decision,
 ME + injections + mdStage0 + fastLoopCore + real dispatcher + inter fast
 cost, strict-< argmin + MAX_MODE_COST sentinel) + G2 dtrace rows (6 cases;
 case 0 is a hybrid artifact-cell row with fixture inputs measured on the
 port driver and compiled-SVT fast costs/chosen index - a fully SVT-derived
 artifact-cell walk is a named follow-up); searched emission
 (writeSearchedInterLeafSymbols) + v4 header (writeInterFrameHeaderV4,
 allow-high-precision bit) + assembleTwoFrameTUv4 + l19
 encodeSearchedInterFrame + artifact A structural_inter_search64.obu
 (201 B) + committed inter_search64_recon.raw (6,144 B) + verify_decode4.ps1
 -InterSearch 64 (ffmpeg 8.1.2, 12,288 B, F0 vs ecs432_recon_* and F1 vs
 recon raw, 6/6 planes 0 differing). expected_rdo 651,517 -> 652,196 ->
 652,194 B / 6,497 lines (prefix byte-identical; dtrace rows 6492-6497);
 l6_pipeline 366/366 / 551,870; l19 19/19 / 47,123; ctest 20/20 @ 373.15 s
 at b84c009; main GATE untouched 920,805 B / 442 lines; expected_p2search
 60,034 B / 665 rows unchanged; 12 committed .obu (11 old byte-identical).
 Deviations: reference-border contract (ref planes must be edge-extended
 into padding by at least the MV/subpel reach; 8-px Plane padding suffices
 for this cell, larger-MV cells need a larger UMV-border layer); stack
 (decideInterBlock64 chain close to the 1 MB default; l19 scratch on heap;
 footprint reduction follow-up); artifact A exercises NEARESTMV + NEWMV only
 (empty AMVP stack); pre-existing lambda defect flagged, NOT fixed
 (computeRdMult/av1LambdaAssignMd bit_depth 0/1 vs dcQuantQtx kEbEightBit=8
 -> q=-1, floor 3; existing test pins buggy behaviour) - fix as P2-10c
 before P2-14/P2-16.
 P2-10c LANDED (9e16193, 2026-12-17): l6 lambda chain switched to the
 reference bit-depth convention 8/10/12 (computeRdMultBasedOnQindex switches
 on l15_rc::kEbEightBit/TenBit/TwelveBit; updateLambda indexes
 rdFrameTypeFactor[bit_depth != kEbEightBit]; av1LambdaAssignMd passes
 kEbEightBit/kEbTenBit); also fixed wrong SvtAv1FrameUpdateType ordinals
 (port KF 0, GF 1, ARF 2, INTNL_ARF 3, LF 4 vs reference KF 0, LF 1, GF 2,
 ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6; pd_helpers.h gained
 kOverlayUpdate=4/kIntnlOverlayUpdate=5/kIntnlArfUpdate=6, was 4; pd_driver.h
 duplicate removed). RED trip 35b 8/8 assertions failed (-1/3);
 trip 35c 512/1,792 cross-check bad; GREEN filtered lambda/ordinal tests
 10/10 cases / 333 assertions; ctest 20/20 @ 377.26 s; GATE 920,805 B /
 442 lines / expected_rdo 652,194 B / 6,497 lines / expected_p2search 60,034
 B / 12 .obu unchanged; computeRdMult reproduces 28,883 / lambda 33,847.
 Lead re-verified at 9e16193: GATE diff 0, golden_rdo diff 0, artifact A
 sha256 e734ebfb...c09b94, ctest -R "pipeline|l17_inter|l16_rdo|
 l8_bitstream|l19_encoder" 5/5 @ 71.23 s.
P2-11a + P2-11b LANDED (efc5168, 36d760e, 2026-12-17): per-leaf searched
2x2 driver + neighbour contexts (mbmi grid; AMVP stack/DRL + mode_ctx/ref
contexts from neighbours; drl_index read from s->injCand.drlIndex; latent
P2-10 n8 8 -> 16 fix; G2 dtrace2 4 rows: TL NEWMV mv(0,-36) drl0, TR
NEARESTMV cost 3067144, BL NEWMV mv(-18,-32) drl0, BR NEWMV mv(-26,-32)
drl1 cost 62173838; RED CHECK(ac.fastCost == r.costs[c]) 62193737 ==
62173838, 538 | 536 passed | 2 failed) + searched 2x2 emission (writeDrlIdx;
encodeMv; tx-type) + artifact B structural_inter_search64_g32.obu (236 B)
+ committed recon raw (6,144 B) + -InterSearch2 64 gate (6/6 planes,
libaom-av1 cross-decode 0/6,144) + three-way l19 test. expected_rdo
652,194 -> 652,752 B / 6,501 lines (+4 rows, prefix identical);
l6 filtered 8/8 / 13,347; l19 20/20 / 53,791; l8 37/37 / 6,566; ctest
20/20 @ 374.82 s at 36d760e; GATE/expected_p2search unchanged; 13
committed .obu. FINDING: emitted single-ref contexts come from
writeRefFrames -> getPredCdfSingleRefP* -> xd->neighbors_ref_counts
(local p1/p3/p4 are readback bookkeeping only); M2c zeroing
neighbors_ref_counts gives 237 vs 236 B and F1 3,071/6,144 differ;
M1/M3/M4 killed by TU mismatch + libdav1d error + F1 6,144/6,144.
FFMPEG VERSION CORRECTION: ffmpeg on PATH is 8.0.1-full_build-www.gyan.dev
(libdav1d default), not the 8.1.2 named earlier; all four decode gates
re-ran green under 8.0.1. Deviations: reference planes still need
caller-side 8-px edge extension; searched cells single-ref LAST 4:2:0
only; NEARESTMV neighbour-derived (no MV syntax); TX_32X32 luma inter
tx-type + TX_16X16 chroma unchanged.
P2-12a + P2-12b LANDED (a288161, 6257c43, 2026-12-17): compound-mode
writers/CDF defaults (writeCompGroupIdx/writeCompoundIndex/writeCompoundType/
writeWedgeIdx/writeWedgeSign/writeDiffwtdMaskType/writeCompoundMode) + v5
inter header + 3-frame TU/assembler + masked SPS + G2 12 refs + 4 cmp rows;
multi-reference + compound decision/emission; artifact C
structural_inter_search64_compound.obu (218 B, 3 frames, v5, chosen
NEAREST_NEARESTMV AVERAGE LAST+BWDREF) + inter_search64_compound_recon.raw
(6,144 B) + -InterSearchC 64 gate (ffmpeg 8.0.1, 18,432 B, 9/9 planes
content-1:1, libaom cross-decode 0 differing). RED: l17 pickInterinterSeg
tempMask[2*32*32] overflow on 64x64 DIFFWTD mask -> 2*64*64; stack overflow
in l19 -> EcFrameContext/InterFc/FcSyntaxCdfs heap-allocated; l19 21 cases /
60,310 assertions; expected_rdo 652,752 -> 657,717 -> 658,222 B / 6,518
lines (prefix identical); ctest 20/20 @ 373.08 s at 6257c43; GATE
920,805 B / 442 lines; expected_p2search 60,034 B; 14 committed .obu.
Deviations: decoded frame-2 block is COMPOUND_AVERAGE (group 0); DIFFWTD
candidates searched/fast-costed (cand3 dist 348496/cost 44987407, cand5
530288/68710148) but do not win on the average-of-recons fixture; group-1
emission pinned by l7 writers + G2 rows + trace only (P2-12d for a decoded
masked block); pick_interinter_mask G2 row missing (P2-12c); cmp 16 hybrid
row; performMdReferencePruning not wired/exercised; svt_aom_calc_pred_masked_
compound not a separate port (prepareMaskedCompound equivalent). FLAGGED
pre-existing defect, NOT fixed: UNIDIR_COMP_REFS 2 in rate_est.h:226 and
rdo_shims.h:334 vs reference 4 (BWDREF_ALTREF_FRAMES = 3, +1); ~567
expected_rdo rows re-baseline; fix as P2-12c.
P2-12c + P2-12d + mask row LANDED (440d4ce, fe87e45, c19fbc4, 2026-12-17):
UNIDIR_COMP_REFS 2 -> 4 (reference definitions.h:1409) + uni-dir CDF/rate G2
rows -> expected_rdo re-baselined 658,222 -> 659,338 B / 6,518 -> 6,550
lines (567 changed: icf_comprate 300/320, icf_cost 99/99, icf_reftype 84/112
rt 8..28, sr_inter_* 84; +32 appended; root cause uni loop 3 cols x 3 ctx
+12 LCG shifting the fixture stream; fixes inter_cost.cpp:195-202 [1]/[2]
alias); artifact C2 structural_inter_search64_masked.obu (219 B, 3 frames,
group-1 COMPOUND_DIFFWTD mask_type 0 decoded, -InterSearchM 64 9/9 planes,
libaom cross-decode 0 differing) + cmp 17 hybrid row (chosen 3 cost 379919
vs avg 44882164) + compiled-SVT Section 18 pi_seg 10 rows (DIFFWTD mask_type
selection; rows 0,3,5,7,9 mask_type 0; 1,2,4,6,8 mask_type 1) + l17 replay
test_p2_12c_mask_golden.cpp; expected_rdo 660,376 B / 6,561 lines (659,338
and 659,841 prefixes byte-identical; 12c re-baseline means the 658,222
prefix is not); l6 374/374 / 552,980, l16 363/363 / 7,066,398, l17 198/198,
l19 22/22 / 66,829, ctest 20/20 @ 373.60 s at c19fbc4; GATE 920,805 B / 442
lines; expected_p2search 60,034 B; 15 committed .obu. Mask-symbol mutation
(byte 217 bit 4): F2 2,343/6,144 differ + libaom rejects frame 2; bytes
218/216: both decoders drop frame 2. Deviations: mask G2 row is DIFFWTD-arm
only; WEDGE arm blocked (needs precomputed wedge-mask family ~700 lines
inter_prediction.c:1525-2223 + helpers + shims + init; wedge selection
pinned by l17 fixed-sign transcription + l7 writer tests / G2 cmp rows
12-15); C2 exercises comp_group_idx + diffwtd mask literal at 64x64 only.
FLAGGED pre-existing defect, NOT fixed: src/l18_picmgmt/cdfavg.h:62
UNIDIR_COMP_REFS = 9 (and [3][8][3] vs reference [3][3][3]); fix as P2-12e.
 P2-12e LANDED (092d933, 2026-12-17): l18 cdfavg.h UNIDIR_COMP_REFS 9 -> 4
 (9 is TOTAL_UNIDIR_COMP_REFS), dims [3][3][3] (144 -> 54 B, 72 -> 27
 elements), other cdfavg constants enumerated and matching, AVERAGE_CDF
 verbatim, no consumer outside l18; RED test_encdec new TEST_CASE 9==4 /
 9==4 / 144==54 (l18 150/151) then touchedCount 8084==8129 (-45 = 3*5*3)
 fixture to 8084/10,406; GREEN l18 151/151 / 1,411,203; ctest 20/20 @
 376.90 s; GATE/expected_rdo/p2search/15 .obu unchanged; l18-only.
AUDIT FINDING (docs-p2h): at c19fbc4 l17 source has 199 TEST_CASEs (198 +
new test_p2_12c_mask_golden.cpp, 1 case / 152 assertions) but the built
av1_l17_inter_tests.vcxproj OMITTED the new file - reported l17 198/198 /
165,666 is a stale-exe count; derived true 199 / 165,818 pending
reconfigure+rebuild+re-run (assigned to the P2-13 agent); l6 cmp row 17
adds ~139 assertions -> 553,119 derived.
 P2-13a LANDED (3c74270, 2026-12-17): OBMC motion mode (write_motion_mode,
 OBMC refinement/injection, OBMC prediction, artifact D). Artifact D
 structural_inter_search64_obmc.obu 272 B (2 frames; F0 CS4 S=32 keyframe;
 F1 split-36/18 searched with enableObmc=1: TL NEWMV (0,-36), TR NEARESTMV
 SIMPLE, BL NEWMV (64,-64) OBMC drl 0, BR NEWMV (72,-64) OBMC drl 1,
 overlappable 0/1/1/2; v6 header byte 5 0x43 -> 0x47 is_motion_mode_
 switchable=1) + recon 6,144 B; -InterSearchO 64 12,288 B 6/6 planes +
 libaom cross-decode 0/6,144; 4 dtrace3 G2 rows expected_rdo 660,376 ->
 661,202 B / 6,565 lines (prefix identical; sha256 297C3CF9...A01D4);
 compiled-SVT and port costs match all 12 candidates; l6 376/376 /
 553,351, l17 199/199 / 165,818 (reconfigure confirmed the audit finding),
 l8 41/41 / 7,123, l19 23/23 / 73,290; ctest 20/20 @ 373.26 s; GATE/
 expected_p2search unchanged; 16 .obu + 5 recon raws. Wiring defects found
 and fixed: use_accurate_subpel_search 2 -> 3 (USE_8_TAPS) + convolve::
 upsampledPred; single-ref interFastCostCb ref_frame[1] -1 preserved (was
 mapped to 0 = INTRA_FRAME so SIMPLE/OBMC fast costs matched); l6->l17
 component mask translation 3 -> 6/7; 16-px reference edge extension for
 BR MV x=72 (8-px padding had OOB reads and luma diffs at x=62..63);
 assembleTwoFrameTUv6 routed through bsf3FrameObuV6. Deviations: OBMC
 only - single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound;
 fast-cost OBMC prediction luma-only, emission full mask. WARPED (P2-13b)
 NOT landed: l8 primitives pinned (SPS enable_warped_motion bit 55,
 89-bit/12-byte allow_warped_motion header) and enableWarped only sets the
 header flag; injection (wmEnabled/wmUseForMvp, initWmSamples/
 wmParamsBridge/wmMotionRefinement), 3-way motion_mode_cdf emission,
 warped prediction, warped artifact/decode gate NOT wired.
Exit: decoder-verified inter frames with searched decisions; mode/setting
matrix recorded; artifacts committed; decisions traceable to the reference
primitives.

### P3 - M3: RD decision parity (the product re-scope, delegated 2026-12-17)

Replace the project's RD-lite/SAD decision policy with SVT's full-RD decision
loop and integrate rate control (l15_rc: lambda, qindex/rate targeting, pass
structure) into the decisions; land the search surfaces the reference uses
(partition search, angle-delta, tx-type, TX search/tx-tree, adaptive scan, CFL,
palette/screen-content as settings require). The rate tables/emission/config
side of l16_rdo is ported; **the full-RD search loop is not** - the gap
itemization measured 8,595 nb of unported A4 portable code (product_coding_loop
4,736, mode_decision 1,022, rd_cost 766, enc_mode_config 1,130,
md_config_process 492, md_rate_estimation 449), and the P2 scope audit
raised that floor by +934 unlisted bodies (`full_loop_core` family 859,
`calc_scr_to_recon_dist` 50, `coding_loop_context_generation` 19,
`init_fast_loop` 6) and +90 nb inter rate fill parked inside the "ported"
`estimate_syntax_rate`, to A4 unported >= 9,619; P2 takes ~1,750-1,850 nb of
that and P3/P4 keep ~7,800 nb. `update_stats` 449 is mostly P3/P4
(bypass_encdec=0 M0-M2 cells), not P2. P3 therefore budgets the port plus
the wiring, not wiring alone, and should build the vendored SVT encoder
out-of-tree for side-by-side decision checks. P2's itemization errata are
recorded at the top of `docs/gap_itemization_2026-12-17.md`.
This changes emission behavior and re-baselines the goldens and the twenty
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
The A5 emission-driver gap (1,637 nb measured: 1,544 + 93 unlisted bodies:
write_modes_b subtree, CDF reset
counters, level derivation) is ported here where it is not already needed by
a4b/a4c (non-key intra mode, intrabc, palette, restoration/CDEF symbols,
vartx, delta-q).
Exit: settings-matrix encode/decode verification in ffmpeg/libdav1d/aomdec
with per-plane content comparison; multi-frame streams; CLI works.

### P5 - In-loop filters

Deblocking, CDEF, loop restoration and film grain applied in the encode loop
with filter search and header enable bits (currently syntax is written as
zeros, enable bits off, filters not applied). This uses the A5 filter-symbol
drivers (restoration writers 133, write_cdef 27) and the A4 cd_filters /
mode-config search surfaces. Every filter surface gets a real-decoder content
gate (header + pixels).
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
2. M1-a3c: LANDED (d35d913, 4797b5a, 22f6096, 2f71fdc, 0759629) - geometry
   contract, fractional-MV luma oracle (clamp anchor mv (163,0)), 4:2:0
   chroma U/V refs + ROUND_UV, TX_8X8/4X4/32X32 quantize dispatch, cul_level
   DC-sign fix. a3c6 TX_64X64 emission-domain and a3c7 residual-MV are named
   later (a4b's l6 emission chain does not need a3c6; a3c6 is needed only if
   the 64x64 luma block runs through performInterCodingLoop).
3. M1-a4b: LANDED (98773b6, 8306e01, 1a8579e) - first decoder-verified
   two-frame inter stream: forced 64x64 leaf (encodeFrameInterQ), l19
   encodeForcedInterFrame, structural_inter_64.obu (198 B), ffmpeg `-Inter 64`
   gate 6/6 planes, GATE 903,164 B / 435 lines, ctest 20/20 @ 398.47 s.
4. M1-a4c: LANDED (da45cb1, 710267f, 404e668, b1f3bf7, e4e503d, 791343c) -
   2x2 of 32x32 leaves, neighbor contexts 0/51/51/85 + single_ref
   1/1/1 -> 2/2/2, inter tx-type via `inter_ext_tx_cdf[3][TX_32X32]` +
   trailing is_inter plumbing, generator 2x2 walk + neighbor grid,
   structural_inter_64_g32.obu 167 B, `-Inter2 64` gate 6/6 planes; GATE
   920,805 B / 442 lines; ctest 20/20 @ 397.36 s.
5. M1-a5: CLOSED (docs/register) - M1 exit criteria met. Next: P2/M2.
6. M2/P2 (IN FLIGHT): searched ME/inter modes per
   docs/p2_m2_searched_me_design_2026-12-17.md - P2-1 golden_p2search
   generator (4b15189), P2-2 mcomp helpers (4d36ac7), P2-3 mcomp trees +
   md_core binding (bbf1b00), P2-4 OBMC subpel (bd6bc12), P2-5 ME entry +
   GM detection (57d1dd9), P2-6 rdo fork flip + inter rate tables (87ab7cf),
   P2-7a inter pred-context family (44f9823), P2-7b inter fast-cost family +
   pcs predicates (5b0cf6a), P2-8a refinement helpers (05d4f99), P2-8b
   refinement drivers + real InjNsDrivers (35a6133), P2-9a model_rd/psy
   (826738b), P2-9b IFS + dispatcher (7f1d768), P2-9c kPredGlobalGlobalMv
   fix (4e82b00), P2-10a decision driver + dtrace (abda317), P2-10b searched
   emission + artifact A + v4 header (b84c009), P2-10c lambda chain +
   update-type ordinals (9e16193), P2-11a grid driver + dtrace2 (efc5168),
   P2-11b searched 2x2 emission + artifact B + -InterSearch2 (36d760e),
   P2-12a compound writers/CDFs + v5 headers (a288161), P2-12b multi-ref +
   compound decision/emission + artifact C + -InterSearchC (6257c43),
   P2-12c UNIDIR_COMP_REFS fix (440d4ce), P2-12d decoded masked-compound
   artifact C2 (fe87e45), P2-12c mask row DIFFWTD oracle (c19fbc4), P2-12e
   l18 cdfavg UNIDIR fix (092d933), P2-13a OBMC motion mode + artifact D
   (3c74270) LANDED.
   NEXT: P2-13b warped motion, P2-14 artifact E (GM + GLOBALMV), P2-15
   artifact F (inter-intra + IFS), P2-16 close; P2
   reference-port floor ~4,100 nb (band 4,000-4,400). Then M3/P3 RD
   decision parity (re-baseline).
7. P4 stream surface (multi-frame all-intra, CLI, C ABI, IVF) can be pulled
   forward once a2-frame stream exists; it is the bridge to the FFmpeg gate.

## 6. Risks and open items

- The gap is now itemized (`docs/gap_itemization_2026-12-17.md`, pass-4
  reset `docs/coverage_reset2_2026-12-17.md`): 14,399 identified unported
  (2,164 wall + 12,235 portable parity-required), 5,337 accounting residual,
  18,658 other itemized. The P2 scope audit errata raised the portable floor
  to ~13,364 nb (A3 ~2,108, A4 >= 9,619, A5 1,637) - the itemization is a
  floor, not a ceiling, and unlisted items partially overlap the A3/A4
  residuals. A wall-excluded parity number still needs a walls ledger and
  one global header convention; "parity achieved" cannot be claimed before
  that and before the portable gap closes. The A4 full-RD search loop
  (>= 9,619) and A3 searched-ME surface (~2,108) are the P2/P3 budgets that
  the earlier plan underestimated.
- Full RD parity is the largest phase and will invalidate the current goldens
and twenty artifacts; the user delegated the RD replacement on 2026-12-17, so
  the campaign proceeds on that basis and re-baselines in P3.
- The l19 seam is new architecture; its adapter contracts (origin, chroma ref
  planes, tx sizes, geometry) are being corrected slice by slice. Do not build
  on a2b's TX_16X16-only or the a3 chroma origin as if final.
- The coverage tool has no wall-excluded denominator; add a walls ledger
  (seeded from the 2,164 measured wall nb) and a second metric line; re-audit
  the A3 355 / A4 863 legacy bases; one global header convention is open
  (header=0 would move the headline to 73.4%).
- Historical session-only decisions: the M1 plan and the RD decision are now
  recorded here and in `docs/todo.md`; future gates must land in the repo first.
 P2-13b LANDED (2fe6b64, 2026-12-17): warped motion (WARPED_CAUSAL
 injection/refinement, 3-way motion_mode emission, warp prediction,
 artifact D2). l6 runs wm_level 1 controls + svt_aom_init_wm_samples + real
 P2-8 wmMotionRefinement/wmParamsBridge; emitter writes 3-symbol
 motion_mode_cdf (SIMPLE/OBMC/WARPED) with V6 allow_warped_motion bit; l19
 WARPED arm (warpPlane via carried wmmat, getShearParams). Artifact D2
 structural_inter_search64_warped.obu 301 B (F1 = CS4 rotated 6 deg about
 (32,32); TL SIMPLE, TR WARPED npr 1, BL WARPED npr 2, BR OBMC drl 1 npr
 3; v6 89-bit/12-byte) + recon 6,144 B; -InterSearchW 64 12,288 B 6/6
 planes + libaom F1 0/6,144; 4 dtrace4 rows / 20 measured candidates (nc 2/6/6/6;
 the commit message's "26" was a miscount), expected_rdo
 661,202 -> 662,336 B / 6,565 -> 6,569 lines (sha256 E0EA4640...A5820);
 mutations M1 WARPED->OBMC (F1 1,298/6,144), M2 wmmat+4096 (F1 448/6,144),
 M3 allow_warped_motion=0 (libdav1d invalid data, F1 dropped); ctest 20/20
 @ 373.93 s.
 P2-14a LANDED (b19692f, 2026-12-17): global motion estimation + GLOBALMV
 emission (artifact E), 20 files, +1,559/-20. l5 global_motion.cpp; l6
 global_me.{h,cpp} (gm_level 4 controls, MV_8x8 correspondence_from_mvs,
 RANSAC TRANSLATION..ROTZOOM, convertToParams, refineIntegerizedParam +
 warpError, getShearParams, isEnoughErroradvantage); set_global_motion_field
 (TRANSLATION convert_to_trans_prec*8192 + spec wmmat[0]/[1] swap); GLOBALMV
 injection via gmMd[1]/gmWmtype[1]/icPcs.gm_wmtype[1]; header
 write_global_motion via InterFrameHeaderParams.gmWmtype[8]/gmWmmat[8][6]
 -> HdrPcs.global_motion (header length unchanged). Artifact E
 structural_inter_search64_gm.obu 1,630 B (hash keyframe F0 + F1 source
 shifted right 4/down 2 luma px; GM LAST TRANSLATION wmmat
 (-131072,-262144,65536,0,0,65536); TL GLOBALMV chosen 393728703 vs NEWMV
 394030021, equal luma 3073904; TR/BL/BR NEARESTMV (-32,-16); GLOBALMV MV
 (-32,-16) packed -983072; 64 correspondences refSad 153960) + recon
 12,288 B; -InterSearchG 64 12,288 B 6/6 planes + libaom 0/12,288; RED l5
 convertToParams floor 4/6 failed (model[0] -261120==-262144, model[1]
 -31744==-32768, model[3]/[4] -64==-66); GREEN l5 221/221 / 102,080; M1
 setGmControlsLevel4 enabled=0 (l6 2 cases / 49 failed of 272, l19 0>0);
 M2 swap removed (l6 2 cases / 37 failed of 312, l19 0>0); GM-header byte
 mutations 938^0x40 -> F1 3,536/6,144, 938^0x20 -> 5,792, 939^0x10 ->
 5,984, 939^0x40 -> 4,156, 937^0x10 -> frame 1 dropped, 937^0x04 -> 6,096;
 4 dtrace5 rows / 9 measured candidates (nc 3/2/2/2; the commit message's
 "11" was a miscount), expected_rdo 662,336 -> 663,011 B / 6,573
 lines (sha256 7A71446C...F1C16); l6 380/380 / 554,090, l19 25/25 / 81,509,
 l8 41/41; ctest 20/20 @ 374.82 s; GATE/p2search unchanged; 18 .obu + 7
 raws. Deviations: GLOBALMV at TL only; translation GM only in artifact E
 (ROTZOOM/AFFINE shear gate unexercised; P2-14b); MV_8x8 gm_level 4 only
 (CORNERS/fast9 not wired); 12,288 B raw superset of 6,144 B convention.
 P2-13b/P2-14a docs lead check: GATE diff 0; golden_rdo 663,011 B / 6,573
 lines diff 0 + 661,202/662,336 prefixes identical; p2search diff 0; 18
 .obu + 7 raws; nine inter decode gates green under ffmpeg 8.0.1; touched
 ctest 8/8 @ 94.40 s.
 P2-14b LANDED (47a36bb, 2026-12-17): ROTZOOM global motion + shear-quad
 GLOBALMV on the searched 2x2 grid (artifact E2). Root cause of the
 unexercised shear gate: the ported l17_inter::gmGetParamsCost
 (global_me_cost.c:24-69) was a "simplified" transcription whose
 countPrimitiveRefsubexpfin used a fake entropy formula and wrong
 alpha/translation shift model with n=4096 - over-costed ROTZOOM 4x
 (124,928 vs 31,232), so global_me's skip-identity gate rejected ROTZOOM
 (ratio 0.4485 < 0.65 but ratio*paramsCost < 20000 failed) and the 6-degree
 fixture fell back to translation. RED test_p2_14b_gm_cost.cpp: ROTZOOM
 124928 == 31232; AFFINE 187392 == 40960; TRANSLATION 47104 == 8192. GREEN:
 verbatim recenter_nonneg/recenter_finite_nonneg/count_primitive_quniform/
 count_primitive_subexpfin/count_primitive_refsubexpfin
 (entropy_coding.c:2841-2994), alpha precision 15, non-translation trans
 terms GM_TRANS_PREC_BITS=6 -> prec diff 10, TRANSLATION
 GM_TRANS_ONLY_PREC_DIFF + !allow_hp, n = GM_ALPHA_MAX+1 = 4097;
 upscaleWmParams clamp factor GM_TRANS_DECODE_FACTOR 16 -> 1<<10; ROTZOOM
 31,232 / AFFINE 40,960 / TRANSLATION 8,192 / IDENTITY 0; l17 201/201 /
 165,833. l19 adapter warp arm covers WARPED_CAUSAL (2) OR (wmtype >
 TRANSLATION and mode 15 GLOBALMV); motionMode from block_mi.motion_mode;
 bitstream probe scratch scrub[16] -> scrub[256] (19-byte ROTZOOM V6
 header overflowed; E2 driver crashed 0xC0000409); l8 pins 19-byte header
 (30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80) + 50-byte TU,
 l8 42/42 / 7,169. G2 dt6_emit + emit_inter_grid_gm_rot_decision: gmrot row
 (applied 1, ROTZOOM 2, est 2, 64 correspondences, refSad 91,890, est ==
 field wmmat (-221184,228352,65418,6908,-6908,65418); wmmat[0]/[1] swap is
 TRANSLATION-only) + 4 dtrace6 rows; expected_rdo 663,011 -> 663,938 B /
 6,573 -> 6,578 lines (+5 rows, prefix identical, sha256 5DE2B78C...3CCD33);
 12 candidates (4 leaves x 3) match compiled SVT; DRL stack weights
 0/688/688,644/688,688,4; pipeline 382/382 / 554,466. Artifact E2
 structural_inter_search64_gm_rot.obu 1,724 B (sha256
 EC6C177E...F4F27C) + recon 12,288 B (sha256 53435F4E...1D585F): all four
 leaves mode 15 GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen
 index 2, 3 candidates, motionMode 0, shear-gate luma
 1,675,360/2,576,560/1,799,056/1,339,520; l19 26/26 / 83,322 three-way pin;
 -InterSearchG2 64 12,288 B 6/6 planes + libaom 0/12,288; RED decode gate
 (adapter arm disabled predMode 15 -> 99) F1 5,926/6,144 differ; byte
 mutations 937^0x40 (frame 1 dropped; libaom zero_bit out of range),
 939^0x04 (dropped), 943^0x10 (dropped), 940^0x20 (F1 4,881/6,144 differ);
 M5 TRANSLATION swap applied to ROTZOOM -> l6 field wmmat[0] 229,376 ==
 -221,184, GLOBALMV MV -2,621,400 == 1,048,561, luma 105,458,896 ==
 1,675,360; M6 shear gate drops wmtype>TRANSLATION arm -> l6 12 asserts
 fail, TL GLOBALMV luma 2,253,936 == 1,675,360; full ctest 20/20 @ 375.10
 s; GATE/p2search unchanged; 19 .obu + 8 raws. Deviations: ROTZOOM only
 non-translation model end to end; AFFINE and gm_level 5/CORNERS/fast9 not
 wired; GLOBALMV + ROTZOOM only (GLOBAL_GLOBALMV/compound/inter-intra
 later); single-ref LAST 8-bit 4:2:0 EIGHTTAP_REGULAR 64x64 q100 one tile;
 gm_type_rf0=IDENTITY limitation stands (E2 switchable 0); E2 GM header
 V6-only.
 P2-15a LANDED (51e0ab7, 2026-12-17): interpolation filter search (IFS) +
 artifact F1 (20 files; l8 bitstream + l6 decision/emission + l19 driver +
 goldens). l8 writeSequenceHeaderObuV3/bsf3SequenceHeader gain
 enable_interintra_compound + enable_dual_filter; InterFrameHeaderParams
 interpolationFilter/enableInterintraCompound/enableDualFilter; defaults 0
 keep prior SPS/header bytes identical; switchable V6 header 11 bytes
 30 e0 20 00 00 6d 90 00 00 02 00; SPS ...98 30 21; l8 43/43 / 7,246. l6
 InterDecisionInput.enableIfs; header filter SWITCHABLE(4) + IFS_MDS0;
 interpolation_filter_search inside interPuPredictionAv1; pack written back
 blockMi.interpFilters -> fastCand.interp_filters -> trace/grid/ClBlk;
 switchable rate in svtAomInterFastCost; two missing surfaces landed after
 first-probe SIGSEGV: 8-bit y_dequant_qtx rows from l15_rc::dcQuantQtx/
 acQuantQtx (modelRdForSb IFS reads [baseQIdx][1]) and InterCtxXd.mi =
 current cell slot &l16Grid[miRow*16+miCol] (context indexes mi[-1]/
 mi[-miStride]); l6 384/384 / 554,731. Emission writes
 entropy::writeMbInterpFilter after the motion-mode block; l19
 encodeSearchedInterIfsFrame; l19 27/27 / 83,614. Artifact F1
 structural_inter_search64_ifs.obu 234 B (TD + multi SPS ...98 30 21 + CS4
 key OBU 149 B payload + TD + inter OBU 0x41 = 65 B = 11-byte header +
 54-byte tile) + inter_search64_ifs_recon.raw 12,288 B; ffmpeg 8.0.1
 12,288 B = 2 frames 6/6 planes + libaom 0/12,288; -InterSearchF 64 PASS
 6/6; existing 19 .obu/8 .raw untouched (now 20/9). G2 dt7_emit +
 emit_inter_grid_ifs_decision: 4 dtrace7 rows; 7 candidates match compiled
 SVT (leaf0 15,162,044/1,578,508; leaf1 1,448,173; leaf2
 38,702,863/24,077,855; leaf3 105,159,363/62,121,587; ifsc 3/1/1/1; chosen
 1/0/1/1; chosen packs 65537 EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH);
 expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines, prefix identical,
 sha256 D60A23D9...1F73F1; GATE/p2search unchanged. Mutations M1-M8
 (omitted filter -> F1 dropped; header filter 0 -> F1 dropped; symbol 0 vs
 SMOOTH -> F1 1,297/6,144 differ; enableIfs=0 -> oracle rejects; ifs_level=0
 -> l6 15/265; SPS interintra bit -> l8; header filter regular -> l8 8
 asserts). ctest 20/20 @ 373.93 s. Deviations: single-ref LAST
 2x2-of-32x32 8-bit 4:2:0; enable_dual_filter=0 (one filter symbol per
 leaf, single-direction sets only; 9-set dual arm not exercised); header
 filter only 0 or 4; F1 enable_interintra_compound=0. P2-15b inter-intra
 NOT landed; correction: inter-intra is NOT signalable on 64x64
 (svt_aom_is_interintra_allowed entropy_coding.c:4923-4928 requires bsize
 8x8..32x32; getIiMask(BLOCK_64X64, 0) == nullptr pinned; intrapred_buf
 32*32 per mode) -> F2 = top-left 32x32 leaf; is_interintra_wedge_used(
 BLOCK_32X32) true so wedge_interintra flag 0 still emitted; wedge mask
 family + wedge-arm G2 row remain named gaps. Blueprint in task-41/P2
 design. Lead re-verified at 51e0ab7: GATE 920,805/442 diff 0; golden_rdo
 664,574 B / 6,582 lines diff 0 + 663,938 prefix identical; golden_p2search
 diff 0; 20 .obu + 9 raws; all eleven inter decode gates (adds
 -InterSearchF 64) exit 0; touched ctest 8/8 @ 94.39 s.
 P2-15b LANDED (e75d75b, 2026-12-17): inter-intra on the top-left 32x32
 leaf + artifact F2 (27 files). Inter-intra is not signalable on 64x64 so
 the II block is the TL 32x32 leaf (isInterintraAllowedBsize 8x8..32x32);
 SPS enable_interintra_compound makes every allowed 32x32 candidate pay the
 interintra_cdf session flag; non-wedge 32x32 II blocks still emit
 wedge_interintra flag 0 (wedge mask family + wedge-arm G2 row remain
 gaps). l7: 3 extracts from cabac_context_model.c:375-391 -> InterFc
 families + writeInterIntraBlock mirroring entropy_coding.c:5241-5269
 (RED compile C3861/C2039; l7 103/103 / 97,676). l6: enableInterintra;
 TL real unavailable-edge intra predictors DC 128 / V 127 / H 129 / SMOOTH
 from above 127 / left 129 / corner 128 via intra::buildIntraPredictors
 (deliberate deviation from briefed constant-128); II fast-cost fields;
 emission after MV suffix before motion-mode; l6 386/386 / 555,030. l19
 adapter II blend arm + artifact F2 structural_inter_search64_interintra.
 obu 333 B sha256 18A08D8E...F520896 (SPS payload 00 00 00 02 af ff 9c 30
 21; 11-byte V6 header 30 e0 20 00 00 43 64 00 00 00 80) + recon 12,288 B
 sha256 E2DAA337...DBE2AA; ffmpeg 8.0.1 12,288 B 6/6 planes + libaom
 0/12,288; -InterSearchII 64 PASS 6/6; l19 28/28 / 84,027. Mutations M1-M4.
 4 dtrace8 rows / 10 candidates; expected_rdo 664,574 -> 665,380 B /
 6,582 -> 6,586 lines, prefix identical, sha256 848C7B3B...941B1F;
 GATE/p2search unchanged; ctest 20/20 @ 373.69 s; 21 .obu + 10 raws.
 P2-16 CLOSE: P2-1..P2-16 = 56 commits cd0e086..e75d75b; deliverable
 docs/p2_close_2026-12-17.md (mode/setting matrix, artifact list, P2 range
 measurements: src/ added 26,227/del 228 across 119 files; non-test 12,370/
 199 across 61 files; tests 13,857/29 across 58 files; 21 .obu + 10 raws;
 21 decode gates; expected_rdo 371,537 -> 665,380 B / 5,111 -> 6,586
 lines; design estimate ~4,100 nb reference port band 4,000-4,400 vs
 measured non-test added 12,370 lines, different measures, no coverage
 ledger move claimed; ctest 20/20 @ 373.69 s). P3 started: design doc
 docs/p3_full_rd_design_2026-12-17.md + additive full-RD cost oracle slices
 in flight; the switch-over slice re-baselines expected_rdo/expected_
 p2search/GATE/21 .obu/21 gates with the GATE diff explained line by line.
 P3-1 LANDED (6bbd2f3, 2026-12-17): full-RD cost surface. New
 src/l16_rdo/rd_cost.{h,cpp} ports 7 rd_cost.c functions verbatim = 278 nb
 (get_tx_size_context 31, cost_tx_size_vartx 47, cost_selected_tx_size 21,
 svt_aom_tx_size_bits 29, svt_aom_get_tx_size_bits 31,
 svt_aom_full_cost_pd0 12, svt_aom_full_cost 107). Two latent W25
 TX-domain defects fixed: TX_SIZES 4 -> 5 / MAX_TX_CATS 3 -> 4 /
 TXFM_PARTITION_CONTEXTS 15 -> 21 / txfmPartitionContext
 (19-1-max)*2 -> (L16_TX_SIZES-1-max)*2; txsizeToBsize identity {0..18} ->
 reference BlockSize map {0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}.
 New oracle tool golden_p3rd separate from G2 (G2 rdo_shims keeps the
 reduced TX domain baked into committed P2-6 rows): expected_p3rd.txt 59
 rows / 9,981 B sha256 341C8623...8D9DE8 (fc_txsz 20, fc_txsz_wrap 12,
 fc_full 21, fc_full_pd0 6). RED C1083 'rd_cost.h' missing; GREEN P3-1
 7/7 / 8,338, l16 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11
 mutations killed; GATE/rdo/p2search/21 .obu unchanged. P3-2 LANDED
 (8ffa80f): per-quadrant source-to-recon distortion. New
 src/l6_pipeline/rd_dist.{h,cpp} ports calc_scr_to_recon_dist_per_quadrant
 (50 nb) over picops::spatialFullDistortion; golden_p3rd Section 5 rd_quad
 12 rows -> expected_p3rd 71 rows / 10,701 B sha256 F54316AA...52488930;
 RED C1083 'rd_dist.h' missing; GREEN P3-2 2/2 / 106, l6 388/388 / 555,136,
 ctest 20/20 @ 382.98 s; 10/10 mutations killed. Lead-verified at 8ffa80f:
 GATE 920,805/442 diff 0; golden_rdo 665,380 B / 6,586 lines diff 0;
 golden_p2search 60,034/665 diff 0; golden_p3rd 10,701 B / 71 lines diff 0;
 21 .obu + 10 raws clean. Deviations: inter_rate_bridge new tx CDF rows
 (cat 3, ctx 15..20) uniform placeholders until P3-7 real defaults +
 allowUpdateCdf; lossless gates fold false (CONFIG_ENABLE_LOSSLESS 0); G2
 world untouched; internal carrier structs until P3-10 switch-over mapping.
 Stopped clean at 8ffa80f; resume P3-2b -> P3-3 -> ... -> P3-10.
 P4/P5/P6 DESIGN LANDED (332032b, docs/p4_p5_p6_design_2026-12-17.md, 84,413
 B / 805 lines): measured remaining-gap inventory + ordered plan. P4 =
 assembly + parameterization + verification, not a missing-library phase
 (header writer header_symbols.cpp 1,318 nb, packet helpers 417 nb, filter
 kernels/drivers src/l10_filters top-level 12,428 nb, RPS/GOP pd_driver.cpp
 2,786 nb + pd_helpers.cpp 1,072 + coding_loop_driver 1,424 already
 landed). P4 ordered slices P4-1..P4-12 (header parameterization with a
 zero-invention oracle - generic writer must reproduce all 21 artifacts'
 SPS/frame headers byte-for-byte; level derivation 132 nb; generic
 recursive SB walk + A5 emitters; multi-tile; cross-frame A5 extras 198 nb;
 multi-frame all-intra -> low-delay P -> RA GOP; C ABI src/l20_api + CLI +
 y4m/IVF; lossless; hbd 68 nb qtx tables + 242 nb hbd A3; settings matrix
 harness tools/verify_stream.ps1 + conformance_matrix.ps1; RC l15_rc
 WIRED=0). P4-1/2/8/11 and fixed-tree P4-3/4/5 can land before P3-10;
 P4-6/7/9/10/12 after. P5 ordered slices P5-1..P5-8 (filter symbols +
 CDF/state 160 nb = restoration 133 + write_cdef 27; header/config;
 deblock; CDEF + svt_sb_compute_cdef_list 44 nb; restoration;
 combined+grain+superres; filter decision parity after P3-10; close).
 Decode acceptance: filtered artifacts need encoder filtered recon
 committed (--recon) for per-plane content-1:1 via ffmpeg libdav1d and
 -c:v libaom-av1; decoded != unfiltered recon proves filter active; grain
 compares -filmgrain 0 vs pre-grain recon and -filmgrain 1 vs grain-applied
 output (reference applies grain to OUTPUT recon only,
 enc_dec_process.c:479-487). Settings matrix G0 (~24 exit cells), G1
 (~80-120 DoD cells), G2 perf. P6 = the six-checkpoint DoD (measured 0/6);
 P7 = FFmpeg phases 0-6; concrete target Layer A C ABI + CLI -> .obu/.ivf
 decoded by ffmpeg, then Layer B native AVCodec av1_gpu with CUDA context
 adoption. Measured gaps: A5 genuine portable 1,637 nb (P4 1,477 = P4-3
 1,147 + P4-5 198 + P4-2 132; P5 160); A5 coverage 6,549/8,460 (gap 1,911
 = 274 wall + 1,637); P4 extra hbd qtx 68 + hbd A3 242 + app ports 341;
 reference driver walls not ported 5,804 nb; P5 library remainder
 svt_sb_compute_cdef_list 44 + ~1,200 A8 parks; P3 remainder derived
 ~7,679 nb A4 (8,007 - 278 P3-1 - 50 P3-2). Corrections recorded:
 "pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=0" is a PORT FOLD, not the vendored
 default (EbConfigMacros.h:25-33,174-176 non-RTC = 1; 10/12-bit qtx tables
 live at inv_transforms.c:3374-3410,3428-3464) -> hbd is P4-10a/b/c;
 aomdec/dav1d binaries are not on PATH (only ffmpeg 8.0.1 with libdav1d +
 libaom-av1), so the DoD's "aomdec + dav1d + ffmpeg" wording needs aomdec
 installed or a ratified two-decoder definition; stale PARKED comments in
 l10_filters/restoration_pick.h, l10_filters/cdef.h, l6_pipeline/
 pd_helpers.h contradict landed code (A8E/pd drivers); todo 19-target
 suite line stale (20 today); no committed lossless artifact yet; 9
 keyframe artifacts have no writer tool (test_bitstream reads them only).
 P3-2b LANDED (e65830b, 2026-12-17): coefficient-cost chain. txbEstimateCoeffBitsPd0
 (svt_aom_txb_estimate_coeff_bits_pd0, rd_cost.c:1206-1231, 23 nb) +
 txbEstimateCoeffBits (:1233-1328, 85 nb) over costCoeffsTxb/costSkipTxb;
 179 non-blank port lines in rd_cost.{h,cpp} + 20 in rate_est.{h,cpp};
 golden_p3rd Sections 6-9 txb 95 / txb_pd0 76 / txb_comp 5 / txb_upd 8 =
 184 rows; expected_p3rd 71 -> 255 rows / 10,701 -> 21,819 B sha256
 86668997...F5D4844; two latent defects found by the oracle and fixed:
 FcTokenCdfs/coeffFacBits TX_SIZES 4 -> L16_TX_SIZES 5 (pipeline.cpp l7
 token copy truncated the 5th table; TX_SIZES stays 4 as the G2 tag so
 expected_rdo unchanged) and estimateCoefficientsRate missing the reference
 AOMMIN(tx_size,TX_32X32) coeffBrCdf clamp (md_rate_estimation.c:554; lps
 cost differed for txs_ctx 4, 1,077 ints; test_rate_est oracle fixed, loop
 extended to 5, brRate[4] -> [4+1]); RED C2065 kMaxTxSquare / first row
 CHECK(out.y==r[22]) 0 == 12226; GREEN P3-2b 6/6 / 875, l6 394/394 /
 556,011, l16 370/370 / 7,076,629, ctest 20/20 @ 377.99 s; 16/16 mutations.
 P3-3 LANDED (ecbf2b6): coding-loop context generation.
 codingLoopContextGeneration (rd_cost.c:1475-1494, 19 nb) +
 productCodingLoopInitFastLoop (product_coding_loop.c:958-964, 6 nb) in
 coding_loop_helpers; 4 getters in inter_ctx (getSkipContext 7,
 getKfYModeCtx 17, getSkipModeContext 7, getIntraInterContext 15) +
 intraModeContext table 15; reuses P2-7a collectNeighborsRefCounts; 164
 non-blank port lines in 7 non-test files; md_core.cpp file-local
 isInterSinglerefMode dropped -> l16_rdo::isInterSinglerefMode; golden_p3rd
 Section 10 ctxgen 24 rows; expected_p3rd 255 -> 279 rows / 21,819 -> 24,183
 B sha256 B0B16575...A21175; fixture rework (first draft entangled
 availability with inter/intra so M17 survived; now 21/21 die); RED C2182
 InterBlockMi / first row CHECK 81 == 0; GREEN 2/2 / 401, l6 396/396 /
 556,413, l16 370/370 / 7,076,630, ctest 20/20 @ 375.64 s. 1caa85a
 docs-only: P3-4 state/plan (measured spans recon luma 58 nb, recon 195 nb,
 perform_dct_dct_tx 308 nb, full_loop_core 166 nb). Lead-verified at
 1caa85a: GATE 920,805/442 diff 0; golden_rdo 665,380 B / 6,586 lines diff
 0; golden_p2search 60,034/665 diff 0; golden_p3rd 24,183 B / 279 rows diff
 0 sha256 b0b16575...; 10,701-byte prefix vs 8ffa80f byte-identical; 21
 .obu + 10 raws clean. Deviations: tx CDF placeholders not read by
 ctxgen/full_cost -> P3-7; one transient in a standalone l6 run
 (test_coding_loop_helpers svtPmeSadLoopKernel 4067==4066, passed in
 isolation and next two full runs) flagged as possible pre-existing
 order/uninit flake; HBD wording corrected (port 8-bit fold, not a
 reference pin; reference non-RTC HIGH_BIT_DEPTH=1). P3-4 in flight; resume
 P3-4 -> P3-5 -> P3-6 -> P3-7 -> P3-8 -> P3-9 -> P3-10.
 P3-4 LANDED (2ef76a3, 2026-12-17): full_loop_core single-DCT path.
 av1_perform_inverse_transform_recon_luma (product_coding_loop.c:695-752),
 av1_perform_inverse_transform_recon (:754-953), perform_dct_dct_tx
 (:5520-5845), full_loop_core (:6772-6962), svt_aom_full_loop_uv
 (full_loop.c:2033-2497), get_start_end_tx_depth (:6635-6665 txs-off fold),
 skip_chroma_rate_est, get_effective_ac_bias + leaf helpers as
 pipeline::mdc:: in md_core.cpp (746 nb) + md_core.h (87 nb) + rd_cost.h (1
 nb) = 834 nb production; test 1,008 lines / 897 nb; oracle gen +951 lines;
 kComponent* moved to l16_rdo/full_loop.h (rd_cost.h includes it);
 FlCtx/MdCand/MdCandBf gain the full-loop window; mdStage1/2/3 call
 (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore); drivers leave
 fullLoopFn null so P2 decision path unchanged and 21 .obu + 10 raws
 byte-identical; bindRealFullLoopLeaves binds real leaves
 (estimateTransformN2 + quantizeInvQuantize through QuantInvQuantCarrier +
 invTransformReconWrapper; fixtures injectable via FlCtx::fullLoopLeaves).
 Bugs caught: FlCtx::blk_y_has_coeff uint8 -> uint16 (reference BlkStruct
 uint16; 0xA5A5 rows), and missing init-time svt_aom_build_tx_org()/
 buildTxOrg() in oracle + replay (all TU origins (0,0); M2 survived until
 built). Golden_p3rd Section 11 = 30 rows (fl_recon_luma 5, fl_recon 5,
 fl_tx 6, fl_loop 14; FNV-1a 64 digests; 0x5A sentinels; fixture leaves
 exact formulas in oracle+replay, rest reference verbatim; TXS/TXT/CFL/
 chroma-detector/WM/ac_bias/SSIM/bypass_encdec assert-gated); real-leaf
 bridge tests (nonzero 32x32 inter leaf; zero-residual skip-mode
 1190/18/0/skip_mode 1; mdStage3-null == direct fullLoopCore). RED C2039
 'bindRealFullLoopLeaves' / C3861 fullLoopCore; first run after port 3/8
 cases, 28/401 asserts (coeffRateEstLvl=1: oracle 1,439,241 == port 444,428;
 chroma residual stride bug in test) fixed in test; 11/11 mutations; l6
 406/558,139, l16 370/7,076,636, ctest 20/20 @ 376.34 s; expected_p3rd
 24,183/279 -> 27,418 B/309 rows sha 9D067E33...ED32. P3-5 LANDED (5d2778d):
 product_full_mode_decision + signal commit. New full_mode_decision.{h,cpp}
 + test; 213 nb production (174+31+8) + CMake 2; MdCand.drl_index +
 wm_params[2]; strict-< first-min over full_cost gated
 md_stage_3_total_count > 1; unipred bias cost*uni_psy_bias[qp]/100 when
 sharpness unipred_bias && is_noise_level; RDCOST(full_sb_lambda_md[0],
 total_rate, full_dist) unless pd_pass==PD_PASS_1 && fixed_partition;
 BlockModeInfo projection; INTER drl_index/compound-average assert/predmv/
 wm copy/pd_pass1 inter_mode_ctx + av1DrlCtx; INTRA palette no-copy +
 skip_mode_allowed=0; TX skip_mode |= !block_has_coeff, candidate y/u/v
 clear, skip, tx_type/tx_type_uv, eob/quant_dc; golden_p3rd Section 12 = 31
 rows (full_md_drl 12 + full_md 19); RED intermediate build C2039s; first
 complete build passed (2 cases / 1,325 assertions) with 24/24 mutations
 killed; l6 406/558,139, l16 370/7,076,636, ctest 20/20 @ 388.93 s;
 expected_p3rd 27,418/309 -> 34,388 B/340 rows sha 880F37EA...C34F.
 Lead-verified at 5d2778d: GATE 920,805/442 diff 0; golden_rdo
 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
 34,388/340 diff 0 (24,183-byte prefix vs 1caa85a identical); 21 .obu + 10
 raws clean. Deviations: P3-4 2x2 32x32 grid fills 64x64 so aligned_width/
 height distortion cropping ported but unexercised; fixture leaves not real
 transform math (bridge covers 1 nonzero 32x32 leaf + chroma and
 zero-residual row; 64x64 depth-2 real-leaf recon oracle-only); TXS/TXT/
 CFL/chroma-detector/WM/SSIM/bypass_encdec gated to P3-6/P3-7/P3-8/P3-10;
 P3-5 SSIM two-pass selector gated; palette pmi/color_idx_map copy gated
 (P4); compound winner at pd_pass 1 gated; generate_md_stage_0_cand not
 re-oracled; 32x32 rows only; wm alpha/beta/gamma/delta copied not
 oracled. Cumulative P3 landed 1,508 nb of >= 9,619 nb A4; remainder >=
 8,111 nb. P3-6 (TX search: perform_tx_partitioning, search_dct_dct_only,
 txs-enabled get_start_end_tx_depth, shortcuts; golden_p3rd Section 13
 full_tx) in flight; next P3-6 -> P3-7 -> P3-8 CFL -> P3-9 partition ->
 P3-10 switch-over + re-baseline.
 P3-6 LANDED (27fa48a, 2026-12-18): DCT-only TX search. 552 added non-test
 src lines (md_core.cpp +497/-42, md_core.h +55/-3) + CMake 2; tests +816;
 golden_gen +1,755 (svt_p3rd_gen.c 5,708 -> 6,752 lines / 341,079 ->
 399,046 B; main_p3rd.c +531/-5; p3rd_shims.h +93/-21; extract +19).
 getEndTxDepth (:4059-4071), searchDctDctOnly (:4475-4503),
 getStartEndTxDepth all arms (:6635-6674), initTxCandBf (:5039-5146),
 updateTxCandBf (:5148-5220), DCT-only txTypeSearchDctOnly (:4534-5037),
 performTxPartitioning (:5222-5371), fullLoopCore dispatch (:6817-6890),
 shared flFullCostCtx; rightSignedShift (definitions.h:547) also fixes
 latent P3-4 negative-shift UB for TX_64X64 spatial=0. Golden_p3rd Section
 13 = 68 rows: tx_dct_only 22, tx_start_end 19, full_tx 27; expected_p3rd
 340 -> 408 rows / 34,388 -> 44,492 B sha C6722D8A...AFCC70. RED LNK2019
 unresolved searchDctDctOnly + LNK1120; during port full_tx case 3 failed
 9 asserts, then 64x64 negative shift, then initTxCandBf residual copy
 (int16 stride as bytes): 120 -> 41 -> 9 -> 0 failed. GREEN P3-6 3/3 /
 1,062; P3-4 8/8 / 417; ctest 20/20 @ 376.92 s (first run 19/20: l16 stale
 byTag.size()==16 fixed 16 -> 19); 10/10 mutations. Deviations: intra TXS +
 multi-type TXT are named P3-6b assert gates (rows inter-only,
 update_skip_ctx_dc_sign_ctx==0); ac_bias/ssim gated; updateTxCandBf
 quant_dc_y 16 bytes vs ref 64-byte over-copy; TX_64X64 TX-domain
 distortion uses ref stride/cap 32. FLAGGED pre-existing P3-1 defect NOT
 fixed (append-only prefix): ref svt_aom_init_xd (adaptive_mv_pred.c:
 1061-1062)/set_mi_row_col (entropy_coding.c:4704-4705) set xd->n8_w/n8_h
 = mi_size_wide/high = bwidth>>2/bheight>>2, but P3-1 fixture (main_p3rd.c:
 381-382,464-465,617-618) and rd_cost.cpp:188 use >>3; n8_w/n8_h only drive
 set_txfm_ctxs AFTER bits computed -> TX costs identical; only
 TX_MODE_SELECT write-back fills 4 of 8 entries; P3-6 full_tx rows 4,5 set
 g_xd.n8_w/n8_h = bsize>>3 to stay P3-1-consistent; fix forward at P3-10
 re-baseline (>>2 + re-baseline fc_txsz/fc_txsz_wrap/full_tx 4,5).
 P3-7a LANDED (964107d): real default tx_size_cdf / txfm_partition_cdf. 78
 added / 68 net non-test src lines + CMake 3: inter_symbols.h +16,
 inter_symbols.cpp +15, new inc txfm_partition_cdfs_default.inc 7 +
 tx_size_cdfs_default.inc 7; inter_rate_bridge.cpp +19/-12, .h +14/-10;
 test_p3_7_tx_cdfs.cpp +166; extract_tx_cdfs.ps1 95; tx_cdfs_ref.inc 18;
 main_p3rd.c +66; expected_p3rd +4. InterFc gains
 txfm_partition_cdf[21][CDF_SIZE(2)] + tx_size_cdf[4][3][CDF_SIZE(3)];
 extracts copy cabac_context_model.c:587-592 and 666-671 verbatim
 (AOM_CDF-only rows + ASCII validated); bridge replaces P3-1 uniform loops
 with copyFamily + 2 static_asserts; initFrameRateTables derives real
 txSizeFacBits/txfmPartitionFacBits (md_rate_estimation.c:228-236).
 Golden_p3rd Section 14 = 4 tx_cdf rows; expected_p3rd 408 -> 412 rows /
 44,492 -> 44,628 B sha 2B97AB04...3F53ECB. RED first complete replay 2
 cases / 0 passed / 2 failed, 28 asserts / 13 failed (restored files kept
 pre-split mtimes; MSBuild skipped -> touch + rebuild); then SIGSEGV stack
 overflow (InterRateTables on stack -> heap). GREEN P3-7 2/2 / 114; l6 P3*
 25/25 / 4,305; l7 103/103 / 97,676; l16 370/370 / 7,076,640; ctest 20/20
 @ 376.93 s; 6/6 mutations. Lead-verified at 964107d: GATE 920,805/442 diff
 0; golden_rdo 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0;
 golden_p3rd 44,628/412 diff 0 (34,388/44,492/44,628 prefix chain
 identical); 21 .obu + 10 raws clean. Cumulative P3 added non-test src
 lines 2,138; remainder >= 7,481 nb. P3-7b config/stats + P3-8 CFL + P3-9
 partition search in flight; next P3-10 switch-over + re-baseline.
 P3-7b LANDED (fae3c5d, 2026-12-18): default mode-decision-config
 composition + coeff-level derivation. src/l16_rdo/mode_config.{h,cpp} +758
 nb (cpp +600, h +158): MdCfgPcs/MdCfgOut/deriveMdCfgDefault (118x42 ->
 61 outputs: rdoq/cdf/hp-mv/hierarchical-mv/obmc/switchable/txt/lambda/nsq/
 depth-removal/IQ/pme-subpel/dlf/r0-modulation/mfmv),
 deriveIntraCoeffLevel/deriveInterCoeffLevel (36 rows); all static build
 configs + guards; 12 files +3,887/-9; golden_p3rd Section 15 mode_cfg 118
 rows / 42 inputs + 61 outputs + coeff_lvl 36; extract_p3rd.ps1 +
 enc_mode_config.c/md_config_process.c + 22 Emit-Block lines; p3rd_shims.h
 +214; main_p3rd.c +856; svt_p3rd_gen.c 453,993 B / 7,497 lines. RED C2039
 'deriveIntraCoeffLevel' / 'MdCfgPcs', C3861 'deriveInterCoeffLevel', C2737
 'got', LNK2019 x3 + LNK1120: 3; first full build only the 4 hand-written
 pin asserts failed; 118x61 + 36 rows green. GREEN P3-7b 4/4 / 7,656; l16
 374/374 / 7,084,298; l6 411/411 / 559,337; ctest 20/20 @ 375.93 s; 16/16
 mutations (rdoq M10->M9, cdf base->1, hp-mv </<=, wm hier<=3 base,
 switchable obmc arm, txt M10->M9, lambda qp>=16, nsq_search qp,
 depth-removal M1->M0, IQ lambda +128->+127, inter coeff HIGH >/>=,
 pme_subpel, dlf shift -3->-2, r0-mod </<=, mfmv L0/L1 arms); one
 equivalent switchable-obmc first variant replaced/documented; fixture
 r0=0.40 at tl2, enable_dlf_flag=2 at ENC_M12. expected_p3rd 44,628/412 ->
 72,782 B/566 rows (prefix byte-identical) sha 992BEB09...882223. Decision:
 svt_aom_update_stats/update_part_stats NOT landed -> P3-7c (runs only in
 update_b/update_se tail + encode_sb; CDF writes consumed at next SB/frame
 boundary; P3-10 consumes config composition + sigDerivEncDec* +
 av1LambdaAssignMd, not update_stats; P3-7c needed for multi-SB/multi-frame
 CDF parity P4-3/P4-6); rtc/allintra dispatchers P4; hbd_md pinned 0.
 P3-8a LANDED (7fc81f1, 2026-12-18): CFL kernels + cost/alpha. New
 src/l6_pipeline/md_cfl.{h,cpp} +385 nb (h 75, cpp 310) + md_core.h +10;
 cflIdxToAlpha (intra_prediction.h:134-142), cflPredictLbd (cfl_c.c:26-41),
 cflLumaSubsampling420Lbd (intra_prediction.c:421-443), subtractAverage
 (:451-477), computeCflAcComponents (product_coding_loop.c:3633-3676),
 av1CostCalcCfl (:3327-3488), mdCflRdPickAlpha (:3500-3631);
 svt_aom_get_intra_uv_fast_rate already = l16 getIntraUvFastRate
 (rate_est.cpp:1819); cfl_uvrate replays it; MdCand cfl_alpha_idx/
 cfl_alpha_signs; FlCtx predBufQ3/scratchPrediction/cflItrTh/
 allowScreenContentTools/allowIntrabcFrame. Scope finding: CFL arm gated
 !is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled && max(bh,bw) <=
 32 (product_coding_loop.c:6880-6896); every P3-10 candidate is inter or II
 -> CFL NOT on P3-10 64x64 inter-grid critical path; reachable at
 intra-MDS3 (P4 keyframe path) or if candidates admit intra; driver wiring
 P3-8b deferred. Golden_p3rd Section 16 = 455 rows (cfl_alpha 256,
 cfl_predict 126, cfl_ac 7, cfl_ac_comp 7, cfl_cost 33, cfl_pick 6,
 cfl_uvrate 20); expected_p3rd 72,782/566 -> 91,495 B/1,021 rows (+455,
 29 tags; 72,782-byte prefix byte-identical) sha 4656DB8B...2449C9. RED
 C1083 md_cfl.cpp/md_cfl.h; then oracle bug (emit_cfl_ac_comp read fl.geom
 before fl_prep_luma_tx rebuilt it; case 4 64x64 row hashed 32x32 UV dims:
 CflTemp -2103029996871094193 vs 4600079969360507637; q3
 -5417558148756555035 vs 4895362276147709641; moved bw/bh/cw/ch reads
 after setup); port defect (CB/Cr zero loops c<3 on [2][2] -> stack-cookie
 0xC0000409 at av1CostCalcCfl return; fixed c<2). GREEN 8/8 / 1,982; l6
 419/419 / 561,326; l16 374/374 / 7,084,312; P3-2b filter 6/6 / 889; ctest
 20/20 @ 375.71 s; 16 mutations killed; survivors M12/M12b itr_th guard
 (> vs >=) not discriminated (in all 6 pick rows c=0 improves; itr_th
 pinned by M16/M17), M15 equivalent (CB call with COMPONENT_CHROMA;
 av1_cost_calc_cfl discards Cr half). Deviations: four CFL/uv rate families
 are deterministic fixture fillers (fill_cfl_rate_families), not
 default-CDF-derived; cfl_uvrate palette maps palette_info != NULL &&
 palette_size > 0 -> paletteSize[0/1]; hbd twins gated; cfl_prediction/
 check_best_indepedant_cfl gated; search_best_independent_uv_mode not
 started. Pre-existing l6 flake FIXED in 7fc81f1: test_coding_loop_driver
 encodeB recon16 8,192 B / recon8 4,096 B while writing 4:2:0 u/v at byte
 offsets 8,192/12,288 and 4,096/5,120 -> heap OOB (SIGSEGV ~1/6 runs; hit
 at P3-7b HEAD and once in ctest); fixed recon16 12,288 B (y 8,192 + u
 2,048 + v 2,048), recon8 6,144 B (4,096 + 1,024 + 1,024), recon16_v
 offset 10,240; assertions unchanged; 25/25 stress runs pass. Lead-verified
 at 7fc81f1: GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0;
 golden_p2search 60,034/665 diff 0; golden_p3rd 91,495/1,021 diff 0
 (44,628/72,782 prefixes identical; 24,183-chain); 21 .obu + 10 raws
 clean. Cumulative P3 added non-test src lines 3,291 (2,138 + 758 + 395);
 remainder >= 6,328 nb. P3-9 partition search in flight; next P3-9 ->
 P3-10 switch-over + deliberate re-baseline -> P4 -> P5 -> P6 -> P7.
 P3-9a LANDED (66765be, 2026-12-18): partition search foundations. New
 src/l6_pipeline/md_partition.h (149 lines) + md_partition.cpp (204) +
 tests/test_p3_9_partition.cpp (388 non-blank) + CMake = +353 nb raw added
 non-test src lines (307 non-blank); no md_core change. pipeline::mdp::
 updatePartNeighs = update_part_neighs (product_coding_loop.c:10638-10650)
 over ctx leaf_partition_na ring via cl::naLeftPtrPu/naTopPtrPu
 (neighbor_arrays.h:194-200, 4-px PU granularity; INVALID_NEIGHBOR_DATA
 0xFF -> 0); pipeline::mdp::testDepth = test_depth (:10788-10933) verbatim
 over PartCtx/PartTree/PartScan/PartBlk (shape-set loop; validity/boundary
 gates; shape_block_cnt decrement incl. H4/V4 3*quarter_step;
 ns_blk_offset_md/ns_blk_offset_128_md; partitionRateCost; partitionMiOffset
 per-nsi origin; RDCOST(lambda, part_rate, 0) + sum(cost); parent-rdc early
 exit with tested_blk set before break; mid-shape break; strict-< update;
 copy_neigh_arrays save/restore via copied_neigh_arrays;
 md_update_all_neighbour_arrays on nsi+1<shape_block_cnt; params_status==1
 reset arm select; 8-bit vs 10-bit-at-MDS3 lambda fold; redundant_blk/
 update_redundant gate); PartCallbacks walls (resetParams, initBlock,
 skipProcessingNsq, fasterMdSettingsNsq, updateRedundant, encodeBlock,
 updateAllNeighbourArrays, copyNeighbourArrays). Golden_p3rd Section 17 =
 3 tags / 91 rows appended: part_ctx 10, part_rate 47, part_depth 34;
 expected_p3rd 91,495/1,021 -> 100,566 B/1,112 rows (91,495-byte prefix
 byte-identical) sha 001F1E0D...41B42A; extract_p3rd.ps1 +22 lines / 12
 verbatim extracts (common_utils.c/.h, rd_cost.c, full_loop.c,
 product_coding_loop.c); svt_p3rd_gen.c 480,948 -> 499,790 B (+397 LF);
 p3rd_shims.h 64,076 -> 72,809 B (+176/-1); main_p3rd.c 194,117 -> 220,402
 B (+576); row-count tests 29 -> 32 tags. RED: test added before
 md_partition.cpp; LNK2019 unresolved pipeline::mdp::updatePartNeighs /
 pipeline::mdp::testDepth + LNK1120: 2; first complete build had 2
 hand-written part_rate pins wrong (used 128x128 table for 64x64 bottom;
 ctx 12 vs 15; measured 746 = 300+15*29+11, 665 = 200+15*31), pins fixed
 -> 4/4 green. GREEN P3-9a 4/4 / 958; l6 423/423 / 562,290 (was
 419/561,326); l16 P3 filter 11/11 / 16,032; full ctest 20/20 @ 375.19 s
 (pipeline 70.31 s, l16_rdo 1.10 s). Mutations 26/26 killed (-tc=*P3-9a*).
 Lead-verified at 66765be: GATE 920,805/442 diff 0; golden_rdo
 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
 100,566/1,112 diff 0 (91,495 prefix vs 7fc81f1 identical); 21 .obu + 10
 raws clean. Deviations: (1) partition rate tables + child costs
 deterministic fixtures (real default-CDF-derived family pinned by l16
 rate_est tests, wired P3-10); (2) NSQ skip family, update_redundant,
 neighbour-array updates and sig_deriv trio are record-only callbacks in
 Section 17 (skip family pinned A4D S2, config P3-7b); wiring P3-9b; (3)
 blk_geom_mds 64-entry table folded to the row's single BlockGeom;
 init_block_data stubbed to its partition-observable subset; (4)
 svt_aom_do_md_recon extracted verbatim and re-derived in replay via
 l16_rdo::doMdRecon; hbd_md = pinned 0 SVT_EFFECTIVE_HBD_MD fold (P4-10);
 (5) PartCtx::slice_type uses reference SliceType ordinal (B=0, I=1);
 (6) 8x8 boundary rows not exercised; (7) tie semantics: flipping only
 early-exit >= -> > or only update < -> <= survives, tie pinned jointly
 (combined M15 killed by row 30). Cumulative P3 added non-test src lines
 3,644; remainder >= 5,975 nb. P3-9b scope accepted: full-MD
 test_split_partition + svt_aom_pick_partition + from_part_to_shape +
 md_update_all_neighbour_arrays_multiple + eval_sub_depth_skip_cond1 +
 real NSQ/neighbour callbacks (PD0/LPD1 arms deferred to P4; P3-9a Section
 17 rows stay additive). P3-10 switch-over in flight; next P3-10 ->
  P3-9b -> P4 -> P5 -> P6 -> P7.
 P3-10 LANDED (8a5fcc3, 2026-12-18): full-RD inter switch-over + n8 >>2 fix
 + deliberate re-baseline; 25 files +1,516/-110. inter_decision.{h,cpp}:
 runStage0 keeps P2 MDS0 fast pass then MDS1 per class -> MDS2 -> MDS3 ->
 productFullModeDecision over the same buffers; configureFullRd = P3-7b
 ENC_MR base inter cell (TXS on / TX_MODE_SELECT / setTxShortcutCtrls(0);
 SSSE_MDS1; av1LambdaAssignMd bit-depth 8 -> full lambda 33,847 at q100;
 bindRealFullLoopLeaves; q100 quant rows via l15_rc + invert_quant);
 resetTxfmContext 0xFF + updateTxfmContextLeaf; skip decision on; TXT +
 update-stats at P3 folds; pd_pass 0 multi-ref compound / 1 otherwise.
 InterDecisionInput srcU/srcV; Cand/Trace full cost/dist/rate + tx/skip/
 EOB/quant/recon-digest surface; inter_rate_bridge real token CDFs +
 estimateCoefficients=true; runFullRdStages builds tx-org on first use
 (bring-up bug: l19 F2 returned 0 while l6 chose leaf1=1 because l6's test
 exe had buildTxOrg() via a static initializer and l19 did not; fixed;
 l19 F2 now matches dtrace9 cases 25..28). n8 >>2 in rd_cost.cpp:188-189 +
 main_p3rd.c 4 fixture sites; Section 17 banner part_depth x20 -> x34.
 Re-baseline: expected_p3rd 100,566 -> 100,578 B / 1,112 rows, 21 changed
 rows (fc_txsz 0,13,14; fc_txsz_wrap 1,2,4,5,6,7,8,9; fc_full 7..13,20;
 full_tx 4,5), 0 appended, sha 93F41E0E...B1530CA8; expected_rdo 665,380 ->
 672,981 B / 6,586 -> 6,615 lines (first 6,585 rows byte-identical incl.
 Sections 1-13,16 + pi_seg; 1 changed = dtrace8 row3; +29 dtrace9 rows
 Section 19), sha 53897685...03FDF0F; only artifact F2 changed 333 -> 323
 B sha 5d47245b...f36d013ee + raw 12,288 B sha 4b27786b...550120f3d; 20
 other artifacts unchanged; 21/21 decode gates exit 0 content 1:1 under
 ffmpeg 8.0.1 + libaom F2 0/12,288. RED quoted (forced_inter_driver:322
 96060958 != 88464611; p2_12:318/:400; p2_14a:180/:189; p2_14b:154;
 p2_13:337; p2_15_ii:239/:308; l19 F2 REQUIRE(tuSize>0) 0>0; n8 M1 l16 3/8
 failed/221). GREEN l6 423/423 / 564,447; l19 28/28 / 84,029; l16 P3-1 8/8
 / 8,432; ctest 20/20 @ 376.43 s. M1-M7 mutations killed (M7
 call-removal-only survived on 2x2 grid; invalid-fill variant
 discriminating). Deviations/handoff: emitter still writes fixed skip=0/
 DCT_DCT/TX_64X64-32x32 syntax; full-RD skip/TX/EOB/coeff state carried on
 ClBlk/trace but not emitted -> P4-3; F2 stays decodable because BL/BR are
 SIMPLE NEWMV on the same emission path; TXT/stats/lossless at P3 folds;
 IFS MDS0-only; C/C2 not in dtrace9 (pinned by l19 full-cost asserts + cmp
 16/17 fast rows); txfm 0xFF vs decoder 64 equivalent in fixture world;
 dtrace9 measured port pins (compiled-SVT oracle remains dtrace..dtrace8 +
 cmp/pi_seg). Lead-verified at 8a5fcc3: GATE 920,805/442 diff 0; golden_rdo
 672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
 100,578/1,112 diff 0; 21 .obu + 10 raws clean (F2 323 B sha 5d47245b...);
 all 12 decode gates exit 0 content 1:1. P3 added non-test src lines 4,498
 (3,644 + 854); remainder >= 5,121 nb. P3-9b in flight; next P3-9b -> P3
 close -> P4-1/P4-2/P4-8/P4-11 -> P4-3 -> ... -> P5 -> P6 -> P7.
 P3-9b LANDED (016b5d7, 2026-12-18): recursive partition tree
 (pick_partition / test_split_partition) + Section 18 part_tree oracle; 15
 files +2,497/-36; +304 nb non-blank (md_partition.h 58, cpp 246).
 testSplitPartition (product_coding_loop.c:10699-10786) + pickPartition
 (:10944-10991) verbatim over the P3-9a carriers; mdUpdateAllNeighbourArrays
 Multiple (:676-689); bridges getSkipProcessingNsqBlock /
 evalSubDepthSkipCond1 from PartCtx/PartTree to the mdc NSQ skip family
 (md_core.cpp:1224 evalSubDepthSkipCond1, md_core.cpp:1754 getSkipProcessingNsqBlock, md_partition.cpp:315/:325 bridges); PartTree split[4]/index/parent,
 PartScan split[4]/index, PartBlk mode/total_rate/full_dist, PartCtx
 controls; testDepth syncs ctx->geom from pc_tree->bsize when the node bsize
 differs. Golden_p3rd Section 18 part_tree x42 over a deterministic flat
 3-level tree (21 nodes); expected_p3rd 100,578/1,112 -> 118,071 B/1,154
 rows (first 1,112 byte-identical) sha E8D2572B...BC510DA; extract_p3rd.ps1
 +18 lines / 9 verbatim extracts; svt_p3rd_gen.c 499,790 -> 529,490 B (+578
 lines); p3rd_shims.h 76,929 B; main_p3rd.c 254,381 B. RED:
 test_p3_9b_partition_tree.cpp added before Section 18 rows existed; build
 succeeded, tests failed: :303 REQUIRE(rows.size() == 39) 0 == 39;
 :434 REQUIRE(rows.size() == 39) 0 == 39; row count later extended to 42 +
 two hand-written pins corrected. GREEN P3-9b 2/2 / 2,797; l6 425/425 /
 567,246; l16 374/374 / 7,084,320; full ctest 20/20 @ 376.53 s; 20/20
 mutations killed + 3 equivalent survivors (M6 last_quad_valid false->true,
 M7 array_update_part=split[3] always, M8 partition != SPLIT gate; UB guard
 M8b inverted killed). Guards: GATE 920,805/442 diff 0; golden_rdo
 672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
 118,071/1,154 diff 0; 21 .obu + 10 raws byte-identical. Deviations:
 deterministic fixture rate tables/child costs; faster_md_settings_nsq /
 update_redundant / single-block md_update_all_neighbour_arrays /
 svt_aom_copy_neighbour_arrays record-only in Section 18; get_skip_
 processing_nsq_block shim wrapper; doMdRecon via l16_rdo::doMdRecon;
 blk_geom_mds folded; PartCtx::geom synced only when bsize differs;
 last_quad_valid guard redundant under tested_blk gate; PD0/LPD1 -> P4;
 128x128 nodes pinned by Section 17. Lead-verified at 016b5d7: GATE/rdo/
 p2search/p3rd diff 0; 21 .obu + 10 raws clean; cumulative P3 non-test src
 added 4,802 non-blank; remainder >= 4,817 nb. P3-9b/P4 handoff: P3
 partition-search arm closed; P4-1/P4-2 need no P3-9b change; P4-3 consumes
 P3-10 full-RD block surface (InterDecisionTrace/ClBlk) + P3-9b
 PartTree/PartScan/PartBlk (build flat tree per SB, call pickPartition per
 SB; PartBlk carries mode/cost/total_rate/full_dist/block_has_coeff/
 cnt_nz_coeff only - extend or read ClBlk for coeff/EOB/recon payload);
 P4-8 needs real PartCallbacks bindings; PD0/LPD1 a P4 named arm. P4
 STARTED: P4-1 header parameterization + P4-8 C ABI/CLI in flight; next
 P4-1 -> P4-8 -> P4-11/P4-2 -> P4-3 -> P4-4.. -> P5 -> P6 -> P7.
 P4 STARTED AND FIRST PRODUCTION PATH LANDED (2026-12-18). P4-1 56afbc2:
 header parameterization (StreamConfig/FrameConfig -> HdrSeqHeader/HdrPcs
 generic writer; header_symbols/stream_writer; zero-invention oracle 21/21
 SPS + 21/21 full streams byte-identical; new svtd_p4 walk + golden_p4hdr
 12 cells / 1,155 B; +490 nb; l8 49/49, l7 105/105, ctest 20/20 @ 377.67 s;
 RED C2039 'monochrome' + C1083 stream_writer.h + replay REQUIRE +
 base_q_idx^1 mutation; deviations 8-bit MAIN single tile, level carried
 2.0). P4-8 58afb59: src/l20_api Av1GpuEnc C ABI + tools/cli av1_gpu_cli
 (y4m -> .obu/.ivf, --qp/--recon/--bench/--version) over the 64x64 keyframe
 walk; +1,042 nb; RED include-order C2143/C2059 at inter_symbols.h(48) +
 fourcc/mono mutations; GREEN cli 8/1,916, ctest 21/21 @ 379.94 s; gates:
 CLI 64x64 4:2:0 q100 .obu == structural_keyframe_color32.obu (165 B), mono
 == structural_keyframe_d64.obu (440 B), --recon == CS4 F0 raw 6,144 B,
 .ivf 209 B = 32+12+TU, ffmpeg libdav1d + libaom-av1 exit 0 decoded == recon,
 ffprobe 1 frame, exit codes 2/3/4/5. Lead independent smoke: custom 64x64
 4:2:0 y4m -> obu 327 B, ivf 371 B, recon 6,144 B; ffmpeg libdav1d + libaom
 exit 0, decoded == recon 0 differing. Deviations: 64x64-only single-frame
 path (other geometries/multi-frame refused until P4-3/P4-6); briefed
 "64x64 q100 equals structural_keyframe.obu" corrected - structural_keyframe
 .obu is 32x32 mono 66 B, gate is color32/d64; q0/10-bit/crf refused
 (P4-9/P4-10/P4-12); test scratch build/cli_test_tmp (sandbox EACCES on
 %TEMP%). P4-11 4ccbca6: decode conformance harness tools/verify_stream.ps1
 (190 nb / 9,222 B) + tools/conformance_matrix.ps1 (319 nb / 19,678 B / 332 lines) +
 docs/conformance_matrix_2026-12-18.md (59 lines / 9,607 B); RED first
 matrix run PASS 23 FAIL 7 (comma-literal decoder arg; ST-03 byte-count+7
 accepted -> non-AV1 input); GREEN matrix PASS 30 FAIL 0 SKIP 0 (A 21,
 B 6, C 3), ctest 21/21 @ 379.86 s; 21/21 verify_decode4 content 1:1 +
 21/21 libaom null-decode; ST-01/02/03 rejected exit 3/6/6. Lead-verified
 at 4ccbca6: all five goldens diff 0 (primitives 920,805/442; rdo
 672,981/6,615; p2search 60,034/665; p3rd 118,071/1,154; p4hdr 1,155/12);
 21 .obu + 10 raws clean; ctest -R cli|l7_entropy|l8_bitstream 3/3.
 Corrections: expected_p4hdr blob 1,155 B / 12 rows (56afbc2 message/design said 1,143 B); conformance_matrix.ps1 319 nb / 19,678 B / 332 lines sha 43FB0707... (message/design said 318 nb / 19,590 B); verify_stream prints PASS before FAIL; C-01..C-03 comments vs ST-01..ST-03 rows; P4-1 l7 +26 added/-2 deleted nb (net +24); root CMake +2 lines not in P4-8 1,042; test_cli 7 TEST_CASEs + runner boot = 8 cases. Cumulative P4 non-test src added 1,532 nb. NEXT: P4-2 level derivation ->
 P4-3 generic SB walk + A5 keyframe/multi-SB emitters (forced-tree artifacts
 128x128, 128x64, 192x128, 176x144; drop 64x64 refusal) -> P4-3b full-RD
 carried-state emission -> P4-4.. -> P5 -> P6 -> P7.
 P4-2 b13fa88 LANDED 2026-12-18: level derivation (doesLevelMatch 9 +
 setBitstreamLevelTier 123 verbatim; HdrBitstreamLevel/HdrLevelScs;
 StreamConfig frameRate+level -> level_*/seq_tier; --level/--sps-max; 302
 nb). New oracle golden_p4lvl 52 rows / 2,462 B sha 5C281624...63A75E15
 (id maxW maxH fps explicitLevel major minor tier op; op=32; chain 2.0..6.2
 + dimensional/rate boundaries incl. 1280x720 153/154, 1920x1080 68/69,
 default {9,3}->31, explicit 20..63); golden_p4hdr 12 -> 13 rows / 1,261 B
 sha 1AC9FC80...0C677A first 12 byte-identical; structural_keyframe_sps720p
 .obu 169 B sha B8B6FA94...B44946F8 (SPS max 1280x720, seq_level_idx 8 =
 4.0, tier 0, coded 64x64 fso=1; ffmpeg + libaom decode 6,144 B 0
 differing; matrix B-07/B-08). RED C2039 HdrLevelScs/level/frameRate;
 mutations M1 fps bound 60->59 (4 failed), M2 level_minor+1 (12 failed);
 GREEN l7 108/108 / 98,240, l8 51/51 / 7,774, cli 9/9 / 2,283, ctest 21/21
 @ 386.87 s; matrix 32.
 P4-3 4d79008 LANDED 2026-12-18: generic keyframe SB-grid walk (all-NONE
 forced tree) + multi-SB / partial-edge artifacts, CLI/ABI geometry
 surface, decode gates (+412 nb; l6 221, l7 32, l20 150, cli 9):
 encodeFrameKeyframeGridQ all-NONE 64x64 leaves raster SB order, DC_PRED
 luma+UV, skip=0 real q100 residual, TX_64X64 luma + TX_32X32 chroma, edge
 prediction counts + visible-only residual, mono; trailing
 plane_mi_cols/rows clamp on writeBlockCoeffs/readBlockCoeffs (default 0 =
 pre-P4-3; reference get_txb_ctx :258-261 clamp, NA full extent);
 64x64 keeps pinned walks, other geometries runKeyframeGrid; 5 new
 artifacts + raws: 128x64 2,153 B sha 8D79C8BE... + raw 12,288; 128x128
 4,269 B sha 1B81F225... + raw 24,576; 192x128 6,443 B sha 74D24583... +
 raw 36,864; 176x168 9,594 B sha A18F4FC3... + raw 44,352 (3x3 SBs,
 partial 48-px right / 40-px bottom); 128x64_mono 785 B sha 351578D4... +
 raw 8,192; total 27 .obu + 15 raws. Oracle: independent l7 read-back +
 ecFrameCdfsEqual + full-tile consumption; all 5 decode ffmpeg 8.0.1
 libdav1d AND libaom-av1 0 differing vs recon (matrix B-09..B-13); matrix
 PASS 37 FAIL 0 SKIP 0 (A21 B13 C3). RED: compile C2664/C2665; decode first
 176x144 all-NONE attempt: libaom 'Corrupt frame detected' (0 bytes),
 libdav1d 38,016 B diff=4198 first=22528 (=176*128), read-back CHECK(1==0)
 - root cause bottom SB row has_rows=0 and reference 2-symbol
 partition_gather_vert_alike alias decodes symbol 0 as PARTITION_HORZ so a
 64x64 NONE leaf is not signalable at a 16-px bottom row; resolution
 all-NONE requires has_rows && has_cols, >=32-px partial edges stay
 all-NONE (176x168), <32-px edges refused (176x144, 1280x720). Mutation M1c
 clamp loosened +4 mi units: 176x168 diff=15103 first=11392, l6 7,821
 failed of 66,777. GREEN l6 pipeline 428/428 / 634,023; cli 10/10 / 35,195;
 l7 108/108 / 98,240; ctest 21/21 @ 385.02 s. Lead-verified at 4d79008:
 GATE 920,805/442 diff 0; golden_rdo 672,981/6,615 diff 0; p2search
 60,034/665 diff 0; p3rd 118,071/1,154 diff 0; p4hdr 1,261/13 diff 0;
 p4lvl 2,462/52 diff 0; 27 .obu + 15 raws clean; ctest -R cli|l7_entropy|
 l8_bitstream 3/3; matrix re-run PASS 37. Cumulative P4 non-test src added
 2,246 nb (490 + 1,042 + 302 + 412). Deviations: P4-3 is the coherent
 smaller slice - verbatim write_modes_b/sb/ec_update_neighbors/set_mi_row_
 col NOT landed (composed equivalent over l7 writers; no compiled-SVT
 symbol oracle); all-NONE 64x64 leaves only (no split/vartx/tx-size/
 filter-intra; DC_PRED; 8-bit; 4:2:0/mono; TX_64X64/TX_32X32; single frame,
 single tile; q 1..255, artifacts q100); 176x144 and 1280x720 full frame
 NOT landed (1280x720 level 4.0 only via 64x64-frame artifact);
 DcSignLevelCoeffNa above/left 64 mi units must grow to 1024 for 4096-px
 rows; new geometries .obu decode-gated only, no IVF matrix row; ABI 0.4.0;
 Av1GpuCfg tail fields additive; tier always 0; {9,3}->31 only via pure
 oracle; StreamConfig frameRate+level replaces levelMajor/Minor. Handoff:
 P4-3 tail recursive partition tree for sub-32-px edges -> 176x144 +
 1280x720; P4-3b full-RD carried-state emission (skip/TX/txType/EOB/coeff)
 vs fixed skip=0/DCT_DCT/TX_64X64-32x32, named re-baseline where full-RD
 chosen differs; P4-4 tile config refused; P4-6 multi-frame/session/RPS
 untouched; P4-9 qp 0 refused; P4-10 10-bit refused; P4-12 rate control
 refused. NEXT: P4-3 tail (in flight) -> P4-3b (in flight) -> P4-4/P4-6 ->
 P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
 P4-3 tail fbd3866 LANDED 2026-12-18: recursive keyframe partition tree +
 176x144 / 1280x720 artifacts, full-frame partition context, decode gates
 (15 files +1,121/-399; +587 added/-256 superseded nb; cumulative P4
 non-test src 2,833 nb). Forced tree: 64x64 NONE iff has_rows&&has_cols
 else SPLIT (gathered 2-symbol alias one-false; SPLIT=1; both false
 symbol-less), 32x32 SPLIT, 16x16 NONE full 10-symbol CDF; 16 leaf
 [skip=0][kf DC][uv DC cfl=1][filter_intra flag 0][TX_16X16 luma][U,V
 TX_8X8]. updatePartitionContextFull fixes the &15 ring bug (64x64 SPLIT
 below a split row needs left byte from preceding 16x16 leaf; reference
 ec_update_neighbors :4156-4179 / neighbor_arrays.h:194-200);
 DcSignLevelCoeffNaT<64> keeps 128 B (fixes l19 stack overflow at
 test_forced_inter_driver.cpp:410), DcSignLevelCoeffNaWide<1024> for the
 walk; keyframeGridGeometryValid admits 32x32/48x48/64x80/80x64/64x96/
 176x144/1280x720 (multiples of 8, max 4096), refuses 72x64/64x72;
 recursive read-back oracle 7 cases / 4,590 assertions. New artifacts:
 176x144 7,315 B sha 193CE232... + recon 38,016 B 7B8A7EAD...; 1280x720
 241,216 B sha 50668072... + recon 1,382,400 B 456EBF84...; 29 .obu + 17
 raws total; both decode ffmpeg 8.0.1 libdav1d AND libaom-av1 diff 0; CLI
 regenerates byte-for-byte; matrix PASS 39 FAIL 0 SKIP 0 (A21 B15 C3; new
 B-14/B-15). RED: compile C2039; alias 0->HORZ on 176x144; pAbove[64]
 SIGSEGV on 1280x720; &15 clamp libdav1d diff 3439/22560 and libaom 0 B;
 1280x720 libdav1d diff 29798/901152; CLI gate; mutations M1 alias->0, M2
 no edge split, M3 &15 clamp, M4 64-edge pred clamp all killed. GREEN l6
 432/432 / 571,836; l7 108/108 / 98,240; l8 51/51 / 7,774; cli 10/10 /
 281,462; l19 28/28 / 84,029; ctest 21/21 @ 377.44 s; six goldens diff 0;
 27 old .obu + 15 old raws unchanged. Lead-verified at fbd3866: six
 goldens diff 0; 29 .obu + 17 raws clean; ctest -R cli|l7_entropy|
 l8_bitstream 3/3; matrix re-run PASS 39. P4-3b handoff (not started):
 needs l7 writers txfm_partition_context/write_tx_size_vartx/
 txfm_partition_update (entropy_coding.c:4486-4555) + tx-size chain
 (:4620-4750), inter header tx_mode_select=1 (currently hardcoded 0),
 write_modes_b tx-size symbols (:5369-5379); CDFs exist; emit per-TU
 carried eob/txType/coeffs and recon from recon_tmp; re-baseline moves
 B/D/D2/E/E2/F1/F2 (+recons), A/C stay txDepth 0; 9 keyframes + forced
 structural_inter_64* unchanged unless forced path wired. P4-4/P4-6 not
 reached. NEXT: P4-3b (in flight) -> P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 ->
 P5 -> P6 -> P7.
  P4-3b slice 1 c1d6ca4 + slice 2 03c417d landed 2026-12-18 (2026-12-18): l7
  tx-size/txfm-partition writers (maxBlockWide/High, txfmPartitionUpdate/
  Context, writeTxSizeVartx, setTxfmCtxs, getTxSizeContext,
  writeSelectedTxSize, codeTxSizeInter; entropy_coding.c:4427-4762; 2 cases
  / 10,010 assertions; +293 nb; l7 110/110 / 108,250; RED C2039 'TxfmCtx' +
  C3861 'writeTxSizeVartx') + full-RD carried-state emission for artifact B
  (TX_MODE_SELECT header, InterCarriedState carrier, carried skip/txDepth/
  txType/EOB/coeffs, recon rebuilt from emitted syntax + carried dq;
  +317 nb; RED REQUIRE(209 == 236), libdav1d 'Invalid data found', libaom
  'Corrupt frame detected', decoded F1 vs full-RD cb.recon 1,259/6,144
  apart, rebuilt -> 0/6,144). RE-BASELINE: B structural_inter_search64_g32
  .obu 236 B sha EFB41736... -> 209 B sha 54E66FE7...A9ACB26; recon raw
  E5505760... -> 30ABD04D...561DD7; matrix doc B row 236 -> 209; 28 other
  .obu + 16 other raws + 9 keyframes + forced structural_inter_64* + six
  goldens unchanged; dtrace2..9 do not move. GREEN l19 28/28 / 83,975, l8
  51/51 / 7,774, l6 432/432 / 571,836, l7 110/110 / 108,250, cli 10/10 /
  281,462, ctest 21/21 @ 376.93 s; -InterSearch2 64 CONTENT 1:1; matrix
  PASS 39 FAIL 0 SKIP 0. Lead-verified at 03c417d: six goldens diff 0; 29
  .obu + 17 raws clean; B 209 B sha 54E66FE7...; raw 30ABD04D...; ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder 4/4; -InterSearch2 64 exit 0;
  matrix re-run PASS 39. Cumulative P4 non-test src added 2,833 + 293 +
  317 = 3,443 nb. FINDING (recorded, NOT fixed): full-RD cb.recon (dtrace9
  recon pins) != decoder recon on fractional-MV right-column leaves (B
  leaf1 Y 512/1024 + U 192/1024, leaf3 Y 555/1024, all +/-1; leaf1 skip=1
  -> full-RD MD prediction path disagrees with decoder/l19 predictor for a
  32x32 block at x=32 with half-pel MV (0,-36); same MV at x=0 matches).
  Latent since P3-10; own slice (moves recon/costs/decisions + dtrace9/
  dtrace2..8 + artifacts). Committed B raw is decode-side recon; carried
  skip/txDepth/txType/eob/quant are full-RD winner's. HANDOFF: D/D2/E/E2/
  F1/F2 (2x2 V6: heap InterCarriedState[4] -> decideInterGrid2x2,
  txModeSelect=1, assembleTwoFrameTUv6(..., hp); each own re-baseline +
  decode gate); C/C2 (3-frame V5: carrier into compound decision +
  txModeSelect + carried chains); A blocked on TX_64X64 emission-domain fix
  (a3c6 quant 32x32 scan mis-indexed from 64-stride buffer). Not exercised:
  txDepth2 (16 TUs), rect TX, lossless gate. NEXT: D/D2 (in flight) ->
  E/E2/F1/F2 -> C/C2 -> A -> MD-predictor fix -> P4-4/P4-6 ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3b slice 3 68a919d landed 2026-12-18: carried-state emission for the
  remaining 2x2 grid artifacts D, D2, E, E2, F1, F2 with named re-baseline
  (no new emission code: per-driver heap InterCarriedState[4] ->
  decideInterGrid2x2, hp.txModeSelect=1, existing assembleTwoFrameTUv6; +35
  non-test src nb; cumulative P4 3,478 nb). All six fresh streams decoded
  12,288 B on libdav1d and libaom (identical), 0 differing vs rebuilt raw;
  verify_decode4 -InterSearchO/W/G/G2/F/II 64 all exit 0 CONTENT 1:1; matrix
  re-run PASS 39 FAIL 0 SKIP 0 (A-16..A-21 sizes updated); GATE 920,805 B
  diff 0; six goldens diff 0; 23 other .obu + 11 other raws unchanged;
  dtrace2..9 unchanged. RE-BASELINE: obmc 272 B 16CAA0FA... -> 225 B
  477738F3...; warped 301 B 118EB42B... -> 261 B DE381FFA...; gm 1,630 B
  840E1244... -> 962 B 05F29FE3...; gm_rot 1,724 B EC6C177E... -> 1,165 B
  93282BCB...; ifs 234 B 86FAF15F... -> 209 B 4221EFCC...; interintra 323 B
  5D47245B... -> 307 B DCE37900...; recon raws (same lengths): obmc
  AC5561A2...; warped FCCACEE3...; gm 6B672D56...; gm_rot 6CD67F52...; ifs
  C561C2ED...; interintra 8AC78D68...; matrix doc rows A-16..A-21 sizes
  272->225, 301->261, 1630->962, 1724->1165, 234->209, 323->307. RED: E
  962==1630, E2 1165==1724, F1 209==234, F2 307==323; D/D2 same-size pin
  (225 vs 272, 261 vs 301); mutation M1 (D txModeSelect forced 0): D test
  fails CHECK( 0 == 2 ) at test_p2_13_obmc_artifact.cpp:116 (1 failed/6,414),
  mutated stream decodes but F1 differs 2,422/6,144 -> reverted. GREEN: l19
  28/28 / 82,620; full ctest 21/21 @ 379.31 s. Lead-verified at 68a919d: six
  goldens diff 0; 29 .obu + 17 raws clean; new D/D2/E/E2/F1/F2 sizes/shas;
  -InterSearchO/W/G/G2/F/II 64 exit 0 CONTENT 1:1; matrix re-run PASS 39;
  ctest -R cli|l7_entropy|l8_bitstream|l19_encoder 4/4. NEXT: A + C/C2
  single-leaf carried slice (in flight; A and C frame 1 share the single
  64x64 leaf NEWMV (4,-32); C/C2 frame 2 single 64x64 compound leaf;
  TX_64X64 carried quant is in the compact 32x32 token domain: fwdTxfm2d64x64N2
  + handleTransform64x64N2N4 repack, scan32x32, dq 32x32 raster -> expand
  dq 32x32 to 64-stride + invTxfm2dAdd64x64; emit quant via scan32x32 +
  writeBlockCoeffs(TX_64X64)) -> MD-predictor fix slice -> P4-4/P4-6 ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3b slice 4 63f6f4f (2026-12-18): carried-state emission for the
  single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline. All TEN searched
  artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are now carried-state
  TX_MODE_SELECT streams. KEY CORRECTION to the P3-10 handoff note: the
  full-loop TX_64X64 quant is ALREADY in the compacted 32x32 token domain
  (estimateTransformN2 -> handleTransform64x64N2N4 repacks rows 1..31 into
  the first 32x32 indices; defaultScan32x32 reads the 1024 token positions;
  quant/dq are 32x32 rasters), so NO emission-domain fix was needed: expand
  the carried 32x32 dq into a 64-stride buffer for invTxfm2dAdd64x64 and
  emit the carried 32x32 quant with scan32x32 / writeBlockCoeffs(TX_64X64).
  LANDED: decideInterCompoundBlock64 optional trailing InterCarriedState*
  carried (forwarded to decideInterBlock64); A/C frame 1 heap
  InterCarriedState(1) -> decideInterBlock64; C/C2 gridCarried(2) (frame 1
  single-ref, frame 2 compound); fillMultiRefPlan copies decided blk's
  carried quant/dq pointers, eob y/u/v, skip, txDepth into
  InterSearchedMultiRefPlan (C/C2 emit through multi-ref plan whose ClBlk
  is rebuilt from the plan); A assembles with assembleTwoFrameTUv4(...,
  64, 1); C/C2 set h1/h2.txModeSelect = 1; writeSearchedInterLeafSymbols /
  writeSearchedInterMultiRefLeafSymbols take trailing int skip = 0
  (pre-P4-3b direct walks keep 0); pipeline.cpp single-leaf branch
  (lumaB==64): carried state switches from fixed recomputation to symbol
  block with carrySkip, writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0,
  carrySkip, 16, 16) (one txfm_partition symbol 0 for d0/skip=0;
  context-only for skip=1), carried chains unless skip=1, luma TX_64X64
  from coeff_tmp_y/eob.y[0], chroma U then V TX_32X32, recon = wall
  prediction + expanded carried dq inv64/inv32 only where eob > 0; carried
  skip leaf recon = prediction; non-carried path untouched. Tests: A test
  carries decision, dumps P4B_DUMP_A / P4B_DUMP_A_RAW, assembles with
  txModeSelect=1; C test direct-walk frame-1 decision carries full-RD state;
  C/C2 tests gain P2_DUMP_C/C_RAW and P2_DUMP_C2/C2_RAW. CARRIED STATE: A
  and C frame 1 are the same single 64x64 leaf (NEWMV mv(4,-32), pred
  (0,0), drl 0, LAST; shared inter_search64_recon.raw): skip=0, txDepth=0,
  eob y/u/v 466/56/1, cntNz 466. C frame 2: skip=1, txDepth=0, eob 0/0/0
  (50/50 average prediction exact). C2 frame 2: skip=1, txDepth=0, eob
  0/0/0 (DIFFWTD_38 masked-blend prediction exact). C/C2 frame 2 chosen
  decisions unchanged: C candidate 2 (NEAREST_NEARESTMV LAST+BWDREF AVERAGE,
  full cost 440,606); C2 candidate 3 (same mode, comp_group_idx 1,
  COMPOUND_DIFFWTD, mask_type 0, full cost 545,849, fast cost 379,919
  unchanged). FINDING (confirmed, not fixed): old fixed-chain raw was NOT
  the full-RD winner's recon; A/C frame 1 new raw (decode-side recon)
  differs from old raw in 1,999/6,144 bytes; fresh stream decodes 12,288 B
  on libdav1d and libaom (identical), decoded F1 == new raw 0/6,144; C/C2
  F1 decoded == A F1 0 diffs; x=0 prediction parity holds; slice-2
  right-column +/-1 MD-predictor finding stands separately (task-69). G2
  RE-BASELINE (C2 frame-2 source = DIFFWTD_38 blend of carried F1 recon;
  C frame-2 source = average of carried F1 recon): main_rdo.c hybrid
  fixture constants cmp 16/17: C lumaFastDist 3711680/3720592/348496/
  318656/530288/3024288 -> 3679088/3708368/344528/310144/511664/2982720;
  C2 1834576/6279360/348496/654976/249680/1532800 -> 1823280/6243184/
  344528/655696/258288/1559856 and ME candidate mv 0x00040000 (0,4) ->
  0x00040008 (8,4) for candidates 4..6 (NEW_NEARESTMV/NEWMV);
  golden_rdo regenerated expected_rdo.txt: 6,615 lines, 672,981 -> 672,983
  B, sha 53897685...3FDF0F -> CC0AE101...FB57E6; exactly 2 rows changed:
  line 6518 (cmp 16: 6 lumaFastDist + 6 fastCost tokens) and line 6551
  (cmp 17: 6 lumaFastDist + 3 mv + 6 fastCost + 3 fastLumaRate tokens;
  cand 3 fast cost 379,919 and chosen cost 545,849 unchanged); golden_rdo
  reproduces committed file byte-identically; all other goldens diff 0
  (GATE 920,805/442; p2search 60,034/665; p3rd 118,071/1,154; p4hdr
  1,261/13; p4lvl 2,462/52); dtrace2..9 unchanged; 26 other .obu + 14 other
  raws unchanged. RED: fresh TUs vs old goldens A REQUIRE( tuSize ==
  artifact.size() ) values REQUIRE( 194 == 201 ); C REQUIRE( 211 == 218 );
  C2 REQUIRE( 212 == 219 ); first rebaseline run: C test 12 failed
  assertions (6 lumaFastDist + 6 fastCost), C2 test 18 failed (6
  lumaFastDist + 3 mv [262144 vs 262152] + 6 fastCost + 3 fastLumaRate
  [8193->10149, 9785->11741, 4513->6469]); root cause frame-2 source
  built from carried F1 recon while cmp 16/17 hybrid constants frozen on
  old recon; all three fresh streams decoded immediately: A/C F1 12,288 B,
  C/C2 18,432 B, libdav1d == libaom, 0 differing vs rebuilt raw. MUTATION M1
  (A driver): assembleTwoFrameTUv4(..., 64, 0) keeps 194 B TU length; A
  test fails CHECK( (unsigned)tu[i] == (unsigned)artifact[i] ) at
  test_forced_inter_driver.cpp:268 with values CHECK( 0 == 2 ) and
  direct-walk re-assembly CHECK at :395 with values CHECK( 2 == 0 ) (2
  failed / 6,574 assertions); mutated stream decodes (libdav1d exit 0,
  12,288 B) with F1 differing 4,446/6,144 vs committed raw -> reverted.
  RE-BASELINE LEDGER: A obu 201 B E734EBFB...5AC62A5F -> 194 B
  32FA4A99F3BF477E9118F213A34364CA07C57CE83D3CCB809552268BAA15D7E8;
  C 218 B 5EA64EAC...6C82E413 -> 211 B 9C2EE299087A116FFE7144F3A67F825801D06A4C03D8D41A301FE6A93BE7859E;
  C2 219 B 7B137ACD...EB810509 -> 212 B 9A80DB6A80FCBD1611DC67359AD24BF0858AD8399489338C11A7F5926FEC39C2;
  inter_search64_recon.raw 6,144 B B3291E2A...644BBABF ->
  B310184900D2B37039D833E99727F369B04F299D9484245606A27B31B8A3D70E;
  inter_search64_compound_recon.raw F1B7E76B...F64E1D54 ->
  B63A201D23C38A44590C7E0EFF2BC24252BDF98FC38026FE1EE8C96A6D225766;
  inter_search64_masked_recon.raw 1F0D56A4...4A3276A0 ->
  A663B7F4AB74DBB623257209D8AEB718392D8C58322C88916F07811DB1345AC8;
  matrix doc rows A-12 201->194, A-14 218->211, A-15 219->212. GREEN: l19
  28/28 / 82,592 (was 82,620: -28 = A -14 [both TU loops 201->194], C -7,
  C2 -7); l6/l7/l8/cli unchanged; full ctest 21/21 @ 382.52 s;
  verify_decode4 -InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64
  all exit 0 CONTENT 1:1; libaom null decode exit 0 every matrix row; GATE
  920,805 B == out.txt 0 diff; golden_rdo == expected_rdo sha equal.
  Lead-verified at 63f6f4f: six goldens diff 0; 29 .obu + 17 raws clean;
  A 194 B 32FA4A99..., C 211 B 9C2EE299..., C2 212 B 9A80DB6A...;
  raws B3101849.../B63A201D.../A663B7F4...;
  -InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64 exit 0
  CONTENT 1:1; matrix re-run PASS 39 FAIL 0 SKIP 0; ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder 4/4. NB: non-test src +187 added
  (pipeline.cpp +131, forced_inter_driver.cpp +27, inter_emission.h +18,
  inter_emission.cpp +6, inter_decision.h +3, inter_decision.cpp +2); tests
  +67; main_rdo.c 15 changed lines (net 0); cumulative P4 non-test src
  added 3,478 + 187 = 3,665 nb. HANDOFF: P4-3b remaining = MD-predictor
  parity slice (task-69: full-RD cb.recon vs decoder recon on
  fractional-MV right-column leaves; moves dtrace9/dtrace2..8 + likely
  decisions/costs/artifacts), txDepth-2 chains, rect TX, lossless gate;
  then P4-4/P4-6/P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

P4-3c 6f7fde0 (2026-12-18): full-RD recon parity with decode-side recon
  (task-69). The P3/P4 parity gap from 63f6f4f is CLOSED for all ten
  searched artifacts: all 29 dtrace9 recon digests (Y/U/V) now independently
  equal the committed decode-side raw region hashes. ROOT CAUSE: the
  prediction path was ALREADY decoder-conformant (MDS3 prediction ==
  emitted/committed prediction 0/1024 for B leaf1/leaf3; mdpred == committed
  raw for the skip leaf); the bug was what cb.recon carried after the full
  loop - three defects in src/l6_pipeline/md_core.cpp. (1) updateTxCandBf
  (reference product_coding_loop.c:5148-5220) never copies recon from the
  depth-1/2 scratch; the port reads cb.recon as decode-side recon (dtrace9 +
  carried InterCarriedState), so txDepth1/2 winners kept the depth-0 trial
  recon: B leaf3 (BR NEWMV (-26,-32), txDepth1, non-skip) depth-0 residual
  in all four 16x16 quadrants vs decode raw top two only, Y 555/1024 apart.
  (2) full_cost skip/skip_mode adoption (rd_cost.c:1349-1470) zeroes
  coeff/eob state but leaves recon at the non-skip reconstruction, while the
  decoder recon of that syntax is the prediction: B leaf1 (TR NEARESTMV
  (0,-36), skip=1) depth-1 trial had 3 coeffs in TU3 (eob_y[0]=0, cnt=3,
  y_has_coeff=8), full_cost adopted skip; Y 512/1024, U 192/1024 apart.
  (3) TX_64X64 full-loop inverse did not expand the compacted 32x32 dq: the
  landed invTxfm2dAdd64x64 is the 4096 full-raster form (FS5d gap); the
  reference facade inv_transforms.c:2615-2628 compacts; invTransformRecon
  Wrapper passed the compacted dq straight in (same compact token domain as
  P4-3b slice 4, now on the inverse side), so the single 64x64 leaf (A and
  the shared A/C/C2 frame-1) reconstructed Y wrong while U/V TX_32X32
  matched; ENC_MR spatialSseLevel=SSSE_MDS1 reads recon for spatial-SSE
  distortion, so A fullDist/fullCost were wrong too. FIX (md_core.cpp +49/-1
  nb): invTransformReconWrapper:3919 (8-bit TX_64X64 expand compact 32x32 dq
  into a zeroed 64x64 raster before invTxfmAddStagingHb); updateTxCandBf:4597
  (copy chosen depth luma recon into cand_bf->recon; named deviation vs
  reference); fullLoopCore:5448 (after flWriteBackCostCand, reset inter
  recon Y/U/V to pred when block_has_coeff==0; chroma only when
  mds_do_chroma). RED: B oracle (test_forced_inter_driver.cpp, +12 checks;
  each leaf gridCarried[li].reconY/U/V == direct-walk decode-side raw):
  6,626 asserts / 3 failed (leaf1 lumaDiff 512, uDiff 192; leaf3 lumaDiff
  555; x0 leaves 0), GREEN 0/0. A oracle (+3 checks, 64x64 TX_64X64 leaf):
  RED before expansion chosenCost CHECK(96060958 == 90703390) + lumaDiff
  1,610; GREEN 0; A pinned chosenCost refreshed to 90,703,390. MUTATIONS
  killed: M1 drop depth recon copy -> B lumaDiff CHECK(555==0) li3; M2 drop
  skip reset -> B lumaDiff CHECK(192==0), uDiff CHECK(192==0) li1; M3 drop
  64x64 expansion -> A lumaDiff CHECK(1610==0), chosenCost CHECK(96060958 ==
  90703390). RE-BASELINE: dtrace9 Section 19 21 rows changed, net 0 lines
  (row0 A + 20 recon-hash rows: B leaf1 Y 1e385727...->32ac8378..., U
  009f2ae6...->375ab3d8...; B leaf3 Y 3ea422a9...->14055692...; D 6-8; D2
  9/10/12; E 13-16 (leaf2 also U); E2 17-20; F1 22/24 (leaf1 also U,V); F2
  26/28); row0 A: Y 33a7bc95...->0e64a5af..., fullDist 722,080->680,224,
  fullCost 96,060,958->90,703,390, candidate fullCosts 396,358,941->
  366,837,406 and 96,060,958->90,703,390 (chosen/rate unchanged);
  expected_rdo.txt 6,615 lines / 672,983 B, sha CC0AE101...FB57E6 ->
  a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885 (21
  changed lines; golden_rdo reproduces committed file byte-identically).
  ALL 29 .obu + 17 raws BYTE-IDENTICAL to 63f6f4f (9 keyframes + forced
  structural_inter_64* untouched; C/C2 F2 sources unchanged; cmp 16/17
  unchanged); dtrace2..8 unchanged; golden_primitives 920,805/442 sha
  8F022E82... diff 0; p2search 60,034/665; p3rd 118,071/1,154; p4hdr
  1,261/13; p4lvl 2,462/52. GREEN: l19 28/28 / 82,607 (+15 oracle asserts,
  was 82,592); l6 pipeline 432/432 / 571,836 (counts unchanged); full
  ctest 21/21 @ 378.57 s (Lead full run 21/21 @ 383.69 s under concurrent
  P4-6 build); verify_decode4 -InterSearch/-InterSearchC/
  -InterSearchM/-InterSearch2/-InterSearchO/-InterSearchW/-InterSearchG/
  -InterSearchG2/-InterSearchF/-InterSearchII 64 all 10 exit 0 CONTENT
  1:1; matrix PASS 39 FAIL 0 SKIP 0 (matrix doc byte-identical). Lead-
  verified at 6f7fde0: six goldens diff 0 (rdo new sha a1d5f09b...); 29
  .obu + 17 raws clean; ten decode gates exit 0 CONTENT 1:1; matrix re-run
  PASS 39. NB: non-test src +49 (md_core.cpp); tests +67 (one file);
  generator main_rdo.c 21 changed lines net 0; expected_rdo 21 changed
  lines; cumulative P4 non-test src added 3,665 + 49 = 3,714 nb.
  DEVIATIONS: 64x64 expansion in the l6 8-bit wrapper only (HBD TX_64X64
  unchanged, 10-bit unwired; rect 64-dim facades already compacting); port
  cb.recon for skip-adopted blocks is decode-side pred (differs
  intentionally from the reference's internal non-skip recon it never reads
  as decoded output); spatial-SSE cost move confined to the TX_64X64 leaf,
  no decision/rate/artifact byte moved. Pre-existing ungated observation:
  standalone golden_mdcore stdout (binary from 2026-11-15, deterministic)
  differs from expected_mdcore.txt in 20 "una" pool-index rows
  (39543540 vs 441492212); the replay test only checks prc/nic0/mbd/essc
  and passes; left for the generator owner. HANDOFF: next = P4-6 F0 4-frame
  all-intra session loop + slot table + RPS header + multi-frame stream/CLI
  (in flight; task-72) -> F1 low-delay P -> P4-4 multi-tile -> P4-7 RA ->
  P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
    P4-4 5649b5a (2026-12-18): uniform multi-tile keyframes + tile config
  validation + tile_info/tile-group OBU walk (task-76; on 00f0455 docs-p4b,
  anchored on 4c8d63b code). 24 files +2,185/-65. NEW artifacts:
  structural_keyframe_128x128_tiles2.obu 4,278 B sha
  50b51a9f06b71d052d4e66e2392feaa9e9a7da7c2db3ec8aff3f847d84b3a2ce (128x128
  4:2:0 q100, 2x1 tiles = two 64x128 tiles; cols_log2=1/rows_log2=0; tile id
  1; 2-byte minus1; one 2-byte LE prefix) + keyframe_128x128_tiles2_recon.raw
  24,576 B sha 292a46efcb6edcafd32e10064c5a6b5a3bc52dd42d2fe45302deffdc3b8b8c8f;
  structural_keyframe_256x128_tiles4.obu 8,643 B sha
  fde30fbbf20f10e40482c4093db2db764699f9a55f3343ee289d6c4546c7a7ef (256x128
  4:2:0 q100, 2x2 tiles = four 128x64 tiles; cols_log2=1/rows_log2=1; tile id
  3; 2-byte minus1; three 2-byte LE prefixes) +
  keyframe_256x128_tiles4_recon.raw 49,152 B sha
  85b9a83ac869d5ea744adce6ab577d117169d77c124d788bb76d40bd89f17058; totals
  33 .obu + 21 raws; git diff 4c8d63b 5649b5a -- goldens = ONLY the 4 new
  binaries (all 31 prior .obu + 19 prior raws byte-identical);
  expected_primitives.txt untouched. BUILD: StreamConfig.tileColsLog2/
  tileRowsLog2 + FrameConfig same pair as per-frame override (-1 = cfg) +
  Av1GpuCfg tail tile_cols_log2/tile_rows_log2 (additive, ABI 0.4.0) +
  CLI --tiles CxR (power-of-two; 1x1 == single-tile path; 0/0 unchanged).
  validateTileConfig port of get_tile_limits (:2450-2467) + set_tile_info
  clamps + uniform count: 4096-px tile width, 2304-SB tile area/min-tiles,
  64x64 grid, 128 tiles; requested pair must equal effective; non-pow2
  uniform layouts refused. l7 C3 tiles driven with effective log2 + per-tile
  sizes; write_tile_info bits: uniform flag, cols/rows unary, tile id (cnt-1
  over cols+rows bits), 2-bit tile_size_bytes_minus_1 from max NON-LAST tile
  size. OBU reference packetizer OBU_FRAME single tile group
  (svt_aom_write_frame_header_av1 :3843-3918): frame header + [1-byte tile
  group header 0x00 when >1 tile, flag 0] + raster tiles, non-last size-1 LE
  prefixes in (minus1+1) bytes, last raw; no separate OBU_TILE_GROUP; the
  1-tile assembleFrameObu/Tu cases refuse effective tile count != 1. l6
  keyframeUniformTiles + encodeFrameKeyframeTilesQ: full-SB tile surface W/H
  multiples 64 <= 4096; per-tile writer, fresh default EcFrameContext,
  tile-local pAbove/pLeft + NA resets, tile-relative prediction availability
  (hasTop/hasLeft vs tile origin). Session/CLI encodeKeyframeTilesGrid +
  assembleLegacyTiles: multi-tile is single-frame still-picture only
  (gop_size==1, W/H multiples 64); F0/F1 with tiles refused at create;
  --tiles with multi-frame y4m/--gop exits 4. New golden_p4tile
  expected_p4tile.txt 8 rows / 9,934 B sha
  387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331 (1-byte vs
  2-byte prefix arms, 255/256 boundary, last-tile exclusion, 1x2/2x1/2x2,
  192x128 odd-SB). RED: compile C2039/C3861 (validateTileConfig/
  assembleFrameTilesTu; keyframeUniformTiles) + l8 golden-missing runtime
  RED. MUTATIONS: M1 big-endian tile-size prefix -> l8 replay 12 failed
  (CHECK(143==1) etc); mutated CLI stream still 4,278 B, libdav1d AND
  libaom both drop frame 0 B exit 69 ("Invalid data found"); M2 leaf64
  hasLeft=px>0 -> l6 tile 1 REQUIRE(2367==2365); mutated stream decodes
  24,576 B but decoded recon differs 12,040/24,576 bytes, first at offset 64
  (tile boundary). GREEN: l8 57/57 / 11,290 (was 54/54/7,947); l6 436/436 /
  880,405 (was 434/434/571,999); cli 17/17 / 539,150 (was 15/15/357,214);
  full ctest 21/21 @ 382.70 s. DECODE: -Tiles2 64 / -Tiles4 64 exit 0, 3
  CONTENT 1:1 each ("TILES2 CONTENT 1:1: 128x128 2 tile columns (2 tiles)
  (Y, U, V) all byte-exact"; "TILES4 CONTENT 1:1: 256x128 2x2 tiles (4
  tiles) (Y, U, V) all byte-exact"); ffmpeg 8.0.1 libdav1d 24,576/49,152 B =
  1 frame yuv420p 0 differing; libaom-av1 identical 0 differing; ffprobe av1
  128x128/256x128 yuv420p 1 frame; matrix PASS 52 FAIL 0 SKIP 0 (A 25 /
  B 24 / ST 3; new A-24/A-25 + 5 B rows); matrix doc regenerated;
  golden_mdcore unchanged pre-existing 20-row ungated mismatch. GOLDENS:
  NINE diff 0 - primitives 920,805/442 sha 8F022E82...; rdo 672,983/6,615
  sha a1d5f09b...; p2search 60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13;
  p4lvl 2,462/52; p4rps 233/6 d553e50c...; p4rps_f1 435/11 624b924b...; NEW
  p4tile 8 rows / 9,934 B sha 387accfb.... Lead-verified at 5649b5a: nine
  goldens diff 0; 33 .obu + 21 raws clean; new obu/raws sizes/shas;
  -Tiles2 64 / -Tiles4 64 exit 0 3 CONTENT 1:1 each; matrix re-run PASS 52
  FAIL 0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 381.10 s (Lead full run; author's clean run 382.70 s). NB: non-test
  src +663 + CMake +5 + tools/cli 53 = 721; tests +731; generator +251;
  tools +186; matrix doc +10/-2; design doc +201; total +2,185/-65;
  cumulative P4 non-test src 4,888 + 663 = 5,551 nb. DEVIATIONS:
  multi-tile keyframes only (full-SB, uniform power-of-two, single still
  picture, existing forced all-NONE/recursive keyframe tree, 8-bit,
  420/mono, q1..255); F0/F1 with tiles refused; no separate OBU_TILE_GROUP,
  no multiple/non-uniform tile groups, large_scale_tile 0; non-pow2 layouts
  refused (192x128 4 cols, 1280x720 3/4/8 col or 3 row logs); partial-edge
  frames stay single-tile; prefix arms 2/3 ported but not exercised (1/2 +
  255/256 boundary + last-tile exclusion pinned); 4096x4096/4096x2560 only
  validateTileConfig unit-tested. HANDOFF: P4-9 lossless (task-78 in flight)
  -> P4-10 HBD -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7.
    P4-9 7f88cd6 (2026-12-18): keyframe lossless - coded_lossless q0 header +
  ONLY_4X4 4x4 WHT walk + per-TU 4x4 intra prediction (task-78). Plus
  Lead-found generator UB fixup e0c4edc (composition.c +3/-4; design +24).
  NEW artifacts: structural_keyframe_lossless_64.obu 601 B sha
  1c3c04664d8d4ad0b6d271c5624b99541e062f5fe8ea007c8dac29cbafb0364a +
  keyframe_lossless_64_recon.raw 6,144 B sha
  5a2b2f658642ac57bc08843e2cf92c1643cc90eeaf34c8f87217f439580a22f7 (64x64
  CS4 4:2:0; recon == source); structural_keyframe_lossless_128.obu 9,884 B
  sha 815e9e3a0236079130cdf9d1f13981abf0ba49c008b3c9d8c0788e797013d860 +
  keyframe_lossless_128_recon.raw 24,576 B sha
  efc717cd00f39909c9bb9bbfa09d908884599056873ed0290077c4979d51f9ec (128x128
  grid 4:2:0, --qp 0; recon == source); structural_f0_lossless_2frame.obu
  3,134 B sha ebc30cc909ded0ea04e9713cb6f49c8f60ba8528b4737f8fa9ed34f28d378615
  + f0_lossless_2frame_recon.raw 12,288 B sha
  c8e23c742566300c42f9634ed2d31629274189abcdbcf16272a28e78679ffc08 (F0 2-frame
  all-intra: f0 CS4 64x64, f1 grid 64x64; still_picture=0; recon == 2 source
  frames); totals 36 .obu + 24 raws; git diff 5649b5a e0c4edc -- goldens =
  ONLY the 6 new binaries (all 33 prior .obu + 21 prior raws byte-identical);
  expected_primitives.txt untouched. BUILD: qp 0 / --lossless = coded_lossless
  + all_lossless q0 header + ONLY_4X4 4x4 WHT keyframe walk over the forced
  tree; 64x64 CS4 and 128x128 grid keyframes + F0 2-frame all-intra; 64x64
  mono walked; refused: lossless low-delay P (--gop), lossless multi-tile,
  non-multiple-of-64; --lossless + --qp N!=0 exit 2. No l7 header source
  change (existing quantization/uncompressed-header path already writes
  base_q_idx 0, zero delta_q bits, qm 0, segmentation 0, no
  delta_q_present/loopfilter/cdef/restoration/tx_mode bit, reduced_tx_set 1).
  l6: losslessTx4x4 = reference 4x4 WHT (transforms.c:3385-3421, UNIT_QUANT_
  FACTOR /4, transposed out) + scan EOB; q0 dequant 4 -> levels = fwht^T/4;
  losslessRecon4x4 eob 1/16/0 paths; encodeKeyframeGridLeaf64 lossless
  branch: partition NONE, skip 0, kf DC, uv DC cfl 0; luma 256 4x4 TUs
  raster, then all U 64, then all V 64 (dav1d recon_b_intra pl=0 then 1);
  writeBlockCoeffs TX_4X4, BLOCK_64X64 luma / BLOCK_32X32 chroma,
  base_q_idx 0, no tx-size/tx-type symbols; encodeFrameKeyframeGridQ
  trailing int lossless=0 default; av1_gpu_enc qp0 uses generic grid walk
  (pinned walk qp!=0). KEY FINDING: lossless ONLY_4X4 intra prediction runs
  PER 4x4 TU from CURRENT reconstructed neighbours (incl. earlier TUs of the
  same 64x64 block), TU-relative availability; chroma same; emitLossless4x4TU
  builds 4x4 DC/UV_DC pred at each TU from recon above/left/aboveLeft in
  place; encoder recon stays byte-exact source. New golden_p4lossless
  expected_p4lossless.txt 2,428 B / 14 rows = 6 q0 header cells + 8 WHT rows
  (wht4x4_0..7: 16 src, 16 pred, 16 levels, eob, 16 recon) sha
  9338ef8dab6b7b74223b0618a1a53c6a209129880a4cad41226c900c76d22e11. RED:
  compile C2660 encodeFrameKeyframeGridQ 20 args; C2039 losslessTx4x4/
  losslessRecon4x4/keyframeLosslessGeometryValid; runtime first interleaved
  U/V per-TU encoder: libdav1d 64 diff 4,064/6,144 first 4, libaom "Corrupt
  frame detected"/"Failed to decode tile data" exit 69 0 B; U-then-V order:
  both exit 0, libdav1d diff 3,024/6,144 and 24,407/24,576 first 4 (both
  decoders agree; predicted content diverged); isolated TU probes
  (llt0/llt1/llt16/llt88/llt60) exposed per-TU intra prediction; per-TU pred
  fix -> 0 diff. MUTATIONS: M1 (l7 coded_lossless tx_mode gate removed ->
  extra header bit): l8 P4-9 REQUIRE(gotN == n) 21 == 20, delta 2 vs 3 (2
  failed); M2 (l6 WHT /4 removed): l6 P4-9 2 failed cases / 131 assertions
  (golden levels + recon diffs up to 4,066/4,096 B). GREEN: l8 59/59 /
  11,446; l6 439/439 / 880,835; cli 20/20 / 684,419; full ctest 21/21 @
  378.26 s (author clean); decode gates -Lossless64 64 / -Lossless128 128 /
  -LosslessF0 64 exit 0, 3 CONTENT 1:1 each ("Y/U/V == source"); ffmpeg
  8.0.1 libdav1d AND libaom-av1 exit 0, 0 differing bytes on every
  plane/frame (64: 6,144 B; 128: 24,576 B; F0: 12,288 B); matrix PASS 61 FAIL
  0 SKIP 0 (A 28 / B 30 / C 3; new A-26..A-28, B-25..B-30 appended; matrix
  doc 94 lines / 26,993 B sha db6c42e4...; F1 45 -> P4-4 52 -> P4-9 61);
  P4-8 stale test_cli qp0 expectations updated in 7f88cd6 (qp0 64x64 now
  exit 0; -1/256 create errors). GOLDENS: TEN diff 0 at e0c4edc - primitives
  920,805/442 sha 8F022E82...; rdo 672,983/6,615 sha a1d5f09b...; p2search
  60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps
  233/6 d553e50c...; p4rps_f1 435/11 624b924b...; p4tile 9,934/8 387accfb...;
  NEW p4lossless 2,428/14 sha 9338ef8d.... Lead-verified at e0c4edc: ten
  goldens diff 0 after clean rebuild; 36 .obu + 24 raws clean; new
  artifacts/shas; -Lossless64 64 / -Lossless128 128 / -LosslessF0 64 exit 0
  3 CONTENT 1:1 each; libdav1d/libaom 0 differing; matrix re-run PASS 61
  FAIL 0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 382.29 s at 7f88cd6
  (Lead full run). GENERATOR UB FIXUP (Lead-found; must stay recorded):
  committed golden_p4lossless at 7f88cd6 was nondeterministic / UB - both
  WHT eob loops in composition.c svtd_p4lossless_drive did lv[q] = buf[q]/4;
  if (lv[scan[q]] != 0) eob = q+1; with lv raster-ordered and scan[q] a
  raster index, so scan[q] > q read uninitialized lv[scan[q]] (e.g. q=2,
  scan[2]=4 reads lv[4]). Author's run got zero stack and saw diff 0;
  Lead's clean rebuild produced 2,429 B / 4 Compare-Object diffs (wht4x4_0
  eob 10 then 11 across runs; wht4x4_1 src[0]=130 vs 129,
  lv={1,0,0,0,1,0,0,0,1,0,0,0,1,0,0,0} vs {1,0,...,0}). e0c4edc (+3/-4)
  populates all 16 lv entries first then computes eob over initialized
  levels (both loops); expected_p4lossless.txt NOT regenerated (sha
  9338ef8d...). Verified: clean rebuild, 6 consecutive runs byte-identical
  to expected; scratch dirty-stack harness (build/p4tmp/red_p4lossless.c,
  not committed) with 0xA5 and 0x5A fills byte-identical after fix; all ten
  goldens diff 0; ctest 21/21 @ 379.78 s; pattern scan: only these two loops
  use lv[scan[q]]; design note +24 records fixup and supersedes the earlier
  "ten goldens diff 0" claim in the task-78 report. NB (corrected forward from docs-p4b measured pass;
  supersedes the 5,795 figure): non-test src +216 added (l20 29, l6 187) +
  CMake +6 + CLI +20 = 242; tests +623; generator +290 + fixup +3/-4; tools
  +225; matrix doc +12/-2; design +153/+141; cumulative P4 non-test src
  5,551 + 216 = 5,767 nb (5,793 incl CMake+CLI; the earlier 5,795
  double-counted +244). DEVIATIONS:
  full-RD lossless inter (--gop) NOT wired (low-delay P qp0 refused; F0
  multi-frame lossless works); lossless multi-tile refused; lossless
  restricted to full-SB multiple-of-64 keyframes (no lossless partial edges,
  no 16x16/8x8 lossless leaf partition, no committed lossless mono
  artifact); qindex 0 + 8-bit only; HBD lossless, RC lossless, lossless
  film-grain/restoration remain open (P4-10/P4-12/P5/P6/P7). HANDOFF:
  P4-10a 10-bit keyframe (task-80 in flight) -> P4-10b 10-bit inter ->
  P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7.

  P4-6 F1 4c8d63b (2026-12-18): 4-frame low-delay P multi-frame session
  (task-74; first inter frames through the session/CLI). 34 files (28
  modified + 6 new: 2 tests, 2 goldens, main_p4rps_f1.c +
  expected_p4rps_f1.txt). NEW artifact structural_f1_4frame.obu 267 B sha
  14fe323bec28c850b38e6016899a7e5ab66d72198540b3e7829f49f80e162d95 (TU0
  165 = TD+SPS+OBU_FRAME key hdr 6 + tile 143; TU1 29; TU2 48; TU3 25) +
  f1_4frame_recon.raw 24,576 B = 4x6,144 B sha
  6cd601cedaff1f49b04fe0656e01d04cc991c832c501e77c86cd4021aa471a70 (frame 0
  recon == F0 frame-0 recon; frame 1 recon == artifact A's committed raw);
  totals 31 .obu + 19 raws; git diff 8e85786 4c8d63b -- goldens = ONLY the
  two new F1 binaries (all 30 prior .obu + 18 prior raws byte-identical).
  DECISIONS: f1 NEWMV (4,-32) fullCost 90,703,390 / lumaDist 680,224 / rate
  54,982 txDepth 0 (== dtrace9 A row 0); f2 NEWMV (-30,32) 43,329,824 /
  261,088 / 149,916 txDepth 1; f3 NEWMV (2,-32) 31,387,612 / 220,992 /
  46,903 txDepth 0. FINDINGS/BUILD: (1) CDF counter reset mandatory: the
  reference resets cdf[nsymbs] counters before saving a reference frame's
  FRAME_CONTEXT (packetization_process.c:764) and reloads that state for
  primary_ref != NONE (ec_process.c:104-111); carrying adapted CDFs without
  resetting counters failed tile decode. Ported resetEcFrameContextCounters
  (l7 entropy) and resetInterFcCounters (l7 inter symbols) - InterFc is a
  separate carrier from EcFrameContext, so both are carried (keepCdfState +
  interCdfBeginFrame/EndCarryFrame); non-carry frames explicitly clear
  loadSavedInterFc so same-process A..F2 rebuilds never pick up a prior F1
  frame's CDF state. (2) Frame 2 chose txDepth 1 (four 32x32 luma TUs) on
  the single 64x64 leaf; pre-F1 emission hardcoded depth 0
  (assert(carryTxDepth == 0)); single-leaf carried emission extended to
  txDepth 0/1/2; prior artifacts unchanged. (3) F1 session surface ONLY:
  gop_size > 1 (64x64, 4:2:0, 8-bit, qp 100, 30 fps, level 0, SPS max <=
  64x64; other configs refused at create); --gop N (2..255); without --gop
  multi-frame stays F0 and single-frame stays legacy; slot table minimal for
  single-ref LD-CQP (LAST recon + carried CDF + DPB pocs + PdCtx); GM
  identity, single tile, no show_existing. RED: l6 compile C2660/C2039; l8
  compile C2039; l19 compile C2039/C2065/C2146; runtime l19
  artifact-missing REQUIRE. MUTATIONS: M1 primary_ref always 7 -> l6 3
  failed (CHECK(7==0)), l19 artifact differs; M2 drop carried CDF -> 268 B
  stream, libdav1d 18,432 B / diff 8,389, libaom 6,144 B then rejects, l19
  REQUIRE(268==267); M3 drop counter reset -> 268 B stream, both decoders
  6,144 B then reject, l19 REQUIRE(268==267); M4 force carryTxDepth 0 -> 252
  B stream, libdav1d 24,576 B / diff 1,832 (f2 1,216, f3 616), l19
  REQUIRE(252==267). GREEN: l6 434/434 / 571,999; l7 111/111 / 108,338; l8
  54/54 / 7,947; l19 30/30 / 145,210; cli 15/15 / 357,214; full ctest 21/21
  @ 381.63 s (Lead full run 21/21 @ 382.57 s). DECODE: verify_decode4 -F1LowDelay 64 exit 0, 13 CONTENT 1:1
  checks, "F1 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact";
  ffmpeg libdav1d 24,576 B = 4 frames 0 differing on all 12 planes vs
  f1_4frame_recon.raw; -c:v libaom-av1 identical 24,576 B 0 differing;
  libaom null-decode exit 0; ffprobe 4 frames; matrix PASS 45 FAIL 0 SKIP 0
  (A-23; B-06/B-07 F1 CLI .obu/.ivf; old B-06..B-17 renumbered B-08..B-19; matrix has B-01..B-19);
  matrix doc regenerated. GOLDENS: EIGHT diff 0 - primitives 920,805/442 sha
  8F022E82...; rdo 672,983/6,615 sha a1d5f09b...; p2search 60,034/665; p3rd
  118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps 233 B/6 rows sha
  d553e50c...; NEW golden_p4rps_f1 expected_p4rps_f1.txt 435 B / 11 rows sha
  624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db.
  Lead-verified at 4c8d63b: eight goldens diff 0; 31 .obu + 19 raws clean
  (goldens diff vs 8e85786 = only the two new F1 binaries); F1 obu 267 B
  14fe323b..., raw 24,576 B 6cd601ce...; -F1LowDelay 64 exit 0 13 CONTENT
  1:1; matrix re-run PASS 45 FAIL 0 SKIP 0 (matrix doc clean). NB: non-test
  src +767 + tools/cli 30 = 797; tests +778; generator +202; tools +109;
  CMake +6; matrix doc +18/-14; design doc +171; cumulative P4 non-test src
  4,121 -> 4,888 nb. DEVIATIONS: F1 surface bounded as above; slot table
  minimal; GM identity; single tile; no show_existing; golden_mdcore 20-row
  observation pre-existing/ungated/unchanged. HANDOFF: next = P4-4
  multi-tile (in flight; task-76) -> P4-7 RA -> P4-9 lossless -> P4-10 hbd
  -> P4-12 RC -> P5 -> P6 -> P7.

  P4-6 F0 8e85786 (2026-12-18): 4-frame all-intra multi-frame session
  (task-72; first real multi-frame encode path). 23 files +1,441/-160.
  NEW artifact structural_f0_4frame.obu 658 B sha
  ad6a430a6ac5497d3d126bdf7d2d17008ef7407e603c796b61718cfe25668915 (4
  all-intra KEY_FRAME TUs, each TD + SPS + OBU_FRAME with the SPS repeated
  per KEY_FRAME; TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3
  165/143) + f0_4frame_recon.raw 24,576 B = 4x6,144 B sha
  e80e464293a7f5d149dedc9a996cd7fe86eab0b66a9476a41cf20e8c32ea3a39; totals
  now 30 .obu + 18 raws; all 29 prior .obu + 17 prior raws byte-identical;
  expected_primitives.txt untouched. PORT: l6 RpsHeaderState + rpsHeaderState
  (pd_driver.h:459/:472, pd_driver.cpp:2733) projects RPS output -> header
  state (allintra KEY_FRAME: refresh 0xFF, is_ref 0, ref lists 0, show_frame
  1 / has_show_existing 0, primary_ref PRIMARY_REF_NONE 7, ref_dpb_index 0);
  l8 assembleFrameTu (stream_writer.h:160, stream_writer.cpp:373) = TD +
  [SPS on KEY_FRAME] + OBU_FRAME; assembleStream untouched (P4-1 cells +
  legacy single-frame byte-identical); l19 f0FourFrameSources +
  encodeF0FourFrame (forced_inter_driver.h:371/:373, .cpp:1692/:1723): 4
  CS4-derived frames (base, down, right, down+right), pinned 64x64 keyframe
  walk, fresh default CDFs per KEY_FRAME, per-frame RPS -> FrameConfig -> TU;
  session/ABI (av1_gpu_enc.cpp + header): gop_size==1 legacy single-frame
  still_picture=1 unchanged; gop_size==0 multi-frame all-intra (send queues
  one TU, receive one TU/frame with pts then AGAIN until flush
  send_frame(NULL,NULL,NULL,NULL,0) then EOF; send after flush = STATE; recon
  = last sent frame; version stays 0.4.0); gop_size>1 refused until F1;
  CLI: N>1 y4m -> multi-frame (was exit 4), single-frame path unchanged
  byte-identical, .obu concat TUs, .ivf one frame/TU frameCount N (738 B =
  32+4x12+658), --recon per-frame concat. ORACLE: new golden_p4rps
  (tools/golden_gen/main_p4rps.c) -> expected_p4rps.txt 233 B / 6 rows sha
  d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf: sps 0a
  09 00 00 00 02 af ff 98 30 21 (still_picture=0, level derived 2.0), fhdr
  10 d9 00 00 00 40 (no primary_ref/refresh_mask bits), 4 rps rows
  "rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0". RPS rows are a PURE ORACLE
  from the pinned reference table (named fallback; static
  av1_generate_rps_info not extracted as compiled SVT). Replayed by
  test_p4_6_rps.cpp (80 asserts), l8 P4-6 SPS/header (22) + assembleFrameTu
  composition (12 00+sps+32 08+fhdr+de ad), l19 F0 (25,346 asserts:
  TU==artifact, recon==raw, 4 TUs structurally parsed), CLI C ABI + 4-frame
  y4m. RED: compile C2039 'RpsHeaderState', C3861 'rpsHeaderState'; C2039
  'assembleFrameTu'; l19 REQUIRE(readFileBytes("...structural_f0_4frame.obu"))
  -> false (5 asserts: 4 passed/1 failed); prior tree rejected two-frame y4m
  with exit 4. MUTATIONS: M1 refresh mask 0xFF->0x01 l6 8 failed/80
  (CHECK(1 == 255) x4 frames x2 sites); M2 SPS still_picture forced 1 l8
  CHECK(16 == 0); M3 no SPS on KEY_FRAME l8 REQUIRE(12 == 23); M4 gop_size 0
  refused cli 2 cases fail (enc nullptr, 4 != 0); M5 CLI forces gop_size 0
  for single-frame existing CLI 64x64 gate fails CHECK_EQ(0,16) obu byte 2 +
  IVF byte 44+i (2/386); all reverted. GREEN: l6 433/433 / 571,916 (+80); l8
  53/53 / 7,823 (+2 cases/+49); l19 29/29 / 107,953 (+1/+25,346); cli 12/12
  / 307,431 (+2/+25,969); full ctest 21/21 @ 379.07 s. DECODE:
  verify_decode4 -F0AllIntra 64 (renamed from -F0: PowerShell $f0 collides
  case-insensitively with frame-0 plane arrays; first attempt broke 6 inter
  rows and was fixed) -> ffmpeg libdav1d 4 frames = 24,576 B, 12/12 planes
  CONTENT 1:1, "F0 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all
  byte-exact", exit 0; libaom-av1 null decode exit 0 (A-22) + content decode
  0 differing; ffprobe nb_read_frames=4; matrix PASS 42 FAIL 0 SKIP 0 (A 22
  / B 17 / C 3; A-22 + B-04 cli_f0_4frame_obu artifact-identical + B-05
  cli_f0_4frame_ivf); matrix doc regenerated +18/-14. Lead-verified at
  8e85786: seven goldens diff 0 (incl. p4rps 233 B/6 rows sha d553e50c...);
  30 .obu + 18 raws clean; F0 obu 658 B ad6a430a..., raw 24,576 B e80e4642...;
  -F0AllIntra 64 exit 0 12/12 planes CONTENT 1:1; matrix re-run PASS 42 FAIL
  0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 382.22 s. NB: non-test src
  +407 (pd_driver.h 20, pd_driver.cpp 25, stream_writer.h 8, .cpp 23,
  forced_inter_driver.h 19, .cpp 116, av1_gpu_enc.cpp 162, header 34);
  tools/cli +69; tests +473; generator +63 +6 rows; tools +146 (verify_decode4
  66, matrix 80); CMake +4; matrix doc +18/-14; cumulative P4 non-test src
  3,714 + 407 = 4,121 nb (CLI +69 more); design section +207 lines.
  DEVIATIONS: pure-oracle RPS (named fallback); only 64x64 4:2:0 F0
  committed (session/CLI work for any supported geometry, uncommitted);
  all-intra only, every frame KEY_FRAME (no INTRA_ONLY mode, no inter; F0
  slot table trivial since each keyframe refreshes all 8 slots/resets
  ref-mgmt - no cross-frame DPB reuse exercised); inter primary-ref selection
  is P4-5/F1; RPS recomputed per frame with fresh PdCtx; CLI bad-input
  two-frame expectation 4->0; gop_size 4 still refused. HANDOFF: next = F1
  low-delay P (4-frame P with refresh mask, inter RPS/slot wiring,
  primary-ref from frame context, searched inter through session/CLI; in
  flight; task-74) -> P4-4 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10
  hbd -> P4-12 RC -> P5 -> P6 -> P7.
