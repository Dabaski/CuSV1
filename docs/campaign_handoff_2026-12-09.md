# HANDOFF - SVT-AV1 CUDA Portable-C Coverage Campaign

Date: 2026-12-09 (paused at user direction)
Master HEAD at pause: **fb990d7** (FROZEN during the wave)
Authoritative plan: `docs/campaign_100_decomposition.md` (326 lines) - READ THIS FIRST.
Rulebook: `AGENTS.md` (prime directive = incremental TDD nano-cycle) - READ THIS SECOND.

This handoff captures the full campaign state at the pause and every remaining work
item, so the next agent can resume without this conversation's context.

------------------------------------------------------------------------
## STATUS UPDATE 4 - 2026-12-10 (supersedes UPDATE 3 where they conflict;
## UPDATE 3 is kept as the record. The ratified direction is registered in
## docs/todo.md under "USER DIRECTION (2026-12-10)", commit b2a3602, and
## was independently verified before this sync.)
------------------------------------------------------------------------

- THE THREE UPDATE-3 GATES ARE DISPOSITIONED. Gate (iii) the bounded-100%
  direction: RESOLVED - user decision (a) RATIFY THE WALLS: the struct-free
  walls (pcs/scs/EbPictureBufferDesc carriers, EbPtr/thread shells,
  config-dead DEBUG_SCALING blocks) are NON-PORTABLE across all areas, and
  "100% portable-C coverage parity" is DEFINED as: all portable C surface
  ported 1:1; walls excluded from the parity denominator; residual/
  over-count treated as charge accounting, not missing ports. The A11
  reconciliation is CALLED OFF at its bounded characterization (ledger
  sums exactly to 9,504; walls ~787 nb FORM-verified; residual X ~1,037
  bounded per file = accounting).
- Gates (i)/(ii) PARTIALLY resolved: ruling 5c (wall/park ratification) is
  covered by (a). The bounded A2 re-audit CONCLUDED: A2 portable parity
  ACHIEVED - spot-checked and independently re-verified 2026-12-10
  (filterIntraEdgeCuOrigin ported, intra.cpp:1292 / intra.h:157;
  open_loop_mb ABSENT from src/ = architecturally superseded park, not a
  porting gap; the builder family present). The >= 219 nb A2 over-count is
  LEDGER ACCOUNTING (recorded 0.9195 inflated; the uncharged PORTED
  package awaits pass 3) - parity not compromised. The PASS-3 RATIO RESET
  (set the A2 fraction from primary records, truthful base <= 2,979 ->
  <= 0.8565 pre-charge, and charge the W29 + A2a-f + S7 + plumbing
  package in ONE bounded act) remains DEFERRED, gated on: 5a plumbing
  inclusion - NOTE the two register entries carry DIFFERENT estimates
  (~196 nb @ d92c2ee vs ~1,300 nb @ b2a3602; resolve INSIDE the act, no
  separate round); 5b cross-area attribution (53+139; standing
  recommendation: allow cross-file charging but REQUIRE registration in
  the area rationale + register); 5d boundary convention (+/-17; adopt
  the existing convention: nb = non-blank lines of the cited span,
  comments-on-covered-code stay covered).
- GOAL STATUS under the ratified interpretation: ACHIEVED (tests pass +
  no filler + parity-under-(a)). THE CAVEAT TRAVELS: the W26/W27
  integration audits were SCOPED passes (function/signature-level over the
  largest remainders; small files carried on prior recorded parks) - the
  parity claim inherits those scopes; no full span-level re-audit of every
  area was performed, by design.
- Coverage/baseline UNCHANGED (areas file frozen since the W27 close until
  the pass-3 act): 113,328/149,812 = 75.6% post-ruler (pre-ruler
  equivalent 113,328/157,718 = 71.9%), WIRED SHARE 45.1% (51,150),
  INDEPENDENCE 19/114. Instruments verified at the direction entry: build
  exit 0; GATE diff 0 (885,347 B / 427 lines); ctest 19/19 @ 383.05 s
  (round-25 record); cite audit 830 citations / 0 out-of-range.
- NEXT ACT (single, bounded; needs 5a/5b/5d ruled first): the A2 pass-3
  reset above. Nothing else is queued - this IS the campaign's Phase-1
  remainder. Convention reminder: the close copies the TOTAL from
  coverage.ps1 stdout and reports BOTH denominators.

------------------------------------------------------------------------
## STATUS UPDATE 3 - later on 2026-12-09 (supersedes UPDATE 2 where they
## conflict; UPDATE 2 is kept as the mid-day record. Measured
## independently at master 699ce57.)
------------------------------------------------------------------------

- W29/A2: ALL SEVEN SLICES LANDED (S1-S6 complete the reference region
  enc_intra_prediction.c:227-431; S7 b171b46 lands
  svt_aom_filter_intra_edge - per its register 883af42, the last
  unported portable A2 function). The WAVE CLOSE IS BLOCKED on the
  measured ledger inconsistency (d92c2ee): the recorded A2 covered 3,198
  is not reproducible from src/ (max truthful base 2,979 after the 499
  nb first-landed post-base; excess >= 219 forced); option (a)
  court-ordered A2 re-audit is RECOMMENDED, (b) capped-280 and (c)
  charge-499 rejected on the record. W29 = LANDED-BUT-UNCHARGED pending
  the ruling. S2 needed a forward fix (fe79423: the original commit
  captured a base+1 mutant under concurrent intra.cpp edits).
