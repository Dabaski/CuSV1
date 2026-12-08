# Campaign decomposition: portable-C coverage 60.1% -> 100%

Authored 2026-12-08 for the court's 100% directive. This is the ordered
slice list AGENTS.md requires before the loop starts ("If a task looks big,
your first job is to decompose it into an ordered list of small slices
before writing any test. Show that list before starting the loop."). It is
planning, not a slice: no production code, no tests, no metric change lands
here.

## 0. Baseline (measured 2026-12-08, this session)

- tools/coverage.ps1: PORTABLE-C COVERAGE 60.1% (94,730 / 157,718 non-blank
  lines); WIRED SHARE 37.0%; INDEPENDENCE 19/114.
- ctest: 19/19 passed, 297.73 s. GATE: golden_primitives output 885,347 B,
  byte-identical to tools/golden_gen/expected_primitives.txt (diff 0).
- Per-file remaining gap: tools/gap_decomposition.txt, committed with this
  document and produced by tools/gap_decomposition.ps1 (same non-blank-line
  rule and same area globs as coverage.ps1; rtcd files excluded from the
  per-file ranking and reported separately). TOTAL GAP = 55,083 nb; the
  per-area subtotals reconcile exactly to the per-file rows (verified per
  area at authoring).
- Per-area state: A1 45% (12,151/27,008), A2 92% (3,198/3,478),
  A3 66% (11,628/17,738), A4 63% (19,503/31,088), A5 92% (7,816/8,460),
  A6 53% (7,449/13,928), A7 69% (995/1,436), A8 80% (8,444/10,600),
  A9 99% (5,886/5,951), A10 42% (4,065/9,662), A11 73% (8,750/12,028),
  A12 88% (1,413/1,612), A13 37% (1,966/5,357), A14 100% (1,466/1,466).

## 1. The rtcd ceiling - a measured fact that must be decided, not ignored

Facts (all cited against the tree):

1. The metric denominator INCLUDES the four *_rtcd.* files:
   coverage.ps1:142-143 sums every surface file into $totalLines.
2. The same tool reports them as excluded: coverage.ps1:149-152 prints an
   'excluded: *_rtcd.* dispatch' row with Covered = 0.0, and
   coverage.ps1:182-183 declares them among the metric's exclusions
   "(reported below)".
3. The headline divides by the including denominator: coverage.ps1:155
   ($pct = 100.0 * $coveredTotal / $totalLines).
4. Their content is generated dispatch glue: "This file is generated. Do not
   edit." (aom_dsp_rtcd.h:14 and common_dsp_rtcd.h:14); aom_dsp_rtcd.c:32-45
   is the SET_FUNCTION macro family assigning x86 SIMD function pointers per
   EbCpuFlags. Measured non-blank sizes: aom_dsp_rtcd.c 1,426;
   aom_dsp_rtcd.h 2,037; common_dsp_rtcd.c 2,100; common_dsp_rtcd.h 2,343.
   Total 7,906 nb.

Consequence: the classified (area-assigned) surface is
157,718 - 7,906 = 149,812 nb. With every area at fraction 1.0 the metric
reads 149,812 / 157,718 = 94.99%. A literal 100.0% under the CURRENT
arithmetic is unreachable by porting, because the rtcd files select x86 SIMD
implementations by CPU feature and this port replaces that role with NVRTC
JIT kernel dispatch (l2_gpurt) - there is no portable CPU-dispatch surface
to port.

DECISION (two phases, both disclosed, substance first):

- Phase 1 (the substance): port the entire classified surface - all 14 areas
  to fraction 1.0, 55,083 nb of gap, waves W19-W28 below. Every intermediate
  measurement is quoted under the ORIGINAL denominator, so no number in this
  campaign is ever inflated by a ruler change.
- Phase 2 (the ruler): after W28 lands, one separate, fully disclosed commit
  aligns coverage.ps1's arithmetic with its OWN declared exclusion list
  (denominator := classified surface, 149,812; the rtcd row stays visible
  with its line count). The close then reports BOTH numbers:
  149,812/157,718 = 94.99% under the original denominator and 100.0% under
  the aligned one. The Phase 2 commit is revertible at zero cost to the
  ported code; if it is rejected, the substance stands and the headline
  reads 94.99% with all areas at 100%.

What we will NOT do: transcribe the rtcd tables into src/ to "cover" them.
That is coverage of generated platform glue by copy - the shape the repo's
own rules condemn for verbatim data tables (todo.md:2916-2923 names large
verbatim data tables as a gaming vector; todo.md:2946-2951 requires
q_matrices.h - the same shape inside the metric - to be done last and
labeled "table transcription, not encoder progress"). rtcd is strictly
worse: it is dispatch for a CPU feature set this port does not have, and
crediting it would make the metric lie about the port.

## 2. The ordered waves - the slice list

Ordering principle: dependency-driven (primitives before consumers; the
foundational A13 headers before the carriers that cite them), small-gap
areas FIRST to validate the campaign pipeline end-to-end, A10 late
(multi-frame orchestration, todo.md:2940-2944), q_matrices.h LAST
(todo.md:2946-2951). Deviation, named deliberately: todo.md:2925-2944
orders the PRODUCT campaign by risk-adjusted value where the dominant risk
term is golden churn; this campaign is coverage-only (nothing wires into the
emission path), so the churn term is zero and dependencies dominate.

Area -> src layer mapping (inferred from area names and layer directories;
verify against the provenance comments in the tree before porting):
A1->l3_transforms, A2->l4_intra, A3->l5_motion + l17_inter, A4->l16_rdo,
A5->l7_entropy, A6->l6_pipeline, A7->l8_bitstream, A8->l10_filters,
A9->l15_rc, A10->l18_picmgmt, A11->l9_analysis + l11_resize,
A12->l13_palette + l12_convolve, A13->l14_utility, A14->complete (100%).
Every layer has its own src/lN_*/CMakeLists.txt and the top-level
CMakeLists.txt only carries add_subdirectory lines (verified 2026-12-08),
so area-disjoint agents can register tests without touching shared files.

Slice sizing: each file's gap decomposes into 150-300 nb slices (the
precedent sizes: A3F 1,425 nb / 10 commits; A6Q 2,902 nb / 13 commits;
AMVP1 1,523 nb across 23 spans). Each slice is one TDD nano-cycle -> one
commit. The authoritative per-file ranking is tools/gap_decomposition.txt.

