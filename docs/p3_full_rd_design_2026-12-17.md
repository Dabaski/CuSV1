# P3/M3 design: full-RD decision parity (2026-12-17)

Status: design + slice register; base HEAD `e75d75b` (P2-16 close). Owned write:
this file, then the P3-1/P3-2 additive slices in `src/l16_rdo`, `src/l6_pipeline`,
`tools/golden_gen` (never `expected_primitives.txt` unless a GATE walk is added).
Sources read: `docs/production_program_2026-12-17.md` sec "P3 - M3: RD decision
parity" (:435-459) and "Correction to the P3 assumption" (:65-68),
`docs/gap_itemization_2026-12-17.md` sec 2.2 (:303-341) + ERRATA 2
(:17-36), `docs/todo.md` USER DIRECTION (:5949-6270) + NEXT ACT (:7794-7801),
`docs/p2_m2_searched_me_design_2026-12-17.md` sec 1.3, and the live tree:
`src/l16_rdo`, `src/l6_pipeline`, `src/l15_rc`, `src/l3_transforms`,
`src/l4_intra`, `src/l17_inter`, `src/l5_motion`, `src/l7_entropy`,
`src/l8_bitstream`, `tools/golden_gen`, and the pinned reference
`third_party/SVT-AV1/Source/Lib/Codec`. Every existence/absence claim below was
checked by grep or a span read on the live tree; every reference `file:line`
claim is a read of the pinned tree. "Reference nb" is non-blank lines
(`Trim().Length > 0`, comments counted), inclusive span, same rule as the gap
ledger and `coverage.ps1`, so the numbers below reproduce the gap figures where
the spans agree.

## 0. Verdict and six corrections to the brief

P3 replaces the project's fast-cost/SAD decision policy with SVT's full-RD
decision loop: a candidate is reconstructed through forward transform, quant,
inverse quant, inverse transform and recon, its coefficient rate is estimated
from the quantized levels, and the mode rate + coeff rate + distortion are
composed into a `RDCOST(lambda, rate, dist)` full cost that the chooser
minimizes. The task text named libaom-style primitives (`av1_rd_cost`,
`init_rd_cost`, `txb_rd_cost`, `block_rd_cost`, `rd_cost_update`) and
`calc_scr_to_recon_dist`. The pinned reference is SVT-AV1, so the exact names
are different. Measured corrections:

1. **Those five rd-cost primitives do not exist in the pinned reference.**
   grep over `third_party/SVT-AV1/Source/Lib/Codec` finds no `av1_rd_cost`,
   `init_rd_cost`, `txb_rd_cost`, `block_rd_cost` or `rd_cost_update`. The
   reference's RD primitives are the `RDCOST` macro (`rd_cost.h:36-38`,
   already reflected in `rate_est.cpp` and `md_core.cpp:1841`) and the
   `rd_cost.c` surface: `svt_aom_full_cost` (:1349-1470, 107 nb),
   `svt_aom_full_cost_pd0` (:1330-1343, 12), `svt_aom_txb_estimate_coeff_bits`
   (:1233-1328, 85), `svt_aom_txb_estimate_coeff_bits_pd0` (:1206-1231, 23),
   the tx-size bits family (`cost_tx_size_vartx` :1591-1649 47,
   `get_tx_size_context` :1686-1720 31, `cost_selected_tx_size` :1722-1745 21,
   `svt_aom_tx_size_bits` :1749-1778 29, `svt_aom_get_tx_size_bits` :1782-1816
   31) and `svt_aom_coding_loop_context_generation` (:1475-1494, 19).
2. **`calc_scr_to_recon_dist` is `calc_scr_to_recon_dist_per_quadrant`
   (product_coding_loop.c:7980-8033, 50 nb).** It writes the per-quadrant
   source-vs-recon distortion slots consumed by `full_loop_core`; it is not in
   `rd_cost.c`.
3. **The port's TX-size domain constants are one short of the reference, and
   the W25 `txsize_to_bsize` table is the identity instead of the reference
   BlockSize values.** Reference `definitions.h` enumerates `TX_4X4=0,
   TX_8X8=1, TX_16X16=2, TX_32X32=3, TX_64X64=4, TX_4X8=5` so
   `TX_SIZES = TX_4X8 = 5`, `MAX_TX_CATS = TX_SIZES - TX_SIZE_CTX_MIN = 4`,
   and `TXFM_PARTITION_CONTEXTS = (TX_SIZES - TX_8X8)*6 - 3 = 21`. Live
   `src/l16_rdo/rate_est.h:216-219` and `tools/golden_gen/rdo_shims.h:228-231`
   carried `MAX_TX_CATS 3` and `TXFM_PARTITION_CONTEXTS 15` (and the shim
   `TX_SIZES = 4`). The ported W25 `txfmPartitionContext` (rate_est.cpp:2888)
   computed `(19 - 1 - max_tx_size) * 2` (using TX_SIZES_ALL 19 instead of
   TX_SIZES 5), so it produced contexts far outside the 15-entry table for
   every bsize, and the W25 `txsizeToBsize` table was the identity `{0..18}`
   while the reference maps TxShape to BlockSize enum values
   `{0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}` (inv_transforms.h:364-384);
   `txfmPartitionUpdate` therefore wrote the wrong mi_size_wide/high at every
   non-square and every 8x8/16x16 shape. P2 never called these helpers, so both
   defects were latent. Because the G2 world (rdo_shims.h) carries the reduced
   TX domain for the committed P2-6 rows, the P3-1 oracle is a separate
   generator, `golden_p3rd`, with the reference domain; the port's G2 replay
   keeps comparing its legacy 27/30-value spans (test_rdo_golden.cpp) while
   the new entries are pinned by `expected_p3rd.txt`.
4. **The gap's rd_cost.c 766 nb omits 135 nb of bodies.** The listed 11
   functions sum exactly to 766, but `svt_aom_txb_estimate_coeff_bits` (85),
   `cost_selected_tx_size` (21) and `svt_aom_tx_size_bits` (29) are unported
   and unlisted. P2 landed 515 nb (the inter fast-cost family: 184+133+124+57
   +17), leaving **405 nb** of rd_cost.c unported today (spans measured below),
   not 251. This is the same "list is a floor" finding as P2's errata.
5. **P2's `product_full_mode_decision` is a driver-equivalent chooser, not a
   verbatim port.** `svt_aom_product_full_mode_decision` (mode_decision.c:
   3882-4112, 203 nb) is grep-absent from `src/`; its strict-< first-min rule
   lives in `pipeline::chooseBestInterCandidate` (`inter_decision.cpp`) over
   fast costs. P3 owns the full-cost chooser and the signal-copy tail (mv,
   drl_ctx, tx type, eob, coeff bitmasks).
6. **The full-cost path is already threaded in l6, but unwired.** `md_core.h`
   declares `FlCtx::fullLoopFn / fullLoopPd0Fn / fullLoopLightPd1Fn`
   (`md_core.h:367-376`), `mdStage1/2/3` already call them (`md_core.cpp:273,
   308, 323, 341`), and `fastLoopCore` seeds `*full_cost = *fast_cost`
   (`md_core.cpp:2098`). P3 supplies the callables; the P2 driver does not yet
   run MDS1..MDS3 full-loop stages, so P2's `expected_rdo` rows are unaffected
   by additive P3 slices.

## 1. Measured unported-A4 surface at e75d75b

A4's nine `.c` files (`coverage_areas.txt` row A4): product_coding_loop.c,
mode_decision.c, rd_cost.c, md_rate_estimation.c, md_config_process.c,
md_process.c, enc_mode_config.c, pass2_strategy.c, ac_bias.c. Measured total
non-blank lines (function bodies, inclusive spans, comments counted):

| file | ref lines | fns | all fn nb | unported at gap | P2 landed | unported now (measured) |
|---|---:|---:|---:|---:|---:|---:|
| product_coding_loop.c | 10,992 | 129 | 9,740 | 4,736 | 380 | 5,271 (+859 full_loop_core family, +50 calc_scr, +6 init_fast_loop) |
| mode_decision.c | 4,490 | 86 | 3,887 | 1,022 | 504 | 518 (203 + 109 + 132 + 74; + unlisted helpers) |
| rd_cost.c | 1,867 | 41 | 1,610 | 766 | 515 | 405 (incl. 19 context generation) |
| md_rate_estimation.c | 1,107 | 20 | 951 | 449 | 0 | 449 (inter block 90 landed in P2-6) |
| md_config_process.c | 1,098 | 20 | 883 | 492 | 33 | 459 |
| md_process.c | 814 | 8 | 699 | 554 | 0 | 554 (ctor/dctor shell) |
| enc_mode_config.c | 10,252 | 145 | 9,172 | 1,130 | 0 | 1,130 (three sig_deriv dispatches) |
| pass2_strategy.c | 1,272 | 36 | 1,003 | 0 | 0 | 0 (P4: rate-control pass structure) |
| ac_bias.c | 212 | 5 | 134 | 0 | 0 | 0 (8-bit surface landed RE4/A4F; hbd 30 nb P4) |

P2's measured A4 landings over the gap ledger: product_coding_loop.c
`md_encode_block` (349) + `estimate_ref_frames_num_bits` (31) = 380;
mode_decision.c `single_motion_search` (102) + `inter_intra_search` (160) +
`svt_aom_wm_motion_refinement` (129) + `svt_aom_obmc_motion_refinement` (89) +
`pick_interintra_wedge` (24) = 504 (via l16 `inter_search.cpp` / l17 drivers;
the gap's mode_decision list sums to 920 and omits `single_motion_search` 102,
so 920 + 102 = 1,022 exactly); rd_cost.c 515 (see correction 4);
md_config_process.c `init_frame_rate_tables` (33). The gap's 8,595 unported +
P2 audit unlisted 934 (859+50+19+6) = 9,529 at P2 start; P2 took 1,432 nb of
A4 (380+504+515+33), leaving the P3/P4 portable A4 remainder at **8,097 nb**
plus the 90 nb inter rate block that P2-6 also landed (so ~8,007 nb), against
the program's ~7,800 nb estimate.

### 1.1 P3-owned unported functions (measured spans, grep-verified)

"Twin" is the live port counterpart; "absent" means grep found no snake or
camel twin in `src/` or `tools/golden_gen` (comments checked by hand).

| ref function | ref span | nb | live status at e75d75b | slice |
|---|---|---:|---|---|
| `svt_aom_tx_size_bits` | rd_cost.c:1749-1778 | 29 | absent; threaded as `ClPcs::txSizeBitsFn` (`coding_loop_driver.h:382`) | P3-1 |
| `svt_aom_get_tx_size_bits` | rd_cost.c:1782-1816 | 31 | absent | P3-1 |
| `cost_tx_size_vartx` | rd_cost.c:1591-1649 | 47 | absent | P3-1 |
| `cost_selected_tx_size` | rd_cost.c:1722-1745 | 21 | absent (only a comment in rate_est.h:1092) | P3-1 |
| `get_tx_size_context` | rd_cost.c:1686-1720 | 31 | absent | P3-1 |
| `svt_aom_full_cost_pd0` | rd_cost.c:1330-1343 | 12 | absent | P3-1 |
| `svt_aom_full_cost` | rd_cost.c:1349-1470 | 107 | absent | P3-1 |
| `svt_aom_txb_estimate_coeff_bits_pd0` | rd_cost.c:1206-1231 | 23 | absent | P3-2b |
| `svt_aom_txb_estimate_coeff_bits` | rd_cost.c:1233-1328 | 85 | absent | P3-2b |
| `svt_aom_coding_loop_context_generation` | rd_cost.c:1475-1494 | 19 | absent | P3-3 |
| `calc_scr_to_recon_dist_per_quadrant` | product_coding_loop.c:7980-8033 | 50 | absent | P3-2 (landed) |
| `product_coding_loop_init_fast_loop` | product_coding_loop.c:958-964 | 6 | absent; threaded wall (`coding_loop_helpers.h:10-25`) | P3-3 |
| `full_loop_core` | product_coding_loop.c:6772-6962 | 183 | absent; `FlCtx::fullLoopFn` (`md_core.h:369`) | P3-4 |
| `full_loop_core_pd0` + helpers | :5891-6468 | 523 | absent; `FlCtx::fullLoopPd0Fn` | P3-4 (pd0 later) |
| `full_loop_core_light_pd1` | :6473-6632 | 153 | absent; `FlCtx::fullLoopLightPd1Fn` | P4/P3-n |
| `svt_aom_product_full_mode_decision` | mode_decision.c:3882-4112 | 203 | absent; P2 `chooseBestInterCandidate` covers the strict-< rule only | P3-5 |
| `perform_dct_dct_tx` | product_coding_loop.c:5520-5845 | 308 | absent | P3-4 |
| `perform_tx_partitioning` | :5222-5371 | 133 | absent | P3-4 |
| `perform_tx_pd0` | :4271-4472 | 182 | absent | P4 (pd0) |
| `tx_type_search` | :4534-5037 | 476 | absent | P3-6 |
| `init_tx_cand_bf` / `update_tx_cand_bf` / `tx_*` neighbours | :5039-5220, :4027-4244 | 330 | absent | P3-6 |
| `perform_dct_dct_tx_light_pd1` | :5376-5517 | 136 | absent | P4 |
| `non_normative_txs` | :9099-9226 | 113 | absent | P4 |
| `av1_intra_luma_prediction` | :3960-4025 | 61 | absent; `intra::buildIntraPredictors` covers the prediction kernels | P3-3/4 |
| `av1_cost_calc_cfl` / `md_cfl_rd_pick_alpha` / `compute_cfl_ac_components` / `cfl_prediction` | :3327-3492, :3500-3630, :3633-3670, :3678-3846 | 572 | absent (`svt_aom_get_intra_uv_fast_rate` and the CFL rate tables are ported) | P3-8 |
| `search_best_mds3_uv_mode` / `search_best_independent_uv_mode` | :7248-7453, :7466-7731 | 423 | absent | P3-8 |
| `md_encode_block_pd0` / `_light_pd1` | :8261-8370, :8945-9097 | 236 | absent | P4 |
| pc_tree/partition search: `test_depth` 128, `test_split_partition` 79, `test_split_partition_pd0` 78, `svt_aom_pick_partition_pd0` 46, `svt_aom_init_sb_data` 44, `svt_aom_pick_partition` 42, `test_split_partition_lpd1` 16, `svt_aom_pick_partition_lpd1` 91 | :10351-10992 | 534 | absent | P3-9 |
| `svt_aom_sig_deriv_mode_decision_config_default` / `_rtc` / `_allintra` | enc_mode_config.c:8981-9557, :9578-9991, :9993-10230 | 538+390+202 = 1,130 | absent (the `_rtc` name appears only in a mode_config.cpp comment) | P3-7 |
| `md_rate_estimation.c` stats updaters: `svt_aom_update_stats` 208, `svt_aom_update_part_stats` 26, `sum_intra_stats` 63, `update_mv_component_stats` 33, `av1_update_mv_stats` 12, `update_palette_cdf` 24, `update_inter_mode_stats` 18, `svt_aom_get_me_qindex` 25, `get_y_mode_cdf` 5 | md_rate_estimation.c:586-590, :641-750, :755-818, :823-1073, :1075-1105 | 449 | absent; `ClPcs::updateStatsFn` wall (`coding_loop_driver.h:388`) | P3-7 (update_stats CDF cells) |
| `md_config_process.c` remainder: `set_global_motion_field` 61 (landed as l6 global_me), `motion_field_projection` 56, `av1_setup_motion_field` 67, `update_cdef_filters_on_ref_info` 88, `me_based_cdef_skip` 49, kernel_iter 193 + kernel 10, `svt_av1_qm_init` 78 + quantizer 74 + qmlevels 26, `svt_av1_hash_table_create` 33, `derive_*_coeff_level` 54, `mdc_init_qp_update` 11, `get_block_position` 18, ctor/dctor 19, `init_frame_rate_tables` 33 (P2) | md_config_process.c | 883 total | set_global_motion_field landed l6; init_frame_rate_tables landed P2-6; qm/quantizer landed l3; remaining ~400 | P3-3/P3-7/P4/P5 |
| `md_process.c` ctor/dctor/setup: context dctor 112, ctor 442, `av1_lambda_assign_md` 32, reset 24+27, configure_sb 12, setup_pc_tree 22, set_nics 28 | md_process.c:35-812 | 699 | `av1_lambda_assign_md` landed l6 (`coding_loop_helpers`); ctor/dctor are EB* shell | P4 (shell) |
| `mod_decision.c` helpers: cand_bf ctor/dctor 74, `intra_bc_search` 132, `inject_*` remainder, `generate_md_stage_0_cand` 101, `av1_drl_ctx` 113, `aom_av1_set_ssim_rdmult` 41, `svt_aom_set_tuned_blk_lambda` 54, SSIM 176 | mode_decision.c | 3,887 total | P2 landed the injectors/refinement; cand_bf ctor/dctor, intra_bc (P4), stage_0 cand generator (P3-5) remain | P3-5/P4 |

### 1.2 Already-ported pieces P3 plugs into (grep-verified)

| capability | live port | note |
|---|---|---|
| forward/inverse transforms, quant/dequant (l3) | `src/l3_transforms` | fwd/inv txfm + quant tables; 4x4..64x64 8-bit; hbd P4 |
| intra prediction (l4) | `intra::buildIntraPredictors` etc. | used by P2-15b inter-intra; P3-3 reuses |
| inter prediction + IFS + inter-intra (l17) | `inter::interPuPredictionAv1`, `interIntraPrediction`, `combineInterintra`, `modelRd*` | P2-8/9/15 oracles |
| ME + subpel + GM (l5/l6) | `motion::motionEstimationB64`, both subpel trees, `global_me` | P2-5..P2-14 |
| quantize_inv_quantize, trellis, shave, recon wrapper (full_loop.c remainder) | `src/l16_rdo/full_loop.{h,cpp}` (816 lines; `quantizeInvQuantize`, `quantizeInvQuantizeLight`, `shaveCoeff`, `computeCulLevel`, `skipChromaRateEst`, `doMdRecon`) | RE2/RE3/A4F; full_loop_core calls the quant/inv chain but itself is absent |
| coefficient rate estimation | `src/l16_rdo/rate_est.cpp`: `costCoeffsTxb` (:1539, the `cost_coeffs_txb` twin), `costCoeffsEob`, `getEobCost`, `txbInitLevels`, `transformTypeRateEstimation`, `costSkipTxb`, `optimizeB`, `fastOptimizeB` | RE2/RE3; self-authored + partial GATE tests; compiled-SVT oracle for the coeff chain is P3-2's target |
| syntax/mv rate tables | `rate_est.cpp`: `estimateSyntaxRate` (intra + inter, :1098), `estimateCoefficientsRate`, `estimateMvRate`, `buildNmvCostTable`; G2 Sections 1-4, 9, 16 | compiled-SVT oracled |
| inter fast cost + pred contexts + compound/switchable rates | `inter_cost.cpp` (`svtAomInterFastCost`, `estimateRefFrameTypeBits`, `getCompoundModeRate`, `svtAomGetSwitchableRate`, `estimateRefFramesNumBits`), `inter_ctx.cpp` | P2-7a/b; G2 Sections 10-11 |
| distortion kernels | `rate_est.cpp` `psyDistortion`, `psyFullDist`; `l17` `svt_aom_sse_c`; `l3`/l6 SSE | full-distortion chain S1/RE4 |
| lambda / rdmult | `l15_rc` `computeRdMultBasedOnQindex`, `av1LambdaAssignMd`, `dcQuantQtx`; `pipeline::computeRdMult` fixed P2-10c (bit depth 8/10/12) | fixture lambda 33,847 for qindex 100 |
| md_core stage walkers + fast loop | `src/l6_pipeline/md_core.cpp`: `fastLoopCore`, `mdStage0/1/2/3`, `sortFullCostBasedCandidates`, `constructBestSortedArraysMdStage3`, `pickPartition*` gates | P2/RE-derived; `fullLoopFn` hooks are null in the P2 driver |
| coded-block carrier + emission | `coding_loop_driver.{h,cpp}` (`ClBlk`, `ClPcs`, `txSizeBitsFn`, `updateStatsFn`), `inter_emission.cpp`, `l7` writers, `l8` headers, `l19` adapters | P1/P2 artifacts |

