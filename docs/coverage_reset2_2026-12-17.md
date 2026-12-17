# Coverage reset 2: A5 + A7 over-credit correction and re-measure (2026-12-17)

Status: delegated pass-4 reset executed 2026-12-17; UNCOMMITTED, for lead review.
Owned writes: `tools/coverage_areas.txt` (A5 row line 50 and A7 row line 56 ONLY)
and this report. Not touched: `docs/todo.md`, `docs/gap_itemization_2026-12-17.md`,
`docs/coverage_rebaseline_2026-12-17.md`, `docs/production_program_2026-12-17.md`,
`AGENTS.md`, `README.md`, `docs/project_status.md`, every other area row,
`src/`, `tools/golden_gen`; no commit; no build/ctest/GATE run.
Sources: the pinned reference `third_party/SVT-AV1` (post-4.2.0 snapshot),
`tools/coverage_areas.txt`, the gap itemization sections 2.3, 2.4, 3 and 7, the
rebaseline report, live `src/` greps/reads on 2026-12-17 (another agent was
working in `src/l19_encoder` concurrently; no claim here depends on its new
lines), and `docs/todo.md` section 1.3 (:3344, :3349) and 1.4 (:3353).

The gap itemization found two areas whose recorded covered exceeded what the
live tree supports: A5 (Entropy coding) and A7 (Bitstream + OBU + headers).
Both legacy bases were unaudited scalar judgements carried from row creation
(`c4f95cb`: A5 0.55 -> 4,653; A7 0.40 -> 574). This reset removes both bases
and recounts covered from the pinned reference and the live tree under the
MAX-LIVE-CREDIT convention (credit ALL non-body lines and ALL header lines, so
the reset is a defensible upper bound). The measured values differ from the
task brief in two places; section 2.3 records both and they are used here.

---

## 1. Headline result (copied from `tools/coverage.ps1` stdout, after the edit)

The post-edit run printed, verbatim:

```
areas file   : coverage_areas.txt (102553 B, sha256:1AAE9CAFC551A5C9)
reference    : third_party/SVT-AV1 (pinned snapshot, CHANGELOG 4.2.0)
surface      : 254 files, 157718 non-blank lines
      TOTAL                                         250  149812            111418

PORTABLE-C COVERAGE: 74.4%  (111,418 / 149,812 non-blank lines)
WIRED SHARE: 44.2% of the covered lines are in areas wired into the emission (49,240 / 111,418)
+1.0 point = 1,498 non-blank reference lines
INDEPENDENCE: 19 of 114 test files have a golden/committed oracle (see tools/independence.ps1)
```

Per-area stdout rows for the two edited areas (the rest are unchanged):

```
A5    Entropy coding (CABAC/OD)                      11    8460      77%     6549
A7    Bitstream + OBU + headers                       5    1436      53%      767
```

Before / after (A5 and A7 rows are the only rows changed):

| quantity | before | after | delta |
|---|---:|---:|---:|
| areas file bytes | 97,849 | 102,553 | +4,704 |
| areas file sha256 (first 16) | 44E1E5CD9010CCD9 | 1AAE9CAFC551A5C9 | changed |
| A5 fraction | 0.9239 | 0.77411 | -0.14979 |
| A5 covered (Points) | 7,816 | 6,549 | -1,267 |
| A5 gap | 644 | 1,911 | +1,267 |
| A7 fraction | 0.6929 | 0.53412 | -0.15878 |
| A7 covered (Points) | 995 | 767 | -228 |
| A7 gap | 441 | 669 | +228 |
| covered TOTAL | 112,913 | 111,418 | -1,495 |
| denominator (post-ruler TOTAL) | 149,812 | 149,812 | 0 |
| denominator (pre-ruler surface) | 157,718 | 157,718 | 0 |
| portable-C coverage (prints) | 75.4% (75.3698%) | 74.4% (74.3719%) | -0.9979 pt |
| pre-ruler equivalent (prints) | 71.6% (71.5917%) | 70.6% (70.6438%) | -0.9479 pt |
| WIRED covered | 50,735 | 49,240 | -1,495 |
| WIRED share (prints) | 44.9% (44.9328%) | 44.2% (44.1939%) | -0.7389 pt |
| INDEPENDENCE | 19 of 114 | 19 of 114 | 0 |
| gap (denominator - covered) | 36,899 | 38,394 | +1,495 |

A5 and A7 both have `wired=1` (last field of each row), so the -1,495 covered
delta moves the WIRED numerator by the same -1,495. The other 12 areas and
their denominators are unchanged by this act; the `OURS:` informational line is
src-dependent and not part of the coverage arithmetic (it printed 144,292 lines
in 236 files on the before run and 144,363 on the final after run because the
coding agent was editing `src/` concurrently).

---

## 2. Measurement method, and what it verified vs the task brief

All counts are NON-BLANK lines (`Trim().Length -gt 0`), inclusive spans, the
same rule as `tools/coverage.ps1`. Function bodies were measured with a
brace-matching scanner: a top-level function body runs from the first line of
its signature to the matching closing brace in column 0; comments and
preprocessor guard lines inside that range are counted (the gap itemization
uses the same inclusive-span rule - e.g. `svt_aom_packetization_kernel_iter`
450 nb and `write_modes_b` 449 nb only reproduce under it). Two C constructs
needed explicit handling so the scanner reproduced the itemization's A5 totals
exactly: (1) `#ifdef _MSC_VER ... #else ... #endif` around the two
`av1_get_mv_joint_diff` signatures (`entropy_coding.c:1484-1488`) keeps the
first branch, giving the 9-nb body `:1485-:1493`; (2) preprocessor macro
continuation lines (`cabac_context_model.c:1948-1954`) are not parsed as code,
so `reset_nmv_counter` is `:1956-:1968` = 13 nb, not 14.

### 2.1 A5 file budgets (all reproduce the gap itemization exactly)