### W19 - the tails (A9, A12, A2, A7, A5): 1,630 nb

- A9 rate control (64): rc_vbr_cbr.c 19, initial_rc_process.c 9,
  rc_process.c 9, rc_crf_cqp.c 8, rc_rtc_cbr.c 7, rc_aq.c 6, rc_tables.h 3,
  rc_process.h 3.
- A12 palette + segmentation (199): palette.c 93, blend_a64_mask.c 39,
  segmentation.c 37, k_means_template.h 12, segmentation_params.h 8,
  compute_mean.h 5, segmentation.h 3, segmentation_params.c 2.
- A2 intra prediction (280): intra_prediction.c 193,
  enc_intra_prediction.c 67, intra_prediction.h 15,
  enc_intra_prediction.h 5.
- A7 bitstream + OBU (442): packetization_process.c 267, av1_structs.h 141,
  packetization_reorder_queue.h 18, packetization_process.h 9,
  packetization_reorder_queue.c 7.
- A5 entropy coding (645): entropy_coding.c 373, cabac_context_model.c 151,
  bitstream_unit.c 28, cabac_context_model.h 26, ec_process.c 19,
  bitstream_unit.h 19, entropy_coding.h 14, ec_process.h 6, ec_object.h 4,
  ec_results.h 3, ec_results.c 2.

Rationale: five areas within 645 nb each; the cheapest full-area closes in
the tree and the first end-to-end validation of the campaign loop
(slice -> RED -> GREEN -> layer target -> full suite -> GATE -> commit ->
wave-close frac update).

### W20 - A13 utility + platform + core headers: 3,389 nb

