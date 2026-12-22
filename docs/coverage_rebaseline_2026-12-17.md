# Coverage rebaseline: A2 pass-3 reset and gap classification (2026-12-17)

> **SUPERSEDED HEADLINE (same day, pass-4 reset):** the A5/A7 over-credit
> correction in `docs/coverage_reset2_2026-12-17.md` (A5 0.9239 -> 0.77411,
> covered 7,816 -> 6,549; A7 0.6929 -> 0.53412, covered 995 -> 767) moved the
> TOTAL from 112,913/149,812 = 75.4% to **111,418/149,812 = 74.4%**
> (pre-ruler 70.6%), WIRED SHARE 44.9% -> 44.2% (49,240/111,418), gap
> 36,899 -> 38,394. The 75.4% / WIRED SHARE 44.9% / 36,899 headline is
> SUPERSEDED; this document's A2 span arithmetic and its 75.4% snapshot
> remain the pass-3 record; use the reset2 doc for the current headline.
> The gap itemization is in `docs/gap_itemization_2026-12-17.md`.

Status: delegated audit executed 2026-12-17; UNCOMMITTED, for lead review.
Owned writes: `tools/coverage_areas.txt` (A2 row only, line 41) and this report.
Not touched: `docs/todo.md`, `docs/project_status.md`, `README.md`, `src/` (another
agent is coding there), every other area row, and every GATE input. No commit.
No build/ctest/GATE run: neither edited file is a build or GATE input; the last
recorded suite state is unchanged by this act.

The rulings recorded below (5a-5d) are ADOPTED DECISIONS delegated by the lead
(the user said "do what you need to do"); they are not presented as user quotes.
The primary records are the A2 re-audit measurement passes 1 and 2, the S7
entry, and the USER DIRECTION entry in `docs/todo.md`.

---

## 1. Headline result (copied from tools/coverage.ps1 stdout, 2026-12-17)

_Pass-3 snapshot, retained as historical record; superseded by the pass-4 reset (see the SUPERSEDED HEADLINE block above and coverage_reset2_2026-12-17.md)._

The post-edit run printed, verbatim:

```
areas file   : coverage_areas.txt (97849 B, sha256:44E1E5CD9010CCD9)
reference    : third_party/SVT-AV1 (pinned snapshot, CHANGELOG 4.2.0)
surface      : 254 files, 157718 non-blank lines
      TOTAL                                         250  149812            112913

PORTABLE-C COVERAGE: 75.4%  (112,913 / 149,812 non-blank lines)
WIRED SHARE: 44.9% of the covered lines are in areas wired into the emission (50,735 / 112,913)
+1.0 point = 1,498 non-blank reference lines
INDEPENDENCE: 19 of 114 test files have a golden/committed oracle (see tools/independence.ps1)
```

Before / after (the A2 row is the only area row changed):

| quantity | before | after | delta |
|---|---:|---:|---:|
| areas file bytes | 95,059 | 97,849 | +2,790 |
| areas file sha256 (first 16) | 3DC2299402BB85BF | 44E1E5CD9010CCD9 | changed |
| A2 fraction | 0.9195 | 0.80017 | -0.11933 |
| A2 covered (Points) | 3,198 | 2,783 | -415 |
| A2 gap | 280 | 695 | +415 |
| covered TOTAL | 113,328 | 112,913 | -415 |
| denominator (post-ruler TOTAL) | 149,812 | 149,812 | 0 |
| denominator (pre-ruler surface) | 157,718 | 157,718 | 0 |
| portable-C coverage (prints) | 75.6% (75.6468%) | 75.4% (75.3698%) | -0.2770 pt |
| pre-ruler equivalent (prints) | 71.9% (71.8548%) | 71.6% (71.5917%) | -0.2631 pt |
| WIRED covered | 51,150 | 50,735 | -415 |
| WIRED share (prints) | 45.1% (45.1345%) | 44.9% (44.9328%) | -0.2017 pt |
| INDEPENDENCE | 19 of 114 | 19 of 114 | 0 |
| gap (denominator - covered) | 36,484 | 36,899 | +415 |

Both denominators are reported because the Phase-2 ruler (2026-12-09) removed
the four `*_rtcd.*` dispatch files from the denominator: 157,718 -> 149,812.
The ruler did not change any covered count; it is a denominator change, so the
same coverage prints 71.9% pre-ruler / 75.6% post-ruler (before this reset) and
71.6% / 75.4% (after). The +415 gap delta is exactly the A2 Points delta; no
other area moved.

Per-area table from the same stdout (covered, gap = lines - covered, printed
cov%). Pass-3 record; superseded by the pass-4 reset above for the TOTAL row
and the A5/A7 rows (A5 6,549 / A7 767 / TOTAL 111,418 / 74.4%). Kept as
historical record:

| id | area | files | lines | covered | gap | cov% | gap story |
|---|---|---:|---:|---:|---:|---:|---|
| A1 | Transform/TX | 9 | 27,008 | 25,823 | 1,185 | 96% | itemized: W21 1,150 carrier-wall park + 35 q_matrices remainder |
| A2 | Intra prediction | 4 | 3,478 | 2,783 | 695 | 80% | itemized by this report: walls 430 + park 19 + headers 246 |
| A3 | Inter prediction + motion estimation | 44 | 17,738 | 12,223 | 5,515 | 69% | asserted, not itemized |
| A4 | Mode decision + RDO + pc_tree | 18 | 31,088 | 19,646 | 11,442 | 63% | asserted, not itemized |
| A5 | Entropy coding (CABAC/OD) | 11 | 8,460 | 7,816 | 644 | 92% | asserted, not itemized |
| A6 | Coding loop + PCS + block structures | 22 | 13,928 | 7,466 | 6,462 | 54% | itemized story: lead audit, named walled components |
| A7 | Bitstream + OBU + headers | 5 | 1,436 | 995 | 441 | 69% | asserted, not itemized |
| A8 | Post-filters (deblock/CDEF/restoration/grain) | 27 | 10,600 | 9,385 | 1,215 | 89% | itemized story: named parks, approximate (~1,200) |
| A9 | Rate control | 17 | 5,951 | 5,942 | 9 | 100% | itemized story: named parks (TPL-lambda wall, mutex, debug, pick-q shell) |
| A10 | Picture management + threading | 30 | 9,662 | 4,065 | 5,597 | 42% | itemized story: all-walled name-park close (component-count inconsistency, see section 10) |
| A11 | Content analysis + temporal filtering | 16 | 12,028 | 9,504 | 2,524 | 79% | itemized story + bounded characterization (see section 7) |
| A12 | Palette + segmentation + misc | 8 | 1,612 | 1,413 | 199 | 88% | asserted, not itemized |
| A13 | Utility + platform + core headers | 24 | 5,357 | 4,386 | 971 | 82% | itemized: parked 971 named walls |
| A14 | C_DEFAULT portable reference kernels | 15 | 1,466 | 1,466 | 0 | 100% | no gap |
| -- | unassigned (drift detector) | 0 | 0 | 0 | 0 | 0% | - |
| -- | excluded: *_rtcd.* dispatch | 4 | 7,906 | 0 | 7,906 | 0% | excluded by ruler, not part of the 149,812 denominator |
| | **TOTAL** | **250** | **149,812** | **112,913** | **36,899** | **75.4%** | |