- A11: NM5 landed (d419801) and the reconciliation ran through round 24
  (court summary 699ce57): the ledger sums exactly to 9,504, walls ~787
  nb FORM-verified, residual X ~1,037 bounded per file (largest pocket
  pic_analysis_process.c ~580 est.), five self-corrections registered,
  no filler. No areas-row movement.
- Coverage UNCHANGED since UPDATE 2: fresh coverage.ps1 at 699ce57
  prints TOTAL 113,328/149,812 = 75.6% (pre-ruler equivalent 71.9%),
  WIRED 45.1% (51,150), INDEPENDENCE 19/114; the areas file is
  byte-identical (95,059 B sha256:3DC2299402BB85BF...) - ZERO
  areas-file commits since the W27 close. Fresh instruments: build exit
  0; GATE rebuilt + re-run diff 0 (885,347 B / 427 lines). The
  full-suite re-run was aborted by the operator; the suite state is
  cited from the records (last code commit d419801: ctest 19/19 @
  385.26 s; S7 record 19/19 @ 383.99 s; every commit after d419801 is
  docs-only per its own STATE lines).
- THREE PENDING USER GATES block any ratio action: (i) the W29/A2
  charge ruling; (ii) rulings 5a-5d for the A2 pass-3 reset (5b needs a
  global cross-area answer); (iii) the A11 bounded-100% direction
  (ratify walls / wall-breaking wave / redefine). Details: d92c2ee,
  883af42, 699ce57 + the docs/todo.md register entries. Until they land,
  NO wave moves an areas fraction.
- Next-close baseline unchanged: covered 113,328, denominator 149,812;
  COPY the TOTAL from the tool's stdout at the close; report BOTH
  denominators (+1.0 pt = 1,498 lines post-ruler).

------------------------------------------------------------------------
## STATUS UPDATE 2 - later on 2026-12-09 (supersedes UPDATE 1 and the pause
## snapshot wherever they conflict; UPDATE 1 is kept as the mid-day record.
## Measured independently at master f0fd303.)
------------------------------------------------------------------------

PHASE 1 OF THE CAMPAIGN IS COMPLETE AND THE PHASE-2 RULER HAS LANDED.

- Integration order differed from wave numbering (disjoint areas, additive
  ledger): W28/A1 cherry-picked FIRST (616adc7 wt_matrix_ref 6,622 nb +
  81b8fbf iwt_matrix_ref 6,767 nb -> close c189b83: A1 0.46038 -> 0.95612,
  covered 12,434 -> 25,823, total 113,311/157,718 = 71.8%), then W26/A6
  (35a9be5 S1 TPL mv-cost params 17 nb -> close aea8eb0: A6 0.53482 ->
  0.53604, total 113,328 = 71.9%), then W27/A10 zero-commit name-park
  close (138ddbd: audit-first all-walled verdict, 0 nb, A10 unchanged at
  0.42072). The UPDATE-1 lead warning about the todo.md EOF collision
  RESOLVED CLEANLY: the Post-W25 ERRATUM entry survived intact in place
  and the later entries follow it in order.
- Phase-2 rtcd ruler landed (9127cbf, tools/coverage.ps1 ONLY, three
  disclosed edits): the denominator now honors the tool's own declared
  rtcd exclusion, 157,718 -> 149,812 (the 4 *_rtcd.* files = 7,906 nb);
  coverage reads 71.9% -> 75.6% - a RULER change, not new coverage; the
  covered total and every area fraction are unchanged; reconciliation
  149,812 + 7,906 = 157,718 still holds. Report BOTH numbers from now on.
  Standing rule unchanged: NEVER transcribe rtcd tables into src/.
- Scope rulings recorded (d1981a3, user decision via lead): A2 = PORT
  build_intra_predictors_high (~208 nb, enc_intra_prediction.c:227-431;
  the highbd smooth family in scope; most highbd helpers already ported);
  A5 = KEEP the Tier-2 emission-dead cluster (~450 nb) NAME-PARKED. The
  section-7 "two open scope rulings" item is CLOSED.
- K3b (section 7) closed as a STALE item: it landed W19-era as 79547e2
  ("W19/A9-K3b: initial-RC context dctor dispatch free + observability",
  K3a preceding at 1e43eef); src/l15_rc/rc_kernel.{h,cpp} present.
  Verified from git history 2026-12-09; nothing to land. The section-7
  "NOT yet committed" wording was outdated.
- NEW WAVE IN PROGRESS: W29/A2. S1 landed (f0fd303:
  buildIntraPredictorsHigh scaffold + no-neighbour early return, ref
  enc_intra_prediction.c:236-301; the commit carries the full RED
  (compile error C2039/C3861) / GREEN (1 case, 16 assertions) / mutation
  P1 killed (CHECK(514 == 513)) evidence trail). Remaining: S2
  neighbour-fill + DC, S3 V/H, S4 PAETH, S5 highbd smooth family, S6
  directional path, S7 filter-intra, then the W29/A2 wave close (A2 row +
  register). The author is PAUSED at a green checkpoint awaiting user
  direction. A2 is not charged until the wave close (the areas row is
  unchanged since the W27 close - correct per convention).
- Fresh instruments, measured INDEPENDENTLY at f0fd303 for this update:
  full build exit 0; ctest 19/19 @ 397.83 s; GATE rebuilt + re-run:
  out.txt 885,347 B / 427 lines / diff 0; tools/coverage.ps1 exit 0:
  TOTAL 113,328/149,812 = 75.6% (pre-ruler equivalent 113,328/157,718 =
  71.9%), areas file 95,059 B sha256:3DC2299402BB85BF, WIRED SHARE 45.1%
  (51,150/113,328), INDEPENDENCE 19/114. Chain audit: 99,922 (the
  erratum-corrected post-W25 baseline) + 13,389 (W28) + 17 (W26) + 0
  (W27) = 113,328 - every wave-close TOTAL reproduces from the corrected
  baseline; the stale-baseline failure mode did NOT recur.