definitions.h 1,196; utility.c 244; common_utils.c 199; svt_malloc.c 184;
svt_malloc.h 184; common_utils.h 181; convolve.c 175; utility.h 142;
svt_psnr.c 141; svt_log.c 91; mathutils.h 74; encoder.h 72;
kernel_dispatch.h 66; svt_log.h 58; convolve.h 55; object.h 54;
av1_common.h 52; random.h 45; filter.h 44; kernel_dispatch.c 39;
svt_time.c 30; svt_psnr.h 25; svt_nvtx.h 23; svt_time.h 15.

Rationale: every later carrier cites these headers; landing them first
keeps later waves from re-deriving shared structures. l14_utility already
holds the A13U/A13V ports; this wave completes the area (36.7% -> 100%).

### W21 - A1 transforms, EXCLUDING q_matrices.h: 7,473 nb

transforms.c 3,775; inv_transforms.c 1,830; full_loop.c 1,313;
coefficients.c 189; inv_transforms.h 186; coefficients.h 102;
transforms.h 54; full_loop.h 24.

Rationale: l3 is the primitive layer A4 (quant/RD), A6 (loop) and A11
(resize/noise) consume. TX1/TX2/TXH1/A1Q/A1R landed the core surfaces; this
wave closes the remainder of the two big C files, full_loop.c and the
coefficient carriers. q_matrices.h is deferred to W28 (labeled).

### W22 - A11 content analysis + temporal filtering: 3,277 nb

temporal_filtering.c 1,023; noise_model.c 602; resize.c 530;
pic_analysis_process.c 492; fft_common.h 220; noise_util.c 98;
noise_model.h 88; fft.c 58; firstpass.c 57; temporal_filtering.h 31;
firstpass.h 25; resize.h 17; noise_util.h 14; pic_analysis_results.h 8;
pic_analysis_results.c 7; pic_analysis_process.h 7.

Rationale: todo.md:2937 ranks A11 first among the big areas
(conformance-free, self-contained, input side of the A4 RDO work). The
A11F wave and the A11 goldens landed the bulk (72.7%); this closes the
tail. The A11 golden harness (70 functions, 600 golden lines) is the
oracle style for this wave's tests.

### W23 - A8 post-filters: 2,157 nb

restoration.c 312; restoration_pick.c 306; deblocking_filter.c 238;
grainSynthesis.c 232; enc_cdef.c 207; deblocking_common.c 159; cdef.c 150;
cdef_process.c 149; rest_process.c 93; super_res.c 63; restoration.h 60;
corner_match.c 44; dlf_process.c 33; cdef_copy.h 20; cdef.h 12;
deblocking_filter.h 12; restoration_pick.h 9; deblocking_common.h 9;
grainSynthesis.h 9; super_res.h 6; dlf_process.h 6; enc_cdef.h 6;
corner_detect.c 5; corner_match.h 5; rest_process.h 4; cdef_process.h 4;
corner_detect.h 4.

Rationale: self-contained post-filter surface at 79.7%; A8W1/A8R/A8D/A8E
landed the bulk and the A8 goldens (deblocking + CDEF) exist as compiled-SVT
oracles for this wave's tests.

### W24 - A3 inter prediction + motion estimation: 6,113 nb

enc_inter_prediction.c 1,222; motion_estimation.c 922; inter_prediction.c
830; adaptive_mv_pred.c 622; av1me.c 354; warped_motion.c 301; mcomp.c 247;
me_context.h 162; inter_prediction.h 154; global_me.c 138;
neighbor_arrays.h 136; ransac.c 125; hash_motion.c 118; global_motion.c
116; me_process.c 101; motion_estimation.h 49; vector.c 46; mcomp.h 43;
av1me.h 30; enc_warped_motion.c 30; enc_inter_prediction.h 29;
warped_motion.h 25; hash.c 24; global_me_cost.c 23; global_motion.h 23;
mv.h 22; vector.h 22; neighbor_arrays.c 21; adaptive_mv_pred.h 19;
ransac.h 19; hash_motion.h 17; me_sb_results.h 16; me_process.h 14;
me_results.h 13; compute_sad.h 10; me_context.c 10; hash.h 10;
enc_warped_motion.h 9; me_results.c 8; me_sad_calculation.h 7;
motion_vector_unit.h 7; global_me.h 7; me_sad_calculation.c 6;
global_me_cost.h 6.