A9 prints `100%` at `P0` because 5,942/5,951 = 99.849%; its 9-line gap is real
and is classified in the gap table. A14's rationale carries an internal prose
conflict (section 10) but its measured gap is 0.

The `OURS:` line moved from 144,077 to 144,097 non-blank lines between the
pre-edit and post-edit runs because the coding agent was editing `src/l19_encoder`
concurrently; the coverage arithmetic does not read `src/` and is unaffected.
The l3/l4/l5/l6 total printed identically (19,270).

---

## 2. Rulings adopted for the reset

- **5a - plumbing inclusion: INCLUDE the structural plumbing/data layer** by the
  dispatch-chain equivalence. Basis: `coverage_areas.txt:29-32` defines the
  fraction as FUNCTIONAL coverage ("how much of SVT is here"), not our line
  count; the port replaces the reference's table/macro layer with the landed
  size-generic dispatch chains and the equivalent algorithmic tables. The layer
  is itemized exactly in section 5.3 and the alternative (exclude) arithmetic is
  stated in section 6.
- **5b - cross-area attribution: ALLOW with registration.** Charge A2-owned
  reference lines whose ports live cross-layer: `scale_chroma_bsize` (53 nb,
  ported in l17) and the availability predicates + selectors (138 nb, ported in
  l6) = **191 nb**. Registered here and in the A2 row.
- **5c - walls/park: resolved and ratified.** The six struct-free wall functions
  in `enc_intra_prediction.c` (430 nb) are non-portable; `svt_aom_intra_prediction_open_loop_mb`
  (19 nb) is an architecturally superseded park, not a porting gap (grep-verified
  absent from `src/`). Headers (246 nb) stay unclassified and count 0 covered
  under the conservative convention; they are stated as residual.
- **5d - boundary convention: use the slice-cited ranges for the highbd builders
  and family; use disjoint function bodies for everything else.** The slice-cited
  counts are `enc_intra_prediction.c:227-431` = 194 nb and the pass-1 highbd list
  = 305 nb (v/h 18, paeth 10, smooth 71, dc 54, z1 32, z2 31, dr 20, filt_edge 20,
  corner 7, filt_intra 42). Every other function is measured as its disjoint body
  span (declaration line through matching closing brace), which reproduces those
  two slice-cited constructs and the pass-1 lowbd body counts. The pass-2
  lowbd-era 531 figure is corrected in section 5.2.

All counts in this report are NON-BLANK lines over the inclusive line ranges
shown, measured with `[IO.File]::ReadAllLines(path)` filtered on
`Trim().Length -gt 0`, the same `Count-NonBlank` rule as `tools/coverage.ps1`.
Every range and count in the tables below was re-measured from the pinned
reference for this audit; none is copied from the pass-2 estimates except the
slice-cited highbd list, which was independently re-measured and reproduces.

---

## 3. A2 denominator reconciliation

The A2 glob in `tools/coverage_areas.txt` is four files; the denominator is
pinned and unchanged:

| file | non-blank | physical |
|---|---:|---:|
| `Codec/intra_prediction.c` | 2,396 | 2,674 |
| `Codec/enc_intra_prediction.c` | 836 | 901 |
| `Codec/intra_prediction.h` | 184 | 221 |
| `Codec/enc_intra_prediction.h` | 62 | 68 |
| **A2 denominator** | **3,478** | 3,864 |

`coverage.ps1` prints A2 as 4 files / 3,478 lines / covered 2,783 / 80%. The
headers contain declarations, prototypes, table externs and macros (for
example `svt_aom_intra_unit` 18 nb in `enc_intra_prediction.h:24-41`,
`mode_to_angle_map` and the `IntraPredFn` typedefs in `intra_prediction.h`,
and the `CFL_SUB_AVG_FN` macro at `intra_prediction.h:164-204`). They are
counted **0 covered** and carried as residual, per the delegated convention;
section 9 lists the global header-convention question this raises.

---

## 4. `enc_intra_prediction.c`: complete account (836 nb)

| segment | lines | nb | class |
|---|---|---:|---|
| license + includes (prelude) | 1-19 | 17 | 5a boilerplate |
| `get_filt_type` | 20-39 | 16 | ported algorithmic |
| `build_intra_predictors` | 40-226 | 176 | ported algorithmic |
| `build_intra_predictors_high` (slice-cited 5d) | 227-431 | 194 | ported algorithmic |
| `#endif` + two comment lines | 432-435 | 3 | 5a boilerplate |
| `svt_av1_predict_intra_block` | 436-568 | 123 | wall (5c) |
| `svt_av1_intra_prediction` | 569-657 | 81 | wall (5c) |
| `intra_luma_prediction_for_interintra` | 658-718 | 56 | wall (5c) |
| `svt_aom_precompute_intra_pred_for_inter_intra` | 719-731 | 11 | wall (5c) |
| `svt_aom_update_neighbor_samples_array_open_loop_mb` | 732-818 | 80 | wall (5c) |
| `svt_aom_update_neighbor_samples_array_open_loop_mb_recon` | 819-901 | 79 | wall (5c) |
| **sum** | | **836** | |