| file | non-blank | function bodies | non-body |
|---|---:|---:|---:|
| `Codec/entropy_coding.c` | 4,898 | 4,687 | 211 |
| `Codec/cabac_context_model.c` | 1,981 | 199 | 1,782 |
| `Codec/ec_process.c` | 251 | 200 | 51 |
| `Codec/ec_results.c` | 24 | 12 | 12 |
| `Codec/bitstream_unit.c` | 370 | 249 | 121 |
| **A5 .c total** | **7,524** | **5,347** | **2,177** |
| `.h` files: entropy_coding.h 187 + cabac_context_model.h 346 + ec_process.h 74 + ec_object.h 47 + ec_results.h 36 + bitstream_unit.h 246 | **936** | - | - |
| **A5 denominator** | **8,460** | | |

A5 budgets verified: bodies **5,347**, non-body **2,177** (cabac CDF/data
tables 1,782 of it), headers **936** - all match the brief exactly. The
unported-body LISTS did not: see 2.3.

### 2.2 A7 file budgets (differ from the gap itemization and the brief)

| file | non-blank | function bodies | non-body |
|---|---:|---:|---:|
| `Codec/packetization_process.c` | 869 | 810 | 59 |
| `Codec/packetization_reorder_queue.c` | 23 | 11 | 12 |
| **A7 .c total** | **892** | **821** | **71** |
| `.h` files: packetization_process.h 28 + packetization_reorder_queue.h 57 + av1_structs.h 459 | **544** | - | - |
| **A7 denominator** | **1,436** | | |

The gap itemization wrote "2 .c files 892 (bodies 807, non-body 85)". The
measured split is bodies **821**, non-body **71**. The 14-line difference is
exactly:

- **`svt_aom_packetization_kernel` (`packetization_process.c:961-975`) = 13 nb.**
  It is a real, separate function body (the thread entry wrapper around
  `svt_aom_packetization_kernel_iter`) that the itemization's unported-body list
  did not name and whose lines it left inside the non-body budget. Its code is
  absent from `src/` (only `packetization_kernel_iter` is cited in test park
  comments); it belongs in the unported (a) wall set.
- **`packetization_reorder_entry_ctor` comment line 23** (`//16 should enough
  for show existing frame`) is inside the body span `:20-:26` = 7 nb, not 6. The
  itemization counted the dctor+ctor as 10; under the inclusive-span rule it is
  11. The same inclusive rule gives `push_undisplayed_frame` = 13 nb (two
  comment lines at :128-:129); the itemization's S1 total 58 requires that 13
  (the other six components sum to 3+4+7+11+6+14 = 45; 45+13 = 58, while its
  component list's "push 10" would sum to 55, so the "10" is a transcription
  slip, not a different convention).

### 2.3 Measured vs the task brief and the gap itemization

| item | task brief / itemization | measured | evidence |
|---|---:|---:|---|
| A5 denominator | 8,460 | 8,460 | 2.1 |
| A5 bodies / non-body / headers | 5,347 / 2,177 / 936 | 5,347 / 2,177 / 936 | 2.1 |
| A5 wall bodies | 256 | **274** | 3.2 |
| A5 genuine portable gap bodies | 1,544 | **1,637** | 3.3 |
| A5 unported bodies | 1,800 | **1,911** | 274 + 1,637 |
| A5 ported bodies | 3,547 | **3,436** | 5,347 - 1,911 |
| A5 max live credit | 6,660 | **6,549** | 3,436 + 2,177 + 936 |
| A5 over-credit | 1,156 | **1,267** | 7,816 - 6,549 |
| A7 denominator | 1,436 | 1,436 | 2.2 |
| A7 bodies / non-body / headers | 807 / 85 / 544 | **821 / 71 / 544** | 2.2 |
| A7 unported bodies | 655 | **669** | 2.2 + 4.3 |
| A7 ported bodies | 152 | 152 | 4.2 |
| A7 max live credit | 781 | **767** | 152 + 71 + 544 |
| A7 over-credit | 214 | **228** | 995 - 767 |
| covered TOTAL | 111,543 | **111,418** | 112,913 - 1,267 - 228 |
| post-ruler coverage | 74.5% | **74.4%** (74.3719%) | 111,418 / 149,812 |
| pre-ruler coverage | 70.7% | **70.6%** (70.6438%) | 111,418 / 157,718 |
| WIRED covered / share | 49,365 / 44.3% | **49,240 / 44.2%** | 50,735 - 1,495 |
| gap | 38,269 | **38,394** | 149,812 - 111,418 |

The total difference vs the brief is 125 covered lines (= 1,495 - 1,370):
111 nb from the A5 unported-body list omissions (3.2: 18 wall; 3.3: 93 portable) and
14 nb from the A7 body/non-body split and omitted `svt_aom_packetization_kernel`
(2.2). Section 6.4 reconciles the resulting gap breakdown.

---

## 3. A5 ledger (Entropy coding, denominator 8,460)

### 3.1 Covered, fraction, over-credit

```
denominator = 8,460 = 5 .c 7,524 + 6 .h 936
bodies      = 5,347; non-body = 2,177; headers = 936
unported    = 1,911 = wall 274 + genuine portable 1,637
ported      = 5,347 - 1,911 = 3,436
max live credit = 3,436 + 2,177 + 936 = 6,549
fraction    = 6,549 / 8,460 = 0.7741135... -> 0.77411 (5 dp)
Points      = round(8,460 * 0.77411, 0) = round(6,548.97) = 6,549
gap         = 8,460 - 6,549 = 1,911 (= the unported bodies exactly)
```

The 5-decimal fraction round-trips to 6,549: the 6,549-point window is
[0.7740059, 0.7741232]; 0.77411 is inside it. The historical covered was 7,816
= legacy 0.55 base 4,653 + charges 3,163 (SYM1 436 + wave-11 28 + wave-12 50 +
A5E 818 + A5H 1,831). With the legacy base removed, the recorded covered
exceeds the live maximum by **7,816 - 6,549 = 1,267**; the recorded gap of 644
was 1,267 less than the unported bodies. Under max-live credit the gap 1,911
is exactly the unported bodies (all 2,177 non-body lines and all 936 header
lines are credited).