Walls to break (named parks in the layer map; the per-file gaps above are
the authoritative current state): init_fn_ptr - the rtcd vtable wall (66 nb,
A3M park); init_xd - the mi-grid wall (74 nb) + the mi-map mutation quartet
(118 nb); init_wm_samples (23 nb) + warped_motion_parameters (47 nb, needs
warped_motion.c select_samples/projection) (AMVP1 parks). Break-through
technique: struct-free carriers (the AMVP1 carrier-set precedent) - the
rtcd vtable as explicit dispatch parameters, the mi-grid as a flat carrier,
wm_sample_info as a flat carrier over the warped-motion projection.

### W25 - A4 mode decision + RDO + pc_tree: 11,582 nb

product_coding_loop.c 3,733; enc_mode_config.c 3,480; mode_decision.c 1,507;
rd_cost.c 619; md_process.h 461; pass2_strategy.c 424;
md_rate_estimation.c 379; md_config_process.c 362; md_process.c 277;
mode_decision.h 71; md_rate_estimation.h 70; ac_bias.c 63;
enc_mode_config.h 38; rd_cost.h 31; lambda_rate_tables.h 29;
md_config_process.h 15; pass2_strategy.h 13; ac_bias.h 10.

Rationale: the largest single-area gap. RE1-RE4, EMC1/EMC2, MD1, A4M/A4C
landed the rate core, mode config and md_process surfaces; this wave closes
the product_coding_loop / enc_mode_config / mode_decision remainder. NOTE:
this is 1:1 porting of the reference surface, NOT the "RD-lite mode
decision" PRODUCT extension (todo.md:2905-2914) - ported code is coverage;
any emission wiring stays out of this campaign by design.

### W26 - A6 coding loop + PCS + block structures: 6,479 nb

pd_process.c 2,433; src_ops_process.c 937; coding_loop.c 814; pcs.c 654;
pcs.h 536; pred_structure.c 333; pic_operators.c 259; coding_unit.h 116;
pic_operators.h 66; pd_process.h 62; coding_unit.c 62; block_structures.h
57; pred_structure.h 30; coding_loop.h 20; pd_results.h 19; pd_queue.h 15;
block_structures.c 14; src_ops_process.h 13; pd_reorder_queue.h 12;
pd_results.c 11; pd_queue.c 9; pd_reorder_queue.c 7.

Walls to break: the SRC1 pcs/scs/me/tpl dispenser walls (1,449 nb parked
named: the dispenser, tpl_mc_flow, the kernel pair); the five
EbPictureBufferDesc-walled pic drivers (PO1, 172 nb parked); the A6C
context-generation wall. Technique: flat carriers (the RE8A DeblockContext
precedent); EbPictureBufferDesc becomes a stride+plane carrier over the
landed l1 Plane. The A6 golden (block_structures.c/.h, 152 independent
lines) is the oracle style for this wave.

### W27 - A10 picture management + threading: 5,598 nb

enc_dec_process.c 1,694; resource_coordination_process.c 722;
pic_manager_process.c 477; sys_resource_manager.c 469; pic_buffer_desc.c
368; svt_threads.c 286; reference_object.c 215; sys_resource_manager.h 185;
sequence_control_set.h 176; pic_buffer_desc.h 139; sequence_control_set.c
113; encode_context.h 105; svt_threads.h 87; encode_context.c 85;
enc_dec_segments.c 72; reference_object.h 62; enc_dec_process.h 47;
enc_dec_segments.h 44; pic_manager_queue.h 36; enc_dec_results.h 30;
pic_demux_results.h 27; enc_dec_tasks.h 25; pic_manager_process.h 25;
resource_coordination_results.h 24; resource_coordination_process.h 15;
pic_demux_results.c 14; pic_manager_queue.c 14;
resource_coordination_results.c 14; enc_dec_tasks.c 14; enc_dec_results.c
14.