Checks: ported algorithmic 16 + 176 + 194 = **386**; walls 123 + 81 + 56 + 11
+ 80 + 79 = **430**; 5a boilerplate 17 + 3 = **20**; 386 + 430 + 20 = 836.

The six wall spans are the pass-1 enumeration; grep for
`svt_av1_predict_intra_block`, `svt_av1_intra_prediction`, `update_neighbor_samples`,
`open_loop_mb`, and `precompute_intra` finds no port in `src/` (the gather /
dispatch content lives distributed in the l6 pipeline under the struct-free
calling convention). They are residual 430, not missing portable-C ports.

---

## 5. `intra_prediction.c`: complete account (2,396 nb)

Disjoint partition: 51 function bodies (1,404 nb) + 992 interleaved non-body
lines = 2,396. Bodies classify as ported algorithmic 989 + structural init
bodies 396 + park 19; the 992 gaps are all 5a plumbing/data/boilerplate.

### 5.1 Ported algorithmic function bodies (989 in this file, 1,375 with enc)

**Lowbd-era family: 26 function bodies, 439 nb** (disjoint body spans; this
replaces the pass-2 531 - see 5.2):

| function | body span | nb |
|---|---|---:|
| `svt_aom_is_smooth` | 128-142 | 14 |
| `svt_aom_use_intra_edge_upsample` | 144-151 | 8 |
| `svt_av1_filter_intra_edge_c` | 156-178 | 20 |
| `svt_aom_intra_edge_filter_strength` | 180-249 | 69 |
| `get_dy` | 294-303 | 10 |
| `get_dx` | 309-318 | 10 |
| `svt_av1_dr_prediction_z3_c` | 321-349 | 26 |
| `svt_av1_dr_prediction_z1_c` | 351-383 | 30 |
| `svt_av1_dr_prediction_z2_c` | 386-415 | 29 |
| `svt_cfl_luma_subsampling_420_lbd_c` | 421-431 | 11 |
| `svt_cfl_luma_subsampling_420_hbd_c` | 437-445 | 9 |
| `svt_subtract_average_c` | 451-472 | 22 |
| `dc_128_predictor` | 1043-1052 | 9 |
| `dc_left_predictor` | 1054-1068 | 13 |
| `dc_top_predictor` | 1070-1084 | 13 |
| `dc_predictor` | 1086-1103 | 16 |
| `v_predictor` | 1105-1113 | 8 |
| `h_predictor` | 1115-1123 | 8 |
| `smooth_predictor` | 1125-1150 | 26 |
| `smooth_v_predictor` | 1152-1173 | 21 |
| `smooth_h_predictor` | 1175-1196 | 21 |
| `abs_diff` | 1222-1224 | 3 |
| `paeth_predictor_single` | 1226-1234 | 8 |
| `paeth_predictor` | 1236-1245 | 9 |
| `svt_aom_dr_predictor` | 2335-2354 | 19 |
| `filter_intra_edge_corner` | 2356-2363 | 7 |
| **sum (26 bodies)** | | **439** |

**Highbd family: 16 bodies in 10 pass-1 families, 305 nb** (slice-cited 5d;
each measured count reproduces the pass-1 list):

| family | bodies (span -> nb) | family nb |
|---|---|---:|
| v/h | `highbd_v_predictor` 1202-1210 -> 9; `highbd_h_predictor` 1212-1220 -> 9 | 18 |
| paeth | `highbd_paeth_predictor` 1248-1258 -> 10 | 10 |
| smooth x3 | `highbd_smooth_predictor` 1260-1286 -> 27; `highbd_smooth_v_predictor` 1288-1310 -> 22; `highbd_smooth_h_predictor` 1312-1334 -> 22 | 71 |
| dc x4 | `highbd_dc_128_predictor` 1336-1345 -> 9; `highbd_dc_left_predictor` 1347-1362 -> 14; `highbd_dc_top_predictor` 1364-1379 -> 14; `highbd_dc_predictor` 1381-1399 -> 17 | 54 |
| z1 | `svt_av1_highbd_dr_prediction_z1_c` 2367-2401 -> 32 | 32 |
| z2 | `svt_av1_highbd_dr_prediction_z2_c` 2404-2435 -> 31 | 31 |
| dr predictor | `svt_aom_highbd_dr_predictor` 2437-2457 -> 20 | 20 |
| filter edge high | `svt_av1_filter_intra_edge_high_c` 2459-2480 -> 20 | 20 |
| corner high | `filter_intra_edge_corner_high` 2482-2489 -> 7 | 7 |
| filter intra high | `svt_aom_highbd_filter_intra_predictor` 2549-2595 -> 42 | 42 |
| **sum (16 bodies)** | | **305** |

The pass-1 cited ranges sometimes extend one to three lines past the body
(for example `:1202-1221` includes the `#endif` at 1221; `:2549-2596` includes
the `#endif` at 2596). Those extra lines are blank or preprocessor-only and
contribute 0 non-blank to the function count; the body convention used here
reproduces every pass-1 family number exactly (18+10+71+54+32+31+20+20+7+42 =
305).

**S7: `svt_aom_filter_intra_edge` 2597-2652 = 54 nb.** Ported as
`filterIntraEdgeCuOrigin` (`intra.cpp:1292`, declared `intra.h:157`; S7,
b171b46). The `extend_modes` table it consumes is in the 5a data layer and the
`kExtendModes` entry-for-entry equivalence is recorded in the S7 entry.

**Cross-layer: 191 nb** (5b, registered):