Note the 18-nb `svt_aom_default_coef_probs` (`cabac_context_model.c:1920-1938`)
is credited as "replaced by the qindex buckets" per the gap itemization; a
stricter reading would add 18 to the genuine gap (covered 6,531). It is kept as
credited so the reset matches the itemization's convention; see section 10.

### 3.2 (a) wall/shell: 274 nb

| file | function | span | nb |
|---|---|---|---:|
| `ec_process.c` | `svt_aom_entropy_coding_kernel_iter` | :140-:276 | 118 |
| `ec_process.c` | `reset_entropy_coding_picture` | :73-:118 | 42 |
| `ec_process.c` | `svt_aom_entropy_coding_context_ctor` | :35-:56 | 18 |
| `ec_process.c` | `svt_aom_entropy_coding_kernel` | :278-:287 | 10 |
| `ec_process.c` | `entropy_coding_reset_neighbor_arrays` | :61-:68 | 7 |
| `ec_process.c` | `rest_context_dctor` | :26-:30 | 5 |
| `ec_results.c` | `entropy_coding_results_ctor` | :16-:21 | 5 |
| `ec_results.c` | `svt_aom_entropy_coding_results_creator` | :23-:31 | 7 |
| `entropy_coding.c` | `svt_aom_entropy_coder_ctor` | :1288-:1303 | 11 |
| `entropy_coding.c` | `entropy_coder_dctor` | :1278-:1286 | 9 |
| `entropy_coding.c` | `svt_aom_reset_entropy_coder` | :1229-:1238 | 8 |
| `entropy_coding.c` | `svt_aom_encode_slice_finish` | :1221-:1227 | 5 |
| `entropy_coding.c` | `svt_aom_entropy_tile_info_ctor` | :1245-:1251 | 7 |
| `entropy_coding.c` | `entropy_tile_info_dctor` | :1240-:1243 | 4 |
| `entropy_coding.c` | `svt_aom_bitstream_ctor` | :1258-:1262 | 5 |
| `entropy_coding.c` | `bitstream_dctor` | :1253-:1256 | 4 |
| `bitstream_unit.c` | `output_bitstream_unit_dctor` | :24-:27 | 4 |
| `bitstream_unit.c` | `svt_od_ec_enc_clear` | :200-:204 | 5 |
| **sum** | | | **274** |

The gap itemization's 256 = ec_process.c 5 fns 195 + ec_results.c 12 +
entropy_coding.c 40 + bitstream_unit.c 9. It omitted **rest_context_dctor** 5
(ec_process.c has 6 bodies totalling 200, not 5 totalling 195; its non-body is
51, not 56) and **three EB_* shell bodies** in `entropy_coding.c`:
`entropy_tile_info_dctor` 4, `bitstream_dctor` 4, `svt_aom_bitstream_ctor` 5
= 13. 18 nb added; measured wall = 274. `bitstream_dctor` /
`svt_aom_bitstream_ctor` are shell bodies the port explicitly parks as
RAII-replaced in `src/l8_bitstream/packet_helpers.h:23,30,40`; the tile-info ctor is already walled
(7 nb) and its dctor is the same shell; `rest_context_dctor` is the
EB_FREE_ARRAY shell of the walled context ctor.

### 3.3 (c) genuine portable gap: 1,637 nb

The itemization's list (24 spans; every span re-measured exact):

| function(s) | file:span | nb |
|---|---|---:|
| `write_modes_b` | `entropy_coding.c:4932-:5418` | 449 |
| `av1_encode_coeff_1d` 179 + `av1_encode_tx_coef_y` 57 + `av1_encode_tx_coef_uv` 98 | `:722-:914`, `:546-:609`, `:611-:717` | 334 |
| `svt_aom_write_modes_sb` 125 + `set_mi_row_col` 39 + `ec_update_neighbors` 58 | `:5423-:5551`, `:4677-:4721`, `:4156-:4216` | 222 |
| `loop_restoration_write_sb_coeffs` 55 + `write_wiener_filter` 42 + `write_sgrproj_filter` 30 + `svt_av1_reset_loop_restoration` 6 | `:4097-:4154`, `:4021-:4062`, `:4064-:4095`, `:4014-:4019` | 133 |
| `write_tx_size_vartx` 37 + `get_tx_size_context` 31 + `write_selected_tx_size` 15 | `:4509-:4553`, `:4590-:4624`, `:4626-:4643` | 83 |
| `write_cdef` 27 + `av1_write_delta_q_index` 16 | `:3981-:4012`, `:3962-:3979` | 43 |
| `svt_av1_encode_dv` 17 + `write_intrabc_info` 12 + `encode_intra_luma_mode_nonkey_av1` 11 | `:4377-:4395`, `:4401-:4412`, `:1046-:1058` | 40 |
| `set_bitstream_level_tier` 123 + `does_level_match` 9 | `:111-:234`, `:101-:109` | 132 |
| `svt_av1_reset_cdf_symbol_counters` 90 + `reset_nmv_counter` 13 + `reset_cdf_symbol_counter` 5 | `cabac_context_model.c:1970-:2059`, `:1956-:1968`, `:1940-:1944` | 108 |
| **subtotal (itemization list)** | | **1,544** |

Three measured omissions (no code hit in `src/`; each named as open work in
`docs/todo.md`), added to the same (c) class:

| function | span | nb | evidence |
|---|---|---:|---|
| `av1_code_tx_size` | `entropy_coding.c:4645-:4675` | 30 | none in src; `docs/todo.md:3344` "TX_MODE_SELECT surface (av1_code_tx_size currently silent at LARGEST)" |
| `code_tx_size` | `entropy_coding.c:4742-:4771` | 29 | none in src; `docs/todo.md:3349` "Inter only: vartx/recursive transform coding (txfm_partition)" |
| `write_inter_segment_id` | `entropy_coding.c:4885-:4921` | 34 | none in src; `docs/todo.md:3353` "Segmentation enabled-path (map + features)"; only its callee `write_segment_id` landed (as `writeSegmentId`, SYM1) |
| **added** | | **93** | |

