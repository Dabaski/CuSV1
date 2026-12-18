# P2/M2 design: searched motion estimation and inter modes (2026-12-17)

Status: design only; no source edited; uncommitted deliverable for Lead review. Base: HEAD `bfe69f1`
(M1-a4b is in flight on l6/l19/l8/golden_gen; a4c is being designed separately). Owned write:
this file only. Sources read: `docs/production_program_2026-12-17.md` (:142-174), `docs/gap_itemization_2026-12-17.md` (:81-129 A3, :130-169 A4, :292-320 sec 4), `docs/todo.md`
(:5949-6236 USER DIRECTION 2026-12-17), `docs/m1_a4_design_2026-12-17.md` (:433-487 a4b/a4c), and the live tree: `src/l5_motion`, `src/l6_pipeline`,
`src/l16_rdo`, `src/l17_inter`, `src/l19_encoder`, `src/l7_entropy`, `tools/golden_gen`, and the pinned reference `third_party/SVT-AV1/Source/Lib/Codec` (post-4.2.0 snapshot). Every
existence/absence claim below was checked by grep or span read on the live tree; every reference
`file:line` claim is a read of the pinned tree. "Reference nb" is non-blank lines, inclusive span, same
rule as coverage.

## 0. Verdict, and five corrections to the brief and gap list

P2 turns the M1 forced inter block into a block whose MV, reference, inter mode and inter tools
are chosen by the reference's own search primitives. It is not "wiring": the A3 itemization is a
floor, not a ceiling, and the P2/P3 boundary has to be drawn inside A4 and inside A5. Measured
corrections:

1. **One listed A3 item is already landed under a renamed port symbol.** `svt_aom_highbd_blend_a64_hmask_16bit_c`
   (inter_prediction.c:2511-2531, 17 nb, gap :100) is `highbdBlendA64Hmask16bit` at `src/l17_inter/enc_prediction.cpp:760-773` (Vmask twin :744-758, A3G4);
   absent from src only because the port renames. Effective unported listed A3: 1,986 nb, not
   2,003.
2. **A3 has unlisted P2 dependencies (+122 nb measured).** `calc_target_weighted_pred`
   (enc_inter_prediction.c:1755-1819, 56 nb) is unported and called by `svt_aom_obmc_motion_refinement`
   (mode_decision.c:2255); `intra_luma_prediction_for_interintra` (enc_intra_prediction.c:658-716, 55 nb) + `svt_aom_precompute_intra_pred_for_inter_intra` (:719-730, 11 nb)
   are unported and called by `md_encode_block` (product_coding_loop.c:9371). Unported A3 total is about 2,108
   nb: 1,866 for P2 (listed 1,744 + unlisted 122) + 242 hbd for P4.
3. **A4's 8,595 is a floor (+934 nb unlisted measured).** The composition (gap :146) sums
   exactly to 4,736 for product_coding_loop.c but omits `full_loop_core` 183
   (product_coding_loop.c:6772-6962), `full_loop_core_pd0` 523 (:5891-6468), `full_loop_core_light_pd1` 153 (:6473-6632) - 859 nb,
   parked by name at `src/l6_pipeline/md_core.h:793-809`; `calc_scr_to_recon_dist_per_quadrant` 50 (:7980-8033); `svt_aom_coding_loop_context_generation` 19 (rd_cost.c:1475-1494); `product_coding_loop_init_fast_loop` 6 (:958-964,
   parked at `src/l6_pipeline/coding_loop_helpers.h:10-25`). A4 unported >= 9,529 nb.