| A2 reference function | body span | nb | port location |
|---|---|---:|---|
| `get_has_tr_table` | 692-703 | 12 | folded into l6 availability rule |
| `svt_aom_intra_has_top_right` | 705-761 | 52 | `pipeline::topRightPx` (`pipeline.cpp:2781`) |
| `get_has_bl_table` | 954-965 | 12 | folded into l6 availability rule |
| `svt_aom_intra_has_bottom_left` | 967-1035 | 62 | `pipeline::bottomLeftPx` (`pipeline.cpp:2770`) |
| `svt_aom_scale_chroma_bsize` | 2492-2544 | 53 | `scaleChromaBsize` (`inter_prediction.cpp:1317`, used at `enc_prediction.cpp:1632`) |
| **sum** | | **191** | |

The two predicates are ported as the l6 Z-order rules (the function-identity
deviation recorded in the pass-2 entry; the CS7/RT21 decoder verification
asserted the equivalence). The l6 port replaces the `has_tr`/`has_bl` table
lookups with the Z-order comparisons; the table lines themselves are in 5a.

**Algorithmic total:** 386 (enc) + 439 + 305 + 54 + 191 = **1,375**.

### 5.2 The 531 correction (the pass-2 lowbd-era figure)

The pass-2 ledger's lowbd-era figure `531` is NOT a disjoint non-blank count.
The pass-2 spans ran from each listed function's declaration line through the
NEXT listed function's declaration line, INCLUSIVE. That sum reproduces 531
exactly by construction, but it triple-mixes lines:

```
531 = 439  disjoint function bodies (26 bodies; section 5.1)
    +  70  interleaved non-body lines inside the union of the spans
    +  22  boundary declaration lines counted in TWO adjacent spans
```

The 70 non-body lines in the union of the four covered blocks:

| block | nb | composition |
|---|---:|---|
| 128-474 | 61 | edge `#define`s 153-154 (2); derivative region 250-293 (40: 1 format-off + 33-line `eb_dr_intra_derivative` table + 1 format-on + 4 comment lines + `divide_round` 1); comments 305-308 (4); comment 320 (1); comment 385 (1); comments 417-420 (4); comments 433-436 (4); comments 447-450 (4); `CFL_SUB_AVG_FN(c)` line 474 (1) |
| 1043-1202 | 4 | `#undef` 1198-1199 (2); `#if` 1201 (1); `highbd_v_predictor` declaration 1202 (1) |
| 1222-1248 | 2 | `#if` 1247 (1); `highbd_paeth_predictor` declaration 1248 (1) |
| 2335-2367 | 3 | comment 2365 (1); `#if` 2366 (1); `highbd_dr_prediction_z1_c` declaration 2367 (1) |
| **sum** | **70** | |

The 22 double-counted boundary declarations are: 144, 156, 180, 294, 309, 321,
351, 386, 421, 437, 451 (11); 1054, 1070, 1086, 1105, 1115, 1125, 1152, 1175
(8); 1226, 1236 (2); 2356 (1). 439 + 70 = 509 = the union of the pass-2 spans;
509 + 22 = 531; 531 - 439 = **92** overstated.

Two of the extra lines are themselves separately charged categories:
`highbd_v_predictor` (1202), `highbd_paeth_predictor` (1248) and
`highbd_dr_prediction_z1_c` (2367) are highbd-family bodies (section 5.1), and
`CFL_SUB_AVG_FN(c)` (474) is a 5a macro line. So the pass-2 531 also crossed
into the highbd family and the macro layer.

Related correction: the pass-2 cross-layer figure 139 included the
`IntraPredFn` declaration line at 1037 (the `967-1037` range). The body count of
`svt_aom_intra_has_bottom_left` is 62 (967-1035); line 1037 is a dispatch-table
declaration and joins the 5a dispatch decls (4 nb total at 1037-1041). The
cross-layer body total is therefore **191**, not 192.

### 5.3 5a structural plumbing/data layer: 1,408 nb

Itemized from the pinned reference. Classes: data tables 509; dispatch / macro /
init 805; boilerplate / provenance / preprocessor 94. (The `enc` prelude and
tail 20 nb are part of the 94.) This layer is INCLUDED under 5a. The alternative
exclude arithmetic is in section 6.

**Data tables - 509 nb:**

| item | span | nb |
|---|---|---:|
| `sm_weight_arrays` | 25-44 | 20 |
| `base_mask` | 46-106 | 61 |
| `even_odd_mask_x` | 108-115 | 8 |
| `eb_dr_intra_derivative` | 252-284 | 33 |
| `extend_modes` | 477-491 | 15 |
| `has_tr_*` availability tables | 502-689 | 185 |
| `has_bl_*` availability tables | 766-951 | 183 |
| dispatch table declarations (`IntraPredFn` x2, `IntraHighPredFn` x2) | 1037-1041 | 4 |
| **sum** | | **509** |

Note on the two availability-table figures: the pass-2 estimate "has_tr ~186,
has_bl 186" included comment/format lines. Measured tables are 185 nb
(502-689) and 183 nb (766-951); the surrounding 3 comment lines (763-765) and
6 clang-format markers are in the boilerplate item. The dispatch declarations
at 1037-1041 are 4 nb (two `IntraPredFn` lines, a blank, two `IntraHighPredFn`
lines; the pass-2 "table defs :1040-1041 (2)" counted only the second pair).

**Dispatch / macro / init - 805 nb:**

| item | span | nb |
|---|---|---:|
| lowbd `intra_pred_sized` macro definition | 1402-1406 | 5 |
| lowbd `intra_pred_sized` instances | 1408-1600 | 190 |
| highbd `intra_pred_highbd_sized` macro definition | 1602-1606 | 5 |
| highbd `intra_pred_highbd_sized` instances | 1608-1814 | 190 |
| `svt_aom_init_intra_dc_predictors_c_internal` body | 1822-1834 | 12 |
| `svt_aom_init_intra_predictors_internal` body | 1836-2333 | 384 |
| `sm_weights_sanity_checks` macro (assert-only; port drops it) | 118-126 | 9 |
| `CFL_SUB_AVG_FN(c)` macro invocation | 474 | 1 |
| edge-filter `#define`s (`INTRA_EDGE_FILT`, `INTRA_EDGE_TAPS`) | 153-154 | 2 |
| `divide_round` macro | 292 | 1 |
| `dc_pred_c` / `highbd_dc_pred_c` declarations | 1817-1820 | 4 |
| `#undef DC_MULTIPLIER_*` | 1198-1199 | 2 |
| **sum** | | **805** |