`av1_code_tx_size` calls the unported `write_tx_size_vartx` /
`write_selected_tx_size`; `code_tx_size` wraps it with the tile/neighbour
pointers; `write_inter_segment_id` is the `pre_skip`/temporal wrapper over the
ported `write_segment_id`. The port's emission is TX_MODE_LARGEST-only and
segmentation-off, so none of the three is composed anywhere. Under full parity
they are portable parity-required (P4). Genuine gap = 1,544 + 93 = **1,637**.

**Tier-2 emission-driver cluster = 1,397 nb** = the itemization's write_modes_b
subtree 1,304 (449 + 334 + 222 + 133 + 83 + 43 + 40) + the 93 added. The
remaining 240 = level derivation 132 + CDF reset counters 108. 1,397 + 240 =
1,637. `encode_intra_luma_mode_nonkey_av1` (11 nb) is needed by M1-a4b's
non-key frame with intra blocks; ruling d1981a3 name-parks the cluster, and
under the full-parity definition (production program phases P2-P5) it is (c),
not a wall.

### 3.4 Credited as ported (not unported)

- `svt_aom_default_coef_probs` 18 (`cabac_context_model.c:1920-:1938`):
  replaced by the qindex buckets (gap itemization convention).
- The ten `rd_cost.c` tx-helper twins, 107 nb in `entropy_coding.c`:
  `block_signals_txsize` 3, `get_vartx_max_txsize` 8, `max_block_wide` 8,
  `max_block_high` 8, `txfm_partition_update` 16, `get_sqr_tx_size` 19,
  `txfm_partition_context` 19, `set_txfm_ctx` 6, `set_txfm_ctxs` 10,
  `tx_size_to_depth` 10. The same helpers are landed as the `rd_cost.c` twins
  in `src/l16_rdo/rate_est.cpp` under W25/S1-S2 and were charged to A4; under
  functional coverage the A5 duplicate bodies are credited through the landed
  twins (cross-area equivalence; disclosed, not charged to A5's 3,163).
- `svt_aom_is_interintra_allowed` 6 (`:4923-:4928`): landed as the same
  conjunction at `l16_rdo::isInterintraAllowed` (`src/l16_rdo/md_slices.cpp:467`,
  `CONFIG_ENABLE_INTER_INTRA` threaded as a parameter).
- The six `svt_aom_get_pred_cdf_single_ref_p1..p6` getters (3 each = 18):
  landed as `getPredCdfSingleRefP1..P6` (`src/l7_entropy/inter_symbols.cpp:910`).
- `svt_od_ec_enc_init` 4: folded into the landed `odEcEncReset`
  (`src/l7_entropy/entropy.cpp:123`) plus the caller's buffer assignment
  (`src/l8_bitstream/packet_helpers.cpp:397`).
- `svt_aom_bitstream_reset` 3, `svt_aom_bitstream_get_bytes_count` 4 and
  `svt_aom_bitstream_copy` 4: landed in `src/l8_bitstream/packet_helpers.cpp`
  (`bitstreamReset`, `bitstreamGetBytesCount`, `bitstreamCopy`), the A7P port.

These 149 nb of the 3,436 ported bodies are replacement/twin credits; the
remaining 3,287 are directly landed A5 surface (legacy od_ec/coeff/intra symbol
charges, SYM1, A5E, A5H, wave-11/12) plus the four renamed intra-symbol
functions the itemization names (`encode_intra_luma_mode_kf_av1`,
`encode_partition_av1`, `write_cfl_alphas`, `encode_intra_chroma_mode_av1`).

### 3.5 Stale prose corrected in the A5 row

- The old clause "Not covered: every inter symbol; palette/segmentation
  symbols; the non-reduced tx sets; angle-delta != 0; delta_lf" is stale for
  its first two classes: A5E 818 landed the inter symbol + context surface and
  SYM1 436 the palette/seg symbols (the gap itemization section 6 records the
  same). The non-reduced tx sets, angle-delta != 0 and delta_lf were never
  span-counted and are not part of the measured 1,911.
- The Tier-2 cluster is measured at **1,397** nb, not "~450" (ruling d1981a3)
  or "~800" (handoff section 7), and includes
  `encode_intra_luma_mode_nonkey_av1` 11 (needed by M1-a4b).
- The structural note is kept: there is no separate `obu.c`/seq-header file in
  this snapshot; the OBU + sequence-header + frame-header writer region
  (`entropy_coding.c:2104-3960`) sits in `entropy_coding.c` and is charged to
  A5, not A7.

---

## 4. A7 ledger (Bitstream + OBU + headers, denominator 1,436)

### 4.1 Covered, fraction, over-credit

```
denominator = 1,436 = 2 .c 892 + 3 .h 544
.c: bodies 821 = ported 152 + unported 669; non-body 71; headers 544
unported    = 669 (all wall/config-dead); genuine portable gap 0
max live credit = ported 152 + non-body 71 + headers 544 = 767
fraction    = 767 / 1,436 = 0.5341226... -> 0.53412 (5 dp)
Points      = round(1,436 * 0.53412, 0) = round(766.996) = 767
gap         = 1,436 - 767 = 669 (= the unported bodies exactly)
```

The 5-decimal fraction round-trips to 767: the 767-point window is
[0.5337744, 0.5344708]; 0.53412 is inside it. The historical covered 995 =
unsupported legacy 0.40 base 574 + A7P 421, of which only 152 nb is in A7's own
files and 269 nb is cross-charged (A5 234, `definitions.h` 18, Globals /
metadata_handle 17). The A7P in-A7 credit is the 152 ported bodies below; the
legacy 574 has no span ledger and is removed. Recorded covered exceeds the live
maximum by **995 - 767 = 228**; the recorded gap 441 was 228 less than the
unported bodies.

### 4.2 Ported bodies: 152 nb

| group | function | span | nb |
|---|---|---|---:|
| S1 | `get_reorder_queue_pos` | `packetization_process.c:81-:83` | 3 |
| S1 | `get_reorder_queue_entry` | `:85-:88` | 4 |
| S1 | `pts_descend` | `:117-:123` | 7 |
| S1 | `push_undisplayed_frame` | `:125-:137` | 13 |
| S1 | `pop_undisplayed_frame` | `:139-:149` | 11 |
| S1 | `sort_undisplayed_frame` | `:151-:156` | 6 |
| S1 | `release_frames` | `:377-:390` | 14 |
| S4 | `count_frames_in_next_tu` | `:90-:115` | 23 |
| S4 | `copy_data_from_bitstream` | `:349-:363` | 12 |
| S4 | `encode_tu` | `:303-:347` | 45 |
| S4 | `encode_show_existing` | `:365-:375` | 8 |
| S4 | `clear_eos_flag` | `:440-:442` | 3 |
| S4 | `set_eos_flag` | `:444-:446` | 3 |
| **sum** | | | **152** |

The itemization's S1 58 is exact. Its component list says "push 10" and
"release_frames 14 - whole-function spans incl. parked shells"; the measured
`push_undisplayed_frame` span `:125-:137` is 13 nb (includes comment lines
:128-:129), which is what makes the S1 components sum to 58. S4's 94 = 23 + 12
+ 45 + 8 + 3 + 3 is exact.

### 4.3 Unported bodies: 669 nb, all (a) wall / config-dead

| file | function | span | nb | why |
|---|---|---|---:|---|
| `packetization_process.c` | `svt_aom_packetization_kernel_iter` | :459-:959 | 450 | fifos / mutexes / wrapper lifetimes / EncodeContext |
| `packetization_process.c` | `svt_aom_packetization_kernel` | :961-:975 | 13 | thread entry wrapper around `_kernel_iter` (measured addition; itemization omitted) |
| `packetization_process.c` | `release_references_eos` | :393-:438 | 42 | SequenceControlSet refs |
| `packetization_process.c` | `collect_frames_info` | :272-:298 | 25 | `svt_av1_get_time` + wrapper deref |
| `packetization_process.c` | `print_detailed_frame_info` | :159-:269 | 102 | config-dead: `DETAILED_FRAME_OUTPUT 0` (`EbDebugMacros.h:44`; guards :41/:158/:277/:866) |
| `packetization_process.c` | `malloc_p_buffer` | :449-:452 | 4 | EB_MALLOC wrapper |
| `packetization_process.c` | `svt_aom_packetization_context_ctor` | :61-:79 | 17 | EbThreadContext/FIFO ctor |
| `packetization_process.c` | `packetization_context_dctor` | :55-:59 | 5 | EB_FREE_ARRAY ctor/dctor shell |
| `packetization_reorder_queue.c` | `svt_aom_packetization_reorder_entry_ctor` | :20-:26 | 7 | EB_NEW/EB_DELETE shell (incl. comment line :23) |
| `packetization_reorder_queue.c` | `packetization_reorder_entry_dctor` | :15-:18 | 4 | EB_DELETE shell |
| **sum** | | | **669** | |

The itemization's 655 = 645 (`kernel_iter` 450 + context ctor/dctor 22 +
`release_references_eos` 42 + `collect_frames_info` 25 + `malloc_p_buffer` 4 +
`print_detailed_frame_info` 102) + reorder-queue dctor+ctor 10. Measured 669 =
645 + `svt_aom_packetization_kernel` 13 + reorder-queue 4+7 = 11. No genuine
portable gap in A7's own five files: A7 owns no syntax writer (the syntax lives
in `entropy_coding.c`, A5).