## 2. Reference full-RD data flow mapped onto the port

Per block (`md_encode_block`, product_coding_loop.c:9262-9630):

```
source block (input_pic, blk_org_x/y)
  -> generate_md_stage_0_cand (mode_decision.c:3634-3745; inter injectors
     :2517-2957, intra injectors :3200-3382)             [PORTED, P2]
  -> md_stage_0 / fast_loop_core (product_coding_loop.c:1582-1714, :1209-1293)
       prediction + luma fast distortion (VF variance) + fast cost
       = svt_aom_inter_fast_cost / svt_aom_intra_fast_cost   [PORTED, P2]
       -> fast_cost array, luma_fast_dist, fast_luma_rate, fast_chroma_rate
  -> md_stage_1/2/3 (product_coding_loop.c:6964-7018, :7084-7129)
       full_loop_core (product_coding_loop.c:6772-6962, 183 nb)  [P3-4]
         for each candidate buffer:
           predict (already computed in stage 0) -> residual
           -> av1_perform_inverse_transform_recon / perform_dct_dct_tx
              (product_coding_loop.c:695-953, :5520-5845; TX search
               tx_type_search :4534-5037, perform_tx_partitioning :5222-5371)
              -> quantize_inv_quantize (full_loop.c:1519-1753)
                   [PORTED l16_rdo::quantizeInvQuantize + trellis/shave]
              -> recon block
           -> calc_scr_to_recon_dist_per_quadrant (:7980-8033)  [P3-2]
              fills y/cb/cr_distortion[DIST_SSD|DIST_SSIM][0|1] (non-skip/skip)
           -> svt_aom_txb_estimate_coeff_bits (:1233-1328)      [P3-2b]
              -> svt_av1_cost_coeffs_txb (:355-474) [PORTED costCoeffsTxb]
              -> av1_cost_skip_txb (:213-222)        [PORTED]
           -> svt_aom_full_cost (:1349-1470)                    [P3-1]
              skip-coeff vs non-skip decision (inter, non-lossless):
                non_skip_cost = RDCOST(lambda, y/cb/cr_coeff_bits
                               + non_skip_tx_size_bits + skip_fac[ctx][0], SSD[0])
                skip_cost     = RDCOST(lambda, skip_fac[ctx][1]
                               + skip_tx_size_bits, SSD[1])
                if skip_cost < non_skip_cost -> adopt skip signals
              coeff_rate -> mode_rate = fast_luma_rate + fast_chroma_rate
                                      + coeff_rate
              mode_cost = RDCOST(lambda, mode_rate, y+cb+cr SSD[0])
              skip_mode_allowed: skip_mode_cost = RDCOST(lambda,
                  skip_mode_fac[ctx][1], y+cb+cr SSD[1]);
                  if skip_mode_cost <= mode_cost -> adopt skip_mode
              cand_bf->full_cost = mode_cost; total_rate; full_dist;
              (tune_ssim > 0: full_cost_ssim = RDCOST(lambda, mode_rate,
                  y+cb+cr DIST_SSIM[0]))
       -> full_cost array; sort_full_cost_based_candidates (:1379-1393)
  -> svt_aom_product_full_mode_decision (mode_decision.c:3882-4112)  [P3-5]
       argmin over best_candidate_index_array (strict <), SSIM two-pass when
       tune_ssim > 0; copy winning block_mi, predmv, drl_ctx, tx types,
       quant_dc, eob, coeff bitmasks, total_rate/full_dist into BlkStruct;
       skip_mode |= !block_has_coeff; skip = !block_has_coeff
  -> update_stats / update_part_stats / CDF update (md_rate_estimation.c
     :823-1073) [P3-7, non-bypass_encdec cells]
```

Cost arithmetic (`rd_cost.h:33-38`): `RDCOST(RM, R, D) =
ROUND_POWER_OF_TWO(R * RM, AV1_PROB_COST_SHIFT) + (D << RDDIV_BITS)`, with
`RDDIV_BITS 7`, `AV1_PROB_COST_SHIFT 9`. `lambda` is `full_lambda_md[0]`
(8-bit) from `av1_lambda_assign_md` (`md_process.c:730-765`, ported l6
`av1LambdaAssignMd`) / the l15_rc rate-control chain: qindex -> q -> rdmult
-> `(rdmult * lambda_factor) >> 7`; P2-10c pinned the reference bit-depth
convention (8/10/12) and fixture lambda 33,847 at qindex 100. Rate control
(P4 work) selects the qindex; P3 consumes the same lambda.

The distortion/rate split that matters for the port: the full RD cost is
**not** a new distortion metric. Distortion = SSD (plus SSIM when
`tune_ssim > 0`), rate = mode bits (already computed at stage 0) + coeff bits
(new) + tx-size bits (new) + skip/skip-mode flags (new). The only new search
is the TX search around the transform, which P3 lands in two steps: P3-4's
single-DCT path first, then P3-6's tx-type/tx-partition search.

## 3. Ordered P3 slice plan

Each slice is additive (new module + compiled-SVT oracle rows appended to
`expected_rdo` with the prefix byte-identical + replay test + mutations +
full ctest); no existing `.obu`, raw, GATE line or P2 `expected_rdo` row moves
until the switch-over slice P3-10. The oracle world stays the `golden_rdo` G2
generator: reference bodies are mechanically extracted into `svt_rdo_gen.c`
via `extract_rdo.ps1`, minimal field shims live in `rdo_shims.h`, rows are
emitted by a new `main_rdo.c` section (Section 20+) and replayed by an
`l16_rdo` test. The generator is the compiler's SVT reference, not the port.

| slice | content | nb | oracle source (G2) | RED test | guards |
|---|---|---:|---|---|---|
| **P3-1** | rd_cost.c cost composition: `get_tx_size_context`, `cost_selected_tx_size`, `cost_tx_size_vartx`, `svt_aom_tx_size_bits`, `svt_aom_get_tx_size_bits`, `svt_aom_full_cost_pd0`, `svt_aom_full_cost` + TX_SIZES/MAX_TX_CATS/TXFM_PARTITION_CONTEXTS fix (5, 4, 21) + the `txsize_to_bsize` table fix | 278 + constants | **new golden tool `golden_p3rd`** (`extract_p3rd.ps1` -> `svt_p3rd_gen.c`, `p3rd_shims.h`, `main_p3rd.c`, `expected_p3rd.txt`): reference-correct TX domain (TX_SIZES 5 / MAX_TX_CATS 4 / TXFM_PARTITION_CONTEXTS 21) extracted verbatim; rows `fc_txsz` (20: bsize 8x8..128x128 x tx_mode SELECT/LARGEST x tx_size/tx_depth x skip x inter/intra x availability/neighbour-inter flags/base contexts/edges), `fc_txsz_wrap` (12: the candidate wrapper + neighbour-array copy + txfm context outputs), `fc_full` (21: block_has_coeff, skip decision both directions + tie, skip_mode_allowed both directions + tie, tx_mode SELECT/LARGEST, shut_fast_rate, blk_skip_decision, tune_ssim off/on, skip-adoption txDepth clear), `fc_full_pd0` (6); replay in `tests/test_p3_1_full_cost.cpp` + enumerated `txfmPartitionContext` range pin | compile C1083 (missing `rd_cost.h`) then replay RED | expected_rdo/GATE/p2search/all 21 .obu+10 raws byte-identical |
| **P3-2** | `calc_scr_to_recon_dist_per_quadrant` (product_coding_loop.c:7980-8033, 50 nb) over the landed `picops::spatialFullDistortion`; the per-quadrant SSD half of the full-RD cost (luma quadrants + chroma when `has_uv && uv_mode <= CHROMA_MODE_1 && quadrant_size > 4`) | 50 | **golden_p3rd Section 5 `rd_quad`** (12 rows over a fixed src/recon plane fixture: sq_size 4/8/16/32/64 + rect 8x16, has_uv 0/1, uv_mode 0/1/2, offset origins, luma 96x96 / chroma 48x48 strides; the verbatim function + `svt_spatial_full_distortion_kernel_c` extracts live in `svt_p3rd_gen.c`, `p3rd_shims.h` carries the windows); replay in `src/l6_pipeline/tests/test_p3_2_rd_dist.cpp` + quadrant-order and chroma-gate pins | compile C1083 (missing `rd_dist.h`) then replay RED | as P3-1 (expected_rdo/GATE/p2search/artifacts identical) |
| **P3-2b** | `svt_aom_txb_estimate_coeff_bits_pd0` + `svt_aom_txb_estimate_coeff_bits` wired through the ported `costCoeffsTxb`/`costSkipTxb`; G2 rows for the coefficient-cost chain (`svt_av1_cost_coeffs_txb` + loop helpers + `av1_cost_skip_txb` + `get_eob_cost` + `update_eob_context` + `transform_type_rate_estimation` + `txb_init_levels` + `get_nz_map_contexts` + scan/level tables) | 108 + extracted chain | new G2 Section 21 `txb` rows: 19-shape x tx-type x plane x eob grid on fixed LCG quantized coefficient buffers, with the default rate tables; replay reconstructs the same coefficient buffer/eob/contexts and calls `l16_rdo::txbEstimateCoeffBits` | compile/link RED then first-row `CHECK(bits == golden)` mismatch | as P3-1; expected_rdo append-only; the existing self-authored rate_est tests unchanged |
| **P3-3** | `svt_aom_coding_loop_context_generation` (19) + `product_coding_loop_init_fast_loop` (6) + the four mode-context getters `av1_get_skip_context` (7), `svt_aom_get_kf_y_mode_ctx` (17), `av1_get_skip_mode_context` (7), `svt_av1_get_intra_inter_context` (15) + `intra_mode_context` table (15); reuses P2-7a `collectNeighborsRefCounts`; context inputs for P3-1's `full_cost` (`skip_coeff_ctx`, `skip_mode_ctx`, `intra_inter_ctx`, kf-y contexts); tx-size bits were already P3-1 and the per-quadrant distortion P3-2 | 19 + 6 + 46 + 15 | P3RD `ctxgen` rows (intra/inter, neighbour modes/refs/skip flags, availability, gates; needs the mi-grid context helpers and `intra_mode_context` shimmed) | compile RED then first-row context mismatch | as P3-1 |
| **P3-4** | `full_loop_core` single-DCT path: `av1_perform_inverse_transform_recon*` (58 + 195), `perform_dct_dct_tx` (fixed DCT_DCT, max tx size), residual -> fwd txfm -> quantizeInvQuantize -> recon -> distortion -> full cost for one candidate over the tracked 2x2 grid; wire `FlCtx::fullLoopFn` to the port callable | 183 + 308 + 253 + helpers | G2 Section 22 `full_loop` rows: compiled-SVT `full_loop_core` on deterministic prediction/coeff fixtures; plus a hybrid row: candidate list + prediction from the l6 driver, transform/quant/recon/cost from compiled-SVT; replay test over the 2x2 grid | compile RED; then first mismatch on recon bytes / full_cost (expected 64x64 q100 fixture) | existing artifacts byte-identical (driver not switched); expected_rdo append-only; new rows only |
| **P3-5** | `svt_aom_product_full_mode_decision` (strict-< argmin, SSIM two-pass, signal-copy tail) + `generate_md_stage_0_cand` / `av1_drl_ctx` helpers; replaces `chooseBestInterCandidate` over fast costs with a full-cost chooser over the candidate list | 203 + helpers | G2 Section 23 `full_md` rows: compiled-SVT `product_full_mode_decision` over explicit candidate buffers (costs, SSIM costs, skip_mode, tile sharpness/unipred_bias, pd_pass) replaying the port chooser | compile RED; tie/order/skip-mode rows in the test | existing artifacts still byte-identical (chooser not yet fed full costs) |
| **P3-6** | TX search: `tx_type_search` 476, `perform_tx_partitioning` 133, `init_tx_cand_bf`/`update_tx_cand_bf`/`tx_*` neighbour arrays 330, `get_tx_type_group`/`av1_txt_rate_est`/`search_dct_dct_only` | 939 + 113 non_normative | G2 `tx_search` rows: compiled-SVT `tx_type_search` / `perform_tx_partitioning` on fixed predictions/residuals; port replay through the l3 transforms | compile RED; cost/recon/tx_type rows | as P3-4 |
| **P3-7** | config/stats: the three `svt_aom_sig_deriv_mode_decision_config_*` (1,130) or the P3-used subset; `svt_aom_update_stats` / `_part_stats` / `sum_intra_stats` / mv/inter/palette stats (449) for `bypass_encdec == 0` cells; remaining `md_config_process.c` (motion-field projection, cdef search/recon controls) | 1,130 + 449 + ~400 | G2 `mode_cfg` rows: three dispatches over the reference `md_process`/`scs` fixtures (l16 mode_config tests already port the setter conveyor; these are the top-level dispatches); CDF-update rows compare post-update CDF state | compile RED; dispatch rows; CDF state compare | as P3-1 |
| **P3-8** | CFL (`av1_cost_calc_cfl`, `md_cfl_rd_pick_alpha`, `compute_cfl_ac_components`, `cfl_prediction`) + independent/S3 uv-mode search | 572 + 423 | G2 `cfl` rows + `uv_search` rows (compiled-SVT on fixed luma/recon/CDF fixtures) | compile RED; alpha/cost/mode rows | additive; no artifact move |
| **P3-9** | pc_tree / partition search: `test_depth` 128, `test_split_partition` 79, `test_split_partition_pd0` 78, `svt_aom_pick_partition_pd0` 46, `svt_aom_init_sb_data` 44, `svt_aom_pick_partition` 42, `_lpd1` 16+91, `update_part_neighs`, `update_skip_nsq_*`, `pad_hbd_pictures` (P4) | 534 + ~250 | G2 `partition` rows: compiled-SVT `test_depth`/`pick_partition` over deterministic child-cost trees; replay the port search | compile RED; partition decision + cost rows | additive; no artifact move |
| **P3-10** | **switch-over + deliberate re-baseline**: l6 `decideInterBlock64`/`decideInterGrid2x2` run MDS1..MDS3 with the real `full_loop_core`/TX search and `product_full_mode_decision`-equivalent chooser; new artifacts; re-baseline `expected_rdo` P2 rows that the driver trace moves, `expected_p2search` if ME/GM inputs change (expected: unchanged), GATE if the golden walks move, and the affected `.obu` + recon raws + 21 decode gates; line-by-line GATE explanation | wiring + re-baseline | existing G2 rows replayed against the new driver; `dtrace9` full-RD decision rows; fresh decode gates under ffmpeg 8.0.1 + libaom | RED: new dtrace9 rows + decode gates on the new artifacts; then re-baseline diff is the expected change, explained | explicit re-baseline commit; all artifact hashes recorded; `expected_p2search` only if its rows move |

Ordering rules: cost primitives before the full-loop callers; tx-size bits and
coeff bits before `full_cost`; `full_cost` before the chooser; choose before
TX search; partition search after the single-block full loop is stable; the
switch-over last, after a full-RD decision trace for the 2x2 grid exists.

Execution note (P3-2, measured): `calc_scr_to_recon_dist_per_quadrant`
(50 nb) landed as `src/l6_pipeline/rd_dist.{h,cpp}` (namespace `pipeline`,
`QuadDistInput` carrier, `calcScrToReconDistPerQuadrant`) on top of the
already-ported `picops::spatialFullDistortion`; the oracle is golden_p3rd
Section 5 `rd_quad` (12 rows; expected_p3rd.txt now 71 rows / 10,701 B;
`svt_p3rd_gen.c` gained the verbatim `svt_spatial_full_distortion_kernel_c` +
`calc_scr_to_recon_dist_per_quadrant` extracts); replay test
`src/l6_pipeline/tests/test_p3_2_rd_dist.cpp` (2 cases / 106 assertions) plus
quadrant-order perturbation and chroma-gate pins; 10/10 mutations killed. The
16-bit kernel arm is a declared stub under the port's current 8-bit fold
(`SVT_EFFECTIVE_HBD_MD` is 0); that fold is a PORT choice, not a reference
pin: the reference non-RTC default has HIGH_BIT_DEPTH = 1 (`EbConfigMacros.h`)
and the 10/12-bit qtx tables + HBD bodies are live there. HBD/lossless stay
P4-9/P4-10 scope; P3-2b..P3-4 stay on the 8-bit path. The planned P3-2
coeff-bits slice is now P3-2b; P3-3 keeps context generation + init_fast_loop.

Execution note (P3-2b, measured): the coefficient-cost chain landed as two
new `rd_cost.{h,cpp}` wrappers (`l16_rdo::txbEstimateCoeffBitsPd0` =
`svt_aom_txb_estimate_coeff_bits_pd0`, rd_cost.c:1206-1231, 23 nb;
`l16_rdo::txbEstimateCoeffBits` = `svt_aom_txb_estimate_coeff_bits`,
rd_cost.c:1233-1328, 85 nb) over the landed `costCoeffsTxb`/`costSkipTxb`
chain; 179 non-blank port lines added in `rd_cost.{h,cpp}` + 20 in
`rate_est.{h,cpp}`. Oracle: golden_p3rd Sections 6-9 appended to
expected_p3rd.txt (71 -> 255 rows / 10,701 -> 21,819 B; prefix bytes
byte-identical; sha256
866689978ACF627B15567F102A35F6106438D5CB2C5FA8B36AB39AA1AF5D4844):
`txb` 95 rows (19 shapes x 5-point eob grid; txType/txSizeUv/mode/
filterIntraMode/reducedTxSet/subresStep/fastCoeffEstLevel/contexts/origins),
`txb_pd0` 76 rows (19 shapes x eob {0, 1, n/2, n}), `txb_comp` 5 rows
(component arms LUMA/CHROMA/CHROMA_CB/CHROMA_CR/ALL over qindex
0/40/61/100/130 = all four TOKEN_CDF_Q_CTXS buckets; unselected outputs
pinned at sentinel 0x5A5A5A5AA5A5A5A5), `txb_upd` 8 rows (allow_update_cdf
= 1; bits + FNV-1a 64 hash of the post-call token/ext-tx cdf state). The
rate tables are the DEFAULT ones: reference `svt_av1_default_coef_probs
(qindex)` + `default_intra/inter_ext_tx_cdf` -> `svt_aom_estimate_coefficients_rate`
+ `svt_aom_get_syntax_rate_from_cdf`; replay builds the port tables from l7
`entropy::initDefaultEcFrameContext` + the same port routines. `txb_pd0`
passes the literal `reduced_transform_set_flag = 0` as the reference
wrapper does (rd_cost.c:1222), independent of `frm_hdr.reduced_tx_set`;
the port mirrors that. Replay test
`src/l6_pipeline/tests/test_p3_2b_txb.cpp` (6 cases / 875 assertions; it
lives in l6 because only that target links l7_entropy + av1_rdo).
`extract_p3rd.ps1` grows `svt_p3rd_gen.c` from 816 to 3,348 lines / 35,453
to 220,257 B (rd_cost.c chain :84-474/:1206-1328; coefficients.c/h scan +
nz-map tables; encode_txb_ref_c.c nz contexts; cabac_context_model.c/h
default token tables + update_cdf; md_rate_estimation.c/h cost-symbol +
coefficient-rate; entropy_coding.h eob/tx-size helpers). Two latent defects
were found by the oracle and fixed:
1. `FcTokenCdfs`/`MdRateEstimationContext::coeffFacBits` were dimensioned
   with the G2 legacy `TX_SIZES = 4`; the reference domain is `TX_SIZES = 5`
   and TX_64X64/TX_32X64/TX_64X32 use txs_ctx 4. The port tables now use
   `L16_TX_SIZES` (5), `estimateCoefficientsRate` loops 5, and
   `pipeline.cpp`'s l7 token copy now carries the 5th table (the old memcpy
   truncated it). `TX_SIZES` stays 4 as the G2 replay tag so expected_rdo
   stays byte-identical.