The `init_*` bodies are function bodies (12 + 384 = 396) that fill dispatch
tables; the port replaces them with size-generic dispatch chains. The two
size-macro families are the reference's 19-shape x 20-entry instantiation DSL
(lowbd 5x4 + 15x2 = 190 instances; highbd 190 instances); the port's
size-generic dispatch chains cover the same shape surface. `CFL_SUB_AVG_FN(c)`
expands the header macro `intra_prediction.h:164-204` into the size-specific
CFL subtract-average wrappers; the port's CFL helpers cover that family.

Reconciliation of the pass-2 plumbing estimate: pass-2 wrote "~1,300" from
has_tr 210 + has_bl 186 + lowbd macro 196 + highbd macro ~200 + init_internal
384 + init_dc 13 + masks ~100 + decls/misc ~10. The measured 1,408 differs
because (a) the "has_tr 210" was the whole 475-689 span, which includes
`extend_modes` 15 + comment 9 + 185 tables + format markers; (b) the masks
figure ~100 is 89 data + 2 format markers + the sanity macro 9 + the prelude
misc 4; (c) the measured itemization includes the license/includes/comments/
preprocessor guards and the enc prelude/tail that the ~1,300 estimate did not
name. The exact itemization above replaces the estimate.

**Boilerplate / provenance / preprocessor - 94 nb:**

| item | span | nb |
|---|---|---:|
| license block | 1-11 | 11 |
| includes | 13-19 | 6 |
| prelude misc (`// clang-format off`, 2 comment lines, `sm_weight_log2_scale`) | 21-24 | 4 |
| clang-format markers | 116, 251, 285, 476, 690, 952 | 6 |
| comments before `get_dy` | 287-290 | 4 |
| comments between `get_dy` and `get_dx` | 305-308 | 4 |
| comment at 320; comment at 385 | 320, 385 | 2 |
| comment header at 417-420; at 433-436; at 447-450 | 417-420, 433-436, 447-450 | 12 |
| comment header before `has_tr_*` tables | 493-501 | 9 |
| comments before `has_bl_*` tables | 763-765 | 3 |
| `#if CONFIG_ENABLE_HIGH_BIT_DEPTH` / `#endif` guards | 1201, 1221, 1247, 1400, 1601, 1815, 2366, 2490, 2548, 2596 | 10 |
| comment at 2365 (`z1` heading); comment at 2403 (`z2` heading); comment at 2546 | 2365, 2403, 2546 | 3 |
| `enc_intra_prediction.c` prelude (license + includes) | 1-19 | 17 |
| `enc_intra_prediction.c` `#endif` + 2 comment lines | 432-435 | 3 |
| **sum** | | **94** |

Check: 509 + 805 + 94 = **1,408**. Of this, `intra_prediction.c` carries 1,388
(992 gaps + 396 init bodies) and `enc_intra_prediction.c` carries 20.

### 5.4 Residual: 695 nb

| residual item | nb | detail |
|---|---:|---|
| walls (5c, ratified non-portable) | 430 | `enc_intra_prediction.c` six functions: 123 + 81 + 56 + 11 + 80 + 79 |
| open-loop park (5c) | 19 | `svt_aom_intra_prediction_open_loop_mb`, `intra_prediction.c:2654-2674`; architecturally superseded; grep of `src/` for `open_loop_mb` returns zero matches |
| headers (unclassified; 0 covered, conservative) | 246 | `intra_prediction.h` 184 + `enc_intra_prediction.h` 62 |
| **sum** | **695** | |

There is no unclassified remainder: 1,375 + 1,408 + 695 = 3,478 exactly. The
"~15 nb remainder" anticipated in the pass-3 package is zero once the 5a layer
is measured exactly; the +15 delta in covered against the package estimate
comes from the correction bundle: lowbd-era -92 (531 -> 439), cross-layer -1
(192 -> 191), plumbing/data +108 (1,300 -> 1,408) = +15 net, which moved
covered from the estimated 2,768 to the measured 2,783.

---

## 6. Covered, fraction, and the exclude-5a alternative

```
covered = algorithmic 1,375 + 5a plumbing/data 1,408 = 2,783
fraction = 2,783 / 3,478 = 0.8001725... -> 0.80017 (5 dp)
Points   = round(3,478 * 0.80017, 0) = round(2,782.99) = 2,783
residual = 430 walls + 19 park + 246 headers = 695
check    = 2,783 + 695 = 3,478
```

The 5-decimal fraction round-trips to 2,783 Points: the three-point window is
[0.8000299, 0.8003163]; 0.80017 is inside it.

**Alternative - exclude 5a (state only; not adopted):** covered = algorithmic
only = **1,375**; fraction = 1,375 / 3,478 = 0.39534 (Points 1,375); residual =
2,103 = walls 430 + park 19 + headers 246 + plumbing/data/boilerplate 1,408.
The adopted include-5a result (2,783 / 0.80017) and the exclude-5a result
(1,375 / 0.39534) bracket the judgement; neither changes any other area or the
denominator.

**Why the recorded 0.9195 is not reproducible and is superseded:** the recorded
3,198 Points is a base ledger figure from 2026-11-15, before W29/S1-S6 (the
highbd builder, `enc_intra_prediction.c:227-431`, 194 nb), before S7 (54 nb),
and when the headers were never classified. The A2 re-audit pass 1 recorded a
lower bound of 219 nb of over-count from the highbd exclusion alone. Under the
conventions adopted here the reset is a from-scratch recount against the pinned
reference and live `src/`, not a delta on 3,198; it lands at 2,783, i.e. 415
below the recorded figure. The old row's "not covered: CFL ... and the highbd
paths" clause is stale: the highbd family is ported and tested, and the old
CS1 +25 was a charge for `cfl_c.c:26-45`, an A14-owned file outside A2's
4-file glob; the A6P +42 is inside the lowbd-era 439 (cfl lbd 11 + cfl hbd 9 +
subtract_average 22 = 42; `CFL_SUB_AVG_FN(c)` is a separate 5a line).
This reset absorbs the W29 + A2a-f + S7 + plumbing package in one measured act,
which is why the headline drops rather than rises: the base was inflated by
more than the uncharged ported package.

