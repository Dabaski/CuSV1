# Gap itemization: the 18,241 asserted uncovered lines (2026-12-17)

> **ERRATA / superseded arithmetic (same day, pass-4 reset):** this audit's
> A5 and A7 counts were refined by the A5/A7 coverage reset
> (`docs/coverage_reset2_2026-12-17.md`, adopted): A5 unported = **1,911**
> (wall 274 + genuine 1,637; three further unported emitters av1_code_tx_size
> 30, code_tx_size 29, write_inter_segment_id 34; plus rest_context_dctor 5
> and three EB_* shell bodies 13), covered 6,549, gap 1,911; A7 unported =
> **669** (kernel body 13 + reorder-queue 11 added), covered 767, gap 669.
> The whole-gap breakdown after the reset is: 14,399 identified unported
> (2,164 wall + 12,235 portable: A3 2,003 + A4 8,595 + A5 1,637) + 5,337
> header/non-body residual + 18,658 other itemized wall/park = **38,394**
> (TOTAL 111,418/149,812 = 74.4%). This document's A5/A7 sections and totals
> table retain the pre-reset numbers (1,800/655, 18,241, 3,967) as the audit
> trail; use the reset doc and the errata numbers for the final ledger.
>
> **ERRATA 2 (P2 scope audit, `docs/p2_m2_searched_me_design_2026-12-17.md`
> sec 0; 2026-12-17): the itemized portable surface is a FLOOR, not a
> ceiling.** Measured refinements not yet rolled into the 12,235 headline:
> (1) 17 nb of the A3 list is already landed under a renamed port symbol
> (`svt_aom_highbd_blend_a64_hmask_16bit_c` -> `highbdBlendA64Hmask16bit`,
> `src/l17_inter/enc_prediction.cpp:744-773`), so effective listed A3 is
> 1,986; (2) +122 nb unlisted A3 P2 dependencies (`calc_target_weighted_pred`
> 56, `intra_luma_prediction_for_interintra` 55 + precompute 11), unported A3
> ~2,108 (1,866 P2 + 242 hbd P4); (3) +934 nb unlisted A4 bodies
> (`full_loop_core` 183 + `_pd0` 523 + `_light_pd1` 153 + `calc_scr_to_recon_dist`
> 50 + `coding_loop_context_generation` 19 + `init_fast_loop` 6), A4
> unported >= 9,529; (4) +90 nb inter rate fill parked inside the "ported"
> `estimate_syntax_rate` (md_rate_estimation.c:270-363; `rdo_shims.h:64-78`
> forces the inter CONFIG forks to 0 and calls it with `is_i_slice=true`,
> but the reference passes `is_i_slice = (slice_type == I_SLICE)`), so A4
> unported >= 9,619 and those 90 lines are currently credited as covered
> (an A4 over-credit, not yet reset); (5) the 449 nb `update_stats` family is
> mostly P3/P4 (bypass_encdec=0 M0-M2 cells), not P2. NET: the portable
> parity-required floor is ~13,364 nb (A3 2,108 + A4 9,619 + A5 1,637) vs
> 12,235. The unlisted items partially overlap the A3 3,067 / A4 2,071
> accounting residuals; exact conservation is re-struck with the wall ledger
> (follow-up). P2 reference-port budget: ~3,700 nb (band 3,500-4,000).
>
> **ERRATA 3 (P2-7 scope audit, 2026-12-17, from P2-5/P2-6 landing):** the
> slice-table P2-7 row (~515 nb inter fast costs) is also a floor. The
> reference's inter-reference pred-context family is required by those cost
> functions and is NOT yet landed in l16: `svt_aom_get_comp_reference_type_context_new`
> (entropy_coding.c:1701-1770, 62 nb), the comp/uni/single/bwdref pred
> contexts (:1780-2100, ~268 nb), comp_index (:52-78, 24 nb), comp_group_idx
> (:80-99, 20 nb) and switchable_interp pred ctx (:1530-1573, 38 nb) =
> ~412 nb of helpers reading MacroBlockD/xd (above/left mi, reference
> counts, order hints), plus ModeDecisionCandidate/Buffer/ModeDecisionContext
> carriers and a G2 extraction of rd_cost.c + entropy_coding.c with
> xd/pcs/ctx shims. P2-7 is therefore ~950+ nb reference + carriers, NOT
> ~515; P2 reference-port floor becomes ~4,100 nb (band 4,000-4,400) before
> P2-8/P2-9 are re-scoped. Also measured at P2-6: the G2 `expected_rdo.txt`
> grew 371,537 -> 579,777 B / 5,111 -> 5,311 lines (+200 rows = 4
> is_i_slice=false cases x 50 rows), all 5,111 pre-existing lines
> byte-identical; 4 exempt cells in the inter rows are layout-terminator
> UB landings pinned divergent by a dedicated test (named deviation).
> **UPDATE (same day): P2-7 landed as P2-7a 44f9823 (src/l16_rdo/inter_ctx,
> pred-context family + carriers; G2 ic_ctx 361 cases x 29 + ic_cidx 12) and
> P2-7b 5b0cf6a (src/l16_rdo/inter_cost, fast-cost family + pcs predicates;
> G2 icf_cost 99 / icf_reftype 112 / icf_swrate 240 / icf_comprate 320).
> expected_rdo.txt 579,777 -> 605,734 -> 648,468 B / 5,311 -> 5,684 -> 6,455
> lines (+373/+771 rows; both prefixes byte-identical).** The remaining
> P2-8/P2-9 scope (refinement drivers, dispatcher + model_rd + IFS) has
> not been re-audited against the reference and may raise the floor again.
> **UPDATE 2 (same day): P2-8 landed as P2-8a 05d4f99 (l17
> calcTargetWeightedPred, pickInterintraWedge, modelRdForSbWithCurvfit; G2
> mrc_curv 18 rows) and P2-8b 35a6133 (l16 interIntraSearch,
> wmMotionRefinement, obmcMotionRefinement, singleMotionSearch + real
> InjNsDrivers); expected_rdo 648,468 -> 650,057 B / 6,455 -> 6,473 lines
> (+18 rows, prefix byte-identical).** P2-9's l17 psy/full-dist chain
> (getEffectiveAcBias, getSvtPsyFullDist, svt_psy_distortion, hadamard/satd,
> full-distortion kernels, getSwitchableRate/isInterpNeededMd carriers) is
> NOT yet counted in the 12,235 headline; the P2 reference-port floor of
> ~4,100 nb remains a working estimate, not a re-struck total.
> **UPDATE 3 (same day): P2-9 landed as P2-9a 826738b (l17 model_rd_for_sb +
> psy/full-dist chain + switchable rate/isInterpNeededMd; G2 mrd_sb 18 rows)
> and P2-9b 7f1d768 (l17 interpolation_filter_search + interPuPredictionAv1
> dispatcher; IFS fixture; six-stage routing); expected_rdo 650,057 ->
> 651,517 B / 6,473 -> 6,491 lines (+18 rows, prefix byte-identical).** The
> psy/full-dist chain is now landed; the P2-9 scope was part of the ~4,100
> floor estimate, so the estimate is unchanged (not re-struck). The remaining
> P2-10..P2-15 scope (decision driver, artifacts A-F) and the flagged
> kPredGlobalGlobalMv defect (P2-9c) are next.
> **UPDATE 4 (same day): the flagged defect is fixed - P2-9c 4e82b00
> (`kPredGlobalGlobalMv` 24 -> 23; `isGlobalMvBlock` exported and pinned by
> `tests/test_p2_9c_global_mv.cpp`; l17_inter 198/198 cases / 165,666
> assertions; ctest 20/20 @ 377.10 s; GATE and oracles untouched).**
> **UPDATE 5 (same day): P2-10 landed - P2-10a abda317 (searched inter
> decision driver + dtrace golden, 6 G2 rows) and P2-10b b84c009 (searched
> emission + v4 header + artifact A `structural_inter_search64.obu` 201 B +
> `-InterSearch 64` decode gate 6/6 planes; expected_rdo 651,517 -> 652,196
> -> 652,194 B / 6,497 lines, prefix byte-identical).** The P2-10 scope was
> inside the ~4,100 nb floor estimate; the estimate is not re-struck. A
> pre-existing lambda defect was flagged and is UNFIXED (computeRdMult/
> av1LambdaAssignMd bit_depth 0/1 vs dcQuantQtx kEbEightBit=8 -> q=-1, floor
> 3; existing test pins buggy behaviour) - fix as P2-10c; it is a
> correctness defect, not a missing-lines item, so the coverage ledger is
> unchanged.
> **UPDATE 6 (same day): the flagged lambda defect is fixed - P2-10c
> 9e16193 (l6 lambda chain reference bit-depth 8/10/12; SvtAv1FrameUpdateType
> ordinals aligned to KF 0, LF 1, GF 2, ARF 3, OVERLAY 4, INTNL_OVERLAY 5,
> INTNL_ARF 6; RED trip 35b 8/8 failed at -1/3; GREEN 10/10 cases / 333
> assertions; ctest 20/20 @ 377.26 s; GATE/expected_rdo/p2search/12 .obu
> untouched).** Not a coverage move; estimate unchanged.
> **UPDATE 7 (same day): P2-11 landed - P2-11a efc5168 (per-leaf searched
> 2x2 driver + neighbour-derived AMVP/DRL/mode/ref contexts; G2 dtrace2 4
> rows) and P2-11b 36d760e (searched 2x2 emission + artifact B
> `structural_inter_search64_g32.obu` 236 B + `-InterSearch2 64` decode gate
> 6/6 planes + libaom cross-decode; expected_rdo 652,194 -> 652,752 B /
> 6,501 lines, prefix byte-identical).** The P2-11 scope was inside the
> ~4,100 nb floor estimate; not re-struck. ffmpeg on PATH measured
> 8.0.1-full_build (earlier docs named 8.1.2); correction recorded in
> docs/todo.md and docs/decode_conformance.md.
> **UPDATE 8 (same day): P2-12 landed - P2-12a a288161 (compound-mode
> writers/CDF defaults + v5 inter header + 3-frame TU + masked SPS + G2 12
> refs / 4 cmp rows) and P2-12b 6257c43 (multi-reference + compound
> decision/emission + artifact C `structural_inter_search64_compound.obu`
> 218 B + `-InterSearchC 64` decode gate 9/9 planes + libaom cross-decode;
> expected_rdo 652,752 -> 657,717 -> 658,222 B / 6,518 lines, prefix
> byte-identical; l17 64x64 diffwtd tempMask overflow fix).** The P2-12
> scope was inside the ~4,100 nb floor estimate; not re-struck. Two named
> follow-ups: decoded masked-compound block (group-1 emission currently
> pinned by writers/G2/trace only), and the flagged pre-existing
> UNIDIR_COMP_REFS 2 -> 4 defect (rate_est.h:226, rdo_shims.h:334; ~567
> expected_rdo rows re-baseline; fix P2-12c, lead sign-off given). Neither
> is a coverage ledger move.
> **UPDATE 9 (same day): P2-12c 440d4ce fixed UNIDIR_COMP_REFS 2 -> 4
> (expected_rdo re-baselined 658,222 -> 659,338 B / 6,550 lines: 567
> changed, 32 appended; G2 Section 16 uni rows); P2-12d fe87e45 added
> decoded group-1 masked-compound artifact C2
> `structural_inter_search64_masked.obu` 219 B + cmp 17 + `-InterSearchM 64`
> (9/9 planes, libaom cross-decode; expected_rdo 659,841 B / 6,551 lines);
> c19fbc4 added the compiled-SVT DIFFWTD mask_type oracle (Section 18
> `pi_seg` 10 rows; expected_rdo 660,376 B / 6,561 lines; l17 replay
> test_p2_12c_mask_golden.cpp).** 15 `.obu` committed. Named follow-ups:
> wedge-arm G2 row blocked (needs precomputed wedge-mask family ~700 lines
> + helpers + shims + init); l18 `cdfavg.h` UNIDIR_COMP_REFS = 9 defect
> (fix P2-12e); neither is a coverage ledger move; the ~4,100 nb P2 floor
> estimate is not re-struck.
> **UPDATE 10 (same day): P2-12e 092d933 fixed the l18 cdfavg.h
> UNIDIR_COMP_REFS 9 -> 4 defect (dims [3][3][3], 144 -> 54 B; RED
> test_encdec 9==4 / 9==4 / 144==54 + touchedCount 8084==8129; l18 151/151
> / 1,411,203; ctest 20/20 @ 376.90 s; GATE/expected_rdo/p2search/15 .obu
> unchanged; l18-only).** Audit finding recorded in the docs: at c19fbc4
> the l17 mask golden case was omitted from the built test exe (stale
> 198/198 count; derived 199 / 165,818) and l6 cmp row 17 adds ~139
> assertions (derived 553,119); reconfigure+rebuild+re-run assigned to the
> P2-13 agent. Not a coverage ledger move.
> **UPDATE 11 (same day): P2-13a 3c74270 landed OBMC motion mode + artifact
> D (`structural_inter_search64_obmc.obu` 272 B, 2 frames, -InterSearchO
> 64, libaom cross-decode; 4 dtrace3 rows, expected_rdo 660,376 -> 661,202
> B / 6,565 lines; l6 376/376 / 553,351, l17 199/199 / 165,818 reconfirmed,
> l8 41/41 / 7,123, l19 23/23 / 73,290; ctest 20/20 @ 373.26 s; GATE
> unchanged; 16 .obu + 5 raws). Warped (P2-13b) not landed (header/SPS
> primitives pinned only). Not a coverage ledger move.**
> **UPDATE 12 (same day): P2-13b 2fe6b64 landed warped motion (artifact D2
> `structural_inter_search64_warped.obu` 301 B, -InterSearchW 64 6/6
> planes + libaom; 4 dtrace4 rows / 20 measured candidates (nc 2/6/6/6; the
> commit message's "26" was a miscount), expected_rdo 661,202 ->
> 662,336 B / 6,565 -> 6,569 lines) and P2-14a b19692f landed GM + GLOBALMV
> (artifact E `structural_inter_search64_gm.obu` 1,630 B + 12,288 B hash-
> keyframe raw, -InterSearchG 64 6/6 planes + libaom 0/12,288; 4 dtrace5
> rows / 9 measured candidates (nc 3/2/2/2; the commit message's "11" was a
> miscount), expected_rdo 662,336 -> 663,011 B / 6,573 lines).
> 18 .obu + 7 raws; ctest 20/20 @ 374.82 s at b19692f; l6 380/380 / 554,090,
> l19 25/25 / 81,509. Deviations: GLOBALMV at TL only, translation GM only
> in artifact E (ROTZOOM/AFFINE shear gate unexercised; P2-14b), MV_8x8
> gm_level 4 only. Not a coverage ledger move.**
> **UPDATE 13 (same day): P2-14b 47a36bb landed ROTZOOM global motion +
> shear-quad GLOBALMV (artifact E2 `structural_inter_search64_gm_rot.obu`
> 1,724 B + 12,288 B hash-keyframe raw, -InterSearchG2 64 6/6 planes +
> libaom 0/12,288; gmGetParamsCost fixed verbatim: ROTZOOM 31,232 / AFFINE
> 40,960 / TRANSLATION 8,192; 5 dt6 rows / 12 candidates, expected_rdo
> 663,011 -> 663,938 B / 6,573 -> 6,578 lines; l17 201/201 / 165,833;
> pipeline 382/382 / 554,466; l8 42/42 / 7,169; l19 26/26 / 83,322; ctest
> 20/20 @ 375.10 s; 19 .obu + 8 raws). Deviations: ROTZOOM only
> non-translation model end to end; AFFINE and gm_level 5/CORNERS/fast9 not
> wired; GLOBALMV + ROTZOOM only. Not a coverage ledger move.**
> **UPDATE 14 (same day): P2-15a 51e0ab7 landed interpolation filter search
> (IFS) + artifact F1 `structural_inter_search64_ifs.obu` 234 B + 12,288 B
> recon, -InterSearchF 64 6/6 planes + libaom 0/12,288; 4 dtrace7 rows / 7
> candidates, expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines;
> l6 384/384 / 554,731, l8 43/43 / 7,246, l19 27/27 / 83,614; ctest 20/20 @
> 373.93 s; 20 .obu + 9 raws; M1-M8.** P2-15b inter-intra NOT landed;
> correction: inter-intra is signalable only for bsize 8x8..32x32, so F2
> must be a top-left 32x32 leaf; is_interintra_wedge_used(BLOCK_32X32) true
> -> wedge_interintra flag 0 still emitted; wedge mask family + wedge-arm
> G2 row remain named gaps. Not a coverage ledger move.
> **UPDATE 15 (same day): P2-15b e75d75b landed inter-intra on the top-left
> 32x32 leaf + artifact F2 `structural_inter_search64_interintra.obu` 333 B
> + 12,288 B recon, -InterSearchII 64 6/6 planes + libaom 0/12,288; 4
> dtrace8 rows / 10 candidates, expected_rdo 664,574 -> 665,380 B / 6,582
> -> 6,586 lines; l6 386/386 / 555,030, l7 103/103 / 97,676, l19 28/28 /
> 84,027; ctest 20/20 @ 373.69 s; 21 .obu + 10 raws; M1-M4.** P2-16 CLOSED
> (docs/p2_close_2026-12-17.md: mode/setting matrix, P2 measurements, P3
> handoff; P2-1..P2-16 = 56 commits cd0e086..e75d75b). Named gaps handed
> to P3/P4/P5: wedge mask family + WEDGE-arm G2 row; AFFINE GLOBALMV;
> gm_level 5/CORNERS/fast9; dual-filter IFS 9-set; hbd; TR/BL/BR II;
> multi-tile; lossless; >16-px edge extension; performMdReferencePruning;
> combined WARPED + non-identity GM; fast-cost vs full RD -> P3. Not a
> coverage ledger move.
> **UPDATE 16 (same day): P3 STARTED (clean stop 8ffa80f). P3 design
> docs/p3_full_rd_design_2026-12-17.md (8d7a217; unported-A4 inventory, data
> flow, P3-1..P3-10 plan, switch-over/re-baseline plan). P3-1 6bbd2f3:
> l16_rdo/rd_cost.{h,cpp} 7 rd_cost.c functions = 278 nb (tx-size bits,
> full_cost/full_cost_pd0); fixed W25 TX domain (TX_SIZES 4 -> 5,
> MAX_TX_CATS 3 -> 4, TXFM_PARTITION_CONTEXTS 15 -> 21, txsizeToBsize ->
> reference map); new oracle golden_p3rd expected_p3rd.txt 59 rows / 9,981
> B; ctest 20/20 @ 380.17 s. P3-2 8ffa80f:
> calc_scr_to_recon_dist_per_quadrant 50 nb in l6_pipeline/rd_dist.{h,cpp};
> expected_p3rd 71 rows /
> 10,701 B; ctest 20/20 @ 382.98 s. GATE/rdo/p2search/21 .obu unchanged;
> 0 coverage-ledger move. Remaining A4 unported >= 9,291 nb -> P3-2b..P3-10.**
> **UPDATE 17 (same day, evening): P4/P5/P6 design landed
> (docs/p4_p5_p6_design_2026-12-17.md, 84,413 B / 805 lines; commit
> 332032b). Measured remaining-gap inventory: A5 genuine portable gap
> 1,637 nb (P4 1,477 = P4-3 1,147 + P4-5 198 + P4-2 132; P5 160); A5
> coverage 6,549/8,460 (gap 1,911 = 274 wall + 1,637); P4 extra hbd qtx 68
> + hbd A3 242 + app ports 341; reference driver walls not ported 5,804 nb;
> P5 library remainder svt_sb_compute_cdef_list 44 + ~1,200 A8 parks; P3
> remainder derived ~7,679 nb A4 (8,007 - 278 P3-1 - 50 P3-2). Key
> correction: "pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=0" is a PORT FOLD, not
> the vendored default (EbConfigMacros.h:25-33,174-176 non-RTC = 1; 10/12-bit
> qtx tables live at inv_transforms.c:3374-3410,3428-3464) -> hbd is
> P4-10a/b/c; aomdec/dav1d binaries are not on PATH (only ffmpeg 8.0.1
> libdav1d + libaom-av1), so the DoD's "aomdec + dav1d + ffmpeg" wording
> needs aomdec installed or a ratified two-decoder definition; stale PARKED
> comments contradict landed code in src/l10_filters/restoration_pick.h,
> src/l10_filters/cdef.h, src/l6_pipeline/pd_helpers.h. Not a coverage
> ledger move.**
> **UPDATE 18 (same day, late evening): P3-2b e65830b + P3-3 ecbf2b6 landed
> (P3 additive; P3-1 278 + P3-2 50 + P3-2b 108 + P3-3 25 = 461 nb landed of
> the >= 9,619 nb measured A4 surface). P3-2b: txbEstimateCoeffBitsPd0 23 nb
> + txbEstimateCoeffBits 85 nb; golden_p3rd Sections 6-9 184 rows;
> expected_p3rd 71 -> 255 rows / 10,701 -> 21,819 B; fixed FcTokenCdfs/
> coeffFacBits TX_SIZES 4 -> L16_TX_SIZES 5 and estimateCoefficientsRate
> TX_32X32 clamp (md_rate_estimation.c:554); P3-2b 6/6 / 875, l6 394/394 /
> 556,011, l16 370/370 / 7,076,629, ctest 20/20 @ 377.99 s, 16/16
> mutations. P3-3: codingLoopContextGeneration 19 nb +
> productCodingLoopInitFastLoop 6 nb + 4 inter_ctx getters + intraModeContext
> table; golden_p3rd Section 10 ctxgen 24 rows; expected_p3rd 255 -> 279
> rows / 21,819 -> 24,183 B sha256 B0B16575...A21175; P3-3 2/2 / 401, l6
> 396/396 / 556,413, l16 370/370 / 7,076,630, ctest 20/20 @ 375.64 s,
> 21/21 mutations. At 1caa85a (Lead-verified): GATE 920,805/442 diff 0;
> golden_rdo 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0;
> golden_p3rd 24,183/279 diff 0; 21 .obu + 10 raws clean. Not a coverage
> ledger move; P3 remainder >= 9,158 nb
> (9,619 - 461) -> P3-4..P3-10.**
> **UPDATE 19 (2026-12-17, late night): P3-4 2ef76a3 + P3-5 5d2778d landed
> (cumulative P3 1,508 nb of >= 9,619 nb A4: P3-1 278 + P3-2 50 + P3-2b 108
> + P3-3 25 + P3-4 834 + P3-5 213; remainder >= 8,111 nb). P3-4
> full_loop_core single-DCT path (recon*/perform_dct_dct_tx/full_loop_core/
> full_loop_uv; golden_p3rd Section 11 30 rows; expected_p3rd 24,183/279 ->
> 27,418/309 sha 9D067E33...; caught blk_y_has_coeff uint8->uint16 and
> tx_org init; 11/11 mutations; ctest 20/20 @ 376.34 s). P3-5
> product_full_mode_decision + signal commit (full_mode_decision.{h,cpp}
> 213 nb + CMake 2; golden_p3rd Section 12 31 rows; expected_p3rd
> 27,418/309 -> 34,388/340 sha 880F37EA...; first complete build passed
> with 24/24 mutations; ctest 20/20 @ 388.93 s). At 5d2778d (Lead-verified):
> GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0;
> golden_p2search 60,034/665 diff 0; golden_p3rd 34,388/340 diff 0;
> 21 .obu + 10 raws clean. Not a coverage ledger move; A4 unported
> >= 8,111 nb -> P3-6..P3-10.**
> **UPDATE 20 (2026-12-18, early morning): P3-6 27fa48a + P3-7a 964107d
> landed (cumulative P3 added non-test src lines 2,138 of >= 9,619 nb A4:
> P3-1 278 + P3-2 50 + P3-2b 108 + P3-3 25 + P3-4 834 + P3-5 213 + P3-6
> 552 + P3-7a 78; remainder >= 7,481 nb). P3-6 DCT-only TX search
> (getEndTxDepth, searchDctDctOnly, getStartEndTxDepth all arms,
> init/updateTxCandBf, txTypeSearchDctOnly, performTxPartitioning,
> fullLoopCore dispatch, shared flFullCostCtx; golden_p3rd Section 13 = 68
> rows; expected_p3rd 340->408 rows / 34,388->44,492 B sha C6722D8A...;
> RED LNK2019 searchDctDctOnly then 120->41->9->0 failed; GREEN 3/3 /
> 1,062, P3-4 8/8 / 417, ctest 20/20 @ 376.92 s; 10/10 mutations; named
> P3-6b gate intra TXS + multi-type TXT; flagged pre-existing P3-1 defect
> n8_w/n8_h >>3 vs reference >>2 -> fix at P3-10 re-baseline). P3-7a real
> default tx_size_cdf/txfm_partition_cdf (InterFc + two inc extracts from
> cabac_context_model.c:587-592, 666-671; bridge copyFamily + static_asserts;
> derived txSizeFacBits/txfmPartitionFacBits; golden_p3rd Section 14 = 4
> tx_cdf rows; expected_p3rd 408->412 rows / 44,492->44,628 B sha
> 2B97AB04...; RED 13 failed then SIGSEGV stack overflow -> heap; GREEN 2/2
> / 114, ctest 20/20 @ 376.93 s; 6/6 mutations). At 964107d (Lead-verified):
> GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0;
> golden_p2search 60,034/665 diff 0; golden_p3rd 44,628/412 diff 0
> (34,388/44,492/44,628 prefix chain identical); 21 .obu + 10 raws clean.
> Not a coverage ledger move; A4 unported >= 7,481 nb -> P3-7b..P3-10.**
> **UPDATE 21 (2026-12-18, early morning): P3-7b fae3c5d + P3-8a 7fc81f1
> landed (cumulative P3 added non-test src lines 3,291 of >= 9,619 nb A4:
> baseline 2,138 + P3-7b 758 + P3-8a 395; remainder >= 6,328 nb). P3-7b
> default mode-decision-config composition + coeff-level derivation
> (src/l16_rdo/mode_config.{h,cpp} 758 nb: deriveMdCfgDefault 118x42 -> 61
> outputs; deriveIntraCoeffLevel/deriveInterCoeffLevel 36 rows; golden_p3rd
> Section 15 mode_cfg 118 + coeff_lvl 36; expected_p3rd 44,628/412 ->
> 72,782/566 sha 992BEB09...; 16/16 mutations; ctest 20/20 @ 375.93 s;
> update_stats/update_part_stats parked to P3-7c). P3-8a CFL kernels +
> cost/alpha (src/l6_pipeline/md_cfl.{h,cpp} 385 nb + md_core.h 10;
> golden_p3rd Section 16 = 455 rows; expected_p3rd 72,782/566 -> 91,495 B
> /1,021 rows sha 4656DB8B...; 16 mutations killed, M12/M12b/M15 survivors
> documented; CFL not on P3-10 inter-grid critical path -> P3-8b deferred;
> pre-existing l6 encodeB heap OOB fixed; ctest 20/20 @ 375.71 s). At
> 7fc81f1 (Lead-verified): GATE 920,805/442 diff 0; golden_rdo
> 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
> 91,495/1,021 diff 0 (44,628/72,782 prefixes identical); 21 .obu + 10 raws
> clean. Not a coverage ledger move; A4 unported >= 6,328 nb -> P3-9/P3-10.**
> **UPDATE 22 (2026-12-18, morning): P3-9a 66765be landed partition search
> foundations (new src/l6_pipeline/md_partition.{h,cpp} +353 nb +
> test_p3_9_partition.cpp; pipeline::mdp::updatePartNeighs + testDepth
> verbatim with PartCallbacks walls; golden_p3rd Section 17 = 91 rows:
> part_ctx 10, part_rate 47, part_depth 34; expected_p3rd 91,495/1,021 ->
> 100,566/1,112 B sha 001F1E0D...; RED LNK2019 x2 + 2 hand-written
> part_rate pins wrong; GREEN 4/4 / 958, l6 423/423 / 562,290, ctest 20/20
> @ 375.19 s; 26/26 mutations). Cumulative P3 added non-test src lines
> 3,644 of >= 9,619 nb A4; remainder >= 5,975 nb. At 66765be
> (Lead-verified): GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0;
> golden_p2search 60,034/665 diff 0; golden_p3rd 100,566/1,112 diff 0;
> 21 .obu + 10 raws clean. Not a coverage ledger move; A4 unported >= 5,975
> nb -> P3-9b/P3-10.**
> **UPDATE 23 (2026-12-18, morning): P3-10 8a5fcc3 landed full-RD inter
> switch-over + n8 >>2 fix + deliberate re-baseline (+854 nb; cumulative P3
> added non-test src lines 3,644 -> 4,498 of >= 9,619 nb A4; remainder >=
> 5,121 nb). inter_decision runStage0: MDS0 fast pass then MDS1..MDS3 +
> productFullModeDecision; configureFullRd; bindRealFullLoopLeaves;
> av1LambdaAssignMd lambda 33,847; buildTxOrg bring-up fix; n8 >>2 in
> rd_cost.cpp + main_p3rd.c. Re-baseline: expected_p3rd 100,566 -> 100,578 B
> / 1,112 rows (21 changed rows: fc_txsz 0,13,14; fc_txsz_wrap
> 1,2,4,5,6,7,8,9; fc_full 7..13,20; full_tx 4,5; 0 appended) sha
> 93F41E0E...; expected_rdo 665,380 -> 672,981 B / 6,586 -> 6,615 lines
> (first 6,585 rows byte-identical incl. Sections 1-13,16 and pi_seg; 1
> changed = dtrace8 row3; +29 dtrace9 rows Section 19) sha 53897685...;
> only artifact F2 changed 333 -> 323 B sha 5d47245b... + raw 12,288 B sha
> 4b27786b...; 20 other artifacts unchanged; 21/21 decode gates exit 0
> content 1:1 under ffmpeg 8.0.1 + libaom F2 0/12,288; GATE 920,805/442 diff
> 0; golden_p2search 60,034/665 diff 0; RED quoted; GREEN l6 423/423 /
> 564,447, l19 28/28 / 84,029, l16 P3-1 8/8 / 8,432, ctest 20/20 @
> 376.43 s; M1-M7 mutations. Not a coverage-ledger move (P3 additive +
> re-baseline of the P2 hybrid rows); remaining A4 >= 5,121 nb ->
> P3-9b/P3-6b/P3-7c/P3-8b + P4.**
> **UPDATE 24 (2026-12-18, morning): P3-9b 016b5d7 landed recursive
> partition tree (pick_partition / test_split_partition + Section 18
> part_tree x42; +304 nb; cumulative P3 non-test src added 4,802 non-blank
> of >= 9,619 nb A4; remainder >= 4,817 nb). expected_p3rd 100,578/1,112 ->
> 118,071 B/1,154 rows (first 1,112 byte-identical) sha E8D2572B...; RED
> REQUIRE(rows.size()==39) 0==39 at :303/:434 then 42 rows; GREEN P3-9b 2/2
> / 2,797, l6 425/425 / 567,246, l16 374/374 / 7,084,320, ctest 20/20 @
> 376.53 s; 20/20 mutations + 3 equivalent survivors; GATE 920,805/442 diff
> 0; golden_rdo 672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0;
> 21 .obu + 10 raws unchanged. P3 partition-search arm closed; P3
> remaining deferred = P3-6b/P3-7c/P3-8b + PD0/LPD1 (P4 named arm). Not a
> coverage-ledger move; A4 unported >= 4,817 nb -> P3-6b/7c/8b + P4.**
> **UPDATE 25 (2026-12-18, morning): P4 STARTED; first production path
> landed. P4-1 56afbc2 header parameterization (+490 nb; zero-invention
> oracle 21/21 SPS + 21/21 streams byte-identical; golden_p4hdr 12 cells /
> 1,155 B); P4-8 58afb59 Av1GpuEnc C ABI (src/l20_api) + av1_gpu_cli
> (tools/cli y4m -> .obu/.ivf, --recon/--bench/--version) over the 64x64
> keyframe walk (+1,042 nb; CLI 64x64 4:2:0 q100 == color32.obu 165 B, mono
> == d64.obu 440 B, --recon == CS4 F0 raw, ffmpeg libdav1d + libaom-av1
> decoded == recon; Lead independent smoke 327 B obu / 371 B ivf / 0
> differing); P4-11 4ccbca6 verify_stream.ps1 + conformance_matrix.ps1 +
> docs/conformance_matrix_2026-12-18.md (matrix 30/30 PASS: A 21, B 6,
> C 3). Guards: GATE 920,805/442 diff 0; golden_rdo 672,981/6,615 diff 0;
> golden_p2search 60,034/665 diff 0; golden_p3rd 118,071/1,154 diff 0;
> golden_p4hdr 1,155/12 diff 0; 21 .obu + 10 raws clean; ctest 21/21 @
> 379.86 s. Cumulative P4 non-test src added 1,532 nb; P4-11 tools/docs
> only. Still 64x64-only single-frame keyframe path with fixed emission
> syntax; A4 unported >= 4,817 nb -> P3-6b/7c/8b + P4-2/P4-3 (generic SB
> walk + emitters + full-RD carried-state emission) -> P4-4.. -> P5/P6.**
> **UPDATE 26 (2026-12-18, morning): P4-2 b13fa88 + P4-3 4d79008 landed
> (+302 + 412 nb; cumulative P4 non-test src added 2,246 nb). P4-2 level
> derivation (doesLevelMatch 9 + setBitstreamLevelTier 123; HdrLevelScs;
> StreamConfig frameRate+level -> level_*/seq_tier; golden_p4lvl 52 rows /
> 2,462 B sha 5C281624...; golden_p4hdr 13 rows / 1,261 B;
> structural_keyframe_sps720p.obu 169 B level 4.0). P4-3 generic keyframe
> SB-grid walk all-NONE 64x64 leaves (encodeFrameKeyframeGridQ; DC_PRED;
> skip=0 real residual; TX_64X64/TX_32X32; edge prediction counts +
> visible-only residual; trailing plane_mi_cols/rows clamp; CLI/ABI
> geometry surface); 5 new artifacts + raws (128x64 2,153 B; 128x128
> 4,269 B; 192x128 6,443 B; 176x168 9,594 B; 128x64_mono 785 B); 27 .obu +
> 15 raws; matrix PASS 37 FAIL 0 SKIP 0 (A21 B13 C3); all six goldens diff
> 0; ctest 21/21 @ 385.02 s; l6 428/428 / 634,023; cli 10/10 / 35,195.
> Not a coverage-ledger move; A4 unported >= 4,817 nb; P4-3 tail (real
> geometries 176x144/1280x720) + P4-3b (full-RD carried-state emission) +
> P4-4.. remain.**
> **UPDATE 35 (2026-12-18, late evening): P4-9 keyframe lossless landed (7f88cd6,
> generator fixup e0c4edc): qp0/--lossless -> coded_lossless/all_lossless q0
> header + ONLY_4X4 4x4 WHT walk with per-4x4-TU intra prediction from
> current recon. NEW structural_keyframe_lossless_64.obu 601 B 1c3c0466...
> (recon == source 6,144 B 5a2b2f65...),
> structural_keyframe_lossless_128.obu 9,884 B 815e9e3a... (recon 24,576 B
> efc717cd...), structural_f0_lossless_2frame.obu 3,134 B ebc30cc9... (F0
> 2-frame all-intra; recon 12,288 B c8e23c74...); totals 36 .obu + 24 raws (all
> 33 prior .obu + 21 prior raws byte-identical); 10 goldens diff 0 incl. NEW
> golden_p4lossless 14 rows / 2,428 B sha 9338ef8d...; -Lossless64 64 /
> -Lossless128 128 / -LosslessF0 64 exit 0, 3 CONTENT 1:1 each; libdav1d AND
> libaom 0 differing on every plane/frame; matrix PASS 61 (A 28 / B 30 / C 3;
> new A-26..A-28, B-25..B-30); l8 59/59 / 11,446; l6 439/439 / 880,835; cli
> 20/20 / 684,419; ctest 21/21 @ 378.26 s author (Lead 382.29 s at 7f88cd6);
> +216 src added nb -> cumulative P4 5,767 nb (5,793 incl CMake+CLI; 5,795
> double-counted). Lead-found generator UB at
> 7f88cd6: golden_p4lossless WHT eob loops read uninitialized lv[scan[q]]
> (nondeterministic eob 10/11; 2,429 B); fixed in e0c4edc (+3/-4) without
> regenerating expected; author's earlier 'ten goldens diff 0' claim superseded.
> Not a coverage-ledger move; A4 unported >= 3,910 nb. Next: P4-10a 10-bit
> keyframe (task-80 in flight) -> P4-10b 10-bit inter -> P4-7 RA -> P4-12 RC ->
> P5 -> P6 -> P7.

> **UPDATE 34 (2026-12-18, evening): P4-4 multi-tile 5649b5a landed uniform
> power-of-two multi-tile keyframes + tile config/validation + tile_info +
> single OBU_FRAME tile group. NEW structural_keyframe_128x128_tiles2.obu
> 4,278 B 50b51a9f... (128x128 2x1 tiles, two 64x128; recon 24,576 B
> 292a46ef...) + structural_keyframe_256x128_tiles4.obu 8,643 B fde30fbb...
> (256x128 2x2 tiles, four 128x64; recon 49,152 B 85b9a83a...); totals 33
> .obu + 21 raws (all 31 prior .obu + 19 prior raws byte-identical); 9
> goldens diff 0 incl. NEW golden_p4tile 8 rows / 9,934 B sha 387accfb...;
> -Tiles2 64 / -Tiles4 64 exit 0 3 CONTENT 1:1 each; libdav1d/libaom 1
> frame 0 differing; matrix PASS 52 (A 25 / B 24 / ST 3; new A-24/A-25 +
> 5 B rows); l8 57/57 / 11,290; l6 436/436 / 880,405; cli 17/17 / 539,150;
> ctest 21/21 @ 382.70 s; +663 src + 5 CMake + 53 CLI = 721 added nb ->
> cumulative P4 5,551 nb. M1 big-endian prefix (libdav1d AND libaom exit 69
> 'Invalid data found'), M2 hasLeft=px>0 (recon differs 12,040/24,576 first
> at tile boundary) killed. Not a coverage-ledger move; A4 unported >= 4,154
> nb. Next: P4-9 lossless (task-78 in flight) -> P4-10 HBD -> P4-7 RA ->
> P4-12 RC -> P5 -> P6 -> P7.

> **UPDATE 33 (2026-12-18, late afternoon): P4-6 F1 4c8d63b landed the first
> low-delay P multi-frame session: 4-frame keyframe + 3 searched full-RD
> inter frames via session/CLI (--gop N 2..255; surface 64x64 4:2:0 8-bit
> qp100 30fps level0 SPS max<=64x64; minimal single-ref slot table;
> primary_ref 0). NEW structural_f1_4frame.obu 267 B 14fe323b... (TU0 165,
> TU1 29, TU2 48, TU3 25) + f1_4frame_recon.raw 24,576 B 6cd601ce...;
> totals 31 .obu + 19 raws (all 30 prior .obu + 18 prior raws byte-identical);
> 8 goldens diff 0 incl. NEW golden_p4rps_f1 435 B/11 rows sha 624b924b...;
> -F1LowDelay 64 exit 0 13 CONTENT 1:1, libdav1d/libaom 4 frames 0 differing,
> ffprobe 4; matrix PASS 45 (A 23 / B 19 / C 3; A-23, B-06/B-07, B rows
> renumbered B-08..B-19; matrix has B-01..B-19); l6 434/434 / 571,999; l7 111/111 / 108,338; l8
> 54/54 / 7,947; l19 30/30 / 145,210; cli 15/15 / 357,214; ctest 21/21 @
> 381.63 s (author clean); +767 src + 30 CLI = 797 added nb -> cumulative P4
> 4,888 nb. Findings: mandatory CDF counter reset before saving a reference
> FRAME_CONTEXT (packetization_process.c:764; ec_process.c:104-111) -
> resetEcFrameContextCounters + resetInterFcCounters, both carriers carried;
> single-leaf carried emission extended to txDepth 0/1/2 (f2 chose txDepth 1).
> M1 primary_ref 7, M2 drop CDF (268 B; dav1d diff 8,389), M3 drop reset
> (decoders reject), M4 force txDepth 0 (252 B; diff 1,832) all killed. Not a
> coverage-ledger move; A4 unported >= 4,817 nb. Next: P4-4 multi-tile (task-76,
> in flight) -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 ->
> P6 -> P7.

> **UPDATE 32 (2026-12-18, afternoon): P4-6 F0 8e85786 landed the first real
> multi-frame encode path: 4-frame all-intra session (KEY_FRAME each,
> refresh 0xFF, primary_ref NONE, SPS repeated per KEY_FRAME), RpsHeaderState
> + assembleFrameTu + encodeF0FourFrame + session/CLI multi-frame (gop_size
> 0 all-intra, gop_size 1 legacy single-frame unchanged), new golden_p4rps
> oracle 233 B / 6 rows sha d553e50c..., new artifact
> structural_f0_4frame.obu 658 B ad6a430a... + f0_4frame_recon.raw 24,576 B
> e80e4642...; totals 30 .obu + 18 raws (all 29 prior .obu + 17 prior raws
> byte-identical; expected_primitives untouched); -F0AllIntra 64 ffmpeg
> libdav1d 4 frames 12/12 planes 1:1 + libaom 0 differing + ffprobe 4; matrix
> PASS 42 (A 22 / B 17 / C 3; A-22, B-04, B-05); l6 433/433 / 571,916; l8
> 53/53 / 7,823; l19 29/29 / 107,953; cli 12/12 / 307,431; ctest 21/21 @
> 379.07 s (Lead full run 382.22 s); non-test src +407 -> cumulative P4 4,121
> nb (+69 CLI). Named deviations: pure-oracle RPS fallback (static
> av1_generate_rps_info not extracted as compiled SVT); 64x64 4:2:0 F0 only;
> all-intra KEY_FRAME only (trivial slot table, no cross-frame DPB reuse
> exercised); gop_size 4 still refused. Not a coverage-ledger move; A4
> unported >= 4,817 nb. Next: F1 low-delay P (task-74, in flight) -> P4-4
> multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 ->
> P6 -> P7.

> **UPDATE 31 (2026-12-18, early afternoon): P4-3c 6f7fde0 landed full-RD
> recon parity with decode-side recon (task-69). Root cause was NOT the
> prediction path (already decoder-conformant) but three md_core.cpp
> carrier defects: updateTxCandBf never copied depth-1/2 recon (B leaf3 Y
> 555/1024), skip/skip_mode adoption left non-skip recon (B leaf1 Y 512 +
> U 192/1024), TX_64X64 full-loop inverse did not expand the compacted
> 32x32 dq (A + shared A/C/C2 frame-1 Y wrong; spatial-SSE costs moved:
> A row0 Y 33a7bc95...->0e64a5af..., fullDist 722,080->680,224, fullCost
> 96,060,958->90,703,390, cand fullCosts 396,358,941->366,837,406 and
> 96,060,958->90,703,390). Fix md_core.cpp +49/-1 nb; B/A oracles RED
> 3 failed / 6,626 and chosenCost 96060958==90703390 + lumaDiff 1,610; M1-M3
> killed. Re-baseline: dtrace9 Section 19 21 rows changed net 0 lines (all 29
> recon digests now == committed decode-side raw hashes); expected_rdo
> 672,983 B sha CC0AE101... -> a1d5f09b...; golden_rdo byte-identical; ALL
> 29 .obu + 17 raws BYTE-IDENTICAL to 63f6f4f; dtrace2..8, cmp16/17, other
> goldens unchanged; 10/10 decode gates 1:1; matrix 39; l19 28/28 / 82,607;
> l6 432/432 / 571,836; ctest 21/21 @ 378.57 s; cumulative P4 3,714 nb.
> P3/P4 parity gap from 63f6f4f closed for all ten searched artifacts. Not a
> coverage-ledger move; A4 unported >= 4,817 nb. Next: P4-6 F0 4-frame
> all-intra (task-72, in flight), F1 low-delay P, P4-4 multi-tile, P4-7 RA,
> P4-9 lossless, P4-10 hbd, P4-12 RC, P5, P6, P7.

> **UPDATE 30 (2026-12-18, noon): P4-3b slice 4 63f6f4f landed carried-state
> emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline.
> ALL TEN searched artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are now
> carried-state TX_MODE_SELECT streams (the P3-10 handoff note that TX_64X64
> needed an emission-domain fix was wrong: the full-loop quant is already in
> the compacted 32x32 token domain). Re-baseline: A 201->194 B 32FA4A99...,
> C 218->211 B 9C2EE299..., C2 219->212 B 9A80DB6A...; raws B3101849.../
> B63A201D.../A663B7F4...; expected_rdo 672,981 -> 672,983 B sha CC0AE101...
> (2 rows: cmp 16 line 6518, cmp 17 line 6551); G2 cmp 16/17 hybrid
> constants updated; matrix doc A-12/14/15; 26 other .obu + 14 other raws +
> 9 keyframes + forced unchanged; l19 28/28 / 82,592; ctest 21/21 @
> 382.52 s; +187 nb -> cumulative P4 3,665 nb. FINDING confirmed: old
> fixed-chain raw != full-RD recon (1,999/6,144); right-column +/-1
> MD-predictor finding stands for P4-3c (task-69, in flight). Not a
> coverage-ledger move; A4 unported >= 4,817 nb; remaining P4-3b bits
> txDepth-2/rect TEX/lossless gate + P4-4/P4-6/P4-5/P4-9/P4-10/P4-12.

> **UPDATE 29 (2026-12-18, late morning): P4-3b slice 3 68a919d carried-state
> emission for D/D2/E/E2/F1/F2 landed (no new emission code; heap carrier ->
> decideInterGrid2x2 with txModeSelect=1). Re-baseline: obmc 272->225 B,
> warped 301->261 B, gm 1,630->962 B, gm_rot 1,724->1,165 B, ifs 234->209 B,
> interintra 323->307 B (+6 recon raw shas); 23 other .obu + 11 other raws
> unchanged; six goldens diff 0; dtrace2..9 unchanged; 6 decode gates CONTENT
> 1:1; matrix PASS 39; l19 28/28 / 82,620; ctest 21/21 @ 379.31 s; +35 nb
> -> cumulative P4 3,478 nb. Not a coverage-ledger move; A4 unported >=
> 4,817 nb; next A + C/C2 single-leaf carried slice, then MD-predictor fix,
> P4-4/P4-6/P4-5/P4-9/P4-10/P4-12.

> **UPDATE 28 (2026-12-18, mid-morning): P4-3b slice 1 c1d6ca4 + slice 2
> 03c417d landed l7 tx-size/txfm-partition writers + full-RD carried-state
> emission for artifact B (TX_MODE_SELECT header, carried skip/txDepth/txType/
> EOB/coeffs, recon from emitted syntax + carried dq). B re-baselined 236 B
> sha EFB41736... -> 209 B sha 54E66FE7...A9ACB26; recon raw E5505760... ->
> 30ABD04D...561DD7; 28 other .obu + 16 other raws + 9 keyframes + forced
> unchanged; six goldens diff 0; dtrace2..9 do not move; matrix PASS 39;
> ctest 21/21 @ 376.93 s; l7 110/110 / 108,250; l19 28/28 / 83,975;
> +293 + 317 nb = cumulative P4 3,443 nb. FINDING recorded (not fixed):
> full-RD cb.recon != decoder recon on fractional-MV right-column leaves
> (latent since P3-10; own slice). Handoff D/D2/E/E2/F1/F2/C/C2/A
> (TX_64X64). Not a coverage-ledger move; A4 unported >= 4,817 nb.

> **UPDATE 27 (2026-12-18, morning): P4-3 tail fbd3866 landed recursive
> forced keyframe partition tree + 176x144 / 1280x720 artifacts + full-frame
> partition context (+587 added/-256 superseded nb; cumulative P4 non-test
> src 2,833 nb). updatePartitionContextFull fixes the &15 ring bug;
> DcSignLevelCoeffNaT<64>/<1024>; keyframeGridGeometryValid; recursive
> read-back oracle 7/4,590. 176x144 7,315 B + recon 38,016 B; 1280x720
> 241,216 B + recon 1,382,400 B (both libdav1d + libaom-av1 diff 0); 29
> .obu + 17 raws; matrix PASS 39 FAIL 0 SKIP 0 (A21 B15 C3); six goldens
> diff 0; ctest 21/21 @ 377.44 s; l6 432/432 / 571,836; cli 10/10 / 281,462.
> Not a coverage-ledger move; A4 unported >= 4,817 nb; P4-3b (full-RD
> carried-state emission; needs l7 tx-size writers + TX_MODE_SELECT header)
> + P4-4/P4-6/P4-5/P4-9/P4-10/P4-12 remain.**

Status: delegated audit executed 2026-12-17; UNCOMMITTED, for lead review.
Owned write: this file only. Not touched: `tools/coverage_areas.txt`, `docs/todo.md`,
every other doc, `src/`, `tools/golden_gen`; no commit; no build/ctest/GATE run.
Sources: pinned reference `third_party/SVT-AV1` (post-4.2.0 snapshot), the five
`tools/coverage_areas.txt` rows, `docs/coverage_rebaseline_2026-12-17.md`,
`docs/todo.md` register + A0 entries, `docs/campaign_handoff_2026-12-09.md`,
git commit messages for the charge ledgers, and live `src/` greps read on
2026-12-17 (another agent was editing `src/l7_entropy`, `src/l8_bitstream`,
`tools/golden_gen` for M1-a4 during this pass; nothing here depends on their
new lines).

## 1. Method, and the one structural fact a reader must hold

`tools/coverage.ps1` computes per-area `covered = round(lines * fraction)`.
The fraction is a one-number judgement in `coverage_areas.txt`; the tool never
counts covered per file or per function. The "gap" of an area is therefore
**arithmetic** (`lines - round(lines*fraction)`), not a measured uncovered set.
Itemizing it means: enumerate the reference functions/spans the port does NOT
have (verified against live `src/`), sum their non-blank lines, and reconcile
that sum to the arithmetic gap. Where a sum cannot be forced to fit, it is
reported as an explicit residual and NOT assigned to a class to make it close.

All counts are non-blank lines (`Trim().Length -gt 0`), inclusive spans, same
rule as `coverage.ps1`. Function spans were found by a line-based scanner
(top-level signature through the closing `}` in column 0), cross-checked
against the reference; `nb` in every table is a measured span count. Body vs
non-body vs header budgets per area were measured from the same files.

Classes used:
- (a) WALL / carrier-shell: forbidden carrier (pcs/scs/EbPtr/EbPictureBufferDesc/
  thread/rtcd) or config-dead code (`DETAILED_FRAME_OUTPUT=0`,
  `LAD_MG_PRINT=0`).
- (b) NAMED PARK / policy-excluded: parked by a recorded ruling.
- (c) GENUINE PORTABLE GAP: unported portable algorithm the port still needs for
  full parity (docs/production_program_2026-12-17.md: every mode/tool/setting;
  phases P2-P5).
- residual: header/declaration lines and uncredited non-body lines; not a wall
  claim and not a park claim.

**Policy vs portability, stated once.** The W24/W25 closes recorded A3 and A4's
unported algorithms as "carrier-walled under the struct-free ruling". That is a
campaign scope/policy ruling, not evidence that the reference C is
non-portable: every function listed in section 4 is ordinary C arithmetic over
arrays/fields (the port already broke identical carriers for AMVP1, MD1, EMC1,
A3G and others). Under the task's full-parity definition those functions are
(c), not (a). We therefore label them (c) and note in each area that the
campaign booked them as (b).

### 1.1 How each `covered` number was built (the covered ledger, not the gap)

| area | covered | legacy base (no span ledger) | measured charges restated in rows/commits |
|---|---:|---|---|
| A3 | 12,223 | 0.02 -> 355 at row creation (c4f95cb) | 11,865: CS1 74 + HM1 473; IP1 105 + AMVP1 1,523 + MC1 524; A3M 1,361 + A3W 1,019; A3E 1,380 + A6C realloc 470; A3G 2,790 + A4E/A4D/A10Q 126; A3F 1,425; W24 595. Sum 355+11,865 = 12,220 (3 nb rounding drift) |
| A4 | 19,646 | 0.03 -> 933 at row creation; wave-13 close gives A4 2,419 after RE1-RE4 (485+33+576+462 = 1,556), so pre-RE1 base was 863 | restated 18,748 + RE2 A4 carry 33 = 18,781; 18,781 + 863 = 19,644 (2 nb band) |
| A5 | 7,816 | 0.55 -> 4,653 at row creation (c4f95cb); never re-audited | 3,163 = SYM1 436 + wave-11 28 + wave-12 50 + A5E 818 + A5H 1,831; 4,653+3,163 = 7,816 exact |
| A7 | 995 | 0.40 -> 574 at row creation (c4f95cb); no ledger | A7P 421, of which only 152 nb is in A7's own files; 269 nb is cross-charged (A5 234, definitions.h 18, Globals/metadata_handle 17) |
| A12 | 1,413 | none | PAL1 389 + SEG1 116 + SYM1 45 + A12P 549 + A3G 314 = 1,413 exact (SYM1 45 is from entropy_coding.c, an A5 file; PAL1's 407 minus count_colors 18, charged to A11) |

The four legacy bases (355 + 863 + 4,653 + 574 = 6,445 nb, 35% of the 18,241
asserted gap's sibling covered 33,000+) were judgements at metric creation and
are the main reason the asserted areas do not reconcile to live `src/`.

## 2. Per-area itemization

### 2.1 A3 - Inter prediction + motion estimation: gap 5,515

Denominator 17,738 = 20 `.c` files 15,283 (function bodies 12,738, non-body
2,545) + 24 `.h` files 2,455.

(c) GENUINE PORTABLE GAP - 2,003 nb (parity-required per P2 searched ME/inter,
P3 RD, P4 10/12-bit; all currently parked as "wall" by W24/Ruling 2-4):

| reference function(s) | file:lines | nb | why parity still needs it |
|---|---|---:|---|
| `interpolation_filter_search`, `model_rd_for_sb`, `model_rd_for_sb_with_curvfit` | enc_inter_prediction.c:2064-2205, :1983-2045, :629-679 | 122+58+44 | P3 RD inter/interp-filter search cost; W24 out-of-partition 4 fns |
| `svt_aom_inter_pu_prediction_av1` (dispatcher) | enc_inter_prediction.c:3816-3880 | 62 | production inter dispatcher; only pd0/light_pd1/obmc twins landed in l17 |
| `perform_gm_detection`; `svt_aom_motion_estimation_b64` | motion_estimation.c:2636-2735; :2888-2963 | 92+67 | P2 ME driver entry + GM detection; W24/A3F named park |
| `svt_av1_find_best_obmc_sub_pixel_tree_up`; `upsampled_obmc_pref_error`; `upsampled_setup_obmc_center_error`; `search_step_table` | av1me.c:878-1054, :811-848, :850-866; table | 164+35+17+16 | P2 subpel ME/OBMC; W24 named park |
| mcomp subpel family: `second_level_check_fast` 130, `svt_av1_find_best_sub_pixel_tree` 79, `svt_av1_find_best_sub_pixel_tree_pruned` 78, `svt_second_level_check_v2` 58, `first_level_check_fast` 50, `svt_check_better_fast` 40, `two_level_checks_fast` 37, `svt_upsampled_pref_error` 37, `svt_check_better` 28, `svt_first_level_check` 25, `svt_upsampled_setup_center_error` 9 | mcomp.c:422-554, :683-770, :599-681, :289-348, :364-418, :176-215, :559-595, :112-152, :219-244, :256-284, :351-359 | 571 | P2 subpel search tree; the pruned variant is only a park comment in md_core.h and check_better only a park note in motion_search.h |
| `svt_aom_gm_pre_processor`, `svt_aom_global_motion_estimation`, `compute_global_motion` | global_me.c:41-135, :137-303, :320-450 | 86+149+116 = 351 | P2/P3 global-motion estimation drivers; W24 out-of-partition "3 drivers parked" |
| GM correspondence: `correspondence_from_corners` 22, `correspondence_from_mvs` 92, `gm_compute_correspondence` 21, `convert_model_to_params` 5, `determine_gm_params` 5 | global_motion.c:213-237, :239-337, :341-361, :63-67, :364-368 | 145 | P2 GM model from corners/MVs; HM1 parked :213-337 = 114, but :338-368 (26) was not in that park count |
| `svt_av1_highbd_warp_affine_c` 100, `highbd_warp_plane` 37 + uncharged remainder 82 | warped_motion.c:719-827, :829-866 | 219 (137 measured + 82 bounded) | 10/12-bit warp (P4); W24 out-of-partition "highbd twin parked"; A3W charged 1,019 of warped+ransac 1,238 |
| hash hbd picture path (`get_pixels_in_1d_short_array_by_block_2x2` and hbd walk arms) | hash_motion.c:45-54, :84-94 | 23 | P4 10-bit screen-content/intrabc hash; HM1's named park (the port carries `getXorHashValueHbd` but not the hbd plane walk) |
| `svt_aom_highbd_blend_a64_hmask_16bit_c` | inter_prediction.c:2511-2531 | 17 | P4 10-bit inter-intra blend remainder |

(a) WALL / carrier-shell - 445 nb (355 body nb + 90 non-body of the three
whole-file driver spans below):
- `me_process.c` 292 (fn bodies 228: `svt_aom_motion_estimation_kernel_iter` 199,
  ctor 13, kernel 10, dctor 6; +64 non-body) - thread/fifo driver shell.
- `me_context.c` 29 (`me_context_ctor` 11, dctor 4, 14 non-body);
  `me_results.c` 24 (2 ctors 12, 12 non-body) - EbPtr/EbThreadContext shells.
- `adaptive_mv_pred.c` `svt_aom_update_mi_map_enc_dec` 29 +
  `svt_aom_update_mi_map` 46 = 75 - mi-grid mutation (MacroBlockD/pcs; the
  262 nb AMVP1 park list splits into 187 landed in W24 S2-S4 (74+43+23+47)
  plus this 75 nb pair; see section 6).
- `inter_prediction.c` asm setters `svt_aom_asm_set_convolve_hbd_asm_table` 10 +
  `..._asm_table` 15 = 25 - rtcd glue, not portable C.

Residual - 3,067 nb: header/declaration lines and uncredited non-body lines.
Budget: header 2,455 + non-body 2,545 = 5,000; the covered ledger credits about
1,843 of those (e.g. A6C realloc 470 = neighbor_arrays.h/.c ~400 + mcomp.h 62 +
mv.h 8; IP1 inter_prediction.h :80-145; AMVP1 adaptive_mv_pred.h), leaving
3,067. This is NOT a wall or park claim.

Reconciliation (bounded): 12,738 bodies = 10,380 credited as ported + 2,358
identified unported bodies (2,003 (c) + 355 (a)); add the 90 non-body lines
inside the three unported driver files -> 2,448 identified unported surface.
12,223 covered - 10,380 = 1,843 non-body/header credit out of the 5,000
header+non-body budget (2,455 headers + 2,545 non-body, of which 90 are already
inside the 2,448). Gap 5,515 = 2,448 + 3,067 residual. Exact arithmetic closes
under the stated assumptions; completeness of the unported-body list is the
estimate (function-name match + direct greps + manual false-positive repair).

### 2.2 A4 - Mode decision + RDO + pc_tree: gap 11,442

Denominator 31,088 = 9 `.c` files 29,099 (function bodies 27,931, non-body
1,168) + 9 `.h` files 1,989.

Unported surface: 9,371 nb of function bodies. The register and W25 call these
"carrier-walled"; under the parity definition they are (c). W25's own audit
said "~95% structurally carrier-walled, truly portable core ~254 nb" and named
~7,600 nb of parks; that estimate is too low by ~1,800 nb (it omits the RE1
parks `update_stats` 208 + `update_part_stats` 51 = 259 and undercounts several
files), and "the l16_rdo library, already ported" (production_program P3) is
true only for the rate/emission/config side - the full-RD search loop is not
ported.

| file | unported bodies | composition (measured spans) |
|---|---:|---|
| product_coding_loop.c | 4,736 | TX search/tx-tree 2,062 (tx_type_search 476, perform_dct_dct_tx 308, ..._light_pd1 136, perform_tx_partitioning 133, perform_tx_pd0 182, non_normative_txs 113, init_tx_cand_bf 102, tx_reset/update/init neighbor arrays 85+30+21, lpd1_* 65+83+78+25, etc.); md_encode_block family 585 (md_encode_block 349, _light_pd1 138, _pd0 98); CFL 572 (av1_cost_calc_cfl 154, md_cfl_rd_pick_alpha 121, check_best_indepedant_cfl 105, cfl_prediction 157, compute_cfl_ac_components 35); uv-mode search 423 (search_best_mds3_uv_mode 177, search_best_independent_uv_mode 246); pc_tree/partition 534 (test_depth 128, pick_partition_lpd1 91, test_split_partition 79, test_split_partition_pd0 78, pick_partition_pd0 46, init_sb_data 44, pick_partition 42, ...); chroma complexity 289; other 271 (pad_hbd_pictures 67, av1_intra_luma_prediction 61, compute_lpd0_cost_* 112, estimate_ref_frames_num_bits 31) |
| enc_mode_config.c | 1,130 | `svt_aom_sig_deriv_mode_decision_config_default` 538 (:8981-9557); `_rtc` 390 (:9578-9991); `_allintra` 202 (:9993-10230) - all three absent from src (the `_rtc` name appears only in a comment in mode_config.cpp) |
| mode_decision.c | 1,022 | product_full_mode_decision 203, _light_pd1 109, intra_bc_search 132, single_motion_search 102, cand_bf ctor/dctor 41+20+8+5, inter_intra_search 160, wm_motion_refinement 129, obmc_motion_refinement 89 (both only struct fields in md_inject.h:160-163), pick_interintra_wedge 24 |
| rd_cost.c | 766 | inter_fast_cost 184, inter_fast_cost_light 133, estimate_ref_frame_type_bits 124, svt_aom_full_cost 107, get_compound_mode_rate 57, cost_tx_size_vartx 47, get_tx_size_bits 31, get_tx_size_context 31, txb_estimate_coeff_bits_pd0 23, get_switchable_rate 17, full_cost_pd0 12 |
| md_config_process.c | 714 | kernel_iter 193 + kernel 10 + ctx ctor/dctor 19 = 222 (a); cdef filters 137, motion-field 202 (setup_motion_field 67, set_global_motion_field 61, motion_field_projection 56, get_block_position 18), init_frame_rate_tables 33, generate_ibc_data 31, mdc_init_qp_update 11, qm_init 78 (W25 note says build_quantizer landed l3; qm_init itself is absent) |
| md_rate_estimation.c | 449 | update_stats 208, update_part_stats 51, sum_intra_stats 63, update_mv_component_stats 33, av1_update_mv_stats 12, update_palette_cdf 24, update_inter_mode_stats 18, update_filter_type_cdf 10, get_me_qindex 25, get_y_mode_cdf 5 |
| md_process.c | 554 | `svt_aom_mode_decision_context_ctor` 442 + `mode_decision_context_dctor` 112 - (a) struct/EBPtr shell |

Class split: (a) 776 = md_process ctor/dctor 554 + md_config kernel/ctx 222.
(c) 8,595 = 9,371 - 776. The campaign booked all 8,595 as (b) named-park under
Ruling 2/4 / RD-lite; under the task definition they are (c).

Residual - 2,071: headers 1,989 (9 `.h`, counted 0 covered) + uncredited
non-body 82 (non-body 1,168 - 1,086 credited). Reconciliation: ported bodies
= 27,931 - 9,371 = 18,560; covered 19,646 = 18,560 + 1,086 non-body/header
credit; gap 11,442 = 9,371 unported bodies + 1,989 headers + 82 uncredited
non-body. Closes.

Parity gap list (ordered): (1) mode_decision decision loop, intra_bc, inter-intra,
wm/obmc refinement, cand_bf; (2) product_coding_loop pc_tree/partition/depth
tests, tx_type/tx-partition search and md_encode_block; (3) CFL cost/alpha and
independent uv-mode search; (4) rd_cost inter/compound/full costs and tx-size
contexts; (5) the three mode-config derivations; (6) RE1 stats updaters.

### 2.3 A5 - Entropy coding: gap 644

Denominator 8,460 = 5 `.c` files 7,524 (function bodies 5,347; non-body 2,177,
of which cabac_context_model.c CDF/data tables ~1,782) + 6 `.h` files 936.
Covered 7,816 = legacy 0.55 base 4,653 + charges 3,163 (section 1.1).

Measured unported function bodies: **1,800 nb** (the stated gap is 644, 1,156
less). The claimed 0.9239 cannot be reproduced: even crediting every header and
every non-body line, the live budget after the unported bodies is
3,547 ported bodies + 3,113 non-body+headers = 6,660 < 7,816. The overstatement
is 1,138-1,156 nb unless the Tier-2 emission-driver cluster below is given an
"equivalent composition" credit (the port's l6 FS/CS walks compose the intra
keyframe surface that `write_modes_b` covers; that credit was never recorded and
does not cover intrabc/palette/restoration/vartx/cdef/delta_q/non-key).

(c) GENUINE PORTABLE GAP - 1,544 nb (parity-required: M1-a4b non-key modes,
P4 multi-frame/intrabc/palette, P5 filters; booked by lead ruling d1981a3 as
Tier-2 name-park):

| reference function(s) | file:lines | nb |
|---|---|---:|
| `write_modes_b` | entropy_coding.c:4932-5418 | 449 |
| `av1_encode_coeff_1d`; `av1_encode_tx_coef_y`; `av1_encode_tx_coef_uv` | :722-914; :546-609; :611-717 | 179+57+98 = 334 |
| `svt_aom_write_modes_sb`; `set_mi_row_col`; `ec_update_neighbors` | :5423-5551; :4677-4721; :4156-4216 | 125+39+58 = 222 |
| `loop_restoration_write_sb_coeffs`; `write_wiener_filter`; `write_sgrproj_filter`; `svt_av1_reset_loop_restoration` | :4097-4154; :4021-4062; :4064-4095; :4014-4019 | 55+42+30+6 = 133 |
| `write_tx_size_vartx`; `get_tx_size_context`; `write_selected_tx_size` | :4509-4553; :4590-4624; :4626-4643 | 37+31+15 = 83 |
| `write_cdef`; `av1_write_delta_q_index` | :3981-4012; :3962-3979 | 27+16 = 43 |
| `svt_av1_encode_dv`; `write_intrabc_info`; `encode_intra_luma_mode_nonkey_av1` | :4377-4395; :4401-4412; :1046-1058 | 17+12+11 = 40 |
| `set_bitstream_level_tier`; `does_level_match` (level derivation; parked by a comment in header_symbols.cpp) | :111-234; :101-109 | 123+9 = 132 |
| `svt_av1_reset_cdf_symbol_counters`; `reset_nmv_counter`; `reset_cdf_symbol_counter` (multi-frame CDF reset; cabac_context_model.c) | :1970-2059; :1956-1968; :1940-1944 | 90+13+5 = 108 |

Sum of table: 449+334+222+133+83+43+40+132+108 = 1,544. Excluded as replaced by
the port's qindex buckets: `default_coef_probs` 18. Do not count
`encode_intra_luma_mode_kf_av1`, `encode_partition_av1`, `write_cfl_alphas`,
`encode_intra_chroma_mode_av1`: their symbols landed as `writeKfLumaMode`,
`writePartition`, `writeUvMode`, `writeFilterIntra`, `writeSkip` in
entropy.cpp (grep-verified).

(a) WALL / shell - 256 nb: `ec_process.c` 5 functions 195 (`kernel_iter` 118,
`reset_entropy_coding_picture` 42, context ctor 18, kernel 10, neighbor reset
7) + 56 non-body; `ec_results.c` 12 (2 ctors) + 12; entropy_coding
ctor/dctor/reset/slice-finish/tile-ctor 11+9+8+5+7 = 40; bitstream_unit dctor 4
+ `svt_od_ec_enc_clear` 5 = 9.

Residual: headers 936 + non-body 2,177 (mostly CDF/data tables) - not
individually classed; most are credited by the base.

### 2.4 A7 - Bitstream + OBU + headers: gap 441

Denominator 1,436 = 2 `.c` files 892 (bodies 807, non-body 85) + 3 `.h` files
544 (packetization_process.h 28, packetization_reorder_queue.h 57,
av1_structs.h 459). Covered 995 = legacy 0.40 base 574 + A7P 421 (only 152 nb
of A7P is in A7 files).

Ported bodies (exact): packetization_process.c 152 = S1 58
(get_reorder_queue_pos 3, entry 4, pts_descend 7, push 10, pop 11, sort 6,
release_frames 14 - whole-function spans incl. parked shells) + S4 94
(count_frames_in_next_tu 23, copy_data_from_bitstream 12, encode_tu 45,
encode_show_existing 8, clear/set_eos_flag 6).

(a) WALL / config-dead - 655 unported bodies: `svt_aom_packetization_kernel_iter`
450 (fifos/mutexes/wrapper lifetimes/EncodeContext), `svt_aom_packetization_context_ctor`
17 + dctor 5, `release_references_eos` 42 (SCS refs), `collect_frames_info` 25
(svt_av1_get_time + wrapper deref), `malloc_p_buffer` 4,
`print_detailed_frame_info` 102 (config-dead: `DETAILED_FRAME_OUTPUT 0` at
Source/API/EbDebugMacros.h:44; guards packetization_process.c:41/:158/:277/:866),
packetization_reorder_queue.c dctor+ctor bodies 10 (EB_NEW/EB_DELETE).

Reconciliation does NOT close: headers 544 + non-body 85 + unported bodies 655
= 1,284; recorded covered 995 exceeds the maximum live credit (152 ported
bodies + 544 headers + 85 non-body = 781) by 214. Gap 441 = 655 unported bodies
- 214 over-credit. The 574 legacy base is unsupported by any span ledger. Under
a strict header=0 convention A7's gap would be 1,212, not 441.

(c): none in A7's five files. A7 owns no syntax writer; the row itself says the
writer surface lives in entropy_coding.c (A5). See section 6 for the stale "Not
covered" list.

### 2.5 A12 - Palette + segmentation + misc: gap 199

Denominator 1,612 = 1,484 in `.c`/`.inc`/template (function bodies 1,267,
non-body 217) + 128 in 3 `.h` (segmentation.h 25, segmentation_params.h 65,
compute_mean.h 38). Covered 1,413 = charges only (no legacy base).

Every algorithm body is ported (grep-verified against src/l13_palette and
src/l17_inter/blend.cpp, 2026-12-17):
palette.c 675 (24 fns incl. search_palette_luma, cache_based_centroid_refinement,
fast palette contexts, palette_rd_y, cost_and_tokenize, tokenize_color_map);
k_means_template.h 77 (5 bodies x 2 dims); segmentation.c 230 (7 fns incl.
roi_map, segmentation_params, qp derivation); blend_a64_mask.c 282 (6 kernels);
segmentation_params.c tables 3 => 1,267.

Classes: (a) 0, (b) 0, (c) 0. Gap 199 = headers 128 + uncredited non-body 71
(non-body 217 - 146 credited). Cross-charge distortion: SYM1's 45 nb is charged
from entropy_coding.c (A5 file), PAL1's 18 count_colors nb from
pic_analysis_process.c (A11), and A12P's commit-summed spans measure 575 nb
(in-file 521 + cross-file 54) against the adjudicated 549; so A12P's charge is
not independently reconciled (26-63 nb band). Remaining A12 work for parity is
wiring (segmentation_enabled / palette_size stay literal 0 in the emission),
not missing algorithm: that is P4 work, not an unported span.

## 3. Totals and reconciliation

| area | measured gap | (a) wall surface | (c) genuine portable gap | unclassified residual | closes? |
|---|---:|---:|---:|---:|---|
| A3 | 5,515 | 445 | 2,003 | 3,067 | arithmetic closes: 2,448 + 3,067 (bounded) |
| A4 | 11,442 | 776 | 8,595 | 2,071 | closes: 9,371 + 1,989 + 82 |
| A5 | 644 | 256 | 1,544 | -1,156 over-credit; 3,113 hdr/non-body credited | NO: unported bodies 1,800 > gap 644 by 1,156 |
| A7 | 441 | 655 | 0 | -214 over-credit; 629 hdr/non-body | NO: unported bodies 655 > gap 441 by 214 |
| A12 | 199 | 0 | 0 | 199 | closes: 128 headers + 71 non-body |
| **total** | **18,241** | **2,132** | **12,142** | **3,967** | 18,241 = 14,274 identified unported bodies + 3,967 residual |

Notes: (1) (a)+(c) = 14,274 = 14,184 measured unported function bodies across
the five areas + the 90 non-body lines of the three A3 driver files; 3,967
residual = A3 3,067 + A4 2,071 + A12 199 - A5 1,156 - A7 214.
(2) (b) is 0 under the parity definition. The campaign booked the 12,142 (c)
items as (b) named-parks/policy (A4 8,595, A3 2,003, A5 1,544); both readings
are true and the doc reports (c) so no portable algorithm is called a wall.
(3) The largest single distortion is A5: its 4,653 legacy base was never
re-audited and the 0.9239 fraction credits ~1,138-1,156 nb that the live tree
does not contain; A7's 574 base is likewise unsupported (214 over-credit).

## 4. Genuine portable gaps still open, ordered by importance for parity

1. **A4 full-RD decision/RDO/pc_tree surface - 8,595 nb.** Unported portable C
   needed by production phase P3: product_coding_loop.c 4,736 (tx_type_search
   476, perform_dct_dct_tx 308, pc_tree/partition 534, CFL 572, uv-mode search
   423, md_encode_block 585, ...); mode_decision.c 1,022; rd_cost.c 766;
   enc_mode_config.c 1,130; md_config_process.c 492; md_rate_estimation.c 449.
   The production program's "the l16_rdo library, already ported" holds for the
   rate tables/emission/config slices only; the search loop, pc_tree and tx/CFL
   searches are absent (grep: tx_type_search, md_encode_block,
   svt_aom_product_full_mode_decision, inter_intra_search,
   sig_deriv_mode_decision_config_default/_rtc/_allintra, svt_aom_inter_fast_cost,
   search_best_independent_uv_mode all NO MATCH in src/).
2. **A3 searched-ME / inter / GM surface - 2,003 nb.** mcomp subpel 571, av1me
   OBMC subpel 232, ME drivers 159 (perform_gm_detection,
   svt_aom_motion_estimation_b64), global_me 3 drivers 351, GM correspondence
   145, enc_inter_prediction RD/dispatcher 286, hbd warps/hash/blend 259. P2
   needs these directly; none is in src (all greps NO MATCH; see 2.1).
3. **A5 emission-driver / multi-frame / level surfaces - 1,544 nb.** The
   write_modes_b subtree (1,304 nb: block emission driver, token-chain drivers,
   ec_update_neighbors, restoration/CDEF symbols, vartx/selected-tx-size,
   intrabc DV, delta-q index, non-key luma mode), CDF reset counters 108, level
   derivation 132. Needed by M1-a4b (non-key intra blocks), P4 (multi-frame,
   intrabc, palette, multi-tile) and P5 (filter symbols). Currently name-parked
   by ruling d1981a3; write_intrabc_info / encode_dv / non-key luma mode are
   cleanly portable and small.
4. **A7 and A12: none in-area.** A7's residual files are thread/queue drivers
   and declarations; A12's algorithm surface is complete.

## 5. Not independently verifiable / estimate list

- Every "gap" in this doc is arithmetic from a scalar area fraction; no tool has
  ever measured covered per line. Covered ledgers are charge sums, most
  span-measured, on top of four legacy bases with no ledger (A3 355, A4 863,
  A5 4,653, A7 574).
- Unported-body lists are bounded estimates: function-name/camel matching over
  the pinned reference plus direct greps and manual false-positive repair
  (corrected examples: `update_redundant` landed in md_core.cpp;
  `svt_aom_partition_rate_cost` landed md_core.cpp; `set_bitstream_level_tier`
  is only a park comment; `svt_aom_update_stats` only a park note; `cfl_prediction`
  in pd_helpers is a different function). Functions under 5 nb and non-function
  data lines were not individually audited; a missed unported helper would move
  a few nb between (c) and the residual.
- A4 unported-body total 9,371 vs W25's ~7,600 + 254 estimate; W25's file
  figures are lower than measured for product_coding_loop.c (4,287 vs 4,736),
  rd_cost.c (718 vs 766), enc_mode_config.c (1,012 vs 1,130), md_rate_estimation.c
  (188 vs 449, omitting update_stats/update_part_stats 259). W25 also did not
  scan md_process.c ctor/dctor 554.
- A5 overstatement: 1,156 nb if all identified bodies are unported, 1,138
  if default_coef_probs 18 is credited as replaced by buckets. If write_modes_b
  and its subtree are credited as "equivalent composition", the overstatement
  falls to about 300 nb; that credit is not the campaign's convention and leaves
  intrabc/restoration/cdef/delta_q/vartx/non-key modes uncredited.
- A12P charge: commit-summed 612 nb (in-file measured 521 + cross-file 54 = 575)
  vs adjudicated 549; 26-63 nb difference unresolved.
- A3 CS1 +74 nb is charged to A3 from A14's files (compute_sad_c.c, sad_av1.c);
  A7P 269/421 is charged from A5/A13/Globals files; A12 SYM1 45 is charged from
  A5's entropy_coding.c. Cross-area charges make each area's fraction a ledger
  of files it does not own.
- No build/ctest/GATE was run for this audit; `src/l7_entropy` and
  `src/l8_bitstream` were being edited concurrently for M1-a4 (the M1-a4a gate
  size changed to 886,881 B during this pass); reference line numbers are pinned
  and stable, and every src claim here is a symbol-presence/absence check, not
  a src line citation.

## 6. Stale prose verification (the rebaseline's list, verified and corrected)

| item | recorded | verified reading (2026-12-17) |
|---|---|---|
| A10 | components 2,924+1,247+823+810 = 5,804; residual stated 5,598; measured gap 5,597 | File counts reproduce exactly (enc_dec_process.c 2,924; resource_coordination_process.c 1,247; pic_manager_process.c 823; sys_resource_manager.c 810). The 5,804 is the four files' TOTAL, not the residual: A10Q/A10R/A10S landed lines inside those files (A10Q: enc_dec_process/segments/tasks/results + MD-scan/PD-detector/SSIM; A10R: resource/sys/pic-manager), so the residual cannot equal 5,804. Use the measured gap 5,597; the stated 5,598 is +1 off. Do not quote 5,804 as a residual. |
| A8 | "~1,200 nb remain"; `svt_sb_compute_cdef_list` mixed with structural parks | Gap is 1,215. The one algorithmic gap is `svt_sb_compute_cdef_list` = enc_cdef.c:153-184 = 30 nb non-blank (32 physical lines; the A8 row's CDEF3 citation ":153-:199" is wrong - 199 is inside cdef_apply_fb; W23's ":153-:184" is right). The remaining ~1,185 nb is unnamed structural parks/prior-wave-open files, not counted. |
| A11 | bounded walls ~787 + residual X 1,037 = 1,824; "remaining ~700"; "fft pair HOLD (278)" in park list | Gap 2,524. The bounded ledger 1,824 leaves ~700 with named-park names only, no span counts. The fft pair HOLD 278 is STALE: landed and charged AN12-AN14 (docs/todo.md:4733-4734 "A11 register correction"), already inside covered 9,504; it must be removed from the park list and is NOT part of the gap. Correct statement: gap 2,524 = 1,824 bounded + ~700 unverified, with the fft item struck. |
| A9 | fraction 0.99849; row says K3b (initial-RC dctor) pending; named parks (TPL-lambda, mutex, debug prints, pick-q shell) | Prints 100% at P0 because 5,942/5,951 = 99.849%; gap 9 is real. Quote 99.85% or the 9-line gap. K3b is STALE: landed 79547e2, initial-rate-control context lives in src/l15_rc/rc_kernel.cpp. The 9 nb is the A9E judge-cap residue (A9E reported 1,493; charged 1,000 A9 + 72 A4, rest re-measured over remaining capacity), not a 9-nb span ledger; treat as unverified/estimate. |
| A14 | prints 100% (1,466/1,466), gap 0; IP1 paragraph says per-size SAD wrappers "remain the named A14 park"; opening paragraph says pack_unpack_c / encode_txb_ref_c / filterintra_c "not ported" | 100% and gap 0 hold. The IP1 sentence is stale in status AND count: SW1 landed the nxm helper 18 nb + 44 sadMxN/sadMxNx4D instances 73 nb + 22 OBMCSADMxN instances 28 nb = 119 nb (compute_sad_c.c and sad_av1.c are fully ported). The opening "not ported" list is also stale: PU1 landed pack_unpack_c whole (183 nb); the overlap audit recorded encode_txb_ref_c (40) landed at l7 entropy.cpp, filterintra_c (93) + intra upsample (20) at l4, compute_mean.h all landed. The later wave paragraphs supersede the opening. |
| A7 (added) | "Not covered: multi-tile (tile_info loop, tile-group OBU), metadata OBU, show_existing_frame, frame_size_override, film-grain params writer, global-motion params, bitstream level, redundant frame header, subsampling/bit-depth variants" | Most are LANDED in l7/l8, mostly by A5H 2026-11-14 and A7P: write_tile_info_max_tile/write_tile_info (header_symbols.cpp), writeTileGroupHeader (packet_helpers.cpp), writeObuMetadata/writeMetadataAv1 (packet_helpers.cpp), encode_show_existing (packet_helpers.cpp), write_frame_size_with_refs/write_frame_size, write_film_grain_params, write_global_motion_params/write_global_motion, write_bitstream_level, write_color_config/write_bitdepth (header_symbols.cpp). Redundant frame header is vacuous: OBU_REDUNDANT_FRAME_HEADER is an enum only, never emitted by the pinned encoder (no use in Codec/*.c). The genuinely unported header items are in A5 (set_bitstream_level_tier 123, write_cdef 27, av1_write_delta_q_index 16, non-key luma mode 11), not in A7's files. |
| A3 (added) | AMVP1 "parks named: init_xd (74), the mi-map mutation quartet (118), init_wm_samples (23), warped_motion_parameters (47)" | STALE: W24 landed them - 4b8fb65 init_xd 74, cbf5112 copy_mi_map_grid + get_mbmi 43, 9233410 init_wm_samples 23, 187c4ee warped_motion_parameters 47 (in amvp.cpp/.h) = 187 nb. The only unported part of that list is the mi-map pair update_mi_map_enc_dec 29 + update_mi_map 46 = 75 nb. W24's audit states adaptive_mv_pred.c as 1,710 ported / 75 parked / 22 remainder. |
| A5 (added) | "Not covered: every inter symbol; palette/segmentation symbols; the non-reduced tx sets; angle-delta != 0; delta_lf"; "Tier-2 emission-dead cluster (~450 nb)" | The first two classes landed (A5E 818 inter symbols; SYM1 436 palette/seg symbols), so the row's "Not covered" clause is stale. The measured Tier-2 cluster is 1,304 nb (2.3), not ~450 (ruling d1981a3) or ~800 (handoff section 7). Non-reduced tx sets / angle-delta / delta_lf are not individually span-counted. |

## 7. Recommended next steps for a wall-excluded parity metric

1. Do not derive walls from the 18,241. Only the (a) spans here are evidenced
   walls (2,132 nb = 2,042 body nb + 90 driver non-body). Put them in an explicit
   `tools/nonportable_lines.txt` (`area|file:span|nb|reason`), keep the
   wall-inclusive headline, and print a second line
   `WALL-EXCLUDED: covered / (total - itemized_walls)` plus
   `UNCLASSIFIED GAP` so the residual stays visible.
2. Fix the two unsupported bases before trusting any wall-excluded ratio:
   A5's 4,653 (0.55) and A7's 574 (0.40), and re-audit A3's 355 and A4's 863.
   Rebuild `covered` from span charges (the (c)+(a)+(credited non-body) ledger
   in this doc), not from a scalar carried forward from 2026-09-27.
3. Re-open the A5 scope ruling: the Tier-2 cluster is 1,304 nb and contains
   `encode_intra_luma_mode_nonkey_av1` (11 nb), needed by M1-a4b's non-key
   frame with intra blocks; the rest is needed by P4/P5. Name-parking it leaves
   a real parity gap and makes 0.9239 unreproducible.
4. Treat A4's "the l16_rdo library, already ported" in the production program
   as referring to the rate/emission/config slices only; the P3 plan must budget
   the 8,595 nb of unported full-RD search loop (or formally re-scope parity).
5. Adopt one header/boilerplate convention globally (A2 counts headers 0
   covered; other areas implicitly credit them), and state it in
   `coverage_areas.txt`; without it A3's 3,067 and A4's 2,071 residuals are
   convention-dependent.
6. Stop quoting "18,241 asserted" as if it were a remaining-work figure. The
   honest three-line summary is: 14,184 nb of identified unported function
   bodies + 90 driver non-body lines (2,132 wall surface, 12,142 portable and
   parity-required under the parity definition, most of it booked as campaign
   parks), 3,967 nb of
   header/non-body/over-credit accounting residual, and two areas (A5, A7)
   whose recorded fractions exceed what the live tree supports.