4. **The inter rate-table fill is parked inside a ported function and not counted as a gap
   body.** `svt_aom_estimate_syntax_rate` (md_rate_estimation.c:76-364) is ported for the intra arm only (`src/l16_rdo/rate_est.cpp:1047-1049`: "the inter
   block :270-363 is PARKED"); the inter block is 90 nb. G2 compiles with all four inter CONFIG
   forks forced to 0 (`tools/golden_gen/rdo_shims.h:64-78`) and calls it with `is_i_slice = true` only (`tools/golden_gen/main_rdo.c:232`). The pinned reference passes `is_i_slice = (pcs->slice_type == I_SLICE)`
   (md_config_process.c:318-319, enc_dec_process.c:2797-2798, :2890-2891), so the inter block is
   live for every inter frame; the shim comment's premise ("the SVT call sites pass true") is
   false for non-I slices.
5. **`md_rate_estimation.c`'s 449 nb (update_stats family) is mostly P3/P4.** `svt_aom_update_stats` runs from the EncDec loop under
   `CONFIG_ENABLE_MD_CDF_UPDATE=1` (coding_loop.c:1732; non-RTC default 1, `third_party/SVT-AV1/Source/API/EbConfigMacros.h:249-250`), only when `bypass_encdec == 0` (8-bit M0-M2;
   enc_mode_config.c:8494-8502). The M1 seam is the `bypass_encdec == 1` cell; P2 builds on that cell and the
   frame-start rate tables (`init_frame_rate_tables`).

## 1. Scope: searched ME parity at the reference call points

### 1.1 Reference decision spine (per 64x64 block, default full-RD path)

- ME: `svt_aom_motion_estimation_b64` (motion_estimation.c:2888-2963): `init_me_hme_data` -> `me_static_b64_bypass` -> `hme_b64` -> `integer_search_b64` -> candidate arrays -> `compute_distortion`
  -> `perform_gm_detection` (:2636-2735), writing `me_results`.
- MD (`md_encode_block`, product_coding_loop.c:9262-9630): `read_refine_me_mvs` (subpel tree via `md_subpel_search` :2462-2578) -> `generate_md_stage_0_cand`
  (mode_decision.c:3634-3745, inter injectors :2517-2957) -> `md_stage_0`/`fast_loop_core` (fast cost `svt_aom_inter_fast_cost`,
  product_coding_loop.c:1283-1284) -> `md_stage_1/2/3` (full-loop cost: `full_loop_core`, TX search) -> `svt_aom_product_full_mode_decision`
  (mode_decision.c:3882-4112) -> blk signals.
- Emission: `write_modes_b` inter branch (entropy_coding.c:5114-5403): skip_mode/skip/is_inter/refs/inter
  mode/drl/mv/motion mode/inter-intra/compound group+idx+mask type/mb interp filter/residual.

The port has landed the ME/HME inner drivers, the MD stage walkers, the fast loop, the candidate
injectors, the inter symbol writers and almost all of the prediction side (`src/l6_pipeline/md_core.h:434-813`, `src/l16_rdo/md_inject.h:110-520`, `src/l17_inter/enc_prediction.h:401-613`).
Missing: the search arithmetic (subpel trees, OBMC subpel, refinement drivers), the ME entry +
GM estimation, the inter cost tables and fast cost, the inter part of `md_encode_block`/`product_full_mode_decision`, and the full-loop
RD cost that P3 owns.

### 1.2 A3 searched-ME surface: reference vs live src

| Capability | Reference (file:lines) | nb | Live src state | Class |
|---|---|---:|---|---|
| mcomp subpel tree family (11 fns) | mcomp.c:112-152, :156-174, :176-215, :219-244, :256-284, :289-348, :351-359, :364-418, :422-554, :559-595, :599-681, :683-770 | 571 | absent; only `subpelPart`, `subpelBufFromMv`, `estimatedPrefError`, `getBestDiagStep`, `mvErrCost*`, `setSubpelMvSearchRange` (`src/l5_motion/motion_search.h:544-622`). Tree named parked at `src/l6_pipeline/md_core.h:518-519`, threaded as `MdSubpelSearchFn` :553 | P2 |
| av1me OBMC subpel + table | av1me.c:811-848, :850-866, :878-1054, :708-721 (`search_step_table`) | 232 | absent; `obmcFullPixelSearch` landed (`motion_search.h:523-526`), `setupObmcCenterError`/`getObmcMvpredVar`/`obmcRefiningSearchSad` landed (:484-510); upsampled paths parked (:594) | P2 |
| ME entry + GM active-block detection | motion_estimation.c:2636-2735, :2888-2963 | 159 | absent. Callees landed: `initMeHmeData` (`motion_search.h:720-722`), `meStaticB64Bypass` (:724-727), `hmeB64` (`me_drivers.h:172-178`), `integerSearchB64` (:146-159), `hmePruneRefAndAdjustSr` (:711-713), `mePruneRef` (:700-703), `computeDistortion` (:729-732), `constructMeCandidateArray*` (:734-745). `PcsCtx` (`motion_search.h:383-400`) lacks `rc_me_allow_gm` out + GM-enabled flag | P2 |
| global_me drivers | global_me.c:41-135, :137-303, :320-450 | 351 | absent. Callees landed: ransac (l17), `warpError` (`src/l17_inter/l17_inter_cost.cpp:157`), `upscaleWmParams` (:47), corner detect/match (l10), GM math (`src/l5_motion/global_motion.h:25-64`) | P2 (GM slice) |
| GM correspondence | global_motion.c:213-237, :239-337, :341-361, :63-67, :364-368 | 145 | absent; parked at `src/l5_motion/global_motion.h:8-13` | P2 (GM slice) |
| IFS + cost + dispatcher | enc_inter_prediction.c:2064-2205, :1983-2045, :629-679, :3816-3880 | 286 | absent. Landed: `modelRdWithCurvfit`/`modelRdCurvfit`/`modelRdNorm`/`modelRdFromVarLapndz`/`modelRdFromSse` (`src/l17_inter/inter_prediction.cpp:1154-1215, :2489-2585`), `interPrediction` (`enc_prediction.h:601-613`), pd0/light_pd1/obmc PuPrediction twins (:401-411, :595-599) | P2; IFS late |
| OBMC wrapper | enc_inter_prediction.c:1755-1819 | 56 | absent; only `calcTargetWeightedPredAbove/Left` + `foreachOverlappableNb*` landed (`src/l17_inter/inter_prediction.cpp:827-930`) | P2 (unlisted) |
| inter-intra precompute | enc_intra_prediction.c:658-716, :719-730 | 66 | absent; `interIntraPrediction` landed (`enc_prediction.h:511-520`), precomputed-II path parked (:604-605) | P2 (unlisted) |
| hbd warps | warped_motion.c:719-827, :829-866 (+82) | 219 | absent; 8-bit `warpAffineC`/`warpPlane` landed, hbd parked (`src/l17_inter/warped_motion.h:188-201`) | P4 (10/12-bit) |
| hbd hash walk | hash_motion.c:45-54, :84-94 | 23 | absent; 8-bit hash landed, hbd parked (`src/l5_motion/hash_motion.h:32-44`) | P4 |
| hbd OBMC blend | inter_prediction.c:2511-2531 | 17 | LANDED `src/l17_inter/enc_prediction.cpp:744-773` (correction 1) | done |

Effective P2 A3 port: 1,744 listed + 122 unlisted = 1,866 nb.

### 1.3 The A4 split: what searched ME needs vs what P3 owns

Searched decisions need a cost and a chooser. The reference's first-stage inter cost is `svt_aom_inter_fast_cost`
(fast_loop_core / md_stage_0); its final cost is the full-loop RD (`svt_aom_full_cost` after TX search). P2
ports the first stage and names that as its cost model; P3 replaces it with full RD and
re-baselines. The split:

**P2 ports:** `product_full_mode_decision` 203; `single_motion_search` 102; `inter_intra_search` 160; `svt_aom_wm_motion_refinement` 129; `svt_aom_obmc_motion_refinement` 89; `pick_interintra_wedge` 24; unlisted static helpers (`check_mv_validity`
:86-100, `is_valid_mv_diff` :803-818, `mv_check_bounds` :3000-3004, `svt_aom_get_sad_per_bit` :2086-2088, `init_me_luts*` :2090-2105; ~40-60 nb est.). `rd_cost.c`:
`av1_inter_fast_cost_light` :870-1004 (133), `svt_aom_inter_fast_cost` :1005-1202 (184), `estimate_ref_frame_type_bits` :643-779 (124), `get_compound_mode_rate` :783-847 (57), `svt_aom_get_switchable_rate`
:849-866 (17). `md_encode_block` :9262-9630 (349, inter spine with P3 arms walled) + `estimate_ref_frames_num_bits` :7947-7978 (31).
`init_frame_rate_tables` (md_config_process.c:297-331, 33). The `!is_i_slice` block of `estimate_syntax_rate` (md_rate_estimation.c:270-363, 90
nb unlisted) + inter fac-bit fields in `MdRateEstimationContext`.

**P3 owns:** `full_loop_core` family 859; `perform_dct_dct_tx` 308, `tx_type_search` 476, `perform_tx_partitioning` 133, `perform_tx_pd0` 182; `txb_estimate_coeff_bits*` (:1206-1329), `svt_aom_full_cost`
:1349-1474 (107), `svt_aom_full_cost_pd0` :1330-1348 (12), tx-size bits (:1591-1821); `non_normative_txs` 113; `pad_hbd_pictures` 67; `av1_intra_luma_prediction` 61; `calc_scr_to_recon_dist_per_quadrant`
50; context generation 19; `product_coding_loop_init_fast_loop` 6; the PD0/PD1 two-pass orchestration (`md_encode_block_pd0` 98, `_light_pd1` 138) and
pc_tree/partition search (:10447-10990, 534); CFL 572; uv-mode search 423; `enc_mode_config.c` 1,130; `md_rate_estimation.c` 449
(M0-M2 / CDF-update cells); `md_config_process.c` 492 minus `init_frame_rate_tables` 33. `product_full_mode_decision_light_pd1` :3752-3874 (109) and cand_bf ctor/dctor
:647-737 (74) are P3/P4; `intra_bc_search` :3011-3162 (132) is P4.

### 1.4 A5 symbol surface for searched decisions

l7 already carries `writeSkipMode`, `writeIsInter`, `writeRefFrames`, `writeInterMode`, `writeDrlIdx`, `encodeMv`, `writeMotionMode`, `writeInterCompoundMode`, `writeMbInterpFilter`, `motionModeAllowed`, `collectNeighborsRefCounts`, `getCompIndexContextEnc`, `getCompGroupIdxContextEnc` (`src/l7_entropy/inter_symbols.h:273-435`;
`InterFc` :226-246). The reference's compound group/idx, masked-compound type, wedge index/sign,
diffwtd mask type and inter-intra symbols are inline in `write_modes_b` (entropy_coding.c:5241-5338, ~90 nb
of the 449 nb body) with NO l7 writer; `InterFc` lacks `compound_type_cdf`, `wedge_idx_cdf`, `interintra_cdf`, `interintra_mode_cdf`, `wedge_interintra_cdf`. Their defaults
are cabac_context_model.c:348-474 and :606 (compound_index default in `src/l7_entropy/inter_symbols.cpp:77-78`). P2 budgets these
fragments + CDF extracts in P2-12 and P2-15. Gated off in P2 cells: segmentation (`write_inter_segment_id` 34), CDEF
(27), delta-q (16), tx-size symbols (TX_MODE_LARGEST + reduced_tx_set=1; a4c adds inter
tx-type). Those are P4/P5.

## 2. Order and dependencies

Two tracks: the library track P2-1..P2-9 has no emission dependency and can start now; the
artifact track P2-10..P2-15 requires a4b (landed or landing) and, from P2-11, a4c. Rules: every
A3 primitive gets its golden before any driver binds it; cost tables before costs before the
chooser; chooser before any searched artifact; each artifact cell decoder-gated before the next;
nothing in P2 touches the full-loop RD path so P3 can swap costs without re-porting.

- (a) full-pel ME + single-ref modes: P2-1..P2-7 (library), P2-10 (single 64x64 leaf artifact).
  ME is the landed A3F integer/HME chain driven by the new entry; mode/ref choice is candidate
  injection + fast cost + argmin.
- (b) subpel refinement: P2-1..P2-4, wired into P2-10.
- (c) multiple refs: P2-5 (list sweep), P2-12 (multi-ref/compound artifact, 3-frame stream).
- (d) OBMC/warped/GM: P2-13 (OBMC+warped), P2-14 (global_me + correspondence + header model).
- (e) inter-intra and IFS: P2-8/P2-9/P2-15.
- (f) rate control/lambda: P3. P2 only consumes the landed `full_lambda_md` inputs at a fixed q100 cell.

Named P2 scope limits (P3/P4 restore): fixed partition (no pc_tree/partition search); inter
candidates only (no intra-vs-inter competition; inter-intra is a tool, not intra candidates);
ranking by the reference MDS0 fast cost, not full RD; 8-bit; unscaled refs; single-pass PD;
order hints and `enable_jnt_comp` off initially; `bypass_encdec=1` cell; no in-loop filters. P2 exit: artifacts A-F decode
content-1:1 with searched decisions, every primitive golden/transcription-pinned, mode/setting
matrix recorded, P3 handoff list written.

## 3. Oracle strategy

Existing instruments: compiled-SVT goldens G1 rc, G2 rdo, G3 mdcore, G4a a3m, G4b a3w (`tools/golden_gen`
targets replayed by `test_*_golden.cpp`), test-side transcriptions (A3F/A4E/A4C), GATE `expected_primitives.txt` for emission
primitives, and `tools/verify_decode4.ps1` + ffmpeg/libdav1d. P2 adds:

1. **G4c/G4d: compiled-SVT search goldens (new generator files, serialized).** New `extract_p2search.ps1` + `main_p2search.c` +
   `expected_p2search.txt`, reusing the a3m shim environment (scalar `vf`/`svf`/`ovf`/`osvf` shims, `main_a3m.c:57-122`). Extract verbatim
   from mcomp.c and av1me.c the 11 mcomp functions, the OBMC subpel triple + `search_step_table`, `svt_av1_is_subpelmv_in_range`, `get_mv_from_fullmv`, and
   the SubpelMvLimits/AomVarianceFnPtr/SUBPEL_SEARCH_VAR_PARAMS shims. Fixtures: deterministic
   16x16 planes, unscaled 8-bit, block sizes x MV starts x refine configs (forced_stop, iters,
   skip_diag, pred_variance_th, abs_th_mult, round_dev_th, bias_fp, MV_COST_OPT early-exit);
   rows = token + best_mv + besterr + distortion + sse. For `is_scaled`, `svt_aom_upsampled_pred` is an injected callable
   (generator shim; l12 owns the real predictor), so the golden pins tree arithmetic, not the
   upsampled predictor.
2. **G2 extension for inter rate tables (serialized).** Flip the four inter forks in `rdo_shims.h:75-78` to
   pinned 1 (EbConfigMacros.h:166-230); add the inter CDF families to shim `FRAME_CONTEXT` (`rdo_shims.h:527-581`,
   placeholders :557-563) and inter fac-bit fields to `MdRateEstimationContext` (:461-521) and the port's `MdRateEstimationContext`/`FcSyntaxCdfs`;
   add `is_i_slice=false` rows in `main_rdo.c` with deterministic CDF fixtures; regenerate `expected_rdo.txt`. Acceptance: the existing
   intra rows stay byte-identical (the flip must be additive); replay fails before the port
   lands the inter block.
3. **G2 extension for inter fast cost (same target).** Add candidate fixtures (tables from item
   2; per-mode/ref/MV/compound/wedge candidates) emitting (fast_luma_rate, fast_cost) for both
   arms and `estimate_ref_frame_type_bits` rows. Walls are CDF-derived tables, ref-mv counts/DRL context, order-hint
   scalars: data setup, not a re-extract.
4. **G4b/G4c goldens for pure inter helpers.** `model_rd_for_sb_with_curvfit` (enc_inter_prediction.c:629-679; uses `svt_aom_sse`
   golden'd at `src/l17_inter/tests/test_inter.cpp:869` and `model_rd_with_curvfit` landed); `model_rd_for_sb` (:1983-2045; 8-bit, psy off/on, hbd wall parked to P4);
   `perform_gm_detection` (motion_estimation.c:2636-2735) with minimal PCS/MeContext shims; `correspondence_from_corners/_mvs` and `determine_gm_params`
   (global_motion.c:213-368) over sample arrays.
5. **Test-side transcriptions (A3F/A4E precedent)** for PCS-walled drivers: `svt_aom_motion_estimation_b64` (call order,
   early exits, candidate-array selection, `rc_me_allow_gm`), `single_motion_search` / wm / obmc refinement (loop order, re-test
   skip list, best-MV updates, DRL re-derivation), global_me drivers (level gating, pruning,
   acceptance), `md_encode_block` spine. Weaker than compiled goldens; named as such; mutation checks
   mandatory for loop/tie arms.
6. **Decision-trace golden on each artifact fixture.** Per leaf: candidate list in injection
   order (mode, refs, mv, drl, compound/wedge fields), each candidate's fast cost from the
   compiled-SVT cost, and the chosen index under the reference strict-`<` first-min rule. The
   port's decision driver must reproduce the row. This catches injection/order/driver misreads
   that a decode-only gate cannot (a wrong but valid candidate still decodes 1:1). Residual
   circularity: generator-side injection order is an independent transcription (or extracted
   injector); a shared misread of an injector remains possible, covered by the landed A4E
   per-injector tests, primitive goldens and mutation checks.
7. **Decode + content gates.** Each artifact is committed and decoded by ffmpeg/libdav1d with
   per-plane byte comparison against encoder recon (`verify_decode4.ps1` extended per cell). Only the decoder
   proves symbol order/contexts/CDF rows; item 6 proves the decision.
8. **Decision-vs-reference comparison.** There is no reference encoder binary in tree or on this
   machine, and building the vendored SVT encoder is not a P2 deliverable. "Reference decision"
   in P2 = compiled-SVT primitive outputs + strict-`<` chooser rule, not a side-by-side encode.
   Full decision parity is P3's exit, ideally with an out-of-tree built SVT encoder for spot
   checks (flag for Lead).
9. **Re-baseline.** P2 artifacts are NEW cells, not replacements of the nine keyframe/fX
   fixtures; P2 changes no GATE line and re-baselines nothing. P3 re-baselines the
   decision-dependent goldens and artifacts (`docs/production_program_2026-12-17.md:170-174`); P2's handoff names its cells as intermediate
   so the P3 re-baseline diff is explainable.

## 4. Budget and risks

Ported reference nb unless marked wiring/tests. Measured spans are exact; the `md_encode_block` P2 cut is an
estimate (the body is ported verbatim with P3 walls in place, as md_core already does, so 349 is
the planning number).

| Slice | Ref nb | Oracle | Tests/wiring | Risk | Gen |
|---|---:|---|---|---:|---|
| P2-1 G4c/G4d generator | 0 (shims/extract) | compiled SVT | 600-900 C | M | YES (new; CMake line) |
| P2-2 mcomp helpers | ~220 | G4c golden | 150-250 | M | shared |
| P2-3 mcomp trees | ~350 | G4c + md_core binding | 200-350 | H | shared |
| P2-4 OBMC subpel | 232 | G4d golden | 150-250 | H | shared |
| P2-5 ME entries | 159 | transcription + GM-detect golden | 200-350 | M | optional |
| P2-6 rate tables + fork flip | 90+33 | G2 golden (is_i_slice=false) | 250-400 | H | YES (rdo) |
| P2-7 inter fast costs | ~515 (ERRATA: ~950+ incl. pred-context family; see 5, P2-7 note) | G2 golden rows | 250-400 | H | YES (rdo) |
| P2-8 refinement drivers | 707+~160 unlisted | transcription + G4 pure helpers | 350-600 | H | partial |
| P2-9 dispatcher+model_rd+IFS | 62+58+122 | G4b/G4c + transcription | 200-350 | M | YES (new) |
| P2-10 decision driver + A | 349+31 (+~50 wiring) | decision-trace + decode | 400-700 | H | YES |
| P2-11 2x2 searched + tx-type (needs a4c) | ~60 wiring | decision rows x4 + decode | 300-500 | H | YES |
| P2-12 multi-ref + compound | ~60 A5 + CDF | G2 + decision row + decode | 300-500 | H | YES |
| P2-13 OBMC + warped | 0 new (P2-4/8 wired) | refinement goldens + decode | 250-450 | H | shared |
| P2-14 GM + GLOBALMV | 351+145 | correspondence golden + decode | 400-650 | H | YES |
| P2-15 inter-intra + IFS | 0 new (P2-8/9) + ~40 A5 | golden + decision row + decode | 300-500 | H | shared |
| P2-16 close | 0 | suite/GATE/decode matrix | 100-200 docs | L | no |

**ERRATA (2026-12-17, from P2-5/P2-6 landing):** P2-5 LANDED 57d1dd9
(motionEstimationB64 + performGmDetection; transcription + 13 mutations, no
new G4d rows); P2-6 LANDED 87ab7cf (rdo fork flip + inter rate fill; G2
expected_rdo 371,537 -> 579,777 B / 5,111 -> 5,311 lines, all 5,111
pre-existing lines byte-identical; 4 exempt cells named). P2-7's ~515 nb
is a floor: the reference's inter-reference pred-context family
(entropy_coding.c:1701-1770 62 nb, :1780-2100 ~268 nb, comp_index :52-78
24 nb, comp_group_idx :80-99 20 nb, switchable_interp :1530-1573 38 nb =
~412 nb) plus ModeDecisionCandidate/Buffer/ModeDecisionContext carriers
and a G2 rd_cost.c + entropy_coding.c extraction are required, so P2-7 is
~950+ nb reference. P2 reference-port floor ~4,100 nb (band 4,000-4,400).
P2-7 splits: 7a pred-context family + carriers (transcription/golden),
7b cost functions + G2 rows.

**P2-7 LANDED (2026-12-17):** P2-7a 44f9823 (src/l16_rdo/inter_ctx 222+492
lines; G2 ic_ctx 361 cases x 29 + ic_cidx 12; l16_rdo 347/347 cases) and
P2-7b 5b0cf6a (src/l16_rdo/inter_cost 147+583 lines; G2 icf_cost 99,
icf_reftype 112, icf_swrate 240, icf_comprate 320; 13/13 mutations killed;
l16_rdo 354/354 cases / 7,066,098 assertions). expected_rdo.txt 579,777 ->
605,734 -> 648,468 B / 5,311 -> 5,684 -> 6,455 lines (+373/+771 rows; both
prefixes byte-identical). P2 remaining: P2-8 refinement drivers, P2-9
dispatcher + model_rd + IFS, P2-10..P2-15 artifacts A-F, P2-16 close.

**P2-8 LANDED (2026-12-17):** P2-8a 05d4f99 (l17 calcTargetWeightedPred +
pickInterintraWedge + modelRdForSbWithCurvfit; G2 mrc_curv 18 rows;
expected_rdo 648,468 -> 650,057 B / 6,455 -> 6,473 lines, +18 rows, prefix
identical; l17 180/180 / 164,619) and P2-8b 35a6133 (l16 interIntraSearch +
wmMotionRefinement + obmcMotionRefinement + singleMotionSearch with the
OBMC arm wired via findBestObmcSubPixelTreeUp + real InjNsDrivers;
l16_rdo 361/361 / 7,066,251; 8/8 mutations killed). is_valid_mv_diff /
check_mv_validity / mv_check_bounds were already landed (grep-verified,
not re-ported). 8-bit cells only; reference prediction inside II/wm/obmc
is an injectable callback; inter_intra_search requires
initIiMasks()+initWedgeMasks(). P2-9 NOT started: dependency map in
docs/todo.md.

**P2-9 LANDED (2026-12-17):** P2-9a 826738b (l17 model_rd_for_sb +
psy/full-dist chain + switchable rate/isInterpNeededMd; G2 mrd_sb 18 rows,
8-bit psy off/on; expected_rdo 650,057 -> 651,517 B / 6,473 -> 6,491 lines,
prefix identical; l17 186/186 / 164,728) and P2-9b 7f1d768 (l17
interpolation_filter_search + interPuPredictionAv1 dispatcher; 11 new
cases; six-stage routing; l17 197/197 / 165,639). Flagged pre-existing
defect, fix as P2-9c: enc_prediction.h:538 kPredGlobalGlobalMv = 24 should
be 23 (GLOBAL_GLOBALMV; 24 is NEW_NEWMV); no current cell affected; needed
by P2-12/P2-14. P2 remaining: P2-9c, P2-10 decision driver + artifact A,
P2-11..P2-15 artifacts B-F, P2-16 close.

**P2-9c LANDED (2026-12-17, 4e82b00):** kPredGlobalGlobalMv 24 -> 23;
isGlobalMvBlock exported (declared enc_prediction.h:543, defined
enc_prediction.cpp:1581, calls :1876/:1955) and pinned by
tests/test_p2_9c_global_mv.cpp (15/23/24 x IDENTITY/TRANSLATION/ROTZOOM/
AFFINE, bsize gate, constants 15/23); RED compile C2039 then 7 failing
assertions at 24; no existing test depended on 24; l17_inter 198/198 /
165,666; ctest 20/20 @ 377.10 s; GATE and oracles untouched. P2 remaining:
P2-10 decision driver + artifact A, P2-11..P2-15 artifacts B-F, P2-16
close.

**P2-10 LANDED (2026-12-17):** P2-10a abda317 (searched inter decision
driver: md_encode_block inter spine + product_full_mode_decision over the
fast cost; ME + injections + mdStage0 + fastLoopCore + real dispatcher +
inter fast cost; strict-< argmin + MAX_MODE_COST sentinel; G2 dtrace 6
rows, case 0 hybrid artifact-cell row with fixture inputs measured on the
port driver and compiled-SVT fast costs/chosen index, cases 1-5 pure-SVT
rows; l6 366/366) and P2-10b b84c009 (searched emission +
writeInterFrameHeaderV4 + assembleTwoFrameTUv4 + l19 encodeSearchedInterFrame
+ artifact A structural_inter_search64.obu 201 B + inter_search64_recon.raw
6,144 B + -InterSearch 64 gate 6/6 planes). expected_rdo 651,517 ->
652,196 -> 652,194 B / 6,497 lines (prefix identical); ctest 20/20 @
373.15 s at b84c009; GATE and expected_p2search untouched; 12 committed
.obu. Named deviations: reference-border contract (ref planes edge-extended
into padding by at least the MV/subpel reach; 8-px padding suffices for
this cell); decideInterBlock64 stack close to the 1 MB default; artifact A
exercises NEARESTMV + NEWMV only (empty AMVP stack). Flagged pre-existing
lambda defect (fix as P2-10c before P2-14/P2-16): computeRdMult/
av1LambdaAssignMd bit_depth 0/1 vs dcQuantQtx kEbEightBit=8 -> q=-1, rdmult
floor 3; existing test pins buggy behaviour; P2-10 threads the
reference-derived fixture lambda 33,847 (rdmult 28,883). P2 remaining:
P2-10c, P2-11..P2-15 artifacts B-F, P2-16 close.

**P2-10c LANDED (2026-12-17, 9e16193):** l6 lambda chain switched to the
reference bit-depth convention 8/10/12 (computeRdMultBasedOnQindex switches
on l15_rc::kEbEightBit/TenBit/TwelveBit; updateLambda indexes
rdFrameTypeFactor[bit_depth != kEbEightBit]; av1LambdaAssignMd passes
kEbEightBit/kEbTenBit); fixed wrong SvtAv1FrameUpdateType ordinals (port
KF 0, GF 1, ARF 2, INTNL_ARF 3, LF 4; reference KF 0, LF 1, GF 2, ARF 3,
OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6; pd_helpers.h kOverlayUpdate=4/
kIntnlOverlayUpdate=5/kIntnlArfUpdate=6, was 4); RED trip 35b 8/8 failed
at -1/3, trip 35c 512/1,792 cross-check bad; GREEN 10/10 cases / 333
assertions; ctest 20/20 @ 377.26 s; GATE/expected_rdo/p2search/12 .obu
unchanged; computeRdMult reproduces 28,883 / lambda 33,847. P2 remaining:
P2-11..P2-15 artifacts B-F, P2-16 close.

**P2-11 LANDED (2026-12-17):** P2-11a efc5168 (per-leaf searched 2x2 driver +
neighbour contexts: mbmi grid; AMVP stack/DRL + mode_ctx/ref contexts from
neighbours; drl_index from s->injCand.drlIndex; latent P2-10 n8 8 -> 16 fix;
G2 dtrace2 4 rows: TL NEWMV mv(0,-36) drl0, TR NEARESTMV, BL NEWMV
mv(-18,-32) drl0, BR NEWMV mv(-26,-32) drl1 cost 62173838; RED
CHECK(ac.fastCost == r.costs[c]) 62193737 == 62173838, 538 | 536 passed | 2
failed; l6 filtered 2/2 / 538; ctest 20/20 @ 373.52 s) and P2-11b 36d760e
(searched 2x2 emission; artifact B structural_inter_search64_g32.obu 236 B
+ inter_search64_g32_recon.raw 6,144 B + -InterSearch2 64 gate 6/6 planes
+ libaom cross-decode; l19 20/20 / 53,791 three-way test; l6 filtered 8/8 /
13,347; l8 37/37 / 6,566; ctest 20/20 @ 374.82 s). expected_rdo 652,194 ->
652,752 B / 6,501 lines (+4 rows, prefix identical); GATE/expected_p2search
unchanged; 13 committed .obu. FINDING: emitted single-ref contexts come
from writeRefFrames -> getPredCdfSingleRefP* -> xd->neighbors_ref_counts
(local p1/p3/p4 are readback bookkeeping only; M2 survived); M2c zeroing
neighbors_ref_counts gives 237 vs 236 B and F1 3,071/6,144 differ.
FFMPEG VERSION CORRECTION: ffmpeg on PATH measured 8.0.1-full_build
(earlier docs named 8.1.2); all four decode gates re-ran green under 8.0.1.
P2 remaining: P2-12..P2-15 artifacts C-F, P2-16 close.

**P2-12 LANDED (2026-12-17):** P2-12a a288161 (l7 compound CDFs + writers
writeCompGroupIdx/writeCompoundIndex/writeCompoundType/writeWedgeIdx/
writeWedgeSign/writeDiffwtdMaskType/writeCompoundMode; l8 masked SPS +
writeInterFrameHeaderV5 + bsf3FrameObuV5 + assembleThreeFrameTUv5; l6
kMaxRefTypeIdx 29, refListMode 1 = {LAST, BWDREF, LAST+BWDREF}, runInterRefs/
InterCompound traces; G2 12 refs + 4 cmp rows; expected_rdo 6,501 -> 6,517
lines; ctest 20/20 @ 373.15 s) and P2-12b 6257c43 (multi-ref/compound
decision/emission; artifact C structural_inter_search64_compound.obu 218 B
+ inter_search64_compound_recon.raw 6,144 B + -InterSearchC 64 gate 9/9
planes + libaom cross-decode; l19 21/21 / 60,310; expected_rdo 657,717 ->
658,222 B / 6,518 lines, prefix identical; ctest 20/20 @ 373.08 s; GATE
920,805 B / 442 lines; 14 .obu; l17 pickInterinterSeg tempMask 2*32*32 ->
2*64*64 fix for 64x64 DIFFWTD masks; heap aggregates in
buildDefaultInterRateTables). Deviations: decoded frame-2 block is
COMPOUND_AVERAGE (group 0); DIFFWTD candidates searched/fast-costed but do
not win on the average-of-recons fixture; group-1 emission pinned by l7
writers + G2 rows + trace only; pick_interinter_mask has no compiled-SVT G2
row; cmp 16 hybrid row; performMdReferencePruning not wired/exercised.
Flagged pre-existing UNIDIR_COMP_REFS 2 -> 4 defect (rate_est.h:226,
rdo_shims.h:334; reference definitions.h:1396-1410; ~567 expected_rdo rows
re-baseline; fix P2-12c). P2 remaining: P2-12c, P2-12d (decoded
masked-compound artifact C2), P2-13..P2-15 artifacts D-F, P2-16 close.

**P2-12c + P2-12d LANDED (2026-12-17):** 440d4ce fixed UNIDIR_COMP_REFS
2 -> 4 (rate_est.h/rdo_shims.h; reference definitions.h:1409) + G2 Section
16 uni rows; RED l16 REQUIRE(2==4)/REQUIRE(t.size()==11) 0==11, l6
REQUIRE(cdfRows.size()==3) 0==3; GREEN l16 363/363 / 7,066,398, l6 374/374
/ 552,980; ctest 20/20 @ 376.80 s; expected_rdo re-baselined 658,222 ->
659,338 B / 6,518 -> 6,550 lines (567 changed: icf_comprate 300/320,
icf_cost 99/99, icf_reftype 84/112 rt 8..28, sr_inter_* 84; +32 appended;
root cause uni loop 3 cols x 3 ctx +12 LCG shifting the fixture stream;
fixes inter_cost.cpp:195-202 [1]/[2] alias). fe87e45 added decoded masked
artifact C2 structural_inter_search64_masked.obu 219 B (F2 64x64 leaf
NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0), comp_group_idx=1,
COMPOUND_DIFFWTD type 3, mask_type 0, lumaDist 0; chosen cost 379919 vs avg
44882164; recon raw 6,144 B) + cmp 17 hybrid row + -InterSearchM 64 (9/9
planes, libaom cross-decode 0 differing; mask-symbol mutation byte 217 bit
4 -> F2 2,343/6,144 differ + libaom rejects frame 2); expected_rdo 659,841
B / 6,551 lines. c19fbc4 added the compiled-SVT pick_interinter_seg
(DIFFWTD arm) oracle: svt_rdo_gen +168 lines; G2 Section 18 pi_seg 10 rows
(rows 0,3,5,7,9 mask_type 0 DIFFWTD_38; rows 1,2,4,6,8 mask_type 1
DIFFWTD_38_INV); l17 replay test_p2_12c_mask_golden.cpp; expected_rdo
660,376 B / 6,561 lines (+10 rows, 0 changed; 12d file exact prefix);
ctest 20/20 @ 373.60 s; l19 22/22 / 66,829; GATE unchanged 920,805 B / 442
lines; expected_p2search 60,034 B; 15 committed .obu. Deviations: mask G2
row DIFFWTD-arm only (WEDGE arm blocked: needs precomputed wedge-mask
family ~700 lines inter_prediction.c:1525-2223 + helpers + shims + init;
wedge selection pinned by l17 fixed-sign transcription + l7 writer tests /
G2 cmp rows 12-15); C2 exercises comp_group_idx + diffwtd mask literal at
64x64 only. FLAGGED pre-existing defect, NOT fixed:
src/l18_picmgmt/cdfavg.h:62 UNIDIR_COMP_REFS = 9 ([3][8][3] vs [3][3][3]);
fix P2-12e. P2 remaining: P2-12e, P2-13..P2-15 artifacts D-F, P2-16 close.

**P2-12e LANDED (2026-12-17, 092d933):** src/l18_picmgmt/cdfavg.h:62
UNIDIR_COMP_REFS 9 -> 4 (9 is TOTAL_UNIDIR_COMP_REFS, a different
enumerator); uni_comp_ref_cdf dims [3][8][3] -> [3][3][3] (144 -> 54 B, 72
-> 27 elements); other cdfavg.h constants enumerated and matching;
AVERAGE_CDF(uni_comp_ref_cdf, ..., 2) verbatim; no consumer outside l18.
RED test_encdec new TEST_CASE: UNIDIR_COMP_REFS == 4 (9==4), == BWD_REFS +
1 (9==4), sizeof == 3*3*3*sizeof(AomCdfProb) (144==54), l18 150/151 3
failed; after the header fix touchedCount 8084==8129 (-45 = 3*5*3) and
fixture to 8084 touched / 10,406 elements. GREEN l18 151/151 / 1,411,203;
ctest 20/20 @ 376.90 s; GATE/expected_rdo/p2search/15 .obu unchanged;
l18-only. Audit finding: l17 new mask golden case missing from built exe
at c19fbc4 (stale 198/198; derived 199 / 165,818); l6 derived 553,119;
reconfigure+rebuild+re-run assigned to P2-13 agent. P2 remaining: P2-13..
P2-15 artifacts D-F, P2-16 close.

**P2-13a LANDED (2026-12-17, 3c74270):** OBMC motion mode (write_motion_mode,
OBMC refinement/injection, OBMC prediction, artifact D), 23 files,
+1,607/-38. Artifact D structural_inter_search64_obmc.obu 272 B (sha256
16CAA0FA...E838F4) + inter_search64_obmc_recon.raw 6,144 B (sha256
82354F1D...BA9B36): F0 = CS4 S=32 keyframe; F1 = split-36/18 fixture
searched with enableObmc=1, TL NEWMV (0,-36), TR NEARESTMV (0,-36) SIMPLE,
BL NEWMV (64,-64) OBMC drl 0, BR NEWMV (72,-64) OBMC drl 1, overlappable
0/1/1/2; v6 88-bit header, byte 5 0x43 -> 0x47 is_motion_mode_switchable=1.
-InterSearchO 64 12,288 B 6/6 planes + libaom cross-decode F1 0/6,144.
4 dtrace3 G2 rows appended: expected_rdo 660,376 -> 661,202 B / 6,561 ->
6,565 lines, prefix identical, sha256 297C3CF9...A01D4; compiled-SVT and
port costs match all 12 candidates (leaf0 15154838/2516230 chosen 1; leaf1
3078713/3142903 chosen 0; leaf2 401676857/401741047/295148964/25855081
chosen 3 OBMC lumaDist 196352; leaf3 1118973734/1005416932/810519483/
85308029 chosen 3 OBMC lumaDist 663568 drl 1). l8 41/41 / 7,123; l6 376/376
/ 553,351; l16 363/363 / 7,066,398; l17 199/199 / 165,818; l18 151/151 /
1,411,203; l19 23/23 / 73,290; ctest 20/20 @ 373.26 s; GATE 920,805 B /
442 lines; 16 .obu + 5 recon raws. Wiring defects found and fixed:
use_accurate_subpel_search 2 -> 3 (USE_8_TAPS) + convolve::upsampledPred;
single-ref interFastCostCb ref_frame[1] -1 preserved (was 0/INTRA_FRAME so
SIMPLE/OBMC fast costs matched); l6->l17 component mask 3 -> 6/7; 16-px
reference edge extension for BR MV x=72 (8-px padding had OOB reads and
luma diffs at x=62..63); assembleTwoFrameTUv6 routed through
bsf3FrameObuV6. Mutations M1/M2/M3 killed; l8 RED compile C2039/C2660 then
byte 0x63 vs measured 0x47 corrected (pins 0x47/bit 45, 89-bit/12-byte
allow=1 header, SPS byte 6 0x99/bit 55). Deviations: OBMC only - single-ref
LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound; fast-cost OBMC prediction
luma-only, emission uses full mask. WARPED (P2-13b) NOT landed: l8 header/
SPS primitives are in and pinned; enableWarped only sets the header flag;
warped candidate injection (wmEnabled/wmUseForMvp, initWmSamples/
wmParamsBridge/wmMotionRefinement), 3-way motion_mode_cdf emission, warped
prediction, and a warped artifact/decode gate NOT wired. P2 remaining:
P2-13b, P2-14 artifact E (GM + GLOBALMV), P2-15 artifact F (inter-intra +
IFS), P2-16 close.

**P2-14b LANDED (2026-12-17, 47a36bb):** ROTZOOM global motion + shear-quad
GLOBALMV on the searched 2x2 grid (artifact E2). Root cause: ported
l17_inter::gmGetParamsCost (global_me_cost.c:24-69) "simplified"
transcription with fake entropy formula and wrong alpha/translation shift
model (n=4096) over-costed ROTZOOM 4x (124,928 vs 31,232) so global_me's
skip-identity gate rejected ROTZOOM (ratio 0.4485 < 0.65 but
ratio*paramsCost < 20000 failed) and the 6-degree fixture fell back to
translation. RED test_p2_14b_gm_cost.cpp: ROTZOOM 124928 == 31232; AFFINE
187392 == 40960; TRANSLATION 47104 == 8192. GREEN: verbatim reference
recenter_nonneg/recenter_finite_nonneg/count_primitive_quniform/
count_primitive_subexpfin/count_primitive_refsubexpfin
(entropy_coding.c:2841-2994), alpha precision 15, non-translation trans
terms GM_TRANS_PREC_BITS=6 -> prec diff 10, TRANSLATION
GM_TRANS_ONLY_PREC_DIFF + !allow_hp, n = GM_ALPHA_MAX+1 = 4097;
upscaleWmParams clamp factor GM_TRANS_DECODE_FACTOR 16 -> 1<<10; ROTZOOM
31,232 / AFFINE 40,960 / TRANSLATION 8,192 / IDENTITY 0; l17 201/201 /
165,833. l19 adapter warp arm covers WARPED_CAUSAL (2) OR (wmtype >
TRANSLATION and mode 15 GLOBALMV); motionMode from block_mi.motion_mode.
bitstream probe scratch scrub[16] -> scrub[256] (19-byte ROTZOOM V6 header
overflowed; E2 driver crashed 0xC0000409); l8 pins 19-byte header
(30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80) + 50-byte TU;
l8 42/42 / 7,169. G2 dt6_emit + emit_inter_grid_gm_rot_decision: gmrot row
(applied 1, ROTZOOM 2, est 2, 64 correspondences, refSad 91,890, est ==
field wmmat (-221184,228352,65418,6908,-6908,65418); wmmat[0]/[1] swap is
TRANSLATION-only) + 4 dtrace6 rows; expected_rdo 663,011 -> 663,938 B /
6,573 -> 6,578 lines (+5 rows, prefix identical, sha256
5DE2B78C...3CCD33); 12 candidates (4 leaves x 3) match compiled SVT; DRL
stack weights 0/688/688,644/688,688,4; pipeline 382/382 / 554,466. Artifact
E2 structural_inter_search64_gm_rot.obu 1,724 B (sha256 EC6C177E...F4F27C)
+ recon 12,288 B (sha256 53435F4E...1D585F); all four leaves mode 15
GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2, 3
candidates, motionMode 0, shear-gate luma 1,675,360/2,576,560/1,799,056/
1,339,520; l19 26/26 / 83,322 three-way pin; -InterSearchG2 64 12,288 B
6/6 planes + libaom 0/12,288; RED decode gate (adapter arm disabled
predMode 15 -> 99) F1 5,926/6,144 differ; byte mutations 937^0x40 (frame
1 dropped; libaom zero_bit out of range), 939^0x04 (dropped), 943^0x10
(dropped), 940^0x20 (F1 4,881/6,144 differ); M5 TRANSLATION swap applied
to ROTZOOM -> l6 field wmmat[0] 229,376 == -221,184, GLOBALMV MV -2,621,400
== 1,048,561, luma 105,458,896 == 1,675,360; M6 shear gate drops
wmtype>TRANSLATION arm -> l6 12 asserts fail, TL GLOBALMV luma 2,253,936 ==
1,675,360; full ctest 20/20 @ 375.10 s; GATE/p2search unchanged; 19 .obu +
8 raws. Deviations: ROTZOOM only non-translation model end to end; AFFINE
and gm_level 5/CORNERS/fast9 not wired; GLOBALMV + ROTZOOM only
(GLOBAL_GLOBALMV/compound/inter-intra later); single-ref LAST 8-bit 4:2:0
EIGHTTAP_REGULAR 64x64 q100 one tile; gm_type_rf0=IDENTITY limitation
stands (E2 switchable 0); E2 GM header V6-only. P2 remaining: P2-15 (IFS
first, then inter-intra), P2-16 close.

**P2-15a LANDED (2026-12-17, 51e0ab7):** interpolation filter search (IFS)
+ artifact F1 (20 files). l8 writeSequenceHeaderObuV3/bsf3SequenceHeader
gain enable_interintra_compound + enable_dual_filter; InterFrameHeaderParams
interpolationFilter/enableInterintraCompound/enableDualFilter; switchable
V6 header 11 bytes 30 e0 20 00 00 6d 90 00 00 02 00; SPS ...98 30 21; l8
43/43 / 7,246. l6 InterDecisionInput.enableIfs; header filter SWITCHABLE(4)
+ IFS_MDS0; interpolation_filter_search inside interPuPredictionAv1; pack
written back blockMi.interpFilters -> fastCand.interp_filters ->
trace/grid/ClBlk; switchable rate in svtAomInterFastCost; two missing
surfaces landed after first-probe SIGSEGV: 8-bit y_dequant_qtx rows from
l15_rc::dcQuantQtx/acQuantQtx (modelRdForSb IFS reads [baseQIdx][1]) and
InterCtxXd.mi = current cell slot &l16Grid[miRow*16+miCol] (context indexes
mi[-1]/mi[-miStride]); l6 384/384 / 554,731. Emission writes
entropy::writeMbInterpFilter after the motion-mode block; l19
encodeSearchedInterIfsFrame; l19 27/27 / 83,614. Artifact F1
structural_inter_search64_ifs.obu 234 B sha256 86FAF15F...AA6460 + recon
12,288 B sha256 BD54CF5B...76F7; ffmpeg 8.0.1 12,288 B 6/6 planes + libaom
0/12,288; -InterSearchF 64 PASS 6/6; existing 19 .obu/8 .raw untouched
(now 20/9). G2 dt7_emit + emit_inter_grid_ifs_decision: 4 dtrace7 rows; 7
candidates match compiled SVT (leaf0 15,162,044/1,578,508; leaf1 1,448,173;
leaf2 38,702,863/24,077,855; leaf3 105,159,363/62,121,587; ifsc 3/1/1/1;
chosen 1/0/1/1; chosen packs 65537 EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH);
expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines, prefix identical,
sha256 D60A23D9...1F73F1; GATE/p2search unchanged. Mutations M1-M8
(omitted filter -> F1 dropped; header filter 0 -> F1 dropped; symbol 0 vs
SMOOTH -> F1 1,297/6,144 differ; enableIfs=0 -> oracle rejects; ifs_level=0
-> l6 15/265; SPS interintra bit -> l8; header filter regular -> l8 8
asserts). ctest 20/20 @ 373.93 s. Deviations: single-ref LAST
2x2-of-32x32 8-bit 4:2:0; enable_dual_filter=0 (one filter symbol per
leaf, single-direction sets only; 9-set dual arm not exercised); header
filter only 0 or 4; F1 enable_interintra_compound=0. P2-15b inter-intra NOT
landed; correction: inter-intra is NOT signalable on 64x64
(svt_aom_is_interintra_allowed entropy_coding.c:4923-4928 requires bsize
8x8..32x32; getIiMask(BLOCK_64X64, 0) == nullptr pinned; intrapred_buf
32*32 per mode) -> F2 = top-left 32x32 leaf; is_interintra_wedge_used(
BLOCK_32X32) true so wedge_interintra flag 0 still emitted; wedge mask
family + wedge-arm G2 row remain named gaps. Blueprint: l7 3 default CDFs
(svt_rdo_gen.c:3894-3915) + InterFc arrays + memcpy + writeInterIntraBlock
after MV suffix before motion-mode; l6 enableInterintra +
seqHdr.enableInterintraCompound=1 + initIiMasks + ii controls +
nsDriverCtxt.ii + runInjection restructure (currently gated on obmcOn && ov;
TL leaf ov=0) + InterIntraSearchCtx + intrapredBuf 128 for top-left leaf +
combineInterintra via l17 (mask-based) + MdCand fields + real CDF copies in
inter_rate_bridge + iiEnabled top-left-only; l19 adapter combineInterintra
per component mask; driver fixture F1 shift with F1 source =
(shift(src)+128+1)>>1; header enableInterintraCompound=1 filter regular
flags 0 (V6 12-byte header, SPS ...9c 30 21); 4 dtrace8 rows; artifact
structural_inter_search64_interintra.obu + recon; -InterSearchII 64. P2
remaining: P2-15b, P2-16 close.

**P2-15b LANDED (2026-12-17, e75d75b) - P2 CLOSED:** inter-intra on the
top-left 32x32 leaf + artifact F2 (27 files). l7: 3 mechanical extracts from
cabac_context_model.c:375-391 + InterFc families + writeInterIntraBlock
mirroring entropy_coding.c:5241-5269 (gate enable_interintra_compound &&
is_interintra_allowed; interintra_cdf; interintra_mode_cdf; wedge_interintra
+ wedge_idx); RED compile C3861/C2039; l7 103/103 / 97,676. l6:
enableInterintra; top-left real unavailable-edge intra predictors DC 128 /
V 127 / H 129 / SMOOTH from above 127 / left 129 / corner 128 via
intra::buildIntraPredictors (deliberate deviation from briefed constant-128
- constant 128 exact only for DC); combineInterintra via l17; emission after
MV suffix before motion-mode; l6 386/386 / 555,030. l19 adapter II blend arm;
artifact F2 structural_inter_search64_interintra.obu 333 B sha256
18A08D8E...F520896 (SPS payload 00 00 00 02 af ff 9c 30 21; 11-byte V6
header 30 e0 20 00 00 43 64 00 00 00 80) + recon 12,288 B sha256
E2DAA337...DBE2AA; ffmpeg 8.0.1 12,288 B 6/6 planes + libaom 0/12,288;
-InterSearchII 64 PASS 6/6; l19 28/28 / 84,027. Mutations M1-M4 (II symbol/
wedge flag 0; SPS bit; intrapred 128 -> value; adapter blend arm). 4
dtrace8 rows / 10 candidates; chosen TL candidate 3 NEWMV mv (26,-4) II DC
non-wedge; expected_rdo 664,574 -> 665,380 B / 6,582 -> 6,586 lines, prefix
identical, sha256 848C7B3B...941B1F; GATE/p2search unchanged; ctest 20/20 @
373.69 s; 21 .obu + 10 raws. Deviations: II TL only (TR/BL/BR no II
candidates, emit flag 0); non-wedge only (wedge mask family + wedge-arm G2
row named gaps); EIGHTTAP_REGULAR; no hbd/IFS+II combo.

**P2-16 CLOSE (2026-12-17):** deliverable docs/p2_close_2026-12-17.md - P2
mode/setting matrix (12 inter artifacts + 9 keyframe), P2 range measurements
(56 commits cd0e086..e75d75b; src/ added 26,227/del 228 across 119 files;
non-test 12,370/199 across 61 files; tests 13,857/29 across 58 files; 21
.obu + 10 raws; 21 decode gates; expected_rdo 371,537 -> 665,380 B / 5,111
-> 6,586 lines; design estimate ~4,100 nb reference port band 4,000-4,400
vs measured non-test added 12,370 lines - different measures, no coverage
ledger move claimed), P2 exit criteria check, and P3 handoff (unported A4
full-RD >= 9,619 nb; P2 took ~1,850; P3/P4 ~7,800). Named gaps handed
forward: wedge mask family + WEDGE-arm G2 row; AFFINE GLOBALMV; gm_level
5/CORNERS/fast9; dual-filter IFS 9-set; hbd; TR/BL/BR II; multi-tile;
lossless; >16-px edge extension; performMdReferencePruning; combined
WARPED + non-identity GM. P3 started: docs/p3_full_rd_design_2026-12-17.md +
additive full-RD cost oracle slices; then the switch-over slice with
deliberate re-baseline.

**P2-13b + P2-14a LANDED (2026-12-17):** 2fe6b64 warped motion
(WARPED_CAUSAL injection/refinement, 3-way motion_mode_cdf emission, warp
prediction, artifact D2 structural_inter_search64_warped.obu 301 B sha256
118EB42B...6263AF + recon 6,144 B sha256 11229C2F...BF4A81; F1 = CS4
rotated 6 deg about (32,32); TL SIMPLE, TR WARPED npr 1, BL WARPED npr 2,
BR OBMC drl 1 npr 3; v6 89-bit/12-byte; -InterSearchW 64 12,288 B 6/6
planes + libaom F1 0/6,144; 4 dtrace4 rows / 20 measured candidates (nc 2/6/6/6;
the commit message's "26" was a miscount), expected_rdo
661,202 -> 662,336 B / 6,565 -> 6,569 lines sha256 E0EA4640...A5820;
M1 WARPED->OBMC F1 1,298/6,144; M2 wmmat+4096 F1 448/6,144; M3
allow_warped_motion=0 libdav1d error frame 1 dropped; ctest 20/20 @
373.93 s). b19692f GM + GLOBALMV (artifact E structural_inter_search64_gm.obu
1,630 B sha256 840E1244...551AC + inter_search64_gm_recon.raw 12,288 B
hash keyframe + inter Y/U/V sha256 0062BD88...0D1304; GM LAST TRANSLATION
wmmat (-131072,-262144,65536,0,0,65536), GLOBALMV MV (-32,-16) packed
-983072, 64 correspondences, refSad 153960; TL GLOBALMV chosen
393728703 vs NEWMV 394030021, equal luma 3073904; TR/BL/BR NEARESTMV;
-InterSearchG 64 12,288 B 6/6 planes + libaom 0/12,288; l5 convertToParams
floor RED 4/6 failed; l5 221/221 / 102,080; M1 setGmControlsLevel4
enabled=0 l6 2 cases / 49 failed of 272 + l19 0>0; M2 swap removed l6 2
cases / 37 failed of 312 + l19 0>0; GM-header byte mutations; 4 dtrace5
rows / 9 measured candidates (nc 3/2/2/2; the commit message's "11" was a
miscount), expected_rdo 662,336 -> 663,011 B / 6,573 lines
sha256 7A71446C...F1C16; l6 380/380 / 554,090, l19 25/25 / 81,509, l8
41/41; ctest 20/20 @ 374.82 s; GATE/p2search unchanged; 18 .obu + 7 raws).
Deviations: GLOBALMV at TL only, translation GM only in artifact E
(ROTZOOM/AFFINE shear gate unexercised; P2-14b), MV_8x8 gm_level 4 only
(CORNERS/fast9 not wired). P2 remaining: P2-14b, P2-15 artifact F
(inter-intra + IFS), P2-16 close.

Totals: A3 P2 1,866 nb (measured); A4 P2 ~1,750-1,850 nb (named 707+515+349+31+33+90 = 1,725 +
~40-70 unlisted small helpers + ~30-50 context twins); A5 fragments ~90 nb + CDF data. **Total
P2 reference port about 3,700 nb (band 3,500-4,000)**, wiring/tests 3,500-5,500 lines, four
serialized generator events. P3/P4 keep about 7,800 nb of the A4 8,595 (+934 unlisted minus the
P2 cut). Uncertainty +/-15%: the A3 part is measured; the A4 cut depends on how much of `md_encode_block`'s P3
arms are stubbed vs ported and whether IFS (122+58+17+33 = 220 nb) lands in P2 or is deferred
(drops IFS from P2 exit). No number is a promise; each slice's commit carries its measured span.

Risks, ranked:
- **R1 cost coupling/tie-breaks.** `svt_aom_inter_fast_cost` depends on 15+ fac-bit families, MV joint cost tables,
  DRL context and reference-bit estimates; one wrong table or DRL loop bound changes the argmin
  on ties. G2 is the arbiter; strict-`<` first-min and the `MAX_MODE_COST` sentinel
  (product_coding_loop.c:1262, :1271) are mutation targets.
- **R2 search heuristics/loop bounds.** `single_motion_search` asserts for non-OBMC motion modes
  (mode_decision.c:2166-2173, :2184-2207): refinement is OBMC-only; ordinary NEWMV MVs come from
  ME via `read_refine_me_mvs`. Do not port a "generic" single-motion search; `wm_motion_refinement`'s 9-neighbor grid and `mv_record`
  re-test skip list (:1941-1962) ties must be pinned.
- **R3 int64/rounding.** `svt_mv_err_cost_`, `RDCOST`, `ROUND_POWER_OF_TWO_64` and the `uint64_t cost*weight/100` compares in `check_better` are exact; promotion
  differences flip comparisons. All golden compares are exact integers.
- **R4 lambda from RC.** Fast cost takes `full_lambda_md`; P2 pins the q100 cell with fixed lambda inputs;
  per-picture/block lambda, M0-M2 and updating CDF rate tables are P3. If the P2 cell's lambda
  differs from reference RC, ranking weights can differ; state it in the matrix.
- **R5 generator CONFIG flip.** Flipping rdo forks can move other extracted bodies; guard is
  byte-identical intra rows in `expected_rdo.txt`.
- **R6 a4b/a4c coupling.** P2-10 depends on a4b's walk; P2-11 on a4c contexts + tx-type. Library
  slices first de-risk; artifact slices rebase on a4b/a4c.
- **R7 PCS/context carriers.** Drivers read large ctx/pcs; struct-free carriers grow per slice
  and can silently lose a consumed field. Grep every `ctx->`/`pcs->`/`xd->` read in the span; use the A4E
  poisoned-carrier pattern.
- **R8 hbd + II.** 10/12-bit MD needs hbd warps (219), hbd hash (23) and hbd MD prediction (P4).
  II precompute (:9370-9372) feeds `intrapred_buf` into `interPrediction`; the 66 nb chain lands with P2-15, not assumed.

## 5. Ordered nano-slices P2-1..P2-16

Every slice: RED output in the commit message, full suite green, GATE unchanged unless
serialized on the generator (regenerate in the same commit), measured values only, ASCII-only,
citation rule. "Gen: Y" = shared `tools/golden_gen` edit, one agent at a time. Each slice is 1-4 nano-cycles.

- **P2-1 G4c/G4d generator.** New `golden_p2search` target: extract mcomp/av1me search bodies + shims; emit
  subpel-tree and OBMC-subpel rows. RED: target absent/fails; rows missing. Files: `extract_p2search.ps1`, `main_p2search.c`,
  `svt_p2search_gen.c`, `p2search_shims.h`, `expected_p2search.txt`, `CMakeLists.txt` (one line), replay test skeleton. Accept: builds; rows deterministic twice.
  Gen: Y (only CMakeLists shared).
- **P2-2 mcomp helpers.** Port `svt_upsampled_pref_error`, `svt_check_better_fast`, `svt_check_better`, `svt_upsampled_setup_center_error`, `svt_first_level_check`, `svt_second_level_check_v2`, `first_level_check_fast`, `second_level_check_fast`, `two_level_checks_fast`; extend `SubpelVarParams`
  (`vf`/`svf`/`ovf`/`osvf`, `subpel_search_type`, `w`, `h`, `bias_fp`, `is_scaled`, injected `upsampledPredFn`). RED: helper golden rows
  fail/compile. Files: `src/l5_motion/subpel_tree.{h,cpp}` (new), `motion_search.h`, tests. Accept: exact golden; mutation of
  bias_fp/is_scaled routing. Gen: shares P2-1.
- **P2-3 mcomp trees + md_core binding.** Port `svt_av1_find_best_sub_pixel_tree_pruned` and `svt_av1_find_best_sub_pixel_tree`; expose the l5 callable; bind it as
  `MdSubpelSearchFn` in an l6 test so `mdSubpelSearch`/`readRefineMeMvs` golden rows run through the real tree. RED: tree rows missing;
  binding stubs. Files: `src/l5_motion/subpel_tree.*`, `test_md_core.cpp` or new test, golden test. Accept: both trees match across
  sizes/configs; l6 golden through the real tree; mutation of skip_diag/forced_stop fails. Gen:
  shares P2-1.
- **P2-4 OBMC subpel.** Port `svt_av1_find_best_obmc_sub_pixel_tree_up`, `upsampled_obmc_pref_error`, `upsampled_setup_obmc_center_error`, `search_step_table`. RED: G4d rows. Files: same + tests. Accept:
  golden with ovf/osvf shims; `single_motion_search`'s OBMC arm callable. Gen: shares P2-1.
- **P2-5 ME entry + GM active-block detection.** Port `svt_aom_motion_estimation_b64` (`motionEstimationB64`) and `perform_gm_detection` (`performGmDetection`) into l5; add `rcMeAllowGm` +
  `gmEnabled` to `PcsCtx`. RED: transcription oracle for orchestration (static bypass, prune arm,
  candidate-array selection, distortion + gm writes) and golden rows for `perform_gm_detection`. Files: `src/l5_motion/me_drivers.{h,cpp}`, `motion_search.h`,
  tests. Accept: exact; mutation of `> tot_cnt/2` and the 8x8/16x16 index mapping fails. Gen: optional
  GM-detect golden; else transcription only, named.
- **P2-6 inter rate tables + rdo fork flip.** Flip `rdo_shims.h:75-78` to 1; add inter CDF families + defaults
  to the shim `FRAME_CONTEXT`; add inter fac-bit fields to shim and port `MdRateEstimationContext`/`FcSyntaxCdfs`; port the `!is_i_slice` block of `estimateSyntaxRate`;
  add `initFrameRateTables` (md_config_process.c:297-331). RED: `is_i_slice=false` rows absent/mismatch. Files: `tools/golden_gen/rdo_shims.h`, `main_rdo.c`, `expected_rdo.txt`;
  `src/l16_rdo/rate_est.{h,cpp}`, `test_rate_est.cpp`, `test_rdo_golden.cpp`. Accept: intra rows byte-identical; inter rows exact; mutation of a
  comp/wedge table fails. Gen: Y (rdo), serialized.
- **P2-7 inter fast costs.** Port `estimate_ref_frame_type_bits`, `estimate_ref_frames_num_bits`, `get_compound_mode_rate`, `svt_aom_get_switchable_rate`, `av1_inter_fast_cost_light`, `svt_aom_inter_fast_cost`; small helpers (`is_any_masked_compound_used`, `av1_extract_interp_filter` twin,
  comp index/group + switchable interp context access). RED: G2 fast-cost rows. Files: `src/l16_rdo/rate_est.*` or
  new `inter_cost.*`, tests, generator. Accept: exact; mutation of `MV_COST_WEIGHT` and compound-rate path fails. Gen:
  Y (rdo), serialized.
- **P2-8 refinement drivers.** Port `calc_target_weighted_pred` (l17, A3 unlisted), `is_valid_mv_diff`/`check_mv_validity`/`mv_check_bounds`, `pick_interintra_wedge`, `inter_intra_search`, `model_rd_for_sb_with_curvfit` (golden),
  `wm_motion_refinement`, `obmc_motion_refinement`, `single_motion_search`; replace `InjNsWalls` flags (`md_inject.h:159-164`) with a real driver/callback set. RED: golden for
  `model_rd_for_sb_with_curvfit`; transcriptions for wm/obmc refinement and wedge choice. Files: `src/l17_inter/enc_prediction.*`, `src/l16_rdo/inter_search.{h,cpp}` (new) + `md_inject.*`,
  tests, generator. Accept: all RED->GREEN; mutation of wm dedup list and wedge strict-`<`.
  Gen: Y (G4b addition), shares rdo.
- **P2-9 dispatcher + model_rd_for_sb + IFS.** Port `svt_aom_inter_pu_prediction_av1` (l17 full dispatcher), `model_rd_for_sb` (l17), `interpolation_filter_search`
  (l17/l16) with `get_switchable_rate`. RED: `model_rd_for_sb` golden rows (8-bit, psy off/on); transcription for dispatcher
  mask/gate selection; IFS fixture (fullpel -> rate-only filter; fractional ->
  prediction-dependent choice). Files: `src/l17_inter/enc_prediction.*`, tests. Accept: IFS matches on enumerated configs;
  dispatcher routes all six stages without the parked `svt_aom_upsampled_pred` path. Gen: Y (model_rd rows; shares
  G4b/G4c).
- **P2-10 decision driver + artifact A (single 64x64 searched leaf).** Pre: a4b landed. Port the
  `md_encode_block` inter spine (P3 arms walled) + `product_full_mode_decision` (choose over fast cost; P2 deviation named); l19/l6
  driver builds ME context, runs `motionEstimationB64` for b64 0, injects `injectNewCandidates` + `injectNewNearestNewCombCandidates` + `injectMvpCandidatesIi` + `injectGlobalCandidates` (II/OBMC/WM off),
  runs `mdStage0` + `fastLoopCore` with real dispatcher + inter fast cost, picks the strict-`<` argmin, writes
  `ClBlk`, extends the a4b walk to emit searched single-ref symbols (refs, inter mode, drl + `encodeMv`
  for NEWMV). Artifact A: 2-frame 64x64 q100, LAST only, EIGHTTAP_REGULAR, reduced set 1, modes
  NEARESTMV/NEARMV/ZEROMV/NEWMV/GLOBALMV + fullpel/subpel MVs. RED: decision-trace golden row;
  emission bytes pinned; decode 1:1. Files: `src/l6_pipeline/md_core.{h,cpp}`, new `inter_decision.{h,cpp}` + l19 driver, `pipeline.cpp`, `src/l8_bitstream` artifact +
  test, `verify_decode4.ps1`, generator rows. Accept: row exact; decoder 1:1; suite/GATE green. Gen: Y.
- **P2-11 artifact B (2x2 32x32 searched + neighbor contexts + inter tx-type).** Pre: a4c
  landed. Per-leaf driver with mbmi grid, amvp stack/DRL from neighbors (`setupRefMvList`/`generateAv1MvpTable` landed, `computeInterModeCtxLight`),
  TX_32X32 luma with a4c inter tx-type (DCT_DCT). RED: four-leaf decision-trace golden; decode
  1:1. Files: l6 driver/walk, tests, generator. Accept: all four decisions match; mutation of
  mode_ctx/ref contexts fails decode. Gen: Y.
- **P2-12 artifact C (multi-reference + compound).** 3-frame stream (key + inter1 + inter2;
  inter2 references slots 0 and 1; `ref_frame_idx`, `refresh_frame_flags`, `reference_mode`); port l7 writers/CDFs for `comp_group_idx`
  (cabac_context_model.c:606), `compound_type` (:393), `wedge_idx` (:400), `compound_index` (default `inter_symbols.cpp:77-78`, writer missing), mask
  bits/sign; multi-ref injection + landed `performMdReferencePruning`; compound average + masked wedge/diffwtd where
  allowed. Keep `enable_jnt_comp` off first (`compound_idx == 1` asserted), order hints off. RED: G2 refs/compound rows;
  decision row; decode 1:1. Files: l8/l7 header+symbols, pipeline walk, l6 driver, tests,
  generator. Accept: 3-frame decode 1:1; compound symbols read back. Gen: Y. Flag: l8 header
  work needs a4b-owner coordination.
- **P2-13 artifact D (OBMC + warped motion).** Header `is_motion_mode_switchable=1`, `allow_warped_motion=1`; wire P2-4/P2-8 refinements into
  `injNonSimpleModes` (real `InjNsWalls`), OBMC/warped prediction + `precomputeObmcData`; emit `writeMotionMode`; recover `wm_params`; set `trans_face_off=0` (named). RED:
  refinement transcription + decision row; decode 1:1. Files: l6 driver/walk, tests. Accept:
  decoded OBMC/warped 1:1; motion_mode symbol matches decoder context. Gen: Y.
- **P2-14 artifact E (global motion + GLOBALMV).** Port `svt_aom_gm_pre_processor`, `svt_aom_global_motion_estimation`, `compute_global_motion`, GM correspondence
  (:213-368); wire the model into the inter header (l7 `write_global_motion` exists; currently identity zeros) and
  GLOBALMV/GLOBAL_GLOBALMV via landed `gmGetMotionVectorEnc` + `injectGlobalCandidates`. RED: correspondence golden; transcription for
  driver gating; translation fixture recovers the model and decodes 1:1. Files: `src/l5_motion/global_me.{h,cpp}` (new), `global_motion.*`,
  l6 driver, header, tests, generator. Accept: model exact vs golden; decode 1:1; mutation of
  the acceptance gate fails. Gen: Y.
- **P2-15 artifact F (inter-intra + IFS).** Header `enable_interintra_compound=1`, `interpolation_filter=SWITCHABLE`, `enable_dual_filter` per cell; wire II precompute
  (66 nb) + `inter_intra_search` + `pick_interintra_wedge` + l7 II writers/CDFs (cabac_context_model.c:375-400); wire IFS search +
  existing `writeMbInterpFilter`. RED: decision rows with II/switchable filter; golden filter choice; decode 1:1.
  Files: l6 driver/walk, l7 symbols + defaults, l17/l16, tests, generator. Accept: decoder 1:1
  with wedge/II/filter symbols; mutation of wedge index/sign fails decode. Gen: Y.
- **P2-16 close.** Mode/setting matrix (cells A-F), artifact list with hashes/sizes and decode
  rows, one register entry, P3 handoff list (what is fast-cost-ranked and will be re-baselined).
  Accept: full ctest + GATE diff 0 + all decode gates green; coverage re-run reported with
  WIRED/INDEPENDENCE per program rule. Docs Lead-owned.

## 6. Open questions for Lead (explicit uncertainty)

1. **P2 exit cell.** Is "searched decisions ranked by the reference MDS0 inter fast cost over a
   fixed partition" acceptable as P2's searched parity, with full-RD as P3's decision-parity
   phase? If P2 must claim decision parity with SVT's full MD, P2 would also absorb `full_loop_core` (859) +
   TX search (2,062) + `svt_aom_full_cost` (107) + CFL/partition, i.e. nearly all of P3; this design does not
   assume that.
2. **IFS in P2 or P3.** IFS (122+58+17+33) is in the task's P2 scope and is the last slice; it
   can be deferred to P3 (-220 nb) if the schedule tightens. `model_rd_for_sb_with_curvfit` (44) cannot be deferred
   (inter_intra_search).
3. **Header/stream ownership for P2-12/13/14.** Non-identity GM params, multiple refs and II/IFS
   enable bits touch l7/l8 headers the a4b/a4c owner is editing now; add cells only after a4c
   lands, serialized like the generator.
4. **Built reference encoder for side-by-side checks.** Not present; P2's decision goldens are
   primitive-level + trace rows. A P3 side-by-side against the vendored SVT encoder (out-of-tree
   build) is the strongest re-baseline proof; P3 lead time, not P2.
5. **A4 itemization errata.** The gap doc's A4 8,595 omits >=934 nb and the 90 nb inter rate
   fill sits inside a "ported" function; a one-page errata to `docs/gap_itemization_2026-12-17.md` (Lead-owned) should record
   this before P3 budgets; this design does not edit it.