### 4.4 Stale prose corrected in the A7 row

- The old "Not covered" list is mostly stale: multi-tile `tile_info` loop /
  tile-group OBU (`writeTileInfoMaxTile`, `writeTileInfo`,
  `writeTileGroupHeader`), metadata OBU (`writeObuMetadata`,
  `svt_aom_write_metadata_av1`), `show_existing_frame` (`encode_show_existing`
  in `packet_helpers.cpp`), `frame_size_override` / `frame_size_with_refs`
  (`writeFrameSizeWithRefs`, `writeFrameSize`), film-grain params writer
  (`writeFilmGrainParams`), global-motion params
  (`writeGlobalMotionParams`, `writeGlobalMotion`), bitstream level
  (`writeBitstreamLevel`), and subsampling/bit-depth/color variants
  (`writeColorConfig`, `writeBitdepth`) all landed in l7/l8 (A5H, A7P).
- Redundant frame header is vacuous: `OBU_REDUNDANT_FRAME_HEADER` is an enum
  only, never emitted by the pinned encoder.
- The genuinely unported header items are in A5, not A7's files:
  `set_bitstream_level_tier` 123, `write_cdef` 27, `av1_write_delta_q_index`
  16, non-key luma mode 11.
- The historical A7P +421 charge is kept in the row as a charge, with the
  in-A7/cross-file split stated; the A7 covered is now from bodies, not that
  charge.

---

## 5. Per-area table after the reset (from the post-edit stdout)

| id | area | files | lines | covered | gap | cov% | delta vs rebaseline |
|---|---|---:|---:|---:|---:|---:|---|
| A1 | Transform/TX | 9 | 27,008 | 25,823 | 1,185 | 96% | 0 |
| A2 | Intra prediction | 4 | 3,478 | 2,783 | 695 | 80% | 0 |
| A3 | Inter prediction + motion estimation | 44 | 17,738 | 12,223 | 5,515 | 69% | 0 |
| A4 | Mode decision + RDO + pc_tree | 18 | 31,088 | 19,646 | 11,442 | 63% | 0 |
| A5 | Entropy coding (CABAC/OD) | 11 | 8,460 | 6,549 | 1,911 | 77% | -1,267 covered |
| A6 | Coding loop + PCS + block structures | 22 | 13,928 | 7,466 | 6,462 | 54% | 0 |
| A7 | Bitstream + OBU + headers | 5 | 1,436 | 767 | 669 | 53% | -228 covered |
| A8 | Post-filters (deblock/CDEF/restoration/grain) | 27 | 10,600 | 9,385 | 1,215 | 89% | 0 |
| A9 | Rate control | 17 | 5,951 | 5,942 | 9 | 100% | 0 |
| A10 | Picture management + threading | 30 | 9,662 | 4,065 | 5,597 | 42% | 0 |
| A11 | Content analysis + temporal filtering | 16 | 12,028 | 9,504 | 2,524 | 79% | 0 |
| A12 | Palette + segmentation + misc | 8 | 1,612 | 1,413 | 199 | 88% | 0 |
| A13 | Utility + platform + core headers | 24 | 5,357 | 4,386 | 971 | 82% | 0 |
| A14 | C_DEFAULT portable reference kernels | 15 | 1,466 | 1,466 | 0 | 100% | 0 |
| | **TOTAL** | **250** | **149,812** | **111,418** | **38,394** | **74.4%** | **-1,495 covered / +1,495 gap** |