2. `estimateCoefficientsRate` indexed `fc->coeffBrCdf[tx_size]` directly;
   the reference clamps `AOMMIN(tx_size, TX_32X32)` (md_rate_estimation.c
   :554). The unclamped read only surfaced with the 5th table (lps_cost
   differed for txs_ctx 4); the test oracle in test_rate_est.cpp was fixed
   the same way and its loop extended to 5 tables (l16 370 cases /
   7,076,629 assertions, +1,943).
RED: port API absent (test added to av1_l6_pipeline_tests; `kMaxTxSquare`/
`TxbEstimateCtx`/`txbEstimateCoeffBits` undeclared -> C2065/C4430/C2146);
then stub bodies zeroing the outputs -> first-row `CHECK(out.y ==
(std::uint64_t)r[22])` `0 == 12226`, `out.cb` `0 == 240`, `out.cr` `0 == 575`.
GREEN: P3-2b 6/6 / 875, l6 pipeline 394/394 / 556,011 (was 388/555,136;
+6 cases / +875), l16 370/370 / 7,076,629, full ctest 20/20 at 377.99 s.
16/16 mutations killed (pd0/full luma subres shift, pd0 reduced flag,
chroma origin, Cr plane, skip ctx, component arms, luma tx-type,
allow_update_cdf, full reduced flag, cb skip ctx, dcSign ctx, 4-table loop,
br-cdf clamp, one-eob gate). Guards: expected_p3rd diff 0; expected_rdo
665,380 B / 6,586 lines sha256
848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F unchanged;
GATE 920,805 B / 442 lines unchanged; expected_p2search 60,034/665
unchanged; 21 .obu + 10 raws untouched.

Execution note (P3-3, measured): the coding-loop context generation landed as
`l16_rdo::codingLoopContextGeneration` (`svt_aom_coding_loop_context_generation`,
rd_cost.c:1475-1494, 19 nb) + the four mode-context getters in
`inter_ctx.{h,cpp}` (`getSkipContext` = av1_get_skip_context :983-990, 7 nb;
`getKfYModeCtx` = svt_aom_get_kf_y_mode_ctx :1004-1021, 17 nb;
`getSkipModeContext` = av1_get_skip_mode_context :1097-1104, 7 nb;
`getIntraInterContext` = svt_av1_get_intra_inter_context :1126-1143, 15 nb)
+ the l16 twin of `intra_mode_context` (common_utils.c:134-148, 15 nb;
duplicated from l7 `entropy::intraModeContext`, l16 cannot link l7) and
`pipeline::productCodingLoopInitFastLoop` (product_coding_loop.c:958-964,
6 nb) in `coding_loop_helpers.{h,cpp}` (the parked note is retired). The
neighbour-ref-count path reuses the P2-7a `inter_ctx::collectNeighborsRefCounts`
(the oracle also extracted has_second_ref 6 nb and
svt_aom_collect_neighbors_ref_counts_new 22 nb). 164 non-blank port lines
added across the seven non-test files (inter_ctx.h/.cpp +78,
rd_cost.h/.cpp +68, coding_loop_helpers.h/.cpp +40, md_core.cpp -7 net).
`md_core.cpp` lost its file-local isInterSinglerefMode copy (the new
inter_ctx.h include makes l16_rdo::isInterSinglerefMode visible via ADL) and
calls the shared l16 helper; the two ranges are identical
(NEARESTMV..NEAREST_NEARESTMV = SINGLE_INTER_MODE_START..SINGLE_INTER_MODE_END
= 13..16).
Oracle: golden_p3rd Section 10 `ctxgen`, 24 rows appended to expected_p3rd.txt
(255 -> 279 rows / 21,819 -> 24,183 B; first 21,819 bytes byte-identical;
sha256 B0B16575774F61EB85A03AC1FC340C398F37E37B8CE2C7AA8C0C1DD686A21175).
6 scenario classes (I_SLICE full; I_SLICE approx=2/update=0; I_SLICE intrabc;
B_SLICE full; B_SLICE shut_fast_rate; B_SLICE approx=2/update=0) x 4
availability patterns (none/up/left/both), run through
product_coding_loop_init_fast_loop. The priors are visible in the outputs:
tx_depth 2/2, contexts 0x51..0x55, neighbors_ref_counts 0x50+i, so each gate
(shut_fast_rate, approx_inter_rate<2, update_skip_coeff_ctx, slice_type,
allow_intrabc, the availability flags, and the reference's pointer-null vs
availability split between skip contexts, collect and kf-Y) is pinned. For
the B_SLICE rows the neighbour inter/intra type is independent of
availability and compound refs sit on available edges (row 17 above 2+1,
row 18 left 6+1); I_SLICE intrabc sits on an available edge (row 9 above,
row 11 left), so collect counts ref_frame[0]=INTRA (0) and kf-Y takes the
intrabc arm. The first fixture draft had availability entangled with
inter/intra: B_SLICE inter neighbours were only ever unavailable, so
compound-ref counting was unexercised and mutation M17 (drop the above
second-ref count) survived; the fixture was reworked so all 21/21 mutations
die. Replay test `src/l6_pipeline/tests/test_p3_3_ctxgen.cpp` (2 cases / 401
assertions: 24-row replay + a gate-matrix coverage pin) plus row-count
updates in test_p3_1_full_cost.cpp and test_p3_2b_txb.cpp (10 tags, ctxgen
24).
RED: port API absent (`InterBlockMi` / `CodingLoopContextIn` /
`productCodingLoopInitFastLoop` undeclared -> C2182/C2065/C2143/C2447); then
stub body -> first-row `CHECK(st.context.intraLumaTopCtx == r[28])`
`81 == 0`, intraLumaLeftCtx `82 == 0`, isInterCtx `83 == 0`, skipModeCtx
`84 == 0`, skipCoeffCtx `85 == 0`. GREEN: P3-3 2/2 / 401; l6 pipeline
396/396 / 556,413 (was 394/556,011; +2 cases / +402); l16 370/370 /
7,076,630; full ctest 20/20 at 375.64 s.
21/21 mutations killed (tx_depth and block_mi tx_depth zeroing, kf-Y gate,
kf-Y arg order, shut_fast_rate gate, skipMode/isInter write gates, skipCoeff
ctx source, allow_intrabc/approx/slice collect gates, update=0 skipCoeff,
skip-vs-skipMode reads, both-intra 3 vs 2, one-edge factor 2 vs 1,
above/left second-ref counts, intra_mode_context[3], kf-Y left availability,
mi[-1] vs mi[-miStride] top read).
Guards: expected_p3rd diff 0; expected_rdo 665,380 B / 6,586 lines sha256
848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F unchanged;
GATE 920,805 B / 442 lines unchanged; expected_p2search 60,034/665
unchanged; 21 .obu + 10 raws untouched.
Observed transient, not reproduced: one standalone full l6 run logged
`svtPmeSadLoopKernel` `CHECK( best_cost == want_cost ) 4067 == 4066`; the case
passed in isolation 12/12 and in the next two full runs (standalone l6
396/396 and ctest 20/20). Not touched by P3-3; flagged as a possible
pre-existing order/uninitialized-data flake in that test.
Named: the `inter_rate_bridge` uniform placeholders for tx_size_cdf[3] /
txfm_partition_cdf[15..20] are NOT read by ctxgen (nor by full_cost); they
stay P3-7 (and P3-6's TX search does not read them either).

Execution state at the P3-2b/P3-3 stop (P3-4 NOT started, no WIP): the
remaining reference spans were measured for the next round:
`av1_perform_inverse_transform_recon_luma` product_coding_loop.c:695-752
(58 nb), `av1_perform_inverse_transform_recon` :754-953 (195 nb),
`perform_dct_dct_tx` :5520-5845 (308 nb), `full_loop_core` :6772-6962
(166 nb), plus the helpers it reaches: `svt_aom_full_loop_uv`
(full_loop.c:2033), `get_start_end_tx_depth` (:6635),
`perform_tx_partitioning` (:5222), `search_dct_dct_only` (:4475),
`opt_non_translation_motion_mode` (:6696), `product_prediction_fun_table`
and the CFL / chroma-detector arms. Already ported and reusable:
`pipeline::residualKernel` (coding_loop_helpers), `l16_rdo` cost/coeff/full-
cost/context primitives from P3-1/P3-2/P3-2b/P3-3, l3 fwd/inv transforms +
`transforms::invTransformRecon8bit`/`invTransformReconHb` (transform_hbd.h),
and `FlCtx` / `MdCandBf` carriers whose `fullLoopFn` is called at
md_core.cpp:273/:308/:418 (only the test_md_core recording stubs bind it
today). golden_p3rd has no `full_loop` tag yet. Planned split for the next
round: (a) extract `av1_perform_inverse_transform_recon(_luma)` +
`perform_dct_dct_tx` + `full_loop_core` into golden_p3rd with the prediction
function table supplied by a deterministic fixture callback and the TX
search / CFL / chroma-detector gates folded OFF (single-DCT path: start=end
tx_depth 0, TXS/TXT off, no CFL), emitting `full_loop` rows for a 64x64 q100
4:2:0 2x2-grid cell (prediction + coeff fixtures -> recon bytes, eob, coeff
bits, distortions, full_cost); (b) port the two recon functions and
`perform_dct_dct_tx` to l16_rdo/full_loop.* over the l3 transforms; (c) port
`full_loop_core` to l6_pipeline over the existing prediction adapters and
bind the real `FlCtx::fullLoopFn`; (d) RED compile, first recon/full_cost
mismatch, mutation sweep over the recon seams (eob==0, plane origins, subres
shift, block_has_coeff, full_cost inputs). The oracle is the expensive part:
`full_loop_core` references the prediction table and TX-partitioning/CFL
arms even when gated off, so the p3rd shims need stub definitions for those
paths (or a second, tighter extract) before the first row can run.

Execution note (P3-1, measured): the oracle landed as the separate
`golden_p3rd` tool rather than a G2 section because the P3-1 bodies need the
reference TX domain while G2's committed P2-6 rows pin the reduced 4/3/15
domain; a G2 section would have re-baselined `sr_ctx_txs`/`sr_ctx_txfmp`/
`sr_inter_txs`/`sr_inter_txfmp`/`cr_ctx_*` rows. New files:
`tools/golden_gen/{p3rd_shims.h,extract_p3rd.ps1,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`
(58 -> 59 rows after the skip-adoption txDepth row was added),
`src/l16_rdo/rd_cost.{h,cpp}`, `src/l16_rdo/tests/test_p3_1_full_cost.cpp`.
The two W25 TX-domain defects are fixed in `src/l16_rdo/rate_est.{h,cpp}` plus
the hardcoded 3/15 loops in `src/l6_pipeline/inter_rate_bridge.cpp`; the G2
replay fixture in `test_rdo_golden.cpp` keeps its legacy 3/15 fill/check span
so the committed expected_rdo prefix is byte-identical (measured 665,380 B /
6,586 lines after the change).

## 4. Integration with the l6 searched-grid driver and re-baseline

Current driver (P2): `runStage0` (`inter_decision.cpp:1874`) runs per-class
`mdStage0` + `fastLoopCore` with `interFastCostCb`, fills `fastCostByCand`,
and `chooseBestInterCandidate` picks the first minimum. `decideInterGrid2x2`
runs four leaves in Z-order with neighbour-derived contexts. `fullLoopFn` is
left null; `*full_cost` mirrors `*fast_cost`.

P3 integration points, in order:
1. `md_core.cpp` `fastLoopCore` keeps seeding `full_cost = fast_cost` until
   P3-4 wires `ctx->fullLoopFn`; `mdStage1/2/3` already dispatch to it.
2. P3-4/P3-5 add `runStageFull` after `runStage0` in the single-leaf and 2x2
   drivers: for each surviving candidate run the full-loop callable, then the
   full-cost chooser. Keep the P2 fast-cost path selectable behind an input
   flag (`fullRd` on the `InterDecisionInput` / cell config) so additive
   slices leave artifacts byte-identical and the switch-over commit flips the
   default.
3. The carried state already has what full RD needs per candidate:
   `MdCandBf` (cand pointer, `fast_luma_rate`, `fast_chroma_rate`,
   `luma_fast_dist`, `fast_cost`, `full_cost`, `full_dist`, `total_rate`,
   `quant_dc`, `eob`, coeff bitmasks), `FlCtx` (`full_lambda_md`,
   `md_rate_est_ctx`, `blk_ptr`/`av1xd`, `blk_geom`, txm context arrays,
   `above_txfm_context`, `md_levels_buf`, `md_coeff_contexts`,
   `mds_subres_step`, `recon`/`quant` on `MdCandBf`). New fields added only
   where the full loop writes them (`full_cost_ssim`, `cnt_nz_coeff`,
   `block_has_coeff` already there).
4. Prediction/recon origin: P2-10b's border-extended reference contract and
   the frame-base origin stay in force; the full-loop recon writes the same
   recon planes the emitter already reads.

Re-baseline plan (P3-10 only; measured at that commit, not now):
- `expected_rdo.txt` (665,380 B / 6,586 lines at e75d75b): additive P3
  sections append only. At switch-over, any P2 row that embeds driver output
  changes. Hybrid rows that echo the port driver's candidate list,
  `lumaFastDist` or chosen index are `dtrace`..`dtrace8` (all emitted by
  `main_rdo.c` Section 14, lines 1641-2802; 30 rows total) plus the hybrid
  `cmp` rows 16/17 (Section 15/17) and the `pi_seg` rows (Section 18, pure
  compiled-SVT except the fixture). Expect any row that echoes driver
  candidate lists/luma distortions/chosen index to move when the driver
  becomes full-RD, and expect the pure-SVT rows (Sections 1-13, 16 and the
  pure-SVT dtrace cases) to stay byte-identical. The commit must enumerate
  each changed row family and state whether the change is driver-input
  (candidate list/ME) or driver-criterion (fast cost -> full cost).
- `expected_p2search.txt` (60,034 B / 665 rows): ME/GM inputs only; expected
  unchanged unless a full-RD decision changes the ME handoff fixture.
- main GATE (`expected_primitives.txt`, 920,805 B / 442 lines): unchanged by
  library-only slices; moves only if `main_primitives.c`'s golden walks are
  changed to drive full-RD paths. Any GATE change is append-only with the
  diff explained line by line.
- 21 `.obu` + 10 recon raws: unchanged by additive slices. At switch-over the
  searched-decision artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) and their
  raw recon files are regenerated from the new decisions; the 9 keyframes
  and the forced-inter streams should stay byte-identical (no search) unless
  the full-RD keyframe path (P4) is also switched. Every changed artifact
  records its new size/sha256, and all 21 decode gates re-run under ffmpeg
  8.0.1-full_build + libaom with content-1:1 vs the committed recon.
- `verify_decode4.ps1` (if a gate is added/changed) and the decode-gate
  transcript are part of the switch-over commit; `git diff --stat` and the
  artifact hashes are recorded.

## 5. What stays P4 / P5

P4 (keyframe completeness, multi-frame, stream surface): parameterized SPS /
frame header (dims, qindex, lossless, multi-tile, segmentation, delta-q,
QMatrix, superres, film grain, 10/12-bit), multi-SB / rectangular / NSQ
walks, reference frame management and refresh flags, multi-frame GOP
structure, IVF/OBU stream, CLI y4m -> .obu/.ivf, C ABI, settings matrix. In
A4 terms: PD0 / light_pd1 two-pass paths (`md_encode_block_pd0`,
`_light_pd1`, `full_loop_core_pd0`, `full_loop_core_light_pd1`,
`perform_tx_pd0`, `perform_dct_dct_tx_light_pd1`, `lpd1_*`), `intra_bc_search`,
`non_normative_txs`, `pad_hbd_pictures`, `md_process.c` context ctor/dctor
shell, hbd twins, `pass2_strategy.c`, and the rate-control pass structure
(LAP / two-pass; the qindex/lambda arithmetic in l15_rc is already ported).
The A5 emission-driver gap (1,544 nb: `write_modes_b` subtree, intrabc,
palette, restoration/CDEF symbols, vartx, delta-q, CDF reset counters, level
derivation) is ported when the corresponding P4 cell needs it.
P5 (in-loop filters): deblocking, CDEF, loop restoration and film grain in the
encode loop with filter search and header enable bits; uses the A5 filter
symbol drivers (restoration writers 133, `write_cdef` 27) plus the A4
`update_cdef_filters_on_ref_info` / `me_based_cdef_skip` / `set_cdef_*`
surfaces, and every filter cell gets a real-decoder content gate.

## 6. Risks and named deviations

- **Oracle extraction cost is the main schedule risk.** The coefficient cost
  chain (P3-2b) and full-loop/tx-search bodies pull large static tables and
  CDF state into the G2 world; each extraction is a mechanical `extract_rdo.ps1`
  append plus minimal shims, but the shim surfaces (`ModeDecisionContext`,
  `MacroBlockD`, `BlkStruct`, `ModeDecisionCandidateBuffer`, `NeighborArrayUnit`)
  grow. Every shim field is verbatim from its cited header; no arithmetic is
  hand-written in a shim.
- **TX_SIZES fix changes struct sizes in rate_est and rdo_shims.** `MAX_TX_CATS`
  3->4 and `TXFM_PARTITION_CONTEXTS` 15->21 shift `MdRateEstimationContext`
  and `FcSyntaxCdfs` field offsets. The existing P2 oracle rows and tests read
  fields by name and are expected to stay byte-identical; the P3-1 commit
  re-runs the full ctest and the G2 regen to prove the prefix.
- **The 2x2 grid has four leaves with neighbour-derived contexts.** Full-RD
  recon per candidate must not disturb the neighbour state that the next leaf
  reads; the P3-4 design keeps per-candidate recon in the candidate buffer and
  only commits the winning block's recon/neighbour update, matching
  `full_loop_core`/`md_stage_3` order.
- **P2 `lumaFastDist` is the VF variance << 4**, not a real prediction SSE.
  `full_loop_core` computes real distortion from source vs recon; the P2
  hybrid `dtrace` rows that echo `lumaFastDist` are not full-RD inputs. The
  full-RD trace rows (`dtrace9+`) echo the real per-plane distortions and
  coeff bits instead.
- **No performance claim.** Full RD is slower than the fast-cost policy by
  construction; any later performance change needs a paired `av1_bench`
  before/after.
- **No premature re-baseline.** Until P3-10, the guards are: 21 `.obu` + 10
  raws byte-identical, `expected_p2search` 60,034 B / 665 rows, main GATE
  920,805 B / 442 lines diff 0, and `expected_rdo` append-only with the
  e75d75b prefix byte-identical.

## 7. Execution notes

### P3-4: full_loop_core single-DCT path (2026-12-17)

**Landed.** `av1_perform_inverse_transform_recon_luma` (product_coding_loop.c:
695-752), `av1_perform_inverse_transform_recon` (:754-953), `perform_dct_dct_tx`
(:5520-5845), `full_loop_core` (:6772-6962), `svt_aom_full_loop_uv`
(full_loop.c:2033-2497), `get_start_end_tx_depth` (:6635-6665, txs-off fold),
`skip_chroma_rate_est`, `get_effective_ac_bias` and the supported leaf helpers
(tx_org builder, residual kernels, picture copies, 32-bit full distortion, max
eob/uv txsize) live in `src/l6_pipeline/md_core.cpp` as `pipeline::mdc::`
functions. `FlCtx`/`MdCand`/`MdCandBf` gained the consumed full-loop window
(`md_core.h`); P3-4 drops the duplicate `kComponent*` definitions from
`rd_cost.h` and includes `l16_rdo/full_loop.h` instead (the constants already
lived at `src/l16_rdo/full_loop.h:85-90` since ea1300b; no move, no duplicate
definitions).
`mdStage1`/`mdStage2`/
`mdStage3` call `(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)`; the
drivers never set `fullLoopFn`, so the P2 forced/search driver decision path is
unchanged and all 21 `.obu` + 10 raws stay byte-identical (switch-over is
P3-10). Real leaves are bound by `bindRealFullLoopLeaves(ctx, &quantCarrier)`:
`transforms::estimateTransformN2`, `l16_rdo::quantizeInvQuantize` through a
`QuantInvQuantCarrier`, and `mdc::invTransformReconWrapper`. Fixture leaves can
be injected through `FlCtx::fullLoopLeaves` (`estimateTransformFn`,
`quantizeInvQuantizeFn`, `invTransformReconFn`).