- Baseline for the next wave close (W29/A2): covered 113,328, denominator
  149,812; COPY the TOTAL from the tool's stdout at the close (erratum
  lesson) and report both denominators (ruler rule). +1.0 point = 1,498
  reference lines on the post-ruler scale.
- Docs resynced with this update: README.md progress block and
  docs/project_status.md headline (both now carry 75.6% + the
  dual-denominator disclosure) and docs/todo.md register entry "Post-ruler
  doc sync + Phase-1 close verification".
- Everything else in UPDATE 1 and below remains historical; the
  NAMED-PARK lists remain BINDING.

------------------------------------------------------------------------
## STATUS UPDATE - later on 2026-12-09, POST-PAUSE (this section SUPERSEDES
## sections 1, 2, 4, 5, 10 and 11 below wherever they conflict; those sections
## are kept as the historical pause record, and their NAMED-PARK lists remain
## BINDING - do not re-port a parked span)
------------------------------------------------------------------------

The pause ended; the campaign resumed and both in-flight waves closed on
master. Everything below this block marked "measured" was re-run or re-read
from git on 2026-12-09 at/after 32dc83d.

WHAT HAPPENED SINCE THE PAUSE SNAPSHOT:

- W24/A3 CLOSED and integrated (fast-forward, reflog 02:52): 15 slice
  commits 787bb56..94d4571 + close fb57fdf. 595 nb landed; A3 0.65554 ->
  0.68908 (covered 11,628 -> 12,223). The section-4 "remaining slices"
  list is fully consumed: the S5 OBMC batch landed (a1c97ac
  setup_obmc_center_error 15, 612d5fb get_obmc_mvpred_var 13, 6d8cda6
  obmc_refining_search_sad 34, 85e10cc obmc_full_pixel_search 17), S9
  (b995b72, 15), S10 intrabcHashSearch (0cb73dc, 42), S8 vector utility
  (94d4571, 68). wt_w24_a3 is clean but for its out.txt scratch. The
  section-4 named parks are unchanged and still binding.
- W25/A4 CLOSED and integrated (fast-forward, reflog 04:05): 6 slice
  commits c303cb4..45644cc + close 32dc83d. 143 nb landed (S1 61, S2 66,
  S3 4, S4 partial 12) and ~111 nb NAMED-PARKED under Ruling 2/4 (S4
  remainder get_tx_size_context / cost_tx_size_vartx /
  cost_selected_tx_size ~97 nb MacroBlockD/MdRateEstimationContext walls;
  S5 update_mv_component_stats / av1_update_mv_stats 39 nb NmvContext
  walls). The section-5 in-flight S5 rate_est edits did NOT land -
  wt_w25_a4 is clean of tracked modifications (only the audit CSVs +
  out.txt scratch remain, never committed). A4 0.62735 -> 0.63196
  (covered 19,503 -> 19,646).
- Master UNFROZEN. HEAD at the time of this update: 32dc83d. Section 10's
  roster is stale; section 11's steps 1-3 are DONE (the dispositions above
  ARE the verification step 1 asked for). Steps 4-5 stand.