No arithmetic was forced to make a fit: the 531 overlapping sum was replaced by
the disjoint 439 and the remaining 1,408 was measured line-by-line, including
the 94 nb of boilerplate/provenance lines. A reader who rejects the 5a
inclusion or the header convention can recompute the fraction from the tables
without re-measuring: 1,375, 2,783, and the component counts are all above.

---

## 7. Gap classification (all areas, post-reset)

Gap = lines - covered, per the stdout table. "Itemized wall/park story" means
the area's row rationale or register entry names the wall/park categories and
offers a count that matches the measured gap (not necessarily a span-level
line ledger). "Asserted, not itemized" means the rationale states what is not
covered (a class list or "remainder") without counts that add up to the gap.

| area | gap | classification | basis and caveats |
|---|---:|---|---|
| A1 | 1,185 | itemized | W21: 1,150 nb carrier-wall parked named + 35 nb q_matrices.h remainder named |
| A2 | 695 | itemized (span-exact) | this report: walls 430 + park 19 + headers 246; every span measured |
| A3 | 5,515 | asserted, not itemized | slices name individual parks, but no gap ledger sums to 5,515 |
| A4 | 11,442 | asserted, not itemized | W25 names ~111 nb parked for that slice only; no full ledger |
| A5 | 644 | asserted, not itemized | "Not covered: every inter symbol; palette/segmentation symbols; non-reduced tx sets; angle-delta != 0; delta_lf" (classes, no counts) |
| A6 | 6,462 | itemized story | lead integration audit: residual ~6,462 named-parked as walled; coding_loop remainder ported-or-parked; pd_process 24 functions PCS/SCS/PDC/queue-walled or functionally A11; pcs.c 1,406 PCS-walled; src_ops orphan tables; SRC1/PO1/A6C parks |
| A7 | 441 | asserted, not itemized | class list (multi-tile, metadata OBU, show_existing_frame, film-grain writer, GM params, level, redundant header, variants); no counts |
| A8 | 1,215 | itemized story (approximate) | named structural parks (FIFO/threading walls, `svt_aom_compute_cross_byte_mask`, trailing dst free) + `svt_sb_compute_cdef_list` (enc_cdef.c:153-184, mi_grid-coupled, parked) + prior-wave-open files; row says "~1,200 nb remain" |
| A9 | 9 | itemized story | named parks: TPL-lambda wall, mutex ops, debug prints, pick-q/rate-allocation shell |
| A10 | 5,597 | itemized story (all-walled close) | W27 lands zero nb as an all-walled name-park close; residual stated as 5,598; components: enc_dec_process.c 2,924 + resource_coordination_process.c 1,247 + pic_manager_process.c 823 + sys_resource_manager.c 810; component sum 5,804 vs stated 5,598 vs measured gap 5,597 (section 10) |
| A11 | 2,524 | itemized story + bounded characterization | "all named-park" list (resize, temporal ME, savedPic ctor, DEBUG_SCALING dead, pic_analysis ctor-dtor + PA4, fft pair HOLD 278, hbd GET_BLOCK_MEAN/GET_NOISE_VAR, "small residuals"); bounded ledger: walls ~787 + residual X 1,037 (per-file bounds: pic_analysis ~580, resize ~293, firstpass ~120, noise_model ~9, fft ~22, scattered ~13) = 1,824; the remaining ~700 is covered only by the named-park list, not individually counted |
| A12 | 199 | asserted, not itemized | "the palette.c remainder (countColorsHighbd, block dimensions, cache, palette_rd_y, search_palette_luma, color-map params/cost/tokenize) + the segmentation ROI-map surface"; no line counts for the remainder (PAL1's 165 parked lines are for the earlier slice) |
| A13 | 971 | itemized | "Parked 971 nb (named walls with carrier-system replacement evidence)" and a named list (kernel_dispatch glue, svt_malloc macros, svt_log shell, EB_NEW/EB_DELETE, get_time, Av1Common, utility macros, definitions.h compiler macros + tx_type_group, svt_nvtx.h); named, no span counts in the row |
| A14 | 0 | none | measured gap 0. Rationale carries a stale park sentence (section 10) |
| **itemized story total** | **18,658** | | 18,412 wall/park-story lines + 246 A2 header residual |
| **asserted, not itemized total** | **18,241** | | 5,515 + 11,442 + 644 + 441 + 199 |
| **total gap** | **36,899** | | 18,658 + 18,241 = 36,899 |

Exact split: itemized story = 18,658 / 36,899 = **50.57%**; asserted not
itemized = 18,241 / 36,899 = **49.43%**. Of the itemized 18,658, 18,412 are
wall/park-story lines and 246 are the A2 header residual (not a wall; counted 0
covered by convention).

**Bridge from the pre-reset gap (36,484):** pre-reset itemized was A1 1,185 +
A6 6,462 + A8 1,215 + A9 9 + A10 5,597 + A11 2,524 + A13 971 = 17,963;
pre-reset not-itemized was A2 280 + A3 5,515 + A4 11,442 + A5 644 + A7 441 +
A12 199 = 18,521; 17,963 + 18,521 = 36,484. The reset moves A2's gap from 280
(recorded remainder, not itemized) to 695 (itemized) and grows the total gap by
415: itemized 17,963 -> 18,658, not-itemized 18,521 -> 18,241, total 36,484 ->
36,899. Against the pre-reset 36,484 the itemized 18,658 is 51.14%, which is the
"~18.7k of 36,484" figure in the brief; the brief's "~17.8k" is 36,484 - 18,658 =
17,826, while the exact post-reset not-itemized count is 18,241 (the difference
is the +415 A2 gap). The four areas the brief names (A3 5,515 + A4 11,442 + A7
441 + A12 199) sum to 17,597; A5's 644 and A2's 695 make up the rest. The
clean, reproducible statement is the table's: **18,658 (50.6%) have a documented
wall/park itemization story, 18,241 (49.4%) are asserted only**, on the 36,899
post-reset gap.

Even the itemized 18,658 is not a pure wall ledger: A2's 246 headers, A2's 19
park, A11's bounded residual X 1,037 (accounting, not all walls), A8's
`svt_sb_compute_cdef_list` algorithmic gap and prior-wave-open files, and A10's
component mismatch all sit inside it. That matters for section 8.

---

## 8. What the 75.4% is, and is not; the parity claim

**It is wall-inclusive reference-line coverage.** `tools/coverage.ps1` divides
covered Points by the full non-rtcd, non-blank reference surface (149,812).
Walls, headers and parks remain in the denominator. The number answers "how
much of SVT's reference line surface is ported or accounted covered under the
area fractions", not "is every portable C function ported".

**It is not a completion measure.** The move from 75.6% to 75.4% is a
ledger-truth correction (A2's recorded 0.9195 was inflated and unreproducible),
not lost porting; and the remaining 36,899-line gap is not 36,899 lines of
missing work: about half has a documented wall/park story, and the ratified
interpretation (a) excludes walls from the parity denominator by definition.
Conversely, a 75.4% figure cannot be read as "75.4% done" either.

**"Goal ACHIEVED under interpretation (a)" is not independently reproducible
from the instruments.** Interpretation (a) (USER DIRECTION, 2026-12-10) reads
"100% portable-C coverage parity" as all portable C surface ported 1:1, walls
excluded from the parity denominator, residual/over-count treated as charge
accounting. The claim rests on the recorded audits (A2 re-audit; W26/W27 scoped
integration audits; A11 bounded characterization) and on assertions such as
"A2 portable list empty except the superseded park", "the remaining A11 surface
is all named-park", and "no cleanly-portable A6 span remains". The instruments
do not compute it:

- `coverage.ps1` has no wall-excluded denominator; it prints the wall-inclusive
  149,812 line fraction only. There is no `walls` field in `coverage_areas.txt`
  and no wall ledger with span counts.
- Only 18,658 of 36,899 gap lines (50.6%) even have an itemized wall/park
  story; 18,241 (49.4%) are asserted only (A3 5,515, A4 11,442, A5 644,
  A7 441, A12 199). A wall-excluded denominator cannot include the walls
  hiding inside an asserted remainder.
- Even the itemized 18,658 is not a wall ledger: 246 A2 header lines, 19 A2
  park lines, A11's bounded 1,037 accounting residual, A8's algorithmic
  `svt_sb_compute_cdef_list` gap and prior-wave-open files, and A10's
  unresolved 5,804-vs-5,598 component counts are inside it.
- Therefore "all portable C surface is ported 1:1" is a claim about an
  asserted classification of the reference lines, not a figure any checked-in
  tool reproduces. It may still be true, but a reader cannot verify it by
  running `coverage.ps1`; the scoped-audit caveat recorded in the handoff
  ("the W26/W27 integration audits were SCOPED passes ... no full span-level
  re-audit of every area was performed") is the honest description.

The A2 pass-3 reset itself is the one area where the wall/park/header split is
now span-exact (this report): within A2, covered 2,783 and residual 695 =
430 walls + 19 park + 246 headers are reproducible from the four files. The
other areas' splits are not at that level yet.

---

## 9. Concrete follow-ups if a wall-excluded metric is wanted

1. **Add an explicit wall/non-portable ledger, do not infer it.** Either a
   sixth field `walls=<nb>` on each area row or a separate
   `tools/nonportable_lines.txt` (one `<area>|<span>|<nb>|<reason>` line per
   wall/park, in the same auditable-data style as `coverage_areas.txt`), with a
   coverage.ps1 cross-check that the wall spans lie inside the area's files and
   do not overlap covered spans. Keep the current wall-inclusive headline
   unchanged and print the wall-excluded number as a SECOND line, e.g.
   `WALL-EXCLUDED: covered / (total - itemized_walls)` plus an explicit
   `UNCLASSIFIED GAP: total - covered - itemized_walls` so the residual stays
   visible. A single fraction cannot be both the wall-inclusive and
   wall-excluded truth; both must print together.
2. **Itemize the 18,241 asserted gap first** (A3 5,515, A4 11,442, A5 644,
   A7 441, A12 199), with an A2-pass-3-style span pass per area. Until then the
   wall-excluded denominator is missing at least those lines' walls.
3. **Tighten the loose itemizations** before relying on them as walls:
   A10 (component sum 5,804 vs stated 5,598 vs measured gap 5,597),
   A8 ("~1,200" approximate; separate the 32-physical-line
   `svt_sb_compute_cdef_list` algorithmic gap from the structural parks),
   A11 (bounded residual X 1,037 and "small residuals"; reconcile the ~700 not
   individually counted), A13 (named 971 walls not span-counted), A9 (9 lines).
4. **Settle one header/boilerplate convention globally.** A2's 246 header lines
   count 0 covered; other areas' header lines (and their license/includes/
   comments) sit implicitly inside their covered counts. For cross-area
   comparability, either (a) declare a header residual bucket on every area row
   and count headers 0 covered (the A2 convention), or (b) count declarations/
   macros as covered when the declared function/value is ported. Do not leave
   it area-by-area. The same question applies to license/includes/comments:
   the 5a layer's 94 nb of boilerplate is included by the functional-coverage
   convention, while A2's headers are excluded; state the rule in
   `coverage_areas.txt` and apply it uniformly.
5. **Fix the stale prose while syncing** (lead owns): A14's rationale says the
   per-size SAD wrappers "remain the named A14 park" while its own SW1
   paragraph says the 44+22 wrapper instances landed (119 nb) and the row
   prints 100% (1,466/1,466); `docs/todo.md`, `docs/project_status.md` and
   `README.md` still quote 75.6% and/or A2 0.9195; `docs/campaign_handoff_2026-12-09.md`
   and the A2 register entries still describe the reset as pending.
6. **Optional second metric, if comment/table density is a concern:** count
   function-body lines only (exclude license, includes, comments, format
   markers and preprocessor lines on both sides), or count code-only non-blank
   lines. That is a new ruler, not a repair of the current one; it would need
   its own baseline and both numbers printed side by side. It would also make
   the A2 5a boilerplate 94 and the other areas' prose stop moving the
   fraction.

---

## 10. Inconsistencies found

1. **Pass-2 lowbd-era 531 is an overlapping sum**, not a disjoint count:
   439 bodies + 70 interleaved non-body lines + 22 double-counted boundary
   declarations = 531 (section 5.2). Its `has_tr ~186`/`has_bl 186` are also
   spans including comments/format lines; measured tables are 185 and 183.
   Consequence: the pass-3 package estimate of ported algorithmic 1,468 is
   **1,375** (-92 lowbd, -1 cross-layer), and the "plumbing ~1,300" estimate is
   **1,408**.
2. **Cross-layer is 191, not 192.** The pass-2 139 for availability included
   the `IntraPredFn` declaration line at 1037; the predicate+selector bodies are
   138, and line 1037 is a dispatch declaration in the 5a 4-line item. With
   `scale_chroma_bsize` 53 the total is 191.
3. **The "~15 nb remainder" in the package estimate is zero.** The exact
   partition reconciles 1,375 + 1,408 + 695 = 3,478 with residual 695 = 430 +
   19 + 246; the estimated +15 in covered is the net of -92 - 1 + 108.
4. **A10 residual arithmetic:** the row states "5,598 nb residual", the measured
   gap is 5,597 (9,662 - 4,065; 9,662 * 0.42072 = 4,064.997 -> 4,065), and the
   four named file counts sum to 5,804 (2,924 + 1,247 + 823 + 810). The row is
   not mine; flagged for the lead / A10 owner. The gap classification uses the
   measured 5,597.
5. **A8 itemization is approximate:** "~1,200 nb remain in the named parks +
   prior-wave-open files" against a measured 1,215 gap; the named CDEF
   algorithmic gap `svt_sb_compute_cdef_list` (`enc_cdef.c:153-184`) is mixed
   into the same bulk as structural parks.
6. **A11 gap is not fully reconciled to 2,524:** the bounded components
   (walls ~787 + residual X 1,037) sum to 1,824; the remaining ~700 is covered
   only by the "all named-park" list. The ledger that "sums exactly to 9,504"
   is the COVERED charge ledger, not the gap. Also, the A11 rationale still
   lists "the fft pair HOLD (278)" as parked, while the A11 register
   correction (`docs/todo.md:4722`) records that park item as STALE - the FFT
   surface landed and was charged 2026-11-02..04 as AN12-AN14. Stale prose,
   not an arithmetic change (covered 9,504, gap 2,524 unchanged).
7. **A14 internal prose conflict:** 100% / gap 0, yet one paragraph says the
   per-size SAD wrappers "remain the named A14 park" while the SW1 paragraph
   says the same 44 `sadMxN`+`sadMxNx4D` and 22 `OBMCSADMxN` instances landed
   (119 nb). Documentation inconsistency; the measured gap is 0.
8. **The brief's "~17.8k asserted"** is 36,484 - 18,658 = 17,826; the exact
   post-reset not-itemized count is 18,241 (section 7).
9. **The brief's "~18.7k itemized of 36,484"** equals the post-reset 18,658
   itemized sum; against the post-reset 36,899 gap the share is 50.57%, and
   against the pre-reset 36,484 it is 51.14%. Both are ~51%.
10. **Old A2 row / register claims:** the prior row's "Not covered: CFL ... and
    the highbd paths" is stale (highbd ported; CS1's `cfl_c.c` charge was
    outside A2's glob); the row's CS1 +25 and A6P +42 are historical charges
    now subsumed by the recount (A6P's 42 is inside the 439; CS1's 25 is not
    charged to A2 at all because the file is A14-owned).
11. **A9's print is 100% but its gap is 9:** the recorded fraction 0.99849
    (5,942/5,951 = 99.849%) rounds to "100%" at `P0`; the gap table carries the
    9 lines. Not an error in the table, but a README/todo reader can misread
    "100%" as zero gap.

---

## 11. Reproduction recipe and verification state

Run the metric from the repo root (PowerShell 5.1; the pipe-capture caveat is
environmental, redirecting to a file is the reliable form):

```
cmd /c "powershell -NoProfile -ExecutionPolicy Bypass -File tools\coverage.ps1 > %TEMP%\cov.txt 2>&1"
```

Expected post-edit lines (the ones section 1 copies): areas file `97849 B,
sha256:44E1E5CD9010CCD9`; `TOTAL ... 250  149812  112913`; `PORTABLE-C
COVERAGE: 75.4% (112,913 / 149,812 non-blank lines)`; `WIRED SHARE: 44.9% ...
(50,735 / 112,913)`; `INDEPENDENCE: 19 of 114`; A2 row `4  3478  80%  2783`.

Span recount: for any range `<a>-<b>` in this report, count
`[IO.File]::ReadAllLines(<file>)` entries whose `Trim().Length -gt 0` over the
1-based inclusive range. Function body ends were obtained by brace-matching
from each declaration line after stripping `//` comments; the tables in
sections 4 and 5 list every body span and every non-body sub-span, and the
totals close on the file-level non-blank counts (2,396; 836; 184; 62). The
A2 row in `tools/coverage_areas.txt` was replaced at line 41 only (verified:
77 lines before and after, exactly one line changed, 0 CR bytes, ASCII-only,
6 fields / 5 pipe separators, wired flag 1); no other row, no `src/`, no GATE
input was touched.

Verification state: `coverage.ps1` was run before and after the edit; the
before run printed `113,328 / 149,812 = 75.6%`, WIRED 51,150, A2 3,198; the
after run is section 1. Build/ctest/GATE were NOT re-run: this act edits only
`tools/coverage_areas.txt` and this report, neither of which is a build or
GATE input; the last recorded suite/GATE state is unchanged. `docs/todo.md`,
`docs/project_status.md`, `README.md` and the handoff were NOT edited (lead
owns the docs); they still quote 75.6% and/or A2 0.9195 and need the sync.