**Oracle (narrowed, named).** `golden_p3rd` Section 11 emits 30 rows:
`fl_recon_luma` x5 (2x2 32x32 depth 1 masks 0x0F/0x05; 64x64 depth 2 intra and
inter 0xA5A5; 64x64 depth 0), `fl_recon` x5 (luma+chroma, has_uv 0/1, uv_mode
0/1), `fl_tx` x6 (inter/intra, 4 leaves, tx-skip, spatial-SSE and TX-domain
distortion), `fl_loop` x14 (2x2 inter grid, 2x2 intra grid, MDS1-style
luma-only TX-domain row, skip/skip_mode arms). Digests are FNV-1a 64 over the
block planes; buffers are 0x5A-sentineled so untouched bytes are pinned. The
oracle is **not** a compiled-SVT `full_loop_core` transcript: the reference
body pulls ~15 function bodies and the transform/quantizer/inverse-transform
chains (`svt_aom_estimate_transform`, `svt_aom_quantize_inv_quantize`,
`svt_aom_inv_transform_recon_wrapper`) whose oracles belong to the transform
campaign. The three leaves are exact fixture formulas in both `main_p3rd.c`
and the replay: estimate `coeff = residual * 8`; quantize `q = 93 (DC) / 112
(AC)` = `dc/ac_qlookup_QTX[100]`, `quant = trunc(coeff/q)`,
`recon_coeff = quant*q`, eob = last nonzero scan index + 1; inverse recon
`rec = clip(pred + recon_coeff/8)`. Everything else is reference code verbatim;
the TXS/TXT/CFL/chroma-detector/WM-refinement arms, the `ac_bias`/SSIM
distortion arms, `update_skip_ctx_dc_sign_ctx` and `bypass_encdec` are gated
off by shims that assert if reached (named P3-6/P3-7/P3-8). The replay then
closes the gap with two real-leaf tests: a nonzero 32x32 inter leaf composed
independently from the landed `estimateTransformN2` + `quantizeInvQuantize`
(reference q100 quant rows built from `dcQuantQtx`/`acQuantQtx` + the
reference `invert_quant` formula) + `invTransformReconWrapper` pins
eob/quant/recon bytes, `full_dist == (SSD_Y+SSD_U+SSD_V) << 4` and
`full_cost == RDCOST(33847, total_rate, full_dist)`; and the oracle's
zero-residual skip-mode row (all-zero residual collapses the real leaves to
the fixture leaves) reproduces `full_cost 1190 / total_rate 18 / full_dist 0 /
skip_mode 1` and the three recon digests. `mdStage3` with `fullLoopFn ==
nullptr` is pinned equal to a direct `fullLoopCore` call.

**Bug caught by the oracle.** `FlCtx::blk_y_has_coeff` was `uint8_t`; the
reference `BlkStruct.y_has_coeff` is `uint16_t` (coding_unit.h) and 64x64
tx-depth 2 has 16 TUs (`(1 << txb_itr)` for 8..15). The 64x64 depth-2 rows
forced the width fix; the replay's 0xA5A5 mask would otherwise silently treat
TX 8..15 as has-coeff=0. Also caught before commit: the replay first built
all TU origins as (0,0) because neither the oracle `main()` nor the replay
called the init-time `svt_aom_build_tx_org()` / `pipeline::buildTxOrg()`; the
mutation `recon is_inter=false` survived until the table was built, after
which it is killed by the 64x64 depth-2 inter digest (quad vs raster order).

**RED.** First build of `test_p3_4_full_loop.cpp` against the pre-port tree
failed to compile/run: `C2039 'bindRealFullLoopLeaves': is not a member of
'pipeline::mdc'` (old stub called the 1-arg signature), `C3861
'fullLoopCore': identifier not found`, `C2039 'fullLoopCore': is not a member
of 'pipeline::mdc'` (test called `fullLoopCore` unqualified); after the port
was in place the replay failed 3 of 8 cases / 28 of 401 assertions on the
first run (missing `coeffRateEstLvl = 1` in the replay fixture: oracle
1439241 == port 444428 on `fl_loop` total_rate; chroma residual stride bug
in the test's independent composition: `eob_u 84 == 85`, `eob_v 113 == 73`,
`full_dist 6342944 == 12188320`), all fixed in the test fixture.

**Mutations (11/11 killed, `-tc=*P3-4*`, 401 assertions).** M1 recon_luma rec
offset +1 -> 5 failed (digest); M2 recon `is_inter=false` -> 1 failed
(64x64 depth-2 digest); M3 perform tx-skip branch negated -> 3 cases / 111
failed; M4 `fullLoopCore` inter residual negated -> 3 cases / 57 failed; M5
chroma gate off -> 3 cases / 105 failed; M6 `v_has_coeff` inverted -> 2 cases
/ 11 failed; M7 `full_lambda + 1` -> 2 cases / 13 failed; M8 `tx_type =
DCT_ADST` -> 3 cases / 52 failed; M9 spatial shift 4 -> 3 -> 3 cases / 31
failed; M10 `skipModeCtx = 0` -> 2 cases / 4 failed; M11 `skipCoeffCtx =
(ctx+1)%3` -> 1 case / 24 failed.

**Guards measured at commit time.** GATE 920,805 B / 442 lines diff 0;
`expected_rdo` 665,380 B / 6,586 lines diff 0; `expected_p2search` 60,034 B /
665 rows diff 0; `expected_p3rd` 24,183 -> 27,418 B / 279 -> 309 rows, first
279 rows byte-identical, 30 appended; 21 `.obu` + 10 raws clean; full ctest
20/20 (time in the commit message). The shared oracle row-count cases in
`test_p3_1_full_cost.cpp` (l16) and `test_p3_2b_txb.cpp` (l6) asserted
`byTag.size() == 10`; both are updated to 14 with the four new tags (the
append-only contract makes that assertion the append detector). Generator
growth measured in P3-4: `svt_p3rd_gen.c` +1,688 lines / +90,223 B
(3,738 -> 5,426 lines / 236,535 -> 326,758 B).

**Deviations / open items.** (1) The 2x2 grid of 32x32 leaves fills the 64x64
fixture exactly, so the `aligned_width/height` distortion cropping fold is
ported but not exercised by these rows (cropping is a no-op here); the
`min(tx_width, aligned - (blk_org+tx_org))` expressions remain unexercised
and are flagged for a wider-frame P3-9/P4 fixture. (2) The fixture leaf
formulas are not the real transform/quantizer math; the real-leaf bridge
covers the orchestration on one nonzero 32x32 leaf + chroma and the
zero-residual row; 64x64 depth-2 real-leaf recon remains oracle-only through
the fixture leaves (real leaf path pinned by l3/l16 oracles). (3) The
`bypass_encdec` recon-pointer branch is ported but gated off (assert) and
untested. (4) `get_start_end_tx_depth` txs-enabled arms are gated off (P3-6);
its `txShortcutBypassTxTh` shortcut is ported but no row sets the threshold
nonzero (P3-6/P3-7). (5) `svt_aom_full_loop_uv` chroma detector /
`chroma_complexity_check_pred` and CFL arms are gated off (P3-8).

### P3-5: product_full_mode_decision + full_md oracle (2026-12-17)

**Landed.** `src/l6_pipeline/full_mode_decision.{h,cpp}` ports
`svt_aom_product_full_mode_decision` (mode_decision.c:3882-4132) as
`pipeline::productFullModeDecision(ctx, bufferPtrArray, candidateTotalCount,
bestCandidateIndexArray, env, FullMdBlk* out)`; `FullMdBlk` carries the
`cl::ClBlk` carrier (block_mi, predmv, wm, drl fields, inter_mode_ctx, palette
sizes, has_coeff/cnt_nz, tx_type/eob/quant_dc, total_rate) plus the two
BlkStruct fields ClBlk leaves on the cost side (`cost`, `full_dist`).
`FullMdEnv` threads the context/pcs/scs window (`stage3TotalCount`,
`fullSbLambdaMd[2]`, `mdPaletteLevel`, `sharpnessUnipredBias`, `isNoiseLevel`,
`picture_qp`, `interpolationFilter`, `refMvStack[29]`, `refMvCount[29]`,
`interModeCtx[29]`). `MdCand` gains `drl_index` and `wm_params[2]`
(`MdcWmParams` = the WarpedMotionParams fields product_full copies for
WARPED_CAUSAL / GLOBALMV / GLOBAL_GLOBALMV). The helpers the brief names are
the already-landed P2 twins: `l16_rdo::generateMdStage0Cand`
(md_inject.cpp:1549, pinned by test_md_inject.cpp:4091) and
`l16_rdo::av1DrlCtx` (md_slices2.cpp:428); P3-5 adds the compiled-SVT
`full_md_drl` rows for `av1_drl_ctx` (including the REF_CAT_LEVEL 640
boundary) and pins `av1_drl_ctx` through the winner's
drl_ctx/drl_ctx_near commit. Selection: strict-`<` first-min over `full_cost`
with `unipred_bias && is_noise_level && is_inter_singleref_mode` scaling
`(cost * uni_psy_bias[picture_qp]) / 100` (the landed mdc::uniPsyBias table);
cost written when `!(pd_pass == PD_PASS_1 && fixed_partition)` via `RDCOST`;
skip_mode adoption `skip_mode |= !block_has_coeff` with the candidate-buffer
y/u/v clear; `skip = !block_has_coeff`; TX/eob/quant_dc/transform-type copies.
The reference stores `transform_type` on the candidate; P3-4 carries it on
`MdCandBf`, so P3-5 reads `candBf->transform_type*` (documented).

**Oracle (Section 12, 31 rows).** `full_md_drl` x12: four 4-entry weight
stacks `{700,700,500,100}`, `{500,500,700,100}`, `{640,640,639,640}`,
`{640,639,640,639}` x refIdx 0..2 (the last two pin the `>= REF_CAT_LEVEL` /
`< REF_CAT_LEVEL` comparisons exactly at 640). `full_md` x19: each row
carries its own 78 input columns and 66 output columns (the column order is
in main_p3rd.c `emit_full_md` and mirrored in test_p3_5_full_md.cpp), so the
replay builds the fixture from the row and compares every output:
- 0: 3-candidate strict-< sort (costs 5000/3000/7000; measured winner idx1 is
  NEWMV mode 16 at cost 3000, idx0 is NEARMV mode 14 at cost 5000), pd_pass
  0, non-zero tx/eob/quant_dc/drl_index/has_coeff signals;
- 1: NEWMV winner pd_pass 1, stack {700,700,500,100}, count 4 -> drl_ctx 0/1
  (both weight-threshold outcomes), inter_mode_ctx 77;
- 2: NEARMV winner pd_pass 1 -> drl_ctx_near[0]=1, drl_ctx_near[1]=2 (the
  near-mode stack offset from idx 1);
- 3: NEWMV pd_pass 1 with ref_mv_count 2 -> drl_ctx[0]=0, drl_ctx[1]=-1 (the
  count gate);
- 4: NEWMV pd_pass 1 stack {500,500,700,0} -> drl_ctx 2/0;
- 5: GLOBALMV winner pd_pass 0 -> both wm param lists copied;
- 6: NEARESTMV motion_mode WARPED_CAUSAL pd_pass 0 -> wm copied; non-zero
  interp_filters/angle_delta/filter_intra/tx_depth/is_interintra/use_wedge/
  wedge_index/wedge_sign/comp_group/interinter_type/mask_type projection;
- 7: INTRA DC_PRED winner, skip_mode_allowed 1, has_coeff 0 -> measured skip
  1, skip_mode 0, block_has_coeff 0, bf y/u/v 0/0/0: the non-intrabc INTRA
  arm clears cand->skip_mode_allowed, so the skip_mode gate does not fire
  (the skip_mode 1 + bf y/u/v 1/1/1 -> 0/0/0 adoption is INTER case 10);
- 8: INTRA DC_PRED winner, skip_mode_allowed 1, has_coeff 1 -> skip_mode 0,
  skip 0, tx/eob/quant_dc/has_coeff present;
- 9: INTRA palette_info non-null, palette_level 0 -> palette sizes 0 (the
  allow_palette-gated no-copy arm);
- 10: INTER skip_mode_allowed 1, has_coeff 0, y/u/v_has 1 -> skip_mode 1,
  block_has_coeff 0 and bf y/u/v_has cleared, skip 1;
- 11: INTER skip_mode_allowed 1, has_coeff 1 -> skip_mode stays 0, skip 0;
- 12: unipred bias on (noise 1, qp 20 -> 95): NEARESTMV 1000 -> 950 beats
  DC_PRED 960 -> idx0, cost 950;
- 13: same inputs with is_noise_level 0 -> no scaling: 1000 vs 960 -> idx1;
- 14: bias on at qp 48 (uni_psy_bias 100) -> 1000 vs 960 -> idx1;
- 15: tie 4000/4000 -> first-min strict-< picks idx0;
- 16: single candidate (stage3_total 1) -> selection loop skipped, idx0;
- 17: fixed_partition 1 + pd_pass 1 -> cost/full_dist not written (0),
  total_rate/drl/inter_mode_ctx written;
- 18: compound NEW_NEWMV winner (LAST+BWDREF, AVERAGE, comp_group_idx 0 /
  compound_idx 1) pd_pass 0 -> has_second_ref copies predmv[1]; the compound
  average assert holds and av1_ref_frame_type is not read at pd_pass 0.

**RED.** No separate RED run: the port and oracle were written together and
the replay passed on its first complete build (2 cases / 1325 assertions).
The intermediate build failures were port compile errors (shadowed
`pipeline::l16_rdo` from a forward declaration placed inside `namespace
pipeline`: `C2039 isInterSinglerefMode is not a member of pipeline::l16_rdo`;
`C2039 cost/full_dist is not a member of cl::ClBlk`; `C2039 drl_index is not a
member of MdCand`). Per the first-build-pass rule, the slice is proven
discriminating by the mutation sweep below (24/24 killed).

**Mutations (24/24 killed, `-tc=*P3-5*`, 2 cases / 1325 assertions).** M1 tie
`<` -> `<=` (6 failed); M2 `lowestCost` init 0 (20); M3 unipred bias
neutralized (7); M4 isNoiseLevel gate dropped (7); M5 stage3TotalCount gate
>100 (20); M6 fixed_partition cost gate removed (2); M7 fullSbLambdaMd[0]+1
(3); M8 drl ref_mv_count `>` -> `>=` (1); M9 drl_near loop idx<3 -> idx<2 (1);
M10 have_nearmv gate always true (7); M11 NEWMV drl_ctx gate off (3); M12
inter_mode_ctx zeroed (5); M13 wm copy GLOBALMV arm dropped (14); M14 wm copy
crosses lists (14); M15 second-ref predmv dropped (1); M16 predmv[0] from
pred1 (7); M17 intra skip_mode_allowed clear removed (5); M18 skip_mode bf_y
clear removed (4); M19 skip = !block_has_coeff -> 0 (4); M20 tx_type_uv from
tx_type[0] (4); M21 interp_filters zeroed (1); M22 skip_mode |= inverted (12);
M23 `av1DrlCtx` `>=` -> `>` (3); M24 `av1DrlCtx` `<` -> `<=` (2).

**Guards measured.** GATE 920,805 B / 442 lines diff 0; `expected_rdo`
665,380 B / 6,586 lines diff 0; `expected_p2search` 60,034 B / 665 rows diff 0;
`expected_p3rd` 27,418 -> 34,388 B / 309 -> 340 rows (first 309 rows
byte-identical, 31 appended) sha256
880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F; 21 `.obu` +
10 raws clean; full ctest 20/20 (time in the commit message). Shared
row-count cases updated `byTag.size()` 14 -> 16 (the two new tags).
Generator growth measured in P3-5: `svt_p3rd_gen.c` +282 lines / +14,321 B
(5,426 -> 5,708 lines / 326,758 -> 341,079 B).