- LEDGER ERRATUM (correction of record: the docs/todo.md "Post-W25 doc
  sync + ERRATUM" entry): the W25 close quoted TOTAL 99,327 (63.0%) by
  summing its 143 nb onto the PRE-W24 baseline 99,184, skipping W24's
  +595. The measured chain is 99,779 (W24 close) + 143 = 99,922, and a
  fresh tools/coverage.ps1 run at 32dc83d prints TOTAL 99,922/157,718 =
  63.4% (WIRED SHARE 37.8%, 37,744/99,922; INDEPENDENCE 19/114; areas
  file 92,991 B sha256:4F189A016873C664). Per-area fractions were never
  affected. EVERY FUTURE WAVE CLOSE INHERITS 99,922 AS ITS BASELINE, NOT
  99,327. Lesson registered: copy the TOTAL from the tool's stdout at the
  close; never sum it from the previous entry's number.
- Verification at this update (all measured 2026-12-09 at 32dc83d):
  build exit 0; ctest 19/19 @ 379.77 s; GATE rebuilt + re-run (UTF-8-no-
  BOM procedure): out.txt 885,347 B / 427 lines / diff 0.
- Campaign state beyond master (POINT-IN-TIME, re-read off git minutes
  before the docs-sync push; the owners are active agents - do not touch
  their worktrees): w26-a6 tip ab8eec5, +1 over master (W26/A6 S1, TPL
  mv-cost params, 17 nb); w27-a10 at fb990d7, +0; w28-a1 tip cee9cfb,
  +2 over master (W28/S1 b8854b2 q_matrices.h wt_matrix_ref 6,622 nb +
  W28/S2 cee9cfb iwt_matrix_ref 6,767 nb, both charged A1) - the branch
  was RE-CUT during the day, superseding the d35a003 tip observed at the
  first read. Landed total 13,389 nb runs far above the wave-0 7,385 nb
  estimate for this area (measured supersedes the stale estimate; the
  full q_matrices.h surface is ~13,424 lines, so the estimate had
  under-counted the table spans - the lead's close reconciles). At
  observation wt_w28_a1 ALSO carried uncommitted wave-close material
  (docs/todo.md + the coverage_areas.txt A1 row), and its agent reported
  A1 25,823 (96%), TOTAL 113,311 (71.8%), WIRED SHARE 45.1%. Those
  figures cross-check arithmetically against the measured 99,922
  baseline (25,823 - 12,434 = 13,389 = 6,622 + 6,767; 99,922 + 13,389
  = 113,311; wired numerator 37,744 + 13,389 = 51,133 -> 45.1%) but are
  NOT citable until integrated and re-measured on master - a report is
  not a source (evidence contract, case 0). None of the three branches
  is integrated; their closes own their numbers.
- LEAD INTEGRATION WARNING (W28): its close appends the register entry
  at the EOF of docs/todo.md - the post-W25 erratum entry (commit
  764569a) now occupies that same EOF region on master, so expect an
  append-append conflict there; BOTH entries must survive, erratum
  first, and the W28 close must inherit 99,922 + its own integrated
  delta as its baseline, quoted from its OWN post-integration
  coverage.ps1 run (never summed from a pre-merge worktree - the exact
  failure mode the erratum above registers).
- Remaining plan (section 6 stands, updated): finish W26/A6, W27/A10,
  W28/q_matrices.h; then the Phase-2 ruler (denominator 157,718 ->
  149,812, ONE disclosed commit, report BOTH numbers, never transcribe
  rtcd). Section 7 carries: K3b (initial_rc_process.c dctor free body -
  currency NOT re-verified here), the two A2/A5 scope rulings, A11
  adjudicated-closed. Wave-close convention unchanged: lead owns
  coverage_areas.txt + docs/todo.md rows, one row at a time; agents never
  edit the areas file mid-wave.

------------------------------------------------------------------------
## 0. What this campaign is

Raise portable-C coverage of the SVT-AV1 CUDA port from the 60.1% baseline toward
100% of the CLASSIFIED surface, via TDD nano-cycles (one assertion/behavior per
slice; RED evidence mandatory; test + impl land in the SAME commit; suite GREEN at
commit time). Coverage-ONLY: it moves no conformance count and touches no GPU kernel.

- Phase 1 = port the entire classified surface (waves W19-W28). Intermediate
  measurements stay under the ORIGINAL denominator 157,718.
- Phase 2 = after W28, ONE separate fully-disclosed commit aligns coverage.ps1
  arithmetic with its declared rtcd exclusion (denominator 157,718 -> 149,812).
  NEVER transcribe rtcd tables into src/.

NEVER update the vendored reference `third_party/SVT-AV1/` (pinned fd116158a).

------------------------------------------------------------------------
## 1. Measured state at the pause

- Portable-C coverage: **62.9% (99,184 / 157,718)** after the W21/A1 wave close.
  WIRED SHARE 38.1% (37,744). RE-MEASURE via `tools/coverage.ps1` before quoting -
  the metric moves at every wave close.
- Master: **fb990d7** (frozen so both wave branches stay linear for fast-forward).
- ctest 19/19 (~295-320 s); GATE 885,347 B / 427 lines / diff 0.
- cite_check.ps1 reported 706 citations | 697 resolved in-tree | 0 out-of-range |
  9 unresolved (known external: AV1 spec markdown + 3 dav1d internals).
  [Reworded 2026-12-09: the original colon-after-script-name form was
  extracted by the citation auditor as a file:line claim into a 225-line
  script - audit false positive, surfaced when this doc became tracked;
  the pause figure stands.]

Per-area snapshot at the pause (authoritative source = `tools/coverage_areas.txt`;
re-measure, do not trust this table as live):

| Area | Covered | Total | Note |
|------|---------|-------|------|
| A1  | 12,434 | 27,008 | fraction 0.46038 (W21 ledger-reconciled) |
| A2  | 3,198  | 3,478  | |
| A3  | 11,628 | 17,738 | 0.65554 - W24 in progress adds ~391 nb |
| A4  | 19,503 | 31,088 | W25 in progress adds ~254 nb portable |
| A5  | 7,816  | 8,460  | |
| A6  | 7,449  | 13,928 | W26 pending |
| A7  | 995    | 1,436  | |
| A8  | 9,385  | 10,600 | |
| A9  | 5,942  | 5,951  | |
| A10 | 4,065  | 9,662  | W27 pending |
| A11 | 9,504  | 12,028 | adjudicated - no further A11 slices w/o new ruling |
| A12 | 1,413  | 1,612  | |
| A13 | 4,386  | 5,357  | |
| A14 | 1,466  | 1,466  | COMPLETE (100%) |

------------------------------------------------------------------------
## 2. Wave ledger

- W19 done (8556390) - honest state: cleanly-portable remainder ~0.
- W20/A13 done (d2b081e, A13 -> 0.81874).
- W21/A1 done (close fb990d7; slices b57d545..30b790c; 3,895 nb; A1 ledger
  reconciled to a physical ceiling of 13,584).
- W22/A11 done (ee2072b).
- W23/A8 done (dfe1b48).
- **W24/A3 IN PROGRESS (paused mid-wave)** - see section 4.
- **W25/A4 IN PROGRESS (paused mid-wave)** - see section 5.
- W26/A6, W27/A10, W28/q_matrices.h PENDING - see section 6.
- Phase 2 ruler PENDING (after W28).

------------------------------------------------------------------------
## 3. CRITICAL mechanics (read before touching anything)

**Coverage metric**: `tools/coverage.ps1` does NOT measure src/ live and has NO
per-file mode. It reads the per-area `Covered` fraction from
`tools/coverage_areas.txt`, computes `Points = round(loc * Covered)` per area
(coverage.ps1:126-131), and sums. The number ONLY moves when the coverage_areas.txt
fractions are updated - that is judge/lead-maintained WAVE-CLOSE activity, never
per-slice. Do not "fix" other areas mid-wave.

**coverage_areas.txt format**: 6 pipe-delimited fields per row; the rationale field
must contain ZERO prose pipes (an embedded pipe silently splits the row - wave-4
parse-bug episode) and must stay ASCII. A1 row is line 38.

**gap_decomposition.txt is a STATIC ESTIMATE** (lines x 0.5501 = 1 - A1 area
fraction, applied uniformly to every file). Per-file "gap" numbers from it are
MEANINGLESS. The only valid per-file evidence is a fresh agent grep audit. This
struck two lead briefs (W21 remainder estimate, W24 wave-audit gap claim) - never
derive per-file gaps from gap_decomposition.txt.

**Measured-supersedes rule** (W21 S17 precedent): the agent's fresh measured nb
count supersedes stale estimates / park figures. A park estimate that was never
CHARGED means landing that span is a FRESH charge at the measured count (no
double-charge).

**Wave-close ledger convention**: covered = total - named parked spans; boilerplate
+ comments-on-covered-code stay COVERED. A1 CANNOT use baseline+landed stacking -
it must reconcile against physical ceilings (W21 precedent).

------------------------------------------------------------------------
## 4. W24/A3 state (inter prediction + motion estimation) - PAUSED

Branch `w24-a3`, worktree `C:/Users/Dabaski/Documents/Programming Projects/wt_w24_a3`.
Master frozen at fb990d7; branch is LINEAR from master (fast-forward ready).

**8 commits landed = 391 nb** (master..w24-a3):
- 787bb56 S1: init_fn_ptr -> resolveMeFnDispatch (av1me.c:26-91, 66 nb)
- 4b8fb65 S2: init_xd -> MiGrid carrier (adaptive_mv_pred.c:1038-1123, 74 nb)
- cbf5112 S3: mi-map clean utilities copy_mi_map_grid_c + get_mbmi (43 nb)
- 9233410 S4a: init_wm_samples -> WmSampleInfo carrier (23 nb)
- 187c4ee S4b: warped_motion_parameters dispatch-threaded seam (47 nb)
- b9792ea S6-1: full_pixel_diamond (av1me.c:489-558, 61 nb)
- 225800a S6-2: intrabc_full_pixel_exhaustive (av1me.c:566-619, 41 nb)
- 853eb07 S6-3: svt_av1_full_pixel_search (av1me.c:1115-1159, 36 nb)

**IN-FLIGHT UNCOMMITTED at the pause** (agent w24-a3 was told to commit-if-green or
discard-if-red, then stand down - VERIFY the final disposition):
- M src/l5_motion/motion_search.cpp / motion_search.h / tests/test_motion_search.cpp
  (this is the S5 OBMC family work). ?? out.txt (GATE scratch, never commit).

**Remaining W24 slices** (ordered, ~199 nb):
- S5 OBMC batch: #4 setup_obmc_center_error (15 nb), #5 get_obmc_mvpred_var (13),
  #6 obmc_refining_search_sad (34), #7 svt_av1_obmc_full_pixel_search (17) = 79 nb.
  OvfFn dispatch type modeled on ObmcSadFn (caller-supplied flat); ref-plane resolved
  as (refBuf, refStride) flat params - do NOT extend SearchCtx.
- S9: hash_get_first_iterator + iterator ops (~10 nb, hash_motion.c:148).
- intrabc_hash_search (42 nb, av1me.c:1056-1113) - after S9 unblocks; MacroBlockD& xd
  threaded (option (a) ruling).
- S8: vector.c/h (68 nb) - low-priority tail, standalone 1:1 utility in
  l5_motion/vector.{h,cpp}; the hash_motion std::vector deviation stays named.

**W24 named parks** (stay parked, cited - do NOT re-port):
- mcomp subpel family (10+ fns, upsampled/xd wall).
- av1me upsampled_obmc_pref_error / upsampled_setup_obmc_center_error /
  find_best_obmc_sub_pixel_tree_up.
- motion_estimation perform_gm_detection + svt_aom_motion_estimation_b64 (pcs/MeContext).
- global_motion correspondence family (already parked HM1).
- me_context / me_process / me_results ctors (EbPtr/rtcd/thread).
- hash hbd 2x2 twin (HM1 park).
- neighbor_arrays static dctor.
- mi-map pair update_mi_map_enc_dec (29) + update_mi_map (46) = 75 nb walled.
- adaptive_mv_pred.c fully swept: 1,710 ported / 75 parked / 22 non-charged remainder
  = 1,807 true non-blank (total 2,038, 231 blank).

**W24 out-of-partition** (lead disposition after manifest - agent produced
citation-level dependency notes only):
- enc_inter_prediction.c 4 fns: model_rd_for_sb_with_curvfit :629, model_rd_for_sb
  :1983, interpolation_filter_search :2064, svt_aom_inter_pu_prediction_av1 :3816.
- global_me.c 3 drivers (parked).
- inter_prediction asm setters (stay MC1-parked).
- warped_motion highbd twin (stays parked).

**Named integration follow-up** (lead owns, DEFERRED, out of campaign by design):
wire real l17 selectSamples/findProjection (warped_motion.cpp:446 / :292, FLAT params
only) to l5's SelectSamplesFn/FindProjectionFn via an adapter. l5 cannot link l17
(av1_motion links av1_core + av1_gpurt only). MUST be named in the manifest.

**W24 wave close (pending)**: edit coverage_areas.txt A3 row (fraction + rationale,
6 fields, 0 prose pipes, ASCII); append register entry to docs/todo.md after the W21
entry; re-measure coverage.ps1; commit docs/coverage-only paths only.

Realistic W24 outcome (accepted): ~590 nb total lifts A3 ~3.4 pts (0.65554 -> ~0.69).
"A3 to ~100%" is formally OFF the table - the bulk of the wave-0 6,113 nb estimate is
genuinely walled (MacroBlockD/pcs/upsampled_pred/rtcd/EbPtr/thread) and stays
named-parked. The honest residual is the deliverable.

------------------------------------------------------------------------
## 5. W25/A4 state (mode decision + RDO + pc_tree) - PAUSED

Branch `w25-a4`, worktree `C:/Users/Dabaski/Documents/Programming Projects/wt_w25_a4`.
Linear from master fb990d7. **0 commits landed at the pause.**

**AUDIT COMPLETE (major finding)**: the wave-0 11,582 nb estimate is STALE and ~95%
of the true remainder is structurally carrier-walled. The truly portable core is
**~254 nb**. Method: 503-function inventory of the 18 A4 reference files, 755
reference citations extracted from landed l16_rdo + l6_pipeline, mapped onto spans +
snake->camel name matcher, cross-checked by direct symbol grep. Scratch CSVs are
untracked in the worktree root (audit_merged.csv etc.) - never commit them.

**Strikes CONFIRMED** (already landed elsewhere - do NOT re-port or re-charge):
- pass2_strategy.c (863 nb, 36 fns): fully landed in src/l15_rc/rc_arith.cpp by A9E
  (~45 citations covering :23-:1269; charged A9 +72 A4). Wave-0 424 nb estimate dead.
- md_config_process.c svt_av1_build_quantizer (69 nb): landed l3_transforms
  buildQuantTables (transform.cpp:9620). Seam.
- ac_bias.c svt_psy_adjust_rate_light (16) + svt_psy_distortion_hbd (28): landed
  RE4 (psyAdjustRateLight, rate_est.cpp:2250) / MD1. ac_bias.c effectively closed.
- md_rate_estimation.c update_stats + update_part_stats: RE1 named-parked.
- rd_cost.c txb_estimate_coeff_bits: A6C reallocation landed.
- Header estimates (md_process.h 461 etc.) are stale struct-carry counts (AN17
  precedent), not portable fns. md_process.c is CLOSED (0 remainder).

**Rulings issued (all from lead)**:
- Ruling 2 = option (a): land the portable core + name-park the ~7,600 nb walled
  surface. NO flat-carrier breakthroughs (the remainder's primary window is
  ModeDecisionContext/PictureControlSet, both FORBIDDEN under the struct-free
  ruling; a cand_bf carrier would not unblock them). Struct-free ruling STANDS.
- Ruling 3: S4 GO via MacroBlockD flat carrier (not forbidden; AMVP1 precedent);
  S5 GO via NmvContext/NmvComponent flat carrier (conditional on no hidden ctx/pcs
  dep - name-park if one appears).
- Ruling 4: accept name-parks as the close (~254 nb -> A4 ~63.6%); do NOT re-scope
  into a wall-breaking wave.

**Portable slice list (~254 nb)**:
- S1 rd_cost.c PURE tx-size helpers (44 nb): block_signals_txsize :1496, get_vartx_max_txsize
  :1500, get_sqr_tx_size :1548, tx_size_to_depth :1671. BlockSize/TxSize/int only.
- S2 rd_cost.c FLAT-CARRIER tx-size helpers (58 nb): max_block_wide :1509 + max_block_high
  :1520 (thread mb_to_right_edge/mb_to_bottom_edge as int scalars), txfm_partition_update
  :1531 + txfm_partition_context :1568 + set_txfm_ctx :1651 (TXFM_CONTEXT = uint8 array).
- S3 md_rate_estimation.c get_interinter_wedge_bits :24 (4 nb): pure BlockSize->bits.
- S4 rd_cost.c mi-grid helpers (109 nb): get_tx_size_context :1686, set_txfm_ctxs :1658,
  cost_tx_size_vartx :1591, cost_selected_tx_size :1722. MacroBlockD flat carrier.
- S5 md_rate_estimation.c update_mv_component_stats :641 (28) + av1_update_mv_stats :681
  (11) = 39 nb. NmvContext/NmvComponent flat carrier (Mv union landed in l5).

**W25 named-parks (~7,600 nb)** - carrier-walled, enumerated in audit_merged.csv:
- product_coding_loop.c 4,287 nb: TX-search ~1,100 (tx_type_search :4534, perform_dct_dct_tx
  :5520, perform_tx_partitioning :5222, etc. = the A4D wall); full_loop_core family ~917
  (md_core.h:794 threads them as ctx->fullLoopFn, unported); md_encode_block family ~638;
  partition/depth pc_tree ~367; uv-mode-search ~402; CFL drivers ~304; tx neighbor arrays
  ~225; lpd0 cost + misc ~200. ALL consume ctx/pcs/cand_bf/BlkStruct.
- enc_mode_config.c 1,012 nb: sig_deriv_mode_decision_config_default :8981 / _rtc :9578 /
  _allintra :9993 (scs+pcs) + rtime_alloc_ec_ctx_array + set_mfmv_config = the EMC2 park.
- mode_decision.c 844 nb: inter_intra_search :343, wm_motion_refinement :1911,
  obmc_motion_refinement :2221, intra_bc_search :3011, product_full_mode_decision :3882
  + _light_pd1 :3752, pick_interintra_wedge :314, cand_bf ctor/dctor :647-734.
- rd_cost.c 718 nb: inter/full fast cost ~484 (RE3 park) + tx-size helpers (portable, S1/S2).
- md_config_process.c 709 nb: qm_init :215, init_frame_rate_tables :297, motion-field family,
  generate_ibc_data :589, cdef family, kernel_iter+kernel :869-1096 (A6C context-gen wall).
- md_rate_estimation.c 188 nb: update_filter_type_cdf :627, update_palette_cdf :724,
  sum_intra_stats :755, get_me_qindex :1075, get_y_mode_cdf :586 (MacroBlockD/pcs/
  FRAME_CONTEXT-walled, RE1 precedent).

**IN-FLIGHT UNCOMMITTED at the pause** (agent w25-a4 told to commit-if-green or
discard-if-red, then stand down - VERIFY):
- M src/l16_rdo/rate_est.cpp / rate_est.h / tests/test_rate_est.cpp (S5 work).
- ?? audit_a4_line.txt, audit_cites.csv, audit_fn_inventory.txt, audit_inventory.csv,
  audit_map.csv, audit_merged.csv, audit_namemap.csv, out.txt (scratch, never commit).

**W25 wave close (pending)**: same convention as W24 (coverage_areas.txt A4 row +
docs/todo.md register entry + re-measure + docs-only commit).

------------------------------------------------------------------------
## 6. Remaining waves (PENDING)

- **W26/A6** (campaign_100_decomposition.md:223+): coding loop + PCS + block
  structures, 6,479 nb. Partition: src/l6_pipeline/** A6 surfaces (coding_loop.c,
  pd_process.c, src_ops_process.c, pred_structure.c, pic_operators.c,
  block_structures). NOTE: W25 already touched l6_pipeline A4 spans - audit
  span-by-span, never re-charge A6C/A6P/A6Q/A6R landed spans. Expect a similar
  "mostly walled" reality (pcs/ctx walls); audit first.
- **W27/A10** (line ~240): picture management + threading, 5,598 nb. Partition:
  src/l18_picmgmt/**. Expect threading/pcs walls; audit first.
- **W28/q_matrices.h** (line 261): 7,385 nb, labeled LAST. THE largest remaining
  largely-portable win (A1 quantization matrices - data/tables). Audit first.
- **Phase 2 ruler** (line 270, after W28): ONE separate fully-disclosed commit
  aligns coverage.ps1 with its declared rtcd exclusion; denominator 157,718 ->
  149,812; report BOTH numbers. Never transcribe rtcd tables into src/.

------------------------------------------------------------------------
## 7. Other pending items

- **K3b**: initial_rc_process.c:60-68 dctor free body - NOT yet committed (deferred
  to keep master frozen during W24). Land it when master is unfrozen.
- **Two open A2/A5 scope rulings** (deferred, need a user/lead decision):
  build_intra_predictors_high (~208 nb); A5 Tier-2 emission-dead cluster (~450 nb).
- **A11 adjudicated** - no further A11 slices without a new scope ruling.
- **W19 honest state**: cleanly-portable remainder ~0; bounded Tier-2 set ~800 nb A5
  + ~350 nb A2 gated on the scope rulings above.

------------------------------------------------------------------------
## 8. Disciplines / rules (NON-NEGOTIABLE, from AGENTS.md + campaign rulings)

- **TDD nano-cycles**: smallest slice first. RED = failing test (compile error is a
  valid RED). GREEN = minimum code to pass. Suite GREEN at commit time. Test + impl
  land in the SAME commit. No red commits, no test-only commits.
- **RED evidence mandatory in every commit message** (quote the failing doctest line
  or compiler error). Measured values only - never from memory.
- **A test passing on first build must be mutation-checked** (proven discriminating)
  or it counts as a skipped RED.
- **Mutation discipline**: verify build exit code + exe mtime advanced; under /WX
  mutations must not remove parameter references (use `bd - 1`); delete exe+lib
  before mutation-check rebuilds if mtime does not advance; mutants go through the
  edit tool ONLY, never unguarded PowerShell writes (NM3 incident); OOB-class
  condition-inversion mutants REJECTED.
- **Range conditions enumerated, never spot-checked** (R-series): check every value
  a mode/size/index range admits against the reference.
- **Struct-free ruling**: FORBIDDEN carrier classes = pcs / ctx / MacroBlockPlane /
  TranLow. ACCEPTABLE AMVP1-landed carriers: MacroBlockD, SearchCtx, SearchSiteConfig
  (do NOT extend SearchCtx/SearchSiteConfig - thread flat params instead). Break walls
  by flattening consumed windows into flat carriers / caller-supplied dispatch params.
- **Cross-layer dispatch** (S1 precedent): functions implemented in another layer stay
  caller-supplied as function-pointer dispatch params; l5 cannot link l9/l17. A ported
  function body with caller-supplied dispatch = legitimate coverage. Adapter wiring is
  deferred integration work (out of campaign by design) - NAME it.
- **Ruling 3 (seam-vs-duplication)**: "landed somewhere -> seam; landed nowhere ->
  duplication." DEAD branches kept 1:1 + NAMED with NO seam. Reference quirks
  (redundant calls, dead initializers) kept verbatim + named.
- **GATE procedure** (the `1>` trap is fatal - it writes UTF-16LE+BOM, 1,770,750 B
  false fail): build golden_primitives; `$o = & "build\tools\golden_gen\Release\golden_primitives.exe" 2>$null`;
  `[IO.File]::WriteAllText("out.txt", (($o | Out-String) -replace "`r",""), (New-Object Text.UTF8Encoding $false))`;
  diff out.txt vs tools/golden_gen/expected_primitives.txt - must be diff 0 at
  885,347 B / 427 lines. NEVER regenerate expected_primitives.txt; if non-zero, halt.
- **Git integration**: root integrates agent commits via `git merge --ff-only <branch>`
  when linear from master (preserves manifest hashes). Master stays FROZEN during a
  wave. Then full verify (build + ctest 19/19 + GATE diff 0).
- **PowerShell commit messages**: bash heredoc fails; use write-tool temp file +
  `git commit -F <file>` + delete.
- **ASCII-only authoring**: no em-dashes or ANY non-ASCII in source/docs/commits/reports.
  Use "-" or "->". (PowerShell default-encoding writes have corrupted this repo 3x.)
- **Citation rule**: existence/negative-existence claims grep-verified against the
  tree; file:line citations into src/ or tools/ re-verified by tools/cite_check.ps1.
  A CURRENT grep is required, not a month-old verification (W24 S3/S4 stale-citation
  lesson). Deviations/limitations named, never silent.
- **Staging discipline**: persistent unrelated ` M AGENTS.md` + untracked out.txt +
  review_bundle.zip; `git add` specific paths only, confirm with
  `git diff --cached --name-only` before every commit.
- **Verification flake precedent**: a single intermittent failure not reproducing on
  an isolated + full rerun = flake; disclose but do not block.
- **No-double-charge rule**: charge an increment only when the sub-region is not
  already charged; strike + disclose overlaps. Parks were never charged, so landing
  a parked span is a fresh charge at the measured count.

------------------------------------------------------------------------
## 9. Verification commands

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release              # 19 targets, expect 19/19, ~295-320 s
ctest --test-dir build -C Release -R <layer>   # one layer while iterating
```
ctest handles the CUDA toolkit PATH automatically (CMakeLists.txt:16-18).
GATE: see section 8 (the WriteAllText UTF-8-no-BOM procedure; 885,347 B / diff 0).
Instruments (none gate a commit): tools/coverage.ps1 (the metric), tools/cite_check.ps1
(doc audit; filter `-cmatch "resolved in-tree"`), tools/verify_decode4.ps1 (decoder),
tools/doc_audit.ps1 (advisory, always exits 0).

------------------------------------------------------------------------
## 10. Agent / worktree state at the pause

- lead [root] - this session.
- w24-a3 [was running] - W24/A3 writer; stand-down message sent (commit-if-green or
  discard-if-red, report final state, then stop). 8 commits + in-flight S5.
- w25-a4 [was running] - W25/A4 writer; stand-down message sent. 0 commits + in-flight
  S5 + audit CSVs.
- w20-a13 / w22-a11 / w23-a8 / w19-triage / w21-a1 [stood down / inactive].

Worktrees:
- master: `C:/Users/Dabaski/Documents/Programming Projects/Av1_cuda 12.2` (fb990d7, FROZEN).
- wt_w24_a3: `C:/Users/Dabaski/Documents/Programming Projects/wt_w24_a3` (branch w24-a3).
- wt_w25_a4: `C:/Users/Dabaski/Documents/Programming Projects/wt_w25_a4` (branch w25-a4).
- stood-down: wt_w20_a13 (cf65ad9), wt_w21_a1 (30b790c), wt_w22_a11 (8d98c41),
  wt_w23_a8 (411743d).

------------------------------------------------------------------------
## 11. Next steps for the next agent (ordered)

1. **VERIFY final git state** on w24-a3 and w25-a4: `git log master..<branch> --oneline`
   and `git -C <worktree> status --short`. The in-flight S5 work was to be
   commit-if-green or discard-if-red - confirm what actually landed. Do NOT assume the
   commit counts above are final.
2. **Finish W24/A3**: land the remaining slices (S5 OBMC batch, S9, intrabc_hash_search,
   S8 vector) per the rulings in section 4; then the W24 wave close (coverage_areas.txt
   A3 row + docs/todo.md register entry + re-measure + docs-only commit). Integrate via
   `git merge --ff-only w24-a3` after a full verify.
3. **Finish W25/A4**: land the portable core (S1-S5, ~254 nb) per section 5; name-park
   the ~7,600 nb; then the W25 wave close. Integrate after W24 (rebase/cherry-pick, since
   both branch from fb990d7).
4. **Launch W26/A6, W27/A10, W28/q_matrices.h** (section 6). Audit-first for each; expect
   W26/W27 to be mostly walled (audit will confirm) and W28 to be the big portable win.
5. **Phase 2 ruler** after W28 (denominator 157,718 -> 149,812, both numbers reported).
6. **K3b** + the two A2/A5 scope rulings (section 7) when master is unfrozen / decided.

------------------------------------------------------------------------
## 12. Strategic note (for the user / next lead)

Under the struct-free ruling (pcs/ctx carriers forbidden), several areas have
STRUCTURAL coverage ceilings well below 100%: A4's achievable ceiling is ~63.6% +
named parks, and W26 (A6) / W27 (A10) will likely show the same pattern (their
remainders are decision-loop / threading glue tied to pcs/ctx). The "100%" goal is
bounded by that ruling unless the user directs otherwise. The campaign raises coverage
as far as the struct-free architecture allows and documents the residual as named
parks (the W21-A1-ceiling / W24-A3-residual pattern). **W28 (q_matrices.h, 7,385 nb) is
the largest remaining largely-portable win.** The struct-free ruling was NOT overturned
at this pause (it is load-bearing for the port's architecture); flag this to the user if
a wall-breaking wave is wanted.