Rationale: multi-frame orchestration last among the big areas
(todo.md:2940-2944). A10P landed l18_picmgmt + 913 nb; this wave closes the
process/resource-manager surface. Named deviation: svt_threads ports as
carrier state, not as live threads (the port is single-threaded host + GPU
kernels).

### W28 - q_matrices.h: 7,385 nb (LAST, labeled)

Table transcription per todo.md:2946-2951: "If it is done at all, do it
last and label it as table transcription, not encoder progress." The wave
lands the 13,424-line data surface through the repo's established mechanism
for verbatim data (committed-extract splits, no hand-transcribed values -
the 13 token-table families precedent) and is labeled COVERAGE-TABLE, not
encoder progress.

### Phase 2 - the rtcd ruler (after W28)

The disclosed denominator alignment of section 1. Separate commit, both
numbers reported, revertible. No src/ code lands in this phase.

## 3. Execution protocol (binding for every slice)

- TDD nano-cycle per AGENTS.md: RED first (failing output captured), GREEN
  minimum, REFACTOR; test + implementation in the SAME commit; RED evidence
  quoted in the commit message; no red commits; no test-only commits.
- ASCII-only authoring; measured values only; citation rule (every file:line
  grep-verified before writing; tools/cite_check.ps1 audits tracked
  markdown).
- One slice = one commit. Every commit: full ctest 19/19 green + GATE
  diff 0. Measured costs: suite ~298 s/run, GATE ~30 s (build target + run
  + byte-compare). The lead runs the integrated tree's suite in the
  background while preparing the next slice and commits only on green.
- Coverage-only discipline: NOTHING wires into the emission path. The nine
  committed .obu artifacts are untouched; GATE stays diff 0 throughout;
  each slice is labeled coverage-only per docs/pre_70_gate_2026-11-15.md.
  The paired-metric rule (todo.md:2921-2923) is reported honestly: the
  decoder-gated conformance count does NOT move in this campaign by design -
  the directive is the coverage number and no decision logic changes. Each
  wave-close report states the conformance count is unchanged and re-quotes
  WIRED SHARE / INDEPENDENCE from the coverage run.
- Area fractions: coverage_areas.txt is JUDGEMENT data (its header, lines
  4-8); only the lead edits it, at wave close, paired with the re-measured
  coverage run and a docs/todo.md section A0 register entry (the wave-close
  commit pattern the campaign history uses).
- Parallelization: area-disjoint agent partitions; each agent works in its
  own git worktree + own build directory (measured: tree 0.4 GB, 101 GB
  free on C:); agents self-verify (layer target during iteration, full
  ctest + GATE before declaring a slice done); the lead integrates by
  cherry-picking slice commits onto master sequentially and re-verifies
  (full suite + GATE on the integrated tree) before each master commit.
  Shared files are lead-only or serialized per the AGENTS.md
  parallel-work protocol: coverage_areas.txt, docs/todo.md,
  tools/golden_gen/*, expected_primitives.txt, top-level CMakeLists.txt.
- ctest handles the CUDA toolkit PATH automatically (CMakeLists.txt:16-18,
  ENVIRONMENT_MODIFICATION path_list_prepend), so agent-side test runs are
  self-contained; direct exe runs need the toolkit bin on PATH (AGENTS.md).

## 4. Slice budget (estimate, flagged as estimate)

At the precedent slice sizes (150-300 nb), the 55,083 nb Phase 1 gap
decomposes into roughly 200-330 slices. Suite time is the dominant fixed
cost (~298 s per commit; ~17-27 h if run strictly serially); background
pipelining and area-parallel agents are what make this feasible. These are
estimates; every number quoted in a commit message or report remains
measured.

## 5. Status

- Wave 0 (this document + the gap instrument): landed with its own commit.
- Next: W19 (tails) - lead; W20 (A13), W22 (A11), W23 (A8) - agent
  partitions, launched 2026-12-08. W21/W24-W28 launch as their
  dependencies close.