A9 prints `100%` at `P0` because 5,942/5,951 = 99.849%; its 9-line gap is real
and unchanged. The gap column is `lines - covered` per stdout.

---

## 6. Corrected whole-gap classification

### 6.1 Measured gap by class (all areas, post-reset)

| area | gap | (a) wall surface | (c) genuine portable gap | residual | closes? |
|---|---:|---:|---:|---:|---|
| A3 | 5,515 | 445 | 2,003 | 3,067 | arithmetic closes: 2,448 + 3,067 (bounded) |
| A4 | 11,442 | 776 | 8,595 | 2,071 | closes: 9,371 + 1,989 hdr + 82 non-body |
| A5 | 1,911 | 274 | 1,637 | 0 | closes: 1,911 = unported bodies; non-body 2,177 + headers 936 credited |
| A7 | 669 | 669 | 0 | 0 | closes: 669 = unported bodies; non-body 71 + headers 544 credited |
| A12 | 199 | 0 | 0 | 199 | closes: 128 headers + 71 non-body |
| **five itemized areas** | **19,736** | **2,164** | **12,235** | **5,337** | 19,736 = 14,399 identified unported surface + 5,337 residual |
| A1, A2, A6, A8, A9, A10, A11, A13 (other itemized story) | **18,658** | | | | unchanged from the rebaseline (A1 1,185, A2 695, A6 6,462, A8 1,215, A9 9, A10 5,597, A11 2,524, A13 971) |
| **TOTAL GAP** | **38,394** | | | | |

### 6.2 Exact breakdown and reconciliation

The honest three-line summary of the 38,394-line gap:

1. **Identified unported surface: 14,399 nb** = 14,309 unported function bodies
   + 90 non-body lines of the three A3 driver files.
   - (a) wall surface **2,164 nb** = 2,074 body nb (A3 355 + A4 776 + A5 274 +
     A7 669) + 90 A3 driver non-body.
   - (c) portable and parity-required **12,235 nb** = A3 2,003 + A4 8,595 +
     A5 1,637.
   - By area: A3 2,448 (2,003 + 445) + A4 9,371 (8,595 + 776) + A5 1,911
     (1,637 + 274) + A7 669 (669 + 0) + A12 0 = 14,399.
2. **Accounting/header residual: 5,337 nb** = A3 3,067 + A4 2,071 + A12 199.
   Not a wall claim and not a park claim: header/declaration lines and
   uncredited non-body lines. A5 and A7 contribute 0 here because both credit
   every non-body and header line (2,177 + 936 = 3,113 for A5; 71 + 544 = 615
   for A7).
3. **Other itemized wall/park story: 18,658 nb** (the rebaseline's itemized
   total for A1, A2, A6, A8, A9, A10, A11, A13; unchanged by this reset).

**Reconciliation: 14,399 + 5,337 + 18,658 = 38,394 exactly.**
Equivalently: 19,736 (five itemized areas) + 18,658 (other itemized) = 38,394.

So 37.503% of the 38,394 line gap is identified unported surface, 13.901% is
accounting/header residual, and 48.596% is the other itemized wall/park story.
Of the identified unported surface, 12,235 nb is portable C that full parity
still requires under the parity definition (31.867% of the total gap; most of
it booked by campaign rulings as name-parks) and only 2,164 nb has an
evidenced wall basis (5.636% of the total gap).

| class | nb | share of 38,394 |
|---|---:|---:|
| identified unported surface | 14,399 | 37.503% |
| - wall surface (2,074 body + 90 driver non-body) | 2,164 | 5.636% |
| - portable parity-required (c) | 12,235 | 31.867% |
| accounting/header residual | 5,337 | 13.901% |
| other itemized wall/park story | 18,658 | 48.596% |
| **total** | **38,394** | **100.000%** |

### 6.3 Bridge from the 36,899 rebaseline gap

| move | delta |
|---|---:|
| rebaseline gap (2026-12-17 morning) | 36,899 |
| A5 covered 7,816 -> 6,549 (gap 644 -> 1,911) | +1,267 |
| A7 covered 995 -> 767 (gap 441 -> 669) | +228 |
| **reset-2 gap** | **38,394** |

The +1,495 gap delta is exactly the -1,495 covered delta; no denominator
changed. Relative to the rebaseline's classification: the five itemized areas
(A3, A4, A5, A7, A12) had gap 18,241 (A3 5,515 + A4 11,442 + A5 644 + A7 441 +
A12 199); they now have 19,736; the other itemized 18,658 is unchanged. The
rebaseline's "18,241 asserted, not itemized" is replaced by this report's
area-by-area ledgers for A5 and A7 (A3 5,515 and A4 11,442 remain itemized only
at the level of the gap itemization; A12 199 closes as headers 128 + non-body
71).

### 6.4 Delta vs the task brief's expected 38,269 breakdown

The brief expected gap 38,269 = 14,274 identified unported (2,132 wall + 12,142
portable) + 3,967 accounting/header residual + 20,028 other itemized
(18,658 + 1,370). The measured 38,394 differs by **+125**:

- A5 contributes +111 to the identified unported surface (274 vs 256 wall =
  +18; 1,637 vs 1,544 portable = +93).