**Corrections (docs-p3c provenance pass, measured; oracle row bytes and
expected_p3rd unchanged).** (a) full_md case 0's measured winner is idx1 NEWMV
(mode 16, cost 3000); idx0 is NEARMV (mode 14, cost 5000) - the earlier
"NEARMV ... wins" wording was wrong (the P3-5 commit message is immutable;
corrected in the case-0 bullet above and the `main_p3rd.c` comment). (b)
full_md case 7 (INTRA, skip_mode_allowed 1, has_coeff 0) measures skip 1,
skip_mode 0, block_has_coeff 0, bf y/u/v 0/0/0 - the non-intrabc INTRA arm
clears `cand->skip_mode_allowed`, so the skip_mode gate does not fire; the
"skip_mode 1, bf y/u/v 1/1/1 -> 0/0/0" behaviour is INTER case 10 (the P3-5
commit message's "skip_mode1, bf y/u/v cleared" for case 7 was wrong).
(c) The table holds 19 full_md cases (case 0..18), not 18; the
`main_p3rd.c` "18 cases" comments are corrected.

**Deviations / open items.** (1) The SSIM two-pass selector
(`tune_ssim_level > 0`) is gated (assert); only the SSD->RD fallback arm is
ported. (2) The palette `pmi`/`color_idx_map` copy is gated (assert when
palette_info non-null AND allow_palette true; P4 palette landscape); the
palette_info non-null + palette_level 0 row pins the no-copy branch only. (3)
`bypass_encdec && pd_pass == 1` coeff_tmp copy is gated (P4). (4) A compound
winner at pd_pass == 1 is gated: `av1_ref_frame_type` is a single-ref shim
(rf[1] <= INTRA_FRAME -> rf[0]); the compound row runs at pd_pass 0 where the
reference does not read it. (5) `generate_md_stage_0_cand` was already landed
in P2 and is not re-oracled here; its P2 tests stand. (6) Only 32x32 rows are
oracled; `svt_av1_allow_palette`'s bsize range and 64x64 palette rows are
unexercised. (7) `is_interintra_used/wedge` fields are projection-only here
(the II prediction/rate chain is P2-15b/P3-7). (8) `interp_filters` is asserted
only through the SWITCHABLE+skip_mode IMPLIES gate (rows use EIGHTAP_REGULAR).

### P3-6 TX search: state and plan (not started)

State at this commit: the TX-search arms are ported only as far as the
single-DCT fold. `getStartEndTxDepth` (md_core.cpp) returns 0/0 for
`txsEnabled == 0`, folds `cand->tx_depth` when `txsEnabled != 0` and
`mds_do_txs == false`, and asserts on the TXS-enabled arm (`P3-6 named gate:
TXS-enabled full loop is P3-6`); `performDctDctTx` runs the single-TU
`tx_depth == 0` arm with `tx_org (0,0)` only; `search_dct_dct_only` is a
shim returning true (TXT off); `perform_tx_partitioning` (product_coding_loop.c
:5300-:5522) is a gated shim assert; `tx_shortcut_bypass_tx_th` and
`use_tx_shortcuts_mds3` gates are ported but no row sets them nonzero;
`mds_do_txs`/`mds_do_txt` are folded false. Plan for P3-6: (a) port
`perform_tx_partitioning` + `search_dct_dct_only` + the txs-enabled
`get_start_end_tx_depth` arms + the `tx_shortcut_ctrls` shortcuts (real
`svt_aom_estimate_transform`/quant/inv leaves already bound through
`FlCtx::fullLoopLeaves`/`bindRealFullLoopLeaves`); (b) extract the TXS/TXT
oracle bodies into `golden_p3rd` Section 13 (`full_tx` rows: 32x32 2x2-grid
leaves at tx_depth 0..2, TXS on/off, mds_do_txt on/off, tx-shortcut
thresholds, the recursive `perform_dct_dct_tx` loop with per-TU origins and
the tx-size-bits/cost_selected_tx_size calls already landed in P3-1); (c)
replay + mutations; no driver switch-over (P3-10). Estimated ~600-900 nb; the
main risk is the `perform_tx_partitioning` call graph (tx_depth loop +
`cost_selected_tx_size` + `svt_aom_tx_size_bits`) pulling more
`ModeDecisionContext` state (txb skip/dc-sign contexts are already threaded
through P3-4).

### P3-6 TX search: executed (2026-12-17)

**Landed.** `md_core.{h,cpp}` now carry the DCT-only TX search:
`getEndTxDepth` (product_coding_loop.c:4059-4071), `searchDctDctOnly`
(:4475-4503), all arms of `getStartEndTxDepth` (:6635-6674; the P3-4 TXS gate
is gone), `initTxCandBf` (:5039-5146), `updateTxCandBf` (:5148-5220), the
DCT-only arm of `txTypeSearchDctOnly` (:4534-5037, one DCT_DCT candidate)
and `performTxPartitioning` (:5222-5371: tx_depth loop, depth-1/2 candidate
buffer hand-off, prev-depth coeff exit threshold, per-TU coefficient bits +
distortion, tx-size-bits RD cost, quadrant-threshold early exit, best-depth
write-back). `fullLoopCore` now dispatches exactly like the reference:
`sq_size <= 64 && start == 0 && end == 0 && searchDctDctOnly(...)` runs
`performDctDctTx`, otherwise `performTxPartitioning`; the shared
`flFullCostCtx` projection feeds both `fullCost` and the tx-size-bits calls
(above/left txfm-context pointers from `txfmContextArray` via
`naTopPtr`/`naLeftPtr`). New `FlCtx` fields: `txsPrevDepthCoeffExitTh`,
`txsIntra/InterClassMaxDepthSq/Nsq`, `txsQuadrantThSf`,
`cand_bf_tx_depth_1/2`, `tx_depth`, `txb_itr`, `txb_1d_offset`.

**Oracle.** `golden_p3rd` Section 13 = 68 appended rows: `tx_dct_only` 22
(bsize 8x8..64x64 x inter/intra-class x reduced set x mds_do_txt x mdStage x
use_tx_shortcuts_mds3 x bypass/perform_mds1 x block_has_coeff x
luma_fast_dist gate), `tx_start_end` 19 (every get_start_end_tx_depth arm:
TXS off, cand fold, in-picture x/y bounds, intra/inter class sq+nsq, 8x8/4x4
mimic_only_tx_4x4, bypass below/at threshold, mdStage 2, 128x128), and
`full_tx` 27 (30 inputs + 37 outputs: eobs, fullCost/totalRate/fullDist,
skip/coeff flags, tx_depth, tx type Y/UV, quant_dc_y0, recon/quant/recon-coeff
digests, above/left txfm contexts). Rows cover 32x32 2x2 leaves (leaf 0..3),
64x64 (leaf 0/2/3), tx depth 0..2, TX_MODE_LARGEST/SELECT, TXS on,
mds_do_txt on/off, inter class max sq/nsq 0..2, prev_depth_exit 255,
quadrant_th 10 and 1, bypass 10 hit/miss/off, apply_pf_on_coeffs,
use_tx_shortcuts_mds3, mimic 8x8, spatial SSE vs TX-domain distortion,
coeff_rate_est_lvl 0/1, srcMode 0/1/3, skip ctx 0/1, blk_skip_decision 0/1,
skip_mode_allowed 1. `expected_p3rd.txt`: 340 rows / 34,388 B -> 408 rows /
44,492 B, first 34,388 B byte-identical, sha256
C6722D8A3782A55108213F83568AC05412E2284EB098957E457FE42F16AFCC70.

**RED -> GREEN.** RED: `cmake --build build --config Release --target
av1_l6_pipeline_tests` failed at link with LNK2019 unresolved external symbol
`pipeline::mdc::searchDctDctOnly` (and LNK1120: 1 unresolved externals) from
test_p3_6_full_tx.obj, while tx_dct_only/tx_start_end resolved through the
existing shims. GREEN: P3-6 3/3 cases / 1,062 assertions (tx_dct_only 23,
tx_start_end 39, full_tx 1000); P3-4 filtered 8/8 / 417 assertions
(`getStartEndTxDepth` arms test rewritten to pin the P3-6 behaviour).
10/10 mutations killed: getEndTxDepth 8x8 -> 2 (tx_start_end end); in-bounds
check removed (2 cases / 3); inter sq/nsq class max swapped (2 / 8); prev-depth
`<` -> `>` (24 rows); spatial per-TU `<< 4` applied to the accumulator
(17,19); RIGHT_SIGNED_SHIFT -> plain `>>` (18); updateTxCandBf eob zeroed
(12 rows); quadrant `>` -> `<` (26); lvl-0 coeff-bits base 3000 -> 4000
(15,20); mimic sq_size 8 -> 16.

**Deviations / gates / flagged defects.**
(1) Intra TXS and multi-type TXT are named P3-6b gates (assert): rows reach
the DCT-only TXS/TXT arms only; intra TXS (`!is_inter` TU loop prediction,
`tx_initialize_neighbor_arrays`) and `tx_update_neighbor_arrays` /
`update_skip_ctx_dc_sign_ctx` are asserted out, and
`txTypeSearchDctOnly` asserts `only_dct_dct` so the non-DCT_DCT tx-type
candidate loop (SATD early exit, ssim selector, copy_txt_data) is not
exercised. (2) `ac_bias`/psy and `tune_ssim_level` full distortion are
asserted out (0). (3) `updateTxCandBf` copies only the 16 luma `quant_dc_y`
bytes; the reference's 64-byte `memcpy(&quant_dc.y, ..., 64)` over-copies
into u/v/eob.y, which are overwritten before any read (named deviation).
(4) TX_64X64 TX-domain distortion uses the reference stride/cap
(`txbwidth < 64 ? txbwidth : 32`, bwidth/bheight <= 32), i.e. only the
top-left 32x32 coefficient window. (5) The reference `RIGHT_SIGNED_SHIFT`
macro is ported as `rightSignedShift`; this also fixed a latent P3-4
`performDctDctTx` bug where `shift` is -2 for TX_64X64 spatial=0 and a plain
`>>=` was undefined/zeroed the distortion (no P3-4 row hit it; full_tx row 18
pins it). (6) The reference shifts each TU's spatial distortion (`<< 4`)
before accumulating; the port originally shifted the accumulator and was
fixed (full_tx rows 17,19 pin it). (7) FLAGGED pre-existing P3-1 defect, NOT
fixed (append-only prefix): reference `svt_aom_init_xd`
(adaptive_mv_pred.c:1061-1062) and `set_mi_row_col`
(entropy_coding.c:4704-4705) set `xd->n8_w/n8_h = mi_size_wide/high[bsize] =
bwidth>>2 / bheight>>2`, but the P3-1 fixture (main_p3rd.c:381-382,464-465,
617-618) and `rd_cost.cpp:188` `n8W/n8H = blockSizeWide/High >> 3` use half
that. `n8_w/n8_h` are read only by `set_txfm_ctxs`, after the tx-size bits
are computed, so TX costs are identical; what differs is that the
TX_MODE_SELECT write-back fills 4 of the block's 8 txfm-context entries per
row. P3-6 full_tx rows set `g_xd.n8_w/n8_h = bsize>>3` to stay consistent
with P3-1. Fix forward at the P3-10 re-baseline (change both to `>> 2` /
`mi_size_wide` and re-baseline fc_txsz/fc_txsz_wrap + full_tx rows 4,5).
(8) No driver switch-over (P3-10): drivers leave `txsEnabled` 0 and the
existing 21 `.obu`/10 raws and their decode gates are untouched.

**Checks at close.** full ctest 20/20 (time in the commit message); GATE
920,805 B / 442 lines diff 0; golden_rdo 665,380 B / 6,586 lines diff 0;
golden_p2search 60,034 B / 665 diff 0; golden_p3rd diff 0; 21 `.obu` + 10
raws unchanged. `test_p3_2b_txb.cpp` row-count case updated 16 -> 19 tags
and the three new tag counts (22/19/27); `test_p3_1_full_cost.cpp` (l16)
row-count case likewise 16 -> 19 (missing this update was the only failed
target in the first full ctest run: l16_rdo 369/370, 1 failed on
`byTag.size() == 16`). Generator growth measured in P3-6:
`svt_p3rd_gen.c` +1,044 lines / +57,967 B (5,708 -> 6,752 lines /
341,079 -> 399,046 B).

### P3-7: real default tx_size_cdf / txfm_partition_cdf (2026-12-17)

**Landed (P3-7a; config/stats P3-7b not started).** `entropy::InterFc`
(src/l7_entropy/inter_symbols.h) gains the two transform CDF families
`txfm_partition_cdf[21][CDF_SIZE(2)]` and
`tx_size_cdf[4][3][CDF_SIZE(3)]` (cabac_context_model.h:319,347), sized by
the entropy-namespaced constants `kMaxTxCats=4`, `kTxSizeContexts=3`,
`kMaxTxDepth=2`, `kTxFmPartitionContexts=21` (definitions.h:407-408,1353;
cabac_context_model.h:229 - spelled as l7 constants because
l16_rdo/rate_est.h defines the same names as macros and the bridge TU
includes both headers). `initDefaultInterFrameContext` memcpys the two
default extracts (the reference's `COPY_CDF(txfm_partition_cdf, ...)` /
`COPY_CDF(tx_size_cdf, ...)` at cabac_context_model.c:750,786). The l6
bridge (`src/l6_pipeline/inter_rate_bridge.cpp`) replaces the P3-1 uniform
placeholders with `copyFamily(syn->tx_size_cdf, ifc->tx_size_cdf)` and
`copyFamily(syn->txfm_partition_cdf, ifc->txfm_partition_cdf)`, guarded by
two `static_assert`s on the l7/l16 layout equality; `initFrameRateTables`
then derives the real `txSizeFacBits` / `txfmPartitionFacBits` through
`svt_aom_get_syntax_rate_from_cdf` (md_rate_estimation.c:228-236). The
bridge header scope comment is updated (remaining uniform families:
y_mode / cfl_* / restore / intrabc).

**Extraction.** New `tools/extract_tx_cdfs.ps1` mechanically copies the two
reference tables verbatim from `third_party/SVT-AV1/Source/Lib/Codec/
cabac_context_model.c` lines 587-592 (`default_txfm_partition_cdf`, 21
rows) and 666-671 (`default_tx_size_cdf`, 4x3 rows) - no hand-transcribed
values - into `src/l7_entropy/{txfm_partition,tx_size}_cdfs_default.inc`
(the l7 port tables) and `tools/golden_gen/tx_cdfs_ref.inc` (the oracle's
independent copy; the script validates the extracted lines contain only
AOM_CDFn entries and fails on non-ASCII).

**Oracle (Section 14, 4 rows).** `tx_cdf <case> <tableId> <count> <hash>`:
row 0 = reference `default_txfm_partition_cdf` bytes (count 21); row 1 =
reference `default_tx_size_cdf` bytes (count 12); row 2 = derived
`tx_size_fac_bits[4][3][3]` int32 bytes (count 36; cat 0's depth-2 cost is
0 because its rows are AOM_CDF2 two-symbol rows); row 3 = derived
`txfm_partition_fac_bits[21][2]` int32 bytes (count 42). Hash = FNV-1a 64
over the little-endian bytes, masked to 62 bits (same function in
main_p3rd.c and test_p3_7_tx_cdfs.cpp). `expected_p3rd.txt`: 408 -> 412
rows, 44,492 -> 44,628 B, first 44,492 B byte-identical, sha256
2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB.

**RED -> GREEN.** The replay test (`src/l6_pipeline/tests/
test_p3_7_tx_cdfs.cpp`, 2 cases) was written against the extracted oracle
rows after wiring the extract + l7 defaults + bridge. First run failed 13
assertions on the InterFc tables (garbage values read at the shifted
InterFc offsets) because the restored l7/bridge sources kept their pre-split
mtimes and MSBuild did
not rebuild those objects against the new InterFc layout (fixed by touching
and rebuilding), and the bridge case crashed with a stack overflow
(`InterRateTables` carries the multi-MB `MdRateEstimationContext`; the test
now heap-allocates it). GREEN: 2/2 cases / 114 assertions (readable pins
from cabac_context_model.c:588,667,668,670 + the two hash rows + the two
derived fac-bits hash rows + depth-cost positivity pins). 6/6 mutations
killed (`-tc=*P3-7*`): M1 initDefaultInterFrameContext drops the tx_size
memcpy (2 cases / 29 failed); M2 txfm_partition memcpy half size (2 / 13);
M3 bridge tx_size_cdf back to uniform rows (1 / 4); M4 bridge
txfm_partition_cdf back to uniform rows (1 / 1); M5 one txfm default value
off by 1 (1 / 2); M6 one tx_size default value off by 1 (1 / 2).

**Checks at close.** full ctest 20/20 (time in the commit message); GATE
920,805 B / 442 lines diff 0; golden_rdo 665,380 B / 6,586 lines diff 0;
golden_p2search 60,034 B / 665 diff 0; golden_p3rd diff 0; 21 `.obu` + 10
raws unchanged; l7 103/103 / 97,676; l16 370/370 / 7,076,640; l6 P3*
25/25 / 4,305. Row-count cases updated 19 -> 20 tags + `tx_cdf` 4
(test_p3_2b_txb.cpp, test_p3_1_full_cost.cpp).

**Deviations / open items.** (1) P3-7b (config/stats) not started. (2) The
remaining bridge families outside the l7 split (y_mode / cfl_* / restore /
intrabc) stay uniform rows (named; unchanged from P2). (3) The oracle and
the l7 tables come from the same extraction script but are separate
committed copies (src/l7_entropy/*.inc vs tools/golden_gen/tx_cdfs_ref.inc)
so the replay compares two independently built artifacts; the reference
hash rows are over the reference-extract bytes and the replay rows over the
l7/bridge bytes. (4) No driver switch-over (P3-10): with the driver still
forced-decision, the bridge now derives real tx-size/txfm-partition rates
but no `.obu` consumes them; the 21 artifacts are unchanged.

### P3-7b: default mode-decision-config composition + coeff-level derivation (2026-12-18)

**Landed.** The OQ default mode-decision config composition
`svt_aom_sig_deriv_mode_decision_config_default`
(third_party/SVT-AV1/Source/Lib/Codec/enc_mode_config.c:8981-9557) and every
helper it calls (the level getters `get_filter_intra_level_default`,
`svt_aom_get_intra_mode_levels_default`, `get_inter_compound_level`,
`svt_aom_get_chroma_level_default`, `svt_aom_get_inter_intra_level`,
`svt_aom_get_obmc_level`, `svt_aom_get_nic_level_default`,
`svt_aom_get_disallow_4x4_default`, `svt_aom_get_bypass_encdec_default`,
`svt_aom_get_nsq_geom_level_default`, `svt_aom_get_nsq_search_level_default`;
`mfmv_controls`, `set_cdf_controls`, `svt_aom_get_update_cdf_level_default`,
`rtime_alloc_ec_ctx_array`, `set_pic_pd0_lvl_default`, the DLF trio
`dlf_level_modulation` / `get_dlf_level_default` / `svt_aom_set_dlf_controls`)
are extracted verbatim into `tools/golden_gen/svt_p3rd_gen.c` by
`extract_p3rd.ps1` (`enc_mode_config.c` + `md_config_process.c` added to the
file table: +1,328 lines, 399,046 -> 453,993 B / 6,752 -> 7,497 lines).
`p3rd_shims.h` grows the reference pcs/ppcs/scs/frm_hdr walls + DlfCtrls /
CdfControls / reference-object carriers + the config enum/constant set
(+214 lines). The two coeff-level derivations `derive_intra_coeff_level` /
`derive_inter_coeff_level` (md_config_process.c:623-683) are extracted too.

**Oracle (Section 15).** `golden_p3rd` emits 154 rows (append-only;
`expected_p3rd.txt` 44,628 -> 72,782 B / 412 -> 566 rows, first 44,628 B
byte-identical, sha256 992BEB09BF98C941F58E01ABBBA66464E2F9C5B8273AA17991C1BA6324882223):
- `mode_cfg` x118: `mode_cfg <case> <42 inputs> <61 outputs>` over a fixture
  sweep covering enc_mode MR..M13, temporal layer 0/1/2, I/B slice, transition,
  sc_class5, highest/ref, error-resilient, resolutions 240p..8K, picture_qp
  10/15/16/55/56/61/62/63, extended-CRF offsets 1/2/4, tunes VQ/SSIM/IQ,
  coeff_lvl, fast_decode 0/1/2, seq_qp_mod bands (40/44/46/47/57/61/62),
  mfmv/tpl/r0 0.05/0.08/0.40 + the r0==r0_th boundary, ref-L0/L1 mfmv arms,
  superres/resize, hp-mv thresholds 128/150/196, wm/hier axes,
  depth-removal / block-based-refinement / lpd1 axes (incl. sb128,
  sc_class5), DLF flag 0/1/2 + ref-skip modulation, ref-list pruning,
  inter-intra / iic, intrabc (DLF skip) and segmentation (bypass override).
- `coeff_lvl` x36: `coeff_lvl <case> <isIntra> <normMeDist> <picAvgVariance>
  <qp> <inputResolution> <coeffLvl> <want>`; `want` is the enumerated bucket
  from the reference thresholds (definitions.h:254-260 scaled 1.7/1.3/1.2 by
  resolution); all 36 rows satisfy refLvl == want.

**Port.** `src/l16_rdo/mode_config.{h,cpp}` gains `MdCfgPcs` (42 reference
inputs), `MdCfgOut` (61 outputs), `deriveMdCfgDefault` (the default
composition over the P3-10-used field set; reuses the landed EMC helpers
getFilterIntraLevelDefault / getIntraModeLevelsDefault / getInterCompoundLevel /
getChromaLevelDefault / getInterIntraLevel / getObmcLevel / getNicLevelDefault /
getDisallow4x4Default / getBypassEncdecDefault / getNsqGeomLevelDefault /
getNsqSearchLevelDefault / getUpdateCdfLevelDefault / setCdfCtrls / mfmvCtrls /
setPicPd0LvlDefault / getDlfLevelDefault / setDlfCtrls), plus
`deriveIntraCoeffLevel` / `deriveInterCoeffLevel`. +758 nb (mode_config.cpp
+600, mode_config.h +158). The rtc / allintra dispatchers and the remaining
`md_config_process.c` kernel pieces (motion-field projection, cdef/qm/ibc)
stay P4 scope (named gate; `set_global_motion_field` already landed P2-14a).

**RED.** The replay `src/l16_rdo/tests/test_p3_7b_mode_cfg.cpp` was written
against the new API; compiling it with `mode_config.{h,cpp}` at HEAD (the
pre-slice tree) fails: `C2039: 'deriveIntraCoeffLevel': is not a member of
'l16_rdo::mode_config'`, `C2039: 'MdCfgPcs': is not a member`, `C3861:
'deriveInterCoeffLevel': identifier not found`, `C2737: 'got': const object
must be initialized`, and `LNK2019: unresolved external symbol ...
deriveMdCfgDefault / deriveIntraCoeffLevel / deriveInterCoeffLevel` +
`LNK1120: 3 unresolved externals`. With the port present the first complete
build failed only the hand-written readable pins (4 assertions: coeff_lvl row
arity, and three guesses about the M3 cdf / M9 dlf rows); the 118 mode_cfg
rows x 61 outputs and the 36 coeff_lvl rows replayed green from the first
build.

**GREEN.** P3-7b 4/4 cases / 7,656 assertions; l16 374/374 / 7,084,298
assertions; l6 411/411 / 559,337 (the row-count case in
test_p3_2b_txb.cpp updated: 22 tags, mode_cfg 118, coeff_lvl 36; P3-2b
filter 6/6 / 882); full ctest 20/20 @ 375.93 s.

**Mutations: 16/16 killed** (baseline 4 cases / 7,656): M1 rdoq ladder
M10->M9 (7 failed); M2 cdf update level base->1 (52); M3 hp-mv `<` -> `<=`
(1); M4 wm hier<=3 base 1->2 (1); M5 switchable drops the obmc arm (28);
M6 txt ladder M10->M9 (7); M7 lambda qp>=16 -> >=17 (1); M8 nsq_search qp
-> 0 (9); M9 depth-removal M1->M0 (49); M10 IQ lambda +128 -> +127 (2);
M11 inter coeff HIGH `>` -> `>=` (1); M12 pme_subpel always 1 (116);
M13 dlf enable_dlf_flag=2 shift -3 -> -2 (1); M14 r0-modulation `<` -> `<=`
(2); M15 mfmv drops the ref-L0 arm (1); M16 mfmv drops the ref-L1 arm (1).
A first M5 variant (drop `!error_resilient_mode` from allow_warped_motion)
survived because the wm block already zeroes wm_level on error_resilient_mode
(equivalent mutant; the gate is redundant by construction) and was replaced
by the switchable-obmc mutation. Two fixture adjustments were driven by the
sweep: the r0 == r0_th boundary (r0=0.40 at tl2) and enable_dlf_flag=2 at
ENC_M12 (-3 -> M9 vs -2 -> M10 crosses the DLF ladder).

**Guards.** GATE 920,805 B / 442 lines diff 0; expected_rdo 665,380 B / 6,586
lines diff 0; expected_p2search 60,034 B / 665 diff 0; 21 `.obu` + 10 raws
byte-identical.

**Deviations / open items.**
1. `svt_aom_update_stats` / `svt_aom_update_part_stats` (the P3-7b stats
   half, now P3-7c) are NOT landed. Measured P3-10 need: the P3-10 switch-over
   decides per block inside one 64x64 SB; the reference calls
   `svt_aom_update_stats` only from `update_b`'s `update_se` tail after the
   encode step (coding_loop.c:1729-1734) and `svt_aom_update_part_stats` only
   from `svt_aom_encode_sb` (coding_loop.c:1849). The CDF rows they write are
   consumed at the next SB/frame boundary (`ec_ctx_array` +
   `svt_aom_estimate_*_rate`, enc_dec_process.c:2806-2905); the driver's
   `md_rate_est_ctx` is the frame-start table and emission CDF adaptation is
   the l7 writers' allow_update_cdf (three-way pinned). P3-10 therefore
   consumes the config composition (this slice) + `sigDerivEncDec*` (landed)
   + `av1LambdaAssignMd` (landed; now fed `lambda_weight`), not `update_stats`.
   `update_b` already threads `pcs.updateStatsFn` and `updateCoeffCdf` is
   landed; P3-7c binds the real function, adds the missing y_mode / cfl_* /
   intrabc CDF families and `UpdatePartStatsFn` for `encode_sb`; it is
   required for multi-SB / multi-frame CDF parity (P4-3/P4-6), not for the
   P3-10 64x64 single-SB artifacts.
2. rtc / allintra dispatchers not ported (P4).
3. `scs->input_resolution` and `ppcs->input_resolution` are separate carrier
   inputs; the oracle fixture sets both from one column (they are the same
   resolution class in the encoder).
4. `hbd_md` is the pinned 0 fold in the lpd1 gate (P4-10 hbd).

### P3-8a: CFL kernels + cost/alpha (2026-12-18)

**Scope finding (CFL vs P3-10).** P3-10's inter-grid switch-over runs the
full-loop callable over the existing P2 inter candidate set (ME / AMVP /
injections: inter modes plus inter-intra). In `full_loop_core` the CFL arm is
gated by `!is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled &&
max(bh,bw) <= 32` (product_coding_loop.c:6880-6896); every P3-10 candidate has
`is_inter_mode(mode)` true (or is II), so the CFL arm is NOT reached by the
P3-10 64x64 inter-grid artifacts. CFL and the independent/S3 uv search that
populates `ind_uv_avail` become reachable when intra candidates reach MDS3
with `cfl_ctrls.enabled` (intra frames / P4 keyframe path) or if P3-10's
candidate set is extended with intra candidates. Per the slice contract this
commit lands the cost/alpha kernels + oracle (P3-8a) and keeps the
`cfl_prediction` / `check_best_indepedant_cfl` driver gates as P3-8b.

**Landed (P3-8a).** `src/l6_pipeline/md_cfl.{h,cpp}` (+385 nb: h 75, cpp 310)
plus `md_core.h` carrier fields (+10: MdCand `cfl_alpha_idx` /
`cfl_alpha_signs`; FlCtx `predBufQ3`, `scratchPrediction`, `cflItrTh`,
`allowScreenContentTools`, `allowIntrabcFrame`) port:
- kernels: `cflIdxToAlpha` (intra_prediction.h:134-142), `cflPredictLbd`
  (cfl_c.c:26-41 over get_scaled_luma_q0 :16-20 + clip_pixel_highbd),
  `cflLumaSubsampling420Lbd` (intra_prediction.c:421-443), `subtractAverage`
  (:451-477);
- cost/alpha: `computeCflAcComponents` (product_coding_loop.c:3633-3676,
  luma recon via the landed `av1PerformInverseTransformReconLuma`),
  `av1CostCalcCfl` (:3327-3488; CB/CR arms through the landed
  `svtAomFullLoopUv`), `mdCflRdPickAlpha` (:3500-3631).
`svt_aom_get_intra_uv_fast_rate` (rd_cost.c:476-530) was already ported as
`l16_rdo::getIntraUvFastRate` (rate_est.cpp:1819); the Section 16 `cfl_uvrate`
rows replay against that landed function (no new code).

**Oracle (Section 16).** `extract_p3rd.ps1` adds `cfl_c.c`,
`intra_prediction.c`, `intra_prediction.h` to the file table + 16 Emit-Block
lines; `svt_p3rd_gen.c` 453,993 -> 480,948 B / 7,497 -> 7,977 lines.
`p3rd_shims.h` +96/-6: CFL constants/enums (CFL_BUF_LINE/SQUARE,
CFL_ALPHABET_SIZE*, CFL_JOINT_SIGNS, CFL_SIGN_*, CFL_IDX_*,
UvPredictionMode, PALETTE_UV_MODE_CONTEXTS, DIRECTIONAL_MODES,
MAX_ANGLE_DELTA), rtcd shims + hbd stubs, INTRA_INVALID, g_uv2y /
get_uv_mode / is_chroma_reference / av1_is_directional_mode /
cfl_idx_to_alpha / clip_pixel_highbd / svt_aom_allow_palette /
svt_aom_allow_intrabc, the MdRateEstimationContext CFL/uv fac families,
FrameHeader.allow_screen_content_tools, Ppcs.slice_type, MdCtx
pred_buf_q3 / scratch_prediction_ptr. `main_p3rd.c` +432 emits 455 rows
(`expected_p3rd.txt` 72,782 -> 91,495 B / 566 -> 1,021 rows, first 72,782 B
byte-identical, sha256
4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9):
- `cfl_alpha` x256: cfl_idx_to_alpha over all 8 joint signs x 2 planes x 16
  alphabet indices (distinct alpha values -16..16 incl 0).
- `cfl_predict` x126: 9 chroma sizes (4x4..16x16, incl. 8x4/4x8/16x8/8x16/
  16x4/4x16) x 7 alphas {-16,-9,-1,0,1,5,16} x out-of-place/in-place;
  pred_buf_q3 pattern `((r*7+c*13+5) % 31 - 15) * 48`, pred plane
  `90 + (r*5+c*9+3) % 60`; 4 edge samples + FNV digest.
- `cfl_ac` x7: subsample + subtract average over 7 luma shapes 8x8..32x32;
  before/after FNV hashes, sums, first/last.
- `cfl_ac_comp` x7: compute_cfl_ac_components over the Section 11 recon
  fixture (32x32 d1 masks 0xF/0x5/0x0, 32x32 d0 mask 0x1, 64x64 d2 masks
  0x1/0x5, 64x64 d0 mask 0x1).
- `cfl_cost` x33: av1_cost_calc_cfl (COMPONENT_CHROMA) over the 32x32 fixture:
  all 8 joint signs at idx 0, 15 alpha magnitudes 0x11..0xFF, mixed pairs
  (0x53/0x4C/0x07/0x80/0xF1), check_dc=0/1, leaves 0..3.
- `cfl_pick` x6: md_cfl_rd_pick_alpha (itr_th 1/2, leaves 0..3; picks
  17/33/0/2; same pick for itr_th 1 and 2 on leaves 0/1) + the non-CFL
  (check_dc=1) pair.
- `cfl_uvrate` x20: svt_aom_get_intra_uv_fast_rate over bsize 4x4..64x64,
  directional/smooth/CFL uv modes, angle deltas -3..2, accurate-CFL 0/1,
  palette off/y-only/y+uv, allow_screen_content_tools 0/1.

**Named fixture deviations.** (1) The four CFL/uv rate families in Section 16
are deterministic fixture fillers (`fill_cfl_rate_families`:
`1000 + im*17 + uv*5` / `+113` allowed, `500 + js*31 + pl*23 + k*7`,
`300 + d*11 + a*13`, `700 + y*29 + u*17`), not default-CDF-derived; the real
tables are the l16 bridge's (P3-7a). `g_flMe` otherwise carries Section 13's
q100 defaults + tx_size/txfm_partition overrides. (2) `cfl_uvrate` palette
modelling maps the reference `palette_info != NULL && palette_size > 0` onto
the landed `IntraFastCandidate.paletteSize[0/1]` (-1 = no palette_info).
(3) hbd twins gate off (SVT_EFFECTIVE_HBD_MD == 0; fail-closed stubs in
p3rd_shims). (4) `cfl_prediction` / `check_best_indepedant_cfl` remain gated
in both worlds; `search_best_independent_uv_mode` not started.

**RED.** The new replay references `md_cfl.h` and the `md_cfl` symbols. With
`md_cfl.cpp` absent the pipeline build fails
`error C1083: Cannot open source file: ...\md_cfl.cpp`; with `md_cfl.h`
absent, `md_cfl.cpp(2,10): error C1083: Cannot open include file: 'md_cfl.h':
No such file or directory`. First complete build with the port:
cfl_alpha / cfl_predict / cfl_ac / cfl_uvrate green; the first cfl_ac_comp
run exposed an oracle fixture bug (`emit_cfl_ac_comp` read `fl.geom` before
`fl_prep_luma_tx` rebuilt it, so case 4 - the first 64x64 row - hashed case
3's 32x32 UV dims: got CflTemp hash -2103029996871094193 vs expected
4600079969360507637, q3 hash -5417558148756555035 vs 4895362276147709641);
moving the bw/bh/cw/ch reads after the setup fixed the oracle. cfl_cost /
cfl_pick then exposed a port defect: the CB/Cr distortion zero loops used
`c < 3` on `[2][2]` arrays (stack-cookie fail-fast 0xC0000409 at
`av1CostCalcCfl` return; fixed to `c < 2`). All 8 cases green after those two
fixes.

**GREEN.** P3-8 8/8 cases / 1,982 assertions; l6 419/419 / 561,326; l16
374/374 / 7,084,312; l6 P3-2b filter 6/6 / 889; full ctest 20/20 @ 375.71 s.

**Mutations: 16 killed** (baseline 8 cases / 1,982): M1 cflIdxToAlpha pos +1
dropped (247 failed); M2 alpha V index low nibble -> high nibble (115);
M3 signed-round negative branch drops +32 (328); M4 clip 255->254 (48);
M5 subsample <<1 -> <<2 (271); M6b subtract round_offset doubled (56; the
plain drop-round_offset variant fails compile C4100 and was replaced); M7
subtract half avg (276); M8 ac round_offset >>2 (6); M9 CB check_dc ignored
(10); M10 Cr alpha uses the U plane (82); M11 mode_rd cfl_allowed 1->0 (6);
M13 alpha idx U/V swapped (3); M14 alpha_rate joint_sign -> 0 (6); M15b CB
prediction distortion subtracted (33); M16 progress flag 0 (4); M17
progress += 1 (2). Survivors, reported: M12/M12b itr_th guard `>` vs `>=`
(and +1) survive because in all 6 pick rows c=0 improves, so progress >= 1
at c=1; itr_th semantics are pinned by M16/M17. M15 (CB call with
COMPONENT_CHROMA instead of CB) is equivalent: av1_cost_calc_cfl discards
the Cr half of the CB call. The fixture adjustments driven by the run:
oracle case-4 geom ordering (above).

**Guards.** GATE 920,805 B / 442 lines diff 0; expected_rdo 665,380 B /
6,586 lines diff 0; expected_p2search 60,034 B / 665 diff 0; expected_p3rd
prefix 72,782 B byte-identical; 21 `.obu` + 10 raws unchanged.

**Test-fixture fix (pre-existing flake, same commit).**
`src/l6_pipeline/tests/test_coding_loop_driver.cpp`'s `encodeB` convert-recon
sub-block sized `recon16` at 8,192 B and `recon8` at 4,096 B while writing the
4:2:0 u/v planes at byte offsets 8,192/12,288 and 4,096/5,120 - a heap OOB
read/write. It produced a flaky SIGSEGV in `l6 cl encodeB: the intra/inter
dispatch, the palette scaling and the convert gate` (observed at ~1/6 runs
from the shell and once in a ctest run; the same failure signature - 34
cases / 1,506 assertions / 377 or 385 skipped "encodeB" SIGSEGV - was seen at
P3-7b HEAD before any P3-8 edit, so it is not caused by this slice). Fixed:
recon16 12,288 B (y 8,192 + u 2,048 + v 2,048), recon8 6,144 B (y 4,096 + u
1,024 + v 1,024), recon16_v offset 8,192 + 2,048. The assertions are
unchanged; 25/25 stress runs of `l6 cl encodeB*` pass and full ctest is
green.

**Open items.** P3-8b: port `cfl_prediction` + `check_best_indepedant_cfl`
(ind_uv_avail=0 and =1 arms) + `svt_aom_get_intra_uv_tx_type`, replace the
fullLoopCore CFL gates, add Section 16 driver rows, and the
`search_best_independent_uv_mode` S3 driver; needed for intra-MDS3 parity
(P4 keyframe path) and for any P3-10 candidate set that admits intra
candidates. Not required for the P3-10 inter-grid switch-over.

### P3-9a: partition search foundations (2026-12-18)

**Landed.** New `src/l6_pipeline/md_partition.{h,cpp}` (+353 added lines:
h 149, cpp 204; 307 non-blank) ports two reference bodies verbatim over the
existing carriers and the P3-4-style callable-wall pattern:
- `pipeline::mdp::updatePartNeighs` = `update_part_neighs`
  (product_coding_loop.c:10638-10650): the ctx leaf_partition_na left/top
  byte at the square block origin (`blk_org_x/y = mi_col/mi_row << 2`; the
  landed `cl::naLeftPtrPu` / `cl::naTopPtrPu` = neighbor_arrays.h:194-200 at
  the 4-px PU granularity), `INVALID_NEIGHBOR_DATA` (0xFF) -> 0.
- `pipeline::mdp::testDepth` = `test_depth` (product_coding_loop.c
  :10788-10933): the shape-set loop over `PartScan` (`MdScan`:
  tot_shapes/shapes[PART_S]/mds_idx/bsize/is_child/split_flag), the shape
  validity/boundary gates and the `shape_block_cnt` decrement (H4/V4
  `mi_row|mi_col + 3*quarter_step >= mi_rows|mi_cols`),
  `ns_blk_offset_md`/`ns_blk_offset_128_md` block indexing,
  `partitionRateCost` per shape, `partitionMiOffset` per-nsi origin, the
  `RDCOST(lambda, part_rate, 0) + sum(block cost)` accumulation, the
  parent-rdc early exit (`part_cost >= rdc`, with `tested_blk` set before the
  break), the mid-shape break, the `valid_part` strict-< update, the
  `copy_neigh_arrays` flag (`tot_shapes > 2 || split_flag || (tot_shapes > 1
  && shapes[0] != PART_N)`), the save (MD -> NSQ) and restore (NSQ -> MD)
  copies through `copied_neigh_arrays`, `md_update_all_neighbour_arrays` on
  `nsi + 1 < shape_block_cnt`, the pending `params_status == 1` reset arm
  select (allintra ? allintra : rtc ? rtc : default), the 8-bit vs
  10-bit-at-MDS3 lambda fold (`encoder_bit_depth > 8 && bypass_encdec &&
  pd_pass == 1 && do_md_recon`; `SVT_EFFECTIVE_HBD_MD` is the pinned 0 fold),
  and the `redundant_blk` / `update_redundant` encode gate.
  Walls travel on `PartCallbacks`: `resetParams` (sig_deriv trio), `initBlock`
  (init_block_data's partition-observable subset: blk_org_x/y, shape,
  blk_ptr->mds_idx), `skipProcessingNsq` (get_skip_processing_nsq_block),
  `fasterMdSettingsNsq`, `updateRedundant`, `encodeBlock` (md_encode_block),
  `updateAllNeighbourArrays`, `copyNeighbourArrays`. Carriers: `PartCtx`
  (ModeDecisionContext + ppcs/scs/pcs consumed window), `PartTree`
  (PC_TREE), `PartScan` (MdScan), `PartBlk`, `PartGeom`.

**Oracle (Section 17; 3 tags, 91 rows appended).**
`extract_p3rd.ps1` +22 lines adds 12 verbatim extracts: common_utils.c
`svt_aom_subsize_lookup`, `num_ns_per_shape`, `ns_blk_offset_md`,
`ns_blk_offset_128_md`, `from_shape_to_part`; common_utils.h
`get_sqr_bsize_idx`, `get_partition_subsize`, `partition_mi_offset`;
rd_cost.c `svt_aom_partition_rate_cost`; full_loop.c `svt_aom_do_md_recon`;
product_coding_loop.c `update_part_neighs`, `test_depth`. Generator growth:
`svt_p3rd_gen.c` 480,948 -> 499,790 B (+18,842 B; +397 lines);
`p3rd_shims.h` 64,076 -> 72,809 B (+8,733 B; +176/-1: PC_TREE/MdScan/
PartitionContextType, the four neighbour-derived partition rate families in
the rate-table shim, ModeDecisionContext/BlkStruct/ppcs/scs/ctx fields,
`SVT_ALLINTRA`/`SVT_RTC_TUNE`, the record-only wall shims + fixture hooks);
`main_p3rd.c` 194,117 -> 220,402 B (+26,285 B; +576: deterministic
partition-rate filler families in `init_rate_tables`, the `p3rd_part_*`
hooks, `emit_part_ctx` x10, `emit_part_rate` x47, `emit_part_depth` x34).
`expected_p3rd.txt` 91,495 -> 100,566 B (+9,071 B), 1,021 -> 1,112 rows;
first 91,495 bytes byte-identical; sha256
001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A.
- `part_ctx` x10: update_part_neighs over a fixture `leaf_partition_na` ring
  filled `(i & 0x3F)` / `((i*3+1) & 0x3F)` with the selected entry replaced;
  covers valid contexts 0..5 and INVALID_NEIGHBOR_DATA (0xFF) on the left,
  the top and both sides; the ring pre-state sentinel is 0x55.
- `part_rate` x47: svt_aom_partition_rate_cost over the deterministic
  partition rate families: every bsize 8x8..128x128 x every (left, above)
  context-bit pair with the other context bits set (pins `(ctx >> bsl) & 1`
  and the bsl*4 context index) x p cycling 0..9; the bottom / right / both-out
  boundary arms for bsize 16..128 (vert_alike / horz_alike and the 128x128
  variants, p == PARTITION_SPLIT and not); and the <8x8 zero arm (4x4, 4x8,
  8x4).
- `part_depth` x34: test_depth over deterministic child-cost trees:
  `cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11 +
  seed*13) % 11)` written by the `md_encode_block` fixture hook; each row
  carries 40 input columns and 20 output columns (do_md_recon, return,
  partition, rdc valid/cost, params_status, copied_neigh_arrays, sig arm +
  count, FNV-1a 64 call digest, encode-call digest, 48-block cost digest,
  tested mask, and the eight call counters). Rows cover: SQ/NSQ/H4-V4 shape
  sets and accumulation (incl. uniform-cost ties), parent-rdc early exit,
  strict-< parent retention at exact equality (row 30: parent cost 2117 ==
  the SQ RD cost, parent partition HORZ kept), mid-shape break (row 31:
  tested H[0]+H[1] = 0x30 but only nsi 0 reached the neighbour update),
  bottom/right/corner bounds incl. the shape_block_cnt decrement and the
  H4/V4 quarter_step tests, 128x128 ns_blk_offset_128_md (rows 10/11), the
  params_status reset arm select (default/allintra/rtc), the I_SLICE vs
  B_SLICE faster_md_settings_nsq gate, is_child pass-through, the
  redundant_blk/update_redundant encode gate (rows 18/19), the
  copy_neigh_arrays/copied_neigh_arrays save and restore copies (rows
  20-23), the 8-bit vs 10-bit-at-MDS3 lambda fold via svt_aom_do_md_recon
  (rows 24-27, incl. the hbd_md 0 fold and do_md_recon 0 with 10-bit
  inputs), and the lambda-threshold pair rows 32/33 (parent cost 2000
  between the 8-bit 1875 and 10-bit 2750 SQ RD costs: do_md_recon 1 keeps the
  parent, do_md_recon 0 lets the shape win).

**RED.** The replay `src/l6_pipeline/tests/test_p3_9_partition.cpp` (new; 4
cases / 958 assertions) was added to `av1_l6_pipeline_tests` before
`md_partition.cpp`; the build failed at link:
`test_p3_9_partition.obj : error LNK2019: unresolved external symbol "void
__cdecl pipeline::mdp::updatePartNeighs(...)" referenced in function
DOCTEST_ANON_FUNC_2` and `... unresolved external symbol "bool __cdecl
pipeline::mdp::testDepth(...)" referenced in function DOCTEST_ANON_FUNC_12`,
`av1_l6_pipeline_tests.exe : fatal error LNK1120: 2 unresolved externals`.
First complete build: part_ctx, part_depth and the discriminators passed; two
hand-written `part_rate` pins in the test were wrong (I used the 128x128
vert_alike table for a 64x64 bottom row and ctx 12 instead of 15 for the
64x64 in-bounds row; measured 746 = 300 + 15*29 + 11 and 665 = 200 + 15*31);
pins corrected, all 4 cases green.

**GREEN.** P3-9a 4/4 cases / 958 assertions; l6 423/423 / 562,290
(419/561,326 at P3-8a + 4 cases / 958 + the row-count additions); l16 P3
filter 11/11 / 16,032; full ctest 20/20, 0 failed, 375.19 s (l6 pipeline
70.31 s, l16_rdo 1.10 s). Row-count cases updated 29 -> 32 tags in
test_p3_1_full_cost.cpp, test_p3_2b_txb.cpp, test_p3_4_full_loop.cpp,
test_p3_7b_mode_cfg.cpp plus the three new tag counts (10/47/34).

**Mutations: 26/26 killed** (baseline 4 cases / 958; `-tc=*P3-9a*`):
M1 above INVALID fallback dropped (2 failed); M2 left ctx uses the above
byte (5); M3 left ring reads the top pointer / left/top arrays swapped (18;
the first x/y-swap variant was a C4100 warning-as-error build failure and
was replaced); M4 params_status gate inverted (105); M5 allintra/rtc arm
swap (4); M6 copy_neigh_arrays tot_shapes > 2 -> > 3 (12); M7 hbs >> 1 ->
>> 2 (40); M8 right-boundary shape exemption swapped (5); M9 boundary
shape_block_cnt decrement dropped (48); M10 H4 quarter_step 3 -> 2 (9);
M11 10-bit lambda pd_pass == 1 -> 0 (3); M12 lambda select swapped (3);
M13 block-cost accumulation dropped (153); M14 early-exit gate disabled
(125); M15 early-exit `>=` -> `>` AND strict-< update -> `<=` (1 failed:
row 30 partition); M16 tested_blk set after the early-exit (25); M17
redundant_blk gate inverted (73); M18 neighbour-update nsi gate < -> <=
(76); M19 copied_neigh_arrays save gate dropped (18); M20 128x128 offset
table -> normal table (3); M21 I_SLICE faster_md_settings gate dropped (2);
M22 NSQ shape gate dropped (70); M23 restore-copy nsi gate 0 -> 1 (20);
M24 partition ctx left/above swapped (20, md_core.cpp); M25 partition
boundary arm swapped (23, md_core.cpp); M26 128 vert arm -> normal table
(4, md_core.cpp). Equivalent-mutant note: flipping only the early-exit
`>=` -> `>` or only the update `<` -> `<=` survives because the other keeps
the parent on equality; the tie is pinned jointly and the combined flip
(M15) is killed by row 30.

**Guards measured.** GATE 920,805 B / 442 lines diff 0 (sha
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B);
expected_rdo 665,380 B / 6,586 lines diff 0 (sha
848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F);
expected_p2search 60,034 B / 665 diff 0 (sha
1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959);
expected_p3rd diff 0 (sha 001F1E0D...1B42A); 21 `.obu` + 10 raws
byte-identical (git status clean of artifacts).

**Deviations / open items.**
1. The partition rate tables and child costs are deterministic fixtures, not
   default-CDF-derived: Section 17 oracles the rate/context/selection
   arithmetic. The real default-CDF-derived partition rate family is pinned
   by the l16 rate_est tests (rate_est.cpp:1109-1126) and is wired by P3-10.
2. The NSQ skip family (`get_skip_processing_nsq_block`,
   `faster_md_settings_nsq`), `update_redundant`, the neighbour-array
   updates and the sig_deriv config trio are record-only callbacks in
   Section 17; the skip family is pinned by the A4D S2 tests and the config
   composition by P3-7b. Wiring the real callbacks is P3-9b.
3. The 64-entry `blk_geom_mds` table is folded to the row's one `BlockGeom`;
   `init_block_data` is stubbed to its partition-observable subset
   (blk_org_x/y, shape, blk_ptr->mds_idx). The remaining fields are pinned by
   the A4D S7 tests and are re-bound in P3-10.
4. `svt_aom_do_md_recon` is extracted verbatim; the row emits its result and
   the replay re-derives it through the landed `l16_rdo::doMdRecon`, pinning
   both twins; `hbd_md` is the pinned 0 `SVT_EFFECTIVE_HBD_MD` fold (hbd is
   P4-10).
5. `PartCtx::slice_type` follows the reference SliceType ordinal (B_SLICE 0 /
   I_SLICE 1); older l6 carriers used other folds.
6. The reference `svt_aom_partition_rate_cost` asserts `bsize != BLOCK_8X8`
   in the two boundary arms; `part_rate` rows do not exercise 8x8 at a
   boundary (the assert would fire in the oracle).
7. `mode_decision_update_neighbor_arrays_pd0` / `md_update_all_neighbour_arrays
   _multiple` / `svt_aom_pick_partition` / `test_split_partition` /
   `init_sb_data` / `lpd1` are not ported yet (P3-9b, next).

**P3-9b state and plan (not started; no WIP).** P3-9b lands the recursive
partition tree over the Section 17 fixture world: (a) extract
`test_split_partition` (product_coding_loop.c:10699-10786),
`svt_aom_pick_partition` (:10944-10991), `from_part_to_shape` and
`md_update_all_neighbour_arrays_multiple`; optionally
`test_split_partition_pd0`/`svt_aom_pick_partition_pd0`/`_lpd1` + `init_sb_data`
as a separate P3-9c or P4 arm since their encode walls (`md_encode_block_pd0`,
`md_encode_block_light_pd1`) are P4 PD0/LPD1 scope. (b) Extend `PartTree` with
`split[4]` child carriers and the `block_data`/`tested_blk` windows over a
caller-owned flat tree (the landed `PcTree`/`setupPcTree` indexing can carry
it), add the `parent_cost_bias`, depth-early-exit thresholds
(`split_cost_th`/`early_exit_th`), `use_accurate_part_ctx`, `split_flag`
mutation and `copy_neigh_arrays` restore arm (`pick_partition`'s
`copied_neigh_arrays && split_flag` restore copy) to the carriers. (c) Wire
the real NSQ skip family + `md_update_all_neighbour_arrays` (+ `_multiple`)
as the replay callbacks (`PartCtx`/`PartTree` -> `NsqSkipCtx`/`NsqTree`
bridge) and add Section 17 `part_tree` rows over deterministic child-cost
trees: split recursion (4 quadrants, `last_quad_valid` at the picture
boundary), parent cost bias tie arms (`parent_cost_bias * rdc <= split_cost *
1000`), the split-rate `*= 2` bias when `!use_accurate_part_ctx`,
`md_update_all_neighbour_arrays_multiple` on the `!valid_part` and
`mds->index < 3` arms, and the `eval_sub_depth_skip_cond1` gate. (d) replay
test + RED + mutations (~10-14) + row-count updates; estimated ~350-450 nb.
P3-10 remains the next switch-over slice and is NOT started this round.

## P3-10 execution note (full-RD inter switch-over, 2026-12-18)

P3-10 is landed in this commit. `runStage0` in `src/l6_pipeline/inter_decision.cpp`
now keeps the P2 MDS0 fast-cost pass (candidate injection, `mdStage0` +
`fastLoopCore`, fast trace) and then, over the same candidate buffers, runs the
real full-RD chain:

1. `configureFullRd` composes the P3-7b `deriveMdCfgDefault` ENC_MR base inter
   cell: `txsLevel` 2 -> TXS enabled with `TX_MODE_SELECT` and
   `setTxShortcutCtrls(0)`; `setSpatialSseFullLoopLevel(1)` -> SSSE_MDS1;
   `setRateEstCtrls(1)`; `av1LambdaAssignMd` with the P2-10c bit-depth
   convention (rtc 0, stats 0, tl 2, hier 3, `lambda_weight` from the cell
   config; ENC_MR gives 0 -> full lambda 33,847 for q100, the dtrace/dtrace9
   lambda); `mdRateEstCtx = &s.rate.me` with the real coefficient token CDFs
   filled by `inter_rate_bridge.cpp` (`in.estimateCoefficients = true`); TXS
   depth-1/2 scratch carriers, `txCoeffs`, levels/contexts, and the xd
   up/left/mb-to-edge fields. TXT stays at the P3-6b fold (`mds_do_txt = 0`,
   `txtEnabled = 0`) and the update-stats flags stay at their P3 named folds
   (`updateSkipCtxDcSignCtx = 0`; `blkSkipDecision = 1`).
2. `buildFullRdQuant` builds the q100 8-bit `dc/ac_quant_qtx` rows from
   `l15_rc` and inverts them for the real l3/l16 leaves;
   `bindRealFullLoopLeaves` binds them into the full-loop carrier.
3. `runFullRdStages` assigns the class buffer slots (`candSlotOf`), sets the
   above/left txfm contexts (`resetTxfmContext` 0xFF invalid fill,
   `updateTxfmContextLeaf` after each chosen leaf), then runs
   `mdc::mdStage1` per class -> `mdc::mdStage2` -> `mdc::mdStage3` (all
   candidates, `lossless` false, `pd_pass` 0 for the multi-ref compound cells
   and 1 otherwise) -> `productFullModeDecision(&fl, s.bfPtrs, s.candTotal,
   allSlots, env, &s.fullMd)`. `env` carries the real `interModeCtx`,
   ref-MV stack/count, interpolation filter and full-SB lambda.
4. `runFullRdStages` builds the tx-org table on first use (`buildTxOrg()`):
   the reference calls `svt_aom_build_tx_org` once at init, and the l19
   artifact drivers never run the l6 test-harness init, so without this the
   depth-1/2 TXS origins and TX_64X64 origins collapsed to (0,0).

`InterDecisionInput` gains `srcU/srcStrideU/srcV/srcStrideV` (the full loop's
chroma residual needs the source chroma; every l6/l19 driver builder sets
them). `InterDecisionCand` gains `fullCost/fullDist/totalRate`;
`InterDecisionTrace` gains `fullRdValid`, `txDepth`, `totalRate`, `fullDist`,
`skip`, `blockHasCoeff`, `cntNzCoeff`, `txTypeY/txTypeUv`, `eobY[16]/eobU[4]/
eobV[4]`, `quantDcY[16]/quantDcU[4]/quantDcV[4]`, recon digests, and per-cand
full cost/dist/rate. `buildTrace` builds the P2 fast trace as before and, when
the full loop ran, overrides `chosenIndex/chosenCost` with
`fullMdChosen/fullMd.cost` and fills the full-RD fields; `fillClBlk` overlays
the full-RD `tx_depth/skip/skip_mode/uv_mode/tx types/eob/quant_dc/
block_has_coeff/cnt_nz/y/u/v_has_coeff`, `inter_mode_ctx` and `drl_ctx`
(`pd_pass` 1 cells). `runInterDecisionTrace`/`runInterGridTrace` keep fast-only
semantics.

### n8_w/n8_h fix (P3-1 fixture + port re-baseline)

The reference `xd->n8_w/n8_h` are MI units (`mi_size_wide/high[bsize] =
bwidth/bheight >> 2`, adaptive_mv_pred.c:1061-1062, entropy_coding.c:4704-4705).
P3-1's `txSizeBits` and the `main_p3rd.c` `fc_txsz`/`fc_txsz_wrap`/`fc_full`/
`full_tx` fixtures used `>> 3`. Fixed forward in `src/l16_rdo/rd_cost.cpp`
(2 lines) and `tools/golden_gen/main_p3rd.c` (4 fixture sites). The Section 17
banner now reads `part_depth x34` (the emitter prints 34 rows; docs-p3f's
row-count ledger of +6 assertions is unchanged).

Re-baseline ledger:

- `expected_p3rd.txt`: 100,566 -> 100,578 B, 1,112 rows unchanged, 21 rows
  changed (`fc_txsz` 0, 13, 14; `fc_txsz_wrap` 1, 2, 4, 5, 6, 7, 8, 9;
  `fc_full` 7..13, 20; `full_tx` 4, 5), 0 rows added/removed;
  sha256 93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8.
- `expected_rdo.txt`: 665,380 -> 672,981 B, 6,586 -> 6,615 lines (+29 dtrace9
  rows, Section 19); 6,585 prefix rows byte-identical (Sections 1-13 and 16,
  including `pi_seg` and all pure compiled-SVT rows), 1 existing row changed
  (`dtrace8 3`), 29 rows appended; sha256
  5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F.
- `dtrace8 3` (artifact F2 BR): the full-RD BL winner (NEWMV (16,-28)) feeds
  BR's AMVP stack, so NEARESTMV is TR's chosen NEWMV (36,-6) = -393180 and
  the NEWMV candidate is (16,-28) = -1834992 with pred (-1834992) and drl 1;
  context echo moves meSad 146,532 -> 146,314, refMvCount 2 -> 3, weights
  {692,688,0,0} -> {688,688,4,0}; compiled-SVT fast costs 254,376,308 /
  324,473,532 -> 254,095,732 / 324,089,713; fast argmin stays 0 (NEARESTMV),
  the full-RD leaf winner is 1 (NEWMV, dtrace9 case 28). The pure-SVT
  `dtrace8` rows 0..2 are byte-identical.
- `dtrace9` rows (29, appended after the dtrace8 rows) are MEASURED PINS:
  the compiled-SVT G2 extract has no `full_loop_core` /
  `product_full_mode_decision`, so the port driver's full-RD outcomes are
  recorded and replayed by `src/l6_pipeline/tests/p3_10_dtrace9.h` inside
  the P2-10/11/13/14/15 driver tests. Layout: `dtrace9 case tag leaf nc
  lambda chosen fastChosen fullCost totalRate fullDist skip txDepth txTypeY
  txTypeUv hasCoeff cntNz reconY reconU reconV eobY[16] eobU[4] eobV[4]
  qdcY[16] qdcU[4] qdcV[4] candFullCost[nc] candFastCost[nc]` (72 tokens for
  nc 2; recon digests are 16-hex 62-bit FNV-1a). Cases: 0 A; 1-4 B; 5-8 D;
  9-12 D2; 13-16 E; 17-20 E2; 21-24 F1; 25-28 F2. `P3_DTRACE9_DUMP=1`
  re-dumps the rows from the live driver (`p3_10_dtrace9.h`).

### Artifacts and decode matrix

Only artifact F2's decision changed; its frame-1 BL/BR leaves now choose
NEWMV (16,-28) with drl 0/1 where the fast argmin chose NEARESTMV (26,-4):

- `structural_inter_search64_interintra.obu`: 333 -> 323 B,
  sha256 5d47245b2f94385118da8bf6b1dc4d7862a9ea92746480cc93bf862f36d013ee
  (old 18a08d8eb5466756efa54012a2b6aeac9a04507305aa995756a986ef7f520896).
- `inter_search64_interintra_recon.raw`: 12,288 B (size unchanged),
  sha256 4b27786b4378f7814109786791c50dac1e92177b23bfe16e2a6a55bd50120f3d
  (old e2daa33711ffc93723102208ef298439ae35e2ced7cba8fb851c0e1ad7dbe2aa).
- The 9 keyframes, the forced `structural_inter_64*.obu`, and the other ten
  searched artifacts + recon raws are unchanged.

All 21 decode gates (`tools/verify_decode4.ps1`: `-Geometry 4/8/16/32/64`,
`-Color 4/8/16/32`, `-Inter 64`, `-Inter2 64`, `-InterSearch*` through
`-InterSearchII 64`) exited 0 with content 1:1 under ffmpeg 8.0.1-full_build
(libdav1d); `-InterSearchII 64` reproduces 12,288 B / 6/6 planes against the
regenerated raw. libaom cross-decode of the F2 artifact: 12,288 B decoded,
0 / 12,288 differing.

### Tests and mutation evidence

- l6: 423/423 cases, 564,447 assertions (was 562,290 at 66765be; +2,157).
  P2-10..P2-15 driver tests now replay dtrace9 rows; hardcoded P2 aim
  expectations updated where the full-RD decision moved: P2-13a OBMC toggle
  off BL/BR choose SIMPLE NEARESTMV (mode 13) and on chooses OBMC NEWMV
  (mode 16, index 3), and P2-15b off-state TL chooses NEWMV (26,-4) so TR's
  NEARESTMV inherits that MV.
- l19: 28/28 cases, 84,029 assertions (+2). F2 artifact regenerated and its
  aim table updated (BL/BR chosen 1, drl 0/1); E/E2/C/C2 chosen indices are
  unchanged and their assertions pin the full-RD costs (A 96,060,958; C
  440,606; C2 545,849; E 399,226,140 / 655,998,313 / 492,854,633 /
  353,333,054; E2 224,202,690 / 362,496,398 / 234,494,541 / 191,234,175).
  The l6/l19 dtrace8-vs-dtrace9 mismatch during bring-up exposed the missing
  tx-org init (l19 F2 returned 0 until `buildTxOrg()` was added).
- Full `ctest --test-dir build -C Release`: 20/20 passed, 0 failed, 376.43 s
  (the same tree also measured 375.70 s on the pre-cleanup run).
- GATE: 920,805 B / 442 lines, diff 0 (`golden_primitives`). `expected_p2search`
  60,034 B / 665 rows diff 0. `golden_p3rd` and `golden_rdo` reproduce the
  committed files byte-for-byte.
- Mutations killed (applied one at a time, reverted before commit):
  M1 `rd_cost.cpp` `>> 2` -> `>> 3`: l16 `-tc=*P3-1*` 8 cases / 3 failed /
  221 assertions (e.g. test_p3_1_full_cost.cpp:117 above 0 == 4).
  M2 full lambda 33,847 -> 28,883: l6 P2-10 4 cases / 1 failed / 8
  assertions (chosenCost 96,060,958 == 95,527,891).
  M3 fast-cost chooser in `buildTrace`: l6 P2-10 chosenCost 88,464,611 ==
  96,060,958 (3 assertions).
  M4 TXS off (`txsEnabled = 0`, `txMode = 0`): l6 P2-11 2 cases / 1 failed /
  14 assertions (B leaf3 full cost 40,300,699 == 28,968,883).
  M5 tx-org init removed: l19 F2 `REQUIRE(tuSize > 0)` 0 > 0 (the driver's
  BL/BR AMVP stack diverges, so the aim check rejects the frame).
  M6 SSSE off (`spatialSseLevel = 3`): l6 P2-10 4 cases / 1 failed / 7
  assertions (cost 10,047,390 == 96,060,958, dist 50,099 == 722,080, recon
  digests differ).
  M7 txfm-context invalid fill 0xFF -> 0x00: l6 P2-11 1 failed (leaf1 full
  cost 12,982,181 == 12,956,003; totalRate 47,715 == 47,311).
  (A first M7 attempt that only removed `updateTxfmContextLeaf` survived on
  the 2x2 grid because the 32x32 TL leaf's context is 32/max and
  `getTxSizeBits` treats anything >= max as the same branch; the invalid-fill
  mutation is the discriminating one.)

### Deviations, limits, and handoff

- Full-RD costs/decisions are carried in `InterDecisionTrace`, `ClBlk` and
  dtrace9; the P2/M1 emitter still writes its fixed skip=0 / DCT_DCT /
  TX_64X64-or-TX_32X32 coefficient chain. Wiring skip, TX types, EOB and
  quantized coefficients into the emitted streams is P4-3 (full-RD emission);
  the current artifacts remain decodable because their chosen blocks' syntax
  is unchanged or already expressible by the fixed emitter (F2's BL/BR are
  SIMPLE NEWMV, the same emission path as before).
- TXT stays off (P3-6b fold), the update-stats flags stay at their P3 folds,
  lossless stays false, and IFS runs at MDS0 only when the cell enables it
  (`mds_do_ifs` at MDS3 is 0 for non-IFS cells; F1's chosen packs are
  unchanged).
- C/C2 compound cells are not part of dtrace9 (their chosen indexes are
  unchanged; full-RD costs are pinned in the l19 tests and cmp 16/17 keep
  the compiled-SVT fast rows).
- The txfm-context invalid value is 0xFF (P3-4 carrier fill) while the
  decoder uses 64; both are >= the 32x32 max txfm size in this fixture world
  and `getTxSizeBits` maps them identically (verified by the surviving
  call-removal mutation above).
- dtrace9 rows are measured port pins, not compiled-SVT recomputation; the
  compiled-SVT oracle remains the fast-cost rows (dtrace..dtrace8) and the
  cmp/pi_seg rows.

Handoff: P3-9b (recursive partition tree) is still the next P3 slice; it
consumes `productFullModeDecision` and the per-block `ClBlk`/full-RD trace
surface landed here. P4-3 must replace the fixed emitter with the full-RD
skip/TX/EOB/coeff syntax now carried on the block and trace. Non-test source
added by P3-10: 854 non-blank lines (inter_decision.cpp 728, inter_decision.h
52, forced_inter_driver.cpp 49, inter_rate_bridge.cpp 19, rd_cost.cpp 6);
test/header 314; generator tools 131 (including the two golden data files).
P3 cumulative non-test added: 3,644 + 854 = 4,498.

## P3-9b execution note (recursive partition tree, 2026-12-18)

**Landed.** P3-9b closes the P3 partition-search arm. The recursive driver
lands in `src/l6_pipeline/md_partition.{h,cpp}` (+304 non-blank lines: h 58,
cpp 246; 12 deleted) on top of the P3-9a carriers:
- `pipeline::mdp::testSplitPartition` = `test_split_partition`
  (product_coding_loop.c:10699-10786): the out-of-bounds guard, the
  `used_10bit_at_mds3` lambda fold, `svt_aom_partition_rate_cost(...,
  PARTITION_SPLIT)`, the `!use_accurate_part_ctx` `above_split_rate *= 2`
  bias, the per-quadrant loop with `last_quad_valid`, the depth early-exit
  thresholds (`depth_early_exit_ctrls.split_cost_th` at i==0 /
  `early_exit_th` at i>0, 0 -> 1000) and `parent_cost_bias` comparison, the
  recursive `pickPartition` call, the parent-cost retention
  (`parent_cost_bias * rdc <= split_cost * 1000`), the `PARTITION_SPLIT`
  assignment and `array_update_part = last_quad_valid ? split[3] : nullptr`,
  and the `array_update_part->partition != PARTITION_SPLIT` gate before
  `mdUpdateAllNeighbourArraysMultiple`.
- `pipeline::mdp::pickPartition` = `svt_aom_pick_partition`
  (product_coding_loop.c:10944-10991): `mi_row/mi_col`/`rdc_valid = 0`,
  `updatePartNeighs` from `ctx->leaf_partition_na`, `testDepth`, the
  `skip_sub_depth_ctrls` gate (`enabled && sq_size <= max_size && split_flag
  && tested_blk[PART_N][0] && evalSubDepthSkipCond1`) clearing
  `mds->split_flag`, the `copied_neigh_arrays && mds->split_flag` restore
  copy (NSQ -> MD), `copied_neigh_arrays = 0`, `testSplitPartition`, the
  `!valid_part && rdc_valid` multiple update, and the `rdc_valid &&
  mds->index < 3` multiple update.
- `pipeline::mdp::mdUpdateAllNeighbourArraysMultiple` =
  `md_update_all_neighbour_arrays_multiple` (:676-689): `fromPartToShape`,
  `numNsPerShape`, the `tested_blk` gate, and the single-block
  `PartCallbacks::updateAllNeighbourArrays` wall.
- `pipeline::mdp::getSkipProcessingNsqBlock` / `evalSubDepthSkipCond1`: the
  bridges from `PartCtx`/`PartTree` to the landed `mdc::NsqSkipCtx` /
  `mdc::NsqTree` / `mdc::NsqCtrls` / `mdc::NsqPsqTxsCtrls` /
  `mdc::SkipSubDepthCtrls` carriers (md_core.cpp:1224 evalSubDepthSkipCond1, md_core.cpp:1754 getSkipProcessingNsqBlock, md_partition.cpp:315/:325 bridges).
  The four NSQ skip arms and `eval_sub_depth_skip_cond1` were already ported
  and pinned by A4D S2; P3-9b wires them into the tree (the replay binds
  `skipProcessingNsq` to the bridge; `pickPartition` calls the eval bridge).
- Carriers: `PartTree` gains `split[4]`, `index`, `parent`; `PartScan` gains
  `split[4]`, `index`; `PartBlk` gains `mode` (block_mi.mode), `total_rate`,
  `full_dist`; `PartCtx` gains `use_accurate_part_ctx`, `pred_depth_only`,
  `parent_cost_bias`, `depth_split_cost_th`, `depth_early_exit_th`,
  `leaf_partition_na`, `full_lambda_md[2]`, `rec_dist_per_quadrant[4]`,
  `min_nz_h/v`, `nsq` (NsqCtrls), `nsq_psq_txs`, `skip_sub_depth`.
  `PartCallbacks::skipProcessingNsq` gains the `const PartScan* mds` argument
  (the real family reads `mds->split_flag`); the P3-9a replay's callback
  signature is updated and its Section 17 rows stay byte-identical.
- `testDepth` syncs `ctx->geom` from `pc_tree->bsize` when the node bsize
  differs (the reference sets `blk_geom = get_blk_geom_mds(..., blk_idx_mds)`
  per block; the port folds the 64-entry table to the current node's square
  geometry, sq_size in pixels). Section 17 rows carry one bsize, so the guard
  leaves their fixture geometry (and rows) untouched.

**Oracle (Section 18; 1 tag, 42 rows appended).**
`extract_p3rd.ps1` +18 lines adds 9 verbatim extracts: common_utils.c
`from_part_to_shape`; product_coding_loop.c
`update_skip_nsq_based_on_split_rate`, `update_skip_nsq_based_on_sq_recon_dist`,
`update_skip_nsq_shapes`, `update_skip_nsq_based_on_sq_txs`,
`eval_sub_depth_skip_cond1`, `md_update_all_neighbour_arrays_multiple`,
`test_split_partition`, `svt_aom_pick_partition`. Generator growth:
`svt_p3rd_gen.c` 499,790 -> 529,490 B (+29,700 B; +578 lines);
`p3rd_shims.h` 72,809 -> 76,929 B (+4,120 B; +87/-6 lines, 84 added non-blank: NsqSearchCtrls / NsqPsqTxsCtrls /
DepthEarlyExitCtrls / SkipSubDepthCtrls, ModeDecisionContext fields,
CONSERVATIVE_OFFSET_0 / AGGRESSIVE_OFFSET_1, forward declarations, per-node
geoms in get_blk_geom_mds, the get_skip_processing_nsq_block shim that
records the call and runs the four extracted arms, the md_encode_block
node_mds_idx argument); `main_p3rd.c` 220,856 -> 254,381 B (+33,525 B; +662
lines, 655 added non-blank: the Section 18
`PartTreeCase` / `pt_defaults` / `pt_build` / `pt_emit` / `emit_part_tree`,
the depth_bias term and total_rate/full_dist/mode/cnt_nz_coeff fills in the
encode hook, `p3rd_part_node_geom[21]`). `expected_p3rd.txt` 100,578 ->
118,071 B, 1,112 -> 1,154 rows; first 1,112 rows byte-identical (prefix diff
0); sha256 E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA.
- `part_tree` x42: a deterministic flat 3-level tree (root -> 4 children ->
  16 grandchildren; 21 nodes; mds_idx = node * 32; per-node block_data /
  tested_blk) over the deterministic child-cost formula
  `cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11
  + seed*13) % 11) + depth_bias * depth` (clamped at 0), with
  total_rate/full_dist/block_mi.mode/block_has_coeff/cnt_nz_coeff filled
  deterministically for the skip arms. Rows cover: parent wins (0), split
  wins (1), split wins with grandchildren (2), last_quad_valid boundaries
  (3-5: 1 / 2 / 2 quadrants in bounds), parent_cost_bias 900 vs 1100 at the
  near-tie (6/7), use_accurate_part_ctx 0 vs 1 (8/9), depth early exit at
  i=0 and i=1 (10/11), eval_sub_depth_skip_cond1 true / high deviation /
  max_size 32 (12-14), NSQ arms nsq_split_cost_th (15), H_vs_V 100 / 102
  (16/17), non_HV (18), lower_depth_split_cost_th with split_flag=1 (19),
  component_multiple_th (20), max_part0_to_part1_dev flat / asymmetric
  (21/22), sq_weight 50 / 300 (23/37), hv_weight 90 (24), sq_txs h_to_v 10 /
  50 and min_nz 10/10 (25-27), copied_neigh_arrays save/restore with shape
  order {H,V,N} (28) and copied_neigh_init=1 (29), 10-bit-at-MDS3 lambda
  fold vs 8-bit (30/31), root tot_shapes=0 (32), invalid child (33), root
  split_flag=0 index<3 (34), redundant_blk gate (35/36), H4 conservative
  offset (38), bottom-boundary H-only tested_blk gate (39), out-of-bounds
  root guard (40), and root origin (8,8) partition context (41). The shape
  order {V,H,N,HA} in rows 23/24/37/38 is deliberate: H/V rate costs differ,
  so V first lets both V blocks run before the parent-rdc early exit; the
  shapes arm needs tested H0/H1.

**RED.** `src/l6_pipeline/tests/test_p3_9b_partition_tree.cpp` (new; 2 cases /
2,797 assertions) was added to `av1_l6_pipeline_tests` before the Section 18
rows existed; the build succeeded and the tests failed at:
`test_p3_9b_partition_tree.cpp(303): FATAL ERROR: REQUIRE( rows.size() == 39 )
is NOT correct! values: REQUIRE( 0 == 39 )` and
`test_p3_9b_partition_tree.cpp(434): FATAL ERROR: REQUIRE( rows.size() == 39 )
is NOT correct! values: REQUIRE( 0 == 39 )`.
The row count was later extended to 42 (rows 39-41 added for the tested_blk
gate, the out-of-bounds guard and the neighbour-context wiring); the replay
then passed on the first complete run except two hand-written discriminator
pins (row 19 lower_depth arm is gated on mds->split_flag; row 22 H0+H1 both
run), which were corrected.

**GREEN.** P3-9b 2/2 cases / 2,797 assertions; l6 425/425 / 567,246 (was
423/564,447; +2 cases / +2,799); l16 374/374 / 7,084,320 (+2 assertions);
full ctest 20/20, 0 failed, 376.53 s (pipeline 70.86 s, l16_rdo 1.18 s).

**Mutations: 20/20 killed + 3 equivalent survivors** (baseline 2 cases /
2,797; `-tc=*P3-9b*`): M1 accurate bias *=2 -> *=1 (4 failed); M2 *=2 -> *=4
(13); M3 parent retention <= -> >= (56); M4 early-exit <= -> >= (280); M5 th
select i==0 -> i!=0 (24); M8b array_update_part != SPLIT gate inverted (24);
M9 mds->index < 3 -> <= 3 (22); M10 !valid_part gate inverted (18); M11
eval_sub_depth split_flag clear dropped (20); M12 pick_partition restore
copy dropped (4); M13 copied_neigh_arrays reset dropped (50); M14 split_cost
accumulation dropped (64); M15 early-exit rdc.valid gate dropped (75); M16
out-of-bounds guard dropped (6); M17 tested_blk gate dropped (4); M18
multiple shape fromPartToShape -> PART_N (22); M19 skip_sub max_size <= ->
>= (20); M20 updatePartNeighs call dropped (2); M21 skip callback dropped
(139; a constant-false variant is a C4127 warning-as-error build failure, so
the mutation uses `(ctx->mi_rows < 0)`); M22 updateAll callback dropped (84).
Equivalent survivors: M6 `last_quad_valid = false -> true` and M7
`array_update_part = split[3]` always: when `last_quad_valid` is false,
quadrant 3 is out of bounds and never visited, so `split[3]` is untested and
`md_update_all_neighbour_arrays_multiple`'s tested_blk gate makes the call a
no-op (the reference has the same property); M8 dropping the
`partition != PARTITION_SPLIT` gate: `from_part_to_shape[PARTITION_SPLIT]` is
`PART_S` (9), so `numNsPerShape[9]` reads one byte past the 9-entry table
(0 in this build) and the loop is empty; the gate is a UB guard (the
reference relies on the same caller invariant) and the inverted-gate M8b is
killed.

**Guards measured.** GATE 920,805 B / 442 lines diff 0 (sha
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B);
expected_rdo 672,981 B / 6,615 lines diff 0 (sha
5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F);
expected_p2search 60,034 B / 665 diff 0 (sha
1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959);
expected_p3rd diff 0; 21 `.obu` + 10 raws byte-identical (F2 323 B sha
5D47245B2F94385118DA8BF6B1DC4D7862A9EA92746480CC93BF862F36D013EE).

**Deviations / risks.**
1. Deterministic fixture partition rate tables + child costs (as P3-9a); the
   real default-CDF-derived rate family is pinned by l16 rate_est and wired
   by P3-10.
2. `faster_md_settings_nsq`, `update_redundant`, the single-block
   `md_update_all_neighbour_arrays` and `svt_aom_copy_neighbour_arrays` stay
   record-only walls in Section 18. The `update_redundant` stub returns the
   row's `redundant_ret` for every shape (including SQ), so rows 35/36 pin
   the encode gate, not the real redundant-block match; the real
   `update_redundant` is ported (md_core.cpp:1142) and pinned by A4D S2.
3. `get_skip_processing_nsq_block` is the shim wrapper that records the call
   and runs the four extracted arms (the reference body is the same four
   ifs); the arms themselves are verbatim extracts.
4. `svt_aom_do_md_recon` is called by the oracle; the port's
   `testSplitPartition` and the bridge read `ctx->do_md_recon` (the replay
   computes it through `l16_rdo::doMdRecon` and pins the emitted value).
5. The 64-entry `blk_geom_mds` table is folded to the current node's square
   geometry (pixel sq_size); `get_blk_geom_mds` in the oracle returns the
   per-node geom for the flat tree (Section 17 keeps the row's single geom).
6. `PartCtx::geom` is synced from `pc_tree->bsize` in `testDepth` only when
   the bsize differs, so Section 17's fixture geometry is untouched.
7. The `last_quad_valid` guard is redundant under the tested_blk gate for
   square quadrants (equivalent mutants M6/M7); it is kept verbatim.
8. PD0 / LPD1 arms (`test_split_partition_pd0` 78 nb,
   `svt_aom_pick_partition_pd0` 46, `_lpd1` 91+16, `svt_aom_init_sb_data` 44)
   remain unported and are deferred to P4 as a named arm (their encode walls
   are `md_encode_block_pd0` / `md_encode_block_light_pd1`, P4 PD0/LPD1
   scope).
9. The recursive tree is exercised over a 3-level 64x64 fixture; 128x128
   nodes and the `ns_blk_offset_128_md` path are pinned by Section 17
   part_depth rows, not by part_tree.

## P3 close and P4 handoff (2026-12-18)

P3-9b is the last P3 slice; the P3 partition-search arm is closed. Cumulative
P3 non-test source added: 4,498 + 304 = 4,802 non-blank lines (P3-1..P3-8
3,644, P3-10 854, P3-9b 304). P3-9b added: non-test src 304; test 515 (+3
callback-signature lines in test_p3_9_partition.cpp, 14 row-count lines
across four tests, 3 CMake lines); generator tools 1,262 non-blank (extract
17, p3rd_shims 84, main_p3rd 655, svt_p3rd_gen 506, including 42 golden data
lines). expected_p3rd.txt is 118,071 B / 1,154 rows; expected_rdo 672,981 B /
6,615 lines; expected_p2search 60,034 B / 665 rows; GATE 920,805 B / 442
lines; 21 `.obu` + 10 raws unchanged.

What P4 needs from the tree as it stands:
- **P4-1 (header parameterization, zero-invention oracle):** the 21 artifacts
  and their SPS/frame headers are unchanged at P3-9b; `src/l8_bitstream` +
  `tools/golden_gen/main_rdo.c` header walks (`writeSequenceHeaderObuV3`,
  `writeInterFrameHeaderV3..V6`, `assembleTwoFrameTUv3..V6`) are the source
  of the header parameter sets. No P3-9b change touches headers.
- **P4-2 (level derivation, 132 nb):** independent of P3-9b; the level inputs
  (picture size, frame rate, tier) are not yet threaded through the l6/l19
  drivers.
- **P4-3 (generic recursive SB walk + A5 emitters):** consumes the carried
  full-RD block surface from P3-10 (`InterDecisionTrace` / `ClBlk`:
  `tx_depth`, `skip`, `skip_mode`, `uv_mode`, `txTypeY/Uv`, `eobY/Uv`,
  `quantDcY/Uv`, `blockHasCoeff`, `cntNzCoeff`, `inter_mode_ctx`, `drl_ctx`)
  and the P3-9b partition tree (`mdp::pickPartition` / `PartTree` /
  `PartScan` / `PartBlk`) to emit real skip/TX/EOB/coefficient syntax; the
  current emitter still writes fixed skip=0 / DCT_DCT / TX_64X64-or-32X32.
  The P3-9b tree is single-SB (one 64x64 root, 3 levels); P4-3's generic walk
  must build the flat tree per SB and call `pickPartition` per SB, then feed
  the chosen `PartTree`/`PartBlk` into the emitters. `PartBlk` carries
  `mode`, `cost`, `total_rate`, `full_dist`, `block_has_coeff`, `cnt_nz_coeff`
  but not yet the full-RD coefficient/EOB/recon payload; P4-3 must extend
  the carrier or read the `ClBlk`/candidate buffers.
- **P4-8 (C ABI `src/l20_api` + CLI + y4m/IVF):** no encoder entry point
  exists; the l19 drivers are test-only. P4-8 needs the l6/l19 driver chain
  (including the P3-10 full-RD decision and the P3-9b partition tree) behind
  a stable C ABI; the P3-9b tree is caller-owned (flat arrays) with no
  allocation, which suits a C ABI, but the `PartCallbacks` walls
  (`encodeBlock`, `initBlock`, `updateAllNeighbourArrays`,
  `copyNeighbourArrays`) must be bound to the real l6/l19 implementations
  rather than the replay fixtures.
- PD0/LPD1 partition arms remain a P4 named arm (see deviation 8 above).