- A7 contributes +14 to the identified unported surface (669 vs 655 = +14;
  all wall).
- The accounting/header residual is **5,337**, not 3,967: the old 3,967 was
  the rebaseline's 18,241 - 14,274, i.e. it still carried A5's -1,156 and A7's
  -214 over-credit deductions. Once covered is reset to max-live credit, those
  deductions vanish and the residual is A3 3,067 + A4 2,071 + A12 199 = 5,337.
- The clean measured classification is therefore 14,399 + 5,337 + 18,658 =
  38,394; the brief's "+1,370 over-credit counted as unported" bucket is not a
  gap component under a reset covered (the over-credit is 1,495, removed from
  covered, and the gap is the unported bodies; the brief's 1,370 was only the
  delta of the over-credit against the old 3,967 residual).

---

## 7. What the 75.4% -> 74.4% move is, and is not

**It is a ledger-truth correction, not lost porting.** The two rows' recorded
fractions (A5 0.9239, A7 0.6929) credited lines the live tree does not
support: A5's 4,653 legacy base and A7's 574 legacy base were scalar
judgements from row creation with no span ledger, and the A5 covered 7,816 and
A7 995 exceeded the maximum live credit (all ported bodies + all non-body + all
headers) by 1,267 and 228 respectively. This reset lowers covered by 1,495 and
raises the measured gap by the same 1,495. No `src/` line, no GATE input, no
artifact, and no conformance count changed; the act edits only two area rows
and this report.

**It is still wall-inclusive reference-line coverage, not a completion
measure.** `coverage.ps1` divides credited Points by the full non-rtcd,
non-blank reference surface (149,812). Walls, headers and parks remain in the
denominator. 74.4% does not mean "74.4% done", and 38,394 gap lines are not
38,394 lines of missing work: 12,235 nb of the gap is portable C that full
parity still requires (P2-P5), 2,164 nb is evidenced wall surface, 5,337 nb is
accounting/header residual, and 18,658 nb is the
rebaseline's other itemized wall/park story (which itself is not a pure wall
ledger: A2's 246 headers and 19 park lines, A11's 1,037 bounded residual, A8's
32-line `svt_sb_compute_cdef_list` algorithmic gap, and A10's component
mismatch are inside it).

**Both denominators are reported** because the Phase-2 ruler removed the four
`*_rtcd.*` files from the denominator: 157,718 -> 149,812. The reset changes no
denominator, so the same covered prints 70.6% pre-ruler / 74.4% post-ruler.

---

## 8. Alternative convention (stated, NOT adopted): header = 0

The adopted convention is MAX LIVE CREDIT: credit every non-body line and every
header line, so the reset is an upper bound on what the live tree can support.
An area-by-area header=0 convention (the A2 convention: headers count 0
covered) would be lower and is the recommended global follow-up (section 9):

| quantity | adopted (all headers credited) | header=0 alternative |
|---|---:|---:|
| A5 covered / fraction | 6,549 / 0.77411 | 5,613 / 0.66348 |
| A7 covered / fraction | 767 / 0.53412 | 223 / 0.15529 |
| covered TOTAL | 111,418 | 109,938 |
| post-ruler coverage (prints) | 74.4% (74.3719%) | 73.4% (73.3840%) |
| pre-ruler coverage (prints) | 70.6% (70.6438%) | 69.7% (69.7054%) |
| WIRED covered / share | 49,240 / 44.2% (44.1939%) | 47,760 / 43.4% (43.4427%) |
| gap | 38,394 | 39,874 |

The 1,480 difference is A5's 936 headers + A7's 544 headers. The header=0
alternative is named as a follow-up because the metric currently has no global
header rule: A2's 246 header lines are counted 0, while A5/A7's headers are
now explicitly credited (as an upper bound), and other areas' header lines sit
implicitly inside their covered counts.

---

## 9. Recommendations

1. **Adopt a wall-excluded parity metric with an explicit ledger** (gap
   itemization section 7, rebaseline section 9). Seed
   `tools/nonportable_lines.txt` with the measured wall spans now available:
   A5 274 body nb (section 3.2) + A7 669 body nb (section 4.3) = 943 nb, plus
   the A3 445 / A4 776 walls from the gap itemization; keep the wall-inclusive
   headline and print a second `WALL-EXCLUDED: covered / (total - itemized
   walls)` line plus `UNCLASSIFIED GAP`. Note that this reset's A5/A7 walls are
   body-only; their (credited) non-body and header lines must not enter the
   wall ledger.
2. **Settle one global header/boilerplate convention** and state it in
   `tools/coverage_areas.txt`: either headers count 0 everywhere (A2 rule; then
   A5 -> 5,613, A7 -> 223, section 8) or declarations/macros count covered when
   the declared function/value is ported. Do not leave it area-by-area.
3. **Re-audit the two remaining unaudited legacy bases: A3 (355 nb at row
   creation) and A4 (863 nb pre-RE1).** A5's 4,653 and A7's 574 are removed by
   this reset; A3's 12,223 and A4's 19,646 still rest on bases with no span
   ledger (gap itemization section 1.1). Only after that can a wall-excluded
   ratio be trusted.
4. **Re-open the A5 scope ruling.** The Tier-2 emission-driver cluster is
   1,397 nb (not ~450 or ~800) and includes `encode_intra_luma_mode_nonkey_av1`
   (11 nb), needed by M1-a4b's non-key frame with intra blocks; the measured
   additions `av1_code_tx_size` 30, `code_tx_size` 29, `write_inter_segment_id`
   34 are P4 vartx/segmentation surface. Name-parking it leaves a real parity
   gap and is why the old A5 0.9239 was unreproducible.
5. **Sync the lead-owned docs** (not touched here): `docs/todo.md`, `AGENTS.md`,
   `README.md`, `docs/project_status.md` and `docs/campaign_handoff_2026-12-09.md`
   still quote 75.4% / 36,899 (and older docs 75.6% / A2 0.9195); the current
   numbers are 74.4% (111,418 / 149,812), pre-ruler 70.6%, WIRED 44.2%
   (49,240 / 111,418), gap 38,394. Also correct the two gap-itemization
   arithmetic sites so later readers do not re-derive the old figures:
   A7 bodies/non-body are 821/71 (not 807/85) and unported bodies 669 (not
   655); A5 wall bodies 274 (not 256), genuine 1,637 (not 1,544), unported
   1,911 (not 1,800), over-credit 1,267 (not 1,156); A7 over-credit 228 (not
   214).
6. **Keep A5/A7 cross-charge accounting visible.** SYM1's 436, A5E's 818 and
   A5H's 1,831 are historical charges; A7P's 421 has 152 in-A7 and 269
   cross-file. This reset's covered is body-based, not charge-sum-based, so
   the charges are history in the rows, not the current arithmetic.

---

## 10. Cautions, estimates, and what this reset does not prove

- Covered remains an area scalar fraction times the area's measured lines;
  `coverage.ps1` never counts covered per line. This reset's A5/A7 covered is
  derived from the unported-body ledger (bodies total minus unported), which is
  the strongest form available here but is still a classification of bodies,
  not a per-line instrumentation.
- The unported-body classification rests on function-name/camel matching over
  the pinned reference + direct `src/` greps/reads + manual false-positive
  repair, same as the gap itemization. The itemization's caveat stands:
  functions under 5 nb and non-function data lines were not individually
  re-audited; a missed unported tiny helper would move a few nb from ported to
  unported. The 111 nb of A5 additions were individually verified: each has
  zero code hits in `src/`, and the three emitters are named as open work in
  `docs/todo.md`.
- The 149 nb of replacement/twin credits in A5 are a functional-coverage
  judgement; if the lead prefers strict in-area charging, the two debatable
  ones are `svt_aom_default_coef_probs` 18 (replaced by buckets, not ported)
  and `svt_aom_is_interintra_allowed` 6 (twin in l16_rdo, not in l7). Treating
  both as unported would lower A5 by 24 nb: covered 6,525, fraction 0.77128,
  gap 1,935, TOTAL 111,394, 74.4% (74.3544% -> still prints 74.4%), gap 38,418.
  The tx-helper twins 107 and the single_ref getters 18 are landed functions
  with the same names/arithmetic and are not debatable in the same way.
- A5's ported 3,436 includes 107 nb of tx-helper twins charged to A4 (W25), so
  A4's and A5's covered counts overlap on that surface by design (cross-area
  equivalence). The gap itemization already flags cross-charges for A7P,
  SYM1, CS1 and A12P; this is one more to record.
- A7's bodies 821/non-body 71 are measured and the itemization's 807/85 is
  corrected here; the 14-line difference changes A7's max live credit from 781
  to 767. This is the one place where a task-brief budget itself was wrong, not
  only a list.
- The gap classification for A3 (5,515), A4 (11,442) and A12 (199) is carried
  from the gap itemization unchanged; this report only re-derived A5, A7 and
  the totals. A3/A4's itemization remains a bounded estimate (section 5 of the
  gap itemization), and A10's component mismatch (5,804 vs 5,598 vs measured
  5,597) remains as flagged in the rebaseline.
- No build, ctest or GATE run was performed for this act. Neither edited file
  is a build or GATE input; the last recorded suite/GATE state is unchanged
  (ctest 20/20 at 386.81 s, GATE 886,881 B / 430 lines, 2026-12-17 at fb556f1;
  the coding agent was running ctest/build concurrently in the main tree).
- No commit was made; the lead owns the docs sync and the commit.

---

## 11. Reproduction recipe and verification state

From the repo root (PowerShell 5.1; redirecting to a file is the reliable form):

```
cmd /c "powershell -NoProfile -ExecutionPolicy Bypass -File tools\coverage.ps1 > %TEMP%\cov_reset2.txt 2>&1"
```

Expected post-edit lines: areas file `102553 B, sha256:1AAE9CAFC551A5C9`;
`TOTAL ... 250  149812  111418`; `PORTABLE-C COVERAGE: 74.4% (111,418 /
149,812 non-blank lines)`; `WIRED SHARE: 44.2% ... (49,240 / 111,418)`;
`INDEPENDENCE: 19 of 114`; A5 row `11  8460  77%  6549`; A7 row `5  1436
53%  767`. The before run printed the rebaseline values: `97849 B,
sha256:44E1E5CD9010CCD9`, TOTAL 112,913, 75.4%, WIRED 50,735, A5 7,816, A7 995.

Span recount: for any range `<a>-<b>`, count `[IO.File]::ReadAllLines(<file>)`
entries whose `Trim().Length -gt 0` over the 1-based inclusive range, on
`third_party/SVT-AV1/Source/Lib/Codec/<file>`. The A5 24 itemization spans +
the 3 added spans + the 18 wall spans + the 18 credited spans (default_coef_probs
1, tx twins 10, is_interintra 1, single_ref getters 6) and the A7 13 ported + 10
unported spans were each re-counted by that rule; the ledgers close
on the file-level non-blank counts (A5 7,524 + 936 = 8,460; A7 892 + 544 =
1,436).

Edit verification on `tools/coverage_areas.txt`: 77 lines before and after;
exactly two lines changed (line 50 A5, line 56 A7); 0 CR bytes; 0 non-ASCII
bytes; A5 and A7 rows each have 6 fields / 5 pipe separators, wired flag 1, no
`|` inside the rationale; every other row, every glob, and every file is
byte-identical to the pre-edit state. The rebaseline A2 row already matches
HEAD, so `git diff` vs HEAD is exactly the A5/A7 two-line change
(`2 insertions(+), 2 deletions(-)`).

Verification state: `coverage.ps1` was run before and after the edit; the
after run is section 1. Build/ctest/GATE were NOT re-run (the edited files are
neither build nor GATE inputs). `docs/todo.md`, `AGENTS.md`, `README.md`,
`docs/project_status.md`, the handoff, the gap itemization, the rebaseline
report and all `src/` files were NOT edited (lead owns the docs/commit).
